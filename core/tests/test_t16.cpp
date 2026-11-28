/* test_t16.cpp - T16 tests: REALISTIC JKV display lead, timetable / energy scoring, Sm5 (combined controller, EP +
   regen blending, holding brake, fixed-unit JKV, commuter formation marks, autopilot). Called from test_main.cpp:
   test_t16_all(stock_dir, &pass, &fail). Builds with Mac clang and VC6. Numbers printed go to docs/PHYSICS.md 7. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "../rt_sim_int.h"
#include "../rt_pathload.h"
#include "../rt_pathx.h"
#include "../rt_math.h"
#include "../rt_autopilot.h"
#include "test_paths.h"

static int u_pass, u_fail;
static const char *u_stock = "../data/stock";
static u8 u_mem[6u * 1024u * 1024u];
static u8 u_mem2[6u * 1024u * 1024u];
static RtConsistDef u_ic, u_sm1, u_sm2;

static void ck(int ok, const char *what, double a, double b)
{
    if (ok) { u_pass++; return; }
    u_fail++;
    printf("FAIL (T16): %s [%g, %g]\n", what, a, b);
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
    sprintf(p, "%s/%s.txt", u_stock, name);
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
    sprintf(p, "%s/%s.txt", u_stock, name);
    t = read_all(p, &len);
    if (!t) return 0;
    rt_consist_parse(t, len, c);
    free(t);
    for (i = 0; i < c->n; i++) {
        if (!load_vehicle(c->file[i], &c->veh[i])) return 0;
        ck(c->veh[i].unknown_keys == 0, "T16: stock file without unknown keys", (double)c->veh[i].unknown_keys, 0);
    }
    return 1;
}

typedef struct URun {
    RtArena a;
    RtPath path;
    RtSim *sim;
    RtControls c;
    const RtSimState *st;
    u32 ev[400];
} URun;

static int uopen(URun *r, u8 *mem, const RtPath *p, const RtConsistDef *cons, s32 start_mm, float v0_kmh,
                 const RtService *svc)
{
    RtSimOptions o;
    memset(r, 0, sizeof(*r));
    r->a.base = mem; r->a.size = sizeof(u_mem);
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

/* a test path from test_paths.cpp (own arena) */
static int uopen_test(URun *r, u8 *mem, const char *name, const RtConsistDef *cons, s32 start_mm, float v0_kmh)
{
    RtSimOptions o;
    memset(r, 0, sizeof(*r));
    r->a.base = mem; r->a.size = sizeof(u_mem);
    if (!rt_test_path(name, &r->a, &r->path)) return 0;
    sim_default_options(&o);
    o.start_front_mm = start_mm;
    o.start_speed_kmh = v0_kmh;
    r->sim = sim_create(&r->a, &r->path, cons, &o);
    if (!r->sim) return 0;
    rt_controls_default(&r->c);
    r->st = sim_state(r->sim);
    return 1;
}

static void ustep(URun *r, int n)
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

static void hold(URun *r, float vset)
{
    float e = vset - r->st->speed_kmh;
    r->c.brake_valve = RT_BV_RUNNING;
    r->c.lever = e > 0.0f ? rt_minf(1.0f, e * 0.2f) : rt_maxf(-1.0f, e * 0.2f);
}

/* ---- synthetic path: 30 km level, 160 km/h, 50 km/h from 15 to 16 km; combined signals at 1, 5, 20, 28 km with
   balise groups 10 m before (as test_aid.cpp); optional platforms + formation marks for a commuter service ------ */
#define KM 1000000
static RtObject   s_obj[48];
static RtSpeedSeg s_spd[3];
static RtGradeSeg s_grd[1];
static RtCurveSeg s_crv[1];
static RtPath     s_path;

static void addo(u32 *n, s32 s, int type, u8 asp, u16 flags, s32 aux, s32 aux2)
{
    RtObject *o = &s_obj[(*n)++];
    memset(o, 0, sizeof(*o));
    o->s = s; o->type = (u8)type; o->aspects = asp; o->flags = flags; o->aux = aux; o->aux2 = aux2; o->name = -1;
}

