#!/usr/bin/env python3
"""plottraffic.py - T15 check: the traffic of a baked service (oncoming / ghost trains, parked consists, lane).

Usage: /usr/bin/python3 -I tools/plottraffic.py [data/services/<id>.svc ...]   (default: all in data/services)
Writes docs/plots/<id>_traffic.png with three panels:
  * time - s diagram: our planned run (blue), the ghost trains of our direction (grey), the oncoming trains (orange,
    labelled with their train number), parked consists (aqua bars at the left edge, at their s extent), stations;
  * lane lateral offset (m, + = left) against s (the opposite-direction track the oncoming trains are drawn on;
    gaps = no lane);
  * lane height difference (m) against s.
Needs Pillow (looked up in the user site-packages when -I hides it).
"""
import glob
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
import rb_traffic         # noqa: E402

ROOT = os.path.dirname(HERE)
OUTDIR = os.path.join(ROOT, "docs", "plots")
BG = (255, 255, 255)
INK = (25, 25, 25)
INK2 = (102, 102, 102)
GRID = (230, 230, 230)
C_OURS = (37, 125, 224)     # series 1 blue
C_ONC = (244, 114, 48)      # series 2 orange
C_PARK = (0, 184, 148)      # series 3 aqua
C_GHOST = (170, 170, 170)   # recessive grey
W, M = 2400, 70


def font(sz):
    try:
        return ImageFont.load_default(size=sz)
    except TypeError:
        return ImageFont.load_default()


F, FS, FB = font(14), font(12), font(18)


def tsec(t):
    h, m, s = t.split(":")
    return int(h) * 3600 + int(m) * 60 + int(s)


def read_svc(fn):
    d = dict(stops=[], ghosts=[], onc=[], parked=[], start=None, end=None, id="", train="", kind="", length=0)
    g = None
    for ln in open(fn, encoding="utf-8"):
        ln = ln.split("#", 1)[0].strip()
        if not ln:
            continue
        t = ln.split()
        k = t[0]
        if k in ("id", "train", "kind"):
            d[k] = t[1]
        elif k == "length_m":
            d["length"] = int(t[1])
        elif k == "start":
            d["start"] = (int(t[1]), tsec(t[2]))
        elif k == "end":
            d["end"] = int(t[1])
        elif k == "stop":
            d["stops"].append(dict(code=t[1], s_ref=int(t[2]), s_stop=int(t[3]), arr=t[8], dep=t[9], kind=t[10]))
        elif k == "ghost":
            g = dict(train=t[1], kind=t[2], pts=[])
            d["ghosts"].append(g)
        elif k == "gp":
            s = int(t[1])
            for x in (t[2], t[3]):
                if x != "-":
                    g["pts"].append((tsec(x), s))
        elif k == "oncoming":
            pts = [(tsec(t[i + 1]), int(t[i + 2])) for i in range(5, len(t), 3)]
            d["onc"].append(dict(train=t[1], kind=t[2], len=int(t[3]), models=t[4], pts=pts))
        elif k == "parked":
            d["parked"].append(dict(models=t[1], s=int(t[2]), lat=int(t[3]), dir=int(t[4])))
    return d


def ours(d):
    out = [(d["start"][1], d["start"][0])]
    for i, x in enumerate(d["stops"]):
        s = x["s_ref"] if x["kind"] == "P" else x["s_stop"]
        if i == 0:
            continue
        if x["arr"] != "-":
            out.append((tsec(x["arr"]), s if i < len(d["stops"]) - 1 else d["end"]))
        if x["dep"] != "-":
            out.append((tsec(x["dep"]), s))
    return sorted(out)


