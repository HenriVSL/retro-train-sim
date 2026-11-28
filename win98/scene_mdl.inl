/* scene_mdl.inl - T11: A3's 3D models in the track view. Included by scene.cpp (one translation unit: it uses the
   scene's batches, frame state and path helpers); listed as a dependency of obj\scene.obj in the Makefile.
   - Meshes: data/mesh/<name>_lo|_hi.msh by rata.ini [video] quality (loaded once per process, explicit "mesh/" path).
   - Drawing: every mesh part is transformed on the CPU into the scene batch of its material (texture + blend + cull),
     so hundreds of small lineside objects cost a handful of draw calls. Per object: sphere vs view frustum, LOD by
     distance with mesh_lod(.., lodScale) ([video] lodScale, default 0.7 low / 1.0 high).
   - Ghost trains: consists from the .svc ghost records (category from kind/number/length), vehicles placed on the path
     by their bogie tags (chord between the two pivots: they follow curves), Sm5 Jacobs bogies at the joints, head and
     tail lamps as glows that only show toward the camera; beyond ghostBoxDist the old textured box.
   - Signals (3D mast + head with the lamp glows at the head's lamp tags, gantries), catenary masts / portals,
     level crossings, bridges, tunnel portals, platform canopies + shelters, station buildings, houses / blocks /
     halls and (high) 3D trees: helpers called from scene.cpp's draw functions. */

enum {
    MD_SR2, MD_ED, MD_EDO, MD_SM5_END, MD_SM5_MID, MD_SM5_MIDP, MD_SM5_BOGIE, MD_SM4, MD_SM4P, MD_SM3_END, MD_SM3_MID,
    MD_SM3_MIDP, MD_SR3, MD_DR16, MD_WBOX, MD_WTANK, MD_WLOG, MD_WOPEN,
    MD_SIGHEAD_MAIN, MD_SIGHEAD_DIST, MD_SIGHEAD_COMB, MD_SIG_MAST, MD_SIG_GANTRY, MD_CAT_MAST, MD_CAT_PORTAL,
    MD_LC_POST, MD_LC_BOOM, MD_LC_SIGN, MD_BRIDGE_GIRDER, MD_BRIDGE_TRUSS, MD_TUNNEL_PORTAL, MD_CANOPY, MD_SHELTER,
    MD_STATION, MD_HOUSE_RED, MD_HOUSE_YELLOW, MD_BLOCK, MD_HALL, MD_TREE_SPRUCE, MD_TREE_PINE, MD_TREE_BIRCH,
    MD_COUNT
};
static const char *const s_mdName[MD_COUNT] = {
    "sr2", "ed", "edo", "sm5_end", "sm5_mid", "sm5_midp", "sm5_bogie", "sm4", "sm4p", "sm3_end", "sm3_mid",
    "sm3_midp", "sr3", "dr16", "wagon_box", "wagon_tank", "wagon_log", "wagon_open",
    "sighead_main", "sighead_dist", "sighead_comb", "sig_mast", "sig_gantry", "cat_mast", "cat_portal",
    "lc_post", "lc_boom", "lc_sign", "bridge_girder", "bridge_truss", "tunnel_portal", "platform_canopy", "shelter",
    "station", "house_red", "house_yellow", "block", "hall", "tree_spruce", "tree_pine", "tree_birch"
};

enum { MD_MAXPART = 16, MD_MAXLAMP = 5 };
typedef struct MdPart { int batch, first, nIdx, lo, nv; } MdPart;
typedef struct MdLamp { int bit; Vec3 pos; } MdLamp;
typedef struct Mdl {
    int    ok;
    Mesh   m;
    MdPart part[MD_MAXPART];
    Vec3   ctr;                 /* bounding sphere (box centre, half diagonal) */
    float  rad;
    float  len, bogR, bogF;     /* vehicles: coupler_f z, bogie pivots z */
    int    nlamp;               /* signal heads: lamp tags -> RT_LAMP_* bits */
    MdLamp lamp[MD_MAXLAMP];
} Mdl;

enum { GC_MAX = 40, GC_IC = 0, GC_PENDO, GC_COMMUTER, GC_FREIGHT };
typedef struct GCons { int built, n, cat; u8 md[GC_MAX]; u8 rev[GC_MAX]; } GCons;
static GCons s_gc[RT_SIG_MAX_GHOSTS];
static int   s_testGhostM;              /* -testghost (see draw_ghost_models) */
static GCons s_testGc;

static Mdl   s_md[MD_COUNT];
static int   s_mdLoaded = -1;   /* quality the meshes were loaded for (-1 = none) */
static int   s_mdOk;            /* models usable this session */
static int   s_mdTris;          /* triangles appended from models this frame */
static int   s_mdById[MD_COUNT], s_mdLast[MD_COUNT];   /* per model, this / last frame (scene_log_models) */
static float s_lodScale = 1.0f;

/* frustum (camera space: s_camR / s_camU / s_camF, eye at the origin) */
static float s_tanX, s_tanY, s_kx, s_ky, s_farZ;

static int vis_sphere(Vec3 c, float r)
{
    float z = v3_dot(c, s_camF), x, y;
    if (z < -r || z - r > s_farZ) return 0;
    x = v3_dot(c, s_camR);
    if (x < 0.0f) x = -x;
    if (x - r * s_kx > z * s_tanX) return 0;
    y = v3_dot(c, s_camU);
    if (y < 0.0f) y = -y;
    if (y - r * s_ky > z * s_tanY) return 0;
    return 1;
}

/* world matrix (row vectors): model +Z along fwd, +Y up (kept vertical unless fwd has a slope), +X = up x fwd */
static void xf_make(Mat4 *o, Vec3 pos, Vec3 fwd)
{
    Vec3 z = v3_norm(fwd), x, y;
    x = v3_norm(v3(z.z, 0.0f, -z.x));
    y = v3_cross(z, x);
    o->m[0][0] = x.x; o->m[0][1] = x.y; o->m[0][2] = x.z; o->m[0][3] = 0.0f;
    o->m[1][0] = y.x; o->m[1][1] = y.y; o->m[1][2] = y.z; o->m[1][3] = 0.0f;
    o->m[2][0] = z.x; o->m[2][1] = z.y; o->m[2][2] = z.z; o->m[2][3] = 0.0f;
    o->m[3][0] = pos.x; o->m[3][1] = pos.y; o->m[3][2] = pos.z; o->m[3][3] = 1.0f;
}

