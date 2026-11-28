/* test_t22.cpp - T22 tests: Sm3 Pendolino (stock numbers, dual traction / brake handles, holding brake), the tilting
   speed class (RATO 2 rule on a synthetic curve path, KR% 50 supervision, tilt failure), the body-tilt display, the
   autopilot at up to 220 km/h and the driving aid for the EP brake; the real Pendolino services when present.
   Called from test_main.cpp: test_t22_all(stock_dir, &pass, &fail). Builds with Mac clang and VC6. Numbers printed go
   to docs/PHYSICS.md 9. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../rt_sim_int.h"
#include "../rt_pathload.h"
#include "../rt_pathx.h"
#include "../rt_math.h"
#include "../rt_aid.h"
#include "../rt_autopilot.h"
#include "test_paths.h"

static int x_pass, x_fail;
static const char *x_stock = "../data/stock";
static u8 x_mem[6u * 1024u * 1024u];
static RtConsistDef x_sm3, x_sm3x2, x_sm5;

static void ck(int ok, const char *what, double a, double b)
{
    if (ok) { x_pass++; return; }
    x_fail++;
    printf("FAIL (T22): %s [%g, %g]\n", what, a, b);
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
    sprintf(p, "%s/%s.txt", x_stock, name);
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
    sprintf(p, "%s/%s.txt", x_stock, name);
    t = read_all(p, &len);
    if (!t) return 0;
    rt_consist_parse(t, len, c);
    free(t);
    for (i = 0; i < c->n; i++) {
        if (!load_vehicle(c->file[i], &c->veh[i])) return 0;
        ck(c->veh[i].unknown_keys == 0, "T22: stock file without unknown keys", (double)c->veh[i].unknown_keys, 0);
    }
    return 1;
}

typedef struct XRun {
    RtArena a;
    RtPath path;
    RtSim *sim;
    RtControls c;
    const RtSimState *st;
    u32 ev[400];
    s32 last_tilt_arg;
} XRun;

static int xopen(XRun *r, const RtPath *p, const RtConsistDef *cons, s32 start_mm, float v0_kmh)
{
    RtSimOptions o;
    memset(r, 0, sizeof(*r));
    r->a.base = x_mem; r->a.size = sizeof(x_mem);
    if (!p) {
        if (!rt_test_path("level", &r->a, &r->path)) return 0;
        p = &r->path;
    }
    sim_default_options(&o);
    o.start_front_mm = start_mm;
    o.start_speed_kmh = v0_kmh;
    r->sim = sim_create(&r->a, p, cons, &o);
    if (!r->sim) return 0;
    rt_controls_default(&r->c);
    r->st = sim_state(r->sim);
    r->last_tilt_arg = -1;
    return 1;
}

static void xstep(XRun *r, int n)
{
    RtEvent ev[32];
    int k, m, j;
    for (k = 0; k < n; k++) {
        sim_input(r->sim, &r->c);
        sim_step(r->sim, 1);
        while ((m = sim_events(r->sim, ev, 32)) > 0)
            for (j = 0; j < m; j++) {
                if (ev[j].code < 400) r->ev[ev[j].code]++;
                if (ev[j].code == RT_EV_TILT) r->last_tilt_arg = ev[j].arg;
            }
    }
}

/* hold a speed with the traction handle (dual: brake handle for braking) */
static void xhold(XRun *r, float vset)
{
    float e = vset - r->st->speed_kmh;
    if (e > 0.0f) { r->c.lever = rt_minf(1.0f, e * 0.2f); r->c.brake_handle = 0.0f; }
    else { r->c.lever = 0.0f; r->c.brake_handle = rt_minf(1.0f, -e * 0.2f); }
}

/* ---- the synthetic curve path (40 km, level) ---------------------------------------------------------------- */
#define KM 1000000
static RtSpeedSeg c_spd[12];
static RtCurveSeg c_crv[16];
static RtGradeSeg c_grd[1];
static RtObject   c_obj[32];
static RtPath     c_path;

static void build_curve_path(void)
{
    /* segment from km, EMU (= LOCO) limit; curves from..to km with radius (+ left, - right) */
    static const int sk[11] = { 0, 6, 9, 14, 17, 22, 25, 30, 33, 36, 37 };
    static const int sv[11] = { 220, 160, 220, 140, 220, 140, 220, 120, 220, 70, 220 };
    static const int cv[7][3] = { { 2000, 3000, 6000 },      /* gentle, not curve-limited at 220 */
                                  { 6500, 8500, 1200 },      /* 160: tilting 200 */
                                  { 14500, 16500, -900 },    /* 140: tilting 175 (right-hand curve) */
                                  { 22500, 24500, 900 },     /* 140 with a diverging switch: stays */
                                  { 30500, 32500, 3000 },    /* 120: not curve-limited (cant < 20 mm) */
                                  { 36200, 36800, 300 },     /* 70: tilt inactive */
                                  { 0, 0, 0 } };
    u32 i, n = 0, nc = 0;
    memset(c_spd, 0, sizeof(c_spd));
    memset(c_crv, 0, sizeof(c_crv));
    memset(c_grd, 0, sizeof(c_grd));
    memset(c_obj, 0, sizeof(c_obj));
    for (i = 0; i < 11; i++) {
        c_spd[i].s = sk[i] * KM;
        c_spd[i].kmh[RT_SPD_EMU] = (u8)sv[i];
        c_spd[i].kmh[RT_SPD_LOCO] = (u8)sv[i];
    }
    c_crv[nc].s = 0; c_crv[nc].radius_m = 0; nc++;
    for (i = 0; cv[i][2] != 0; i++) {
        c_crv[nc].s = cv[i][0] * 1000; c_crv[nc].radius_m = cv[i][2]; nc++;
        c_crv[nc].s = cv[i][1] * 1000; c_crv[nc].radius_m = 0; nc++;
    }
    for (i = 0; i < 20; i++) {                   /* balise groups every 2 km (JKV equipped, no signals) */
        RtObject *o = &c_obj[n++];
        o->s = (s32)(i * 2 + 1) * KM; o->type = RT_OBJ_BALISE_GROUP; o->aux = -1; o->aux2 = 0; o->name = -1;
        if (i == 11) {                           /* the diverging switch at 23.0 km (after the group at 23 km) */
            RtObject *w = &c_obj[n++];
            w->s = 23 * KM + 100000; w->type = RT_OBJ_SWITCH; w->flags = RT_OBJF_DIVERGING; w->aux = 140; w->name = -1;
        }
    }
    memset(&c_path, 0, sizeof(c_path));
    c_path.length_mm = 40 * KM;
    c_path.n_speed = 11; c_path.speed = c_spd;
    c_path.n_grade = 1; c_path.grade = c_grd;
    c_path.n_curve = nc; c_path.curve = c_crv;
    c_path.n_obj = n; c_path.obj = c_obj;
}

