/* scene.cpp - see scene.h. Owner: T6.
   Art: A1's sheets (data/art/world.bmp, signals.bmp, signs.bmp + win98/art_rects.h). Repeating textures are copied out
   of world.bmp into their own textures; billboards too (one texture each, uv 0..1); signals.bmp and signs.bmp are
   used as mip-mapped tiles. If a sheet is missing, generated placeholders / flat colours take its place.
   Batches: one dynamic vertex array per material (texture + blend), flushed in order classes: far ground and ground
   strips (painter's order, no Z), opaque, alpha-tested, blended text, additive glows. ~30 draws per frame. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>

#include "scene.h"
#include "art.h"
#include "art_rects.h"
#include "e_prof.h"
#include "rt_signal.h"
#include "e_mesh.h"
#include "e_input.h"
#include "e_file.h"
#include "snd.h"

static void models_init(void);          /* scene_mdl.inl (T11) */
static int  in_tunnel(s32 s);           /* below (T14: used by the cameras in scene_trf.inl) */
static int  s_camMode;                  /* T14: CAM_* (scene_trf.inl) */
static int  s_camPanel;                 /* T14: [camera] panel = 1 keeps the desk in outside views */
static void band_init(void);            /* scene_trk.inl (T11) */
static void band_free(void);

/* ---------------------------------------------------------------- config */
static SceneCfg s_cfg;
const SceneCfg *scene_cfg(void) { return &s_cfg; }

static void cfg_read(void)
{
    s_cfg.drawDist  = cfg_float(g_cfg, "scene", "drawDist", 1800.0f);
    s_cfg.fogStart  = cfg_float(g_cfg, "scene", "fogStart", 250.0f);
    s_cfg.fogEnd    = cfg_float(g_cfg, "scene", "fogEnd", 1750.0f);
    s_cfg.treeDist  = cfg_float(g_cfg, "scene", "treeDist", 1000.0f);
    s_cfg.railDist  = cfg_float(g_cfg, "scene", "railDist", 500.0f);
    s_cfg.signDist  = cfg_float(g_cfg, "scene", "signDist", 700.0f);
    s_cfg.textDist  = cfg_float(g_cfg, "scene", "textDist", 250.0f);
    s_cfg.eyeHeight = cfg_float(g_cfg, "scene", "eyeHeight", 3.5f);
    s_cfg.eyeRight  = cfg_float(g_cfg, "scene", "eyeRight", 0.7f);
    s_cfg.eyeBack   = cfg_float(g_cfg, "scene", "eyeBack", 1.5f);
    s_cfg.fovDeg    = cfg_float(g_cfg, "scene", "fovDeg", 56.0f);       /* horizontal */
    s_cfg.tiltDeg   = cfg_float(g_cfg, "scene", "tiltDeg", 1.5f);       /* look down */
    s_cfg.trees     = cfg_int(g_cfg, "scene", "trees", 1);
    s_cfg.farGround = cfg_int(g_cfg, "scene", "farGround", 0);
    s_cfg.groundW   = cfg_float(g_cfg, "scene", "groundWidth", 700.0f);
    s_cfg.shoulder  = cfg_float(g_cfg, "scene", "shoulder", 0.7f);
    s_cfg.camSmooth = cfg_int(g_cfg, "scene", "camSmooth", 1);          /* T10: 0 = the T6 camera */
    s_cfg.camChord  = cfg_float(g_cfg, "scene", "camChord", 10.0f);     /* T10: heading window half length, m */
    if (s_cfg.camChord < 0.0f) s_cfg.camChord = 0.0f;
    /* T11: models + neighbouring tracks; defaults by [video] quality (low = the VM budget) */
    s_cfg.lodScale     = cfg_float(g_cfg, "video", "lodScale", g_quality ? 1.0f : 0.7f);
    if (arg_has("-lodscale")) s_cfg.lodScale = arg_float("-lodscale", 0, s_cfg.lodScale);
    if (s_cfg.lodScale < 0.1f) s_cfg.lodScale = 0.1f;
    s_cfg.models       = cfg_int(g_cfg, "scene", "models", 1);
    s_cfg.sig3dDist    = cfg_float(g_cfg, "scene", "sig3dDist", g_quality ? 300.0f : 200.0f);
    s_cfg.bldgDist     = cfg_float(g_cfg, "scene", "bldgDist", g_quality ? 700.0f : 320.0f);
    s_cfg.tree3d       = cfg_int(g_cfg, "scene", "tree3d", g_quality ? 1 : 0);
    s_cfg.canopyFrac   = cfg_float(g_cfg, "scene", "canopyFrac", g_quality ? 0.4f : 0.25f);
    s_cfg.ghostBoxDist = cfg_float(g_cfg, "scene", "ghostBoxDist", g_quality ? 1500.0f : 500.0f);
    s_cfg.vtrkDist     = cfg_float(g_cfg, "scene", "vtrkDist", g_quality ? 1600.0f : 420.0f);
    s_cfg.vtrkTexDist  = cfg_float(g_cfg, "scene", "vtrkTexDist", g_quality ? 1000.0f : 650.0f);
    s_cfg.vtrkRailDist = cfg_float(g_cfg, "scene", "vtrkRailDist", g_quality ? 250.0f : 35.0f);
    s_cfg.vtrkWireDist = cfg_float(g_cfg, "scene", "vtrkWireDist", g_quality ? 900.0f : 150.0f);
    s_cfg.vtrkShoulderDist = cfg_float(g_cfg, "scene", "vtrkShoulderDist", g_quality ? 200.0f : 0.0f);
    s_cfg.tunnelPortal = cfg_int(g_cfg, "scene", "tunnelPortal", 0);     /* 1 = always the narrow tube + portals */
    s_cfg.portalDist   = cfg_float(g_cfg, "scene", "portalDist", g_quality ? 3000.0f : 260.0f);
    s_cfg.vtrkSeg      = cfg_float(g_cfg, "scene", "vtrkSeg", g_quality ? 1.3f : 2.0f);
    /* T14: outside cameras */
    s_cfg.outDist      = cfg_float(g_cfg, "camera", "outDist", g_quality ? 1800.0f : 1200.0f);
    if (s_cfg.outDist < 700.0f) s_cfg.outDist = 700.0f;
    if (s_cfg.outDist > s_cfg.drawDist) s_cfg.outDist = s_cfg.drawDist;
    s_camPanel = cfg_int(g_cfg, "camera", "panel", 0);
    s_cfg.traffic        = cfg_int(g_cfg, "scene", "traffic", 1) && !arg_has("-notraffic");
    s_cfg.trafficLod     = cfg_float(g_cfg, "scene", "trafficLod", g_quality ? 1.0f : 0.6f);
    s_cfg.trafficBoxDist = cfg_float(g_cfg, "scene", "trafficBoxDist", g_quality ? 1500.0f : 300.0f);
    /* T23: cab camera roll (track cant for every train, the Sm3 body tilt on top) */
    s_cfg.camTilt  = cfg_int(g_cfg, "camera", "tilt", 2);
    s_cfg.cantRoll = cfg_float(g_cfg, "camera", "cantRoll", 0.5f);
    s_cfg.cantRoll = E_CLAMP(s_cfg.cantRoll, 0.0f, 1.0f);
}

/* ---------------------------------------------------------------- materials / batches */
/* O_GROUND2 (T11): neighbouring tracks' ballast, no Z, after the ground strips and before everything with Z */
enum { O_FARGROUND, O_GROUND, O_GROUND2, O_OPAQUE, O_ALPHA, O_BLEND, O_ADD, O_COUNT };
enum { MAXMAT = 96, BATCH_V = 6000 };
typedef struct Batch { RVert1 *v; u16 *idx; int nv, ni; RMaterial mat; int order; int mdl; } Batch;
static Batch s_b[MAXMAT];
static int   s_nmat, s_tris, s_qtris;
static int   s_ps[6];                         /* T11: prof sections */       /* s_qtris (T11): triangles queued by quads/tris this frame */

static int mat_add_ex(RTex tex, int order, int cullNone, int lodBias)
{
    Batch *B;
    RMaterial *m;
    if (s_nmat >= MAXMAT) return 0;
    B = &s_b[s_nmat];
    memset(B, 0, sizeof(*B));
    B->v = (RVert1 *)malloc(sizeof(RVert1) * BATCH_V);
    B->idx = (u16 *)malloc(sizeof(u16) * BATCH_V * 2);
    if (!B->v || !B->idx) return 0;
    B->order = order;
    m = &B->mat;
    m->tex0 = tex;
    m->cullNone = (u8)cullNone;
    m->lodBias = (s8)lodBias;
    m->zWrite = 1;
    m->zTest = 1;
    m->fog = 1;
    m->blend = RB_OPAQUE;
    if (order <= O_GROUND2) { m->zWrite = 0; m->zTest = 0; }
    if (order == O_ALPHA) m->blend = RB_ALPHATEST;
    if (order == O_BLEND) { m->blend = RB_BLEND; m->zWrite = 0; m->zBias = 1; }
    if (order == O_ADD) { m->blend = RB_ADD; m->zWrite = 0; m->fog = 0; }
    return s_nmat++;
}

static int mat_add(RTex tex, int order) { return mat_add_ex(tex, order, 1, 0); }

static void flush(int b)
{
    Batch *B = &s_b[b];
    if (B->ni >= 3) {
        r_set_material(&B->mat);
        r_draw_mem(RFMT_V1, B->v, B->nv, B->idx, B->ni);
        s_tris += B->ni / 3;
    }
    B->nv = B->ni = 0;
}

/* T11: the no-Z classes (ground, neighbouring ballast) must reach the screen before anything with Z: they are flushed
   right after they are built, and before any early (batch full) flush of a Z batch */
static int s_noZDone;                       /* all no-Z geometry of this frame built and flushed */
static void flush_noz_now(void)
{
    int o, b;
    for (o = O_FARGROUND; o <= O_GROUND2; o++)
        for (b = 0; b < s_nmat; b++) if (s_b[b].order == o) flush(b);
}

static void flush_noz(void)
{
    if (s_noZDone) return;
    flush_noz_now();
    s_noZDone = 1;
}

static int s_earlyFlushes;                  /* T20: flush_full calls (gallery stats) */
static void flush_full(int b)                       /* a batch is full mid-frame */
{
    s_earlyFlushes++;
    if (s_b[b].order > O_GROUND2 && !s_noZDone) flush_noz_now();   /* what is built so far goes first */
    flush(b);
}

static int reserve(int b, int nv, int ni)
{
    Batch *B = &s_b[b];
    if (B->nv + nv > BATCH_V || B->ni + ni > BATCH_V * 2) flush_full(b);
    s_qtris += ni / 3;
    B->nv += nv;
    B->ni += ni;
    return B->nv - nv;
}

static void setv(RVert1 *o, Vec3 p, u32 c, float u, float v) { o->x = p.x; o->y = p.y; o->z = p.z; o->color = c; o->u = u; o->v = v; }

/* quad a-b-c-d: uv (u0,v0) at a, (u1,v0) at b, (u1,v1) at c, (u0,v1) at d */
static void quad_c4(int b, Vec3 a, Vec3 bb, Vec3 c, Vec3 d, u32 ca, u32 cb, u32 cc, u32 cd, float u0, float v0, float u1, float v1)
{
    Batch *B;
    int i;
    u16 *x;
    if (b < 0) return;
    B = &s_b[b];
    i = reserve(b, 4, 6);
    x = B->idx + B->ni - 6;
    setv(&B->v[i], a, ca, u0, v0);
    setv(&B->v[i + 1], bb, cb, u1, v0);
    setv(&B->v[i + 2], c, cc, u1, v1);
    setv(&B->v[i + 3], d, cd, u0, v1);
    x[0] = (u16)i; x[1] = (u16)(i + 1); x[2] = (u16)(i + 2); x[3] = (u16)i; x[4] = (u16)(i + 2); x[5] = (u16)(i + 3);
}

static void quad(int b, Vec3 a, Vec3 bb, Vec3 c, Vec3 d, u32 col, float u0, float v0, float u1, float v1)
{
    quad_c4(b, a, bb, c, d, col, col, col, col, u0, v0, u1, v1);
}

static void tri(int b, Vec3 a, Vec3 bb, Vec3 c, u32 col)
{
    Batch *B = &s_b[b];
    int i = reserve(b, 3, 3);
    u16 *x = B->idx + B->ni - 3;
    setv(&B->v[i], a, col, 0.0f, 0.0f);
    setv(&B->v[i + 1], bb, col, 0.0f, 0.0f);
    setv(&B->v[i + 2], c, col, 0.0f, 0.0f);
    x[0] = (u16)i; x[1] = (u16)(i + 1); x[2] = (u16)(i + 2);
}

