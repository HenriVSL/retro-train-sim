/* test_aid.cpp - T13 tests: JKV preview in HELPFUL mode, the driving aid (sim_aid), the early-departure grace.
   Called from test_main.cpp: test_aid_all(stock_dir, &pass, &fail). Builds with Mac clang and VC6. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "../rt_sim_int.h"
#include "../rt_aid.h"
#include "../rt_pathload.h"
#include "../rt_pathx.h"
#include "../rt_math.h"

static int s_pass, s_fail;
static const char *s_stock = "../data/stock";
static u8 s_mem[6u * 1024u * 1024u];
static u8 s_mem2[6u * 1024u * 1024u];
static RtConsistDef s_ic;

static void ck(int ok, const char *what, double a, double b)
{
    if (ok) { s_pass++; return; }
    s_fail++;
    printf("FAIL (aid): %s [%g, %g]\n", what, a, b);
}

static char *read_all(const char *path, u32 *len)
{
    FILE *f = fopen(path, "rb");
    long n;
    char *buf;
    if (!f) return 0;
    fseek(f, 0, SEEK_END); n = ftell(f); fseek(f, 0, SEEK_SET);
    buf = (char *)malloc((size_t)n + 1);
    if (!buf || fread(buf, 1, (size_t)n, f) != (size_t)n) { fclose(f); free(buf); return 0; }
    buf[n] = 0; fclose(f); *len = (u32)n;
    return buf;
}

static int load_vehicle(const char *name, RtVehicleDef *v)
{
    char p[512];
    u32 len;
    char *t;
    int ok;
    sprintf(p, "%s/%s.txt", s_stock, name);
    t = read_all(p, &len);
    if (!t) return 0;
    ok = rt_vehicle_parse(t, len, v);
    free(t);
    return ok;
}

static int load_consist_file(const char *name, RtConsistDef *c)
{
    char p[512];
    u32 len;
    char *t;
    int i;
    sprintf(p, "%s/%s.txt", s_stock, name);
    t = read_all(p, &len);
    if (!t) return 0;
    rt_consist_parse(t, len, c);
    free(t);
    for (i = 0; i < c->n; i++) if (!load_vehicle(c->file[i], &c->veh[i])) return 0;
    return 1;
}

/* ---- synthetic path: 30 km level, 160 km/h, 50 km/h from 15 to 16 km. Combined signals at 1, 5, 20, 28 km
   with balise groups 10 m before (JKV equipped). ------------------------------------------------------------ */
#define KM 1000000
static RtObject   s_obj[16];
static RtSpeedSeg s_spd[3];
static RtGradeSeg s_grd[1];
static RtCurveSeg s_crv[1];
static RtPath     s_path;

static void addo(u32 *n, s32 s, int type, u8 asp, s32 aux, s32 aux2)
{
    RtObject *o = &s_obj[(*n)++];
    memset(o, 0, sizeof(*o));
    o->s = s; o->type = (u8)type; o->aspects = asp; o->aux = aux; o->aux2 = aux2; o->name = -1;
}

static void build_path(int with_signals)
{
    static const int km[4] = { 1, 5, 20, 28 };
    u32 n = 0, i;
    memset(s_spd, 0, sizeof(s_spd));
    s_spd[0].s = 0;       s_spd[0].kmh[RT_SPD_LOCO] = 160; s_spd[0].kmh[RT_SPD_EMU] = 160;
    s_spd[1].s = 15 * KM; s_spd[1].kmh[RT_SPD_LOCO] = 50;  s_spd[1].kmh[RT_SPD_EMU] = 50;
    s_spd[2].s = 16 * KM; s_spd[2].kmh[RT_SPD_LOCO] = 160; s_spd[2].kmh[RT_SPD_EMU] = 160;
    memset(s_grd, 0, sizeof(s_grd));
    memset(s_crv, 0, sizeof(s_crv));
    if (with_signals)
        for (i = 0; i < 4; i++) {
            addo(&n, km[i] * KM - 10000, RT_OBJ_BALISE_GROUP, 0, (s32)n + 1, 0);
            addo(&n, km[i] * KM, RT_OBJ_SIG_COMBINED, 0x77, 0, 0);
        }
    memset(&s_path, 0, sizeof(s_path));
    s_path.length_mm = 30 * KM;
    s_path.n_speed = 3; s_path.speed = s_spd;
    s_path.n_grade = 1; s_path.grade = s_grd;
    s_path.n_curve = 1; s_path.curve = s_crv;
    s_path.n_obj = n; s_path.obj = s_obj;
}

