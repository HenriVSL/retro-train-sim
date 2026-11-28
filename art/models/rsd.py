"""rsd.py - detailed rolling-stock parts for the hi LOD0 (A5, 2026-11-28): bogies with shaped frames, wheels,
axle boxes, springs, dampers; single-arm pantographs with real arms + insulators; post insulators, roof boxes with
louvres, main breaker, HV cable; underframe boxes and tanks; buffers + screw coupler + hoses; Scharfenberg coupler;
gangway bellows; door steps; handrails; ploughs. Medium-LOD versions (bogie_mid, panto_mid) for LOD1.

All parts go into an mk.Soup with swatch kinds ("sw", name) or textured detail kinds ("sub", region, ...) that
rs.Vehicle.uvfun maps into the 'det_*' sub-regions of the vehicle atlas (louvre, fan, grille, bellows, tread).
Coordinates: vehicle space (metres, origin rear coupler on rail top, +Z forward)."""
import math
import mk
from mk import M, C, box_soup, cyl_soup, beam_soup, loft_closed


def K(n):
    return ("sw", n)


# ------------------------------------------------------------------------------------------------ textured boxes
def sub_kind(name, face, x0, x1, y0, y1, z0, z1):
    """Planar mapping of one box face into detail region `name` (s, t over the face)."""
    if face in ("+x", "-x"):
        return ("sub", name, "z", z0, z1, "y", y1, y0) if face == "+x" else ("sub", name, "z", z1, z0, "y", y1, y0)
    if face in ("+z", "-z"):
        return ("sub", name, "x", x1, x0, "y", y1, y0) if face == "+z" else ("sub", name, "x", x0, x1, "y", y1, y0)
    return ("sub", name, "x", x0, x1, "z", z1, z0)


def tbox(s, x0, x1, y0, y1, z0, z1, kinds, default=K("grey"), skip=()):
    """Box with a kind per face: kinds = {face: kind or detail-region name}; others get `default`."""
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
        k = kinds.get(f, default)
        if isinstance(k, str):
            k = sub_kind(k, f, x0, x1, y0, y1, z0, z1)
        s.quad_out(a, b, c, d, k, o)


def cbox(s, hw, y0, y1, z0, z1, ch, kind, xc=0.0, top_kind=None, side_kind=None, caps=True):
    """Box with chamfered top edges (8-point section lofted along z): roof boxes, AC units, underframe tanks."""
    sec = [(hw, y0), (hw, y1 - ch), (hw - ch, y1), (-hw + ch, y1), (-hw, y1 - ch), (-hw, y0)]
    st = [(z0, sec), (z1, sec)]
    sp = mk.Soup()
    loft_closed(sp, st, kind, cap0=caps, cap1=caps)
    sp.translate(xc, 0.0, 0.0)
    for a, b, c, k in sp.t:
        n = M.face_normal(a, b, c)
        kk = k
        if top_kind and n[1] > 0.9:
            kk = top_kind
        elif side_kind and abs(n[0]) > 0.9:
            kk = side_kind
        if n[1] < -0.9:
            continue                     # no bottom
        s.t.append((a, b, c, kk))


# ------------------------------------------------------------------------------------------------ bogies
def _wheel(s, z, r, sx, x_in, x_out, seg, tread=K("steel"), face=K("dkgrey"), inner_cap=False, yc=None):
    """Wheel: tread cylinder from |x| = x_in to x_out on side sx, outer face disc (inner disc optional); axle
    centre at height yc (default r: wheel on the rail)."""
    yc = r if yc is None else yc
    p0 = (sx * x_in, yc, z)
    p1 = (sx * x_out, yc, z)
    sp = mk.Soup()
    cyl_soup(sp, p0, p1, r, seg, tread, caps=True, cap_kind=face)
    for a, b, c, k in sp.t:
        n = M.face_normal(a, b, c)
        if k == face and n[0] * sx < 0 and not inner_cap:
            continue
        s.t.append((a, b, c, k))


