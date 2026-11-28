/* rt_path.h - THE CONTRACT between the route baker (tools/, core/rt_route.*) and the rest of the sim core.

   A "path" is the train's planned run through the track graph (a service's edge sequence, with switch
   positions), flattened into one 1-D coordinate `s` in millimetres from the path start (s = 0) to
   `length_mm`. All sim modules (train physics, interlocking, JKV, service) work only on a path.

   Everything is sorted by s ascending. Lineside objects only appear if they matter for (or are visible
   when) driving in the path's direction; objects facing the other way are kept with RT_OBJF_BACKSIDE so the
   front end can draw their backs.

   Owner of this header: 86box-ba (main session). Change it only by agreement; bump RT_PATH_VERSION.
*/
#ifndef RT_PATH_H
#define RT_PATH_H

#include "rt_types.h"

#define RT_PATH_VERSION 3      /* 2 (T12, 2026-11-25): optional VTRK/VTPT neighbouring tracks;
                                  3 (T15, 2026-11-28): optional LANE (opposite-direction track); loader takes 1..3 */

/* ---- speed classes (Infra-API nopeusrajoitukset categories) ---------------------------------------- */
enum RtSpeedClass {
    RT_SPD_EMU   = 0,   /* Infra "moo": multiple units */
    RT_SPD_LOCO  = 1,   /* Infra "vet": loco-hauled passenger trains (our Sr2 + Ed) */
    RT_SPD_VEN   = 2,   /* Infra "ven" (baker documents what it is) */
    RT_SPD_F160  = 3,   /* freight by axle load class (kN), for later */
    RT_SPD_F200  = 4,
    RT_SPD_F225  = 5,
    RT_SPD_F250  = 6,
    RT_SPD_TS9   = 7,   /* JKV TS9 restriction for double-deck stock (Infra PT09; not only tunnels); 0 = none */
    RT_SPD_NCLASS = 8
};

typedef struct RtSpeedSeg {      /* limit valid from s until the next segment's s */
    s32 s;
    u8  kmh[RT_SPD_NCLASS];      /* 0 = no data for that class (use RT_SPD_LOCO, then EMU) */
} RtSpeedSeg;

typedef struct RtGradeSeg {      /* constant gradient from s until the next segment */
    s32 s;
    s16 permille_x10;            /* +12 = 1.2 permille uphill in the path direction */
    s16 pad;
    s32 z_mm;                    /* height (N2000) at s, mm */
} RtGradeSeg;

typedef struct RtCurveSeg {      /* constant curvature from s until the next segment */
    s32 s;
    s32 radius_m;                /* 0 = straight; >0 curve to the left, <0 to the right (path direction) */
} RtCurveSeg;

/* ---- lineside objects ---------------------------------------------------------------------------- */
enum RtObjType {
    RT_OBJ_NONE = 0,
    RT_OBJ_SIG_MAIN,        /* paaopastin */
    RT_OBJ_SIG_DISTANT,     /* esiopastin */
    RT_OBJ_SIG_COMBINED,    /* yhdistelmaopastin */
    RT_OBJ_SIG_BLOCK,       /* suojastusopastin */
    RT_OBJ_SIG_SHUNT,       /* raide-/kaapio-/lukitusopastin etc. (drawn, no train aspect) */
    RT_OBJ_BALISE_GROUP,    /* JKV balise group; aux = linked signal object index or -1;
                               aux2 = balise type: 0 ordinary, 1 repeater, 2 fixed */
    RT_OBJ_SPEED_SIGN,      /* T-101, aux = km/h */
    RT_OBJ_SPEED_ADV,       /* T-102 advance sign, aux = km/h, aux2 = distance plate m (0 = none) */
    RT_OBJ_JKV_SPEED_SIGN,  /* T-115 */
    RT_OBJ_STATION_START,   /* T-164, aux = station index or -1 */
    RT_OBJ_STATION_END,     /* T-165, aux = station index or -1 */
    RT_OBJ_PLATFORM_ADV,    /* T-166 board with stop name, aux = station index */
    RT_OBJ_PLATFORM,        /* platform from s, aux = length mm, aux2 = station index; flags side */
    RT_OBJ_STOP_MARK,       /* T-271 "P" (aux = 0) or T-272 length mark (aux = hundreds of metres);
                               with RT_OBJF_FORMATION (T15): commuter formation mark, aux = units;
                               aux2 = station index */
    RT_OBJ_SWITCH,          /* switch tongue tip; flags RT_OBJF_DIVERGING if the path takes the branch;
                               aux = diverging speed km/h if known; aux2 = 0 facing, 1 trailing */
    RT_OBJ_LEVEL_CROSSING,  /* aux = 1 if it has barriers/warning system */
    RT_OBJ_TUNNEL,          /* from s, aux = length mm */
    RT_OBJ_BRIDGE,          /* from s, aux = length mm */
    RT_OBJ_KM_POST,         /* aux = ratakm, aux2 = ratanumero as number if numeric */
    RT_OBJ_NEUTRAL_SECTION, /* erotusjakso, aux = length mm */
    RT_OBJ_WIRE_END,        /* T-121 end of overhead wire */
    RT_OBJ_JKV_START,       /* T-140A */
    RT_OBJ_JKV_END,         /* T-141A */
    RT_OBJ_WARNING_SIGN,    /* general warning sign: horn here */
    RT_OBJ_BUFFER_STOP,
    /* added 2026-11-25 (v1 files may still carry these as SIG_SHUNT with no aspects) */
    RT_OBJ_STOP_BOARD,      /* seislevy / seismerkki T-150B/T-151A: don't pass without permission */
    RT_OBJ_ROUTE_END,       /* junakulkutien paatekohta T-259 (Infra jp/al) */
    RT_OBJ_GROUP_ISOLATOR,  /* ryhmityseristin T-126: never stop with the pantograph on it */
    RT_OBJ_TYPE_COUNT
};