/* ---------------------------------------------------------------- art */
typedef struct S3 { int mat; float u0, v0, u1, v1; int w, h; } S3;   /* 3D sprite: material + uv rect */

static Sheet s_world, s_sig, s_signs;
static int   s_a1;                          /* A1 world art loaded */
static RTex  s_own[40];                     /* textures we created (freed in scene_free) */
static int   s_nown;
static Font  s_fSign;                       /* fallback 3D text (engine GDI atlas) */
static u32   s_fogRGB = 0xB4C0C6, s_skyTop = 0x4E7EBC;
static RTex  s_skyTex;

static int M_VBALLAST, M_VFLAT;            /* T11: neighbouring tracks (no Z) */
static int M_FAR, M_GROUND, M_BALLAST, M_FLAT, M_RAILHEAD, M_RAILSIDE, M_PLATTOP, M_PLATEDGE, M_PLATSIDE, M_TUNNEL,
           M_CROSSING, M_ROAD, M_TRAINSIDE, M_GIRDER, M_FOREST, M_GLOWW, M_TEXTF;
static int s_matSigTile = -1;               /* signals.bmp tile 0 (alpha) */
static int s_matSigAdd = -1;                /* signals.bmp tile 0 (additive glows) */
static int s_matSigns[16];                  /* signs.bmp tiles */
enum { SB_SPRUCE, SB_PINE, SB_BIRCH, SB_HOUSE, SB_SHED, SB_BLOCK, SB_STATION, SB_INDUSTRIAL, SB_CATMAST, SB_CATARM,
       SB_MOUTH, SB_TRAINFRONT, SB_SHELTER, SB_COUNT };
static S3 s_sb[SB_COUNT];

static RTex own(RTex t) { if (t && s_nown < E_COUNT(s_own)) s_own[s_nown++] = t; return t; }

static RTex world_tex(const ArtRect *r)
{
    return own(sheet_extract_tex(&s_world, r->x, r->y, r->w, r->h, r->w, r->h, 0));
}

static void world_sprite(S3 *s, const ArtRect *r)
{
    s->mat = mat_add(world_tex(r), O_ALPHA);
    s->u0 = 0.0f; s->v0 = 0.0f; s->u1 = 1.0f; s->v1 = 1.0f;
    s->w = r->w; s->h = r->h;
}

static int sheet_s3(const Sheet *sh, const int *tileMat, const ArtRect *r, S3 *out)
{
    float uv[4];
    int t = sheet_tile_of(sh, r->x, r->y, r->w, r->h, uv);
    if (t < 0) { memset(out, 0, sizeof(*out)); out->mat = -1; return 0; }
    out->mat = tileMat[t];
    out->u0 = uv[0]; out->v0 = uv[1]; out->u1 = uv[2]; out->v1 = uv[3];
    out->w = r->w; out->h = r->h;
    return 1;
}

static RTex make_grass(void)
{
    EImage img;
    RTex t;
    if (!img_alloc(&img, 64, 64, 0)) return 0;
    img_fill_noise(&img, 0x4C7038, 12, 11);
    img_gen_mips(&img);
    t = r_tex_create(&img, 0);
    img_free(&img);
    return own(t);
}

static RTex make_ballast(void)
{
    EImage img;
    int x, y, k;
    RTex t;
    if (!img_alloc(&img, 64, 64, 0)) return 0;
    img_fill_noise(&img, 0x77726A, 22, 7);
    for (k = 0; k < 4; k++)
        for (y = k * 16 + 5; y < k * 16 + 10; y++)
            for (x = 15; x < 49; x++) img.pix[0][y * 64 + x] = 0xFF9C988E;
    for (y = 0; y < 64; y++) { img.pix[0][y * 64 + 21] = 0xFF505050; img.pix[0][y * 64 + 42] = 0xFF505050; }
    img_gen_mips(&img);
    t = r_tex_create(&img, 0);
    img_free(&img);
    return own(t);
}

static u32 avg_rows(int y0, int y1)
{
    const ArtRect *r = &ART_WORLD_SKY;
    int x, y, n = 0;
    u32 sr = 0, sg = 0, sb = 0;
    for (y = y0; y < y1; y++)
        for (x = r->x; x < r->x + r->w; x += 4) {
            u32 p = s_world.img.pix[0][y * s_world.img.w + x];
            sr += (p >> 16) & 0xFF; sg += (p >> 8) & 0xFF; sb += p & 0xFF; n++;
        }
    if (!n) return 0x808080;
    return ((sr / n) << 16) | ((sg / n) << 8) | (sb / n);
}

static void load_art(void)
{
    int i;
    s_nmat = 0;
    s_a1 = sheet_load(&s_world, "art\\world.bmp", IMG_KEYED);
    M_FAR = mat_add(0, O_FARGROUND);
    M_GROUND = mat_add(s_a1 ? world_tex(&ART_WORLD_GRASS) : make_grass(), O_GROUND);
    M_BALLAST = mat_add(s_a1 ? world_tex(&ART_WORLD_BALLAST) : make_ballast(), O_OPAQUE);
    M_FLAT = mat_add(0, O_OPAQUE);
    M_VBALLAST = mat_add(s_b[M_BALLAST].mat.tex0, O_GROUND2);
    M_VFLAT = mat_add(0, O_GROUND2);
    for (i = 0; i < SB_COUNT; i++) s_sb[i].mat = -1;
    M_GIRDER = M_FOREST = -1;
    if (s_a1) {
        M_RAILHEAD = mat_add(world_tex(&ART_WORLD_RAIL_HEAD), O_OPAQUE);
        M_RAILSIDE = mat_add(world_tex(&ART_WORLD_RAIL_SIDE), O_OPAQUE);
        M_PLATTOP = mat_add(world_tex(&ART_WORLD_PLATFORM_TOP), O_OPAQUE);
        M_PLATEDGE = mat_add(world_tex(&ART_WORLD_PLATFORM_EDGE), O_OPAQUE);
        M_PLATSIDE = mat_add(world_tex(&ART_WORLD_PLATFORM_SIDE), O_OPAQUE);
        M_TUNNEL = mat_add(world_tex(&ART_WORLD_TUNNEL_WALL), O_OPAQUE);
        M_CROSSING = mat_add(world_tex(&ART_WORLD_CROSSING), O_OPAQUE);
        M_ROAD = mat_add(world_tex(&ART_WORLD_ROAD), O_OPAQUE);
        M_TRAINSIDE = mat_add(world_tex(&ART_WORLD_TRAIN_SIDE), O_OPAQUE);
        M_GIRDER = mat_add(world_tex(&ART_WORLD_GIRDER), O_ALPHA);
        M_FOREST = mat_add(world_tex(&ART_WORLD_FOREST_WALL), O_ALPHA);
        world_sprite(&s_sb[SB_SPRUCE], &ART_WORLD_TREE_SPRUCE);
        world_sprite(&s_sb[SB_PINE], &ART_WORLD_TREE_PINE);
        world_sprite(&s_sb[SB_BIRCH], &ART_WORLD_TREE_BIRCH);
        world_sprite(&s_sb[SB_HOUSE], &ART_WORLD_BLDG_HOUSE);
        world_sprite(&s_sb[SB_SHED], &ART_WORLD_BLDG_SHED);
        world_sprite(&s_sb[SB_BLOCK], &ART_WORLD_BLDG_BLOCK);
        world_sprite(&s_sb[SB_STATION], &ART_WORLD_BLDG_STATION);
        world_sprite(&s_sb[SB_INDUSTRIAL], &ART_WORLD_BLDG_INDUSTRIAL);
        world_sprite(&s_sb[SB_CATMAST], &ART_WORLD_CAT_MAST);
        world_sprite(&s_sb[SB_CATARM], &ART_WORLD_CAT_ARM);
        world_sprite(&s_sb[SB_MOUTH], &ART_WORLD_TUNNEL_MOUTH);
        world_sprite(&s_sb[SB_TRAINFRONT], &ART_WORLD_TRAIN_FRONT);
        world_sprite(&s_sb[SB_SHELTER], &ART_WORLD_SHELTER);
        s_skyTex = own(sheet_extract_tex(&s_world, ART_WORLD_SKY.x, ART_WORLD_SKY.y, ART_WORLD_SKY.w, ART_WORLD_SKY.h,
                                         ART_WORLD_SKY.w, ART_WORLD_SKY.h, RT_NOMIP));
        s_fogRGB = avg_rows(ART_WORLD_SKY.y + ART_WORLD_SKY.h - 6, ART_WORLD_SKY.y + ART_WORLD_SKY.h);
        s_skyTop = avg_rows(ART_WORLD_SKY.y, ART_WORLD_SKY.y + 4);
    } else {
        M_RAILHEAD = M_RAILSIDE = M_PLATTOP = M_PLATEDGE = M_PLATSIDE = M_TUNNEL = M_CROSSING = M_ROAD = M_TRAINSIDE = M_FLAT;
    }
    if (sheet_load_mip(&s_sig, "art\\signals.bmp", IMG_KEYED, 1)) {
        s_matSigTile = mat_add(s_sig.ts.t[0].tex, O_ALPHA);
        s_matSigAdd = mat_add(s_sig.ts.t[0].tex, O_ADD);
    }
    if (sheet_load_mip(&s_signs, "art\\signs.bmp", IMG_KEYED, 1))
        for (i = 0; i < s_signs.ts.n && i < 16; i++) s_matSigns[i] = mat_add(s_signs.ts.t[i].tex, O_ALPHA);
    font_create(&s_fSign, "Arial", 30, 1, 0);
    M_TEXTF = mat_add(s_fSign.tex, O_BLEND);
    M_GLOWW = mat_add(art_glow_tex(), O_ADD);
    log_printf(LOG_INFO, "scene: art a1_world=%d signals=%d signs=%d materials=%d fog=%06x sky=%06x tex_kb=%d", s_a1, s_sig.ok,
               s_signs.ok, s_nmat, s_fogRGB, s_skyTop, r_tex_kb());
}

/* ---------------------------------------------------------------- path samples */
typedef struct TSample { s32 s; s32 gi; float t; float rx, rz; } TSample;   /* right vector (engine X, Z) */
static const RtPath *s_path;
static TSample *s_ts;
static int      s_nts;
static u8      *s_zone;              /* per 20 m cell: 0 rural, 1 town, 2 nothing (tunnel / bridge) */
static int      s_ncell;
#define CELL_MM 20000
#define WRAP_MM 240000               /* texture coordinates restart every 240 m (a multiple of every tile length) */

static int geo_seg(s32 s)
{
    const RtPath *p = s_path;
    int lo = 0, hi = (int)p->n_geo - 1;
    if (p->n_geo < 2) return 0;
    if (s <= p->geo[0].s) return 0;
    if (s >= p->geo[hi].s) return hi - 1;
    while (hi - lo > 1) {
        int m = (lo + hi) / 2;
        if (p->geo[m].s <= s) lo = m; else hi = m;
    }
    return lo;
}

static float geo_t(int i, s32 s)
{
    const RtGeoPoint *a = &s_path->geo[i], *b = &s_path->geo[i + 1];
    return b->s > a->s ? (float)(s - a->s) / (float)(b->s - a->s) : 0.0f;
}

static int s_ref;                    /* frame reference geo index */

static Vec3 geo_rel(int i, float t)
{
    const RtGeoPoint *a = &s_path->geo[i], *b = &s_path->geo[i + 1], *r = &s_path->geo[s_ref];
    Vec3 v;
    v.x = (a->x - r->x) + (b->x - a->x) * t;
    v.y = (a->z - r->z) + (b->z - a->z) * t;
    v.z = (a->y - r->y) + (b->y - a->y) * t;
    return v;
}

/* T10 (after T9): positions and headings from rt_path_geo (Catmull-Rom through the re-baked ~5 m points: continuous
   position and heading), relative to the reference geo point (float metres from the bbox centre: ~4 mm resolution) */
static Vec3 path_rel(s32 s)
{
    const RtGeoPoint *r = &s_path->geo[s_ref];
    float x, y, z, h;
    Vec3 v;
    if (s_path->n_geo < 2) { int i = geo_seg(s); return geo_rel(i, geo_t(i, s)); }
    rt_path_geo(s_path, s, &x, &y, &z, &h);
    v.x = x - r->x;
    v.y = z - r->z;
    v.z = y - r->y;
    return v;
}

static float path_heading(s32 s)                  /* radians, atan2(north, east) */
{
    float x, y, z, h;
    rt_path_geo(s_path, s, &x, &y, &z, &h);
    return h;
}

