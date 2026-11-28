#!/usr/bin/env python3
"""plotgeom.py - T9 geometry check: source polyline vs the smoothed centreline of a baked path.

Usage: /usr/bin/python3 -I tools/plotgeom.py [service id ...]   (default: every service in routebake.SERVICES)
Rebuilds the source path polyline from tools/cache (same code as the bake, ~1 s), reads the baked .rrp and writes
docs/plots/<id>_geom.png:
  * curvature (1000/R, + = left) vs s, 12 km per row: source line per 5 m (grey), the old CURV (blue) and the
    new CURV from the smoothed line (orange);
  * six zoomed views at the worst source kinks: 240 m of track in a local frame, lateral offsets exaggerated 25x
    after removing the arc through the smoothed line (source vertices = grey dots, smoothed line = orange).
Needs Pillow (looked up in the user site-packages when -I hides it).
"""
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
try:
    from PIL import Image, ImageDraw, ImageFont
except ImportError:
    import site
    sys.path.append(site.getusersitepackages())
    from PIL import Image, ImageDraw, ImageFont
import rrp            # noqa: E402
import rb_geom        # noqa: E402
import routebake      # noqa: E402

ROOT = os.path.dirname(HERE)
OUTDIR = os.path.join(ROOT, "docs", "plots")
BG = (255, 255, 255)
INK = (25, 25, 25)
INK2 = (102, 102, 102)
GRID = (226, 226, 226)
C_SRC = (170, 170, 170)
C_OLD = (37, 125, 224)       # series 1 blue (as plotroute)
C_NEW = (244, 114, 48)       # series 2 orange
W = 2400
ML, MR = 80, 20
KM_PER_ROW = 12.0


def font(sz):
    try:
        return ImageFont.load_default(size=sz)
    except TypeError:
        return ImageFont.load_default()


F = font(13)
FS = font(11)
FB = font(16)


def source_line(svc):
    routebake.log = lambda m: None
    bk = routebake.Baker(svc.get("corridor", "hki_ri"))
    sb = routebake.ServiceBake(bk, svc)
    sb.load_train()
    sb.resolve_path()
    sb.build_pieces(sb.route)
    old_curve = sb.curve_profile()
    return sb, old_curve


def curv_src(src, L):
    """per-5 m curvature of the (linearly interpolated) source line, 1/m."""
    n = int(L / 5.0)
    P = [src.point(i * 5.0) for i in range(n + 1)]
    hd = [math.atan2(P[i + 1][1] - P[i][1], P[i + 1][0] - P[i][0]) for i in range(n)]
    return [((i + 1) * 5.0, rb_geom._wrap(hd[i + 1] - hd[i]) / 5.0) for i in range(n - 1)]


def step_pts(curve, s0, s1, L):
    out = []
    for i, (s, r) in enumerate(curve):
        e = curve[i + 1][0] / 1000.0 if i + 1 < len(curve) else L
        a, b = s / 1000.0, e
        if b < s0 or a > s1:
            continue
        k = 1000.0 / r if r else 0.0
        out.append((max(a, s0), k))
        out.append((min(b, s1), k))
    return out