/* ---- 1. the rule ------------------------------------------------------------------------------------------- */
static void t22_rule(void)
{
    static RtSpeedSeg out[12], conv[12];
    static const int want[11] = { 220, 200, 220, 175, 220, 140, 220, 120, 220, 70, 220 };
    int n, i, bad = 0, low = -1;
    /* RATO 2: V = sqrt(R (D + I) / 12.5) */
    ck(rt_tilt_cant_mm(160, 1200) == 136 && rt_tilt_curve_kmh(160, 1200, 220) == 200,
       "T22 rule: 160 km/h, R 1200: cant 136 mm, tilting 200 (sqrt(1200 x 429 / 12.5) = 202.9)",
       rt_tilt_cant_mm(160, 1200), rt_tilt_curve_kmh(160, 1200, 220));
    ck(rt_tilt_cant_mm(140, -900) == 142 && rt_tilt_curve_kmh(140, -900, 220) == 175,
       "T22 rule: 140 km/h, R 900: cant 142 mm, tilting 175 (+25 %)", rt_tilt_cant_mm(140, -900),
       rt_tilt_curve_kmh(140, -900, 220));
    ck(rt_tilt_cant_mm(100, 500) == 145 && rt_tilt_curve_kmh(100, 500, 220) == 130,
       "T22 rule: 100 km/h, R 500: I 105 below 120 km/h: cant 145 mm, tilting 130",
       rt_tilt_cant_mm(100, 500), rt_tilt_curve_kmh(100, 500, 220));
    ck(rt_tilt_cant_mm(100, 400) == 150 && rt_tilt_curve_kmh(100, 400, 220) == 115,
       "T22 rule: 100 km/h, R 400: cant capped at 150 mm, tilting 115", rt_tilt_cant_mm(100, 400),
       rt_tilt_curve_kmh(100, 400, 220));
    ck(rt_tilt_curve_kmh(140, 900, 160) == 160, "T22 rule: capped at the line's design max", rt_tilt_curve_kmh(140, 900, 160), 160);
    ck(rt_tilt_cant_mm(120, 3000) == 0 && rt_tilt_curve_kmh(120, 3000, 220) == 120,
       "T22 rule: a gentle curve does not limit the speed (cant < 20 mm): no gain", rt_tilt_cant_mm(120, 3000), 0);
    ck(rt_tilt_curve_kmh(70, 300, 220) == 70 && rt_tilt_curve_kmh(160, 0, 220) == 160,
       "T22 rule: no tilt at <= 70 km/h or on straights", rt_tilt_curve_kmh(70, 300, 220), rt_tilt_curve_kmh(160, 0, 220));
    ck(rt_tilt_curve_kmh(200, 25000, 220) == 200, "T22 rule: R > 20 km is straight", rt_tilt_curve_kmh(200, 25000, 220), 200);
    ck(rt_tilt_curve_kmh(160, 1200, 250) == 200 && rt_tilt_curve_kmh(200, 1900, 250) == 220,
       "T22 rule: never above 220", rt_tilt_curve_kmh(200, 1900, 250), 220);
    ck(rt_tilt_curve_limited(160, 1900) == 0 && rt_tilt_curve_kmh(160, 1900, 220) == 160,
       "T22 rule: 160 in R 1900 is not set by the curve (normal cant 107 mm: conventional 189): no gain",
       rt_tilt_curve_limited(160, 1900), rt_tilt_curve_kmh(160, 1900, 220));
    ck(rt_tilt_curve_limited(210, 1400) == -1 && rt_tilt_curve_kmh(210, 1400, 220) == 210,
       "T22 rule: 210 in R 1400 (oikorata EMU class) is already a tilting limit (conventional max 177): kept",
       rt_tilt_curve_limited(210, 1400), rt_tilt_curve_kmh(210, 1400, 220));
    ck(rt_path_cant_mm(140, 900) == 150 && rt_path_cant_mm(220, 6000) == 64 && rt_path_cant_mm(160, 0) == 0,
       "T22 display cant: max(normal 8 V^2 / R, assumed), <= 150", rt_path_cant_mm(140, 900), rt_path_cant_mm(220, 6000));

    build_curve_path();
    n = rt_path_tilt_speeds(&c_path, RT_SPD_EMU, 220, out, conv, &low);
    for (i = 0; i < 11; i++) {
        if (out[i].kmh[RT_SPD_EMU] != want[i] || out[i].s != c_spd[i].s || out[i].kmh[RT_SPD_LOCO] != c_spd[i].kmh[RT_SPD_LOCO]) {
            printf("  T22 tilt segment %d (%d km): %d, want %d\n", i, (int)(c_spd[i].s / KM), out[i].kmh[RT_SPD_EMU], want[i]);
            bad++;
        }
    }
    printf("  T22 synthetic curve path: %d of 11 segments raised: 160 -> 200 (R 1200), 140 -> 175 (R 900); kept: 140 "
           "with a diverging switch, 120 in R 3000 (not curve-limited), 70 in R 300\n", n);
    for (i = 0; i < 11; i++) if (memcmp(&conv[i], &c_spd[i], sizeof(RtSpeedSeg)) != 0) bad++;
    ck(n == 2 && bad == 0 && low == 0,
       "T22 rule: tilting limits on the synthetic curve path (same segmentation, other classes kept, tilt-off = original)",
       n, bad);
    n = rt_path_tilt_speeds(&c_path, RT_SPD_EMU, 180, out, 0, 0);
    ck(out[1].kmh[RT_SPD_EMU] == 180 && out[3].kmh[RT_SPD_EMU] == 175, "T22 rule: capped at the train's vmax", out[1].kmh[RT_SPD_EMU], 180);
}

