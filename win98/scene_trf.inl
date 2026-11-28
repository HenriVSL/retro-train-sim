/* scene_trf.inl - T14: traffic (oncoming + parked trains), our own train seen from outside, the outside cameras.
   Included by scene.cpp after scene_mdl.inl / scene_trk.inl (one translation unit: batches, frame state, consists).
   - Traffic contract (docs/TASKS.md M3, T15 produces): the .svc lines
       oncoming <train> <kind> <length_m> <models> | <HH:MM:SS> <s_mm> | <HH:MM:SS> <s_mm> ...
       parked <models> <s_front_mm> <lateral_mm> <dir>
     parsed by rt_svc into RtService.oncoming / .parked. <models> = A3 mesh names joined by '+', a unit name (sm5,
     sm4, sm3) or a token with a count suffix (sm5x2, wagon_boxx10); '-' = build from kind + length like the ghosts.
   - Oncoming trains run on lane 0: the .rrp v3 LANE samples (lateral + height of the opposite-direction main track
     relative to our path, RT_PATH_VERSION >= 3); without them a lane is derived from the VTRK main tracks 3..8 m to
     the left (test data only). Their front moves toward decreasing s: s(t) interpolated in the timetable pairs by
     the sim clock; vehicles face -s (draw_consist dir -1); head / tail lamps; beyond ghostBoxDist boxes.
   - Parked consists stand still at s_front with a lateral offset, snapped onto the nearest neighbouring track.
   - Passing sound: snd_passing(level, relative km/h) while an oncoming train is beside our cab.
   - Cameras: cab (scene.cpp), chase (behind / above the front vehicle, looking ahead), side (beside the lead vehicle),
     trackside (standing beside the track ahead, follows the train front, jumps ahead after it passed). Arrows orbit
     and zoom chase / side; tunnels force a low camera inside the tube. Test switches: -testoncoming D (an IC that
     starts D m ahead on lane 0), -testoncomingkind K, -testparked (consists on the platform tracks near the start). */

/* ---------------------------------------------------------------- lane 0 */
typedef struct TLane { s32 s; float lat, dz; } TLane;      /* lat + = left of our path, m */
static int  *s_tgH, *s_tgN;              /* VTRK point grid for snapping parked trains */
static TLane *s_lane;
static int    s_nlane, s_laneFromData;

static int lane_at(s32 s, float *lat, float *dz)
{
    int lo = 0, hi = s_nlane - 1;
    const TLane *a, *b;
    float t;
    if (s_nlane < 2 || s < s_lane[0].s - 20000 || s > s_lane[hi].s + 20000) return 0;
    if (s <= s_lane[0].s) { *lat = s_lane[0].lat; *dz = s_lane[0].dz; return 1; }
    if (s >= s_lane[hi].s) { *lat = s_lane[hi].lat; *dz = s_lane[hi].dz; return 1; }
    while (hi - lo > 1) {
        int m = (lo + hi) / 2;
        if (s_lane[m].s <= s) lo = m; else hi = m;
    }
    a = &s_lane[lo];
    b = &s_lane[hi];
    if (b->s - a->s > (s_laneFromData ? 25000 : 70000)) return 0;   /* a gap: the opposite track is not beside us */
    t = (float)(s - a->s) / (float)(b->s - a->s > 0 ? b->s - a->s : 1);
    *lat = a->lat + (b->lat - a->lat) * t;
    *dz = a->dz + (b->dz - a->dz) * t;
    return 1;
}

