/* rt_sim.cpp - the sim API (rt_sim.h): owns the train, the event queue and (later) the wave-2 modules. (T2) */
#include "rt_sim_int.h"
#include "rt_pathx.h"
#include "rt_math.h"
#include <string.h>

/* ---- event queue -------------------------------------------------------------------------------- */
void rt_evq_push(RtEventQueue *q, int code, s32 arg)
{
    RtEvent *e;
    if (q->head - q->tail >= RT_EVQ_SIZE) { q->tail++; q->dropped++; }   /* full: drop the oldest */
    e = &q->ev[q->head & (RT_EVQ_SIZE - 1)];
    e->step = q->step;
    e->code = (u16)code;
    e->pad = 0;
    e->arg = arg;
    q->head++;
}

int rt_evq_pop(RtEventQueue *q, RtEvent *out)
{
    if (q->tail == q->head) return 0;
    *out = q->ev[q->tail & (RT_EVQ_SIZE - 1)];
    q->tail++;
    return 1;
}

/* ---- controls ----------------------------------------------------------------------------------- */
void rt_controls_default(RtControls *c)
{
    memset(c, 0, sizeof(*c));
    c->brake_valve = RT_BV_RUNNING;
    c->reverser = RT_REV_F;
    c->panto_up = 1;
    c->main_breaker = 1;
}

/* ---- hash --------------------------------------------------------------------------------------- */
static u32 fnv_u32(u32 h, u32 x)
{
    int i;
    for (i = 0; i < 4; i++) { h ^= (x >> (i * 8)) & 0xFFu; h *= 16777619u; }
    return h;
}
static u32 fnv_f(u32 h, float f)
{
    u32 x;
    memcpy(&x, &f, 4);
    return fnv_u32(h, x);
}

/* ---- API ---------------------------------------------------------------------------------------- */
void sim_default_options(RtSimOptions *o)
{
    memset(o, 0, sizeof(*o));
    o->start_front_mm = -1;
    o->ready = 1;
    o->air_density = 1.2f;
}

