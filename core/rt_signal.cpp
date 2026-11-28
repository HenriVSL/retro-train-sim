/* rt_signal.cpp - simplified interlocking, dispatcher, departure handshake and ghost trains (T3).
   Model: rt_signal.h and docs/SIGNALS_JKV.md. Float rules: rt_math.h (one float operation per statement). */
#include "rt_sim_int.h"
#include "rt_math.h"
#include <string.h>

/* ==== TUNABLES (interlocking / ghosts) =================================================================== */
#define SIG_ROUTE_SET_MM      8000000   /* dispatcher sets routes for signals up to this far ahead of the front (T19:
                                           was 6 km) */
#define SIG_ROUTE_JKV_MARGIN  1000000   /* ... and at least this far beyond what the JKV can know (rt_jkv_horizon_mm) */
#define SIG_ROUTE_MAX_MM      16000000  /* ... but no further */
#define SIG_ROUTE_MIN_BLOCKS  3         /* ... and always the next 3 signals */
#define SIG_DISPATCH_DELAY_S  5         /* a route / departure is cleared this long after it became possible */
#define SIG_DEP_PRECLEAR_S    3         /* a train ready in time gets its exit signal this long before departure */
#define SIG_DEFAULT_SW_KMH    35        /* Aja 35 switch speed when the switch has no speed in the data */
#define GHOST_HEADWAY_MM      400000    /* a ghost keeps its front this far behind the rear of the train ahead */
#define GHOST_SIG_STOP_MM     20000     /* ... and stops this far before a signal whose block is occupied */
#define GHOST_MAX_STEP_MM     740       /* catch-up speed limit: 740 mm per step = 160 km/h */
/* ========================================================================================================= */

#define SIG_DELAY_STEPS (SIG_DISPATCH_DELAY_S * RT_STEPS_PER_S)

/* ---- the two values owned by T4 (service): read only through these accessors ------------------------ */
static u32 sig_clock_s(const RtSim *sim) { return sim->clock_s; }
static int sig_depart_request(const RtSim *sim) { return sim->depart_request; }

/* ---- helpers --------------------------------------------------------------------------------------- */
static int is_block_signal(const RtObject *o)
{
    if (o->type != RT_OBJ_SIG_MAIN && o->type != RT_OBJ_SIG_COMBINED && o->type != RT_OBJ_SIG_BLOCK) return 0;
    if (o->flags & (RT_OBJF_BACKSIDE | RT_OBJF_OTHER_TRACK)) return 0;
    return 1;
}

/* main aspect limited to what the signal can show (RULES A2: a signal that can't show Aja 35 shows Aja) */
static int cap_main(int want, u8 caps)
{
    if (want == RT_ASPECT_AJA35) {
        if (caps & RT_ASP_AJA35) return RT_ASPECT_AJA35;
        if (caps & RT_ASP_AJA) return RT_ASPECT_AJA;
        return RT_ASPECT_SEIS;
    }
    if (want == RT_ASPECT_AJA) {
        if (caps & RT_ASP_AJA) return RT_ASPECT_AJA;
        if (caps & RT_ASP_AJA35) return RT_ASPECT_AJA35;
        return RT_ASPECT_SEIS;
    }
    return RT_ASPECT_SEIS;
}
static u8 main_bit(int a)
{
    return (u8)(a == RT_ASPECT_AJA ? RT_ASP_AJA : a == RT_ASPECT_AJA35 ? RT_ASP_AJA35 : RT_ASP_SEIS);
}
/* distant part showing the next main aspect `next`, limited to the caps (0 = no distant part) */
static u8 distant_bits(int next, u8 caps)
{
    if (!(caps & (RT_ASP_ODOTA_SEIS | RT_ASP_ODOTA_AJA35 | RT_ASP_ODOTA_AJA))) return 0;
    if (next == RT_ASPECT_AJA35) {
        if (caps & RT_ASP_ODOTA_AJA35) return RT_ASP_ODOTA_AJA35;
        if (caps & RT_ASP_ODOTA_AJA) return RT_ASP_ODOTA_AJA;
    }
    if (next == RT_ASPECT_AJA || next == RT_ASPECT_AJA35) {
        if (caps & RT_ASP_ODOTA_AJA) return RT_ASP_ODOTA_AJA;
        if (caps & RT_ASP_ODOTA_AJA35) return RT_ASP_ODOTA_AJA35;
    }
    return RT_ASP_ODOTA_SEIS;   /* a distant signal always can show Odota seis (dark = Odota seis) */
}

