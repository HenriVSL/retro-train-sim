/* test_main.cpp - Mac (and VC6) unit + physics tests for the T2 core (rt_tests [stock_dir]).
   Prints a numbers table (copied into docs/PHYSICS.md) and PASS/FAIL per check; exit code = failures. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#ifdef _MSC_VER
#include <float.h>
#endif
#include "../rt_sim.h"
#include "../rt_pathx.h"
#include "../rt_math.h"
#include "test_paths.h"

static int g_fail, g_pass;
int test_signal_all(const char *stock_dir, int *pass, int *fail);   /* T3: test_signal.cpp */
int test_service_all(const char *stock_dir, int *pass, int *fail);  /* T4: test_service.cpp */
int test_aid_all(const char *stock_dir, int *pass, int *fail);      /* T13: test_aid.cpp */
int test_t16_all(const char *stock_dir, int *pass, int *fail);      /* T16: test_t16.cpp */
int test_t19_all(const char *stock_dir, int *pass, int *fail);      /* T19: test_t19.cpp */
int test_t22_all(const char *stock_dir, int *pass, int *fail);      /* T22: test_t22.cpp */
int test_t25_all(const char *stock_dir, int *pass, int *fail);      /* T25: test_t25.cpp */
static u8 g_mem[4u * 1024u * 1024u];
static RtConsistDef g_ic;
static const char *g_stock = "../data/stock";

/* VC6 has no variadic macros: plain functions */
static void check(int ok, const char *fmt, ...)
{
    va_list ap;
    if (ok) { g_pass++; return; }
    g_fail++;
    printf("FAIL: ");
    va_start(ap, fmt); vprintf(fmt, ap); va_end(ap);
    printf("\n");
}
static void range(const char *name, double x, double lo, double hi)
{
    check(x >= lo && x <= hi, "%s = %.3f not in [%.3f, %.3f]", name, x, lo, hi);
}

static char *read_file(const char *path, u32 *len)
{
    FILE *f = fopen(path, "rb");
    long n;
    char *buf;
    if (!f) return 0;
    fseek(f, 0, SEEK_END); n = ftell(f); fseek(f, 0, SEEK_SET);
    buf = (char *)malloc((size_t)n + 1);
    if (fread(buf, 1, (size_t)n, f) != (size_t)n) { fclose(f); free(buf); return 0; }
    buf[n] = 0; fclose(f); *len = (u32)n;
    return buf;
}

static int load_consist(const char *name, RtConsistDef *c)
{
    char p[512];
    u32 len;
    char *t;
    int i;
    sprintf(p, "%s/%s.txt", g_stock, name);
    t = read_file(p, &len);
    if (!t) return 0;
    rt_consist_parse(t, len, c);
    free(t);
    for (i = 0; i < c->n; i++) {
        sprintf(p, "%s/%s.txt", g_stock, c->file[i]);
        t = read_file(p, &len);
        if (!t || !rt_vehicle_parse(t, len, &c->veh[i])) { free(t); return 0; }
        check(c->veh[i].unknown_keys == 0, "%s: %d unknown keys", p, (int)c->veh[i].unknown_keys);
        free(t);
    }
    return 1;
}

/* ---- a tiny harness ------------------------------------------------------------------------------- */
typedef struct Run {
    RtArena arena;
    RtPath path;
    RtSim *sim;
    RtControls c;
    const RtSimState *st;
    u32 events[64];          /* count per event code (< 64) */
} Run;

static int run_open(Run *r, const char *path, const RtSimOptions *o)
{
    memset(r, 0, sizeof(*r));
    r->arena.base = g_mem; r->arena.size = sizeof(g_mem);
    if (!rt_test_path(path, &r->arena, &r->path)) return 0;
    r->sim = sim_create(&r->arena, &r->path, &g_ic, o);
    if (!r->sim) return 0;
    rt_controls_default(&r->c);
    r->st = sim_state(r->sim);
    return 1;
}

static void run_steps(Run *r, int n)
{
    RtEvent ev[32];
    int k, m;
    for (k = 0; k < n; k++) {
        sim_input(r->sim, &r->c);
        sim_step(r->sim, 1);
        while ((m = sim_events(r->sim, ev, 32)) > 0) {
            int j;
            for (j = 0; j < m; j++) if (ev[j].code < 64) r->events[ev[j].code]++;
        }
    }
}

