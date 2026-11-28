"""gen_help.py - help.bmp (task A2): pictures for the main-menu help pages, plus the previews of the x2 art.

Everything is laid out in x1 units and drawn natively at common.S (data/art/help.bmp and data/art/x2/help.bmp).
Pictures are opaque cards (anti-aliased inside, no key) except keycaps, badges and the vigilance icon (keyed, hard
edge). Big pictures (HELP_JKV, the 248-px scenes) are 2D only: draw them with tiles_draw_rect / spr_draw (they span
256 tiles in the x2 sheet); everything else lies inside one 128 cell (x1) = one 256 tile (x2).

The cab panel is NOT baked here: the help page draws the real (live/demo) panel and puts ART_HELP_BADGE[n] at
ART_HELP_PANEL_CALLOUT[n] (panel coordinates); legend text in ART_NOTES.md.

previews(st1, st2): art/preview/help.png, help_panel.png, help_jkv_x2.png, x1_vs_x2_speedo.png.
"""
import math
import os
import common
from common import (Image, ImageDraw, SS, KEY, HDR, Packer, rgba_to_keyed, save_bmp, preview_sheet, out_dir,
                    paste_s, key_mask, mix, shade, clamp8, PREVIEW_DIR, F_ARIAL_B, F_NARROW_B, F_TAHOMA_B,
                    F_TAHOMA, F_DIN_C, F_VERDANA_B)
import gen_cab as C
import gen_signals as G
import gen_signs as SG

SHEET_W, SHEET_H = 1024, 512       # x1: 8 tiles; x2: 2048x1024 = 32 tiles (ART_MAX_TILES)

SKY_DUSK = ((40, 54, 82), (96, 112, 134))
SKY_DAY = ((150, 182, 218), (212, 224, 234))
GROUND = (64, 78, 52)
BADGE_FILL = (255, 214, 40)
BADGE_INK = (16, 16, 20)
LEADER = (255, 214, 40)

# ------------------------------------------------------------------ small helpers


def grad_rect(ss, x0, y0, x1, y1, top, bot, steps=None):
    n = steps or int((y1 - y0) * 2)
    for i in range(n):
        a = y0 + (y1 - y0) * i / float(n)
        b = y0 + (y1 - y0) * (i + 1) / float(n)
        ss.rect(x0, a, x1, b + 0.01, fill=mix(top, bot, (i + 0.5) / n) + (255,))


def card(w, h, sky, ground_h=0, ground=GROUND):
    ss = SS(w, h)
    grad_rect(ss, 0, 0, w, h, sky[0], sky[1])
    if ground_h:
        ss.rect(0, h - ground_h, w, h, fill=ground + (255,))
        ss.rect(0, h - ground_h, w, h - ground_h + 0.6, fill=shade(ground, 1.25) + (255,))
    return ss


def frame(img, col=(16, 18, 22)):
    """1 x1-px dark border (S px) on an opaque card image."""
    S = common.S
    d = ImageDraw.Draw(img)
    w, h = img.size
    d.rectangle([0, 0, w - 1, S - 1], fill=col)
    d.rectangle([0, h - S, w - 1, h - 1], fill=col)
    d.rectangle([0, 0, S - 1, h - 1], fill=col)
    d.rectangle([w - S, 0, w - 1, h - 1], fill=col)
    return img


def add_glow(img, cx, cy, r, col, strength=1.0):
    """Additive radial glow on an RGB(A) image; cx, cy, r in x1 units."""
    S = common.S
    px = img.load()
    w, h = img.size
    R = r * S
    X, Y = cx * S, cy * S
    x0, x1 = max(0, int(X - R)), min(w, int(X + R) + 1)
    y0, y1 = max(0, int(Y - R)), min(h, int(Y + R) + 1)
    for y in range(y0, y1):
        for x in range(x0, x1):
            d = math.hypot(x + 0.5 - X, y + 0.5 - Y) / R
            if d >= 1.0:
                continue
            k = ((1.0 - d) ** 2.2) * strength
            c = px[x, y]
            px[x, y] = tuple([clamp8(c[i] + col[i] * k) for i in range(3)]) + tuple(c[3:])


def rot_paste(dst, sprite, pivot, centre, angle_deg):
    """Rotate a keyed sprite (S x) about its pivot (S x px) and paste it so the pivot lands on centre (S x px)."""
    w, h = sprite.size
    L = int(math.ceil(math.hypot(max(pivot[0], w - pivot[0]), max(pivot[1], h - pivot[1])))) + 2
    canvas = Image.new("RGBA", (2 * L, 2 * L), (0, 0, 0, 0))
    rgba = sprite.convert("RGBA")
    rgba.putalpha(key_mask(sprite))
    canvas.paste(rgba, (L - pivot[0], L - pivot[1]))
    canvas = canvas.rotate(-angle_deg, resample=Image.BICUBIC, center=(L, L))
    a = canvas.split()[3].point(lambda v: 255 if v >= 110 else 0)
    dst.paste(canvas.convert("RGB"), (int(round(centre[0] - L)), int(round(centre[1] - L))), a)


def centred(dst, sprite, c):
    dst.paste(sprite, (int(round(c[0] - sprite.size[0] / 2.0)), int(round(c[1] - sprite.size[1] / 2.0))),
              key_mask(sprite))


def badge_img(n, d=14):
    ss = SS(d, d)
    c = d / 2.0
    ss.circle(c, c, c - 0.1, fill=(14, 14, 18, 255))
    ss.circle(c, c, c - 1.3, fill=BADGE_FILL + (255,))
    ss.circle(c - 1.2, c - 1.6, c * 0.45, fill=mix(BADGE_FILL, (255, 255, 255), 0.35) + (255,))
    ss.circle(c, c, c - 2.4, fill=BADGE_FILL + (255,))
    txt = str(n)
    ss.text(c, c + 0.4, txt, F_ARIAL_B if len(txt) == 1 else F_NARROW_B, 10 if len(txt) == 1 else 9,
            BADGE_INK + (255,))
    return ss.keyed()


def draw_badge(ss, cx, cy, n, d=14):
    c = d / 2.0
    ss.circle(cx, cy, c - 0.1, fill=(14, 14, 18, 255))
    ss.circle(cx, cy, c - 1.3, fill=BADGE_FILL + (255,))
    txt = str(n)
    ss.text(cx, cy + 0.4, txt, F_ARIAL_B if len(txt) == 1 else F_NARROW_B, 10 if len(txt) == 1 else 9,
            BADGE_INK + (255,))


def leader(ss, pts, col=LEADER, dot=True):
    ss.line(pts, (10, 10, 12, 255), 2.6)
    ss.line(pts, col + (255,), 1.2)
    if dot:
        x, y = pts[-1]
        ss.circle(x, y, 2.2, fill=(10, 10, 12, 255))
        ss.circle(x, y, 1.4, fill=col + (255,))


# ------------------------------------------------------------------ live instruments (state sprites, S x)