static void lane_init(void)
{
    const RtPath *p = s_path;
    int n = 0;
    if (s_lane) free(s_lane);
    s_lane = NULL;
    s_nlane = s_laneFromData = 0;
#if RT_PATH_VERSION >= 3
    if (p->n_lane > 0 && p->lane) {
        u32 i;
        s_lane = (TLane *)malloc(sizeof(TLane) * p->n_lane);
        if (!s_lane) return;
        for (i = 0; i < p->n_lane; i++) {
            s_lane[i].s = p->lane[i].s;
            s_lane[i].lat = (float)p->lane[i].lateral_mm * 0.001f;
            s_lane[i].dz = (float)p->lane[i].dz_mm * 0.001f;
        }
        s_nlane = (int)p->n_lane;
        s_laneFromData = 1;
        log_printf(LOG_INFO, "traffic: lane from data samples=%d", s_nlane);
        return;
    }
#endif
#if HAVE_VTRK
    {   /* fallback: per 20 m cell the VTRK main-track point 3..8 m to the left nearest to 4.7 m */
        int c;
        u32 j;
        float *bl, *bz;
        s32 *bs;
        if (!s_vS || !p->n_vpt) return;
        bl = (float *)malloc(sizeof(float) * s_ncell);
        bz = (float *)malloc(sizeof(float) * s_ncell);
        bs = (s32 *)malloc(sizeof(s32) * s_ncell);
        s_lane = (TLane *)malloc(sizeof(TLane) * (s_ncell + 1));
        if (!bl || !bz || !bs || !s_lane) {
            if (bl) free(bl);
            if (bz) free(bz);
            if (bs) free(bs);
            if (s_lane) free(s_lane);
            s_lane = NULL;
            return;
        }
        for (c = 0; c < s_ncell; c++) { bl[c] = 0.0f; bs[c] = -1; bz[c] = 0.0f; }
        for (j = 0; j < p->n_vpt; j++) {
            float lat = -s_vLat[j];                 /* s_vLat: + = right */
            int t = s_vT ? (int)s_vT[j] : 0;
            if (s_vS[j] < 0 || lat < 3.0f || lat > 8.0f || p->vtrack[t].kind != RT_VTRK_MAIN) continue;
            c = (int)(s_vS[j] / CELL_MM);
            if (c < 0 || c >= s_ncell) continue;
            if (bs[c] < 0 || (float)fabs(lat - 4.7f) < (float)fabs(bl[c] - 4.7f)) { bl[c] = lat; bs[c] = s_vS[j]; bz[c] = s_vDz[j]; }
        }
        for (c = 0; c < s_ncell; c++)
            if (bs[c] >= 0) { s_lane[n].s = bs[c]; s_lane[n].lat = bl[c]; s_lane[n].dz = bz[c]; n++; }
        s_nlane = n;
        free(bl);
        free(bz);
        free(bs);
        log_printf(LOG_INFO, "traffic: lane from VTRK (no LANE section) samples=%d", s_nlane);
    }
#endif
    (void)n;
}

/* nearest neighbouring-track point to an eye-relative point (within maxD m horizontally): the point moved onto it */
static int snap_vtrk(Vec3 *pRel, float maxD)
{
#if HAVE_VTRK
    const RtPath *p = s_path;
    const RtGeoPoint *r = &p->geo[s_ref];
    float x = pRel->x + s_eye.x + r->x, y = pRel->z + s_eye.z + r->y, best = maxD * maxD, t, bx = 0, by = 0, bzz = 0;
    int ix = (int)floor(x / GRID_M), iy = (int)floor(y / GRID_M), gx, gy, g, found = 0;
    if (!s_tgH || !s_tgN || !s_vT) return 0;
    for (gy = iy - 1; gy <= iy + 1; gy++)
        for (gx = ix - 1; gx <= ix + 1; gx++)
            for (g = s_tgH[grid_key(gx, gy)]; g >= 0; g = s_tgN[g]) {
                const RtVisPoint *A = &p->vpt[g], *B;
                float d2;
                if (g + 1 >= (int)p->n_vpt || s_vT[g + 1] != s_vT[g]) continue;
                B = &p->vpt[g + 1];
                d2 = seg_d2(x, y, A->x, A->y, B->x, B->y, &t);
                if (d2 < best) {
                    best = d2; found = 1;
                    bx = A->x + (B->x - A->x) * t; by = A->y + (B->y - A->y) * t; bzz = A->z + (B->z - A->z) * t;
                }
            }
    if (!found) return 0;
    pRel->x = (bx - r->x) - s_eye.x;
    pRel->z = (by - r->y) - s_eye.z;
    pRel->y = (bzz - r->z) - s_eye.y;
    return 1;
#else
    (void)pRel; (void)maxD;
    return 0;
#endif
}

