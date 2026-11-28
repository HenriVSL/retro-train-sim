/* rt_service.cpp - timetabled service: clock, stops, doors, dwell, departure request, delay (rt_service.h). Owner: T4.
   Positions are s32 mm, timers integer steps; the few floats follow the rt_math.h rules (one op per statement). */
#include "rt_sim_int.h"
#include "rt_math.h"
#include <string.h>

void rt_service_defaults(RtSvcConfig *c)
{
    c->dwell_min_s = 20;
    c->dwell_tech_s = 10;
    c->terminus_dwell_s = 20;
    c->door_open_s = 3;
    c->door_close_s = 5;
    c->conductor_s = 3;
    c->ready_early_s = 10;
    c->arrive_window_mm = 50000;
    c->plat_tol_mm = 2000;
    c->missed_margin_mm = 5000;
    c->clear_request_mm = 400000;
    c->arrive_short_mm = 80000;      /* T25 */
}

void rt_service_defaults_emu(RtSvcConfig *c)
{
    rt_service_defaults(c);
    c->door_open_s = 2;
    c->dwell_min_s = 12;
    c->door_close_s = 4;
    c->conductor_s = 0;
}

const RtServiceState *rt_service_state(const RtSim *sim) { return &sim->service; }

s32 rt_service_stop_s(const RtSim *sim, int k)
{
    const RtServiceState *s = &sim->service;
    if (!s->svc || k < 0 || k >= (int)s->svc->n_stop) return 0;
    if (k < RT_SVC_MAX_MARK) return s->mark_s[k];
    return s->svc->stop[k].s_stop;
}

/* T16: the formation mark (T-273..T-275) for n units on stop st's platform, or its s_stop */
static s32 formation_mark(const RtPath *p, const RtSvcStop *st, int units)
{
    u32 o;
    if (units <= 0 || st->kind != RT_STOP_COMMERCIAL || st->plat_s1 <= st->plat_s0) return st->s_stop;
    for (o = rt_path_first_obj(p, st->plat_s0); o < p->n_obj && p->obj[o].s <= st->plat_s1; o++) {
        const RtObject *ob = &p->obj[o];
        if (ob->type == RT_OBJ_STOP_MARK && (ob->flags & RT_OBJF_FORMATION) && ob->aux == units) return ob->s;
    }
    return st->s_stop;
}

/* next C/T stop index after i (n_stop if none) */
static s32 next_required(const RtService *svc, s32 i)
{
    s32 k;
    for (k = i + 1; k < (s32)svc->n_stop; k++)
        if (svc->stop[k].kind != RT_STOP_PASS) return k;
    return (s32)svc->n_stop;
}
static s32 next_pass(const RtService *svc, s32 i)
{
    s32 k;
    for (k = i + 1; k < (s32)svc->n_stop; k++)
        if (svc->stop[k].kind == RT_STOP_PASS) return k;
    return (s32)svc->n_stop;
}

/* seconds (float) from a scheduled time to now: + = late */
static float delay_from(const RtSim *sim, s32 sched)
{
    s32 d = (s32)sim->clock_s - sched;
    float f, g;
    f = (float)d;
    g = (float)sim->service.sub;
    g = g / 60.0f;
    f = f + g;
    return f;
}

static void set_doors(RtSim *sim, int st)
{
    RtServiceState *s = &sim->service;
    s->doors = (u8)st;
    s->door_steps = 0;
    sim_set_doors(sim, st != RT_DOORS_CLOSED);
}

