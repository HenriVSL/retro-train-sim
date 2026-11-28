/* rt_defs.h - constants shared by the sim API (rt_sim.h) and the train model (rt_train.h). (T2) */
#ifndef RT_DEFS_H
#define RT_DEFS_H

#define RT_DT        0.01666666753590106964111328125f   /* 1/60 s, the exact float value */
#define RT_STEPS_PER_S 60

/* brake pipe regime pressures (bar) */
#define RT_BP_REGIME     5.0f
#define RT_BP_OVERCHARGE 5.4f
#define RT_BP_FULL_RED   1.5f     /* full service reduction */

enum RtDemandLevel  { RT_DEM_NONE = 0, RT_DEM_SERVICE = 1, RT_DEM_EMERGENCY = 2 };
enum RtDemandSource { RT_DSRC_DRIVER = 0, RT_DSRC_ATP = 1, RT_DSRC_VIGIL = 2, RT_DSRC_COUNT = 3 };
enum RtRail   { RT_RAIL_DRY = 0, RT_RAIL_WET = 1, RT_RAIL_LEAVES = 2, RT_RAIL_SNOW = 3 };
enum RtPanto  { RT_PANTO_DOWN = 0, RT_PANTO_RISING = 1, RT_PANTO_UP = 2, RT_PANTO_LOWERING = 3 };
enum RtMbTrip { RT_MBT_NONE = 0, RT_MBT_NO_VOLTAGE = 1, RT_MBT_LEVER = 2, RT_MBT_PANTO = 3 };

/* why traction is blocked (bits; RtTrain.trac_block / sim state) */
enum RtTractionBlock {
    RT_TB_REVERSER  = 0x01,   /* reverser in N */
    RT_TB_NO_POWER  = 0x02,   /* main breaker open or no line voltage */
    RT_TB_BRAKE     = 0x04,   /* train brake applied (BP at the loco < 4.5 bar) */
    RT_TB_EMERGENCY = 0x08,   /* emergency brake active */
    RT_TB_DEMAND    = 0x10,   /* ATP or vigilance brake demand */
    RT_TB_DOORS     = 0x20,   /* doors not closed (wave 2) */
    RT_TB_LEVER_ZERO= 0x40    /* after a block the lever must return to 0 before traction comes back */
};
/* RT_EV_TRACTION_BLOCKED for a lever raise against an existing block: at most once per this many steps (1 s, T8) */
#define RT_TB_EV_GAP_STEPS 60

#endif