static RtSimOptions opts(float v0_kmh, float start_m)
{
    RtSimOptions o;
    sim_default_options(&o);
    o.start_speed_kmh = v0_kmh;
    if (start_m >= 0.0f) o.start_front_mm = (s32)(start_m * 1000.0f);
    return o;
}

/* ---- unit tests ---------------------------------------------------------------------------------- */
static void test_parse(void)
{
    float f = 0.0f;
    char k[32], v[32];
    u32 pos = 0;
    const char *txt = "# c\r\nmass_t = 82  # [S2]\r\n\r\nname=Sr2\nnoeq line\nx = -1.5";
    check(rt_parse_float("0.6", &f) && f == 0.6f, "0.6 -> %g", (double)f);
    check(rt_parse_float("-12.25", &f) && f == -12.25f, "-12.25");
    check(rt_parse_float("280", &f) && f == 280.0f, "280");
    check(rt_parse_float("0.01666666", &f) && f == 0.01666666f, "0.01666666 -> %.9g", (double)f);
    check(rt_parse_float("123456789", &f) && f == 123456700.0f, "123456789 -> %.0f (7 digits kept)", (double)f);
    check(rt_parse_float("abc", &f) == 0, "abc is not a number");
    check(rt_kv_next(txt, (u32)strlen(txt), &pos, k, 32, v, 32) && !strcmp(k, "mass_t") && !strcmp(v, "82"), "kv1 %s=%s", k, v);
    check(rt_kv_next(txt, (u32)strlen(txt), &pos, k, 32, v, 32) && !strcmp(k, "name") && !strcmp(v, "Sr2"), "kv2 %s=%s", k, v);
    check(rt_kv_next(txt, (u32)strlen(txt), &pos, k, 32, v, 32) && !strcmp(k, "x") && !strcmp(v, "-1.5"), "kv3 %s=%s", k, v);
    check(rt_kv_next(txt, (u32)strlen(txt), &pos, k, 32, v, 32) == 0, "kv end");
}

static void test_path_queries(void)
{
    RtSpeedSeg sp[3];
    RtGradeSeg gr[2];
    RtCurveSeg cu[2];
    RtObject ob[3];
    RtGeoPoint geo[2];
    RtPath p;
    float x, y, z, h;
    s32 sn = 0;
    int kn = 0;
    memset(sp, 0, sizeof(sp)); memset(ob, 0, sizeof(ob)); memset(&p, 0, sizeof(p));
    sp[0].s = 0;    sp[0].kmh[RT_SPD_EMU] = 120;                                  /* LOCO missing -> EMU */
    sp[1].s = 1000; sp[1].kmh[RT_SPD_LOCO] = 160; sp[1].kmh[RT_SPD_EMU] = 140;   /* TS9 missing -> LOCO */
    sp[2].s = 5000; sp[2].kmh[RT_SPD_LOCO] = 80; sp[2].kmh[RT_SPD_TS9] = 60;
    gr[0].s = 0; gr[0].permille_x10 = 50; gr[0].z_mm = 10000;
    gr[1].s = 2000000; gr[1].permille_x10 = -20; gr[1].z_mm = 20000;
    cu[0].s = 0; cu[0].radius_m = 0; cu[1].s = 3000; cu[1].radius_m = -700;
    ob[0].s = 100; ob[1].s = 200; ob[2].s = 200;
    geo[0].s = 0; geo[0].x = 0.0f; geo[0].y = 0.0f; geo[0].z = 0.0f;
    geo[1].s = 100000; geo[1].x = 0.0f; geo[1].y = 100.0f; geo[1].z = 1.0f;
    p.length_mm = 10000;
    p.n_speed = 3; p.speed = sp; p.n_grade = 2; p.grade = gr; p.n_curve = 2; p.curve = cu;
    p.n_obj = 3; p.obj = ob; p.n_geo = 2; p.geo = geo;
    check(rt_path_speed_kmh(&p, 500, RT_SPD_LOCO) == 120, "fallback to EMU");
    check(rt_path_speed_kmh(&p, 1000, RT_SPD_LOCO) == 160, "seg start inclusive");
    check(rt_path_speed_kmh(&p, 999, RT_SPD_EMU) == 120, "before seg 1");
    check(rt_path_speed_kmh(&p, 2000, RT_SPD_TS9) == 160, "TS9 0 -> LOCO");
    check(rt_path_speed_kmh(&p, 6000, RT_SPD_TS9) == 60, "TS9 value");
    check(rt_path_speed_kmh(&p, -50, RT_SPD_EMU) == 120, "before start -> first");
    check(rt_path_speed_min_kmh(&p, 2000, 6000, RT_SPD_LOCO) == 80, "min over extent");
    check(rt_path_speed_min_kmh(&p, 1500, 4000, RT_SPD_EMU) == 140, "min inside one seg");
    check(rt_path_next_speed_change(&p, 1500, RT_SPD_LOCO, 100000, &sn, &kn) && sn == 5000 && kn == 80, "next change");
    check(rt_path_grade(&p, 1000000) == 5.0f, "grade");
    check(rt_path_grade(&p, 3000000) == -2.0f, "grade 2");
    h = rt_path_height(&p, 1000000);
    check(h > 14.99f && h < 15.01f, "height %g", (double)h);
    check(rt_path_radius(&p, 3500) == -700, "radius");
    check(rt_path_first_obj(&p, 150) == 1, "first obj");
    check(rt_path_first_obj(&p, 201) == 3, "first obj none");
    check(rt_path_first_obj(&p, 0) == 0, "first obj 0");
    rt_path_geo(&p, 50000, &x, &y, &z, &h);
    check(y > 49.99f && y < 50.01f && h > 1.57f && h < 1.58f, "geo y=%g heading=%g", (double)y, (double)h);
}

