"""gen_world.py - world.bmp (1024x768 = 12 tiles): textures for the track corridor. Repeating textures sit at
power-of-two sized and aligned rects (extract each into its own texture); billboards are keyed. Every texture is
also written as data/tex/w_<name>.bmp (power of two, max 256) for direct loading.
Scales (metres per texture) are listed in the header and ART_NOTES.md.
"""
import os
import math
import common
from common import PD, out_dir
from common import (Image, ImageDraw, SS, KEY, HDR, rng, mix, shade, clamp8, rgba_to_keyed, save_bmp,
                    preview_sheet, OUT_DIR, DATA_TEX, check_in_tile)


# ------------------------------------------------------------------ periodic value noise

class PNoise(object):
    def __init__(self, seed, period):
        r = rng("pnoise", seed, period)
        self.p = period
        self.v = [[r.random() for _ in range(period)] for _ in range(period)]

    def at(self, x, y):
        """x, y in grid units (wraps)."""
        p = self.p
        x0 = int(math.floor(x))
        y0 = int(math.floor(y))
        fx = x - x0
        fy = y - y0
        fx = fx * fx * (3 - 2 * fx)
        fy = fy * fy * (3 - 2 * fy)
        x0 %= p
        y0 %= p
        x1 = (x0 + 1) % p
        y1 = (y0 + 1) % p
        v = self.v
        a = v[y0][x0] + (v[y0][x1] - v[y0][x0]) * fx
        b = v[y1][x0] + (v[y1][x1] - v[y1][x0]) * fx
        return a + (b - a) * fy


def fbm(w, h, seed, octaves=((4, 0.5), (8, 0.3), (32, 0.2))):
    """Tileable fractal noise image values in [0,1] as a list of rows; octave = (cells across w, weight)."""
    ns = [(PNoise((seed, i), c), c, wt) for i, (c, wt) in enumerate(octaves)]
    out = []
    for y in range(h):
        row = []
        for x in range(w):
            s = 0.0
            for n, c, wt in ns:
                s += n.at(x * c / float(w), y * c / float(h)) * wt
            row.append(s)
        out.append(row)
    return out


def xf(i):
    """pixel index at the current scale -> x1 pixel coordinate of its centre (== i at S = 1)."""
    S = common.S
    return i if S == 1 else (i + 0.5) / S - 0.5


def noise_tex(w, h, seed, c0, c1, octaves, grain=8, grain_seed=None):
    w, h = w * common.S, h * common.S      # w, h in x1 px; the noise is resolution independent
    n = fbm(w, h, seed, octaves)
    im = Image.new("RGB", (w, h))
    px = im.load()
    r = rng("grain", seed if grain_seed is None else grain_seed)
    for y in range(h):
        for x in range(w):
            c = mix(c0, c1, n[y][x])
            g = r.randint(-grain, grain)
            px[x, y] = (clamp8(c[0] + g), clamp8(c[1] + g), clamp8(c[2] + g))
    return im


# ------------------------------------------------------------------ track bed

BALLAST_M_ACROSS = 4.8
BALLAST_M_ALONG = 2.4
SLEEPERS_PER_TEX = 4
RAIL_GAUGE_M = 1.524
RAIL_HEAD_CENTRES_M = 1.595


def stones(im, seed, count, cols, wrap=True, size=(1.5, 3.2), region=None):
    """Scatter small gravel stones (wrapping) with light top-left and dark bottom-right."""
    w, h = im.size          # already at the current scale
    S = common.S
    d = ImageDraw.Draw(im)
    r = rng("stones", seed)
    for _ in range(count):
        x = r.uniform(0, w)
        y = r.uniform(0, h)
        if region and not region(x, y):
            continue
        s = r.uniform(*size) * S
        base = cols[r.randrange(len(cols))]
        f = r.uniform(0.75, 1.15)
        base = shade(base, f)
        for ox in ((0, -w, w) if wrap else (0,)):
            for oy in ((0, -h, h) if wrap else (0,)):
                X, Y = x + ox, y + oy
                if X < -6 * S or X > w + 6 * S or Y < -6 * S or Y > h + 6 * S:
                    continue
                o = 0.6 * S
                d.ellipse([X - s + o, Y - s * 0.8 + o, X + s + o, Y + s * 0.8 + o], fill=shade(base, 0.5))
                d.ellipse([X - s, Y - s * 0.8, X + s, Y + s * 0.8], fill=base)
                d.ellipse([X - s * 0.6, Y - s * 0.6, X + s * 0.1, Y], fill=mix(base, (235, 235, 230), 0.2))


