/* controls.cpp - keyboard -> driver's controls (T6). Actions are e_input actions, rebindable in rata.ini [controls]
   (e.g. "leverUp=key A, key UP"). Levers move in steps (tap = one step, hold = repeat), the brake valve has fixed
   positions (release, running, lap, 6 service steps, emergency), switches toggle on a key press. */
#include "game.h"
#include "e_input.h"
#include "rt_signal.h"
#include "rt_jkv.h"

static const char *const s_name[GA_COUNT] = {
    "leverUp", "leverDown", "leverZero", "brakeLess", "brakeMore", "brakeRelease", "brakeRunning", "brakeLap",
    "emergency", "locoApply", "locoRelease", "hornHigh", "hornLow", "doorsLeft", "doorsRight", "doorsClose",
    "pantograph", "mainBreaker", "reverserFwd", "reverserBack", "sander", "vigilance", "jkvAck", "permitSeis",
    "timeAccel", "autopilot", "pause", "help", "camera" };
/* key map decided in docs/TASKS.md M2.1 (T10) */
static const char *const s_def[GA_COUNT][2] = {
    { "key A", "none" }, { "key Z", "none" }, { "key X", "none" }, { "key K", "none" }, { "key M", "none" },
    { "key 1", "none" }, { "key 2", "none" }, { "key 3", "none" }, { "key BACK", "none" }, { "key G", "none" },
    { "key B", "none" }, { "key H", "none" }, { "key N", "none" }, { "key Q", "none" }, { "key E", "none" },
    { "key W", "none" }, { "key P", "none" }, { "key O", "none" }, { "key F", "none" }, { "key R", "none" },
    { "key S", "none" }, { "key SPACE", "key V" }, { "key J", "none" }, { "key L", "none" }, { "key T", "none" },
    { "key F9", "none" }, { "key ESC", "none" }, { "key F1", "none" }, { "key F2", "none" } };

static const float s_red[6] = { 0.4f, 0.6f, 0.8f, 1.0f, 1.2f, 1.5f };   /* service steps, bar */

/* T17: names on the Settings > Keys page (order = GA_*) */
static const char *const s_label[GA_COUNT] = {
    "Power lever / controller up", "Power lever / controller down", "Lever / controller to 0", "Train brake less (Sm5 / Sm3: brake handle)",
    "Train brake more (Sm5 / Sm3: brake handle)", "Brake valve RELEASE", "Brake valve RUNNING (brakes off)", "Brake valve LAP",
    "EMERGENCY brake", "Loco brake apply (Sr2)", "Loco brake release (Sr2)", "Horn high", "Horn low", "Open doors left",
    "Open doors right", "Close doors", "Pantograph up / down", "Main breaker", "Reverser forward", "Reverser back",
    "Sander (hold)", "Vigilance acknowledge", "JKV acknowledge (hold)", "Ask permission to pass red", "Time x1 / x2 / x4",
    "Autopilot on / off", "Pause menu", "Key list (in the cab)", "Camera: cab / chase / side / trackside" };

const char *controls_action_label(int action) { return (action >= 0 && action < GA_COUNT) ? s_label[action] : ""; }

void controls_bind_defaults(void)
{
    int a, s;
    InBinding b;
    in_bind_clear();
    for (a = 0; a < IN_MAX_ACTIONS; a++) in_action_define(a, a < GA_COUNT ? s_name[a] : "");
    for (a = 0; a < GA_COUNT; a++)
        for (s = 0; s < 2; s++)
            if (in_binding_parse(s_def[a][s], &b)) in_bind(a, s, b.kind, b.code, b.invert);
}

void controls_setup(void)
{
    controls_bind_defaults();
    in_bind_load(g_cfg);
}

/* T10: friendlier names for messages/help */
static const char *nice_key(const char *t)
{
    if (!strcmp(t, "BACK")) return "Backspace";
    if (!strcmp(t, "SPACE")) return "Space";
    if (!strcmp(t, "ESC")) return "Esc";
    if (!strcmp(t, "RETURN")) return "Enter";
    return t;
}

const char *controls_key(int action)
{
    static char buf[8][24];
    static int k;
    char *b = buf[k++ & 7];
    char t[48];
    const InBinding *ib = in_binding(action, 0);
    if (!ib->kind) ib = in_binding(action, 1);        /* T17: slot 0 cleared on the Keys page */
    in_binding_str(ib, t, (int)sizeof(t));
    e_strlcpy(b, nice_key(strncmp(t, "key ", 4) == 0 ? t + 4 : t), 24);
    return b;
}

