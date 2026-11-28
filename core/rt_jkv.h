/* rt_jkv.h - JKV (Ebicab 900-based ATP) supervision (T3). Model, curves and the tunable table:
   docs/SIGNALS_JKV.md; tunables at the top of rt_jkv.cpp.

   - Point-based: the JKV learns signal aspects and the speed profile only when the train front passes a balise
     group (or the virtual info point 10 m before a block signal that has no linked group in the data). Each info
     point tells everything up to the next info point + the information distance (1000 / 2400 / 3600 m by line
     speed); signals up to and including the first Seis. After a standstill the JKV assumes the next block signal
     shows Seis until the next info point.
   - Targets: Seis (0 km/h at the signal, supervision speed 10 km/h within 200 m, else 35), Aja 35 (switch speed
     at the first diverging switch), speed-limit drops for the train's class (+ TS9 for double-deck), the path
     end / buffer stops. Ceiling: line limit over the train length, SNJ, 50 after passing Seis with permission
     (until a proceed aspect), 80 when JKV is off / unequipped.
   - Curves from one deceleration (train data + gradient): permitted = service-brake start curve; warning, alarm,
     service intervention (released below the warning limit), emergency (curve or SPAD).
   - Without balise groups on the path (synthetic test paths) the JKV is unequipped: off, no interventions.
   - Info mode (T9, host setting, sim_jkv_set_mode): REALISTIC (default) = the point-based behaviour above;
     HELPFUL = every step the JKV knows the current aspects of the signals within its information distance from the
     front (up to the first Seis, always at least the next signal), as if every change reached it at once (like a
     continuous cab-signal system), and it never assumes Seis after a standstill. Info points are still read
     (events), they just add nothing. For new players: a signal that clears releases the JKV target at once.
     T13 preview (HELPFUL only): the horizon is max(information distance, braking distance to 0 at the current speed
     with the JKV deceleration + 60 s at the current speed), at least 5 km (at most 15 km), and every known target is
     displayed at once (yellow LED, cause, distance: the most restrictive by its permitted curve). The permitted curve
     and the supervision are unchanged (they start at the real braking point). */
#ifndef RT_JKV_H
#define RT_JKV_H

#include "rt_types.h"

struct RtSim;

enum RtJkvLevel { RT_JKV_NORMAL = 0, RT_JKV_WARNING = 1, RT_JKV_ALARM = 2, RT_JKV_SERVICE = 3, RT_JKV_EMERGENCY = 4 };
enum RtJkvCause {          /* panel text */
    RT_JKV_CAUSE_NONE = 0,
    RT_JKV_CAUSE_OPASTIN,  /* "opastin": Seis signal ahead, not yet in the section just before it */
    RT_JKV_CAUSE_SEIS,     /* "seis": within 200 m of a Seis signal / the end of the route */
    RT_JKV_CAUSE_VAIHDE,   /* "vaihde": diverging switch (Aja 35 or a switch speed limit) */
    RT_JKV_CAUSE_NOPRAJ,   /* "nop.raj.": speed restriction */
    RT_JKV_CAUSE_VARATTU   /* "varattu": Seis because the block ahead is occupied by a train (simplification) */
};
enum RtJkvBeep { RT_JKV_BEEP_OFF = 0, RT_JKV_BEEP_SHORT = 1, RT_JKV_BEEP_CONT = 2 };
/* information mode (T9): see the header comment; sim_jkv_set_mode() */
enum RtJkvMode { RT_JKV_MODE_REALISTIC = 0, RT_JKV_MODE_HELPFUL = 1 };
/* RtSimState.jkv_sig_known (T8): the JKV's knowledge of the next block signal ahead of the front */
enum RtJkvSigKnown {
    RT_JKV_SIG_UNKNOWN = 0,  /* not read since the last standstill (the JKV assumes Seis) or not yet in its horizon;
                                also when the JKV is off */
    RT_JKV_SIG_KNOWN = 1,    /* read at an info point and still the signal's current aspect (or no signal ahead) */
    RT_JKV_SIG_STALE = 2     /* read, but the signal changed since: the JKV still uses the old aspect until the
                                next info point (e.g. a Seis that cleared after the train passed the group) */
};

