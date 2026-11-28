/* scene_trk.inl - T11: neighbouring tracks (the .rrp v2 VTRK section, T12) in the track view. Included by scene.cpp.
   At load every VTRK point gets its path position (s, lateral) from a grid search over the path geometry: that gives
   - per 20 m cell and side the outer edge of the track band (scatter, station buildings and wide tunnels keep out of it),
   - per 60 m catenary span the nearest electrified neighbour on each side (portals instead of masts).
   Drawing: tracks are cut into chunks of 16 points (~80 m) with a bounding sphere: distance + frustum culling per chunk,
   points skipped with distance (5 / 10 / 20 / 40 m). Ballast (+ shoulders near) in a no-Z pass right after the ground
   (overlapping ballast where tracks meet blends into one switch area, no Z fighting with our own track's ballast,
   which is drawn later with Z), untextured strip beyond vtrkTexDist, rails near, contact wire on electrified tracks
   within vtrkWireDist (+ messenger on high). Without a v2 file (RT_PATH_VERSION < 2 or n_vtrack = 0) all of this is
   empty: the band is 0 and nothing is drawn.
   Also here: draw_tunnel (open tube / wide deck, uses the band; called from scene.cpp draw_extent).
   T14 overpasses: a raised track (flyover: Kehaerata north of Tikkurila, the Lahti line at Kytoemaa) is a bridge deck
   wherever another drawn track (our path or a VTRK track >= 4.5 m lower) passes within 5.7 m of its centreline: deck
   slab + edge beams + lattice railings, columns placed only where they are >= 3.45 m from every centreline below
   (>= 2.5 m clearance + the column's half size) and abutment faces where the embankment walls resume; deck depth
   0.45..1.2 m so the underside stays >= 6.3 m above the lower rail when the data allows. Our catenary has no mast
   under such a bridge and a lowered messenger (6.5 m). Embankment walls only where nothing passes under. */

static u8 *s_band;                  /* per cell x 2 (right, left): outer edge of neighbouring tracks, metres */
static u8 *s_spanBr;                /* T14: per 60 m span of our path: a flyover deck crosses over it (no mast) */
static u8 *s_cellFly;               /* T14: per 20 m cell: a flyover deck crosses over our track here */
static int s_nBrSpan;
static s8 *s_spanNb;                /* per 60 m span x 2 (right, left): nearest electrified neighbour, 0.1 m (0 none) */
static int s_nspan;
static int s_vtrkTris;

static float band_at(s32 s, float side)
{
    int c = (int)(s / CELL_MM);
    if (!s_band || c < 0 || c >= s_ncell) return 0.0f;
    return (float)s_band[c * 2 + (side > 0.0f ? 0 : 1)];
}

static int span_bridge(s32 s)          /* T14: span k (mast at k * 60 m) lies under a flyover */
{
    int k = (int)(s / 60000);
    return s_spanBr && k >= 0 && k < s_nBrSpan && s_spanBr[k];
}

/* T14: a flyover deck crosses over our track somewhere in [s0, s1]: an Infra "bridge" there (e.g. Koivukylan /
   Kytomaan rautatieristeyssilta, which lists our track among its tracks) is the flyover itself, not a bridge of ours */
static int flyover_over(s32 s0, s32 s1)
{
    int c;
    if (!s_cellFly) return 0;
    for (c = (int)(s0 / CELL_MM); c <= (int)(s1 / CELL_MM); c++) if (c >= 0 && c < s_ncell && s_cellFly[c]) return 1;
    return 0;
}

static void span_nb(s32 s, float *nbR, float *nbL)
{
    int k = (int)(s / 60000);
    *nbR = *nbL = 0.0f;
    if (!s_spanNb || k < 0 || k >= s_nspan) return;
    *nbR = (float)s_spanNb[k * 2] * 0.1f;
    *nbL = -(float)s_spanNb[k * 2 + 1] * 0.1f;
}

#if RT_PATH_VERSION >= 2
#define HAVE_VTRK 1

typedef struct VChunk { int t, p0, p1; float cx, cy, cz, r; s32 smin, smax; float vbase; int raised; } VChunk;
static float  *s_vRx, *s_vRz, *s_vCum, *s_vLat, *s_vDz;   /* s_vDz: height above our path's rail at the same s */
static s32    *s_vS;                 /* path s of each point (mm), -1 = not near the path */
static VChunk *s_vch;
static int     s_nvch;
/* T14 overpasses */
typedef struct VPier { float x, y, zb, zt, ax, ay, w; s32 s; int kind; } VPier;   /* kind 0 column (half size w),
                                                     1 abutment face (half width w across the along vector ax, ay) */
static u8     *s_vBr;                /* per point: segment j -> j + 1 is a bridge span, deck depth in 0.1 m (0 = no) */
static u16    *s_vT;                 /* track index of every point */
static u8     *s_vWall;              /* per point x 2 (left, right side): embankment wall offset from the raised
                                        centreline in 0.1 m, pulled in to stay >= 2.5 m from our centreline; 0 = none */
static VPier  *s_pier;
static int     s_npier, s_capPier, s_nBrSeg;
static int    *s_gH, *s_gN, *s_vH, *s_vN;   /* init only: grids of geo / VTRK points */

enum { GRID_SZ = 16384 };
#define GRID_M 64.0f

static u32 grid_key(int ix, int iy) { return ((u32)ix * 73856093u ^ (u32)iy * 19349663u) & (GRID_SZ - 1); }

static void vtrk_free(void)
{
    if (s_vRx) free(s_vRx);
    if (s_vRz) free(s_vRz);
    if (s_vCum) free(s_vCum);
    if (s_vLat) free(s_vLat);
    if (s_vDz) free(s_vDz);
    if (s_vS) free(s_vS);
    if (s_vch) free(s_vch);
    if (s_vBr) free(s_vBr);
    if (s_vT) free(s_vT);
    if (s_vWall) free(s_vWall);
    s_vWall = NULL;
    if (s_pier) free(s_pier);
    s_vRx = s_vRz = s_vCum = s_vLat = s_vDz = NULL;
    s_vS = NULL;
    s_vch = NULL;
    s_vBr = NULL;
    s_vT = NULL;
    s_pier = NULL;
    s_nvch = s_npier = s_capPier = s_nBrSeg = 0;
}

