"""gen_freight.py - freight stock for later (A3): Sr3 (Vectron), Dr16 (diesel hood unit, A6: dr16.py), wagons: covered (box), tank, log
(stake wagon with timber), open (gondola). Same conventions as gen_trains (art/MODELS.md)."""
import math
import mk
import rs
import rsd as D
from mk import M, C, section, box_soup, cyl_soup, beam_soup, loft_closed
from rs import Vehicle, SidePainter
import gen_trains as T

GREEN, GREEN_DK = C["vr_green"], C["vr_green_dk"]
RED = C["vr_red"]
BROWN = C["brown"]


# ================================================================================================ Sr3 Vectron
SR3_NOSE = 2.0


def sr3_vehicle():
    L, W, Hs = 19.05, 3.0, 4.35
    v = Vehicle("sr3", "sr3", L, W, Hs, front_cab=True, rear_cab=True, livery=GREEN)
    v.bogies = [L * 0.5 - 4.95, L * 0.5 + 4.95]
    v.wb = 3.0
    v.wheel_r = 0.625
    v.bogie_len = 4.2
    v.bogie_top = 1.1
    v.nz = 0.42
    e0 = 0.6
    yb, ys, yr = 1.1, 3.68, 4.25
    # Vectron cab: vertical lower front, windscreen leaning back ~18 deg, chamfered roof edge, flat-ish corners
    Tn = T.B.mono([(0.60, 2.32), (0.62, 2.46), (0.70, 2.70), (0.82, 3.05), (0.95, 3.42), (1.10, 3.72), (1.30, 3.98),
                   (1.6, 4.17), (2.0, yr)])
    Bn = T.B.mono([(0.60, 0.98), (0.9, 1.05), (1.2, yb)])
    Pn = T.B.mono([(0.60, 2.72), (0.64, 2.86), (0.75, 2.95), (0.95, 3.0)])

    def shape(z):
        d = min(z, L - z)
        if d < SR3_NOSE:
            t = Tn(d)
            b = Bn(d)
            w = Pn(d)
            hs = min(yr - ys, 0.42 * (t - b))
            k = T.smoothstep(1.8, 0.7, d)
            return dict(w=w, yb=b, ys=t - hs, yr=t, sh=0.5 + (0.30 * w - 0.5) * k, wt=w - 0.08, wb=w - 0.04,
                        low=b + 0.2, crown=0.03 * (1 - k), nsh=4)
        return dict(w=W, yb=yb, ys=ys, yr=yr, sh=0.5, wt=W - 0.08, wb=W - 0.04, low=yb + 0.2, crown=0.03, nsh=4)
    nose_lo = [0.6, 1.0]
    nose_mid = [0.6, 0.66, 0.82, 1.05, 1.4, 2.0]
    nose_det = [0.6, 0.62, 0.66, 0.74, 0.86, 1.0, 1.16, 1.36, 1.62, 2.0]
    both = lambda ds: [d for d in ds] + [L - d for d in ds]    # noqa: E731
    T.B.fill(v, shape, both(nose_lo) + [L * 0.5], both(nose_mid) + [L * 0.5], both(nose_det) + [L * 0.5])

    def gtop(d):
        return 1.85 + (2.08 - 1.85) * T.smoothstep(1.7, 0.75, d) + 0.75 * T.smoothstep(2.4, 0.9, d) * 0.0

    def col(x, y, d):
        if d > SR3_NOSE:
            return None
        if y > 4.0 and d > 1.3:
            return C["grey"]
        md = 1.02 + max(0.0, y - 3.3) * 0.5
        if 2.36 <= y <= 3.56 and d <= md:
            if 2.46 <= y <= 3.46 and d <= md - 0.06:
                if abs(x) < 0.03 and d < 1.0:
                    return C["black"]
                t = (y - 2.46) / 1.0
                return mk.mix((30, 40, 50), (94, 114, 130), t * t)
            return C["black"]
        if y < 1.05:
            return C["under"]
        g = gtop(d)
        if y < g:
            return GREEN
        if y < g + 0.05:
            return GREEN_DK
        if y > 3.75 and d > 1.2:
            return mk.shade(C["white"], 0.9)
        return C["white"]
    v.nose = dict(len=SR3_NOSE, sec=lambda z: T.B.sec(shape(z), "det"), col=col, rear=True)

    def paint_side(cv):
        cv.rect(0, 0, L, Hs, C["white"])
        cv.poly([(0, 1.05), (0, 2.6), (2.2, 1.85), (L - 2.2, 1.85), (L, 2.6), (L, 1.05)], GREEN)
        cv.line([(0, 2.62), (2.2, 1.88), (L - 2.2, 1.88), (L, 2.62)], GREEN_DK, 0.05)
        cv.rect(0, 0, L, 1.05, C["under"])
        for z0 in (4.2, L - 4.2 - 3.4):
            cv.rect(z0 - 0.04, 2.31, z0 + 3.44, 3.39, mk.shade(C["white"], 0.75))
            cv.rect(z0, 2.35, z0 + 3.4, 3.35, (150, 154, 158))
            for k in range(20):
                yy = 2.38 + k * 0.048
                cv.rect(z0 + 0.04, yy, z0 + 3.36, yy + 0.022, (84, 88, 92))
        B_ = T.B
        B_.window(cv, L * 0.5 - 0.4, 2.6, L * 0.5 + 0.4, 3.2, r=0.06, seats=False)
        B_.joints(cv, [4.05, 7.75, L * 0.5 - 0.7, L * 0.5 + 0.7, L - 7.75, L - 4.05], 1.05, 3.7,
                  mk.shade(C["white"], 0.8))
        cv.rect(0, 3.75, L, Hs, mk.shade(C["white"], 0.9))
        cv.rect(0, 4.0, L, Hs, C["grey"])
        cv.noise(3, 81)

    def side_over(cv):
        for a, sgn in ((0.0, 1), (L, -1)):
            z0, z1 = sorted((a + sgn * 1.15, a + sgn * 1.95))
            cv.rrect(z0 - 0.05, 2.50, z1 + 0.05, 3.40, 0.08, C["black"])
            cv.glass(z0, 2.55, z1, 3.35, r=0.06, tint=(40, 50, 60))
            d0, d1 = sorted((a + sgn * 2.1, a + sgn * 2.85))
            T.B.cab_door(cv, d0, d1, 1.25, 3.4, C["white"])
    v.paint_side, v.side_over = paint_side, side_over
    v.paint_front = lambda cv: cv.rect(0, 0, W, Hs, C["white"])

    def front_over(cv):
        cx = W * 0.5
        for sx in (1, -1):
            u = cx - sx * (W * 0.5 - 0.42)
            cv.rrect(u - 0.30, 1.55, u + 0.30, 1.82, 0.05, C["black"])
            cv.rrect(u - sx * 0.10 - 0.10, 1.60, u - sx * 0.10 + 0.10, 1.77, 0.03, C["lamp"])
            cv.ellipse(u + sx * 0.13, 1.685, 0.055, 0.055, C["lamp_red"])
        cv.rrect(cx - 0.2, 3.63, cx + 0.2, 3.77, 0.05, C["black"])
        cv.ellipse(cx, 3.70, 0.055, 0.055, C["lamp"])
        for sx in (-1, 1):
            cv.line([(cx + sx * 0.1, 2.52), (cx + sx * 0.85, 2.58)], C["black"], 0.025)
    v.front_over = front_over
    lx = W * 0.5 - 0.42
    T.nose_lamp_tags(v, lx + 0.10, lx - 0.11, 1.685, 3.70, "f")
    T.nose_lamp_tags(v, lx + 0.10, lx - 0.11, 1.685, 3.70, "r")
    v.tags.append(("panto", (0.0, 6.0, L * 0.5 - 4.3), (0, 1, 0)))

    def extras_lo(v_, s):
        rs.panto(s, L * 0.5 - 4.3, yr, raised=True, hi=False, facing=1)
        rs.panto(s, L * 0.5 + 4.3, yr, raised=False, hi=False, facing=-1)
        box_soup(s, -1.2, 1.2, 0.4, yb, L * 0.5 - 2.4, L * 0.5 + 2.4, ("sw", "black"), skip=("+y",))

    def extras_hi(v_, s):
        D.panto_mid(s, L * 0.5 - 4.3, yr, raised=True, facing=1)
        D.panto_mid(s, L * 0.5 + 4.3, yr, raised=False, facing=-1)
        box_soup(s, -0.9, 0.9, yr - 0.05, yr + 0.22, L * 0.5 - 1.8, L * 0.5 + 1.8, ("sw", "grey"), skip=("-y",))
        box_soup(s, -1.2, 1.2, 0.4, yb, L * 0.5 - 2.4, L * 0.5 + 2.4, ("sw", "black"), skip=("+y",))
        for zf, sg in ((e0, -1), (L - e0, 1)):
            rs.plough(s, zf, sg, 1.25, 0.14, 0.75, 0.25)
        D.buffers_mid(s, 0.0, -1)
        D.buffers_mid(s, L, 1)

    def extras_det(v_, s):
        for zc in v_.bogies:
            D.bogie_det(s, zc, v_, "loco")
        D.panto_det(s, L * 0.5 - 4.3, yr, raised=True, facing=1)
        D.panto_det(s, L * 0.5 + 4.3, yr, raised=False, facing=-1)
        D.roof_unit(s, L * 0.5, 3.4, 1.8, 0.22, yr, louvre=True, fans=0)
        D.breaker(s, L * 0.5 - 2.4, yr)
        D.hv_cable(s, [(0.0, yr + 0.42, L * 0.5 - 3.7), (0.0, yr + 0.42, L * 0.5 - 2.75)])
        D.hv_cable(s, [(0.0, yr + 0.42, L * 0.5 + 3.7), (0.0, yr + 0.42, L * 0.5 + 1.9)])
        D.insulator(s, (0.0, yr, L * 0.5 + 2.5), 0.3, 0.07)
        D.under_boxes(s, [(L * 0.5 - 2.4, L * 0.5 + 2.4, 0.70, 0.95, "black")], yb)
        for sx in (1, -1):
            D.air_tank(s, L * 0.5 - 2.3, L * 0.5 + 0.2, sx * 1.2, 0.66, 0.19)
        for zf, sg in ((e0, -1), (L - e0, 1)):
            D.plough_det(s, zf + sg * 0.03, sg, 1.25, 0.14, 0.98, 0.25, kind=("sw", "dkgrey"))
            D.horn(s, 0.35, yr - 0.03, zf - sg * 1.6, sg)
        D.buffers_det(s, 0.0, -1, beam=False)
        D.buffers_det(s, L, 1, beam=False)
        for a, sgn in ((0.0, 1), (L, -1)):
            for sx in (1, -1):
                D.handrail(s, sx * W * 0.5, 1.3, 3.1, a + sgn * 2.04)
                D.handrail(s, sx * W * 0.5, 1.3, 3.1, a + sgn * 2.91)
            D.step(s, a + sgn * 2.47, 0.6, 0.80, W * 0.5 - 0.02, 0.2)
            D.step(s, a + sgn * 2.47, 0.6, 0.45, W * 0.5 - 0.02, 0.2)

    v.extras_lo, v.extras_hi, v.extras_det = extras_lo, extras_hi, extras_det
    v.notes = "electric loco (Siemens Vectron), cabs both ends"
    return v


