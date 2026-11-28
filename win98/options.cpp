/* options.cpp - see options.h (T10; T17: the Settings menu with camera options, the split driving aids and the key
   binding page). */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdarg.h>

#include "game.h"
#include "options.h"
#include "snd.h"
#include "e_input.h"

enum { OPT_RES, OPT_DISPLAY, OPT_QUALITY, OPT_JKV, OPT_AIDS, OPT_CUE, OPT_VOLUME, OPT_CAMPANEL, OPT_CAMSMOOTH, OPT_CAMTILT,
       OPT_OUTDIST, OPT_KEYS, OPT_APPLY, OPT_BACK, OPT_COUNT };
enum { MAX_RES = 8 };

static const int kWant[6][2] = { { 800, 600 }, { 1024, 768 }, { 1280, 960 }, { 1280, 1024 }, { 1400, 1050 }, { 1600, 1200 } };
static int s_mw[MAX_RES], s_mh[MAX_RES], s_nm;
static int s_res, s_fs, s_q, s_jkv, s_aids, s_cue, s_vol, s_sel, s_camPanel, s_camSmooth, s_outDist, s_camTilt;
static int s_res0, s_fs0, s_q0;                 /* what the running game uses */
static int s_dispChanged;
/* T17 key page */
static int   s_keys, s_ksel, s_kslot, s_ktop, s_cap;
static char  s_kmsg[160];
static u32   s_kmsgCol;

static int mode_listed(int w, int h)
{
    int i, n = r_mode_count(), mw, mh, mb;
    for (i = 0; i < n; i++)
        if (r_mode_at(i, &mw, &mh, &mb) && mw == w && mh == h && mb == 16) return 1;
    return 0;
}

static void add_mode(int w, int h)
{
    int i;
    for (i = 0; i < s_nm; i++) if (s_mw[i] == w && s_mh[i] == h) return;
    if (s_nm < MAX_RES) { s_mw[s_nm] = w; s_mh[s_nm] = h; s_nm++; }
}

void options_open(void)
{
    int i, w, h;
    s_nm = 0;
    for (i = 0; i < 6; i++)
        if ((kWant[i][0] == 800 && kWant[i][1] == 600) || mode_listed(kWant[i][0], kWant[i][1]) ||
            (kWant[i][0] == g_scrW && kWant[i][1] == g_scrH))
            add_mode(kWant[i][0], kWant[i][1]);
    add_mode(g_scrW, g_scrH);                     /* e.g. started with -res */
    w = cfg_int(g_cfg, "video", "width", g_scrW);
    h = cfg_int(g_cfg, "video", "height", g_scrH);
    s_res = 0;
    s_res0 = 0;
    for (i = 0; i < s_nm; i++) {
        if (s_mw[i] == w && s_mh[i] == h) s_res = i;
        if (s_mw[i] == g_scrW && s_mh[i] == g_scrH) s_res0 = i;
    }
    s_fs0 = arg_has("-window") ? 0 : cfg_int(g_cfg, "video", "fullscreen", 1);
    s_fs = s_fs0;
    s_q0 = g_quality;
    s_q = e_stricmp(cfg_str(g_cfg, "video", "quality", "low"), "high") == 0 ? 1 : 0;
    s_jkv = g_jkvMode;
    s_aids = g_aids;
    s_cue = g_aidCue;
    s_vol = e_ftoi(snd_volume() * 10.0f + 0.5f);
    s_camPanel = cfg_int(g_cfg, "camera", "panel", 0) ? 1 : 0;
    s_camSmooth = cfg_int(g_cfg, "scene", "camSmooth", 1) ? 1 : 0;
    s_camTilt = cfg_int(g_cfg, "camera", "tilt", 2);           /* T23: 2 cant + Sm3 tilt, 1 Sm3 tilt only, 0 off */
    s_camTilt = E_CLAMP(s_camTilt, 0, 2);
    s_outDist = e_ftoi(cfg_float(g_cfg, "camera", "outDist", g_quality ? 1800.0f : 1200.0f) / 100.0f) * 100;
    s_outDist = E_CLAMP(s_outDist, 700, 1800);
    s_sel = 0;
    s_keys = 0;
    s_cap = 0;
    {
        char list[160];
        list[0] = 0;
        for (i = 0; i < s_nm; i++) {
            char t[16];
            e_snprintf(t, (int)sizeof(t), "%s%dx%d", i ? " " : "", s_mw[i], s_mh[i]);
            e_strlcpy(list + strlen(list), t, (int)sizeof(list) - (int)strlen(list));
        }
        log_printf(LOG_INFO, "options: open modes=%d [%s] (device lists %d modes)", s_nm, list, r_mode_count());
    }
}

