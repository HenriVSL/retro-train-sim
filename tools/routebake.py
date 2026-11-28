#!/usr/bin/env python3
"""routebake.py - bake Rata services (path .rrp + service .svc) from the cached open data.

Usage (from anywhere; Python 3.9+, stdlib only; run with -I; needs tools/cache from infra_fetch.py):
  python3 -I tools/routebake.py                 # bake every service in SERVICES
  python3 -I tools/routebake.py ic93_20261124   # bake one
Outputs: data/services/<id>.rrp, <id>.svc, <id>.log.txt (bake log: path, choices, checks).
Formats: docs/FORMAT.md. Assumptions and rules: docs/BAKE_NOTES.md.
"""
import json
import math
import os
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)          # our own modules only (tools/); cache holds JSON only
import rb_infra                    # noqa: E402

ROOT = os.path.dirname(HERE)
OUT = os.environ.get("RATA_BAKE_OUT") or os.path.join(ROOT, "data", "services")   # env: bake elsewhere (checks)
CACHE = rb_infra.CACHE

SERVICES = [
    # id, train number, date, from, to, consist name (data/stock), lead vehicle
    dict(id="ic93_20261124", train=93, date="2026-11-24", frm="HKI", to="RI", consist="ic_sr2_5ed", lead="Sr2"),
    dict(id="ic183_20261124", train=183, date="2026-11-24", frm="HKI", to="RI", consist="ic_sr2_7ed", lead="Sr2"),
    dict(id="ic142_20261124", train=142, date="2026-11-24", frm="RI", to="HKI", consist="ic_sr2_6ed", lead="Edo"),
    # T15 (2026-11-28): more IC services (morning / midday / evening, both directions; all Sr2 + Ed sets)
    dict(id="ic80_20261124", train=80, date="2026-11-24", frm="RI", to="HKI", consist="ic_sr2_6ed", lead="Edo"),
    dict(id="ic151_20261124", train=151, date="2026-11-24", frm="HKI", to="RI", consist="ic_sr2_5ed", lead="Sr2"),
    dict(id="ic86_20261124", train=86, date="2026-11-24", frm="RI", to="HKI", consist="ic_sr2_5ed", lead="Edo"),
    # T15: Sm5 commuter services. The 2026-11-24 data has no Sm5 on the R/D lines (all Sm4/Sm2): the real Sm5 trains
    # of this corridor are the K line Helsinki - Kerava (city tracks, all stations). commuter=True: formation stop
    # marks (T-273..T-275), the stop for the unit count, lane on the city-track pair.
    dict(id="k9065_20261124", train=9065, date="2026-11-24", frm="HKI", to="KE", consist="sm5x2", lead="Sm5",
         commuter=True),
    dict(id="k9128_20261124", train=9128, date="2026-11-24", frm="KE", to="HKI", consist="sm5x1", lead="Sm5",
         commuter=True),
    dict(id="k9289_20261124", train=9289, date="2026-11-24", frm="HKI", to="KE", consist="sm5x2", lead="Sm5",
         commuter=True),
    # T21 (1.1, 2026-11-28): Helsinki - Lahti over the Kerava - Lahti oikorata (corridor hki_lh = the hki_ri tiles + the
    # ke_lh tiles). Pendolinos (trainType S, Sm3 fixed units, consist sm3x1 / sm3x2 = T22's files; `line S` so the
    # service list can group them) stop at Pasila, Tikkurila and Lahti and pass Kerava; the path ends at the end of the
    # Lahti platform track's edge (northbound) / Helsinki buffer (southbound). Plus one IC each way (Sr2 + Ed).
    dict(id="s9_20261124", train=9, date="2026-11-24", frm="HKI", to="LH", consist="sm3x2", lead="Sm3",
         corridor="hki_lh", line="S", ghost_junctions=True, ghost_loops=True),
    dict(id="s115_20261124", train=115, date="2026-11-24", frm="HKI", to="LH", consist="sm3x1", lead="Sm3",
         corridor="hki_lh", line="S", ghost_junctions=True, ghost_loops=True),
    dict(id="s64_20261124", train=64, date="2026-11-24", frm="LH", to="HKI", consist="sm3x1", lead="Sm3",
         corridor="hki_lh", line="S", ghost_junctions=True, ghost_loops=True),
    dict(id="s72_20261124", train=72, date="2026-11-24", frm="LH", to="HKI", consist="sm3x1", lead="Sm3",
         corridor="hki_lh", line="S", ghost_junctions=True, ghost_loops=True),
    dict(id="ic5_20261124", train=5, date="2026-11-24", frm="HKI", to="LH", consist="ic_sr2_6ed", lead="Sr2",
         corridor="hki_lh", ghost_junctions=True, ghost_loops=True),
    dict(id="ic8_20261124", train=8, date="2026-11-24", frm="LH", to="HKI", consist="ic_sr2_5ed", lead="Edo",
         corridor="hki_lh", ghost_junctions=True, ghost_loops=True),
]
# T24 (2026-11-28): the T21 ghost rules (junction clamp, passing-loop comparison) apply to every service.
for _s in SERVICES:
    _s.setdefault("ghost_junctions", True)
    _s.setdefault("ghost_loops", True)
