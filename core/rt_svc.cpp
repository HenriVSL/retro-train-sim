/* rt_svc.cpp - .svc service text parser (docs/FORMAT.md). Owner: T1.
   Line based: "keyword field field ...", '#' comments, LF or CRLF. Two passes: count, then fill. */
#include <string.h>
#include "rt_svc.h"
#include "rt_pathload.h"

#define SVC_MAX_TOK 256           /* T15: oncoming lines carry 3 tokens per point (was 16) */
#define SVC_LINE_MAX 2048         /* T15: was 512 */

typedef struct SvcLine {
    char buf[SVC_LINE_MAX];
    char *tok[SVC_MAX_TOK];
    int  ntok;
    int  overflow;                /* more tokens than SVC_MAX_TOK (the rest was dropped) */
} SvcLine;

/* Copy one line [p, end) into L and split into whitespace tokens. Returns the next line start. */
static const char *next_line(const char *p, const char *end, SvcLine *L, int *too_long)
{
    int n = 0, i;
    char *q;
    *too_long = 0;
    while (p < end && *p != '\n') {
        if (n < SVC_LINE_MAX - 1) L->buf[n++] = *p;
        else *too_long = 1;
        p++;
    }
    if (p < end) p++;                       /* skip '\n' */
    while (n > 0 && (L->buf[n - 1] == '\r' || L->buf[n - 1] == ' ' || L->buf[n - 1] == '\t')) n--;
    L->buf[n] = 0;
    for (i = 0; i < n; i++) if (L->buf[i] == '#') { L->buf[i] = 0; n = i; break; }
    L->ntok = 0;
    L->overflow = 0;
    q = L->buf;
    while (*q) {
        while (*q == ' ' || *q == '\t') q++;
        if (!*q) break;
        if (L->ntok >= SVC_MAX_TOK) { L->overflow = 1; break; }
        L->tok[L->ntok] = q;
        L->ntok++;
        while (*q && *q != ' ' && *q != '\t') q++;
        if (*q) { *q = 0; q++; }
    }
    return p;
}

/* rest-of-line text from token i: tokens were NUL-split, so rebuild by joining with single spaces. */
static void join_rest(SvcLine *L, int from, char *dst, int cap)
{
    int i, n = 0, k;
    dst[0] = 0;
    for (i = from; i < L->ntok; i++) {
        if (i > from && n < cap - 1) dst[n++] = ' ';
        for (k = 0; L->tok[i][k] && n < cap - 1; k++) dst[n++] = L->tok[i][k];
    }
    dst[n] = 0;
}

static void copy_str(char *dst, const char *src, int cap)
{
    int i = 0;
    if (src[0] == '-' && src[1] == 0) { dst[0] = 0; return; }
    while (src[i] && i < cap - 1) { dst[i] = src[i]; i++; }
    dst[i] = 0;
}

static int parse_int(const char *t, s32 *out)
{
    s32 v = 0;
    int neg = 0, nd = 0;
    if (*t == '-') { neg = 1; t++; }
    else if (*t == '+') t++;
    while (*t >= '0' && *t <= '9') {
        v = v * 10 + (*t - '0');
        t++; nd++;
        if (nd > 10) return 0;
    }
    if (*t || nd == 0) return 0;
    *out = neg ? -v : v;
    return 1;
}

/* "HH:MM:SS" (HH may exceed 23) -> seconds; "-" -> -1. */
static int parse_time(const char *t, s32 *out)
{
    s32 h = 0, m = 0, s = 0;
    int nd = 0;
    if (t[0] == '-' && t[1] == 0) { *out = -1; return 1; }
    while (*t >= '0' && *t <= '9') { h = h * 10 + (*t - '0'); t++; nd++; }
    if (nd == 0 || nd > 2 || *t != ':') return 0;
    t++;
    if (t[0] < '0' || t[0] > '5' || t[1] < '0' || t[1] > '9') return 0;
    m = (t[0] - '0') * 10 + (t[1] - '0');
    t += 2;
    if (*t != ':') return 0;
    t++;
    if (t[0] < '0' || t[0] > '5' || t[1] < '0' || t[1] > '9' || t[2]) return 0;
    s = (t[0] - '0') * 10 + (t[1] - '0');
    *out = h * 3600 + m * 60 + s;
    return 1;
}

