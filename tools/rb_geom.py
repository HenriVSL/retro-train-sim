"""rb_geom.py - smooth drawing geometry (GEOP), vertical curves (GRAD) and curvature (CURV) for routebake.py (T9).

The Infra track polylines have vertices ~30 m apart with small joggles at track joints and switch points (a 0.5 m
segment at 24 deg is a 0.2 m sideways step) and heading noise of ~0.4 deg per vertex. Drawn by linear
interpolation, every vertex is a visible kink. Method (docs/BAKE_NOTES.md "Geometry smoothing"):

  1. Sample the source polyline every ~5 m of s (s is unchanged: it stays the source polyline length).
  2. Fit a discrete smoothing spline X_k (x and y separately): minimise
         sum w_k |X_k - Q_k|^2  +  mu * sum |X_{k-1} - 2 X_k + X_{k+1}|^2,   mu = lambda / h^4,
     lambda = (L_c / 2 pi)^4. This is a low-pass filter in s with cut-off wavelength L_c (default 160 m): joggles
     and vertex noise (wavelengths < 100 m) are removed, while real curves (an R = 300 m arc is a sinusoid of
     wavelength 1885 m in x(s), y(s)) pass through almost unchanged (radius error < 0.01 %). No heading drift:
     it is a positional fit, so stations and signals stay on the source line.
  3. Robust + tolerance passes: Huber weights against single bad vertices (c = 0.5 m), then where the fit is
     still more than 0.9 x TOL (TOL = 1.5 m) from the source (crossovers, short S-bends) the local weights are raised and the
     fit repeated, so the line stays within ~1.5 m of the source everywhere.
  4. Solved with a banded (pentadiagonal) LDL^T in pure Python: O(n), ~0.2 s for 14 000 samples.

Heights: the piecewise-linear profile (merged Infra height points) gets a parabolic vertical curve at every
gradient change (radius RV, tangent length capped at 45 % of the shorter neighbour segment). GRAD is written
with chord segments of <= 20 m inside the vertical curves, and GEOP z is evaluated from GRAD exactly like
rt_path_height() does, so the drawn line and the physics agree at the points (< 1.5 cm between them).
Curvature (CURV) comes from the smoothed line (heading change over two 10 m chords per 5 m point, 35 m moving
average, sampled every 10 m).
Stdlib only.
"""
import math

H = 5.0              # target sample spacing (m)
LC = 160.0           # cut-off wavelength of the smoothing (m)
HUBER = 0.5          # robust weight threshold (m)
TOL = 1.5            # max wanted distance from the source (m)
RV = 15000.0         # vertical curve radius (m)
VC_STEP = 20.0       # GRAD chord length inside vertical curves (m)


# ---- banded solver --------------------------------------------------------------------------------------------
def _solve_penta(d0, d1, d2, rhs_list):
    """Symmetric positive definite pentadiagonal A (diag d0, first/second super-diagonals d1, d2) -> solve A x = b
    for each b in rhs_list via LDL^T."""
    n = len(d0)
    D = [0.0] * n
    L1 = [0.0] * n        # L[k][k-1]
    L2 = [0.0] * n        # L[k][k-2]
    for k in range(n):
        # L[k][k-2] = A[k][k-2] / D[k-2]
        if k >= 2:
            L2[k] = d2[k - 2] / D[k - 2]
        if k >= 1:
            a = d1[k - 1]
            if k >= 2:
                a -= L2[k] * L1[k - 1] * D[k - 2]
            L1[k] = a / D[k - 1]
        dk = d0[k]
        if k >= 1:
            dk -= L1[k] * L1[k] * D[k - 1]
        if k >= 2:
            dk -= L2[k] * L2[k] * D[k - 2]
        D[k] = dk
    out = []
    for b in rhs_list:
        y = list(b)
        for k in range(n):
            if k >= 1:
                y[k] -= L1[k] * y[k - 1]
            if k >= 2:
                y[k] -= L2[k] * y[k - 2]
        for k in range(n):
            y[k] /= D[k]
        for k in range(n - 1, -1, -1):
            if k + 1 < n:
                y[k] -= L1[k + 1] * y[k + 1]
            if k + 2 < n:
                y[k] -= L2[k + 2] * y[k + 2]
        out.append(y)
    return out