/* commuter: 120 km/h, no 50 zone, platforms (250 m) at 4, 8, 12 km with formation marks 1 / 2 and a T-272 mark */
static void build_path(int signals, int commuter)
{
    static const int km[4] = { 1, 5, 20, 28 };
    u32 n = 0, i;
    memset(s_spd, 0, sizeof(s_spd));
    s_spd[0].s = 0;       s_spd[0].kmh[RT_SPD_LOCO] = 160; s_spd[0].kmh[RT_SPD_EMU] = commuter ? 120 : 160;
    s_spd[1].s = 15 * KM; s_spd[1].kmh[RT_SPD_LOCO] = commuter ? 160 : 50;  s_spd[1].kmh[RT_SPD_EMU] = commuter ? 120 : 50;
    s_spd[2].s = 16 * KM; s_spd[2].kmh[RT_SPD_LOCO] = 160; s_spd[2].kmh[RT_SPD_EMU] = commuter ? 120 : 160;
    memset(s_grd, 0, sizeof(s_grd));
    memset(s_crv, 0, sizeof(s_crv));
    if (commuter)
        for (i = 1; i <= 3; i++) {
            s32 p0 = (s32)(4 * i) * KM - 125000;
            addo(&n, p0, RT_OBJ_PLATFORM, 0, RT_OBJF_LEFT, 250000, (s32)i);
            addo(&n, p0 + 125000 + 37600, RT_OBJ_STOP_MARK, 0, RT_OBJF_GENERATED | RT_OBJF_FORMATION, 1, (s32)i);
            addo(&n, p0 + 125000 + 75200, RT_OBJ_STOP_MARK, 0, RT_OBJF_GENERATED | RT_OBJF_FORMATION, 2, (s32)i);
            addo(&n, p0 + 240000, RT_OBJ_STOP_MARK, 0, RT_OBJF_GENERATED, 2, (s32)i);
            addo(&n, p0 + 125000 + 95200, RT_OBJ_BALISE_GROUP, 0, RT_OBJF_GENERATED, -1, 1);   /* repeater after the marks */
        }
    if (signals)
        for (i = 0; i < 4; i++) {
            addo(&n, km[i] * KM - 10000, RT_OBJ_BALISE_GROUP, 0, 0, (s32)n + 1, 0);
            addo(&n, km[i] * KM, RT_OBJ_SIG_COMBINED, 0x77, 0, 0, 0);
        }
    for (i = 1; i < n; i++) {                       /* objects sorted by s */
        RtObject t = s_obj[i];
        u32 j = i;
        while (j > 0 && s_obj[j - 1].s > t.s) { s_obj[j] = s_obj[j - 1]; j--; }
        s_obj[j] = t;
    }
    for (i = 0; i < n; i++)                          /* balise group -> its signal (index after sorting) */
        if (s_obj[i].type == RT_OBJ_BALISE_GROUP && s_obj[i].aux2 == 0) s_obj[i].aux = (s32)i + 1;
    memset(&s_path, 0, sizeof(s_path));
    s_path.length_mm = 30 * KM;
    s_path.n_speed = 3; s_path.speed = s_spd;
    s_path.n_grade = 1; s_path.grade = s_grd;
    s_path.n_curve = 1; s_path.curve = s_crv;
    s_path.n_obj = n; s_path.obj = s_obj;
}

/* ---- 1. REALISTIC JKV display lead: the target shows t_disp_s (8 s) of travel before the red LED drops ------- */
static void t16_display_lead(void)
{
    URun r;
    int i;
    s32 first_tgt = -1, first_drop = -1, d;
    float v_at = 0.0f, lead;
    build_path(1, 0);
    uopen(&r, u_mem, &s_path, &u_ic, 4 * KM, 155.0f, 0);
    for (i = 0; i < 60 * 400 && r.st->s_front_mm < 15 * KM - 2000000; i++) {
        hold(&r, 155.0f);
        ustep(&r, 1);
        d = 15 * KM - r.st->s_front_mm;
        if (first_tgt < 0 && r.st->jkv_cause == RT_JKV_CAUSE_NOPRAJ && r.st->jkv_target_kmh == 50.0f) {
            first_tgt = d; v_at = r.st->speed_kmh;
        }
        if (first_drop < 0 && r.st->jkv_permitted_kmh < 160.0f) first_drop = d;
    }
    lead = (float)(first_tgt - first_drop) * 0.001f;
    printf("  T16 JKV display lead (realistic, %.1f km/h towards a 50): target shown %.0f m before the limit, red LED "
           "drops at %.0f m: lead %.0f m (8 s x v = %.0f m)\n", (double)v_at, first_tgt / 1000.0, first_drop / 1000.0,
           (double)lead, (double)(v_at / 3.6f * 8.0f));
    ck(first_tgt > 0 && first_drop > 0, "T16 JKV: target shown and permitted curve drops", first_tgt / 1000.0, first_drop / 1000.0);
    ck(fabs((double)lead - (double)v_at / 3.6 * 8.0) < 25.0, "T16 JKV: display lead = 8 s x v before the braking point",
       (double)lead, (double)v_at / 3.6 * 8.0);
    ck(r.ev[RT_EV_JKV_WARNING] == 0, "T16 JKV: the display lead gives no warning", r.ev[RT_EV_JKV_WARNING], 0);
    ck(first_drop > 2050000 && first_drop < 2200000, "T16 JKV: permitted curve unchanged (drops ~2.13 km before at 155)",
       first_drop / 1000.0, 2127);
}

