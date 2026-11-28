/* rt_jkv.cpp - JKV supervision (T3): point-based info, targets, six curves, warning / alarm / service
   intervention / emergency, SPAD, supervision speed. Model: rt_jkv.h and docs/SIGNALS_JKV.md.
   Float rules: rt_math.h (one float operation per statement, f literals, no double in the step). */
#include "rt_sim_int.h"
#include "rt_pathx.h"
#include "rt_math.h"
#include <string.h>
#include <math.h>

/* ==== THE TUNABLE TABLE (all JKV margins, distances and timings) ======================================== */
typedef struct JkvTune {
    /* margins over the permitted speed (km/h); "low" set when permitted <= low_kmh (RULES B3 suggestion [E]) */
    float warn_kmh, alarm_kmh, service_kmh, emerg_kmh;     /* emergency: over the emergency curve */
    float low_kmh;
    float warn_low_kmh, alarm_low_kmh, service_low_kmh, emerg_low_kmh;
    /* curves: permitted = braking curve shifted by v * t_perm_s (reaction + brake build-up allowance);
       display curve = permitted shifted by v * t_disp_s more (target shown that much earlier);
       emergency curve = the braking curve itself (no shift) */
    float t_perm_s, t_disp_s;
    /* supervision speed at Seis (RULES B4): near_kmh within sup_dist_mm of the signal, else far_kmh */
    float sup_near_kmh, sup_far_kmh;
    s32   sup_dist_mm;
    float seis50_kmh;        /* after passing Seis with permission, until a proceed aspect */
    float off_kmh;           /* without JKV (off / unequipped / outside the JKV area) */
    /* deceleration from the train data: a = brake weight % x per_pct x type factor, clamped; gradient on top */
    float decel_per_pct, decel_min, decel_max, factor_r, factor_p, factor_g;
    float grade_max_pm;      /* steepest downhill used (permille) */
    float decel_floor;       /* after the gradient */
    /* information distance (RULES B1) by the line limit at the info point */
    s32   info_low_kmh, info_mid_kmh;
    s32   info_low_mm, info_mid_mm, info_high_mm;
    s32   virt_mm;           /* virtual info point this far before a block signal without a linked group */
    s32   link_mm;           /* a balise group within this distance before a signal counts as its group */
    s32   sw_zone_mm;        /* Aja 35 switch speed zone from the first diverging switch (+ train length) */
    s32   max_target_mm;     /* targets further than this are evaluated at this distance */
    s32   beep_short_steps;  /* short beep length */
    /* T13 HELPFUL preview: targets known out to max(info distance, braking distance to 0 at the current speed
       with the JKV deceleration + preview_s at the current speed), at least preview_min_mm, at most preview_max_mm;
       a known target is displayed at once (yellow LED + text + distance; the permitted curve is unchanged) */
    float preview_s;
    s32   preview_min_mm, preview_max_mm;
} JkvTune;

static const JkvTune T = {
    3.0f, 5.0f, 8.0f, 15.0f,
    40.0f,
    2.0f, 4.0f, 5.0f, 10.0f,
    3.0f, 8.0f,
    10.0f, 35.0f, 200000,
    50.0f,
    80.0f,
    0.003f, 0.20f, 0.70f, 1.0f, 0.85f, 0.55f,
    25.0f,
    0.10f,
    40, 160,
    1000000, 2400000, 3600000,
    10000,
    60000,
    60000,
    10000000,
    30,
    60.0f, 5000000, 15000000
};
/* minimum brake weight % by train max speed (RULES B5, Jt 2018) -> SNJ cap */
static const int k_bw_kmh[11] = { 60, 70, 80, 90, 100, 120, 140, 160, 180, 200, 220 };
static const int k_bw_pct[11] = { 18, 25, 36, 52, 55, 85, 114, 125, 128, 132, 135 };
/* ========================================================================================================= */

static float jkv_sqrt(float x)
{
    float r;
#ifdef _MSC_VER
    double d = sqrt((double)x);     /* correctly rounded double sqrt, then one rounding to float = sqrtf */
    r = (float)d;
#else
    r = sqrtf(x);
#endif
    return r;
}

float rt_jkv_curve_kmh(float vt_kmh, float d_m, float a)
{
    float vt, v2, t, r;
    if (d_m < 0.0f) d_m = 0.0f;
    vt = vt_kmh * RT_KMH2MS;
    v2 = vt * vt;
    t = a * d_m;
    t = t * 2.0f;
    v2 = v2 + t;
    r = jkv_sqrt(v2);
    r = r * RT_MS2KMH;
    return r;
}

