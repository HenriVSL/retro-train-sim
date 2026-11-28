#!/usr/bin/env python3
"""plotroute.py - draw baked paths (.rrp) as PNG strips for a human sanity check.

Usage: /usr/bin/python3 -I tools/plotroute.py [data/services/<id>.rrp ...]   (default: all in data/services)
Writes docs/plots/<id>.png (12 km per row: speed limits LOCO + EMU, height + gradient, signals,
platforms/stations, generated signs, km) and docs/plots/<id>_overview.png (whole path, speed + height).
Needs Pillow (looked up in the user site-packages when -I hides it).
"""
import glob
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
try:
    from PIL import Image, ImageDraw, ImageFont
except ImportError:                       # -I hides the user site-packages where Pillow lives
    import site
    sys.path.append(site.getusersitepackages())
    from PIL import Image, ImageDraw, ImageFont
import rrp                                # noqa: E402

ROOT = os.path.dirname(HERE)
OUTDIR = os.path.join(ROOT, "docs", "plots")
T = rrp.OBJ

BG = (255, 255, 255)
INK = (25, 25, 25)
INK2 = (102, 102, 102)
GRID = (226, 226, 226)
C_LOCO = (37, 125, 224)      # series 1 blue
C_EMU = (244, 114, 48)       # series 2 orange
C_TS9 = (106, 76, 226)       # violet
C_H = (0, 138, 23)           # green
C_SIG = (25, 25, 25)
C_PLAT = (0, 184, 148)       # aqua
C_GEN = (238, 127, 172)      # magenta (generated signs)

KM_PER_ROW = 12.0
W = 2400
ML, MR = 70, 20


def font(sz):
    try:
        return ImageFont.load_default(size=sz)
    except TypeError:
        return ImageFont.load_default()


F = font(13)
FS = font(11)
FB = font(16)


def speed_at(p, s, cls):
    v = 0
    for ss, k in p["speed"]:
        if ss <= s:
            v = k[cls]
        else:
            break
    return v


