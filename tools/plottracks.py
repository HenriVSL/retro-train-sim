#!/usr/bin/env python3
"""plottracks.py - T12 check: our path + the neighbouring tracks (VTRK) + signals of a baked path, per stretch.

Usage: /usr/bin/python3 -I tools/plottracks.py [data/services/<id>.rrp ...]   (default: all in data/services)
Writes docs/plots/<id>_tracks_<stretch>.png for the stretches Helsinki throat, Pasila, Tikkurila, Kerava, Riihimaki
(around the STAT positions of HKI, PSL, TKL, KE, RI). Each image has two panels:
  * top: true top view (1:1, rotated so the path runs left to right; north arrow);
  * bottom: straightened view, x = path s, y = lateral offset from our path (x5), with every signal at its
    (s, lateral_mm): our signals black, other-track signals red, backside signals grey.
Track colours: our path blue, main grey, side orange, yard green; thin = not electrified. Dots: ends that join
another track (switch: filled); bars: dead ends.
Needs Pillow (looked up in the user site-packages when -I hides it).
"""
import glob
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
import rrp                # noqa: E402
import rb_vtrk            # noqa: E402

ROOT = os.path.dirname(HERE)
OUTDIR = os.path.join(ROOT, "docs", "plots")
BG = (255, 255, 255)
INK = (25, 25, 25)
INK2 = (102, 102, 102)
GRID = (230, 230, 230)
C_PATH = (37, 125, 224)
C_KIND = [(110, 110, 110), (244, 114, 48), (0, 150, 60)]
C_OTHER = (215, 40, 40)
C_BACK = (170, 170, 170)
W = 2400
M = 50
LAT_X = 5.0               # lateral exaggeration of the straightened view
LAT_RANGE = 70.0

STRETCHES = [("hki", "HKI", 0.0, 2600.0), ("psl", "PSL", -1200.0, 1200.0), ("tkl", "TKL", -1300.0, 1300.0),
             ("ke", "KE", -1500.0, 1500.0), ("ri", "RI", -1300.0, 1300.0),
             # T21: the Lahti line junction (Kytomaa; only for paths that reach Lahti, KYT is a timing point of the
             # Riihimaki services too) and Lahti station
             ("kyt", "KYT", -1500.0, 1500.0), ("lh", "LH", -1300.0, 1300.0)]
SIGS = set(rrp.OBJ[n] for n in ("SIG_MAIN", "SIG_COMBINED", "SIG_BLOCK", "SIG_DISTANT", "SIG_SHUNT"))


def font(sz):
    try:
        return ImageFont.load_default(size=sz)
    except TypeError:
        return ImageFont.load_default()


F = font(13)
FS = font(11)
FB = font(18)