/* ---- T14 overpasses: analysis at load ---- */
static float seg_d2(float px, float py, float ax, float ay, float bx, float by, float *t)
{
    float sx = bx - ax, sy = by - ay, ll = sx * sx + sy * sy, tt = 0.0f, dx, dy;
    if (ll > 1e-6f) { tt = ((px - ax) * sx + (py - ay) * sy) / ll; tt = E_CLAMP(tt, 0.0f, 1.0f); }
    dx = ax + sx * tt - px;
    dy = ay + sy * tt - py;
    if (t) *t = tt;
    return dx * dx + dy * dy;
}

/* horizontal distance from (x, y) to the nearest centreline (our path, or a VTRK track other than `self`) that lies
   more than 4.5 m below z; *clr = the height difference to it (99 when none within the grid's reach) */
static float lower_dist(float x, float y, float z, int self, float *clr)
{
    const RtPath *p = s_path;
    float best = 1e30f, bc = 99.0f, t;
    int ix = (int)floor(x / GRID_M), iy = (int)floor(y / GRID_M), gx, gy, g;
    for (gy = iy - 1; gy <= iy + 1; gy++)
        for (gx = ix - 1; gx <= ix + 1; gx++) {
            u32 key = grid_key(gx, gy);
            for (g = s_gH[key]; g >= 0; g = s_gN[g]) {
                const RtGeoPoint *A = &p->geo[g], *B;
                float d2, zz;
                if (g + 1 >= (int)p->n_geo) continue;
                B = &p->geo[g + 1];
                d2 = seg_d2(x, y, A->x, A->y, B->x, B->y, &t);
                zz = A->z + (B->z - A->z) * t;
                if (z - zz > 4.5f && d2 < best) { best = d2; bc = z - zz; }
            }
            for (g = s_vH[key]; g >= 0; g = s_vN[g]) {
                const RtVisPoint *A = &p->vpt[g], *B;
                float d2, zz;
                if ((int)s_vT[g] == self || g + 1 >= (int)p->n_vpt || s_vT[g + 1] != s_vT[g]) continue;
                B = &p->vpt[g + 1];
                d2 = seg_d2(x, y, A->x, A->y, B->x, B->y, &t);
                zz = A->z + (B->z - A->z) * t;
                if (z - zz > 4.5f && d2 < best) { best = d2; bc = z - zz; }
            }
        }
    if (clr) *clr = bc;
    return best < 1e29f ? (float)sqrt(best) : 1e3f;
}

static void pier_add(float x, float y, float zb, float zt, float ax, float ay, float w, s32 s, int kind)
{
    VPier *P;
    if (zt - zb < 0.5f) return;
    if (s_npier >= s_capPier) {
        int nc = s_capPier ? s_capPier * 2 : 64;
        VPier *n = (VPier *)realloc(s_pier, sizeof(VPier) * nc);
        if (!n) return;
        s_pier = n;
        s_capPier = nc;
    }
    P = &s_pier[s_npier++];
    P->x = x; P->y = y; P->zb = zb; P->zt = zt; P->ax = ax; P->ay = ay; P->w = w; P->s = s; P->kind = kind;
}

/* point at cumulative length c on track points a .. a + n - 1 (j = a segment hint, advanced): map x, y, rail z, s */
static void trk_at(int a, int n, int *j, float c, float *x, float *y, float *z, s32 *s)
{
    const RtVisPoint *A, *B;
    float t, l;
    while (*j < a + n - 2 && s_vCum[*j + 1] < c) (*j)++;
    A = &s_path->vpt[*j];
    B = &s_path->vpt[*j + 1];
    l = s_vCum[*j + 1] - s_vCum[*j];
    t = l > 1e-3f ? (c - s_vCum[*j]) / l : 0.0f;
    t = E_CLAMP(t, 0.0f, 1.0f);
    *x = A->x + (B->x - A->x) * t;
    *y = A->y + (B->y - A->y) * t;
    *z = A->z + (B->z - A->z) * t;
    if (s) {
        s32 sa = s_vS[*j], sb = s_vS[*j + 1];
        *s = sa >= 0 && sb >= 0 ? sa + (s32)((float)(sb - sa) * t) : (sa >= 0 ? sa : sb);
    }
}

#define BR_R 5.7f                   /* bridge where a lower centreline is within the walls (2.7 m) + 3.0 m */
#define COL_CLEAR 3.45f             /* column centre from any lower centreline: 2.5 m clearance + 0.45 half size */