def frame_profile(s, zc, sx, xa, xb, pts, kind=K("black")):
    """Side frame as a loft of 4-point sections along z: pts = [(dz, ybot, ytop), ...] relative to zc."""
    st = []
    hw = (xb - xa) * 0.5
    xc = sx * (xa + xb) * 0.5
    for dz, yb, yt in pts:
        st.append((zc + dz, [(hw, yb), (hw, yt), (-hw, yt), (-hw, yb)]))
    sp = mk.Soup()
    loft_closed(sp, st, kind)        # loft_closed orients faces about x = 0: build centred, then move
    s.merge(sp.translate(xc, 0.0, 0.0))


def bogie_det(s, zc, v, style="pass", motor=False, seg=12):
    """Detailed bogie (~420-560 tris). style: 'pass' (air springs, H frame), 'loco' (heavy frame, flexicoil
    springs, motors, brake blocks), 'freight' (Y25-style cast frame, no secondary), 'jacobs' (articulated: wider
    bolster, air springs)."""
    r = v.wheel_r
    wb = v.wb
    top = v.bogie_top
    a0, a1 = zc - wb * 0.5, zc + wb * 0.5
    xa, xb = 0.94, 1.06          # side frame x range (outside the wheels: outside-frame bogie)
    # wheels (tread 0.70 .. 0.84 from the centre: 1524 mm gauge)
    for az in (a0, a1):
        for sx in (1, -1):
            _wheel(s, az, r, sx, 0.70, 0.84, seg)
    # axle boxes: housing + round end cover, primary springs on top
    for az in (a0, a1):
        for sx in (1, -1):
            xo = sx * 1.10
            x0, x1 = sorted((sx * 0.88, xo))
            box_soup(s, x0, x1, r - 0.15, r + 0.12, az - 0.16, az + 0.16, K("dkgrey"),
                     skip=("-y", "-x" if sx > 0 else "+x"))
            _wheel(s, az, 0.11, sx, abs(xo), 1.16, 6, tread=K("steel"), face=K("steel"), yc=r)
            if style == "freight":
                for dz in (-0.1, 0.1):
                    cyl_soup(s, (sx * 1.0, r + 0.12, az + dz), (sx * 1.0, r + 0.34, az + dz), 0.075, 6, K("steel"),
                             caps=False)
            elif style == "loco":
                cyl_soup(s, (sx * 1.0, r + 0.12, az), (sx * 1.0, r + 0.36, az), 0.10, 6, K("steel"), caps=False)
            else:
                for dz in (-0.22, 0.22):
                    cyl_soup(s, (sx * 1.0, r + 0.0, az + dz), (sx * 1.0, r + 0.22, az + dz), 0.085, 6, K("steel"),
                             caps=False)
    # side frames
    hw = wb * 0.5
    if style == "freight":
        prof = [(-hw - 0.45, r + 0.18, r + 0.30), (-hw - 0.2, r + 0.10, r + 0.42), (-hw + 0.2, r + 0.10, r + 0.42),
                (-0.55, r - 0.15, r + 0.30), (0.55, r - 0.15, r + 0.30), (hw - 0.2, r + 0.10, r + 0.42),
                (hw + 0.2, r + 0.10, r + 0.42), (hw + 0.45, r + 0.18, r + 0.30)]
    elif style == "loco":
        prof = [(-hw - 0.55, r + 0.05, r + 0.30), (-hw - 0.25, r + 0.12, r + 0.48), (-hw + 0.25, r + 0.12, r + 0.48),
                (-0.7, r - 0.05, r + 0.36), (0.7, r - 0.05, r + 0.36), (hw - 0.25, r + 0.12, r + 0.48),
                (hw + 0.25, r + 0.12, r + 0.48), (hw + 0.55, r + 0.05, r + 0.30)]
    else:
        prof = [(-hw - 0.40, r + 0.16, r + 0.30), (-hw - 0.15, r + 0.13, r + 0.40), (-hw + 0.22, r + 0.13, r + 0.40),
                (-0.62, r - 0.06, r + 0.22), (0.62, r - 0.06, r + 0.22), (hw - 0.22, r + 0.13, r + 0.40),
                (hw + 0.15, r + 0.13, r + 0.40), (hw + 0.40, r + 0.16, r + 0.30)]
    for sx in (1, -1):
        frame_profile(s, zc, sx, xa, xb, prof)
    # transom (cross beam) + bolster
    box_soup(s, -0.94, 0.94, r - 0.02, r + 0.20, zc - 0.32, zc + 0.32, K("black"), skip=("-x", "+x"))
    # secondary suspension
    if style in ("pass", "jacobs"):
        for sx in (1, -1):
            cyl_soup(s, (sx * 1.0, r + 0.22, zc), (sx * 1.0, top - 0.02, zc), 0.27, 10, K("rubber"), caps=False,
                     r1=0.30)
            # vertical damper
            beam_soup(s, (sx * 1.13, r + 0.10, zc + 0.48), (sx * 1.13, top + 0.05, zc + 0.40), 0.07, 0.07,
                      K("dkgrey"), skip_ends=True)
    elif style == "loco":
        for sx in (1, -1):
            for dz in (-0.42, 0.42):
                cyl_soup(s, (sx * 1.0, r + 0.36, zc + dz), (sx * 1.0, top, zc + dz), 0.12, 8, K("steel"), caps=False)
            beam_soup(s, (sx * 1.14, r + 0.12, zc), (sx * 1.14, top + 0.05, zc + 0.1), 0.07, 0.07, K("dkgrey"),
                      skip_ends=True)
            # yaw damper along the frame
            beam_soup(s, (sx * 1.13, r + 0.40, zc - hw + 0.35), (sx * 1.13, r + 0.42, zc - 0.3), 0.07, 0.07,
                      K("dkgrey"), skip_ends=True)
    else:
        box_soup(s, -0.9, 0.9, r + 0.20, r + 0.42, zc - 0.22, zc + 0.22, K("dkgrey"), skip=("-y",))
    # brakes: blocks at the treads (loco / freight), disc callipers (passenger: small boxes inboard)
    if style == "freight":
        for az, dz in ((a0, 1), (a1, -1)):
            for sx in (1, -1):
                x0, x1 = sorted((sx * 0.72, sx * 0.86))
                zz = az + dz * (r + 0.05)
                box_soup(s, x0, x1, r - 0.18, r + 0.18, min(zz, zz + dz * 0.08), max(zz, zz + dz * 0.08),
                         K("black"), skip=("-y", "+y"))
    if motor or style == "loco":
        for az, dz in ((a0, 1), (a1, -1)):
            box_soup(s, -0.55, 0.55, r - 0.25, r + 0.25, min(az + dz * 0.15, az + dz * 0.8),
                     max(az + dz * 0.15, az + dz * 0.8), K("dkgrey"), skip=("+y",))


