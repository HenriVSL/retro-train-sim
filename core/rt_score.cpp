/* rt_score.cpp - scoring + report card (rt_score.h). Owner: T4. No stdio in the core: own tiny formatter.
   Floats only in comparisons and single operations (rt_math.h rules). */
#include "rt_sim_int.h"
#include "rt_t3view.h"
#include "rt_pathx.h"
#include "rt_math.h"
#include <string.h>

void rt_score_defaults(RtScoreConfig *c)
{
    static const s32 acc_mm[6] = { 500, 1000, 2000, 5000, 10000, 25000 };
    static const s32 acc_pts[6] = { 150, 120, 100, 70, 40, 10 };
    static const s32 time_s[4] = { 5, 30, 60, 180 };
    static const s32 time_pts[4] = { 60, 50, 30, 10 };
    static const s32 time_early_s[4] = { 5, 30, 60, 120 };     /* T16 */
    static const s32 time_early_pts[4] = { 60, 50, 30, 10 };
    static const s32 pass_s[3] = { 30, 60, 120 };
    static const s32 pass_early_s[3] = { 30, 60, 90 };
    static const s32 pass_pts[3] = { 5, 3, 1 };
    static const s32 energy_pct[4] = { 120, 135, 155, 185 };
    static const s32 energy_pts[4] = { 40, 30, 20, 10 };
    static const s32 over_base[4] = { 5, 15, 40, 100 };
    static const s32 over_rate10[4] = { 2, 5, 20, 50 };
    int i;
    memset(c, 0, sizeof(*c));
    for (i = 0; i < 6; i++) { c->acc_mm[i] = acc_mm[i]; c->acc_pts[i] = acc_pts[i]; }
    for (i = 0; i < 4; i++) {
        c->time_s[i] = time_s[i]; c->time_pts[i] = time_pts[i];
        c->time_early_s[i] = time_early_s[i]; c->time_early_pts[i] = time_early_pts[i];
        c->energy_pct[i] = energy_pct[i]; c->energy_pts[i] = energy_pts[i];
        c->over_base[i] = over_base[i]; c->over_rate10[i] = over_rate10[i];
    }
    for (i = 0; i < 3; i++) { c->pass_s[i] = pass_s[i]; c->pass_early_s[i] = pass_early_s[i]; c->pass_pts[i] = pass_pts[i]; }
    c->coast_min_kmh = 10.0f;
    c->regen_credit = 0.8f;
    c->comfort_pts = 50;
    c->approach_m = 200.0f;
    c->decel_soft = 0.75f; c->decel_hard = 0.95f;
    c->jerk_soft = 0.5f;   c->jerk_hard = 1.0f;
    c->jolt_soft = 0.35f;  c->jolt_hard = 0.6f;
    c->comfort_minus_soft = 10; c->comfort_minus_hard = 20;
    c->over_tol_kmh = 2.0f;
    c->over_band_kmh[0] = 5.0f; c->over_band_kmh[1] = 10.0f; c->over_band_kmh[2] = 20.0f;
    c->pen[RT_PEN_JKV_WARNING] = 2;
    c->pen[RT_PEN_JKV_ALARM] = 10;
    c->pen[RT_PEN_JKV_SERVICE] = 50;
    c->pen[RT_PEN_JKV_EMERGENCY] = 150;
    c->pen[RT_PEN_SPAD] = 500;
    c->pen[RT_PEN_VIGIL_BRAKE] = 100;
    c->pen[RT_PEN_EMERGENCY] = 80;
    c->pen[RT_PEN_DOORS_WRONG_SIDE] = 100;
    c->pen[RT_PEN_DOORS_NO_PLATFORM] = 100;
    c->pen[RT_PEN_DOORS_NOT_STOP] = 60;
    c->pen[RT_PEN_DOORS_EARLY] = 20;
    c->pen[RT_PEN_DEPART_EARLY] = 5;         /* T13: + depart_early_per_s per second beyond the grace */
    c->pen[RT_PEN_MISSED_STOP] = 300;
    c->pen[RT_PEN_RESTOP] = 10;
    c->restop_free_mm = 25000;
    c->depart_early_grace_s = 5;             /* T13 */
    c->depart_early_per_s = 2;
    c->depart_early_max = 150;
}

const RtScoreState *rt_score_state(const RtSim *sim) { return &sim->score; }

/* T16: arrival points, delta in s x10 (+ = late): peaked at on time, falling off both ways */
s32 rt_score_time_pts(const RtScoreConfig *c, s32 d10)
{
    int i;
    if (d10 >= 0) {
        for (i = 0; i < 4; i++) if (d10 <= c->time_s[i] * 10) return c->time_pts[i];
    } else {
        for (i = 0; i < 4; i++) if (-d10 <= c->time_early_s[i] * 10) return c->time_early_pts[i];
    }
    return 0;
}

/* T16: timing-point points for a delay in s (+ = late) */
s32 rt_score_pass_pts(const RtScoreConfig *c, float delay_s)
{
    int i;
    float lim;
    for (i = 0; i < 3; i++) {
        lim = (float)(delay_s >= 0.0f ? c->pass_s[i] : c->pass_early_s[i]);
        if (rt_absf(delay_s) <= lim) return c->pass_pts[i];
    }
    return 0;
}

