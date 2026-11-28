/* test_t19.cpp - T19 tests (play-test 4 core fixes): dispatcher route window vs the JKV horizon ("JKV warns about
   red lights that are green"), and the Sm5 driving-aid brake point ("brake alarm way too early").
   Called from test_main.cpp: test_t19_all(stock_dir, &pass, &fail). Builds with Mac clang and VC6.
   Numbers printed go to docs/SIGNALS_JKV.md (T19). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../rt_sim_int.h"
#include "../rt_pathload.h"
#include "../rt_pathx.h"
#include "../rt_math.h"
#include "../rt_aid.h"
#include "../rt_autopilot.h"

static int w_pass, w_fail;
static const char *w_stock = "../data/stock";
static u8 w_mem[6u * 1024u * 1024u];

static void ck(int ok, const char *what, double a, double b)
{
    if (ok) { w_pass++; return; }
    w_fail++;
    printf("FAIL (T19): %s [%g, %g]\n", what, a, b);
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
    sprintf(p, "%s/%s.txt", w_stock, name);
    t = read_all(p, &len);
    if (!t) return 0;
    ok = rt_vehicle_parse(t, len, v);
    free(t);
    return ok;
}

/* ---- a real service (as simcli -svc): path, service, consist from the composition --------------------------- */
static RtPath     w_path;
static RtService  w_svc;
static RtConsistDef w_cons;
static u8 w_path_mem[2u * 1024u * 1024u], w_svc_mem[512u * 1024u];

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
    sprintf(p, "%s/../services/%s.svc", w_stock, id);
    data = read_all(p, &len);
    if (!data) return 0;
    err = rt_svc_load(data, len, &sa, &w_svc);
    free(data);
    if (err != RT_LOAD_OK) return 0;
    sprintf(p, "%s/../services/%s", w_stock, w_svc.path);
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
        if (!load_vehicle(names[i], &w_cons.veh[i])) {
            strcpy(names[i], rt_stock_fallback(names[i]));
            if (!load_vehicle(names[i], &w_cons.veh[i])) return 0;
        }
        strcpy(w_cons.file[i], names[i]);
    }
    rt_consist_cap_vmax(&w_cons, vmax);
    rt_consist_set_class(&w_cons);
    return 1;
}

/* ---- 1. JKV Seis targets vs the dispatcher ----------------------------------------------------------------- */
typedef struct T19Count {
    int ep;               /* displayed JKV Seis targets (cause opastin / seis / varattu at a block signal) */
                          /* phantom: cleared while the train was moving and beyond braking distance + 300 m */
    int ep_why[5];        /* ... by the signal's RtSigWhy when it became the target */
    int phantom;          /* ... whose signal cleared while the train was still beyond its braking distance + 300 m */
    int phantom_why[5];
    int nr_steps;         /* steps in which the JKV's first known Seis was a route not set / dispatcher delay */
    s32 nr_min_mm;        /* nearest such signal (mm from the front) */
    int ghost_ld;         /* ghost trains of a long-distance kind (IC/S/R/Z/D/T/...) seen on a commuter path */
    int interventions, warnings;
    int pct, pen;
    char grade;
    int complete;
} T19Count;

static int is_seis_cause(int c)
{
    return c == RT_JKV_CAUSE_OPASTIN || c == RT_JKV_CAUSE_SEIS || c == RT_JKV_CAUSE_VARATTU;
}

/* block index at s (exact), -1 none */
static s32 block_of(const RtSignalState *G, s32 s)
{
    u32 k;
    for (k = 0; k < G->n_block; k++) if (G->blk[k].s == s) return (s32)k;
    return -1;
}

/* drive service `id` with the autopilot in JKV mode `mode`; late_s > 0: the "player" leaves the first station
   late_s seconds late (the play-test 4 run reached Pasila ~1 min late) */
