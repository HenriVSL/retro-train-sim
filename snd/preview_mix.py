"""preview_mix.py - render listenable Mac-side previews of Rata's cab sound with the SAME rules as win98/snd.cpp.

    /usr/bin/python3 -I snd/preview_mix.py              (from the project root; writes snd/preview/*.wav, ~1 min)

Input: a simcli autopilot run of IC 93 (60 rows per second + the event list; made here with simcli/simcli if it is
missing), the baked path (joints, tunnels, bridges, curves) and the consist's stock files. Each preview is a time
window of that run, mixed at 22050 Hz mono: loops with their smoothed volume/pitch per 1/60 s frame (linear
resampling like a DirectSound voice), one-shots at their events, the same master volume (0.8). The autopilot never
uses the horn, so the previews add a horn where a driver would ("juna tulee" at departures); the alert sampler is a
scripted standstill state (JKV, vigilance, doors, compressor).

Keep this file in step with snd.cpp: the curves in Mixer.frame() are a line-by-line copy of snd_frame().
"""
import math
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(ROOT, "tools"))
import sndlib as S  # noqa: E402
import rrp  # noqa: E402

SR = S.SR
FPS = 60.0
MASTER = 0.8
SVC = "ic93_20261124"
WORK = os.path.join(HERE, "preview", "work")

# ---------------------------------------------------------------- the tables of snd.cpp
G_MOTOR, G_ROLL, G_AIR, G_ALERT, G_HORN, G_CLACK, G_CAB = range(7)
LOOPS = [  # name, sound, group, tauUp, tauDown, tauPitch, pan, startPitch
    ("motor", "trac_motor", G_MOTOR, 0.10, 0.20, 0.05, 0.00, 0.0),
    ("inverter", "trac_inv", G_MOTOR, 0.08, 0.15, 0.02, 0.00, 0.0),
    ("hum", "aux_hum", G_MOTOR, 0.08, 0.50, 0.10, 0.00, 0.0),
    ("blowers", "aux_blow", G_MOTOR, 2.00, 2.50, 2.50, 0.15, 0.45),
    ("roll_lo", "roll_lo", G_ROLL, 0.25, 0.25, 0.15, 0.00, 0.0),
    ("roll_hi", "roll_hi", G_ROLL, 0.30, 0.30, 0.15, 0.00, 0.0),
    ("wind", "wind", G_ROLL, 0.40, 0.40, 0.30, 0.00, 0.0),
    ("squeal", "squeal", G_ROLL, 0.25, 0.35, 0.20, 0.10, 0.0),
    ("tunnel", "tunnel", G_ROLL, 0.25, 0.45, 0.20, 0.00, 0.0),
    ("lc_bell", "lc_bell", G_ALERT, 0.30, 0.50, 0.10, 0.10, 0.0),
    ("exhaust", "air_hiss", G_AIR, 0.05, 0.25, 0.10, 0.05, 0.0),
    ("release", "air_hiss", G_AIR, 0.08, 0.35, 0.10, -0.10, 0.0),
    ("grind", "brk_grind", G_AIR, 0.20, 0.20, 0.15, 0.00, 0.0),
    ("compressor", "comp_loop", G_MOTOR, 0.60, 0.12, 0.80, -0.20, 0.55),
    ("horn_hi", "horn_hi", G_HORN, 0.025, 0.07, 0.06, 0.00, 0.965),
    ("horn_lo", "horn_lo", G_HORN, 0.025, 0.07, 0.06, 0.00, 0.965),
    ("jkv_alarm", "jkv_alarm", G_ALERT, 0.004, 0.03, 0.01, 0.20, 0.0),
    ("vigilance", "vig_buzz", G_ALERT, 0.006, 0.03, 0.01, 0.20, 0.0),
]
J_SIG, J_SW_TIP, J_SW_FROG, J_BRIDGE, J_LC = range(5)
J_GAIN = [0.42, 0.26, 0.80, 0.55, 0.32]
J_PITCH = [1.00, 1.15, 1.00, 0.85, 0.92]
J_SND = ["clack", "clack", "clack_sw", "clack_sw", "clack"]
INV_V = [0.0, 5.0, 12.0, 22.0, 35.0, 52.0, 75.0]
INV_P = [0.55, 0.62, 0.70, 0.77, 0.85, 0.93]
CAB_BACK_MM = 1500


