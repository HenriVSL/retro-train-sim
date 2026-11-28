"""mk.py - shared model kit for Rata's 3D models (A3): painting canvases in metres, atlases with named regions
and swatches, closed lofts with per-face UV classification, small part helpers, neutral daylight prelight.

Built on assetkit (our copy in art/models/assetkit, from ../jet/engine/tools/assetkit 1.2). Deterministic.
Conventions (assetkit README 2): metres, +X right, +Y up, +Z forward, triangles clockwise from the front.
"""
import os
import sys
import math

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)

from assetkit import mesh as M          # noqa: E402
from assetkit import image as I         # noqa: E402
from assetkit import palette as P       # noqa: E402
from PIL import Image, ImageDraw        # noqa: E402

ROOT = os.path.dirname(os.path.dirname(HERE))

# ------------------------------------------------------------------------------------------------ colours
C = {
    "white": (236, 238, 236),
    "white_sh": (214, 218, 218),
    "vr_green": (0, 135, 70),           # VR green (2009- livery), guessed sRGB
    "vr_green_dk": (0, 96, 52),
    "hsl_purple": (128, 64, 146),       # HSL commuter purple (#8C4799-ish, kept far from the magenta key)
    "vr_red": (196, 32, 38),            # classic VR red (Dr16, old IC)
    "grey_dk": (58, 62, 66),
    "grey": (112, 116, 120),
    "grey_lt": (168, 172, 174),
    "roof": (128, 130, 132),
    "black": (24, 26, 28),
    "under": (38, 38, 40),
    "rubber": (30, 30, 32),
    "glass": (40, 52, 64),
    "glass_hi": (98, 118, 134),
    "lamp": (236, 232, 206),
    "lamp_red": (150, 30, 30),
    "steel": (150, 154, 156),
    "rust": (120, 72, 48),
    "brown": (122, 52, 36),             # VR freight wagon brown
    "tank": (52, 54, 56),
    "orange": (232, 120, 20),
    "yellow": (238, 196, 30),
    "wood": (150, 112, 70),
    "log_end": (196, 164, 116),
    "bark": (96, 78, 60),
}

# ------------------------------------------------------------------------------------------------ lighting
DAY_SUN = (255, 250, 238)
DAY_AMB = (150, 156, 168)
TRAIN_LIGHT = (0.0, 1.0, 0.0)                 # straight up: both sides and ends equal (vehicles run reversed)
OBJ_LIGHT = M.vnorm((0.35, 0.80, -0.48))       # above, right, toward the viewer at -Z (objects face -Z)


def prelight(g, light=OBJ_LIGHT, wrap=0.8, ao_height=0.0, ao_min=0.75):
    """Neutral daylight bake into vertex colours (the engine never lights static meshes)."""
    return M.prelight(g, mode="object", sun_dir=light, sun=DAY_SUN, ambient=DAY_AMB, hemi=0.35,
                      ao_height=ao_height, ao_min=ao_min, wrap=wrap)


# ------------------------------------------------------------------------------------------------ canvas
SS = 1  # canvases are already painted at high resolution; atlases downsample