def bogie_mid(s, zc, v, seg=8):
    """Medium-LOD bogie (~120 tris): 4 wheels (outer faces), one frame bar + axle boxes per side."""
    r = v.wheel_r
    wb = v.wb
    for az in (zc - wb * 0.5, zc + wb * 0.5):
        for sx in (1, -1):
            _wheel(s, az, r, sx, 0.72, 0.84, seg)
            x0, x1 = sorted((sx * 0.88, sx * 1.12))
            box_soup(s, x0, x1, r - 0.14, r + 0.14, az - 0.16, az + 0.16, K("dkgrey"),
                     skip=("-y", "+y", "-x" if sx > 0 else "+x"))
    for sx in (1, -1):
        x0, x1 = sorted((sx * 0.94, sx * 1.06))
        box_soup(s, x0, x1, r + 0.12, r + 0.38, zc - wb * 0.5 - 0.42, zc + wb * 0.5 + 0.42, K("black"),
                 skip=("-y", "-x" if sx > 0 else "+x"))
        box_soup(s, x0, x1, r + 0.38, v.bogie_top, zc - 0.35, zc + 0.35, K("rubber"),
                 skip=("-y", "+y", "-x" if sx > 0 else "+x"))


# ------------------------------------------------------------------------------------------------ roof
def insulator(s, base, h=0.30, r=0.075, sheds=2, kind=K("white"), seg=5):
    """Post insulator standing on `base` (x, y, z): stacked frustums give the shed silhouette."""
    x, y, z = base
    n = max(1, sheds)
    dh = h / n
    for i in range(n):
        y0 = y + i * dh
        cyl_soup(s, (x, y0, z), (x, y0 + dh * 0.35, z), r * 0.55, seg, kind, caps=False, r1=r)
        cyl_soup(s, (x, y0 + dh * 0.35, z), (x, y0 + dh, z), r, seg, kind, caps=(i == n - 1), r1=r * 0.55)


