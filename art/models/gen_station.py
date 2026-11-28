"""gen_station.py - station items and buildings (A3): platform canopy (12 m section), glass shelter, Finnish wooden
station building, red and yellow wooden houses, 5-storey apartment block, industrial hall. lo + hi.
One opaque atlas m_bldg_hi/lo. Objects stand on y = 0 (ground, or the platform top for canopy/shelter) and face -Z.
"""
import math
import random
import mk
import obj as O
from mk import M, C, Soup, Atlas, Canvas, box_soup, cyl_soup, beam_soup

REG = {
    "stn_front": (0, 0, 128, 48), "stn_end": (128, 0, 48, 48), "stn_gable": (176, 0, 32, 48),
    "roof_red": (208, 0, 48, 48),
    "house_side": (0, 48, 64, 40), "house_end": (64, 48, 48, 40), "roof_dark": (112, 48, 48, 40),
    "houseY_side": (160, 48, 64, 40), "houseY_end": (224, 48, 32, 40),
    "block_long": (0, 88, 128, 64), "block_end": (128, 88, 48, 64), "roof_flat": (176, 88, 32, 32),
    "hall_door": (208, 88, 48, 32), "hall_long": (0, 152, 128, 40), "hall_end": (128, 152, 64, 40),
    "roof_tin": (192, 152, 64, 40), "canopy_top": (0, 192, 64, 32), "canopy_under": (64, 192, 64, 32),
    "shelter": (128, 192, 64, 48), "sw1": (192, 192, 32, 64), "sw2": (224, 192, 32, 64),
    "blk_win": (176, 120, 32, 32), "bench": (0, 224, 64, 16), "board": (64, 224, 32, 32), "ad": (96, 224, 32, 32),
    "block_roofbox": (0, 240, 64, 16),
}
YELLOW = (214, 178, 96)          # Finnish ochre-yellow station boarding
PUNAMULTA = (142, 46, 34)        # red ochre
TRIM = (238, 236, 226)
SW1 = [("trim", TRIM), ("door", (98, 62, 40)), ("win", (40, 52, 64)), ("brick", (128, 66, 52))]
SW2 = [("plinth", (124, 120, 112)), ("steel", (70, 74, 78)), ("bench", (60, 92, 70)), ("dkgrey", (52, 54, 58))]


def boards(cv, x0, y0, x1, y1, col, pitch=0.18, vertical=True):
    cv.rect(x0, y0, x1, y1, col)
    if vertical:
        x = x0
        while x < x1:
            cv.line([(x, y0), (x, y1)], mk.shade(col, 0.82), 0.022)
            x += pitch
    else:
        y = y0
        while y < y1:
            cv.line([(x0, y), (x1, y)], mk.shade(col, 0.82), 0.022)
            y += pitch


def window(cv, cx, y0, w, h, frame=TRIM, panes=(2, 3), fw=0.08):
    cv.rect(cx - w / 2 - fw, y0 - fw, cx + w / 2 + fw, y0 + h + fw, frame)
    cv.glass(cx - w / 2, y0, cx + w / 2, y0 + h, r=0.0)
    nx, ny = panes
    for i in range(1, nx):
        x = cx - w / 2 + w * i / nx
        cv.rect(x - 0.025, y0, x + 0.025, y0 + h, frame)
    for j in range(1, ny):
        y = y0 + h * j / ny
        cv.rect(cx - w / 2, y - 0.02, cx + w / 2, y + 0.02, frame)
    cv.rect(cx - w / 2 - fw - 0.04, y0 - fw - 0.06, cx + w / 2 + fw + 0.04, y0 - fw, mk.shade(frame, 0.85))


def door(cv, cx, w, h, col=(98, 62, 40), frame=TRIM, glass=True):
    cv.rect(cx - w / 2 - 0.08, 0, cx + w / 2 + 0.08, h + 0.08, frame)
    cv.rect(cx - w / 2, 0, cx + w / 2, h, col)
    cv.rect(cx - 0.015, 0, cx + 0.015, h, mk.shade(col, 0.6))
    if glass:
        for s in (-1, 1):
            cv.glass(cx + s * w * 0.25 - w * 0.15, h * 0.55, cx + s * w * 0.25 + w * 0.15, h - 0.15, r=0.0)


def gable_end(cv, W, wall_h, ridge_h, col, trim=TRIM, pitch=0.18, win=True):
    cv.rect(0, 0, W, ridge_h, (0, 0, 0))
    boards(cv, 0, 0, W, wall_h, col, pitch)
    cv.poly([(0, wall_h), (W * 0.5, ridge_h), (W, wall_h)], col)
    x = 0.0
    while x < W:
        yt = wall_h + (ridge_h - wall_h) * (1 - abs(x - W * 0.5) / (W * 0.5))
        cv.line([(x, wall_h), (x, yt)], mk.shade(col, 0.82), 0.022)
        x += pitch
    cv.rect(0, wall_h - 0.12, W, wall_h, trim)
    cv.rect(0, 0, 0.14, wall_h, trim)
    cv.rect(W - 0.14, 0, W, wall_h, trim)
    if win:
        window(cv, W * 0.5, wall_h + 0.5, 0.7, 0.9, panes=(2, 2))


