"""gen_trains.py - passenger rolling stock (A3): Sr2, Sr3? (freight file), Ed, Edo, Sm5, Sm4, Sm3.
Outputs data/mesh/<name>_lo.msh / <name>_hi.msh and data/tex/m_<tex>_lo.bmp / _hi.bmp. See art/MODELS.md."""
import math
import mk
import rs
import rsd as D
import body as B
from mk import M, C, section, box_soup, cyl_soup, beam_soup
from rs import Vehicle, SidePainter

GREEN = C["vr_green"]
GREEN_DK = C["vr_green_dk"]
PURPLE = C["hsl_purple"]
BAND = (52, 56, 60)          # dark window band


# ================================================================================================ Ed / Edo
ED_NOSE = 3.0


def ed_bottom(z, L, hi_end=1.15, low=0.42, e0=5.3, e1=5.8):
    """Body bottom height of the double-deck coach at z (high over the bogies, dropped between)."""
    a = min(z, L - z)
    if a <= e0:
        return hi_end
    if a >= e1:
        return low
    t = (a - e0) / (e1 - e0)
    t = t * t * (3 - 2 * t)
    return hi_end + (low - hi_end) * t


def edo_nose_fns():
    """Edo control car cab (d from the buffer face; body front at d = 0.55): vertical lower front up to the cab
    level, raked windscreen 2.6-3.6 m, roof rounding down to it (shape guessed)."""
    T = B.mono([(0.55, 2.40), (0.58, 2.56), (0.66, 2.76), (0.86, 3.10), (1.15, 3.60), (1.45, 4.08), (1.80, 4.53),
                (2.20, 4.86), (2.60, 5.02), (3.0, 5.08)])
    P = B.mono([(0.55, 2.92), (0.62, 3.06), (0.80, 3.15), (1.2, 3.2)])
    return T, P


def ed_vehicle(name="ed", L=26.4, cab=False):
    W, Hs = 3.2, 5.1
    v = Vehicle(name, name, L, W, Hs, front_cab=cab, livery=GREEN)
    v.bogies = [3.0, L - 3.0]
    v.bogie_top = 1.12
    v.wb = 2.5
    ys, yr = 4.45, 5.08
    e0 = 0.55
    T, P = edo_nose_fns()

    def shape(z):
        yb = ed_bottom(z, L)
        d = L - z
        w = W
        if z < e0 + 0.12 or (not cab and d < e0 + 0.12):
            w = W - 0.16            # end wall taper (gangway ends)
        if cab and d < ED_NOSE:
            t = T(d)
            w = P(d)
            hs = min(yr - ys, 0.36 * (t - yb))
            k = smoothstep(2.6, 0.7, d)
            return dict(w=w, yb=yb, ys=t - hs, yr=t, sh=0.8 + (0.42 * w - 0.8) * k, wt=w - 0.14, wb=w - 0.06,
                        low=yb + 0.3, mid=yb + 0.6 * (t - hs - yb), crown=0.03 * (1 - k))
        return dict(w=w, yb=yb, ys=ys, yr=yr, sh=0.8, wt=w - 0.14, wb=w - 0.06, low=yb + 0.3, mid=3.0, crown=0.03)

    drop = [5.3, 5.42, 5.58, 5.8]
    ends_lo = [e0, 5.3, 5.8, L * 0.5, L - 5.8, L - 5.3]
    ends_mid = [e0, e0 + 0.12, 5.3, 5.55, 5.8, L * 0.5, L - 5.8, L - 5.55, L - 5.3]
    ends_det = [e0, e0 + 0.12] + drop + [L * 0.5] + [L - d for d in drop]
    if cab:
        nose_lo = [1.6, 0.55]
        nose_mid = [2.6, 2.0, 1.5, 1.1, 0.8, 0.62, 0.55]
        nose_det = [3.0, 2.6, 2.25, 1.95, 1.7, 1.45, 1.22, 1.0, 0.84, 0.70, 0.62, 0.57, 0.55]
        B.fill(v, shape, ends_lo + B.nose_ds(nose_lo, L), ends_mid + B.nose_ds(nose_mid, L),
               ends_det + B.nose_ds(nose_det, L))
    else:
        B.fill(v, shape, ends_lo + [L - e0], ends_mid + [L - e0 - 0.12, L - e0], ends_det + [L - e0 - 0.12, L - e0])

    def paint_side(cv):
        cv.rect(0, 0, L, Hs, C["white"])
        zz = [i * 0.05 for i in range(int(L * 20) + 1)]
        top = [(z, ed_bottom(max(z, 0.01), L) + 0.36) for z in zz]
        cv.poly(top + [(L, 0.0), (0, 0.0)], GREEN)
        cv.line([(z, y + 0.03) for z, y in top], GREEN_DK, 0.04)
        # upper deck window band
        z1 = L - (5.6 if not cab else 4.6)
        cv.rrect(5.6, 3.08, z1, 4.12, 0.15, BAND)
        B.windows(cv, 5.8, z1 - 0.2, 3.18, 4.02, 8 if not cab else 9, gap=0.22, r=0.12)
        # lower deck windows (low floor between the doors)
        B.windows(cv, 7.45, L - 7.45, 1.22, 2.02, 6, gap=0.42, r=0.10, frame=BAND, fw=0.05)
        # mid-level windows over the bogies
        for z0 in ((1.6, L - 4.4) if not cab else (1.6,)):
            B.windows(cv, z0, z0 + 2.8, 2.05, 2.85, 2, gap=0.3, r=0.10, frame=BAND, fw=0.05)
        for zc in (6.55, L - 6.55):
            B.door(cv, v, zc, 1.3, ed_bottom(zc, L) + 0.03, 2.45, GREEN, edge=GREEN_DK)
        cv.rect(0, 4.50, L, 4.55, mk.shade(C["white"], 0.86))
        cv.rect(0, 4.55, L, Hs, mk.shade(C["white"], 0.93))
        cv.rect(0, 4.95, L, Hs, C["roof"])
        B.joints(cv, [e0 + 0.12, 5.55, L * 0.5, L - 5.55, L - e0 - 0.12], 1.5, 4.5, mk.shade(C["white"], 0.86))
        cv.noise(3, 21)
    v.paint_side = paint_side

    def paint_end(cv):
        cx = W * 0.5
        cv.rect(0, 0, W, Hs, C["white_sh"])
        cv.rect(0, 0, W, 1.15, C["under"])
        cv.rect(0, 1.15, W, 1.5, GREEN)
        cv.rect(cx - 0.70, 1.12, cx + 0.70, 3.40, C["rubber"])
        cv.rect(cx - 0.46, 1.2, cx + 0.46, 3.22, C["grey_dk"])
        cv.glass(cx - 0.26, 2.25, cx + 0.26, 3.0, r=0.05)
        cv.rect(0, Hs - 0.18, W, Hs, C["roof"])
        cv.noise(3, 22)
    v.paint_end = paint_end

    if cab:
        def col(x, y, d):
            if d > ED_NOSE:
                return None
            if y > 4.95 and d > 2.2:
                return C["roof"]
            md = 1.30 + max(0.0, y - 3.4) * 0.5
            if 2.55 <= y <= 3.78 and d <= md:
                if 2.63 <= y <= 3.70 and d <= md - 0.07:
                    t = (y - 2.63) / 1.07
                    if abs(x) < 0.05 and d < 1.2:
                        return C["black"]
                    return mk.mix((30, 40, 50), (94, 114, 130), t * t)
                return C["black"]
            yb = ed_bottom(L - d, L)
            if y < yb + 0.36:
                return GREEN if y > 1.15 else C["under"]
            if y < yb + 0.40:
                return GREEN_DK
            if y > 4.55 and d > 2.0:
                return mk.shade(C["white"], 0.93)
            return C["white"]
        v.nose = dict(len=ED_NOSE, sec=lambda z: B.sec(shape(z), "det"), col=col, rear=False)
        v.paint_front = lambda cv: cv.rect(0, 0, W, Hs, C["white"])

        def front_over(cv):
            cx = W * 0.5
            cv.rect(0, 1.15, W, 1.51, GREEN)
            cv.rect(0, 1.51, W, 1.55, GREEN_DK)
            for sx in (1, -1):
                u = cx - sx * (W * 0.5 - 0.42)
                cv.rrect(u - 0.26, 2.04, u + 0.26, 2.31, 0.08, C["black"])
                cv.ellipse(u - sx * 0.09, 2.175, 0.075, 0.075, C["lamp"])
                cv.ellipse(u + sx * 0.10, 2.175, 0.055, 0.055, C["lamp_red"])
            cv.rrect(cx - 0.2, 4.50, cx + 0.2, 4.66, 0.05, C["black"])
            cv.ellipse(cx, 4.58, 0.055, 0.055, C["lamp"])
            for sx in (-1, 1):
                cv.line([(cx + sx * 0.12, 2.68), (cx + sx * 0.95, 2.76)], C["black"], 0.025)
        v.front_over = front_over

        def side_over(cv):
            cv.rrect(L - 2.34, 2.64, L - 1.38, 3.58, 0.12, C["black"])
            cv.glass(L - 2.28, 2.70, L - 1.44, 3.52, r=0.10, tint=(40, 50, 60))
            B.cab_door(cv, L - 3.2, L - 2.45, 1.25, 3.3, C["white"])
        v.side_over = side_over
        lx = W * 0.5 - 0.42
        nose_lamp_tags(v, lx + 0.09, lx - 0.10, 2.175, 4.58)

    def extras_lo(v_, s):
        pass

    def extras_hi(v_, s):
        D.buffers_mid(s, 0.0, -1)
        D.buffers_mid(s, L, 1)
        rs.gangway(s, v_, e0, -1, 1.12, 3.3)
        if not cab:
            rs.gangway(s, v_, L - e0, 1, 1.12, 3.3)
        for zc in (7.0, L - 7.0):
            box_soup(s, -0.75, 0.75, yr - 0.06, yr + 0.16, zc - 1.2, zc + 1.2, ("sw", "grey"), skip=("-y",))

    def extras_det(v_, s):
        for zc in v_.bogies:
            D.bogie_det(s, zc, v_, "pass")
        D.buffers_det(s, 0.0, -1, beam_w=1.30)
        D.buffers_det(s, L, 1, beam_w=1.30)
        D.bellows(s, e0, -1, 1.12, 3.35, 0.66, 0.42)
        if not cab:
            D.bellows(s, L - e0, 1, 1.12, 3.35, 0.66, 0.42)
        else:
            D.plough_det(s, L - e0 + 0.03, 1, 1.25, 0.18, 0.95, 0.12, kind=("sw", "dkgrey"))
            for sx in (1, -1):
                D.handrail(s, sx * W * 0.5, 1.4, 3.1, L - 3.24)
                D.handrail(s, sx * W * 0.5, 1.4, 3.1, L - 2.41)
            D.step(s, L - 2.82, 0.6, 0.80, W * 0.5 - 0.02, 0.2)
        for zc in (7.2, L - 7.2):
            D.roof_unit(s, zc, 2.4, 1.5, 0.18, yr - 0.02, louvre=True, fans=2)
        D.hatch(s, L * 0.5, 1.4, 0.9, yr - 0.01, 0.04)
        # equipment over the bogies (high-floor ends) between the bogie and the end wall: tanks + boxes
        for zc in (v_.bogies[0], v_.bogies[1]):
            for sx in (1, -1):
                D.air_tank(s, zc + 1.72 if zc < L * 0.5 else zc - 2.28, zc + 2.28 if zc < L * 0.5 else zc - 1.72,
                           sx * 0.95, 0.85, 0.18, seg=8)
    v.extras_lo = extras_lo
    v.extras_hi = extras_hi
    v.extras_det = extras_det
    v.notes = "double-deck InterCity coach" if not cab else "double-deck InterCity control car (cab at +Z)"
    return v


