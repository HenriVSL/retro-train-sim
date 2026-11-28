"""body.py - A5 body helpers: monotone curves for nose profiles, body stations at three resolutions (lo = VM,
mid = hi LOD1, det = hi LOD0) from one shape function, and detailed side-painting helpers (framed windows with an
interior hint, doors with gaps / rubber edges / windows / buttons, panel joints).

shape(z) -> dict(w, yb, ys, yr, sh[, wt, wb, crown, low]) describes the closed cross-section at z:
  w  = width at the side (max), yb = body bottom, ys = cant line (top of the straight side), yr = roof top,
  sh = shoulder half-width (rounding from the cant line to the roof), wt = width at ys (tumblehome),
  wb = width at the bottom (skirt tumblehome), crown = roof camber (det only), low = height of the lower
  profile point (default yb + 0.3 * (ys - yb))."""
import mk
from mk import C, section


def mono(table):
    """Monotone cubic (Fritsch-Carlson) through [(x, y), ...] (x increasing); returns f(x), clamped at the ends."""
    xs = [float(a) for a, b in table]
    ys = [float(b) for a, b in table]
    n = len(xs)
    d = [(ys[i + 1] - ys[i]) / (xs[i + 1] - xs[i]) for i in range(n - 1)]
    m = [0.0] * n
    m[0], m[-1] = d[0], d[-1]
    for i in range(1, n - 1):
        if d[i - 1] * d[i] <= 0:
            m[i] = 0.0
        else:
            w1 = 2 * (xs[i + 1] - xs[i]) + (xs[i] - xs[i - 1])
            w2 = (xs[i + 1] - xs[i]) + 2 * (xs[i] - xs[i - 1])
            m[i] = (w1 + w2) / (w1 / d[i - 1] + w2 / d[i])

    def f(x):
        if x <= xs[0]:
            return ys[0]
        if x >= xs[-1]:
            return ys[-1]
        lo, hi = 0, n - 1
        while hi - lo > 1:
            k = (lo + hi) // 2
            if xs[k] <= x:
                lo = k
            else:
                hi = k
        h = xs[hi] - xs[lo]
        t = (x - xs[lo]) / h
        h00 = (1 + 2 * t) * (1 - t) ** 2
        h10 = t * (1 - t) ** 2
        h01 = t * t * (3 - 2 * t)
        h11 = t * t * (t - 1)
        return h00 * ys[lo] + h10 * h * m[lo] + h01 * ys[hi] + h11 * h * m[hi]
    return f


def sec(p, level):
    """Cross-section points for shape params p at level 'lo' | 'mid' | 'det'."""
    w, yb, ys, yr = p["w"], p["yb"], p["ys"], p["yr"]
    wt = p.get("wt")
    wb = p.get("wb")
    sh = min(p["sh"], min(w, wt if wt is not None else w) * 0.5 - 0.06)
    hgt = ys - yb
    if level == "lo":
        return section(w, yb, ys, yr, sh=sh, nsh=1, wt=wt)
    ch = min(0.07, hgt * 0.1)
    if level == "mid":
        return section(w, yb, ys, yr, sh=sh, ch=ch, nsh=3, ym=yb + hgt * 0.5, wm=w, wt=wt, wb=wb)
    low = p.get("low", yb + 0.3 * hgt)
    low = min(max(low, yb + ch + 0.02), ys - 0.04)
    mid = min(max(p.get("mid", yb + 0.62 * hgt), low + 0.02), ys - 0.02)
    return section(w, yb, ys, yr, sh=sh, ch=ch, nsh=p.get("nsh", 5), wt=wt, wb=wb,
                   mids=[(low, w), (mid, p.get("wm", w))], crown=p.get("crown", 0.0))


def stations(shape, zs, level):
    out = []
    for z in sorted(set(round(x, 4) for x in zs)):
        out.append((z, sec(shape(z), level)))
    return out


def fill(v, shape, zs_lo, zs_mid, zs_det):
    v.stations_lo = stations(shape, zs_lo, "lo")
    v.stations_hi = stations(shape, zs_mid, "mid")
    v.stations_det = stations(shape, zs_det, "det")


def nose_ds(ds, L):
    """Distances from the cab face -> z values."""
    return [L - d for d in ds]


# ------------------------------------------------------------------------------------------------ painting
BAND = (52, 56, 60)
RUBBER = (22, 24, 26)