/* T16: energy points for used / reference in per cent */
s32 rt_score_energy_pts(const RtScoreConfig *c, s32 pct)
{
    int i;
    for (i = 0; i < 4; i++) if (pct <= c->energy_pct[i]) return c->energy_pts[i];
    return 0;
}

/* T16: height (m) at s from the gradient profile (segment start height + gradient x distance) */
static float path_z_m(const RtPath *p, s32 s)
{
    int i = rt_path_grade_index(p, s);
    float z, d, g;
    if (i < 0) return 0.0f;
    z = (float)(p->grade[i].z_mm / 10);            /* cm: exact below 2^24 (167 km) */
    z = z * 0.01f;
    d = (float)((s - p->grade[i].s) / 10);
    d = d * 0.01f;
    g = (float)p->grade[i].permille_x10;
    g = g * 0.0001f;
    d = d * g;
    z = z + d;
    return z;
}

/* T16: the energy reference (kWh): every section between two C/T stops run at its timetable average speed v:
   0.5 m_eff v^2 (one acceleration) + resistance(v) x distance + m g x height gained, at least 0 per section.
   One float operation per statement (rt_math.h). */
static float energy_ref_kwh(const RtSim *sim)
{
    const RtService *svc = sim->service.svc;
    const RtTrain *t = &sim->train;
    float e = 0.0f, m = t->mass_kg, me = t->mass_eff_kg, d, tt, v, f, g, r, a_n, b_n;
    s32 k, prev = 0;
    int i;
    a_n = 0.0f; b_n = 0.0f;                         /* Davis sums: sum m_t A, sum m_t B */
    for (i = 0; i < t->n; i++) {
        f = t->veh[i].m_kg * 0.001f;
        g = f * t->veh[i].def->davis_a_n_t;
        a_n = a_n + g;
        g = f * t->veh[i].def->davis_b_n_t_ms;
        b_n = b_n + g;
    }
    for (k = 1; k < (s32)svc->n_stop; k++) {
        const RtSvcStop *s0 = &svc->stop[prev], *s1 = &svc->stop[k];
        float sec;
        if (s1->kind == RT_STOP_PASS) continue;
        prev = k;
        if (s0->dep < 0 || s1->arr <= s0->dep || s1->s_stop <= s0->s_stop) continue;
        d = (float)((s1->s_stop - s0->s_stop) / 1000);     /* m */
        tt = (float)(s1->arr - s0->dep);
        v = d / tt;
        f = v * v;                                  /* 0.5 m_eff v^2 */
        f = f * me;
        sec = f * 0.5f;
        r = b_n * v;                                /* resistance: A + B v + 0.5 rho CdA v^2 */
        r = r + a_n;
        f = 0.5f * t->rho;
        f = f * t->cda_m2;
        g = v * v;
        f = f * g;
        r = r + f;
        f = r * d;
        sec = sec + f;
        f = path_z_m(sim->path, s1->s_stop);        /* m g dh */
        g = path_z_m(sim->path, s0->s_stop);
        f = f - g;
        g = m * RT_G;
        f = f * g;
        sec = sec + f;
        if (sec > 0.0f) e = e + sec;
    }
    e = e * 0.000000277777785f;                     /* J -> kWh (1 / 3.6e6) */
    return e;
}

void rt_score_init(RtSim *sim)
{
    RtScoreState *sc = &sim->score;
    const RtService *svc = sim->service.svc;
    u32 k;
    memset(sc, 0, sizeof(*sc));
    rt_score_defaults(&sc->cfg);
    sc->sig_obj = -1;
    sc->appr_stop = -1;
    if (!svc) return;
    for (k = 1; k < svc->n_stop && k < RT_SCORE_MAX_STOPS; k++) {
        sc->stop[k].kind = svc->stop[k].kind;
        sc->stop[k].dep_clock = -1;
        if (svc->stop[k].kind == RT_STOP_PASS) sc->max_bonus += sc->cfg.pass_pts[0];
        else sc->max_bonus += sc->cfg.acc_pts[0] + sc->cfg.time_pts[0] + sc->cfg.comfort_pts;
    }
    sc->max_bonus += sc->cfg.energy_pts[0];      /* T16 driving style */
    sc->energy_ref_kwh = energy_ref_kwh(sim);
}

static s32 speed10(float kmh)
{
    float f = kmh * 10.0f;
    return (s32)f;
}
static s32 x100(float x)
{
    float f = x * 100.0f;
    return (s32)f;
}

static void log_pen(RtSim *sim, int code, s32 pts, s32 a, s32 b, s32 c)
{
    RtScoreState *sc = &sim->score;
    if (sc->n_pen < RT_SCORE_MAX_PEN) {
        RtPenalty *p = &sc->pen[sc->n_pen];
        p->clock_s = sim->clock_s;
        p->s_mm = sim->train.s_front;
        p->a = a; p->b = b; p->c = c;
        p->code = (s16)code;
        p->points = (s16)(pts > 32767 ? 32767 : pts);
    }
    rt_evq_push(&sim->evq, RT_EV_SCORE_PENALTY, sc->n_pen);
    sc->n_pen++;
    sc->penalty += pts;
}