static float snap_dz(Vec3 pRel, float maxD)
{
    Vec3 q = pRel;
    return snap_vtrk(&q, maxD) ? q.y - pRel.y : 0.0f;
}

/* ---------------------------------------------------------------- consists from model strings */
static int md_find(const char *name)
{
    int i;
    for (i = 0; i < MD_COUNT; i++) if (!e_stricmp(s_mdName[i], name)) return i;
    return -1;
}

static void gc_unit(GCons *c, const char *u)
{
    if (!e_stricmp(u, "sm5")) { gc_add(c, MD_SM5_END, 0); gc_add(c, MD_SM5_MID, 0); gc_add(c, MD_SM5_MIDP, 0); gc_add(c, MD_SM5_END, 1); }
    else if (!e_stricmp(u, "sm4")) { gc_add(c, MD_SM4, 0); gc_add(c, MD_SM4P, 1); }
    else if (!e_stricmp(u, "sm3")) {
        gc_add(c, MD_SM3_END, 0); gc_add(c, MD_SM3_MID, 0); gc_add(c, MD_SM3_MIDP, 0);
        gc_add(c, MD_SM3_MID, 0); gc_add(c, MD_SM3_MID, 0); gc_add(c, MD_SM3_END, 1);
    } else {
        int id = md_find(u);
        if (id < 0) {                                /* stock file names of the Ed family -> ed */
            if (((u[0] == 'e' || u[0] == 'E') && (u[1] == 'd' || u[1] == 'D')) || !e_stricmp(u, "ced") || !e_stricmp(u, "erd"))
                id = MD_ED;
            else return;
        }
        gc_add(c, id, id == MD_EDO && c->n > 0);     /* a cab car that does not lead is turned (cab at the rear) */
    }
}

/* "sr2+ed+ed+edo", "sm5x2", "dr16+wagon_box+wagon_box": returns the vehicle count */
static int gc_from_models(GCons *c, const char *models)
{
    char tok[32];
    const char *q = models;
    memset(c, 0, sizeof(*c));
    c->built = 1;
    c->cat = GC_IC;
    if (!models || !models[0] || !strcmp(models, "-")) return 0;
    while (*q) {
        int n = 0, rep = 1, k;
        while (*q && *q != '+' && n < (int)sizeof(tok) - 1) tok[n++] = *q++;
        tok[n] = 0;
        if (*q == '+') q++;
        for (k = n - 1; k > 0 && tok[k] >= '0' && tok[k] <= '9'; k--) {}
        if (k > 0 && k < n - 1 && (tok[k] == 'x' || tok[k] == 'X')) { rep = atoi(tok + k + 1); tok[k] = 0; }
        if (rep < 1) rep = 1;
        if (rep > 8) rep = 8;
        for (k = 0; k < rep; k++) gc_unit(c, tok);
    }
    if (c->n > 1 && (c->md[c->n - 1] == MD_SR2 || c->md[c->n - 1] == MD_SR3 || c->md[c->n - 1] == MD_DR16))
        c->rev[c->n - 1] = 1;                        /* a loco at the rear faces backwards (cab outwards) */
    if (c->n > 0 && (c->md[0] == MD_SM5_END || c->md[0] == MD_SM4)) c->cat = GC_COMMUTER;
    if (c->n > 0 && c->md[0] == MD_SM3_END) c->cat = GC_PENDO;
    if (c->n > 0 && (c->md[0] == MD_DR16 || c->md[0] == MD_SR3)) c->cat = GC_FREIGHT;
    return c->n;
}

static s32 gc_len_mm(const GCons *c)
{
    int j;
    s32 L = 0;
    for (j = 0; j < c->n; j++) L += s_md[c->md[j]].ok ? (s32)(s_md[c->md[j]].len * 1000.0f) : 20000;
    return L;
}

