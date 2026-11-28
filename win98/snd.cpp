/* snd.cpp - Rata cab sound (T7). Generated WAVs (snd/gen_sounds.py -> data\snd\*.wav) mixed by the engine's
   DirectSound voices (e_audio: one static buffer per voice, pitch/volume/pan, au_update once per frame).
   docs/SOUND.md lists every sound, what drives it and the tunables; snd/preview_mix.py renders the same rules on
   the Mac from a simcli run (keep the two in step when a curve changes here).

   - Continuous sounds are Loops: a target volume/pitch is computed from the cab state every frame, the current
     value follows it exponentially (tau up / down: no zipper clicks), a loop's voice is started when it becomes
     audible and stopped after 0.3 s of silence (so silent loops cost no mixing). One-shots come from core
     events (rt_event.h & co.) and from state edges (compressor, JKV beep, driver's control clicks).
   - Rail joints: insulated joints at the signals, switch tongues + frogs, bridge expansion joints and level
     crossings, built once per session from the path objects; every axle of the first vehicles (offsets from the
     consist) clacks when it crosses one, quieter with its distance from the cab. Mostly welded rail: sparse.
   - Tunnels / bridges / level crossings from the path objects at the cab; push-pull (cab car in front): the loco's
     own sounds (traction, transformer, blowers, compressor) are attenuated by its distance.
   - snd_frame is only called while driving and not paused (game_update), so its first call after a pause resumes;
     a new session is detected by the state pointer / step counter; after the service ends everything fades out
     over 4 s (the report card follows). Silent mode (no DirectSound, [sound] enable=0, -nosound): nothing runs.
   - rata.ini [sound]: enable, volume (master), motor, rolling, air, alerts, horn, clacks (group gains). */
#include <math.h>
#include <string.h>
#include <stdlib.h>

#include "snd.h"
#include "rata.h"
#include "game.h"
#include "e_audio.h"
#include "e_file.h"
#include "e_prof.h"
#include "rt_signal.h"
#include "rt_jkv.h"
#include "rt_vigil.h"
#include "rt_service.h"

/* ---------------------------------------------------------------- sounds (data\snd\NAME.wav) */
enum {
    S_TRAC_MOTOR, S_TRAC_INV, S_AUX_HUM, S_AUX_BLOW, S_ROLL_LO, S_ROLL_HI, S_WIND, S_SQUEAL, S_CLACK, S_CLACK_SW,
    S_AIR_HISS, S_BRK_GRIND, S_EMERG, S_COMP_LOOP, S_COMP_STOP, S_HORN_HI, S_HORN_LO, S_JKV_BEEP, S_JKV_ALARM,
    S_JKV_BRAKE, S_VIG_BUZZ, S_CLICK, S_CHIME, S_MB_CLOSE, S_PANTO, S_DOOR_BEEP, S_DOOR_CLOSE, S_TUNNEL,
    S_TUNNEL_IN, S_LC_BELL, S_COUNT
};
static const char *const kSndName[S_COUNT] = {
    "trac_motor", "trac_inv", "aux_hum", "aux_blow", "roll_lo", "roll_hi", "wind", "squeal", "clack", "clack_sw",
    "air_hiss", "brk_grind", "emerg", "comp_loop", "comp_stop", "horn_hi", "horn_lo", "jkv_beep", "jkv_alarm",
    "jkv_brake", "vig_buzz", "click", "chime", "mb_close", "panto", "door_beep", "door_close", "tunnel",
    "tunnel_in", "lc_bell"
};

/* mix groups ([sound] keys) */
enum { G_MOTOR, G_ROLL, G_AIR, G_ALERT, G_HORN, G_CLACK, G_CAB, G_COUNT };
static const char *const kGroupKey[G_COUNT] = { "motor", "rolling", "air", "alerts", "horn", "clacks", "cab" };

/* ---------------------------------------------------------------- loops */
enum {
    L_MOTOR, L_INV, L_HUM, L_BLOW, L_ROLL_LO, L_ROLL_HI, L_WIND, L_SQUEAL, L_TUNNEL, L_BELL,
    L_EXH, L_REL, L_GRIND, L_COMP, L_HORN_HI, L_HORN_LO, L_JKV, L_VIG, L_COUNT
};
typedef struct LoopDef { int snd, group; float tauUp, tauDown, tauPitch, pan, startPitch; const char *name; } LoopDef;
/* startPitch: pitch a (re)started loop begins at before following its target (0 = at the target): blower and
   compressor spin-up, horn valve opening */
static const LoopDef kLoop[L_COUNT] = {
    { S_TRAC_MOTOR, G_MOTOR, 0.10f, 0.20f, 0.05f,  0.00f, 0.0f, "motor" },
    { S_TRAC_INV,   G_MOTOR, 0.08f, 0.15f, 0.02f,  0.00f, 0.0f, "inverter" },
    { S_AUX_HUM,    G_MOTOR, 0.08f, 0.50f, 0.10f,  0.00f, 0.0f, "hum" },
    { S_AUX_BLOW,   G_MOTOR, 2.00f, 2.50f, 2.50f,  0.15f, 0.45f, "blowers" },
    { S_ROLL_LO,    G_ROLL,  0.25f, 0.25f, 0.15f,  0.00f, 0.0f, "roll_lo" },
    { S_ROLL_HI,    G_ROLL,  0.30f, 0.30f, 0.15f,  0.00f, 0.0f, "roll_hi" },
    { S_WIND,       G_ROLL,  0.40f, 0.40f, 0.30f,  0.00f, 0.0f, "wind" },
    { S_SQUEAL,     G_ROLL,  0.25f, 0.35f, 0.20f,  0.10f, 0.0f, "squeal" },
    { S_TUNNEL,     G_ROLL,  0.25f, 0.45f, 0.20f,  0.00f, 0.0f, "tunnel" },
    { S_LC_BELL,    G_ALERT, 0.30f, 0.50f, 0.10f,  0.10f, 0.0f, "lc_bell" },
    { S_AIR_HISS,   G_AIR,   0.05f, 0.25f, 0.10f,  0.05f, 0.0f, "exhaust" },
    { S_AIR_HISS,   G_AIR,   0.08f, 0.35f, 0.10f, -0.10f, 0.0f, "release" },   /* + BP charging, panto, sander */
    { S_BRK_GRIND,  G_AIR,   0.20f, 0.20f, 0.15f,  0.00f, 0.0f, "grind" },
    { S_COMP_LOOP,  G_MOTOR, 0.60f, 0.12f, 0.80f, -0.20f, 0.55f, "compressor" },  /* spins up from 0.55 */
    { S_HORN_HI,    G_HORN,  0.025f, 0.07f, 0.06f, 0.00f, 0.965f, "horn_hi" },
    { S_HORN_LO,    G_HORN,  0.025f, 0.07f, 0.06f, 0.00f, 0.965f, "horn_lo" },
    { S_JKV_ALARM,  G_ALERT, 0.004f, 0.03f, 0.01f, 0.20f, 0.0f, "jkv_alarm" },
    { S_VIG_BUZZ,   G_ALERT, 0.006f, 0.03f, 0.01f, 0.20f, 0.0f, "vigilance" }
};
typedef struct Loop {
    AVoice v;
    float cur, tgt, pitch, pitchTgt, quiet, maxVol;
    int starts;
} Loop;