class Canvas(object):
    """Painting surface in metres: x to the right, y UP from the bottom edge. ppm = pixels per metre."""

    def __init__(self, wm, hm, ppm, bg=(255, 255, 255), mode="RGB"):
        self.wm, self.hm, self.ppm = float(wm), float(hm), float(ppm)
        self.w = max(1, int(round(wm * ppm)))
        self.h = max(1, int(round(hm * ppm)))
        self.img = Image.new(mode, (self.w, self.h), bg)
        self.d = ImageDraw.Draw(self.img)

    def px(self, x, y):
        return (x * self.ppm, (self.hm - y) * self.ppm)

    def rect(self, x0, y0, x1, y1, col, outline=None, ow=0.0):
        a = self.px(min(x0, x1), max(y0, y1))
        b = self.px(max(x0, x1), min(y0, y1))
        self.d.rectangle([a[0], a[1], max(a[0], b[0] - 1), max(a[1], b[1] - 1)], fill=col)
        if outline is not None and ow > 0:
            self.frame(x0, y0, x1, y1, outline, ow)

    def frame(self, x0, y0, x1, y1, col, ow):
        self.rect(x0, y0, x1, y0 + ow, col)
        self.rect(x0, y1 - ow, x1, y1, col)
        self.rect(x0, y0, x0 + ow, y1, col)
        self.rect(x1 - ow, y0, x1, y1, col)

    def rrect(self, x0, y0, x1, y1, r, col):
        a = self.px(min(x0, x1), max(y0, y1))
        b = self.px(max(x0, x1), min(y0, y1))
        rr = max(0, int(r * self.ppm))
        self.d.rounded_rectangle([a[0], a[1], max(a[0], b[0] - 1), max(a[1], b[1] - 1)], radius=rr, fill=col)

    def poly(self, pts, col):
        self.d.polygon([self.px(x, y) for x, y in pts], fill=col)

    def line(self, pts, col, wm=0.02):
        self.d.line([self.px(x, y) for x, y in pts], fill=col, width=max(1, int(round(wm * self.ppm))))

    def ellipse(self, cx, cy, rx, ry, col, outline=None, ow=0.0):
        a = self.px(cx - rx, cy + ry)
        b = self.px(cx + rx, cy - ry)
        self.d.ellipse([a[0], a[1], b[0], b[1]], fill=col,
                       outline=outline, width=max(1, int(round(ow * self.ppm))) if outline else 0)

    def vgrad(self, x0, y0, x1, y1, ctop, cbot):
        """Vertical gradient rectangle (ctop at y1, cbot at y0)."""
        ax, ay = self.px(min(x0, x1), max(y0, y1))
        bx, by = self.px(max(x0, x1), min(y0, y1))
        ay, by = int(ay), int(by)
        n = max(1, by - ay)
        for i in range(n):
            t = i / float(max(1, n - 1))
            c = tuple(int(round(ctop[k] + (cbot[k] - ctop[k]) * t)) for k in range(3))
            self.d.line([(ax, ay + i), (bx - 1, ay + i)], fill=c)

    def glass(self, x0, y0, x1, y1, r=0.05, frame=None, fw=0.04, tint=None):
        """Tinted window: dark glass with a lighter sky reflection at the top and a soft diagonal sheen."""
        g0 = tint or C["glass"]
        if frame is not None:
            self.rrect(x0 - fw, y0 - fw, x1 + fw, y1 + fw, r + fw, frame)
        hi = tuple(min(255, int(g0[k] * 1.0 + 60)) for k in range(3))
        # gradient body
        ax, ay = self.px(min(x0, x1), max(y0, y1))
        bx, by = self.px(max(x0, x1), min(y0, y1))
        mask = Image.new("L", self.img.size, 0)
        md = ImageDraw.Draw(mask)
        md.rounded_rectangle([ax, ay, bx - 1, by - 1], radius=max(0, int(r * self.ppm)), fill=255)
        grad = Image.new("RGB", self.img.size, g0)
        gd = ImageDraw.Draw(grad)
        ay_i, by_i = int(ay), int(by)
        n = max(1, by_i - ay_i)
        for i in range(n):
            t = i / float(max(1, n - 1))
            k = max(0.0, 1.0 - t * 1.6)
            c = tuple(int(round(g0[j] + (hi[j] - g0[j]) * k * 0.55)) for j in range(3))
            gd.line([(ax, ay_i + i), (bx, ay_i + i)], fill=c)
        # diagonal sheen band
        wpx = bx - ax
        sx = ax + wpx * 0.55
        gd.polygon([(sx, ay), (sx + wpx * 0.12, ay), (sx - wpx * 0.25, by), (sx - wpx * 0.37, by)],
                   fill=tuple(min(255, c + 22) for c in g0))
        self.img.paste(grad, (0, 0), mask)

    def noise(self, amount=6, seed=1, x0=None, y0=None, x1=None, y1=None):
        """Subtle per-pixel brightness noise (dirt/grain), deterministic."""
        import random
        r = random.Random(seed)
        px = self.img.load()
        xa = 0 if x0 is None else int(self.px(x0, 0)[0])
        xb = self.w if x1 is None else int(self.px(x1, 0)[0])
        ya = 0 if y1 is None else int(self.px(0, y1)[1])
        yb = self.h if y0 is None else int(self.px(0, y0)[1])
        for y in range(max(0, ya), min(self.h, yb)):
            for x in range(max(0, xa), min(self.w, xb)):
                c = px[x, y]
                d = r.randint(-amount, amount)
                if len(c) == 4:
                    if c[3] == 0:
                        continue
                    px[x, y] = (clamp(c[0] + d), clamp(c[1] + d), clamp(c[2] + d), c[3])
                else:
                    px[x, y] = (clamp(c[0] + d), clamp(c[1] + d), clamp(c[2] + d))