# ================================================================================================ Sr2
SR2_NOSE = 3.1


def sr2_nose_fns():
    """Lok 2000 / Re 460 cab (d = distance from the buffer face; the body front is at d = 0.55): lower front panel
    leaning back from the buffer beam, raked windscreen, roof rounding down to it; strongly rounded corners."""
    T = B.mono([(0.55, 1.30), (0.62, 1.75), (0.80, 2.12), (1.05, 2.42), (1.40, 2.93), (1.75, 3.42), (2.05, 3.82),
                (2.40, 4.07), (2.80, 4.19), (3.1, 4.22)])
    Bt = B.mono([(0.55, 0.86), (0.9, 0.95), (1.6, 1.05)])
    P = B.mono([(0.55, 2.42), (0.64, 2.66), (0.82, 2.84), (1.1, 2.94), (1.6, 3.0)])
    return T, Bt, P


def sr2_green_top(d):
    return 1.85 + (2.38 - 1.85) * smoothstep(2.9, 1.05, d)


def sr2_vehicle():
    L, W, Hs = 19.0, 3.0, 4.3
    v = Vehicle("sr2", "sr2", L, W, Hs, front_cab=True, rear_cab=True, livery=GREEN)
    v.bogies = [L * 0.5 - 5.5, L * 0.5 + 5.5]
    v.wb = 2.9
    v.wheel_r = 0.55
    v.bogie_len = 4.0
    v.bogie_top = 1.05
    e0 = 0.55
    yb, ys, yr = 1.05, 3.62, 4.22
    T, Bt, P = sr2_nose_fns()

    def shape(z):
        d = min(L - z, z)
        if d < SR2_NOSE:
            t = T(d)
            b = Bt(d)
            w = P(d)
            hs = min(yr - ys, 0.40 * (t - b))
            k = smoothstep(2.6, 0.6, d)
            return dict(w=w, yb=b, ys=t - hs, yr=t, sh=0.55 + (0.40 * w - 0.55) * k, wt=w - 0.10 - 0.16 * k,
                        wb=w - 0.04, low=b + 0.2, crown=0.03 * (1 - k))
        return dict(w=W, yb=yb, ys=ys, yr=yr, sh=0.55, wt=W - 0.10, wb=W - 0.04, low=yb + 0.2, crown=0.03)
    nose_lo = [0.55, 1.25, 2.15]
    nose_mid = [0.55, 0.65, 0.85, 1.1, 1.45, 1.8, 2.15, 2.6]
    nose_det = [0.55, 0.60, 0.70, 0.86, 1.06, 1.30, 1.55, 1.80, 2.08, 2.5, 3.1]
    both = lambda ds: [d for d in ds] + [L - d for d in ds]    # noqa: E731
    B.fill(v, shape, both(nose_lo) + [L * 0.5], both(nose_mid) + [L * 0.5], both(nose_det) + [L * 0.5])
    v.nz = 0.42

    def col(x, y, d):
        if d > SR2_NOSE:
            return None
        if y > 4.0 and d > 2.3:
            return C["grey"]
        md = 1.78 - max(0.0, y - 3.25) * 0.6
        if 2.38 <= y <= 3.56 and d <= md:
            if 2.46 <= y <= 3.48 and d <= md - 0.08:
                t = (y - 2.46) / 1.02
                return mk.mix((30, 40, 50), (94, 114, 130), t * t)
            return C["black"]
        if y < 1.0:
            return C["under"]
        gt = sr2_green_top(d)
        if y < gt:
            return GREEN
        if y < gt + 0.05:
            return GREEN_DK
        if y > 3.70 and d > 2.0:
            return mk.shade(C["white"], 0.9)
        return C["white"]
    v.nose = dict(len=SR2_NOSE, sec=lambda z: B.sec(shape(z), "det"), col=col, rear=True)

    def paint_side(cv):
        cv.rect(0, 0, L, Hs, C["white"])
        cv.rect(0, 0, L, 1.85, GREEN)
        cv.rect(0, 1.85, L, 1.90, GREEN_DK)
        cv.rect(0, 0, L, 1.0, C["under"])
        # machine-room grilles in the upper side
        for z0, w in ((3.7, 2.5), (6.5, 2.5), (10.0, 2.5), (12.8, 2.5)):
            cv.rect(z0 - 0.04, 2.51, z0 + w + 0.04, 3.39, mk.shade(C["white"], 0.75))
            cv.rect(z0, 2.55, z0 + w, 3.35, (150, 154, 158))
            for k in range(16):
                yy = 2.58 + k * 0.048
                cv.rect(z0 + 0.04, yy, z0 + w - 0.04, yy + 0.022, (84, 88, 92))
        B.joints(cv, [3.55, 6.35, 9.25, 9.85, 12.65, 15.45], 1.0, 3.65, mk.shade(C["white"], 0.8))
        cv.rect(0, 3.70, L, Hs, mk.shade(C["white"], 0.9))
        cv.rect(0, 4.0, L, Hs, C["grey"])
        cv.noise(3, 31)

    def side_over(cv):
        for a, sgn in ((0.0, 1), (L, -1)):
            z0, z1 = sorted((a + sgn * 1.92, a + sgn * 2.72))
            cv.rrect(z0 - 0.05, 2.47, z1 + 0.05, 3.43, 0.1, C["black"])
            cv.glass(z0, 2.52, z1, 3.38, r=0.08, tint=(40, 50, 60))
            d0, d1 = sorted((a + sgn * 2.92, a + sgn * 3.62))
            B.cab_door(cv, d0, d1, 1.22, 3.42, C["white"])
    v.paint_side, v.side_over = paint_side, side_over
    v.paint_front = lambda cv: cv.rect(0, 0, W, Hs, C["white"])

    def front_over(cv):
        cx = W * 0.5
        for sx in (1, -1):
            u = cx - sx * 1.05
            cv.rrect(u - 0.30, 1.42, u + 0.30, 1.70, 0.08, C["black"])
            cv.rrect(u - sx * 0.10 - 0.11, 1.47, u - sx * 0.10 + 0.11, 1.65, 0.05, C["lamp"])
            cv.ellipse(u + sx * 0.16, 1.56, 0.055, 0.055, C["lamp_red"])
        cv.rrect(cx - 0.22, 3.60, cx + 0.22, 3.74, 0.05, C["black"])
        cv.ellipse(cx, 3.67, 0.055, 0.055, C["lamp"])
        for sx in (-1, 1):
            cv.line([(cx + sx * 0.1, 2.52), (cx + sx * 0.9, 2.60)], C["black"], 0.025)
        cv.rect(cx - 0.35, 1.0, cx + 0.35, 1.06, GREEN_DK)
    v.front_over = front_over
    lx = W * 0.5 - 0.45 + 0.10
    nose_lamp_tags(v, lx, W * 0.5 - 0.45 - 0.11, 1.56, 3.67, "f")
    nose_lamp_tags(v, lx, W * 0.5 - 0.45 - 0.11, 1.56, 3.67, "r")
    v.tags.append(("panto", (0.0, 6.0, L * 0.5 - 4.6), (0, 1, 0)))

    def extras_lo(v_, s):
        rs.panto(s, L * 0.5 - 4.6, yr, raised=True, hi=False, facing=1)
        rs.panto(s, L * 0.5 + 4.6, yr, raised=False, hi=False, facing=-1)
        box_soup(s, -1.2, 1.2, 0.35, yb, L * 0.5 - 2.3, L * 0.5 + 2.3, ("sw", "black"), skip=("+y",))

    def extras_hi(v_, s):
        D.panto_mid(s, L * 0.5 - 4.6, yr, raised=True, facing=1)
        D.panto_mid(s, L * 0.5 + 4.6, yr, raised=False, facing=-1)
        box_soup(s, -0.3, 0.3, yr, yr + 0.25, L * 0.5 - 0.6, L * 0.5 + 0.6, ("sw", "grey"), skip=("-y",))
        box_soup(s, -1.2, 1.2, 0.35, yb, L * 0.5 - 2.3, L * 0.5 + 2.3, ("sw", "black"), skip=("+y",))
        for zf, sg in ((e0, -1), (L - e0, 1)):
            rs.plough(s, zf, sg, 1.25, 0.12, 0.72, 0.30)
        D.buffers_mid(s, 0.0, -1)
        D.buffers_mid(s, L, 1)

    def extras_det(v_, s):
        for zc in v_.bogies:
            D.bogie_det(s, zc, v_, "loco")
        D.panto_det(s, L * 0.5 - 4.6, yr, raised=True, facing=1)
        D.panto_det(s, L * 0.5 + 4.6, yr, raised=False, facing=-1)
        D.breaker(s, L * 0.5, yr)
        D.hv_cable(s, [(0.0, yr + 0.42, L * 0.5 - 4.0), (0.0, yr + 0.42, L * 0.5 - 0.5)])
        D.hv_cable(s, [(0.0, yr + 0.42, L * 0.5 + 0.5), (0.0, yr + 0.42, L * 0.5 + 4.0)])
        for zc in (L * 0.5 - 2.4, L * 0.5 + 2.4):
            D.insulator(s, (0.0, yr, zc), 0.38, 0.07, 3)
        D.hatch(s, L * 0.5 - 2.4, 1.6, 1.8, yr, 0.04)
        D.hatch(s, L * 0.5 + 2.4, 1.6, 1.8, yr, 0.04)
        # underframe: transformer tank, air reservoirs, battery boxes
        D.under_boxes(s, [(L * 0.5 - 2.3, L * 0.5 + 2.3, 0.72, 0.95, "black")], yb)
        for sx in (1, -1):
            D.air_tank(s, L * 0.5 - 2.2, L * 0.5 + 0.4, sx * 1.18, 0.62, 0.19)
        D.under_boxes(s, [(L * 0.5 + 0.7, L * 0.5 + 2.2, 0.45, 1.38, "dkgrey")], yb)
        for zf, sg in ((e0, -1), (L - e0, 1)):
            D.plough_det(s, zf + sg * 0.05, sg, 1.25, 0.14, 0.86, 0.32, kind=("sw", "dkgrey"))
            D.horn(s, 0.4, yr - 0.02, zf - sg * 2.4, sg)
            D.horn(s, -0.4, yr - 0.02, zf - sg * 2.4, sg)
        D.buffers_det(s, 0.0, -1, beam=False)
        D.buffers_det(s, L, 1, beam=False)
        for a, sgn in ((0.0, 1), (L, -1)):
            for sx in (1, -1):
                D.handrail(s, sx * W * 0.5, 1.3, 3.1, a + sgn * 2.86)
                D.handrail(s, sx * W * 0.5, 1.3, 3.1, a + sgn * 3.68)
            D.step(s, a + sgn * 3.27, 0.6, 0.78, W * 0.5 - 0.02, 0.2)
            D.step(s, a + sgn * 3.27, 0.6, 0.42, W * 0.5 - 0.02, 0.2)

    v.extras_lo = extras_lo
    v.extras_hi = extras_hi
    v.extras_det = extras_det
    v.notes = "electric loco (Lok 2000 / Re 460 family), cabs both ends"
    return v