/* first block index with s > x (n_block if none) */
static void signal_update(RtSim *sim, int advance, int placing);

static s32 first_block_after(const RtSignalState *g, s32 x)
{
    u32 lo = 0, hi = g->n_block;
    while (lo < hi) {
        u32 mid = (lo + hi) / 2;
        if (g->blk[mid].s > x) hi = mid; else lo = mid + 1;
    }
    return (s32)lo;
}

/* does any train other than `skip` (-1 = our train, ghost index, or -2 = none) overlap [a, b) ? */
static int span_occupied(const RtSim *sim, s32 a, s32 b, int skip)
{
    const RtSignalState *g = &sim->sig;
    s32 f, r;
    u32 i;
    if (skip != -1) {
        f = sim->train.s_front;
        r = f - sim->train.len_mm;
        if (r < b && f >= a) return 1;
    }
    for (i = 0; i < g->n_ghost; i++) {
        if ((int)i == skip || g->ghost[i].state != 1) continue;
        f = g->ghost[i].front;
        r = f - g->ghost[i].len;
        if (r < b && f >= a) return 1;
    }
    return 0;
}

/* ---- init ------------------------------------------------------------------------------------------ */
int rt_signal_init(RtSim *sim, RtArena *a)
{
    RtSignalState *g = &sim->sig;
    const RtPath *p = sim->path;
    u32 i, n = 0, k;
    memset(g, 0, sizeof(*g));
    for (i = 0; i < p->n_obj; i++) if (is_block_signal(&p->obj[i])) n++;
    g->n_obj = p->n_obj;
    g->objkind = (u8 *)rt_alloc(a, p->n_obj ? p->n_obj : 1u);
    g->objref = (s16 *)rt_alloc(a, (p->n_obj ? p->n_obj : 1u) * (u32)sizeof(s16));
    g->blk = (RtSigBlock *)rt_alloc(a, (n ? n : 1u) * (u32)sizeof(RtSigBlock));
    if (!g->objkind || !g->objref || !g->blk) return 0;
    memset(g->objkind, 0, p->n_obj);
    n = 0;
    for (i = 0; i < p->n_obj; i++) {
        const RtObject *o = &p->obj[i];
        g->objref[i] = -1;
        if (is_block_signal(o)) {
            if (n > 0 && g->blk[n - 1].s == o->s) {       /* two of ours at the same s: one block */
                g->objkind[i] = RT_SK_BLOCK;
                g->objref[i] = (s16)(n - 1);
                continue;
            }
            memset(&g->blk[n], 0, sizeof(RtSigBlock));
            g->blk[n].s = o->s;
            g->blk[n].obj = (s16)i;
            g->blk[n].caps = o->aspects;
            if (!(o->aspects & (RT_ASP_SEIS | RT_ASP_AJA | RT_ASP_AJA35))) g->blk[n].caps |= RT_ASP_SEIS | RT_ASP_AJA;
            g->blk[n].sw_s = -1;
            g->blk[n].exit_stop = -1;
            g->blk[n].aspect = RT_ASPECT_SEIS;
            g->blk[n].lit = RT_ASP_SEIS;
            g->blk[n].why = RT_SW_NOROUTE;
            g->objkind[i] = RT_SK_BLOCK;
            g->objref[i] = (s16)n;
            n++;
        } else if (o->type == RT_OBJ_SIG_MAIN || o->type == RT_OBJ_SIG_COMBINED || o->type == RT_OBJ_SIG_BLOCK) {
            g->objkind[i] = (u8)((o->flags & RT_OBJF_BACKSIDE) ? RT_SK_BACK : RT_SK_OTHER_MAIN);
        } else if (o->type == RT_OBJ_SIG_DISTANT) {
            if (o->flags & RT_OBJF_BACKSIDE) g->objkind[i] = RT_SK_BACK;
            else if (o->flags & RT_OBJF_OTHER_TRACK) g->objkind[i] = RT_SK_OTHER_DIST;
            else g->objkind[i] = RT_SK_DISTANT;     /* objref filled below */
        }
    }
    g->n_block = n;
    for (k = 0; k < n; k++) {
        RtSigBlock *b = &g->blk[k];
        u32 j;
        b->end_s = k + 1 < n ? g->blk[k + 1].s : p->length_mm;
        for (j = rt_path_first_obj(p, b->s); j < p->n_obj && p->obj[j].s < b->end_s; j++) {
            const RtObject *o = &p->obj[j];
            if (o->type == RT_OBJ_SWITCH && (o->flags & RT_OBJF_DIVERGING)) {
                b->sw_s = o->s;
                b->sw_kmh = (s16)(o->aux > 0 ? o->aux : SIG_DEFAULT_SW_KMH);
                break;
            }
        }
    }
    for (i = 0; i < p->n_obj; i++) {
        if (g->objkind[i] == RT_SK_DISTANT) {
            s32 kk = first_block_after(g, p->obj[i].s);
            g->objref[i] = (s16)(kk < (s32)n ? kk : -1);
        }
    }
    g->prev_front = sim->train.s_front;
    g->next_k = first_block_after(g, sim->train.s_front);
    g->last_next_obj = -2;
    g->last_next_aspect = -1;
    signal_update(sim, 0, 0);   /* first evaluation */
    for (k = 0; k < n; k++) if (g->blk[k].timer > 0) g->blk[k].timer = SIG_DELAY_STEPS;   /* routes already set */
    signal_update(sim, 0, 0);
    return 1;
}