static void test_consist(void)
{
    float m = rt_consist_mass_t(&g_ic), l = rt_consist_length_m(&g_ic);
    printf("consist '%s': %d vehicles, %.1f t, %.1f m, vmax %.0f, brake weight %.0f %%\n", g_ic.name, (int)g_ic.n,
           (double)m, (double)l, (double)rt_consist_vmax_kmh(&g_ic), (double)rt_consist_brake_pct(&g_ic));
    check(g_ic.n == 8, "8 vehicles");
    range("mass_t", m, 430.0, 500.0);
    range("length_m", l, 190.0, 230.0);
    check(rt_consist_brake_pct(&g_ic) >= 132.0f, "brake weight >= 132 %% for 200 km/h");
}

/* ---- physics -------------------------------------------------------------------------------------- */
static double g_num[64];
static const char *g_numname[64];
static int g_nnum;
static void num(const char *name, double v) { if (g_nnum < 64) { g_numname[g_nnum] = name; g_num[g_nnum++] = v; } }

static void test_accel(void)
{
    Run r;
    RtSimOptions o = opts(0.0f, -1.0f);
    float t100 = -1, t160 = -1, t200 = -1, d100 = 0, s0;
    double res200 = 0.0, vmax = 0.0, slip_s = 0.0;
    int slip_lamp = 0;
    int k;
    run_open(&r, "level", &o);
    s0 = (float)r.st->s_front_mm;
    r.c.lever = 1.0f;
    for (k = 0; k < 60 * 900; k++) {
        run_steps(&r, 1);
        if (t100 < 0 && r.st->speed_kmh >= 100.0f) { t100 = r.st->t_s; d100 = ((float)r.st->s_front_mm - s0) * 0.001f; }
        if (t160 < 0 && r.st->speed_kmh >= 160.0f) t160 = r.st->t_s;
        if (t200 < 0 && r.st->speed_kmh >= 200.0f) { t200 = r.st->t_s; res200 = r.st->resist_kn; }
        if (r.st->speed_kmh > vmax) vmax = r.st->speed_kmh;
        if (r.st->adh_limited && t200 < 0) slip_s += RT_DT;
        if (r.st->slip) slip_lamp++;
    }
    num("0-100 km/h time (s)", t100);
    num("0-100 km/h distance (m)", d100);
    num("0-160 km/h time (s)", t160);
    num("0-200 km/h time (s)", t200);
    num("top speed level, full power (km/h)", vmax);
    num("resistance at 200 km/h (kN)", res200);
    range("0-100 s", t100, 50.0, 75.0);
    range("0-160 s", t160, 110.0, 200.0);
    range("top speed", vmax, 205.0, 213.0);
    range("res200 kN", res200, 25.0, 40.0);
    num("at adhesion limit 0-200 km/h, dry, full power (s)", slip_s);
    check(slip_lamp == 0, "no slip lamp on dry rail (%d steps)", slip_lamp);
}