/* ---- 2. score bands: peaked at on time, both ways; energy ------------------------------------------------- */
static void t16_bands(void)
{
    RtScoreConfig c;
    rt_score_defaults(&c);
    ck(rt_score_time_pts(&c, 0) == 60 && rt_score_time_pts(&c, 50) == 60 && rt_score_time_pts(&c, -50) == 60,
       "T16 bands: arrival within 5 s = 60", rt_score_time_pts(&c, 50), rt_score_time_pts(&c, -50));
    ck(rt_score_time_pts(&c, -200) == 50 && rt_score_time_pts(&c, 200) == 50, "T16 bands: 20 s early or late = 50", 0, 0);
    ck(rt_score_time_pts(&c, -900) == 10 && rt_score_time_pts(&c, 1500) == 10, "T16 bands: 90 s early / 150 s late = 10", 0, 0);
    ck(rt_score_time_pts(&c, -1300) == 0 && rt_score_time_pts(&c, -5280) == 0 && rt_score_time_pts(&c, 1900) == 0,
       "T16 bands: minutes early (8.8 min) = 0", rt_score_time_pts(&c, -5280), 0);
    ck(rt_score_pass_pts(&c, 25.0f) == 5 && rt_score_pass_pts(&c, -25.0f) == 5 && rt_score_pass_pts(&c, -45.0f) == 3 &&
       rt_score_pass_pts(&c, -80.0f) == 1 && rt_score_pass_pts(&c, -100.0f) == 0 && rt_score_pass_pts(&c, 100.0f) == 1 &&
       rt_score_pass_pts(&c, 130.0f) == 0, "T16 bands: timing points 5 / 3 / 1 / 0", rt_score_pass_pts(&c, -80.0f), 1);
    ck(rt_score_energy_pts(&c, 100) == 40 && rt_score_energy_pts(&c, 130) == 30 && rt_score_energy_pts(&c, 150) == 20 &&
       rt_score_energy_pts(&c, 180) == 10 && rt_score_energy_pts(&c, 200) == 0, "T16 bands: energy 40 / 30 / 20 / 10 / 0", 0, 0);
}

/* ---- 3. a synthetic IC service with slack: the autopilot keeps the timetable; running at the limits is early ----- */
#define T0 (9 * 3600)
static RtSvcStop    s_stops[6];
static RtService    s_svc;

static void svc_ic(void)
{
    memset(&s_svc, 0, sizeof(s_svc));
    memset(s_stops, 0, sizeof(s_stops));
    strcpy(s_svc.id, "t16"); strcpy(s_svc.kind, "IC"); strcpy(s_svc.train, "16");
    s_svc.start_s = 1 * KM; s_svc.start_time = T0; s_svc.end_s = 29 * KM; s_svc.len_m = 204;
    strcpy(s_stops[0].code, "A"); s_stops[0].s_ref = 1 * KM; s_stops[0].s_stop = 1 * KM;
    s_stops[0].arr = -1; s_stops[0].dep = T0; s_stops[0].kind = RT_STOP_COMMERCIAL;
    strcpy(s_stops[1].code, "P"); s_stops[1].s_ref = 12 * KM; s_stops[1].s_stop = 12 * KM;
    s_stops[1].arr = T0 + 420; s_stops[1].dep = T0 + 420; s_stops[1].kind = RT_STOP_PASS;
    strcpy(s_stops[2].code, "B"); s_stops[2].s_ref = 29 * KM; s_stops[2].s_stop = 29 * KM;
    s_stops[2].plat_s0 = 29 * KM - 300000; s_stops[2].plat_s1 = 29 * KM + 5000;
    s_stops[2].arr = T0 + 1080; s_stops[2].dep = -1; s_stops[2].kind = RT_STOP_COMMERCIAL; s_stops[2].side = RT_SIDE_LEFT;
    s_svc.n_stop = 3; s_svc.stop = s_stops;
}

static void ap_run(URun *r, RtAutopilot *ap, const RtService *svc, int flat, int max_s)
{
    int i;
    rt_autopilot_init(ap, &s_path, svc, &r->sim->consist);
    if (flat) ap->cfg.time_min_kmh = 999.0f;
    for (i = 0; i < max_s * 60 && r->st->svc_result == RT_SVR_RUNNING; i++) {
        rt_autopilot_step(ap, r->sim, &r->c);
        ustep(r, 1);
    }
}