/* ---- 1b. an EMU class that already holds the tilting speed (oikorata: EMU 210 / loco-hauled 160 in R 1400) --- */
static RtSpeedSeg o_spd[3];
static RtCurveSeg o_crv[3];
static RtPath     o_path;

static void build_oikorata(void)
{
    memset(o_spd, 0, sizeof(o_spd));
    memset(o_crv, 0, sizeof(o_crv));
    o_spd[0].s = 0;      o_spd[0].kmh[RT_SPD_EMU] = 220; o_spd[0].kmh[RT_SPD_LOCO] = 200;
    o_spd[1].s = 5 * KM; o_spd[1].kmh[RT_SPD_EMU] = 210; o_spd[1].kmh[RT_SPD_LOCO] = 160;
    o_spd[2].s = 8 * KM; o_spd[2].kmh[RT_SPD_EMU] = 220; o_spd[2].kmh[RT_SPD_LOCO] = 200;
    o_crv[0].s = 0; o_crv[1].s = 5200000; o_crv[1].radius_m = 1400; o_crv[2].s = 7800000;
    memset(&o_path, 0, sizeof(o_path));
    o_path.length_mm = 12 * KM;
    o_path.n_speed = 3; o_path.speed = o_spd;
    o_path.n_grade = 1; o_path.grade = c_grd;
    o_path.n_curve = 3; o_path.curve = o_crv;
}

static void t22_oikorata(void)
{
    static RtSpeedSeg out[3], conv[3];
    XRun r;
    int n, low = 0, l_on, l_off;
    build_oikorata();
    memset(c_grd, 0, sizeof(c_grd));
    n = rt_path_tilt_speeds(&o_path, RT_SPD_EMU, 220, out, conv, &low);
    printf("  T22 oikorata-like curve (EMU 210 / loco 160, R 1400): tilting %d, tilt off %d (Vconv 177 -> 175)\n",
           out[1].kmh[RT_SPD_EMU], conv[1].kmh[RT_SPD_EMU]);
    ck(n == 0 && low == 1 && out[1].kmh[RT_SPD_EMU] == 210 && conv[1].kmh[RT_SPD_EMU] == 175 &&
       conv[0].kmh[RT_SPD_EMU] == 220, "T22 rule: EMU class already tilting: kept with the tilt, conventional 175 without",
       out[1].kmh[RT_SPD_EMU], conv[1].kmh[RT_SPD_EMU]);
    xopen(&r, &o_path, &x_sm3, 6500000, 150.0f);
    l_on = r.st->limit_kmh;
    sim_set_tilt(r.sim, 0);
    xstep(&r, 1);
    l_off = r.st->limit_kmh;
    ck(l_on == 210 && l_off == 175 && r.st->limit_conv_kmh == 175, "T22 sim: tilt failure on such a curve -> 175",
       l_on, l_off);
    xopen(&r, &o_path, &x_sm5, 6500000, 150.0f);
    ck(r.st->limit_kmh == 210, "T22 sim: a non-tilting EMU keeps the data's EMU class", r.st->limit_kmh, 210);
}

/* ---- 2. Sm3 physics (level, dry, load 0.4) ------------------------------------------------------------------ */
static float run_to(XRun *r, float v_kmh, int max_steps)
{
    int k;
    for (k = 0; k < max_steps && r->st->speed_kmh < v_kmh; k++) xstep(r, 1);
    return r->st->t_s;
}

static void stop_from(const RtConsistDef *cons, int emergency, float v0, float *t_out, float *d_out, float *mean)
{
    XRun r;
    int k;
    s32 s0;
    xopen(&r, 0, cons, 2000000, v0);
    s0 = r.st->s_front_mm;
    r.c.lever = 0.0f;
    if (emergency) r.c.brake_valve = RT_BV_EMERGENCY; else r.c.brake_handle = 1.0f;
    for (k = 0; k < 60 * 150 && r.st->v_ms != 0.0f; k++) xstep(&r, 1);
    *t_out = r.st->t_s;
    *d_out = (float)(r.st->s_front_mm - s0) * 0.001f;
    *mean = v0 / 3.6f / *t_out;
}

