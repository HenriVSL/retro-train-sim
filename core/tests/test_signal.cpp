/* test_signal.cpp - T3 tests: interlocking aspects, ghost trains, departure handshake, JKV curves, intervention,
   supervision speed, SPAD, and a real-path smoke run (IC 93 Helsinki -> first km with the service).
   Called from test_main.cpp: test_signal_all(stock_dir, &pass, &fail). Builds with Mac clang and VC6. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "../rt_sim_int.h"
#include "../rt_pathload.h"
#include "../rt_math.h"

static int s_pass, s_fail;
static const char *s_stock = "../data/stock";
static u8 s_mem[6u * 1024u * 1024u];
static RtConsistDef s_ic;

static void ck(int ok, const char *what, double a, double b)
{
    if (ok) { s_pass++; return; }
    s_fail++;
    printf("FAIL (signal): %s [%g, %g]\n", what, a, b);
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

/* ---- synthetic signalled path ------------------------------------------------------------------------
   30 km level, LOCO/EMU 160 (80 at 20-21 km). Combined signals (all aspects) at 1 3 5 7 9 11 13 15 17 19 23 26 km;
   13 km can't show Aja 35 (its distant part can show odota aja 35). Diverging switches: 9.3 km (60 km/h), 13.5 km (no speed), 15.4 km (no speed: 35).
   Distant signal at 21.8 km (repeats 23 km). Parallel-track main at 2.0 km, back of a signal at 4.0 km.
   Balise groups 10 m before every block signal except 5 km (gets a virtual info point), repeater at 0.3 km. */
#define KM 1000000
static const s32 k_sig_km[12] = { 1, 3, 5, 7, 9, 11, 13, 15, 17, 19, 23, 26 };
static RtObject   s_obj[64];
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

static int obj_at(s32 s, int type)
{
    u32 i;
    for (i = 0; i < s_path.n_obj; i++) if (s_path.obj[i].s == s && s_path.obj[i].type == type) return (int)i;
    return -1;
}
static int sig_obj(int km) { return obj_at(km * KM, RT_OBJ_SIG_COMBINED); }

static void build_path(void)
{
    u32 n = 0, i, j;
    memset(s_spd, 0, sizeof(s_spd));
    s_spd[0].s = 0;      s_spd[0].kmh[RT_SPD_LOCO] = 160; s_spd[0].kmh[RT_SPD_EMU] = 160;
    s_spd[1].s = 20 * KM; s_spd[1].kmh[RT_SPD_LOCO] = 80; s_spd[1].kmh[RT_SPD_EMU] = 80;
    s_spd[2].s = 21 * KM; s_spd[2].kmh[RT_SPD_LOCO] = 160; s_spd[2].kmh[RT_SPD_EMU] = 160;
    memset(s_grd, 0, sizeof(s_grd));
    memset(s_crv, 0, sizeof(s_crv));
    addo(&n, 300000, RT_OBJ_BALISE_GROUP, 0, 0, -1, 1);
    for (i = 0; i < 12; i++) {
        s32 s = k_sig_km[i] * KM;
        if (k_sig_km[i] != 5) addo(&n, s - 10000, RT_OBJ_BALISE_GROUP, 0, 0, -1, 0);
        addo(&n, s, RT_OBJ_SIG_COMBINED, (u8)(k_sig_km[i] == 13 ? 0x75 : 0x77), 0, 0, 0);
    }
    addo(&n, 2 * KM, RT_OBJ_SIG_MAIN, 0x05, RT_OBJF_OTHER_TRACK, 0, 0);
    addo(&n, 4 * KM, RT_OBJ_SIG_MAIN, 0x05, RT_OBJF_BACKSIDE, 0, 0);
    addo(&n, 9300000, RT_OBJ_SWITCH, 0, RT_OBJF_DIVERGING, 60, 0);
    addo(&n, 13500000, RT_OBJ_SWITCH, 0, RT_OBJF_DIVERGING, 0, 0);
    addo(&n, 15400000, RT_OBJ_SWITCH, 0, RT_OBJF_DIVERGING, 0, 1);
    addo(&n, 21800000, RT_OBJ_SIG_DISTANT, 0x70, 0, 0, 0);
    for (i = 1; i < n; i++) {                       /* sort by s */
        RtObject t = s_obj[i];
        j = i;
        while (j > 0 && s_obj[j - 1].s > t.s) { s_obj[j] = s_obj[j - 1]; j--; }
        s_obj[j] = t;
    }
    for (i = 0; i < n; i++)                          /* link groups to the signal 10 m ahead */
        if (s_obj[i].type == RT_OBJ_BALISE_GROUP && s_obj[i].aux2 == 0)
            for (j = 0; j < n; j++)
                if (s_obj[j].type == RT_OBJ_SIG_COMBINED && s_obj[j].s == s_obj[i].s + 10000) s_obj[i].aux = (s32)j;
    memset(&s_path, 0, sizeof(s_path));
    s_path.length_mm = 30 * KM;
    s_path.n_speed = 3; s_path.speed = s_spd;
    s_path.n_grade = 1; s_path.grade = s_grd;
    s_path.n_curve = 1; s_path.curve = s_crv;
    s_path.n_obj = n; s_path.obj = s_obj;
}

/* ---- a small test service: stop 0 at the start, stop 1 at 29 km, ghosts added by the test --------------- */
#define T0 (9 * 3600)
static RtSvcStop    s_stops[2];
static RtSvcGhost   s_gh[4];
static RtSvcGhostPt s_gp[4][4];
static RtService    s_svc;

static void svc_reset(s32 start_front, s32 dep)
{
    memset(&s_svc, 0, sizeof(s_svc));
    memset(s_stops, 0, sizeof(s_stops));
    memset(s_gh, 0, sizeof(s_gh));
    strcpy(s_svc.id, "test");
    s_svc.start_s = start_front;
    s_svc.start_time = T0;
    s_svc.end_s = 29 * KM;
    s_svc.len_m = 207;
    strcpy(s_stops[0].code, "A"); s_stops[0].s_ref = start_front; s_stops[0].s_stop = start_front;
    s_stops[0].arr = -1; s_stops[0].dep = dep; s_stops[0].kind = RT_STOP_COMMERCIAL;
    strcpy(s_stops[1].code, "B"); s_stops[1].s_ref = 29 * KM; s_stops[1].s_stop = 29 * KM;
    s_stops[1].arr = T0 + 3600; s_stops[1].dep = -1; s_stops[1].kind = RT_STOP_COMMERCIAL;
    s_svc.n_stop = 2; s_svc.stop = s_stops;
    s_svc.ghost = s_gh; s_svc.n_ghost = 0;
}
/* ghost with up to 4 points: s (mm), arr, dep (s since midnight) */
static void svc_ghost(int len_m, int npt, const s32 *s, const s32 *arr, const s32 *dep)
{
    int g = (int)s_svc.n_ghost++, i;
    strcpy(s_gh[g].train, "G"); strcpy(s_gh[g].kind, "R");
    s_gh[g].len_m = len_m;
    s_gh[g].n_pt = (u32)npt;
    s_gh[g].pt = s_gp[g];
    for (i = 0; i < npt; i++) { s_gp[g][i].s = s[i]; s_gp[g][i].arr = arr[i]; s_gp[g][i].dep = dep[i]; s_gp[g][i].stops = 1; }
    s_gh[g].enter_s = s[0]; s_gh[g].exit_s = s[npt - 1];
}

/* ---- harness ------------------------------------------------------------------------------------------ */
typedef struct TRun {
    RtArena a;
    RtSim *sim;
    RtControls c;
    const RtSimState *st;
    u32 ev[400];            /* count per event code < 400 */
    s32 first_arg[400];
} TRun;

