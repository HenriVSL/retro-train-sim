/* rt_pathload.h - load a baked path (.rrp, docs/FORMAT.md) from a memory block into an RtPath.
   Owner: T1 (route baker). The host reads the file; the core never touches files. */
#ifndef RT_PATHLOAD_H
#define RT_PATHLOAD_H

#include "rt_types.h"
#include "rt_path.h"

/* File layout constants (see docs/FORMAT.md). */
#define RT_RRP_MAGIC0 'R'
#define RT_RRP_MAGIC1 'T'
#define RT_RRP_MAGIC2 'R'
#define RT_RRP_MAGIC3 'P'
#define RT_RRP_HEADER_SIZE 16    /* magic, version, file size, section count */
#define RT_RRP_SECT_SIZE   16    /* id[4], offset, bytes, count */

/* On-disk element sizes (little-endian, packed exactly like this, independent of compiler padding). */
#define RT_RRP_PATH_SIZE   16    /* s32 length_mm, s32 origin_e, s32 origin_n, u32 flags */
#define RT_RRP_SPEED_SIZE  12    /* s32 s, u8 kmh[8] */
#define RT_RRP_GRADE_SIZE  12    /* s32 s, s16 permille_x10, s16 pad, s32 z_mm */
#define RT_RRP_CURVE_SIZE   8    /* s32 s, s32 radius_m */
#define RT_RRP_OBJ_SIZE    24    /* s32 s, u8 type, u8 aspects, u16 flags, s32 aux, s32 aux2, s32 lateral_mm, s16 name, s16 pad */
#define RT_RRP_STATION_SIZE 8    /* s16 name, s16 code, s32 s_ref */
#define RT_RRP_GEO_SIZE    16    /* s32 s, f32 x, f32 y, f32 z */
#define RT_RRP_VTRK_SIZE   12    /* u32 first_pt, u32 n_pt, u8 kind, u8 electrified, u16 flags (v2, optional) */
#define RT_RRP_VTPT_SIZE   12    /* f32 x, f32 y, f32 z (v2, optional) */
#define RT_RRP_LANE_SIZE   12    /* s32 s, s32 lateral_mm, s32 dz_mm (v3, optional) */
#define RT_RRP_MIN_VERSION  1    /* oldest file version the loader accepts (current: RT_PATH_VERSION) */

enum RtLoadErr {
    RT_LOAD_OK       =  0,
    RT_LOAD_BADMAGIC = -1,   /* not an .rrp / .svc file */
    RT_LOAD_VERSION  = -2,   /* version outside RT_RRP_MIN_VERSION..RT_PATH_VERSION / differs from RT_SVC_VERSION */
    RT_LOAD_SIZE     = -3,   /* file size field disagrees with the block, or truncated */
    RT_LOAD_SECTION  = -4,   /* missing section, section out of bounds or wrong element size */
    RT_LOAD_NOMEM    = -5,   /* arena full */
    RT_LOAD_DATA     = -6,   /* inconsistent contents (unsorted s, bad string index, unknown type...) */
    RT_LOAD_SYNTAX   = -7    /* .svc: malformed line */
};

/* Parse an .rrp block. All arrays (and strings) are copied into the arena, so the block can be freed
   afterwards. Returns RT_LOAD_OK or a negative RtLoadErr; *out is zeroed on failure. */
int rt_path_load(const void *data, u32 size, RtArena *a, RtPath *out);

/* Optional: find the META text section (key = value lines, UTF-8) without loading. Returns a pointer
   into the block and its length, or 0 if absent / invalid. */
const char *rt_path_meta(const void *data, u32 size, u32 *len_out);

/* Short English text for an RtLoadErr (for logs). */
const char *rt_load_errstr(int err);

#endif
