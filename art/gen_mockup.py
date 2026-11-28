"""gen_mockup.py - art/preview/mockup.png: the full 800x600 drive screen built ONLY from the generated sheets and
the same numbers that go into art_rects.h (needle pivots, dial mappings, LED rings, glyph tables, text boxes), so it
doubles as a check of the header data. 3D view = tiny software renderer (perspective ground, billboards).
Example state: 142 km/h, permitted 160 (red LED), target 80 (yellow LED), JKV "NOP.RAJ." 1250 m.
"""
import math
import os
from common import Image, ImageDraw, KEY, key_mask, mix, shade, clamp8, PREVIEW_DIR, rng
import gen_cab as C
from gen_fonts import GPAD

W, H3 = 800, 400
HY = 168                 # horizon row
F = 400 / math.tan(math.radians(31))   # focal length (px), ~62 deg horizontal FOV
EYE_H = 3.1              # m above rail
CAM_X = 0.55             # driver sits right of the track centre
FOG = (196, 208, 218)
FAR = 900.0


def track_x(z):
    return 0.000045 * z * z * 18   # gentle right-hand curve


def proj(x, y, z):
    return (W / 2.0 + (x - CAM_X) * F / z, HY + (EYE_H - y) * F / z)


def fog_k(z):
    return min(1.0, max(0.0, (z - 60.0) / (FAR - 60.0))) ** 0.8


def sample(img, u, v):
    w, h = img.size
    return img.getpixel((int(u * w) % w, int(v * h) % h))