static void bridges_init(void)
{
    const RtPath *p = s_path;
    const float bw = s_a1 ? ART_BALLAST_M_ACROSS * 0.5f : 2.0f;
    int t, ncol = 0, nabut = 0;
    u32 nv = p->n_vpt;
    s_vBr = (u8 *)calloc(nv + 1, 1);
    s_vT = (u16 *)malloc(sizeof(u16) * (nv + 1));
    s_vH = (int *)malloc(sizeof(int) * GRID_SZ);
    s_vN = (int *)malloc(sizeof(int) * (nv + 1));
    s_nBrSpan = (int)(p->length_mm / 60000) + 2;
    s_spanBr = (u8 *)calloc((size_t)s_nBrSpan, 1);
    if (s_cellFly) free(s_cellFly);
    s_cellFly = (u8 *)calloc((size_t)s_ncell + 1, 1);
    s_vWall = (u8 *)malloc((size_t)nv * 2 + 2);
    if (!s_vBr || !s_vT || !s_vH || !s_vN || !s_spanBr || !s_vWall) goto done;
    {   /* embankment walls of raised tracks: keep 2.5 m from our centreline (a ramp beside our track) */
        u32 j;
        for (j = 0; j < nv; j++) {
            int sd;
            for (sd = 0; sd < 2; sd++) {
                float w = bw + 0.3f, lat = s_vLat[j], dot, orx, orz, ad;
                s_vWall[j * 2 + sd] = (u8)e_ftoi(w * 10.0f + 0.5f);
                if (s_vS[j] < 0 || s_vDz[j] < 0.3f || (float)fabs(lat) > 12.0f) continue;
                path_right(s_vS[j], &orx, &orz);
                dot = s_vRx[j] * orx + s_vRz[j] * orz;      /* + = the raised track runs our way */
                if ((sd ? 1.0f : -1.0f) * dot * lat >= 0.0f) continue;  /* the outer side, away from us */
                ad = E_MAXF((float)fabs(dot), 0.3f);
                if ((float)fabs(lat) - w * ad >= 2.5f) continue;        /* already clear of our envelope */
                w = ((float)fabs(lat) - 2.5f) / ad;
                s_vWall[j * 2 + sd] = (u8)(w < 0.9f ? 0 : e_ftoi(w * 10.0f + 0.5f));
            }
        }
    }
    for (t = 0; t < GRID_SZ; t++) s_vH[t] = -1;
    for (t = 0; t < (int)p->n_vtrack; t++) {
        const RtVisTrack *T = &p->vtrack[t];
        u32 j;
        for (j = T->first_pt; j < T->first_pt + T->n_pt && j < nv; j++) {
            u32 k = grid_key((int)floor(p->vpt[j].x / GRID_M), (int)floor(p->vpt[j].y / GRID_M));
            s_vT[j] = (u16)t;
            s_vN[j] = s_vH[k];
            s_vH[k] = (int)j;
        }
    }
    for (t = 0; t < (int)p->n_vtrack; t++) {
        const RtVisTrack *T = &p->vtrack[t];
        int a = (int)T->first_pt, n = (int)T->n_pt, j, jb;
        if (a < 0 || n < 2 || (u32)(a + n) > nv) continue;
        /* 1. bridge segments */
        for (j = a; j < a + n - 1; j++) {
            const RtVisPoint *A = &p->vpt[j], *B = &p->vpt[j + 1];
            float len = s_vCum[j + 1] - s_vCum[j], minD = 1e30f, minC = 99.0f;
            int k, ns;
            if (E_MAXF(s_vDz[j], s_vDz[j + 1]) < 4.5f || (s_vS[j] < 0 && s_vS[j + 1] < 0)) continue;
            ns = (int)(len / 2.0f) + 1;
            for (k = 0; k <= ns; k++) {
                float f = (float)k / (float)ns, c, d;
                d = lower_dist(A->x + (B->x - A->x) * f, A->y + (B->y - A->y) * f, A->z + (B->z - A->z) * f, t, &c);
                if (d < minD) minD = d;
                if (d < BR_R && c < minC) minC = c;
            }
            if (minD < BR_R) {
                float T = E_CLAMP(minC - 6.3f, 0.45f, 1.2f);
                s_vBr[j] = (u8)E_CLAMP(e_ftoi(T * 10.0f + 0.5f), 1, 12);
                s_nBrSeg++;
                {   /* over our own track: no catenary mast under the deck within 20 m */
                    float la = s_vLat[j], lb = s_vLat[j + 1];
                    if (s_vS[j] >= 0 && s_vS[j + 1] >= 0 && (la * lb <= 0.0f || E_MINF((float)fabs(la), (float)fabs(lb)) < BR_R)) {
                        s32 sm = (s_vS[j] + s_vS[j + 1]) / 2;
                        int q;
                        for (q = (int)((sm - 20000) / 60000); q <= (int)((sm + 20000) / 60000) + 1; q++)
                            if (q >= 0 && q < s_nBrSpan && (q * 60000 - sm < 20000 && sm - q * 60000 < 20000)) s_spanBr[q] = 1;
                        q = (int)(sm / CELL_MM);
                        if (s_cellFly && q >= 0 && q < s_ncell) s_cellFly[q] = 1;
                    }
                }
            }
        }
        /* 2. per run of bridge segments: abutment faces + columns clear of every track below */
        for (j = a; j < a + n - 1; j = jb + 1) {
            enum { NC = 600 };
            static u8 ok[NC];
            float c0, c1, Td = 1.0f, x, y, z, ax, ay, len;
            int side, nc, i, hint;
            s32 sp;
            jb = j;
            if (!s_vBr[j]) continue;
            while (jb + 1 < a + n - 1 && s_vBr[jb + 1]) jb++;
            for (i = j; i <= jb; i++) if ((float)s_vBr[i] * 0.1f < Td) Td = (float)s_vBr[i] * 0.1f;
            c0 = s_vCum[j];
            c1 = s_vCum[jb + 1];
            for (side = 0; side < 2; side++) {              /* abutment faces where the walls resume */
                int pj = side ? jb + 1 : j;
                int wallNext = side ? (jb + 1 < a + n - 1 && s_vDz[jb + 1] > 1.2f) : (j > a && s_vDz[j] > 1.2f);
                const RtVisPoint *P = &p->vpt[pj];
                s32 ps = s_vS[pj];
                if (!wallNext || ps < 0) continue;
                ax = -s_vRz[pj]; ay = s_vRx[pj];                /* along = forward (right rotated back) */
                pier_add(P->x, P->y, rt_path_height(p, ps) - 0.65f, P->z - Td, ax, ay, bw + 0.3f, ps, 1);
                nabut++;
            }
            len = c1 - c0;
            nc = (int)(len - 2.0f);
            if (nc < 1) continue;
            if (nc > NC) nc = NC;
            for (side = -1; side <= 1; side += 2) {
                float last = c0;
                int prevOk = 1;
                hint = j;
                for (i = 0; i < nc; i++) {                  /* candidates every metre, 1.5 m in from the run ends */
                    float c = c0 + 1.5f + (float)i * (len - 3.0f) / (float)(nc > 1 ? nc - 1 : 1), cl;
                    trk_at(a, n, &hint, c, &x, &y, &z, &sp);
                    x += s_vRx[hint] * (float)side * (bw - 0.4f);
                    y += s_vRz[hint] * (float)side * (bw - 0.4f);
                    ok[i] = (u8)(lower_dist(x, y, z, t, &cl) >= COL_CLEAR);
                }
                for (i = 0; i < nc; i++) {
                    float c = c0 + 1.5f + (float)i * (len - 3.0f) / (float)(nc > 1 ? nc - 1 : 1);
                    int place = 0;
                    if (!ok[i]) { prevOk = 0; continue; }
                    if (!prevOk) place = 1;                     /* first spot after the clearance of a track below */
                    else if (i + 1 < nc && !ok[i + 1]) place = 1;   /* last spot before one */
                    else if (c - last >= 22.0f && c1 - c >= 8.0f) place = 1;
                    prevOk = 1;
                    if (!place || c - last < 3.0f) continue;
                    hint = j;
                    trk_at(a, n, &hint, c, &x, &y, &z, &sp);
                    ax = -s_vRz[hint]; ay = s_vRx[hint];
                    x += s_vRx[hint] * (float)side * (bw - 0.4f);
                    y += s_vRz[hint] * (float)side * (bw - 0.4f);
                    if (sp < 0) continue;
                    pier_add(x, y, rt_path_height(p, sp) - 0.65f, z - Td, ax, ay, 0.45f, sp, 0);
                    ncol++;
                    last = c;
                }
            }
        }
    }
done:
    if (s_vH) free(s_vH);
    if (s_vN) free(s_vN);
    s_vH = s_vN = NULL;
    log_printf(LOG_INFO, "vtrk: overpasses bridge_segments=%d columns=%d abutments=%d", s_nBrSeg, ncol, nabut);
}