def paint():
    A = Atlas(REG)
    r = random.Random(17)
    # ---- station (22 x 4.4 m wall, plinth 0.5): ochre boards, white trim, tall windows, doors
    W, H = 22.0, 4.4
    cv = A.canvas("stn_front", W, H)
    boards(cv, 0, 0, W, H, YELLOW)
    cv.rect(0, 0, W, 0.5, (124, 120, 112))
    cv.rect(0, H - 0.25, W, H, TRIM)
    cv.rect(0, 0.5, W, 0.62, TRIM)
    for x in (0, W - 0.16):
        cv.rect(x, 0, x + 0.16, H, TRIM)
    for k, cx in enumerate([1.8, 3.6, 5.4, 8.4, 13.6, 16.6, 18.4, 20.2]):
        window(cv, cx, 1.35, 0.95, 1.9, panes=(2, 3))
    door(cv, 11.0 - 1.2, 1.3, 2.6)
    door(cv, 11.0 + 1.2, 1.3, 2.6)
    cv.rect(10.4, 2.95, 11.6, 3.45, (30, 60, 140))      # blue station sign plate (no text)
    cv.frame(10.4, 2.95, 11.6, 3.45, TRIM, 0.04)
    cv.noise(4, 301)
    A.put("stn_front", cv.img)
    cv = A.canvas("stn_end", 9.0, 7.7)
    gable_end(cv, 9.0, H, 7.7, YELLOW)
    cv.rect(0, 0, 9.0, 0.5, (124, 120, 112))
    window(cv, 2.6, 1.35, 0.95, 1.9)
    window(cv, 6.4, 1.35, 0.95, 1.9)
    cv.noise(4, 302)
    A.put("stn_end", cv.img)
    cv = A.canvas("stn_gable", 6.0, 3.3)
    cv.rect(0, 0, 6.0, 3.3, (0, 0, 0))
    cv.poly([(0, 0), (3.0, 3.3), (6.0, 0)], YELLOW)
    x = 0.0
    while x < 6.0:
        cv.line([(x, 0), (x, 3.3 * (1 - abs(x - 3.0) / 3.0))], mk.shade(YELLOW, 0.82), 0.022)
        x += 0.18
    cv.rect(0, 0, 6.0, 0.12, TRIM)
    window(cv, 3.0, 0.5, 1.4, 1.2, panes=(3, 2))
    A.put("stn_gable", cv.img)
    for name, col in (("roof_red", (128, 44, 36)), ("roof_dark", (54, 56, 60)), ("roof_tin", (150, 154, 156))):
        cv = A.canvas(name, 6.0, 6.0, col)
        x = 0.0
        while x < 6.0:
            cv.rect(x, 0, x + 0.04, 6.0, mk.shade(col, 1.18))
            x += 0.5 if name != "roof_tin" else 0.25
        cv.noise(5, 303)
        A.put(name, cv.img)
    # ---- houses (10 m x 3.0 m wall; end 7 m x 5.6 incl. gable)
    for side, end, col in (("house_side", "house_end", PUNAMULTA), ("houseY_side", "houseY_end", YELLOW)):
        cv = A.canvas(side, 10.0, 3.0)
        boards(cv, 0, 0, 10.0, 3.0, col, pitch=0.15, vertical=(col == PUNAMULTA))
        cv.rect(0, 0, 10.0, 0.4, (124, 120, 112))
        cv.rect(0, 2.85, 10.0, 3.0, TRIM)
        for x in (0, 9.85):
            cv.rect(x, 0, x + 0.15, 3.0, TRIM)
        for cx in (1.8, 3.6, 6.8, 8.6):
            window(cv, cx, 1.0, 0.8, 1.2, panes=(2, 2))
        door(cv, 5.2, 0.9, 2.1, glass=False)
        cv.noise(4, 304)
        A.put(side, cv.img)
        cv = A.canvas(end, 7.0, 5.6)
        gable_end(cv, 7.0, 3.0, 5.6, col, pitch=0.15)
        cv.rect(0, 0, 7.0, 0.4, (124, 120, 112))
        window(cv, 2.0, 1.0, 0.8, 1.2, panes=(2, 2))
        window(cv, 5.0, 1.0, 0.8, 1.2, panes=(2, 2))
        cv.noise(4, 305)
        A.put(end, cv.img)
    # ---- apartment block (40 x 16 m: plinth + 5 floors), end 12 x 16
    BC = (214, 210, 198)
    cv = A.canvas("block_long", 40.0, 16.0, BC)
    cv.rect(0, 0, 40.0, 1.0, (150, 146, 138))
    for f in range(5):
        y = 1.0 + f * 3.0
        cv.line([(0, y), (40, y)], mk.shade(BC, 0.9), 0.04)
        for k in range(12):
            cx = 1.7 + k * 3.3
            cv.rect(cx - 0.8, y + 0.9, cx + 0.8, y + 2.3, (60, 66, 72))
            cv.glass(cx - 0.72, y + 0.95, cx + 0.72, y + 2.25, r=0.0)
            cv.rect(cx - 0.02, y + 0.95, cx + 0.02, y + 2.25, (200, 200, 196))
            if r.random() < 0.3:
                cv.rect(cx - 0.72, y + 1.6, cx + 0.72, y + 2.25, (186, 170, 120))   # curtains
    for cx in (10.0, 30.0):
        cv.rect(cx - 0.8, 0, cx + 0.8, 2.4, (90, 70, 50))
        cv.rect(cx - 0.9, 2.4, cx + 0.9, 2.6, (150, 146, 138))
    cv.rect(0, 15.7, 40.0, 16.0, mk.shade(BC, 0.8))
    cv.noise(5, 306)
    A.put("block_long", cv.img)
    cv = A.canvas("block_end", 12.0, 16.0, BC)
    cv.rect(0, 0, 12.0, 1.0, (150, 146, 138))
    for f in range(5):
        y = 1.0 + f * 3.0
        for cx in (3.0, 9.0):
            cv.rect(cx - 0.6, y + 0.9, cx + 0.6, y + 2.3, (60, 66, 72))
            cv.glass(cx - 0.52, y + 0.95, cx + 0.52, y + 2.25, r=0.0)
    cv.rect(0, 15.7, 12.0, 16.0, mk.shade(BC, 0.8))
    cv.noise(5, 307)
    A.put("block_end", cv.img)
    cv = A.canvas("roof_flat", 4.0, 4.0, (70, 70, 72))
    cv.noise(10, 308)
    A.put("roof_flat", cv.img)
    cv = A.canvas("blk_win", 3.3, 3.0, BC)
    cv.rect(0.2, 0.0, 3.1, 1.1, (196, 192, 182))
    cv.rect(0.2, 0.0, 3.1, 0.08, (150, 146, 138))
    for i in range(10):
        cv.rect(0.3 + i * 0.28, 0.1, 0.34 + i * 0.28, 1.05, (170, 166, 158))
    A.put("blk_win", cv.img)
    cv = A.canvas("block_roofbox", 4.0, 1.0, (150, 146, 138))
    cv.rect(1.5, 0, 2.4, 0.85, (90, 70, 50))
    A.put("block_roofbox", cv.img)
    # ---- industrial hall (40 x 8 m wall), end 20 x 8 (+ low gable painted in)
    HC = (166, 170, 172)
    cv = A.canvas("hall_long", 40.0, 8.0, HC)
    x = 0.0
    while x < 40.0:
        cv.rect(x, 0, x + 0.06, 8.0, mk.shade(HC, 0.85))
        x += 0.25
    cv.rect(0, 0, 40.0, 0.6, (124, 120, 112))
    cv.rect(0, 6.2, 40.0, 6.7, (40, 80, 150))
    for cx in (8.0, 20.0, 32.0):
        cv.rect(cx - 2.2, 0, cx + 2.2, 4.6, (120, 124, 126))
        for k in range(10):
            cv.line([(cx - 2.2, 0.46 * k), (cx + 2.2, 0.46 * k)], (100, 104, 106), 0.04)
    for k in range(8):
        cv.glass(2.0 + k * 5.0, 5.0, 4.0 + k * 5.0, 5.8, r=0.0)
    cv.noise(5, 309)
    A.put("hall_long", cv.img)
    cv = A.canvas("hall_end", 20.0, 8.0, HC)
    x = 0.0
    while x < 20.0:
        cv.rect(x, 0, x + 0.06, 8.0, mk.shade(HC, 0.85))
        x += 0.25
    cv.rect(0, 0, 20.0, 0.6, (124, 120, 112))
    cv.rect(7.0, 0, 13.0, 5.0, (120, 124, 126))
    cv.noise(5, 310)
    A.put("hall_end", cv.img)
    cv = A.canvas("hall_door", 4.0, 2.0, (120, 124, 126))
    A.put("hall_door", cv.img)
    # ---- canopy + shelter
    cv = A.canvas("canopy_top", 6.0, 3.0, (120, 124, 128))
    x = 0.0
    while x < 6.0:
        cv.rect(x, 0, x + 0.05, 3.0, (140, 144, 148))
        x += 0.2
    cv.noise(5, 311)
    A.put("canopy_top", cv.img)
    cv = A.canvas("canopy_under", 6.0, 3.0, (176, 150, 112))
    y = 0.0
    while y < 3.0:
        cv.line([(0, y), (6.0, y)], (150, 126, 92), 0.02)
        y += 0.12
    A.put("canopy_under", cv.img)
    cv = A.canvas("shelter", 4.0, 2.6, (70, 74, 78))
    for k in range(4):
        cv.glass(0.08 + k * 0.98, 0.25, 0.98 + k * 0.98, 2.45, r=0.0, tint=(110, 132, 146))
    A.put("shelter", cv.img)
    cv = A.canvas("bench", 2.0, 0.5, (60, 92, 70))
    for k in range(4):
        cv.rect(0, 0.04 + k * 0.12, 2.0, 0.1 + k * 0.12, (80, 116, 90))
    A.put("bench", cv.img)
    cv = A.canvas("board", 1.0, 1.0, (240, 240, 236))
    cv.rect(0, 0.8, 1.0, 1.0, (30, 60, 140))
    for k in range(6):
        cv.rect(0.1, 0.1 + k * 0.11, 0.9 if k % 2 else 0.7, 0.15 + k * 0.11, (90, 90, 90))
    A.put("board", cv.img)
    cv = A.canvas("ad", 1.0, 1.0, (240, 200, 60))
    cv.ellipse(0.5, 0.55, 0.3, 0.3, (200, 60, 40))
    A.put("ad", cv.img)
    A.swatches("sw1", SW1)
    A.swatches("sw2", SW2)
    return A