int options_display_changed(void) { return s_dispChanged; }

static void save(void)
{
    cfg_set_int(g_cfg, "video", "width", s_mw[s_res]);
    cfg_set_int(g_cfg, "video", "height", s_mh[s_res]);
    if (s_fs != s_fs0 || s_dispChanged) cfg_set_int(g_cfg, "video", "fullscreen", s_fs);
    cfg_set_str(g_cfg, "video", "quality", s_q ? "high" : "low");
    cfg_set_str(g_cfg, "game", "jkv_mode", s_jkv ? "realistic" : "helpful");
    cfg_set_int(g_cfg, "game", "aids", s_aids);
    cfg_set_int(g_cfg, "game", "aid_cue", s_cue);
    cfg_set_float(g_cfg, "sound", "volume", (float)s_vol * 0.1f);
    cfg_set_int(g_cfg, "camera", "panel", s_camPanel);
    cfg_set_int(g_cfg, "scene", "camSmooth", s_camSmooth);
    cfg_set_int(g_cfg, "camera", "tilt", s_camTilt);
    cfg_set_int(g_cfg, "camera", "outDist", s_outDist);
    if (!cfg_save(g_cfg, g_iniPath)) log_printf(LOG_WARN, "options: could not save %s", g_iniPath);
    log_printf(LOG_INFO, "options: saved res=%dx%d fs=%d quality=%s jkv=%s aids=%d cue=%d volume=%.1f cam panel=%d smooth=%d "
               "tilt=%d outdist=%d", s_mw[s_res], s_mh[s_res], s_fs, s_q ? "high" : "low", s_jkv ? "realistic" : "helpful", s_aids,
               s_cue, (double)s_vol * 0.1, s_camPanel, s_camSmooth, s_camTilt, s_outDist);
}

static int pending(void) { return s_res != s_res0 || s_fs != s_fs0 || s_q != s_q0; }

/* ---------------------------------------------------------------- T17 key binding page */
enum { KROW_RESET = GA_COUNT, KROW_BACK, KROW_COUNT };
#define KROW_H   18.0f
#define KTOP     104.0f

static float keys_bottom(void) { return (float)SCR_H - 74.0f; }
static int   keys_visible(void) { return (int)((keys_bottom() - KTOP) / KROW_H); }

static void slot_name(int a, int slot, char *out, int n)
{
    char t[48];
    const InBinding *b = in_binding(a, slot);
    if (!b->kind) { e_strlcpy(out, "-", n); return; }
    in_binding_str(b, t, (int)sizeof(t));
    e_strlcpy(out, strncmp(t, "key ", 4) == 0 ? t + 4 : t, n);
    if (!strcmp(out, "BACK")) e_strlcpy(out, "BACKSPACE", n);
}

/* another action bound to the same key as action a (any slot), -1 none */
static int conflict_of(int a, int *slotOut)
{
    int s, o, s2;
    for (s = 0; s < 2; s++) {
        const InBinding *b = in_binding(a, s);
        if (!b->kind) continue;
        for (o = 0; o < GA_COUNT; o++) {
            if (o == a) continue;
            for (s2 = 0; s2 < IN_SLOTS; s2++) {
                const InBinding *c = in_binding(o, s2);
                if (c->kind == b->kind && c->code == b->code) { if (slotOut) *slotOut = s; return o; }
            }
        }
    }
    return -1;
}