static void t16_timetable_energy(void)
{
    static RtAutopilot ap;
    URun r;
    const RtScoreState *sc;
    s32 t_norm, t_flat, e_norm, e_flat, tot_norm, tot_flat;
    float d_norm, d_flat;
    build_path(0, 0);
    svc_ic();
    uopen(&r, u_mem, &s_path, &u_ic, 1 * KM, 0.0f, &s_svc);
    ap_run(&r, &ap, &s_svc, 0, 3600);
    sc = rt_score_state(r.sim);
    t_norm = sc->stop[2].pts_time; e_norm = sc->energy_bonus; tot_norm = rt_score_total(r.sim);
    d_norm = (float)sc->stop[2].arr_delta_s10 * 0.1f;
    printf("  T16 timetable: autopilot arrives %+.1f s (time %d), energy %d %% of %.1f kWh (+%d), coasted %.1f %%, "
           "total %d of %d\n", (double)d_norm, (int)t_norm, (int)sc->energy_pct, (double)sc->energy_ref_kwh,
           (int)e_norm, sc->coast_pml / 10.0, (int)tot_norm, (int)sc->max_bonus);
    ck(r.st->svc_result == RT_SVR_COMPLETE && sc->n_pen == 0, "T16 timetable: autopilot completes cleanly", sc->n_pen, 0);
    ck(t_norm >= 50 && d_norm > -30.0f && d_norm < 10.0f, "T16 timetable: autopilot on time at the terminus", d_norm, t_norm);
    ck(sc->energy_done && e_norm >= 20 && sc->energy_ref_kwh > 10.0f, "T16 energy: autopilot near the reference",
       sc->energy_pct, e_norm);
    ck(sc->coast_pml > 100, "T16 energy: the autopilot coasts where the slack allows (> 10 %)", sc->coast_pml, 100);
    ck(sc->max_bonus == 260 + 5 + 40, "T16 max bonus: stop 260 + point 5 + energy 40", sc->max_bonus, 305);
    uopen(&r, u_mem, &s_path, &u_ic, 1 * KM, 0.0f, &s_svc);
    ap_run(&r, &ap, &s_svc, 1, 3600);
    sc = rt_score_state(r.sim);
    t_flat = sc->stop[2].pts_time; e_flat = sc->energy_bonus; tot_flat = rt_score_total(r.sim);
    d_flat = (float)sc->stop[2].arr_delta_s10 * 0.1f;
    printf("  T16 timetable: at the limits it arrives %+.1f s (time %d), energy %d %% (+%d), total %d\n", (double)d_flat,
           (int)t_flat, (int)sc->energy_pct, (int)e_flat, (int)tot_flat);
    ck(d_flat < -120.0f && t_flat == 0, "T16 timetable: minutes early earns no time points", d_flat, t_flat);
    ck(e_flat < e_norm && tot_flat + 50 < tot_norm, "T16 energy: running at the limits scores less", tot_flat, tot_norm);
}

/* ---- 4. Sm5 physics and the combined controller ----------------------------------------------------------- */
static float sm5_run_to(URun *r, float v_kmh, int max_steps)
{
    int k;
    for (k = 0; k < max_steps && r->st->speed_kmh < v_kmh; k++) ustep(r, 1);
    return r->st->t_s;
}

static void sm5_stop(int emergency, float v0, float *t_out, float *d_out, float *peak)
{
    URun r;
    int k;
    s32 s0;
    *peak = 0.0f;
    uopen_test(&r, u_mem, "level", &u_sm1, 2000000, v0);
    s0 = r.st->s_front_mm;
    if (emergency) r.c.brake_valve = RT_BV_EMERGENCY; else r.c.lever = -1.0f;
    for (k = 0; k < 60 * 120 && r.st->v_ms != 0.0f; k++) {
        ustep(&r, 1);
        if (-r.st->accel_ms2 > *peak && r.st->v_ms != 0.0f) *peak = -r.st->accel_ms2;
    }
    *t_out = r.st->t_s;
    *d_out = (float)(r.st->s_front_mm - s0) * 0.001f;
}

