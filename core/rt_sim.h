/* rt_sim.h - THE interface between a front end (Win98 game, simcli, a DS port) and the sim core. (T2)

   Usage:
       RtSimOptions o; sim_default_options(&o); o.start_front_mm = ...;
       RtSim *sim = sim_create(&arena, &path, &consist, &o);    // consist: rt_stock.h, path: rt_path.h
       each frame: sim_input(sim, &controls); sim_step(sim, n);  // n fixed steps of 1/60 s (time accel = more)
                   st = sim_state(sim);  while (sim_events(sim, ev, 16) ...)
   The core keeps no globals: several sims can run side by side (e.g. a replay check).

   Determinism: same path + consist + options + input sequence (per step) => same state and hash on every
   platform. Hosts on Win32 must run with the x87 FPU in 24-bit precision (_controlfp(_PC_24, _MCW_PC); D3D
   does this by default) - see rt_math.h.

   Wave-2 hooks (T3 interlocking/JKV, T4 service/vigilance): see "hooks" below and rt_sim_int.h. */
#ifndef RT_SIM_H
#define RT_SIM_H

#include "rt_types.h"
#include "rt_path.h"
#include "rt_stock.h"
#include "rt_controls.h"
#include "rt_event.h"
#include "rt_defs.h"
#include "rt_signal.h"       /* T3: interlocking, sim_signal_aspect, ghosts */
#include "rt_jkv.h"          /* T3: JKV host API */

typedef struct RtSim RtSim;

typedef struct RtSimOptions {
    s32   start_front_mm;    /* train front position; -1 = rear at s = 0 */
    float start_speed_kmh;   /* initial speed forward (tests start at speed) */
    s32   rail;              /* RtRail: 0 dry, 1 wet, 2 leaves, 3 snow */
    s32   ready;             /* 1 = pantograph up, main breaker closed, air charged (default) */
    float air_density;       /* kg/m^3, default 1.2 (1.3 in hard winter) */
    u32   seed;              /* reserved for wave-2 randomness; never use the clock */
} RtSimOptions;

