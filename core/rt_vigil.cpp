/* rt_vigil.cpp - vigilance device (see rt_vigil.h). Owner: T4. Integer step timers: deterministic everywhere. */
#include "rt_sim_int.h"
#include "rt_math.h"
#include <string.h>

void rt_vigil_defaults(RtVigilConfig *c)
{
    c->interval_s = 45;
    c->lamp_s = 3;
    c->buzzer_s = 2;
    c->active_kmh = 3.0f;
}

void rt_vigil_init(RtVigilState *v)
{
    memset(v, 0, sizeof(*v));
    rt_vigil_defaults(&v->cfg);
}

void rt_vigil_enable(RtSim *sim, int on)
{
    RtVigilState *v = &sim->vigil;
    v->enabled = (u8)(on != 0);
    v->idle_steps = 0;
    v->have_prev = 0;
    if (!on && v->level != RT_VIG_OFF) {
        v->level = RT_VIG_OFF;
        sim_set_demand(sim, RT_DSRC_VIGIL, RT_DEM_NONE);
    }
    sim->st.vigil_level = v->level;
}

int rt_controls_changed(const RtControls *a, const RtControls *b)
{
    if (a->lever != b->lever) return 1;
    if (a->brake_valve != b->brake_valve) return 1;
    if (a->brake_reduction_bar != b->brake_reduction_bar) return 1;
    if (a->loco_brake != b->loco_brake) return 1;
    if (a->reverser != b->reverser) return 1;
    if (a->panto_up != b->panto_up || a->main_breaker != b->main_breaker) return 1;
    if (a->sander != b->sander || a->horn != b->horn || a->doors != b->doors) return 1;
    if (a->jkv_ack != b->jkv_ack && a->jkv_ack) return 1;
    if (a->vigilance_ack != b->vigilance_ack && a->vigilance_ack) return 1;
    if (a->speed_hold_kmh != b->speed_hold_kmh) return 1;
    return 0;
}

void rt_vigil_step(RtSim *sim)
{
    RtVigilState *v = &sim->vigil;
    const RtControls *c = &sim->ctl;
    u32 t_lamp, t_buzz, t_brake;
    int action, moving;
    float kmh;

    if (!v->enabled) { sim->st.vigil_level = RT_VIG_OFF; return; }
    action = v->have_prev ? rt_controls_changed(c, &v->prev) : 0;
    v->prev = *c;
    v->have_prev = 1;

    kmh = rt_absf(sim->train.v);
    kmh = kmh * RT_MS2KMH;
    moving = kmh >= v->cfg.active_kmh;

    t_lamp = (u32)v->cfg.interval_s * RT_STEPS_PER_S;
    t_buzz = t_lamp + (u32)v->cfg.lamp_s * RT_STEPS_PER_S;
    t_brake = t_buzz + (u32)v->cfg.buzzer_s * RT_STEPS_PER_S;

    if (v->level == RT_VIG_BRAKE) {
        /* brake stays applied until standstill + an acknowledgement */
        if (sim->train.v == 0.0f && action) {
            v->level = RT_VIG_OFF;
            v->idle_steps = 0;
            sim_set_demand(sim, RT_DSRC_VIGIL, RT_DEM_NONE);
            rt_evq_push(&sim->evq, RT_EV_VIGIL_RELEASE, 0);
        }
        sim->st.vigil_level = v->level;
        return;
    }
    if (action || !moving) {
        if (v->level != RT_VIG_OFF && action) rt_evq_push(&sim->evq, RT_EV_VIGIL_ACK, v->level);
        v->level = RT_VIG_OFF;
        v->idle_steps = 0;
        sim->st.vigil_level = v->level;
        return;
    }
    v->idle_steps++;
    if (v->idle_steps >= t_brake) {
        v->level = RT_VIG_BRAKE;
        sim_set_demand(sim, RT_DSRC_VIGIL, RT_DEM_EMERGENCY);
        rt_evq_push(&sim->evq, RT_EV_VIGIL_BRAKE, 0);
    } else if (v->idle_steps >= t_buzz) {
        if (v->level != RT_VIG_BUZZER) { v->level = RT_VIG_BUZZER; rt_evq_push(&sim->evq, RT_EV_VIGIL_BUZZER, 0); }
    } else if (v->idle_steps >= t_lamp) {
        if (v->level != RT_VIG_LAMP) { v->level = RT_VIG_LAMP; rt_evq_push(&sim->evq, RT_EV_VIGIL_LAMP, 0); }
    }
    sim->st.vigil_level = v->level;
}
