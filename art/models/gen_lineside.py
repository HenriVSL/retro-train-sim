"""gen_lineside.py - lineside 3D models (A3): signal heads (main, distant, combined), signal mast, signal gantry,
catenary mast + cantilever, catenary portal, level crossing (post with lights + sign, barrier boom, standalone
crossbuck), plate girder bridge section, truss bridge section, tunnel portal. lo + hi each. See art/MODELS.md.

Atlases: m_line_hi/lo (opaque) and m_linek_hi/lo (keyed, ALPHATEST + cull_none: lattice, truss, crossbuck, arm).
"""
import math
import mk
import obj as O
from mk import M, C, Soup, Atlas, Canvas, box_soup, cyl_soup, beam_soup

GALV = (150, 156, 158)
GALV_DK = (104, 110, 114)
SIG_BLACK = (22, 23, 25)
CONC = (158, 156, 150)

LINE_REG = {
    "sig_main": (0, 0, 32, 76), "sig_dist": (32, 0, 36, 52), "sig_comb": (68, 0, 36, 118),
    "sig_back": (104, 0, 24, 48), "lens": (128, 0, 32, 32), "lc_lamps": (160, 0, 32, 32),
    "plate": (104, 48, 24, 24), "lc_box": (128, 32, 32, 48), "lc_board": (160, 32, 32, 48),
    "swA": (192, 0, 32, 128), "swB": (224, 0, 32, 128),
    "concrete": (0, 128, 64, 64), "stone": (64, 128, 64, 64), "portal": (128, 128, 128, 64),
    "girder": (0, 192, 128, 32), "stripes": (128, 192, 64, 16), "deck": (128, 208, 64, 16),
    "tunnel_in": (0, 224, 64, 32), "girder_in": (64, 224, 64, 32), "sig_mastplate": (192, 192, 32, 32),
}
LINEK_REG = {
    "lattice": (0, 0, 32, 256), "lattice_h": (32, 0, 224, 32), "truss": (32, 32, 224, 72),
    "crossbuck": (32, 104, 64, 64), "arm": (96, 104, 128, 32), "railing": (96, 136, 128, 16),
    "ladder": (224, 104, 32, 152),
}
SW_A = [("black", SIG_BLACK), ("dkgrey", C["grey_dk"]), ("galv", GALV), ("galv_dk", GALV_DK),
        ("white", (236, 236, 232)), ("red", (196, 30, 30)), ("conc", CONC), ("rust", (112, 70, 46))]
SW_B = [("lamp_off", (60, 30, 28)), ("ins", (120, 72, 50)), ("yellow", (230, 190, 30)), ("glass", (40, 52, 64)),
        ("wood", (120, 90, 60)), ("rail", (90, 86, 82)), ("green", (60, 90, 60)), ("brown", (84, 70, 58))]

# A1 signal sprite geometry (win98/art_rects.h, 0.02 m per px): head sizes and lamp centres (x, height, r)
HEADS = {
    "main": (0.60, 1.40, [("lamp_g", 0.0, 1.14, 0.16), ("lamp_r", 0.0, 0.70, 0.16), ("lamp_y", 0.0, 0.26, 0.16)]),
    "dist": (0.68, 1.00, [("lamp_dg", -0.14, 0.72, 0.14), ("lamp_dy", 0.14, 0.32, 0.14)]),
    "comb": (0.68, 2.24, [("lamp_g", 0.0, 1.98, 0.16), ("lamp_r", 0.0, 1.54, 0.16), ("lamp_y", 0.0, 1.10, 0.16),
                          ("lamp_dg", -0.14, 0.64, 0.14), ("lamp_dy", 0.14, 0.26, 0.14)]),
}
LENS_COL = {"lamp_g": (24, 70, 40), "lamp_r": (90, 22, 20), "lamp_y": (96, 72, 18), "lamp_dg": (24, 70, 40),
            "lamp_dy": (96, 72, 18)}

GROUND = -0.65     # ground level below rail top (track structures have y = 0 at rail top)
CONTACT_Y = 6.0 - GROUND     # contact wire above the mast foot (ground)
MESSENGER_Y = 7.2 - GROUND


