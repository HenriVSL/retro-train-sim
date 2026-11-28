"""gen_sm3.py - task A7: the Sm3 Pendolino (Fiat ETR 460 family, VR) cab desk: panel_sm3.bmp (800x200, opaque,
instruments baked) and sm3.bmp (256x256, keyed: round lamps off/on, lever handles, brake-valve knob, force needle, hub).

Layout after the Commons photos "Sm3 cockpit.jpg" and "Sm3 cockpit2.jpg" (SignalPAD, 2009-05-22; see ART_NOTES.md,
"Sm3 desk"): EKE TDR JKV unit far left, Parizzi monochrome TFT (yellow on dark blue) with the lever deck below it
(reverser ETEEN/0/TAAKSE, speed selector NOPEUS, power / electric-brake lever VETO / 0 / SAHKOJARRU on a black plate
with green gate graphics), a black panel with the big kN force dial, the kV line-voltage dial and four round lamps,
the EKE speedometer 0-260 km/h in a square bezel, and the right panel with the MR/BP and BC (orange face) gauges,
a grid of round lamps with green legends, the automatic brake valve (ball knob) and the red emergency mushroom.

Re-use contract (front end): speedometer = the Sr2 geometry (face 192, centre 96/96, LED rings 78/86, digital window,
gauges.bmp needle/hub/LEDs), JKV unit = the Sm5/Sr2 grid (gen_sm5.jkv_face, same offsets), MR/BP gauge = the Sm5
0-12 bar face, lamps indexed by enum ArtLampId (+ EP, JKV as on the Sm5, + tilt lamps).
"""
import os
from common import (Image, SS, KEY, HDR, rng, mix, shade, clamp8, rgba_to_keyed, paste_keyed, save_bmp,
                    preview_sheet, paste_s, out_dir, F_ARIAL_B, F_ARIAL, F_NARROW_B, F_TAHOMA_B)
import common
import gen_cab as C
import gen_sm5 as S5

# ------------------------------------------------------------------ palette (photos: mid-grey desk, black panels)
DESK_TOP = (128, 131, 135)
DESK_BOT = (108, 111, 115)
HOOD = (176, 179, 182)
PANEL_DARK = (30, 29, 30)          # instrument panels (photo: black, slightly brown)
PANEL_DARK_HI = (64, 62, 62)
PANEL_LO = (70, 72, 76)
DECK = (10, 10, 12)               # lever deck plate (photo: glossy black)
GATE = (60, 226, 110)             # green gate graphics + legends (photo)
GATE_DIM = (44, 170, 84)
LEGEND = (96, 214, 120)           # green lamp legends (photo)
TFT_FRAME = (20, 26, 42)          # Parizzi unit: dark navy frame
TFT_SCREEN = (22, 42, 64)         # screen background (photo: blue-grey, yellow text)
TFT_KEY = (232, 168, 40)          # yellow-orange keys (photo)
BC_FACE = (150, 86, 30)           # BC gauge: orange-brown face (photo)

# ------------------------------------------------------------------ layout (panel coordinates)
PANEL_W, PANEL_H = 800, 200

JKV_AT = (5, 4)                   # 128x192 EKE TDR (gen_sm5.jkv_face, Sr2 grid offsets)
TFT_AT, TFT_SZ = (137, 4), (156, 108)
INFO = (141, 15, 148, 81)         # screen = info box (dark blue, yellow ART_FONT_UI text)
INFO_TEXT_AT = (145, 18)
INFO_LINES = 5

DECK_AT, DECK_SZ = (137, 116), (156, 80)
LEV_SUUNTA_X, LEV_NOPEUS_X, LEV_AJO_X = 152, 197, 242
SUUNTA_Y = (128, 154, 180)        # E (eteen), 0, T (taakse)
AJO_Y_P100, AJO_Y_ZERO, AJO_Y_M100 = 126, 154, 182     # +1 full traction (VETO) .. -1 full electric brake
AJO_NOTCHES = 8                   # ticks in the VETO half = core RT_DUAL_TRAC_NOTCHES
NOPEUS_Y = (128, 182)             # speed selector 0 (parked, baked) .. MAX (decor)

CPANEL = (296, 3, 412, 197)       # black centre panel
FORCE_AT, FORCE_FACE = (298, 4), 112
FORCE = dict(v0=-400.0, v1=400.0, a0=-135.0, a1=135.0)    # kN: negative = electric brake (left), + = traction
KV_AT, KV_FACE = (299, 116), 80
KV = dict(v0=15.0, v1=35.0, a0=-135.0, a1=135.0)          # 25 kV straight up
SPEEDO_AT = (416, 4)              # face 192x192, Sr2 geometry
RPANEL = (614, 3, 797, 197)
MRBP_AT = (614, 4)
BC_AT = (706, 4)
MRBP = S5.MRBP                    # 0-12 bar (Sm5 face)
BC = dict(v0=0.0, v1=10.0, a0=-135.0, a1=135.0)           # photo: 0-10 bar

LAMP_D = 18                       # round lamps 18x18
GRID_X = [622 + k * 29 for k in range(6)]
GRID_Y = (97, 126)
DOOR_X, DOOR_Y = 388, (119, 139, 159, 179)

BRAKE_Y = 181                     # brake valve slot (horizontal), knob centred on (x, BRAKE_Y)
BRAKE_X0, BRAKE_X_FULL, BRAKE_X_EMERG = 630, 714, 744
BRAKE_STEPS = 7                   # ticks = core RT_DUAL_BRAKE_STEPS (0 released, 1/7 .. 7/7 = T full service)
ESTOP_C, ESTOP_R = (779, 178), 13

# (id, legend under the lamp, colour, letter on the lens, where)  index 0..11 = enum ArtLampId, 12 EP, 13 JKV,
# 14 KALL. (tilt active), 15 K.VIKA (tilt fault / tilt not available)
SM3_LAMPS = [
    ("PK", "PK", "red", "", ("G", 0)), ("VIRR", "VIRR.", "green", "", ("G", 1)),
    ("EROTUS", "EROTUS", "amber", "", ("G", 2)), ("HATA", "H\xc4T\xc4", "red", "", ("G", 3)),
    ("LUISTO", "LUISTO", "amber", "", ("G", 4)), ("LIUKU", "LIUKU", "amber", "", ("G", 5)),
    ("HIEKKA", "HIEKKA", "amber", "", ("G", 6)), ("TURVA", "TURVA", "amber", "", ("G", 7)),
    ("OVET", "", "red", "A", ("D", 1)), ("OVI_V", "", "yellow", "V", ("D", 0)),
    ("OVI_O", "", "yellow", "O", ("D", 3)), ("LAHTO", "", "green", "L", ("D", 2)),
    ("EP", "EP", "orange", "", ("G", 8)), ("JKV", "JKV", "red", "", ("G", 9)),
    ("TILT", "KALL.", "green", "", ("G", 10)), ("TILT_FAULT", "K.VIKA", "amber", "", ("G", 11)),
]
LAMP_RGB = {"red": (240, 44, 32), "amber": (255, 150, 24), "green": (56, 222, 92), "yellow": (255, 210, 40),
            "orange": (255, 118, 24)}


