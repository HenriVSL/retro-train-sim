/* art.cpp - see art.h. Windows (GDI canvas). Owner: T6. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "art.h"
#include "e_file.h"

static RTex s_disc, s_glow;
int g_art2x;                                 /* T10: use data/art/x2 sheets (main.cpp decides: art_choose_scale) */
enum { ART_MAX_OWN = 32 };
static RTex s_own[ART_MAX_OWN];              /* T10: textures made by spr_make_rot */
static int  s_nown;

/* ---------------------------------------------------------------- tiles */
static int pow2_ge(int v) { int p = 1; while (p < v) p <<= 1; return p; }

int tiles_from_image(TileSet *ts, const EImage *img, int rtFlags)
{
    int x, y, row;
    memset(ts, 0, sizeof(*ts));
    if (!img || !img->pix[0]) return 0;
    ts->w = img->w;
    ts->h = img->h;
    ts->k = 1;
    for (y = 0; y < img->h; y += 256) {
        for (x = 0; x < img->w; x += 256) {
            ArtTile *t;
            EImage sub;
            int w = img->w - x < 256 ? img->w - x : 256, h = img->h - y < 256 ? img->h - y : 256;
            if (ts->n >= ART_MAX_TILES) return ts->n;
            t = &ts->t[ts->n];
            t->x = x; t->y = y; t->w = w; t->h = h;
            t->tw = pow2_ge(w); t->th = pow2_ge(h);
            if (t->tw < 8) t->tw = 8;
            if (t->th < 8) t->th = 8;
            if (!img_alloc(&sub, t->tw, t->th, img->flags)) return ts->n;
            for (row = 0; row < h; row++)
                memcpy(sub.pix[0] + row * t->tw, img->pix[0] + (y + row) * img->w + x, (size_t)w * 4);
            /* T10: replicate the last column/row into the padding so bilinear filtering (scaled UI) has no dark seam */
            if (w < t->tw) for (row = 0; row < h; row++) sub.pix[0][row * t->tw + w] = sub.pix[0][row * t->tw + w - 1];
            if (h < t->th) memcpy(sub.pix[0] + h * t->tw, sub.pix[0] + (h - 1) * t->tw, (size_t)t->tw * 4);
            if (img->flags & (IMG_KEYED | IMG_ALPHA)) img_bleed(&sub);
            if (rtFlags & TILE_MIPS) {
                img_gen_mips(&sub);
                t->tex = r_tex_create(&sub, RT_CLAMP);
            } else {
                t->tex = r_tex_create(&sub, rtFlags | RT_CLAMP | RT_NOMIP);
            }
            img_free(&sub);
            ts->n++;
        }
    }
    return ts->n;
}

void tiles_free(TileSet *ts)
{
    int i;
    for (i = 0; i < ts->n; i++) if (ts->t[i].tex) r_tex_free(ts->t[i].tex);
    memset(ts, 0, sizeof(*ts));
}

void tiles_draw_rect(const TileSet *ts, int sx, int sy, int sw, int sh, float dx, float dy, float dw, float dh, u32 argb)
{
    int i;
    float kx, ky;
    if (!ts || sw <= 0 || sh <= 0) return;
    kx = dw / (float)sw;
    ky = dh / (float)sh;
    for (i = 0; i < ts->n; i++) {
        const ArtTile *t = &ts->t[i];
        int x0 = sx > t->x ? sx : t->x, y0 = sy > t->y ? sy : t->y;
        int x1 = sx + sw < t->x + t->w ? sx + sw : t->x + t->w, y1 = sy + sh < t->y + t->h ? sy + sh : t->y + t->h;
        if (x1 <= x0 || y1 <= y0 || !t->tex) continue;
        ui_image(t->tex, dx + (float)(x0 - sx) * kx, dy + (float)(y0 - sy) * ky, (float)(x1 - x0) * kx,
                 (float)(y1 - y0) * ky, (float)(x0 - t->x) / (float)t->tw, (float)(y0 - t->y) / (float)t->th,
                 (float)(x1 - t->x) / (float)t->tw, (float)(y1 - t->y) / (float)t->th, argb);
    }
}

void tiles_draw(const TileSet *ts, float x, float y, u32 argb)
{
    int k;
    if (!ts) return;
    k = ts->k > 1 ? ts->k : 1;
    tiles_draw_rect(ts, 0, 0, ts->w, ts->h, x, y, (float)ts->w / (float)k, (float)ts->h / (float)k, argb);
}

