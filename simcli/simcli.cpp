/* simcli.cpp - headless Rata driver: path + consist + input script -> CSV log + summary + replay hash. (T2)

   simcli -path test:mixed -consist ../data/stock/ic_sr2_7ed.txt -script scripts/accel.txt
          [-stock DIR] [-csv out.csv] [-every N] [-tmax S] [-start M] [-v0 KMH] [-rail dry|wet|leaves|snow]
          [-events] [-hash] [-cold]
   -cold:    start with the pantograph down, main breaker open, MR 7.5 bar (script raises them)
   -path:    test:NAME (synthetic, core/tests/test_paths.cpp) or a baked .rrp file (load_path(), T1's loader)
   -stock:   folder of the vehicle files (default: the consist file's folder)
   -every:   CSV row every N steps (default 30 = 0.5 s)
   -trace:   write the hashed state bits every step (diff two builds' traces to find a divergence)
   -hash:    print only "hash XXXXXXXX" (for comparing builds)
   -events:  print sim events as they happen
   -svc:     (T4) a baked service .svc: loads its .rrp (same folder), builds the consist from the composition
             line (stock files from -stock, default ../stock next to the .svc; -consist overrides), places the
             train at the start, sets the service (clock, stops, doors, vigilance, scoring, signals, ghosts).
             The run ends when the service is over (complete or failed); -tmax default 7200 s.
   -autopilot: (T4) rt_autopilot drives (a -script is optional then)
   -report:  (T4) print the report card at the end;  -summary FILE: per-stop + penalty CSV summary
   -jkv realistic|helpful: (T9) JKV information mode (sim_jkv_set_mode), default realistic

   Script: one line per action, fired in order; a line fires when all its conditions hold (and the previous line
   has fired). '#' comments. Conditions: t=S (time >= S), v>=K / v<=K (km/h), s>=M (front position m),
   d>=M (distance travelled m), after=S (S seconds after the previous line fired), stop (standstill after
   moving). Actions: lever=X (-1..1), brake=release|running|
   lap|service:R|full|emergency, loco=X (0..1), panto=0|1, mb=0|1, rev=F|N|R, sand=0|1, horn=off|high|low,
   atp=none|service|emergency, vigil=none|service|emergency, doors=0|1, mark=NAME, end;
   T22: bh=X (dual control brake handle 0..1), tilt=0|1 (tilt system failure / back).
   Example:  t=0 lever=1
             v>=100 mark=v100
             v>=160 mark=v160 lever=0 brake=emergency
             stop mark=stopped end
*/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _MSC_VER
#include <float.h>
#endif
#include "../core/rt_sim.h"
#include "../core/rt_train.h"
#include "../core/rt_pathload.h"
#include "../core/tests/test_paths.h"
#include "../core/rt_svc.h"          /* T4: -svc */
#include "../core/rt_service.h"
#include "../core/rt_score.h"
#include "../core/rt_autopilot.h"

#define ARENA_BYTES (8u * 1024u * 1024u)
#define MAX_LINES   256
#define MAX_MARKS   64

static u8 g_arena_mem[ARENA_BYTES];

/* ---- script --------------------------------------------------------------------------------------- */
enum { C_T, C_VGE, C_VLE, C_SGE, C_DGE, C_STOP, C_AFTER };
typedef struct Cond { int kind; float val; } Cond;
typedef struct Line {
    int  ncond; Cond cond[4];
    char act[256];             /* action tokens, applied when it fires */
    int  lineno;
} Line;
typedef struct Mark { char name[32]; float t, s_m, d_m, v_kmh; } Mark;

static Line g_lines[MAX_LINES];
static int  g_nlines;
static Mark g_marks[MAX_MARKS];
static int  g_nmarks;

static char *read_file(const char *path, u32 *len)
{
    FILE *f = fopen(path, "rb");
    long n;
    char *buf;
    if (!f) return 0;
    fseek(f, 0, SEEK_END); n = ftell(f); fseek(f, 0, SEEK_SET);
    buf = (char *)malloc((size_t)n + 1);
    if (!buf) { fclose(f); return 0; }
    if (fread(buf, 1, (size_t)n, f) != (size_t)n) { fclose(f); free(buf); return 0; }
    buf[n] = 0;
    fclose(f);
    *len = (u32)n;
    return buf;
}

