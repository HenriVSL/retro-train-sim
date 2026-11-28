/* art.h - images for the front end (T6): BMP sheets from A1 (data/art/*.bmp + win98/art_rects.h, docs/TASKS.md
   "Art contract") or generated placeholders behind the same calls, so switching to A1's art is a table change.
   - Sheets of any size are split into power-of-two tiles of at most 256x256 (Voodoo3 limit) for 2D drawing.
   - Sprites are rectangles of a sheet; 2D draws are 1:1 in screen pixels (ui_begin(SCR_W, SCR_H)).
   - 3D textures that must repeat (ballast, grass) are copied out of a sheet into their own power-of-two texture.
   - GDI canvas: placeholder art is painted once at start with GDI into a 32-bit DIB (never per frame). */
#ifndef RATA_ART_H
#define RATA_ART_H

#include "rata.h"
#include "e_image.h"

enum { ART_MAX_TILES = 32 };
typedef struct ArtTile { RTex tex; int x, y, w, h, tw, th; } ArtTile;   /* image rect -> texture (tw x th, pow2) */
/* k (T10): sheet pixels per drawn unit: 1 = normal art, 2 = the x2 sheet (data/art/x2/, docs/TASKS.md art scale
   contract); drawing sizes are always in x1 units, source rects are multiplied by k */
typedef struct TileSet { int n, w, h, k; ArtTile t[ART_MAX_TILES]; } TileSet;

typedef struct Sheet {
    int ok;
    EImage img;          /* kept (CPU) for sprite extraction */
    TileSet ts;
    char name[32];
    int k;               /* T10: 1, or 2 for an x2 sheet (sheet_load_ui) */
} Sheet;

typedef struct Spr {
    int ok;
    const TileSet *ts;   /* 2D: tiles of the sheet */
    int x, y, w, h;      /* rect in the sheet (sheet pixels: x1 rect times the sheet's k) */
    RTex tex;            /* != 0 when the rect lies in one tile (rotatable, usable in 3D) */
    float u0, v0, u1, v1;
    float dw, dh;        /* T10: drawn size in x1 units (= the x1 rect size) */
} Spr;

int   tiles_from_image(TileSet *ts, const EImage *img, int rtFlags);   /* keeps img->flags (keyed -> 1555) */
void  tiles_free(TileSet *ts);
void  tiles_draw(const TileSet *ts, float x, float y, u32 argb);
/* source rect (sx, sy, sw, sh) of the tiled image drawn at (dx, dy) scaled to dw x dh screen px */
void  tiles_draw_rect(const TileSet *ts, int sx, int sy, int sw, int sh, float dx, float dy, float dw, float dh,
                      u32 argb);

enum { TILE_MIPS = 0x1000 };                                  /* tiles_from_image flag: mip chains (3D use) */
int   sheet_load(Sheet *s, const char *rel, int imgFlags);   /* "art/panel.bmp" (data folder); 0 = missing */
/* T10: 2D UI sheet: the x2 version ("art\\x2\\panel.bmp") when the screen is >= 1200 px wide and it exists, else x1 */
int   sheet_load_ui(Sheet *s, const char *rel, int imgFlags);
int   sheet_load_mip(Sheet *s, const char *rel, int imgFlags, int mips);
/* tile index holding the rect (uv[4] = u0 v0 u1 v1 in that tile), -1 if none */
int   sheet_tile_of(const Sheet *s, int x, int y, int w, int h, float uv[4]);
/* glyph tables of art_rects.h (same layout as ArtGlyph): 2D text, 1:1 pixels; returns the advance */
typedef struct ArtGlyphT { short x, y, w, h, ox, oy, adv; } ArtGlyphT;
int   glyphs_width(const ArtGlyphT *tbl, const char *s);
int   glyphs_draw(const Sheet *sh, const ArtGlyphT *tbl, float x, float y, u32 argb, const char *s);
int   glyphs_draw_s(const Sheet *sh, const ArtGlyphT *tbl, float x, float y, float scale, u32 argb, const char *s);
void  sheet_from_image(Sheet *s, EImage *img, const char *name);   /* takes ownership of img */
void  sheet_free(Sheet *s);
int   spr_make(Spr *sp, const Sheet *s, int x, int y, int w, int h);   /* x1 rect (scaled by the sheet's k) */
/* T10: like spr_make, but a rect that crosses tiles gets its own texture (needles: rotatable at x2 too). Call once at
   load (the texture is freed by art_free). Needs the sheet's CPU image. */
int   spr_make_rot(Spr *sp, const Sheet *s, int x, int y, int w, int h);
void  spr_draw(const Spr *sp, float x, float y, u32 argb);                 /* top-left, 1:1 */
void  spr_draw_sized(const Spr *sp, float x, float y, float w, float h, u32 argb);
void  spr_draw_centered(const Spr *sp, float cx, float cy, u32 argb);
/* rotated about the screen point (cx, cy); (px, py) = pivot inside the sprite in sprite pixels; ang radians
   clockwise. Needs a single-tile sprite (spr->tex). */
void  spr_draw_rot(const Spr *sp, float cx, float cy, float px, float py, float ang, u32 argb);
/* copy a sheet rect into its own power-of-two texture (resampled), for repeating 3D textures */
RTex  sheet_extract_tex(const Sheet *s, int x, int y, int w, int h, int tw, int th, int rtFlags);

/* GDI canvas for placeholder art (start-up only) */
typedef struct Canvas { void *dc, *bmp, *old; u32 *bits; int w, h; } Canvas;
int   canvas_begin(Canvas *c, int w, int h, u32 fillRGB);
void  canvas_end(Canvas *c, EImage *out, int imgFlags);      /* copies into a new EImage (alpha 255 or key) */
void *canvas_font(int px, int bold, const char *face);       /* HFONT, free with canvas_font_free */
void  canvas_font_free(void *f);

/* procedural images (placeholders) */
void  img_fill_noise(EImage *img, u32 rgb, int amp, u32 seed);

/* small 2D primitives (screen px) */
void  ui_disc(float cx, float cy, float r, u32 argb);        /* textured disc (generated once) */
void  ui_ring_dot(float cx, float cy, float r, float ang, float dotR, u32 argb);
RTex  art_disc_tex(void);
RTex  art_glow_tex(void);
extern int g_art2x;
void  art_choose_scale(void);                         /* T10: after r_init, before loading UI sheets */
void  art_init(void);
void  art_free(void);

#endif
