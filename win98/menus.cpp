/* menus.cpp - see menus.h (T17). */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdlib.h>
#include <stdarg.h>

#include "menus.h"
#include "art.h"
#include "art_rects.h"
#include "e_input.h"

/* ---------------------------------------------------------------- backdrop */
static Sheet s_bg;
static int   s_bgTried;

void menus_load_art(void)
{
    if (s_bg.ok || s_bgTried) return;
    s_bgTried = 1;
    if (sheet_load_ui(&s_bg, "art\\menu_service.bmp", 0))
        log_printf(LOG_INFO, "menus: backdrop menu_service.bmp x%d tiles=%d", s_bg.k > 1 ? s_bg.k : 1, s_bg.ts.n);
}

void menus_free_art(void)
{
    sheet_free(&s_bg);
    s_bgTried = 0;
}

void menus_backdrop(void)
{
    if (s_bg.ok) tiles_draw_rect(&s_bg.ts, 0, 0, s_bg.ts.w, s_bg.ts.h, 0.0f, 0.0f, (float)SCR_W, (float)SCR_H, 0xFFFFFFFF);
    else draw_backdrop_plain();
}

static void hhmm(char *out, int n, s32 t)
{
    if (t < 0) { e_strlcpy(out, "--:--", n); return; }
    e_snprintf(out, n, "%02d:%02d", (int)(t / 3600), (int)(t / 60 % 60));
}

/* ---------------------------------------------------------------- service list */
/* T23: filter tabs All / InterCity (both routes) / Commuter / Pendolino; groups SVG_* (game.h) by line and route */
enum { F_ALL, F_IC, F_K, F_S, F_COUNT };
static const char *const kFilter[F_COUNT] = { "All services", "InterCity (Sr2)", "Commuter (Sm5)", "Pendolino (Sm3)" };
static const char *const kGroup[SVG_COUNT] = {
    "INTERCITY  -  Sr2 locomotive + coaches, Helsinki - Riihim\xE4ki",
    "COMMUTER K  -  Sm5 electric unit, Helsinki - Kerava",
    "PENDOLINO S  -  Sm3 tilting train, Helsinki - Lahti (oikorata)",
    "INTERCITY  -  Sr2 locomotive + coaches, Helsinki - Lahti (oikorata)" };
static const SvcInfo *s_svc;
static int s_n, s_sel, s_filter, s_free, s_top;

static int shown(int i)
{
    int gr = s_svc[i].group;
    switch (s_filter) {
    case F_IC: return gr == SVG_IC_RI || gr == SVG_IC_LH;
    case F_K: return gr == SVG_K;
    case F_S: return gr == SVG_S;
    }
    return 1;
}

int svclist_last(const SvcInfo *svc, int n)
{
    const char *id = cfg_str(g_cfg, "game", "last_service", "");
    int i;
    for (i = 0; id[0] && i < n; i++) if (!e_stricmp(svc[i].id, id)) return i;
    return -1;
}

static void fix_sel(int dir)
{
    int k;
    if (s_n <= 0) return;
    for (k = 0; k < s_n && !shown(s_sel); k++) s_sel = (s_sel + s_n + (dir < 0 ? -1 : 1)) % s_n;
}

void svclist_open(const SvcInfo *svc, int n, int freeRun)
{
    int last;
    s_svc = svc;
    s_n = n;
    s_free = freeRun;
    s_filter = cfg_int(g_cfg, "game", "last_filter", F_ALL);
    if (s_filter < 0 || s_filter >= F_COUNT) s_filter = F_ALL;
    last = svclist_last(svc, n);
    s_sel = last >= 0 ? last : 0;
    fix_sel(1);
    s_top = 0;
    menus_load_art();
}

/* short consist text: "Sr2 + 5 coaches", "Sm5 x2" */
static void consist_short(const SvcInfo *si, char *out, int n)
{
    const char *p = strchr(si->comp, '(');
    int k = p ? atoi(p + 1) : 0;
    if (si->pendolino) e_snprintf(out, n, "%s x%d", si->lead[0] ? si->lead : "Sm3", k > 0 ? k : 1);
    else if (si->commuter) e_snprintf(out, n, "%s x%d", si->lead[0] ? si->lead : "Sm5", k > 0 ? k : 1);
    else if (!e_stricmp(si->lead, "Edo")) e_snprintf(out, n, "Sr2 + %d coaches, push-pull", k);
    else e_snprintf(out, n, "Sr2 + %d coaches", k);
}