def live_speedo(st, speed, red=None, yellow=None):
    """Speedometer face (S x RGB) with needle, LEDs, digital speed and hub, like the front end draws it."""
    S = common.S
    spr = st["sprites"]
    face = st["faces"]["speedo"]
    img = Image.new("RGB", face.size, (20, 21, 24))
    img.paste(face.convert("RGB"), (0, 0), face.split()[3].point(lambda v: 255 if v >= 128 else 0))
    ghost = st["seg_cells"][("seg_amber", " ")]
    x0, y0 = C.SPEEDO_DIGI[0] + 1, C.SPEEDO_DIGI[1] + 1
    txt = str(int(round(speed))).rjust(3)
    for i, ch in enumerate(txt):
        img.paste(st["seg_cells"][("seg_amber", ch)] if ch != " " else ghost, ((x0 + i * 16) * S, y0 * S))
    cx, cy = C.SPEEDO_C[0] * S, C.SPEEDO_C[1] * S
    for val, rad, name in ((red, C.SPEEDO_R_RED, "led_red"), (yellow, C.SPEEDO_R_YEL, "led_yellow")):
        if val is None:
            continue
        a = C.dial_angle(C.SPEEDO, round(val / 5.0) * 5)
        centred(img, spr[name], C.ring_pt(cx, cy, rad * S, a))
    piv = (C.SPEEDO_NEEDLE["piv"][0] * S, C.SPEEDO_NEEDLE["piv"][1] * S)
    rot_paste(img, spr["speedo_needle"], piv, (cx, cy), C.dial_angle(C.SPEEDO, speed))
    centred(img, spr["speedo_hub"], (cx, cy))
    return img


def live_jkv(st, rows, dist):
    """JKV face (S x RGB) with dot-matrix rows {row: (col, text)} and the red distance."""
    S = common.S
    img = st["faces"]["jkv"].convert("RGB").copy() if st["faces"]["jkv"].mode != "RGB" else st["faces"]["jkv"].copy()
    tx, ty = C.JKV_TEXT[0], C.JKV_TEXT[1]
    for row, (col0, line) in rows.items():
        for i, ch in enumerate(line):
            if ch != " ":
                img.paste(st["dot_cells"][ch], ((tx + (col0 + i) * 12) * S, (ty + row * 16) * S))
    x0, y0 = C.JKV_SEG[0] + 2, C.JKV_SEG[1] + 1
    for i, ch in enumerate(str(dist).rjust(C.JKV_SEG_N)):
        if ch != " ":
            img.paste(st["seg_cells"][("seg_red", ch)], ((x0 + i * 16) * S, y0 * S))
    return img