static int topen(TRun *r, const RtPath *p, const RtConsistDef *cons, float start_m, float v0_kmh, const RtService *svc)
{
    RtSimOptions o;
    memset(r, 0, sizeof(*r));
    r->a.base = s_mem; r->a.size = sizeof(s_mem);
    sim_default_options(&o);
    o.start_front_mm = (s32)(start_m * 1000.0f);
    o.start_speed_kmh = v0_kmh;
    r->sim = sim_create(&r->a, p, cons, &o);
    if (!r->sim) return 0;
    if (svc) { sim_set_service(r->sim, svc); rt_vigil_enable(r->sim, 0); }
    rt_controls_default(&r->c);
    r->st = sim_state(r->sim);
    return 1;
}

static void tstep(TRun *r, int n)
{
    RtEvent ev[32];
    int k, m, j;
    for (k = 0; k < n; k++) {
        sim_input(r->sim, &r->c);
        sim_step(r->sim, 1);
        while ((m = sim_events(r->sim, ev, 32)) > 0)
            for (j = 0; j < m; j++) if (ev[j].code < 400) {
                if (r->ev[ev[j].code] == 0) r->first_arg[ev[j].code] = ev[j].arg;
                r->ev[ev[j].code]++;
            }
    }
}

/* an obedient test driver: JKV permitted - 6 (max vmax), stops 20 m before a Seis it can see (1.5 km) */
static void tdrive(TRun *r, float vmax)
{
    const RtSimState *st = r->st;
    float want = rt_minf(st->jkv_permitted_kmh - 6.0f, vmax), v = st->speed_kmh;
    if (st->sig_next_obj >= 0 && st->sig_next_aspect == RT_ASPECT_SEIS && st->sig_next_dist_mm < 1500000) {
        double d = (st->sig_next_dist_mm - 20000) / 1000.0;
        float vs = d > 0.0 ? (float)(sqrt(0.6 * d) * 3.6) : 0.0f;
        want = rt_minf(want, vs);
    }
    r->c.brake_valve = RT_BV_RUNNING;
    r->c.brake_reduction_bar = 0.0f;
    if (st->atp_demand != RT_DEM_NONE) { r->c.lever = 0.0f; r->c.jkv_ack = (u8)(v == 0.0f); return; }
    r->c.jkv_ack = 0;
    if (want < 1.0f && v < 10.0f) { r->c.lever = 0.0f; r->c.brake_valve = RT_BV_SERVICE; r->c.brake_reduction_bar = 1.0f; }
    else if (v < want - 2.0f) r->c.lever = 0.6f;
    else if (v > want + 1.0f) {
        r->c.lever = -0.5f;
        if (v > want + 3.0f) { r->c.brake_valve = RT_BV_SERVICE; r->c.brake_reduction_bar = 0.8f; }
    } else r->c.lever = 0.0f;
}

/* ---- tests -------------------------------------------------------------------------------------------- */
static void t_aspects(void)
{
    TRun r;
    int o1 = sig_obj(1), o5 = sig_obj(5), o7 = sig_obj(7), o9 = sig_obj(9), o13 = sig_obj(13), o15 = sig_obj(15);
    int a;
    topen(&r, &s_path, &s_ic, 500.0f, 0.0f, 0);
    a = sim_signal_aspect(r.sim, (u32)o1);
    ck(a == (RT_ASP_AJA | RT_ASP_ODOTA_AJA), "1 km: Aja, odota aja at start", a, 0);
    a = sim_signal_aspect(r.sim, (u32)o5);
    /* T19: the route window is 8 km (was 6): 7 km is set at the start, 9 km (8.5 km away) is not */
    ck(a == (RT_ASP_AJA | RT_ASP_ODOTA_AJA), "5 km: Aja, odota aja (7 km route set, T19 8 km window)", a, 0);
    ck(sim_signal_aspect(r.sim, (u32)o7) == (RT_ASP_AJA | RT_ASP_ODOTA_SEIS), "7 km: Aja, odota seis (9 km route not set)",
       sim_signal_aspect(r.sim, (u32)o7), 0);
    ck(sim_signal_aspect(r.sim, (u32)o9) == RT_ASP_SEIS, "9 km: Seis, distant dark (not in the window)", sim_signal_aspect(r.sim, (u32)o9), 0);
    ck(sim_signal_aspect(r.sim, (u32)obj_at(2 * KM, RT_OBJ_SIG_MAIN)) == RT_ASP_SEIS, "other-track signal shows Seis", 0, 0);
    ck(sim_signal_aspect(r.sim, (u32)obj_at(4 * KM, RT_OBJ_SIG_MAIN)) == 0, "backside signal is dark", 0, 0);
    ck(sim_signal_aspect(r.sim, 0) == 0, "balise group: 0", 0, 0);
    ck(r.st->sig_next_obj == o1 && r.st->sig_next_dist_mm == 500000 && r.st->sig_next_aspect == RT_ASPECT_AJA,
       "state: next signal 1 km, 500 m, Aja", r.st->sig_next_obj, r.st->sig_next_dist_mm);
    /* move the window: run to 3.5 km; 7 km and 9 km get routes after the dispatcher delay */
    while (r.st->s_front_mm < 3500000 && r.st->t_s < 600.0f) { tdrive(&r, 60.0f); tstep(&r, 1); }
    a = sim_signal_aspect(r.sim, (u32)o7);
    ck(a == (RT_ASP_AJA | RT_ASP_ODOTA_AJA35), "7 km: Aja, odota aja 35 (9 km takes a diverging switch)", a, 0);
    a = sim_signal_aspect(r.sim, (u32)o9);
    ck(a == (RT_ASP_AJA35 | RT_ASP_ODOTA_SEIS) || a == (RT_ASP_AJA35 | RT_ASP_ODOTA_AJA),
       "9 km: Aja 35", a, 0);
    ck(sim_signal_aspect(r.sim, (u32)o1) == RT_ASP_SEIS, "1 km behind the train: Seis", sim_signal_aspect(r.sim, (u32)o1), 0);
    ck(r.ev[RT_EV_SIG_PASSED] == 2 && r.ev[RT_EV_SPAD] == 0, "passed two signals, no SPAD", r.ev[RT_EV_SIG_PASSED], r.ev[RT_EV_SPAD]);
    /* far ahead: drive on to 12 km, check 13 km (no Aja 35 capability -> Aja) and 15 km (Aja 35, 35 km/h) */
    while (r.st->s_front_mm < 11800000 && r.st->t_s < 1500.0f) { tdrive(&r, 200.0f); tstep(&r, 1); }
    a = sim_signal_aspect(r.sim, (u32)o13);
    ck((a & 0x0f) == RT_ASP_AJA, "13 km: diverging route but no Aja 35 lamp -> Aja", a, 0);
    a = sim_signal_aspect(r.sim, (u32)o15);
    ck((a & 0x0f) == RT_ASP_AJA35, "15 km: Aja 35", a, 0);
    ck((sim_signal_aspect(r.sim, (u32)o13) & 0xf0) == RT_ASP_ODOTA_AJA35, "13 km distant part: odota aja 35", sim_signal_aspect(r.sim, (u32)o13), 0);
    ck(r.ev[RT_EV_SPAD] == 0 && r.ev[RT_EV_JKV_EMERGENCY] == 0, "no SPAD / emergency on the clear run", r.ev[RT_EV_SPAD], r.ev[RT_EV_JKV_EMERGENCY]);
    printf("  aspects: run to 11.8 km in %.1f s, JKV warnings %u interventions %u\n", (double)r.st->t_s,
           r.ev[RT_EV_JKV_WARNING], r.ev[RT_EV_JKV_INTERVENTION]);
}