static int parse_script(const char *text)
{
    const char *p = text;
    int lineno = 0;
    g_nlines = 0;
    while (*p) {
        char line[512], *tok;
        int n = 0;
        Line *L;
        lineno++;
        while (*p && *p != '\n' && n < 511) { line[n++] = *p++; }
        line[n] = 0;
        while (*p && *p != '\n') p++;
        if (*p == '\n') p++;
        if (strchr(line, '#')) *strchr(line, '#') = 0;
        if (g_nlines >= MAX_LINES) { fprintf(stderr, "script: too many lines\n"); return 0; }
        L = &g_lines[g_nlines];
        memset(L, 0, sizeof(*L));
        L->lineno = lineno;
        for (tok = strtok(line, " \t\r"); tok; tok = strtok(0, " \t\r")) {
            Cond c;
            int is_cond = 1;
            c.val = 0.0f;
            if (strncmp(tok, "t=", 2) == 0) { c.kind = C_T; rt_parse_float(tok + 2, &c.val); }
            else if (strncmp(tok, "v>=", 3) == 0) { c.kind = C_VGE; rt_parse_float(tok + 3, &c.val); }
            else if (strncmp(tok, "v<=", 3) == 0) { c.kind = C_VLE; rt_parse_float(tok + 3, &c.val); }
            else if (strncmp(tok, "s>=", 3) == 0) { c.kind = C_SGE; rt_parse_float(tok + 3, &c.val); }
            else if (strncmp(tok, "d>=", 3) == 0) { c.kind = C_DGE; rt_parse_float(tok + 3, &c.val); }
            else if (strncmp(tok, "after=", 6) == 0) { c.kind = C_AFTER; rt_parse_float(tok + 6, &c.val); }
            else if (strcmp(tok, "stop") == 0) c.kind = C_STOP;
            else is_cond = 0;
            if (is_cond) {
                if (L->ncond < 4) L->cond[L->ncond++] = c;
            } else {
                if (strlen(L->act) + strlen(tok) + 2 < sizeof(L->act)) { strcat(L->act, tok); strcat(L->act, " "); }
            }
        }
        if (L->ncond || L->act[0]) g_nlines++;
    }
    return 1;
}

static float g_last_fire;   /* time the previous line fired (for after=S) */

static int cond_ok(const Cond *c, const RtSimState *st, int moved)
{
    float dt_since;
    switch (c->kind) {
    case C_AFTER: dt_since = st->t_s - g_last_fire; return dt_since >= c->val;
    case C_T:   return st->t_s >= c->val;
    case C_VGE: return st->speed_kmh >= c->val;
    case C_VLE: return st->speed_kmh <= c->val;
    case C_SGE: return (float)(st->s_front_mm / 1000) >= c->val;
    case C_DGE: return (float)(st->odo_mm / 1000) >= c->val;
    case C_STOP: return moved && st->v_ms == 0.0f;
    }
    return 0;
}

static int demand_level(const char *v)
{
    if (strcmp(v, "service") == 0) return RT_DEM_SERVICE;
    if (strcmp(v, "emergency") == 0) return RT_DEM_EMERGENCY;
    return RT_DEM_NONE;
}

/* apply one line's actions; returns 1 if it contains "end" */
static int apply_actions(const Line *L, RtControls *c, RtSim *sim)
{
    char buf[256], *tok;
    int end = 0;
    const RtSimState *st = sim_state(sim);
    strcpy(buf, L->act);
    for (tok = strtok(buf, " "); tok; tok = strtok(0, " ")) {
        char *eq = strchr(tok, '='), *val;
        float f = 0.0f;
        if (strcmp(tok, "end") == 0) { end = 1; continue; }
        if (!eq) { fprintf(stderr, "script line %d: bad token '%s'\n", L->lineno, tok); continue; }
        *eq = 0; val = eq + 1;
        rt_parse_float(val, &f);
        if (strcmp(tok, "lever") == 0) c->lever = f;
        else if (strcmp(tok, "bh") == 0) c->brake_handle = f;          /* T22: dual control brake handle 0..1 */
        else if (strcmp(tok, "tilt") == 0) sim_set_tilt(sim, f != 0.0f);   /* T22: tilt=0 = tilt failure */
        else if (strcmp(tok, "loco") == 0) c->loco_brake = f;
        else if (strcmp(tok, "panto") == 0) c->panto_up = (u8)(f != 0.0f);
        else if (strcmp(tok, "mb") == 0) c->main_breaker = (u8)(f != 0.0f);
        else if (strcmp(tok, "sand") == 0) c->sander = (u8)(f != 0.0f);
        else if (strcmp(tok, "doors") == 0) sim_set_doors(sim, f != 0.0f);
        else if (strcmp(tok, "rev") == 0) c->reverser = val[0] == 'R' ? RT_REV_R : val[0] == 'N' ? RT_REV_N : RT_REV_F;
        else if (strcmp(tok, "horn") == 0) c->horn = (u8)(strcmp(val, "high") == 0 ? RT_HORN_HIGH : strcmp(val, "low") == 0 ? RT_HORN_LOW : RT_HORN_OFF);
        else if (strcmp(tok, "atp") == 0) sim_set_demand(sim, RT_DSRC_ATP, demand_level(val));
        else if (strcmp(tok, "vigil") == 0) sim_set_demand(sim, RT_DSRC_VIGIL, demand_level(val));
        else if (strcmp(tok, "brake") == 0) {
            if (strcmp(val, "release") == 0) c->brake_valve = RT_BV_RELEASE;
            else if (strcmp(val, "running") == 0) c->brake_valve = RT_BV_RUNNING;
            else if (strcmp(val, "lap") == 0) c->brake_valve = RT_BV_LAP;
            else if (strcmp(val, "emergency") == 0) c->brake_valve = RT_BV_EMERGENCY;
            else if (strcmp(val, "full") == 0) { c->brake_valve = RT_BV_SERVICE; c->brake_reduction_bar = RT_BP_FULL_RED; }
            else if (strncmp(val, "service", 7) == 0) {
                c->brake_valve = RT_BV_SERVICE;
                c->brake_reduction_bar = 0.5f;
                if (val[7] == ':') rt_parse_float(val + 8, &c->brake_reduction_bar);
            } else fprintf(stderr, "script line %d: bad brake '%s'\n", L->lineno, val);
        } else if (strcmp(tok, "mark") == 0) {
            if (g_nmarks < MAX_MARKS) {
                Mark *m = &g_marks[g_nmarks++];
                strncpy(m->name, val, sizeof(m->name) - 1);
                m->name[sizeof(m->name) - 1] = 0;
                m->t = st->t_s; m->s_m = (float)st->s_front_mm * 0.001f;
                m->d_m = (float)st->odo_mm * 0.001f; m->v_kmh = st->speed_kmh;
            }
        } else fprintf(stderr, "script line %d: unknown key '%s'\n", L->lineno, tok);
    }
    return end;
}