/* ---------------------------------------------------------------- tunables (docs/SOUND.md) */
#define SND_CAB_BACK_MM   1500        /* driver's ear behind the train front */
#define SND_MAX_JOINTS    2048
#define SND_MAX_AXLES     16
#define SND_MAX_SPANS     160
#define SND_MAX_LC        64
#define SND_SHOTS         16          /* one-shot handles remembered (stopped on pause) */
enum { J_SIG = 0, J_SW_TIP, J_SW_FROG, J_BRIDGE, J_LC, J_KINDS };
static const float kJointGain[J_KINDS]  = { 0.42f, 0.26f, 0.80f, 0.55f, 0.32f };
static const float kJointPitch[J_KINDS] = { 1.00f, 1.15f, 1.00f, 0.85f, 0.92f };
static const int   kJointSnd[J_KINDS]   = { S_CLACK, S_CLACK, S_CLACK_SW, S_CLACK_SW, S_CLACK };
/* GTO inverter pitch steps at low speed: band edges km/h and the pitch at each band start (x1.35 at its end) */
static const float kInvV[7] = { 0.0f, 5.0f, 12.0f, 22.0f, 35.0f, 52.0f, 75.0f };
static const float kInvP[6] = { 0.55f, 0.62f, 0.70f, 0.77f, 0.85f, 0.93f };

typedef struct Joint { s32 s; u8 kind; u8 pad[3]; } Joint;
typedef struct Span { s32 s0, s1; u8 tunnel; u8 pad[3]; } Span;

/* ---------------------------------------------------------------- state */
static int   s_ok;                    /* DirectSound running and enabled */
static ASnd  s_snd[S_COUNT];
static int   s_plays[S_COUNT];
static float s_group[G_COUNT];
static float s_master = 0.8f;
static int   s_prof = -1;
static Loop  s_loop[L_COUNT];
static AVoice s_shot[SND_SHOTS]; static int s_shotN;
static int   s_paused;

static const RtSimState *s_stp;      /* session detection */
static u32   s_lastStep;
static int   s_have;                  /* previous-state fields valid */
static float s_lastT, s_bp, s_bcl, s_bct;
static float s_dbp, s_dbcl, s_dbct;   /* smoothed bar/s */
static float s_loadAvg, s_tun, s_brg, s_endFade, s_maxSinceStop, s_clickT, s_wall;
static u8    s_comp, s_jbeep, s_inTun;
static int   s_drvLever, s_drvValve;
static s32   s_front;
static float s_locoGain;

static Joint s_joint[SND_MAX_JOINTS]; static int s_nJoint;
static s32   s_axOff[SND_MAX_AXLES]; static float s_axGain[SND_MAX_AXLES]; static int s_nAx; static s32 s_axMax;
static Span  s_span[SND_MAX_SPANS]; static int s_nSpan;
static s32   s_lc[SND_MAX_LC]; static int s_nLc;
static float s_statT;
static s64   s_t0; static int s_worst[4];                     /* us: rules, joints, voices, au_update */
static int   s_slowFrames, s_framePlays;
static int   s_clacks, s_sessions;
static float s_passLvl, s_passRel;    /* T14: oncoming train beside the cab (snd_passing) */
static int   s_passes;

/* ---------------------------------------------------------------- helpers */
static float clampf(float x, float a, float b) { return x < a ? a : (x > b ? b : x); }
static float sat(float x) { return clampf(x, 0.0f, 1.0f); }
static float smooth(float a, float b, float x)                 /* smoothstep a..b */
{
    float t = sat((x - a) / (b - a));
    return t * t * (3.0f - 2.0f * t);
}
static float powr(float x, float e) { return x <= 0.0f ? 0.0f : (float)pow((double)x, (double)e); }
static float follow(float cur, float tgt, float tau, float dt)
{
    if (tau <= 0.0f || dt <= 0.0f) return dt > 0.0f ? tgt : cur;
    return cur + (tgt - cur) * (1.0f - (float)exp((double)(-dt / tau)));
}

/* au_play with a timing check: binding a voice to another sound creates + fills a DirectSound buffer (on the
   AWE64's hardware buffers that is an upload to the card) */
static int s_slowPlays;
static AVoice play_timed(int s, float vol, float pan, float pitch, int loop)
{
    s64 t0 = prof_now_us();
    AVoice v = au_play(s_snd[s], vol, pan, pitch, loop);
    int us = (int)(prof_now_us() - t0);
    s_framePlays++;
    if (us > 3000 && s_slowPlays++ < 40) log_printf(LOG_INFO, "snd: slow play name=%s us=%d", kSndName[s], us);
    return v;
}

