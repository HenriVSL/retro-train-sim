"""dr16.py - A6 (2026-11-28): the VR Dr16 diesel-electric locomotive rebuilt as what it really is.

The real Dr16 (Valmet / Stromberg 1985-1992, 2801-2823) is a HOOD UNIT with ONE OFF-CENTRE CAB: a full-width frame
with walkways and railings carries a narrow long hood (engine, radiator grille at its outer end, exhaust stack just
behind the cab), a full-width cab with a curved roof and an AC unit, and a short hood. A3/A5 had modelled it as a
double-cab streamliner (wrong; user: "distinct box shape with the cab in the middle"). Photos: Wikimedia Commons
Category:VR Class Dr16 (see art/MODELS.md A6).

Layout (z from the rear coupler face, +Z = the short-hood end = cab front, l/r tags per art/MODELS.md):
  frame / buffer beams z 0.55 .. 17.05, deck 1.33, frame side 0.70 .. 1.33, width 3.2
  long hood z 0.95 .. 9.85 (8.9 m), short hood 13.20 .. 16.65 (3.45 m), hoods 2.12 wide, top 3.30
  cab z 9.85 .. 13.20 (3.35 m), 3.08 wide, eaves 4.18, roof 4.42, AC unit to 4.72 (real height 4.73)
  exhaust stack z 9.45 (behind the cab, top 4.62); bogies 4.0 / 13.6 (A3's, kept), wheelbase 2.8, wheels 1.25 m
Livery: VR white/green (2009-) as on 2805 / 2809 / 2815: white hoods and cab, green band along the hood bottoms
with a slanted green stripe on the long hood, big green "VR" on the cab sides (both sides read correctly: the cab
has a separate painting per side; the hoods share one painting, mirror-symmetric like the real scheme).

Own atlas layout (the hood unit has no use for A3's long side rows); the 'sw' and 'bogie' (+ A5 detail) regions stay
where rs.LAYOUT has them so rs / rsd parts work unchanged.
"""
import math
import mk
import rs
import rsd as D
from mk import M, C, Canvas, Atlas, Soup, box_soup, cyl_soup, beam_soup, loft_closed, section
from rs import Vehicle

K = D.K

L = 17.6
FZ0, FZ1 = 0.55, 17.05          # frame ends (buffer beam faces)
FW = 1.60                       # frame half width
FY0, FY1 = 0.70, 1.33           # frame side bottom, deck top
FYE = 0.84                      # frame bottom at the beams
HW = 1.06                       # hood half width
HY = 3.30                       # hood top
HR = 0.14                       # hood top edge radius
LH0, LH1 = 0.95, 9.85           # long hood
SH0, SH1 = 13.20, 16.65         # short hood
CW = 1.54                       # cab half width
CY, CRS, CR = 4.18, 4.36, 4.42  # cab eaves, roof shoulder top, roof crown
CE_Y = 3.25                     # cab end walls: textured above this height
STACK_Z, STACK_R, STACK_T = 9.45, 0.22, 4.62
BOGIES = (4.0, 13.6)

WHITE = (232, 235, 233)
WHITE_SH = (206, 211, 210)
GREEN = C["vr_green"]
GREEN_DK = C["vr_green_dk"]
FRAME = (106, 112, 119)
FRAME_DK = (70, 75, 81)
ROOF = (214, 218, 216)
JOINT = (176, 182, 182)
GRILLE = (44, 48, 52)

# ref-256 layout: everything left of x 176 below y 176 and the whole top 176 rows are ours
LAYOUT = {
    "lhood": (0, 0, 256, 60),        # long hood side, z LH0..LH1 x y FY1..HY
    "shood": (0, 60, 100, 60),       # short hood side
    "endF": (100, 60, 60, 60),       # short hood end face (front, lamps)
    "endR": (160, 60, 60, 60),       # long hood end face (rear, lamps)
    "roof": (220, 60, 36, 116),      # hood roofs: u across x, v along z (L at the top)
    "cabE": (0, 120, 88, 32),        # cab end walls above CE_Y (front + rear, same painting)
    "spare": (88, 120, 132, 32),
    "frame": (0, 152, 220, 24),      # frame side z FZ0..FZ1 x y FY0..FY1
    "cabR": (0, 176, 88, 80),        # cab side +X (z increasing to the right)
    "cabL": (88, 176, 88, 80),       # cab side -X (painted from the front: the VR logo reads correctly)
    "sw": rs.LAYOUT["sw"],
    "bogie": rs.LAYOUT["bogie"],
}
SW_A = [("black", C["under"]), ("dkgrey", C["grey_dk"]), ("grey", C["grey"]), ("steel", C["steel"]),
        ("rubber", C["rubber"]), ("frame", FRAME), ("rail", (196, 200, 200))]
SW_B = [("livery", GREEN), ("white", WHITE), ("glass", C["glass"]), ("lamp", C["lamp"]), ("red", C["lamp_red"]),
        ("yellow", C["yellow"]), ("deck", (120, 124, 126))]

PPM = 80.0          # side paintings (px per metre)
PPM_E = 160.0       # end faces / cab end walls

# cab features (physical z): rear side window, door (with the ladder below), big sliding window
CAB_WIN_Y = (3.45, 4.12)
CAB_WINS = [(9.98, 10.55), (11.42, 12.18), (12.22, 12.98)]
DOOR = (10.66, 11.30)