# ================================================================================================ Dr16
# A6: the Dr16 is a hood unit with one off-centre cab, built in dr16.py (own atlas layout and LODs)
from dr16 import dr16_vehicle  # noqa: E402


# ================================================================================================ wagons
def wagon_base(name, L, W, Hs, livery, bogie_off):
    v = Vehicle(name, name, L, W, Hs, livery=livery)
    v.bogies = [bogie_off, L - bogie_off]
    v.wb = 1.8
    v.wheel_r = 0.46
    v.bogie_len = 2.7
    v.bogie_top = 0.95
    return v


def frame_stations(L, e0, y0, y1, w):
    return [(z, [(w * 0.5, y0), (w * 0.5, y1), (-w * 0.5, y1), (-w * 0.5, y0)]) for z in (e0, L * 0.5, L - e0)]


_DET = [False]


def wagon_extras_hi(v, s, e0):
    """Ends + running gear: LOD1 = medium buffers (the bogies come from rs); LOD0 (A5) = detailed bogies, buffers
    with hooks and hoses, sole bars, brake cylinder + reservoir, shunter steps and grab rails, extra per-wagon
    details (v.det_more)."""
    if not _DET[0]:
        D.buffers_mid(s, 0.0, -1)
        D.buffers_mid(s, v.L, 1)
        return
    L = v.L
    for zc in v.bogies:
        D.bogie_det(s, zc, v, "freight")
    D.buffers_det(s, 0.0, -1, beam_w=1.40)
    D.buffers_det(s, L, 1, beam_w=1.40)
    yf = getattr(v, "frame_y", 1.0)
    for sx in (1, -1):
        x0, x1 = sorted((sx * 1.30, sx * 1.42))
        box_soup(s, x0, x1, yf - 0.30, yf, 0.45, L - 0.45, ("sw", "black"), skip=("-x" if sx > 0 else "+x",))
    D.air_tank(s, L * 0.5 - 1.5, L * 0.5 - 0.3, 0.45, yf - 0.40, 0.18)
    cyl_soup(s, (-0.4, yf - 0.40, L * 0.5 + 0.3), (-0.4, yf - 0.40, L * 0.5 + 0.9), 0.17, 8, ("sw", "dkgrey"))
    for zc in (0.75, L - 0.75):
        for sx in (1, -1):
            D.handrail(s, sx * 1.42, yf - 0.25, yf + 0.75, zc + (0.32 if zc < L * 0.5 else -0.32), off=0.05)
        D.step(s, zc, 0.45, yf - 0.62, 1.42, 0.18, both=True)
    if getattr(v, "det_more", None):
        v.det_more(v, s)


