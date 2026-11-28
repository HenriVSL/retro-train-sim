"""common.py - shared helpers for the Rata art generators (A1).

Deterministic: only random.Random(seed) streams, sorted iteration, fixed fonts from /System/Library/Fonts.
Outputs: 24-bit uncompressed bottom-up BMP (BI_RGB), RGB(255,0,255) = transparent key, never anti-aliased
against the key (every keyed sprite gets a hard 1-bit mask; anti-aliasing happens only inside opaque areas).
"""
import os
import sys
import math
import glob
import random
import struct


def _ensure_pil():
    try:
        import PIL  # noqa: F401
        return
    except ImportError:
        pass
    # python3 -I drops the user site-packages where Pillow lives on this Mac: add it back explicitly
    v = "%d.%d" % sys.version_info[:2]
    home = os.path.expanduser("~")
    cands = [os.path.join(home, "Library", "Python", v, "lib", "python", "site-packages"),
             os.path.join(home, ".local", "lib", "python" + v, "site-packages")]
    for c in cands:
        if os.path.isdir(c) and c not in sys.path:
            sys.path.append(c)
    import PIL  # noqa: F401  (raises if still missing)


_ensure_pil()
from PIL import Image, ImageDraw, ImageFont, ImageChops  # noqa: E402

KEY = (255, 0, 255)
TILE = 256
CELL = 128          # layout cell at x1: a sprite inside one 128x128 cell lies inside one 256x256 tile at x2 too

# Art scale (A2): every generator lays out in x1 units and renders at S x (1 = data/art, 2 = data/art/x2).
# Read it as common.S at call time (set_scale changes it between the two passes of build_all).
S = 1

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
OUT_DIR = os.path.join(HERE, "out")
PREVIEW_DIR = os.path.join(HERE, "preview")
DATA_ART = os.path.join(ROOT, "data", "art")
DATA_TEX = os.path.join(ROOT, "data", "tex")
HEADER_PATH = os.path.join(ROOT, "win98", "art_rects.h")



def set_scale(v):
    global S
    S = int(v)


def out_dir():
    return OUT_DIR if S == 1 else os.path.join(OUT_DIR, "x%d" % S)


def data_art_dir():
    return DATA_ART if S == 1 else os.path.join(DATA_ART, "x%d" % S)


def sc(v):
    """x1 coordinate/length -> current scale."""
    return v * S


def scp(xy):
    return (xy[0] * S, xy[1] * S)


FONT_DIRS = ["/System/Library/Fonts/Supplemental", "/System/Library/Fonts", "/Library/Fonts"]


def font_path(name):
    for d in FONT_DIRS:
        p = os.path.join(d, name)
        if os.path.exists(p):
            return p
    raise IOError("font not found: %s (generators need the macOS system fonts)" % name)


_font_cache = {}


def font(name, px):
    k = (name, px)
    if k not in _font_cache:
        _font_cache[k] = ImageFont.truetype(font_path(name), px)
    return _font_cache[k]


F_TAHOMA_B = "Tahoma Bold.ttf"
F_TAHOMA = "Tahoma.ttf"
F_ARIAL_B = "Arial Bold.ttf"
F_ARIAL = "Arial.ttf"
F_NARROW_B = "Arial Narrow Bold.ttf"
F_DIN_C = "DIN Condensed Bold.ttf"
F_DIN_A = "DIN Alternate Bold.ttf"
F_VERDANA_B = "Verdana Bold.ttf"


def rng(*parts):
    """Independent deterministic stream per name (no hash(): string seeds hash via sha512 in random.seed)."""
    r = random.Random()
    r.seed("|".join(str(p) for p in parts), version=2)
    return r


def clamp8(v):
    return 0 if v < 0 else (255 if v > 255 else int(v))


def mix(a, b, t):
    return tuple(clamp8(a[i] + (b[i] - a[i]) * t) for i in range(3))


def shade(c, f):
    return tuple(clamp8(x * f) for x in c)


# ------------------------------------------------------------------ BMP writing

