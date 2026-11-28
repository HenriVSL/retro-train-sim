"""gen_cab.py - cab desk art: panel.bmp (800x200 desk with the instrument faces baked in), gauges.bmp (faces,
needles, hubs, LEDs, lamps, lever handle, force/voltage segments), jkv.bmp (JKV unit face, red dot-matrix font,
red/amber 7-segment digits). Layout follows docs/research/CAB.md (Sr2 desk, driver right), stylised for 800x600.
"""
import math
from common import (Image, ImageDraw, SS, KEY, TILE, HDR, Packer, rng, mix, shade, clamp8, rgba_to_keyed,
                    paste_keyed, font5x7_rows, FONT5X7, save_bmp, preview_sheet, OUT_DIR,
                    F_DIN_C, F_DIN_A, F_ARIAL_B, F_ARIAL, F_NARROW_B, F_TAHOMA_B)
import os
import common
from common import out_dir, paste_s

# ------------------------------------------------------------------ palette
DESK_TOP = (36, 43, 52)
DESK_BOT = (48, 56, 66)
MODULE = (23, 27, 33)
MOD_HI = (70, 80, 92)
MOD_LO = (12, 14, 17)
LIP = (138, 145, 152)
LABEL = (206, 212, 218)
FACE = (8, 8, 10)
WHITE = (242, 242, 238)
BEZ1 = (62, 64, 69)
BEZ2 = (26, 27, 30)

RED_BG = (16, 4, 4)       # JKV displays background
AMB_BG = (18, 11, 3)      # amber 7-seg window background
DOT_OFF = (32, 7, 6)
DOT_ON = (255, 64, 40)
DOT_ON2 = (205, 32, 20)

# ------------------------------------------------------------------ layout (panel coordinates)
PANEL_W, PANEL_H = 800, 200
SPEEDO_AT = (150, 1)       # face 192x192
SPEEDO_FACE = 192
SPEEDO_C = (96, 96)        # centre inside the face
SPEEDO = dict(v0=0.0, v1=260.0, a0=-135.0, a1=135.0)
SPEEDO_R_YEL = 86          # LED ring radii (yellow = target, outer; red = permitted, inner; RULES B2)
SPEEDO_R_RED = 78
SPEEDO_DIGI = (71, 110, 50, 30)    # digital window inside the face (3 large 7-seg cells at +1,+1)

GAUGE_FACE = 88
MRBP_AT = (444, 4)
BC_AT = (538, 4)
MRBP = dict(v0=0.0, v1=10.0, a0=-135.0, a1=135.0)
BC = dict(v0=0.0, v1=6.0, a0=-135.0, a1=135.0)

FORCE_AT = (348, 16)
FORCE_SZ = (40, 170)
FORCE_ZERO = 85            # y inside the face
FORCE_SEG_X = 18           # x inside the face of the 12-px segments
FORCE_N = 15
FORCE_KN_PER_SEG = 20
FORCE_UP = [80 - 5 * k for k in range(FORCE_N)]     # top y of traction segment k (inside face)
FORCE_DN = [87 + 5 * k for k in range(FORCE_N)]     # top y of brake segment k

VOLT_AT = (392, 16)
VOLT_SZ = (48, 170)
VOLT_C = (-70, 85)         # arc centre inside the face (outside it, on purpose)
VOLT = dict(v0=0.0, v1=30.0, a0=130.0, a1=50.0)
VOLT_R = 100
VOLT_STEP = 1.0

INFO_SCREEN = (12, 14, 128, 80)
INFO_LINE_PITCH = 15
INFO_TEXT_AT = (17, 17)

LEVER_Y0, LEVER_Y1 = 122, 178
LEVER_X = (34, 78, 122)    # AJO (controller), JV (automatic brake valve), VJ (loco brake)
BV_NOTCH = [122, 133, 144, 155, 178]   # RELEASE, RUNNING, LAP, SERVICE start (0 bar), EMERGENCY
BV_SERVICE_END = 170                   # full service (1.5 bar reduction)

LAMP_W, LAMP_H = 44, 20
LAMP_X0, LAMP_PITCH_X = 442, 46
LAMP_Y = (108, 132, 156)
# (id, legend, colour)
LAMPS = [
    ("PK", "PK", "red"), ("VIRR", "VIRR.", "green"), ("EROTUS", "EROTUS", "amber"), ("HATA", "H\xc4T\xc4", "red"),
    ("LUISTO", "LUISTO", "amber"), ("LIUKU", "LIUKU", "amber"), ("HIEKKA", "HIEKKA", "amber"),
    ("TURVA", "TURVA", "amber"),
    ("OVET", "OVET", "red"), ("OVI_V", "OVI V", "amber"), ("OVI_O", "OVI O", "amber"), ("LAHTO", "L\xc4HT\xd6", "green"),
]
LAMP_MEANING = {
    "PK": "main breaker OPEN", "VIRR": "pantograph up", "EROTUS": "neutral section / no line voltage",
    "HATA": "emergency brake active", "LUISTO": "wheel slip (traction)", "LIUKU": "wheel slide (braking)",
    "HIEKKA": "sander on", "TURVA": "vigilance lamp", "OVET": "doors not closed+locked",
    "OVI_V": "left doors released", "OVI_O": "right doors released", "LAHTO": "ready to depart (conductor)",
}
LAMP_COL = {"red": (236, 44, 32), "amber": (255, 150, 24), "green": (52, 214, 84)}

ESTOP_C = (646, 36)
ESTOP_R = 15

JKV_AT = (668, 4)
JKV_SZ = (128, 192)
JKV_TEXT = (16, 20, 96, 96)    # 8 cols x 6 rows of 12x16 cells
JKV_COLS, JKV_ROWS = 8, 6
JKV_CELL = (12, 16)
JKV_SEG = (22, 122, 84, 30)    # 5 large 7-seg cells at +2,+1
JKV_SEG_N = 5

SEG_L = (16, 28)
SEG_S = (10, 16)
SEG_CHARS = "0123456789- "     # cell order in the 7-seg tables (index 10 = minus, 11 = blank/all unlit)


def dial_angle(d, v):
    v = max(min(v, max(d["v0"], d["v1"])), min(d["v0"], d["v1"]))
    return d["a0"] + (v - d["v0"]) * (d["a1"] - d["a0"]) / (d["v1"] - d["v0"])


def ring_pt(cx, cy, r, a):
    t = math.radians(a)
    return (cx + r * math.sin(t), cy - r * math.cos(t))


# ------------------------------------------------------------------ instrument faces

def bezel_disc(ss, cx, cy, r):
    ss.circle(cx, cy, r, fill=BEZ1 + (255,))
    ss.circle(cx, cy - 0.6, r - 1.2, fill=(84, 86, 92, 255))
    ss.circle(cx, cy, r - 2.0, fill=BEZ2 + (255,))
    ss.circle(cx, cy, r - 3.5, fill=FACE + (255,))