# ================================================================================================ helpers
def smoothstep(a, b, x):
    t = max(0.0, min(1.0, (x - a) / (b - a)))
    return t * t * (3 - 2 * t)


def bottom_fn(L, zones, low, high, ramp=0.4):
    """Body bottom: `high` inside the zones [(z0, z1), ...] (over bogies), `low` elsewhere, ramped."""
    def f(z):
        h = 0.0
        for z0, z1 in zones:
            if z0 - ramp <= z <= z1 + ramp:
                k = min(smoothstep(z0 - ramp, z0, z), 1.0 - smoothstep(z1, z1 + ramp, z))
                h = max(h, k)
        return low + (high - low) * h
    return f


def body_stations(v, zs_lo, zs_hi, shape, sh, hi_kw=None):
    """shape(z) -> (w, yb, ys, yr[, wt]); fills v.stations_lo / v.stations_hi."""
    hi_kw = hi_kw or {}
    for zs, out, hi in ((zs_lo, v.stations_lo, False), (zs_hi, v.stations_hi, True)):
        for z in sorted(set(round(x, 4) for x in zs)):
            r = shape(z)
            w, yb, ys, yr = r[:4]
            wt = r[4] if len(r) > 4 else None
            shz = min(sh, min(w, wt if wt is not None else w) * 0.5 - 0.08)
            if hi:
                kw = dict(hi_kw)
                if wt is not None:
                    kw["wt"] = wt
                kw.setdefault("ym", yb + (ys - yb) * 0.5)
                kw["wm"] = w
                out.append((z, section(w, yb, ys, yr, sh=shz, ch=min(0.07, (ys - yb) * 0.1),
                                       nsh=3, **kw)))
            else:
                out.append((z, section(w, yb, ys, yr, sh=shz, nsh=1, wt=wt)))


def nose_profile(L, ln, full, tip, z, ew=2.0, eh=1.4):
    """Interpolate (w, yb, ys, yr) from `full` at L - ln to `tip` at L. ew/eh shape the plan/side curves."""
    d = L - z
    if d >= ln:
        return full
    t = 1.0 - d / ln
    out = []
    for i, (a, b) in enumerate(zip(full, tip)):
        e = ew if i == 0 else (eh if i in (2, 3) else 1.5)
        out.append(a + (b - a) * (t ** e))
    return tuple(out)


def roof_boxes(s, boxes, yr):
    for zc, ln, w, h in boxes:
        box_soup(s, -w * 0.5, w * 0.5, yr - 0.05, yr + h, zc - ln * 0.5, zc + ln * 0.5, ("sw", "grey"), skip=("-y",))


def cab_front_paint(W, Hs, low_col, wind_y0, wind_y1, lamp_y, top_lamp_y, skirt_y=0.9, band=None, stripe=None,
                    wind_r=0.25, under=0.55):
    def paint(cv):
        cx = W * 0.5
        cv.rect(0, 0, W, Hs, C["white"])
        cv.rect(0, 0, W, under, C["under"])
        if low_col is not None:
            cv.poly([(0, under), (0, skirt_y + 0.35), (cx, skirt_y), (W, skirt_y + 0.35), (W, under)], low_col)
        if stripe is not None:
            cv.rect(0, stripe[0], W, stripe[1], stripe[2])
        cv.rrect(0.10, wind_y0 - 0.08, W - 0.10, wind_y1 + 0.08, wind_r + 0.05, C["black"])
        cv.glass(0.18, wind_y0, W - 0.18, wind_y1, r=wind_r, tint=(34, 44, 54))
        for sx in (0.42, W - 0.42):
            cv.rrect(sx - 0.24, lamp_y - 0.14, sx + 0.24, lamp_y + 0.14, 0.08, C["black"])
            cv.ellipse(sx - 0.10, lamp_y, 0.08, 0.08, C["lamp"])
            cv.ellipse(sx + 0.11, lamp_y, 0.06, 0.06, C["lamp_red"])
        if top_lamp_y:
            cv.rrect(cx - 0.20, top_lamp_y - 0.08, cx + 0.20, top_lamp_y + 0.08, 0.05, C["black"])
            cv.ellipse(cx, top_lamp_y, 0.06, 0.06, C["lamp"])
        cv.rect(0, Hs - 0.2, W, Hs, C["roof"])
        cv.noise(3, 41)
    return paint