def sat(x):
    return 0.0 if x < 0.0 else (1.0 if x > 1.0 else x)


def clampf(x, a, b):
    return a if x < a else (b if x > b else x)


def smooth(a, b, x):
    t = sat((x - a) / (b - a))
    return t * t * (3.0 - 2.0 * t)


def powr(x, e):
    return 0.0 if x <= 0.0 else x ** e


def follow(cur, tgt, tau, dt):
    if tau <= 0.0 or dt <= 0.0:
        return tgt if dt > 0.0 else cur
    return cur + (tgt - cur) * (1.0 - math.exp(-dt / tau))


def u32(x):
    return x & 0xFFFFFFFF


# ---------------------------------------------------------------- inputs
def load_sounds():
    snd = {}
    for f in os.listdir(os.path.join(ROOT, "data", "snd")):
        if f.endswith(".wav"):
            x, sr = S.read_wav(os.path.join(ROOT, "data", "snd", f))
            snd[f[:-4]] = (x, sr / float(SR))           # samples, rate factor (a voice plays at pitch x rate)
    return snd


def run_sim():
    if not os.path.isdir(WORK):
        os.makedirs(WORK)
    csv = os.path.join(WORK, SVC + ".csv")
    evf = os.path.join(WORK, SVC + "_events.txt")
    if not (os.path.exists(csv) and os.path.exists(evf)):
        exe = os.path.join(ROOT, "simcli", "simcli")
        with open(evf, "w") as f:
            subprocess.check_call([exe, "-svc", "../data/services/%s.svc" % SVC, "-autopilot", "-events", "-csv", csv,
                                   "-every", "1", "-tmax", "760"], cwd=os.path.join(ROOT, "simcli"), stdout=f)
    rows = []
    with open(csv) as f:
        hdr = f.readline().strip().split(",")
        for line in f:
            p = line.strip().split(",")
            d = {}
            for k, v in zip(hdr, p):
                try:
                    d[k] = float(v)
                except ValueError:
                    d[k] = v
            rows.append(d)
    events = []
    with open(evf) as f:
        for line in f:
            if line.startswith("event "):
                p = line.split()
                t = float(p[1][2:])
                arg = int(p[4]) if len(p) > 4 and p[4].lstrip("-").isdigit() else 0
                events.append((t, p[3], arg))
    return rows, events


def consist_axles():
    names = ["sr2", "ed", "eds", "erd", "ced", "edo"]       # IC 93 front to back (game.cpp: rt_composition_parse)
    veh = []
    for n in names:
        typ, L = "coach", 26.4
        with open(os.path.join(ROOT, "data", "stock", n + ".txt")) as f:
            for line in f:
                k = line.split("#")[0].split("=")
                if len(k) == 2 and k[0].strip() == "type":
                    typ = k[1].strip()
                if len(k) == 2 and k[0].strip() == "length_m":
                    L = float(k[1])
        veh.append((typ, L))
    ax = []
    front = 0.0
    loco_at = -1.0
    for typ, L in veh:
        wb, oh = (2.8, 2.6) if typ == "loco" else (2.5, 2.45)
        if typ == "loco" and loco_at < 0:
            loco_at = front + 0.5 * L
        for o in (oh, oh + wb, L - oh - wb, L - oh):
            d = front + o - CAB_BACK_MM * 0.001
            g = 1.0 / (1.0 + max(d, 0.0) / 8.0)
            if g >= 0.12 and len(ax) < 16:
                ax.append((int((front + o) * 1000.0), g))
        front += L
        if front > 70.0:
            break
    loco_gain = 1.0 if 0 <= loco_at < 15.0 else clampf(1.0 / (1.0 + (loco_at - 15.0) / 30.0), 0.12, 1.0)
    return ax, loco_gain