def wagon_det(fn):
    def det(v_, s):
        _DET[0] = True
        try:
            fn(v_, s)
        finally:
            _DET[0] = False
    return det


def wagon_box():
    L, W, Hs = 17.6, 3.1, 4.3
    v = wagon_base("wagon_box", L, W, Hs, BROWN, 2.6)
    e0 = 0.6
    yb, ys, yr = 1.15, 3.85, 4.25

    def shape(z):
        return (W, yb, ys, yr)
    T.body_stations(v, [e0, L * 0.5, L - e0], [e0, e0 + 0.12, L * 0.5, L - e0 - 0.12, L - e0], shape, 0.9)

    def paint_side(cv):
        cv.rect(0, 0, L, Hs, BROWN)
        cv.rect(0, 0, L, 1.18, C["under"])
        # vertical ribs
        for i in range(25):
            z = e0 + 0.3 + i * (L - 2 * e0 - 0.6) / 24.0
            cv.rect(z - 0.04, 1.2, z + 0.04, 3.85, mk.shade(BROWN, 0.75))
        # sliding wall sections (4) with handle bars
        for k in range(4):
            z0 = e0 + 0.1 + k * (L - 2 * e0 - 0.2) / 4.0
            cv.frame(z0, 1.2, z0 + (L - 2 * e0 - 0.2) / 4.0, 3.82, mk.shade(BROWN, 0.6), 0.03)
            cv.rect(z0 + 0.3, 2.2, z0 + 0.36, 2.9, C["grey_lt"])
        # white lettering blocks
        cv.rect(1.4, 2.95, 3.4, 3.35, (220, 220, 214))
        cv.rect(1.4, 2.6, 2.8, 2.8, (220, 220, 214))
        cv.rect(L - 3.0, 1.45, L - 1.4, 1.75, (220, 220, 214))
        cv.rect(0, 3.88, L, Hs, mk.shade(C["roof"], 0.9))
        cv.noise(6, 101)

    def paint_end(cv):
        cv.rect(0, 0, W, Hs, mk.shade(BROWN, 0.9))
        cv.rect(0, 0, W, 1.18, C["under"])
        for i in range(5):
            x = 0.3 + i * (W - 0.6) / 4.0
            cv.rect(x - 0.04, 1.2, x + 0.04, 3.85, mk.shade(BROWN, 0.7))
        cv.rect(0, 3.9, W, Hs, C["roof"])
        cv.noise(6, 102)
    v.paint_side, v.paint_end = paint_side, paint_end
    v.extras_hi = lambda v_, s: wagon_extras_hi(v_, s, e0)
    v.extras_det = wagon_det(v.extras_hi)
    v.frame_y = yb

    def det_more(v_, s):
        # roof ribs + end ladders
        for i in range(9):
            z = e0 + 0.6 + i * (L - 2 * e0 - 1.2) / 8.0
            box_soup(s, -0.62, 0.62, yr - 0.01, yr + 0.03, z - 0.04, z + 0.04, ("sw", "grey"), skip=("-y",))
        for zc, sg in ((e0, -1), (L - e0, 1)):
            for x in (0.95, 1.30):
                beam_soup(s, (x, yb, zc + sg * 0.06), (x, ys, zc + sg * 0.06), 0.035, 0.035, ("sw", "dkgrey"),
                          skip_ends=True)
            for k in range(6):
                y = yb + 0.3 + k * (ys - yb - 0.5) / 5.0
                beam_soup(s, (0.95, y, zc + sg * 0.06), (1.30, y, zc + sg * 0.06), 0.03, 0.03, ("sw", "dkgrey"),
                          skip_ends=True)
    v.det_more = det_more
    v.notes = "covered bogie wagon (sliding walls), VR freight brown"
    return v