static void path_right(s32 s, float *rx, float *rz)
{
    float h = path_heading(s);
    *rx = (float)sin(h);                            /* forward (cos h, sin h) in (x, z) -> right (fz, -fx) */
    *rz = -(float)cos(h);
}

int scene_init(const RtPath *p)
{
    s32 s, next;
    int cap, i;
    scene_free();
    cfg_read();
    s_path = p;
    load_art();
    cap = (int)(p->length_mm / 5000) + 16;
    s_ts = (TSample *)malloc(sizeof(TSample) * cap);
    if (!s_ts) return 0;
    s_nts = 0;
    s_ref = 0;
    s = 0;
    for (;;) {
        TSample *t = &s_ts[s_nts++];
        s32 r, step;
        t->s = s;
        t->gi = geo_seg(s);
        t->t = geo_t(t->gi, s);
        path_right(s, &t->rx, &t->rz);
        if (s >= p->length_mm || s_nts >= cap - 1) break;
        r = rt_path_radius(p, s);
        if (r < 0) r = -r;
        step = 40000;
        if (r > 0) { step = r * 25; if (step < 6000) step = 6000; if (step > 40000) step = 40000; }
        next = s + step;
        if ((s / WRAP_MM + 1) * WRAP_MM < next) next = (s / WRAP_MM + 1) * WRAP_MM;
        if (next > p->length_mm) next = p->length_mm;
        s = next;
    }
    s_ncell = (int)(p->length_mm / CELL_MM) + 1;
    s_zone = (u8 *)calloc((size_t)s_ncell, 1);
    if (!s_zone) return 0;
    for (i = 0; i < (int)p->n_station; i++) {
        int c0 = (int)((p->station[i].s_ref - 900000) / CELL_MM), c1 = (int)((p->station[i].s_ref + 900000) / CELL_MM), c;
        for (c = c0; c <= c1; c++) if (c >= 0 && c < s_ncell) s_zone[c] = 1;
    }
    for (i = 0; i < (int)p->n_obj; i++) {
        const RtObject *o = &p->obj[i];
        if (o->type == RT_OBJ_TUNNEL || o->type == RT_OBJ_BRIDGE) {
            int c0 = (int)(o->s / CELL_MM), c1 = (int)((o->s + o->aux) / CELL_MM), c;
            for (c = c0; c <= c1; c++) if (c >= 0 && c < s_ncell) s_zone[c] = 2;
        }
    }
    log_printf(LOG_INFO, "scene: samples=%d cells=%d draw=%.0f fog=%.0f..%.0f", s_nts, s_ncell, (double)s_cfg.drawDist,
               (double)s_cfg.fogStart, (double)s_cfg.fogEnd);
    band_init();                                    /* T11: neighbouring tracks (VTRK), track band per cell */
    if (s_cfg.models) models_init();
    return 1;
}

void scene_free(void)
{
    int i;
    for (i = 0; i < s_nmat; i++) {
        if (s_b[i].v) free(s_b[i].v);
        if (s_b[i].idx) free(s_b[i].idx);
        s_b[i].v = NULL; s_b[i].idx = NULL;
    }
    s_nmat = 0;
    if (s_ts) free(s_ts);
    if (s_zone) free(s_zone);
    s_ts = NULL; s_zone = NULL; s_nts = s_ncell = 0;
    band_free();
    for (i = 0; i < s_nown; i++) r_tex_free(s_own[i]);
    s_nown = 0;
    s_skyTex = 0;
    sheet_free(&s_world);
    sheet_free(&s_sig);
    sheet_free(&s_signs);
    if (s_fSign.tex) font_free(&s_fSign);
    memset(&s_fSign, 0, sizeof(s_fSign));
    s_path = NULL;
    s_matSigTile = s_matSigAdd = -1;
}

int scene_tris(void) { return s_tris; }
void scene_set_sprite_sheet(const void *sheet) { (void)sheet; }

/* ---------------------------------------------------------------- frame state + helpers */
static Vec3  s_eye;
static Vec3  s_camR, s_camU, s_camF;
static Vec3  s_camRh;                         /* T23: horizontal camera right (billboards stay upright when the cab rolls) */
static float s_roll, s_rollCant, s_rollT = -1.0f;   /* T23: cab roll this frame (deg, + = rolls left), smoothed cant part */
static float s_eyeS;                          /* the camera's path position, m (cab: the driver's eye) */
static int   s_outside;                       /* T14: an outside camera this frame (distances both ways along s) */
static int   s_viewPx = 400;                  /* T14: 3D view height this frame, screen px */

static Vec3 vadd3(Vec3 p, float rx, float rz, float lat, float up)
{
    Vec3 v;
    v.x = p.x + rx * lat;
    v.y = p.y + up;
    v.z = p.z + rz * lat;
    return v;
}

static Vec3 at_path(s32 s, float lat, float up, float *rx, float *rz)
{
    Vec3 p;
    float x, z;
    if (s_path->n_geo >= 2) {                       /* T11: one rt_path_geo call for position + heading */
        const RtGeoPoint *r = &s_path->geo[s_ref];
        float gx, gy, gz, h;
        rt_path_geo(s_path, s, &gx, &gy, &gz, &h);
        p.x = gx - r->x; p.y = gz - r->z; p.z = gy - r->y;
        x = (float)sin(h);
        z = -(float)cos(h);
    } else {
        p = path_rel(s);
        path_right(s, &x, &z);
    }
    if (rx) *rx = x;
    if (rz) *rz = z;
    p = vadd3(p, x, z, lat, up);
    return v3_sub(p, s_eye);
}

static float dist_ahead(s32 s)                    /* T14: outside cameras look both ways: |distance| along s */
{
    float d = (float)s * 0.001f - s_eyeS;
    return (s_outside && d < 0.0f) ? -d : d;
}
static Vec3 vup(float h) { return v3(0.0f, h, 0.0f); }

/* textured rectangle: top-left corner tl, spanning r (metres vector) and d (down vector) */
static void rect3(const S3 *s, Vec3 tl, Vec3 r, Vec3 d, u32 col)
{
    if (!s || s->mat < 0) return;
    quad(s->mat, tl, v3_add(tl, r), v3_add(v3_add(tl, r), d), v3_add(tl, d), col, s->u0, s->v0, s->u1, s->v1);
}

static void billboard(const S3 *s, Vec3 p, float w, float h, u32 col)
{
    rect3(s, v3_add(v3_sub(p, v3_scale(s_camRh, w * 0.5f)), vup(h)), v3_scale(s_camRh, w), vup(-h), col);
}

static void glow_q(int mat, Vec3 c, float size, u32 col, float u0, float v0, float u1, float v1)
{
    Vec3 r = v3_scale(s_camR, size * 0.5f), u = v3_scale(s_camU, size * 0.5f);
    quad(mat, v3_sub(v3_add(c, u), r), v3_add(v3_add(c, u), r), v3_sub(v3_add(c, r), u), v3_sub(v3_sub(c, r), u),
         col, u0, v0, u1, v1);
}

static void plate(int b, Vec3 c, Vec3 rgt, float w, float h, u32 col)
{
    Vec3 r = v3_scale(rgt, w * 0.5f), u = vup(h * 0.5f);
    quad(b, v3_sub(v3_add(c, u), r), v3_add(v3_add(c, u), r), v3_sub(v3_add(c, r), u), v3_sub(v3_sub(c, r), u), col,
         0.0f, 0.0f, 1.0f, 1.0f);
}

static void post(Vec3 p, float h, float w, u32 col)
{
    quad(M_FLAT, v3(p.x - w, p.y, p.z), v3(p.x + w, p.y, p.z), v3(p.x + w, p.y + h, p.z), v3(p.x - w, p.y + h, p.z), col,
         0.0f, 0.0f, 0.0f, 0.0f);
    quad(M_FLAT, v3(p.x, p.y, p.z - w), v3(p.x, p.y, p.z + w), v3(p.x, p.y + h, p.z + w), v3(p.x, p.y + h, p.z - w), col,
         0.0f, 0.0f, 0.0f, 0.0f);
}

/* fallback 3D text (engine font atlas), centred at c */
static void text3d(Vec3 c, Vec3 rgt, float h, u32 col, const char *s)
{
    const Font *f = &s_fSign;
    float k, w = 0.0f, x;
    const unsigned char *q;
    Vec3 base;
    if (!f->tex || !s || !s[0]) return;
    k = h / (float)f->height;
    for (q = (const unsigned char *)s; *q; q++) w += (float)f->adv[*q];
    x = -w * 0.5f;
    base = v3_add(c, vup(h * 0.5f));
    for (q = (const unsigned char *)s; *q; q++) {
        int ch = *q;
        if (f->gw[ch]) {
            float gx0 = (x + (float)f->ox[ch]) * k, gx1 = gx0 + (float)f->gw[ch] * k;
            float gy0 = (float)(f->gh[ch] - f->height) * 0.5f * k, gy1 = gy0 - (float)f->gh[ch] * k;
            float iw = 1.0f / (float)f->texW, ih = 1.0f / (float)f->texH;
            quad(M_TEXTF, v3_add(base, v3_add(v3_scale(rgt, gx0), vup(gy0))), v3_add(base, v3_add(v3_scale(rgt, gx1), vup(gy0))),
                 v3_add(base, v3_add(v3_scale(rgt, gx1), vup(gy1))), v3_add(base, v3_add(v3_scale(rgt, gx0), vup(gy1))), col,
                 (float)f->gu[ch] * iw, (float)f->gv[ch] * ih, (float)(f->gu[ch] + f->gw[ch]) * iw,
                 (float)(f->gv[ch] + f->gh[ch]) * ih);
        }
        x += (float)f->adv[ch];
    }
}

/* A1 sign text: glyphs of a signs.bmp font placed in sprite pixels from tl (k metres per pixel) */
static void sign_glyph(const ArtGlyph *g, Vec3 tl, Vec3 rgt, float k, float px, float py, u32 col)
{
    S3 s;
    ArtRect r;
    if (g->w <= 0) return;
    r.x = g->x; r.y = g->y; r.w = g->w; r.h = g->h;
    if (!sheet_s3(&s_signs, s_matSigns, &r, &s)) return;
    rect3(&s, v3_add(tl, v3_add(v3_scale(rgt, px * k), vup(-py * k))), v3_scale(rgt, (float)g->w * k), vup(-(float)g->h * k), col);
}

static void sign_text(const ArtGlyph *font, int capTop, int capH, const ArtRect *box, Vec3 tl, Vec3 rgt, float k,
                      u32 col, const char *str)
{
    int w = 0;
    float pen, top, kk = k;
    const unsigned char *q;
    for (q = (const unsigned char *)str; *q; q++) w += font[*q].adv;
    if (w > box->w && w > 0) kk = k;                /* too long: overflow is cut by nothing; fonts are narrow */
    pen = (float)box->x + ((float)box->w - (float)w) * 0.5f;
    top = (float)box->y + ((float)box->h - (float)capH) * 0.5f - (float)capTop;
    for (q = (const unsigned char *)str; *q; q++) {
        const ArtGlyph *g = &font[*q];
        sign_glyph(g, tl, rgt, kk, pen + (float)g->ox, top + (float)g->oy, col);
        pen += (float)g->adv;
    }
}

static void latin(const RtPath *p, int strIdx, char *out, int n)
{
    out[0] = 0;
    if (strIdx >= 0 && strIdx < (int)p->n_str) utf8_to_latin1(p->str[strIdx], out, n);
}

static void station_name(const RtPath *p, int stIdx, char *out, int n)
{
    out[0] = 0;
    if (stIdx >= 0 && stIdx < (int)p->n_station) latin(p, p->station[stIdx].name, out, n);
}

static void station_code(const RtPath *p, int stIdx, char *out, int n)
{
    out[0] = 0;
    if (stIdx >= 0 && stIdx < (int)p->n_station) latin(p, p->station[stIdx].code, out, n);
}

/* ---------------------------------------------------------------- track */
static int first_sample(s32 s)
{
    int lo = 0, hi = s_nts - 1;
    if (s <= s_ts[0].s) return 0;
    while (hi - lo > 1) {
        int m = (lo + hi) / 2;
        if (s_ts[m].s <= s) lo = m; else hi = m;
    }
    return lo;
}

static u32 hash32(u32 x)
{
    x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16;
    return x;
}

/* T11: models and neighbouring tracks (one translation unit with the scene: batches, frame state, helpers) */
#include "scene_mdl.inl"
#include "scene_trk.inl"
#include "scene_trf.inl"                    /* T14: traffic, our own train, outside cameras */
#include "scene_gal.inl"                    /* T14: rolling-stock gallery */