/* the scene batch for a mesh material (same texture, blend class and cull mode), created on demand */
static int mdl_batch(const RMaterial *rm)
{
    int order = rm->blend == RB_OPAQUE ? O_OPAQUE : (rm->blend == RB_ALPHATEST ? O_ALPHA : O_BLEND);
    int b;
    for (b = 0; b < s_nmat; b++)
        if (s_b[b].mat.tex0 == rm->tex0 && s_b[b].order == order && s_b[b].mat.cullNone == rm->cullNone &&
            s_b[b].mdl)
            return b;
    b = mat_add_ex(rm->tex0, order, rm->cullNone, rm->lodBias);
    if (b >= 0 && b < s_nmat) s_b[b].mdl = 1;
    return b;
}

/* A3's tunnel portal closes its 12 m lining with a black cap (z = 12): drop those triangles, our tube continues */
static void mdl_strip_cap(Mesh *m, float zCap)
{
    int k;
    for (k = 0; k < m->numParts; k++) {
        MeshPart *pt = &m->parts[k];
        const MeshLod *l = NULL;
        int L, j, o = 0;
        for (L = 0; L < m->numLods; L++)
            if (k >= m->lod[L].firstPart && k < m->lod[L].firstPart + m->lod[L].numParts) l = &m->lod[L];
        if (!l) continue;
        for (j = 0; j + 2 < pt->numIdx; j += 3) {
            u16 *t = m->idx + pt->firstIdx + j;
            const RVert1 *a = &m->verts[l->firstVert + t[0]], *b = &m->verts[l->firstVert + t[1]];
            const RVert1 *c = &m->verts[l->firstVert + t[2]];
            if (a->z > zCap && b->z > zCap && c->z > zCap) continue;
            m->idx[pt->firstIdx + o] = t[0]; m->idx[pt->firstIdx + o + 1] = t[1]; m->idx[pt->firstIdx + o + 2] = t[2];
            o += 3;
        }
        pt->numIdx = o;
    }
}

static void mdl_load_all(void)
{
    int i, n = 0, tex0 = r_tex_kb();
    char path[64];
    if (s_mdLoaded == g_quality) return;
    for (i = 0; i < MD_COUNT; i++) {
        Mdl *M = &s_md[i];
        if (M->ok) mesh_free(&M->m);
        memset(M, 0, sizeof(*M));
        e_snprintf(path, (int)sizeof(path), "mesh/%s_%s.msh", s_mdName[i], g_quality ? "hi" : "lo");
        if (!mesh_load(&M->m, path, 0)) continue;
        if (M->m.numParts > MD_MAXPART) { mesh_free(&M->m); continue; }
        M->ok = 1;
        n++;
        if (i == MD_TUNNEL_PORTAL) mdl_strip_cap(&M->m, 11.9f);
    }
    s_mdLoaded = g_quality;
    log_printf(LOG_INFO, "models: loaded %d/%d set=%s tex_kb=%d (+%d)", n, MD_COUNT, g_quality ? "hi" : "lo", r_tex_kb(),
               r_tex_kb() - tex0);
}

/* per session: part ranges, batches, bounds, tags */
static void models_init(void)
{
    int i, k, n = 0;
    mdl_load_all();
    for (i = 0; i < MD_COUNT; i++) {
        Mdl *M = &s_md[i];
        const MeshTag *t;
        Vec3 h;
        if (!M->ok) continue;
        n++;
        for (k = 0; k < M->m.numParts; k++) {
            const MeshPart *pt = &M->m.parts[k];
            MdPart *p = &M->part[k];
            int j, lo = 65535, hi = -1;
            for (j = 0; j < pt->numIdx; j++) {
                int v = M->m.idx[pt->firstIdx + j];
                if (v < lo) lo = v;
                if (v > hi) hi = v;
            }
            p->first = pt->firstIdx;
            p->nIdx = pt->numIdx;
            p->lo = lo;
            p->nv = hi >= lo ? hi - lo + 1 : 0;
            p->batch = (p->nv > 0 && p->nv < BATCH_V) ? mdl_batch(&M->m.mats[pt->mat].rm) : -1;
        }
        M->ctr = v3_scale(v3_add(M->m.box.lo, M->m.box.hi), 0.5f);
        h = v3_scale(v3_sub(M->m.box.hi, M->m.box.lo), 0.5f);
        M->rad = v3_len(h) + 0.2f;
        t = mesh_tag(&M->m, "coupler_f");
        M->len = t ? t->pos.z : M->m.box.hi.z;
        t = mesh_tag(&M->m, "bogie_r");
        M->bogR = t ? t->pos.z : M->len * 0.2f;
        t = mesh_tag(&M->m, "bogie_f");
        M->bogF = t ? t->pos.z : M->len * 0.8f;
        M->nlamp = 0;
        {
            static const char *const ln[MD_MAXLAMP] = { "lamp_g", "lamp_r", "lamp_y", "lamp_dg", "lamp_dy" };
            static const int lb[MD_MAXLAMP] = { RT_LAMP_GREEN, RT_LAMP_RED, RT_LAMP_YELLOW, RT_LAMP_D_GREEN, RT_LAMP_D_YELLOW };
            if (i == MD_SIGHEAD_MAIN || i == MD_SIGHEAD_DIST || i == MD_SIGHEAD_COMB)
                for (k = 0; k < MD_MAXLAMP; k++) {
                    t = mesh_tag(&M->m, ln[k]);
                    if (t) { M->lamp[M->nlamp].bit = lb[k]; M->lamp[M->nlamp].pos = t->pos; M->nlamp++; }
                }
        }
    }
    s_mdOk = n > 0;
    s_lodScale = s_cfg.lodScale;
    memset(s_gc, 0, sizeof(s_gc));
    memset(&s_testGc, 0, sizeof(s_testGc));
    s_testGhostM = arg_int("-testghost", 0, 0);
    log_printf(LOG_INFO, "models: session models=%d lodScale=%.2f materials=%d", n, (double)s_lodScale, s_nmat);
}

static int md_ok(int id) { return s_mdOk && s_md[id].ok; }