def panto_det(s, z, ybase, raised=True, h_contact=6.0, facing=1, ins_h=0.30):
    """Single-arm pantograph (Schunk/Faiveley type, ~300 tris): base frame on 4 post insulators, lower arm with
    guide rod, upper arm as a narrow A-frame, collector head with two strips and bent horns, air-bellows drive.
    facing = +1: the knee points toward +Z."""
    stl, dk = K("steel"), K("dkgrey")
    yb = ybase + ins_h
    for dx in (-0.42, 0.42):
        for dz in (-0.62, 0.62):
            insulator(s, (dx, ybase, z + dz), ins_h, 0.075, 2)
    # base frame: two long tubes + two cross tubes
    for dx in (-0.42, 0.42):
        beam_soup(s, (dx, yb + 0.04, z - 0.75), (dx, yb + 0.04, z + 0.75), 0.08, 0.08, dk)
    for dz in (-0.62, 0.62):
        beam_soup(s, (-0.42, yb + 0.04, z + dz), (0.42, yb + 0.04, z + dz), 0.07, 0.07, dk, skip_ends=True)
    hinge = (0.0, yb + 0.12, z - facing * 0.55)
    if raised:
        top = h_contact
        knee = (0.0, yb + (top - yb) * 0.42, z + facing * 1.25)
    else:
        top = yb + 0.42
        knee = (0.0, yb + 0.20, z + facing * 1.40)
    head = (0.0, top - 0.10, z)
    beam_soup(s, hinge, knee, 0.11, 0.09, stl)
    # guide (coupling) rod below the lower arm
    g0 = (0.0, yb + 0.08, z - facing * 0.25)
    beam_soup(s, g0, M.vlerp(hinge, knee, 0.92), 0.035, 0.035, stl, skip_ends=True)
    # upper arm: two tubes from the knee to the head ends
    for dx in (-0.30, 0.30):
        beam_soup(s, (dx * 0.25, knee[1], knee[2]), (dx, head[1], head[2]), 0.045, 0.045, stl, skip_ends=True)
    # head frame + strips + horns
    beam_soup(s, (-0.62, top - 0.10, z), (0.62, top - 0.10, z), 0.04, 0.04, stl, skip_ends=True)
    for dz in (-0.17, 0.17):
        box_soup(s, -0.62, 0.62, top - 0.05, top, z + dz - 0.035, z + dz + 0.035, K("black"), skip=("-y",))
        beam_soup(s, (0.0, top - 0.10, z), (0.0, top - 0.05, z + dz), 0.035, 0.035, stl, skip_ends=True)
    for sx in (1, -1):
        beam_soup(s, (sx * 0.60, top - 0.03, z - 0.17), (sx * 0.60, top - 0.03, z + 0.17), 0.035, 0.035, stl,
                  skip_ends=True)
        beam_soup(s, (sx * 0.60, top - 0.03, z), (sx * 0.86, top - 0.12, z), 0.04, 0.04, stl, skip_ends=True)
        beam_soup(s, (sx * 0.86, top - 0.12, z), (sx * 0.96, top - 0.30, z), 0.04, 0.04, stl, skip_ends=True)
    # drive: air bellows + damper
    box_soup(s, -0.16, 0.16, yb + 0.02, yb + 0.22, z - facing * 0.35 - 0.18, z - facing * 0.35 + 0.18, K("rubber"),
             skip=("-y",))
    beam_soup(s, (0.12, yb + 0.12, z - facing * 0.15), M.vadd(M.vlerp(hinge, knee, 0.45), (0.12, 0, 0)), 0.04, 0.04,
              dk, skip_ends=True)