void rt_score_add(RtSim *sim, int code, s32 a, s32 b, s32 c)
{
    s32 pts;
    if (code <= RT_PEN_NONE || code >= RT_PEN_COUNT) return;
    pts = sim->score.cfg.pen[code];
    if (code == RT_PEN_MISSED_STOP && c > 0 && c < RT_SCORE_MAX_STOPS) sim->score.stop[c].missed = 1;
    if (code == RT_PEN_DOORS_EARLY) pts += a > 0 ? a : 0;
    if (code == RT_PEN_DEPART_EARLY) {       /* T13: a = seconds early; free within the grace, then scaled */
        const RtScoreConfig *cf = &sim->score.cfg;
        if (a <= cf->depart_early_grace_s) return;
        pts += cf->depart_early_per_s * (a - cf->depart_early_grace_s);
        if (pts > cf->depart_early_max) pts = cf->depart_early_max;
    }
    log_pen(sim, code, pts, a, b, c);
}

static void end_overspeed(RtSim *sim)
{
    RtScoreState *sc = &sim->score;
    const RtScoreConfig *cf = &sc->cfg;
    int band = 3;
    s32 pts, dur10;
    if (sc->over_max <= cf->over_band_kmh[0]) band = 0;
    else if (sc->over_max <= cf->over_band_kmh[1]) band = 1;
    else if (sc->over_max <= cf->over_band_kmh[2]) band = 2;
    pts = cf->over_base[band] + (s32)((u32)cf->over_rate10[band] * sc->over_steps / 600u);
    dur10 = (s32)(sc->over_steps / 6u);
    /* log at the episode start position/time */
    {
        u32 clk = sim->clock_s;
        s32 s = sim->train.s_front;
        sim->clock_s = sc->over_clock;
        sim->train.s_front = sc->over_s_mm;
        log_pen(sim, RT_PEN_OVERSPEED, pts, speed10(sc->over_max), dur10, sc->over_limit);
        sim->clock_s = clk;
        sim->train.s_front = s;
    }
    sc->in_over = 0;
}

void rt_score_on_stop(RtSim *sim, int idx, s32 err_mm, s32 arr_clock, s32 arr_sub)
{
    RtScoreState *sc = &sim->score;
    const RtScoreConfig *cf = &sc->cfg;
    const RtSvcStop *st;
    RtStopScore *r;
    s32 aerr, d10, pts;
    int i;
    if (idx <= 0 || idx >= RT_SCORE_MAX_STOPS || !sim->service.svc) return;
    st = &sim->service.svc->stop[idx];
    r = &sc->stop[idx];
    r->scored = 1;
    r->err_mm = err_mm;
    r->arr_clock = arr_clock;
    r->arr_sub = arr_sub;
    aerr = err_mm < 0 ? -err_mm : err_mm;
    r->pts_acc = 0;
    for (i = 0; i < 6; i++) if (aerr <= cf->acc_mm[i]) { r->pts_acc = (s16)cf->acc_pts[i]; break; }
    r->pts_time = 0;
    if (st->arr >= 0) {
        d10 = (arr_clock - st->arr) * 10 + (arr_sub * 10) / RT_STEPS_PER_S;
        r->arr_delta_s10 = d10;
        r->pts_time = (s16)rt_score_time_pts(cf, d10);       /* T16: peaked at on time */
    }
    pts = cf->comfort_pts;
    if (sc->appr_stop == idx) {
        r->max_decel = sc->appr_max_decel;
        r->max_jerk = sc->appr_max_jerk;
        r->final_decel = sc->appr_last_decel;
    }
    if (r->max_decel > cf->decel_hard) pts -= cf->comfort_minus_hard;
    else if (r->max_decel > cf->decel_soft) pts -= cf->comfort_minus_soft;
    if (r->max_jerk > cf->jerk_hard) pts -= cf->comfort_minus_hard;
    else if (r->max_jerk > cf->jerk_soft) pts -= cf->comfort_minus_soft;
    if (r->final_decel > cf->jolt_hard) pts -= cf->comfort_minus_hard;
    else if (r->final_decel > cf->jolt_soft) pts -= cf->comfort_minus_soft;
    if (pts < 0) pts = 0;
    r->pts_comfort = (s16)pts;
    r->pts_total = (s16)(r->pts_acc + r->pts_time + r->pts_comfort);
    sc->bonus += r->pts_total;
    rt_evq_push(&sim->evq, RT_EV_SCORE_STOP, idx);
}

void rt_score_on_pass(RtSim *sim, int idx, float delay_s)
{
    RtScoreState *sc = &sim->score;
    s32 pts = rt_score_pass_pts(&sc->cfg, delay_s);     /* T16: peaked at on time */
    sc->n_pass++;
    if (idx > 0 && idx < RT_SCORE_MAX_STOPS) {
        float f = delay_s * 10.0f;
        sc->stop[idx].scored = 2;                      /* timing point passed */
        sc->stop[idx].arr_delta_s10 = (s32)f;
        sc->stop[idx].arr_clock = (s32)sim->clock_s;
        sc->stop[idx].pts_time = (s16)pts;
        sc->stop[idx].pts_total = (s16)pts;
    }
    if (pts >= sc->cfg.pass_pts[0]) sc->n_pass_ok++;
    sc->pass_bonus += pts;
    sc->bonus += pts;
}

