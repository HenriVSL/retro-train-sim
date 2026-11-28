"""gen_signs.py - signs.bmp: Finnish lineside signs (RATO 17 shapes/colours, see ART_NOTES.md), blank faces with
text boxes for the numbers/names the front end composes, complete stop marks, and the sign fonts:
SIGN_DIGITS (single digit on T-101), SIGN_DIGITS_N (two digits on T-101), SIGN_DIGITS_S (T-102), NARROW (station names, abbreviations,
km numbers, T-109 metres). All font glyphs are white on key: tint while copying (black on white signs, white on
blue boards).
"""
import os
import common
from common import out_dir, paste_s
from common import (Image, SS, KEY, HDR, Packer, rgba_to_keyed, save_bmp, preview_sheet, OUT_DIR,
                    F_ARIAL_B, F_NARROW_B)
from gen_fonts import make_font, GPAD

SIGN_RED = (214, 22, 28)
SIGN_WHITE = (246, 246, 242)
SIGN_BLACK = (16, 16, 16)
SIGN_ORANGE = (240, 104, 18)
SIGN_BLUE = (8, 78, 166)
BOARD_BLUE = (14, 52, 128)

NAMES_CHARS = ([chr(c) for c in range(32, 127)] + [chr(c) for c in (0xC4, 0xC5, 0xD6, 0xE4, 0xE5, 0xF6, 0xDC,
                                                                     0xFC, 0xC9, 0xE9)])


def t101():
    ss = SS(64, 64)
    ss.circle(32, 32, 31.6, fill=SIGN_RED + (255,))
    ss.circle(32, 32, 25.6, fill=SIGN_WHITE + (255,))
    return ss.keyed()


def t102():
    ss = SS(64, 58)
    # rounded triangle, point up
    def tri(inset, col):
        import math
        cx, top, bot, half = 32, 1.5 + inset * 2.0, 56.5 - inset, 30.5 - inset * 1.73
        ss.poly([(cx, top), (cx + half, bot), (cx - half, bot)], col + (255,))
    tri(0, SIGN_RED)
    tri(6.0, SIGN_WHITE)
    return ss.keyed()


def plate(w, h, border, bg, bcol, radius=2):
    ss = SS(w, h)
    ss.rect(0, 0, w, h, fill=bcol + (255,), radius=radius)
    if border:
        ss.rect(border, border, w - border, h - border, fill=bg + (255,), radius=max(0, radius - 1))
    return ss.keyed()


def t115():
    ss = SS(64, 64)
    ss.circle(32, 32, 31.6, fill=SIGN_RED + (255,))
    ss.circle(32, 32, 25.6, fill=SIGN_WHITE + (255,))
    ss.text(32, 33, "JKV", F_ARIAL_B, 19, SIGN_RED + (255,))
    return ss.keyed()


def t164():
    ss = SS(64, 64)
    ss.rect(0, 0, 64, 64, fill=SIGN_BLACK + (255,), radius=6)
    ss.rect(4, 4, 60, 60, fill=SIGN_ORANGE + (255,), radius=3)
    return ss.keyed()


def t165_stripe():
    ss = SS(64, 64)
    ss.poly([(4, 56.5), (7.5, 60), (60, 7.5), (56.5, 4)], SIGN_BLACK + (255,))
    return ss.keyed()


def t166():
    ss = SS(32, 224)
    ss.rect(0, 0, 32, 224, fill=SIGN_BLUE + (255,), radius=3)
    return ss.keyed()


def station_board():
    ss = SS(240, 44)
    ss.rect(0, 0, 240, 44, fill=BOARD_BLUE + (255,), radius=2)
    ss.rect(2.5, 2.5, 237.5, 41.5, fill=(236, 236, 236, 255), radius=1.5)
    ss.rect(4, 4, 236, 40, fill=BOARD_BLUE + (255,), radius=1)
    return ss.keyed()


def stop_mark(glyph):
    ss = SS(28, 84)
    ss.rect(0, 0, 28, 84, fill=SIGN_BLUE + (255,), radius=3)
    ss.text(14, 43, glyph, F_ARIAL_B, 34, (250, 250, 250, 255))
    return ss.keyed()


def warn_sign():
    # GUESS (ART_NOTES): yleinen varoitusmerkki drawn as a white board, black border, black "V" (old whistle sign)
    ss = SS(40, 48)
    ss.rect(0, 0, 40, 48, fill=SIGN_BLACK + (255,), radius=2)
    ss.rect(3, 3, 37, 45, fill=SIGN_WHITE + (255,), radius=1)
    ss.text(20, 25, "V", F_ARIAL_B, 30, SIGN_BLACK + (255,))
    return ss.keyed()