/* append one LOD of a model, transformed by xf (eye-relative world), into the batches */
static void mdl_append(int id, const Mat4 *xf, int lod)
{
    Mdl *M = &s_md[id];
    const Mesh *m = &M->m;
    const MeshLod *l;
    int k;
    if (lod < 0) lod = 0;
    if (lod >= m->numLods) lod = m->numLods - 1;
    l = &m->lod[lod];
    for (k = l->firstPart; k < l->firstPart + l->numParts; k++) {
        const MdPart *p = &M->part[k];
        Batch *B;
        const RVert1 *src;
        const u16 *si;
        RVert1 *o;
        u16 *x;
        int base, j;
        float m00 = xf->m[0][0], m01 = xf->m[0][1], m02 = xf->m[0][2], m10 = xf->m[1][0], m11 = xf->m[1][1];
        float m12 = xf->m[1][2], m20 = xf->m[2][0], m21 = xf->m[2][1], m22 = xf->m[2][2];
        float tx = xf->m[3][0], ty = xf->m[3][1], tz = xf->m[3][2];
        if (p->batch < 0 || p->nv <= 0) continue;
        B = &s_b[p->batch];
        if (B->nv + p->nv > BATCH_V || B->ni + p->nIdx > BATCH_V * 2) flush_full(p->batch);
        base = B->nv;
        src = m->verts + l->firstVert + p->lo;
        o = B->v + base;
        for (j = 0; j < p->nv; j++, src++, o++) {
            float vx = src->x, vy = src->y, vz = src->z;
            o->x = vx * m00 + vy * m10 + vz * m20 + tx;
            o->y = vx * m01 + vy * m11 + vz * m21 + ty;
            o->z = vx * m02 + vy * m12 + vz * m22 + tz;
            o->color = src->color;
            o->u = src->u;
            o->v = src->v;
        }
        si = m->idx + p->first;
        x = B->idx + B->ni;
        for (j = 0; j < p->nIdx; j++) x[j] = (u16)(si[j] - p->lo + base);
        B->nv += p->nv;
        B->ni += p->nIdx;
        s_mdTris += p->nIdx / 3;
        s_mdById[id] += p->nIdx / 3;
    }
}

/* culled + LOD-picked draw; returns 1 if drawn. distOut (optional) = distance of the model centre */
static int mdl_draw(int id, const Mat4 *xf, float *distOut)
{
    Mdl *M = &s_md[id];
    Vec3 c;
    float d;
    if (!s_mdOk || !M->ok) return 0;
    c = m4_mul_point(xf, M->ctr);
    d = v3_len(c);
    if (distOut) *distOut = d;
    if (!vis_sphere(c, M->rad)) return 0;
    mdl_append(id, xf, mesh_lod(&M->m, d, s_lodScale));
    return 1;
}

static Vec3 xf_point(const Mat4 *xf, Vec3 p) { return m4_mul_point(xf, p); }

/* forward (along +s) at s, horizontal, from at_path's right vector */
static Vec3 fwd_of(float rx, float rz) { return v3(-rz, 0.0f, rx); }

/* a lamp glow that only shows toward the camera (dir = the lamp's outward direction, eye-relative positions) */
static void lamp_glow(Vec3 p, Vec3 dir, u32 col, float minSize, float k)
{
    float d;
    p = v3_add(p, v3_scale(dir, 0.03f));            /* lamp tags sit on the nose surface (A5/A6 models): just in front */
    d = v3_len(p);
    if (v3_dot(dir, p) > -0.05f * d) return;        /* facing away */
    if (d < 300.0f) glow_q(M_FLAT, p, 0.2f, col, 0.0f, 0.0f, 0.0f, 0.0f);   /* the lamp itself
                                                    (an additive glow alone vanishes on a white cab front) */
    glow_q(M_GLOWW, v3_add(p, v3_scale(dir, 0.05f)), E_MAXF(minSize, d * k), col, 0.0f, 0.0f, 1.0f, 1.0f);
}

/* ---------------------------------------------------------------- ghost trains */

static int str_num(const char *s)
{
    int n = 0;
    while (*s >= '0' && *s <= '9') { n = n * 10 + (*s - '0'); s++; }
    return n;
}

static int ghost_cat(const RtSvcGhost *gh)
{
    static const char *const ic[] = { "IC", "P", "H", "HDM", "HSM", "HLV", "AE", "PYO", "MUS", "MV", "HV" };
    static const char *const fr[] = { "T", "PAI", "VET", "MUV", "TYO", "SAA", "VLI", "LIV", "RJ", "PVV", "W" };
    int num = str_num(gh->train), i, n = (int)strlen(gh->kind);
    if (!strcmp(gh->kind, "S")) return GC_PENDO;
    for (i = 0; i < (int)E_COUNT(ic); i++) if (!strcmp(gh->kind, ic[i])) return GC_IC;
    if (n == 1 && num >= 7000) return GC_COMMUTER;   /* commuter line letters (R, Z, K, T night...) */
    for (i = 0; i < (int)E_COUNT(fr); i++) if (!strcmp(gh->kind, fr[i])) return GC_FREIGHT;
    if (num >= 8000 && num <= 9999) return GC_COMMUTER;
    return gh->len_m > 250 ? GC_FREIGHT : GC_IC;
}

static void gc_add(GCons *c, int md, int rev) { if (c->n < GC_MAX) { c->md[c->n] = (u8)md; c->rev[c->n] = (u8)rev; c->n++; } }

