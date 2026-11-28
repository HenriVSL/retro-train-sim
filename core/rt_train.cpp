/* rt_train.cpp - train physics (see rt_train.h for the model summary, docs/PHYSICS.md for numbers). (T2)

   Step order (rt_train_step):
     1. reverser, pantograph, line voltage, main breaker
     2. effective brake valve (driver + ATP/vigilance demands) -> equalising reservoir -> brake pipe at the loco
     3. brake pipe propagation (history buffer) -> per-vehicle distributor -> brake cylinders
     4. traction and electric brake (curves, ramps, adhesion), loco air blending, independent brake
     5. compressor / main reservoir air balance
     6. friction brake forces (wheel-slide protection), resistance, gravity
     7. integrate (semi-implicit Euler, standstill logic), position in mm with a sub-mm remainder
   Float rules for cross-platform determinism: see rt_math.h. The arithmetic below is written ONE FLOAT
   OPERATION PER STATEMENT on purpose (rt_math.h RULE 1): it is what makes the Mac, VC6-in-86Box and real x87
   builds produce bit-identical runs. Keep it that way when editing; the formula is in the comment above. */
#include "rt_train.h"
#include "rt_pathx.h"
#include "rt_math.h"
#include <string.h>

/* Brake cylinder timing per brake type: application lag tau (s) and max rate (bar/s); release likewise.
   R ~ 4-5 s to 95 %, release ~10 s; P a little slower; G (freight) 20-30 s / 45-60 s. [E] ROLLING_STOCK E3/F4 */
typedef struct BrakeTiming { float app_tau, app_rate, rel_tau, rel_rate; } BrakeTiming;
static const BrakeTiming k_bt[3] = {
    { 0.8f, 1.0f,  3.0f, 0.45f },   /* R */
    { 1.2f, 0.85f, 4.0f, 0.25f },   /* P */
    { 5.0f, 0.18f, 10.0f, 0.08f }   /* G */
};
/* T16: electro-pneumatic direct brake (ep_brake vehicles): set per vehicle electrically, cylinders fill in
   ~1-1.5 s (ROLLING_STOCK E3: EP / direct brakes on EMUs < 2 s) [E] */
static const BrakeTiming k_bt_ep = { 0.35f, 3.0f, 0.5f, 2.0f };

/* rail condition multipliers on mu [E] F3 */
static const float k_rail_mu[4] = { 1.0f, 0.7f, 0.45f, 0.55f };

/* Tunables of the brake system [E]; documented in docs/PHYSICS.md */
#define BP_C_SERVICE     200.0f   /* brake pipe propagation m/s (service / release) */
#define BP_C_EMERG       250.0f   /* emergency (local vent valves speed the wave up) */
#define ER_RATE_SERVICE  0.4f     /* bar/s: equalising reservoir reduction rate in service */
#define ER_RATE_CHARGE   1.0f     /* bar/s: ER raised (release / graduated release) */
#define ER_RATE_OVERCH   0.01f    /* bar/s: overcharge dissipation back to 5.0 in RUNNING */
#define ER_RATE_EMERG    5.0f
#define BP_RATE_FILL     0.35f    /* bar/s: brake pipe charging at the loco in RUNNING, 200 m train */
#define BP_RATE_FILL_REL 0.9f     /* ... in RELEASE (big port) */
#define BP_RATE_EXH      0.6f     /* bar/s: service exhaust */
#define BP_RATE_VENT     6.0f     /* bar/s: emergency vent */
#define BP_TRAC_CUT      4.5f     /* traction is cut while BP at the loco is below this */
#define DIST_EMERG_ON    3.0f     /* distributor emergency stage when its BP falls below ... */
#define DIST_EMERG_OFF   3.3f     /* ... and back to graduated mode above */
#define AR_TAU           4.0f     /* auxiliary reservoir recharge from BP */
#define BC_AR_RATIO      0.3f     /* BC volume / AR volume: AR loses 0.3 bar per bar of BC */
#define MR_ON            8.0f     /* compressor cut-in / cut-out (bar) */
#define MR_OFF           10.0f
#define MR_LEAK          0.002f   /* bar/s leakage of the whole system */
#define BP_L_PER_M       0.8f     /* brake pipe volume, litres per metre (32 mm pipe + hoses) */
#define PANTO_UP_S       5.0f
#define PANTO_DOWN_S     2.0f
#define LINE_KV          25.0f
#define LINE_SAG_KV_A    0.004f   /* kV per A of catenary current (sag under load, rise in regen) [E] */
#define ETA_TRACTION     0.88f    /* rail power / line power */
#define ETA_REGEN        0.85f
#define AUX_KW           150.0f   /* auxiliaries (compressor, cooling, train heating supply excluded) [E] */
#define CURVE_GAUGE_K    1.05f    /* Roeckl formula scaled for the 1524 mm gauge [E] */
#define SLIP_LAMP_RATIO  1.4f     /* slip lamp when demand > 1.4 x available adhesion [E] */
#define CUT_VENT_TAU     0.5f     /* loco automatic-brake cut-out: the cylinders vent this fast (s, bar/s) [E] */
#define CUT_VENT_RATE    2.0f

float rt_adhesion_ck(float v_kmh)
{
    float d, mu;
    d = rt_absf(v_kmh);
    d = d + 44.0f;
    mu = 7.5f / d;
    mu = mu + 0.161f;
    return mu;
}

float rt_train_bc_coaches(const RtTrain *t)
{
    float s = 0.0f, b;
    int i, k = 0;
    for (i = 0; i < t->n; i++) if (i != t->loco) {
        b = rt_maxf(t->veh[i].bc_bar, t->veh[i].ep_bar);   /* T16: ep_bar is 0 outside combined mode */
        s = s + b;
        k++;
    }
    if (k) s = s / (float)k;
    return s;
}

