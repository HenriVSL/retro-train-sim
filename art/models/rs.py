"""rs.py - rolling stock builder for Rata (A3).

A Vehicle = length L along +Z, origin at the REAR coupler face centre on rail top (y = 0), front coupler face at
z = L. Body = closed loft of cross-sections; every body triangle gets its UVs from its normal:
  roof (n.y > roof_ny)         -> region 'roof'   (u across x, v along z)
  underside (n.y < -0.6)       -> swatch 'black'
  front (n.z > nz, z > L/2)    -> region 'front' if the front is a cab, else 'end'  (planar x/y, seen from +Z)
  rear  (n.z < -nz, z < L/2)   -> region 'front' if the rear is a cab, else 'end'   (planar x/y, seen from -Z)
  else side                    -> 'sideA' (z < L/2) / 'sideB' (z >= L/2), u = z, v = height
Both body sides share the side painting (the left side shows it mirrored: no text on sides).
One opaque atlas per vehicle type: m_<tex>_hi.bmp 256x256, m_<tex>_lo.bmp 128x128 (same layout, same UVs).
"""
import math
import mk
from mk import M, C, Soup, Canvas, Atlas, loft_closed, section, box_soup, cyl_soup, beam_soup

# atlas layout (ref 256): two side rows (front half / rear half of the side), then the small regions
LAYOUT = {
    "sideA": (0, 0, 256, 88),
    "sideB": (0, 88, 256, 88),
    "front": (0, 176, 80, 80),
    "end": (80, 176, 64, 80),
    "roof": (144, 176, 32, 80),
    "sw": (176, 176, 16, 80),
    "bogie": (192, 176, 64, 80),
}
# A5: detail sub-regions inside the lower part of 'bogie' (the lo bogie painting uses the top 1.2 / 4.5 only)
DETAIL = {
    "det_louvre": (192, 200, 32, 18),
    "det_fan": (224, 200, 32, 18),
    "det_grille": (192, 218, 32, 18),
    "det_bellows": (224, 218, 32, 18),
    "det_tread": (192, 236, 32, 18),
    "det_ins": (224, 236, 32, 18),
}
SW_TOP = [("black", C["under"]), ("dkgrey", C["grey_dk"]), ("grey", C["grey"]), ("steel", C["steel"]),
          ("rubber", C["rubber"])]
SW_BOT = [("livery", None), ("white", C["white"]), ("glass", C["glass"]), ("lamp", C["lamp"]),
          ("red", C["lamp_red"])]

PPM_SIDE = 80.0     # px per metre when painting the side (then resampled into the 4x atlas); A5: 40 -> 80
PPM_FRONT = 160.0   # A5: 80 -> 160 (the hi atlas is 512)

RAIL_HALF = 0.7975  # wheel tread centre: half gauge 0.762 + ~0.035


