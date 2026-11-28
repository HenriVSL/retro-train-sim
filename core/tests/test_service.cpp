/* test_service.cpp - T4 tests: composition -> consist, vigilance timing, service stops/doors/dwell with the
   autopilot on a synthetic line, door/departure penalties, overspeed grading, report card, determinism.
   Called from test_main.cpp: test_service_all(stock_dir, &pass, &fail). Builds with Mac clang and VC6. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../rt_sim_int.h"
#include "../rt_autopilot.h"
#include "../rt_math.h"
#include "test_paths.h"

static int v_pass, v_fail;
static const char *v_stock = "../data/stock";
static u8 v_mem[4u * 1024u * 1024u];
static RtConsistDef v_ic;

static void ok(int cond, const char *what, double a, double b)
{
    if (cond) { v_pass++; return; }
    v_fail++;
    printf("FAIL (service): %s [%g, %g]\n", what, a, b);
}

static char *slurp(const char *path, u32 *len)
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

/* consist from a composition line, like simcli -svc */
static int build_consist(const char *comp, const char *lead, RtConsistDef *c)
{
    char names[RT_MAX_VEH][RT_NAME_LEN], p[512];
    float vmax = 0.0f;
    int n, i;
    u32 len;
    char *t;
    n = rt_composition_parse(comp, lead, names, RT_MAX_VEH, &vmax);
    if (n <= 0) return 0;
    memset(c, 0, sizeof(*c));
    c->speed_class = RT_SPD_LOCO;
    c->load = 0.4f;
    c->n = n;
    for (i = 0; i < n; i++) {
        strcpy(c->file[i], names[i]);
        sprintf(p, "%s/%s.txt", v_stock, names[i]);
        t = slurp(p, &len);
        if (!t) return 0;
        if (!rt_vehicle_parse(t, len, &c->veh[i])) { free(t); return 0; }
        ok(c->veh[i].unknown_keys == 0, "stock file without unknown keys", (double)i, (double)c->veh[i].unknown_keys);
        free(t);
    }
    rt_consist_cap_vmax(c, vmax);
    return 1;
}

static void test_composition(void)
{
    char names[RT_MAX_VEH][RT_NAME_LEN];
    float vmax = 0.0f;
    int n;
    const char *svc = "RATA-SVC 1\nid x\nlead Edo   # cab car first\npath x.rrp\n"
                      "stop AAA 0 0 0 0 - - - 10:00:00 C Aaa\nstop BBB 9000 9000 0 0 - - 10:05:00 - C Bbb\n";
    static u8 svc_mem[4096];
    RtArena sa;
    RtService sv;
    int err;
    n = rt_composition_parse("Sr2 + Ed Eds ERd CEd Edo (5 coaches, max 160 km/h)", "Sr2", names, RT_MAX_VEH, &vmax);
    ok(n == 6 && !strcmp(names[0], "sr2") && !strcmp(names[1], "ed") && !strcmp(names[5], "edo"),
       "composition, loco leading", (double)n, 0);
    ok(vmax == 160.0f, "composition max speed", (double)vmax, 160);
    n = rt_composition_parse("Sr2 + Edo CEd ERd Edfs Ed Ed (6 coaches, max 160 km/h)", "Edo", names, RT_MAX_VEH, &vmax);
    ok(n == 7 && !strcmp(names[0], "edo") && !strcmp(names[1], "ced") && !strcmp(names[6], "sr2"),
       "composition, push-pull: Edo in front, loco at the rear", (double)n, 0);
    n = rt_composition_parse("Sr2 + Ed Ed Edo", "Edo", names, RT_MAX_VEH, &vmax);
    ok(n == 4 && !strcmp(names[0], "edo") && !strcmp(names[2], "ed") && !strcmp(names[3], "sr2") && vmax == 0.0f,
       "composition, lead = last wagon: wagons reversed", (double)n, (double)vmax);
    ok(!strcmp(rt_stock_fallback("sr3"), "sr2") && !strcmp(rt_stock_fallback("ex"), "ed"), "stock fallback", 0, 0);
    sa.base = svc_mem; sa.size = sizeof(svc_mem); sa.used = 0;
    err = rt_svc_load(svc, (u32)strlen(svc), &sa, &sv);
    ok(err == 0 && !strcmp(sv.lead, "Edo"), "svc lead keyword (RtService.lead)", (double)err, 0);
    {
        RtConsistDef c;
        ok(build_consist("Sr2 + Edo CEd ERd Edfs Ed Ed (6 coaches, max 160 km/h)", "Edo", &c), "push-pull consist loads", 0, 0);
        ok(rt_consist_vmax_kmh(&c) == 160.0f, "consist vmax capped by the composition", (double)rt_consist_vmax_kmh(&c), 160);
        ok(c.veh[0].type == RT_VEH_COACH && c.veh[6].te_start_kn > 0.0f, "push-pull order", 0, 0);
    }
}