void scene_log_models(void)
{
    char t[512];
    int i, n = 0;
    t[0] = 0;
    for (i = 0; i < MD_COUNT; i++)
        if (s_mdLast[i] > 0 && n < 480) { e_snprintf(t + n, (int)sizeof(t) - n, " %s=%d", s_mdName[i], s_mdLast[i]); n = (int)strlen(t); }
    log_printf(LOG_INFO, "scene: model tris by model:%s", t);
}

void scene_stats(int *modelTris, int *vtrkTris)
{
    if (modelTris) *modelTris = s_mdTris;
    if (vtrkTris) *vtrkTris = s_vtrkTris;
}

static void draw_track(s32 s0, s32 s1)
{
    int i0 = first_sample(s0), i1, i;
    const float gw = s_cfg.groundW;
    const float bw = s_a1 ? ART_BALLAST_M_ACROSS * 0.5f : 2.0f;    /* ballast texture half width */
    const float gt = s_a1 ? 8.0f : 16.0f;                          /* grass tile metres */
    i1 = first_sample(s1) + 1;
    if (i1 > s_nts - 1) i1 = s_nts - 1;
    {   /* T11: ground segments merged to <= 60 m (120 m beyond 300 m): break points near -> far, drawn far -> near */
        static int br[1024];
        int nb = 0, k;
        br[nb++] = i0;
        for (i = i0 + 1; i <= i1 && nb < 1023; i++) {
            float da = dist_ahead(s_ts[br[nb - 1]].s);
            s32 lim = da < 150.0f ? 0 : (da > 300.0f ? 120000 : 60000);   /* near: every sample */
            if (i == i1 || s_ts[i + 1].s - s_ts[br[nb - 1]].s > lim) br[nb++] = i;
        }
        {   /* T14: far -> near by the distance from the camera (an outside camera has segments on both sides) */
        int lo = 0, hi = nb - 2;
        while (lo <= hi) {
            const TSample *a, *b;
            float dl = dist_ahead((s_ts[br[lo]].s + s_ts[br[lo + 1]].s) / 2), dh = dist_ahead((s_ts[br[hi]].s + s_ts[br[hi + 1]].s) / 2);
            if (dh >= dl) { k = hi--; } else { k = lo++; }
            a = &s_ts[br[k]];
            b = &s_ts[br[k + 1]];
            Vec3 pa = v3_sub(geo_rel(a->gi, a->t), s_eye), pb = v3_sub(geo_rel(b->gi, b->t), s_eye);
            s32 base = (a->s / WRAP_MM) * WRAP_MM;
            float va = (float)(a->s - base) * 0.001f / gt, vb = (float)(b->s - base) * 0.001f / gt;
            if (br[k + 1] - br[k] == 1 && dist_ahead(a->s) < 150.0f) {
                /* near: two strips from +-3 m (no fill under the track: the emulated Voodoo's fill rate counts) */
                quad(M_GROUND, vadd3(pa, a->rx, a->rz, 3.0f, -0.65f), vadd3(pa, a->rx, a->rz, gw, -0.65f),
                     vadd3(pb, b->rx, b->rz, gw, -0.65f), vadd3(pb, b->rx, b->rz, 3.0f, -0.65f), 0xFFFFFFFF, 3.0f / gt, va, gw / gt, vb);
                quad(M_GROUND, vadd3(pa, a->rx, a->rz, -gw, -0.65f), vadd3(pa, a->rx, a->rz, -3.0f, -0.65f),
                     vadd3(pb, b->rx, b->rz, -3.0f, -0.65f), vadd3(pb, b->rx, b->rz, -gw, -0.65f), 0xFFFFFFFF, -gw / gt, va, -3.0f / gt, vb);
            } else {
                quad(M_GROUND, vadd3(pa, a->rx, a->rz, -gw, -0.65f), vadd3(pa, a->rx, a->rz, gw, -0.65f),
                     vadd3(pb, b->rx, b->rz, gw, -0.65f), vadd3(pb, b->rx, b->rz, -gw, -0.65f), 0xFFFFFFFF, -gw / gt, va, gw / gt, vb);
            }
        }
        }
    }
    for (i = i0; i < i1; i++) {
        const TSample *a = &s_ts[i], *b = &s_ts[i + 1];
        Vec3 pa = v3_sub(geo_rel(a->gi, a->t), s_eye), pb = v3_sub(geo_rel(b->gi, b->t), s_eye);
        s32 base = (a->s / WRAP_MM) * WRAP_MM;
        float va = (float)(a->s - base) * 0.001f / 2.4f, vb = (float)(b->s - base) * 0.001f / 2.4f;
        float d = dist_ahead(a->s);
        quad(M_BALLAST, vadd3(pa, a->rx, a->rz, -bw, -0.2f), vadd3(pa, a->rx, a->rz, bw, -0.2f),
             vadd3(pb, b->rx, b->rz, bw, -0.2f), vadd3(pb, b->rx, b->rz, -bw, -0.2f), 0xFFFFFFFF, 0.0f, va, 1.0f, vb);
        quad_c4(M_BALLAST, vadd3(pa, a->rx, a->rz, bw, -0.2f), vadd3(pa, a->rx, a->rz, bw + s_cfg.shoulder, -0.66f),
                vadd3(pb, b->rx, b->rz, bw + s_cfg.shoulder, -0.66f), vadd3(pb, b->rx, b->rz, bw, -0.2f),
                0xFFD8D8D8, 0xFFA8A8A8, 0xFFA8A8A8, 0xFFD8D8D8, 0.92f, va, 0.99f, vb);
        quad_c4(M_BALLAST, vadd3(pa, a->rx, a->rz, -bw - s_cfg.shoulder, -0.66f), vadd3(pa, a->rx, a->rz, -bw, -0.2f),
                vadd3(pb, b->rx, b->rz, -bw, -0.2f), vadd3(pb, b->rx, b->rz, -bw - s_cfg.shoulder, -0.66f),
                0xFFA8A8A8, 0xFFD8D8D8, 0xFFD8D8D8, 0xFFA8A8A8, 0.01f, va, 0.08f, vb);
        if (d < s_cfg.railDist) {                   /* rails: head top + inner side */
            int k;
            float ra = (float)(a->s - base) * 0.001f, rb = (float)(b->s - base) * 0.001f;
            for (k = 0; k < 2; k++) {
                float c = k ? 0.7975f : -0.7975f, in = k ? -0.036f : 0.036f;
                quad(M_RAILHEAD, vadd3(pa, a->rx, a->rz, c - 0.036f, 0.0f), vadd3(pa, a->rx, a->rz, c + 0.036f, 0.0f),
                     vadd3(pb, b->rx, b->rz, c + 0.036f, 0.0f), vadd3(pb, b->rx, b->rz, c - 0.036f, 0.0f),
                     s_a1 ? 0xFFFFFFFF : 0xFFB4B2AE, 0.0f, ra, 1.0f, rb);
                quad(M_RAILSIDE, vadd3(pa, a->rx, a->rz, c + in, 0.0f), vadd3(pa, a->rx, a->rz, c + in, -0.17f),
                     vadd3(pb, b->rx, b->rz, c + in, -0.17f), vadd3(pb, b->rx, b->rz, c + in, 0.0f),
                     s_a1 ? 0xFFFFFFFF : 0xFF4C4038, 0.0f, ra, 1.0f, rb);
            }
        }
        if (M_FOREST >= 0 && d > 60.0f) {           /* distant tree line where the corridor is rural */
            int c = (int)(a->s / CELL_MM);
            if (c >= 0 && c < s_ncell && s_zone[c] == 0) {
                u32 h = hash32((u32)(a->s / 40000) + 99u);
                float side;
                for (side = -1.0f; side <= 1.0f; side += 2.0f) {
                    float lat = side * (150.0f + (float)(h % 60));
                    float ua = (float)(a->s - base) * 0.001f / 64.0f, ub = (float)(b->s - base) * 0.001f / 64.0f;
                    quad(M_FOREST, vadd3(pa, a->rx, a->rz, lat, 15.0f), vadd3(pb, b->rx, b->rz, lat, 15.0f),
                         vadd3(pb, b->rx, b->rz, lat, -0.8f), vadd3(pa, a->rx, a->rz, lat, -0.8f), 0xFFFFFFFF, ua, 0.0f, ub, 1.0f);
                    h = hash32(h);
                }
            }
        }
    }
}

static void draw_far_ground(void)
{
    int k;
    float r = s_cfg.drawDist * 1.6f, y = -s_cfg.eyeHeight - 0.9f;
    for (k = 0; k < 12; k++) {
        float a0 = (float)k * (2.0f * E_PI / 12.0f), a1 = (float)(k + 1) * (2.0f * E_PI / 12.0f);
        tri(M_FAR, vup(y), v3((float)sin(a0) * r, y, (float)cos(a0) * r), v3((float)sin(a1) * r, y, (float)cos(a1) * r),
            0xFF4A6A3A);
    }
}

/* ---------------------------------------------------------------- catenary */
static int in_tunnel(s32 s)
{
    u32 i;
    for (i = 0; i < s_path->n_obj; i++) {
        const RtObject *o = &s_path->obj[i];
        if (o->s > s) break;
        if (o->type == RT_OBJ_TUNNEL && s < o->s + o->aux) return 1;
    }
    return 0;
}

static void draw_catenary(s32 s0, s32 s1)
{
    const s32 span = 60000;
    s32 s, k0 = s0 / span, k1 = s1 / span, k;
    Vec3 prevC, prevM;
    int have = 0, tun;
    prevC = prevM = vup(0.0f);
    for (k = k0; k <= k1 + 1; k++) {
        float rx, rz, zz;
        Vec3 base, rail, c, m, rg;
        s = k * span;
        if (s < 0 || s > s_path->length_mm) { have = 0; continue; }
        tun = (int)(s / CELL_MM) < s_ncell && s_zone[s / CELL_MM] == 2 && in_tunnel(s);
        zz = (k & 1) ? 0.2f : -0.2f;
        base = at_path(s, 3.4f, -0.65f, &rx, &rz);
        rail = vadd3(base, rx, rz, -3.4f, 0.65f);
        c = vadd3(rail, rx, rz, zz, 6.0f);
        m = vadd3(rail, rx, rz, 0.0f, span_bridge(s) ? 6.5f : 7.2f);   /* T14: lowered under a flyover deck */
        rg = v3(rx, 0.0f, rz);
        if (!tun && !span_bridge(s)) {
            float nbR, nbL;
            span_nb(s, &nbR, &nbL);
            if (s_cfg.models && draw_cat_support(base, rx, rz, dist_ahead(s), nbR, nbL)) {
                /* T11: lattice mast / portal model */
            } else if (s_sb[SB_CATMAST].mat >= 0) {
                rect3(&s_sb[SB_CATMAST], v3_add(v3_sub(base, v3_scale(rg, 0.25f)), vup(8.0f)), v3_scale(rg, 0.5f), vup(-8.0f), 0xFFFFFFFF);
                rect3(&s_sb[SB_CATARM], v3_add(base, vup(7.6f)), v3_scale(rg, -4.0f + zz), vup(-1.0f), 0xFFFFFFFF);
            } else {
                post(base, 7.9f, 0.13f, 0xFF6E7276);
                quad(M_FLAT, vadd3(base, rx, rz, 0.0f, 7.1f), vadd3(base, rx, rz, -3.6f, 7.1f), vadd3(base, rx, rz, -3.6f, 7.25f),
                     vadd3(base, rx, rz, 0.0f, 7.25f), 0xFF6E7276, 0.0f, 0.0f, 0.0f, 0.0f);
            }
        }
        if (have) {
            float d0 = v3_len(prevC), d1 = v3_len(c);
            float w0 = E_MAXF(0.025f, d0 * 0.0016f), w1 = E_MAXF(0.025f, d1 * 0.0016f);
            quad(M_FLAT, v3_add(prevC, vup(w0)), v3_add(c, vup(w1)), c, prevC, 0xFF282828, 0.0f, 0.0f, 0.0f, 0.0f);
            quad(M_FLAT, v3_add(prevM, vup(w0)), v3_add(m, vup(w1)), m, prevM, 0xFF323232, 0.0f, 0.0f, 0.0f, 0.0f);
        }
        prevC = c; prevM = m;
        have = 1;
    }
}