static void vtrk_init(void)
{
    const RtPath *p = s_path;
    int *head = NULL, *next = NULL, i, t, nfar = 0, nnb = 0;
    u32 nv = p->n_vpt;
    vtrk_free();
    if (!p->n_vtrack || !nv || !p->vtrack || !p->vpt) return;
    s_vRx = (float *)malloc(sizeof(float) * nv);
    s_vRz = (float *)malloc(sizeof(float) * nv);
    s_vCum = (float *)malloc(sizeof(float) * nv);
    s_vLat = (float *)malloc(sizeof(float) * nv);
    s_vDz = (float *)malloc(sizeof(float) * nv);
    s_vS = (s32 *)malloc(sizeof(s32) * nv);
    s_vch = (VChunk *)malloc(sizeof(VChunk) * (nv + p->n_vtrack + 4));
    head = (int *)malloc(sizeof(int) * GRID_SZ);
    next = (int *)malloc(sizeof(int) * (p->n_geo + 1));
    if (!s_vRx || !s_vRz || !s_vCum || !s_vLat || !s_vDz || !s_vS || !s_vch || !head || !next) {
        log_printf(LOG_ERR, "err: vtrk alloc");
        vtrk_free();
        if (head) free(head);
        if (next) free(next);
        return;
    }
    /* path geometry grid */
    for (i = 0; i < GRID_SZ; i++) head[i] = -1;
    for (i = 0; i < (int)p->n_geo; i++) {
        u32 k = grid_key((int)floor(p->geo[i].x / GRID_M), (int)floor(p->geo[i].y / GRID_M));
        next[i] = head[k];
        head[k] = i;
    }
    for (t = 0; t < (int)p->n_vtrack; t++) {
        const RtVisTrack *T = &p->vtrack[t];
        int a = (int)T->first_pt, n = (int)T->n_pt, j;
        float cum = 0.0f;
        if (a < 0 || n < 2 || (u32)(a + n) > nv) continue;
        for (j = 0; j < n; j++) {
            const RtVisPoint *q = &p->vpt[a + j];
            const RtVisPoint *q0 = &p->vpt[a + (j > 0 ? j - 1 : 0)], *q1 = &p->vpt[a + (j < n - 1 ? j + 1 : n - 1)];
            float dx = q1->x - q0->x, dn = q1->y - q0->y, l = (float)sqrt(dx * dx + dn * dn);
            int ix = (int)floor(q->x / GRID_M), iy = (int)floor(q->y / GRID_M), gx, gy, best = -1;
            float bd = 1e30f;
            if (j > 0) {
                const RtVisPoint *qp = &p->vpt[a + j - 1];
                float ex = q->x - qp->x, en = q->y - qp->y;
                cum += (float)sqrt(ex * ex + en * en);
            }
            s_vCum[a + j] = cum;
            if (l < 1e-3f) l = 1.0f;
            s_vRx[a + j] = dn / l;                       /* forward (east, north) -> right (north, -east) */
            s_vRz[a + j] = -dx / l;
            for (gy = iy - 1; gy <= iy + 1; gy++)
                for (gx = ix - 1; gx <= ix + 1; gx++) {
                    int g;
                    for (g = head[grid_key(gx, gy)]; g >= 0; g = next[g]) {
                        float ddx = p->geo[g].x - q->x, ddy = p->geo[g].y - q->y, d2 = ddx * ddx + ddy * ddy;
                        if (d2 < bd) { bd = d2; best = g; }
                    }
                }
            s_vS[a + j] = -1;
            s_vLat[a + j] = 0.0f;
            s_vDz[a + j] = 0.0f;
            if (best < 0 || bd > 110.0f * 110.0f) { nfar++; continue; }
            {   /* project on the better of the two segments around the nearest geo point */
                int g0 = best > 0 ? best - 1 : 0, g1 = best < (int)p->n_geo - 1 ? best : (int)p->n_geo - 2, g, bg = best;
                float bt = 0.0f, bdd = 1e30f, blat = 0.0f;
                for (g = g0; g <= g1 && g >= 0; g++) {
                    const RtGeoPoint *A = &p->geo[g], *B = &p->geo[g + 1];
                    float sx = B->x - A->x, sy = B->y - A->y, ll = sx * sx + sy * sy, tt, px, py, d2, sl;
                    if (ll < 1e-6f) continue;
                    tt = ((q->x - A->x) * sx + (q->y - A->y) * sy) / ll;
                    tt = E_CLAMP(tt, 0.0f, 1.0f);
                    px = A->x + sx * tt - q->x;
                    py = A->y + sy * tt - q->y;
                    d2 = px * px + py * py;
                    if (d2 < bdd) {
                        sl = (float)sqrt(ll);
                        bdd = d2; bt = tt; bg = g;
                        blat = ((q->x - A->x) * (sy / sl) - (q->y - A->y) * (sx / sl));   /* right of the path + */
                    }
                }
                s_vS[a + j] = p->geo[bg].s + (s32)((float)(p->geo[bg + 1 < (int)p->n_geo ? bg + 1 : bg].s - p->geo[bg].s) * bt);
                s_vLat[a + j] = blat;
                s_vDz[a + j] = q->z - rt_path_height(p, s_vS[a + j]);
            }
        }
    }
    s_gH = head;                         /* T14: the geo grid also serves the overpass analysis below */
    s_gN = next;
    /* band per cell, electrified neighbours per span */
    s_nspan = (int)(p->length_mm / 60000) + 2;
    s_spanNb = (s8 *)calloc((size_t)s_nspan * 2, 1);
    for (t = 0; t < (int)p->n_vtrack; t++) {
        const RtVisTrack *T = &p->vtrack[t];
        int a = (int)T->first_pt, n = (int)T->n_pt, j;
        if (a < 0 || n < 2 || (u32)(a + n) > nv) continue;
        for (j = 0; j < n; j++) {
            s32 s = s_vS[a + j];
            float lat = s_vLat[a + j], al = lat < 0.0f ? -lat : lat;
            int c, k;
            if (s < 0) continue;
            c = (int)(s / CELL_MM);
            if (c >= 0 && c < s_ncell && al < 120.0f) {
                int e = (int)(al + 3.5f), sd = lat > 0.0f ? 0 : 1;
                if (e > 255) e = 255;
                if (s_band[c * 2 + sd] < e) s_band[c * 2 + sd] = (u8)e;
            }
            k = (int)((s + 30000) / 60000);
            if (T->electrified && s_spanNb && k < s_nspan && al > 2.5f && al < 8.0f && (s - k * 60000 < 8000 && k * 60000 - s < 8000)) {
                int v = (int)(al * 10.0f + 0.5f), sd = lat > 0.0f ? 0 : 1;
                if (v > 127) v = 127;
                if (s_spanNb[k * 2 + sd] == 0 || s_spanNb[k * 2 + sd] > v) { s_spanNb[k * 2 + sd] = (s8)v; nnb++; }
            }
        }
    }
    /* chunks */
    s_nvch = 0;
    for (t = 0; t < (int)p->n_vtrack; t++) {
        const RtVisTrack *T = &p->vtrack[t];
        int a = (int)T->first_pt, n = (int)T->n_pt, p0;
        if (a < 0 || n < 2 || (u32)(a + n) > nv) continue;
        for (p0 = a; p0 < a + n - 1; ) {
            VChunk *C = &s_vch[s_nvch++];
            int p1 = p0 + 1, j;
            while (p1 < a + n - 1 && p1 - p0 < 16 && s_vCum[p1] - s_vCum[p0] < 90.0f) p1++;
            float x0 = 1e30f, x1 = -1e30f, y0 = 1e30f, y1 = -1e30f, z0 = 1e30f, z1 = -1e30f, dx, dy, dz;
            C->t = t; C->p0 = p0; C->p1 = p1;
            C->smin = 0x7FFFFFFF; C->smax = -1;
            C->raised = 0;
            for (j = p0; j <= p1; j++) {
                const RtVisPoint *q = &p->vpt[j];
                if (q->x < x0) x0 = q->x;
                if (q->x > x1) x1 = q->x;
                if (q->y < y0) y0 = q->y;
                if (q->y > y1) y1 = q->y;
                if (q->z < z0) z0 = q->z;
                if (q->z > z1) z1 = q->z;
                if (s_vS[j] >= 0) { if (s_vS[j] < C->smin) C->smin = s_vS[j]; if (s_vS[j] > C->smax) C->smax = s_vS[j]; }
                if (s_vDz[j] > 1.2f) C->raised = 1;
                else if (s_vDz[j] < -1.2f && !C->raised) C->raised = -1;
            }
            p0 = p1;
            if (C->smax < 0) { s_nvch--; continue; }        /* never near our path */
            C->cx = (x0 + x1) * 0.5f; C->cy = (y0 + y1) * 0.5f; C->cz = (z0 + z1) * 0.5f;
            dx = x1 - x0; dy = y1 - y0; dz = z1 - z0;
            C->r = 0.5f * (float)sqrt(dx * dx + dy * dy + dz * dz) + 4.0f;
            C->vbase = (float)floor(s_vCum[p0] / 2.4f) * 2.4f;
        }
    }
    log_printf(LOG_INFO, "vtrk: tracks=%u points=%u chunks=%d far_points=%d span_neighbours=%d", p->n_vtrack, nv, s_nvch,
               nfar, nnb);
    bridges_init();                      /* T14 */
    free(head);
    free(next);
    s_gH = s_gN = NULL;
}