static void t_distant(void)
{
    TRun r;
    int od = obj_at(21800000, RT_OBJ_SIG_DISTANT), a;
    topen(&r, &s_path, &s_ic, 19500.0f, 0.0f, 0);
    a = sim_signal_aspect(r.sim, (u32)od);
    ck(a == RT_ASP_ODOTA_AJA, "distant 21.8 km mirrors 23 km Aja: odota aja", a, 0);
    topen(&r, &s_path, &s_ic, 13500.0f, 0.0f, 0);   /* 23 km is 9.5 km and 4 signals away: not set */
    a = sim_signal_aspect(r.sim, (u32)od);
    ck(a == RT_ASP_ODOTA_SEIS, "distant mirrors a Seis: odota seis", a, 0);
}

static void t_ghost_sequence(void)
{
    TRun r;
    static const s32 gs[3] = { 2000000, 12000000, 20000000 };
    static const s32 ga[3] = { T0 - 60, T0 + 420, T0 + 900 };
    static const s32 gd[3] = { T0, T0 + 480, T0 + 900 };
    int o1 = sig_obj(1), o3 = sig_obj(3), i, seq[8], nseq = 0, last = -1, a;
    s32 f;
    svc_reset(500000, T0 - 100);
    svc_ghost(150, 3, gs, ga, gd);
    topen(&r, &s_path, &s_ic, 500.0f, 0.0f, &s_svc);
    ck(sim_ghost(r.sim, 0, &f, 0) == 1 && f >= 2000000 && f < 2001000, "ghost placed at 2 km at the start", f, 0);
    ck(sim_signal_aspect(r.sim, (u32)o1) == RT_ASP_SEIS, "1 km Seis: ghost in its block", sim_signal_aspect(r.sim, (u32)o1), 0);
    /* watch the 1 km signal while the ghost runs away (we stand still) */
    for (i = 0; i < 60 * 300; i++) {
        tstep(&r, 1);
        a = sim_signal_aspect(r.sim, (u32)o1);
        if (a != last && nseq < 8) { seq[nseq++] = a; last = a; }
    }
    ck(nseq >= 3 && seq[0] == RT_ASP_SEIS && seq[1] == (RT_ASP_AJA | RT_ASP_ODOTA_SEIS) &&
       seq[2] == (RT_ASP_AJA | RT_ASP_ODOTA_AJA), "1 km: Seis -> Aja odota seis -> Aja odota aja", nseq, nseq > 1 ? seq[1] : -1);
    sim_ghost(r.sim, 0, &f, 0);
    ck(f > 9000000 && f < 12000000, "ghost moved by its timetable (~10.8 km at +300 s)", f, 0);
    ck(sim_signal_aspect(r.sim, (u32)o3) != RT_ASP_SEIS, "3 km clear behind the ghost", sim_signal_aspect(r.sim, (u32)o3), 0);
    /* the ghost dwells at 12 km 420..480 s, leaves at 20 km */
    tstep(&r, 60 * 700);
    ck(sim_ghost(r.sim, 0, &f, 0) == 0 && r.ev[RT_EV_GHOST_LEAVE] == 1, "ghost left the path at its last point", f, r.ev[RT_EV_GHOST_LEAVE]);
    printf("  ghost: 1 km signal sequence");
    for (i = 0; i < nseq; i++) printf(" %02x", seq[i]);
    printf("\n");
}

static void t_ghost_blocked(void)
{
    TRun r;
    static const s32 s1[2] = { 6500000, 20000000 };      /* wants to enter in our block at T0+10 */
    static const s32 a1[2] = { T0 + 10, T0 + 600 };
    static const s32 d1[2] = { T0 + 10, T0 + 600 };
    static const s32 s2[2] = { 200000, 20000000 };       /* behind us, fast */
    static const s32 a2[2] = { T0 + 5, T0 + 400 };
    static const s32 d2[2] = { T0 + 5, T0 + 400 };
    s32 f1, f2;
    int on1, on2;
    svc_reset(6000000, T0 + 9999);
    svc_ghost(100, 2, s1, a1, d1);
    svc_ghost(100, 2, s2, a2, d2);
    topen(&r, &s_path, &s_ic, 6000.0f, 0.0f, &s_svc);
    tstep(&r, 60 * 500);
    on1 = sim_ghost(r.sim, 0, &f1, 0);
    on2 = sim_ghost(r.sim, 1, &f2, 0);
    ck(!on1, "ghost does not enter our occupied block", on1, f1);
    ck(on2 && f2 <= 5000000 - 20000 && f2 > 4500000, "ghost behind stops before the signal of our block", on2, f2);
    ck(sim_signal_aspect(r.sim, (u32)sig_obj(5)) == RT_ASP_SEIS, "5 km Seis (we occupy its block)", 0, 0);
}

static void t_departure(void)
{
    TRun r;
    int o1 = sig_obj(1), t_clear = -1, i;
    svc_reset(500000, T0 + 60);
    topen(&r, &s_path, &s_ic, 500.0f, 0.0f, &s_svc);
    ck(r.sim->depart_request == 1, "T4 sets depart_request at the departure station", r.sim->depart_request, 0);
    ck(sim_signal_aspect(r.sim, (u32)o1) == RT_ASP_SEIS, "exit signal held at Seis before departure time", 0, 0);
    for (i = 0; i < 60 * 120 && t_clear < 0; i++) {
        tstep(&r, 1);
        if (sim_signal_main(r.sim, (u32)o1) != RT_ASPECT_SEIS) t_clear = (int)r.st->step;
    }
    ck(t_clear >= 60 * 57 - 2 && t_clear <= 60 * 57 + 1, "ready early: exit clears 3 s before the departure time (T5)",
       t_clear / 60.0, 57.0);
    ck(r.ev[RT_EV_DEPARTURE_CLEARED] == 1 && r.first_arg[RT_EV_DEPARTURE_CLEARED] == 0, "departure cleared event (stop 0)",
       r.ev[RT_EV_DEPARTURE_CLEARED], 0);
    /* without the conductor's ready signal it stays red */
    svc_reset(500000, T0 + 10);
    topen(&r, &s_path, &s_ic, 500.0f, 0.0f, &s_svc);
    r.sim->depart_request = 0;
    tstep(&r, 60 * 60);
    ck(sim_signal_main(r.sim, (u32)o1) == RT_ASPECT_SEIS, "no depart_request: exit stays Seis", 0, 0);
    r.sim->depart_request = 1;
    tstep(&r, 60 * 4);
    ck(sim_signal_main(r.sim, (u32)o1) == RT_ASPECT_SEIS, "ready late: still Seis 4 s after depart_request", 0, 0);
    tstep(&r, 60 * 2);
    ck(sim_signal_main(r.sim, (u32)o1) == RT_ASPECT_AJA, "ready late: Aja after the 5 s dispatcher delay", 0, 0);
    /* ready 20 s before the departure time (mid-dwell): proceed 3 s before it, not earlier */
    svc_reset(500000, T0 + 60);
    topen(&r, &s_path, &s_ic, 500.0f, 0.0f, &s_svc);
    r.sim->depart_request = 0;
    tstep(&r, 60 * 40);
    r.sim->depart_request = 1;
    tstep(&r, 60 * 16);
    ck(sim_signal_main(r.sim, (u32)o1) == RT_ASPECT_SEIS, "ready at dep - 20 s: Seis at dep - 4 s", 0, 0);
    tstep(&r, 60 * 2);
    ck(sim_signal_main(r.sim, (u32)o1) == RT_ASPECT_AJA, "ready at dep - 20 s: Aja at dep - 2 s", 0, 0);
}

