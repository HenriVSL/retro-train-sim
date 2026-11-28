/* rt_event.h - event queue from the sim to the front end: sounds to start/stop, messages, state changes. (T2)
   Read with sim_events(). Wave-2 modules (signal, JKV, service, vigilance) add their codes from 100 / 200 / 300 up. */
#ifndef RT_EVENT_H
#define RT_EVENT_H

#include "rt_types.h"

enum RtEventCode {
    RT_EV_NONE = 0,
    /* train (T2) */
    RT_EV_PANTO_UP = 1,        /* pantograph reached the wire */
    RT_EV_PANTO_DOWN,          /* pantograph fully down */
    RT_EV_MB_CLOSED,           /* main breaker closed (clunk) */
    RT_EV_MB_OPENED,           /* opened by the driver or because the pantograph is lowering */
    RT_EV_MB_TRIP,             /* tripped: arg = reason (RtMbTrip) */
    RT_EV_MB_REFUSED,          /* close attempt refused: arg = reason (RtMbTrip) */
    RT_EV_LINE_LOST,           /* line voltage gone (neutral section, panto down) */
    RT_EV_LINE_BACK,
    RT_EV_COMPRESSOR_ON,
    RT_EV_COMPRESSOR_OFF,
    RT_EV_SLIP_ON,             /* traction slip control active (slip lamp) */
    RT_EV_SLIP_OFF,
    RT_EV_SLIDE_ON,            /* wheel-slide protection active in braking */
    RT_EV_SLIDE_OFF,
    RT_EV_SANDER_ON,
    RT_EV_SANDER_OFF,
    RT_EV_HORN_ON,             /* arg = RtHorn tone */
    RT_EV_HORN_OFF,
    RT_EV_BRAKE_APPLY,         /* BP exhaust at the driver's valve started (hiss): arg 0 service, 1 emergency */
    RT_EV_BRAKE_RELEASE,       /* BP charging started (release) */
    RT_EV_EMERGENCY,           /* emergency brake applied: arg = RtDemandSource (0 = driver) */
    RT_EV_STOPPED,             /* train came to a standstill */
    RT_EV_MOVING,              /* train started moving: arg = +1 forward / -1 backward */
    RT_EV_LIMIT_CHANGE,        /* speed limit over the train changed: arg = new km/h */
    RT_EV_TRACTION_BLOCKED,    /* traction demanded but blocked: arg = RtTractionBlock bits. Pushed when the bits
                                  change while the lever is up, and when the lever is raised above 0 against a
                                  block (at most once per RT_TB_EV_GAP_STEPS = 1 s for raises; T8) */
    RT_EV_REVERSER_REFUSED,    /* reverser change refused (moving or lever > 0) */
    RT_EV_REVERSER,            /* reverser changed: arg = new RtReverser */
    RT_EV_PATH_END,            /* the train front passed the end of the path */
    RT_EV_ATP_BRAKE,           /* ATP/vigilance brake demand changed: arg = source * 16 + level */
    RT_EV_TILT,                /* T22: tilting speed class switched: arg 1 = on (tilt OK, JKV KR% 50), 0 = off (tilt
                                  failure or KR% 0: conventional limits, JKV and the speed limit drop at once) */
    RT_EV_TRAIN_LAST = 99
    /* 100..199 signal/interlocking (T3), 200..299 JKV (T3), 300..399 service/doors/vigilance/scoring (T4) */
};

typedef struct RtEvent {
    u32 step;       /* sim step when it happened */
    u16 code;       /* RtEventCode */
    u16 pad;
    s32 arg;
} RtEvent;

#define RT_EVQ_SIZE 128   /* power of two */

typedef struct RtEventQueue {
    RtEvent ev[RT_EVQ_SIZE];
    u32 head, tail;       /* push at head, pop at tail */
    u32 dropped;          /* oldest events dropped when the host doesn't read */
    u32 step;             /* current step stamp */
} RtEventQueue;

void rt_evq_push(RtEventQueue *q, int code, s32 arg);
int  rt_evq_pop(RtEventQueue *q, RtEvent *out);

#endif
