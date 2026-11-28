/* menus.h - T17 menu screens: the service list (grouped InterCity Sr2 / Commuter Sm5, filter, details, remembers the
   last choice in rata.ini [game] last_service / last_filter, free run with any train), the report card (per stop:
   mark error, arrival delta, points; timing points; energy vs reference, coasting, energy bonus; penalties with
   reasons; grade; Tab = the core's full text card) and the credits page. Backdrop: A4's menu_service.bmp stretched
   over the UI screen (plain gradient without it). */
#ifndef RATA_MENUS_H
#define RATA_MENUS_H

#include "game.h"

void menus_load_art(void);                 /* the backdrop (call when entering the menus, outside a frame) */
void menus_free_art(void);                 /* before a session (frees ~0.8 MB of textures) */
void menus_backdrop(void);                 /* inside ui_begin: backdrop picture or the plain gradient */

/* service list: svc[] as game_list_services gave it (sorted IC first, then commuter) */
void svclist_open(const SvcInfo *svc, int n, int freeRun);
int  svclist_input(int *pick, int *freeRun);   /* 0 stay, 1 back to the main menu, 2 start svc[*pick] */
void svclist_draw(void);
int  svclist_last(const SvcInfo *svc, int n);  /* index of rata.ini [game] last_service (-1 none) */

/* report card of the session just ended (g->sim still alive) */
void report_build(const Game *g);
int  report_input(void);                   /* 1 = leave */
void report_draw(void);

/* credits */
int  credits_input(void);                  /* 1 = leave */
void credits_draw(void);

#endif