static void test_wet_start(void)
{
    Run r;
    RtSimOptions o = opts(0.0f, -1.0f);
    float t100 = -1;
    int k;
    o.rail = RT_RAIL_WET;
    run_open(&r, "level", &o);
    r.c.lever = 1.0f;
    for (k = 0; k < 60 * 200 && t100 < 0; k++) { run_steps(&r, 1); if (r.st->speed_kmh >= 100.0f) t100 = r.st->t_s; }
    num("0-100 km/h time, wet rail (s)", t100);
    check(r.events[RT_EV_SLIP_ON] > 0, "slip lamp on wet rail at full power");
    range("wet 0-100", t100, 70.0, 130.0);
}

static void test_climb(void)
{
    Run r;
    RtSimOptions o = opts(0.0f, 2900.0f);
    float v_end, t50 = -1, s;
    int k;
    /* full power up 30 km of 10 permille: speed at the top */
    run_open(&r, "climb10", &o);
    r.c.lever = 1.0f;
    for (k = 0; k < 60 * 1500; k++) { run_steps(&r, 1); if (r.st->s_front_mm > 32000000) break; }
    num("10 permille, full power: speed at the top (km/h)", r.st->speed_kmh);
    range("climb top speed", r.st->speed_kmh, 195.0, 213.0);
    /* half lever: balancing speed */
    o = opts(160.0f, 4000.0f);
    run_open(&r, "climb10", &o);
    r.c.lever = 0.5f;
    for (k = 0; k < 60 * 400; k++) run_steps(&r, 1);
    v_end = r.st->speed_kmh;
    num("10 permille, lever 0.5: balancing speed (km/h)", v_end);
    range("balancing 0.5", v_end, 110.0, 170.0);
    /* hill start on 10 permille from standstill, whole train on the grade */
    o = opts(0.0f, 5000.0f);
    run_open(&r, "climb10", &o);
    s = (float)r.st->s_front_mm;
    r.c.lever = 1.0f;
    for (k = 0; k < 60 * 300 && t50 < 0; k++) { run_steps(&r, 1); if (r.st->speed_kmh >= 50.0f) t50 = r.st->t_s; }
    num("10 permille hill start: 0-50 km/h (s)", t50);
    range("hill start", t50, 25.0, 60.0);
    check((float)r.st->s_front_mm > s, "moved uphill");
    /* rollback: no brakes, no power -> rolls back */
    o = opts(0.0f, 5000.0f);
    run_open(&r, "climb10", &o);
    run_steps(&r, 60 * 10);
    check(r.st->v_ms < -0.5f, "rolls back on 10 permille without brakes (v=%g)", (double)r.st->v_ms);
    /* holding with the lever in e-brake (loco air blending) at standstill */
    o = opts(0.0f, 5000.0f);
    run_open(&r, "climb10", &o);
    r.c.lever = -1.0f;
    run_steps(&r, 60 * 20);
    check(r.st->v_ms > -0.3f, "lever -1 holds on 10 permille (v=%g, bc loco %g)", (double)r.st->v_ms, (double)r.st->bc_loco_bar);
}

/* brake from v0 on level: returns distance (m), *t_out time (s) */
static double brake_from(float v0, int valve, float red, float lever, float *t_out, float *amax)
{
    Run r;
    RtSimOptions o = opts(v0, 5000.0f);
    s32 s0;
    int k;
    float am = 0.0f;
    run_open(&r, "level", &o);
    s0 = r.st->s_front_mm;
    r.c.brake_valve = valve;
    r.c.brake_reduction_bar = red;
    r.c.lever = lever;
    for (k = 0; k < 60 * 400; k++) {
        run_steps(&r, 1);
        if (-r.st->accel_ms2 > am) am = -r.st->accel_ms2;
        if (r.st->v_ms == 0.0f) break;
    }
    *t_out = r.st->t_s;
    if (amax) *amax = am;
    return (double)(r.st->s_front_mm - s0) * 0.001;
}