void rt_signal_service_init(RtSim *sim, const RtService *svc)
{
    RtSignalState *g = &sim->sig;
    u32 i, k;
    g->svc = svc;
    g->active = svc ? 1 : 0;
    g->n_stop = 0;
    g->n_ghost = 0;
    for (k = 0; k < g->n_block; k++) g->blk[k].exit_stop = -1;
    if (!svc) return;
    g->last_clock = sig_clock_s(sim);
    g->sub = 0;
    g->n_stop = svc->n_stop < RT_SIG_MAX_STOPS ? svc->n_stop : RT_SIG_MAX_STOPS;
    for (i = 0; i < g->n_stop; i++) {
        const RtSvcStop *st = &svc->stop[i];
        s32 kk;
        g->dep_state[i] = 1;
        g->dep_timer[i] = 0;
        if (st->kind == RT_STOP_PASS || st->dep < 0 || i + 1 >= svc->n_stop) continue;
        kk = first_block_after(g, st->s_stop);
        if (kk >= (s32)g->n_block) continue;
        if (g->blk[kk].s <= sim->train.s_front) continue;     /* already behind us */
        g->blk[kk].exit_stop = (s16)i;
        g->dep_state[i] = 0;
        /* the scenario starts with the train boarded and ready: the dispatcher has had the time already */
        if (i == 0 && sig_depart_request(sim)) g->dep_timer[i] = SIG_DELAY_STEPS;
    }
    /* ghosts: place the ones already running at the start time (front first, behind the trains ahead) */
    g->n_ghost = svc->n_ghost < RT_SIG_MAX_GHOSTS ? svc->n_ghost : RT_SIG_MAX_GHOSTS;
    for (i = 0; i < g->n_ghost; i++) {
        g->ghost[i].state = 0;
        g->ghost[i].len = svc->ghost[i].len_m * RT_MM_PER_M;
        g->ghost[i].front = 0;
    }
    for (k = 0; k < g->n_block; k++) {      /* routes are set again with the service (ghosts placed first) */
        g->blk[k].aspect = RT_ASPECT_SEIS;
        g->blk[k].lit = RT_ASP_SEIS;
        g->blk[k].timer = 0;
    }
    signal_update(sim, 0, 1);
    for (k = 0; k < g->n_block; k++) if (g->blk[k].timer > 0) g->blk[k].timer = SIG_DELAY_STEPS;
    signal_update(sim, 0, 0);
}