class Ctx(object):
    def __init__(self, A):
        self.A = A
        self.uv = O.ObjUV({"bldg": A})

    def start(self, name, q):
        mb = M.MeshBuilder("%s_%s" % (name, q))
        self.m = mb.material("bldg", tex="m_bldg_%s" % q)
        return mb

    def geo(self, s, crease=30.0, wrap=0.9):
        return O.geo(s, self.uv, lambda k: self.m, crease=crease, wrap=wrap)


def walls_gabled(s, W, D, H, R, front, end, side_back=None, end_reg_h=None):
    """Box walls W (x) x D (z) x H with gable ends at +-x up to ridge R (ridge along X? no: along X means gables on
    the x ends). Front = -Z face. Regions: front/back long walls, end = pentagon incl. gable."""
    hw, hd = W * 0.5, D * 0.5
    O.face_quad(s, (-hw, 0, -hd), (-hw, H, -hd), (hw, H, -hd), (hw, 0, -hd), front)
    O.face_quad(s, (hw, 0, hd), (hw, H, hd), (-hw, H, hd), (-hw, 0, hd), side_back or front)
    for sgn in (1, -1):
        x = sgn * hw
        pts = [(x, 0, -sgn * hd), (x, H, -sgn * hd), (x, R, 0.0), (x, H, sgn * hd), (x, 0, sgn * hd)]
        rect = ((x, R, -sgn * hd), (0, 0, sgn), (0, -1, 0), D, R)
        O.poly_face(s, pts, end, rect, (sgn, 0, 0))