/* hand-computed permitted speed: min over targets of max(sqrt(vt^2 + 2 a (d - 3 v)), supervision) and the ceiling */
static double hand_curve(double vt_kmh, double d_m, double a)
{
    double vt = vt_kmh / 3.6;
    if (d_m < 0.0) d_m = 0.0;
    return sqrt(vt * vt + 2.0 * a * d_m) * 3.6;
}

static void t_jkv_curve(void)
{
    TRun r;
    static const s32 gs[2] = { 12000000, 12000001 };      /* ghost standing at 12 km: 11 km signal Seis */
    static const s32 ga[2] = { T0 - 100, T0 + 99999 };
    static const s32 gd[2] = { T0 + 99998, T0 + 99999 };
    RtJkvTrainData td;
    double a, v, d9, d11, p9, p11, hand, worst = 0.0;
    int n = 0;
    svc_reset(5500000, T0 - 100);
    svc_ghost(150, 2, gs, ga, gd);
    topen(&r, &s_path, &s_ic, 5500.0f, 120.0f, &s_svc);
    sim_jkv_get_train_data(r.sim, &td);
    a = rt_jkv_decel(&td);
    printf("  JKV train data: JL %d SNJ %d PIT %d PAI %d JP %d KR %d -> decel %.4f m/s2\n", (int)td.jl, (int)td.snj_kmh,
           (int)td.pit_m, (int)td.pai_t, (int)td.jp_t, (int)td.kr_pct, a);
    ck(fabs(a - 0.003 * floor((double)td.jp_t) * 100.0 / (double)td.pai_t) < 1e-4, "decel = 0.003 x brake weight %", a, 0);
    ck(td.snj_kmh == 200 && td.jl == RT_BRAKE_R, "SNJ 200 (coaches; brake weight 149 % allows 220), JL R", td.snj_kmh, td.jl);
    /* coast from 5.5 km; compare the permitted speed between 7.1 and 9.2 km with the hand calculation */
    while (r.st->s_front_mm < 9200000 && r.st->t_s < 300.0f) {
        tstep(&r, 1);
        if (r.st->s_front_mm > 7100000 && (r.st->step % 30) == 0) {
            v = r.st->speed_kmh / 3.6;
            d9 = (9300000.0 - r.st->s_front_mm) / 1000.0;
            d11 = (11000000.0 - r.st->s_front_mm) / 1000.0;
            p9 = hand_curve(60.0, d9 - 3.0 * v, a);
            p11 = hand_curve(0.0, d11 - 3.0 * v, a);
            hand = p9 < p11 ? p9 : p11;
            if (hand > 160.0) hand = 160.0;
            if (fabs(hand - r.st->jkv_permitted_kmh) > worst) worst = fabs(hand - r.st->jkv_permitted_kmh);
            n++;
        }
    }
    ck(n > 50 && worst < 0.05, "permitted speed = hand-computed braking curve (max error km/h)", worst, n);
    ck(r.st->jkv_cause == RT_JKV_CAUSE_VAIHDE && r.st->jkv_target_kmh == 60.0f, "target: vaihde 60 (Aja 35 at 9 km)",
       r.st->jkv_cause, r.st->jkv_target_kmh);
    printf("  JKV curve: %d samples, max |permitted - hand| = %.4f km/h, at 9.2 km permitted %.1f\n", n, worst,
           (double)r.st->jkv_permitted_kmh);
}

static void t_jkv_intervention(void)
{
    TRun r;
    static const s32 gs[2] = { 12000000, 12000001 };
    static const s32 ga[2] = { T0 - 100, T0 + 99999 };
    static const s32 gd[2] = { T0 + 99998, T0 + 99999 };
    float v_int = 0.0f, p_int = 0.0f, v_rel = 0.0f, p_rel = 0.0f;
    int lvl_seen = 0, i, prev = 0;
    static const s32 gs2[2] = { 19500000, 19500001 };     /* ghost standing at 19.5 km: 19 km signal Seis */
    svc_reset(16000000, T0 - 100);
    svc_ghost(150, 2, gs2, ga, gd);
    (void)gs;
    /* 150 km/h towards the Seis at 19 km: the driver does nothing until the JKV has braked once and released,
       then brakes to a stop (full service) */
    topen(&r, &s_path, &s_ic, 16000.0f, 150.0f, &s_svc);
    r.c.lever = 0.0f;
    for (i = 0; i < 60 * 200 && r.st->speed_kmh > 0.0f; i++) {
        tstep(&r, 1);
        if (r.st->jkv_level > lvl_seen) lvl_seen = r.st->jkv_level;
        if (r.st->atp_demand == RT_DEM_SERVICE && prev != RT_DEM_SERVICE && v_int == 0.0f) {
            v_int = r.st->speed_kmh; p_int = r.st->jkv_permitted_kmh;
        }
        if (r.st->atp_demand == RT_DEM_NONE && prev == RT_DEM_SERVICE && v_rel == 0.0f) {
            v_rel = r.st->speed_kmh; p_rel = r.st->jkv_permitted_kmh;
        }
        if (v_rel > 0.0f) { r.c.brake_valve = RT_BV_SERVICE; r.c.brake_reduction_bar = 1.5f; }
        prev = r.st->atp_demand;
    }
    ck(r.ev[RT_EV_JKV_WARNING] >= 1 && r.ev[RT_EV_JKV_ALARM] >= 1 && r.ev[RT_EV_JKV_INTERVENTION] >= 1,
       "warning -> alarm -> intervention", r.ev[RT_EV_JKV_WARNING], r.ev[RT_EV_JKV_INTERVENTION]);
    ck(v_int > p_int + 8.0f && v_int < p_int + 9.5f, "intervention at permitted + 8 km/h", v_int, p_int);
    ck(r.ev[RT_EV_JKV_RELEASE] >= 1 && v_rel < p_rel + 3.0f, "service brake released below the warning limit", v_rel, p_rel);
    ck(r.ev[RT_EV_JKV_INTERVENTION] == 1, "one intervention", r.ev[RT_EV_JKV_INTERVENTION], 0);
    ck(r.ev[RT_EV_JKV_EMERGENCY] == 0, "no emergency (service brake was enough)", r.ev[RT_EV_JKV_EMERGENCY], 0);
    ck(r.ev[RT_EV_SPAD] == 0 && r.st->s_front_mm < 19000000, "stopped before the Seis signal", r.st->s_front_mm, r.ev[RT_EV_SPAD]);
    printf("  intervention: at %.1f km/h (permitted %.1f), released at %.1f (permitted %.1f), %u interventions, stopped %.0f m before the signal\n",
           (double)v_int, (double)p_int, (double)v_rel, (double)p_rel, r.ev[RT_EV_JKV_INTERVENTION],
           (19000000.0 - r.st->s_front_mm) / 1000.0);
}