enum RtObjFlags {
    RT_OBJF_LEFT       = 0x0001,  /* placed left of the track (default right) */
    RT_OBJF_BACKSIDE   = 0x0002,  /* faces the opposite direction: draw only, no meaning for us */
    RT_OBJF_DIVERGING  = 0x0004,  /* switch: path takes the diverging branch */
    RT_OBJF_GENERATED  = 0x0008,  /* not in the source data, generated by the baker from rules */
    RT_OBJF_GANTRY     = 0x0010,  /* signal on a gantry/portal */
    RT_OBJF_ASPECTS_OSM= 0x0020,  /* aspect set came from OSM lookup, else rule default */
    RT_OBJF_OTHER_TRACK= 0x0040,  /* belongs to a parallel track (visual only) */
    RT_OBJF_FORMATION  = 0x0080   /* T15: STOP_MARK is a commuter formation mark (runkomerkki T-273..T-275),
                                     aux = number of units (1..3) instead of the T-272 hundreds of metres */
};

/* Aspect capability bits for signals (which aspects it can show). */
enum RtAspectBits {
    RT_ASP_SEIS      = 0x01,
    RT_ASP_AJA35     = 0x02,
    RT_ASP_AJA       = 0x04,
    RT_ASP_ODOTA_SEIS  = 0x10,
    RT_ASP_ODOTA_AJA35 = 0x20,
    RT_ASP_ODOTA_AJA   = 0x40
};

typedef struct RtObject {
    s32 s;            /* position along the path, mm */
    u8  type;         /* RtObjType */
    u8  aspects;      /* signals: RtAspectBits it can show */
    u16 flags;        /* RtObjFlags */
    s32 aux;          /* type-specific, see enum comments */
    s32 aux2;
    s32 lateral_mm;   /* offset from the path track centreline, + = left (for drawing) */
    s16 name;         /* index into strings, -1 = none (e.g. signal "P634", station "Tikkurila") */
    s16 pad;
} RtObject;

typedef struct RtStation {
    s16 name;         /* strings index, e.g. "Tikkurila" */
    s16 code;         /* strings index, short code e.g. "TKL" (rail API stationShortCode) */
    s32 s_ref;        /* station reference position on the path (official location projected), mm */
} RtStation;

/* Geometry for drawing only (the sim doesn't need it). Points every few metres in curves, sparser on
   straights. x/y are metres in EPSG:3067 minus (origin_e, origin_n); z metres. */
typedef struct RtGeoPoint {
    s32   s;
    float x, y, z;
} RtGeoPoint;

/* Neighbouring tracks for drawing only (T12; .rrp v2 sections VTRK + VTPT, docs/FORMAT.md 1.6): every Infra track
   within ~60 m of the path that the path does not use (parallel main tracks, side/platform tracks, sidings, yard
   tracks, crossovers and switch connections), smoothed like GEOP, same origin. Our own path is NOT repeated.
   A track is the polyline vpt[first_pt .. first_pt + n_pt - 1] (n_pt >= 2), points 5..20 m apart (chords stay
   within 2 cm of the smoothed line: draw by linear interpolation). Never used by the sim. */