# ------------------------------------------------------------------------------------------------ painting
def paint_atlases():
    A = Atlas(LINE_REG)
    K = Atlas(LINEK_REG, keyed=True)
    # signal faces: black plate, light rim, unlit lenses with rings
    for name, (w, h, lamps) in HEADS.items():
        cv = A.canvas("sig_" + name, w, h, SIG_BLACK)
        cv.rrect(0, 0, w, h, 0.12, (52, 54, 58))
        cv.rrect(0.025, 0.025, w - 0.025, h - 0.025, 0.10, SIG_BLACK)
        for ln, x, y, r in lamps:
            cx = w * 0.5 + x
            cv.ellipse(cx, y, r + 0.035, r + 0.035, (70, 72, 76))
            cv.ellipse(cx, y, r, r, LENS_COL[ln])
            cv.ellipse(cx - r * 0.3, y + r * 0.3, r * 0.35, r * 0.3, mk.shade(LENS_COL[ln], 1.7))
        A.put("sig_" + name, cv.img)
    cv = A.canvas("sig_back", 0.6, 1.2, SIG_BLACK)
    cv.rrect(0.03, 0.03, 0.57, 1.17, 0.1, (40, 42, 44))
    A.put("sig_back", cv.img)
    cv = A.canvas("lens", 0.4, 0.4, (40, 40, 42))
    cv.ellipse(0.2, 0.2, 0.19, 0.19, (70, 70, 74))
    cv.ellipse(0.2, 0.2, 0.16, 0.16, (60, 58, 52))
    cv.ellipse(0.14, 0.26, 0.06, 0.05, (120, 118, 110))
    A.put("lens", cv.img)
    cv = A.canvas("lc_lamps", 1.0, 1.0, SIG_BLACK)
    for x in (0.25, 0.75):
        cv.ellipse(x, 0.5, 0.2, 0.2, (240, 240, 240))
        cv.ellipse(x, 0.5, 0.15, 0.15, (110, 26, 22))
    A.put("lc_lamps", cv.img)
    cv = A.canvas("plate", 0.4, 0.4, (236, 236, 232))
    cv.frame(0, 0, 0.4, 0.4, SIG_BLACK, 0.03)
    cv.rect(0.12, 0.1, 0.16, 0.3, SIG_BLACK)
    cv.rect(0.22, 0.1, 0.30, 0.14, SIG_BLACK)
    cv.rect(0.22, 0.26, 0.30, 0.3, SIG_BLACK)
    cv.rect(0.26, 0.1, 0.30, 0.3, SIG_BLACK)
    A.put("plate", cv.img)
    cv = A.canvas("sig_mastplate", 0.4, 0.4, (236, 236, 232))
    cv.frame(0, 0, 0.4, 0.4, (196, 30, 30), 0.04)
    A.put("sig_mastplate", cv.img)
    cv = A.canvas("lc_box", 0.6, 0.9, (230, 230, 226))
    cv.frame(0, 0, 0.6, 0.9, (150, 150, 150), 0.02)
    cv.rect(0.05, 0.62, 0.55, 0.66, (170, 170, 170))
    cv.rect(0.25, 0.4, 0.35, 0.46, (90, 90, 90))
    A.put("lc_box", cv.img)
    cv = A.canvas("lc_board", 0.6, 0.9, (236, 236, 232))
    for i in range(5):
        y0 = i * 0.18
        cv.poly([(0, y0), (0.6, y0 + 0.3), (0.6, y0 + 0.39), (0, y0 + 0.09)], (196, 30, 30))
    A.put("lc_board", cv.img)
    A.regions["swA"] = LINE_REG["swA"]
    A.swatches("swA", SW_A)
    A.swatches("swB", SW_B)
    # concrete, stone, portal face
    cv = A.canvas("concrete", 4.0, 4.0, CONC)
    for i in range(1, 4):
        cv.line([(0, i), (4, i)], mk.shade(CONC, 0.9), 0.02)
    cv.noise(10, 201)
    A.put("concrete", cv.img)
    cv = A.canvas("stone", 4.0, 4.0, (120, 116, 110))
    import random
    r = random.Random(3)
    y = 0.0
    while y < 4.0:
        h = r.uniform(0.35, 0.6)
        x = -r.uniform(0, 0.5)
        while x < 4.0:
            w = r.uniform(0.5, 0.9)
            col = mk.shade((132, 128, 120), r.uniform(0.8, 1.15))
            cv.rrect(x + 0.03, y + 0.03, x + w - 0.03, y + h - 0.03, 0.06, col)
            x += w
        y += h
    cv.noise(8, 202)
    A.put("stone", cv.img)
    cv = A.canvas("portal", 14.0, 7.0, CONC)
    # portal face: the region covers x -7..7, rail +3.35 .. +10.35 (upper part; lower part uses 'concrete')
    for i in range(1, 7):
        cv.line([(0, i), (14, i)], mk.shade(CONC, 0.92), 0.03)
    # arch ring band around the opening (arch centre: x 7, rail +4.6 = canvas y 4.6 - 3.35 = 1.25)
    for k in range(60):
        a = math.pi * k / 59.0
        x = 7 + math.cos(a) * 3.62
        yy = 1.25 + math.sin(a) * 3.62
        cv.ellipse(x, yy, 0.32, 0.32, mk.shade(CONC, 0.82))
    cv.rect(0, 6.6, 14, 7.0, mk.shade(CONC, 0.8))
    cv.noise(10, 203)
    A.put("portal", cv.img)
    cv = A.canvas("girder", 20.0, 2.6, (88, 96, 92))
    for i in range(17):
        z = i * 1.25
        cv.rect(z - 0.06, 0.2, z + 0.06, 2.4, (70, 78, 74))
    cv.rect(0, 2.35, 20, 2.6, (66, 74, 70))
    cv.rect(0, 0, 20, 0.25, (66, 74, 70))
    for i in range(80):
        cv.ellipse(i * 0.25 + 0.12, 2.47, 0.025, 0.025, (110, 118, 112))
        cv.ellipse(i * 0.25 + 0.12, 0.12, 0.025, 0.025, (110, 118, 112))
    cv.noise(6, 204)
    A.put("girder", cv.img)
    cv = A.canvas("girder_in", 20.0, 2.6, (80, 88, 84))
    cv.noise(6, 205)
    A.put("girder_in", cv.img)
    cv = A.canvas("stripes", 4.0, 0.25, (240, 240, 240))
    for i in range(8):
        if i % 2 == 0:
            cv.rect(i * 0.5, 0, i * 0.5 + 0.5, 0.25, (200, 26, 26))
    A.put("stripes", cv.img)
    cv = A.canvas("deck", 4.0, 1.0, (90, 90, 88))
    for i in range(40):
        cv.line([(i * 0.1, 0), (i * 0.1, 1.0)], (70, 70, 68), 0.02)
    A.put("deck", cv.img)
    cv = A.canvas("tunnel_in", 4.0, 2.0, (46, 44, 42))
    cv.noise(8, 206)
    A.put("tunnel_in", cv.img)

    # ---- keyed: lattice mast face (0.5 x 8 m), horizontal lattice (12 x 1.0 m), truss (20 x 6 m) ...
    T = (0, 0, 0, 0)
    cv = K.canvas("lattice", 0.5, 8.0, T)
    g = GALV + (255,)
    cv.rect(0, 0, 0.06, 8.0, g)
    cv.rect(0.44, 0, 0.5, 8.0, g)
    n = 16
    for i in range(n):
        y0 = 8.0 * i / n
        y1 = 8.0 * (i + 1) / n
        cv.line([(0.03, y0), (0.47, y1)], g, 0.035)
        cv.rect(0, y0, 0.5, y0 + 0.035, g)
    cv.rect(0, 7.9, 0.5, 8.0, g)
    K.put("lattice", cv.img)
    cv = K.canvas("lattice_h", 12.0, 1.0, T)
    cv.rect(0, 0, 12.0, 0.07, g)
    cv.rect(0, 0.93, 12.0, 1.0, g)
    for i in range(24):
        x0 = 12.0 * i / 24
        x1 = 12.0 * (i + 1) / 24
        cv.line([(x0, 0.03), (x1, 0.97)] if i % 2 == 0 else [(x0, 0.97), (x1, 0.03)], g, 0.04)
    K.put("lattice_h", cv.img)
    cv = K.canvas("truss", 20.0, 6.0, T)
    tg = (82, 92, 88, 255)
    cv.rect(0, 0, 20.0, 0.5, tg)
    cv.rect(0, 5.5, 20.0, 6.0, tg)
    for i in range(6):
        x = 4.0 * i
        cv.rect(x - 0.15, 0, x + 0.15, 6.0, tg)
    for i in range(5):
        x0 = 4.0 * i
        cv.line([(x0, 0.3), (x0 + 4.0, 5.7)] if i % 2 == 0 else [(x0, 5.7), (x0 + 4.0, 0.3)], tg, 0.28)
    K.put("truss", cv.img)
    cv = K.canvas("crossbuck", 1.0, 1.0, T)
    for ang in (45, -45):
        a = math.radians(ang)
        dx, dy = math.cos(a), math.sin(a)
        px, py = -dy, dx
        def P(t, s, w):
            return (0.5 + dx * t + px * s * w, 0.5 + dy * t + py * s * w)
        cv.poly([P(-0.62, -1, 0.11), P(0.62, -1, 0.11), P(0.62, 1, 0.11), P(-0.62, 1, 0.11)], (200, 26, 26, 255))
    for ang in (45, -45):
        a = math.radians(ang)
        dx, dy = math.cos(a), math.sin(a)
        px, py = -dy, dx
        def P(t, s, w):
            return (0.5 + dx * t + px * s * w, 0.5 + dy * t + py * s * w)
        cv.poly([P(-0.56, -1, 0.07), P(0.56, -1, 0.07), P(0.56, 1, 0.07), P(-0.56, 1, 0.07)], (240, 240, 236, 255))
    K.put("crossbuck", cv.img)
    cv = K.canvas("arm", 4.0, 1.0, T)               # mast on the RIGHT (x = 4), track end on the left
    cv.rect(0.0, 0.74, 4.0, 0.84, g)                  # top tube (messenger support)
    cv.line([(4.0, 0.12), (0.5, 0.79)], g, 0.07)      # diagonal stay
    cv.rect(0.0, 0.04, 4.0, 0.12, g)                  # registration tube
    cv.rect(0.38, 0.0, 0.45, 0.8, g)                  # dropper
    for x in (3.55, 3.75):
        cv.rect(x, 0.0, x + 0.14, 0.16, (120, 72, 50, 255))   # insulators
        cv.rect(x, 0.68, x + 0.14, 0.9, (120, 72, 50, 255))
    K.put("arm", cv.img)
    cv = K.canvas("railing", 4.0, 1.1, T)
    cv.rect(0, 1.02, 4.0, 1.1, g)
    cv.rect(0, 0.5, 4.0, 0.55, g)
    for i in range(5):
        cv.rect(i - 0.03 if i else 0, 0, i + 0.03, 1.1, g)
    K.put("railing", cv.img)
    cv = K.canvas("ladder", 0.5, 4.75, T)
    cv.rect(0, 0, 0.05, 4.75, g)
    cv.rect(0.45, 0, 0.5, 4.75, g)
    for i in range(16):
        y = 0.15 + i * 0.3
        cv.rect(0, y, 0.5, y + 0.04, g)
    K.put("ladder", cv.img)
    return A, K


