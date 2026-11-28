"""gen_signals.py - signals.bmp: Finnish light signal heads (front with unlit lenses, back), lit lens sprites,
additive glow sprites per colour, mast. Lamp order per RULES A1: main signal green (top), red, yellow (bottom);
distant part below (green upper-left, yellow lower-right, diagonal: GUESS, see ART_NOTES).
Lamp bits match rt_signal_lamps() (core/rt_signal.h): RED 0x01, GREEN 0x02, YELLOW 0x04, D_GREEN 0x10, D_YELLOW 0x20.
"""
import os
import math
import common
from common import out_dir, paste_s
from common import Image, SS, KEY, HDR, Packer, rgba_to_keyed, save_bmp, preview_sheet, OUT_DIR, mix

B_RED, B_GREEN, B_YELLOW, B_DGREEN, B_DYELLOW = 0x01, 0x02, 0x04, 0x10, 0x20
LIT = {"red": (255, 52, 40), "green": (60, 255, 150), "yellow": (255, 206, 50), "white": (240, 244, 255)}
UNLIT = {"red": (46, 12, 12), "green": (10, 40, 28), "yellow": (46, 36, 10)}
BIT_COL = {B_RED: "red", B_GREEN: "green", B_YELLOW: "yellow", B_DGREEN: "green", B_DYELLOW: "yellow"}

HEADS = {
    # name: (w, h, [(bit, x, y, r)])
    "MAIN": (30, 70, [(B_GREEN, 15, 13, 8), (B_RED, 15, 35, 8), (B_YELLOW, 15, 57, 8)]),
    "COMBINED": (34, 112, [(B_GREEN, 17, 13, 8), (B_RED, 17, 35, 8), (B_YELLOW, 17, 57, 8),
                           (B_DGREEN, 10, 80, 7), (B_DYELLOW, 24, 99, 7)]),
    "DISTANT": (34, 50, [(B_DGREEN, 10, 14, 7), (B_DYELLOW, 24, 34, 7)]),
}


def head(w, h, lamps, back=False):
    ss = SS(w, h)
    if back:
        ss.rect(0, 0, w, h, fill=(52, 54, 58, 255), radius=w * 0.45)
        ss.rect(2, 2, w - 2, h - 2, fill=(78, 80, 84, 255), radius=w * 0.4)
        ss.rect(w / 2.0 - 3, 6, w / 2.0 + 3, h - 6, fill=(60, 62, 66, 255), radius=2)
        return ss.keyed()
    ss.rect(0, 0, w, h, fill=(86, 88, 92, 255), radius=w * 0.45)
    ss.rect(1.2, 1.2, w - 1.2, h - 1.2, fill=(14, 14, 16, 255), radius=w * 0.42)
    for bit, x, y, r in lamps:
        col = BIT_COL[bit]
        # visor (hood) shadow above, lens, reflection
        ss.circle(x, y, r + 1.6, fill=(4, 4, 5, 255))
        ss.circle(x, y, r, fill=UNLIT[col] + (255,))
        ss.circle(x - r * 0.3, y - r * 0.35, r * 0.28, fill=mix(UNLIT[col], (200, 200, 200), 0.35) + (255,))
        ss.d.arc(ss.box(x - r - 2.5, y - r - 2.5, x + r + 2.5, y + r + 2.5), 200, 340,
                 fill=(40, 40, 44, 255), width=int(2 * ss.s))
    return ss.keyed()


def lens_lit(col, r=8):
    d = 2 * r
    ss = SS(d, d)
    c = r
    base = LIT[col]
    ss.circle(c, c, r - 0.2, fill=mix(base, (0, 0, 0), 0.25) + (255,))
    ss.circle(c, c, r * 0.8, fill=base + (255,))
    ss.circle(c, c, r * 0.45, fill=mix(base, (255, 255, 255), 0.6) + (255,))
    return ss.keyed()


def glow(col, d=32):
    """Additive glow: black background (no key) - draw with RB_ADD; black adds nothing."""
    D = d * common.S
    im = Image.new("RGB", (D, D), (0, 0, 0))
    px = im.load()
    base = LIT[col]
    c = (D - 1) / 2.0
    for y in range(D):
        for x in range(D):
            r = math.sqrt((x - c) ** 2 + (y - c) ** 2) / (D / 2.0)
            if r >= 1.0:
                continue
            k = (1.0 - r) ** 1.6
            core = max(0.0, 1.0 - r * 3.0)
            px[x, y] = tuple(int(min(255, base[i] * k + 255 * core * 0.8)) for i in range(3))
    return im


