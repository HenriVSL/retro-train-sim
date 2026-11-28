/* main.cpp - Rata (Win98 front end, T6): WinMain, init order, main loop, screens.
   Screens: service select (data\services\*.svc + free run) -> JKV train data (pre-filled, confirm) -> drive
   (Esc = pause menu, F1 = key help) -> report card -> back to the menu.
   Loop: the sim runs at a fixed 60 Hz (game_update: steps from QPC time x time acceleration), rendering is
   display-locked by the engine (RInit.fpsTarget 60 = every 2nd blank of the 120 Hz VM refresh).
   Switches: -window, -svc ID (skip the menu), -free (free run on that service's path), -autopilot, -accel N,
   -bench N (N s of autopilot driving, report rata_bench.txt), -skip S (fast-forward S sim seconds first),
   -shot S (screenshot shots\rata_shot.bmp after S s), -exitafter S, -nojkvscreen, -log N, -logfile NAME. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdlib.h>

#include "rata.h"
#include "game.h"
#include "scene.h"
#include "panel.h"
#include "art.h"
#include "art_rects.h"
#include "snd.h"
#include "e_plat.h"
#include "e_input.h"
#include "e_file.h"
#include "e_prof.h"
#include "e_image.h"
#include "rt_jkv.h"
#include "help.h"
#include "options.h"
#include "menus.h"

Cfg  *g_cfg;
char  g_iniPath[E_PATH];
Font  g_fSmall, g_fMed, g_fBig, g_fTitle, g_fMono, g_fDigit, g_fText;
int   g_scrW = 800, g_scrH = 600, g_uiH = 600, g_viewPxH = 400, g_quality;
float g_uiK = 1.0f;

enum { APP_MENU, APP_JKV, APP_DRIVE, APP_REPORT, APP_HELP, APP_OPTIONS, APP_GALLERY, APP_SVCLIST, APP_CREDITS, APP_QUIT };
static int   s_app = APP_MENU, s_helpBack = APP_MENU, s_restart;
static SvcInfo s_svc[GAME_MAX_SVC];
static int   s_nsvc, s_menuSel, s_pauseSel, s_jkvSel, s_help, s_fps, s_shotN;
static RtJkvTrainData s_td;
static int   s_jkvFld[7], s_jkvN;                /* T17: JKV entry fields shown (fixed units: JL, SNJ, PIT, KR; T23 + tilt) */
static int   s_tiltFail;                         /* T23: practice "tilt failure" on the JKV screen (tilting trains) */
static int   s_bench;                    /* seconds, 0 = off */
static float s_benchT, s_runT, s_shotAt = -1.0f, s_exitAfter = -1.0f;
static int   s_secSim, s_secScene, s_secPanel, s_secUi, s_secPresent, s_cntTris, s_cntMdl, s_cntVtrk;
static char  s_curSvc[64], s_curFree[64];
static int   s_benchMinFpsFrames;
static float s_blink, s_wallT;
/* T11: -shotkm K1,K2,... = a back-buffer shot shots\<-shotname>_<metres>.bmp when the train front passes each km
   (-shotquit: exit after the last one); scene/model/neighbour-track triangle counts go to the log */
static s32   s_shotKm[16];
static int   s_nShotKm, s_shotKmI;
/* T14: camera name pop-up, rolling-stock gallery state */
static float s_camMsgT;
static int   s_galItem, s_galQ, s_galSpin = 1, s_galOk;
static float s_galAng = 0.6f, s_galZoom = 1.0f;
static Sheet s_galBg;                           /* A4's data\art\menu_gallery.bmp (optional) */
/* T20: -galleryshots [-galleryzooms Z1,Z2,..] [-shotname P]: every gallery item x every zoom, a shot
   shots\P_<item>_z<k>.bmp each (12 frames after the change), log line with triangles + batch-full flushes, then quit */
static int   s_galShots, s_galShotF, s_galShotZi, s_galNZ = 1;
static float s_galZ[8] = { 1.0f };

/* ---------------------------------------------------------------- helpers (rata.h) */
int utf8_to_latin1(const char *in, char *out, int n)
{
    int o = 0;
    const unsigned char *p = (const unsigned char *)in;
    if (n <= 0) return 0;
    while (*p && o < n - 1) {
        unsigned c = *p;
        if (c < 0x80) { out[o++] = (char)c; p++; }
        else if ((c & 0xE0) == 0xC0 && p[1]) {
            unsigned cp = ((c & 0x1F) << 6) | (p[1] & 0x3F);
            out[o++] = cp < 256 ? (char)cp : '?';
            p += 2;
        } else {
            out[o++] = '?';
            p++;
            while ((*p & 0xC0) == 0x80) p++;
        }
    }
    out[o] = 0;
    return o;
}

void fmt_clock(char *out, int n, s32 t)
{
    if (t < 0) t = 0;
    e_snprintf(out, n, "%02d:%02d:%02d", (int)(t / 3600), (int)(t / 60 % 60), (int)(t % 60));
}

float text_w(const Font *f, const char *s) { return (float)font_width(f, s) / (g_uiK > 0.0f ? g_uiK : 1.0f); }

float ui_px_x(float x) { float ox, oy; ui_origin(&ox, &oy); return ox + x * ui_scale(); }
float ui_px_y(float y) { float ox, oy; ui_origin(&ox, &oy); return oy + y * ui_scale(); }

/* T10: screen size -> the virtual UI space (800 x g_uiH) and the 3D view height */
static void screen_setup(int w, int h)
{
    g_scrW = w > 0 ? w : 800;
    g_scrH = h > 0 ? h : 600;
    g_uiK = (float)g_scrW / 800.0f;
    g_uiH = (g_scrH * 800 + g_scrW / 2) / g_scrW;
    if (g_uiH < 400) g_uiH = 400;
    g_viewPxH = e_ftoi((float)(g_uiH - PANEL_H) * (float)g_scrH / (float)g_uiH + 0.5f);
}

/* T10: GDI font atlas at the design size x the UI scale; smaller if the device's texture size can't hold it */
static void font_make(Font *f, const char *face, int designPx, int bold)
{
    int px = e_ftoi((float)designPx * g_uiK + 0.5f);
    if (r_caps()->maxTexW > 0 && r_caps()->maxTexW <= 256 && px > 34) px = 34;   /* 256-texel atlas (Voodoo3) */
    while (px >= 8) {
        if (font_create(f, face, px, bold, 0)) return;
        px -= 2;
    }
    font_create(f, face, designPx, bold, 0);
}

static void fonts_create(void)
{
    font_make(&g_fSmall, "Arial", 11, 0);
    font_make(&g_fMed, "Arial", 14, 1);
    font_make(&g_fBig, "Arial", 22, 1);
    font_make(&g_fTitle, "Arial", 32, 1);
    font_make(&g_fMono, "Courier New", 12, 1);
    font_make(&g_fDigit, "Courier New", 20, 1);
    font_make(&g_fText, "Arial", 13, 0);
}

void ui_textf(const Font *f, float x, float y, u32 argb, int align, const char *fmt, ...)
{
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    e_vsnprintf(buf, (int)sizeof(buf), fmt, ap);
    va_end(ap);
    ui_text(f, x, y, argb, align, buf);
}