/* ---------------------------------------------------------------- sheets and sprites */
int sheet_load_mip(Sheet *s, const char *rel, int imgFlags, int mips)
{
    char full[E_PATH];
    memset(s, 0, sizeof(*s));
    data_path(full, (int)sizeof(full), rel);
    if (!file_exists(full)) return 0;
    if (!img_load(&s->img, full, imgFlags)) { log_printf(LOG_WARN, "art: load failed %s", full); return 0; }
    e_strlcpy(s->name, rel, (int)sizeof(s->name));
    tiles_from_image(&s->ts, &s->img, mips ? TILE_MIPS : 0);
    s->ok = s->ts.n > 0;
    log_printf(LOG_INFO, "art: sheet %s %dx%d tiles=%d mips=%d", rel, s->img.w, s->img.h, s->ts.n, mips);
    return s->ok;
}

int sheet_load(Sheet *s, const char *rel, int imgFlags)
{
    int ok = sheet_load_mip(s, rel, imgFlags, 0);
    s->k = 1;
    s->ts.k = 1;
    return ok;
}

int sheet_load_ui(Sheet *s, const char *rel, int imgFlags)
{
    char x2[E_PATH];
    const char *slash = strrchr(rel, '\\');
    if (!slash) slash = strrchr(rel, '/');
    if (g_art2x) {
        int n = slash ? (int)(slash - rel) + 1 : 0;
        if (n > E_PATH - 8) n = 0;
        memcpy(x2, rel, (size_t)n);
        x2[n] = 'x'; x2[n + 1] = '2'; x2[n + 2] = '\\';
        e_strlcpy(x2 + n + 3, rel + n, E_PATH - n - 3);
        if (sheet_load_mip(s, x2, imgFlags, 0)) {
            s->k = 2;
            s->ts.k = 2;
            return 1;
        }
    }
    return sheet_load(s, rel, imgFlags);
}

int sheet_tile_of(const Sheet *s, int x, int y, int w, int h, float uv[4])
{
    int i;
    if (!s || !s->ok) return -1;
    for (i = 0; i < s->ts.n; i++) {
        const ArtTile *t = &s->ts.t[i];
        if (x >= t->x && y >= t->y && x + w <= t->x + t->w && y + h <= t->y + t->h) {
            uv[0] = (float)(x - t->x) / (float)t->tw;
            uv[1] = (float)(y - t->y) / (float)t->th;
            uv[2] = (float)(x + w - t->x) / (float)t->tw;
            uv[3] = (float)(y + h - t->y) / (float)t->th;
            return i;
        }
    }
    return -1;
}

int glyphs_width(const ArtGlyphT *tbl, const char *s)
{
    int w = 0;
    const unsigned char *q;
    for (q = (const unsigned char *)s; *q; q++) w += tbl[*q].adv;
    return w;
}

int glyphs_draw(const Sheet *sh, const ArtGlyphT *tbl, float x, float y, u32 argb, const char *s)
{
    const unsigned char *q;
    float px = x;
    if (!sh || !sh->ok) return 0;
    for (q = (const unsigned char *)s; *q; q++) {
        const ArtGlyphT *g = &tbl[*q];
        if (g->w > 0) {
            float uv[4];
            int k = sh->k > 1 ? sh->k : 1;
            int t = sheet_tile_of(sh, g->x * k, g->y * k, g->w * k, g->h * k, uv);
            if (t >= 0) ui_image(sh->ts.t[t].tex, px + (float)g->ox, y + (float)g->oy, (float)g->w, (float)g->h,
                                 uv[0], uv[1], uv[2], uv[3], argb);
        }
        px += (float)g->adv;
    }
    return (int)(px - x);
}

int glyphs_draw_s(const Sheet *sh, const ArtGlyphT *tbl, float x, float y, float sc, u32 argb, const char *s)
{
    const unsigned char *q;
    float px = x;
    int k;
    if (!sh || !sh->ok) return 0;
    k = sh->k > 1 ? sh->k : 1;
    for (q = (const unsigned char *)s; *q; q++) {
        const ArtGlyphT *g = &tbl[*q];
        if (g->w > 0) {
            float uv[4];
            int t = sheet_tile_of(sh, g->x * k, g->y * k, g->w * k, g->h * k, uv);
            if (t >= 0) ui_image(sh->ts.t[t].tex, px + (float)g->ox * sc, y + (float)g->oy * sc, (float)g->w * sc,
                                 (float)g->h * sc, uv[0], uv[1], uv[2], uv[3], argb);
        }
        px += (float)g->adv * sc;
    }
    return (int)(px - x);
}