/* events 200..299 */
enum RtJkvEvent {
    RT_EV_JKV_WARNING = 200,     /* speed over the warning limit (beep): arg = permitted km/h */
    RT_EV_JKV_ALARM,             /* over the alarm limit (continuous beep, brake!): arg = permitted km/h */
    RT_EV_JKV_INTERVENTION,      /* JKV service brake: arg = permitted km/h */
    RT_EV_JKV_RELEASE,           /* service brake released (speed below the warning limit) */
    RT_EV_JKV_EMERGENCY,         /* JKV emergency brake: arg 0 = emergency curve, 1 = SPAD */
    RT_EV_JKV_EMERG_RELEASE,     /* emergency released at standstill (ack / permission) */
    RT_EV_JKV_NEW_TARGET,        /* displayed target changed: arg = cause * 1024 + target km/h */
    RT_EV_JKV_INFO,              /* info point read: arg = balise group object index, -1 = virtual point */
    RT_EV_JKV_PERMIT,            /* permission to pass Seis accepted */
    RT_EV_JKV_ONOFF,             /* JKV switched on (arg 1) / off (arg 0) */
    RT_EV_JKV_LAST = 299
};

/* JKV train data entry (junatiedot, RULES B5). Defaults from the consist; the host may override.
   T16 fixed units (EMUs, stock `fixed_unit = 1`, Sm5): JL = RT_JKV_JL_FIXED, the unit's braking data are stored in
   the unit (stock `jkv_decel_ms2`), PIT = the number of units (1 or 2), PAI and JP are 0 (not entered). */
#define RT_JKV_JL_FIXED 3
typedef struct RtJkvTrainData {
    s32 jl;          /* brake type RtBrakeType (R / P / G), or RT_JKV_JL_FIXED (T16: fixed unit) */
    s32 snj_kmh;     /* train max speed */
    s32 pit_m;       /* length (m); JL fixed: the number of units */
    s32 pai_t;       /* mass (0 for a fixed unit) */
    s32 jp_t;        /* brake weight (0 for a fixed unit) */
    s32 kr_pct;      /* 50 = tilting active (T22: default for a tilting train): the JKV supervises the tilting
                        speed class (rt_pathx.h) while the tilt works; 0 = conventional limits */
} RtJkvTrainData;

typedef struct RtJkvInfoPt {
    s32 s;
    s16 obj;         /* balise group object, -1 = virtual point before a block signal */
    s16 pad;
} RtJkvInfoPt;

typedef struct RtJkvState {
    u8   equipped;   /* path has balise groups */
    u8   on;
    u8   level;      /* RtJkvLevel */
    u8   cause;      /* displayed target's cause */
    u8   beep;
    u8   permit;     /* driver has permission to pass a Seis */
    u8   seis50;     /* passed Seis with permission: 50 km/h until a proceed aspect */
    u8   emerg_spad; /* the emergency came from a SPAD (release needs a permission) */
    u8   assume_seis;/* after a standstill: next block signal = Seis until the next info point */
    u8   stood;
    u8   host_off;   /* host switched the JKV off */
    u8   in_area;    /* between JKV_START / JKV_END boards (1 when the path has none) */
    u8   demand;     /* RtDemandLevel last sent with sim_set_demand */
    u8   mode;       /* RtJkvMode (T9): REALISTIC point-based info, HELPFUL continuous info */
    u8   pad[2];
    s32  prev_front;
    u32  n_info;
    RtJkvInfoPt *info;
    u32  info_cur;   /* first info point ahead of the front */
    u8  *known;      /* per block signal: 0 unknown, 1 + RtAspect learnt */
    s32  known_until;
    RtJkvTrainData td;
    float decel;     /* m/s2 from the train data (level track) */
    float permitted; /* km/h */
    float ceiling;
    float target_kmh;
    s32  target_s;   /* displayed target position, -1 none */
    s32  tgt_key;    /* last displayed target (event) */
    u32  beep_steps;
    u32  objcur;     /* next path object for JKV_START / JKV_END */
    /* T16 fixed units */
    float fixed_decel;   /* the unit's stored braking deceleration (0 = not a fixed unit) */
    s32  unit_len_mm;    /* one unit's length (PIT = units x this) */
    s32  pit_mm;         /* train length used for the ceiling (from PIT) */
} RtJkvState;

