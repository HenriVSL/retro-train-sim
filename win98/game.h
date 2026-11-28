/* game.h - one driving session (T6): loads a service (.svc + .rrp + stock files), owns the sim, the autopilot, the
   driver's control state and the message pop-ups. Windows-free (files through e_file). */
#ifndef RATA_GAME_H
#define RATA_GAME_H

#include "rata.h"
#include "rt_sim.h"
#include "rt_svc.h"
#include "rt_service.h"
#include "rt_score.h"
#include "rt_autopilot.h"
#include "rt_vigil.h"

#define GAME_MAX_SVC 32
#define SVC_MAX_LIST 24

typedef struct SvcInfo {
    char file[64];          /* "ic93_20261124.svc" (data\services) */
    char id[40];
    char line1[96];         /* "IC 93  Helsinki 09:00 -> Riihimaki 09:50" (Latin-1) */
    char line2[128];        /* composition / stops */
    char path[40];
    /* T17: service list */
    char kind[12], train[12], line[8], lead[16], date[12];
    char from[40], to[40];
    char comp[96];          /* composition (Latin-1) */
    s32  dep, arr;          /* departure from the first stop, arrival at the last (s of day) */
    s32  len_m;
    int  commuter;          /* 1 = commuter line (Sm5 desk), 0 = InterCity (Sr2 desk) or Pendolino */
    int  pendolino;         /* T23: Sm3 Pendolino (line S, Sm3 desk) */
    int  group;             /* T23: SVG_* (service list groups by line / route) */
    int  lahti;             /* T23: runs to / from Lahti (the Kerava - Lahti oikorata) */
    int  n_stops;           /* commercial / technical stops after the departure station (incl. the terminus) */
    int  n_list;            /* stop names for the details panel: all C/T stops incl. the first */
    char stop[SVC_MAX_LIST][24];
    s32  stop_t[SVC_MAX_LIST];   /* arrival (departure for the first) */
} SvcInfo;

/* T23: service list groups (line / route), in list order */
enum { SVG_IC_RI = 0, SVG_K = 1, SVG_S = 2, SVG_IC_LH = 3, SVG_COUNT };

/* the driver's controls as positions (keyboard model, controls.cpp) */
enum { BV_POS_RELEASE = 0, BV_POS_RUNNING, BV_POS_LAP, BV_POS_SRV1, BV_POS_SRV_LAST = BV_POS_SRV1 + 5,
       BV_POS_EMERG, BV_POS_COUNT };
typedef struct Driver {
    int   lever_step;       /* -10..+10: lever = step / 10 (T23 dual / Sm3: traction handle 0..RT_DUAL_TRAC_NOTCHES) */
    int   brake_step;       /* T23 dual / Sm3: brake handle 0..RT_DUAL_BRAKE_STEPS (EP steps) */
    int   lever_hint;       /* T23 dual: "Z only reduces power" hint shown */
    int   valve;            /* BV_POS_* */
    float loco;             /* 0..1 */
    int   reverser;         /* RtReverser */
    int   panto, mb, sander, horn, vigil, jkvack, doors;   /* doors: unused since T19 (one-step commands) */
    int   door_cmd;         /* T17: pending door key, one sim step: 1 left, 2 right, 3 close (0 none) */
    int   mb_pulse;         /* main breaker re-close: 0 this step, then 1 */
    float hold_t[8];        /* key repeat timers */
} Driver;

enum { MSG_MAX = 4, MSG_LEN = 160 };
typedef struct Msg { char text[MSG_LEN]; float t; u32 color; } Msg;

typedef struct Game {
    int   ok;
    u8   *mem; RtArena arena;
    RtPath path;
    RtService svc; int have_svc;      /* 0 = free run */
    RtConsistDef consist;
    RtSim *sim;
    RtAutopilot ap; int autopilot;
    RtControls ctl;
    Driver drv;
    int   accel;                       /* 1, 2, 4 */
    int   paused;
    u32   steps;                       /* sim steps run */
    s64   accum;                       /* QPC accumulator (ticks * 60) */
    Msg   msg[MSG_MAX]; int nmsg;
    float end_timer;                   /* seconds since the service ended */
    int   permit_count;
    char  title[96];                   /* "IC 93 Helsinki - Riihimaki" */
    char  svc_file[64];
    float last_log_t;
    int   max_kmh_x10;
    int   jkv_wait_shown;              /* T8: "JKV waiting for balise info" pop-up shown for this occurrence */
    int   vig_auto_prev;               /* T10: vigilance auto-acknowledge edge while time accel > 1 */
    int   vig_auto_count;
    int   jkv_cause_prev;              /* T10: JKV target cause seen last frame (explaining pop-ups) */
    int   accel_drops;                 /* T10: automatic drops to x1 */
    int   weak_brake_hint;             /* T11: "electric brake is gentle" pop-up shown this session */
    int   comb;                        /* T17: combined controller (Sm5 desk: RtSimState.ctrl_mode == RT_CTRL_COMBINED) */
    float te_max_kn;                   /* T17: starting tractive effort of all powered vehicles (TFT bar scale) */
    int   n_units;                     /* T17: fixed units (Sm5 x1 / x2), 0 = loco-hauled */
    int   dual;                        /* T23: separate traction + brake handles (Sm3 desk: ctrl_mode == RT_CTRL_DUAL) */
    int   tilt_fail;                   /* T23: practice tilt failure set at the start (sim_set_tilt(sim, 0)) */
    int   stop_status_prev;            /* T25: game_stop_status() code last frame (pop-up once per change) */
    int   brake_step_hint;             /* T25: "brake harder: one step of 7" pop-up shown this session (Sm3 / Sm5) */
} Game;

