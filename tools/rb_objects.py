"""rb_objects.py - second half of routebake: lineside objects, generated signs, stations, geometry,
ghost trains, and writing the .rrp/.svc. Rules are documented in docs/BAKE_NOTES.md."""
import json
import math
import os
import time

import rb_infra
import rrp

T = rrp.OBJ
TRAIN_SIG = (T["SIG_MAIN"], T["SIG_COMBINED"], T["SIG_BLOCK"])
ANY_SIG = TRAIN_SIG + (T["SIG_DISTANT"],)
SIDE_OFFSET = 2.8          # m, default lateral offset of a signal/sign from the track centreline
SIGN_OFFSET = 2.5


def mm(x):
    return int(round(x * 1000.0))


# ---- WGS84 -> ETRS-TM35FIN (for matching OSM nodes to Infra signals) -------------------------------
def wgs84_to_tm35(lat, lon):
    a = 6378137.0
    f = 1 / 298.257222101
    k0 = 0.9996
    e2 = f * (2 - f)
    ep2 = e2 / (1 - e2)
    phi = math.radians(lat)
    lam = math.radians(lon) - math.radians(27.0)
    n = a / math.sqrt(1 - e2 * math.sin(phi) ** 2)
    t = math.tan(phi) ** 2
    c = ep2 * math.cos(phi) ** 2
    A = lam * math.cos(phi)
    m = a * ((1 - e2 / 4 - 3 * e2 ** 2 / 64 - 5 * e2 ** 3 / 256) * phi
             - (3 * e2 / 8 + 3 * e2 ** 2 / 32 + 45 * e2 ** 3 / 1024) * math.sin(2 * phi)
             + (15 * e2 ** 2 / 256 + 45 * e2 ** 3 / 1024) * math.sin(4 * phi)
             - (35 * e2 ** 3 / 3072) * math.sin(6 * phi))
    x = k0 * n * (A + (1 - t + c) * A ** 3 / 6 + (5 - 18 * t + t * t + 72 * c - 58 * ep2) * A ** 5 / 120) + 500000.0
    y = k0 * (m + n * math.tan(phi) * (A * A / 2 + (5 - t + 9 * c + 4 * c * c) * A ** 4 / 24
                                       + (61 - 58 * t + t * t + 600 * c - 330 * ep2) * A ** 6 / 720))
    return x, y


OSM_STATE_BITS = {"FI:Po0": rrp.ASP_SEIS, "FI:Po1": rrp.ASP_AJA, "FI:Po2": rrp.ASP_AJA35,
                  "FI:Eo0": rrp.ASP_ODOTA_SEIS, "FI:Eo1": rrp.ASP_ODOTA_AJA, "FI:Eo2": rrp.ASP_ODOTA_AJA35}


def load_osm(cache, corridors=("hki_ri",)):
    """ref -> list of (x, y, main_bits or None, distant_bits or None). Lookup only, never shipped.
    T21: one Overpass file per corridor (osm/signals_<corridor>.json), merged in corridor order."""
    out = {}
    elems = []
    for c in corridors:
        fn = os.path.join(cache, "osm", "signals_%s.json" % c)
        if not os.path.exists(fn):
            continue
        with open(fn, "rb") as f:
            d = json.loads(f.read().decode("utf-8"))
        elems.extend(d.get("elements", []))
    seen = set()
    for e in elems:
        if e.get("id") is not None:
            if e["id"] in seen:
                continue            # a node in both corridor boxes
            seen.add(e["id"])
        tg = e.get("tags", {})
        ref = tg.get("ref")
        if not ref or "lat" not in e:
            continue
        mainb = None
        distb = None
        for k, v in tg.items():
            if not k.endswith(":states"):
                continue
            bits = 0
            for st in v.split(";"):
                bits |= OSM_STATE_BITS.get(st.strip(), 0)
            if k.startswith("railway:signal:main") or k.startswith("railway:signal:combined"):
                mainb = (mainb or 0) | (bits & 0x0f)
                if k.startswith("railway:signal:combined"):
                    distb = (distb or 0) | (bits & 0xf0)
            elif k.startswith("railway:signal:distant"):
                distb = (distb or 0) | (bits & 0xf0)
        if mainb is None and distb is None:
            continue
        x, y = wgs84_to_tm35(e["lat"], e["lon"])
        out.setdefault(ref, []).append((x, y, mainb, distb))
    return out