float rt_train_bc_avg(const RtTrain *t)
{
    float s = 0.0f, b;
    int i;
    if (t->n <= 0) return 0.0f;
    for (i = 0; i < t->n; i++) {
        b = (i == t->loco) ? t->bc_loco_bar : rt_maxf(t->veh[i].bc_bar, t->veh[i].ep_bar);
        s = s + b;
    }
    s = s / (float)t->n;
    return s;
}

int rt_train_init(RtTrain *t, const RtPath *p, const RtConsistDef *c, s32 front_mm, float v0_ms, int rail, int ready)
{
    s32 off = 0;
    int i;
    float len_m;
    memset(t, 0, sizeof(*t));
    if (!c || c->n <= 0 || c->n > RT_MAX_VEH) return 0;
    t->path = p;
    t->def = c;
    t->n = c->n;
    t->loco = -1;
    for (i = 0; i < t->n; i++) {
        RtVehState *v = &t->veh[i];
        const RtVehicleDef *d = &c->veh[i];
        float dist_m, f;
        v->def = d;
        f = d->length_m * 1000.0f;
        f = f + 0.5f;
        v->len_mm = (s32)f;
        v->off_mm = off;
        v->centre_off_mm = off + v->len_mm / 2;
        off += v->len_mm;
        f = d->payload_t * c->load;                 /* m = (mass + payload x load) t -> kg */
        f = f + d->mass_t;
        v->m_kg = f * 1000.0f;
        f = 1.0f + d->k_rot;                        /* effective (rotating) mass */
        v->m_eff_kg = v->m_kg * f;
        dist_m = (float)v->centre_off_mm;           /* < 2^24 mm */
        dist_m = dist_m * 0.001f;
        f = dist_m / BP_C_SERVICE;                  /* brake pipe delay in steps */
        v->delay_svc = f / RT_DT;
        f = dist_m / BP_C_EMERG;
        v->delay_emg = f / RT_DT;
        if (v->delay_svc > (float)(RT_BP_HIST - 2)) v->delay_svc = (float)(RT_BP_HIST - 2);
        if (v->delay_emg > (float)(RT_BP_HIST - 2)) v->delay_emg = (float)(RT_BP_HIST - 2);
        v->bp_bar = RT_BP_REGIME;
        v->ar_bar = RT_BP_REGIME;
        t->mass_kg = t->mass_kg + v->m_kg;
        t->mass_eff_kg = t->mass_eff_kg + v->m_eff_kg;
        f = (i == 0) ? d->cda_head_m2 : d->cda_tail_m2;
        t->cda_m2 = t->cda_m2 + f;
        if (t->loco < 0 && d->te_start_kn > 0.0f) t->loco = i;
        /* T16: combined-mode scales: full-service friction force, EP force at bc_max, e-brake share */
        f = d->brake_kn * 1000.0f;
        if (d->ep_brake) t->ep_force_n = t->ep_force_n + f;
        dist_m = d->bc_max_bar - d->bc_contact_bar;
        if (dist_m > 0.0f) {
            float fr;
            fr = d->bc_service_bar - d->bc_contact_bar;
            fr = fr / dist_m;
            fr = rt_clampf(fr, 0.0f, 1.0f);
            f = f * fr;
            t->svc_force_n = t->svc_force_n + f;
        }
        if (d->te_start_kn > 0.0f) {
            f = d->eb_max_kn * 1000.0f;
            t->eb_max_sum_n = t->eb_max_sum_n + f;
        }
    }
    t->combined = (u8)(t->loco >= 0 && (c->veh[t->loco].ctrl_mode == RT_CTRL_COMBINED ||
                                         c->veh[t->loco].ctrl_mode == RT_CTRL_DUAL));   /* T22: dual = blended too */
    t->dual = (u8)(t->loco >= 0 && c->veh[t->loco].ctrl_mode == RT_CTRL_DUAL);
    t->len_mm = off;
    len_m = (float)off;                             /* < 2^24 mm */
    len_m = len_m * 0.001f;
    t->bp_volume_l = len_m * BP_L_PER_M;
    t->bp_scale = rt_maxf(200.0f, len_m);
    t->bp_scale = 200.0f / t->bp_scale;
    t->rho = 1.2f;
    t->rail_mu = k_rail_mu[(rail >= 0 && rail < 4) ? rail : 0];

    t->s_front = front_mm;
    t->v = v0_ms;
    t->reverser = RT_REV_F;
    t->rev_req_prev = RT_REV_F;
    t->dir = 1;

    t->mr_bar = ready ? 9.0f : 7.5f;
    t->er_bar = RT_BP_REGIME;
    t->bp_head = RT_BP_REGIME;
    for (i = 0; i < RT_BP_HIST; i++) t->bp_hist[i] = RT_BP_REGIME;
    t->panto = ready ? RT_PANTO_UP : RT_PANTO_DOWN;
    t->mb = (u8)(ready ? 1 : 0);
    t->mb_switch_prev = t->mb;
    t->line_ok = (u8)(ready ? 1 : 0);
    t->line_kv = ready ? LINE_KV : 0.0f;
    t->bv_eff = RT_BV_RUNNING;
    return 1;
}

/* brake pipe pressure `delay` steps ago (linear interpolation in the history ring) */
static float bp_at(const RtTrain *t, float delay)
{
    s32 i0 = (s32)delay;
    float fr, p0, p1, p;
    fr = (float)i0;
    fr = delay - fr;
    p0 = t->bp_hist[(t->hist_pos - (u32)i0) & (RT_BP_HIST - 1)];
    p1 = t->bp_hist[(t->hist_pos - (u32)i0 - 1u) & (RT_BP_HIST - 1)];
    p = p1 - p0;                                    /* p0 + (p1 - p0) * fr */
    p = p * fr;
    p = p0 + p;
    return p;
}