def cab_lamp_tags(v, W, lamp_y, top_lamp_y, z, sgn=1, end="f"):
    xs = 1 if sgn > 0 else -1
    lx = W * 0.5 - 0.42
    t = [("lamp_%sl" % end, (xs * (lx + 0.10), lamp_y, z), (0, 0, sgn)),
         ("lamp_%sr" % end, (-xs * (lx + 0.10), lamp_y, z), (0, 0, sgn)),
         ("tail_%sl" % end, (xs * (lx - 0.11), lamp_y, z), (0, 0, sgn)),
         ("tail_%sr" % end, (-xs * (lx - 0.11), lamp_y, z), (0, 0, sgn))]
    if top_lamp_y:
        t.append(("lamp_%st" % end, (0.0, top_lamp_y, z), (0, 0, sgn)))
    v.tags += t


# ================================================================================================ Sm5 (Flirt, HSL)
SM5_W, SM5_HS, SM5_YS, SM5_YR = 3.2, 4.15, 3.42, 4.05
SM5_ROOF = (176, 180, 182)
SM5_NOSE = 2.95             # nose zone painted from the 3D livery (cab face distance)


def sm5_purple_top(d):
    """Top of the purple lower body: 1.18 along the car, sweeping up to the windscreen mask over the nose."""
    return 1.18 + (1.90 - 1.18) * smoothstep(2.55, 1.45, d)


def sm5_nose_fns():
    """Stadler Flirt nose (cab face distance d; the body tip is at d = 0.15, the coupler face at d = 0)."""
    T = B.mono([(0.15, 1.25), (0.22, 1.43), (0.32, 1.60), (0.47, 1.77), (0.70, 2.02), (1.20, 2.80), (1.68, 3.50),
                (1.95, 3.80), (2.25, 3.96), (2.6, 4.035), (2.95, SM5_YR)])
    Bt = B.mono([(0.15, 0.78), (0.24, 0.56), (0.42, 0.47), (1.15, 0.47), (1.40, 0.78), (1.62, 1.0)])
    P = B.mono([(0.15, 2.05), (0.21, 2.45), (0.33, 2.78), (0.58, 3.0), (1.0, 3.12), (1.5, 3.185), (2.0, SM5_W)])
    return T, Bt, P


def sm5_shape(L, bot, cab):
    T, Bt, P = sm5_nose_fns()

    def shape(z):
        d = L - z
        if cab and d < SM5_NOSE:
            t = T(d)
            yb = min(Bt(d), bot(z)) if d < 1.62 else bot(z)
            w = P(d)
            hs = min(0.63, 0.36 * (t - yb))
            k = smoothstep(2.4, 0.4, d)
            return dict(w=w, yb=yb, ys=t - hs, yr=t, sh=0.75 + (0.47 * w - 0.75) * k, wt=w - 0.10 * (1 - k),
                        wb=w - 0.06, crown=0.03 * (1 - k), low=yb + 0.18)
        return dict(w=SM5_W, yb=bot(z), ys=SM5_YS, yr=SM5_YR, sh=0.75, wt=SM5_W - 0.10, wb=SM5_W - 0.06,
                    crown=0.03, low=bot(z) + 0.18)
    return shape


def sm5_side_base(cv, v, L, bot, z_band0, z_band1):
    """Side livery of all Sm5 cars (HSL 2015-: violet, white, dark grey; pattern guessed): violet lower body up to
    the window band, dark grey window band, white upper body, light grey roof."""
    zz = [i * 0.05 for i in range(int(L * 20) + 1)]
    cv.rect(0, 0, L, SM5_HS, C["white"])
    cv.poly([(z, sm5_purple_top(L - z) if v.front_cab else 1.18) for z in zz] + [(L, 0), (0, 0)], PURPLE)
    cv.poly([(z, bot(z) + 0.10) for z in zz] + [(L, 0), (0, 0)], mk.shade(PURPLE, 0.55))
    cv.rrect(z_band0, 1.20, z_band1, 2.52, 0.14, BAND)
    cv.rect(0, 3.46, L, 3.52, mk.shade(C["white"], 0.86))
    cv.rect(0, 3.52, L, SM5_HS, mk.shade(C["white"], 0.93))
    cv.rect(0, 3.86, L, SM5_HS, SM5_ROOF)
    B.joints(cv, [z for z in (0.35, L - 0.35)], 0.4, 3.46, mk.shade(C["white"], 0.8))


def sm5_nose_col(L):
    T, Bt, P = sm5_nose_fns()
    mask = C["black"]
    g_top, g_bot = (92, 112, 128), (30, 40, 50)

    def col(x, y, d):
        if d > SM5_NOSE:
            return None
        if y > 3.86 and d > 1.9:
            return SM5_ROOF
        # windscreen: black mask y 1.9 .. 3.56 (bottom edge rises a bit to the corners), glass inside
        mb = 1.90 + 0.09 * min(1.0, (x / 1.6) ** 2)
        if d < 2.12 - max(0.0, (y - 3.3)) * 0.8 and mb <= y <= 3.56:
            if d < 2.0 - max(0.0, (y - 3.3)) * 0.8 and mb + 0.10 <= y <= 3.44:
                if y > 3.24 and abs(x) < 1.05:          # destination display behind the glass
                    return (26, 26, 28) if not (3.31 < y < 3.36 and abs(x) < 0.8) else (190, 120, 30)
                t = (y - (mb + 0.10)) / (3.44 - mb - 0.10)
                return mk.mix(g_bot, g_top, t * t)
            return mask
        if y < 0.62:
            return C["under"]
        if y < sm5_purple_top(d):
            return PURPLE if y > 0.70 else mk.shade(PURPLE, 0.55)
        if y > 3.52:
            return mk.shade(C["white"], 0.93)
        return C["white"]
    return col


def sm5_front_over(v, L):
    W = SM5_W

    def over(cv):
        cx = W * 0.5
        for sx in (1, -1):
            x = sx * 1.20
            u = cx - x
            cv.rrect(u - 0.30, 1.20, u + 0.30, 1.50, 0.12, C["black"])
            cv.ellipse(u - sx * 0.08, 1.35, 0.085, 0.085, C["lamp"])
            cv.ellipse(u - sx * 0.08, 1.35, 0.05, 0.05, (255, 252, 236))
            cv.ellipse(u + sx * 0.15, 1.35, 0.055, 0.055, C["lamp_red"])
        cv.rrect(cx - 0.22, 3.62, cx + 0.22, 3.76, 0.06, C["black"])
        cv.ellipse(cx, 3.69, 0.055, 0.055, C["lamp"])
        # wipers parked at the bottom of the glass
        for sx in (-1, 1):
            cv.line([(cx + sx * 0.15, 2.04), (cx + sx * 0.95, 2.12)], C["black"], 0.025)
        # coupler opening in the chin
        cv.rrect(cx - 0.36, 0.80, cx + 0.36, 1.30, 0.10, (30, 22, 34))
    return over


def nose_lamp_tags(v, lx_head, lx_tail, y, top_y, end="f"):
    """Lamp tags on the nose surface (front_z). end 'f' = cab at +Z (l = +X), 'r' = cab at z = 0 of a symmetric
    loco (l = -X, direction -Z)."""
    L = v.L
    t = []
    sg = 1 if end == "f" else -1
    for nm, x in (("lamp_%sl", lx_head), ("lamp_%sr", -lx_head), ("tail_%sl", lx_tail), ("tail_%sr", -lx_tail)):
        d = rs.front_z(v, x, y)
        z = L - d + 0.02 if sg > 0 else d - 0.02
        t.append((nm % end, (x * sg, y, round(z, 3)), (0, 0, sg)))
    if top_y:
        d = rs.front_z(v, 0.0, top_y)
        z = L - d + 0.02 if sg > 0 else d - 0.02
        t.append(("lamp_%st" % end, (0.0, top_y, round(z, 3)), (0, 0, sg)))
    v.tags += t