# ------------------------------------------------------------------------------------------------ builders
class Ctx(object):
    def __init__(self, A, K):
        self.A, self.K = A, K
        self.uv = O.ObjUV({"line": A, "linek": K})

    def start(self, name, q):
        mb = M.MeshBuilder("%s_%s" % (name, q))
        self.m_op = mb.material("line", tex="m_line_%s" % q)
        self.m_k = mb.material("linek", tex="m_linek_%s" % q, blend=M.RB_ALPHATEST, cull_none=True)
        return mb

    def mats(self, kind):
        return self.m_k if self.uv.atlas_of(kind) == "linek" else self.m_op

    def geo(self, s, crease=40.0):
        return O.geo(s, self.uv, self.mats, crease=crease)


def keyed_quad(s, bl, tl, tr, br, region, sub=None):
    """A keyed double-sided quad (one-sided geometry, cull_none material)."""
    O.face_quad(s, bl, tl, tr, br, region, sub)


def lattice_column(s, x, z, w, h, y0=0.0, region="lattice"):
    """Square lattice column: 4 keyed faces (outward), footprint w x w centred at (x, z)."""
    hw = w * 0.5
    x0, x1, z0, z1 = x - hw, x + hw, z - hw, z + hw
    O.face_quad(s, (x0, y0, z0), (x0, y0 + h, z0), (x1, y0 + h, z0), (x1, y0, z0), region)
    O.face_quad(s, (x1, y0, z1), (x1, y0 + h, z1), (x0, y0 + h, z1), (x0, y0, z1), region)
    O.face_quad(s, (x1, y0, z0), (x1, y0 + h, z0), (x1, y0 + h, z1), (x1, y0, z1), region)
    O.face_quad(s, (x0, y0, z1), (x0, y0 + h, z1), (x0, y0 + h, z0), (x0, y0, z0), region)


def angle_posts(s, x, z, w, h, y0=0.0, t=0.05):
    hw = w * 0.5
    for sx in (-1, 1):
        for sz in (-1, 1):
            cx, cz = x + sx * (hw - t * 0.5), z + sz * (hw - t * 0.5)
            box_soup(s, cx - t * 0.5, cx + t * 0.5, y0, y0 + h, cz - t * 0.5, cz + t * 0.5, ("sw", "galv"),
                     skip=("-y", "+y"))


def rrect_outline(w, h, r, seg=3):
    pts = []
    corners = [(w * 0.5 - r, h - r, 0), (-w * 0.5 + r, h - r, 90), (-w * 0.5 + r, r, 180), (w * 0.5 - r, r, 270)]
    for cx, cy, a0 in corners:
        for k in range(seg + 1):
            a = math.radians(a0 + 90.0 * k / seg)
            pts.append((cx + r * math.cos(a), cy + r * math.sin(a)))
    return pts   # counter-clockwise in (x, y)


# ---- signal heads
def sighead(ctx, kind, q):
    w, h, lamps = HEADS[kind]
    mb = ctx.start("sighead_%s" % kind, q)
    s = Soup()
    reg = "sig_" + kind
    face_rect = ((-w * 0.5, h, 0.0), (1.0, 0.0, 0.0), (0.0, -1.0, 0.0), w, h)
    if q == "lo":
        O.box_mapped(s, -w * 0.5, w * 0.5, 0.0, h, 0.0, 0.18,
                     {"-z": reg, "+z": "sig_back", "+x": ("sw", "black"), "-x": ("sw", "black"),
                      "+y": ("sw", "black"), "-y": ("sw", "black")})
    else:
        # rounded backplate prism (front fan mapped to the face painting) + housing behind
        out = rrect_outline(w, h, 0.12, 3)
        front = [(x, y, 0.0) for x, y in out]
        O.poly_face(s, list(reversed(front)), reg, face_rect, (0, 0, -1))
        back = [(x, y, 0.05) for x, y in out]
        O.poly_face(s, back, ("sw", "black"), face_rect, (0, 0, 1))
        n = len(out)
        for i in range(n):
            j = (i + 1) % n
            a, b = out[i], out[j]
            o = ((a[0] + b[0]) * 0.5, (a[1] + b[1]) * 0.5 - h * 0.5, 0.0)
            s.quad_out((a[0], a[1], 0.0), (b[0], b[1], 0.0), (b[0], b[1], 0.05), (a[0], a[1], 0.05), ("sw", "black"), o)
        O.box_mapped(s, -w * 0.5 + 0.08, w * 0.5 - 0.08, 0.06, h - 0.06, 0.05, 0.26,
                     {"-z": None, "+z": "sig_back", "+x": ("sw", "black"), "-x": ("sw", "black"),
                      "+y": ("sw", "black"), "-y": ("sw", "black")})
        for ln, x, y, r in lamps:
            # lens: shallow disc proud of the plate, front mapped to the 'lens' painting tinted by colour swatch
            seg = 12
            ring = [(x + r * math.cos(2 * math.pi * k / seg), y + r * math.sin(2 * math.pi * k / seg)) for k in range(seg)]
            rect = ((x - r, y + r, -0.025), (1.0, 0.0, 0.0), (0.0, -1.0, 0.0), 2 * r, 2 * r)
            pts = [(px, py, -0.025) for px, py in ring]
            O.poly_face(s, list(reversed(pts)), reg, face_rect, (0, 0, -1))
            for k in range(seg):
                a, b = ring[k], ring[(k + 1) % seg]
                s.quad_out((a[0], a[1], -0.025), (b[0], b[1], -0.025), (b[0], b[1], 0.0), (a[0], a[1], 0.0),
                           ("sw", "black"), (a[0] + b[0] - 2 * x, a[1] + b[1] - 2 * y, 0))
            # hood: half tube over the upper half of the lens, outer + inner shells
            hr = r + 0.035
            hs = 7
            for k in range(hs):
                a0 = math.radians(-10 + 200.0 * k / hs)
                a1 = math.radians(-10 + 200.0 * (k + 1) / hs)
                p0 = (x + hr * math.cos(a0), y + hr * math.sin(a0))
                p1 = (x + hr * math.cos(a1), y + hr * math.sin(a1))
                ln_ = 0.22 if r > 0.15 else 0.18
                o = (math.cos((a0 + a1) * 0.5), math.sin((a0 + a1) * 0.5), 0.0)
                A = (p0[0], p0[1], 0.0); B = (p1[0], p1[1], 0.0)
                Cc = (p1[0], p1[1], -ln_); D = (p0[0], p0[1], -ln_)
                s.quad_out(A, B, Cc, D, ("sw", "black"), o)
                s.quad_out(A, B, Cc, D, ("sw", "black"), (-o[0], -o[1], 0.0))
    for ln, x, y, r in lamps:
        mb.tag(ln, (x, y, -0.05), (0, 0, -1))
    mb.tag("top", (0.0, h, 0.1), (0, 1, 0))
    mb.lod(); mb.add(ctx.geo(s))
    return mb


# ---- signal mast
MAST_H = 4.95   # head bottom above ground (rail + 4.3)