def gable_roof(s, W, D, H, R, ov, reg, thick=0.0, under=None):
    """Saddle roof, ridge along X at height R, eaves at H, overhang ov on every side."""
    hw, hd = W * 0.5 + ov, D * 0.5 + ov
    slope = (R - H) / (D * 0.5)
    ye = H - ov * slope
    for sgn in (-1, 1):
        a = (-hw, ye, sgn * hd); b = (-hw, R, 0.0); c = (hw, R, 0.0); d = (hw, ye, sgn * hd)
        if sgn > 0:
            a, b, c, d = d, c, b, a
        O.face_quad(s, a, b, c, d, reg, outward=(0, 1, sgn * slope))
        if thick > 0:
            # fascia along the eave + underside
            e0 = (a[0], a[1] - thick, a[2]); e1 = (d[0], d[1] - thick, d[2])
            s.quad_out(e0, a, d, e1, ("sw", "trim"), (0, 0, sgn))
            if under:
                ia = (a[0], a[1] - thick, a[2] - sgn * ov); idd = (d[0], d[1] - thick, d[2] - sgn * ov)
                s.quad_out(ia, e0, e1, idd, under, (0, -1, 0))
    if thick > 0:
        # barge boards: thin strips along both slopes at each gable end, plus the roof underside at the gables
        for sgn in (-1, 1):
            x = sgn * hw
            for sz in (-1, 1):
                s.quad_out((x, ye - thick, sz * hd), (x, ye, sz * hd), (x, R, 0.0), (x, R - thick, 0.0),
                           ("sw", "trim"), (sgn, 0, 0))
                if under:
                    xi = sgn * (hw - ov)
                    s.quad_out((x, ye - thick, sz * hd), (x, R - thick, 0.0), (xi, R - thick, 0.0),
                               (xi, ye - thick, sz * hd), under, (0, -1, 0))