void rt_service_init(RtSim *sim, const RtService *svc)
{
    RtServiceState *s = &sim->service;
    const RtTrain *t = &sim->train;
    int i, first = -1, last = -1;
    memset(s, 0, sizeof(*s));
    rt_service_defaults(&s->cfg);
    sim->depart_request = 0;
    sim->clock_s = 0;
    if (sim->vigil.cfg.interval_s <= 0) rt_vigil_init(&sim->vigil);   /* keep a host's tuning */
    if (!svc || svc->n_stop < 2) {
        sim_set_doors(sim, 0);
        rt_vigil_enable(sim, 0);
        rt_score_init(sim);
        return;
    }
    s->svc = svc;
    s->active = 1;
    s->n_units = rt_consist_units(&sim->consist);                 /* T16 */
    if (s->n_units > 0 && s->n_units == t->n) rt_service_defaults_emu(&s->cfg);
    for (i = 0; i < (int)svc->n_stop && i < RT_SVC_MAX_MARK; i++)
        s->mark_s[i] = s->n_units > 0 ? formation_mark(sim->path, &svc->stop[i], s->n_units) : svc->stop[i].s_stop;
    sim->clock_s = svc->start_time > 0 ? (u32)svc->start_time : 0u;
    /* passenger vehicles' extent behind the train front (locos have no passenger doors) */
    for (i = 0; i < t->n; i++) {
        if (t->veh[i].def->type == RT_VEH_COACH) {
            if (first < 0) first = i;
            last = i;
        }
    }
    if (first < 0) { first = 0; last = t->n - 1; }
    s->coach_front_off = t->veh[first].off_mm;
    s->coach_rear_off = t->veh[last].off_mm + t->veh[last].len_mm;
    s->vmax_kmh = sim->st.vmax_kmh;
    /* the train stands at the departure station, boarding done, doors closed and locked */
    s->cur = 0;
    s->tp = next_pass(svc, 0);
    s->phase = RT_SVP_READY;
    s->depart_ready = 1;
    s->left_idx = -1;
    sim->depart_request = 1;
    set_doors(sim, RT_DOORS_CLOSED);
    rt_vigil_enable(sim, 1);
    rt_score_init(sim);
    rt_service_post(sim);          /* state fields at t = 0 */
}

void rt_service_fail(RtSim *sim)
{
    RtServiceState *s = &sim->service;
    if (!s->active || s->phase == RT_SVP_DONE || s->phase == RT_SVP_FAILED) return;
    s->phase = RT_SVP_FAILED;
    s->result = RT_SVR_FAILED;
    rt_evq_push(&sim->evq, RT_EV_SVC_END, RT_SVR_FAILED);
}

/* coaches within stop k's platform (+ tolerance)? */
static int coaches_on_platform(const RtSim *sim, const RtSvcStop *st)
{
    const RtServiceState *s = &sim->service;
    s32 cf = sim->train.s_front - s->coach_front_off;
    s32 cr = sim->train.s_front - s->coach_rear_off;
    if (st->plat_s1 <= st->plat_s0) return 0;
    return cf <= st->plat_s1 + s->cfg.plat_tol_mm && cr >= st->plat_s0 - s->cfg.plat_tol_mm;
}

/* T25: placed for commercial stop st (mark mk): the front no more than arrive_short_mm short of the mark and the
   passenger part on the platform (a passenger part longer than the platform: its front coach on the platform) */
static int placed_ok(const RtSim *sim, const RtSvcStop *st, s32 mk)
{
    const RtServiceState *s = &sim->service;
    s32 front = sim->train.s_front, cf, plen, tol = s->cfg.plat_tol_mm;
    if (st->plat_s1 <= st->plat_s0 || front < mk - s->cfg.arrive_short_mm) return 0;
    if (coaches_on_platform(sim, st)) return 1;
    plen = s->coach_rear_off - s->coach_front_off;
    if (plen <= st->plat_s1 - st->plat_s0 + 2 * tol) return 0;
    cf = front - s->coach_front_off;
    return cf <= st->plat_s1 + tol && cf >= st->plat_s0;
}

int rt_service_misplaced(const RtSim *sim, s32 *drive_mm)
{
    const RtServiceState *s = &sim->service;
    const RtSvcStop *st;
    s32 front = sim->train.s_front, rear, mk, d, cf, cr, tol;
    if (drive_mm) *drive_mm = 0;
    if (!s->active || !s->svc || s->phase != RT_SVP_RUN || s->cur < 1 || s->cur >= (s32)s->svc->n_stop) return 0;
    st = &s->svc->stop[s->cur];
    tol = s->cfg.plat_tol_mm;
    if (st->kind != RT_STOP_COMMERCIAL || st->plat_s1 <= st->plat_s0) return 0;
    rear = front - sim->train.len_mm;
    if (front < st->plat_s0 - tol || rear > st->plat_s1 + tol) return 0;      /* not at this platform */
    mk = rt_service_stop_s(sim, s->cur);
    if (placed_ok(sim, st, mk)) return 0;
    d = mk - front;
    if (d > -1000 && d < 1000) {         /* at the mark but still not placed (data): the shortest move that fits */
        cf = front - s->coach_front_off;
        cr = front - s->coach_rear_off;
        if (cf > st->plat_s1 + tol) d = st->plat_s1 - cf;
        else if (cr < st->plat_s0 - tol) d = st->plat_s0 - cr;
    }
    if (drive_mm) *drive_mm = d;
    return 1;
}