/* is s inside a neutral section (erotusjakso) object? */
static int in_neutral_section(const RtPath *p, s32 s)
{
    u32 k;
    if (!p || p->n_obj == 0) return 0;
    for (k = rt_path_first_obj(p, s - 2000000); k < p->n_obj && p->obj[k].s <= s; k++)
        if (p->obj[k].type == RT_OBJ_NEUTRAL_SECTION && s < p->obj[k].s + p->obj[k].aux) return 1;
    return 0;
}

static void step_electrical(RtTrain *t, const RtControls *ctl, RtEventQueue *q)
{
    const float dt = RT_DT;
    u8 line_was = t->line_ok;
    s32 panto_s;

    /* pantograph */
    if (ctl->panto_up) {
        if (t->panto == RT_PANTO_DOWN || t->panto == RT_PANTO_LOWERING) { t->panto = RT_PANTO_RISING; t->panto_t = 0.0f; }
        if (t->panto == RT_PANTO_RISING) {
            t->panto_t = t->panto_t + dt;
            if (t->panto_t >= PANTO_UP_S) { t->panto = RT_PANTO_UP; rt_evq_push(q, RT_EV_PANTO_UP, 0); }
        }
    } else {
        if (t->panto == RT_PANTO_UP || t->panto == RT_PANTO_RISING) {
            t->panto = RT_PANTO_LOWERING; t->panto_t = 0.0f;
            if (t->mb) { t->mb = 0; rt_evq_push(q, RT_EV_MB_OPENED, RT_MBT_PANTO); }
        }
        if (t->panto == RT_PANTO_LOWERING) {
            t->panto_t = t->panto_t + dt;
            if (t->panto_t >= PANTO_DOWN_S) { t->panto = RT_PANTO_DOWN; rt_evq_push(q, RT_EV_PANTO_DOWN, 0); }
        }
    }

    /* line voltage at the pantograph (taken at the lead loco's centre) */
    panto_s = t->s_front - (t->loco >= 0 ? t->veh[t->loco].centre_off_mm : 0);
    t->in_neutral = (u8)in_neutral_section(t->path, panto_s);
    t->line_ok = (u8)(t->panto == RT_PANTO_UP && !t->in_neutral && t->loco >= 0);
    if (line_was && !t->line_ok) rt_evq_push(q, RT_EV_LINE_LOST, t->in_neutral);
    if (!line_was && t->line_ok) rt_evq_push(q, RT_EV_LINE_BACK, 0);

    /* main breaker: closes on the switch's 0 -> 1 edge, opens on 1 -> 0, trips on undervoltage */
    if (ctl->main_breaker && !t->mb_switch_prev && !t->mb) {
        int why = RT_MBT_NONE;
        if (t->panto != RT_PANTO_UP) why = RT_MBT_PANTO;
        else if (!t->line_ok) why = RT_MBT_NO_VOLTAGE;
        else if (ctl->lever > 0.01f) why = RT_MBT_LEVER;
        if (why == RT_MBT_NONE) { t->mb = 1; rt_evq_push(q, RT_EV_MB_CLOSED, 0); }
        else rt_evq_push(q, RT_EV_MB_REFUSED, why);
    }
    if (!ctl->main_breaker && t->mb) { t->mb = 0; rt_evq_push(q, RT_EV_MB_OPENED, 0); }
    t->mb_switch_prev = ctl->main_breaker;
    if (t->mb && !t->line_ok) { t->mb = 0; rt_evq_push(q, RT_EV_MB_TRIP, RT_MBT_NO_VOLTAGE); }
}

