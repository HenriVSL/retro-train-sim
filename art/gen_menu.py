"""gen_menu.py - task A4: menu backdrops, opaque 640x480 (x2: 1280x960) pictures drawn stretched to the 800-unit
UI (800x600 at 4:3; at 5:4 scale to cover and crop the sides or stretch 6 %):
  menu_service.bmp  service select: a Finnish commuter platform at dusk (canopy, blue name board, catenary, two
                    tracks, suburb skyline, a train's headlights far away). Calm, darker left part for the list.
  menu_gallery.bmp  rolling-stock gallery: depot hall at night with a turntable in a spotlight; the 3D model stands
                    on the turntable centre.
Why 640x480 and not 800x600: 800x600 x2 would be 1600x1200 = 35 tiles (> ART_MAX_TILES 32); 1280x960 = 20 tiles,
640x480 = 6 tiles. Soft scenery tolerates the 1.25x stretch (bilinear) at 800x600 and is ~1:1 at 1400x1050 with x2.
"""
import math
import os
from common import Image, ImageDraw, SS, HDR, rng, mix, shade, clamp8, save_bmp, out_dir, PREVIEW_DIR, \
    no_key_colour, F_ARIAL_B, F_TAHOMA_B, F_NARROW_B
import common

MW, MH = 640, 480

# ------------------------------------------------------------------ service backdrop: platform at dusk
VX, VY = 430.0, 228.0     # vanishing point (horizon row VY)
FOC = 480.0
EYE = 2.3                 # eye height above rail level (standing on the 0.55 m platform)
PLAT_H = 0.55
PLAT_EDGE = -2.15         # platform edge x (m, camera x = 0); our track centre at -4.0, the other at -8.7
TRACKS = (-4.0, -8.7)
ROOF_H = 3.95
CALM = (16, 64, 372, 392)  # suggested list area (x, y, w, h) in backdrop pixels


def P(x, h, z):
    return (VX + x * FOC / z, VY + (EYE - h) * FOC / z)


def quad(ss, x0, x1, h0, h1, z0, z1, col):
    """Quad on a plane of constant height (h0 == h1) or a vertical face (x0 == x1)."""
    if h0 == h1:
        pts = [P(x0, h0, z0), P(x1, h0, z0), P(x1, h0, z1), P(x0, h0, z1)]
    else:
        pts = [P(x0, h0, z0), P(x0, h1, z0), P(x0, h1, z1), P(x0, h0, z1)]
    ss.poly(pts, col)


def sky(ss, w, h, hy, stops):
    for y in range(int(hy) + 2):
        t = y / float(hy)
        for i in range(len(stops) - 1):
            if stops[i][0] <= t <= stops[i + 1][0]:
                k = (t - stops[i][0]) / (stops[i + 1][0] - stops[i][0])
                c = mix(stops[i][1], stops[i + 1][1], k)
                break
        else:
            c = stops[-1][1]
        ss.rect(0, y, w, y + 1, fill=c + (255,))