def sig_mast(ctx, q):
    mb = ctx.start("sig_mast", q)
    s = Soup()
    top = MAST_H + 0.1
    if q == "lo":
        box_soup(s, -0.07, 0.07, 0.0, top, -0.07, 0.07, ("sw", "galv"), skip=("-y", "+y"))
        mb.lod(); mb.add(ctx.geo(s))
    else:
        cyl_soup(s, (0, 0.1, 0), (0, top, 0), 0.075, 8, ("sw", "galv"), caps=True)
        O.box_mapped(s, -0.3, 0.3, -0.25, 0.15, -0.3, 0.3, {"-y": None, "-z": "concrete", "+z": "concrete",
                                                            "+x": "concrete", "-x": "concrete", "+y": "concrete"})
        # ladder on the back (+Z), keyed
        O.face_quad(s, (-0.25, 0.4, 0.22), (-0.25, top - 0.3, 0.22), (0.25, top - 0.3, 0.22), (0.25, 0.4, 0.22),
                    "ladder", outward=(0, 0, 1))
        for z0 in (0.08, 0.22):
            pass
        for sx in (-0.25, 0.25):
            beam_soup(s, (sx, top - 0.5, 0.06), (sx, top - 0.5, 0.22), 0.03, 0.03, ("sw", "galv"))
        # small platform + railing at the head
        O.box_mapped(s, -0.45, 0.45, MAST_H - 0.32, MAST_H - 0.28, -0.35, 0.45,
                     {"+y": "deck", "-y": ("sw", "galv_dk"), "-z": ("sw", "galv"), "+z": ("sw", "galv"),
                      "+x": ("sw", "galv"), "-x": ("sw", "galv")})
        O.face_quad(s, (0.45, MAST_H - 0.28, 0.45), (0.45, MAST_H + 0.82, 0.45), (0.45, MAST_H + 0.82, -0.35),
                    (0.45, MAST_H - 0.28, -0.35), "railing", outward=(1, 0, 0))
        O.face_quad(s, (-0.45, MAST_H - 0.28, -0.35), (-0.45, MAST_H + 0.82, -0.35), (-0.45, MAST_H + 0.82, 0.45),
                    (-0.45, MAST_H - 0.28, 0.45), "railing", outward=(-1, 0, 0))
        # number plate facing the train
        O.face_quad(s, (-0.2, 2.6, -0.09), (-0.2, 3.0, -0.09), (0.2, 3.0, -0.09), (0.2, 2.6, -0.09), "plate",
                    outward=(0, 0, -1))
        O.face_quad(s, (-0.15, 2.2, -0.09), (-0.15, 2.5, -0.09), (0.15, 2.5, -0.09), (0.15, 2.2, -0.09),
                    "sig_mastplate", outward=(0, 0, -1))
        mb.lod(200.0); mb.add(ctx.geo(s))
        s2 = Soup()
        box_soup(s2, -0.07, 0.07, 0.0, top, -0.07, 0.07, ("sw", "galv"), skip=("-y",))
        mb.lod(); mb.add(ctx.geo(s2))
    mb.tag("head", (0.0, MAST_H, -0.12), (0, 0, -1))
    return mb


# ---- signal gantry (2 tracks at x = +-2.25)
def sig_gantry(ctx, q):
    mb = ctx.start("sig_gantry", q)
    s = Soup()
    span = 5.8
    yb0, yb1 = 7.9, 8.6
    cw = 0.5
    for x in (-span, span):
        lattice_column(s, x, 0.0, cw, yb1)
        if q == "hi":
            angle_posts(s, x, 0.0, cw, yb1)
            O.box_mapped(s, x - 0.45, x + 0.45, -0.3, 0.2, -0.45, 0.45, {"-y": None, "-z": "concrete",
                         "+z": "concrete", "+x": "concrete", "-x": "concrete", "+y": "concrete"})
    # beam: lattice front/back faces, deck on top, galvanised underside
    for z, o in ((-0.35, (0, 0, -1)), (0.35, (0, 0, 1))):
        if o[2] < 0:
            O.face_quad(s, (-span - 0.3, yb0, z), (-span - 0.3, yb1, z), (span + 0.3, yb1, z), (span + 0.3, yb0, z),
                        "lattice_h", outward=o)
        else:
            O.face_quad(s, (span + 0.3, yb0, z), (span + 0.3, yb1, z), (-span - 0.3, yb1, z), (-span - 0.3, yb0, z),
                        "lattice_h", outward=o)
    O.face_quad(s, (-span - 0.3, yb1, -0.35), (-span - 0.3, yb1, 0.35), (span + 0.3, yb1, 0.35),
                (span + 0.3, yb1, -0.35), "deck" if q == "hi" else ("sw", "galv_dk"), outward=(0, 1, 0))
    if q == "hi":
        O.face_quad(s, (-span - 0.3, yb0, 0.35), (-span - 0.3, yb0, -0.35), (span + 0.3, yb0, -0.35),
                    (span + 0.3, yb0, 0.35), ("sw", "galv_dk"), outward=(0, -1, 0))
        # walkway railing on the back edge and a ladder up one column
        O.face_quad(s, (span + 0.3, yb1, 0.35), (span + 0.3, yb1 + 1.1, 0.35), (-span - 0.3, yb1 + 1.1, 0.35),
                    (-span - 0.3, yb1, 0.35), "railing", outward=(0, 0, 1))
        O.face_quad(s, (span - 0.25, 0.5, 0.3), (span - 0.25, yb1, 0.3), (span + 0.25, yb1, 0.3),
                    (span + 0.25, 0.5, 0.3), "ladder", outward=(0, 0, 1))
        for x in (-span, span):
            beam_soup(s, (x * 0.7, yb0, -0.3), (x, yb0 - 1.2, -0.3), 0.06, 0.06, ("sw", "galv"))
            beam_soup(s, (x * 0.7, yb0, 0.3), (x, yb0 - 1.2, 0.3), 0.06, 0.06, ("sw", "galv"))
        mb.lod(250.0); mb.add(ctx.geo(s))
        s2 = Soup()
        for x in (-span, span):
            lattice_column(s2, x, 0.0, cw, yb1)
        O.face_quad(s2, (-span - 0.3, yb0, -0.35), (-span - 0.3, yb1, -0.35), (span + 0.3, yb1, -0.35),
                    (span + 0.3, yb0, -0.35), "lattice_h", outward=(0, 0, -1))
        mb.lod(); mb.add(ctx.geo(s2))
    else:
        mb.lod(); mb.add(ctx.geo(s))
    for i, x in enumerate((-2.25, 2.25)):
        mb.tag("head_%d" % i, (x, yb1, -0.35 - 0.12), (0, 0, -1))
    return mb


# ---- catenary mast with cantilever (track centre at x = -3.4, ground y = 0)
TRACK_X = -3.4


def cantilever_hi(s, x0, zc):
    """Cantilever from a mast face at x0 (toward -X) over the track at TRACK_X."""
    yt, yr = MESSENGER_Y + 0.25, CONTACT_Y + 0.55
    xt = TRACK_X - 0.2
    cyl_soup(s, (x0, yt, zc), (xt, yt, zc), 0.035, 6, ("sw", "galv"), caps=False)
    cyl_soup(s, (x0, yr - 0.35, zc), (xt + 0.4, yt, zc), 0.03, 6, ("sw", "galv"), caps=False)
    cyl_soup(s, (x0, yr, zc), (xt, yr, zc), 0.03, 6, ("sw", "galv"), caps=False)
    for y in (yt, yr):
        cyl_soup(s, (x0 - 0.1, y, zc), (x0 - 0.45, y, zc), 0.06, 8, ("sw", "ins"), caps=True)
    # dropper to the messenger, steady arm to the contact wire
    beam_soup(s, (TRACK_X, yt, zc), (TRACK_X, MESSENGER_Y, zc), 0.03, 0.03, ("sw", "galv"))
    beam_soup(s, (xt + 0.6, yr, zc), (TRACK_X + 0.2, CONTACT_Y + 0.02, zc), 0.025, 0.025, ("sw", "galv"))