static void update_state(RtSim *sim)
{
    RtSimState *st = &sim->st;
    const RtTrain *t = &sim->train;
    s32 rear = t->s_front - t->len_mm, snext = 0;
    int lim, lim_dd, knext = 0, cls = sim->consist.speed_class;

    st->step = sim->step;
    st->t_s = (float)sim->step * RT_DT;
    st->s_front_mm = t->s_front;
    st->s_rear_mm = rear;
    st->odo_mm = t->odo_mm;
    st->v_ms = t->v;
    st->speed_kmh = rt_absf(t->v) * RT_MS2KMH;
    st->accel_ms2 = t->v > 0.0f ? t->a : (t->v < 0.0f ? -t->a : 0.0f);
    st->te_kn = t->te_n * 0.001f;
    st->eb_kn = t->eb_n * 0.001f;
    st->force_kn = st->te_kn - st->eb_kn;
    st->air_brake_kn = t->airbrake_n * 0.001f;
    st->resist_kn = t->res_n * 0.001f;
    st->grade_kn = t->grav_n * 0.001f;
    st->te_avail_kn = t->te_avail_n * 0.001f;
    st->power_kw = t->power_kw;

    st->mr_bar = t->mr_bar;
    st->er_bar = t->er_bar;
    st->bp_bar = t->bp_head;
    st->bp_rear_bar = t->veh[t->n - 1].bp_bar;
    st->bc_loco_bar = t->loco >= 0 ? t->bc_loco_bar : t->veh[0].bc_bar;
    st->bc_train_bar = rt_train_bc_coaches(t);
    st->bc_rear_bar = t->veh[t->n - 1].bc_bar;
    st->compressor = t->compressor;
    st->emergency = t->emerg_active;
    st->slip = t->slip;
    st->slide = t->slide;
    st->sanding = t->sanding;
    st->horn = t->horn;

    st->panto = (u8)t->panto;
    st->main_breaker = t->mb;
    st->line_ok = t->line_ok;
    st->in_neutral = t->in_neutral;
    st->line_kv = t->line_kv;
    st->line_a = t->line_a;

    st->reverser = t->reverser;
    st->brake_valve = t->bv_eff;
    st->lever = sim->ctl.lever;
    st->trac_block = t->trac_block;

    /* speed limits: the train's class over its whole length; double-deck stock also obeys TS9 */
    lim = rt_path_speed_min_kmh(sim->path, rear, t->s_front, cls);
    if (sim->double_deck) {
        lim_dd = rt_path_speed_min_kmh(sim->path, rear, t->s_front, RT_SPD_TS9);
        if (lim_dd > 0 && (lim == 0 || lim_dd < lim)) lim = lim_dd;
    }
    st->limit_kmh = lim;
    st->limit_front_kmh = rt_path_speed_kmh(sim->path, t->s_front, cls);
    if (rt_path_next_speed_change(sim->path, t->s_front, cls, 5000000, &snext, &knext)) {
        st->next_limit_kmh = knext;
        st->next_limit_dist_mm = snext - t->s_front;
    } else {
        st->next_limit_kmh = 0;
        st->next_limit_dist_mm = 0;
    }
    st->grade_permille = rt_path_grade(sim->path, t->s_front);
    st->radius_m = rt_path_radius(sim->path, t->s_front);

    st->atp_demand = t->demand[RT_DSRC_ATP];
    st->vigil_demand = t->demand[RT_DSRC_VIGIL];
    st->doors_open = t->doors_open;
    st->adh_limited = t->adh_lim;
    st->ctrl_mode = t->dual ? (u8)RT_CTRL_DUAL : t->combined;   /* T16, T22 */
    st->holding = t->holding;
    st->brake_demand = t->brake_dem;
    st->bc_avg_bar = rt_train_bc_avg(t);
    /* T22 */
    st->tilt_train = sim->tilt_train;
    st->tilt_ok = sim->tilt_ok;
    st->tilt_on = sim->tilt_on;
    st->limit_conv_kmh = lim;
    if (sim->tilt_train) {
        st->limit_conv_kmh = rt_path_speed_min_kmh(&sim->path_conv, rear, t->s_front, cls);
        if (sim->double_deck) {
            lim_dd = rt_path_speed_min_kmh(&sim->path_conv, rear, t->s_front, RT_SPD_TS9);
            if (lim_dd > 0 && (st->limit_conv_kmh == 0 || lim_dd < st->limit_conv_kmh)) st->limit_conv_kmh = lim_dd;
        }
    }
    st->tilt_deg = sim->tilt_deg;
    st->brake_handle = t->dual ? rt_clampf(sim->ctl.brake_handle, 0.0f, 1.0f) : 0.0f;
    {
        int vc = rt_path_speed_kmh(sim->path_in, t->s_front, cls), d;
        d = rt_path_cant_mm(vc, st->radius_m);
        st->cant_mm = st->radius_m < 0 ? -d : d;
    }
    st->hash = sim->hash;
    rt_signal_fill_state(sim);     /* T3 */
    rt_jkv_fill_state(sim);        /* T3 */
}

/* ---- T22: tilting ----------------------------------------------------------------------------------- */
void rt_sim_tilt_update(RtSim *sim, int quiet)
{
    u8 on;
    if (!sim->tilt_train) return;
    on = (u8)(sim->tilt_ok && sim->jkv.td.kr_pct == 50);
    sim->path_tilt.speed = on ? sim->spd_tilt : sim->spd_conv;
    if (on != sim->tilt_on) {
        sim->tilt_on = on;
        if (!quiet) rt_evq_push(&sim->evq, RT_EV_TILT, on);
    }
}

void sim_set_tilt(RtSim *sim, int ok)
{
    if (!sim->tilt_train) return;
    sim->tilt_ok = (u8)(ok != 0);
    rt_sim_tilt_update(sim, 0);
}

/* body tilt for the display (not hashed, never read by the sim): Sm3 RATO 2 Liite 1: a = 4.67 x aq (8 deg from aq
   1.706 m/s2), aq = V^2 / (12.96 R) - D / 163 (uncompensated lateral acceleration in the track plane), above 70 km/h
   in canted curves, at most 5 deg/s */