/* ---- path and consist loading ---------------------------------------------------------------------- */
/* The one place that knows path sources: test:NAME (synthetic) or a baked .rrp (T1's rt_path_load). */
static int load_path(const char *spec, RtArena *a, RtPath *p)
{
    u32 n;
    char *data;
    int err;
    if (strncmp(spec, "test:", 5) == 0) {
        if (rt_test_path(spec + 5, a, p)) return 1;
        fprintf(stderr, "unknown test path '%s' (%s)\n", spec + 5, rt_test_path_names());
        return 0;
    }
    data = read_file(spec, &n);
    if (!data) { fprintf(stderr, "can't read path %s\n", spec); return 0; }
    err = rt_path_load(data, n, a, p);       /* copies everything into the arena */
    free(data);
    if (err != RT_LOAD_OK) { fprintf(stderr, "path %s: %s\n", spec, rt_load_errstr(err)); return 0; }
    return 1;
}

static int load_consist(const char *file, const char *stock_dir, RtConsistDef *c)
{
    u32 len;
    char *text = read_file(file, &len), dir[512], path[600];
    int i;
    if (!text) { fprintf(stderr, "can't read consist %s\n", file); return 0; }
    if (!rt_consist_parse(text, len, c)) { fprintf(stderr, "consist %s: no vehicles\n", file); free(text); return 0; }
    free(text);
    if (stock_dir) strcpy(dir, stock_dir);
    else {
        char *sl;
        strcpy(dir, file);
        sl = strrchr(dir, '/');
        if (!sl) sl = strrchr(dir, '\\');
        if (sl) *sl = 0; else strcpy(dir, ".");
    }
    for (i = 0; i < c->n; i++) {
        sprintf(path, "%s/%s.txt", dir, c->file[i]);
        text = read_file(path, &len);
        if (!text) { fprintf(stderr, "can't read vehicle %s\n", path); return 0; }
        if (!rt_vehicle_parse(text, len, &c->veh[i])) { fprintf(stderr, "vehicle %s: no mass/length\n", path); free(text); return 0; }
        if (c->veh[i].unknown_keys) fprintf(stderr, "vehicle %s: %d unknown keys\n", path, (int)c->veh[i].unknown_keys);
        free(text);
    }
    return 1;
}

static const char *ev_name(int code)
{
    static const char *names[] = { "none", "panto_up", "panto_down", "mb_closed", "mb_opened", "mb_trip",
        "mb_refused", "line_lost", "line_back", "compressor_on", "compressor_off", "slip_on", "slip_off",
        "slide_on", "slide_off", "sander_on", "sander_off", "horn_on", "horn_off", "brake_apply",
        "brake_release", "emergency", "stopped", "moving", "limit_change", "traction_blocked",
        "reverser_refused", "reverser", "path_end", "atp_brake" };
    static const char *sig_names[] = { "sig_next", "sig_passed", "SPAD", "sig_passed_permitted",
        "departure_cleared", "ghost_enter", "ghost_leave" };                                   /* T3: 100+ */
    static const char *jkv_names[] = { "jkv_warning", "jkv_alarm", "jkv_intervention", "jkv_release",
        "jkv_emergency", "jkv_emerg_release", "jkv_new_target", "jkv_info", "jkv_permit", "jkv_onoff" };  /* T3: 200+ */
    if (code >= 0 && code < (int)(sizeof(names) / sizeof(names[0]))) return names[code];
    if (code >= 100 && code < 100 + (int)(sizeof(sig_names) / sizeof(sig_names[0]))) return sig_names[code - 100];
    if (code >= 200 && code < 200 + (int)(sizeof(jkv_names) / sizeof(jkv_names[0]))) return jkv_names[code - 200];
    {                                                                                       /* T4: 300+ */
        static const char *vig_names[] = { "vigil_lamp", "vigil_buzzer", "vigil_brake", "vigil_ack", "vigil_release" };
        static const char *svc_names[] = { "arrived", "doors_released", "doors_refused", "doors_open",
            "doors_closing", "doors_closed", "depart_ready", "departed", "passed", "missed_stop", "restop",
            "stop_made", "service_end" };
        static const char *sc_names[] = { "penalty", "stop_scored", "run_over" };
        if (code >= 300 && code < 300 + (int)(sizeof(vig_names) / sizeof(vig_names[0]))) return vig_names[code - 300];
        if (code >= 310 && code < 310 + (int)(sizeof(svc_names) / sizeof(svc_names[0]))) return svc_names[code - 310];
        if (code >= 340 && code < 340 + (int)(sizeof(sc_names) / sizeof(sc_names[0]))) return sc_names[code - 340];
    }
    return "?";
}

