/* test_t25.cpp - T25 tests (play-test 1.1: "stuck at a stop"): S 9 (Sm3 x2, 320 m) at Tikkurila.
   1. The play-test case: standing 63 m short of the mark (front 15980.0 m, mark 16042.953 m), the whole train on the
      platform -> the stop is made by the door release (no penalty, 0 accuracy points), dwell, ready, the exit signal
      clears at the departure time, the service completes.
   2. Stuck-proof: 120 m short with the rear off the platform -> the release is refused (RT_DREF_PLACE, "drive 120 m
      forward"), no penalty, the doors stay shut; CLOSE, drive on, stop at the mark -> the stop is made.
   3. Overrun 3.5 m past the platform end -> refused ("drive 6 m back"); reverse to the mark; a wrong-side release there
      opens the doors (penalty), CLOSE, release the right side -> the stop is made.
   Called from test_main.cpp: test_t25_all(stock_dir, &pass, &fail). Builds with Mac clang and VC6; the test driver
   follows the float rules (its controls feed the sim). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../rt_sim_int.h"
#include "../rt_pathload.h"
#include "../rt_math.h"
#include "../rt_autopilot.h"

static int y_pass, y_fail;
static const char *y_stock = "../data/stock";
static u8 y_mem[6u * 1024u * 1024u];

static void ck(int ok, const char *what, double a, double b)
{
    if (ok) { y_pass++; return; }
    y_fail++;
    printf("FAIL (T25): %s [%g, %g]\n", what, a, b);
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
    sprintf(p, "%s/%s.txt", y_stock, name);
    t = read_all(p, &len);
    if (!t) return 0;
    ok = rt_vehicle_parse(t, len, v);
    free(t);
    return ok;
}

static RtPath     y_path;
static RtService  y_svc;
static RtConsistDef y_cons;
static u8 y_path_mem[3u * 1024u * 1024u], y_svc_mem[512u * 1024u];

static int load_service(const char *id)
{
    RtArena pa, sa;
    char p[600], names[RT_MAX_VEH][RT_NAME_LEN];
    u32 len;
    char *data;
    int err, n, i;
    float vmax = 0.0f;
    pa.base = y_path_mem; pa.size = sizeof(y_path_mem); pa.used = 0;
    sa.base = y_svc_mem; sa.size = sizeof(y_svc_mem); sa.used = 0;
    sprintf(p, "%s/../services/%s.svc", y_stock, id);
    data = read_all(p, &len);
    if (!data) return 0;
    err = rt_svc_load(data, len, &sa, &y_svc);
    free(data);
    if (err != RT_LOAD_OK) return 0;
    sprintf(p, "%s/../services/%s", y_stock, y_svc.path);
    data = read_all(p, &len);
    if (!data) return 0;
    err = rt_path_load(data, len, &pa, &y_path);
    free(data);
    if (err != RT_LOAD_OK) return 0;
    memset(&y_cons, 0, sizeof(y_cons));
    n = rt_composition_parse(y_svc.composition, y_svc.lead, names, RT_MAX_VEH, &vmax);
    if (n <= 0) return 0;
    y_cons.speed_class = RT_SPD_LOCO;
    y_cons.load = 0.4f;
    y_cons.n = n;
    for (i = 0; i < n; i++) {
        if (!load_vehicle(names[i], &y_cons.veh[i])) return 0;
        strcpy(y_cons.file[i], names[i]);
    }
    rt_consist_cap_vmax(&y_cons, vmax);
    rt_consist_set_class(&y_cons);
    return 1;
}

/* one run: the sim, the autopilot, event counters */
typedef struct YRun {
    RtSim *sim;
    RtControls c;
    const RtSimState *st;
    RtAutopilot ap;
    u32 ev[400];
    int last_refuse;
} YRun;
static YRun y_run;

static void ystep(YRun *r, int n)
{
    RtEvent ev[32];
    int k, m, j;
    for (k = 0; k < n; k++) {
        sim_input(r->sim, &r->c);
        r->c.doors = RT_DOORCMD_NONE;                 /* a key press = one step */
        sim_step(r->sim, 1);
        while ((m = sim_events(r->sim, ev, 32)) > 0)
            for (j = 0; j < m; j++) {
                if (ev[j].code < 400) r->ev[ev[j].code]++;
                if (ev[j].code == RT_EV_SVC_DOORS_REFUSED) r->last_refuse = ev[j].arg;
            }
    }
}