def sm5_end():
    L, W, Hs = 19.8, SM5_W, SM5_HS
    v = Vehicle("sm5_end", "sm5e", L, W, Hs, front_cab=True, livery=PURPLE)
    v.bogies = [L - 3.3]
    v.support = (0.0, L - 3.3)
    v.wb = 2.7
    v.bogie_top = 1.0
    v.nz = 0.45
    bot = bottom_fn(L, [(0.0, 1.6), (L - 5.2, L)], 0.40, 1.0)
    shape = sm5_shape(L, bot, True)
    nose_lo = [2.95, 1.2, 0.15]
    nose_mid = [2.95, 2.3, 1.85, 1.45, 1.05, 0.7, 0.42, 0.26, 0.15]
    nose_det = [2.95, 2.6, 2.3, 2.08, 1.88, 1.68, 1.48, 1.28, 1.08, 0.9, 0.75, 0.62, 0.52, 0.43, 0.35, 0.28, 0.22,
                0.18, 0.15]
    body = [0.15, 1.6, 2.0, L * 0.5, L - 5.6, L - 5.2]
    B.fill(v, shape, body + B.nose_ds(nose_lo, L), body + [0.35] + B.nose_ds(nose_mid, L),
           body + [0.35, 1.8] + B.nose_ds(nose_det, L))
    v.nose = dict(len=SM5_NOSE, sec=lambda z: B.sec(shape(z), "det"), col=sm5_nose_col(L), rear=False)

    def paint_side(cv):
        sm5_side_base(cv, v, L, bot, 0.6, L - 3.25)
        B.windows(cv, 0.78, 5.6, 1.30, 2.42, 3, gap=0.24, r=0.10)
        B.windows(cv, 8.9, L - 3.45, 1.30, 2.42, 4, gap=0.24, r=0.10)
        B.door(cv, v, 7.25, 1.30, bot(7.25) + 0.02, 2.56, PURPLE)
        cv.noise(3, 51)

    def side_over(cv):
        # cab door (white, outlined) + cab side window in the black mask's extension
        B.cab_door(cv, L - 3.95, L - 3.22, 1.12, 3.20, C["white"])
        cv.rrect(L - 2.95, 2.05, L - 1.98, 3.10, 0.16, C["black"])
        cv.glass(L - 2.88, 2.13, L - 2.06, 3.02, r=0.13, tint=(40, 50, 60))
    v.paint_side = paint_side
    v.side_over = side_over
    v.paint_front = lambda cv: cv.rect(0, 0, W, Hs, C["white"])
    v.front_over = sm5_front_over(v, L)
    nose_lamp_tags(v, 1.20 + 0.08, 1.20 - 0.15, 1.35, 3.69)

    def extras_lo(v_, s):
        roof_boxes(s, [(L * 0.45, 3.4, 1.6, 0.35)], SM5_YR)

    def extras_hi(v_, s):
        roof_boxes(s, [(L - 6.2, 5.6, 2.5, 0.42), (4.2, 2.6, 1.5, 0.32)], SM5_YR)
        rs.gangway(s, v_, 0.15, -1, 0.45, 3.2, hw=1.3, depth=0.15)
        D.scharfenberg(s, L, 1, 1.06)

    def extras_det(v_, s):
        D.bogie_det(s, L - 3.3, v_, "pass", motor=True)
        # roof: traction equipment fairing (louvred), AC unit with fans, hatches
        D.roof_unit(s, L - 6.3, 5.4, 2.5, 0.42, SM5_YR, louvre=True, fans=2)
        D.roof_unit(s, 4.3, 2.6, 1.55, 0.32, SM5_YR, louvre=True, fans=1)
        D.hatch(s, 9.3, 1.2, 1.0, SM5_YR)
        D.horn(s, 0.35, SM5_YR + 0.04, L - 2.75, 1)
        D.horn(s, -0.35, SM5_YR + 0.04, L - 2.75, 1)
        D.bellows(s, 0.15, -1, 0.45, 3.25, 1.3, 0.15)
        D.scharfenberg(s, L, 1, 1.06)
        D.plough_det(s, L - 0.45, 1, 1.28, 0.14, 0.47, 0.26, kind=("sw", "dkgrey"))
        # cab door: grab rails + step
        for sx in (1, -1):
            D.handrail(s, sx * (W * 0.5), 1.25, 2.6, L - 3.98)
            D.handrail(s, sx * (W * 0.5), 1.25, 2.6, L - 3.18)
        D.step(s, L - 3.58, 0.6, 0.78, W * 0.5 - 0.02, 0.2)
        # small underfloor boxes in the high-floor zone behind the bogie
        D.under_boxes(s, [(L - 5.15, L - 4.75, 0.25, 0.9, "dkgrey")], 1.0)
    v.extras_lo, v.extras_hi, v.extras_det = extras_lo, extras_hi, extras_det
    v.notes = "Sm5 end (motor) car, cab at +Z; articulated: rear end = Jacobs bogie centre (z = 0)"
    return v


def sm5_mid(panto=False):
    L, W, Hs = 17.8, SM5_W, SM5_HS
    v = Vehicle("sm5_midp" if panto else "sm5_mid", "sm5m", L, W, Hs, livery=PURPLE)
    v.bogies = []
    v.support = (0.0, L)
    v.wb = 2.7
    v.bogie_top = 1.0
    bot = bottom_fn(L, [(0.0, 1.6), (L - 1.6, L)], 0.40, 1.0)
    shape = sm5_shape(L, bot, False)
    zs = [0.15, 1.6, 2.0, L * 0.5, L - 2.0, L - 1.6, L - 0.15]
    B.fill(v, shape, zs, zs + [0.35, L - 0.35], zs + [0.35, 1.8, L - 1.8, L - 0.35])

    def paint_side(cv):
        sm5_side_base(cv, v, L, bot, 0.6, L - 0.6)
        B.windows(cv, 0.78, 3.0, 1.30, 2.42, 1, r=0.10)
        B.windows(cv, 5.0, L - 5.0, 1.30, 2.42, 4, gap=0.24, r=0.10)
        B.windows(cv, L - 3.0, L - 0.78, 1.30, 2.42, 1, r=0.10)
        for zc in (4.0, L - 4.0):
            B.door(cv, v, zc, 1.30, bot(zc) + 0.02, 2.56, PURPLE)
        cv.noise(3, 52)
    v.paint_side = paint_side

    def extras_lo(v_, s):
        if panto:
            rs.panto(s, L * 0.5, SM5_YR, raised=True, hi=False)
        else:
            roof_boxes(s, [(L * 0.5, 3.0, 1.6, 0.35)], SM5_YR)

    def extras_hi(v_, s):
        if panto:
            D.panto_mid(s, L * 0.5, SM5_YR, raised=True)
            roof_boxes(s, [(L * 0.5 - 3.2, 1.6, 1.0, 0.28), (3.0, 2.4, 1.5, 0.32)], SM5_YR)
        else:
            roof_boxes(s, [(L * 0.5, 3.0, 1.6, 0.35), (3.0, 1.2, 1.0, 0.2)], SM5_YR)
        rs.gangway(s, v_, 0.15, -1, 0.45, 3.2, hw=1.3, depth=0.15)
        rs.gangway(s, v_, L - 0.15, 1, 0.45, 3.2, hw=1.3, depth=0.15)

    def extras_det(v_, s):
        if panto:
            D.panto_det(s, L * 0.5, SM5_YR, raised=True, facing=1)
            D.breaker(s, L * 0.5 - 2.6, SM5_YR)
            D.insulator(s, (0.0, SM5_YR, L * 0.5 + 1.6), 0.30, 0.07, 3)       # surge arrester
            D.hv_cable(s, [(0.0, SM5_YR + 0.42, L * 0.5 - 0.6), (0.0, SM5_YR + 0.42, L * 0.5 - 2.3)])
            D.hv_cable(s, [(0.0, SM5_YR + 0.50, L * 0.5 - 2.9), (0.55, SM5_YR + 0.10, L * 0.5 - 4.2),
                           (0.55, SM5_YR + 0.10, L * 0.5 - 6.0)], r=0.035)
            D.roof_unit(s, 3.0, 2.4, 1.5, 0.32, SM5_YR, louvre=True, fans=1)
        else:
            D.roof_unit(s, L * 0.5, 3.0, 1.6, 0.35, SM5_YR, louvre=True, fans=2)
            D.hatch(s, 3.0, 1.2, 1.0, SM5_YR)
            D.hatch(s, L - 3.0, 1.2, 1.0, SM5_YR)
        D.bellows(s, 0.15, -1, 0.45, 3.25, 1.3, 0.15)
        D.bellows(s, L - 0.15, 1, 0.45, 3.25, 1.3, 0.15)
    v.extras_lo, v.extras_hi, v.extras_det = extras_lo, extras_hi, extras_det
    if panto:
        v.tags.append(("panto", (0.0, 6.0, L * 0.5), (0, 1, 0)))
    v.notes = "Sm5 middle car (trailer); both ends are Jacobs bogie centres (separate mesh sm5_bogie)"
    return v


# ================================================================================================ Sm4 (CAF)
SM4_NOSE = 2.4


def sm4_nose_fns():
    """CAF Sm4 cab (d from the coupler face; body front at d = 0.40): short blunt nose, raked windscreen."""
    T = B.mono([(0.40, 1.95), (0.44, 2.10), (0.55, 2.35), (0.80, 2.85), (1.05, 3.32), (1.30, 3.68), (1.60, 3.92),
                (1.95, 4.04), (2.4, 4.08)])
    Bt = B.mono([(0.40, 0.66), (0.95, 0.62), (1.25, 1.02)])
    P = B.mono([(0.40, 2.78), (0.48, 2.98), (0.70, 3.12), (1.1, 3.2)])
    return T, Bt, P