/* our consist (g->consist.file[]: stock names, front first) -> models */
static void own_build(GCons *c, const Game *g)
{
    int i;
    memset(c, 0, sizeof(*c));
    c->built = 1;
    for (i = 0; i < g->consist.n && i < RT_MAX_VEH; i++) gc_unit(c, g->consist.file[i]);
    if (!c->n) gc_add(c, MD_SR2, 0);
    if (c->n > 1 && (c->md[c->n - 1] == MD_SR2 || c->md[c->n - 1] == MD_SR3 || c->md[c->n - 1] == MD_DR16))
        c->rev[c->n - 1] = 1;
}

/* ---------------------------------------------------------------- traffic records */
enum { TR_MAX_ONC = 48, TR_MAX_PARK = 48, TR_MAX_PT = 2048 };
typedef struct TOnc { GCons gc; s32 len; int pt0, npt; char train[12], kind[12]; int beside; } TOnc;
typedef struct TPt { s32 t, s; } TPt;
typedef struct TPark { GCons gc; s32 front, len; float lat; int dir; } TPark;
static TOnc  s_onc[TR_MAX_ONC];
static TPark s_park[TR_MAX_PARK];
static TPt   s_tpt[TR_MAX_PT];
static int   s_nonc, s_npark, s_ntpt;
static GCons s_ownGc;
static int   s_ownBuilt;
static float s_passLvl, s_passRel;
static int   s_passEvt;                  /* an oncoming front came level with our cab (-shotpass, scene_pass_event) */
static int   s_trfTestDone;                  /* test traffic made (first frame) */

static void trf_free_grid(void)
{
    if (s_tgH) free(s_tgH);
    if (s_tgN) free(s_tgN);
    s_tgH = s_tgN = NULL;
}

static void trf_reset(void)
{
    s_nonc = s_npark = s_ntpt = 0;
    s_ownBuilt = 0;
    s_passLvl = s_passRel = 0.0f;
    trf_free_grid();
}

/* the service's traffic records (rt_svc, T15) -> consists */
static void trf_from_service(const RtService *sv)
{
    u32 i, j;
    for (i = 0; i < sv->n_oncoming && s_nonc < TR_MAX_ONC; i++) {
        const RtSvcOncoming *src = &sv->oncoming[i];
        TOnc *o = &s_onc[s_nonc];
        if (src->n_pt < 2 || s_ntpt + (int)src->n_pt > TR_MAX_PT) continue;
        memset(o, 0, sizeof(*o));
        e_strlcpy(o->train, src->train, (int)sizeof(o->train));
        e_strlcpy(o->kind, src->kind, (int)sizeof(o->kind));
        if (!gc_from_models(&o->gc, src->models)) {
            RtSvcGhost gh;
            memset(&gh, 0, sizeof(gh));
            e_strlcpy(gh.train, src->train, (int)sizeof(gh.train));
            e_strlcpy(gh.kind, src->kind, (int)sizeof(gh.kind));
            gh.len_m = src->len_m;
            ghost_build(&o->gc, &gh);
        }
        o->len = gc_len_mm(&o->gc);
        o->pt0 = s_ntpt;
        for (j = 0; j < src->n_pt; j++) { s_tpt[s_ntpt].t = src->pt[j].t; s_tpt[s_ntpt].s = src->pt[j].s; s_ntpt++; }
        o->npt = (int)src->n_pt;
        s_nonc++;
    }
    for (i = 0; i < sv->n_parked && s_npark < TR_MAX_PARK; i++) {
        const RtSvcParked *src = &sv->parked[i];
        TPark *k = &s_park[s_npark];
        memset(k, 0, sizeof(*k));
        if (!gc_from_models(&k->gc, src->models)) continue;
        k->front = src->s_front;
        k->lat = (float)src->lateral_mm * 0.001f;
        k->dir = src->dir < 0 ? -1 : 1;
        k->len = gc_len_mm(&k->gc);
        s_npark++;
    }
}

