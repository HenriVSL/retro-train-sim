/* rt_signal.h - simplified interlocking + ghost trains (T3). Model and tunables: docs/SIGNALS_JKV.md.

   - Block signals = our facing main / combined / block signals (no BACKSIDE / OTHER_TRACK flag). Block k runs
     from signal k to signal k+1 (the last one to the path end).
   - A block signal shows Seis when its route is not set yet (the dispatcher sets routes up to
     RT_SIG_ROUTE_SET_MM / at least 3 signals ahead of our front, after a few seconds), the block is occupied
     (our train or a ghost), or it is the exit signal of a timetabled stop whose departure is not cleared
     (sim->depart_request + clock >= departure time + block free + dispatcher delay). Else Aja 35 when the block
     route takes a diverging switch, else Aja; then limited to what the signal can show (aspect bits).
   - Distant signals and the distant part of combined / block signals mirror the next block signal
     (Odota seis / Odota aja 35 / Odota aja); dark when the main part shows Seis.
   - Ghost trains from the .svc move along the path by their timetable, never into an occupied block, keep a
     headway, occupy the blocks under them and vanish at their last point.
   Front ends read signals with sim_signal_aspect() (all lights) or sim_signal_main(). */
#ifndef RT_SIGNAL_H
#define RT_SIGNAL_H

#include "rt_types.h"
#include "rt_path.h"
#include "rt_svc.h"

struct RtSim;

/* main aspect of a block signal (state fields sig_next_aspect, events) */
enum RtAspect { RT_ASPECT_SEIS = 0, RT_ASPECT_AJA35 = 1, RT_ASPECT_AJA = 2 };

/* events 100..199 */
enum RtSignalEvent {
    RT_EV_SIG_NEXT = 100,        /* next signal ahead or its main aspect changed: arg = obj * 16 + RtAspect
                                    (obj = -1 -> arg -16 + aspect: no signal ahead) */
    RT_EV_SIG_PASSED,            /* front passed a block signal: arg = obj * 16 + RtAspect it showed */
    RT_EV_SPAD,                  /* passed Seis without permission (JKV emergency): arg = obj */
    RT_EV_SIG_PASSED_PERMITTED,  /* passed Seis with the permission (sim_jkv_permit_seis): arg = obj */
    RT_EV_DEPARTURE_CLEARED,     /* the exit signal of a stop was cleared: arg = stop index */
    RT_EV_GHOST_ENTER,           /* a ghost train appeared on the path: arg = ghost index */
    RT_EV_GHOST_LEAVE,           /* ... and left it: arg = ghost index */
    RT_EV_SIG_LAST = 199
};

#define RT_SIG_MAX_GHOSTS 32
#define RT_SIG_MAX_STOPS  64

/* what a path object is for the interlocking (RtSignalState.objkind) */
enum RtSigObjKind {
    RT_SK_NONE = 0,     /* not a signal, or shunting signal / board: dark (0) */
    RT_SK_BLOCK,        /* our block signal: objref = block index */
    RT_SK_DISTANT,      /* our distant signal: objref = block index of the main signal it repeats, -1 none */
    RT_SK_OTHER_MAIN,   /* train signal of a parallel track: shows Seis */
    RT_SK_OTHER_DIST,   /* distant of a parallel track: Odota seis */
    RT_SK_BACK          /* faces the other way: we see its back, 0 */
};

enum RtSigWhy {         /* why a block signal shows Seis (debug / JKV cause) */
    RT_SW_PROCEED = 0, RT_SW_NOROUTE, RT_SW_OCCUPIED, RT_SW_DEPARTURE, RT_SW_DELAY
};

typedef struct RtSigBlock {
    s32 s;              /* signal position */
    s32 end_s;          /* next block signal (or path end) */
    s32 sw_s;           /* first diverging switch in the block, -1 none */
    s16 obj;            /* path object index */
    s16 sw_kmh;         /* its speed (switch aux, default 35) */
    s16 exit_stop;      /* this is the exit signal of stop index, -1 none */
    u8  caps;           /* RtAspectBits it can show */
    u8  aspect;         /* RtAspect of the main part (after caps) */
    u8  lit;            /* RtAspectBits lit now (main + distant part) */
    u8  why;            /* RtSigWhy */
    u16 timer;          /* steps the route has been clearable (dispatcher delay) */
} RtSigBlock;