/* ---- ghosts ---------------------------------------------------------------------------------------- */
static s32 pt_ta(const RtSvcGhostPt *p) { return p->arr >= 0 ? p->arr : p->dep; }
static s32 pt_td(const RtSvcGhostPt *p) { return p->dep >= 0 ? p->dep : p->arr; }

/* scheduled front position at fine time t60 (steps since midnight). 0 = not started yet; *ended = past the
   last point (the ghost leaves once it gets there). */
static int ghost_sched(const RtSvcGhost *G, s32 t60, s32 *s_out, int *ended)
{
    u32 i;
    *ended = 0;
    if (G->n_pt == 0) { *ended = 1; return 0; }
    if (t60 < pt_ta(&G->pt[0]) * RT_STEPS_PER_S) return 0;
    for (i = 0; i < G->n_pt; i++) {
        s32 ta = pt_ta(&G->pt[i]) * RT_STEPS_PER_S, td = pt_td(&G->pt[i]) * RT_STEPS_PER_S;
        if (t60 > td) continue;
        if (t60 >= ta || i == 0) { *s_out = G->pt[i].s; return 1; }
        {   /* running from point i-1 to point i: linear in time (rt_math.h: one float op per statement) */
            s32 t0 = pt_td(&G->pt[i - 1]) * RT_STEPS_PER_S, num = t60 - t0, den = ta - t0;
            s32 ds_cm = (G->pt[i].s - G->pt[i - 1].s) / 10, o;
            float fnum, fden, frac, fds, off;
            if (den <= 0) { *s_out = G->pt[i].s; return 1; }
            fnum = (float)num;
            fden = (float)den;
            frac = fnum / fden;
            fds = (float)ds_cm;
            off = fds * frac;
            o = (s32)off;
            *s_out = G->pt[i - 1].s + o * 10;
            return 1;
        }
    }
    *s_out = G->pt[G->n_pt - 1].s;
    *ended = 1;
    return 1;
}

/* the block (index) whose span contains x, -1 before the first signal */
static s32 block_at(const RtSignalState *g, s32 x)
{
    s32 k = first_block_after(g, x);
    return k - 1;
}

static int ghost_can_enter(const RtSim *sim, int gi, s32 front)
{
    const RtSignalState *g = &sim->sig;
    s32 len = g->ghost[gi].len, rear = front - len, k0, k1, k;
    if (span_occupied(sim, rear - GHOST_HEADWAY_MM, front + GHOST_HEADWAY_MM, gi)) return 0;
    k0 = block_at(g, rear);
    k1 = block_at(g, front);
    if (k0 < 0) k0 = 0;
    for (k = k0; k <= k1 && k < (s32)g->n_block; k++) {
        if (k < 0) continue;
        if (g->blk[k].aspect != RT_ASPECT_SEIS) return 0;               /* route locked for our train */
        if (span_occupied(sim, g->blk[k].s, g->blk[k].end_s, gi)) return 0;
    }
    return 1;
}

