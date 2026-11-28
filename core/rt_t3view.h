/* rt_t3view.h - T4's read-only view of T3's signalling/JKV state (the wave-2 mini-contract, docs/TASKS.md).
   Owner: T4. The service, scoring and autopilot modules read signals and JKV ONLY through rt_t3_view(), so they
   compile before T3's fields exist (RT_T4_HAVE_T3 = 0: no signal info, JKV off) and switch to the real fields
   by setting RT_T4_HAVE_T3 to 1 once core/rt_signal.h and core/rt_jkv.h are in. */
#ifndef RT_T3VIEW_H
#define RT_T3VIEW_H

#include "rt_sim.h"

#ifndef RT_T4_HAVE_T3
#define RT_T4_HAVE_T3 1
#endif

#if RT_T4_HAVE_T3
#include "rt_signal.h"
#include "rt_jkv.h"
#endif

/* T4's own small enums (mapped from T3's RtAspect / RtJkvLevel / RtJkvCause) */
enum RtViewAspect { RT_VA_UNKNOWN = 0, RT_VA_SEIS = 1, RT_VA_AJA35 = 2, RT_VA_AJA = 3 };
enum RtViewJkv    { RT_VJ_NORMAL = 0, RT_VJ_WARNING = 1, RT_VJ_ALARM = 2, RT_VJ_SERVICE = 3, RT_VJ_EMERGENCY = 4 };
enum RtViewCause  { RT_VC_NONE = 0, RT_VC_OPASTIN = 1, RT_VC_SEIS = 2, RT_VC_VAIHDE = 3, RT_VC_NOPRAJ = 4,
                    RT_VC_VARATTU = 5 };

typedef struct RtT3View {
    s32   sig_obj;              /* path object index of the next facing train signal, -1 = none / unknown */
    s32   sig_dist_mm;
    int   sig_aspect;           /* RtViewAspect */
    int   jkv_on;
    int   jkv_level;            /* RtViewJkv */
    float jkv_permitted_kmh;    /* 0 = no JKV supervision known */
    float jkv_target_kmh;
    s32   jkv_target_dist_mm;   /* 0 = no target */
    int   jkv_cause;            /* RtViewCause */
} RtT3View;

static inline void rt_t3_view(const RtSimState *st, RtT3View *v)
{
#if RT_T4_HAVE_T3
    v->sig_obj = st->sig_next_obj;
    v->sig_dist_mm = st->sig_next_dist_mm;
    v->sig_aspect = st->sig_next_obj < 0 ? RT_VA_UNKNOWN :
                    st->sig_next_aspect == RT_ASPECT_SEIS ? RT_VA_SEIS :
                    st->sig_next_aspect == RT_ASPECT_AJA35 ? RT_VA_AJA35 : RT_VA_AJA;
    v->jkv_on = st->jkv_on;
    v->jkv_level = st->jkv_level == RT_JKV_WARNING ? RT_VJ_WARNING :
                   st->jkv_level == RT_JKV_ALARM ? RT_VJ_ALARM :
                   st->jkv_level == RT_JKV_SERVICE ? RT_VJ_SERVICE :
                   st->jkv_level == RT_JKV_EMERGENCY ? RT_VJ_EMERGENCY : RT_VJ_NORMAL;
    v->jkv_permitted_kmh = st->jkv_on ? st->jkv_permitted_kmh : 0.0f;
    v->jkv_target_kmh = st->jkv_target_kmh;
    v->jkv_target_dist_mm = st->jkv_on ? st->jkv_target_dist_mm : 0;
    v->jkv_cause = st->jkv_cause == RT_JKV_CAUSE_OPASTIN ? RT_VC_OPASTIN :
                   st->jkv_cause == RT_JKV_CAUSE_SEIS ? RT_VC_SEIS :
                   st->jkv_cause == RT_JKV_CAUSE_VAIHDE ? RT_VC_VAIHDE :
                   st->jkv_cause == RT_JKV_CAUSE_NOPRAJ ? RT_VC_NOPRAJ :
                   st->jkv_cause == RT_JKV_CAUSE_VARATTU ? RT_VC_VARATTU : RT_VC_NONE;
#else
    (void)st;
    v->sig_obj = -1;
    v->sig_dist_mm = 0;
    v->sig_aspect = RT_VA_UNKNOWN;
    v->jkv_on = 0;
    v->jkv_level = RT_VJ_NORMAL;
    v->jkv_permitted_kmh = 0.0f;
    v->jkv_target_kmh = 0.0f;
    v->jkv_target_dist_mm = 0;
    v->jkv_cause = RT_VC_NONE;
#endif
}

/* Main aspect of any signal object (T3's sim_signal_main); RT_VA_UNKNOWN without T3.
   T3 also emits RT_EV_SPAD (102, arg = object index) when the front passes a Seis without permission. */
#if RT_T4_HAVE_T3
static inline int rt_t3_signal_aspect(const RtSim *sim, u32 obj)
{
    int a = sim_signal_main(sim, obj);          /* RtAspect; SEIS for dark / unknown objects */
    return a == RT_ASPECT_SEIS ? RT_VA_SEIS : a == RT_ASPECT_AJA35 ? RT_VA_AJA35 : RT_VA_AJA;
}
#else
static inline int rt_t3_signal_aspect(const RtSim *sim, u32 obj) { (void)sim; (void)obj; return RT_VA_UNKNOWN; }
#endif

#endif