/* the stop whose platform the coaches stand on (any stop row of the service, incl. passes), -1 = none */
static s32 platform_here(const RtSim *sim)
{
    const RtService *svc = sim->service.svc;
    s32 k;
    for (k = 0; k < (s32)svc->n_stop; k++)
        if (coaches_on_platform(sim, &svc->stop[k])) return k;
    return -1;
}

static void door_release(RtSim *sim, int side)
{
    RtServiceState *s = &sim->service;
    const RtService *svc = s->svc;
    const RtSvcStop *st;
    s32 here;
    int side_ok;
    if (s->doors != RT_DOORS_CLOSED) { rt_evq_push(&sim->evq, RT_EV_SVC_DOORS_REFUSED, RT_DREF_BUSY); return; }
    if (sim->train.v != 0.0f) { rt_evq_push(&sim->evq, RT_EV_SVC_DOORS_REFUSED, RT_DREF_MOVING); return; }
    /* T25: at the next stop's platform but not placed for the stop: refuse and say where to go (was: the doors
       opened with a "released before stopping at the stop mark" penalty and the stop could never be made) */
    if (rt_service_misplaced(sim, &s->place_mm)) {
        rt_evq_push(&sim->evq, RT_EV_SVC_DOORS_REFUSED, RT_DREF_PLACE);
        return;
    }
    here = platform_here(sim);
    s->door_ok = 0;
    if (here < 0) {
        rt_score_add(sim, RT_PEN_DOORS_NO_PLATFORM, 0, 0, s->cur);
    } else {
        st = &svc->stop[here];
        side_ok = st->side == side || st->side == RT_SIDE_BOTH;
        if (!side_ok) rt_score_add(sim, RT_PEN_DOORS_WRONG_SIDE, side, st->side, here);
        else if (here != s->cur || svc->stop[here].kind != RT_STOP_COMMERCIAL ||
                 (s->phase != RT_SVP_STOPPED && s->phase != RT_SVP_DWELL && s->phase != RT_SVP_READY))
            rt_score_add(sim, RT_PEN_DOORS_NOT_STOP, 0, 0, here);
        else s->door_ok = 1;
    }
    s->door_side = (u8)side;
    set_doors(sim, RT_DOORS_RELEASED);
    rt_evq_push(&sim->evq, RT_EV_SVC_DOORS_RELEASED, side);
    if (s->door_ok && s->phase == RT_SVP_STOPPED) {
        /* the scheduled stop is made: score it, start the dwell */
        s->phase = RT_SVP_DWELL;
        s->dwell_steps = 0;
        rt_evq_push(&sim->evq, RT_EV_SVC_STOP_MADE, s->cur);
        rt_score_on_stop(sim, s->cur, s->arr_err_mm, s->arr_clock, (s32)s->arr_sub);
    } else if (s->door_ok && s->phase == RT_SVP_READY) {
        /* re-opened after the ready signal: the conductor has to close them again */
        s->phase = RT_SVP_DWELL;
        s->depart_ready = 0;
        sim->depart_request = 0;
    }
}

static int dwell_done(const RtSim *sim)
{
    const RtServiceState *s = &sim->service;
    const RtSvcStop *st = &s->svc->stop[s->cur];
    u32 need = (u32)s->cfg.dwell_min_s * RT_STEPS_PER_S;
    s32 lead = 0;
    if (st->kind == RT_STOP_TECHNICAL) need = (u32)s->cfg.dwell_tech_s * RT_STEPS_PER_S;
    if (s->dwell_steps < need) return 0;
    /* the conductor starts closing early enough for the ready signal ready_early_s before the departure time */
    lead = s->cfg.ready_early_s;
    if (st->kind == RT_STOP_COMMERCIAL) lead = lead + s->cfg.door_close_s + s->cfg.conductor_s;
    if (st->dep >= 0 && (s32)sim->clock_s + lead < st->dep) return 0;
    return 1;
}