/* all bound keys of an action: "SPACE / V" */
const char *controls_keys(int action)
{
    static char buf[4][48];
    static int k;
    char *b = buf[k++ & 3];
    int s;
    b[0] = 0;
    for (s = 0; s < IN_SLOTS; s++) {
        char t[48];
        const InBinding *ib = in_binding(action, s);
        if (!ib->kind) continue;
        in_binding_str(ib, t, (int)sizeof(t));
        if (b[0]) e_strlcpy(b + strlen(b), " / ", 48 - (int)strlen(b));
        e_strlcpy(b + strlen(b), nice_key(strncmp(t, "key ", 4) == 0 ? t + 4 : t), 48 - (int)strlen(b));
    }
    if (!b[0]) e_strlcpy(b, "-", 48);
    return b;
}

float driver_lever(const Driver *d) { return (float)d->lever_step * 0.1f; }

const char *valve_name(int pos)
{
    static const char *const n[BV_POS_COUNT] = { "RELEASE", "RUNNING", "LAP", "SRV 0.4", "SRV 0.6", "SRV 0.8",
                                                 "SRV 1.0", "SRV 1.2", "FULL SRV", "EMERG" };
    return (pos >= 0 && pos < BV_POS_COUNT) ? n[pos] : "?";
}

float valve_reduction(int pos)
{
    return (pos >= BV_POS_SRV1 && pos <= BV_POS_SRV_LAST) ? s_red[pos - BV_POS_SRV1] : 0.0f;
}

/* tap = 1 step now; held = repeat after 0.35 s every `rate` s. Returns the steps to move this frame. */
static int repeat_steps(Driver *d, int slot, int action, float dt, float rate)
{
    int n = 0;
    if (in_action_hit(action)) { d->hold_t[slot] = 0.0f; return 1; }
    if (in_action(action) < 0.5f) { d->hold_t[slot] = 0.0f; return 0; }
    d->hold_t[slot] += dt;
    while (d->hold_t[slot] >= 0.35f + rate) { d->hold_t[slot] -= rate; n++; }
    return n;
}

static int driving_key_hit(void)
{
    static const int keys[] = { GA_LEVER_UP, GA_LEVER_DOWN, GA_LEVER_ZERO, GA_BRAKE_LESS, GA_BRAKE_MORE,
                                GA_BRAKE_RELEASE, GA_BRAKE_RUNNING, GA_BRAKE_LAP, GA_EMERGENCY, GA_LOCO_APPLY };
    int i;
    for (i = 0; i < E_COUNT(keys); i++) if (in_action_hit(keys[i])) return 1;
    return 0;
}

/* L key: the rule is the core's (sim_can_request_seis_permit, T8); here only the messages and the log */
static void permit_request(Game *g)
{
    const RtSimState *st = sim_state(g->sim);
    int can = sim_can_request_seis_permit(g->sim), why;
    char clk[16];
    const char *nm = "";
    fmt_clock(clk, (int)sizeof(clk), (s32)st->clock_s);
    if (st->sig_next_obj >= 0 && g->path.obj[st->sig_next_obj].name >= 0)
        nm = g->path.str[g->path.obj[st->sig_next_obj].name];
    if (can != RT_PERMIT_NO) {
        sim_jkv_permit_seis(g->sim);
        g->permit_count++;
        log_printf(LOG_INFO, "permit: granted clock=%s s=%.1f signal=%s dist_m=%.0f spad=%d count=%d", clk,
                   (double)st->s_front_mm * 0.001, nm, (double)st->sig_next_dist_mm * 0.001,
                   can == RT_PERMIT_AFTER_SPAD, g->permit_count);
        if (can == RT_PERMIT_AFTER_SPAD) game_msg(g, 0xFFFFD040, "Asked traffic control for permission after passing the red signal");
        else game_msg(g, 0xFFFFD040, "Asked traffic control for permission to pass signal %s at Seis (red)", nm);
        return;
    }
    why = sim_seis_permit_why_not(g->sim);
    log_printf(LOG_INFO, "permit: refused clock=%s s=%.1f v=%.1f why=%d next_aspect=%d next_m=%.0f", clk,
               (double)st->s_front_mm * 0.001, (double)st->speed_kmh, why, (int)st->sig_next_aspect,
               (double)st->sig_next_dist_mm * 0.001);
    if (why == RT_PERMIT_WHY_PENDING)
        game_msg(g, 0xFFFFD040, "Permission already given: pass the red signal slowly, then max 50 km/h");
    else if (why == RT_PERMIT_WHY_MOVING)
        game_msg(g, 0xFFFFD040, "Permission to pass a red signal: stop the train first, then press %s", controls_key(GA_PERMIT));
    else if (st->jkv_level == RT_JKV_EMERGENCY)
        game_msg(g, 0xFFFFD040, "JKV emergency brake: hold %s at standstill to release it", controls_key(GA_JKV_ACK));
    else if (st->sig_next_obj >= 0 && st->sig_next_aspect == RT_ASPECT_SEIS)
        game_msg(g, 0xFFFFD040, "Too far from the red signal: drive within %d m of it, stop, then press %s",
                 RT_PERMIT_NEAR_MM / 1000, controls_key(GA_PERMIT));
    else
        game_msg(g, 0xFFFFD040, "No permission needed: the next signal is not red (Seis)");
}

