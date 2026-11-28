/* panel.cpp - see panel.h. Owner: T6. Layout values are panel-local pixels (0..800, 0..200); PANEL_Y is added when
   drawing. When A1's art exists (art_rects.h), its instrument centres/radii replace the defaults in s_L. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "panel.h"
#include "art.h"
#include "art_rects.h"
#include "rt_signal.h"
#include "rt_jkv.h"

typedef struct Gauge { float cx, cy, r, vmin, vmax, a0, a1; } Gauge;   /* a0..a1 = sweep, radians clockwise from up */
typedef struct Layout {
    Gauge speedo, mrbp, bc;
    float forceX, forceY0, forceY1, voltX;          /* vertical bars (x = left edge, 16 px wide) */
    float lampX, lampY, lampW, lampH;               /* 3 x 4 matrix */
    float jkvX, jkvY, jkvW, jkvH;
    float infoX, infoY, infoW, infoH;
    float leverX, leverY0, leverY1, valveX, valveY, locoX;
} Layout;

static Layout  s_L;
static float   s_py = 400.0f;                     /* T10: panel top in the current ui units (PANEL_Y, or 0 for demos) */
static TileSet s_bg;
static int     s_a1;
static float   s_teMax;                         /* T17: Sm5 TFT bar scale (Game.te_max_kn) */
static const char *const s_lampName[12] = { "SLIP", "SLIDE", "MB OFF", "PANTO", "LINE", "DOORS", "READY", "VIGIL",
                                            "SAND", "COMPR", "EMERG", "BRAKES" };

static void layout_defaults(Layout *L)
{
    L->speedo.cx = 98.0f; L->speedo.cy = 100.0f; L->speedo.r = 90.0f;
    L->speedo.vmin = 0.0f; L->speedo.vmax = 260.0f; L->speedo.a0 = E_DEG2RAD(-135.0f); L->speedo.a1 = E_DEG2RAD(135.0f);
    L->mrbp.cx = 240.0f; L->mrbp.cy = 52.0f; L->mrbp.r = 46.0f;
    L->mrbp.vmin = 0.0f; L->mrbp.vmax = 10.0f; L->mrbp.a0 = E_DEG2RAD(-135.0f); L->mrbp.a1 = E_DEG2RAD(135.0f);
    L->bc = L->mrbp; L->bc.cy = 149.0f; L->bc.vmax = 6.0f;
    L->forceX = 298.0f; L->forceY0 = 22.0f; L->forceY1 = 178.0f; L->voltX = 326.0f;
    L->lampX = 356.0f; L->lampY = 14.0f; L->lampW = 38.0f; L->lampH = 44.0f;
    L->jkvX = 478.0f; L->jkvY = 8.0f; L->jkvW = 146.0f; L->jkvH = 184.0f;
    L->infoX = 632.0f; L->infoY = 8.0f; L->infoW = 164.0f; L->infoH = 86.0f;
    L->leverX = 648.0f; L->leverY0 = 108.0f; L->leverY1 = 188.0f; L->valveX = 676.0f; L->valveY = 102.0f; L->locoX = 774.0f;
}

static float g_ang(const Gauge *g, float v)
{
    float t = (v - g->vmin) / (g->vmax - g->vmin);
    t = E_CLAMP(t, -0.02f, 1.02f);
    return g->a0 + (g->a1 - g->a0) * t;
}

/* ---------------------------------------------------------------- placeholder background (GDI, once) */
static void gdi_text(HDC dc, int x, int y, const char *s, COLORREF c, int align)
{
    SIZE sz;
    SetTextColor(dc, c);
    GetTextExtentPoint32(dc, s, (int)strlen(s), &sz);
    if (align == 1) x -= sz.cx / 2;
    else if (align == 2) x -= sz.cx;
    TextOut(dc, x, y - sz.cy / 2, s, (int)strlen(s));
}

static void gdi_gauge(HDC dc, const Gauge *g, int major, int minor, int labelEvery, const char *title, void *fnt)
{
    HBRUSH br = CreateSolidBrush(RGB(14, 14, 16)), old;
    HPEN pen = CreatePen(PS_SOLID, 3, RGB(40, 40, 44)), op;
    HPEN tick = CreatePen(PS_SOLID, 2, RGB(235, 235, 235)), thin = CreatePen(PS_SOLID, 1, RGB(200, 200, 200));
    int cx = (int)g->cx, cy = (int)g->cy, r = (int)g->r, k, n;
    old = (HBRUSH)SelectObject(dc, br);
    op = (HPEN)SelectObject(dc, pen);
    Ellipse(dc, cx - r - 3, cy - r - 3, cx + r + 4, cy + r + 4);
    SelectObject(dc, fnt);
    n = (int)((g->vmax - g->vmin) / (float)minor + 0.5f);
    for (k = 0; k <= n; k++) {
        float v = g->vmin + (float)(k * minor), a = g_ang(g, v);
        int isMaj = ((int)(v + 0.5f) % major) == 0;
        float r0 = (float)r - (isMaj ? 10.0f : 5.0f), r1 = (float)r - 1.0f;
        SelectObject(dc, isMaj ? tick : thin);
        MoveToEx(dc, cx + e_ftoi((float)sin(a) * r0), cy - e_ftoi((float)cos(a) * r0), NULL);
        LineTo(dc, cx + e_ftoi((float)sin(a) * r1), cy - e_ftoi((float)cos(a) * r1));
        if (isMaj && ((int)(v + 0.5f) % labelEvery) == 0) {
            char t[8];
            float rl = (float)r - (r > 60 ? 22.0f : 17.0f);
            e_snprintf(t, (int)sizeof(t), "%d", (int)(v + 0.5f));
            gdi_text(dc, cx + e_ftoi((float)sin(a) * rl), cy - e_ftoi((float)cos(a) * rl), t, RGB(240, 240, 240), 1);
        }
    }
    gdi_text(dc, cx, cy + r / 2 + (r > 60 ? 18 : 4), title, RGB(180, 180, 180), 1);
    SelectObject(dc, old);
    SelectObject(dc, op);
    DeleteObject(br); DeleteObject(pen); DeleteObject(tick); DeleteObject(thin);
}

static void gdi_box(HDC dc, int x, int y, int w, int h, COLORREF fill, COLORREF edge)
{
    HBRUSH br = CreateSolidBrush(fill), ob;
    HPEN pen = CreatePen(PS_SOLID, 2, edge), op;
    ob = (HBRUSH)SelectObject(dc, br);
    op = (HPEN)SelectObject(dc, pen);
    RoundRect(dc, x, y, x + w, y + h, 8, 8);
    SelectObject(dc, ob); SelectObject(dc, op);
    DeleteObject(br); DeleteObject(pen);
}