def bmp_bytes(img):
    img = img.convert("RGB")
    w, h = img.size
    row = (w * 3 + 3) & ~3
    pad = b"\0" * (row - w * 3)
    raw = img.tobytes()  # RGB top-down
    out = bytearray()
    for y in range(h - 1, -1, -1):
        line = raw[y * w * 3:(y + 1) * w * 3]
        # RGB -> BGR
        b = bytearray(line)
        b[0::3], b[2::3] = line[2::3], line[0::3]
        out += b + pad
    size_img = row * h
    hdr = struct.pack("<2sIHHI", b"BM", 54 + size_img, 0, 0, 54)
    info = struct.pack("<IiiHHIIiiII", 40, w, h, 1, 24, 0, size_img, 2835, 2835, 0, 0)
    return hdr + info + bytes(out)


def save_bmp(img, path):
    d = os.path.dirname(path)
    if d and not os.path.isdir(d):
        os.makedirs(d)
    with open(path, "wb") as f:
        f.write(bmp_bytes(img))


# ------------------------------------------------------------------ keyed sprites

def no_key_colour(img):
    """Replace accidental exact-key pixels in opaque content by a near colour."""
    px = img.load()
    w, h = img.size
    for y in range(h):
        for x in range(w):
            if px[x, y] == KEY:
                px[x, y] = (254, 0, 254)
    return img


def rgba_to_keyed(rgba, thr=128):
    """RGBA (straight alpha) -> RGB with a hard key mask: alpha >= thr opaque (colour kept), else KEY."""
    rgb = rgba.convert("RGB")
    no_key_colour(rgb)
    a = rgba.split()[3].point(lambda v: 255 if v >= thr else 0)
    out = Image.new("RGB", rgba.size, KEY)
    out.paste(rgb, (0, 0), a)
    return out


class SS(object):
    """Supersampled RGBA drawing surface: draw at s x, then .done() -> RGBA at 1x (premultiplied resize so
    colours don't darken at edges). Use .keyed() for a sprite with a hard mask."""

    def __init__(self, w, h, s=4, bg=(0, 0, 0, 0)):
        # coordinates stay in x1 units; the output is w*S x h*S (common.S), supersampled s times on top of that
        self.w, self.h, self.s = w * S, h * S, s * S
        self.img = Image.new("RGBA", (w * s * S, h * s * S), bg)
        self.d = ImageDraw.Draw(self.img)

    def p(self, v):
        return v * self.s

    def pt(self, x, y):
        return (x * self.s, y * self.s)

    def box(self, x0, y0, x1, y1):
        s = self.s
        return [x0 * s, y0 * s, x1 * s, y1 * s]

    def circle(self, cx, cy, r, fill=None, outline=None, width=1):
        s = self.s
        self.d.ellipse([(cx - r) * s, (cy - r) * s, (cx + r) * s, (cy + r) * s], fill=fill, outline=outline,
                       width=int(round(width * s)) if outline else 0)

    def poly(self, pts, fill):
        s = self.s
        self.d.polygon([(x * s, y * s) for (x, y) in pts], fill=fill)

    def line(self, pts, fill, width):
        s = self.s
        self.d.line([(x * s, y * s) for (x, y) in pts], fill=fill, width=max(1, int(round(width * s))))

    def rect(self, x0, y0, x1, y1, fill=None, outline=None, width=1, radius=0):
        s = self.s
        if radius > 0:
            self.d.rounded_rectangle([x0 * s, y0 * s, x1 * s - 1, y1 * s - 1], radius=radius * s, fill=fill,
                                     outline=outline, width=int(round(width * s)) if outline else 0)
        else:
            self.d.rectangle([x0 * s, y0 * s, x1 * s - 1, y1 * s - 1], fill=fill, outline=outline,
                             width=int(round(width * s)) if outline else 0)

    def text(self, x, y, txt, fnt_name, px, fill, anchor="mm"):
        f = font(fnt_name, int(round(px * self.s)))
        self.d.text((x * self.s, y * self.s), txt, font=f, fill=fill, anchor=anchor)

    def done(self):
        if self.img.size == (self.w, self.h):
            return self.img.copy()
        im = self.img.convert("RGBa").resize((self.w, self.h), Image.BOX)
        return im.convert("RGBA")

    def keyed(self, thr=128):
        return rgba_to_keyed(self.done(), thr)

    def opaque(self, bg=(0, 0, 0)):
        im = self.done()
        base = Image.new("RGBA", im.size, bg + (255,))
        base.alpha_composite(im)
        return base.convert("RGB")