# ------------------------------------------------------------------------------------------------ painting
def _vr_logo(cv, u0, y0, w, h, col, bg, mirror_x=None):
    """Simplified VR logo: V (two slanted strokes) whose right stroke is the R's stem, R bowl + slanted leg.
    Box u0..u0+w, y0..y0+h (canvas metres)."""
    sx, sy = w / 2.95, h / 1.70

    def P(pts):
        return [(u0 + x * sx, y0 + y * sy) for x, y in pts]
    cv.poly(P([(0.0, 1.70), (0.44, 1.70), (0.98, 0.0), (0.54, 0.0)]), col)             # V left stroke
    cv.poly(P([(0.54, 0.0), (0.98, 0.0), (1.53, 1.70), (1.09, 1.70)]), col)            # V right = R stem
    # R bowl: top bar + round right side, counter in bg
    cv.poly(P([(1.30, 1.70), (2.40, 1.70), (2.40, 0.78), (0.78, 0.78)]), col)
    cv.ellipse(u0 + 2.40 * sx, y0 + 1.24 * sy, 0.46 * sx, 0.46 * sy, col)
    cv.poly(P([(1.42, 1.34), (2.36, 1.34), (2.36, 1.12), (1.36, 1.12)]), bg)
    cv.ellipse(u0 + 2.36 * sx, y0 + 1.23 * sy, 0.11 * sx, 0.11 * sy, bg)
    cv.poly(P([(1.86, 0.80), (2.32, 0.80), (2.95, 0.0), (2.47, 0.0)]), col)            # R leg


def _joints(cv, xs, y0, y1, col=JOINT, w=0.014):
    for x in xs:
        cv.line([(x, y0), (x, y1)], col, w)


def _louvre(cv, x0, y0, x1, y1, n=None, frame=(150, 156, 158), slat=(70, 76, 80)):
    cv.rect(x0 - 0.03, y0 - 0.03, x1 + 0.03, y1 + 0.03, frame)
    cv.rect(x0, y0, x1, y1, (120, 126, 128))
    n = n or max(3, int((y1 - y0) / 0.055))
    for k in range(n):
        yy = y0 + (y1 - y0) * (k + 0.5) / n
        cv.rect(x0 + 0.02, yy - 0.016, x1 - 0.02, yy + 0.008, slat)


def _port(cv, x, y, r=0.085):
    cv.ellipse(x, y, r + 0.025, r + 0.025, (150, 156, 158))
    cv.ellipse(x, y, r, r, (46, 56, 66))
    cv.ellipse(x - r * 0.3, y + r * 0.3, r * 0.3, r * 0.3, (96, 112, 124))


def _handle(cv, x, y):
    cv.rect(x - 0.012, y - 0.07, x + 0.012, y + 0.07, (90, 96, 100))


def paint_lhood(cv):
    """Long hood side: canvas x = z - LH0 (0..8.9), y = height above the deck (0..1.97)."""
    W_, H_ = cv.wm, cv.hm
    cv.rect(0, 0, W_, H_, WHITE)
    # green band along the bottom, rising into the slanted stripe before the cab
    b = 0.36
    p0, p1, q0, q1 = 5.55, 7.05, 6.85, 8.35        # stripe: bottom edge p0..p1, top edge q0..q1
    cv.rect(0, 0, p1, b, GREEN)
    cv.poly([(p0, 0), (p1, 0), (q1, H_), (q0, H_)], GREEN)
    cv.line([(0, b), (p0 + (q0 - p0) * b / H_, b)], GREEN_DK, 0.02)
    # radiator grille at the outer end
    cv.rect(0.10, 0.48, 1.02, H_ - 0.12, (150, 156, 158))
    cv.rect(0.14, 0.52, 0.98, H_ - 0.16, GRILLE)
    for k in range(22):
        x = 0.16 + k * 0.038
        cv.rect(x, 0.52, x + 0.016, H_ - 0.16, (82, 88, 92))
    # engine-room doors with handles, small louvres low, port windows high
    doors = [1.12, 2.02, 2.92, 3.82, 4.72, 5.62, 6.52, 7.42, 8.32]
    _joints(cv, doors, 0.04, H_ - 0.08)
    for i in range(len(doors) - 1):
        a, c = doors[i], doors[i + 1]
        m = (a + c) * 0.5
        _handle(cv, c - 0.12, 1.05)
        if i in (0, 2, 4, 5):
            _louvre(cv, m - 0.30, 0.48, m + 0.30, 0.80)
        if i in (1, 3, 4, 6):
            _port(cv, m, 1.62)
        if i in (2, 6):
            _louvre(cv, m - 0.22, 1.28, m + 0.22, 1.46, n=4)
    cv.line([(0, H_ - 0.06), (W_, H_ - 0.06)], WHITE_SH, 0.03)
    cv.rect(0, H_ - 0.03, W_, H_, ROOF)
    cv.noise(3, 161)


