/* game.cpp - see game.h. Loads services the way simcli -svc does (docs/SERVICE.md 1), steps the sim at a fixed 60 Hz
   (time acceleration = more steps per frame), turns core events into log lines, pop-up messages and sound hooks. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "game.h"
#include "snd.h"
#include "e_file.h"
#include "rt_pathload.h"
#include "rt_signal.h"
#include "rt_jkv.h"

Game g_game;
int  g_aids = 1;                           /* T11: driving aids (rata.ini [game] aids): T17 = the info display line */
int  g_aidCue;                             /* T17: BRAKE countdown cue ([game] aid_cue, default off: play-test 4) */
int  g_jkvMode;                             /* T10: 0 helpful, 1 realistic (rata.ini [game] jkv_mode) */

#define ARENA_BYTES (8u * 1024u * 1024u)

/* ---------------------------------------------------------------- helpers */
static char *load_text(const char *rel, u32 *n)
{
    char full[E_PATH];
    int sz = 0;
    char *p;
    data_path(full, (int)sizeof(full), rel);
    p = (char *)file_load(full, &sz);
    if (!p) log_printf(LOG_WARN, "game: can't read %s", full);
    *n = (u32)(sz > 0 ? sz : 0);
    return p;
}

static void hhmm(char *out, int n, s32 t)
{
    if (t < 0) { e_strlcpy(out, "--:--", n); return; }
    e_snprintf(out, n, "%02d:%02d", (int)(t / 3600), (int)(t / 60 % 60));
}

const char *game_stop_name(const Game *g, int idx)
{
    static char buf[4][64];
    static int k;
    char *b = buf[k++ & 3];
    b[0] = 0;
    if (!g->have_svc && !(g->svc.n_stop > 0)) return b;
    if (idx < 0 || idx >= (int)g->svc.n_stop) return b;
    utf8_to_latin1(g->svc.stop[idx].name, b, 64);
    return b;
}