static void test_braking(void)
{
    float t, am;
    double d;
    d = brake_from(200.0f, RT_BV_EMERGENCY, 0.0f, 0.0f, &t, &am);
    num("emergency from 200: distance (m)", d); num("emergency from 200: time (s)", t);
    num("emergency from 200: mean decel (m/s2)", (200.0 / 3.6) / t);
    num("emergency: peak decel (m/s2)", am);
    range("emerg 200 m", d, 1600.0, 2100.0);
    d = brake_from(160.0f, RT_BV_EMERGENCY, 0.0f, 0.0f, &t, 0);
    num("emergency from 160: distance (m)", d); num("emergency from 160: time (s)", t);
    range("emerg 160 m", d, 1000.0, 1400.0);
    d = brake_from(200.0f, RT_BV_SERVICE, 1.5f, 0.0f, &t, &am);
    num("full service from 200: distance (m)", d); num("full service from 200: time (s)", t);
    num("full service from 200: mean decel (m/s2)", (200.0 / 3.6) / t);
    num("full service: peak decel (m/s2)", am);
    range("service 200 m", d, 2200.0, 3000.0);
    d = brake_from(160.0f, RT_BV_SERVICE, 1.5f, 0.0f, &t, 0);
    num("full service from 160: distance (m)", d); num("full service from 160: time (s)", t);
    range("service 160 m", d, 1400.0, 2000.0);
    d = brake_from(160.0f, RT_BV_SERVICE, 0.7f, 0.0f, &t, &am);
    num("service 0.7 bar from 160: distance (m)", d);
    num("service 0.7 bar: peak decel (m/s2)", am);
    d = brake_from(160.0f, RT_BV_RUNNING, 0.0f, -1.0f, &t, &am);
    num("e-brake only (lever -1) from 160: distance (m)", d);
    num("e-brake only: peak decel (m/s2)", am);
    range("ebrake 160 m", d, 2500.0, 6000.0);
}

/* T5: e-brake + train air brake together. The loco's automatic brake is cut out while the e-brake works, so the
   wheel-slide lamp stays off on dry rail; it lights on leaves (genuinely low adhesion). Loco air comes back below
   eb_full_kmh and in emergency; the independent brake always works. */
static void blend_run(int rail, int valve, float loco_brake, int *slide_steps, float *bc_loco_fast, float *bc_end,
                      float *dist_m)
{
    Run r;
    RtSimOptions o = opts(160.0f, 5000.0f);
    s32 s0;
    int k;
    o.rail = rail;
    run_open(&r, "level", &o);
    s0 = r.st->s_front_mm;
    r.c.lever = -1.0f;
    r.c.brake_valve = valve;
    r.c.brake_reduction_bar = 1.5f;
    r.c.loco_brake = loco_brake;
    *slide_steps = 0;
    *bc_loco_fast = 0.0f;
    for (k = 0; k < 60 * 400; k++) {
        run_steps(&r, 1);
        if (r.st->slide) (*slide_steps)++;
        if (r.st->t_s > 8.0f && r.st->speed_kmh > 20.0f && r.st->bc_loco_bar > *bc_loco_fast)
            *bc_loco_fast = r.st->bc_loco_bar;
        if (r.st->v_ms == 0.0f) break;
    }
    run_steps(&r, 60 * 5);
    *bc_end = r.st->bc_loco_bar;
    *dist_m = (float)(r.st->s_front_mm - s0) * 0.001f;
}

