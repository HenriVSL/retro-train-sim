/* rt_math.h - tiny float helpers for the sim core (T2), and THE FLOAT RULES for bit-exact replays.

   Measured 2026-11-25 (simcli/probe): 86Box's emulated x87 ignores the precision-control bits and computes every
   operation in host double; values stay double while they live in FPU registers. Mac clang (NEON) rounds every
   operation to float. Real x87 under D3D runs at 24-bit precision. One result for all three needs:

   RULE 1  One float operation per statement: every + - * / result is ASSIGNED to a float variable before it is
           used again (VC6 /Op stores every assignment to memory = rounds to float). A single operation on two
           floats evaluated in double (or 80-bit) and then rounded to float gives the correctly rounded float
           result (53 >= 2*24+2), so all three platforms agree. `a = b * c + d` is two operations: split it.
           Also: no expressions inside comparisons (`if (a < b * c)`), as arguments of inline helpers or in
           return statements - compute into a variable first. VC6 also folds constants across a chain
           (y * 3.6f * 0.2f became y * 0.72f even with /Op), another reason for one op per statement.
   RULE 2  Float literals with an f suffix; no double anywhere in the step (clang -Wdouble-promotion).
   RULE 3  No int above 2^24 converted to float inside the step (positions in mm: use differences of nearby
           positions). (float)small_int is exact everywhere.
   RULE 4  Mac: -ffp-contract=off (no fused multiply-add). VC6: /Op.
   RULE 5  Values that decay towards a target snap to it (rt_approach eps) so nothing becomes denormal.
   Unary minus, fabs, comparisons and min/max are exact and need no care.
   Check: simcli -hash on the Mac and on VC6 (VM) must print the same hash (docs/PHYSICS.md). */
#ifndef RT_MATH_H
#define RT_MATH_H

#include "rt_types.h"

#define RT_G        9.81f
#define RT_KMH2MS   0.2777778f      /* 1/3.6 */
#define RT_MS2KMH   3.6f

static inline float rt_absf(float x) { return x < 0.0f ? -x : x; }
static inline float rt_minf(float a, float b) { return a < b ? a : b; }
static inline float rt_maxf(float a, float b) { return a > b ? a : b; }
static inline float rt_clampf(float x, float lo, float hi) { return x < lo ? lo : (x > hi ? hi : x); }
static inline int   rt_mini(int a, int b) { return a < b ? a : b; }

/* floor for the s32 range, without libm (cast truncates towards zero) */
static inline s32 rt_floor_s32(float x)
{
    s32 i = (s32)x;
    if (x < 0.0f && (float)i != x) i--;
    return i;
}

/* Move x towards target: first-order lag with time constant tau (s), capped at rate (units/s).
   Snaps to the target when closer than eps so values never creep into denormals. (RULE 1 style) */
static inline float rt_approach(float x, float target, float tau, float rate, float dt, float eps)
{
    float d, ad, step, lim, nlim;
    d = target - x;
    ad = rt_absf(d);
    if (ad < eps) return target;
    step = d * dt;
    step = step / tau;
    lim = rate * dt;
    nlim = -lim;
    if (step > lim) step = lim;
    if (step < nlim) step = nlim;
    if (rt_absf(step) > ad) step = d;
    x = x + step;
    return x;
}

/* Move x linearly towards target at rate (units/s). */
static inline float rt_ramp(float x, float target, float rate, float dt)
{
    float d, m, nm;
    d = target - x;
    m = rate * dt;
    nm = -m;
    if (d > m) { x = x + m; return x; }
    if (d < nm) { x = x - m; return x; }
    return target;
}

#endif