/* test traffic (-testoncoming D, -testparked) for benches before / without T15's data */
static void trf_test(const Game *g)
{
    const RtSimState *st = sim_state(g->sim);
    s32 clk = g->svc.start_time + (s32)st->t_s;
    if (st->clock_s && st->svc_active) clk = (s32)st->clock_s;
    if (arg_has("-testoncoming") && s_nonc < TR_MAX_ONC && s_ntpt + 2 <= TR_MAX_PT) {
        TOnc *o = &s_onc[s_nonc];
        RtSvcGhost gh;
        s32 s0 = st->s_front_mm + arg_int("-testoncoming", 0, 1500) * 1000;
        float v = 120.0f / 3.6f;
        memset(o, 0, sizeof(*o));
        memset(&gh, 0, sizeof(gh));
        e_strlcpy(gh.kind, arg_str("-testoncomingkind", 0, "IC"), (int)sizeof(gh.kind));
        e_strlcpy(gh.train, "1", (int)sizeof(gh.train));
        gh.len_m = arg_int("-testoncominglen", 0, 150);
        ghost_build(&o->gc, &gh);
        e_strlcpy(o->train, "test", (int)sizeof(o->train));
        e_strlcpy(o->kind, gh.kind, (int)sizeof(o->kind));
        o->len = gc_len_mm(&o->gc);
        o->pt0 = s_ntpt;
        s_tpt[s_ntpt].t = clk; s_tpt[s_ntpt].s = s0; s_ntpt++;
        s_tpt[s_ntpt].t = clk + (s32)((float)s0 * 0.001f / v); s_tpt[s_ntpt].s = 0; s_ntpt++;
        o->npt = 2;
        s_nonc++;
        log_printf(LOG_INFO, "traffic: test oncoming %s %d m from s=%.0f m at 120 km/h, clock %d", gh.kind, (int)(o->len / 1000),
                   (double)s0 * 0.001, (int)clk);
    }
#if HAVE_VTRK
    if (arg_has("-testparked")) {                     /* a consist on every platform track near the start */
        static const char *const kinds[4] = { "sm5x2", "sr2+ed+ed+ed+ed+edo", "sm4x2", "sm3" };
        const RtPath *p = s_path;
        u32 t;
        int k = 0;
        for (t = 0; t < p->n_vtrack && s_npark < TR_MAX_PARK; t++) {
            const RtVisTrack *T = &p->vtrack[t];
            u32 m = T->first_pt + T->n_pt / 2;
            TPark *pk;
            if (!(T->flags & RT_VTRKF_PLATFORM) || m >= p->n_vpt || s_vS[m] < 0 || s_vS[m] > 2500000) continue;
            if ((float)fabs(s_vLat[m]) < 3.0f || (float)fabs(s_vLat[m]) > 60.0f) continue;
            pk = &s_park[s_npark];
            memset(pk, 0, sizeof(*pk));
            gc_from_models(&pk->gc, kinds[k++ & 3]);
            pk->len = gc_len_mm(&pk->gc);
            pk->front = s_vS[m] + pk->len / 2;
            pk->lat = -s_vLat[m];
            pk->dir = 1;
            s_npark++;
        }
        log_printf(LOG_INFO, "traffic: test parked consists=%d", s_npark);
    }
#endif
}

static void trf_grid(void)                         /* VTRK point grid for snapping the parked vehicles */
{
#if HAVE_VTRK
    if (s_npark > 0 && s_path->n_vpt > 0 && !s_tgH) {
        u32 j, nv = s_path->n_vpt;
        s_tgH = (int *)malloc(sizeof(int) * GRID_SZ);
        s_tgN = (int *)malloc(sizeof(int) * nv);
        if (s_tgH && s_tgN) {
            for (j = 0; j < GRID_SZ; j++) s_tgH[j] = -1;
            for (j = 0; j < nv; j++) {
                u32 k = grid_key((int)floor(s_path->vpt[j].x / GRID_M), (int)floor(s_path->vpt[j].y / GRID_M));
                s_tgN[j] = s_tgH[k];
                s_tgH[k] = (int)j;
            }
        } else trf_free_grid();
    }
#endif
}

