"""rb_vtrk.py - neighbouring tracks for drawing (.rrp VTRK/VTPT sections, T12) for routebake.py.

Every Infra track piece within CORRIDOR m of our path that the path does not use (parallel main tracks, side and
platform tracks, sidings, yard tracks, the connecting tracks of switches and crossovers), as continuous smoothed
polylines in the GEOP frame. Drawing only: nothing here feeds the sim. Method (docs/BAKE_NOTES.md "Neighbouring
tracks (T12)"):

  1. Candidates: graph edges (rb_infra.Graph: tracks cut at switches and joints) not on our path with a point
     within CAND m of the smoothed path.
  2. Chains: starting from the longest main-track edges, follow the straight (non-diverging) continuation through
     switches and joints while the next edge is a free candidate. Diverging legs start their own chains.
  3. Smooth each chain like GEOP (rb_geom.smooth_xy_at: 160 m low-pass smoothing spline, Huber + tolerance
     passes, ~5 m samples). The chain is padded with up to PAD m of its straight continuation (any track, also
     our path) at both ends, so a short crossover curve is in the middle of a long signal and keeps its shape,
     then trimmed. Joggles at joints (0.2 m steps, up to 2 m between the cut points of different tracks at a
     switch) vanish.
  4. Ends that join our path or an earlier chain at a switch/joint are moved onto that line (the smoothed GEOP or
     the earlier chain), blended out over SNAP m, so the drawn tracks meet without steps.
  5. Clip to CORRIDOR m from the smoothed path; split where kind/electrification changes (shared point).
  6. z = the path height (GRAD, rt_path_height) at the nearest path point + a correction dz = (Infra height of
     the track - path height) where the track has Infra height points (median |dz| ~1 cm on parallel tracks; up
     to ~10 m on flyovers), interpolated along the chain in between and 0 where the chain joins our path. Not
     compared where the path itself has no height points (it is flat there: IC 142's first 2.6 km at Riihimaki).
  7. Thin the 5 m samples: keep a point when the chord to the next kept point would leave any sample by more than
     TOL_XY / TOL_Z or be longer than MAX_STEP.
Stdlib only.
"""
import math

import rb_geom
import rb_infra

CORRIDOR = 60.0      # m from the smoothed path: what is drawn
CAND = 75.0          # m: candidate edges (some point within this)
PAD = 100.0          # m of straight continuation used as smoothing context at chain ends
SNAP = 30.0          # m over which an end offset onto the joined line is blended out
MIN_LEN = 12.0       # m: drop clipped fragments shorter than this
TOL_XY = 0.02        # m: thinning tolerance (horizontal)
TOL_Z = 0.01         # m: thinning tolerance (vertical)
MAX_STEP = 20.0      # m: longest chord between kept points
H = 5.0              # m: smoothing sample spacing
LC_MAIN = 160.0      # m: smoothing cut-off wavelength for chains of main tracks only (as GEOP)
LC_SIDE = 80.0       # m: for chains with side/yard tracks (tight turnout curves and S-bends keep their shape)
RAMP_G = 0.010      # height ramp from our level to a track's own Infra heights: at most 10 permille ...
RAMP_MAX = 300.0     # ... over at most 300 m
HEIGHT_PASSES = 6    # max passes for the joined-level heights
SIG_SIDE = 2.8       # m: signal mast from its track centreline (as rb_objects.SIDE_OFFSET for our signals)

KIND_MAIN, KIND_SIDE, KIND_YARD = 0, 1, 2
KIND_NAMES = ("main", "side", "yard")
YARD_USES = set(("Säilytysraide", "Seisontaraide", "Huoltoraide", "Palveluraide"))
YARD_PLACES = set(("ILR", "PSLT", "RILA", "RIT", "HYT", "PAU"))   # Ilmala, Pasila freight/car-train, RI/HY yards

# RtVisFlags (core/rt_path.h); END_x = START_x << 1
F_START_LINK = 0x0001     # this end continues into / branches from another drawn track (our path or a VTRK)
F_END_LINK = 0x0002
F_START_PATH = 0x0004     # ... and that track is our path
F_END_PATH = 0x0008
F_START_SWITCH = 0x0010   # the end is at a switch (tracks meet: draw the switch there)
F_END_SWITCH = 0x0020
F_START_DEAD = 0x0040     # the track ends here (no further track in the data)
F_END_DEAD = 0x0080
F_START_BUFFER = 0x0100   # ... with an Infra buffer stop (puskin) within 30 m
F_END_BUFFER = 0x0200
F_PLATFORM = 0x0400       # an Infra platform (laituri) lies along this track


def track_kind(t):
    if t.main:
        return KIND_MAIN
    uses = set(t.raw.get("kayttotarkoitukset") or [])
    if uses & YARD_USES or t.name.split(" ")[0] in YARD_PLACES:
        return KIND_YARD
    return KIND_SIDE


