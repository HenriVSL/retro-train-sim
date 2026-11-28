/* rt_service.h - the timetabled service: clock, stops, doors, dwell, departure handshake, delay readout. Owner: T4.

   Set up by sim_set_service(sim, &svc) (rt_sim.h; the host calls it after sim_create with the train placed at
   svc.start_s). Model (docs/SERVICE.md):
   - Clock: sim->clock_s = seconds since local midnight, from svc.start_time, + 1 every 60 steps (integer).
   - Stops: the first stop is the departure station (the train stands there ready, doors closed). Every later
     commercial (C) or technical (T) stop needs a standstill with the front near s_stop (the stop mark for our
     length) and, for C stops, the coaches on the platform (T25: the front up to arrive_short_mm 80 m short of the
     mark; the accuracy points fall off with the distance). Passing points (P) only update the delay readout.
     T25: standing at the platform but badly placed (part of the train off it, or further short): a door release is
     refused (RT_DREF_PLACE, no penalty) and rt_service_misplaced() says how far to drive; close / move / stop again
     always works.
   - Doors (RtControls.doors: 0 = closed/locked, 1 = release left, 2 = release right, acting on a change):
     release is accepted only at a standstill; on the correct side at the scheduled stop it commits the stop
     (scored) -> doors open after door_open_s -> passengers -> once the dwell is done (at least dwell_min_s open and
     the clock at/after the departure time) the conductor closes them (chime event, door_close_s) -> locked ->
     conductor_s later the ready signal: st.depart_ready = 1 and sim->depart_request = 1 (T3's interlocking may now
     clear the exit signal when the clock allows). Releasing at the wrong side or away from a platform opens them
     anyway and is penalised (rt_score). The driver may close early (doors -> 0): penalised before the dwell ends.
   - Departure: moving off from a stop ends it (penalty when before the departure time). depart_request is cleared
     when the whole train has left the platform (or 400 m past the mark without one).
   - Missed stop: the first coach runs past the platform end (+ missed_margin) without the stop being made.
   - Terminus: doors open for terminus_dwell_s -> service complete (st.svc_result = RT_SVR_COMPLETE).
   - T16 commuter formation marks (fixed-unit EMUs, Sm5): at each commercial stop the stop mark is the path's
     formation mark (STOP_MARK + RT_OBJF_FORMATION, T-273..T-275, aux = units) on that stop's platform for the
     train's number of units (1 or 2); without one the .svc s_stop (e.g. "P" at a terminus). rt_service_stop_s().
     EMU door timings (driver-only operation, wide doors): rt_service_defaults_emu(). */
#ifndef RT_SERVICE_H
#define RT_SERVICE_H

#include "rt_types.h"
#include "rt_svc.h"
#include "rt_stock.h"

typedef struct RtSim RtSim;

/* events 310..339 */
enum RtSvcEvent {
    RT_EV_SVC_ARRIVED = 310,     /* standstill at a stop (tentative until the doors are released): arg = stop index */
    RT_EV_SVC_DOORS_RELEASED,    /* arg = side (1 left, 2 right) */
    RT_EV_SVC_DOORS_REFUSED,     /* release refused: arg = RtDoorRefuse */
    RT_EV_SVC_DOORS_OPEN,        /* passengers opened the doors */
    RT_EV_SVC_DOORS_CLOSING,     /* closing chime: arg 0 conductor, 1 driver */
    RT_EV_SVC_DOORS_CLOSED,      /* closed and locked */
    RT_EV_SVC_DEPART_READY,      /* conductor's ready signal: arg = stop index */
    RT_EV_SVC_DEPARTED,          /* moved off a stop: arg = stop index */
    RT_EV_SVC_PASSED,            /* timing point passed: arg = stop index */
    RT_EV_SVC_MISSED,            /* stop missed: arg = stop index */
    RT_EV_SVC_RESTOP,            /* moved again after stopping at a stop (adjustment): arg = stop index */
    RT_EV_SVC_STOP_MADE,         /* stop committed (doors released at the right side / technical stop made) */
    RT_EV_SVC_END                /* service over: arg = RtSvcResult */
};

