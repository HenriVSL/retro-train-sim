/* rt_score.h - scoring and the report card (Densha de Go-style stops + plain-English penalties). Owner: T4.

   Per scheduled stop (committed by rt_service): points for the distance from the stop mark, the arrival time
   against the timetable and the smoothness of the last 200 m (max deceleration, jerk, the jolt at standstill).
   Timing points passed on time give a small bonus. T16: the arrival and timing-point points peak at on time and
   fall off for early as well as late running (no reward for arriving minutes early), and a light driving-style
   (energy) score compares the energy used with a reference: the energy a train needs that runs each section between
   stops at exactly the timetable's average speed (one acceleration + resistance + height gained). Energy used =
   traction energy at the wheels - regen_credit x what the electric brake fed back. Awarded when the service is
   complete; the report also shows the coasting share (power off, brakes released). Penalties (each logged with clock, km and a reason):
   overspeed (graded by excess and duration), JKV warning/alarm/service/emergency interventions, SPAD (ends the
   run), vigilance brake, driver's emergency brake while moving, doors (wrong side / no platform / not a stop /
   closed early), departing early, missed stop, re-stopping. All weights: RtScoreConfig (docs/SERVICE.md).
   rt_score_step runs after the train every step (post-train hook); rt_service calls the rt_score_on_* hooks. */
#ifndef RT_SCORE_H
#define RT_SCORE_H

#include "rt_types.h"

typedef struct RtSim RtSim;

/* events 340..359 */
enum RtScoreEvent {
    RT_EV_SCORE_PENALTY = 340,   /* arg = penalty log index (rt_score_penalty) */
    RT_EV_SCORE_STOP,            /* arg = stop index: stop scored (rt_score_stop) */
    RT_EV_SCORE_RUN_OVER         /* arg = RtPenCode that ended the run (SPAD) */
};

enum RtPenCode {
    RT_PEN_NONE = 0,
    RT_PEN_OVERSPEED,        /* a = max excess km/h x10, b = duration s x10, c = limit km/h */
    RT_PEN_JKV_WARNING,      /* a = speed km/h x10, c = permitted km/h */
    RT_PEN_JKV_ALARM,
    RT_PEN_JKV_SERVICE,      /* JKV service-brake intervention */
    RT_PEN_JKV_EMERGENCY,
    RT_PEN_SPAD,             /* a = speed x10, c = signal object index */
    RT_PEN_VIGIL_BRAKE,      /* a = speed x10 */
    RT_PEN_EMERGENCY,        /* driver's emergency brake while moving: a = speed x10 */
    RT_PEN_DOORS_WRONG_SIDE, /* c = stop index */
    RT_PEN_DOORS_NO_PLATFORM,
    RT_PEN_DOORS_NOT_STOP,   /* at a platform where the train isn't scheduled to stop: c = stop index */
    RT_PEN_DOORS_EARLY,      /* closed before the dwell ended: a = seconds early, c = stop index */
    RT_PEN_DEPART_EARLY,     /* a = seconds early, c = stop index */
    RT_PEN_MISSED_STOP,      /* c = stop index */
    RT_PEN_RESTOP,           /* moved again after stopping: a = first stop error cm, c = stop index */
    RT_PEN_COUNT
};

#define RT_SCORE_MAX_PEN   64
#define RT_SCORE_MAX_STOPS 48

typedef struct RtPenalty {
    u32 clock_s;
    s32 s_mm;
    s32 a, b, c;
    s16 code;
    s16 points;
} RtPenalty;

typedef struct RtStopScore {
    u8   scored;           /* 1 = stop made and scored */
    u8   missed;
    u8   kind;             /* RtSvcStopKind */
    u8   pad;
    s32  err_mm;           /* front - stop mark (+ = past) */
    s32  arr_clock;        /* actual arrival (s of day), arr_sub steps */
    s32  arr_sub;
    s32  dep_clock;        /* actual departure, -1 = not yet */
    s32  arr_delta_s10;    /* arrival - timetable, s x10 */
    float max_decel;       /* in the last approach_m */
    float max_jerk;
    float final_decel;     /* deceleration in the last moving step (the stopping jolt) */
    s16  pts_acc, pts_time, pts_comfort, pts_total;
} RtStopScore;