int svclist_input(int *pick, int *freeRun)
{
    int k;
    if (s_n <= 0) return in_key_hit(VK_ESCAPE) || in_key_hit(VK_RETURN) ? 1 : 0;
    if (in_key_hit(VK_UP)) { for (k = 0; k < s_n; k++) { s_sel = (s_sel + s_n - 1) % s_n; if (shown(s_sel)) break; } }
    if (in_key_hit(VK_DOWN)) { for (k = 0; k < s_n; k++) { s_sel = (s_sel + 1) % s_n; if (shown(s_sel)) break; } }
    if (in_key_hit(VK_LEFT) || in_key_hit(VK_RIGHT) || in_key_hit(VK_TAB)) {
        s_filter = (s_filter + (in_key_hit(VK_LEFT) ? F_COUNT - 1 : 1)) % F_COUNT;
        fix_sel(1);
        s_top = 0;
    }
    if (in_key_hit(VK_ESCAPE)) return 1;
    if (in_key_hit(VK_RETURN) || in_key_hit('F')) {
        *pick = s_sel;
        *freeRun = s_free || in_key_hit('F');
        cfg_set_str(g_cfg, "game", "last_service", s_svc[s_sel].id);
        cfg_set_int(g_cfg, "game", "last_filter", s_filter);
        if (!cfg_save(g_cfg, g_iniPath)) log_printf(LOG_WARN, "menus: could not save %s", g_iniPath);
        log_printf(LOG_INFO, "menus: start %s free=%d filter=%d", s_svc[s_sel].id, *freeRun, s_filter);
        return 2;
    }
    return 0;
}

#define LIST_X  20.0f
#define LIST_W  465.0f
#define LIST_Y  84.0f
#define ROW_H   40.0f
#define HEAD_H  26.0f