static void keys_save(void)
{
    in_bind_save(g_cfg);
    if (!cfg_save(g_cfg, g_iniPath)) log_printf(LOG_WARN, "options: could not save %s", g_iniPath);
}

static void kmsg(u32 col, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    e_vsnprintf(s_kmsg, (int)sizeof(s_kmsg), fmt, ap);
    va_end(ap);
    s_kmsgCol = col;
    log_printf(LOG_INFO, "options: keys: %s", s_kmsg);
}

void options_open_keys(void)
{
    s_keys = 1;
    s_ksel = 0;
    s_kslot = 0;
    s_ktop = 0;
    s_cap = 0;
    kmsg(0xFFB0C0D0, "Enter: press a new key for the selected action (Esc cancels). Del clears it.");
}

static void keys_input(void)
{
    int kind = 0, code = 0, a = s_ksel;
    if (s_cap) {
        if (!in_capture(&kind, &code)) return;
        s_cap = 0;
        in_capture_end();
        if (kind == IN_KEY && code == VK_ESCAPE) { kmsg(0xFFB0C0D0, "Cancelled."); return; }
        if (kind == IN_KEY && (code == VK_F11 || code == VK_F12)) {
            kmsg(0xFFFF7060, "F11 (fps) and F12 (screenshot) are fixed keys - choose another one.");
            return;
        }
        in_bind(a, s_kslot, kind, code, in_capture_invert());
        {
            int cs = 0, o = conflict_of(a, &cs);
            char kn[32];
            slot_name(a, s_kslot, kn, (int)sizeof(kn));
            if (o >= 0) kmsg(0xFFFF9050, "%s is also used by \"%s\" - both act on it. Change one of them (marked red).", kn,
                             controls_action_label(o));
            else if (kind == IN_KEY && (code == VK_LEFT || code == VK_RIGHT || code == VK_UP || code == VK_DOWN || code == VK_HOME))
                kmsg(0xFFFFD040, "%s set for \"%s\" (the arrow keys also orbit the outside cameras).", kn, controls_action_label(a));
            else kmsg(0xFF90FF90, "%s set for \"%s\". Saved to rata.ini [controls].", kn, controls_action_label(a));
        }
        keys_save();
        return;
    }
    if (in_key_hit(VK_UP)) s_ksel = (s_ksel + KROW_COUNT - 1) % KROW_COUNT;
    if (in_key_hit(VK_DOWN)) s_ksel = (s_ksel + 1) % KROW_COUNT;
    if (in_key_hit(VK_PRIOR)) { s_ksel -= 10; if (s_ksel < 0) s_ksel = 0; }
    if (in_key_hit(VK_NEXT)) { s_ksel += 10; if (s_ksel >= KROW_COUNT) s_ksel = KROW_COUNT - 1; }
    if (in_key_hit(VK_LEFT) || in_key_hit(VK_RIGHT)) s_kslot = !s_kslot;
    if (s_ksel < s_ktop) s_ktop = s_ksel;
    if (s_ksel >= s_ktop + keys_visible()) s_ktop = s_ksel - keys_visible() + 1;
    if (in_key_hit(VK_ESCAPE)) { s_keys = 0; return; }
    if (in_key_hit(VK_DELETE) && s_ksel < GA_COUNT) {
        in_bind(s_ksel, s_kslot, 0, 0, 0);
        keys_save();
        if (!in_binding(s_ksel, 0)->kind && !in_binding(s_ksel, 1)->kind)
            kmsg(0xFFFF7060, "\"%s\" has no key now.", controls_action_label(s_ksel));
        else kmsg(0xFFB0C0D0, "Cleared. Saved to rata.ini [controls].");
    }
    if (in_key_hit(VK_RETURN)) {
        if (s_ksel == KROW_BACK) { s_keys = 0; return; }
        if (s_ksel == KROW_RESET) {
            controls_bind_defaults();
            keys_save();
            kmsg(0xFF90FF90, "All keys reset to the defaults (A/Z lever, K/M brake, ...). Saved.");
            return;
        }
        s_cap = 1;
        in_capture_begin();
        kmsg(0xFFFFD040, "Press the new key for \"%s\" (%s key)   -   Esc cancels", controls_action_label(a),
             s_kslot ? "second" : "first");
    }
}