def text_1bit(txt, fnt_name, px, colour=(255, 255, 255)):
    """Hinted, non-anti-aliased TrueType text -> (RGBA image cropped to ink, offset x, offset y from pen-top)."""
    f = font(fnt_name, px)
    asc, desc = f.getmetrics()
    w = int(f.getlength(txt)) + px * 2 + 8
    h = asc + desc + px + 8
    m = Image.new("L", (w, h), 0)
    d = ImageDraw.Draw(m)
    d.fontmode = "1"
    d.text((px, 4), txt, font=f, fill=255)
    bb = m.getbbox()
    if not bb:
        return None, 0, 0
    m = m.crop(bb)
    im = Image.new("RGBA", m.size, colour + (0,))
    im.putalpha(m)
    return im, bb[0] - px, bb[1] - 4


def outline_rgba(im, colour=(0, 0, 0), r=1):
    """Add a hard r-pixel outline around the opaque pixels of a 1-bit RGBA sprite (pads by r)."""
    w, h = im.size
    a = im.split()[3]
    big = Image.new("L", (w + 2 * r, h + 2 * r), 0)
    for dy in range(-r, r + 1):
        for dx in range(-r, r + 1):
            big = ImageChops.lighter(big, _shift(a, dx + r, dy + r, w + 2 * r, h + 2 * r))
    out = Image.new("RGBA", big.size, colour + (0,))
    out.putalpha(big)
    out.alpha_composite(im, (r, r))
    return out


def _shift(a, ox, oy, w, h):
    m = Image.new("L", (w, h), 0)
    m.paste(a, (ox, oy))
    return m


def dilate_mask(a, r, round_=True):
    """Hard dilation of an L mask by r px (disc kernel when round_)."""
    w, h = a.size
    big = Image.new("L", (w + 2 * r, h + 2 * r), 0)
    for dy in range(-r, r + 1):
        for dx in range(-r, r + 1):
            if round_ and dx * dx + dy * dy > r * r + r:
                continue
            big = ImageChops.lighter(big, _shift(a, dx + r, dy + r, w + 2 * r, h + 2 * r))
    return big


GLYPH_FIT = {"shifted": 0, "clipped_px": 0}