/* clacks keep to the voices bound to them at boot (3 + 3): when all are busy the new clack is skipped (cutting the
   oldest would cost a DirectSound Stop, up to 3 ms on the AWE64), so a burst of axles never makes au_play re-bind
   another sound's voice. Busy state from our own QPC clock, not au_playing: on Win98
   timeGetTime is a thunk to 16-bit MMSYSTEM that waits for the Win16Mutex (measured: 80 ms stalls per call while
   another process - the VNC server - was busy in USER/GDI), so snd.cpp keeps its own count of those calls low. */
#define SND_CLK_CAP 3
static AVoice s_clk[2][SND_CLK_CAP];
static s64   s_clkEnd[2][SND_CLK_CAP];                       /* busy until (prof_now_us), see below */
static int   s_clkSkip;

static int s_slowStops, s_stops; static s64 s_stopUs;
static void stop_timed(AVoice v, int s)
{
    s64 t0 = prof_now_us();
    int us;
    au_stop(v);
    us = (int)(prof_now_us() - t0);
    s_stops++; s_stopUs += us;
    if (us > 3000 && s_slowStops++ < 40) log_printf(LOG_INFO, "snd: slow stop name=%s us=%d", kSndName[s], us);
}

static void shot(int s, int group, float vol, float pitch)
{
    AVoice v;
    float g;
    int c = -1, cap = 0, j, slot = -1;
    s64 now = 0;
    if (!s_ok || !s_snd[s]) return;
    g = vol * s_group[group] * s_endFade;
    if (g < 0.003f) return;
    if (s == S_CLACK || s == S_CLACK_SW) {
        c = s == S_CLACK ? 0 : 1;
        cap = SND_CLK_CAP;
        now = prof_now_us();
        for (j = 0; j < cap; j++) if (!s_clk[c][j] || now >= s_clkEnd[c][j]) { slot = j; break; }
        if (slot < 0) { s_clkSkip++; return; }                  /* all busy: skip (a Stop can cost 3 ms) */
    }
    v = play_timed(s, E_MINF(g, 1.0f), 0.0f, pitch, 0);
    if (v) {
        s_shot[s_shotN] = v; s_shotN = (s_shotN + 1) % SND_SHOTS; s_plays[s]++;
        if (c >= 0) {
            s_clk[c][slot] = v;
            s_clkEnd[c][slot] = now + (s64)((float)au_snd_samples(s_snd[s]) * 1000000.0f /
                                            ((float)au_snd_rate(s_snd[s]) * pitch)) + 20000;
        }
    }
}

static void stop_all(void)
{
    int i;
    for (i = 0; i < L_COUNT; i++) {
        if (s_loop[i].v) au_stop(s_loop[i].v);
        s_loop[i].v = 0;
        s_loop[i].cur = 0.0f;
        s_loop[i].quiet = 0.0f;
    }
    for (i = 0; i < SND_SHOTS; i++) { if (s_shot[i]) au_stop(s_shot[i]); s_shot[i] = 0; }
    au_update();
}

static void loop_run(int i, float dt)
{
    Loop *L = &s_loop[i];
    const LoopDef *d = &kLoop[i];
    float vol;
    L->cur = follow(L->cur, L->tgt, L->tgt > L->cur ? d->tauUp : d->tauDown, dt);
    if (L->tgt <= 0.0f && L->cur < 0.0006f) L->cur = 0.0f;
    if (L->cur > L->maxVol) L->maxVol = L->cur;
    vol = L->cur * s_group[d->group] * s_endFade;
    if (vol > 1.0f) vol = 1.0f;
    if (!L->v) {                                                /* loops never end or get stolen: v = playing */
        if (vol > 0.008f) {                                      /* start at -42 dB, stop below -48 dB (hysteresis) */
            L->pitch = d->startPitch > 0.0f ? d->startPitch : L->pitchTgt;
            L->v = play_timed(d->snd, vol, d->pan, L->pitch, 1);
            L->quiet = 0.0f;
            if (L->v) { L->starts++; s_plays[d->snd]++; }
        }
        return;
    }
    L->pitch = follow(L->pitch, L->pitchTgt, d->tauPitch, dt);
    if (vol < 0.004f) {
        L->quiet += dt;
        if (L->quiet > 0.3f) { stop_timed(L->v, d->snd); L->v = 0; return; }
        vol = 0.0f;
    } else L->quiet = 0.0f;
    au_set(L->v, vol, d->pan, L->pitch);
}

static void set_loop(int i, float vol, float pitch)
{
    s_loop[i].tgt = vol > 0.0f ? vol : 0.0f;
    s_loop[i].pitchTgt = pitch;
}

static int joint_cmp(const void *a, const void *b)
{
    s32 x = ((const Joint *)a)->s, y = ((const Joint *)b)->s;
    return x < y ? -1 : (x > y ? 1 : 0);
}

static void add_joint(s32 s, int kind)
{
    if (s_nJoint >= SND_MAX_JOINTS || s < 0) return;
    s_joint[s_nJoint].s = s;
    s_joint[s_nJoint].kind = (u8)kind;
    s_nJoint++;
}