static int make_placeholder_bg(void)
{
    Canvas c;
    EImage img;
    HDC dc;
    void *f9, *f11, *f13b;
    const Layout *L = &s_L;
    int i, y;
    if (!canvas_begin(&c, 800, 200, 0x858278)) return 0;
    dc = (HDC)c.dc;
    f9 = canvas_font(10, 0, "Arial");
    f11 = canvas_font(12, 1, "Arial");
    f13b = canvas_font(13, 1, "Arial");
    /* desk: lighter top lip, darker lower area */
    for (y = 0; y < 200; y++) {
        int k = y < 4 ? 60 : 0, x;
        u32 col = (u32)(0x85 + k - y / 12) << 16 | (u32)(0x82 + k - y / 12) << 8 | (u32)(0x78 + k - y / 12);
        for (x = 0; x < 800; x++) c.bits[y * 800 + x] = col;
    }
    gdi_box(dc, 2, 4, 194, 194, RGB(46, 46, 50), RGB(30, 30, 32));          /* speedometer bezel */
    gdi_box(dc, 188, 2, 104, 196, RGB(96, 94, 88), RGB(60, 58, 54));       /* gauge plate */
    gdi_box(dc, 292, 6, 60, 190, RGB(52, 54, 58), RGB(30, 30, 32));        /* bars */
    gdi_box(dc, 352, 6, 122, 190, RGB(70, 72, 76), RGB(40, 40, 44));       /* lamp matrix */
    gdi_box(dc, (int)L->jkvX - 4, (int)L->jkvY - 4, (int)L->jkvW + 8, (int)L->jkvH + 8, RGB(20, 20, 22), RGB(8, 8, 8));
    gdi_box(dc, (int)L->infoX - 2, (int)L->infoY - 2, (int)L->infoW + 4, (int)L->infoH + 4, RGB(16, 18, 26), RGB(8, 8, 8));
    gdi_box(dc, 632, 98, 166, 100, RGB(58, 70, 80), RGB(36, 44, 50));      /* controller console */
    SelectObject(dc, f9);
    gdi_gauge(dc, &L->speedo, 20, 10, 20, "km/h", f9);
    gdi_gauge(dc, &L->mrbp, 2, 1, 2, "MR / BP bar", f9);
    gdi_gauge(dc, &L->bc, 1, 1, 1, "BC bar", f9);
    /* bar scales */
    SelectObject(dc, f9);
    gdi_box(dc, (int)L->forceX - 2, (int)L->forceY0 - 2, 20, (int)(L->forceY1 - L->forceY0) + 4, RGB(10, 10, 10), RGB(0, 0, 0));
    gdi_box(dc, (int)L->voltX - 2, (int)L->forceY0 - 2, 20, (int)(L->forceY1 - L->forceY0) + 4, RGB(10, 10, 10), RGB(0, 0, 0));
    gdi_text(dc, (int)L->forceX + 8, 12, "kN", RGB(200, 200, 200), 1);
    gdi_text(dc, (int)L->voltX + 8, 12, "kV", RGB(200, 200, 200), 1);
    gdi_text(dc, (int)L->forceX + 8, 188, "F", RGB(200, 200, 200), 1);
    gdi_text(dc, (int)L->voltX + 8, 188, "U", RGB(200, 200, 200), 1);
    /* lamp labels */
    for (i = 0; i < 12; i++) {
        int col = i % 3, row = i / 3;
        int x = (int)(L->lampX + (float)col * L->lampW), yy = (int)(L->lampY + (float)row * L->lampH);
        gdi_box(dc, x, yy, (int)L->lampW - 6, 24, RGB(28, 28, 30), RGB(16, 16, 16));
        gdi_text(dc, x + (int)(L->lampW - 6) / 2, yy + 32, s_lampName[i], RGB(225, 225, 225), 1);
    }
    /* JKV and info labels */
    SelectObject(dc, f11);
    gdi_text(dc, (int)L->jkvX + 6, (int)L->jkvY + 9, "JKV", RGB(200, 60, 40), 0);
    SelectObject(dc, f9);
    gdi_text(dc, (int)L->leverX + 4, 196 - 2, "LEVER", RGB(210, 210, 210), 1);
    gdi_text(dc, (int)L->locoX + 6, 196 - 2, "LOCO", RGB(210, 210, 210), 1);
    gdi_text(dc, (int)L->leverX - 10, (int)L->leverY0 + 2, "+", RGB(230, 230, 230), 1);
    gdi_text(dc, (int)L->leverX - 10, (int)(L->leverY0 + L->leverY1) / 2, "0", RGB(230, 230, 230), 1);
    gdi_text(dc, (int)L->leverX - 10, (int)L->leverY1 - 2, "-", RGB(230, 230, 230), 1);
    SelectObject(dc, f13b);
    canvas_font_free(f9);
    canvas_font_free(f11);
    canvas_font_free(f13b);
    canvas_end(&c, &img, 0);
    tiles_from_image(&s_bg, &img, 0);
    img_free(&img);
    return s_bg.n > 0;
}


/* ---------------------------------------------------------------- A1 art (data/art/panel.bmp, gauges.bmp, jkv.bmp, font.bmp) */
static Sheet s_shGauges, s_shJkv, s_shFont;
static Spr   s_spNeedleSpeedo, s_spNeedleWhite, s_spNeedleRed, s_spHub, s_spHubSmall, s_spLedR, s_spLedY, s_spLedG,
             s_spHandle, s_spSegT, s_spSegB, s_spLampOn[12];
/* T17: A4's Sm5 desk (panel_sm5.bmp + sm5.bmp); only one desk background is loaded at a time (s_bg) */
static Sheet s_shSm5;
static Spr   s_spSm5On[ART_LAMP_SM5_COUNT], s_spPointer, s_spFillT, s_spFillB;
/* T23: A7's Sm3 desk (panel_sm3.bmp + sm3.bmp) */
static Sheet s_shSm3;
static Spr   s_spSm3On[ART_LAMP_SM3_COUNT], s_spAjo, s_spRev, s_spKnob, s_spHubF, s_spNeedleF;
static int   s_desk = -1;                         /* DESK_SR2 / DESK_SM5 / DESK_SM3 in s_bg, -1 none */
static u32   s_infoTint = 0xFFFFB040;             /* T23: info text colour of the desk being drawn (Sm3: yellow) */
static float s_jkvTx, s_jkvTy;                    /* JKV dot-matrix origin of the desk being drawn */
static float s_infoX, s_infoY, s_infoR;           /* info text origin + right edge */

static void mk(Spr *sp, const Sheet *sh, const ArtRect *r) { spr_make(sp, sh, r->x, r->y, r->w, r->h); }
static void mkr(Spr *sp, const Sheet *sh, const ArtRect *r) { spr_make_rot(sp, sh, r->x, r->y, r->w, r->h); }

/* T17: load one desk background (+ the Sm5 sprite sheet); the other desk is freed first. Falls back to the Sr2 desk
   when the Sm5 art is missing. 0 = not even panel.bmp */
static int desk_load(int desk)
{
    Sheet bg;
    int i;
    tiles_free(&s_bg);
    sheet_free(&s_shSm5);
    sheet_free(&s_shSm3);
    s_desk = -1;
    memset(&bg, 0, sizeof(bg));
    if (desk == DESK_SM3) {                         /* T23 */
        if (!sheet_load_ui(&bg, "art\\panel_sm3.bmp", 0) || !sheet_load_ui(&s_shSm3, "art\\sm3.bmp", IMG_KEYED)) {
            log_printf(LOG_WARN, "panel: Sm3 desk art missing, using the Sm5 desk");
            sheet_free(&bg);
            sheet_free(&s_shSm3);
            desk = DESK_SM5;
        }
    }
    if (desk == DESK_SM5) {
        if (!sheet_load_ui(&bg, "art\\panel_sm5.bmp", 0) || !sheet_load_ui(&s_shSm5, "art\\sm5.bmp", IMG_KEYED)) {
            log_printf(LOG_WARN, "panel: Sm5 desk art missing, using the Sr2 desk");
            sheet_free(&bg);
            sheet_free(&s_shSm5);
            desk = DESK_SR2;
        }
    }
    if (desk == DESK_SR2 && !sheet_load_ui(&bg, "art\\panel.bmp", 0)) return 0;
    s_bg = bg.ts;                                   /* keep the tiles, drop the CPU image */
    memset(&bg.ts, 0, sizeof(bg.ts));
    sheet_free(&bg);
    if (desk == DESK_SM3) {
        for (i = 0; i < ART_LAMP_SM3_COUNT; i++) mk(&s_spSm3On[i], &s_shSm3, &ART_SM3_LAMP_ON[i]);
        mk(&s_spAjo, &s_shSm3, &ART_SM3_HANDLE_AJO);
        mk(&s_spRev, &s_shSm3, &ART_SM3_HANDLE);
        mk(&s_spKnob, &s_shSm3, &ART_SM3_KNOB);
        mk(&s_spHubF, &s_shSm3, &ART_SM3_HUB);
        mkr(&s_spNeedleF, &s_shSm3, &ART_SM3_NEEDLE_FORCE.r);
    }
    if (desk == DESK_SM5) {
        for (i = 0; i < ART_LAMP_SM5_COUNT; i++) mk(&s_spSm5On[i], &s_shSm5, &ART_SM5_LAMP_ON[i]);
        mk(&s_spPointer, &s_shSm5, &ART_SM5_POINTER);
        mk(&s_spFillT, &s_shSm5, &ART_SM5_FILL_TRACTION);
        mk(&s_spFillB, &s_shSm5, &ART_SM5_FILL_BRAKE);
    }
    s_desk = desk;
    log_printf(LOG_INFO, "panel: desk %s (x%d, %d tiles)", desk == DESK_SM3 ? "Sm3" : (desk == DESK_SM5 ? "Sm5" : "Sr2"), s_bg.k, s_bg.n);
    return 1;
}

static int a1_load(void)
{
    int i;
    if (!sheet_load_ui(&s_shGauges, "art\\gauges.bmp", IMG_KEYED) || !sheet_load_ui(&s_shJkv, "art\\jkv.bmp", IMG_KEYED)) {
        sheet_free(&s_shGauges); sheet_free(&s_shJkv);
        return 0;
    }
    if (!desk_load(DESK_SR2)) { sheet_free(&s_shGauges); sheet_free(&s_shJkv); return 0; }
    sheet_load_ui(&s_shFont, "art\\font.bmp", IMG_KEYED);
    mkr(&s_spNeedleSpeedo, &s_shGauges, &ART_GAUGES_SPEEDO_NEEDLE.r);
    mkr(&s_spNeedleWhite, &s_shGauges, &ART_GAUGES_NEEDLE_WHITE.r);
    mkr(&s_spNeedleRed, &s_shGauges, &ART_GAUGES_NEEDLE_RED.r);
    mk(&s_spHub, &s_shGauges, &ART_GAUGES_SPEEDO_HUB);
    mk(&s_spHubSmall, &s_shGauges, &ART_GAUGES_HUB_SMALL);
    mk(&s_spLedR, &s_shGauges, &ART_GAUGES_LED_RED);
    mk(&s_spLedY, &s_shGauges, &ART_GAUGES_LED_YELLOW);
    mk(&s_spLedG, &s_shGauges, &ART_GAUGES_LED_GREEN);
    mk(&s_spHandle, &s_shGauges, &ART_GAUGES_HANDLE);
    mk(&s_spSegT, &s_shGauges, &ART_GAUGES_SEG_TRACTION);
    mk(&s_spSegB, &s_shGauges, &ART_GAUGES_SEG_BRAKE);
    for (i = 0; i < 12; i++) mk(&s_spLampOn[i], &s_shGauges, &ART_GAUGES_LAMP_ON[i]);
    return 1;
}