void scene_traffic_load(const Game *g)
{
    trf_reset();
    if (!s_path) return;
    lane_init();
    trf_from_service(&g->svc);                       /* also in a free run (the first service's day) */
    s_trfTestDone = 0;                               /* -testoncoming / -testparked: at the first frame (after -skip) */
    trf_grid();
    log_printf(LOG_INFO, "traffic: oncoming=%d parked=%d points=%d lane=%d (%s)", s_nonc, s_npark, s_ntpt, s_nlane,
               s_laneFromData ? "LANE" : "derived");
}

int scene_pass_event(void) { int e = s_passEvt; s_passEvt = 0; return e; }

int scene_traffic_counts(int *oncoming, int *parked)
{
    if (oncoming) *oncoming = s_nonc;
    if (parked) *parked = s_npark;
    return s_nonc + s_npark;
}

static float trf_clock(const Game *g)
{
    const RtSimState *st = sim_state(g->sim);
    float fr = st->t_s - (float)floor(st->t_s);
    if (st->svc_active && st->clock_s) return (float)st->clock_s + fr;
    return (float)g->svc.start_time + st->t_s;
}

/* front s of an oncoming train at clock t (0 = not on our path now); *v_ms = its speed */
static int onc_front(const TOnc *o, float t, s32 *front, float *v_ms)
{
    const TPt *P = &s_tpt[o->pt0];
    int i;
    if (t < (float)P[0].t || t > (float)P[o->npt - 1].t) return 0;
    for (i = 0; i + 1 < o->npt; i++) {
        float t0 = (float)P[i].t, t1 = (float)P[i + 1].t, f;
        if (t > t1) continue;
        f = t1 > t0 ? (t - t0) / (t1 - t0) : 1.0f;
        *front = P[i].s + (s32)((float)(P[i + 1].s - P[i].s) * f);
        *v_ms = t1 > t0 ? (float)(P[i].s - P[i + 1].s) * 0.001f / (t1 - t0) : 0.0f;
        return 1;
    }
    return 0;
}

static void draw_traffic(const Game *g, s32 v0, s32 v1)
{
    const RtSimState *st = sim_state(g->sim);
    float clk, best = 0.0f, rel = 0.0f;
    s32 cab = st->s_front_mm;
    int i;
    if (!s_trfTestDone) {
        int np = s_npark;
        s_trfTestDone = 1;
        trf_test(g);
        if (s_npark > np && !s_tgH) trf_grid();
    }
    clk = trf_clock(g);
    s_lodScale = s_cfg.lodScale * s_cfg.trafficLod;  /* traffic: coarser LODs + earlier boxes (VM budget) */
    s_consBoxD = s_cfg.trafficBoxDist;
    for (i = 0; i < s_nonc; i++) {
        TOnc *o = &s_onc[i];
        s32 f;
        float v, d, lvl;
        if (!onc_front(o, clk, &f, &v)) { o->beside = 0; continue; }
        /* passing: our cab beside the train (0 m) .. 60 m before its front / after its rear */
        d = cab < f ? (float)(f - cab) * 0.001f : (cab > f + o->len ? (float)(cab - f - o->len) * 0.001f : 0.0f);
        lvl = d < 60.0f ? 1.0f - d / 60.0f : 0.0f;
        if (lvl > best) { best = lvl; rel = (st->speed_kmh + v * 3.6f); }
        if (!o->beside && lvl > 0.0f)
            log_printf(LOG_INFO, "traffic: oncoming %s %s passes at s=%.0f m, clock %.0f, rel %.0f km/h", o->kind, o->train,
                       (double)cab * 0.001, (double)clk, (double)(st->speed_kmh + v * 3.6f));
        if (o->beside == 1 && cab > f - 15000) { o->beside = 2; s_passEvt = 1; }   /* fronts level: once per pass */
        if (lvl <= 0.0f) o->beside = 0;
        else if (!o->beside) o->beside = 1;
        if (f > v1 || f + o->len < v0 || !s_cfg.traffic) continue;
        s_cpMode = CP_LANE;
        draw_consist(&o->gc, f, o->len, v0, v1, -1);
    }
    s_passLvl = best;
    s_passRel = rel;
    snd_passing(best, rel);
    for (i = 0; i < s_npark && s_cfg.traffic; i++) {
        const TPark *k = &s_park[i];
        s32 a = k->dir > 0 ? k->front - k->len : k->front, b = a + k->len;
        if (a > v1 || b < v0) continue;
        s_cpMode = CP_LAT;
        s_cpLat = k->lat;
        draw_consist(&k->gc, k->front, k->len, v0, v1, k->dir);
    }
    s_lodScale = s_cfg.lodScale;
    s_consBoxD = -1.0f;
    if (s_outside) {                                   /* our own train */
        if (!s_ownBuilt) { own_build(&s_ownGc, g); s_ownBuilt = 1; }
        s_cpMode = CP_PATH;
        s_consRoll = st->tilt_train ? st->tilt_deg : 0.0f;   /* T23: the Sm3 car bodies lean into the curve */
        draw_consist(&s_ownGc, st->s_front_mm, st->s_front_mm - st->s_rear_mm, v0, v1, 1);
        s_consRoll = 0.0f;
    }
    s_cpMode = CP_PATH;
}

