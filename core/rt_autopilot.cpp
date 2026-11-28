/* rt_autopilot.cpp - deterministic test driver (rt_autopilot.h). Owner: T4.
   Every float operation is its own statement (rt_math.h RULE 1): the controls it produces feed the sim, so a
   VC6/x87 build must compute exactly the same values as the Mac. */
#include "rt_autopilot.h"
#include "rt_sim.h"
#include "rt_pathx.h"
#include "rt_service.h"
#include "rt_vigil.h"
#include "rt_t3view.h"
#include "rt_math.h"
#include <string.h>

void rt_autopilot_defaults(RtApConfig *c)
{
    c->cruise_margin_kmh = 3.0f;
    c->limit_decel = 0.30f;
    c->react_s = 3.0f;
    c->limit_margin_m = 40.0f;
    c->stop_decel_hi = 0.45f;
    c->stop_decel_lo = 0.28f;
    c->stop_decel_fin = 0.15f;
    c->stop_v_lo_kmh = 45.0f;
    c->stop_v_fin_kmh = 10.0f;
    c->stop_air_off_kmh = 50.0f;
    c->accel_max = 0.5f;
    c->k_speed = 0.5f;
    c->k_int = 0.5f;
    c->lever_rate = 0.8f;
    c->jkv_margin_kmh = 2.5f;
    c->signal_stop_m = 30.0f;
    c->sight_m = 600.0f;
    c->hold_bar = 0.7f;
    c->depart_prep_s = 3;
    c->prep_loco_brake = 0.5f;
    c->lookahead_m = 8000.0f;
    c->time_slack_s = 5;          /* T16: the grid estimate is close (was 15 / 25 with the old estimate) */
    c->stop_slack_s = 5;
    c->time_min_kmh = 40.0f;
    c->cap_near_m = 2000.0f;
    c->cap_decel = 0.12f;
    c->coast_late_s = 10;         /* T16 */
    c->coast_early_s = 20;
    c->coast_early_stop_s = 10;
    c->cap_band_kmh = 4.0f;
    c->coast_floor_frac = 0.65f;
    c->emu_stop_decel_hi = 0.72f;
    c->emu_stop_decel_lo = 0.60f;
    c->emu_stop_decel_fin = 0.28f;
    c->emu_limit_decel = 0.65f;
    c->emu_accel_max = 1.0f;
    c->emu_cruise_margin_kmh = 1.5f;
    c->emu_lever_rate = 1.0f;
    c->ff_ramp_s = 1.5f;
    c->dual_stop_decel_hi = 0.68f;    /* T22 */
    c->dual_lever_rate = 0.7f;
}

/* deterministic square root: bit-trick start + Newton steps, one op per statement */
static float ap_sqrt(float x)
{
    u32 i;
    float y, q;
    int k;
    if (x <= 0.0f) return 0.0f;
    memcpy(&i, &x, 4);
    i = 0x1fbd1df5u + (i >> 1);
    memcpy(&y, &i, 4);
    for (k = 0; k < 4; k++) {
        q = x / y;
        y = y + q;
        y = y * 0.5f;
    }
    return y;
}

/* effective planning decelerations = configured x k_brake (lowered after wheel slides: poor rail) */
static void set_decels(RtAutopilot *ap)
{
    ap->d_lim = ap->cfg.limit_decel * ap->k_brake;
    ap->d_hi = ap->cfg.stop_decel_hi * ap->k_brake;
    ap->d_lo = ap->cfg.stop_decel_lo * ap->k_brake;
    ap->d_fin = ap->cfg.stop_decel_fin * ap->k_brake;
}