void rt_score_on_depart(RtSim *sim, int idx)
{
    if (idx > 0 && idx < RT_SCORE_MAX_STOPS) sim->score.stop[idx].dep_clock = (s32)sim->clock_s;
}

#if RT_T4_HAVE_T3
static void run_over(RtSim *sim, int code)
{
    RtScoreState *sc = &sim->score;
    if (sc->in_over) end_overspeed(sim);
    sc->run_over = (u8)code;
    rt_evq_push(&sim->evq, RT_EV_SCORE_RUN_OVER, code);
    rt_service_fail(sim);
}
#endif

static void score_step(RtSim *sim);

void rt_score_step(RtSim *sim)
{
    score_step(sim);
    sim->st.score_total = sim->score.bonus - sim->score.penalty;
    sim->st.score_penalty = sim->score.penalty;
    sim->st.n_penalties = sim->score.n_pen;
}

static void score_step(RtSim *sim)
{
    RtScoreState *sc = &sim->score;
    const RtScoreConfig *cf = &sc->cfg;
    const RtSimState *st = &sim->st;
    const RtServiceState *sv = &sim->service;
    RtT3View view;
    int lim, moving, em, lvl;
    float excess, flim, decel, d, j;
    u32 k;

    sc->steps++;
    sc->energy_kwh = st->energy_kwh;
    sc->regen_kwh = st->regen_kwh;
    if (sc->run_over) return;
    if (sv->active && (sv->phase == RT_SVP_DONE || sv->phase == RT_SVP_FAILED)) {
        if (sc->in_over) end_overspeed(sim);
        if (sv->phase == RT_SVP_DONE && !sc->energy_done) {  /* T16: driving style, awarded once at the end */
            sc->energy_done = 1;
            sc->energy_bonus = rt_score_energy_pts(cf, sc->energy_pct);
            sc->bonus += sc->energy_bonus;
        }
        return;
    }
    {                                                 /* T16: energy used and its ratio to the reference */
        float f, u;
        f = sc->regen_kwh * cf->regen_credit;
        u = sc->energy_kwh - f;
        sc->energy_used_kwh = u;
        if (sc->energy_ref_kwh > 0.0f) {
            f = u * 100.0f;
            f = f / sc->energy_ref_kwh;
            sc->energy_pct = f < 0.0f ? 0 : (s32)f;
        }
    }
    moving = sim->train.v != 0.0f;
    /* T16 driving style: coasting share of the running time (power off, no electric or friction brake) */
    if (sv->active && sv->phase == RT_SVP_RUN && st->speed_kmh > cf->coast_min_kmh) {
        sc->run_steps++;
        if (st->te_kn == 0.0f && st->eb_kn == 0.0f && st->air_brake_kn < 0.5f) sc->coast_steps++;
        if (sc->run_steps > 0u) sc->coast_pml = (s32)((sc->coast_steps * 1000u) / sc->run_steps);
    }
    rt_t3_view(st, &view);

    /* SPAD (T3's event), scanned from the events pushed during this step */
#if RT_T4_HAVE_T3
    for (k = sim->ev_mark; k != sim->evq.head; k++) {
        const RtEvent *e = &sim->evq.ev[k & (RT_EVQ_SIZE - 1)];
        if (e->code == RT_EV_SPAD) {
            log_pen(sim, RT_PEN_SPAD, cf->pen[RT_PEN_SPAD], speed10(st->speed_kmh), 0, e->arg);
            run_over(sim, RT_PEN_SPAD);
            return;
        }
    }
#else
    (void)k;
#endif

    /* overspeed against the lowest limit over the train (and the train's own maximum) */
    lim = st->limit_kmh;
    if (sv->active && sv->vmax_kmh > 0.0f) {
        int vm = (int)sv->vmax_kmh;
        if (lim <= 0 || vm < lim) lim = vm;
    }
    if (lim > 0) {
        flim = (float)lim;
        excess = st->speed_kmh - flim;
        if (!sc->in_over) {
            if (excess > cf->over_tol_kmh) {
                sc->in_over = 1;
                sc->over_max = excess;
                sc->over_steps = 0;
                sc->over_limit = lim;
                sc->over_clock = sim->clock_s;
                sc->over_s_mm = sim->train.s_front;
            }
        } else {
            sc->over_steps++;
            if (excess > sc->over_max) { sc->over_max = excess; sc->over_limit = lim; }
            if (excess <= 0.0f) end_overspeed(sim);
        }
    }

    /* JKV escalations */
    lvl = view.jkv_level;
    if (lvl > sc->prev_jkv) {
        int code = lvl == RT_VJ_WARNING ? RT_PEN_JKV_WARNING : lvl == RT_VJ_ALARM ? RT_PEN_JKV_ALARM :
                   lvl == RT_VJ_SERVICE ? RT_PEN_JKV_SERVICE : RT_PEN_JKV_EMERGENCY;
        float pf = view.jkv_permitted_kmh;
        log_pen(sim, code, cf->pen[code], speed10(st->speed_kmh), 0, (s32)pf);
    }
    sc->prev_jkv = (u8)lvl;

    /* vigilance brake */
    if (st->vigil_level == RT_VIG_BRAKE && sc->prev_vigil != RT_VIG_BRAKE)
        log_pen(sim, RT_PEN_VIGIL_BRAKE, cf->pen[RT_PEN_VIGIL_BRAKE], speed10(st->speed_kmh), 0, 0);
    sc->prev_vigil = st->vigil_level;

    /* driver's emergency brake while moving */
    em = sim->ctl.brake_valve == RT_BV_EMERGENCY;
    if (em && !sc->prev_emerg && moving)
        log_pen(sim, RT_PEN_EMERGENCY, cf->pen[RT_PEN_EMERGENCY], speed10(st->speed_kmh), 0, 0);
    sc->prev_emerg = (u8)em;

    /* approach to the next stop: comfort in the last approach_m */
    if (sv->active && sv->phase == RT_SVP_RUN && sv->cur > 0) {
        s32 am = (s32)cf->approach_m * 1000, dist = st->next_stop_dist_mm;
        if (sc->appr_stop != sv->cur) {
            sc->appr_stop = sv->cur;
            sc->appr_max_decel = 0.0f; sc->appr_max_jerk = 0.0f; sc->appr_last_decel = 0.0f;
            sc->appr_samples = 0;
        }
        if (moving && dist <= am && dist > -50000) {
            decel = -st->accel_ms2;
            if (decel > sc->appr_max_decel) sc->appr_max_decel = decel;
            sc->appr_last_decel = decel;
            if ((sc->steps % 30u) == 0u) {
                if (sc->appr_samples > 0) {
                    d = st->accel_ms2 - sc->appr_a_prev;
                    j = d * 2.0f;
                    j = rt_absf(j);
                    if (j > sc->appr_max_jerk) sc->appr_max_jerk = j;
                }
                sc->appr_a_prev = st->accel_ms2;
                sc->appr_samples++;
            }
        }
    }
}

