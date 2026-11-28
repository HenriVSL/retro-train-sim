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

/* ==== T22: tilting-train speed class (rule in rt_pathx.h, docs/PHYSICS.md 9). Integer maths only. ==== */
const RtTiltRule rt_tilt_rule = {
    293, 130, 105, 120,     /* I Sm3, I conventional > 120 km/h / below, the 120 km/h step */
    20, 150,                /* cant min / max */
    70, 220, 5,             /* tilt works above 70; Sm3 max 220; 5 km/h steps */
    2000000,                /* design max window: 2 km each side */
    20000,                  /* straight above R 20 km */
    8,                      /* normal cant 8 V^2 / R */
    10                      /* curve-limited when the conventional curve speed is within 10 km/h of the limit */
};
#define TR rt_tilt_rule

static s32 isqrt_s32(s32 x)
{
    u32 v = (u32)x, r = 0u, b = 1u << 30;
    if (x <= 0) return 0;
    while (b > v) b >>= 2;
    while (b) {
        if (v >= r + b) { v -= r + b; r = (r >> 1) + b; }
        else r >>= 1;
        b >>= 2;
    }
    return (s32)r;
}

static s32 abs_r(s32 r_m)
{
    s32 r = r_m < 0 ? -r_m : r_m;
    if (r > TR.r_straight_m) r = 0;
    return r;
}

int rt_tilt_cant_mm(int vc_kmh, s32 r_m)
{
    s32 r = abs_r(r_m), e, d;
    if (r == 0 || vc_kmh <= 0) return 0;
    e = (25 * vc_kmh * vc_kmh) / (2 * r);          /* 12.5 V^2 / R = cant + deficiency the limit uses */
    d = e - (vc_kmh > TR.conv_hi_kmh ? TR.i_conv_hi_mm : TR.i_conv_lo_mm);
    if (d < TR.d_min_mm) return 0;
    if (d > TR.d_max_mm) d = TR.d_max_mm;
    return (int)d;
}

int rt_tilt_curve_limited(int vc_kmh, s32 r_m)
{
    s32 r = abs_r(r_m), dn, vconv;
    if (r == 0 || vc_kmh <= 0) return 0;
    dn = (TR.normal_k * vc_kmh * vc_kmh) / r;       /* normal cant for the line speed, 8 V^2 / R */
    if (dn > TR.d_max_mm) dn = TR.d_max_mm;
    if (dn < TR.d_min_mm) return 0;                  /* (practically) no cant: the tilt does not act */
    vconv = isqrt_s32((2 * r * (dn + (vc_kmh > TR.conv_hi_kmh ? TR.i_conv_hi_mm : TR.i_conv_lo_mm))) / 25);
    if (vconv > vc_kmh + TR.band_kmh) return 0;      /* the curve allows more: the limit has other reasons */
    if (vconv < vc_kmh - TR.band_kmh) return -1;     /* beyond a conventional train: already a tilting limit */
    return 1;
}

int rt_tilt_curve_kmh(int vc_kmh, s32 r_m, int cap_kmh)
{
    s32 r = abs_r(r_m), d, v;
    if (vc_kmh <= TR.v_min_kmh || r == 0) return vc_kmh;
    if (rt_tilt_curve_limited(vc_kmh, r) != 1) return vc_kmh;
    d = rt_tilt_cant_mm(vc_kmh, r);
    if (d <= 0) return vc_kmh;
    v = isqrt_s32((2 * r * (d + TR.i_tilt_mm)) / 25);   /* sqrt(R (D + I) / 12.5) */
    v = v - v % TR.step_kmh;
    if (v > cap_kmh) v = cap_kmh;
    if (v > TR.v_max_kmh) v = TR.v_max_kmh;
    if (v < vc_kmh) v = vc_kmh;
    return (int)v;
}

int rt_path_cant_mm(int vc_kmh, s32 r_m)
{
    s32 r = abs_r(r_m), n, d;
    if (r == 0 || vc_kmh <= 0) return 0;
    n = (TR.normal_k * vc_kmh * vc_kmh) / r;
    d = rt_tilt_cant_mm(vc_kmh, r);
    if (d > n) n = d;
    if (n > TR.d_max_mm) n = TR.d_max_mm;
    return (int)n;
}