/* a small service: stop 0 at the start, stop 1 (terminus) at 29 km, an optional standing ghost */
#define T0 (9 * 3600)
static RtSvcStop    s_stops[2];
static RtSvcGhost   s_gh[1];
static RtSvcGhostPt s_gp[2];
static RtService    s_svc;

static void svc_reset(s32 start_front, s32 dep, s32 ghost_s)
{
    memset(&s_svc, 0, sizeof(s_svc));
    memset(s_stops, 0, sizeof(s_stops));
    memset(s_gh, 0, sizeof(s_gh));
    strcpy(s_svc.id, "t13");
    s_svc.start_s = start_front;
    s_svc.start_time = T0;
    s_svc.end_s = 29 * KM;
    s_svc.len_m = 204;
    strcpy(s_stops[0].code, "A"); s_stops[0].s_ref = start_front; s_stops[0].s_stop = start_front;
    s_stops[0].arr = -1; s_stops[0].dep = dep; s_stops[0].kind = RT_STOP_COMMERCIAL;
    strcpy(s_stops[1].code, "B"); s_stops[1].s_ref = 29 * KM; s_stops[1].s_stop = 29 * KM;
    s_stops[1].arr = T0 + 3600; s_stops[1].dep = -1; s_stops[1].kind = RT_STOP_COMMERCIAL;
    s_svc.n_stop = 2; s_svc.stop = s_stops;
    s_svc.ghost = s_gh; s_svc.n_ghost = 0;
    if (ghost_s > 0) {             /* a 150 m train standing at ghost_s for the whole test */
        s_svc.n_ghost = 1;
        strcpy(s_gh[0].train, "G"); strcpy(s_gh[0].kind, "R");
        s_gh[0].len_m = 150; s_gh[0].n_pt = 2; s_gh[0].pt = s_gp;
        s_gp[0].s = ghost_s;     s_gp[0].arr = T0 - 100; s_gp[0].dep = T0 + 3000; s_gp[0].stops = 1;
        s_gp[1].s = ghost_s + 1; s_gp[1].arr = T0 + 3001; s_gp[1].dep = T0 + 3001; s_gp[1].stops = 1;
        s_gh[0].enter_s = ghost_s; s_gh[0].exit_s = ghost_s + 1;
    }
}

typedef struct ARun {
    RtArena a;
    RtSim *sim;
    RtControls c;
    const RtSimState *st;
    u32 ev[400];
} ARun;

static int aopen(ARun *r, u8 *mem, const RtPath *p, const RtConsistDef *cons, s32 start_mm, float v0_kmh,
                 const RtService *svc)
{
    RtSimOptions o;
    memset(r, 0, sizeof(*r));
    r->a.base = mem; r->a.size = sizeof(s_mem);
    sim_default_options(&o);
    o.start_front_mm = start_mm;
    o.start_speed_kmh = v0_kmh;
    r->sim = sim_create(&r->a, p, cons, &o);
    if (!r->sim) return 0;
    if (svc) { sim_set_service(r->sim, svc); rt_vigil_enable(r->sim, 0); }
    rt_controls_default(&r->c);
    r->st = sim_state(r->sim);
    return 1;
}

