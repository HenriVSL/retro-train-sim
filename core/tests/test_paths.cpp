/* test_paths.cpp - synthetic test paths (T2).
   level   50 km level straight, limit 220 (all classes)
   climb10 3 km level, then 30 km at +10 permille, limit 220
   crest   5 km level, 4 km +8, 4 km -8, 20 km level, limit 220
   curves  30 km level with curves R 600 L / 1000 R / 2000 L / 400 R between straights, limit 160
   steps   speed limit steps 200/120/80/160/60/200 (EMU differs; TS9 100 at 15-16 km), level
   mixed   gradients, curves, limit steps and a 30 m neutral section at 12.0 km (determinism run)
   Geometry points every 50 m are integrated from the curvature so rt_path_geo can be tested. */
#include "test_paths.h"
#include <string.h>
#include <math.h>

#define MAXSEG 64
#define KM 1000000

typedef struct Builder {
    RtSpeedSeg sp[MAXSEG]; u32 nsp;
    RtGradeSeg gr[MAXSEG]; u32 ngr;
    RtCurveSeg cu[MAXSEG]; u32 ncu;
    RtObject   ob[MAXSEG]; u32 nob;
    s32 len;
} Builder;

static void speed(Builder *b, s32 s, int loco, int emu, int ts9)
{
    RtSpeedSeg *g = &b->sp[b->nsp++];
    memset(g, 0, sizeof(*g));
    g->s = s;
    g->kmh[RT_SPD_LOCO] = (u8)loco;
    g->kmh[RT_SPD_EMU] = (u8)emu;
    g->kmh[RT_SPD_TS9] = (u8)ts9;
}
static void grade(Builder *b, s32 s, int permille_x10)
{
    RtGradeSeg *g = &b->gr[b->ngr];
    s32 z = 0;
    if (b->ngr > 0) {   /* height continues from the previous segment */
        const RtGradeSeg *p = &b->gr[b->ngr - 1];
        z = p->z_mm + (s32)((double)(s - p->s) * p->permille_x10 / 10000.0);
    }
    b->ngr++;
    g->s = s; g->permille_x10 = (s16)permille_x10; g->pad = 0; g->z_mm = z;
}
static void curve(Builder *b, s32 s, s32 r)
{
    RtCurveSeg *c = &b->cu[b->ncu++];
    c->s = s; c->radius_m = r;
}
static void object(Builder *b, s32 s, int type, s32 aux)
{
    RtObject *o = &b->ob[b->nob++];
    memset(o, 0, sizeof(*o));
    o->s = s; o->type = (u8)type; o->aux = aux; o->name = -1;
}

static void *dup(RtArena *a, const void *src, u32 bytes)
{
    void *p = rt_alloc(a, bytes ? bytes : 1u);
    if (p && bytes) memcpy(p, src, bytes);
    return p;
}

static int finish(Builder *b, RtArena *a, RtPath *out)
{
    RtGeoPoint *geo;
    u32 ng = (u32)(b->len / 50000) + 1, i, ci = 0;
    double x = 0.0, y = 0.0, hdg = 0.0;
    memset(out, 0, sizeof(*out));
    out->length_mm = b->len;
    out->n_speed = b->nsp; out->speed = (const RtSpeedSeg *)dup(a, b->sp, b->nsp * sizeof(RtSpeedSeg));
    out->n_grade = b->ngr; out->grade = (const RtGradeSeg *)dup(a, b->gr, b->ngr * sizeof(RtGradeSeg));
    out->n_curve = b->ncu; out->curve = (const RtCurveSeg *)dup(a, b->cu, b->ncu * sizeof(RtCurveSeg));
    out->n_obj = b->nob; out->obj = (const RtObject *)dup(a, b->ob, b->nob * sizeof(RtObject));
    geo = (RtGeoPoint *)rt_alloc(a, ng * sizeof(RtGeoPoint));
    if (!geo || !out->speed || !out->grade || !out->curve || !out->obj) return 0;
    for (i = 0; i < ng; i++) {   /* drawing geometry (double is fine here: not in the sim step) */
        s32 s = (s32)i * 50000;
        geo[i].s = s; geo[i].x = (float)x; geo[i].y = (float)y; geo[i].z = rt_path_height(out, s);
        while (ci + 1 < b->ncu && b->cu[ci + 1].s <= s) ci++;
        if (b->ncu && b->cu[ci].radius_m != 0) hdg += 50.0 / (double)b->cu[ci].radius_m;
        x += 50.0 * cos(hdg); y += 50.0 * sin(hdg);
    }
    out->n_geo = ng; out->geo = geo;
    return 1;
}

const char *rt_test_path_names(void) { return "level climb10 crest curves steps mixed"; }

int rt_test_path(const char *name, RtArena *a, RtPath *out)
{
    static Builder b;   /* test code only: big, keep it off the stack */
    memset(&b, 0, sizeof(b));
    if (strcmp(name, "level") == 0) {
        b.len = 50 * KM; speed(&b, 0, 220, 220, 0); grade(&b, 0, 0); curve(&b, 0, 0);
    } else if (strcmp(name, "climb10") == 0) {
        b.len = 33 * KM; speed(&b, 0, 220, 220, 0); grade(&b, 0, 0); grade(&b, 3 * KM, 100); curve(&b, 0, 0);
    } else if (strcmp(name, "crest") == 0) {
        b.len = 33 * KM; speed(&b, 0, 220, 220, 0);
        grade(&b, 0, 0); grade(&b, 5 * KM, 80); grade(&b, 9 * KM, -80); grade(&b, 13 * KM, 0); curve(&b, 0, 0);
    } else if (strcmp(name, "curves") == 0) {
        b.len = 30 * KM; speed(&b, 0, 160, 160, 0); grade(&b, 0, 0);
        curve(&b, 0, 0); curve(&b, 5 * KM, 600); curve(&b, 6 * KM, 0); curve(&b, 8 * KM, -1000);
        curve(&b, 9 * KM, 0); curve(&b, 11 * KM, 2000); curve(&b, 12 * KM, 0); curve(&b, 14 * KM, -400);
        curve(&b, 15 * KM, 0);
    } else if (strcmp(name, "steps") == 0) {
        b.len = 40 * KM; grade(&b, 0, 0); curve(&b, 0, 0);
        speed(&b, 0, 200, 160, 0); speed(&b, 10 * KM, 120, 120, 0); speed(&b, 12 * KM, 80, 80, 0);
        speed(&b, 13 * KM, 160, 140, 0); speed(&b, 15 * KM, 160, 140, 100); speed(&b, 16 * KM, 160, 140, 0);
        speed(&b, 20 * KM, 60, 60, 0); speed(&b, 21 * KM, 200, 160, 0);
    } else if (strcmp(name, "mixed") == 0) {
        b.len = 40 * KM;
        speed(&b, 0, 160, 160, 0); speed(&b, 8 * KM, 200, 200, 0); speed(&b, 20 * KM, 120, 120, 0);
        speed(&b, 23 * KM, 160, 160, 0);
        grade(&b, 0, 0); grade(&b, 2 * KM, 45); grade(&b, 6 * KM, -30); grade(&b, 10 * KM, 0);
        grade(&b, 15 * KM, 100); grade(&b, 18 * KM, -62); grade(&b, 26 * KM, 12);
        curve(&b, 0, 0); curve(&b, 3 * KM, 1200); curve(&b, 4500000, 0); curve(&b, 21 * KM, -800);
        curve(&b, 22 * KM, 0);
        object(&b, 12 * KM, RT_OBJ_NEUTRAL_SECTION, 30000);
    } else return 0;
    return finish(&b, a, out);
}