int game_list_services(SvcInfo *out, int max)
{
    char pat[E_PATH];
    WIN32_FIND_DATA fd;
    HANDLE h;
    int n = 0;
    data_path(pat, (int)sizeof(pat), "services\\*.svc");
    h = FindFirstFile(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return 0;
    do {
        char rel[E_PATH], a[16], b[16], from[48], to[48];
        u32 len;
        char *text;
        RtArena ar;
        u8 *mem;
        RtService s;
        SvcInfo *si;
        if (n >= max) break;
        e_snprintf(rel, (int)sizeof(rel), "services\\%s", fd.cFileName);
        text = load_text(rel, &len);
        if (!text) continue;
        mem = (u8 *)malloc(512 * 1024);
        ar.base = mem; ar.size = 512 * 1024; ar.used = 0;
        if (mem && rt_svc_load(text, len, &ar, &s) == RT_LOAD_OK && s.n_stop >= 2) {
            si = &out[n++];
            memset(si, 0, sizeof(*si));
            e_strlcpy(si->file, fd.cFileName, (int)sizeof(si->file));
            e_strlcpy(si->id, s.id, (int)sizeof(si->id));
            e_strlcpy(si->path, s.path, (int)sizeof(si->path));
            utf8_to_latin1(s.stop[0].name, from, (int)sizeof(from));
            utf8_to_latin1(s.stop[s.n_stop - 1].name, to, (int)sizeof(to));
            hhmm(a, (int)sizeof(a), s.stop[0].dep >= 0 ? s.stop[0].dep : s.start_time);
            hhmm(b, (int)sizeof(b), s.stop[s.n_stop - 1].arr);
            e_snprintf(si->line1, (int)sizeof(si->line1), "%s %s   %s %s  ->  %s %s", s.kind, s.train, from, a, to, b);
            {
                char comp[96];
                int i, stops = 0;
                utf8_to_latin1(s.composition, comp, (int)sizeof(comp));
                for (i = 1; i + 1 < (int)s.n_stop; i++) if (s.stop[i].kind != RT_STOP_PASS) stops++;
                e_snprintf(si->line2, (int)sizeof(si->line2), "%s   (%s, %d intermediate stops)", comp, s.date, stops);
                /* T17: fields for the service list */
                e_strlcpy(si->kind, s.kind, (int)sizeof(si->kind));
                e_strlcpy(si->train, s.train, (int)sizeof(si->train));
                e_strlcpy(si->line, s.line, (int)sizeof(si->line));
                e_strlcpy(si->lead, s.lead, (int)sizeof(si->lead));
                e_strlcpy(si->date, s.date, (int)sizeof(si->date));
                e_strlcpy(si->from, from, (int)sizeof(si->from));
                e_strlcpy(si->to, to, (int)sizeof(si->to));
                e_strlcpy(si->comp, comp, (int)sizeof(si->comp));
                si->dep = s.stop[0].dep >= 0 ? s.stop[0].dep : s.start_time;
                si->arr = s.stop[s.n_stop - 1].arr;
                si->len_m = s.len_m;
                /* T23 (was: any non-empty line = commuter): group by line / route. Pendolino = line / kind S or an Sm3
                   lead; commuter = an Sm5 (or a commuter line letter other than S); the route from the stop codes */
                si->pendolino = !e_stricmp(s.lead, "Sm3") || !strncmp(s.consist, "sm3", 3) || !strcmp(s.line, "S") ||
                                !strcmp(s.kind, "S");
                si->commuter = !si->pendolino && (!e_stricmp(s.lead, "Sm5") || !strncmp(s.consist, "sm5", 3) ||
                                                  (s.line[0] != 0 && strcmp(s.line, "S") != 0));
                si->lahti = 0;
                for (i = 0; i < (int)s.n_stop; i++) if (!strcmp(s.stop[i].code, "LH")) si->lahti = 1;
                si->group = si->pendolino ? SVG_S : (si->commuter ? SVG_K : (si->lahti ? SVG_IC_LH : SVG_IC_RI));
                si->n_stops = 0;
                si->n_list = 0;
                for (i = 0; i < (int)s.n_stop; i++) {
                    if (i > 0 && s.stop[i].kind == RT_STOP_PASS) continue;
                    if (i > 0) si->n_stops++;
                    if (si->n_list < SVC_MAX_LIST) {
                        utf8_to_latin1(s.stop[i].name, si->stop[si->n_list], 24);
                        si->stop_t[si->n_list] = i == 0 ? si->dep : s.stop[i].arr;
                        si->n_list++;
                    }
                }
            }
        } else {
            log_printf(LOG_WARN, "game: service %s does not parse", fd.cFileName);
        }
        if (mem) free(mem);
        free(text);
    } while (FindNextFile(h, &fd));
    FindClose(h);
    /* stable order: group, departure time, file name */
    {
        int i, j;
        for (i = 0; i < n; i++)
            for (j = i + 1; j < n; j++)
                if (out[j].group < out[i].group ||
                    (out[j].group == out[i].group && (out[j].dep < out[i].dep ||
                     (out[j].dep == out[i].dep && strcmp(out[j].file, out[i].file) < 0)))) {
                    SvcInfo t = out[i]; out[i] = out[j]; out[j] = t;     /* T23: by group (SVG_*), then by time */
                }
    }
    return n;
}

/* ---------------------------------------------------------------- loading */
static int load_vehicle(RtVehicleDef *v, const char *name)
{
    char rel[E_PATH];
    u32 len;
    char *text;
    int ok;
    e_snprintf(rel, (int)sizeof(rel), "stock\\%s.txt", name);
    text = load_text(rel, &len);
    if (!text) return 0;
    ok = rt_vehicle_parse(text, len, v);
    free(text);
    return ok;
}

int game_load(Game *g, const char *svcFile, const char *freePath)
{
    char rel[E_PATH], names[RT_MAX_VEH][RT_NAME_LEN];
    u32 len;
    char *text;
    int err, nv, i;
    float vmax = 0.0f;
    RtSimOptions o;
    game_free(g);
    memset(g, 0, sizeof(*g));
    g->mem = (u8 *)malloc(ARENA_BYTES);
    if (!g->mem) { log_printf(LOG_ERR, "err: game arena alloc failed"); return 0; }
    g->arena.base = g->mem; g->arena.size = ARENA_BYTES; g->arena.used = 0;
    g->accel = 1;
    e_strlcpy(g->svc_file, svcFile ? svcFile : "", (int)sizeof(g->svc_file));

    /* the service (also for a free run: consist + start position) */
    e_snprintf(rel, (int)sizeof(rel), "services\\%s", svcFile);
    text = load_text(rel, &len);
    if (!text) return 0;
    err = rt_svc_load(text, len, &g->arena, &g->svc);
    free(text);
    if (err != RT_LOAD_OK) { log_printf(LOG_ERR, "err: service %s: %s", svcFile, rt_load_errstr(err)); return 0; }
    g->have_svc = freePath ? 0 : 1;

    /* path */
    e_snprintf(rel, (int)sizeof(rel), "services\\%s", freePath ? freePath : g->svc.path);
    text = load_text(rel, &len);
    if (!text) return 0;
    err = rt_path_load(text, len, &g->arena, &g->path);
    free(text);
    if (err != RT_LOAD_OK) { log_printf(LOG_ERR, "err: path %s: %s", rel, rt_load_errstr(err)); return 0; }

    /* consist from the composition line */
    nv = rt_composition_parse(g->svc.composition, g->svc.lead, names, RT_MAX_VEH, &vmax);
    if (nv <= 0) { log_printf(LOG_ERR, "err: composition '%s' does not parse", g->svc.composition); return 0; }
    memset(&g->consist, 0, sizeof(g->consist));
    e_snprintf(g->consist.name, (int)sizeof(g->consist.name), "%.12s %.10s", g->svc.kind, g->svc.train);
    g->consist.speed_class = RT_SPD_LOCO;
    g->consist.load = 0.4f;
    g->consist.n = nv;
    for (i = 0; i < nv; i++) {
        if (!load_vehicle(&g->consist.veh[i], names[i])) {
            const char *fb = rt_stock_fallback(names[i]);
            log_printf(LOG_WARN, "warn: no stock file for '%s', using '%s'", names[i], fb);
            e_strlcpy(names[i], fb, RT_NAME_LEN);
            if (!load_vehicle(&g->consist.veh[i], names[i])) { log_printf(LOG_ERR, "err: stock %s", names[i]); return 0; }
        }
        e_strlcpy(g->consist.file[i], names[i], RT_NAME_LEN);
    }
    rt_consist_cap_vmax(&g->consist, vmax);
    rt_consist_set_class(&g->consist);               /* T16: EMU limits for the Sm5 (fixed units), LOCO otherwise */

    sim_default_options(&o);
    o.start_front_mm = g->svc.start_s;
    g->sim = sim_create(&g->arena, &g->path, &g->consist, &o);
    if (!g->sim) { log_printf(LOG_ERR, "err: sim_create failed (arena used %u)", g->arena.used); return 0; }
    if (sim_state(g->sim)->s_rear_mm < 0) log_printf(LOG_WARN, "warn: train rear behind the path start");
    if (g->have_svc) sim_set_service(g->sim, &g->svc);
    sim_jkv_set_mode(g->sim, g_jkvMode ? RT_JKV_MODE_REALISTIC : RT_JKV_MODE_HELPFUL);   /* T10 + T9: Options page */
    log_printf(LOG_INFO, "game: jkv mode %s (core %d)", g_jkvMode ? "realistic" : "helpful", sim_jkv_mode(g->sim));
    rt_controls_default(&g->ctl);
    memset(&g->drv, 0, sizeof(g->drv));
    g->drv.valve = BV_POS_RUNNING;
    g->drv.reverser = RT_REV_F;
    g->drv.panto = 1;
    g->drv.mb = 1;
    /* T17: Sm5 (combined controller): no brake valve; the holding brake keeps the train at the platform */
    g->comb = sim_state(g->sim)->ctrl_mode == RT_CTRL_COMBINED;
    g->dual = sim_state(g->sim)->ctrl_mode == RT_CTRL_DUAL;      /* T23: Sm3 (traction handle + brake handle) */
    g->n_units = rt_consist_units(&g->consist);
    g->te_max_kn = 0.0f;
    for (i = 0; i < nv; i++) g->te_max_kn += g->consist.veh[i].te_start_kn;
    if (g->have_svc && !g->comb && !g->dual) {
        /* stand at the departure station with the train brake applied (like the autopilot's hold) */
        g->drv.valve = BV_POS_SRV1 + 1;
    }
    controls_apply(g);
    {
        char from[48], to[48];
        utf8_to_latin1(g->svc.stop[0].name, from, (int)sizeof(from));
        utf8_to_latin1(g->svc.stop[g->svc.n_stop - 1].name, to, (int)sizeof(to));
        if (g->have_svc) e_snprintf(g->title, (int)sizeof(g->title), "%s %s  %s - %s", g->svc.kind, g->svc.train, from, to);
        else e_snprintf(g->title, (int)sizeof(g->title), "Free run  %s - %s", from, to);
    }
    log_printf(LOG_INFO, "game: load svc=%s free=%d path=%s len_m=%.0f objs=%u geo=%u consist=%d mass_t=%.1f len_m=%.1f "
               "arena_used=%u comb=%d dual=%d tilt_train=%d units=%d te_max=%.0f", svcFile, freePath ? 1 : 0, freePath ? freePath : g->svc.path,
               (double)g->path.length_mm * 0.001, g->path.n_obj, g->path.n_geo, nv, (double)sim_state(g->sim)->mass_t,
               (double)sim_state(g->sim)->length_m, g->arena.used, g->comb, g->dual, (int)sim_state(g->sim)->tilt_train,
               g->n_units, (double)g->te_max_kn);
    g->ok = 1;
    return 1;
}

void game_free(Game *g)
{
    if (g->mem) free(g->mem);
    memset(g, 0, sizeof(*g));
}

/* ---------------------------------------------------------------- messages */
void game_msg(Game *g, u32 color, const char *fmt, ...)
{
    va_list ap;
    Msg *m;
    char text[MSG_LEN];
    int i;
    va_start(ap, fmt);
    e_vsnprintf(text, MSG_LEN, fmt, ap);
    va_end(ap);
    for (i = 0; i < g->nmsg; i++)               /* the same text still on screen: show it longer, don't stack it */
        if (strcmp(g->msg[i].text, text) == 0) { g->msg[i].t = 0.0f; g->msg[i].color = color; return; }
    if (g->nmsg >= MSG_MAX) {
        for (i = 1; i < MSG_MAX; i++) g->msg[i - 1] = g->msg[i];
        g->nmsg = MSG_MAX - 1;
    }
    m = &g->msg[g->nmsg++];
    e_strlcpy(m->text, text, MSG_LEN);
    m->t = 0.0f;
    m->color = color;
    log_printf(LOG_INFO, "msg: \"%s\"", m->text);
}

static void msg_age(Game *g, float dt)
{
    int i, j = 0;
    for (i = 0; i < g->nmsg; i++) {
        g->msg[i].t += dt;
        if (g->msg[i].t < 6.0f) g->msg[j++] = g->msg[i];
    }
    g->nmsg = j;
}

#define C_INFO  0xFFE8E8E8
#define C_GOOD  0xFF70FF70
#define C_WARN  0xFFFFD040
#define C_BAD   0xFFFF5050

static const char *tb_text(const Game *g, int bits)
{
    static char b[128];
    if (bits & RT_TB_DOORS) return "doors are open - wait for the conductor to close them (LAHTO lamp)";
    if (bits & RT_TB_REVERSER) { e_snprintf(b, (int)sizeof(b), "reverser in neutral - press %s (forward)", controls_key(GA_REV_FWD)); return b; }
    if (bits & RT_TB_NO_POWER) {
        e_snprintf(b, (int)sizeof(b), "no power - pantograph up (%s) and main breaker on (%s)", controls_key(GA_PANTO),
                   controls_key(GA_MAIN_BREAKER));
        return b;
    }
    if ((g->comb || g->dual) && (bits & RT_TB_EMERGENCY)) {    /* T17: Sm5, T23: Sm3 */
        e_snprintf(b, (int)sizeof(b), "emergency brake on - stop, then %s (or %s) releases it", controls_key(GA_BRAKE_LESS),
                   controls_key(GA_BRAKE_RUNNING));
        return b;
    }
    if (g->dual && (bits & RT_TB_BRAKE)) {          /* T23: Sm3 brake handle applied */
        e_snprintf(b, (int)sizeof(b), "the brake handle is on - release it (%s / %s), then power up (%s)", controls_key(GA_BRAKE_LESS),
                   controls_key(GA_BRAKE_RUNNING), controls_key(GA_LEVER_UP));
        return b;
    }
    if (g->comb && (bits & RT_TB_BRAKE)) {
        e_snprintf(b, (int)sizeof(b), "the brake is applied - controller to 0 (%s), then up (%s)", controls_key(GA_LEVER_ZERO),
                   controls_key(GA_LEVER_UP));
        return b;
    }
    if (bits & RT_TB_EMERGENCY) {
        e_snprintf(b, (int)sizeof(b), "emergency brake on - stop, then brake valve to RUNNING (%s)", controls_key(GA_BRAKE_RUNNING));
        return b;
    }
    if (bits & RT_TB_DEMAND) return "the JKV or vigilance is braking - see its message";
    if (bits & RT_TB_BRAKE) {
        e_snprintf(b, (int)sizeof(b), "train brake is on - release it (%s, or %s) and wait for the white needle",
                   controls_key(GA_BRAKE_RUNNING), controls_key(GA_BRAKE_LESS));
        return b;
    }
    if (bits & RT_TB_LEVER_ZERO) { e_snprintf(b, (int)sizeof(b), "put the power lever to 0 (%s) first, then up again", controls_key(GA_LEVER_ZERO)); return b; }
    return "blocked";
}

int game_jkv_waiting(const RtSimState *st)
{
    return st->jkv_on && st->jkv_sig_known != RT_JKV_SIG_KNOWN && st->sig_next_obj >= 0 &&
           st->sig_next_aspect != RT_ASPECT_SEIS && st->sig_next_dist_mm < 3000000;
}

/* T10: time acceleration only on calm open line */
const char *game_accel_block(const Game *g)
{
    const RtSimState *st;
    if (!g->sim) return NULL;
    st = sim_state(g->sim);
    if (st->emergency || st->vigil_level >= RT_VIG_BRAKE) return "emergency brake";
    if (st->jkv_level >= RT_JKV_SERVICE) return "JKV is braking";
    if (st->jkv_level >= RT_JKV_WARNING) return "JKV warning";
    if (st->jkv_on && st->speed_kmh > st->jkv_permitted_kmh + 0.5f) return "over the permitted speed (red LED)";
    if (st->jkv_on && st->jkv_cause != RT_JKV_CAUSE_NONE && st->jkv_target_kmh < st->speed_kmh - 1.0f)
        return "JKV target ahead (slow down)";
    if (g->have_svc && st->svc_active && st->next_stop_idx >= 0 && st->next_stop_dist_mm < 3000000) return "stop ahead";
    if (st->sig_next_obj >= 0 && st->sig_next_aspect != RT_ASPECT_AJA && st->sig_next_dist_mm < 3000000)
        return "signal ahead is not green (Aja)";
    if (st->svc_result != RT_SVR_RUNNING) return "the run has ended";
    return NULL;
}

/* T25: the stop mark board the train stops at ("board 4", "board P", "the 2-unit mark") for stop k */
static const char *stop_board(const Game *g, int k)
{
    static char b[32];
    const RtPath *p = &g->path;
    s32 mk = rt_service_stop_s(g->sim, k);
    u32 o;
    e_strlcpy(b, "the stop mark", (int)sizeof(b));
    for (o = rt_path_first_obj(p, mk - 1000); o < p->n_obj && p->obj[o].s <= mk + 1000; o++) {
        const RtObject *ob = &p->obj[o];
        if (ob->type != RT_OBJ_STOP_MARK) continue;
        if (ob->flags & RT_OBJF_FORMATION) e_snprintf(b, (int)sizeof(b), "the %d-unit mark", (int)ob->aux);
        else if (ob->aux <= 0) e_strlcpy(b, "board P", (int)sizeof(b));
        else e_snprintf(b, (int)sizeof(b), "board %d", (int)ob->aux);
        break;
    }
    return b;
}

int game_stop_status(const Game *g, char *buf, int size, u32 *color)
{
    const RtSimState *st;
    const RtServiceState *sv;
    const RtSvcStop *sp;
    s32 drive = 0, left;
    int k, ph, m, last;
    char dt[16];
    const char *sideKey, *sideName;
    buf[0] = 0;
    *color = C_INFO;
    if (!g->sim || !g->have_svc) return GSS_NONE;
    st = sim_state(g->sim);
    sv = rt_service_state(g->sim);
    if (!st->svc_active || st->speed_kmh > 0.05f || st->svc_result != RT_SVR_RUNNING) return GSS_NONE;
    ph = st->svc_phase;
    if (ph == RT_SVP_RUN) {
        if (rt_service_misplaced(g->sim, &drive)) {
            k = st->next_stop_idx;
            m = (int)((drive < 0 ? -drive : drive) + 500) / 1000;
            if (m < 1) m = 1;
            *color = C_WARN;
            if (st->doors != RT_DOORS_CLOSED)
                e_snprintf(buf, size, "Stop not made: close the doors (%s), drive %d m %s to the stop mark (%s), then open them",
                           controls_key(GA_DOORS_CLOSE), m, drive < 0 ? "BACK" : "forward", stop_board(g, k));
            else
                e_snprintf(buf, size, "Stop not made: drive %d m %s to the stop mark (%s), then open the doors", m,
                           drive < 0 ? "BACK" : "forward", stop_board(g, k));
            return GSS_MISPLACED;
        }
        if (st->doors == RT_DOORS_RELEASED || st->doors == RT_DOORS_OPEN) {
            *color = C_WARN;
            e_snprintf(buf, size, "Doors open, but this is not your stop: close them (%s)", controls_key(GA_DOORS_CLOSE));
            return GSS_WRONG_DOORS;
        }
        return GSS_NONE;
    }
    k = sv->cur;
    if (k < 0 || k >= (int)g->svc.n_stop) return GSS_NONE;
    sp = &g->svc.stop[k];
    last = k >= (int)g->svc.n_stop - 1;
    sideKey = controls_key(sp->side == RT_SIDE_LEFT ? GA_DOORS_LEFT : GA_DOORS_RIGHT);
    sideName = sp->side == RT_SIDE_LEFT ? "LEFT" : "RIGHT";
    left = sp->dep >= 0 ? sp->dep - (s32)st->clock_s : 0;
    if (left < 0) left = 0;
    dt[0] = 0;
    if (sp->dep >= 0) hhmm(dt, (int)sizeof(dt), sp->dep);
    if (ph == RT_SVP_STOPPED) {
        if (st->doors != RT_DOORS_CLOSED) {
            *color = C_WARN;
            e_snprintf(buf, size, "Wrong doors: close them (%s), then open the %s side (%s)", controls_key(GA_DOORS_CLOSE),
                       sideName, sideKey);
            return GSS_WRONG_DOORS;
        }
        if (sp->kind != RT_STOP_COMMERCIAL) return GSS_NONE;
        e_snprintf(buf, size, "%s: open the doors on the %s (%s)", game_stop_name(g, k), sideName, sideKey);
        return GSS_OPEN_DOORS;
    }
    if (ph == RT_SVP_DWELL) {
        if (last) {
            e_snprintf(buf, size, "%s: terminus - passengers are leaving, the service ends shortly", game_stop_name(g, k));
            return GSS_TERMINUS;
        }
        if (sp->kind == RT_STOP_TECHNICAL) {
            e_snprintf(buf, size, "Technical stop: wait - departure %s (in %d:%02d)", dt, (int)(left / 60), (int)(left % 60));
            return GSS_TECH;
        }
        if (st->doors == RT_DOORS_RELEASED || st->doors == RT_DOORS_OPEN) {
            if (left > 0)
                e_snprintf(buf, size, "Doors open - departure %s (in %d:%02d); the doors close by themselves", dt,
                           (int)(left / 60), (int)(left % 60));
            else e_snprintf(buf, size, "Doors open - departure time %s: they close by themselves (or %s)", dt,
                            controls_key(GA_DOORS_CLOSE));
            return GSS_DWELL;
        }
        if (g->comb || g->dual) e_snprintf(buf, size, "Doors closing - departure %s (in %d:%02d)", dt, (int)(left / 60), (int)(left % 60));
        else e_snprintf(buf, size, "Doors closing - waiting for the conductor (departure %s)", dt);
        return GSS_CLOSING;
    }
    if (ph == RT_SVP_READY) {
        int green = st->sig_next_obj < 0 || st->sig_next_dist_mm > 2000000 || st->sig_next_aspect != RT_ASPECT_SEIS;
        int early = sp->dep >= 0 && (s32)st->clock_s + 5 < sp->dep;    /* 5 s early is free (T13) */
        if (green && !early) {
            *color = C_GOOD;
            if (g->comb || g->dual) e_snprintf(buf, size, "Green: depart now (power up: %s)", controls_key(GA_LEVER_UP));
            else e_snprintf(buf, size, "Green: depart now (release the brake, power up)");
            return GSS_GREEN;
        }
        *color = C_GOOD;
        if (green) e_snprintf(buf, size, "Green - depart at %s (in %d:%02d)", dt, (int)(left / 60), (int)(left % 60));
        else if (left > 0) e_snprintf(buf, size, "Ready - wait for the green signal (departure %s, in %d:%02d)", dt,
                                      (int)(left / 60), (int)(left % 60));
        else e_snprintf(buf, size, "Ready - wait for the green signal (departure was %s)", dt);
        return GSS_READY;
    }
    return GSS_NONE;
}

/* T25: one pop-up when the stop status changes (the event pop-ups already explain arriving, the ready signal and the
   green exit signal) */
static void stop_status_popup(Game *g)
{
    char t[MSG_LEN];
    u32 col;
    int c = game_stop_status(g, t, (int)sizeof(t), &col);
    if (c == g->stop_status_prev) return;
    g->stop_status_prev = c;
    if (g->autopilot) return;
    if (c == GSS_MISPLACED || c == GSS_WRONG_DOORS || c == GSS_DWELL || c == GSS_CLOSING || c == GSS_TECH)
        game_msg(g, col, "%s", t);
    log_printf(LOG_INFO, "stop status %d: %s", c, t);
}

static void accel_drop(Game *g, const char *why)
{
    if (g->accel <= 1 || g->autopilot) return;      /* the autopilot may skip at x4 anywhere */
    g->accel = 1;
    g->accum = 0;
    g->accel_drops++;
    game_msg(g, C_WARN, "Time x1: %s", why);
    log_printf(LOG_INFO, "accel: drop to x1 (%s) count=%d", why, g->accel_drops);
}

static void on_event(Game *g, const RtEvent *e)
{
    const RtSimState *st = sim_state(g->sim);
    char clk[16];
    fmt_clock(clk, (int)sizeof(clk), (s32)st->clock_s);
    log_printf(LOG_INFO, "ev: step=%u clock=%s s=%.1f v=%.1f code=%d arg=%d", e->step, clk,
               (double)st->s_front_mm * 0.001, (double)st->speed_kmh, (int)e->code, (int)e->arg);
    snd_event(e, st);
    switch (e->code) {
    case RT_EV_MB_TRIP:
        game_msg(g, C_BAD, "Main breaker tripped (PK lamp): power lever to 0 (%s), then press %s to close it",
                 controls_key(GA_LEVER_ZERO), controls_key(GA_MAIN_BREAKER));
        break;
    case RT_EV_MB_REFUSED:
        if (e->arg == RT_MBT_LEVER) game_msg(g, C_WARN, "Main breaker won't close: power lever to 0 (%s) first", controls_key(GA_LEVER_ZERO));
        else if (e->arg == RT_MBT_PANTO) game_msg(g, C_WARN, "Main breaker won't close: raise the pantograph (%s) first", controls_key(GA_PANTO));
        else game_msg(g, C_WARN, "Main breaker won't close: no voltage in the wire here - roll on and try again");
        break;
    case RT_EV_LINE_LOST:
        if (st->panto == RT_PANTO_UP) game_msg(g, C_WARN, "No voltage in the overhead wire (neutral section): coast, power comes back after it");
        break;
    case RT_EV_TRACTION_BLOCKED:      /* T8: also when the lever is raised against an existing block (1 per s) */
        if (!g->autopilot) game_msg(g, C_WARN, "No traction: %s", tb_text(g, e->arg));
        break;
    case RT_EV_REVERSER_REFUSED:
        game_msg(g, C_WARN, "Reverser: stop the train and put the power lever to 0 (%s) first", controls_key(GA_LEVER_ZERO));
        break;
    case RT_EV_EMERGENCY:
        if (e->arg == RT_DSRC_ATP) game_msg(g, C_BAD, "EMERGENCY BRAKE by the JKV (see the JKV message)");
        else if (e->arg == RT_DSRC_VIGIL) game_msg(g, C_BAD, "EMERGENCY BRAKE by the vigilance device (see below)");
        else if (g->comb || g->dual)
            game_msg(g, C_BAD, "EMERGENCY BRAKE: after the stop press %s (or %s) to release it", controls_key(GA_BRAKE_LESS),
                     controls_key(GA_BRAKE_RUNNING));
        else game_msg(g, C_BAD, "EMERGENCY BRAKE (brake valve): after the stop press %s to release (RUNNING)", controls_key(GA_BRAKE_RUNNING));
        accel_drop(g, "emergency brake");
        break;
    case RT_EV_PATH_END: game_msg(g, C_BAD, "End of the route: stop now!"); break;
    case RT_EV_TILT:                                /* T23: Sm3 tilting speed class on / off */
        if (e->arg) game_msg(g, C_GOOD, "Tilting on (KALL. lamp): the JKV allows the tilting speeds (red LED) - above the signs");
        else if (!st->tilt_ok)
            game_msg(g, C_BAD, "TILT FAULT (K.VIKA lamp): normal train speeds now - the red LED drops. Slow down to it at once!");
        else game_msg(g, C_WARN, "Tilting speeds off (KR%% 0): the JKV supervises normal train speeds (as the signs)");
        if (!e->arg) accel_drop(g, "tilt fault");
        break;
    case RT_EV_SPAD:
        game_msg(g, C_BAD, "SPAD: you passed a red signal (Seis) without permission! Emergency brake, the run ends");
        accel_drop(g, "red signal passed");
        break;
    case RT_EV_SIG_PASSED_PERMITTED: game_msg(g, C_WARN, "Passed the red signal with permission: max 50 km/h until the next green signal"); break;
    case RT_EV_DEPARTURE_CLEARED:
        if (g->comb || g->dual) game_msg(g, C_GOOD, "Exit signal is green: leave at the departure time (power up: %s)", controls_key(GA_LEVER_UP));
        else game_msg(g, C_GOOD, "Exit signal is green: leave at the departure time (release the brake, power up)");
        break;
    case RT_EV_JKV_WARNING:
        game_msg(g, C_WARN, "JKV warning (beep): over the permitted speed %d km/h (red LED). Slow down: %s or brake %s",
                 (int)e->arg, controls_key(GA_LEVER_DOWN), controls_key(GA_BRAKE_MORE));
        accel_drop(g, "JKV warning");
        break;
    case RT_EV_JKV_ALARM:
        game_msg(g, C_BAD, "JKV ALARM: brake now (%s)! Permitted %d km/h - or the JKV brakes for you",
                 controls_key(GA_BRAKE_MORE), (int)e->arg);
        accel_drop(g, "JKV alarm");
        break;
    case RT_EV_JKV_INTERVENTION:
        game_msg(g, C_BAD, "JKV braked: you were over the permitted speed (red LED). Slow down; it releases below the warning limit");
        accel_drop(g, "JKV brake");
        break;
    case RT_EV_JKV_RELEASE: game_msg(g, C_INFO, "JKV brake released: you are under the limit again, power up when you like"); break;
    case RT_EV_JKV_EMERGENCY:
        if (e->arg) game_msg(g, C_BAD, "JKV EMERGENCY: you passed a red signal. Stop, then ask traffic control (%s)", controls_key(GA_PERMIT));
        else game_msg(g, C_BAD, "JKV EMERGENCY BRAKE: far too fast for the red LED. After the stop hold %s to release", controls_key(GA_JKV_ACK));
        accel_drop(g, "JKV emergency");
        break;
    case RT_EV_JKV_EMERG_RELEASE:
        if (g->comb || g->dual) { game_msg(g, C_INFO, "JKV emergency released: press %s (or %s), then go on", controls_key(GA_BRAKE_LESS),
                                controls_key(GA_BRAKE_RUNNING)); break; }
        game_msg(g, C_INFO, "JKV emergency released: brake valve to RUNNING (%s), then go on", controls_key(GA_BRAKE_RUNNING));
        break;
    case RT_EV_JKV_PERMIT: game_msg(g, C_GOOD, "Traffic control: permission to pass the red signal. Slowly; max 50 km/h after it"); break;
    case RT_EV_VIGIL_LAMP:
        if (g->accel > 1 && !g->autopilot) break;           /* T10: acknowledged for the driver while time runs faster */
        if (!g->autopilot)
            game_msg(g, C_WARN, "VIGILANCE (dead man's switch): press %s now or the train will emergency-brake", controls_keys(GA_VIGIL));
        break;
    case RT_EV_VIGIL_BUZZER:
        if (g->accel > 1 && !g->autopilot) break;
        game_msg(g, C_BAD, "VIGILANCE! Press %s NOW - emergency brake in 2 seconds", controls_keys(GA_VIGIL));
        break;
    case RT_EV_VIGIL_BRAKE:
        game_msg(g, C_BAD, "Vigilance brake: %s was not pressed in time. Stop, then press %s to release", controls_key(GA_VIGIL),
                 controls_key(GA_VIGIL));
        accel_drop(g, "vigilance brake");
        break;
    case RT_EV_VIGIL_RELEASE:
        if (g->comb || g->dual) { game_msg(g, C_INFO, "Vigilance brake released: press %s (or %s) and go on", controls_key(GA_BRAKE_LESS),
                                controls_key(GA_BRAKE_RUNNING)); break; }
        game_msg(g, C_INFO, "Vigilance brake released: brake valve to RUNNING (%s) and go on", controls_key(GA_BRAKE_RUNNING));
        break;
    case RT_EV_SVC_ARRIVED:
        if (g->have_svc && e->arg >= 0 && e->arg < (int)g->svc.n_stop && g->svc.stop[e->arg].kind == RT_STOP_COMMERCIAL) {
            int side = g->svc.stop[e->arg].side;
            if (side == RT_SIDE_LEFT) game_msg(g, C_INFO, "%s: platform on the LEFT - open the doors with %s", game_stop_name(g, e->arg), controls_key(GA_DOORS_LEFT));
            else if (side == RT_SIDE_RIGHT) game_msg(g, C_INFO, "%s: platform on the RIGHT - open the doors with %s", game_stop_name(g, e->arg), controls_key(GA_DOORS_RIGHT));
            else game_msg(g, C_INFO, "%s: open the doors (%s left / %s right)", game_stop_name(g, e->arg),
                          controls_key(GA_DOORS_LEFT), controls_key(GA_DOORS_RIGHT));
        }
        break;
    case RT_EV_SVC_DOORS_REFUSED:
        if (e->arg == RT_DREF_PLACE) {                 /* T25: badly placed at the stop: say where to go */
            char t[MSG_LEN];
            u32 col;
            if (game_stop_status(g, t, (int)sizeof(t), &col) == GSS_MISPLACED) game_msg(g, C_WARN, "%s", t);
            else game_msg(g, C_WARN, "Doors: the train is not at the stop mark");
        } else if (e->arg == RT_DREF_MOVING) game_msg(g, C_WARN, "Doors: stop the train first");
        else if (st->doors == RT_DOORS_CLOSING) game_msg(g, C_WARN, "Doors: closing, wait a moment");
        else game_msg(g, C_WARN, "Doors: already open (%s closes them)", controls_key(GA_DOORS_CLOSE));
        break;
    case RT_EV_SVC_DEPART_READY:
        if (g->comb || g->dual) game_msg(g, C_GOOD, "Doors locked (LAHTO lamp). Go when the signal is green and it is time: %s (the holding brake lets go)",
                              controls_key(GA_LEVER_UP));
        else game_msg(g, C_GOOD, "Conductor: ready to depart (LAHTO lamp). Go when the signal is green and it is time");
        break;
    case RT_EV_SVC_MISSED:
        game_msg(g, C_BAD, "Missed the stop at %s: brake earlier (the info display counts down the metres)", game_stop_name(g, e->arg));
        accel_drop(g, "missed stop");
        break;
    case RT_EV_SVC_END: game_msg(g, e->arg == RT_SVR_COMPLETE ? C_GOOD : C_BAD, e->arg == RT_SVR_COMPLETE ?
                                 "Service complete - the report card follows" : "Run ended - the report card follows"); break;
    case RT_EV_SCORE_PENALTY: {
        const RtScoreState *sc = rt_score_state(g->sim);
        char t[128], l[128];
        if (e->arg >= 0 && e->arg < RT_SCORE_MAX_PEN) {
            rt_penalty_text(g->sim, &sc->pen[e->arg], t, (int)sizeof(t));
            utf8_to_latin1(t, l, (int)sizeof(l));
            game_msg(g, C_BAD, "Penalty -%d: %s", (int)sc->pen[e->arg].points, l);
        }
        accel_drop(g, "penalty");
        break;
    }
    case RT_EV_SCORE_STOP: {
        const RtScoreState *sc = rt_score_state(g->sim);
        if (e->arg >= 0 && e->arg < RT_SCORE_MAX_STOPS) {
            const RtStopScore *ss = &sc->stop[e->arg];
            game_msg(g, C_GOOD, "%s: %.2f m from the mark, %+.0f s, %d points", game_stop_name(g, e->arg),
                     (double)ss->err_mm * 0.001, (double)ss->arr_delta_s10 * 0.1, (int)ss->pts_total);
        }
        break;
    }
    default: break;
    }
}

/* T10: explain a new JKV target once, when it first appears (driver only) */
static void jkv_target_popup(Game *g, const RtSimState *st)
{
    int c = st->jkv_on ? st->jkv_cause : RT_JKV_CAUSE_NONE;
    int dist = (int)(st->jkv_target_dist_mm / 1000), tgt = e_ftoi(st->jkv_target_kmh);
    if (c == g->jkv_cause_prev) return;
    if (st->speed_kmh < 1.0f && c != RT_JKV_CAUSE_NONE) return;   /* standing (e.g. at a platform): explain when moving */
    g->jkv_cause_prev = c;
    if (g->autopilot || c == RT_JKV_CAUSE_NONE) return;
    /* T25: a Seis target beyond the final stop (no route after the end of the run, e.g. past the Lahti platform) */
    if ((c == RT_JKV_CAUSE_OPASTIN || c == RT_JKV_CAUSE_SEIS || c == RT_JKV_CAUSE_VARATTU) && g->have_svc &&
        g->svc.n_stop > 0 && st->next_stop_idx == (int)g->svc.n_stop - 1 &&
        st->s_front_mm + st->jkv_target_dist_mm >= rt_service_stop_s(g->sim, (int)g->svc.n_stop - 1)) {
        game_msg(g, C_INFO, "%s is the end of this run: stop at the platform; the signal after it stays red",
                 game_stop_name(g, (int)g->svc.n_stop - 1));
        return;
    }
    switch (c) {
    case RT_JKV_CAUSE_OPASTIN:
        if (game_jkv_waiting(st)) break;            /* after a stop: the ODOTTAA BALIISI message explains it */
        /* T19: the exit signal of the next stop held until the departure (the train stops before it anyway) */
        if (st->sig_next_obj >= 0 && sim_signal_why(g->sim, (u32)st->sig_next_obj) == RT_SW_DEPARTURE &&
            st->jkv_target_dist_mm <= st->sig_next_dist_mm + 50000) {
            game_msg(g, C_INFO, "JKV target: %s's exit signal (red until departure) - you stop at the platform before it",
                     st->next_stop_idx >= 0 ? game_stop_name(g, st->next_stop_idx) : "the next stop");
            break;
        }
        /* T17 (play-test 4): the visible next signal is not red; the target is a signal further ahead */
        if (st->sig_next_obj >= 0 && st->sig_next_aspect != RT_ASPECT_SEIS && st->jkv_target_dist_mm > st->sig_next_dist_mm + 50000) {
            if (st->jkv_target_dist_mm > 999000)
                game_msg(g, C_WARN, "JKV OPASTIN: a signal further ahead (in %.1f km) shows STOP - the next signal says 'expect "
                         "stop'. Follow the red LED", (double)st->jkv_target_dist_mm * 0.000001);
            else
                game_msg(g, C_WARN, "JKV OPASTIN: a signal further ahead (in %d m) shows STOP - the next signal says 'expect "
                         "stop'. Follow the red LED", dist);
            break;
        }
        if (g_jkvMode)
            game_msg(g, C_WARN, "JKV OPASTIN: signal ahead shows STOP (red; maybe a train ahead). Slow down with the red LED; "
                     "if it turns green, the JKV learns it at the next balise");
        else
            game_msg(g, C_WARN, "JKV OPASTIN: signal ahead shows STOP (red; maybe a train ahead). Slow down with the red LED; "
                     "when it turns green the JKV lets you go");
        break;
    case RT_JKV_CAUSE_SEIS:
        game_msg(g, C_WARN, "JKV SEIS: red signal within %d m - max 10 km/h, stop before it (permission to pass: %s)", dist,
                 controls_key(GA_PERMIT));
        break;
    case RT_JKV_CAUSE_VAIHDE:
        game_msg(g, C_WARN, "JKV VAIHDE: switch to a side track ahead - be at %d km/h (yellow LED) in %d m", tgt, dist);
        break;
    case RT_JKV_CAUSE_NOPRAJ:
        if (st->jkv_target_kmh < st->speed_kmh)
            game_msg(g, C_INFO, "JKV NOP.RAJ.: lower speed limit ahead - %d km/h (yellow LED) in %d m", tgt, dist);
        break;
    case RT_JKV_CAUSE_VARATTU:
        game_msg(g, C_WARN, "JKV VARATTU: the track ahead is occupied by another train - stop before the red signal");
        break;
    }
}

void game_set_autopilot(Game *g, int on)
{
    if (!g->sim) return;
    if (on && !g->autopilot) {
        rt_autopilot_init(&g->ap, &g->path, g->have_svc ? &g->svc : 0, &g->consist);
        g->ap.lever = g->ctl.lever;
        g->ap.red_bar = g->ctl.brake_valve == RT_BV_SERVICE ? g->ctl.brake_reduction_bar : 0.0f;
        g->autopilot = 1;
        game_msg(g, C_INFO, "Autopilot ON (%s or any lever/brake key to take over)", controls_key(GA_AUTOPILOT));
    } else if (!on && g->autopilot) {
        g->autopilot = 0;
        controls_take_over(g);
        game_msg(g, C_INFO, "Autopilot off: you drive");
    }
    log_printf(LOG_INFO, "game: autopilot=%d", g->autopilot);
}

void game_run_steps(Game *g, int steps)
{
    RtEvent ev[32];
    int n, i, k;
    for (k = 0; k < steps; k++) {
        if (g->autopilot) rt_autopilot_step(&g->ap, g->sim, &g->ctl);
        else {
            controls_apply(g);
            /* T10: while time runs x2/x4 the vigilance device is acknowledged for the driver (a key edge each time it
               lights), so a time skip never ends in a vigilance brake; at x1 it works normally */
            if (g->accel > 1) {
                const RtSimState *vs = sim_state(g->sim);
                if (vs->vigil_level >= RT_VIG_LAMP && vs->vigil_level < RT_VIG_BRAKE) {
                    g->ctl.vigilance_ack = (u8)(g->vig_auto_prev ? 0 : 1);
                    if (g->ctl.vigilance_ack) {
                        g->vig_auto_count++;
                        log_printf(LOG_INFO, "vigil: auto-acknowledged at x%d (count %d)", g->accel, g->vig_auto_count);
                    }
                }
            }
            g->vig_auto_prev = g->ctl.vigilance_ack;
        }
        sim_input(g->sim, &g->ctl);
        sim_step(g->sim, 1);
        g->steps++;
        while ((n = sim_events(g->sim, ev, 32)) > 0)
            for (i = 0; i < n; i++) on_event(g, &ev[i]);
    }
}

int game_aid(const Game *g, GameAid *a)
{
    memset(a, 0, sizeof(*a));
#ifdef RT_AID_VERSION
    {
        RtAid r;
        memset(&r, 0, sizeof(r));
        if (!g->sim || !sim_aid(g->sim, &r) || r.cause == 0) return 0;
        a->ok = 1;
        a->next_kmh = r.next_kmh;
        a->next_dist_mm = r.next_dist_mm;
        a->brake_in_mm = r.brake_in_mm;
        a->brake_now = r.brake_now;
        a->cause = r.cause;
        return 1;
    }
#else
    (void)g;
    return 0;
#endif
}

/* T11: braking with the combined lever only (electric brake, train brake released) when a big slow-down is due:
   say once that the electric brake is gentle at speed */
static void weak_brake_check(Game *g, const RtSimState *st)
{
    GameAid a;
    int leverOnly, due;
    if (g->weak_brake_hint || g->autopilot || g->comb || g->dual || st->speed_kmh < 60.0f) return;   /* T17/T23: EMUs blend */
    leverOnly = g->drv.lever_step < 0 && g->drv.valve != BV_POS_EMERG && valve_reduction(g->drv.valve) <= 0.0f;
    if (!leverOnly) return;
    due = st->jkv_level >= RT_JKV_WARNING || (game_aid(g, &a) && a.brake_now);
    if (!due) return;
    g->weak_brake_hint = 1;
    game_msg(g, 0xFFFFD040, "The electric brake (%s) is gentle at high speed: for big slow-downs use the train brake too (%s)",
             controls_key(GA_LEVER_DOWN), controls_key(GA_BRAKE_MORE));
    log_printf(LOG_INFO, "hint: weak brake (lever %d, valve %d, jkv level %d, %.0f km/h)", g->drv.lever_step, g->drv.valve,
               (int)st->jkv_level, (double)st->speed_kmh);
}

/* T25 (S 9 into Lahti: braked with 1 of 7 EP steps, JKV warned, alarmed and braked twice): on a JKV warning / alarm
   or the aid's brake point while the brake demand is under 30 % on an EMU (dual handles or combined controller), say
   once per session how big a brake step is */
static void brake_step_check(Game *g, const RtSimState *st)
{
    GameAid a;
    int due;
    if (g->brake_step_hint || g->autopilot || !(g->comb || g->dual) || st->speed_kmh < 20.0f) return;
    if (st->brake_demand >= 0.3f || st->emergency) return;
    due = st->jkv_level >= RT_JKV_WARNING || (game_aid(g, &a) && a.brake_now);
    if (!due) return;
    g->brake_step_hint = 1;
    if (g->dual)
        game_msg(g, C_WARN, "Brake harder: each %s press is one step of 7 - for a big slow-down use 3-4 steps (%s %s %s)",
                 controls_key(GA_BRAKE_MORE), controls_key(GA_BRAKE_MORE), controls_key(GA_BRAKE_MORE), controls_key(GA_BRAKE_MORE));
    else
        game_msg(g, C_WARN, "Brake harder: each %s press is one 10 %% step - for a big slow-down use 3-4 steps (%s %s %s, 30-40 %%)",
                 controls_key(GA_BRAKE_MORE), controls_key(GA_BRAKE_MORE), controls_key(GA_BRAKE_MORE), controls_key(GA_BRAKE_MORE));
    log_printf(LOG_INFO, "hint: brake step (demand %.2f, jkv level %d, %.0f km/h)", (double)st->brake_demand,
               (int)st->jkv_level, (double)st->speed_kmh);
}

void game_update(Game *g, float dt)
{
    const RtSimState *st;
    int steps;
    float want;
    if (!g->ok || !g->sim) return;
    if (dt > 0.25f) dt = 0.25f;
    if (dt < 0.0f) dt = 0.0f;
    msg_age(g, dt);
    if (g->paused) return;
    /* fixed 60 Hz: fractional steps carried in accum (units of 1/65536 step) */
    want = dt * 60.0f * (float)g->accel;
    g->accum += (s64)(want * 65536.0f);
    steps = (int)(g->accum >> 16);
    if (steps > 8 * g->accel) { steps = 8 * g->accel; g->accum = 0; }
    g->accum -= (s64)steps << 16;
    game_run_steps(g, steps);
    st = sim_state(g->sim);
    jkv_target_popup(g, st);
    weak_brake_check(g, st);
    brake_step_check(g, st);
    stop_status_popup(g);
    if (g->accel > 1 && !g->autopilot) {            /* T10: time acceleration only on calm open line (driver) */
        const char *why = game_accel_block(g);
        if (why) accel_drop(g, why);
    }
    snd_frame(st, dt);
    if (e_ftoi(st->speed_kmh * 10.0f) > g->max_kmh_x10) g->max_kmh_x10 = e_ftoi(st->speed_kmh * 10.0f);
    if (st->svc_result != RT_SVR_RUNNING) g->end_timer += dt;
    /* T8: the JKV has no balise info on the next signal yet (after a stop) although the driver sees a proceed
       aspect: tell the driver once per occurrence why the JKV still supervises towards Seis */
    {
        int w = game_jkv_waiting(st);
        if (w && !g->jkv_wait_shown && !g->autopilot && st->speed_kmh > 0.0f) {
            game_msg(g, C_INFO, "JKV ODOTTAA BALIISI: after a stop it assumes red until the next balise. Creep on (max 35, "
                     "10 km/h near the signal); it lifts there");
            g->jkv_wait_shown = 1;
        }
        if (!w) g->jkv_wait_shown = 0;
    }
    if (st->t_s - g->last_log_t >= 10.0f) {
        char clk[16];
        g->last_log_t = st->t_s;
        fmt_clock(clk, (int)sizeof(clk), (s32)st->clock_s);
        log_printf(LOG_INFO, "drive: t=%.0f clock=%s s=%.1f v=%.1f limit=%d jkv_perm=%.0f jkv_tgt=%.0f cause=%d lever=%.2f "
                   "valve=%d red=%.2f bh=%.2f bp=%.2f bc=%.2f tilt=%d/%.1f cant=%d ap=%d accel=%d score=%d", (double)st->t_s, clk,
                   (double)st->s_front_mm * 0.001, (double)st->speed_kmh, (int)st->limit_kmh,
                   (double)st->jkv_permitted_kmh, (double)st->jkv_target_kmh, (int)st->jkv_cause, (double)g->ctl.lever,
                   (int)g->ctl.brake_valve, (double)g->ctl.brake_reduction_bar, (double)g->ctl.brake_handle, (double)st->bp_bar,
                   (double)(g->dual ? st->bc_avg_bar : st->bc_train_bar), (int)st->tilt_on, (double)st->tilt_deg, (int)st->cant_mm,
                   g->autopilot, g->accel, (int)st->score_total);
    }
}