enum RtVisKind {
    RT_VTRK_MAIN = 0,       /* Infra paaraide: parallel main lines, main tracks of stations */
    RT_VTRK_SIDE = 1,       /* other tracks: platform/passing/connecting tracks, crossovers */
    RT_VTRK_YARD = 2        /* storage/service/depot tracks and freight/marshalling yards */
};
enum RtVisFlags {           /* END_x = START_x << 1 (bit for the last point) */
    RT_VTRKF_START_LINK   = 0x0001,  /* this end meets another drawn track (our path or a VTRK): no track end here */
    RT_VTRKF_END_LINK     = 0x0002,
    RT_VTRKF_START_PATH   = 0x0004,  /* ... and that track is our path (the point lies on our GEOP line) */
    RT_VTRKF_END_PATH     = 0x0008,
    RT_VTRKF_START_SWITCH = 0x0010,  /* the end is at a switch: tracks diverge here */
    RT_VTRKF_END_SWITCH   = 0x0020,
    RT_VTRKF_START_DEAD   = 0x0040,  /* the track ends here (dead end) */
    RT_VTRKF_END_DEAD     = 0x0080,
    RT_VTRKF_START_BUFFER = 0x0100,  /* ... with a buffer stop (Infra puskin) */
    RT_VTRKF_END_BUFFER   = 0x0200,
    RT_VTRKF_PLATFORM     = 0x0400   /* an Infra platform lies along this track */
    /* an end with none of LINK/DEAD set is cut at the corridor edge (the track goes on beyond) */
};

typedef struct RtVisTrack {
    u32 first_pt, n_pt;          /* points vpt[first_pt .. first_pt + n_pt - 1] */
    u8  kind;                    /* RtVisKind */
    u8  electrified;             /* 1 = overhead wire (Infra sahkoistetty) */
    u16 flags;                   /* RtVisFlags */
} RtVisTrack;

typedef struct RtVisPoint {      /* metres, EPSG:3067 minus (origin_e, origin_n) like RtGeoPoint; z = rail height */
    float x, y, z;
} RtVisPoint;

/* Opposite-direction track for drawing oncoming trains (T15; .rrp v3 section LANE, docs/FORMAT.md 1.8): where the
   main track that real opposite-direction trains use runs beside our path, one sample every 20 m of s on the grid
   s = k * 20000 mm: the lateral offset (+ = left, path direction) and height difference of its drawn (VTRK)
   centreline from our path at s. Sorted by s; a missing grid point = no lane there (shared track, crossing over,
   outside the corridor): consecutive samples more than 20 m apart are not joined. Never used by the sim. */
typedef struct RtLaneSample {
    s32 s;                       /* path s, mm (multiple of 20000) */
    s32 lateral_mm;              /* offset of the lane centreline from ours at s, + = left */
    s32 dz_mm;                   /* lane rail height - our height (rt_path_height) at s */
} RtLaneSample;
#define RT_LANE_STEP_MM 20000

typedef struct RtPath {
    s32 length_mm;
    s32 origin_e, origin_n;           /* EPSG:3067 metres subtracted from geometry */

    u32 n_speed;   const RtSpeedSeg *speed;
    u32 n_grade;   const RtGradeSeg *grade;
    u32 n_curve;   const RtCurveSeg *curve;
    u32 n_obj;     const RtObject   *obj;
    u32 n_station; const RtStation  *station;
    u32 n_geo;     const RtGeoPoint *geo;
    u32 n_str;     const char *const *str;   /* UTF-8 strings (Finnish names) */
    u32 n_vtrack;  const RtVisTrack *vtrack; /* neighbouring tracks (drawing only); 0 when absent (v1 files) */
    u32 n_vpt;     const RtVisPoint *vpt;
    u32 n_lane;    const RtLaneSample *lane; /* opposite-direction track (drawing only, T15); 0 when absent (v1/v2) */
} RtPath;

/* ---- queries (implemented in rt_path.cpp; binary search, no allocation) ---------------------------- */
int   rt_path_speed_kmh(const RtPath *p, s32 s, int cls);     /* limit at s for class (fallbacks applied) */
float rt_path_grade(const RtPath *p, s32 s);                  /* permille, + = uphill */
float rt_path_height(const RtPath *p, s32 s);                 /* metres */
s32   rt_path_radius(const RtPath *p, s32 s);                 /* metres, 0 = straight */
u32   rt_path_first_obj(const RtPath *p, s32 s);              /* index of first object with obj.s >= s */
void  rt_path_geo(const RtPath *p, s32 s, float *x, float *y, float *z, float *heading); /* drawing */

#endif
