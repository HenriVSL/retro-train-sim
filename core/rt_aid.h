/* rt_aid.h - driving aid (T13): "next restriction + where to start braking" for the driver's display.
   The API (RtAid, sim_aid, RT_AID_VERSION, RtAidCause) is in rt_sim.h; this header holds the core-internal helpers
   and documents the model. Read-only: sim_aid never changes the sim (no effect on the step or the hashes).

   What the aid knows (what the driver can see or knows, no more):
   - speed-limit drops ahead for the train's class (+ TS9 for double-deck stock), from the line's speed profile
     (route knowledge + speed boards), within the horizon;
   - the next block signal's current aspect (the driver sees it or its distant signal): Seis -> 0 at the signal,
     Aja 35 -> the switch speed at its first diverging switch; its distant part (Odota seis / Odota aja 35) tells
     the aspect of the signal after it; further signals only as far as the JKV knows them (rt_jkv known[]), up to
     the first Seis; an Aja 35 signal just passed whose switch is still ahead;
   - the next scheduled stop mark (C/T stop, while running towards it) -> 0 at the mark;
   - the end of the path (route end) -> 0.
   Relevance: a restriction counts when its speed is below the reference speed v_ref = max(current speed, line
   limit at the front for the class incl. TS9, capped at the train's max speed). Among the relevant ones the one
   whose brake point comes first at v_ref wins (ties: the lower speed).
   Brake point: the distance needed at the CURRENT speed v to get down to the target speed with a SERVICE brake:
       need = (v^2 - vt^2) / (2 a) + v x (t_build + t_margin)
   a = planning deceleration from the train data: full-service friction brake force of every vehicle (brake_kn x
   (bc_service - contact) / (bc_max - contact)) / effective mass (incl. load and rotating mass) x plan_frac 0.85,
   clamped 0.2..0.95 m/s2 (IC Sr2 + 7 coaches: ~0.51; Sm5: 0.88), minus the mean downhill of the braking zone
   (energy: g x height drop / zone length; no credit uphill), floor 0.1. t_build = brake build-up by the train's worst
   brake type (R 5 / P 8 / G 15 s), t_margin = 10 s. T19: a train whose every vehicle has the EP brake (Sm5) builds up
   in 1.5 s and plans with a 3.5 s margin (commuter speeds: 10 s was ~300 m too early at 120 km/h). The electric
   brake is not counted (margin).
   brake_in_mm = distance to the brake point (target distance - need) at the current speed; when the train is at or
   below the target speed it is the target distance itself (no braking needed now). brake_now = 1 when the train is
   above the target speed and brake_in <= 0, and also while the train is already decelerating (accel <= -0.1 m/s2)
   and brake_in < v x t_hold (t_hold = t_build; EP: t_build + t_margin = 5 s) (no flicker while the driver brakes on the curve: braking at the planning deceleration
   from the brake point keeps it on down to ~120 km/h from 160; a train already braking gently sees it up to
   t_build seconds before the point).
   Float rules of rt_math.h apply (same numbers on the Mac and VC6). */
#ifndef RT_AID_H
#define RT_AID_H

#include "rt_types.h"

struct RtSim;

typedef struct RtAidTune {
    float plan_frac;          /* 0.85 of the full-service friction deceleration */
    float decel_min, decel_max;   /* 0.2, 0.8 m/s2 */
    float decel_floor;        /* 0.1 after the gradient */
    float t_build_r, t_build_p, t_build_g;   /* 5, 8, 15 s brake build-up by brake type */
    float t_margin_s;         /* 10 s */
    float t_build_ep, t_margin_ep;   /* T19: 1.5 s, 3.5 s when every vehicle has the EP brake (Sm5) */
    float horizon_s;          /* 60 s: horizon = max(horizon_min, need(v_ref -> 0) + v_ref x horizon_s) */
    s32   horizon_min_mm;     /* 5 km */
    s32   horizon_max_mm;     /* 15 km */
    float braking_ms2;        /* -0.1: accel at or below this = the train is braking (brake_now hysteresis) */
} RtAidTune;

extern const RtAidTune rt_aid_tune;

/* planning service deceleration on level track (m/s2) and brake build-up time (s) for this train (tests) */
float rt_aid_plan_decel(const struct RtSim *sim);
float rt_aid_build_s(const struct RtSim *sim);
float rt_aid_margin_s(const struct RtSim *sim);   /* T19: t_margin (EP: t_margin_ep) */

#endif