static void ghosts_step(RtSim *sim, s32 t60, int placing)
{
    RtSignalState *g = &sim->sig;
    const RtService *svc = g->svc;
    u32 i, j;
    for (i = 0; i < g->n_ghost; i++) {
        RtGhostState *G = &g->ghost[i];
        const RtSvcGhost *D = &svc->ghost[i];
        s32 sched = 0, lim, k;
        int ended = 0, have;
        if (G->state == 2) continue;
        have = ghost_sched(D, t60, &sched, &ended);
        if (!have) continue;
        if (G->state == 0) {
            s32 at = D->pt[0].s;
            if (ended) { G->state = 2; continue; }       /* whole run before our time window: never seen */
            /* at the service start a running ghost is placed where its schedule says (if free); later ghosts
               enter at their first point only, when that is free */
            if (placing && sched > at && ghost_can_enter(sim, (int)i, sched)) at = sched;
            else if (!ghost_can_enter(sim, (int)i, at)) continue;
            G->front = at;
            G->state = 1;
            rt_evq_push(&sim->evq, RT_EV_GHOST_ENTER, (s32)i);
        }
        /* limits: headway behind every train ahead, and a signal whose block is occupied */
        lim = sched;
        {
            s32 f = sim->train.s_front, r = f - sim->train.len_mm, h;
            if (f > G->front) { h = r - GHOST_HEADWAY_MM; if (h < lim) lim = h; }
            for (j = 0; j < g->n_ghost; j++) {
                const RtGhostState *O = &g->ghost[j];
                if (j == i || O->state != 1) continue;
                if (O->front > G->front || (O->front == G->front && j < i)) {
                    h = O->front - O->len - GHOST_HEADWAY_MM;
                    if (h < lim) lim = h;
                }
            }
        }
        k = first_block_after(g, G->front);
        if (k < (s32)g->n_block && span_occupied(sim, g->blk[k].s, g->blk[k].end_s, (int)i)) {
            s32 h = g->blk[k].s - GHOST_SIG_STOP_MM;
            if (h < lim) lim = h;
        }
        if (lim > G->front) {
            s32 d = lim - G->front;
            if (d > GHOST_MAX_STEP_MM) d = GHOST_MAX_STEP_MM;
            G->front += d;
        }
        if (ended && G->front >= D->pt[D->n_pt - 1].s) {
            G->state = 2;
            rt_evq_push(&sim->evq, RT_EV_GHOST_LEAVE, (s32)i);
        }
    }
}

/* ---- aspects --------------------------------------------------------------------------------------- */
/* t60 = fine clock in steps (clock_s * 60 + sub) */
static void eval_aspects(RtSim *sim, s32 t60)
{
    RtSignalState *g = &sim->sig;
    s32 front = sim->train.s_front, k, win;
    int next_main = RT_ASPECT_SEIS;           /* beyond the last signal: end of the route = Odota seis */
    /* T19 route window: never a route-not-set Seis where the JKV (either mode) or the driver can know it */
    win = rt_jkv_horizon_mm(sim);
    win = win + SIG_ROUTE_JKV_MARGIN;
    if (win < SIG_ROUTE_SET_MM) win = SIG_ROUTE_SET_MM;
    if (win > SIG_ROUTE_MAX_MM) win = SIG_ROUTE_MAX_MM;
    for (k = (s32)g->n_block - 1; k >= 0; k--) {
        RtSigBlock *b = &g->blk[k];
        int in_window, occupied, hold = 0, clearable, want;
        in_window = k >= g->next_k && (k < g->next_k + SIG_ROUTE_MIN_BLOCKS || b->s - front <= win);
        occupied = span_occupied(sim, b->s, b->end_s, -2);
        if (b->exit_stop >= 0 && g->dep_state[b->exit_stop] == 0) {
            const RtSvcStop *st = &g->svc->stop[b->exit_stop];
            hold = 1;
            /* departure handshake: the exit signal is the first one ahead and T4 says ready (depart_request);
               the dispatcher delay runs from the ready signal; the signal clears when the delay is over and the
               clock is no more than SIG_DEP_PRECLEAR_S before the departure time. A train ready in time thus has
               a proceed aspect at the departure time (moving off before it is still early: T4 scores that); one
               ready later gets it the usual delay after its ready signal. */
            if (k == g->next_k && in_window && !occupied && sig_depart_request(sim)) {
                if (g->dep_timer[b->exit_stop] < SIG_DELAY_STEPS) g->dep_timer[b->exit_stop]++;
                if (g->dep_timer[b->exit_stop] >= SIG_DELAY_STEPS &&
                    t60 + SIG_DEP_PRECLEAR_S * RT_STEPS_PER_S >= st->dep * RT_STEPS_PER_S) {
                    g->dep_state[b->exit_stop] = 1;
                    b->timer = SIG_DELAY_STEPS;
                    hold = 0;
                    rt_evq_push(&sim->evq, RT_EV_DEPARTURE_CLEARED, b->exit_stop);
                }
            } else g->dep_timer[b->exit_stop] = 0;
        }
        clearable = in_window && !occupied && !hold;
        if (clearable) { if (b->timer < SIG_DELAY_STEPS) b->timer++; }
        else b->timer = 0;
        if (!in_window) b->why = RT_SW_NOROUTE;
        else if (occupied) b->why = RT_SW_OCCUPIED;
        else if (hold) b->why = RT_SW_DEPARTURE;
        else if (b->timer < SIG_DELAY_STEPS) b->why = RT_SW_DELAY;
        else b->why = RT_SW_PROCEED;
        want = b->why == RT_SW_PROCEED ? (b->sw_s >= 0 ? RT_ASPECT_AJA35 : RT_ASPECT_AJA) : RT_ASPECT_SEIS;
        b->aspect = (u8)cap_main(want, b->caps);
        b->lit = main_bit(b->aspect);
        if (b->aspect != RT_ASPECT_SEIS) b->lit = (u8)(b->lit | distant_bits(next_main, b->caps));
        next_main = b->aspect;
    }
}