static int is_kw(const SvcLine *L, const char *kw)
{
    return L->ntok > 0 && strcmp(L->tok[0], kw) == 0;
}

/* T15: "oncoming TRAIN KIND LEN_M MODELS | T S | T S ..." -> number of points, or -1 if malformed. */
static int onc_points(const SvcLine *L)
{
    int k, n;
    if (L->overflow || L->ntok < 5 + 6 || (L->ntok - 5) % 3 != 0) return -1;
    n = (L->ntok - 5) / 3;
    for (k = 0; k < n; k++)
        if (strcmp(L->tok[5 + 3 * k], "|") != 0) return -1;
    return n;
}

static int copy_models(char *dst, const char *src)
{
    int i = 0;
    while (src[i]) {
        if (i >= RT_SVC_MODELS_LEN - 1) return 0;
        dst[i] = src[i];
        i++;
    }
    dst[i] = 0;
    return i > 0;
}

int rt_svc_load(const char *text, u32 size, RtArena *a, RtService *out)
{
    static SvcLine L;               /* ~4 KB (T15): keep it off small stacks (DS) */
    const char *p, *end;
    u32 nstop = 0, nghost = 0, ngp = 0, istop = 0, ighost = 0, igp = 0, want_gp = 0;
    u32 nonc = 0, nopt = 0, npark = 0, ionc = 0, iopt = 0, ipark = 0;
    RtSvcGhostPt *gp = 0;
    RtSvcOncPt *opt = 0;
    int pass, too_long, first;
    s32 v;

    memset(out, 0, sizeof(*out));
    if (!text) return RT_LOAD_SIZE;
    end = text + size;

    for (pass = 0; pass < 2; pass++) {
        p = text;
        first = 1;
        istop = ighost = igp = 0;
        ionc = iopt = ipark = 0;
        want_gp = 0;
        while (p < end) {
            p = next_line(p, end, &L, &too_long);
            if (too_long) return RT_LOAD_SYNTAX;
            if (L.ntok == 0) continue;
            if (first) {
                first = 0;
                if (!is_kw(&L, "RATA-SVC") || L.ntok < 2) return RT_LOAD_BADMAGIC;
                if (!parse_int(L.tok[1], &v) || v != RT_SVC_VERSION) return RT_LOAD_VERSION;
                continue;
            }
            if (pass == 0) {
                if (is_kw(&L, "stop")) nstop++;
                else if (is_kw(&L, "ghost")) nghost++;
                else if (is_kw(&L, "gp")) ngp++;
                else if (is_kw(&L, "oncoming")) {
                    int np = onc_points(&L);
                    if (np < 0) return RT_LOAD_SYNTAX;
                    nonc++;
                    nopt += (u32)np;
                } else if (is_kw(&L, "parked")) npark++;
                continue;
            }
            /* pass 1: fill */
            if (want_gp && !is_kw(&L, "gp")) return RT_LOAD_SYNTAX;
            if (is_kw(&L, "id") && L.ntok >= 2) copy_str(out->id, L.tok[1], sizeof(out->id));
            else if (is_kw(&L, "train") && L.ntok >= 2) copy_str(out->train, L.tok[1], sizeof(out->train));
            else if (is_kw(&L, "date") && L.ntok >= 2) copy_str(out->date, L.tok[1], sizeof(out->date));
            else if (is_kw(&L, "kind") && L.ntok >= 2) copy_str(out->kind, L.tok[1], sizeof(out->kind));
            else if (is_kw(&L, "consist") && L.ntok >= 2) copy_str(out->consist, L.tok[1], sizeof(out->consist));
            else if (is_kw(&L, "lead") && L.ntok >= 2) copy_str(out->lead, L.tok[1], sizeof(out->lead));
            else if (is_kw(&L, "path") && L.ntok >= 2) copy_str(out->path, L.tok[1], sizeof(out->path));
            else if (is_kw(&L, "line") && L.ntok >= 2) copy_str(out->line, L.tok[1], sizeof(out->line));
            else if (is_kw(&L, "composition")) join_rest(&L, 1, out->composition, sizeof(out->composition));
            else if (is_kw(&L, "length_m") && L.ntok >= 2) {
                if (!parse_int(L.tok[1], &out->len_m)) return RT_LOAD_SYNTAX;
            } else if (is_kw(&L, "start") && L.ntok >= 3) {
                if (!parse_int(L.tok[1], &out->start_s) || !parse_time(L.tok[2], &out->start_time)) return RT_LOAD_SYNTAX;
            } else if (is_kw(&L, "end") && L.ntok >= 2) {
                if (!parse_int(L.tok[1], &out->end_s)) return RT_LOAD_SYNTAX;
            } else if (is_kw(&L, "stop")) {
                /* stop CODE s_ref s_stop plat_s0 plat_s1 SIDE TRACK ARR DEP KIND NAME... */
                RtSvcStop *st;
                char c;
                if (L.ntok < 12 || istop >= nstop) return RT_LOAD_SYNTAX;
                st = &out->stop[istop++];
                copy_str(st->code, L.tok[1], sizeof(st->code));
                if (!parse_int(L.tok[2], &st->s_ref) || !parse_int(L.tok[3], &st->s_stop) ||
                    !parse_int(L.tok[4], &st->plat_s0) || !parse_int(L.tok[5], &st->plat_s1)) return RT_LOAD_SYNTAX;
                c = L.tok[6][0];
                st->side = (u8)(c == 'L' ? RT_SIDE_LEFT : c == 'R' ? RT_SIDE_RIGHT : c == 'B' ? RT_SIDE_BOTH : RT_SIDE_NONE);
                copy_str(st->track, L.tok[7], sizeof(st->track));
                if (!parse_time(L.tok[8], &st->arr) || !parse_time(L.tok[9], &st->dep)) return RT_LOAD_SYNTAX;
                c = L.tok[10][0];
                st->kind = (u8)(c == 'C' ? RT_STOP_COMMERCIAL : c == 'T' ? RT_STOP_TECHNICAL : RT_STOP_PASS);
                join_rest(&L, 11, st->name, sizeof(st->name));
            } else if (is_kw(&L, "ghost")) {
                /* ghost TRAIN KIND LEN_M ENTER_S EXIT_S NPT, followed by NPT "gp" lines */
                RtSvcGhost *g;
                s32 npt;
                if (L.ntok < 7 || ighost >= nghost) return RT_LOAD_SYNTAX;
                g = &out->ghost[ighost++];
                copy_str(g->train, L.tok[1], sizeof(g->train));
                copy_str(g->kind, L.tok[2], sizeof(g->kind));
                if (!parse_int(L.tok[3], &g->len_m) || !parse_int(L.tok[4], &g->enter_s) ||
                    !parse_int(L.tok[5], &g->exit_s) || !parse_int(L.tok[6], &npt)) return RT_LOAD_SYNTAX;
                if (npt < 0 || (u32)npt > ngp - igp) return RT_LOAD_SYNTAX;
                g->n_pt = (u32)npt;
                g->pt = npt ? gp + igp : 0;
                want_gp = (u32)npt;
            } else if (is_kw(&L, "gp")) {
                /* gp S ARR DEP STOPS */
                RtSvcGhostPt *q;
                if (L.ntok < 5 || !want_gp || igp >= ngp) return RT_LOAD_SYNTAX;
                q = &gp[igp++];
                if (!parse_int(L.tok[1], &q->s) || !parse_time(L.tok[2], &q->arr) || !parse_time(L.tok[3], &q->dep) ||
                    !parse_int(L.tok[4], &v)) return RT_LOAD_SYNTAX;
                q->stops = (u8)(v != 0);
                want_gp--;
            } else if (is_kw(&L, "oncoming")) {
                /* T15: oncoming TRAIN KIND LEN_M MODELS | HH:MM:SS S_MM | ... */
                RtSvcOncoming *o;
                int np = onc_points(&L), k;
                if (np < 2 || ionc >= nonc || iopt + (u32)np > nopt) return RT_LOAD_SYNTAX;
                o = &out->oncoming[ionc++];
                copy_str(o->train, L.tok[1], sizeof(o->train));
                copy_str(o->kind, L.tok[2], sizeof(o->kind));
                if (!parse_int(L.tok[3], &o->len_m) || !copy_models(o->models, L.tok[4])) return RT_LOAD_SYNTAX;
                o->pt = opt + iopt;
                o->n_pt = (u32)np;
                for (k = 0; k < np; k++) {
                    RtSvcOncPt *q = &o->pt[k];
                    if (!parse_time(L.tok[6 + 3 * k], &q->t) || q->t < 0 || !parse_int(L.tok[7 + 3 * k], &q->s))
                        return RT_LOAD_SYNTAX;
                    if (q->s < 0) return RT_LOAD_DATA;
                    if (k > 0 && (q->t <= o->pt[k - 1].t || q->s > o->pt[k - 1].s)) return RT_LOAD_DATA;
                }
                iopt += (u32)np;
            } else if (is_kw(&L, "parked")) {
                /* T15: parked MODELS S_FRONT_MM LATERAL_MM DIR */
                RtSvcParked *pk;
                if (L.ntok < 5 || ipark >= npark) return RT_LOAD_SYNTAX;
                pk = &out->parked[ipark++];
                if (!copy_models(pk->models, L.tok[1]) || !parse_int(L.tok[2], &pk->s_front) ||
                    !parse_int(L.tok[3], &pk->lateral_mm) || !parse_int(L.tok[4], &pk->dir)) return RT_LOAD_SYNTAX;
                if ((pk->dir != 1 && pk->dir != -1) || pk->s_front < 0) return RT_LOAD_DATA;
            }
            /* unknown keywords are ignored (forward compatible) */
        }
        if (first) return RT_LOAD_BADMAGIC;
        if (pass == 0) {
            if (nstop < 2) return RT_LOAD_DATA;
            out->stop = (RtSvcStop *)rt_alloc(a, nstop * (u32)sizeof(RtSvcStop));
            out->ghost = nghost ? (RtSvcGhost *)rt_alloc(a, nghost * (u32)sizeof(RtSvcGhost)) : 0;
            gp = ngp ? (RtSvcGhostPt *)rt_alloc(a, ngp * (u32)sizeof(RtSvcGhostPt)) : 0;
            out->oncoming = nonc ? (RtSvcOncoming *)rt_alloc(a, nonc * (u32)sizeof(RtSvcOncoming)) : 0;
            opt = nopt ? (RtSvcOncPt *)rt_alloc(a, nopt * (u32)sizeof(RtSvcOncPt)) : 0;
            out->parked = npark ? (RtSvcParked *)rt_alloc(a, npark * (u32)sizeof(RtSvcParked)) : 0;
            if (!out->stop || (nghost && !out->ghost) || (ngp && !gp) || (nonc && !out->oncoming) || (nopt && !opt) ||
                (npark && !out->parked)) { memset(out, 0, sizeof(*out)); return RT_LOAD_NOMEM; }
            memset(out->stop, 0, nstop * sizeof(RtSvcStop));
            if (nghost) memset(out->ghost, 0, nghost * sizeof(RtSvcGhost));
            if (nonc) memset(out->oncoming, 0, nonc * sizeof(RtSvcOncoming));
            if (npark) memset(out->parked, 0, npark * sizeof(RtSvcParked));
            out->n_stop = nstop;
            out->n_ghost = nghost;
            out->n_oncoming = nonc;
            out->n_parked = npark;
        }
    }
    if (want_gp || igp != ngp || istop != nstop || ighost != nghost || ionc != nonc || iopt != nopt || ipark != npark)
        return RT_LOAD_SYNTAX;
    if (!out->id[0] || !out->path[0]) return RT_LOAD_DATA;
    return RT_LOAD_OK;
}