/* ---------------------------------------------------------------- session */
static int start_session(const char *svcFile, const char *freePath)
{
    e_strlcpy(s_curSvc, svcFile, (int)sizeof(s_curSvc));
    e_strlcpy(s_curFree, freePath ? freePath : "", (int)sizeof(s_curFree));
    if (!game_load(&g_game, svcFile, freePath)) {
        log_printf(LOG_ERR, "err: could not load %s", svcFile);
        return 0;
    }
    menus_free_art();                               /* T17: menu backdrop textures out before the session's art */
    /* T17: A4's Sm5 desk for the combined controller; T23: A7's Sm3 desk for the dual handles (one desk at a time) */
    panel_set_desk(g_game.dual ? DESK_SM3 : (g_game.comb ? DESK_SM5 : DESK_SR2));
    if (!scene_init(&g_game.path)) { log_printf(LOG_ERR, "err: scene_init"); return 0; }
    scene_traffic_load(&g_game);                    /* T14: oncoming + parked trains */
    scene_set_camera(arg_int("-camera", 0, CAM_CAB));
    sim_jkv_get_train_data(g_game.sim, &s_td);
    s_jkvSel = 0;
    {   /* T17: fixed units (Sm5): JL fixed, PIT = units, no mass / brake weight */
        static const int all[6] = { 0, 1, 2, 3, 4, 5 }, fixedF[4] = { 0, 1, 2, 5 };
        int k;
        s_jkvN = s_td.jl == RT_JKV_JL_FIXED ? 4 : 6;
        for (k = 0; k < s_jkvN; k++) s_jkvFld[k] = s_jkvN == 4 ? fixedF[k] : all[k];
        if (sim_state(g_game.sim)->tilt_train) s_jkvFld[s_jkvN++] = 6;   /* T23: practice tilt failure */
        s_tiltFail = 0;
    }
    s_runT = 0.0f;
    log_printf(LOG_INFO, "session: start %s free=%s jkv jl=%d snj=%d pit=%d pai=%d jp=%d kr=%d", svcFile,
               freePath ? freePath : "-", s_td.jl, s_td.snj_kmh, s_td.pit_m, s_td.pai_t, s_td.jp_t, s_td.kr_pct);
    return 1;
}

static void build_report(void) { report_build(&g_game); }

/* ---------------------------------------------------------------- screens: input */
/* T14: the rolling-stock gallery (main menu "Trains (Junat)") */
static void gallery_enter(int item)
{
    s_galQ = g_quality;
    if (!s_galBg.ok) sheet_load(&s_galBg, "art\\menu_gallery.bmp", 0);
    gallery_set_stage(s_galBg.ok);
    s_galOk = gallery_open(s_galQ);
    s_galItem = item >= 0 && item < gallery_count() ? item : 0;
    s_app = APP_GALLERY;
}

static void gallery_input(float dt)
{
    int n = gallery_count();
    if (in_key_hit(VK_LEFT)) { s_galItem = (s_galItem + n - 1) % n; s_galZoom = 1.0f; }
    if (in_key_hit(VK_RIGHT)) { s_galItem = (s_galItem + 1) % n; s_galZoom = 1.0f; }
    if (in_key(VK_UP)) s_galZoom *= (float)exp(-0.9 * dt);
    if (in_key(VK_DOWN)) s_galZoom *= (float)exp(0.9 * dt);
    s_galZoom = E_CLAMP(s_galZoom, 0.25f, 2.5f);
    if (in_key_hit(VK_SPACE)) s_galSpin = !s_galSpin;
    if (s_galSpin) s_galAng += dt * 0.45f;
    if (in_key_hit('L')) { s_galQ = !s_galQ; s_galOk = gallery_open(s_galQ); }   /* lo / hi model set */
    if (in_key_hit(VK_ESCAPE) || in_key_hit(VK_RETURN) || in_key_hit(VK_BACK)) {
        gallery_close();
        sheet_free(&s_galBg);
        memset(&s_galBg, 0, sizeof(s_galBg));
        menus_load_art();
        s_app = APP_MENU;
    }
}

/* T17 main menu rows: Drive a service, Free run, Trains (T14), Help, Settings, Credits, Exit */
enum { MM_DRIVE, MM_FREE, MM_TRAINS, MM_HELP, MM_SETTINGS, MM_CREDITS, MM_EXIT, MM_COUNT };

static void svc_start(int pick, int freeRun)
{
    if (pick < 0 || pick >= s_nsvc) return;
    if (start_session(s_svc[pick].file, freeRun ? s_svc[pick].path : NULL)) s_app = APP_JKV;
    else { menus_load_art(); s_app = APP_SVCLIST; }
}

static void menu_input(void)
{
    if (in_key_hit(VK_UP)) s_menuSel = (s_menuSel + MM_COUNT - 1) % MM_COUNT;
    if (in_key_hit(VK_DOWN)) s_menuSel = (s_menuSel + 1) % MM_COUNT;
    if (in_key_hit(VK_ESCAPE)) s_app = APP_QUIT;
    if (in_key_hit(VK_F1)) { help_open(0); s_helpBack = APP_MENU; s_app = APP_HELP; return; }
    if (in_key_hit(VK_RETURN)) {
        switch (s_menuSel) {
        case MM_DRIVE: svclist_open(s_svc, s_nsvc, 0); s_app = APP_SVCLIST; break;
        case MM_FREE: svclist_open(s_svc, s_nsvc, 1); s_app = APP_SVCLIST; break;
        case MM_TRAINS: menus_free_art(); gallery_enter(0); break;
        case MM_HELP: help_open(0); s_helpBack = APP_MENU; s_app = APP_HELP; break;
        case MM_SETTINGS: options_open(); s_app = APP_OPTIONS; break;
        case MM_CREDITS: s_app = APP_CREDITS; break;
        default: s_app = APP_QUIT; break;
        }
    }
}

static void jkv_input(void)
{
    int d = 0, *v = NULL, step = 1, f, fixedUnit = s_td.jl == RT_JKV_JL_FIXED;
    if (s_jkvN <= 0) s_jkvN = 6;
    if (in_key_hit(VK_UP)) s_jkvSel = (s_jkvSel + s_jkvN - 1) % s_jkvN;
    if (in_key_hit(VK_DOWN)) s_jkvSel = (s_jkvSel + 1) % s_jkvN;
    if (in_key_hit(VK_LEFT)) d = -1;
    if (in_key_hit(VK_RIGHT)) d = 1;
    f = s_jkvFld[s_jkvSel % s_jkvN];
    switch (f) {
    case 0: if (d && !fixedUnit) s_td.jl = (s_td.jl + 3 + d) % 3; break;   /* T17: a fixed unit's JL is not editable */
    case 1: v = &s_td.snj_kmh; step = 10; break;
    case 2: v = &s_td.pit_m; step = fixedUnit ? 1 : 10; break;
    case 3: v = &s_td.pai_t; step = 10; break;
    case 4: v = &s_td.jp_t; step = 10; break;
    case 5: if (d) s_td.kr_pct = s_td.kr_pct ? 0 : 50; break;
    case 6: if (d) s_tiltFail = !s_tiltFail; break;          /* T23 */
    }
    if (v && d) { *v += d * step; if (*v < 0) *v = 0; }
    if (fixedUnit && f == 2) s_td.pit_m = E_CLAMP(s_td.pit_m, 1, 3);
    if (in_key_hit(VK_ESCAPE)) { game_free(&g_game); scene_free(); svclist_open(s_svc, s_nsvc, 0); s_app = APP_SVCLIST; }
    if (in_key_hit(VK_RETURN)) {
        sim_jkv_set_train_data(g_game.sim, &s_td);
        log_printf(LOG_INFO, "session: jkv data confirmed jl=%d snj=%d pit=%d pai=%d jp=%d kr=%d", s_td.jl, s_td.snj_kmh,
                   s_td.pit_m, s_td.pai_t, s_td.jp_t, s_td.kr_pct);
        s_app = APP_DRIVE;
        if (s_tiltFail && sim_state(g_game.sim)->tilt_train) {    /* T23: practice: the tilt system has failed */
            sim_set_tilt(g_game.sim, 0);
            g_game.tilt_fail = 1;
            log_printf(LOG_INFO, "session: practice tilt failure (sim_set_tilt 0)");
        }
        if (g_game.dual)
            game_msg(&g_game, 0xFFE8E8E8, "%s - F1 keys, Esc pause + help. Traction handle %s / %s, brake handle %s / %s",
                     g_game.title, controls_key(GA_LEVER_UP), controls_key(GA_LEVER_DOWN), controls_key(GA_BRAKE_MORE),
                     controls_key(GA_BRAKE_LESS));
        else if (g_game.comb)
            game_msg(&g_game, 0xFFE8E8E8, "%s - F1 keys, Esc pause + help. One controller: %s power (the holding brake lets go), "
                     "%s / %s brake", g_game.title, controls_key(GA_LEVER_UP), controls_key(GA_LEVER_DOWN), controls_key(GA_BRAKE_MORE));
        else
            game_msg(&g_game, 0xFFE8E8E8, "%s - F1 keys, Esc pause + help. Release the brake (%s), then power up (%s)",
                     g_game.title, controls_key(GA_BRAKE_RUNNING), controls_key(GA_LEVER_UP));
    }
}