typedef struct RtScoreConfig {
    /* stop accuracy bands (|error| <= mm -> points) */
    s32 acc_mm[6];         /* 500, 1000, 2000, 5000, 10000, 25000 */
    s32 acc_pts[6];        /* 150, 120, 100, 70, 40, 10 */
    /* arrival time bands (T16: peaked at on time). Late (or on time): arrival - timetable <= time_s[i] -> time_pts[i];
       early: timetable - arrival <= time_early_s[i] -> time_early_pts[i]; beyond the last band 0 */
    s32 time_s[4];         /* 5, 30, 60, 180 */
    s32 time_pts[4];       /* 60, 50, 30, 10 */
    s32 time_early_s[4];   /* 5, 30, 60, 120 */
    s32 time_early_pts[4]; /* 60, 50, 30, 10 */
    /* comfort: start from comfort_pts, minus for the last approach_m before the stop */
    s32 comfort_pts;       /* 50 */
    float approach_m;      /* 200 */
    float decel_soft, decel_hard;      /* 0.75, 0.95 m/s2: -10 / -20 */
    float jerk_soft, jerk_hard;        /* 0.5, 1.0 m/s3 (over 0.5 s) */
    float jolt_soft, jolt_hard;        /* 0.35, 0.6 m/s2 at the standstill */
    s32 comfort_minus_soft, comfort_minus_hard;   /* 10, 20 */
    /* timing points (T16: peaked): late <= pass_s[i] or early <= pass_early_s[i] -> pass_pts[i], else 0 */
    s32 pass_s[3];         /* 30, 60, 120 */
    s32 pass_early_s[3];   /* 30, 60, 90 */
    s32 pass_pts[3];       /* 5, 3, 1 */
    /* T16 driving style (energy): used / reference in per cent <= energy_pct[i] -> energy_pts[i], else 0; awarded at
       the end of a complete service. Coasting (moving above coast_min_kmh with no traction and no brakes) is shown */
    s32 energy_pct[4];     /* 120, 135, 155, 185 */
    s32 energy_pts[4];     /* 40, 30, 20, 10 */
    float regen_credit;    /* 0.8: share of the electric brake's energy counted back */
    float coast_min_kmh;   /* 10 */
    /* overspeed: episode above limit + tol; points = base[band] + rate[band] x seconds / 10 */
    float over_tol_kmh;    /* 2 */
    float over_band_kmh[3];/* 5, 10, 20 (bands: <=5, <=10, <=20, more) */
    s32 over_base[4];      /* 5, 15, 40, 100 */
    s32 over_rate10[4];    /* points per 10 s: 2, 5, 20, 50 */
    /* fixed penalties */
    s32 pen[RT_PEN_COUNT]; /* by RtPenCode (OVERSPEED unused) */
    s32 restop_free_mm;    /* 25000: moving again after a stop this far short is no penalty (stopped at a signal) */
    /* T13: departing early: up to depart_early_grace_s before the departure time is free; beyond it
       pen[DEPART_EARLY] + depart_early_per_s x (seconds early - grace), at most depart_early_max */
    s32 depart_early_grace_s;  /* 5 */
    s32 depart_early_per_s;    /* 2 */
    s32 depart_early_max;      /* 150 */
} RtScoreConfig;

typedef struct RtScoreState {
    RtScoreConfig cfg;
    s32  bonus, penalty;   /* totals (points) */
    s32  max_bonus;        /* the best possible bonus for this service (grade %) */
    s32  n_pen;            /* penalties logged (all) */
    RtPenalty pen[RT_SCORE_MAX_PEN];   /* first RT_SCORE_MAX_PEN of them */
    s32  n_pass_ok, n_pass;   /* timing points passed with full points / all passed */
    s32  pass_bonus;          /* T16: points from timing points */
    /* T16 driving style */
    u32  run_steps;           /* moving above coast_min_kmh in the RUN phase */
    u32  coast_steps;         /* ... of which coasting */
    s32  coast_pml;           /* coasting share, per mille */
    s32  energy_pct;          /* energy used / reference, per cent (final once awarded) */
    s32  energy_bonus;        /* points awarded (at the service end) */
    u8   energy_done;
    u8   pad16[3];
    float energy_kwh, regen_kwh;   /* at the rail (copied from the state) */
    float energy_used_kwh;    /* energy_kwh - regen_credit x regen_kwh */
    float energy_ref_kwh;     /* the reference for this service and train (rt_score_init) */
    RtStopScore stop[RT_SCORE_MAX_STOPS];
    u8   run_over;         /* SPAD etc.: RtPenCode */
    u8   in_over;          /* overspeed episode running */
    u8   prev_jkv;
    u8   prev_emerg;
    u8   prev_vigil;
    u8   pad[3];
    /* overspeed episode */
    float over_max;        /* max excess km/h */
    u32  over_steps;
    s32  over_limit;
    u32  over_clock;
    s32  over_s_mm;
    /* SPAD watch: the next signal last step */
    s32  sig_obj;
    s32  sig_dist_mm;
    int  sig_aspect;
    /* approach tracker for the next stop */
    s32  appr_stop;
    float appr_max_decel, appr_max_jerk, appr_last_decel, appr_a_prev;
    u32  appr_samples;
    u32  steps;
} RtScoreState;

void rt_score_defaults(RtScoreConfig *c);
void rt_score_init(RtSim *sim);                /* called by rt_service_init (needs the service) */
void rt_score_step(RtSim *sim);                /* post-train hook */
/* hooks from rt_service */
void rt_score_on_stop(RtSim *sim, int idx, s32 err_mm, s32 arr_clock, s32 arr_sub);
void rt_score_on_pass(RtSim *sim, int idx, float delay_s);
void rt_score_on_depart(RtSim *sim, int idx);
void rt_score_add(RtSim *sim, int code, s32 a, s32 b, s32 c);   /* fixed-weight penalty */
/* T16 band lookups (tests, front end): arrival points for delta (s x10, + = late), timing-point points for delay
   (s, + = late), energy points for used / reference in per cent */
s32  rt_score_time_pts(const RtScoreConfig *c, s32 delta_s10);
s32  rt_score_pass_pts(const RtScoreConfig *c, float delay_s);
s32  rt_score_energy_pts(const RtScoreConfig *c, s32 pct);

/* ---- host API (front end, simcli) ---- */
const RtScoreState *rt_score_state(const RtSim *sim);
/* plain-English reason for one penalty, e.g. "Overspeed: 8.5 km/h over the 120 km/h limit for 12.0 s" */
int  rt_penalty_text(const RtSim *sim, const RtPenalty *p, char *buf, int size);
/* total points (bonus - penalties), percent of the best possible and the grade letter (S A B C D F) */
s32  rt_score_total(const RtSim *sim);
int  rt_score_percent(const RtSim *sim);
char rt_score_grade(const RtSim *sim);
/* the whole report card as text (lines end with \n). Returns the length written (truncated at size - 1). */
int  rt_report_card(const RtSim *sim, char *buf, int size);
/* small text helpers (no stdio in the core), also used by the report */
int  rt_fmt_clock(char *buf, int size, s32 clock_s);   /* "HH:MM:SS" */

#endif