/* path objects -> joints / tunnel+bridge spans / level crossings; consist -> axle offsets */
static void build_session(void)
{
    const RtPath *p = g_game.sim ? sim_path(g_game.sim) : &g_game.path;
    const RtConsistDef *c = &g_game.consist;
    u32 i;
    int k, nSig = 0, nSw = 0, nBr = 0, nTun = 0;
    float front_m = 0.0f, locoAt = -1.0f;
    s_nJoint = s_nSpan = s_nLc = s_nAx = 0;
    s_axMax = 0;
    for (i = 0; p && i < p->n_obj; i++) {
        const RtObject *o = &p->obj[i];
        if (o->flags & RT_OBJF_OTHER_TRACK) continue;
        switch (o->type) {
        case RT_OBJ_SIG_MAIN: case RT_OBJ_SIG_COMBINED: case RT_OBJ_SIG_BLOCK:
            add_joint(o->s, J_SIG); nSig++; break;
        case RT_OBJ_SWITCH: {
            s32 frog = o->aux > 0 && o->aux <= 35 ? 17000 : (o->aux > 0 && o->aux <= 60 ? 25000 : 34000);
            add_joint(o->s, J_SW_TIP);
            add_joint(o->aux2 == 1 ? o->s - frog : o->s + frog, J_SW_FROG);
            nSw++;
            break;
        }
        case RT_OBJ_BRIDGE: case RT_OBJ_TUNNEL:
            if (o->type == RT_OBJ_BRIDGE) { add_joint(o->s, J_BRIDGE); if (o->aux > 0) add_joint(o->s + o->aux, J_BRIDGE); nBr++; }
            else nTun++;
            if (s_nSpan < SND_MAX_SPANS && o->aux > 0) {
                s_span[s_nSpan].s0 = o->s;
                s_span[s_nSpan].s1 = o->s + o->aux;
                s_span[s_nSpan].tunnel = (u8)(o->type == RT_OBJ_TUNNEL);
                s_nSpan++;
            }
            break;
        case RT_OBJ_LEVEL_CROSSING:
            add_joint(o->s, J_LC);
            if (o->aux == 1 && s_nLc < SND_MAX_LC) s_lc[s_nLc++] = o->s;
            break;
        default: break;
        }
    }
    qsort(s_joint, (size_t)s_nJoint, sizeof(Joint), joint_cmp);
    /* axles of the first vehicles within ~60 m of the cab: [overhang, +wheelbase, L-overhang-wheelbase, L-overhang] */
    for (k = 0; k < c->n && s_nAx + 4 <= SND_MAX_AXLES; k++) {
        const RtVehicleDef *v = &c->veh[k];
        float L = v->length_m > 5.0f ? v->length_m : 20.0f;
        float wb = v->type == RT_VEH_LOCO ? 2.8f : 2.5f, oh = v->type == RT_VEH_LOCO ? 2.6f : 2.45f;
        float off[4];
        int a;
        if (v->type == RT_VEH_LOCO && locoAt < 0.0f) locoAt = front_m + 0.5f * L;
        off[0] = oh; off[1] = oh + wb; off[2] = L - oh - wb; off[3] = L - oh;
        for (a = 0; a < 4; a++) {
            float d = front_m + off[a] - SND_CAB_BACK_MM * 0.001f;
            float g = 1.0f / (1.0f + E_MAXF(d, 0.0f) / 8.0f);
            if (g < 0.12f) continue;
            s_axOff[s_nAx] = (s32)((front_m + off[a]) * 1000.0f);
            s_axGain[s_nAx] = g;
            if (s_axOff[s_nAx] > s_axMax) s_axMax = s_axOff[s_nAx];
            s_nAx++;
        }
        front_m += L;
        if (front_m > 70.0f) break;
    }
    if (locoAt < 0.0f) {                                         /* loco further back (or none in the first 70 m) */
        front_m = 0.0f;
        for (k = 0; k < c->n; k++) {
            if (c->veh[k].type == RT_VEH_LOCO) { locoAt = front_m + 0.5f * c->veh[k].length_m; break; }
            front_m += c->veh[k].length_m;
        }
    }
    s_locoGain = locoAt < 0.0f ? 0.1f : (locoAt < 15.0f ? 1.0f : clampf(1.0f / (1.0f + (locoAt - 15.0f) / 30.0f), 0.12f, 1.0f));
    log_printf(LOG_INFO, "snd: session joints=%d (signals=%d switches=%d bridges=%d) tunnels=%d lc_bells=%d axles=%d "
               "loco_at=%.0f m loco_gain=%.2f", s_nJoint, nSig, nSw, nBr, nTun, s_nLc, s_nAx, (double)locoAt,
               (double)s_locoGain);
}

static void reset_session(const RtSimState *st)
{
    int i;
    stop_all();
    memset(s_loop, 0, sizeof(s_loop));
    for (i = 0; i < L_COUNT; i++) s_loop[i].pitch = s_loop[i].pitchTgt = 1.0f;
    s_have = 0;
    s_dbp = s_dbcl = s_dbct = 0.0f;
    s_loadAvg = s_tun = s_brg = 0.0f;
    s_endFade = 1.0f;
    s_maxSinceStop = 0.0f;
    s_clickT = 0.0f;
    s_comp = st->compressor;
    s_jbeep = st->jkv_beep;
    s_inTun = 0;
    s_drvLever = g_game.drv.lever_step;
    s_drvValve = g_game.drv.valve;
    s_front = st->s_front_mm;
    s_statT = 0.0f;
    s_sessions++;
    build_session();
}

/* ---------------------------------------------------------------- rail joints */
static void joints_run(const RtSimState *st)
{
    s32 f0 = s_front, f1 = st->s_front_mm, lo, hi;
    int a, j, n = 0, b, e, mid;
    float spd;
    s_front = f1;
    if (f1 == f0 || s_nJoint == 0 || s_nAx == 0) return;
    if (f1 - f0 > 40000 || f0 - f1 > 40000) return;              /* skip / restart: resync silently */
    spd = clampf(0.2f + 0.8f * st->speed_kmh / 100.0f, 0.2f, 1.1f);
    if (st->speed_kmh < 2.0f) spd *= st->speed_kmh * 0.5f;
    lo = (f0 < f1 ? f0 : f1) - s_axMax - 1;
    hi = f0 > f1 ? f0 : f1;
    b = 0; e = s_nJoint;                                          /* first joint >= lo */
    while (b < e) { mid = (b + e) / 2; if (s_joint[mid].s < lo) b = mid + 1; else e = mid; }
    for (j = b; j < s_nJoint && s_joint[j].s <= hi && n < 4; j++) {
        const Joint *J = &s_joint[j];
        for (a = 0; a < s_nAx && n < 4; a++) {
            s32 p0 = f0 - s_axOff[a], p1 = f1 - s_axOff[a];
            int hit = f1 > f0 ? (J->s > p0 && J->s <= p1) : (J->s < p0 && J->s >= p1);
            if (hit) {
                u32 h = (u32)J->s * 2654435761u + (u32)a * 40503u;
                float var = 0.94f + 0.12f * (float)((h >> 16) & 255) / 255.0f;
                float g = kJointGain[J->kind] * s_axGain[a] * spd;
                if (J->kind == J_SW_FROG && (a & 1)) g *= 0.8f;
                shot(kJointSnd[J->kind], G_CLACK, g * (0.9f + 0.2f * (float)((h >> 8) & 255) / 255.0f),
                     kJointPitch[J->kind] * var);
                n++;
                s_clacks++;
            }
        }
    }
}