def speedo_face():
    ss = SS(SPEEDO_FACE, SPEEDO_FACE)
    cx, cy = SPEEDO_C
    bezel_disc(ss, cx, cy, 95.5)
    # LED sockets every 5 km/h on both rings
    for v in range(0, 261, 5):
        a = dial_angle(SPEEDO, v)
        x, y = ring_pt(cx, cy, SPEEDO_R_YEL, a)
        ss.circle(x, y, 2.3, fill=(40, 34, 18, 255))
        x, y = ring_pt(cx, cy, SPEEDO_R_RED, a)
        ss.circle(x, y, 2.3, fill=(42, 20, 18, 255))
    for v in range(0, 261, 5):
        a = dial_angle(SPEEDO, v)
        if v % 20 == 0:
            r0, wd = 62, 3.0
        elif v % 10 == 0:
            r0, wd = 66, 2.0
        else:
            r0, wd = 69.5, 1.3
        ss.line([ring_pt(cx, cy, 73.5, a), ring_pt(cx, cy, r0, a)], WHITE + (255,), wd)
        if v % 20 == 0:
            x, y = ring_pt(cx, cy, 52.5, a)
            ss.text(x, y + 0.5, str(v), F_DIN_C, 15, WHITE + (255,))
    ss.text(cx, cy - 32, "km/h", F_ARIAL_B, 9, (190, 190, 190, 255))
    # digital window
    x, y, w, h = SPEEDO_DIGI
    ss.rect(x - 1, y - 1, x + w + 1, y + h + 1, fill=(70, 72, 76, 255), radius=2)
    ss.rect(x, y, x + w, y + h, fill=AMB_BG + (255,))
    img = ss.done()
    # ghost digits "888" baked (the code draws cells with the same ghosts over it)
    return img


def small_gauge_face(kind):
    ss = SS(GAUGE_FACE, GAUGE_FACE)
    c = 44
    bezel_disc(ss, c, c, 43.5)
    d = MRBP if kind == "mrbp" else BC
    vmax = int(d["v1"])
    if kind == "mrbp":
        # main reservoir working band 8..10 bar (green), brake pipe normal 5.0 bar (red mark)
        for i in range(0, 41):
            v = 8.0 + 2.0 * i / 40.0
            ss.circle(*ring_pt(c, c, 38.3, dial_angle(d, v)), r=1.3, fill=(40, 170, 70, 255))
        a = dial_angle(d, 5.0)
        p1 = ring_pt(c, c, 39.5, a - 4)
        p2 = ring_pt(c, c, 39.5, a + 4)
        p3 = ring_pt(c, c, 34.5, a)
        ss.poly([p1, p2, p3], (230, 50, 40, 255))
    else:
        # brake cylinder: full service ~3.8 bar region marked amber (guess)
        for i in range(0, 31):
            v = 3.5 + 1.0 * i / 30.0
            ss.circle(*ring_pt(c, c, 38.3, dial_angle(d, v)), r=1.3, fill=(230, 150, 30, 255))
    steps = vmax * 2
    for i in range(steps + 1):
        v = i * 0.5
        a = dial_angle(d, v)
        if i % 2 == 0:
            ss.line([ring_pt(c, c, 36.5, a), ring_pt(c, c, 29.5, a)], WHITE + (255,), 2.0)
        else:
            ss.line([ring_pt(c, c, 36.5, a), ring_pt(c, c, 32.5, a)], WHITE + (255,), 1.2)
    labels = range(0, vmax + 1, 2) if kind == "mrbp" else range(0, vmax + 1)
    for v in labels:
        x, y = ring_pt(c, c, 22.5, dial_angle(d, v))
        ss.text(x, y + 0.5, str(v), F_DIN_C, 12, WHITE + (255,))
    ss.text(c, c + 17, "bar", F_ARIAL_B, 8, (180, 180, 180, 255))
    return ss.done()


def force_face():
    w, h = FORCE_SZ
    ss = SS(w, h)
    ss.rect(0, 0, w, h, fill=(56, 58, 63, 255), radius=3)
    ss.rect(1, 1, w - 1, h - 1, fill=FACE + (255,), radius=2)
    for k in range(FORCE_N):
        ss.rect(FORCE_SEG_X, FORCE_UP[k], FORCE_SEG_X + 12, FORCE_UP[k] + 4, fill=(22, 34, 20, 255))
        ss.rect(FORCE_SEG_X, FORCE_DN[k], FORCE_SEG_X + 12, FORCE_DN[k] + 4, fill=(36, 26, 12, 255))
    ss.rect(FORCE_SEG_X - 2, FORCE_ZERO - 1, FORCE_SEG_X + 14, FORCE_ZERO + 2, fill=(200, 200, 200, 255))
    # scale: every 100 kN = 5 segments
    for i, lab in ((0, "0"), (1, "1"), (2, "2"), (3, "3")):
        for sgn in (1, -1):
            if i == 0 and sgn < 0:
                continue
            if i == 0:
                y = FORCE_ZERO + 0.5
            elif sgn > 0:
                y = FORCE_UP[5 * i - 1] - 0.5
            else:
                y = FORCE_DN[5 * i - 1] + 4.5
            ss.line([(12, y), (16, y)], WHITE + (255,), 1.2)
            ss.text(7, y + 0.5, lab, F_DIN_C, 11, WHITE + (255,))
    ss.text(w - 5, 6, "+", F_ARIAL_B, 8, (120, 200, 110, 255))
    ss.text(w - 5, h - 6, "−", F_ARIAL_B, 8, (230, 160, 60, 255))
    return ss.done()


def volt_face():
    w, h = VOLT_SZ
    ss = SS(w, h)
    ss.rect(0, 0, w, h, fill=(56, 58, 63, 255), radius=3)
    ss.rect(1, 1, w - 1, h - 1, fill=FACE + (255,), radius=2)
    cx, cy = VOLT_C
    for i in range(31):
        x, y = ring_pt(cx, cy, VOLT_R, dial_angle(VOLT, i))
        ss.circle(x, y, 1.7, fill=(18, 44, 22, 255))
    for v in (0, 10, 20, 30):
        a = dial_angle(VOLT, v)
        ss.line([ring_pt(cx, cy, VOLT_R + 4, a), ring_pt(cx, cy, VOLT_R + 7, a)], WHITE + (255,), 1.2)
        x, y = ring_pt(cx, cy, VOLT_R + 13, a)
        ss.text(x, y + 0.5, str(v), F_DIN_C, 11, WHITE + (255,))
    a = dial_angle(VOLT, 25)
    ss.line([ring_pt(cx, cy, VOLT_R + 3, a), ring_pt(cx, cy, VOLT_R + 9, a)], (230, 50, 40, 255), 2.0)
    ss.text(37, 10, "kV", F_ARIAL_B, 8, (180, 180, 180, 255))
    return ss.done()


# ------------------------------------------------------------------ sprites