float rt_jkv_decel(const RtJkvTrainData *td)
{
    float jp, pai, lam, a, f;
    if (td->pai_t <= 0) return T.decel_min;
    jp = (float)td->jp_t;
    pai = (float)td->pai_t;
    lam = jp * 100.0f;
    lam = lam / pai;
    a = lam * T.decel_per_pct;
    f = td->jl == RT_BRAKE_G ? T.factor_g : (td->jl == RT_BRAKE_P ? T.factor_p : T.factor_r);
    a = a * f;
    a = rt_clampf(a, T.decel_min, T.decel_max);
    return a;
}

/* T16: deceleration and ceiling length from the train data (fixed unit: stored data, PIT = units) */
static void apply_td(RtJkvState *J)
{
    s32 pit = J->td.pit_m;
    if (pit < 0) pit = 0;
    if (J->td.jl == RT_JKV_JL_FIXED && J->fixed_decel > 0.0f) {
        J->decel = rt_clampf(J->fixed_decel, T.decel_min, 1.2f);
        J->pit_mm = pit * J->unit_len_mm;
    } else {
        J->decel = rt_jkv_decel(&J->td);
        J->pit_mm = pit * RT_MM_PER_M;
    }
}

float sim_jkv_decel(const RtSim *sim) { return sim->jkv.decel; }

static void default_train_data(const RtSim *sim, RtJkvTrainData *td)
{
    const RtConsistDef *c = &sim->consist;
    float m, bw, f, vmax, lam;
    int i, snj, jl = RT_BRAKE_R, units;
    memset(td, 0, sizeof(*td));
    units = rt_consist_units(c);
    if (units > 0 && units == c->n && sim->jkv.fixed_decel > 0.0f) {   /* T16: fixed units only */
        td->jl = RT_JKV_JL_FIXED;
        td->pit_m = units;
        td->snj_kmh = (s32)sim->st.vmax_kmh;
        td->kr_pct = sim->tilt_train ? 50 : 0;      /* T22: tilting unit (Sm3), tilt active */
        return;
    }
    for (i = 0; i < c->n; i++) if (c->veh[i].brake_type > jl) jl = c->veh[i].brake_type;
    m = sim->st.mass_t;
    f = m + 0.5f;
    td->pai_t = (s32)f;
    bw = sim->st.brake_pct * m;
    bw = bw * 0.01f;
    td->jp_t = (s32)bw;                              /* rounded down like the brake weight % */
    f = sim->st.length_m + 0.999f;
    td->pit_m = (s32)f;
    td->jl = jl;
    td->kr_pct = sim->tilt_train ? 50 : 0;          /* T22 */
    vmax = sim->st.vmax_kmh;
    snj = (int)vmax;
    lam = sim->st.brake_pct;
    {
        int allowed = 50;
        for (i = 0; i < 11; i++) if ((float)k_bw_pct[i] <= lam) allowed = k_bw_kmh[i];
        if (allowed < snj) snj = allowed;
    }
    td->snj_kmh = snj;
}

/* lowest gradient (permille, <= 0) between a and b, limited to grade_max */
static float min_downhill(const RtPath *p, s32 a, s32 b)
{
    int i = rt_path_grade_index(p, a), m = 0;
    float g;
    if (i < 0) return 0.0f;
    for (; i < (int)p->n_grade; i++) {
        if (p->grade[i].s > b) break;
        if (p->grade[i].permille_x10 < m) m = p->grade[i].permille_x10;
    }
    g = (float)m;
    g = g * 0.1f;
    if (g < -T.grade_max_pm) g = -T.grade_max_pm;
    return g;
}

/* train's limit of a speed segment (class + TS9 for double-deck); 0 = none */
static int seg_lim(const RtSim *sim, const RtSpeedSeg *seg)
{
    int l = rt_path_seg_kmh(seg, sim->consist.speed_class), t;
    if (sim->double_deck) {
        t = seg->kmh[RT_SPD_TS9];
        if (t > 0 && (l == 0 || t < l)) l = t;
    }
    return l;
}