void svclist_draw(void)
{
    int g, i, row, nrows = 0, selRow = 0;
    float y, bottom = (float)SCR_H - 52.0f, tx;
    char t[160], c[64], a[16], b[16];
    /* row list: header (-1 - group) or service index */
    int rows[GAME_MAX_SVC + SVG_COUNT];
    for (g = 0; g < SVG_COUNT; g++) {
        int any = 0;
        for (i = 0; i < s_n; i++) if (shown(i) && s_svc[i].group == g) any = 1;
        if (!any) continue;
        rows[nrows++] = -1 - g;
        for (i = 0; i < s_n; i++) if (shown(i) && s_svc[i].group == g) { if (i == s_sel) selRow = nrows; rows[nrows++] = i; }
    }
    /* scroll so that the selected row is visible */
    if (selRow < s_top) s_top = selRow > 0 && rows[selRow - 1] < 0 ? selRow - 1 : selRow;
    for (;;) {
        float h = 0.0f;
        for (row = s_top; row <= selRow && row < nrows; row++) h += rows[row] < 0 ? HEAD_H : ROW_H;
        if (LIST_Y + h <= bottom - 4.0f || s_top >= selRow) break;
        s_top++;
    }
    ui_begin(SCR_W, SCR_H);
    menus_backdrop();
    ui_rect(0, 0, SCR_W, 72, 0xB0000000);
    ui_text(&g_fBig, 20, 10, 0xFFFFD040, 0, s_free ? "Free run: choose the train and the route" : "Choose a service");
    tx = 20.0f;
    for (i = 0; i < F_COUNT; i++) {                 /* filter tabs */
        float w = text_w(&g_fMed, kFilter[i]) + 16.0f;
        if (i == s_filter) ui_rect(tx - 4.0f, 42.0f, w, 22.0f, 0xFF406080);
        ui_text(&g_fMed, tx + 4.0f, 45.0f, i == s_filter ? 0xFFFFFFFF : 0xFFA0B0C0, 0, kFilter[i]);
        tx += w + 6.0f;
    }
    ui_text(&g_fSmall, 780, 48, 0xFF90A0B0, 2, "real timetables of 24.11.2026");
    ui_rect(LIST_X - 4.0f, LIST_Y - 6.0f, LIST_W + 8.0f, bottom - LIST_Y + 8.0f, 0xA0000000);
    y = LIST_Y;
    if (!s_n) ui_text(&g_fMed, LIST_X + 10.0f, y, 0xFFFF6060, 0, "No services found in data\\services");
    if (s_top > 0) ui_text(&g_fSmall, LIST_X + LIST_W - 4.0f, LIST_Y - 20.0f, 0xFFFFD040, 2, "more above (Up)");   /* T23 */
    for (row = s_top; row < nrows; row++) {
        int r = rows[row];
        float h = r < 0 ? HEAD_H : ROW_H;
        if (y + h > bottom) {
            ui_rect(LIST_X + LIST_W - 150.0f, bottom - 14.0f, 150.0f, 14.0f, 0xC0000000);
            ui_text(&g_fSmall, LIST_X + LIST_W - 4.0f, bottom - 13.0f, 0xFFFFD040, 2, "more below (Down)");
            break;
        }
        if (r < 0) {
            ui_text(&g_fMed, LIST_X + 6.0f, y + 4.0f, 0xFFFFD040, 0, kGroup[(-1 - r) % SVG_COUNT]);
            ui_rect(LIST_X + 6.0f, y + 22.0f, LIST_W - 12.0f, 1.0f, 0x80FFD040);
        } else {
            const SvcInfo *si = &s_svc[r];
            int sel = r == s_sel;
            if (sel) ui_rect(LIST_X, y, LIST_W, ROW_H - 3.0f, 0xC0406080);
            hhmm(a, (int)sizeof(a), si->dep);
            hhmm(b, (int)sizeof(b), si->arr);
            e_snprintf(t, (int)sizeof(t), "%s %s", si->line[0] ? si->line : si->kind, si->train);
            ui_text(&g_fMed, LIST_X + 10.0f, y + 3.0f, sel ? 0xFFFFFFFF : 0xFFE0E6EC, 0, t);
            e_snprintf(t, (int)sizeof(t), "%s %s  -  %s %s", si->from, a, si->to, b);
            ui_text(&g_fMed, LIST_X + 92.0f, y + 3.0f, sel ? 0xFFFFFFFF : 0xFFC8D0D8, 0, t);
            consist_short(si, c, (int)sizeof(c));
            e_snprintf(t, (int)sizeof(t), "%d stops     %s     %d m", si->n_stops, c, (int)si->len_m);
            ui_text(&g_fSmall, LIST_X + 92.0f, y + 21.0f, 0xFF9AAABA, 0, t);
        }
        y += h;
    }
    /* details of the selected service */
    if (s_n > 0) {
        const SvcInfo *si = &s_svc[s_sel];
        float dx = 504.0f, dw = 280.0f, dy = LIST_Y - 6.0f;
        int k, dur = si->arr >= 0 && si->dep >= 0 ? (int)((si->arr - si->dep) / 60) : 0;
        ui_rect(dx - 4.0f, dy, dw + 8.0f, bottom - dy + 2.0f, 0xD8000000);
        dy += 6.0f;
        e_snprintf(t, (int)sizeof(t), "%s %s", si->line[0] ? si->line : si->kind, si->train);
        ui_text(&g_fBig, dx + 6.0f, dy, 0xFFFFFFFF, 0, t);
        ui_text(&g_fMed, dx + dw - 4.0f, dy + 6.0f, 0xFFB0C0D0, 2, si->pendolino ? "Pendolino" : (si->commuter ? "commuter (l\xE4hijuna)" : "InterCity"));
        dy += 30.0f;
        hhmm(a, (int)sizeof(a), si->dep);
        hhmm(b, (int)sizeof(b), si->arr);
        e_snprintf(t, (int)sizeof(t), "%s %s - %s %s  (%d min)", si->from, a, si->to, b, dur);
        ui_text(&g_fText, dx + 6.0f, dy, 0xFFE0E6EC, 0, t);
        dy += 18.0f;
        {   /* composition, wrapped before its "(...)" part */
            char c1[96];
            const char *par = strchr(si->comp, '(');
            e_strlcpy(c1, si->comp, (int)sizeof(c1));
            if (par && par > si->comp) c1[par - si->comp] = 0;
            ui_text(&g_fSmall, dx + 6.0f, dy, 0xFFB0C0D0, 0, c1);
            dy += 15.0f;
            if (par) { ui_text(&g_fSmall, dx + 6.0f, dy, 0xFFB0C0D0, 0, par); dy += 15.0f; }
        }
        e_snprintf(t, (int)sizeof(t), "Train length %d m, %d stops after %s", (int)si->len_m, si->n_stops, si->from);
        ui_text(&g_fSmall, dx + 6.0f, dy, 0xFFB0C0D0, 0, t);
        dy += 15.0f;
        if (si->pendolino) e_strlcpy(t, "Cab: Sm3 - power lever + brake handle, tilting", (int)sizeof(t));
        else if (si->commuter) e_strlcpy(t, "Cab: Sm5 - one controller for power and brake", (int)sizeof(t));
        else if (!e_stricmp(si->lead, "Edo")) e_strlcpy(t, "Cab: Edo cab car (push-pull), Sr2 controls", (int)sizeof(t));
        else e_strlcpy(t, "Cab: Sr2 - power lever, brake valve, loco brake", (int)sizeof(t));
        ui_text(&g_fSmall, dx + 6.0f, dy, 0xFF90D0FF, 0, t);
        dy += 22.0f;
        ui_text(&g_fMed, dx + 6.0f, dy, 0xFFFFD040, 0, "Stops");
        dy += 20.0f;
        for (k = 0; k < si->n_list && dy < bottom - 14.0f; k++) {
            hhmm(a, (int)sizeof(a), si->stop_t[k]);
            ui_text(&g_fSmall, dx + 10.0f, dy, 0xFFC8D0D8, 0, a);
            ui_text(&g_fSmall, dx + 56.0f, dy, k == 0 || k == si->n_list - 1 ? 0xFFFFFFFF : 0xFFC8D0D8, 0, si->stop[k]);
            dy += 15.0f;
        }
    }
    ui_rect(0, (float)SCR_H - 46.0f, SCR_W, 46.0f, 0xB0000000);
    ui_text(&g_fSmall, 20, (float)(SCR_H - 40), 0xFFC0C8D0, 0, s_free ?
            "Up/Down train   Left/Right filter   Enter free run (no timetable)   Esc back" :
            "Up/Down service   Left/Right filter   Enter drive   F free run with this train   Esc back");
    ui_text(&g_fSmall, 20, (float)(SCR_H - 22), 0xFF8090A0, 0, "Source: Fintraffic / digitraffic.fi, license CC 4.0 BY");
    ui_end();
}