def needle(w, h, piv, tip_y, tail_y, col, base_w, tip_w):
    ss = SS(w, h)
    px = piv[0]
    ss.poly([(px - tip_w / 2, tip_y), (px + tip_w / 2, tip_y), (px + base_w / 2, piv[1] - 2),
             (px + base_w / 2, tail_y), (px - base_w / 2, tail_y), (px - base_w / 2, piv[1] - 2)], col + (255,))
    return ss.keyed()


SPEEDO_NEEDLE = dict(w=10, h=88, piv=(5, 74))
SMALL_NEEDLE = dict(w=6, h=44, piv=(3, 36))


def hub(d, r):
    ss = SS(d, d)
    c = d / 2.0
    ss.circle(c, c, r, fill=(70, 72, 78, 255))
    ss.circle(c, c, r - 1.0, fill=(28, 28, 32, 255))
    ss.circle(c - r * 0.25, c - r * 0.3, r * 0.35, fill=(70, 70, 76, 255))
    return ss.keyed()


def led(d, core, edge):
    ss = SS(d, d)
    c = d / 2.0
    r = d / 2.0 - 0.2
    ss.circle(c, c, r, fill=edge + (255,))
    ss.circle(c, c, r * 0.72, fill=mix(edge, core, 0.6) + (255,))
    ss.circle(c - r * 0.15, c - r * 0.2, r * 0.38, fill=core + (255,))
    return ss.keyed(100)


def lamp(legend, colour, on):
    ss = SS(LAMP_W, LAMP_H)
    base = LAMP_COL[colour]
    ss.rect(0, 0, LAMP_W, LAMP_H, fill=(10, 10, 12, 255), radius=3)
    if on:
        ss.rect(1.5, 1.5, LAMP_W - 1.5, LAMP_H - 1.5, fill=base + (255,), radius=2)
        ss.rect(4, 3, LAMP_W - 4, LAMP_H / 2, fill=mix(base, (255, 255, 255), 0.35) + (255,), radius=2)
        tc = (24, 14, 8, 255)
    else:
        dark = shade(base, 0.17)
        ss.rect(1.5, 1.5, LAMP_W - 1.5, LAMP_H - 1.5, fill=dark + (255,), radius=2)
        ss.rect(4, 3, LAMP_W - 4, LAMP_H / 2, fill=shade(base, 0.22) + (255,), radius=2)
        tc = shade(base, 0.5) + (255,)
    ss.text(LAMP_W / 2.0, LAMP_H / 2.0 + 0.5, legend, F_NARROW_B, 11, tc)
    return ss.keyed()


def handle_sprite():
    ss = SS(26, 12)
    ss.rect(0, 0, 26, 12, fill=(6, 6, 8, 255), radius=3)
    ss.rect(1, 1, 25, 6, fill=(54, 56, 60, 255), radius=2)
    ss.rect(1, 6, 25, 11, fill=(22, 22, 26, 255), radius=2)
    ss.rect(2, 5.3, 24, 6.7, fill=(240, 240, 240, 255))
    return ss.keyed()


def force_seg(col):
    ss = SS(12, 4)
    ss.rect(0, 0, 12, 4, fill=col + (255,))
    ss.rect(1, 0.6, 11, 1.8, fill=mix(col, (255, 255, 255), 0.45) + (255,))
    return ss.keyed()


def estop_sprite(r):
    d = int(2 * r + 4)
    ss = SS(d, d)
    c = d / 2.0
    ss.circle(c, c + 1.2, r + 1.5, fill=(10, 10, 12, 255))
    ss.circle(c, c, r, fill=(150, 18, 44, 255))
    ss.circle(c - 1, c - 1.5, r - 2.0, fill=(214, 34, 72, 255))
    ss.circle(c - r * 0.35, c - r * 0.4, r * 0.32, fill=(246, 120, 150, 255))
    return ss.keyed()


# ------------------------------------------------------------------ 7-segment + dot-matrix

SEGS = {  # a b c d e f g
    "0": "abcdef", "1": "bc", "2": "abged", "3": "abgcd", "4": "fgbc", "5": "afgcd", "6": "afgedc", "7": "abc",
    "8": "abcdefg", "9": "abcdfg", "-": "g", " ": "",
}


def seg_polys(x0, y0, w, h, t, slant):
    """Segment polygons for a digit box (x0,y0,w,h), thickness t, slant px (top shifted right)."""
    def P(x, y):  # x,y in box coordinates, apply slant
        return (x0 + x + slant * (1.0 - y / h), y0 + y)
    m = h / 2.0
    g = 0.5  # gap
    ht = t / 2.0
    polys = {}

    def hseg(yc):
        return [P(ht + g, yc), P(t + g, yc - ht), P(w - t - g, yc - ht), P(w - ht - g, yc), P(w - t - g, yc + ht),
                P(t + g, yc + ht)]

    def vseg(xc, ya, yb):
        return [P(xc, ya + g), P(xc + ht, ya + ht + g), P(xc + ht, yb - ht - g), P(xc, yb - g), P(xc - ht, yb - ht - g),
                P(xc - ht, ya + ht + g)]
    polys["a"] = hseg(ht)
    polys["g"] = hseg(m)
    polys["d"] = hseg(h - ht)
    polys["f"] = vseg(ht, ht, m)
    polys["b"] = vseg(w - ht, ht, m)
    polys["e"] = vseg(ht, m, h - ht)
    polys["c"] = vseg(w - ht, m, h - ht)
    return polys


def seg_cell(ch, size, colour):
    cw, chh = size
    if colour == "red":
        bg, off, on, core = RED_BG, (31, 7, 6), (255, 46, 28), (255, 150, 120)
    else:
        bg, off, on, core = AMB_BG, (32, 21, 5), (255, 172, 36), (255, 232, 160)
    ss = SS(cw, chh, bg=bg + (255,))
    if cw >= 16:
        box, t, sl = (3, 3, 9.5, 22), 2.6, 1.6
    else:
        box, t, sl = (2, 2, 5.6, 12), 1.7, 1.0
    polys = seg_polys(box[0], box[1], box[2], box[3], t, sl)
    lit = SEGS[ch]
    for s in "abcdefg":
        ss.poly(polys[s], (on if s in lit else off) + (255,))
    for s in lit:  # lighter core
        pts = polys[s]
        cxp = sum(p[0] for p in pts) / len(pts)
        cyp = sum(p[1] for p in pts) / len(pts)
        ss.poly([(cxp + (p[0] - cxp) * 0.45, cyp + (p[1] - cyp) * 0.45) for p in pts], core + (255,))
    return ss.opaque(bg)


DOT_CHARS = sorted(c for c in FONT5X7.keys() if c != " ")