static void astep(ARun *r, int n)
{
    RtEvent ev[32];
    int k, m, j;
    for (k = 0; k < n; k++) {
        sim_input(r->sim, &r->c);
        sim_step(r->sim, 1);
        while ((m = sim_events(r->sim, ev, 32)) > 0)
            for (j = 0; j < m; j++) if (ev[j].code < 400) r->ev[ev[j].code]++;
    }
}

/* hold about vset km/h with the lever only */
static void hold(ARun *r, float vset)
{
    float e = vset - r->st->speed_kmh;
    r->c.brake_valve = RT_BV_RUNNING;
    r->c.brake_reduction_bar = 0.0f;
    r->c.lever = e > 0.0f ? rt_minf(1.0f, e * 0.2f) : rt_maxf(-1.0f, e * 0.2f);
}

/* hand formula of the aid's need (level): (v^2 - vt^2) / 2a + v x (t_build + t_margin), metres */
static double hand_need(double v_kmh, double vt_kmh, double a, double t)
{
    double v = v_kmh / 3.6, vt = vt_kmh / 3.6;
    if (v <= vt) return 0.0;
    return (v * v - vt * vt) / (2.0 * a) + v * t;
}

/* ---- 1. JKV preview: HELPFUL shows the 50 at 15 km ~5 km ahead, REALISTIC only near its braking point;
          the permitted curve is the same in both ------------------------------------------------------------ */
static void t13_preview(void)
{
    ARun rr, rh;
    int i, diff_perm = 0, perm_early_drop = 0;
    s32 first_h = -1, first_r = -1, d;
    float perm_at_2300 = 0.0f, perm_at_1900 = 0.0f;
    build_path(1);
    aopen(&rr, s_mem, &s_path, &s_ic, 4 * KM, 155.0f, 0);   /* before the 4.99 km group: realistic learns the 50 */
    aopen(&rh, s_mem2, &s_path, &s_ic, 4 * KM, 155.0f, 0);
    sim_jkv_set_mode(rh.sim, RT_JKV_MODE_HELPFUL);
    for (i = 0; i < 60 * 400 && rh.st->s_front_mm < 15 * KM - 2050000; i++) {
        hold(&rr, 155.0f);
        hold(&rh, 155.0f);
        astep(&rr, 1);
        astep(&rh, 1);
        d = 15 * KM - rh.st->s_front_mm;
        if (first_h < 0 && rh.st->jkv_cause == RT_JKV_CAUSE_NOPRAJ && rh.st->jkv_target_kmh == 50.0f) first_h = d;
        if (first_r < 0 && rr.st->jkv_cause == RT_JKV_CAUSE_NOPRAJ && rr.st->jkv_target_kmh == 50.0f) first_r = d;
        if (rh.st->jkv_permitted_kmh != rr.st->jkv_permitted_kmh) diff_perm = 1;
        if (d > 2300000 && rh.st->jkv_permitted_kmh < 160.0f) perm_early_drop = 1;
        if (perm_at_2300 == 0.0f && d <= 2300000) perm_at_2300 = rh.st->jkv_permitted_kmh;
        if (perm_at_1900 == 0.0f && d <= 2050000) perm_at_1900 = rh.st->jkv_permitted_kmh;
    }
    printf("  T13 preview: 50 km/h target shown at %.0f m (helpful) / %.0f m (realistic), 155 km/h; permitted at "
           "2300 m %.1f, 2050 m %.1f\n", first_h / 1000.0, first_r / 1000.0, (double)perm_at_2300, (double)perm_at_1900);
    ck(first_h >= 4900000 && first_h <= 5100000, "T13 helpful: limit target shown ~5 km ahead (preview)", first_h / 1000.0, 5000);
    ck(first_r > 0 && first_r < 2700000, "T13 realistic: target shown only near the braking point", first_r / 1000.0, 2700);
    ck(rh.st->jkv_target_dist_mm > 1800000 && rh.st->jkv_target_kmh == 50.0f, "T13 helpful: target distance shown",
       rh.st->jkv_target_dist_mm / 1000.0, rh.st->jkv_target_kmh);
    ck(!diff_perm && !perm_early_drop && perm_at_2300 == 160.0f && perm_at_1900 < 160.0f,
       "T13: permitted curve unchanged by the preview (drops only at the braking point)", perm_at_2300, perm_at_1900);
    ck(rh.ev[RT_EV_JKV_WARNING] == 0 && rh.ev[RT_EV_JKV_INTERVENTION] == 0, "T13 preview: no warning before braking",
       rh.ev[RT_EV_JKV_WARNING], rh.ev[RT_EV_JKV_INTERVENTION]);
}