/* ---- a synthetic service on test:level ---- */
static RtSvcStop v_stops[4];
static RtService v_svc;

static void make_service(void)
{
    memset(v_stops, 0, sizeof(v_stops));
    memset(&v_svc, 0, sizeof(v_svc));
    strcpy(v_stops[0].code, "AAA"); strcpy(v_stops[0].name, "Aaa");
    v_stops[0].s_ref = 900000; v_stops[0].s_stop = 1000000; v_stops[0].plat_s0 = 700000; v_stops[0].plat_s1 = 1100000;
    v_stops[0].arr = -1; v_stops[0].dep = 36000; v_stops[0].kind = RT_STOP_COMMERCIAL; v_stops[0].side = RT_SIDE_LEFT;
    strcpy(v_stops[1].code, "PPP"); strcpy(v_stops[1].name, "Ppp");
    v_stops[1].s_ref = 4000000; v_stops[1].s_stop = 4000000; v_stops[1].arr = 36150; v_stops[1].dep = 36150;
    v_stops[1].kind = RT_STOP_PASS;
    strcpy(v_stops[2].code, "BBB"); strcpy(v_stops[2].name, "Bbb");
    v_stops[2].s_ref = 7900000; v_stops[2].s_stop = 8000000; v_stops[2].plat_s0 = 7700000; v_stops[2].plat_s1 = 8100000;
    v_stops[2].arr = 36420; v_stops[2].dep = 36480; v_stops[2].kind = RT_STOP_COMMERCIAL; v_stops[2].side = RT_SIDE_LEFT;
    strcpy(v_stops[3].code, "CCC"); strcpy(v_stops[3].name, "Ccc");
    v_stops[3].s_ref = 14900000; v_stops[3].s_stop = 15000000; v_stops[3].plat_s0 = 14700000; v_stops[3].plat_s1 = 15100000;
    v_stops[3].arr = 36900; v_stops[3].dep = -1; v_stops[3].kind = RT_STOP_COMMERCIAL; v_stops[3].side = RT_SIDE_RIGHT;
    strcpy(v_svc.id, "test"); strcpy(v_svc.train, "1"); strcpy(v_svc.kind, "IC"); strcpy(v_svc.date, "2026-11-25");
    strcpy(v_svc.path, "test:level");
    v_svc.start_s = 1000000; v_svc.start_time = 36000; v_svc.end_s = 15000000;
    v_svc.n_stop = 4; v_svc.stop = v_stops;
}

typedef struct VRun {
    RtArena arena;
    RtPath path;
    RtSim *sim;
    RtControls c;
    const RtSimState *st;
    RtAutopilot ap;
    u32 ev[400];
} VRun;

static int vrun_open(VRun *r, const char *path, s32 front_mm, float v0, int service)
{
    RtSimOptions o;
    memset(r, 0, sizeof(*r));
    r->arena.base = v_mem; r->arena.size = sizeof(v_mem);
    if (!rt_test_path(path, &r->arena, &r->path)) return 0;
    sim_default_options(&o);
    o.start_front_mm = front_mm;
    o.start_speed_kmh = v0;
    r->sim = sim_create(&r->arena, &r->path, &v_ic, &o);
    if (!r->sim) return 0;
    if (service) sim_set_service(r->sim, &v_svc);
    rt_controls_default(&r->c);
    r->st = sim_state(r->sim);
    rt_autopilot_init(&r->ap, &r->path, service ? &v_svc : 0, &v_ic);
    return 1;
}

