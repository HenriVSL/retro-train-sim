/* rt_autopilot.h - a deterministic test driver (Owner: T4). It drives through RtControls only and uses only what a
   driver sees or knows:
   - the cab (RtSimState): speed, acceleration, the force/brake gauges, BP/BC pressures, traction-block lamps,
     the current speed limit over the train, the vigilance lamp, doors / ready signal, the clock;
   - the next signal's aspect and distance and the JKV display (permitted / target speed, target distance, cause)
     through rt_t3view.h;
   - route knowledge (the speed profile of the line ahead from the RtPath, like a driver's route knowledge and
     the line's speed boards) and the timetable (RtService: stops, sides, times, stop marks);
   - train knowledge from the consist (mass, tractive effort and e-brake curves, brake force), like a driver
     who knows his loco.
   Behaviour: accelerate (acceleration capped), cruise a few km/h under the limit, plan braking for limit drops,
   Seis / Aja 35 signals and JKV targets with a margin and a build-up allowance, stop at the stop mark on a
   three-part deceleration profile (air + electric brake, then electric/blended only for the last part), open
   and close doors, wait for the ready signal, the departure time and the exit signal, acknowledge the
   vigilance lamp, re-close a tripped main breaker. Running early, it lowers its cruise speed so that it passes
   the next timing points and arrives at the next stop on time, and (T16) it coasts - power off, brakes released -
   wherever coasting from here still makes every timing point and the stop on time. Both use a running-time
   estimate (T16: a forward simulation over a 100 m grid of the line's speed ceiling, braking curves, gradients,
   tractive effort and resistance), recomputed every 5 s. T16 combined control (EMU, Sm5): one controller, the
   brake side as a blended brake demand. T22 dual control (Sm3): the same, the brake demand on ctl->brake_handle and
   the traction on ctl->lever; the speed profile is the sim's (sim_path: a tilting train's tilting limits, followed
   when the tilt is switched off). All tunables: RtApConfig (docs/SERVICE.md).
   Float rules of rt_math.h apply (its output feeds the sim, so it must be bit-identical on every platform). */
#ifndef RT_AUTOPILOT_H
#define RT_AUTOPILOT_H

#include "rt_types.h"
#include "rt_path.h"
#include "rt_svc.h"
#include "rt_stock.h"
#include "rt_controls.h"

typedef struct RtSim RtSim;
struct RtSimState;

#define RT_AP_GRID_MM 100000      /* T16: running-time estimate grid, 100 m */
#define RT_AP_GRID_N  1024        /* cells (102 km ahead at most) */

typedef struct RtApConfig {
    float cruise_margin_kmh;   /* 3: cruise this much under the limit */
    float limit_decel;         /* 0.30 m/s2: planned deceleration for limit drops / Aja 35 / JKV targets */
    float react_s;             /* 3: brake build-up allowance: braking curves shifted by v x react_s */
    float limit_margin_m;      /* 40: reach the lower speed this far before the limit point */
    float stop_decel_hi;       /* 0.45 m/s2 above stop_v_lo */
    float stop_decel_lo;       /* 0.28 between stop_v_fin and stop_v_lo */
    float stop_decel_fin;      /* 0.15 below stop_v_fin */
    float stop_v_lo_kmh;       /* 45 */
    float stop_v_fin_kmh;      /* 10 */
    float stop_air_off_kmh;    /* 50: release the train brake below this speed in a stop (lever does the rest) */
    float accel_max;           /* 0.5 m/s2 */
    float k_speed;             /* 0.5 1/s: acceleration demand per m/s of speed error */
    float k_int;               /* 0.5 1/s: integrator on the acceleration error */
    float lever_rate;          /* 0.8 per s */
    float jkv_margin_kmh;      /* 2.5 under the JKV permitted speed (JKV warns at +2..3) */
    float signal_stop_m;       /* 30: stop this far before a Seis signal */
    float sight_m;             /* 600: an exit signal this close is checked before departing */
    float hold_bar;            /* 0.7: train-brake reduction that holds the train at a stop */
    s32   depart_prep_s;       /* 3: this long before the departure time (exit signal clear or out of sight) the
                                  train brake is released and the train held on the loco brake (T5) */
    float prep_loco_brake;     /* 0.5: independent loco brake that holds the train meanwhile */
    float lookahead_m;         /* 8000 */
    s32   time_slack_s;        /* aim to pass timing points this much early (T16: 5; was 15) */
    s32   stop_slack_s;        /* ... and to arrive at stops this much early (T16: 5; was 25) */
    float time_min_kmh;        /* 40: never cruise slower than this for the timetable */
    float cap_near_m;          /* 2000: timing points closer than this are no longer steered for */
    float cap_decel;           /* 0.12 m/s2: slowing down for the timetable is gentle (T16: by coasting) */
    /* T16 coasting */
    s32   coast_late_s;        /* 10: coasting may bring a timing point this much late (full points within 30 s) */
    s32   coast_early_s;       /* 20: ... or this much early (else the cruise cap: slower, on time) */
    s32   coast_early_stop_s;  /* 10: the stop at most this much earlier than stop_slack_s */
    float cap_band_kmh;        /* 4: above the cap it coasts, from cap + this it brakes (downhill) */
    float coast_floor_frac;    /* 0.65: coast down to this share of the cruise speed, then hold it */
    /* T16 combined control (EMU): stop profile decelerations for the blended brake (the IC values above are for
       the loco-hauled air brake) */
    float emu_stop_decel_hi;   /* 0.72 m/s2 (comfort: < 0.75) */
    float emu_stop_decel_lo;   /* 0.60 */
    float emu_stop_decel_fin;  /* 0.28 */
    float emu_limit_decel;     /* 0.65 */
    float emu_accel_max;       /* 1.0 m/s2 (Sm5: 1.2 [S2]) */
    float emu_cruise_margin_kmh; /* 1.5 */
    float ff_ramp_s;           /* 1.5: combined: braking feed-forward eased in over this time */
    float emu_lever_rate;      /* 1.0 per s (blended brake jerk ~1 m/s3) */
    /* T22 dual control (Sm3): the combined set, with */
    float dual_stop_decel_hi;  /* 0.68 m/s2 (clamp 0.71: the comfort limit 0.75 is not overshot) */
    float dual_lever_rate;     /* 0.7 per s (jerk ~0.6 m/s3 on the blended brake) */
} RtApConfig;