/* ---------------------------------------------------------------- report card */
enum { RR_GAP, RR_HEAD, RR_TEXT, RR_SMALL, RR_TABH, RR_STOP, RR_PASS, RR_PEN };
enum { RR_MAX = 160, RC_MAX = 9 };
typedef struct RRow { int kind; u32 col; char c[RC_MAX][96]; char big[200]; } RRow;   /* big: HEAD / TEXT / SMALL */
static RRow  s_rr[RR_MAX];
static int   s_nrr, s_rtop, s_textView, s_isSvc;
static char  s_rTitle[128], s_rResult[192], s_rTimes[128], s_rGrade, s_rScore[64], s_rPct[32];
static u32   s_rResCol;
static char  s_text[8192];
static char *s_tl[300];
static int   s_ntl, s_ttop;

static const float kStopX[RC_MAX] = { 30, 196, 262, 330, 396, 520, 578, 630, 690 };
static const float kPassX[RC_MAX] = { 30, 196, 262, 330, 690, 0, 0, 0, 0 };
static const float kPenX[RC_MAX] = { 30, 96, 166, 222, 0, 0, 0, 0, 0 };

static RRow *rr_add(int kind, u32 col)
{
    RRow *r;
    if (s_nrr >= RR_MAX) return &s_rr[RR_MAX - 1];
    r = &s_rr[s_nrr++];
    memset(r, 0, sizeof(*r));
    r->kind = kind;
    r->col = col;
    return r;
}

static void rr_text(int kind, u32 col, const char *fmt, ...)
{
    va_list ap;
    RRow *r = rr_add(kind, col);
    va_start(ap, fmt);
    e_vsnprintf(r->big, (int)sizeof(r->big), fmt, ap);
    va_end(ap);
}

static float rr_h(const RRow *r)
{
    switch (r->kind) {
    case RR_GAP: return 8.0f;
    case RR_HEAD: return 24.0f;
    case RR_TEXT: return 19.0f;
    default: return 16.0f;
    }
}

static void clk(char *out, int n, s32 t) { if (t < 0) e_strlcpy(out, "-", n); else fmt_clock(out, n, t); }