/* driver's valve + demands -> ER -> BP at the loco. Returns litres*bar drawn from the MR. */
static float step_brake_valve(RtTrain *t, const RtControls *ctl, RtEventQueue *q)
{
    const float dt = RT_DT;
    int bv = ctl->brake_valve, dem;
    float red = rt_clampf(ctl->brake_reduction_bar, 0.0f, RT_BP_FULL_RED);
    float bp_old = t->bp_head, target, rate, thr, mrlim;
    u8 was_emerg = t->emerg_active;

    dem = t->demand[RT_DSRC_ATP] > t->demand[RT_DSRC_VIGIL] ? t->demand[RT_DSRC_ATP] : t->demand[RT_DSRC_VIGIL];
    if (t->combined) {
        /* T16 combined control: the brake pipe is the emergency loop only (service demands go to the EP brake) */
        if (dem == RT_DEM_EMERGENCY || bv == RT_BV_EMERGENCY) bv = RT_BV_EMERGENCY;
        else bv = RT_BV_RUNNING;
    } else if (dem == RT_DEM_EMERGENCY) bv = RT_BV_EMERGENCY;
    else if (dem == RT_DEM_SERVICE && bv != RT_BV_EMERGENCY) { bv = RT_BV_SERVICE; red = RT_BP_FULL_RED; }
    if (bv < RT_BV_RELEASE || bv > RT_BV_EMERGENCY) bv = RT_BV_RUNNING;
    t->bv_eff = (u8)bv;

    switch (bv) {
    case RT_BV_RELEASE:
        t->er_bar = rt_ramp(t->er_bar, RT_BP_OVERCHARGE, ER_RATE_CHARGE, dt);
        break;
    case RT_BV_RUNNING:
        rate = t->er_bar > RT_BP_REGIME ? ER_RATE_OVERCH : ER_RATE_CHARGE;
        t->er_bar = rt_ramp(t->er_bar, RT_BP_REGIME, rate, dt);
        break;
    case RT_BV_LAP:
        break;
    case RT_BV_SERVICE:
        target = RT_BP_REGIME - red;
        rate = t->er_bar > target ? ER_RATE_SERVICE : ER_RATE_CHARGE;
        t->er_bar = rt_ramp(t->er_bar, target, rate, dt);
        break;
    default:
        t->er_bar = rt_ramp(t->er_bar, 0.0f, ER_RATE_EMERG, dt);
        break;
    }
    if (t->er_bar > t->mr_bar) t->er_bar = t->mr_bar;
    t->emerg_active = (u8)(bv == RT_BV_EMERGENCY);
    if (t->emerg_active && !was_emerg) {
        int src = t->demand[RT_DSRC_ATP] == RT_DEM_EMERGENCY ? RT_DSRC_ATP :
                  t->demand[RT_DSRC_VIGIL] == RT_DEM_EMERGENCY ? RT_DSRC_VIGIL : RT_DSRC_DRIVER;
        rt_evq_push(q, RT_EV_EMERGENCY, src);
    }

    /* relay valve: BP at the loco follows ER */
    if (t->emerg_active) {
        t->bp_head = rt_approach(t->bp_head, 0.0f, 0.3f, BP_RATE_VENT, dt, 0.001f);
    } else if (t->er_bar > t->bp_head) {
        rate = bv == RT_BV_RELEASE ? BP_RATE_FILL_REL : BP_RATE_FILL;
        rate = rate * t->bp_scale;
        mrlim = t->mr_bar - 0.05f;                  /* can't charge above the main reservoir */
        target = rt_minf(t->er_bar, mrlim);
        if (target > t->bp_head) t->bp_head = rt_approach(t->bp_head, target, 0.5f, rate, dt, 0.001f);
    } else {
        rate = BP_RATE_EXH * t->bp_scale;
        t->bp_head = rt_approach(t->bp_head, t->er_bar, 0.5f, rate, dt, 0.001f);
    }

    /* hiss events on the edges of exhaust / charge */
    thr = bp_old - 0.0005f;
    mrlim = bp_old + 0.0005f;
    if (t->bp_head < thr) {
        if (!t->bp_falling) rt_evq_push(q, RT_EV_BRAKE_APPLY, t->emerg_active);
        t->bp_falling = 1;
    } else if (t->bp_head > mrlim) {
        if (t->bp_falling) rt_evq_push(q, RT_EV_BRAKE_RELEASE, 0);
        t->bp_falling = 0;
    }

    /* history for propagation */
    t->hist_pos = (t->hist_pos + 1u) & (RT_BP_HIST - 1);
    t->bp_hist[t->hist_pos] = t->bp_head;

    if (t->bp_head <= bp_old) return 0.0f;
    thr = t->bp_head - bp_old;                      /* air into the pipe: dp x volume */
    thr = thr * t->bp_volume_l;
    return thr;
}

/* per-vehicle distributors. Returns litres*bar drawn (AR recharge, through the pipe from the MR). */
static float step_distributors(RtTrain *t)
{
    const float dt = RT_DT;
    float drawn = 0.0f;
    int i;
    for (i = 0; i < t->n; i++) {
        RtVehState *v = &t->veh[i];
        const RtVehicleDef *d = v->def;
        const BrakeTiming *bt = d->ep_brake ? &k_bt_ep : &k_bt[d->brake_type < 3 ? d->brake_type : 0];
        float target, nbc, nar, f, k;

        v->bp_bar = bp_at(t, t->emerg_active ? v->delay_emg : v->delay_svc);

        /* auxiliary reservoir recharges from the pipe through a check valve */
        if (v->bp_bar > v->ar_bar) {
            nar = rt_approach(v->ar_bar, v->bp_bar, AR_TAU, 0.5f, dt, 0.0005f);
            f = nar - v->ar_bar;
            f = f * d->ar_l;
            drawn = drawn + f;
            v->ar_bar = nar;
        }

        /* emergency stage with hysteresis */
        if (!v->emerg && v->bp_bar < DIST_EMERG_ON) v->emerg = 1;
        else if (v->emerg && v->bp_bar > DIST_EMERG_OFF) v->emerg = 0;

        /* graduated: BC proportional to the reduction below the control reservoir (5.0 bar) */
        if (v->emerg) target = d->bc_max_bar;
        else {
            f = RT_BP_REGIME - v->bp_bar;               /* BC = reduction x (bc_service / 1.5) */
            k = d->bc_service_bar / RT_BP_FULL_RED;
            f = f * k;
            target = rt_clampf(f, 0.0f, d->bc_service_bar);
        }
        if (target > v->ar_bar) target = v->ar_bar;       /* can't exceed its air source */

        if (i == t->loco && t->air_cut) {           /* e-brake working: the loco's automatic brake is cut out */
            v->bc_bar = rt_approach(v->bc_bar, 0.0f, CUT_VENT_TAU, CUT_VENT_RATE, dt, 0.0005f);
            continue;
        }
        if (target > v->bc_bar) nbc = rt_approach(v->bc_bar, target, bt->app_tau, bt->app_rate, dt, 0.0005f);
        else nbc = rt_approach(v->bc_bar, target, bt->rel_tau, bt->rel_rate, dt, 0.0005f);
        if (nbc > v->bc_bar) {
            f = nbc - v->bc_bar;                        /* AR air used to fill the cylinder */
            f = f * BC_AR_RATIO;
            v->ar_bar = v->ar_bar - f;
        }
        v->bc_bar = nbc;
    }
    return drawn;
}

/* brake force fraction from BC pressure (dead band until the pads bite) */
static float bc_frac(const RtVehicleDef *d, float bc)
{
    float span, f;
    span = d->bc_max_bar - d->bc_contact_bar;
    if (span <= 0.0f) return 0.0f;
    f = bc - d->bc_contact_bar;
    f = f / span;
    f = rt_clampf(f, 0.0f, 1.0f);
    return f;
}