def service_backdrop():
    ss = SS(MW, MH, s=2)
    r = rng("menu-service")
    sky(ss, MW, MH, VY, [(0.0, (14, 20, 46)), (0.45, (46, 52, 98)), (0.78, (150, 96, 112)), (1.0, (238, 150, 88))])
    # stars in the dark upper sky
    for i in range(70):
        x, y = r.uniform(0, MW), r.uniform(0, VY * 0.45)
        b = r.randint(110, 210)
        ss.circle(x, y, r.uniform(0.35, 0.7), fill=(b, b, min(255, b + 20), 255))
    # thin dusk clouds lit from below
    for i in range(6):
        cx, cy = r.uniform(-40, MW + 40), r.uniform(VY * 0.4, VY * 0.82)
        wd, hd = r.uniform(50, 140), r.uniform(2, 4.5)
        t = (cy / VY)
        base = mix((40, 40, 78), (120, 70, 90), t)
        ss.rect(cx - wd / 2, cy - hd / 2, cx + wd / 2, cy + hd / 2, fill=base + (255,), radius=hd / 2)
        ss.rect(cx - wd / 2 + 6, cy + hd / 2 - 1.6, cx + wd / 2 - 6, cy + hd / 2, fill=mix(base, (250, 160, 110), 0.5)
                + (255,), radius=0.8)
    # skyline: suburb blocks + spruce silhouettes along the horizon
    x = -10.0
    while x < MW + 10:
        wb = r.uniform(18, 46)
        hb = r.choice([6, 9, 14, 22, 30, 38]) * r.uniform(0.8, 1.15)
        col = (30, 30, 48)
        ss.rect(x, VY - hb, x + wb, VY + 2, fill=col + (255,))
        for wy in range(int(VY - hb) + 3, int(VY) - 1, 4):
            for wx in range(int(x) + 2, int(x + wb) - 2, 4):
                if r.random() < 0.22:
                    lc = r.choice([(255, 214, 140), (255, 236, 190), (200, 220, 255)])
                    ss.rect(wx, wy, wx + 1.6, wy + 1.6, fill=lc + (255,))
        x += wb + r.uniform(4, 30)
    for i in range(70):
        tx = r.uniform(-10, MW + 10)
        th = r.uniform(8, 20)
        tw = th * 0.38
        ss.poly([(tx - tw, VY + 1), (tx + tw, VY + 1), (tx, VY - th)], (20, 26, 30, 255))
    # ground beyond the tracks (left), track bed
    ss.rect(0, VY, MW, MH, fill=(36, 34, 36, 255))
    quad(ss, -40, PLAT_EDGE, 0, 0, 1.2, 900, (52, 48, 46, 255))
    for tc in TRACKS:
        quad(ss, tc - 1.6, tc + 1.6, 0.02, 0.02, 1.2, 900, (70, 64, 60, 255))
    # sleepers (fade with distance)
    for tc in TRACKS:
        z = 2.0
        while z < 140:
            k = min(1.0, z / 140.0)
            col = mix((88, 84, 80), (70, 64, 60), k)
            quad(ss, tc - 1.3, tc + 1.3, 0.05, 0.05, z, z + 0.24, col + (255,))
            z += 0.6
    # rails
    for tc in TRACKS:
        for rx in (tc - 0.762, tc + 0.762):
            pts = [P(rx, 0.18, z) for z in (1.5, 3, 6, 12, 25, 50, 100, 200, 500, 900)]
            ss.line(pts, (196, 176, 170, 255), 1.6)
            pts2 = [P(rx, 0.12, z) for z in (1.5, 3, 6, 12, 25, 50, 100, 200, 500, 900)]
            ss.line(pts2, (70, 60, 56, 255), 1.0)
    # catenary: masts between the tracks + far side, cantilevers, wires
    for z in range(9, 400, 46):
        for mx in (-6.35, -11.2):
            a, b = P(mx - 0.16, 0, z), P(mx + 0.16, 7.6, z)
            ss.rect(a[0], b[1], max(b[0], a[0] + 0.8), a[1], fill=(64, 66, 72, 255))
        for tc, mx in ((-4.0, -6.35), (-8.7, -6.35)):
            ss.line([P(mx, 6.9, z), P(tc, 6.3, z)], (70, 72, 78, 255), max(0.6, 60.0 / z))
            ss.line([P(mx, 6.2, z), P(tc, 5.75, z)], (70, 72, 78, 255), max(0.5, 40.0 / z))
    for tc in TRACKS:
        for hh, col in ((5.6, (28, 28, 34)), (6.6, (40, 40, 48))):
            pts = [P(tc, hh, z) for z in (2.5, 4, 7, 12, 20, 35, 60, 110, 200, 400, 800)]
            ss.line(pts, col + (255,), 0.9)
    # far train: an Sm5 front with headlights on our track
    tz = 260.0
    fx0, fy1 = P(-4.0 - 1.45, 0.4, tz)
    fx1, fy0 = P(-4.0 + 1.45, 4.1, tz)
    ss.rect(fx0, fy0, fx1, fy1, fill=(150, 150, 160, 255))
    ss.rect(fx0, fy0 + (fy1 - fy0) * 0.25, fx1, fy0 + (fy1 - fy0) * 0.5, fill=(30, 34, 44, 255))
    ss.rect(fx0, fy0 + (fy1 - fy0) * 0.62, fx1, fy1, fill=(110, 60, 130, 255))
    for hx in (-4.0 - 0.95, -4.0 + 0.95):
        x, y = P(hx, 1.2, tz)
        for rr, al in ((5, 30), (3, 70), (1.8, 160)):
            ss.circle(x, y, rr, fill=(255, 250, 220, al))
        ss.circle(x, y, 1.2, fill=(255, 255, 255, 255))
    # platform
    quad(ss, PLAT_EDGE, 30, PLAT_H, PLAT_H, 1.2, 900, (120, 118, 116, 255))
    z = 2.0
    while z < 120:          # paving joints every 1.2 m
        a, b = P(PLAT_EDGE, PLAT_H, z), P(12, PLAT_H, z)
        ss.line([a, b], (106, 104, 102, 255), max(0.4, 3.0 / z))
        z += 1.2
    quad(ss, PLAT_EDGE, PLAT_EDGE + 0.28, PLAT_H + 0.005, PLAT_H + 0.005, 1.2, 900, (196, 194, 188, 255))
    quad(ss, PLAT_EDGE + 0.55, PLAT_EDGE + 0.95, PLAT_H + 0.005, PLAT_H + 0.005, 1.2, 900, (176, 150, 64, 255))
    # canopy: underside, fascia, lights, columns
    CZ = 7.0                 # the canopy starts a little ahead of us: open sky upper left
    quad(ss, -1.85, 14, ROOF_H, ROOF_H, CZ, 170, (58, 60, 66, 255))
    ss.poly([P(-1.85, ROOF_H, CZ), P(14, ROOF_H, CZ), P(14, ROOF_H + 0.5, CZ), P(-1.85, ROOF_H + 0.5, CZ)],
            (124, 126, 132, 255))
    quad(ss, -1.85, -1.85, ROOF_H, ROOF_H + 0.5, CZ, 170, (150, 152, 158, 255))
    ss.line([P(-1.85, ROOF_H, CZ), P(-1.85, ROOF_H, 170)], (190, 192, 196, 255), 1.0)
    for z in range(9, 170, 7):
        for lx in (-0.4, 2.6):
            quad(ss, lx - 0.22, lx + 0.22, ROOF_H - 0.04, ROOF_H - 0.04, z, z + 1.6, (255, 236, 196, 255))
    for z in range(12, 170, 15):
        a, b = P(2.9, PLAT_H, z), P(3.15, ROOF_H, z)
        ss.rect(a[0], b[1], max(b[0], a[0] + 0.7), a[1], fill=(84, 86, 92, 255))
    # warm light pool on the platform under the canopy
    pool = Image.new("RGBA", ss.img.size, (0, 0, 0, 0))
    pd = ImageDraw.Draw(pool)
    s = ss.s
    for z in range(9, 120, 7):
        x, y = P(1.2, PLAT_H, z + 1.3)
        rx, ry = 2.4 * FOC / z, 0.9 * FOC / z * 0.4
        pd.ellipse([(x - rx) * s, (y - ry) * s, (x + rx) * s, (y + ry) * s], fill=(255, 210, 140, 26))
    ss.img.alpha_composite(pool)
    # station name board hanging under the canopy, facing us
    bz = 15.0
    bx0, by0 = P(-1.2, 3.55, bz)
    bx1, by1 = P(1.7, 2.95, bz)
    ss.line([P(-0.8, ROOF_H, bz), P(-0.8, 3.55, bz)], (40, 40, 44, 255), 0.8)
    ss.line([P(1.3, ROOF_H, bz), P(1.3, 3.55, bz)], (40, 40, 44, 255), 0.8)
    ss.rect(bx0 - 1, by0 - 1, bx1 + 1, by1 + 1, fill=(236, 238, 240, 255), radius=1)
    ss.rect(bx0, by0, bx1, by1, fill=(18, 72, 160, 255), radius=1)
    ss.text((bx0 + bx1) / 2.0, (by0 + by1) / 2.0 + 0.5, "Tikkurila", F_ARIAL_B, (by1 - by0) * 0.62,
            (250, 250, 250, 255))
    bz2 = 62.0
    bx0, by0 = P(-1.2, 3.55, bz2)
    bx1, by1 = P(1.7, 2.95, bz2)
    ss.rect(bx0, by0, bx1, by1, fill=(18, 72, 160, 255))
    img = ss.done().convert("RGB")
    return finish(img, "menu-service-noise", calm=True)