void report_build(const Game *g)
{
    const RtSimState *st = sim_state(g->sim);
    char raw[8192], t[160], l1[160];
    int i;
    s_nrr = 0; s_rtop = 0; s_textView = 0; s_ttop = 0;
    s_isSvc = g->have_svc;
    /* the core's text card (Tab), also logged */
    raw[0] = 0;
    if (g->have_svc) rt_report_card(g->sim, raw, (int)sizeof(raw));
    else e_snprintf(raw, (int)sizeof(raw), "FREE RUN\n\nDistance   %.1f km\nTime       %.0f s\nMax speed  %.1f km/h\n"
                    "Permissions to pass Seis: %d\n", (double)st->odo_mm * 1e-6, (double)st->t_s,
                    (double)g->max_kmh_x10 * 0.1, g->permit_count);
    utf8_to_latin1(raw, s_text, (int)sizeof(s_text));
    log_printf(LOG_INFO, "report:\n%s", s_text);
    s_ntl = 0;
    s_tl[s_ntl++] = s_text;
    for (i = 0; s_text[i] && s_ntl < 300; i++)
        if (s_text[i] == '\n') { s_text[i] = 0; s_tl[s_ntl++] = &s_text[i + 1]; }

    e_snprintf(s_rTitle, (int)sizeof(s_rTitle), "%s", g->title);
    s_rGrade = 0;
    s_rScore[0] = s_rPct[0] = s_rTimes[0] = 0;
    if (!g->have_svc) {
        e_strlcpy(s_rResult, "Free run (no timetable, no score)", (int)sizeof(s_rResult));
        s_rResCol = 0xFFE0E6EC;
        rr_text(RR_HEAD, 0xFFFFD040, "THE RUN");
        rr_text(RR_TEXT, 0xFFE0E6EC, "Distance %.1f km in %d min %02d s, max speed %.0f km/h", (double)st->odo_mm * 1e-6,
                (int)(st->t_s / 60.0f), (int)st->t_s % 60, (double)g->max_kmh_x10 * 0.1);
        rr_text(RR_TEXT, 0xFFE0E6EC, "Energy: %.1f kWh traction at the wheels, %.1f kWh fed back by the electric brake",
                (double)st->energy_kwh, (double)st->regen_kwh);
        rr_text(RR_TEXT, 0xFFE0E6EC, "Permissions to pass a red signal: %d", g->permit_count);
        return;
    }
    {
        const RtScoreState *sc = rt_score_state(g->sim);
        const RtService *sv = &g->svc;
        int last = (int)sv->n_stop - 1;
        s_rGrade = rt_score_grade(g->sim);
        e_snprintf(s_rScore, (int)sizeof(s_rScore), "%d / %d", (int)rt_score_total(g->sim), (int)sc->max_bonus);
        e_snprintf(s_rPct, (int)sizeof(s_rPct), "%d %%", rt_score_percent(g->sim));
        if (sc->run_over) {
            e_strlcpy(s_rResult, "RUN ENDED", (int)sizeof(s_rResult));
            for (i = 0; i < sc->n_pen && i < RT_SCORE_MAX_PEN; i++)
                if (sc->pen[i].code == sc->run_over) {
                    rt_penalty_text(g->sim, &sc->pen[i], t, (int)sizeof(t));
                    utf8_to_latin1(t, l1, (int)sizeof(l1));
                    e_snprintf(s_rResult, (int)sizeof(s_rResult), "RUN ENDED: %s", l1);
                    break;
                }
            s_rResCol = 0xFFFF6050;
        } else if (st->svc_result == RT_SVR_COMPLETE) { e_strlcpy(s_rResult, "Service complete", (int)sizeof(s_rResult)); s_rResCol = 0xFF70FF70; }
        else if (st->svc_result == RT_SVR_FAILED) { e_strlcpy(s_rResult, "Service failed: missed the terminus", (int)sizeof(s_rResult)); s_rResCol = 0xFFFF6050; }
        else {
            fmt_clock(t, (int)sizeof(t), (s32)st->clock_s);
            e_snprintf(s_rResult, (int)sizeof(s_rResult), "Not finished (ended at %s)", t);
            s_rResCol = 0xFFFFD040;
        }
        {
            char a[16], b[16], c[16];
            clk(a, 16, sv->stop[0].dep);
            if (last > 0 && last < RT_SCORE_MAX_STOPS && sc->stop[last].scored) {
                clk(b, 16, sc->stop[last].arr_clock);
                clk(c, 16, sv->stop[last].arr);
                e_snprintf(s_rTimes, (int)sizeof(s_rTimes), "Departure %s   arrival %s (timetable %s)", a, b, c);
            } else e_snprintf(s_rTimes, (int)sizeof(s_rTimes), "Departure %s", a);
        }
        /* stops */
        rr_text(RR_HEAD, 0xFFFFD040, "STOPS  (accuracy at the stop mark + arrival time + comfort, max 260 each)");
        {
            RRow *h = rr_add(RR_TABH, 0xFFFFE080);
            static const char *const hc[RC_MAX] = { "Stop", "Timetable", "Arrived", "Arrival", "Stop mark", "Accuracy", "Time",
                                                    "Comfort", "Points" };
            for (i = 0; i < RC_MAX; i++) e_strlcpy(h->c[i], hc[i], 96);
        }
        for (i = 1; i <= last && i < RT_SCORE_MAX_STOPS; i++) {
            const RtSvcStop *ss = &sv->stop[i];
            const RtStopScore *r = &sc->stop[i];
            RRow *row;
            if (ss->kind == RT_STOP_PASS) continue;
            row = rr_add(RR_STOP, 0xFFE0E6EC);
            e_snprintf(row->c[0], 96, "%s%s", game_stop_name(g, i), ss->kind == RT_STOP_TECHNICAL ? " (T)" : "");
            clk(row->c[1], 96, ss->arr);
            if (r->scored == 1) {
                int em = r->err_mm < 0 ? -r->err_mm : r->err_mm;
                clk(row->c[2], 96, r->arr_clock);
                if (r->arr_delta_s10 > -5 && r->arr_delta_s10 < 5) e_strlcpy(row->c[3], "on time", 96);
                else e_snprintf(row->c[3], 96, "%+d s %s", (int)(r->arr_delta_s10 / 10), r->arr_delta_s10 < 0 ? "early" : "late");
                e_snprintf(row->c[4], 96, "%.2f m %s", (double)em * 0.001, em < 50 ? "" : (r->err_mm < 0 ? "short" : "past"));
                e_snprintf(row->c[5], 96, "%d", (int)r->pts_acc);
                e_snprintf(row->c[6], 96, "%d", (int)r->pts_time);
                e_snprintf(row->c[7], 96, "%d", (int)r->pts_comfort);
                e_snprintf(row->c[8], 96, "%d", (int)r->pts_total);
            } else {
                e_strlcpy(row->c[2], r->missed ? "MISSED" : "-", 96);
                if (r->missed) row->col = 0xFFFF7060;
            }
        }
        /* timing points */
        rr_add(RR_GAP, 0);
        rr_text(RR_HEAD, 0xFFFFD040, "TIMING POINTS  %d of %d on time  (+%d)", (int)sc->n_pass_ok, (int)sc->n_pass, (int)sc->pass_bonus);
        rr_text(RR_SMALL, 0xFF9AAABA, "Stations passed without stopping: within %d s = %d, %d s = %d, late %d s / early %d s = %d, more = 0 "
                "(listed: not full)", (int)sc->cfg.pass_s[0], (int)sc->cfg.pass_pts[0], (int)sc->cfg.pass_s[1],
                (int)sc->cfg.pass_pts[1], (int)sc->cfg.pass_s[2], (int)sc->cfg.pass_early_s[2], (int)sc->cfg.pass_pts[2]);
        for (i = 1; i <= last && i < RT_SCORE_MAX_STOPS; i++) {
            const RtStopScore *r = &sc->stop[i];
            RRow *row;
            if (sv->stop[i].kind != RT_STOP_PASS || r->scored != 2 || r->pts_time >= sc->cfg.pass_pts[0]) continue;
            row = rr_add(RR_PASS, 0xFFE0E6EC);
            e_strlcpy(row->c[0], game_stop_name(g, i), 96);
            clk(row->c[1], 96, sv->stop[i].dep);
            clk(row->c[2], 96, r->arr_clock);
            e_snprintf(row->c[3], 96, "%+d s %s", (int)(r->arr_delta_s10 / 10), r->arr_delta_s10 < 0 ? "early" : "late");
            e_snprintf(row->c[4], 96, "+%d", (int)r->pts_time);
        }
        /* energy */
        rr_add(RR_GAP, 0);
        rr_text(RR_HEAD, 0xFFFFD040, "ENERGY  (driving style, max %d)", (int)sc->cfg.energy_pts[0]);
        if (sc->energy_done)
            rr_text(RR_TEXT, sc->energy_bonus > 0 ? 0xFF90FF90 : 0xFFFFB060,
                    "Used %.1f kWh = %d %% of the reference %.1f kWh   ->  +%d points", (double)sc->energy_used_kwh,
                    (int)sc->energy_pct, (double)sc->energy_ref_kwh, (int)sc->energy_bonus);
        else
            rr_text(RR_TEXT, 0xFFE0E6EC, "Used %.1f kWh = %d %% of the reference %.1f kWh   (awarded only for a complete service)",
                    (double)sc->energy_used_kwh, (int)sc->energy_pct, (double)sc->energy_ref_kwh);
        rr_text(RR_TEXT, 0xFFE0E6EC, "Coasting (power off, no brakes): %.1f %% of the running time", (double)sc->coast_pml * 0.1);
        rr_text(RR_SMALL, 0xFF9AAABA, "Used = %.1f kWh traction at the wheels - %d %% of the %.1f kWh the electric brake fed back.",
                (double)sc->energy_kwh, e_ftoi(sc->cfg.regen_credit * 100.0f), (double)sc->regen_kwh);
        rr_text(RR_SMALL, 0xFF9AAABA, "Reference = every section at the timetable's average speed. Coast where the timetable allows "
                "and brake electrically.");
        rr_text(RR_SMALL, 0xFF9AAABA, "Points: up to %d %% = %d, %d %% = %d, %d %% = %d, %d %% = %d, more = 0.", (int)sc->cfg.energy_pct[0],
                (int)sc->cfg.energy_pts[0], (int)sc->cfg.energy_pct[1], (int)sc->cfg.energy_pts[1], (int)sc->cfg.energy_pct[2],
                (int)sc->cfg.energy_pts[2], (int)sc->cfg.energy_pct[3], (int)sc->cfg.energy_pts[3]);
        /* penalties */
        rr_add(RR_GAP, 0);
        rr_text(RR_HEAD, sc->n_pen ? 0xFFFF8060 : 0xFFFFD040, "PENALTIES  %d  (-%d)", (int)sc->n_pen, (int)sc->penalty);
        if (!sc->n_pen) rr_text(RR_TEXT, 0xFF90FF90, "None - a clean run.");
        for (i = 0; i < sc->n_pen && i < RT_SCORE_MAX_PEN; i++) {
            const RtPenalty *p = &sc->pen[i];
            RRow *row = rr_add(RR_PEN, 0xFFFFC0B0);
            clk(row->c[0], 96, (s32)p->clock_s);
            e_snprintf(row->c[1], 96, "km %.3f", (double)p->s_mm * 1e-6);
            e_snprintf(row->c[2], 96, "-%d", (int)p->points);
            rt_penalty_text(g->sim, p, t, (int)sizeof(t));
            utf8_to_latin1(t, row->c[3], 96);
        }
        if (sc->n_pen > RT_SCORE_MAX_PEN) rr_text(RR_SMALL, 0xFF9AAABA, "... and %d more", (int)(sc->n_pen - RT_SCORE_MAX_PEN));
        rr_add(RR_GAP, 0);
        rr_text(RR_TEXT, 0xFFFFFFFF, "Total: bonus %d - penalties %d = %d of %d (%d %%)   Grade %c", (int)sc->bonus, (int)sc->penalty,
                (int)rt_score_total(g->sim), (int)sc->max_bonus, rt_score_percent(g->sim), s_rGrade);
        rr_text(RR_SMALL, 0xFF9AAABA, "Grades: S >= 95 %% and no penalties, A >= 85 %%, B >= 70 %%, C >= 50 %%, D below, F = the run ended.");
    }
}