void rt_service_step(RtSim *sim)
{
    RtServiceState *s = &sim->service;
    u8 cd;
    int last;

    sim->ev_mark = sim->evq.head;
    cd = sim->ctl.doors;                 /* T19: a door command acts in one step (sim_step consumes it) */
    if (!s->active) return;
    /* clock */
    s->sub++;
    if (s->sub >= RT_STEPS_PER_S) { s->sub = 0; sim->clock_s++; }
    if (s->phase == RT_SVP_DONE || s->phase == RT_SVP_FAILED) return;
    last = s->cur >= (s32)s->svc->n_stop - 1;

    /* door commands (T19: one-step commands, RtDoorCmd; was level changes) */
    if (cd != RT_DOORCMD_NONE) {
        if (cd == RT_DOORCMD_LEFT || cd == RT_DOORCMD_RIGHT)
            door_release(sim, cd == RT_DOORCMD_RIGHT ? RT_SIDE_RIGHT : RT_SIDE_LEFT);
        else if (cd == RT_DOORCMD_CLOSE && (s->doors == RT_DOORS_RELEASED || s->doors == RT_DOORS_OPEN)) {
            if (s->door_ok && s->phase == RT_SVP_DWELL && !dwell_done(sim)) {
                const RtSvcStop *st = &s->svc->stop[s->cur];
                s32 early = st->dep >= 0 ? st->dep - (s32)sim->clock_s : 0;
                s32 need = s->cfg.dwell_min_s - (s32)(s->dwell_steps / RT_STEPS_PER_S);
                if (need > early) early = need;
                rt_score_add(sim, RT_PEN_DOORS_EARLY, early, 0, s->cur);
            }
            set_doors(sim, RT_DOORS_CLOSING);
            rt_evq_push(&sim->evq, RT_EV_SVC_DOORS_CLOSING, 1);
        }
    }

    /* door state machine */
    s->door_steps++;
    if (s->doors == RT_DOORS_RELEASED && s->door_steps >= (u32)s->cfg.door_open_s * RT_STEPS_PER_S) {
        s->doors = RT_DOORS_OPEN;
        s->door_steps = 0;
        rt_evq_push(&sim->evq, RT_EV_SVC_DOORS_OPEN, s->door_side);
    }
    if (s->phase == RT_SVP_DWELL) {
        const RtSvcStop *st = &s->svc->stop[s->cur];
        if (st->kind == RT_STOP_TECHNICAL || s->doors == RT_DOORS_OPEN) s->dwell_steps++;
        if (last) {
            if (s->doors == RT_DOORS_OPEN && s->dwell_steps >= (u32)s->cfg.terminus_dwell_s * RT_STEPS_PER_S) {
                s->phase = RT_SVP_DONE;
                s->result = RT_SVR_COMPLETE;
                rt_evq_push(&sim->evq, RT_EV_SVC_END, RT_SVR_COMPLETE);
            }
        } else if (st->kind == RT_STOP_TECHNICAL) {
            if (dwell_done(sim)) {
                s->phase = RT_SVP_READY;
                s->depart_ready = 1;
                sim->depart_request = 1;
                rt_evq_push(&sim->evq, RT_EV_SVC_DEPART_READY, s->cur);
            }
        } else if (s->doors == RT_DOORS_OPEN && dwell_done(sim)) {
            set_doors(sim, RT_DOORS_CLOSING);                  /* conductor closes: chime */
            rt_evq_push(&sim->evq, RT_EV_SVC_DOORS_CLOSING, 0);
        } else if (s->doors == RT_DOORS_CLOSED && s->door_steps >= (u32)s->cfg.conductor_s * RT_STEPS_PER_S) {
            s->phase = RT_SVP_READY;                           /* conductor's ready signal */
            s->depart_ready = 1;
            sim->depart_request = 1;
            rt_evq_push(&sim->evq, RT_EV_SVC_DEPART_READY, s->cur);
        }
    }
    if (s->doors == RT_DOORS_CLOSING && s->door_steps >= (u32)s->cfg.door_close_s * RT_STEPS_PER_S) {
        set_doors(sim, RT_DOORS_CLOSED);
        s->door_side = 0;
        rt_evq_push(&sim->evq, RT_EV_SVC_DOORS_CLOSED, 0);
    }
}