def mast():
    S = common.S
    w, h = 8 * S, 128 * S
    im = Image.new("RGB", (w, h))
    px = im.load()
    prof = [70, 104, 140, 160, 150, 128, 100, 72]
    if S > 1:   # native: smooth cylinder shading across 8S px
        p1 = prof
        prof = []
        for i in range(w):
            t = min(7.0, max(0.0, (i + 0.5) / S - 0.5))
            k = min(6, int(t))
            prof.append(int(round(p1[k] + (p1[k + 1] - p1[k]) * (t - k))))
    for y in range(h):
        for x in range(w):
            v = prof[x] - (6 if (y // 32) % 2 else 0) * 0
            px[x, y] = (v, v + 2, v + 6)
    return im


def build(state):
    S = common.S
    sheet = Image.new("RGB", (256 * S, 256 * S), KEY)
    packer = Packer(cols=1, pad=2)
    MAST_AT = (246, 0)          # A2: 8x128 = a whole 128 cell column, placed by hand
    packer.reserve(MAST_AT[0], MAST_AT[1], 8, 128)
    rects = {}
    order = []
    for name in ("COMBINED", "MAIN", "DISTANT"):
        w, h, lamps = HEADS[name]
        order.append(("HEAD_" + name, head(w, h, lamps)))
        order.append(("BACK_" + name, head(w, h, lamps, back=True)))
    order.append(("MAST", mast()))
    for col in ("red", "green", "yellow", "white"):
        order.append(("GLOW_" + col.upper(), glow(col)))
    for col in ("red", "green", "yellow"):
        order.append(("LENS_" + col.upper(), lens_lit(col)))
    sprites = {}
    for name, im in order:
        if name == "MAST":
            x, y = MAST_AT
        else:
            x, y = packer.place(im.size[0] // S, im.size[1] // S)
        rects[name] = paste_s(sheet, im, (x, y))
        sprites[name] = im
    save_bmp(sheet, os.path.join(out_dir(), "signals.bmp"))
    preview_sheet(sheet, "signals.png", scale=3)
    state["signals"] = sheet
    state["signals_rects"] = rects
    state["signals_sprites"] = sprites

    H = HDR
    H.section("signals.bmp  (256x256, keyed) - signal heads, lenses, glows, mast",
              """Head sprites show unlit lenses. For every lamp whose bit is set in rt_signal_lamps(sim_signal_aspect(..)), draw
ART_SIGNALS_LENS_<COLOUR> scaled to 2r x 2r centred on the lamp (head coords), plus, at distance, a
ART_SIGNALS_GLOW_<COLOUR> billboard (ADDITIVE blend: black background, NOT keyed) ~3-6x the lens size so the light
reads from far away. Heads face the train; use BACK_* for signals seen from behind. MAST: 8x128 galvanised pole
(stretch; head bottom about 4.5-5 m above the rail, head ~0.6 m wide for MAIN).""")
    H.define("ART_LAMP_BIT_RED", "0x01")
    H.define("ART_LAMP_BIT_GREEN", "0x02")
    H.define("ART_LAMP_BIT_YELLOW", "0x04")
    H.define("ART_LAMP_BIT_D_GREEN", "0x10")
    H.define("ART_LAMP_BIT_D_YELLOW", "0x20")
    for name, im in order:
        H.rect("ART_SIGNALS_" + name, rects[name])
    for name in ("MAIN", "COMBINED", "DISTANT"):
        w, h, lamps = HEADS[name]
        s = "static const ArtLamp ART_SIGNALS_%s_LAMPS[%d] = { %s };  /* bit, centre x, y in the head sprite, lens r */\n" % (
            name, len(lamps), ", ".join("{ 0x%02x, %d, %d, %d }" % l for l in lamps))
        H.raw(s)
        H.names.add("ART_SIGNALS_%s_LAMPS" % name)
        H.define("ART_SIGNALS_%s_NLAMPS" % name, len(lamps))