/* why the target speed is what it is (debug / CSV) */
enum RtApBind { RT_APB_CRUISE = 0, RT_APB_LIMIT, RT_APB_STOP, RT_APB_SIGNAL, RT_APB_AJA35, RT_APB_JKV,
                RT_APB_JKV_TARGET, RT_APB_HOLD };

typedef struct RtAutopilot {
    RtApConfig cfg;
    const RtPath *path;
    const RtService *svc;
    int   cls, dd;
    s32   len_mm;
    float m_eff;               /* kg */
    float te_max, p_trac;      /* N, W */
    float eb_max, p_eb;        /* N, W */
    float eb_full_ms, eb_zero_ms;
    float blend_max;           /* loco air brake force, N */
    float air_n_per_bar;       /* train air brake force per bar of brake cylinder above contact */
    float bc_contact, bc_per_red, red_max;
    float vmax_ms;
    /* dynamic */
    float lever;
    float red_bar;             /* train brake reduction commanded (0 = released) */
    float integ;               /* N */
    u32   air_hold;            /* steps since the last air change */
    u8    ack_prev;
    u8    mb_cycle;            /* main breaker re-close sequence */
    u8    holding;             /* standing with the brake applied */
    u8    pad;
    float lever_lim;           /* e-brake lever limit (eased after a wheel-slide lamp) */
    float k_brake;             /* planning decelerations x this (lowered by 0.1 per wheel slide > 1.5 s, min 0.5) */
    float d_lim, d_hi, d_lo, d_fin;
    u32   slide_steps;         /* leaky count of steps with the wheel-slide lamp lit (-1 per 4 steps off) */
    float cap_ms;              /* timetable cruise cap (0 = none), recomputed every 5 s */
    u32   steps;
    /* T16 */
    u8    combined;            /* the train has the combined controller (RT_CTRL_COMBINED) */
    u8    coast;               /* coasting allowed by the timetable (recomputed every 5 s) */
    u8    coasting;            /* coasting this step (debug) */
    u8    coast_prev;          /* coasting last step (hysteresis) */
    u8    dual;                /* T22: RT_CTRL_DUAL (Sm3): output on the traction handle + brake handle */
    u8    pad22[3];
    u32   ff_steps;            /* combined: steps a braking feed-forward has been active */
    float m_kg;                /* mass without rotating parts (gradient force) */
    float res_a, res_b, res_c; /* resistance N = a + b v + c v^2 (Davis + aero) */
    float svc_force;           /* combined: full-service brake force of the blended brake (N) */
    float est_stop_s;          /* debug: estimated arrival - timetable at the next stop (s) */
    /* T16 running-time grid (from the front to the next stop, 100 m cells): ceiling and line speed at the nodes
       (m/s), gradient deceleration of the cells (m/s2, + = uphill) */
    s32   g_n;
    s32   g_s0, g_end;
    float g_c[RT_AP_GRID_N + 1];
    float g_l[RT_AP_GRID_N + 1];
    float g_ga[RT_AP_GRID_N];
    /* debug */
    float v_tgt_kmh, a_cmd;
    int   bind;
} RtAutopilot;

void rt_autopilot_defaults(RtApConfig *c);
/* consist = the train's (for its knowledge of the loco); svc may be 0 (free run: limits only) */
void rt_autopilot_init(RtAutopilot *ap, const RtPath *path, const RtService *svc, const RtConsistDef *consist);
/* one step: read the state, write the controls (ctl keeps its other fields: panto, reverser...) */
void rt_autopilot_step(RtAutopilot *ap, const RtSim *sim, RtControls *ctl);

#endif