/* ---- 2. the aid on the synthetic path: limit, brake point by hand, brake_now, braking at the point works,
          read-only (hash unchanged) ------------------------------------------------------------------------ */
static void t13_aid_limit(void)
{
    ARun r, r2;
    RtAid aid;
    int i, got, now_seen = 0, flicker = 0, prev_now = 0, braking = 0;
    double a, tb, need, v50 = 999.0;
    float vstart = 0.0f;
    s32 found_d = -1;
    build_path(1);
    aopen(&r, s_mem, &s_path, &s_ic, 4 * KM, 155.0f, 0);
    a = rt_aid_plan_decel(r.sim);
    tb = rt_aid_build_s(r.sim) + rt_aid_margin_s(r.sim);
    ck(a > 0.45 && a < 0.56 && tb == 15.0, "T13 aid: planning decel ~0.5 m/s2 and 5 + 10 s for the IC", a, tb);
    /* drive at 155 until the aid says brake, then full service; must be at 50 before 15 km, no JKV reaction */
    for (i = 0; i < 60 * 600 && r.st->s_front_mm < 15 * KM; i++) {
        got = sim_aid(r.sim, &aid);
        if (got && found_d < 0) {
            found_d = aid.next_dist_mm;
            need = hand_need(r.st->speed_kmh, 50.0, a, tb);
            printf("  T13 aid: 50 limit enters the horizon at %.0f m (%.1f km/h)\n", found_d / 1000.0, (double)r.st->speed_kmh);
            ck(aid.cause == RT_AID_LIMIT && aid.next_kmh == 50 && aid.brake_now == 0,
               "T13 aid: 50 km/h limit is the next restriction", aid.cause, aid.next_kmh);
            ck(aid.next_dist_mm == 15 * KM - r.st->s_front_mm && found_d > 5000000 && found_d < 5400000,
               "T13 aid: distance to the limit, horizon ~5.2 km at 160", aid.next_dist_mm / 1000.0, found_d / 1000.0);
            ck(fabs((aid.next_dist_mm - aid.brake_in_mm) / 1000.0 - need) < 1.0, "T13 aid: brake point = hand formula (level)",
               (aid.next_dist_mm - aid.brake_in_mm) / 1000.0, need);
        }
        if (got && aid.brake_now && !braking) { braking = 1; vstart = r.st->speed_kmh; now_seen = 1;
            printf("  T13 aid: brake_now at %.0f m before the 50 (%.1f km/h), brake_in %.0f m\n",
                   (15 * KM - r.st->s_front_mm) / 1000.0, (double)vstart, aid.brake_in_mm / 1000.0); }
        if (braking && r.st->speed_kmh > 60.0f && prev_now && !aid.brake_now && aid.next_kmh == 50) flicker++;
        prev_now = aid.brake_now;
        if (braking) {
            r.c.lever = 0.0f;
            r.c.brake_valve = r.st->speed_kmh > 47.0f ? RT_BV_SERVICE : RT_BV_RUNNING;
            r.c.brake_reduction_bar = 1.5f;
        } else hold(&r, 155.0f);
        astep(&r, 1);
    }
    v50 = r.st->speed_kmh;
    ck(now_seen && v50 <= 50.0, "T13 aid: full service from the brake point reaches 50 before the limit", v50, now_seen);
    ck(flicker <= 1, "T13 aid: brake_now holds while braking (no flicker)", flicker, 0);
    ck(r.ev[RT_EV_JKV_WARNING] == 0 && r.ev[RT_EV_JKV_INTERVENTION] == 0, "T13 aid: braking at the aid point: no JKV warning",
       r.ev[RT_EV_JKV_WARNING], r.ev[RT_EV_JKV_INTERVENTION]);
    /* read-only: a second identical run that calls sim_aid every step has the same hash */
    aopen(&r, s_mem, &s_path, &s_ic, 6 * KM, 155.0f, 0);
    aopen(&r2, s_mem2, &s_path, &s_ic, 6 * KM, 155.0f, 0);
    for (i = 0; i < 60 * 120; i++) {
        hold(&r, 150.0f); hold(&r2, 150.0f);
        sim_aid(r2.sim, &aid);
        astep(&r, 1); astep(&r2, 1);
    }
    ck(r.st->hash == r2.st->hash && r.st->s_front_mm == r2.st->s_front_mm, "T13 aid: read-only (same hash)",
       r.st->hash, r2.st->hash);
    /* at or below the target speed: no braking, brake_in = the distance */
    aopen(&r, s_mem, &s_path, &s_ic, 13 * KM, 40.0f, 0);
    astep(&r, 1);
    got = sim_aid(r.sim, &aid);
    ck(got && aid.cause == RT_AID_LIMIT && aid.brake_now == 0 && aid.brake_in_mm == aid.next_dist_mm,
       "T13 aid: below the target speed: brake_in = distance", aid.brake_in_mm / 1000.0, aid.next_dist_mm / 1000.0);
}