def wagon_tank():
    L, W, Hs = 14.5, 3.0, 4.25
    v = wagon_base("wagon_tank", L, W, Hs, C["tank"], 2.3)
    e0 = 0.6
    r, cy = 1.45, 2.7
    v.roof_w = 2.9
    v.roof_ny = 0.93

    def ring(z, rr, n):
        return [(rr * math.cos(2 * math.pi * k / n), cy + rr * math.sin(2 * math.pi * k / n)) for k in range(n)]
    for zs, n, out in (([0.95, 1.25, L * 0.5, L - 1.25, L - 0.95], 8, v.stations_lo),
                       ([0.8, 0.95, 1.15, 1.35, L * 0.5, L - 1.35, L - 1.15, L - 0.95, L - 0.8], 16, v.stations_hi),
                       ([0.8, 0.86, 0.95, 1.06, 1.2, 1.35, 3.0, 3.1, L * 0.5, L - 3.1, L - 3.0, L - 1.35, L - 1.2,
                         L - 1.06, L - 0.95, L - 0.86, L - 0.8], 24, v.stations_det)):
        for z in zs:
            d = min(z - 0.8, L - 0.8 - z)
            rr = r if d >= 0.55 else r * (0.55 + 0.45 * math.sqrt(max(0.0, d / 0.55)))
            if n == 8 and d < 0.3:
                rr = r * 0.8
            if n == 24 and abs(z - 3.05) < 0.1 or n == 24 and abs(z - (L - 3.05)) < 0.1:
                rr = r + 0.03          # tank bands
            out.append((z, ring(z, rr, n)))

    def paint_side(cv):
        cv.rect(0, 0, L, Hs, C["tank"])
        cv.rect(0, 0, L, 1.2, C["under"])
        cv.rect(0, cy - 0.06, L, cy + 0.02, mk.shade(C["tank"], 1.3))
        cv.rect(0, cy - r * 0.6, L, cy - r * 0.6 + 0.05, mk.shade(C["tank"], 0.7))
        # orange hazard plate + white text block + tank bands
        cv.rect(L * 0.5 - 0.3, 1.55, L * 0.5 + 0.3, 1.95, C["orange"])
        cv.frame(L * 0.5 - 0.3, 1.55, L * 0.5 + 0.3, 1.95, C["black"], 0.02)
        cv.line([(L * 0.5 - 0.3, 1.75), (L * 0.5 + 0.3, 1.75)], C["black"], 0.02)
        cv.rect(2.0, 2.9, 4.2, 3.3, (210, 210, 204))
        for z in (3.0, L - 3.0):
            cv.rect(z - 0.05, 1.2, z + 0.05, 4.2, mk.shade(C["tank"], 0.75))
        cv.noise(5, 111)

    def paint_end(cv):
        cv.rect(0, 0, W, Hs, (90, 90, 96))
        cv.ellipse(W * 0.5, cy, r, r, C["tank"])
        cv.ellipse(W * 0.5, cy, r * 0.7, r * 0.7, mk.shade(C["tank"], 1.15))
        cv.rect(0, 0, W, 1.25, C["under"])
        cv.noise(5, 112)

    def paint_roof(cv):
        cv.rect(0, 0, cv.wm, cv.hm, mk.shade(C["tank"], 1.25))
        cv.noise(5, 113)
    v.paint_side, v.paint_end, v.paint_roof = paint_side, paint_end, paint_roof

    def frame(s):
        box_soup(s, -1.35, 1.35, 0.95, 1.25, 0.6, L - 0.6, ("sw", "black"))
        for z in (L * 0.5 - 2.6, L * 0.5 + 2.6):
            box_soup(s, -1.1, 1.1, 1.25, cy - 0.9, z - 0.25, z + 0.25, ("sw", "black"), skip=("-y",))

    def extras_lo(v_, s):
        box_soup(s, -1.35, 1.35, 0.95, 1.25, 0.6, L - 0.6, ("sw", "black"), skip=("+y",))

    def extras_hi(v_, s):
        frame(s)
        cyl_soup(s, (0.0, cy + r - 0.05, L * 0.5), (0.0, cy + r + 0.30, L * 0.5), 0.35, 10, ("sw", "dkgrey"))
        if not _DET[0]:
            box_soup(s, -0.4, 0.4, cy + r - 0.03, cy + r + 0.02, 1.5, L - 1.5, ("sw", "steel"), skip=("-y",))
            beam_soup(s, (1.45, 1.3, L * 0.5 + 0.6), (0.4, cy + r + 0.05, L * 0.5 + 0.6), 0.05, 0.4, ("sw", "steel"))
        wagon_extras_hi(v_, s, e0)
    v.extras_lo, v.extras_hi = extras_lo, extras_hi
    v.extras_det = wagon_det(extras_hi)
    v.frame_y = 1.25

    def det_more(v_, s):
        top = cy + r
        # dome lid, walkway (tread plate) with railings, side ladders, end platforms
        cyl_soup(s, (0.0, top + 0.30, L * 0.5), (0.0, top + 0.36, L * 0.5), 0.40, 10, ("sw", "steel"))
        y = top + 0.02
        z0, z1 = L * 0.5 - 1.2, L * 0.5 + 1.2
        s.quad_out((-0.55, y, z0), (-0.55, y, z1), (0.55, y, z1), (0.55, y, z0),
                   ("sub", "det_tread", "x", -0.55, 0.55, "z", z1, z0), (0, 1, 0))
        for sx in (1, -1):
            beam_soup(s, (sx * 0.55, y + 0.9, z0), (sx * 0.55, y + 0.9, z1), 0.04, 0.04, ("sw", "steel"),
                      skip_ends=True)
            for zz in (z0, L * 0.5, z1):
                beam_soup(s, (sx * 0.55, y, zz), (sx * 0.55, y + 0.9, zz), 0.035, 0.035, ("sw", "steel"),
                          skip_ends=True)
            # ladder from the frame up the tank side
            for dz in (-0.22, 0.22):
                beam_soup(s, (sx * 1.48, 1.3, L * 0.5 + dz), (sx * 0.62, top + 0.02, L * 0.5 + dz), 0.035, 0.035,
                          ("sw", "steel"), skip_ends=True)
        for zc, sg in ((0.6, 1), (L - 0.6, -1)):
            box_soup(s, -1.3, 1.3, 1.25, 1.29, min(zc, zc + sg * 0.55), max(zc, zc + sg * 0.55),
                     ("sw", "dkgrey"),
                     skip=("-y",))
    v.det_more = det_more
    v.notes = "tank wagon (dark grey, orange hazard plate)"
    return v