# =====================================================================================================
class ObjBuilder(object):
    def __init__(self, sb, log):
        self.sb = sb
        self.bk = sb.bk
        self.inf = sb.inf
        self.log = log
        self.objs = []
        self.stats = {}

    def add(self, s, typ, name=None, aspects=0, flags=0, aux=0, aux2=0, lat=None, key=None):
        if s < 0 or s > self.sb.length:
            return None
        if lat is None:
            lat = SIGN_OFFSET * (1 if flags & rrp.F_LEFT else -1)
        o = dict(s=s, type=T[typ] if isinstance(typ, str) else typ, name=name, aspects=aspects, flags=flags,
                 aux=aux, aux2=aux2, lat=lat, key=key)
        self.objs.append(o)
        return o

    # ---- elements on the path tracks ------------------------------------------------------------
    def path_elements(self, kinds):
        """yield (eid, el, piece, s, left_offset) for elements of the given tyyppi on the path tracks."""
        seen = set()
        for p in self.sb.pieces:
            for eid in self.bk.track_elems.get(p.track.id, []):
                if eid in seen:
                    continue
                el = self.inf.elements[eid]
                if el["tyyppi"] not in kinds:
                    continue
                d, dist, left = self.inf.element_d(eid, p.track.id)
                if not p.contains_d(d, 0.3):
                    continue
                seen.add(eid)
                yield eid, el, p, p.s_of(d), left * p.dir

    def signals(self):
        osm = load_osm(rb_infra.CACHE, self.inf.corridors)
        unknown = {}
        nosm = 0
        n_dir_unknown = 0
        for eid, el, p, s, left in self.path_elements(("opastin",)):
            op = el.get("opastin") or {}
            ty = op.get("tyyppi")
            tname = self.sb_sigmap().get(ty)
            if tname is None:
                unknown[ty] = unknown.get(ty, 0) + 1
                continue
            f = self.bk.facing_sign(el, p.track) * p.dir
            if f == 0:
                n_dir_unknown += 1
            flags = 0
            back = f < 0
            if back:
                flags |= rrp.F_BACKSIDE
            side_left = (op.get("puoli") == "vasen") != back       # physical side seen in our direction
            lat = left
            if abs(lat) < 0.5:
                lat = SIDE_OFFSET if side_left else -SIDE_OFFSET
            if lat > 0:
                flags |= rrp.F_LEFT
            o = self.add(s, tname, name=el.get("nimi"), flags=flags, lat=lat, key=eid)
            if o is not None:
                o["sigtype"] = ty
                o["xy"] = el["geometria"]
                if tname in ("SIG_MAIN", "SIG_COMBINED", "SIG_BLOCK", "SIG_DISTANT") and not back:
                    m = self.osm_match(osm, el)
                    if m:
                        o["osm"] = m
                        nosm += 1
        self.stats["signals_osm_matched"] = nosm
        if unknown:
            self.log("  signal types skipped: %s" % unknown)
        if n_dir_unknown:
            self.log("  %d signals with unknown direction (treated as ours)" % n_dir_unknown)

    def sb_sigmap(self):
        import routebake
        return routebake.SIG_MAP

    @staticmethod
    def osm_match(osm, el):
        cands = osm.get(el.get("nimi") or "", [])
        g = el["geometria"]
        best = None
        for x, y, mb, db in cands:
            d = math.hypot(x - g[0], y - g[1])
            if d < 60 and (best is None or d < best[0]):
                best = (d, mb, db)
        return best

    def other_track_signals(self):
        """train signals of parallel tracks facing our way, within 25 m (visual only)."""
        on_path = set(p.track.id for p in self.sb.pieces)
        n = 0
        for eid, el in self.inf.elements.items():
            if el["tyyppi"] != "opastin":
                continue
            tname = self.sb_sigmap().get((el.get("opastin") or {}).get("tyyppi"))
            if tname not in ("SIG_MAIN", "SIG_COMBINED", "SIG_BLOCK", "SIG_DISTANT"):
                continue
            tids = [t for t in el.get("raiteet", []) if t in self.inf.tracks]
            if not tids or any(t in on_path for t in tids):
                continue
            g = el.get("geometria")
            pr = self.sb.path_project(g, 25.0)
            if pr is None:
                continue
            s, dist, left = pr
            t2 = self.inf.tracks[tids[0]]
            d2 = self.inf.element_d(eid, t2.id)[0]
            fs = self.bk.facing_sign(el, t2)
            if fs == 0:
                continue
            hx, hy = t2.poly.heading(d2)
            px, py = self.sb.path_heading(s)
            if (hx * px + hy * py) * fs < 0.8:
                continue
            flags = rrp.F_OTHER_TRACK | (rrp.F_LEFT if left > 0 else 0)
            self.add(s, tname, name=el.get("nimi"), flags=flags, lat=left, key=eid,
                     aspects=default_aspects(T[tname], False, False))
            n += 1
        self.stats["other_track_signals"] = n

    def balises(self):
        raw = []
        for eid, el, p, s, left in self.path_elements(("baliisi",)):
            f = self.bk.facing_sign(el, p.track) * p.dir
            if f < 0:
                continue
            ty = (el.get("baliisi") or {}).get("tyyppi")
            raw.append((s, el.get("nimi"), {"tavallinen": 0, "toistopiste": 1, "kiintea": 2}.get(ty, 3)))
        raw.sort()
        groups = []
        for s, name, ty in raw:
            if groups and s - groups[-1][2] <= 8.0 and groups[-1][3] == ty:
                groups[-1][2] = s
                groups[-1][4] += 1
                continue
            groups.append([s, name, s, ty, 1])
        for s, name, s_last, ty, n in groups:
            o = self.add(s, "BALISE_GROUP", name=name, aux=-1, aux2=ty, lat=0.0)
            if o is not None:
                o["n_balises"] = n
        self.stats["balises"] = len(raw)
        self.stats["balise_groups"] = len(groups)
        self.stats["single_balise_groups"] = sum(1 for g in groups if g[4] == 1)

    def switches(self):
        n = 0
        for p in self.sb.pieces:
            info = p.trans_in
            if not info or not info.get("switch"):
                continue
            node = self.sb.g.nodes[info["node"]]
            sw = node.switch
            v = (sw.get("vaihde") or {}).get("nopeus") or 0
            flags = rrp.F_DIVERGING if info.get("diverging") else 0
            self.add(p.s0, "SWITCH", name=sw.get("nimi"), flags=flags, aux=int(v), aux2=0 if info.get("facing") else 1,
                     lat=0.0)
            n += 1
        self.stats["switches"] = n

    def misc_elements(self):
        cnt = {}
        for eid, el, p, s, left in self.path_elements(("puskin", "erotusjakso", "sahkoistyspaattyy", "seislevy",
                                                       "ryhmityseristin")):
            ty = el["tyyppi"]
            cnt[ty] = cnt.get(ty, 0) + 1
            if ty == "puskin":
                self.add(s, "BUFFER_STOP", lat=0.0)
            elif ty == "erotusjakso":
                self.add(s, "NEUTRAL_SECTION", name=el.get("nimi"), aux=0, lat=0.0)
            elif ty == "sahkoistyspaattyy":
                self.add(s, "WIRE_END", lat=-SIGN_OFFSET)
            elif ty == "seislevy":                    # T-150B/T-151A (no direction in the data)
                self.add(s, "STOP_BOARD", name=el.get("nimi"), lat=-SIGN_OFFSET)
            elif ty == "ryhmityseristin":             # T-126 group isolator (point)
                self.add(s, "GROUP_ISOLATOR", name=el.get("nimi"), lat=0.0)
        self.stats.update(("elem_" + k, v) for k, v in cnt.items())

    def station_borders(self):
        n = 0
        for eid, el, p, s, left in self.path_elements(("liikennepaikanraja",)):
            sts = [self.bk.sta_by_id.get(x) for x in el.get("rautatieliikennepaikat", [])]
            sts = [x for x in sts if x]
            if not sts:
                continue
            ahead = self.sb.path_point(s + 25.0)
            behind = self.sb.path_point(s - 25.0)
            entered = None
            left_st = None
            for st in sts:
                poly = st.get("geometria")
                ina = point_in_area(ahead, poly)
                inb = point_in_area(behind, poly)
                if ina and not inb:
                    entered = st
                elif inb and not ina:
                    left_st = st
            if entered is not None:
                self.add(s, "STATION_START", name=entered["nimi"], flags=rrp.F_GENERATED,
                         aux=self.sb.station_index_for(entered["tunniste"]), lat=-SIGN_OFFSET, key="lpr" + eid)
                n += 1
            elif left_st is not None:
                self.add(s, "STATION_END", name=left_st["nimi"], flags=rrp.F_GENERATED,
                         aux=self.sb.station_index_for(left_st["tunniste"]), lat=-SIGN_OFFSET, key="lpr" + eid)
                n += 1
        self.stats["station_borders"] = n

    def crossings(self):
        n = 0
        on_path = set(p.track.id for p in self.sb.pieces)
        for c in self.inf.crossings.values():
            for lk in c.get("leikkaukset", []):
                tids = [t for t in lk.get("raiteet", []) if t in on_path]
                if not tids:
                    continue
                pr = self.sb.path_project(lk["piste"], 10.0)
                if pr is None:
                    continue
                w = c.get("varoituslaitos") or ""
                barrier = 1 if ("puomi" in w.lower() or "varoituslaitos" in w.lower()) else 0
                self.add(pr[0], "LEVEL_CROSSING", name=c.get("nimi") or c.get("tunnus"), aux=barrier, lat=0.0)
                n += 1
                break
        self.stats["level_crossings"] = n

    def structures(self):
        on_path = dict((p.track.id, p) for p in self.sb.pieces)
        nb = nt = 0
        for layer, typ in ((self.inf.bridges, "BRIDGE"), (self.inf.tunnels, "TUNNEL")):
            for b in layer.values():
                for tid in b.get("ylittavatRaiteet", []):
                    if tid not in on_path:
                        continue
                    t = self.inf.tracks[tid]
                    best = None
                    for kv in b.get("ratakmvalit", []):
                        iv = t.interval(kv)
                        if iv:
                            best = iv
                            break
                    if best is None:
                        continue
                    ss = []
                    for d in best:
                        r = self.sb.s_of_track_d(tid, d, 1.0)
                        if r:
                            ss.append(r[0])
                    if not ss:
                        continue
                    s0, s1 = min(ss), max(ss)
                    if len(ss) == 1:
                        s1 = s0 + (best[1] - best[0])
                    self.add(s0, typ, name=b.get("nimi"), aux=mm(max(1.0, s1 - s0)), lat=0.0)
                    if typ == "BRIDGE":
                        nb += 1
                    else:
                        nt += 1
                    break
        self.stats["bridges"] = nb
        self.stats["tunnels"] = nt

    def km_posts(self):
        n = 0
        seen = set()
        for k in self.inf.kmposts.values():
            g = k.get("geometria")
            if not g:
                continue
            pr = self.sb.path_project(g, 25.0)
            if pr is None:
                continue
            key = (k.get("ratanumero"), k.get("ratakm"))
            if key in seen:
                continue
            seen.add(key)
            rn = k.get("ratanumero") or ""
            pc = [q for q in self.sb.pieces if q.s0 - 1.0 <= pr[0] <= q.s0 + q.length + 1.0]
            if pc and not any(rn in q.track.fit for q in pc):
                continue                         # km post of another line nearby
            self.add(pr[0], "KM_POST", aux=int(k.get("ratakm", 0)), aux2=int(rn) if rn.isdigit() else -1,
                     lat=pr[2] if abs(pr[2]) > 0.5 else -SIGN_OFFSET, flags=rrp.F_LEFT if pr[2] > 0.5 else 0)
            n += 1
        self.stats["km_posts"] = n

    # ---- platforms, stop marks, platform boards ----------------------------------------------------
    def platforms(self):
        on_path = set(p.track.id for p in self.sb.pieces)
        res = []
        for pl in self.inf.platforms.values():
            tids = [t for t in pl.get("raiteet", []) if t in on_path]
            if not tids:
                continue
            tid = tids[0]
            t = self.inf.tracks[tid]
            iv = None
            for kv in pl.get("ratakmvalit", []):
                iv = t.interval(kv)
                if iv:
                    break
            if iv is None:
                continue
            ss = []
            for d in iv:
                r = self.sb.s_of_track_d(tid, d, 2.0)
                if r:
                    ss.append(r[0])
            if len(ss) < 2:
                # platform partly off the path: clip to the pieces on its track
                for p in self.sb.pieces:
                    if p.track.id == tid:
                        lo, hi = max(iv[0], min(p.d_from, p.d_to)), min(iv[1], max(p.d_from, p.d_to))
                        if hi > lo:
                            ss += [p.s_of(lo), p.s_of(hi)]
            if len(ss) < 2:
                continue
            s0, s1 = min(ss), max(ss)
            g = pl["geometria"][0]
            cx = sum(q[0] for q in g) / len(g)
            cy = sum(q[1] for q in g) / len(g)
            pr = self.sb.path_project((cx, cy), 40.0)
            left = pr is not None and pr[2] > 0
            st_idx = self.sb.station_index_for(pl.get("liikennepaikanOsa"), pl.get("rautatieliikennepaikka"))
            o = self.add(s0, "PLATFORM", name=pl.get("tunnus"), aux=mm(s1 - s0), aux2=st_idx,
                         flags=rrp.F_LEFT if left else 0, lat=(1 if left else -1) * 3.0, key=pl["tunniste"])
            if o is not None:
                o["s1"] = s1
                o["plat"] = pl
                res.append(o)
        self.plats = sorted(res, key=lambda o: o["s"])
        self.stats["platforms"] = len(res)

    def near_buffer(self, s, rng=60.0):
        if abs(self.sb.length - s) < rng and self.sb.path_ends_dead[1]:
            return True
        if s < rng and self.sb.path_ends_dead[0]:
            return True
        for o in self.objs:
            if o["type"] == T["BUFFER_STOP"] and abs(o["s"] - s) < rng:
                return True
        return False

    def stop_marks(self):
        """T-272 train length marks (centred on the platform), T-271 'P' on short or terminus platforms; T15: commuter
        formation marks (T-273..T-275) on the platforms of commuter services."""
        n = 0
        nf = 0
        for o in self.plats:
            s0, s1 = o["s"], o["s1"]
            L = s1 - s0
            marks = []
            if self.near_buffer(s1):
                marks.append((s1 - 10.0, 0))          # terminus: everybody stops 10 m before the end
            elif self.near_buffer(s0) and s0 < 60.0:
                marks.append((s0 + 10.0, 0))          # we start at a terminus: (arrival direction mark)
            elif L < 150.0:
                marks.append((s1 - 5.0, 0))
            else:
                c = 0.5 * (s0 + s1)
                for N in range(1, int(L // 100) + 1):
                    marks.append((c + N * 50.0, N))
            o["marks"] = marks
            for s, N in marks:
                lat = 3.0 if o["flags"] & rrp.F_LEFT else -3.0
                self.add(s, "STOP_MARK", aux=N, flags=rrp.F_GENERATED | (o["flags"] & rrp.F_LEFT), lat=lat,
                         aux2=o["aux2"])
                n += 1
            # T15: commuter formation marks (runkomerkit T-273..T-275: digit = number of units) on the platforms of a
            # commuter service. Rule (assumption, BAKE_NOTES "Commuter formation marks"): the train is centred on the
            # platform like the T-272 option b: mark N (N units of FORM_UNIT_M) at platform centre + N x FORM_UNIT_M / 2,
            # for every N whose train fits (mark <= platform end - 5 m and train rear >= platform start + 5 m). Not at
            # a terminus buffer platform (there everybody stops at the "P" 10 m before the end).
            o["fmarks"] = []
            if self.sb.svc.get("commuter") and not self.near_buffer(s1) and not (self.near_buffer(s0) and s0 < 60.0):
                c = 0.5 * (s0 + s1)
                for N in range(1, FORM_MAX + 1):
                    sm = c + N * FORM_UNIT_M / 2.0
                    if sm > s1 - 5.0 or sm - N * FORM_UNIT_M < s0 + 5.0:
                        break
                    o["fmarks"].append((sm, N))
                    lat = 3.0 if o["flags"] & rrp.F_LEFT else -3.0
                    self.add(sm, "STOP_MARK", aux=N, flags=rrp.F_GENERATED | rrp.F_FORMATION | (o["flags"] & rrp.F_LEFT),
                             lat=lat, aux2=o["aux2"])
                    nf += 1
        self.stats["stop_marks"] = n
        if nf:
            self.stats["formation_marks"] = nf

    def platform_boards(self):
        """T-166 400-800 m (we use 600 m) before the first platform of each station we pass."""
        done = set()
        n = 0
        real = [o for o in self.objs if o["type"] == T["PLATFORM_ADV"]]
        for o in self.plats:
            st = o["aux2"]
            if st in done:
                continue
            done.add(st)
            s = o["s"] - 600.0
            if s < 0:
                continue
            if any(o["s"] - 900 <= r["s"] <= o["s"] - 300 for r in real):
                continue
            name = self.sb.stations[st]["name"] if st >= 0 else (o["plat"].get("kuvaus") or "").split(" laituri")[0]
            self.add(s, "PLATFORM_ADV", name=name, aux=st, flags=rrp.F_GENERATED, lat=-SIGN_OFFSET)
            n += 1
        self.stats["platform_boards"] = n

    # ---- generated speed signs (RATO 17 17.5.1-17.5.3) ---------------------------------------------
    def speed_signs(self):
        sp = self.sb.speed
        switch_s = sorted(o["s"] for o in self.objs if o["type"] == T["SWITCH"] and o["aux2"] == 0)
        n101 = n102 = n102j = 0

        def lim(i):
            k = sp[i][1]
            return k[1] or k[0]

        def lim_at(s):
            v = lim(0)
            for i in range(len(sp)):
                if sp[i][0] / 1000.0 <= s:
                    v = lim(i)
                else:
                    break
            return v
        prev = lim(0)
        for i in range(1, len(sp)):
            v = lim(i)
            s = sp[i][0] / 1000.0
            if v == prev or v == 0:
                prev = v or prev
                continue
            if v <= 70 and v >= 10:
                ss = s
                for tip in switch_s:
                    if abs(tip - s) < 8.0:
                        ss = tip + 15.0          # sign 10-40 m after the tongue tips, speed valid from the tips
                        break
                self.add(ss, "SPEED_SIGN", aux=v, flags=rrp.F_GENERATED, lat=-SIGN_OFFSET)
                n101 += 1
            if v < prev and v >= 10:
                # advance sign T-102 (main session 2026-11-25): for every drop of more than 30 km/h (also drops to
                # > 70 km/h, which have no T-101: JKV-only, the sign is a help), at max(1200 m, braking distance
                # from the higher speed at ADV_DECEL + ADV_REACT s at the higher speed), at most 2000 m (RATO 17:
                # 600-2000 m); T-109 plate when it has to stand closer than 1200 m (path start)
                dist, sa, v_hi = adv_distance(s, v, prev, lim_at)
                if dist >= 600.0 and v_hi - v > 30:
                    plate = 0
                    if dist < 1200.0:
                        plate = int(dist // 100) * 100
                    self.add(sa, "SPEED_ADV", aux=v, aux2=plate, flags=rrp.F_GENERATED, lat=-SIGN_OFFSET)
                    n102 += 1
                    if v > 70:
                        n102j += 1
            prev = v
        self.stats["T-101"] = n101
        self.stats["T-102"] = n102
        self.stats["T-102_jkv_only"] = n102j

    # ---- finish ----------------------------------------------------------------------------------
    def finish(self):
        """sort, compute aspects, link balise groups."""
        order = {T["STATION_START"]: 0, T["STATION_END"]: 0, T["KM_POST"]: 1, T["SPEED_ADV"]: 2, T["SPEED_SIGN"]: 3,
                 T["PLATFORM_ADV"]: 4, T["BALISE_GROUP"]: 5, T["SWITCH"]: 6}
        self.objs.sort(key=lambda o: (mm(o["s"]), order.get(o["type"], 7), o["type"]))
        objs = self.objs
        ours = [i for i, o in enumerate(objs) if o["type"] in ANY_SIG and not o["flags"] & (rrp.F_BACKSIDE | rrp.F_OTHER_TRACK)]
        mains = [i for i in ours if objs[i]["type"] in TRAIN_SIG]
        sw_s = [o["s"] for o in objs if o["type"] == T["SWITCH"]]
        nosm = 0
        # main parts first
        for k, i in enumerate(mains):
            o = objs[i]
            nxt = objs[mains[k + 1]]["s"] if k + 1 < len(mains) else self.sb.length
            has_sw = any(o["s"] < s < nxt for s in sw_s)
            o["aspects"] = default_aspects(o["type"], has_sw, False)
        for idx_k, i in enumerate(ours):
            o = objs[i]
            nxt_main = None
            for j in mains:
                if objs[j]["s"] > o["s"] + 1.0:
                    nxt_main = objs[j]
                    break
            next35 = bool(nxt_main and nxt_main["aspects"] & rrp.ASP_AJA35)
            if o["type"] == T["SIG_DISTANT"]:
                o["aspects"] = default_aspects(o["type"], False, next35)
            elif o["type"] == T["SIG_COMBINED"]:
                o["aspects"] = (o["aspects"] & 0x0f) | (default_aspects(o["type"], False, next35) & 0xf0)
            m = o.get("osm")
            if m:
                _, mb, db = m
                a = o["aspects"]
                if mb and o["type"] != T["SIG_DISTANT"]:
                    a = (a & 0xf0) | mb
                if db and o["type"] in (T["SIG_DISTANT"], T["SIG_COMBINED"]):
                    a = (a & 0x0f) | db
                if a != o["aspects"] or mb or db:
                    o["aspects"] = a
                    o["flags"] |= rrp.F_ASPECTS_OSM
                    nosm += 1
        self.stats["aspects_from_osm"] = nosm
        # link balise groups to the nearest of our train signals within 50 m
        sig_pos = [(objs[i]["s"], i) for i in ours]
        linked = 0
        for i, o in enumerate(objs):
            if o["type"] != T["BALISE_GROUP"]:
                continue
            best = None
            for s, j in sig_pos:
                d = abs(s - o["s"])
                if d <= 50.0 and (best is None or d < best[0]):
                    best = (d, j)
            if best:
                o["aux"] = best[1]
                o["link"] = objs[best[1]]
                linked += 1
        self.stats["balise_groups_linked"] = linked

    # ---- T9: virtual JKV repeater balise groups after the stop marks (RULES B4) -------------------------
    REP_AFTER = 20.0          # m after the stop mark: the antenna of a train that stopped at the mark reads it ~6 s after starting
    REP_NEAR = 40.0           # not needed when an info point (group or virtual point) is this close after the mark
    REP_SIG_MIN = 50.0        # the signal must be at least this far after the mark (repeater 30 m+ before it)
    VIRT_BEFORE = 10.0        # rt_jkv virt_mm: virtual info point before a signal without a group within LINK
    VIRT_LINK = 60.0          # rt_jkv link_mm

    def repeaters(self, extra_stops=()):
        """A balise group (aux2 = 1 repeater, flag GENERATED, aux = the signal) REP_AFTER m after each stop mark
        (and each extra stop position, e.g. the service start) when the next facing train signal (main, combined,
        block) is more than REP_SIG_MIN m ahead and the first JKV info point after the mark (a balise group, or
        the JKV's virtual point 10 m before a signal without a group) is farther than REP_NEAR. After a stop the
        JKV assumes Seis until the next info point (RULES B4); without this, a train leaving a platform crept
        under the 10 km/h supervision until it reached the exit signal's group (Pasila: 120 m, ~45 s).
        Call after finish(); re-sorts and re-links (object indices change)."""
        objs = self.objs
        ours = [o for o in objs if o["type"] in TRAIN_SIG and not o["flags"] & (rrp.F_BACKSIDE | rrp.F_OTHER_TRACK)]
        bal = [o["s"] for o in objs if o["type"] == T["BALISE_GROUP"]]
        info = list(bal)
        for o in ours:
            if not any(o["s"] - self.VIRT_LINK <= b <= o["s"] for b in bal):
                info.append(o["s"] - self.VIRT_BEFORE)
        stops = sorted(set([o["s"] for o in objs if o["type"] == T["STOP_MARK"]] + list(extra_stops)))
        n = 0
        for s_m in stops:
            nxt = None
            for o in ours:
                if o["s"] > s_m + 1.0:
                    nxt = o
                    break
            if nxt is None or nxt["s"] - s_m < self.REP_SIG_MIN:
                continue
            if any(s_m < b <= s_m + self.REP_NEAR for b in info):
                continue
            s_r = s_m + self.REP_AFTER
            o = self.add(s_r, "BALISE_GROUP", name=None, aux=-1, aux2=1, flags=rrp.F_GENERATED, lat=0.0)
            if o is None:
                continue
            o["link"] = nxt
            o["n_balises"] = 0
            info.append(s_r)
            n += 1
        order = {T["STATION_START"]: 0, T["STATION_END"]: 0, T["KM_POST"]: 1, T["SPEED_ADV"]: 2, T["SPEED_SIGN"]: 3,
                 T["PLATFORM_ADV"]: 4, T["BALISE_GROUP"]: 5, T["SWITCH"]: 6}
        objs.sort(key=lambda o: (mm(o["s"]), order.get(o["type"], 7), o["type"]))
        index = dict((id(o), i) for i, o in enumerate(objs))
        for o in objs:
            if o["type"] == T["BALISE_GROUP"] and "link" in o:
                o["aux"] = index[id(o["link"])]
        self.stats["repeaters_generated"] = n
        self.log("  repeater balise groups (T9): %d generated" % n)
        return n


FORM_UNIT_M = 75.2   # m: unit length for the formation marks (Sm5 = HSL's commuter unit; Sm4 54.4 m stops at the same marks)
FORM_MAX = 3         # formation marks 1..3 units (T-273..T-275)
ADV_DECEL = 0.5      # m/s2: braking assumed for the T-102 distance
ADV_REACT = 10.0     # s at the higher speed added to the braking distance
ADV_MIN, ADV_MAX = 1200.0, 2000.0


def adv_distance(s, v, prev, lim_at):
    """T-102 position for a drop to v (km/h) at s: -> (distance m, sign s, higher speed used). The higher speed is
    the highest limit between the sign and s (iterated twice: the sign may move into a faster stretch)."""
    v_hi = prev
    dist = ADV_MIN
    for _ in range(3):
        vh = v_hi / 3.6
        vl = v / 3.6
        dist = max(ADV_MIN, (vh * vh - vl * vl) / (2.0 * ADV_DECEL) + ADV_REACT * vh)
        dist = min(ADV_MAX, dist)
        sa = s - dist
        if sa < 50.0:
            dist = s - 50.0
            sa = 50.0
        hi = max(lim_at(sa + f * dist) for f in (0.0, 0.25, 0.5, 0.75, 0.999))
        if hi <= v_hi:
            break
        v_hi = hi
    return dist, sa, v_hi


def default_aspects(typ, has_switch, next_aja35):
    a = 0
    if typ in (T["SIG_MAIN"], T["SIG_COMBINED"]):
        a |= rrp.ASP_SEIS | rrp.ASP_AJA
        if has_switch:
            a |= rrp.ASP_AJA35
    if typ == T["SIG_BLOCK"]:
        a |= rrp.ASP_SEIS | rrp.ASP_AJA | rrp.ASP_ODOTA_SEIS | rrp.ASP_ODOTA_AJA
    if typ in (T["SIG_DISTANT"], T["SIG_COMBINED"]):
        a |= rrp.ASP_ODOTA_SEIS | rrp.ASP_ODOTA_AJA
        if next_aja35:
            a |= rrp.ASP_ODOTA_AJA35
    return a


def point_in_area(p, geom):
    """geom: Infra polygon(s) [[ [x,y], ... ]] -> bool."""
    if not geom:
        return False
    rings = geom if isinstance(geom[0][0], list) else [geom]
    inside = False
    for ring in rings:
        n = len(ring)
        j = n - 1
        for i in range(n):
            xi, yi = ring[i][0], ring[i][1]
            xj, yj = ring[j][0], ring[j][1]
            if (yi > p[1]) != (yj > p[1]) and p[0] < (xj - xi) * (p[1] - yi) / ((yj - yi) or 1e-12) + xi:
                inside = not inside
            j = i
    return inside


# =====================================================================================================
def build_stations(sb, log):
    """RtStation list from the timetable points, positions projected onto the path."""
    out = []
    for e in sb.tt:
        code = e["code"]
        st = sb.bk.station_obj(code)
        if st is None:
            sb.warn.append("station %s not in Infra data" % code)
            continue
        pr = sb.path_project(st["virallinenSijainti"], 1500.0)
        if pr is None and e.get("platform"):
            # T15: the official position lies far from our track (Helsinki for the K line's platform track 3): use the
            # centre of our platform there
            ss = [q[0] for q in (sb.path_project(p, 200.0) for ring in e["platform"].get("geometria") or []
                                 for p in ring) if q is not None]
            if ss:
                pr = (0.5 * (min(ss) + max(ss)), 0.0, 0.0)
                log("  station %s: official position too far from the path, platform centre used" % code)
        if pr is None:
            sb.warn.append("station %s too far from the path" % code)
            continue
        s = pr[0]
        if out and s < out[-1]["s"]:
            sb.warn.append("station %s out of order on the path (s=%.0f)" % (code, s))
            continue
        out.append(dict(code=code, name=sb.bk.station_name(code), s=s, tt=e, infra=st))
    sb.stations = out
    # map Infra station/part ids -> index
    sb.st_ids = {}
    for i, x in enumerate(out):
        sb.st_ids[x["infra"]["tunniste"]] = i
        parent = x["infra"].get("liikennepaikka")
        if parent and parent not in sb.st_ids:
            sb.st_ids[parent] = i
    for i, x in enumerate(out):
        log("  station %-4s %-14s s=%8.0f m" % (x["code"], x["name"], x["s"]))


def station_index_for(sb, *ids):
    for i in ids:
        if i and i in sb.st_ids:
            return sb.st_ids[i]
    return -1


# =====================================================================================================
def build_geo(sb):
    """GEOP from the smoothed centreline (T9, rb_geom): ~5 m spacing, origin = centre of the path's bounding box
    (keeps |x|, |y| < ~35 km so float32 rounding stays ~2 mm), z = the GRAD height (rt_path_height) at each s."""
    import rb_geom
    ss, X, Y = sb.geo_s, sb.geo_x, sb.geo_y
    oe = int(math.floor(0.5 * (min(X) + max(X))))
    on = int(math.floor(0.5 * (min(Y) + max(Y))))
    geo = []
    for k in range(len(ss)):
        s_mm = mm(ss[k])
        geo.append((s_mm, X[k] - oe, Y[k] - on, rb_geom.grade_height(sb.grade, s_mm) / 1000.0))
    geo[0] = (0,) + geo[0][1:]
    geo[-1] = (mm(sb.length),) + geo[-1][1:]
    return oe, on, geo


def smooth_geometry(sb, log):
    """T9: smoothed centreline, vertical curves (GRAD) and curvature (CURV) from it; before/after metrics in the log."""
    import rb_geom
    src = rb_geom.Src(sb.ppts)
    old_curve = sb.curve
    old_grade = sb.grade
    sb.geo_s, sb.geo_x, sb.geo_y = rb_geom.smooth_xy(src, sb.length, log=log)
    sb.grade, sb.z_of = rb_geom.vertical_profile(sb.hpts, sb.length)
    sb.curve, kap = rb_geom.curvature_profile(sb.geo_s, sb.geo_x, sb.geo_y, sb.length)
    # metrics
    ss, X, Y = sb.geo_s, sb.geo_x, sb.geo_y
    dh0 = [d for s, d in rb_geom.line_metrics(sb.ppts)]
    dh1 = [d for s, d in rb_geom.line_metrics([(ss[k], X[k], Y[k]) for k in range(len(ss))])]
    off = max(src.dist(X[k], Y[k], ss[k]) for k in range(len(ss)))
    kmax = max(abs(k) for k in kap)
    zdev = max(abs(sb.z_of(s) - sb.height_at(s)) for s in [x for x in ss[::4]])
    vc = sum(1 for i in range(1, len(sb.grade)) if abs(sb.grade[i][1] - sb.grade[i - 1][1]) > 0)
    rmin_old = min(abs(r) for s, r in old_curve if r) if any(r for s, r in old_curve) else 0
    rmin_new = min(abs(r) for s, r in sb.curve if r) if any(r for s, r in sb.curve) else 0
    sb.geom_stats = dict(src_pts=len(sb.ppts), pts=len(ss), dh_max0=max(dh0), dh_p99_0=rb_geom.pct(dh0, 0.99),
                         dh_max1=max(dh1), dh_p99_1=rb_geom.pct(dh1, 0.99), off=off, rmin=1.0 / kmax)
    log("  geometry (T9): %d source vertices -> %d points; heading change per 5 m max %.2f -> %.2f deg, p99 %.2f -> "
        "%.2f deg; max offset from the source %.2f m; min radius %.0f m; length %.2f m (s axis %.2f m)"
        % (len(sb.ppts), len(ss), max(dh0), max(dh1), rb_geom.pct(dh0, 0.99), rb_geom.pct(dh1, 0.99), off, 1.0 / kmax,
           sum(math.hypot(X[k + 1] - X[k], Y[k + 1] - Y[k]) for k in range(len(ss) - 1)), sb.length))
    log("  heights (T9): vertical curves R %.0f m: GRAD %d -> %d segments, max height change %.2f m; CURV %d -> %d "
        "segments, min |R| %d -> %d m" % (rb_geom.RV, len(old_grade), len(sb.grade), zdev, len(old_curve),
                                          len(sb.curve), rmin_old, rmin_new))


# =====================================================================================================
def ghost_trains(sb, log, window_min=30):
    """other trains on the same stations, same direction, window around our run."""
    ours_tracks = {}
    for o in sb.ob.plats:
        st = o["aux2"]
        if st < 0:
            continue
        num = (o["plat"].get("kaupallinenNumero") or "").strip()
        if num:
            ours_tracks.setdefault(sb.stations[st]["code"], set()).add(num)
    loops = []
    if sb.svc.get("ghost_loops"):
        # T21: at a station where we have no platform (a pass), our own track there gives the comparison: Infra station
        # track "HNN 303" = commercial track "3" (the last two digits). Play-run finding: HV 10145 waits on Henna
        # track 4 to be overtaken by S 9, but with no platform of ours at HNN the ghost was kept on our track 3 and
        # held S 9 for 12 minutes.
        for x in sb.stations:
            code = x["code"]
            if code in ours_tracks:
                continue
            nums = set()
            for p in sb.pieces:
                parts = p.track.name.split(" ")
                if len(parts) == 2 and parts[0].upper() == code.upper() and parts[1].isdigit() and len(parts[1]) == 3:
                    nums.add(str(int(parts[1]) % 100))
            if nums:
                ours_tracks[code] = nums
                loops.append("%s %s" % (code, "/".join(sorted(nums))))
        log("  ghost tracks (T21): our tracks at stations passed without a platform: %s" % ", ".join(loops))
    st_s = dict((x["code"], x["s"]) for x in sb.stations)
    t_start = sb.stations[0]["tt"]["dep"]
    t_end = sb.stations[-1]["tt"]["arr"]
    lo, hi = t_start - window_min * 60, t_end + window_min * 60
    # T19: a commuter train on the city tracks (line K/I/P/N/..., not R/D/T/Z/M/Y) shares them with other commuter
    # trains only: long-distance / cargo / R-D-T-Z trains run on the long-distance tracks beside it, so for such a
    # service a ghost needs a positive track match (play-test 4: R 9635 was put on the K path between Louhenpuisto
    # and Puistola and held K 9065's signals at Seis)
    our_line = sb.train.get("commuterLineID") or ""
    our_city = sb.train.get("trainCategory") == "Commuter" and our_line not in ("R", "D", "T", "Z", "M", "Y")
    out = []
    jlog = []
    for tr in sb.day:
        if tr["trainNumber"] == sb.svc["train"] or tr.get("cancelled"):
            continue
        pts = []
        for r in tr["timeTableRows"]:
            c = r["stationShortCode"]
            if c not in st_s:
                continue
            if r.get("cancelled"):
                continue
            if not pts or pts[-1]["code"] != c:
                pts.append(dict(code=c, s=st_s[c], arr=None, dep=None, track="", stops=False))
            q = pts[-1]
            tm = local_secs_ext(r["scheduledTime"], sb.date)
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
        # same direction: s increasing along its own timetable order
        if not all(pts[i + 1]["s"] > pts[i]["s"] for i in range(len(pts) - 1)):
            continue
        # on our tracks? mark mismatches
        run = []
        best = []
        pos = 0
        for q in pts:
            ok = True
            known = q["track"] and q["code"] in ours_tracks
            if known and q["track"] not in ours_tracks[q["code"]]:
                ok = False
            q["match"] = bool(known and ok)
            if ok:
                run.append(q)
            else:
                if len(run) > len(best):
                    best = run
                run = []
        if len(run) > len(best):
            best = run
        if len(best) < 2:
            continue
        cat = tr.get("trainCategory", "")
        line = tr.get("commuterLineID") or ""
        if not any(q["match"] for q in best):
            if our_city or not (cat in ("Long-distance", "Cargo") or line in ("R", "D", "T", "Z", "M", "Y")):
                continue
        times = [t for q in best for t in (q["arr"], q["dep"]) if t is not None]
        if not times or max(times) < lo or min(times) > hi:
            continue
        kind = line or tr.get("trainType", "")
        ln = ghost_len(sb, tr)
        if sb.svc.get("ghost_junctions"):
            best = ghost_junction_clamp(sb, tr, best, st_s, ln, jlog)
        out.append(dict(train=str(tr["trainNumber"]), kind=kind, len_m=ln, pts=best, cat=cat))
    out.sort(key=lambda g: min(t for q in g["pts"] for t in (q["arr"], q["dep"]) if t is not None))
    log("  ghost trains: %d (%s)" % (len(out), ", ".join("%s%s" % (g["kind"], g["train"]) for g in out[:40])))
    if jlog:
        log("  ghost junctions (T21): %d ghosts join / leave at a junction: %s" % (len(jlog), "; ".join(jlog)))
    return out


GHOST_JUNCTION_WIN = 1500.0   # m around the station reference to look for the junction switch (T21)


def ghost_junction_clamp(sb, tr, best, st_s, ln, jlog):
    """T21: a ghost that comes onto our path from another line (its previous timetable point is not on our path) used
    to appear at the junction station's reference position, e.g. Riihimaki trains at Kytomaa 288 m before the switch
    where the Lahti line meets the main line, so it occupied our Lahti-line track. Its first point is moved to the
    junction: the diverging switch of our path nearest to the station (within GHOST_JUNCTION_WIN) plus the ghost's
    length (front placed so that its rear is at the switch; times unchanged). Likewise a ghost that leaves our path for
    another line ends at that switch instead of the station reference. Not at our first / last station (trains
    coming from beyond our path ends). Services opt in with ghost_junctions=True (the T15 services keep their bake)."""
    codes = []
    for r in tr["timeTableRows"]:
        if not codes or codes[-1] != r["stationShortCode"]:
            codes.append(r["stationShortCode"])
    first_code, last_code = sb.stations[0]["code"], sb.stations[-1]["code"]
    sw = [o["s"] for o in sb.ob.objs if o["type"] == T["SWITCH"] and o["flags"] & rrp.F_DIVERGING]

    def junction(s_ref):
        c = [x for x in sw if abs(x - s_ref) <= GHOST_JUNCTION_WIN]
        return min(c, key=lambda x: abs(x - s_ref)) if c else None
    best = [dict(q) for q in best]
    q0, q1 = best[0], best[-1]
    i0 = codes.index(q0["code"]) if q0["code"] in codes else 0
    i1 = codes.index(q1["code"]) if q1["code"] in codes else len(codes) - 1
    if q0["code"] != first_code and i0 > 0 and codes[i0 - 1] not in st_s:
        j = junction(q0["s"])
        if j is not None:
            ns = min(j + ln, best[1]["s"] - 1.0)
            if ns > q0["s"]:
                jlog.append("%s %s enters at %s s=%.0f -> %.0f (switch %.0f)" % (
                    tr.get("trainType", ""), tr["trainNumber"], q0["code"], q0["s"], ns, j))
                q0["s"] = ns
    if q1["code"] != last_code and i1 + 1 < len(codes) and codes[i1 + 1] not in st_s:
        j = junction(q1["s"])
        if j is not None and j > best[-2]["s"] + 1.0 and abs(j - q1["s"]) > 1.0:
            jlog.append("%s %s leaves at %s s=%.0f -> %.0f" % (tr.get("trainType", ""), tr["trainNumber"], q1["code"],
                                                               q1["s"], j))
            q1["s"] = j
    return best


def ghost_len(sb, tr):
    c = sb.comps.get(tr["trainNumber"])
    if c and c.get("journeySections"):
        return int(max(js.get("totalLength", 0) for js in c["journeySections"]))
    cat = tr.get("trainCategory", "")
    return {"Commuter": 160, "Long-distance": 200, "Cargo": 500}.get(cat, 150)


def local_secs_ext(iso, date):
    import routebake
    return routebake.local_secs(iso, date)


# =====================================================================================================
def write_outputs(sb, log, hms):
    ob = sb.ob
    strings = []
    sidx = {}

    def S(x):
        if x is None or x == "":
            return -1
        if x not in sidx:
            sidx[x] = len(strings)
            strings.append(x)
        return sidx[x]
    stations = []
    for x in sb.stations:
        stations.append((S(x["name"]), S(x["code"]), mm(x["s"])))
    oe, on, geo = build_geo(sb)
    vt = build_vtrk(sb, log, oe, on)          # T12: neighbouring tracks; also re-aligns the other-track signals
    import rb_traffic
    tr = rb_traffic.build(sb, log, vt)        # T15: LANE (opposite-direction track), oncoming + parked trains
    objs = []
    for o in ob.objs:
        objs.append(dict(s=mm(o["s"]), type=o["type"], aspects=o["aspects"] & 0xff, flags=o["flags"],
                         aux=int(o["aux"]), aux2=int(o["aux2"]), lateral_mm=mm(o["lat"]), name=S(o["name"])))
    meta = "\n".join([
        "name = %s %s %s-%s" % (sb.train["trainType"], sb.svc["train"], sb.svc["frm"], sb.svc["to"]),
        "service = %s" % sb.svc["id"],
        "source = Fintraffic Infra-API %s revision %s at %s; rail API timetable %s" % (
            "0.8", rb_infra.REVISION, rb_infra.TIME, sb.date),
        "licence = Source: Fintraffic / digitraffic.fi, license CC 4.0 BY (modified: baked into a path)",
        "baked = %s by tools/routebake.py" % time.strftime("%Y-%m-%d"),
        "tracks = %s" % " ".join(track_runs(sb)),
        "lane = %s" % tr.lane_meta,
    ]) + "\n"
    p = dict(length_mm=mm(sb.length), origin_e=oe, origin_n=on, speed=sb.speed, grade=sb.grade, curve=sb.curve,
             obj=objs, station=stations, geo=geo, strings=strings, meta=meta, vtrack=vt.tracks, vpt=vt.points,
             lane=tr.lane.rows)
    fn = os.path.join(sb.out_dir, sb.svc["id"] + ".rrp")
    size = rrp.write(fn, p)
    log("  wrote %s (%d bytes)" % (fn, size))
    write_svc(sb, log, hms, tr)


def build_vtrk(sb, log, oe, on):
    """T12: VTRK/VTPT (rb_vtrk) and the other-track signals moved beside their drawn track; checks in the log."""
    import rb_vtrk
    vt = rb_vtrk.build(sb, log, oe, on)
    rows = vt.align_signals(sb.ob.objs)
    ok = [r for r in rows if r["status"] == "ok"]
    bad = [r for r in rows if r["status"] != "ok"]
    dl = [abs(r["lat_new"] - r["lat_old"]) for r in ok]
    dt = [abs(r["lat_old"] - r["track_lat"]) for r in ok]
    btw = [r for r in ok if r["between"]]
    tight = [r for r in btw if r["gap"] < 5.6]
    log("  vtrk signals: %d other-track signals, %d on a drawn track, %d not; Infra point on the track centreline "
        "for %d; old lateral = their track's offset within %.2f m (max), i.e. drawn ON the neighbour track; "
        "now beside it (+-%.1f m by Infra side): |new - old| max %.2f m; %d stand between their track and ours "
        "(%d with track spacing < 5.6 m: at mid-gap); max along error %.2f m"
        % (len(rows), len(ok), len(bad), sum(1 for r in ok if r["raw_on_centre"]), max(dt) if dt else 0.0,
           rb_vtrk.SIG_SIDE, max(dl) if dl else 0.0, len(btw), len(tight),
           max(abs(r["along"]) for r in ok) if ok else 0.0))
    for r in bad + tight:
        log("    signal %-8s s=%8.1f %-18s track at %.2f m, signal lat %.2f -> %s m, %s" % (
            r["name"], r["s"], r["track"] or "-", r.get("track_lat", 0.0), r["lat_old"],
            ("%.2f" % r["lat_new"]) if "lat_new" in r else "-", r["status"] + (" (between, tight)" if r in tight else "")))
    diffs = vt.height_check()
    if diffs:
        a = sorted(d[0] for d in diffs)
        w = max(diffs)
        nz = sum(1 for d in a if d > 0.0)
        log("  vtrk heights: drawn height - path height at the nearest path point (from Infra track heights, %d of %d "
            "samples non-zero): median %.2f m, p90 %.2f m, p99 %.2f m, max %.2f m (%s near s=%.0f)"
            % (nz, len(a), a[len(a) // 2], a[int(0.9 * (len(a) - 1))], a[int(0.99 * (len(a) - 1))], w[0], w[2], w[3]))
    sb.vt = vt
    return vt


def track_runs(sb):
    out = []
    for p in sb.pieces:
        if not out or out[-1] != p.track.name.replace(" ", "_"):
            out.append(p.track.name.replace(" ", "_"))
    return out


def write_svc(sb, log, hms, tr=None):
    L = []
    L.append("RATA-SVC 1")
    L.append("# %s %s %s -> %s on %s. Source: Fintraffic / digitraffic.fi, license CC 4.0 BY." % (
        sb.train["trainType"], sb.svc["train"], sb.bk.station_name(sb.svc["frm"]), sb.bk.station_name(sb.svc["to"]), sb.date))
    L.append("# Format: docs/FORMAT.md. Positions are path s in mm, times local (Finland) HH:MM:SS.")
    L.append("id %s" % sb.svc["id"])
    L.append("train %s" % sb.svc["train"])
    L.append("date %s" % sb.date)
    L.append("kind %s" % sb.train["trainType"])
    if sb.svc.get("line") or sb.train.get("commuterLineID"):
        # T15: commuter line letter (K); T21: a service may name its line (Pendolino `line S`) for the service list
        L.append("line %s" % (sb.svc.get("line") or sb.train["commuterLineID"]))
    L.append("consist %s" % sb.svc["consist"])
    L.append("lead %s" % sb.svc.get("lead", ""))
    L.append("composition %s" % sb.comp_text)
    L.append("path %s.rrp" % sb.svc["id"])
    L.append("length_m %d" % sb.len_m)
    L.append("start %d %s" % (mm(sb.start_s), hms(sb.stations[0]["tt"]["dep"])))
    L.append("end %d" % mm(sb.end_s))
    L.append("# stop CODE s_ref s_stop plat_s0 plat_s1 SIDE TRACK ARR DEP KIND NAME")
    for x in sb.stop_rows:
        L.append("stop %s %d %d %d %d %s %s %s %s %s %s" % (
            x["code"], mm(x["s_ref"]), mm(x["s_stop"]), mm(x["p0"]), mm(x["p1"]), x["side"], x["track"] or "-",
            hms(x["arr"]), hms(x["dep"]), x["kind"], x["name"]))
    L.append("# ghost TRAIN KIND LEN_M ENTER_S EXIT_S NPT, then NPT lines: gp S ARR DEP STOPS")
    for gh in sb.ghosts:
        pts = gh["pts"]
        L.append("ghost %s %s %d %d %d %d" % (gh["train"], gh["kind"] or "-", gh["len_m"], mm(pts[0]["s"]),
                                              mm(pts[-1]["s"]), len(pts)))
        for q in pts:
            a = q["arr"] if q["arr"] is not None else -1
            d = q["dep"] if q["dep"] is not None else -1
            L.append("gp %d %s %s %d" % (mm(q["s"]), hms(a), hms(d), 1 if q["stops"] else 0))
    if tr is not None:
        L.extend(tr.svc_lines(hms))
    fn = os.path.join(sb.out_dir, sb.svc["id"] + ".svc")
    for ln in L:
        if len(ln.encode("utf-8")) > 2000:
            raise RuntimeError("svc line too long (%d bytes): %s..." % (len(ln), ln[:60]))
    with open(fn, "w") as f:
        f.write("\n".join(L) + "\n")
    log("  wrote %s" % fn)


# =====================================================================================================
def stops_and_start(sb, log):
    """service stops (s of the stop mark for our length), start/end positions."""
    ob = sb.ob
    need_n = int(math.ceil(sb.len_m / 100.0))
    rows = []
    for i, x in enumerate(sb.stations):
        e = x["tt"]
        kind = "C" if e["commercial"] else ("T" if e["stopping"] else "P")
        plat = None
        for o in ob.plats:
            if o["aux2"] == i and (not e["track"] or (o["plat"].get("kaupallinenNumero") or "") == e["track"]):
                plat = o
                break
        if plat is None and e.get("platform"):
            for o in ob.plats:
                if o.get("key") == e["platform"]["tunniste"]:
                    plat = o
        s_stop = x["s"]
        p0 = p1 = 0.0
        side = "-"
        if plat is not None:
            p0, p1 = plat["s"], plat["s1"]
            side = "L" if plat["flags"] & rrp.F_LEFT else "R"
            marks = plat.get("marks") or []
            pick = None
            fm = plat.get("fmarks") or []
            if sb.svc.get("commuter") and fm:
                # T15: commuter units stop at the formation mark for their unit count (or the next larger one)
                for s, N in fm:
                    if N >= max(1, sb.units):
                        pick = s
                        break
                if pick is None:
                    pick = fm[-1][0]
            for s, N in marks:
                if pick is not None:
                    break
                if N == 0 or N >= need_n:
                    pick = s
                    break
            if pick is None and marks:
                pick = marks[-1][0]
            if pick is not None and kind != "P":
                s_stop = pick
        elif kind != "P":
            sb.warn.append("stop %s: no platform on the path; stop at the station reference" % x["code"])
        rows.append(dict(code=x["code"], name=x["name"], s_ref=x["s"], s_stop=s_stop, p0=p0, p1=p1, side=side,
                         track=e["track"], arr=e["arr"] if i > 0 else None, dep=e["dep"] if i < len(sb.stations) - 1 else None,
                         kind=kind))
    sb.stop_rows = rows
    # start: at a terminus start (platform starting at the path start), the train's rear is 10 m from the end
    first = rows[0]
    if first["p0"] < 60.0 and sb.path_ends_dead[0]:
        sb.start_s = first["p0"] + 10.0 + sb.len_m
    else:
        sb.start_s = first["s_stop"]
    sb.end_s = rows[-1]["s_stop"]
    if sb.start_s - sb.len_m < 0:
        sb.warn.append("train does not fit behind the start position (%.0f m < %d m)" % (sb.start_s, sb.len_m))
    for x in rows:
        if x["kind"] != "P":
            log("  stop %-4s %-10s track %-3s at s=%8.1f (platform %.0f..%.0f %s) arr %s dep %s %s"
                % (x["code"], x["name"], x["track"], x["s_stop"], x["p0"], x["p1"], x["side"],
                   x["arr"], x["dep"], x["kind"]))


# =====================================================================================================
def main(argv, Baker, ServiceBake, SERVICES, log, logf):
    import routebake
    want = argv[1:]
    if not os.path.isdir(routebake.OUT):
        os.makedirs(routebake.OUT)
    bakers = {}                       # T21: one track model per corridor set (routebake.CORRIDOR_SETS)
    rc = 0
    for svc in SERVICES:
        if want and svc["id"] not in want:
            continue
        ck = svc.get("corridor", "hki_ri")
        if ck not in bakers:
            bakers[ck] = Baker(ck)
        bk = bakers[ck]
        logf[0] = open(os.path.join(routebake.OUT, svc["id"] + ".log.txt"), "w")
        try:
            log("== bake %s" % svc["id"])
            sb = ServiceBake(bk, svc)
            sb.out_dir = routebake.OUT
            bake_one(sb, log)
            for w in sb.warn:
                log("  WARNING: " + w)
        finally:
            logf[0].close()
            logf[0] = None
    return rc


def bake_one(sb, log):
    import routebake
    sb.load_train()
    sb.resolve_path()
    sb.build_pieces(sb.route)
    log("  path %.3f km, %d edges: %s" % (sb.length / 1000.0, len(sb.pieces), " ".join(track_runs(sb))))
    first, last = sb.pieces[0], sb.pieces[-1]
    e0 = first.edge.node0 if first.dir > 0 else first.edge.node1
    e1 = last.edge.node1 if last.dir > 0 else last.edge.node0
    sb.path_ends_dead = (e0 is None, e1 is None)
    sb.station_index_for = lambda *ids: station_index_for(sb, *ids)
    build_stations(sb, log)
    sb.speed_profile()
    sb.height_profile()
    sb.curve_profile()
    smooth_geometry(sb, log)          # T9: replaces GRAD (vertical curves) and CURV (from the smoothed line)
    ob = ObjBuilder(sb, log)
    sb.ob = ob
    ob.signals()
    ob.other_track_signals()
    ob.balises()
    ob.switches()
    ob.misc_elements()
    ob.station_borders()
    ob.crossings()
    ob.structures()
    ob.km_posts()
    ob.platforms()
    ob.stop_marks()
    ob.platform_boards()
    ob.speed_signs()
    ob.finish()
    log("  objects: %d; %s" % (len(ob.objs), ", ".join("%s=%s" % kv for kv in sorted(ob.stats.items()))))
    stops_and_start(sb, log)
    ob.repeaters([sb.start_s])        # T9: after the stop marks and the start position
    sb.ghosts = ghost_trains(sb, log)
    # speed summary
    vmax = [0] * 8
    for s, k in sb.speed:
        for i in range(8):
            vmax[i] = max(vmax[i], k[i])
    log("  speed segments %d, max per class %s" % (len(sb.speed), dict(zip(rrp.SPEED_CLASSES, vmax))))
    log("  grade segments %d, curve segments %d" % (len(sb.grade), len(sb.curve)))
    write_outputs(sb, log, routebake.hms)