/* ---- 3. signals (Seis via the distant part, then the next signal itself) and the stop -------------------- */
static void t13_aid_signal_stop(void)
{
    ARun r;
    RtAid aid;
    int got;
    build_path(1);
    svc_reset(500000, T0 - 100, 7 * KM);            /* ghost standing at 7 km: the 5 km signal shows Seis */
    aopen(&r, s_mem, &s_path, &s_ic, 500000, 120.0f, &s_svc);
    astep(&r, 2);
    got = sim_aid(r.sim, &aid);
    ck(sim_signal_main(r.sim, (u32)3) == RT_ASPECT_SEIS && (sim_signal_aspect(r.sim, (u32)1) & RT_ASP_ODOTA_SEIS),
       "T13 aid setup: 5 km Seis, 1 km shows odota seis", sim_signal_main(r.sim, 3), sim_signal_aspect(r.sim, 1));
    ck(got && aid.cause == RT_AID_SIGNAL && aid.next_kmh == 0 && aid.next_dist_mm > 4400000 && aid.next_dist_mm < 4500000,
       "T13 aid: Seis 2 signals ahead known from the distant part", aid.cause, aid.next_dist_mm / 1000.0);
    astep(&r, 60 * 40);                              /* past the 1 km signal */
    got = sim_aid(r.sim, &aid);
    ck(got && aid.cause == RT_AID_SIGNAL && aid.next_kmh == 0 && aid.next_dist_mm == 5 * KM - r.st->s_front_mm,
       "T13 aid: the next signal at Seis", aid.cause, aid.next_dist_mm / 1000.0);
    /* the terminus stop at 29 km */
    svc_reset(25 * KM, T0 - 100, 0);
    aopen(&r, s_mem, &s_path, &s_ic, 25 * KM, 100.0f, &s_svc);
    astep(&r, 2);
    got = sim_aid(r.sim, &aid);
    ck(got && aid.cause == RT_AID_STOP && aid.next_kmh == 0 && aid.next_dist_mm == r.st->next_stop_dist_mm,
       "T13 aid: next scheduled stop", aid.cause, aid.next_dist_mm / 1000.0);
    /* nothing ahead within the horizon: 0 (open line after the 50 zone, beyond 20 km signal... at 16.5 km) */
    build_path(0);
    aopen(&r, s_mem, &s_path, &s_ic, 16500000, 100.0f, 0);
    astep(&r, 1);
    got = sim_aid(r.sim, &aid);
    ck(got == 0 && aid.cause == RT_AID_NONE && aid.next_dist_mm == 0, "T13 aid: nothing relevant -> 0", got, aid.cause);
}