static void t16_sm5_physics(void)
{
    URun r;
    float t100, t160, ts, ds, pk, te, de, a, t95 = -1.0f, bp_min = 9.0f;
    int k;
    double mean;
    /* stock */
    ck(u_sm1.n == 1 && u_sm1.veh[0].ctrl_mode == RT_CTRL_COMBINED && u_sm1.veh[0].ep_brake && u_sm1.veh[0].fixed_unit &&
       u_sm1.speed_class == RT_SPD_EMU && u_sm2.n == 2, "T16 Sm5: stock (combined, EP, fixed unit, EMU class)", u_sm1.n, u_sm2.n);
    uopen_test(&r, u_mem, "level", &u_sm1, 500000, 0.0f);
    ustep(&r, 1);
    ck(r.st->ctrl_mode == RT_CTRL_COMBINED && r.st->n_units == 1 && r.st->fixed_unit &&
       fabs(r.st->mass_t - 141.6) < 0.1 && fabs(r.st->length_m - 75.2) < 0.01, "T16 Sm5: state (mode, units, 141.6 t, 75.2 m)",
       r.st->mass_t, r.st->length_m);
    ck(r.st->holding == 1 && r.st->brake_demand > 0.29f, "T16 Sm5: holding brake at a standstill, lever 0", r.st->holding,
       r.st->brake_demand);
    r.c.lever = 1.0f;
    t100 = sm5_run_to(&r, 100.0f, 60 * 120);
    t160 = sm5_run_to(&r, 155.0f, 60 * 240);
    printf("  T16 Sm5 (1 unit, 141.6 t): 0-100 km/h %.1f s, 0-155 %.1f s\n", (double)t100, (double)t160);
    ck(t100 >= 25.0f && t100 <= 30.0f, "T16 Sm5: 0-100 km/h in 25-30 s", t100, 27.5);
    ck(r.st->energy_kwh > 5.0f, "T16 Sm5: traction energy counted", r.st->energy_kwh, 0);
    sm5_stop(0, 100.0f, &ts, &ds, &pk);
    mean = (100.0 / 3.6) / ts;
    printf("  T16 Sm5 full service (lever -1) from 100: %.1f s, %.0f m, mean %.2f, peak %.2f m/s2\n", (double)ts, (double)ds,
           mean, (double)pk);
    ck(mean >= 1.0 && mean <= 1.1 && pk < 1.15f, "T16 Sm5: full service 1.0-1.1 m/s2, no overshoot", mean, pk);
    sm5_stop(0, 160.0f, &ts, &ds, &pk);
    printf("  T16 Sm5 full service from 160: %.1f s, %.0f m, mean %.2f m/s2\n", (double)ts, (double)ds, (160.0 / 3.6) / ts);
    sm5_stop(1, 100.0f, &te, &de, &pk);
    mean = (100.0 / 3.6) / te;
    printf("  T16 Sm5 emergency from 100: %.1f s, %.0f m, mean %.2f m/s2\n", (double)te, (double)de, mean);
    ck(mean >= 1.2 && mean <= 1.3, "T16 Sm5: emergency 1.2-1.3 m/s2", mean, 1.25);
    sm5_stop(1, 160.0f, &te, &de, &pk);
    printf("  T16 Sm5 emergency from 160: %.1f s, %.0f m, mean %.2f m/s2\n", (double)te, (double)de, (160.0 / 3.6) / te);
    /* EP build-up at 40 km/h (e-brake fills part; the EP cylinder must reach its target fast); BP stays charged */
    uopen_test(&r, u_mem, "level", &u_sm1, 2000000, 0.0f);
    r.c.lever = -1.0f;
    for (k = 0; k < 60 * 5; k++) {
        ustep(&r, 1);
        if (r.st->bp_bar < bp_min) bp_min = r.st->bp_bar;
        if (t95 < 0.0f && r.st->bc_avg_bar >= 0.95f * 3.2f) t95 = r.st->t_s;
    }
    printf("  T16 Sm5 EP brake at rest (lever -1): BC 95 %% of 3.2 bar after %.2f s, BP min %.2f bar\n", (double)t95,
           (double)bp_min);
    ck(t95 > 0.0f && t95 < 2.0f, "T16 Sm5: EP brake builds up in < 2 s", t95, 2.0);
    ck(bp_min > 4.99f && r.st->brake_demand == 1.0f, "T16 Sm5: brake pipe stays charged in service, demand 100 %",
       bp_min, r.st->brake_demand);
    /* blending: at 100 km/h the e-brake first, the EP the rest; regen energy */
    uopen_test(&r, u_mem, "level", &u_sm1, 2000000, 100.0f);
    r.c.lever = -0.5f;
    ustep(&r, 60 * 3);
    ck(r.st->eb_kn > 75.0f && r.st->eb_kn < 80.0f && r.st->air_brake_kn < 1.0f, "T16 Sm5: half demand = e-brake only",
       r.st->eb_kn, r.st->air_brake_kn);
    r.c.lever = -1.0f;
    ustep(&r, 60 * 3);
    a = r.st->eb_kn + r.st->air_brake_kn;
    ck(r.st->eb_kn > 105.0f && r.st->air_brake_kn > 40.0f && fabs(a - 162.0) < 8.0, "T16 Sm5: full demand = e-brake + EP fill",
       r.st->eb_kn, r.st->air_brake_kn);
    ck(r.st->regen_kwh > 0.1f, "T16 Sm5: regen energy counted", r.st->regen_kwh, 0);
    /* the brake valve does nothing in combined mode except emergency */
    r.c.lever = 0.0f; r.c.brake_valve = RT_BV_SERVICE; r.c.brake_reduction_bar = 1.5f;
    ustep(&r, 60 * 3);
    ck(r.st->bp_bar > 4.99f && r.st->air_brake_kn < 1.0f, "T16 Sm5: brake valve service position ignored", r.st->bp_bar,
       r.st->air_brake_kn);
    r.c.brake_valve = RT_BV_RUNNING;
    /* ATP service demand = full service demand */
    sim_set_demand(r.sim, RT_DSRC_ATP, RT_DEM_SERVICE);
    ustep(&r, 60 * 2);
    ck(r.st->brake_demand == 1.0f && r.st->bp_bar > 4.99f && r.st->accel_ms2 < -0.95f, "T16 Sm5: ATP service demand = full brake",
       r.st->brake_demand, r.st->accel_ms2);
    sim_set_demand(r.sim, RT_DSRC_ATP, RT_DEM_NONE);
    /* holding brake on 10 permille: holds with lever 0, releases with traction */
    uopen_test(&r, u_mem, "climb10", &u_sm1, 3000000, 0.0f);
    ustep(&r, 60 * 10);
    ck(r.st->v_ms == 0.0f && r.st->holding, "T16 Sm5: holding brake holds on 10 permille", r.st->v_ms, r.st->holding);
    r.c.lever = 0.6f;
    ustep(&r, 60 * 10);
    ck(r.st->speed_kmh > 10.0f && !r.st->holding && r.st->air_brake_kn < 1.0f, "T16 Sm5: traction releases the holding brake",
       r.st->speed_kmh, r.st->air_brake_kn);
    /* wet start: the adhesion of 4 driven axles of 10 limits it */
    uopen_test(&r, u_mem, "level", &u_sm1, 500000, 0.0f);
    r.c.lever = 1.0f;
    ustep(&r, 120);
    a = r.st->te_kn;
    {
        URun w;
        RtSimOptions o;
        memset(&w, 0, sizeof(w));
        w.a.base = u_mem2; w.a.size = sizeof(u_mem2);
        rt_test_path("level", &w.a, &w.path);
        sim_default_options(&o);
        o.start_front_mm = 500000; o.rail = RT_RAIL_WET;
        w.sim = sim_create(&w.a, &w.path, &u_sm1, &o);
        rt_controls_default(&w.c);
        w.st = sim_state(w.sim);
        w.c.lever = 1.0f;
        ustep(&w, 120);
        printf("  T16 Sm5 start TE dry %.0f kN, wet %.0f kN (adhesion of the driven axles)\n", (double)a, (double)w.st->te_kn);
        ck(a > 195.0f && w.st->te_kn < 175.0f, "T16 Sm5: wet rail limits the start (driven-axle adhesion)", a, w.st->te_kn);
    }
    /* 2 units: same performance, both powered */
    uopen_test(&r, u_mem, "level", &u_sm2, 500000, 0.0f);
    r.c.lever = 1.0f;
    t100 = sm5_run_to(&r, 100.0f, 60 * 120);
    ck(t100 >= 25.0f && t100 <= 31.0f && r.st->n_units == 2, "T16 Sm5 x2: 0-100 km/h in 25-31 s", t100, r.st->n_units);
}