void controls_from_keys(Game *g, float dt)
{
    Driver *d = &g->drv;
    const RtSimState *st;
    int n;
    if (!g->sim) return;
    st = sim_state(g->sim);
    /* one-shot actions that work with the autopilot too */
    if (in_action_hit(GA_TIME_ACCEL)) {
        int want = g->accel == 1 ? 2 : (g->accel == 2 ? 4 : 1);
        const char *why = (want > 1 && !g->autopilot) ? game_accel_block(g) : NULL;
        if (why) game_msg(g, 0xFFFFD040, "Time x2/x4 only on calm open line: %s", why);
        else {
            g->accel = want;
            if (want > 1) game_msg(g, 0xFFE8E8E8, "Time x%d (vigilance is pressed for you; back to x1 at signals, stops, JKV)", want);
            else game_msg(g, 0xFFE8E8E8, "Time x1");
        }
    }
    if (in_action_hit(GA_AUTOPILOT)) game_set_autopilot(g, !g->autopilot);
    if (in_action_hit(GA_PERMIT)) permit_request(g);
    if (g->autopilot) {
        if (!driving_key_hit()) {
            g->ctl.horn = in_action(GA_HORN_HIGH) >= 0.5f ? RT_HORN_HIGH : (in_action(GA_HORN_LOW) >= 0.5f ? RT_HORN_LOW : RT_HORN_OFF);
            return;
        }
        game_set_autopilot(g, 0);                   /* a lever or brake key takes over */
    }
    /* combined lever */
    n = repeat_steps(d, 0, GA_LEVER_UP, dt, 0.12f);
    if (g->dual) {
        /* T23 Sm3 (RT_CTRL_DUAL): traction handle 0..8 notches (A / Z / X), brake handle 0..7 EP steps (K / M; 1 / 2 =
           released), Backspace = emergency (brake handle to full), K or 1 / 2 after it = released to full service.
           A with the brake handle on releases it first; M with traction on puts the traction handle to 0 as well (the
           core needs traction back at 0 after any brake demand) */
        while (n-- > 0) {
            if (d->valve == BV_POS_EMERG) break;
            if (d->brake_step > 0) { d->brake_step = 0; d->hold_t[0] = -0.3f; break; }   /* a pause before traction */
            d->lever_step++;
        }
        n = repeat_steps(d, 1, GA_LEVER_DOWN, dt, 0.12f);
        if (n > 0 && d->lever_step <= 0 && !d->lever_hint && in_action_hit(GA_LEVER_DOWN)) {
            d->lever_hint = 1;
            game_msg(g, 0xFFFFD040, "Sm3: %s only takes power off - brake with the brake handle %s (%s less)", controls_key(GA_LEVER_DOWN),
                     controls_key(GA_BRAKE_MORE), controls_key(GA_BRAKE_LESS));
        }
        d->lever_step -= n;
        if (in_action_hit(GA_LEVER_ZERO)) d->lever_step = 0;
        n = repeat_steps(d, 2, GA_BRAKE_MORE, dt, 0.18f);
        while (n-- > 0) {
            if (d->valve == BV_POS_EMERG) break;
            d->lever_step = 0;
            d->brake_step++;
        }
        n = repeat_steps(d, 3, GA_BRAKE_LESS, dt, 0.18f);
        while (n-- > 0) {
            if (d->valve == BV_POS_EMERG) { d->valve = BV_POS_RUNNING; d->brake_step = RT_DUAL_BRAKE_STEPS; break; }
            if (d->brake_step > 0) d->brake_step--;
        }
        if (in_action_hit(GA_BRAKE_RELEASE) || in_action_hit(GA_BRAKE_RUNNING)) {
            if (d->valve == BV_POS_EMERG) { d->valve = BV_POS_RUNNING; d->brake_step = RT_DUAL_BRAKE_STEPS; }
            else d->brake_step = 0;                                     /* "brakes off" */
        }
        if (in_action_hit(GA_EMERGENCY)) { d->valve = BV_POS_EMERG; d->lever_step = 0; d->brake_step = RT_DUAL_BRAKE_STEPS; }
        d->lever_step = E_CLAMP(d->lever_step, 0, RT_DUAL_TRAC_NOTCHES);
        d->brake_step = E_CLAMP(d->brake_step, 0, RT_DUAL_BRAKE_STEPS);
        d->loco = 0.0f;
    } else {
    d->lever_step += n;
    n = repeat_steps(d, 1, GA_LEVER_DOWN, dt, 0.12f);
    d->lever_step -= n;
    if (in_action_hit(GA_LEVER_ZERO)) d->lever_step = 0;
    d->lever_step = E_CLAMP(d->lever_step, -10, 10);
    if (g->comb) {
        /* T17 Sm5 (RT_CTRL_COMBINED): one controller; K/M step only its brake side (M from traction = 0 first),
           Backspace = emergency (controller to full brake), K or 1/2 after the stop release the emergency */
        n = repeat_steps(d, 2, GA_BRAKE_MORE, dt, 0.18f);
        while (n-- > 0) {
            if (d->valve == BV_POS_EMERG) break;
            d->lever_step = d->lever_step > 0 ? 0 : d->lever_step - 1;
        }
        n = repeat_steps(d, 3, GA_BRAKE_LESS, dt, 0.18f);
        while (n-- > 0) {
            if (d->valve == BV_POS_EMERG) { d->valve = BV_POS_RUNNING; d->lever_step = -10; break; }
            if (d->lever_step < 0) d->lever_step++;
        }
        d->lever_step = E_CLAMP(d->lever_step, -10, 10);
        if (in_action_hit(GA_BRAKE_RELEASE) || in_action_hit(GA_BRAKE_RUNNING)) {
            if (d->valve == BV_POS_EMERG) { d->valve = BV_POS_RUNNING; d->lever_step = -10; }
            else if (d->lever_step < 0) d->lever_step = 0;          /* "brakes off" */
        }
        if (in_action_hit(GA_EMERGENCY)) { d->valve = BV_POS_EMERG; d->lever_step = -10; }
        d->loco = 0.0f;
    } else {
    /* train brake valve */
    n = repeat_steps(d, 2, GA_BRAKE_MORE, dt, 0.25f);
    while (n-- > 0) {
        if (d->valve == BV_POS_EMERG) break;
        if (d->valve < BV_POS_SRV_LAST) d->valve++;
    }
    n = repeat_steps(d, 3, GA_BRAKE_LESS, dt, 0.25f);
    while (n-- > 0) {
        if (d->valve == BV_POS_EMERG) d->valve = BV_POS_SRV_LAST;
        else if (d->valve > BV_POS_RELEASE) d->valve--;
    }
    if (in_action_hit(GA_BRAKE_RELEASE)) d->valve = BV_POS_RELEASE;
    if (in_action_hit(GA_BRAKE_RUNNING)) d->valve = BV_POS_RUNNING;
    if (in_action_hit(GA_BRAKE_LAP)) d->valve = BV_POS_LAP;
    if (in_action_hit(GA_EMERGENCY)) d->valve = BV_POS_EMERG;
    /* independent loco brake: held keys move it continuously */
    if (in_action(GA_LOCO_APPLY) >= 0.5f) d->loco += dt * 0.8f;
    if (in_action(GA_LOCO_RELEASE) >= 0.5f) d->loco -= dt * 0.8f;
    d->loco = E_CLAMP(d->loco, 0.0f, 1.0f);
    }
    }
    /* switches */
    if (in_action_hit(GA_PANTO)) {
        d->panto = !d->panto;
        game_msg(g, 0xFFE8E8E8, d->panto ? "Pantograph up" : "Pantograph down (no power until you raise it again: %s)",
                 controls_key(GA_PANTO));
    }
    if (in_action_hit(GA_MAIN_BREAKER)) {
        if (st->main_breaker) d->mb = 0;
        else if (d->mb) d->mb_pulse = 1;            /* after a trip: switch 0 then 1 */
        else d->mb = 1;
    }
    if (in_action_hit(GA_REV_FWD) || in_action_hit(GA_REV_BACK)) {
        int want = d->reverser + (in_action_hit(GA_REV_FWD) ? 1 : -1);
        want = E_CLAMP(want, RT_REV_R, RT_REV_F);
        if (st->speed_kmh > 0.3f || d->lever_step > 0)
            game_msg(g, 0xFFFFD040, "Reverser: stop the train and put the lever to 0 (%s) first", controls_key(GA_LEVER_ZERO));
        else d->reverser = want;
    }
    /* T17 (play-test 4: "press W, then Q works"): door keys are one-step commands, never latched */
    if (in_action_hit(GA_DOORS_LEFT)) d->door_cmd = 1;
    if (in_action_hit(GA_DOORS_RIGHT)) d->door_cmd = 2;
    if (in_action_hit(GA_DOORS_CLOSE)) d->door_cmd = 3;
    d->sander = in_action(GA_SANDER) >= 0.5f;
    d->horn = in_action(GA_HORN_HIGH) >= 0.5f ? RT_HORN_HIGH : (in_action(GA_HORN_LOW) >= 0.5f ? RT_HORN_LOW : RT_HORN_OFF);
    d->vigil = in_action(GA_VIGIL) >= 0.5f;
    d->jkvack = in_action(GA_JKV_ACK) >= 0.5f;
}