/* ---- step ------------------------------------------------------------------------------------------ */
/* advance = 0: evaluation at init (the fine clock does not move); placing = 1: service start placement */
void rt_signal_step(RtSim *sim) { signal_update(sim, 1, 0); }

static void signal_update(RtSim *sim, int advance, int placing)
{
    RtSignalState *g = &sim->sig;
    s32 front = sim->train.s_front;
    u32 clock;
    s32 t60 = 0;
    g->spad = 0;
    /* 1. signals passed since the last step, judged by the aspect they showed (evaluated before the move) */
    if (front >= g->prev_front) {
        while (g->next_k < (s32)g->n_block && g->blk[g->next_k].s <= front) {
            RtSigBlock *b = &g->blk[g->next_k];
            if (b->aspect == RT_ASPECT_SEIS) {
                if (sim->jkv.permit) {
                    sim->jkv.permit = 0;
                    sim->jkv.seis50 = 1;
                    rt_evq_push(&sim->evq, RT_EV_SIG_PASSED_PERMITTED, b->obj);
                } else {
                    g->spad = 1;
                    rt_evq_push(&sim->evq, RT_EV_SPAD, b->obj);
                }
            } else {
                sim->jkv.seis50 = 0;                 /* a proceed aspect ends the 50 km/h after a permitted pass */
            }
            rt_evq_push(&sim->evq, RT_EV_SIG_PASSED, (s32)b->obj * 16 + b->aspect);
            if (b->exit_stop >= 0) g->dep_state[b->exit_stop] = 1;
            g->next_k++;
        }
    } else {
        g->next_k = first_block_after(g, front);    /* moving backwards: no events */
    }
    g->prev_front = front;

    /* 2. clock and ghosts */
    if (g->active) {
        clock = sig_clock_s(sim);
        if (clock != g->last_clock) { g->last_clock = clock; g->sub = 0; }
        else if (advance && g->sub < RT_STEPS_PER_S - 1) g->sub++;
        t60 = (s32)clock * RT_STEPS_PER_S + (s32)g->sub;
        ghosts_step(sim, t60, placing);
    }

    /* 3. aspects */
    eval_aspects(sim, t60);

    /* 4. next signal event */
    {
        s32 obj = g->next_k < (s32)g->n_block ? g->blk[g->next_k].obj : -1;
        s32 asp = g->next_k < (s32)g->n_block ? g->blk[g->next_k].aspect : RT_ASPECT_SEIS;
        if (obj != g->last_next_obj || asp != g->last_next_aspect) {
            if (g->last_next_obj != -2) rt_evq_push(&sim->evq, RT_EV_SIG_NEXT, obj * 16 + asp);
            g->last_next_obj = obj;
            g->last_next_aspect = asp;
        }
    }
}

