/* rt_path.cpp - queries over an RtPath (contract in rt_path.h, extras in rt_pathx.h). (T2)
   All lookups are binary searches over arrays sorted by s; nothing allocates. Before the first segment the
   first segment's value applies; after the last, the last one's. */
#include "rt_path.h"
#include "rt_pathx.h"
#include <math.h>

/* generic "last element with elem.s <= s" over an array of structs whose first member is s32 s */
static int last_le(const void *base, u32 n, u32 stride, s32 s)
{
    int lo = 0, hi = (int)n - 1, ans = 0;
    const u8 *b = (const u8 *)base;
    if (n == 0) return -1;
    while (lo <= hi) {
        int mid = (lo + hi) >> 1;
        s32 ms = *(const s32 *)(b + (u32)mid * stride);
        if (ms <= s) { ans = mid; lo = mid + 1; }
        else hi = mid - 1;
    }
    return ans;
}

int rt_path_speed_index(const RtPath *p, s32 s) { return last_le(p->speed, p->n_speed, sizeof(RtSpeedSeg), s); }
int rt_path_grade_index(const RtPath *p, s32 s) { return last_le(p->grade, p->n_grade, sizeof(RtGradeSeg), s); }
int rt_path_curve_index(const RtPath *p, s32 s) { return last_le(p->curve, p->n_curve, sizeof(RtCurveSeg), s); }

int rt_path_seg_kmh(const RtSpeedSeg *seg, int cls)
{
    int v = 0;
    if (cls >= 0 && cls < RT_SPD_NCLASS) v = seg->kmh[cls];
    if (v == 0) v = seg->kmh[RT_SPD_LOCO];
    if (v == 0) v = seg->kmh[RT_SPD_EMU];
    return v;
}

int rt_path_speed_kmh(const RtPath *p, s32 s, int cls)
{
    int i = rt_path_speed_index(p, s);
    if (i < 0) return 0;
    return rt_path_seg_kmh(&p->speed[i], cls);
}

int rt_path_speed_min_kmh(const RtPath *p, s32 s0, s32 s1, int cls)
{
    int i0 = rt_path_speed_index(p, s0), i, best = 0;
    if (i0 < 0) return 0;
    for (i = i0; i < (int)p->n_speed; i++) {
        int v;
        if (i > i0 && p->speed[i].s > s1) break;      /* the segment valid at s0 always counts */
        v = rt_path_seg_kmh(&p->speed[i], cls);
        if (v > 0 && (best == 0 || v < best)) best = v;
    }
    return best;
}

int rt_path_next_speed_change(const RtPath *p, s32 s, int cls, s32 range_mm, s32 *s_next, int *kmh_next)
{
    int i = rt_path_speed_index(p, s), cur;
    if (i < 0) return 0;
    cur = rt_path_seg_kmh(&p->speed[i], cls);
    for (i = i + 1; i < (int)p->n_speed; i++) {
        int v;
        if (p->speed[i].s - s > range_mm) break;
        v = rt_path_seg_kmh(&p->speed[i], cls);
        if (v != cur) { *s_next = p->speed[i].s; *kmh_next = v; return 1; }
    }
    return 0;
}

float rt_path_grade(const RtPath *p, s32 s)
{
    int i = rt_path_grade_index(p, s);
    float g;
    if (i < 0) return 0.0f;
    g = (float)p->grade[i].permille_x10;            /* stored before returning: rt_math.h RULE 1 */
    g = g * 0.1f;
    return g;
}

float rt_path_height(const RtPath *p, s32 s)
{
    int i = rt_path_grade_index(p, s);
    const RtGradeSeg *g;
    float dm, k, z;
    if (i < 0) return 0.0f;
    g = &p->grade[i];
    /* z = z_mm / 1000 + (s - seg.s) / 1000 x permille_x10 / 10000 (drawing only; one op per statement anyway) */
    dm = (float)(s - g->s);
    dm = dm * 0.001f;                                /* metres past the segment start (may be < 0 before seg 0) */
    k = (float)g->permille_x10;
    k = k * 0.0001f;
    dm = dm * k;
    z = (float)g->z_mm;
    z = z * 0.001f;
    z = z + dm;
    return z;
}

s32 rt_path_radius(const RtPath *p, s32 s)
{
    int i = rt_path_curve_index(p, s);
    if (i < 0) return 0;
    return p->curve[i].radius_m;
}

u32 rt_path_first_obj(const RtPath *p, s32 s)
{
    u32 lo = 0, hi = p->n_obj;                       /* lower bound: first obj.s >= s, n_obj if none */
    while (lo < hi) {
        u32 mid = (lo + hi) >> 1;
        if (p->obj[mid].s < s) lo = mid + 1;
        else hi = mid;
    }
    return lo;
}