def ballast():
    S = common.S
    w = h = 256 * S
    ppm = w / BALLAST_M_ACROSS
    im = noise_tex(256, 256, "ballast-base", (78, 74, 70), (128, 122, 114), ((8, 0.6), (32, 0.4)), grain=10)
    stones(im, "ballast", 5200, [(124, 119, 112), (106, 101, 96), (136, 130, 122), (96, 92, 90), (116, 106, 96)])
    px = im.load()
    cx = w / 2.0
    # shoulders darker / dirtier
    for y in range(h):
        for x in range(w):
            dm = abs(x + 0.5 - cx) / ppm
            if dm > 1.9:
                k = min(1.0, (dm - 1.9) / 0.5)
                c = px[x, y]
                px[x, y] = mix(c, (c[0] * 0.75, c[1] * 0.78, c[2] * 0.7), k)
    d = ImageDraw.Draw(im)
    pitch = h / float(SLEEPERS_PER_TEX)
    sl_half = 1.3 * ppm
    sw = 0.32 * ppm
    r = rng("sleepers")
    rails = [cx - RAIL_HEAD_CENTRES_M / 2 * ppm, cx + RAIL_HEAD_CENTRES_M / 2 * ppm]
    for k in range(SLEEPERS_PER_TEX):
        yc = pitch * (k + 0.5)
        y0, y1 = yc - sw / 2, yc + sw / 2
        # shadow, body, top highlight (concrete B97)
        d.rectangle([cx - sl_half + 1 * S, y0 + 1.5 * S, cx + sl_half + 2 * S, y1 + 2.5 * S], fill=(46, 44, 42))
        tone = r.randint(-6, 6)
        body = (150 + tone, 148 + tone, 142 + tone)
        d.rectangle([cx - sl_half, y0, cx + sl_half, y1], fill=body)
        d.rectangle([cx - sl_half, y0, cx + sl_half, y0 + (2 * S - 1)], fill=shade(body, 1.12))
        d.rectangle([cx - sl_half, y1 - (2 * S - 1), cx + sl_half, y1], fill=shade(body, 0.82))
        for rx in rails:
            # rail pad + clips
            d.rectangle([rx - 5 * S, y0 - 0.5 * S, rx + 5 * S, y1 + 0.5 * S], fill=(48, 46, 44))
            for sx in (-7, 4):
                d.rectangle([rx + sx * S, yc - 2.5 * S, rx + (sx + 3) * S, yc + 2.5 * S], fill=(70, 64, 54))
                d.rectangle([rx + sx * S, yc - 2.5 * S, rx + (sx + 3) * S, yc - 1.5 * S], fill=(120, 112, 100))
        # grime between the rails
    for y in range(h):
        for x in range(int(rails[0]) + 6 * S, int(rails[1]) - 5 * S):
            c = px[x, y]
            px[x, y] = shade(c, 0.9)
    return im


def rail_head():
    S = common.S
    im = Image.new("RGB", (32 * S, 64 * S))
    px = im.load()
    r = rng("railhead")
    for y in range(64 * S):
        for x in range(32 * S):
            t = abs(xf(x) - 15.5) / 16.0
            if t < 0.55:
                c = mix((214, 214, 218), (170, 168, 166), t / 0.55)
            else:
                c = mix((150, 140, 128), (96, 76, 60), (t - 0.55) / 0.45)
            g = r.randint(-6, 6)
            px[x, y] = (clamp8(c[0] + g), clamp8(c[1] + g), clamp8(c[2] + g))
    return im


def rail_side():
    S = common.S
    im = Image.new("RGB", (32 * S, 64 * S))
    px = im.load()
    r = rng("railside")
    for y in range(64 * S):
        for xi in range(32 * S):
            x = xf(xi)
            # u across = height of the rail profile: 0..5 head side (steel), 6..24 web (rust), 25..31 foot
            if x < 6:
                c = mix((150, 146, 140), (110, 96, 84), x / 6.0)
            elif x < 25:
                c = (104, 66, 42)
            else:
                c = (80, 52, 36)
            g = r.randint(-8, 8)
            px[xi, y] = (clamp8(c[0] + g), clamp8(c[1] + g * 0.8), clamp8(c[2] + g * 0.6))
    return im


# ------------------------------------------------------------------ ground

def grass():
    im = noise_tex(256, 256, "grass", (52, 78, 30), (118, 128, 52), ((3, 0.45), (8, 0.3), (32, 0.25)), grain=10)
    d = ImageDraw.Draw(im)
    r = rng("grass-blades")
    S = common.S
    W = 256 * S
    for _ in range(2600 * S):     # x2: twice the blades, 1 px wide = the same coverage, finer
        x = r.uniform(0, W)
        y = r.uniform(0, W)
        c = r.choice([(44, 70, 26), (96, 120, 46), (132, 140, 66), (70, 96, 36)])
        for ox in (0, -W, W):
            for oy in (0, -W, W):
                d.line([(x + ox, y + oy), (x + ox + r.uniform(-1, 1) * S, y + oy - r.uniform(1, 3) * S)], fill=c)
    return im