static int t19_run(const char *id, int mode, s32 late_s, T19Count *out)
{
    static RtAutopilot ap;
    RtArena a;
    RtSim *sim;
    RtControls c;
    RtSimOptions o;
    RtEvent ev[32];
    const RtSimState *st;
    const RtScoreState *sc;
    s32 cur_k = -1;
    int cur_why = 0, i, m, j;
    memset(out, 0, sizeof(*out));
    out->nr_min_mm = 0x7FFFFFFF;
    if (!load_service(id)) return 0;
    a.base = w_mem; a.size = sizeof(w_mem); a.used = 0;
    sim_default_options(&o);
    o.start_front_mm = w_svc.start_s;
    sim = sim_create(&a, &w_path, &w_cons, &o);
    if (!sim) return 0;
    sim_set_service(sim, &w_svc);
    if (mode != RT_JKV_MODE_REALISTIC) sim_jkv_set_mode(sim, mode);
    rt_controls_default(&c);
    st = sim_state(sim);
    rt_autopilot_init(&ap, &w_path, &w_svc, &w_cons);
    for (i = 0; i < (int)w_svc.n_ghost; i++) {
        const char *k = w_svc.ghost[i].kind;
        if (w_cons.speed_class == RT_SPD_EMU && strcmp(k, "K") && strcmp(k, "I") && strcmp(k, "P") && strcmp(k, "N") &&
            strcmp(k, "A") && strcmp(k, "E") && strcmp(k, "L") && strcmp(k, "U")) out->ghost_ld++;
    }
    for (i = 0; i < 3600 * 60 && st->svc_result == RT_SVR_RUNNING; i++) {
        const RtJkvState *J = &sim->jkv;
        const RtSignalState *G = &sim->sig;
        s32 front, k, tk;
        rt_autopilot_step(&ap, sim, &c);
        if (late_s > 0 && st->at_stop && st->at_stop_idx == 0 && (s32)st->clock_s < w_svc.stop[0].dep + late_s) {
            c.lever = -1.0f;
            c.brake_valve = RT_BV_SERVICE;
            c.brake_reduction_bar = 1.5f;
        }
        sim_input(sim, &c);
        sim_step(sim, 1);
        while ((m = sim_events(sim, ev, 32)) > 0)
            for (j = 0; j < m; j++) {
                if (ev[j].code == RT_EV_JKV_INTERVENTION) out->interventions++;
                if (ev[j].code == RT_EV_JKV_WARNING) out->warnings++;
            }
        front = sim->train.s_front;
        /* the JKV's first known Seis: a route the dispatcher has not set yet? */
        for (k = G->next_k; k < (s32)G->n_block; k++) {
            const RtSigBlock *b = &G->blk[k];
            if (b->s <= front) continue;
            if (J->known[k] == 0 || b->s > J->known_until) break;
            if (J->known[k] - 1 == RT_ASPECT_SEIS) {
                if (b->why == RT_SW_NOROUTE || b->why == RT_SW_DELAY) {
                    out->nr_steps++;
                    if (b->s - front < out->nr_min_mm) out->nr_min_mm = b->s - front;
                }
                break;
            }
        }
        /* displayed Seis target episodes */
        tk = (J->on && is_seis_cause(J->cause) && J->target_s >= 0) ? block_of(G, J->target_s) : -1;
        if (tk != cur_k) {
            if (cur_k >= 0) {           /* the episode of cur_k ended: did its signal clear early? */
                const RtSigBlock *b = &G->blk[cur_k];
                float v = sim->train.v, bd, r;
                s32 d = b->s - front;
                bd = v * v;
                r = J->decel * 2.0f;
                bd = bd / r;
                r = v * 3.0f;
                bd = bd + r;
                bd = bd + 300.0f;
                if (b->aspect != RT_ASPECT_SEIS && d > 0 && (float)(d / 1000) > bd && v > 0.5f) {
                    out->phantom++;
                    out->phantom_why[cur_why]++;
                }
            }
            cur_k = tk;
            if (tk >= 0) {
                cur_why = G->blk[tk].why;
                if (cur_why > 4) cur_why = 0;
                out->ep++;
                out->ep_why[cur_why]++;
            }
        }
    }
    sc = rt_score_state(sim);
    out->complete = st->svc_result == RT_SVR_COMPLETE;
    out->pct = rt_score_percent(sim);
    out->grade = rt_score_grade(sim);
    out->pen = (int)sc->n_pen;
    return 1;
}