typedef struct RtGhostState {
    s32 front;          /* front s (mm) while active */
    s32 len;            /* mm */
    u8  state;          /* 0 waiting to enter, 1 on the path, 2 gone */
    u8  pad[3];
} RtGhostState;

typedef struct RtSignalState {
    u32         n_block;
    RtSigBlock *blk;
    u32         n_obj;
    u8         *objkind;            /* per path object: RtSigObjKind */
    s16        *objref;
    s32         next_k;             /* first block signal ahead of the front (s > front), n_block = none */
    s32         prev_front;
    s32         last_next_obj;      /* for RT_EV_SIG_NEXT */
    s32         last_next_aspect;
    u8          spad;               /* set for one step when the front passed Seis without permission */
    u8          active;             /* a service is set (ghosts, stops) */
    u8          pad[2];
    /* service */
    const RtService *svc;
    u32         n_stop;
    u8          dep_state[RT_SIG_MAX_STOPS];   /* 0 pending, 1 cleared */
    u16         dep_timer[RT_SIG_MAX_STOPS];
    u32         n_ghost;
    RtGhostState ghost[RT_SIG_MAX_GHOSTS];
    /* clock: fine time in steps = clock_s * 60 + sub */
    u32         last_clock;
    u32         sub;
} RtSignalState;

/* core hooks (rt_sim.cpp) */
int  rt_signal_init(struct RtSim *sim, RtArena *a);              /* at sim_create; 0 = out of memory */
void rt_signal_service_init(struct RtSim *sim, const RtService *svc);
void rt_signal_step(struct RtSim *sim);                          /* pre-train hook */
void rt_signal_fill_state(struct RtSim *sim);                    /* into sim->st (after the train step) */
u32  rt_signal_hash(const struct RtSim *sim, u32 h);

/* ---- host API ---------------------------------------------------------------------------------------- */
/* Lit lights of ANY path object as RtAspectBits: main part (RT_ASP_SEIS / AJA35 / AJA) | distant part
   (RT_ASP_ODOTA_SEIS / AJA35 / AJA). 0 = dark / not a signal / seen from the back. A combined or block signal
   showing Seis has a dark distant part. Parallel-track (OTHER_TRACK) train signals show Seis, their distant
   signals Odota seis (they are not interlocked). */
int  sim_signal_aspect(const struct RtSim *sim, u32 obj_index);
/* Main aspect as RtAspect (RT_ASPECT_SEIS for dark / non-signals / distant signals). */
int  sim_signal_main(const struct RtSim *sim, u32 obj_index);
/* T19: why one of our block signals shows Seis (RtSigWhy): RT_SW_DEPARTURE = exit signal of a timetabled stop held
   until the departure (the JKV / aid target 0 there while running to that stop: the train stops before it anyway),
   RT_SW_OCCUPIED = a train in the block, RT_SW_NOROUTE / RT_SW_DELAY = route not set yet (never inside the JKV's
   horizon since T19), RT_SW_PROCEED = not Seis. -1 for anything that is not our block signal. Read-only. */
int  sim_signal_why(const struct RtSim *sim, u32 obj_index);
/* Lamps to light for a lit aspect (sim_signal_aspect), RtSigLamp bits. THE colour table (RULES A2-A4; the
   distant colours are [?] in the research: change them only here, in rt_signal.cpp). */
enum RtSigLamp {
    RT_LAMP_RED = 0x01, RT_LAMP_GREEN = 0x02, RT_LAMP_YELLOW = 0x04,          /* main part */
    RT_LAMP_D_GREEN = 0x10, RT_LAMP_D_YELLOW = 0x20                           /* distant part (lower lamps) */
};
int  rt_signal_lamps(int lit);
/* Ghost trains: count (from the service) and the i-th one's state: returns 1 while it is on the path. */
int  sim_ghost_count(const struct RtSim *sim);
int  sim_ghost(const struct RtSim *sim, int i, s32 *front_mm, s32 *len_mm);

#endif