static void vrun_steps(VRun *r, int n, int autopilot)
{
    RtEvent e[32];
    int k, m, j;
    for (k = 0; k < n; k++) {
        if (autopilot) rt_autopilot_step(&r->ap, r->sim, &r->c);
        sim_input(r->sim, &r->c);
        r->c.doors = RT_DOORCMD_NONE;             /* T19: a door command is a one-step key press */
        sim_step(r->sim, 1);
        while ((m = sim_events(r->sim, e, 32)) > 0)
            for (j = 0; j < m; j++) if (e[j].code < 400) r->ev[e[j].code]++;
    }
}

static int has_pen(const RtSim *sim, int code)
{
    const RtScoreState *sc = rt_score_state(sim);
    int i, n = 0;
    for (i = 0; i < sc->n_pen && i < RT_SCORE_MAX_PEN; i++) if (sc->pen[i].code == code) n++;
    return n;
}

static void test_vigilance(void)
{
    VRun r;
    int i;
    vrun_open(&r, "level", 5000000, 100.0f, 0);
    rt_vigil_enable(r.sim, 1);
    r.c.lever = 0.3f;
    vrun_steps(&r, 1, 0);
    vrun_steps(&r, 45 * 60 - 3, 0);
    ok(r.st->vigil_level == RT_VIG_OFF, "vigilance quiet before 45 s", (double)r.st->vigil_level, 0);
    vrun_steps(&r, 4, 0);
    ok(r.st->vigil_level == RT_VIG_LAMP && r.ev[RT_EV_VIGIL_LAMP] == 1, "vigilance lamp at 45 s", (double)r.st->vigil_level, 1);
    vrun_steps(&r, 3 * 60, 0);
    ok(r.st->vigil_level == RT_VIG_BUZZER, "buzzer 3 s after the lamp", (double)r.st->vigil_level, 2);
    vrun_steps(&r, 2 * 60, 0);
    ok(r.st->vigil_level == RT_VIG_BRAKE && r.st->vigil_demand == RT_DEM_EMERGENCY && r.st->emergency,
       "vigilance emergency brake 2 s after the buzzer", (double)r.st->vigil_level, 3);
    ok(has_pen(r.sim, RT_PEN_VIGIL_BRAKE) == 1, "vigilance brake penalised once", (double)has_pen(r.sim, RT_PEN_VIGIL_BRAKE), 1);
    r.c.lever = 0.0f;                                 /* a control action while moving does not release it */
    vrun_steps(&r, 60, 0);
    ok(r.st->vigil_level == RT_VIG_BRAKE, "vigilance brake held while moving", (double)r.st->vigil_level, 3);
    for (i = 0; i < 120 * 60 && r.st->v_ms != 0.0f; i++) vrun_steps(&r, 1, 0);
    ok(r.st->v_ms == 0.0f, "train stopped by the vigilance brake", (double)r.st->speed_kmh, 0);
    r.c.vigilance_ack = 1; vrun_steps(&r, 1, 0); r.c.vigilance_ack = 0; vrun_steps(&r, 1, 0);
    ok(r.st->vigil_level == RT_VIG_OFF && r.st->vigil_demand == RT_DEM_NONE, "released at standstill by the key",
       (double)r.st->vigil_level, 0);

    /* acknowledgement at the lamp */
    vrun_open(&r, "level", 5000000, 100.0f, 0);
    rt_vigil_enable(r.sim, 1);
    r.c.lever = 0.3f;
    vrun_steps(&r, 46 * 60, 0);
    ok(r.st->vigil_level == RT_VIG_LAMP, "lamp lit", (double)r.st->vigil_level, 1);
    r.c.vigilance_ack = 1; vrun_steps(&r, 1, 0); r.c.vigilance_ack = 0;
    ok(r.st->vigil_level == RT_VIG_OFF && r.ev[RT_EV_VIGIL_ACK] == 1, "vigilance key acknowledges", (double)r.st->vigil_level, 0);
    vrun_steps(&r, 40 * 60, 0);
    ok(r.st->vigil_level == RT_VIG_OFF, "timer restarted after the acknowledgement", (double)r.st->vigil_level, 0);
    /* disabled by default (T2 tests and replays) */
    vrun_open(&r, "level", 5000000, 100.0f, 0);
    r.c.lever = 0.3f;
    vrun_steps(&r, 60 * 60, 0);
    ok(r.st->vigil_level == RT_VIG_OFF && r.st->vigil_demand == RT_DEM_NONE, "vigilance off without a service", 0, 0);
}