def draw(svc):
    sid = svc["id"]
    sb, old_curve = source_line(svc)
    p = rrp.read(os.path.join(ROOT, "data", "services", sid + ".rrp"))
    L = p["length_mm"] / 1000.0
    oe, on = p["origin_e"], p["origin_n"]
    geo = [(g[0] / 1000.0, g[1] + oe, g[2] + on) for g in p["geo"]]
    src = rb_geom.Src(sb.ppts)
    cs = curv_src(src, L)
    nrows = int(math.ceil(L / 1000.0 / KM_PER_ROW))
    ROW_H, KMAX = 150, 4.0           # +-4 /km (R 250 m)
    ZH = 300
    top = 60
    H = top + nrows * (ROW_H + 30) + 40 + 2 * (ZH + 50) + 20
    im = Image.new("RGB", (W, H), BG)
    dr = ImageDraw.Draw(im)
    st = sb_stats(sb, p, geo, src)
    dr.text((ML, 14), "%s geometry (T9): curvature 1000/R vs s [+ = left]. Grey = source polyline per 5 m (clipped), "
            "blue = old CURV, orange = new CURV from the smoothed line" % sid, fill=INK, font=FB)
    dr.text((ML, 36), st, fill=INK2, font=F)
    plot_w = W - ML - MR
    for r in range(nrows):
        s0 = r * KM_PER_ROW * 1000.0
        s1 = s0 + KM_PER_ROW * 1000.0
        y0 = top + r * (ROW_H + 30)

        def X(s):
            return ML + (s - s0) / (s1 - s0) * plot_w

        def Yk(k):
            k = max(-KMAX, min(KMAX, k))
            return y0 + ROW_H / 2 - k / KMAX * (ROW_H / 2)
        for kk in (-4, -2, 0, 2, 4):
            dr.line([(ML, Yk(kk)), (W - MR, Yk(kk))], fill=GRID if kk else (200, 200, 200))
            dr.text((ML - 8, Yk(kk)), "%+d" % kk if kk else "0", fill=INK2, font=FS, anchor="rm")
        for km in range(int(s0 / 1000), int(s1 / 1000) + 1):
            xx = X(km * 1000.0)
            if xx <= W - MR:
                dr.line([(xx, y0 + ROW_H), (xx, y0 + ROW_H + 4)], fill=INK2)
                dr.text((xx, y0 + ROW_H + 6), "%d km" % km, fill=INK2, font=FS, anchor="mt")
        for s, k in cs:
            if s0 <= s <= s1 and abs(k) > 1e-5:
                dr.line([(X(s), Yk(0)), (X(s), Yk(k * 1000.0))], fill=C_SRC)
        for curve, col, wd in ((old_curve, C_OLD, 2), (p["curve"], C_NEW, 2)):
            pts = [(X(a), Yk(k)) for a, k in step_pts(curve, s0, s1, L)]
            if len(pts) > 1:
                dr.line(pts, fill=col, width=wd)
    # zoom views at the worst source kinks
    kinks = sorted(rb_geom.line_metrics(sb.ppts), key=lambda x: -x[1])
    spots = []
    for s, d in kinks:
        if s < 130 or s > L - 130 or any(abs(s - q) < 400 for q, _ in spots):
            continue
        spots.append((s, d))
        if len(spots) == 6:
            break
    yz = top + nrows * (ROW_H + 30) + 40
    zw = (W - ML - MR - 2 * 40) // 3
    for i, (sc, d) in enumerate(spots):
        cx = ML + (i % 3) * (zw + 40)
        cy = yz + (i // 3) * (ZH + 50)
        zoom(dr, src, geo, sc, d, cx, cy, zw, ZH)
    fn = os.path.join(OUTDIR, sid + "_geom.png")
    im.save(fn, optimize=True)
    print("wrote", fn)


def sb_stats(sb, p, geo, src):
    ss = [g[0] for g in geo]
    dh0 = [d for s, d in rb_geom.line_metrics(sb.ppts)]
    dh1 = [d for s, d in rb_geom.line_metrics(geo)]
    off = max(src.dist(g[1], g[2], g[0]) for g in geo)
    return ("source %d vertices -> %d points. Heading change per 5 m: max %.2f -> %.2f deg, p99 %.2f -> %.2f deg. "
            "Max offset from the source %.2f m. CURV %d segments, min |R| %d m."
            % (len(sb.ppts), len(ss), max(dh0), max(dh1), rb_geom.pct(dh0, .99), rb_geom.pct(dh1, .99), off,
               len(p["curve"]), min(abs(r) for s, r in p["curve"] if r)))


def zoom(dr, src, geo, sc, deg, x0, y0, w, h, half=120.0, ex=25.0):
    a = src.point(sc - half)
    b = src.point(sc + half)
    ux, uy = b[0] - a[0], b[1] - a[1]
    Lc = math.hypot(ux, uy) or 1.0
    ux, uy = ux / Lc, uy / Lc
    vx, vy = -uy, ux
    sx = w / Lc                       # px per m along the chord
    sy = sx * ex                      # px per m sideways (exaggerated)

    def raw(x, y):
        dx, dy = x - a[0], y - a[1]
        return dx * ux + dy * uy, dx * vx + dy * vy
    # detrend: subtract the parabola (~ the circular arc) through the smoothed line at both ends and the centre,
    # so a curve and its straight neighbours fit in the box and only the residual wiggles are magnified
    near = lambda s0: min(geo, key=lambda g: abs(g[0] - s0))
    P3 = [raw(near(q)[1], near(q)[2]) for q in (sc - half, sc, sc + half)]
    (a0, l0), (a1, l1), (a2, l2) = P3

    def trend(al):
        return (l0 * (al - a1) * (al - a2) / (((a0 - a1) * (a0 - a2)) or 1.0)
                + l1 * (al - a0) * (al - a2) / (((a1 - a0) * (a1 - a2)) or 1.0)
                + l2 * (al - a0) * (al - a1) / (((a2 - a0) * (a2 - a1)) or 1.0))

    def T(x, y):
        al, la = raw(x, y)
        la -= trend(al)
        yy = y0 + h / 2 - la * sy
        return x0 + al * sx, max(y0, min(y0 + h, yy))
    dr.rectangle([x0, y0, x0 + w, y0 + h], outline=GRID)
    for m in (-2, -1, 0, 1, 2):
        yy = y0 + h / 2 - m * sy
        if y0 <= yy <= y0 + h:
            dr.line([(x0, yy), (x0 + w, yy)], fill=GRID)
            dr.text((x0 - 4, yy), "%+d m" % m if m else "0", fill=INK2, font=FS, anchor="rm")
    sp = [q for q in src.pts if sc - half <= q[0] <= sc + half]
    line = [T(src.point(s)[0], src.point(s)[1]) for s in [sc - half + j * 2.0 for j in range(int(2 * half / 2.0) + 1)]]
    dr.line(line, fill=C_SRC, width=1)
    for q in sp:
        x, y = T(q[1], q[2])
        dr.ellipse([x - 4, y - 4, x + 4, y + 4], outline=INK2, fill=C_SRC)
    gp = [T(g[1], g[2]) for g in geo if sc - half <= g[0] <= sc + half]
    if len(gp) > 1:
        dr.line(gp, fill=C_NEW, width=2)
    dr.text((x0 + 6, y0 + 4), "s = %.0f m: source kink %.1f deg (lateral x%d, arc removed)" % (sc, deg, ex), fill=INK, font=F)


def main(argv):
    want = argv[1:]
    for svc in routebake.SERVICES:
        if want and svc["id"] not in want:
            continue
        draw(svc)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