/* ---- 5. JKV fixed unit ----------------------------------------------------------------------------------- */
static void t16_jkv_fixed(void)
{
    URun r;
    RtJkvTrainData td;
    build_path(1, 0);
    uopen(&r, u_mem, &s_path, &u_sm2, 4 * KM, 100.0f, 0);
    sim_jkv_get_train_data(r.sim, &td);
    ck(td.jl == RT_JKV_JL_FIXED && td.pit_m == 2 && td.pai_t == 0 && td.jp_t == 0 && td.snj_kmh == 160,
       "T16 JKV: Sm5 x2 train data = fixed unit, PIT 2 units", td.jl, td.pit_m);
    ck(fabs(sim_jkv_decel(r.sim) - 0.8) < 0.001, "T16 JKV: fixed-unit deceleration from the stock (0.8)", sim_jkv_decel(r.sim), 0.8);
    td.pit_m = 1;
    sim_jkv_set_train_data(r.sim, &td);
    ck(r.sim->jkv.pit_mm == 75200 && fabs(sim_jkv_decel(r.sim) - 0.8) < 0.001, "T16 JKV: PIT = units x unit length",
       r.sim->jkv.pit_mm, 75200);
    uopen(&r, u_mem, &s_path, &u_ic, 4 * KM, 100.0f, 0);
    sim_jkv_get_train_data(r.sim, &td);
    ck(td.jl == RT_BRAKE_R && td.pit_m == 204 && r.sim->jkv.pit_mm == 204000, "T16 JKV: loco-hauled train data unchanged",
       td.jl, td.pit_m);
}