def render_ground(st):
    ws = st["world_sprites"]
    ballast, grass, sky = ws["BALLAST"], ws["GRASS"], ws["SKY"]
    bpx, gpx = ballast.load(), grass.load()
    img = Image.new("RGB", (W, H3))
    px = img.load()
    spx = sky.load()
    for y in range(HY):
        v = 0.25 + 0.75 * y / float(HY)
        for x in range(W):
            px[x, y] = spx[(x // 2) % 256, int(v * 255)]
    for y in range(HY + 1, H3):
        z = F * EYE_H / (y - HY)
        tx = track_x(z)
        k = fog_k(z)
        for x in range(W):
            X = (x - W / 2.0) * z / F + CAM_X
            dl = X - tx
            dp = X - (tx - 4.7)  # parallel track on the left
            if abs(dl) < 2.4:
                c = bpx[int((dl / 4.8 + 0.5) * 256) % 256, int(z / 2.4 * 256) % 256]
            elif abs(dp) < 2.4:
                c = bpx[int((dp / 4.8 + 0.5) * 256) % 256, int(z / 2.4 * 256 + 77) % 256]
            else:
                c = gpx[int(X / 8.0 * 256) % 256, int(z / 8.0 * 256) % 256]
            px[x, y] = mix(c, FOG, k)
        # rails
        for base in (tx, tx - 4.7):
            for rx in (base - 0.7975, base + 0.7975):
                sx = W / 2.0 + (rx - CAM_X) * F / z
                wpx = max(1.0, 0.075 * F / z)
                x0 = int(sx - wpx / 2)
                x1 = int(sx + wpx / 2)
                for x in range(max(0, x0), min(W, x1 + 1)):
                    c = (200, 198, 196) if x <= (x0 + x1) // 2 else (96, 70, 52)
                    px[x, y] = mix(c, FOG, k)
    return img


def put_billboard(img, sprite, x_m, base_y_m, z, w_m, h_m, fog=True):
    if z < 2:
        return
    sx, sy = proj(x_m, base_y_m, z)
    wpx = int(round(w_m * F / z))
    hpx = int(round(h_m * F / z))
    if wpx < 1 or hpx < 1:
        return
    spr = sprite.resize((wpx, hpx), Image.NEAREST)
    if fog:
        k = fog_k(z)
        if k > 0:
            spr = Image.blend(spr, Image.new("RGB", spr.size, FOG), k)
            m = key_mask(sprite.resize((wpx, hpx), Image.NEAREST))
            img.paste(spr, (int(sx - wpx / 2.0), int(sy - hpx)), m)
            return
    img.paste(spr, (int(sx - wpx / 2.0), int(sy - hpx)), key_mask(spr))


def add_glow(img, glow, cx, cy, size):
    g = glow.resize((size, size), Image.BILINEAR)
    x0, y0 = int(cx - size / 2), int(cy - size / 2)
    region = img.crop((x0, y0, x0 + size, y0 + size))
    from common import ImageChops
    img.paste(ImageChops.add(region, g), (x0, y0))


def compose_sign(st, blank, text, font_name, tint=(16, 16, 16)):
    """What the front end does: copy the blank, centre the number/name in the text box, tint the glyphs."""
    sp = st["signs_sprites"][blank].copy()
    box = st["sign_boxes"][blank]
    g, lh, asc, _ = st["sign_fonts"][font_name]
    sheet = st["signs"]
    ref = g[ord("0")] if font_name != "NARROW" else g[ord("H")]
    wtot = sum(g[ord(c)][6] for c in text)
    pen = box[0] + (box[2] - wtot) // 2
    top = box[1] + (box[3] - (ref[3] - 2 * GPAD)) // 2 - (ref[5] + GPAD)   # ink cap box (= ART_FONT_*_CAP_H/_TOP)
    for c in text:
        gx, gy, gw, gh, ox, oy, adv = g[ord(c)]
        if gw:
            glyph = sheet.crop((gx, gy, gx + gw, gy + gh))
            m = key_mask(glyph)
            sp.paste(Image.new("RGB", (gw, gh), tint), (pen + ox, top + oy), m)
        pen += adv
    return sp


def compose_vertical(st, blank, text, tint=(250, 250, 250)):
    """T-166: letters stacked top to bottom, centred in the text box."""
    sp = st["signs_sprites"][blank].copy()
    box = st["sign_boxes"][blank]
    g, lh, asc, _ = st["sign_fonts"]["NARROW"]
    sheet = st["signs"]
    cap = g[ord("H")]
    cap = cap[:3] + (cap[3] - 2 * GPAD, cap[4], cap[5] + GPAD) + cap[6:]   # ink box (glyph rects carry a GPAD border)
    pitch = cap[3] + 4
    n = len(text)
    if n * pitch > box[3]:
        pitch = box[3] // n
    y = box[1] + (box[3] - n * pitch) / 2.0
    for c in text:
        gx, gy, gw, gh, ox, oy, adv = g[ord(c)]
        if gw:
            glyph = sheet.crop((gx, gy, gx + gw, gy + gh))
            x = box[0] + (box[2] - (gw - 2 * GPAD)) / 2.0 - GPAD
            sp.paste(Image.new("RGB", (gw, gh), tint), (int(round(x)), int(round(y + oy - cap[5]))), key_mask(glyph))
        y += pitch
    return sp


def sign_examples(st):
    items = [
        compose_sign(st, "T101", "5", "SIGN_DIGITS"),
        compose_sign(st, "T101", "13", "SIGN_DIGITS_N"),
        compose_sign(st, "T102", "8", "SIGN_DIGITS_S"),
        compose_sign(st, "T109", "800", "NARROW"),
        st["signs_sprites"]["T115"],
        compose_sign(st, "T164", "Krs", "NARROW"),
        None,
        compose_sign(st, "KMPOST", "35", "NARROW"),
        st["signs_sprites"]["WARN"],
    ]
    t165 = compose_sign(st, "T164", "Jp", "NARROW")
    t165.paste(st["signs_sprites"]["T165_STRIPE"], (0, 0), key_mask(st["signs_sprites"]["T165_STRIPE"]))
    items[6] = t165
    board = compose_sign(st, "STATION_BOARD", "Tikkurila", "NARROW", tint=(250, 250, 250))
    t166 = compose_vertical(st, "T166", "Tikkurila")
    marks = [st["signs_sprites"]["STOP_" + g] for g in ("P", "1", "2", "3", "4")]
    out = Image.new("RGB", (680, 250), (120, 150, 110))
    x = 8
    for it in items:
        out.paste(it, (x, 8), key_mask(it))
        x += it.size[0] + 8
    out.paste(board, (8, 90), key_mask(board))
    out.paste(t166, (640, 10), key_mask(t166))
    x = 260
    for m in marks:
        out.paste(m, (x, 90), key_mask(m))
        x += 36
    out = out.resize((1360, 500), Image.NEAREST)
    out.save(os.path.join(PREVIEW_DIR, "signs_composed.png"))


def render_world(st):
    img = render_ground(st)
    ws = st["world_sprites"]
    # horizon tree line
    fw = ws["FOREST_WALL"].resize((256, 40), Image.NEAREST)
    fwf = Image.blend(fw, Image.new("RGB", fw.size, FOG), 0.55)
    m = key_mask(fw)
    for x in range(-60, W, 256):
        img.paste(fwf, (x, HY - 39), m)
    r = rng("mockup-trees")
    objs = []
    for i in range(70):
        z = r.uniform(25, 700)
        side = r.choice([-1, 1])
        off = r.uniform(9, 40)
        x = track_x(z) + side * off - (4.7 if side < 0 else 0)
        kind = r.choice(["TREE_SPRUCE", "TREE_SPRUCE", "TREE_PINE", "TREE_BIRCH"])
        hgt = r.uniform(12, 19)
        objs.append((z, "tree", kind, x, hgt))
    objs.append((520, "bldg", "BLDG_STATION", track_x(520) - 30, 0))
    objs.append((640, "bldg", "BLDG_BLOCK", track_x(640) + 70, 0))
    for zm in range(30, 700, 55):
        objs.append((zm, "mast", None, track_x(zm) + 3.3, 0))
        objs.append((zm, "mastL", None, track_x(zm) - 4.7 - 3.3, 0))
    objs.append((150, "signal", None, track_x(150) + 2.9, 0))
    objs.append((48, "sign", None, track_x(48) + 2.6, 0))
    objs.sort(key=lambda o: -o[0])
    sig = st["signals_sprites"]
    for z, typ, kind, x, hgt in objs:
        if typ == "tree":
            wm = hgt * 0.5
            put_billboard(img, ws[kind], x, 0, z, wm, hgt)
        elif typ == "bldg":
            if kind == "BLDG_STATION":
                put_billboard(img, ws[kind], x, 0, z, 24, 12)
            else:
                put_billboard(img, ws[kind], x, 0, z, 40, 40)
        elif typ in ("mast", "mastL"):
            put_billboard(img, ws["CAT_MAST"], x, 0, z, 0.5, 8.0)
            # cantilever towards the track centre
            tx = track_x(z) if typ == "mast" else track_x(z) - 4.7
            arm = ws["CAT_ARM"] if typ == "mast" else ws["CAT_ARM"].transpose(Image.FLIP_LEFT_RIGHT)
            a = proj(min(x, tx), 6.9, z)
            b = proj(max(x, tx), 6.0, z)
            wpx, hpx = int(abs(b[0] - a[0])), int(abs(b[1] - a[1])) + 2
            if wpx > 1 and hpx > 0:
                arm_r = arm.transpose(Image.FLIP_LEFT_RIGHT) if typ == "mast" else arm
                s2 = arm_r.resize((wpx, max(1, int(hpx * 1.4))), Image.NEAREST)
                img.paste(s2, (int(a[0]), int(a[1])), key_mask(s2))
        elif typ == "signal":
            put_billboard(img, sig["MAST"], x, 0, z, 0.22, 5.0, fog=False)
            head = sig["HEAD_COMBINED"]
            hw, hh = 0.62, 0.62 * head.size[1] / head.size[0]
            put_billboard(img, head, x, 4.8, z, hw, hh, fog=False)
            # lit lamps: Aja (green) + odota aja (distant green)
            sx, sy = proj(x, 4.8, z)
            scale = hw * F / z / head.size[0]
            for bit, lx, ly, lr in ((0x02, 17, 13, 8), (0x10, 10, 80, 7)):
                cx = sx - head.size[0] * scale / 2 + lx * scale
                cy = sy - head.size[1] * scale + ly * scale
                add_glow(img, sig["GLOW_GREEN"], cx, cy, 34)
        elif typ == "sign":
            put_billboard(img, ws["POLE"], x, 0, z, 0.08, 2.4)
            s = compose_sign(st, "T102", "8", "SIGN_DIGITS_S")
            put_billboard(img, s, x, 2.3, z, 0.70, 0.70 * s.size[1] / s.size[0])
            st["mock_sign"] = s
    # catenary wires along both tracks
    d = ImageDraw.Draw(img)
    for base in (0.0, -4.7):
        for hgt, col in ((5.6, (40, 36, 32)), (6.9, (60, 56, 50))):
            pts = []
            z = 6.0
            while z < 700:
                pts.append(proj(track_x(z) + base, hgt, z))
                z *= 1.08
            d.line(pts, fill=col, width=1)
    # cab window frame / pillar hints (inside of the cab, top edge of the desk)
    d.rectangle([0, 0, W - 1, 6], fill=(18, 20, 24))
    d.polygon([(0, 0), (34, 0), (12, H3), (0, H3)], fill=(30, 34, 40))
    d.polygon([(W, 0), (W - 30, 0), (W - 10, H3), (W, H3)], fill=(30, 34, 40))
    return img


# ------------------------------------------------------------------ panel dynamics

def rot_paste(dst, sprite, pivot, centre, angle_deg):
    """Rotate a keyed sprite about its pivot and paste it so the pivot lands on `centre` (alpha-tested)."""
    w, h = sprite.size
    L = int(math.ceil(math.hypot(max(pivot[0], w - pivot[0]), max(pivot[1], h - pivot[1])))) + 2
    canvas = Image.new("RGBA", (2 * L, 2 * L), (0, 0, 0, 0))
    rgba = sprite.convert("RGBA")
    rgba.putalpha(key_mask(sprite))
    canvas.paste(rgba, (L - pivot[0], L - pivot[1]))
    canvas = canvas.rotate(-angle_deg, resample=Image.BILINEAR, center=(L, L))
    a = canvas.split()[3].point(lambda v: 255 if v >= 110 else 0)
    dst.paste(canvas.convert("RGB"), (int(round(centre[0] - L)), int(round(centre[1] - L))), a)


def centred(dst, sprite, c):
    dst.paste(sprite, (int(round(c[0] - sprite.size[0] / 2.0)), int(round(c[1] - sprite.size[1] / 2.0))),
              key_mask(sprite))


def draw_text(dst, st, font, x, y, text, tint):
    g, lh, asc, _, _, _ = st["font_tables"][font]
    sheet = st["font"]
    pen = x
    for ch in text:
        gl = g.get(ord(ch))
        if not gl:
            continue
        gx, gy, gw, gh, ox, oy, adv = gl
        if gw:
            glyph = sheet.crop((gx, gy, gx + gw, gy + gh))
            # vertex-colour modulate: white -> tint, black outline stays black
            px = glyph.load()
            out = Image.new("RGB", (gw, gh))
            op = out.load()
            for j in range(gh):
                for i in range(gw):
                    c = px[i, j]
                    op[i, j] = (c[0] * tint[0] // 255, c[1] * tint[1] // 255, c[2] * tint[2] // 255)
            dst.paste(out, (pen + ox, y + oy), key_mask(glyph))
        pen += adv
    return pen


def build_panel(st):
    p = st["panel"].copy()
    spr = st["sprites"]
    sx, sy = C.SPEEDO_AT
    sc = (sx + C.SPEEDO_C[0], sy + C.SPEEDO_C[1])
    # LED ring (snapped to the 5 km/h sockets)
    for val, rad, name in ((160, C.SPEEDO_R_RED, "led_red"), (80, C.SPEEDO_R_YEL, "led_yellow")):
        a = C.dial_angle(C.SPEEDO, round(val / 5.0) * 5)
        centred(p, spr[name], C.ring_pt(sc[0], sc[1], rad, a))
    # digital speed 142
    x0 = sx + C.SPEEDO_DIGI[0] + 1
    y0 = sy + C.SPEEDO_DIGI[1] + 1
    for i, ch in enumerate("142"):
        p.paste(st["seg_cells"][("seg_amber", ch)], (x0 + i * 16, y0))
    rot_paste(p, spr["speedo_needle"], C.SPEEDO_NEEDLE["piv"], sc, C.dial_angle(C.SPEEDO, 142))
    centred(p, spr["speedo_hub"], sc)
    # pressure gauges
    mc = (C.MRBP_AT[0] + 44, C.MRBP_AT[1] + 44)
    bc = (C.BC_AT[0] + 44, C.BC_AT[1] + 44)
    rot_paste(p, spr["needle_white"], C.SMALL_NEEDLE["piv"], mc, C.dial_angle(C.MRBP, 5.0))
    rot_paste(p, spr["needle_red"], C.SMALL_NEEDLE["piv"], mc, C.dial_angle(C.MRBP, 9.1))
    centred(p, spr["hub_small"], mc)
    rot_paste(p, spr["needle_white"], C.SMALL_NEEDLE["piv"], bc, C.dial_angle(C.BC, 0.0))
    centred(p, spr["hub_small"], bc)
    # force +120 kN
    for k in range(int(round(120 / 20.0))):
        p.paste(spr["seg_traction"], (C.FORCE_AT[0] + C.FORCE_SEG_X, C.FORCE_AT[1] + C.FORCE_UP[k]),
                key_mask(spr["seg_traction"]))
    # line voltage 25.5 kV
    vc = (C.VOLT_AT[0] + C.VOLT_C[0], C.VOLT_AT[1] + C.VOLT_C[1])
    v = 0.0
    while v <= 25.5:
        centred(p, spr["led_green"], C.ring_pt(vc[0], vc[1], C.VOLT_R, C.dial_angle(C.VOLT, v)))
        v += 1.0
    # lamps: pantograph up
    for i, (lid, _, _) in enumerate(C.LAMPS):
        if lid in ("VIRR",):
            sp = spr["lamp_on_%d" % i]
            p.paste(sp, C.lamp_pos(i), key_mask(sp))
    # JKV text + distance
    tx, ty = C.JKV_AT[0] + C.JKV_TEXT[0], C.JKV_AT[1] + C.JKV_TEXT[1]
    for row, line in ((0, "NOP.RAJ."), (2, "TAV  80")):
        for col, ch in enumerate(line):
            if ch != " ":
                p.paste(st["dot_cells"][ch], (tx + col * 12, ty + row * 16))
    x0 = C.JKV_AT[0] + C.JKV_SEG[0] + 2
    y0 = C.JKV_AT[1] + C.JKV_SEG[1] + 1
    txt = "1250".rjust(C.JKV_SEG_N)
    for i, ch in enumerate(txt):
        p.paste(st["seg_cells"][("seg_red", ch)], (x0 + i * 16, y0))
    # info display (UI font tinted amber)
    amber = (255, 176, 64)
    ix, iy = C.INFO_TEXT_AT
    lines = ["12:41:07", "IC 93  my\xf6h. +0:42", "Seur. Tikkurila", "3.2 km   12:47", "Suunta E   JKV"]
    for i, line in enumerate(lines):
        draw_text(p, st, "UI", ix, iy + i * C.INFO_LINE_PITCH, line, amber)
    # levers
    h = spr["handle"]
    lever = 0.4
    centred(p, h, (C.LEVER_X[0], (C.LEVER_Y0 + C.LEVER_Y1) // 2 - lever * (C.LEVER_Y1 - C.LEVER_Y0) / 2.0))
    centred(p, h, (C.LEVER_X[1], C.BV_NOTCH[1]))
    centred(p, h, (C.LEVER_X[2], C.LEVER_Y0))
    return p


def build(state):
    sign_examples(state)
    world = render_world(state)
    state["mock_world"] = world       # A4: gen_sm5.mockup reuses the 3D view
    panel = build_panel(state)
    screen = Image.new("RGB", (800, 600))
    screen.paste(world, (0, 0))
    screen.paste(panel, (0, 400))
    # a message pop-up like the front end would draw (UI_BIG + UI)
    draw_text(screen, state, "UI_BIG", 300, 40, "Seuraava: Tikkurila", (255, 255, 255))
    draw_text(screen, state, "UI_SMALL", 6, 384, "F1 n\xe4pp\xe4imet   1x", (230, 230, 230))
    screen.save(os.path.join(PREVIEW_DIR, "mockup.png"))
    state["mockup"] = screen