def glyph_scaled(ch, fnt_name, px, outline, box, aa=True, colour=(255, 255, 255)):
    """Native S x rendering of a glyph whose x1 table entry is box = (w, h, ox, oy) (ox/oy = where the x1 sprite is
    drawn relative to the pen / line top; the x1 ink sits `outline` px inside the sprite, plus the 1-px glyph pad).
    Returns an RGBA image of exactly (w*S, h*S) with the S x glyph placed so that it lands where the x1 glyph
    does, scaled. UI fonts (outline > 0): anti-aliased white ink inside a hard black S*outline outline (AA only
    against the outline, never against the key). Sign fonts (outline 0): hinted 1-bit."""
    w1, h1, ox1, oy1 = box
    W, H = w1 * S, h1 * S
    f = font(fnt_name, px * S)
    P = px * S
    cw = int(f.getlength(ch)) + 3 * P + 8
    chh = f.getmetrics()[0] + f.getmetrics()[1] + 2 * P + 8
    m = Image.new("L", (cw, chh), 0)
    d = ImageDraw.Draw(m)
    if not aa or outline == 0:
        d.fontmode = "1"
    d.text((P, P), ch, font=f, fill=255)
    bb = m.getbbox()
    out = Image.new("RGBA", (W, H), colour + (0,))
    if not bb:
        return out
    m = m.crop(bb)
    ink_ox, ink_oy = bb[0] - P, bb[1] - P
    o2 = outline * S
    if outline:
        hard = m.point(lambda v: 255 if v >= 40 else 0)
        mask = dilate_mask(hard, o2)
        rgb = Image.new("RGB", mask.size, (0, 0, 0))
        white = Image.new("RGB", m.size, colour)
        rgb.paste(white, (o2, o2), m)
        spr = rgb.convert("RGBA")
        spr.putalpha(mask)
    else:
        mask = m.point(lambda v: 255 if v >= 128 else 0)
        spr = Image.new("RGBA", m.size, colour + (0,))
        spr.putalpha(mask)
    # x1: sprite top-left drawn at pen + ox1 (ox1 includes the -1 pad); the x1 ink is displayed at pen + ink_ox1 + outline
    # with ink_ox1 = ox1 + 1. At S x the outlined sprite's top-left goes to pen + ink_ox (its ink then at + o2).
    dx = ink_ox - S * ox1
    dy = ink_oy - S * oy1
    sw, sh = spr.size
    nx = min(max(dx, 0), W - sw) if sw <= W else dx
    ny = min(max(dy, 0), H - sh) if sh <= H else dy
    if (nx, ny) != (dx, dy):
        GLYPH_FIT["shifted"] += 1
    full = Image.new("RGBA", (W + 2 * sw, H + 2 * sh), colour + (0,))
    full.paste(spr, (nx + sw, ny + sh))
    a_all = sum(1 for v in spr.split()[3].getdata() if v)
    out = full.crop((sw, sh, sw + W, sh + H))
    a_in = sum(1 for v in out.split()[3].getdata() if v)
    GLYPH_FIT["clipped_px"] += a_all - a_in
    return out