def wagon_log():
    L, W, Hs = 19.6, 3.1, 3.9
    v = wagon_base("wagon_log", L, W, Hs, C["wood"], 2.7)
    e0 = 0.6
    v.roof_w = 2.9
    yf0, yf1 = 1.0, 1.3
    stacks = [(1.0, L * 0.5 - 0.3), (L * 0.5 + 0.3, L - 1.0)]
    top = 3.55
    v.stations_lo = frame_stations(L, e0, yf0, yf1, 2.9)
    v.stations_hi = frame_stations(L, e0, yf0, yf1, 2.9)
    v.far_extra = [[(z, [(1.45, yf1), (1.45, top), (-1.45, top), (-1.45, yf1)]) for z in zz]
                   for zz in ([1.0, L * 0.5 - 0.3], [L * 0.5 + 0.3, L - 1.0])]

    def paint_side(cv):
        cv.rect(0, 0, L, Hs, (120, 140, 160))
        cv.rect(0, 0, L, yf1, C["under"])
        cv.rect(0, yf0 + 0.05, L, yf1 - 0.04, mk.shade(BROWN, 0.9))
        import random
        rr = random.Random(5)
        for z0, z1 in stacks:
            cv.rect(z0, yf1, z1, top, C["bark"])
            # logs: horizontal bark strips with light ends showing at the stack ends
            y = yf1
            while y < top - 0.05:
                h = rr.uniform(0.18, 0.3)
                col = mk.shade(C["bark"], rr.uniform(0.8, 1.2))
                cv.rect(z0, y, z1, min(top, y + h - 0.03), col)
                cv.rect(z0, y + h - 0.035, z1, y + h, mk.shade(C["bark"], 0.55))
                y += h
            cv.rect(z0, yf1, z0 + 0.12, top, C["log_end"])
            cv.rect(z1 - 0.12, yf1, z1, top, C["log_end"])
        # stakes
        for z in [1.0 + i * (L - 2.0) / 7.0 for i in range(8)]:
            cv.rect(z - 0.06, yf1, z + 0.06, top + 0.1, C["grey_dk"])
        cv.noise(6, 121)

    def paint_end(cv):
        cv.rect(0, 0, W, Hs, (120, 140, 160))
        cv.rect(0, 0, W, yf1, C["under"])
        cv.rect(0.1, yf1, W - 0.1, top, mk.shade(C["bark"], 0.6))
        import random
        rr = random.Random(7)
        for k in range(70):
            x = rr.uniform(0.3, W - 0.3)
            y = rr.uniform(yf1 + 0.15, top - 0.12)
            rad = rr.uniform(0.09, 0.16)
            cv.ellipse(x, y, rad, rad, mk.shade(C["log_end"], rr.uniform(0.85, 1.1)), outline=C["bark"], ow=0.02)
        cv.rect(0, yf1, 0.1, top + 0.1, C["grey_dk"])
        cv.rect(W - 0.1, yf1, W, top + 0.1, C["grey_dk"])
        cv.noise(5, 122)

    def paint_roof(cv):
        cv.rect(0, 0, cv.wm, cv.hm, C["bark"])
        import random
        rr = random.Random(9)
        x = 0.0
        while x < cv.wm:
            w = rr.uniform(0.2, 0.3)
            cv.rect(x, 0, x + w - 0.03, cv.hm, mk.shade(C["bark"], rr.uniform(0.8, 1.25)))
            x += w
        cv.noise(6, 123)
    v.paint_side, v.paint_end, v.paint_roof = paint_side, paint_end, paint_roof

    def load(s, hi):
        for z0, z1 in stacks:
            sec = [(1.4, yf1), (1.45, top - 0.25), (1.1, top), (-1.1, top), (-1.45, top - 0.25), (-1.4, yf1)]
            zs = [z0, (z0 + z1) * 0.5, z1] if z0 < L * 0.5 < z1 else [z0, z1]
            if z1 <= L * 0.5 + 1e-6 or z0 >= L * 0.5 - 1e-6:
                zs = [z0, z1]
            loft_closed(s, [(z, sec) for z in zs], ("body",))
            if hi:
                # a few top logs as cylinders
                for k, x in enumerate((-0.7, 0.0, 0.7)):
                    cyl_soup(s, (x, top + 0.08, z0 + 0.15 * k), (x, top + 0.08, z1 - 0.1 * k), 0.16, 6,
                             ("sw", "livery"), cap_kind=("sw", "lamp"))

    def extras_lo(v_, s):
        load(s, False)

    def extras_hi(v_, s):
        load(s, True)
        for z in [1.0 + i * (L - 2.0) / 7.0 for i in range(8)]:
            for sx in (1.5, -1.5):
                box_soup(s, sx - 0.06, sx + 0.06, yf1, top + 0.1, z - 0.06, z + 0.06, ("sw", "dkgrey"), skip=("-y",))
        wagon_extras_hi(v_, s, e0)
    v.extras_lo, v.extras_hi = extras_lo, extras_hi
    v.extras_det = wagon_det(extras_hi)
    v.frame_y = yf1

    def det_more(v_, s):
        # end bulkheads (stake frames) + more top logs with visible ends
        for zc in (0.75, L - 0.75):
            beam_soup(s, (-1.5, top + 0.15, zc), (1.5, top + 0.15, zc), 0.1, 0.1, ("sw", "dkgrey"))
            for x in (-1.45, -0.5, 0.5, 1.45):
                beam_soup(s, (x, yf1, zc), (x, top + 0.2, zc), 0.08, 0.1, ("sw", "dkgrey"), skip_ends=True)
        for z0, z1 in stacks:
            for k, x in enumerate((-1.05, -0.35, 0.35, 1.05)):
                cyl_soup(s, (x, top - 0.08, z0 + 0.05 + 0.1 * (k % 2)), (x, top - 0.08, z1 - 0.05 - 0.08 * (k % 3)),
                         0.17, 6, ("sw", "livery"), cap_kind=("sw", "lamp"))
    v.det_more = det_more
    v.notes = "stake wagon with two timber stacks"
    return v