static float dial_rad(const ArtDial *d, float v)
{
    float t = (v - d->v0) / (d->v1 - d->v0);
    t = E_CLAMP(t, 0.0f, 1.0f);
    return E_DEG2RAD(d->a0 + (d->a1 - d->a0) * t);
}

static void a1_needle(const ArtNeedle *n, const Spr *sp, const ArtDial *d, float v)
{
    spr_draw_rot(sp, (float)d->cx, ((float)d->cy + s_py), (float)n->px, (float)n->py, dial_rad(d, v), 0xFFFFFFFF);
}

static void a1_led(const Spr *sp, const ArtDial *d, float r, float v)
{
    float a = dial_rad(d, v);
    spr_draw_centered(sp, (float)d->cx + (float)sin(a) * r, ((float)d->cy + s_py) - (float)cos(a) * r, 0xFFFFFFFF);
}

/* right-aligned 7-segment number; cells left of the number stay blank (ghost segments are baked) */
static void a1_seg(const ArtRect *tbl, ArtPoint cell0, int ncells, int pitch, int value)
{
    char t[16];
    int n, i;
    e_snprintf(t, (int)sizeof(t), "%d", value);
    n = (int)strlen(t);
    if (n > ncells) { for (i = 0; i < ncells; i++) t[i] = '9'; t[ncells] = 0; n = ncells; }
    for (i = 0; i < n; i++) {
        int c = t[i] == '-' ? ART_SEG_MINUS : t[i] - '0';
        const ArtRect *r = &tbl[c];
        Spr sp;
        spr_make(&sp, &s_shJkv, r->x, r->y, r->w, r->h);
        spr_draw(&sp, (float)(cell0.x + (ncells - n + i) * pitch), ((float)cell0.y + s_py), 0xFFFFFFFF);
    }
}

static void a1_dots(int row, int col, const char *s, u32 argb)
{
    float x = s_jkvTx + (float)(col * ART_JKV_CELL_W), y = s_jkvTy + (float)(row * ART_JKV_CELL_H) + s_py;
    char up[16];
    int i;
    for (i = 0; s[i] && i < 15; i++) up[i] = (s[i] >= 'a' && s[i] <= 'z') ? (char)(s[i] - 32) : s[i];
    up[i] = 0;
    glyphs_draw(&s_shJkv, (const ArtGlyphT *)ART_JKV_DOT, x, y, argb, up);
}

static void a1_info(int line, const char *s, u32 argb, int right)
{
    float y = s_infoY + (float)(line * ART_INFO_LINE_PITCH) + s_py, x = s_infoX;
    if (s_shFont.ok) {
        if (right) x = s_infoR - (float)glyphs_width((const ArtGlyphT *)ART_FONT_UI_SMALL, s);
        glyphs_draw(&s_shFont, (const ArtGlyphT *)ART_FONT_UI_SMALL, x, y, argb, s);
    } else {
        ui_text(&g_fSmall, right ? s_infoR : x, y, argb, right ? 2 : 0, s);
    }
}

static const char *jkv_cause(int c);

/* T17: shared instrument parts of the Sr2 and Sm5 desks */
static void speedo_draw(const ArtDial *d, int rRed, int rYel, ArtPoint digi, const RtSimState *st)
{
    float v;
    if (st->jkv_on || st->jkv_permitted_kmh > 0.0f) {
        v = (float)(e_ftoi(st->jkv_permitted_kmh / (float)ART_SPEEDO_LED_STEP_KMH) * ART_SPEEDO_LED_STEP_KMH);
        a1_led(&s_spLedR, d, (float)rRed, v);
    }
    if (st->jkv_cause != RT_JKV_CAUSE_NONE) {
        v = (float)(e_ftoi(st->jkv_target_kmh / (float)ART_SPEEDO_LED_STEP_KMH) * ART_SPEEDO_LED_STEP_KMH);
        a1_led(&s_spLedY, d, (float)rYel, v);
    }
    a1_seg(ART_JKV_SEG_AMBER, digi, ART_SPEEDO_DIGI_CELLS, ART_SEG_PITCH, e_ftoi(st->speed_kmh));
    a1_needle(&ART_GAUGES_SPEEDO_NEEDLE, &s_spNeedleSpeedo, d, st->speed_kmh);
    spr_draw_centered(&s_spHub, (float)d->cx, (float)d->cy + s_py, 0xFFFFFFFF);
}

/* lamp states, index = ArtLampId (+ ART_LAMP_SM5_EP / _JKV, T23: + ART_LAMP_SM3_TILT / _TILT_FAULT) */
static void lamp_states(const RtSimState *st, int flash, int on[ART_LAMP_SM3_COUNT])
{
    on[ART_LAMP_PK] = !st->main_breaker;
    on[ART_LAMP_VIRR] = st->panto == RT_PANTO_UP || ((st->panto == RT_PANTO_RISING || st->panto == RT_PANTO_LOWERING) && flash);
    on[ART_LAMP_EROTUS] = !st->line_ok || st->in_neutral;
    on[ART_LAMP_HATA] = st->emergency;
    on[ART_LAMP_LUISTO] = st->slip;
    on[ART_LAMP_LIUKU] = st->slide;
    on[ART_LAMP_HIEKKA] = st->sanding;
    on[ART_LAMP_TURVA] = st->vigil_level >= 1 && (st->vigil_level == 1 || flash);
    on[ART_LAMP_OVET] = st->doors != RT_DOORS_CLOSED;
    on[ART_LAMP_OVI_V] = st->doors != RT_DOORS_CLOSED && st->door_side == 1;
    on[ART_LAMP_OVI_O] = st->doors != RT_DOORS_CLOSED && st->door_side == 2;
    on[ART_LAMP_LAHTO] = st->depart_ready && st->svc_active && st->speed_kmh < 1.0f;
    on[ART_LAMP_SM5_EP] = !st->emergency && st->bc_avg_bar > 0.15f;          /* EP friction brake working */
    on[ART_LAMP_SM5_JKV] = st->jkv_on && (st->jkv_level >= RT_JKV_SERVICE || (st->jkv_level >= RT_JKV_WARNING && flash));
    on[ART_LAMP_SM3_TILT] = st->tilt_train && st->tilt_on;                       /* KALL.: tilting speeds in use */
    on[ART_LAMP_SM3_TILT_FAULT] = st->tilt_train && !st->tilt_on;                /* K.VIKA: fault (or KR% 0) */
}

/* JKV unit: dot-matrix text (origin s_jkvTx/Ty) + red distance cells */
static void jkv_unit_draw(const RtSimState *st, int flash, ArtPoint segCell0)
{
    char t[32];
    if (!st->jkv_on) {
        a1_dots(0, 0, "EI JKV", 0xFFFFFFFF);
        e_snprintf(t, (int)sizeof(t), "MAX %d", e_ftoi(st->jkv_permitted_kmh));
        a1_dots(2, 0, t, 0xFFFFFFFF);
        return;
    }
    {
        static const char *const lv[5] = { "", "VAROITUS", "HALYTYS", "JARRU", "HATAJARR" };
        if (st->jkv_cause != RT_JKV_CAUSE_NONE) {
            a1_dots(0, 0, jkv_cause(st->jkv_cause), 0xFFFFFFFF);
            e_snprintf(t, (int)sizeof(t), "> %d", e_ftoi(st->jkv_target_kmh));
            a1_dots(1, 0, t, 0xFFFFFFFF);
            a1_seg(ART_JKV_SEG_RED, segCell0, ART_JKV_SEG_CELLS, ART_SEG_PITCH, (int)(st->jkv_target_dist_mm / 1000));
        }
        e_snprintf(t, (int)sizeof(t), "S %d", e_ftoi(st->jkv_permitted_kmh));
        a1_dots(3, 0, t, 0xFFFFFFFF);
        if (st->jkv_level > 0 && st->jkv_level <= 4 && (st->jkv_level >= 3 || flash)) a1_dots(4, 0, lv[st->jkv_level], 0xFFFFFFFF);
        if (st->jkv_beep == RT_JKV_BEEP_CONT || (st->jkv_beep == RT_JKV_BEEP_SHORT && flash)) a1_dots(5, 7, "*", 0xFFFFFFFF);
        if (game_jkv_waiting(st)) {                 /* T8: no balise info on the next signal yet ("odottaa baliisi") */
            a1_dots(2, 0, "ODOTTAA", 0xFFFFFFFF);
            a1_dots(5, 0, "BALIISI", 0xFFFFFFFF);
        }
    }
}

