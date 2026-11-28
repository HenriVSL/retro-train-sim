/* rt_sim_int.h - the RtSim struct. INTERNAL to the core: front ends use rt_sim.h only. (T2)
   Wave-2 modules (rt_signal / rt_jkv / rt_service / rt_vigil) get a pointer to RtSim and may read `train`
   (position, speed, pressures) and `path`; they act on the train only through sim_set_demand / sim_set_doors
   and report through the event queue (rt_evq_push(&sim->evq, ...)). Add their state structs here as members
   and call their step functions from sim_step (see the marked places in rt_sim.cpp). */
#ifndef RT_SIM_INT_H
#define RT_SIM_INT_H

#include "rt_sim.h"
#include "rt_train.h"
#include "rt_service.h"     /* T4 */
#include "rt_vigil.h"       /* T4 */
#include "rt_score.h"       /* T4 */

struct RtSim {
    const RtPath *path;
    RtConsistDef  consist;      /* own copy; train.veh[].def points here */
    RtSimOptions  opt;
    RtControls    ctl;          /* last sim_input */
    RtTrain       train;
    RtEventQueue  evq;
    RtSimState    st;
    u32           step;
    u32           hash;
    s32           limit_prev;
    s32           double_deck;
    /* wave 2: RtSignalState sig; RtJkvState jkv; RtServiceState svc; RtVigilState vigil; */
    /* T4: service, vigilance, scoring (rt_service.h, rt_vigil.h, rt_score.h) */
    RtServiceState service;
    RtVigilState  vigil;
    RtScoreState  score;
    u32           clock_s;        /* service clock, s since local midnight (mini-contract; T3 reads it) */
    u8            depart_request; /* 1 = ready to leave the current stop (mini-contract; T3's exit signals) */
    u8            pad_t4[3];
    u32           ev_mark;        /* event queue head at the start of the step (rt_score scans this step's events) */
    /* T3: interlocking + ghosts, JKV (rt_signal.h, rt_jkv.h) */
    RtSignalState sig;
    RtJkvState    jkv;
};

#endif