def path_tables():
    p = rrp.read(os.path.join(ROOT, "data", "services", SVC + ".rrp"))
    O = rrp.OBJ
    joints, spans, lcs = [], [], []
    for o in p["obj"]:
        if o["flags"] & rrp.F_OTHER_TRACK:
            continue
        t = o["type"]
        if t in (O["SIG_MAIN"], O["SIG_COMBINED"], O["SIG_BLOCK"]):
            joints.append((o["s"], J_SIG))
        elif t == O["SWITCH"]:
            a = o["aux"]
            frog = 17000 if 0 < a <= 35 else (25000 if 0 < a <= 60 else 34000)
            joints.append((o["s"], J_SW_TIP))
            joints.append((o["s"] - frog if o["aux2"] == 1 else o["s"] + frog, J_SW_FROG))
        elif t in (O["BRIDGE"], O["TUNNEL"]):
            if t == O["BRIDGE"]:
                joints.append((o["s"], J_BRIDGE))
                if o["aux"] > 0:
                    joints.append((o["s"] + o["aux"], J_BRIDGE))
            if o["aux"] > 0:
                spans.append((o["s"], o["s"] + o["aux"], t == O["TUNNEL"]))
        elif t == O["LEVEL_CROSSING"]:
            joints.append((o["s"], J_LC))
            if o["aux"] == 1:
                lcs.append(o["s"])
    joints = sorted(j for j in joints if j[0] >= 0)
    return joints, spans, lcs, p["curve"]


def radius_at(curve, s):
    lo, hi = 0, len(curve)
    while lo < hi:
        m = (lo + hi) // 2
        if curve[m][0] <= s:
            lo = m + 1
        else:
            hi = m
    return curve[lo - 1][1] if lo > 0 else 0