static void drive_input(float dt)
{
    if (s_help && in_action_hit(GA_HELP)) { s_help = 0; return; }
    if (in_action_hit(GA_HELP)) s_help = 1;
    if (in_key_hit(VK_F11)) s_fps = !s_fps;
    if (g_game.paused) {
        if (in_key_hit(VK_UP)) s_pauseSel = (s_pauseSel + 5) % 6;
        if (in_key_hit(VK_DOWN)) s_pauseSel = (s_pauseSel + 1) % 6;
        if (in_action_hit(GA_PAUSE)) { g_game.paused = 0; snd_pause(0); return; }
        if (in_key_hit(VK_RETURN)) {
            switch (s_pauseSel) {
            case 0: g_game.paused = 0; snd_pause(0); break;
            case 1: help_open(1); s_helpBack = APP_DRIVE; s_app = APP_HELP; break;
            case 2: if (start_session(s_curSvc, s_curFree[0] ? s_curFree : NULL)) { s_app = APP_JKV; } break;
            case 3: build_report(); s_app = APP_REPORT; break;
            case 4: game_free(&g_game); scene_free(); menus_load_art(); s_app = APP_MENU; break;
            case 5: s_app = APP_QUIT; break;
            }
        }
        return;
    }
    if (in_action_hit(GA_PAUSE)) { g_game.paused = 1; s_pauseSel = 0; snd_pause(1); return; }
    if (in_action_hit(GA_CAMERA)) {                 /* T14: cab -> chase -> side -> trackside */
        scene_set_camera((scene_camera() + 1) % CAM_COUNT);
        s_camMsgT = 3.0f;
    }
    scene_camera_input(dt);
    controls_from_keys(&g_game, dt);
}

/* ---------------------------------------------------------------- screens: draw */
void draw_backdrop_plain(void)
{
    RVert2D v[4];
    float W = (float)g_scrW, H = (float)g_scrH;   /* ui_quad4_px: screen px */
    v[0].x = 0; v[0].y = 0; v[0].color = 0xFF1A2A40; v[0].u = v[0].v = 0;
    v[1].x = W; v[1].y = 0; v[1].color = 0xFF1A2A40; v[1].u = v[1].v = 0;
    v[2].x = W; v[2].y = H; v[2].color = 0xFF060A10; v[2].u = v[2].v = 0;
    v[3].x = 0; v[3].y = H; v[3].color = 0xFF060A10; v[3].u = v[3].v = 0;
    ui_quad4_px(0, v);
}

static void draw_backdrop(void)
{
    menus_backdrop();
    ui_rect(0, 0, SCR_W, 128, 0x90000000);
    ui_rect(0, 118, SCR_W, 3, 0xFFC03020);
    ui_text(&g_fTitle, 40, 50, 0xFFFFFFFF, 0, "RATA");
    ui_text(&g_fMed, 160, 64, 0xFFB0C0D0, 0, "Finnish train driver simulator  -  Helsinki - Riihim\xE4ki / Kerava / Lahti");
}

static void draw_menu(void)
{
    static const char *const it[MM_COUNT] = { "Drive a service", "Free run (practice, no timetable)", "Trains (Junat)",
                                              "Help (Ohje)", "Settings (Asetukset)", "Credits", "Exit" };
    static const char *const sub[MM_COUNT] = { "", "any train on its route: speed limits, signals and the JKV only",
                                               "the rolling stock in 3D", "how to drive: signals, JKV, the Sr2, Sm5 and Sm3 cabs, scoring",
                                               "video, sound, JKV, driving aids, camera, keys", "data sources and who made Rata", "" };
    char t[160];
    int i, nic = 0, nk = 0, ns = 0, last = svclist_last(s_svc, s_nsvc);
    float y = 150.0f;
    for (i = 0; i < s_nsvc; i++) { if (s_svc[i].pendolino) ns++; else if (s_svc[i].commuter) nk++; else nic++; }
    ui_begin(SCR_W, SCR_H);
    draw_backdrop();
    ui_rect(24, y - 10.0f, 500, (float)MM_COUNT * 50.0f + 12.0f, 0xA0000000);
    for (i = 0; i < MM_COUNT; i++) {
        int sel = i == s_menuSel;
        if (sel) ui_rect(30, y - 4, 488, 46, 0xC0406080);
        ui_text(&g_fBig, 46, y, sel ? 0xFFFFFFFF : 0xFFC0C8D0, 0, it[i]);
        if (i == MM_DRIVE) {
            if (last >= 0) e_snprintf(t, (int)sizeof(t), "%d InterCity, %d commuter, %d Pendolino    last: %s %s %s - %s", nic, nk, ns,
                                      s_svc[last].line[0] ? s_svc[last].line : s_svc[last].kind, s_svc[last].train, s_svc[last].from,
                                      s_svc[last].to);
            else e_snprintf(t, (int)sizeof(t), "%d InterCity (Sr2), %d commuter (Sm5), %d Pendolino (Sm3), real timetables", nic, nk, ns);
            ui_text(&g_fSmall, 48, y + 26, 0xFF90A0B0, 0, t);
        } else ui_text(&g_fSmall, 48, y + 26, 0xFF90A0B0, 0, sub[i]);
        y += 50.0f;
    }
    if (!s_nsvc) ui_text(&g_fMed, 46, y + 10.0f, 0xFFFF6060, 0, "No services found in data\\services");
    ui_rect(0, (float)SCR_H - 46.0f, SCR_W, 46.0f, 0xB0000000);
    ui_textf(&g_fSmall, 40, (float)(SCR_H - 40), 0xFFB0C0D0, 0, "Up/Down select   Enter open   F1 help   Esc quit      %dx%d   v%s",
             g_scrW, g_scrH, RATA_VERSION);
    ui_text(&g_fSmall, 40, (float)(SCR_H - 22), 0xFF8090A0, 0, "Source: Fintraffic / digitraffic.fi, license CC 4.0 BY");
    ui_end();
}

