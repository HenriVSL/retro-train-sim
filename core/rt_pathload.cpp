/* rt_pathload.cpp - .rrp loader (docs/FORMAT.md). Owner: T1.
   Portable C-style C++ (VC6, clang, devkitARM): reads fields byte by byte as little-endian, so struct
   padding and host alignment don't matter. */
#include <string.h>
#include "rt_pathload.h"

static u32 rd_u32(const u8 *p) { return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24); }
static s32 rd_s32(const u8 *p) { return (s32)rd_u32(p); }
static u16 rd_u16(const u8 *p) { return (u16)(p[0] | (p[1] << 8)); }
static s16 rd_s16(const u8 *p) { return (s16)rd_u16(p); }
static float rd_f32(const u8 *p)
{
    u32 v = rd_u32(p);
    float f;
    memcpy(&f, &v, 4);
    return f;
}

typedef struct RrpSect {
    const u8 *ptr;
    u32 bytes;
    u32 count;
    int present;
} RrpSect;

/* Find a section by id; checks that it lies inside the block. Returns 0 ok, -1 bad table, 1 absent. */
static int find_sect(const u8 *b, u32 size, const char *id, RrpSect *out)
{
    u32 n, i, off, bytes;
    const u8 *e;
    out->ptr = 0; out->bytes = 0; out->count = 0; out->present = 0;
    n = rd_u32(b + 12);
    if (n > 64 || RT_RRP_HEADER_SIZE + n * RT_RRP_SECT_SIZE > size) return -1;
    for (i = 0; i < n; i++) {
        e = b + RT_RRP_HEADER_SIZE + i * RT_RRP_SECT_SIZE;
        if (e[0] != (u8)id[0] || e[1] != (u8)id[1] || e[2] != (u8)id[2] || e[3] != (u8)id[3]) continue;
        off = rd_u32(e + 4);
        bytes = rd_u32(e + 8);
        if (off > size || bytes > size - off) return -1;
        out->ptr = b + off;
        out->bytes = bytes;
        out->count = rd_u32(e + 12);
        out->present = 1;
        return 0;
    }
    return 1;
}

/* Fixed-size section: must be present, bytes == count * esize, count <= limit. */
static int get_fixed(const u8 *b, u32 size, const char *id, u32 esize, RrpSect *s)
{
    int r = find_sect(b, size, id, s);
    if (r != 0) return RT_LOAD_SECTION;
    if (s->count > 0x00ffffff || s->bytes != s->count * esize) return RT_LOAD_SECTION;
    return RT_LOAD_OK;
}

const char *rt_load_errstr(int err)
{
    switch (err) {
    case RT_LOAD_OK:       return "ok";
    case RT_LOAD_BADMAGIC: return "bad magic (not a Rata file)";
    case RT_LOAD_VERSION:  return "unsupported version";
    case RT_LOAD_SIZE:     return "size mismatch / truncated";
    case RT_LOAD_SECTION:  return "missing or malformed section";
    case RT_LOAD_NOMEM:    return "arena full";
    case RT_LOAD_DATA:     return "inconsistent data";
    case RT_LOAD_SYNTAX:   return "syntax error";
    }
    return "unknown error";
}

static int check_header(const u8 *b, u32 size)
{
    if (!b || size < RT_RRP_HEADER_SIZE) return RT_LOAD_SIZE;
    if (b[0] != RT_RRP_MAGIC0 || b[1] != RT_RRP_MAGIC1 || b[2] != RT_RRP_MAGIC2 || b[3] != RT_RRP_MAGIC3)
        return RT_LOAD_BADMAGIC;
    if (rd_u32(b + 4) < RT_RRP_MIN_VERSION || rd_u32(b + 4) > RT_PATH_VERSION) return RT_LOAD_VERSION;
    if (rd_u32(b + 8) != size) return RT_LOAD_SIZE;
    return RT_LOAD_OK;
}