# ---------------------------------------------------------------- the mixer (snd.cpp)
class Mixer:
    def __init__(self, snd, n_out, axles, loco_gain, joints, spans, lcs):
        self.snd = snd
        self.out = [0.0] * n_out
        self.ax, self.lg = axles, loco_gain
        self.ax_max = max(a[0] for a in axles)
        self.joints, self.spans, self.lcs = joints, spans, lcs
        self.loops = [dict(cur=0.0, tgt=0.0, pitch=1.0, ptgt=1.0, on=False, pos=0.0, quiet=0.0, g0=0.0)
                      for _ in LOOPS]
        self.have = False
        self.dbp = self.dbcl = self.dbct = 0.0
        self.load_avg = self.tun = self.brg = 0.0
        self.max_since_stop = 0.0
        self.comp = 0
        self.jbeep = 0
        self.in_tun = False
        self.front = None
        self.wall = 0.0
        self.log = []
        self.pools = {}

    def shot(self, name, vol, pitch, at):
        if vol < 0.003:
            return
        x, rf = self.snd[name]
        if name in ("clack", "clack_sw"):                         # voice pools of 3 each, skip when all busy
            pool = self.pools.setdefault(name, [0] * 3)
            free = [i for i, end in enumerate(pool) if end <= at]
            if not free:
                return
            pool[free[0]] = at + int(len(x) / (pitch * rf)) + int(0.02 * SR)
        pitch *= rf
        pos = 0.0
        i = at
        n = len(x) - 1
        out = self.out
        while pos < n and i < len(out):
            k = int(pos)
            out[i] += vol * MASTER * (x[k] + (x[k + 1] - x[k]) * (pos - k))
            pos += pitch
            i += 1
        self.log.append((at / SR, name, round(vol, 3)))

    def event(self, name, arg, at):
        lg = max(self.lg, 0.3)
        m = {"mb_closed": ("mb_close", 0.45 * lg, 1.0), "mb_opened": ("mb_close", 0.32 * lg, 1.3),
             "mb_trip": ("mb_close", 0.42 * lg, 1.25), "panto_up": ("panto", 0.35 * lg, 1.0),
             "panto_down": ("panto", 0.28 * lg, 0.72), "reverser": ("click", 0.45, 0.62),
             "emergency": ("emerg", 0.60, 1.0), "jkv_intervention": ("jkv_brake", 0.40, 1.0),
             "jkv_emergency": ("jkv_brake", 0.40, 1.0), "jkv_permit": ("jkv_beep", 0.18, 1.25),
             "doors_released": ("click", 0.35, 0.85), "doors_open": ("door_close", 0.20, 1.12),
             "doors_closing": ("door_beep", 0.22, 1.0), "doors_closed": ("door_close", 0.30, 1.0),
             "depart_ready": ("chime", 0.30, 1.0)}
        if name == "stopped":
            if self.max_since_stop > 3.0:
                self.shot("clack_sw", 0.22, 0.5, at)
            self.max_since_stop = 0.0
        elif name in m:
            s, v, p = m[name]
            self.shot(s, v, p, at)

    def set_loop(self, i, vol, pitch):
        self.loops[i]["tgt"] = max(vol, 0.0)
        self.loops[i]["ptgt"] = pitch

    def frame(self, st, dt, a0, a1):
        L = {n[0]: i for i, n in enumerate(LOOPS)}
        self.wall += dt
        v = st["v"]
        self.max_since_stop = max(self.max_since_stop, v)
        lg = self.lg
        dts = st["t"] - self.last_t if self.have else 0.0
        if self.have and 0.0 < dts < 1.0:
            self.dbp = follow(self.dbp, (st["bp"] - self.bp) / dts, 0.12, dt)
            self.dbcl = follow(self.dbcl, (st["bcl"] - self.bcl) / dts, 0.12, dt)
            self.dbct = follow(self.dbct, (st["bct"] - self.bct) / dts, 0.12, dt)
        self.have = True
        self.last_t, self.bp, self.bcl, self.bct = st["t"], st["bp"], st["bcl"], st["bct"]

        cab = st["s"] - CAB_BACK_MM
        in_tun = in_br = False
        for s0, s1, tun in self.spans:
            if s0 <= cab < s1:
                if tun:
                    in_tun = True
                else:
                    in_br = True
        self.tun = follow(self.tun, 1.0 if in_tun else 0.0, 0.3 if in_tun else 0.5, dt)
        self.brg = follow(self.brg, 1.0 if in_br else 0.0, 0.2, dt)
        if in_tun and not self.in_tun and v > 50.0:
            self.shot("tunnel_in", 0.50 * sat((v - 50.0) / 100.0 + 0.3), 1.0, a0)
        self.in_tun = in_tun

        pw = 1.0 if (st["panto"] == 2 and st["mb"] and st["line_ok"]) else 0.0
        te, eb = max(st["te"], 0.0), max(st["eb"], 0.0)
        load = sat(max(te / 280.0, eb / 150.0))
        self.load_avg = follow(self.load_avg, load, 5.0, dt)
        if v >= INV_V[6]:
            inv = INV_P[5] * 1.35 * v / INV_V[6]
        else:
            i = 0
            while i < 5 and v >= INV_V[i + 1]:
                i += 1
            inv = INV_P[i] * (1.0 + 0.35 * (v - INV_V[i]) / (INV_V[i + 1] - INV_V[i]))
        k = math.sqrt(load)
        self.set_loop(L["inverter"], 0.26 * k * (1.0 - smooth(55.0, 100.0, v)) * lg, clampf(inv, 0.3, 2.5))
        x = clampf(v / 100.0, 0.1, 2.2)
        if st["slip"]:
            x *= 1.0 + 0.04 * math.sin(self.wall * 31.4)
        self.set_loop(L["motor"], 0.30 * (0.15 + 0.85 * k) * smooth(2.0, 25.0, v) * lg, x)
        self.set_loop(L["hum"], pw * (0.11 + 0.05 * load) * lg, 1.0)
        self.set_loop(L["blowers"], pw * (0.10 + 0.10 * self.load_avg) * lg,
                      0.85 + 0.30 * self.load_avg if pw > 0 else 0.35)

        self.set_loop(L["roll_lo"], 0.42 * powr(sat(v / 50.0), 0.7) * (0.85 + 0.15 * v / 160.0) * (1.0 + 0.8 * self.tun) *
                      (1.0 + 0.35 * self.brg), (0.6 + 0.55 * min(v, 200.0) / 160.0) * (1.0 - 0.06 * self.brg))
        self.set_loop(L["roll_hi"], 0.30 * smooth(30.0, 170.0, v) * (1.0 + 0.5 * self.tun), 0.8 + 0.35 * v / 200.0)
        x = v / 200.0
        self.set_loop(L["wind"], 0.30 * x * x * (1.0 + 0.3 * self.tun), 0.85 + 0.3 * x)
        self.set_loop(L["tunnel"], 0.40 * self.tun * powr(sat(v / 70.0), 0.8), 0.8 + 0.3 * sat(v / 160.0))
        R = abs(st["radius"])
        kc = sat((700.0 - R) / 250.0) if R > 0 else 0.0
        fl = 0.55 + 0.45 * math.sin(st["t"] * 1.3) * math.sin(st["t"] * 0.37 + 1.0)
        self.set_loop(L["squeal"], 0.12 * kc * smooth(8.0, 20.0, v) * (1.0 - smooth(70.0, 110.0, v)) * fl, 1.0)
        best = 0.0
        for s in self.lcs:
            d = (s - cab) * 0.001
            if -40.0 <= d <= 450.0:
                best = max(best, powr(1.0 - d / 450.0, 1.5) if d > 0 else 1.0 + d / 40.0)
        self.set_loop(L["lc_bell"], 0.22 * best, 1.0)

        x = powr(sat((-self.dbp - 0.02) / 0.4), 0.7)
        if st["emergency"] and st["bp"] > 0.2:
            x = max(x, 1.25)
        self.set_loop(L["exhaust"], 0.40 * x, 1.0 + 0.08 * sat(x))
        rel = 0.30 * powr(sat((-self.dbcl - 0.03) / 0.5), 0.7) * lg + 0.16 * powr(sat((-self.dbct - 0.02) / 0.3), 0.7)
        chg = 0.12 * powr(sat((self.dbp - 0.02) / 0.35), 0.7)
        aux = 0.10 * lg if st["panto"] in (1, 3) else 0.0
        if st["sanding"]:
            aux = max(aux, 0.06)
        best, p = rel, 0.72
        if chg > best:
            best, p = chg, 0.5
        if aux > best:
            best, p = aux, 1.35 if st["sanding"] else 0.9
        self.set_loop(L["release"], best, p)
        self.set_loop(L["grind"], 0.30 * powr(sat(st["air"] / 250.0), 0.6) * smooth(0.5, 12.0, v),
                      0.7 + 0.5 * min(v, 160.0) / 160.0)

        if st["comp"] and not self.comp:
            self.shot("click", 0.30 * lg, 0.5, a0)
        if not st["comp"] and self.comp:
            self.shot("comp_stop", 0.30 * lg, 1.0, a0)
        self.comp = st["comp"]
        self.set_loop(L["compressor"], 0.30 * lg if st["comp"] else 0.0, 1.0)
        for name, tone in (("horn_hi", 1), ("horn_lo", 2)):
            on = st["horn"] == tone
            self.set_loop(L[name], 0.55 if on else 0.0, 1.0 if on else 0.975)
        if st["jkv_beep"] == 1 and self.jbeep == 0:
            self.shot("jkv_beep", 0.35, 1.0, a0)
        self.jbeep = st["jkv_beep"]
        self.set_loop(L["jkv_alarm"], 0.35 if st["jkv_beep"] == 2 else 0.0, 1.0)
        self.set_loop(L["vigilance"], 0.30 if st["vigil"] == 2 else 0.0, 1.0)
        for name, vol, pitch in st.get("clicks", ()):
            self.shot(name, vol, pitch, a0)

        self.joints_run(st, a0)
        for i in range(len(LOOPS)):
            self.loop_run(i, dt, a0, a1)

    def joints_run(self, st, at):
        f1 = st["s"]
        f0 = self.front if self.front is not None else f1
        self.front = f1
        if f1 == f0 or abs(f1 - f0) > 40000:
            return
        spd = clampf(0.2 + 0.8 * st["v"] / 100.0, 0.2, 1.1)
        if st["v"] < 2.0:
            spd *= st["v"] * 0.5
        lo, hi = min(f0, f1) - self.ax_max - 1, max(f0, f1)
        n = 0
        for js, kind in self.joints:
            if js < lo:
                continue
            if js > hi or n >= 4:
                break
            for a, (off, g0) in enumerate(self.ax):
                if n >= 4:
                    break
                p0, p1 = f0 - off, f1 - off
                hit = (p0 < js <= p1) if f1 > f0 else (p1 <= js < p0)
                if hit:
                    h = u32(u32(js * 2654435761) + u32(a * 40503))
                    var = 0.94 + 0.12 * ((h >> 16) & 255) / 255.0
                    g = J_GAIN[kind] * g0 * spd
                    if kind == J_SW_FROG and (a & 1):
                        g *= 0.8
                    self.shot(J_SND[kind], g * (0.9 + 0.2 * ((h >> 8) & 255) / 255.0), J_PITCH[kind] * var, at)
                    n += 1

    def loop_run(self, i, dt, a0, a1):
        Lp = self.loops[i]
        name, sname, grp, tu, td, tp, pan, sp = LOOPS[i]
        Lp["cur"] = follow(Lp["cur"], Lp["tgt"], tu if Lp["tgt"] > Lp["cur"] else td, dt)
        if Lp["tgt"] <= 0.0 and Lp["cur"] < 0.0006:
            Lp["cur"] = 0.0
        vol = min(Lp["cur"], 1.0)
        if not Lp["on"]:
            if vol > 0.008:
                Lp["on"], Lp["pos"], Lp["quiet"], Lp["g0"] = True, 0.0, 0.0, vol
                Lp["pitch"] = sp if sp > 0 else Lp["ptgt"]
                self.log.append((a0 / SR, "loop+" + name, round(vol, 3)))
            return
        Lp["pitch"] = follow(Lp["pitch"], Lp["ptgt"], tp, dt)
        if vol < 0.004:
            Lp["quiet"] += dt
            if Lp["quiet"] > 0.3:
                Lp["on"] = False
                self.log.append((a0 / SR, "loop-" + name, 0))
                return
            vol = 0.0
        else:
            Lp["quiet"] = 0.0
        x, rf = self.snd[sname]
        n = len(x)
        pos, pitch, g0 = Lp["pos"], Lp["pitch"] * rf, Lp["g0"]
        out = self.out
        m = a1 - a0
        for j in range(m):
            k = int(pos)
            k1 = k + 1 if k + 1 < n else 0
            g = g0 + (vol - g0) * j / m
            out[a0 + j] += g * MASTER * (x[k] + (x[k1] - x[k]) * (pos - k))
            pos += pitch
            if pos >= n:
                pos -= n
        Lp["pos"], Lp["g0"] = pos, vol