def draw_row(dr, p, y0, s0, s1, strs):
    """one 12 km row. returns height used."""
    plot_w = W - ML - MR

    def X(s):
        return ML + (s - s0) / float(s1 - s0) * plot_w
    H_SPD, H_H, H_OBJ, H_KM = 170, 90, 120, 34
    # ---- speed panel ------------------------------------------------------------------------
    ys = y0
    for v in range(0, 221, 40):
        yy = ys + H_SPD - v / 220.0 * H_SPD
        dr.line([(ML, yy), (W - MR, yy)], fill=GRID)
        dr.text((ML - 8, yy), "%d" % v, fill=INK2, font=FS, anchor="rm")
    dr.text((8, ys + 2), "km/h", fill=INK2, font=FS)
    for cls, col, wdt in ((0, C_EMU, 2), (1, C_LOCO, 2), (7, C_TS9, 1)):
        pts = []
        sp = p["speed"]
        for i, (ss, k) in enumerate(sp):
            e = sp[i + 1][0] if i + 1 < len(sp) else p["length_mm"]
            if e < s0 or ss > s1:
                continue
            v = k[cls]
            if cls == 7 and v == 0:
                if pts:
                    dr.line(pts, fill=col, width=wdt)
                pts = []
                continue
            a, b = max(ss, s0), min(e, s1)
            yy = ys + H_SPD - v / 220.0 * H_SPD + (0 if cls == 1 else (2 if cls == 0 else -2))
            pts += [(X(a), yy), (X(b), yy)]
        if pts:
            dr.line(pts, fill=col, width=wdt)
    # value labels at LOCO changes
    last = None
    for ss, k in p["speed"]:
        if s0 <= ss <= s1 and k[1] != last:
            dr.text((X(ss) + 2, ys + H_SPD - k[1] / 220.0 * H_SPD - 3), "%d" % k[1], fill=INK, font=FS, anchor="lb")
        last = k[1]
    # ---- height panel -----------------------------------------------------------------------
    yh = ys + H_SPD + 12
    zs = [g[2] / 1000.0 for g in p["grade"]]
    zmin, zmax = min(zs) - 2, max(zs) + 2
    for z in range(int(zmin // 50 * 50), int(zmax) + 1, 50):
        if z < zmin:
            continue
        yy = yh + H_H - (z - zmin) / (zmax - zmin) * H_H
        dr.line([(ML, yy), (W - MR, yy)], fill=GRID)
        dr.text((ML - 8, yy), "%d" % z, fill=INK2, font=FS, anchor="rm")
    dr.text((8, yh + 2), "m N2000", fill=INK2, font=FS)
    pts = []
    for g in p["geo"]:
        if s0 <= g[0] <= s1:
            pts.append((X(g[0]), yh + H_H - (g[3] - zmin) / (zmax - zmin) * H_H))
    if len(pts) > 1:
        dr.line(pts, fill=C_H, width=2)
    for i, (gs, pm, z) in enumerate(p["grade"]):
        e = p["grade"][i + 1][0] if i + 1 < len(p["grade"]) else p["length_mm"]
        if e - gs > 600000 and s0 <= (gs + e) / 2 <= s1 and abs(pm) >= 30:
            dr.text((X((gs + e) / 2), yh + H_H - 4), "%+.1f pm" % (pm / 10.0), fill=INK2, font=FS, anchor="ms")
    # ---- objects panel ----------------------------------------------------------------------
    yo = yh + H_H + 14
    lanes = {"sig": yo + 10, "plat": yo + 50, "gen": yo + 78, "sw": yo + 104}
    dr.text((8, lanes["sig"] - 6), "signals", fill=INK2, font=FS)
    dr.text((8, lanes["plat"] - 6), "platforms", fill=INK2, font=FS)
    dr.text((8, lanes["gen"] - 6), "gen. signs", fill=INK2, font=FS)
    dr.text((8, lanes["sw"] - 6), "switches", fill=INK2, font=FS)
    for o in p["obj"]:
        s = o["s"]
        if not (s0 <= s <= s1):
            continue
        x = X(s)
        ty = o["type"]
        fl = o["flags"]
        nm = strs[o["name"]] if 0 <= o["name"] < len(strs) else ""
        if ty in (T["SIG_MAIN"], T["SIG_COMBINED"], T["SIG_BLOCK"], T["SIG_DISTANT"], T["SIG_SHUNT"]):
            if fl & rrp.F_OTHER_TRACK:
                continue
            y = lanes["sig"]
            if fl & rrp.F_BACKSIDE:
                dr.line([(x, y + 14), (x, y + 22)], fill=GRID, width=1)
                continue
            col = {T["SIG_MAIN"]: (200, 30, 30), T["SIG_COMBINED"]: C_SIG, T["SIG_BLOCK"]: INK2,
                   T["SIG_DISTANT"]: (242, 166, 0), T["SIG_SHUNT"]: (180, 180, 180)}[ty]
            dr.line([(x, y), (x, y + 22)], fill=col, width=2)
            dr.ellipse([x - 3, y - 3, x + 3, y + 3], fill=col)
            if ty != T["SIG_SHUNT"]:
                dr.text((x + 3, y + 4), nm, fill=INK, font=FS)
        elif ty == T["PLATFORM"]:
            y = lanes["plat"]
            x1 = X(min(s1, s + o["aux"]))
            dr.rectangle([x, y - 6, max(x + 2, x1), y + 6], fill=C_PLAT)
            dr.text((x, y + 8), nm.replace("Laituri ", ""), fill=INK, font=FS)
        elif ty == T["STOP_MARK"]:
            y = lanes["plat"]
            dr.line([(x, y - 12), (x, y + 6)], fill=INK, width=1)
            dr.text((x, y - 13), "P" if o["aux"] == 0 else "%d" % o["aux"], fill=INK, font=FS, anchor="mb")
        elif ty in (T["SPEED_SIGN"], T["SPEED_ADV"], T["PLATFORM_ADV"], T["STATION_START"], T["STATION_END"]):
            y = lanes["gen"]
            if ty == T["SPEED_SIGN"]:
                dr.ellipse([x - 9, y - 9, x + 9, y + 9], outline=(200, 30, 30), width=2)
                dr.text((x, y), "%d" % (o["aux"] // 10), fill=INK, font=FS, anchor="mm")
            elif ty == T["SPEED_ADV"]:
                dr.polygon([(x - 9, y - 8), (x + 9, y - 8), (x, y + 9)], outline=(242, 166, 0))
                dr.text((x, y - 3), "%d" % (o["aux"] // 10), fill=INK, font=FS, anchor="mm")
                if o["aux2"]:
                    dr.text((x, y + 11), "%d" % o["aux2"], fill=INK2, font=FS, anchor="mt")
            elif ty == T["PLATFORM_ADV"]:
                dr.rectangle([x - 3, y - 9, x + 3, y + 9], fill=C_GEN)
                dr.text((x + 5, y), nm, fill=INK2, font=FS, anchor="lm")
            else:
                dr.line([(x, y - 8), (x, y + 8)], fill=INK2, width=1)
                dr.text((x, y + 10), "|>" if ty == T["STATION_START"] else "<|", fill=INK2, font=FS, anchor="mt")
        elif ty == T["SWITCH"]:
            y = lanes["sw"]
            col = (200, 30, 30) if fl & rrp.F_DIVERGING else INK2
            dr.line([(x, y - 6), (x, y + 6)], fill=col, width=2 if fl & rrp.F_DIVERGING else 1)
            if fl & rrp.F_DIVERGING and o["aux"]:
                dr.text((x + 2, y - 6), "%d" % o["aux"], fill=col, font=FS)
        elif ty in (T["BRIDGE"], T["TUNNEL"]):
            y = lanes["sw"] + 10
            x1 = X(min(s1, s + o["aux"]))
            dr.rectangle([x, y - 2, max(x + 2, x1), y + 2], fill=(150, 150, 150) if ty == T["BRIDGE"] else INK)
        elif ty == T["LEVEL_CROSSING"]:
            y = lanes["sw"]
            dr.text((x, y), "X", fill=(200, 30, 30), font=F, anchor="mm")
    # ---- km axis + stations -----------------------------------------------------------------
    yk = yo + H_OBJ + 8
    dr.line([(ML, yk), (W - MR, yk)], fill=INK2)
    k = int(s0 // 1000000)
    while k * 1000000 <= s1:
        if k * 1000000 >= s0:
            x = X(k * 1000000)
            dr.line([(x, yk), (x, yk + 5)], fill=INK2)
            dr.text((x, yk + 7), "%d" % k, fill=INK2, font=FS, anchor="mt")
            dr.line([(x, y0), (x, yk)], fill=(240, 240, 240))
        k += 1
    for nm, code, sref in p["station"]:
        if s0 <= sref <= s1:
            x = X(sref)
            dr.line([(x, y0), (x, yk + 22)], fill=(200, 200, 200))
            dr.text((x + 2, yk + 20), "%s %.2f" % (strs[code], sref / 1e6), fill=INK, font=F)
    dr.text((8, yk + 7), "s km", fill=INK2, font=FS)
    return yk + 40 - y0


def plot(path):
    p = rrp.read(path)
    strs = p["strings"]
    sid = os.path.splitext(os.path.basename(path))[0]
    L = p["length_mm"]
    rows = int((L / 1e6) // KM_PER_ROW) + 1
    row_h = 470
    img = Image.new("RGB", (W, 60 + rows * row_h), BG)
    dr = ImageDraw.Draw(img)
    meta = dict(l.split(" = ", 1) for l in p.get("meta", "").splitlines() if " = " in l)
    dr.text((ML, 14), "%s  (%s)  length %.3f km" % (meta.get("name", sid), sid, L / 1e6), fill=INK, font=FB)
    lx = W - 760
    for col, lab in ((C_LOCO, "LOCO (vet) limit"), (C_EMU, "EMU (moo) limit"), (C_TS9, "TS9 double-deck limit"),
                     (C_H, "height")):
        dr.line([(lx, 24), (lx + 24, 24)], fill=col, width=3)
        dr.text((lx + 30, 24), lab, fill=INK, font=F, anchor="lm")
        lx += 185
    y = 50
    for r in range(rows):
        s0 = int(r * KM_PER_ROW * 1e6)
        s1 = int(min(L, (r + 1) * KM_PER_ROW * 1e6))
        if s1 <= s0:
            break
        # rows share a scale: the last one is drawn on the same 12 km width
        draw_row(dr, p, y, s0, s0 + int(KM_PER_ROW * 1e6) if r < rows - 1 or True else s1, strs)
        y += row_h
    if not os.path.isdir(OUTDIR):
        os.makedirs(OUTDIR)
    fn = os.path.join(OUTDIR, sid + ".png")
    img.save(fn, optimize=True)
    # overview: whole path, speed + height only
    ov = Image.new("RGB", (1800, 330), BG)
    d2 = ImageDraw.Draw(ov)
    pw = 1800 - ML - MR

    def X(s):
        return ML + s / float(L) * pw
    d2.text((ML, 8), "%s overview: LOCO (blue) / EMU (orange) limits, height (green)" % meta.get("name", sid),
            fill=INK, font=F)
    for v in range(0, 221, 40):
        yy = 40 + 160 - v / 220.0 * 160
        d2.line([(ML, yy), (1800 - MR, yy)], fill=GRID)
        d2.text((ML - 8, yy), "%d" % v, fill=INK2, font=FS, anchor="rm")
    for cls, col, off in ((0, C_EMU, 2), (1, C_LOCO, 0)):
        pts = []
        sp = p["speed"]
        for i, (ss, k) in enumerate(sp):
            e = sp[i + 1][0] if i + 1 < len(sp) else L
            yy = 40 + 160 - k[cls] / 220.0 * 160 + off
            pts += [(X(ss), yy), (X(e), yy)]
        d2.line(pts, fill=col, width=2)
    zs = [g[3] for g in p["geo"]]
    zmin, zmax = min(zs), max(zs)
    pts = [(X(g[0]), 220 + 70 - (g[3] - zmin) / ((zmax - zmin) or 1) * 70) for g in p["geo"]]
    d2.line(pts, fill=C_H, width=2)
    d2.text((ML - 8, 220), "%.0f m" % zmax, fill=INK2, font=FS, anchor="rm")
    d2.text((ML - 8, 290), "%.0f m" % zmin, fill=INK2, font=FS, anchor="rm")
    big = ("HKI", "PSL", "TKL", "KE", "JP", "JK", "HY", "RI")
    for nm, code, sref in p["station"]:
        x = X(sref)
        if strs[code] in big:
            d2.line([(x, 36), (x, 300)], fill=(200, 200, 200))
            d2.text((x, 302), "%s %.1f" % (strs[code], sref / 1e6), fill=INK, font=FS, anchor="mt")
    fn2 = os.path.join(OUTDIR, sid + "_overview.png")
    ov.save(fn2, optimize=True)
    print("wrote %s, %s" % (fn, fn2))


def main(argv):
    files = argv[1:] or sorted(glob.glob(os.path.join(ROOT, "data", "services", "*.rrp")))
    for f in files:
        plot(f)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