def cat_mast(ctx, q):
    mb = ctx.start("cat_mast", q)
    s = Soup()
    h = 8.2
    lattice_column(s, 0.0, 0.0, 0.5, h)
    if q == "lo":
        # LOD0 (< 150 m): 4 lattice faces + arm = 10 tris; LOD1: one lattice card + arm = 4 tris (today's cost)
        O.face_quad(s, (TRACK_X - 0.4, CONTACT_Y + 0.45, 0.0), (TRACK_X - 0.4, CONTACT_Y + 1.45 + 0.1, 0.0),
                    (-0.25, CONTACT_Y + 1.45 + 0.1, 0.0), (-0.25, CONTACT_Y + 0.45, 0.0), "arm", outward=(0, 0, -1))
        mb.lod(150.0); mb.add(ctx.geo(s))
        s2 = Soup()
        O.face_quad(s2, (-0.25, 0.0, 0.0), (-0.25, h, 0.0), (0.25, h, 0.0), (0.25, 0.0, 0.0), "lattice")
        O.face_quad(s2, (TRACK_X - 0.4, CONTACT_Y + 0.45, 0.0), (TRACK_X - 0.4, CONTACT_Y + 1.55, 0.0),
                    (-0.25, CONTACT_Y + 1.55, 0.0), (-0.25, CONTACT_Y + 0.45, 0.0), "arm", outward=(0, 0, -1))
        mb.lod(); mb.add(ctx.geo(s2))
    else:
        angle_posts(s, 0.0, 0.0, 0.5, h)
        O.box_mapped(s, -0.4, 0.4, -0.25, 0.25, -0.4, 0.4, {"-y": None, "-z": "concrete", "+z": "concrete",
                                                            "+x": "concrete", "-x": "concrete", "+y": "concrete"})
        box_soup(s, -0.3, 0.3, h, h + 0.06, -0.3, 0.3, ("sw", "galv"), skip=("-y",))
        cantilever_hi(s, -0.25, 0.0)
        # earth wire + mast number plate
        O.face_quad(s, (-0.15, 2.4, -0.27), (-0.15, 2.7, -0.27), (0.15, 2.7, -0.27), (0.15, 2.4, -0.27), "plate",
                    outward=(0, 0, -1))
        mb.lod(250.0); mb.add(ctx.geo(s))
        s2 = Soup()
        lattice_column(s2, 0.0, 0.0, 0.5, h)
        O.face_quad(s2, (TRACK_X - 0.4, CONTACT_Y + 0.45, 0.0), (TRACK_X - 0.4, CONTACT_Y + 1.55, 0.0),
                    (-0.25, CONTACT_Y + 1.55, 0.0), (-0.25, CONTACT_Y + 0.45, 0.0), "arm", outward=(0, 0, -1))
        mb.lod(); mb.add(ctx.geo(s2))
    mb.tag("contact", (TRACK_X, CONTACT_Y, 0.0), (0, -1, 0))
    mb.tag("messenger", (TRACK_X, MESSENGER_Y, 0.0), (0, -1, 0))
    return mb


# ---- catenary portal over two tracks (x = -3.4 and -7.9), masts at x = 0 and -11.3
def cat_portal(ctx, q):
    mb = ctx.start("cat_portal", q)
    s = Soup()
    xa, xb = 0.0, -11.3
    h = 9.4
    yb0, yb1 = 8.5, 9.3
    tracks = (TRACK_X, TRACK_X - 4.5)
    for x in (xa, xb):
        lattice_column(s, x, 0.0, 0.55, h)
    for z, o in ((-0.3, (0, 0, -1)), (0.3, (0, 0, 1))):
        p = [(xb - 0.3, yb0, z), (xb - 0.3, yb1, z), (xa + 0.3, yb1, z), (xa + 0.3, yb0, z)]
        if o[2] > 0:
            p = [p[3], p[2], p[1], p[0]]
        O.face_quad(s, p[0], p[1], p[2], p[3], "lattice_h", outward=o)
    if q == "hi":
        for x in (xa, xb):
            angle_posts(s, x, 0.0, 0.55, h)
            O.box_mapped(s, x - 0.45, x + 0.45, -0.25, 0.25, -0.45, 0.45, {"-y": None, "-z": "concrete",
                         "+z": "concrete", "+x": "concrete", "-x": "concrete", "+y": "concrete"})
        for z in (-0.3, 0.3):
            beam_soup(s, (xb, yb0, z), (xa, yb0, z), 0.07, 0.07, ("sw", "galv"))
            beam_soup(s, (xb, yb1, z), (xa, yb1, z), 0.07, 0.07, ("sw", "galv"))
        for tx in tracks:
            beam_soup(s, (tx, yb0, 0.0), (tx, MESSENGER_Y + 0.3, 0.0), 0.05, 0.05, ("sw", "galv"))
            cyl_soup(s, (tx, MESSENGER_Y + 0.3, 0.0), (tx, MESSENGER_Y + 0.05, 0.0), 0.06, 8, ("sw", "ins"))
            beam_soup(s, (tx, MESSENGER_Y, 0.0), (tx, CONTACT_Y + 0.6, 0.0), 0.03, 0.03, ("sw", "galv"))
            beam_soup(s, (tx - 0.6, CONTACT_Y + 0.6, 0.0), (tx + 0.2, CONTACT_Y + 0.02, 0.0), 0.025, 0.025,
                      ("sw", "galv"))
        mb.lod(300.0); mb.add(ctx.geo(s))
        s2 = Soup()
        for x in (xa, xb):
            lattice_column(s2, x, 0.0, 0.55, h)
        O.face_quad(s2, (xb - 0.3, yb0, -0.3), (xb - 0.3, yb1, -0.3), (xa + 0.3, yb1, -0.3), (xa + 0.3, yb0, -0.3),
                    "lattice_h", outward=(0, 0, -1))
        mb.lod(); mb.add(ctx.geo(s2))
    else:
        for tx in tracks:
            box_soup(s, tx - 0.03, tx + 0.03, MESSENGER_Y, yb0, -0.03, 0.03, ("sw", "galv"), skip=("-y", "+y"))
        mb.lod(); mb.add(ctx.geo(s))
    for i, tx in enumerate(tracks):
        mb.tag("contact_%d" % i, (tx, CONTACT_Y, 0.0), (0, -1, 0))
        mb.tag("messenger_%d" % i, (tx, MESSENGER_Y, 0.0), (0, -1, 0))
    return mb


# ---- level crossing
def lc_post(ctx, q):
    """Post with two red lamps, the crossbuck and the barrier drive; faces -Z (road traffic), boom pivot tag."""
    mb = ctx.start("lc_post", q)
    s = Soup()
    ph = 3.6
    if q == "lo":
        box_soup(s, -0.06, 0.06, 0.0, ph, -0.06, 0.06, ("sw", "white"), skip=("-y",))
        O.box_mapped(s, -0.5, 0.5, 2.0, 2.5, -0.12, -0.06, {"-z": "lc_lamps", "-y": None})
        O.face_quad(s, (-0.6, 2.75, -0.08), (-0.6, 3.95, -0.08), (0.6, 3.95, -0.08), (0.6, 2.75, -0.08), "crossbuck",
                    outward=(0, 0, -1))
        O.box_mapped(s, 0.06, 0.66, 0.0, 1.1, -0.2, 0.2, {"-z": "lc_box", "+z": "lc_box", "-y": None,
                                                          "+x": ("sw", "white"), "-x": ("sw", "white"),
                                                          "+y": ("sw", "white")})
        mb.lod(); mb.add(ctx.geo(s))
    else:
        cyl_soup(s, (0, 0, 0), (0, ph, 0), 0.06, 8, ("sw", "white"), caps=True)
        for i in range(6):
            y0 = 0.3 + i * 0.5
            cyl_soup(s, (0, y0, 0), (0, y0 + 0.25, 0), 0.065, 8, ("sw", "red"), caps=False)
        O.box_mapped(s, -0.5, 0.5, 2.0, 2.5, -0.12, -0.06, {"-z": "lc_lamps", "-y": ("sw", "black"),
                                                           "+z": ("sw", "black")})
        for x in (-0.25, 0.25):
            # lamp hoods
            for k in range(5):
                a0 = math.radians(200.0 * k / 5 - 10)
                a1 = math.radians(200.0 * (k + 1) / 5 - 10)
                r = 0.19
                p0 = (x + r * math.cos(a0), 2.25 + r * math.sin(a0))
                p1 = (x + r * math.cos(a1), 2.25 + r * math.sin(a1))
                o = (math.cos((a0 + a1) / 2), math.sin((a0 + a1) / 2), 0)
                A = (p0[0], p0[1], -0.12); B = (p1[0], p1[1], -0.12)
                s.quad_out(A, B, (p1[0], p1[1], -0.30), (p0[0], p0[1], -0.30), ("sw", "black"), o)
                s.quad_out(A, B, (p1[0], p1[1], -0.30), (p0[0], p0[1], -0.30), ("sw", "black"), (-o[0], -o[1], 0))
        # crossbuck as two thin boards with the keyed art on the front, plain back
        O.face_quad(s, (-0.6, 2.75, -0.08), (-0.6, 3.95, -0.08), (0.6, 3.95, -0.08), (0.6, 2.75, -0.08), "crossbuck",
                    outward=(0, 0, -1))
        O.box_mapped(s, 0.06, 0.66, 0.0, 1.1, -0.2, 0.2, {"-z": "lc_box", "+z": "lc_box", "-y": None,
                                                          "+x": ("sw", "white"), "-x": ("sw", "white"),
                                                          "+y": ("sw", "white")})
        cyl_soup(s, (0.66, 1.0, 0.0), (0.75, 1.0, 0.0), 0.08, 8, ("sw", "dkgrey"))
        O.box_mapped(s, -0.25, 0.75, -0.15, 0.0, -0.3, 0.3, {"-y": None, "-z": "concrete", "+z": "concrete",
                                                            "+x": "concrete", "-x": "concrete", "+y": "concrete"})
        mb.lod(150.0); mb.add(ctx.geo(s))
        s2 = Soup()
        box_soup(s2, -0.06, 0.06, 0.0, ph, -0.06, 0.06, ("sw", "white"), skip=("-y",))
        O.box_mapped(s2, -0.5, 0.5, 2.0, 2.5, -0.12, -0.06, {"-z": "lc_lamps", "-y": None})
        O.face_quad(s2, (-0.6, 2.75, -0.08), (-0.6, 3.95, -0.08), (0.6, 3.95, -0.08), (0.6, 2.75, -0.08),
                    "crossbuck", outward=(0, 0, -1))
        mb.lod(); mb.add(ctx.geo(s2))
    mb.tag("lamp_l", (-0.25, 2.25, -0.13), (0, 0, -1))
    mb.tag("lamp_r", (0.25, 2.25, -0.13), (0, 0, -1))
    mb.tag("boom", (0.75, 1.0, 0.0), (1, 0, 0))
    return mb