/* ---- init ------------------------------------------------------------------------------------------ */
int rt_jkv_init(RtSim *sim, RtArena *a)
{
    RtJkvState *J = &sim->jkv;
    const RtPath *p = sim->path;
    const RtSignalState *G = &sim->sig;
    u32 i, n_bal = 0, n, k;
    memset(J, 0, sizeof(*J));
    for (i = 0; i < p->n_obj; i++) if (p->obj[i].type == RT_OBJ_BALISE_GROUP) n_bal++;
    J->equipped = n_bal > 0;
    J->known = (u8 *)rt_alloc(a, G->n_block ? G->n_block : 1u);
    J->info = (RtJkvInfoPt *)rt_alloc(a, (n_bal + G->n_block + 1u) * (u32)sizeof(RtJkvInfoPt));
    if (!J->known || !J->info) return 0;
    n = 0;
    if (J->equipped) {
        for (i = 0; i < p->n_obj; i++) if (p->obj[i].type == RT_OBJ_BALISE_GROUP) {
            J->info[n].s = p->obj[i].s; J->info[n].obj = (s16)i; J->info[n].pad = 0; n++;
        }
        /* virtual info points before block signals that have no balise group of their own in the data */
        for (k = 0; k < G->n_block; k++) {
            const RtSigBlock *b = &G->blk[k];
            int has = 0;
            for (i = 0; i < n_bal; i++) {
                const RtObject *o = &p->obj[J->info[i].obj];
                if (o->s <= b->s && b->s - o->s <= T.link_mm && (o->aux == b->obj || o->aux < 0)) { has = 1; break; }
            }
            if (!has) {
                s32 s = b->s - T.virt_mm;
                if (s < 0) s = 0;
                J->info[n].s = s; J->info[n].obj = -1; J->info[n].pad = 0; n++;
            }
        }
        for (i = 1; i < n; i++) {           /* insertion sort by s (stable: groups before virtual points) */
            RtJkvInfoPt t = J->info[i];
            u32 j = i;
            while (j > 0 && J->info[j - 1].s > t.s) { J->info[j] = J->info[j - 1]; j--; }
            J->info[j] = t;
        }
    }
    J->n_info = n;
    J->in_area = 1;
    for (i = 0; i < p->n_obj; i++) {
        if (p->obj[i].type == RT_OBJ_JKV_START) { if (p->obj[i].s > sim->train.s_front) J->in_area = 0; break; }
        if (p->obj[i].type == RT_OBJ_JKV_END) { if (p->obj[i].s <= sim->train.s_front) J->in_area = 0; break; }
    }
    J->on = (u8)(J->equipped && J->in_area);
    J->objcur = rt_path_first_obj(p, sim->train.s_front + 1);
    J->prev_front = sim->train.s_front;
    J->known_until = sim->train.s_front;
    J->target_s = -1;
    J->tgt_key = -1;
    J->level = RT_JKV_NORMAL;
    J->demand = RT_DEM_NONE;
    J->unit_len_mm = sim->train.veh[0].len_mm;          /* T16: fixed units (stock jkv_decel_ms2) */
    for (i = 0; i < (u32)sim->consist.n; i++) {
        float fd = sim->consist.veh[i].jkv_decel_ms2;
        if (sim->consist.veh[i].fixed_unit && fd > 0.0f && (J->fixed_decel == 0.0f || fd < J->fixed_decel))
            J->fixed_decel = fd;
    }
    default_train_data(sim, &J->td);
    apply_td(J);
    if (sim->train.v == 0.0f) { J->assume_seis = 1; J->stood = 1; }
    for (i = 0; i < n && J->info[i].s <= sim->train.s_front; i++) ;
    J->info_cur = i;
    rt_jkv_step(sim);
    return 1;
}

/* ---- info point ------------------------------------------------------------------------------------ */
static void read_info(RtSim *sim, u32 idx)
{
    RtJkvState *J = &sim->jkv;
    const RtSignalState *G = &sim->sig;
    const RtPath *p = sim->path;
    s32 s_i = J->info[idx].s, nxt, dist, k;
    int lim, seis = 0;
    if (J->mode == RT_JKV_MODE_HELPFUL) {      /* T13: HELPFUL knowledge is continuous only (helpful_refresh) */
        rt_evq_push(&sim->evq, RT_EV_JKV_INFO, J->info[idx].obj);
        return;
    }
    nxt = idx + 1 < J->n_info ? J->info[idx + 1].s : p->length_mm;
    lim = rt_path_speed_kmh(p, s_i, sim->consist.speed_class);
    dist = lim <= T.info_low_kmh ? T.info_low_mm : (lim <= T.info_mid_kmh ? T.info_mid_mm : T.info_high_mm);
    J->known_until = nxt + dist;
    for (k = G->next_k; k < (s32)G->n_block; k++) {
        const RtSigBlock *b = &G->blk[k];
        if (seis || (k > G->next_k && b->s > J->known_until)) { J->known[k] = 0; continue; }
        J->known[k] = (u8)(1 + b->aspect);
        if (b->aspect == RT_ASPECT_SEIS) seis = 1;
    }
    J->assume_seis = 0;
    rt_evq_push(&sim->evq, RT_EV_JKV_INFO, J->info[idx].obj);
}