/* ---- 4. Tikkurila northbound on IC 183 at 160 (the play-test case): JKV preview + aid brake point ----------- */
static int load_service(const char *sid, RtPath *path, RtService *svc, RtConsistDef *c, RtArena *pa, RtArena *sa)
{
    char p[600], names[RT_MAX_VEH][RT_NAME_LEN];
    u32 len;
    char *data;
    int err, n, i;
    float vmax = 0.0f;
    sprintf(p, "%s/../services/%s.rrp", s_stock, sid);
    data = read_all(p, &len);
    if (!data) return 0;
    err = rt_path_load(data, len, pa, path);
    free(data);
    if (err != RT_LOAD_OK) return 0;
    sprintf(p, "%s/../services/%s.svc", s_stock, sid);
    data = read_all(p, &len);
    err = data ? rt_svc_load(data, len, sa, svc) : -99;
    free(data);
    if (err != 0) return 0;
    memset(c, 0, sizeof(*c));
    n = rt_composition_parse(svc->composition, svc->lead, names, RT_MAX_VEH, &vmax);
    strcpy(c->name, sid);
    c->speed_class = RT_SPD_LOCO;
    c->load = 0.4f;
    c->n = n;
    for (i = 0; i < n; i++) {
        strcpy(c->file[i], names[i]);
        if (!load_vehicle(names[i], &c->veh[i]) && !load_vehicle(rt_stock_fallback(names[i]), &c->veh[i])) return 0;
    }
    rt_consist_cap_vmax(c, vmax);
    return n > 0;
}

static void t13_tikkurila(void)
{
    static RtPath path;
    static RtService svc;
    static RtConsistDef c;
    static u8 path_mem[2u * 1024u * 1024u], svc_mem[256u * 1024u];
    RtArena pa, sa;
    ARun r;
    RtAid aid;
    int i, k, got, mode;
    s32 s50 = -1, tkl = -1, first_tgt = -1, d;
    double need;
    pa.base = path_mem; pa.size = sizeof(path_mem); pa.used = 0;
    sa.base = svc_mem; sa.size = sizeof(svc_mem); sa.used = 0;
    if (!load_service("ic183_20261124", &path, &svc, &c, &pa, &sa)) { printf("  T13 Tikkurila: ic183 missing, skipped\n"); return; }
    for (k = 0; k < (int)svc.n_stop; k++) if (strcmp(svc.stop[k].code, "TKL") == 0) tkl = svc.stop[k].s_stop;
    /* the 160 -> 50 drop before the Tikkurila stop */
    for (i = 1; i < (int)path.n_speed; i++) {
        int l0 = rt_path_seg_kmh(&path.speed[i - 1], RT_SPD_LOCO), l1 = rt_path_seg_kmh(&path.speed[i], RT_SPD_LOCO);
        if (path.speed[i].s < tkl && tkl - path.speed[i].s < 3000000 && l0 >= 120 && l1 <= 50) { s50 = path.speed[i].s; break; }
    }
    ck(tkl > 0 && s50 > 0, "T13 Tikkurila: stop and the 50 km/h limit found", tkl / 1000.0, s50 / 1000.0);
    if (s50 < 0) return;
    for (mode = 0; mode < 2; mode++) {
        /* no service (no stop target, all signals clear): 160 km/h from 7 km before the limit */
        aopen(&r, s_mem, &path, &c, s50 - 7000000, 160.0f, 0);
        if (mode) sim_jkv_set_mode(r.sim, RT_JKV_MODE_HELPFUL);
        first_tgt = -1;
        for (i = 0; i < 60 * 200 && r.st->s_front_mm < s50 - 2700000; i++) {
            hold(&r, 160.0f);
            astep(&r, 1);
            d = s50 - r.st->s_front_mm;
            if (first_tgt < 0 && r.st->jkv_cause != RT_JKV_CAUSE_NONE && r.st->jkv_target_kmh == 50.0f) first_tgt = d;
        }
        got = sim_aid(r.sim, &aid);
        need = (aid.next_dist_mm - aid.brake_in_mm) / 1000.0;
        printf("  T13 Tikkurila (%s): JKV 50 target shown at %.0f m; aid at %.1f km/h, %.0f m before: cause %d next %d "
               "brake point %.0f m before the limit (brake_in %.0f m), plan decel %.3f\n", mode ? "helpful" : "realistic",
               first_tgt / 1000.0, (double)r.st->speed_kmh, aid.next_dist_mm / 1000.0, aid.cause, (int)aid.next_kmh,
               need, aid.brake_in_mm / 1000.0, (double)rt_aid_plan_decel(r.sim));
        ck(got && aid.cause == RT_AID_LIMIT && aid.next_kmh == 50 && aid.next_dist_mm == s50 - r.st->s_front_mm,
           "T13 Tikkurila: aid shows the 50 limit", aid.cause, aid.next_kmh);
        ck(need >= 2300.0 && need <= 2600.0, "T13 Tikkurila: brake point 2.3-2.6 km before the limit at 160", need, 0);
        if (mode) ck(first_tgt >= 4500000, "T13 Tikkurila helpful: JKV target shown >= 4.5 km ahead", first_tgt / 1000.0, 4500);
    }
}