void sheet_from_image(Sheet *s, EImage *img, const char *name)
{
    memset(s, 0, sizeof(*s));
    s->img = *img;
    memset(img, 0, sizeof(*img));
    e_strlcpy(s->name, name, (int)sizeof(s->name));
    tiles_from_image(&s->ts, &s->img, 0);
    s->ok = s->ts.n > 0;
    s->k = 1;
}

void sheet_free(Sheet *s)
{
    tiles_free(&s->ts);
    img_free(&s->img);
    memset(s, 0, sizeof(*s));
}

int spr_make(Spr *sp, const Sheet *s, int x, int y, int w, int h)
{
    int i;
    int k;
    memset(sp, 0, sizeof(*sp));
    if (!s || !s->ok || w <= 0 || h <= 0) return 0;
    k = s->k > 1 ? s->k : 1;
    sp->dw = (float)w;
    sp->dh = (float)h;
    x *= k; y *= k; w *= k; h *= k;
    sp->ts = &s->ts;
    sp->x = x; sp->y = y; sp->w = w; sp->h = h;
    for (i = 0; i < s->ts.n; i++) {
        const ArtTile *t = &s->ts.t[i];
        if (x >= t->x && y >= t->y && x + w <= t->x + t->w && y + h <= t->y + t->h) {
            sp->tex = t->tex;
            sp->u0 = (float)(x - t->x) / (float)t->tw;
            sp->v0 = (float)(y - t->y) / (float)t->th;
            sp->u1 = (float)(x + w - t->x) / (float)t->tw;
            sp->v1 = (float)(y + h - t->y) / (float)t->th;
            break;
        }
    }
    sp->ok = 1;
    return 1;
}

void spr_draw_sized(const Spr *sp, float x, float y, float w, float h, u32 argb)
{
    if (!sp || !sp->ok) return;
    if (sp->tex) ui_image(sp->tex, x, y, w, h, sp->u0, sp->v0, sp->u1, sp->v1, argb);
    else tiles_draw_rect(sp->ts, sp->x, sp->y, sp->w, sp->h, x, y, w, h, argb);
}

int spr_make_rot(Spr *sp, const Sheet *s, int x, int y, int w, int h)
{
    EImage img;
    int tw = 8, th = 8, j;
    if (!spr_make(sp, s, x, y, w, h)) return 0;
    if (sp->tex || !s->img.pix[0] || s_nown >= ART_MAX_OWN) return 1;
    while (tw < sp->w) tw <<= 1;
    while (th < sp->h) th <<= 1;
    if (tw > 256 || th > 256 || !img_alloc(&img, tw, th, s->img.flags)) return 1;
    for (j = 0; j < sp->h; j++)
        memcpy(img.pix[0] + j * tw, s->img.pix[0] + (sp->y + j) * s->img.w + sp->x, (size_t)sp->w * 4);
    if (s->img.flags & (IMG_KEYED | IMG_ALPHA)) img_bleed(&img);
    sp->tex = r_tex_create(&img, RT_CLAMP | RT_NOMIP);
    img_free(&img);
    if (sp->tex) {
        s_own[s_nown++] = sp->tex;
        sp->u0 = 0.0f; sp->v0 = 0.0f;
        sp->u1 = (float)sp->w / (float)tw; sp->v1 = (float)sp->h / (float)th;
    }
    return 1;
}

void spr_draw(const Spr *sp, float x, float y, u32 argb)
{
    if (sp && sp->ok) spr_draw_sized(sp, x, y, sp->dw, sp->dh, argb);
}

void spr_draw_centered(const Spr *sp, float cx, float cy, u32 argb)
{
    if (sp && sp->ok) spr_draw(sp, (float)e_ftoi(cx - sp->dw * 0.5f), (float)e_ftoi(cy - sp->dh * 0.5f), argb);
}