def paint_shood(cv):
    """Short hood side: x = z - SH0 (0..3.45)."""
    W_, H_ = cv.wm, cv.hm
    cv.rect(0, 0, W_, H_, WHITE)
    cv.rect(0, 0, W_, 0.36, GREEN)
    cv.line([(0, 0.36), (W_, 0.36)], GREEN_DK, 0.02)
    doors = [0.12, 1.02, 2.0, 2.98]
    _joints(cv, doors, 0.04, H_ - 0.08)
    _louvre(cv, 1.18, 0.48, 1.84, 1.02)
    _port(cv, 0.57, 1.62)
    _port(cv, 0.57, 1.30)
    _port(cv, 2.49, 1.62)
    for x in (0.92, 1.9, 2.88):
        _handle(cv, x, 1.05)
    cv.rect(2.2, 0.55, 2.78, 0.95, (210, 214, 214))
    cv.line([(0, H_ - 0.06), (W_, H_ - 0.06)], WHITE_SH, 0.03)
    cv.rect(0, H_ - 0.03, W_, H_, ROOF)
    cv.noise(3, 162)


def _lamp(cv, x, y, r, col):
    cv.ellipse(x, y, r + 0.035, r + 0.035, (40, 42, 44))
    cv.ellipse(x, y, r, r, col)
    cv.ellipse(x - r * 0.3, y + r * 0.3, r * 0.35, r * 0.35, mk.mix(col, (255, 255, 255), 0.5))


def paint_end(cv, rear):
    """Hood end face seen from outside: x = 0..2.12 (left = +X at the front end, -X at the rear end), y above deck.
    Lamps where the tags are: white low (+-0.86, 0.55), red above (+-0.86, 0.95), twin top lamps (3D housings)."""
    W_, H_ = cv.wm, cv.hm
    cx = W_ * 0.5
    cv.rect(0, 0, W_, H_, WHITE)
    cv.rect(0, 0, W_, 0.36, GREEN)
    cv.line([(0, 0.36), (W_, 0.36)], GREEN_DK, 0.02)
    for sx in (-1, 1):
        x = cx + sx * 0.86
        _lamp(cv, x, 0.55, 0.085, C["lamp"])
        _lamp(cv, x, 0.95, 0.075, C["lamp_red"])
    # number-board panel + hand rails painted faintly, end door / grille on the long hood end
    if rear:
        cv.rect(cx - 0.55, 0.62, cx + 0.55, 1.42, (150, 156, 158))
        cv.rect(cx - 0.51, 0.66, cx + 0.51, 1.38, GRILLE)
        for k in range(16):
            x = cx - 0.49 + k * 0.063
            cv.rect(x, 0.66, x + 0.024, 1.38, (82, 88, 92))
    else:
        cv.rect(cx - 0.42, 0.62, cx + 0.42, 1.40, WHITE_SH)
        cv.frame(cx - 0.42, 0.62, cx + 0.42, 1.40, JOINT, 0.02)
        _handle(cv, cx + 0.32, 1.05)
    cv.rect(cx - 0.36, H_ - 0.40, cx + 0.36, H_ - 0.22, (60, 64, 68))        # number plate (no digits)
    cv.rect(cx - 0.33, H_ - 0.37, cx + 0.33, H_ - 0.25, (210, 214, 214))
    cv.frame(0.0, 0.0, W_, H_, JOINT, 0.02)
    cv.rect(0, H_ - 0.03, W_, H_, ROOF)
    cv.noise(3, 163 + rear)


def paint_cab_side(cv, mirror):
    """Cab side: canvas x = 0..3.35, y above the deck (0..CR - FY1). mirror=False: +X side, x = z - LH1;
    mirror=True: -X side, x = SH0 - z (the canvas is seen with the front on the left). The VR logo is drawn
    unmirrored on both."""
    W_, H_ = cv.wm, cv.hm

    def X(z):
        return (SH0 - z) if mirror else (z - LH1)
    cv.rect(0, 0, W_, H_, WHITE)
    _vr_logo(cv, 0.14, 1.52 - FY1 + 0.0, 3.0, 1.70, GREEN, WHITE)
    y0, y1 = CAB_WIN_Y[0] - FY1, CAB_WIN_Y[1] - FY1
    # window band: black surrounds, glass
    for za, zb in CAB_WINS:
        a, b = sorted((X(za), X(zb)))
        cv.rrect(a - 0.05, y0 - 0.05, b + 0.05, y1 + 0.05, 0.07, C["black"])
        cv.glass(a, y0, b, y1, r=0.05, tint=(38, 48, 58))
    # door: outline gap, window, handle, rails (3D) beside it
    a, b = sorted((X(DOOR[0]), X(DOOR[1])))
    cv.frame(a, 0.08, b, 4.14 - FY1, (70, 74, 78), 0.022)       # door gap over the logo
    cv.rrect(a + 0.08, y0 - 0.02, b - 0.08, y1 - 0.02, 0.05, C["black"])
    cv.glass(a + 0.11, y0 + 0.01, b - 0.11, y1 - 0.05, r=0.04, tint=(38, 48, 58))
    hx = (a + 0.08) if mirror else (b - 0.10)
    cv.rect(hx, 1.30, hx + 0.03, 1.50, (80, 84, 88))
    # recessed ladder below the door shows in the frame painting; kick plate here
    cv.rect(a + 0.03, 0.08, b - 0.03, 0.22, (150, 156, 158))
    # panel joint at the front corner, eaves line
    _joints(cv, [X(SH0 - 0.22)], 0.05, y1 + 0.1)
    cv.line([(0, CY - FY1), (W_, CY - FY1)], WHITE_SH, 0.025)
    cv.rect(0, CRS - FY1 - 0.02, W_, H_, ROOF)
    cv.noise(3, 171 + int(mirror))