# ------------------------------------------------------------------ gallery backdrop: depot hall with a turntable
STAGE_C = (320, 352)      # turntable centre (model ground point), backdrop pixels
STAGE_RX, STAGE_RY = 236, 62
GVY = 262.0               # horizon of the hall


def gallery_backdrop():
    ss = SS(MW, MH, s=2)
    r = rng("menu-gallery")
    # back wall: brick, tall arched windows with night-blue glass, stall doors
    ss.rect(0, 0, MW, MH, fill=(26, 24, 26, 255))
    wall_top, wall_bot = 70, 262
    ss.rect(0, wall_top, MW, wall_bot, fill=(92, 48, 38, 255))
    for y in range(wall_top, wall_bot, 4):
        off = 0 if (y // 4) % 2 else 6
        ss.line([(0, y), (MW, y)], (74, 38, 30, 255), 0.6)
        for x in range(-off, MW, 12):
            ss.line([(x, y), (x, y + 4)], (78, 40, 32, 255), 0.5)
    for i, cx in enumerate(range(48, MW, 109)):
        # stall door opening (dark), with a faint far light inside
        dw, dt = 66, 132
        ss.rect(cx - dw / 2 - 3, dt - 3, cx + dw / 2 + 3, wall_bot, fill=(120, 116, 110, 255))
        ss.rect(cx - dw / 2, dt, cx + dw / 2, wall_bot, fill=(12, 12, 16, 255))
        ss.circle(cx, dt + 26, 9, fill=(40, 40, 44, 255))
        ss.circle(cx, dt + 26, 3.5, fill=(220, 210, 170, 255))
        ss.text(cx, dt - 12, str(i + 1), F_ARIAL_B, 10, (220, 214, 200, 255))
        # windows above
        for wx in (cx - 18, cx + 18):
            ss.rect(wx - 8, wall_top + 14, wx + 8, dt - 22, fill=(118, 112, 104, 255), radius=8)
            ss.rect(wx - 6.5, wall_top + 15.5, wx + 6.5, dt - 23.5, fill=(26, 40, 76, 255), radius=6.5)
            ss.line([(wx, wall_top + 16), (wx, dt - 24)], (90, 86, 80, 255), 0.8)
            ss.line([(wx - 6.5, wall_top + 36), (wx + 6.5, wall_top + 36)], (90, 86, 80, 255), 0.8)
    # roof trusses + lamps
    ss.rect(0, 0, MW, wall_top, fill=(34, 34, 38, 255))
    for x in range(-40, MW + 40, 80):
        ss.line([(x, wall_top), (x + 40, 8)], (70, 72, 78, 255), 2.0)
        ss.line([(x + 80, wall_top), (x + 40, 8)], (70, 72, 78, 255), 2.0)
        ss.line([(x + 40, 8), (x + 40, wall_top)], (60, 62, 68, 255), 1.2)
    ss.rect(0, wall_top - 4, MW, wall_top, fill=(80, 82, 88, 255))
    ss.rect(0, 6, MW, 9, fill=(80, 82, 88, 255))
    lamps = [(120, 40), (320, 40), (520, 40)]
    for lx, ly in lamps:
        ss.line([(lx, 9), (lx, ly - 6)], (20, 20, 22, 255), 0.8)
        ss.poly([(lx - 12, ly + 2), (lx + 12, ly + 2), (lx + 5, ly - 6), (lx - 5, ly - 6)], (46, 72, 64, 255))
        ss.rect(lx - 9, ly + 1, lx + 9, ly + 3.5, fill=(255, 244, 210, 255), radius=1.5)
    # floor: concrete, slightly lit
    for y in range(int(GVY), MH):
        t = (y - GVY) / (MH - GVY)
        ss.rect(0, y, MW, y + 1, fill=mix((58, 58, 60), (40, 40, 44), t) + (255,))
    # floor joints in perspective (toward the centre)
    for k in range(-12, 13):
        x_far = 320 + k * 22
        x_near = 320 + k * 110
        ss.line([(x_far, GVY), (x_near, MH)], (50, 50, 52, 255), 0.7)
    for y in (262, 272, 288, 312, 350, 410):
        ss.line([(0, y), (MW, y)], (50, 50, 52, 255), 0.7)
    # radial tracks from the stalls to the turntable + the entry track from the front
    cx, cy = STAGE_C
    for i, dx in enumerate(range(48, MW, 109)):
        ang = math.atan2((262 - cy) / float(STAGE_RY), (dx - cx) / float(STAGE_RX))
        ex, ey = cx + (STAGE_RX + 4) * math.cos(ang), cy + (STAGE_RY + 2) * math.sin(ang)
        for side in (-11, 11):
            x0, y0 = dx + side, 263
            x1, y1 = ex + side * 1.15, ey
            ss.line([(x0, y0 + 0.8), (x1, y1 + 0.8)], (30, 28, 28, 255), 1.0)
            ss.line([(x0, y0), (x1, y1)], (156, 152, 146, 255), 1.2)
    for side in (-20, 20):
        ss.line([(cx + side * 2.6, MH), (cx + side, cy + STAGE_RY)], (150, 146, 140, 255), 2.0)
    # light cones from the lamps
    cones = Image.new("RGBA", ss.img.size, (0, 0, 0, 0))
    cd = ImageDraw.Draw(cones)
    s = ss.s
    for lx, ly in lamps:
        cd.polygon([((lx - 8) * s, (ly + 3) * s), ((lx + 8) * s, (ly + 3) * s), ((lx + 110) * s, 470 * s),
                    ((lx - 110) * s, 470 * s)], fill=(255, 236, 190, 14))
    ss.img.alpha_composite(cones)
    # turntable: pit ring, deck, ring rail, spot pool
    cx, cy = STAGE_C
    rx, ry = STAGE_RX, STAGE_RY
    d = ss.d
    d.ellipse([(cx - rx - 8) * s, (cy - ry - 3) * s, (cx + rx + 8) * s, (cy + ry + 6) * s], fill=(96, 96, 98, 255))
    d.ellipse([(cx - rx - 2) * s, (cy - ry) * s, (cx + rx + 2) * s, (cy + ry + 5) * s], fill=(16, 16, 18, 255))
    d.ellipse([(cx - rx + 6) * s, (cy - ry + 3) * s, (cx + rx - 6) * s, (cy + ry - 1) * s], fill=(74, 70, 64, 255))
    for k in range(1, 7):        # deck plate rings
        f = k / 7.0
        d.ellipse([(cx - (rx - 6) * f) * s, (cy - (ry - 2) * f) * s, (cx + (rx - 6) * f) * s,
                   (cy + (ry - 2) * f) * s], outline=(64, 60, 56, 255), width=max(1, int(0.7 * s)))
    d.ellipse([(cx - rx - 1) * s, (cy - ry + 1) * s, (cx + rx + 1) * s, (cy + ry + 4) * s],
              outline=(170, 168, 164, 255), width=max(1, int(1.2 * s)))
    pool = Image.new("RGBA", ss.img.size, (0, 0, 0, 0))
    pd = ImageDraw.Draw(pool)
    for k in range(8):
        f = 1.0 - k / 9.0
        pd.ellipse([(cx - rx * 0.9 * f) * s, (cy - ry * 0.9 * f) * s, (cx + rx * 0.9 * f) * s,
                    (cy + ry * 0.9 * f) * s], fill=(255, 240, 210, 12))
    ss.img.alpha_composite(pool)
    img = ss.done().convert("RGB")
    return finish(img, "menu-gallery-noise", calm=False)


def finish(img, seed, calm):
    """Noise, vignette (and the darker list side for the service screen); never the key colour."""
    S = common.S
    w, h = img.size
    px = img.load()
    r = rng(seed)
    cx, cy = w / 2.0, h / 2.0
    for y in range(h):
        for x in range(w):
            c = px[x, y]
            n = r.randint(-3, 3)
            dx, dy = (x - cx) / cx, (y - cy) / cy
            v = 1.0 - 0.32 * min(1.0, (dx * dx + dy * dy) * 0.55)
            if calm:
                xx = x / float(S)
                if xx < 420:
                    v *= 0.62 + 0.38 * (xx / 420.0) ** 1.5
            px[x, y] = (clamp8(c[0] * v + n), clamp8(c[1] * v + n), clamp8(c[2] * v + n))
    return no_key_colour(img)


def build(state):
    a = service_backdrop()
    b = gallery_backdrop()
    save_bmp(a, os.path.join(out_dir(), "menu_service.bmp"))
    save_bmp(b, os.path.join(out_dir(), "menu_gallery.bmp"))
    state["menu_service"] = a
    state["menu_gallery"] = b
    if common.S == 1:
        prev = Image.new("RGB", (MW * 2 + 12, MH), (20, 20, 24))
        prev.paste(a, (0, 0))
        prev.paste(b, (MW + 12, 0))
        dd = ImageDraw.Draw(prev)
        x, y, ww, hh = CALM
        dd.rectangle([x, y, x + ww, y + hh], outline=(0, 200, 255))
        sx, sy = STAGE_C
        dd.ellipse([MW + 12 + sx - 4, sy - 4, MW + 12 + sx + 4, sy + 4], outline=(0, 200, 255))
        prev.save(os.path.join(PREVIEW_DIR, "menus.png"))
    write_header()


def write_header():
    H = HDR
    H.section("menu_service.bmp, menu_gallery.bmp  (640x480 each, opaque, no key) - menu backdrops (task A4)",
              """Draw the whole picture stretched over the UI screen: tiles_draw_rect(ts, 0, 0, 640, 480, 0, 0, 800, g_uiH)
(x1 source units; at 5:4 either stretch to 800x640 or scale 4:3 to cover and crop the sides). 6 tiles at x1,
x2 (1280x960) 20 tiles. Text is not baked: titles, lists and the model are drawn on top. Points below are in
backdrop pixels (multiply by 800 / 640 = 1.25 for UI units at 4:3).""")
    H.define("ART_MENU_W", MW)
    H.define("ART_MENU_H", MH)
    H.rect("ART_MENU_SERVICE_CALM", CALM, "service list area: darker, calm part of the platform picture",
           tile_check=False)
    H.raw("static const ArtPoint ART_MENU_GALLERY_STAGE_C = { %d, %d };  /* turntable centre: model ground point */\n"
          % STAGE_C)
    H.names.add("ART_MENU_GALLERY_STAGE_C")
    H.define("ART_MENU_GALLERY_STAGE_RX", STAGE_RX, "turntable ellipse radii")
    H.define("ART_MENU_GALLERY_STAGE_RY", STAGE_RY)
    H.define("ART_MENU_GALLERY_HORIZON_Y", int(GVY), "floor meets the back wall")


def mockup(st):
    """art/preview/menus_mock.png: both backdrops stretched to 800x600 with a sample service list / gallery caption
    drawn on top (UI fonts from font.bmp), to judge readability. The front end owns the real layout."""
    import gen_mockup as M
    a = st["menu_service"].resize((800, 600), Image.BILINEAR)
    b = st["menu_gallery"].resize((800, 600), Image.BILINEAR)
    k = 800.0 / MW
    x, y, w, h = [int(round(v * k)) for v in CALM]
    ov = Image.new("RGBA", (800, 600), (0, 0, 0, 0))
    od = ImageDraw.Draw(ov)
    od.rectangle([x, y, x + w, y + h], fill=(8, 12, 22, 150), outline=(120, 140, 170, 200))
    a = Image.alpha_composite(a.convert("RGBA"), ov).convert("RGB")
    M.draw_text(a, st, "UI_BIG", x + 14, 22, "Valitse vuoro", (255, 255, 255))
    rows = ["IC 93    Helsinki 12:00 - Riihim\xe4ki 12:58", "IC 142   Riihim\xe4ki 06:10 - Helsinki 07:02",
            "R 9629   Helsinki 07:52 - Riihim\xe4ki 08:47", "D 9671   Helsinki 16:20 - Riihim\xe4ki 17:21",
            "IC 27    Helsinki 17:30 - Riihim\xe4ki 18:22", "Vapaa ajo"]
    for i, r_ in enumerate(rows):
        col = (255, 214, 120) if i == 2 else (230, 234, 240)
        M.draw_text(a, st, "UI", x + 14, y + 16 + i * 26, r_, col)
    M.draw_text(b, st, "UI_BIG", 24, 22, "Kalusto", (255, 255, 255))
    M.draw_text(b, st, "UI", 24, 560, "Sm5 (Stadler FLIRT)    Vasen / Oikea: vaihda    Esc: takaisin", (230, 234, 240))
    sx, sy = STAGE_C
    ImageDraw.Draw(b).ellipse([sx * k - 5, sy * k - 5, sx * k + 5, sy * k + 5], outline=(0, 200, 255))
    out = Image.new("RGB", (1612, 600), (20, 20, 24))
    out.paste(a, (0, 0))
    out.paste(b, (812, 0))
    out.save(os.path.join(PREVIEW_DIR, "menus_mock.png"))