# ---- the smoothed path: nearest point queries ----------------------------------------------------------------
class PathProj(object):
    """projection onto the smoothed centreline (GEOP: geo_s, geo_x, geo_y; absolute EPSG:3067)."""

    CELL = 80.0

    def __init__(self, ss, X, Y):
        self.ss, self.X, self.Y = ss, X, Y
        self.grid = {}
        c = self.CELL
        for k in range(len(ss) - 1):
            for gx in range(int(min(X[k], X[k + 1]) // c), int(max(X[k], X[k + 1]) // c) + 1):
                for gy in range(int(min(Y[k], Y[k + 1]) // c), int(max(Y[k], Y[k + 1]) // c) + 1):
                    self.grid.setdefault((gx, gy), []).append(k)

    def project(self, x, y, maxdist=CAND):
        """-> (s, dist, left, qx, qy) of the nearest point, or None beyond maxdist (<= CELL)."""
        c = self.CELL
        gx, gy = int(x // c), int(y // c)
        best = None
        X, Y, ss = self.X, self.Y, self.ss
        for ix in (gx - 1, gx, gx + 1):
            for iy in (gy - 1, gy, gy + 1):
                for k in self.grid.get((ix, iy), ()):
                    ax, ay = X[k], Y[k]
                    dx, dy = X[k + 1] - ax, Y[k + 1] - ay
                    L2 = dx * dx + dy * dy
                    t = 0.0 if L2 <= 0 else ((x - ax) * dx + (y - ay) * dy) / L2
                    if t < 0.0:
                        t = 0.0
                    elif t > 1.0:
                        t = 1.0
                    qx, qy = ax + t * dx, ay + t * dy
                    d = math.hypot(x - qx, y - qy)
                    if d <= maxdist and (best is None or d < best[1]):
                        L = math.sqrt(L2) if L2 > 0 else 1.0
                        left = (dx * (y - ay) - dy * (x - ax)) / L
                        best = (ss[k] + t * (ss[k + 1] - ss[k]), d, left, qx, qy)
        return best

    def frame(self, s):
        """point and unit heading of the smoothed line at s (linear between the 5 m points)."""
        ss = self.ss
        lo, hi = 0, len(ss) - 1
        if s <= ss[0]:
            lo, hi = 0, 1
        elif s >= ss[-1]:
            lo, hi = len(ss) - 2, len(ss) - 1
        else:
            while hi - lo > 1:
                m = (lo + hi) // 2
                if ss[m] <= s:
                    lo = m
                else:
                    hi = m
        t = (s - ss[lo]) / ((ss[hi] - ss[lo]) or 1.0)
        x = self.X[lo] + t * (self.X[hi] - self.X[lo])
        y = self.Y[lo] + t * (self.Y[hi] - self.Y[lo])
        dx, dy = self.X[hi] - self.X[lo], self.Y[hi] - self.Y[lo]
        L = math.hypot(dx, dy) or 1.0
        return x, y, dx / L, dy / L


def _nearest_on(pts, x, y):
    """nearest point on a polyline [(x, y)] -> (dist, qx, qy)."""
    best = (1e30, x, y)
    for i in range(len(pts) - 1):
        ax, ay = pts[i]
        bx, by = pts[i + 1]
        dx, dy = bx - ax, by - ay
        L2 = dx * dx + dy * dy
        t = 0.0 if L2 <= 0 else max(0.0, min(1.0, ((x - ax) * dx + (y - ay) * dy) / L2))
        qx, qy = ax + t * dx, ay + t * dy
        d = math.hypot(x - qx, y - qy)
        if d < best[0]:
            best = (d, qx, qy)
    return best


def _smoothstep(u):
    if u <= 0.0:
        return 0.0
    if u >= 1.0:
        return 1.0
    return u * u * (3.0 - 2.0 * u)


# ---- builder ---------------------------------------------------------------------------------------------------
class VisTracks(object):
    def __init__(self, sb, log):
        self.sb = sb
        self.bk = sb.bk
        self.inf = sb.inf
        self.g = sb.g
        self.log = log
        self.pp = PathProj(sb.geo_s, sb.geo_x, sb.geo_y)
        self.path_edges = set(p.edge.idx for p in sb.pieces)
        self.path_nodes = set()
        for p in sb.pieces:
            for nk in (p.edge.node0, p.edge.node1):
                if nk is not None:
                    self.path_nodes.add(nk)
        self.edge_chain = {}           # edge idx -> chain index
        self.chains = []

    # ---- candidates and chains --------------------------------------------------------------------------
    def candidates(self):
        out = set()
        for e in self.g.edges:
            if e.idx in self.path_edges:
                continue
            t = self.inf.tracks[e.track]
            n = max(1, int(math.ceil(e.length / 10.0)))
            for i in range(n + 1):
                x, y = t.poly.point(e.d0 + e.length * i / n)
                if self.pp.project(x, y, CAND) is not None:
                    out.add(e.idx)
                    break
        self.cand = out
        return out

    def _next(self, ei, dr, free_only=True):
        """straight continuation from traversing edge ei in direction dr: (e2, d2, info) or None."""
        lst = self.g.trans.get((ei, dr), [])
        straight = [c for c in lst if not c[2].get("diverging")]
        if not straight:
            return None
        e = self.g.edges[ei]
        straight.sort(key=lambda c: (self.g.edges[c[0]].track != e.track, c[0]))
        for c in straight:
            if not free_only:
                return c
            if c[0] in self.cand and c[0] not in self.edge_chain and c[0] not in self.path_edges:
                return c
            return None                # the straight way is taken (path / another chain / outside): stop
        return None

    def _pad_next(self, ei, dr):
        lst = self.g.trans.get((ei, dr), [])
        if not lst:
            return None
        e = self.g.edges[ei]
        lst = sorted(lst, key=lambda c: (bool(c[2].get("diverging")), self.g.edges[c[0]].track != e.track, c[0]))
        return lst[0]

    def build_chains(self):
        g = self.g
        order = sorted(self.cand, key=lambda i: (not self.inf.tracks[g.edges[i].track].main, -g.edges[i].length, i))
        for seed in order:
            if seed in self.edge_chain:
                continue
            ci = len(self.chains)
            seq = [(seed, 1)]
            self.edge_chain[seed] = ci
            # forwards
            while True:
                ei, dr = seq[-1]
                c = self._next(ei, dr)
                if c is None:
                    break
                seq.append((c[0], c[1]))
                self.edge_chain[c[0]] = ci
            # backwards (travel the first edge reversed)
            while True:
                ei, dr = seq[0]
                c = self._next(ei, -dr)
                if c is None:
                    break
                seq.insert(0, (c[0], -c[1]))
                self.edge_chain[c[0]] = ci
            self.chains.append(dict(seq=seq))
        self.log("  vtrk: %d candidate edges -> %d chains" % (len(self.cand), len(self.chains)))

    # ---- geometry per chain -----------------------------------------------------------------------------
    def _end_node(self, ei, dr):
        e = self.g.edges[ei]
        return e.node1 if dr > 0 else e.node0

    def _poly(self, states):
        """[(edge, dir)] -> points [(cs, x, y)], spans [(cs0, cs1, edge, dir)]."""
        pts = []
        spans = []
        cs = 0.0
        for ei, dr in states:
            e = self.g.edges[ei]
            t = self.inf.tracks[e.track]
            d_from, d_to = (e.d0, e.d1) if dr > 0 else (e.d1, e.d0)
            spans.append((cs, cs + e.length, ei, dr))
            for d, xy in t.poly.sub(d_from, d_to):
                c = cs + (d - d_from) * dr
                if pts and math.hypot(xy[0] - pts[-1][1], xy[1] - pts[-1][2]) < 0.05:
                    continue
                if pts and c <= pts[-1][0]:
                    c = pts[-1][0] + 0.05
                pts.append((c, xy[0], xy[1]))
            cs += e.length
        return pts, spans

    def _pad(self, ei, dr):
        """states of the straight continuation (any track) after traversing (ei, dr), up to PAD m."""
        out = []
        tot = 0.0
        seen = set([ei])
        while tot < PAD:
            c = self._pad_next(ei, dr)
            if c is None or c[0] in seen:
                break
            seen.add(c[0])
            ei, dr = c[0], c[1]
            out.append((ei, dr))
            tot += self.g.edges[ei].length
        return out, tot

    def smooth_chain(self, ch):
        seq = ch["seq"]
        pa, la = self._pad(seq[0][0], -seq[0][1])            # behind the start, travelled away from it
        pb, lb = self._pad(seq[-1][0], seq[-1][1])
        pre = [(e, -d) for e, d in reversed(pa)]
        la = min(la, PAD)
        lb = min(lb, PAD)
        pts_all, spans_all = self._poly(pre + seq + pb)
        # the chain's own span on the padded polyline
        a_len = sum(self.g.edges[e].length for e, d in pre)
        L = sum(self.g.edges[e].length for e, d in seq)
        a0 = a_len - la                                      # use only the last la m of the pre-padding
        pts = [(c - a0, x, y) for c, x, y in pts_all if a0 - 1.0 <= c <= a_len + L + lb + 1.0]
        # make the polyline start/end exactly at the trim points
        src_full = rb_geom.Src([(c, x, y) for c, x, y in pts_all])
        x0, y0 = src_full.point(a0)
        x1, y1 = src_full.point(a_len + L + lb)
        pts = [(0.0, x0, y0)] + [p for p in pts if 0.0 < p[0] < la + L + lb] + [(la + L + lb, x1, y1)]
        src = rb_geom.Src(pts)
        ss = []
        for s0, s1 in ((0.0, la), (la, la + L), (la + L, la + L + lb)):
            if s1 - s0 < 0.01:
                continue
            n = max(1, int(round((s1 - s0) / H)))
            for k in range(n + (0 if s1 < la + L + lb else 1)):
                ss.append(s0 + (s1 - s0) * k / n)
        if not ss or ss[-1] < la + L + lb - 1e-6:
            ss.append(la + L + lb)
        ss2 = []
        for s in ss:
            if not ss2 or s - ss2[-1] > 0.2:
                ss2.append(s)
        ss = ss2
        if len(ss) < 3:
            X = [src.point(s)[0] for s in ss]
            Y = [src.point(s)[1] for s in ss]
        else:
            main = all(self.inf.tracks[self.g.edges[e].track].main for e, d in seq)
            _, X, Y = rb_geom.smooth_xy_at(src, ss, (ss[-1] - ss[0]) / (len(ss) - 1), LC_MAIN if main else LC_SIDE)
        # trim to the chain: samples with la <= s <= la + L
        keep = [k for k in range(len(ss)) if la - 0.01 <= ss[k] <= la + L + 0.01]
        ch["cs"] = [ss[k] - la for k in keep]
        ch["x"] = [X[k] for k in keep]
        ch["y"] = [Y[k] for k in keep]
        ch["L"] = L
        ch["spans"] = [(c0 - a_len, c1 - a_len, e, d) for c0, c1, e, d in spans_all if c1 > a_len + 1e-6 and c0 < a_len + L - 1e-6]
        ch["src_off"] = max(src.dist(ch["x"][k], ch["y"][k], ch["cs"][k] + la) for k in range(len(keep)))

    def attr_at(self, ch, c):
        for c0, c1, ei, dr in ch["spans"]:
            if c <= c1 + 1e-6:
                return ei, dr
        return ch["spans"][-1][2], ch["spans"][-1][3]

    # ---- ends: classify, snap ---------------------------------------------------------------------------
    def classify_end(self, ci, which):
        """which 0 = start, 1 = end -> dict(link, path, switch, dead, buffer, node)."""
        ch = self.chains[ci]
        seq = ch["seq"]
        if which == 0:
            ei, dr = seq[0][0], -seq[0][1]
        else:
            ei, dr = seq[-1]
        nk = self._end_node(ei, dr)
        r = dict(node=nk, link=False, path=False, switch=False, dead=False, buffer=False, other=None)
        if nk is None:
            r["dead"] = True
        else:
            node = self.g.nodes[nk]
            r["switch"] = node.switch is not None
            others = [e for e, end in node.ends if e != ei]
            if not others:
                r["dead"] = True
            if any(e in self.path_edges for e in others):
                r["link"] = r["path"] = True
            else:
                # the reference line at this node: a chain passing through it (two of its edges meet here), else
                # the lowest-numbered chain ending here; every other chain ending here snaps onto it and takes its
                # level (no mutual snapping)
                cnt = {}
                for e in others:
                    c = self.edge_chain.get(e)
                    if c is not None:
                        cnt[c] = cnt.get(c, 0) + 1
                cnt[ci] = cnt.get(ci, 0) + 1
                if len(cnt) > 1 or cnt[ci] > 1:
                    r["link"] = True
                    through = sorted(c for c, k in cnt.items() if k >= 2 and c != ci)
                    if through:
                        r["other"] = through[0]
                    else:
                        ref = min(cnt)
                        r["other"] = ref if ref != ci else None
        if r["dead"]:
            e = self.g.edges[ei]
            t = self.inf.tracks[e.track]
            p = t.poly.point(e.d1 if dr > 0 else e.d0)
            for eid in self.bk.track_elems.get(e.track, []):
                el = self.inf.elements[eid]
                if el.get("tyyppi") == "puskin":
                    gg = el.get("geometria")
                    if gg and math.hypot(gg[0] - p[0], gg[1] - p[1]) < 30.0:
                        r["buffer"] = True
        return r

    def snap_ends(self, ci, late=False):
        """move linked ends onto the joined line. Pass 1 (late=False): ends on our path or on an earlier chain;
        pass 2 (late=True, after every chain had pass 1): ends on a later chain (e.g. one passing through)."""
        ch = self.chains[ci]
        n = len(ch["cs"])
        L = ch["L"]
        if not late:
            ch["ends"] = [self.classify_end(ci, 0), self.classify_end(ci, 1)]
            ch["snap"] = [0.0, 0.0]
        for which in (0, 1):
            r = ch["ends"][which]
            if not r["link"]:
                continue
            is_late = not r["path"] and r["other"] is not None and r["other"] > ci
            if late == "touch":
                if r["path"] or r["other"] is None:
                    continue                  # pass 3: re-snap ends on chains that moved in pass 2
            elif is_late != late:
                continue
            k = 0 if which == 0 else n - 1
            x, y = ch["x"][k], ch["y"][k]
            if r["path"]:
                pr = self.pp.project(x, y, 50.0)
                if pr is None:
                    continue
                qx, qy = pr[3], pr[4]
            elif r["other"] is not None:
                o = self.chains[r["other"]]
                d, qx, qy = _nearest_on(list(zip(o["x"], o["y"])), x, y)
            else:
                continue
            dx, dy = qx - x, qy - y
            ch["snap"][which] = max(ch["snap"][which], math.hypot(dx, dy))
            # blend length: >= SNAP and long enough that the added curvature 6 D / blen^2 stays < 1/2000 m
            blen = max(SNAP, math.sqrt(12000.0 * ch["snap"][which]))
            blen = min(blen, 0.7 * L) if L > 0 else blen
            for j in range(n):
                u = ch["cs"][j] if which == 0 else L - ch["cs"][j]
                w = 1.0 - _smoothstep(u / blen) if blen > 0 else 1.0
                if w > 0.0:
                    ch["x"][j] += w * dx
                    ch["y"][j] += w * dy

    # ---- heights -----------------------------------------------------------------------------------------
    def own_heights(self, t):
        """Infra korkeuspisteet of track t as sorted [(d, z N2000)] (empty if fewer than 2)."""
        c = getattr(t, "_vt_h", None)
        if c is not None:
            return c
        zz = []
        for kp in t.raw.get("korkeuspisteet") or []:
            loc = kp["sijainti"]
            dd = t.d_of(loc["ratanumero"], rb_infra.km_m(loc))
            if dd is not None and kp.get("korkeusN2000") is not None and -5.0 <= dd <= t.L + 5.0:
                zz.append((dd, kp["korkeusN2000"]))
        zz.sort()
        if len(zz) < 2:
            zz = []
        t._vt_h = zz
        return zz

    @staticmethod
    def _interp(zz, d):
        if not zz or d < zz[0][0] - 1.0 or d > zz[-1][0] + 1.0:
            return None
        if d <= zz[0][0]:
            return zz[0][1]
        for i in range(len(zz) - 1):
            if zz[i][0] <= d <= zz[i + 1][0]:
                sp = zz[i + 1][0] - zz[i][0]
                return zz[i][1] + (zz[i + 1][1] - zz[i][1]) * ((d - zz[i][0]) / sp if sp > 0 else 0.0)
        return zz[-1][1]

    def chain_heights(self, ci):
        """z per chain sample: path height at the nearest path point + dz, where dz = (Infra height of the
        sample's own track - path height) where the track has height points, interpolated along the chain in
        between, 0 at ends that join our path and equal to the joined chain's dz at ends that join an earlier
        chain. Keeps flyovers/underpasses at their real level and everything else at our level."""
        ch = self.chains[ci]
        n = len(ch["cs"])
        if "prj" not in ch:
            ch["prj"] = [self.pp.project(ch["x"][k], ch["y"][k], CAND) for k in range(n)]
        prj = ch["prj"]
        zp = [None if pr is None else rb_geom.grade_height(self.sb.grade, int(round(pr[0] * 1000.0))) / 1000.0
              for pr in prj]
        anchors = []
        h0, h1 = self.sb.hpts[0][0], self.sb.hpts[-1][0]
        for k in range(n):
            if zp[k] is None or not (h0 <= prj[k][0] <= h1):
                continue                       # outside our height data the path is flat-extrapolated: no compare
            ei, dr = self.attr_at(ch, ch["cs"][k])
            e = self.g.edges[ei]
            t = self.inf.tracks[e.track]
            zz = self.own_heights(t)
            if not zz:
                continue
            c0 = [sp[0] for sp in ch["spans"] if sp[2] == ei][0]
            d = (e.d0 if dr > 0 else e.d1) + (ch["cs"][k] - c0) * dr
            zo = self._interp(zz, d)
            if zo is not None:
                anchors.append((ch["cs"][k], max(-12.0, min(12.0, zo - zp[k]))))
        ends = []                              # fixed end anchors (never dropped by the other end's ramp)
        for which in (0, 1):
            r = ch["ends"][which]
            c = 0.0 if which == 0 else ch["L"]
            v = None
            if r["path"]:
                v = 0.0                            # level with our path at the join
            elif r["link"] and r["other"] is not None and "dz" in self.chains[r["other"]] and r["other"] != ci:
                o = self.chains[r["other"]]
                key = "hbest%d" % which
                if key not in ch:
                    k = 0 if which == 0 else n - 1
                    ch[key] = min(range(len(o["cs"])), key=lambda j: (o["x"][j] - ch["x"][k]) ** 2 + (o["y"][j] - ch["y"][k]) ** 2)
                v = o["dz"][ch[key]]
            if v is None:
                continue
            # ramp from the joined level to the track's own heights at <= RAMP_G (>= SNAP m, <= RAMP_MAX m)
            far = sorted((abs(x[0] - c), x[1]) for x in anchors if abs(x[0] - c) > SNAP)
            ramp = SNAP if not far else max(SNAP, min(RAMP_MAX, abs(far[0][1] - v) / RAMP_G))
            anchors = [x for x in anchors if abs(x[0] - c) > ramp]
            ends.append((c, v))
        anchors = anchors + ends
        anchors.sort()
        dz = []
        j = 0
        for k in range(n):
            c = ch["cs"][k]
            if not anchors:
                v = 0.0
            elif c <= anchors[0][0]:
                v = anchors[0][1]
            elif c >= anchors[-1][0]:
                v = anchors[-1][1]
            else:
                while j + 1 < len(anchors) and anchors[j + 1][0] < c:
                    j += 1
                a, b = anchors[j], anchors[j + 1]
                v = a[1] + (b[1] - a[1]) * ((c - a[0]) / ((b[0] - a[0]) or 1.0))
            dz.append(v)
        ch["dz"] = dz
        ch["prj"] = prj
        ch["z"] = [None if zp[k] is None else zp[k] + dz[k] for k in range(n)]
        ch["n_own"] = len(anchors)

    # ---- output ------------------------------------------------------------------------------------------
    def emit(self, oe, on):
        """clip, split by attributes, heights, thin -> (tracks [(first, n, kind, el, flags)], points [(x, y, z)])."""
        self.oe, self.on = oe, on
        tracks = []
        points = []
        self.track_src = []            # T15: per emitted track dict(chain, k0, k1, tids) (bake-side only)
        stats = dict(km=[0.0, 0.0, 0.0], frag_dropped=0, zdiff=[])
        plat_tracks = set()
        for pl in self.inf.platforms.values():
            for tid in pl.get("raiteet", []):
                plat_tracks.add(tid)
        for ci, ch in enumerate(self.chains):
            n = len(ch["cs"])
            prj = ch["prj"]
            inside = [pr is not None and pr[1] <= CORRIDOR for pr in prj]
            # runs inside the corridor
            runs = []
            k = 0
            while k < n:
                if not inside[k]:
                    k += 1
                    continue
                j = k
                while j + 1 < n and inside[j + 1]:
                    j += 1
                runs.append((k, j))
                k = j + 1
            for k0, k1 in runs:
                if ch["cs"][k1] - ch["cs"][k0] < MIN_LEN:
                    stats["frag_dropped"] += 1
                    continue
                # split by (kind, electrified)
                def attr(k):
                    c = ch["cs"][k] if k < n - 1 else ch["cs"][k] - 1e-3
                    ei, dr = self.attr_at(ch, c + (0.01 if k < n - 1 else 0.0))
                    t = self.inf.tracks[self.g.edges[ei].track]
                    return (track_kind(t), 1 if t.electrified else 0), t.id
                pieces = []
                a = k0
                cur, tid0 = attr(k0)
                tids = set([tid0])
                for k in range(k0 + 1, k1 + 1):
                    at, tid = attr(k - 1 if k == k1 else k)
                    tids.add(tid)
                    if at != cur and k < k1:
                        pieces.append((a, k, cur, tids))
                        a = k
                        cur = at
                        tids = set([tid])
                pieces.append((a, k1, cur, tids))
                for pi, (a, b, at, tids) in enumerate(pieces):
                    flags = 0
                    # start end
                    if pi > 0:
                        flags |= F_START_LINK
                    elif a == 0:
                        r = ch["ends"][0]
                        flags |= (F_START_LINK if r["link"] else 0) | (F_START_PATH if r["path"] else 0) | \
                                 (F_START_SWITCH if r["switch"] and r["link"] else 0) | \
                                 (F_START_DEAD if r["dead"] else 0) | (F_START_BUFFER if r["buffer"] else 0)
                    if pi < len(pieces) - 1:
                        flags |= F_END_LINK
                    elif b == n - 1:
                        r = ch["ends"][1]
                        flags |= (F_END_LINK if r["link"] else 0) | (F_END_PATH if r["path"] else 0) | \
                                 (F_END_SWITCH if r["switch"] and r["link"] else 0) | \
                                 (F_END_DEAD if r["dead"] else 0) | (F_END_BUFFER if r["buffer"] else 0)
                    if tids & plat_tracks:
                        flags |= F_PLATFORM
                    seg = []
                    for k in range(a, b + 1):
                        seg.append((ch["cs"][k], ch["x"][k], ch["y"][k], ch["z"][k]))
                    kept = thin(seg)
                    first = len(points)
                    for c, x, y, z in kept:
                        points.append((x - oe, y - on, z))
                    tracks.append((first, len(kept), at[0], at[1], flags))
                    self.track_src.append(dict(chain=ci, k0=a, k1=b, tids=set(tids), kind=at[0], flags=flags))
                    stats["km"][at[0]] += (seg[-1][0] - seg[0][0]) / 1000.0
        self.tracks = tracks
        self.points = points
        self.stats = stats
        return tracks, points

    def height_check(self):
        """[(|dz|, dz, track name, path s)] for corridor samples (dz = drawn height - path height at the nearest
        path point; log only)."""
        out = []
        for ch in self.chains:
            for k in range(0, len(ch["cs"]), 2):
                pr = ch["prj"][k]
                if pr is None or pr[1] > CORRIDOR:
                    continue
                ei, dr = self.attr_at(ch, ch["cs"][k])
                out.append((abs(ch["dz"][k]), ch["dz"][k], self.inf.tracks[self.g.edges[ei].track].name, pr[0]))
        return out

    def s_of_point(self, q):
        pr = self.pp.project(q[0] + self.oe, q[1] + self.on, CAND)
        return pr[0] if pr else -1.0

    def metrics(self):
        return _metrics(self)

    # ---- other-track signals: lateral offsets on the drawn tracks -------------------------------------------
    def chain_point(self, ch, c):
        """smoothed chain point and unit direction at chain arc length c."""
        cs = ch["cs"]
        if c <= cs[0]:
            i = 0
        elif c >= cs[-1]:
            i = len(cs) - 2
        else:
            lo, hi = 0, len(cs) - 1
            while hi - lo > 1:
                m = (lo + hi) // 2
                if cs[m] <= c:
                    lo = m
                else:
                    hi = m
            i = lo
        t = (c - cs[i]) / ((cs[i + 1] - cs[i]) or 1.0)
        x = ch["x"][i] + t * (ch["x"][i + 1] - ch["x"][i])
        y = ch["y"][i] + t * (ch["y"][i + 1] - ch["y"][i])
        dx, dy = ch["x"][i + 1] - ch["x"][i], ch["y"][i + 1] - ch["y"][i]
        L = math.hypot(dx, dy) or 1.0
        return x, y, dx / L, dy / L

    def align_signals(self, objs):
        """OTHER_TRACK signals: put them beside the drawn (smoothed) track at their real offset from it.
        Changes only o['lat'] (s stays). Returns report rows."""
        import rrp
        rows = []
        for o in objs:
            if not o["flags"] & rrp.F_OTHER_TRACK:
                continue
            eid = o["key"]
            el = self.inf.elements[eid]
            g = el["geometria"]
            best = None
            for tid in el.get("raiteet", []):
                if tid not in self.inf.tracks:
                    continue
                t = self.inf.tracks[tid]
                d, dist, _ = self.inf.element_d(eid, tid)
                for ei in self.g.edges_of_track(tid):
                    e = self.g.edges[ei]
                    if e.d0 - 0.5 <= d <= e.d1 + 0.5 and ei in self.edge_chain:
                        if best is None or dist < best[0]:
                            best = (dist, t, d, ei)
            row = dict(name=o["name"], s=o["s"], lat_old=o["lat"], track=None)
            if best is None:
                row["status"] = "no VTRK track"
                rows.append(row)
                continue
            dist, t, d, ei = best
            ch = self.chains[self.edge_chain[ei]]
            c = None
            for c0, c1, e2, dr in ch["spans"]:
                if e2 == ei:
                    e = self.g.edges[ei]
                    c = c0 + ((d - e.d0) if dr > 0 else (e.d1 - d))
                    break
            x, y, ux, uy = self.chain_point(ch, c)
            px, py, phx, phy = self.pp.frame(o["s"])
            track_lat = phx * (y - py) - phy * (x - px)        # drawn track's offset from the path at s
            along = phx * (x - px) + phy * (y - py)
            # Infra signal points lie on their track's centreline; the mast stands SIDE_OFFSET to the side given by
            # 'puoli' (seen in the signal's direction = ours). Between their track and ours: at most mid-gap.
            side = 1.0 if (el.get("opastin") or {}).get("puoli") == "vasen" else -1.0
            off = SIG_SIDE
            between = side * track_lat < 0
            if between:
                off = min(SIG_SIDE, 0.5 * abs(track_lat))
            lat_new = track_lat + side * off
            row.update(track=t.name, track_lat=track_lat, lat_new=lat_new, along=along, between=between,
                       gap=abs(track_lat), raw_on_centre=dist < 0.05, status="ok")
            pr = self.pp.project(x, y, CAND)
            if pr is None or pr[1] > CORRIDOR:
                row["status"] = "track clipped"
            rows.append(row)
            o["lat"] = lat_new
            if lat_new > 0:
                o["flags"] |= rrp.F_LEFT
            else:
                o["flags"] &= ~rrp.F_LEFT
        return rows


def _metrics(vt):
    """max heading change per stored point (deg, with the chord length and the radius it implies) and the max
    gradient (permille) over all emitted tracks; locations as (VTRK track kind/name-less id, path s)."""
    pts = vt.points
    kink = (0.0, "-", 0.0, 0.0, 0.0)
    grade = (0.0, "-", 0.0)
    dmin, dmax = 1e9, 0.0
    for ti, (first, n, kind, el, flags) in enumerate(vt.tracks):
        q = pts[first:first + n]
        for i in range(1, n):
            d = math.hypot(q[i][0] - q[i - 1][0], q[i][1] - q[i - 1][1])
            dmin = min(dmin, d)
            dmax = max(dmax, d)
            g = abs(q[i][2] - q[i - 1][2]) / max(d, 0.1) * 1000.0
            if g > grade[0]:
                grade = (g, "track %d" % ti, vt.s_of_point(q[i]))
            if i < n - 1:
                a = math.atan2(q[i][1] - q[i - 1][1], q[i][0] - q[i - 1][0])
                b = math.atan2(q[i + 1][1] - q[i][1], q[i + 1][0] - q[i][0])
                dd = abs((b - a + math.pi) % (2 * math.pi) - math.pi)
                seg = 0.5 * (d + math.hypot(q[i + 1][0] - q[i][0], q[i + 1][1] - q[i][1]))
                if math.degrees(dd) > kink[0]:
                    kink = (math.degrees(dd), "track %d %s" % (ti, KIND_NAMES[kind]), vt.s_of_point(q[i]), seg,
                            seg / dd if dd > 0 else 0.0)
    return dict(kink=kink, grade=grade, dmin=dmin, dmax=dmax)


def thin(seg):
    """seg [(c, x, y, z)] -> kept subset: first, last and every point needed so that every chord stays within
    TOL_XY / TOL_Z of the samples it skips and is at most MAX_STEP long."""
    n = len(seg)
    if n <= 2:
        return list(seg)
    out = [seg[0]]
    i = 0
    while i < n - 1:
        j = i + 1
        while j + 1 < n and seg[j + 1][0] - seg[i][0] <= MAX_STEP + 1e-6 and _chord_ok(seg, i, j + 1):
            j += 1
        out.append(seg[j])
        i = j
    return out


def _chord_ok(seg, i, j):
    c0, x0, y0, z0 = seg[i]
    c1, x1, y1, z1 = seg[j]
    dx, dy = x1 - x0, y1 - y0
    L = math.hypot(dx, dy) or 1.0
    for k in range(i + 1, j):
        c, x, y, z = seg[k]
        if abs(dx * (y - y0) - dy * (x - x0)) / L > TOL_XY:
            return False
        t = (c - c0) / ((c1 - c0) or 1.0)
        if abs(z0 + t * (z1 - z0) - z) > TOL_Z:
            return False
    return True


def build(sb, log, oe, on):
    """bake step: -> VisTracks (tracks, points, stats); also aligns the other-track signals of sb.ob."""
    vt = VisTracks(sb, log)
    vt.candidates()
    vt.build_chains()
    for ch in vt.chains:
        vt.smooth_chain(ch)
    for ci in range(len(vt.chains)):
        vt.snap_ends(ci)
    for ci in range(len(vt.chains)):
        vt.snap_ends(ci, late=True)
    for ci in range(len(vt.chains)):
        vt.snap_ends(ci, late="touch")
    for it in range(HEIGHT_PASSES):        # heights; ends take the level of the line they join: repeat until
        worst = 0.0                        # the joined levels settle (chains joined in both directions)
        for ci in range(len(vt.chains)):
            old = vt.chains[ci].get("dz")
            vt.chain_heights(ci)
            if old is not None:
                worst = max([worst] + [abs(a - b) for a, b in zip(old, vt.chains[ci]["dz"])])
        if it > 0 and worst < 0.005:
            break
    vt.emit(oe, on)
    st = vt.stats
    snaps = [s for ch in vt.chains for s in ch["snap"] if s > 0]
    offs = [ch["src_off"] for ch in vt.chains]
    log("  vtrk: %d tracks, %d points (%.1f km main, %.1f km side, %.1f km yard; %d fragments < %.0f m dropped); "
        "max smoothed offset from the source %.2f m; end snaps %d, max %.2f m"
        % (len(vt.tracks), len(vt.points), st["km"][0], st["km"][1], st["km"][2], st["frag_dropped"], MIN_LEN,
           max(offs) if offs else 0.0, len(snaps), max(snaps) if snaps else 0.0))
    m = vt.metrics()
    log("  vtrk geometry: max heading change between stored points %.2f deg per %.1f m (%s, s=%.0f; R ~%.0f m); "
        "max gradient %.1f permille (%s, s=%.0f); point spacing %.1f..%.1f m"
        % (m["kink"][0], m["kink"][3], m["kink"][1], m["kink"][2], m["kink"][4], m["grade"][0], m["grade"][1],
           m["grade"][2], m["dmin"], m["dmax"]))
    return vt