def back_round():
    ss = SS(64, 64)
    ss.circle(32, 32, 31.6, fill=(86, 88, 92, 255))
    ss.circle(32, 32, 28.5, fill=(124, 126, 130, 255))
    ss.rect(29, 6, 35, 58, fill=(96, 98, 102, 255))
    return ss.keyed()


def back_plate():
    ss = SS(32, 32)
    ss.rect(0, 0, 32, 32, fill=(96, 98, 102, 255), radius=2)
    ss.rect(2, 2, 30, 30, fill=(126, 128, 132, 255), radius=1)
    return ss.keyed()


# name -> (builder, text box (x,y,w,h) inside the sprite or None, text colour, font, comment)
BLANKS = [
    ("STATION_BOARD", station_board, (8, 6, 224, 32), "white", "NARROW", "platform name board (blue, white rim)"),
    ("T101", t101, (17, 13, 30, 38), "black", "SIGN_DIGITS", "speed sign: km/h / 10 (1 digit; 2 digits: SIGN_DIGITS_N)"),
    ("T102", t102, (18, 28, 28, 23), "black", "SIGN_DIGITS_S", "advance sign (white triangle, red rim)"),
    ("T115", t115, None, None, None, "JKV speed sign, complete"),
    ("T164", t164, (6, 16, 52, 32), "black", "NARROW", "station limit: station abbreviation (e.g. Krs)"),
    ("T165_STRIPE", t165_stripe, None, None, None, "overlay drawn on a T164 after the text = T-165 (guess)"),
    ("T109", lambda: plate(64, 24, 2, SIGN_WHITE, SIGN_BLACK), (4, 3, 56, 18), "black", "NARROW",
     "distance plate under T102, metres"),
    ("KMPOST", lambda: plate(40, 24, 2, SIGN_WHITE, SIGN_BLACK), (3, 3, 34, 18), "black", "NARROW",
     "km post plate: km number"),
    ("WARN", warn_sign, None, None, None, "general warning sign (guess)"),
    ("BACK_ROUND", back_round, None, None, None, "back of round signs"),
    ("BACK_PLATE", back_plate, None, None, None, "back of plates/boards (stretch)"),
    ("T166", t166, (2, 6, 28, 212), "white", "NARROW", "platform advance board: letters stacked vertically, centred"),
]
STOP_MARKS = ["P", "1", "2", "3", "4"]

# A2: sprites over 128 px (x1) are placed by hand so that a split line falls on a 128 line: each half is then inside
# one 256 tile of the x2 sheet (new header names *_L/_R, *_TOP/_BOT; the whole rect stays for x1 use).
FIXED = {"STATION_BOARD": (8, 4), "T166": (260, 16)}
SPLITS = {"STATION_BOARD": ("x", 128, ("L", "R")), "T166": ("y", 128, ("TOP", "BOT"))}


def split_rects(r, axis, at):
    x, y, w, h = r
    if axis == "x":
        return (x, y, at - x, h), (at, y, x + w - at, h)
    return (x, y, w, at - y), (x, at, w, y + h - at)


