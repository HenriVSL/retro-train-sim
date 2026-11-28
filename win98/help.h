/* help.h - Help pages (Ohje) for players who are not train experts (T10): getting started, controls, signals,
   speed signs, JKV and balises, vigilance, stops and doors, scoring, the cab panel. English with the Finnish terms in
   brackets. Pictures are composed from the game's own art (signal heads with lit lamps from signals.bmp, signs from
   signs.bmp, live desk crops through panel_draw_demo); A2's dedicated help pictures replace them when they arrive
   (help.cpp, one function per picture). Key names come from the current bindings ({actionName} in the texts).
   Opened from the main menu (or F1 there) and from the pause menu. Left/Right (PgUp/PgDn) = page, Up/Down = scroll. */
#ifndef RATA_HELP_H
#define RATA_HELP_H

void help_open(int fromGame);
int  help_input(void);           /* 1 = leave */
void help_draw(float blink);
void help_close(void);           /* frees the picture sheets (safe to call twice) */
void help_set_page(int page);    /* before help_open (the -helppage N switch) */

#endif