/* ---- 6. commuter formation marks + the Sm5 autopilot on a synthetic commuter service ----------------------- */
static RtSvcStop c_stops[5];
static RtService c_svc;

static void svc_commuter(void)
{
    int i;
    memset(&c_svc, 0, sizeof(c_svc));
    memset(c_stops, 0, sizeof(c_stops));
    strcpy(c_svc.id, "t16c"); strcpy(c_svc.kind, "HL"); strcpy(c_svc.train, "9016");
    c_svc.start_s = 1200000; c_svc.start_time = T0; c_svc.end_s = 16 * KM; c_svc.len_m = 150;
    strcpy(c_stops[0].code, "A"); c_stops[0].s_ref = 1200000; c_stops[0].s_stop = 1200000;
    c_stops[0].arr = -1; c_stops[0].dep = T0; c_stops[0].kind = RT_STOP_COMMERCIAL;
    for (i = 1; i <= 3; i++) {
        RtSvcStop *sp = &c_stops[i];
        sp->code[0] = (char)('A' + i);
        sp->s_ref = 4 * i * KM; sp->s_stop = 4 * i * KM + 75200;      /* as baked: the mark for the service's 2 units */
        sp->plat_s0 = 4 * i * KM - 125000; sp->plat_s1 = 4 * i * KM + 125000;
        sp->arr = T0 + 200 * i - 30; sp->dep = T0 + 200 * i; sp->kind = RT_STOP_COMMERCIAL; sp->side = RT_SIDE_LEFT;
    }
    c_stops[3].dep = -1;
    c_svc.n_stop = 4; c_svc.stop = c_stops;
}

static void t16_commuter(void)
{
    static RtAutopilot ap;
    URun r;
    const RtScoreState *sc;
    int i, u, ok_err = 1;
    u32 h[2];
    build_path(1, 1);
    svc_commuter();
    for (u = 1; u <= 2; u++) {
        const RtConsistDef *c = u == 1 ? &u_sm1 : &u_sm2;
        uopen(&r, u_mem, &s_path, c, 1200000, 0.0f, &c_svc);
        ck(rt_service_stop_s(r.sim, 1) == 4 * KM + 37600 * u, "T16 marks: the formation mark for the unit count",
           rt_service_stop_s(r.sim, 1) / 1000.0, (4 * KM + 37600 * u) / 1000.0);
        ck(r.sim->service.cfg.dwell_min_s == 12 && r.sim->service.cfg.conductor_s == 0, "T16 EMU door timings",
           r.sim->service.cfg.dwell_min_s, r.sim->service.cfg.conductor_s);
        ap_run(&r, &ap, &c_svc, 0, 1800);
        sc = rt_score_state(r.sim);
        for (i = 1; i <= 3; i++) if (sc->stop[i].err_mm < -500 || sc->stop[i].err_mm > 500) ok_err = 0;
        printf("  T16 commuter Sm5 x%d: %s, stops %+.2f / %+.2f / %+.2f m, arrivals %+.1f / %+.1f / %+.1f s, score %d of %d %c\n",
               u, r.st->svc_result == RT_SVR_COMPLETE ? "complete" : "NOT complete", sc->stop[1].err_mm / 1000.0,
               sc->stop[2].err_mm / 1000.0, sc->stop[3].err_mm / 1000.0, sc->stop[1].arr_delta_s10 / 10.0,
               sc->stop[2].arr_delta_s10 / 10.0, sc->stop[3].arr_delta_s10 / 10.0, (int)rt_score_total(r.sim),
               (int)sc->max_bonus, rt_score_grade(r.sim));
        ck(r.st->svc_result == RT_SVR_COMPLETE && sc->n_pen == 0 && ok_err, "T16 commuter: autopilot stops at the formation marks",
           sc->n_pen, ok_err);
        ck(rt_score_grade(r.sim) == 'S' || rt_score_grade(r.sim) == 'A', "T16 commuter: autopilot grade S/A",
           rt_score_percent(r.sim), 0);
        h[u - 1] = r.st->hash;
    }
    uopen(&r, u_mem, &s_path, &u_sm2, 1200000, 0.0f, &c_svc);
    ap_run(&r, &ap, &c_svc, 0, 1800);
    ck(r.st->hash == h[1], "T16 commuter: Sm5 autopilot run is deterministic", r.st->hash, h[1]);
    uopen(&r, u_mem, &s_path, &u_ic, 1200000, 0.0f, &c_svc);
    ck(rt_service_stop_s(r.sim, 1) == c_stops[1].s_stop, "T16 marks: a loco-hauled train uses the .svc mark",
       rt_service_stop_s(r.sim, 1) / 1000.0, c_stops[1].s_stop / 1000.0);
}