static void draw_jkv(void)
{
    static const char *const lbl[7] = { "JL   brake type", "SNJ  train max speed km/h", "PIT  train length m",
                                        "PAI  train mass t", "JP   brake weight t", "KR%  tilting (50 = tilt speeds)",
                                        "Practice: tilt system failed" };
    static const char *const jl[3] = { "R", "P", "G" };
    char v[32];
    int i, y = 190, fixedUnit = s_td.jl == RT_JKV_JL_FIXED;
    const RtSimState *st = sim_state(g_game.sim);
    ui_begin(SCR_W, SCR_H);
    draw_backdrop();
    ui_text(&g_fBig, 40, 140, 0xFFFFD040, 0, "JKV train data (junatiedot)");
    ui_text(&g_fMed, 420, 146, 0xFFB0C0D0, 0, g_game.title);
    ui_rect(80, 180, 460, (float)s_jkvN * 38.0f + 22.0f, 0xFF0C0C0C);
    for (i = 0; i < s_jkvN; i++) {
        int f = s_jkvFld[i], sel = i == s_jkvSel;
        const char *l = lbl[f];
        switch (f) {
        case 0:
            if (fixedUnit) { e_strlcpy(v, g_game.svc.lead[0] ? g_game.svc.lead : "FIX", (int)sizeof(v)); l = "JL   fixed unit (kiinte\xE4)"; }
            else e_strlcpy(v, s_td.jl >= 0 && s_td.jl < 3 ? jl[s_td.jl] : "?", (int)sizeof(v));
            break;
        case 1: e_snprintf(v, (int)sizeof(v), "%d", s_td.snj_kmh); break;
        case 2: e_snprintf(v, (int)sizeof(v), "%d", s_td.pit_m); if (fixedUnit) l = "PIT  units in the train"; break;
        case 3: e_snprintf(v, (int)sizeof(v), "%d", s_td.pai_t); break;
        case 4: e_snprintf(v, (int)sizeof(v), "%d", s_td.jp_t); break;
        case 6: e_strlcpy(v, s_tiltFail ? "[X]" : "[ ]", (int)sizeof(v)); break;
        default: e_snprintf(v, (int)sizeof(v), "%d", s_td.kr_pct); break;
        }
        if (sel) ui_rect(90, (float)y - 4, 440, 34, 0xFF402010);
        ui_text(&g_fMed, 104, (float)y + 2, (fixedUnit && f == 0) ? 0xFFC0A070 : (f == 6 ? 0xFF90D0FF : 0xFFFFD020), 0, l);
        ui_text(&g_fDigit, 510, (float)y, 0xFFFF3020, 2, v);
        y += 38;
    }
    y += 26;
    ui_rect(70, (float)y - 6, 660, 48, 0xA0000000);
    if (fixedUnit) {
        ui_textf(&g_fSmall, 80, (float)y, 0xFFB0C0D0, 0, "Fixed unit: %d x %s, %.0f m. Its braking data are stored in the unit "
                 "(%.2f m/s2): no mass or brake weight to enter.", g_game.n_units, g_game.svc.lead[0] ? g_game.svc.lead : "unit",
                 (double)st->length_m, (double)sim_jkv_decel(g_game.sim));
        if (st->tilt_train)                     /* T23: Sm3 */
            ui_text(&g_fSmall, 80, (float)y + 20, 0xFFB0C0D0, 0, s_tiltFail ? "Practice: the tilt has failed - normal train speeds (lower JKV limits) "
                    "from the start." : "PIT = units (1 or 2). KR% 50 = tilting speeds (JKV only). Practice: tilt failure.");
        else ui_text(&g_fSmall, 80, (float)y + 20, 0xFFB0C0D0, 0, "Check PIT = the number of units (1 or 2), then confirm.");
    } else {
        ui_textf(&g_fSmall, 80, (float)y, 0xFFB0C0D0, 0, "Pre-filled from the consist: %.0f t, %.0f m, brake weight %.0f %%.",
                 (double)st->mass_t, (double)st->length_m, (double)st->brake_pct);
        ui_text(&g_fSmall, 80, (float)y + 20, 0xFFB0C0D0, 0, "Wrong data gives wrong braking curves - check, then confirm.");
    }
    ui_text(&g_fSmall, 40, (float)(SCR_H - 40), 0xFF8090A0, 0, "Up/Down field   Left/Right change   Enter confirm   Esc back");
    ui_end();
}

/* T14: the gallery screen: backdrop, the turntable view, name / description / length. With A4's menu_gallery.bmp the
   model stands on its painted turntable (viewport centred on ART_MENU_GALLERY_STAGE_C) and the texts sit above it */
static void draw_gallery(void)
{
    const char *name, *fi, *en;
    float len, vy, vh, ty;
    int tris;
    gallery_info(s_galItem, &name, &fi, &en, &len, &tris);
    if (s_galBg.ok) {
        float cy = (float)ART_MENU_GALLERY_STAGE_C.y * (float)SCR_H / (float)ART_MENU_H;
        vy = cy - ((float)SCR_H - cy);
        vh = 2.0f * ((float)SCR_H - cy);
        ty = 14.0f;
    } else {
        vy = 128.0f;
        vh = (float)(SCR_H - 128 - 150);
        ty = vy + vh + 10.0f;
    }
    ui_begin(SCR_W, SCR_H);
    if (s_galBg.ok) tiles_draw_rect(&s_galBg.ts, 0, 0, ART_MENU_W, ART_MENU_H, 0.0f, 0.0f, (float)SCR_W, (float)SCR_H, 0xFFFFFFFF);
    else { draw_backdrop(); ui_rect(20, vy, 760, vh, 0xFF202830); }
    ui_end();
    if (s_galOk) {
        ui_begin(SCR_W, SCR_H);                     /* only for the virtual -> screen mapping */
        {
            float x0 = ui_px_x(s_galBg.ok ? 0.0f : 22.0f), y0 = ui_px_y(vy + 2.0f);
            float x1 = ui_px_x(s_galBg.ok ? 800.0f : 778.0f), y1 = ui_px_y(vy + vh - 2.0f);
            ui_end();
            gallery_draw(s_galItem, s_galAng, s_galZoom, x0, y0, x1 - x0, y1 - y0);
        }
    }
    ui_begin(SCR_W, SCR_H);
    if (s_galBg.ok) ui_rect(16, ty - 6, 768, 104, 0xB0000000);
    if (!s_galOk) ui_text(&g_fMed, 400, vy + vh * 0.5f, 0xFFFF8060, 1, "No 3D models found in data\\mesh");
    ui_textf(&g_fSmall, 776, ty, 0xFF90A0B0, 2, "Trains (Junat)   %d / %d   %s models", s_galItem + 1, gallery_count(),
             s_galQ ? "hi" : "lo");
    ui_text(&g_fBig, 30, ty, 0xFFFFD040, 0, name);
    ui_textf(&g_fMed, 30 + text_w(&g_fBig, name) + 20.0f, ty + 6, 0xFFC8D4E0, 0, "%s", fi);
    ui_text(&g_fMed, 30, ty + 36, 0xFFE0E0E0, 0, en);
    ui_textf(&g_fSmall, 30, ty + 62, 0xFFB0C0D0, 0, "Length %.1f m        3D model: %d triangles (nearest detail level, %s set)",
             (double)len, tris, s_galQ ? "hi" : "lo");
    ui_rect(16, (float)(SCR_H - 44), 520, 22, s_galBg.ok ? 0xA0000000 : 0);
    ui_text(&g_fSmall, 30, (float)(SCR_H - 40), 0xFFA0B0C0, 0,
            "Left/Right train   Up/Down zoom   Space stop/turn   L lo/hi models   Esc back");
    ui_end();
}

/* T14: small HUD for the outside cameras (the desk is hidden): speed, limit, JKV permitted, next signal */
static void draw_outside_hud(void)
{
    static const char *const asp[3] = { "Seis (stop)", "Aja 35", "Aja (go)" };
    const RtSimState *st = sim_state(g_game.sim);
    float y = scene_view_h() - 58.0f;
    char sig[48];
    int a = st->sig_next_aspect;
    if (st->sig_next_obj >= 0)
        e_snprintf(sig, (int)sizeof(sig), "%s %.1f km", (a >= 0 && a < (int)E_COUNT(asp)) ? asp[a] : "?",
                   (double)st->sig_next_dist_mm * 1e-6);
    else e_strlcpy(sig, "-", (int)sizeof(sig));
    ui_rect(6, y, 300, 52, 0xA0000000);
    ui_textf(&g_fBig, 14, y + 2, st->speed_kmh > (float)st->limit_kmh + 2.0f ? 0xFFFF5040 : 0xFFFFFFFF, 0, "%3.0f km/h",
             (double)st->speed_kmh);
    ui_textf(&g_fMed, 150, y + 4, 0xFFFFD040, 0, "limit %d", (int)st->limit_kmh);
    ui_textf(&g_fMed, 228, y + 4, 0xFFFF7060, 0, "JKV %.0f", (double)st->jkv_permitted_kmh);
    ui_textf(&g_fSmall, 14, y + 32, a == RT_ASPECT_SEIS ? 0xFFFF6050 : 0xFFB0FFB0, 0, "Next signal: %s", sig);
    ui_textf(&g_fSmall, 300, y + 32, 0xFF90A0B0, 2, "%s", scene_camera_name(scene_camera()));
}