void controls_apply(Game *g)
{
    Driver *d = &g->drv;
    RtControls *c = &g->ctl;
    c->lever = driver_lever(d);
    c->brake_handle = 0.0f;
    if (g->dual) {                                  /* T23: Sm3 notches -> the core's 0..1 handles */
        c->lever = (float)d->lever_step / (float)RT_DUAL_TRAC_NOTCHES;
        c->brake_handle = (float)d->brake_step / (float)RT_DUAL_BRAKE_STEPS;
    }
    if (d->valve == BV_POS_RELEASE) c->brake_valve = RT_BV_RELEASE;
    else if (d->valve == BV_POS_RUNNING) c->brake_valve = RT_BV_RUNNING;
    else if (d->valve == BV_POS_LAP) c->brake_valve = RT_BV_LAP;
    else if (d->valve == BV_POS_EMERG) c->brake_valve = RT_BV_EMERGENCY;
    else c->brake_valve = RT_BV_SERVICE;
    c->brake_reduction_bar = valve_reduction(d->valve);
    c->loco_brake = d->loco;
    c->reverser = d->reverser;
    c->panto_up = (u8)d->panto;
    if (d->mb_pulse) { c->main_breaker = 0; d->mb_pulse = 0; d->mb = 1; }
    else c->main_breaker = (u8)d->mb;
    c->sander = (u8)d->sander;
    c->horn = (u8)d->horn;
    c->vigilance_ack = (u8)d->vigil;
    c->jkv_ack = (u8)d->jkvack;
    /* T19 core: RtControls.doors is a command for one step (NONE / LEFT / RIGHT / CLOSE), then NONE */
    c->doors = (u8)(d->door_cmd == 1 ? RT_DOORCMD_LEFT : (d->door_cmd == 2 ? RT_DOORCMD_RIGHT :
                    (d->door_cmd == 3 ? RT_DOORCMD_CLOSE : RT_DOORCMD_NONE)));
    d->door_cmd = 0;
}

