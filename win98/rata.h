/* rata.h - shared declarations of the Win98 front end (T6). Screen layout, fonts, small helpers.
   The front end talks to the sim core only through its public API (rt_sim.h & co., docs/PHYSICS.md 1). */
#ifndef RATA_H
#define RATA_H

#include "e_base.h"
#include "e_math.h"
#include "e_rend.h"
#include "e_ui.h"
#include "e_cfg.h"
#include "e_log.h"

/* screen (T10): any mode; the UI works in a virtual space 800 units wide and g_uiH high (600 at 4:3, 640 at 5:4),
   mapped uniformly to the screen (g_uiK screen px per unit: 1.0 at 800x600, 1.28 at 1024x768, 1.75 at 1400x1050).
   3D view on top (full width, g_viewPxH screen px), cab panel below: 800x200 units = the desk scaled to the screen
   width keeping its aspect (DESIGN 8). Text glyphs are drawn at their pixel size: fonts are created per resolution. */
extern int   g_scrW, g_scrH;          /* screen pixels */
extern int   g_uiH;                   /* virtual height (width is always 800) */
extern float g_uiK;                   /* screen px per virtual unit */
extern int   g_viewPxH;               /* 3D view height in screen px */
extern int   g_quality;               /* rata.ini [video] quality: 0 low (VM budget), 1 high (T10 hook for models) */
#define RATA_VERSION "1.0"      /* T17: credits page (placeholder until the release) */
#define SCR_W    800
#define SCR_H    g_uiH
#define PANEL_H  200
#define PANEL_Y  (g_uiH - PANEL_H)
#define VIEW_H   PANEL_Y

extern Cfg  *g_cfg;                  /* rata.ini */
extern char  g_iniPath[E_PATH];
/* fonts: GDI glyph atlases built once at start (e_ui font_create); per-frame text = textured quads */
extern Font  g_fSmall, g_fMed, g_fBig, g_fTitle, g_fMono, g_fDigit, g_fText;   /* g_fText: help body (T10) */

/* UTF-8 (data files) -> Latin-1 (the font atlases); unknown code points -> '?'. Returns the length. */
int  utf8_to_latin1(const char *in, char *out, int n);
/* "12:34:56" (clock may exceed 24 h) */
void fmt_clock(char *out, int n, s32 clock_s);
/* text helpers that clip the string to max chars */
void ui_textf(const Font *f, float x, float y, u32 argb, int align, const char *fmt, ...);
/* T10: text width in virtual units (font_width is in screen px) */
float text_w(const Font *f, const char *s);
/* T10: virtual units -> screen px (current ui mapping); for ui_quad4_px callers */
float ui_px_x(float x);
float ui_px_y(float y);
/* T10: the menu background gradient (full screen; inside ui_begin) */
void  draw_backdrop_plain(void);

#endif