/* core hooks (rt_sim.cpp) */
int  rt_jkv_init(struct RtSim *sim, RtArena *a);
void rt_jkv_step(struct RtSim *sim);           /* pre-train, after rt_signal_step */
void rt_jkv_fill_state(struct RtSim *sim);
u32  rt_jkv_hash(const struct RtSim *sim, u32 h);
/* T19: how far ahead of the front the JKV (either mode) can know signal aspects now or in the next steps (mm): the
   known horizon, the information distance read at the next info point (REALISTIC), the HELPFUL preview at
   max(v, line limit) (braking distance + 60 s, >= 5 km). The dispatcher sets routes beyond it (rt_signal). */
s32  rt_jkv_horizon_mm(const struct RtSim *sim);
float rt_jkv_decel(const RtJkvTrainData *td);  /* m/s2 on level track (tests); R/P/G brake weight table */
float sim_jkv_decel(const struct RtSim *sim);  /* T16: the deceleration in use (fixed unit: its stored data) */
float rt_jkv_curve_kmh(float vt_kmh, float d_m, float a);   /* sqrt(vt^2 + 2 a d), km/h (tests) */

/* ---- host API ---------------------------------------------------------------------------------------- */
void sim_jkv_get_train_data(const struct RtSim *sim, RtJkvTrainData *out);
void sim_jkv_set_train_data(struct RtSim *sim, const RtJkvTrainData *td);   /* e.g. from the entry screen */
/* Traffic control's permission to pass the next Seis signal (also releases a SPAD emergency at standstill).
   After passing Seis with it: 50 km/h until a signal showing a proceed aspect is passed. */
void sim_jkv_permit_seis(struct RtSim *sim);
/* T8: is asking traffic control for that permission meaningful now? THE rule the front end uses for its key:
   the train is at a standstill (< 0.5 km/h) and either the next block signal ahead shows Seis within
   RT_PERMIT_NEAR_MM, or the JKV holds a SPAD emergency. Returns RT_PERMIT_NO (0), RT_PERMIT_AT_SEIS (1) or
   RT_PERMIT_AFTER_SPAD (2); 0 also when a permission is already pending. sim_seis_permit_why_not() tells why
   not (RtPermitWhy) for the driver's message. Neither changes the sim. */
#define RT_PERMIT_NEAR_MM 600000
enum RtPermitCan { RT_PERMIT_NO = 0, RT_PERMIT_AT_SEIS = 1, RT_PERMIT_AFTER_SPAD = 2 };
enum RtPermitWhy { RT_PERMIT_WHY_OK = 0, RT_PERMIT_WHY_MOVING = 1, RT_PERMIT_WHY_NO_SEIS = 2,
                   RT_PERMIT_WHY_PENDING = 3 };
int  sim_can_request_seis_permit(const struct RtSim *sim);
int  sim_seis_permit_why_not(const struct RtSim *sim);
/* JKV unit on/off (off = no supervision, 80 km/h rule shown as permitted speed). */
void sim_jkv_enable(struct RtSim *sim, int on);
/* T9: information mode RT_JKV_MODE_REALISTIC (default after sim_create) or RT_JKV_MODE_HELPFUL; may be changed at
   any time (switching to HELPFUL drops an assumed Seis at once). Changes the sim (replay hashes differ by mode). */
void sim_jkv_set_mode(struct RtSim *sim, int mode);
int  sim_jkv_mode(const struct RtSim *sim);

#endif