static Vec3 vpt_rel(int i)
{
    const RtVisPoint *q = &s_path->vpt[i];
    const RtGeoPoint *r = &s_path->geo[s_ref];
    return v3((q->x - r->x) - s_eye.x, (q->z - r->z) - s_eye.y, (q->y - r->y) - s_eye.z);
}

static void draw_vtrk(void)
{
    const RtGeoPoint *r = &s_path->geo[s_ref];
    const float bw = s_a1 ? ART_BALLAST_M_ACROSS * 0.5f : 2.0f;
    s32 sLo = (s32)(s_eyeS * 1000.0f) - (s_outside ? (s32)(s_cfg.vtrkDist * 1000.0f) : 5000);
    s32 sHi = (s32)(s_eyeS * 1000.0f) + (s32)(s_cfg.vtrkDist * 1000.0f);
    int c, tris0 = 0;
    (void)tris0;
    if (!s_vch || !s_nvch) return;
    for (c = 0; c < s_nvch; c++) {
        const VChunk *C = &s_vch[c];
        const RtVisTrack *T = &s_path->vtrack[C->t];
        Vec3 cc, pa, pb;
        float d, dn;
        int tex, shoulders, rails, wires, ia, ib, mb, mf;
        float seg;
        if (C->smax < sLo || C->smin > sHi) continue;
        cc = v3((C->cx - r->x) - s_eye.x, (C->cz - r->z) - s_eye.y, (C->cy - r->y) - s_eye.z);
        d = v3_len(cc);
        dn = d - C->r;
        if (dn > s_cfg.vtrkDist) continue;
        if (T->kind == RT_VTRK_YARD && dn > s_cfg.vtrkDist * (g_quality ? 0.8f : 0.55f)) continue;
        if (!vis_sphere(cc, C->r + (C->raised > 0 ? 8.0f : 0.0f))) continue;
        seg = dn < 40.0f ? 0.0f : (dn < 150.0f ? 18.0f : (dn < 400.0f ? 38.0f : 78.0f));   /* points are 5-20 m apart */
        seg *= s_cfg.vtrkSeg;
        tex = dn < s_cfg.vtrkTexDist || C->raised;
        mb = C->raised ? M_BALLAST : M_VBALLAST;          /* raised / lowered tracks: with Z (not under the ground) */
        mf = C->raised ? M_FLAT : M_VFLAT;
        (void)mf;
        shoulders = dn < s_cfg.vtrkShoulderDist;
        rails = dn < s_cfg.vtrkRailDist;
        wires = T->electrified && dn < s_cfg.vtrkWireDist;
        ia = C->p0;
        pa = vpt_rel(ia);
        for (;;) {
            float ax, az, bx, bz, va, vb;
            ib = ia + 1;
            while (ib < C->p1 && s_vCum[ib + 1] - s_vCum[ia] <= seg && (!s_vBr || (s_vBr[ib] != 0) == (s_vBr[ia] != 0)))
                ib++;                                   /* T14: a skip never crosses a bridge / wall boundary */
            pb = vpt_rel(ib);
            {   /* per-segment frustum test (chunks are up to 90 m: the part beside / behind the camera is skipped) */
                Vec3 mc = v3_scale(v3_add(pa, pb), 0.5f);
                float hr = 0.5f * (s_vCum[ib] - s_vCum[ia]) + 3.5f + (C->raised > 0 ? 6.0f : 0.0f);
                if (!vis_sphere(mc, hr)) goto next_seg;
            }
            ax = s_vRx[ia]; az = s_vRz[ia]; bx = s_vRx[ib]; bz = s_vRz[ib];
            if (tex) {
                va = (s_vCum[ia] - C->vbase) / 2.4f;
                vb = (s_vCum[ib] - C->vbase) / 2.4f;
                quad(mb, vadd3(pa, ax, az, -bw, -0.2f), vadd3(pa, ax, az, bw, -0.2f), vadd3(pb, bx, bz, bw, -0.2f),
                     vadd3(pb, bx, bz, -bw, -0.2f), 0xFFF0F0F0, 0.0f, va, 1.0f, vb);
                if (C->raised > 0 && s_vBr && s_vBr[ia]) {     /* T14: bridge span over other tracks */
                    float T = (float)s_vBr[ia] * 0.1f, sd, w = bw + 0.3f, ua = s_vCum[ia] / 4.0f, ub = s_vCum[ib] / 4.0f;
                    quad(M_TUNNEL, vadd3(pa, ax, az, -w, -T), vadd3(pa, ax, az, w, -T), vadd3(pb, bx, bz, w, -T),
                         vadd3(pb, bx, bz, -w, -T), 0xFF8C8C8C, 0.0f, va * 0.6f, 1.2f, vb * 0.6f);      /* underside */
                    for (sd = -1.0f; sd <= 1.0f; sd += 2.0f) {
                        quad(M_TUNNEL, vadd3(pa, ax, az, sd * w, 0.25f), vadd3(pb, bx, bz, sd * w, 0.25f),
                             vadd3(pb, bx, bz, sd * w, -T), vadd3(pa, ax, az, sd * w, -T), 0xFFD0D0D0,
                             va * 0.6f, 0.0f, vb * 0.6f, (T + 0.25f) / 4.0f);              /* edge beam */
                        if (M_GIRDER >= 0 && dn < 400.0f)                                   /* lattice railing */
                            quad(M_GIRDER, vadd3(pa, ax, az, sd * (w - 0.05f), 1.15f), vadd3(pb, bx, bz, sd * (w - 0.05f), 1.15f),
                                 vadd3(pb, bx, bz, sd * (w - 0.05f), 0.25f), vadd3(pa, ax, az, sd * (w - 0.05f), 0.25f),
                                 0xFFFFFFFF, ua, 0.0f, ub, 1.0f);
                        else
                            quad(M_FLAT, vadd3(pa, ax, az, sd * (w - 0.05f), 1.15f), vadd3(pb, bx, bz, sd * (w - 0.05f), 1.15f),
                                 vadd3(pb, bx, bz, sd * (w - 0.05f), 1.05f), vadd3(pa, ax, az, sd * (w - 0.05f), 1.05f),
                                 0xFF404448, 0, 0, 0, 0);
                    }
                } else if (C->raised > 0) {             /* viaduct sides down to the ground (our rail - 0.65 m) */
                    float ha = -s_vDz[ia] - 0.65f, hb = -s_vDz[ib] - 0.65f, sd, wa, wb;
                    for (sd = -1.0f; sd <= 1.0f; sd += 2.0f) {
                        int k = sd > 0.0f ? 1 : 0;
                        wa = s_vWall ? (float)s_vWall[ia * 2 + k] * 0.1f : bw + 0.3f;
                        wb = s_vWall ? (float)s_vWall[ib * 2 + k] * 0.1f : bw + 0.3f;
                        if (wa <= 0.0f || wb <= 0.0f) continue;     /* T14: no wall in our track's clearance */
                        quad_c4(M_TUNNEL, vadd3(pa, ax, az, sd * wa, -0.1f), vadd3(pb, bx, bz, sd * wb, -0.1f),
                                vadd3(pb, bx, bz, sd * wb, hb), vadd3(pa, ax, az, sd * wa, ha),
                                0xFFC8C8C8, 0xFFC8C8C8, 0xFF909090, 0xFF909090, va * 0.6f, 0.0f, vb * 0.6f, (ha < hb ? -ha : -hb) / 4.0f);
                    }
                } else if (shoulders) {
                    quad_c4(mb, vadd3(pa, ax, az, bw, -0.2f), vadd3(pa, ax, az, bw + s_cfg.shoulder, -0.66f),
                            vadd3(pb, bx, bz, bw + s_cfg.shoulder, -0.66f), vadd3(pb, bx, bz, bw, -0.2f),
                            0xFFD0D0D0, 0xFFA0A0A0, 0xFFA0A0A0, 0xFFD0D0D0, 0.92f, va, 0.99f, vb);
                    quad_c4(mb, vadd3(pa, ax, az, -bw - s_cfg.shoulder, -0.66f), vadd3(pa, ax, az, -bw, -0.2f),
                            vadd3(pb, bx, bz, -bw, -0.2f), vadd3(pb, bx, bz, -bw - s_cfg.shoulder, -0.66f),
                            0xFFA0A0A0, 0xFFD0D0D0, 0xFFD0D0D0, 0xFFA0A0A0, 0.01f, va, 0.08f, vb);
                }
                if (rails) {
                    int k;
                    for (k = 0; k < 2; k++) {
                        float cl = k ? 0.7975f : -0.7975f, in = k ? -0.036f : 0.036f;
                        float ra = s_vCum[ia] - C->vbase, rb = s_vCum[ib] - C->vbase;
                        quad(M_RAILHEAD, vadd3(pa, ax, az, cl - 0.036f, 0.0f), vadd3(pa, ax, az, cl + 0.036f, 0.0f),
                             vadd3(pb, bx, bz, cl + 0.036f, 0.0f), vadd3(pb, bx, bz, cl - 0.036f, 0.0f),
                             s_a1 ? 0xFFE8E8E8 : 0xFFB4B2AE, 0.0f, ra, 1.0f, rb);
                        if (g_quality)
                            quad(M_RAILSIDE, vadd3(pa, ax, az, cl + in, 0.0f), vadd3(pa, ax, az, cl + in, -0.17f),
                                 vadd3(pb, bx, bz, cl + in, -0.17f), vadd3(pb, bx, bz, cl + in, 0.0f),
                                 s_a1 ? 0xFFFFFFFF : 0xFF4C4038, 0.0f, ra, 1.0f, rb);
                    }
                }
            } else {
                quad(M_VFLAT, vadd3(pa, ax, az, -bw - 0.3f, -0.25f), vadd3(pa, ax, az, bw + 0.3f, -0.25f),
                     vadd3(pb, bx, bz, bw + 0.3f, -0.25f), vadd3(pb, bx, bz, -bw - 0.3f, -0.25f), 0xFF6E6A62, 0, 0, 0, 0);
            }
        next_seg:
            if (ib >= C->p1) break;
            ia = ib;
            pa = pb;
        }
        if (wires) {                                    /* one span per chunk (~80 m), contact (+ messenger on high) */
            Vec3 a0 = vpt_rel(C->p0), b0 = vpt_rel(C->p1);
            float w0 = E_MAXF(0.012f, v3_len(a0) * 0.0013f), w1 = E_MAXF(0.012f, v3_len(b0) * 0.0013f);
            Vec3 ca = v3_add(a0, vup(6.0f)), cb = v3_add(b0, vup(6.0f));
            quad(M_FLAT, v3_add(ca, vup(w0)), v3_add(cb, vup(w1)), cb, ca, 0xFF282828, 0, 0, 0, 0);
            if (g_quality) {
                Vec3 ma = v3_add(a0, vup(7.2f)), mb = v3_add(b0, vup(7.2f));
                quad(M_FLAT, v3_add(ma, vup(w0)), v3_add(mb, vup(w1)), mb, ma, 0xFF323232, 0, 0, 0, 0);
            }
        }
    }
    {   /* T14: flyover columns and abutment faces */
        int i;
        for (i = 0; i < s_npier; i++) {
            const VPier *P = &s_pier[i];
            Vec3 b, cc, al, ac;
            float h, d;
            if (P->s < sLo - 60000 || P->s > sHi) continue;
            h = P->zt - P->zb;
            b = v3((P->x - r->x) - s_eye.x, (P->zb - r->z) - s_eye.y, (P->y - r->y) - s_eye.z);
            cc = v3_add(b, vup(h * 0.5f));
            d = v3_len(cc);
            if (d - h > s_cfg.vtrkDist || !vis_sphere(cc, h * 0.5f + P->w + 0.5f)) continue;
            al = v3(P->ax, 0.0f, P->ay);                /* along the deck (engine x = east, z = north) */
            ac = v3(P->ay, 0.0f, -P->ax);               /* across (right) */
            if (P->kind == 1) {
                quad(M_TUNNEL, v3_add(b, v3_add(v3_scale(ac, -P->w), vup(h))), v3_add(b, v3_add(v3_scale(ac, P->w), vup(h))),
                     v3_add(b, v3_scale(ac, P->w)), v3_add(b, v3_scale(ac, -P->w)), 0xFFB8B8B8, 0.0f, 0.0f, P->w / 2.0f, h / 4.0f);
            } else {
                Vec3 q[4];
                int k;
                q[0] = v3_add(b, v3_add(v3_scale(al, -P->w), v3_scale(ac, -P->w)));
                q[1] = v3_add(b, v3_add(v3_scale(al, P->w), v3_scale(ac, -P->w)));
                q[2] = v3_add(b, v3_add(v3_scale(al, P->w), v3_scale(ac, P->w)));
                q[3] = v3_add(b, v3_add(v3_scale(al, -P->w), v3_scale(ac, P->w)));
                for (k = 0; k < 4; k++) {
                    Vec3 e0 = q[k], e1 = q[(k + 1) & 3];
                    quad_c4(M_TUNNEL, v3_add(e0, vup(h)), v3_add(e1, vup(h)), e1, e0,
                            (k & 1) ? 0xFFC4C4C4 : 0xFFA4A4A4, (k & 1) ? 0xFFC4C4C4 : 0xFFA4A4A4,
                            (k & 1) ? 0xFF8C8C8C : 0xFF787878, (k & 1) ? 0xFF8C8C8C : 0xFF787878, 0.0f, 0.0f, 0.25f, h / 4.0f);
                }
            }
        }
    }
}