def panto_mid(s, z, ybase, raised=True, h_contact=6.0, facing=1):
    """Medium-LOD pantograph (~44 tris): base box, two arms, head bar."""
    stl = K("steel")
    yb = ybase + 0.28
    box_soup(s, -0.45, 0.45, ybase, yb, z - 0.7, z + 0.7, K("dkgrey"), skip=("-y",))
    hinge = (0.0, yb + 0.05, z - facing * 0.55)
    top = h_contact if raised else yb + 0.4
    knee = (0.0, yb + (top - yb) * 0.42, z + facing * 1.25) if raised else (0.0, yb + 0.18, z + facing * 1.4)
    beam_soup(s, hinge, knee, 0.10, 0.09, stl, skip_ends=True)
    beam_soup(s, knee, (0.0, top - 0.08, z), 0.07, 0.07, stl, skip_ends=True)
    box_soup(s, -0.85, 0.85, top - 0.06, top, z - 0.2, z + 0.2, stl, skip=("-y",))


def breaker(s, z, yr, along=True):
    """Main circuit breaker / earthing switch group on the roof: insulators + box + arm."""
    insulator(s, (0.0, yr, z - 0.3), 0.32, 0.08, 2)
    insulator(s, (0.0, yr, z + 0.3), 0.32, 0.08, 2)
    box_soup(s, -0.18, 0.18, yr + 0.32, yr + 0.50, z - 0.45, z + 0.45, K("grey"), skip=("-y",))
    cyl_soup(s, (0.0, yr + 0.50, z + 0.2), (0.0, yr + 0.75, z + 0.2), 0.07, 6, K("white"), caps=True)


def hv_cable(s, pts, r=0.04, kind=K("steel")):
    for a, b in zip(pts[:-1], pts[1:]):
        beam_soup(s, a, b, r * 2, r * 2, kind, skip_ends=True)


def roof_unit(s, zc, ln, w, h, yr, louvre=True, fans=0, kind=K("grey")):
    """Roof AC / equipment unit: chamfered box, louvred sides, optional fan grilles on top."""
    hw = w * 0.5
    z0, z1 = zc - ln * 0.5, zc + ln * 0.5
    cbox(s, hw, yr - 0.08, yr + h, z0, z1, min(0.12, h * 0.4), kind,
         side_kind=None, top_kind=None)
    if louvre:
        for sx in (1, -1):
            x = sx * (hw + 0.005)
            a, b = z0 + 0.15, z1 - 0.15
            y0, y1 = yr + 0.02, yr + h - 0.14
            kk = ("sub", "det_louvre", "z", a, b, "y", y1, y0) if sx > 0 else ("sub", "det_louvre", "z", b, a, "y",
                                                                                y1, y0)
            s.quad_out((x, y0, a), (x, y1, a), (x, y1, b), (x, y0, b), kk, (sx, 0, 0))
    for i in range(fans):
        fz = z0 + ln * (i + 0.5) / fans
        fr = min(hw - 0.15, ln / fans * 0.4)
        y = yr + h + 0.005
        kk = ("sub", "det_fan", "x", -fr, fr, "z", fz + fr, fz - fr)
        s.quad_out((-fr, y, fz - fr), (-fr, y, fz + fr), (fr, y, fz + fr), (fr, y, fz - fr), kk, (0, 1, 0))