/* T9 HELPFUL mode: refresh the knowledge from the signals' current aspects every step (no floats) */
static s32 info_dist_mm(int lim)
{
    if (lim <= T.info_low_kmh) return T.info_low_mm;
    if (lim <= T.info_mid_kmh) return T.info_mid_mm;
    return T.info_high_mm;
}

/* T13: HELPFUL preview horizon (mm): braking distance to 0 at v with the JKV deceleration + v x preview_s,
   clamped to [preview_min, preview_max] (one float operation per statement) */
static s32 preview_mm(const RtSim *sim)
{
    const RtJkvState *J = &sim->jkv;
    float v, v2, a2, bd, run, d;
    s32 m;
    v = rt_absf(sim->train.v);
    v2 = v * v;
    a2 = J->decel * 2.0f;
    bd = v2 / a2;
    run = v * T.preview_s;
    d = bd + run;
    m = T.preview_max_mm / RT_MM_PER_M;
    if (d >= (float)m) return T.preview_max_mm;   /* (float)small int is exact */
    m = (s32)d;                                   /* whole metres */
    m = m * RT_MM_PER_M;
    if (m < T.preview_min_mm) m = T.preview_min_mm;
    return m;
}

s32 rt_jkv_horizon_mm(const RtSim *sim)
{
    const RtJkvState *J = &sim->jkv;
    s32 front = sim->train.s_front, h = T.preview_min_mm, x, m;
    int lim;
    float v, vl, v2, a, a2, bd, run, d;
    if (!J->equipped) return 0;                    /* no JKV: the dispatcher's own window applies */
    if (J->known_until > front) { x = J->known_until - front; if (x > h) h = x; }
    if (J->info && J->info_cur < J->n_info) {      /* REALISTIC: what the next info point can tell */
        s32 si = J->info[J->info_cur].s;
        lim = rt_path_speed_kmh(sim->path, si, sim->consist.speed_class);
        x = si - front;
        x = x + info_dist_mm(lim);
        if (x > h) h = x;
    }
    /* HELPFUL preview at max(v, line limit at the front, capped at SNJ): braking distance + preview_s of travel */
    lim = rt_path_speed_kmh(sim->path, front, sim->consist.speed_class);
    if (lim <= 0 || (J->td.snj_kmh > 0 && lim > J->td.snj_kmh)) lim = J->td.snj_kmh > 0 ? J->td.snj_kmh : 160;
    vl = (float)lim;
    vl = vl * RT_KMH2MS;
    v = rt_absf(sim->train.v);
    v = rt_maxf(v, vl);
    a = J->decel > T.decel_floor ? J->decel : T.decel_min;
    v2 = v * v;
    a2 = a * 2.0f;
    bd = v2 / a2;
    run = v * T.preview_s;
    d = bd + run;
    m = T.preview_max_mm / RT_MM_PER_M;
    if (d >= (float)m) x = T.preview_max_mm;
    else { x = (s32)d; x = x * RT_MM_PER_M; }
    if (x > h) h = x;
    return h;
}

static void helpful_refresh(RtSim *sim)
{
    RtJkvState *J = &sim->jkv;
    const RtSignalState *G = &sim->sig;
    s32 front = sim->train.s_front, until, k, pre;
    int seis = 0;
    until = front + info_dist_mm(rt_path_speed_kmh(sim->path, front, sim->consist.speed_class));
    pre = front + preview_mm(sim);                /* T13 preview */
    if (pre > until) until = pre;
    if (until > J->known_until) J->known_until = until;
    for (k = G->next_k; k < (s32)G->n_block; k++) {
        const RtSigBlock *b = &G->blk[k];
        if (seis || (k > G->next_k && b->s > J->known_until)) { J->known[k] = 0; continue; }
        J->known[k] = (u8)(1 + b->aspect);
        if (b->aspect == RT_ASPECT_SEIS) seis = 1;
    }
    J->assume_seis = 0;
}

/* ---- targets --------------------------------------------------------------------------------------- */
typedef struct JkvEval {
    const RtSim *sim;
    s32   front;
    float v_ms;
    float ceil;
    float p_min, e_min;
    float sel_min;         /* display selection: lowest display curve so far, from ceil (REALISTIC, T16); lowest permitted
                              curve, unbounded (HELPFUL preview, T13) */
    float best_vt;
    s32   best_s;
    int   best_cause;
    int   shown;
    int   preview;         /* T13: HELPFUL: every known target is displayed */
} JkvEval;