void rt_autopilot_init(RtAutopilot *ap, const RtPath *path, const RtService *svc, const RtConsistDef *c)
{
    int i;
    float f, g, brake_sum = 0.0f, vmax = 0.0f;
    memset(ap, 0, sizeof(*ap));
    rt_autopilot_defaults(&ap->cfg);
    ap->path = path;
    ap->svc = svc;
    ap->cls = c->speed_class;
    for (i = 0; i < c->n; i++) {
        const RtVehicleDef *d = &c->veh[i];
        if (d->double_deck) ap->dd = 1;
        f = d->payload_t * c->load;                     /* mass with load, kg, x (1 + k_rot) */
        f = f + d->mass_t;
        f = f * 1000.0f;
        g = 1.0f + d->k_rot;
        f = f * g;
        ap->m_eff = ap->m_eff + f;
        f = d->length_m * 1000.0f;
        ap->len_mm = ap->len_mm + (s32)f;
        if (vmax == 0.0f || d->vmax_kmh < vmax) vmax = d->vmax_kmh;
        f = d->brake_kn * 1000.0f;
        brake_sum = brake_sum + f;
        if (d->te_start_kn > 0.0f) {
            f = d->te_start_kn * 1000.0f;
            ap->te_max = ap->te_max + f;
            f = d->power_kw * 1000.0f;
            ap->p_trac = ap->p_trac + f;
            f = d->eb_max_kn * 1000.0f;
            ap->eb_max = ap->eb_max + f;
            f = d->eb_power_kw * 1000.0f;
            ap->p_eb = ap->p_eb + f;
            if (ap->eb_full_ms == 0.0f) {
                ap->eb_full_ms = d->eb_full_kmh * RT_KMH2MS;
                ap->eb_zero_ms = d->eb_zero_kmh * RT_KMH2MS;
                ap->blend_max = d->brake_kn * 1000.0f;
            }
        }
    }
    ap->vmax_ms = vmax * RT_KMH2MS;
    /* T16: resistance (Davis per vehicle + aero, as the train model), mass, combined control */
    for (i = 0; i < c->n; i++) {
        const RtVehicleDef *d = &c->veh[i];
        float mt;
        mt = d->payload_t * c->load;
        mt = mt + d->mass_t;
        f = mt * 1000.0f;
        ap->m_kg = ap->m_kg + f;
        f = mt * d->davis_a_n_t;
        ap->res_a = ap->res_a + f;
        f = mt * d->davis_b_n_t_ms;
        ap->res_b = ap->res_b + f;
        f = i == 0 ? d->cda_head_m2 : d->cda_tail_m2;
        ap->res_c = ap->res_c + f;
        if (d->brake_kn > 0.0f && d->bc_max_bar > d->bc_contact_bar) {   /* full-service force (combined) */
            float fr;
            g = d->bc_service_bar - d->bc_contact_bar;
            fr = d->bc_max_bar - d->bc_contact_bar;
            fr = g / fr;
            g = d->brake_kn * 1000.0f;
            g = g * fr;
            ap->svc_force = ap->svc_force + g;
        }
        if (d->te_start_kn > 0.0f && ap->combined == 0 && (d->ctrl_mode == RT_CTRL_COMBINED || d->ctrl_mode == RT_CTRL_DUAL)) {
            ap->combined = 1;
            ap->dual = (u8)(d->ctrl_mode == RT_CTRL_DUAL);   /* T22: separate handles, same blended brake */
        }
    }
    ap->res_c = ap->res_c * 0.6f;                       /* 0.5 rho CdA, rho 1.2 */
    if (ap->combined) {                                 /* the blended brake: EMU stop profile */
        ap->cfg.stop_decel_hi = ap->cfg.emu_stop_decel_hi;
        ap->cfg.stop_decel_lo = ap->cfg.emu_stop_decel_lo;
        ap->cfg.stop_decel_fin = ap->cfg.emu_stop_decel_fin;
        ap->cfg.limit_decel = ap->cfg.emu_limit_decel;
        ap->cfg.accel_max = ap->cfg.emu_accel_max;
        ap->cfg.cruise_margin_kmh = ap->cfg.emu_cruise_margin_kmh;
        ap->cfg.lever_rate = ap->cfg.emu_lever_rate;
        if (ap->dual) {                                 /* T22 Sm3: gentler (long-distance comfort, 2 x 338 t) */
            ap->cfg.stop_decel_hi = ap->cfg.dual_stop_decel_hi;
            ap->cfg.lever_rate = ap->cfg.dual_lever_rate;
        }
    }
    ap->lever_lim = 1.0f;
    ap->k_brake = 1.0f;
    set_decels(ap);
    if (c->n > 0) {
        const RtVehicleDef *d = &c->veh[c->n - 1];      /* a coach: brake cylinder data */
        ap->bc_contact = d->bc_contact_bar;
        f = d->bc_max_bar - d->bc_contact_bar;
        ap->air_n_per_bar = brake_sum / f;               /* N per bar of BC above contact */
        f = d->bc_service_bar / RT_BP_FULL_RED;
        ap->bc_per_red = f;                              /* BC bar per bar of BP reduction */
        ap->red_max = RT_BP_FULL_RED;
    }
}

/* electric brake force available from the lever at v (m/s), incl. loco air blending below the fade */
static float eb_cap(const RtAutopilot *ap, float v)
{
    float vd, f, fade, g, h;
    vd = rt_maxf(v, 0.5f);
    f = ap->p_eb / vd;
    f = rt_minf(ap->eb_max, f);
    if (v >= ap->eb_full_ms) return f;
    g = v - ap->eb_zero_ms;
    h = ap->eb_full_ms - ap->eb_zero_ms;
    g = g / h;
    fade = rt_clampf(g, 0.0f, 1.0f);
    g = f * fade;
    h = 1.0f - fade;
    h = f * h;
    h = rt_minf(h, ap->blend_max);
    g = g + h;
    g = rt_maxf(g, 20000.0f);
    return g;
}

static float te_cap(const RtAutopilot *ap, float v)
{
    float vd, f;
    vd = rt_maxf(v, 0.5f);
    f = ap->p_trac / vd;
    f = rt_minf(ap->te_max, f);
    return f;
}

/* stop profile: target speed (m/s) and its deceleration at distance d (m) before the stop point */
static float stop_profile(const RtAutopilot *ap, float d, float *b_out)
{
    const RtApConfig *c = &ap->cfg;
    float vf, vl, dfin, dlo, f, g;
    vf = c->stop_v_fin_kmh * RT_KMH2MS;
    vl = c->stop_v_lo_kmh * RT_KMH2MS;
    f = vf * vf;
    g = 2.0f * ap->d_fin;
    dfin = f / g;                                   /* distance of the final part */
    if (d <= 0.0f) { *b_out = ap->d_fin; return 0.0f; }
    if (d <= dfin) {
        *b_out = ap->d_fin;
        f = g * d;
        return ap_sqrt(f);
    }
    f = vl * vl;
    g = vf * vf;
    f = f - g;
    g = 2.0f * ap->d_lo;
    f = f / g;
    dlo = dfin + f;
    if (d <= dlo) {
        *b_out = ap->d_lo;
        f = d - dfin;
        f = g * f;
        g = vf * vf;
        f = f + g;
        return ap_sqrt(f);
    }
    *b_out = ap->d_hi;
    f = d - dlo;
    g = 2.0f * ap->d_hi;
    f = g * f;
    g = vl * vl;
    f = f + g;
    return ap_sqrt(f);
}

/* braking curve towards speed L (m/s) at distance d (m) with deceleration b, shifted by the reaction distance */
static float limit_curve(const RtAutopilot *ap, float d, float L, float v, float b)
{
    float r, f, g;
    r = v * ap->cfg.react_s;
    d = d - r;
    d = d - ap->cfg.limit_margin_m;
    if (d <= 0.0f) return L;
    f = 2.0f * b;
    f = f * d;
    g = L * L;
    f = f + g;
    return ap_sqrt(f);
}

typedef struct Target { float v; float ff; int bind; } Target;

static void take(Target *t, float v, float ff, int bind)
{
    if (v < t->v) { t->v = v; t->ff = ff; t->bind = bind; }
}

/* lowest limit for our class (+ TS9 for double-deck) of one speed segment, km/h; 0 = no data */
static int seg_limit(const RtAutopilot *ap, const RtSpeedSeg *sg)
{
    int k = rt_path_seg_kmh(sg, ap->cls), t9;
    if (ap->dd) {
        t9 = sg->kmh[RT_SPD_TS9];
        if (t9 > 0 && (k == 0 || t9 < k)) k = t9;
    }
    return k;
}