static void t_supervision(void)
{
    TRun r;
    static const s32 gs[2] = { 12000000, 12000001 };
    static const s32 ga[2] = { T0 - 100, T0 + 99999 };
    static const s32 gd[2] = { T0 + 99998, T0 + 99999 };
    RtJkvTrainData td;
    float p;
    /* standing 5 m before the Seis at 11 km (the JKV assumes Seis after a standstill): 10 km/h */
    svc_reset(10995000, T0 - 100);
    svc_ghost(150, 2, gs, ga, gd);
    topen(&r, &s_path, &s_ic, 10995.0f, 0.0f, &s_svc);
    tstep(&r, 2);
    ck(r.st->jkv_permitted_kmh == 10.0f && r.st->jkv_cause == RT_JKV_CAUSE_SEIS && r.st->jkv_target_kmh == 0.0f,
       "5 m before Seis: permitted = supervision 10, cause seis", r.st->jkv_permitted_kmh, r.st->jkv_cause);
    /* weak brakes (0.2 m/s2): 210 m before -> 35 floor; 190 m before -> curve (< 35, above 10) */
    svc_reset(10790000, T0 - 100);
    svc_ghost(150, 2, gs, ga, gd);
    topen(&r, &s_path, &s_ic, 10790.0f, 0.0f, &s_svc);
    sim_jkv_get_train_data(r.sim, &td);
    td.jl = RT_BRAKE_G; td.jp_t = 10;
    sim_jkv_set_train_data(r.sim, &td);
    tstep(&r, 2);
    p = r.st->jkv_permitted_kmh;
    ck(p == 35.0f && r.st->jkv_cause == RT_JKV_CAUSE_OPASTIN, "210 m before Seis: supervision 35, cause opastin", p, r.st->jkv_cause);
    svc_reset(10810000, T0 - 100);
    svc_ghost(150, 2, gs, ga, gd);
    topen(&r, &s_path, &s_ic, 10810.0f, 0.0f, &s_svc);
    sim_jkv_set_train_data(r.sim, &td);
    tstep(&r, 2);
    p = r.st->jkv_permitted_kmh;
    ck(fabs(p - hand_curve(0.0, 190.0, 0.2)) < 0.05 && p < 35.0f && p > 10.0f, "190 m before Seis: curve below 35", p,
       hand_curve(0.0, 190.0, 0.2));
    ck(r.st->jkv_cause == RT_JKV_CAUSE_SEIS && r.st->jkv_target_dist_mm == 190000, "cause seis, target 190 m", r.st->jkv_cause,
       r.st->jkv_target_dist_mm);
}

static void t_spad(void)
{
    TRun r;
    static const s32 gs[2] = { 12000000, 12000001 };
    static const s32 ga[2] = { T0 - 100, T0 + 99999 };
    static const s32 gd[2] = { T0 + 99998, T0 + 99999 };
    int i;
    /* 5 m before the Seis at 11 km at 30 km/h, already past its balise group: the JKV doesn't know -> SPAD */
    svc_reset(10995000, T0 - 100);
    svc_ghost(150, 2, gs, ga, gd);
    topen(&r, &s_path, &s_ic, 10995.0f, 30.0f, &s_svc);
    r.c.lever = 0.2f;
    tstep(&r, 60);
    ck(r.ev[RT_EV_SPAD] == 1 && r.first_arg[RT_EV_SPAD] == sig_obj(11), "SPAD event with the signal", r.ev[RT_EV_SPAD], r.first_arg[RT_EV_SPAD]);
    ck(r.ev[RT_EV_JKV_EMERGENCY] == 1 && r.first_arg[RT_EV_JKV_EMERGENCY] == 1 && r.st->atp_demand == RT_DEM_EMERGENCY,
       "SPAD -> JKV emergency", r.ev[RT_EV_JKV_EMERGENCY], r.st->atp_demand);
    r.c.lever = 0.0f;
    for (i = 0; i < 60 * 60 && r.st->speed_kmh > 0.0f; i++) tstep(&r, 1);
    r.c.jkv_ack = 1;
    tstep(&r, 60);
    ck(r.st->jkv_level == RT_JKV_EMERGENCY, "ack alone does not release a SPAD emergency", r.st->jkv_level, 0);
    r.c.jkv_ack = 0;
    sim_jkv_permit_seis(r.sim);
    tstep(&r, 2);
    ck(r.st->jkv_level != RT_JKV_EMERGENCY && r.st->atp_demand == RT_DEM_NONE && r.ev[RT_EV_JKV_EMERG_RELEASE] == 1,
       "permission releases it at standstill", r.st->jkv_level, r.st->atp_demand);
    ck(r.st->jkv_permitted_kmh <= 50.0f, "then 50 km/h until a proceed aspect", r.st->jkv_permitted_kmh, 0);
    /* permitted pass: permission first, then pass a Seis -> no SPAD */
    svc_reset(10995000, T0 - 100);
    svc_ghost(150, 2, gs, ga, gd);
    topen(&r, &s_path, &s_ic, 10995.0f, 20.0f, &s_svc);
    sim_jkv_permit_seis(r.sim);
    tstep(&r, 60);
    ck(r.ev[RT_EV_SPAD] == 0 && r.ev[RT_EV_SIG_PASSED_PERMITTED] == 1 && r.ev[RT_EV_JKV_EMERGENCY] == 0,
       "Seis passed with permission: no SPAD", r.ev[RT_EV_SPAD], r.ev[RT_EV_SIG_PASSED_PERMITTED]);
    ck(r.st->jkv_permitted_kmh <= 50.0f && r.sim->jkv.seis50, "50 km/h after the permitted pass", r.st->jkv_permitted_kmh, 0);
}

/* ---- T8: core API polish for the front end ------------------------------------------------------------ */
/* traction-blocked event when the lever is raised against an existing block (rate-limited) */
static void t8_traction_event(void)
{
    TRun r;
    u32 n0;
    topen(&r, &s_path, &s_ic, 500.0f, 0.0f, 0);
    r.c.brake_valve = RT_BV_SERVICE;
    r.c.brake_reduction_bar = 1.0f;
    tstep(&r, 60 * 10);
    ck((r.st->trac_block & RT_TB_BRAKE) != 0 && r.ev[RT_EV_TRACTION_BLOCKED] == 0,
       "T8: brake applied, lever 0: blocked, no event", r.st->trac_block, r.ev[RT_EV_TRACTION_BLOCKED]);
    r.c.lever = 0.1f;
    tstep(&r, 1);
    ck(r.ev[RT_EV_TRACTION_BLOCKED] == 1 && (r.first_arg[RT_EV_TRACTION_BLOCKED] & RT_TB_BRAKE),
       "T8: lever raised against the brake -> event with the block bits", r.ev[RT_EV_TRACTION_BLOCKED],
       r.first_arg[RT_EV_TRACTION_BLOCKED]);
    tstep(&r, 12);
    r.c.lever = 0.2f;                               /* next notch 0.2 s later: rate-limited */
    tstep(&r, 12);
    ck(r.ev[RT_EV_TRACTION_BLOCKED] == 1, "T8: second notch within 1 s: no new event", r.ev[RT_EV_TRACTION_BLOCKED], 1);
    tstep(&r, 60 * 3);
    ck(r.ev[RT_EV_TRACTION_BLOCKED] == 1, "T8: lever held up: no repeats", r.ev[RT_EV_TRACTION_BLOCKED], 1);
    r.c.lever = 0.3f;                               /* raised again after > 1 s */
    tstep(&r, 1);
    ck(r.ev[RT_EV_TRACTION_BLOCKED] == 2, "T8: raised again after 1 s: event", r.ev[RT_EV_TRACTION_BLOCKED], 2);
    r.c.lever = 0.0f;
    tstep(&r, 90);
    r.c.lever = 0.1f;                               /* a new press from 0 */
    tstep(&r, 1);
    ck(r.ev[RT_EV_TRACTION_BLOCKED] == 3, "T8: new press from 0: event", r.ev[RT_EV_TRACTION_BLOCKED], 3);
    /* brake released while the lever is up: no block, traction comes, no more events */
    n0 = r.ev[RT_EV_TRACTION_BLOCKED];
    r.c.brake_valve = RT_BV_RELEASE;
    r.c.brake_reduction_bar = 0.0f;
    tstep(&r, 60 * 15);
    ck(r.ev[RT_EV_TRACTION_BLOCKED] == n0 && r.st->trac_block == 0 && r.st->te_kn > 1.0f,
       "T8: brake released: traction, no event", r.ev[RT_EV_TRACTION_BLOCKED], r.st->te_kn);
}