void rt_signal_fill_state(RtSim *sim)
{
    const RtSignalState *g = &sim->sig;
    RtSimState *st = &sim->st;
    s32 front = sim->train.s_front, k = g->next_k;
    while (k < (s32)g->n_block && g->blk[k].s <= front) k++;
    if (k < (s32)g->n_block) {
        st->sig_next_obj = g->blk[k].obj;
        st->sig_next_dist_mm = g->blk[k].s - front;
        st->sig_next_aspect = g->blk[k].aspect;
    } else {
        st->sig_next_obj = -1;
        st->sig_next_dist_mm = 0;
        st->sig_next_aspect = RT_ASPECT_SEIS;
    }
}

u32 rt_signal_hash(const RtSim *sim, u32 h)
{
    const RtSignalState *g = &sim->sig;
    u32 i, x = 0;
    for (i = 0; i < g->n_ghost; i++) if (g->ghost[i].state == 1) x += (u32)g->ghost[i].front;
    if (g->next_k < (s32)g->n_block) x ^= (u32)g->blk[g->next_k].lit << 24;
    for (i = 0; i < 4; i++) { h ^= (x >> (i * 8)) & 0xFFu; h *= 16777619u; }
    return h;
}

/* ---- host API -------------------------------------------------------------------------------------- */
int sim_signal_aspect(const RtSim *sim, u32 obj)
{
    const RtSignalState *g = &sim->sig;
    s32 r;
    if (obj >= g->n_obj) return 0;
    r = g->objref[obj];
    switch (g->objkind[obj]) {
    case RT_SK_BLOCK: return r >= 0 ? g->blk[r].lit : 0;
    case RT_SK_DISTANT: {
        u8 caps = sim->path->obj[obj].aspects;
        if (!(caps & 0x70)) caps = RT_ASP_ODOTA_SEIS | RT_ASP_ODOTA_AJA;
        if (r < 0) return RT_ASP_ODOTA_SEIS;
        return distant_bits(g->blk[r].aspect, caps);
    }
    case RT_SK_OTHER_MAIN: return RT_ASP_SEIS;
    case RT_SK_OTHER_DIST: return RT_ASP_ODOTA_SEIS;
    default: return 0;
    }
}

int sim_signal_main(const RtSim *sim, u32 obj)
{
    const RtSignalState *g = &sim->sig;
    s32 r;
    if (obj >= g->n_obj || g->objkind[obj] != RT_SK_BLOCK) return RT_ASPECT_SEIS;
    r = g->objref[obj];
    return r >= 0 ? g->blk[r].aspect : RT_ASPECT_SEIS;
}

int sim_signal_why(const RtSim *sim, u32 obj)
{
    const RtSignalState *g = &sim->sig;
    s32 r;
    if (obj >= g->n_obj || g->objkind[obj] != RT_SK_BLOCK) return -1;
    r = g->objref[obj];
    return r >= 0 ? g->blk[r].why : -1;
}

/* lamp colour table: Seis = red; Aja = green; Aja 35 = green + yellow; Odota seis = yellow [?];
   Odota aja 35 = green + yellow (diagonal on a distant) [S2]; Odota aja = green [S2]. Dark (0) = nothing lit. */
int rt_signal_lamps(int lit)
{
    int l = 0;
    if (lit & RT_ASP_SEIS) l |= RT_LAMP_RED;
    if (lit & RT_ASP_AJA) l |= RT_LAMP_GREEN;
    if (lit & RT_ASP_AJA35) l |= RT_LAMP_GREEN | RT_LAMP_YELLOW;
    if (lit & RT_ASP_ODOTA_SEIS) l |= RT_LAMP_D_YELLOW;
    if (lit & RT_ASP_ODOTA_AJA35) l |= RT_LAMP_D_GREEN | RT_LAMP_D_YELLOW;
    if (lit & RT_ASP_ODOTA_AJA) l |= RT_LAMP_D_GREEN;
    return l;
}

int sim_ghost_count(const RtSim *sim) { return (int)sim->sig.n_ghost; }

int sim_ghost(const RtSim *sim, int i, s32 *front_mm, s32 *len_mm)
{
    const RtGhostState *G;
    if (i < 0 || i >= (int)sim->sig.n_ghost) return 0;
    G = &sim->sig.ghost[i];
    if (front_mm) *front_mm = G->front;
    if (len_mm) *len_mm = G->len;
    return G->state == 1;
}