/* ==== T16 running-time estimate: forward simulation over a 100 m grid ==================================
   Nodes k = 0..g_n at g_s0 + k x 100 m (the last one = g_end). g_l = line speed (limit over the train - margin,
   train max), g_c = g_l with the braking curves (limit drops at limit_decel, the stop profile) folded backwards,
   g_ga = gradient deceleration of each cell. One float operation per statement (rt_math.h). */
static float grid_ds(const RtAutopilot *ap, int k)
{
    s32 a = ap->g_s0 + k * RT_AP_GRID_MM, b = a + RT_AP_GRID_MM;
    float f;
    if (b > ap->g_end) b = ap->g_end;
    f = (float)((b - a) / 1000);                         /* whole metres (<= 100) */
    if (f < 1.0f) f = 1.0f;
    return f;
}

static void build_grid(RtAutopilot *ap, const RtSimState *st, s32 s_end, int stop)
{
    const RtPath *p = ap->path;
    s32 s0 = st->s_front_mm, sk, half = ap->len_mm / 2;
    int n, k, lim, l9;
    float marg, L, f, g, b, dd;
    if (s_end <= s0) s_end = s0 + 1000;
    n = (int)((s_end - s0 + RT_AP_GRID_MM - 1) / RT_AP_GRID_MM);
    if (n > RT_AP_GRID_N) { n = RT_AP_GRID_N; s_end = s0 + n * RT_AP_GRID_MM; stop = 0; }
    ap->g_n = n; ap->g_s0 = s0; ap->g_end = s_end;
    marg = ap->cfg.cruise_margin_kmh * RT_KMH2MS;
    for (k = 0; k <= n; k++) {
        sk = k < n ? s0 + k * RT_AP_GRID_MM : s_end;
        lim = rt_path_speed_min_kmh(p, sk - ap->len_mm, sk, ap->cls);
        if (ap->dd) {
            l9 = rt_path_speed_min_kmh(p, sk - ap->len_mm, sk, RT_SPD_TS9);
            if (l9 > 0 && (lim == 0 || l9 < lim)) lim = l9;
        }
        L = (float)lim;
        L = L * RT_KMH2MS;
        if (lim <= 0) L = ap->vmax_ms;
        L = rt_minf(L, ap->vmax_ms);
        L = L - marg;
        L = rt_maxf(L, 1.0f);
        ap->g_l[k] = L;
        ap->g_c[k] = L;
        if (stop) {                                      /* the stop profile at the stop mark */
            dd = (float)((s_end - sk) / 1000);
            f = stop_profile(ap, dd, &b);
            if (f < ap->g_c[k]) ap->g_c[k] = f;
        }
        if (k < n) {                                     /* gradient at the cell middle (train centre) */
            g = rt_path_grade(p, sk + RT_AP_GRID_MM / 2 - half);
            g = g * 0.00981f;
            ap->g_ga[k] = g;
        }
    }
    {   /* route knowledge: a block that takes a diverging switch shows Aja 35 (rt_signal), and the autopilot passes
           that signal at 35 - margin: a point ceiling at the last train signal before each diverging switch */
        u32 o, q;
        L = 35.0f * RT_KMH2MS;
        L = L - marg;
        for (o = rt_path_first_obj(p, s0); o < p->n_obj && p->obj[o].s <= s_end + 2000000; o++) {
            const RtObject *ob = &p->obj[o];
            s32 sig = -1;
            if (ob->type != RT_OBJ_SWITCH || !(ob->flags & RT_OBJF_DIVERGING)) continue;
            for (q = o; q > 0; q--) {
                const RtObject *sg = &p->obj[q - 1];
                if (sg->s < ob->s - 2000000) break;
                if ((sg->type == RT_OBJ_SIG_MAIN || sg->type == RT_OBJ_SIG_COMBINED || sg->type == RT_OBJ_SIG_BLOCK) &&
                    !(sg->flags & (RT_OBJF_BACKSIDE | RT_OBJF_OTHER_TRACK))) { sig = sg->s; break; }
            }
            if (sig < s0 || sig > s_end) continue;
            k = (int)((sig - s0 + RT_AP_GRID_MM / 2) / RT_AP_GRID_MM);
            if (k > n) k = n;
            if (L < ap->g_c[k]) ap->g_c[k] = L;
        }
    }
    if (stop) ap->g_c[n] = 0.0f;
    for (k = n - 1; k >= 0; k--) {                       /* braking curves backwards: v^2 = v1^2 + 2 b ds */
        f = ap->g_c[k + 1] * ap->g_c[k + 1];
        g = 2.0f * ap->d_lim;
        dd = grid_ds(ap, k);
        g = g * dd;
        f = f + g;
        f = ap_sqrt(f);
        if (f < ap->g_c[k]) ap->g_c[k] = f;
    }
}

/* resistance + gradient deceleration (m/s2) at v in cell k */
static float coast_decel(const RtAutopilot *ap, float v, int k)
{
    float r, f;
    r = ap->res_c * v;
    r = r * v;
    f = ap->res_b * v;
    r = r + f;
    r = r + ap->res_a;
    r = r / ap->m_eff;
    r = r + ap->g_ga[k];
    return r;
}

/* new speed over ds from v with acceleration a (m/s2), not below 0 */
static float v_after(float v, float a, float ds)
{
    float f, g;
    f = v * v;
    g = 2.0f * a;
    g = g * ds;
    f = f + g;
    if (f <= 0.0f) return 0.0f;
    f = ap_sqrt(f);
    return f;
}

/* time (s) from the front to g_end. Before node kmid: cruise capped at V, or (coast) coast down to the floor
   (coast_floor_frac x line speed, >= time_min) and hold it; after kmid: full speed. pt_k[i] = node index of a
   timing point, pt_t[i] gets the time when it is reached. */