static void consider(JkvEval *e, float vt, s32 s, int cause, int seislike)
{
    const RtJkvState *J = &e->sim->jkv;
    s32 d_mm = s - e->front;
    float a, g, t, d_m, sh, dp, dd, P, E, D, sup;
    if (d_mm < 0) return;
    if (vt >= e->ceil) return;
    if (d_mm > T.max_target_mm) d_mm = T.max_target_mm;
    g = min_downhill(e->sim->path, e->front, s);
    t = g * 0.00981f;                       /* g x permille / 1000 */
    a = J->decel + t;
    if (a < T.decel_floor) a = T.decel_floor;
    d_m = (float)d_mm;
    d_m = d_m * 0.001f;
    sh = e->v_ms * T.t_perm_s;
    dp = d_m - sh;
    P = rt_jkv_curve_kmh(vt, dp, a);
    E = rt_jkv_curve_kmh(vt, d_m, a);
    sh = e->v_ms * T.t_disp_s;
    dd = dp - sh;
    D = rt_jkv_curve_kmh(vt, dd, a);
    if (seislike) {             /* 1 = Seis / end of route, 2 = Seis because the block is occupied */
        sup = d_mm < T.sup_dist_mm ? T.sup_near_kmh : T.sup_far_kmh;
        P = rt_maxf(P, sup);
        E = rt_maxf(E, sup);
        D = rt_maxf(D, sup);
        if (d_mm < T.sup_dist_mm) cause = seislike == 2 ? RT_JKV_CAUSE_VARATTU : RT_JKV_CAUSE_SEIS;
    }
    if (P < e->p_min) e->p_min = P;
    if (e->preview) {          /* T13 HELPFUL: every known target is shown; the lowest permitted curve wins */
        if (P < e->sel_min) {
            e->sel_min = P;
            e->best_vt = vt;
            e->best_s = s;
            e->best_cause = cause;
            e->shown = 1;
        }
    } else if (D < e->sel_min) {
        /* T16 REALISTIC: the display control curve picks the target. It is shown (yellow LED, text, distance)
           once its display curve is below the ceiling, i.e. t_disp_s of travel before the red LED starts to
           drop (was: selected by the permitted curve, so the display lead never acted) */
        e->sel_min = D;
        e->best_vt = vt;
        e->best_s = s;
        e->best_cause = cause;
        e->shown = 1;
    }
    if (E < e->e_min) e->e_min = E;
}

static int diverging_near(const RtPath *p, s32 s)
{
    u32 i;
    for (i = rt_path_first_obj(p, s - 5000); i < p->n_obj && p->obj[i].s <= s + 100000; i++)
        if (p->obj[i].type == RT_OBJ_SWITCH && (p->obj[i].flags & RT_OBJF_DIVERGING)) return 1;
    return 0;
}

static void set_demand(RtSim *sim, int lvl)
{
    RtJkvState *J = &sim->jkv;
    if (J->demand == (u8)lvl) return;
    J->demand = (u8)lvl;
    sim_set_demand(sim, RT_DSRC_ATP, lvl);
}