def _fit(qx, qy, w, mu):
    n = len(qx)
    d0 = list(w)
    d1 = [0.0] * n
    d2 = [0.0] * n
    c = (1.0, -2.0, 1.0)
    for i in range(1, n - 1):
        idx = (i - 1, i, i + 1)
        for a in range(3):
            ka = idx[a]
            d0[ka] += mu * c[a] * c[a]
            for b in range(a + 1, 3):
                kb = idx[b]
                if kb - ka == 1:
                    d1[ka] += mu * c[a] * c[b]
                else:
                    d2[ka] += mu * c[a] * c[b]
    bx = [w[k] * qx[k] for k in range(n)]
    by = [w[k] * qy[k] for k in range(n)]
    return _solve_penta(d0, d1, d2, [bx, by])


# ---- source polyline helpers ----------------------------------------------------------------------------------
class Src(object):
    """the source path polyline [(s, x, y)] with point-at-s and nearest-distance queries."""

    def __init__(self, pts):
        self.pts = pts
        self.grid = {}
        for i in range(len(pts) - 1):
            x0, y0 = pts[i][1], pts[i][2]
            x1, y1 = pts[i + 1][1], pts[i + 1][2]
            for gx in range(int(min(x0, x1) // 25) - 1, int(max(x0, x1) // 25) + 2):
                for gy in range(int(min(y0, y1) // 25) - 1, int(max(y0, y1) // 25) + 2):
                    self.grid.setdefault((gx, gy), []).append(i)
        self._lo = 0

    def point(self, s):
        pts = self.pts
        if s <= pts[0][0]:
            return pts[0][1], pts[0][2]
        if s >= pts[-1][0]:
            return pts[-1][1], pts[-1][2]
        lo, hi = 0, len(pts) - 1
        while hi - lo > 1:
            m = (lo + hi) // 2
            if pts[m][0] <= s:
                lo = m
            else:
                hi = m
        t = (s - pts[lo][0]) / ((pts[hi][0] - pts[lo][0]) or 1.0)
        return pts[lo][1] + t * (pts[hi][1] - pts[lo][1]), pts[lo][2] + t * (pts[hi][2] - pts[lo][2])

    def dist(self, x, y, s_hint=None, s_win=200.0):
        """distance from (x, y) to the source polyline (segments near s_hint only, if given)."""
        best = 1e30
        for i in self.grid.get((int(x // 25), int(y // 25)), []):
            s0, ax, ay = self.pts[i]
            s1, bx, by = self.pts[i + 1]
            if s_hint is not None and (s1 < s_hint - s_win or s0 > s_hint + s_win):
                continue
            dx, dy = bx - ax, by - ay
            L2 = dx * dx + dy * dy
            t = 0.0 if L2 <= 0 else max(0.0, min(1.0, ((x - ax) * dx + (y - ay) * dy) / L2))
            d = math.hypot(x - ax - t * dx, y - ay - t * dy)
            if d < best:
                best = d
        return best


def sample_s(length, h=H):
    """near-uniform s grid 0..length (metres), spacing ~h; values on whole mm."""
    n = max(1, int(round(length / h)))
    return [round(k * length / n * 1000.0) / 1000.0 for k in range(n)] + [round(length * 1000.0) / 1000.0]


def smooth_xy(src, length, lc=LC, log=None):
    """-> (s list, x list, y list) of the smoothed centreline."""
    ss = sample_s(length)
    return smooth_xy_at(src, ss, length / (len(ss) - 1), lc, log)


def smooth_xy_at(src, ss, h, lc=LC, log=None):
    """smooth_xy on a given sample grid ss (ascending s, spacing ~h; both ends pinned). Also used for the
    neighbouring tracks (T12, rb_vtrk) with padded, non-uniform grids."""
    n = len(ss)
    q = [src.point(s) for s in ss]
    qx = [p[0] for p in q]
    qy = [p[1] for p in q]
    ox, oy = qx[0], qy[0]
    qx = [v - ox for v in qx]              # local coordinates (better conditioned)
    qy = [v - oy for v in qy]
    lam = (lc / (2.0 * math.pi)) ** 4
    mu = lam / h ** 4
    base = [1.0] * n
    base[0] = base[-1] = 1e6               # pin the path ends
    w = list(base)
    X = Y = None
    boost = [1.0] * n
    for it in range(12):
        X, Y = _fit(qx, qy, w, mu)
        res = [math.hypot(X[k] - qx[k], Y[k] - qy[k]) for k in range(n)]
        worst = max(res)
        if it < 2:
            # Huber pass: down-weight samples far off the fit (bad vertices)
            w = [base[k] * (1.0 if res[k] <= HUBER else HUBER / res[k]) for k in range(n)]
            continue
        # tolerance passes: distance to the source line (not to the sample) decides
        bad = []
        for k in range(n):
            if res[k] > TOL * 0.9:
                d = src.dist(X[k] + ox, Y[k] + oy, ss[k])
                if d > TOL * 0.9:
                    bad.append(k)
        if not bad:
            break
        r = int(math.ceil(40.0 / h))
        hit = set()
        for k in bad:
            hit.update(range(max(0, k - r), min(n, k + r + 1)))
        for j in hit:
            boost[j] = min(boost[j] * 2.0, 100.0)
        w = [base[k] * boost[k] for k in range(n)]
        if log:
            log("    geometry fit pass %d: %d samples > %.1f m off the source, raising weights" % (it, len(bad), TOL * 0.9))
    X = [v + ox for v in X]
    Y = [v + oy for v in Y]
    return ss, X, Y


# ---- heights: vertical curves ---------------------------------------------------------------------------------
def vertical_profile(hpts, length, rv=RV, step=VC_STEP):
    """hpts: merged height points [(s, z)] (piecewise linear between them, flat before the first and after the
    last). -> GRAD rows [(s_mm, permille_x10, z_mm)] with parabolic vertical curves at the gradient changes."""
    # vertices of the linear profile incl. the flat ends
    V = [(0.0, hpts[0][1])] if hpts[0][0] > 0.01 else []
    V += list(hpts)
    if hpts[-1][0] < length - 0.01:
        V.append((length, hpts[-1][1]))
    g = [(V[i + 1][1] - V[i][1]) / (V[i + 1][0] - V[i][0]) for i in range(len(V) - 1)]
    # tangent lengths per interior vertex
    T = [0.0] * len(V)
    for i in range(1, len(V) - 1):
        dg = abs(g[i] - g[i - 1])
        t = rv * dg / 2.0
        lim = 0.45 * min(V[i][0] - V[i - 1][0], V[i + 1][0] - V[i][0])
        T[i] = min(t, lim)
        if T[i] <= 0.5:
            T[i] = 0.0         # T15: no vertical curve for tiny gradient changes, and no gap of 2T millimetres
                               # between the linear pieces (its end-height correction gave 200+ permille spikes)
    pieces = []        # (s0, s1, kind, data): 'lin' (z0, g) or 'vc' (sA, zA, g1, g2, 2T)
    for i in range(len(V) - 1):
        a = V[i][0] + T[i]
        b = V[i + 1][0] - T[i + 1]
        if b - a > 0.001:
            za = V[i][1] + g[i] * (a - V[i][0])
            pieces.append((a, b, "lin", (za, g[i])))
        if i + 1 < len(V) - 1 and T[i + 1] > 0.5:
            tt = T[i + 1]
            sA = V[i + 1][0] - tt
            zA = V[i + 1][1] - g[i] * tt
            pieces.append((sA, sA + 2 * tt, "vc", (sA, zA, g[i], g[i + 1], 2 * tt)))
    pieces.sort()

    def z_of(s):
        for s0, s1, kind, d in pieces:
            if s0 - 1e-6 <= s <= s1 + 1e-6:
                if kind == "lin":
                    return d[0] + d[1] * (s - s0)
                x = s - d[0]
                return d[1] + d[2] * x + (d[3] - d[2]) / (2.0 * d[4]) * x * x
        # gap (tiny): nearest piece
        best = min(pieces, key=lambda p: min(abs(s - p[0]), abs(s - p[1])))
        return z_of(best[0] if abs(s - best[0]) < abs(s - best[1]) else best[1])
    # breakpoints: piece ends, and chords inside vertical curves
    cuts = set([0.0])
    for s0, s1, kind, d in pieces:
        cuts.add(round(s0, 3))
        if kind == "vc":
            nseg = max(2, int(math.ceil((s1 - s0) / step)))
            for j in range(1, nseg):
                cuts.add(round(s0 + (s1 - s0) * j / nseg, 3))
        cuts.add(round(s1, 3))
    cuts = sorted(c for c in cuts if 0.0 <= c < length - 0.001)
    # rows are continuous (each starts at the previous row's end height, rounded to mm) and each gradient is
    # rounded so that its END hits the target profile: no z steps for the linear interpolation of GEOP to show,
    # and the 0.1 permille rounding never accumulates (error <= 0.05 permille x segment length, ~2 cm here)
    rows = []
    for j, s in enumerate(cuts):
        s_next = cuts[j + 1] if j + 1 < len(cuts) else length
        si = int(round(s * 1000.0))
        sn = int(round(s_next * 1000.0))
        if rows and si <= rows[-1][0]:
            continue
        if sn <= si:
            continue
        zm = int(round(z_of(s) * 1000.0)) if not rows else int(round(grade_height(rows, si)))
        pm = int(round((z_of(s_next) * 1000.0 - zm) / (sn - si) * 10000.0))
        if rows and rows[-1][1] == pm:
            continue                       # same gradient continues (straight grade split by a cut)
        rows.append((si, pm, zm))
    rows[0] = (0, rows[0][1], rows[0][2])
    return rows, z_of


def grade_height(rows, s_mm):
    """rt_path_height() replica (metres), rows = GRAD [(s_mm, permille_x10, z_mm)]."""
    lo, hi = 0, len(rows) - 1
    ans = 0
    while lo <= hi:
        m = (lo + hi) >> 1
        if rows[m][0] <= s_mm:
            ans = m
            lo = m + 1
        else:
            hi = m - 1
    s0, pm, zm = rows[ans]
    return (zm + (s_mm - s0) * pm * 0.0001)      # mm


# ---- curvature ------------------------------------------------------------------------------------------------
def _wrap(a):
    while a > math.pi:
        a -= 2 * math.pi
    while a < -math.pi:
        a += 2 * math.pi
    return a


def curvature_profile(ss, X, Y, length):
    """CURV rows [(s_mm, radius_m)] from the smoothed line (radius rounded to 25 m < 1000 m, else 100 m; 0 =
    straight beyond 6000 m), and the per-sample curvature list (1/m) for metrics."""
    n = len(ss)

    # curvature per sample: heading change between the 10 m chords behind and ahead, then a 35 m moving average
    kap = []
    for k in range(n):
        a = max(0, k - 2)
        b = min(n - 1, k + 2)
        h1 = math.atan2(Y[k] - Y[a], X[k] - X[a]) if k > a else None
        h2 = math.atan2(Y[b] - Y[k], X[b] - X[k]) if b > k else None
        if h1 is None or h2 is None:
            kap.append(0.0)
            continue
        kap.append(_wrap(h2 - h1) / (0.5 * (ss[b] - ss[a])))
    sm = []
    for k in range(n):
        w = kap[max(0, k - 3):k + 4]
        sm.append(sum(w) / len(w))
    if n > 2:
        sm[0] = sm[1]
        sm[-1] = sm[-2]
    segs = []
    step = 2                               # every 10 m
    for k in range(0, n, step):
        kk = sm[k]
        r = 0
        if abs(kk) > 1.0 / 6000.0:
            r = 1.0 / kk
            qq = 25 if abs(r) < 1000 else 100
            r = int(round(r / qq) * qq)
        s = int(round(ss[k] * 1000.0))
        if segs and segs[-1][1] == r:
            continue
        if segs and s <= segs[-1][0]:
            continue
        segs.append((s, int(r)))
    clean = [segs[0]]
    for j in range(1, len(segs)):
        if j + 1 < len(segs) and segs[j + 1][0] - segs[j][0] < 20000 and segs[j - 1][1] == segs[j + 1][1]:
            continue
        if clean[-1][1] == segs[j][1]:
            continue
        clean.append(segs[j])
    clean[0] = (0, clean[0][1])
    return clean, sm


# ---- metrics --------------------------------------------------------------------------------------------------
def line_metrics(pts, step=5.0):
    """pts [(s, x, y)] (any spacing, linear between). Resample every `step` m and return the heading change per
    step (deg) list with s, and the local radius list (3 points 10 m apart)."""
    src = Src(pts) if not isinstance(pts, Src) else pts
    L = src.pts[-1][0]
    n = int(L / step)
    P = [src.point(i * step) for i in range(n + 1)]
    hd = [math.atan2(P[i + 1][1] - P[i][1], P[i + 1][0] - P[i][0]) for i in range(n)]
    dh = [(i * step + step, abs(math.degrees(_wrap(hd[i + 1] - hd[i])))) for i in range(n - 1)]
    return dh


def pct(vals, q):
    v = sorted(vals)
    if not v:
        return 0.0
    i = min(len(v) - 1, int(q * (len(v) - 1) + 0.5))
    return v[i]