void spr_draw_rot(const Spr *sp, float cx, float cy, float px, float py, float ang, u32 argb)
{
    RVert2D v[4];
    float c = (float)cos(ang), s = (float)sin(ang);
    float lx[4], ly[4];
    int i;
    if (!sp || !sp->ok || !sp->tex) return;
    float k = ui_scale(), ox, oy;
    ui_origin(&ox, &oy);
    lx[0] = -px; ly[0] = -py;
    lx[1] = sp->dw - px; ly[1] = -py;
    lx[2] = sp->dw - px; ly[2] = sp->dh - py;
    lx[3] = -px; ly[3] = sp->dh - py;
    for (i = 0; i < 4; i++) {                       /* virtual units -> screen px (ui_quad4_px) */
        v[i].x = ox + (cx + lx[i] * c - ly[i] * s) * k;
        v[i].y = oy + (cy + lx[i] * s + ly[i] * c) * k;
        v[i].color = argb;
    }
    v[0].u = sp->u0; v[0].v = sp->v0;
    v[1].u = sp->u1; v[1].v = sp->v0;
    v[2].u = sp->u1; v[2].v = sp->v1;
    v[3].u = sp->u0; v[3].v = sp->v1;
    ui_quad4_px(sp->tex, v);
}

RTex sheet_extract_tex(const Sheet *s, int x, int y, int w, int h, int tw, int th, int rtFlags)
{
    EImage img;
    int i, j;
    RTex t;
    if (!s || !s->ok || w <= 0 || h <= 0) return 0;
    if (tw <= 0) tw = pow2_ge(w);
    if (th <= 0) th = pow2_ge(h);
    if (tw > 256) tw = 256;
    if (th > 256) th = 256;
    if (!img_alloc(&img, tw, th, s->img.flags)) return 0;
    for (j = 0; j < th; j++) {                      /* nearest resample (art is already pixel art) */
        int sy = y + j * h / th;
        for (i = 0; i < tw; i++) {
            int sx = x + i * w / tw;
            img.pix[0][j * tw + i] = (sx < s->img.w && sy < s->img.h) ? s->img.pix[0][sy * s->img.w + sx] : 0;
        }
    }
    if (!(rtFlags & RT_NOMIP)) img_gen_mips(&img);
    t = r_tex_create(&img, rtFlags);
    img_free(&img);
    return t;
}

/* ---------------------------------------------------------------- GDI canvas */
int canvas_begin(Canvas *c, int w, int h, u32 fillRGB)
{
    BITMAPINFO bi;
    HDC screen;
    int i;
    memset(c, 0, sizeof(*c));
    memset(&bi, 0, sizeof(bi));
    bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;                    /* top-down */
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    screen = GetDC(NULL);
    c->dc = CreateCompatibleDC(screen);
    c->bmp = CreateDIBSection(screen, &bi, DIB_RGB_COLORS, (void **)&c->bits, NULL, 0);
    ReleaseDC(NULL, screen);
    if (!c->dc || !c->bmp || !c->bits) {
        if (c->bmp) DeleteObject((HBITMAP)c->bmp);
        if (c->dc) DeleteDC((HDC)c->dc);
        memset(c, 0, sizeof(*c));
        return 0;
    }
    c->old = SelectObject((HDC)c->dc, (HBITMAP)c->bmp);
    c->w = w;
    c->h = h;
    for (i = 0; i < w * h; i++) c->bits[i] = fillRGB & 0xFFFFFF;
    SetBkMode((HDC)c->dc, TRANSPARENT);
    return 1;
}

void canvas_end(Canvas *c, EImage *out, int imgFlags)
{
    int i;
    memset(out, 0, sizeof(*out));
    if (!c->dc) return;
    GdiFlush();
    if (img_alloc(out, c->w, c->h, imgFlags)) {
        for (i = 0; i < c->w * c->h; i++) {
            u32 p = c->bits[i] & 0xFFFFFF;
            out->pix[0][i] = ((imgFlags & IMG_KEYED) && p == 0xFF00FF) ? 0x00FF00FFu : (0xFF000000u | p);
        }
        if (imgFlags & IMG_KEYED) img_bleed(out);
    }
    SelectObject((HDC)c->dc, (HGDIOBJ)c->old);
    DeleteObject((HBITMAP)c->bmp);
    DeleteDC((HDC)c->dc);
    memset(c, 0, sizeof(*c));
}

void *canvas_font(int px, int bold, const char *face)
{
    return (void *)CreateFont(-px, 0, 0, 0, bold ? FW_BOLD : FW_NORMAL, 0, 0, 0, ANSI_CHARSET, OUT_DEFAULT_PRECIS,
                              CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, face ? face : "Arial");
}

void canvas_font_free(void *f) { if (f) DeleteObject((HFONT)f); }