def chimney(s, x, z, y0, y1, w=0.6):
    box_soup(s, x - w / 2, x + w / 2, y0, y1, z - w / 2, z + w / 2, ("sw", "brick"), skip=("-y",))
    box_soup(s, x - w / 2 - 0.05, x + w / 2 + 0.05, y1, y1 + 0.1, z - w / 2 - 0.05, z + w / 2 + 0.05, ("sw", "plinth"))


# ---- station
def station(ctx, q):
    mb = ctx.start("station", q)
    s = Soup()
    W, D, H, R = 22.0, 9.0, 4.4, 7.7
    walls_gabled(s, W, D, H, R, "stn_front", "stn_end")
    if q == "lo":
        gable_roof(s, W, D, H, R, 0.6, "roof_red")
        # cross gable on the front: triangle + two roof planes
        gx, gh = 3.0, 3.3
        z = -D * 0.5
        O.poly_face(s, [(-gx, H, z - 0.01), (0.0, H + gh, z - 0.01), (gx, H, z - 0.01)], "stn_gable",
                    ((-gx, H + gh, z), (1, 0, 0), (0, -1, 0), 2 * gx, gh), (0, 0, -1))
        for sgn in (-1, 1):
            a = (sgn * (gx + 0.4), H - 0.3, z - 0.6); b = (0.0, H + gh + 0.1, z - 0.6)
            c = (0.0, H + gh + 0.1, z + 2.6); d = (sgn * (gx + 0.4), H - 0.3 + 0.0, z + 2.6)
            O.face_quad(s, a, b, c, d, "roof_red", outward=(sgn, 1, 0))
        mb.lod(); mb.add(ctx.geo(s))
    else:
        gable_roof(s, W, D, H, R, 0.7, "roof_red", thick=0.18, under=("sw", "trim"))
        O.box_mapped(s, -W * 0.5 - 0.05, W * 0.5 + 0.05, 0.0, 0.5, -D * 0.5 - 0.05, D * 0.5 + 0.05,
                     {"-y": None, "+y": None, "-z": ("sw", "plinth"), "+z": ("sw", "plinth"),
                      "-x": ("sw", "plinth"), "+x": ("sw", "plinth")})
        gx, gh = 3.0, 3.3
        z = -D * 0.5
        O.poly_face(s, [(-gx, H, z - 0.6), (0.0, H + gh, z - 0.6), (gx, H, z - 0.6)], "stn_gable",
                    ((-gx, H + gh, z - 0.6), (1, 0, 0), (0, -1, 0), 2 * gx, gh), (0, 0, -1))
        for sgn in (-1, 1):
            # dormer side walls (triangles) and roof planes
            s.add_out((sgn * gx, H, z - 0.6), (sgn * gx, H, z + 1.4), (0.0, H + gh, z - 0.6), ("sw", "trim"),
                      (sgn, 0, 0))
            a = (sgn * (gx + 0.45), H - 0.35, z - 0.9); b = (0.0, H + gh + 0.12, z - 0.9)
            c = (0.0, H + gh + 0.12, z + 3.0); d = (sgn * (gx + 0.45), H - 0.35, z + 3.0)
            O.face_quad(s, a, b, c, d, "roof_red", outward=(sgn, 1.2, 0))
            s.quad_out((a[0], a[1] - 0.15, a[2]), a, b, (b[0], b[1] - 0.15, b[2]), ("sw", "trim"), (0, 0, -1))
        chimney(s, -5.5, 0.8, R - 1.0, R + 1.1)
        chimney(s, 6.0, 0.8, R - 1.0, R + 1.1)
        # door canopy with brackets, bench, lamps
        O.box_mapped(s, -2.2, 2.2, 3.0, 3.1, -D * 0.5 - 1.2, -D * 0.5, {"+y": "roof_red", "-y": ("sw", "trim")})
        for x in (-2.0, 2.0):
            beam_soup(s, (x, 2.4, -D * 0.5), (x, 3.0, -D * 0.5 - 1.1), 0.08, 0.08, ("sw", "trim"))
        for x in (-6.5, 6.5):
            O.box_mapped(s, x - 1.0, x + 1.0, 0.42, 0.48, -D * 0.5 - 0.6, -D * 0.5 - 0.15,
                         {"+y": "bench", "-y": ("sw", "steel")})
            O.face_quad(s, (x - 1.0, 0.5, -D * 0.5 - 0.12), (x - 1.0, 0.95, -D * 0.5 - 0.12),
                        (x + 1.0, 0.95, -D * 0.5 - 0.12), (x + 1.0, 0.5, -D * 0.5 - 0.12), "bench")
            for dx in (-0.8, 0.8):
                box_soup(s, x + dx - 0.03, x + dx + 0.03, 0.0, 0.42, -D * 0.5 - 0.55, -D * 0.5 - 0.2, ("sw", "steel"),
                         skip=("-y",))
        for x in (-W * 0.5 + 0.5, W * 0.5 - 0.5):
            cyl_soup(s, (x, 0.5, -D * 0.5 - 0.08), (x, H, -D * 0.5 - 0.08), 0.05, 6, ("sw", "steel"), caps=False)
        mb.lod(300.0); mb.add(ctx.geo(s))
        s2 = Soup()
        walls_gabled(s2, W, D, H, R, "stn_front", "stn_end")
        gable_roof(s2, W, D, H, R, 0.6, "roof_red")
        mb.lod(); mb.add(ctx.geo(s2))
    mb.tag("door", (0.0, 0.0, -D * 0.5), (0, 0, -1))
    return mb