/* Voices are bound to one sound each (e_audio: a static buffer per voice). Binding = create + fill, and on the AWE64's
   hardware buffers an upload to the card (~90 us per KB: 4 ms for a 44 KB loop). So at boot every voice of the pool is
   bound once: the loops (air_hiss x2: exhaust, release/charge) and the one-shots with their usual overlap (clack x3,
   clack_sw x3). au_play then finds a free voice of the same sound; only tunnel_in, the level-crossing bell and the
   JKV alarm (rare and small, ~2 ms) re-bind a voice: e_audio takes the free voice used longest ago, so the rare one-shots are warmed
   first and get evicted before any loop. Keep the sound count + extra copies <= AU_MAX_VOICES when adding sounds. */
static const unsigned char kWarm[AU_MAX_VOICES] = {
    S_EMERG, S_JKV_BRAKE, S_MB_CLOSE, S_PANTO,                 /* rare first: lowest use order = evicted first */
    S_TRAC_MOTOR, S_TRAC_INV, S_AUX_HUM, S_AUX_BLOW, S_ROLL_LO, S_ROLL_HI, S_WIND, S_SQUEAL, S_TUNNEL,
    S_AIR_HISS, S_AIR_HISS, S_BRK_GRIND, S_COMP_LOOP, S_HORN_HI, S_HORN_LO, S_VIG_BUZZ,
    S_CLACK, S_CLACK, S_CLACK, S_CLACK_SW, S_CLACK_SW, S_CLACK_SW, S_CLICK, S_JKV_BEEP, S_COMP_STOP, S_CHIME,
    S_DOOR_BEEP, S_DOOR_CLOSE
};                                          /* not bound at boot: tunnel_in, lc_bell, jkv_alarm (rare, 18-22 KB) */

static void warm_voices(void)
{
    AVoice h[AU_MAX_VOICES];
    s64 t0 = prof_now_us();
    int i, n = 0, hw = 0;
    for (i = 0; i < AU_MAX_VOICES; i++) {
        h[i] = s_snd[kWarm[i]] ? au_play(s_snd[kWarm[i]], 0.0f, 0.0f, 1.0f, 1) : 0;   /* silent, held as loops */
        if (h[i]) { n++; hw += au_voice_hw(h[i]); }
    }
    for (i = 0; i < AU_MAX_VOICES; i++) if (h[i]) au_stop(h[i]);
    log_printf(LOG_INFO, "snd: warm voices=%d hw=%d ms=%d", n, hw, (int)((prof_now_us() - t0) / 1000));
}

/* ---------------------------------------------------------------- public */
int snd_init(void *hwnd)
{
    int i, ok = 0;
    char path[E_PATH], rel[64];
    memset(s_snd, 0, sizeof(s_snd));
    memset(s_plays, 0, sizeof(s_plays));
    memset(s_loop, 0, sizeof(s_loop));
    memset(s_shot, 0, sizeof(s_shot));
    s_ok = 0;
    s_stp = NULL;
    s_endFade = 1.0f;
    for (i = 0; i < G_COUNT; i++) s_group[i] = clampf(cfg_float(g_cfg, "sound", kGroupKey[i], 1.0f), 0.0f, 2.0f);
    s_master = clampf(cfg_float(g_cfg, "sound", "volume", 0.8f), 0.0f, 1.0f);
    if (!cfg_int(g_cfg, "sound", "enable", 1) || arg_has("-nosound")) {
        log_printf(LOG_INFO, "snd: disabled (rata.ini [sound] enable=0 or -nosound)");
        return 0;
    }
    au_set_global_focus(cfg_int(g_cfg, "sound", "globalFocus", 0));
    if (!au_init(hwnd, 22050)) { log_printf(LOG_INFO, "snd: silent mode"); return 0; }
    for (i = 0; i < S_COUNT; i++) {
        e_snprintf(rel, (int)sizeof(rel), "snd\\%s.wav", kSndName[i]);
        data_path(path, (int)sizeof(path), rel);
        s_snd[i] = au_load(path);
        if (s_snd[i]) ok++;
        else log_printf(LOG_WARN, "warn: snd missing %s", rel);
    }
    au_master(s_master);
    s_ok = ok > 0;
    if (s_ok) { au_update(); warm_voices(); }
    s_prof = prof_section("snd");
    log_printf(LOG_INFO, "snd: init sounds=%d/%d master=%.2f groups motor=%.2f rolling=%.2f air=%.2f alerts=%.2f "
               "horn=%.2f clacks=%.2f cab=%.2f", ok, S_COUNT, (double)s_master, (double)s_group[G_MOTOR],
               (double)s_group[G_ROLL], (double)s_group[G_AIR], (double)s_group[G_ALERT], (double)s_group[G_HORN],
               (double)s_group[G_CLACK], (double)s_group[G_CAB]);
    if (!s_ok) au_shutdown();
    return s_ok;
}