def sm4_car(panto=False):
    L, W, Hs = 27.2, 3.2, 4.2
    v = Vehicle("sm4p" if panto else "sm4", "sm4", L, W, Hs, front_cab=True, livery=GREEN)
    v.bogies = [3.2, L - 3.6]
    v.wb = 2.5
    v.bogie_top = 1.0
    v.nz = 0.45
    ys, yr = 3.45, 4.08
    bot = bottom_fn(L, [(0.0, 5.0), (L - 5.6, L)], 0.38, 1.02)
    T, Bt, P = sm4_nose_fns()

    def gtop(z):
        return bot(z) + 0.30

    def shape(z):
        d = L - z
        if d < SM4_NOSE:
            t = T(d)
            b = min(Bt(d), bot(z))
            w = P(d)
            hs = min(yr - ys, 0.40 * (t - b))
            k = smoothstep(2.1, 0.5, d)
            return dict(w=w, yb=b, ys=t - hs, yr=t, sh=0.7 + (0.40 * w - 0.7) * k, wt=w - 0.10, wb=w - 0.05,
                        low=b + 0.2, crown=0.03 * (1 - k))
        w = W - (0.12 if z < 0.55 else 0.0)
        return dict(w=w, yb=bot(z), ys=ys, yr=yr, sh=0.7, wt=w - 0.10, wb=w - 0.05, low=bot(z) + 0.2, crown=0.03)
    body = [0.4, 5.0, 5.4, L * 0.5, L - 6.0, L - 5.6]
    nose_lo = [2.0, 0.4]
    nose_mid = [2.3, 1.7, 1.25, 0.9, 0.6, 0.45, 0.4]
    nose_det = [2.4, 2.0, 1.7, 1.45, 1.22, 1.0, 0.82, 0.66, 0.54, 0.46, 0.42, 0.40]
    B.fill(v, shape, body + B.nose_ds(nose_lo, L), body + [0.6, 5.2, L - 5.8] + B.nose_ds(nose_mid, L),
           body + [0.55, 0.6, 5.2, L - 5.8] + B.nose_ds(nose_det, L))

    def col(x, y, d):
        if d > SM4_NOSE:
            return None
        if y > 3.9 and d > 1.7:
            return C["roof"]
        md = 1.32 + max(0.0, y - 3.2) * 0.6
        if 2.02 <= y <= 3.42 and d <= md:
            if 2.10 <= y <= 3.34 and d <= md - 0.07:
                t = (y - 2.10) / 1.24
                return mk.mix((30, 40, 50), (94, 114, 130), t * t)
            return C["black"]
        if y < 0.62:
            return C["under"]
        g = gtop(L - d) + (1.92 - gtop(L - d)) * smoothstep(1.9, 0.8, d)
        if y < g:
            return GREEN
        if y < g + 0.05:
            return GREEN_DK
        if y > 3.5 and d > 1.6:
            return mk.shade(C["white"], 0.92)
        return C["white"]
    v.nose = dict(len=SM4_NOSE, sec=lambda z: B.sec(shape(z), "det"), col=col, rear=False)

    def paint_side(cv):
        sp = SidePainter(cv, v)
        zz = [i * 0.05 for i in range(int(L * 20) + 1)]
        cv.rect(0, 0, L, Hs, C["white"])
        cv.poly([(z, gtop(z)) for z in zz] + [(L, 0), (0, 0)], GREEN)
        cv.line([(z, gtop(z) + 0.025) for z in zz], GREEN_DK, 0.04)
        cv.rrect(0.5, 1.12, L - 2.8, 2.48, 0.10, BAND)
        B.windows(cv, 0.8, 5.6, 1.24, 2.38, 3, gap=0.22, r=0.08)
        B.windows(cv, 7.6, L - 9.3, 1.24, 2.38, 6, gap=0.22, r=0.08)
        B.windows(cv, L - 6.8, L - 3.0, 1.24, 2.38, 2, gap=0.22, r=0.08)
        for zc in (6.6, L - 8.1):
            B.door(cv, v, zc, 1.30, bot(zc) + 0.02, 2.5, GREEN, edge=GREEN_DK)
        cv.rect(0, 3.5, L, 3.55, mk.shade(C["white"], 0.86))
        cv.rect(0, 3.55, L, Hs, mk.shade(C["white"], 0.92))
        cv.rect(0, 3.9, L, Hs, C["roof"])
        B.joints(cv, [0.55, 5.2, L * 0.5, L - 5.8], 0.7, 3.5, mk.shade(C["white"], 0.86))
        cv.noise(3, 61)

    def side_over(cv):
        cv.rrect(L - 2.36, 2.0, L - 1.48, 3.0, 0.12, C["black"])
        cv.glass(L - 2.30, 2.06, L - 1.54, 2.94, r=0.10, tint=(40, 50, 60))
    v.paint_side, v.side_over = paint_side, side_over
    v.paint_front = lambda cv: cv.rect(0, 0, W, Hs, C["white"])

    def front_over(cv):
        cx = W * 0.5
        for sx in (1, -1):
            u = cx - sx * (W * 0.5 - 0.42)
            cv.rrect(u - 0.28, 1.31, u + 0.28, 1.59, 0.09, C["black"])
            cv.ellipse(u - sx * 0.10, 1.45, 0.08, 0.08, C["lamp"])
            cv.ellipse(u + sx * 0.12, 1.45, 0.055, 0.055, C["lamp_red"])
        cv.rrect(cx - 0.2, 3.50, cx + 0.2, 3.64, 0.05, C["black"])
        cv.ellipse(cx, 3.57, 0.055, 0.055, C["lamp"])
        cv.rrect(cx - 0.34, 0.80, cx + 0.34, 1.30, 0.08, (14, 50, 30))
        for sx in (-1, 1):
            cv.line([(cx + sx * 0.12, 2.15), (cx + sx * 0.95, 2.22)], C["black"], 0.025)
    v.front_over = front_over
    lx = W * 0.5 - 0.42
    nose_lamp_tags(v, lx + 0.10, lx - 0.11, 1.45, 3.57)

    def extras_lo(v_, s):
        if panto:
            rs.panto(s, 7.5, yr, raised=True, hi=False, facing=-1)

    def extras_hi(v_, s):
        if panto:
            D.panto_mid(s, 7.5, yr, raised=True, facing=-1)
        roof_boxes(s, [(L * 0.5, 3.0, 1.5, 0.3), (L - 6.5, 1.5, 1.0, 0.22)], yr)
        rs.gangway(s, v_, 0.4, -1, 0.9, 3.0, hw=0.7, depth=0.4)
        D.scharfenberg(s, L, 1, 1.06)
        box_soup(s, -1.2, 1.2, 0.30, 0.38, 6.0, L - 7.0, ("sw", "black"), skip=("+y",))

    def extras_det(v_, s):
        D.bogie_det(s, 3.2, v_, "pass", motor=False)
        D.bogie_det(s, L - 3.6, v_, "pass", motor=True)
        if panto:
            D.panto_det(s, 7.5, yr, raised=True, facing=-1)
            D.breaker(s, 10.2, yr)
            D.insulator(s, (0.0, yr, 5.6), 0.30, 0.07)
            D.hv_cable(s, [(0.0, yr + 0.42, 8.1), (0.0, yr + 0.42, 9.8)])
        D.roof_unit(s, L * 0.5, 3.0, 1.5, 0.30, yr, louvre=True, fans=2)
        D.roof_unit(s, L - 6.5, 1.6, 1.1, 0.24, yr, louvre=True, fans=1)
        D.roof_unit(s, 3.0, 2.2, 1.6, 0.34, yr, louvre=True, fans=0)
        D.bellows(s, 0.4, -1, 0.9, 3.05, 0.7, 0.4)
        D.scharfenberg(s, L, 1, 1.06)
        D.plough_det(s, L - 0.45, 1, 1.25, 0.15, 0.62, 0.18, kind=("sw", "dkgrey"))
        D.under_boxes(s, [(1.0, 1.6, 0.35, 1.0, "dkgrey"), (L - 5.4, L - 5.0, 0.30, 0.9, "dkgrey")], 1.02)
    v.extras_lo, v.extras_hi, v.extras_det = extras_lo, extras_hi, extras_det
    if panto:
        v.tags.append(("panto", (0.0, 6.0, 7.5), (0, 1, 0)))
    v.notes = "Sm4 car, cab at +Z; a unit = two cars coupled at z = 0 (second car reversed)"
    return v


# ================================================================================================ Sm3 Pendolino
SM3_W, SM3_HS, SM3_YS, SM3_YR = 3.2, 3.85, 2.95, 3.72
SM3_ROOF = (200, 203, 205)
SM3_NOSE = 7.0
SM3_LAMP_Y = 1.26


def sm3_roof(cv):
    cv.rect(0, 0, cv.wm, cv.hm, SM3_ROOF)
    cv.noise(4, 73)