/* sim_can_request_seis_permit / sim_seis_permit_why_not */
static void t8_permit_query(void)
{
    TRun r;
    static const s32 gs[2] = { 12000000, 12000001 };
    static const s32 ga[2] = { T0 - 100, T0 + 99999 };
    static const s32 gd[2] = { T0 + 99998, T0 + 99999 };
    int i;
    /* stopped 200 m before the Seis at 11 km (ghost in the block beyond) */
    svc_reset(10800000, T0 - 100);
    svc_ghost(150, 2, gs, ga, gd);
    topen(&r, &s_path, &s_ic, 10800.0f, 0.0f, &s_svc);
    tstep(&r, 60);
    ck(r.st->sig_next_aspect == RT_ASPECT_SEIS && sim_can_request_seis_permit(r.sim) == RT_PERMIT_AT_SEIS &&
       sim_seis_permit_why_not(r.sim) == RT_PERMIT_WHY_OK, "T8: stopped 200 m before Seis: permit meaningful",
       sim_can_request_seis_permit(r.sim), sim_seis_permit_why_not(r.sim));
    sim_jkv_permit_seis(r.sim);
    ck(sim_can_request_seis_permit(r.sim) == RT_PERMIT_NO && sim_seis_permit_why_not(r.sim) == RT_PERMIT_WHY_PENDING,
       "T8: permission pending: not again", sim_can_request_seis_permit(r.sim), sim_seis_permit_why_not(r.sim));
    /* stopped 1000 m before it: too far */
    svc_reset(10000000, T0 - 100);
    svc_ghost(150, 2, gs, ga, gd);
    topen(&r, &s_path, &s_ic, 10000.0f, 0.0f, &s_svc);
    tstep(&r, 60);
    ck(sim_can_request_seis_permit(r.sim) == RT_PERMIT_NO && sim_seis_permit_why_not(r.sim) == RT_PERMIT_WHY_NO_SEIS,
       "T8: Seis 1000 m ahead: no permit", sim_can_request_seis_permit(r.sim), sim_seis_permit_why_not(r.sim));
    /* moving towards it */
    svc_reset(10800000, T0 - 100);
    svc_ghost(150, 2, gs, ga, gd);
    topen(&r, &s_path, &s_ic, 10800.0f, 20.0f, &s_svc);
    tstep(&r, 2);
    ck(sim_can_request_seis_permit(r.sim) == RT_PERMIT_NO && sim_seis_permit_why_not(r.sim) == RT_PERMIT_WHY_MOVING,
       "T8: moving: no permit", sim_can_request_seis_permit(r.sim), sim_seis_permit_why_not(r.sim));
    /* stopped before a proceed aspect (no service: routes set at once) */
    topen(&r, &s_path, &s_ic, 700.0f, 0.0f, 0);
    tstep(&r, 60);
    ck(r.st->sig_next_aspect != RT_ASPECT_SEIS && sim_can_request_seis_permit(r.sim) == RT_PERMIT_NO &&
       sim_seis_permit_why_not(r.sim) == RT_PERMIT_WHY_NO_SEIS, "T8: next signal Aja: no permit",
       r.st->sig_next_aspect, sim_can_request_seis_permit(r.sim));
    /* SPAD stop: the permission is what releases the emergency */
    svc_reset(10995000, T0 - 100);
    svc_ghost(150, 2, gs, ga, gd);
    topen(&r, &s_path, &s_ic, 10995.0f, 30.0f, &s_svc);
    r.c.lever = 0.2f;
    tstep(&r, 60);
    r.c.lever = 0.0f;
    for (i = 0; i < 60 * 60 && r.st->speed_kmh > 0.0f; i++) tstep(&r, 1);
    tstep(&r, 5);
    ck(r.ev[RT_EV_SPAD] == 1 && sim_can_request_seis_permit(r.sim) == RT_PERMIT_AFTER_SPAD,
       "T8: stopped after a SPAD: permit meaningful", r.ev[RT_EV_SPAD], sim_can_request_seis_permit(r.sim));
}

/* jkv_sig_known: unknown after a stop until the next info point; stale when the signal changes after the read */
static void t8_sig_known(void)
{
    TRun r;
    static const s32 gs[2] = { 12000000, 12000001 };
    static const s32 ga[2] = { T0 - 100, T0 + 101 };
    static const s32 gd[2] = { T0 + 100, T0 + 101 };
    int i, cleared_unknown = 0, known_at = -1;
    /* departure from 500 m: exit signal at 1 km clears, the JKV still assumes Seis until the group at 990 m */
    svc_reset(500000, T0 + 10);
    topen(&r, &s_path, &s_ic, 500.0f, 0.0f, &s_svc);
    ck(r.st->jkv_on && r.st->jkv_sig_known == RT_JKV_SIG_UNKNOWN, "T8: standing at the start: JKV signal unknown",
       r.st->jkv_on, r.st->jkv_sig_known);
    tstep(&r, 60 * 12);
    ck(r.st->sig_next_aspect == RT_ASPECT_AJA && r.st->jkv_sig_known == RT_JKV_SIG_UNKNOWN && r.st->jkv_cause != RT_JKV_CAUSE_NONE,
       "T8: exit cleared, JKV still assumes Seis (unknown, target shown)", r.st->sig_next_aspect, r.st->jkv_sig_known);
    for (i = 0; i < 60 * 240 && r.st->s_front_mm < 1005000; i++) {
        tdrive(&r, 160.0f);
        tstep(&r, 1);
        if (r.st->s_front_mm < 989000 && r.st->speed_kmh > 0.0f && r.st->jkv_sig_known == RT_JKV_SIG_UNKNOWN) cleared_unknown = 1;
        if (known_at < 0 && r.st->jkv_sig_known == RT_JKV_SIG_KNOWN) known_at = r.st->s_front_mm;
    }
    ck(cleared_unknown, "T8: creeping to the group: still unknown", cleared_unknown, 0);
    ck(known_at >= 990000 && known_at < 991000, "T8: known once the group at 990 m is read", known_at / 1000.0, 990.0);
    ck(r.ev[RT_EV_JKV_INTERVENTION] == 0 && r.ev[RT_EV_JKV_EMERGENCY] == 0, "T8: creeping driver: no JKV brake",
       r.ev[RT_EV_JKV_INTERVENTION], r.ev[RT_EV_JKV_EMERGENCY]);
    /* moving: read Seis at 11 km at the 8990 m group, then the ghost leaves and the signal clears: stale */
    svc_reset(8500000, T0 - 100);
    svc_ghost(150, 2, gs, ga, gd);
    topen(&r, &s_path, &s_ic, 8500.0f, 40.0f, &s_svc);
    tstep(&r, 2);
    ck(r.st->jkv_sig_known == RT_JKV_SIG_UNKNOWN, "T8: started moving, no info point read yet: unknown", r.st->jkv_sig_known, 0);
    tstep(&r, 60 * 60);
    ck(r.st->s_front_mm > 9000000 && r.st->sig_next_aspect == RT_ASPECT_SEIS && r.st->jkv_sig_known == RT_JKV_SIG_KNOWN,
       "T8: past the 9 km signal: Seis at 11 km known", r.st->s_front_mm / 1000.0, r.st->jkv_sig_known);
    tstep(&r, 60 * 55);
    ck(r.st->s_front_mm < 10900000 && r.st->sig_next_aspect != RT_ASPECT_SEIS && r.st->jkv_sig_known == RT_JKV_SIG_STALE,
       "T8: signal cleared after the read: stale", r.st->s_front_mm / 1000.0, r.st->jkv_sig_known);
}