def lc_boom(ctx, q, length=6.0):
    """Barrier boom: origin = pivot, lowered along +X; rotate about Z (up = +90 deg) to raise."""
    mb = ctx.start("lc_boom", q)
    s = Soup()
    st = "stripes"
    if q == "lo":
        O.box_mapped(s, 0.0, length, -0.06, 0.06, -0.05, 0.05,
                     {"-z": st, "+z": st, "+y": st, "-y": st, "+x": ("sw", "white"), "-x": None})
        box_soup(s, -0.7, -0.05, -0.12, 0.12, -0.08, 0.08, ("sw", "dkgrey"))
        mb.lod(); mb.add(ctx.geo(s))
    else:
        # tapered boom as a loft of rectangles
        n = 6
        st_ = []
        for i in range(n + 1):
            x = length * i / n
            hh = 0.07 - 0.03 * i / n
            hw = 0.05 - 0.015 * i / n
            st_.append((x, hh, hw))
        for i in range(n):
            x0, h0, w0 = st_[i]
            x1, h1, w1 = st_[i + 1]
            for side in ("-z", "+z", "+y", "-y"):
                if side == "-z":
                    q4 = ((x0, -h0, -w0), (x0, h0, -w0), (x1, h1, -w1), (x1, -h1, -w1)); o = (0, 0, -1)
                elif side == "+z":
                    q4 = ((x1, -h1, w1), (x1, h1, w1), (x0, h0, w0), (x0, -h0, w0)); o = (0, 0, 1)
                elif side == "+y":
                    q4 = ((x0, h0, -w0), (x0, h0, w0), (x1, h1, w1), (x1, h1, -w1)); o = (0, 1, 0)
                else:
                    q4 = ((x0, -h0, w0), (x0, -h0, -w0), (x1, -h1, -w1), (x1, -h1, w1)); o = (0, -1, 0)
                sub = (i / float(n), 0.0, (i + 1) / float(n), 1.0)
                if side in ("+z",):
                    sub = ((i + 1) / float(n), 0.0, i / float(n), 1.0)
                O.face_quad(s, q4[0], q4[1], q4[2], q4[3], st, sub, o)
        box_soup(s, length - 0.01, length, -0.04, 0.04, -0.035, 0.035, ("sw", "white"), skip=("-x",))
        box_soup(s, -0.9, -0.05, -0.14, 0.14, -0.09, 0.09, ("sw", "dkgrey"))
        for x in (1.2, 3.2, 5.2):
            cyl_soup(s, (x, 0.07, -0.02), (x, 0.13, -0.02), 0.04, 6, ("sw", "red"))
        mb.lod(150.0); mb.add(ctx.geo(s))
        s2 = Soup()
        O.box_mapped(s2, 0.0, length, -0.06, 0.06, -0.05, 0.05,
                     {"-z": st, "+z": st, "+y": st, "-y": None, "+x": None, "-x": None})
        mb.lod(); mb.add(ctx.geo(s2))
    for i, x in enumerate((1.2, 3.2, 5.2)):
        mb.tag("lamp_%d" % i, (x, 0.12, -0.03), (0, 0, -1))
    return mb


def lc_sign(ctx, q):
    """Standalone crossbuck (tasoristeysmerkki) on a post, faces -Z."""
    mb = ctx.start("lc_sign", q)
    s = Soup()
    if q == "lo":
        box_soup(s, -0.04, 0.04, 0.0, 2.3, -0.04, 0.04, ("sw", "galv"), skip=("-y",))
        O.face_quad(s, (-0.6, 1.75, -0.06), (-0.6, 2.95, -0.06), (0.6, 2.95, -0.06), (0.6, 1.75, -0.06),
                    "crossbuck", outward=(0, 0, -1))
    else:
        cyl_soup(s, (0, 0, 0), (0, 2.4, 0), 0.04, 8, ("sw", "galv"))
        O.face_quad(s, (-0.6, 1.75, -0.06), (-0.6, 2.95, -0.06), (0.6, 2.95, -0.06), (0.6, 1.75, -0.06),
                    "crossbuck", outward=(0, 0, -1))
        O.box_mapped(s, -0.3, 0.3, 1.2, 1.6, -0.06, -0.04, {"-z": "lc_board", "-y": ("sw", "white")})
        box_soup(s, -0.06, 0.06, 1.8, 2.9, -0.05, -0.04, ("sw", "galv"))
    mb.lod(); mb.add(ctx.geo(s))
    return mb


