"""obj.py - helpers for Rata's static objects (A3): lineside, station, buildings, trees.

Soups with UV kinds:
  ('sw', key)                                  flat swatch colour
  ('face', region, origin, uaxis, vaxis, ulen, vlen[, (s0, t0, s1, t1)])
                                               planar map: s = (p - origin).uaxis / ulen, t = (p - origin).vaxis / vlen,
                                               optionally into a sub-rectangle of the region
  ('rad', region, cx, cz, y0, y1)              around a vertical axis, mirrored u (no seam), v from y1 (top) to y0
Materials by the kind: kinds whose region is listed in `keyed_regions` (or swatches starting with 'k_') go to the
keyed (ALPHATEST, cull_none) material, the rest to the opaque one.
"""
import math
import mk
from mk import M, C, Soup, Atlas, Canvas, box_soup, cyl_soup, beam_soup


def vsub(a, b):
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def vdot(a, b):
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


class ObjUV(object):
    def __init__(self, atlases):
        """atlases: {name: Atlas}; region names must be unique across them."""
        self.atlases = atlases
        self.where = {}
        for an, at in atlases.items():
            for r in at.regions:
                self.where[r] = an
            for k in at.sw:
                self.where["sw:" + k] = an

    def atlas_of(self, kind):
        if kind[0] == "sw":
            return self.where["sw:" + kind[1]]
        return self.where[kind[1]]

    def __call__(self, kind, p, n, ce):
        at = self.atlases[self.atlas_of(kind)]
        k = kind[0]
        if k == "sw":
            return at.sw[kind[1]]
        if k == "face":
            reg, o, ua, va, ul, vl = kind[1:7]
            s = vdot(vsub(p, o), ua) / ul
            t = vdot(vsub(p, o), va) / vl
            if len(kind) > 7:
                s0, t0, s1, t1 = kind[7]
                s = s0 + (s1 - s0) * s
                t = t0 + (t1 - t0) * t
            return at.uv(reg, s, t)
        if k == "rad":
            reg, cx, cz, y0, y1 = kind[1:6]
            a = math.atan2(p[0] - cx, p[2] - cz)
            s = abs(a / math.pi)
            t = (y1 - p[1]) / (y1 - y0)
            if len(kind) > 6:          # use only a centred band of the region (keeps texels square)
                t = 0.5 - kind[6] * 0.5 + t * kind[6]
            return at.uv(reg, s, t)
        raise ValueError(kind)


def face_quad(s, bl, tl, tr, br, region, sub=None, outward=None):
    """Quad (corners as seen from the front: bottom-left, top-left, top-right, bottom-right) mapped onto `region`
    (or ('sw', key)) with the image upright as seen from the front."""
    if outward is None:
        outward = M.face_normal(bl, tl, tr)
    if isinstance(region, tuple):
        kind = region
    else:
        ua = vsub(br, bl)
        ul = math.sqrt(vdot(ua, ua))
        ua = (ua[0] / ul, ua[1] / ul, ua[2] / ul)
        va = vsub(bl, tl)
        vl = math.sqrt(vdot(va, va))
        va = (va[0] / vl, va[1] / vl, va[2] / vl)
        kind = ("face", region, tl, ua, va, ul, vl) + ((sub,) if sub else ())
    s.quad_out(bl, tl, tr, br, kind, outward)
    return kind


def poly_face(s, pts, region, rect, outward, sub=None):
    """Convex polygon (3D points on a plane) as a fan; planar mapping of the bounding rectangle `rect` =
    (tl, uaxis, vaxis, ulen, vlen) onto region."""
    tl, ua, va, ul, vl = rect
    kind = region if isinstance(region, tuple) else ("face", region, tl, ua, va, ul, vl) + ((sub,) if sub else ())
    for i in range(1, len(pts) - 1):
        s.add_out(pts[0], pts[i], pts[i + 1], kind, outward)
    return kind


def box_mapped(s, x0, x1, y0, y1, z0, z1, faces, default=("sw", "dkgrey")):
    """Box with per-face regions: faces = {'-z': region | ('sw', k) | None (skip) | (region, sub)}.
    Each face is mapped upright as seen from outside."""
    F = {
        "-z": ((x0, y0, z0), (x0, y1, z0), (x1, y1, z0), (x1, y0, z0), (0, 0, -1)),
        "+z": ((x1, y0, z1), (x1, y1, z1), (x0, y1, z1), (x0, y0, z1), (0, 0, 1)),
        "+x": ((x1, y0, z0), (x1, y1, z0), (x1, y1, z1), (x1, y0, z1), (1, 0, 0)),
        "-x": ((x0, y0, z1), (x0, y1, z1), (x0, y1, z0), (x0, y0, z0), (-1, 0, 0)),
        "+y": ((x0, y1, z0), (x0, y1, z1), (x1, y1, z1), (x1, y1, z0), (0, 1, 0)),
        "-y": ((x0, y0, z1), (x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (0, -1, 0)),
    }
    for f in ("-z", "+z", "+x", "-x", "+y", "-y"):
        reg = faces.get(f, default)
        if reg is None:
            continue
        sub = None
        if isinstance(reg, tuple) and len(reg) == 2 and isinstance(reg[1], tuple):
            reg, sub = reg
        a, b, c, d, o = F[f]
        face_quad(s, a, b, c, d, reg, sub, o)


def prism_x(s, x0, x1, profile, region_side, region_cap, cap0=True, cap1=True):
    """Extrude a convex 2D profile [(z, y), ...] along X (gable roofs etc.)."""
    n = len(profile)
    cz = sum(p[0] for p in profile) / n
    cy = sum(p[1] for p in profile) / n
    for i in range(n):
        j = (i + 1) % n
        a, b = profile[i], profile[j]
        A = (x0, a[1], a[0]); B = (x0, b[1], b[0]); Cc = (x1, b[1], b[0]); D = (x1, a[1], a[0])
        out = (0.0, (a[1] + b[1]) * 0.5 - cy, (a[0] + b[0]) * 0.5 - cz)
        reg = region_side(i) if callable(region_side) else region_side
        if isinstance(reg, tuple):
            s.quad_out(A, B, Cc, D, reg, out)
        else:
            # map: u along x, v along the edge
            ln = math.hypot(b[0] - a[0], b[1] - a[1])
            ua = (1.0, 0.0, 0.0)
            va = ((A[0] - B[0]) * 0, (a[1] - b[1]) / ln, (a[0] - b[0]) / ln)
            s.quad_out(A, B, Cc, D, ("face", reg, (x0, b[1], b[0]), ua, va, x1 - x0, ln), out)


def geo(s, uv, mats, crease=40.0, light=mk.OBJ_LIGHT, wrap=0.8, ao=0.0):
    """Soup -> prelit Geo. mats(kind) -> material."""
    g = s.to_geo(uv, mats, crease=crease)
    mk.prelight(g, light, wrap=wrap, ao_height=ao)
    return g
