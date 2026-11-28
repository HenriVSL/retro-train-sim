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

#endif