/* ---- step ------------------------------------------------------------------------------------------ */
void rt_jkv_step(RtSim *sim)
{
    RtJkvState *J = &sim->jkv;
    const RtSignalState *G = &sim->sig;
    const RtPath *p = sim->path;
    s32 front = sim->train.s_front, rear, k;
    float vabs, vkmh, ceil, P, E, mw, ma, ms, me, lim_w, lim_a, lim_s, lim_e;
    int lim, lvl, prev, i;
    JkvEval e;

    vabs = rt_absf(sim->train.v);
    vkmh = vabs * RT_MS2KMH;

    /* JKV area boards and info points passed (forward only) */
    if (front >= J->prev_front) {
        while (J->objcur < p->n_obj && p->obj[J->objcur].s <= front) {
            int ty = p->obj[J->objcur].type;
            if (ty == RT_OBJ_JKV_START) J->in_area = 1;
            if (ty == RT_OBJ_JKV_END) J->in_area = 0;
            J->objcur++;
        }
        while (J->info_cur < J->n_info && J->info[J->info_cur].s <= front) {
            read_info(sim, J->info_cur);
            J->info_cur++;
        }
    } else {
        J->objcur = rt_path_first_obj(p, front + 1);
        for (J->info_cur = 0; J->info_cur < J->n_info && J->info[J->info_cur].s <= front; J->info_cur++) ;
    }
    J->prev_front = front;
    {
        u8 on = (u8)(J->equipped && J->in_area && !J->host_off);
        if (on != J->on) { J->on = on; rt_evq_push(&sim->evq, RT_EV_JKV_ONOFF, on); }
    }

    /* standstill: the next block signal is assumed to show Seis until the next info point */
    if (vabs == 0.0f) { if (!J->stood) { J->stood = 1; J->assume_seis = 1; } }
    else J->stood = 0;
    if (J->mode == RT_JKV_MODE_HELPFUL) helpful_refresh(sim);     /* T9: continuous info, no assumed Seis */

    /* ceiling: line limit over the train length (PIT), SNJ, 50 after a permitted Seis pass, Aja 35 zones */
    rear = front - J->pit_mm;
    lim = rt_path_speed_min_kmh(p, rear, front, sim->consist.speed_class);
    if (sim->double_deck) {
        int dd = rt_path_speed_min_kmh(p, rear, front, RT_SPD_TS9);
        if (dd > 0 && (lim == 0 || dd < lim)) lim = dd;
    }
    if (lim <= 0 || lim > J->td.snj_kmh) lim = J->td.snj_kmh;
    ceil = (float)lim;
    if (J->seis50) ceil = rt_minf(ceil, T.seis50_kmh);
    for (k = G->next_k - 1; k >= 0 && k >= G->next_k - 4; k--) {
        const RtSigBlock *b = &G->blk[k];
        if (J->known[k] == 1 + RT_ASPECT_AJA35 && b->sw_s >= 0 && b->sw_s <= front) {
            s32 z1 = b->sw_s + T.sw_zone_mm;
            if (z1 >= rear) ceil = rt_minf(ceil, (float)b->sw_kmh);
        }
    }
    J->ceiling = ceil;

    if (!J->on) {
        J->permitted = rt_minf(ceil, T.off_kmh);
        J->level = RT_JKV_NORMAL;
        J->cause = RT_JKV_CAUSE_NONE;
        J->target_s = -1;
        J->target_kmh = 0.0f;
        J->beep = RT_JKV_BEEP_OFF;
        J->emerg_spad = 0;
        if (J->equipped) set_demand(sim, RT_DEM_NONE);
        return;
    }

    /* targets known to the JKV */
    e.sim = sim; e.front = front; e.v_ms = vabs; e.ceil = ceil;
    e.p_min = ceil; e.e_min = ceil; e.best_vt = 0.0f; e.best_s = -1; e.best_cause = RT_JKV_CAUSE_NONE; e.shown = 0;
    e.preview = J->mode == RT_JKV_MODE_HELPFUL;
    e.sel_min = e.preview ? 1.0e9f : ceil;
    if (G->next_k > 0) {        /* the switch of an Aja 35 signal just passed may still be ahead */
        const RtSigBlock *b = &G->blk[G->next_k - 1];
        if (J->known[G->next_k - 1] == 1 + RT_ASPECT_AJA35 && b->sw_s > front)
            consider(&e, (float)b->sw_kmh, b->sw_s, RT_JKV_CAUSE_VAIHDE, 0);
    }
    for (k = G->next_k; k < (s32)G->n_block; k++) {
        const RtSigBlock *b = &G->blk[k];
        int asp;
        if (k == G->next_k && J->assume_seis) asp = RT_ASPECT_SEIS;
        else {
            if (J->known[k] == 0 || b->s > J->known_until) break;
            asp = J->known[k] - 1;
        }
        if (asp == RT_ASPECT_SEIS) {
            consider(&e, 0.0f, b->s, RT_JKV_CAUSE_OPASTIN, (b->why == RT_SW_OCCUPIED && !J->assume_seis) ? 2 : 1);
            break;
        }
        if (asp == RT_ASPECT_AJA35 && b->sw_s > front) consider(&e, (float)b->sw_kmh, b->sw_s, RT_JKV_CAUSE_VAIHDE, 0);
    }
    for (i = rt_path_speed_index(p, front) + 1; i > 0 && i < (int)p->n_speed; i++) {
        s32 s = p->speed[i].s;
        int l;
        if (s > J->known_until || s - front > T.max_target_mm) break;
        l = seg_lim(sim, &p->speed[i]);
        if (l > 0 && (float)l < ceil)
            consider(&e, (float)l, s, diverging_near(p, s) ? RT_JKV_CAUSE_VAIHDE : RT_JKV_CAUSE_NOPRAJ, 0);
    }
    if (p->length_mm <= J->known_until) consider(&e, 0.0f, p->length_mm, RT_JKV_CAUSE_OPASTIN, 1);
    P = e.p_min;
    E = e.e_min;
    J->permitted = P;

    /* supervision: warning / alarm / service intervention / emergency */
    if (P <= T.low_kmh) { mw = T.warn_low_kmh; ma = T.alarm_low_kmh; ms = T.service_low_kmh; me = T.emerg_low_kmh; }
    else { mw = T.warn_kmh; ma = T.alarm_kmh; ms = T.service_kmh; me = T.emerg_kmh; }
    lim_w = P + mw;
    lim_a = P + ma;
    lim_s = P + ms;
    lim_e = E + me;
    prev = J->level;
    lvl = prev;
    if (lvl == RT_JKV_EMERGENCY && vabs == 0.0f) {
        int ok = J->emerg_spad ? J->permit : (sim->ctl.jkv_ack != 0);
        if (ok) {
            if (J->emerg_spad) { J->permit = 0; J->seis50 = 1; }
            J->emerg_spad = 0;
            lvl = RT_JKV_NORMAL;
            prev = RT_JKV_NORMAL;
            rt_evq_push(&sim->evq, RT_EV_JKV_EMERG_RELEASE, 0);
        }
    }
    if (lvl != RT_JKV_EMERGENCY) {
        if (G->spad) {
            lvl = RT_JKV_EMERGENCY;
            J->emerg_spad = 1;
            rt_evq_push(&sim->evq, RT_EV_JKV_EMERGENCY, 1);
        } else if (vkmh > lim_e) {
            lvl = RT_JKV_EMERGENCY;
            J->emerg_spad = 0;
            rt_evq_push(&sim->evq, RT_EV_JKV_EMERGENCY, 0);
        } else if (lvl == RT_JKV_SERVICE && vkmh >= lim_w) {
            lvl = RT_JKV_SERVICE;
        } else {
            if (lvl == RT_JKV_SERVICE) rt_evq_push(&sim->evq, RT_EV_JKV_RELEASE, 0);
            if (vkmh > lim_s) {
                lvl = RT_JKV_SERVICE;
                rt_evq_push(&sim->evq, RT_EV_JKV_INTERVENTION, (s32)P);
            } else if (vkmh > lim_a) {
                lvl = RT_JKV_ALARM;
                if (prev < RT_JKV_ALARM || prev == RT_JKV_SERVICE) rt_evq_push(&sim->evq, RT_EV_JKV_ALARM, (s32)P);
            } else if (vkmh > lim_w) {
                lvl = RT_JKV_WARNING;
                if (prev < RT_JKV_WARNING || prev == RT_JKV_SERVICE) {
                    rt_evq_push(&sim->evq, RT_EV_JKV_WARNING, (s32)P);
                    J->beep_steps = (u32)T.beep_short_steps;
                }
            } else lvl = RT_JKV_NORMAL;
        }
    }
    J->level = (u8)lvl;
    set_demand(sim, lvl == RT_JKV_EMERGENCY ? RT_DEM_EMERGENCY : (lvl == RT_JKV_SERVICE ? RT_DEM_SERVICE : RT_DEM_NONE));

    /* display: the most restrictive target, once its display curve is below the ceiling */
    if (e.shown && e.best_s >= 0) {
        s32 key = e.best_cause * 1024 + (s32)e.best_vt;
        J->cause = (u8)e.best_cause;
        J->target_kmh = e.best_vt;
        if (key != J->tgt_key || e.best_s != J->target_s) {
            rt_evq_push(&sim->evq, RT_EV_JKV_NEW_TARGET, key);
            J->beep_steps = (u32)T.beep_short_steps;
        }
        J->tgt_key = key;
        J->target_s = e.best_s;
    } else {
        J->cause = RT_JKV_CAUSE_NONE;
        J->target_kmh = 0.0f;
        J->target_s = -1;
        J->tgt_key = -1;
    }
    if (lvl >= RT_JKV_ALARM) J->beep = RT_JKV_BEEP_CONT;
    else if (J->beep_steps > 0) { J->beep = RT_JKV_BEEP_SHORT; J->beep_steps--; }
    else J->beep = RT_JKV_BEEP_OFF;
}