/* ================================================ text ================================================ */
typedef struct Buf { char *p; int n, size; } Buf;

static void b_ch(Buf *b, char c) { if (b->n < b->size - 1) { b->p[b->n++] = c; b->p[b->n] = 0; } }
static void b_str(Buf *b, const char *s) { while (*s) b_ch(b, *s++); }
static int  b_col(const Buf *b)
{
    int i = b->n, c = 0;
    while (i > 0 && b->p[i - 1] != '\n') {
        if (((unsigned char)b->p[i - 1] & 0xC0) != 0x80) c++;    /* count UTF-8 characters */
        i--;
    }
    return c;
}
static void b_pad(Buf *b, int col) { while (b_col(b) < col) b_ch(b, ' '); }
static void b_uint(Buf *b, u32 v, int minw)
{
    char t[12];
    int n = 0;
    do { t[n++] = (char)('0' + v % 10u); v /= 10u; } while (v && n < 11);
    while (n < minw) t[n++] = '0';
    while (n > 0) b_ch(b, t[--n]);
}
static void b_int(Buf *b, s32 v, int plus)
{
    if (v < 0) { b_ch(b, '-'); b_uint(b, (u32)(-v), 1); }
    else { if (plus) b_ch(b, '+'); b_uint(b, (u32)v, 1); }
}
/* v / 10^dec with dec decimals */
static void b_fix(Buf *b, s32 v, int dec, int plus)
{
    u32 a, div = 1;
    int i;
    for (i = 0; i < dec; i++) div *= 10u;
    if (v < 0) { b_ch(b, '-'); a = (u32)(-v); }
    else { if (plus) b_ch(b, '+'); a = (u32)v; }
    b_uint(b, a / div, 1);
    if (dec > 0) { b_ch(b, '.'); b_uint(b, a % div, dec); }
}
static void b_clock(Buf *b, s32 c)
{
    if (c < 0) { b_str(b, "--:--:--"); return; }
    b_uint(b, (u32)(c / 3600), 2); b_ch(b, ':');
    b_uint(b, (u32)((c / 60) % 60), 2); b_ch(b, ':');
    b_uint(b, (u32)(c % 60), 2);
}
static void b_dur(Buf *b, s32 s)
{
    if (s < 0) { b_ch(b, '-'); s = -s; }
    b_uint(b, (u32)(s / 60), 1); b_ch(b, ':'); b_uint(b, (u32)(s % 60), 2);
}

int rt_fmt_clock(char *buf, int size, s32 clock_s)
{
    Buf b;
    b.p = buf; b.n = 0; b.size = size;
    if (size > 0) buf[0] = 0;
    b_clock(&b, clock_s);
    return b.n;
}

static const char *stop_name(const RtSim *sim, s32 idx)
{
    const RtService *svc = sim->service.svc;
    if (!svc || idx < 0 || idx >= (s32)svc->n_stop) return "?";
    return svc->stop[idx].name[0] ? svc->stop[idx].name : svc->stop[idx].code;
}
static const char *side_name(s32 side) { return side == RT_SIDE_LEFT ? "left" : side == RT_SIDE_RIGHT ? "right" : "both"; }