static void test_blended_brake(void)
{
    int sl;
    float bcf, bce, d;
    blend_run(RT_RAIL_DRY, RT_BV_SERVICE, 0.0f, &sl, &bcf, &bce, &d);
    num("e-brake + full service from 160, dry: distance (m)", d);
    check(sl == 0, "e-brake + full service, dry: no wheel-slide lamp (%d steps lit)", sl);
    check(bcf < 0.05f, "e-brake working: loco automatic brake cut out (loco BC %g bar)", (double)bcf);
    check(bce > 2.0f, "loco air back below the e-brake fade speed (loco BC at rest %g bar)", (double)bce);
    blend_run(RT_RAIL_LEAVES, RT_BV_SERVICE, 0.0f, &sl, &bcf, &bce, &d);
    num("e-brake + full service from 160, leaves: slide lamp lit (s)", sl / 60.0);
    check(sl > 60 * 5, "e-brake + full service on leaves: wheel-slide lamp lights (%d steps)", sl);
    blend_run(RT_RAIL_DRY, RT_BV_EMERGENCY, 0.0f, &sl, &bcf, &bce, &d);
    check(bcf > 3.0f, "emergency with the lever in brake: loco air brake applies (loco BC %g bar)", (double)bcf);
    blend_run(RT_RAIL_DRY, RT_BV_RUNNING, 1.0f, &sl, &bcf, &bce, &d);
    check(bcf > 3.5f, "independent loco brake works with the e-brake (loco BC %g bar)", (double)bcf);
}

static void test_brake_timing(void)
{
    Run r;
    RtSimOptions o = opts(0.0f, 5000.0f);
    float t_loco = -1, t_rear = -1, t_rear_start = -1, t_rel = -1, final_bc, t_bp_rear = -1;
    int k;
    /* full service at standstill: BC build-up */
    run_open(&r, "level", &o);
    r.c.brake_valve = RT_BV_SERVICE; r.c.brake_reduction_bar = 1.5f;
    final_bc = g_ic.veh[g_ic.n - 1].bc_service_bar;
    for (k = 0; k < 60 * 30; k++) {
        run_steps(&r, 1);
        if (t_bp_rear < 0 && r.st->bp_rear_bar < 4.9f) t_bp_rear = r.st->t_s;
        if (t_rear_start < 0 && r.st->bc_rear_bar > 0.3f) t_rear_start = r.st->t_s;
        if (t_loco < 0 && r.st->bc_loco_bar >= 0.95f * final_bc) t_loco = r.st->t_s;
        if (t_rear < 0 && r.st->bc_rear_bar >= 0.95f * final_bc) t_rear = r.st->t_s;
    }
    num("full service: BP rear starts falling (s)", t_bp_rear);
    num("full service: rear BC > 0.3 bar (s)", t_rear_start);
    num("full service: loco BC 95 % (s)", t_loco);
    num("full service: rear BC 95 % (s)", t_rear);
    range("svc rear 95", t_rear, 4.0, 9.0);
    check(r.st->bp_bar > 3.45f && r.st->bp_bar < 3.55f, "BP held at 3.5 (%g)", (double)r.st->bp_bar);
    check(r.events[RT_EV_BRAKE_APPLY] == 1, "one brake hiss event");
    /* release */
    r.c.brake_valve = RT_BV_RUNNING;
    for (k = 0; k < 60 * 60; k++) {
        float t0 = r.st->t_s;
        run_steps(&r, 1);
        if (t_rel < 0 && r.st->bc_rear_bar < 0.1f) { t_rel = r.st->t_s - 30.0f; (void)t0; }
    }
    num("release from full service: rear BC < 0.1 bar (s)", t_rel);
    range("release", t_rel, 6.0, 25.0);
    check(r.st->bp_bar > 4.98f, "BP recharged (%g)", (double)r.st->bp_bar);
    check(r.events[RT_EV_COMPRESSOR_ON] >= 1, "compressor ran after the recharge (MR %g)", (double)r.st->mr_bar);
    /* emergency */
    o = opts(0.0f, 5000.0f);
    run_open(&r, "level", &o);
    r.c.brake_valve = RT_BV_EMERGENCY;
    t_rear = -1; t_rear_start = -1;
    for (k = 0; k < 60 * 20; k++) {
        run_steps(&r, 1);
        if (t_rear_start < 0 && r.st->bc_rear_bar > 0.3f) t_rear_start = r.st->t_s;
        if (t_rear < 0 && r.st->bc_rear_bar >= 0.95f * 3.8f) t_rear = r.st->t_s;
    }
    num("emergency: rear BC > 0.3 bar (s)", t_rear_start);
    num("emergency: rear BC 95 % (s)", t_rear);
    range("emerg rear 95", t_rear, 3.0, 7.0);
    check(r.events[RT_EV_EMERGENCY] == 1, "emergency event");
}