/* Everything a cab needs, updated after every step. Read-only for the host. */
typedef struct RtSimState {
    /* clock */
    u32   step;
    float t_s;               /* step / 60 */

    /* position and motion */
    s32   s_front_mm, s_rear_mm;
    s32   odo_mm;            /* distance travelled (both directions) */
    float v_ms;              /* signed along the path */
    float speed_kmh;         /* |v| */
    float accel_ms2;         /* in the direction of travel: + speeding up, - slowing (0 at rest) */

    /* forces (kN) */
    float te_kn;             /* traction at the rail */
    float eb_kn;             /* electric brake */
    float force_kn;          /* force indicator: te - eb (the desk's traction/brake force needle) */
    float air_brake_kn;      /* friction brakes, whole train */
    float resist_kn;         /* Davis + aero + curves */
    float grade_kn;          /* gravity along +s (negative uphill) */
    float te_avail_kn;       /* adhesion limit for traction (debug/tests) */
    float power_kw;          /* at the rail: + traction, - electric brake */

    /* air (bar) */
    float mr_bar;            /* main reservoir */
    float er_bar;            /* equalising reservoir (driver's valve) */
    float bp_bar;            /* brake pipe at the loco */
    float bp_rear_bar;       /* brake pipe at the last vehicle */
    float bc_loco_bar;       /* loco brake cylinders (auto, independent, blending: the highest) */
    float bc_train_bar;      /* average coach brake cylinders */
    float bc_rear_bar;       /* last vehicle */
    u8    compressor;
    u8    emergency;         /* pipe being vented (driver or demand) */
    u8    slip, slide;       /* lamps: traction slip control / wheel-slide protection active */
    u8    sanding;
    u8    horn;              /* RtHorn */

    /* electrical */
    u8    panto;             /* RtPanto */
    u8    main_breaker;      /* closed */
    u8    line_ok;           /* voltage at the pantograph */
    u8    in_neutral;        /* pantograph in a neutral section */
    float line_kv;
    float line_a;            /* catenary current (negative = regenerating) */

    /* controls as the train accepted them */
    s32   reverser;          /* RtReverser */
    s32   brake_valve;       /* effective position (after ATP/vigilance demands), RtBrakeValve */
    float lever;
    s32   trac_block;        /* RtTractionBlock bits: why traction is off (rt_train.h) */

    /* route under the train */
    s32   limit_kmh;         /* lowest limit over the whole train for its class (incl. TS9 for double-deck) */
    s32   limit_front_kmh;   /* limit at the front */
    s32   next_limit_kmh;    /* next change ahead of the front within 5 km, 0 = none */
    s32   next_limit_dist_mm;
    float grade_permille;    /* at the front */
    s32   radius_m;          /* at the front */

    /* train data (constant) - JKV train data inputs */
    float mass_t, length_m, vmax_kmh, brake_pct;
    s32   brake_type;        /* RtBrakeType of the consist (lead vehicle) */
    s32   n_veh;
    s32   speed_class;       /* RtSpeedClass */
    s32   double_deck;       /* any double-deck vehicle (TS9) */

    /* wave-2 inputs as applied */
    u8    atp_demand;        /* RtDemandLevel from the JKV */
    u8    vigil_demand;      /* RtDemandLevel from the vigilance device */
    u8    doors_open;
    u8    adh_limited;       /* traction held at the adhesion limit by the slip control (finer than the lamp) */

    /* service block (T4: rt_service / rt_vigil / rt_score; zero without sim_set_service) */
    u32   clock_s;           /* service clock: seconds since local midnight of the service date */
    u8    svc_active;        /* a service is set */
    u8    svc_phase;         /* RtSvcPhase (rt_service.h): run / stopped / dwell / ready / done / failed */
    u8    svc_result;        /* RtSvcResult: 0 running, 1 complete, 2 failed (run ended) */
    u8    at_platform;       /* coaches within the platform of stop next_stop_idx */
    u8    doors;             /* RtDoorsState: 0 closed+locked, 1 released, 2 open, 3 closing */
    u8    door_side;         /* side released: 1 left, 2 right, 0 none */
    u8    depart_ready;      /* doors closed and dwell done (the conductor's ready signal) */
    u8    vigil_level;       /* RtVigilLevel: 0 off, 1 lamp, 2 buzzer, 3 brake */
    s32   next_stop_idx;     /* stop being approached or served (RtService.stop index; C/T stops), -1 none */
    s32   next_stop_dist_mm; /* its stop mark - train front (+ = ahead). The mark in use: the formation mark for
                                fixed units (rt_service_stop_s), else the .svc s_stop. Standing short of the mark
                                it stays positive (e.g. +30 m): use at_stop below for "standing at the stop" */
    u8    next_stop_side;    /* RtSvcSide of its platform */
    u8    next_stop_kind;    /* RtSvcStopKind */
    u8    at_stop;           /* T19: 1 = at stop at_stop_idx: its stop is made (doors cycle started at a commercial
                                stop, standing at a technical stop; also the service start) and the train has not
                                left its platform yet (rear past the platform end, or 400 m past the mark without
                                a platform). Stays 1 while departing, when next_stop_idx is already the next stop:
                                show stop[at_stop_idx]'s departure time while it is 1 */
    u8    at_stop_idx;       /* T19: RtService.stop index of that stop (valid while at_stop) */
    float delay_s;           /* + = late: at the last timing point / stop passed */
    s32   score_total;       /* bonus - penalties so far (rt_score.h for the details) */
    s32   score_penalty;     /* penalty points so far */
    s32   n_penalties;

    /* signalling + JKV block (T3: rt_signal.h / rt_jkv.h, docs/SIGNALS_JKV.md) */
    s32   sig_next_obj;      /* path object index of the next block signal ahead of the front, -1 none */
    s32   sig_next_dist_mm;  /* its distance from the front */
    u8    sig_next_aspect;   /* RtAspect: its main aspect (what the driver sees, not what the JKV knows) */
    u8    jkv_on;            /* JKV supervising (equipped path, not switched off) */
    u8    jkv_level;         /* RtJkvLevel: normal / warning / alarm / service / emergency */
    u8    jkv_cause;         /* RtJkvCause of the displayed target (panel text), NONE = no target */
    u8    jkv_beep;          /* RtJkvBeep: off / short / continuous */
    u8    jkv_sig_known;     /* RtJkvSigKnown (T8): does the JKV know the next block signal's current aspect?
                                0 no info since the last stop (assumes Seis) / beyond its horizon, 1 known and
                                current, 2 known but the signal changed since (e.g. cleared after the info point) */
    u8    pad_jkv[2];
    float jkv_permitted_kmh; /* red LED: permitted speed (80 km/h rule when the JKV is off) */
    float jkv_target_kmh;    /* yellow LED: target speed (0 with cause NONE = no target) */
    s32   jkv_target_dist_mm;/* red panel number: distance to the target (0 = none) */

    /* T16: control mode and EMU gauges (docs/PHYSICS.md 7). In RT_CTRL_COMBINED (Sm5) the brake pipe stays at
       5.0 bar (emergency loop) and the driver sees the brake demand and the cylinder pressure instead. */
    u8    ctrl_mode;         /* RtCtrlMode (rt_controls.h): 0 loco desk (brake valve), 1 combined controller (EMU) */
    u8    holding;           /* combined: holding brake applied (standstill without traction) */
    u8    fixed_unit;        /* the JKV train data are a fixed unit (JL fixed, PIT = units) */
    u8    n_units;           /* fixed units in the train (Sm5: 1 or 2), 0 = loco-hauled */
    float brake_demand;      /* combined: blended brake demand 0..1 (driver lever, ATP / vigilance = 1, holding) */
    float bc_avg_bar;        /* average brake cylinder pressure over all vehicles ("BC per bogie" gauge) */
    float energy_kwh;        /* traction energy at the rail since the start (kWh) */
    float regen_kwh;         /* energy returned by the electric brake at the rail (kWh, >= 0) */

    /* T22: Sm3 Pendolino - tilting speed class, body tilt, dual controller (docs/PHYSICS.md 9) */
    u8    tilt_train;        /* the train tilts (stock tilting = 1): JKV KR% 50 by default */
    u8    tilt_ok;           /* tilt system working (sim_set_tilt) */
    u8    tilt_on;           /* tilting speed class in use (tilt_ok and KR% = 50): limit_kmh / next_limit / JKV /
                                aid are the tilting limits. Lineside signs show the conventional ones (JKV only) */
    u8    pad_t22;
    s32   limit_conv_kmh;    /* conventional limit over the train for its class (= limit_kmh unless tilt_on) */
    s32   cant_mm;           /* track cant at the front, assumed from the conventional limit and the radius (display:
                                camera roll for every train); sign as radius_m (+ = left curve, right rail higher) */
    float tilt_deg;          /* tilting trains: body tilt relative to the track, 0..8 deg, + = rolls left (into a left
                                curve); above 70 km/h in canted curves while the tilt works, 5 deg/s max (display) */
    float brake_handle;      /* RT_CTRL_DUAL: the brake handle as applied (0..1), else 0 */

    u32   hash;              /* running FNV-1a hash of the physics state (replay / cross-platform check) */
} RtSimState;