/* info lines shared by both desks: clock + delay, next stop, distance + side, arrival / departure (line base..) */
static int info_stop_lines(const Game *g, const RtSimState *st, int base, int scoreLine)
{
    char t[64];
    u32 am = s_infoTint;
    int d = e_ftoi(st->delay_s), ad = d < 0 ? -d : d, line = base;
    fmt_clock(t, (int)sizeof(t), (s32)st->clock_s);
    a1_info(line, t, am, 0);
    e_snprintf(t, (int)sizeof(t), "%c%d:%02d", d < 0 ? '-' : '+', ad / 60, ad % 60);
    a1_info(line, t, d > 30 ? 0xFFFF6040 : (d < -30 ? 0xFF60C0FF : am), 1);
    line++;
    if (st->next_stop_idx >= 0 || st->at_stop) {
        /* T17 + T19 (play-test 4): from the arrival until the train has left the platform (st.at_stop, also while
           pulling away when next_stop_idx is already the next stop) show that stop, "laiturilla" and "lahto" + its
           departure time; else the next stop, the distance and "tulo"; the destination has no departure: "tulo" */
        int here = st->at_stop != 0;
        int idx = here ? (int)st->at_stop_idx : st->next_stop_idx;
        int sd = idx < (int)g->svc.n_stop ? g->svc.stop[idx].side : RT_SIDE_NONE;
        s32 dep = idx < (int)g->svc.n_stop ? g->svc.stop[idx].dep : -1;
        const char *side = sd == RT_SIDE_LEFT ? "< vas" : (sd == RT_SIDE_RIGHT ? "oik >" : "");
        a1_info(line, game_stop_name(g, idx), am, 0);
        line++;
        if (here) e_snprintf(t, (int)sizeof(t), "laiturilla");
        else if (st->next_stop_dist_mm > 999000) e_snprintf(t, (int)sizeof(t), "%.1f km", (double)st->next_stop_dist_mm * 0.000001);
        else e_snprintf(t, (int)sizeof(t), "%d m", (int)(st->next_stop_dist_mm / 1000));
        a1_info(line, t, am, 0);
        a1_info(line, side, am, 1);
        line++;
        if (idx < (int)g->svc.n_stop) {
            s32 tt = (here && dep >= 0) ? dep : g->svc.stop[idx].arr;
            if (tt >= 0) {
                char c2[16];
                fmt_clock(c2, (int)sizeof(c2), tt);
                c2[5] = 0;
                e_snprintf(t, (int)sizeof(t), (here && dep >= 0) ? "l\xE4ht\xF6 %s" : "tulo %s", c2);
                a1_info(line, t, am, 0);
            }
        }
    } else line += 2;
    e_snprintf(t, (int)sizeof(t), "%d p", (int)st->score_total);
    a1_info(scoreLine, t, am, 1);
    return line + 1;
}

static void a1_draw(const Game *g, const RtSimState *st, float blink)
{
    int flash = ((int)(blink * 3.0f)) & 1, i, n;
    char t[64];
    float v, py = s_py;
    s_jkvTx = (float)ART_PANEL_JKV_TEXT.x; s_jkvTy = (float)ART_PANEL_JKV_TEXT.y;
    s_infoX = (float)ART_PANEL_INFO_TEXT.x; s_infoY = (float)ART_PANEL_INFO_TEXT.y;
    s_infoR = (float)(ART_PANEL_INFO.x + ART_PANEL_INFO.w - 4);
    s_infoTint = 0xFFFFB040;
    tiles_draw(&s_bg, 0.0f, py, 0xFFFFFFFF);
    /* speedometer: LEDs rounded to the printed sockets, needle, hub, digital speed */
    speedo_draw(&ART_DIAL_SPEEDO, ART_SPEEDO_LED_R_RED, ART_SPEEDO_LED_R_YELLOW, ART_PANEL_SPEEDO_DIGI_CELL0, st);
    /* MR (red) + BP (white); BC: train (white) + loco (red) */
    a1_needle(&ART_GAUGES_NEEDLE_RED, &s_spNeedleRed, &ART_DIAL_MRBP, st->mr_bar);
    a1_needle(&ART_GAUGES_NEEDLE_WHITE, &s_spNeedleWhite, &ART_DIAL_MRBP, st->bp_bar);
    spr_draw_centered(&s_spHubSmall, (float)ART_DIAL_MRBP.cx, (float)ART_DIAL_MRBP.cy + py, 0xFFFFFFFF);
    a1_needle(&ART_GAUGES_NEEDLE_RED, &s_spNeedleRed, &ART_DIAL_BC, st->bc_loco_bar);
    a1_needle(&ART_GAUGES_NEEDLE_WHITE, &s_spNeedleWhite, &ART_DIAL_BC, st->bc_train_bar);
    spr_draw_centered(&s_spHubSmall, (float)ART_DIAL_BC.cx, (float)ART_DIAL_BC.cy + py, 0xFFFFFFFF);
    /* force column */
    n = e_ftoi(st->force_kn / (float)ART_FORCE_KN_PER_SEG);
    for (i = 0; i < ART_FORCE_SEGS && i < n; i++) spr_draw(&s_spSegT, (float)ART_PANEL_FORCE_SEG_X, (float)ART_PANEL_FORCE_UP_Y[i] + py, 0xFFFFFFFF);
    for (i = 0; i < ART_FORCE_SEGS && i < -n; i++) spr_draw(&s_spSegB, (float)ART_PANEL_FORCE_SEG_X, (float)ART_PANEL_FORCE_DN_Y[i] + py, 0xFFFFFFFF);
    /* line voltage arc */
    for (v = 0.0f; v <= st->line_kv + 0.01f && v <= 30.0f; v += ART_VOLT_STEP_KV)
        a1_led(&s_spLedG, &ART_DIAL_VOLT, (float)ART_VOLT_R, v);
    /* lamps */
    {
        int on[ART_LAMP_SM3_COUNT];
        lamp_states(st, flash, on);
        for (i = 0; i < 12; i++)
            if (on[i]) spr_draw(&s_spLampOn[i], (float)ART_PANEL_LAMP_AT[i].x, (float)ART_PANEL_LAMP_AT[i].y + py, 0xFFFFFFFF);
    }
    /* lever handles: AJO (combined lever), JV (train brake valve), VJ (loco brake) */
    {
        float y, mid = (float)ART_LEVER_Y_MID, half = (float)(ART_LEVER_Y1 - ART_LEVER_Y0) * 0.5f;
        y = mid - g->ctl.lever * half;
        spr_draw_centered(&s_spHandle, (float)ART_PANEL_LEVER_X_AJO, y + py, 0xFFFFFFFF);
        if (g->ctl.brake_valve == RT_BV_SERVICE)
            y = (float)ART_PANEL_BV_NOTCH_Y[3] + g->ctl.brake_reduction_bar / 1.5f * (float)(ART_PANEL_BV_SERVICE_END_Y - ART_PANEL_BV_NOTCH_Y[3]);
        else
            y = (float)ART_PANEL_BV_NOTCH_Y[E_CLAMP(g->ctl.brake_valve, 0, 4)];
        spr_draw_centered(&s_spHandle, (float)ART_PANEL_LEVER_X_JV, y + py, g->ctl.brake_valve == RT_BV_EMERGENCY ? 0xFFFF6060 : 0xFFFFFFFF);
        y = (float)ART_LEVER_Y0 + g->ctl.loco_brake * (float)(ART_LEVER_Y1 - ART_LEVER_Y0);
        spr_draw_centered(&s_spHandle, (float)ART_PANEL_LEVER_X_VJ, y + py, 0xFFFFFFFF);
    }
    /* JKV unit: dot-matrix text + red distance */
    jkv_unit_draw(st, flash, ART_PANEL_JKV_SEG_CELL0);
    /* info display (amber) */
    {
        u32 am = 0xFFFFB040;
        if (st->svc_active) info_stop_lines(g, st, 0, 3);
        else {
            a1_info(0, "VAPAA AJO", am, 0);
            e_snprintf(t, (int)sizeof(t), "%.1f km", (double)st->s_front_mm * 0.000001);
            a1_info(1, t, am, 0);
        }
        {   /* T11 driving aid: the next restriction ("50 km/h 3.4 km") on the last line, reverser/time/AUTO right */
            GameAid a;
            if (g_aids && game_aid(g, &a) && a.next_dist_mm > 0) {
                if (a.next_dist_mm > 999000) e_snprintf(t, (int)sizeof(t), "%d km/h %.1f km", (int)a.next_kmh, (double)a.next_dist_mm * 0.000001);
                else e_snprintf(t, (int)sizeof(t), "%d km/h %d m", (int)a.next_kmh, (int)(a.next_dist_mm / 1000));
                a1_info(4, t, a.brake_now ? 0xFFFF6040 : am, 0);
                if (g->autopilot) a1_info(4, "AUTO", 0xFF80C0FF, 1);
                else if (g->accel > 1) { e_snprintf(t, (int)sizeof(t), "x%d", g->accel); a1_info(4, t, am, 1); }
                else if (st->reverser <= 0) a1_info(4, st->reverser < 0 ? "TAAKSE" : "N", am, 1);
            } else {
                e_snprintf(t, (int)sizeof(t), "%s  x%d", st->reverser > 0 ? "ETEEN" : (st->reverser < 0 ? "TAAKSE" : "N"), g->accel);
                a1_info(4, t, am, 0);
                if (g->autopilot) a1_info(4, "AUTO", 0xFF80C0FF, 1);
            }
        }
    }
}