def paint_cab_end(cv):
    """Cab end wall above CE_Y: x = 0..2*CW (centred), y = CE_Y..CR. Two windows with a centre pillar + wipers."""
    W_, H_ = cv.wm, cv.hm
    cx = W_ * 0.5
    cv.rect(0, 0, W_, H_, WHITE)
    y0, y1 = CAB_WIN_Y[0] - CE_Y, CAB_WIN_Y[1] - CE_Y + 0.02
    for sx in (-1, 1):
        a, b = sorted((cx + sx * 0.07, cx + sx * 1.36))
        cv.rrect(a - 0.05, y0 - 0.05, b + 0.05, y1 + 0.05, 0.08, C["black"])
        cv.glass(a, y0, b, y1, r=0.06, tint=(38, 48, 58))
        m = (a + b) * 0.5
        cv.line([(m - 0.30, y0 + 0.05), (m + 0.30, y0 + 0.07)], (16, 16, 18), 0.018)     # parked wiper
    cv.line([(0, CY - CE_Y), (W_, CY - CE_Y)], WHITE_SH, 0.02)
    cv.rect(0, CRS - CE_Y - 0.02, W_, H_, ROOF)
    cv.noise(3, 175)


def paint_frame(cv):
    """Frame side: x = z - FZ0 (0..16.5), y = height - FY0 (0..0.63). Grey sole bar, white chequer-plate edge,
    the recessed cab ladder, yellow corner steps' brackets."""
    W_, H_ = cv.wm, cv.hm
    cv.rect(0, 0, W_, H_, FRAME)
    cv.rect(0, H_ - 0.06, W_, H_, (214, 218, 216))
    cv.line([(0, H_ - 0.065), (W_, H_ - 0.065)], FRAME_DK, 0.015)
    cv.rect(0, 0, W_, 0.025, FRAME_DK)
    a, b = DOOR[0] - FZ0 + 0.04, DOOR[1] - FZ0 - 0.04
    cv.rect(a, 0.0, b, H_ - 0.07, (30, 32, 34))
    for k in range(3):
        y = 0.10 + k * 0.17
        cv.rect(a + 0.02, y, b - 0.02, y + 0.035, (150, 156, 158))
    for z in (2.3, 4.6, 7.0, 13.4, 15.2):        # lifting / jacking points
        cv.ellipse(z, 0.30, 0.05, 0.05, FRAME_DK)
    for z in (0.0, W_ - 0.45):
        cv.rect(z, 0.0, z + 0.45, H_ - 0.07, (232, 196, 30))
        for k in range(3):
            xx = z + 0.05 + k * 0.15
            cv.poly([(xx, 0.0), (xx + 0.07, 0.0), (xx + 0.17, H_ - 0.07), (xx + 0.10, H_ - 0.07)], (30, 30, 30))
    cv.noise(4, 181)


def paint_roof(cv):
    """Hood roofs: x across (0..2*HW), y along z (0 at the rear .. L at the top of the canvas)."""
    W_, H_ = cv.wm, cv.hm
    cv.rect(0, 0, W_, H_, ROOF)
    cx = W_ * 0.5
    # radiator fan grilles on the long hood near its outer end, soot around the stack
    for zc in (1.55, 2.75):
        cv.ellipse(cx, zc, 0.52, 0.52, (150, 156, 158))
        cv.ellipse(cx, zc, 0.46, 0.46, (40, 44, 48))
        for k in range(1, 4):
            cv.ellipse(cx, zc, 0.46 * k / 4.0, 0.46 * k / 4.0, None, outline=(96, 100, 104), ow=0.02)
        cv.line([(cx - 0.46, zc), (cx + 0.46, zc)], (96, 100, 104), 0.03)
        cv.line([(cx, zc - 0.46), (cx, zc + 0.46)], (96, 100, 104), 0.03)
    for k in range(10):
        r = 0.9 - k * 0.07
        cv.ellipse(cx, STACK_Z - 0.2, r * 0.9, r, mk.mix(ROOF, (90, 90, 88), 0.06 + k * 0.05))
    for z in [1.0 + 0.9 * i for i in range(10)] + [13.25, 14.2, 15.2, 16.2]:
        cv.line([(0, z), (W_, z)], JOINT, 0.02)
    cv.rect(cx - 0.4, 14.5, cx + 0.4, 15.6, (196, 200, 200))          # short hood hatch
    cv.frame(cx - 0.4, 14.5, cx + 0.4, 15.6, JOINT, 0.025)
    cv.noise(4, 183)


# ------------------------------------------------------------------------------------------------ geometry helpers
def prism_x(s, prof, x0, x1, side_kind, loop_kinds):
    """Prism along X of a convex (z, y) profile (counter-clockwise or not): side faces at x0 / x1 get side_kind,
    loop face i (prof[i] -> prof[i+1]) gets loop_kinds[i]."""
    n = len(prof)
    cz = sum(p[0] for p in prof) / n
    cy = sum(p[1] for p in prof) / n
    for x, sx in ((x0, -1.0), (x1, 1.0)):
        for i in range(1, n - 1):
            s.add_out((x, prof[0][1], prof[0][0]), (x, prof[i][1], prof[i][0]), (x, prof[i + 1][1], prof[i + 1][0]),
                      side_kind, (sx, 0.0, 0.0))
    for i in range(n):
        j = (i + 1) % n
        (za, ya), (zb, yb) = prof[i], prof[j]
        mz, my = (za + zb) * 0.5 - cz, (ya + yb) * 0.5 - cy
        k = loop_kinds[i]
        if k is None:
            continue
        s.quad_out((x0, ya, za), (x1, ya, za), (x1, yb, zb), (x0, yb, zb), k, (0.0, my, mz))