static void penalty_text(Buf *b, const RtSim *sim, const RtPenalty *p)
{
    const RtPath *path = sim->path;
    switch (p->code) {
    case RT_PEN_OVERSPEED:
        b_str(b, "Overspeed: "); b_fix(b, p->a, 1, 0); b_str(b, " km/h over the "); b_int(b, p->c, 0);
        b_str(b, " km/h limit, for "); b_fix(b, p->b, 1, 0); b_str(b, " s");
        break;
    case RT_PEN_JKV_WARNING:
        b_str(b, "JKV warning: "); b_fix(b, p->a, 1, 0); b_str(b, " km/h, close to the permitted ");
        b_int(b, p->c, 0); b_str(b, " km/h");
        break;
    case RT_PEN_JKV_ALARM:
        b_str(b, "JKV alarm: "); b_fix(b, p->a, 1, 0); b_str(b, " km/h, over the permitted ");
        b_int(b, p->c, 0); b_str(b, " km/h - brake now");
        break;
    case RT_PEN_JKV_SERVICE:
        b_str(b, "JKV braked the train (service intervention) at "); b_fix(b, p->a, 1, 0);
        b_str(b, " km/h: the permitted speed was "); b_int(b, p->c, 0); b_str(b, " km/h");
        break;
    case RT_PEN_JKV_EMERGENCY:
        b_str(b, "JKV emergency brake at "); b_fix(b, p->a, 1, 0); b_str(b, " km/h (far over the braking curve or a Seis passed)");
        break;
    case RT_PEN_SPAD:
        b_str(b, "Passed signal ");
        if (path && p->c >= 0 && (u32)p->c < path->n_obj && path->obj[p->c].name >= 0 &&
            (u32)path->obj[p->c].name < path->n_str)
            b_str(b, path->str[path->obj[p->c].name]);
        b_str(b, " at Seis (stop) without permission at "); b_fix(b, p->a, 1, 0);
        b_str(b, " km/h. The run ends here");
        break;
    case RT_PEN_VIGIL_BRAKE:
        b_str(b, "Vigilance brake at "); b_fix(b, p->a, 1, 0);
        b_str(b, " km/h: no control action or vigilance key after the lamp and buzzer");
        break;
    case RT_PEN_EMERGENCY:
        b_str(b, "Emergency brake used at "); b_fix(b, p->a, 1, 0); b_str(b, " km/h");
        break;
    case RT_PEN_DOORS_WRONG_SIDE:
        b_str(b, "Doors released on the wrong side ("); b_str(b, side_name(p->a)); b_str(b, ") at ");
        b_str(b, stop_name(sim, p->c)); b_str(b, ": the platform is on the "); b_str(b, side_name(p->b));
        break;
    case RT_PEN_DOORS_NO_PLATFORM:
        b_str(b, "Doors released away from a platform");
        break;
    case RT_PEN_DOORS_NOT_STOP:
        /* T25: no "before stopping at the stop mark" case any more: at the next stop's platform a badly placed
           train's release is refused (RT_DREF_PLACE) and a placed one makes the stop */
        b_str(b, "Doors released at "); b_str(b, stop_name(sim, p->c));
        if (sim->service.svc && p->c >= 0 && p->c < (s32)sim->service.svc->n_stop &&
            sim->service.svc->stop[p->c].kind == RT_STOP_TECHNICAL) b_str(b, ": a technical stop (no passengers)");
        else if (p->c < sim->service.cur) b_str(b, " after the stop there was over (the train had left)");
        else b_str(b, ", which is not a stop for this train");
        break;
    case RT_PEN_DOORS_EARLY:
        b_str(b, "Doors closed "); b_int(b, p->a, 0); b_str(b, " s too early at "); b_str(b, stop_name(sim, p->c));
        b_str(b, " (passengers left behind)");
        break;
    case RT_PEN_DEPART_EARLY:
        b_str(b, "Departed from "); b_str(b, stop_name(sim, p->c)); b_str(b, " "); b_int(b, p->a, 0);
        b_str(b, " s before the departure time ("); b_int(b, sim->score.cfg.depart_early_grace_s, 0);
        b_str(b, " s allowed)");
        break;
    case RT_PEN_MISSED_STOP:
        b_str(b, "Missed the stop at "); b_str(b, stop_name(sim, p->c)); b_str(b, ": ran past the platform");
        break;
    case RT_PEN_RESTOP:
        b_str(b, "Moved again after stopping at "); b_str(b, stop_name(sim, p->c)); b_str(b, " (");
        b_fix(b, p->a, 2, 1); b_str(b, " m from the mark)");
        break;
    default:
        b_str(b, "?");
    }
}

int rt_penalty_text(const RtSim *sim, const RtPenalty *p, char *buf, int size)
{
    Buf b;
    b.p = buf; b.n = 0; b.size = size;
    if (size > 0) buf[0] = 0;
    penalty_text(&b, sim, p);
    return b.n;
}

s32 rt_score_total(const RtSim *sim) { return sim->score.bonus - sim->score.penalty; }