/* T17: A4's Sm5 desk: JKV unit left, speedometer, BC + MR/BP gauges, kV and controller edgewise meters, lamp
   buttons, Stadler TFT with the traction / brake bar and the info panel (docs/FRONTEND.md T17) */
static void sm5_draw(const Game *g, const RtSimState *st, float blink)
{
    int flash = ((int)(blink * 3.0f)) & 1, i;
    char t[64];
    float py = s_py, y, p;
    u32 am = ART_SM5_INFO_TINT;
    s_jkvTx = (float)ART_PANEL_SM5_JKV_TEXT.x; s_jkvTy = (float)ART_PANEL_SM5_JKV_TEXT.y;
    s_infoX = (float)ART_PANEL_SM5_INFO_TEXT.x; s_infoY = (float)ART_PANEL_SM5_INFO_TEXT.y;
    s_infoR = (float)(ART_PANEL_SM5_INFO.x + ART_PANEL_SM5_INFO.w - 4);
    s_infoTint = am;
    tiles_draw(&s_bg, 0.0f, py, 0xFFFFFFFF);
    speedo_draw(&ART_DIAL_SPEEDO_SM5, ART_SPEEDO_SM5_LED_R_RED, ART_SPEEDO_SM5_LED_R_YELLOW, ART_PANEL_SM5_SPEEDO_DIGI_CELL0, st);
    /* BC (average cylinder pressure), MR (red) + BP (white) */
    a1_needle(&ART_GAUGES_NEEDLE_WHITE, &s_spNeedleWhite, &ART_DIAL_BC_SM5, st->bc_avg_bar);
    spr_draw_centered(&s_spHubSmall, (float)ART_DIAL_BC_SM5.cx, (float)ART_DIAL_BC_SM5.cy + py, 0xFFFFFFFF);
    a1_needle(&ART_GAUGES_NEEDLE_RED, &s_spNeedleRed, &ART_DIAL_MRBP_SM5, st->mr_bar);
    a1_needle(&ART_GAUGES_NEEDLE_WHITE, &s_spNeedleWhite, &ART_DIAL_MRBP_SM5, st->bp_bar);
    spr_draw_centered(&s_spHubSmall, (float)ART_DIAL_MRBP_SM5.cx, (float)ART_DIAL_MRBP_SM5.cy + py, 0xFFFFFFFF);
    /* edgewise meters: line voltage, controller position (-100..+100 %) */
    p = E_CLAMP(st->line_kv, 0.0f, ART_SM5_KV_MAX);
    y = (float)ART_SM5_KV_Y0 + p / ART_SM5_KV_MAX * (float)(ART_SM5_KV_Y1 - ART_SM5_KV_Y0);
    spr_draw_centered(&s_spPointer, (float)ART_PANEL_SM5_KV_X, y + py, 0xFFFFFFFF);
    p = st->emergency ? -1.0f : E_CLAMP(g->ctl.lever, -1.0f, 1.0f);
    y = (float)ART_SM5_LEVER_Y_ZERO - p * (float)(ART_SM5_LEVER_Y_ZERO - ART_SM5_LEVER_Y_P100);
    spr_draw_centered(&s_spPointer, (float)ART_PANEL_SM5_LEVER_X, y + py, 0xFFFFFFFF);
    /* TFT bar: + achieved traction (of the starting tractive effort), - blended brake demand */
    if (st->emergency) p = -1.0f;
    else if (st->te_kn > 0.5f) p = s_teMax > 1.0f ? st->te_kn / s_teMax : E_MAXF(g->ctl.lever, 0.0f);
    else p = -st->brake_demand;
    if (s_teMax <= 1.0f && !st->emergency && g->ctl.lever > 0.0f && st->te_kn <= 0.5f) p = g->ctl.lever;   /* demo desk */
    p = E_CLAMP(p, -1.0f, 1.0f);
    {
        float bx = (float)ART_PANEL_SM5_BAR.x, bw = (float)ART_PANEL_SM5_BAR.w, half = (float)ART_PANEL_SM5_BAR.h * 0.5f;
        float zero = (float)ART_PANEL_SM5_BAR_ZERO_Y + py;
        if (p > 0.005f) spr_draw_sized(&s_spFillT, bx, zero - p * half, bw, p * half, 0xFFFFFFFF);
        else if (p < -0.005f) spr_draw_sized(&s_spFillB, bx, zero, bw, -p * half, 0xFFFFFFFF);
    }
    /* lamps 0..13 */
    {
        int on[ART_LAMP_SM3_COUNT];
        lamp_states(st, flash, on);
        for (i = 0; i < ART_LAMP_SM5_COUNT; i++)
            if (on[i]) spr_draw(&s_spSm5On[i], (float)ART_PANEL_SM5_LAMP_AT[i].x, (float)ART_PANEL_SM5_LAMP_AT[i].y + py, 0xFFFFFFFF);
    }
    jkv_unit_draw(st, flash, ART_PANEL_SM5_JKV_SEG_CELL0);
    /* TFT info panel, 7 lines: clock/delay, stop, distance/side, time/score, stop mark, controller, aid */
    if (st->svc_active) {
        info_stop_lines(g, st, 0, 3);
        int mi = st->at_stop ? (int)st->at_stop_idx : st->next_stop_idx;
        if (mi >= 0 && mi < (int)g->svc.n_stop && g->n_units > 0 && g->svc.stop[mi].kind == RT_STOP_COMMERCIAL) {
            e_snprintf(t, (int)sizeof(t), "merkki %d yks", g->n_units);
            a1_info(4, t, am, 0);
        }
    } else {
        a1_info(0, "VAPAA AJO", am, 0);
        e_snprintf(t, (int)sizeof(t), "%.1f km", (double)st->s_front_mm * 0.000001);
        a1_info(1, t, am, 0);
    }
    if (st->emergency) a1_info(5, "H\xC4T\xC4JARRU", flash ? 0xFFFF6040 : am, 0);
    else if (st->holding) a1_info(5, "PID\xC4TYSJARRU", am, 0);
    else if (g->ctl.lever > 0.005f) { e_snprintf(t, (int)sizeof(t), "VETO %d %%", e_ftoi(g->ctl.lever * 100.0f)); a1_info(5, t, am, 0); }
    else if (st->brake_demand > 0.005f) { e_snprintf(t, (int)sizeof(t), "JARRU %d %%", e_ftoi(st->brake_demand * 100.0f)); a1_info(5, t, am, 0); }
    else a1_info(5, "0", am, 0);
    if (g->autopilot) a1_info(5, "AUTO", 0xFF80C0FF, 1);
    else if (g->accel > 1) { e_snprintf(t, (int)sizeof(t), "x%d", g->accel); a1_info(5, t, am, 1); }
    else if (st->reverser <= 0) a1_info(5, st->reverser < 0 ? "TAAKSE" : "N", am, 1);
    {
        GameAid a;
        if (g_aids && game_aid(g, &a) && a.next_dist_mm > 0) {
            if (a.next_dist_mm > 999000) e_snprintf(t, (int)sizeof(t), "%d km/h %.1f km", (int)a.next_kmh, (double)a.next_dist_mm * 0.000001);
            else e_snprintf(t, (int)sizeof(t), "%d km/h %d m", (int)a.next_kmh, (int)(a.next_dist_mm / 1000));
            a1_info(6, t, a.brake_now ? 0xFFFF6040 : am, 0);
        } else if (st->svc_active) {
            const RtScoreState *sc = g->sim ? rt_score_state(g->sim) : NULL;
            if (sc) { e_snprintf(t, (int)sizeof(t), "%.1f kWh", (double)sc->energy_used_kwh); a1_info(6, t, am, 0); }
        }
    }
}

/* T23: A7's Sm3 Pendolino desk: JKV unit left, Parizzi info screen (5 yellow lines), lever deck (reverser, power lever),
   kN + kV dials, door lamps V A L O, speedometer, MR/BP + BC gauges, lamp grid incl. KALL. / K.VIKA, brake valve knob */