def wagon_open():
    L, W, Hs = 14.0, 3.1, 3.4
    v = wagon_base("wagon_open", L, W, Hs, BROWN, 2.1)
    e0 = 0.6
    yb, yt = 1.15, 3.25
    v.roof_w = W
    v.stations_lo = [(z, [(W * 0.5, yb), (W * 0.5, yt), (-W * 0.5, yt), (-W * 0.5, yb)]) for z in (e0, L * 0.5, L - e0)]
    v.stations_hi = []

    def paint_side(cv):
        cv.rect(0, 0, L, Hs, BROWN)
        cv.rect(0, 0, L, yb + 0.03, C["under"])
        for i in range(13):
            z = e0 + 0.2 + i * (L - 2 * e0 - 0.4) / 12.0
            cv.rect(z - 0.05, yb, z + 0.05, yt, mk.shade(BROWN, 0.7))
        cv.rect(0, yt - 0.12, L, yt, mk.shade(BROWN, 0.6))
        cv.rect(0, yb, L, yb + 0.12, mk.shade(BROWN, 0.6))
        cv.rect(1.3, 2.5, 3.0, 2.8, (220, 220, 214))
        cv.noise(7, 131)

    def paint_end(cv):
        cv.rect(0, 0, W, Hs, mk.shade(BROWN, 0.9))
        cv.rect(0, 0, W, yb + 0.03, C["under"])
        cv.rect(0, yt - 0.12, W, yt, mk.shade(BROWN, 0.6))
        cv.noise(7, 132)

    def paint_roof(cv):
        # seen from above: rim, rusty floor and a heap of crushed stone in the middle
        cv.rect(0, 0, cv.wm, cv.hm, mk.shade(BROWN, 0.6))
        cv.rect(0.12, 0.3, cv.wm - 0.12, cv.hm - 0.3, C["rust"])
        cv.ellipse(cv.wm * 0.5, cv.hm * 0.5, cv.wm * 0.42, cv.hm * 0.42, (128, 122, 114))
        cv.noise(14, 133)
    v.paint_side, v.paint_end, v.paint_roof = paint_side, paint_end, paint_roof

    def body_hi(s):
        t = 0.08
        k = ("body",)
        hw = W * 0.5
        # outer + inner walls as boxes (inner faces get the end/side projection too: a brown wall)
        box_soup(s, hw - t, hw, yb, yt, e0, L - e0, k, skip=())
        box_soup(s, -hw, -hw + t, yb, yt, e0, L - e0, k)
        box_soup(s, -hw + t, hw - t, yb, yt, e0, e0 + t, k)
        box_soup(s, -hw + t, hw - t, yb, yt, L - e0 - t, L - e0, k)
        box_soup(s, -hw + t, hw - t, yb, yb + 0.1, e0 + t, L - e0 - t, ("planar", "roof", -hw, hw, 0, Hs, "x"),
                 skip=("-y", "-x", "+x", "-z", "+z"))
        # load heap: low pyramid-ish loft
        sec = [(hw - t, yb + 0.1), (0.8, yt - 0.15), (-0.8, yt - 0.15), (-hw + t, yb + 0.1)]
        loft_closed(s, [(e0 + 1.0, sec), (L - e0 - 1.0, sec)], ("sw", "grey"), cap0=True, cap1=True)

    def extras_hi(v_, s):
        body_hi(s)
        wagon_extras_hi(v_, s, e0)
    v.extras_hi = extras_hi
    v.extras_det = wagon_det(extras_hi)
    v.frame_y = yb

    def det_more(v_, s):
        # outside wall stanchions + top rim
        for i in range(13):
            z = e0 + 0.2 + i * (L - 2 * e0 - 0.4) / 12.0
            for sx in (1, -1):
                x0, x1 = sorted((sx * W * 0.5, sx * (W * 0.5 + 0.06)))
                box_soup(s, x0, x1, yb, yt, z - 0.05, z + 0.05, ("sw", "livery"), skip=("-y", "+y"))
        for sx in (1, -1):
            x0, x1 = sorted((sx * W * 0.5, sx * (W * 0.5 + 0.07)))
            box_soup(s, x0, x1, yt - 0.1, yt, e0, L - e0, ("sw", "livery"), skip=("-y",))
    v.det_more = det_more
    v.notes = "open wagon (gondola) with a stone load"
    return v


