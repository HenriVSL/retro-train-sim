/* panel.h - the cab desk (T6), lower 800 x PANEL_H of the screen: speedometer with the JKV LED ring, MR/BP and BC
   gauges, force and line-voltage bars, lamp matrix, JKV panel, clock/delay/next-stop display, lever + brake valve
   positions. Static parts are a pre-rendered background (A1's panel.bmp, or a GDI-painted placeholder made once at
   start); per frame only needles, LEDs, lamps and short texts are drawn (textured quads, no GDI). */
#ifndef RATA_PANEL_H
#define RATA_PANEL_H

#include "game.h"

int  panel_init(void);
void panel_free(void);
void panel_draw(const Game *g, float blink);      /* blink = seconds (lamp flashing) */
int  panel_using_a1_art(void);
/* T17: which desk is drawn. DESK_SM5 = A4's Sm5 desk (panel_sm5.bmp + sm5.bmp; combined controller), DESK_SR2 = the
   Sr2 desk. Only one desk background is in texture memory: switching frees the other and loads this one (~0.1-0.3 s).
   Returns the desk now in use (DESK_SR2 when the Sm5 art is missing). */
enum { DESK_SR2 = 0, DESK_SM5 = 1, DESK_SM3 = 2 };     /* T23: DESK_SM3 = A7's Sm3 desk (panel_sm3.bmp + sm3.bmp; dual handles) */
int  panel_set_desk(int desk);
int  panel_desk(void);
/* T10 (help pictures): draw the desk for a given state with panel-local units (0..800, 0..200) mapped to the
   virtual rect at (x, y) with `scale` (1 = full size). (cx, cy, cw, ch) = clip in panel units (cw <= 0: none). Call
   outside ui_begin/ui_end (it runs its own batch). g supplies the lever/valve positions (st->svc_active = 0 keeps it
   from reading the service). */
void panel_draw_demo(const Game *g, const RtSimState *st, float x, float y, float scale, float blink,
                     float cx, float cy, float cw, float ch);

#endif
