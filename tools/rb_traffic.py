"""rb_traffic.py - T15 traffic for drawing (visual only: the sim never reads any of it), called from
rb_objects.write_outputs after the neighbouring tracks (rb_vtrk).

  * LANE (.rrp v3): the opposite-direction main track beside our path, every LANE_STEP m of s: lateral offset and
    height difference of its drawn (VTRK) centreline relative to our path. Which track: the path a real
    opposite-direction train of the same type uses (the nearest-in-time IC for IC services, the nearest K train for
    K services), resolved through the track graph from its timetable tracks exactly like our own path (right-hand
    running; on the quadruple track Helsinki-Kerava this picks the long-distance pair for IC and the city-track pair
    for the K line), then mapped onto the VTRK chains that draw those tracks.
  * `oncoming` (.svc): real opposite-direction trains of the same day whose run overlaps ours in time and space,
    as (time, front s) points moving towards decreasing s: station passing times, arrival + departure at stops
    (dwell), the train front at its platform; models from the composition.
  * `parked` (.svc): standing consists on platform / yard tracks near the path (Helsinki platforms not used by us
    or the lane, Ilmala depot, Pasila freight, Tikkurila sidings, Riihimaki yard), chosen by fixed rules
    (deterministic).
Rules and numbers: docs/BAKE_NOTES.md "Traffic (T15)". Formats: docs/FORMAT.md 1.8 and 2. Stdlib only.
"""
import math

import rrp

LANE_STEP = 20.0        # m between LANE samples (s = k * LANE_STEP)
LANE_GAP = 25.0         # m: chain samples farther apart than this in s are not interpolated across
LANE_MIN_LAT = 1.5      # m: closer to our centreline = shared track, not "beside"
LANE_MAX_LAT = 60.0     # m: the VTRK corridor
NEAR_LANE = 25.0        # m: a platform track this close to the lane is drawn on the lane (other platform tracks of
                        #    the same station pair); farther = the train is elsewhere there: its run is cut
DWELL_TERM = 240        # s: an oncoming train stands this long at its origin / destination platform in our stretch
MEET_BEFORE = 300       # s before our departure ...
MEET_AFTER = 600        # ... and after our arrival: window in which an oncoming train must meet us
MEET_NEAR = 1000.0      # m: or come this close
MAX_PTS = 80            # points per oncoming line (the .svc parser takes up to 2047-byte lines)
V_MIN, V_MAX = 11.1, 33.3   # m/s: speed clamp for the entry/exit extrapolation at our path ends
LD_LINES = ("R", "D", "T", "Z")   # commuter lines that use the long-distance tracks (as rb_objects.ghost_trains)

# A3 model lengths (art/MODELS.md, coupler to coupler, m; units = whole multiple units)
MODEL_LEN = {"sr2": 19.0, "sr3": 19.05, "dr16": 17.6, "ed": 26.4, "edo": 27.4, "sm4": 54.4, "sm5": 75.2,
             "sm3": 158.9, "wagon_box": 17.6, "wagon_tank": 14.5, "wagon_log": 19.6, "wagon_open": 14.0}
UNIT_MODEL = {"Sm5": "sm5", "Sm4": "sm4", "Sm2": "sm4", "Sm1": "sm4", "Sm3": "sm3", "Sm6": "sm3", "Sm7": "sm5"}
LOCO_MODEL = {"Sr2": "sr2", "Sr3": "sr3", "Sr1": "sr3", "Dr16": "dr16", "Dr19": "dr16", "Dr18": "dr16",
              "Dr14": "dr16", "Dv12": "dr16", "Dr12": "dr16"}
FREIGHT = ("wagon_box", "wagon_tank", "wagon_log", "wagon_open")


def mm(x):
    return int(round(x * 1000.0))


# ---- models --------------------------------------------------------------------------------------------------
def wagon_model(w, cargo):
    """composition wagonType -> A3 model name. Passenger coaches are all drawn as the double-deck Ed (the IC fleet
    here is double-deck; Rx / Edm / Edg / CEmt / De of the night trains have no model yet), Edo as the cab car.
    Freight by the UIC letter: Z tank, G/H covered, E/F open, R/S/L/K/O flat (log wagon); car carriers Gd/Gfot
    covered."""
    if w == "Edo":
        return "edo"
    if not cargo and (w.startswith("E") or w.startswith("C") or w.startswith("R") or w.startswith("D")):
        return "ed"
    c = (w or "?")[0].upper()
    if c == "Z":
        return "wagon_tank"
    if c in "GH":
        return "wagon_box"
    if c in "EF":
        return "wagon_open"
    if c in "RSLKO":
        return "wagon_log"
    return "wagon_box"


def loco_model(l):
    if l in LOCO_MODEL:
        return LOCO_MODEL[l]
    return "sr3" if l.startswith("Sr") else "dr16"


