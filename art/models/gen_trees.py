"""gen_trees.py - trees (A3): spruce, pine, birch.
lo  = crossed billboards (2 planes, 4 tris) with A1's existing w_tree_<kind> textures (no new texture memory).
hi  = low-poly 3D tree (LOD0: stacked cones / foliage clumps on a trunk, keyed m_tree_hi/lo atlas) and the same
      crossed billboard as LOD1.
Origin = trunk foot on the ground; trees face nowhere in particular (yaw them randomly).
"""
import math
import random
import mk
import obj as O
from mk import M, C, Soup, Atlas, Canvas, cyl_soup, beam_soup

REG = {"spruce": (0, 0, 128, 128), "pine": (128, 0, 128, 128), "birch": (0, 128, 128, 128),
       "bark_pine": (128, 128, 32, 128), "bark_birch": (160, 128, 32, 128), "bark_spruce": (192, 128, 32, 128),
       "trunk_top": (224, 128, 32, 128)}
SIZES = {"spruce": (8.0, 16.0), "pine": (9.0, 18.0), "birch": (7.0, 14.0)}   # billboard w x h (ART_NOTES)


def _ragged(cv, r):
    """Cut transparent bites along the top and bottom edges (fluffy silhouettes on the clumps)."""
    px = cv.img.load()
    w, h = cv.img.size
    for x in range(w):
        for edge in (0, 1):
            d = int(h * (0.06 + 0.14 * abs(math.sin(x * 0.11 + edge * 2.0)) * r.uniform(0.5, 1.0)))
            for y in range(d):
                yy = y if edge == 0 else h - 1 - y
                px[x, yy] = (0, 0, 0, 0)


def paint():
    A = Atlas(REG, keyed=True)
    T = (0, 0, 0, 0)
    r = random.Random(41)
    # spruce skirt: dark needles in downward-sloping strokes, ragged transparent bottom edge
    cv = A.canvas("spruce", 4.0, 4.0, T)
    for k in range(900):
        x = r.uniform(0, 4.0)
        y = r.uniform(0.35, 4.0)
        ln = r.uniform(0.15, 0.4)
        col = mk.shade((38, 70, 44), r.uniform(0.7, 1.35)) + (255,)
        cv.line([(x, y), (x + r.uniform(-0.15, 0.15), y - ln)], col, 0.05)
    base = Canvas(4.0, 4.0, cv.ppm, (0, 0, 0, 0), "RGBA")
    base.rect(0, 0.9, 4.0, 4.0, (34, 60, 38, 255))
    # teeth along the bottom
    for i in range(16):
        x0 = i * 0.25
        base.poly([(x0, 0.95), (x0 + 0.125, r.uniform(0.15, 0.5)), (x0 + 0.25, 0.95)], (34, 60, 38, 255))
    base.img.alpha_composite(cv.img)
    A.put("spruce", base.img)
    # pine clumps: rounded needle tufts with gaps
    cv = A.canvas("pine", 4.0, 4.0, T)
    cv.rect(0, 0, 4.0, 4.0, (40, 66, 38, 255))
    for k in range(90):
        x, y = r.uniform(0.0, 4.0), r.uniform(0.0, 4.0)
        rad = r.uniform(0.25, 0.55)
        col = mk.shade((52, 82, 46), r.uniform(0.75, 1.3)) + (255,)
        cv.ellipse(x, y, rad, rad * 0.8, col)
        for j in range(10):
            a = r.uniform(0, 2 * math.pi)
            cv.line([(x, y), (x + math.cos(a) * rad * 1.2, y + math.sin(a) * rad)], mk.shade(col[:3], 1.2) + (255,),
                    0.04)
    _ragged(cv, r)
    A.put("pine", cv.img)
    # birch leaves: light green clusters, many gaps
    cv = A.canvas("birch", 4.0, 4.0, T)
    for k in range(120):
        x, y = r.uniform(0.0, 4.0), r.uniform(0.0, 4.0)
        cv.ellipse(x, y, 0.35, 0.3, (74, 112, 46, 255))
    for k in range(260):
        x, y = r.uniform(0.1, 3.9), r.uniform(0.1, 3.9)
        rad = r.uniform(0.08, 0.2)
        col = mk.shade((104, 150, 62), r.uniform(0.7, 1.3)) + (255,)
        cv.ellipse(x, y, rad, rad * 0.75, col)
    _ragged(cv, r)
    A.put("birch", cv.img)
    for name, col, marks in (("bark_pine", (150, 86, 52), (110, 60, 40)), ("bark_birch", (226, 226, 218), (30, 30, 30)),
                             ("bark_spruce", (96, 80, 66), (70, 58, 48)), ("trunk_top", (150, 86, 52), (110, 60, 40))):
        cv = A.canvas(name, 0.5, 2.0, col + (255,))
        for k in range(26 if name == "bark_birch" else 40):
            x = r.uniform(0, 0.5)
            y = r.uniform(0, 2.0)
            w = r.uniform(0.04, 0.16) if name == "bark_birch" else r.uniform(0.02, 0.05)
            h = r.uniform(0.01, 0.03) if name == "bark_birch" else r.uniform(0.1, 0.3)
            cv.rect(x, y, x + w, y + h, marks + (255,))
        A.put(name, cv.img)
    return A