# ---- bridges (origin = track centre on rail top at the section start; section runs +Z, chain them)
def bridge_girder(ctx, q, L=20.0):
    mb = ctx.start("bridge_girder", q)
    s = Soup()
    x_in, x_out = 2.25, 2.55
    yb, yt = -1.4, 1.2

    def girders(s, inner=True):
        for sgn in (1, -1):
            xo, xi = sgn * x_out, sgn * x_in
            # outer face (girder painting), top, inner face
            if sgn > 0:
                O.face_quad(s, (xo, yb, 0.0), (xo, yt, 0.0), (xo, yt, L), (xo, yb, L), "girder", outward=(1, 0, 0))
                if inner:
                    O.face_quad(s, (xi, yb, L), (xi, yt, L), (xi, yt, 0.0), (xi, yb, 0.0), "girder_in",
                                outward=(-1, 0, 0))
            else:
                O.face_quad(s, (xo, yb, L), (xo, yt, L), (xo, yt, 0.0), (xo, yb, 0.0), "girder", outward=(-1, 0, 0))
                if inner:
                    O.face_quad(s, (xi, yb, 0.0), (xi, yt, 0.0), (xi, yt, L), (xi, yb, L), "girder_in",
                                outward=(1, 0, 0))
            xa, xb = sorted((xo, xi))
            s.quad_out((xa, yt, 0.0), (xa, yt, L), (xb, yt, L), (xb, yt, 0.0), ("sw", "galv_dk"), (0, 1, 0))
            s.quad_out((xa, yb, 0.0), (xb, yb, 0.0), (xb, yb, L), (xa, yb, L), ("sw", "galv_dk"), (0, -1, 0))
        # deck underside
        s.quad_out((-x_in, -0.75, 0.0), (x_in, -0.75, 0.0), (x_in, -0.75, L), (-x_in, -0.75, L), ("sw", "dkgrey"),
                   (0, -1, 0))

    girders(s)
    if q == "hi":
        for sgn in (1, -1):
            for i in range(17):
                z = i * L / 16.0
                xo = sgn * x_out
                box_soup(s, min(xo, xo + sgn * 0.08), max(xo, xo + sgn * 0.08), yb + 0.2, yt - 0.15, z - 0.07,
                         z + 0.07, ("sw", "galv_dk"), skip=("-y", "+y", "-x" if sgn > 0 else "+x"))
            # flanges
            xa, xb = sorted((sgn * (x_out + 0.15), sgn * (x_in - 0.15)))
            box_soup(s, xa, xb, yt, yt + 0.05, 0.0, L, ("sw", "galv_dk"), skip=("-z", "+z"))
            box_soup(s, xa, xb, yb - 0.05, yb, 0.0, L, ("sw", "galv_dk"), skip=("-z", "+z"))
            # cross girders below the deck
        for i in range(5):
            z = 2.0 + i * 4.0
            box_soup(s, -x_in, x_in, -1.25, -0.75, z - 0.12, z + 0.12, ("sw", "dkgrey"), skip=("+y",))
        # walkway + railing outside the right girder
        O.box_mapped(s, x_out, x_out + 0.9, -0.15, -0.08, 0.0, L,
                     {"+y": "deck", "-y": ("sw", "galv_dk"), "-z": None, "+z": None, "-x": None,
                      "+x": ("sw", "galv_dk")})
        for k in range(5):
            z0 = k * 4.0
            O.face_quad(s, (x_out + 0.9, -0.08, z0), (x_out + 0.9, 1.02, z0), (x_out + 0.9, 1.02, z0 + 4.0),
                        (x_out + 0.9, -0.08, z0 + 4.0), "railing", outward=(1, 0, 0))
        mb.lod(300.0); mb.add(ctx.geo(s))
        s2 = Soup()
        girders(s2, inner=False)
        mb.lod(); mb.add(ctx.geo(s2))
    else:
        mb.lod(); mb.add(ctx.geo(s))
    mb.tag("next", (0.0, 0.0, L), (0, 0, 1))
    return mb


def bridge_truss(ctx, q, L=20.0):
    mb = ctx.start("bridge_truss", q)
    s = Soup()
    xw = 2.7
    H = 6.0
    yb = -0.9
    if q == "lo":
        for sgn in (1, -1):
            x = sgn * xw
            if sgn > 0:
                O.face_quad(s, (x, yb, 0.0), (x, yb + H, 0.0), (x, yb + H, L), (x, yb, L), "truss", outward=(1, 0, 0))
            else:
                O.face_quad(s, (x, yb, L), (x, yb + H, L), (x, yb + H, 0.0), (x, yb, 0.0), "truss", outward=(-1, 0, 0))
        # top lateral bracing (keyed lattice, seen from below/above)
        O.face_quad(s, (-xw + 0.05, yb + H - 0.05, 0.0), (-xw + 0.05, yb + H - 0.05, L),
                    (xw - 0.05, yb + H - 0.05, L), (xw - 0.05, yb + H - 0.05, 0.0), "lattice_h", outward=(0, -1, 0))
        s.quad_out((-xw, -0.75, 0.0), (xw, -0.75, 0.0), (xw, -0.75, L), (-xw, -0.75, L), ("sw", "dkgrey"), (0, -1, 0))
        mb.lod(); mb.add(ctx.geo(s))
    else:
        tg = ("sw", "galv_dk")
        for sgn in (1, -1):
            x = sgn * xw
            # chords
            box_soup(s, x - 0.18, x + 0.18, yb, yb + 0.5, 0.0, L, tg, skip=("-z", "+z"))
            box_soup(s, x - 0.18, x + 0.18, yb + H - 0.45, yb + H, 0.0, L, tg, skip=("-z", "+z"))
            for i in range(6):
                z = 4.0 * i
                box_soup(s, x - 0.15, x + 0.15, yb + 0.5, yb + H - 0.45, max(0.0, z - 0.15), min(L, z + 0.15), tg,
                         skip=("-y", "+y"))
            for i in range(5):
                z0 = 4.0 * i
                if i % 2 == 0:
                    beam_soup(s, (x, yb + 0.5, z0 + 0.15), (x, yb + H - 0.45, z0 + 3.85), 0.26, 0.2, tg, skip_ends=True)
                else:
                    beam_soup(s, (x, yb + H - 0.45, z0 + 0.15), (x, yb + 0.5, z0 + 3.85), 0.26, 0.2, tg, skip_ends=True)
        # top bracing beams (X pattern) and portal struts
        for i in range(5):
            z0 = 4.0 * i
            beam_soup(s, (-xw, yb + H - 0.2, z0), (xw, yb + H - 0.2, z0 + 4.0), 0.12, 0.12, tg, skip_ends=True)
            beam_soup(s, (xw, yb + H - 0.2, z0), (-xw, yb + H - 0.2, z0 + 4.0), 0.12, 0.12, tg, skip_ends=True)
        for i in range(6):
            beam_soup(s, (-xw, yb + H - 0.3, 4.0 * i), (xw, yb + H - 0.3, 4.0 * i), 0.16, 0.25, tg, skip_ends=True)
        for i in range(6):
            box_soup(s, -xw, xw, -1.25, -0.75, max(0.0, 4.0 * i - 0.12), min(L, 4.0 * i + 0.12), ("sw", "dkgrey"),
                     skip=("+y",))
        s.quad_out((-xw + 0.2, -0.74, 0.0), (xw - 0.2, -0.74, 0.0), (xw - 0.2, -0.74, L), (-xw + 0.2, -0.74, L),
                   ("sw", "dkgrey"), (0, -1, 0))
        mb.lod(300.0); mb.add(ctx.geo(s))
        s2 = Soup()
        for sgn in (1, -1):
            x = sgn * xw
            if sgn > 0:
                O.face_quad(s2, (x, yb, 0.0), (x, yb + H, 0.0), (x, yb + H, L), (x, yb, L), "truss", outward=(1, 0, 0))
            else:
                O.face_quad(s2, (x, yb, L), (x, yb + H, L), (x, yb + H, 0.0), (x, yb, 0.0), "truss", outward=(-1, 0, 0))
        mb.lod(); mb.add(ctx.geo(s2))
    mb.tag("next", (0.0, 0.0, L), (0, 0, 1))
    return mb