static float fsim(const RtAutopilot *ap, float v0, int kmid, float V, int coast, const int *pt_k, float *pt_t, int npt)
{
    float t = 0.0f, v = v0, vn, u, ul, ds, a, te, f, g, fl, avg, vmin, band;
    int k, j = 0;
    vmin = ap->cfg.time_min_kmh * RT_KMH2MS;
    band = ap->cfg.cap_band_kmh * RT_KMH2MS;
    while (j < npt && pt_k[j] <= 0) { pt_t[j] = 0.0f; j++; }
    for (k = 0; k < ap->g_n; k++) {
        int capped = k < kmid;
        ds = grid_ds(ap, k);
        ul = ap->g_c[k + 1];
        f = coast_decel(ap, v, k);
        g = -f;
        vn = v_after(v, g, ds);                          /* coasting */
        te = te_cap(ap, v);                              /* traction: (TE - R) / m - gradient, <= accel_max */
        a = te / ap->m_eff;
        a = a - f;
        a = rt_minf(a, ap->cfg.accel_max);
        if (capped && coast) {
            fl = ap->g_l[k + 1] * ap->cfg.coast_floor_frac;
            fl = rt_maxf(fl, vmin);
            fl = rt_minf(fl, ul);
            if (vn < fl) {                               /* below the floor: hold it */
                f = v_after(v, a, ds);
                vn = rt_minf(f, fl);
                if (v > fl && vn < fl) vn = fl;
            }
        } else {
            u = ul;
            if (capped) u = rt_minf(u, V);
            if (v < u) {
                f = v_after(v, a, ds);
                vn = rt_minf(f, u);
            } else if (capped && V < ul && v > u) {
                vn = rt_maxf(vn, u);                     /* above the cap: coast down to it, held at cap + band */
                f = u + band;
                vn = rt_minf(vn, f);
            } else vn = u;
        }
        vn = rt_minf(vn, ul);
        avg = v + vn;
        avg = avg * 0.5f;
        avg = rt_maxf(avg, 0.5f);
        f = ds / avg;
        t = t + f;
        v = vn;
        while (j < npt && pt_k[j] <= k + 1) { pt_t[j] = t; j++; }
    }
    while (j < npt) { pt_t[j] = t; j++; }
    return t;
}

#define AP_MAX_PTS 32

/* the timetable decision every 5 s: no cap / coast / cruise cap (docs/SERVICE.md 5) */
static void update_cap(RtAutopilot *ap, const RtSim *sim, const RtSimState *st)
{
    const RtService *svc = ap->svc;
    s32 k, n, now = (s32)st->clock_s, s_stop;
    int np = 0, i, j, it, ok, kmid = 0, steer = -1;
    int pk[AP_MAX_PTS], nearpt[AP_MAX_PTS];
    float bud[AP_MAX_PTS], late[AP_MAX_PTS], early[AP_MAX_PTS], pt[AP_MAX_PTS], f, lo, hi, mid, vfull = 0.0f;
    ap->cap_ms = 0.0f;
    ap->coast = 0;
    if (!svc || !st->svc_active || st->svc_phase != RT_SVP_RUN || st->next_stop_idx < 0) return;
    n = st->next_stop_idx;
    s_stop = rt_service_stop_s(sim, n);                  /* T16: formation mark for EMUs */
    {   /* already braking for the stop (its profile within 2 m/s of the speed): no cap, no coasting - the stop
           profile decides the rest */
        float d, b, sp, lv;
        d = (float)((s_stop - st->s_front_mm) / 1000);
        sp = stop_profile(ap, d, &b);
        lv = st->v_ms + 2.0f;
        if (sp < lv) return;
    }
    build_grid(ap, st, s_stop, 1);
    for (k = 1; k <= n && k < (s32)svc->n_stop; k++) {
        const RtSvcStop *sp = &svc->stop[k];
        s32 s_end, tm;
        int stop = sp->kind != RT_STOP_PASS;
        s_end = stop ? rt_service_stop_s(sim, k) : sp->s_ref;
        tm = stop ? sp->arr : sp->dep;
        if (s_end <= st->s_front_mm || tm < 0 || np >= AP_MAX_PTS) continue;
        if (s_end > ap->g_end) break;
        pk[np] = (int)((s_end - ap->g_s0 + RT_AP_GRID_MM / 2) / RT_AP_GRID_MM);
        if (stop) pk[np] = ap->g_n;
        f = (float)(tm - now - (stop ? ap->cfg.stop_slack_s : ap->cfg.time_slack_s));
        bud[np] = f;
        f = (float)(tm - now + (stop ? -ap->cfg.stop_slack_s : ap->cfg.coast_late_s));
        late[np] = f;
        f = (float)(tm - now - (stop ? ap->cfg.stop_slack_s + ap->cfg.coast_early_stop_s : ap->cfg.coast_early_s));
        early[np] = f;
        /* points closer than cap_near_m are not steered for (only the coasting window checks them); the first
           point further away is the one the cap steers for */
        nearpt[np] = !stop && s_end - st->s_front_mm < (s32)ap->cfg.cap_near_m * 1000;
        if (steer < 0 && !nearpt[np]) steer = np;
        np++;
    }
    if (np == 0) return;
    /* full speed: late anyway at some point? then no cap, no coasting */
    fsim(ap, st->v_ms, 0, ap->vmax_ms, 0, pk, pt, np);
    for (i = 0; i < np; i++) if (!nearpt[i] && pt[i] > bud[i]) return;
    f = bud[np - 1] + (float)ap->cfg.stop_slack_s;        /* debug: predicted arrival delay at the next stop */
    ap->est_stop_s = pt[np - 1] - f;
    /* coasting from here: every point at most coast_late_s late or coast_early_s early, the stop on time */
    fsim(ap, st->v_ms, ap->g_n, 0.0f, 1, pk, pt, np);
    ok = 1;
    for (i = 0; i < np; i++) if (pt[i] > late[i] || pt[i] < early[i]) ok = 0;
    if (ok) {
        ap->coast = 1;
        f = bud[np - 1] + (float)ap->cfg.stop_slack_s;
        ap->est_stop_s = pt[np - 1] - f;
        return;
    }
    if (steer < 0) return;
    /* cruise cap up to the steered point, full speed after it: the lowest cap that still makes every point */
    kmid = pk[steer];
    hi = ap->vmax_ms;
    lo = ap->cfg.time_min_kmh * RT_KMH2MS;
    ok = 1;
    fsim(ap, st->v_ms, kmid, lo, 0, pk, pt, np);
    for (i = steer; i < np; i++) if (pt[i] > bud[i]) ok = 0;
    if (ok) {
        ap->cap_ms = lo;
        f = bud[np - 1] + (float)ap->cfg.stop_slack_s;
        ap->est_stop_s = pt[np - 1] - f;
        return;
    }
    for (it = 0; it < 14; it++) {
        mid = lo + hi;
        mid = mid * 0.5f;
        fsim(ap, st->v_ms, kmid, mid, 0, pk, pt, np);
        ok = 1;
        for (j = steer; j < np; j++) if (pt[j] > bud[j]) ok = 0;
        if (ok) hi = mid; else lo = mid;
    }
    vfull = ap->vmax_ms - 0.5f;
    if (hi < vfull) ap->cap_ms = hi;
    fsim(ap, st->v_ms, kmid, hi, 0, pk, pt, np);
    f = bud[np - 1] + (float)ap->cfg.stop_slack_s;
    ap->est_stop_s = pt[np - 1] - f;
}