void  sim_default_options(RtSimOptions *o);
/* The consist is copied (the caller's copy may go away). Returns 0 if the arena is too small or the consist
   is empty. Uses sizeof(RtSim) (~7 KB) of the arena. */
RtSim *sim_create(RtArena *arena, const RtPath *path, const RtConsistDef *consist, const RtSimOptions *opt);
void  sim_input(RtSim *sim, const RtControls *ctl);       /* sampled by every following step */
void  sim_step(RtSim *sim, int nsteps);                   /* advance nsteps x 1/60 s */
const RtSimState *sim_state(const RtSim *sim);
int   sim_events(RtSim *sim, RtEvent *out, int max);      /* pops up to max events, returns the count */
const RtPath *sim_path(const RtSim *sim);

/* ---- hooks for wave-2 modules (they are called from sim_step; the host may also drive them in tests) ---- */
/* Brake demand from a supervising system: source = RT_DSRC_ATP (JKV) or RT_DSRC_VIGIL (vigilance device),
   level = RT_DEM_NONE / RT_DEM_SERVICE (full service via BP reduction) / RT_DEM_EMERGENCY (BP vented).
   Any demand also cuts traction (the lever must return to 0 afterwards). */
void  sim_set_demand(RtSim *sim, int source, int level);
/* Doors not closed and locked -> traction interlock. */
void  sim_set_doors(RtSim *sim, int open);
/* Start a timetabled service (rt_svc.h) on this sim: the train must already stand at svc->start_s (the host
   creates the sim with start_front_mm = svc->start_s). Sets the clock, stops, doors, vigilance, scoring (T4) and
   the interlocking's stops/ghosts (T3). The service must outlive the sim. svc = 0 switches it off. */
struct RtService;
void  sim_set_service(RtSim *sim, const struct RtService *svc);

/* T22: tilt system of a tilting train: ok = 1 working (default), 0 = failed. A failure switches to the conventional
   limits at once (RT_EV_TILT; the JKV may brake if the train is now too fast). No effect on other trains. */
void  sim_set_tilt(RtSim *sim, int ok);

/* ---- T13: driving aid (read-only query; model and tunables: core/rt_aid.h, docs/SIGNALS_JKV.md 7) ---------- */
#define RT_AID_VERSION 1
enum RtAidCause { RT_AID_NONE = 0, RT_AID_LIMIT = 1, RT_AID_SIGNAL = 2, RT_AID_STOP = 3 };
typedef struct RtAid {
    s32 next_kmh;       /* target speed of the most restrictive upcoming restriction (0 = stop) */
    s32 next_dist_mm;   /* distance from the train front to it */
    s32 brake_in_mm;    /* distance to the point where a service brake must begin (<= 0: now or late); when the
                           train is at or below next_kmh: = next_dist_mm (no braking needed at this speed) */
    u8  brake_now;      /* 1 = apply the service brake now (above next_kmh and at/after the brake point) */
    u8  cause;          /* RtAidCause: 1 speed limit, 2 signal (Seis / Aja 35 / route end), 3 scheduled stop */
    u8  pad[2];
} RtAid;
/* Fills *out (zeroed when nothing is relevant) and returns 1 if there is a relevant restriction ahead. What the
   driver can see/know only: limit drops for the train's class (+ TS9), the next signal's aspect and its distant
   part (further signals as far as the JKV knows them), the next scheduled stop mark, the route end. Never changes
   the sim (no hash change); call it any time after sim_create. */
int   sim_aid(const RtSim *sim, RtAid *out);

#endif