static float rep_top(void) { return 132.0f; }
static float rep_bottom(void) { return (float)SCR_H - 46.0f; }

int report_input(void)
{
    int step = 1;
    if (in_key_hit(VK_RETURN) || in_key_hit(VK_ESCAPE)) return 1;
    if (in_key_hit(VK_TAB)) s_textView = !s_textView;
    if (s_textView) {
        if (in_key_hit(VK_DOWN) && s_ttop + 20 < s_ntl) s_ttop++;
        if (in_key_hit(VK_UP) && s_ttop > 0) s_ttop--;
        if (in_key_hit(VK_NEXT)) { s_ttop += 20; if (s_ttop > s_ntl - 1) s_ttop = s_ntl - 1; }
        if (in_key_hit(VK_PRIOR)) { s_ttop -= 20; if (s_ttop < 0) s_ttop = 0; }
        return 0;
    }
    if (in_key_hit(VK_NEXT) || in_key_hit(VK_PRIOR)) step = 15;
    if (in_key_hit(VK_DOWN) || in_key_hit(VK_NEXT)) {
        float h = 0.0f;
        int i;
        for (i = s_rtop; i < s_nrr; i++) h += rr_h(&s_rr[i]);
        while (step-- > 0 && h > rep_bottom() - rep_top() && s_rtop < s_nrr - 1) { h -= rr_h(&s_rr[s_rtop]); s_rtop++; }
    }
    if (in_key_hit(VK_UP) || in_key_hit(VK_PRIOR)) { s_rtop -= step; if (s_rtop < 0) s_rtop = 0; }
    return 0;
}

