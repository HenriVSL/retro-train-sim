/* rt_svc.h - a baked service (.svc text file, see docs/FORMAT.md): which train runs which path when,
   its stops, and the "ghost" trains around it (other timetabled trains on the same path and direction,
   which the interlocking moves along the path to occupy blocks).

   Owner: T1 (route baker). C-style, VC6-compatible. Times are seconds since local (Finnish) midnight of
   the service date; they can exceed 86400 after midnight. -1 = no time. Positions are path s in mm. */
#ifndef RT_SVC_H
#define RT_SVC_H

#include "rt_types.h"

#define RT_SVC_VERSION   1
#define RT_SVC_CODE_LEN  8     /* station short code incl. NUL, e.g. "PSL" */
#define RT_SVC_NAME_LEN  40    /* UTF-8 incl. NUL */
#define RT_SVC_MODELS_LEN 128  /* T15: A3 model list incl. NUL, e.g. "sr2+ed+ed+ed+edo", "sm5x2" */

enum RtSvcStopKind {
    RT_STOP_COMMERCIAL = 0,    /* passengers: doors, scored stop */
    RT_STOP_TECHNICAL  = 1,    /* timetabled stop without passengers */
    RT_STOP_PASS       = 2     /* timetable point passed without stopping (timing point only) */
};

enum RtSvcSide {               /* platform side relative to the path direction */
    RT_SIDE_NONE  = 0,
    RT_SIDE_LEFT  = 1,
    RT_SIDE_RIGHT = 2,
    RT_SIDE_BOTH  = 3
};

typedef struct RtSvcStop {
    char code[RT_SVC_CODE_LEN];    /* rail API stationShortCode, e.g. "TKL" */
    char name[RT_SVC_NAME_LEN];    /* "Tikkurila" */
    char track[8];                 /* commercial track (platform number), "" if unknown */
    s32  s_ref;                    /* station reference position on the path, mm */
    s32  s_stop;                   /* where the train front should stop (stop mark for its length); = s_ref for passes */
    s32  plat_s0, plat_s1;         /* platform extent on the path (0, 0 = none) */
    s32  arr, dep;                 /* scheduled times, s since midnight; -1 = none (first/last stop) */
    u8   kind;                     /* RtSvcStopKind */
    u8   side;                     /* RtSvcSide (doors) */
    u8   pad[2];
} RtSvcStop;

typedef struct RtSvcGhostPt {      /* a ghost train's timetable point on our path */
    s32  s;                        /* station reference s on our path, mm */
    s32  arr, dep;                 /* s since midnight (arr == dep for passes); -1 = none */
    u8   stops;                    /* 1 = timetabled stop there */
    u8   pad[3];
} RtSvcGhostPt;

typedef struct RtSvcGhost {
    char  train[12];               /* train number, e.g. "9" */
    char  kind[12];                /* e.g. "IC", "S", "R", "HDM", "T" (rail API trainType / commuter line id) */
    s32   len_m;                   /* train length if known, else an estimate (see FORMAT.md) */
    s32   enter_s, exit_s;         /* where it joins / leaves our path (mm) */
    u32   n_pt;
    RtSvcGhostPt *pt;              /* sorted by s */
} RtSvcGhost;

/* ---- T15 traffic (drawing only; the sim ignores it): docs/FORMAT.md 2 ------------------------------------------
   <models>: A3 model names (art/MODELS.md, without _lo/_hi) joined by '+', front to back in the consist's own
   direction of travel; a name may end in xN = N copies (N 1..99): "sm5x2" = two Sm5 units, "dr16+wagon_logx12".
   Vehicle names: sr2 sr3 dr16 ed edo wagon_box wagon_tank wagon_log wagon_open; unit names (a whole multiple unit
   built from its car meshes): sm5 (4 cars, 75.2 m), sm4 (2 cars, 54.4 m), sm3 (6 cars, 158.9 m). A cab car / loco
   at the rear faces backwards (cab outwards). */
typedef struct RtSvcOncPt {        /* an oncoming train's front at a time */
    s32  t;                        /* s since midnight (strictly increasing within a train) */
    s32  s;                        /* front position on our path, mm (non-increasing: it runs towards s = 0) */
} RtSvcOncPt;

typedef struct RtSvcOncoming {     /* a real opposite-direction train of the same day, drawn on the LANE */
    char  train[12];               /* "80" */
    char  kind[12];                /* commuter line letter or trainType: "IC", "S", "R", "Z", "K" */
    s32   len_m;                   /* train length (composition, else the models' length) */
    char  models[RT_SVC_MODELS_LEN];
    u32   n_pt;                    /* >= 2; on our path from pt[0].t to pt[n_pt - 1].t, absent outside */
    RtSvcOncPt *pt;                /* linear in time between points (dwell = two points at the same s) */
} RtSvcOncoming;

typedef struct RtSvcParked {       /* a standing consist (platform / yard track beside the path) */
    char  models[RT_SVC_MODELS_LEN];
    s32   s_front;                 /* path s of the front vehicle's outer end, mm */
    s32   lateral_mm;              /* offset from our centreline, + = left (constant over the consist) */
    s32   dir;                     /* +1 = front faces increasing s (body extends towards lower s), -1 = the reverse */
} RtSvcParked;

typedef struct RtService {
    char  id[40];                  /* e.g. "ic_123_20261124" */
    char  train[12];               /* "123" */
    char  date[12];                /* "2026-11-24" (date of the source timetable) */
    char  kind[12];                /* "IC" */
    char  consist[40];             /* consist file name in data/stock without extension */
    char  lead[16];                /* vehicle type at the front in the path direction ("Sr2"; "Edo" = cab car,
                                      push-pull), "" if absent: see rt_composition_parse (rt_service.h) */
    char  composition[80];         /* free text from the compositions API, e.g. "Sr2 3203 + 7 Ed" */
    char  path[40];                /* .rrp file name */
    s32   len_m;                   /* real train length from the composition, m */
    s32   start_s;                 /* train front at the start (s, mm) */
    s32   start_time;              /* scenario clock at load (s since midnight) */
    s32   end_s;                   /* front position that ends the service (last stop mark) */
    u32   n_stop;  RtSvcStop  *stop;   /* first = departure station, last = destination */
    u32   n_ghost; RtSvcGhost *ghost;
    /* T15 (2026-11-28), 0 / "" when absent */
    char  line[8];                 /* commuter line letter ("K"), "" for long-distance trains */
    u32   n_oncoming; RtSvcOncoming *oncoming;   /* sorted by their first time */
    u32   n_parked;   RtSvcParked   *parked;
} RtService;

/* Parse a .svc text (LF or CRLF; need not be NUL-terminated) into *out using arena memory.
   Returns 0 on success, else a negative RT_LOAD_* code from rt_pathload.h. */
int rt_svc_load(const char *text, u32 size, RtArena *a, RtService *out);

#endif