static void ghost_build(GCons *c, const RtSvcGhost *gh)
{
    float len = (float)(gh->len_m > 0 ? gh->len_m : 150);
    u32 h = hash32((u32)str_num(gh->train) * 2654435761u + 7u);
    int k;
    memset(c, 0, sizeof(*c));
    c->built = 1;
    c->cat = ghost_cat(gh);
    switch (c->cat) {
    case GC_PENDO:
        for (k = 0; k < (len > 240.0f ? 2 : 1); k++) {
            gc_add(c, MD_SM3_END, 0); gc_add(c, MD_SM3_MID, 0); gc_add(c, MD_SM3_MIDP, 0);
            gc_add(c, MD_SM3_MID, 0); gc_add(c, MD_SM3_MID, 0); gc_add(c, MD_SM3_END, 1);
        }
        break;
    case GC_COMMUTER: {
        int n4 = e_ftoi(len / 54.4f), n5 = e_ftoi(len / 75.2f);
        float e4, e5;
        if (n4 < 1) n4 = 1;
        if (n5 < 1) n5 = 1;
        if (n4 > 4) n4 = 4;
        if (n5 > 3) n5 = 3;
        e4 = (float)fabs(len - 54.4f * (float)n4);
        e5 = (float)fabs(len - 75.2f * (float)n5);
        if (e5 <= e4 + 5.0f)
            for (k = 0; k < n5; k++) { gc_add(c, MD_SM5_END, 0); gc_add(c, MD_SM5_MID, 0); gc_add(c, MD_SM5_MIDP, 0); gc_add(c, MD_SM5_END, 1); }
        else
            for (k = 0; k < n4; k++) { gc_add(c, MD_SM4, 0); gc_add(c, MD_SM4P, 1); }
        break;
    }
    case GC_FREIGHT: {
        static const int wt[4] = { MD_WBOX, MD_WTANK, MD_WLOG, MD_WOPEN };
        float sum;
        int cur = wt[h & 3], run = 0;
        gc_add(c, (h >> 4) & 1 ? MD_DR16 : MD_SR3, 0);
        sum = 19.0f;
        while (sum < len && c->n < GC_MAX) {
            if (run <= 0) { h = hash32(h + 31u); cur = wt[h & 3]; run = 3 + (int)((h >> 8) % 6); }
            gc_add(c, cur, 0);
            run--;
            sum += cur == MD_WTANK ? 14.5f : (cur == MD_WOPEN ? 14.0f : (cur == MD_WLOG ? 19.6f : 17.6f));
        }
        break;
    }
    default: {
        int ne = e_ftoi((len - 19.0f) / 26.4f);
        if (ne < 2) ne = 2;
        if (ne > 9) ne = 9;
        gc_add(c, MD_SR2, 0);
        for (k = 0; k < ne; k++) gc_add(c, (k == ne - 1 && (h & 1)) ? MD_EDO : MD_ED, (k == ne - 1 && (h & 1)) ? 1 : 0);
        break;
    }
    }
}

static int is_sm5_joint_next(const GCons *c, int j)    /* a Jacobs bogie between vehicle j and j + 1 */
{
    int a, b;
    if (j + 1 >= c->n) return 0;
    a = c->md[j]; b = c->md[j + 1];
    if (!(a == MD_SM5_MID || a == MD_SM5_MIDP || (a == MD_SM5_END && !c->rev[j]))) return 0;
    return b == MD_SM5_MID || b == MD_SM5_MIDP || (b == MD_SM5_END && c->rev[j + 1]);
}

static Vec3 rail_at(s32 s)
{
    if (s < 0) s = 0;
    if (s > s_path->length_mm) s = s_path->length_mm;
    return v3_sub(path_rel(s), s_eye);
}

/* T14: where a consist's vehicles stand. CP_PATH = our track; CP_LANE = the opposite-direction track (LANE samples:
   lateral + height from our path, scene_trf.inl); CP_LAT = a fixed lateral offset (parked trains), height snapped to
   the nearest neighbouring track. cons_pt returns the rail-top point (eye-relative) and sets s_cpMiss when the lane
   has no sample there (the vehicle is not drawn). */
enum { CP_PATH = 0, CP_LANE, CP_LAT };
static int   s_cpMode, s_cpMiss;
static float s_consBoxD = -1.0f;            /* T14: box distance for the next draw_consist calls (< 0 = ghostBoxDist) */
static float s_consRoll;                    /* T23: body roll of the next draw_consist calls (deg, + = leans left of +s) */

/* T23: lean a vehicle body by `deg` about its long axis through a pivot 1.2 m above the rail (the tilt bolster height,
   [GUESS]); sigma = +1 when the model's +Z runs along +s (then the model's +X is the path's right), -1 when reversed */
static void xf_roll(Mat4 *xf, float deg, int sigma)
{
    float r = E_DEG2RAD(deg), c = (float)cos(r), sn = (float)sin(r) * (float)sigma, hp = 1.2f;
    Vec3 x = v3(xf->m[0][0], xf->m[0][1], xf->m[0][2]), y = v3(xf->m[1][0], xf->m[1][1], xf->m[1][2]), x2, y2;
    x2 = v3_add(v3_scale(x, c), v3_scale(y, sn));
    y2 = v3_sub(v3_scale(y, c), v3_scale(x, sn));
    xf->m[3][0] += hp * (y.x - y2.x); xf->m[3][1] += hp * (y.y - y2.y); xf->m[3][2] += hp * (y.z - y2.z);
    xf->m[0][0] = x2.x; xf->m[0][1] = x2.y; xf->m[0][2] = x2.z;
    xf->m[1][0] = y2.x; xf->m[1][1] = y2.y; xf->m[1][2] = y2.z;
}
static float s_cpLat;                       /* CP_LAT: metres, + = left (like RtObject.lateral_mm) */
static int   lane_at(s32 s, float *latLeft, float *dz);      /* scene_trf.inl */
static float snap_dz(Vec3 pRel, float maxD);                 /* scene_trf.inl: height of the nearest VTRK track */

static Vec3 cons_pt(s32 s)
{
    float lat, dz;
    Vec3 p;
    if (s_cpMode == CP_PATH) return rail_at(s);
    if (s < 0) s = 0;
    if (s > s_path->length_mm) s = s_path->length_mm;
    if (s_cpMode == CP_LANE) {
        if (!lane_at(s, &lat, &dz)) { s_cpMiss = 1; lat = 4.5f; dz = 0.0f; }
        return at_path(s, -lat, dz, NULL, NULL);
    }
    p = at_path(s, -s_cpLat, 0.0f, NULL, NULL);
    return v3_add(p, vup(snap_dz(p, 2.5f)));
}

/* the old box (sides + roof) between rail points pa -> pb for far vehicles; rearA / rearB = that end is the rear of
   the train: draw the end face + tail lights */