def join_models(toks):
    """['sm5', 'sm5'] -> 'sm5x2'. Grammar (FORMAT 2): tokens joined by '+', each an A3 model name with an optional
    xN repeat. Multiple units and runs of >= 3 identical freight wagons are written with xN, passenger coaches one by
    one (as the contract's example 'sr2+ed+ed+ed+edo')."""
    out = []
    i = 0
    while i < len(toks):
        j = i
        while j + 1 < len(toks) and toks[j + 1] == toks[i]:
            j += 1
        n = j - i + 1
        t = toks[i]
        if n > 1 and (t in ("sm5", "sm4", "sm3") or (t in FREIGHT and n >= 3)):
            out.append("%sx%d" % (t, n))
        else:
            out.extend([t] * n)
        i = j + 1
    return "+".join(out)


def models_len(models):
    tot = 0.0
    for tok in models.split("+"):
        n = 1
        if "x" in tok and tok.rsplit("x", 1)[1].isdigit():
            tok, n = tok.rsplit("x", 1)[0], int(tok.rsplit("x", 1)[1])
        tot += MODEL_LEN.get(tok, 20.0) * n
    return tot


def section_for(comp, codes, idx):
    """composition journey section covering timetable index idx (codes = the train's station codes)."""
    if not comp:
        return None
    best = None
    for js in comp.get("journeySections", []):
        b = js["beginTimeTableRow"]["stationShortCode"]
        e = js["endTimeTableRow"]["stationShortCode"]
        bi = codes.index(b) if b in codes else 0
        ei = (len(codes) - 1 - codes[::-1].index(e)) if e in codes else len(codes) - 1
        if bi <= idx <= ei:
            return js
        if best is None:
            best = js
    return best


def consist_models(js, cargo):
    """journey section -> (models string front to back in the direction of travel, length m). Location 1 is the
    front (IC 142 southbound: 'Sr2 + Edo CEd ...' = Edo leading); the loco runs at the end opposite the Edo cab car
    (push-pull), else at the front."""
    if js is None:
        return None, 0
    locs = [l["locomotiveType"] for l in sorted(js.get("locomotives", []), key=lambda l: l["location"])]
    wags = [w.get("wagonType") or "?" for w in sorted(js.get("wagons", []), key=lambda w: w["location"])]
    if locs and all(l in UNIT_MODEL for l in locs):
        toks = [UNIT_MODEL[l] for l in locs]
    else:
        lt = [loco_model(l) for l in locs]
        wt = [wagon_model(w, cargo) for w in wags]
        if wt and wt[0] == "edo" and wt[-1] != "edo":
            toks = wt + lt                      # cab car leading, loco pushing at the rear
        else:
            toks = lt + wt
    return join_models(toks), int(js.get("totalLength") or 0)


