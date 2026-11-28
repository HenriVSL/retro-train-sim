/* rt_arena.cpp - the host-supplied memory arena (rt_types.h). The core never calls malloc. (T2) */
#include "rt_types.h"
#include <string.h>

void *rt_alloc(RtArena *a, u32 bytes)
{
    u32 start, end;
    if (!a || !a->base) return 0;
    start = (a->used + 7u) & ~7u;                 /* 8-byte alignment (relative to base; hosts pass aligned bases) */
    end = start + bytes;
    if (end < start || end > a->size) return 0;   /* overflow or full */
    a->used = end;
    memset(a->base + start, 0, bytes);            /* zeroed memory: structs start in a known state */
    return a->base + start;
}