static void ghost_box(Vec3 pa, Vec3 pb, int rearA, int rearB)
{
    Vec3 d = v3_sub(pb, pa), rg;
    float len = v3_len(d), u1 = len / 26.0f, side;
    int k;
    if (len < 0.5f) return;
    rg = v3_norm(v3(d.z, 0.0f, -d.x));
    for (side = -1.0f; side <= 1.0f; side += 2.0f)
        quad(M_TRAINSIDE, vadd3(pa, rg.x, rg.z, side * 1.6f, 4.4f), vadd3(pb, rg.x, rg.z, side * 1.6f, 4.4f),
             vadd3(pb, rg.x, rg.z, side * 1.6f, 0.2f), vadd3(pa, rg.x, rg.z, side * 1.6f, 0.2f), s_a1 ? 0xFFFFFFFF : 0xFFE6E6E2,
             0.0f, 0.0f, u1, 1.0f);
    quad(M_FLAT, vadd3(pa, rg.x, rg.z, -1.6f, 4.4f), vadd3(pb, rg.x, rg.z, -1.6f, 4.4f), vadd3(pb, rg.x, rg.z, 1.6f, 4.4f),
         vadd3(pa, rg.x, rg.z, 1.6f, 4.4f), 0xFF8A8A88, 0, 0, 0, 0);
    for (k = 0; k < 2; k++) {
        Vec3 pe = k ? pb : pa;
        float dd = v3_len(pe);
        if (!(k ? rearB : rearA)) continue;
        if (s_sb[SB_TRAINFRONT].mat >= 0)
            rect3(&s_sb[SB_TRAINFRONT], v3_add(v3_sub(pe, v3_scale(rg, 1.6f)), vup(4.4f)), v3_scale(rg, 3.2f), vup(-4.2f), 0xFFFFFFFF);
        else
            quad(M_FLAT, vadd3(pe, rg.x, rg.z, -1.6f, 0.2f), vadd3(pe, rg.x, rg.z, 1.6f, 0.2f), vadd3(pe, rg.x, rg.z, 1.6f, 4.4f),
                 vadd3(pe, rg.x, rg.z, -1.6f, 4.4f), 0xFFD0D0CC, 0, 0, 0, 0);
        glow_q(M_GLOWW, vadd3(pe, rg.x, rg.z, -1.1f, 1.0f), E_MAXF(0.5f, dd * 0.004f), 0xFFA01010, 0, 0, 1, 1);
        glow_q(M_GLOWW, vadd3(pe, rg.x, rg.z, 1.1f, 1.0f), E_MAXF(0.5f, dd * 0.004f), 0xFFA01010, 0, 0, 1, 1);
    }
}

static void ghost_lamps(int id, const Mat4 *xf, int front, int rev)
{
    static const char *const hl[3] = { "lamp_fl", "lamp_fr", "lamp_ft" };
    static const char *const hr[3] = { "lamp_rl", "lamp_rr", "lamp_rt" };
    static const char *const tf[2] = { "tail_fl", "tail_fr" };
    static const char *const tr[2] = { "tail_rl", "tail_rr" };
    const Mesh *m = &s_md[id].m;
    const char *const *names;
    int k, n;
    u32 col;
    if (front) { names = rev ? hr : hl; n = 3; col = 0xFFFFF4D8; }
    else { names = rev ? tf : tr; n = 2; col = 0xFFD01810; }
    for (k = 0; k < n; k++) {
        const MeshTag *t = mesh_tag(m, names[k]);
        Vec3 p, d;
        if (!t) {
            if (front || k > 1) continue;
            p = xf_point(xf, v3(k ? -1.0f : 1.0f, 1.3f, rev ? s_md[id].len : 0.0f));
            d = m4_mul_dir(xf, v3(0.0f, 0.0f, rev ? 1.0f : -1.0f));
        } else {
            p = xf_point(xf, t->pos);
            d = m4_mul_dir(xf, v3_len(t->dir) > 0.1f ? t->dir : v3(0.0f, 0.0f, front ? 1.0f : -1.0f));
        }
        lamp_glow(p, d, col, front ? 0.7f : 0.5f, front ? 0.006f : 0.004f);
    }
}

/* one consist with its front at `front` (path s, mm), `len` = its length (mm). dir +1 = it faces increasing s (the
   vehicles follow behind toward lower s: ghosts, our own train, parked dir +1); dir -1 = it faces decreasing s (the
   vehicles follow toward higher s: oncoming trains, parked dir -1). Placement by s_cpMode (cons_pt). T14: any view
   range (outside cameras): vehicles outside [v0, v1] are skipped. */
static void draw_consist(const GCons *c, s32 front, s32 len, s32 v0, s32 v1, int dir)
{
    float boxD = s_consBoxD >= 0.0f ? s_consBoxD : s_cfg.ghostBoxDist;
    s32 pos = front;
    int j;
    for (j = 0; j < c->n; j++) {
        int id = c->md[j], rev = c->rev[j], last = j == c->n - 1, sigma;
        Mdl *M = &s_md[id];
        s32 L = (s32)(M->len * 1000.0f), lo, hi, s0;
        float dd;
        if (L <= 0) L = 20000;
        if (dir > 0) { hi = pos; lo = pos - L; pos = lo; }
        else { lo = pos; hi = pos + L; pos = hi; }
        if (dir > 0 ? lo < front - len - 30000 : hi > front + len + 30000) break;   /* longer than the given length */
        if (lo > v1 || hi < v0) {
            if (dir > 0 ? hi < v0 : lo > v1) break;  /* the rest is beyond the range too */
            continue;
        }
        dd = dist_ahead((lo + hi) / 2);
        s_cpMiss = 0;
        if (!M->ok || dd > boxD) {
            s32 a = lo < v0 ? v0 : lo, b = hi > v1 ? v1 : hi;
            Vec3 pa = cons_pt(a), pb = cons_pt(b);
            if (!s_cpMiss) ghost_box(pa, pb, last && dir > 0 && lo >= v0, last && dir < 0 && hi <= v1);
        } else {
            s32 zr = (s32)(M->bogR * 1000.0f), zf = (s32)(M->bogF * 1000.0f);
            Vec3 pr, pf, d, org;
            Mat4 xf;
            sigma = dir * (rev ? -1 : 1);           /* model +Z along +s (1) or -s (-1) */
            s0 = sigma > 0 ? lo : hi;               /* model origin (z = 0) */
            pr = cons_pt(s0 + sigma * zr);
            pf = cons_pt(s0 + sigma * zf);
            if (s_cpMiss) continue;
            d = v3_sub(pf, pr);
            if (v3_len(d) < 0.5f) { float rx, rz; at_path(s0, 0.0f, 0.0f, &rx, &rz); d = v3_scale(fwd_of(rx, rz), (float)sigma); }
            d = v3_norm(d);
            org = v3_sub(pr, v3_scale(d, M->bogR));
            xf_make(&xf, org, d);
            if (s_consRoll > 0.05f || s_consRoll < -0.05f) xf_roll(&xf, s_consRoll, sigma);
            if (mdl_draw(id, &xf, NULL)) {
                if (j == 0) ghost_lamps(id, &xf, 1, rev);
                if (last) ghost_lamps(id, &xf, 0, rev);
            }
            if (is_sm5_joint_next(c, j) && md_ok(MD_SM5_BOGIE) && dd < 200.0f) {
                s32 sj = dir > 0 ? lo : hi;         /* the joint between this car and the next one */
                Vec3 pj = cons_pt(sj), pj2 = cons_pt(sj - 2000);
                xf_make(&xf, pj, v3_sub(pj, pj2));
                mdl_draw(MD_SM5_BOGIE, &xf, NULL);
            }
        }
    }
}