static void t22_physics(void)
{
    XRun r;
    float t100, t160, t200, vtop, ts, ds, ms, te, de, me, t1, d1, m1, t2, d2, m2, tw;
    ck(x_sm3.n == 1 && x_sm3.veh[0].ctrl_mode == RT_CTRL_DUAL && x_sm3.veh[0].ep_brake && x_sm3.veh[0].fixed_unit &&
       x_sm3.veh[0].tilting && x_sm3.speed_class == RT_SPD_EMU && x_sm3x2.n == 2 && rt_consist_tilting(&x_sm3x2) &&
       !rt_consist_tilting(&x_sm5), "T22 Sm3: stock (dual, EP, fixed unit, tilting, EMU class)", x_sm3.n, x_sm3x2.n);
    xopen(&r, 0, &x_sm3, 500000, 0.0f);
    ck(r.st->mass_t > 337.5f && r.st->mass_t < 338.5f && r.st->length_m > 158.8f && r.st->length_m < 159.0f &&
       r.st->vmax_kmh == 220.0f && r.st->brake_pct >= 135.0f, "T22 Sm3: 338 t (328 + 40 % of 25 t), 158.9 m, 220 km/h, >= 135 %",
       r.st->mass_t, r.st->brake_pct);
    ck(r.st->ctrl_mode == RT_CTRL_DUAL && r.st->fixed_unit && r.st->n_units == 1 && r.st->tilt_train && r.st->tilt_on,
       "T22 Sm3: state (dual, fixed unit, tilting on)", r.st->ctrl_mode, r.st->tilt_on);
    r.c.lever = 1.0f;
    t100 = run_to(&r, 100.0f, 60 * 200);
    t160 = run_to(&r, 160.0f, 60 * 300);
    t200 = run_to(&r, 200.0f, 60 * 400);
    xstep(&r, 60 * 200);
    vtop = r.st->speed_kmh;
    xopen(&r, 0, &x_sm3x2, 500000, 0.0f);
    r.c.lever = 1.0f;
    t1 = run_to(&r, 100.0f, 60 * 200);
    {
        RtSimOptions o;
        RtSim *s;
        RtControls c;
        sim_default_options(&o);
        o.start_front_mm = 500000;
        o.rail = RT_RAIL_WET;
        memset(&r, 0, sizeof(r));
        r.a.base = x_mem; r.a.size = sizeof(x_mem);
        rt_test_path("level", &r.a, &r.path);
        s = sim_create(&r.a, &r.path, &x_sm3, &o);
        rt_controls_default(&c);
        c.lever = 1.0f;
        tw = 0.0f;
        while (sim_state(s)->speed_kmh < 100.0f && tw < 200.0f) { sim_input(s, &c); sim_step(s, 1); tw = sim_state(s)->t_s; }
    }
    printf("  T22 Sm3 x1 (338 t): 0-100 %.1f s, 0-160 %.1f s, 0-200 %.1f s, top %.1f km/h; x2 0-100 %.1f s; wet 0-100 %.1f s\n",
           (double)t100, (double)t160, (double)t200, (double)vtop, (double)t1, (double)tw);
    ck(t100 > 54.0f && t100 < 60.0f, "T22 Sm3: 0-100 km/h ~57 s (ROLLING_STOCK S2)", t100, 57);
    ck(t200 > 180.0f && t200 < 196.0f, "T22 Sm3: 0-200 km/h ~190 s (193 s S2)", t200, 190);
    ck(vtop > 218.0f && vtop < 222.5f, "T22 Sm3: top speed ~220 km/h (overspeed fade)", vtop, 220);
    ck(t1 > t100 - 1.5f && t1 < t100 + 1.5f, "T22 Sm3 x2: same acceleration as one unit", t1, t100);
    ck(tw >= t100 && tw < t100 + 15.0f, "T22 Sm3: wet rail start slower, not stuck (8 of 24 axles driven)", tw, t100);

    stop_from(&x_sm3, 0, 200.0f, &ts, &ds, &ms);
    stop_from(&x_sm3, 1, 200.0f, &te, &de, &me);
    stop_from(&x_sm3, 0, 140.0f, &t1, &d1, &m1);
    stop_from(&x_sm3, 1, 140.0f, &t2, &d2, &m2);
    printf("  T22 Sm3 brakes: full service 200-0 %.1f s %.0f m (mean %.2f m/s2), 140-0 %.1f s %.0f m; emergency 200-0 "
           "%.1f s %.0f m (%.2f), 140-0 %.1f s %.0f m\n", (double)ts, (double)ds, (double)ms, (double)t1, (double)d1,
           (double)te, (double)de, (double)me, (double)t2, (double)d2);
    ck(ts > 56.0f && ts < 63.0f, "T22 Sm3: full service (brake handle 1) 200-0 ~59 s (S2)", ts, 59);
    ck(te > 50.0f && te < ts, "T22 Sm3: emergency 200-0 shorter than full service", te, ts);
    ck(t2 > 35.0f && t2 < 42.0f && t1 > t2 && t1 < 45.0f, "T22 Sm3: 140-0 ~39 s (S2)", t1, t2);
    stop_from(&x_sm3x2, 0, 200.0f, &t1, &d1, &m1);
    ck(t1 > ts - 2.0f && t1 < ts + 2.0f, "T22 Sm3 x2: same full-service stop as one unit", t1, ts);
}