static u32 grade_col(char g)
{
    switch (g) {
    case 'S': return 0xFFFFD040;
    case 'A': return 0xFF70FF70;
    case 'B': return 0xFFB0FF80;
    case 'C': return 0xFFFFFF60;
    case 'D': return 0xFFFFB040;
    }
    return 0xFFFF5040;
}

void report_draw(void)
{
    int i, k;
    float y, bottom = rep_bottom();
    ui_begin(SCR_W, SCR_H);
    menus_backdrop();
    ui_rect(10, 8, 780, (float)SCR_H - 16.0f, 0xEC080C10);
    ui_text(&g_fBig, 24, 16, 0xFFFFD040, 0, "Report card");
    ui_text(&g_fMed, 24, 46, 0xFFFFFFFF, 0, s_rTitle);
    ui_text(&g_fMed, 24, 68, s_rResCol, 0, s_rResult);
    ui_text(&g_fSmall, 24, 90, 0xFFB0C0D0, 0, s_rTimes);
    if (s_rGrade) {
        ui_rect(640, 16, 136, 104, 0xFF182028);
        ui_text(&g_fSmall, 708, 20, 0xFFB0C0D0, 1, "GRADE");
        {
            char gs[2];
            gs[0] = s_rGrade; gs[1] = 0;
            ui_text(&g_fTitle, 708, 34, grade_col(s_rGrade), 1, gs);
        }
        ui_text(&g_fMed, 708, 76, 0xFFFFFFFF, 1, s_rScore);
        ui_text(&g_fSmall, 708, 98, 0xFFB0C0D0, 1, s_rPct);
    }
    ui_rect(20, 122, 760, 2, 0xFFC03020);
    if (s_textView) {
        y = rep_top();
        for (i = s_ttop; i < s_ntl && y < bottom - 14.0f; i++) { ui_text(&g_fMono, 24, y, 0xFFE0E0E0, 0, s_tl[i]); y += 15.0f; }
    } else {
        y = rep_top();
        for (i = s_rtop; i < s_nrr; i++) {
            const RRow *r = &s_rr[i];
            float h = rr_h(r);
            if (y + h > bottom) { ui_text(&g_fSmall, 776, bottom, 0xFFFFD040, 2, "more below (Down)"); break; }
            switch (r->kind) {
            case RR_HEAD: ui_text(&g_fMed, 24, y + 4.0f, r->col, 0, r->big); break;
            case RR_TEXT: ui_text(&g_fText, 30, y, r->col, 0, r->big); break;
            case RR_SMALL: ui_text(&g_fSmall, 30, y, r->col, 0, r->big); break;
            case RR_TABH:
                ui_rect(24, y - 1.0f, 752, h, 0xFF203040);
                for (k = 0; k < RC_MAX; k++) ui_text(&g_fSmall, kStopX[k], y, r->col, 0, r->c[k]);
                break;
            case RR_STOP:
                if (((i - s_rtop) & 1) == 0) ui_rect(24, y - 1.0f, 752, h, 0x14FFFFFF);
                for (k = 0; k < RC_MAX; k++)
                    ui_text(k == 8 ? &g_fMed : &g_fSmall, kStopX[k], y - (k == 8 ? 1.0f : 0.0f), k == 8 ? 0xFFFFFFFF : r->col, 0, r->c[k]);
                break;
            case RR_PASS:
                for (k = 0; k < 5; k++) ui_text(&g_fSmall, kPassX[k], y, r->col, 0, r->c[k]);
                break;
            case RR_PEN:
                for (k = 0; k < 4; k++) ui_text(&g_fSmall, kPenX[k], y, k == 2 ? 0xFFFF7060 : r->col, 0, r->c[k]);
                break;
            default: break;
            }
            y += h;
        }
        if (s_rtop > 0) ui_text(&g_fSmall, 776, rep_top() - 2.0f, 0xFFFFD040, 2, "more above (Up)");
    }
    ui_text(&g_fSmall, 24, (float)(SCR_H - 36), 0xFF8090A0, 0, s_isSvc ?
            "Up/Down/PgUp/PgDn scroll   Tab full text card (comfort details)   Enter back to the services" :
            "Tab text   Enter back to the services");
    ui_end();
}