static void draw_overlays(void)
{
    int i;
    float my = 8.0f;
    float vh = scene_view_h();                      /* T14: the whole screen in outside views without the desk */
    ui_begin(SCR_W, SCR_H);
    for (i = 0; i < g_game.nmsg; i++) {             /* T10: long messages wrap onto two lines */
        const Msg *m = &g_game.msg[i];
        float a = m->t > 5.0f ? (6.0f - m->t) : 1.0f;
        u32 al = (u32)e_ftoi(E_CLAMP(a, 0.0f, 1.0f) * 255.0f) << 24;
        char l1[MSG_LEN], l2[MSG_LEN];
        float w = text_w(&g_fMed, m->text), lh = (float)g_fMed.height / g_uiK + 2.0f;
        int nl = 1;
        e_strlcpy(l1, m->text, MSG_LEN);
        l2[0] = 0;
        if (w > 760.0f) {
            int n = (int)strlen(l1), best = -1, k;
            for (k = 0; k < n; k++) if (l1[k] == ' ' && (best < 0 || abs(k - n / 2) < abs(best - n / 2))) best = k;
            if (best > 0) { e_strlcpy(l2, l1 + best + 1, MSG_LEN); l1[best] = 0; nl = 2; }
            w = E_MAXF(text_w(&g_fMed, l1), text_w(&g_fMed, l2));
        }
        ui_rect(400.0f - w * 0.5f - 8.0f, my, w + 16.0f, lh * (float)nl + 4.0f, (al / 2) & 0xFF000000);
        ui_text(&g_fMed, 400.0f, my + 2.0f, (m->color & 0xFFFFFF) | al, 1, l1);
        if (nl > 1) ui_text(&g_fMed, 400.0f, my + 2.0f + lh, (m->color & 0xFFFFFF) | al, 1, l2);
        my += lh * (float)nl + 6.0f;
    }
    if (s_fps) {
        ui_textf(&g_fSmall, 794, vh - 20.0f, 0xFFFFFF60, 2, "%.1f fps  %.1f ms  %d tris", (double)(1000.0f / E_MAXF(prof_avg_frame_ms(), 0.1f)),
                 (double)prof_last_frame_ms(), scene_tris());
    }
    if (g_game.paused) {
        static const char *const it[6] = { "Continue", "Help (Ohje)", "Restart service", "End and show the report card",
                                           "Quit to menu", "Exit Rata" };
        ui_rect(250, 110, 300, 228, 0xD0101418);
        ui_text(&g_fBig, 400, 120, 0xFFFFD040, 1, "PAUSED");
        for (i = 0; i < 6; i++) {
            if (i == s_pauseSel) ui_rect(262, 160.0f + (float)i * 28.0f, 276, 24, 0x80406080);
            ui_text(&g_fMed, 400, 163.0f + (float)i * 28.0f, i == s_pauseSel ? 0xFFFFFFFF : 0xFFB0B0B0, 1, it[i]);
        }
    }
    if (s_help) {
        const char *lines[24];
        int n = controls_help_lines(lines, 24, g_game.dual ? RT_CTRL_DUAL : (g_game.comb ? RT_CTRL_COMBINED : RT_CTRL_LOCO));
        ui_rect(60, 40, 680, 34.0f + (float)n * 18.0f, 0xE0080C10);
        ui_text(&g_fMed, 76, 46, 0xFFFFD040, 0, g_game.dual ? "Sm3 Pendolino keys (Settings > Keys rebinds)   F1 close   Esc > Help" :
                g_game.comb ? "Sm5 keys (Settings > Keys rebinds)   F1 close   Esc > Help" :
                "Sr2 keys (Settings > Keys rebinds)   F1 close   Esc > Help explains more");
        for (i = 0; i < n; i++) ui_text(&g_fMono, 76, 68.0f + (float)i * 18.0f, 0xFFE0E0E0, 0, lines[i]);
    }
    if (!g_game.paused && !s_help) {                /* T25: what to do while standing at a stop (banner) */
        char t[MSG_LEN];
        u32 col;
        if (game_stop_status(&g_game, t, (int)sizeof(t), &col) != GSS_NONE) {
            float w = text_w(&g_fMed, t), lh = (float)g_fMed.height / g_uiK + 2.0f;
            float y = vh - (scene_panel_hidden() ? 96.0f : 30.0f);
            ui_rect(400.0f - w * 0.5f - 10.0f, y - 2.0f, w + 20.0f, lh + 6.0f, 0xC0000000);
            ui_text(&g_fMed, 400.0f, y + 1.0f, col, 1, t);
        }
    }
    if (g_game.autopilot && !s_help) ui_text(&g_fSmall, 8, vh - (scene_panel_hidden() ? 76.0f : 20.0f), 0xFF80C0FF, 0, "AUTOPILOT");
    if (scene_panel_hidden() && !g_game.paused && !s_help) draw_outside_hud();
    if (s_camMsgT > 0.0f) {                         /* T14: which camera, for 3 s after F2 */
        char t[96];
        e_snprintf(t, (int)sizeof(t), "Camera: %s (%s)%s", scene_camera_name(scene_camera()), controls_key(GA_CAMERA),
                   scene_camera() == CAM_CHASE || scene_camera() == CAM_SIDE ? "  arrows orbit / zoom, Home reset" :
                   (scene_camera() == CAM_TRACK ? "  Up: stand further ahead" : ""));
        ui_textf(&g_fMed, 794, 8 + (g_game.nmsg ? 30.0f * (float)g_game.nmsg : 0.0f), 0xFFE0E8F0, 2, "%s", t);
    }
    if (g_aidCue && !g_game.paused && !s_help) {   /* T11 driving aid: brake cue in the view's lower left corner (T17: own option) */
        GameAid a;
        if (game_aid(&g_game, &a) && sim_state(g_game.sim)->speed_kmh > (float)a.next_kmh + 3.0f) {
            char t[64];
            float y = vh - (scene_panel_hidden() ? (g_game.autopilot ? 120.0f : 100.0f) : (g_game.autopilot ? 64.0f : 44.0f));
            if (a.brake_now) {
                e_snprintf(t, (int)sizeof(t), "BRAKE NOW (%s)", controls_key(GA_BRAKE_MORE));
                ui_rect(6, y - 2, text_w(&g_fBig, t) + 12.0f, (float)g_fBig.height / g_uiK + 4.0f, 0xA0000000);
                ui_text(&g_fBig, 12, y, ((int)(s_blink * 3.0f) & 1) ? 0xFFFF3020 : 0xFFFFB020, 0, t);
            } else if (a.brake_in_mm > 0 && a.brake_in_mm <= 1000000) {
                e_snprintf(t, (int)sizeof(t), "BRAKE in %d m  (%d km/h)", (int)((a.brake_in_mm / 1000 + 9) / 10 * 10), (int)a.next_kmh);
                ui_rect(6, y + 4, text_w(&g_fMed, t) + 12.0f, (float)g_fMed.height / g_uiK + 4.0f, 0x90000000);
                ui_text(&g_fMed, 12, y + 6, 0xFFFFB040, 0, t);
            }
        }
    }
    ui_end();
}

static void draw_drive(void)
{
    static int n;
    if (n < 2) log_printf(LOG_INFO, "frame: draw_drive %d", n);
    prof_begin(s_secScene);
    scene_draw(&g_game);
    prof_end(s_secScene);
    prof_count(s_cntTris, scene_tris());
    {
        int mt, vt;
        scene_stats(&mt, &vt);
        prof_count(s_cntMdl, mt);
        prof_count(s_cntVtrk, vt);
    }
    if (n < 2) log_printf(LOG_INFO, "frame: scene done tris=%d", scene_tris());
    prof_begin(s_secPanel);
    if (!scene_panel_hidden()) panel_draw(&g_game, s_blink);     /* T14: outside views show the small HUD instead */
    prof_end(s_secPanel);
    if (n < 2) log_printf(LOG_INFO, "frame: panel done");
    prof_begin(s_secUi);
    draw_overlays();
    prof_end(s_secUi);
    n++;
}