/* ---------------------------------------------------------------- cameras */
static float s_camYaw[CAM_COUNT], s_camZoom[CAM_COUNT] = { 1.0f, 1.0f, 1.0f, 1.0f };
static s32   s_tcS = -1;                 /* trackside camera position (s, mm), -1 = choose */
static float s_tcLat;                    /* + = right, m */

void scene_set_camera(int mode)
{
    s_camMode = (mode >= 0 && mode < CAM_COUNT) ? mode : CAM_CAB;
    s_tcS = -1;
    log_printf(LOG_INFO, "camera: %s", scene_camera_name(s_camMode));
}

int scene_camera(void) { return s_camMode; }

const char *scene_camera_name(int mode)
{
    static const char *const n[CAM_COUNT] = { "Cab", "Chase", "Side", "Trackside" };
    return (mode >= 0 && mode < CAM_COUNT) ? n[mode] : "?";
}

int scene_panel_hidden(void) { return s_camMode != CAM_CAB && !s_camPanel; }

float scene_view_h(void) { return scene_panel_hidden() ? (float)SCR_H : (float)VIEW_H; }

void scene_camera_input(float dt)
{
    int m = s_camMode;
    if (m == CAM_CHASE || m == CAM_SIDE) {
        if (in_key(VK_LEFT)) s_camYaw[m] += 1.3f * dt;
        if (in_key(VK_RIGHT)) s_camYaw[m] -= 1.3f * dt;
        if (in_key(VK_UP)) s_camZoom[m] *= (float)exp(-0.9 * dt);
        if (in_key(VK_DOWN)) s_camZoom[m] *= (float)exp(0.9 * dt);
        if (in_key_hit(VK_HOME)) { s_camYaw[m] = 0.0f; s_camZoom[m] = 1.0f; }
        s_camZoom[m] = E_CLAMP(s_camZoom[m], 0.4f, 4.0f);
    } else if (m == CAM_TRACK) {
        if (in_key_hit(VK_UP) || in_key_hit(VK_HOME)) s_tcS = -1;   /* stand further ahead now */
    }
}

static int tunnel_near(s32 s)
{
    int c = (int)(s / CELL_MM);
    if (c < 0 || c >= s_ncell || s_zone[c] != 2) return 0;
    return in_tunnel(s);
}

