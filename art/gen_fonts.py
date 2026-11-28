"""gen_fonts.py - font.bmp: UI bitmap fonts (white glyphs with a hard 1-px black outline on the key colour, so they
read over the 3D view; tint with the vertex colour: white parts take the tint, the outline stays black).
Hinted, non-anti-aliased TrueType rendering (the Win98 look). Latin-1 incl. ä ö å Ä Ö Å.

Also provides make_font() used by gen_signs for the sign fonts (no outline there).
"""
import os
import common
from common import glyph_scaled, out_dir, rgba_to_keyed as _rk
from common import (Image, KEY, HDR, Packer, text_1bit, outline_rgba, rgba_to_keyed, font, save_bmp,
                    preview_sheet, OUT_DIR, F_TAHOMA_B, F_TAHOMA)

CHARSET = [chr(c) for c in range(32, 127)] + [chr(c) for c in (0xC4, 0xC5, 0xD6, 0xE4, 0xE5, 0xF6, 0xDC, 0xFC,
                                                                0xC9, 0xE9, 0xB0, 0xB7, 0xD7)]


GPAD = 1   # A2: 1 px of key around every glyph rect (x1), so the native x2 glyph has 2 px of slack each side


def make_font(sheet, packer, fname, px, chars, outline=0, extra_adv=0, colour=(255, 255, 255), ref=None):
    """Render glyphs into `sheet` via `packer`. Returns (glyph dict code -> (x,y,w,h,ox,oy,adv), line_h, ascent).
    At common.S > 1 pass ref = the x1 result: the same table is returned and every glyph is drawn natively at S x
    into the S x scaled x1 rect (glyph_scaled), so the x1 header addresses the x2 sheet when multiplied by S."""
    if common.S > 1:
        g1, line_h, asc = ref
        for code in sorted(g1):
            x, y, w, h, ox, oy, adv = g1[code]
            if w == 0:
                continue
            im = glyph_scaled(chr(code), fname, px, outline, (w, h, ox, oy), aa=True, colour=colour)
            sheet.paste(_rk(im), (x * common.S, y * common.S))
        return g1, line_h, asc
    f = font(fname, px)
    asc, desc = f.getmetrics()
    glyphs = {}
    sprites = []
    for ch in chars:
        adv = int(round(f.getlength(ch))) + extra_adv + outline   # outline sits inside the advance
        if ch == " ":
            glyphs[ord(ch)] = (0, 0, 0, 0, 0, 0, adv)
            continue
        im, ox, oy = text_1bit(ch, fname, px, colour)
        if im is None:
            continue
        if outline:
            im = outline_rgba(im, (0, 0, 0), outline)
            ox -= outline
            oy -= outline
        sprites.append((ch, im, ox, oy, adv))
    # tallest first for tidy shelves (stable order: by height then code)
    sprites.sort(key=lambda t: (-t[1].size[1], ord(t[0])))
    for ch, im, ox, oy, adv in sprites:
        x, y = packer.place(im.size[0] + 2 * GPAD, im.size[1] + 2 * GPAD)
        sheet.paste(rgba_to_keyed(im), (x + GPAD, y + GPAD))
        # rect starts `outline` px left/up of the ink; the line box is padded by `outline` on top and the pen
        # by `outline` on the left, so the stored offsets equal the plain ink offsets (minus the GPAD key border)
        glyphs[ord(ch)] = (x, y, im.size[0] + 2 * GPAD, im.size[1] + 2 * GPAD, ox + outline - GPAD,
                           oy + outline - GPAD, adv)
    return glyphs, asc + desc + 2 * outline, asc + outline


FONTS = [
    # name, ttf, px, outline, purpose
    ("UI", F_TAHOMA_B, 13, 1, "menus, info display, messages (tint amber for the info display)"),
    ("UI_SMALL", F_TAHOMA, 11, 1, "key help, small print"),
    ("UI_BIG", F_TAHOMA_B, 24, 1, "titles, report card grade, big pop-ups"),
]


def build(state):
    S = common.S
    x1 = state.get("x1")
    sheet = Image.new("RGB", (512 * S, 1024 * S), KEY)
    packer = Packer(cols=2, pad=1)
    tables = {}
    for (name, ttf, px, ol, purpose) in FONTS:
        ref = x1["font_tables"][name][:3] if x1 else None
        g, line_h, asc = make_font(sheet, packer, ttf, px, CHARSET, outline=ol, ref=ref)
        tables[name] = (g, line_h, asc, purpose, ttf, px)
    w, h = x1["font"].size if x1 else packer.size()
    sheet = sheet.crop((0, 0, w * S, h * S))
    save_bmp(sheet, os.path.join(out_dir(), "font.bmp"))
    preview_sheet(sheet, "font.png", scale=2)
    state["font"] = sheet
    state["font_tables"] = tables

    HDR.section("font.bmp  (%dx%d, keyed) - UI fonts" % (w, h),
                """White glyphs with a 1-px black outline (part of the glyph rect; ox/oy already account for it).
Tint with the vertex colour. Pen: glyph at (pen_x + ox, line_top + oy); pen_x += adv; lines ART_FONT_<F>_LINE apart.
Characters: ASCII 32-126 + Ä Å Ö ä å ö Ü ü É é ° · ×.""")
    for name in ("UI", "UI_SMALL", "UI_BIG"):
        g, line_h, asc, purpose, ttf, px = tables[name]
        HDR.comment("ART_FONT_%s: %s %dpx - %s" % (name, ttf[:-4], px, purpose))
        HDR.define("ART_FONT_%s_LINE" % name, line_h)
        HDR.define("ART_FONT_%s_ASCENT" % name, asc)
        HDR.glyph_table("ART_FONT_%s" % name, g, "x, y, w, h, ox, oy, adv")