# ---------------------------------------------------------------- clips
def state_from_row(r, curve, comp, horn):
    return dict(t=r["t"], v=r["v_kmh"], s=int(round(r["s_m"] * 1000.0)), te=r["te_kn"], eb=r["eb_kn"],
                air=r["air_kn"], bp=r["bp"], bcl=r["bc_loco"], bct=r["bc_train"], panto=int(r["panto"]),
                mb=int(r["mb"]), line_ok=r["kv"] > 1.0, slip=int(r["slip"]), vigil=int(r["vigil"]),
                jkv_beep=2 if r["jkv_lvl"] >= 2 else 0, radius=radius_at(curve, int(r["s_m"] * 1000.0)),
                comp=comp, horn=horn, emergency=0, sanding=0)


def render_run(snd, rows, events, t0, t1, horns, out_name, tabs):
    joints, spans, lcs, curve = tabs
    axles, lg = consist_axles()
    n_out = int((t1 - t0) * SR)
    mx = Mixer(snd, n_out + SR, axles, lg, joints, spans, lcs)
    comp = 0
    for t, name, arg in events:                                     # compressor state at t0
        if t < t0 and name in ("compressor_on", "compressor_off"):
            comp = 1 if name == "compressor_on" else 0
    ei = 0
    while ei < len(events) and events[ei][0] < t0:
        ei += 1
    # warm-up 3 s before t0 (smoothers settle), not rendered
    warm = [r for r in rows if t0 - 3.0 <= r["t"] < t0]
    for r in warm:
        st = state_from_row(r, curve, comp, 0)
        mx.frame(st, 1.0 / FPS, 0, 0)
    mx.log = []
    mx.out = [0.0] * len(mx.out)
    mx.pools = {}
    fr = 0
    for r in rows:
        if r["t"] < t0 or r["t"] >= t1:
            continue
        a0 = int(fr * SR / FPS)
        a1 = int((fr + 1) * SR / FPS)
        while ei < len(events) and events[ei][0] <= r["t"]:
            t, name, arg = events[ei]
            if name == "compressor_on":
                comp = 1
            elif name == "compressor_off":
                comp = 0
            else:
                mx.event(name, arg, a0)
            ei += 1
        horn = 0
        for h0, h1, tone in horns:
            if h0 <= r["t"] < h1:
                horn = tone
        st = state_from_row(r, curve, comp, horn)
        mx.frame(st, 1.0 / FPS, a0, a1)
        fr += 1
    finish(mx, n_out, out_name)