/* a baked tilting-train limit for the segment (0 = none): the Infra data have none; when rt_path.h gets a tilting
   class (T21 / main session), return seg->kmh[that class] here */
static int baked_tilt_kmh(const RtSpeedSeg *seg)
{
    (void)seg;
    return 0;
}

/* step 2 "-1": what a conventional train may run there: Vconv (normal cant) floored to 5 km/h, at least the
   loco-hauled class, never above vc */
static int conv_fallback_kmh(const RtSpeedSeg *sg, int vc, s32 r)
{
    s32 dn = (TR.normal_k * vc * vc) / r, v;
    int l = sg->kmh[RT_SPD_LOCO];
    if (dn > TR.d_max_mm) dn = TR.d_max_mm;
    v = isqrt_s32((2 * r * (dn + (vc > TR.conv_hi_kmh ? TR.i_conv_hi_mm : TR.i_conv_lo_mm))) / 25);
    v = v - v % TR.step_kmh;
    if (l > v) v = l;
    if (v > vc) v = vc;
    return (int)v;
}

int rt_path_tilt_speeds(const RtPath *p, int cls, int vmax_kmh, RtSpeedSeg *out, RtSpeedSeg *conv, int *n_lowered)
{
    u32 i, k;
    int n_raised = 0, n_low = 0;
    if (cls < 0 || cls >= RT_SPD_NCLASS) cls = RT_SPD_EMU;
    if (vmax_kmh <= 0 || vmax_kmh > TR.v_max_kmh) vmax_kmh = TR.v_max_kmh;
    for (i = 0; i < p->n_speed; i++) {
        const RtSpeedSeg *sg = &p->speed[i];
        s32 s0 = sg->s, s1 = i + 1 < p->n_speed ? p->speed[i + 1].s : p->length_mm, rmin = 0, w0, w1;
        int vc = rt_path_seg_kmh(sg, cls), cap = 0, v, j, div = 0, b = baked_tilt_kmh(sg);
        u32 o;
        out[i] = *sg;
        if (conv) conv[i] = *sg;
        if (b > 0) {                                /* baked data win */
            if (b > vmax_kmh) b = vmax_kmh;
            if (b > vc) { out[i].kmh[cls] = (u8)b; n_raised++; }
            continue;
        }
        if (vc <= TR.v_min_kmh) continue;
        /* tightest curve in [s0, s1) */
        j = rt_path_curve_index(p, s0);
        for (; j >= 0 && j < (int)p->n_curve; j++) {
            s32 r;
            if (p->curve[j].s >= s1) break;
            if (j + 1 < (int)p->n_curve && p->curve[j + 1].s <= s0) continue;
            r = abs_r(p->curve[j].radius_m);
            if (r > 0 && (rmin == 0 || r < rmin)) rmin = r;
        }
        if (rmin == 0) continue;
        /* a diverging switch on the path within the segment: switch speeds stay (no tilt in diverging tracks) */
        for (o = rt_path_first_obj(p, s0); o < p->n_obj && p->obj[o].s < s1; o++)
            if (p->obj[o].type == RT_OBJ_SWITCH && (p->obj[o].flags & RT_OBJF_DIVERGING)) { div = 1; break; }
        if (div) continue;
        /* the line's design max: the highest conventional limit within the window */
        w0 = s0 - TR.window_mm;
        w1 = s1 + TR.window_mm;
        for (k = (u32)rt_path_speed_index(p, w0); k < p->n_speed && p->speed[k].s < w1; k++) {
            int l = rt_path_seg_kmh(&p->speed[k], cls);
            if (l > cap) cap = l;
        }
        if (cap > vmax_kmh) cap = vmax_kmh;
        if (rt_tilt_curve_limited(vc, rmin) < 0) {          /* already a tilting limit: lower the conventional one */
            v = conv_fallback_kmh(sg, vc, rmin);
            if (conv && v < vc) { conv[i].kmh[cls] = (u8)v; n_low++; }
            continue;
        }
        v = rt_tilt_curve_kmh(vc, rmin, cap);
        if (v > vc) { out[i].kmh[cls] = (u8)v; n_raised++; }
    }
    if (n_lowered) *n_lowered = n_low;
    return n_raised;
}