/* outside camera: eye (relative to the reference geo point) and look-at point; returns the camera's path s */
static s32 cam_outside(const Game *g, Vec3 *eye, Vec3 *at)
{
    const RtSimState *st = sim_state(g->sim);
    s32 sF = st->s_front_mm, sT, L = s_path->length_mm;
    float h, fx, fz, rx, rz, k;
    int m = s_camMode, j;
    sT = sF - 8000;
    if (sT < 0) sT = 0;
    if (m == CAM_TRACK) {
        s32 lenT = sF - st->s_rear_mm;
        if (s_tcS < 0 || sF > s_tcS + 70000 || s_tcS - sF > 1500000 || st->s_rear_mm > s_tcS + 10000 || s_tcS - sF < -lenT) {
            float v = st->v_ms > 0.0f ? st->v_ms : 0.0f, br = 0.0f, bl = 0.0f;
            s32 d = (s32)(E_CLAMP(v * 9.0f, 120.0f, 450.0f) * 1000.0f);
            int guard = 0;
            s_tcS = sF + d;
            if (s_tcS > L - 5000) s_tcS = L - 5000;
            while (tunnel_near(s_tcS) && guard++ < 200) s_tcS += 20000;    /* never inside a tunnel */
            if (s_tcS > L) s_tcS = L;
            br = band_at(s_tcS, 1.0f);
            bl = band_at(s_tcS, -1.0f);
            s_tcLat = (br <= bl) ? E_MAXF(br, 2.0f) + 3.8f : -(E_MAXF(bl, 2.0f) + 3.8f);
            log_printf(LOG_INFO, "camera: trackside at s=%.0f m lat=%.1f (train front %.0f m)", (double)s_tcS * 0.001,
                       (double)s_tcLat, (double)sF * 0.001);
        }
        path_right(s_tcS, &rx, &rz);
        *eye = vadd3(path_rel(s_tcS), rx, rz, s_tcLat, -0.65f + 1.75f);
        *at = v3_add(path_rel(sF > 5000 ? sF - 5000 : 0), vup(2.2f));
        return s_tcS;
    }
    /* chase / side: around the lead vehicle; heading averaged over +-10 m like the cab */
    fx = fz = 0.0f;
    for (j = -2; j <= 2; j++) { h = path_heading(sT + 5000 * j); fx += (float)cos(h); fz += (float)sin(h); }
    h = (float)sqrt(fx * fx + fz * fz);
    if (h < 1e-4f) h = 1.0f;
    fx /= h; fz /= h;                                  /* forward (engine x, z) */
    rx = fz; rz = -fx;                                 /* right */
    k = s_camZoom[m];
    if (tunnel_near(sT) || tunnel_near(sF + 30000) || tunnel_near(sT - 40000)) {
        if (m == CAM_CHASE) {                          /* inside the tube: above the roof, behind the lead vehicle */
            *eye = v3_add(path_rel(sT > 26000 ? sT - 26000 : 0), vup(6.4f));
            *at = v3_add(path_rel(sF + 40000 < L ? sF + 40000 : L), vup(2.0f));
        } else {                                       /* ahead of the train, looking back at its front */
            *eye = v3_add(path_rel(sF + 28000 < L ? sF + 28000 : L), vup(3.4f));
            *at = v3_add(path_rel(sT), vup(2.2f));
        }
        return sT;
    }
    {
        Vec3 T = v3_add(path_rel(sT), vup(2.2f)), off;
        float yaw, dist, hgt, ahead;
        if (m == CAM_CHASE) { yaw = E_PI + s_camYaw[m]; dist = 30.0f * k; hgt = 12.0f * k; ahead = 30.0f; }
        else { yaw = 1.0f + s_camYaw[m]; dist = 27.0f * k; hgt = 0.8f + 0.6f * k; ahead = 3.0f; }
        /* offset = fwd cos(yaw) + left sin(yaw) (left = -right) */
        off = v3(fx * (float)cos(yaw) - rx * (float)sin(yaw), 0.0f, fz * (float)cos(yaw) - rz * (float)sin(yaw));
        *eye = v3_add(T, v3_add(v3_scale(off, dist), vup(hgt)));
        if (m == CAM_CHASE) ahead *= E_MAXF(0.0f, -(float)cos(yaw));   /* look ahead only from behind */
        else ahead *= E_MAXF(0.0f, (float)sin(yaw));
        *at = v3_add(T, v3(fx * ahead, 0.0f, fz * ahead));
    }
    return sT;
}