def dot_cell(ch):
    cw, chh = JKV_CELL
    S = common.S
    if S > 1:
        return dot_cell_s(ch, S)
    im = Image.new("RGB", (cw, chh), RED_BG)
    px = im.load()
    rows = font5x7_rows(ch)
    for j in range(7):
        for i in range(5):
            x, y = 1 + 2 * i, 1 + 2 * j
            if rows[j][i]:
                px[x, y] = DOT_ON
                px[x + 1, y] = DOT_ON
                px[x, y + 1] = DOT_ON
                px[x + 1, y + 1] = DOT_ON2
            else:
                px[x, y] = DOT_OFF
                px[x + 1, y] = DOT_OFF
                px[x, y + 1] = DOT_OFF
                px[x + 1, y + 1] = shade(DOT_OFF, 0.8)
    return im


def dot_cell_s(ch, S):
    """Native S x dot-matrix cell: round LED dots (2S px) in the same 2-px x1 grid."""
    cw, chh = JKV_CELL
    ss = SS(cw, chh, bg=RED_BG + (255,))
    rows = font5x7_rows(ch)
    for j in range(7):
        for i in range(5):
            cx, cy = 2.0 + 2 * i, 2.0 + 2 * j
            if rows[j][i]:
                ss.circle(cx, cy, 0.98, fill=DOT_ON2 + (255,))
                ss.circle(cx - 0.12, cy - 0.12, 0.72, fill=DOT_ON + (255,))
                ss.circle(cx - 0.3, cy - 0.3, 0.3, fill=mix(DOT_ON, (255, 220, 200), 0.5) + (255,))
            else:
                ss.circle(cx, cy, 0.9, fill=DOT_OFF + (255,))
    return ss.opaque(RED_BG)


def jkv_face():
    w, h = JKV_SZ
    ss = SS(w, h)
    ss.rect(0, 0, w, h, fill=(52, 54, 58, 255), radius=4)
    ss.rect(1.5, 1.5, w - 1.5, h - 1.5, fill=(16, 16, 18, 255), radius=3)
    ss.text(w / 2.0, 10, "JKV", F_ARIAL_B, 10, (230, 230, 230, 255))
    ss.line([(30, 10), (46, 10)], (120, 120, 124, 255), 1)
    ss.line([(82, 10), (98, 10)], (120, 120, 124, 255), 1)
    x, y, tw, th = JKV_TEXT
    ss.rect(x - 2, y - 2, x + tw + 2, y + th + 2, fill=(40, 40, 44, 255), radius=2)
    ss.rect(x, y, x + tw, y + th, fill=RED_BG + (255,))
    # side keys 6 + 6
    for k in range(6):
        ky = 22 + k * 16
        for kx in (3, 115):
            ss.rect(kx, ky, kx + 10, ky + 10, fill=(90, 14, 14, 255), radius=1.5)
            ss.rect(kx + 1, ky + 1, kx + 9, ky + 7, fill=(196, 34, 30, 255), radius=1.5)
            ss.rect(kx + 2, ky + 2, kx + 7, ky + 4, fill=(232, 96, 86, 255), radius=1)
    x, y, sw, sh = JKV_SEG
    ss.rect(x - 2, y - 2, x + sw + 2, y + sh + 2, fill=(40, 40, 44, 255), radius=2)
    ss.rect(x, y, x + sw, y + sh, fill=RED_BG + (255,))
    ss.text(w / 2.0, y + sh + 6.5, "m", F_ARIAL_B, 7, (150, 150, 150, 255))
    # bottom keys
    labels = ["KUIT", "TIED", "▲", "▼"]
    for i in range(4):
        kx = 14 + i * 26
        ky = 162
        ss.rect(kx, ky, kx + 22, ky + 11, fill=(90, 14, 14, 255), radius=1.5)
        ss.rect(kx + 1, ky + 1, kx + 21, ky + 8, fill=(196, 34, 30, 255), radius=1.5)
        ss.text(kx + 11, ky + 15.5, labels[i] if i < 2 else "", F_ARIAL_B, 6, (170, 170, 170, 255))
    # tiny arrows under keys 3/4
    for i, up in ((2, True), (3, False)):
        cxk = 14 + i * 26 + 11
        yk = 177
        if up:
            ss.poly([(cxk - 3, yk + 2), (cxk + 3, yk + 2), (cxk, yk - 2)], (170, 170, 170, 255))
        else:
            ss.poly([(cxk - 3, yk - 2), (cxk + 3, yk - 2), (cxk, yk + 2)], (170, 170, 170, 255))
    # key switch slot
    ss.rect(44, 182, 84, 189, fill=(70, 70, 74, 255), radius=2)
    ss.rect(46, 184, 82, 187, fill=(8, 8, 8, 255), radius=1)
    img = ss.done()
    # baked unlit dot grid + 7-seg ghosts
    blank = dot_cell(" ")
    for r in range(JKV_ROWS):
        for c in range(JKV_COLS):
            paste_s(img, blank, (JKV_TEXT[0] + c * 12, JKV_TEXT[1] + r * 16))
    ghost = seg_cell(" ", SEG_L, "red")
    for i in range(JKV_SEG_N):
        paste_s(img, ghost, (JKV_SEG[0] + 2 + i * 16, JKV_SEG[1] + 1))
    return img


# ------------------------------------------------------------------ panel

def module(ss, x0, y0, x1, y1, r=3):
    ss.rect(x0 - 1, y0 - 1, x1 + 1, y1 + 1, fill=MOD_LO + (255,), radius=r + 1)
    ss.rect(x0, y0 + 1, x1 + 1, y1 + 1, fill=MOD_HI + (255,), radius=r)
    ss.rect(x0, y0, x1, y1, fill=MODULE + (255,), radius=r)


def screw(ss, x, y):
    ss.circle(x, y, 2.2, fill=(16, 18, 22, 255))
    ss.circle(x, y, 1.6, fill=(98, 104, 112, 255))
    ss.line([(x - 1.2, y - 1.2), (x + 1.2, y + 1.2)], (30, 32, 36, 255), 0.6)


