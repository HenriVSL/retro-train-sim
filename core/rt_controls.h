/* rt_controls.h - abstract driver controls for the sim (T2). The front end (keys, joystick) and the autopilot
   both fill an RtControls and pass it with sim_input(); the sim samples it every step.

   Modelled on the VR Sr2 desk (DESIGN 4, ROLLING_STOCK E4). All fields are LEVELS (switch / lever positions)
   except `doors` (T19: a one-step command, RtDoorCmd); where a real switch acts on a change (main breaker), the sim
   detects the edge. */
#ifndef RT_CONTROLS_H
#define RT_CONTROLS_H

#include "rt_types.h"

/* Automatic train brake valve (kuljettajan jarruventtiili) positions. */
enum RtBrakeValve {
    RT_BV_RELEASE   = 0,   /* release / overcharge: fast fill, BP to 5.4 bar, decays to 5.0 in RUNNING */
    RT_BV_RUNNING   = 1,   /* ajo: BP regulated to 5.0 bar, brakes released */
    RT_BV_LAP       = 2,   /* hold: BP kept where it is (no further reduction or release) */
    RT_BV_SERVICE   = 3,   /* graduated service: BP target = 5.0 - brake_reduction_bar (self-lapping) */
    RT_BV_EMERGENCY = 4    /* hätäjarru: BP vented to 0 */
};

/* T16: the train's control mode, from the lead powered vehicle's stock file (`control = loco | combined`;
   RtSimState.ctrl_mode). The same RtControls are used in all modes:
   RT_CTRL_LOCO      Sr2 desk: lever = traction / e-brake, train brake by the driver's brake valve (brake pipe),
                     independent loco brake.
   RT_CTRL_COMBINED  EMU desk (Sm5): ONE power/brake controller. lever > 0 = traction (fraction of TE(v)); lever < 0
                     = blended brake demand, -1 = full service (~1.05 m/s2 on the Sm5): the electric (regenerative)
                     brake gives what it can, the EP friction brake fills in the rest at once. brake_valve is used
                     only for RT_BV_EMERGENCY (the controller's emergency position / the emergency button); other
                     positions, brake_reduction_bar and loco_brake are ignored. At a standstill with lever <= 0 a
                     holding brake applies (hold_brake), released by traction. ATP / vigilance service demands =
                     full service demand.
   T22 (Sm3 Pendolino; stock `control = dual`):
   RT_CTRL_DUAL      SEPARATE traction and brake handles. lever 0..+1 = the traction handle (fraction of TE(v); negative
                     values are read as 0), brake_handle 0..1 = the brake handle (blended brake demand as in COMBINED:
                     1 = full service, ~0.93 m/s2 on the Sm3). A brake handle above 0 cuts traction (lever ignored;
                     traction needs the lever back at 0 after a demand, as everywhere). Everything else as COMBINED:
                     e-brake (regenerative) first, EP fills in, brake_valve only for RT_BV_EMERGENCY, holding brake at
                     a standstill without traction, ATP / vigilance service demand = full service.
                     The front end steps the handles in notches: RT_DUAL_TRAC_NOTCHES / RT_DUAL_BRAKE_STEPS (the core
                     accepts any value in 0..1; the autopilot drives them continuously). */
enum RtCtrlMode { RT_CTRL_LOCO = 0, RT_CTRL_COMBINED = 1, RT_CTRL_DUAL = 2 };
#define RT_DUAL_TRAC_NOTCHES 8    /* traction handle: 0, 1/8 .. 8/8 (contract keys A / Z) */
#define RT_DUAL_BRAKE_STEPS  7    /* brake handle: 0 = released, EP steps 1/7 .. 7/7 = full service (keys K / M) */

/* T19: door commands (RtControls.doors). The host sends one for ONE step (a key press), then NONE; the core acts on
   every command it gets (rt_service): LEFT / RIGHT = release the doors on that side if allowed (standing still, doors
   closed and locked), else refused with RT_EV_SVC_DOORS_REFUSED (moving / busy); CLOSE = close released or open doors
   (closing chime; early-close scoring as before), ignored when they are closed or closing. Pressing the key again
   always works (was: level changes, so after an automatic close or a refused release the key did nothing). */
enum RtDoorCmd { RT_DOORCMD_NONE = 0, RT_DOORCMD_LEFT = 1, RT_DOORCMD_RIGHT = 2, RT_DOORCMD_CLOSE = 3 };

enum RtReverser { RT_REV_R = -1, RT_REV_N = 0, RT_REV_F = 1 };
enum RtHorn { RT_HORN_OFF = 0, RT_HORN_HIGH = 1, RT_HORN_LOW = 2 };

typedef struct RtControls {
    float lever;               /* combined controller: +1 = full traction, 0 = neutral, -1 = full electric brake.
                                  Traction: fraction of the TE(v) curve. Brake: fraction of the e-brake curve; the
                                  loco air brake blends in where the e-brake fades (low speed) or is unavailable.
                                  T16 RT_CTRL_COMBINED (EMU): negative = blended brake demand, -1 = full service. */
    s32   brake_valve;         /* RtBrakeValve */
    float brake_reduction_bar; /* RT_BV_SERVICE only: BP reduction 0..1.5 bar (1.5 = full service) */
    float loco_brake;          /* independent (direct) loco brake 0..1 (1 = bc_max on the loco) */
    s32   reverser;            /* RtReverser; changes are accepted only at standstill with the lever <= 0 */
    u8    panto_up;            /* 1 = raise pantograph */
    u8    main_breaker;        /* switch: 1 = closed. Closes on a 0 -> 1 change if the pantograph is up, line
                                  voltage is present and the lever is <= 0. After a trip, switch 0 then 1. */
    u8    sander;              /* 1 = sanding while held */
    u8    horn;                /* RtHorn */
    /* wave 2 (T4) inputs, carried through sim_input; the T2 sim only stores them */
    u8    vigilance_ack;       /* 1 while the vigilance (turvalaite) button is pressed */
    u8    jkv_ack;             /* 1 while the JKV acknowledge button is pressed */
    u8    doors;               /* T19: RtDoorCmd for this step (one-step command, then RT_DOORCMD_NONE) */
    u8    pad;
    float speed_hold_kmh;      /* nopeusohje (speed hold), 0 = off. Not implemented yet (reserved). */
    float brake_handle;        /* T22 RT_CTRL_DUAL only: brake handle 0..1 (1 = full service); ignored otherwise */
} RtControls;

/* Neutral, safe defaults: lever 0, valve RUNNING, reverser F, pantograph up, main breaker closed. */
void rt_controls_default(RtControls *c);

#endif
