/* rt_pathx.h - extra path queries used by the sim (owned by T2, NOT part of the rt_path.h contract).
   Implemented in rt_path.cpp next to the contract queries. */
#ifndef RT_PATHX_H
#define RT_PATHX_H

#include "rt_path.h"

/* Index of the segment valid at s (last seg with seg.s <= s; 0 if s is before the first). -1 if n == 0. */
int rt_path_speed_index(const RtPath *p, s32 s);
int rt_path_grade_index(const RtPath *p, s32 s);
int rt_path_curve_index(const RtPath *p, s32 s);

/* Limit of one segment for a class, with the rt_path.h fallbacks (class -> LOCO -> EMU). 0 = no data. */
int rt_path_seg_kmh(const RtSpeedSeg *seg, int cls);

/* Lowest limit for class cls over [s0, s1] (e.g. the train's extent rear..front). 0 = no data at all. */
int rt_path_speed_min_kmh(const RtPath *p, s32 s0, s32 s1, int cls);

/* Next point after s where the limit for cls changes (looking up to `range_mm` ahead).
   Returns 1 and fills *s_next / *kmh_next, or 0 if none in range. */
int rt_path_next_speed_change(const RtPath *p, s32 s, int cls, s32 range_mm, s32 *s_next, int *kmh_next);

/* ---- T22: tilting-train speed class (Sm3 Pendolino; rule and numbers: docs/PHYSICS.md 9) --------------------------
   The Infra data have no tilting-train class (DATA.md), so it is DERIVED per speed segment from the curvature, using
   RATO 2 (2010) 2.6.3 and Liite 1 (Sm3/Sm6): curve speed V = sqrt(R (D + I) / 12.5) (km/h, m, mm), cant D <= 150 mm,
   cant deficiency I <= 130 mm conventional (V > 120 km/h; 105 below), I <= 293 mm for the Sm3; the tilt works above
   70 km/h in canted curves only. Integer maths only (deterministic everywhere). Per speed segment (limit Vc for the
   train's class):
     1. no curve in the segment (|R| = 0 or > r_straight_m), Vc <= 70, or a diverging switch on the path in it: Vc;
     2. R = the tightest radius in the segment. Is Vc set by that curve? With the normal cant Dn = min(8 Vc^2 / R,
        150) (RATO 2 2.6:6; < 20 mm = no cant: Vc) a conventional train may run Vconv = sqrt(R (Dn + I_conv) / 12.5).
        Vconv > Vc + 10: the curve allows more, the limit has other reasons: Vc. Vconv < Vc - 10: Vc is already
        beyond a conventional train in this curve, i.e. the EMU class already holds the tilting speed (as on the
        Kerava-Lahti oikorata, built for 220 km/h Sm3 / Sm6; RATO 2 Liite 1: tilting speeds are set with the Sm3's
        values): Vc. Else the curve sets Vc:
     3. cant assumed from Vc: D = 12.5 Vc^2 / R - I_conv, 20..150 mm; Vt = sqrt(R (D + 293) / 12.5), floored to
        5 km/h, capped at the line's design max = the highest Vc within 2 km before / after the segment, at 220 and
        at the train's vmax; never below Vc.
   With the tilt off (failure, KR% 0) a step-2 "-1" segment gets the conventional speed (rt_path_tilt_speeds conv).
   A baked tilting limit (a future rt_path.h class) would win over the rule (rt_path_tilt_speeds). */
typedef struct RtTiltRule {
    s32 i_tilt_mm;        /* 293: max cant deficiency, Sm3 (RATO 2 Liite 1) */
    s32 i_conv_hi_mm;     /* 130: conventional passenger trains above conv_hi_kmh (RATO 2 2.6.3.1) */
    s32 i_conv_lo_mm;     /* 105: otherwise */
    s32 conv_hi_kmh;      /* 120 */
    s32 d_min_mm;         /* 20: smallest cant used; less = the curve doesn't limit the speed */
    s32 d_max_mm;         /* 150: max cant (ballasted track) */
    s32 v_min_kmh;        /* 70: the tilt works above this speed only */
    s32 v_max_kmh;        /* 220: Sm3 max */
    s32 step_kmh;         /* 5: limits floored to this step */
    s32 window_mm;        /* 2000000: design max = highest conventional limit within this before / after */
    s32 r_straight_m;     /* 20000: larger radii count as straight */
    s32 normal_k;         /* 8: normal cant 8 V^2 / R (RATO 2 2.6:6): step 2 and the display cant */
    s32 band_kmh;         /* 10: step 2 curve-limited band */
} RtTiltRule;
extern const RtTiltRule rt_tilt_rule;

/* assumed cant (mm) of a curve of radius r_m whose conventional limit is vc_kmh (step 2); 0 = straight / not
   curve-limited */
int rt_tilt_cant_mm(int vc_kmh, s32 r_m);
/* step 2: 1 = the curve sets vc_kmh, 0 = it does not (straight, no cant, other reasons), -1 = vc_kmh is already
   beyond a conventional train (a tilting limit) */
int rt_tilt_curve_limited(int vc_kmh, s32 r_m);
/* tilting limit for a curve (steps 2-3) with the design cap; returns vc_kmh when the tilt gives nothing */
int rt_tilt_curve_kmh(int vc_kmh, s32 r_m, int cap_kmh);
/* display cant (mm, >= 0) for the camera: max(normal cant 8 Vc^2 / R, assumed cant), <= 150; 0 on straights */
int rt_path_cant_mm(int vc_kmh, s32 r_m);
/* out[0 .. p->n_speed-1] = p->speed with kmh[cls] replaced by the tilting limit, conv[] (may be 0) = the limits of the
   same train with its tilt OFF: p->speed, except where step 2 found the class already holding a tilting limit
   (-1): there Vconv floored to 5 km/h (at least the loco-hauled class) - RATO 2 Liite 1: with the tilt off the
   speed is the conventional stock's. Same segmentation as p->speed, so the sim switches between the arrays at any
   time. vmax_kmh = the train's max speed. Returns the number of segments raised in out[]; *n_lowered (may be 0) =
   segments lowered in conv[]. */
int rt_path_tilt_speeds(const RtPath *p, int cls, int vmax_kmh, RtSpeedSeg *out, RtSpeedSeg *conv, int *n_lowered);

#endif