static void keys_draw(void)
{
    int i, r;
    float y = KTOP;
    char k0[32], k1[32];
    ui_begin(SCR_W, SCR_H);
    draw_backdrop_plain();
    ui_text(&g_fBig, 40, 30, 0xFFFFFFFF, 0, "Settings: keys");
    ui_text(&g_fMed, 270, 36, 0xFFB0C0D0, 0, "(N\xE4pp\xE4imet)  -  two keys per action");
    ui_rect(0, 66, SCR_W, 3, 0xFFC03020);
    ui_text(&g_fSmall, 50, 80, 0xFFFFE080, 0, "Action");
    ui_text(&g_fSmall, 430, 80, 0xFFFFE080, 0, "Key 1");
    ui_text(&g_fSmall, 580, 80, 0xFFFFE080, 0, "Key 2");
    for (i = 0; i < keys_visible() && s_ktop + i < KROW_COUNT; i++) {
        int sel;
        r = s_ktop + i;
        sel = r == s_ksel;
        if (r >= GA_COUNT) {
            if (sel) ui_rect(40, y - 1.0f, 720, KROW_H, 0x80406080);
            ui_text(&g_fMed, 50, y - 1.0f, sel ? 0xFFFFFFFF : 0xFFC0C8D0, 0, r == KROW_RESET ? "Reset all keys to the defaults" : "Back");
        } else {
            int bad = conflict_of(r, NULL) >= 0, none = !in_binding(r, 0)->kind && !in_binding(r, 1)->kind;
            u32 col = bad || none ? 0xFFFF7060 : (sel ? 0xFFFFFFFF : 0xFFC0C8D0);
            slot_name(r, 0, k0, (int)sizeof(k0));
            slot_name(r, 1, k1, (int)sizeof(k1));
            if (sel) {
                ui_rect(40, y - 1.0f, 720, KROW_H, 0x60406080);
                ui_rect(s_kslot ? 572.0f : 422.0f, y - 1.0f, 140, KROW_H, s_cap ? 0xC0C06020 : 0xC0406080);
            }
            ui_text(&g_fText, 50, y, col, 0, controls_action_label(r));
            ui_text(&g_fText, 430, y, col, 0, (sel && s_cap && !s_kslot) ? "press a key..." : k0);
            ui_text(&g_fText, 580, y, col, 0, (sel && s_cap && s_kslot) ? "press a key..." : k1);
            if (bad) ui_text(&g_fSmall, 750, y + 1.0f, 0xFFFF7060, 2, "conflict");
        }
        y += KROW_H;
    }
    if (s_ktop > 0) ui_text(&g_fSmall, 760, 80, 0xFFFFD040, 2, "more above");
    if (s_ktop + keys_visible() < KROW_COUNT) ui_text(&g_fSmall, 760, keys_bottom(), 0xFFFFD040, 2, "more below");
    ui_rect(30, (float)SCR_H - 64.0f, 740, 20, 0xA0000000);
    ui_text(&g_fSmall, 40, (float)SCR_H - 62.0f, s_kmsgCol, 0, s_kmsg);
    ui_text(&g_fSmall, 40, (float)(SCR_H - 36), 0xFF8090A0, 0,
            "Up/Down action   Left/Right key 1 / key 2   Enter set   Del clear   Esc back      F11 / F12 are fixed");
    ui_end();
}