static void print_count(const char *id, const char *what, const T19Count *n)
{
    printf("  %-14s %-18s Seis targets %3d (route %d delay %d occupied %d departure %d proceed %d); cleared early %d"
           " (route %d delay %d occupied %d departure %d); route-not-set first Seis %d steps",
           id, what, n->ep, n->ep_why[RT_SW_NOROUTE], n->ep_why[RT_SW_DELAY], n->ep_why[RT_SW_OCCUPIED],
           n->ep_why[RT_SW_DEPARTURE], n->ep_why[RT_SW_PROCEED], n->phantom, n->phantom_why[RT_SW_NOROUTE],
           n->phantom_why[RT_SW_DELAY], n->phantom_why[RT_SW_OCCUPIED], n->phantom_why[RT_SW_DEPARTURE], n->nr_steps);
    if (n->nr_steps) printf(" (nearest %.0f m)", (double)n->nr_min_mm / 1000.0);
    printf("; JKV warnings %d interventions %d; %c %d %% pen %d\n", n->warnings, n->interventions, n->grade, n->pct, n->pen);
}

static void t19_routes(void)
{
    static const char *ids[2] = { "k9065_20261124", "ic93_20261124" };
    T19Count n;
    int s, md;
    for (s = 0; s < 2; s++) {
        for (md = 0; md < 2; md++) {
            if (!t19_run(ids[s], md ? RT_JKV_MODE_HELPFUL : RT_JKV_MODE_REALISTIC, 0, &n)) {
                printf("  T19: %s not loadable, skipped\n", ids[s]);
                break;
            }
            print_count(ids[s], md ? "helpful" : "realistic", &n);
            ck(n.nr_steps == 0, "T19: no route-not-set Seis as the JKV's first known Seis (autopilot)", n.nr_steps, md);
            ck(n.phantom_why[RT_SW_NOROUTE] + n.phantom_why[RT_SW_DELAY] == 0,
               "T19: no JKV Seis target from a route not set that clears early", n.phantom, md);
            ck(n.complete && n.pen == 0 && n.interventions == 0, "T19: autopilot run clean", n.pen, n.interventions);
            if (s == 0) ck(n.ghost_ld == 0, "T19: no long-distance ghost trains on the commuter (city track) path",
                           n.ghost_ld, 0);
        }
    }
    /* play-test 4: the player reached Pasila ~1 min late (left Helsinki 60 s late) */
    if (t19_run(ids[0], RT_JKV_MODE_HELPFUL, 60, &n)) {
        print_count(ids[0], "helpful, 60 s late", &n);
        ck(n.nr_steps == 0 && n.phantom_why[RT_SW_NOROUTE] + n.phantom_why[RT_SW_DELAY] == 0,
           "T19: 60 s late: no route-not-set Seis in the JKV horizon", n.nr_steps, n.phantom);
        ck(n.phantom_why[RT_SW_OCCUPIED] == 0 && n.interventions == 0,
           "T19: 60 s late: no phantom ghost occupancy ahead of the commuter train (play-test 4)",
           n.phantom_why[RT_SW_OCCUPIED], n.interventions);
    }
}

/* ---- 2. Sm5 driving aid: brake point vs a smooth driver (the autopilot's braking start) ----------------------- */
static void t19_aid_sm5(void)
{
    static RtAutopilot ap;
    RtArena a;
    RtSim *sim;
    RtControls c;
    RtSimOptions o;
    RtAid aid;
    const RtSimState *st;
    float pa, tb, tm, prev_acc = 0.0f;
    int i, n = 0, armed = 1, worst = 0;
    double sum = 0.0;
    if (!load_service("k9065_20261124")) { printf("  T19 aid: k9065 missing, skipped\n"); return; }
    a.base = w_mem; a.size = sizeof(w_mem); a.used = 0;
    sim_default_options(&o);
    o.start_front_mm = w_svc.start_s;
    sim = sim_create(&a, &w_path, &w_cons, &o);
    sim_set_service(sim, &w_svc);
    sim_jkv_set_mode(sim, RT_JKV_MODE_HELPFUL);
    rt_controls_default(&c);
    st = sim_state(sim);
    pa = rt_aid_plan_decel(sim);
    tb = rt_aid_build_s(sim);
    tm = rt_aid_margin_s(sim);
    printf("  T19 Sm5 x2 aid: plan decel %.3f m/s2, build-up %.1f s, margin %.1f s\n", (double)pa, (double)tb, (double)tm);
    ck(pa >= 0.85f && pa <= 0.90f, "T19: Sm5 aid planning deceleration 0.85..0.90 (EP full service ~1.05)", pa, 0);
    ck(tb == 1.5f && tm == 3.5f, "T19: Sm5 aid build-up 1.5 s, margin 3.5 s", tb, tm);
    rt_autopilot_init(&ap, &w_path, &w_svc, &w_cons);
    /* the autopilot starts a stop braking (accel drops below -0.3 m/s2 from cruising/coasting above 80 km/h):
       where is the aid's brake point then? (+ = still ahead = the aid would say brake later) */
    for (i = 0; i < 3600 * 60 && st->svc_result == RT_SVR_RUNNING; i++) {
        rt_autopilot_step(&ap, sim, &c);
        sim_input(sim, &c);
        sim_step(sim, 1);
        if (st->svc_phase != RT_SVP_RUN) { armed = 1; prev_acc = 0.0f; continue; }
        if (armed && st->speed_kmh > 80.0f && st->accel_ms2 <= -0.3f && prev_acc > -0.3f && sim_aid(sim, &aid) &&
            aid.cause == RT_AID_STOP) {
            int d = (int)(aid.brake_in_mm / 1000);
            n++;
            sum += (double)d;
            if (d < 0 ? -d > (worst < 0 ? -worst : worst) : d > (worst < 0 ? -worst : worst)) worst = d;
            armed = 0;
        }
        prev_acc = st->accel_ms2;
    }
    printf("  T19 Sm5 k9065: %d stop brakings from > 80 km/h: aid brake point vs the autopilot's braking start "
           "mean %+.0f m, worst %+d m (T13 tunables: mean -369 m, worst -403 m = ~12 s too early)\n",
           n, n ? sum / n : 0.0, worst);
    ck(n >= 8 && sum / (n ? n : 1) > -120.0 && sum / (n ? n : 1) < 60.0 && worst > -200 && worst < 200,
       "T19: Sm5 aid brake point within ~100 m (mean) of a smooth driver's braking start", n ? sum / n : 0.0, worst);
}