class Vehicle(object):
    def __init__(self, name, tex, L, W, Hs, front_cab=False, rear_cab=False, livery=C["vr_green"]):
        self.name, self.tex, self.L, self.W, self.Hs = name, tex, float(L), float(W), float(Hs)
        self.front_cab, self.rear_cab = front_cab, rear_cab
        self.livery = livery
        self.roof_w = W
        self.roof_ny = 0.88
        self.nz = 0.5
        self.bogies = []          # z centres
        self.wb = 2.6             # bogie wheelbase
        self.wheel_r = 0.46
        self.bogie_len = 3.6
        self.bogie_top = 1.0
        self.stations_lo = []
        self.stations_hi = []
        self.paint_side = None    # fn(cv)  canvas: x = z (0..L), y = height (0..Hs)
        self.paint_front = None   # fn(cv)  canvas: x = 0..W seen from the front (left = +X), y = 0..Hs
        self.paint_end = None
        self.paint_roof = None    # fn(cv)  canvas: x = across (0..roof_w), y = along (L at top .. 0)
        self.extras_lo = None     # fn(veh, soup)
        self.extras_hi = None
        self.tags = []            # (name, pos, dir)
        self.doors = []           # (z centre, width, y0, y1) per side (both sides)
        self.lamps = {}
        self.notes = ""
        self.lod_lo = (120.0, 400.0)          # lo: LOD0 < 120 m, LOD1 < 400 m, LOD2 brick beyond
        # A5 hi chain: LOD0 detailed < 60 m, LOD1 medium < 250, LOD2 (= lo LOD0) < 800, LOD3 (= lo LOD1) beyond
        self.lod_hi = (60.0, 250.0, 800.0)
        self.atlas = None
        self.stations_det = []    # A5: LOD0 body (fine sections); stations_hi = LOD1 body
        self.extras_det = None    # A5: fn(veh, soup) LOD0 parts; extras_hi = LOD1 parts
        self.tex_hi = 512         # A5: hi atlas size (the renderer drops to the 256 mip on capped cards)
        self.nose = None          # A5: dict(len, sec=fn(z)->pts, col=fn(x, y, d)->rgb|None, rear=bool)
        self.front_over = None    # A5: fn(cv) painted over the front canvas after the 3D livery
        self.side_over = None     # A5: fn(cv) painted over the side canvas after the 3D livery

    # ---------------------------------------------------------------- texture
    def build_atlas(self):
        at = Atlas(LAYOUT)
        L, Hs, W = self.L, self.Hs, self.W
        side = Canvas(L, Hs, PPM_SIDE, C["white"])
        pend = []
        _defer_noise(side, pend)
        if self.paint_side:
            self.paint_side(side)
        if self.nose:
            livery3d_side(self, side)
        if self.side_over:
            self.side_over(side)
        _flush_noise(side, pend)
        half = side.w // 2
        at.put("sideA", side.img.crop((0, 0, half, side.h)))
        at.put("sideB", side.img.crop((half, 0, side.w, side.h)))
        fr = Canvas(W, Hs, PPM_FRONT, C["white"])
        pend = []
        _defer_noise(fr, pend)
        if self.paint_front:
            self.paint_front(fr)
        if self.nose and (self.front_cab or self.rear_cab):
            livery3d_front(self, fr)
        if self.front_over:
            self.front_over(fr)
        _flush_noise(fr, pend)
        at.put("front", fr.img)
        en = Canvas(W, Hs, PPM_FRONT, C["white"])
        pend = []
        _defer_noise(en, pend)
        if self.paint_end:
            self.paint_end(en)
        else:
            default_end(en, self)
        _flush_noise(en, pend)
        at.put("end", en.img)
        ro = Canvas(self.roof_w, 8.0, 40.0, C["roof"])
        if self.paint_roof:
            self.paint_roof(ro)
        else:
            default_roof(ro)
        at.put("roof", ro.img)
        bo = Canvas(3.6, 4.5, 80.0, C["under"])
        paint_bogie(bo, self)
        paint_details(bo, self)
        at.put("bogie", bo.img)
        for k, r in DETAIL.items():
            at.regions[k] = r
        x, y, w, h = LAYOUT["sw"]
        top = dict(SW_TOP)
        at.regions["sw_a"] = (x, y, w, h // 2)
        at.regions["sw_b"] = (x, y + h // 2, w, h // 2)
        at.swatches("sw_a", SW_TOP)
        bot = [(k, (self.livery if c is None else c)) for k, c in SW_BOT]
        at.swatches("sw_b", bot)
        self.atlas = at
        return at.images((self.tex_hi, 128))

    # ---------------------------------------------------------------- uv rules
    def uvfun(self, kind, p, n, ce):
        at = self.atlas
        L, W, Hs = self.L, self.W, self.Hs
        k = kind[0]
        if k == "sw":
            return at.sw[kind[1]]
        if k == "bogie":       # lo bogie side: (zc, half length, y0, y1)
            zc, hl, y0, y1 = kind[1], kind[2], kind[3], kind[4]
            s = (p[2] - (zc - hl)) / (2 * hl)
            t = (y1 - p[1]) / (y1 - y0)
            # bogie painting occupies the top 1.2 / 4.5 of the region
            return at.uv("bogie", s, t * (1.2 / 4.5))
        if k == "sub":         # A5: ('sub', region, axis_u, u0, u1, axis_v, v0, v1) planar map into a detail region
            reg, ua, u0, u1, va, v0, v1 = kind[1:8]
            ai = "xyz".index(ua)
            bi = "xyz".index(va)
            return at.uv(reg, (p[ai] - u0) / (u1 - u0), (p[bi] - v0) / (v1 - v0))
        if k == "planar":      # ('planar', region, x0, x1, y0, y1, axis) generic planar map of a sub-rect
            reg, a0, a1, b0, b1, ax = kind[1:7]
            if ax == "z":
                s = (p[2] - a0) / (a1 - a0)
            elif ax == "-x":
                s = (a1 - p[0]) / (a1 - a0)
            else:
                s = (p[0] - a0) / (a1 - a0)
            t = (b1 - p[1]) / (b1 - b0)
            return at.uv(reg, s, t)
        # body
        in_nose = False
        if self.nose:
            ln = self.nose["len"]
            in_nose = (ce[2] > L - ln and self.front_cab) or (ce[2] < ln and self.rear_cab)
        if n[1] > self.roof_ny and not in_nose:
            return at.uv("roof", (p[0] + self.roof_w * 0.5) / self.roof_w, 1.0 - p[2] / L)
        if n[1] < -0.6:
            return at.sw["black"]
        t = (Hs - p[1]) / Hs
        if n[2] > self.nz and ce[2] > L * 0.5:
            return at.uv("front" if self.front_cab else "end", (W * 0.5 - p[0]) / W, t)
        if n[2] < -self.nz and ce[2] < L * 0.5:
            return at.uv("front" if self.rear_cab else "end", (p[0] + W * 0.5) / W, t)
        if ce[2] < L * 0.5:
            return at.uv("sideA", p[2] / (L * 0.5), t)
        return at.uv("sideB", (p[2] - L * 0.5) / (L * 0.5), t)

    # ---------------------------------------------------------------- geometry
    def body(self, hi):
        s = Soup()
        st = self.stations_hi if hi else self.stations_lo
        if st:
            loft_closed(s, st, ("body",))
        return s

    def lod_geo(self, which):
        """which: 'lo0', 'lo1', 'hi0', 'hi1', 'hi2' -> Geo"""
        s = Soup()
        if which in ("lo0", "hi1"):
            s.merge(self.body(False))
            for zc in self.bogies:
                bogie_lo(s, zc, self)
            if self.extras_lo:
                self.extras_lo(self, s)
        elif which == "hi0":
            import rsd
            s.merge(self.body(True))
            for zc in self.bogies:
                rsd.bogie_mid(s, zc, self)       # A5: LOD1 (60-250 m) gets the medium bogie
            if self.extras_hi:
                self.extras_hi(self, s)
        elif which == "det":
            st = self.stations_det or self.stations_hi
            if st:
                loft_closed(s, st, ("body",))
            if self.extras_det:
                self.extras_det(self, s)
            else:
                for zc in self.bogies:
                    bogie_hi(s, zc, self)
                if self.extras_hi:
                    self.extras_hi(self, s)
        elif which == "lo1":   # far: 4-point body following the outline + bogie sides
            far_box(s, self)
        else:                  # 'lo2' brick: one box (split at L/2 for the side rows), ~20 tris
            brick(s, self)
        mat = self.mat
        g = s.to_geo(self.uvfun, lambda k: mat, crease=32.0)
        mk.prelight(g, mk.TRAIN_LIGHT, wrap=0.85)
        return g

    def builders(self):
        """-> (mb_lo, mb_hi)"""
        out = []
        for q in ("lo", "hi"):
            mb = M.MeshBuilder("%s_%s" % (self.name, q))
            self.mat = mb.material("body", tex="m_%s_%s" % (self.tex, q))
            if q == "lo":
                mb.lod(self.lod_lo[0]); mb.add(self.lod_geo("lo0"))
                mb.lod(self.lod_lo[1]); mb.add(self.lod_geo("lo1"))
                mb.lod(); mb.add(self.lod_geo("lo2"))
            else:
                mb.lod(self.lod_hi[0]); mb.add(self.lod_geo("det"))
                mb.lod(self.lod_hi[1]); mb.add(self.lod_geo("hi0"))
                mb.lod(self.lod_hi[2]); mb.add(self.lod_geo("lo0"))
                mb.lod(); mb.add(self.lod_geo("lo1"))
            for name, pos, d in self.std_tags() + self.tags:
                mb.tag(name, pos, d)
            out.append(mb)
        return out

    def std_tags(self):
        t = [("coupler_f", (0.0, 1.06, self.L), (0, 0, 1)), ("coupler_r", (0.0, 1.06, 0.0), (0, 0, -1))]
        sup = getattr(self, "support", None)
        if sup:
            t.append(("bogie_f", (0.0, 0.0, sup[1]), (0, 1, 0)))
            t.append(("bogie_r", (0.0, 0.0, sup[0]), (0, 1, 0)))
        elif len(self.bogies) >= 2:
            t.append(("bogie_f", (0.0, 0.0, max(self.bogies)), (0, 1, 0)))
            t.append(("bogie_r", (0.0, 0.0, min(self.bogies)), (0, 1, 0)))
        elif len(self.bogies) == 1:
            t.append(("bogie_f", (0.0, 0.0, self.bogies[0]), (0, 1, 0)))
        return t


# ------------------------------------------------------------------------------------------------ parts
def bogie_lo(s, zc, v):
    hl = v.bogie_len * 0.5
    y0, y1 = 0.10, v.bogie_top
    hw = 1.12
    kind = ("bogie", zc, hl, y0, y1)
    dark = ("sw", "black")
    # sides carry the painted bogie, ends are dark; no top/bottom
    s.quad_out((hw, y0, zc - hl), (hw, y1, zc - hl), (hw, y1, zc + hl), (hw, y0, zc + hl), kind, (1, 0, 0))
    s.quad_out((-hw, y0, zc + hl), (-hw, y1, zc + hl), (-hw, y1, zc - hl), (-hw, y0, zc - hl), kind, (-1, 0, 0))
    s.quad_out((hw, y0, zc + hl), (hw, y1, zc + hl), (-hw, y1, zc + hl), (-hw, y0, zc + hl), dark, (0, 0, 1))
    s.quad_out((-hw, y0, zc - hl), (-hw, y1, zc - hl), (hw, y1, zc - hl), (hw, y0, zc - hl), dark, (0, 0, -1))


def bogie_hi(s, zc, v, seg=10):
    r = v.wheel_r
    wb = v.wb
    for az in (zc - wb * 0.5, zc + wb * 0.5):
        for sx in (1, -1):
            x0, x1 = sx * 0.70, sx * 0.85
            cyl_soup(s, (x0, r, az), (x1, r, az), r, seg, ("sw", "steel"), caps=True, cap_kind=("sw", "dkgrey"))
            # axle box
            box_soup(s, min(sx * 0.88, sx * 1.10), max(sx * 0.88, sx * 1.10), r - 0.14, r + 0.16, az - 0.17, az + 0.17,
                     ("sw", "dkgrey"), skip=("-y",))
        # axle (hidden mostly) - skip
    for sx in (1, -1):
        xa, xb = sorted((sx * 0.93, sx * 1.05))
        # side frame: upper beam over the axle boxes, dropped middle
        box_soup(s, xa, xb, r + 0.14, r + 0.36, zc - wb * 0.5 - 0.45, zc + wb * 0.5 + 0.45, ("sw", "black"))
        box_soup(s, xa, xb, r - 0.10, r + 0.14, zc - 0.55, zc + 0.55, ("sw", "black"), skip=("+y",))
        # coil springs / dampers between frame and body
        for dz in (-0.75, 0.75):
            cyl_soup(s, (sx * 0.99, r + 0.36, zc + dz), (sx * 0.99, v.bogie_top, zc + dz), 0.11, 6, ("sw", "dkgrey"),
                     caps=False)
    # bolster
    box_soup(s, -0.93, 0.93, r + 0.18, r + 0.40, zc - 0.3, zc + 0.3, ("sw", "black"), skip=("-y", "+y"))


def far_box(s, v):
    """Distant LOD: the lo stations with 4-point sections (flat top halfway up the shoulder) + the bogie sides
    as single quads. Follows the body outline (double-deck drop, noses) at about half the lo cost."""
    st = []
    for z, pts in v.stations_lo:
        hw = max(abs(p[0]) for p in pts)
        yb = min(p[1] for p in pts)
        ymax = max(p[1] for p in pts)
        yside = max(p[1] for p in pts if abs(p[0]) >= hw - 1e-6)
        yt = (ymax + yside) * 0.5
        st.append((z, [(hw, yb), (hw, yt), (-hw, yt), (-hw, yb)]))
    loft_closed(s, st, ("body",))
    for ex in getattr(v, "far_extra", []):
        loft_closed(s, ex, ("body",))
    hw = 1.12
    for zc in v.bogies:
        hl = v.bogie_len * 0.5
        kind = ("bogie", zc, hl, 0.10, v.bogie_top)
        s.quad_out((hw, 0.10, zc - hl), (hw, v.bogie_top, zc - hl), (hw, v.bogie_top, zc + hl), (hw, 0.10, zc + hl),
                   kind, (1, 0, 0))
        s.quad_out((-hw, 0.10, zc + hl), (-hw, v.bogie_top, zc + hl), (-hw, v.bogie_top, zc - hl),
                   (-hw, 0.10, zc - hl), kind, (-1, 0, 0))


def brick(s, v):
    """Most distant LOD: a single box from end to end (station at L/2 for the two side rows)."""
    sts = v.stations_lo
    hw = max(max(abs(p[0]) for p in pts) for z, pts in sts)
    ybs = [min(p[1] for p in pts) for z, pts in sts]
    yb = sum(ybs) / len(ybs)
    yt = max(max(p[1] for p in pts) for z, pts in sts) - 0.25
    z0, z1 = sts[0][0], sts[-1][0]
    sec = [(hw, yb), (hw, yt), (-hw, yt), (-hw, yb)]
    loft_closed(s, [(z0, sec), (v.L * 0.5, sec), (z1, sec)], ("body",))


def buffers_hi(s, v, z, sign, y=1.06):
    """Two side buffers + hook at the coupler face z (sign +1 = front end)."""
    for sx in (-0.88, 0.88):
        cyl_soup(s, (sx, y, z - sign * 0.62), (sx, y, z - sign * 0.12), 0.13, 8, ("sw", "black"), caps=False)
        cyl_soup(s, (sx, y, z - sign * 0.12), (sx, y, z), 0.21, 8, ("sw", "steel"))
    box_soup(s, -0.12, 0.12, y - 0.12, y + 0.10, min(z, z - sign * 0.5), max(z, z - sign * 0.5), ("sw", "black"))
    # buffer beam
    zb0, zb1 = sorted((z - sign * 0.62, z - sign * 0.52))
    box_soup(s, -1.35, 1.35, y - 0.28, y + 0.30, zb0, zb1, ("sw", "black"))


def buffers_lo(s, v, z, sign, y=1.06):
    for sx in (-0.88, 0.88):
        box_soup(s, sx - 0.18, sx + 0.18, y - 0.18, y + 0.18, min(z, z - sign * 0.6), max(z, z - sign * 0.6),
                 ("sw", "black"), skip=("-y", "+z" if sign < 0 else "-z"))


def gangway(s, v, z, sign, y0, y1, hw=0.62, depth=0.5, lo=False):
    za, zb = sorted((z, z - sign * depth))
    box_soup(s, -hw, hw, y0, y1, za, zb, ("sw", "rubber"), skip=("-y", "+z" if sign < 0 else "-z"))


def panto(s, z, ybase, raised=True, h_contact=6.0, hi=True, facing=1):
    """Single-arm pantograph standing on the roof at (0, ybase, z). Raised: head at h_contact.
    facing = +1: knee points toward +Z."""
    k = ("sw", "dkgrey") if hi else ("sw", "grey")
    stl = ("sw", "steel")
    if raised:
        top = h_contact
        knee = (0.0, ybase + (top - ybase) * 0.48, z + facing * 1.05)
    else:
        top = ybase + 0.42
        knee = (0.0, ybase + 0.30, z + facing * 1.45)
    foot = (0.0, ybase + 0.30, z - facing * 0.9)
    head = (0.0, top - 0.06, z)
    if hi:
        # base frame on 4 insulators
        for dx in (-0.45, 0.45):
            for dz in (-0.6, 0.6):
                cyl_soup(s, (dx, ybase, z + dz), (dx, ybase + 0.22, z + dz), 0.07, 6, ("sw", "white"), caps=True)
        box_soup(s, -0.55, 0.55, ybase + 0.22, ybase + 0.30, z - 0.75, z + 0.75, k, skip=("-y",))
        beam_soup(s, foot, knee, 0.10, 0.10, stl)
        beam_soup(s, knee, head, 0.06, 0.06, stl)
        # damper rod
        beam_soup(s, (0.0, ybase + 0.32, z - facing * 0.5), M.vlerp(foot, knee, 0.6), 0.04, 0.04, k)
        # head: two contact strips + horns
        for dz in (-0.18, 0.18):
            box_soup(s, -0.80, 0.80, top - 0.05, top, z + dz - 0.04, z + dz + 0.04, stl)
        for sx in (1, -1):
            beam_soup(s, (sx * 0.80, top - 0.03, z), (sx * 0.98, top - 0.18, z), 0.04, 0.04, stl)
        beam_soup(s, (0.0, top - 0.05, z - 0.18), (0.0, top - 0.05, z + 0.18), 0.05, 0.05, stl, skip_ends=True)
    else:
        box_soup(s, -0.5, 0.5, ybase, ybase + 0.25, z - 0.7, z + 0.7, k, skip=("-y", "-z", "+z"))
        beam_soup(s, foot, knee, 0.12, 0.12, stl, skip_ends=True)
        beam_soup(s, knee, head, 0.08, 0.08, stl, skip_ends=True)
        box_soup(s, -0.85, 0.85, top - 0.06, top, z - 0.15, z + 0.15, stl, skip=("-y",))


# ------------------------------------------------------------------------------------------------ painting
def default_end(cv, v):
    """Coach end seen from outside: white end wall, dark gangway door, rubber diaphragm outline."""
    W, Hs = v.W, v.Hs
    cv.rect(0, 0, W, Hs, C["white_sh"])
    cv.rect(0, 0, W, 1.0, C["under"])
    cx = W * 0.5
    cv.rect(cx - 0.62, 1.1, cx + 0.62, 3.25, C["rubber"])
    cv.rect(cx - 0.42, 1.2, cx + 0.42, 3.1, C["grey_dk"])
    cv.glass(cx - 0.25, 2.2, cx + 0.25, 2.9, r=0.05)
    cv.rect(0, Hs - 0.25, W, Hs, C["roof"])


def default_roof(cv):
    cv.rect(0, 0, cv.wm, cv.hm, C["roof"])
    for i in range(1, 6):
        x = cv.wm * i / 6.0
        cv.line([(x, 0), (x, cv.hm)], mk.shade(C["roof"], 0.88), 0.03)
    cv.noise(5, 11)


def paint_bogie(cv, v):
    """Region 'bogie' (3.6 x 4.5 m canvas): top 1.2 m = bogie side view for the lo boxes; rest dark."""
    W, H = cv.wm, cv.hm
    cv.rect(0, 0, W, H, C["under"])
    top = H
    y0 = H - 1.2         # canvas y of the bogie box bottom (box spans rail+0.10 .. bogie_top)
    # scale: box height (bogie_top - 0.10) maps to 1.2 m canvas
    k = 1.2 / (v.bogie_top - 0.10)
    def Y(y):   # bogie-space height above rail -> canvas y
        return y0 + (y - 0.10) * k
    hl = 1.8
    def X(z):   # bogie-local z (-hl..hl) -> canvas x
        return (z + hl) / (2 * hl) * W
    cv.rect(0, y0, W, top, (40, 40, 42))
    r = v.wheel_r
    for az in (-v.wb * 0.5, v.wb * 0.5):
        cx = X(az)
        rx = r / (2 * hl) * W
        ry = r * k
        cv.ellipse(cx, Y(r), rx, ry, (70, 72, 74))
        cv.ellipse(cx, Y(r), rx * 0.78, ry * 0.78, (52, 54, 56))
        cv.ellipse(cx, Y(r), rx * 0.25, ry * 0.25, (110, 112, 114))
        cv.rect(cx - rx * 0.4, Y(r - 0.14), cx + rx * 0.4, Y(r + 0.16), (34, 34, 36))
    # frame
    cv.rect(X(-v.wb * 0.5 - 0.45), Y(r + 0.14), X(v.wb * 0.5 + 0.45), Y(r + 0.36), (26, 26, 28))
    cv.rect(X(-0.55), Y(r - 0.10), X(0.55), Y(r + 0.14), (26, 26, 28))
    for dz in (-0.75, 0.75):
        cv.rect(X(dz) - 0.07 * W / 3.6, Y(r + 0.36), X(dz) + 0.07 * W / 3.6, Y(v.bogie_top), (88, 90, 92))


class SidePainter(object):
    """Helpers for side paintings (canvas x = z along the vehicle, y = height)."""

    def __init__(self, cv, v):
        self.cv, self.v = cv, v

    def band(self, y0, y1, col, z0=0.0, z1=None):
        self.cv.rect(z0, y0, self.v.L if z1 is None else z1, y1, col)

    def windows(self, z0, z1, y0, y1, n, gap=0.18, r=0.08, frame=None):
        if n <= 0:
            return
        w = (z1 - z0 - gap * (n - 1)) / n
        for i in range(n):
            a = z0 + i * (w + gap)
            self.cv.glass(a, y0, a + w, y1, r=r, frame=frame, fw=0.03)

    def door(self, zc, w, y0, y1, col, win=True, split=True):
        cv = self.cv
        cv.rect(zc - w / 2 - 0.05, y0, zc + w / 2 + 0.05, y1 + 0.05, mk.shade(col, 0.6))
        cv.rect(zc - w / 2, y0, zc + w / 2, y1, col)
        if split:
            cv.rect(zc - 0.015, y0, zc + 0.015, y1, mk.shade(col, 0.55))
        if win:
            if split:
                for sgn in (-1, 1):
                    a = zc + sgn * w * 0.25
                    cv.glass(a - w * 0.16, y0 + (y1 - y0) * 0.45, a + w * 0.16, y1 - 0.18, r=0.06)
            else:
                cv.glass(zc - w * 0.3, y0 + (y1 - y0) * 0.45, zc + w * 0.3, y1 - 0.18, r=0.06)
        self.v.doors.append((round(zc, 3), round(w, 3), round(y0, 3), round(y1, 3)))

    def under(self, ybot):
        self.cv.rect(0, 0, self.v.L, ybot, C["under"])


def plough(s, zf, sg, hw, y0, y1, tip):
    """V-shaped snow plough below the nose: body face at zf, tip `tip` m further out (sg = +1 front)."""
    k = ("sw", "black")
    for side in (1, -1):
        a = (side * hw, y0, zf + sg * 0.02)
        b = (side * hw, y1, zf - sg * 0.02)
        c = (0.0, y1, zf + sg * tip * 0.6)
        d = (0.0, y0, zf + sg * tip)
        s.quad_out(a, b, c, d, k, (side * 0.3, 0.2, sg))


# ------------------------------------------------------------------------------------------------ A5 painting helpers
def _defer_noise(cv, pend):
    """Paint functions call cv.noise(amount, seed) at the end; defer it so the 3D livery and overlays get the same
    grain, and run it with the fast C-side version (deterministic)."""
    cv.noise = lambda amount=6, seed=1, *a, **k: pend.append((amount, seed))


def _flush_noise(cv, pend):
    for amount, seed in pend:
        cv.noise_fast(amount, seed)


def livery3d_side(v, cv):
    """Repaint the nose zone(s) of the side canvas from v.nose['col'](x, y, d) (d = distance from the cab face)."""
    nz = v.nose
    ln, col, sec = nz["len"], nz["col"], nz["sec"]
    L, Hs = v.L, v.Hs
    px = cv.img.load()
    ends = []
    if v.front_cab:
        ends.append(1)
    if v.rear_cab and nz.get("rear", True):
        ends.append(-1)
    for e in ends:
        i0 = int((L - ln) * cv.ppm) if e > 0 else 0
        i1 = cv.w if e > 0 else int(ln * cv.ppm) + 1
        for i in range(max(0, i0), min(cv.w, i1)):
            z = (i + 0.5) / cv.ppm
            d = L - z if e > 0 else z
            if d > ln or d < 0:
                continue
            zz = L - d
            pts = sec(zz)
            hw = max(abs(p[0]) for p in pts)
            ytop = max(p[1] for p in pts)
            ybot = min(p[1] for p in pts)
            for j in range(cv.h):
                y = cv.hm - (j + 0.5) / cv.ppm
                if y > ytop + 0.05 or y < ybot - 0.05:
                    continue
                c = col(hw, y, d)
                if c is not None:
                    px[i, j] = tuple(c[:3])


def front_depth(v, cv, nsamp=160):
    """Depth image of the nose seen from the front (canvas of the front region): value = d (distance behind the cab
    face) of the frontmost surface at each pixel, -1 where the nose does not cover the pixel."""
    from PIL import Image as _I, ImageDraw as _D
    nz = v.nose
    ln, sec = nz["len"], nz["sec"]
    L, W = v.L, v.W
    im = _I.new("F", (cv.w, cv.h), -1.0)
    dr = _D.Draw(im)
    tip = _tip(v)
    for k in range(nsamp + 1):
        d = tip + (ln - tip) * (1.0 - k / float(nsamp))     # back to front: frontmost polygons drawn last
        z = L - d
        pts = sec(z)
        dr.polygon([((W * 0.5 - x) * cv.ppm, (cv.hm - y) * cv.ppm) for x, y in pts], fill=float(d))
    return im


def livery3d_front(v, cv):
    nz = v.nose
    col = nz["col"]
    dep = front_depth(v, cv).load()
    px = cv.img.load()
    W = v.W
    for j in range(cv.h):
        y = cv.hm - (j + 0.5) / cv.ppm
        for i in range(cv.w):
            d = dep[i, j]
            if d < 0:
                continue
            x = W * 0.5 - (i + 0.5) / cv.ppm
            c = col(x, y, d)
            if c is not None:
                px[i, j] = tuple(c[:3])


def front_z(v, x, y, nsamp=400):
    """Cab-face distance d of the nose surface at (x, y) seen from the front (for placing lamps, wipers ...)."""
    nz = v.nose
    ln, sec = nz["len"], nz["sec"]
    tip = _tip(v)
    for k in range(nsamp + 1):
        d = tip + (ln - tip) * k / float(nsamp)
        if _pip(sec(v.L - d), x, y):
            return d
    return ln


def _tip(v):
    """Cab-face distance of the body's front end (the last det/hi station)."""
    st = v.stations_det or v.stations_hi
    return max(0.0, v.L - st[-1][0]) if st else 0.0


def _pip(pts, x, y):
    ins = False
    n = len(pts)
    for i in range(n):
        x0, y0 = pts[i]
        x1, y1 = pts[(i + 1) % n]
        if (y0 > y) != (y1 > y):
            xi = x0 + (y - y0) * (x1 - x0) / (y1 - y0)
            if x < xi:
                ins = not ins
    return ins


def paint_details(cv, v):
    """A5 detail textures in the lower part of the bogie region (see DETAIL)."""
    def rect_of(name):
        x, y, w, h = DETAIL[name]
        bx, by = LAYOUT["bogie"][0], LAYOUT["bogie"][1]
        X0 = (x - bx) / 64.0 * 3.6
        X1 = (x + w - bx) / 64.0 * 3.6
        Y1 = 4.5 - (y - by) / 80.0 * 4.5
        Y0 = 4.5 - (y + h - by) / 80.0 * 4.5
        return X0, Y0, X1, Y1
    # louvres: grey with dark horizontal slats
    x0, y0, x1, y1 = rect_of("det_louvre")
    cv.rect(x0, y0, x1, y1, (150, 154, 156))
    n = 9
    for k in range(n):
        yy = y0 + (y1 - y0) * (k + 0.5) / n
        cv.rect(x0 + 0.03, yy - 0.035, x1 - 0.03, yy + 0.012, (62, 66, 70))
    # fan: round grille on a grey plate
    x0, y0, x1, y1 = rect_of("det_fan")
    cv.rect(x0, y0, x1, y1, (140, 144, 146))
    cx, cy = (x0 + x1) * 0.5, (y0 + y1) * 0.5
    rr = min(x1 - x0, y1 - y0) * 0.46
    cv.ellipse(cx, cy, rr, rr, (40, 42, 44))
    for k in range(1, 4):
        cv.ellipse(cx, cy, rr * k / 4.0, rr * k / 4.0, None, outline=(96, 98, 100), ow=0.02)
    cv.line([(cx - rr, cy), (cx + rr, cy)], (96, 98, 100), 0.025)
    cv.line([(cx, cy - rr), (cx, cy + rr)], (96, 98, 100), 0.025)
    # radiator grille: dark mesh
    x0, y0, x1, y1 = rect_of("det_grille")
    cv.rect(x0, y0, x1, y1, (34, 36, 38))
    for k in range(14):
        xx = x0 + (x1 - x0) * (k + 0.5) / 14
        cv.line([(xx, y0), (xx, y1)], (70, 72, 74), 0.02)
    cv.frame(x0, y0, x1, y1, (90, 92, 94), 0.04)
    # bellows: rubber folds (vertical stripes)
    x0, y0, x1, y1 = rect_of("det_bellows")
    cv.rect(x0, y0, x1, y1, (34, 34, 36))
    for k in range(10):
        xx = x0 + (x1 - x0) * (k + 0.5) / 10
        cv.rect(xx - 0.03, y0, xx + 0.03, y1, (58, 58, 60))
    # tread plate (walkways)
    x0, y0, x1, y1 = rect_of("det_tread")
    cv.rect(x0, y0, x1, y1, (110, 112, 112))
    for k in range(12):
        for m in range(8):
            xx = x0 + (x1 - x0) * (k + 0.5) / 12
            yy = y0 + (y1 - y0) * (m + 0.5) / 8
            cv.line([(xx - 0.04, yy - 0.02), (xx + 0.04, yy + 0.02)], (80, 82, 82), 0.02)
    # insulator rings
    x0, y0, x1, y1 = rect_of("det_ins")
    cv.rect(x0, y0, x1, y1, (200, 196, 186))
    for k in range(6):
        yy = y0 + (y1 - y0) * (k + 0.5) / 6
        cv.rect(x0, yy - 0.02, x1, yy + 0.02, (150, 146, 138))