def panel_image(faces):
    ss = SS(PANEL_W, PANEL_H, s=3)
    d = ss.d
    # base gradient
    for y in range(PANEL_H):
        c = mix(DESK_TOP, DESK_BOT, y / float(PANEL_H))
        ss.rect(0, y, PANEL_W, y + 1, fill=c + (255,))
    ss.rect(0, 0, PANEL_W, 3, fill=(10, 12, 15, 255))
    ss.rect(0, 3, PANEL_W, 4, fill=(60, 70, 82, 255))
    # front lip
    ss.rect(0, 193, PANEL_W, 200, fill=LIP + (255,))
    ss.rect(0, 193, PANEL_W, 194, fill=(186, 192, 198, 255))
    ss.rect(0, 199, PANEL_W, 200, fill=(96, 100, 106, 255))
    ss.rect(0, 191, PANEL_W, 193, fill=(24, 28, 34, 255))
    # modules
    module(ss, 6, 8, 146, 100)            # info
    module(ss, 6, 106, 146, 184)          # levers
    module(ss, 146, 2, 346, 188, r=6)   # speedo bezel square
    module(ss, 346, 8, 442, 186)          # force + volt
    module(ss, 442, 2, 630, 102)          # gauges
    module(ss, 438, 104, 630, 182)        # lamps
    module(ss, 632, 8, 662, 182)          # e-stop column
    module(ss, 666, 2, 798, 198 - 12)     # jkv
    # speedo square bezel (black, like the real one)
    ss.rect(148, 2, 344, 189, fill=(10, 10, 12, 255), radius=6)
    ss.rect(149, 3, 343, 188, fill=(20, 21, 24, 255), radius=5)
    # info screen
    x, y, w, h = INFO_SCREEN
    ss.rect(x - 2, y - 2, x + w + 2, y + h + 2, fill=(44, 46, 50, 255), radius=3)
    ss.rect(x, y, x + w, y + h, fill=(6, 8, 10, 255), radius=1)
    ss.rect(x + 1, y + 1, x + w - 1, y + 2, fill=(20, 24, 28, 255))
    # levers: slots
    labels = ("AJO", "JV", "VJ")
    for i, lx in enumerate(LEVER_X):
        ss.text(lx, 113.5, labels[i], F_ARIAL_B, 8, LABEL + (255,))
        ss.rect(lx - 4, LEVER_Y0 - 5, lx + 4, LEVER_Y1 + 5, fill=(4, 4, 6, 255), radius=3)
        ss.rect(lx - 3, LEVER_Y0 - 4, lx + 3, LEVER_Y1 + 4, fill=(14, 14, 16, 255), radius=2)
    # AJO ticks: + top (traction), 0 middle, SJ bottom (electric brake)
    lx = LEVER_X[0]
    for k in range(9):
        y = LEVER_Y0 + (LEVER_Y1 - LEVER_Y0) * k / 8.0
        wl = 5 if k % 4 == 0 else 3
        ss.line([(lx + 8, y), (lx + 8 + wl, y)], LABEL + (255,), 1)
    ss.text(lx - 14, LEVER_Y0, "VETO", F_NARROW_B, 8, (120, 200, 110, 255))
    ss.text(lx - 12, (LEVER_Y0 + LEVER_Y1) / 2.0, "0", F_NARROW_B, 9, LABEL + (255,))
    ss.text(lx - 13, LEVER_Y1, "SJ", F_NARROW_B, 9, (230, 160, 60, 255))
    # JV notches
    lx = LEVER_X[1]
    for y, lab in zip(BV_NOTCH, ("T", "A", "P", "J", "H")):
        ss.line([(lx + 8, y), (lx + 14, y)], LABEL + (255,), 1)
        col = (230, 70, 60, 255) if lab == "H" else LABEL + (255,)
        ss.text(lx - 12, y, lab, F_NARROW_B, 8, col)
    ss.line([(lx + 11, BV_NOTCH[3]), (lx + 11, BV_SERVICE_END)], LABEL + (255,), 1)
    ss.line([(lx + 8, BV_SERVICE_END), (lx + 14, BV_SERVICE_END)], LABEL + (255,), 1)
    # VJ
    lx = LEVER_X[2]
    for k in range(5):
        y = LEVER_Y0 + (LEVER_Y1 - LEVER_Y0) * k / 4.0
        ss.line([(lx - 13, y), (lx - 8, y)], LABEL + (255,), 1)
    ss.text(lx + 12, LEVER_Y0, "0", F_NARROW_B, 9, LABEL + (255,))
    ss.text(lx + 12, LEVER_Y1, "J", F_NARROW_B, 9, LABEL + (255,))
    # labels
    ss.text(FORCE_AT[0] + FORCE_SZ[0] / 2.0, 12, "kN", F_ARIAL_B, 7, LABEL + (255,))
    ss.text(MRBP_AT[0] + 44 - 14, 97, "PS", F_ARIAL_B, 7, LABEL + (255,))
    ss.circle(MRBP_AT[0] + 44 - 4, 97, 2.2, fill=(230, 50, 40, 255))
    ss.text(MRBP_AT[0] + 44 + 9, 97, "JJ", F_ARIAL_B, 7, LABEL + (255,))
    ss.circle(MRBP_AT[0] + 44 + 19, 97, 2.2, fill=(240, 240, 240, 255))
    ss.text(BC_AT[0] + 44, 97, "JS", F_ARIAL_B, 7, LABEL + (255,))
    # e-stop label plate
    ss.rect(634, 56, 660, 66, fill=(196, 28, 36, 255), radius=1)
    ss.text(647, 61.3, "H\xc4T\xc4", F_ARIAL_B, 6, (255, 255, 255, 255))
    # decorative knobs in the e-stop column (wipers / lights), like the real desk
    for ky in (92, 128):
        ss.circle(647, ky, 9, fill=(8, 8, 10, 255))
        ss.circle(647, ky, 7.5, fill=(30, 30, 34, 255))
        ss.line([(647, ky - 6.5), (647, ky - 2)], (230, 230, 230, 255), 1.4)
        d.arc(ss.box(647 - 11, ky - 11, 647 + 11, ky + 11), 200, 340, fill=(200, 200, 200, 255), width=3 * common.S)
    ss.text(647, 108, "PYYH", F_NARROW_B, 7, LABEL + (255,))
    ss.text(647, 144, "VALOT", F_NARROW_B, 7, LABEL + (255,))
    ss.rect(637, 158, 645, 166, fill=(20, 80, 30, 255), radius=1)
    ss.rect(649, 158, 657, 166, fill=(90, 20, 20, 255), radius=1)
    # screws
    for (x, y) in ((10, 12), (142, 12), (10, 96), (142, 96), (10, 110), (142, 110), (10, 180), (142, 180),
                   (350, 12), (438, 12), (350, 182), (438, 182), (446, 6), (626, 6), (636, 12), (658, 12),
                   (636, 178), (658, 178)):
        screw(ss, x, y)
    img = ss.done().convert("RGB")
    # subtle deterministic noise on the desk paint
    r = rng("panel-noise")
    px = img.load()
    for y in range(PANEL_H * common.S):
        for x in range(PANEL_W * common.S):
            n = r.randint(-2, 2)
            if n:
                c = px[x, y]
                px[x, y] = (clamp8(c[0] + n), clamp8(c[1] + n), clamp8(c[2] + n))
    # faces
    def put(im, at):
        at = (at[0] * common.S, at[1] * common.S)
        if im.mode == "RGBA":
            img.paste(im.convert("RGB"), at, im.split()[3].point(lambda v: 255 if v >= 128 else 0))
        else:
            paste_keyed(img, im, at)
    put(faces["speedo"], SPEEDO_AT)
    put(faces["mrbp"], MRBP_AT)
    put(faces["bc"], BC_AT)
    put(faces["force"], FORCE_AT)
    put(faces["volt"], VOLT_AT)
    put(faces["jkv"], JKV_AT)
    # baked ghosts in the speedo digital window
    ghost = seg_cell(" ", SEG_L, "amber")
    for i in range(3):
        paste_s(img, ghost, (SPEEDO_AT[0] + SPEEDO_DIGI[0] + 1 + i * 16, SPEEDO_AT[1] + SPEEDO_DIGI[1] + 1))
    # lamps (off) and the e-stop
    for i, (lid, leg, col) in enumerate(LAMPS):
        put(faces["lamp_off"][i], lamp_pos(i))
    es = faces["estop"]
    put(es, (ESTOP_C[0] - es.size[0] // common.S // 2, ESTOP_C[1] - es.size[1] // common.S // 2))
    return img


def lamp_pos(i):
    return (LAMP_X0 + (i % 4) * LAMP_PITCH_X, LAMP_Y[i // 4])


# ------------------------------------------------------------------ build

def build(state):
    faces = {
        "speedo": speedo_face(), "mrbp": small_gauge_face("mrbp"), "bc": small_gauge_face("bc"),
        "force": force_face(), "volt": volt_face(), "jkv": jkv_face(),
        "lamp_off": [lamp(leg, col, False) for (_, leg, col) in LAMPS],
        "lamp_on": [lamp(leg, col, True) for (_, leg, col) in LAMPS],
        "estop": estop_sprite(ESTOP_R),
    }
    panel = panel_image(faces)
    save_bmp(panel, os.path.join(out_dir(), "panel.bmp"))
    preview_sheet(panel, "panel.png", scale=1, grid=False)
    state["panel"] = panel

    # ---------------- gauges.bmp
    S = common.S
    sheet = Image.new("RGB", (512 * S, 512 * S), KEY)
    rects = {}

    def put(name, im, xy):
        if im.mode == "RGBA":
            im = rgba_to_keyed(im)
        rects[name] = paste_s(sheet, im, xy)
        state.setdefault("sprites", {})[name] = im
    put("speedo_face", faces["speedo"], (0, 0))
    sn = needle(SPEEDO_NEEDLE["w"], SPEEDO_NEEDLE["h"], SPEEDO_NEEDLE["piv"], 2, 86, WHITE, 5.0, 2.0)
    put("speedo_needle", sn, (196, 2))
    put("speedo_hub", hub(22, 10.5), (210, 2))
    put("led_red", led(7, (255, 150, 130), (220, 20, 10)), (210, 28))
    put("led_yellow", led(7, (255, 252, 190), (250, 190, 0)), (220, 28))
    put("led_green", led(4, (200, 255, 190), (40, 220, 60)), (230, 28))
    put("needle_white", needle(6, 44, SMALL_NEEDLE["piv"], 1, 43, WHITE, 3.2, 1.2), (210, 40))
    put("needle_red", needle(6, 44, SMALL_NEEDLE["piv"], 1, 43, (236, 46, 36), 3.2, 1.2), (218, 40))
    put("hub_small", hub(10, 4.6), (228, 40))
    put("handle", handle_sprite(), (210, 90))
    put("seg_traction", force_seg((90, 230, 70)), (210, 106))
    put("seg_brake", force_seg((255, 160, 30)), (226, 106))
    put("estop", faces["estop"], (210, 130))
    put("gauge_mrbp", faces["mrbp"], (256, 0))
    put("gauge_bc", faces["bc"], (384, 0))
    # lamps: 2 per 128 cell across (x 258/304 | 386/432), rows: off 92 | 130 152, on 174 196 218 (A2: no 128 crossing)
    lamp_x = (258, 304, 386, 432)
    lamp_y = (92, 130, 152, 174, 196, 218)
    for i in range(len(LAMPS)):
        put("lamp_off_%d" % i, faces["lamp_off"][i], (lamp_x[i % 4], lamp_y[i // 4]))
        put("lamp_on_%d" % i, faces["lamp_on"][i], (lamp_x[i % 4], lamp_y[3 + i // 4]))
    put("force_face", faces["force"], (0, 256))
    put("volt_face", faces["volt"], (42, 256))
    save_bmp(sheet, os.path.join(out_dir(), "gauges.bmp"))
    preview_sheet(sheet, "gauges.png", scale=2)
    state["gauges"] = sheet
    state["gauges_rects"] = rects

    # ---------------- jkv.bmp
    jsheet = Image.new("RGB", (512 * S, 256 * S), KEY)
    jr = {}
    jr["face"] = paste_s(jsheet, faces["jkv"], (0, 0))
    seg_tables = {}
    for (tname, size, col, x0, y0, per_row) in (("seg_red", SEG_L, "red", 132, 0, 7),
                                                ("seg_amber", SEG_L, "amber", 132, 60, 7),
                                                ("segs_red", SEG_S, "red", 132, 130, 12),
                                                ("segs_amber", SEG_S, "amber", 132, 148, 12)):
        lst = []
        for i, ch in enumerate(SEG_CHARS):
            x = x0 + (i % per_row) * size[0]
            y = y0 + (i // per_row) * (size[1] + 2)
            cell = seg_cell(ch, size, col)
            paste_s(jsheet, cell, (x, y))
            lst.append((x, y, size[0], size[1]))
            state.setdefault("seg_cells", {})[(tname, ch)] = cell
        seg_tables[tname] = lst
    dot = {}
    for i, ch in enumerate(DOT_CHARS):
        x = 256 + (i % 20) // 10 * 128 + 2 + (i % 10) * 12     # 10 cells per 128 cell (A2)
        y = 2 + (i // 20) * 18
        cell = dot_cell(ch)
        paste_s(jsheet, cell, (x, y))
        dot[ord(ch)] = (x, y, 12, 16, 0, 0, 12)
        state.setdefault("dot_cells", {})[ch] = cell
    save_bmp(jsheet, os.path.join(out_dir(), "jkv.bmp"))
    preview_sheet(jsheet, "jkv.png", scale=2)
    state["jkv"] = jsheet
    state["faces"] = faces

    write_header(rects, jr, seg_tables, dot)


def write_header(g, jr, seg_tables, dot):
    H = HDR
    H.section("panel.bmp  (800x200, opaque, no key) - cab desk, drawn at screen (0, 400)",
              """The instrument faces, JKV unit, off-lamps, lever slots and the e-stop are BAKED into the panel. The
code draws only live parts on top: needles + hubs, LED dots, lit lamps, 7-seg cells, dot-matrix cells, text and
lever handles. (The separate face sprites in gauges.bmp / jkv.bmp are optional, e.g. for menus.)
The panel is wider than one tile: draw it with tiles_draw (4 tiles: x 0/256/512/768).
All ART_PANEL_* coordinates are panel pixels (add the panel's screen origin).""")
    H.define("ART_PANEL_W", PANEL_W)
    H.define("ART_PANEL_H", PANEL_H)
    H.define("ART_PANEL_SCREEN_Y", 400, "suggested screen y (3D view above: 800x400)")
    H.raw("\n/* ---- speedometer 0-260 km/h. Needle sprite points UP; rotate about its pivot placed on the dial centre. */\n")
    sx, sy = SPEEDO_AT
    H.raw("static const ArtDial  ART_DIAL_SPEEDO = { %d, %d, %.1ff, %.1ff, %.1ff, %.1ff };  /* centre on panel, v0, v1, a0, a1 */\n"
          % (sx + SPEEDO_C[0], sy + SPEEDO_C[1], SPEEDO["v0"], SPEEDO["v1"], SPEEDO["a0"], SPEEDO["a1"]))
    H.names.add("ART_DIAL_SPEEDO")
    H.define("ART_SPEEDO_LED_R_RED", SPEEDO_R_RED, "radius of the red LED ring (permitted speed, inner)")
    H.define("ART_SPEEDO_LED_R_YELLOW", SPEEDO_R_YEL, "radius of the yellow LED ring (target speed, outer)")
    H.define("ART_SPEEDO_LED_STEP_KMH", 5, "unlit LED sockets are printed every 5 km/h: round the value to it")
    H.rect("ART_PANEL_SPEEDO_FACE", (sx, sy, SPEEDO_FACE, SPEEDO_FACE), "where the face is baked", tile_check=False)
    dx, dy, dw, dh = SPEEDO_DIGI
    H.rect("ART_PANEL_SPEEDO_DIGI", (sx + dx, sy + dy, dw, dh), "digital speed window (amber 7-seg)",
           tile_check=False)
    H.raw("static const ArtPoint ART_PANEL_SPEEDO_DIGI_CELL0 = { %d, %d };  /* top-left of the first ART_JKV_SEG_AMBER cell; 3 cells, pitch ART_SEG_PITCH */\n"
          % (sx + dx + 1, sy + dy + 1))
    H.names.add("ART_PANEL_SPEEDO_DIGI_CELL0")
    H.define("ART_SPEEDO_DIGI_CELLS", 3)

    H.raw("\n/* ---- pressure gauges. MR/BP: two needles (red = main reservoir PS, white = brake pipe JJ). BC: white. */\n")
    for nm, at, d in (("ART_DIAL_MRBP", MRBP_AT, MRBP), ("ART_DIAL_BC", BC_AT, BC)):
        H.raw("static const ArtDial  %s = { %d, %d, %.1ff, %.1ff, %.1ff, %.1ff };  /* bar */\n"
              % (nm, at[0] + 44, at[1] + 44, d["v0"], d["v1"], d["a0"], d["a1"]))
        H.names.add(nm)
    H.raw("\n/* ---- force indicator -300..+300 kN: LED column. Draw ART_GAUGES_SEG_TRACTION at (ART_PANEL_FORCE_SEG_X,\n"
          "   ART_PANEL_FORCE_UP_Y[k]) for k < round(force / 20) when force > 0, ART_GAUGES_SEG_BRAKE at ART_PANEL_FORCE_DN_Y[k]\n"
          "   for k < round(-force / 20) when force < 0 (electric brake). */\n")
    H.define("ART_FORCE_SEGS", FORCE_N, "per side")
    H.define("ART_FORCE_KN_PER_SEG", FORCE_KN_PER_SEG)
    H.define("ART_PANEL_FORCE_SEG_X", FORCE_AT[0] + FORCE_SEG_X)
    H.short_array("ART_PANEL_FORCE_UP_Y", [FORCE_AT[1] + v for v in FORCE_UP])
    H.short_array("ART_PANEL_FORCE_DN_Y", [FORCE_AT[1] + v for v in FORCE_DN])
    H.raw("\n/* ---- line voltage 0-30 kV: green LED arc. For v = 0..30 step ART_VOLT_STEP_KV with v <= voltage, draw\n"
          "   ART_GAUGES_LED_GREEN centred on the ring point (radius ART_VOLT_R) of ART_DIAL_VOLT (centre left of the face). */\n")
    H.raw("static const ArtDial  ART_DIAL_VOLT = { %d, %d, %.1ff, %.1ff, %.1ff, %.1ff };\n"
          % (VOLT_AT[0] + VOLT_C[0], VOLT_AT[1] + VOLT_C[1], VOLT["v0"], VOLT["v1"], VOLT["a0"], VOLT["a1"]))
    H.names.add("ART_DIAL_VOLT")
    H.define("ART_VOLT_R", VOLT_R)
    H.define("ART_VOLT_STEP_KV", "1.0f")

    H.raw("\n/* ---- info display (amber text on black: clock, delay, next stop + distance, reverser). Use ART_FONT_UI tinted\n"
          "   amber (e.g. 0xFFFFB040). Text origin + line pitch: */\n")
    H.rect("ART_PANEL_INFO", INFO_SCREEN, tile_check=False)
    H.raw("static const ArtPoint ART_PANEL_INFO_TEXT = { %d, %d };\n" % INFO_TEXT_AT)
    H.names.add("ART_PANEL_INFO_TEXT")
    H.define("ART_INFO_LINE_PITCH", INFO_LINE_PITCH, "5 lines fit")

    H.raw("\n/* ---- lever position indicators: draw ART_GAUGES_HANDLE centred at (x, y).\n"
          "   AJO (combined controller): y = ART_LEVER_Y_MID - lever * (ART_LEVER_Y1 - ART_LEVER_Y0) / 2  (lever +1 traction top, -1 e-brake bottom)\n"
          "   JV (automatic brake valve): y = ART_PANEL_BV_NOTCH_Y[valve] (RtBrakeValve order); in SERVICE:\n"
          "       y = ART_PANEL_BV_NOTCH_Y[3] + reduction_bar / 1.5 * (ART_PANEL_BV_SERVICE_END_Y - ART_PANEL_BV_NOTCH_Y[3])\n"
          "   VJ (loco brake 0..1): y = ART_LEVER_Y0 + loco_brake * (ART_LEVER_Y1 - ART_LEVER_Y0) */\n")
    H.define("ART_PANEL_LEVER_X_AJO", LEVER_X[0])
    H.define("ART_PANEL_LEVER_X_JV", LEVER_X[1])
    H.define("ART_PANEL_LEVER_X_VJ", LEVER_X[2])
    H.define("ART_LEVER_Y0", LEVER_Y0)
    H.define("ART_LEVER_Y1", LEVER_Y1)
    H.define("ART_LEVER_Y_MID", (LEVER_Y0 + LEVER_Y1) // 2)
    H.short_array("ART_PANEL_BV_NOTCH_Y", BV_NOTCH, "RELEASE, RUNNING, LAP, SERVICE (0 bar), EMERGENCY")
    H.define("ART_PANEL_BV_SERVICE_END_Y", BV_SERVICE_END, "full service, 1.5 bar reduction")

    H.raw("\n/* ---- lamps (off state baked; draw ART_GAUGES_LAMP_ON[i] at ART_PANEL_LAMP_AT[i] when lit) */\n")
    s = "enum ArtLampId {\n"
    for i, (lid, leg, col) in enumerate(LAMPS):
        s += "    ART_LAMP_%-8s = %2d,  /* %-5s %s */\n" % (lid, i, col, LAMP_MEANING[lid])
    s += "    ART_LAMP_COUNT = %d\n};\n" % len(LAMPS)
    H.raw(s)
    H.point_array("ART_PANEL_LAMP_AT", [lamp_pos(i) for i in range(len(LAMPS))], "top-left, %dx%d" % (LAMP_W, LAMP_H))
    H.raw("static const ArtPoint ART_PANEL_ESTOP_C = { %d, %d };  /* red mushroom (baked), radius %d */\n"
          % (ESTOP_C[0], ESTOP_C[1], ESTOP_R))
    H.names.add("ART_PANEL_ESTOP_C")

    H.raw("\n/* ---- JKV unit (baked at ART_PANEL_JKV). Text: 8 cols x 6 rows of ART_JKV_DOT cells (12x16) from\n"
          "   ART_PANEL_JKV_TEXT; draw nothing for spaces (unlit grid is baked). Distance: 5 ART_JKV_SEG_RED cells\n"
          "   from ART_PANEL_JKV_SEG_CELL0, pitch ART_SEG_PITCH, right-aligned; unused cells may stay (ghosts baked). */\n")
    H.rect("ART_PANEL_JKV", JKV_AT + JKV_SZ, tile_check=False)
    H.rect("ART_PANEL_JKV_TEXT", (JKV_AT[0] + JKV_TEXT[0], JKV_AT[1] + JKV_TEXT[1], JKV_TEXT[2], JKV_TEXT[3]),
           tile_check=False)
    H.define("ART_JKV_COLS", JKV_COLS)
    H.define("ART_JKV_ROWS", JKV_ROWS)
    H.define("ART_JKV_CELL_W", JKV_CELL[0])
    H.define("ART_JKV_CELL_H", JKV_CELL[1])
    H.rect("ART_PANEL_JKV_SEG", (JKV_AT[0] + JKV_SEG[0], JKV_AT[1] + JKV_SEG[1], JKV_SEG[2], JKV_SEG[3]),
           tile_check=False)
    H.raw("static const ArtPoint ART_PANEL_JKV_SEG_CELL0 = { %d, %d };\n"
          % (JKV_AT[0] + JKV_SEG[0] + 2, JKV_AT[1] + JKV_SEG[1] + 1))
    H.names.add("ART_PANEL_JKV_SEG_CELL0")
    H.define("ART_JKV_SEG_CELLS", JKV_SEG_N)

    H.section("gauges.bmp  (512x512, keyed) - needles, hubs, LEDs, lamps, handle, faces",
              """Needles point UP in the sprite; ArtNeedle.px/py = pivot inside the sprite (put it on the dial centre).
LED sprites are drawn centred on the computed point. Hubs are drawn centred on the dial centre AFTER the needles.""")
    H.raw("static const ArtNeedle ART_GAUGES_SPEEDO_NEEDLE = { { %d, %d, %d, %d }, %d, %d };\n"
          % (g["speedo_needle"] + SPEEDO_NEEDLE["piv"]))
    H.raw("static const ArtNeedle ART_GAUGES_NEEDLE_WHITE  = { { %d, %d, %d, %d }, %d, %d };  /* BP (JJ) and BC */\n"
          % (g["needle_white"] + SMALL_NEEDLE["piv"]))
    H.raw("static const ArtNeedle ART_GAUGES_NEEDLE_RED    = { { %d, %d, %d, %d }, %d, %d };  /* MR (PS) */\n"
          % (g["needle_red"] + SMALL_NEEDLE["piv"]))
    H.names.update(["ART_GAUGES_SPEEDO_NEEDLE", "ART_GAUGES_NEEDLE_WHITE", "ART_GAUGES_NEEDLE_RED"])
    for nm, k, c in (("ART_GAUGES_SPEEDO_HUB", "speedo_hub", "centre on the speedo centre"),
                     ("ART_GAUGES_HUB_SMALL", "hub_small", None),
                     ("ART_GAUGES_LED_RED", "led_red", "permitted speed"),
                     ("ART_GAUGES_LED_YELLOW", "led_yellow", "target speed"),
                     ("ART_GAUGES_LED_GREEN", "led_green", "line voltage arc"),
                     ("ART_GAUGES_HANDLE", "handle", "lever position marker, centred"),
                     ("ART_GAUGES_SEG_TRACTION", "seg_traction", None),
                     ("ART_GAUGES_SEG_BRAKE", "seg_brake", None),
                     ("ART_GAUGES_ESTOP", "estop", None),
                     ("ART_GAUGES_SPEEDO_FACE", "speedo_face", None),
                     ("ART_GAUGES_FACE_MRBP", "gauge_mrbp", None),
                     ("ART_GAUGES_FACE_BC", "gauge_bc", None),
                     ("ART_GAUGES_FACE_FORCE", "force_face", None),
                     ("ART_GAUGES_FACE_VOLT", "volt_face", None)):
        H.rect(nm, g[k], c)
    H.rect_array("ART_GAUGES_LAMP_OFF", [g["lamp_off_%d" % i] for i in range(len(LAMPS))], "index = ArtLampId")
    H.rect_array("ART_GAUGES_LAMP_ON", [g["lamp_on_%d" % i] for i in range(len(LAMPS))], "index = ArtLampId")

    H.section("jkv.bmp  (512x256) - JKV face, 7-segment cells (opaque, background = display colour), dot-matrix font",
              """7-seg tables are indexed 0-9 = digits, 10 = minus, 11 = blank (all segments unlit).
Large cells 16x28 (pitch 16), small cells 10x16 (pitch 10). Red cells sit on the JKV windows, amber on the speedo window.
Dot-matrix: ART_JKV_DOT[(unsigned char)c] (uppercase A-Z, ÄÖÅ, 0-9, . - : / + % = ? ! < > ( ) , * #), w == 0 = none;
fixed 12x16 cells, advance 12.""")
    H.rect("ART_JKV_FACE", jr["face"])
    H.define("ART_SEG_PITCH", SEG_L[0])
    H.define("ART_SEGS_PITCH", SEG_S[0])
    H.define("ART_SEG_MINUS", 10)
    H.define("ART_SEG_BLANK", 11)
    H.rect_array("ART_JKV_SEG_RED", seg_tables["seg_red"], "large 16x28")
    H.rect_array("ART_JKV_SEG_AMBER", seg_tables["seg_amber"], "large 16x28")
    H.rect_array("ART_JKV_SEGS_RED", seg_tables["segs_red"], "small 10x16")
    H.rect_array("ART_JKV_SEGS_AMBER", seg_tables["segs_amber"], "small 10x16")
    H.glyph_table("ART_JKV_DOT", dot, "x, y, w, h, ox, oy, adv")