void rt_service_post(RtSim *sim)
{
    RtServiceState *s = &sim->service;
    const RtService *svc = s->svc;
    RtSimState *out = &sim->st;
    const RtSvcStop *st;
    s32 front = sim->train.s_front, cf;
    int n, moving = sim->train.v != 0.0f;

    out->clock_s = sim->clock_s;
    if (!s->active) {
        out->svc_active = 0;
        out->svc_phase = RT_SVP_OFF;
        out->next_stop_idx = -1;
        out->next_stop_dist_mm = 0;
        return;
    }
    n = (int)svc->n_stop;
    cf = front - s->coach_front_off;

    /* timing points passed */
    while (s->tp < n && front >= svc->stop[s->tp].s_ref) {
        st = &svc->stop[s->tp];
        if (st->dep >= 0) s->delay_s = delay_from(sim, st->dep);
        rt_evq_push(&sim->evq, RT_EV_SVC_PASSED, s->tp);
        rt_score_on_pass(sim, s->tp, s->delay_s);
        s->tp = next_pass(svc, s->tp);
    }

    /* depart_request stays set until the train has left the platform it departed from */
    if (s->req_clear_pending && s->left_idx >= 0) {
        st = &svc->stop[s->left_idx];
        if ((st->plat_s1 > st->plat_s0 && front - sim->train.len_mm > st->plat_s1) ||
            front > rt_service_stop_s(sim, s->left_idx) + s->cfg.clear_request_mm) {
            s->req_clear_pending = 0;
            if (s->phase == RT_SVP_RUN) sim->depart_request = 0;
        }
    }

    if (s->cur < n && s->phase != RT_SVP_DONE && s->phase != RT_SVP_FAILED) {
        s32 mk;
        st = &svc->stop[s->cur];
        mk = rt_service_stop_s(sim, s->cur);
        switch (s->phase) {
        case RT_SVP_RUN:
            if (!moving && (st->kind == RT_STOP_TECHNICAL ?
                            front >= mk - s->cfg.arrive_window_mm && front <= mk + s->cfg.arrive_window_mm :
                            placed_ok(sim, st, mk))) {           /* T25: C stops up to arrive_short_mm short */
                s->phase = RT_SVP_STOPPED;
                s->arr_clock = (s32)sim->clock_s;
                s->arr_sub = s->sub;
                s->arr_err_mm = front - mk;
                if (st->arr >= 0) s->delay_s = delay_from(sim, st->arr);
                rt_evq_push(&sim->evq, RT_EV_SVC_ARRIVED, s->cur);
                if (st->kind == RT_STOP_TECHNICAL) {
                    s->phase = RT_SVP_DWELL;
                    s->dwell_steps = 0;
                    rt_evq_push(&sim->evq, RT_EV_SVC_STOP_MADE, s->cur);
                    rt_score_on_stop(sim, s->cur, s->arr_err_mm, s->arr_clock, (s32)s->arr_sub);
                }
            } else if ((st->kind == RT_STOP_COMMERCIAL && st->plat_s1 > st->plat_s0 &&
                        cf > st->plat_s1 + s->cfg.missed_margin_mm) ||
                       ((st->kind == RT_STOP_TECHNICAL || st->plat_s1 <= st->plat_s0) &&
                        front > mk + s->cfg.arrive_window_mm)) {
                rt_evq_push(&sim->evq, RT_EV_SVC_MISSED, s->cur);
                rt_score_add(sim, RT_PEN_MISSED_STOP, 0, 0, s->cur);
                if (s->cur >= n - 1) rt_service_fail(sim);
                else s->cur = next_required(svc, s->cur);
            }
            break;
        case RT_SVP_STOPPED:
            if (moving) {
                s32 short_mm = -s->arr_err_mm;
                rt_evq_push(&sim->evq, RT_EV_SVC_RESTOP, s->cur);
                if (short_mm < sim->score.cfg.restop_free_mm)
                    rt_score_add(sim, RT_PEN_RESTOP, s->arr_err_mm / 10, 0, s->cur);
                s->phase = RT_SVP_RUN;
            }
            break;
        case RT_SVP_DWELL:
        case RT_SVP_READY:
            if (moving) {
                /* moving off: the stop is over (early: rt_score applies the T13 grace, depart_early_grace_s) */
                if (st->dep >= 0 && (s32)sim->clock_s < st->dep)
                    rt_score_add(sim, RT_PEN_DEPART_EARLY, st->dep - (s32)sim->clock_s, 0, s->cur);
                if (st->dep >= 0) s->delay_s = delay_from(sim, st->dep);
                rt_evq_push(&sim->evq, RT_EV_SVC_DEPARTED, s->cur);
                rt_score_on_depart(sim, s->cur);
                s->left_idx = s->cur;
                s->req_clear_pending = 1;
                s->depart_ready = 0;
                s->phase = RT_SVP_RUN;
                s->restopped = 0;
                s->cur = next_required(svc, s->cur);
                if (s->cur >= n) { s->phase = RT_SVP_DONE; s->result = RT_SVR_COMPLETE; }
            }
            break;
        default:
            break;
        }
    }
    /* a commercial stop left without opening the doors (stopped, then drove on) = RESTOP + MISSED above */

    st = s->cur < n ? &svc->stop[s->cur] : &svc->stop[n - 1];
    out->svc_active = 1;
    out->svc_phase = s->phase;
    out->svc_result = s->result;
    out->at_platform = (u8)coaches_on_platform(sim, st);
    out->doors = s->doors;
    out->door_side = s->door_side;
    out->depart_ready = s->depart_ready;
    out->next_stop_idx = s->cur < n ? s->cur : -1;
    out->next_stop_dist_mm = rt_service_stop_s(sim, s->cur < n ? s->cur : n - 1) - front;
    out->next_stop_side = st->side;
    out->next_stop_kind = st->kind;
    out->delay_s = s->delay_s;
    /* T19: standing at / departing from a stop until the platform is left (depart_request's clear rule) */
    out->at_stop = 0;
    out->at_stop_idx = 0;
    if (s->phase == RT_SVP_DWELL || s->phase == RT_SVP_READY) {
        out->at_stop = 1;
        out->at_stop_idx = (u8)s->cur;
    } else if (s->phase == RT_SVP_RUN && s->req_clear_pending && s->left_idx >= 0) {
        out->at_stop = 1;
        out->at_stop_idx = (u8)s->left_idx;
    }
}