/* T9: HELPFUL info mode: the JKV knows every signal change at once, no assumed Seis after a stop */
static void t9_helpful(void)
{
    TRun r;
    static const s32 gs[2] = { 12000000, 12000001 };
    static const s32 ga[2] = { T0 - 100, T0 + 101 };
    static const s32 gd[2] = { T0 + 100, T0 + 101 };
    int i, slow_after_clear = 0, unknown_moving = 0;
    float v900 = 0.0f, perm_real;
    /* default after sim_create: REALISTIC */
    svc_reset(500000, T0 + 10);
    topen(&r, &s_path, &s_ic, 500.0f, 0.0f, &s_svc);
    ck(sim_jkv_mode(r.sim) == RT_JKV_MODE_REALISTIC, "T9: default JKV mode realistic", sim_jkv_mode(r.sim), 0);
    /* departure from 500 m (exit signal at 1 km clears after ~10 s): no creeping to the 990 m group */
    sim_jkv_set_mode(r.sim, RT_JKV_MODE_HELPFUL);
    ck(sim_jkv_mode(r.sim) == RT_JKV_MODE_HELPFUL, "T9: mode set to helpful", sim_jkv_mode(r.sim), 1);
    tstep(&r, 1);
    ck(r.st->jkv_on && r.st->sig_next_aspect == RT_ASPECT_SEIS && r.st->jkv_sig_known == RT_JKV_SIG_KNOWN,
       "T9 helpful: standing at the start, exit Seis known", r.st->sig_next_aspect, r.st->jkv_sig_known);
    tstep(&r, 60 * 12);
    ck(r.st->sig_next_aspect == RT_ASPECT_AJA && r.st->jkv_sig_known == RT_JKV_SIG_KNOWN && r.st->jkv_cause == RT_JKV_CAUSE_NONE
       && r.st->jkv_permitted_kmh > 100.0f, "T9 helpful: exit cleared -> known at once, no target, permitted up",
       r.st->jkv_sig_known, r.st->jkv_permitted_kmh);
    for (i = 0; i < 60 * 240 && r.st->s_front_mm < 1005000; i++) {
        tdrive(&r, 160.0f);
        tstep(&r, 1);
        if (r.st->s_front_mm > 700000 && r.st->s_front_mm < 989000 && r.st->jkv_permitted_kmh < 40.0f) slow_after_clear = 1;
        if (r.st->speed_kmh > 0.0f && r.st->jkv_sig_known != RT_JKV_SIG_KNOWN) unknown_moving = 1;
        if (v900 == 0.0f && r.st->s_front_mm >= 900000) v900 = r.st->speed_kmh;
    }
    ck(!slow_after_clear && !unknown_moving && v900 > 40.0f, "T9 helpful: no creep after the stop (speed at 900 m)",
       v900, slow_after_clear);
    ck(r.ev[RT_EV_JKV_INTERVENTION] == 0 && r.ev[RT_EV_JKV_EMERGENCY] == 0, "T9 helpful: no JKV brake",
       r.ev[RT_EV_JKV_INTERVENTION], r.ev[RT_EV_JKV_EMERGENCY]);
    /* moving: Seis at 11 km (ghost ahead) clears while we approach: realistic keeps the stale Seis target, helpful
       releases it at once */
    svc_reset(8500000, T0 - 100);
    svc_ghost(150, 2, gs, ga, gd);
    topen(&r, &s_path, &s_ic, 8500.0f, 40.0f, &s_svc);
    tstep(&r, 60 * 60 + 60 * 55 + 2);
    perm_real = r.st->jkv_permitted_kmh;
    ck(r.st->jkv_sig_known == RT_JKV_SIG_STALE && r.st->jkv_cause != RT_JKV_CAUSE_NONE,
       "T9 realistic: cleared signal still a target (stale)", r.st->jkv_sig_known, perm_real);
    svc_reset(8500000, T0 - 100);
    svc_ghost(150, 2, gs, ga, gd);
    topen(&r, &s_path, &s_ic, 8500.0f, 40.0f, &s_svc);
    sim_jkv_set_mode(r.sim, RT_JKV_MODE_HELPFUL);
    tstep(&r, 2);
    ck(r.st->jkv_sig_known == RT_JKV_SIG_KNOWN, "T9 helpful: moving, nothing read yet: still known", r.st->jkv_sig_known, 1);
    tstep(&r, 60 * 60);
    ck(r.st->sig_next_aspect == RT_ASPECT_SEIS && r.st->jkv_cause != RT_JKV_CAUSE_NONE,
       "T9 helpful: Seis at 11 km is a target", r.st->sig_next_aspect, r.st->jkv_cause);
    tstep(&r, 60 * 55);
    ck(r.st->s_front_mm < 10900000 && r.st->sig_next_aspect != RT_ASPECT_SEIS && r.st->jkv_sig_known == RT_JKV_SIG_KNOWN
       && r.st->jkv_cause == RT_JKV_CAUSE_NONE && r.st->jkv_permitted_kmh > perm_real + 10.0f,
       "T9 helpful: signal cleared -> target released at once (permitted vs realistic)",
       r.st->jkv_sig_known, r.st->jkv_permitted_kmh);
}

static void t_unequipped(void)
{
    TRun r;
    RtSpeedSeg sp;
    RtGradeSeg gr;
    RtCurveSeg cu;
    RtPath p;
    memset(&sp, 0, sizeof(sp)); memset(&gr, 0, sizeof(gr)); memset(&cu, 0, sizeof(cu));
    sp.kmh[RT_SPD_LOCO] = 200;
    memset(&p, 0, sizeof(p));
    p.length_mm = 20 * KM; p.n_speed = 1; p.speed = &sp; p.n_grade = 1; p.grade = &gr; p.n_curve = 1; p.curve = &cu;
    topen(&r, &p, &s_ic, 1000.0f, 150.0f, 0);
    tstep(&r, 60);
    ck(r.st->jkv_on == 0 && r.st->jkv_permitted_kmh == 80.0f && r.st->atp_demand == RT_DEM_NONE,
       "no balise groups: JKV off, 80 km/h rule shown, no intervention", r.st->jkv_on, r.st->jkv_permitted_kmh);
}

/* ---- real path smoke: IC 93 HKI -> ~8 km with its service (ghosts, PSL stop, T4's doors), a simple driver ---- */
static float drv_brake_speed(float d_m, float a)
{
    float v;
    if (d_m <= 0.0f) return 0.0f;
    v = (float)sqrt(2.0 * a * d_m) * 3.6f;
    return v;
}