def hatch(s, zc, ln, w, yr, h=0.05):
    box_soup(s, -w * 0.5, w * 0.5, yr - 0.03, yr + h, zc - ln * 0.5, zc + ln * 0.5, K("grey"), skip=("-y",))


# ------------------------------------------------------------------------------------------------ underframe
def under_boxes(s, boxes, yfloor):
    """boxes = [(z0, z1, depth, half width, swatch)]: equipment hung under the floor (no top face)."""
    for z0, z1, d, hw, col in boxes:
        box_soup(s, -hw, hw, yfloor - d, yfloor + 0.02, z0, z1, K(col), skip=("+y",))


def air_tank(s, z0, z1, x, y, r=0.22, seg=8):
    cyl_soup(s, (x, y, z0), (x, y, z1), r, seg, K("dkgrey"), caps=True)


def skirt(s, z0, z1, y0, y1, hw, kind=("body",)):
    """Side valance (a thin plate on both sides) - uses the body kind so it takes the side painting."""
    for sx in (1, -1):
        x = sx * hw
        s.quad_out((x, y0, z0), (x, y1, z0), (x, y1, z1), (x, y0, z1), kind, (sx, 0, 0))


# ------------------------------------------------------------------------------------------------ ends
def buffers_det(s, z, sign, y=1.06, beam_w=1.35, hoses=True, hook=True, beam=True, beam_kind=K("black")):
    """Side buffers (housing, plunger, round head), buffer beam, screw coupler hook + link, brake hoses."""
    for sx in (-0.875, 0.875):
        cyl_soup(s, (sx, y, z - sign * 0.62), (sx, y, z - sign * 0.30), 0.15, 8, K("black"), caps=False, phase=0.5)
        cyl_soup(s, (sx, y, z - sign * 0.30), (sx, y, z - sign * 0.06), 0.10, 8, K("steel"), caps=False, phase=0.5)
        sp = mk.Soup()
        cyl_soup(sp, (sx, y, z - sign * 0.06), (sx, y, z), 0.21, 10, K("steel"), caps=True, cap_kind=K("steel"))
        for a, b, c, k in sp.t:
            n = M.face_normal(a, b, c)
            if n[2] * sign < -0.9:
                continue
            s.t.append((a, b, c, k))
    if beam:
        zb0, zb1 = sorted((z - sign * 0.66, z - sign * 0.54))
        box_soup(s, -beam_w, beam_w, y - 0.30, y + 0.30, zb0, zb1, beam_kind, skip=())
    if hook:
        zh0, zh1 = sorted((z - sign * 0.55, z - sign * 0.05))
        box_soup(s, -0.07, 0.07, y - 0.10, y + 0.06, zh0, zh1, K("black"), skip=("-y",))
        # hanging screw-coupler link
        beam_soup(s, (0.0, y - 0.02, z - sign * 0.1), (0.0, y - 0.38, z + sign * 0.02), 0.09, 0.05, K("dkgrey"),
                  skip_ends=True)
    if hoses:
        for sx in (-0.38, 0.38):
            beam_soup(s, (sx, y - 0.20, z - sign * 0.56), (sx, y - 0.10, z - sign * 0.20), 0.05, 0.05, K("rubber"),
                      skip_ends=True)
            beam_soup(s, (sx, y - 0.10, z - sign * 0.20), (sx * 1.1, y - 0.45, z - sign * 0.05), 0.05, 0.05,
                      K("rubber"), skip_ends=True)


def buffers_mid(s, z, sign, y=1.06):
    """Medium LOD: buffer heads as short 6-sided cylinders + beam front face."""
    for sx in (-0.875, 0.875):
        cyl_soup(s, (sx, y, z - sign * 0.55), (sx, y, z), 0.17, 6, K("steel"), caps=True)
    zb0, zb1 = sorted((z - sign * 0.62, z - sign * 0.54))
    box_soup(s, -1.35, 1.35, y - 0.28, y + 0.28, zb0, zb1, K("black"), skip=("-y", "+y"))