const char *rt_path_meta(const void *data, u32 size, u32 *len_out)
{
    const u8 *b = (const u8 *)data;
    RrpSect s;
    if (len_out) *len_out = 0;
    if (check_header(b, size) != RT_LOAD_OK) return 0;
    if (find_sect(b, size, "META", &s) != 0) return 0;
    if (len_out) *len_out = s.bytes;
    return (const char *)s.ptr;
}

int rt_path_load(const void *data, u32 size, RtArena *a, RtPath *out)
{
    const u8 *b = (const u8 *)data;
    const u8 *p;
    RrpSect sp, ss, sg, sc, so, st, sgeo, sstr, svt, svp, sln;
    RtSpeedSeg *speed = 0;
    RtGradeSeg *grade = 0;
    RtCurveSeg *curve = 0;
    RtObject   *obj = 0;
    RtStation  *station = 0;
    RtGeoPoint *geo = 0;
    RtVisTrack *vtrack = 0;
    RtVisPoint *vpt = 0;
    RtLaneSample *lane = 0;
    char **str = 0;
    u32 i, k, nstr;
    s32 len, prev;
    int r;

    memset(out, 0, sizeof(*out));
    r = check_header(b, size);
    if (r != RT_LOAD_OK) return r;

    if ((r = get_fixed(b, size, "PATH", RT_RRP_PATH_SIZE, &sp)) != 0) return r;
    if (sp.count != 1) return RT_LOAD_SECTION;
    if ((r = get_fixed(b, size, "SPED", RT_RRP_SPEED_SIZE, &ss)) != 0) return r;
    if ((r = get_fixed(b, size, "GRAD", RT_RRP_GRADE_SIZE, &sg)) != 0) return r;
    if ((r = get_fixed(b, size, "CURV", RT_RRP_CURVE_SIZE, &sc)) != 0) return r;
    if ((r = get_fixed(b, size, "OBJS", RT_RRP_OBJ_SIZE, &so)) != 0) return r;
    if ((r = get_fixed(b, size, "STAT", RT_RRP_STATION_SIZE, &st)) != 0) return r;
    if ((r = get_fixed(b, size, "GEOP", RT_RRP_GEO_SIZE, &sgeo)) != 0) return r;
    /* T12 neighbouring tracks (v2): both sections or neither */
    r = find_sect(b, size, "VTRK", &svt);
    if (r < 0) return RT_LOAD_SECTION;
    k = (u32)(r == 0);
    r = find_sect(b, size, "VTPT", &svp);
    if (r < 0 || (u32)(r == 0) != k) return RT_LOAD_SECTION;
    if (k) {
        if (svt.count > 0x00ffffff || svt.bytes != svt.count * RT_RRP_VTRK_SIZE) return RT_LOAD_SECTION;
        if (svp.count > 0x00ffffff || svp.bytes != svp.count * RT_RRP_VTPT_SIZE) return RT_LOAD_SECTION;
    }
    /* T15 lane (v3): optional */
    r = find_sect(b, size, "LANE", &sln);
    if (r < 0) return RT_LOAD_SECTION;
    if (r == 0 && (sln.count > 0x00ffffff || sln.bytes != sln.count * RT_RRP_LANE_SIZE)) return RT_LOAD_SECTION;
    if (find_sect(b, size, "STRS", &sstr) != 0) return RT_LOAD_SECTION;
    nstr = sstr.count;
    if (nstr > 32767 || sstr.bytes < nstr * 4) return RT_LOAD_SECTION;

    len = rd_s32(sp.ptr);
    if (len <= 0) return RT_LOAD_DATA;
    if (ss.count < 1 || sg.count < 1 || sc.count < 1) return RT_LOAD_DATA;   /* profiles start at s = 0 */

    /* allocate everything first */
    speed   = (RtSpeedSeg *)rt_alloc(a, ss.count * (u32)sizeof(RtSpeedSeg));
    grade   = (RtGradeSeg *)rt_alloc(a, sg.count * (u32)sizeof(RtGradeSeg));
    curve   = (RtCurveSeg *)rt_alloc(a, sc.count * (u32)sizeof(RtCurveSeg));
    obj     = so.count   ? (RtObject *)rt_alloc(a, so.count * (u32)sizeof(RtObject)) : 0;
    station = st.count   ? (RtStation *)rt_alloc(a, st.count * (u32)sizeof(RtStation)) : 0;
    geo     = sgeo.count ? (RtGeoPoint *)rt_alloc(a, sgeo.count * (u32)sizeof(RtGeoPoint)) : 0;
    str     = nstr       ? (char **)rt_alloc(a, nstr * (u32)sizeof(char *)) : 0;
    vtrack  = svt.count  ? (RtVisTrack *)rt_alloc(a, svt.count * (u32)sizeof(RtVisTrack)) : 0;
    vpt     = svp.count  ? (RtVisPoint *)rt_alloc(a, svp.count * (u32)sizeof(RtVisPoint)) : 0;
    lane    = sln.count  ? (RtLaneSample *)rt_alloc(a, sln.count * (u32)sizeof(RtLaneSample)) : 0;
    if (!speed || !grade || !curve || (so.count && !obj) || (st.count && !station) || (sgeo.count && !geo)
        || (nstr && !str) || (svt.count && !vtrack) || (svp.count && !vpt) || (sln.count && !lane))
        return RT_LOAD_NOMEM;

    /* strings: u32 offsets (relative to the section start), each NUL-terminated inside the section */
    for (i = 0; i < nstr; i++) {
        u32 off = rd_u32(sstr.ptr + i * 4), n;
        const u8 *sb;
        if (off < nstr * 4 || off >= sstr.bytes) return RT_LOAD_DATA;
        sb = sstr.ptr + off;
        n = 0;
        while (off + n < sstr.bytes && sb[n] != 0) n++;
        if (off + n >= sstr.bytes) return RT_LOAD_DATA;          /* no terminator */
        str[i] = (char *)rt_alloc(a, n + 1);
        if (!str[i]) return RT_LOAD_NOMEM;
        memcpy(str[i], sb, n + 1);
    }

    prev = -1;
    for (i = 0; i < ss.count; i++) {
        p = ss.ptr + i * RT_RRP_SPEED_SIZE;
        speed[i].s = rd_s32(p);
        for (k = 0; k < RT_SPD_NCLASS; k++) speed[i].kmh[k] = p[4 + k];
        if (speed[i].s <= prev || speed[i].s > len) return RT_LOAD_DATA;
        prev = speed[i].s;
    }
    if (speed[0].s != 0) return RT_LOAD_DATA;

    prev = -1;
    for (i = 0; i < sg.count; i++) {
        p = sg.ptr + i * RT_RRP_GRADE_SIZE;
        grade[i].s = rd_s32(p);
        grade[i].permille_x10 = rd_s16(p + 4);
        grade[i].pad = 0;
        grade[i].z_mm = rd_s32(p + 8);
        if (grade[i].s <= prev || grade[i].s > len) return RT_LOAD_DATA;
        prev = grade[i].s;
    }
    if (grade[0].s != 0) return RT_LOAD_DATA;

    prev = -1;
    for (i = 0; i < sc.count; i++) {
        p = sc.ptr + i * RT_RRP_CURVE_SIZE;
        curve[i].s = rd_s32(p);
        curve[i].radius_m = rd_s32(p + 4);
        if (curve[i].s <= prev || curve[i].s > len) return RT_LOAD_DATA;
        prev = curve[i].s;
    }
    if (curve[0].s != 0) return RT_LOAD_DATA;

    prev = -0x7fffffff;
    for (i = 0; i < so.count; i++) {
        p = so.ptr + i * RT_RRP_OBJ_SIZE;
        obj[i].s = rd_s32(p);
        obj[i].type = p[4];
        obj[i].aspects = p[5];
        obj[i].flags = rd_u16(p + 6);
        obj[i].aux = rd_s32(p + 8);
        obj[i].aux2 = rd_s32(p + 12);
        obj[i].lateral_mm = rd_s32(p + 16);
        obj[i].name = rd_s16(p + 20);
        obj[i].pad = 0;
        if (obj[i].s < prev || obj[i].s < 0 || obj[i].s > len) return RT_LOAD_DATA;
        if (obj[i].type == RT_OBJ_NONE || obj[i].type >= RT_OBJ_TYPE_COUNT) return RT_LOAD_DATA;
        if (obj[i].name < -1 || obj[i].name >= (s32)nstr) return RT_LOAD_DATA;
        prev = obj[i].s;
    }

    prev = -0x7fffffff;
    for (i = 0; i < st.count; i++) {
        p = st.ptr + i * RT_RRP_STATION_SIZE;
        station[i].name = rd_s16(p);
        station[i].code = rd_s16(p + 2);
        station[i].s_ref = rd_s32(p + 4);
        if (station[i].name < -1 || station[i].name >= (s32)nstr) return RT_LOAD_DATA;
        if (station[i].code < -1 || station[i].code >= (s32)nstr) return RT_LOAD_DATA;
        if (station[i].s_ref < prev) return RT_LOAD_DATA;
        prev = station[i].s_ref;
    }

    prev = -0x7fffffff;
    for (i = 0; i < sgeo.count; i++) {
        p = sgeo.ptr + i * RT_RRP_GEO_SIZE;
        geo[i].s = rd_s32(p);
        geo[i].x = rd_f32(p + 4);
        geo[i].y = rd_f32(p + 8);
        geo[i].z = rd_f32(p + 12);
        if (geo[i].s < prev) return RT_LOAD_DATA;
        prev = geo[i].s;
    }

    for (i = 0; i < svt.count; i++) {
        p = svt.ptr + i * RT_RRP_VTRK_SIZE;
        vtrack[i].first_pt = rd_u32(p);
        vtrack[i].n_pt = rd_u32(p + 4);
        vtrack[i].kind = p[8];
        vtrack[i].electrified = p[9];
        vtrack[i].flags = rd_u16(p + 10);
        if (vtrack[i].n_pt < 2 || vtrack[i].first_pt > svp.count || vtrack[i].n_pt > svp.count - vtrack[i].first_pt)
            return RT_LOAD_DATA;
        if (vtrack[i].kind > RT_VTRK_YARD || vtrack[i].electrified > 1) return RT_LOAD_DATA;
    }
    for (i = 0; i < svp.count; i++) {
        p = svp.ptr + i * RT_RRP_VTPT_SIZE;
        vpt[i].x = rd_f32(p);
        vpt[i].y = rd_f32(p + 4);
        vpt[i].z = rd_f32(p + 8);
    }

    prev = -1;
    for (i = 0; i < sln.count; i++) {
        p = sln.ptr + i * RT_RRP_LANE_SIZE;
        lane[i].s = rd_s32(p);
        lane[i].lateral_mm = rd_s32(p + 4);
        lane[i].dz_mm = rd_s32(p + 8);
        if (lane[i].s <= prev || lane[i].s > len) return RT_LOAD_DATA;      /* strictly increasing, inside */
        prev = lane[i].s;
    }

    out->length_mm = len;
    out->origin_e = rd_s32(sp.ptr + 4);
    out->origin_n = rd_s32(sp.ptr + 8);
    out->n_speed = ss.count;     out->speed = speed;
    out->n_grade = sg.count;     out->grade = grade;
    out->n_curve = sc.count;     out->curve = curve;
    out->n_obj = so.count;       out->obj = obj;
    out->n_station = st.count;   out->station = station;
    out->n_geo = sgeo.count;     out->geo = geo;
    out->n_str = nstr;           out->str = (const char *const *)str;
    out->n_vtrack = svt.count;   out->vtrack = vtrack;
    out->n_vpt = svp.count;      out->vpt = vpt;
    out->n_lane = sln.count;     out->lane = lane;
    return RT_LOAD_OK;
}