# ---- lane --------------------------------------------------------------------------------------------------
class Lane(object):
    def __init__(self):
        self.rows = []          # [(s_mm, lat_mm, dz_mm)]
        self.tracks = set()     # Infra track ids of the lane path
        self.rep = None         # representative train
        self.meta = "none"

    def lat_at(self, s):
        """lateral (m) at path s (m) by linear interpolation between neighbouring samples; None in a gap."""
        r = self.rows
        if not r:
            return None
        k = int(s // LANE_STEP)
        lo, hi = 0, len(r) - 1
        # binary search for the sample at or before s
        sm = s * 1000.0
        if sm < r[0][0] or sm > r[-1][0]:
            return None
        while hi - lo > 1:
            m = (lo + hi) // 2
            if r[m][0] <= sm:
                lo = m
            else:
                hi = m
        a, b = r[lo], r[hi]
        if b[0] - a[0] > LANE_STEP * 1000.0 + 1 and not (a[0] == sm or b[0] == sm):
            return None
        if b[0] == a[0]:
            return a[1] / 1000.0
        t = (sm - a[0]) / float(b[0] - a[0])
        del k
        return (a[1] + t * (b[1] - a[1])) / 1000.0


def pick_lane_train(sb):
    """opposite-direction train of the same type with tracks at both ends, nearest to our run in time."""
    commuter = bool(sb.svc.get("commuter"))
    frm, to = sb.svc["to"], sb.svc["frm"]
    our_mid = 0.5 * (sb.stations[0]["tt"]["dep"] + sb.stations[-1]["tt"]["arr"])
    import routebake
    best = None
    for tr in sb.day:
        if tr["trainNumber"] == sb.svc["train"] or tr.get("cancelled"):
            continue
        if commuter:
            if tr.get("commuterLineID") != sb.train.get("commuterLineID"):
                continue
        elif tr.get("trainType") != sb.train.get("trainType"):
            continue
        rows = tr["timeTableRows"]
        codes = [r["stationShortCode"] for r in rows]
        if frm not in codes or to not in codes:
            continue
        i0 = codes.index(frm)
        i1 = len(codes) - 1 - codes[::-1].index(to)
        if i1 <= i0:
            continue
        r0 = [r for r in rows[i0:i0 + 2] if r["stationShortCode"] == frm and r["type"] == "DEPARTURE"]
        r1 = [r for r in rows[i1 - 1:i1 + 1] if r["stationShortCode"] == to and r["type"] == "ARRIVAL"]
        if not r0 or not r1 or not r0[0].get("commercialTrack") or not r1[0].get("commercialTrack"):
            continue
        t0 = routebake.local_secs(r0[0]["scheduledTime"], sb.date)
        t1 = routebake.local_secs(r1[0]["scheduledTime"], sb.date)
        key = (abs(0.5 * (t0 + t1) - our_mid), tr["trainNumber"])
        if best is None or key < best[0]:
            best = (key, tr)
    return best[1] if best else None


def build_lane(sb, log, vt):
    import routebake
    lane = Lane()
    tr = pick_lane_train(sb)
    if tr is None:
        log("  lane (T15): no opposite-direction train of the same type: no LANE")
        return lane, None
    lane.rep = tr
    log("  lane (T15): opposite track from %s %s %s -> %s (path resolved like ours):"
        % (tr["trainType"], tr["trainNumber"], sb.svc["to"], sb.svc["frm"]))
    rb = routebake.ServiceBake(sb.bk, dict(id="lane", train=tr["trainNumber"], date=sb.date, frm=sb.svc["to"],
                                           to=sb.svc["frm"], consist="", lead=""))
    rb.load_train()
    # the commonest platform track of the opposite-direction trains of this type at each station (one train may use an
    # unusual track: IC 80 runs through Tikkurila on track 2, ours, while most southbound ICs use track 1)
    typ = (lambda t: t.get("commuterLineID") == sb.train.get("commuterLineID")) if sb.svc.get("commuter") else \
        (lambda t: t.get("trainType") == sb.train.get("trainType"))
    votes = {}
    order = dict((x["code"], i) for i, x in enumerate(sb.stations))
    for t in sb.day:
        if t.get("cancelled") or not typ(t) or t["trainNumber"] == sb.svc["train"]:
            continue
        seq = [r for r in t["timeTableRows"] if r["stationShortCode"] in order]
        if len(seq) < 2 or order[seq[0]["stationShortCode"]] <= order[seq[-1]["stationShortCode"]]:
            continue                                  # not opposite to us
        for r in seq:
            if r.get("commercialTrack"):
                vv = votes.setdefault(r["stationShortCode"], {})
                key = (t["trainNumber"], r["commercialTrack"])
                vv[key] = 1
    changed = []
    ours_end = dict((x["code"], x["track"]) for x in (sb.stop_rows[0], sb.stop_rows[-1]))
    for e in rb.tt:
        vv = votes.get(e["code"])
        if not vv or not e["track"]:
            continue
        cnt = {}
        for (n, trk) in vv:
            if ours_end.get(e["code"]) == trk:
                continue                              # at our own terminus platform: not our track (we stand there)
            cnt[trk] = cnt.get(trk, 0) + 1
        if not cnt:
            continue
        top = sorted(cnt.items(), key=lambda kv: (-kv[1], kv[0] != e["track"], kv[0]))[0][0]
        if top != e["track"]:
            changed.append("%s %s->%s (%d of %d trains)" % (e["code"], e["track"], top, cnt[top], sum(cnt.values())))
            e["track"] = top
    if changed:
        log("    lane: commonest opposite-direction tracks used instead of the train's own: " + ", ".join(changed))
    rb.resolve_path()
    rb.build_pieces(rb.route)
    for w in rb.warn:
        log("    lane: " + w)
    lane.tracks = set(p.track.id for p in rb.pieces)
    lane.bake = rb
    samples = []
    n_shared = 0
    n_nochain = 0
    L = sb.length
    for p in rb.pieces:
        ei = p.edge.idx
        if ei in vt.path_edges:
            n_shared += p.length
            continue
        ci = vt.edge_chain.get(ei)
        if ci is None:
            n_nochain += p.length
            continue
        ch = vt.chains[ci]
        for c0, c1, e2, d in ch["spans"]:
            if e2 != ei:
                continue
            for k in range(len(ch["cs"])):
                if c0 - 0.01 <= ch["cs"][k] <= c1 + 0.01:
                    pr = ch["prj"][k]
                    if pr is None or pr[1] > LANE_MAX_LAT:
                        continue
                    if pr[0] < 0.5 or pr[0] > L - 0.5:
                        continue                    # beyond our path ends: the projection is clamped, not lateral
                    samples.append((pr[0], pr[2], ch["dz"][k]))
    samples.sort()
    rows = []
    j = 0
    L = sb.length
    nk = int(L // LANE_STEP)
    for k in range(nk + 1):
        s = k * LANE_STEP
        while j + 1 < len(samples) and samples[j + 1][0] < s:
            j += 1
        if j + 1 >= len(samples) or samples[j][0] > s:
            continue
        a, b = samples[j], samples[j + 1]
        if b[0] - a[0] > LANE_GAP:
            continue
        if abs(b[1] - a[1]) > 1.0 + 0.2 * (b[0] - a[0]):
            continue                            # samples of two different lane bits: no interpolation
        if min(abs(a[1]), abs(b[1])) < LANE_MIN_LAT:
            continue
        t = (s - a[0]) / ((b[0] - a[0]) or 1.0)
        rows.append((mm(s), mm(a[1] + t * (b[1] - a[1])), mm(a[2] + t * (b[2] - a[2]))))
    lane.rows = rows
    lats = [r[1] / 1000.0 for r in rows]
    left = sum(1 for x in lats if x > 0)
    runs = 0
    for i in range(len(rows)):
        if i == 0 or rows[i][0] - rows[i - 1][0] > mm(LANE_STEP):
            runs += 1
    cov = len(rows) * LANE_STEP / 1000.0
    lane.meta = "%s %s %s tr %s -> %s tr %s; %d samples every %.0f m (%.1f km of %.1f km, %d runs)" % (
        tr["trainType"], tr["trainNumber"], sb.svc["to"], rb.tt[0]["track"], sb.svc["frm"], rb.tt[-1]["track"],
        len(rows), LANE_STEP, cov, L / 1000.0, runs)
    log("  lane (T15): %d samples (%.1f km of %.1f km in %d runs), %d on our left / %d on our right; |lateral| "
        "median %.2f m, max %.2f m; |dz| max %.2f m; lane path %.1f km, %.0f m on our own tracks, %.0f m outside the "
        "VTRK corridor"
        % (len(rows), cov, L / 1000.0, runs, left, len(rows) - left,
           sorted(abs(x) for x in lats)[len(lats) // 2] if lats else 0.0, max(abs(x) for x in lats) if lats else 0.0,
           max(abs(r[2]) for r in rows) / 1000.0 if rows else 0.0, rb.length / 1000.0, n_shared, n_nochain))
    # lateral by station, for the log
    for st in sb.stations:
        la = lane.lat_at(st["s"])
        if st["tt"]["commercial"] or st is sb.stations[0] or st is sb.stations[-1]:
            log("    lane at %-4s s=%8.0f: %s" % (st["code"], st["s"], ("%+.2f m" % la) if la is not None else "gap"))
    return lane, rb


# ---- oncoming trains -------------------------------------------------------------------------------------------
def our_trajectory(sb):
    """[(t, s)] of our planned run (stop marks at stops, station references at passes)."""
    out = []
    for i, x in enumerate(sb.stop_rows):
        s = x["s_stop"] if x["kind"] != "P" else x["s_ref"]
        if i == 0:
            s = sb.start_s
        if x["arr"] is not None and i > 0:
            out.append((x["arr"], s))
        if x["dep"] is not None and i < len(sb.stop_rows) - 1:
            out.append((x["dep"], s))
    if not out or out[-1][1] != sb.end_s:
        out.append((sb.stop_rows[-1]["arr"], sb.end_s))
    out.sort()
    return out


def interp_ts(pts, t):
    """s at time t on a [(t, s)] trajectory, clamped at the ends."""
    if t <= pts[0][0]:
        return pts[0][1]
    if t >= pts[-1][0]:
        return pts[-1][1]
    lo, hi = 0, len(pts) - 1
    while hi - lo > 1:
        m = (lo + hi) // 2
        if pts[m][0] <= t:
            lo = m
        else:
            hi = m
    a, b = pts[lo], pts[hi]
    if b[0] == a[0]:
        return b[1]
    return a[1] + (b[1] - a[1]) * (t - a[0]) / float(b[0] - a[0])


class Traffic(object):
    def __init__(self, sb, log, vt):
        self.sb = sb
        self.bk = sb.bk
        self.inf = sb.inf
        self.log = log
        self.vt = vt
        self.lane = Lane()
        self.oncoming = []
        self.parked = []

    @property
    def lane_meta(self):
        return self.lane.meta

    # ---- platform helpers ----------------------------------------------------------------------------------
    def plat_extent(self, pl):
        """platform -> (p0, p1) path s extent of its outline projected onto our path, or None."""
        ss = []
        for ring in pl.get("geometria") or []:
            for q in ring:
                pr = self.sb.path_project(q, 200.0)
                if pr is not None:
                    ss.append(pr[0])
        if len(ss) < 2:
            return None
        return min(ss), max(ss)

    def track_lateral(self, tid, s):
        """signed lateral offset (m, + = left) of Infra track tid from our path at s, or None (> 60 m)."""
        t = self.inf.tracks.get(tid)
        if t is None:
            return None
        x, y = self.sb.path_point(s)
        d, dist, _ = t.poly.project((x, y))
        if dist > LANE_MAX_LAT:
            return None
        qx, qy = t.poly.point(d)
        hx, hy = self.sb.path_heading(s)
        return hx * (qy - y) - hy * (qx - x)

    def front_at_platform(self, ext, length, arriving_end, departing_start):
        """front s (m) of a train moving towards decreasing s standing at a platform spanning ext = (p0, p1)."""
        p0, p1 = ext
        L = self.sb.length
        dead0, dead1 = self.sb.path_ends_dead
        if dead0 and p0 < 60.0 and arriving_end:
            return p0 + 10.0                     # buffer at low s (HKI on a northbound path): stop 10 m before it
        if dead1 and L - p1 < 60.0 and departing_start:
            return max(p0 + 5.0, p1 - 10.0 - length)   # buffer at high s: rear 10 m from it
        c = 0.5 * (p0 + p1)
        return max(p0 + 5.0, c - 0.5 * length)  # elsewhere: centred on the platform

    # ---- oncoming ------------------------------------------------------------------------------------------------
    def build_oncoming(self):
        sb = self.sb
        lane = self.lane
        import routebake
        st_s = dict((x["code"], x["s"]) for x in sb.stations)
        end_codes = set([sb.stations[0]["code"], sb.stations[-1]["code"]])
        ours = our_trajectory(sb)
        t_lo, t_hi = ours[0][0] - MEET_BEFORE, ours[-1][0] + MEET_AFTER
        commuter = bool(sb.svc.get("commuter"))
        L = sb.length
        out = []
        stats = dict(cand=0, cut=0, nopos=0, nomeet=0)
        for tr in sb.day:
            if tr["trainNumber"] == sb.svc["train"] or tr.get("cancelled"):
                continue
            rows = tr["timeTableRows"]
            codes = [r["stationShortCode"] for r in rows]
            pts = []
            for r in rows:
                c = r["stationShortCode"]
                if c not in st_s or r.get("cancelled"):
                    continue
                if not pts or pts[-1]["code"] != c:
                    pts.append(dict(code=c, s=st_s[c], arr=None, dep=None, track="", stops=False))
                q = pts[-1]
                tm = routebake.local_secs(r["scheduledTime"], sb.date)
                if r["type"] == "ARRIVAL":
                    q["arr"] = tm
                else:
                    q["dep"] = tm
                if r.get("commercialTrack"):
                    q["track"] = r["commercialTrack"]
                if r.get("trainStopping"):
                    q["stops"] = True
            if len(pts) < 2:
                continue
            if not all(pts[i + 1]["s"] < pts[i]["s"] for i in range(len(pts) - 1)):
                continue                          # not opposite to us
            times = [t for q in pts for t in (q["arr"], q["dep"]) if t is not None]
            if max(times) + DWELL_TERM < t_lo or min(times) - DWELL_TERM > t_hi:
                continue
            stats["cand"] += 1
            # on the lane? platform tracks at the stations (not at our end stations: termini, other platforms)
            for q in pts:
                q["match"] = None
                q["plat"] = None
                if not q["track"]:
                    continue
                pl = self.bk.find_platform(q["code"], q["track"])
                if pl is None:
                    continue
                q["plat"] = pl
                if q["code"] in end_codes:
                    continue
                tids = set(pl.get("raiteet", []))
                if tids & lane.tracks:
                    q["match"] = True
                    continue
                la = lane.lat_at(q["s"])
                if la is None:
                    continue
                lts = [self.track_lateral(tid, q["s"]) for tid in tids]
                lts = [x for x in lts if x is not None]
                if lts and min(abs(x - la) for x in lts) <= NEAR_LANE:
                    continue                      # side platform track next to the lane: drawn on the lane
                q["match"] = False
            run, best = [], []
            for q in pts:
                if q["match"] is False:
                    if len(run) > len(best):
                        best = run
                    run = []
                else:
                    run.append(q)
            if len(run) > len(best):
                best = run
            if len(best) < len(pts):
                stats["cut"] += 1
            if len(best) < 2:
                continue
            cat = tr.get("trainCategory", "")
            line = tr.get("commuterLineID") or ""
            pos = any(q["match"] for q in best)
            if commuter:
                ok = pos
            else:
                ok = pos or cat in ("Long-distance", "Cargo") or line in LD_LINES
            if not ok:
                stats["nopos"] += 1
                continue
            # composition, models
            idx = codes.index(best[0]["code"])
            js = section_for(sb.comps.get(tr["trainNumber"]), codes, idx)
            models, ln = consist_models(js, cat == "Cargo")
            if not models:
                models = {"Commuter": "sm4x2", "Cargo": "dr16+wagon_boxx12"}.get(cat, "sr2+ed+ed+ed+ed+edo")
            if not ln:
                ln = int(round(models_len(models)))
            # points (t, front s)
            tp = []
            for qi, q in enumerate(best):
                origin = (q["code"] == codes[0])
                dest = (q["code"] == codes[-1])
                s = q["s"]
                stops = q["stops"] and (q["arr"] is not None or q["dep"] is not None)
                if stops and q["plat"] is not None:
                    ext = self.plat_extent(q["plat"])
                    if ext is not None:
                        s = self.front_at_platform(ext, ln, dest, origin)
                # standing time at its own origin / destination platform in our stretch: only on the lane's own
                # platform track (a train at another platform track of a terminus is drawn on the lane: keep it short)
                on_lane_track = q["plat"] is not None and bool(set(q["plat"].get("raiteet", [])) & lane.tracks)
                dwell = DWELL_TERM if on_lane_track else 0
                if stops or origin or dest:
                    if origin and q["dep"] is not None and dwell:
                        tp.append((q["dep"] - dwell, s))
                    if q["arr"] is not None:
                        tp.append((q["arr"], s))
                    if q["dep"] is not None:
                        tp.append((q["dep"], s))
                    if dest and q["arr"] is not None and dwell:
                        tp.append((q["arr"] + dwell, s))
                else:
                    t = q["dep"] if q["dep"] is not None else q["arr"]
                    tp.append((t, s))
            tp.sort(key=lambda x: x[0])
            clean = []
            for t, s in tp:
                if clean:
                    s = min(s, clean[-1][1])
                    if t <= clean[-1][0]:
                        if s == clean[-1][1]:
                            continue
                        t = clean[-1][0] + 1
                clean.append((t, s))
            tp = clean
            if len(tp) < 2:
                continue
            # entry / exit where the train runs on beyond our path ends
            # (only at our end stations: a train that joins or leaves at a junction such as Kytomaa, the Lahti line,
            # appears / disappears there)
            first_code, last_code = best[0]["code"], best[-1]["code"]
            if first_code != codes[0] and first_code == sb.stations[-1]["code"] and L - tp[0][1] > 50.0:
                v = leg_speed(tp, 0)
                tp.insert(0, (int(tp[0][0] - (L - tp[0][1]) / v), L))
            if last_code != codes[-1] and last_code == sb.stations[0]["code"] and tp[-1][1] > 50.0:
                v = leg_speed(tp, -1)
                tp.append((int(tp[-1][0] + tp[-1][1] / v + 0.999), 0.0))
            # meet us (sign change of their s - our s) or come within MEET_NEAR
            a = max(tp[0][0], t_lo)
            b = min(tp[-1][0], t_hi)
            if b < a:
                stats["nomeet"] += 1
                continue
            dmin, dmax, near = 1e30, -1e30, 1e30
            t = a
            while True:
                d = interp_ts(tp, t) - interp_ts(ours, t)
                dmin = min(dmin, d)
                dmax = max(dmax, d)
                near = min(near, abs(d))
                if t >= b:
                    break
                t = min(b, t + 5)
            if not (dmin < 0.0 < dmax or near < MEET_NEAR):
                stats["nomeet"] += 1
                continue
            if len(tp) > MAX_PTS:
                raise RuntimeError("oncoming %s: %d points" % (tr["trainNumber"], len(tp)))
            kind = line or tr.get("trainType", "")
            off = sum(1 for q in best if q["plat"] is not None and q["stops"] and
                      not set(q["plat"].get("raiteet", [])) & lane.tracks)
            out.append(dict(train=str(tr["trainNumber"]), kind=kind, len_m=ln, models=models, pts=tp, cat=cat,
                            span=(best[0]["code"], best[-1]["code"]), pos=pos, off=off))
        out.sort(key=lambda o: (o["pts"][0][0], o["train"]))
        self.oncoming = out
        self.on_stats = stats
        self.check_overlaps()
        log = self.log
        log("  oncoming (T15): %d trains (%d candidates in the time window, %d cut at a station off the lane, %d not "
            "on the lane, %d never meet us): %s"
            % (len(out), stats["cand"], stats["cut"], stats["nopos"], stats["nomeet"],
               ", ".join("%s%s" % (o["kind"], o["train"]) for o in out)))
        for o in out:
            log("    oncoming %-5s %-3s %3d m %-26s %s..%s %s..%s, %d pts" % (
                o["train"], o["kind"], o["len_m"], o["models"], o["span"][0], o["span"][1],
                hms_(o["pts"][0][0]), hms_(o["pts"][-1][0]), len(o["pts"])))

    VIS_DIST = 3000.0        # m: an overlap this close to our planned position is visible

    def check_overlaps(self):
        """Two oncoming trains drawn on the lane at the same time and place (bodies [s, s + len] intersect), sampled
        every 10 s. They are on different platform tracks of a station in reality (the lane is one track). Overlaps
        within VIS_DIST of our planned position would be seen: the train that stands at a platform track off the lane
        (else the later one) is dropped. Others (far from us) are only counted."""
        ours = our_trajectory(self.sb)
        n_far = 0
        dropped = []
        on = self.oncoming
        changed = True
        while changed:
            changed = False
            for i in range(len(on)):
                for j in range(i + 1, len(on)):
                    a, b = on[i]["pts"], on[j]["pts"]
                    t0 = max(a[0][0], b[0][0])
                    t1 = min(a[-1][0], b[-1][0])
                    t = t0
                    hit = None
                    while t <= t1:
                        sa, sb_ = interp_ts(a, t), interp_ts(b, t)
                        ov = min(sa + on[i]["len_m"], sb_ + on[j]["len_m"]) - max(sa, sb_)
                        if ov > 0:
                            vis = abs(min(sa, sb_) - interp_ts(ours, t)) < self.VIS_DIST
                            if vis:
                                hit = (t, sa, ov)
                                break
                            if hit is None:
                                hit = False
                        t += 10
                    if hit is False:
                        n_far += 1
                    elif hit:
                        k = j if (on[j]["off"] >= on[i]["off"]) else i
                        dropped.append("%s (with %s at %s, s=%.0f, %.0f m)" % (
                            on[k]["train"], on[i + j - k]["train"], hms_(hit[0]), hit[1], hit[2]))
                        del on[k]
                        changed = True
                        break
                if changed:
                    break
        self.overlaps = (n_far, dropped)
        self.log("  oncoming (T15): overlaps on the lane: %d pairs far from us (kept), %d dropped where we would see "
                 "them%s" % (n_far, len(dropped), (": " + "; ".join(dropped)) if dropped else ""))

    # ---- parked ----------------------------------------------------------------------------------------------------
    PLACES = [
        # place, track name prefixes, platform tracks only, consists (front to back), max count
        ("HKI", ("HKI ",), True, ["edo+ed+ed+ed+ed+ed+sr2", "sm4x2", "sm5x2", "edo+ed+ed+ed+ed+sr2"], 3),
        ("ILR", ("ILR",), False, ["sm3", "ed+ed+ed+ed+ed+edo", "sm5x2", "sm4x2"], 4),
        ("PSL", ("PSLT", "PAU"), False, ["dr16+wagon_boxx8"], 1),
        ("TKL", ("TKL ",), False, ["sm4x2"], 1),
        ("RI", ("RILA", "RIT"), False, ["dr16+wagon_logx12", "sr3+wagon_tankx14", "sr3+wagon_boxx10",
                                        "dr16+wagon_openx8"], 4),
        # T21: Lahti (only the Lahti-line services come within 60 m of these): commuter / IC sets on the other platform
        # tracks, freight and stabled stock on the yard tracks around the station
        ("LH", ("LH 702", "LH 703", "LH 704", "LH 701"), True, ["sm4x2", "edo+ed+ed+ed+ed+sr2", "sm4"], 2),
        ("LHY", ("LH 7",), False, ["sr3+wagon_boxx10", "dr16+wagon_tankx12", "sm4x2", "dr16+wagon_logx10"], 3),
    ]
    PARK_MIN_LAT = 4.0       # m from our centreline (never next to us on our own track)
    PARK_LANE_GAP = 3.5      # m from the lane centreline
    PARK_SPREAD = 1.0        # m: max change of the lateral offset over the consist (straight, parallel stretch)

    def build_parked(self):
        sb = self.sb
        vt = self.vt
        lane = self.lane
        chosen = []
        names = {}
        for place, prefixes, plat_only, consists, nmax in self.PLACES:
            cands = []
            for ti, src in enumerate(vt.track_src):
                tn = sorted(self.inf.tracks[t].name for t in src["tids"] if t in self.inf.tracks)
                if not tn or not any(n.startswith(p) for n in tn for p in prefixes):
                    continue
                if src["tids"] & lane.tracks:
                    continue
                if plat_only and not src["flags"] & 0x0400:
                    continue
                if not plat_only and src["flags"] & 0x0400:
                    continue
                ch = vt.chains[src["chain"]]
                smp = []
                for k in range(src["k0"], src["k1"] + 1):
                    pr = ch["prj"][k]
                    if pr is None or pr[1] > LANE_MAX_LAT:
                        smp.append(None)
                    else:
                        smp.append((pr[0], pr[2]))
                cands.append((ti, tn[0], smp))
            # deterministic order: by |lateral| at the track's middle, then name
            def mid_lat(c):
                v = [x for x in c[2] if x is not None]
                return abs(v[len(v) // 2][1]) if v else 99.0
            cands.sort(key=lambda c: (mid_lat(c), c[1], c[0]))
            k = 0
            placed = 0
            rot = int(sb.svc["train"]) % len(consists)
            for ti, tname, smp in cands:
                if placed >= nmax:
                    break
                # the next consist of the place's list that fits on this track (list rotated by the train number)
                for kk in range(len(consists)):
                    models = consists[(rot + k + kk) % len(consists)]
                    Lc = models_len(models)
                    spot = self.find_spot(smp, Lc, place, chosen)
                    if spot is not None:
                        break
                if spot is None:
                    continue
                s_front, lat, dr, s_lo, s_hi = spot
                chosen.append(dict(models=models, s_front=s_front, lat=lat, dir=dr, s_lo=s_lo, s_hi=s_hi, place=place,
                                   track=tname, len=Lc))
                k += kk + 1
                placed += 1
            names[place] = placed
        chosen.sort(key=lambda p: (p["s_front"], p["lat"]))
        self.parked = chosen
        self.log("  parked (T15): %d consists (%s)" % (len(chosen), ", ".join("%s %d" % (p, names[p]) for p, _, _, _, _
                                                                          in self.PLACES if names.get(p))))
        for p in chosen:
            self.log("    parked %-24s %-4s track %-12s front s=%8.1f lateral %+6.2f m dir %+d (%.0f m)" % (
                p["models"], p["place"], p["track"], p["s_front"], p["lat"], p["dir"], p["len"]))

    def find_spot(self, smp, Lc, place, chosen):
        """a stretch of the track samples [(s, lat) | None] that is parallel to our path (s steps ~ the chain steps,
        lateral spread < PARK_SPREAD), away from our track and the lane, longer than the consist + 20 m. Returns
        (s_front, lateral, dir, s_lo, s_hi) or None. At Helsinki platforms the consist stands at the buffer end
        (10 m from it, facing it); elsewhere centred in the longest such stretch."""
        sb = self.sb
        lane = self.lane
        runs = []
        cur = []
        for x in smp:
            ok = x is not None and abs(x[1]) >= self.PARK_MIN_LAT
            if ok:
                la = lane.lat_at(x[0])
                if la is not None and abs(x[1] - la) < self.PARK_LANE_GAP:
                    ok = False
            if ok and cur:
                ds = x[0] - cur[-1][0]
                if not (2.0 < abs(ds) < 8.0) or abs(x[1] - cur[-1][1]) > 0.3:
                    ok = False
                    runs.append(cur)
                    cur = []
            if ok:
                cur.append(x)
            elif cur:
                runs.append(cur)
                cur = []
        if cur:
            runs.append(cur)
        best = None
        for r in runs:
            r = sorted(r)
            span = r[-1][0] - r[0][0]
            if span < Lc + 20.0:
                continue
            # windows of length Lc with lateral spread < PARK_SPREAD
            if place == "HKI":
                if sb.path_ends_dead[0] and r[0][0] < 600.0:
                    lo = r[0][0] + 10.0
                    cand = (lo, lo + Lc, lo, -1)                 # front at the buffer end, facing it
                elif sb.path_ends_dead[1] and sb.length - r[-1][0] < 600.0:
                    hi = r[-1][0] - 10.0
                    cand = (hi - Lc, hi, hi, +1)
                else:
                    continue
            else:
                c = 0.5 * (r[0][0] + r[-1][0])
                cand = (c - 0.5 * Lc, c + 0.5 * Lc, c + 0.5 * Lc, +1 if int(c) % 2 else -1)
                if cand[3] < 0:
                    cand = (cand[0], cand[1], cand[0], -1)
            lo, hi, front, dr = cand
            w = [x for x in r if lo - 2.5 <= x[0] <= hi + 2.5]
            if len(w) < 2:
                continue
            spread = max(x[1] for x in w) - min(x[1] for x in w)
            if spread > self.PARK_SPREAD:
                continue
            lat = sum(x[1] for x in w) / len(w)
            clash = False
            for p in chosen:
                if p["s_lo"] - 10.0 < hi and lo < p["s_hi"] + 10.0 and abs(p["lat"] - lat) < 4.0:
                    clash = True
            if clash:
                continue
            key = span
            if best is None or key > best[0]:
                best = (key, (front, lat, dr, lo, hi))
        return best[1] if best else None

    # ---- output ---------------------------------------------------------------------------------------------------
    def svc_lines(self, hms):
        L = []
        L.append("# T15 traffic (drawing only). oncoming TRAIN KIND LEN_M MODELS | HH:MM:SS FRONT_S | ...: an opposite-"
                 "direction train on the LANE, front s decreasing with time")
        for o in self.oncoming:
            L.append("oncoming %s %s %d %s %s" % (o["train"], o["kind"] or "-", o["len_m"], o["models"],
                                                  " ".join("| %s %d" % (hms(int(t)), mm(s)) for t, s in o["pts"])))
        L.append("# parked MODELS S_FRONT_MM LATERAL_MM DIR (+1 = front faces increasing s)")
        for p in self.parked:
            L.append("parked %s %d %d %+d" % (p["models"], mm(p["s_front"]), mm(p["lat"]), p["dir"]))
        return L


def leg_speed(tp, which):
    """speed (m/s) of the first (which = 0) or last (-1) moving leg of a [(t, s)] list, clamped."""
    rng = range(len(tp) - 1) if which == 0 else range(len(tp) - 2, -1, -1)
    for i in rng:
        dt = tp[i + 1][0] - tp[i][0]
        ds = tp[i][1] - tp[i + 1][1]
        if ds > 50.0 and dt > 0:
            return max(V_MIN, min(V_MAX, ds / dt))
    return 20.0


def hms_(t):
    t = int(t)
    return "%02d:%02d:%02d" % (t // 3600, t // 60 % 60, t % 60)


def build(sb, log, vt):
    tr = Traffic(sb, log, vt)
    lane, rb = build_lane(sb, log, vt)
    tr.lane = lane
    tr.build_oncoming()
    tr.build_parked()
    sb.traffic = tr
    return tr