# ---- houses
def house(ctx, q, name, side, end):
    mb = ctx.start(name, q)
    s = Soup()
    W, D, H, R = 10.0, 7.0, 3.0, 5.6
    walls_gabled(s, W, D, H, R, side, end)
    if q == "lo":
        gable_roof(s, W, D, H, R, 0.4, "roof_dark")
        mb.lod(); mb.add(ctx.geo(s))
    else:
        gable_roof(s, W, D, H, R, 0.5, "roof_dark", thick=0.15, under=("sw", "trim"))
        O.box_mapped(s, -W * 0.5 - 0.04, W * 0.5 + 0.04, 0.0, 0.4, -D * 0.5 - 0.04, D * 0.5 + 0.04,
                     {"-y": None, "+y": None, "-z": ("sw", "plinth"), "+z": ("sw", "plinth"),
                      "-x": ("sw", "plinth"), "+x": ("sw", "plinth")})
        chimney(s, 0.6, 0.6, R - 0.8, R + 0.9, 0.55)
        # porch roof + steps at the door (door at x = 0.2 on the front)
        O.box_mapped(s, -0.6, 1.0, 2.3, 2.38, -D * 0.5 - 1.0, -D * 0.5, {"+y": "roof_dark", "-y": ("sw", "trim")})
        for x in (-0.55, 0.95):
            box_soup(s, x - 0.05, x + 0.05, 0.0, 2.3, -D * 0.5 - 0.95, -D * 0.5 - 0.85, ("sw", "trim"), skip=("-y",))
        box_soup(s, -0.5, 0.9, 0.0, 0.2, -D * 0.5 - 0.9, -D * 0.5 - 0.01, ("sw", "plinth"), skip=("-y", "+z"))
        box_soup(s, -0.45, 0.85, 0.2, 0.4, -D * 0.5 - 0.5, -D * 0.5 - 0.01, ("sw", "plinth"), skip=("-y", "+z"))
        mb.lod(250.0); mb.add(ctx.geo(s))
        s2 = Soup()
        walls_gabled(s2, W, D, H, R, side, end)
        gable_roof(s2, W, D, H, R, 0.4, "roof_dark")
        mb.lod(); mb.add(ctx.geo(s2))
    return mb


# ---- apartment block
def block(ctx, q):
    mb = ctx.start("block", q)
    s = Soup()
    W, D, H = 40.0, 12.0, 16.0
    O.box_mapped(s, -W / 2, W / 2, 0.0, H, -D / 2, D / 2,
                 {"-z": "block_long", "+z": "block_long", "-x": "block_end", "+x": "block_end", "+y": "roof_flat",
                  "-y": None})
    if q == "hi":
        # balconies on the front (-Z): 5 floors x 6 (every second window column)
        for f in range(5):
            y = 1.0 + f * 3.0
            for k in range(6):
                cx = -W / 2 + 1.7 + (2 * k + 1) * 3.3
                O.box_mapped(s, cx - 1.45, cx + 1.45, y, y + 1.1, -D / 2 - 1.3, -D / 2,
                             {"-z": "blk_win", "+x": "blk_win", "-x": "blk_win", "+y": ("sw", "plinth"),
                              "-y": ("sw", "plinth"), "+z": None})
        # parapet + stair housings on the roof
        O.box_mapped(s, -W / 2, W / 2, H, H + 0.4, -D / 2, -D / 2 + 0.2, {"-y": None})
        O.box_mapped(s, -W / 2, W / 2, H, H + 0.4, D / 2 - 0.2, D / 2, {"-y": None})
        for x in (-10.0, 10.0):
            O.box_mapped(s, x - 2.0, x + 2.0, H, H + 2.2, -1.5, 1.5,
                         {"-z": "block_roofbox", "+z": "block_roofbox", "-x": ("sw", "plinth"),
                          "+x": ("sw", "plinth"), "+y": "roof_flat", "-y": None})
        mb.lod(400.0); mb.add(ctx.geo(s))
        s2 = Soup()
        O.box_mapped(s2, -W / 2, W / 2, 0.0, H, -D / 2, D / 2,
                     {"-z": "block_long", "+z": "block_long", "-x": "block_end", "+x": "block_end",
                      "+y": "roof_flat", "-y": None})
        mb.lod(); mb.add(ctx.geo(s2))
    else:
        mb.lod(); mb.add(ctx.geo(s))
    return mb