/* T25: RT_DREF_PLACE = standing at the next stop's platform but not placed for the stop (part of the train off the
   platform, or more than arrive_short_mm short of the mark): rt_service_misplaced() / RtServiceState.place_mm say how
   far to drive; the doors stay shut, no penalty */
enum RtDoorRefuse { RT_DREF_MOVING = 1, RT_DREF_BUSY = 2, RT_DREF_PLACE = 3 };
enum RtDoorsState { RT_DOORS_CLOSED = 0, RT_DOORS_RELEASED = 1, RT_DOORS_OPEN = 2, RT_DOORS_CLOSING = 3 };
enum RtSvcPhase {
    RT_SVP_OFF = 0,     /* no service */
    RT_SVP_RUN,         /* running towards stop[cur] */
    RT_SVP_STOPPED,     /* standing at stop[cur], stop not committed yet (doors not released) */
    RT_SVP_DWELL,       /* stop committed: doors open / closing / conductor (technical stop: waiting) */
    RT_SVP_READY,       /* ready to depart stop[cur]: doors locked, dwell done */
    RT_SVP_DONE,        /* terminus reached, service complete */
    RT_SVP_FAILED       /* run ended (SPAD...) */
};
enum RtSvcResult { RT_SVR_RUNNING = 0, RT_SVR_COMPLETE = 1, RT_SVR_FAILED = 2 };

#define RT_SVC_MAX_MARK 64   /* T16: stops with their own (formation) stop mark; later stops use s_stop */

typedef struct RtSvcConfig {
    s32 dwell_min_s;        /* 20: doors open at least this long at a commercial stop */
    s32 dwell_tech_s;       /* 10: standstill at a technical stop */
    s32 terminus_dwell_s;   /* 20: doors open at the terminus, then the service is complete */
    s32 door_open_s;        /* 3: release -> doors open */
    s32 door_close_s;       /* 5: closing chime -> locked */
    s32 conductor_s;        /* 3: locked -> ready signal */
    s32 ready_early_s;      /* 10: the ready signal comes this long before the departure time when the dwell
                               allows (T5: the dispatcher then has the exit signal clear at the departure time) */
    s32 arrive_window_mm;   /* 50000: standstill with the front this close before the mark (or past it on the
                               platform) counts as the arrival */
    s32 plat_tol_mm;        /* 2000: coaches may hang this much over a platform end */
    s32 missed_margin_mm;   /* 5000: first coach this far past the platform end = missed stop */
    s32 clear_request_mm;   /* 400000: without a platform, depart_request clears this far past the mark */
    s32 arrive_short_mm;    /* T25: 80000: commercial stop with a platform: a standstill with the passenger part on
                               the platform and the front up to this far short of the mark is the arrival (was
                               arrive_window_mm 50 m: play-test 1.1 stood 63 m short at Tikkurila and was stuck) */
} RtSvcConfig;