static u32 autopilot_service_run(int *errs_ok, s32 *pts, char *card, int card_size)
{
    VRun r;
    int i;
    const RtScoreState *sc;
    vrun_open(&r, "level", v_svc.start_s, 0.0f, 1);
    for (i = 0; i < 3600 * 60 && r.st->svc_result == RT_SVR_RUNNING; i++) vrun_steps(&r, 1, 1);
    sc = rt_score_state(r.sim);
    ok(r.st->svc_result == RT_SVR_COMPLETE, "synthetic service completed by the autopilot", (double)r.st->svc_result, 1);
    ok(sc->stop[2].scored == 1 && sc->stop[3].scored == 1, "both stops made", (double)sc->stop[2].scored, (double)sc->stop[3].scored);
    *errs_ok = sc->stop[2].err_mm >= -2000 && sc->stop[2].err_mm <= 2000 && sc->stop[3].err_mm >= -2000 &&
               sc->stop[3].err_mm <= 2000;
    ok(*errs_ok, "stops within +-2 m of the mark", (double)sc->stop[2].err_mm, (double)sc->stop[3].err_mm);
    ok(sc->n_pen == 0, "clean autopilot run: no penalties", (double)sc->n_pen, 0);
    ok(r.ev[RT_EV_SVC_DOORS_OPEN] == 2 && r.ev[RT_EV_SVC_DOORS_CLOSING] == 1 && r.ev[RT_EV_SVC_DEPART_READY] == 1,
       "door cycle events", (double)r.ev[RT_EV_SVC_DOORS_OPEN], (double)r.ev[RT_EV_SVC_DOORS_CLOSING]);
    ok(sc->stop[2].dep_clock >= v_stops[2].dep, "did not leave before the departure time", (double)sc->stop[2].dep_clock,
       (double)v_stops[2].dep);
    ok(sc->n_pass == 1, "timing point passed", (double)sc->n_pass, 1);
    ok(r.st->clock_s >= 36000u + 900u - 60u, "clock advanced from the start time", (double)r.st->clock_s, 36900);
    *pts = rt_score_total(r.sim);
    rt_report_card(r.sim, card, card_size);
    return r.st->hash;
}

static void test_service_autopilot(void)
{
    static char card1[8192], card2[8192];
    int e1, e2;
    s32 p1, p2;
    u32 h1, h2;
    h1 = autopilot_service_run(&e1, &p1, card1, sizeof(card1));
    h2 = autopilot_service_run(&e2, &p2, card2, sizeof(card2));
    ok(h1 == h2 && p1 == p2 && !strcmp(card1, card2), "autopilot service run is deterministic", (double)h1, (double)h2);
    ok(strstr(card1, "Grade") != 0 && strstr(card1, "Bbb") != 0, "report card text", 0, 0);
    printf("%s", card1);
}