void controls_take_over(Game *g)
{
    Driver *d = &g->drv;
    const RtControls *c = &g->ctl;
    int i, best = BV_POS_SRV1;
    float bd = 99.0f;
    d->lever_step = e_ftoi(c->lever * 10.0f);
    d->lever_step = E_CLAMP(d->lever_step, -10, 10);
    if (g->dual) {                                  /* T23: Sm3: nearest traction notch, brake rounded up (never less brake) */
        d->valve = c->brake_valve == RT_BV_EMERGENCY ? BV_POS_EMERG : BV_POS_RUNNING;
        d->lever_step = e_ftoi(E_MAXF(c->lever, 0.0f) * (float)RT_DUAL_TRAC_NOTCHES);
        d->lever_step = E_CLAMP(d->lever_step, 0, RT_DUAL_TRAC_NOTCHES);
        d->brake_step = (int)ceil(E_MAXF(c->brake_handle, 0.0f) * (float)RT_DUAL_BRAKE_STEPS - 0.05f);
        d->brake_step = E_CLAMP(d->brake_step, 0, RT_DUAL_BRAKE_STEPS);
        if (d->brake_step > 0) d->lever_step = 0;
    } else if (g->comb) {                           /* T17: Sm5: only RUNNING or EMERGENCY */
        d->valve = c->brake_valve == RT_BV_EMERGENCY ? BV_POS_EMERG : BV_POS_RUNNING;
        d->lever_step = e_ftoi(c->lever * 10.0f);
        d->lever_step = E_CLAMP(d->lever_step, -10, 10);
    } else
    switch (c->brake_valve) {
    case RT_BV_RELEASE: d->valve = BV_POS_RELEASE; break;
    case RT_BV_RUNNING: d->valve = BV_POS_RUNNING; break;
    case RT_BV_LAP: d->valve = BV_POS_LAP; break;
    case RT_BV_EMERGENCY: d->valve = BV_POS_EMERG; break;
    default:
        if (c->brake_reduction_bar < 0.2f) { d->valve = BV_POS_RUNNING; break; }
        for (i = BV_POS_SRV1; i <= BV_POS_SRV_LAST; i++) {
            float e = (float)fabs(valve_reduction(i) - c->brake_reduction_bar);
            if (e < bd) { bd = e; best = i; }
        }
        d->valve = best;
        break;
    }
    d->loco = c->loco_brake;
    d->reverser = c->reverser;
    d->panto = c->panto_up;
    d->mb = c->main_breaker;
    d->doors = 0;                                   /* T19: door commands are one-step, nothing to copy */
    d->door_cmd = 0;
    d->mb_pulse = 0;
}