int rt_score_percent(const RtSim *sim)
{
    s32 t = rt_score_total(sim), m = sim->score.max_bonus;
    if (m <= 0 || t <= 0) return 0;
    return (int)((t * 100) / m);
}

char rt_score_grade(const RtSim *sim)
{
    int p = rt_score_percent(sim);
    if (sim->score.run_over || sim->service.result == RT_SVR_FAILED) return 'F';
    if (p >= 95 && sim->score.penalty == 0) return 'S';
    if (p >= 85) return 'A';
    if (p >= 70) return 'B';
    if (p >= 50) return 'C';
    return 'D';
}

int rt_report_card(const RtSim *sim, char *buf, int size)
{
    const RtService *svc = sim->service.svc;
    const RtScoreState *sc = &sim->score;
    const RtServiceState *sv = &sim->service;
    Buf b;
    s32 i, km;
    b.p = buf; b.n = 0; b.size = size;
    if (size > 0) buf[0] = 0;
    if (!svc) { b_str(&b, "no service\n"); return b.n; }

    b_str(&b, "REPORT CARD  "); b_str(&b, svc->kind); b_ch(&b, ' '); b_str(&b, svc->train); b_str(&b, "  ");
    b_str(&b, stop_name(sim, 0)); b_str(&b, " -> "); b_str(&b, stop_name(sim, (s32)svc->n_stop - 1));
    b_str(&b, "  ("); b_str(&b, svc->date); b_str(&b, ")\n");
    b_str(&b, "Result: ");
    if (sc->run_over) {
        b_str(&b, "RUN ENDED - ");
        for (i = 0; i < sc->n_pen && i < RT_SCORE_MAX_PEN; i++)
            if (sc->pen[i].code == sc->run_over) { penalty_text(&b, sim, &sc->pen[i]); break; }
    } else if (sv->result == RT_SVR_COMPLETE) b_str(&b, "service complete");
    else if (sv->result == RT_SVR_FAILED) b_str(&b, "service failed (missed the terminus)");
    else { b_str(&b, "not finished (stopped at "); b_clock(&b, (s32)sim->clock_s); b_ch(&b, ')'); }
    b_ch(&b, '\n');
    b_str(&b, "Departure "); b_clock(&b, svc->stop[0].dep);
    if (sc->stop[(s32)svc->n_stop - 1 < RT_SCORE_MAX_STOPS ? (s32)svc->n_stop - 1 : 0].scored) {
        const RtStopScore *r = &sc->stop[(s32)svc->n_stop - 1];
        b_str(&b, ", arrival "); b_clock(&b, r->arr_clock); b_str(&b, " (timetable ");
        b_clock(&b, svc->stop[svc->n_stop - 1].arr); b_str(&b, "), running time ");
        b_dur(&b, r->arr_clock - svc->stop[0].dep);
    }
    b_ch(&b, '\n');

    b_str(&b, "\nStops                arr sched  arr actual   delta  mark error  dep actual   acc time comf  total\n");
    for (i = 1; i < (s32)svc->n_stop && i < RT_SCORE_MAX_STOPS; i++) {
        const RtSvcStop *st = &svc->stop[i];
        const RtStopScore *r = &sc->stop[i];
        if (st->kind == RT_STOP_PASS) continue;
        b_str(&b, "  "); b_str(&b, stop_name(sim, i));
        if (st->kind == RT_STOP_TECHNICAL) b_str(&b, " (T)");
        b_pad(&b, 21); b_clock(&b, st->arr); b_pad(&b, 32);
        if (r->scored) {
            b_clock(&b, r->arr_clock); b_pad(&b, 43);
            b_fix(&b, r->arr_delta_s10, 1, 1); b_str(&b, " s"); b_pad(&b, 54);
            b_fix(&b, r->err_mm / 10, 2, 1); b_str(&b, " m"); b_pad(&b, 66);
            b_clock(&b, r->dep_clock); b_pad(&b, 78);
            b_int(&b, r->pts_acc, 0); b_pad(&b, 83); b_int(&b, r->pts_time, 0); b_pad(&b, 88);
            b_int(&b, r->pts_comfort, 0); b_pad(&b, 94); b_int(&b, r->pts_total, 0);
        } else b_str(&b, r->missed ? "missed" : "-");
        b_ch(&b, '\n');
        if (r->scored) {
            b_str(&b, "      comfort: max decel "); b_fix(&b, x100(r->max_decel), 2, 0);
            b_str(&b, " m/s2, jerk "); b_fix(&b, x100(r->max_jerk), 2, 0);
            b_str(&b, " m/s3, at standstill "); b_fix(&b, x100(r->final_decel), 2, 0);
            b_str(&b, " m/s2\n");
        }
    }
    b_str(&b, "Arrival time points peak at on time: within "); b_int(&b, sc->cfg.time_s[0], 0); b_str(&b, " s ");
    b_int(&b, sc->cfg.time_pts[0], 0); b_str(&b, ", late <= "); b_int(&b, sc->cfg.time_s[3], 0); b_str(&b, " s / early <= ");
    b_int(&b, sc->cfg.time_early_s[3], 0); b_str(&b, " s at least "); b_int(&b, sc->cfg.time_pts[3], 0);
    b_str(&b, ", beyond 0 (arriving early earns nothing)\n");
    b_str(&b, "Timing points: "); b_int(&b, sc->n_pass_ok, 0); b_ch(&b, '/'); b_int(&b, sc->n_pass, 0);
    b_str(&b, " on time (+-"); b_int(&b, sc->cfg.pass_s[0], 0); b_str(&b, " s: "); b_int(&b, sc->cfg.pass_pts[0], 0);
    b_str(&b, " each; <= "); b_int(&b, sc->cfg.pass_s[1], 0); b_str(&b, " s: "); b_int(&b, sc->cfg.pass_pts[1], 0);
    b_str(&b, "; late <= "); b_int(&b, sc->cfg.pass_s[2], 0); b_str(&b, " / early <= "); b_int(&b, sc->cfg.pass_early_s[2], 0);
    b_str(&b, " s: "); b_int(&b, sc->cfg.pass_pts[2], 0); b_str(&b, ") +"); b_int(&b, sc->pass_bonus, 0); b_ch(&b, '\n');
    for (i = 1; i < (s32)svc->n_stop && i < RT_SCORE_MAX_STOPS; i++) {
        const RtStopScore *r = &sc->stop[i];
        if (svc->stop[i].kind != RT_STOP_PASS || r->scored != 2) continue;
        if (r->pts_time >= sc->cfg.pass_pts[0]) continue;
        b_str(&b, "  "); b_str(&b, stop_name(sim, i)); b_pad(&b, 21); b_clock(&b, svc->stop[i].dep);
        b_pad(&b, 32); b_clock(&b, r->arr_clock); b_pad(&b, 43); b_fix(&b, r->arr_delta_s10, 1, 1);
        b_str(&b, " s"); b_pad(&b, 54); b_str(&b, r->arr_delta_s10 < 0 ? "early" : "late"); b_pad(&b, 78);
        b_str(&b, "+"); b_int(&b, r->pts_time, 0); b_ch(&b, '\n');
    }
    /* T16 driving style */
    b_str(&b, "\nEnergy: used "); b_fix(&b, x100(sc->energy_used_kwh) / 10, 1, 0); b_str(&b, " kWh = ");
    b_int(&b, sc->energy_pct, 0); b_str(&b, " % of the reference "); b_fix(&b, x100(sc->energy_ref_kwh) / 10, 1, 0);
    b_str(&b, " kWh -> ");
    if (sc->energy_done) { b_ch(&b, '+'); b_int(&b, sc->energy_bonus, 0); }
    else b_str(&b, "awarded at the end of the service");
    b_str(&b, "\n  used = "); b_fix(&b, x100(sc->energy_kwh) / 10, 1, 0); b_str(&b, " kWh traction at the wheels - ");
    b_int(&b, x100(sc->cfg.regen_credit), 0); b_str(&b, " % of "); b_fix(&b, x100(sc->regen_kwh) / 10, 1, 0);
    b_str(&b, " kWh fed back by the electric brake; coasted "); b_fix(&b, sc->coast_pml, 1, 0);
    b_str(&b, " % of the running time\n  reference = each section between stops at the timetable's average speed;"
              " save energy by coasting where the timetable allows and braking electrically\n  points: ");
    for (i = 0; i < 4; i++) {
        b_str(&b, "<= "); b_int(&b, sc->cfg.energy_pct[i], 0); b_str(&b, " % = "); b_int(&b, sc->cfg.energy_pts[i], 0);
        b_str(&b, i < 3 ? ", " : "\n");
    }

    b_str(&b, "\nPenalties: "); b_int(&b, sc->n_pen, 0); b_str(&b, " (-"); b_int(&b, sc->penalty, 0); b_str(&b, ")\n");
    for (i = 0; i < sc->n_pen && i < RT_SCORE_MAX_PEN; i++) {
        const RtPenalty *p = &sc->pen[i];
        b_str(&b, "  "); b_clock(&b, (s32)p->clock_s); b_str(&b, "  km ");
        km = p->s_mm / 1000;           /* metres -> km with 3 decimals */
        b_fix(&b, km, 3, 0); b_pad(&b, 24); b_int(&b, -p->points, 0); b_pad(&b, 31);
        penalty_text(&b, sim, p); b_ch(&b, '\n');
    }
    if (sc->n_pen > RT_SCORE_MAX_PEN) { b_str(&b, "  ... and "); b_int(&b, sc->n_pen - RT_SCORE_MAX_PEN, 0); b_str(&b, " more\n"); }

    b_str(&b, "\nScore: bonus "); b_int(&b, sc->bonus, 0); b_str(&b, " - penalties "); b_int(&b, sc->penalty, 0);
    b_str(&b, " = "); b_int(&b, rt_score_total(sim), 0); b_str(&b, " of "); b_int(&b, sc->max_bonus, 0);
    b_str(&b, " ("); b_int(&b, rt_score_percent(sim), 0); b_str(&b, " %)  Grade "); b_ch(&b, rt_score_grade(sim));
    b_ch(&b, '\n');
    return b.n;
}