/* ---------------------------------------------------------------- credits */
int credits_input(void)
{
    return in_key_hit(VK_ESCAPE) || in_key_hit(VK_RETURN) || in_key_hit(VK_BACK);
}

void credits_draw(void)
{
    static const struct { int f; u32 c; const char *t; } L[] = {
        { 2, 0xFFFFD040, "RATA " RATA_VERSION },
        { 1, 0xFFE0E6EC, "Finnish train driver simulator for Windows 98 - Helsinki - Riihim\xE4ki, Kerava and Lahti" },
        { 0, 0, "" },
        { 1, 0xFFFFD040, "Railway data" },
        { 3, 0xFFFFFFFF, "Source: Fintraffic / digitraffic.fi, license CC 4.0 BY" },
        { 3, 0xFFC8D0D8, "Tracks, heights, signals, balises, speed limits, stations and platforms from the Digitraffic Infra-API;" },
        { 3, 0xFFC8D0D8, "timetables, train compositions and the other trains of 24.11.2026 from the Digitraffic rail API." },
        { 3, 0xFFC8D0D8, "The data was modified: smoothed, combined and baked into the game's route files." },
        { 3, 0xFFC8D0D8, "Licence: Creative Commons Attribution 4.0 International, creativecommons.org/licenses/by/4.0/" },
        { 3, 0xFFC8D0D8, "Signal aspect capabilities of some signals were looked up from OpenStreetMap, \xA9 OpenStreetMap contributors (ODbL)." },
        { 0, 0, "" },
        { 1, 0xFFFFD040, "Made in the retro workshop" },
        { 3, 0xFFC8D0D8, "Engine: the workshop's own Direct3D 6 engine (from its earlier games), built with Visual C++ 6.0 on Windows 98." },
        { 3, 0xFFC8D0D8, "Sim core (physics, air brakes, JKV, signalling, service, scoring, autopilot), route baker, cab desks, 3D models," },
        { 3, 0xFFC8D0D8, "world art, help pictures and every sound: written and generated for Rata (Python generators, no samples)." },
        { 3, 0xFFC8D0D8, "Real-world references: Finnish railway rules, the VR Sr2, HSL Sm5 and VR Sm3 cabs (photos only for the look)." },
        { 3, 0xFFC8D0D8, "UI text uses the Windows system fonts (Arial, Courier New, Tahoma)." },
        { 0, 0, "" },
        { 1, 0xFFFFD040, "Licence" },
        { 3, 0xFFC8D0D8, "Code: MIT licence. Data: CC BY 4.0 (Fintraffic). See the README." },
        { 3, 0xFFC8D0D8, "Not affiliated with Fintraffic, VR, HSL, Stadler or Alstom." } };
    int i;
    float y = 40.0f;
    ui_begin(SCR_W, SCR_H);
    menus_backdrop();
    ui_rect(10, 20, 780, (float)SCR_H - 40.0f, 0xEC080C10);
    for (i = 0; i < (int)E_COUNT(L); i++) {
        const Font *f = L[i].f == 2 ? &g_fTitle : (L[i].f == 1 ? &g_fMed : &g_fSmall);
        if (!L[i].t[0]) { y += 10.0f; continue; }
        ui_text(f, 30, y, L[i].c, 0, L[i].t);
        y += L[i].f == 2 ? 44.0f : (L[i].f == 1 ? 22.0f : 16.0f);
    }
    ui_text(&g_fSmall, 30, (float)(SCR_H - 46), 0xFF8090A0, 0, "Esc / Enter back");
    ui_end();
}