def sm3_nose_fns():
    """Pendolino nose (cab face distance d; body tip at d = 0.15): long convex top line, windscreen d 2.1-4.4."""
    T = B.mono([(0.15, 1.30), (0.30, 1.52), (0.60, 1.78), (1.0, 2.0), (1.6, 2.25), (2.3, 2.50), (3.0, 2.78),
                (3.8, 3.08), (4.6, 3.36), (5.4, 3.56), (6.2, 3.68), (7.0, SM3_YR)])
    Bt = B.mono([(0.15, 0.82), (0.40, 0.67), (1.0, 0.60), (4.5, 0.60), (4.85, 1.0)])
    P = B.mono([(0.15, 1.10), (0.35, 1.52), (0.70, 1.95), (1.2, 2.32), (2.0, 2.68), (3.0, 2.96), (4.0, 3.13),
                (5.0, SM3_W)])
    return T, Bt, P


def sm3_shape(L, cab):
    T, Bt, P = sm3_nose_fns()

    def full(yb=1.0):
        return dict(w=SM3_W, yb=yb, ys=SM3_YS, yr=SM3_YR, sh=0.62, wt=2.75, wb=SM3_W - 0.30, low=yb + 0.22,
                    mid=1.62, crown=0.02)

    def shape(z):
        d = L - z
        if cab and d < SM3_NOSE:
            t = T(d)
            yb = Bt(d)
            w = P(d)
            hs = min(SM3_YR - SM3_YS, 0.42 * (t - yb))
            k = smoothstep(6.0, 1.0, d)
            wt = w * 0.86
            return dict(w=w, yb=yb, ys=t - hs, yr=t, sh=0.62 + (0.46 * wt - 0.62) * k, wt=wt, wb=w - 0.30 * (1 - k)
                        - 0.12 * k, low=yb + 0.22 * (1 - k) + 0.12 * k,
                        mid=min(1.62, yb + 0.62 * (t - hs - yb)), crown=0.02 * (1 - k))
        return full()
    return shape


def sm3_side_common(cv, v, L, z0, z1, doors, nose=False):
    cv.rect(0, 0, L, SM3_HS, C["white"])
    cv.rect(0, 0, L, 1.0, C["grey_dk"])
    cv.rect(0, 0, L, 0.62, C["under"])
    cv.rect(0, 1.0, L, 1.06, C["grey"])
    cv.rect(z0, 1.48, z1, 1.62, GREEN)
    cv.rrect(z0, 1.70, z1, 2.60, 0.10, BAND)
    n = int((z1 - z0) / 1.25)
    B.windows(cv, z0 + 0.25, z1 - 0.25, 1.80, 2.50, n, gap=0.20, r=0.08)
    for zc in doors:
        cv.rect(zc - 0.75, 1.48, zc + 0.75, 1.62, GREEN)
        B.door(cv, v, zc, 0.95, 1.02, 2.75, C["white"], split=False, win_y0=1.85)
    cv.rect(0, 3.28, L, 3.33, mk.shade(C["white"], 0.88))
    cv.rect(0, 3.33, L, SM3_HS, SM3_ROOF)
    B.joints(cv, [L * 0.25, L * 0.5, L * 0.75], 1.06, 3.28, mk.shade(C["white"], 0.86))
    cv.noise(3, 71)


def sm3_nose_col(v, L):
    T, Bt, P = sm3_nose_fns()
    g_top, g_bot = (96, 116, 132), (26, 36, 46)
    lamp = {}

    def stripe_c(d):
        return 1.55 - 0.50 * smoothstep(5.5, 0.3, d)

    def col(x, y, d):
        if d > SM3_NOSE:
            return None
        if y > 3.33 and d > 4.7:
            return SM3_ROOF
        # windscreen: black mask, slanted rear edge, glass inside
        dmax = 4.42 - (3.30 - y) * 0.35
        if 2.02 <= y <= 3.30 and 2.0 <= d <= dmax:
            if 2.10 <= y <= 3.21 and 2.12 <= d <= dmax - 0.09:
                t = (y - 2.10) / 1.11
                return mk.mix(g_bot, g_top, t * t)
            return C["black"]
        # head + tail lamps on the nose flanks
        if lamp:
            for (ld, rad, c) in lamp["l"]:
                if ((y - SM3_LAMP_Y) / 0.085) ** 2 + ((d - ld) / rad) ** 2 < 1.0:
                    return c
            if ((y - SM3_LAMP_Y) / 0.13) ** 2 + ((d - lamp["c"]) / lamp["r"]) ** 2 < 1.0:
                return C["black"]
        sc = stripe_c(d)
        if abs(y - sc) < 0.07:
            return GREEN
        dk = 0.74 + 0.26 * smoothstep(0.8, 5.0, d)
        if y < min(dk, 0.62 + 0.38 * smoothstep(0.8, 5.0, d)):
            return C["under"] if y < 0.62 else C["grey_dk"]
        if y < dk:
            return C["grey_dk"]
        if y < dk + 0.06 and d > 4.5:
            return C["grey"]
        if y > 3.28 and d > 4.6:
            return mk.shade(C["white"], 0.88)
        return C["white"]
    col.lamp = lamp
    return col


def sm3_end():
    L, W, Hs = 27.15, SM3_W, SM3_HS
    v = Vehicle("sm3_end", "sm3e", L, W, Hs, front_cab=True, livery=GREEN)
    v.bogies = [3.3, L - 6.2]
    v.wb = 2.7
    v.bogie_top = 0.98
    v.nz = 0.38
    v.roof_ny = 0.9
    v.paint_roof = sm3_roof
    shape = sm3_shape(L, True)
    nose_lo = [7.0, 4.4, 2.2, 0.9, 0.15]
    nose_mid = [7.0, 6.0, 5.0, 4.2, 3.4, 2.6, 1.9, 1.3, 0.8, 0.45, 0.25, 0.15]
    nose_det = [7.0, 6.5, 6.0, 5.5, 5.0, 4.85, 4.5, 4.1, 3.7, 3.3, 2.9, 2.5, 2.15, 1.8, 1.5, 1.2, 0.95, 0.75, 0.58,
                0.45, 0.35, 0.27, 0.21, 0.17, 0.15]
    body = [0.35, L * 0.5]
    B.fill(v, shape, body + B.nose_ds(nose_lo, L), body + [0.55] + B.nose_ds(nose_mid, L),
           body + [0.55, 6.0] + B.nose_ds(nose_det, L))
    col = sm3_nose_col(v, L)
    v.nose = dict(len=SM3_NOSE, sec=lambda z: B.sec(shape(z), "det"), col=col, rear=False)
    lx = (W - 0.25) * 0.5 - 0.42
    dl = rs.front_z(v, lx + 0.10, SM3_LAMP_Y)
    dt = rs.front_z(v, lx - 0.11, SM3_LAMP_Y)
    col.lamp["l"] = [(dl, 0.11, C["lamp"]), (dt, 0.08, C["lamp_red"])]
    col.lamp["c"], col.lamp["r"] = (dl + dt) * 0.5, abs(dl - dt) * 0.5 + 0.2
    v.paint_front = lambda cv: cv.rect(0, 0, W, Hs, C["white"])

    def paint_side(cv):
        sm3_side_common(cv, v, L, 2.6, L - 7.6, [1.55])

    def side_over(cv):
        cv.rrect(L - 5.85, 1.80, L - 4.70, 2.50, 0.12, C["black"])
        cv.glass(L - 5.78, 1.87, L - 4.78, 2.43, r=0.10, tint=(40, 50, 60))
        B.cab_door(cv, L - 6.95, L - 6.25, 1.05, 2.80, C["white"])
    v.paint_side, v.side_over = paint_side, side_over

    def front_over(cv):
        cx = W * 0.5
        cv.rrect(cx - 0.2, 3.42, cx + 0.2, 3.55, 0.05, C["black"])
        cv.ellipse(cx, 3.485, 0.05, 0.05, C["lamp"])
    v.front_over = front_over
    nose_lamp_tags(v, lx + 0.10, lx - 0.11, SM3_LAMP_Y, 3.485)

    def extras_lo(v_, s):
        pass

    def extras_hi(v_, s):
        roof_boxes(s, [(9.0, 2.4, 1.4, 0.25), (16.0, 1.6, 1.2, 0.22)], SM3_YR)
        rs.gangway(s, v_, 0.35, -1, 1.05, 2.9, hw=0.62, depth=0.35)
        box_soup(s, -1.35, 1.35, 0.55, 1.0, 5.2, L - 8.0, ("sw", "dkgrey"), skip=("+y",))

    def extras_det(v_, s):
        D.bogie_det(s, 3.3, v_, "pass", motor=False)
        D.bogie_det(s, L - 6.2, v_, "pass", motor=True)
        D.roof_unit(s, 9.0, 2.6, 1.4, 0.26, SM3_YR, louvre=True, fans=2)
        D.roof_unit(s, 16.0, 1.6, 1.2, 0.22, SM3_YR, louvre=True, fans=1)
        D.hatch(s, 12.5, 1.2, 0.9, SM3_YR)
        D.bellows(s, 0.35, -1, 1.05, 2.95, 0.62, 0.35)
        D.under_boxes(s, [(5.2, 9.0, 0.45, 1.35, "dkgrey"), (9.2, 13.4, 0.45, 1.35, "dkgrey"),
                          (13.6, L - 8.0, 0.45, 1.35, "dkgrey")], 1.0)
        D.step(s, 1.55, 0.8, 0.80, W * 0.5 - 0.05, 0.2)
        D.plough_det(s, L - 0.9, 1, 0.8, 0.15, 0.60, 0.25, kind=("sw", "dkgrey"))
        for sx in (1, -1):
            D.handrail(s, sx * (W * 0.5 - 0.02), 1.25, 2.55, 1.02)
            D.handrail(s, sx * (W * 0.5 - 0.02), 1.25, 2.55, 2.08)
    v.extras_lo, v.extras_hi, v.extras_det = extras_lo, extras_hi, extras_det
    v.notes = "Sm3 end car (cab + long nose at +Z); tilting body narrows above the window line"
    return v


