"""gen_sm5.py - task A4: the Sm5 (Stadler FLIRT, HSL) cab desk: panel_sm5.bmp (800x200, opaque, instruments baked)
and sm5.bmp (512x128, keyed: Sm5 lamp buttons off/on, edgewise-meter pointer, bar fills).

Layout after the Commons photos "Sm5 ohjaamo.JPG" (2012) and "Sm5 ohjaamo vuonna 2023.jpg" (see ART_NOTES.md, Sm5
section): left to right on the upper desk panel the JKV unit (red LED text display, keys both sides), a column of 4
lit push-buttons, the analogue speedometer (0-260 km/h, black face), 4 more buttons, two round pressure gauges over
two edgewise meters (line voltage, %), the colour TFT display on the right. Stylised for 800x600 like the Sr2 desk.

Re-use contract for the front end: the speedometer has the SAME geometry as the Sr2 one (face 192, centre 96/96,
LED rings 78/86, digital window, needle + hub + LED sprites of gauges.bmp), the round gauges the same as the Sr2 small
gauges (needles of gauges.bmp), the JKV unit the same text grid / 7-seg window offsets as ART_PANEL_JKV.
"""
import math
import os
from common import (Image, SS, KEY, HDR, rng, mix, shade, clamp8, rgba_to_keyed, paste_keyed, save_bmp,
                    preview_sheet, paste_s, out_dir, F_DIN_C, F_ARIAL_B, F_ARIAL, F_NARROW_B, F_TAHOMA_B)
import common
import gen_cab as C

# ------------------------------------------------------------------ palette (photo: anthracite desk, light hood)
DESK_TOP = (66, 70, 77)
DESK_BOT = (57, 61, 67)
HOOD = (172, 175, 178)
INSET = (40, 43, 48)
INSET_HI = (88, 93, 100)
INSET_LO = (24, 26, 30)
LABEL = (214, 218, 222)
HOUSING = (20, 20, 22)

TFT_BG = (206, 211, 216)      # screen background (photo: light grey)
TFT_BOX = (230, 233, 236)
TFT_LINE = (150, 156, 164)
TFT_TEXT = (40, 48, 60)
TFT_BLUE = (104, 196, 228)    # photo: light blue bar fills
TFT_BRAKE = (240, 150, 52)    # guess: brake side colour
TFT_INFO_BG = (16, 22, 32)    # our dark text panel: the Sr2 amber info text works unchanged

# ------------------------------------------------------------------ layout (panel coordinates)
PANEL_W, PANEL_H = 800, 200

JKV_AT = (5, 4)                       # 128x192, same internal offsets as the Sr2 JKV face (C.JKV_TEXT, C.JKV_SEG)
LCOL_X = 137                          # left lamp column (4 buttons)
SPEEDO_AT = (173, 4)                  # face 192x192, same geometry as C.SPEEDO_*
RCOL_X = 367                          # right lamp column
BC_AT = (406, 6)                      # 88 faces (photo: left = brake cylinder 0-6 bar, right = 2 needles)
MRBP_AT = (498, 6)
BC = dict(v0=0.0, v1=6.0, a0=-135.0, a1=135.0)
MRBP = dict(v0=0.0, v1=12.0, a0=-135.0, a1=135.0)

EDGE_W, EDGE_H = 36, 92
KV_AT = (406, 101)                     # edgewise meters (photo: "V" line voltage, "%" traction/brake)
PCT_AT = (446, 101)
EDGE_SCALE_TOP, EDGE_SCALE_BOT = 16, 82      # y of the scale ends inside the meter face
EDGE_PTR_X = 24                              # pointer centre x inside the face
KV_MAX = 30.0

LAMP_W, LAMP_H = 34, 24
COL_Y = (18, 62, 106, 150)
GRID_X = (488, 526)
GRID_Y = (102, 132, 162)

TFT_AT = (590, 4)
TFT_SZ = (206, 192)
SCREEN = (598, 25, 190, 146)          # panel coords
BAR = (617, 52, 14, 96)               # +100 % at the top, -100 % at the bottom, zero = y + h/2
INFO = (639, 40, 147, 108)            # info box
INFO_TEXT_AT = (643, 42)
INFO_LINES = 7

# (id, legend, colour, where) - index 0..11 = enum ArtLampId (gen_cab.LAMPS order), 12 EP, 13 JKV
SM5_LAMPS = [
    ("PK", "PK", "red", ("R", 1)), ("VIRR", "VIRR.", "green", ("G", 0)), ("EROTUS", "EROTUS", "amber", ("G", 1)),
    ("HATA", "H\xc4T\xc4", "red", ("L", 2)), ("LUISTO", "LUISTO", "amber", ("G", 2)),
    ("LIUKU", "LIUKU", "amber", ("G", 3)), ("HIEKKA", "HIEKKA", "amber", ("G", 4)), ("TURVA", "TURVA", "red", ("L", 1)),
    ("OVET", "OVET", "red", ("R", 2)), ("OVI_V", "V", "yellow", ("L", 3)), ("OVI_O", "O", "yellow", ("R", 3)),
    ("LAHTO", "L\xc4HT\xd6", "green", ("G", 5)), ("EP", "EP", "orange", ("R", 0)), ("JKV", "JKV", "red", ("L", 0)),
]
LAMP_RGB = {"red": (238, 46, 34), "amber": (255, 156, 26), "green": (56, 216, 88), "yellow": (255, 214, 30),
            "orange": (255, 118, 24)}