# ---- industrial hall
def hall(ctx, q):
    mb = ctx.start("hall", q)
    s = Soup()
    W, D, H, R = 40.0, 20.0, 8.0, 9.6
    walls_gabled(s, W, D, H, R, "hall_long", "hall_end")
    if q == "lo":
        gable_roof(s, W, D, H, R, 0.3, "roof_tin")
        mb.lod(); mb.add(ctx.geo(s))
    else:
        gable_roof(s, W, D, H, R, 0.4, "roof_tin", thick=0.25, under=("sw", "steel"))
        for x in (-12.0, 0.0, 12.0):
            box_soup(s, x - 0.6, x + 0.6, R - 0.15, R + 0.7, -0.6, 0.6, ("sw", "steel"), skip=("-y",))
        for cx in (-12.0, 0.0, 12.0):
            O.box_mapped(s, cx - 2.8, cx + 2.8, 4.9, 5.05, -D / 2 - 1.6, -D / 2,
                         {"+y": "roof_tin", "-y": ("sw", "steel")})
        mb.lod(400.0); mb.add(ctx.geo(s))
        s2 = Soup()
        walls_gabled(s2, W, D, H, R, "hall_long", "hall_end")
        gable_roof(s2, W, D, H, R, 0.3, "roof_tin")
        mb.lod(); mb.add(ctx.geo(s2))
    return mb


# ---- platform canopy: 12 m section along +Z; origin = platform edge on the platform top, platform toward +X
def platform_canopy(ctx, q, L=12.0):
    mb = ctx.start("platform_canopy", q)
    s = Soup()
    x0, x1, xm = 0.25, 5.75, 3.0
    yl, ye = 3.35, 3.75           # butterfly roof: low in the middle, high at both edges
    th = 0.14

    def roof(s, thick):
        for xa, xb, ya, yb_ in ((x0, xm, ye, yl), (xm, x1, yl, ye)):
            O.face_quad(s, (xa, ya, 0.0), (xa, ya, L), (xb, yb_, L), (xb, yb_, 0.0), "canopy_top", outward=(0, 1, 0))
            O.face_quad(s, (xa, ya - thick, L), (xa, ya - thick, 0.0), (xb, yb_ - thick, 0.0), (xb, yb_ - thick, L),
                        "canopy_under", outward=(0, -1, 0))
        for xx, yy in ((x0, ye), (x1, ye)):
            sg = -1 if xx == x0 else 1
            s.quad_out((xx, yy - thick, 0.0), (xx, yy, 0.0), (xx, yy, L), (xx, yy - thick, L), ("sw", "trim"), (sg, 0, 0))
    if q == "lo":
        roof(s, th)
        for z in (3.0, 9.0):
            box_soup(s, xm - 0.1, xm + 0.1, 0.0, yl - th, z - 0.1, z + 0.1, ("sw", "steel"), skip=("-y", "+y"))
        mb.lod(); mb.add(ctx.geo(s))
    else:
        roof(s, th)
        # end fascias (so the section ends aren't paper-thin when the chain stops)
        for z, sg in ((0.0, -1), (L, 1)):
            for xa, xb, ya, yb_ in ((x0, xm, ye, yl), (xm, x1, yl, ye)):
                s.quad_out((xa, ya - th, z), (xa, ya, z), (xb, yb_, z), (xb, yb_ - th, z), ("sw", "trim"), (0, 0, sg))
        for z in (3.0, 9.0):
            cyl_soup(s, (xm, 0.0, z), (xm, yl - th, z), 0.11, 8, ("sw", "steel"))
            box_soup(s, xm - 0.2, xm + 0.2, 0.0, 0.1, z - 0.2, z + 0.2, ("sw", "plinth"), skip=("-y",))
            beam_soup(s, (xm, yl - th - 0.6, z), (x0 + 0.4, ye - th - 0.05, z), 0.1, 0.14, ("sw", "steel"))
            beam_soup(s, (xm, yl - th - 0.6, z), (x1 - 0.4, ye - th - 0.05, z), 0.1, 0.14, ("sw", "steel"))
            # lamp under the roof edge, timetable board on the post
            box_soup(s, x0 + 0.5, x0 + 0.9, ye - th - 0.25, ye - th - 0.15, z - 0.4, z + 0.4, ("sw", "trim"))
            O.box_mapped(s, xm - 0.45, xm + 0.45, 1.3, 2.1, z - 0.15, z - 0.11, {"-z": "board", "+z": "ad",
                                                                                 "-y": ("sw", "steel")})
        # gutter in the valley
        box_soup(s, xm - 0.12, xm + 0.12, yl - th - 0.15, yl - th, 0.0, L, ("sw", "steel"), skip=("-z", "+z"))
        # bench
        O.box_mapped(s, xm + 0.6, xm + 1.05, 0.42, 0.48, 5.0, 7.0, {"+y": "bench", "-y": ("sw", "steel")})
        mb.lod(250.0); mb.add(ctx.geo(s))
        s2 = Soup()
        roof(s2, th)
        mb.lod(); mb.add(ctx.geo(s2))
    mb.tag("next", (0.0, 0.0, L), (0, 0, 1))
    mb.tag("lamp_0", (x0 + 0.7, ye - th - 0.3, 3.0), (0, -1, 0))
    mb.tag("lamp_1", (x0 + 0.7, ye - th - 0.3, 9.0), (0, -1, 0))
    return mb