/* the targets ahead: speed limits, stop, signals, JKV */
/* T22: stop this far (m) before a Seis signal / JKV zero target dist_mm ahead: signal_stop_m, but when the next
   scheduled stop mark lies before it and closer than that (an exit signal just past the mark, e.g. Pasila track 4
   for a 320 m Sm3 pair), at the mark (at least 5 m before the signal) - the stop profile decides */
static float seis_margin(const RtApConfig *c, const struct RtSimState *st, s32 dist_mm, int use_stop)
{
    s32 gap;
    float g;
    if (!use_stop || !st->svc_active || st->next_stop_idx < 0 || st->next_stop_dist_mm <= 0) return c->signal_stop_m;
    gap = dist_mm - st->next_stop_dist_mm;
    if (gap < 5000) return c->signal_stop_m;
    g = (float)(gap / 10);                          /* cm, exact */
    g = g * 0.01f;
    if (g >= c->signal_stop_m) return c->signal_stop_m;
    return g;
}

static Target plan(RtAutopilot *ap, const RtSimState *st, const RtT3View *vw, int use_stop)
{
    const RtApConfig *c = &ap->cfg;
    const RtPath *p = ap->path;
    Target t;
    float v = st->v_ms, f, g, L, d, b, marg, mf;
    int lim, i, i0;
    s32 front = st->s_front_mm, look;

    marg = c->cruise_margin_kmh * RT_KMH2MS;
    /* cruise: limit over the train, the train's own maximum */
    lim = st->limit_kmh;
    f = (float)lim;
    f = f * RT_KMH2MS;
    if (lim <= 0) f = ap->vmax_ms;
    f = rt_minf(f, ap->vmax_ms);
    f = f - marg;
    if (ap->cap_ms > 0.0f) f = rt_minf(f, ap->cap_ms);    /* running early: timetable cruise cap */
    t.v = rt_maxf(f, 1.0f);
    t.ff = 0.0f;
    t.bind = RT_APB_CRUISE;

    /* speed limit drops ahead (route knowledge) */
    f = c->lookahead_m * 1000.0f;
    look = (s32)f;
    i0 = rt_path_speed_index(p, front);
    for (i = i0 + 1; i >= 1 && i < (int)p->n_speed && p->speed[i].s < front + look; i++) {
        lim = seg_limit(ap, &p->speed[i]);
        if (lim <= 0) continue;
        L = (float)lim;
        L = L * RT_KMH2MS;
        L = L - marg;
        if (L >= t.v) continue;
        d = (float)((p->speed[i].s - front) / 1000);  /* whole metres: exact small ints */
        f = limit_curve(ap, d, L, v, ap->d_lim);
        take(&t, f, -ap->d_lim, RT_APB_LIMIT);
    }


    /* the scheduled stop */
    if (use_stop && st->svc_active && st->next_stop_idx >= 0) {
        d = (float)(st->next_stop_dist_mm / 10);          /* cm */
        d = d * 0.01f;
        f = stop_profile(ap, d, &b);
        g = -b;
        take(&t, f, g, RT_APB_STOP);
    }

    /* the next signal */
    if (vw->sig_obj >= 0) {
        d = (float)(vw->sig_dist_mm / 10);
        d = d * 0.01f;
        if (vw->sig_aspect == RT_VA_SEIS) {
            g = seis_margin(c, st, vw->sig_dist_mm, use_stop);
            d = d - g;
            f = stop_profile(ap, d, &b);
            g = -b;
            take(&t, f, g, RT_APB_SIGNAL);
        } else if (vw->sig_aspect == RT_VA_AJA35) {
            L = 35.0f * RT_KMH2MS;
            L = L - marg;
            f = limit_curve(ap, d, L, v, ap->d_lim);
            take(&t, f, -ap->d_lim, RT_APB_AJA35);
        }
    }

    /* JKV display */
    if (vw->jkv_on && vw->jkv_permitted_kmh > 0.0f) {
        f = vw->jkv_permitted_kmh - c->jkv_margin_kmh;
        f = f * RT_KMH2MS;
        f = rt_maxf(f, 0.5f);
        take(&t, f, 0.0f, RT_APB_JKV);
        if (vw->jkv_target_dist_mm > 0) {
            int sig_target = vw->jkv_cause == RT_VC_OPASTIN || vw->jkv_cause == RT_VC_SEIS ||
                             vw->jkv_cause == RT_VC_VARATTU;
            int sig_clear = vw->sig_obj >= 0 && (vw->sig_aspect == RT_VA_AJA || vw->sig_aspect == RT_VA_AJA35);
            d = (float)(vw->jkv_target_dist_mm / 10);
            d = d * 0.01f;
            mf = c->jkv_margin_kmh * RT_KMH2MS;
            L = vw->jkv_target_kmh * RT_KMH2MS;
            if (sig_target && sig_clear) {
                /* the driver sees the signal is clear: JKV only lacks the update, approach at supervision speed */
                L = 8.0f * RT_KMH2MS;
                f = limit_curve(ap, d, L, v, ap->d_lim);
                take(&t, f, -ap->d_lim, RT_APB_JKV_TARGET);
            } else if (L <= 0.0f && use_stop && st->svc_active && st->next_stop_idx >= 0 &&
                       st->next_stop_dist_mm <= vw->jkv_target_dist_mm) {
                /* a zero target behind our stop mark (buffer stop, end of the route): the stop profile covers it */
            } else if (L <= 0.0f) {
                g = seis_margin(c, st, vw->jkv_target_dist_mm, use_stop);
                d = d - g;
                f = stop_profile(ap, d, &b);
                g = -b;
                take(&t, f, g, RT_APB_JKV_TARGET);
            } else {
                L = L - mf;
                L = rt_maxf(L, 1.0f);
                f = limit_curve(ap, d, L, v, ap->d_lim);
                take(&t, f, -ap->d_lim, RT_APB_JKV_TARGET);
            }
        }
    }
    /* well below a braking curve: no feed-forward yet (on it, keep it: no on/off chatter) */
    f = v + 1.0f;
    if (t.v > f && t.bind != RT_APB_STOP && t.bind != RT_APB_SIGNAL) t.ff = 0.0f;
    return t;
}