/* test switch (benches, screenshots): -testghost M [-testghostkind IC|S|R|T] [-testghostlen L] draws a consist whose
   rear stays M metres ahead of the cab (no timetabled ghost comes that close in the three services) */
static void draw_ghost_models(const Game *g, s32 v0, s32 v1)
{
    int i, n = sim_ghost_count(g->sim);
    for (i = 0; i < n && i < RT_SIG_MAX_GHOSTS; i++) {
        GCons *c = &s_gc[i];
        s32 front, len;
        if (!sim_ghost(g->sim, i, &front, &len)) continue;
        if (front < v0 || front - len > v1) continue;
        if (!c->built) {
            if (g->have_svc && i < (int)g->svc.n_ghost) ghost_build(c, &g->svc.ghost[i]);
            else { RtSvcGhost tmp; memset(&tmp, 0, sizeof(tmp)); tmp.len_m = len / 1000; e_strlcpy(tmp.kind, "IC", 12); ghost_build(c, &tmp); }
        }
        s_cpMode = CP_PATH;
        draw_consist(c, front, len, v0, v1, 1);
    }
    if (s_testGhostM > 0) {
        if (!s_testGc.built) {
            RtSvcGhost t;
            memset(&t, 0, sizeof(t));
            e_strlcpy(t.kind, arg_str("-testghostkind", 0, "IC"), (int)sizeof(t.kind));
            e_strlcpy(t.train, arg_str("-testghostnum", 0, "1"), (int)sizeof(t.train));
            t.len_m = arg_int("-testghostlen", 0, 150);
            ghost_build(&s_testGc, &t);
            log_printf(LOG_INFO, "scene: test ghost %s %d m, %d vehicles, %d m ahead", t.kind, (int)t.len_m, s_testGc.n, s_testGhostM);
        }
        {
            s32 rear = (s32)(s_eyeS * 1000.0f) + s_testGhostM * 1000, len = arg_int("-testghostlen", 0, 150) * 1000;
            s_cpMode = CP_PATH;
            draw_consist(&s_testGc, rear + len, len + 40000, v0, v1, 1);
        }
    }
}

/* ---------------------------------------------------------------- signals (3D) */
/* returns 0 when the models are missing (caller draws the sprite signal) */
static int draw_signal3d(const Game *g, u32 idx, Vec3 base, float rx, float rz, float d)
{
    const RtObject *o = &s_path->obj[idx];
    int back = (o->flags & RT_OBJF_BACKSIDE) != 0, head, lit, i;
    Vec3 f = fwd_of(rx, rz), face, hp;
    Mat4 xf, hx;
    const MeshTag *t;
    float fade;
    head = o->type == RT_OBJ_SIG_DISTANT ? MD_SIGHEAD_DIST : (o->type == RT_OBJ_SIG_MAIN ? MD_SIGHEAD_MAIN : MD_SIGHEAD_COMB);
    if (!md_ok(head) || !md_ok(MD_SIG_MAST)) return 0;
    face = back ? f : v3_scale(f, -1.0f);               /* the side the lamps face */
    if ((o->flags & RT_OBJF_GANTRY) && md_ok(MD_SIG_GANTRY)) {
        /* gantry: its head_1 (x = +2.25 m, right) over the signal's track: the signal stands 2.8 m beside it */
        float side = (o->flags & RT_OBJF_LEFT) ? 1.0f : -1.0f;
        Vec3 trk = vadd3(base, rx, rz, side * 2.8f, 0.0f), org;
        org = vadd3(trk, rx, rz, back ? 2.25f : -2.25f, 0.0f);
        xf_make(&xf, org, back ? v3_scale(f, -1.0f) : f);
        mdl_draw(MD_SIG_GANTRY, &xf, NULL);
        t = mesh_tag(&s_md[MD_SIG_GANTRY].m, "head_1");
        hp = xf_point(&xf, t ? t->pos : v3(2.25f, 8.6f, -0.47f));
    } else {
        xf_make(&xf, base, back ? v3_scale(f, -1.0f) : f);
        mdl_draw(MD_SIG_MAST, &xf, NULL);
        t = mesh_tag(&s_md[MD_SIG_MAST].m, "head");
        hp = xf_point(&xf, t ? t->pos : v3(0.0f, 4.95f, -0.12f));
    }
    xf_make(&hx, hp, back ? v3_scale(f, -1.0f) : f);
    if (!mdl_draw(head, &hx, NULL) || back) return 1;
    lit = rt_signal_lamps(sim_signal_aspect(g->sim, idx));
    fade = 1.0f - 0.5f * E_CLAMP(d / 1500.0f, 0.0f, 1.0f);
    for (i = 0; i < s_md[head].nlamp; i++) {
        const MdLamp *L = &s_md[head].lamp[i];
        const ArtRect *lens, *gl;
        S3 ls, gs;
        Vec3 c, rg;
        float r = (L->bit & (RT_LAMP_D_GREEN | RT_LAMP_D_YELLOW)) ? 0.14f : 0.16f;
        u32 col;
        int fi;
        if (!(lit & L->bit)) continue;
        c = v3_add(xf_point(&hx, L->pos), v3_scale(face, 0.02f));
        rg = v3(face.z, 0.0f, -face.x);                 /* right as seen from the lamp's front: up x face */
        rg = v3_scale(rg, -1.0f);
        if (L->bit & RT_LAMP_RED) { lens = &ART_SIGNALS_LENS_RED; gl = &ART_SIGNALS_GLOW_RED; col = 0xFFFF2814; }
        else if (L->bit & (RT_LAMP_GREEN | RT_LAMP_D_GREEN)) { lens = &ART_SIGNALS_LENS_GREEN; gl = &ART_SIGNALS_GLOW_GREEN; col = 0xFF30FF70; }
        else { lens = &ART_SIGNALS_LENS_YELLOW; gl = &ART_SIGNALS_GLOW_YELLOW; col = 0xFFFFC828; }
        fi = e_ftoi(fade * 255.0f);
        if (s_sig.ok) {
            sheet_s3(&s_sig, &s_matSigTile, lens, &ls);
            rect3(&ls, v3_add(v3_sub(c, v3_scale(rg, r)), vup(r)), v3_scale(rg, 2.0f * r), vup(-2.0f * r), 0xFFFFFFFF);
            sheet_s3(&s_sig, &s_matSigTile, gl, &gs);
            glow_q(s_matSigAdd, v3_add(c, v3_scale(face, 0.06f)), E_MAXF(r * 7.0f, d * 0.0085f),
                   0xFF000000 | ((u32)fi << 16) | ((u32)fi << 8) | (u32)fi, gs.u0, gs.v0, gs.u1, gs.v1);
        } else {
            plate(M_FLAT, c, rg, 2.0f * r, 2.0f * r, col);
            glow_q(M_GLOWW, v3_add(c, v3_scale(face, 0.06f)), E_MAXF(0.9f, d * 0.0075f), col, 0.0f, 0.0f, 1.0f, 1.0f);
        }
    }
    return 1;
}