static void tilt_display(RtSim *sim)
{
    const RtTrain *t = &sim->train;
    s32 r = rt_path_radius(sim->path_in, t->s_front), ra;
    float target = 0.0f, v, aq, f, g;
    int d;
    if (!sim->tilt_train) return;
    ra = r < 0 ? -r : r;
    if (sim->tilt_ok && ra > 0) {
        d = rt_path_cant_mm(rt_path_speed_kmh(sim->path_in, t->s_front, sim->consist.speed_class), r);
        v = rt_absf(t->v);
        v = v * RT_MS2KMH;
        if (d > 0 && v > 70.0f) {
            aq = v * v;
            f = (float)ra;
            f = f * 12.96f;
            aq = aq / f;
            g = (float)d;
            g = g / 163.0f;
            aq = aq - g;
            target = aq * 4.67f;
            target = rt_clampf(target, 0.0f, 8.0f);
            if (r < 0) target = -target;
        }
    }
    sim->tilt_deg = rt_ramp(sim->tilt_deg, target, 5.0f, RT_DT);
}

RtSim *sim_create(RtArena *arena, const RtPath *path, const RtConsistDef *consist, const RtSimOptions *opt)
{
    RtSim *sim;
    RtSimOptions def;
    s32 front;
    float f, v0;
    int i;
    if (!arena || !path || !consist || consist->n <= 0) return 0;
    if (!opt) { sim_default_options(&def); opt = &def; }
    sim = (RtSim *)rt_alloc(arena, sizeof(RtSim));
    if (!sim) return 0;
    sim->path = path;
    sim->path_in = path;
    sim->consist = *consist;
    if (rt_consist_tilting(consist) && path->n_speed > 0) {     /* T22: tilting speed class */
        int low = 0;
        sim->spd_tilt = (RtSpeedSeg *)rt_alloc(arena, path->n_speed * (u32)sizeof(RtSpeedSeg));
        sim->spd_conv = (RtSpeedSeg *)rt_alloc(arena, path->n_speed * (u32)sizeof(RtSpeedSeg));
        if (!sim->spd_tilt || !sim->spd_conv) return 0;
        f = rt_consist_vmax_kmh(consist);
        sim->tilt_raised = rt_path_tilt_speeds(path, consist->speed_class, (int)f, sim->spd_tilt, sim->spd_conv, &low);
        sim->tilt_lowered = low;
        sim->path_tilt = *path;
        sim->path_conv = *path;
        sim->path_conv.speed = sim->spd_conv;
        sim->path_tilt.speed = sim->spd_tilt;
        sim->path = &sim->path_tilt;
        sim->tilt_train = 1;
        sim->tilt_ok = 1;
        sim->tilt_on = 1;
    }
    sim->opt = *opt;
    for (i = 0; i < consist->n; i++) if (consist->veh[i].double_deck) sim->double_deck = 1;
    rt_controls_default(&sim->ctl);
    if (!opt->ready) { sim->ctl.panto_up = 0; sim->ctl.main_breaker = 0; }

    front = opt->start_front_mm;
    if (front < 0) {                               /* rear at s = 0 (one float op per statement: rt_math.h) */
        f = rt_consist_length_m(&sim->consist);
        f = f * 1000.0f;
        f = f + 0.5f;
        front = (s32)f;
    }
    v0 = opt->start_speed_kmh * RT_KMH2MS;
    if (!rt_train_init(&sim->train, sim->path, &sim->consist, front, v0, opt->rail, opt->ready))
        return 0;
    if (opt->air_density > 0.0f) sim->train.rho = opt->air_density;

    sim->hash = 2166136261u;
    sim->st.mass_t = sim->train.mass_kg * 0.001f;
    sim->st.length_m = (float)sim->train.len_mm * 0.001f;
    sim->st.vmax_kmh = rt_consist_vmax_kmh(&sim->consist);
    sim->st.brake_pct = rt_consist_brake_pct(&sim->consist);
    sim->st.brake_type = consist->veh[0].brake_type;
    sim->st.n_veh = consist->n;
    sim->st.speed_class = consist->speed_class;
    sim->st.double_deck = sim->double_deck;
    sim->st.n_units = (u8)rt_consist_units(consist);    /* T16 */
    sim->st.fixed_unit = (u8)(sim->st.n_units > 0);
    if (!rt_signal_init(sim, arena) || !rt_jkv_init(sim, arena)) return 0;   /* T3 */
    rt_sim_tilt_update(sim, 1);    /* T22: KR% from the JKV train data (50 for a tilting unit) */
    update_state(sim);
    sim->limit_prev = sim->st.limit_kmh;
    rt_service_init(sim, 0);       /* T4: defaults, no service (vigilance off) */
    return sim;
}

void sim_input(RtSim *sim, const RtControls *ctl) { sim->ctl = *ctl; }