def plot_stretch(p, name, tag, code, a, b):
    geo = p["geo"]
    strs = p["strings"]
    st = [x for x in p["station"] if strs[x[1]] == code]
    if not st:
        return None
    s_ref = st[0][2] / 1000.0
    L = p["length_mm"] / 1000.0
    if code == "HKI" and s_ref > L / 2:            # southbound: the throat is at the end
        s0, s1 = L - b, L
    elif code == "HKI":
        s0, s1 = 0.0, b
    else:
        s0, s1 = max(0.0, s_ref + a), min(L, s_ref + b)
    ss = [g[0] / 1000.0 for g in geo]
    X = [g[1] for g in geo]
    Y = [g[2] for g in geo]
    pp = rb_vtrk.PathProj(ss, X, Y)
    # frame for the top view: chord of the window
    ax, ay, _, _ = pp.frame(s0)
    bx, by, _, _ = pp.frame(s1)
    ux, uy = bx - ax, by - ay
    ul = math.hypot(ux, uy) or 1.0
    ux, uy = ux / ul, uy / ul
    cx, cy = 0.5 * (ax + bx), 0.5 * (ay + by)
    span = s1 - s0
    sc = (W - 2 * M) / span                       # px per m (1:1)
    # path points in window
    pk = [k for k in range(len(ss)) if s0 - 5 <= ss[k] <= s1 + 5]

    def top(x, y):
        dx, dy = x - cx, y - cy
        u = dx * ux + dy * uy
        v = -dx * uy + dy * ux
        return u, v
    vs = [top(X[k], Y[k])[1] for k in pk]
    vmin = min(vs) - LAT_RANGE
    vmax = max(vs) + LAT_RANGE
    H1 = int((vmax - vmin) * sc) + 2 * M
    H2 = int(2 * LAT_RANGE * LAT_X) + 2 * M
    img = Image.new("RGB", (W, H1 + H2 + 40), BG)
    dr = ImageDraw.Draw(img)

    def P1(x, y):
        u, v = top(x, y)
        return (W / 2 + u * sc, 40 + M + (vmax - v) * sc)

    def P2(s, lat):
        return (M + (s - s0) * (W - 2 * M) / span, 40 + H1 + M + (LAT_RANGE - lat) * LAT_X)
    dr.text((M, 8), "%s  %s: s %.2f..%.2f km   top: 1:1 view (path runs left to right)   bottom: straightened, "
            "lateral x%.0f" % (name, tag, s0 / 1000.0, s1 / 1000.0, LAT_X), fill=INK, font=FB)
    # grids bottom panel
    for lat in range(-60, 61, 10):
        y = P2(s0, lat)[1]
        dr.line([(M, y), (W - M, y)], fill=GRID if lat else (200, 200, 200))
        dr.text((M - 6, y), "%+d" % lat, fill=INK2, font=FS, anchor="rm")
    k100 = int(math.ceil(s0 / 100.0))
    while k100 * 100.0 <= s1:
        x = P2(k100 * 100.0, 0)[0]
        dr.line([(x, 40 + H1 + M - 10), (x, 40 + H1 + H2 - M + 10)], fill=GRID)
        if k100 % 5 == 0:
            dr.text((x, 40 + H1 + H2 - M + 14), "%.1f km" % (k100 / 10.0), fill=INK2, font=FS, anchor="mt")
        k100 += 1
    # scale bar top
    dr.line([(M, 40 + M - 20), (M + 100 * sc, 40 + M - 20)], fill=INK, width=3)
    dr.text((M + 100 * sc + 6, 40 + M - 20), "100 m", fill=INK, font=F, anchor="lm")
    # north arrow: EPSG north = +y
    nu, nv = top(cx, cy + 1.0)
    nu -= top(cx, cy)[0]
    nv -= top(cx, cy)[1]
    ox, oy = W - M - 40, 40 + M
    dr.line([(ox, oy), (ox + nu * 30, oy - nv * 30)], fill=INK, width=2)
    dr.text((ox + nu * 38, oy - nv * 38), "N", fill=INK, font=F, anchor="mm")
    # VTRK
    oe, on = p["origin_e"], p["origin_n"]
    ntr = 0
    for first, n, kind, el, flags in p["vtrack"]:
        pts = p["vpt"][first:first + n]
        col = C_KIND[kind]
        wd = 3 if el else 1
        seg1 = []
        seg2 = []
        inwin = False
        for x, y, z in pts:
            pr = pp.project(x, y, 80.0)
            if pr is None or not (s0 - 20 <= pr[0] <= s1 + 20):
                if len(seg1) > 1:
                    dr.line(seg1, fill=col, width=wd)
                    dr.line(seg2, fill=col, width=max(1, wd - 1))
                seg1, seg2 = [], []
                continue
            inwin = True
            seg1.append(P1(x, y))
            seg2.append(P2(pr[0], pr[2]))
        if len(seg1) > 1:
            dr.line(seg1, fill=col, width=wd)
            dr.line(seg2, fill=col, width=max(1, wd - 1))
        if inwin:
            ntr += 1
        for end, (x, y, z) in ((0, pts[0]), (1, pts[-1])):
            pr = pp.project(x, y, 80.0)
            if pr is None or not (s0 <= pr[0] <= s1):
                continue
            q1 = P1(x, y)
            q2 = P2(pr[0], pr[2])
            if flags & (rb_vtrk.F_START_LINK << end):
                fill = col if flags & (rb_vtrk.F_START_SWITCH << end) else None
                for q in (q1, q2):
                    dr.ellipse([q[0] - 3, q[1] - 3, q[0] + 3, q[1] + 3], outline=col, fill=fill)
            elif flags & (rb_vtrk.F_START_DEAD << end):
                for q in (q1, q2):
                    dr.line([(q[0], q[1] - 5), (q[0], q[1] + 5)], fill=INK, width=2)
    # our path
    dr.line([P1(X[k], Y[k]) for k in pk], fill=C_PATH, width=3)
    dr.line([P2(s0, 0.0), P2(s1, 0.0)], fill=C_PATH, width=3)
    # signals (bottom: s, lateral; top: GEOP + lateral normal)
    nsig = [0, 0]
    for o in p["obj"]:
        if o["type"] not in SIGS:
            continue
        s = o["s"] / 1000.0
        if not (s0 <= s <= s1):
            continue
        lat = o["lateral_mm"] / 1000.0
        other = o["flags"] & rrp.F_OTHER_TRACK
        back = o["flags"] & rrp.F_BACKSIDE
        col = C_OTHER if other else (C_BACK if back else INK)
        if o["type"] == rrp.OBJ["SIG_SHUNT"] and not other:
            col = C_BACK
        nsig[1 if other else 0] += 1
        x, y, hx, hy = pp.frame(s)
        q1 = P1(x - hy * lat, y + hx * lat)
        q2 = P2(s, lat)
        for q, r in ((q1, 3), (q2, 4)):
            dr.rectangle([q[0] - r, q[1] - r, q[0] + r, q[1] + r], fill=col)
        if not back:
            nm = strs[o["name"]] if o["name"] >= 0 else ""
            dr.text((q2[0] + 5, q2[1] - 2), nm, fill=col, font=FS, anchor="lb")
    # stations
    for nm, cd, sr in p["station"]:
        s = sr / 1000.0
        if s0 <= s <= s1:
            q = P2(s, LAT_RANGE)
            dr.text((q[0], q[1] - 4), strs[cd], fill=INK, font=F, anchor="mb")
    # legend
    lx = M
    ly = 40 + H1 + H2 + 0
    leg = [("our path", C_PATH), ("main", C_KIND[0]), ("side", C_KIND[1]), ("yard", C_KIND[2]),
           ("our signals", INK), ("other-track signals", C_OTHER), ("backside / shunt", C_BACK)]
    for txt, col in leg:
        dr.rectangle([lx, ly - 14, lx + 14, ly - 4], fill=col)
        dr.text((lx + 18, ly - 9), txt, fill=INK, font=F, anchor="lm")
        lx += 30 + int(dr.textlength(txt, font=F))
    dr.text((lx + 20, ly - 9), "%d drawn tracks in view, %d signals ours, %d other-track" % (ntr, nsig[0], nsig[1]),
            fill=INK2, font=F, anchor="lm")
    return img


def main(argv):
    files = argv[1:] or sorted(glob.glob(os.path.join(ROOT, "data", "services", "*.rrp")))
    for fn in files:
        p = rrp.read(fn)
        sid = os.path.basename(fn)[:-4]
        name = [l.split("=", 1)[1].strip() for l in p.get("meta", "").splitlines() if l.startswith("name")]
        name = name[0] if name else sid
        codes = set(p["strings"][x[1]] for x in p["station"])
        for tag, code, a, b in STRETCHES:
            if tag == "kyt" and "LH" not in codes:
                continue
            img = plot_stretch(p, name, tag, code, a, b)
            if img is None:
                continue
            out = os.path.join(OUTDIR, "%s_tracks_%s.png" % (sid, tag))
            img.save(out, optimize=True)
            print("wrote", out, img.size)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