# T21: Infra tile sets per route (infra_fetch.py CORRIDORS). A service's `corridor` (default hki_ri) picks the set; the
# hki_ri services load only the hki_ri tiles, so the Lahti tiles never change their bake.
CORRIDOR_SETS = {"hki_ri": ("hki_ri",), "hki_lh": ("hki_ri", "ke_lh")}
EMU_TYPES = ("Sm1", "Sm2", "Sm3", "Sm4", "Sm5", "Sm6", "Sm7")
HEIGHT_GAP_MIN = 200.0     # m: a path end without Infra height points longer than this is filled (T15)
HEIGHT_FILL_STEP = 50.0    # m between filled points
HEIGHT_FILL_DIST = 15.0    # m: neighbouring tracks within this distance give the height
HEIGHT_FILL_MIN_DZ = 0.5   # m: filled only when the neighbours differ from the flat extrapolation by more than this
_DAY_CACHE = {}

SPD_KEYS = {"moo": 0, "vet": 1, "ven": 2, "160": 3, "200": 4, "225": 5, "250": 6}   # 245 has no RT slot
SIG_MAP = {
    "pa": "SIG_MAIN", "pa2": "SIG_MAIN", "pav": "SIG_MAIN", "rd": "SIG_MAIN",
    "ys": "SIG_MAIN", "ysj": "SIG_MAIN", "ysjv": "SIG_MAIN", "ysv": "SIG_MAIN",
    "ps": "SIG_COMBINED", "ps2": "SIG_COMBINED", "psv": "SIG_COMBINED", "ps2v": "SIG_COMBINED",
    "ye": "SIG_COMBINED", "yse": "SIG_COMBINED", "ysje": "SIG_COMBINED", "ysve": "SIG_COMBINED", "y4": "SIG_COMBINED",
    "es": "SIG_DISTANT", "to": "SIG_DISTANT",
    "su": "SIG_BLOCK",
    "ra": "SIG_SHUNT", "rp": "SIG_SHUNT", "jo": "SIG_SHUNT", "lo": "SIG_SHUNT", "vk": "SIG_SHUNT", "yv": "SIG_SHUNT",
    "sm": "STOP_BOARD", "al": "ROUTE_END", "jp": "ROUTE_END",     # T3 2026-11-25 (were SIG_SHUNT)
    "me": "PLATFORM_ADV",
}
TRAIN_SIGNALS = ("SIG_MAIN", "SIG_COMBINED", "SIG_BLOCK")

_logf = [None]


def log(msg):
    sys.stdout.write(msg + "\n")
    if _logf[0]:
        _logf[0].write(msg + "\n")


def mm(x):
    return int(round(x * 1000.0))


# ---- time helpers (Finland: EET/EEST) ---------------------------------------------------------------
def _last_sunday(y, m):
    import datetime
    d = datetime.date(y, m, 31)
    while d.weekday() != 6:
        d -= datetime.timedelta(days=1)
    return d


def local_secs(iso, date):
    """UTC ISO time -> seconds since local midnight of `date` (YYYY-MM-DD)."""
    import datetime
    t = datetime.datetime.strptime(iso[:19], "%Y-%m-%dT%H:%M:%S")
    y = t.year
    dst0 = datetime.datetime.combine(_last_sunday(y, 3), datetime.time(1, 0))
    dst1 = datetime.datetime.combine(_last_sunday(y, 10), datetime.time(1, 0))
    off = 3 if dst0 <= t < dst1 else 2
    lt = t + datetime.timedelta(hours=off)
    d0 = datetime.datetime.strptime(date, "%Y-%m-%d")
    return int((lt - d0).total_seconds())