/* ---- 3. dual control ---------------------------------------------------------------------------------------- */
static void t22_dual(void)
{
    XRun r;
    float v1, a_b, te_b, bd, bc;
    int k, held, moved;
    xopen(&r, 0, &x_sm3, 500000, 0.0f);
    xstep(&r, 60);
    held = r.st->holding;
    bc = r.st->bc_avg_bar;
    ck(held && bc > 0.5f, "T22 dual: holding brake at a standstill, handles at 0", held, bc);
    r.c.lever = 0.25f;                                     /* 2 notches of 8 */
    xstep(&r, 60 * 5);
    moved = r.st->speed_kmh > 1.0f && !r.st->holding;
    ck(moved && r.st->te_kn > 30.0f && r.st->te_kn < 60.0f, "T22 dual: traction notch 2/8 = 25 % of TE releases the holding brake",
       r.st->te_kn, r.st->speed_kmh);
    r.c.lever = 1.0f;
    xstep(&r, 60 * 30);
    v1 = r.st->speed_kmh;
    r.c.brake_handle = 4.0f / 7.0f;                        /* brake step 4 of 7, traction handle left up */
    xstep(&r, 60 * 3);
    te_b = r.st->te_kn;
    a_b = r.st->accel_ms2;
    bd = r.st->brake_demand;
    ck(te_b < 1.0f && a_b < -0.4f && bd > 0.56f && bd < 0.58f && r.st->brake_handle > 0.56f,
       "T22 dual: the brake handle cuts traction and brakes (demand 4/7)", te_b, a_b);
    ck(r.st->bp_bar > 4.95f, "T22 dual: service braking leaves the brake pipe charged (EP)", r.st->bp_bar, 5.0);
    r.c.brake_handle = 0.0f;
    xstep(&r, 60 * 3);
    ck(r.st->te_kn > 100.0f && r.st->brake_demand == 0.0f, "T22 dual: brake released, traction handle still up -> traction",
       r.st->te_kn, v1);
    r.c.lever = -1.0f;                                     /* negative traction handle = 0 (not a brake) */
    xstep(&r, 60 * 3);
    ck(r.st->te_kn == 0.0f && r.st->brake_demand == 0.0f && r.st->eb_kn == 0.0f, "T22 dual: lever < 0 is not a brake demand",
       r.st->te_kn, r.st->brake_demand);
    r.c.lever = 0.0f;
    r.c.brake_valve = RT_BV_EMERGENCY;                     /* Backspace */
    for (k = 0; k < 60 * 120 && r.st->v_ms != 0.0f; k++) xstep(&r, 1);
    ck(r.ev[RT_EV_EMERGENCY] >= 1 && r.st->v_ms == 0.0f, "T22 dual: emergency through the brake valve", r.ev[RT_EV_EMERGENCY], 0);
    /* ATP service demand = full service */
    xopen(&r, 0, &x_sm3, 500000, 150.0f);
    sim_set_demand(r.sim, RT_DSRC_ATP, RT_DEM_SERVICE);
    xstep(&r, 60 * 3);
    ck(r.st->brake_demand == 1.0f && r.st->accel_ms2 < -0.8f, "T22 dual: ATP service demand = full service", r.st->brake_demand,
       r.st->accel_ms2);
}