def window(cv, z0, y0, z1, y1, r=0.08, frame=RUBBER, fw=0.035, tint=None, seats=True, rim=None):
    """Framed passenger window: rubber frame (+ optional light rim), tinted glass with sky gradient, faint seat backs
    and a mullion-free pane (the 512 atlas shows it at ~4 cm/px)."""
    if rim is not None:
        cv.rrect(z0 - fw - 0.025, y0 - fw - 0.025, z1 + fw + 0.025, y1 + fw + 0.025, r + fw + 0.02, rim)
    cv.glass(z0, y0, z1, y1, r=r, frame=frame, fw=fw, tint=tint)
    if seats and (z1 - z0) > 0.5:
        g = tint or C["glass"]
        dk = mk.shade(g, 0.8)
        n = max(1, int((z1 - z0) / 0.5))
        for k in range(n):
            zc = z0 + (z1 - z0) * (k + 0.5) / n
            cv.rrect(zc - 0.10, y0 + 0.02, zc + 0.10, y0 + (y1 - y0) * 0.36, 0.05, dk)


def windows(cv, z0, z1, y0, y1, n, gap=0.18, r=0.08, **kw):
    if n <= 0:
        return
    w = (z1 - z0 - gap * (n - 1)) / n
    for i in range(n):
        a = z0 + i * (w + gap)
        window(cv, a, y0, a + w, y1, r=r, **kw)


def door(cv, v, zc, w, y0, y1, col, split=True, win=True, edge=None, button=(70, 200, 90), win_y0=None,
         record=True, rubber=RUBBER, wr=0.06):
    """Plug / sliding door: dark gap outline, leaves in `col`, rubber centre seal, tall windows, an open button,
    optional coloured edge lining (edge = rgb)."""
    cv.rrect(zc - w / 2 - 0.045, y0 - 0.01, zc + w / 2 + 0.045, y1 + 0.045, 0.05, RUBBER)
    if edge is not None:
        cv.rrect(zc - w / 2 - 0.02, y0, zc + w / 2 + 0.02, y1 + 0.02, 0.04, edge)
        cv.rect(zc - w / 2 + 0.035, y0, zc + w / 2 - 0.035, y1 - 0.035, col)
    else:
        cv.rect(zc - w / 2, y0, zc + w / 2, y1, col)
    if split:
        cv.rect(zc - 0.018, y0, zc + 0.018, y1, rubber)
    if win:
        wy0 = y0 + (y1 - y0) * 0.42 if win_y0 is None else win_y0
        if split:
            for sgn in (-1, 1):
                a = zc + sgn * w * 0.25
                cv.glass(a - w * 0.17, wy0, a + w * 0.17, y1 - 0.16, r=wr, frame=RUBBER, fw=0.025)
        else:
            cv.glass(zc - w * 0.32, wy0, zc + w * 0.32, y1 - 0.16, r=wr, frame=RUBBER, fw=0.025)
    if button is not None:
        bz = zc + w / 2 + 0.16
        by = y0 + 0.95
        cv.ellipse(bz, by, 0.045, 0.045, RUBBER)
        cv.ellipse(bz, by, 0.032, 0.032, button)
    if record:
        v.doors.append((round(zc, 3), round(w, 3), round(y0, 3), round(y1, 3)))


def cab_door(cv, z0, z1, y0, y1, col, frame=(120, 124, 128), win=True, handle=(150, 154, 156)):
    """Crew door: thin outline, window in the upper part, handle."""
    cv.rect(z0, y0, z1, y1, col)
    cv.frame(z0, y0, z1, y1, frame, 0.025)
    if win:
        cv.glass(z0 + 0.1, y0 + (y1 - y0) * 0.62, z1 - 0.1, y1 - 0.12, r=0.05, frame=RUBBER, fw=0.025)
    cv.rect(z1 - 0.14, y0 + (y1 - y0) * 0.5, z1 - 0.1, y0 + (y1 - y0) * 0.5 + 0.18, handle)


def joints(cv, zs, y0, y1, col):
    for z in zs:
        cv.line([(z, y0), (z, y1)], col, 0.012)


def gradient_rect(cv, x0, y0, x1, y1, ctop, cbot):
    cv.vgrad(x0, y0, x1, y1, ctop, cbot)