static void test_misc(void)
{
    Run r;
    RtSimOptions o = opts(0.0f, 500.0f);
    s32 s0;
    int k;
    float g_mid = 0.0f;
    /* slow creep: tiny traction moves the train without stalling on mm rounding */
    run_open(&r, "level", &o);
    s0 = r.st->s_front_mm;
    r.c.lever = 0.04f;             /* 11 kN < starting resistance (~15 kN): must not move */
    run_steps(&r, 60 * 5);
    check(r.st->s_front_mm == s0, "starting resistance holds a tiny lever (%d mm)", (int)(r.st->s_front_mm - s0));
    r.c.lever = 0.07f;             /* ~5 kN net: 0.01 m/s2, the first steps move ~0.0002 mm each */
    run_steps(&r, 60 * 20);
    check(r.st->s_front_mm - s0 > 1000, "creeps forward (%d mm)", (int)(r.st->s_front_mm - s0));
    /* reverse */
    o = opts(0.0f, 500.0f);
    run_open(&r, "level", &o);
    s0 = r.st->s_front_mm;
    r.c.reverser = RT_REV_R; r.c.lever = 0.2f;
    run_steps(&r, 1);              /* reverser accepted at rest with lever > 0? no: refused, lever must be <= 0 */
    r.c.lever = 0.0f; run_steps(&r, 1);
    r.c.lever = 0.2f; run_steps(&r, 60 * 15);
    check(r.st->s_front_mm < s0 - 1000, "reverses (%d mm)", (int)(r.st->s_front_mm - s0));
    check(r.events[RT_EV_REVERSER_REFUSED] == 1 && r.events[RT_EV_REVERSER] == 1, "reverser refused once, then accepted");
    /* neutral section at 12 km on 'mixed': main breaker trips */
    o = opts(100.0f, 11800.0f);
    run_open(&r, "mixed", &o);
    r.c.lever = 0.3f;
    run_steps(&r, 60 * 10);
    check(r.events[RT_EV_MB_TRIP] == 1, "MB tripped in the neutral section");
    check(!r.st->main_breaker && r.st->te_kn == 0.0f, "no traction after the trip");
    r.c.main_breaker = 0; r.c.lever = 0.0f; run_steps(&r, 2);
    r.c.main_breaker = 1; run_steps(&r, 2);
    check(r.st->main_breaker, "MB re-closed after the switch cycle");
    r.c.lever = 0.3f; run_steps(&r, 60 * 5);
    check(r.st->te_kn > 10.0f, "traction back (%g kN)", (double)r.st->te_kn);
    /* crest: per-vehicle gravity. Train centred on the crest at 9 km: + and - halves cancel */
    o = opts(0.0f, 9000.0f + 103.0f);
    run_open(&r, "crest", &o);
    r.c.loco_brake = 1.0f;
    run_steps(&r, 1);
    g_mid = r.st->grade_kn;
    check(g_mid > -8.0f && g_mid < 8.0f, "gravity over the crest nearly cancels (%g kN)", (double)g_mid);
    /* ATP hook: service demand -> full service, traction cut; cleared -> release */
    o = opts(120.0f, 1000.0f);
    run_open(&r, "level", &o);
    r.c.lever = 0.5f;
    run_steps(&r, 60);
    sim_set_demand(r.sim, RT_DSRC_ATP, RT_DEM_SERVICE);
    run_steps(&r, 60 * 10);
    check(r.st->te_kn == 0.0f && r.st->bp_bar < 3.6f && r.st->brake_valve == RT_BV_SERVICE, "ATP service brake (bp %g)", (double)r.st->bp_bar);
    sim_set_demand(r.sim, RT_DSRC_ATP, RT_DEM_NONE);
    run_steps(&r, 60 * 20);
    check(r.st->bp_bar > 4.9f && r.st->te_kn == 0.0f, "released; traction waits for lever 0 (block %x)", (unsigned)r.st->trac_block);
    r.c.lever = 0.0f; run_steps(&r, 1); r.c.lever = 0.5f; run_steps(&r, 120);
    check(r.st->te_kn > 10.0f, "traction after lever cycle");
    /* doors interlock */
    sim_set_doors(r.sim, 1); run_steps(&r, 60);
    check(r.st->te_kn == 0.0f && (r.st->trac_block & RT_TB_DOORS), "doors block traction");
    sim_set_doors(r.sim, 0);
    /* speed limit over the train extent (steps path: 120 at 10 km, 80 at 12 km) */
    o = opts(0.0f, 12100.0f);
    run_open(&r, "steps", &o);
    check(r.st->limit_front_kmh == 80 && r.st->limit_kmh == 80, "limit at 12.1 km");
    o = opts(0.0f, 13100.0f);
    run_open(&r, "steps", &o);
    check(r.st->limit_front_kmh == 160 && r.st->limit_kmh == 80, "rear still in the 80 zone (%d/%d)", (int)r.st->limit_front_kmh, (int)r.st->limit_kmh);
    o = opts(0.0f, 15150.0f);
    run_open(&r, "steps", &o);
    check(r.st->limit_kmh == 100, "TS9 double-deck limit (%d)", (int)r.st->limit_kmh);
    /* pantograph and MB from cold */
    o = opts(0.0f, 500.0f);
    o.ready = 0;
    run_open(&r, "level", &o);
    r.c.panto_up = 1; r.c.main_breaker = 0;
    run_steps(&r, 60 * 6);
    r.c.main_breaker = 1; run_steps(&r, 2);
    check(r.st->panto == RT_PANTO_UP && r.st->main_breaker && r.st->line_kv > 24.0f, "panto up + MB closed from cold");
    for (k = 0; k < 60 * 60 && !r.st->compressor; k++) run_steps(&r, 1);
    check(r.st->compressor || r.st->mr_bar > 8.0f, "compressor charges MR (%g)", (double)r.st->mr_bar);
}