static void sm3_draw(const Game *g, const RtSimState *st, float blink)
{
    int flash = ((int)(blink * 3.0f)) & 1, i;
    char t[64];
    float py = s_py, x, y, p;
    u32 am = ART_SM3_INFO_TINT;
    s_jkvTx = (float)ART_PANEL_SM3_JKV_TEXT.x; s_jkvTy = (float)ART_PANEL_SM3_JKV_TEXT.y;
    s_infoX = (float)ART_PANEL_SM3_INFO_TEXT.x; s_infoY = (float)ART_PANEL_SM3_INFO_TEXT.y;
    s_infoR = (float)(ART_PANEL_SM3_INFO.x + ART_PANEL_SM3_INFO.w - 4);
    s_infoTint = am;
    tiles_draw(&s_bg, 0.0f, py, 0xFFFFFFFF);
    speedo_draw(&ART_DIAL_SPEEDO_SM3, ART_SPEEDO_SM3_LED_R_RED, ART_SPEEDO_SM3_LED_R_YELLOW, ART_PANEL_SM3_SPEEDO_DIGI_CELL0, st);
    /* kN dial: + traction (right), - electric brake (left): the force indicator te - eb of the unit(s) */
    a1_needle(&ART_SM3_NEEDLE_FORCE, &s_spNeedleF, &ART_DIAL_FORCE_SM3, st->force_kn);
    spr_draw_centered(&s_spHubF, (float)ART_DIAL_FORCE_SM3.cx, (float)ART_DIAL_FORCE_SM3.cy + py, 0xFFFFFFFF);
    /* kV dial 15-35 (0 kV pins the needle at the 15 stop) */
    a1_needle(&ART_GAUGES_NEEDLE_WHITE, &s_spNeedleWhite, &ART_DIAL_KV_SM3, st->line_kv);
    spr_draw_centered(&s_spHubSmall, (float)ART_DIAL_KV_SM3.cx, (float)ART_DIAL_KV_SM3.cy + py, 0xFFFFFFFF);
    /* MR (red) + BP (white); BC (average cylinder pressure, orange face) */
    a1_needle(&ART_GAUGES_NEEDLE_RED, &s_spNeedleRed, &ART_DIAL_MRBP_SM3, st->mr_bar);
    a1_needle(&ART_GAUGES_NEEDLE_WHITE, &s_spNeedleWhite, &ART_DIAL_MRBP_SM3, st->bp_bar);
    spr_draw_centered(&s_spHubSmall, (float)ART_DIAL_MRBP_SM3.cx, (float)ART_DIAL_MRBP_SM3.cy + py, 0xFFFFFFFF);
    a1_needle(&ART_GAUGES_NEEDLE_WHITE, &s_spNeedleWhite, &ART_DIAL_BC_SM3, st->bc_avg_bar);
    spr_draw_centered(&s_spHubSmall, (float)ART_DIAL_BC_SM3.cx, (float)ART_DIAL_BC_SM3.cy + py, 0xFFFFFFFF);
    /* lamps 0..15 */
    {
        int on[ART_LAMP_SM3_COUNT];
        lamp_states(st, flash, on);
        for (i = 0; i < ART_LAMP_SM3_COUNT; i++)
            if (on[i]) spr_draw(&s_spSm3On[i], (float)ART_PANEL_SM3_LAMP_AT[i].x, (float)ART_PANEL_SM3_LAMP_AT[i].y + py, 0xFFFFFFFF);
    }
    /* lever deck: reverser (SUUNTA) and the power lever (AJO, traction handle 0..+1 = the VETO half) */
    y = (float)(st->reverser > 0 ? ART_SM3_SUUNTA_Y_E : (st->reverser < 0 ? ART_SM3_SUUNTA_Y_T : ART_SM3_SUUNTA_Y_0));
    spr_draw_centered(&s_spRev, (float)ART_PANEL_SM3_LEVER_X_SUUNTA, y + py, 0xFFFFFFFF);
    p = E_CLAMP(g->ctl.lever, 0.0f, 1.0f);
    y = (float)ART_SM3_AJO_Y_ZERO - p * (float)(ART_SM3_AJO_Y_ZERO - ART_SM3_AJO_Y_P100);
    spr_draw_centered(&s_spAjo, (float)ART_PANEL_SM3_LEVER_X_AJO, y + py, 0xFFFFFFFF);
    /* automatic brake valve knob: 0 released .. 1 full service (T), emergency H */
    p = E_CLAMP(g->ctl.brake_handle, 0.0f, 1.0f);
    x = (float)ART_SM3_BRAKE_X0 + p * (float)(ART_SM3_BRAKE_X_FULL - ART_SM3_BRAKE_X0);
    if (g->ctl.brake_valve == RT_BV_EMERGENCY) x = (float)ART_SM3_BRAKE_X_EMERG;
    spr_draw_centered(&s_spKnob, x, (float)ART_PANEL_SM3_BRAKE_Y + py, 0xFFFFFFFF);
    jkv_unit_draw(st, flash, ART_PANEL_SM3_JKV_SEG_CELL0);
    /* Parizzi screen, 5 lines: clock/delay, stop, distance/side, time/score, handles or the next restriction */
    if (st->svc_active) info_stop_lines(g, st, 0, 3);
    else {
        a1_info(0, "VAPAA AJO", am, 0);
        e_snprintf(t, (int)sizeof(t), "%.1f km", (double)st->s_front_mm * 0.000001);
        a1_info(1, t, am, 0);
        if (st->tilt_train) a1_info(2, st->tilt_on ? "KALLISTUS" : "EI KALL.", am, 0);
    }
    {
        GameAid a;
        int shown = 0;
        if (st->emergency) { a1_info(4, "H\xC4T\xC4JARRU", flash ? 0xFFFF6040 : am, 0); shown = 1; }
        else if (st->brake_demand > 0.005f && g->ctl.brake_handle > 0.005f) {
            e_snprintf(t, (int)sizeof(t), "JARRU %d/%d", e_ftoi(g->ctl.brake_handle * (float)RT_DUAL_BRAKE_STEPS), RT_DUAL_BRAKE_STEPS);
            a1_info(4, t, am, 0);
            shown = 1;
        } else if (st->holding && st->speed_kmh < 1.0f) { a1_info(4, "PID\xC4TYSJARRU", am, 0); shown = 1; }
        if (!shown && g_aids && game_aid(g, &a) && a.next_dist_mm > 0) {
            if (a.next_dist_mm > 999000) e_snprintf(t, (int)sizeof(t), "%d km/h %.1f km", (int)a.next_kmh, (double)a.next_dist_mm * 0.000001);
            else e_snprintf(t, (int)sizeof(t), "%d km/h %d m", (int)a.next_kmh, (int)(a.next_dist_mm / 1000));
            a1_info(4, t, a.brake_now ? 0xFFFF6040 : am, 0);
            shown = 1;
        }
        if (!shown && g->ctl.lever > 0.005f) {
            e_snprintf(t, (int)sizeof(t), "VETO %d/%d", e_ftoi(g->ctl.lever * (float)RT_DUAL_TRAC_NOTCHES), RT_DUAL_TRAC_NOTCHES);
            a1_info(4, t, am, 0);
        }
        if (g->autopilot) a1_info(4, "AUTO", 0xFF80C0FF, 1);
        else if (g->accel > 1) { e_snprintf(t, (int)sizeof(t), "x%d", g->accel); a1_info(4, t, am, 1); }
        else if (st->reverser <= 0) a1_info(4, st->reverser < 0 ? "TAAKSE" : "N", am, 1);
    }
}

int panel_init(void)
{
    layout_defaults(&s_L);
    s_a1 = a1_load();
    if (s_a1) {
        log_printf(LOG_INFO, "panel: A1 art (panel/gauges/jkv/font=%d) scale x%d/x%d/x%d/x%d ui_k=%.3f", s_shFont.ok, s_bg.k,
                   s_shGauges.k, s_shJkv.k, s_shFont.k, (double)g_uiK);
        return 1;
    }
    if (!make_placeholder_bg()) { log_printf(LOG_WARN, "panel: background failed"); return 0; }
    log_printf(LOG_INFO, "panel: placeholder background tiles=%d", s_bg.n);
    return 1;
}

void panel_free(void)
{
    tiles_free(&s_bg);
    sheet_free(&s_shSm5);
    sheet_free(&s_shSm3);
    s_desk = -1;
    sheet_free(&s_shGauges);
    sheet_free(&s_shJkv);
    sheet_free(&s_shFont);
    s_a1 = 0;                                       /* T17: no desk reloads after this (help_close at shutdown) */
}
int  panel_using_a1_art(void) { return s_a1; }