/* ---- 4. tilting in the sim: limits, KR%, tilt failure, display -------------------------------------------- */
static void t22_tilt_sim(void)
{
    XRun r;
    RtJkvTrainData td;
    int k, lvl_max = 0, l_on, l_off, jk;
    float tilt_max = 0.0f, tilt_min = 0.0f, perm;
    build_curve_path();
    /* Sm5 (not tilting) on the same path: conventional limits */
    xopen(&r, &c_path, &x_sm5, 15500000, 120.0f);
    ck(r.st->limit_kmh == 140 && !r.st->tilt_train && !r.st->tilt_on && sim_path(r.sim) == &c_path,
       "T22: a non-tilting train keeps the conventional limits and the host's path", r.st->limit_kmh, 140);
    /* Sm3 in the R 900 curve at 165 km/h */
    xopen(&r, &c_path, &x_sm3, 15500000, 165.0f);
    sim_jkv_get_train_data(r.sim, &td);
    ck(td.kr_pct == 50 && td.jl == RT_JKV_JL_FIXED && td.snj_kmh == 220, "T22 JKV: tilting fixed unit: KR% 50, SNJ 220",
       td.kr_pct, td.snj_kmh);
    ck(r.st->limit_kmh == 175 && r.st->limit_conv_kmh == 140 && r.st->tilt_on && sim_path(r.sim) != &c_path,
       "T22: Sm3 in the R 900 curve: tilting limit 175 (conventional 140)", r.st->limit_kmh, r.st->limit_conv_kmh);
    for (k = 0; k < 60 * 20; k++) {
        xhold(&r, 170.0f);
        xstep(&r, 1);
        if (r.st->jkv_level > lvl_max) lvl_max = r.st->jkv_level;
        if (r.st->tilt_deg < tilt_min) tilt_min = r.st->tilt_deg;
    }
    perm = r.st->jkv_permitted_kmh;
    printf("  T22 Sm3 at 170 km/h in R 900 (140 conventional, 175 tilting): JKV permitted %.0f, level max %d, body tilt "
           "%.2f deg, cant %d mm\n", (double)perm, lvl_max, (double)tilt_min, (int)r.st->cant_mm);
    ck(r.st->jkv_on && perm == 175.0f && lvl_max == RT_JKV_NORMAL, "T22 JKV: supervises the tilting limit (KR% 50, tilt OK)",
       perm, lvl_max);
    ck(tilt_min < -7.0f && tilt_min >= -8.0f && r.st->cant_mm == -150,
       "T22 display: body tilt ~8 deg to the right in a right-hand curve, cant 150 mm", tilt_min, r.st->cant_mm);
    /* KR% 0 entered: conventional limits; back to 50 */
    td.kr_pct = 0;
    sim_jkv_set_train_data(r.sim, &td);
    xstep(&r, 1);
    l_off = r.st->limit_kmh;
    for (k = 0; k < 30; k++) xstep(&r, 1);
    printf("  T22 KR%% 0 entered at %.0f km/h in the R 900 curve: limit %d, JKV level %d (%s)\n", (double)r.st->speed_kmh,
           l_off, r.st->jkv_level, r.st->jkv_level == RT_JKV_EMERGENCY ? "emergency: 170 > 140 + 15" : "-");
    ck(l_off == 140 && !r.st->tilt_on && r.last_tilt_arg == 0 && r.st->jkv_permitted_kmh == 140.0f,
       "T22 JKV: KR% 0 -> conventional limit and supervision (RT_EV_TILT 0)", l_off, r.st->jkv_permitted_kmh);
    td.kr_pct = 50;
    sim_jkv_set_train_data(r.sim, &td);
    xstep(&r, 1);
    l_on = r.st->limit_kmh;
    ck(l_on == 175 && r.st->tilt_on && r.last_tilt_arg == 1, "T22 JKV: KR% 50 again -> tilting limit", l_on, r.last_tilt_arg);
    /* tilt failure at 170 km/h: the conventional 140 applies at once, the JKV brakes (fresh run: the KR% 0 above
       at 170 km/h has already given a JKV emergency) */
    xopen(&r, &c_path, &x_sm3, 15500000, 165.0f);
    for (k = 0; k < 60 * 3; k++) { xhold(&r, 170.0f); xstep(&r, 1); }
    r.ev[RT_EV_JKV_INTERVENTION] = 0; r.ev[RT_EV_JKV_EMERGENCY] = 0;
    sim_set_tilt(r.sim, 0);
    jk = 0;
    for (k = 0; k < 60 * 10; k++) {
        r.c.lever = 0.0f; r.c.brake_handle = 0.0f;
        xstep(&r, 1);
        if (r.st->jkv_level >= RT_JKV_SERVICE) jk = 1;
    }
    printf("  T22 tilt failure at 170 km/h: limit %d, JKV intervention %d / emergency %d, speed after 10 s %.0f km/h, body "
           "tilt %.2f deg\n", (int)r.st->limit_kmh, (int)r.ev[RT_EV_JKV_INTERVENTION], (int)r.ev[RT_EV_JKV_EMERGENCY],
           (double)r.st->speed_kmh, (double)r.st->tilt_deg);
    ck(r.st->limit_kmh == 140 && !r.st->tilt_ok && !r.st->tilt_on && r.last_tilt_arg == 0 && jk &&
       r.ev[RT_EV_JKV_INTERVENTION] + r.ev[RT_EV_JKV_EMERGENCY] >= 1,
       "T22 tilt failure: conventional limit at once, the JKV intervenes", r.st->limit_kmh, jk);
    ck(r.st->tilt_deg == 0.0f, "T22 tilt failure: the body no longer tilts", r.st->tilt_deg, 0);
    sim_set_tilt(r.sim, 1);
    xstep(&r, 1);
    ck(r.st->tilt_on && r.st->limit_kmh == 175, "T22 tilt back: tilting limit", r.st->limit_kmh, 175);
    /* body tilt: none on straights, none below 70 km/h */
    xopen(&r, &c_path, &x_sm3, 7500000, 195.0f);
    for (k = 0; k < 60 * 5; k++) { xhold(&r, 195.0f); xstep(&r, 1); if (r.st->tilt_deg > tilt_max) tilt_max = r.st->tilt_deg; }
    ck(r.st->limit_kmh == 200 && tilt_max > 6.0f && r.st->cant_mm == 150, "T22: R 1200 (160 / 200): left tilt at 195 km/h",
       tilt_max, r.st->cant_mm);
    xopen(&r, &c_path, &x_sm3, 36500000, 60.0f);
    for (k = 0; k < 60 * 3; k++) { xhold(&r, 60.0f); xstep(&r, 1); }
    ck(r.st->tilt_deg == 0.0f && r.st->cant_mm > 0, "T22: no tilt below 70 km/h", r.st->tilt_deg, r.st->cant_mm);
    xopen(&r, &c_path, &x_sm3, 12000000, 200.0f);
    for (k = 0; k < 60 * 3; k++) { xhold(&r, 200.0f); xstep(&r, 1); }
    ck(r.st->tilt_deg == 0.0f && r.st->cant_mm == 0, "T22: no tilt on a straight", r.st->tilt_deg, r.st->cant_mm);
}