/* ---------------------------------------------------------------- bench */
static void bench_write(void)
{
    char path[E_PATH], hdr[1024];
    const RtSimState *st = g_game.sim ? sim_state(g_game.sim) : NULL;
    RPace pc;
    r_pace_stats(&pc, 0);
    base_path(path, (int)sizeof(path), arg_str("-benchout", 0, "rata_bench.txt"));
    e_snprintf(hdr, (int)sizeof(hdr), "bench: rata build=\"%s %s\" svc=%s secs=%d accel=%d skip=%d\n"
               "bench: sim s_end_km=%.2f v_end=%.1f steps=%u clock=%u\n"
               "bench: pace presents=%d misses=%d worst_blanks=%d divisor=%d refresh=%.2f\n"
               "bench: scene draw=%.0f fog=%.0f..%.0f trees=%d res=%dx%d ui_k=%.3f",
               __DATE__, __TIME__, s_curSvc, s_bench, g_game.accel, arg_int("-skip", 0, 0),
               st ? (double)st->s_front_mm * 1e-6 : 0.0, st ? (double)st->speed_kmh : 0.0, g_game.steps,
               st ? st->clock_s : 0u, pc.presents, pc.misses, pc.worstBlanks, pc.divisor, (double)pc.refreshHz,
               (double)scene_cfg()->drawDist, (double)scene_cfg()->fogStart, (double)scene_cfg()->fogEnd, scene_cfg()->trees,
               g_scrW, g_scrH, (double)g_uiK);
    prof_write_report(path, hdr);
    log_printf(LOG_INFO, "bench: written %s", path);
}