/* T17 */
int panel_set_desk(int desk)
{
    if (!s_a1) return DESK_SR2;                     /* GDI placeholder desk only */
    if (desk != DESK_SM5 && desk != DESK_SM3) desk = DESK_SR2;
    if (desk == s_desk) return s_desk;
    if (!desk_load(desk)) { s_a1 = 0; make_placeholder_bg(); return DESK_SR2; }
    return s_desk;
}

int panel_desk(void) { return (s_desk == DESK_SM5 || s_desk == DESK_SM3) ? s_desk : DESK_SR2; }

/* ---------------------------------------------------------------- dynamic parts */
static void needle(const Gauge *g, float v, float len, float w, u32 col)
{
    float a = g_ang(g, v), cx = g->cx, cy = g->cy + s_py;
    ui_line(cx - (float)sin(a) * 8.0f, cy + (float)cos(a) * 8.0f, cx + (float)sin(a) * len, cy - (float)cos(a) * len, w, col);
}

static void lamp(int i, int on, u32 col)
{
    int c = i % 3, r = i / 3;
    float x = s_L.lampX + (float)c * s_L.lampW + 3.0f, y = s_L.lampY + (float)r * s_L.lampH + 3.0f + s_py;
    if (on) ui_rect(x, y, s_L.lampW - 12.0f, 18.0f, col);
}

static const char *jkv_cause(int c)
{
    switch (c) {
    case RT_JKV_CAUSE_OPASTIN: return "OPASTIN";
    case RT_JKV_CAUSE_SEIS: return "SEIS";
    case RT_JKV_CAUSE_VAIHDE: return "VAIHDE";
    case RT_JKV_CAUSE_NOPRAJ: return "NOP.RAJ.";
    case RT_JKV_CAUSE_VARATTU: return "VARATTU";
    }
    return "";
}

static void ph_draw(const Game *g, const RtSimState *st, float blink);

void panel_draw(const Game *g, float blink)
{
    if (!g->sim) return;
    ui_begin(SCR_W, SCR_H);
    s_py = (float)PANEL_Y;
    s_teMax = g->te_max_kn;
    if (s_a1 && s_desk == DESK_SM3) sm3_draw(g, sim_state(g->sim), blink);
    else if (s_a1 && s_desk == DESK_SM5) sm5_draw(g, sim_state(g->sim), blink);
    else if (s_a1) a1_draw(g, sim_state(g->sim), blink);
    else ph_draw(g, sim_state(g->sim), blink);
    ui_end();
}

void panel_draw_demo(const Game *g, const RtSimState *st, float x, float y, float scale, float blink,
                     float cx, float cy, float cw, float ch)
{
    float ox, oy;
    ui_begin(SCR_W, SCR_H);
    ox = ui_px_x(x);
    oy = ui_px_y(y);
    ui_transform(ox, oy, ui_scale() * scale);
    if (cw > 0.0f && ch > 0.0f) ui_clip(cx, cy, cw, ch);
    s_py = 0.0f;
    s_teMax = g->te_max_kn;
    if (s_a1 && s_desk == DESK_SM3) sm3_draw(g, st, blink);
    else if (s_a1 && s_desk == DESK_SM5) sm5_draw(g, st, blink);
    else if (s_a1) a1_draw(g, st, blink);
    else ph_draw(g, st, blink);
    ui_end();
    s_py = (float)PANEL_Y;
}