/* -trace: the raw bits of the hashed state every step, to find where two builds diverge (diff the files) */
static u32 fbits(float f) { u32 x; memcpy(&x, &f, 4); return x; }
static void write_trace(FILE *f, const RtSimState *st)
{
    fprintf(f, "%u %08x s=%d o=%d v=%08x a=%08x bp=%08x bcl=%08x bcr=%08x mr=%08x te=%08x eb=%08x res=%08x air=%08x\n",
            st->step, st->hash, (int)st->s_front_mm, (int)st->odo_mm, fbits(st->v_ms), fbits(st->accel_ms2),
            fbits(st->bp_bar), fbits(st->bc_loco_bar), fbits(st->bc_rear_bar), fbits(st->mr_bar), fbits(st->te_kn),
            fbits(st->eb_kn), fbits(st->resist_kn), fbits(st->air_brake_kn));
}

/* ---- T4: -svc (service file -> path + consist from the composition) --------------------------------- */
static RtService g_svc;

static int file_exists(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    fclose(f);
    return 1;
}

static void dir_of(const char *file, char *dir)
{
    char *sl;
    strcpy(dir, file);
    sl = strrchr(dir, '/');
    if (!sl) sl = strrchr(dir, '\\');
    if (sl) *sl = 0; else strcpy(dir, ".");
}

static int load_service(const char *file, const char *stock_dir, int want_consist, RtArena *a, RtPath *p,
                        RtConsistDef *c)
{
    u32 n, len;
    char *text, dir[512], pp[700], sdir[600], names[RT_MAX_VEH][RT_NAME_LEN];
    int err, nv, i;
    float vmax = 0.0f;
    text = read_file(file, &n);
    if (!text) { fprintf(stderr, "can't read service %s\n", file); return 0; }
    err = rt_svc_load(text, n, a, &g_svc);
    free(text);
    if (err != RT_LOAD_OK) { fprintf(stderr, "service %s: %s\n", file, rt_load_errstr(err)); return 0; }
    dir_of(file, dir);
    sprintf(pp, "%s/%s", dir, g_svc.path);
    if (!load_path(pp, a, p)) return 0;
    if (!want_consist) return 1;
    if (stock_dir) strcpy(sdir, stock_dir); else sprintf(sdir, "%s/../stock", dir);
    nv = rt_composition_parse(g_svc.composition, g_svc.lead, names, RT_MAX_VEH, &vmax);
    if (nv <= 0) { fprintf(stderr, "service %s: can't parse composition '%s'\n", file, g_svc.composition); return 0; }
    memset(c, 0, sizeof(*c));
    sprintf(c->name, "%.20s %.10s", g_svc.kind, g_svc.train);
    c->speed_class = RT_SPD_LOCO;
    c->load = 0.4f;
    c->n = nv;
    printf("service %s %s: %s -> %s, lead %s, consist", g_svc.kind, g_svc.train, g_svc.stop[0].name,
           g_svc.stop[g_svc.n_stop - 1].name, g_svc.lead[0] ? g_svc.lead : "?");
    for (i = 0; i < nv; i++) {
        sprintf(pp, "%s/%s.txt", sdir, names[i]);
        if (!file_exists(pp)) {
            const char *fb = rt_stock_fallback(names[i]);
            fprintf(stderr, "warning: no stock file for '%s', using '%s'\n", names[i], fb);
            strcpy(names[i], fb);
            sprintf(pp, "%s/%s.txt", sdir, names[i]);
        }
        strcpy(c->file[i], names[i]);
        text = read_file(pp, &len);
        if (!text) { fprintf(stderr, "can't read vehicle %s\n", pp); return 0; }
        if (!rt_vehicle_parse(text, len, &c->veh[i])) { fprintf(stderr, "vehicle %s: no mass/length\n", pp); free(text); return 0; }
        free(text);
        printf(" %s", names[i]);
    }
    rt_consist_cap_vmax(c, vmax);
    rt_consist_set_class(c);                            /* T16: EMU speed limits for an EMU lead (Sm5) */
    printf(" (max %.0f km/h)\n", (double)vmax);
    return 1;
}