def frame_geo(s, detail):
    """Frame: side plates, deck, beams; the bottom rises toward the beams (FYE)."""
    prof = [(FZ0, FYE), (FZ0, FY1), (FZ1, FY1), (FZ1, FYE)]
    if detail:
        prof += [(FZ1 - 0.9, FY0), (FZ0 + 0.9, FY0)]
        loops = [K("frame"), ("dp", "deck"), K("frame"), K("black"), K("black"), K("black")]
    else:
        prof += [(FZ1 - 0.9, FY0), (FZ0 + 0.9, FY0)]
        loops = [K("frame"), ("dp", "deck"), K("frame"), None, None, None]
    prism_x(s, prof, -FW, FW, ("dp", "frame"), loops)


def hood_section(level):
    if level == "lo":
        return section(2 * HW, FY1, HY - HR, HY, sh=HR, nsh=1)
    return section(2 * HW, FY1, HY - HR, HY, sh=HR, nsh=3 if level == "det" else 2)


def drop_bottom(sp, s, ny=-0.9):
    for a, b, c, k in sp.t:
        if M.face_normal(a, b, c)[1] < ny:
            continue
        s.t.append((a, b, c, k))


def hoods_geo(s, level):
    sec = hood_section(level)
    sp = Soup()
    loft_closed(sp, [(LH0, sec), (LH1 + 0.02, sec)], ("dp", "lhood"), cap0=True, cap1=False)
    loft_closed(sp, [(SH0 - 0.02, sec), (SH1, sec)], ("dp", "shood"), cap0=False, cap1=True)
    drop_bottom(sp, s)


def cab_section(level):
    if level == "lo":
        return section(2 * CW, FY1, CY, CRS, sh=0.40, nsh=1)
    if level == "mid":
        return section(2 * CW, FY1, CY, CRS, sh=0.42, nsh=2, crown=CR - CRS)
    return section(2 * CW, FY1, CY, CRS, sh=0.42, nsh=4, crown=CR - CRS)


def cab_geo(s, level):
    sec = cab_section(level)
    sp = Soup()
    loft_closed(sp, [(LH1, sec), (SH0, sec)], ("dp", "cab"), cap0=False, cap1=False)
    drop_bottom(sp, s)
    # end walls: textured part above CE_Y (polygon), white strips beside the hoods below it
    up = [(CW, CE_Y)] + [p for p in sec if p[1] > CE_Y + 1e-6] + [(-CW, CE_Y)]
    cx = sum(p[0] for p in up) / len(up)
    cy = sum(p[1] for p in up) / len(up)
    if level == "lo":
        cx, cy = up[0]
    for z, sg in ((LH1, -1.0), (SH0, 1.0)):
        for i in range(len(up)):
            j = (i + 1) % len(up)
            s.add_out((cx, cy, z), (up[i][0], up[i][1], z), (up[j][0], up[j][1], z), ("dp", "cabE"),
                      (0.0, 0.0, sg))
        for sx in (1, -1):
            x0, x1 = sorted((sx * (HW - 0.02), sx * CW))
            s.quad_out((x0, FY1, z), (x0, CE_Y, z), (x1, CE_Y, z), (x1, FY1, z), K("white"), (0.0, 0.0, sg))


def stack_geo(s, seg):
    cyl_soup(s, (0.0, HY - 0.03, STACK_Z), (0.0, STACK_T, STACK_Z), STACK_R, seg, K("black"), caps=True)
    if seg >= 10:
        cyl_soup(s, (0.0, STACK_T - 0.10, STACK_Z), (0.0, STACK_T + 0.02, STACK_Z), STACK_R + 0.035, seg,
                 K("black"), caps=False)
        box_soup(s, -0.38, 0.38, HY - 0.03, HY + 0.05, STACK_Z - 0.38, STACK_Z + 0.36, K("dkgrey"), skip=("-y",))


def rail_line(s, pts, kind=K("rail"), w=0.042):
    for a, b in zip(pts[:-1], pts[1:]):
        beam_soup(s, a, b, w, w, kind, skip_ends=True)


def railings(s, full):
    """Walkway railings at the deck edges + across the end platforms. full=False: top rails + end posts only."""
    xr = FW - 0.07
    yt, ym = FY1 + 1.02, FY1 + 0.52
    runs = [(LH0 + 0.15, LH1 - 0.35), (SH0 + 0.30, SH1 - 0.15)]
    for sx in (1, -1):
        x = sx * xr
        for z0, z1 in runs:
            n = max(2, int(round((z1 - z0) / 1.45)) + 1)
            posts = [z0 + (z1 - z0) * i / (n - 1) for i in range(n)]
            rail_line(s, [(x, yt, z0), (x, yt, z1)])
            if full:
                rail_line(s, [(x, ym, z0), (x, ym, z1)])
                for z in posts:
                    rail_line(s, [(x, FY1, z), (x, yt + 0.02, z)])
            else:
                for z in (z0, z1):
                    rail_line(s, [(x, FY1, z), (x, yt + 0.02, z)])
    # end platforms: corner posts, rails along the side to the hood corner and across the end
    for ze, sg in ((FZ0 + 0.08, -1), (FZ1 - 0.08, 1)):
        zh = LH0 + 0.15 if sg < 0 else SH1 - 0.15
        for sx in (1, -1):
            x = sx * xr
            rail_line(s, [(x, FY1, ze), (x, yt + 0.02, ze)])
            rail_line(s, [(x, yt, ze), (x, yt, zh)])
            if full:
                rail_line(s, [(x, ym, ze), (x, ym, zh)])
                xi = sx * (HW - 0.05)
                rail_line(s, [(xi, FY1, ze), (xi, yt + 0.02, ze)])
        rail_line(s, [(-xr, yt, ze), (xr, yt, ze)])
        if full:
            rail_line(s, [(-xr, ym, ze), (xr, ym, ze)])