/* ---- 3. door commands (play-test 4: "opening doors does not always work") and the at_stop state ------------ */
static void w_step(RtSim *sim, RtControls *c, int n, u32 *refused)
{
    RtEvent ev[32];
    int k, m, j;
    for (k = 0; k < n; k++) {
        sim_input(sim, c);
        c->doors = RT_DOORCMD_NONE;             /* a key press = one step */
        sim_step(sim, 1);
        while ((m = sim_events(sim, ev, 32)) > 0)
            for (j = 0; j < m; j++) if (ev[j].code == RT_EV_SVC_DOORS_REFUSED && refused) (*refused)++;
    }
}

static void t19_doors(void)
{
    static RtAutopilot ap;
    RtArena a;
    RtSim *sim;
    RtControls c;
    RtSimOptions o;
    const RtSimState *st;
    u32 refused = 0;
    int i, pressed = 0, at0, dist_ok = 1, at_run = 0, held = 0;
    s32 dep_idx = -1;
    if (!load_service("k9128_20261124")) { printf("  T19 doors: k9128 missing, skipped\n"); return; }
    a.base = w_mem; a.size = sizeof(w_mem); a.used = 0;
    sim_default_options(&o);
    o.start_front_mm = w_svc.start_s;
    sim = sim_create(&a, &w_path, &w_cons, &o);
    sim_set_service(sim, &w_svc);
    rt_vigil_enable(sim, 0);
    rt_controls_default(&c);
    st = sim_state(sim);
    rt_autopilot_init(&ap, &w_path, &w_svc, &w_cons);
    at0 = st->at_stop && st->at_stop_idx == 0;
    ck(at0, "T19: at_stop at the service start (stop 0)", st->at_stop, st->at_stop_idx);
    /* autopilot to the first stop; the "player" presses the door key once while still rolling in (refused), then
       never again until standing (the autopilot's own door command is suppressed) */
    for (i = 0; i < 1800 * 60 && !(st->svc_phase == RT_SVP_STOPPED && st->next_stop_idx == 1); i++) {
        rt_autopilot_step(&ap, sim, &c);
        c.doors = RT_DOORCMD_NONE;
        if (!pressed && st->next_stop_idx == 1 && st->speed_kmh > 5.0f && st->next_stop_dist_mm < 100000) {
            c.doors = (u8)(w_svc.stop[1].side == RT_SIDE_RIGHT ? RT_DOORCMD_RIGHT : RT_DOORCMD_LEFT);
            pressed = 1;
        }
        if (st->at_stop && st->at_stop_idx == 0 && st->speed_kmh > 0.0f) dep_idx = 0;
        if (st->svc_phase == RT_SVP_RUN && !st->at_stop && dep_idx == 0) at_run = 1;
        w_step(sim, &c, 1, &refused);
    }
    ck(dep_idx == 0 && at_run, "T19: at_stop stays 1 while departing stop 0, then 0 off the platform", dep_idx, at_run);
    ck(pressed && refused == 1 && st->doors == RT_DOORS_CLOSED, "T19: door key while rolling: refused",
       (double)refused, st->doors);
    ck(st->svc_phase == RT_SVP_STOPPED && !st->at_stop, "T19: standing, stop not made yet: at_stop 0",
       st->svc_phase, st->at_stop);
    ck(st->sig_next_obj >= 0 && sim_signal_why(sim, (u32)st->sig_next_obj) == RT_SW_DEPARTURE &&
       sim_signal_why(sim, 0) == -1, "T19: sim_signal_why: the exit signal is held for the departure",
       st->sig_next_obj, sim_signal_why(sim, (u32)st->sig_next_obj));
    /* standing at the formation mark: the distance is to the mark in use (rt_service_stop_s) */
    dist_ok = st->next_stop_dist_mm == rt_service_stop_s(sim, 1) - sim->train.s_front;
    ck(dist_ok && st->next_stop_dist_mm > -2000 && st->next_stop_dist_mm < 2000,
       "T19: next_stop_dist_mm to the formation mark (Sm5 x1), ~0 when standing", (double)st->next_stop_dist_mm, 0);
    /* the same key again now: released (was: no level change -> nothing) */
    c.doors = (u8)(w_svc.stop[1].side == RT_SIDE_RIGHT ? RT_DOORCMD_RIGHT : RT_DOORCMD_LEFT);
    w_step(sim, &c, 3 * 60, &refused);
    ck(st->doors == RT_DOORS_OPEN && st->svc_phase == RT_SVP_DWELL && st->at_stop && st->at_stop_idx == 1,
       "T19: the door key works after a refused press (stop made, at_stop 1)", st->doors, st->svc_phase);
    /* the conductor closes automatically -> READY; the key opens them again, CLOSE closes them */
    for (i = 0; i < 120 * 60 && st->svc_phase != RT_SVP_READY; i++) w_step(sim, &c, 1, &refused);
    ck(st->svc_phase == RT_SVP_READY && st->doors == RT_DOORS_CLOSED, "T19: automatic close, ready", st->svc_phase, st->doors);
    c.doors = (u8)(w_svc.stop[1].side == RT_SIDE_RIGHT ? RT_DOORCMD_RIGHT : RT_DOORCMD_LEFT);
    w_step(sim, &c, 60, &refused);
    ck(st->doors != RT_DOORS_CLOSED && st->svc_phase == RT_SVP_DWELL && !st->depart_ready,
       "T19: door key after the automatic close opens them again", st->doors, st->svc_phase);
    c.doors = RT_DOORCMD_CLOSE;
    w_step(sim, &c, 1, &refused);
    ck(st->doors == RT_DOORS_CLOSING, "T19: CLOSE command closes the doors", st->doors, RT_DOORS_CLOSING);
    for (i = 0; i < 60 * 60 && st->svc_phase != RT_SVP_READY; i++) w_step(sim, &c, 1, &refused);
    ck(st->svc_phase == RT_SVP_READY && st->at_stop, "T19: ready again, still at_stop", st->svc_phase, st->at_stop);
    /* a host that holds the key level for 2 s gets ONE release (the core consumes the command), no reopen loop */
    for (i = 0; i < 120; i++) {
        c.doors = (u8)(w_svc.stop[1].side == RT_SIDE_RIGHT ? RT_DOORCMD_RIGHT : RT_DOORCMD_LEFT);
        w_step(sim, &c, 1, &refused);
        if (st->doors != RT_DOORS_CLOSED) held = 1;
    }
    ck(held && refused >= 2, "T19: a held key = repeated commands: released once, the rest refused (busy)",
       (double)refused, held);
}

int test_t19_all(const char *stock_dir, int *pass, int *fail)
{
    w_pass = 0; w_fail = 0;
    if (stock_dir) w_stock = stock_dir;
    printf("\nT19 tests (dispatcher route window vs JKV horizon, Sm5 driving-aid brake point):\n");
    t19_routes();
    t19_aid_sm5();
    t19_doors();
    printf("T19: %d passed, %d failed\n", w_pass, w_fail);
    *pass += w_pass;
    *fail += w_fail;
    return w_fail;
}