/* ---------------------------------------------------------------- procedural */
void img_fill_noise(EImage *img, u32 rgb, int amp, u32 seed)
{
    ERand r;
    int i, n = img->w * img->h;
    rnd_seed(&r, seed);
    for (i = 0; i < n; i++) {
        int d = (int)(rnd_u32(&r) % (u32)(2 * amp + 1)) - amp;
        int cr = (int)((rgb >> 16) & 0xFF) + d, cg = (int)((rgb >> 8) & 0xFF) + d, cb = (int)(rgb & 0xFF) + d;
        cr = E_CLAMP(cr, 0, 255); cg = E_CLAMP(cg, 0, 255); cb = E_CLAMP(cb, 0, 255);
        img->pix[0][i] = 0xFF000000u | ((u32)cr << 16) | ((u32)cg << 8) | (u32)cb;
    }
}

static RTex make_disc(int glow)
{
    EImage img;
    int x, y, N = 64;
    RTex t;
    if (!img_alloc(&img, N, N, glow ? 0 : IMG_ALPHA)) return 0;
    for (y = 0; y < N; y++)
        for (x = 0; x < N; x++) {
            float dx = ((float)x + 0.5f - (float)N * 0.5f) / ((float)N * 0.5f);
            float dy = ((float)y + 0.5f - (float)N * 0.5f) / ((float)N * 0.5f);
            float d = (float)sqrt(dx * dx + dy * dy);
            if (glow) {
                float k = d >= 1.0f ? 0.0f : (1.0f - d);
                int v;
                k = k * k * 1.3f + (d < 0.25f ? 0.6f * (0.25f - d) * 4.0f : 0.0f);
                v = e_ftoi(k * 255.0f);
                v = E_CLAMP(v, 0, 255);
                img.pix[0][y * N + x] = 0xFF000000u | ((u32)v << 16) | ((u32)v << 8) | (u32)v;
            } else {
                float a = (1.0f - d) * (float)N * 0.5f;   /* 1 px soft edge */
                int ai = e_ftoi(E_CLAMP(a, 0.0f, 1.0f) * 255.0f);
                img.pix[0][y * N + x] = ((u32)ai << 24) | 0xFFFFFF;
            }
        }
    img_gen_mips(&img);
    t = r_tex_create(&img, RT_CLAMP);
    img_free(&img);
    return t;
}

RTex art_disc_tex(void) { return s_disc; }
RTex art_glow_tex(void) { return s_glow; }

void ui_disc(float cx, float cy, float r, u32 argb)
{
    if (s_disc) ui_image(s_disc, cx - r, cy - r, 2.0f * r, 2.0f * r, 0.0f, 0.0f, 1.0f, 1.0f, argb);
    else ui_rect(cx - r, cy - r, 2.0f * r, 2.0f * r, argb);
}

void ui_ring_dot(float cx, float cy, float r, float ang, float dotR, u32 argb)
{
    ui_disc(cx + (float)sin(ang) * r, cy - (float)cos(ang) * r, dotR, argb);
}

void art_init(void)
{
    s_disc = make_disc(0);
    s_glow = make_disc(1);
}

void art_free(void)
{
    int i;
    for (i = 0; i < s_nown; i++) if (s_own[i]) r_tex_free(s_own[i]);
    s_nown = 0;
    if (s_disc) r_tex_free(s_disc);
    if (s_glow) r_tex_free(s_glow);
    s_disc = s_glow = 0;
}

/* T10: x2 UI art when the screen is >= 1200 px wide and the card has room for it (the x2 desk sheets take ~6 MB of
   16-bit textures: VM A's Voodoo3 at 1280x1024 has ~5 MB left, a T40 Radeon tens of MB). rata.ini [video] art2x =
   auto (default) | 0 | 1. */
void art_choose_scale(void)
{
    const char *m = arg_has("-art2x") ? arg_str("-art2x", 0, "auto") : cfg_str(g_cfg, "video", "art2x", "auto");
    u32 freeKB = r_caps()->vidFreeKB;
    if (!e_stricmp(m, "1")) g_art2x = 1;
    else if (!e_stricmp(m, "0")) g_art2x = 0;
    else g_art2x = g_scrW >= 1200 && freeKB >= 16000;
    log_printf(LOG_INFO, "art: x2 sheets %s (art2x=%s width=%d texture vidmem free_kb=%u)", g_art2x ? "on" : "off", m, g_scrW,
               freeKB);
}