/* Drawing only (not in the sim step, so double atan2 is fine here). Heading in radians, maths convention:
   0 = +x (east), pi/2 = +y (north). Without geometry the path is a straight line along +x.
   T9: x/y follow a cubic Hermite (Catmull-Rom with tangents from the neighbouring points, scaled for uneven s
   spacing) and the heading is the curve's derivative, so neither position nor heading has a kink at the points.
   z is linear (the points carry the GRAD height). Outside the first/last point: linear extrapolation.
   Float rules (rt_math.h) kept anyway: one operation per statement. */
static void geo_tangent(const RtPath *p, int i, float *tx, float *ty)
{
    /* derivative d(x,y)/ds at point i in m per m: (p[i+1] - p[i-1]) / (s[i+1] - s[i-1]), one-sided at the ends */
    int a = i > 0 ? i - 1 : i, b = i < (int)p->n_geo - 1 ? i + 1 : i;
    float ds, dx, dy;
    ds = (float)(p->geo[b].s - p->geo[a].s);
    dx = p->geo[b].x - p->geo[a].x;
    dy = p->geo[b].y - p->geo[a].y;
    if (ds <= 0.0f) { *tx = 0.0f; *ty = 0.0f; return; }
    dx = dx / ds;
    dy = dy / ds;
    *tx = dx;                              /* per mm of s */
    *ty = dy;
}

void rt_path_geo(const RtPath *p, s32 s, float *x, float *y, float *z, float *heading)
{
    int i;
    const RtGeoPoint *a, *b;
    float t, dx, dy, segl, m1x, m1y, m2x, m2y, t2, t3, h01, h10, h11, d01, d10, d11, u, v, w, px, py;
    if (p->n_geo < 2) {
        *x = (float)s * 0.001f; *y = 0.0f; *z = rt_path_height(p, s); *heading = 0.0f;
        if (p->n_geo == 1) { *x += p->geo[0].x; *y = p->geo[0].y; }
        return;
    }
    i = last_le(p->geo, p->n_geo, sizeof(RtGeoPoint), s);
    if (i >= (int)p->n_geo - 1) i = (int)p->n_geo - 2;
    a = &p->geo[i]; b = &p->geo[i + 1];
    t = (b->s > a->s) ? (float)(s - a->s) / (float)(b->s - a->s) : 0.0f;  /* < 0 or > 1 extrapolates at the ends */
    dx = b->x - a->x;
    dy = b->y - a->y;
    w = b->z - a->z;
    w = w * t;
    *z = a->z + w;
    if (t < 0.0f || t > 1.0f) {
        u = dx * t;
        v = dy * t;
        *x = a->x + u;
        *y = a->y + v;
        *heading = (dx == 0.0f && dy == 0.0f) ? 0.0f : (float)atan2((double)dy, (double)dx);
        return;
    }
    /* tangents in "per segment" units: d/ds x segment length */
    segl = (float)(b->s - a->s);
    geo_tangent(p, i, &m1x, &m1y);
    geo_tangent(p, i + 1, &m2x, &m2y);
    m1x = m1x * segl; m1y = m1y * segl;
    m2x = m2x * segl; m2y = m2y * segl;
    /* Hermite basis relative to a: pos = a + h01 (b - a) + h10 m1 + h11 m2 */
    t2 = t * t;
    t3 = t2 * t;
    h01 = 3.0f * t2;                       /* -2t^3 + 3t^2 */
    u = 2.0f * t3;
    h01 = h01 - u;
    h10 = 2.0f * t2;                       /* t^3 - 2t^2 + t */
    h10 = t3 - h10;
    h10 = h10 + t;
    h11 = t3 - t2;                         /* t^3 - t^2 */
    px = h01 * dx;
    u = h10 * m1x;
    px = px + u;
    u = h11 * m2x;
    px = px + u;
    py = h01 * dy;
    u = h10 * m1y;
    py = py + u;
    u = h11 * m2y;
    py = py + u;
    *x = a->x + px;
    *y = a->y + py;
    /* derivative: d01 = 6t - 6t^2, d10 = 3t^2 - 4t + 1, d11 = 3t^2 - 2t */
    d01 = 6.0f * t;
    u = 6.0f * t2;
    d01 = d01 - u;
    w = 3.0f * t2;
    u = 4.0f * t;
    d10 = w - u;
    d10 = d10 + 1.0f;
    u = 2.0f * t;
    d11 = w - u;
    px = d01 * dx;
    u = d10 * m1x;
    px = px + u;
    u = d11 * m2x;
    px = px + u;
    py = d01 * dy;
    u = d10 * m1y;
    py = py + u;
    u = d11 * m2y;
    py = py + u;
    *heading = (px == 0.0f && py == 0.0f) ? 0.0f : (float)atan2((double)py, (double)px);
}