static int yopen(YRun *r)
{
    RtArena a;
    RtSimOptions o;
    memset(r, 0, sizeof(*r));
    a.base = y_mem; a.size = sizeof(y_mem); a.used = 0;
    sim_default_options(&o);
    o.start_front_mm = y_svc.start_s;
    r->sim = sim_create(&a, &y_path, &y_cons, &o);
    if (!r->sim) return 0;
    sim_set_service(r->sim, &y_svc);
    rt_vigil_enable(r->sim, 0);                       /* the test driver doesn't touch the vigilance key */
    rt_controls_default(&r->c);
    r->st = sim_state(r->sim);
    rt_autopilot_init(&r->ap, &y_path, &y_svc, &y_cons);
    return 1;
}

/* the autopilot drives until the front reaches s_mm (or the stop index changes past k) */
static void ap_until_front(YRun *r, s32 s_mm)
{
    int i;
    for (i = 0; i < 3600 * 60 && r->sim->train.s_front < s_mm && r->st->svc_result == RT_SVR_RUNNING; i++) {
        rt_autopilot_step(&r->ap, r->sim, &r->c);
        ystep(r, 1);
    }
}

/* deterministic square root (as rt_autopilot's ap_sqrt): bit-trick start + Newton steps, one op per statement */
static float y_sqrt(float x)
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

/* test driver (Sm3 dual handles): drive to target_mm (forward or back, the reverser set at a standstill) and stop
   there; speed profile sqrt(2 x 0.4 x d), crawl at most vmax_ms (0 = an approach: brake only, no power). Float rules: one operation per statement. */
static void drive_to(YRun *r, s32 target_mm, float vmax_ms)
{
    int i, dir, stood = 0;
    s32 dmm;
    float v, d, vt, an, h;
    for (i = 0; i < 600 * 60; i++) {
        dmm = target_mm - r->sim->train.s_front;
        dir = dmm >= 0 ? 1 : -1;
        v = r->sim->train.v;
        if (v < 0.0f) v = -v;
        d = (float)(dmm < 0 ? -dmm : dmm);
        d = d * 0.001f;
        r->c.lever = 0.0f;
        r->c.brake_handle = 0.0f;
        if (v == 0.0f && d < 0.3f) {                  /* there: hold */
            r->c.brake_handle = 1.0f;
            stood++;
            if (stood > 60) break;
            ystep(r, 1);
            continue;
        }
        stood = 0;
        if (v == 0.0f && r->c.reverser != dir) {      /* reverser at a standstill */
            r->c.reverser = dir;
            ystep(r, 2);
            continue;
        }
        vt = d * 0.8f;                                /* v_target = sqrt(2 a d), a = 0.4 m/s2 */
        vt = y_sqrt(vt);
        if (vt > vmax_ms && vmax_ms > 0.0f) vt = vmax_ms;
        if (d < 0.3f) vt = 0.0f;
        if (v < vt) {
            h = vt - v;
            if (h > 0.3f && v < vmax_ms) r->c.lever = 0.25f;   /* power (not on the approach: vmax 0) */
        } else {
            an = v * v;                               /* a_need = v^2 / 2d -> handle (full service 0.93 m/s2) */
            h = d + d;
            if (h < 0.2f) h = 0.2f;
            an = an / h;
            h = an / 0.93f;
            h = h + 0.05f;
            if (v < 0.3f && d < 1.0f) h = 1.0f;
            if (h > 1.0f) h = 1.0f;
            r->c.brake_handle = h;
        }
        an = r->st->jkv_permitted_kmh - 5.0f;          /* keep under the JKV and the limit */
        h = (float)r->st->limit_kmh;
        h = h - 2.0f;
        if (an > h) an = h;
        if (r->st->speed_kmh > an) { r->c.lever = 0.0f; if (r->c.brake_handle < 0.6f) r->c.brake_handle = 0.6f; }
        ystep(r, 1);
    }
    r->c.lever = 0.0f;
    r->c.brake_handle = 1.0f;
    r->c.reverser = RT_REV_F;
}