/* ---------------------------------------------------------------- main settings page */
int options_input(void)
{
    int d = 0;
    if (s_keys) { keys_input(); return 0; }
    if (in_key_hit(VK_UP)) s_sel = (s_sel + OPT_COUNT - 1) % OPT_COUNT;
    if (in_key_hit(VK_DOWN)) s_sel = (s_sel + 1) % OPT_COUNT;
    if (in_key_hit(VK_LEFT)) d = -1;
    if (in_key_hit(VK_RIGHT)) d = 1;
    if (in_key_hit(VK_ESCAPE)) return 1;
    if (in_key_hit(VK_RETURN)) {
        if (s_sel == OPT_BACK) return 1;
        if (s_sel == OPT_KEYS) { options_open_keys(); return 0; }
        if (s_sel == OPT_APPLY) { if (pending()) { save(); return 2; } return 0; }
        if (s_sel < OPT_APPLY) d = 1;
    }
    if (!d) return 0;
    switch (s_sel) {
    case OPT_RES: s_res = (s_res + s_nm + d) % s_nm; break;
    case OPT_DISPLAY: s_fs = !s_fs; s_dispChanged = 1; break;
    case OPT_QUALITY: s_q = !s_q; break;
    case OPT_JKV: s_jkv = !s_jkv; g_jkvMode = s_jkv; break;
    case OPT_AIDS: s_aids = !s_aids; g_aids = s_aids; break;
    case OPT_CUE: s_cue = !s_cue; g_aidCue = s_cue; break;
    case OPT_VOLUME:
        s_vol += d;
        s_vol = E_CLAMP(s_vol, 0, 10);
        snd_set_volume((float)s_vol * 0.1f);
        break;
    case OPT_CAMPANEL: s_camPanel = !s_camPanel; break;
    case OPT_CAMSMOOTH: s_camSmooth = !s_camSmooth; break;
    case OPT_CAMTILT: s_camTilt = (s_camTilt + 3 - d) % 3; break;      /* Right: 2 -> 1 -> 0 -> 2 */
    case OPT_OUTDIST: s_outDist += d * 100; s_outDist = E_CLAMP(s_outDist, 700, 1800); break;
    default: return 0;
    }
    save();
    return 0;
}