void snd_event(const RtEvent *e, const RtSimState *st)
{
    float lg;
    if (!s_ok || s_paused) return;
    if (st != s_stp || st->step < s_lastStep) return;           /* events of a session snd_frame hasn't seen yet */
    lg = E_MAXF(s_locoGain, 0.3f);
    switch (e->code) {
    case RT_EV_MB_CLOSED: shot(S_MB_CLOSE, G_CAB, 0.45f * lg, 1.0f); break;
    case RT_EV_MB_OPENED: shot(S_MB_CLOSE, G_CAB, 0.32f * lg, 1.3f); break;
    case RT_EV_MB_TRIP:   shot(S_MB_CLOSE, G_CAB, 0.42f * lg, 1.25f); break;
    case RT_EV_PANTO_UP:  shot(S_PANTO, G_CAB, 0.35f * lg, 1.0f); break;
    case RT_EV_PANTO_DOWN: shot(S_PANTO, G_CAB, 0.28f * lg, 0.72f); break;
    case RT_EV_REVERSER:  shot(S_CLICK, G_CAB, 0.45f, 0.62f); break;
    case RT_EV_EMERGENCY: shot(S_EMERG, G_AIR, 0.60f, 1.0f); break;
    case RT_EV_STOPPED:   if (s_maxSinceStop > 3.0f) shot(S_CLACK_SW, G_ROLL, 0.22f, 0.5f); s_maxSinceStop = 0.0f; break;
    case RT_EV_JKV_INTERVENTION: case RT_EV_JKV_EMERGENCY: shot(S_JKV_BRAKE, G_ALERT, 0.40f, 1.0f); break;
    case RT_EV_JKV_PERMIT: shot(S_JKV_BEEP, G_ALERT, 0.18f, 1.25f); break;
    case RT_EV_SVC_DOORS_RELEASED: shot(S_CLICK, G_CAB, 0.35f, 0.85f); break;
    case RT_EV_SVC_DOORS_OPEN:     shot(S_DOOR_CLOSE, G_CAB, 0.20f, 1.12f); break;
    case RT_EV_SVC_DOORS_CLOSING:  shot(S_DOOR_BEEP, G_ALERT, 0.22f, 1.0f); break;
    case RT_EV_SVC_DOORS_CLOSED:   shot(S_DOOR_CLOSE, G_CAB, 0.30f, 1.0f); break;
    case RT_EV_SVC_DEPART_READY:   shot(S_CHIME, G_ALERT, 0.30f, 1.0f); break;
    default: break;
    }
}