def _noise_fast(self, amount=6, seed=1):
    """Like noise() but fast (C-side), deterministic: +-amount grain from random.Random(seed) bytes (A5)."""
    import random
    from PIL import ImageChops
    if amount <= 0:
        return
    r = random.Random(seed)
    raw = r.randbytes(self.w * self.h)
    n = Image.frombytes("L", (self.w, self.h), raw)
    a = n.point(lambda v: (v * (2 * amount + 1)) // 256)          # 0 .. 2a
    rgb = Image.merge("RGB", (a, a, a))
    base = self.img.convert("RGB")
    out = ImageChops.subtract(ImageChops.add(base, rgb), Image.new("RGB", base.size, (amount,) * 3))
    if self.img.mode == "RGBA":
        out.putalpha(self.img.split()[3])
    self.img.paste(out, (0, 0))


Canvas.noise_fast = _noise_fast


def clamp(v):
    return 0 if v < 0 else (255 if v > 255 else int(v))


def shade(c, k):
    return tuple(clamp(c[i] * k) for i in range(3))


def mix(a, b, t):
    return tuple(clamp(a[i] + (b[i] - a[i]) * t) for i in range(3))


# ------------------------------------------------------------------------------------------------ atlas
class Atlas(object):
    """Named regions on a reference grid (ref x ref, default 256); painted at 4x, then box-downsampled to the
    output sizes. Regions should have even ref coordinates so the 128 px level does not bleed.
    keyed=True: RGBA, transparent background (save with keyed=True)."""

    def __init__(self, regions, ref=256, scale=4, keyed=False, bg=(128, 128, 128)):
        self.regions = dict(regions)
        self.ref = ref
        self.scale = scale
        self.keyed = keyed
        n = ref * scale
        self.big = Image.new("RGBA" if keyed else "RGB", (n, n), (0, 0, 0, 0) if keyed else bg)
        self.sw = {}

    def rect_px(self, name):
        x, y, w, h = self.regions[name]
        s = self.scale
        return (x * s, y * s, w * s, h * s)

    def put(self, name, img):
        x, y, w, h = self.rect_px(name)
        im = img.convert("RGBA" if self.keyed else "RGB")
        if self.keyed:
            # resize premultiplied-ish: keep hard alpha so keyed edges stay clean
            rgb = im.convert("RGB").resize((w, h), Image.LANCZOS)
            a = im.split()[3].resize((w, h), Image.BOX)
            im = rgb.copy()
            im.putalpha(a)
        else:
            im = im.resize((w, h), Image.LANCZOS)
        self.big.paste(im, (x, y))

    def canvas(self, name, wm, hm, bg=(255, 255, 255)):
        """A Canvas covering region `name` exactly (wm x hm metres) at the 4x scale."""
        x, y, w, h = self.rect_px(name)
        cv = Canvas(wm, hm, w / float(wm), bg, "RGBA" if self.keyed else "RGB")
        return cv

    def swatches(self, name, cols):
        """Fill region `name` with a column/row grid of flat colour cells; remember their UV centres."""
        x, y, w, h = self.rect_px(name)
        n = len(cols)
        horiz = w > h
        d = ImageDraw.Draw(self.big)
        for i, (key, col) in enumerate(cols):
            if horiz:
                cx0, cx1 = x + w * i // n, x + w * (i + 1) // n
                cy0, cy1 = y, y + h
            else:
                cx0, cx1 = x, x + w
                cy0, cy1 = y + h * i // n, y + h * (i + 1) // n
            fill = tuple(col) + ((255,) if self.keyed else ())
            d.rectangle([cx0, cy0, cx1 - 1, cy1 - 1], fill=fill)
            N = float(self.ref * self.scale)
            self.sw[key] = (((cx0 + cx1) * 0.5) / N, ((cy0 + cy1) * 0.5) / N)

    def uv(self, name, s, t, inset=1.0):
        """Region-local s (left -> right), t (top -> bottom) in [0, 1] -> texture uv; inset in ref units."""
        x, y, w, h = self.regions[name]
        s = min(1.0, max(0.0, s))
        t = min(1.0, max(0.0, t))
        return ((x + inset + s * (w - 2 * inset)) / float(self.ref),
                (y + inset + t * (h - 2 * inset)) / float(self.ref))

    def images(self, sizes=(256, 128)):
        out = []
        for s in sizes:
            out.append(self.big.resize((s, s), Image.BOX))
        return out


# ------------------------------------------------------------------------------------------------ soup -> geo
class Soup(object):
    """Triangle soup: each tri = (p0, p1, p2, kind) clockwise from the front. kind tags the UV/material rule."""

    def __init__(self):
        self.t = []

    def add(self, a, b, c, kind):
        n = M.vcross(M.vsub(b, a), M.vsub(c, a))
        if M.vlen(n) < 1e-9:
            return
        self.t.append((a, b, c, kind))

    def add_out(self, a, b, c, kind, outward):
        """Add, flipping so the face normal agrees with `outward` (a vector)."""
        n = M.vcross(M.vsub(b, a), M.vsub(c, a))
        if M.vlen(n) < 1e-9:
            return
        if M.vdot(n, outward) < 0:
            b, c = c, b
        self.t.append((a, b, c, kind))

    def quad_out(self, a, b, c, d, kind, outward):
        self.add_out(a, b, c, kind, outward)
        self.add_out(a, c, d, kind, outward)

    def merge(self, other):
        self.t.extend(other.t)
        return self

    def xform(self, fn):
        """Apply a point function (must keep handedness, i.e. no mirror)."""
        self.t = [(fn(a), fn(b), fn(c), k) for a, b, c, k in self.t]
        return self

    def translate(self, x, y, z):
        return self.xform(lambda p: (p[0] + x, p[1] + y, p[2] + z))

    def to_geo(self, uvfun, matfun, crease=35.0):
        """uvfun(kind, p, n, centroid) -> (u, v); matfun(kind) -> material. Smooth normals by crease."""
        g = M.Geo()
        for a, b, c, k in self.t:
            n = M.face_normal(a, b, c)
            ce = ((a[0] + b[0] + c[0]) / 3.0, (a[1] + b[1] + c[1]) / 3.0, (a[2] + b[2] + c[2]) / 3.0)
            ids = [g.vert(p, n, uvfun(k, p, n, ce)) for p in (a, b, c)]
            g.tri(ids[0], ids[1], ids[2], matfun(k))
        g.weld()
        if crease is not None:
            g.smooth(crease)
        return g


def loft_closed(soup, stations, kind="body", cap0=True, cap1=True, cap_kind0=None, cap_kind1=None, axis_y=None):
    """Skin closed cross-sections. stations = [(z, [(x, y), ...]), ...] (same point count, z increasing).
    Faces are oriented outward from the section's axis (0, ymid, z). Caps are centroid fans at both ends."""
    for i in range(len(stations) - 1):
        z0, s0 = stations[i]
        z1, s1 = stations[i + 1]
        n = len(s0)
        ym0 = sum(p[1] for p in s0) / n if axis_y is None else axis_y
        ym1 = sum(p[1] for p in s1) / n if axis_y is None else axis_y
        for j in range(n):
            k = (j + 1) % n
            A = (s0[j][0], s0[j][1], z0)
            B = (s0[k][0], s0[k][1], z0)
            Cc = (s1[k][0], s1[k][1], z1)
            D = (s1[j][0], s1[j][1], z1)
            mid = ((A[0] + B[0] + Cc[0] + D[0]) * 0.25, (A[1] + B[1] + Cc[1] + D[1]) * 0.25)
            ym = (ym0 + ym1) * 0.5
            out = (mid[0], mid[1] - ym, 0.0)
            if abs(out[0]) < 1e-6 and abs(out[1]) < 1e-6:
                out = (0.0, 1.0, 0.0)
            # bias outward with the z change (nose faces)
            soup.quad_out(A, B, Cc, D, kind, out)
    for end, (z, s), ck, sign in ((cap0, stations[0], cap_kind0, -1.0), (cap1, stations[-1], cap_kind1, 1.0)):
        if not end:
            continue
        n = len(s)
        if n == 4:      # quad cap: two triangles, no centre vertex
            P4 = [(p[0], p[1], z) for p in s]
            soup.add_out(P4[0], P4[1], P4[2], ck or kind, (0.0, 0.0, sign))
            soup.add_out(P4[0], P4[2], P4[3], ck or kind, (0.0, 0.0, sign))
            continue
        cx = sum(p[0] for p in s) / n
        cy = sum(p[1] for p in s) / n
        cen = (cx, cy, z)
        for j in range(n):
            k = (j + 1) % n
            soup.add_out(cen, (s[j][0], s[j][1], z), (s[k][0], s[k][1], z), ck or kind, (0.0, 0.0, sign))
    return soup


def section(w, yb, ys, yr, sh=0.4, ch=0.0, nsh=1, wt=None, ym=None, wm=None, wb=None, mids=None, crown=None):
    """Closed body cross-section (list of (x, y)), right side bottom -> top, roof, left side top -> bottom.
    w = width at the side, wb = width at the bottom (default w), wt = width at the cant rail ys (tumblehome),
    optional mid point (ym, wm). sh = shoulder (half-width of the curved part), ch = bottom chamfer."""
    hw = w * 0.5
    hb = (wb if wb is not None else w) * 0.5
    ht = (wt if wt is not None else w) * 0.5
    right = []
    if ch > 0:
        right += [(hb - ch, yb), (hb, yb + ch)]
    else:
        right += [(hb, yb)]
    if mids:                            # A5: extra (y, full width) profile points between the bottom and ys
        for yy, ww in mids:
            right.append((ww * 0.5, yy))
    elif ym is not None:
        right.append(((wm if wm is not None else w) * 0.5, ym))
    right.append((ht, ys))
    for k in range(1, nsh + 1):
        th = math.radians(90.0 * k / nsh)
        right.append((ht - sh + sh * math.cos(th), ys + (yr - ys) * math.sin(th)))
    if crown is not None:               # A5: roof crown point on the centreline (slight camber)
        right.append((0.0, yr + crown))
        left = [(-x, y) for (x, y) in reversed(right[:-1])]
        return right + left
    left = [(-x, y) for (x, y) in reversed(right)]
    return right + left


def box_soup(soup, x0, x1, y0, y1, z0, z1, kind, skip=()):
    """Axis-aligned box into a soup (faces outward). skip: '-y', '+y', '-x', '+x', '-z', '+z'."""
    P = lambda x, y, z: (x, y, z)  # noqa: E731
    faces = {
        "-z": ((x0, y0, z0), (x0, y1, z0), (x1, y1, z0), (x1, y0, z0), (0, 0, -1)),
        "+z": ((x1, y0, z1), (x1, y1, z1), (x0, y1, z1), (x0, y0, z1), (0, 0, 1)),
        "+x": ((x1, y0, z0), (x1, y1, z0), (x1, y1, z1), (x1, y0, z1), (1, 0, 0)),
        "-x": ((x0, y0, z1), (x0, y1, z1), (x0, y1, z0), (x0, y0, z0), (-1, 0, 0)),
        "+y": ((x0, y1, z0), (x0, y1, z1), (x1, y1, z1), (x1, y1, z0), (0, 1, 0)),
        "-y": ((x1, y0, z0), (x1, y0, z1), (x0, y0, z1), (x0, y0, z0), (0, -1, 0)),
    }
    for f in ("-z", "+z", "+x", "-x", "+y", "-y"):
        if f in skip:
            continue
        a, b, c, d, o = faces[f]
        soup.quad_out(P(*a), P(*b), P(*c), P(*d), kind, o)
    return soup


def cyl_soup(soup, p0, p1, r, seg, kind, caps=True, r1=None, cap_kind=None, phase=0.0):
    """Cylinder (frustum with r1) from p0 to p1 into a soup, outward."""
    ax = M.vsub(p1, p0)
    L = M.vlen(ax)
    a = M.vscale(ax, 1.0 / L)
    up = (0.0, 1.0, 0.0) if abs(a[1]) < 0.9 else (1.0, 0.0, 0.0)
    u = M.vnorm(M.vcross(up, a))
    v = M.vcross(a, u)
    rb = r
    rt = r if r1 is None else r1
    ring0, ring1 = [], []
    for i in range(seg):
        t = 2.0 * math.pi * (i + phase) / seg
        d = M.vadd(M.vscale(u, math.cos(t)), M.vscale(v, math.sin(t)))
        ring0.append(M.vadd(p0, M.vscale(d, rb)))
        ring1.append(M.vadd(p1, M.vscale(d, rt)))
    for i in range(seg):
        j = (i + 1) % seg
        mid = M.vscale(M.vadd(M.vadd(ring0[i], ring0[j]), M.vadd(ring1[i], ring1[j])), 0.25)
        cm = M.vadd(p0, M.vscale(a, M.vdot(M.vsub(mid, p0), a)))
        soup.quad_out(ring0[i], ring0[j], ring1[j], ring1[i], kind, M.vsub(mid, cm))
    if caps:
        for ring, c, o in ((ring0, p0, M.vscale(a, -1.0)), (ring1, p1, a)):
            if (rb if ring is ring0 else rt) <= 1e-6:
                continue
            for i in range(1, seg - 1):
                soup.add_out(ring[0], ring[i], ring[i + 1], cap_kind or kind, o)
    return soup


def beam_soup(soup, p0, p1, wx, wy, kind, skip_ends=False):
    """Thin rectangular beam from p0 to p1 (cross-section wx x wy around the axis)."""
    ax = M.vsub(p1, p0)
    L = M.vlen(ax)
    a = M.vscale(ax, 1.0 / L)
    up = (0.0, 1.0, 0.0) if abs(a[1]) < 0.95 else (0.0, 0.0, 1.0)
    u = M.vnorm(M.vcross(up, a))
    v = M.vcross(a, u)
    corners = []
    for sx, sy in ((1, 1), (-1, 1), (-1, -1), (1, -1)):
        corners.append(M.vadd(M.vscale(u, sx * wx * 0.5), M.vscale(v, sy * wy * 0.5)))
    r0 = [M.vadd(p0, c) for c in corners]
    r1 = [M.vadd(p1, c) for c in corners]
    for i in range(4):
        j = (i + 1) % 4
        o = M.vadd(corners[i], corners[j])
        soup.quad_out(r0[i], r0[j], r1[j], r1[i], kind, o)
    if not skip_ends:
        soup.quad_out(r0[0], r0[1], r0[2], r0[3], kind, M.vscale(a, -1.0))
        soup.quad_out(r1[0], r1[1], r1[2], r1[3], kind, a)
    return soup


def ntris(soup):
    return len(soup.t)