/* ---- 5. autopilot at the tilting limits (free run, no service) ---------------------------------------------- */
static void t22_autopilot(void)
{
    static RtAutopilot ap;
    XRun r;
    int i, pass, over_steps = 0, bad_out = 0;
    float over = -99.0f, vmax = 0.0f, v_c1 = 0.0f, v_c2 = 0.0f, v_c3 = 0.0f, f;
    build_curve_path();
    for (pass = 0; pass < 2; pass++) {
        xopen(&r, &c_path, &x_sm3, 1000000, 0.0f);
        sim_jkv_set_mode(r.sim, RT_JKV_MODE_HELPFUL);
        if (pass == 1) sim_set_tilt(r.sim, 0);
        rt_autopilot_init(&ap, &c_path, 0, &r.sim->consist);
        over = -99.0f; vmax = 0.0f; v_c1 = 0.0f; v_c2 = 0.0f; v_c3 = 0.0f; over_steps = 0;
        r.ev[RT_EV_JKV_WARNING] = 0; r.ev[RT_EV_JKV_INTERVENTION] = 0;
        for (i = 0; i < 60 * 1200 && r.st->s_front_mm < 39 * KM; i++) {
            rt_autopilot_step(&ap, r.sim, &r.c);
            if (r.c.lever < 0.0f || r.c.brake_handle < 0.0f || (r.c.lever > 0.0f && r.c.brake_handle > 0.0f)) bad_out++;
            xstep(&r, 1);
            f = r.st->speed_kmh - (float)r.st->limit_kmh;
            if (f > over) over = f;
            if (f > 0.0f) over_steps++;
            if (r.st->speed_kmh > vmax) vmax = r.st->speed_kmh;
            if (r.st->s_front_mm > 7 * KM && r.st->s_rear_mm < 8 * KM && r.st->speed_kmh > v_c1) v_c1 = r.st->speed_kmh;
            if (r.st->s_front_mm > 15 * KM && r.st->s_rear_mm < 16 * KM && r.st->speed_kmh > v_c2) v_c2 = r.st->speed_kmh;
            if (r.st->s_front_mm > 18 * KM && r.st->s_rear_mm < 21 * KM && r.st->speed_kmh > v_c3) v_c3 = r.st->speed_kmh;
        }
        printf("  T22 autopilot Sm3 %s: max %.1f km/h, in R 1200 %.1f, in R 900 %.1f, 18-21 km %.1f; max over the limit "
               "%+.1f km/h (%d steps); JKV warnings %d, interventions %d; t %.0f s\n", pass ? "tilt failed" : "tilting",
               (double)vmax, (double)v_c1, (double)v_c2, (double)v_c3, (double)over, over_steps,
               (int)r.ev[RT_EV_JKV_WARNING], (int)r.ev[RT_EV_JKV_INTERVENTION], (double)r.st->t_s);
        ck(bad_out == 0, "T22 autopilot: dual outputs (lever >= 0, brake handle >= 0, not both)", bad_out, pass);
        ck(over < 0.5f && r.ev[RT_EV_JKV_WARNING] == 0 && r.ev[RT_EV_JKV_INTERVENTION] == 0,
           "T22 autopilot: never over the limit, no JKV warnings", over, r.ev[RT_EV_JKV_WARNING]);
        if (pass == 0) {
            ck(v_c1 > 195.0f && v_c2 > 170.0f && v_c3 > 200.0f && vmax > 215.0f && vmax <= 220.0f,
               "T22 autopilot: runs the tilting limits (200 / 175) and 220 km/h on the straights", v_c1, v_c2);
        } else {
            ck(v_c1 < 160.5f && v_c2 < 140.5f && v_c2 > 135.0f, "T22 autopilot: tilt failed -> conventional limits", v_c1, v_c2);
        }
    }
}

/* ---- 6. driving aid for the Sm3 (EP, 220 km/h) ---------------------------------------------------------------- */
static void t22_aid(void)
{
    XRun r;
    RtAid aid;
    float pa, tb, tm;
    int ok;
    build_curve_path();
    xopen(&r, &c_path, &x_sm3, 11000000, 220.0f);
    pa = rt_aid_plan_decel(r.sim);
    tb = rt_aid_build_s(r.sim);
    tm = rt_aid_margin_s(r.sim);
    ok = sim_aid(r.sim, &aid);
    printf("  T22 Sm3 aid: plan decel %.3f m/s2, build-up %.1f s, margin %.1f s; at 11 km, 220 km/h: next %d km/h in %d m, "
           "brake in %d m\n", (double)pa, (double)tb, (double)tm, (int)aid.next_kmh, (int)(aid.next_dist_mm / 1000),
           (int)(aid.brake_in_mm / 1000));
    ck(pa > 0.70f && pa < 0.85f && tb == 1.5f && tm == 3.5f, "T22 aid: Sm3 EP planning 0.7-0.85 m/s2, 1.5 s + 3.5 s", pa, tb);
    /* 220 -> 175 at 14 km (3 km ahead): need = (61.1^2 - 48.6^2) / 2a + 61.1 x 5 */
    ck(ok && aid.next_kmh == 175 && aid.cause == RT_AID_LIMIT && aid.next_dist_mm == 3 * KM,
       "T22 aid: the next restriction is the tilting limit (175, not the conventional 140)", aid.next_kmh, aid.next_dist_mm);
    ck(aid.brake_in_mm > 1500000 && aid.brake_in_mm < 2300000, "T22 aid: brake point for 220 -> 175 at 0.76 m/s2 + 5 s",
       aid.brake_in_mm, 0);
}

/* ---- 7. the real Pendolino services (T21) when present ----------------------------------------------------- */
static RtPath     w_path;
static RtService  w_svc;
static RtConsistDef w_cons;
static u8 w_path_mem[3u * 1024u * 1024u], w_svc_mem[512u * 1024u];

static int load_service(const char *id)
{
    RtArena pa, sa;
    char p[600], names[RT_MAX_VEH][RT_NAME_LEN];
    u32 len;
    char *data;
    int err, n, i;
    float vmax = 0.0f;
    pa.base = w_path_mem; pa.size = sizeof(w_path_mem); pa.used = 0;
    sa.base = w_svc_mem; sa.size = sizeof(w_svc_mem); sa.used = 0;
    sprintf(p, "%s/../services/%s.svc", x_stock, id);
    data = read_all(p, &len);
    if (!data) return 0;
    err = rt_svc_load(data, len, &sa, &w_svc);
    free(data);
    if (err != RT_LOAD_OK) return 0;
    sprintf(p, "%s/../services/%s", x_stock, w_svc.path);
    data = read_all(p, &len);
    if (!data) return 0;
    err = rt_path_load(data, len, &pa, &w_path);
    free(data);
    if (err != RT_LOAD_OK) return 0;
    memset(&w_cons, 0, sizeof(w_cons));
    n = rt_composition_parse(w_svc.composition, w_svc.lead, names, RT_MAX_VEH, &vmax);
    if (n <= 0) return 0;
    w_cons.speed_class = RT_SPD_LOCO;
    w_cons.load = 0.4f;
    w_cons.n = n;
    for (i = 0; i < n; i++) {
        if (!load_vehicle(names[i], &w_cons.veh[i])) return 0;
        strcpy(w_cons.file[i], names[i]);
    }
    rt_consist_cap_vmax(&w_cons, vmax);
    rt_consist_set_class(&w_cons);
    return 1;
}