# ---- tunnel portal (face at z = 0 toward -Z; origin = rail top at the track centre)
def tunnel_portal(ctx, q):
    mb = ctx.start("tunnel_portal", q)
    s = Soup()
    seg = 6 if q == "lo" else 12
    R, yc, hw = 3.3, 4.6, 3.3
    X0, X1 = -7.0, 7.0
    Y0, Y1 = GROUND, GROUND + 11.0
    rect = ((X0, Y1, 0.0), (1.0, 0.0, 0.0), (0.0, -1.0, 0.0), X1 - X0, Y1 - Y0)
    # portal painting covers the top 7 m (y from Y1 - 7 to Y1); lower parts use the concrete region
    up = (X0, Y1, 0.0), (1.0, 0.0, 0.0), (0.0, -1.0, 0.0), X1 - X0, 7.0
    ysplit = Y1 - 7.0

    def reg_for(ya, yb_):
        return "portal" if min(ya, yb_) >= ysplit - 1e-6 else "concrete"

    # arch: fan quads from arch points up to the top edge
    arch = [(R * math.cos(math.pi * k / seg), yc + R * math.sin(math.pi * k / seg)) for k in range(seg + 1)]
    for k in range(seg):
        (ax, ay), (bx, by) = arch[k], arch[k + 1]
        # project arch points straight up to the top edge (keeps quads convex)
        p = [(ax, ay, 0.0), (ax, Y1, 0.0), (bx, Y1, 0.0), (bx, by, 0.0)]
        O.poly_face(s, p, "portal", up, (0, 0, -1))
    # beside the arch: concrete below ysplit, portal painting above (rectangles x in R..X1, mirrored)
    for sgn in (1, -1):
        xa, xb = sorted((sgn * hw, sgn * X1))
        O.poly_face(s, [(xa, Y0, 0.0), (xa, ysplit, 0.0), (xb, ysplit, 0.0), (xb, Y0, 0.0)], "concrete",
                    ((xa, ysplit, 0.0), (1, 0, 0), (0, -1, 0), xb - xa, ysplit - Y0), (0, 0, -1))
        O.poly_face(s, [(xa, ysplit, 0.0), (xa, yc, 0.0), (xb, yc, 0.0), (xb, ysplit, 0.0)], "portal", up, (0, 0, -1))
        O.poly_face(s, [(xa, yc, 0.0), (xa, Y1, 0.0), (xb, Y1, 0.0), (xb, yc, 0.0)], "portal", up, (0, 0, -1))
    # coping on top
    O.box_mapped(s, X0 - 0.2, X1 + 0.2, Y1, Y1 + 0.35, -0.25, 0.6, {"-y": None, "+z": None, "-z": "concrete",
                                                                     "+y": "concrete", "+x": "concrete",
                                                                     "-x": "concrete"})
    # tunnel lining sleeve (inside, dark), 12 m deep
    D = 12.0
    prof = [(hw, GROUND)] + [(x, y) for x, y in arch] + [(-hw, GROUND)]
    for k in range(len(prof) - 1):
        (ax, ay), (bx, by) = prof[k], prof[k + 1]
        o = (-(ax + bx) * 0.5, -((ay + by) * 0.5 - yc), 0.0)
        s.quad_out((ax, ay, 0.0), (bx, by, 0.0), (bx, by, D), (ax, ay, D), ("face", "tunnel_in", (0, Y1, 0.0),
                   (1, 0, 0), (0, 0, 1), 8.0, D), o)
    # black end cap deep inside
    O.poly_face(s, [(x, y, D) for x, y in prof], ("sw", "black"), rect, (0, 0, -1))
    # wing walls (stone), angled back
    for sgn in (1, -1):
        xa = sgn * X1
        xb = sgn * (X1 + 4.0)
        p = [(xa, Y0, 0.0), (xa, Y1, 0.0), (xb, Y0 + 3.0, 4.0), (xb, Y0, 4.0)]
        if sgn < 0:
            p = [p[3], p[2], p[1], p[0]]
        O.poly_face(s, p, "stone", ((min(xa, xb), Y1, 0.0), (sgn * 0.707, 0, 0.707), (0, -1, 0), 5.66, 11.0),
                    (sgn * -0.3, 0, -1))
    if q == "hi":
        # raised arch ring (keystone band) and rock face around (stone), drainage ledge
        ring_r0, ring_r1 = R, R + 0.55
        for k in range(seg):
            a0, a1 = math.pi * k / seg, math.pi * (k + 1) / seg
            p0 = (ring_r0 * math.cos(a0), yc + ring_r0 * math.sin(a0))
            p1 = (ring_r0 * math.cos(a1), yc + ring_r0 * math.sin(a1))
            q0 = (ring_r1 * math.cos(a0), yc + ring_r1 * math.sin(a0))
            q1 = (ring_r1 * math.cos(a1), yc + ring_r1 * math.sin(a1))
            z = -0.15
            O.poly_face(s, [(p0[0], p0[1], z), (q0[0], q0[1], z), (q1[0], q1[1], z), (p1[0], p1[1], z)], "portal", up,
                        (0, 0, -1))
            s.quad_out((q0[0], q0[1], z), (q1[0], q1[1], z), (q1[0], q1[1], 0.0), (q0[0], q0[1], 0.0),
                       ("sw", "conc"), (math.cos((a0 + a1) / 2), math.sin((a0 + a1) / 2), 0))
            s.quad_out((p0[0], p0[1], z), (p1[0], p1[1], z), (p1[0], p1[1], 0.0), (p0[0], p0[1], 0.0),
                       ("sw", "conc"), (-math.cos((a0 + a1) / 2), -math.sin((a0 + a1) / 2), 0))
        for sgn in (1, -1):
            xa, xb = sorted((sgn * hw, sgn * (hw + 0.55)))
            O.poly_face(s, [(xa, GROUND, -0.15), (xa, yc, -0.15), (xb, yc, -0.15), (xb, GROUND, -0.15)], "concrete",
                        ((xa, yc, -0.15), (1, 0, 0), (0, -1, 0), 0.55, yc - GROUND), (0, 0, -1))
            xo = sgn * (hw + 0.55)
            s.quad_out((xo, GROUND, -0.15), (xo, yc, -0.15), (xo, yc, 0.0), (xo, GROUND, 0.0), ("sw", "conc"),
                       (sgn, 0, 0))
        # rock mass above / beside the portal (stone, sloping back)
        O.poly_face(s, [(X0 - 0.2, Y1 + 0.35, 0.6), (X0 - 1.0, Y1 + 4.5, 3.6), (X1 + 1.0, Y1 + 4.5, 3.6),
                        (X1 + 0.2, Y1 + 0.35, 0.6)], "stone",
                    ((X0, Y1 + 4.5, 0.6), (1, 0, 0), (0, -0.8, -0.6), 14.0, 5.2), (0, 0.6, -0.8))
    mb.lod(); mb.add(ctx.geo(s, crease=30.0))
    mb.tag("inside", (0.0, 0.0, D), (0, 0, 1))
    return mb


# ------------------------------------------------------------------------------------------------ build
OBJS = [
    ("sighead_main", lambda c, q: sighead(c, "main", q)),
    ("sighead_dist", lambda c, q: sighead(c, "dist", q)),
    ("sighead_comb", lambda c, q: sighead(c, "comb", q)),
    ("sig_mast", sig_mast), ("sig_gantry", sig_gantry),
    ("cat_mast", cat_mast), ("cat_portal", cat_portal),
    ("lc_post", lc_post), ("lc_boom", lc_boom), ("lc_sign", lc_sign),
    ("bridge_girder", bridge_girder), ("bridge_truss", bridge_truss), ("tunnel_portal", tunnel_portal),
]
ASSETS = []
for _n, _f in OBJS:
    ASSETS += [{"file": "mesh/%s_lo.msh" % _n, "class": "obj_lo"}, {"file": "mesh/%s_hi.msh" % _n, "class": "obj_hi"}]
ASSETS += ["tex/m_line_hi.bmp", "tex/m_line_lo.bmp", "tex/m_linek_hi.bmp", "tex/m_linek_lo.bmp"]


def build(out_dir, kit):
    import preview_models as PV
    A, K = paint_atlases()
    hi, lo = A.images((256, 128))
    kit.save_bmp("tex/m_line_hi.bmp", hi)
    kit.save_bmp("tex/m_line_lo.bmp", lo)
    khi, klo = K.images((256, 128))
    kit.save_bmp("tex/m_linek_hi.bmp", khi, keyed=True)
    kit.save_bmp("tex/m_linek_lo.bmp", klo, keyed=True)
    ctx = Ctx(A, K)
    built = {}
    for name, fn in OBJS:
        mlo = fn(ctx, "lo")
        mhi = fn(ctx, "hi")
        kit.save_msh("mesh/%s_lo.msh" % name, mlo)
        kit.save_msh("mesh/%s_hi.msh" % name, mhi)
        built[name] = (mlo, mhi)
        if kit.previews:
            PV.object_previews(kit, name, mlo, mhi)
    PV.OBJECTS.update(built)
    if kit.previews:
        PV.lineside_scene(kit)


if __name__ == "__main__":
    import build_models
    import sys
    sys.exit(build_models.main(["lineside"] + sys.argv[1:]))
