/* rt_vigil.h - vigilance device (kuljettajan valvontalaite, "turvalaite"). Owner: T4.

   While the train moves faster than active_kmh, every control action resets a timer. After interval_s without one
   the turvalaite lamp lights, lamp_s later the buzzer sounds, buzzer_s after that the device demands an emergency
   brake (sim_set_demand(RT_DSRC_VIGIL, RT_DEM_EMERGENCY)). Pressing the vigilance key (RtControls.vigilance_ack,
   rising edge) or changing any control acknowledges the lamp/buzzer. After a vigilance brake the demand stays until
   the train is at a standstill and the driver acknowledges.
   Disabled by default (T2 physics tests and replays don't drive it); sim_set_service() enables it, hosts and tests
   can call rt_vigil_enable(). All times in one tunable table (RtVigilConfig, docs/SERVICE.md). */
#ifndef RT_VIGIL_H
#define RT_VIGIL_H

#include "rt_types.h"
#include "rt_controls.h"

typedef struct RtSim RtSim;

/* events 300..309 */
enum RtVigilEvent {
    RT_EV_VIGIL_LAMP = 300,      /* lamp lit (no control action for interval_s) */
    RT_EV_VIGIL_BUZZER,          /* buzzer on */
    RT_EV_VIGIL_BRAKE,           /* vigilance emergency brake demanded */
    RT_EV_VIGIL_ACK,             /* lamp/buzzer acknowledged: arg = level it was at */
    RT_EV_VIGIL_RELEASE          /* brake demand released (standstill + acknowledge) */
};

enum RtVigilLevel { RT_VIG_OFF = 0, RT_VIG_LAMP = 1, RT_VIG_BUZZER = 2, RT_VIG_BRAKE = 3 };

typedef struct RtVigilConfig {
    s32   interval_s;      /* 45: seconds without a control action before the lamp (research: 30-60 s) */
    s32   lamp_s;          /* 3: lamp alone, then the buzzer */
    s32   buzzer_s;        /* 2: buzzer, then the brake */
    float active_kmh;      /* 3: the device only runs above this speed */
} RtVigilConfig;

typedef struct RtVigilState {
    RtVigilConfig cfg;
    u8    enabled;
    u8    level;           /* RtVigilLevel */
    u8    have_prev;
    u8    pad;
    u32   idle_steps;      /* steps since the last control action (while active) */
    RtControls prev;       /* controls at the previous step (change detection) */
} RtVigilState;

void rt_vigil_defaults(RtVigilConfig *c);
void rt_vigil_init(RtVigilState *v);
void rt_vigil_enable(RtSim *sim, int on);
void rt_vigil_step(RtSim *sim);              /* pre-train hook (rt_sim.cpp) */
/* 1 if the two control sets differ in anything a driver can operate (the vigilance key counts on its rising
   edge). Shared with the autopilot tests. */
int  rt_controls_changed(const RtControls *a, const RtControls *b);

#endif