/* ---------------------------------------------------------------- lineside helpers */
/* catenary: mast or portal at span s (ground point on the right, 3.4 m); nbR / nbL = electrified neighbour track
   laterals (m, right +) or 0 */
static int draw_cat_support(Vec3 base, float rx, float rz, float d, float nbR, float nbL)
{
    Mat4 xf;
    int portal = md_ok(MD_CAT_PORTAL) && d < s_cfg.portalDist;   /* far: the mast alone (4 tris) */
    if (!md_ok(MD_CAT_MAST)) return 0;
    if (nbR > 3.0f && nbR < 7.0f) base = vadd3(base, rx, rz, nbR, 0.0f);   /* right mast beyond the right neighbour */
    else if (!(nbL < -3.0f && nbL > -7.0f)) portal = 0;
    xf_make(&xf, base, fwd_of(rx, rz));
    mdl_draw(portal ? MD_CAT_PORTAL : MD_CAT_MAST, &xf, NULL);
    return 1;
}

/* level crossing furniture: 2 posts / signs per side of the track at (+-4 m, -+4 m); barriers lowered while our
   train is near (front within 700 m before .. rear past), lamps blink alternately */
static int draw_lc_models(const Game *g, const RtObject *o)
{
    const RtSimState *st = sim_state(g->sim);
    int side, barriers = o->aux != 0 && md_ok(MD_LC_POST) && md_ok(MD_LC_BOOM);
    int down = 0;
    float rx, rz;
    Vec3 cc, rg, f;
    if (!md_ok(MD_LC_SIGN) && !barriers) return 0;
    cc = at_path(o->s, 0.0f, -0.65f, &rx, &rz);
    rg = v3(rx, 0.0f, rz);
    f = fwd_of(rx, rz);
    if (barriers) {
        s32 lenmm = g->have_svc ? g->svc.len_m * 1000 : 150000;
        down = st->s_front_mm > o->s - 700000 && st->s_front_mm - lenmm < o->s + 5000;
    }
    for (side = -1; side <= 1; side += 2) {
        Vec3 pb = v3_add(v3_add(cc, v3_scale(rg, 4.0f * (float)side)), v3_scale(f, -4.0f * (float)side));
        Vec3 toTrack = v3_scale(rg, -(float)side);
        Mat4 xf;
        xf_make(&xf, pb, toTrack);                       /* faces road traffic (-Z away from the track) */
        if (barriers) {
            const MeshTag *bt = mesh_tag(&s_md[MD_LC_POST].m, "boom");
            Vec3 piv = xf_point(&xf, bt ? bt->pos : v3(0.75f, 1.0f, 0.0f));
            Mat4 bx = xf;
            if (mdl_draw(MD_LC_POST, &xf, NULL)) {
                if (!down) {                            /* raised: rotate +90 deg about the post's Z */
                    Vec3 x0 = v3(xf.m[0][0], xf.m[0][1], xf.m[0][2]), y0 = v3(xf.m[1][0], xf.m[1][1], xf.m[1][2]);
                    bx.m[0][0] = y0.x; bx.m[0][1] = y0.y; bx.m[0][2] = y0.z;
                    bx.m[1][0] = -x0.x; bx.m[1][1] = -x0.y; bx.m[1][2] = -x0.z;
                }
                bx.m[3][0] = piv.x; bx.m[3][1] = piv.y; bx.m[3][2] = piv.z;
                mdl_draw(MD_LC_BOOM, &bx, NULL);
                if (down) {
                    int ph = (int)((g->steps / 30u) & 1u);
                    const MeshTag *tl = mesh_tag(&s_md[MD_LC_POST].m, ph ? "lamp_l" : "lamp_r");
                    if (tl) lamp_glow(xf_point(&xf, tl->pos), v3_scale(toTrack, -1.0f), 0xFFFF2010, 0.5f, 0.004f);
                }
            }
        } else {
            mdl_draw(MD_LC_SIGN, &xf, NULL);
        }
    }
    return 1;
}

/* bridge sections (20 m, chained along the path); truss for long bridges */
static int draw_bridge_models(const RtObject *o, s32 v0, s32 v1)
{
    int id = o->aux > 60000 ? MD_BRIDGE_TRUSS : MD_BRIDGE_GIRDER, k, n;
    s32 start;
    if (!md_ok(id)) return 0;
    n = (int)((o->aux + 19999) / 20000);
    start = o->s + o->aux / 2 - n * 10000;
    for (k = 0; k < n; k++) {
        s32 a = start + k * 20000, b = a + 20000;
        Vec3 pa, pb;
        Mat4 xf;
        if (b < v0 || a > v1) continue;
        pa = rail_at(a);
        pb = rail_at(b);
        xf_make(&xf, pa, v3_sub(pb, pa));
        mdl_draw(id, &xf, NULL);
    }
    return 1;
}