#else
#define HAVE_VTRK 0
static void vtrk_init(void) {}
static void vtrk_free(void) {}
static void draw_vtrk(void) {}
#endif

/* cell/span arrays exist with or without VTRK (zeros = no neighbouring tracks known) */
static void band_init(void)
{
    if (s_band) free(s_band);
    if (s_cellFly) free(s_cellFly);
    s_cellFly = NULL;
    if (s_spanNb) free(s_spanNb);
    if (s_spanBr) free(s_spanBr);
    s_spanBr = NULL;
    s_nBrSpan = 0;
    s_band = (u8 *)calloc((size_t)s_ncell * 2 + 2, 1);
    s_spanNb = NULL;
    s_nspan = 0;
    vtrk_init();
}

static void band_free(void)
{
    vtrk_free();
    if (s_band) free(s_band);
    if (s_cellFly) free(s_cellFly);
    s_cellFly = NULL;
    if (s_spanNb) free(s_spanNb);
    if (s_spanBr) free(s_spanBr);
    s_spanBr = NULL;
    s_nBrSpan = 0;
    s_band = NULL;
    s_spanNb = NULL;
    s_nspan = 0;
}

/* T11 tunnel: an open tube (both ends open) with the portal model at each end, facing out. Narrow tunnels use the
   portal's profile (walls +-3.3 m to 4.6 m, half-circle arch r 3.3 m: the tube continues the portal's 12 m lining);
   a tunnel with a platform or neighbouring tracks inside (Pasila: the station deck) is a wide box with a flat roof and a
   beam facade at both ends. Inside, vertex colours darken with the distance from the nearer opening. */