static void write_summary(const char *file, const RtSim *sim)
{
    FILE *f = fopen(file, "w");
    const RtScoreState *sc = rt_score_state(sim);
    const RtSimState *st = sim_state(sim);
    char a[16], b[16], c[16], txt[256];
    u32 i;
    if (!f) { fprintf(stderr, "can't write %s\n", file); return; }
    fprintf(f, "# %s %s %s, grade %c, score %d of %d (%d %%), penalties %d (%d points), hash %08x\n",
            g_svc.kind, g_svc.train, g_svc.date, rt_score_grade(sim), (int)rt_score_total(sim), (int)sc->max_bonus,
            rt_score_percent(sim), (int)sc->n_pen, (int)sc->penalty, st->hash);
    fprintf(f, "kind,stop,code,sched_arr,actual_arr,arr_delta_s,stop_error_m,sched_dep,actual_dep,pts_acc,pts_time,"
               "pts_comfort,pts_total,max_decel,max_jerk,final_decel\n");
    for (i = 1; i < g_svc.n_stop && i < RT_SCORE_MAX_STOPS; i++) {
        const RtSvcStop *sp = &g_svc.stop[i];
        const RtStopScore *r = &sc->stop[i];
        if (sp->kind == RT_STOP_PASS) {
            rt_fmt_clock(c, sizeof(c), sp->dep);
            rt_fmt_clock(b, sizeof(b), r->scored ? r->arr_clock : -1);
            fprintf(f, "pass,%s,%s,%s,%s,%.1f,,,,,,,,,,\n", sp->name, sp->code, c, b, (double)r->arr_delta_s10 * 0.1);
            continue;
        }
        rt_fmt_clock(a, sizeof(a), sp->arr);
        rt_fmt_clock(b, sizeof(b), r->scored ? r->arr_clock : -1);
        rt_fmt_clock(c, sizeof(c), sp->dep);
        rt_fmt_clock(txt, sizeof(txt), r->dep_clock);
        fprintf(f, "stop,%s,%s,%s,%s,%.1f,%.2f,%s,%s,%d,%d,%d,%d,%.3f,%.3f,%.3f\n", sp->name, sp->code, a, b,
                (double)r->arr_delta_s10 * 0.1, (double)r->err_mm * 0.001, c, r->scored ? txt : "--:--:--",
                (int)r->pts_acc, (int)r->pts_time, (int)r->pts_comfort, (int)r->pts_total, (double)r->max_decel,
                (double)r->max_jerk, (double)r->final_decel);
    }
    fprintf(f, "kind,clock,km,points,reason\n");
    for (i = 0; i < (u32)sc->n_pen && i < RT_SCORE_MAX_PEN; i++) {
        const RtPenalty *pn = &sc->pen[i];
        rt_fmt_clock(a, sizeof(a), (s32)pn->clock_s);
        rt_penalty_text(sim, pn, txt, sizeof(txt));
        fprintf(f, "penalty,%s,%.3f,%d,\"%s\"\n", a, (double)pn->s_mm * 1e-6, (int)pn->points, txt);
    }
    fclose(f);
}

static void usage(void)
{
    fprintf(stderr, "usage: simcli -path test:NAME|file.rrp -consist FILE -script FILE [-stock DIR] [-csv FILE]\n"
                    "              [-every N] [-tmax S] [-start M] [-v0 KMH] [-rail dry|wet|leaves|snow] [-events] [-hash] [-cold] [-trace FILE]\n"
                    "              [-jkv realistic|helpful]   (T9: JKV info mode, default realistic)\n"
                    "              [-aid]   (T13: print the driving aid (sim_aid) whenever it changes)\n"
                    "              [-apflat]   (T16: the autopilot runs at the limits, ignoring the timetable: scoring tests)\n"
                    "       simcli -svc FILE.svc [-autopilot] [-report] [-summary FILE.csv] [-script FILE] [...]   (T4)\n"
                    "test paths: %s\n", rt_test_path_names());
}