static int stop_index(const char *code)
{
    int k;
    for (k = 0; k < (int)y_svc.n_stop; k++) if (strcmp(y_svc.stop[k].code, code) == 0) return k;
    return -1;
}

/* the autopilot finishes the service from here */
static void ap_finish(YRun *r)
{
    int i;
    rt_autopilot_init(&r->ap, &y_path, &y_svc, &y_cons);
    for (i = 0; i < 3 * 3600 * 60 && r->st->svc_result == RT_SVR_RUNNING; i++) {
        rt_autopilot_step(&r->ap, r->sim, &r->c);
        ystep(r, 1);
    }
}

static void print_pens(const RtSim *sim)
{
    const RtScoreState *sc = rt_score_state(sim);
    char t[200];
    int i;
    for (i = 0; i < (int)sc->n_pen && i < RT_SCORE_MAX_PEN; i++) {
        rt_penalty_text(sim, &sc->pen[i], t, (int)sizeof(t));
        printf("    penalty -%d: %s\n", (int)sc->pen[i].points, t);
    }
}

static void t25_short(int k)
{
    YRun *r = &y_run;
    const RtScoreState *sc;
    const RtServiceState *sv;
    s32 mk, dep, drive = 0;
    int i, mis, sig_ok = -1, ready = 0, n_pen;
    char clk[16];
    if (!yopen(r)) { ck(0, "T25: sim", 0, 0); return; }
    sc = rt_score_state(r->sim);
    sv = rt_service_state(r->sim);
    mk = rt_service_stop_s(r->sim, k);
    dep = y_svc.stop[k].dep;
    ap_until_front(r, 15980000 - 300000);
    ck(r->st->next_stop_idx == k, "T25: approaching Tikkurila", r->st->next_stop_idx, k);
    drive_to(r, 15980000, 0.0f);
    mis = rt_service_misplaced(r->sim, &drive);
    printf("  T25 S 9 Tikkurila short: front %.3f m, mark %.3f m (%.1f m short), platform %.3f..%.3f, phase %d, "
           "misplaced %d\n", (double)r->sim->train.s_front * 0.001, (double)mk * 0.001,
           (double)(mk - r->sim->train.s_front) * 0.001, (double)y_svc.stop[k].plat_s0 * 0.001,
           (double)y_svc.stop[k].plat_s1 * 0.001, (int)r->st->svc_phase, mis);
    ck(r->sim->train.v == 0.0f && r->sim->train.s_front > 15978000 && r->sim->train.s_front < 15982000,
       "T25: standing at 15980 m (63 m short of the mark)", (double)r->sim->train.s_front, 15980000);
    ck(r->st->svc_phase == RT_SVP_STOPPED && !mis,
       "T25: 63 m short, the whole train on the platform: arrived (was: no arrival, stuck)", r->st->svc_phase, mis);
    n_pen = (int)sc->n_pen;
    print_pens(r->sim);
    r->c.doors = RT_DOORCMD_RIGHT;
    ystep(r, 1);
    ck(r->st->svc_phase == RT_SVP_DWELL && r->ev[RT_EV_SVC_STOP_MADE] >= 2 && sc->stop[k].scored,
       "T25: door release makes the stop", r->st->svc_phase, sc->stop[k].scored);
    ck((int)sc->n_pen == n_pen && n_pen == 0, "T25: no penalty (was -60 'released before stopping at the stop mark')",
       sc->n_pen, n_pen);
    ck(sc->stop[k].err_mm < -62000 && sc->stop[k].err_mm > -64500 && sc->stop[k].pts_acc == 0,
       "T25: scored 63 m short: 0 accuracy points", (double)sc->stop[k].err_mm, sc->stop[k].pts_acc);
    for (i = 0; i < 600 * 60 && (s32)r->sim->clock_s < dep + 2; i++) {
        ystep(r, 1);
        if (r->st->svc_phase == RT_SVP_READY && r->sim->depart_request) ready = 1;
        if ((s32)r->sim->clock_s == dep && sig_ok < 0) sig_ok = r->st->sig_next_aspect != RT_ASPECT_SEIS;
    }
    rt_fmt_clock(clk, (int)sizeof(clk), (s32)r->sim->clock_s);
    printf("  T25 S 9 Tikkurila short: ready %d, exit signal at %d m %s at the departure time (%s now), doors %d\n",
           ready, (int)(r->st->sig_next_dist_mm / 1000), sig_ok > 0 ? "clear" : "RED", clk, (int)r->st->doors);
    ck(ready && r->st->doors == RT_DOORS_CLOSED, "T25: dwell, doors closed, ready, depart_request", ready, r->st->doors);
    ck(sig_ok == 1, "T25: the exit signal clears at the departure time", sig_ok, 1);
    ap_finish(r);
    printf("  T25 S 9 Tikkurila short: service %s, %d points (%d %%, %c), %d penalties, Tikkurila %d points\n",
           r->st->svc_result == RT_SVR_COMPLETE ? "complete" : "NOT complete", (int)rt_score_total(r->sim),
           rt_score_percent(r->sim), rt_score_grade(r->sim), (int)sc->n_pen, (int)sc->stop[k].pts_total);
    ck(r->st->svc_result == RT_SVR_COMPLETE && sc->n_pen == 0, "T25: service completes without penalties",
       r->st->svc_result, sc->n_pen);
    (void)sv;
}

