/* rt_types.h - basic types for the portable Rata sim core.
   Must compile with VC6 (C++ mode), Mac clang (C++98/C++11) and later devkitARM g++.
   No <stdint.h> (VC6 lacks it), no long long. */
#ifndef RT_TYPES_H
#define RT_TYPES_H

typedef signed char    s8;
typedef unsigned char  u8;
typedef signed short   s16;
typedef unsigned short u16;
typedef signed int     s32;   /* int is 32-bit on all our targets (Win32, macOS, ARM9) */
typedef unsigned int   u32;

#define RT_MM_PER_M 1000

/* Host-supplied arena: the core never calls malloc itself. */
typedef struct RtArena {
    u8 *base;
    u32 size;
    u32 used;
} RtArena;

void *rt_alloc(RtArena *a, u32 bytes);   /* 8-byte aligned; returns 0 when full */

#endif