static void test_doors_and_departure(void)
{
    VRun r;
    int i;
    vrun_open(&r, "level", v_svc.start_s, 0.0f, 1);
    /* drive with the autopilot until standing at BBB (doors still closed) */
    for (i = 0; i < 1200 * 60 && !(r.st->svc_phase == RT_SVP_STOPPED && r.st->next_stop_idx == 2); i++) {
        vrun_steps(&r, 1, 1);
        r.c.doors = RT_DOORCMD_NONE;                   /* the test opens the doors itself */
    }
    ok(r.st->svc_phase == RT_SVP_STOPPED && r.st->at_platform, "standing at the platform", (double)r.st->svc_phase, 2);
    r.c.doors = RT_DOORCMD_RIGHT; vrun_steps(&r, 60, 0);   /* platform is on the left */
    ok(has_pen(r.sim, RT_PEN_DOORS_WRONG_SIDE) == 1 && r.st->doors != RT_DOORS_CLOSED, "wrong side: penalty, doors open",
       (double)has_pen(r.sim, RT_PEN_DOORS_WRONG_SIDE), (double)r.st->doors);
    ok(r.st->svc_phase == RT_SVP_STOPPED, "wrong side does not make the stop", (double)r.st->svc_phase, 2);
    r.c.doors = RT_DOORCMD_CLOSE; vrun_steps(&r, 6 * 60, 0);
    ok(r.st->doors == RT_DOORS_CLOSED, "closed again", (double)r.st->doors, 0);
    r.c.doors = RT_DOORCMD_LEFT; vrun_steps(&r, 5 * 60, 0);
    ok(r.st->svc_phase == RT_SVP_DWELL && r.st->doors == RT_DOORS_OPEN, "right side: stop made, doors open",
       (double)r.st->svc_phase, (double)r.st->doors);
    ok(r.st->trac_block & RT_TB_DOORS, "doors interlock traction", (double)r.st->trac_block, 0);
    r.c.doors = RT_DOORCMD_CLOSE; vrun_steps(&r, 10 * 60, 0);   /* driver closes long before the dwell ends */
    ok(has_pen(r.sim, RT_PEN_DOORS_EARLY) == 1, "doors closed early: penalty", (double)has_pen(r.sim, RT_PEN_DOORS_EARLY), 1);
    ok(r.st->svc_phase == RT_SVP_READY && r.st->depart_ready && r.sim->depart_request,
       "ready after closing (depart_request set)", (double)r.st->svc_phase, 4);
    ok((s32)r.st->clock_s < v_stops[2].dep, "still before the departure time", (double)r.st->clock_s, (double)v_stops[2].dep);
    r.c.brake_valve = RT_BV_RUNNING; r.c.brake_reduction_bar = 0.0f; r.c.lever = 0.0f;
    vrun_steps(&r, 8 * 60, 0);
    r.c.lever = 0.5f; vrun_steps(&r, 10 * 60, 0);
    ok(r.st->v_ms > 0.0f && has_pen(r.sim, RT_PEN_DEPART_EARLY) == 1, "departing early: penalty",
       (double)r.st->speed_kmh, (double)has_pen(r.sim, RT_PEN_DEPART_EARLY));
    ok(r.st->next_stop_idx == 3, "next stop after departing", (double)r.st->next_stop_idx, 3);
    for (i = 0; i < 60 * 60 && r.sim->depart_request; i++) vrun_steps(&r, 1, 0);
    ok(!r.sim->depart_request, "depart_request cleared off the platform", 0, 0);
    /* doors while moving are refused */
    r.c.doors = RT_DOORCMD_LEFT; vrun_steps(&r, 2, 0);
    ok(r.st->doors == RT_DOORS_CLOSED && r.ev[RT_EV_SVC_DOORS_REFUSED] >= 1, "doors refused while moving",
       (double)r.st->doors, 0);
    /* run past CCC without stopping: missed stop, service failed (vigilance off for this crude driver) */
    rt_vigil_enable(r.sim, 0);
    r.c.lever = 1.0f;
    for (i = 0; i < 1200 * 60 && r.st->svc_result == RT_SVR_RUNNING; i++) vrun_steps(&r, 1, 0);
    ok(has_pen(r.sim, RT_PEN_MISSED_STOP) == 1 && r.st->svc_result == RT_SVR_FAILED, "missed terminus", 0, 0);
    {
        char t[256];
        const RtScoreState *sc = rt_score_state(r.sim);
        rt_penalty_text(r.sim, &sc->pen[0], t, sizeof(t));
        ok(strstr(t, "wrong side") != 0, "penalty text", 0, 0);
        printf("  penalty texts: ");
        for (i = 0; i < sc->n_pen; i++) { rt_penalty_text(r.sim, &sc->pen[i], t, sizeof(t)); printf("[%s] ", t); }
        printf("\n");
    }
}