def lamp_pos(i):
    where, k = SM3_LAMPS[i][4]
    if where == "D":
        return (DOOR_X, DOOR_Y[k])
    return (GRID_X[k % 6], GRID_Y[k // 6])


# ------------------------------------------------------------------ faces

def speedo_face():
    """EKE speedometer (photo): dark slate face, white ticks every 5 km/h, numbers every 20 from 20 to 260, "km/h"
    under the top, red + yellow LED legends at the lower right (the real dial has the JKV LED rings). Sr2 geometry."""
    ss = SS(C.SPEEDO_FACE, C.SPEEDO_FACE)
    cx, cy = C.SPEEDO_C
    ss.circle(cx, cy, 95.5, fill=(40, 44, 46, 255))
    ss.circle(cx, cy, 94.0, fill=(16, 20, 21, 255))
    ss.circle(cx, cy, 92.5, fill=(22, 28, 29, 255))
    for v in range(0, 261, 5):
        a = C.dial_angle(C.SPEEDO, v)
        x, y = C.ring_pt(cx, cy, C.SPEEDO_R_YEL, a)
        ss.circle(x, y, 2.2, fill=(42, 38, 18, 255))
        x, y = C.ring_pt(cx, cy, C.SPEEDO_R_RED, a)
        ss.circle(x, y, 2.2, fill=(46, 22, 18, 255))
    for v in range(0, 261, 5):
        a = C.dial_angle(C.SPEEDO, v)
        if v % 20 == 0:
            r0, wd = 63, 2.6
        elif v % 10 == 0:
            r0, wd = 66.5, 1.8
        else:
            r0, wd = 69.5, 1.2
        ss.line([C.ring_pt(cx, cy, 73.5, a), C.ring_pt(cx, cy, r0, a)], C.WHITE + (255,), wd)
        if v % 20 == 0 and v > 0:
            x, y = C.ring_pt(cx, cy, 52.5, a)
            ss.text(x, y + 0.5, str(v), F_ARIAL, 10.5, C.WHITE + (255,))
    # Sm3 top speed 220 km/h: red mark outside the ticks (our addition)
    a = C.dial_angle(C.SPEEDO, 220)
    ss.poly([C.ring_pt(cx, cy, 75.5, a - 1.8), C.ring_pt(cx, cy, 75.5, a + 1.8), C.ring_pt(cx, cy, 70.5, a)],
            (232, 50, 40, 255))
    ss.text(cx, cy - 33, "km/h", F_ARIAL_B, 10, (215, 218, 218, 255))
    # LED legends (photo: small red / yellow text at the lower right)
    ss.text(cx + 34, cy + 52, "SALL.", F_NARROW_B, 6.5, (236, 70, 52, 255))
    ss.text(cx + 34, cy + 60, "TAV.", F_NARROW_B, 6.5, (240, 200, 50, 255))
    x, y, w, h = C.SPEEDO_DIGI
    ss.rect(x - 1, y - 1, x + w + 1, y + h + 1, fill=(60, 64, 66, 255), radius=2)
    ss.rect(x, y, x + w, y + h, fill=C.AMB_BG + (255,))
    return ss.done()


def force_face():
    """Big kN dial (photo): zero at the top with an orange mark, traction to the right (100..400), electric brake to
    the left (100..300), black wedge at the bottom."""
    n = FORCE_FACE
    c = n / 2.0
    ss = SS(n, n)
    ss.circle(c, c, 55.8, fill=(70, 70, 74, 255))
    ss.circle(c, c, 54.3, fill=(14, 14, 16, 255))
    ss.circle(c, c, 52.8, fill=(8, 8, 10, 255))
    for v in range(-300, 401, 20):
        a = C.dial_angle(FORCE, v)
        if v % 100 == 0:
            r0, wd = 42.5, 2.0
        elif v % 50 == 0:
            r0, wd = 45.5, 1.4
        else:
            r0, wd = 47.0, 1.0
        ss.line([C.ring_pt(c, c, 50.5, a), C.ring_pt(c, c, r0, a)], C.WHITE + (255,), wd)
        if v % 100 == 0 and v != 0:
            x, y = C.ring_pt(c, c, 34.5, a)
            ss.text(x, y + 0.4, str(abs(v)), F_ARIAL_B, 8.5, C.WHITE + (255,))
    a = C.dial_angle(FORCE, 0)
    ss.poly([C.ring_pt(c, c, 52.0, a - 5), C.ring_pt(c, c, 52.0, a + 5), C.ring_pt(c, c, 44.0, a)],
            (240, 130, 30, 255))
    ss.text(c, c + 17, "kN", F_ARIAL_B, 9, (220, 220, 220, 255))
    ss.text(c + 25, c + 40, "VETO", F_NARROW_B, 7, GATE + (255,))
    ss.text(c - 25, c + 40, "JARRU", F_NARROW_B, 7, (240, 150, 50, 255))
    return ss.done()


def kv_face():
    """Line voltage dial (photo: kV, about 20..29 visible, red zones, pantograph symbol). 15..35 kV, 25 at the top."""
    n = KV_FACE
    c = n / 2.0
    ss = SS(n, n)
    ss.circle(c, c, 39.8, fill=(70, 70, 74, 255))
    ss.circle(c, c, 38.4, fill=(14, 14, 16, 255))
    ss.circle(c, c, 37.0, fill=(10, 10, 12, 255))
    for lo, hi in ((15.0, 17.5), (29.0, 35.0)):
        k = 0
        v = lo
        while v <= hi + 1e-6:
            ss.circle(*C.ring_pt(c, c, 34.6, C.dial_angle(KV, v)), r=1.3, fill=(214, 40, 32, 255))
            k += 1
            v = lo + k * 0.25
    for i in range(0, 21):
        v = 15 + i
        a = C.dial_angle(KV, v)
        major = v % 5 == 0
        ss.line([C.ring_pt(c, c, 33.0, a), C.ring_pt(c, c, 26.5 if major else 29.5, a)], C.WHITE + (255,),
                1.6 if major else 1.0)
    for v in (15, 20, 25, 30, 35):
        x, y = C.ring_pt(c, c, 19.5, C.dial_angle(KV, v))
        ss.text(x, y + 0.4, str(v), F_ARIAL_B, 7.5, C.WHITE + (255,))
    ss.text(c, c + 12, "kV", F_ARIAL_B, 8, (220, 220, 220, 255))
    # pantograph symbol (photo)
    px, py = c, c + 25
    ss.line([(px - 6, py), (px + 6, py)], (200, 200, 200, 255), 1.0)
    ss.line([(px - 4, py), (px, py + 4), (px + 4, py)], (200, 200, 200, 255), 1.0)
    return ss.done()


def bc_face():
    """Brake cylinder gauge (photo: orange-brown face, white scale 0-10 bar, one needle)."""
    ss = SS(C.GAUGE_FACE, C.GAUGE_FACE)
    c = 44
    ss.circle(c, c, 43.5, fill=(18, 18, 20, 255))
    ss.circle(c, c, 42.0, fill=(84, 84, 88, 255))
    ss.circle(c, c, 40.6, fill=BC_FACE + (255,))
    ss.circle(c, c, 30.0, fill=mix(BC_FACE, (0, 0, 0), 0.12) + (255,))
    for i in range(0, 21):
        v = i / 2.0
        a = C.dial_angle(BC, v)
        major = i % 2 == 0
        ss.line([C.ring_pt(c, c, 37.5, a), C.ring_pt(c, c, 30.5 if major else 33.5, a)], C.WHITE + (255,),
                1.8 if major else 1.1)
    for v in range(0, 11, 2):
        x, y = C.ring_pt(c, c, 23.0, C.dial_angle(BC, v))
        ss.text(x, y + 0.5, str(v), F_ARIAL_B, 9.5, C.WHITE + (255,))
    ss.text(c, c + 15, "bar", F_ARIAL, 7, (240, 230, 220, 255))
    ss.text(c, c + 29, "JS", F_ARIAL_B, 8, (250, 245, 240, 255))
    return ss.done()


# ------------------------------------------------------------------ sprites

def lamp(i, on):
    """Round domed lamp (photo): dark ring, coloured lens; letter on the lens for the door lamps (V A L O)."""
    lid, legend, colour, letter, _ = SM3_LAMPS[i]
    base = LAMP_RGB[colour]
    d = LAMP_D
    c = d / 2.0
    ss = SS(d, d)
    ss.circle(c, c, c, fill=(8, 8, 10, 255))
    ss.circle(c, c, c - 1.0, fill=(92, 92, 96, 255))
    if on:
        lens, rim, hi = base, mix(base, (255, 255, 255), 0.15), mix(base, (255, 255, 255), 0.6)
        tc = (40, 20, 6, 255)
    else:
        lens, rim, hi = shade(base, 0.32), shade(base, 0.24), shade(base, 0.5)
        tc = shade(base, 0.12) + (255,)
    ss.circle(c, c, c - 2.0, fill=rim + (255,))
    ss.circle(c, c, c - 3.0, fill=lens + (255,))
    ss.circle(c - 2.2, c - 2.4, 2.4, fill=hi + (255,))
    if letter:
        ss.text(c, c + 0.6, letter, F_ARIAL_B, 9, tc)
    return ss.keyed()


def handle_sprite(black):
    """Lever handle seen from above (photo: grey levers for reverser / speed selector, black T-handle for power)."""
    w, h = 24, 10
    ss = SS(w, h)
    if black:
        ss.rect(0, 0, w, h, fill=(4, 4, 6, 255), radius=3)
        ss.rect(1, 1, w - 1, h / 2.0, fill=(70, 72, 78, 255), radius=2)
        ss.rect(1, h / 2.0, w - 1, h - 1, fill=(26, 26, 30, 255), radius=2)
        ss.rect(2, h / 2.0 - 0.7, w - 2, h / 2.0 + 0.7, fill=(240, 240, 240, 255))
    else:
        ss.rect(0, 0, w, h, fill=(30, 30, 34, 255), radius=3)
        ss.rect(1, 1, w - 1, h / 2.0, fill=(170, 172, 176, 255), radius=2)
        ss.rect(1, h / 2.0, w - 1, h - 1, fill=(110, 112, 118, 255), radius=2)
        ss.rect(2, h / 2.0 - 0.7, w - 2, h / 2.0 + 0.7, fill=(250, 250, 250, 255))
    return ss.keyed()


def knob_sprite():
    """Brake valve ball knob (photo: black ball on a chrome stem), top view, drawn centred on the slot."""
    d = 16
    c = d / 2.0
    ss = SS(d, d)
    ss.circle(c, c, c, fill=(0, 0, 0, 255))
    ss.circle(c, c, c - 1.0, fill=(36, 36, 40, 255))
    ss.circle(c - 1.5, c - 1.8, 4.2, fill=(90, 92, 98, 255))
    ss.circle(c - 2.2, c - 2.6, 1.9, fill=(200, 202, 208, 255))
    return ss.keyed()


FORCE_NEEDLE = dict(w=8, h=56, piv=(4, 46))


def hub_sprite():
    return C.hub(14, 6.5)


# ------------------------------------------------------------------ panel

def inset(ss, x0, y0, x1, y1, fill, r=3):
    ss.rect(x0 - 1, y0 - 1, x1 + 1, y1 + 1, fill=(56, 58, 62, 255), radius=r + 1)
    ss.rect(x0, y0 + 1, x1 + 1, y1 + 1, fill=(150, 153, 157, 255), radius=r)
    ss.rect(x0, y0, x1, y1, fill=fill + (255,), radius=r)


def tft(ss):
    x0, y0 = TFT_AT
    w, h = TFT_SZ
    ss.rect(x0 - 1, y0 - 1, x0 + w + 1, y0 + h + 1, fill=(50, 52, 56, 255), radius=5)
    ss.rect(x0, y0, x0 + w, y0 + h, fill=TFT_FRAME + (255,), radius=4)
    # top key row (photo: square yellow keys above the screen)
    for k in range(7):
        kx = x0 + 10 + k * 18 + (0 if k else -2)
        kw = 15 if k else 17
        ss.rect(kx, y0 + 3, kx + kw, y0 + 10, fill=shade(TFT_KEY, 0.55) + (255,), radius=1.5)
        ss.rect(kx + 0.8, y0 + 3.5, kx + kw - 0.8, y0 + 9, fill=TFT_KEY + (255,), radius=1.2)
    # screen
    sx, sy, sw, sh = INFO
    ss.rect(sx - 2, sy - 2, sx + sw + 2, sy + sh + 2, fill=(60, 66, 80, 255), radius=2)
    ss.rect(sx, sy, sx + sw, sy + sh, fill=TFT_SCREEN + (255,))
    # bottom F keys (photo: F1..F10)
    for k in range(8):
        kx = x0 + 6 + k * 17.2
        ky = y0 + h - 11
        ss.rect(kx, ky, kx + 14, ky + 9, fill=shade(TFT_KEY, 0.55) + (255,), radius=1.5)
        ss.rect(kx + 0.7, ky + 0.5, kx + 13.3, ky + 8.2, fill=TFT_KEY + (255,), radius=1.2)
        ss.text(kx + 7, ky + 4.6, "F%d" % (k + 1), F_ARIAL_B, 5.5, (70, 40, 6, 255))


def gate(ss, x, ys, labels, side_x):
    """Green gate graphic right of a lever slot: vertical bar with tabs at the notches, labels right of the tabs."""
    gx = x + 9
    ss.line([(gx, ys[0] - 3), (gx, ys[-1] + 3)], GATE + (255,), 1.6)
    ss.line([(gx - 4, ys[0] - 3), (gx + 0.8, ys[0] - 3)], GATE + (255,), 1.6)
    ss.line([(gx - 4, ys[-1] + 3), (gx + 0.8, ys[-1] + 3)], GATE + (255,), 1.6)
    for y, lab in zip(ys, labels):
        ss.line([(gx, y), (gx + 5, y)], GATE + (255,), 1.6)
        if lab:
            ss.text(side_x, y + 0.3, lab, F_NARROW_B, 7.5, GATE + (255,), anchor="lm")


def lever_deck(ss):
    x0, y0 = DECK_AT
    w, h = DECK_SZ
    ss.rect(x0 - 1, y0 - 1, x0 + w + 1, y0 + h + 1, fill=(50, 52, 56, 255), radius=4)
    ss.rect(x0, y0, x0 + w, y0 + h, fill=DECK + (255,), radius=3)
    ss.rect(x0 + 2, y0 + 1, x0 + w - 2, y0 + 2.5, fill=(40, 40, 46, 255), radius=1)
    for x in (LEV_SUUNTA_X, LEV_NOPEUS_X, LEV_AJO_X):
        ss.rect(x - 3.5, y0 + 5, x + 3.5, y0 + h - 12, fill=(38, 38, 42, 255), radius=3)
        ss.rect(x - 2.5, y0 + 6, x + 2.5, y0 + h - 13, fill=(0, 0, 0, 255), radius=2)
    gate(ss, LEV_SUUNTA_X, SUUNTA_Y, ("E", "0", "T"), LEV_SUUNTA_X + 16)
    nys = [NOPEUS_Y[0] + k * (NOPEUS_Y[1] - NOPEUS_Y[0]) / 4.0 for k in range(5)]
    gate(ss, LEV_NOPEUS_X, nys, ("0", "", "", "", "M"), LEV_NOPEUS_X + 16)
    gate(ss, LEV_AJO_X, (AJO_Y_P100, AJO_Y_ZERO, AJO_Y_M100), ("VETO", "0", "SJ"), LEV_AJO_X + 16)
    gx = LEV_AJO_X + 9
    for k in range(1, AJO_NOTCHES):          # traction notches (core RT_DUAL_TRAC_NOTCHES 8): short tabs
        y = AJO_Y_ZERO - (AJO_Y_ZERO - AJO_Y_P100) * k / float(AJO_NOTCHES)
        ss.line([(gx, y), (gx + 3, y)], GATE + (255,), 1.0)
    for k in range(1, 4):                    # electric brake half (real lever; unused in the dual mode)
        y = AJO_Y_ZERO + (AJO_Y_M100 - AJO_Y_ZERO) * k / 4.0
        ss.line([(gx, y), (gx + 3, y)], GATE_DIM + (255,), 1.0)
    for x, lab in ((LEV_SUUNTA_X, "SUUNTA"), (LEV_NOPEUS_X, "NOPEUS"), (LEV_AJO_X + 6, "AJO / S\xc4HK\xd6JARRU")):
        ss.text(x + (6 if lab == "SUUNTA" or lab == "NOPEUS" else 8), y0 + h - 5.5, lab, F_NARROW_B, 6.5,
                GATE_DIM + (255,))


def panel_image(faces):
    ss = SS(PANEL_W, PANEL_H, s=3)
    for y in range(PANEL_H):
        ss.rect(0, y, PANEL_W, y + 1, fill=mix(DESK_TOP, DESK_BOT, y / float(PANEL_H)) + (255,))
    ss.rect(0, 0, PANEL_W, 2, fill=HOOD + (255,))
    ss.rect(0, 2, PANEL_W, 3, fill=(90, 92, 96, 255))
    ss.rect(0, 197, PANEL_W, 200, fill=(84, 86, 90, 255))
    ss.rect(0, 197, PANEL_W, 198, fill=(160, 163, 166, 255))
    inset(ss, 3, 3, 135, 197, (96, 99, 103), r=4)                 # grey bezel of the JKV unit (photo)
    tft(ss)
    lever_deck(ss)
    # black centre panel + speedometer square bezel + right panel
    x0, y0, x1, y1 = CPANEL
    inset(ss, x0, y0, x1, y1, PANEL_DARK, r=4)
    ss.rect(413, 2, 612, 198, fill=(16, 16, 18, 255), radius=4)
    ss.rect(414, 3, 611, 197, fill=(34, 34, 38, 255), radius=3)
    ss.rect(415, 4, 610, 196, fill=(20, 22, 24, 255), radius=2)
    x0, y0, x1, y1 = RPANEL
    inset(ss, x0, y0, x1, y1, PANEL_DARK, r=4)
    # gauge rims set into the panels
    for at, n in ((FORCE_AT, FORCE_FACE), (KV_AT, KV_FACE), (MRBP_AT, 88), (BC_AT, 88)):
        ss.circle(at[0] + n / 2.0, at[1] + n / 2.0, n / 2.0 + 1.3, fill=(12, 12, 14, 255))
    # lamp legends (green, under the lamps, photo)
    for i, (lid, legend, colour, letter, where) in enumerate(SM3_LAMPS):
        if legend:
            x, y = lamp_pos(i)
            ss.text(x + LAMP_D / 2.0, y + LAMP_D + 4.6, legend, F_NARROW_B, 7, LEGEND + (255,))
    # brake valve slot (photo: chrome-edged slot under the lamp grid, ball knob)
    ss.rect(BRAKE_X0 - 12, BRAKE_Y - 6, BRAKE_X_EMERG + 10, BRAKE_Y + 6, fill=(70, 72, 76, 255), radius=3)
    ss.rect(BRAKE_X0 - 11, BRAKE_Y - 5, BRAKE_X_EMERG + 9, BRAKE_Y + 5, fill=(6, 6, 8, 255), radius=2.5)
    ss.line([(BRAKE_X0 - 8, BRAKE_Y + 1.5), (BRAKE_X_EMERG + 6, BRAKE_Y + 1.5)], GATE_DIM + (255,), 1.2)
    ty = BRAKE_Y - 14
    for x, lab, col in ((BRAKE_X0, "0", GATE), (BRAKE_X_FULL, "T", GATE), (BRAKE_X_EMERG, "H", (240, 70, 50))):
        ss.line([(x, BRAKE_Y - 7.5), (x, BRAKE_Y - 10)], col + (255,), 1.4)
        ss.text(x, ty, lab, F_NARROW_B, 7.5, col + (255,))
    for k in range(1, BRAKE_STEPS):          # EP steps (core RT_DUAL_BRAKE_STEPS 7)
        x = BRAKE_X0 + (BRAKE_X_FULL - BRAKE_X0) * k / float(BRAKE_STEPS)
        ss.line([(x, BRAKE_Y - 7.5), (x, BRAKE_Y - 9.0)], GATE_DIM + (255,), 1.0)
    ss.text((BRAKE_X0 + BRAKE_X_EMERG) / 2.0, BRAKE_Y + 10.5, "JARRUVENTTIILI", F_NARROW_B, 6.5, GATE_DIM + (255,))
    # emergency mushroom (decor; photo: red mushroom right of the brake valve)
    ex, ey = ESTOP_C
    ss.circle(ex, ey + 1.5, ESTOP_R + 1.0, fill=(10, 10, 12, 255))
    ss.circle(ex, ey, ESTOP_R, fill=(150, 18, 16, 255))
    ss.circle(ex, ey - 0.8, ESTOP_R - 2.0, fill=(212, 34, 28, 255))
    ss.circle(ex - 3.5, ey - 4.5, 3.6, fill=(246, 120, 100, 255))
    ss.text(ex, ey + ESTOP_R + 4.0, "H\xc4T\xc4", F_NARROW_B, 6, (240, 90, 70, 255))
    for (x, y) in ((8, 8), (130, 8), (8, 192), (130, 192), (300, 192), (408, 192), (618, 192), (793, 8)):
        C.screw(ss, x, y)
    img = ss.done().convert("RGB")
    r = rng("panel-sm3-noise")
    px = img.load()
    S = common.S
    for y in range(3 * S, 197 * S):
        for x in range(PANEL_W * S):
            n = r.randint(-2, 2)
            if n:
                c = px[x, y]
                px[x, y] = (clamp8(c[0] + n), clamp8(c[1] + n), clamp8(c[2] + n))

    def put(im, at):
        at = (int(round(at[0] * S)), int(round(at[1] * S)))
        if im.mode == "RGBA":
            img.paste(im.convert("RGB"), at, im.split()[3].point(lambda v: 255 if v >= 128 else 0))
        else:
            paste_keyed(img, im, at)
    put(faces["speedo"], SPEEDO_AT)
    put(faces["force"], FORCE_AT)
    put(faces["kv"], KV_AT)
    put(faces["mrbp"], MRBP_AT)
    put(faces["bc"], BC_AT)
    put(faces["jkv"], JKV_AT)
    ghost = C.seg_cell(" ", C.SEG_L, "amber")
    for i in range(3):
        paste_s(img, ghost, (SPEEDO_AT[0] + C.SPEEDO_DIGI[0] + 1 + i * 16, SPEEDO_AT[1] + C.SPEEDO_DIGI[1] + 1))
    for i in range(len(SM3_LAMPS)):
        put(faces["lamp_off"][i], lamp_pos(i))
    # speed selector parked at 0 (decor)
    h = faces["handle_grey"]
    put(h, (LEV_NOPEUS_X - h.size[0] / (2.0 * S), NOPEUS_Y[0] - h.size[1] / (2.0 * S)))
    return img


# ------------------------------------------------------------------ build

def build(state):
    faces = {
        "speedo": speedo_face(), "force": force_face(), "kv": kv_face(), "mrbp": S5.small_gauge_face("mrbp"),
        "bc": bc_face(), "jkv": S5.jkv_face(),
        "lamp_off": [lamp(i, False) for i in range(len(SM3_LAMPS))],
        "lamp_on": [lamp(i, True) for i in range(len(SM3_LAMPS))],
        "handle_grey": handle_sprite(False),
    }
    panel = panel_image(faces)
    save_bmp(panel, os.path.join(out_dir(), "panel_sm3.bmp"))
    preview_sheet(panel, "panel_sm3.png", scale=1, grid=False)
    state["panel_sm3"] = panel

    # ---------------- sm3.bmp (256x256): lamps off in cell (0,0), on in cell (128,0), misc in cell (0,128)
    S = common.S
    sheet = Image.new("RGB", (256 * S, 256 * S), KEY)
    rects = {}
    sprites = {}

    def put(name, im, xy):
        if im.mode == "RGBA":
            im = rgba_to_keyed(im)
        rects[name] = paste_s(sheet, im, xy)
        sprites[name] = im
    for i in range(len(SM3_LAMPS)):
        put("lamp_off_%d" % i, faces["lamp_off"][i], (4 + (i % 5) * 24, 4 + (i // 5) * 24))
        put("lamp_on_%d" % i, faces["lamp_on"][i], (132 + (i % 5) * 24, 4 + (i // 5) * 24))
    put("handle", faces["handle_grey"], (4, 132))
    put("handle_ajo", handle_sprite(True), (4, 146))
    put("knob", knob_sprite(), (32, 132))
    put("hub", hub_sprite(), (52, 132))
    fn = FORCE_NEEDLE
    put("needle_force", C.needle(fn["w"], fn["h"], fn["piv"], 1, 55, C.WHITE, 3.6, 1.4), (72, 132))
    save_bmp(sheet, os.path.join(out_dir(), "sm3.bmp"))
    preview_sheet(sheet, "sm3.png", scale=2)
    state["sm3"] = sheet
    state["sm3_rects"] = rects
    state["sm3_sprites"] = sprites
    write_header(rects)


def write_header(g):
    H = HDR
    H.section("panel_sm3.bmp  (800x200, opaque, no key) - Sm3 Pendolino cab desk (task A7), screen (0, 400)",
              """Same use as panel.bmp / panel_sm5.bmp: faces, JKV unit, off-lamps, scales, gates and the TFT frame are BAKED;
the code draws needles + hubs, LED dots, lit lamps, 7-seg + dot-matrix cells, lever handles, the brake knob and text.
Real desk (ART_NOTES "Sm3 desk"): left hand = power / electric-brake lever (VETO / 0 / SAHKOJARRU), right hand =
separate automatic brake valve, red emergency mushroom; reverser and speed selector next to the power lever.
Re-use: speedometer = Sr2 geometry (ART_GAUGES_SPEEDO_NEEDLE/_HUB, ART_GAUGES_LED_*, ART_SPEEDO_LED_STEP_KMH, ART_JKV_SEG_AMBER),
kV / MR-BP / BC gauges take ART_GAUGES_NEEDLE_WHITE/_RED + _HUB_SMALL, the kN dial ART_SM3_NEEDLE_FORCE + ART_SM3_HUB,
JKV unit = Sr2/Sm5 grid offsets. Sprites from sm3.bmp (ART_SM3_*). All ART_PANEL_SM3_* values are panel pixels. x2: 1600x400.""")
    H.define("ART_PANEL_SM3_W", PANEL_W)
    H.define("ART_PANEL_SM3_H", PANEL_H)
    sx, sy = SPEEDO_AT
    H.raw("\n/* ---- speedometer 0-260 km/h (EKE; Sr2 geometry: needle, hub, LED rings, step, digital window cells). Red mark at 220. */\n")
    H.raw("static const ArtDial  ART_DIAL_SPEEDO_SM3 = { %d, %d, %.1ff, %.1ff, %.1ff, %.1ff };  /* centre on panel, v0, v1, a0, a1 */\n"
          % (sx + C.SPEEDO_C[0], sy + C.SPEEDO_C[1], C.SPEEDO["v0"], C.SPEEDO["v1"], C.SPEEDO["a0"], C.SPEEDO["a1"]))
    H.names.add("ART_DIAL_SPEEDO_SM3")
    H.define("ART_SPEEDO_SM3_LED_R_RED", C.SPEEDO_R_RED, "= ART_SPEEDO_LED_R_RED (permitted, inner)")
    H.define("ART_SPEEDO_SM3_LED_R_YELLOW", C.SPEEDO_R_YEL, "= ART_SPEEDO_LED_R_YELLOW (target, outer)")
    H.rect("ART_PANEL_SM3_SPEEDO_FACE", (sx, sy, C.SPEEDO_FACE, C.SPEEDO_FACE), tile_check=False)
    dx, dy, dw, dh = C.SPEEDO_DIGI
    H.rect("ART_PANEL_SM3_SPEEDO_DIGI", (sx + dx, sy + dy, dw, dh), "amber 7-seg window, 3 cells", tile_check=False)
    H.raw("static const ArtPoint ART_PANEL_SM3_SPEEDO_DIGI_CELL0 = { %d, %d };  /* first ART_JKV_SEG_AMBER cell, pitch ART_SEG_PITCH */\n"
          % (sx + dx + 1, sy + dy + 1))
    H.names.add("ART_PANEL_SM3_SPEEDO_DIGI_CELL0")

    H.raw("\n/* ---- force dial (kN): + = traction (right), - = electric brake (left), 0 straight up. Needle ART_SM3_NEEDLE_FORCE,\n"
          "   hub ART_SM3_HUB. Suggested value: achieved tractive effort (+) / electric brake force (-) of the whole unit. */\n")
    H.raw("static const ArtDial  ART_DIAL_FORCE_SM3 = { %d, %d, %.1ff, %.1ff, %.1ff, %.1ff };  /* kN */\n"
          % (FORCE_AT[0] + FORCE_FACE // 2, FORCE_AT[1] + FORCE_FACE // 2, FORCE["v0"], FORCE["v1"], FORCE["a0"], FORCE["a1"]))
    H.names.add("ART_DIAL_FORCE_SM3")
    H.raw("/* ---- line voltage dial 15-35 kV (25 kV straight up; red zones < 17.5 and > 29): ART_GAUGES_NEEDLE_WHITE + _HUB_SMALL;\n"
          "   0 kV (pantograph down / neutral section) pins the needle at the 15 kV stop. */\n")
    H.raw("static const ArtDial  ART_DIAL_KV_SM3 = { %d, %d, %.1ff, %.1ff, %.1ff, %.1ff };  /* kV */\n"
          % (KV_AT[0] + KV_FACE // 2, KV_AT[1] + KV_FACE // 2, KV["v0"], KV["v1"], KV["a0"], KV["a1"]))
    H.names.add("ART_DIAL_KV_SM3")
    H.raw("/* ---- pressure gauges: MR/BP 0-12 bar (red needle PS = main reservoir, white JJ = brake pipe), BC 0-10 bar (white, orange face) */\n")
    for nm, at, d in (("ART_DIAL_MRBP_SM3", MRBP_AT, MRBP), ("ART_DIAL_BC_SM3", BC_AT, BC)):
        H.raw("static const ArtDial  %s = { %d, %d, %.1ff, %.1ff, %.1ff, %.1ff };  /* bar */\n"
              % (nm, at[0] + 44, at[1] + 44, d["v0"], d["v1"], d["a0"], d["a1"]))
        H.names.add(nm)

    H.raw("\n/* ---- TFT (Parizzi, yellow on dark blue): the screen is the info box. ART_FONT_UI tinted ART_SM3_INFO_TINT (delay colours\n"
          "   as on the Sr2), up to ART_SM3_INFO_LINES lines at ART_INFO_LINE_PITCH from ART_PANEL_SM3_INFO_TEXT. */\n")
    H.rect("ART_PANEL_SM3_TFT", TFT_AT + TFT_SZ, "whole unit incl. keys", tile_check=False)
    H.rect("ART_PANEL_SM3_INFO", INFO, tile_check=False)
    H.raw("static const ArtPoint ART_PANEL_SM3_INFO_TEXT = { %d, %d };\n" % INFO_TEXT_AT)
    H.names.add("ART_PANEL_SM3_INFO_TEXT")
    H.define("ART_SM3_INFO_LINES", INFO_LINES, "pitch ART_INFO_LINE_PITCH")
    H.define("ART_SM3_INFO_TINT", "0xFFFFD84A", "yellow like the real Parizzi screen")

    H.raw("\n/* ---- lever deck (black plate, green gates; levers move fore-aft = up/down on screen). Draw the handle centred at (x, y).\n"
          "   AJO = power / electric-brake lever (ART_SM3_HANDLE_AJO, black T-handle), lever -1..+1:\n"
          "       y = ART_SM3_AJO_Y_ZERO - lever * (ART_SM3_AJO_Y_ZERO - ART_SM3_AJO_Y_P100)   (+1 VETO top, -1 SAHKOJARRU bottom)\n"
          "       RT_CTRL_DUAL uses only 0..+1 (traction handle): the VETO half has 8 notch ticks = RT_DUAL_TRAC_NOTCHES;\n"
          "       the SJ half (the real lever's electric brake) has 3 dim ticks and stays unused in the dual mode.\n"
          "   SUUNTA = reverser (ART_SM3_HANDLE, grey): y = ART_SM3_SUUNTA_Y_E / _0 / _T (forward / neutral / reverse).\n"
          "   NOPEUS = speed selector (cruise set speed on the real desk): decor, its grey handle is BAKED at 0. */\n")
    H.rect("ART_PANEL_SM3_LEVERS", DECK_AT + DECK_SZ, tile_check=False)
    H.define("ART_PANEL_SM3_LEVER_X_AJO", LEV_AJO_X)
    H.define("ART_SM3_AJO_Y_P100", AJO_Y_P100, "lever +1 (full traction, VETO)")
    H.define("ART_SM3_AJO_Y_ZERO", AJO_Y_ZERO)
    H.define("ART_SM3_AJO_Y_M100", AJO_Y_M100, "lever -1 (full electric brake, SJ)")
    H.define("ART_PANEL_SM3_LEVER_X_SUUNTA", LEV_SUUNTA_X)
    H.define("ART_SM3_SUUNTA_Y_E", SUUNTA_Y[0], "forward (eteen)")
    H.define("ART_SM3_SUUNTA_Y_0", SUUNTA_Y[1])
    H.define("ART_SM3_SUUNTA_Y_T", SUUNTA_Y[2], "reverse (taakse)")
    H.define("ART_PANEL_SM3_LEVER_X_NOPEUS", LEV_NOPEUS_X, "decor (handle baked at ART_SM3_NOPEUS_Y_0)")
    H.define("ART_SM3_NOPEUS_Y_0", NOPEUS_Y[0])
    H.define("ART_SM3_NOPEUS_Y_MAX", NOPEUS_Y[1])

    H.raw("\n/* ---- automatic brake valve (right hand; horizontal slot, ball knob ART_SM3_KNOB drawn centred at (x, ART_PANEL_SM3_BRAKE_Y)).\n"
          "   brake 0..1 (0 = released / running, 1 = full service): x = ART_SM3_BRAKE_X0 + brake * (ART_SM3_BRAKE_X_FULL - ART_SM3_BRAKE_X0);\n"
          "   emergency: x = ART_SM3_BRAKE_X_EMERG. Baked marks: 0, 6 step ticks (7 steps = RT_DUAL_BRAKE_STEPS), T (full service), H (red). */\n")
    H.define("ART_PANEL_SM3_BRAKE_Y", BRAKE_Y)
    H.define("ART_SM3_BRAKE_X0", BRAKE_X0, "released / running")
    H.define("ART_SM3_BRAKE_X_FULL", BRAKE_X_FULL, "full service (T)")
    H.define("ART_SM3_BRAKE_X_EMERG", BRAKE_X_EMERG, "emergency (H)")
    H.raw("static const ArtPoint ART_PANEL_SM3_ESTOP_C = { %d, %d };  /* baked red emergency mushroom (decor), radius %d */\n"
          % (ESTOP_C[0], ESTOP_C[1], ESTOP_R))
    H.names.add("ART_PANEL_SM3_ESTOP_C")

    H.raw("\n/* ---- lamps (round, off state + green legends baked). Indices 0..11 = enum ArtLampId (Sr2 meanings, shared lamp code),\n"
          "   12 EP and 13 JKV as on the Sm5, 14 KALL. = tilt active (green), 15 K.VIKA = tilt fault / tilt not available (amber).\n"
          "   The door column is the real V A L O lamp row: V = OVI_V, A = OVET (doors open, red), L = LAHTO (green), O = OVI_O.\n"
          "   Draw ART_SM3_LAMP_ON[i] at ART_PANEL_SM3_LAMP_AT[i] (top-left). */\n")
    H.raw("enum ArtLampSm3 {\n    ART_LAMP_SM3_EP         = 12,  /* orange EP brake active */\n"
          "    ART_LAMP_SM3_JKV        = 13,  /* red    JKV intervention / fault */\n"
          "    ART_LAMP_SM3_TILT       = 14,  /* green  KALL. tilt active (tilt speeds allowed) */\n"
          "    ART_LAMP_SM3_TILT_FAULT = 15,  /* amber  K.VIKA tilt fault / off: normal speeds */\n"
          "    ART_LAMP_SM3_COUNT = 16\n};\n")
    H.names.update(["ART_LAMP_SM3_EP", "ART_LAMP_SM3_JKV", "ART_LAMP_SM3_TILT", "ART_LAMP_SM3_TILT_FAULT",
                    "ART_LAMP_SM3_COUNT"])
    H.point_array("ART_PANEL_SM3_LAMP_AT", [lamp_pos(i) for i in range(len(SM3_LAMPS))],
                  "top-left, %dx%d" % (LAMP_D, LAMP_D))
    H.define("ART_SM3_LAMP_W", LAMP_D)
    H.define("ART_SM3_LAMP_H", LAMP_D)

    H.raw("\n/* ---- JKV unit (EKE TDR, same face as the Sm5; grid + 7-seg offsets identical to ART_PANEL_JKV*) */\n")
    H.rect("ART_PANEL_SM3_JKV", JKV_AT + C.JKV_SZ, tile_check=False)
    H.rect("ART_PANEL_SM3_JKV_TEXT", (JKV_AT[0] + C.JKV_TEXT[0], JKV_AT[1] + C.JKV_TEXT[1], C.JKV_TEXT[2],
                                      C.JKV_TEXT[3]), tile_check=False)
    H.rect("ART_PANEL_SM3_JKV_SEG", (JKV_AT[0] + C.JKV_SEG[0], JKV_AT[1] + C.JKV_SEG[1], C.JKV_SEG[2], C.JKV_SEG[3]),
           tile_check=False)
    H.raw("static const ArtPoint ART_PANEL_SM3_JKV_SEG_CELL0 = { %d, %d };\n"
          % (JKV_AT[0] + C.JKV_SEG[0] + 2, JKV_AT[1] + C.JKV_SEG[1] + 1))
    H.names.add("ART_PANEL_SM3_JKV_SEG_CELL0")

    H.section("sm3.bmp  (256x256, keyed) - Sm3 desk sprites (task A7)",
              """Round lamps 18x18 (index = ArtLampId, then ART_LAMP_SM3_*), lever handles (draw centred), brake-valve ball knob
(centred), the kN dial needle (points up, pivot inside) and its hub (centred on the dial centre after the needle).""")
    H.rect_array("ART_SM3_LAMP_OFF", [g["lamp_off_%d" % i] for i in range(len(SM3_LAMPS))], "index as ART_PANEL_SM3_LAMP_AT")
    H.rect_array("ART_SM3_LAMP_ON", [g["lamp_on_%d" % i] for i in range(len(SM3_LAMPS))], "index as ART_PANEL_SM3_LAMP_AT")
    H.rect("ART_SM3_HANDLE", g["handle"], "grey lever handle (reverser), centred")
    H.rect("ART_SM3_HANDLE_AJO", g["handle_ajo"], "black T-handle (power / e-brake lever), centred")
    H.rect("ART_SM3_KNOB", g["knob"], "brake valve ball knob, centred")
    H.rect("ART_SM3_HUB", g["hub"], "kN dial hub, centred")
    H.raw("static const ArtNeedle ART_SM3_NEEDLE_FORCE = { { %d, %d, %d, %d }, %d, %d };  /* kN dial needle */\n"
          % (g["needle_force"] + FORCE_NEEDLE["piv"]))
    H.names.add("ART_SM3_NEEDLE_FORCE")


# ------------------------------------------------------------------ preview: art/preview/mockup_sm3.png

def mockup(st):
    """Full 800x600 drive screen with the Sm3 desk, built only from the sheets + header numbers. Example: Pendolino
    S 65 to Lahti on the oikorata at 200 km/h, permitted 220, target 160 (speed limit) in 1850 m, power lever +0.35,
    112 kN, 25.6 kV, MR 9.4 / BP 5.0 bar, BC 0, brake valve released, reverser E, VIRR. + KALL. (tilt) lamps lit."""
    import gen_mockup as M
    from common import key_mask, PREVIEW_DIR
    p = st["panel_sm3"].copy()
    spr = st["sprites"]
    s3 = st["sm3_sprites"]
    sc = (SPEEDO_AT[0] + C.SPEEDO_C[0], SPEEDO_AT[1] + C.SPEEDO_C[1])
    for val, rad, name in ((220, C.SPEEDO_R_RED, "led_red"), (160, C.SPEEDO_R_YEL, "led_yellow")):
        M.centred(p, spr[name], C.ring_pt(sc[0], sc[1], rad, C.dial_angle(C.SPEEDO, round(val / 5.0) * 5)))
    x0 = SPEEDO_AT[0] + C.SPEEDO_DIGI[0] + 1
    y0 = SPEEDO_AT[1] + C.SPEEDO_DIGI[1] + 1
    for i, ch in enumerate("200"):
        p.paste(st["seg_cells"][("seg_amber", ch)], (x0 + i * 16, y0))
    M.rot_paste(p, spr["speedo_needle"], C.SPEEDO_NEEDLE["piv"], sc, C.dial_angle(C.SPEEDO, 200))
    M.centred(p, spr["speedo_hub"], sc)
    fc = (FORCE_AT[0] + FORCE_FACE // 2, FORCE_AT[1] + FORCE_FACE // 2)
    M.rot_paste(p, s3["needle_force"], FORCE_NEEDLE["piv"], fc, C.dial_angle(FORCE, 112))
    M.centred(p, s3["hub"], fc)
    kc = (KV_AT[0] + KV_FACE // 2, KV_AT[1] + KV_FACE // 2)
    M.rot_paste(p, spr["needle_white"], C.SMALL_NEEDLE["piv"], kc, C.dial_angle(KV, 25.6))
    M.centred(p, spr["hub_small"], kc)
    mc = (MRBP_AT[0] + 44, MRBP_AT[1] + 44)
    bc = (BC_AT[0] + 44, BC_AT[1] + 44)
    M.rot_paste(p, spr["needle_white"], C.SMALL_NEEDLE["piv"], mc, C.dial_angle(MRBP, 5.0))
    M.rot_paste(p, spr["needle_red"], C.SMALL_NEEDLE["piv"], mc, C.dial_angle(MRBP, 9.4))
    M.centred(p, spr["hub_small"], mc)
    M.rot_paste(p, spr["needle_white"], C.SMALL_NEEDLE["piv"], bc, C.dial_angle(BC, 0.0))
    M.centred(p, spr["hub_small"], bc)
    lever = 0.35
    M.centred(p, s3["handle_ajo"], (LEV_AJO_X, AJO_Y_ZERO - lever * (AJO_Y_ZERO - AJO_Y_P100)))
    M.centred(p, s3["handle"], (LEV_SUUNTA_X, SUUNTA_Y[0]))
    M.centred(p, s3["knob"], (BRAKE_X0, BRAKE_Y))
    for i, lm in enumerate(SM3_LAMPS):
        if lm[0] in ("VIRR", "TILT"):
            sp = s3["lamp_on_%d" % i]
            p.paste(sp, lamp_pos(i), key_mask(sp))
    tx, ty = JKV_AT[0] + C.JKV_TEXT[0], JKV_AT[1] + C.JKV_TEXT[1]
    for row, line in ((0, "NOP.RAJ."), (2, "TAV  160"), (4, "S   220")):
        for col, ch in enumerate(line):
            if ch != " ":
                p.paste(st["dot_cells"][ch], (tx + col * 12, ty + row * 16))
    x0 = JKV_AT[0] + C.JKV_SEG[0] + 2
    y0 = JKV_AT[1] + C.JKV_SEG[1] + 1
    for i, ch in enumerate("1850".rjust(C.JKV_SEG_N)):
        p.paste(st["seg_cells"][("seg_red", ch)], (x0 + i * 16, y0))
    yel = (255, 216, 74)
    lines = [("09:31:05", yel), ("S 65  my\xf6h. +0:12", (255, 96, 80)), ("Seur. Lahti", yel),
             ("38.6 km  09:52  V", yel), ("Suunta E  KALL.", yel)]
    ix, iy = INFO_TEXT_AT
    for i, (line, col) in enumerate(lines):
        M.draw_text(p, st, "UI", ix, iy + i * C.INFO_LINE_PITCH, line, col)
    screen = Image.new("RGB", (800, 600))
    screen.paste(st["mock_world"], (0, 0))
    screen.paste(p, (0, 400))
    M.draw_text(screen, st, "UI_BIG", 300, 40, "Seuraava: Lahti", (255, 255, 255))
    M.draw_text(screen, st, "UI_SMALL", 6, 384, "F1 n\xe4pp\xe4imet   1x", (230, 230, 230))
    screen.save(os.path.join(PREVIEW_DIR, "mockup_sm3.png"))
    st["mockup_sm3"] = screen