void sim_step(RtSim *sim, int nsteps)
{
    int k;
    for (k = 0; k < nsteps; k++) {
        RtTrain *t = &sim->train;
        sim->evq.step = sim->step;

        /* --- wave 2, before the train: interlocking (T3) sets aspects from block occupancy and ghost trains;
               JKV (T3) reads balises passed by t->s_front, supervises t->v and calls sim_set_demand(ATP);
               vigilance (T4) watches control activity and calls sim_set_demand(VIGIL); service (T4) sets doors. */
        rt_service_step(sim);      /* T4: clock, doors, departure request */
        rt_signal_step(sim);       /* T3: SPAD check, ghosts, aspects */
        rt_jkv_step(sim);          /* T3: balise info, curves, ATP demand */
        rt_vigil_step(sim);        /* T4 */
        sim->ctl.doors = RT_DOORCMD_NONE;  /* T19: door commands act in one step (the vigilance saw the press) */

        rt_train_step(t, &sim->ctl, &sim->evq);
        sim->step++;

        /* --- wave 2, after the train: scoring (T4) samples overspeed, stops, comfort. */
        /*     T4: rt_service_post + rt_score_step run after update_state below (they read the new state). */

        sim->hash = fnv_u32(sim->hash, (u32)t->s_front);
        sim->hash = fnv_u32(sim->hash, (u32)t->odo_mm);
        sim->hash = fnv_f(sim->hash, t->v);
        sim->hash = fnv_f(sim->hash, t->bp_head);
        sim->hash = fnv_f(sim->hash, t->bc_loco_bar);
        sim->hash = fnv_f(sim->hash, t->veh[t->n - 1].bc_bar);
        sim->hash = fnv_f(sim->hash, t->mr_bar);
        sim->hash = fnv_f(sim->hash, t->te_n);
        sim->hash = fnv_f(sim->hash, t->eb_n);
        if (t->combined) sim->hash = fnv_f(sim->hash, t->veh[t->n - 1].ep_bar);   /* T16 (loco hashes unchanged) */
        {                                                 /* T16: energy at the rail (kWh), one op per statement */
            float e;
            e = t->power_kw * RT_DT;
            e = e * 0.000277777785f;                      /* kW s -> kWh (1/3600) */
            if (e >= 0.0f) sim->st.energy_kwh = sim->st.energy_kwh + e;
            else sim->st.regen_kwh = sim->st.regen_kwh - e;
        }
        tilt_display(sim);         /* T22: display only */
        if (sim->sig.n_block || sim->jkv.equipped) {      /* T3 (not on signal-less test paths: T2 hashes stay) */
            sim->hash = rt_signal_hash(sim, sim->hash);
            sim->hash = rt_jkv_hash(sim, sim->hash);
        }

        update_state(sim);
        rt_service_post(sim);      /* T4: arrivals, passes, departures, service state fields */
        rt_score_step(sim);        /* T4: overspeed, JKV, comfort, penalties */
        if (sim->st.limit_kmh != sim->limit_prev) {
            rt_evq_push(&sim->evq, RT_EV_LIMIT_CHANGE, sim->st.limit_kmh);
            sim->limit_prev = sim->st.limit_kmh;
        }
    }
}

const RtSimState *sim_state(const RtSim *sim) { return &sim->st; }
const RtPath *sim_path(const RtSim *sim) { return sim->path; }

int sim_events(RtSim *sim, RtEvent *out, int max)
{
    int n = 0;
    while (n < max && rt_evq_pop(&sim->evq, &out[n])) n++;
    return n;
}

void sim_set_demand(RtSim *sim, int source, int level)
{
    if (source <= RT_DSRC_DRIVER || source >= RT_DSRC_COUNT) return;
    if (level < RT_DEM_NONE || level > RT_DEM_EMERGENCY) return;
    if (sim->train.demand[source] != (u8)level) {
        sim->train.demand[source] = (u8)level;
        rt_evq_push(&sim->evq, RT_EV_ATP_BRAKE, source * 16 + level);
    }
}

void sim_set_doors(RtSim *sim, int open) { sim->train.doors_open = (u8)(open != 0); }

void sim_set_service(RtSim *sim, const RtService *svc)
{
    rt_service_init(sim, svc);     /* T4: clock, stops, doors, vigilance, scoring */
    rt_signal_service_init(sim, svc);   /* T3: stops (exit signals), ghosts */
}