void snd_frame(const RtSimState *st, float dt)
{
    float v, load, te, eb, dts, pw, lg, k, inv, x;
    s32 cab;
    int i, inTun = 0, inBr = 0;
    if (!s_ok || !st) return;
    prof_begin(s_prof);
    s_t0 = prof_now_us();
    s_paused = 0;
    if (st != s_stp || st->step < s_lastStep) { s_stp = st; reset_session(st); s_t0 = prof_now_us(); }
    s_lastStep = st->step;
    if (dt < 0.0f) dt = 0.0f;
    if (dt > 0.1f) dt = 0.1f;
    s_wall += dt;
    v = st->speed_kmh;
    if (v > s_maxSinceStop) s_maxSinceStop = v;
    lg = s_locoGain;

    /* derivatives of the air (bar per sim second), smoothed in real time */
    dts = st->t_s - s_lastT;
    if (s_have && dts > 0.0f && dts < 1.0f) {
        s_dbp = follow(s_dbp, (st->bp_bar - s_bp) / dts, 0.12f, dt);
        s_dbcl = follow(s_dbcl, (st->bc_loco_bar - s_bcl) / dts, 0.12f, dt);
        s_dbct = follow(s_dbct, (st->bc_train_bar - s_bct) / dts, 0.12f, dt);
    } else if (!s_have) s_dbp = s_dbcl = s_dbct = 0.0f;
    s_have = 1;
    s_lastT = st->t_s; s_bp = st->bp_bar; s_bcl = st->bc_loco_bar; s_bct = st->bc_train_bar;

    /* end of the service: fade out, then stop everything */
    if (st->svc_result != RT_SVR_RUNNING) {
        if (s_endFade > 0.0f) {
            s_endFade -= dt / 4.0f;
            if (s_endFade <= 0.0f) { s_endFade = 0.0f; stop_all(); log_printf(LOG_INFO, "snd: service over, faded out"); }
        }
        if (s_endFade <= 0.0f) { prof_end(s_prof); return; }
    }

    /* where the cab is */
    cab = st->s_front_mm - SND_CAB_BACK_MM;
    for (i = 0; i < s_nSpan; i++)
        if (cab >= s_span[i].s0 && cab < s_span[i].s1) { if (s_span[i].tunnel) inTun = 1; else inBr = 1; }
    s_tun = follow(s_tun, inTun ? 1.0f : 0.0f, inTun ? 0.3f : 0.5f, dt);
    s_brg = follow(s_brg, inBr ? 1.0f : 0.0f, 0.2f, dt);
    if (inTun && !s_inTun && v > 50.0f) shot(S_TUNNEL_IN, G_ROLL, 0.50f * sat((v - 50.0f) / 100.0f + 0.3f), 1.0f);
    s_inTun = (u8)inTun;

    /* traction: load from the motor force (traction 280 kN, e-brake 150 kN full scale) */
    pw = (st->panto == RT_PANTO_UP && st->main_breaker && st->line_ok) ? 1.0f : 0.0f;
    te = st->te_kn > 0.0f ? st->te_kn : 0.0f;
    eb = st->eb_kn > 0.0f ? st->eb_kn : 0.0f;
    load = sat(E_MAXF(te / 280.0f, eb / 150.0f));
    s_loadAvg = follow(s_loadAvg, load, 5.0f, dt);
    /* inverter: GTO-style stepping below 75 km/h (pitch rises in a band, drops at the next), synchronous above */
    if (v >= kInvV[6]) inv = kInvP[5] * 1.35f * v / kInvV[6];
    else {
        for (i = 0; i < 5 && v >= kInvV[i + 1]; i++) {}
        inv = kInvP[i] * (1.0f + 0.35f * (v - kInvV[i]) / (kInvV[i + 1] - kInvV[i]));
    }
    k = (float)sqrt((double)load);
    set_loop(L_INV, 0.26f * k * (1.0f - smooth(55.0f, 100.0f, v)) * lg, clampf(inv, 0.3f, 2.5f));
    x = clampf(v / 100.0f, 0.1f, 2.2f);
    if (st->slip) x *= 1.0f + 0.04f * (float)sin((double)(s_wall * 31.4f));
    set_loop(L_MOTOR, 0.30f * (0.15f + 0.85f * k) * smooth(2.0f, 25.0f, v) * lg, x);
    set_loop(L_HUM, pw * (0.11f + 0.05f * load) * lg, 1.0f);
    set_loop(L_BLOW, pw * (0.10f + 0.10f * s_loadAvg) * lg, pw > 0.0f ? 0.85f + 0.30f * s_loadAvg : 0.35f);

    /* running gear */
    set_loop(L_ROLL_LO, 0.42f * powr(sat(v / 50.0f), 0.7f) * (0.85f + 0.15f * v / 160.0f) * (1.0f + 0.8f * s_tun) *
             (1.0f + 0.35f * s_brg), (0.6f + 0.55f * E_MINF(v, 200.0f) / 160.0f) * (1.0f - 0.06f * s_brg));
    {   /* T14: an oncoming train alongside: pressure-wave roar on the wind + high rolling loops (louder with the
           closing speed, pitch up) */
        float pr = smooth(40.0f, 260.0f, s_passRel), pl = s_passLvl * s_passLvl * (3.0f - 2.0f * s_passLvl);
        float rollHi = 0.30f * smooth(30.0f, 170.0f, v) * (1.0f + 0.5f * s_tun), wind;
        x = v / 200.0f;
        wind = 0.30f * x * x * (1.0f + 0.3f * s_tun);
        set_loop(L_ROLL_HI, rollHi + 0.40f * pl * pr, 0.8f + 0.35f * v / 200.0f + 0.25f * pl * pr);
        set_loop(L_WIND, wind + 0.55f * pl * (0.3f + 0.7f * pr), 0.85f + 0.3f * x + 0.35f * pl * pr);
    }
    set_loop(L_TUNNEL, 0.40f * s_tun * powr(sat(v / 70.0f), 0.8f), 0.8f + 0.3f * sat(v / 160.0f));
    {
        float R = (float)(st->radius_m < 0 ? -st->radius_m : st->radius_m);
        float kc = R > 0.0f ? sat((700.0f - R) / 250.0f) : 0.0f;
        float fl = 0.55f + 0.45f * (float)sin((double)(st->t_s * 1.3f)) * (float)sin((double)(st->t_s * 0.37f + 1.0f));
        set_loop(L_SQUEAL, 0.12f * kc * smooth(8.0f, 20.0f, v) * (1.0f - smooth(70.0f, 110.0f, v)) * fl, 1.0f);
    }
    {   /* level-crossing bell: nearest crossing with a warning system, -40 m .. +450 m from the cab */
        float best = 0.0f;
        for (i = 0; i < s_nLc; i++) {
            float d = (float)(s_lc[i] - cab) * 0.001f, g;
            if (d < -40.0f || d > 450.0f) continue;
            g = d > 0.0f ? powr(1.0f - d / 450.0f, 1.5f) : 1.0f + d / 40.0f;
            if (g > best) best = g;
        }
        set_loop(L_BELL, 0.22f * best, 1.0f);
    }

    /* brakes and air */
    x = powr(sat((-s_dbp - 0.02f) / 0.4f), 0.7f);                 /* 0.02 bar/s dead band: no hiss from jitter */
    if (st->emergency && st->bp_bar > 0.2f) x = E_MAXF(x, 1.25f);
    set_loop(L_EXH, 0.40f * x, 1.0f + 0.08f * sat(x));
    {   /* one voice for the quieter air: BC release (pitch 0.72), BP charging (0.5), pantograph cylinder (0.9),
           sander (1.35); the loudest one sets the pitch */
        float rel = 0.30f * powr(sat((-s_dbcl - 0.03f) / 0.5f), 0.7f) * lg + 0.16f * powr(sat((-s_dbct - 0.02f) / 0.3f), 0.7f);
        float chg = 0.12f * powr(sat((s_dbp - 0.02f) / 0.35f), 0.7f), aux = 0.0f, p = 0.72f, best = rel;
        if (st->panto == RT_PANTO_RISING || st->panto == RT_PANTO_LOWERING) aux = 0.10f * lg;
        if (st->sanding) aux = E_MAXF(aux, 0.06f);
        if (chg > best) { best = chg; p = 0.5f; }
        if (aux > best) { best = aux; p = st->sanding ? 1.35f : 0.9f; }
        set_loop(L_REL, best, p);
    }
    set_loop(L_GRIND, 0.30f * powr(sat(st->air_brake_kn / 250.0f), 0.6f) * smooth(0.5f, 12.0f, v),
             0.7f + 0.5f * E_MINF(v, 160.0f) / 160.0f);

    /* compressor: loop by state (spins up by pitch), contactor click + run-down/unloader one-shot on the edges */
    if (st->compressor && !s_comp) shot(S_CLICK, G_MOTOR, 0.30f * lg, 0.5f);           /* contactor */
    if (!st->compressor && s_comp) shot(S_COMP_STOP, G_MOTOR, 0.30f * lg, 1.0f);
    s_comp = st->compressor;
    set_loop(L_COMP, st->compressor ? 0.30f * lg : 0.0f, 1.0f);

    /* horn: attack with a small pitch rise, release with a small drop */
    for (i = 0; i < 2; i++) {
        int li = i == 0 ? L_HORN_HI : L_HORN_LO, on = st->horn == (i == 0 ? RT_HORN_HIGH : RT_HORN_LOW);
        set_loop(li, on ? 0.55f : 0.0f, on ? 1.0f : 0.975f);
    }

    /* JKV + vigilance */
    if (st->jkv_beep == RT_JKV_BEEP_SHORT && s_jbeep == RT_JKV_BEEP_OFF) shot(S_JKV_BEEP, G_ALERT, 0.35f, 1.0f);
    s_jbeep = st->jkv_beep;
    set_loop(L_JKV, st->jkv_beep == RT_JKV_BEEP_CONT ? 0.35f : 0.0f, 1.0f);
    set_loop(L_VIG, st->vigil_level == RT_VIG_BUZZER ? 0.30f : 0.0f, 1.0f);

    /* the driver's own controls click (not under the autopilot, which moves the lever continuously) */
    s_clickT -= dt;
    if (!g_game.autopilot) {
        if (g_game.drv.lever_step != s_drvLever && s_clickT <= 0.0f) { shot(S_CLICK, G_CAB, 0.22f, 1.0f); s_clickT = 0.06f; }
        if (g_game.drv.valve != s_drvValve) shot(S_CLICK, G_CAB, 0.28f, 0.8f);
    }
    s_drvLever = g_game.drv.lever_step;
    s_drvValve = g_game.drv.valve;

    {   /* timing of the parts (worst per session, logged at shutdown): rules / joints / voices / au_update */
        s64 t1 = prof_now_us(), t2, t3, t4;
        joints_run(st);
        t2 = prof_now_us();
        for (i = 0; i < L_COUNT; i++) loop_run(i, dt);
        t3 = prof_now_us();
        au_update();
        t4 = prof_now_us();
        if (t4 - s_t0 > 8000 && s_slowFrames++ < 20)
            log_printf(LOG_INFO, "snd: slow frame t=%.1f us rules=%d joints=%d voices=%d au_update=%d plays=%d",
                       (double)st->t_s, (int)(t1 - s_t0), (int)(t2 - t1), (int)(t3 - t2), (int)(t4 - t3), s_framePlays);
        s_framePlays = 0;
        if ((int)(t1 - s_t0) > s_worst[0]) s_worst[0] = (int)(t1 - s_t0);
        if ((int)(t2 - t1) > s_worst[1]) s_worst[1] = (int)(t2 - t1);
        if ((int)(t3 - t2) > s_worst[2]) s_worst[2] = (int)(t3 - t2);
        if ((int)(t4 - t3) > s_worst[3]) s_worst[3] = (int)(t4 - t3);
    }

    s_statT += dt;
    if (s_statT >= 60.0f) {
        AuStats as;
        char buf[256];
        int n = 0;
        s_statT = 0.0f;
        au_stats(&as);
        buf[0] = 0;
        for (i = 0; i < L_COUNT && n < (int)sizeof(buf) - 24; i++)
            if (s_loop[i].v) n += e_snprintf(buf + n, (int)sizeof(buf) - n, " %s=%.2f", kLoop[i].name, (double)s_loop[i].cur);
        log_printf(LOG_INFO, "snd: stat t=%.0f v=%.0f voices=%d hw=%d sw=%d plays=%d steals=%d fails=%d clacks=%d "
                   "upd_us_avg=%d upd_us_max=%d calls_last=%d loops:%s", (double)st->t_s, (double)v, as.voicesBusy,
                   as.voicesHw, as.voicesSw, as.plays, as.steals, as.fails, s_clacks,
                   as.updates ? (int)(as.updUsSum / as.updates) : 0, as.updUsMax, as.lastCalls, buf);
    }
    prof_end(s_prof);
}