def field():
    im = noise_tex(128, 128, "field", (128, 104, 58), (170, 148, 88), ((2, 0.5), (8, 0.3), (16, 0.2)), grain=8)
    px = im.load()
    S = common.S
    for y in range(128 * S):
        for x in range(128 * S):
            if (x // (4 * S)) % 2 == 0:
                px[x, y] = shade(px[x, y], 0.86)
    return im


def platform_top():
    return noise_tex(128, 128, "asphalt", (62, 62, 64), (92, 92, 94), ((4, 0.5), (16, 0.5)), grain=12)


def platform_edge():
    im = platform_top()
    d = PD(im)
    # u across: 128 px = 3.2 m from the platform edge (u = 0 = track side)
    d.rectangle([0, 0, 11, 127], fill=(176, 174, 166))
    for y in range(0, 128, 40):
        d.line([(0, y), (11, y)], fill=(120, 118, 112))
    d.rectangle([11, 0, 12, 127], fill=(110, 108, 104))
    d.rectangle([14, 0, 29, 127], fill=(222, 222, 214))
    for y in range(2, 128, 6):
        d.rectangle([15, y, 28, y + 2], fill=(196, 196, 188))
    d.rectangle([30, 0, 31, 127], fill=(70, 70, 70))
    return im


def platform_side():
    im = noise_tex(256, 64, "platside", (112, 110, 104), (150, 148, 140), ((4, 0.5), (16, 0.5)), grain=8)
    d = PD(im)
    d.rectangle([0, 0, 255, 6], fill=(176, 174, 166))
    d.rectangle([0, 7, 255, 8], fill=(80, 80, 78))
    for x in range(0, 256, 64):
        d.line([(x, 9), (x, 63)], fill=(84, 82, 78))
    px = im.load()
    S = common.S
    for y in range(44 * S, 64 * S):
        for x in range(256 * S):
            px[x, y] = shade(px[x, y], 1.0 - (xf(y) - 44) / 60.0)
    return im


def tunnel_wall():
    return noise_tex(128, 128, "rock", (70, 66, 64), (128, 118, 112), ((4, 0.5), (8, 0.3), (32, 0.2)), grain=14)


def crossing():
    im = noise_tex(128, 128, "crossing", (52, 52, 54), (70, 70, 72), ((8, 0.5), (32, 0.5)), grain=6)
    d = PD(im)
    for y in range(0, 128, 32):
        d.line([(0, y), (127, y)], fill=(30, 30, 32))
    for x in (0, 63):
        d.line([(x, 0), (x, 127)], fill=(30, 30, 32))
    return im


def road():
    im = noise_tex(128, 128, "road", (64, 64, 66), (88, 88, 90), ((4, 0.5), (16, 0.5)), grain=10)
    d = PD(im)
    d.rectangle([6, 0, 8, 127], fill=(214, 214, 206))
    d.rectangle([119, 0, 121, 127], fill=(214, 214, 206))
    for y in range(0, 128, 32):
        d.rectangle([63, y, 64, y + 15], fill=(214, 214, 206))
    return im


# ------------------------------------------------------------------ sky

def sky():
    S = common.S
    w = h = 256 * S
    im = Image.new("RGB", (w, h))
    px = im.load()
    n = fbm(w, 64 * S, "clouds", ((4, 0.5), (8, 0.3), (16, 0.2)))
    top, mid, hor = (58, 98, 160), (118, 156, 204), (206, 218, 228)
    for yi in range(h):
        y = xf(yi)
        t = y / float(256 - 1)
        base = mix(top, mid, t / 0.6) if t < 0.6 else mix(mid, hor, (t - 0.6) / 0.4)
        for x in range(w):
            c = base
            if 40 < y < 216:
                cv = n[(yi * 64 * S // h) % (64 * S)][x]
                k = max(0.0, (cv - 0.56) / 0.2)
                band = math.sin((y - 40) / 176.0 * math.pi)
                k = min(1.0, k) * band * 0.85
                if k > 0:
                    c = mix(c, (238, 240, 244), k)
            px[x, yi] = c
    return im


# ------------------------------------------------------------------ billboards

def tree_spruce():
    ss = SS(128, 256, s=2)
    r = rng("spruce")
    ss.rect(60, 200, 68, 256, fill=(60, 44, 32, 255))
    layers = 22
    for i in range(layers):
        t = i / float(layers - 1)
        y = 10 + t * 236
        half = 4 + t * 54
        jitter = r.uniform(-3, 3)
        col = mix((22, 50, 30), (38, 72, 40), r.random())
        ss.poly([(64 + jitter * 0.3, y - 20), (64 + half + jitter, y + 8), (64 + half * 0.5, y + 4),
                 (64 - half * 0.5, y + 4), (64 - half + jitter, y + 8)], col + (255,))
        # highlight tips on the left
        ss.poly([(64 - half * 0.2, y - 6), (64 - half + jitter, y + 8), (64 - half * 0.6, y + 5)],
                mix(col, (90, 120, 70), 0.35) + (255,))
    ss.poly([(64, 0), (67, 14), (61, 14)], (30, 60, 36, 255))
    return ss.keyed()


def tree_pine():
    ss = SS(128, 256, s=2)
    r = rng("pine")
    # trunk: grey-brown low, orange high
    ss.poly([(60, 256), (68, 256), (66.5, 80), (61.5, 80)], (92, 70, 52, 255))
    ss.poly([(61.5, 150), (66.5, 150), (66, 70), (62, 70)], (176, 104, 56, 255))
    for i in range(5):
        y = 70 + i * 10
        ss.line([(64, y), (64 + r.choice([-1, 1]) * r.uniform(14, 30), y - r.uniform(6, 14))],
                (120, 80, 50, 255), 2)
    for i in range(46):
        a = r.uniform(0, 2 * math.pi)
        rr = r.uniform(0, 1) ** 0.6
        x = 64 + math.cos(a) * rr * 44
        y = 52 + math.sin(a) * rr * 34 - (1 - rr) * 10
        s = r.uniform(9, 16)
        col = mix((24, 50, 28), (52, 84, 44), r.random())
        ss.circle(x, y, s, fill=col + (255,))
        ss.circle(x - s * 0.3, y - s * 0.35, s * 0.45, fill=mix(col, (96, 124, 70), 0.4) + (255,))
    return ss.keyed()


def tree_birch():
    ss = SS(128, 256, s=2)
    r = rng("birch")
    ss.poly([(61, 256), (67, 256), (66, 60), (63, 60)], (228, 228, 220, 255))
    for i in range(18):
        y = r.uniform(80, 250)
        ss.rect(61 + r.uniform(0, 3), y, 64 + r.uniform(1, 3), y + r.uniform(1.5, 4), fill=(30, 30, 28, 255))
    for i in range(70):
        a = r.uniform(0, 2 * math.pi)
        rr = r.uniform(0, 1) ** 0.7
        x = 64 + math.cos(a) * rr * 44
        y = 92 + math.sin(a) * rr * 74
        s = r.uniform(7, 13)
        col = mix((70, 118, 40), (132, 168, 66), r.random())
        ss.circle(x, y, s, fill=col + (255,))
        ss.circle(x - s * 0.3, y - s * 0.3, s * 0.4, fill=mix(col, (190, 210, 120), 0.35) + (255,))
    return ss.keyed()


def forest_wall():
    """256x64 tree line, wraps horizontally (u)."""
    ss = SS(256, 64, s=2)
    r = rng("forestwall")
    ss.rect(0, 46, 256, 64, fill=(22, 40, 26, 255))
    items = []
    for i in range(46):
        x = r.uniform(0, 256)
        hgt = r.uniform(22, 52)
        wd = r.uniform(7, 13)
        col = mix((18, 38, 24), (40, 66, 40), r.random())
        items.append((x, hgt, wd, col, r.random() < 0.2))
    for x, hgt, wd, col, round_top in items:
        for ox in (0, -256, 256):
            X = x + ox
            if round_top:
                ss.circle(X, 64 - hgt + wd, wd * 1.3, fill=mix(col, (70, 100, 50), 0.4) + (255,))
                ss.rect(X - wd, 64 - hgt + wd, X + wd, 64, fill=mix(col, (70, 100, 50), 0.3) + (255,))
            else:
                ss.poly([(X, 64 - hgt), (X + wd, 64), (X - wd, 64)], col + (255,))
    return ss.keyed()


def cat_mast():
    """32x256 lattice catenary mast (~8 m)."""
    ss = SS(32, 256, s=2)
    col = (118, 124, 128, 255)
    dark = (78, 82, 86, 255)
    ss.rect(5, 0, 9, 256, fill=col)
    ss.rect(23, 0, 27, 256, fill=col)
    ss.rect(8, 0, 9, 256, fill=dark)
    ss.rect(26, 0, 27, 256, fill=dark)
    y = 0
    flip = False
    while y < 256:
        a, b = (7, 25) if flip else (25, 7)
        ss.line([(a, y), (b, y + 18)], col, 1.6)
        ss.line([(7, y), (25, y)], dark, 1.0)
        y += 18
        flip = not flip
    ss.rect(3, 0, 29, 4, fill=dark)
    ss.rect(3, 250, 29, 256, fill=(90, 90, 92, 255))
    return ss.keyed()


def cat_arm():
    """128x32 cantilever: horizontal tube + diagonal brace + insulator + registration arm; mast side at u=0."""
    ss = SS(128, 32, s=2)
    col = (124, 128, 132, 255)
    ss.rect(0, 4, 128, 7, fill=col)
    ss.line([(0, 24), (100, 6)], col, 2.4)
    ss.rect(0, 2, 6, 28, fill=(90, 94, 98, 255))
    for i in range(5):  # insulators (brown)
        ss.circle(10 + i * 3.2, 5.5, 2.4, fill=(120, 64, 40, 255))
    ss.line([(112, 7), (112, 28)], (60, 60, 62, 255), 1.4)   # dropper to the contact wire
    ss.line([(96, 6), (124, 26)], col, 1.4)
    ss.rect(108, 27, 126, 30, fill=(70, 60, 50, 255))
    return ss.keyed()


def wire():
    im = Image.new("RGB", (16 * common.S, 16 * common.S), (54, 46, 40))
    d = PD(im)
    d.rectangle([0, 0, 15, 4], fill=(96, 84, 70))
    d.rectangle([0, 11, 15, 15], fill=(34, 30, 26))
    return im


def pole():
    S = common.S
    im = Image.new("RGB", (16 * S, 128 * S))
    px = im.load()
    prof = [60, 80, 110, 140, 168, 186, 190, 182, 166, 148, 128, 108, 92, 78, 66, 56]
    if S > 1:
        p1 = prof
        prof = []
        for i in range(16 * S):
            t = min(15.0, max(0.0, xf(i)))
            k = min(14, int(t))
            prof.append(int(round(p1[k] + (p1[k + 1] - p1[k]) * (t - k))))
    for y in range(128 * S):
        for x in range(16 * S):
            v = prof[x]
            px[x, y] = (v, v + 2, v + 4)
    return im


def tunnel_mouth():
    ss = SS(256, 256, s=2)
    r = rng("tunnel")
    # rock mass outline
    pts = []
    for i in range(25):
        t = i / 24.0
        x = t * 256
        y = 30 + 26 * math.sin(t * math.pi * 1.0) * -1 + r.uniform(-8, 8) + 26
        pts.append((x, max(4, y)))
    ss.poly([(0, 256)] + pts + [(256, 256)], (104, 96, 92, 255))
    # rock texture blotches
    for i in range(160):
        x = r.uniform(0, 256)
        y = r.uniform(40, 256)
        s = r.uniform(4, 14)
        c = mix((80, 74, 72), (150, 138, 128), r.random())
        ss.circle(x, y, s, fill=c + (255,))
    # concrete portal
    ss.rect(36, 70, 220, 256, fill=(156, 154, 148, 255))
    ss.rect(36, 70, 220, 78, fill=(176, 174, 168, 255))
    for x in range(48, 220, 16):
        ss.line([(x, 78), (x, 256)], (138, 136, 130, 255), 1)
    # opening: arch
    ox0, ox1, oy_spring = 64, 192, 150
    ss.rect(ox0, oy_spring, ox1, 256, fill=(8, 8, 10, 255))
    ss.circle(128, oy_spring, 64, fill=(8, 8, 10, 255))
    ss.d.arc(ss.box(128 - 66, oy_spring - 66, 128 + 66, oy_spring + 66), 180, 360, fill=(120, 118, 112, 255),
             width=6 * common.S)
    # inner fade
    ss.circle(128, oy_spring + 20, 40, fill=(2, 2, 3, 255))
    ss.rect(88, oy_spring + 20, 168, 256, fill=(2, 2, 3, 255))
    # ensure every pixel is opaque from the rock outline down (key only above the rock)
    return ss.keyed()


def girder():
    """256x64 Warren truss side, wraps horizontally."""
    ss = SS(256, 64, s=2)
    col = (78, 94, 86, 255)
    hi = (110, 126, 118, 255)
    ss.rect(0, 2, 256, 9, fill=col)
    ss.rect(0, 2, 256, 4, fill=hi)
    ss.rect(0, 52, 256, 62, fill=col)
    ss.rect(0, 52, 256, 54, fill=hi)
    for k in range(4):
        x0 = k * 64
        ss.line([(x0, 56), (x0 + 32, 6)], col, 4)
        ss.line([(x0 + 32, 6), (x0 + 64, 56)], col, 4)
        ss.line([(x0 + 32, 6), (x0 + 32, 56)], col, 2)
        for rx in (x0 + 4, x0 + 28, x0 + 36, x0 + 60):
            ss.circle(rx, 57, 0.9, fill=hi)
    return ss.keyed()


def noise_wall():
    im = noise_tex(256, 64, "noisewall", (96, 106, 92), (126, 136, 118), ((4, 0.5), (16, 0.5)), grain=6)
    d = PD(im)
    for y in range(4, 64, 8):
        d.line([(0, y), (255, y)], fill=(80, 90, 76))
    for x in range(0, 256, 64):
        d.rectangle([x, 0, x + 3, 63], fill=(70, 74, 78))
    d.rectangle([0, 0, 255, 2], fill=(70, 74, 78))
    return im


def train_side():
    im = Image.new("RGB", (256 * common.S, 64 * common.S), (236, 238, 236))
    d = PD(im)
    d.rectangle([0, 0, 255, 4], fill=(196, 200, 202))
    d.rectangle([0, 14, 255, 30], fill=(36, 44, 54))
    for x in range(8, 256, 32):
        d.line([(x, 14), (x, 30)], fill=(200, 204, 206))
    d.rectangle([0, 34, 255, 39], fill=(0, 150, 72))
    for dx in (40, 180):
        d.rectangle([dx, 10, dx + 30, 54], fill=(214, 216, 214))
        d.rectangle([dx + 2, 12, dx + 14, 52], fill=(170, 176, 180))
        d.rectangle([dx + 16, 12, dx + 28, 52], fill=(170, 176, 180))
        d.rectangle([dx + 3, 16, dx + 13, 30], fill=(40, 48, 58))
        d.rectangle([dx + 17, 16, dx + 27, 30], fill=(40, 48, 58))
    d.rectangle([0, 54, 255, 63], fill=(40, 40, 42))
    return im


def train_front():
    ss = SS(64, 64, s=2)
    ss.rect(0, 0, 64, 64, fill=(236, 238, 236, 255))
    ss.poly([(8, 8), (56, 8), (60, 28), (4, 28)], (30, 38, 48, 255))
    ss.rect(0, 34, 64, 39, fill=(0, 150, 72, 255))
    ss.circle(12, 46, 3, fill=(255, 250, 220, 255))
    ss.circle(52, 46, 3, fill=(255, 250, 220, 255))
    ss.rect(0, 54, 64, 64, fill=(40, 40, 42, 255))
    ss.rect(26, 56, 38, 62, fill=(70, 70, 72, 255))
    return ss.opaque()


def windows(ss, x0, y0, cols, rows, dx, dy, w, h, frame, glass, r):
    for j in range(rows):
        for i in range(cols):
            x = x0 + i * dx
            y = y0 + j * dy
            ss.rect(x - 1, y - 1, x + w + 1, y + h + 1, fill=frame + (255,))
            g = glass if r.random() > 0.12 else mix(glass, (200, 170, 90), 0.6)
            ss.rect(x, y, x + w, y + h, fill=g + (255,))
            ss.rect(x + w / 2.0 - 0.5, y, x + w / 2.0 + 0.5, y + h, fill=frame + (255,))


def bldg_station():
    ss = SS(256, 128, s=2)
    r = rng("station")
    wall = (220, 192, 118)
    ss.poly([(10, 44), (128, 8), (246, 44)], (92, 60, 50, 255))           # roof (gable, dark red-brown)
    ss.rect(4, 40, 252, 48, fill=(110, 72, 58, 255))
    ss.rect(16, 48, 240, 128, fill=wall + (255,))
    for y in range(50, 128, 4):
        ss.line([(16, y), (240, y)], shade(wall, 0.9) + (255,), 0.6)
    ss.rect(16, 48, 20, 128, fill=(240, 236, 226, 255))
    ss.rect(236, 48, 240, 128, fill=(240, 236, 226, 255))
    ss.rect(16, 120, 240, 128, fill=(120, 96, 70, 255))
    windows(ss, 30, 64, 9, 1, 24, 0, 12, 30, (242, 240, 232), (40, 50, 60), r)
    ss.rect(118, 74, 138, 120, fill=(100, 60, 40, 255))                   # door
    ss.rect(60, 12, 70, 30, fill=(140, 70, 52, 255))                      # chimneys
    ss.rect(186, 12, 196, 30, fill=(140, 70, 52, 255))
    return ss.keyed()


def bldg_house():
    ss = SS(128, 128, s=2)
    r = rng("house")
    red = (148, 42, 32)
    ss.poly([(4, 60), (64, 18), (124, 60)], (40, 40, 44, 255))
    ss.rect(14, 58, 114, 128, fill=red + (255,))
    for x in range(16, 114, 4):
        ss.line([(x, 60), (x, 128)], shade(red, 0.85) + (255,), 0.6)
    ss.rect(14, 58, 18, 128, fill=(236, 234, 228, 255))
    ss.rect(110, 58, 114, 128, fill=(236, 234, 228, 255))
    windows(ss, 26, 74, 3, 1, 30, 0, 14, 20, (240, 238, 230), (40, 48, 56), r)
    ss.rect(54, 100, 70, 128, fill=(236, 234, 228, 255))
    ss.rect(56, 102, 68, 128, fill=(90, 70, 50, 255))
    ss.rect(80, 24, 88, 44, fill=(120, 60, 40, 255))
    return ss.keyed()


def bldg_shed():
    ss = SS(128, 128, s=2)
    grey = (150, 154, 156)
    ss.poly([(2, 64), (64, 44), (126, 64)], (96, 98, 102, 255))
    ss.rect(6, 62, 122, 128, fill=grey + (255,))
    for x in range(6, 122, 3):
        ss.line([(x, 62), (x, 128)], shade(grey, 0.86) + (255,), 0.7)
    ss.rect(36, 82, 92, 128, fill=(110, 114, 118, 255))
    for y in range(84, 128, 4):
        ss.line([(36, y), (92, y)], (90, 94, 98, 255), 0.6)
    return ss.keyed()


def bldg_block():
    ss = SS(256, 256, s=2)
    r = rng("block")
    panel = (214, 210, 200)
    top = 36
    ss.rect(8, top, 248, 256, fill=panel + (255,))
    ss.rect(8, top, 248, top + 6, fill=(150, 146, 138, 255))
    floors = 7
    fh = (256 - top - 14) / float(floors)
    for f in range(floors):
        y = top + 10 + f * fh
        ss.line([(8, y - 3), (248, y - 3)], shade(panel, 0.88) + (255,), 0.8)
        windows(ss, 20, y + 2, 9, 1, 25, 0, 13, fh * 0.48, (200, 196, 186), (44, 54, 66), r)
        for bx in (44, 120, 196):  # balconies
            ss.rect(bx - 2, y + fh * 0.55, bx + 22, y + fh - 2, fill=(166, 160, 150, 255))
            ss.rect(bx - 2, y + fh * 0.55, bx + 22, y + fh * 0.62, fill=(190, 184, 172, 255))
    ss.rect(8, 246, 248, 256, fill=(110, 106, 100, 255))
    return ss.keyed()


def bldg_industrial():
    ss = SS(256, 128, s=2)
    ss.rect(4, 40, 252, 128, fill=(132, 134, 136, 255))
    for k in range(6):  # saw-tooth roof
        x = 4 + k * 41.3
        ss.poly([(x, 40), (x + 41.3, 40), (x + 41.3, 22)], (96, 98, 102, 255))
        ss.rect(x + 34, 24, x + 41, 40, fill=(160, 180, 196, 255))
    ss.rect(4, 56, 252, 64, fill=(34, 82, 150, 255))
    for x in (30, 110, 190):
        ss.rect(x, 80, x + 40, 128, fill=(104, 106, 110, 255))
        for y in range(82, 128, 5):
            ss.line([(x, y), (x + 40, y)], (88, 90, 94, 255), 0.6)
    return ss.keyed()


def shelter():
    ss = SS(128, 64, s=2)
    ss.rect(0, 4, 128, 12, fill=(70, 74, 80, 255))
    ss.rect(0, 4, 128, 6, fill=(110, 114, 120, 255))
    for x in (8, 62, 116):
        ss.rect(x, 12, x + 4, 64, fill=(60, 64, 70, 255))
    ss.rect(12, 18, 62, 58, fill=(150, 176, 186, 255))
    ss.rect(14, 20, 60, 56, fill=(120, 150, 164, 255))
    ss.rect(20, 46, 56, 50, fill=(130, 90, 60, 255))  # bench
    return ss.keyed()


# name: (builder, rect, wraps, metres (u x v) or size note)
WORLD = [
    ("BALLAST", ballast, (0, 0, 256, 256), "uv", "4.8 m across x 2.4 m along (4 sleepers, 0.6 m pitch); rail head "
     "centres at u = 0.5 -/+ 0.166 (1.595 m)"),
    ("GRASS", grass, (256, 0, 256, 256), "uv", "8 x 8 m"),
    ("SKY", sky, (512, 0, 256, 256), "u", "sky band: v 0 = zenith side, v 1 = horizon; wrap u around the view"),
    ("PLATFORM_TOP", platform_top, (768, 0, 128, 128), "uv", "asphalt 3.2 x 3.2 m"),
    ("PLATFORM_EDGE", platform_edge, (896, 0, 128, 128), "v", "3.2 m across from the edge (u 0 = track side: kerb, "
     "tactile strip, asphalt), 3.2 m along"),
    ("TUNNEL_WALL", tunnel_wall, (768, 128, 128, 128), "uv", "rock 4 x 4 m"),
    ("CROSSING", crossing, (896, 128, 128, 128), "uv", "level crossing panels 3.2 x 3.2 m"),
    ("TREE_SPRUCE", tree_spruce, (0, 256, 128, 256), "", "billboard ~8 x 16 m (kuusi)"),
    ("TREE_PINE", tree_pine, (128, 256, 128, 256), "", "billboard ~9 x 18 m (manty)"),
    ("TREE_BIRCH", tree_birch, (256, 256, 128, 256), "", "billboard ~7 x 14 m (koivu)"),
    ("CAT_MAST", cat_mast, (384, 256, 32, 256), "", "lattice catenary mast ~0.5 x 8 m"),
    ("POLE", pole, (416, 256, 16, 128), "v", "round sign post 0.08 m wide, stretch"),
    ("WIRE", wire, (416, 384, 16, 16), "uv", "contact / messenger wire colour (thin quads)"),
    ("RAIL_HEAD", rail_head, (448, 256, 32, 64), "v", "rail top: u across the 0.07 m head (shiny band centre), "
     "v along (1 m)"),
    ("RAIL_SIDE", rail_side, (480, 256, 32, 64), "v", "rail side: u 0 = head top edge .. 1 = foot (0.17 m), v along"),
    ("CAT_ARM", cat_arm, (384, 448, 128, 32), "", "cantilever ~3.5 x 0.9 m; u 0 = mast side, wire at u ~0.875"),
    ("TUNNEL_MOUTH", tunnel_mouth, (512, 256, 256, 256), "", "portal ~12 x 12 m, opening 6 m wide, centred, "
     "bottom = rail level"),
    ("FOREST_WALL", forest_wall, (768, 256, 256, 64), "u", "distant tree line ~64 x 16 m per repeat"),
    ("GIRDER", girder, (768, 320, 256, 64), "u", "steel truss side ~16 x 4 m per repeat"),
    ("PLATFORM_SIDE", platform_side, (768, 384, 256, 64), "u", "platform wall face 6.4 x 1.6 m (coping at top)"),
    ("TRAIN_SIDE", train_side, (768, 448, 256, 64), "u", "ghost train car side ~26 x 4.2 m (generic VR livery)"),
    ("BLDG_STATION", bldg_station, (0, 512, 256, 128), "", "wooden station building ~24 x 12 m"),
    ("BLDG_HOUSE", bldg_house, (0, 640, 128, 128), "", "red wooden house ~10 x 10 m"),
    ("BLDG_SHED", bldg_shed, (128, 640, 128, 128), "", "metal shed ~14 x 14 m"),
    ("BLDG_BLOCK", bldg_block, (256, 512, 256, 256), "", "7-storey concrete block ~40 x 40 m"),
    ("TRAIN_FRONT", train_front, (512, 512, 64, 64), "", "ghost train end ~3.2 x 4.2 m"),
    ("NOISE_WALL", noise_wall, (512, 576, 256, 64), "u", "noise barrier 8 x 2 m per repeat"),
    ("ROAD", road, (512, 640, 128, 128), "v", "road across a crossing: u = 6 m width with edge lines, v along"),
    ("FIELD", field, (640, 640, 128, 128), "uv", "field 16 x 16 m"),
    ("BLDG_INDUSTRIAL", bldg_industrial, (768, 512, 256, 128), "", "industrial hall ~40 x 20 m"),
    ("SHELTER", shelter, (768, 640, 128, 64), "", "platform shelter ~8 x 4 m"),
]


def build(state):
    S = common.S
    sheet = Image.new("RGB", (1024 * S, 768 * S), KEY)
    sprites = {}
    for name, fn, rect, wrap, note in WORLD:
        x, y, w, h = rect
        check_in_tile(name, x, y, w, h)
        assert w & (w - 1) == 0 and h & (h - 1) == 0 and x % w == 0 and y % h == 0, name
        im = fn()
        assert im.size == (w * S, h * S), (name, im.size)
        sheet.paste(im, (x * S, y * S))
        sprites[name] = im
        if S == 1:
            save_bmp(im, os.path.join(DATA_TEX, "w_%s.bmp" % name.lower()))
    save_bmp(sheet, os.path.join(out_dir(), "world.bmp"))
    preview_sheet(sheet, "world.png", scale=1)
    state["world"] = sheet
    state["world_sprites"] = sprites

    H = HDR
    H.section("world.bmp  (1024x768) - 3D textures; also as data/tex/w_<name>.bmp",
              """Every rect is power-of-two sized and aligned. WRAP: u / v / uv = made to repeat in that direction (extract
into its own texture; use texture coordinates > 1). Keyed billboards (trees, buildings, mast, girder, tunnel mouth,
forest wall, shelter) have RGB(255,0,255) around them: load keyed (alpha test). SKY is opaque.""")
    for name, fn, rect, wrap, note in WORLD:
        H.rect("ART_WORLD_" + name, rect, "%s%s" % ("WRAP %s; " % wrap if wrap else "", note))
    H.define("ART_BALLAST_M_ACROSS", "%.2ff" % BALLAST_M_ACROSS, "metres covered by u 0..1")
    H.define("ART_BALLAST_M_ALONG", "%.2ff" % BALLAST_M_ALONG, "metres covered by v 0..1 (4 sleepers)")
    H.define("ART_BALLAST_RAIL_U0", "%.4ff" % (0.5 - RAIL_HEAD_CENTRES_M / 2 / BALLAST_M_ACROSS), "left rail head centre")
    H.define("ART_BALLAST_RAIL_U1", "%.4ff" % (0.5 + RAIL_HEAD_CENTRES_M / 2 / BALLAST_M_ACROSS), "right rail head centre")