static u32 det_run(void)
{
    Run r;
    RtSimOptions o = opts(0.0f, -1.0f);
    int k;
    run_open(&r, "mixed", &o);
    for (k = 0; k < 60 * 600; k++) {
        float t = (float)k * RT_DT;
        r.c.lever = t < 200.0f ? 1.0f : (t < 260.0f ? 0.0f : (t < 300.0f ? -0.7f : 0.6f));
        r.c.brake_valve = (t > 400.0f && t < 430.0f) ? RT_BV_SERVICE : RT_BV_RUNNING;
        r.c.brake_reduction_bar = 0.8f;
        if (t > 400.0f && t < 430.0f) r.c.lever = 0.0f;
        run_steps(&r, 1);
    }
    return r.st->hash;
}

int main(int argc, char **argv)
{
    int i;
    u32 h1, h2;
#ifdef _MSC_VER
    _controlfp(_PC_24, _MCW_PC);
    _controlfp(_RC_NEAR, _MCW_RC);
#endif
    if (argc > 1) g_stock = argv[1];
    test_parse();
    test_path_queries();
    if (!load_consist("ic_sr2_7ed", &g_ic)) { printf("FAIL: can't load %s/ic_sr2_7ed.txt\n", g_stock); return 1; }
    test_consist();
    test_accel();
    test_wet_start();
    test_climb();
    test_braking();
    test_blended_brake();
    test_brake_timing();
    test_misc();
    h1 = det_run();
    h2 = det_run();
    check(h1 == h2, "determinism %08x vs %08x", h1, h2);
    printf("\n| measurement | value |\n|---|---|\n");
    for (i = 0; i < g_nnum; i++) printf("| %s | %.2f |\n", g_numname[i], g_num[i]);
    printf("| determinism hash (mixed, 600 s) | %08x |\n", h1);
    test_signal_all(g_stock, &g_pass, &g_fail);     /* T3 */
    test_service_all(g_stock, &g_pass, &g_fail);    /* T4 */
    test_aid_all(g_stock, &g_pass, &g_fail);        /* T13 */
    test_t16_all(g_stock, &g_pass, &g_fail);        /* T16 */
    test_t19_all(g_stock, &g_pass, &g_fail);        /* T19 */
    test_t22_all(g_stock, &g_pass, &g_fail);        /* T22 */
    test_t25_all(g_stock, &g_pass, &g_fail);        /* T25 */
    printf("\n%d passed, %d failed\n", g_pass, g_fail);
    return g_fail;
}