def render_alerts(snd, out_name):
    """scripted standstill: compressor, horn high/low, JKV short beep, JKV alarm + brake gong, vigilance, doors"""
    T = 26.0
    n_out = int(T * SR)
    axles, lg = consist_axles()
    mx = Mixer(snd, n_out + SR, axles, lg, [], [], [])
    script = {1.0: "comp_on", 9.0: "comp_off", 5.6: "jkv_beep", 11.5: "jkv_intervention",
              17.0: "doors_closing", 22.0: "doors_closed", 24.4: "depart_ready", 1.5: "mb_closed"}
    done = set()
    fr = 0
    comp = 0
    while fr < int(T * FPS):
        t = fr / FPS
        a0, a1 = int(fr * SR / FPS), int((fr + 1) * SR / FPS)
        for ts, what in script.items():
            if ts <= t and ts not in done:
                done.add(ts)
                if what == "comp_on":
                    comp = 1
                elif what == "comp_off":
                    comp = 0
                elif what != "jkv_beep":
                    mx.event(what, 0, a0)
        horn = 1 if 2.5 <= t < 3.6 else (2 if 3.9 <= t < 4.6 else 0)
        jb = 1 if 5.6 <= t < 6.1 else (2 if 8.0 <= t < 11.5 else 0)
        st = dict(t=t, v=0.0, s=0, te=0.0, eb=0.0, air=80.0, bp=5.0, bcl=1.2, bct=1.2, panto=2, mb=1, line_ok=True,
                  slip=0, vigil=2 if 13.0 <= t < 15.5 else 0, jkv_beep=jb, radius=0, comp=comp, horn=horn,
                  emergency=0, sanding=0)
        mx.frame(st, 1.0 / FPS, a0, a1)
        fr += 1
    finish(mx, n_out, out_name)