/* ================================ composition -> consist (host helpers) ================================ */
static void lower_copy(char *dst, const char *b, int n, int size)
{
    int i;
    if (n > size - 1) n = size - 1;
    for (i = 0; i < n; i++) {
        char c = b[i];
        if (c >= 'A' && c <= 'Z') c = (char)(c + 32);
        dst[i] = c;
    }
    dst[n] = 0;
}

static int is_space(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

int rt_composition_parse(const char *comp, const char *lead, char names[][RT_NAME_LEN], int max, float *vmax_kmh)
{
    char locos[RT_MAX_VEH][RT_NAME_LEN], wag[RT_MAX_VEH][RT_NAME_LEN], lead_l[RT_NAME_LEN];
    int nl = 0, nw = 0, side = 0, n = 0, i, rev = 0, lead_wagon = 0;
    const char *p = comp, *q;
    if (vmax_kmh) *vmax_kmh = 0.0f;
    if (!comp) return 0;
    while (*p && *p != '(') {
        while (is_space(*p)) p++;
        if (!*p || *p == '(') break;
        if (*p == '+') { side = 1; p++; continue; }
        q = p;
        while (*q && !is_space(*q) && *q != '+' && *q != '(') q++;
        if (side == 0 && nl < RT_MAX_VEH) lower_copy(locos[nl++], p, (int)(q - p), RT_NAME_LEN);
        else if (side == 1 && nw < RT_MAX_VEH) lower_copy(wag[nw++], p, (int)(q - p), RT_NAME_LEN);
        p = q;
    }
    /* "(5 coaches, max 160 km/h)" */
    if (*p == '(' && vmax_kmh) {
        const char *m = p;
        while (*m && *m != ')') {
            if (m[0] == 'm' && m[1] == 'a' && m[2] == 'x' && m[3] == ' ') {
                float f = 0.0f;
                if (rt_parse_float(m + 4, &f)) *vmax_kmh = f;
                break;
            }
            m++;
        }
    }
    lower_copy(lead_l, lead ? lead : "", lead ? (int)strlen(lead) : 0, RT_NAME_LEN);
    if (lead_l[0] && nw > 0) {
        if (strcmp(lead_l, wag[0]) == 0) lead_wagon = 1;
        else if (strcmp(lead_l, wag[nw - 1]) == 0) { lead_wagon = 1; rev = 1; }
    }
    if (!lead_wagon) {
        for (i = 0; i < nl && n < max; i++) strcpy(names[n++], locos[i]);
        for (i = 0; i < nw && n < max; i++) strcpy(names[n++], wag[i]);
    } else {
        for (i = 0; i < nw && n < max; i++) strcpy(names[n++], wag[rev ? nw - 1 - i : i]);
        for (i = 0; i < nl && n < max; i++) strcpy(names[n++], locos[i]);
    }
    return n;
}

const char *rt_stock_fallback(const char *name)
{
    if ((name[0] == 's' || name[0] == 'S') && (name[1] == 'r' || name[1] == 'R')) return "sr2";
    return "ed";
}

void rt_consist_cap_vmax(RtConsistDef *c, float vmax_kmh)
{
    int i;
    if (vmax_kmh <= 0.0f) return;
    for (i = 0; i < c->n; i++)
        if (c->veh[i].te_start_kn <= 0.0f && c->veh[i].vmax_kmh > vmax_kmh) c->veh[i].vmax_kmh = vmax_kmh;
}