def lamp_pos(i):
    where, k = SM5_LAMPS[i][3]
    if where == "L":
        return (LCOL_X, COL_Y[k])
    if where == "R":
        return (RCOL_X, COL_Y[k])
    return (GRID_X[k % 2], GRID_Y[k // 2])


# ------------------------------------------------------------------ faces

def speedo_face():
    """EKE-style dial: black face, thin white ticks every 5 km/h, numbers every 20 (0 at lower left .. 260 lower
    right), "km/h" under the top. Same geometry as the Sr2 face so needle/LED code and sprites are shared."""
    ss = SS(C.SPEEDO_FACE, C.SPEEDO_FACE)
    cx, cy = C.SPEEDO_C
    ss.circle(cx, cy, 95.5, fill=(30, 31, 34, 255))
    ss.circle(cx, cy, 94.0, fill=(12, 12, 14, 255))
    ss.circle(cx, cy, 92.5, fill=(6, 6, 8, 255))
    # unlit LED sockets (JKV rings, our addition on this dial)
    for v in range(0, 261, 5):
        a = C.dial_angle(C.SPEEDO, v)
        x, y = C.ring_pt(cx, cy, C.SPEEDO_R_YEL, a)
        ss.circle(x, y, 2.2, fill=(36, 31, 16, 255))
        x, y = C.ring_pt(cx, cy, C.SPEEDO_R_RED, a)
        ss.circle(x, y, 2.2, fill=(38, 18, 16, 255))
    for v in range(0, 261, 5):
        a = C.dial_angle(C.SPEEDO, v)
        if v % 20 == 0:
            r0, wd = 63, 2.4
        elif v % 10 == 0:
            r0, wd = 66.5, 1.7
        else:
            r0, wd = 69.5, 1.2
        ss.line([C.ring_pt(cx, cy, 73.5, a), C.ring_pt(cx, cy, r0, a)], C.WHITE + (255,), wd)
        if v % 20 == 0:
            x, y = C.ring_pt(cx, cy, 52.5, a)
            ss.text(x, y + 0.5, str(v), F_ARIAL, 10.5, C.WHITE + (255,))
    # Sm5 top speed 160 km/h: small red mark outside the ticks (our addition)
    a = C.dial_angle(C.SPEEDO, 160)
    ss.poly([C.ring_pt(cx, cy, 75.0, a - 1.6), C.ring_pt(cx, cy, 75.0, a + 1.6), C.ring_pt(cx, cy, 71.0, a)],
            (230, 50, 40, 255))
    ss.text(cx, cy - 33, "km/h", F_ARIAL, 10, (200, 200, 200, 255))
    x, y, w, h = C.SPEEDO_DIGI
    ss.rect(x - 1, y - 1, x + w + 1, y + h + 1, fill=(58, 60, 64, 255), radius=2)
    ss.rect(x, y, x + w, y + h, fill=C.AMB_BG + (255,))
    return ss.done()


def small_gauge_face(kind):
    ss = SS(C.GAUGE_FACE, C.GAUGE_FACE)
    c = 44
    ss.circle(c, c, 43.5, fill=(18, 18, 20, 255))
    ss.circle(c, c, 42.0, fill=(70, 72, 78, 255))
    ss.circle(c, c, 40.6, fill=(10, 10, 12, 255))
    d = MRBP if kind == "mrbp" else BC
    vmax = int(d["v1"])
    if kind == "mrbp":
        for i in range(0, 41):      # main reservoir working band 8.5..10 bar (guess)
            v = 8.5 + 1.5 * i / 40.0
            ss.circle(*C.ring_pt(c, c, 38.0, C.dial_angle(d, v)), r=1.2, fill=(40, 170, 70, 255))
        a = C.dial_angle(d, 5.0)
        ss.poly([C.ring_pt(c, c, 39.3, a - 4), C.ring_pt(c, c, 39.3, a + 4), C.ring_pt(c, c, 34.5, a)],
                (230, 50, 40, 255))
    else:
        for i in range(0, 31):      # EP full service ~3.6..4.0 bar (guess)
            v = 3.6 + 0.4 * i / 30.0
            ss.circle(*C.ring_pt(c, c, 38.0, C.dial_angle(d, v)), r=1.2, fill=(230, 150, 30, 255))
    sub = 2 if kind == "bc" else 1          # half-bar ticks on BC, 1-bar ticks on MR/BP
    for i in range(vmax * sub + 1):
        v = i / float(sub)
        a = C.dial_angle(d, v)
        major = (i % sub == 0) if kind == "bc" else (i % 2 == 0)
        if major:
            ss.line([C.ring_pt(c, c, 36.5, a), C.ring_pt(c, c, 29.5, a)], C.WHITE + (255,), 1.8)
        else:
            ss.line([C.ring_pt(c, c, 36.5, a), C.ring_pt(c, c, 32.5, a)], C.WHITE + (255,), 1.1)
    for v in range(0, vmax + 1, 2):
        x, y = C.ring_pt(c, c, 22.5, C.dial_angle(d, v))
        ss.text(x, y + 0.5, str(v), F_ARIAL, 10, C.WHITE + (255,))
    ss.text(c, c - 12, "bar", F_ARIAL, 7, (170, 170, 170, 255))
    if kind == "bc":
        ss.text(c, c + 29, "JS", F_ARIAL_B, 8, (220, 220, 220, 255))
    else:
        ss.text(c - 8, c + 29, "PS", F_ARIAL_B, 8, (240, 70, 56, 255))
        ss.text(c + 9, c + 29, "JJ", F_ARIAL_B, 8, (235, 235, 235, 255))
    return ss.done()


def edgewise_face(kind):
    """Edgewise meter (photo: black frame, white scale on the left, colour band, light window for the yellow
    pointer). kind 'kv' 0..30 (green band 22..28) or 'pct' +100 (top) .. -100 (bottom), green upper / red lower."""
    w, h = EDGE_W, EDGE_H
    ss = SS(w, h)
    ss.rect(0, 0, w, h, fill=(8, 8, 10, 255), radius=3)
    ss.rect(2, 2, w - 2, h - 2, fill=(22, 23, 26, 255), radius=2)
    ss.rect(17, 6, w - 4, h - 6, fill=(196, 198, 194, 255), radius=1)     # pointer window (light)
    ss.rect(17, 6, 19, h - 6, fill=(120, 122, 120, 255))
    t, b = EDGE_SCALE_TOP, EDGE_SCALE_BOT
    if kind == "kv":
        def yv(v):
            return b - (b - t) * v / KV_MAX
        ss.rect(19, yv(28), 22, yv(22), fill=(46, 170, 70, 255))
        ss.rect(19, yv(25.3), 22, yv(24.7), fill=(220, 40, 30, 255))
        for v in range(0, 31, 2):
            y = yv(v)
            wl = 5 if v % 10 == 0 else 3
            ss.line([(16 - wl, y), (16, y)], C.WHITE + (255,), 1.1 if v % 10 else 1.5)
        for v in (0, 10, 20, 30):
            ss.text(7, yv(v) + 0.3, str(v), F_ARIAL, 8, C.WHITE + (255,))
        ss.text(28, 10.5, "kV", F_ARIAL_B, 6.5, (40, 40, 40, 255))
    else:
        mid = (t + b) / 2.0

        def yv(v):
            return mid - (b - t) / 2.0 * v / 100.0
        ss.rect(19, yv(100), 22, yv(0), fill=(46, 170, 70, 255))
        ss.rect(19, yv(0), 22, yv(-100), fill=(206, 50, 70, 255))
        for v in range(-100, 101, 10):
            y = yv(v)
            wl = 5 if v % 50 == 0 else 3
            ss.line([(16 - wl, y), (16, y)], C.WHITE + (255,), 1.5 if v % 50 == 0 else 1.0)
        for v, lab in ((100, "100"), (50, "50"), (0, "0"), (-50, "50"), (-100, "100")):
            ss.text(6.5 if len(lab) == 3 else 7.5, yv(v) + 0.3, lab, F_NARROW_B, 7, C.WHITE + (255,))
        ss.text(28, 10.5, "%", F_ARIAL_B, 6.5, (40, 40, 40, 255))
    return ss.done()


def jkv_face():
    """JKV unit, EKE-TDR-like: black housing, ONE tall red LED display holding the 8x6 text grid and the 5-digit
    distance (same offsets as the Sr2 face, so the front end's JKV drawing works with a different origin), 8 dark red
    keys on each side, a key row at the bottom."""
    w, h = C.JKV_SZ
    ss = SS(w, h)
    ss.rect(0, 0, w, h, fill=(44, 46, 50, 255), radius=4)
    ss.rect(1.5, 1.5, w - 1.5, h - 1.5, fill=HOUSING + (255,), radius=3)
    ss.text(w / 2.0, 9.5, "JKV", F_TAHOMA_B, 9, (196, 198, 202, 255))
    tx, ty, tw, th = C.JKV_TEXT
    sx, sy, sw, sh = C.JKV_SEG
    ss.rect(tx - 3, ty - 3, tx + tw + 3, sy + sh + 3, fill=(46, 30, 30, 255), radius=2)
    ss.rect(tx - 2, ty - 2, tx + tw + 2, sy + sh + 2, fill=C.RED_BG + (255,), radius=1)
    # thin separator between text grid and the distance line (photo: rows separated by spacing only)
    ss.line([(tx + 4, ty + th + 6), (tx + tw - 4, ty + th + 6)], (60, 14, 12, 255), 0.8)
    for k in range(8):
        ky = 21 + k * 15.5
        for kx in (3, 115):
            ss.rect(kx, ky, kx + 10, ky + 10, fill=(70, 10, 10, 255), radius=1.5)
            ss.rect(kx + 1, ky + 1, kx + 9, ky + 8, fill=(150, 26, 24, 255), radius=1.5)
            ss.rect(kx + 2, ky + 2, kx + 7, ky + 4, fill=(196, 70, 60, 255), radius=1)
    for i in range(5):
        kx = 12 + i * 21
        ky = 165
        ss.rect(kx, ky, kx + 17, ky + 10, fill=(70, 10, 10, 255), radius=1.5)
        ss.rect(kx + 1, ky + 1, kx + 16, ky + 8, fill=(150, 26, 24, 255), radius=1.5)
    for i, lab in enumerate(("KUIT", "TIED", "", "", "")):
        if lab:
            ss.text(12 + i * 21 + 8.5, 181, lab, F_ARIAL_B, 5.5, (160, 160, 160, 255))
    ss.circle(110, 182, 3.2, fill=(60, 60, 64, 255))
    ss.circle(110, 182, 1.8, fill=(10, 10, 10, 255))
    img = ss.done()
    blank = C.dot_cell(" ")
    for r in range(C.JKV_ROWS):
        for c in range(C.JKV_COLS):
            paste_s(img, blank, (tx + c * 12, ty + r * 16))
    ghost = C.seg_cell(" ", C.SEG_L, "red")
    for i in range(C.JKV_SEG_N):
        paste_s(img, ghost, (sx + 2 + i * 16, sy + 1))
    return img


# ------------------------------------------------------------------ sprites

def lamp(i, on):
    lid, legend, colour, _ = SM5_LAMPS[i]
    base = LAMP_RGB[colour]
    ss = SS(LAMP_W, LAMP_H)
    ss.rect(0, 0, LAMP_W, LAMP_H, fill=(8, 8, 10, 255), radius=2.5)
    ss.rect(1, 1, LAMP_W - 1, LAMP_H - 1, fill=(46, 48, 52, 255), radius=2)
    if on:
        lens, hi = base, mix(base, (255, 255, 255), 0.4)
        tc = (30, 16, 8, 255)
    else:
        lens, hi = shade(base, 0.2), shade(base, 0.27)
        tc = shade(base, 0.55) + (255,)
    ss.rect(3, 3, LAMP_W - 3, LAMP_H - 3, fill=lens + (255,), radius=1.5)
    ss.rect(5, 4.5, LAMP_W - 5, LAMP_H / 2.0, fill=hi + (255,), radius=1.5)
    if lid in ("OVI_V", "OVI_O"):
        # photo: yellow door buttons with an arrow + bar symbol; we add the side letter (V = vasen, O = oikea)
        cy = LAMP_H / 2.0
        if lid == "OVI_V":
            ss.poly([(7, cy), (14, cy - 5.5), (14, cy + 5.5)], tc)
            ss.rect(15.5, cy - 5.5, 18, cy + 5.5, fill=tc)
            ss.text(25, cy + 0.5, "V", F_ARIAL_B, 10, tc)
        else:
            ss.poly([(LAMP_W - 7, cy), (LAMP_W - 14, cy - 5.5), (LAMP_W - 14, cy + 5.5)], tc)
            ss.rect(LAMP_W - 18, cy - 5.5, LAMP_W - 15.5, cy + 5.5, fill=tc)
            ss.text(9, cy + 0.5, "O", F_ARIAL_B, 10, tc)
    else:
        px = 10 if len(legend) <= 3 else (9 if len(legend) <= 5 else 8.5)
        ss.text(LAMP_W / 2.0, LAMP_H / 2.0 + 0.5, legend, F_NARROW_B, px, tc)
    return ss.keyed()


POINTER_W, POINTER_H = 18, 5


def pointer_sprite():
    ss = SS(POINTER_W, POINTER_H)
    ss.rect(0, 0, POINTER_W, POINTER_H, fill=(40, 34, 0, 255), radius=1)
    ss.rect(0.8, 0.8, POINTER_W - 0.8, POINTER_H - 0.8, fill=(250, 226, 40, 255), radius=0.8)
    ss.rect(1.5, 1.2, POINTER_W - 1.5, 2.2, fill=(255, 250, 170, 255))
    return ss.keyed()


def fill_sprite(col):
    im = Image.new("RGB", (8 * common.S, 8 * common.S), col)
    return im


# ------------------------------------------------------------------ panel

def inset(ss, x0, y0, x1, y1, r=3):
    ss.rect(x0 - 1, y0 - 1, x1 + 1, y1 + 1, fill=INSET_LO + (255,), radius=r + 1)
    ss.rect(x0, y0 + 1, x1 + 1, y1 + 1, fill=INSET_HI + (255,), radius=r)
    ss.rect(x0, y0, x1, y1, fill=INSET + (255,), radius=r)


def tft(ss):
    x0, y0 = TFT_AT
    w, h = TFT_SZ
    ss.rect(x0 - 1, y0 - 1, x0 + w + 1, y0 + h + 1, fill=(150, 128, 76, 255), radius=5)    # bronze rim (photo)
    ss.rect(x0, y0, x0 + w, y0 + h, fill=(14, 14, 16, 255), radius=4)
    ss.rect(x0 + 1, y0 + 1, x0 + w - 1, y0 + 3, fill=(36, 36, 40, 255), radius=2)
    # top soft keys (decor): white-rimmed square keys with simple icons
    icons = ["oo", "*", "i", "tri", "", "v>0", "v<0"]
    for k, ic in enumerate(icons):
        kx = x0 + 52 + k * 21
        if ic == "tri":
            kx2 = kx + 30
        else:
            kx2 = kx + 17
        if ic == "":
            continue
        ky = y0 + 6
        ss.rect(kx, ky, kx2, ky + 13, fill=(200, 202, 206, 255), radius=2)
        ss.rect(kx + 1.2, ky + 1.2, kx2 - 1.2, ky + 13 - 1.2, fill=(16, 16, 18, 255), radius=1.5)
        cxk, cyk = (kx + kx2) / 2.0, ky + 6.5
        col = (210, 212, 216, 255)
        if ic == "oo":
            ss.circle(cxk - 3, cyk, 2.2, fill=col)
            ss.circle(cxk + 3, cyk, 2.2, outline=col, width=0.8)
        elif ic == "*":
            for a in range(0, 180, 45):
                p = C.ring_pt(cxk, cyk, 3.5, a)
                q = C.ring_pt(cxk, cyk, 3.5, a + 180)
                ss.line([p, q], col, 0.8)
        elif ic == "i":
            ss.text(cxk, cyk + 0.4, "i", F_ARIAL_B, 8, col)
        elif ic == "tri":
            ss.poly([(cxk - 5, cyk + 3.5), (cxk + 5, cyk + 3.5), (cxk, cyk - 4.5)], col)
            ss.poly([(cxk - 3.2, cyk + 2.4), (cxk + 3.2, cyk + 2.4), (cxk, cyk - 2.6)], (16, 16, 18, 255))
        else:
            ss.text(cxk, cyk + 0.4, ic, F_NARROW_B, 6.5, col)
    # screen
    sx, sy, sw, sh = SCREEN
    ss.rect(sx - 2, sy - 2, sx + sw + 2, sy + sh + 2, fill=(54, 56, 60, 255), radius=2)
    ss.rect(sx, sy, sx + sw, sy + sh, fill=TFT_BG + (255,))
    ss.text(sx + sw - 6, sy + 7.5, "P\xe4\xe4kuva", F_ARIAL, 9, TFT_TEXT + (255,), anchor="rm")
    # status chips (decor, like the photo's green boxes top left)
    for k, col in enumerate(((110, 210, 150), (110, 210, 150))):
        ss.rect(sx + 3 + k * 15, sy + 3, sx + 15 + k * 15, sy + 11, fill=col + (255,), radius=1)
    ss.line([(sx, sy + 14), (sx + sw, sy + 14)], TFT_LINE + (255,), 0.8)
    # traction / brake chart (photo: "Veto-/jarruvoima" chart, scale 100 .. -100)
    bx, by, bw, bh = BAR
    ss.rect(sx + 3, sy + 17, bx + bw + 4, sy + 131, fill=TFT_BOX + (255,), outline=TFT_LINE + (255,), width=0.8)
    ss.rect(bx - 1, by - 1, bx + bw + 1, by + bh + 1, fill=(250, 251, 252, 255), outline=TFT_LINE + (255,),
            width=0.8)
    for v in range(-100, 101, 25):
        y = by + bh / 2.0 - v * bh / 200.0
        ss.line([(bx - 4, y), (bx - 1, y)], TFT_TEXT + (255,), 0.9 if v % 50 else 1.2)
        if v % 50 == 0:
            ss.text(bx - 6, y + 0.3, str(abs(v)), F_NARROW_B, 7, TFT_TEXT + (255,), anchor="rm")
    ss.line([(bx - 1, by + bh / 2.0), (bx + bw + 1, by + bh / 2.0)], (90, 96, 104, 255), 1.0)
    ss.text(bx + bw / 2.0, sy + 21.5, "VETO", F_NARROW_B, 6.5, (40, 120, 150, 255))
    ss.text(bx + bw / 2.0, sy + 127, "JARRU", F_NARROW_B, 6.5, (190, 100, 20, 255))
    ss.text(sx + 9, sy + 21.5, "%", F_ARIAL_B, 6.5, TFT_TEXT + (255,))
    # info box
    ix, iy, iw, ih = INFO
    ss.rect(ix, iy, ix + iw, iy + ih, fill=(70, 78, 90, 255), radius=1.5)
    ss.rect(ix + 1, iy + 1, ix + iw - 1, iy + ih - 1, fill=TFT_INFO_BG + (255,), radius=1)
    # soft-key labels along the bottom of the screen (decor; photo: Jarrutesti, Vetovoima, Jarrut, Ilmastointi)
    labels = ["Jarru-\ntesti", "Veto-\nvoima", "Jarrut", "Ovet", "Ilmas-\ntointi"]
    lw = sw / 5.0
    for k, lab in enumerate(labels):
        lx = sx + k * lw
        ss.rect(lx + 1, sy + sh - 14, lx + lw - 1, sy + sh - 1, fill=(222, 225, 228, 255),
                outline=TFT_LINE + (255,), width=0.6)
        parts = lab.split("\n")
        if len(parts) == 1:
            ss.text(lx + lw / 2.0, sy + sh - 7.5, parts[0], F_NARROW_B, 6.5, TFT_TEXT + (255,))
        else:
            ss.text(lx + lw / 2.0, sy + sh - 10.6, parts[0], F_NARROW_B, 5.5, TFT_TEXT + (255,))
            ss.text(lx + lw / 2.0, sy + sh - 4.6, parts[1], F_NARROW_B, 5.5, TFT_TEXT + (255,))
    # number keys 1..0 under the screen (photo)
    for k in range(10):
        kx = x0 + 9 + k * 19.2
        ky = y0 + h - 17
        ss.rect(kx, ky, kx + 15, ky + 13, fill=(210, 212, 216, 255), radius=2)
        ss.rect(kx + 1.2, ky + 1.2, kx + 15 - 1.2, ky + 13 - 1.2, fill=(16, 16, 18, 255), radius=1.5)
        ss.text(kx + 7.5, ky + 6.8, str((k + 1) % 10), F_ARIAL_B, 7, (220, 220, 224, 255))


def panel_image(faces):
    ss = SS(PANEL_W, PANEL_H, s=3)
    for y in range(PANEL_H):
        ss.rect(0, y, PANEL_W, y + 1, fill=mix(DESK_TOP, DESK_BOT, y / float(PANEL_H)) + (255,))
    # light grey hood edge at the top (photo), dark desk edge at the bottom
    ss.rect(0, 0, PANEL_W, 2, fill=HOOD + (255,))
    ss.rect(0, 2, PANEL_W, 3, fill=(110, 113, 116, 255))
    ss.rect(0, 3, PANEL_W, 4, fill=(36, 38, 42, 255))
    ss.rect(0, 196, PANEL_W, 200, fill=(40, 43, 48, 255))
    ss.rect(0, 196, PANEL_W, 197, fill=(96, 100, 106, 255))
    # recessed instrument insets
    inset(ss, 3, 6, 135, 194)                      # JKV
    inset(ss, 171, 5, 367, 195, r=4)               # speedometer square
    ss.rect(172, 6, 366, 194, fill=(10, 10, 12, 255), radius=4)
    ss.rect(173, 7, 365, 193, fill=(18, 19, 22, 255), radius=3)
    inset(ss, 404, 100, 484, 194)                   # edgewise meters
    # gauge rims set into the panel
    for at in (BC_AT, MRBP_AT):
        ss.circle(at[0] + 44, at[1] + 44, 45.5, fill=(26, 28, 32, 255))
    # labels
    # small knobs at the right of the lamp grid (photo: VALO / ÄÄNI knobs under the speedometer)
    for ky, lab in ((116, "VALO"), (164, "\xc4\xc4NI")):
        ss.circle(574, ky, 8, fill=(10, 10, 12, 255))
        ss.circle(574, ky, 6.5, fill=(78, 80, 86, 255))
        ss.circle(574, ky - 0.6, 5.2, fill=(104, 106, 112, 255))
        ss.line([(574, ky - 6), (574, ky - 2)], (20, 20, 22, 255), 1.3)
        ss.text(574, ky + 13, lab, F_NARROW_B, 6.5, LABEL + (255,))
    tft(ss)
    for (x, y) in ((8, 190), (130, 190), (408, 192), (480, 192), (8, 10), (130, 10), (590 - 6, 190),
                   (402, 104), (402, 10), (590 - 6, 10)):
        C.screw(ss, x, y)
    img = ss.done().convert("RGB")
    r = rng("panel-sm5-noise")
    px = img.load()
    S = common.S
    for y in range(4 * S, 196 * S):
        for x in range(PANEL_W * S):
            n = r.randint(-2, 2)
            if n:
                c = px[x, y]
                px[x, y] = (clamp8(c[0] + n), clamp8(c[1] + n), clamp8(c[2] + n))

    def put(im, at):
        at = (at[0] * S, at[1] * S)
        if im.mode == "RGBA":
            img.paste(im.convert("RGB"), at, im.split()[3].point(lambda v: 255 if v >= 128 else 0))
        else:
            paste_keyed(img, im, at)
    put(faces["speedo"], SPEEDO_AT)
    put(faces["bc"], BC_AT)
    put(faces["mrbp"], MRBP_AT)
    put(faces["kv"], KV_AT)
    put(faces["pct"], PCT_AT)
    put(faces["jkv"], JKV_AT)
    ghost = C.seg_cell(" ", C.SEG_L, "amber")
    for i in range(3):
        paste_s(img, ghost, (SPEEDO_AT[0] + C.SPEEDO_DIGI[0] + 1 + i * 16, SPEEDO_AT[1] + C.SPEEDO_DIGI[1] + 1))
    for i in range(len(SM5_LAMPS)):
        put(faces["lamp_off"][i], lamp_pos(i))
    return img


# ------------------------------------------------------------------ build

def build(state):
    faces = {
        "speedo": speedo_face(), "bc": small_gauge_face("bc"), "mrbp": small_gauge_face("mrbp"),
        "kv": edgewise_face("kv"), "pct": edgewise_face("pct"), "jkv": jkv_face(),
        "lamp_off": [lamp(i, False) for i in range(len(SM5_LAMPS))],
        "lamp_on": [lamp(i, True) for i in range(len(SM5_LAMPS))],
    }
    panel = panel_image(faces)
    save_bmp(panel, os.path.join(out_dir(), "panel_sm5.bmp"))
    preview_sheet(panel, "panel_sm5.png", scale=1, grid=False)
    state["panel_sm5"] = panel

    # ---------------- sm5.bmp (512x128): lamps 3 x 4 per 128 cell (off 0-13, on 14-27), pointer + fills in cell 3
    S = common.S
    sheet = Image.new("RGB", (512 * S, 128 * S), KEY)
    rects = {}
    sprites = {}

    def put(name, im, xy):
        if im.mode == "RGBA":
            im = rgba_to_keyed(im)
        rects[name] = paste_s(sheet, im, xy)
        sprites[name] = im
    allsp = [("lamp_off_%d" % i, faces["lamp_off"][i]) for i in range(len(SM5_LAMPS))] + \
            [("lamp_on_%d" % i, faces["lamp_on"][i]) for i in range(len(SM5_LAMPS))]
    for n, (name, im) in enumerate(allsp):
        cell, k = divmod(n, 12)
        put(name, im, (cell * 128 + 4 + (k % 3) * 40, 4 + (k // 3) * 30))
    put("pointer", pointer_sprite(), (388, 4))
    put("fill_traction", fill_sprite(TFT_BLUE), (388, 14))
    put("fill_brake", fill_sprite(TFT_BRAKE), (400, 14))
    save_bmp(sheet, os.path.join(out_dir(), "sm5.bmp"))
    preview_sheet(sheet, "sm5.png", scale=2)
    state["sm5"] = sheet
    state["sm5_rects"] = rects
    state["sm5_sprites"] = sprites
    write_header(rects)


def write_header(g):
    H = HDR
    H.section("panel_sm5.bmp  (800x200, opaque, no key) - Sm5 (Stadler FLIRT) cab desk (task A4), screen (0, 400)",
              """Same use as panel.bmp: instrument faces, JKV unit, off-lamps, scales and the TFT frame are BAKED; the code
draws needles + hubs, LED dots, lit lamps, 7-seg + dot-matrix cells, pointers, bar fills and text on top.
Re-use: the speedometer has the Sr2 geometry (ART_GAUGES_SPEEDO_NEEDLE/_HUB, ART_GAUGES_LED_*, ART_SPEEDO_LED_STEP_KMH,
ART_JKV_SEG_AMBER cells), the round gauges take ART_GAUGES_NEEDLE_WHITE/_RED + _HUB_SMALL, the JKV unit has the Sr2 text grid
and 7-seg offsets relative to its origin (ART_JKV_COLS/ROWS/CELL_*, ART_JKV_DOT, ART_JKV_SEG_RED). x2: 1600x400.
Lit lamps / pointer / fills come from sm5.bmp (ART_SM5_*). All ART_PANEL_SM5_* values are panel pixels.""")
    H.define("ART_PANEL_SM5_W", PANEL_W)
    H.define("ART_PANEL_SM5_H", PANEL_H)
    sx, sy = SPEEDO_AT
    H.raw("\n/* ---- speedometer 0-260 km/h (Sr2 geometry: needle, hub, LED rings, step, digital window cells) */\n")
    H.raw("static const ArtDial  ART_DIAL_SPEEDO_SM5 = { %d, %d, %.1ff, %.1ff, %.1ff, %.1ff };  /* centre on panel, v0, v1, a0, a1 */\n"
          % (sx + C.SPEEDO_C[0], sy + C.SPEEDO_C[1], C.SPEEDO["v0"], C.SPEEDO["v1"], C.SPEEDO["a0"], C.SPEEDO["a1"]))
    H.names.add("ART_DIAL_SPEEDO_SM5")
    H.define("ART_SPEEDO_SM5_LED_R_RED", C.SPEEDO_R_RED, "= ART_SPEEDO_LED_R_RED (permitted, inner)")
    H.define("ART_SPEEDO_SM5_LED_R_YELLOW", C.SPEEDO_R_YEL, "= ART_SPEEDO_LED_R_YELLOW (target, outer)")
    H.rect("ART_PANEL_SM5_SPEEDO_FACE", (sx, sy, C.SPEEDO_FACE, C.SPEEDO_FACE), tile_check=False)
    dx, dy, dw, dh = C.SPEEDO_DIGI
    H.rect("ART_PANEL_SM5_SPEEDO_DIGI", (sx + dx, sy + dy, dw, dh), "amber 7-seg window, 3 cells", tile_check=False)
    H.raw("static const ArtPoint ART_PANEL_SM5_SPEEDO_DIGI_CELL0 = { %d, %d };  /* first ART_JKV_SEG_AMBER cell, pitch ART_SEG_PITCH */\n"
          % (sx + dx + 1, sy + dy + 1))
    H.names.add("ART_PANEL_SM5_SPEEDO_DIGI_CELL0")

    H.raw("\n/* ---- round gauges (Sr2 needles + hubs). BC (left, JS): white needle. MR/BP (right): red = PS, white = JJ. */\n")
    for nm, at, d in (("ART_DIAL_BC_SM5", BC_AT, BC), ("ART_DIAL_MRBP_SM5", MRBP_AT, MRBP)):
        H.raw("static const ArtDial  %s = { %d, %d, %.1ff, %.1ff, %.1ff, %.1ff };  /* bar */\n"
              % (nm, at[0] + 44, at[1] + 44, d["v0"], d["v1"], d["a0"], d["a1"]))
        H.names.add(nm)

    H.raw("\n/* ---- edgewise meters: draw ART_SM5_POINTER centred at (x, y), y linear in the value.\n"
          "   Line voltage:  y = ART_SM5_KV_Y0 + kv / ART_SM5_KV_MAX * (ART_SM5_KV_Y1 - ART_SM5_KV_Y0)   (clamp 0..30)\n"
          "   Controller (combined power/brake lever, -1..+1 = -100..+100 %, the controller position indicator):\n"
          "                  y = ART_SM5_LEVER_Y_ZERO - lever * (ART_SM5_LEVER_Y_ZERO - ART_SM5_LEVER_Y_P100) */\n")
    t, b = EDGE_SCALE_TOP, EDGE_SCALE_BOT
    H.define("ART_PANEL_SM5_KV_X", KV_AT[0] + EDGE_PTR_X)
    H.define("ART_SM5_KV_Y0", KV_AT[1] + b, "y at 0 kV")
    H.define("ART_SM5_KV_Y1", KV_AT[1] + t, "y at ART_SM5_KV_MAX")
    H.define("ART_SM5_KV_MAX", "30.0f")
    H.define("ART_PANEL_SM5_LEVER_X", PCT_AT[0] + EDGE_PTR_X)
    H.define("ART_SM5_LEVER_Y_P100", PCT_AT[1] + t, "lever +1 (full traction)")
    H.define("ART_SM5_LEVER_Y_ZERO", PCT_AT[1] + (t + b) // 2)
    H.define("ART_SM5_LEVER_Y_M100", PCT_AT[1] + b, "lever -1 (full brake demand)")
    H.rect("ART_PANEL_SM5_KV_METER", KV_AT + (EDGE_W, EDGE_H), tile_check=False)
    H.rect("ART_PANEL_SM5_LEVER_METER", PCT_AT + (EDGE_W, EDGE_H), tile_check=False)

    H.raw("\n/* ---- TFT display (light grey screen). Traction / brake bar, -100..+100 % of the maximum force:\n"
          "   p > 0: spr_draw_sized(ART_SM5_FILL_TRACTION, x, zero - p * h / 2, w, p * h / 2)\n"
          "   p < 0: spr_draw_sized(ART_SM5_FILL_BRAKE,    x, zero,             w, -p * h / 2)   with x, w, h of\n"
          "   ART_PANEL_SM5_BAR and zero = ART_PANEL_SM5_BAR_ZERO_Y (suggested: achieved traction, blended brake demand).\n"
          "   Info box (dark panel): ART_FONT_UI tinted like the Sr2 info display (ART_SM5_INFO_TINT, same delay colours), up to\n"
          "   ART_SM5_INFO_LINES lines at ART_INFO_LINE_PITCH from ART_PANEL_SM5_INFO_TEXT. */\n")
    H.rect("ART_PANEL_SM5_TFT", TFT_AT + TFT_SZ, "whole unit incl. keys", tile_check=False)
    H.rect("ART_PANEL_SM5_SCREEN", SCREEN, tile_check=False)
    H.rect("ART_PANEL_SM5_BAR", BAR, "top = +100 %, bottom = -100 %", tile_check=False)
    H.define("ART_PANEL_SM5_BAR_ZERO_Y", BAR[1] + BAR[3] // 2)
    H.rect("ART_PANEL_SM5_INFO", INFO, tile_check=False)
    H.raw("static const ArtPoint ART_PANEL_SM5_INFO_TEXT = { %d, %d };\n" % INFO_TEXT_AT)
    H.names.add("ART_PANEL_SM5_INFO_TEXT")
    H.define("ART_SM5_INFO_LINES", INFO_LINES, "pitch ART_INFO_LINE_PITCH")
    H.define("ART_SM5_INFO_TINT", "0xFFFFB040", "amber like the Sr2 info display (dark panel inside the TFT)")

    H.raw("\n/* ---- lamps (lit push-buttons, off state baked). Indices 0..11 = enum ArtLampId (same meaning as the Sr2),\n"
          "   12 = EP brake active, 13 = JKV (intervention / fault). Draw ART_SM5_LAMP_ON[i] at ART_PANEL_SM5_LAMP_AT[i]. */\n")
    H.raw("enum ArtLampSm5 {\n    ART_LAMP_SM5_EP  = 12,  /* orange EP brake active */\n"
          "    ART_LAMP_SM5_JKV = 13,  /* red    JKV intervention / fault */\n    ART_LAMP_SM5_COUNT = 14\n};\n")
    H.names.update(["ART_LAMP_SM5_EP", "ART_LAMP_SM5_JKV", "ART_LAMP_SM5_COUNT"])
    H.point_array("ART_PANEL_SM5_LAMP_AT", [lamp_pos(i) for i in range(len(SM5_LAMPS))],
                  "top-left, %dx%d" % (LAMP_W, LAMP_H))
    H.define("ART_SM5_LAMP_W", LAMP_W)
    H.define("ART_SM5_LAMP_H", LAMP_H)

    H.raw("\n/* ---- JKV unit (EKE-like housing; grid + 7-seg offsets identical to ART_PANEL_JKV*) */\n")
    H.rect("ART_PANEL_SM5_JKV", JKV_AT + C.JKV_SZ, tile_check=False)
    H.rect("ART_PANEL_SM5_JKV_TEXT", (JKV_AT[0] + C.JKV_TEXT[0], JKV_AT[1] + C.JKV_TEXT[1], C.JKV_TEXT[2],
                                      C.JKV_TEXT[3]), tile_check=False)
    H.rect("ART_PANEL_SM5_JKV_SEG", (JKV_AT[0] + C.JKV_SEG[0], JKV_AT[1] + C.JKV_SEG[1], C.JKV_SEG[2], C.JKV_SEG[3]),
           tile_check=False)
    H.raw("static const ArtPoint ART_PANEL_SM5_JKV_SEG_CELL0 = { %d, %d };\n"
          % (JKV_AT[0] + C.JKV_SEG[0] + 2, JKV_AT[1] + C.JKV_SEG[1] + 1))
    H.names.add("ART_PANEL_SM5_JKV_SEG_CELL0")

    H.section("sm5.bmp  (512x128, keyed) - Sm5 desk sprites (task A4)",
              """Lamp buttons 34x24 (index = ArtLampId, then ART_LAMP_SM5_EP / _JKV), the yellow edgewise-meter pointer
(draw centred) and two solid 8x8 fills to stretch over the TFT bar.""")
    H.rect_array("ART_SM5_LAMP_OFF", [g["lamp_off_%d" % i] for i in range(len(SM5_LAMPS))], "index as ART_PANEL_SM5_LAMP_AT")
    H.rect_array("ART_SM5_LAMP_ON", [g["lamp_on_%d" % i] for i in range(len(SM5_LAMPS))], "index as ART_PANEL_SM5_LAMP_AT")
    H.rect("ART_SM5_POINTER", g["pointer"], "draw centred on (meter x, y)")
    H.rect("ART_SM5_FILL_TRACTION", g["fill_traction"], "solid light blue")
    H.rect("ART_SM5_FILL_BRAKE", g["fill_brake"], "solid orange")


# ------------------------------------------------------------------ preview: art/preview/mockup_sm5.png

def mockup(st):
    """Full 800x600 drive screen with the Sm5 desk, built only from the sheets + the header numbers (like
    gen_mockup). Example: R train braking for Tikkurila, 68 km/h, permitted 80, target 35 (switch) in 640 m,
    controller -40 %, brake bar 40 %, BC 1.6 bar, EP lamp + pantograph lamp lit."""
    import gen_mockup as M
    from common import key_mask, PREVIEW_DIR
    p = st["panel_sm5"].copy()
    spr = st["sprites"]
    s5 = st["sm5_sprites"]
    sc = (SPEEDO_AT[0] + C.SPEEDO_C[0], SPEEDO_AT[1] + C.SPEEDO_C[1])
    for val, rad, name in ((80, C.SPEEDO_R_RED, "led_red"), (35, C.SPEEDO_R_YEL, "led_yellow")):
        M.centred(p, spr[name], C.ring_pt(sc[0], sc[1], rad, C.dial_angle(C.SPEEDO, round(val / 5.0) * 5)))
    x0 = SPEEDO_AT[0] + C.SPEEDO_DIGI[0] + 1
    y0 = SPEEDO_AT[1] + C.SPEEDO_DIGI[1] + 1
    for i, ch in enumerate(" 68"):
        p.paste(st["seg_cells"][("seg_amber", ch)], (x0 + i * 16, y0))
    M.rot_paste(p, spr["speedo_needle"], C.SPEEDO_NEEDLE["piv"], sc, C.dial_angle(C.SPEEDO, 68))
    M.centred(p, spr["speedo_hub"], sc)
    bc = (BC_AT[0] + 44, BC_AT[1] + 44)
    mc = (MRBP_AT[0] + 44, MRBP_AT[1] + 44)
    M.rot_paste(p, spr["needle_white"], C.SMALL_NEEDLE["piv"], bc, C.dial_angle(BC, 1.6))
    M.centred(p, spr["hub_small"], bc)
    M.rot_paste(p, spr["needle_white"], C.SMALL_NEEDLE["piv"], mc, C.dial_angle(MRBP, 5.0))
    M.rot_paste(p, spr["needle_red"], C.SMALL_NEEDLE["piv"], mc, C.dial_angle(MRBP, 9.2))
    M.centred(p, spr["hub_small"], mc)
    t, b = EDGE_SCALE_TOP, EDGE_SCALE_BOT
    kv_y = KV_AT[1] + b + 25.6 / KV_MAX * (t - b)
    M.centred(p, s5["pointer"], (KV_AT[0] + EDGE_PTR_X, kv_y))
    lever = -0.4
    zero = PCT_AT[1] + (t + b) // 2
    M.centred(p, s5["pointer"], (PCT_AT[0] + EDGE_PTR_X, zero - lever * (zero - (PCT_AT[1] + t))))
    bx, by, bw, bh = BAR
    frac = 0.40
    fill = s5["fill_brake"].resize((bw, int(round(frac * bh / 2.0))), Image.NEAREST)
    p.paste(fill, (bx, by + bh // 2))
    for i, (lid, _, _, _) in enumerate(SM5_LAMPS):
        if lid in ("VIRR", "EP"):
            sp = s5["lamp_on_%d" % i]
            p.paste(sp, lamp_pos(i), key_mask(sp))
    tx, ty = JKV_AT[0] + C.JKV_TEXT[0], JKV_AT[1] + C.JKV_TEXT[1]
    for row, line in ((0, "VAIHDE"), (2, "TAV  35"), (4, "S    80")):
        for col, ch in enumerate(line):
            if ch != " ":
                p.paste(st["dot_cells"][ch], (tx + col * 12, ty + row * 16))
    x0 = JKV_AT[0] + C.JKV_SEG[0] + 2
    y0 = JKV_AT[1] + C.JKV_SEG[1] + 1
    for i, ch in enumerate("640".rjust(C.JKV_SEG_N)):
        p.paste(st["seg_cells"][("seg_red", ch)], (x0 + i * 16, y0))
    dark = (255, 176, 64)
    lines = [("08:14:22", dark), ("R 9629 my\xf6h. +0:18", (255, 96, 80)), ("Seur. Tikkurila", dark),
             ("1.4 km   08:15  O", dark), ("Suunta E   JKV", dark), ("AJO  -40 %", (255, 176, 64)),
             ("Pisteet 412", dark)]
    ix, iy = INFO_TEXT_AT
    for i, (line, col) in enumerate(lines):
        M.draw_text(p, st, "UI", ix, iy + i * C.INFO_LINE_PITCH, line, col)
    screen = Image.new("RGB", (800, 600))
    screen.paste(st["mock_world"], (0, 0))
    screen.paste(p, (0, 400))
    M.draw_text(screen, st, "UI_BIG", 300, 40, "Seuraava: Tikkurila", (255, 255, 255))
    M.draw_text(screen, st, "UI_SMALL", 6, 384, "F1 n\xe4pp\xe4imet   1x", (230, 230, 230))
    screen.save(os.path.join(PREVIEW_DIR, "mockup_sm5.png"))
    st["mockup_sm5"] = screen