void snd_pause(int paused)
{
    if (!s_ok) return;
    if (paused && !s_paused) stop_all();                         /* loops fade back in on the next snd_frame */
    s_paused = paused ? 1 : 0;
}

void snd_shutdown(void)
{
    char buf[768];
    int i, n = 0;
    if (s_ok) {
        AuStats as;
        au_stats(&as);
        buf[0] = 0;
        for (i = 0; i < S_COUNT && n < (int)sizeof(buf) - 24; i++)
            if (s_plays[i]) n += e_snprintf(buf + n, (int)sizeof(buf) - n, " %s=%d", kSndName[i], s_plays[i]);
        log_printf(LOG_INFO, "snd: plays%s", buf);
        n = 0; buf[0] = 0;
        for (i = 0; i < L_COUNT && n < (int)sizeof(buf) - 24; i++)
            if (s_loop[i].starts) n += e_snprintf(buf + n, (int)sizeof(buf) - n, " %s=%.2f", kLoop[i].name,
                                                 (double)s_loop[i].maxVol);
        log_printf(LOG_INFO, "snd: loop_max_vol%s", buf);
        log_printf(LOG_INFO, "snd: stops=%d avg_us=%d clacks_skipped=%d", s_stops, s_stops ? (int)(s_stopUs / s_stops) : 0,
                   s_clkSkip);
        log_printf(LOG_INFO, "snd: worst_us rules=%d joints=%d voices=%d au_update=%d passes=%d", s_worst[0], s_worst[1],
                   s_worst[2], s_worst[3], s_passes);
        log_printf(LOG_INFO, "snd: shutdown sessions=%d clacks=%d plays=%d steals=%d fails=%d errors=%d updates=%d "
                   "calls=%d upd_us_avg=%d upd_us_max=%d", s_sessions, s_clacks, as.plays, as.steals, as.fails,
                   as.errors, as.updates, as.calls, as.updates ? (int)(as.updUsSum / as.updates) : 0, as.updUsMax);
        stop_all();
        au_shutdown();
    }
    s_ok = 0;
}

/* T10: master volume from the Options page (live; saved to rata.ini [sound] volume by the caller) */
void snd_passing(float level, float rel_kmh)
{
    if (level > 0.5f && s_passLvl <= 0.5f) s_passes++;
    s_passLvl = clampf(level, 0.0f, 1.0f);
    s_passRel = rel_kmh > 0.0f ? rel_kmh : 0.0f;
}

void snd_set_volume(float v)
{
    s_master = clampf(v, 0.0f, 1.0f);
    if (s_ok) au_master(s_master);
}

float snd_volume(void) { return s_master; }