def build(state):
    S = common.S
    x1 = state.get("x1")
    sheet = Image.new("RGB", (512 * S, 1024 * S), KEY)
    packer = Packer(cols=2, pad=2)
    rects = {}
    sprites = {}
    for name, fn, box, tcol, fnt, cmt in BLANKS:
        if name in FIXED:
            im = fn()
            packer.reserve(FIXED[name][0], FIXED[name][1], im.size[0] // S, im.size[1] // S)
    for name, fn, box, tcol, fnt, cmt in BLANKS:
        im = fn()
        if name in FIXED:
            x, y = FIXED[name]
        else:
            x, y = packer.place(im.size[0] // S, im.size[1] // S)
        rects[name] = paste_s(sheet, im, (x, y))
        sprites[name] = im
    for g in STOP_MARKS:
        im = stop_mark(g)
        x, y = packer.place(im.size[0] // S, im.size[1] // S)
        rects["STOP_" + g] = paste_s(sheet, im, (x, y))
        sprites["STOP_" + g] = im
    fonts = {}

    def ref(n):
        return x1["sign_fonts"][n][:3] if x1 else None
    g, lh, asc = make_font(sheet, packer, F_ARIAL_B, 52, [str(i) for i in range(10)] + [" "], ref=ref("SIGN_DIGITS"))
    fonts["SIGN_DIGITS"] = (g, lh, asc, "Arial Bold 52px: single digit on T-101 / T-102")
    g, lh, asc = make_font(sheet, packer, F_NARROW_B, 46, [str(i) for i in range(10)] + [" "],
                           ref=ref("SIGN_DIGITS_N"))
    fonts["SIGN_DIGITS_N"] = (g, lh, asc, "Arial Narrow Bold 46px: two-digit numbers on T-101 / T-102")
    g, lh, asc = make_font(sheet, packer, F_ARIAL_B, 30, [str(i) for i in range(10)] + [" "], ref=ref("SIGN_DIGITS_S"))
    fonts["SIGN_DIGITS_S"] = (g, lh, asc, "Arial Bold 30px: digits on T-102 (2 digits: squeeze the advance)")
    g, lh, asc = make_font(sheet, packer, F_NARROW_B, 26, NAMES_CHARS, ref=ref("NARROW"))
    fonts["NARROW"] = (g, lh, asc, "Arial Narrow Bold 26px: station names, abbreviations, km, metres")
    w, h = x1["signs"].size if x1 else packer.size()
    sheet = sheet.crop((0, 0, w * S, h * S))
    save_bmp(sheet, os.path.join(out_dir(), "signs.bmp"))
    preview_sheet(sheet, "signs.png", scale=2)
    state["signs"] = sheet
    state["signs_rects"] = rects
    state["signs_sprites"] = sprites
    state["sign_fonts"] = fonts
    state["sign_boxes"] = dict((b[0], b[2]) for b in BLANKS)

    H = HDR
    H.section("signs.bmp  (%dx%d, keyed) - lineside signs (RATO 17) + sign fonts" % (w, h),
              """Blank faces: compose the number/name into a copy of the face (CPU, then tex_add) or draw glyph quads on top:
centre the text in ART_SIGNS_<NAME>_TEXT (box inside the sprite). Glyphs are WHITE: tint black on white/orange signs,
keep white on blue boards. Vertical centring: use ART_FONT_<F>_CAP_TOP / _CAP_H (ink of the digits / capitals,
relative to the line top). T-166: stack the letters of the stop name top to bottom, centred, pitch
ART_FONT_NARROW_CAP_H + 4 (uppercase first letter, rest lowercase as on the real boards, or all caps if too long).
Stop marks (T-271 P, T-272 1-4) and T-115 are complete sprites. Sizes in metres: ART_NOTES.md.""")
    for name, fn, box, tcol, fnt, cmt in BLANKS:
        H.rect("ART_SIGNS_" + name, rects[name], cmt)
        if name in SPLITS:
            axis, at, (na, nb) = SPLITS[name]
            ra, rb = split_rects(rects[name], axis, at)
            H.rect("ART_SIGNS_%s_%s" % (name, na), ra, "A2: %s part for x2 (whole rect spans x2 tiles)" %
                   ("left" if axis == "x" else "top"))
            H.rect("ART_SIGNS_%s_%s" % (name, nb), rb, "A2: %s part for x2" % ("right" if axis == "x" else "bottom"))
        if box:
            H.rect("ART_SIGNS_%s_TEXT" % name, box, "text box inside the sprite; %s text, font %s" % (tcol, fnt),
                   tile_check=False)
    for gch in STOP_MARKS:
        H.rect("ART_SIGNS_STOP_" + gch, rects["STOP_" + gch],
               "T-271 stop mark P" if gch == "P" else "T-272 train length mark %s (x100 m)" % gch)
    for fname in ("SIGN_DIGITS", "SIGN_DIGITS_N", "SIGN_DIGITS_S", "NARROW"):
        g, lh, asc, cmt = fonts[fname]
        ref = g[ord("0")] if fname != "NARROW" else g[ord("H")]
        H.comment("ART_FONT_%s: %s" % (fname, cmt))
        H.define("ART_FONT_%s_LINE" % fname, lh)
        H.define("ART_FONT_%s_ASCENT" % fname, asc)
        H.define("ART_FONT_%s_CAP_TOP" % fname, ref[5] + GPAD, "ink top of %s from the line top" %
                 ("digits" if fname != "NARROW" else "capitals"))
        H.define("ART_FONT_%s_CAP_H" % fname, ref[3] - 2 * GPAD)
        H.glyph_table("ART_FONT_" + fname, g, "x, y, w, h, ox, oy, adv")
