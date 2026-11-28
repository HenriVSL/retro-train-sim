/* rt_aid.cpp - driving aid (T13): next restriction + service-brake point (rt_aid.h, API in rt_sim.h).
   Read-only: takes a const RtSim and never writes to it. Float rules: rt_math.h (one operation per statement). */
#include "rt_sim_int.h"
#include "rt_pathx.h"
#include "rt_aid.h"
#include "rt_math.h"
#include <string.h>

/* ==== THE TUNABLE TABLE ================================================================================== */
const RtAidTune rt_aid_tune = {
    0.85f,                 /* plan_frac */
    0.20f, 0.95f,          /* decel_min, decel_max (T19: was 0.8, which capped the Sm5's 0.88) */
    0.10f,                 /* decel_floor */
    5.0f, 8.0f, 15.0f,     /* t_build R / P / G */
    10.0f,                 /* t_margin_s */
    1.5f, 3.5f,            /* T19: t_build_ep, t_margin_ep (all vehicles EP-braked) */
    60.0f,                 /* horizon_s */
    5000000, 15000000,     /* horizon min / max */
    -0.10f                 /* braking_ms2 */
};
#define AT rt_aid_tune
/* ========================================================================================================= */

float rt_aid_plan_decel(const RtSim *sim)
{
    const RtConsistDef *c = &sim->consist;
    float force = 0.0f, mass = 0.0f, f, g, h, a;
    int i;
    for (i = 0; i < c->n; i++) {
        const RtVehicleDef *d = &c->veh[i];
        f = d->payload_t * c->load;                 /* effective mass, kg */
        f = f + d->mass_t;
        f = f * 1000.0f;
        g = 1.0f + d->k_rot;
        f = f * g;
        mass = mass + f;
        g = d->bc_max_bar - d->bc_contact_bar;      /* full-service share of the friction brake force */
        if (g <= 0.0f) continue;
        h = d->bc_service_bar - d->bc_contact_bar;
        h = h / g;
        h = rt_clampf(h, 0.0f, 1.0f);
        f = d->brake_kn * 1000.0f;
        f = f * h;
        force = force + f;
    }
    if (mass <= 0.0f) return AT.decel_min;
    a = force / mass;
    a = a * AT.plan_frac;
    a = rt_clampf(a, AT.decel_min, AT.decel_max);
    return a;
}

/* T19: every vehicle has the electro-pneumatic brake (fast, even build-up) */
static int all_ep(const RtSim *sim)
{
    const RtConsistDef *c = &sim->consist;
    int i;
    if (c->n <= 0) return 0;
    for (i = 0; i < c->n; i++) if (!c->veh[i].ep_brake) return 0;
    return 1;
}

float rt_aid_margin_s(const RtSim *sim) { return all_ep(sim) ? AT.t_margin_ep : AT.t_margin_s; }

float rt_aid_build_s(const RtSim *sim)
{
    const RtConsistDef *c = &sim->consist;
    int i, jl = RT_BRAKE_R;
    if (all_ep(sim)) return AT.t_build_ep;
    for (i = 0; i < c->n; i++) if (c->veh[i].brake_type > jl) jl = c->veh[i].brake_type;
    return jl == RT_BRAKE_G ? AT.t_build_g : (jl == RT_BRAKE_P ? AT.t_build_p : AT.t_build_r);
}

/* the train's limit of a speed segment (class + TS9 for double-deck); 0 = none */
static int seg_lim(const RtSim *sim, const RtSpeedSeg *seg)
{
    int l = rt_path_seg_kmh(seg, sim->consist.speed_class), t;
    if (sim->double_deck) {
        t = seg->kmh[RT_SPD_TS9];
        if (t > 0 && (l == 0 || t < l)) l = t;
    }
    return l;
}

typedef struct AidEval {
    const RtSim *sim;
    s32   front, horizon_mm;
    float v, v_ref;        /* m/s */
    float a0, t_build, t_margin, t_hold;
    /* best so far */
    int   found;
    float best_rank;       /* metres: brake point distance at v_ref */
    s32   best_kmh, best_s;
    int   best_cause;
} AidEval;

/* service-brake distance (m) from v to vt (m/s) for a target at s, incl. the mean downhill of the braking zone;
   without the build-up and margin allowances */