def lamp_parts(s, z, sg):
    """Lamp housings on a hood end face at z (sg = +1 front end): low white + red per side, twin top lamps."""
    for sx in (1, -1):
        x = sx * 0.86
        for y, r, cap in ((FY1 + 0.55, 0.085, "lamp"), (FY1 + 0.95, 0.075, "red")):
            cyl_soup(s, (x, y, z), (x, y, z + sg * 0.06), r + 0.03, 8, K("black"), caps=True, cap_kind=K(cap))
    # twin top lamps on a bracket at the top edge
    box_soup(s, -0.28, 0.28, HY - 0.16, HY - 0.10, *sorted((z, z + sg * 0.10)), K("dkgrey"))
    for x in (-0.12, 0.12):
        cyl_soup(s, (x, HY - 0.09, z - sg * 0.02), (x, HY - 0.09, z + sg * 0.12), 0.095, 8, K("dkgrey"), caps=True,
                 cap_kind=K("lamp"))


def end_steps(s):
    """Yellow end steps under the frame corners (both ends, both sides)."""
    for ze, sg in ((FZ0, 1), (FZ1, -1)):
        z0, z1 = sorted((ze + sg * 0.05, ze + sg * 0.50))
        for sx in (1, -1):
            xa, xb = sorted((sx * (FW - 0.02), sx * (FW - 0.48)))
            for y in (0.40, 0.66):
                box_soup(s, xa, xb, y - 0.04, y, z0, z1, K("yellow"), skip=("-y",))
            for xx in (xa, xb - 0.04):
                box_soup(s, xx, xx + 0.04, 0.36, FYE, z0, z0 + 0.04, K("yellow"), skip=("-y", "+y"))