def shelter(ctx, q):
    mb = ctx.start("shelter", q)
    s = Soup()
    W, D, H = 4.0, 1.6, 2.6
    hw, hd = W / 2, D / 2

    def glass_wall(s, a, b, h, sub=None):
        """Double-sided glass wall from a to b (ground points)."""
        bl, tl, tr, br = (a[0], 0.0, a[1]), (a[0], h, a[1]), (b[0], h, b[1]), (b[0], 0.0, b[1])
        O.face_quad(s, bl, tl, tr, br, "shelter", sub)
        O.face_quad(s, br, tr, tl, bl, "shelter", sub)
    glass_wall(s, (hw, hd), (-hw, hd), H)
    glass_wall(s, (-hw, hd), (-hw, -hd), H, (0.0, 0.0, 0.4, 1.0))
    glass_wall(s, (hw, -hd), (hw, hd), H, (0.0, 0.0, 0.4, 1.0))
    O.box_mapped(s, -hw - 0.15, hw + 0.15, H, H + 0.15, -hd - 0.3, hd + 0.1, {"+y": "canopy_top",
                                                                             "-y": "canopy_under"})
    if q == "hi":
        for x, z in ((hw, hd), (-hw, hd), (hw, -hd), (-hw, -hd)):
            box_soup(s, x - 0.05, x + 0.05, 0.0, H, z - 0.05, z + 0.05, ("sw", "steel"), skip=("-y", "+y"))
        O.box_mapped(s, -1.5, 1.5, 0.42, 0.48, hd - 0.5, hd - 0.1, {"+y": "bench", "-y": ("sw", "steel")})
        for x in (-1.3, 1.3):
            box_soup(s, x - 0.03, x + 0.03, 0.0, 0.42, hd - 0.45, hd - 0.15, ("sw", "steel"), skip=("-y",))
        O.box_mapped(s, 0.6, 1.4, 1.2, 2.0, hd - 0.06, hd - 0.02, {"-z": "board", "+z": None})
    mb.lod(); mb.add(ctx.geo(s))
    return mb


OBJS = [
    ("station", station),
    ("house_red", lambda c, q: house(c, q, "house_red", "house_side", "house_end")),
    ("house_yellow", lambda c, q: house(c, q, "house_yellow", "houseY_side", "houseY_end")),
    ("block", block), ("hall", hall), ("platform_canopy", platform_canopy), ("shelter", shelter),
]
ASSETS = []
for _n, _f in OBJS:
    ASSETS += [{"file": "mesh/%s_lo.msh" % _n, "class": "obj_lo"}, {"file": "mesh/%s_hi.msh" % _n, "class": "obj_hi"}]
ASSETS += ["tex/m_bldg_hi.bmp", "tex/m_bldg_lo.bmp"]


def build(out_dir, kit):
    import preview_models as PV
    A = paint()
    hi, lo = A.images((256, 128))
    kit.save_bmp("tex/m_bldg_hi.bmp", hi)
    kit.save_bmp("tex/m_bldg_lo.bmp", lo)
    ctx = Ctx(A)
    for name, fn in OBJS:
        mlo, mhi = fn(ctx, "lo"), fn(ctx, "hi")
        kit.save_msh("mesh/%s_lo.msh" % name, mlo)
        kit.save_msh("mesh/%s_hi.msh" % name, mhi)
        PV.OBJECTS[name] = (mlo, mhi)
        if kit.previews:
            PV.object_previews(kit, name, mlo, mhi)
    if kit.previews:
        PV.lineside_scene(kit)


if __name__ == "__main__":
    import build_models
    import sys
    sys.exit(build_models.main(["station"] + sys.argv[1:]))