static void draw_tunnel(const RtObject *o, s32 v0, s32 v1)
{
    enum { NARC = 6, NP = NARC + 3 };
    const RtPath *p = s_path;
    s32 t0 = o->s, t1 = o->s + o->aux, a, b, s, step = 20000;
    float wl = 3.3f, wr = 3.3f, px[NP], py[NP], pu[NP];
    int wide, portals, np, k;
    u32 i;
    for (i = rt_path_first_obj(p, t0 - 600000 < 0 ? 0 : t0 - 600000); i < p->n_obj && p->obj[i].s < t1; i++) {
        const RtObject *q = &p->obj[i];
        if (q->type == RT_OBJ_PLATFORM && q->s + q->aux > t0) {
            if (q->flags & RT_OBJF_LEFT) wl = E_MAXF(wl, 8.5f); else wr = E_MAXF(wr, 8.5f);
        }
    }
    for (s = t0; s <= t1; s += CELL_MM) {
        float br = band_at(s, 1.0f), bl = band_at(s, -1.0f);
        if (br > 5.0f && br < 70.0f) wr = E_MAXF(wr, br + 1.0f);
        if (bl > 5.0f && bl < 70.0f) wl = E_MAXF(wl, bl + 1.0f);
    }
    wide = (wl > 3.4f || wr > 3.4f) && !s_cfg.tunnelPortal;
    portals = !wide && s_cfg.models && md_ok(MD_TUNNEL_PORTAL) && o->aux > 26000;
    if (wide) {
        px[0] = wr; py[0] = -0.65f; px[1] = wr; py[1] = 7.2f; px[2] = -wl; py[2] = 7.2f; px[3] = -wl; py[3] = -0.65f;
        np = 4;
    } else {
        px[0] = 3.3f; py[0] = -0.65f;
        for (k = 0; k <= NARC; k++) {
            px[k + 1] = 3.3f * (float)cos(E_PI * (float)k / (float)NARC);
            py[k + 1] = 4.6f + 3.3f * (float)sin(E_PI * (float)k / (float)NARC);
        }
        px[NARC + 2] = -3.3f; py[NARC + 2] = -0.65f;
        np = NARC + 3;
    }
    pu[0] = 0.0f;
    for (k = 1; k < np; k++) {
        float dx = px[k] - px[k - 1], dy = py[k] - py[k - 1];
        pu[k] = pu[k - 1] + (float)sqrt(dx * dx + dy * dy) / 4.0f;
    }
    a = t0 + (portals ? 12000 : 0);
    b = t1 - (portals ? 12000 : 0);
    if (a < v0) a = v0;
    if (b > v1) b = v1;
    for (s = a; s < b; s += step) {
        s32 s2 = s + step < b ? s + step : b, base = (s / WRAP_MM) * WRAP_MM;
        float ra, rza, rb, rzb, va = (float)(s - base) * 0.001f / 4.0f, vb = (float)(s2 - base) * 0.001f / 4.0f;
        float ea = (float)E_MINF((float)(s - t0), (float)(t1 - s)) * 0.001f, eb = (float)E_MINF((float)(s2 - t0), (float)(t1 - s2)) * 0.001f;
        float la = 0.38f + 0.5f * E_CLAMP(1.0f - ea / 45.0f, 0.0f, 1.0f), lb = 0.38f + 0.5f * E_CLAMP(1.0f - eb / 45.0f, 0.0f, 1.0f);
        int ca = e_ftoi((s_a1 ? 255.0f : 110.0f) * la), cb = e_ftoi((s_a1 ? 255.0f : 110.0f) * lb);
        u32 cola = 0xFF000000 | ((u32)ca << 16) | ((u32)ca << 8) | (u32)ca, colb = 0xFF000000 | ((u32)cb << 16) | ((u32)cb << 8) | (u32)cb;
        Vec3 pa = at_path(s, 0.0f, 0.0f, &ra, &rza), pb = at_path(s2, 0.0f, 0.0f, &rb, &rzb);
        for (k = 0; k + 1 < np; k++)
            quad_c4(M_TUNNEL, vadd3(pa, ra, rza, px[k], py[k]), vadd3(pb, rb, rzb, px[k], py[k]),
                    vadd3(pb, rb, rzb, px[k + 1], py[k + 1]), vadd3(pa, ra, rza, px[k + 1], py[k + 1]),
                    cola, colb, colb, cola, va, pu[k], vb, pu[k + 1]);
    }
    for (k = 0; k < 2; k++) {                       /* the two openings */
        s32 se = k ? t1 : t0;
        float ra, rza;
        Vec3 pe;
        if (se < v0 - 20000 || se > v1) continue;
        if (portals) { draw_tunnel_portal(se, k); continue; }
        pe = at_path(se, 0.0f, 0.0f, &ra, &rza);
        if (wide) {                                 /* beam facade over the whole width */
            quad(M_TUNNEL, vadd3(pe, ra, rza, -wl - 1.0f, 9.6f), vadd3(pe, ra, rza, wr + 1.0f, 9.6f),
                 vadd3(pe, ra, rza, wr + 1.0f, 7.2f), vadd3(pe, ra, rza, -wl - 1.0f, 7.2f), s_a1 ? 0xFFC8C8C8 : 0xFF6A6660,
                 0.0f, 0.0f, (wl + wr + 2.0f) / 4.0f, 0.6f);
        } else {                                    /* no model: a plain wall around the opening */
            u32 wc = s_a1 ? 0xFFB8B8B8 : 0xFF7A766E;
            quad(M_TUNNEL, vadd3(pe, ra, rza, -10.0f, -0.65f), vadd3(pe, ra, rza, -3.3f, -0.65f), vadd3(pe, ra, rza, -3.3f, 10.5f),
                 vadd3(pe, ra, rza, -10.0f, 10.5f), wc, 0.0f, 0.0f, 1.7f, 2.8f);
            quad(M_TUNNEL, vadd3(pe, ra, rza, 3.3f, -0.65f), vadd3(pe, ra, rza, 10.0f, -0.65f), vadd3(pe, ra, rza, 10.0f, 10.5f),
                 vadd3(pe, ra, rza, 3.3f, 10.5f), wc, 0.0f, 0.0f, 1.7f, 2.8f);
            quad(M_TUNNEL, vadd3(pe, ra, rza, -3.3f, 7.9f), vadd3(pe, ra, rza, 3.3f, 7.9f), vadd3(pe, ra, rza, 3.3f, 10.5f),
                 vadd3(pe, ra, rza, -3.3f, 10.5f), wc, 0.0f, 0.0f, 1.7f, 0.65f);
        }
    }
}