def glyph_text(dst, st, fname, x, y, text, tint, table="font_tables", sheetkey="font"):
    """Draw text with a generated glyph table (x1 table, S x sheet) at S x position (x, y) = x1 units * S."""
    S = common.S
    tab = st[table][fname]
    g = tab[0]
    sheet = st[sheetkey]
    pen = x
    for ch in text:
        gl = g.get(ord(ch))
        if not gl:
            continue
        gx, gy, gw, gh, ox, oy, adv = gl
        if gw:
            glyph = sheet.crop((gx * S, gy * S, (gx + gw) * S, (gy + gh) * S))
            m = key_mask(glyph)
            r, gg, b = glyph.split()
            glyph = Image.merge("RGB", (r.point(lambda v: v * tint[0] // 255), gg.point(lambda v: v * tint[1] // 255),
                                        b.point(lambda v: v * tint[2] // 255)))
            dst.paste(glyph, ((pen + ox) * S, (y + oy) * S), m)
        pen += adv
    return pen


def live_panel(st, demo=True):
    """The whole panel at S x with a typical driving state (what the front end draws on the help page)."""
    S = common.S
    p = st["panel"].copy()
    spr = st["sprites"]
    sx, sy = C.SPEEDO_AT
    sp = live_speedo(st, 142, 160, 80)
    face_mask = st["faces"]["speedo"].split()[3].point(lambda v: 255 if v >= 128 else 0)
    p.paste(sp, (sx * S, sy * S), face_mask)
    for (at, d) in ((C.MRBP_AT, C.MRBP), (C.BC_AT, C.BC)):
        c = ((at[0] + 44) * S, (at[1] + 44) * S)
        piv = (C.SMALL_NEEDLE["piv"][0] * S, C.SMALL_NEEDLE["piv"][1] * S)
        if d is C.MRBP:
            rot_paste(p, spr["needle_white"], piv, c, C.dial_angle(d, 5.0))
            rot_paste(p, spr["needle_red"], piv, c, C.dial_angle(d, 9.1))
        else:
            rot_paste(p, spr["needle_white"], piv, c, C.dial_angle(d, 0.0))
        centred(p, spr["hub_small"], c)
    for k in range(6):
        p.paste(spr["seg_traction"], ((C.FORCE_AT[0] + C.FORCE_SEG_X) * S, (C.FORCE_AT[1] + C.FORCE_UP[k]) * S),
                key_mask(spr["seg_traction"]))
    vc = (C.VOLT_AT[0] + C.VOLT_C[0], C.VOLT_AT[1] + C.VOLT_C[1])
    v = 0.0
    while v <= 25.5:
        x, y = C.ring_pt(vc[0], vc[1], C.VOLT_R, C.dial_angle(C.VOLT, v))
        centred(p, spr["led_green"], (x * S, y * S))
        v += 1.0
    for i, (lid, _, _) in enumerate(C.LAMPS):
        if lid in ("VIRR",):
            s_ = spr["lamp_on_%d" % i]
            q = C.lamp_pos(i)
            p.paste(s_, (q[0] * S, q[1] * S), key_mask(s_))
    jk = live_jkv(st, {0: (0, "NOP.RAJ."), 1: (0, "> 80"), 3: (0, "S 160")}, 1250)
    jm = st["faces"]["jkv_mask"]
    p.paste(jk, (C.JKV_AT[0] * S, C.JKV_AT[1] * S), jm)
    amber = (255, 176, 64)
    ix, iy = C.INFO_TEXT_AT
    lines = [("12:41:07", "+0:42"), ("Tikkurila", ""), ("3.2 km", "oik >"), ("tulo 12:47", "870 p")]
    for i, (l, r) in enumerate(lines):
        glyph_text(p, st, "UI_SMALL", ix, iy + i * C.INFO_LINE_PITCH, l, amber)
        if r:
            g = st["font_tables"]["UI_SMALL"][0]
            wdt = sum(g[ord(c)][6] for c in r)
            glyph_text(p, st, "UI_SMALL", C.INFO_SCREEN[0] + C.INFO_SCREEN[2] - 4 - wdt, iy + i * C.INFO_LINE_PITCH,
                       r, amber)
    h = spr["handle"]
    centred(p, h, (C.LEVER_X[0] * S, ((C.LEVER_Y0 + C.LEVER_Y1) / 2.0 - 0.4 * (C.LEVER_Y1 - C.LEVER_Y0) / 2.0) * S))
    centred(p, h, (C.LEVER_X[1] * S, C.BV_NOTCH[1] * S))
    centred(p, h, (C.LEVER_X[2] * S, C.LEVER_Y0 * S))
    return p


# ------------------------------------------------------------------ signal cards

SIG_CARD = (60, 124)
# name: (head, lit bits, scale)
SIG_ASPECTS = [
    ("SEIS", "MAIN", G.B_RED, 1.4),
    ("AJA35", "MAIN", G.B_GREEN | G.B_YELLOW, 1.4),
    ("AJA", "MAIN", G.B_GREEN, 1.4),
    ("ODOTA_SEIS", "DISTANT", G.B_DYELLOW, 1.4),
    ("ODOTA_AJA35", "DISTANT", G.B_DGREEN | G.B_DYELLOW, 1.4),
    ("ODOTA_AJA", "DISTANT", G.B_DGREEN, 1.4),
    ("AJA_ODOTA_SEIS", "COMBINED", G.B_GREEN | G.B_DYELLOW, 1.05),
    ("AJA35_ODOTA_AJA", "COMBINED", G.B_GREEN | G.B_YELLOW | G.B_DGREEN, 1.05),
]
SIG_MEANING = {
    "SEIS": "main signal: Seis (stop) - red",
    "AJA35": "main signal: Aja 35 (proceed, max 35 km/h from the first switch) - green + yellow",
    "AJA": "main signal: Aja (proceed) - green",
    "ODOTA_SEIS": "distant signal: Odota seis (expect stop) - yellow",
    "ODOTA_AJA35": "distant signal: Odota aja 35 (expect 35) - green + yellow, diagonal",
    "ODOTA_AJA": "distant signal: Odota aja (expect proceed) - green",
    "AJA_ODOTA_SEIS": "combined signal: Aja, odota seis (proceed, next signal stop)",
    "AJA35_ODOTA_AJA": "combined signal: Aja 35, odota aja (35 here, next signal proceed)",
}


def signal_card(head, lit, k):
    w, h = SIG_CARD
    ss = card(w, h, SKY_DUSK, ground_h=5, ground=(34, 40, 30))
    hw, hh, lamps = G.HEADS[head]
    W, H = hw * k, hh * k
    x0 = (w - W) / 2.0
    y0 = 4.0 if head != "COMBINED" else 2.5
    # mast + bracket
    mx = w / 2.0
    ss.rect(mx - 2.2, y0 + H - 4, mx + 2.2, h - 5, fill=(120, 124, 128, 255))
    ss.rect(mx - 2.2, y0 + H - 4, mx - 0.8, h - 5, fill=(160, 164, 168, 255))
    ss.rect(mx - 5, h - 7, mx + 5, h - 5, fill=(90, 92, 94, 255))
    # head body
    ss.rect(x0, y0, x0 + W, y0 + H, fill=(86, 88, 92, 255), radius=W * 0.45)
    ss.rect(x0 + 1.2 * k, y0 + 1.2 * k, x0 + W - 1.2 * k, y0 + H - 1.2 * k, fill=(14, 14, 16, 255), radius=W * 0.42)
    glows = []
    for bit, lx, ly, lr in lamps:
        col = G.BIT_COL[bit]
        cx, cy, r = x0 + lx * k, y0 + ly * k, lr * k
        ss.circle(cx, cy, r + 1.6 * k, fill=(4, 4, 5, 255))
        if lit & bit:
            base = G.LIT[col]
            ss.circle(cx, cy, r, fill=mix(base, (0, 0, 0), 0.2) + (255,))
            ss.circle(cx, cy, r * 0.82, fill=base + (255,))
            ss.circle(cx, cy, r * 0.45, fill=mix(base, (255, 255, 255), 0.65) + (255,))
            glows.append((cx, cy, r, base))
        else:
            ss.circle(cx, cy, r, fill=G.UNLIT[col] + (255,))
            ss.circle(cx - r * 0.3, cy - r * 0.35, r * 0.28, fill=mix(G.UNLIT[col], (200, 200, 200), 0.35) + (255,))
        ss.d.arc(ss.box(cx - r - 2.5 * k, cy - r - 2.5 * k, cx + r + 2.5 * k, cy + r + 2.5 * k), 200, 340,
                 fill=(44, 44, 48, 255), width=max(1, int(2 * k * ss.s)))
    img = ss.opaque()
    for cx, cy, r, base in glows:
        add_glow(img, cx, cy, r * 2.6, base, 0.85)
    return frame(img)


# ------------------------------------------------------------------ speed sign cards

def t101_on(ss, cx, cy, R, text):
    ss.circle(cx, cy, R, fill=SG.SIGN_RED + (255,))
    ss.circle(cx, cy, R * 25.6 / 31.6, fill=SG.SIGN_WHITE + (255,))
    ss.text(cx, cy + R * 0.04, text, F_ARIAL_B, R * 1.25, SG.SIGN_BLACK + (255,))


def post(ss, cx, y0, y1, w=3.4):
    ss.rect(cx - w / 2, y0, cx + w / 2, y1, fill=(150, 154, 158, 255))
    ss.rect(cx - w / 2, y0, cx - w / 6, y1, fill=(196, 200, 204, 255))


def sign_card_t101():
    w, h = 124, 124
    ss = card(w, h, SKY_DAY, ground_h=12, ground=(84, 116, 56))
    post(ss, w / 2.0, 60, h - 8)
    t101_on(ss, w / 2.0, 52, 44, "8")
    return frame(ss.opaque())


def sign_card_t102():
    w, h = 124, 124
    ss = card(w, h, SKY_DAY, ground_h=12, ground=(84, 116, 56))
    cx = w / 2.0
    post(ss, cx, 60, h - 8)
    # triangle (T-102) with "8"
    top, bot, half = 4.0, 70.0, 38.0
    ss.poly([(cx, top), (cx + half, bot), (cx - half, bot)], SG.SIGN_RED + (255,))
    ins = 7.5
    ss.poly([(cx, top + ins * 2.0), (cx + half - ins * 1.73, bot - ins), (cx - half + ins * 1.73, bot - ins)],
            SG.SIGN_WHITE + (255,))
    ss.text(cx, bot - ins - 15.5, "8", F_ARIAL_B, 34, SG.SIGN_BLACK + (255,))
    # T-109 plate "800"
    px0, py0, pw, ph = cx - 30, 76, 60, 22
    ss.rect(px0, py0, px0 + pw, py0 + ph, fill=SG.SIGN_BLACK + (255,), radius=2)
    ss.rect(px0 + 2, py0 + 2, px0 + pw - 2, py0 + ph - 2, fill=SG.SIGN_WHITE + (255,), radius=1)
    ss.text(cx, py0 + ph / 2.0 + 0.5, "800", F_NARROW_B, 19, SG.SIGN_BLACK + (255,))
    return frame(ss.opaque())


# ------------------------------------------------------------------ balise scenes

def track_persp(ss, w, h, hy, vx, F=180.0, E=1.2, balise_rows=()):
    """Low camera on the track (eye E m, focal F px): rails converge to (vx, hy). Returns the screen point of
    the nearest balise centre."""
    def row(z):
        return hy + F * E / z

    def x_at(u, z):
        return vx + u * F / z

    def quad(u0, u1, z0, z1, col, lift0=0.0, lift1=0.0):
        ss.poly([(x_at(u0, z0), row(z0) - lift0), (x_at(u1, z0), row(z0) - lift0), (x_at(u1, z1), row(z1) - lift1),
                 (x_at(u0, z1), row(z1) - lift1)], col + (255,))

    z_near = F * E / (h - hy) * 0.9
    zs = [z_near * 1.04 ** i for i in range(160)]
    for z0, z1 in zip(zs[:-1], zs[1:]):                       # shoulders + ballast
        k = min(1.0, z0 / 120.0)
        quad(-4.0, -2.4, z0, z1, mix((96, 104, 70), (128, 140, 96), k))
        quad(2.4, 4.0, z0, z1, mix((96, 104, 70), (128, 140, 96), k))
        quad(-2.4, 2.4, z0, z1, mix((118, 112, 104), (150, 150, 148), k))
    r = common.rng("help-ballast")
    for i in range(700):                                       # gravel speckle near the camera
        z = z_near * (1.0 + r.random() * 3.0)
        u = r.uniform(-2.3, 2.3)
        x, y = x_at(u, z), row(z)
        sz = 0.05 * F / z
        ss.circle(x, y, sz, fill=mix((96, 92, 88), (170, 164, 156), r.random()) + (255,))
    z = z_near - 0.3
    while z < 70:                                              # concrete sleepers, 0.6 m pitch, 0.26 m wide
        th = 0.16 * F / z
        quad(-1.3, 1.3, z, z + 0.26, (172, 170, 164) if z < 30 else (176, 176, 174), th, th * 0.85)
        quad(-1.3, 1.3, z, z, (108, 106, 102), 0.0, th)
        z += 0.6
    near = None
    for bz in balise_rows:                                     # balise ~0.36 x 0.5 m, 0.1 m tall, yellow
        th = 0.10 * F / bz + 0.16 * F / bz
        quad(-0.18, 0.18, bz, bz + 0.5, (252, 214, 50), th, th * 0.9)
        quad(-0.18, 0.18, bz, bz, (200, 156, 20), 0.16 * F / bz, th)
        if near is None:
            near = (x_at(0, bz + 0.25), row(bz + 0.25) - th)
    for u in (-0.7975, 0.7975):                                # rails: web/foot dark, head shiny
        zz = z_near * 0.9
        while zz < 600:
            z2 = zz * 1.06
            hh, h2 = 0.17 * F / zz, 0.17 * F / z2
            fu = u + 0.035 if u < 0 else u - 0.035          # the side facing the track centre is the visible one
            ss.poly([(x_at(fu, zz), row(zz) - hh), (x_at(fu, zz), row(zz)),
                     (x_at(fu, z2), row(z2)), (x_at(fu, z2), row(z2) - h2)], (96, 74, 58, 255))
            ss.poly([(x_at(u - 0.036, zz), row(zz) - hh), (x_at(u + 0.036, zz), row(zz) - hh),
                     (x_at(u + 0.036, z2), row(z2) - h2), (x_at(u - 0.036, z2), row(z2) - h2)],
                    (222, 222, 226, 255))
            zz = z2
    return near


def balise_scene():
    w, h = 252, 124
    ss = card(w, h, SKY_DAY)
    hy = 38
    grad_rect(ss, 0, hy, w, h, (118, 140, 74), (82, 110, 50))
    r = common.rng("help-trees")
    for i in range(70):
        x = r.uniform(-4, w + 4)
        th = r.uniform(5, 14)
        ss.poly([(x, hy - th), (x + 3.4, hy + 0.5), (x - 3.4, hy + 0.5)],
                mix((30, 60, 36), (60, 90, 56), r.random()) + (255,))
    near = track_persp(ss, w, h, hy, w * 0.5, balise_rows=(3.0, 6.0))
    # pointer to the balise group (yellow arrow from the upper right)
    bx, by = near
    tip = (bx + 14, by - 9)
    ss.line([(tip[0] + 34, tip[1] - 26), (tip[0] + 5, tip[1] - 4)], (20, 20, 24, 255), 4.4)
    ss.line([(tip[0] + 34, tip[1] - 26), (tip[0] + 5, tip[1] - 4)], (255, 214, 40, 255), 2.4)
    ss.poly([tip, (tip[0] + 2.5, tip[1] - 10), (tip[0] + 10, tip[1] - 2.5)], (255, 214, 40, 255))
    return frame(ss.opaque())


def balise_info_scene():
    """Side view: balise group under the train -> antenna -> the JKV knows the next signal, limit and distance."""
    w, h = 252, 124
    ss = card(w, h, SKY_DAY)
    gy = 104
    ss.rect(0, gy, w, h, fill=(120, 112, 100, 255))            # ballast
    ss.rect(0, gy, w, gy + 1.2, fill=(150, 142, 128, 255))
    for x in range(-2, w, 9):                                  # sleepers (side)
        ss.rect(x, gy - 1.5, x + 6, gy + 2.5, fill=(150, 148, 142, 255))
    ss.rect(0, gy - 4.5, w, gy - 1.5, fill=(90, 74, 62, 255))   # rail
    ss.rect(0, gy - 4.5, w, gy - 3.6, fill=(206, 206, 210, 255))
    # balise group A + B (yellow) between the sleepers ahead of the cab
    bx = (110, 126)
    for x in bx:
        ss.rect(x, gy - 3.5, x + 9, gy + 0.5, fill=(240, 196, 30, 255), radius=0.8)
        ss.rect(x, gy - 3.5, x + 9, gy - 2.6, fill=(255, 230, 90, 255))
    # train (cab end, moving right): body, windows, green stripe, bogie
    tx0, tx1, ty0, ty1 = -6, 136, 30, 82
    ss.rect(tx0, ty0, tx1 - 16, ty1, fill=(236, 238, 236, 255))
    ss.poly([(tx1 - 16, ty0), (tx1 - 4, ty0 + 10), (tx1, ty0 + 26), (tx1, ty1), (tx1 - 16, ty1)], (236, 238, 236, 255))
    ss.poly([(tx1 - 15, ty0 + 4), (tx1 - 6, ty0 + 12), (tx1 - 3, ty0 + 24), (tx1 - 15, ty0 + 24)], (40, 50, 62, 255))
    ss.rect(tx0, ty0 + 30, tx1, ty0 + 35, fill=(0, 150, 72, 255))
    for x in range(4, 96, 22):
        ss.rect(x, ty0 + 8, x + 14, ty0 + 22, fill=(40, 50, 62, 255), radius=1.5)
    ss.rect(tx0, ty1 - 6, tx1, ty1, fill=(60, 62, 66, 255))
    for wx in (14, 34, 78, 98):
        ss.rect(wx - 2, ty1, wx + 2, gy - 12, fill=(44, 44, 48, 255))
    ss.rect(8, ty1 + 2, 40, gy - 14, fill=(44, 44, 48, 255))
    ss.rect(72, ty1 + 2, 104, gy - 14, fill=(44, 44, 48, 255))
    for wx in (14, 34, 78, 98):
        ss.circle(wx, gy - 9.5, 5.2, fill=(30, 30, 32, 255))
        ss.circle(wx, gy - 9.5, 2.0, fill=(120, 120, 124, 255))
    # antenna under the cab (yellow-rimmed box)
    ax = 122
    ss.rect(ax - 8, ty1, ax + 8, ty1 + 5, fill=(255, 214, 40, 255), radius=1)
    ss.rect(ax - 7, ty1, ax + 7, ty1 + 4, fill=(30, 30, 34, 255), radius=1)
    # radio waves balise -> antenna
    for i, rr in enumerate((3.5, 7.0, 10.5)):
        ss.d.arc(ss.box(ax - rr, gy - 4 - rr, ax + rr, gy - 4 + rr), 215, 325,
                 fill=(255, 190, 20, 255), width=max(1, int(1.8 * ss.s)))
    # arrow up from the cab to the info bubble
    ss.line([(138, 70), (156, 56)], (30, 30, 34, 255), 2.4)
    ss.poly([(160, 52.5), (150.5, 54), (156, 61)], (30, 30, 34, 255))
    # info bubble: next signal, speed limit, distance
    bx0, by0, bx1, by1 = 162, 6, 248, 98
    ss.rect(bx0, by0, bx1, by1, fill=(30, 34, 40, 255), radius=5)
    ss.rect(bx0 + 1.5, by0 + 1.5, bx1 - 1.5, by1 - 1.5, fill=(250, 250, 246, 255), radius=4)
    # mini signal head (red lit)
    hx, hy = 176, 14
    ss.rect(hx, hy, hx + 13, hy + 30, fill=(20, 20, 22, 255), radius=6)
    for j, (col, on) in enumerate((("green", False), ("red", True), ("yellow", False))):
        cy = hy + 6 + j * 9
        ss.circle(hx + 6.5, cy, 3.4, fill=(G.LIT[col] if on else G.UNLIT[col]) + (255,))
    ss.rect(hx + 5.5, hy + 30, hx + 7.5, hy + 40, fill=(130, 130, 134, 255))
    # mini speed sign "8"
    t101_on(ss, 222, 27, 15, "8")
    # distance in red 7-seg style
    ss.rect(172, 62, 240, 88, fill=(16, 4, 4, 255), radius=2)
    ss.text(206, 75.5, "1250 m", F_DIN_C, 21, (255, 60, 40, 255))
    return frame(ss.opaque())


# ------------------------------------------------------------------ stop marks scene

def stop_scene():
    """Plan view: platform with T-272 marks 1-4 (x100 m train length); our ~190 m train stops at "2"."""
    w, h = 252, 124
    ss = card(w, h, ((92, 100, 92), (92, 100, 92)))
    # platform (top band) + edge
    py0, py1 = 6, 56
    ss.rect(0, py0, w, py1, fill=(112, 112, 116, 255))
    ss.rect(0, py1 - 6, w, py1 - 2, fill=(226, 226, 218, 255))     # tactile strip
    ss.rect(0, py1 - 2, w, py1, fill=(176, 174, 166, 255))         # kerb
    for x in range(0, w, 16):
        ss.line([(x, py0), (x, py1 - 7)], (102, 102, 106, 255), 0.6)
    # track (plan): ballast, sleepers, rails
    ty0, ty1 = 64, 112
    ss.rect(0, ty0, w, ty1, fill=(120, 114, 106, 255))
    for x in range(0, w, 5):
        ss.rect(x, ty0 + 6, x + 2.4, ty1 - 6, fill=(158, 156, 150, 255))
    for ry in (ty0 + 13, ty1 - 13):
        ss.rect(0, ry - 1.2, w, ry + 1.2, fill=(206, 206, 210, 255))
    # marks: blue boards at the platform edge (drawn face-up), x = centre + N x 40 px
    marks = [("1", 92), ("2", 132), ("3", 172), ("4", 212)]
    for g, x in marks:
        ss.rect(x - 7, py1 - 34, x + 7, py1 - 9, fill=SG.SIGN_BLUE + (255,), radius=2)
        ss.text(x, py1 - 21, g, F_ARIAL_B, 16, (250, 250, 250, 255))
        ss.rect(x - 1, py1 - 9, x + 1, py1 - 6, fill=(60, 60, 64, 255))
    # train (plan), nose at mark "2"
    nose = 132
    ss.rect(-4, ty0 + 7, nose - 12, ty1 - 7, fill=(236, 238, 236, 255), radius=2)
    ss.poly([(nose - 12, ty0 + 7), (nose - 4, ty0 + 10), (nose, ty0 + 18), (nose, ty1 - 18), (nose - 4, ty1 - 10),
             (nose - 12, ty1 - 7)], (236, 238, 236, 255))
    ss.rect(-4, ty0 + 7, nose - 12, ty0 + 10, fill=(0, 150, 72, 255))
    ss.rect(-4, ty1 - 10, nose - 12, ty1 - 7, fill=(0, 150, 72, 255))
    for x in range(10, nose - 20, 27):
        ss.line([(x, ty0 + 8), (x, ty1 - 8)], (170, 176, 180, 255), 0.8)
    ss.rect(nose - 14, ty0 + 14, nose - 4, ty1 - 14, fill=(40, 50, 62, 255), radius=2)  # cab window (roof view)
    # green guide: dashed line from the mark to the nose + check mark
    y = py1 - 6
    while y < ty0 + 8:
        ss.line([(nose, y), (nose, y + 2.4)], (60, 230, 90, 255), 1.6)
        y += 4.2
    ss.circle(nose + 14, ty0 + 30, 7.5, fill=(30, 140, 60, 255))
    ss.line([(nose + 10.5, ty0 + 30), (nose + 13, ty0 + 33), (nose + 18, ty0 + 26.5)], (255, 255, 255, 255), 2.0)
    # driving direction arrow
    ss.poly([(20, h - 6), (44, h - 6), (44, h - 9.5), (52, h - 4), (44, h + 1.5), (44, h - 2), (20, h - 2)],
            (240, 240, 240, 255))
    return frame(ss.opaque())


# ------------------------------------------------------------------ vigilance, keys, badges

def vigil_icon():
    w, h = 124, 52
    ss = SS(w, h)
    ss.rect(0, 0, w, h, fill=(30, 36, 44, 255), radius=6)
    ss.rect(1.5, 1.5, w - 1.5, h - 1.5, fill=(44, 52, 62, 255), radius=5)
    # TURVA lamp lit (bigger copy of the desk lamp)
    lx, ly, lw, lh = 8, 12, 64, 28
    base = C.LAMP_COL["amber"]
    ss.rect(lx, ly, lx + lw, ly + lh, fill=(10, 10, 12, 255), radius=4)
    ss.rect(lx + 2, ly + 2, lx + lw - 2, ly + lh - 2, fill=base + (255,), radius=3)
    ss.rect(lx + 5, ly + 4, lx + lw - 5, ly + lh / 2.0, fill=mix(base, (255, 255, 255), 0.35) + (255,), radius=2)
    ss.text(lx + lw / 2.0, ly + lh / 2.0 + 0.6, "TURVA", F_NARROW_B, 15, (24, 14, 8, 255))
    # buzzer: speaker + waves
    sx, sy = 84, 26
    ss.rect(sx, sy - 5, sx + 6, sy + 5, fill=(230, 230, 230, 255))
    ss.poly([(sx + 6, sy - 5), (sx + 14, sy - 12), (sx + 14, sy + 12), (sx + 6, sy + 5)], (230, 230, 230, 255))
    for rr in (6.0, 11.0, 16.0):
        ss.d.arc(ss.box(sx + 12 - rr, sy - rr, sx + 12 + rr, sy + rr), 310, 50, fill=(255, 196, 40, 255),
                 width=max(1, int(2.0 * ss.s)))
    return ss.keyed()


KEYS = [  # name, legend, width (x1)
    ("A", "A", 26), ("Z", "Z", 26), ("X", "X", 26), ("K", "K", 26), ("M", "M", 26), ("G", "G", 26), ("B", "B", 26),
    ("Q", "Q", 26), ("E", "E", 26), ("W", "W", 26), ("V", "V", 26), ("H", "H", 26), ("N", "N", 26), ("J", "J", 26),
    ("P", "P", 26), ("O", "O", 26), ("F", "F", 26), ("R", "R", 26), ("S", "S", 26), ("L", "L", 26), ("T", "T", 26),
    ("1", "1", 26), ("2", "2", 26), ("3", "3", 26),
    ("UP", "^", 26), ("DOWN", "v", 26), ("LEFT", "<", 26), ("RIGHT", ">", 26),
    ("ESC", "Esc", 32), ("F1", "F1", 32), ("F9", "F9", 32), ("F11", "F11", 32), ("F12", "F12", 32),
    ("ENTER", "Enter", 50), ("BACKSPACE", "Backspace", 62), ("SPACE", "Space", 104),
]


def keycap(legend, w, h=26):
    ss = SS(w, h)
    ss.rect(0, 0, w, h, fill=(28, 30, 34, 255), radius=4)
    ss.rect(1, 1, w - 1, h - 1, fill=(150, 154, 160, 255), radius=3.5)
    ss.rect(1, h - 5, w - 1, h - 1, fill=(112, 116, 122, 255), radius=3)
    ss.rect(3, 2, w - 3, h - 5.5, fill=(232, 234, 236, 255), radius=3)
    ss.rect(3.5, 2.4, w - 3.5, 5, fill=(248, 248, 250, 255), radius=2)
    cx, cy = w / 2.0, (2 + h - 5.5) / 2.0 + 0.3
    ink = (24, 26, 30, 255)
    if legend in ("^", "v", "<", ">"):
        a = {"^": 0, ">": 90, "v": 180, "<": 270}[legend]

        def rp(x, y):
            t = math.radians(a)
            return (cx + x * math.cos(t) - y * math.sin(t), cy + x * math.sin(t) + y * math.cos(t))
        ss.poly([rp(0, -6.5), rp(5.5, 0), rp(2, 0), rp(2, 6), rp(-2, 6), rp(-2, 0), rp(-5.5, 0)], ink)
    elif len(legend) == 1:
        ss.text(cx, cy, legend, F_TAHOMA_B, 14, ink)
    elif legend == "Backspace":
        ss.poly([(cx - 24, cy), (cx - 18, cy - 4.5), (cx - 18, cy + 4.5)], ink)
        ss.rect(cx - 18, cy - 1, cx - 11, cy + 1, fill=ink)
        ss.text(cx + 6, cy, "Bksp", F_TAHOMA_B, 11, ink)
    else:
        ss.text(cx, cy, legend, F_TAHOMA_B, 11, ink)
    return ss.keyed()


# ------------------------------------------------------------------ the JKV picture (speedometer + JKV unit)

JKV_PIC = (392, 216)
JKV_SPEEDO_AT = (6, 12)
JKV_UNIT_AT = (236, 12)
JKV_EXAMPLE = dict(speed=142, red=160, yellow=80, rows={0: (0, "NOP.RAJ."), 1: (0, "> 80"), 3: (0, "S 160")},
                   dist=1250)
JKV_CALLOUTS = [   # n, badge centre, target (picture coords), meaning
    (1, None, None, "needle and digital number: your speed (km/h)"),
    (2, None, None, "red LED: permitted speed NOW (JKV brakes if you go over it)"),
    (3, None, None, "yellow LED: target speed ahead (here 80 km/h)"),
    (4, None, None, "cause of the target: OPASTIN / SEIS (signal at stop), VAIHDE (switch), NOP.RAJ. (speed limit), "
                    "VARATTU (occupied track)"),
    (5, None, None, "target speed (> 80 = 80 km/h)"),
    (6, None, None, "permitted speed (S 160)"),
    (7, None, None, "distance to the target point in metres"),
]


def jkv_picture(st):
    S = common.S
    w, h = JKV_PIC
    ss = SS(w, h)
    grad_rect(ss, 0, 0, w, h, C.DESK_TOP, C.DESK_BOT)
    img = ss.opaque()
    sp = live_speedo(st, JKV_EXAMPLE["speed"], JKV_EXAMPLE["red"], JKV_EXAMPLE["yellow"])
    fm = st["faces"]["speedo"].split()[3].point(lambda v: 255 if v >= 128 else 0)
    img.paste(sp, (JKV_SPEEDO_AT[0] * S, JKV_SPEEDO_AT[1] * S), fm)
    jk = live_jkv(st, JKV_EXAMPLE["rows"], JKV_EXAMPLE["dist"])
    img.paste(jk, (JKV_UNIT_AT[0] * S, JKV_UNIT_AT[1] * S), st["faces"]["jkv_mask"])
    # overlay: leaders + badges (drawn on a transparent supersampled layer, composited)
    ov = SS(w, h)
    sx, sy = JKV_SPEEDO_AT
    cx, cy = sx + C.SPEEDO_C[0], sy + C.SPEEDO_C[1]
    red_pt = C.ring_pt(cx, cy, C.SPEEDO_R_RED, C.dial_angle(C.SPEEDO, JKV_EXAMPLE["red"]))
    yel_pt = C.ring_pt(cx, cy, C.SPEEDO_R_YEL, C.dial_angle(C.SPEEDO, JKV_EXAMPLE["yellow"]))
    digi = (sx + C.SPEEDO_DIGI[0], sy + C.SPEEDO_DIGI[1] + C.SPEEDO_DIGI[3] / 2.0)
    ux, uy = JKV_UNIT_AT
    tx = ux + C.JKV_TEXT[0]
    row_y = lambda r: uy + C.JKV_TEXT[1] + r * 16 + 8          # noqa: E731
    seg_y = uy + C.JKV_SEG[1] + C.JKV_SEG[3] / 2.0
    bx = w - 13
    items = [
        (1, (sx + 12, sy + 186), [(sx + 19, sy + 181), digi]),
        (2, (sx + 205, sy + 8), [(sx + 199, sy + 12), red_pt]),
        (3, (sx + 7, sy + 8), [(sx + 13, sy + 13), yel_pt]),
        (4, (bx, row_y(0)), [(bx - 7, row_y(0)), (tx + 8 * 12 + 1, row_y(0))]),
        (5, (bx, row_y(1) + 2), [(bx - 7, row_y(1) + 2), (tx + 4 * 12 + 1, row_y(1))]),
        (6, (bx, row_y(3)), [(bx - 7, row_y(3)), (tx + 5 * 12 + 1, row_y(3))]),
        (7, (bx, seg_y), [(bx - 7, seg_y), (ux + C.JKV_SEG[0] + C.JKV_SEG[2] + 1, seg_y)]),
    ]
    for n, b, pts in items:
        leader(ov, pts)
    for n, b, pts in items:
        draw_badge(ov, b[0], b[1], n)
    o = ov.done()
    base = img.convert("RGBA")
    base.alpha_composite(o)
    st.setdefault("help_meta", {})["jkv_items"] = items
    return frame(base.convert("RGB"))


# ------------------------------------------------------------------ panel callouts (live panel on the help page)

PANEL_CALLOUTS = [   # n, badge centre (panel coords), what
    (1, (143, 9), "info display: clock, delay (+ late / - early), next stop, distance to it and the door side, "
                  "arrival time, score"),
    (2, (34, 102), "AJO: traction / electric brake lever (A more, Z less, X to 0); up = power (VETO), down = "
                   "electric brake (SJ)"),
    (3, (78, 102), "JV: train brake valve (K less, M more; 1 release, 2 running, 3 lap; Backspace emergency); "
                   "T release, A running, P lap, J service, H emergency"),
    (4, (122, 102), "VJ: loco brake (G off, B on): brakes the locomotive only"),
    (5, (158, 178), "speedometer: needle = speed; red LED = permitted speed, yellow LED = target speed (JKV)"),
    (6, (246, 151), "digital speed (km/h)"),
    (7, (354, 9), "force: green up = traction, amber down = electric brake (kN)"),
    (8, (435, 9), "line voltage (kV): about 25 kV when the pantograph is up and the breaker is on"),
    (9, (451, 11), "pressure: red needle PS = main reservoir, white JJ = brake pipe (5 bar = released)"),
    (10, (621, 12), "brake cylinder pressure JS (0 = no brake)"),
    (11, (533, 104), "warning lamps (see the lamp list)"),
    (12, (647, 13), "emergency brake button HÄTÄ (Backspace)"),
    (13, (676, 12), "JKV unit: cause, target speed, permitted speed, distance (see the JKV page)"),
]

LAMP_HELP = {
    "PK": "main breaker OPEN: no power (O closes it)",
    "VIRR": "pantograph up (P raises/lowers it)",
    "EROTUS": "no line voltage / neutral section: coast through",
    "HATA": "emergency brake on (wait for standstill, then release)",
    "LUISTO": "wheel slip while powering: less power, use sand (S)",
    "LIUKU": "wheel slide while braking: brake less",
    "HIEKKA": "sander on (S)",
    "TURVA": "vigilance: press Space or V now, or the train brakes",
    "OVET": "doors not closed and locked: you cannot depart",
    "OVI_V": "left doors released/open (Q)",
    "OVI_O": "right doors released/open (E)",
    "LAHTO": "conductor: ready to depart (doors closed, time is up)",
}


# ------------------------------------------------------------------ build

def build(state):
    S = common.S
    x1 = state.get("x1")
    # helpers for live drawing: JKV face mask
    jf = state["faces"]["jkv"]
    state["faces"]["jkv_mask"] = (jf.split()[3].point(lambda v: 255 if v >= 128 else 0) if jf.mode == "RGBA"
                                  else key_mask(jf))
    sheet = Image.new("RGB", (SHEET_W * S, SHEET_H * S), KEY)
    packer = Packer(cols=SHEET_W // 256, pad=2)
    rects = {}
    sprites = {}

    def fixed(name, im, xy):
        packer.reserve(xy[0], xy[1], im.size[0] // S, im.size[1] // S)
        rects[name] = paste_s(sheet, im, xy)
        sprites[name] = im

    def packed(name, im):
        x, y = packer.place(im.size[0] // S, im.size[1] // S)
        rects[name] = paste_s(sheet, im, (x, y))
        sprites[name] = im

    fixed("JKV", jkv_picture(state), (2, 2))
    fixed("BALISE", balise_scene(), (514, 2))
    fixed("BALISE_INFO", balise_info_scene(), (770, 2))
    fixed("STOP_MARKS", stop_scene(), (514, 130))
    fixed("SIGN_T101", sign_card_t101(), (770, 130))
    fixed("SIGN_T102_T109", sign_card_t102(), (898, 130))
    for i, (nm, head, lit, k) in enumerate(SIG_ASPECTS):
        fixed("SIG_" + nm, signal_card(head, lit, k), (2 + i * 64, 258))
    packed("VIGIL", vigil_icon())
    for n in range(1, 21):
        packed("BADGE_%d" % n, badge_img(n))
    for name, legend, kw in KEYS:
        packed("KEY_" + name, keycap(legend, kw))
    assert packer.size()[0] <= SHEET_W and packer.size()[1] <= SHEET_H, packer.size()
    save_bmp(sheet, os.path.join(out_dir(), "help.bmp"))
    preview_sheet(sheet, "help.png", scale=1)
    state["help"] = sheet
    state["help_rects"] = rects
    state["help_sprites"] = sprites
    write_header(rects)


def write_header(r):
    H = HDR
    H.section("help.bmp  (%dx%d, keyed) - help page pictures (A2)" % (SHEET_W, SHEET_H),
              """Pictures are opaque cards (draw as they are); keycaps, badges and VIGIL are keyed. HELP_JKV, HELP_BALISE,
HELP_BALISE_INFO and HELP_STOP_MARKS are bigger than 128 px: 2D only (spr_draw / tiles_draw_rect; they span 256 tiles
in the x2 sheet). Everything else lies in one 128 cell (x1) = one 256 tile (x2). Legend texts: art/ART_NOTES.md
("Help pictures"). Cab panel page: draw the panel (live or demo) and ART_HELP_BADGE[n-1] centred at
ART_HELP_PANEL_CALLOUT[n-1] (panel coordinates; x2: both x 2).""")
    order = ["JKV", "BALISE", "BALISE_INFO", "STOP_MARKS", "SIGN_T101", "SIGN_T102_T109"]
    cm = {"JKV": "speedometer + JKV unit, 7 numbered callouts (NOP.RAJ. 80 at 1250 m, permitted 160)",
          "BALISE": "driver's view: a balise group (two yellow boxes) between the rails",
          "BALISE_INFO": "balise -> antenna under the cab -> JKV learns next signal, speed limit, distance",
          "STOP_MARKS": "plan view: T-272 marks 1-4 (x100 m train length), our train stopped at 2",
          "SIGN_T101": "T-101 speed sign '8' = 80 km/h from here",
          "SIGN_T102_T109": "T-102 advance sign '8' + T-109 plate 800 m: 80 km/h limit 800 m ahead"}
    for n in order:
        big = not common.in_cell(*r[n])
        H.rect("ART_HELP_" + n, r[n], cm[n] + ("; 2D only, spans tiles" if big else ""), tile_check=not big)
        if big and common.S == 1:
            common.X2_OVERSIZE.append(("ART_HELP_" + n,) + tuple(r[n]))
    for nm, head, lit, k in SIG_ASPECTS:
        H.rect("ART_HELP_SIG_" + nm, r["SIG_" + nm], SIG_MEANING[nm])
    H.rect("ART_HELP_VIGIL", r["VIGIL"], "vigilance: TURVA lamp + buzzer")
    H.rect_array("ART_HELP_BADGE", [r["BADGE_%d" % n] for n in range(1, 21)], "numbers 1..20, index = n - 1, 14x14")
    H.define("ART_HELP_BADGES", 20)
    for name, legend, kw in KEYS:
        H.rect("ART_HELP_KEY_" + name, r["KEY_" + name], "keycap '%s'" % legend)
    H.raw("\n/* Cab panel callouts: badge n at ART_HELP_PANEL_CALLOUT[n-1] (centre, panel coordinates). Texts in ART_NOTES.md. */\n")
    H.point_array("ART_HELP_PANEL_CALLOUT", [p for (_, p, _) in PANEL_CALLOUTS], "1..%d" % len(PANEL_CALLOUTS))
    H.define("ART_HELP_PANEL_CALLOUTS", len(PANEL_CALLOUTS))


# ------------------------------------------------------------------ previews (x1 pass state st1, x2 pass state st2)

def _with_scale(s, fn, *a):
    old = common.S
    common.set_scale(s)
    try:
        return fn(*a)
    finally:
        common.set_scale(old)


def previews(st1, st2):
    if not os.path.isdir(PREVIEW_DIR):
        os.makedirs(PREVIEW_DIR)
    # 1) x1 vs x2 crop: info display + speedometer (x1 nearest-upscaled 2x | x2 native)
    p1 = _with_scale(1, live_panel, st1)
    p2 = _with_scale(2, live_panel, st2)
    box = (0, 0, 346, 200)
    a = p1.crop(box).resize((692, 400), Image.NEAREST)
    b = p2.crop(tuple(v * 2 for v in box))
    out = Image.new("RGB", (692 * 2 + 12, 400 + 24), (24, 26, 30))
    out.paste(a, (0, 24))
    out.paste(b, (692 + 12, 24))
    d = ImageDraw.Draw(out)
    from common import font
    f = font(F_TAHOMA_B, 15)
    d.text((8, 3), "x1 (data/art) shown 2x, nearest", font=f, fill=(230, 230, 230))
    d.text((692 + 20, 3), "x2 (data/art/x2) native", font=f, fill=(230, 230, 230))
    out.save(os.path.join(PREVIEW_DIR, "x1_vs_x2_speedo.png"))
    # 2) help panel page mock-up (800x600): legend above, live panel with badges below
    scr = Image.new("RGB", (800, 600), (22, 28, 38))
    scr.paste(p1, (0, 400))
    for n, (cx, cy), txt in PANEL_CALLOUTS:
        bd = st1["help_sprites"]["BADGE_%d" % n]
        centred(scr, bd, (cx, cy + 400))
    y = 14
    glyph_text(scr, st1, "UI_BIG", 20, y, "The cab desk", (255, 255, 255))
    y += 34
    for n, _, txt in PANEL_CALLOUTS:
        bd = st1["help_sprites"]["BADGE_%d" % n]
        scr.paste(bd, (20, y + 1), key_mask(bd))
        line = txt if len(txt) < 104 else txt[:101] + "..."
        glyph_text(scr, st1, "UI_SMALL", 40, y, line, (225, 230, 236))
        y += 17
    scr.save(os.path.join(PREVIEW_DIR, "help_panel.png"))
    # 3) a signals help page mock-up (800x600) using the cards at x1
    scr = Image.new("RGB", (800, 600), (22, 28, 38))
    glyph_text(scr, st1, "UI_BIG", 20, 14, "Signals", (255, 255, 255))
    x = 20
    for i, (nm, head, lit, k) in enumerate(SIG_ASPECTS):
        im = st1["help_sprites"]["SIG_" + nm]
        scr.paste(im, (x, 60))
        lab = {"SEIS": "Seis", "AJA35": "Aja 35", "AJA": "Aja", "ODOTA_SEIS": "Odota seis",
               "ODOTA_AJA35": "Odota aja 35", "ODOTA_AJA": "Odota aja", "AJA_ODOTA_SEIS": "Aja, odota",
               "AJA35_ODOTA_AJA": "Aja 35, odota"}[nm]
        glyph_text(scr, st1, "UI_SMALL", x, 190, lab, (225, 230, 236))
        x += 60 + 32 if i in (2, 5) else 60 + 8
    for i, nm in enumerate(("SIGN_T101", "SIGN_T102_T109", "BALISE", "BALISE_INFO")):
        im = st1["help_sprites"][nm]
        scr.paste(im, ((20, 156, 292, 548)[i], 230))
    scr.paste(st1["help_sprites"]["STOP_MARKS"], (20, 370))
    scr.paste(st1["help_sprites"]["JKV"], (292, 370))
    kx = 20
    for name in ("A", "Z", "K", "M", "Q", "E", "W", "SPACE"):
        im = st1["help_sprites"]["KEY_" + name]
        scr.paste(im, (kx, 504), key_mask(im))
        kx += im.size[0] + 4
    vg = st1["help_sprites"]["VIGIL"]
    scr.paste(vg, (20, 540), key_mask(vg))
    scr.save(os.path.join(PREVIEW_DIR, "help_pages.png"))
    # 4) the JKV picture at x2 (native) for a close look
    st2["help_sprites"]["JKV"].save(os.path.join(PREVIEW_DIR, "help_jkv_x2.png"))