static float brake_dist(const AidEval *e, float v, float vt, s32 s)
{
    float v2, t2, dv2, a2, d, z0, z1, dz, gz, e2;
    s32 zone_mm, s0;
    v2 = v * v;
    t2 = vt * vt;
    dv2 = v2 - t2;
    if (dv2 <= 0.0f) return 0.0f;
    a2 = e->a0 * 2.0f;
    d = dv2 / a2;                                  /* level */
    /* gradient: energy over the braking zone [s - d, s] (clamped to the front); downhill only */
    zone_mm = (s32)d;
    if (zone_mm > 15000) zone_mm = 15000;           /* metres (< 2^24 mm, rt_math.h RULE 3); beyond any service brake */
    zone_mm = zone_mm * RT_MM_PER_M;
    s0 = s - zone_mm;
    if (s0 < e->front) s0 = e->front;
    if (s - s0 < 100000) return d;                 /* zone under 100 m: level (no grade noise) */
    z0 = rt_path_height(e->sim->path, s0);
    z1 = rt_path_height(e->sim->path, s);
    dz = z0 - z1;                                  /* height lost on the way to the target */
    if (dz <= 0.0f) return d;
    gz = dz * RT_G;
    e2 = dv2 * 0.5f;
    e2 = e2 + gz;                                  /* kinetic + potential energy to remove, per kg */
    d = e2 / e->a0;
    {   /* deceleration floor: never plan with less than decel_floor net (very steep, short zones) */
        float zl, gl, an, dmax;
        zl = (float)(s - s0);
        zl = zl * 0.001f;
        if (zl > 0.0f) {
            gl = gz / zl;                          /* mean g x grade over the zone */
            an = e->a0 - gl;
            if (an < AT.decel_floor) {
                an = AT.decel_floor;
                a2 = an * 2.0f;
                dmax = dv2 / a2;
                if (dmax > d) d = dmax;
            }
        }
    }
    return d;
}

/* full need (m): brake distance + (build-up + margin) at v */
static float need_m(const AidEval *e, float v, float vt, s32 s)
{
    float d, t, r;
    if (v <= vt) return 0.0f;
    d = brake_dist(e, v, vt, s);
    t = e->t_build + e->t_margin;
    r = v * t;
    d = d + r;
    return d;
}

static void consider(AidEval *e, int kmh, s32 s, int cause)
{
    s32 d_mm = s - e->front;
    float vt, d, n, rank;
    if (d_mm <= 0 || d_mm > e->horizon_mm) return;
    if (kmh < 0) kmh = 0;
    vt = (float)kmh;
    vt = vt * RT_KMH2MS;
    if (vt >= e->v_ref) return;                    /* not a restriction at the reference speed */
    d = (float)d_mm;
    d = d * 0.001f;
    n = need_m(e, e->v_ref, vt, s);
    rank = d - n;
    if (!e->found || rank < e->best_rank || (rank == e->best_rank && kmh < e->best_kmh)) {
        e->found = 1;
        e->best_rank = rank;
        e->best_kmh = kmh;
        e->best_s = s;
        e->best_cause = cause;
    }
}

/* first block signal ahead of the front (next_k may lag one step) */
static s32 next_block(const RtSim *sim)
{
    const RtSignalState *G = &sim->sig;
    s32 front = sim->train.s_front, k = G->next_k;
    while (k < (s32)G->n_block && G->blk[k].s <= front) k++;
    return k;
}

static void signals(AidEval *e)
{
    const RtSim *sim = e->sim;
    const RtSignalState *G = &sim->sig;
    const RtJkvState *J = &sim->jkv;
    s32 k = next_block(sim), j;
    int asp, lit;
    /* an Aja 35 signal just passed whose diverging switch is still ahead (the driver saw it; the JKV recorded it) */
    if (k > 0 && G->blk[k - 1].sw_s > e->front && J->known && J->known[k - 1] == 1 + RT_ASPECT_AJA35)
        consider(e, G->blk[k - 1].sw_kmh, G->blk[k - 1].sw_s, RT_AID_SIGNAL);
    if (k >= (s32)G->n_block) return;
    /* the next signal: what the driver sees */
    asp = G->blk[k].aspect;
    if (asp == RT_ASPECT_SEIS) { consider(e, 0, G->blk[k].s, RT_AID_SIGNAL); return; }
    if (asp == RT_ASPECT_AJA35 && G->blk[k].sw_s > e->front)
        consider(e, G->blk[k].sw_kmh, G->blk[k].sw_s, RT_AID_SIGNAL);
    /* its distant part tells the next one */
    lit = G->blk[k].lit;
    j = k + 1;
    if (lit & RT_ASP_ODOTA_SEIS) {
        if (j < (s32)G->n_block) consider(e, 0, G->blk[j].s, RT_AID_SIGNAL);
        return;
    }
    if ((lit & RT_ASP_ODOTA_AJA35) && j < (s32)G->n_block) {
        if (G->blk[j].sw_s > e->front) consider(e, G->blk[j].sw_kmh, G->blk[j].sw_s, RT_AID_SIGNAL);
        j++;
    } else if ((lit & RT_ASP_ODOTA_AJA) && j < (s32)G->n_block) j++;
    /* further: only what the JKV knows */
    if (!J->on || !J->known) return;
    for (; j < (s32)G->n_block; j++) {
        const RtSigBlock *b = &G->blk[j];
        if (J->known[j] == 0 || b->s > J->known_until) break;
        asp = J->known[j] - 1;
        if (asp == RT_ASPECT_SEIS) { consider(e, 0, b->s, RT_AID_SIGNAL); break; }
        if (asp == RT_ASPECT_AJA35 && b->sw_s > e->front) consider(e, b->sw_kmh, b->sw_s, RT_AID_SIGNAL);
    }
}