VEHICLES = [sr3_vehicle, dr16_vehicle, wagon_box, wagon_tank, wagon_log, wagon_open]
NAMES = ["sr3", "dr16", "wagon_box", "wagon_tank", "wagon_log", "wagon_open"]
ASSETS = []
for _n in NAMES:
    ASSETS += [{"file": "mesh/%s_lo.msh" % _n, "class": "rs_lo"}, {"file": "mesh/%s_hi.msh" % _n, "class": "rs_hi"},
               "tex/m_%s_lo.bmp" % _n, "tex/m_%s_hi.bmp" % _n]


def build(out_dir, kit):
    import preview_models as PV
    for fn in VEHICLES:
        v = fn()
        hi_img, lo_img = v.build_atlas()
        kit.save_bmp("tex/m_%s_hi.bmp" % v.tex, hi_img, max_size=512)
        kit.save_bmp("tex/m_%s_lo.bmp" % v.tex, lo_img)
        mlo, mhi = v.builders()
        kit.save_msh("mesh/%s_lo.msh" % v.name, mlo)
        kit.save_msh("mesh/%s_hi.msh" % v.name, mhi)
        PV.REGISTRY[v.name] = (v, mlo, mhi)
        if kit.previews:
            PV.vehicle_previews(kit, v, mlo, mhi)
            if v.name == "dr16":
                import dr16
                dr16.extra_previews(kit, v, mlo, mhi)
    if kit.previews:
        PV.consist_previews(kit, PV.REGISTRY, ["consist_freight", "consist_sr3"])


if __name__ == "__main__":
    import build_models
    import sys
    sys.exit(build_models.main(["freight"] + sys.argv[1:]))