def hms(s):
    if s is None or s < 0:
        return "-"
    return "%02d:%02d:%02d" % (s // 3600, s // 60 % 60, s % 60)


# ---- path model --------------------------------------------------------------------------------------
class Piece(object):
    """one traversed edge: track positions d_from -> d_to, path s from s0."""

    def __init__(self, edge, direction, track):
        self.edge = edge
        self.dir = direction
        self.track = track
        self.d_from = edge.d0 if direction > 0 else edge.d1
        self.d_to = edge.d1 if direction > 0 else edge.d0
        self.s0 = 0.0
        self.length = edge.length
        self.trans_in = None          # transition info at the start (switch passed)

    def s_of(self, d):
        return self.s0 + (d - self.d_from) * self.dir

    def d_of(self, s):
        return self.d_from + (s - self.s0) * self.dir

    def contains_d(self, d, tol=0.01):
        lo, hi = min(self.d_from, self.d_to), max(self.d_from, self.d_to)
        return lo - tol <= d <= hi + tol


class Baker(object):
    def __init__(self, corridor="hki_ri"):
        self.corridor = corridor
        self.inf = rb_infra.Infra(log=log, corridors=CORRIDOR_SETS[corridor])
        self.g = rb_infra.Graph(self.inf, log=log)
        self.track_elems = {}
        for eid, e in self.inf.elements.items():
            for tid in e.get("raiteet", []):
                self.track_elems.setdefault(tid, []).append(eid)
        self.parts = {}
        for o in self.inf.station_parts.values():
            self.parts[o["lyhenne"].upper()] = o
        self.stas = {}
        self.sta_by_id = {}
        for o in self.inf.stations.values():
            self.stas[o["lyhenne"].upper()] = o
            self.sta_by_id[o["tunniste"]] = o
        with open(os.path.join(CACHE, "rail", "stations.json"), "rb") as f:
            self.rail_st = dict((s["stationShortCode"], s) for s in json.loads(f.read().decode("utf-8")))
        self._edge_cost_cache = {}
        self._side_cache = {}

    # ---- stations / platforms -------------------------------------------------------------------
    def station_obj(self, code):
        return self.parts.get(code) or self.stas.get(code)

    def station_name(self, code):
        s = self.rail_st.get(code)
        if s:
            n = s["stationName"]
            if n.endswith(" asema"):
                n = n[:-6]
            return n
        o = self.station_obj(code)
        return o["nimi"] if o else code

    def find_platform(self, code, track):
        """platform object for station code + commercial track number, or None."""
        st = self.station_obj(code)
        if not st or not track:
            return None
        pos = st["virallinenSijainti"]
        best = None
        for p in self.inf.platforms.values():
            if (p.get("kaupallinenNumero") or "") != track:
                continue
            if p.get("liikennepaikanOsa") != st["tunniste"] and p.get("rautatieliikennepaikka") != st["tunniste"]:
                g = p["geometria"][0]
                dd = min(math.hypot(q[0] - pos[0], q[1] - pos[1]) for q in g)
                if dd > 1500:
                    continue
                score = dd + 1000
            else:
                score = 0
            if best is None or score < best[0]:
                best = (score, p)
        return best[1] if best else None

    def platform_edges(self, plat):
        """edges (idx) of the platform's tracks that overlap the platform interval."""
        out = []
        for tid in plat.get("raiteet", []):
            t = self.inf.tracks.get(tid)
            if not t:
                continue
            iv = None
            for kv in plat.get("ratakmvalit", []):
                iv = t.interval(kv)
                if iv:
                    break
            if iv is None:
                g = plat["geometria"][0]
                a = t.poly.project(g[0])[0]
                b = t.poly.project(g[-1])[0]
                iv = (min(a, b), max(a, b))
            for ei in self.g.edges_of_track(tid):
                e = self.g.edges[ei]
                if e.d1 > iv[0] + 1 and e.d0 < iv[1] - 1:
                    out.append(ei)
        return out

    # ---- routing ----------------------------------------------------------------------------------
    def speed_at(self, t, d, cls=1, travel=0):
        """limit (km/h) for class index on track t at d (travel = +1/-1 along d, 0 = any); None if no data."""
        k = self.speed_k(t, d, travel)
        if k is None:
            for off in (5.0, -5.0, 15.0, -15.0, 30.0, -30.0):
                k = self.speed_k(t, d + off, travel)
                if k is not None:
                    break
        if k is None:
            return None
        return k[cls] or k[0] or None

    def speed_k(self, t, d, travel=0):
        """combined limits at d: per class the minimum over all entries that cover d, apply to the
        travel direction and give that class (0 = no entry gives it). None if nothing covers d."""
        out = None
        for iv, k, dsign in self.track_speeds(t):
            if not (iv[0] - 0.01 <= d <= iv[1] + 0.01):
                continue
            if dsign and travel and dsign != travel:
                continue
            if out is None:
                out = [0] * 8
            for i in range(8):
                if k[i] and (out[i] == 0 or k[i] < out[i]):
                    out[i] = k[i]
        if out is not None and not any(out[:2]):
            return None          # only special entries (PT codes) here
        return out

    def track_speeds(self, t):
        """list of ((d0, d1), k[8], dsign): dsign +1/-1 = entry only for travel towards +d/-d ('suunnattu')."""
        if hasattr(t, "_speeds"):
            return t._speeds
        out = []
        for nr in t.raw.get("nopeusrajoitukset", []):
            kv = nr["ratakmvali"]
            iv = t.interval(kv)
            if not iv:
                continue
            k = [0] * 8
            for key, v in nr.get("nopeusrajoitukset", {}).items():
                if v and v.get("nopeus"):
                    if key in SPD_KEYS:
                        k[SPD_KEYS[key]] = min(255, int(v["nopeus"]))
                    elif key == "PT09":           # JKV TS9: double-deck stock (tunnels etc.)
                        k[7] = min(255, int(v["nopeus"]))
            dsign = 0
            su = nr.get("suunnattu")
            if su in ("nouseva", "laskeva"):
                sg = t.sign(kv["ratanumero"])
                dsign = sg if su == "nouseva" else -sg
            out.append((iv, k, dsign))
        out.sort(key=lambda x: x[0][0])
        t._speeds = out
        return out

    def edge_signal_dirs(self, ei):
        """(n facing +d, n facing -d) train signals on the edge."""
        e = self.g.edges[ei]
        t = self.inf.tracks[e.track]
        plus = minus = 0
        for eid in self.track_elems.get(e.track, []):
            el = self.inf.elements[eid]
            if el["tyyppi"] != "opastin":
                continue
            if SIG_MAP.get(el["opastin"].get("tyyppi")) not in TRAIN_SIGNALS:
                continue
            d = self.inf.element_d(eid, e.track)[0]
            if not (e.d0 - 0.5 <= d <= e.d1 + 0.5):
                continue
            f = self.facing_sign(el, t)
            if f > 0:
                plus += 1
            elif f < 0:
                minus += 1
        return plus, minus

    def facing_sign(self, el, t):
        """+1 if a directional element faces travel in +d on track t, -1 for -d, 0 unknown."""
        sub = el.get("opastin") or el.get("baliisi") or {}
        su = sub.get("suunta")
        if su not in ("nouseva", "laskeva"):
            return 0
        locs = el.get("ratakmsijainnit") or []
        rn = locs[0]["ratanumero"] if locs else None
        sg = t.sign(rn) if rn else 0
        if sg == 0:
            return 0
        return sg if su == "nouseva" else -sg

    def neighbour_side(self, ei):
        """+1 if the single parallel main track within 6 m lies left of the edge (direction +d), -1 if right,
        0 if none or several (4-track sections, yards)."""
        c = self._side_cache.get(ei)
        if c is not None:
            return c
        e = self.g.edges[ei]
        t = self.inf.tracks[e.track]
        res = 0
        if e.length > 200 and t.main:
            votes = []
            for f in (0.25, 0.5, 0.75):
                d = e.d0 + f * e.length
                x, y = t.poly.point(d)
                hx, hy = t.poly.heading(d)
                near = []
                for t2 in self.inf.tracks.values():
                    if t2.id == t.id or not t2.main:
                        continue
                    b = t2.poly.bbox
                    if not (b[0] - 10 < x < b[2] + 10 and b[1] - 10 < y < b[3] + 10):
                        continue
                    d2, dist, _ = t2.poly.project((x, y))
                    if dist < 6.0:
                        qx, qy = t2.poly.point(d2)
                        near.append(1 if hx * (qy - y) - hy * (qx - x) > 0 else -1)
                if len(near) == 1:
                    votes.append(near[0])
            if votes and all(v == votes[0] for v in votes):
                res = votes[0]
        self._side_cache[ei] = res
        return res

    def edge_cost(self, ei, direction):
        key = (ei, direction)
        c = self._edge_cost_cache.get(key)
        if c is not None:
            return c
        e = self.g.edges[ei]
        t = self.inf.tracks[e.track]
        # travel time at the LOCO limit, sampled every 25 m
        n = max(1, int(e.length / 25.0))
        tt = 0.0
        for i in range(n):
            d = e.d0 + (i + 0.5) * e.length / n
            v = self.speed_at(t, d, 1, direction) or 35
            tt += (e.length / n) / (v / 3.6)
        if not t.main:
            tt *= 1.3
        side = self.neighbour_side(ei)
        if side != 0 and side * direction < 0:
            tt += 2.0 + 0.02 * tt          # right-hand running tiebreak: neighbour track should be on our left
        plus, minus = self.edge_signal_dirs(ei)
        with_us, against = (plus, minus) if direction > 0 else (minus, plus)
        if against > 0 and with_us == 0:
            tt = tt * 3.0 + 30.0            # wrong-direction track (signalled the other way only)
        self._edge_cost_cache[key] = tt
        return tt

    def search(self, starts, targets, forbid=None):
        """Dijkstra over (edge, dir). starts: list of (edge, dir, cost0). targets: set of edges.
        Returns list of states from a start to the first target state reached, with transition infos."""
        import heapq
        dist = {}
        prev = {}
        pq = []
        for ei, dr, c0 in starts:
            st = (ei, dr)
            dist[st] = c0
            prev[st] = None
            heapq.heappush(pq, (c0, ei, dr))
        while pq:
            c, ei, dr = heapq.heappop(pq)
            st = (ei, dr)
            if c > dist.get(st, 1e30) + 1e-9:
                continue
            if ei in targets and prev[st] is not None:
                out = []
                while st is not None:
                    out.append((st, prev[st][1] if prev[st] else None))
                    st = prev[st][0] if prev[st] else None
                out.reverse()
                return out
            for e2, d2, info in self.g.trans.get(st, []):
                if forbid and e2 in forbid:
                    continue
                pen = 0.5
                if info.get("diverging"):
                    pen += 15.0
                nc = c + pen + self.edge_cost(e2, d2)
                s2 = (e2, d2)
                if nc < dist.get(s2, 1e30):
                    dist[s2] = nc
                    prev[s2] = (st, info)
                    heapq.heappush(pq, (nc, e2, d2))
        return None

    def resolve(self, waypoints):
        """waypoints: list of dict(code, edges [idx], name). First = start platform, last = end platform.
        Returns list of (edge idx, dir, trans info)."""
        first = waypoints[0]
        best = None
        for wp_next in waypoints[1:2]:
            for ei in first["edges"]:
                for dr in (1, -1):
                    r = self.search([(ei, dr, 0.0)], set(wp_next["edges"]) - set([ei]))
                    if r is None:
                        continue
                    tot = sum(self.edge_cost(s[0][0], s[0][1]) for s in r)
                    if best is None or tot < best[0]:
                        best = (tot, r)
        if best is None:
            raise RuntimeError("no route from %s to %s" % (first["code"], waypoints[1]["code"]))
        route = [(s[0][0], s[0][1], s[1]) for s in best[1]]
        for wp in waypoints[2:]:
            ei, dr, _ = route[-1]
            if ei in wp["edges"]:
                continue                    # already on it (several platforms on one edge)
            # continue from the last state: search starts at it (cost 0)
            r = self.search([(ei, dr, 0.0)], set(wp["edges"]))
            if r is None:
                raise RuntimeError("no route to %s" % wp["code"])
            route.extend((s[0][0], s[0][1], s[1]) for s in r[1:])
        return route

    def straight_next(self, ei, dr):
        """the straight continuation from (edge, dir), or None."""
        cand = self.g.trans.get((ei, dr), [])
        if not cand:
            return None
        nd = [c for c in cand if not c[2].get("diverging")]
        c = (nd or cand)[0]
        return c

    def straight_prev(self, ei, dr):
        """edge state that leads straight into (ei, dr)."""
        for (e1, d1), lst in self.g.trans.items():
            for e2, d2, info in lst:
                if e2 == ei and d2 == dr and not info.get("diverging"):
                    return (e1, d1, info)
        return None

# =====================================================================================================
class ServiceBake(object):
    def __init__(self, bk, svc):
        self.bk = bk
        self.inf = bk.inf
        self.g = bk.g
        self.svc = svc
        self.date = svc["date"]
        self.warn = []

    # ---- timetable ---------------------------------------------------------------------------------
    def load_train(self):
        if self.date not in _DAY_CACHE:
            with open(os.path.join(CACHE, "rail", self.date, "trains.json"), "rb") as f:
                day = json.loads(f.read().decode("utf-8"))
            with open(os.path.join(CACHE, "rail", self.date, "compositions.json"), "rb") as f:
                comps = dict((c["trainNumber"], c) for c in json.loads(f.read().decode("utf-8")))
            _DAY_CACHE[self.date] = (day, comps)
        self.day, self.comps = _DAY_CACHE[self.date]
        t = [x for x in self.day if x["trainNumber"] == self.svc["train"]][0]
        self.train = t
        rows = t["timeTableRows"]
        codes = [r["stationShortCode"] for r in rows]
        i0 = codes.index(self.svc["frm"])
        i1 = len(codes) - 1 - codes[::-1].index(self.svc["to"])
        rows = rows[i0:i1 + 1]
        # merge ARRIVAL/DEPARTURE rows per station
        st = []
        for r in rows:
            c = r["stationShortCode"]
            if not st or st[-1]["code"] != c:
                st.append(dict(code=c, arr=None, dep=None, track="", commercial=False, stopping=False))
            e = st[-1]
            tm = local_secs(r["scheduledTime"], self.date)
            if r["type"] == "ARRIVAL":
                e["arr"] = tm
            else:
                e["dep"] = tm
            if r.get("commercialTrack"):
                e["track"] = r["commercialTrack"]
            if r.get("commercialStop"):
                e["commercial"] = True
            if r.get("trainStopping"):
                e["stopping"] = True
        self.tt = st
        self.tt_first = codes[0]                  # the train's own origin / destination (T15 traffic)
        self.tt_last = codes[-1]
        # composition section covering our first station
        comp = self.comps.get(self.svc["train"])
        self.len_m = 0
        self.comp_text = ""
        self.comp_section = None
        self.units = 0
        if comp:
            for js in comp["journeySections"]:
                b = js["beginTimeTableRow"]["stationShortCode"]
                codes_all = [r["stationShortCode"] for r in t["timeTableRows"]]
                bi = codes_all.index(b) if b in codes_all else 0
                ei = codes_all.index(js["endTimeTableRow"]["stationShortCode"]) if js["endTimeTableRow"]["stationShortCode"] in codes_all else len(codes_all)
                if bi <= i0 < ei or (bi <= i0 and ei >= i1):
                    self.len_m = js["totalLength"]
                    self.comp_section = js
                    locl = [l["locomotiveType"] for l in sorted(js["locomotives"], key=lambda l: l["location"])]
                    locs = " ".join(locl)
                    wag = [w["wagonType"] for w in sorted(js["wagons"], key=lambda w: w["location"])]
                    if locl and all(x in EMU_TYPES for x in locl):
                        # multiple units (T15): "Sm5 Sm5 (2 units, max 160 km/h)" = one stock file per unit, front
                        # to back (rt_composition_parse: no '+', every name is a vehicle)
                        self.units = len(locl)
                        self.comp_text = "%s (%d unit%s, max %d km/h)" % (locs, len(locl), "" if len(locl) == 1 else "s",
                                                                          js["maximumSpeed"])
                    else:
                        self.comp_text = "%s + %s (%d coaches, max %d km/h)" % (locs, " ".join(wag), len(wag),
                                                                                js["maximumSpeed"])
                    break
        if not self.len_m:
            self.len_m = 200
            self.warn.append("no composition found: length 200 m assumed")
        log("train %s %s %s->%s: %d timetable points, composition %s, %d m"
            % (t["trainType"], t["trainNumber"], self.svc["frm"], self.svc["to"], len(st), self.comp_text, self.len_m))

    # ---- path --------------------------------------------------------------------------------------
    def resolve_path(self):
        bk = self.bk
        wps = []
        for i, e in enumerate(self.tt):
            need = (i == 0 or i == len(self.tt) - 1 or e["commercial"] or e["stopping"] or e["track"])
            if not need or not e["track"]:
                if i == 0 or i == len(self.tt) - 1:
                    raise RuntimeError("no track for end station %s" % e["code"])
                continue
            plat = bk.find_platform(e["code"], e["track"])
            if not plat:
                self.warn.append("no platform for %s track %s: not used as waypoint" % (e["code"], e["track"]))
                continue
            edges = bk.platform_edges(plat)
            if not edges:
                self.warn.append("platform %s has no graph edges" % plat["tunnus"])
                continue
            e["platform"] = plat
            wps.append(dict(code=e["code"], edges=edges, name=plat["tunnus"]))
            log("  waypoint %-4s track %-3s %s (%d m) edges %s" % (e["code"], e["track"], plat["tunnus"], plat["pituus"],
                                                                 [self.inf.tracks[self.g.edges[x].track].name for x in edges]))
        route = bk.resolve(wps)
        # extend at the start: the whole first edge is in; if the train doesn't fit behind the start
        # stop mark, prepend straight predecessors (done after stop marks are known, see extend_start)
        self.route = route
        self.wps = wps

    def build_pieces(self, route):
        pieces = []
        s = 0.0
        for ei, dr, info in route:
            e = self.g.edges[ei]
            p = Piece(e, dr, self.inf.tracks[e.track])
            p.s0 = s
            p.trans_in = info
            s += p.length
            pieces.append(p)
        self.pieces = pieces
        self.length = s
        # global path polyline (for projections)
        pts = []
        for p in pieces:
            for d, xy in p.track.poly.sub(p.d_from, p.d_to):
                sp = p.s_of(d)
                if pts and sp - pts[-1][0] < 0.05:
                    continue
                pts.append((sp, xy[0], xy[1]))
        self.ppts = pts
        self.pgrid = {}
        for i in range(len(pts) - 1):
            x0, y0 = pts[i][1], pts[i][2]
            x1, y1 = pts[i + 1][1], pts[i + 1][2]
            for gx in range(int(min(x0, x1) // 50) - 1, int(max(x0, x1) // 50) + 2):
                for gy in range(int(min(y0, y1) // 50) - 1, int(max(y0, y1) // 50) + 2):
                    self.pgrid.setdefault((gx, gy), []).append(i)

    def path_project(self, p, maxdist=50.0):
        """point -> (s, dist, left_offset) on the path polyline; None if farther than maxdist."""
        cand = self.pgrid.get((int(p[0] // 50), int(p[1] // 50)), [])
        best = None
        for i in cand:
            s0, ax, ay = self.ppts[i]
            s1, bx, by = self.ppts[i + 1]
            dx, dy = bx - ax, by - ay
            L2 = dx * dx + dy * dy
            if L2 <= 0:
                continue
            t = ((p[0] - ax) * dx + (p[1] - ay) * dy) / L2
            t = max(0.0, min(1.0, t))
            qx, qy = ax + t * dx, ay + t * dy
            dist = math.hypot(p[0] - qx, p[1] - qy)
            if dist <= maxdist and (best is None or dist < best[1]):
                cross = (dx * (p[1] - ay) - dy * (p[0] - ax)) / math.sqrt(L2)
                best = (s0 + t * (s1 - s0), dist, cross)
        return best

    def path_point(self, s):
        pts = self.ppts
        lo, hi = 0, len(pts) - 1
        if s <= pts[0][0]:
            return pts[0][1], pts[0][2]
        if s >= pts[-1][0]:
            return pts[-1][1], pts[-1][2]
        while hi - lo > 1:
            mid = (lo + hi) // 2
            if pts[mid][0] <= s:
                lo = mid
            else:
                hi = mid
        t = (s - pts[lo][0]) / ((pts[hi][0] - pts[lo][0]) or 1.0)
        return pts[lo][1] + t * (pts[hi][1] - pts[lo][1]), pts[lo][2] + t * (pts[hi][2] - pts[lo][2])

    def path_heading(self, s):
        a = self.path_point(s - 2.0)
        b = self.path_point(s + 2.0)
        L = math.hypot(b[0] - a[0], b[1] - a[1]) or 1.0
        return (b[0] - a[0]) / L, (b[1] - a[1]) / L

    def pieces_at_track(self, tid):
        return [p for p in self.pieces if p.track.id == tid]

    def s_of_track_d(self, tid, d, tol=0.5):
        for p in self.pieces:
            if p.track.id == tid and p.contains_d(d, tol):
                return p.s_of(d), p
        return None

    def our_ratakm_dir(self, p, rn):
        """+1 if moving along piece p increases ratakm on line rn, -1 if it decreases, 0 unknown."""
        sg = p.track.sign(rn)
        return sg * p.dir


# ---- profiles ---------------------------------------------------------------------------------------
    def speed_profile(self):
        segs = []
        bk = self.bk
        for p in self.pieces:
            ivs = bk.track_speeds(p.track)
            lo, hi = min(p.d_from, p.d_to), max(p.d_from, p.d_to)
            cuts = set([lo, hi])
            for iv, k, ds in ivs:
                for x in iv:
                    if lo < x < hi:
                        cuts.add(x)
            cuts = sorted(cuts)
            for i in range(len(cuts) - 1):
                a, b = cuts[i], cuts[i + 1]
                if b - a < 1e-3:
                    continue
                k = bk.speed_k(p.track, 0.5 * (a + b), p.dir)
                sa, sb = p.s_of(a), p.s_of(b)
                segs.append((min(sa, sb), max(sa, sb), list(k) if k else None))
        segs.sort()
        # diverging switch caps
        caps = []
        for p in self.pieces:
            info = p.trans_in
            if not info or not info.get("diverging"):
                continue
            node = self.g.nodes[info["node"]]
            sw = node.switch or {}
            v = (sw.get("vaihde") or {}).get("nopeus")
            if not v:
                continue
            ln = switch_length(sw)
            s_tip = p.s0
            if info.get("facing"):
                caps.append((s_tip, s_tip + ln, v))
            else:
                caps.append((s_tip - ln, s_tip, v))
        # fill gaps (no data) with the previous limits
        out = []
        last = None
        nodata = 0.0
        for a, b, k in segs:
            if k is None or not any(k):
                nodata += b - a
                k = list(last) if last else None
            if k is None:
                continue
            last = k
            out.append([a, b, k])
        if not out:
            raise RuntimeError("no speed data on the path")
        out[0][0] = 0.0
        if nodata > 0:
            self.warn.append("%.0f m of path without speed data: previous limits carried over" % nodata)
        # apply caps by splitting
        for c0, c1, v in caps:
            new = []
            for a, b, k in out:
                if b <= c0 or a >= c1:
                    new.append([a, b, k])
                    continue
                if a < c0:
                    new.append([a, c0, k])
                kk = [min(x, v) if x else 0 for x in k]
                new.append([max(a, c0), min(b, c1), kk])
                if b > c1:
                    new.append([c1, b, k])
            out = new
        # to RtSpeedSeg: start positions, merge equal neighbours and slivers < 1 m
        res = []
        for a, b, k in out:
            sa = mm(a)
            if res and (res[-1][1] == k or b - a < 1.0):
                continue
            if res and sa <= res[-1][0]:
                res[-1] = (res[-1][0], k)
                continue
            res.append((sa, k))
        self.speed = res
        self.caps = caps
        return res

    def height_profile(self):
        pts = []
        cmp = []
        for p in self.pieces:
            t = p.track
            for kp in t.raw.get("korkeuspisteet", []):
                loc = kp["sijainti"]
                d = t.d_of(loc["ratanumero"], rb_infra.km_m(loc))
                if d is None or not p.contains_d(d, 0.5):
                    continue
                z = kp.get("korkeusN2000")
                if z is None:
                    continue
                pts.append((p.s_of(d), z))
            for gp in t.raw.get("kaltevuudenmuutospisteet", []):
                loc = gp["sijainti"]
                d = t.d_of(loc["ratanumero"], rb_infra.km_m(loc))
                if d is None or not p.contains_d(d, 0.5):
                    continue
                g_up = gp.get("nousevaKaltevuus")
                sgn = self.our_ratakm_dir(p, loc["ratanumero"])
                if g_up is not None and sgn:
                    cmp.append((p.s_of(d), g_up * sgn if sgn > 0 else gp.get("laskevaKaltevuus", 0.0)))
        pts.sort()
        merged = []
        for s, z in pts:
            if merged and s - merged[-1][0] < 15.0:
                merged[-1] = ((merged[-1][0] + s) / 2, (merged[-1][1] + z) / 2)
            else:
                merged.append((s, z))
        if not merged:
            raise RuntimeError("no height data")
        merged = self.fill_end_heights(merged)
        self.hpts = merged
        grade = []
        z0 = merged[0][1]
        grade.append((0, 0, mm(z0)))
        for i in range(len(merged) - 1):
            s, z = merged[i]
            s2, z2 = merged[i + 1]
            g = (z2 - z) / (s2 - s)
            si = mm(s)
            if si <= grade[-1][0]:
                grade[-1] = (grade[-1][0], int(round(g * 10000)), mm(z))
            else:
                grade.append((si, int(round(g * 10000)), mm(z)))
        s, z = merged[-1]
        if mm(s) > grade[-1][0] and mm(s) < mm(self.length):
            grade.append((mm(s), 0, mm(z)))
        # compare with the published gradient change points (sanity)
        worst = 0.0
        for s, gv in cmp:
            g = self.grade_at(grade, mm(s) + 5000) / 10000.0
            if abs(g - gv) > worst:
                worst = abs(g - gv)
        log("  heights: %d points, z %.1f..%.1f m; max |our gradient - published| = %.2f permille"
            % (len(merged), min(z for _, z in merged), max(z for _, z in merged), worst * 1000))
        self.grade = grade
        return grade

    def fill_end_heights(self, merged):
        """T15: a path end without Infra height points (IC 142: its first 2.6 km, Riihimaki platform track 1 and the
        tracks behind it) used to be flat at the nearest point's height (96.6 m instead of ~91.3 m). Fill such ends
        (longer than HEIGHT_GAP_MIN) from the neighbouring tracks' own height points: every HEIGHT_FILL_STEP m of the
        gap, each other track within HEIGHT_FILL_DIST m whose height points bracket the projected position (no
        extrapolation) gives its interpolated height, inverse-distance weighted. Linear between filled points as
        everywhere else. Interior gaps are left as they are (linear between real points)."""
        L = self.length
        gaps = []
        if merged[0][0] > HEIGHT_GAP_MIN:
            gaps.append((0.0, merged[0][0] - 15.0))
        if L - merged[-1][0] > HEIGHT_GAP_MIN:
            gaps.append((merged[-1][0] + 15.0, L))
        if not gaps:
            return merged
        ours = set(p.track.id for p in self.pieces)
        added = []
        for a, b in gaps:
            z_flat = merged[0][1] if a == 0.0 else merged[-1][1]
            got_pts = []
            n = max(1, int(math.ceil((b - a) / HEIGHT_FILL_STEP)))
            got = 0
            for k in range(n + 1):
                s = a + (b - a) * k / n
                x, y = self.path_point(s)
                acc = wsum = 0.0
                srcs = []
                for t in self.inf.tracks.values():
                    bb = t.poly.bbox
                    if not (bb[0] - HEIGHT_FILL_DIST < x < bb[2] + HEIGHT_FILL_DIST and
                            bb[1] - HEIGHT_FILL_DIST < y < bb[3] + HEIGHT_FILL_DIST):
                        continue
                    d, dist, _ = t.poly.project((x, y))
                    if dist > HEIGHT_FILL_DIST:
                        continue
                    zz = track_heights(t)
                    if len(zz) < 2 or not (zz[0][0] - 1.0 <= d <= zz[-1][0] + 1.0):
                        continue
                    z = interp_pairs(zz, d)
                    w = 1.0 / (dist + 1.0)
                    acc += w * z
                    wsum += w
                    srcs.append(t.name + ("*" if t.id in ours else ""))
                if wsum > 0:
                    got_pts.append((s, acc / wsum))
                    got += 1
            dzmax = max([abs(z - z_flat) for s, z in got_pts] or [0.0])
            use = dzmax > HEIGHT_FILL_MIN_DZ
            if use:
                added.extend(got_pts)
            log("  heights (T15): path end %.0f..%.0f m has no Infra height points: neighbouring tracks within %.0f m "
                "give %d of %d samples, max %.2f m from the flat %.2f m: %s" % (
                    a, b, HEIGHT_FILL_DIST, got, n + 1, dzmax, z_flat,
                    "filled" if use else "kept flat (difference <= %.1f m)" % HEIGHT_FILL_MIN_DZ))
        if not added:
            return merged
        out = sorted(merged + added)
        zs = [z for s, z in added]
        log("  heights (T15): %d filled points, z %.2f..%.2f m; first real point s=%.0f z=%.2f, last s=%.0f z=%.2f"
            % (len(added), min(zs), max(zs), merged[0][0], merged[0][1], merged[-1][0], merged[-1][1]))
        self.height_filled = added
        return out

    @staticmethod
    def grade_at(grade, s):
        g = grade[0][1]
        for gs, gg, _ in grade:
            if gs <= s:
                g = gg
            else:
                break
        return g

    def height_at(self, s):
        h = self.hpts
        if s <= h[0][0]:
            return h[0][1]
        if s >= h[-1][0]:
            return h[-1][1]
        lo, hi = 0, len(h) - 1
        while hi - lo > 1:
            mid = (lo + hi) // 2
            if h[mid][0] <= s:
                lo = mid
            else:
                hi = mid
        t = (s - h[lo][0]) / (h[hi][0] - h[lo][0])
        return h[lo][1] + t * (h[hi][1] - h[lo][1])

    def curve_profile(self):
        """radius from heading change over a 40 m chord, sampled every 10 m, smoothed, bucketed."""
        step = 10.0
        n = int(self.length / step)
        heads = []
        for i in range(n + 1):
            s = i * step
            a = self.path_point(s - 20.0)
            b = self.path_point(s + 20.0)
            heads.append(math.atan2(b[1] - a[1], b[0] - a[0]))
        kap = []
        for i in range(len(heads)):
            a = heads[max(0, i - 2)]
            b = heads[min(len(heads) - 1, i + 2)]
            dth = b - a
            while dth > math.pi:
                dth -= 2 * math.pi
            while dth < -math.pi:
                dth += 2 * math.pi
            span = (min(len(heads) - 1, i + 2) - max(0, i - 2)) * step
            kap.append(dth / span if span > 0 else 0.0)
        # smooth (5-tap moving average = 50 m)
        sm = []
        for i in range(len(kap)):
            w = kap[max(0, i - 2):i + 3]
            sm.append(sum(w) / len(w))
        segs = []
        for i, k in enumerate(sm):
            r = 0
            if abs(k) > 1.0 / 6000.0:
                r = 1.0 / k
                # quantise: 2 significant figures-ish (25 m steps under 1000 m, 100 m above)
                q = 25 if abs(r) < 1000 else 100
                r = int(round(r / q) * q)
            s = mm(i * step)
            if segs and segs[-1][1] == r:
                continue
            segs.append((s, int(r)))
        # drop segments shorter than 20 m that flip back (noise)
        clean = [segs[0]]
        for j in range(1, len(segs)):
            if j + 1 < len(segs) and segs[j + 1][0] - segs[j][0] < 20000 and segs[j - 1][1] == segs[j + 1][1]:
                continue
            if clean[-1][1] == segs[j][1]:
                continue
            clean.append(segs[j])
        clean[0] = (0, clean[0][1])
        self.curve = clean
        return clean


def track_heights(t):
    """Infra korkeuspisteet of track t as sorted [(d, z N2000)] (cached on the track)."""
    c = getattr(t, "_h_pairs", None)
    if c is not None:
        return c
    zz = []
    for kp in t.raw.get("korkeuspisteet") or []:
        loc = kp["sijainti"]
        d = t.d_of(loc["ratanumero"], rb_infra.km_m(loc))
        if d is not None and kp.get("korkeusN2000") is not None and -5.0 <= d <= t.L + 5.0:
            zz.append((d, kp["korkeusN2000"]))
    zz.sort()
    t._h_pairs = zz
    return zz


def interp_pairs(zz, d):
    if d <= zz[0][0]:
        return zz[0][1]
    if d >= zz[-1][0]:
        return zz[-1][1]
    for i in range(len(zz) - 1):
        if zz[i][0] <= d <= zz[i + 1][0]:
            sp = zz[i + 1][0] - zz[i][0]
            return zz[i][1] + (zz[i + 1][1] - zz[i][1]) * ((d - zz[i][0]) / sp if sp > 0 else 0.0)
    return zz[-1][1]


def switch_length(sw):
    """switch length (tip -> heel joint) estimate in m from the curve radius."""
    v = sw.get("vaihde") or {}
    try:
        r = float(v.get("kaarresade") or 0)
    except ValueError:
        r = 0
    if r <= 0:
        return 35.0
    # tangent geometry: length ~ sqrt(2 * R * offset), offset ~ 1.6 m between track centres at the heel
    return max(20.0, min(90.0, math.sqrt(2.0 * r * 1.6) * 1.3))


def main(argv):
    import rb_objects
    return rb_objects.main(argv, Baker, ServiceBake, SERVICES, log, _logf)


if __name__ == "__main__":
    sys.exit(main(sys.argv))