# ------------------------------------------------------------------------------------------------ vehicle
class Dr16(Vehicle):
    def __init__(self):
        Vehicle.__init__(self, "dr16", "dr16", L, 2 * FW, 4.75, front_cab=True, rear_cab=True, livery=GREEN)
        self.bogies = list(BOGIES)
        self.wb = 2.8
        self.wheel_r = 0.625
        self.bogie_len = 3.9
        self.bogie_top = 1.05
        self.notes = "diesel-electric hood unit, one off-centre cab (long hood rear, short hood front)"
        self.tags = []
        zf, zr = SH1 + 0.08, LH0 - 0.08
        for nm, x, y in (("lamp_%sl", 0.86, FY1 + 0.55), ("lamp_%sr", -0.86, FY1 + 0.55),
                         ("tail_%sl", 0.86, FY1 + 0.95), ("tail_%sr", -0.86, FY1 + 0.95),
                         ("lamp_%st", 0.0, HY - 0.09)):
            self.tags.append((nm % "f", (x, y, round(zf + (0.06 if nm.endswith("t") else 0.0), 3)), (0, 0, 1)))
            self.tags.append((nm % "r", (-x if x else 0.0, y, round(zr - (0.06 if nm.endswith("t") else 0.0), 3)), (0, 0, -1)))

    # ---------------------------------------------------------------- texture
    def build_atlas(self):
        at = Atlas(LAYOUT)
        pend = []

        def paint(name, wm, hm, ppm, fn, *a):
            cv = Canvas(wm, hm, ppm, WHITE)
            del pend[:]
            rs._defer_noise(cv, pend)
            fn(cv, *a)
            rs._flush_noise(cv, pend)
            at.put(name, cv.img)
        paint("lhood", LH1 - LH0, HY - FY1, PPM, paint_lhood)
        paint("shood", SH1 - SH0, HY - FY1, PPM, paint_shood)
        paint("endF", 2 * HW, HY - FY1, PPM_E, paint_end, 0)
        paint("endR", 2 * HW, HY - FY1, PPM_E, paint_end, 1)
        paint("roof", 2 * HW, L, 40.0, paint_roof)
        paint("cabE", 2 * CW, CR - CE_Y, PPM_E, paint_cab_end)
        paint("frame", FZ1 - FZ0, FY1 - FY0, PPM, paint_frame)
        paint("cabR", SH0 - LH1, CR - FY1, PPM_E, paint_cab_side, False)
        paint("cabL", SH0 - LH1, CR - FY1, PPM_E, paint_cab_side, True)
        sp = Canvas(4.0, 1.0, 40.0, (128, 130, 132))
        at.put("spare", sp.img)
        bo = Canvas(3.6, 4.5, 80.0, C["under"])
        rs.paint_bogie(bo, self)
        rs.paint_details(bo, self)
        at.put("bogie", bo.img)
        for k, r in rs.DETAIL.items():
            at.regions[k] = r
        x, y, w, h = LAYOUT["sw"]
        at.regions["sw_a"] = (x, y, w, h // 2)
        at.regions["sw_b"] = (x, y + h // 2, w, h // 2)
        at.swatches("sw_a", SW_A)
        at.swatches("sw_b", SW_B)
        self.atlas = at
        return at.images((self.tex_hi, 128))

    # ---------------------------------------------------------------- uv rules
    def uvfun(self, kind, p, n, ce):
        if kind[0] != "dp":
            return Vehicle.uvfun(self, kind, p, n, ce)
        at = self.atlas
        part = kind[1]
        x, y, z = p
        if part in ("lhood", "shood"):
            if n[1] > 0.8:
                return at.uv("roof", (x + HW) / (2 * HW), 1.0 - z / L)
            t = (HY - y) / (HY - FY1)
            if n[2] < -0.7:
                return at.uv("endR", (x + HW) / (2 * HW), t)
            if n[2] > 0.7:
                return at.uv("endF", (HW - x) / (2 * HW), t)
            z0, z1 = (LH0, LH1) if part == "lhood" else (SH0, SH1)
            return at.uv(part, (z - z0) / (z1 - z0), t)
        if part == "cab":
            if n[1] > 0.85:
                return at.sw["white"]
            t = (CR - y) / (CR - FY1)
            if n[0] >= 0:
                return at.uv("cabR", (z - LH1) / (SH0 - LH1), t)
            return at.uv("cabL", (SH0 - z) / (SH0 - LH1), t)
        if part == "cabE":
            t = (CR - y) / (CR - CE_Y)
            if ce[2] > (LH1 + SH0) * 0.5:
                return at.uv("cabE", (CW - x) / (2 * CW), t)
            return at.uv("cabE", (x + CW) / (2 * CW), t)
        if part == "frame":
            return at.uv("frame", (z - FZ0) / (FZ1 - FZ0), (FY1 - y) / (FY1 - FY0))
        if part == "deck":
            return at.sw["deck"]
        return at.sw["white"]

    # ---------------------------------------------------------------- geometry
    def lod_geo(self, which):
        s = Soup()
        if which == "det":
            self.geo_det(s)
        elif which == "hi0":
            self.geo_mid(s)
        elif which in ("lo0", "hi1"):
            self.geo_lo(s)
        elif which == "lo1":
            self.geo_far(s)
        else:
            self.geo_brick(s)
        mat = self.mat
        g = s.to_geo(self.uvfun, lambda k: mat, crease=32.0)
        mk.prelight(g, mk.TRAIN_LIGHT, wrap=0.85)
        return g

    def geo_det(self, s):
        frame_geo(s, True)
        hoods_geo(s, "det")
        cab_geo(s, "det")
        stack_geo(s, 12)
        # cab roof: AC unit with louvred sides + fan, horns, mirrors, door rails, sun-visor strips
        D.roof_unit(s, 11.55, 1.30, 1.00, 0.32, CR - 0.02, louvre=True, fans=1, kind=K("white"))
        for zc, sg in ((SH0 - 0.25, 1), (LH1 + 0.25, -1)):
            D.horn(s, 0.32, CR - 0.06, zc, sg)
            D.horn(s, -0.32, CR - 0.06, zc - sg * 0.12, sg)
        for sx in (1, -1):
            for zc, sg in ((SH0 - 0.06, 1), (LH1 + 0.06, -1)):
                beam_soup(s, (sx * CW, 3.95, zc), (sx * (CW + 0.15), 3.98, zc + sg * 0.04), 0.03, 0.03, K("dkgrey"),
                          skip_ends=True)
                box_soup(s, *sorted((sx * (CW + 0.13), sx * (CW + 0.19))), 3.82, 4.10,
                         *sorted((zc + sg * 0.02, zc + sg * 0.20)), K("black"))
            for zz in DOOR:
                D.handrail(s, sx * CW, FY1 + 0.15, 3.0, zz + (0.07 if zz == DOOR[1] else -0.07), off=0.05)
        D.step(s, (DOOR[0] + DOOR[1]) * 0.5, DOOR[1] - DOOR[0] - 0.08, 0.40, FW - 0.02, 0.22, both=True)
        for zc in self.bogies:
            D.bogie_det(s, zc, self, "loco")
        # underframe: fuel tank between the bogies, air reservoirs, battery boxes
        D.cbox(s, 1.20, 0.34, FY0 + 0.04, 5.95, 11.65, 0.10, K("black"))
        for sx in (1, -1):
            D.air_tank(s, 6.3, 11.3, sx * 1.33, 0.56, 0.17)
        D.under_boxes(s, [(1.25, 2.05, 0.30, 1.2, "dkgrey"), (15.55, 16.25, 0.30, 1.2, "dkgrey")], FY0 + 0.02)
        railings(s, True)
        lamp_parts(s, SH1, 1)
        lamp_parts(s, LH0, -1)
        end_steps(s)
        D.buffers_det(s, 0.0, -1, beam=False)
        D.buffers_det(s, L, 1, beam=False)

    def geo_mid(self, s):
        frame_geo(s, True)
        hoods_geo(s, "mid")
        cab_geo(s, "mid")
        stack_geo(s, 8)
        D.cbox(s, 0.50, CR - 0.08, CR + 0.30, 10.9, 12.2, 0.10, K("white"))
        for zc in self.bogies:
            D.bogie_mid(s, zc, self)
        box_soup(s, -1.20, 1.20, 0.34, FY0 + 0.04, 5.95, 11.65, K("black"), skip=("+y",))
        railings(s, False)
        D.buffers_mid(s, 0.0, -1)
        D.buffers_mid(s, L, 1)
        for z, sg in ((SH1, 1), (LH0, -1)):
            for x in (-0.12, 0.12):
                cyl_soup(s, (x, HY - 0.09, z), (x, HY - 0.09, z + sg * 0.10), 0.095, 6, K("dkgrey"), caps=True,
                         cap_kind=K("lamp"))

    def geo_lo(self, s):
        """VM LOD0 (~100 tris): chamfered frame / hoods / cab, stack box, bogie sides, tank."""
        sp = Soup()
        prism_x(sp, [(FZ0, FYE), (FZ0, FY1), (FZ1, FY1), (FZ1, FYE)], -FW, FW, ("dp", "frame"),
                [K("frame"), ("dp", "deck"), K("frame"), None])
        s.merge(sp)
        hoods_geo(s, "lo")
        cab_geo(s, "lo")
        box_soup(s, -STACK_R, STACK_R, HY - 0.03, STACK_T, STACK_Z - STACK_R, STACK_Z + STACK_R, K("black"),
                 skip=("-y",))
        for zc in self.bogies:
            rs.bogie_lo(s, zc, self)
        box_soup(s, -1.2, 1.2, 0.34, FYE, 5.95, 11.65, K("black"), skip=("+y", "-z", "+z"))

    def geo_far(self, s):
        """lo LOD1 (~44 tris): boxes for frame, hoods, cab + bogie side quads."""
        prism_x(s, [(FZ0, FYE), (FZ0, FY1), (FZ1, FY1), (FZ1, FYE)], -FW, FW, ("dp", "frame"),
                [K("frame"), ("dp", "deck"), K("frame"), None])
        for z0, z1, part, ends in ((LH0, LH1, "lhood", ("+z", "-y")), (SH0, SH1, "shood", ("-z", "-y"))):
            box_soup(s, -HW, HW, FY1, HY, z0, z1, ("dp", part), skip=ends)
        box_soup(s, -CW, CW, FY1, CRS, LH1, SH0, ("dp", "cab"), skip=("-y", "-z", "+z"))
        for z, sg in ((LH1, -1), (SH0, 1)):
            s.quad_out((-CW, HY, z), (-CW, CRS, z), (CW, CRS, z), (CW, HY, z), ("dp", "cabE"), (0, 0, sg))
        for zc in self.bogies:
            hl = self.bogie_len * 0.5
            kind = ("bogie", zc, hl, 0.10, self.bogie_top)
            for sx in (1, -1):
                x = sx * 1.12
                s.quad_out((x, 0.10, zc - hl), (x, self.bogie_top, zc - hl), (x, self.bogie_top, zc + hl),
                           (x, 0.10, zc + hl), kind, (sx, 0, 0))

    def geo_brick(self, s):
        """lo LOD2 (~20 tris): frame sides, one hood box, cab box."""
        for sx in (1, -1):
            x = sx * FW
            s.quad_out((x, FY0, FZ0), (x, FY1, FZ0), (x, FY1, FZ1), (x, FY0, FZ1), ("dp", "frame"), (sx, 0, 0))
        box_soup(s, -HW, HW, FY1, HY, LH0, SH1, K("white"), skip=("-y",))
        box_soup(s, -CW, CW, HY - 0.3, CRS, LH1, SH0, ("dp", "cab"), skip=("-y", "-z", "+z"))


def dr16_vehicle():
    return Dr16()


def extra_previews(kit, v, mlo, mhi):
    """A6 sheet: both sides (the VR logo must read on both), long-hood end, cab close-up, top view."""
    from assetkit import preview as V
    from PIL import Image
    import preview_models as PV
    pw, ph = 480, 300
    c = (0.0, 2.6, L * 0.5)
    side = max(L * 0.32, 5.75 * 0.8)
    cams = [
        ("hi LOD0 side (+X)", V.Camera((L * 2.0, c[1], c[2]), c, ortho=side)),
        ("hi LOD0 side (-X)", V.Camera((-L * 2.0, c[1], c[2]), c, ortho=side)),
        ("hi LOD0 rear (-Z, long hood)", V.Camera((0.0, 2.6, -40.0), (0.0, 2.6, 0.0), ortho=5.75 * 0.62)),
        ("hi LOD0 cab close (+X)", V.Camera((7.5, 3.4, 16.5), (0.0, 2.9, 10.8), fov=50.0)),
        ("hi LOD0 3/4 rear left (-X)", V.Camera((-13.0, 6.5, -13.0), c, fov=34.0)),
        ("hi LOD0 top", V.Camera((0.0, 60.0, L * 0.5 + 0.01), (0.0, 0.0, L * 0.5), ortho=side)),
    ]
    sheet = Image.new("RGB", (pw * 3, ph * 2), (90, 90, 96))
    for i, (name, cam) in enumerate(cams):
        img = V.render([mhi], cam, (pw, ph), lod=0, tex_dirs=kit.tex_dirs, bg=PV.BG)
        PV._lbl(img, name)
        sheet.paste(img, ((i % 3) * pw, (i // 3) * ph))
    kit.save_preview("dr16_views.png", sheet)