static void t25_stuck(int k)
{
    YRun *r = &y_run;
    const RtScoreState *sc;
    const RtServiceState *sv;
    s32 mk, drive = 0;
    int mis;
    if (!yopen(r)) { ck(0, "T25: sim", 0, 0); return; }
    sc = rt_score_state(r->sim);
    sv = rt_service_state(r->sim);
    mk = rt_service_stop_s(r->sim, k);
    ap_until_front(r, mk - 120000 - 300000);
    drive_to(r, mk - 120000, 0.0f);
    mis = rt_service_misplaced(r->sim, &drive);
    printf("  T25 S 9 Tikkurila 120 m short (rear %.1f m off the platform): phase %d, misplaced %d, drive %+d mm\n",
           (double)(y_svc.stop[k].plat_s0 - (r->sim->train.s_front - r->sim->train.len_mm)) * 0.001,
           (int)r->st->svc_phase, mis, (int)drive);
    ck(r->st->svc_phase == RT_SVP_RUN && mis && drive > 119000 && drive < 121500,
       "T25: 120 m short, rear off the platform: not arrived, misplaced, drive +120 m", (double)drive, mis);
    r->c.doors = RT_DOORCMD_RIGHT;
    ystep(r, 1);
    ck(r->last_refuse == RT_DREF_PLACE && r->st->doors == RT_DOORS_CLOSED && sc->n_pen == 0 &&
       sv->place_mm == drive, "T25: release refused (RT_DREF_PLACE), doors shut, no penalty, place_mm",
       r->last_refuse, (double)sv->place_mm);
    r->c.doors = RT_DOORCMD_LEFT;                      /* the wrong side too: refused, no penalty */
    ystep(r, 1);
    ck(r->last_refuse == RT_DREF_PLACE && r->st->doors == RT_DOORS_CLOSED && sc->n_pen == 0,
       "T25: wrong-side release there: refused too", r->last_refuse, sc->n_pen);
    r->c.doors = RT_DOORCMD_CLOSE;
    ystep(r, 60);
    drive_to(r, mk - 500, 8.0f);
    ck(r->st->svc_phase == RT_SVP_STOPPED && !rt_service_misplaced(r->sim, 0), "T25: drove on to the mark: arrived",
       r->st->svc_phase, (double)(mk - r->sim->train.s_front));
    r->c.doors = RT_DOORCMD_RIGHT;
    ystep(r, 1);
    ck(r->st->svc_phase == RT_SVP_DWELL && sc->stop[k].scored && sc->stop[k].pts_acc >= 100 && sc->n_pen == 0,
       "T25: the stop is made at the mark (accuracy points, no penalty)", sc->stop[k].pts_acc, sc->n_pen);
    ap_finish(r);
    ck(r->st->svc_result == RT_SVR_COMPLETE && sc->n_pen == 0, "T25: stuck-proof run completes",
       r->st->svc_result, sc->n_pen);
}