int sim_aid(const RtSim *sim, RtAid *out)
{
    AidEval e;
    const RtPath *p;
    const RtSimState *st;
    float v, vlim, vmax, f, h, n, bi, mrg;
    int lim, i;
    s32 front, hz;
    if (!out) return 0;
    memset(out, 0, sizeof(*out));
    if (!sim) return 0;
    p = sim->path;
    st = &sim->st;
    front = sim->train.s_front;
    memset(&e, 0, sizeof(e));
    e.sim = sim;
    e.front = front;
    v = sim->train.v > 0.0f ? sim->train.v : 0.0f;  /* forward only (reversing: as at rest) */
    e.v = v;
    e.a0 = rt_aid_plan_decel(sim);
    e.t_build = rt_aid_build_s(sim);
    e.t_margin = rt_aid_margin_s(sim);
    e.t_hold = e.t_build;                                         /* T19: brake_now hysteresis */
    if (all_ep(sim)) e.t_hold = e.t_build + e.t_margin;
    /* reference speed: max(v, line limit at the front for the class incl. TS9, capped at the train's max) */
    i = rt_path_speed_index(p, front);
    lim = i >= 0 ? seg_lim(sim, &p->speed[i]) : 0;
    vlim = (float)lim;
    vmax = st->vmax_kmh;
    if (lim <= 0 || vlim > vmax) vlim = vmax;
    vlim = vlim * RT_KMH2MS;
    e.v_ref = rt_maxf(v, vlim);
    /* horizon */
    e.horizon_mm = AT.horizon_max_mm;
    f = need_m(&e, e.v_ref, 0.0f, front + 1);
    h = e.v_ref * AT.horizon_s;
    f = f + h;
    hz = AT.horizon_max_mm / RT_MM_PER_M;
    if (f < (float)hz) {
        hz = (s32)f;
        hz = hz * RT_MM_PER_M;
        if (hz < AT.horizon_min_mm) hz = AT.horizon_min_mm;
        e.horizon_mm = hz;
    }
    /* 1. speed-limit drops (each segment start below the reference speed) */
    for (i = rt_path_speed_index(p, front) + 1; i > 0 && i < (int)p->n_speed; i++) {
        s32 s = p->speed[i].s;
        int l;
        if (s - front > e.horizon_mm) break;
        l = seg_lim(sim, &p->speed[i]);
        if (l > 0) consider(&e, l, s, RT_AID_LIMIT);
    }
    /* 2. signals */
    if (sim->sig.n_block) signals(&e);
    /* 3. the next scheduled stop mark, while running towards it */
    if (st->svc_active && st->svc_phase == RT_SVP_RUN && st->next_stop_idx >= 0 && st->next_stop_dist_mm > 0)
        consider(&e, 0, front + st->next_stop_dist_mm, RT_AID_STOP);
    /* 4. route end */
    consider(&e, 0, p->length_mm, RT_AID_SIGNAL);
    if (!e.found) return 0;

    out->next_kmh = e.best_kmh;
    out->next_dist_mm = e.best_s - front;
    out->cause = (u8)e.best_cause;
    f = (float)e.best_kmh;
    f = f * RT_KMH2MS;
    if (v <= f) {
        out->brake_in_mm = out->next_dist_mm;
        out->brake_now = 0;
        return 1;
    }
    n = need_m(&e, v, f, e.best_s);
    bi = (float)out->next_dist_mm;
    bi = bi * 0.001f;
    bi = bi - n;                                   /* metres to the brake point */
    h = bi * 1000.0f;
    out->brake_in_mm = rt_floor_s32(h);
    mrg = v * e.t_hold;
    if (bi <= 0.0f) out->brake_now = 1;
    else if (st->accel_ms2 <= AT.braking_ms2 && bi < mrg) out->brake_now = 1;   /* braking already: keep it on */
    return 1;
}
