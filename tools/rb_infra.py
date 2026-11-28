"""rb_infra.py - Infra-API cache loader, track model and track graph for routebake.py.

Model (docs/BAKE_NOTES.md has the reasoning):
  * Track (raide): polyline in EPSG:3067, distance d along it in metres (0 = first vertex).
  * ratakm -> d calibration per (track, ratanumero) from every element/km post on the track that has
    both a coordinate and a ratakm (ratakm is only a label; d comes from the geometry).
  * Graph: tracks are cut at junctions (switch points and plain track joints) into edges. A move from
    one edge to another through a junction is allowed when the two legs leave the junction in nearly
    opposite directions AND (same track, or the switch's raideyhteydet connects the two tracks, or the
    junction is a plain joint). This reproduces etu<->taka / etu<->vasen|oikea and forbids taka<->vasen.
"""
import glob
import json
import math
import os

HERE = os.path.dirname(os.path.abspath(__file__))
CACHE = os.path.join(HERE, "cache")
REVISION = "16606"
TIME = "2026-11-22T22:00:00Z"


# ---- loading ---------------------------------------------------------------------------------------
def _valid(v):
    a, b = v.get("objektinVoimassaoloaika", "0/9").split("/")
    return a <= TIME < b


def corridor_tile_tags(corridor):
    """tile tags ("392_6696") of a fetched corridor, from infra_fetch's tiles_<corridor>.json."""
    fn = os.path.join(CACHE, "infra", REVISION, "tiles_%s.json" % corridor)
    with open(fn, "rb") as f:
        d = json.loads(f.read().decode("utf-8"))
    return set("%d_%d" % (t[0] // 1000, t[1] // 1000) for t in d["tiles"])


def load_layer(layer, corridors=("hki_ri",)):
    """Merge the cached tiles of a layer for the given corridors (T21: only their tiles, not every tile in the
    cache, so a new corridor never changes an older corridor's bake); one valid version per object id."""
    base = os.path.join(CACHE, "infra", REVISION)
    tags = set()
    for c in corridors:
        tags |= corridor_tile_tags(c)
    files = sorted(fn for fn in (os.path.join(base, "tiles", "%s_%s.json" % (layer, t)) for t in tags)
                   if os.path.exists(fn))          # corridor-wide layers have no tiles
    for c in corridors:
        files += sorted(glob.glob(os.path.join(base, "%s_%s.json" % (layer, c))))
    out = {}
    for fn in files:
        with open(fn, "rb") as f:
            d = json.loads(f.read().decode("utf-8"))
        for oid, versions in d.items():
            if oid in out:
                continue
            pick = None
            for v in versions:
                if _valid(v):
                    pick = v
                    break
            if pick is None and versions:
                pick = versions[0]
            if pick is not None:
                out[oid] = pick
    return out


def km_m(loc):
    """{ratakm, etaisyys} -> metres label (km*1000 + m)."""
    return loc["ratakm"] * 1000 + loc["etaisyys"]


# ---- geometry --------------------------------------------------------------------------------------
class Polyline(object):
    def __init__(self, pts):
        clean = [tuple(pts[0])]
        for p in pts[1:]:
            if math.hypot(p[0] - clean[-1][0], p[1] - clean[-1][1]) > 1e-3:
                clean.append((p[0], p[1]))
        self.pts = clean
        self.cum = [0.0]
        for i in range(1, len(clean)):
            self.cum.append(self.cum[-1] + math.hypot(clean[i][0] - clean[i - 1][0], clean[i][1] - clean[i - 1][1]))
        self.length = self.cum[-1]
        xs = [p[0] for p in clean]
        ys = [p[1] for p in clean]
        self.bbox = (min(xs), min(ys), max(xs), max(ys))

    def project(self, p):
        """-> (d, dist, signed_left) of the nearest point. signed_left > 0 = p left of the direction of increasing d."""
        best = (1e30, 0.0, 0.0)
        px, py = p[0], p[1]
        pts = self.pts
        for i in range(len(pts) - 1):
            ax, ay = pts[i]
            bx, by = pts[i + 1]
            dx, dy = bx - ax, by - ay
            L2 = dx * dx + dy * dy
            t = ((px - ax) * dx + (py - ay) * dy) / L2 if L2 > 0 else 0.0
            if t < 0.0:
                t = 0.0
            elif t > 1.0:
                t = 1.0
            qx, qy = ax + t * dx, ay + t * dy
            dist = math.hypot(px - qx, py - qy)
            if dist < best[0]:
                L = math.sqrt(L2) if L2 > 0 else 1.0
                cross = (dx * (py - ay) - dy * (px - ax)) / L
                best = (dist, self.cum[i] + t * (self.cum[i + 1] - self.cum[i]), cross)
        return best[1], best[0], best[2]

    def seg_index(self, d):
        lo, hi = 0, len(self.cum) - 1
        while hi - lo > 1:
            mid = (lo + hi) // 2
            if self.cum[mid] <= d:
                lo = mid
            else:
                hi = mid
        return lo

    def point(self, d):
        if d <= 0:
            i, t = 0, 0.0
            d = 0.0
        elif d >= self.length:
            i = len(self.pts) - 2
            t = 1.0
        else:
            i = self.seg_index(d)
            seg = self.cum[i + 1] - self.cum[i]
            t = (d - self.cum[i]) / seg if seg > 0 else 0.0
        ax, ay = self.pts[i]
        bx, by = self.pts[i + 1]
        return ax + t * (bx - ax), ay + t * (by - ay)

    def heading(self, d):
        """unit vector of increasing d at d."""
        i = self.seg_index(min(max(d, 0.0), self.length - 1e-6))
        ax, ay = self.pts[i]
        bx, by = self.pts[i + 1]
        L = math.hypot(bx - ax, by - ay) or 1.0
        return (bx - ax) / L, (by - ay) / L

    def sub(self, d0, d1):
        """vertices from d0 to d1 (either order), including the interpolated end points."""
        rev = d1 < d0
        a, b = (d1, d0) if rev else (d0, d1)
        out = [(a, self.point(a))]
        for i, c in enumerate(self.cum):
            if a < c < b:
                out.append((c, self.pts[i]))
        out.append((b, self.point(b)))
        if rev:
            out.reverse()
        return out


# ---- tracks ----------------------------------------------------------------------------------------
class Track(object):
    def __init__(self, o):
        self.id = o["tunniste"]
        self.name = o.get("tunnus", "")
        self.comm = o.get("kaupallinenNumero") or ""
        self.main = bool(o.get("paaraide"))
        self.electrified = bool(o.get("sahkoistetty"))
        self.raw = o
        lines = o["geometria"]
        pts = list(lines[0])
        for ln in lines[1:]:
            pts.extend(ln)
        self.poly = Polyline(pts)
        self.L = self.poly.length
        self.cal = {}          # ratanumero -> list of (m, d)
        self.fit = {}          # ratanumero -> (ms, ds, sign)

    def add_cal(self, ratanumero, m, d):
        self.cal.setdefault(ratanumero, []).append((m, d))

    def finish_cal(self):
        for rn, pts in self.cal.items():
            pts = sorted(set(pts))
            if len(pts) >= 2:
                # orientation by least squares slope sign
                n = len(pts)
                mm = sum(p[0] for p in pts) / n
                md = sum(p[1] for p in pts) / n
                cov = sum((p[0] - mm) * (p[1] - md) for p in pts)
                sign = 1 if cov >= 0 else -1
            else:
                sign = self._guess_sign(rn, pts)
            # keep a monotone subsequence (drop outliers): greedy LIS on d*sign
            keep = _lis(pts, sign)
            self.fit[rn] = ([p[0] for p in keep], [p[1] for p in keep], sign)
        # ratanumeros from ratakmvalit without calibration points: use the interval ends
        for v in self.raw.get("ratakmvalit", []):
            rn = v["ratanumero"]
            if rn in self.fit:
                continue
            m0, m1 = km_m(v["alku"]), km_m(v["loppu"])
            self.fit[rn] = ([m0, m1], [0.0, self.L], 1) if m1 >= m0 else ([m1, m0], [self.L, 0.0], -1)

    def _guess_sign(self, rn, pts):
        for v in self.raw.get("ratakmvalit", []):
            if v["ratanumero"] == rn and pts:
                m0, m1 = km_m(v["alku"]), km_m(v["loppu"])
                m, d = pts[0]
                # which end is alku: if d near 0 and m near m0 -> +1
                if abs((m - m0) - d) < abs((m - m0) + d - self.L):
                    return 1
                return -1
        return 1

    def sign(self, rn):
        """+1 if d grows with ratakm on line rn, -1 if it shrinks, 0 unknown."""
        f = self.fit.get(rn)
        if f:
            return f[2]
        if self.fit:
            return list(self.fit.values())[0][2]
        return 0

    def d_of(self, rn, m):
        """ratakm label -> d (may fall outside [0, L]); None if no calibration for rn."""
        f = self.fit.get(rn)
        if not f:
            return None
        ms, ds, sign = f
        if len(ms) == 1:
            return ds[0] + sign * (m - ms[0])
        if m <= ms[0]:
            return ds[0] + sign * (m - ms[0])
        if m >= ms[-1]:
            return ds[-1] + sign * (m - ms[-1])
        lo, hi = 0, len(ms) - 1
        while hi - lo > 1:
            mid = (lo + hi) // 2
            if ms[mid] <= m:
                lo = mid
            else:
                hi = mid
        t = (m - ms[lo]) / float(ms[hi] - ms[lo]) if ms[hi] != ms[lo] else 0.0
        return ds[lo] + t * (ds[hi] - ds[lo])

    def m_of(self, rn, d):
        """inverse of d_of (for km labels)."""
        f = self.fit.get(rn)
        if not f:
            return None
        ms, ds, sign = f
        if len(ms) == 1:
            return ms[0] + sign * (d - ds[0])
        pairs = sorted(zip(ds, ms))
        if d <= pairs[0][0]:
            return pairs[0][1] + sign * (d - pairs[0][0])
        if d >= pairs[-1][0]:
            return pairs[-1][1] + sign * (d - pairs[-1][0])
        for i in range(len(pairs) - 1):
            if pairs[i][0] <= d <= pairs[i + 1][0]:
                span = pairs[i + 1][0] - pairs[i][0]
                t = (d - pairs[i][0]) / span if span > 0 else 0.0
                return pairs[i][1] + t * (pairs[i + 1][1] - pairs[i][1])
        return None

    def interval(self, kmv):
        """ratakmvali {ratanumero, alku, loppu} -> (d0, d1) sorted and clamped, or None."""
        rn = kmv["ratanumero"]
        a = self.d_of(rn, km_m(kmv["alku"]))
        b = self.d_of(rn, km_m(kmv["loppu"]))
        if a is None or b is None:
            return None
        if b < a:
            a, b = b, a
        a = max(0.0, a)
        b = min(self.L, b)
        if b <= a:
            return None
        return a, b


def _lis(pts, sign):
    """longest subsequence of (m, d) sorted by m with d strictly monotone in direction sign."""
    n = len(pts)
    if n <= 2:
        return pts
    best = [1] * n
    prev = [-1] * n
    for i in range(n):
        for j in range(i):
            if (pts[i][1] - pts[j][1]) * sign > 0 and best[j] + 1 > best[i]:
                best[i] = best[j] + 1
                prev[i] = j
    i = max(range(n), key=lambda k: best[k])
    out = []
    while i >= 0:
        out.append(pts[i])
        i = prev[i]
    out.reverse()
    return out


class Infra(object):
    """All cached layers + derived track model."""

    def __init__(self, log=None, corridors=("hki_ri",)):
        self.log = log or (lambda s: None)
        self.corridors = tuple(corridors)
        c = self.corridors
        self.raw_tracks = load_layer("raiteet", c)
        self.elements = dict((k, v) for k, v in load_layer("elementit", c).items() if v.get("kaytossa", True))
        self.platforms = load_layer("laiturit", c)
        self.crossings = load_layer("tasoristeykset", c)
        self.tunnels = load_layer("tunnelit", c)
        self.bridges = load_layer("sillat", c)
        self.kmposts = load_layer("kilometrimerkit", c)
        self.stations = load_layer("rautatieliikennepaikat", c)
        self.station_parts = load_layer("liikennepaikanosat", c)
        self.tracks = {}
        for k, o in self.raw_tracks.items():
            if o.get("geometria"):
                self.tracks[k] = Track(o)
        self.log("loaded %d tracks, %d elements, %d platforms, %d stations, %d station parts"
                 % (len(self.tracks), len(self.elements), len(self.platforms), len(self.stations), len(self.station_parts)))
        self.elem_d = {}       # (element id, track id) -> (d, dist, left)
        self._calibrate()

    def _calibrate(self):
        bad = 0
        for eid, e in self.elements.items():
            g = e.get("geometria")
            if not g or not isinstance(g[0], (int, float)):
                continue
            for tid in e.get("raiteet", []):
                t = self.tracks.get(tid)
                if not t:
                    continue
                d, dist, left = t.poly.project(g)
                self.elem_d[(eid, tid)] = (d, dist, left)
                if dist > 15.0:
                    bad += 1
                    continue
                for loc in e.get("ratakmsijainnit", []):
                    t.add_cal(loc["ratanumero"], km_m(loc), d)
        for t in self.tracks.values():
            t.finish_cal()
        self.log("calibrated tracks (%d element positions > 15 m off their track ignored)" % bad)

    def element_d(self, eid, tid):
        r = self.elem_d.get((eid, tid))
        if r is None:
            e = self.elements[eid]
            t = self.tracks[tid]
            r = t.poly.project(e["geometria"])
            self.elem_d[(eid, tid)] = r
        return r


# ---- graph -------------------------------------------------------------------------------------------
class Edge(object):
    __slots__ = ("idx", "track", "d0", "d1", "node0", "node1", "length")

    def __init__(self, idx, track, d0, d1):
        self.idx = idx
        self.track = track
        self.d0 = d0
        self.d1 = d1
        self.node0 = None
        self.node1 = None
        self.length = d1 - d0


class Node(object):
    def __init__(self, key, pt, switch=None):
        self.key = key
        self.pt = pt
        self.switch = switch       # element dict for switches
        self.ends = []             # (edge idx, end 0/1)
        self.pairs = None          # switch: dict (tidA, tidB) -> (roleA, roleB)


class Graph(object):
    def __init__(self, infra, log=None):
        self.inf = infra
        self.log = log or (lambda s: None)
        self.edges = []
        self.nodes = {}
        self.trans = {}            # (edge, dir) -> list of (edge2, dir2, node key, info)
        self._build()

    def _build(self):
        inf = self.inf
        cuts = {}                  # tid -> list of (d, node key)
        # switches
        nsw = 0
        for eid, e in inf.elements.items():
            if e.get("tyyppi") != "vaihde":
                continue
            v = e.get("vaihde") or {}
            g = e.get("geometria")
            if not g:
                continue
            node = Node(eid, (g[0], g[1]), switch=e)
            node.pairs = {}
            tids = set()
            for c in v.get("raideyhteydet", []):
                a, b = c["mista"], c["minne"]
                tids.add(a)
                tids.add(b)
                node.pairs[(a, b)] = (c["mistaRooli"], c["minneRooli"])
                node.pairs[(b, a)] = (c["minneRooli"], c["mistaRooli"])
            for tid in e.get("raiteet", []):
                tids.add(tid)
            ok = False
            for tid in tids:
                t = inf.tracks.get(tid)
                if not t:
                    continue
                d, dist, _ = t.poly.project(node.pt)
                if dist > 2.0:
                    continue
                if d < 0.5:
                    d = 0.0
                elif d > t.L - 0.5:
                    d = t.L
                cuts.setdefault(tid, []).append((d, eid))
                ok = True
            if ok:
                self.nodes[eid] = node
                nsw += 1
        # plain joints: track end points that coincide with another track's end, not at a switch
        free = []
        for tid, t in inf.tracks.items():
            for d, p in ((0.0, t.poly.pts[0]), (t.L, t.poly.pts[-1])):
                if any(abs(c[0] - d) < 0.5 for c in cuts.get(tid, [])):
                    continue
                free.append((tid, d, p))
        grid = {}
        for i, (tid, d, p) in enumerate(free):
            grid.setdefault((int(p[0] // 2), int(p[1] // 2)), []).append(i)
        used = set()
        njoint = 0
        for i, (tid, d, p) in enumerate(free):
            if i in used:
                continue
            gx, gy = int(p[0] // 2), int(p[1] // 2)
            grp = [i]
            for dx in (-1, 0, 1):
                for dy in (-1, 0, 1):
                    for j in grid.get((gx + dx, gy + dy), []):
                        if j != i and j not in used and free[j][0] != tid and \
                                math.hypot(free[j][2][0] - p[0], free[j][2][1] - p[1]) < 0.5:
                            grp.append(j)
            if len(grp) < 2:
                continue
            nk = "J%d_%d" % (int(p[0]), int(p[1]))
            self.nodes[nk] = Node(nk, p)
            for j in grp:
                used.add(j)
                cuts.setdefault(free[j][0], []).append((free[j][1], nk))
            njoint += 1
        # cut tracks into edges
        for tid, t in inf.tracks.items():
            cl = sorted(cuts.get(tid, []))
            ds = [0.0] + [c[0] for c in cl if 0.0 < c[0] < t.L] + [t.L]
            ds = sorted(set(round(x, 3) for x in ds))
            at = {}
            for d, nk in cl:
                at.setdefault(round(d, 3), []).append(nk)
            for i in range(len(ds) - 1):
                if ds[i + 1] - ds[i] < 0.05:
                    continue
                ed = Edge(len(self.edges), tid, ds[i], ds[i + 1])
                self.edges.append(ed)
                for end, dd in ((0, ds[i]), (1, ds[i + 1])):
                    nks = at.get(round(dd, 3), [])
                    if nks:
                        nk = nks[0]
                        if end == 0:
                            ed.node0 = nk
                        else:
                            ed.node1 = nk
                        self.nodes[nk].ends.append((ed.idx, end))
        self.track_edges = {}
        for ed in self.edges:
            self.track_edges.setdefault(ed.track, []).append(ed.idx)
        # transitions
        ntr = 0
        for nk, node in self.nodes.items():
            legs = []
            for ei, end in node.ends:
                ed = self.edges[ei]
                t = inf.tracks[ed.track]
                look = min(8.0, ed.length)
                dn = ed.d0 if end == 0 else ed.d1
                sg = 1.0 if end == 0 else -1.0
                p2 = t.poly.point(dn + sg * look)
                p3 = t.poly.point(min(t.L, max(0.0, dn + sg * 30.0)))   # far look along the track
                vx, vy = p2[0] - node.pt[0], p2[1] - node.pt[1]
                L = math.hypot(vx, vy) or 1.0
                fx, fy = p3[0] - node.pt[0], p3[1] - node.pt[1]
                F = math.hypot(fx, fy) or 1.0
                legs.append((ei, end, ed.track, (vx / L, vy / L), (fx / F, fy / F)))
            for a in legs:
                choices = []
                for b in legs:
                    if a[0] == b[0]:
                        continue
                    dot = a[3][0] * b[3][0] + a[3][1] * b[3][1]
                    if dot > -0.5:
                        continue
                    info = {"node": nk, "diverging": False, "facing": False, "switch": node.switch is not None}
                    if node.switch is not None:
                        if a[2] != b[2] and (a[2], b[2]) not in node.pairs:
                            continue
                        roles = node.pairs.get((a[2], b[2]))
                        if roles:
                            info["roles"] = roles
                    fdot = a[4][0] * b[4][0] + a[4][1] * b[4][1]
                    choices.append((fdot, b, info))
                if not choices:
                    continue
                straight = min(c[0] for c in choices)
                for fdot, b, info in choices:
                    roles = info.get("roles")
                    if roles and (set(roles) & set(("vasen", "oikea", "etu", "taka"))):
                        info["diverging"] = roles[0] in ("vasen", "oikea") or roles[1] in ("vasen", "oikea")
                    elif node.switch is not None:
                        # slips / crossings (roles a-d): the most opposite leg is straight, others diverge
                        info["diverging"] = len(choices) > 1 and fdot > straight + 1e-4
                    info["facing"] = len(choices) > 1
                    # arrive along edge a towards this node, leave along edge b
                    dir_a = 1 if a[1] == 1 else -1      # arriving at end 1 means moving d0 -> d1
                    dir_b = 1 if b[1] == 0 else -1      # leaving from end 0 means moving d0 -> d1
                    self.trans.setdefault((a[0], dir_a), []).append((b[0], dir_b, info))
                    ntr += 1
        self.log("graph: %d edges, %d switch nodes, %d joints, %d transitions" % (len(self.edges), nsw, njoint, ntr))

    def edges_of_track(self, tid):
        return self.track_edges.get(tid, [])