static void t25_overrun(int k)
{
    YRun *r = &y_run;
    const RtScoreState *sc;
    const RtServiceState *sv;
    s32 mk, drive = 0, p1;
    int mis, n_pen, i;
    if (!yopen(r)) { ck(0, "T25: sim", 0, 0); return; }
    sc = rt_score_state(r->sim);
    sv = rt_service_state(r->sim);
    mk = rt_service_stop_s(r->sim, k);
    p1 = y_svc.stop[k].plat_s1;
    ap_until_front(r, mk - 300000);
    drive_to(r, p1 + 3500, 0.0f);
    mis = rt_service_misplaced(r->sim, &drive);
    printf("  T25 S 9 Tikkurila overrun: front %.1f m past the platform end, phase %d, misplaced %d, drive %+.1f m, "
           "exit signal %d m ahead\n", (double)(r->sim->train.s_front - p1) * 0.001, (int)r->st->svc_phase, mis,
           (double)drive * 0.001, (int)(r->st->sig_next_dist_mm / 1000));
    ck(r->st->svc_phase == RT_SVP_RUN && mis && drive < -4000 && drive > -8000 && !sc->stop[k].missed,
       "T25: 3.5 m past the platform end: misplaced, drive back ~6 m", (double)drive, mis);
    r->c.doors = RT_DOORCMD_RIGHT;
    ystep(r, 1);
    ck(r->last_refuse == RT_DREF_PLACE && r->st->doors == RT_DOORS_CLOSED && sc->n_pen == 0,
       "T25: overrun: release refused, no penalty", r->last_refuse, sc->n_pen);
    drive_to(r, mk, 2.0f);                              /* reverse to the mark */
    ck(r->st->svc_phase == RT_SVP_STOPPED, "T25: backed to the mark: arrived", r->st->svc_phase,
       (double)(mk - r->sim->train.s_front));
    n_pen = (int)sc->n_pen;
    r->c.doors = RT_DOORCMD_LEFT;                       /* wrong side: doors open, penalty */
    ystep(r, 1);
    ck(r->st->doors != RT_DOORS_CLOSED && (int)sc->n_pen == n_pen + 1 && r->st->svc_phase == RT_SVP_STOPPED,
       "T25: wrong side: doors open, penalty, stop not made", r->st->doors, sc->n_pen);
    r->c.doors = RT_DOORCMD_RIGHT;
    ystep(r, 1);
    ck(r->last_refuse == RT_DREF_BUSY, "T25: the right side while open: busy", r->last_refuse, RT_DREF_BUSY);
    r->c.doors = RT_DOORCMD_CLOSE;
    ystep(r, 1);
    for (i = 0; i < 20 * 60 && r->st->doors != RT_DOORS_CLOSED; i++) ystep(r, 1);
    r->c.doors = RT_DOORCMD_RIGHT;
    ystep(r, 1);
    ck(r->st->svc_phase == RT_SVP_DWELL && sc->stop[k].scored, "T25: close, release the right side: the stop is made",
       r->st->svc_phase, sc->stop[k].scored);
    ap_finish(r);
    ck(r->st->svc_result == RT_SVR_COMPLETE, "T25: overrun run completes", r->st->svc_result, sc->n_pen);
    (void)sv;
}

int test_t25_all(const char *stock_dir, int *pass, int *fail)
{
    int k;
    y_pass = 0; y_fail = 0;
    if (stock_dir) y_stock = stock_dir;
    printf("\nT25 tests (stuck at a stop: stop short / misplaced / overrun, S 9 Tikkurila):\n");
    if (!load_service("s9_20261124")) printf("  T25: s9 not present, skipped\n");
    else if ((k = stop_index("TKL")) < 0) ck(0, "T25: s9 has TKL", 0, 0);
    else {
        t25_short(k);
        t25_stuck(k);
        t25_overrun(k);
    }
    printf("T25: %d passed, %d failed\n", y_pass, y_fail);
    *pass += y_pass;
    *fail += y_fail;
    return y_fail;
}