static void test_technical_stop(void)
{
    VRun r;
    int i;
    const RtScoreState *sc;
    v_stops[2].kind = RT_STOP_TECHNICAL;
    vrun_open(&r, "level", v_svc.start_s, 0.0f, 1);
    for (i = 0; i < 3600 * 60 && r.st->svc_result == RT_SVR_RUNNING; i++) {
        vrun_steps(&r, 1, 1);
        if (getenv("T16DBG") && (i % 60) == 0)
            printf("dbg t=%.0f s=%.0f v=%.1f a=%.2f lev=%.2f red=%.2f bc=%.2f tgt=%.1f bind=%d coast=%d cap=%.0f est=%.0f lim=%d\n",
                   (double)r.st->t_s, r.st->s_front_mm / 1000.0, (double)r.st->speed_kmh, (double)r.st->accel_ms2,
                   (double)r.st->lever, (double)r.ap.red_bar, (double)r.st->bc_train_bar, (double)r.ap.v_tgt_kmh, r.ap.bind,
                   r.ap.coast + 2 * r.ap.coasting, (double)(r.ap.cap_ms * 3.6f), (double)r.ap.est_stop_s, (int)r.st->limit_kmh);
    }
    sc = rt_score_state(r.sim);
    ok(r.st->svc_result == RT_SVR_COMPLETE && sc->stop[2].scored == 1, "technical stop made", (double)sc->stop[2].scored, 1);
    ok(r.ev[RT_EV_SVC_DOORS_OPEN] == 1, "no doors at the technical stop (only the terminus)", (double)r.ev[RT_EV_SVC_DOORS_OPEN], 1);
    ok(sc->stop[2].dep_clock >= v_stops[2].dep && sc->n_pen == 0, "technical stop: waited for the departure time",
       (double)sc->stop[2].dep_clock, (double)sc->n_pen);
    v_stops[2].kind = RT_STOP_COMMERCIAL;
}

static void test_overspeed(void)
{
    VRun r;
    const RtScoreState *sc;
    vrun_open(&r, "curves", 1000000, 170.0f, 0);       /* limit 160 */
    r.c.lever = 0.6f;
    vrun_steps(&r, 10 * 60, 0);
    r.c.lever = -1.0f; r.c.brake_valve = RT_BV_SERVICE; r.c.brake_reduction_bar = 0.6f;
    vrun_steps(&r, 30 * 60, 0);
    sc = rt_score_state(r.sim);
    ok(has_pen(r.sim, RT_PEN_OVERSPEED) == 1, "one overspeed episode", (double)has_pen(r.sim, RT_PEN_OVERSPEED), 1);
    /* 170 + a little (lever 0.6 still accelerates), then braked below 160: excess 10-20 km/h for ~20 s */
    ok(sc->pen[0].c == 160 && sc->pen[0].a > 100 && sc->pen[0].a <= 200 && sc->pen[0].b > 100,
       "overspeed excess/limit/duration logged", (double)sc->pen[0].a, (double)sc->pen[0].b);
    ok(sc->pen[0].points == sc->cfg.over_base[2] + sc->cfg.over_rate10[2] * sc->pen[0].b / 100,
       "overspeed graded by band and duration", (double)sc->pen[0].points, 0);
}

int test_service_all(const char *stock_dir, int *pass, int *fail)
{
    u32 len;
    char p[512], *t;
    int i;
    if (stock_dir) v_stock = stock_dir;
    v_pass = v_fail = 0;
    sprintf(p, "%s/ic_sr2_7ed.txt", v_stock);
    t = slurp(p, &len);
    if (!t) { printf("FAIL (service): no %s\n", p); (*fail)++; return 1; }
    rt_consist_parse(t, len, &v_ic);
    free(t);
    for (i = 0; i < v_ic.n; i++) {
        sprintf(p, "%s/%s.txt", v_stock, v_ic.file[i]);
        t = slurp(p, &len);
        if (!t) { (*fail)++; return 1; }
        rt_vehicle_parse(t, len, &v_ic.veh[i]);
        free(t);
    }
    make_service();
    test_composition();
    test_vigilance();
    test_service_autopilot();
    test_doors_and_departure();
    test_technical_stop();
    test_overspeed();
    printf("service/vigilance/scoring/autopilot (T4): %d passed, %d failed\n", v_pass, v_fail);
    *pass += v_pass;
    *fail += v_fail;
    return v_fail;
}