def finish(mx, n_out, out_name):
    x = mx.out[:n_out]
    pk = S.peak(x)
    path = os.path.join(HERE, "preview", out_name)
    S.write_wav(path, S.fade(x, 0.02, 0.3))
    with open(path[:-4] + "_log.txt", "w") as f:
        for t, what, vol in mx.log:
            f.write("%7.2f %-16s %s\n" % (t, what, vol))
    print("%-34s %5.1f s  peak %.2f%s  rms %.3f" % (out_name, n_out / SR, pk, " (CLIPS)" if pk > 1.0 else "", S.rms(x)))


def main():
    snd = load_sounds()
    rows, events = run_sim()
    tabs = path_tables()
    os.makedirs(os.path.join(HERE, "preview"), exist_ok=True)
    # IC 93 (autopilot): Pasila approach through the tunnel, stop, doors
    render_run(snd, rows, events, 238.0, 312.0, [], "ic93_1_pasila_arrival.wav", tabs)
    # doors close, ready chime, brake release, horn high ('juna tulee'), start + inverter steps
    render_run(snd, rows, events, 339.0, 392.0, [(358.4, 359.6, 1)], "ic93_2_pasila_departure.wav", tabs)
    # open line 157 km/h, then electric + air braking for Tikkurila
    render_run(snd, rows, events, 655.0, 705.0, [(662.0, 663.2, 1), (663.4, 664.0, 2)], "ic93_3_high_speed.wav", tabs)
    render_alerts(snd, "alerts_sampler.wav")
    for f in os.listdir(WORK):                                      # the 60-rows-per-second run is ~10 MB
        os.remove(os.path.join(WORK, f))
    os.rmdir(WORK)


if __name__ == "__main__":
    main()