typedef struct RtServiceState {
    const RtService *svc;
    RtSvcConfig cfg;
    u8   active;
    u8   phase;            /* RtSvcPhase */
    u8   doors;            /* RtDoorsState */
    u8   door_side;        /* side released (1/2), 0 = none */
    u8   pad_doors;        /* (T19: was ctl_doors_prev; door commands are one-step now) */
    u8   depart_ready;
    u8   at_platform;      /* coaches within stop[cur]'s platform */
    u8   result;           /* RtSvcResult */
    u8   door_ok;          /* the current release is the scheduled one (commits the stop) */
    u8   restopped;
    u8   req_clear_pending;/* depart_request still set after leaving: clear when off the platform */
    u8   pad;
    s32  cur;              /* index of the stop being approached / served (C or T stop) */
    s32  tp;               /* index of the next timing point (P) */
    s32  left_idx;         /* stop whose depart_request is still pending a clear */
    u32  sub;              /* steps within the current clock second (0..59) */
    u32  door_steps;       /* steps in the current door state */
    u32  dwell_steps;      /* steps the doors have been open / standing at a technical stop */
    s32  arr_clock;        /* clock at the (tentative) arrival */
    u32  arr_sub;
    s32  arr_err_mm;       /* front - s_stop at the arrival (+ = past the mark) */
    float delay_s;         /* + = late, at the last timing point / stop */
    s32  coach_front_off;  /* train front -> front of the first passenger vehicle, mm */
    s32  coach_rear_off;   /* train front -> rear of the last passenger vehicle, mm */
    float vmax_kmh;        /* train maximum speed from the composition (0 = unknown) */
    s32  mark_s[RT_SVC_MAX_MARK];  /* T16: stop mark used for stop k (formation mark for fixed units, else s_stop) */
    s32  n_units;          /* T16: fixed units in the train (0 = loco-hauled) */
    s32  place_mm;         /* T25: at the last RT_DREF_PLACE refusal: drive this far (+ forward, - back) to the mark */
} RtServiceState;

void rt_service_defaults(RtSvcConfig *c);
/* T16: door timings of a fixed-unit EMU (rt_service_init uses them when every vehicle is a fixed unit):
   door_open_s 2, dwell_min_s 12, door_close_s 4, conductor_s 0 (the doors-locked lamp is the ready signal) */
void rt_service_defaults_emu(RtSvcConfig *c);
/* T16: the stop mark the train must stop at for stop k (formation mark of its unit count, else svc s_stop) */
s32  rt_service_stop_s(const RtSim *sim, int k);
/* called from sim_set_service(); svc = 0 switches the service off */
void rt_service_init(RtSim *sim, const RtService *svc);
void rt_service_step(RtSim *sim);      /* pre-train hook: clock, door controls, departure request */
void rt_service_post(RtSim *sim);      /* post-train hook: arrivals, passes, departures, state fields */
void rt_service_fail(RtSim *sim);      /* end the run (scoring: SPAD) */
const RtServiceState *rt_service_state(const RtSim *sim);
/* T25: 1 = the train is at the platform of the stop it is running to (some part of it on the platform, phase RUN)
   but not placed for the stop (passenger part off the platform, or the front more than arrive_short_mm short of the
   mark): *drive_mm = how far to drive (+ forward, - back) to the stop mark. 0 = placed (or not at that platform).
   Position only (the host checks the standstill); a door release there is refused with RT_DREF_PLACE. */
int  rt_service_misplaced(const RtSim *sim, s32 *drive_mm);

/* ---- consist from a .svc composition line (host helpers; no files touched) ---------------------------
   "Sr2 + Ed Eds ERd CEd Edo (5 coaches, max 160 km/h)" + lead "Sr2" (RtService.lead) -> sr2 ed eds erd ced edo (front to back).
   lead = a wagon name (e.g. "Edo", push-pull): the wagons in the order given with the lead one in front (the list
   is reversed if the lead is the last wagon), the loco(s) at the rear. Names are lower-cased stock file names.
   Returns the vehicle count (0 = nothing parsed). *vmax_kmh = "max N km/h" or 0. */
int rt_composition_parse(const char *composition, const char *lead, char names[][RT_NAME_LEN], int max,
                         float *vmax_kmh);
/* Nearest known stock file for an unknown vehicle type (the host warns when it uses it): electric locos -> "sr2",
   everything else -> "ed". */
const char *rt_stock_fallback(const char *name);
/* Cap the passenger vehicles' vmax at the composition's maximum speed (JKV SNJ = train max speed). */
void rt_consist_cap_vmax(RtConsistDef *c, float vmax_kmh);

#endif