/* first block signal ahead of the front (as rt_signal_fill_state: next_k may lag one step behind the front) */
static s32 next_block(const RtSim *sim)
{
    const RtSignalState *G = &sim->sig;
    s32 front = sim->train.s_front, k = G->next_k;
    while (k < (s32)G->n_block && G->blk[k].s <= front) k++;
    return k;
}

/* T8: RtJkvSigKnown of the next block signal */
static int sig_known(const RtSim *sim)
{
    const RtJkvState *J = &sim->jkv;
    const RtSignalState *G = &sim->sig;
    s32 k;
    if (!J->on) return RT_JKV_SIG_UNKNOWN;
    k = next_block(sim);
    if (k >= (s32)G->n_block) return RT_JKV_SIG_KNOWN;          /* nothing ahead to know */
    if (J->assume_seis) return RT_JKV_SIG_UNKNOWN;               /* after a stop, until the next info point */
    if (J->known[k] == 0 || G->blk[k].s > J->known_until) return RT_JKV_SIG_UNKNOWN;
    if (J->known[k] != (u8)(1 + G->blk[k].aspect)) return RT_JKV_SIG_STALE;
    return RT_JKV_SIG_KNOWN;
}

void rt_jkv_fill_state(RtSim *sim)
{
    const RtJkvState *J = &sim->jkv;
    RtSimState *st = &sim->st;
    st->jkv_on = J->on;
    st->jkv_level = J->level;
    st->jkv_permitted_kmh = J->permitted;
    st->jkv_target_kmh = J->target_kmh;
    st->jkv_target_dist_mm = J->target_s >= 0 ? J->target_s - sim->train.s_front : 0;
    if (st->jkv_target_dist_mm < 0) st->jkv_target_dist_mm = 0;
    st->jkv_cause = J->cause;
    st->jkv_beep = J->beep;
    st->jkv_sig_known = (u8)sig_known(sim);
}