def paste_s(sheet, im, xy):
    """Paste a sprite rendered at S x at the x1 position xy; returns the x1 rect."""
    w, h = im.size
    assert w % S == 0 and h % S == 0, (w, h, S)
    sheet.paste(im, (xy[0] * S, xy[1] * S))
    return (xy[0], xy[1], w // S, h // S)


class PD(object):
    """ImageDraw taking x1 pixel coordinates, scaled to common.S. At S == 1 it makes exactly the original calls
    (byte-identical x1 output)."""

    def __init__(self, im):
        self.d = ImageDraw.Draw(im)

    def rectangle(self, box, **kw):
        if S == 1:
            self.d.rectangle(box, **kw)
            return
        x0, y0, x1, y1 = box
        self.d.rectangle([x0 * S, y0 * S, x1 * S + S - 1, y1 * S + S - 1], **kw)

    def line(self, pts, **kw):
        if S == 1:
            self.d.line(pts, **kw)
            return
        wd = max(1, kw.pop("width", 1))
        if len(pts) == 2 and (pts[0][0] == pts[1][0] or pts[0][1] == pts[1][1]) and wd == 1:
            (ax, ay), (bx, by) = pts
            self.rectangle([min(ax, bx), min(ay, by), max(ax, bx), max(ay, by)], **kw)
            return
        o = (S - 1) / 2.0
        self.d.line([(x * S + o, y * S + o) for (x, y) in pts], width=wd * S, **kw)

    def ellipse(self, box, **kw):
        if S == 1:
            self.d.ellipse(box, **kw)
            return
        x0, y0, x1, y1 = box
        self.d.ellipse([x0 * S, y0 * S, x1 * S + S - 1, y1 * S + S - 1], **kw)


# ------------------------------------------------------------------ 5x7 dot font (JKV, lamp legends)

FONT5X7 = {
    "A": "01110 10001 10001 11111 10001 10001 10001", "B": "11110 10001 10001 11110 10001 10001 11110",
    "C": "01110 10001 10000 10000 10000 10001 01110", "D": "11100 10010 10001 10001 10001 10010 11100",
    "E": "11111 10000 10000 11110 10000 10000 11111", "F": "11111 10000 10000 11110 10000 10000 10000",
    "G": "01110 10001 10000 10111 10001 10001 01111", "H": "10001 10001 10001 11111 10001 10001 10001",
    "I": "01110 00100 00100 00100 00100 00100 01110", "J": "00111 00010 00010 00010 00010 10010 01100",
    "K": "10001 10010 10100 11000 10100 10010 10001", "L": "10000 10000 10000 10000 10000 10000 11111",
    "M": "10001 11011 10101 10101 10001 10001 10001", "N": "10001 10001 11001 10101 10011 10001 10001",
    "O": "01110 10001 10001 10001 10001 10001 01110", "P": "11110 10001 10001 11110 10000 10000 10000",
    "Q": "01110 10001 10001 10001 10101 10010 01101", "R": "11110 10001 10001 11110 10100 10010 10001",
    "S": "01111 10000 10000 01110 00001 00001 11110", "T": "11111 00100 00100 00100 00100 00100 00100",
    "U": "10001 10001 10001 10001 10001 10001 01110", "V": "10001 10001 10001 10001 10001 01010 00100",
    "W": "10001 10001 10001 10101 10101 10101 01010", "X": "10001 10001 01010 00100 01010 10001 10001",
    "Y": "10001 10001 10001 01010 00100 00100 00100", "Z": "11111 00001 00010 00100 01000 10000 11111",
    "\xc4": "01010 00000 01110 10001 11111 10001 10001", "\xd6": "01010 00000 01110 10001 10001 10001 01110",
    "\xc5": "00100 01010 01110 10001 11111 10001 10001",
    "0": "01110 10001 10011 10101 11001 10001 01110", "1": "00100 01100 00100 00100 00100 00100 01110",
    "2": "01110 10001 00001 00010 00100 01000 11111", "3": "11111 00010 00100 00010 00001 10001 01110",
    "4": "00010 00110 01010 10010 11111 00010 00010", "5": "11111 10000 11110 00001 00001 10001 01110",
    "6": "00110 01000 10000 11110 10001 10001 01110", "7": "11111 00001 00010 00100 01000 01000 01000",
    "8": "01110 10001 10001 01110 10001 10001 01110", "9": "01110 10001 10001 01111 00001 00010 01100",
    ".": "00000 00000 00000 00000 00000 01100 01100", "-": "00000 00000 00000 11111 00000 00000 00000",
    ":": "00000 01100 01100 00000 01100 01100 00000", "/": "00000 00001 00010 00100 01000 10000 00000",
    "+": "00000 00100 00100 11111 00100 00100 00000", "%": "11000 11001 00010 00100 01000 10011 00011",
    "=": "00000 00000 11111 00000 11111 00000 00000", "?": "01110 10001 00001 00010 00100 00000 00100",
    "!": "00100 00100 00100 00100 00100 00000 00100", ">": "01000 00100 00010 00001 00010 00100 01000",
    "<": "00010 00100 01000 10000 01000 00100 00010", "(": "00010 00100 01000 01000 01000 00100 00010",
    ")": "01000 00100 00010 00010 00010 00100 01000", ",": "00000 00000 00000 00000 01100 00100 01000",
    "*": "00000 10101 01110 11111 01110 10101 00000", "#": "01010 01010 11111 01010 11111 01010 01010",
    " ": "00000 00000 00000 00000 00000 00000 00000",
}


def font5x7_rows(ch):
    return [[c == "1" for c in row] for row in FONT5X7[ch].split()]


# ------------------------------------------------------------------ sheet packing (tile-aware)

class Packer(object):
    """Shelf packer for a sheet `cols` 256x256 tiles wide, in x1 units. A2: it packs into 128x128 CELLS (2 per tile
    edge), so no sprite crosses a 128 line at x1 = no sprite crosses a 256 tile edge in the x2 sheet. pad = gap
    around sprites (key colour). reserve(x, y, w, h) keeps a hand-placed rect free (big / split sprites)."""

    def __init__(self, cols, pad=2, cell=CELL):
        self.cell = cell
        self.cols = cols * (TILE // cell)
        self.pad = pad
        self.tile = 0
        self.x = pad
        self.y = pad
        self.shelf_h = 0
        self.max_tile = 0
        self.reserved = []

    def reserve(self, x, y, w, h):
        self.reserved.append((x, y, w, h))
        cx, cy = x // self.cell, y // self.cell
        self.max_tile = max(self.max_tile, ((y + h - 1) // self.cell) * self.cols + (x + w - 1) // self.cell,
                            cy * self.cols + cx)

    def new_tile(self):
        self.tile += 1
        self.x = self.pad
        self.y = self.pad
        self.shelf_h = 0

    def _hit(self, x, y, w, h):
        p = self.pad
        for (rx, ry, rw, rh) in self.reserved:
            if x < rx + rw + p and rx < x + w + p and y < ry + rh + p and ry < y + h + p:
                return (rx, ry, rw, rh)
        return None

    def place(self, w, h):
        c = self.cell
        if w + 2 * self.pad > c or h + 2 * self.pad > c:
            raise ValueError("sprite %dx%d too big for a %d cell (place it by hand + reserve)" % (w, h, c))
        while True:
            if self.x + w + self.pad > c:
                self.x = self.pad
                self.y += self.shelf_h + self.pad
                self.shelf_h = 0
            if self.y + h + self.pad > c:
                self.new_tile()
                continue
            tx = (self.tile % self.cols) * c
            ty = (self.tile // self.cols) * c
            hit = self._hit(tx + self.x, ty + self.y, w, h)
            if hit:
                nx = hit[0] + hit[2] + self.pad - tx
                if nx <= self.x:
                    nx = self.x + 1
                self.x = nx
                continue
            pos = (tx + self.x, ty + self.y)
            self.x += w + self.pad
            if h > self.shelf_h:
                self.shelf_h = h
            self.max_tile = max(self.max_tile, self.tile)
            return pos

    def size(self):
        rows = self.max_tile // self.cols + 1
        return (self.cols * self.cell, rows * self.cell)


def check_in_tile(name, x, y, w, h):
    if x // TILE != (x + w - 1) // TILE or y // TILE != (y + h - 1) // TILE:
        raise ValueError("%s (%d,%d %dx%d) crosses a 256x256 tile edge" % (name, x, y, w, h))


def in_cell(x, y, w, h):
    """True when the x1 rect lies in one 128x128 cell (= in one 256 tile of the x2 sheet)."""
    return x // CELL == (x + w - 1) // CELL and y // CELL == (y + h - 1) // CELL


X2_OVERSIZE = []    # (name, x, y, w, h) of x1 sprites that span 256 tiles at x2 (listed in the header + report)


# ------------------------------------------------------------------ header registry

class Header(object):
    """Collects C declarations in order; build_all writes them to win98/art_rects.h."""

    def __init__(self):
        self.parts = []
        self.names = set()

    def _name(self, n):
        if n in self.names:
            raise ValueError("duplicate header name " + n)
        self.names.add(n)

    def section(self, title, text=None):
        s = "\n/* " + "=" * 100 + "\n   " + title
        if text:
            s += "\n" + "\n".join("   " + t for t in text.strip("\n").split("\n"))
        s += "\n   " + "=" * 100 + " */\n"
        self.parts.append(s)

    def comment(self, text):
        self.parts.append("/* " + text + " */\n")

    def define(self, name, value, comment=None):
        self._name(name)
        s = "#define %-40s %s" % (name, value)
        if comment:
            s += "  /* %s */" % comment
        self.parts.append(s + "\n")

    def rect(self, name, r, comment=None, tile_check=True):
        self._name(name)
        x, y, w, h = r
        if tile_check:
            check_in_tile(name, x, y, w, h)
            if not in_cell(x, y, w, h):
                X2_OVERSIZE.append((name, x, y, w, h))
        s = "static const ArtRect %-36s = { %4d, %4d, %4d, %4d };" % (name, x, y, w, h)
        if comment:
            s += "  /* %s */" % comment
        self.parts.append(s + "\n")

    def raw(self, text):
        self.parts.append(text)

    def rect_array(self, name, rects, comment=None, tile_check=True):
        self._name(name)
        s = "static const ArtRect %s[%d] = {" % (name, len(rects))
        if comment:
            s += "  /* %s */" % comment
        s += "\n"
        for i, r in enumerate(rects):
            if tile_check:
                check_in_tile("%s[%d]" % (name, i), *r)
                if not in_cell(*r):
                    X2_OVERSIZE.append(("%s[%d]" % (name, i),) + tuple(r))
            s += "    { %4d, %4d, %4d, %4d },\n" % tuple(r)
        s += "};\n"
        self.parts.append(s)

    def point_array(self, name, pts, comment=None):
        self._name(name)
        s = "static const ArtPoint %s[%d] = {" % (name, len(pts))
        if comment:
            s += "  /* %s */" % comment
        s += "\n    "
        s += ", ".join("{ %d, %d }" % p for p in pts)
        s += "\n};\n"
        self.parts.append(s)

    def short_array(self, name, vals, comment=None):
        self._name(name)
        s = "static const short %s[%d] = { %s };" % (name, len(vals), ", ".join(str(v) for v in vals))
        if comment:
            s += "  /* %s */" % comment
        self.parts.append(s + "\n")

    def glyph_table(self, name, glyphs, comment=None):
        """glyphs: dict code(0..255) -> (x, y, w, h, ox, oy, adv)."""
        self._name(name)
        s = "static const ArtGlyph %s[256] = {" % name
        if comment:
            s += "  /* %s */" % comment
        s += "\n"
        for c in range(256):
            g = glyphs.get(c)
            if g:
                check_in_tile("%s[%d]" % (name, c), g[0], g[1], max(1, g[2]), max(1, g[3]))
                if not in_cell(g[0], g[1], max(1, g[2]), max(1, g[3])):
                    raise ValueError("glyph %s[%d] crosses a 128 cell (x2 tile edge)" % (name, c))
                lab = chr(c) if 32 < c < 127 and chr(c) not in "\\*/" else "0x%02x" % c
                s += "    { %4d, %4d, %3d, %3d, %3d, %3d, %3d },  /* %s */\n" % (g + (lab,))
            else:
                s += "    { 0, 0, 0, 0, 0, 0, 0 },\n"
        s += "};\n"
        self.parts.append(s)

    def text(self):
        return "".join(self.parts)


HDR = Header()


# ------------------------------------------------------------------ previews

def checker(w, h, a=(70, 74, 80), b=(96, 100, 106), n=8):
    im = Image.new("RGB", (w, h), a)
    d = ImageDraw.Draw(im)
    for y in range(0, h, n):
        for x in range(0, w, n):
            if ((x // n) + (y // n)) & 1:
                d.rectangle([x, y, x + n - 1, y + n - 1], fill=b)
    return im


def key_mask(img):
    """L mask: 255 where not key."""
    r, g, b = img.split()
    m = Image.new("L", img.size, 0)
    px = img.load()
    mp = m.load()
    w, h = img.size
    for y in range(h):
        for x in range(w):
            if px[x, y] != KEY:
                mp[x, y] = 255
    return m


def preview_sheet(img, path, scale=1, grid=True, label=None):
    if S != 1:
        return      # previews only for the x1 pass (A2 adds an x1-vs-x2 comparison in gen_help)
    w, h = img.size
    bg = checker(w, h)
    bg.paste(img, (0, 0), key_mask(img))
    if grid:
        d = ImageDraw.Draw(bg)
        for x in range(TILE, w, TILE):
            d.line([(x, 0), (x, h)], fill=(0, 200, 255))
        for y in range(TILE, h, TILE):
            d.line([(0, y), (w, y)], fill=(0, 200, 255))
    if scale != 1:
        bg = bg.resize((w * scale, h * scale), Image.NEAREST)
    if not os.path.isdir(PREVIEW_DIR):
        os.makedirs(PREVIEW_DIR)
    bg.save(path if os.path.isabs(path) else os.path.join(PREVIEW_DIR, path))


def paste_keyed(dst, src, xy):
    """Paste an RGB sprite with the key as transparency."""
    dst.paste(src, xy, key_mask(src))