def plot(fn):
    d = read_svc(fn)
    p = rrp.read(fn[:-4] + ".rrp")
    L = p["length_mm"] / 1000.0
    our = ours(d)
    t0 = our[0][0] - 900
    t1 = our[-1][0] + 900
    h1, h2, h3 = 1300, 360, 260
    H = M + h1 + M + h2 + M + h3 + M + 30
    img = Image.new("RGB", (W, H), BG)
    dr = ImageDraw.Draw(img)
    x0, x1 = M + 60, W - M - 260

    def X(t):
        return x0 + (t - t0) / float(t1 - t0) * (x1 - x0)

    y0 = M + 30

    def Y(s_mm):
        return y0 + h1 - (s_mm / 1000.0) / L * h1

    dr.text((M, 12), "%s  %s %s: time - s (traffic for drawing, T15). %d oncoming, %d ghosts, %d parked" % (
        d["id"], d["kind"], d["train"], len(d["onc"]), len(d["ghosts"]), len(d["parked"])), fill=INK, font=FB)
    # grid: stations (commercial stops + ends) and 10-min ticks
    for x in d["stops"]:
        if x["kind"] == "P" and x is not d["stops"][0] and x is not d["stops"][-1]:
            continue
        yy = Y(x["s_ref"])
        dr.line([(x0, yy), (x1, yy)], fill=GRID)
        dr.text((x1 + 8, yy - 7), x["code"], fill=INK2, font=FS)
    t = (t0 // 600 + 1) * 600
    while t < t1:
        xx = X(t)
        dr.line([(xx, y0), (xx, y0 + h1)], fill=GRID)
        dr.text((xx - 18, y0 + h1 + 6), "%02d:%02d" % (t // 3600, t // 60 % 60), fill=INK2, font=FS)
        t += 600
    dr.rectangle([x0, y0, x1, y0 + h1], outline=INK2)
    dr.text((M - 10, y0 - 22), "s km", fill=INK2, font=FS)
    for km in range(0, int(L) + 1, 10):
        dr.text((M, Y(km * 1000000) - 7), "%3d" % km, fill=INK2, font=FS)

    def poly(pts, col, wdt):
        """the (t, s) polyline clipped to the time window [t0, t1] (interpolated at the edges)."""
        q = []
        for i in range(len(pts)):
            a, b = pts[i]
            if t0 <= a <= t1:
                if not q and i > 0 and pts[i - 1][0] < t0:
                    pa, pb = pts[i - 1]
                    q.append((X(t0), Y(pb + (b - pb) * (t0 - pa) / float(a - pa))))
                q.append((X(a), Y(b)))
            elif a > t1:
                if i > 0 and pts[i - 1][0] <= t1:
                    pa, pb = pts[i - 1]
                    if pa < t0:
                        q.append((X(t0), Y(pb + (b - pb) * (t0 - pa) / float(a - pa))))
                    q.append((X(t1), Y(pb + (b - pb) * (t1 - pa) / float(a - pa))))
                break
        if len(q) >= 2:
            dr.line(q, fill=col, width=wdt)
    for g in d["ghosts"]:
        poly(sorted(g["pts"]), C_GHOST, 1)
    for o in d["onc"]:
        poly(o["pts"], C_ONC, 2)
        a = [pt for pt in o["pts"] if t0 <= pt[0] <= t1]
        if a:
            dr.text((X(a[0][0]) + 3, Y(a[0][1]) - 14), o["kind"] + o["train"], fill=INK, font=FS)
    poly(our, C_OURS, 4)
    # parked: bars at the left edge
    for pk in d["parked"]:
        ln = rb_traffic.models_len(pk["models"]) * 1000.0
        a, b = (pk["s"] - ln, pk["s"]) if pk["dir"] > 0 else (pk["s"], pk["s"] + ln)
        dr.rectangle([x0 + 2, Y(b), x0 + 14, Y(a)], fill=C_PARK)
    # legend
    lx, ly = x1 + 60, y0 + 10
    for col, name in ((C_OURS, "our planned run"), (C_ONC, "oncoming (on the lane)"), (C_GHOST, "ghosts (our direction)"),
                      (C_PARK, "parked consist (s extent)")):
        dr.line([(lx, ly + 7), (lx + 30, ly + 7)], fill=col, width=4)
        dr.text((lx + 38, ly), name, fill=INK, font=FS)
        ly += 22

    # lane panels
    lane = p.get("lane") or []

    def XS(s_mm):
        return x0 + (s_mm / 1000.0) / L * (x1 - x0)

    def panel(top, h, title, vals, lo, hi, unit):
        dr.text((M, top - 24), title, fill=INK, font=F)
        dr.rectangle([x0, top, x1, top + h], outline=INK2)
        for v in range(int(lo), int(hi) + 1):
            if (hi - lo > 30 and v % 10) or (hi - lo <= 30 and hi - lo > 6 and v % 2):
                continue
            yy = top + h - (v - lo) / float(hi - lo) * h
            dr.line([(x0, yy), (x1, yy)], fill=GRID if v else INK2)
            dr.text((M, yy - 7), "%+d %s" % (v, unit) if v else "0", fill=INK2, font=FS)
        for x in d["stops"]:
            if x["kind"] != "P" or x is d["stops"][0] or x is d["stops"][-1]:
                xx = XS(x["s_ref"])
                dr.line([(xx, top), (xx, top + h)], fill=GRID)
                dr.text((xx - 10, top + h + 4), x["code"], fill=INK2, font=FS)
        run = []
        prev = None
        for s_mm, v in vals:
            if prev is not None and s_mm - prev > 20000:
                if len(run) > 1:
                    dr.line(run, fill=C_ONC, width=2)
                run = []
            run.append((XS(s_mm), top + h - (max(lo, min(hi, v)) - lo) / float(hi - lo) * h))
            prev = s_mm
        if len(run) > 1:
            dr.line(run, fill=C_ONC, width=2)
    lats = [r[1] / 1000.0 for r in lane] or [0.0]
    lo = min(-5.0, min(lats) - 2)
    hi = max(5.0, max(lats) + 2)
    ytop2 = y0 + h1 + M + 20
    panel(ytop2, h2, "lane lateral offset from our centreline (m, + = left; %d samples every 20 m, gaps = no lane)"
          % len(lane), [(r[0], r[1] / 1000.0) for r in lane], lo, hi, "m")
    dzs = [r[2] / 1000.0 for r in lane] or [0.0]
    lo3 = min(-2.0, min(dzs) - 0.5)
    hi3 = max(2.0, max(dzs) + 0.5)
    ytop3 = ytop2 + h2 + M
    panel(ytop3, h3, "lane height - our height (m)", [(r[0], r[2] / 1000.0) for r in lane], lo3, hi3, "m")
    dr.text((M, H - 24), "Source: Fintraffic / digitraffic.fi, license CC 4.0 BY. tools/plottraffic.py", fill=INK2,
            font=FS)
    out = os.path.join(OUTDIR, "%s_traffic.png" % d["id"])
    img.save(out, optimize=True)
    print("wrote", out, img.size)


def main(argv):
    files = argv[1:] or sorted(glob.glob(os.path.join(ROOT, "data", "services", "*.svc")))
    for f in files:
        plot(f)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