/* ---------------------------------------------------------------- signals */
static void draw_signal_flat(const Game *g, u32 idx, Vec3 base, Vec3 rgt, Vec3 toTrain, float d)
{
    static const u32 C_RED = 0xFFFF2814, C_GREEN = 0xFF30FF70, C_YELLOW = 0xFFFFC828;
    const RtObject *o = &s_path->obj[idx];
    int lamps, nslots, k, back = (o->flags & RT_OBJF_BACKSIDE) != 0;
    float hTop = 0.65f + 4.6f;
    Vec3 head;
    nslots = o->type == RT_OBJ_SIG_DISTANT ? 2 : ((o->type == RT_OBJ_SIG_COMBINED || o->type == RT_OBJ_SIG_BLOCK) ? 5 : 3);
    post(base, hTop - 0.2f, 0.08f, 0xFF707070);
    head = v3_add(base, vup(hTop - 0.25f * (float)nslots - 0.15f));
    plate(M_FLAT, v3_add(head, v3_scale(toTrain, back ? -0.05f : 0.05f)), rgt, 0.5f, 0.5f * (float)nslots + 0.25f,
          back ? 0xFF5A5A5A : 0xFF141414);
    if (back) return;
    lamps = rt_signal_lamps(sim_signal_aspect(g->sim, idx));
    for (k = 0; k < nslots; k++) {
        int bit, slot = o->type == RT_OBJ_SIG_DISTANT ? k + 3 : k;
        u32 col;
        Vec3 lp;
        if (slot == 0) { bit = RT_LAMP_GREEN; col = C_GREEN; }
        else if (slot == 1) { bit = RT_LAMP_RED; col = C_RED; }
        else if (slot == 2) { bit = RT_LAMP_YELLOW; col = C_YELLOW; }
        else if (slot == 3) { bit = RT_LAMP_D_YELLOW; col = C_YELLOW; }
        else { bit = RT_LAMP_D_GREEN; col = C_GREEN; }
        lp = v3_add(v3_add(head, vup(0.25f * (float)(nslots - 1) - 0.5f * (float)k)), v3_scale(toTrain, 0.08f));
        if (lamps & bit) {
            plate(M_FLAT, lp, rgt, 0.24f, 0.24f, col);
            glow_q(M_GLOWW, v3_add(lp, v3_scale(toTrain, 0.05f)), E_MAXF(0.9f, d * 0.0075f), col, 0.0f, 0.0f, 1.0f, 1.0f);
        } else {
            plate(M_FLAT, lp, rgt, 0.22f, 0.22f, 0xFF000000 | ((col >> 3) & 0x1F1F1F));
        }
    }
}

static void draw_signal(const Game *g, u32 idx)
{
    const RtObject *o = &s_path->obj[idx];
    float rx, rz, lat = -(float)o->lateral_mm * 0.001f, d = dist_ahead(o->s), k = 0.02f, hb, fade;
    Vec3 base, rgt, toTrain, tl;
    const ArtRect *head, *back;
    const ArtLamp *lamps;
    S3 hs, ms;
    int nl, i, lit, back_side;
    if (d > s_cfg.drawDist - 150.0f) return;
    base = at_path(o->s, lat, -0.65f, &rx, &rz);
    rgt = v3(rx, 0.0f, rz);
    toTrain = v3(rz, 0.0f, -rx);
    back_side = (o->flags & RT_OBJF_BACKSIDE) != 0;
    if (o->type == RT_OBJ_SIG_SHUNT) {
        if (d < 400.0f) plate(M_FLAT, v3_add(v3_add(base, vup(0.9f)), v3_scale(toTrain, back_side ? -0.01f : 0.01f)), rgt,
                              0.35f, 0.5f, back_side ? 0xFF505050 : 0xFF181818);
        return;
    }
    if (s_cfg.models && d < s_cfg.sig3dDist && draw_signal3d(g, idx, base, rx, rz, d)) return;   /* T11 */
    if (!s_sig.ok) { draw_signal_flat(g, idx, base, rgt, toTrain, d); return; }
    if (o->type == RT_OBJ_SIG_DISTANT) {
        head = &ART_SIGNALS_HEAD_DISTANT; back = &ART_SIGNALS_BACK_DISTANT; lamps = ART_SIGNALS_DISTANT_LAMPS; nl = ART_SIGNALS_DISTANT_NLAMPS;
    } else if (o->type == RT_OBJ_SIG_MAIN) {
        head = &ART_SIGNALS_HEAD_MAIN; back = &ART_SIGNALS_BACK_MAIN; lamps = ART_SIGNALS_MAIN_LAMPS; nl = ART_SIGNALS_MAIN_NLAMPS;
    } else {
        head = &ART_SIGNALS_HEAD_COMBINED; back = &ART_SIGNALS_BACK_COMBINED; lamps = ART_SIGNALS_COMBINED_LAMPS; nl = ART_SIGNALS_COMBINED_NLAMPS;
    }
    hb = 0.65f + 4.3f;                              /* head bottom: rail + 4.3 m */
    sheet_s3(&s_sig, &s_matSigTile, &ART_SIGNALS_MAST, &ms);
    rect3(&ms, v3_add(v3_sub(base, v3_scale(rgt, 0.08f)), vup(hb + 0.1f)), v3_scale(rgt, 0.16f), vup(-(hb + 0.1f)), 0xFFFFFFFF);
    if (back_side) {
        Vec3 btl = v3_add(v3_add(base, v3_scale(rgt, (float)back->w * k * 0.5f)), vup(hb + (float)back->h * k));
        sheet_s3(&s_sig, &s_matSigTile, back, &hs);
        rect3(&hs, v3_add(btl, v3_scale(toTrain, -0.06f)), v3_scale(rgt, -(float)back->w * k), vup(-(float)back->h * k), 0xFFFFFFFF);
        return;
    }
    tl = v3_add(v3_sub(base, v3_scale(rgt, (float)head->w * k * 0.5f)), vup(hb + (float)head->h * k));
    tl = v3_add(tl, v3_scale(toTrain, 0.06f));
    sheet_s3(&s_sig, &s_matSigTile, head, &hs);
    rect3(&hs, tl, v3_scale(rgt, (float)head->w * k), vup(-(float)head->h * k), 0xFFFFFFFF);
    lit = rt_signal_lamps(sim_signal_aspect(g->sim, idx));
    fade = 1.0f - 0.5f * E_CLAMP(d / 1500.0f, 0.0f, 1.0f);
    for (i = 0; i < nl; i++) {
        const ArtRect *lens, *gl;
        S3 ls, gs;
        Vec3 c;
        float r;
        int fi;
        if (!(lit & lamps[i].bit)) continue;
        if (lamps[i].bit & ART_LAMP_BIT_RED) { lens = &ART_SIGNALS_LENS_RED; gl = &ART_SIGNALS_GLOW_RED; }
        else if (lamps[i].bit & (ART_LAMP_BIT_GREEN | ART_LAMP_BIT_D_GREEN)) { lens = &ART_SIGNALS_LENS_GREEN; gl = &ART_SIGNALS_GLOW_GREEN; }
        else { lens = &ART_SIGNALS_LENS_YELLOW; gl = &ART_SIGNALS_GLOW_YELLOW; }
        c = v3_add(tl, v3_add(v3_scale(rgt, (float)lamps[i].x * k), vup(-(float)lamps[i].y * k)));
        r = (float)lamps[i].r * k;
        sheet_s3(&s_sig, &s_matSigTile, lens, &ls);
        rect3(&ls, v3_add(v3_add(c, v3_scale(rgt, -r)), v3_add(vup(r), v3_scale(toTrain, 0.03f))), v3_scale(rgt, 2.0f * r),
              vup(-2.0f * r), 0xFFFFFFFF);
        sheet_s3(&s_sig, &s_matSigTile, gl, &gs);
        fi = e_ftoi(fade * 255.0f);
        glow_q(s_matSigAdd, v3_add(c, v3_scale(toTrain, 0.08f)), E_MAXF(r * 7.0f, d * 0.0085f),
               0xFF000000 | ((u32)fi << 16) | ((u32)fi << 8) | (u32)fi, gs.u0, gs.v0, gs.u1, gs.v1);
    }
}

/* ---------------------------------------------------------------- signs and other objects */
static void sign_post(Vec3 base, float h) { post(base, h, 0.04f, 0xFF9A9A9A); }

/* sign sprite of signs.bmp with its top edge centred at ct, k metres per pixel; returns the top-left corner */
static Vec3 sign_face(const ArtRect *r, Vec3 ct, Vec3 rgt, float k)
{
    S3 s;
    Vec3 tl = v3_sub(ct, v3_scale(rgt, (float)r->w * k * 0.5f));
    if (sheet_s3(&s_signs, s_matSigns, r, &s)) rect3(&s, tl, v3_scale(rgt, (float)r->w * k), vup(-(float)r->h * k), 0xFFFFFFFF);
    return tl;
}