/* ---- 7. a real Sm5 service (T15's bake), if present: the autopilot drives it to grade S/A ---------------------- */
static void t16_real_commuter(void)
{
    static RtPath path;
    static RtService svc;
    static RtConsistDef c;
    static u8 path_mem[2u * 1024u * 1024u], svc_mem[512u * 1024u];
    static RtAutopilot ap;
    RtArena pa, sa;
    URun r;
    char p[600], names[RT_MAX_VEH][RT_NAME_LEN];
    u32 len;
    char *data;
    int err, n, i, ok_mark = 1;
    float vmax = 0.0f;
    const RtScoreState *sc;
    pa.base = path_mem; pa.size = sizeof(path_mem); pa.used = 0;
    sa.base = svc_mem; sa.size = sizeof(svc_mem); sa.used = 0;
    sprintf(p, "%s/../services/k9065_20261124.svc", u_stock);
    data = read_all(p, &len);
    if (!data) { printf("  T16 real commuter: k9065 missing, skipped\n"); return; }
    err = rt_svc_load(data, len, &sa, &svc);
    free(data);
    sprintf(p, "%s/../services/%s", u_stock, svc.path);
    data = err == 0 ? read_all(p, &len) : 0;
    if (!data) { printf("  T16 real commuter: k9065 not loadable, skipped\n"); return; }
    err = rt_path_load(data, len, &pa, &path);
    free(data);
    if (err != RT_LOAD_OK) { printf("  T16 real commuter: path not loadable, skipped\n"); return; }
    memset(&c, 0, sizeof(c));
    n = rt_composition_parse(svc.composition, svc.lead, names, RT_MAX_VEH, &vmax);
    c.load = 0.4f; c.n = n;
    for (i = 0; i < n; i++) { strcpy(c.file[i], names[i]); load_vehicle(names[i], &c.veh[i]); }
    rt_consist_cap_vmax(&c, vmax);
    rt_consist_set_class(&c);
    ck(n == 2 && c.speed_class == RT_SPD_EMU, "T16 real commuter: Sm5 Sm5 from the composition, EMU class", n, c.speed_class);
    memset(&r, 0, sizeof(r));
    r.a.base = u_mem; r.a.size = sizeof(u_mem);
    {
        RtSimOptions o;
        sim_default_options(&o);
        o.start_front_mm = svc.start_s;
        r.sim = sim_create(&r.a, &path, &c, &o);
    }
    sim_set_service(r.sim, &svc);
    rt_controls_default(&r.c);
    r.st = sim_state(r.sim);
    for (i = 1; i < (int)svc.n_stop; i++)              /* the baked s_stop is the formation mark for 2 units */
        if (svc.stop[i].kind == RT_STOP_COMMERCIAL && i < (int)svc.n_stop - 1 && rt_service_stop_s(r.sim, i) != svc.stop[i].s_stop)
            ok_mark = 0;
    ck(ok_mark, "T16 real commuter: formation marks (2 units) = the baked stop marks", ok_mark, 1);
    rt_autopilot_init(&ap, &path, &svc, &c);
    for (i = 0; i < 3600 * 60 && r.st->svc_result == RT_SVR_RUNNING; i++) {
        rt_autopilot_step(&ap, r.sim, &r.c);
        ustep(&r, 1);
    }
    sc = rt_score_state(r.sim);
    printf("  T16 real commuter k9065 (Sm5 x2, %d stops): score %d of %d (%d %%) grade %c, %d penalties, energy %d %%\n",
           (int)svc.n_stop, (int)rt_score_total(r.sim), (int)sc->max_bonus, rt_score_percent(r.sim), rt_score_grade(r.sim),
           (int)sc->n_pen, (int)sc->energy_pct);
    ck(r.st->svc_result == RT_SVR_COMPLETE && sc->n_pen == 0 && rt_score_percent(r.sim) >= 90,
       "T16 real commuter: autopilot drives k9065 cleanly (>= 90 %)", rt_score_percent(r.sim), sc->n_pen);
}

int test_t16_all(const char *stock_dir, int *pass, int *fail)
{
    u_pass = 0; u_fail = 0;
    if (stock_dir) u_stock = stock_dir;
    if (!load_consist_file("ic_sr2_7ed", &u_ic) || !load_consist_file("sm5x1", &u_sm1) || !load_consist_file("sm5x2", &u_sm2)) {
        printf("FAIL (T16): consists\n"); *fail += 1; return 1;
    }
    printf("\nT16 tests (JKV display lead, timetable/energy scoring, Sm5):\n");
    t16_display_lead();
    t16_bands();
    t16_timetable_energy();
    t16_sm5_physics();
    t16_jkv_fixed();
    t16_commuter();
    t16_real_commuter();
    printf("T16: %d passed, %d failed\n", u_pass, u_fail);
    *pass += u_pass;
    *fail += u_fail;
    return u_fail;
}