void rt_train_step(RtTrain *t, const RtControls *ctl, RtEventQueue *q)
{
    const float dt = RT_DT;
    float vabs, vkmh, vdiv, lever, mu_ck, sand_mu, mu, f, g, h;
    float air_drawn, te_curve = 0.0f, eb_curve = 0.0f, te_adh = 0.0f, eb_adh = 0.0f, os = 1.0f, ramp = 80000.0f;
    float te_target, eb_target, lever_t, lever_b, fade = 1.0f, blend_want = 0.0f, blend_target;
    float res = 0.0f, grav = 0.0f, curve = 0.0f, brake = 0.0f, start_f, f_act, f_res, nf_res, a, v_new, mm;
    float comp_rate = 45.0f, mr_l = 800.0f, f_dem = 0.0f;
    s32 whole, block = 0;
    int i;
    u8 slip_was = t->slip, slide_was = t->slide;
    RtVehState *lv = t->loco >= 0 ? &t->veh[t->loco] : 0;

    vabs = rt_absf(t->v);
    vkmh = vabs * RT_MS2KMH;
    vdiv = rt_maxf(vabs, 0.5f);                     /* P / v without the division blowing up at rest */
    lever = rt_clampf(ctl->lever, -1.0f, 1.0f);
    if (t->dual) {
        /* T22 RT_CTRL_DUAL: the brake handle (0..1) is the blended brake demand and cuts traction; else the traction
           handle (0..1). From here on the same as the combined controller (lever < 0 = brake demand). */
        f = rt_clampf(ctl->brake_handle, 0.0f, 1.0f);
        if (f > 0.0f) lever = -f;
        else if (lever < 0.0f) lever = 0.0f;
    }
    mu_ck = rt_adhesion_ck(vkmh);

    /* 1. reverser (only at standstill with the lever at or below zero) */
    if (ctl->reverser != t->reverser) {
        if (t->v == 0.0f && lever <= 0.0f && ctl->reverser >= -1 && ctl->reverser <= 1) {
            t->reverser = ctl->reverser;
            rt_evq_push(q, RT_EV_REVERSER, t->reverser);
        } else if (ctl->reverser != t->rev_req_prev) {
            rt_evq_push(q, RT_EV_REVERSER_REFUSED, ctl->reverser);   /* once per new request */
        }
    }
    t->rev_req_prev = ctl->reverser;
    t->dir = t->reverser;

    step_electrical(t, ctl, q);

    /* horn / sander (state + sound events) */
    if (ctl->horn != t->horn) {
        if (t->horn) rt_evq_push(q, RT_EV_HORN_OFF, t->horn);
        if (ctl->horn) rt_evq_push(q, RT_EV_HORN_ON, ctl->horn);
        t->horn = ctl->horn;
    }
    if ((ctl->sander != 0) != (t->sanding != 0)) {
        t->sanding = (u8)(ctl->sander != 0);
        rt_evq_push(q, t->sanding ? RT_EV_SANDER_ON : RT_EV_SANDER_OFF, 0);
    }
    /* sand: rail mu x 1.3, but not above 1.1 x dry (or the rail's own value if that is higher) */
    sand_mu = t->rail_mu;
    if (t->sanding) {
        f = t->rail_mu * 1.3f;
        g = rt_maxf(t->rail_mu, 1.1f);
        sand_mu = rt_minf(f, g);
    }

    /* 2-3. air brake */
    air_drawn = step_brake_valve(t, ctl, q);
    /* e-brake / air brake interlock (as on real locos): while the electric brake works (lever in brake, power,
       at or above its full-force speed, no emergency) the loco's own automatic air brake is cut out, so the loco
       wheels carry the e-brake and the coaches the air. Below eb_full_kmh (e-brake fading), without power or in
       emergency the loco air brake comes back; the independent loco brake is not affected. */
    t->air_cut = 0;
    if (lv && !t->combined && lever < 0.0f && t->mb && t->line_ok && !t->emerg_active && lv->def->eb_max_kn > 0.0f &&
        vkmh >= lv->def->eb_full_kmh) t->air_cut = 1;
    f = step_distributors(t);
    air_drawn = air_drawn + f;

    /* 4. traction blocks */
    if (t->reverser == RT_REV_N) block |= RT_TB_REVERSER;
    if (!(t->mb && t->line_ok)) block |= RT_TB_NO_POWER;
    if (t->bp_head < BP_TRAC_CUT) block |= RT_TB_BRAKE;
    if (t->emerg_active) block |= RT_TB_EMERGENCY;
    if (t->demand[RT_DSRC_ATP] || t->demand[RT_DSRC_VIGIL]) block |= RT_TB_DEMAND;
    if (t->doors_open) block |= RT_TB_DOORS;
    if (lever > 0.0f && (block & (RT_TB_NO_POWER | RT_TB_EMERGENCY | RT_TB_DEMAND))) t->trac_latch = 1;
    if (lever <= 0.0f) t->trac_latch = 0;
    if (t->trac_latch) block |= RT_TB_LEVER_ZERO;
    /* RT_EV_TRACTION_BLOCKED: when the block bits change while the lever is up, and (T8) when the driver raises
       the lever above 0 against an existing block - at most once per RT_TB_EV_GAP_STEPS for raises, so holding
       the lever key gives one event per second, not one per notch */
    if (t->tb_ev_cool > 0) t->tb_ev_cool--;
    if (lever > 0.0f && block) {
        if (block != t->trac_block) {
            rt_evq_push(q, RT_EV_TRACTION_BLOCKED, block);
            t->tb_ev_cool = RT_TB_EV_GAP_STEPS;
        } else if (lever > t->lever_prev && t->tb_ev_cool == 0) {
            rt_evq_push(q, RT_EV_TRACTION_BLOCKED, block);
            t->tb_ev_cool = RT_TB_EV_GAP_STEPS;
        }
    }
    t->lever_prev = lever;
    t->trac_block = block;

    /* traction and e-brake curves summed over powered vehicles:
         TE(v) = min(te_start, P / v)      EB(v) = min(eb_max, P_eb / v)
         adhesion = mu_CK(v) x rail x sand x adh_scale x m g, used to adh_util (traction) / adh_util_brake */
    for (i = 0; i < t->n; i++) {
        const RtVehicleDef *d = t->veh[i].def;
        float m_g;
        if (d->te_start_kn <= 0.0f) continue;
        m_g = t->veh[i].m_kg * RT_G;
        f = d->te_start_kn * 1000.0f;
        g = d->power_kw * 1000.0f;
        g = g / vdiv;
        f = rt_minf(f, g);
        te_curve = te_curve + f;
        f = d->eb_max_kn * 1000.0f;
        g = d->eb_power_kw * 1000.0f;
        g = g / vdiv;
        f = rt_minf(f, g);
        eb_curve = eb_curve + f;
        mu = mu_ck * sand_mu;
        mu = mu * d->adh_scale;
        h = mu * m_g;
        if (d->adh_mass_frac < 1.0f) h = h * d->adh_mass_frac;   /* T16: only the driven axles' share */
        f = d->adh_util * h;
        te_adh = te_adh + f;
        f = d->adh_util_brake * h;
        eb_adh = eb_adh + f;
        if (i == t->loco) {
            f = d->vmax_kmh + 2.0f;                     /* overspeed fade from vmax-2 to vmax+2 */
            f = f - vkmh;
            f = f * 0.25f;
            os = rt_clampf(f, 0.0f, 1.0f);
            ramp = d->te_ramp_kn_s * 1000.0f;
            if (d->eb_full_kmh > d->eb_zero_kmh) {      /* e-brake fade between eb_zero and eb_full */
                f = vkmh - d->eb_zero_kmh;
                g = d->eb_full_kmh - d->eb_zero_kmh;
                f = f / g;
                fade = rt_clampf(f, 0.0f, 1.0f);
            }
            if (d->compressor_barl_s > 0.0f) comp_rate = d->compressor_barl_s;
            if (d->mr_l > 0.0f) mr_l = d->mr_l;
        }
    }
    lever_t = (lever > 0.0f && !block) ? lever : 0.0f;
    lever_b = lever < 0.0f ? -lever : 0.0f;

    te_target = lever_t * te_curve;                 /* lever x TE(v) x overspeed fade, ramped */
    te_target = te_target * os;
    f = ramp;
    if (te_target <= t->te_cmd) f = ramp * 2.0f;
    t->te_cmd = rt_ramp(t->te_cmd, te_target, f, dt);
    t->te_avail_n = te_adh;
    t->te_n = rt_minf(t->te_cmd, te_adh);
    /* at the adhesion limit the slip control holds the force there; the slip LAMP lights only when the demand
       is far beyond what the rail gives (wet/leaves at full power), not on every hard start on dry rail */
    f = te_adh * 1.005f;
    g = te_adh * SLIP_LAMP_RATIO;
    t->adh_lim = (u8)(t->te_cmd > f && t->te_cmd > 1000.0f);
    t->slip = (u8)(t->adh_lim && t->te_cmd > g);

    if (t->combined) {
        /* T16 blended brake demand: driver's lever, ATP / vigilance service demand (= full service), holding brake
           at a standstill without traction; wanted force = demand x the full-service friction force */
        float bd = lever_b, hb = lv ? lv->def->hold_brake : 0.0f;
        if (t->demand[RT_DSRC_ATP] == RT_DEM_SERVICE || t->demand[RT_DSRC_VIGIL] == RT_DEM_SERVICE) bd = 1.0f;
        t->holding = 0;
        if (vabs == 0.0f && lever_t <= 0.0f && hb > 0.0f) {
            t->holding = 1;
            bd = rt_maxf(bd, hb);
        }
        t->brake_dem = bd;
        f_dem = bd * t->svc_force_n;
    }
    eb_target = 0.0f;                               /* lever x EB(v) x low-speed fade; needs line power */
    if (t->mb && t->line_ok && !t->emerg_active) {
        if (t->combined) {                          /* T16: the e-brake first, up to the wanted force */
            f = eb_curve * fade;
            eb_target = rt_minf(f_dem, f);
        } else {
            eb_target = lever_b * eb_curve;
            eb_target = eb_target * fade;
        }
    }
    t->eb_cmd = rt_ramp(t->eb_cmd, eb_target, ramp, dt);
    t->eb_n = rt_minf(t->eb_cmd, eb_adh);
    if (vabs == 0.0f) t->eb_n = 0.0f;

    /* T16 combined: the EP brake fills what the e-brake doesn't give (its fade and adhesion limit at once, with the
       EP cylinders' lag; during the e-brake's ramp-up the EP is not used for the gap: no overshoot) */
    if (t->combined) {
        float fill, frac, tgt, old, span, ebx;
        /* the e-brake's share: what it is ramping to (within adhesion), or what it still gives while ramping down -
           so the EP neither overshoots while the e-brake builds up nor dips while it fades */
        ebx = rt_minf(eb_target, eb_adh);
        ebx = rt_maxf(ebx, t->eb_n);
        fill = f_dem - ebx;
        if (fill < 0.0f) fill = 0.0f;
        frac = 0.0f;
        if (t->ep_force_n > 0.0f) frac = fill / t->ep_force_n;
        frac = rt_clampf(frac, 0.0f, 1.0f);
        for (i = 0; i < t->n; i++) {
            RtVehState *v = &t->veh[i];
            const RtVehicleDef *d = v->def;
            if (!d->ep_brake) continue;
            tgt = 0.0f;
            if (frac > 0.0f) {                      /* BC = contact + frac x (bc_max - contact) */
                span = d->bc_max_bar - d->bc_contact_bar;
                tgt = frac * span;
                tgt = tgt + d->bc_contact_bar;
            }
            old = v->ep_bar;
            if (tgt > old) v->ep_bar = rt_approach(old, tgt, k_bt_ep.app_tau, k_bt_ep.app_rate, dt, 0.0005f);
            else v->ep_bar = rt_approach(old, tgt, k_bt_ep.rel_tau, k_bt_ep.rel_rate, dt, 0.0005f);
            if (v->ep_bar > old) {                  /* air from the main reservoir pipe */
                f = v->ep_bar - old;
                g = d->ar_l * BC_AR_RATIO;
                f = f * g;
                air_drawn = air_drawn + f;
            }
        }
        if (lv) t->bc_loco_bar = rt_maxf(lv->bc_bar, lv->ep_bar);
        t->blend_n = 0.0f;
        t->bc_ind_bar = 0.0f;
        t->bc_blend_bar = 0.0f;
    }
    /* loco air: blending (the part of the e-brake demand it can't deliver) and the independent brake */
    if (lv && !t->combined) {
        const RtVehicleDef *d = lv->def;
        float old_ind = t->bc_ind_bar, old_bl = t->bc_blend_bar;
        /* wanted e-brake force minus what the e-brake is set to give (fade at low speed, at rest, no power,
           emergency). Not the ramp-up or the adhesion limit: air on the same wheels would only make them slide. */
        blend_want = lever_b * eb_curve;
        blend_want = blend_want - eb_target;
        blend_target = 0.0f;
        if (blend_want > 1.0f && d->brake_kn > 0.0f) {
            /* BC = contact + want / brake_force_max x (bc_max - contact) */
            f = d->brake_kn * 1000.0f;
            f = blend_want / f;
            g = d->bc_max_bar - d->bc_contact_bar;
            f = f * g;
            f = f + d->bc_contact_bar;
            blend_target = rt_minf(f, d->bc_max_bar);
        }
        t->bc_blend_bar = rt_approach(t->bc_blend_bar, blend_target, 0.6f, 1.5f, dt, 0.0005f);
        f = rt_clampf(ctl->loco_brake, 0.0f, 1.0f);
        f = f * d->bc_max_bar;
        t->bc_ind_bar = rt_approach(t->bc_ind_bar, f, 0.6f, 1.5f, dt, 0.0005f);
        g = d->ar_l * BC_AR_RATIO;                  /* cylinder volume */
        if (t->bc_ind_bar > old_ind) {
            f = t->bc_ind_bar - old_ind;
            f = f * g;
            air_drawn = air_drawn + f;
        }
        if (t->bc_blend_bar > old_bl) {
            f = t->bc_blend_bar - old_bl;
            f = f * g;
            air_drawn = air_drawn + f;
        }
        f = rt_maxf(t->bc_ind_bar, t->bc_blend_bar);
        t->bc_loco_bar = rt_maxf(lv->bc_bar, f);
        t->blend_n = blend_want > 0.0f ? blend_want : 0.0f;
    }

    /* 5. main reservoir: compressor runs on auxiliary power (main breaker closed) */
    if (t->mb && t->line_ok) {
        if (!t->compressor && t->mr_bar < MR_ON) { t->compressor = 1; rt_evq_push(q, RT_EV_COMPRESSOR_ON, 0); }
        else if (t->compressor && t->mr_bar >= MR_OFF) { t->compressor = 0; rt_evq_push(q, RT_EV_COMPRESSOR_OFF, 0); }
    } else if (t->compressor) { t->compressor = 0; rt_evq_push(q, RT_EV_COMPRESSOR_OFF, 0); }
    if (t->compressor) {                            /* MR += delivery / volume x dt */
        f = comp_rate / mr_l;
        f = f * dt;
        t->mr_bar = t->mr_bar + f;
    }
    f = air_drawn / mr_l;                           /* MR -= drawn / volume + leak x dt */
    g = MR_LEAK * dt;
    f = f + g;
    t->mr_bar = t->mr_bar - f;
    if (t->mr_bar < 0.0f) t->mr_bar = 0.0f;

    /* 6. per-vehicle forces at each vehicle's centre */
    start_f = 1.0f;                                 /* starting resistance: A x (2 - v_kmh/5) below 5 km/h */
    if (vkmh < 5.0f) {
        f = vkmh * 0.2f;
        start_f = 2.0f - f;
    }
    t->slide = 0;
    for (i = 0; i < t->n; i++) {
        RtVehState *v = &t->veh[i];
        const RtVehicleDef *d = v->def;
        s32 sc = t->s_front - v->centre_off_mm, ar;
        float m_t, m_g, bc, fb, cap;

        m_t = v->m_kg * 0.001f;
        m_g = v->m_kg * RT_G;
        v->grade = rt_path_grade(t->path, sc);
        v->radius_m = rt_path_radius(t->path, sc);
        f = m_g * v->grade;                         /* gravity: -m g i / 1000 along +s */
        f = f * 0.001f;
        grav = grav - f;
        ar = v->radius_m < 0 ? -v->radius_m : v->radius_m;
        if (ar > 0) {
            float w;                                /* Roeckl: w = 650/(r-55) (r >= 300) or 500/(r-30), N/kN */
            if (ar < 100) ar = 100;
            if (ar >= 300) { w = (float)(ar - 55); w = 650.0f / w; }
            else { w = (float)(ar - 30); w = 500.0f / w; }
            w = w * 0.001f;                         /* x 1.05 for the 1524 mm gauge x m g */
            w = w * CURVE_GAUGE_K;
            w = w * m_g;
            curve = curve + w;
        }
        f = d->davis_a_n_t * start_f;               /* Davis: m_t x (A x start + B x v) */
        g = d->davis_b_n_t_ms * vabs;
        f = f + g;
        f = m_t * f;
        res = res + f;

        if (t->combined) bc = rt_maxf(v->bc_bar, v->ep_bar);      /* T16 */
        else bc = (i == t->loco) ? t->bc_loco_bar : v->bc_bar;
        fb = d->brake_kn * 1000.0f;                 /* friction brake = brake_kn x BC fraction */
        f = bc_frac(d, bc);
        fb = fb * f;
        v->sliding = 0;
        if (vabs > 0.0f && fb > 0.0f) {             /* wheel-slide protection: adh_util_brake x mu x scale x m g */
            cap = d->adh_util_brake * mu_ck;        /* (the loco: what the e-brake leaves of the same adhesion) */
            cap = cap * sand_mu;
            cap = cap * d->adh_scale;
            cap = cap * m_g;
            if (t->combined) {                      /* T16: this vehicle's share of the e-brake */
                if (d->te_start_kn > 0.0f && t->eb_max_sum_n > 0.0f) {
                    float sh;
                    sh = d->eb_max_kn * 1000.0f;
                    sh = sh / t->eb_max_sum_n;
                    sh = sh * t->eb_n;
                    cap = cap - sh;
                }
            } else if (i == t->loco) cap = cap - t->eb_n;
            if (cap < 0.0f) cap = 0.0f;
            if (fb > cap) { fb = cap; v->sliding = 1; t->slide = 1; }
        }
        v->brake_n = fb;
        brake = brake + fb;
    }
    f = eb_adh * 1.005f;
    if (t->eb_n > 0.0f && t->eb_cmd > f) t->slide = 1;
    f = 0.5f * t->rho;                              /* aero: 0.5 rho CdA v^2 */
    f = f * t->cda_m2;
    f = f * t->v;
    f = f * t->v;
    res = res + f;
    t->res_n = res + curve;
    t->grav_n = grav;
    t->airbrake_n = brake;

    /* 7. dynamics. Active force along +s; resistive forces oppose motion (or hold at standstill). */
    f_act = (float)t->dir;
    f_act = f_act * t->te_n;
    f_act = f_act + grav;
    f_res = res + curve;
    f_res = f_res + brake;
    f_res = f_res + t->eb_n;
    nf_res = -f_res;
    a = 0.0f;
    if (t->v == 0.0f) {
        if (rt_absf(f_act) > f_res) {
            f = f_act > 0.0f ? f_res : nf_res;
            a = f_act - f;
            a = a / t->mass_eff_kg;
        }
    } else {
        f = t->v > 0.0f ? f_res : nf_res;
        a = f_act - f;
        a = a / t->mass_eff_kg;
    }
    f = a * dt;
    v_new = t->v + f;
    if ((t->v > 0.0f && v_new < 0.0f) || (t->v < 0.0f && v_new > 0.0f)) v_new = 0.0f;  /* came to rest */
    if (rt_absf(v_new) < 0.00001f && rt_absf(f_act) <= f_res) v_new = 0.0f;
    if (t->v != 0.0f && v_new == 0.0f) rt_evq_push(q, RT_EV_STOPPED, 0);
    if (t->v == 0.0f && v_new != 0.0f) rt_evq_push(q, RT_EV_MOVING, v_new > 0.0f ? 1 : -1);
    f = v_new - t->v;
    t->a = f / dt;
    t->v = v_new;

    /* position: s += v dt in mm, keeping the sub-mm remainder */
    mm = v_new * dt;
    mm = mm * 1000.0f;
    mm = mm + t->s_rem;
    whole = rt_floor_s32(mm);
    f = (float)whole;                               /* |whole| is a few hundred mm at most */
    t->s_rem = mm - f;
    t->s_front += whole;
    mm = rt_absf(v_new);
    mm = mm * dt;
    mm = mm * 1000.0f;
    mm = mm + t->odo_rem;
    whole = rt_floor_s32(mm);
    f = (float)whole;
    t->odo_rem = mm - f;
    t->odo_mm += whole;

    /* electrical readouts (not fed back into the physics except the line current sag) */
    vabs = rt_absf(t->v);
    f = t->te_n - t->eb_n;
    f = f * vabs;
    t->power_kw = f * 0.001f;
    if (t->mb && t->line_ok) {
        float p_el;
        if (t->power_kw >= 0.0f) p_el = t->power_kw / ETA_TRACTION;
        else p_el = t->power_kw * ETA_REGEN;
        p_el = p_el + AUX_KW;
        f = t->line_a * LINE_SAG_KV_A;
        t->line_kv = LINE_KV - f;
        t->line_a = p_el / t->line_kv;
    } else {
        t->line_a = 0.0f;
        t->line_kv = t->line_ok ? LINE_KV : 0.0f;
    }

    if (t->slip != slip_was) rt_evq_push(q, t->slip ? RT_EV_SLIP_ON : RT_EV_SLIP_OFF, 0);
    if (t->slide != slide_was) rt_evq_push(q, t->slide ? RT_EV_SLIDE_ON : RT_EV_SLIDE_OFF, 0);
    if (t->path && !t->path_end_sent && t->s_front > t->path->length_mm) {
        t->path_end_sent = 1;
        rt_evq_push(q, RT_EV_PATH_END, 0);
    }
}
