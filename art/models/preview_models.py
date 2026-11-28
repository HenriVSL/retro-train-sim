"""preview_models.py - preview sheets for Rata's models (A3) into art/preview/models/."""
import math
import os
import mk  # noqa: F401  (path setup)
from assetkit import preview as V
from PIL import Image, ImageDraw

REGISTRY = {}
BG = (150, 170, 190)


def _lbl(img, text, xy=(5, 4), col=(15, 15, 20)):
    V.label(img, text, xy, col, 12)


def _render(obj, cam, size, lod, kit, wire=False):
    return V.render([obj], cam, size, lod=lod, tex_dirs=kit.tex_dirs, wire=wire, textured=not wire,
                    bg=BG if not wire else (90, 90, 96))


OLD_DIR = os.environ.get("RATA_OLD_MODELS", "")      # A5: folder with A3's meshes (mesh/, tex/) for comparisons


def vehicle_previews(kit, v, mlo, mhi):
    """A5 sheet: new hi LOD0 next to A3's old hi (when RATA_OLD_MODELS is set), close views, LOD1, lo, wire."""
    L, W, H = v.L, v.W, v.Hs + 1.0
    c = (0.0, H * 0.45, L * 0.5)
    pw, ph = 480, 300
    dist = L * 1.25 + 8.0
    a = math.radians(38.0)
    eye_f = (math.sin(a) * dist * 0.75, H * 0.9 + dist * 0.18, L * 0.5 + math.cos(a) * dist)
    eye_r = (-math.sin(a) * dist * 0.75, H * 0.9 + dist * 0.18, L * 0.5 - math.cos(a) * dist)
    near_eye = (W * 0.5 + 5.5, 2.4, L + 7.0)
    near_t = (0.0, 2.2, L - 3.0)
    side = V.Camera((L * 2.0, c[1], c[2]), c, ortho=max(L * 0.32, H * 0.8))
    front = V.Camera((0.0, H * 0.45, L + 40.0), (0.0, H * 0.45, L), ortho=H * 0.62)
    old = None
    if OLD_DIR:
        p = os.path.join(OLD_DIR, "mesh", "%s_hi.msh" % v.name)
        if os.path.exists(p):
            old = p
    otex = [os.path.join(OLD_DIR, "tex")] if old else None
    cams = [
        ("NEW hi LOD0 3/4 front", mhi, 0, V.Camera(eye_f, c, fov=30.0), None),
        ("OLD hi (A3) 3/4 front", old, 0, V.Camera(eye_f, c, fov=30.0), otex),
        ("NEW hi LOD0 close front", mhi, 0, V.Camera(near_eye, near_t, fov=55.0), None),
        ("NEW hi LOD0 side (+X)", mhi, 0, side, None),
        ("OLD hi (A3) side", old, 0, side, otex),
        ("NEW hi LOD0 front (+Z)", mhi, 0, front, None),
        ("NEW hi LOD0 3/4 rear", mhi, 0, V.Camera(eye_r, c, fov=30.0), None),
        ("OLD hi (A3) close front", old, 0, V.Camera(near_eye, near_t, fov=55.0), otex),
        ("NEW hi LOD1 (60-250 m) 3/4", mhi, 1, V.Camera(eye_f, c, fov=30.0), None),
        ("NEW hi LOD0 wire", mhi, 0, V.Camera(eye_f, c, fov=30.0), "wire"),
        ("lo LOD0 3/4 front", mlo, 0, V.Camera(eye_f, c, fov=30.0), None),
        ("lo LOD1 3/4 front", mlo, 1, V.Camera(eye_f, c, fov=30.0), None),
    ]
    sheet = Image.new("RGB", (pw * 3, ph * 4), (90, 90, 96))
    for i, (name, mb, lod, cam, tx) in enumerate(cams):
        if mb is None:
            continue
        wire = tx == "wire"
        img = V.render([mb], cam, (pw, ph), lod=lod, tex_dirs=(tx if isinstance(tx, list) else kit.tex_dirs),
                       wire=wire, textured=not wire, bg=BG if not wire else (90, 90, 96))
        _lbl(img, name, col=(240, 240, 240) if wire else (15, 15, 20))
        sheet.paste(img, ((i % 3) * pw, (i // 3) * ph))
    tl, th = mlo.tri_counts(), mhi.tri_counts()
    head = "%s  L %.2f m  lo %s  hi %s tris" % (v.name, L, "/".join(map(str, tl)), "/".join(map(str, th)))
    if old:
        from assetkit import export as _E
        head += "   (A3 hi was %s)" % "/".join(map(str, _E.read_msh(old).tri_counts()))
    _lbl(sheet, head, (6, ph * 4 - 18), (255, 255, 255))
    kit.save_preview("%s.png" % v.name, sheet)


def closeup(kit, name, mb, eye, target, fov=40.0, size=(960, 600), lod=0, label=""):
    """A5: one large view (detail checks)."""
    img = V.render([mb], V.Camera(eye, target, fov=fov), size, lod=lod, tex_dirs=kit.tex_dirs, bg=BG)
    _lbl(img, label or name)
    kit.save_preview(name, img)


def vehicle_previews_a3(kit, v, mlo, mhi):
    """One sheet per vehicle: hi views (3/4 front, side, front, 3/4 rear), lo LOD0/LOD1, wireframes."""
    L, W, H = v.L, v.W, v.Hs + 1.0
    c = (0.0, H * 0.45, L * 0.5)
    pw, ph = 480, 300
    sheet = Image.new("RGB", (pw * 3, ph * 3), (90, 90, 96))
    dist = L * 1.25 + 8.0
    a = math.radians(38.0)
    eye_f = (math.sin(a) * dist * 0.75, H * 0.9 + dist * 0.18, L * 0.5 + math.cos(a) * dist)
    eye_r = (-math.sin(a) * dist * 0.75, H * 0.9 + dist * 0.18, L * 0.5 - math.cos(a) * dist)
    near_eye = (W * 0.5 + 5.5, 2.4, L + 7.0)      # close 3/4 front at ~platform eye height
    cams = [
        ("hi LOD0 3/4 front", mhi, 0, V.Camera(eye_f, c, fov=30.0), False),
        ("hi LOD0 side (+X)", mhi, 0, V.Camera((L * 2.0, c[1], c[2]), c, ortho=max(L * 0.32, H * 0.8)), False),
        ("hi LOD0 front (+Z)", mhi, 0, V.Camera((0.0, H * 0.45, L + 40.0), (0.0, H * 0.45, L), ortho=H * 0.62), False),
        ("hi LOD0 close front", mhi, 0, V.Camera(near_eye, (0.0, 2.2, L - 3.0), fov=55.0), False),
        ("hi LOD0 3/4 rear", mhi, 0, V.Camera(eye_r, c, fov=30.0), False),
        ("hi LOD0 wire", mhi, 0, V.Camera(eye_f, c, fov=30.0), True),
        ("lo LOD0 3/4 front", mlo, 0, V.Camera(eye_f, c, fov=30.0), False),
        ("lo LOD1 3/4 front", mlo, 1, V.Camera(eye_f, c, fov=30.0), False),
        ("lo LOD0 wire", mlo, 0, V.Camera(eye_f, c, fov=30.0), True),
    ]
    tl, th = mlo.tri_counts(), mhi.tri_counts()
    for i, (name, mb, lod, cam, wire) in enumerate(cams):
        img = _render(mb, cam, (pw, ph), lod, kit, wire)
        _lbl(img, name, col=(240, 240, 240) if wire else (15, 15, 20))
        sheet.paste(img, ((i % 3) * pw, (i // 3) * ph))
    head = "%s  L %.2f m  lo %s  hi %s tris" % (v.name, L, "/".join(map(str, tl)), "/".join(map(str, th)))
    _lbl(sheet, head, (6, ph * 3 - 18), (255, 255, 255))
    kit.save_preview("%s.png" % v.name, sheet)


def object_previews(kit, name, mlo, mhi, facing="-z", extra=None):
    """Sheet for a lineside/station object: hi 3/4, hi front, hi side, hi wire, lo LOD0 3/4, lo last LOD."""
    lo, hi = V.bounds_of(mhi, 0)
    c = ((lo[0] + hi[0]) * 0.5, (lo[1] + hi[1]) * 0.5, (lo[2] + hi[2]) * 0.5)
    r = max(hi[0] - lo[0], hi[1] - lo[1], hi[2] - lo[2]) * 0.5 + 0.3
    pw, ph = 400, 360
    sgn = -1.0 if facing == "-z" else 1.0
    dist = r * 3.4
    a = math.radians(35.0)
    eye = (c[0] + math.sin(a) * dist, c[1] + dist * 0.35, c[2] + sgn * math.cos(a) * dist)
    eye2 = (c[0] - math.sin(a) * dist, c[1] + dist * 0.25, c[2] + sgn * math.cos(a) * dist)
    cams = [
        ("hi LOD0 3/4", mhi, 0, V.Camera(eye, c, fov=34.0), False),
        ("hi LOD0 front", mhi, 0, V.Camera((c[0], c[1], c[2] + sgn * dist * 2), c, ortho=r * 1.05), False),
        ("hi LOD0 3/4 other side", mhi, 0, V.Camera(eye2, c, fov=34.0), False),
        ("hi LOD0 wire", mhi, 0, V.Camera(eye, c, fov=34.0), True),
        ("lo LOD0 3/4", mlo, 0, V.Camera(eye, c, fov=34.0), False),
        ("lo last LOD 3/4", mlo, len(mlo.lods) - 1, V.Camera(eye, c, fov=34.0), False),
    ]
    sheet = Image.new("RGB", (pw * 3, ph * 2), (90, 90, 96))
    for i, (nm, mb, lod, cam, wire) in enumerate(cams):
        img = _render(mb, cam, (pw, ph), lod, kit, wire)
        _lbl(img, nm, col=(240, 240, 240) if wire else (15, 15, 20))
        sheet.paste(img, ((i % 3) * pw, (i // 3) * ph))
    head = "%s  lo %s  hi %s tris" % (name, "/".join(map(str, mlo.tri_counts())), "/".join(map(str, mhi.tri_counts())))
    _lbl(sheet, head, (6, ph * 2 - 18), (255, 255, 255))
    kit.save_preview("%s.png" % name, sheet)


CONSISTS = [
    ("consist_ic", [("sr2", 0), ("ed", 0), ("ed", 0), ("ed", 0), ("edo", 1)], None),
    ("consist_ic_pushpull", [("edo", 0), ("ed", 1), ("ed", 1), ("sr2", 1)], None),
    ("consist_sm5", [("sm5_end", 0), ("sm5_mid", 0), ("sm5_midp", 0), ("sm5_end", 1)], "sm5_bogie"),
    ("consist_sm4", [("sm4", 0), ("sm4p", 1)], None),
    ("consist_freight", [("dr16", 0), ("wagon_box", 0), ("wagon_tank", 0), ("wagon_tank", 0), ("wagon_log", 0),
                         ("wagon_open", 0)], None),
    ("consist_sr3", [("sr3", 0), ("wagon_log", 0), ("wagon_log", 0), ("wagon_box", 0)], None),
    ("consist_sm3", [("sm3_end", 0), ("sm3_mid", 0), ("sm3_midp", 0), ("sm3_mid", 0), ("sm3_mid", 0),
                     ("sm3_end", 1)], None),
]


def chain(reg, items, q, joint_bogie=None):
    """Place vehicles front to back from z = 0 toward -Z. (name, reversed). Returns render items."""
    out = []
    front = 0.0
    joints = []
    for i, (name, rev) in enumerate(items):
        v, mlo, mhi = reg[name]
        mb = mhi if q == "hi" else mlo
        if rev:
            out.append((mb, (0.0, RAIL_Y, front), 180.0))
        else:
            out.append((mb, (0.0, RAIL_Y, front - v.L), 0.0))
        front -= v.L
        if i < len(items) - 1:
            joints.append(front)
    if joint_bogie and joint_bogie in reg:
        bmb = reg[joint_bogie][2 if q == "hi" else 1]
        for z in joints:
            out.append((bmb, (0.0, RAIL_Y, z), 0.0))
    return out, -front


def consist_previews(kit, reg, only=None):
    for name, items, jb in CONSISTS:
        if only is not None and name not in only:
            continue
        if not all(n in reg for n, _ in items):
            continue
        rows = []
        for q in ("hi", "lo"):
            its, total = chain(reg, items, q, jb)
            # ballast strip + rails as simple geometry
            eye = (7.0, 3.6, 16.0)
            img = V.scene(its + _track(total), eye, (0.0, 2.2, -total * 0.25), size=(960, 300), fov=24.0,
                          fog=(200.0, 900.0), ground=((92, 112, 64), 600.0), tex_dirs=kit.tex_dirs)
            _lbl(img, "%s  %s  %.1f m" % (name, q, total))
            rows.append(img)
            eye2 = (-8.0, 5.5, -total - 14.0)
            img2 = V.scene(its + _track(total), eye2, (0.0, 2.0, -total * 0.7), size=(960, 260), fov=24.0,
                           fog=(200.0, 900.0), ground=((92, 112, 64), 600.0), tex_dirs=kit.tex_dirs)
            _lbl(img2, "rear 3/4 %s" % q)
            rows.append(img2)
        sheet = Image.new("RGB", (960, sum(r.size[1] for r in rows)), (0, 0, 0))
        y = 0
        for r in rows:
            sheet.paste(r, (0, y))
            y += r.size[1]
        kit.save_preview("%s.png" % name, sheet)


_TRACK = {}
RAIL_Y = 0.7


def _track(total):
    from assetkit import mesh as M
    key = int(total)
    if key in _TRACK:
        return _TRACK[key]
    g = M.Geo()
    z0, z1 = 30.0, -total - 30.0
    def q(x0, x1, y, col):
        a = g.vert((x0, y, z0), (0, 1, 0), (0, 0), col)
        b = g.vert((x0, y, z1), (0, 1, 0), (0, 0), col)
        c = g.vert((x1, y, z1), (0, 1, 0), (0, 0), col)
        d = g.vert((x1, y, z0), (0, 1, 0), (0, 0), col)
        g.quad_idx(a, d, c, b)
    q(-2.4, 2.4, RAIL_Y - 0.2, (120, 112, 100, 255))
    q(-3.4, 3.4, RAIL_Y - 0.45, (110, 104, 94, 255))
    for x in (-0.79, 0.79):
        q(x - 0.04, x + 0.04, RAIL_Y, (150, 140, 130, 255))
    _TRACK[key] = [g]
    return _TRACK[key]


OBJECTS = {}


def _place_tag(mb, tag):
    for n, p, d in mb.tags:
        if n == tag:
            return p
    return None


def lineside_scene(kit):
    """A composed lineside scene (track at x = 0, rail top y = 0.65 above the ground plane)."""
    need = ["cat_mast", "sig_mast", "sighead_comb", "lc_post", "lc_boom", "tunnel_portal", "bridge_girder"]
    if not all(n in OBJECTS for n in need):
        return
    rows = []
    for qi, q in enumerate(("lo", "hi")):
        pick = lambda n: OBJECTS[n][qi]  # noqa: E731
        R = 0.65
        its = []
        # track
        its += _track_obj(400.0)
        for k in range(6):
            its.append((pick("cat_mast"), (3.4, 0.0, 12.0 + k * 60.0), 0.0))
        mast = pick("sig_mast")
        its.append((mast, (-3.0, 0.0, 95.0), 0.0))
        hp = _place_tag(mast, "head")
        its.append((pick("sighead_comb"), (-3.0 + hp[0], hp[1], 95.0 + hp[2]), 0.0))
        lp = pick("lc_post")
        its.append((lp, (-4.0, 0.0, 150.0), 0.0))
        bp = _place_tag(lp, "boom")
        its.append((pick("lc_boom"), (-4.0 + bp[0], bp[1], 150.0 + bp[2]), 0.0))
        its.append((pick("bridge_girder"), (0.0, R, 190.0), 0.0))
        its.append((pick("bridge_girder"), (0.0, R, 210.0), 0.0))
        its.append((pick("tunnel_portal"), (0.0, R, 290.0), 0.0))
        its += _platform(-1.85, -7.85, 8.0, 68.0)
        if "platform_canopy" in OBJECTS:
            for z in (44.0, 56.0, 68.0):
                its.append((pick("platform_canopy"), (-1.85, R + 0.55, z), 180.0))
        if "shelter" in OBJECTS:
            its.append((pick("shelter"), (-5.0, R + 0.55, 24.0), -90.0))
        if "station" in OBJECTS:
            its.append((pick("station"), (-16.0, 0.0, 50.0), -90.0))
        for n, pos, yaw in (("sig_gantry", (2.25, 0.0, 250.0), 0.0), ("house_red", (14.0, 0.0, 70.0), 90.0),
                            ("house_yellow", (-20.0, 0.0, 110.0), -90.0), ("block", (40.0, 0.0, 140.0), 90.0),
                            ("hall", (-45.0, 0.0, 180.0), -90.0)):
            if n in OBJECTS:
                its.append((pick(n), pos, yaw))
        for n, pos in (("tree_spruce", (-12.0, 0.0, 160.0)), ("tree_pine", (11.0, 0.0, 150.0)),
                       ("tree_birch", (-9.0, 0.0, 120.0)), ("tree_spruce", (9.0, 0.0, 200.0)),
                       ("tree_spruce", (-10.0, 0.0, 230.0)), ("tree_pine", (12.0, 0.0, 240.0)),
                       ("tree_birch", (8.0, 0.0, 100.0))):
            if n in OBJECTS:
                its.append((pick(n), pos, 0.0))
        # an IC on the other track (x = -4.5) coming toward us, and an Sm5 further on
        if all(n in REGISTRY for n in ("sr2", "ed", "edo")):
            its += _shift(chain(REGISTRY, [("sr2", 1), ("ed", 1), ("ed", 1), ("edo", 0)], q)[0], -4.5, 0.0, 175.0, 180.0)
        if "sm5_end" in REGISTRY:
            its += _shift(chain(REGISTRY, [("sm5_end", 0), ("sm5_mid", 0), ("sm5_midp", 0), ("sm5_end", 1)], q,
                                "sm5_bogie")[0], 0.0, 0.0, 330.0 + 75.2, 0.0)
        its += _track_obj2(-4.5, 600.0)
        img = V.scene(its, (0.7, 4.15, 0.0), (0.5, 3.2, 80.0), size=(960, 480), fov=34.0, fog=(200.0, 800.0),
                      ground=((92, 112, 64), 900.0), tex_dirs=kit.tex_dirs)
        _lbl(img, "lineside scene %s (cab-ish eye)" % q)
        rows.append(img)
    sheet = Image.new("RGB", (960, 960), (0, 0, 0))
    sheet.paste(rows[0], (0, 0))
    sheet.paste(rows[1], (0, 480))
    kit.save_preview("scene_lineside.png", sheet)


def _track_obj(L):
    from assetkit import mesh as M
    g = M.Geo()
    def q(x0, x1, y, col, z0=-50.0, z1=L):
        a = g.vert((x0, y, z0), (0, 1, 0), (0, 0), col)
        b = g.vert((x0, y, z1), (0, 1, 0), (0, 0), col)
        c = g.vert((x1, y, z1), (0, 1, 0), (0, 0), col)
        d = g.vert((x1, y, z0), (0, 1, 0), (0, 0), col)
        g.quad_idx(a, b, c, d)
    q(-2.4, 2.4, 0.45, (120, 112, 100, 255))
    q(-3.4, 3.4, 0.2, (110, 104, 94, 255))
    for x in (-0.79, 0.79):
        q(x - 0.04, x + 0.04, 0.65, (150, 140, 130, 255))
    return [(g, (0.0, 0.0, 0.0), 0.0)]


def _track_obj2(x, L):
    return [(t[0], (x, 0.0, 0.0), 0.0) for t in _track_obj(L)]


def _shift(items, dx, dy, dz, yaw):
    """Rotate chained items (built along -Z from 0) by yaw about Y, then move by (dx, dy, dz)."""
    import math
    out = []
    c, s_ = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
    for it in items:
        mb, p, y = it[0], it[1], it[2]
        x = p[0] * c + p[2] * s_
        z = -p[0] * s_ + p[2] * c
        out.append((mb, (x + dx, p[1] + dy, z + dz), y + yaw))
    return out


def _platform(x0, x1, z0, z1, h=0.55, top=0.65):
    from assetkit import mesh as M
    g = M.Geo()
    xa, xb = sorted((x0, x1))
    col_t, col_s = (150, 150, 146, 255), (126, 124, 118, 255)
    y = top + h
    def quad(p0, p1, p2, p3, col):
        n = M.face_normal(p0, p1, p2)
        ids = [g.vert(p, n, (0, 0), col) for p in (p0, p1, p2, p3)]
        g.quad_idx(*ids)
    quad((xa, y, z0), (xa, y, z1), (xb, y, z1), (xb, y, z0), col_t)
    quad((xb, 0.0, z0), (xb, y, z0), (xb, y, z1), (xb, 0.0, z1), col_s)
    return [(g, (0.0, 0.0, 0.0), 0.0)]