static float rate_to(float x, float target, float rate)
{
    float y = rt_ramp(x, target, rate, RT_DT);
    return y;
}

static void ap_step(RtAutopilot *ap, const RtSim *sim, RtControls *ctl);

void rt_autopilot_step(RtAutopilot *ap, const RtSim *sim, RtControls *ctl)
{
    ap->path = sim_path(sim);       /* T22: the sim's speed profile (a tilting train's tilting limits) */
    ap_step(ap, sim, ctl);
    if (ap->dual) {                 /* T22 RT_CTRL_DUAL: the same demand on the two handles */
        if (ctl->lever < 0.0f) { ctl->brake_handle = -ctl->lever; ctl->lever = 0.0f; }
        else ctl->brake_handle = 0.0f;
    }
}

static void ap_step(RtAutopilot *ap, const RtSim *sim, RtControls *ctl)
{
    const RtSimState *st = sim_state(sim);
    const RtApConfig *c = &ap->cfg;
    RtT3View vw;
    Target t;
    float v = st->v_ms, a_cmd, f, g, h, need, cap, capb, lever_t, red_t, air_auto, rate, bc;
    int standing = st->v_ms == 0.0f, hold = 0, go = 1, use_stop = 1, stopping, block, prep = 0;
    int phase = st->svc_active ? st->svc_phase : -1;

    rt_t3_view(st, &vw);
    if ((ap->steps % 300u) == 0u) update_cap(ap, sim, st);
    ap->steps++;

    /* vigilance: a short press of the key when the lamp lights */
    ctl->vigilance_ack = 0;
    if (st->vigil_level >= RT_VIG_LAMP && !ap->ack_prev) ctl->vigilance_ack = 1;
    ap->ack_prev = ctl->vigilance_ack;

    /* service: doors, dwell, departure */
    ctl->doors = RT_DOORCMD_NONE;                   /* T19: one-step door commands */
    if (st->svc_active) {
        const RtSvcStop *sp = (ap->svc && st->next_stop_idx >= 0) ? &ap->svc->stop[st->next_stop_idx] : 0;
        if (phase == RT_SVP_DONE || phase == RT_SVP_FAILED) { hold = 1; go = 0; }
        else if (phase == RT_SVP_STOPPED || phase == RT_SVP_DWELL) {
            hold = 1; go = 0;
            if (standing && sp && sp->kind == RT_STOP_COMMERCIAL && st->doors == RT_DOORS_CLOSED &&
                phase == RT_SVP_STOPPED)
                ctl->doors = (u8)(sp->side == RT_SIDE_RIGHT ? RT_DOORCMD_RIGHT : RT_DOORCMD_LEFT);
        } else if (phase == RT_SVP_READY) {
            use_stop = 0;
            if (standing) {
                if (sp && sp->dep >= 0 && (s32)st->clock_s < sp->dep) {
                    hold = 1; go = 0;
                    if (sp->dep - (s32)st->clock_s <= c->depart_prep_s) prep = 1;   /* get ready to go */
                }
                if (vw.sig_obj >= 0 && vw.sig_aspect == RT_VA_SEIS) {
                    if (vw.sig_dist_mm <= (s32)c->sight_m * 1000) { hold = 1; go = 0; prep = 0; }
                }
            }
        }
    }

    /* main breaker tripped (neutral section, undervoltage): switch off, then on again with the lever at 0 */
    if (!st->main_breaker && st->panto == RT_PANTO_UP) {
        if (ctl->main_breaker) ctl->main_breaker = 0;
        else if (st->line_ok) ctl->main_breaker = 1;
    }

    if (hold && standing && ap->combined) {
        /* T16 combined control: the holding brake holds the train with the controller at 0; traction at the
           departure time releases it */
        ap->red_bar = 0.0f;
        ctl->brake_valve = RT_BV_RUNNING;
        ctl->brake_reduction_bar = 0.0f;
        ctl->loco_brake = 0.0f;
        ap->lever = rate_to(ap->lever, 0.0f, 0.5f);
        ctl->lever = ap->lever;
        ap->integ = 0.0f;
        ap->coasting = 0;
        ap->v_tgt_kmh = 0.0f; ap->a_cmd = 0.0f; ap->bind = RT_APB_HOLD;
        return;
    }
    if (hold && standing && prep) {
        /* departure in a moment: release the train brake (traction needs the brake pipe charged), hold the
           train on the loco brake, which releases fast when the power comes on at the departure time */
        ap->red_bar = 0.0f;
        ctl->brake_valve = RT_BV_RUNNING;
        ctl->brake_reduction_bar = 0.0f;
        ctl->loco_brake = c->prep_loco_brake;
        ap->lever = rate_to(ap->lever, 0.0f, 0.5f);
        ctl->lever = ap->lever;
        ap->integ = 0.0f;
        ap->v_tgt_kmh = 0.0f; ap->a_cmd = 0.0f; ap->bind = RT_APB_HOLD;
        return;
    }
    if (hold && standing) {
        /* stand with the train brake applied; let the lever come back to 0 once the air holds */
        ap->red_bar = c->hold_bar;
        ctl->loco_brake = 0.0f;
        ctl->brake_valve = RT_BV_SERVICE;
        ctl->brake_reduction_bar = ap->red_bar;
        if (st->bc_train_bar > 0.6f) ap->lever = rate_to(ap->lever, 0.0f, 0.5f);
        ctl->lever = ap->lever;
        ap->integ = 0.0f;
        ap->v_tgt_kmh = 0.0f; ap->a_cmd = 0.0f; ap->bind = RT_APB_HOLD;
        return;
    }
    (void)go;

    t = plan(ap, st, &vw, use_stop && phase == RT_SVP_RUN);
    if (t.bind == RT_APB_CRUISE && ap->cap_ms > 0.0f) {
        /* T16: the timetable cap binds, but a real restriction (limit drop, signal, JKV, stop) whose curve the train
           has reached takes over: its braking must not be limited to the gentle cap deceleration */
        Target t2;
        float cs = ap->cap_ms;
        ap->cap_ms = 0.0f;
        t2 = plan(ap, st, &vw, use_stop && phase == RT_SVP_RUN);
        ap->cap_ms = cs;
        f = t2.v - 0.3f;
        if (t2.bind != RT_APB_CRUISE && v >= f) t = t2;
    }
    /* T16 combined (EMU): the blended brake answers at once, so ease the feed-forward in over ff_ramp_s when a
       braking curve starts to bind (comfort: jerk < 0.5 m/s3 at the stop) */
    if (t.ff < 0.0f && ap->combined) {
        if (ap->ff_steps < 0xFFFFu) ap->ff_steps++;
        f = (float)ap->ff_steps;
        g = c->ff_ramp_s * 60.0f;
        f = f / g;
        f = rt_minf(f, 1.0f);
        t.ff = t.ff * f;
    } else ap->ff_steps = 0;
    stopping = t.bind == RT_APB_STOP || t.bind == RT_APB_SIGNAL ||
               (t.bind == RT_APB_JKV_TARGET && vw.jkv_target_kmh <= 0.0f);

    /* T16 coasting (power off, brakes released) while only the cruise binds: the timetable allows coasting from
       here (down to the floor, then hold it), or the train is above the timetable cap */
    ap->coast_prev = ap->coasting;
    ap->coasting = 0;
    if (t.bind == RT_APB_CRUISE && !standing) {
        float lv, fl, top;
        lv = (float)st->limit_kmh;
        lv = lv * RT_KMH2MS;
        if (st->limit_kmh <= 0) lv = ap->vmax_ms;
        lv = rt_minf(lv, ap->vmax_ms);
        f = c->cruise_margin_kmh * RT_KMH2MS;
        lv = lv - f;
        top = lv + 0.3f;
        if (ap->coast) {
            fl = lv * c->coast_floor_frac;
            g = c->time_min_kmh * RT_KMH2MS;
            fl = rt_maxf(fl, g);
            fl = rt_minf(fl, t.v);                         /* never above the cruise speed (low limits) */
            if (v > fl && v <= top) ap->coasting = 1;
            else if (v <= fl) t.v = fl;
        } else if (ap->cap_ms > 0.0f && v <= top) {
            /* above the cap: coast (from cap + 1 km/h, or still coasting); from cap + band brake to it */
            f = c->cap_band_kmh * RT_KMH2MS;
            f = t.v + f;
            g = t.v + 0.28f;
            if (v <= f && (v > g || (ap->coast_prev && v > t.v))) ap->coasting = 1;
        }
    }

    /* acceleration demand: feed-forward of the curve + speed error */
    f = t.v - v;
    f = f * c->k_speed;
    a_cmd = t.ff + f;
    g = -0.9f;
    if (ap->combined) {                                 /* T16: blended brake: stay within the comfort limit */
        g = -ap->d_hi;
        g = g - 0.03f;
    }
    a_cmd = rt_clampf(a_cmd, g, c->accel_max);
    if (t.bind == RT_APB_CRUISE && ap->cap_ms > 0.0f) {
        g = -c->cap_decel;                              /* slowing for the timetable: coast / light brake */
        a_cmd = rt_maxf(a_cmd, g);
    }
    if (standing && t.v < 0.3f) a_cmd = -0.2f;          /* nothing to go for: stay */

    /* integrator on the acceleration error (model errors: mass, curves, wind); frozen while coasting */
    if (ap->coasting) {
    } else if (!standing) {
        f = a_cmd - st->accel_ms2;
        /* T22 dual (Sm3): integrate steady errors only - during a step of the demand (traction -> stop braking) the
           error is the brake / drive build-up lag, and winding the integrator up on it overshoots the comfort limit
           once the brake has caught up (0.81 m/s2 in the last 200 m before a stop) */
        if (ap->dual && (f > 0.15f || f < -0.15f)) f = 0.0f;
        f = f * c->k_int;
        f = f * RT_DT;
        f = f * ap->m_eff;
        ap->integ = ap->integ + f;
        g = ap->m_eff * 0.08f;
        h = -g;
        ap->integ = rt_clampf(ap->integ, h, g);
    } else ap->integ = 0.0f;

    /* force needed from the drive / brakes: m a + resistance - gravity (+ along the travel direction) */
    need = ap->m_eff * a_cmd;
    f = st->resist_kn * 1000.0f;
    need = need + f;
    f = st->grade_kn * 1000.0f;
    need = need - f;
    need = need + ap->integ;

    /* train air brake force now (from the coach BC gauge) */
    bc = st->bc_train_bar - ap->bc_contact;
    bc = rt_maxf(bc, 0.0f);
    air_auto = bc * ap->air_n_per_bar;

    cap = eb_cap(ap, v);
    block = st->trac_block & ~RT_TB_LEVER_ZERO;
    ap->air_hold++;
    f = cap * 0.05f;
    if (need >= 0.0f && ap->red_bar > 0.0f && need < f) need = -1.0f;   /* keep the air on a brief zero crossing */
    if (need >= 0.0f) {
        /* traction: release the air first; power only when nothing blocks it */
        if (ap->red_bar > 0.0f) {
            ap->red_bar = 0.0f;
            ap->air_hold = 0;
        }
        f = te_cap(ap, v);
        lever_t = need / f;
        lever_t = rt_clampf(lever_t, 0.0f, 1.0f);
        if (block || (st->trac_block & RT_TB_LEVER_ZERO && ap->lever > 0.0f)) lever_t = 0.0f;
    } else if (ap->combined) {
        /* T16 combined control: the blended brake gives demand x the full-service force at any speed */
        need = -need;
        f = need / ap->svc_force;
        lever_t = -f;
        lever_t = rt_clampf(lever_t, -1.0f, 0.0f);
        g = -ap->lever_lim;
        lever_t = rt_maxf(lever_t, g);
        ap->red_bar = 0.0f;
    } else {
        need = -need;                                   /* braking force wanted, N */
        capb = cap * ap->lever_lim;                     /* what the e-brake gives on this rail (eased after slides) */
        f = capb * 0.85f;
        g = c->stop_air_off_kmh * RT_KMH2MS;
        /* final part of a stop: electric / blended only, unless the rail is poor (the e-brake on the loco's
           wheels alone can't hold the profile there: keep the coaches' air on) */
        h = t.v + 0.3f;                                 /* T16: ... unless the train is above the profile */
        if (stopping && v < g && v <= h && ap->k_brake >= 1.0f && ap->lever_lim >= 1.0f) red_t = 0.0f;
        else if (need > f && (ap->red_bar > 0.0f || ap->air_hold > 240u || need > capb)) {
            h = capb * 0.65f;
            h = need - h;                               /* air share */
            h = h / ap->air_n_per_bar;
            h = h + ap->bc_contact;
            red_t = h / ap->bc_per_red;
            red_t = rt_clampf(red_t, 0.4f, ap->red_max);
            f = red_t * 10.0f;                          /* round up to 0.1 bar */
            f = (float)(s32)f;
            red_t = f * 0.1f;
            red_t = red_t + 0.1f;
            red_t = rt_minf(red_t, ap->red_max);
            if (red_t < ap->red_bar) red_t = ap->red_bar;
        } else red_t = ap->red_bar;
        /* graduated release when the lever has little to do */
        f = need - air_auto;
        g = capb * 0.15f;
        if (red_t > 0.0f && red_t == ap->red_bar && f < g && ap->air_hold > 120u) {
            red_t = ap->red_bar - 0.1f;
            if (red_t < 0.35f) {
                h = capb * 0.7f;                        /* full release only if the lever can take it all */
                red_t = need < h ? 0.0f : ap->red_bar;
            }
        }
        if (red_t != ap->red_bar) { ap->red_bar = red_t; ap->air_hold = 0; }
        f = need - air_auto;
        lever_t = f / cap;
        lever_t = -lever_t;
        lever_t = rt_clampf(lever_t, -1.0f, 0.0f);
        /* wheel-slide lamp (genuinely poor rail: the e-brake is beyond the adhesion): ease the e-brake off */
        g = -ap->lever_lim;
        lever_t = rt_maxf(lever_t, g);
    }
    /* a wheel slide means less adhesion than planned for: plan gentler braking from now on (a driver would,
       too), and sand while the slide/slip lamps are lit */
    if (st->slide) ap->slide_steps++;                        /* leaky count: the lamp flickers at the limit */
    else if (ap->slide_steps > 0u && (ap->steps & 3u) == 0u) ap->slide_steps--;
    if (ap->slide_steps >= 90u) {                            /* slid for ~1.5 s: the rail is poor */
        ap->slide_steps = 0u;
        if (ap->k_brake > 0.55f) {
            ap->k_brake = ap->k_brake - 0.1f;
            set_decels(ap);
        }
    }
    ctl->sander = (u8)(st->slide || st->slip);
    if (st->slide) ap->lever_lim = ap->lever_lim - 0.02f;
    else ap->lever_lim = ap->lever_lim + 0.002f;
    ap->lever_lim = rt_clampf(ap->lever_lim, 0.5f, 1.0f);

    if (ap->coasting) {                                      /* T16: power off, train brake released */
        lever_t = 0.0f;
        if (ap->red_bar > 0.0f) { ap->red_bar = 0.0f; ap->air_hold = 0; }
    }
    /* lever rate: faster when well above the target speed */
    rate = c->lever_rate;
    f = t.v + 0.6f;
    if (v > f && !ap->combined) rate = rate * 2.0f;   /* T16: not for the blended brake (jerk) */
    if (ap->lever > 0.0f && lever_t < 0.0f) lever_t = 0.0f; /* through neutral first */
    ap->lever = rate_to(ap->lever, lever_t, rate);
    if (!st->main_breaker && ap->lever > 0.0f) ap->lever = 0.0f;

    ctl->lever = ap->lever;
    if (ap->red_bar > 0.0f) {
        ctl->brake_valve = RT_BV_SERVICE;
        ctl->brake_reduction_bar = ap->red_bar;
    } else {
        ctl->brake_valve = RT_BV_RUNNING;
        ctl->brake_reduction_bar = 0.0f;
    }
    ctl->loco_brake = 0.0f;
    f = t.v * RT_MS2KMH;
    ap->v_tgt_kmh = f;
    ap->a_cmd = a_cmd;
    ap->bind = t.bind;
}