extern Game g_game;

int   game_list_services(SvcInfo *out, int max);
/* svcFile = "ic93_20261124.svc" or NULL + freePath = "ic93_20261124.rrp" for a free run */
int   game_load(Game *g, const char *svcFile, const char *freePath);
void  game_free(Game *g);
/* advance: dtSec real time since the last frame (time acceleration applied inside); input already polled */
void  game_update(Game *g, float dtSec);
void  game_run_steps(Game *g, int steps);              /* n fixed 1/60 s steps (autopilot or driver), events */
void  game_msg(Game *g, u32 color, const char *fmt, ...);
void  game_set_autopilot(Game *g, int on);
const char *game_stop_name(const Game *g, int idx);   /* Latin-1 */
/* T8: the JKV has not read the next signal's current aspect (after a stop / changed since) while the driver sees a
   proceed aspect within 3 km: the panel shows "odottaa baliisitietoa" */
int   game_jkv_waiting(const RtSimState *st);
/* T10: why time acceleration (x2/x4) is not allowed now (NULL = calm open line): restricting JKV target, the next
   stop within 3 km, the next signal not Aja, a JKV intervention or emergency... */
const char *game_accel_block(const Game *g);
/* T25: what the driver should do while standing at a stop (play-test 1.1: "When should I leave? Game never tells"):
   writes one line ("Doors open - departure 16:31 (in 1:20)", "Stop not made: drive 63 m forward to the stop mark
   (board 4), then open the doors", "Ready - wait for the green signal", "Green: depart now", ...) and its colour;
   returns a GSS_* code (GSS_NONE = nothing to show: moving, no service). The view shows it as a banner. */
enum { GSS_NONE = 0, GSS_MISPLACED, GSS_OPEN_DOORS, GSS_WRONG_DOORS, GSS_DWELL, GSS_CLOSING, GSS_READY, GSS_GREEN,
       GSS_TECH, GSS_TERMINUS };
int   game_stop_status(const Game *g, char *buf, int size, u32 *color);
extern int g_jkvMode;                                /* rata.ini [game] jkv_mode: 0 helpful (default), 1 realistic */
extern int g_aids;                                   /* T11/T17: rata.ini [game] aids: next-restriction line, 1 on (default) */
extern int g_aidCue;                                 /* T17: [game] aid_cue: BRAKE countdown / BRAKE NOW in the view, 0 off (default) */

/* T11 driving aid: the next restriction ahead and where service braking must begin, from the core's sim_aid (T13)
   when it is compiled in (RT_AID_VERSION); returns 0 (and ok = 0) without it or when nothing is ahead.
   cause: 0 none, 1 limit, 2 signal, 3 stop */
typedef struct GameAid { int ok; s32 next_kmh, next_dist_mm, brake_in_mm; int brake_now, cause; } GameAid;
int   game_aid(const Game *g, GameAid *out);

/* controls.cpp */
void  controls_setup(void);                          /* actions + default bindings, then [controls] of rata.ini */
void  controls_from_keys(Game *g, float dtSec);      /* once per frame: keys -> g->drv (+ one-shot actions) */
void  controls_apply(Game *g);                       /* g->drv -> g->ctl */
void  controls_take_over(Game *g);                   /* autopilot -> driver: copy the current controls */
int   controls_help_lines(const char **lines, int max, int mode);   /* T17/T23: mode = RtCtrlMode (Sm5 / Sm3 lists) */
void  controls_bind_defaults(void);                  /* T17: the default key map (Settings > Reset) */
const char *controls_action_label(int action);       /* T17: "Power lever up" (key binding page) */
const char *controls_key(int action);                /* current key name of an action ("A") */
const char *controls_keys(int action);               /* T10: all bound keys ("SPACE / V") */
float driver_lever(const Driver *d);
const char *valve_name(int pos);
float valve_reduction(int pos);

/* game actions (controls.cpp ids, also used by the help overlay) */
enum {
    GA_LEVER_UP = 0, GA_LEVER_DOWN, GA_LEVER_ZERO, GA_BRAKE_LESS, GA_BRAKE_MORE, GA_BRAKE_RELEASE, GA_BRAKE_RUNNING,
    GA_BRAKE_LAP, GA_EMERGENCY, GA_LOCO_APPLY, GA_LOCO_RELEASE, GA_HORN_HIGH, GA_HORN_LOW, GA_DOORS_LEFT,
    GA_DOORS_RIGHT, GA_DOORS_CLOSE, GA_PANTO, GA_MAIN_BREAKER, GA_REV_FWD, GA_REV_BACK, GA_SANDER, GA_VIGIL,
    GA_JKV_ACK, GA_PERMIT, GA_TIME_ACCEL, GA_AUTOPILOT, GA_PAUSE, GA_HELP,
    GA_CAMERA,                                        /* T14: F2 cab / chase / side / trackside */
    GA_COUNT
};

#endif