class Ctx(object):
    def __init__(self, A):
        self.uv = O.ObjUV({"tree": A})

    def start(self, name, q):
        mb = M.MeshBuilder("%s_%s" % (name, q))
        return mb


def billboard(mb, kind):
    w, h = SIZES[kind]
    leaf = mb.material("bb", tex="w_tree_%s" % kind, blend=M.RB_ALPHATEST, cull_none=True)
    g = M.crossed_billboard(w, h, planes=2, mat=leaf, uv=(0.0, 0.0, 1.0, 1.0))
    mk.prelight(g, mk.OBJ_LIGHT, wrap=0.9)
    return g


def lathe_soup(s, prof, seg, kind, cx=0.0, cz=0.0, phase=0.0, squash=1.0, jitter=0.0, seed=0):
    """prof = [(r, y), ...] bottom -> top; open (no caps). jitter: random radius/height wobble (fraction)."""
    rings = []
    rr = random.Random(seed)
    for r_, y in prof:
        ring = []
        for k in range(seg):
            a = 2 * math.pi * (k + phase) / seg
            f = 1.0 + rr.uniform(-jitter, jitter)
            dy = 0.0
            ring.append((cx + r_ * f * math.sin(a), y + dy, cz + r_ * f * math.cos(a) * squash))
        rings.append(ring)
    for i in range(len(rings) - 1):
        yc = (prof[i][1] + prof[i + 1][1]) * 0.5
        for k in range(seg):
            j = (k + 1) % seg
            a, b, c, d = rings[i][k], rings[i][j], rings[i + 1][j], rings[i + 1][k]
            mid = ((a[0] + b[0] + c[0] + d[0]) / 4, (a[1] + b[1] + c[1] + d[1]) / 4, (a[2] + b[2] + c[2] + d[2]) / 4)
            s.quad_out(a, b, c, d, kind, (mid[0] - cx, mid[1] - yc, mid[2] - cz))


def spruce3d(s, r):
    H = 15.5
    cyl_soup(s, (0, 0, 0), (0, 3.0, 0), 0.22, 6, ("rad", "bark_spruce", 0, 0, 0, 3.0), caps=False, r1=0.16)
    layers = 7
    for i in range(layers):
        y0 = 1.4 + i * (H - 3.3) / layers
        y1 = y0 + 3.0 - i * 0.18
        R = 2.9 * (1.0 - i / float(layers + 0.5)) + 0.3
        lathe_soup(s, [(R, y0), (R * 0.12, y1)], 8, ("rad", "spruce", 0, 0, y0, y1), phase=0.5 * (i % 2),
                   jitter=0.12, seed=i + 3)
    lathe_soup(s, [(0.7, H - 2.2), (0.02, H)], 6, ("rad", "spruce", 0, 0, H - 2.2, H))


def pine3d(s, r):
    H = 17.0
    tr = [(0.0, 0.0, 0.0), (0.15, 6.0, 0.05), (0.25, 12.5, -0.1)]
    cyl_soup(s, tr[0], tr[1], 0.28, 6, ("rad", "bark_pine", 0, 0, 0, 6.0), caps=False, r1=0.22)
    cyl_soup(s, tr[1], tr[2], 0.22, 6, ("rad", "trunk_top", 0, 0, 6.0, 12.5), caps=False, r1=0.14)
    clumps = [(0.3, 15.0, 0.2, 2.6, 1.6), (-1.6, 13.2, 0.6, 2.0, 1.2), (1.8, 12.8, -0.8, 2.1, 1.3),
              (0.5, 11.5, 1.6, 1.6, 1.0), (-0.6, 11.0, -1.5, 1.7, 1.0)]
    for cx, cy, cz, R, hh in clumps:
        prof = [(R * 0.35, cy - hh), (R, cy - hh * 0.25), (R * 0.85, cy + hh * 0.35), (R * 0.2, cy + hh)]
        lathe_soup(s, prof, 7, ("rad", "pine", cx, cz, cy - hh, cy + hh, min(1.0, 2 * hh / (math.pi * R))), cx=cx, cz=cz, jitter=0.22,
                   seed=int(cy * 100 + cx * 10))
        beam_soup(s, (tr[2][0] * (cy / 12.5), cy - hh * 0.6, 0.0), (cx * 0.8, cy - hh * 0.3, cz * 0.8), 0.12, 0.12,
                  ("rad", "trunk_top", 0, 0, 6.0, 12.5))