static void draw_object(const Game *g, u32 idx)
{
    const RtObject *o = &s_path->obj[idx];
    float rx, rz, lat = -(float)o->lateral_mm * 0.001f, d = dist_ahead(o->s);
    Vec3 base, rgt, toTrain, c, tl, off;
    char t[48];
    int a1s = s_signs.ok;
    (void)g;
    base = at_path(o->s, lat, -0.65f, &rx, &rz);
    rgt = v3(rx, 0.0f, rz);
    toTrain = v3(rz, 0.0f, -rx);
    off = v3_scale(toTrain, 0.03f);
    switch (o->type) {
    case RT_OBJ_SPEED_SIGN:
    case RT_OBJ_SPEED_ADV:
        if (d > s_cfg.signDist) return;
        e_snprintf(t, (int)sizeof(t), "%d", (int)(o->aux / 10));
        sign_post(base, 2.3f);
        if (a1s) {
            int two = o->aux >= 100;
            const ArtGlyph *fnt = two ? ART_FONT_SIGN_DIGITS_N : ART_FONT_SIGN_DIGITS;
            int ct = two ? ART_FONT_SIGN_DIGITS_N_CAP_TOP : ART_FONT_SIGN_DIGITS_CAP_TOP;
            int ch = two ? ART_FONT_SIGN_DIGITS_N_CAP_H : ART_FONT_SIGN_DIGITS_CAP_H;
            if (o->type == RT_OBJ_SPEED_SIGN) {
                tl = sign_face(&ART_SIGNS_T101, v3_add(base, vup(3.0f)), rgt, 0.01f);
                if (d < s_cfg.textDist + 150.0f) sign_text(fnt, ct, ch, &ART_SIGNS_T101_TEXT, v3_add(tl, off), rgt, 0.01f, 0xFF000000, t);
            } else {
                tl = sign_face(&ART_SIGNS_T102, v3_add(base, vup(3.1f)), rgt, 0.0125f);
                if (d < s_cfg.textDist + 150.0f) sign_text(fnt, ct, ch, &ART_SIGNS_T102_TEXT, v3_add(tl, off), rgt, 0.0125f, 0xFF000000, t);
                if (o->aux2 > 0) {
                    char dt[16];
                    e_snprintf(dt, (int)sizeof(dt), "%d", (int)o->aux2);
                    tl = sign_face(&ART_SIGNS_T109, v3_add(base, vup(2.3f)), rgt, 0.0125f);
                    if (d < s_cfg.textDist)
                        sign_text(ART_FONT_NARROW, ART_FONT_NARROW_CAP_TOP, ART_FONT_NARROW_CAP_H, &ART_SIGNS_T109_TEXT,
                                  v3_add(tl, off), rgt, 0.0125f, 0xFF000000, dt);
                }
            }
        } else {
            c = v3_add(v3_add(base, vup(2.7f)), v3_scale(toTrain, 0.02f));
            plate(M_FLAT, c, rgt, 0.64f, 0.64f, o->type == RT_OBJ_SPEED_SIGN ? 0xFFF4F4F0 : 0xFFF2D020);
            if (d < s_cfg.textDist + 150.0f) text3d(v3_add(c, off), rgt, 0.4f, 0xFF000000, t);
        }
        break;
    case RT_OBJ_STATION_START:
    case RT_OBJ_STATION_END:
        if (d > s_cfg.signDist) return;
        sign_post(base, 2.2f);
        if (a1s) {
            int i;
            station_code(s_path, o->aux, t, (int)sizeof(t));
            for (i = 1; t[0] && t[i]; i++) if (t[i] >= 'A' && t[i] <= 'Z') t[i] = (char)(t[i] - 'A' + 'a');
            tl = sign_face(&ART_SIGNS_T164, v3_add(base, vup(2.85f)), rgt, 0.01f);
            if (d < s_cfg.textDist)
                sign_text(ART_FONT_NARROW, ART_FONT_NARROW_CAP_TOP, ART_FONT_NARROW_CAP_H, &ART_SIGNS_T164_TEXT,
                          v3_add(tl, off), rgt, 0.01f, 0xFF000000, t);
            if (o->type == RT_OBJ_STATION_END)
                sign_face(&ART_SIGNS_T165_STRIPE, v3_add(v3_add(base, vup(2.85f)), v3_scale(off, 2.0f)), rgt, 0.01f);
        } else {
            plate(M_FLAT, v3_add(v3_add(base, vup(2.55f)), off), rgt, 0.64f, 0.64f, 0xFFF4F4F0);
        }
        break;
    case RT_OBJ_PLATFORM_ADV:
        if (d > s_cfg.signDist) return;
        station_name(s_path, o->aux, t, (int)sizeof(t));
        sign_post(base, 1.6f);
        if (a1s) {
            int n = (int)strlen(t), i, pitch = ART_FONT_NARROW_CAP_H + 4;
            float y0;
            tl = sign_face(&ART_SIGNS_T166, v3_add(base, vup(4.4f)), rgt, 0.0125f);
            if (d < s_cfg.textDist && n > 0) {
                if (n * pitch > ART_SIGNS_T166_TEXT.h) pitch = ART_SIGNS_T166_TEXT.h / n;
                y0 = (float)ART_SIGNS_T166_TEXT.y + ((float)ART_SIGNS_T166_TEXT.h - (float)(n * pitch)) * 0.5f;
                for (i = 0; i < n; i++) {
                    unsigned char ch = (unsigned char)t[i];
                    const ArtGlyph *gg;
                    if (ch >= 'a' && ch <= 'z') ch = (unsigned char)(ch - 'a' + 'A');
                    if (ch == 0xE4 || ch == 0xF6 || ch == 0xE5) ch = (unsigned char)(ch - 0x20);
                    gg = &ART_FONT_NARROW[ch];
                    sign_glyph(gg, v3_add(tl, off), rgt, 0.0125f,
                               (float)ART_SIGNS_T166_TEXT.x + ((float)ART_SIGNS_T166_TEXT.w - (float)gg->w) * 0.5f,
                               y0 + (float)(i * pitch) - (float)ART_FONT_NARROW_CAP_TOP + (float)gg->oy, 0xFFFFFFFF);
                }
            }
        } else {
            c = v3_add(v3_add(base, vup(2.8f)), off);
            plate(M_FLAT, c, rgt, 1.8f, 0.55f, 0xFFF4F4F0);
            if (d < s_cfg.textDist) text3d(v3_add(c, off), rgt, 0.26f, 0xFF000000, t);
        }
        break;
    case RT_OBJ_STOP_MARK:
        if (d > s_cfg.signDist) return;
        sign_post(base, 1.2f);
        if (a1s) {
            static const ArtRect *const marks[5] = { &ART_SIGNS_STOP_P, &ART_SIGNS_STOP_1, &ART_SIGNS_STOP_2, &ART_SIGNS_STOP_3,
                                                     &ART_SIGNS_STOP_4 };
            int m = o->aux < 0 ? 0 : (o->aux > 4 ? 4 : (int)o->aux);
            sign_face(marks[m], v3_add(base, vup(2.4f)), rgt, 0.0125f);
        } else {
            c = v3_add(v3_add(base, vup(1.9f)), off);
            plate(M_FLAT, c, rgt, 0.5f, 0.6f, 0xFFF4F4F0);
            if (o->aux == 0) e_strlcpy(t, "P", (int)sizeof(t)); else e_snprintf(t, (int)sizeof(t), "%d", (int)o->aux);
            if (d < s_cfg.textDist + 100.0f) text3d(v3_add(c, off), rgt, 0.42f, 0xFF000000, t);
        }
        break;
    case RT_OBJ_KM_POST:
        if (d > 300.0f) return;
        e_snprintf(t, (int)sizeof(t), "%d", (int)o->aux);
        sign_post(base, 1.2f);
        if (a1s) {
            tl = sign_face(&ART_SIGNS_KMPOST, v3_add(base, vup(1.6f)), rgt, 0.01f);
            if (d < s_cfg.textDist)
                sign_text(ART_FONT_NARROW, ART_FONT_NARROW_CAP_TOP, ART_FONT_NARROW_CAP_H, &ART_SIGNS_KMPOST_TEXT,
                          v3_add(tl, off), rgt, 0.01f, 0xFF000000, t);
        } else {
            plate(M_FLAT, v3_add(v3_add(base, vup(1.45f)), off), rgt, 0.42f, 0.3f, 0xFFF4F4F0);
        }
        break;
    case RT_OBJ_GROUP_ISOLATOR:
    case RT_OBJ_NEUTRAL_SECTION:
        if (d > 400.0f) return;
        c = at_path(o->s, -3.4f, 4.2f, NULL, NULL);
        plate(M_FLAT, v3_add(c, v3_scale(toTrain, 0.02f)), rgt, 0.5f, 0.5f, 0xFF2050C0);
        plate(M_FLAT, v3_add(c, v3_scale(toTrain, 0.04f)), rgt, 0.08f, 0.4f, 0xFFF0F0F0);
        break;
    case RT_OBJ_BALISE_GROUP:
        if (d > 150.0f) return;
        c = at_path(o->s, 0.0f, -0.12f, NULL, NULL);
        quad(M_FLAT, vadd3(c, rx, rz, -0.25f, 0.0f), vadd3(c, rx, rz, 0.25f, 0.0f),
             vadd3(v3_add(c, v3_scale(toTrain, -0.5f)), rx, rz, 0.25f, 0.0f),
             vadd3(v3_add(c, v3_scale(toTrain, -0.5f)), rx, rz, -0.25f, 0.0f), 0xFFE0C020, 0.0f, 0.0f, 0.0f, 0.0f);
        break;
    case RT_OBJ_BUFFER_STOP:
        if (d > s_cfg.signDist) return;
        c = at_path(o->s, 0.0f, 0.6f, NULL, NULL);
        plate(M_FLAT, c, rgt, 3.0f, 0.9f, 0xFFC02020);
        plate(M_FLAT, v3_add(c, v3_scale(toTrain, 0.02f)), rgt, 1.2f, 0.9f, 0xFFF0F0F0);
        break;
    case RT_OBJ_LEVEL_CROSSING: {
        Vec3 fwd = v3_scale(toTrain, -1.0f), cc;
        int side;
        if (d > s_cfg.drawDist - 200.0f) return;
        cc = at_path(o->s, 0.0f, -0.15f, NULL, NULL);
        quad(M_ROAD, v3_add(v3_add(cc, v3_scale(rgt, -40.0f)), v3_scale(fwd, -3.0f)),
             v3_add(v3_add(cc, v3_scale(rgt, -40.0f)), v3_scale(fwd, 3.0f)),
             v3_add(v3_add(cc, v3_scale(rgt, 40.0f)), v3_scale(fwd, 3.0f)),
             v3_add(v3_add(cc, v3_scale(rgt, 40.0f)), v3_scale(fwd, -3.0f)), s_a1 ? 0xFFFFFFFF : 0xFF505050,
             0.0f, 0.0f, 1.0f, 80.0f / 6.0f);
        quad(M_CROSSING, v3_add(v3_add(cc, v3_scale(rgt, -1.6f)), v3_add(v3_scale(fwd, -3.0f), vup(0.14f))),
             v3_add(v3_add(cc, v3_scale(rgt, -1.6f)), v3_add(v3_scale(fwd, 3.0f), vup(0.14f))),
             v3_add(v3_add(cc, v3_scale(rgt, 1.6f)), v3_add(v3_scale(fwd, 3.0f), vup(0.14f))),
             v3_add(v3_add(cc, v3_scale(rgt, 1.6f)), v3_add(v3_scale(fwd, -3.0f), vup(0.14f))), s_a1 ? 0xFFFFFFFF : 0xFF606060,
             0.0f, 0.0f, 1.0f, 2.0f);
        if (d < s_cfg.signDist && !(s_cfg.models && draw_lc_models(g, o))) {
            for (side = -1; side <= 1; side += 2) {
                Vec3 pb = v3_add(v3_add(cc, v3_scale(rgt, 4.0f * (float)side)), v3_add(v3_scale(fwd, -4.0f * (float)side), vup(-0.5f)));
                Vec3 x1 = v3_add(v3_add(pb, vup(2.5f)), v3_scale(toTrain, (float)side * 0.02f));
                sign_post(pb, 2.4f);
                quad(M_FLAT, v3_add(x1, v3_add(v3_scale(rgt, -0.45f), vup(0.35f))), v3_add(x1, v3_add(v3_scale(rgt, -0.37f), vup(0.42f))),
                     v3_add(x1, v3_add(v3_scale(rgt, 0.45f), vup(-0.35f))), v3_add(x1, v3_add(v3_scale(rgt, 0.37f), vup(-0.42f))),
                     0xFFE02020, 0, 0, 0, 0);
                quad(M_FLAT, v3_add(x1, v3_add(v3_scale(rgt, 0.45f), vup(0.35f))), v3_add(x1, v3_add(v3_scale(rgt, 0.37f), vup(0.42f))),
                     v3_add(x1, v3_add(v3_scale(rgt, -0.45f), vup(-0.35f))), v3_add(x1, v3_add(v3_scale(rgt, -0.37f), vup(-0.42f))),
                     0xFFF0F0F0, 0, 0, 0, 0);
            }
        }
        break;
    }
    default:
        break;
    }
}

/* things with a length along the path: platforms, bridges, tunnels */
static void draw_extent(const Game *g, u32 idx, s32 v0, s32 v1)
{
    const RtObject *o = &s_path->obj[idx];
    s32 a = o->s, b = o->s + o->aux, s, step = 25000;
    float side;
    (void)g;
    if (a < v0) a = v0;
    if (b > v1) b = v1;
    if (b <= a) return;
    if (o->type == RT_OBJ_PLATFORM) {
        float e = 1.85f, wd = 6.0f, h = 0.55f;
        u32 cw = s_a1 ? 0xFFFFFFFF : 0xFF9C9C96;
        char nm[48];
        side = (o->flags & RT_OBJF_LEFT) ? -1.0f : 1.0f;
        for (s = a; s < b; s += step) {
            s32 s2 = s + step < b ? s + step : b, base = (s / WRAP_MM) * WRAP_MM;
            float ra, rza, rb, rzb, va = (float)(s - base) * 0.001f / 3.2f, vb = (float)(s2 - base) * 0.001f / 3.2f;
            Vec3 pa = at_path(s, 0.0f, 0.0f, &ra, &rza), pb = at_path(s2, 0.0f, 0.0f, &rb, &rzb);
            quad(M_PLATEDGE, vadd3(pa, ra, rza, side * e, h), vadd3(pa, ra, rza, side * (e + 3.2f), h),
                 vadd3(pb, rb, rzb, side * (e + 3.2f), h), vadd3(pb, rb, rzb, side * e, h), s_a1 ? cw : 0xFFC8C8C0, 0.0f, va, 1.0f, vb);
            quad(M_PLATTOP, vadd3(pa, ra, rza, side * (e + 3.2f), h), vadd3(pa, ra, rza, side * (e + wd), h),
                 vadd3(pb, rb, rzb, side * (e + wd), h), vadd3(pb, rb, rzb, side * (e + 3.2f), h), cw, 0.0f, va, (wd - 3.2f) / 3.2f, vb);
            quad(M_PLATSIDE, vadd3(pa, ra, rza, side * e, h), vadd3(pb, rb, rzb, side * e, h), vadd3(pb, rb, rzb, side * e, h - 1.6f),
                 vadd3(pa, ra, rza, side * e, h - 1.6f), s_a1 ? cw : 0xFF6C6C68, va * 0.5f, 0.0f, vb * 0.5f, 1.0f);
        }
        station_name(s_path, o->aux2, nm, (int)sizeof(nm));
        if (nm[0]) {                                /* name boards every 80 m, parallel to the track, facing it */
            s32 k;
            for (k = (o->s / 80000 + 1) * 80000; k < o->s + o->aux - 20000; k += 80000) {
                float rr, rrz, dd = dist_ahead(k);
                Vec3 c, along, face, txr;
                if (k < v0 || k > v1 || dd > s_cfg.signDist || dd < -20.0f) continue;
                c = at_path(k, side * (e + 3.6f), h, &rr, &rrz);
                along = v3(-rrz, 0.0f, rr);
                face = v3_scale(v3(rr, 0.0f, rrz), -side);
                txr = v3_scale(along, -side);       /* reading direction as seen from the track */
                post(v3_add(c, v3_scale(along, -1.0f)), 2.6f, 0.04f, 0xFF3A3A3A);
                post(v3_add(c, v3_scale(along, 1.0f)), 2.6f, 0.04f, 0xFF3A3A3A);
                if (s_signs.ok) {
                    Vec3 tl = sign_face(&ART_SIGNS_STATION_BOARD, v3_add(v3_add(c, vup(3.05f)), v3_scale(face, 0.02f)), txr, 0.01f);
                    if (dd < s_cfg.textDist)
                        sign_text(ART_FONT_NARROW, ART_FONT_NARROW_CAP_TOP, ART_FONT_NARROW_CAP_H, &ART_SIGNS_STATION_BOARD_TEXT,
                                  v3_add(tl, v3_scale(face, 0.03f)), txr, 0.01f, 0xFFFFFFFF, nm);
                } else {
                    plate(M_FLAT, v3_add(c, vup(2.85f)), along, 2.4f, 0.44f, 0xFF1C3C8C);
                    if (dd < s_cfg.textDist) text3d(v3_add(v3_add(c, vup(2.85f)), v3_scale(face, 0.02f)), txr, 0.3f, 0xFFFFFFFF, nm);
                }
            }
            if (s_cfg.models && draw_platform_models(o, side, e, h, v0, v1)) {
                draw_station_building(o, side, e, wd, h, v0, v1);       /* T11 */
            } else if (s_sb[SB_SHELTER].mat >= 0) {        /* a shelter in the middle of the platform */
                s32 mid = o->s + o->aux / 2;
                if (mid >= v0 && mid <= v1 && dist_ahead(mid) < s_cfg.signDist) {
                    float rr, rrz;
                    Vec3 c = at_path(mid, side * (e + 4.5f), h, &rr, &rrz), along = v3(-rrz, 0.0f, rr);
                    rect3(&s_sb[SB_SHELTER], v3_add(v3_sub(c, v3_scale(along, 4.0f)), vup(4.0f)), v3_scale(along, 8.0f), vup(-4.0f), 0xFFFFFFFF);
                }
            }
        }
    } else if (o->type == RT_OBJ_BRIDGE) {
        if (flyover_over(o->s, o->s + o->aux)) return;               /* T14: that "bridge" is the flyover above us */
        if (s_cfg.models && draw_bridge_models(o, v0, v1)) return;   /* T11: girder / truss sections */
        for (s = a; s < b; s += step) {
            s32 s2 = s + step < b ? s + step : b, base = (s / WRAP_MM) * WRAP_MM;
            float ra, rza, rb, rzb, ua = (float)(s - base) * 0.001f / 16.0f, ub = (float)(s2 - base) * 0.001f / 16.0f;
            Vec3 pa = at_path(s, 0.0f, 0.0f, &ra, &rza), pb = at_path(s2, 0.0f, 0.0f, &rb, &rzb);
            for (side = -1.0f; side <= 1.0f; side += 2.0f) {
                if (M_GIRDER >= 0)
                    quad(M_GIRDER, vadd3(pa, ra, rza, side * 2.9f, 3.3f), vadd3(pb, rb, rzb, side * 2.9f, 3.3f),
                         vadd3(pb, rb, rzb, side * 2.9f, -0.7f), vadd3(pa, ra, rza, side * 2.9f, -0.7f), 0xFFFFFFFF, ua, 0.0f, ub, 1.0f);
                else
                    quad(M_FLAT, vadd3(pa, ra, rza, side * 2.7f, -0.7f), vadd3(pb, rb, rzb, side * 2.7f, -0.7f),
                         vadd3(pb, rb, rzb, side * 2.7f, 1.0f), vadd3(pa, ra, rza, side * 2.7f, 1.0f), 0xFF4A4E52, 0, 0, 0, 0);
            }
        }
    } else if (o->type == RT_OBJ_TUNNEL) {
        draw_tunnel(o, v0, v1);
    }
}