/* ---- 5. early departure: within the grace free, beyond it scaled ------------------------------------------ */
static int pen_points(const RtSim *sim, int code, int *count)
{
    const RtScoreState *sc = rt_score_state(sim);
    int i, pts = 0;
    *count = 0;
    for (i = 0; i < sc->n_pen && i < RT_SCORE_MAX_PEN; i++)
        if (sc->pen[i].code == code) { pts += sc->pen[i].points; (*count)++; }
    return pts;
}

static void t13_depart_early(void)
{
    static const int early[4] = { 1, 5, 6, 20 };
    static const int want[4] = { 0, 0, 7, 35 };
    ARun r;
    int k, i, pts, n;
    build_path(0);                                   /* no signals: no exit hold */
    for (k = 0; k < 4; k++) {
        svc_reset(1 * KM, T0 + 60, 0);
        aopen(&r, s_mem, &s_path, &s_ic, 1 * KM, 0.0f, &s_svc);
        r.c.lever = 0.0f;
        for (i = 0; i < 60 * 120 && (s32)r.st->clock_s < T0 + 60 - early[k]; i++) astep(&r, 1);
        r.c.lever = 0.5f;
        astep(&r, 60 * 5);
        pts = pen_points(r.sim, RT_PEN_DEPART_EARLY, &n);
        ck(r.st->speed_kmh > 1.0f && pts == want[k] && n == (want[k] ? 1 : 0), early[k] == 1 ? "T13: depart 1 s early: free" :
           early[k] == 5 ? "T13: depart 5 s early: free (grace)" : early[k] == 6 ? "T13: depart 6 s early: 5 + 2" :
           "T13: depart 20 s early: 5 + 2 x 15", pts, want[k]);
    }
}

int test_aid_all(const char *stock_dir, int *pass, int *fail)
{
    s_pass = 0; s_fail = 0;
    if (stock_dir) s_stock = stock_dir;
    if (!load_consist_file("ic_sr2_7ed", &s_ic)) { printf("FAIL (aid): consist\n"); *fail += 1; return 1; }
    printf("\nT13 driving aid / JKV preview / early departure tests:\n");
    t13_preview();
    t13_aid_limit();
    t13_aid_signal_stop();
    t13_tikkurila();
    t13_depart_early();
    printf("T13: %d passed, %d failed\n", s_pass, s_fail);
    *pass += s_pass;
    *fail += s_fail;
    return s_fail;
}