def birch3d(s, r):
    cyl_soup(s, (0, 0, 0), (0.2, 5.0, 0.1), 0.2, 6, ("rad", "bark_birch", 0, 0, 0, 5.0), caps=False, r1=0.15)
    cyl_soup(s, (0.2, 5.0, 0.1), (0.1, 10.5, -0.1), 0.15, 6, ("rad", "bark_birch", 0, 0, 5.0, 10.5), caps=False,
             r1=0.06)
    clumps = [(0.0, 12.0, 0.0, 2.3, 1.8), (-1.7, 9.8, 0.4, 1.9, 1.6), (1.8, 9.5, -0.5, 2.0, 1.6),
              (0.4, 8.2, 1.7, 1.7, 1.4), (-0.3, 7.6, -1.6, 1.6, 1.3), (1.2, 11.0, 1.0, 1.5, 1.2)]
    for cx, cy, cz, R, hh in clumps:
        prof = [(R * 0.3, cy - hh), (R, cy - hh * 0.2), (R * 0.8, cy + hh * 0.4), (R * 0.15, cy + hh)]
        lathe_soup(s, prof, 7, ("rad", "birch", cx, cz, cy - hh, cy + hh, min(1.0, 2 * hh / (math.pi * R))), cx=cx, cz=cz, jitter=0.22,
                   seed=int(cy * 100 + cx * 10) + 7)
        beam_soup(s, (0.15, cy - hh * 0.9, 0.0), (cx * 0.7, cy - hh * 0.2, cz * 0.7), 0.06, 0.06,
                  ("rad", "bark_birch", 0, 0, 5.0, 10.5))


def tree(ctx, kind, q):
    mb = ctx.start("tree_%s" % kind, q)
    if q == "lo":
        mb.lod(); mb.add(billboard(mb, kind))
        return mb
    mat = mb.material("tree", tex="m_tree_hi", blend=M.RB_ALPHATEST, cull_none=True)
    s = Soup()
    {"spruce": spruce3d, "pine": pine3d, "birch": birch3d}[kind](s, None)
    g = s.to_geo(ctx.uv, lambda k: mat, crease=89.0)
    # soft, roundish shading: blend face normals toward the outward direction from the crown axis
    cy = SIZES[kind][1] * 0.6
    N = []
    for p, n in zip(g.P, g.N):
        o = M.vnorm((p[0], (p[1] - cy) * 0.6, p[2]), (0, 1, 0))
        N.append(M.vnorm(M.vadd(M.vscale(n, 0.4), M.vscale(o, 0.6)), (0, 1, 0)))
    g.N = N
    mk.prelight(g, mk.OBJ_LIGHT, wrap=0.6, ao_height=6.0, ao_min=0.6)
    mb.lod(120.0); mb.add(g)
    mb.lod(); mb.add(billboard(mb, kind))
    return mb


KINDS = ["spruce", "pine", "birch"]
ASSETS = []
for _k in KINDS:
    ASSETS += [{"file": "mesh/tree_%s_lo.msh" % _k, "class": "tree_lo"},
               {"file": "mesh/tree_%s_hi.msh" % _k, "class": "tree_hi"}]
ASSETS += ["tex/m_tree_hi.bmp"]


def build(out_dir, kit):
    import preview_models as PV
    A = paint()
    hi, = A.images((256,))
    kit.save_bmp("tex/m_tree_hi.bmp", hi, keyed=True)
    ctx = Ctx(A)
    for k in KINDS:
        mlo, mhi = tree(ctx, k, "lo"), tree(ctx, k, "hi")
        kit.save_msh("mesh/tree_%s_lo.msh" % k, mlo)
        kit.save_msh("mesh/tree_%s_hi.msh" % k, mhi)
        PV.OBJECTS["tree_%s" % k] = (mlo, mhi)
        if kit.previews:
            PV.object_previews(kit, "tree_%s" % k, mlo, mhi)
    if kit.previews:
        PV.lineside_scene(kit)


if __name__ == "__main__":
    import build_models
    import sys
    sys.exit(build_models.main(["trees"] + sys.argv[1:]))