/* ---------------------------------------------------------------- ghosts */
static void draw_ghosts(const Game *g, s32 v0, s32 v1)
{
    int i, n = sim_ghost_count(g->sim);
    if (s_cfg.models && s_mdOk) { draw_ghost_models(g, v0, v1); return; }     /* T11: real consists */
    for (i = 0; i < n; i++) {
        s32 front, len, a, b, s, step = 26000;
        if (!sim_ghost(g->sim, i, &front, &len)) continue;
        a = front - len;
        b = front;
        if (b < v0 || a > v1) continue;
        if (a < v0) a = v0;
        if (b > v1) b = v1;
        for (s = a; s < b; s += step) {
            s32 s2 = s + step < b ? s + step : b;
            float ra, rza, rb, rzb, u1 = (float)(s2 - s) / 26000.0f, side;
            Vec3 pa = at_path(s, 0.0f, 0.0f, &ra, &rza), pb = at_path(s2, 0.0f, 0.0f, &rb, &rzb);
            for (side = -1.0f; side <= 1.0f; side += 2.0f)
                quad(M_TRAINSIDE, vadd3(pa, ra, rza, side * 1.6f, 4.4f), vadd3(pb, rb, rzb, side * 1.6f, 4.4f),
                     vadd3(pb, rb, rzb, side * 1.6f, 0.2f), vadd3(pa, ra, rza, side * 1.6f, 0.2f), s_a1 ? 0xFFFFFFFF : 0xFFE6E6E2,
                     0.0f, 0.0f, u1, 1.0f);
            quad(M_FLAT, vadd3(pa, ra, rza, -1.6f, 4.4f), vadd3(pb, rb, rzb, -1.6f, 4.4f), vadd3(pb, rb, rzb, 1.6f, 4.4f),
                 vadd3(pa, ra, rza, 1.6f, 4.4f), 0xFF8A8A88, 0, 0, 0, 0);
            if (s == front - len) {                 /* rear end + tail lights */
                Vec3 rg = v3(ra, 0.0f, rza);
                float dd = dist_ahead(s);
                if (s_sb[SB_TRAINFRONT].mat >= 0)
                    rect3(&s_sb[SB_TRAINFRONT], v3_add(v3_sub(pa, v3_scale(rg, 1.6f)), vup(4.4f)), v3_scale(rg, 3.2f), vup(-4.2f), 0xFFFFFFFF);
                else
                    quad(M_FLAT, vadd3(pa, ra, rza, -1.6f, 0.2f), vadd3(pa, ra, rza, 1.6f, 0.2f), vadd3(pa, ra, rza, 1.6f, 4.4f),
                         vadd3(pa, ra, rza, -1.6f, 4.4f), 0xFFD0D0CC, 0, 0, 0, 0);
                glow_q(M_GLOWW, vadd3(pa, ra, rza, -1.1f, 1.0f), E_MAXF(0.5f, dd * 0.004f), 0xFFA01010, 0, 0, 1, 1);
                glow_q(M_GLOWW, vadd3(pa, ra, rza, 1.1f, 1.0f), E_MAXF(0.5f, dd * 0.004f), 0xFFA01010, 0, 0, 1, 1);
            }
        }
    }
}

/* ---------------------------------------------------------------- scatter */
static void draw_scatter(s32 s0, s32 s1)
{
    int c0 = (int)(s0 / CELL_MM), c1 = (int)(s1 / CELL_MM), c, side;
    if (!s_cfg.trees || s_sb[SB_SPRUCE].mat < 0) return;
    if (c0 < 0) c0 = 0;
    if (c1 >= s_ncell) c1 = s_ncell - 1;
    for (c = c0; c <= c1; c++) {
        u32 h = hash32((u32)c * 2654435761u + 17u);
        int zone = s_zone[c];
        if (zone == 2) continue;
        for (side = 0; side < 2; side++) {
            u32 hh = hash32(h + (u32)side * 977u);
            int k, n = zone ? 1 : 2;
            for (k = 0; k < n; k++) {
                u32 q = hash32(hh + (u32)k * 7919u);
                s32 s = (s32)c * CELL_MM + (s32)(q % CELL_MM);
                float lat = 11.0f + (float)((q >> 8) % 1200) * 0.1f, sc, w, hgt, rx, rz, half, bnd;
                int sp;
                Vec3 p;
                if ((q >> 20) % 100 < (u32)(zone ? 35 : 50)) continue;
                if (zone) {
                    static const int bl[6] = { SB_HOUSE, SB_HOUSE, SB_SHED, SB_BLOCK, SB_INDUSTRIAL, SB_BIRCH };
                    sp = bl[(q >> 4) % 6];
                    lat += 18.0f;
                } else {
                    static const int tr[4] = { SB_SPRUCE, SB_SPRUCE, SB_PINE, SB_BIRCH };
                    sp = tr[(q >> 6) & 3];
                }
                /* T11: keep out of the band of neighbouring tracks (yards) */
                half = (sp == SB_BLOCK || sp == SB_INDUSTRIAL) ? 22.0f : (sp == SB_HOUSE || sp == SB_SHED ? 7.0f : 4.0f);
                bnd = band_at(s, side ? 1.0f : -1.0f);
                if (lat - half < bnd) lat = bnd + half;
                p = at_path(s, side ? lat : -lat, -0.9f, &rx, &rz);
                if (v3_dot(p, s_camF) < (zone ? -15.0f : 5.0f) || v3_len(p) > s_cfg.treeDist) continue;
                if (s_cfg.models && s_mdOk) {
                    Vec3 pg = v3_add(p, vup(0.25f));        /* models stand on the ground (rail - 0.65) */
                    if (zone && sp != SB_BIRCH && v3_len(p) < s_cfg.bldgDist && draw_building(sp, pg, side ? 1.0f : -1.0f, rx, rz, q))
                        continue;
                    if ((sp == SB_SPRUCE || sp == SB_PINE || sp == SB_BIRCH) && s_cfg.tree3d && draw_tree3d(sp, pg, q))
                        continue;
                }
                if (v3_dot(p, s_camF) < 5.0f) continue;
                sc = 0.8f + (float)((q >> 12) & 15) * 0.03f;
                switch (sp) {
                case SB_SPRUCE: w = 8.0f; hgt = 16.0f; break;
                case SB_PINE: w = 9.0f; hgt = 18.0f; break;
                case SB_BIRCH: w = 7.0f; hgt = 14.0f; break;
                case SB_HOUSE: w = 10.0f; hgt = 10.0f; break;
                case SB_SHED: w = 14.0f; hgt = 14.0f; break;
                case SB_BLOCK: w = 40.0f; hgt = 40.0f; sc = 0.8f; break;
                default: w = 40.0f; hgt = 20.0f; sc = 0.8f; break;
                }
                billboard(&s_sb[sp], p, w * sc, hgt * sc, 0xFFFFFFFF);
            }
        }
    }
}

/* ---------------------------------------------------------------- sky */
/* T23: the horizon is the line hl (x = 0) .. hr (x = W) in screen px (tilted when the cab rolls) */
static float sky_y(float hl, float hr, float x, float W)
{
    float y = hl + (hr - hl) * x / W;
    return E_CLAMP(y, 0.0f, (float)s_viewPx);
}

static void draw_sky(float hl, float hr, float yaw)
{
    RVert2D v[4];
    float W = (float)g_scrW;                        /* T10: screen px (ui_quad4_px) */
    float hy = E_MAXF(sky_y(hl, hr, 0.0f, W), sky_y(hl, hr, W, W)), band;
    ui_begin(SCR_W, SCR_H);
    if (s_skyTex && hy > 1.0f) {
        /* the band wraps twice around 360 degrees; split where u wraps (2D draws clamp uv) */
        float span = E_DEG2RAD(s_cfg.fovDeg) / E_PI, u0 = yaw / E_PI, x0 = 0.0f, u1, xs;
        int guard = 0;
        u0 -= (float)floor(u0);
        while (x0 < W - 0.5f && guard++ < 4) {
            u1 = u0 + span * (W - x0) / W;
            xs = W;
            if (u1 > 1.0f) { xs = x0 + (1.0f - u0) / span * W; u1 = 1.0f; }
            v[0].x = x0; v[0].y = 0.0f; v[0].u = u0; v[0].v = 0.0f;
            v[1].x = xs; v[1].y = 0.0f; v[1].u = u1; v[1].v = 0.0f;
            v[2].x = xs; v[2].y = sky_y(hl, hr, xs, W); v[2].u = u1; v[2].v = 1.0f;
            v[3].x = x0; v[3].y = sky_y(hl, hr, x0, W); v[3].u = u0; v[3].v = 1.0f;
            v[0].color = v[1].color = v[2].color = v[3].color = 0xFFFFFFFF;
            ui_quad4_px(s_skyTex, v);
            x0 = xs;
            u0 = 0.0f;
        }
    } else if (hy > 0.0f) {
        v[0].x = 0.0f; v[0].y = 0.0f; v[0].color = 0xFF000000 | s_skyTop; v[0].u = v[0].v = 0.0f;
        v[1].x = W; v[1].y = 0.0f; v[1].color = 0xFF000000 | s_skyTop; v[1].u = v[1].v = 0.0f;
        v[2].x = W; v[2].y = sky_y(hl, hr, W, W); v[2].color = 0xFF000000 | s_fogRGB; v[2].u = v[2].v = 0.0f;
        v[3].x = 0.0f; v[3].y = sky_y(hl, hr, 0.0f, W); v[3].color = 0xFF000000 | s_fogRGB; v[3].u = v[3].v = 0.0f;
        ui_quad4_px(0, v);
    }
    /* below the horizon the ground strips cover the view; only a thin haze band beyond the draw distance */
    band = 24.0f * g_uiK;
    v[0].x = 0.0f; v[0].y = sky_y(hl, hr, 0.0f, W);
    v[1].x = W; v[1].y = sky_y(hl, hr, W, W);
    v[2].x = W; v[2].y = E_MINF(v[1].y + band, (float)s_viewPx);
    v[3].x = 0.0f; v[3].y = E_MINF(v[0].y + band, (float)s_viewPx);
    v[0].color = v[1].color = v[2].color = v[3].color = 0xFF000000 | s_fogRGB;
    v[0].u = v[0].v = v[1].u = v[1].v = v[2].u = v[2].v = v[3].u = v[3].v = 0.0f;
    if (v[3].y > v[0].y + 0.5f || v[2].y > v[1].y + 0.5f) ui_quad4_px(0, v);
    ui_end();
}