def scharfenberg(s, z, sign, y=1.06, cover=False):
    """Automatic coupler: shank, head box, face plate, guide cone (EMU cab ends)."""
    zs0, zs1 = sorted((z - sign * 1.0, z - sign * 0.30))
    box_soup(s, -0.08, 0.08, y - 0.08, y + 0.08, zs0, zs1, K("dkgrey"), skip=())
    zh0, zh1 = sorted((z - sign * 0.30, z - sign * 0.04))
    box_soup(s, -0.20, 0.20, y - 0.17, y + 0.17, zh0, zh1, K("dkgrey"), skip=())
    zf0, zf1 = sorted((z - sign * 0.04, z))
    box_soup(s, -0.23, 0.23, y - 0.20, y + 0.20, zf0, zf1, K("black"), skip=())
    cyl_soup(s, (0.09, y + 0.05, z), (0.09, y + 0.05, z + sign * 0.07), 0.05, 6, K("steel"), caps=True, r1=0.02)


def bellows(s, z, sign, y0, y1, hw, depth, frame=True):
    """Gangway bellows: folded rubber box (fold texture) + end frame."""
    za, zb = sorted((z, z + sign * depth))
    tbox(s, -hw, hw, y0, y1, za, zb, {"+x": "det_bellows", "-x": "det_bellows", "+y": "det_bellows"},
         default=K("rubber"), skip=("-y", "+z" if sign < 0 else "-z"))
    if frame:
        zf0, zf1 = sorted((z + sign * depth, z + sign * (depth + 0.04)))
        hw2 = hw + 0.05
        for (x0, x1, a, b) in ((-hw2, hw2, y1, y1 + 0.06), (-hw2, -hw, y0, y1), (hw, hw2, y0, y1)):
            box_soup(s, x0, x1, a, b, zf0, zf1, K("dkgrey"), skip=())


def step(s, zc, w, y, hw, depth=0.22, both=True):
    """Boarding step under a door on both sides."""
    for sx in ((1, -1) if both else (1,)):
        x0, x1 = sorted((sx * (hw + 0.02), sx * (hw - depth)))
        box_soup(s, x0, x1, y - 0.05, y, zc - w * 0.5, zc + w * 0.5, K("dkgrey"), skip=("-y",))


def handrail(s, x, y0, y1, z, off=0.06, kind=K("steel")):
    """Vertical grab rail standing off the body side by `off` (x = body surface, sign = side)."""
    sx = 1 if x > 0 else -1
    xr = x + sx * off
    beam_soup(s, (xr, y0, z), (xr, y1, z), 0.035, 0.035, kind, skip_ends=True)


def plough_det(s, zf, sg, hw, y0, y1, tip, kind=K("black")):
    """V snow plough with thickness and a lower rubber/steel blade (sg = +1 front)."""
    t = 0.06
    for side in (1, -1):
        a = (side * hw, y0, zf + sg * 0.02)
        b = (side * hw, y1, zf - sg * 0.02)
        c = (0.0, y1, zf + sg * tip * 0.6)
        d = (0.0, y0, zf + sg * tip)
        s.quad_out(a, b, c, d, kind, (side * 0.3, 0.2, sg))
        # top lip
        a2 = (side * hw, y1, zf - sg * 0.02 - sg * t)
        c2 = (0.0, y1, zf + sg * tip * 0.6 - sg * t)
        s.quad_out(b, a2, c2, c, kind, (0, 1, 0))
        # blade
        e = (side * hw, y0 - 0.05, zf + sg * 0.04)
        f = (0.0, y0 - 0.05, zf + sg * (tip + 0.03))
        s.quad_out(e, a, d, f, K("steel"), (side * 0.3, -0.2, sg))


def horn(s, x, y, z, sign):
    cyl_soup(s, (x, y, z - sign * 0.18), (x, y, z), 0.035, 6, K("dkgrey"), caps=False, r1=0.07)


def wiper(s, p0, p1):
    beam_soup(s, p0, p1, 0.03, 0.02, K("black"), skip_ends=True)