int main(int argc, char **argv)
{
    const char *path_spec = "test:mixed", *consist_file = 0, *script_file = 0, *stock_dir = 0, *csv_file = 0;
    const char *trace_file = 0;
    FILE *trace = 0;
    int every = 30, show_events = 0, hash_only = 0, i, cur = 0, moved = 0, nev, ended = 0;
    float tmax = 3600.0f, start_m = -1.0f, v0 = 0.0f, vmax_seen = 0.0f, bp_min = 99.0f, mr_min = 99.0f, mr_max = 0.0f;
    u32 len, ev_count = 0;
    char *script;
    static RtConsistDef consist;
    RtArena arena;
    RtPath path;
    RtSimOptions opt;
    RtSim *sim;
    RtControls ctl;
    const RtSimState *st;
    RtEvent ev[32];
    FILE *csv = 0;
    const char *svc_file = 0, *summary_file = 0;        /* T4 */
    int autopilot = 0, report = 0, svc_end_steps = -1;
    int jkv_mode = RT_JKV_MODE_REALISTIC;                /* T9: -jkv realistic|helpful */
    int show_aid = 0, aid_cause = -1, aid_kmh = -1, aid_now = -1;   /* T13: -aid */
    int ap_flat = 0;                                     /* T16: -apflat */
    s32 aid_s = -1;
    static RtAutopilot ap;

#ifdef _MSC_VER
    _controlfp(_PC_24, _MCW_PC);    /* x87 to single precision: same float results as the Mac (rt_math.h) */
    _controlfp(_RC_NEAR, _MCW_RC);
#endif
    sim_default_options(&opt);
    for (i = 1; i < argc; i++) {
        const char *a = argv[i], *n = i + 1 < argc ? argv[i + 1] : 0;
        float f = 0.0f;
        if (strcmp(a, "-events") == 0) { show_events = 1; continue; }
        if (strcmp(a, "-hash") == 0) { hash_only = 1; continue; }
        if (strcmp(a, "-cold") == 0) { opt.ready = 0; continue; }
        if (strcmp(a, "-autopilot") == 0) { autopilot = 1; continue; }     /* T4 */
        if (strcmp(a, "-report") == 0) { report = 1; continue; }
        if (strcmp(a, "-aid") == 0) { show_aid = 1; continue; }            /* T13 */
        if (strcmp(a, "-apflat") == 0) { ap_flat = 1; continue; }          /* T16: autopilot ignores the timetable */
        if (!n) { usage(); return 2; }
        i++;
        if (strcmp(a, "-path") == 0) path_spec = n;
        else if (strcmp(a, "-consist") == 0) consist_file = n;
        else if (strcmp(a, "-script") == 0) script_file = n;
        else if (strcmp(a, "-stock") == 0) stock_dir = n;
        else if (strcmp(a, "-csv") == 0) csv_file = n;
        else if (strcmp(a, "-trace") == 0) trace_file = n;
        else if (strcmp(a, "-svc") == 0) { svc_file = n; if (tmax == 3600.0f) tmax = 7200.0f; }   /* T4 */
        else if (strcmp(a, "-summary") == 0) summary_file = n;
        else if (strcmp(a, "-jkv") == 0) {                                   /* T9 */
            if (strcmp(n, "helpful") == 0) jkv_mode = RT_JKV_MODE_HELPFUL;
            else if (strcmp(n, "realistic") == 0) jkv_mode = RT_JKV_MODE_REALISTIC;
            else { usage(); return 2; }
        }
        else if (strcmp(a, "-every") == 0) { rt_parse_float(n, &f); every = (int)f; if (every < 1) every = 1; }
        else if (strcmp(a, "-tmax") == 0) rt_parse_float(n, &tmax);
        else if (strcmp(a, "-start") == 0) rt_parse_float(n, &start_m);
        else if (strcmp(a, "-v0") == 0) rt_parse_float(n, &v0);
        else if (strcmp(a, "-rail") == 0)
            opt.rail = strcmp(n, "wet") == 0 ? RT_RAIL_WET : strcmp(n, "leaves") == 0 ? RT_RAIL_LEAVES :
                       strcmp(n, "snow") == 0 ? RT_RAIL_SNOW : RT_RAIL_DRY;
        else { usage(); return 2; }
    }
    if (svc_file ? (!script_file && !autopilot) : (!consist_file || !script_file)) { usage(); return 2; }

    arena.base = g_arena_mem; arena.size = ARENA_BYTES; arena.used = 0;
    if (svc_file) {                                                          /* T4 */
        if (!load_service(svc_file, stock_dir, consist_file == 0, &arena, &path, &consist)) return 1;
        if (consist_file && !load_consist(consist_file, stock_dir, &consist)) return 1;
        opt.start_front_mm = g_svc.start_s;
    } else {
        if (!load_path(path_spec, &arena, &path)) return 1;
        if (!load_consist(consist_file, stock_dir, &consist)) return 1;
    }
    if (script_file) {
        script = read_file(script_file, &len);
        if (!script) { fprintf(stderr, "can't read script %s\n", script_file); return 1; }
        parse_script(script);
        free(script);
    }

    if (start_m >= 0.0f) opt.start_front_mm = (s32)(start_m * 1000.0f);
    opt.start_speed_kmh = v0;
    sim = sim_create(&arena, &path, &consist, &opt);
    if (!sim) { fprintf(stderr, "sim_create failed (arena %u bytes used)\n", arena.used); return 1; }
    if (svc_file) {                                                          /* T4 */
        if (sim_state(sim)->s_rear_mm < 0) {
            fprintf(stderr, "service %s: the train (%.1f m) doesn't fit behind the start position %.1f m\n", svc_file,
                    (double)sim_state(sim)->length_m, (double)g_svc.start_s * 0.001);
            return 1;
        }
        sim_set_service(sim, &g_svc);
    }
    if (jkv_mode != RT_JKV_MODE_REALISTIC) sim_jkv_set_mode(sim, jkv_mode);  /* T9 */
    if (autopilot) rt_autopilot_init(&ap, &path, svc_file ? &g_svc : 0, &consist);
    if (autopilot && ap_flat) ap.cfg.time_min_kmh = 999.0f;          /* T16: never slow down for the timetable */
    rt_controls_default(&ctl);
    if (!opt.ready) { ctl.panto_up = 0; ctl.main_breaker = 0; }
    st = sim_state(sim);
    if (v0 > 0.0f) moved = 1;

    if (csv_file) {
        csv = fopen(csv_file, "w");
        if (!csv) { fprintf(stderr, "can't write %s\n", csv_file); return 1; }
        fprintf(csv, "t,s_m,v_kmh,a,lever,te_kn,eb_kn,air_kn,res_kn,grade_kn,mr,er,bp,bp_rear,bc_loco,bc_train,bc_rear,"
                     "limit,kv,amp,panto,mb,slip,slide,block%s\n",
                svc_file ? ",clock,phase,next_stop,stop_dist_m,doors,delay_s,vigil,score,jkv_perm,jkv_tgt,jkv_tdist,"
                           "jkv_lvl,sig_asp,sig_dist,ap_vtgt,ap_acmd,ap_bind,red_bar,ap_coast,ap_cap_kmh,ap_est_s,brake_dem,bc_avg" : "");
    }

    if (trace_file) trace = fopen(trace_file, "w");
#ifdef _MSC_VER
    if (trace) fprintf(trace, "fpu control word %08x\n", (unsigned)_controlfp(0, 0));
#endif
    while (!ended && st->t_s < tmax) {
        /* fire script lines (several may fire in the same step) */
        while (cur < g_nlines) {
            const Line *L = &g_lines[cur];
            int k, ok = 1;
            for (k = 0; k < L->ncond; k++) if (!cond_ok(&L->cond[k], st, moved)) { ok = 0; break; }
            if (!ok) break;
            if (apply_actions(L, &ctl, sim)) ended = 1;
            g_last_fire = st->t_s;
            cur++;
        }
        if (ended) break;
        if (autopilot) rt_autopilot_step(&ap, sim, &ctl);                  /* T4 */
        sim_input(sim, &ctl);
        sim_step(sim, 1);
        if (st->v_ms != 0.0f) moved = 1;
        if (svc_file && st->svc_result != RT_SVR_RUNNING && svc_end_steps < 0) svc_end_steps = 60;   /* T4 */
        if (svc_end_steps > 0 && --svc_end_steps == 0) ended = 1;
        if (trace) write_trace(trace, st);
        if (st->speed_kmh > vmax_seen) vmax_seen = st->speed_kmh;
        if (st->bp_bar < bp_min) bp_min = st->bp_bar;
        if (st->mr_bar < mr_min) mr_min = st->mr_bar;
        if (st->mr_bar > mr_max) mr_max = st->mr_bar;
        while ((nev = sim_events(sim, ev, 32)) > 0) {
            int k;
            ev_count += (u32)nev;
            for (k = 0; k < nev && show_events && !hash_only; k++)
                printf("event t=%.2f s=%.1f %s %d\n", (double)((float)ev[k].step * RT_DT), (double)st->s_front_mm * 0.001,
                       ev_name(ev[k].code), (int)ev[k].arg);
        }
        if (show_aid && !hash_only) {                                       /* T13: read-only query */
            static const char *aid_names[4] = { "none", "limit", "signal", "stop" };
            RtAid ad;
            int got = sim_aid(sim, &ad);
            s32 ts = got ? st->s_front_mm + ad.next_dist_mm : -1;
            if ((int)ad.cause != aid_cause || (int)ad.next_kmh != aid_kmh || (int)ad.brake_now != aid_now || ts != aid_s) {
                aid_cause = ad.cause; aid_kmh = ad.next_kmh; aid_now = ad.brake_now; aid_s = ts;
                printf("aid t=%.2f s=%.1f v=%.1f %s", (double)st->t_s, (double)st->s_front_mm * 0.001, (double)st->speed_kmh,
                       aid_names[ad.cause & 3]);
                if (got) printf(" %d km/h in %.0f m, brake in %.0f m%s", (int)ad.next_kmh, (double)ad.next_dist_mm * 0.001,
                                (double)ad.brake_in_mm * 0.001, ad.brake_now ? "  BRAKE" : "");
                printf("  (JKV %.0f, target %.0f in %.0f m)\n", (double)st->jkv_permitted_kmh, (double)st->jkv_target_kmh,
                       (double)st->jkv_target_dist_mm * 0.001);
            }
        }
        if (csv && (st->step % (u32)every) == 0) {
            fprintf(csv, "%.2f,%.2f,%.2f,%.3f,%.2f,%.1f,%.1f,%.1f,%.1f,%.1f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%d,%.2f,%.1f,%d,%d,%d,%d,%d",
                    (double)st->t_s, (double)st->s_front_mm * 0.001, (double)st->speed_kmh, (double)st->accel_ms2,
                    (double)st->lever, (double)st->te_kn, (double)st->eb_kn, (double)st->air_brake_kn,
                    (double)st->resist_kn, (double)st->grade_kn, (double)st->mr_bar, (double)st->er_bar,
                    (double)st->bp_bar, (double)st->bp_rear_bar, (double)st->bc_loco_bar, (double)st->bc_train_bar,
                    (double)st->bc_rear_bar, (int)st->limit_kmh, (double)st->line_kv, (double)st->line_a,
                    (int)st->panto, (int)st->main_breaker, (int)st->slip, (int)st->slide, (int)st->trac_block);
            if (!svc_file) fprintf(csv, "\n");
            else {                                                           /* T4 */
                char clk[16];
                rt_fmt_clock(clk, sizeof(clk), (s32)st->clock_s);
                fprintf(csv, ",%s,%d,%d,%.1f,%d,%.1f,%d,%d,%.1f,%.1f,%.0f,%d,%d,%.0f,%.1f,%.3f,%d,%.2f,%d,%.1f,%.1f,%.2f,%.2f\n", clk,
                        (int)st->svc_phase, (int)st->next_stop_idx, (double)st->next_stop_dist_mm * 0.001,
                        (int)st->doors, (double)st->delay_s, (int)st->vigil_level, (int)st->score_total,
                        (double)st->jkv_permitted_kmh, (double)st->jkv_target_kmh,
                        (double)st->jkv_target_dist_mm * 0.001, (int)st->jkv_level, (int)st->sig_next_aspect,
                        (double)st->sig_next_dist_mm * 0.001, (double)ap.v_tgt_kmh, (double)ap.a_cmd, ap.bind,
                        (double)(ctl.brake_valve == RT_BV_SERVICE ? ctl.brake_reduction_bar : 0.0f),
                        (int)ap.coast + 2 * (int)ap.coasting, (double)(ap.cap_ms * 3.6f), (double)ap.est_stop_s,
                        (double)st->brake_demand, (double)st->bc_avg_bar);       /* T16 */
            }
        }
    }
    if (csv) fclose(csv);
    if (trace) fclose(trace);

    if (hash_only) { printf("hash %08x\n", st->hash); return 0; }
    printf("consist: %s, %d vehicles, %.1f t, %.1f m, vmax %.0f km/h, brake weight %.0f %%\n", consist.name,
           (int)st->n_veh, (double)st->mass_t, (double)st->length_m, (double)st->vmax_kmh, (double)st->brake_pct);
    printf("path: %s (%.1f km), rail %d\n", svc_file ? g_svc.path : path_spec, (double)path.length_mm * 1e-6, (int)opt.rail);
    printf("end: t=%.2f s, s=%.1f m, odo=%.1f m, v=%.2f km/h, lines fired %d/%d%s\n", (double)st->t_s,
           (double)st->s_front_mm * 0.001, (double)st->odo_mm * 0.001, (double)st->speed_kmh, cur, g_nlines,
           ended ? " (end)" : "");
    printf("max speed %.2f km/h, min BP %.2f bar, MR %.2f..%.2f bar, events %u\n", (double)vmax_seen,
           (double)bp_min, (double)mr_min, (double)mr_max, ev_count);
    for (i = 0; i < g_nmarks; i++) {
        const Mark *m = &g_marks[i];
        printf("mark %-12s t=%8.2f s=%9.1f m d=%9.1f m v=%6.1f km/h", m->name, (double)m->t, (double)m->s_m,
               (double)m->d_m, (double)m->v_kmh);
        if (i > 0) printf("  (+%.2f s, +%.1f m)", (double)(m->t - g_marks[i - 1].t), (double)(m->d_m - g_marks[i - 1].d_m));
        printf("\n");
    }
    if (svc_file) {                                                          /* T4 */
        char clk[16];
        rt_fmt_clock(clk, sizeof(clk), (s32)st->clock_s);
        printf("service: clock %s, result %d, delay %.1f s, score %d, penalties %d\n", clk, (int)st->svc_result,
               (double)st->delay_s, (int)st->score_total, (int)st->n_penalties);
    }
    if (report && svc_file) {
        static char card[16384];
        rt_report_card(sim, card, sizeof(card));
        printf("\n%s\n", card);
    }
    if (summary_file && svc_file) write_summary(summary_file, sim);
    printf("hash %08x\n", st->hash);
    return 0;
}