int controls_help_lines(const char **lines, int max, int mode)
{
    static char buf[24][96];
    typedef struct { int a, b; const char *what; } Row;
    static const Row rows[] = {
        { GA_LEVER_UP, GA_LEVER_DOWN, "power lever up / down (+ traction, - electric brake; hold)" },
        { GA_LEVER_ZERO, -1, "power lever to 0" },
        { GA_BRAKE_LESS, GA_BRAKE_MORE, "train brake less / more (RELEASE, RUNNING, LAP, 6 steps)" },
        { GA_BRAKE_RELEASE, GA_BRAKE_RUNNING, "train brake RELEASE / RUNNING (= off)" },
        { GA_BRAKE_LAP, -1, "train brake LAP (hold the pressure)" },
        { GA_EMERGENCY, -1, "EMERGENCY brake" },
        { GA_LOCO_APPLY, GA_LOCO_RELEASE, "loco brake apply / release (hold)" },
        { GA_DOORS_LEFT, GA_DOORS_RIGHT, "open doors left / right (stopped at the platform)" },
        { GA_DOORS_CLOSE, -1, "close doors (the conductor normally does it)" },
        { GA_VIGIL, -1, "VIGILANCE: acknowledge when the TURVA lamp lights" },
        { GA_JKV_ACK, GA_PERMIT, "JKV acknowledge (hold) / ask permission to pass red" },
        { GA_HORN_HIGH, GA_HORN_LOW, "horn high / low" },
        { GA_PANTO, GA_MAIN_BREAKER, "pantograph / main breaker" },
        { GA_REV_FWD, GA_REV_BACK, "reverser forward / back" },
        { GA_SANDER, -1, "sander (hold)" },
        { GA_TIME_ACCEL, GA_AUTOPILOT, "time x1/x2/x4 / autopilot on-off" },
        { GA_PAUSE, GA_HELP, "pause menu (Help is there) / this list" },
        { GA_CAMERA, -1, "camera: cab / chase / side / trackside (arrows orbit + zoom)" } };
    /* T17: the Sm5 (combined controller) list */
    static const Row rowsC[] = {
        { GA_LEVER_UP, GA_LEVER_DOWN, "controller up / down: above 0 traction, below 0 brake" },
        { GA_BRAKE_LESS, GA_BRAKE_MORE, "brake side less / more (M from traction = 0 first)" },
        { GA_LEVER_ZERO, -1, "controller to 0 (coast; holding brake when stopped)" },
        { GA_EMERGENCY, GA_BRAKE_RUNNING, "EMERGENCY / release it after the stop (or K)" },
        { GA_DOORS_LEFT, GA_DOORS_RIGHT, "open doors left / right (stopped at the mark)" },
        { GA_DOORS_CLOSE, -1, "close doors (they close by themselves)" },
        { GA_VIGIL, -1, "VIGILANCE: acknowledge when the TURVA lamp lights" },
        { GA_JKV_ACK, GA_PERMIT, "JKV acknowledge (hold) / ask permission to pass red" },
        { GA_HORN_HIGH, GA_HORN_LOW, "horn high / low" },
        { GA_PANTO, GA_MAIN_BREAKER, "pantograph / main breaker" },
        { GA_REV_FWD, GA_REV_BACK, "direction forward / back" },
        { GA_SANDER, -1, "sander (hold)" },
        { GA_TIME_ACCEL, GA_AUTOPILOT, "time x1/x2/x4 / autopilot on-off" },
        { GA_PAUSE, GA_HELP, "pause menu (Help is there) / this list" },
        { GA_CAMERA, -1, "camera: cab / chase / side / trackside (arrows orbit + zoom)" } };
    /* T23: the Sm3 (dual handles) list */
    static const Row rowsD[] = {
        { GA_LEVER_UP, GA_LEVER_DOWN, "traction handle up / down (8 notches; A also releases the brake)" },
        { GA_LEVER_ZERO, -1, "traction handle to 0 (coast; holding brake when stopped)" },
        { GA_BRAKE_LESS, GA_BRAKE_MORE, "brake handle less / more (7 EP steps; M cuts traction)" },
        { GA_BRAKE_RUNNING, GA_BRAKE_RELEASE, "brake handle released (0) / the same" },
        { GA_EMERGENCY, -1, "EMERGENCY brake; K or 2 releases it after the stop" },
        { GA_DOORS_LEFT, GA_DOORS_RIGHT, "open doors left / right (stopped at the mark)" },
        { GA_DOORS_CLOSE, -1, "close doors (they close by themselves)" },
        { GA_VIGIL, -1, "VIGILANCE: acknowledge when the TURVA lamp lights" },
        { GA_JKV_ACK, GA_PERMIT, "JKV acknowledge (hold) / ask permission to pass red" },
        { GA_HORN_HIGH, GA_HORN_LOW, "horn high / low" },
        { GA_PANTO, GA_MAIN_BREAKER, "pantograph / main breaker" },
        { GA_REV_FWD, GA_REV_BACK, "direction forward / back" },
        { GA_SANDER, -1, "sander (hold)" },
        { GA_TIME_ACCEL, GA_AUTOPILOT, "time x1/x2/x4 / autopilot on-off" },
        { GA_PAUSE, GA_HELP, "pause menu (Help: page Sm3) / this list" },
        { GA_CAMERA, -1, "camera: cab / chase / side / trackside (arrows orbit + zoom)" } };
    const Row *r = mode == RT_CTRL_DUAL ? rowsD : (mode == RT_CTRL_COMBINED ? rowsC : rows);
    int nr = mode == RT_CTRL_DUAL ? (int)E_COUNT(rowsD) : (mode == RT_CTRL_COMBINED ? (int)E_COUNT(rowsC) : (int)E_COUNT(rows));
    int i, n = 0;
    for (i = 0; i < nr && n < max && n < 24; i++) {
        if (r[i].b >= 0)
            e_snprintf(buf[n], 96, "%-6s %-6s %s", controls_key(r[i].a), controls_key(r[i].b), r[i].what);
        else
            e_snprintf(buf[n], 96, "%-13s %s", controls_keys(r[i].a), r[i].what);
        lines[n] = buf[n];
        n++;
    }
    if (n < max && n < 24) { e_strlcpy(buf[n], "F11           fps counter     F12  screenshot", 96); lines[n] = buf[n]; n++; }
    return n;
}