void options_draw(void)
{
    static const char *const lbl[OPT_COUNT] = { "Resolution", "Display", "Graphics quality", "JKV (train protection)",
                                                "Next restriction line", "Brake cue", "Sound volume", "Desk in outside views",
                                                "Cab camera smoothing", "Tilt camera with the train", "Outside view range", "Keys...",
                                                "Apply and restart Rata", "Back" };
    static const char *const sect[OPT_COUNT] = { "VIDEO", "", "", "DRIVING", "", "", "SOUND", "CAMERA", "", "", "", "CONTROLS", "",
                                                 "" };
    char v[64];
    const char *note = "";
    int i;
    float y = 92.0f;
    if (s_keys) { keys_draw(); return; }
    ui_begin(SCR_W, SCR_H);
    draw_backdrop_plain();
    ui_text(&g_fBig, 40, 30, 0xFFFFFFFF, 0, "Settings");
    ui_text(&g_fMed, 160, 36, 0xFFB0C0D0, 0, "(Asetukset)  -  saved to rata.ini at once");
    ui_rect(0, 66, SCR_W, 3, 0xFFC03020);
    for (i = 0; i < OPT_COUNT; i++) {
        int sel = i == s_sel;
        const char *n = "";
        v[0] = 0;
        switch (i) {
        case OPT_RES:
            e_snprintf(v, (int)sizeof(v), "<  %d x %d  >", s_mw[s_res], s_mh[s_res]);
            n = s_mw[s_res] >= 1200 ? "sharp x2 panel art when available (data\\art\\x2); applied at the next start" :
                                      "panel art scaled to the width; applied at the next start";
            break;
        case OPT_DISPLAY: e_strlcpy(v, s_fs ? "<  Fullscreen  >" : "<  Windowed  >", (int)sizeof(v));
            n = "applied at the next start (the play.bat -window switch also gives a window)"; break;
        case OPT_QUALITY: e_strlcpy(v, s_q ? "<  High  >" : "<  Low  >", (int)sizeof(v));
            n = "3D model detail: Low for the VM / old PCs, High for strong PCs (3D trees); at the next start"; break;
        case OPT_JKV: e_strlcpy(v, s_jkv ? "<  Realistic  >" : "<  Helpful  >", (int)sizeof(v));
            n = s_jkv ? "learns signal changes only at balises, like the real railway (from the next drive)" :
                        "knows signal changes at once (recommended to start; from the next drive)";
            break;
        case OPT_AIDS: e_strlcpy(v, s_aids ? "<  On  >" : "<  Off  >", (int)sizeof(v));
            n = "the info display's last line shows the next speed restriction and its distance (at once)"; break;
        case OPT_CUE: e_strlcpy(v, s_cue ? "<  On  >" : "<  Off  >", (int)sizeof(v));
            n = "\"BRAKE in 600 m\" countdown and a blinking BRAKE NOW in the view (the Helpful JKV is usually enough)"; break;
        case OPT_VOLUME: e_snprintf(v, (int)sizeof(v), "<  %d %%  >", s_vol * 10); n = "changes at once"; break;
        case OPT_CAMPANEL: e_strlcpy(v, s_camPanel ? "<  Shown  >" : "<  Hidden  >", (int)sizeof(v));
            n = "F2 chase / side / trackside views: the cab desk stays, or a small HUD (from the next drive)"; break;
        case OPT_CAMSMOOTH: e_strlcpy(v, s_camSmooth ? "<  On  >" : "<  Off  >", (int)sizeof(v));
            n = "evens out small kinks in the track data in the cab view (from the next drive)"; break;
        case OPT_CAMTILT:
            e_strlcpy(v, s_camTilt == 2 ? "<  On  >" : (s_camTilt == 1 ? "<  Pendolino only  >" : "<  Off  >"), (int)sizeof(v));
            n = s_camTilt == 2 ? "the cab view rolls with the track cant in curves, and with the Sm3's body tilt (from the next drive)" :
                (s_camTilt == 1 ? "only the Sm3 Pendolino's body tilt rolls the cab view, no track cant (from the next drive)" :
                                  "the cab view stays level (outside views still show the Sm3 cars tilting)");
            break;
        case OPT_OUTDIST: e_snprintf(v, (int)sizeof(v), "<  %d m  >", s_outDist);
            n = "how far the outside cameras draw along the track (less = faster; from the next drive)"; break;
        case OPT_KEYS: n = "change the key of every action (two keys each), conflicts are marked, reset to defaults"; break;
        case OPT_APPLY: n = pending() ? "resolution / display / quality change waiting: Enter restarts Rata now" : "nothing to apply"; break;
        default: n = "back to the main menu"; break;
        }
        if (sel) { ui_rect(30, y - 3, 740, 25, 0x60406080); note = n; }
        if (sect[i][0]) ui_text(&g_fSmall, 44, y + 3, 0xFFFFD040, 0, sect[i]);
        ui_text(&g_fMed, 140, y, (i == OPT_APPLY && !pending()) ? 0xFF708090 : (sel ? 0xFFFFFFFF : 0xFFC0C8D0), 0, lbl[i]);
        if (v[0]) ui_text(&g_fMed, 560, y, sel ? 0xFFFFD040 : 0xFFE0E0E0, 1, v);
        y += (i == OPT_RES + 2 || i == OPT_CUE || i == OPT_VOLUME || i == OPT_OUTDIST || i == OPT_KEYS) ? 34.0f : 26.0f;   /* T23: 14 rows */
    }
    ui_rect(30, y + 2, 740, 22, 0xA0000000);
    ui_text(&g_fSmall, 40, y + 6, 0xFFE0E6EC, 0, note);
    ui_textf(&g_fSmall, 40, y + 32, 0xFF90A0B0, 0, "Now running %dx%d %s. Only the 16-bit modes your graphics card lists are offered.",
             g_scrW, g_scrH, s_fs0 ? "fullscreen" : "windowed");
    ui_text(&g_fSmall, 40, (float)(SCR_H - 40), 0xFF8090A0, 0, "Up/Down select   Left/Right change   Enter open / apply   Esc back");
    ui_end();
}