u32 rt_jkv_hash(const RtSim *sim, u32 h)
{
    const RtJkvState *J = &sim->jkv;
    u32 x, i;
    memcpy(&x, &J->permitted, 4);
    x ^= (u32)J->level << 28;
    x ^= (u32)J->cause << 24;
    for (i = 0; i < 4; i++) { h ^= (x >> (i * 8)) & 0xFFu; h *= 16777619u; }
    return h;
}

/* ---- host API -------------------------------------------------------------------------------------- */
void sim_jkv_get_train_data(const RtSim *sim, RtJkvTrainData *out) { *out = sim->jkv.td; }

void sim_jkv_set_train_data(RtSim *sim, const RtJkvTrainData *td)
{
    sim->jkv.td = *td;
    if (sim->jkv.td.snj_kmh <= 0) sim->jkv.td.snj_kmh = 50;
    if (sim->jkv.td.pit_m < 0) sim->jkv.td.pit_m = 0;
    apply_td(&sim->jkv);
    rt_sim_tilt_update(sim, 0);                     /* T22: KR% 50 / 0 switches the tilting speed class */
}

void sim_jkv_permit_seis(RtSim *sim)
{
    sim->jkv.permit = 1;
    rt_evq_push(&sim->evq, RT_EV_JKV_PERMIT, 0);
}

/* T8: the permission rule (rt_jkv.h). *why gets RtPermitWhy. */
static int permit_check(const RtSim *sim, int *why)
{
    const RtJkvState *J = &sim->jkv;
    const RtSignalState *G = &sim->sig;
    float vabs = rt_absf(sim->train.v);
    s32 k, d;
    *why = RT_PERMIT_WHY_OK;
    if (J->permit) { *why = RT_PERMIT_WHY_PENDING; return RT_PERMIT_NO; }
    if (vabs >= 0.1388889f) { *why = RT_PERMIT_WHY_MOVING; return RT_PERMIT_NO; }      /* 0.5 km/h */
    if (J->level == RT_JKV_EMERGENCY && J->emerg_spad) return RT_PERMIT_AFTER_SPAD;
    k = next_block(sim);
    if (k < (s32)G->n_block) {
        d = G->blk[k].s - sim->train.s_front;
        if (G->blk[k].aspect == RT_ASPECT_SEIS && d <= RT_PERMIT_NEAR_MM) return RT_PERMIT_AT_SEIS;
    }
    *why = RT_PERMIT_WHY_NO_SEIS;
    return RT_PERMIT_NO;
}

int sim_can_request_seis_permit(const RtSim *sim)
{
    int why;
    return permit_check(sim, &why);
}

int sim_seis_permit_why_not(const RtSim *sim)
{
    int why;
    permit_check(sim, &why);
    return why;
}

void sim_jkv_enable(RtSim *sim, int on) { sim->jkv.host_off = (u8)(on ? 0 : 1); }

void sim_jkv_set_mode(RtSim *sim, int mode)
{
    RtJkvState *J = &sim->jkv;
    J->mode = (u8)(mode == RT_JKV_MODE_HELPFUL ? RT_JKV_MODE_HELPFUL : RT_JKV_MODE_REALISTIC);
    if (J->mode == RT_JKV_MODE_HELPFUL && J->equipped) helpful_refresh(sim);
}

int sim_jkv_mode(const RtSim *sim) { return sim->jkv.mode; }