static void t_real_smoke(void)
{
    char p[600], names[RT_MAX_VEH][RT_NAME_LEN];
    const char *sid;
    u32 len;
    char *data;
    static RtPath path;
    static RtService svc;
    static RtConsistDef c;
    static u8 svc_mem[256 * 1024];
    RtArena sa;
    TRun r;
    int i, n, err, stopped_at_psl = 0, moved = 0, last_asp = -1;
    float vmax = 0.0f, vmax_seen = 0.0f;
    u32 idle = 0;
    memset(&r, 0, sizeof(r));
    r.a.base = s_mem; r.a.size = sizeof(s_mem);
    sid = getenv("T3SVC") ? getenv("T3SVC") : "ic93_20261124";   /* manual: another service */
    sprintf(p, "%s/../services/%s.rrp", s_stock, sid);
    data = read_all(p, &len);
    if (!data) { printf("  real smoke: %s missing, skipped\n", p); return; }
    err = rt_path_load(data, len, &r.a, &path);
    free(data);
    ck(err == RT_LOAD_OK, "ic93 path loads", err, 0);
    sprintf(p, "%s/../services/%s.svc", s_stock, sid);
    data = read_all(p, &len);
    sa.base = svc_mem; sa.size = sizeof(svc_mem); sa.used = 0;
    err = data ? rt_svc_load(data, len, &sa, &svc) : -99;
    memset(&c, 0, sizeof(c));
    n = err == 0 ? rt_composition_parse(svc.composition, svc.lead, names, RT_MAX_VEH, &vmax) : 0;
    free(data);
    ck(err == 0 && n > 0, "ic93 service + composition", err, n);
    strcpy(c.name, "ic93");
    c.speed_class = RT_SPD_LOCO;
    c.load = 0.4f;
    c.n = n;
    for (i = 0; i < n; i++) {
        strcpy(c.file[i], names[i]);
        if (!load_vehicle(names[i], &c.veh[i]) && !load_vehicle(rt_stock_fallback(names[i]), &c.veh[i])) {
            printf("FAIL (signal): vehicle %s\n", names[i]); s_fail++; return;
        }
    }
    rt_consist_cap_vmax(&c, vmax);
    {
        RtSimOptions o;
        sim_default_options(&o);
        o.start_front_mm = svc.start_s;
        r.sim = sim_create(&r.a, &path, &c, &o);
    }
    if (!r.sim) { printf("FAIL (signal): sim_create ic93\n"); s_fail++; return; }
    sim_set_service(r.sim, &svc);
    rt_controls_default(&r.c);
    r.st = sim_state(r.sim);
    /* driver: follows JKV permitted - 5, stops for Seis 30 m before the signal and at the stop marks,
       releases the doors, departs on a proceed aspect; presses the vigilance key every 20 s */
    {
        s32 until = getenv("T3FULL") ? svc.end_s - 1000000 : 8000000;     /* T3FULL=1: the whole run (manual) */
    for (i = 0; i < 60 * 6000 && r.st->s_front_mm < until; i++) {
        const RtSimState *st = r.st;
        float want = st->jkv_permitted_kmh - 5.0f, a = 0.35f, d, err2;
        if (st->sig_next_obj >= 0 && st->sig_next_aspect == RT_ASPECT_SEIS) {
            d = (float)(st->sig_next_dist_mm - 30000) * 0.001f;
            want = rt_minf(want, drv_brake_speed(d, a));
        }
        if (st->next_stop_idx >= 0 && svc.stop[st->next_stop_idx].kind != RT_STOP_PASS && st->svc_phase == RT_SVP_RUN) {
            d = (float)st->next_stop_dist_mm * 0.001f;
            d = d - 10.0f;
            if (d > -40.0f) want = rt_minf(want, drv_brake_speed(d, 0.3f));
        }
        if (st->svc_phase == RT_SVP_STOPPED || st->svc_phase == RT_SVP_DWELL) want = 0.0f;
        if (want < 0.0f) want = 0.0f;
        err2 = want - st->speed_kmh;
        r.c.brake_valve = RT_BV_RUNNING;
        r.c.brake_reduction_bar = 0.0f;
        if (want < 0.5f && st->speed_kmh < 8.0f) {
            r.c.lever = 0.0f; r.c.brake_valve = RT_BV_SERVICE; r.c.brake_reduction_bar = 0.8f;
        } else if (err2 > 1.0f) r.c.lever = rt_minf(1.0f, err2 * 0.1f);
        else if (err2 < -1.0f) {
            r.c.lever = rt_maxf(-1.0f, err2 * 0.2f);
            if (err2 < -4.0f) { r.c.brake_valve = RT_BV_SERVICE; r.c.brake_reduction_bar = rt_minf(1.5f, -err2 * 0.08f); }
        } else r.c.lever = 0.0f;
        if (st->atp_demand != RT_DEM_NONE) r.c.lever = 0.0f;
        /* doors at a stop */
        if (st->svc_phase == RT_SVP_STOPPED && st->doors == RT_DOORS_CLOSED)
            r.c.doors = (u8)(st->next_stop_side == RT_SIDE_RIGHT ? RT_DOORCMD_RIGHT : RT_DOORCMD_LEFT);
        else r.c.doors = RT_DOORCMD_NONE;           /* T19: one-step door commands */
        if (st->svc_phase == RT_SVP_DWELL && st->next_stop_idx == 1) stopped_at_psl = 1;
        idle++;
        r.c.vigilance_ack = (u8)((idle % 1200) < 30);
        tstep(&r, 1);
        if (st->speed_kmh > vmax_seen) vmax_seen = st->speed_kmh;
        if (st->speed_kmh > 0.0f) moved = 1;
        if (getenv("T3FULL") && st->sig_next_aspect != last_asp) {
            last_asp = st->sig_next_aspect;
            printf("    t=%6.0f s=%7.3f km v=%5.1f next sig obj %d at %5.0f m: %s (%s)  JKV P=%5.1f tgt %3.0f@%5d m cause %d\n",
                   (double)st->t_s, (double)st->s_front_mm * 1e-6, (double)st->speed_kmh, (int)st->sig_next_obj,
                   (double)st->sig_next_dist_mm * 0.001, last_asp == 0 ? "SEIS" : last_asp == 1 ? "AJA35" : "AJA",
                   st->sig_next_obj >= 0 ? path.str[path.obj[st->sig_next_obj].name] : "-",
                   (double)st->jkv_permitted_kmh, (double)st->jkv_target_kmh, (int)(st->jkv_target_dist_mm / 1000), (int)st->jkv_cause);
        }
    }
    }
    printf("  real smoke ic93: t=%.0f s (clock %02u:%02u:%02u) s=%.2f km, vmax %.1f, signals passed %u, SPAD %u, "
           "JKV info %u warn %u int %u emerg %u, ghosts in %u out %u, departures cleared %u, hash %08x\n",
           (double)r.st->t_s, r.st->clock_s / 3600, (r.st->clock_s / 60) % 60, r.st->clock_s % 60,
           (double)r.st->s_front_mm * 1e-6, (double)vmax_seen, r.ev[RT_EV_SIG_PASSED], r.ev[RT_EV_SPAD],
           r.ev[RT_EV_JKV_INFO], r.ev[RT_EV_JKV_WARNING], r.ev[RT_EV_JKV_INTERVENTION], r.ev[RT_EV_JKV_EMERGENCY],
           r.ev[RT_EV_GHOST_ENTER], r.ev[RT_EV_GHOST_LEAVE], r.ev[RT_EV_DEPARTURE_CLEARED], r.st->hash);
    ck(moved && r.st->s_front_mm >= 8000000, "ic93: drove past 8 km", r.st->s_front_mm, r.st->t_s);
    ck(r.ev[RT_EV_SPAD] == 0 && r.ev[RT_EV_JKV_EMERGENCY] == 0, "ic93: no SPAD, no JKV emergency", r.ev[RT_EV_SPAD],
       r.ev[RT_EV_JKV_EMERGENCY]);
    ck(r.ev[RT_EV_DEPARTURE_CLEARED] >= 2 && stopped_at_psl, "ic93: departures at HKI and PSL cleared", r.ev[RT_EV_DEPARTURE_CLEARED], stopped_at_psl);
    ck(r.ev[RT_EV_JKV_INFO] > 10, "ic93: balise info read", r.ev[RT_EV_JKV_INFO], 0);
}

int test_signal_all(const char *stock_dir, int *pass, int *fail)
{
    s_pass = 0; s_fail = 0;
    if (stock_dir) s_stock = stock_dir;
    if (!load_consist_file("ic_sr2_7ed", &s_ic)) { printf("FAIL (signal): consist\n"); *fail += 1; return 1; }
    build_path();
    printf("\nT3 signal / JKV tests:\n");
    t_aspects();
    t_distant();
    t_ghost_sequence();
    t_ghost_blocked();
    t_departure();
    t_jkv_curve();
    t_jkv_intervention();
    t_supervision();
    t_spad();
    t_unequipped();
    t8_traction_event();   /* T8 */
    t8_permit_query();
    t8_sig_known();
    t9_helpful();
    t_real_smoke();
    printf("T3: %d passed, %d failed\n", s_pass, s_fail);
    *pass += s_pass;
    *fail += s_fail;
    return s_fail;
}