/* ---------------------------------------------------------------- main */
static int app_main(HINSTANCE inst)
{
    char path[E_PATH];
    PlatInit pi;
    RInit ri;
    s64 qpf, last, now;
    int fs, r, rok, frame = 0;
    const char *svcArg;

    file_set_base_dir(plat_exe_dir());
    base_path(g_iniPath, (int)sizeof(g_iniPath), arg_str("-ini", 0, "rata.ini"));
    g_cfg = cfg_load(g_iniPath);
    s_bench = arg_int("-bench", 0, 0);
    base_path(path, (int)sizeof(path), arg_str("-logfile", 0, s_bench ? "rata_bench.log" : "rata.log"));
    log_open(path, arg_has("-log") ? arg_int("-log", 0, 1) + 1 : LOG_INFO);
    log_set_autoflush(1);
    log_printf(LOG_INFO, "boot: rata build=\"%s %s\" dir=%s", __DATE__, __TIME__, plat_exe_dir());
    plat_fpu_setup();
    prof_init(plat_now_us);
    s_secSim = prof_section("sim");
    s_secScene = prof_section("scene");
    s_secPanel = prof_section("panel");
    s_secUi = prof_section("overlay");
    s_secPresent = prof_section("present");
    s_cntTris = prof_section("scene_tris");
    s_cntMdl = prof_section("model_tris");          /* T11 */
    s_cntVtrk = prof_section("vtrk_tris");
    if (s_bench || arg_has("-exitafter")) plat_set_no_dialogs(1);

    fs = arg_has("-window") ? 0 : cfg_int(g_cfg, "video", "fullscreen", 1);
    /* T10: resolution from rata.ini [video] width/height (Options page) or -res W H; 800x600 if the mode fails */
    {
        int w = arg_has("-res") ? arg_int("-res", 0, 800) : cfg_int(g_cfg, "video", "width", 800);
        int h = arg_has("-res") ? arg_int("-res", 1, 600) : cfg_int(g_cfg, "video", "height", 600);
        if (w < 640 || h < 480 || w > 2048 || h > 1536) { w = 800; h = 600; }
        screen_setup(w, h);
    }
    g_quality = e_stricmp(cfg_str(g_cfg, "video", "quality", "low"), "high") == 0 ? 1 : 0;
    g_jkvMode = e_stricmp(cfg_str(g_cfg, "game", "jkv_mode", "helpful"), "realistic") == 0 ? 1 : 0;
    g_aids = cfg_int(g_cfg, "game", "aids", 1) ? 1 : 0;      /* T11 driving aids; T17: the next-restriction line */
    g_aidCue = cfg_int(g_cfg, "game", "aid_cue", 0) ? 1 : 0;  /* T17: BRAKE countdown cue, default off (play-test 4) */
    if (arg_has("-quality")) g_quality = e_stricmp(arg_str("-quality", 0, "low"), "high") == 0 ? 1 : 0;   /* T11 benches */
    log_printf(LOG_INFO, "boot: video %dx%d fs=%d ui=800x%d k=%.3f view_px=%d quality=%s jkv_mode=%s", g_scrW, g_scrH, fs,
               g_uiH, (double)g_uiK, g_viewPxH, g_quality ? "high" : "low", g_jkvMode ? "realistic" : "helpful");
    memset(&ri, 0, sizeof(ri));
    ri.width = g_scrW;
    ri.height = g_scrH;
    ri.bpp = 16;
    ri.fullscreen = fs;
    ri.fpsTarget = cfg_int(g_cfg, "video", "fps", 60);
    ri.wantWBuffer = cfg_int(g_cfg, "video", "wbuffer", 1);
    ri.maxTexSize = g_quality ? 512 : 256;   /* A5: 512 vehicle textures on high (cards that support it) */
    ri.texBudgetKB = g_scrW >= 1200 ? 16000 : 9000;   /* T10: x2 desk art on big screens (capped at 85 % of free VRAM) */
    ri.noCap = arg_has("-nocap");
    memset(&pi, 0, sizeof(pi));
    pi.title = "Rata";
    pi.wndClass = "RataWnd";
    pi.width = g_scrW;
    pi.height = g_scrH;
    pi.fullscreen = fs;
    if (!plat_init(inst, &pi)) { plat_error_box("Could not create the window."); log_close(); return 1; }
    ShowWindow((HWND)plat_hwnd(), SW_SHOWNORMAL);   /* CLAUDE.md 5: twice, a hidden window makes blits free */
    ShowWindow((HWND)plat_hwnd(), SW_SHOWNORMAL);
    SetForegroundWindow((HWND)plat_hwnd());
    rok = r_init(plat_hwnd(), &ri);
    if (!rok && (g_scrW != 800 || g_scrH != 600)) {
        /* T10: the chosen mode does not work on this card: fall back to 800x600 (the Options page lists real modes) */
        log_printf(LOG_WARN, "warn: video %dx%d failed, trying 800x600", g_scrW, g_scrH);
        plat_shutdown();
        screen_setup(800, 600);
        ri.width = pi.width = 800;
        ri.height = pi.height = 600;
        if (!plat_init(inst, &pi)) { plat_error_box("Could not create the window."); log_close(); return 1; }
        ShowWindow((HWND)plat_hwnd(), SW_SHOWNORMAL);
        ShowWindow((HWND)plat_hwnd(), SW_SHOWNORMAL);
        SetForegroundWindow((HWND)plat_hwnd());
        rok = r_init(plat_hwnd(), &ri);
    }
    if (!rok) {
        plat_error_box("Direct3D 6 initialisation failed. See rata.log.");
        plat_shutdown(); log_close(); return 1;
    }
    plat_fpu_setup();
    if (r_caps()->refreshHz > 0.0f) prof_set_period_us((s64)(1000000.0f / r_caps()->refreshHz));
    r = in_init(plat_hwnd(), 0);
    controls_setup();
    log_printf(LOG_INFO, "boot: input=%d refresh=%.2f divisor=%d", r, (double)r_caps()->refreshHz, r_caps()->vblankDivisor);
    snd_init(plat_hwnd());
    art_choose_scale();
    art_init();
    fonts_create();
    panel_init();
    s_nsvc = game_list_services(s_svc, GAME_MAX_SVC);
    log_printf(LOG_INFO, "boot: services=%d", s_nsvc);
    menus_load_art();

    /* direct start: -svc ID / -bench */
    svcArg = arg_str("-svc", 0, NULL);
    if ((svcArg || s_bench) && s_nsvc > 0) {
        int i, pick = 0;
        for (i = 0; svcArg && i < s_nsvc; i++)
            if (!e_stricmp(s_svc[i].id, svcArg) || !strncmp(s_svc[i].file, svcArg, strlen(svcArg))) { pick = i; break; }
        if (start_session(s_svc[pick].file, arg_has("-free") ? s_svc[pick].path : NULL)) {
            s_app = (arg_has("-nojkvscreen") || s_bench) ? APP_DRIVE : APP_JKV;
            if (arg_has("-tiltfail") && sim_state(g_game.sim)->tilt_train) {   /* T23 tests: practice tilt failure */
                sim_set_tilt(g_game.sim, 0);
                g_game.tilt_fail = 1;
                s_tiltFail = 1;
            }
            if (arg_has("-autopilot") || s_bench) game_set_autopilot(&g_game, 1);
            g_game.accel = arg_int("-accel", 0, 1);
            if (g_game.accel != 2 && g_game.accel != 4) g_game.accel = 1;
            if (arg_has("-skip")) {               /* fast-forward with the autopilot, no drawing */
                int ap = g_game.autopilot;
                if (!ap) game_set_autopilot(&g_game, 1);
                game_run_steps(&g_game, arg_int("-skip", 0, 0) * 60);
                if (!ap) game_set_autopilot(&g_game, 0);
                g_game.nmsg = 0;
                if (arg_has("-stopshort") && (g_game.dual || g_game.comb)) {
                    /* T25 shots: the autopilot on until D m before the next stop mark, then full service brake to a
                       standstill and one press of the platform-side door key (a driver who stopped short) */
                    const RtSimState *ss = sim_state(g_game.sim);
                    int k, side, guard;
                    s32 dmm = (s32)arg_int("-stopshort", 0, 250) * 1000;
                    game_set_autopilot(&g_game, 1);
                    for (guard = 0; guard < 3600 * 60 && !(ss->svc_phase == RT_SVP_RUN && ss->next_stop_idx > 0 &&
                                                            ss->next_stop_dist_mm <= dmm); guard++)
                        game_run_steps(&g_game, 1);
                    game_set_autopilot(&g_game, 0);
                    if (g_game.dual) { g_game.drv.lever_step = 0; g_game.drv.brake_step = RT_DUAL_BRAKE_STEPS; }
                    else g_game.drv.lever_step = -10;
                    for (guard = 0; guard < 600 * 60 && ss->speed_kmh > 0.0f; guard++) game_run_steps(&g_game, 1);
                    game_run_steps(&g_game, 60);
                    k = ss->next_stop_idx;
                    side = k >= 0 && k < (int)g_game.svc.n_stop ? g_game.svc.stop[k].side : RT_SIDE_RIGHT;
                    g_game.drv.door_cmd = side == RT_SIDE_LEFT ? 1 : 2;
                    game_run_steps(&g_game, 2);
                    log_printf(LOG_INFO, "boot: -stopshort: standing %.1f m before the mark, phase %d",
                               (double)ss->next_stop_dist_mm * 0.001, (int)ss->svc_phase);
                }
                log_printf(LOG_INFO, "boot: skipped %d s, s=%.1f", arg_int("-skip", 0, 0),
                           (double)sim_state(g_game.sim)->s_front_mm * 0.001);
            }
        }
    }
    if (arg_has("-helppage")) { help_set_page(arg_int("-helppage", 0, 0)); help_open(0); s_app = APP_HELP; }   /* T10 shots */
    if (arg_has("-options")) { options_open(); s_app = APP_OPTIONS; if (arg_has("-keys")) options_open_keys(); }
    /* T17 shots: -svclist [-svcfilter F] (0 all / 1 IC / 2 commuter / 3 Pendolino, T23), [-svcsel ID], -credits */
    if (arg_has("-svclist")) {
        if (arg_has("-svcfilter")) cfg_set_int(g_cfg, "game", "last_filter", arg_int("-svcfilter", 0, 0));
        if (arg_has("-svcsel")) cfg_set_str(g_cfg, "game", "last_service", arg_str("-svcsel", 0, ""));   /* T23 shots */
        svclist_open(s_svc, s_nsvc, 0);
        s_app = APP_SVCLIST;
    }
    if (arg_has("-credits")) s_app = APP_CREDITS;
    if (arg_has("-gallery")) {                      /* T14 shots: -gallery ITEM [-galleryq 0|1] [-galleryangle RAD] */
        gallery_enter(arg_int("-gallery", 0, 0));
        if (arg_has("-galleryq") && arg_int("-galleryq", 0, 0) != s_galQ) { s_galQ = !s_galQ; s_galOk = gallery_open(s_galQ); }
        s_galAng = arg_float("-galleryangle", 0, s_galAng);
        if (arg_has("-galleryangle")) s_galSpin = 0;
        if (arg_has("-galleryshots")) {
            const char *l = arg_str("-galleryzooms", 0, "1");
            s_galShots = 1;
            s_galSpin = 0;
            s_galNZ = 0;
            while (l && *l && s_galNZ < 8) {
                s_galZ[s_galNZ++] = E_CLAMP((float)atof(l), 0.25f, 2.5f);
                while (*l && *l != ',') l++;
                if (*l == ',') l++;
            }
            if (s_galNZ == 0) { s_galZ[0] = 1.0f; s_galNZ = 1; }
            s_galZoom = s_galZ[0];
        }
    }
    s_shotAt = arg_float("-shot", 0, -1.0f);
    {
        const char *l = arg_str("-shotkm", 0, NULL);
        while (l && *l && s_nShotKm < 16) {
            s_shotKm[s_nShotKm++] = (s32)(atof(l) * 1000000.0);
            while (*l && *l != ',') l++;
            if (*l == ',') l++;
        }
    }
    s_exitAfter = arg_float("-exitafter", 0, -1.0f);

    qpf = plat_qpf();
    last = plat_qpc();
    while (s_app != APP_QUIT) {
        float dt;
        if (!plat_pump()) break;
        now = plat_qpc();
        dt = (float)(now - last) / (float)qpf;
        last = now;
        if (dt > 0.25f) dt = 0.25f;
        s_blink += dt;
        s_wallT += dt;
        in_poll();
        if (in_key_hit(VK_F12)) s_shotN++;

        prof_begin(s_secSim);
        switch (s_app) {
        case APP_MENU: menu_input(); break;
        case APP_JKV: jkv_input(); break;
        case APP_HELP: if (help_input()) { help_close(); s_app = s_helpBack; } break;
        case APP_OPTIONS: {
            int r2 = options_input();
            if (r2 == 2) { s_restart = 1; s_app = APP_QUIT; }
            else if (r2) { menus_load_art(); s_app = APP_MENU; }
            break;
        }
        case APP_GALLERY: gallery_input(dt); break;
        case APP_SVCLIST: {
            int pick = 0, fr = 0, r3 = svclist_input(&pick, &fr);
            if (r3 == 1) s_app = APP_MENU;
            else if (r3 == 2) svc_start(pick, fr);
            break;
        }
        case APP_CREDITS: if (credits_input()) s_app = APP_MENU; break;
        case APP_DRIVE:
            if (s_camMsgT > 0.0f) s_camMsgT -= dt;
            drive_input(dt);
            if (s_app == APP_DRIVE) {
                game_update(&g_game, dt);
                s_runT += dt;
                if (g_game.end_timer > 5.0f && !s_bench) { build_report(); s_app = APP_REPORT; }
            }
            break;
        case APP_REPORT:
            {   /* T17 shots: -shotreport = screenshot of the report card (after the -skip run), then quit */
                static int repFrames;
                if (arg_has("-shotreport")) {
                    repFrames++;
                    if (repFrames == 20) s_shotAt = 0.0f;
                    if (repFrames == 30) { s_app = APP_QUIT; break; }
                }
            }
            if (report_input()) { game_free(&g_game); scene_free(); svclist_open(s_svc, s_nsvc, 0); s_app = APP_SVCLIST; }
            break;
        }
        prof_end(s_secSim);
        if (s_app == APP_QUIT) break;

        if (r_begin_frame(s_app == APP_DRIVE ? R_ZONLY : 0x000000)) {   /* drive: sky + ground + panel cover all */
            switch (s_app) {
            case APP_MENU: draw_menu(); break;
            case APP_JKV: draw_jkv(); break;
            case APP_HELP: help_draw(s_blink); break;
            case APP_OPTIONS: options_draw(); break;
            case APP_GALLERY: draw_gallery(); break;
            case APP_DRIVE: draw_drive(); break;
            case APP_REPORT: report_draw(); break;
            case APP_SVCLIST: svclist_draw(); break;
            case APP_CREDITS: credits_draw(); break;
            }
            r_end_frame();
            {   /* T11 -shotkm */
                const RtSimState *kst = (s_app == APP_DRIVE && g_game.sim) ? sim_state(g_game.sim) : NULL;
                while (kst && s_shotKmI < s_nShotKm && kst->s_front_mm > s_shotKm[s_shotKmI] + 150000) s_shotKmI++;
                if (kst && s_shotKmI < s_nShotKm && kst->s_front_mm >= s_shotKm[s_shotKmI]) {
                    char sp[E_PATH], rel[80];
                    int mt, vt;
                    base_path(sp, (int)sizeof(sp), "shots");
                    CreateDirectory(sp, NULL);
                    e_snprintf(rel, (int)sizeof(rel), "shots\\%s_%d.bmp", arg_str("-shotname", 0, "t11"), (int)(s_shotKm[s_shotKmI] / 1000));
                    base_path(sp, (int)sizeof(sp), rel);
                    r_save_bmp(sp);
                    scene_stats(&mt, &vt);
                    log_printf(LOG_INFO, "shot: %s s=%.3f km tris=%d model_tris=%d vtrk_tris=%d", sp, (double)kst->s_front_mm * 1e-6,
                               scene_tris(), mt, vt);
                    scene_log_models();
                    s_shotKmI++;
                    if (s_shotKmI >= s_nShotKm && arg_has("-shotquit")) s_app = APP_QUIT;
                }
            }
            if (s_app == APP_DRIVE && scene_pass_event() && arg_has("-shotpass")) {   /* T14 shots of a meeting */
                char sp[E_PATH], rel[64];
                static int passNo;
                base_path(sp, (int)sizeof(sp), "shots");
                CreateDirectory(sp, NULL);
                e_snprintf(rel, 64, "shots\\%s_%d.bmp", arg_str("-shotname", 0, "t14pass"), passNo++);
                base_path(sp, (int)sizeof(sp), rel);
                r_save_bmp(sp);
                log_printf(LOG_INFO, "shot: %s (oncoming pass) tris=%d", sp, scene_tris());
            }
            if (s_app == APP_GALLERY && s_galShots && ++s_galShotF >= 12) {   /* T20 gallery shots */
                char sp[E_PATH], rel[80];
                int gt, ge;
                base_path(sp, (int)sizeof(sp), "shots");
                CreateDirectory(sp, NULL);
                e_snprintf(rel, (int)sizeof(rel), "shots\\%s_%02d_z%d.bmp", arg_str("-shotname", 0, "gal"), s_galItem, s_galShotZi);
                base_path(sp, (int)sizeof(sp), rel);
                r_save_bmp(sp);
                gallery_stats(&gt, &ge);
                log_printf(LOG_INFO, "gallery: shot %s item=%d set=%s zoom=%.2f tris=%d early_flushes=%d", sp, s_galItem,
                           s_galQ ? "hi" : "lo", (double)s_galZoom, gt, ge);
                s_galShotF = 0;
                if (++s_galShotZi >= s_galNZ) { s_galShotZi = 0; s_galItem++; }
                if (s_galItem >= gallery_count()) s_app = APP_QUIT;
                else s_galZoom = s_galZ[s_galShotZi];
            }
            if (s_shotN > 0 || (s_shotAt >= 0.0f && s_wallT >= s_shotAt)) {
                char sp[E_PATH], rel[64];
                static int shotNo;
                CreateDirectory(plat_exe_dir(), NULL);
                base_path(sp, (int)sizeof(sp), "shots");
                CreateDirectory(sp, NULL);
                if (s_shotAt >= 0.0f && s_wallT >= s_shotAt) { e_strlcpy(rel, "shots\\rata_shot.bmp", 64); s_shotAt = -1.0f; }
                else e_snprintf(rel, 64, "shots\\rata_%03d.bmp", shotNo++);
                base_path(sp, (int)sizeof(sp), rel);
                r_save_bmp(sp);
                log_printf(LOG_INFO, "shot: %s", sp);
                if (s_shotN > 0) s_shotN--;
            }
            prof_begin(s_secPresent);
            r_present();
            prof_end(s_secPresent);
        } else {
            r_device_lost_check();
            plat_sleep(10);
        }
        prof_frame();
        frame++;
        if (frame <= 3) log_printf(LOG_INFO, "frame: %d done app=%d", frame, s_app);
        if (frame == 3 && !arg_has("-flush")) log_set_autoflush(0);
        if ((frame & 63) == 0) log_flush();
        if (s_bench && s_app == APP_DRIVE) {
            s_benchT += dt;
            if (s_benchT >= 2.0f && s_benchMinFpsFrames == 0) { prof_reset(); r_pace_stats(NULL, 1); s_benchMinFpsFrames = 1; }
            if (s_benchT >= (float)s_bench + 2.0f) { bench_write(); break; }
        }
        if (s_exitAfter > 0.0f && s_wallT >= s_exitAfter) break;
    }
    log_set_autoflush(1);
    log_printf(LOG_INFO, "boot: exit frames=%d", frame);
    game_free(&g_game);
    scene_free();
    panel_free();
    art_free();
    help_close();
    gallery_close();
    sheet_free(&s_galBg);
    menus_free_art();
    font_free(&g_fSmall); font_free(&g_fMed); font_free(&g_fBig); font_free(&g_fTitle); font_free(&g_fMono);
    font_free(&g_fDigit); font_free(&g_fText);
    snd_shutdown();
    in_shutdown();
    r_shutdown();
    plat_shutdown();
    log_close();
    cfg_free(g_cfg);
    return s_restart ? 2 : 0;
}