/* tunnel portal at s: entry faces the approaching train, exit (rotated 180) faces out of the far end */
static int draw_tunnel_portal(s32 s, int exitEnd)
{
    float rx, rz;
    Vec3 p;
    Mat4 xf;
    if (!md_ok(MD_TUNNEL_PORTAL)) return 0;
    p = at_path(s, 0.0f, 0.0f, &rx, &rz);
    xf_make(&xf, p, exitEnd ? v3_scale(fwd_of(rx, rz), -1.0f) : fwd_of(rx, rz));
    mdl_draw(MD_TUNNEL_PORTAL, &xf, NULL);
    return 1;
}

/* platform: canopy sections over the middle part, two shelters; side +1 = right */
static int draw_platform_models(const RtObject *o, float side, float e, float h, s32 v0, s32 v1)
{
    s32 mid = o->s + o->aux / 2, cs0, k;
    int n, i;
    if (!md_ok(MD_CANOPY) && !md_ok(MD_SHELTER)) return 0;
    if (md_ok(MD_CANOPY)) {
        n = (int)((float)o->aux * 0.001f * s_cfg.canopyFrac / 12.0f);
        if (n < 2) n = 2;
        if (n * 12000 > o->aux) n = (int)(o->aux / 12000);
        cs0 = mid - n * 6000;
        for (i = 0; i < n; i++) {
            s32 a = cs0 + i * 12000, b = a + 12000;
            float ra, rza;
            Vec3 pa, pb;
            Mat4 xf;
            if (b < v0 || a > v1 || dist_ahead(a) > (g_quality ? s_cfg.signDist + 300.0f : 380.0f)) continue;
            if (side > 0.0f) {
                pa = at_path(a, side * e, h, &ra, &rza);
                pb = at_path(b, side * e, h, NULL, NULL);
                xf_make(&xf, pa, v3_sub(pb, pa));
            } else {                                    /* rotated 180: the section runs from b back to a */
                pa = at_path(b, side * e, h, &ra, &rza);
                pb = at_path(a, side * e, h, NULL, NULL);
                xf_make(&xf, pa, v3_sub(pb, pa));
            }
            mdl_draw(MD_CANOPY, &xf, NULL);
        }
    }
    if (md_ok(MD_SHELTER))
        for (k = 1; k <= 3; k += 2) {
            s32 s = o->s + o->aux * k / 4;
            float rr, rrz;
            Vec3 c;
            Mat4 xf;
            if (s < v0 || s > v1 || dist_ahead(s) > s_cfg.signDist) continue;
            if (s > mid - (s32)(s_cfg.canopyFrac * 0.5f * (float)o->aux) && s < mid + (s32)(s_cfg.canopyFrac * 0.5f * (float)o->aux))
                continue;                               /* under the canopy: no shelter */
            c = at_path(s, side * (e + 4.6f), h, &rr, &rrz);
            xf_make(&xf, c, v3_scale(v3(rr, 0.0f, rrz), side));   /* open side (-Z) toward the track */
            mdl_draw(MD_SHELTER, &xf, NULL);
        }
    return 1;
}

/* station building beside the platform middle, outside the band of neighbouring tracks */
static float band_at(s32 s, float side);
static void draw_station_building(const RtObject *o, float side, float e, float wd, float h, s32 v0, s32 v1)
{
    s32 s = o->s + o->aux / 2 + 20000;
    float rr, rrz, lat, bnd;
    Vec3 c;
    Mat4 xf;
    if (!md_ok(MD_STATION) || s < v0 || s > v1 || dist_ahead(s) > s_cfg.bldgDist + 400.0f) return;
    lat = e + wd + 3.0f + 5.1f;
    bnd = band_at(s, side) + 6.0f;
    if (lat < bnd) lat = bnd;
    if (lat > 90.0f) return;
    c = at_path(s, side * lat, lat < e + wd + 9.0f ? h : -0.65f, &rr, &rrz);
    xf_make(&xf, c, v3_scale(v3(rr, 0.0f, rrz), side));   /* front (-Z) toward the track */
    mdl_draw(MD_STATION, &xf, NULL);
}

/* scatter building as a model (town zone); yawJit radians; returns 0 when the model is missing */
static int draw_building(int sb, Vec3 p, float side, float rx, float rz, u32 q)
{
    static const int tbl[5] = { MD_HOUSE_RED, MD_HOUSE_YELLOW, MD_BLOCK, MD_HALL, MD_HOUSE_RED };
    int id;
    float a;
    Vec3 f;
    Mat4 xf;
    if (sb == SB_HOUSE) id = (q & 64) ? MD_HOUSE_YELLOW : MD_HOUSE_RED;
    else if (sb == SB_SHED) id = tbl[(q >> 9) & 1];
    else if (sb == SB_BLOCK) id = MD_BLOCK;
    else id = MD_HALL;
    if (!md_ok(id)) return 0;
    a = ((float)((q >> 13) & 31) - 15.5f) * 0.012f;     /* +-0.19 rad */
    f = v3_scale(v3(rx, 0.0f, rz), side);                 /* +Z away from the track: the front faces it */
    f = v3(f.x * (float)cos(a) - f.z * (float)sin(a), 0.0f, f.x * (float)sin(a) + f.z * (float)cos(a));
    xf_make(&xf, p, f);
    mdl_draw(id, &xf, NULL);
    return 1;
}

static int draw_tree3d(int sb, Vec3 p, u32 q)
{
    int id = sb == SB_PINE ? MD_TREE_PINE : (sb == SB_BIRCH ? MD_TREE_BIRCH : MD_TREE_SPRUCE);
    float a = (float)(q & 1023) * (2.0f * E_PI / 1024.0f);
    Mat4 xf;
    if (!md_ok(id)) return 0;
    xf_make(&xf, p, v3((float)cos(a), 0.0f, (float)sin(a)));
    mdl_draw(id, &xf, NULL);
    return 1;
}