def sm3_mid(panto=False):
    L, W, Hs = 26.15, SM3_W, SM3_HS
    v = Vehicle("sm3_midp" if panto else "sm3_mid", "sm3m", L, W, Hs, livery=GREEN)
    v.paint_roof = sm3_roof
    v.bogies = [3.3, L - 3.3]
    v.wb = 2.7
    v.bogie_top = 0.98
    v.roof_ny = 0.9
    shape = sm3_shape(L, False)
    zs = [0.35, L * 0.5, L - 0.35]
    B.fill(v, shape, zs, zs + [0.55, L - 0.55], zs + [0.55, L - 0.55])

    def paint_side(cv):
        sm3_side_common(cv, v, L, 2.6, L - 2.6, [1.55, L - 1.55])
    v.paint_side = paint_side

    def extras_lo(v_, s):
        if panto:
            rs.panto(s, L * 0.5, SM3_YR, raised=True, hi=False)

    def extras_hi(v_, s):
        if panto:
            D.panto_mid(s, L * 0.5, SM3_YR, raised=True)
        roof_boxes(s, [(6.0, 2.4, 1.4, 0.25), (L - 6.0, 2.4, 1.4, 0.25)], SM3_YR)
        rs.gangway(s, v_, 0.35, -1, 1.05, 2.9, hw=0.62, depth=0.35)
        rs.gangway(s, v_, L - 0.35, 1, 1.05, 2.9, hw=0.62, depth=0.35)
        box_soup(s, -1.35, 1.35, 0.55, 1.0, 5.2, L - 5.2, ("sw", "dkgrey"), skip=("+y",))

    def extras_det(v_, s):
        D.bogie_det(s, 3.3, v_, "pass")
        D.bogie_det(s, L - 3.3, v_, "pass")
        if panto:
            D.panto_det(s, L * 0.5, SM3_YR, raised=True, facing=1)
            D.breaker(s, L * 0.5 - 2.5, SM3_YR)
            D.insulator(s, (0.0, SM3_YR, L * 0.5 + 1.5), 0.30, 0.07, 3)
            D.hv_cable(s, [(0.0, SM3_YR + 0.42, L * 0.5 - 0.6), (0.0, SM3_YR + 0.42, L * 0.5 - 2.2)])
            D.hv_cable(s, [(0.0, SM3_YR + 0.5, L * 0.5 - 2.8), (0.5, SM3_YR + 0.08, L * 0.5 - 4.0),
                           (0.5, SM3_YR + 0.08, 4.0)], r=0.035)
        D.roof_unit(s, 6.0, 2.6, 1.4, 0.26, SM3_YR, louvre=True, fans=2)
        D.roof_unit(s, L - 6.0, 2.6, 1.4, 0.26, SM3_YR, louvre=True, fans=2)
        D.bellows(s, 0.35, -1, 1.05, 2.95, 0.62, 0.35)
        D.bellows(s, L - 0.35, 1, 1.05, 2.95, 0.62, 0.35)
        D.under_boxes(s, [(5.2, 9.6, 0.45, 1.35, "dkgrey"), (9.8, 16.4, 0.45, 1.35, "dkgrey"),
                          (16.6, L - 5.2, 0.45, 1.35, "dkgrey")], 1.0)
        for zc in (1.55, L - 1.55):
            D.step(s, zc, 0.8, 0.80, W * 0.5 - 0.05, 0.2)
    v.extras_lo, v.extras_hi, v.extras_det = extras_lo, extras_hi, extras_det
    if panto:
        v.tags.append(("panto", (0.0, 6.0, L * 0.5), (0, 1, 0)))
    v.notes = "Sm3 middle car"
    return v


# ================================================================================================ list + build
VEHICLES = [
    sr2_vehicle,
    lambda: ed_vehicle("ed", 26.4, False),
    lambda: ed_vehicle("edo", 27.4, True),
    sm5_end, lambda: sm5_mid(False), lambda: sm5_mid(True),
    lambda: sm4_car(False), lambda: sm4_car(True),
    sm3_end, lambda: sm3_mid(False), lambda: sm3_mid(True),
]
NAMES = [("sr2", "sr2"), ("ed", "ed"), ("edo", "edo"), ("sm5_end", "sm5e"), ("sm5_mid", "sm5m"),
         ("sm5_midp", "sm5m"), ("sm4", "sm4"), ("sm4p", "sm4"), ("sm3_end", "sm3e"), ("sm3_mid", "sm3m"),
         ("sm3_midp", "sm3m")]


def _assets():
    out = []
    texs = []
    for n, t in NAMES:
        out.append({"file": "mesh/%s_lo.msh" % n, "class": "rs_lo"})
        out.append({"file": "mesh/%s_hi.msh" % n, "class": "rs_hi"})
        if t not in texs:
            texs.append(t)
            out.append("tex/m_%s_lo.bmp" % t)
            out.append("tex/m_%s_hi.bmp" % t)
    out.append({"file": "mesh/sm5_bogie_lo.msh", "class": "obj_lo"})
    out.append({"file": "mesh/sm5_bogie_hi.msh", "class": "obj_hi"})
    return out


ASSETS = _assets()


def bogie_meshes(v, name):
    """Separate bogie mesh (articulated Jacobs bogie) using vehicle v's atlas; origin = bogie centre on rail."""
    out = []
    for q in ("lo", "hi"):
        mb = M.MeshBuilder("%s_%s" % (name, q))
        mat = mb.material("body", tex="m_%s_%s" % (v.tex, q))
        s0 = mk.Soup()
        sd = mk.Soup()
        if q == "hi":
            rs.bogie_hi(s0, 0.0, v)
            D.bogie_det(sd, 0.0, v, "jacobs")
            # A5: wide bolster carrying both car ends
            box_soup(sd, -1.2, 1.2, 0.80, 0.98, -0.45, 0.45, ("sw", "black"), skip=("-y",))
        rs.bogie_lo(s1 := mk.Soup(), 0.0, v)
        if q == "hi":
            mb.lod(60.0); mb.add(_bg(sd, v, mat))
            mb.lod(250.0); mb.add(_bg(s0, v, mat))
            mb.lod(); mb.add(_bg(s1, v, mat))
        else:
            mb.lod(); mb.add(_bg(s1, v, mat))
        mb.tag("centre", (0.0, 0.0, 0.0), (0, 1, 0))
        out.append(mb)
    return out


def _bg(s, v, mat):
    g = s.to_geo(v.uvfun, lambda k: mat, crease=32.0)
    mk.prelight(g, mk.TRAIN_LIGHT, wrap=0.85)
    return g


def build(out_dir, kit):
    import preview_models as PV
    done = {}
    for fn in VEHICLES:
        v = fn()
        if v.tex not in done:
            hi_img, lo_img = v.build_atlas()
            kit.save_bmp("tex/m_%s_hi.bmp" % v.tex, hi_img, max_size=512)
            kit.save_bmp("tex/m_%s_lo.bmp" % v.tex, lo_img)
            done[v.tex] = v
        else:
            v.build_atlas()     # same painting (doors list, swatch uvs)
        mlo, mhi = v.builders()
        kit.save_msh("mesh/%s_lo.msh" % v.name, mlo)
        kit.save_msh("mesh/%s_hi.msh" % v.name, mhi)
        PV.REGISTRY[v.name] = (v, mlo, mhi)
        if kit.previews:
            PV.vehicle_previews(kit, v, mlo, mhi)
        if v.name == "sm5_mid":
            blo, bhi = bogie_meshes(v, "sm5_bogie")
            kit.save_msh("mesh/sm5_bogie_lo.msh", blo)
            kit.save_msh("mesh/sm5_bogie_hi.msh", bhi)
            PV.REGISTRY["sm5_bogie"] = (None, blo, bhi)
    if kit.previews:
        PV.consist_previews(kit, PV.REGISTRY, ["consist_ic", "consist_ic_pushpull", "consist_sm5", "consist_sm4",
                                               "consist_sm3"])


if __name__ == "__main__":
    import build_models
    import sys
    sys.exit(build_models.main(["trains"] + sys.argv[1:]))