/* T10: Options > "Apply and restart": start a new rata.exe after this one released the display (same folder, the
   -ini / -window switches kept unless the display setting was changed in the menu) */
static void relaunch(void)
{
    char exe[MAX_PATH], dir[MAX_PATH], cmd[MAX_PATH * 2];
    char *slash;
    STARTUPINFO si;
    PROCESS_INFORMATION pr;
    if (!GetModuleFileName(NULL, exe, MAX_PATH)) return;
    e_strlcpy(dir, exe, MAX_PATH);
    slash = strrchr(dir, '\\');
    if (slash) *slash = 0;
    e_snprintf(cmd, (int)sizeof(cmd), "\"%s\"%s%s%s", exe, arg_has("-ini") ? " -ini " : "",
               arg_has("-ini") ? arg_str("-ini", 0, "rata.ini") : "",
               (arg_has("-window") && !options_display_changed()) ? " -window" : "");
    memset(&si, 0, sizeof(si));
    si.cb = sizeof(si);
    memset(&pr, 0, sizeof(pr));
    if (CreateProcess(NULL, cmd, NULL, NULL, FALSE, 0, NULL, dir, &si, &pr)) {
        CloseHandle(pr.hThread);
        CloseHandle(pr.hProcess);
    }
}

int WINAPI WinMain(HINSTANCE inst, HINSTANCE prev, LPSTR cmdLine, int show)
{
    static char buf[1024];
    char *argv[64];
    int argc;
    (void)prev; (void)show;
    argv[0] = (char *)"rata.exe";
    e_strlcpy(buf, cmdLine ? cmdLine : "", (int)sizeof(buf));
    argc = 1 + args_split(buf, argv + 1, E_COUNT(argv) - 1);
    args_init(argc, argv);
    if (app_main(inst) == 2) relaunch();
    return 0;
}