static void t22_real(void)
{
    static const char *ids[4] = { "s9_20261124", "s64_20261124", "s72_20261124", "s115_20261124" };
    static RtAutopilot ap;
    static u8 mem[6u * 1024u * 1024u];
    RtArena a;
    RtSim *sim;
    RtControls c;
    RtSimOptions o;
    RtSpeedSeg *ts;
    const RtSimState *st;
    const RtScoreState *sc;
    RtEvent ev[32];
    int s, i, m, j, raised, jw, ji, over_steps, nb, armed, worst;
    float over, vmax, prev_acc;
    double sum;
    RtAid aid;
    for (s = 0; s < 4; s++) {
        if (!load_service(ids[s])) { printf("  T22 %s: not present, skipped\n", ids[s]); continue; }
        a.base = mem; a.size = sizeof(mem); a.used = 0;
        sim_default_options(&o);
        o.start_front_mm = w_svc.start_s;
        sim = sim_create(&a, &w_path, &w_cons, &o);
        if (!sim) { ck(0, "T22 real: sim_create", s, 0); continue; }
        sim_set_service(sim, &w_svc);
        rt_controls_default(&c);
        st = sim_state(sim);
        raised = sim->tilt_raised;
        ts = sim->spd_tilt;
        rt_autopilot_init(&ap, &w_path, &w_svc, &w_cons);
        jw = 0; ji = 0; over = -99.0f; vmax = 0.0f; over_steps = 0; nb = 0; armed = 1; prev_acc = 0.0f; sum = 0.0;
        worst = 0;
        for (i = 0; i < 3 * 3600 * 60 && st->svc_result == RT_SVR_RUNNING; i++) {
            float f;
            rt_autopilot_step(&ap, sim, &c);
            sim_input(sim, &c);
            sim_step(sim, 1);
            /* the aid's brake point when the autopilot starts a stop braking from > 80 km/h (as T19) */
            if (st->svc_phase != RT_SVP_RUN) { armed = 1; prev_acc = 0.0f; }
            else {
                if (armed && st->speed_kmh > 80.0f && st->accel_ms2 <= -0.3f && prev_acc > -0.3f && sim_aid(sim, &aid) &&
                    aid.cause == RT_AID_STOP) {
                    int d = (int)(aid.brake_in_mm / 1000);
                    nb++;
                    sum += (double)d;
                    if ((d < 0 ? -d : d) > (worst < 0 ? -worst : worst)) worst = d;
                    armed = 0;
                }
                prev_acc = st->accel_ms2;
            }
            while ((m = sim_events(sim, ev, 32)) > 0)
                for (j = 0; j < m; j++) {
                    if (ev[j].code == RT_EV_JKV_WARNING) jw++;
                    if (ev[j].code == RT_EV_JKV_INTERVENTION || ev[j].code == RT_EV_JKV_EMERGENCY) ji++;
                }
            f = st->speed_kmh - (float)st->limit_kmh;
            if (f > over) over = f;
            if (f > 0.5f) over_steps++;
            if (st->speed_kmh > vmax) vmax = st->speed_kmh;
        }
        sc = rt_score_state(sim);
        printf("  T22 %s (%s, %s): %d of %u speed segments raised by the tilting rule; autopilot max %.1f km/h, over the "
               "limit max %+.1f (%d steps > 0.5); JKV warnings %d, interventions %d; %s, delay %+.0f s, %d %% %c, "
               "penalties %d\n", ids[s], w_svc.composition, w_svc.stop[0].name, raised, w_path.n_speed, (double)vmax,
               (double)over, over_steps, jw, ji, st->svc_result == RT_SVR_COMPLETE ? "complete" : "NOT complete",
               (double)st->delay_s, rt_score_percent(sim), rt_score_grade(sim), (int)sc->n_pen);
        (void)ts;
        printf("  T22 %s: %d stop brakings from > 80 km/h: aid brake point vs the autopilot's braking start mean %+.0f m,"
               " worst %+d m\n", ids[s], nb, nb ? sum / nb : 0.0, worst);
        ck(nb == 0 || (sum / nb > -150.0 && sum / nb < 100.0 && worst > -300 && worst < 300),
           "T22 real: Sm3 aid brake point near a smooth driver's braking start", nb ? sum / nb : 0.0, worst);
        ck(st->tilt_train && st->tilt_on, "T22 real: the Pendolino service tilts", st->tilt_train, s);
        ck(st->svc_result == RT_SVR_COMPLETE && sc->n_pen == 0 && ji == 0,
           "T22 real: autopilot completes the Pendolino service without penalties or JKV interventions", sc->n_pen, ji);
        ck(over_steps == 0, "T22 real: autopilot never over the limit", over, over_steps);
    }
}

int test_t22_all(const char *stock_dir, int *pass, int *fail)
{
    x_pass = 0; x_fail = 0;
    if (stock_dir) x_stock = stock_dir;
    printf("T22 tests (Sm3 Pendolino, tilting speed class, dual control)\n");
    if (!load_consist_file("sm3x1", &x_sm3) || !load_consist_file("sm3x2", &x_sm3x2) || !load_consist_file("sm5x1", &x_sm5)) {
        ck(0, "T22: stock sm3x1 / sm3x2 / sm5x1", 0, 0);
    } else {
        t22_rule();
        t22_oikorata();
        t22_physics();
        t22_dual();
        t22_tilt_sim();
        t22_autopilot();
        t22_aid();
        t22_real();
    }
    printf("T22: %d passed, %d failed\n\n", x_pass, x_fail);
    *pass += x_pass;
    *fail += x_fail;
    return x_fail;
}