/* ---------------------------------------------------------------- frame */
void scene_draw(const Game *g)
{
    const RtSimState *st;
    s32 eyeS, v0, v1, extFrom;
    float rx, rz, fovY, aspect, tilt, fy, yaw, hl, hr;
    Vec3 dir, up;
    Mat4 view, proj;
    u32 i;
    int b, o;
    if (!g->sim || !s_path || !s_ts) return;
    st = sim_state(g->sim);
    s_outside = s_camMode != CAM_CAB;
    s_viewPx = scene_panel_hidden() ? g_scrH : g_viewPxH;
    s_tris = 0;
    if (!s_outside) {
        eyeS = st->s_front_mm - (s32)(s_cfg.eyeBack * 1000.0f);
        if (eyeS < 0) eyeS = 0;
        s_eyeS = (float)eyeS * 0.001f;
        s_ref = geo_seg(eyeS);
        /* T10 camera: position and heading from rt_path_geo (T9: continuous). Safety net against kinks left in the data
           (camSmooth=1): the heading is the mean of the path headings at -L, -L/2, 0, +L/2, +L (L = camChord): symmetric
           around the eye, so it does not lag in a real curve (the mean of a circle's tangents over a symmetric window is
           the tangent at the centre); a single kink is spread over 2 L metres. */
        {
            float sx = 0.0f, sz = 0.0f;
            int k;
            s32 L = (s32)(s_cfg.camChord * 1000.0f);
            if (s_cfg.camSmooth && L > 0) {
                for (k = -2; k <= 2; k++) {
                    float h = path_heading(eyeS + L * k / 2);
                    sx += (float)cos(h);
                    sz += (float)sin(h);
                }
            } else {
                float h = path_heading(eyeS);
                sx = (float)cos(h);
                sz = (float)sin(h);
            }
            dir = v3_norm(v3(sx, 0.0f, sz));
            rx = dir.z; rz = -dir.x;                    /* forward (x, z) -> right (z, -x) */
            s_eye = vadd3(path_rel(eyeS), rx, rz, s_cfg.eyeRight, s_cfg.eyeHeight);
        }
        yaw = (float)atan2(dir.x, dir.z);
        tilt = E_DEG2RAD(s_cfg.tiltDeg);
        dir.x *= (float)cos(tilt); dir.z *= (float)cos(tilt); dir.y = -(float)sin(tilt);
        /* T23: the cab rolls with the track cant (every train; a share cantRoll of the real angle: our track ribbon is
           drawn without cant, so the full angle would tip the rails too) and an Sm3's body tilt on top (relative to the
           track: the flat rails tipping in the view is right for it). + = rolls left (into a left curve). The cant part
           is eased (time constant 0.8 s: the assumed cant steps at curve ends); tilt_deg is rate-limited by the core */
        {
            float cantDeg = 0.0f, dt, k;
            if (s_cfg.camTilt >= 2 && s_cfg.cantRoll > 0.0f)
                cantDeg = E_RAD2DEG((float)atan((float)st->cant_mm / 1500.0f)) * s_cfg.cantRoll;
            dt = s_rollT < 0.0f ? 99.0f : st->t_s - s_rollT;
            if (dt < 0.0f || dt > 2.0f) s_rollCant = cantDeg;
            else { k = dt / (0.8f + dt); s_rollCant += (cantDeg - s_rollCant) * k; }
            s_rollT = st->t_s;
            s_roll = s_rollCant + ((s_cfg.camTilt >= 1 && st->tilt_train) ? st->tilt_deg : 0.0f);
        }
        {
            float r = E_DEG2RAD(s_roll);
            up = v3((float)cos(r) * 0.0f - (float)sin(r) * rx, (float)cos(r), -(float)sin(r) * rz);
        }
        v0 = eyeS - 40000;
        v1 = eyeS + (s32)(s_cfg.drawDist * 1000.0f);
    } else {
        /* T14 outside cameras: eye + look-at from scene_trf.inl; the view range covers both directions along s, longer
           on the side the camera looks to (>= 700 m each way so the ground reaches the haze band) */
        Vec3 at, fw;
        float c, hd, fwdM, backM;
        s32 camS;
        s_ref = geo_seg(st->s_front_mm);            /* provisional frame for the camera maths */
        camS = cam_outside(g, &s_eye, &at);
        s_ref = geo_seg(camS);
        camS = cam_outside(g, &s_eye, &at);         /* again in the camera's own frame (float precision) */
        eyeS = camS;
        s_eyeS = (float)camS * 0.001f;
        dir = v3_sub(at, s_eye);
        if (v3_len(dir) < 0.1f) dir = v3(0.0f, 0.0f, 1.0f);
        dir = v3_norm(dir);
        hd = path_heading(camS);
        fw = v3((float)cos(hd), 0.0f, (float)sin(hd));
        c = v3_dot(dir, fw);
        fwdM = 700.0f + (s_cfg.outDist - 700.0f) * E_MAXF(0.0f, c);
        backM = 700.0f + (s_cfg.outDist - 700.0f) * E_MAXF(0.0f, -c);
        v0 = camS - (s32)(backM * 1000.0f);
        v1 = camS + (s32)(fwdM * 1000.0f);
        yaw = (float)atan2(dir.x, dir.z);
        tilt = (float)asin(E_CLAMP(-dir.y, -0.99f, 0.99f));
        up = vup(1.0f);
        s_roll = 0.0f;
    }
    m4_look_lh(&view, vup(0.0f), dir, up);
    s_camR = v3(view.m[0][0], view.m[1][0], view.m[2][0]);
    s_camU = v3(view.m[0][1], view.m[1][1], view.m[2][1]);
    s_camF = v3(view.m[0][2], view.m[1][2], view.m[2][2]);
    s_camRh = v3(s_camR.x, 0.0f, s_camR.z);
    s_camRh = v3_len(s_camRh) > 0.01f ? v3_norm(s_camRh) : v3(1.0f, 0.0f, 0.0f);
    aspect = (float)g_scrW / (float)s_viewPx;       /* T10: real pixels of the 3D view (full width) */
    fovY = 2.0f * (float)atan(tan(E_DEG2RAD(s_cfg.fovDeg) * 0.5f) / aspect);
    m4_persp_lh(&proj, fovY, aspect, 0.4f, s_cfg.drawDist + 400.0f);
    fy = ((float)s_viewPx * 0.5f) / (float)tan(fovY * 0.5f);
    {   /* T23: the horizon line (screen px at x = 0 and x = W): two far horizontal directions projected with the view */
        float ox = (float)g_scrW * 0.5f, oy = (float)s_viewPx * 0.5f;
        Vec3 fh = v3_norm(v3(dir.x, 0.0f, dir.z)), d1, d2;
        float x1, y1, x2, y2, z1, z2;
        d1 = v3_sub(fh, v3_scale(s_camRh, 0.5f));
        d2 = v3_add(fh, v3_scale(s_camRh, 0.5f));
        z1 = E_MAXF(v3_dot(d1, s_camF), 0.01f);
        z2 = E_MAXF(v3_dot(d2, s_camF), 0.01f);
        x1 = ox + fy * v3_dot(d1, s_camR) / z1; y1 = oy - fy * v3_dot(d1, s_camU) / z1;
        x2 = ox + fy * v3_dot(d2, s_camR) / z2; y2 = oy - fy * v3_dot(d2, s_camU) / z2;
        if ((float)fabs(x2 - x1) < 1.0f) { hl = hr = oy - fy * (float)tan(tilt); }
        else {
            hl = y1 + (0.0f - x1) * (y2 - y1) / (x2 - x1);
            hr = y1 + ((float)g_scrW - x1) * (y2 - y1) / (x2 - x1);
        }
    }
    s_tanY = (float)tan(fovY * 0.5f);                /* T11: frustum for culling (camera basis above) */
    s_tanX = s_tanY * aspect;
    s_kx = (float)sqrt(1.0f + s_tanX * s_tanX);
    s_ky = (float)sqrt(1.0f + s_tanY * s_tanY);
    s_farZ = s_cfg.drawDist + 400.0f;
    memcpy(s_mdLast, s_mdById, sizeof(s_mdLast));
    memset(s_mdById, 0, sizeof(s_mdById));
    s_mdTris = 0;
    s_qtris = 0;
    s_noZDone = 0;

    draw_sky(hl, hr, yaw);
    r_set_viewport(0, 0, g_scrW, s_viewPx);
    r_set_proj(&proj);
    r_set_view(&view);
    r_set_world(NULL);
    r_set_fog(1, s_fogRGB, s_cfg.fogStart, s_cfg.fogEnd);

    if (v0 < 0) v0 = 0;
    if (v1 > s_path->length_mm) v1 = s_path->length_mm;
    if (s_ps[0] == 0) {                             /* T11: per-part CPU sections (bench reports) */
        static const char *const nm[6] = { "sc_track", "sc_vtrk", "sc_cat", "sc_obj", "sc_scatter", "sc_flush" };
        for (b = 0; b < 6; b++) s_ps[b] = prof_section(nm[b]);
    }
    if (s_cfg.farGround) draw_far_ground();
    prof_begin(s_ps[0]);
    if (s_outside) draw_track(v0, v1);
    else draw_track(eyeS - 2000 > 0 ? eyeS - 2000 : 0, v1);     /* T11: nothing behind the eye is visible */
    {
        int q0 = s_qtris;
        prof_end(s_ps[0]);
        prof_begin(s_ps[1]);
        draw_vtrk();                                /* T11: neighbouring tracks */
        prof_end(s_ps[1]);
        s_vtrkTris = s_qtris - q0;
        flush_noz();
    }
    prof_begin(s_ps[2]);
    if (s_outside) draw_catenary(v0, v1 - 60000);
    else draw_catenary(eyeS - 70000, v1 - 100000);
    prof_end(s_ps[2]);
    prof_begin(s_ps[3]);
    extFrom = (s_outside ? v0 : eyeS) - 1500000;
    for (i = rt_path_first_obj(s_path, extFrom < 0 ? 0 : extFrom); i < s_path->n_obj; i++) {
        const RtObject *ob = &s_path->obj[i];
        if (ob->s > v1) break;
        if (ob->type == RT_OBJ_PLATFORM || ob->type == RT_OBJ_BRIDGE || ob->type == RT_OBJ_TUNNEL) {
            if (ob->s + ob->aux >= v0) draw_extent(g, i, v0, v1);
            continue;
        }
        if (ob->s < (s_outside ? v0 : eyeS - 30000)) continue;
        if (ob->type >= RT_OBJ_SIG_MAIN && ob->type <= RT_OBJ_SIG_SHUNT) draw_signal(g, i);
        else draw_object(g, i);
    }
    draw_ghosts(g, s_outside ? v0 : eyeS + 2000, v1);
    if (s_cfg.models && s_mdOk) draw_traffic(g, s_outside ? v0 : eyeS - 2000, v1);   /* T14 */
    prof_end(s_ps[3]);
    prof_begin(s_ps[4]);
    if (s_outside) {
        float td = E_MINF(s_cfg.treeDist, 700.0f);
        draw_scatter(eyeS - (s32)(td * 1000.0f), eyeS + (s32)(td * 1000.0f));
    } else draw_scatter(eyeS, eyeS + (s32)(s_cfg.treeDist * 1000.0f));
    prof_end(s_ps[4]);
    prof_begin(s_ps[5]);
    for (o = 0; o < O_COUNT; o++)
        for (b = 0; b < s_nmat; b++) if (s_b[b].order == o) flush(b);
    prof_end(s_ps[5]);
    r_set_fog(0, 0, 0.0f, 1.0f);
    r_set_viewport(0, 0, g_scrW, g_scrH);
}