static void ph_draw(const Game *g, const RtSimState *st, float blink)
{
    const Layout *L = &s_L;
    char t[64];
    float py = s_py, f, y, bh;
    int flash = ((int)(blink * 3.0f)) & 1, i;
    tiles_draw(&s_bg, 0.0f, py, 0xFFFFFFFF);

    /* speedometer: JKV LEDs (red = permitted, yellow = target), needle, digital speed */
    {
        const Gauge *G = &L->speedo;
        float cy = G->cy + py;
        if (st->jkv_on || st->jkv_permitted_kmh > 0.0f)
            ui_ring_dot(G->cx, cy, G->r - 27.0f, g_ang(G, st->jkv_permitted_kmh), 5.0f, 0xFFFF2020);
        if (st->jkv_cause != RT_JKV_CAUSE_NONE)
            ui_ring_dot(G->cx, cy, G->r - 37.0f, g_ang(G, st->jkv_target_kmh), 5.0f, 0xFFFFD020);
        ui_rect(G->cx - 26.0f, cy + 24.0f, 52.0f, 20.0f, 0xFF101010);
        e_snprintf(t, (int)sizeof(t), "%d", e_ftoi(st->speed_kmh));
        ui_text(&g_fDigit, G->cx + 22.0f, cy + 25.0f, 0xFFFFE0A0, 2, t);
        needle(G, st->speed_kmh, G->r - 12.0f, 3.0f, 0xFFF4F4F4);
        ui_disc(G->cx, cy, 7.0f, 0xFF303030);
    }
    /* MR (red) + BP (white); BC loco (white) + train (yellow) */
    needle(&L->mrbp, st->mr_bar, L->mrbp.r - 8.0f, 2.0f, 0xFFFF4030);
    needle(&L->mrbp, st->bp_bar, L->mrbp.r - 8.0f, 2.0f, 0xFFF0F0F0);
    ui_disc(L->mrbp.cx, L->mrbp.cy + py, 4.0f, 0xFF404040);
    needle(&L->bc, st->bc_train_bar, L->bc.r - 8.0f, 2.0f, 0xFFFFD040);
    needle(&L->bc, st->bc_loco_bar, L->bc.r - 8.0f, 2.0f, 0xFFF0F0F0);
    ui_disc(L->bc.cx, L->bc.cy + py, 4.0f, 0xFF404040);
    /* force bar: centre = 0, up traction / down braking, +-300 kN */
    bh = L->forceY1 - L->forceY0;
    y = (L->forceY0 + L->forceY1) * 0.5f + py;
    f = E_CLAMP(st->force_kn / 300.0f, -1.0f, 1.0f) * bh * 0.5f;
    ui_rect(L->forceX, y - 1.0f, 16.0f, 2.0f, 0xFF606060);
    if (f > 0.5f) ui_rect(L->forceX + 2.0f, y - f, 12.0f, f, 0xFFB0F040);
    else if (f < -0.5f) ui_rect(L->forceX + 2.0f, y, 12.0f, -f, 0xFFFFA030);
    /* line voltage 0..30 kV */
    f = E_CLAMP(st->line_kv / 30.0f, 0.0f, 1.0f) * bh;
    ui_rect(L->voltX + 2.0f, L->forceY1 + py - f, 12.0f, f, 0xFF40E060);
    ui_rect(L->voltX, L->forceY1 + py - bh * 25.0f / 30.0f, 16.0f, 1.0f, 0xFFFFFFFF);
    e_snprintf(t, (int)sizeof(t), "%d", e_ftoi(st->force_kn));
    ui_text(&g_fSmall, L->forceX + 8.0f, L->forceY1 + py - 12.0f, 0xFFFFFFFF, 1, t);

    /* lamps */
    lamp(0, st->slip, 0xFFFFA020);
    lamp(1, st->slide, 0xFFFFA020);
    lamp(2, !st->main_breaker, 0xFFFF3020);
    lamp(3, st->panto == RT_PANTO_UP || ((st->panto == RT_PANTO_RISING || st->panto == RT_PANTO_LOWERING) && flash), 0xFF40E040);
    lamp(4, st->line_ok, 0xFF40E040);
    lamp(5, st->doors != RT_DOORS_CLOSED, 0xFFFFA020);
    lamp(6, st->depart_ready && st->svc_active && st->speed_kmh < 1.0f, 0xFF40E040);
    lamp(7, st->vigil_level >= 1 && (st->vigil_level == 1 || flash), st->vigil_level >= 2 ? 0xFFFF3020 : 0xFFFFA020);
    lamp(8, st->sanding, 0xFFFFA020);
    lamp(9, st->compressor, 0xFF40E040);
    lamp(10, st->emergency, 0xFFFF3020);
    lamp(11, st->bc_train_bar > 0.3f || st->bc_loco_bar > 0.3f, 0xFFFFA020);

    /* JKV panel */
    {
        float x = L->jkvX + 8.0f, y0 = L->jkvY + py;
        static const char *const lv[5] = { "", "VAROITUS", "HALYTYS", "JARRUTUS", "HATAJARRU" };
        if (!st->jkv_on) {
            ui_text(&g_fMed, x, y0 + 30.0f, 0xFFFF4020, 0, "EI JKV");
            e_snprintf(t, (int)sizeof(t), "max %d", e_ftoi(st->jkv_permitted_kmh));
            ui_text(&g_fMed, x, y0 + 54.0f, 0xFFFF4020, 0, t);
        } else {
            if (st->jkv_level > 0 && st->jkv_level <= 4 && (st->jkv_level >= 3 || flash))
                ui_text(&g_fSmall, L->jkvX + L->jkvW - 6.0f, y0 + 4.0f, 0xFFFF3020, 2, lv[st->jkv_level]);
            if (st->jkv_cause != RT_JKV_CAUSE_NONE) {
                ui_text(&g_fBig, x, y0 + 24.0f, 0xFFFFD020, 0, jkv_cause(st->jkv_cause));
                e_snprintf(t, (int)sizeof(t), "%d m", (int)(st->jkv_target_dist_mm / 1000));
                ui_text(&g_fDigit, x, y0 + 58.0f, 0xFFFF3020, 0, t);
                e_snprintf(t, (int)sizeof(t), "-> %d", e_ftoi(st->jkv_target_kmh));
                ui_text(&g_fMed, x, y0 + 86.0f, 0xFFFFD020, 0, t);
            }
            e_snprintf(t, (int)sizeof(t), "SALL %d", e_ftoi(st->jkv_permitted_kmh));
            ui_text(&g_fMed, x, y0 + 112.0f, 0xFFFF3020, 0, t);
            if (st->jkv_beep == RT_JKV_BEEP_CONT || (st->jkv_beep == RT_JKV_BEEP_SHORT && flash))
                ui_rect(L->jkvX + L->jkvW - 22.0f, y0 + L->jkvH - 24.0f, 14.0f, 14.0f, 0xFFFF3020);
            if (game_jkv_waiting(st))               /* T8 */
                ui_text(&g_fSmall, x, y0 + 130.0f, 0xFFFFB040, 0, "odottaa baliisitietoa");
        }
        /* next signal as the driver sees it (not JKV data) */
        if (st->sig_next_obj >= 0 && st->sig_next_dist_mm < 3000000) {
            const char *asp = st->sig_next_aspect == RT_ASPECT_SEIS ? "Seis" : (st->sig_next_aspect == RT_ASPECT_AJA35 ? "Aja 35" : "Aja");
            u32 ac = st->sig_next_aspect == RT_ASPECT_SEIS ? 0xFFFF6050 : (st->sig_next_aspect == RT_ASPECT_AJA35 ? 0xFFFFD040 : 0xFF60FF80);
            e_snprintf(t, (int)sizeof(t), "sig %s %d m", asp, (int)(st->sig_next_dist_mm / 1000));
            ui_text(&g_fSmall, x, y0 + L->jkvH - 40.0f, ac, 0, t);
        }
        e_snprintf(t, (int)sizeof(t), "limit %d", (int)st->limit_kmh);
        ui_text(&g_fSmall, x, y0 + L->jkvH - 22.0f, 0xFFB0B0B0, 0, t);
    }

    /* info display: clock, delay, next stop */
    {
        float x = L->infoX + 6.0f, y0 = L->infoY + py;
        if (st->svc_active) {
            fmt_clock(t, (int)sizeof(t), (s32)st->clock_s);
            ui_text(&g_fMed, x, y0 + 2.0f, 0xFFFFB040, 0, t);
            {
                int d = e_ftoi(st->delay_s), ad = d < 0 ? -d : d;
                e_snprintf(t, (int)sizeof(t), "%c%d:%02d", d < 0 ? '-' : '+', ad / 60, ad % 60);
                ui_text(&g_fMed, L->infoX + L->infoW - 6.0f, y0 + 2.0f, d > 30 ? 0xFFFF6040 : (d < -30 ? 0xFF60C0FF : 0xFF60FF60), 2, t);
            }
            if (st->next_stop_idx >= 0) {
                const char *side = st->next_stop_side == RT_SIDE_LEFT ? "<L" : (st->next_stop_side == RT_SIDE_RIGHT ? "R>" : "");
                char nm[48];
                e_strlcpy(nm, game_stop_name(g, st->next_stop_idx), (int)sizeof(nm));
                ui_text(&g_fMed, x, y0 + 22.0f, 0xFFFFB040, 0, nm);
                if (st->next_stop_dist_mm > 999000)
                    e_snprintf(t, (int)sizeof(t), "%.1f km  %s", (double)st->next_stop_dist_mm * 0.000001, side);
                else
                    e_snprintf(t, (int)sizeof(t), "%d m  %s", (int)(st->next_stop_dist_mm / 1000), side);
                ui_text(&g_fMed, x, y0 + 42.0f, 0xFFFFB040, 0, t);
                if (st->next_stop_idx < (int)g->svc.n_stop && g->svc.stop[st->next_stop_idx].arr >= 0) {
                    fmt_clock(t, (int)sizeof(t), g->svc.stop[st->next_stop_idx].arr);
                    t[5] = 0;
                    ui_text(&g_fMed, L->infoX + L->infoW - 6.0f, y0 + 42.0f, 0xFFB08030, 2, t);
                }
            }
        } else {
            ui_text(&g_fMed, x, y0 + 2.0f, 0xFFFFB040, 0, "FREE RUN");
        }
        {
            GameAid a;
            if (g_aids && game_aid(g, &a) && a.next_dist_mm > 0) {     /* T11 driving aid */
                if (a.next_dist_mm > 999000) e_snprintf(t, (int)sizeof(t), "%d km/h in %.1f km", (int)a.next_kmh, (double)a.next_dist_mm * 0.000001);
                else e_snprintf(t, (int)sizeof(t), "%d km/h in %d m", (int)a.next_kmh, (int)(a.next_dist_mm / 1000));
                ui_text(&g_fSmall, x, y0 + 66.0f, a.brake_now ? 0xFFFF6040 : 0xFFFFB040, 0, t);
            } else {
                e_snprintf(t, (int)sizeof(t), "%s  x%d%s", st->reverser > 0 ? "F" : (st->reverser < 0 ? "R" : "N"), g->accel,
                           g->autopilot ? "  AUTO" : "");
                ui_text(&g_fSmall, x, y0 + 66.0f, g->autopilot ? 0xFF80C0FF : 0xFFC0C0C0, 0, t);
            }
        }
        e_snprintf(t, (int)sizeof(t), "%d pts", (int)st->score_total);
        if (st->svc_active) ui_text(&g_fSmall, L->infoX + L->infoW - 6.0f, y0 + 66.0f, 0xFFC0C0C0, 2, t);
    }

    /* controls: lever, brake valve, loco brake */
    {
        float lv = g->ctl.lever, mid = (L->leverY0 + L->leverY1) * 0.5f + py, hy;
        float sy;
        int pos = g->drv.valve;
        ui_rect(L->leverX, L->leverY0 + py, 8.0f, L->leverY1 - L->leverY0, 0xFF101010);
        ui_rect(L->leverX - 3.0f, mid, 14.0f, 1.0f, 0xFFB0B0B0);
        hy = mid - lv * (L->leverY1 - L->leverY0) * 0.5f;
        ui_rect(L->leverX - 6.0f, hy - 4.0f, 20.0f, 8.0f, lv > 0.01f ? 0xFFB0F040 : (lv < -0.01f ? 0xFFFFA030 : 0xFFE0E0E0));
        if (g->autopilot) {                         /* show the autopilot's valve as the nearest position */
            if (g->ctl.brake_valve == RT_BV_RELEASE) pos = BV_POS_RELEASE;
            else if (g->ctl.brake_valve == RT_BV_RUNNING) pos = BV_POS_RUNNING;
            else if (g->ctl.brake_valve == RT_BV_LAP) pos = BV_POS_LAP;
            else if (g->ctl.brake_valve == RT_BV_EMERGENCY) pos = BV_POS_EMERG;
            else {
                pos = BV_POS_SRV1;
                for (i = BV_POS_SRV1; i <= BV_POS_SRV_LAST; i++)
                    if (g->ctl.brake_reduction_bar >= valve_reduction(i) - 0.1f) pos = i;
            }
        }
        sy = L->valveY + py;
        for (i = 0; i < BV_POS_COUNT; i++) {
            u32 col = i == pos ? (i == BV_POS_EMERG ? 0xFFFF4030 : 0xFFFFFFFF) : 0xFF8090A0;
            if (i == pos) ui_rect(L->valveX - 4.0f, sy + (float)i * 9.4f, 3.0f, 9.0f, 0xFFFFFFFF);
            ui_text(&g_fSmall, L->valveX, sy + (float)i * 9.4f - 1.0f, col, 0, valve_name(i));
        }
        if (g->ctl.brake_valve == RT_BV_SERVICE && g->autopilot) {
            e_snprintf(t, (int)sizeof(t), "%.1f", (double)g->ctl.brake_reduction_bar);
            ui_text(&g_fSmall, L->valveX + 62.0f, sy + (float)pos * 9.4f - 1.0f, 0xFFFFFFFF, 0, t);
        }
        ui_rect(L->locoX, L->leverY0 + py, 10.0f, L->leverY1 - L->leverY0, 0xFF101010);
        f = g->ctl.loco_brake * (L->leverY1 - L->leverY0);
        if (f > 0.5f) ui_rect(L->locoX + 1.0f, L->leverY0 + py, 8.0f, f, 0xFFFFA030);
    }
}
