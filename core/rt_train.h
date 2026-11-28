/* rt_train.h - train physics: consist on a path, traction/adhesion, electric brake, resistance, air brake. (T2)

   Model summary (details and numbers in docs/PHYSICS.md):
   - Positions are s32 mm along the path; the train front is the highest s (vehicle 0 leads, facing +s).
     Speed v is signed along +s (reverser R drives towards -s). A float sub-millimetre remainder keeps slow
     movement from stalling.
   - Per vehicle at its centre: gradient force m g i, Roeckl curve resistance, Davis A (doubled at standstill,
     starting resistance) + B v; train aero 0.5 rho CdA v^2; rotating mass factor per vehicle.
   - Traction (powered vehicles): lever x min(TE_start, P/v), ramped, capped by Curtius-Kniffler adhesion x rail
     condition x sander x slip-control utilisation. Electric brake likewise (power limited, fades out at low speed),
     with loco air blending for the missing part. While the e-brake works (lever in brake, power, above
     eb_full_kmh, no emergency) the loco's own automatic air brake is cut out (its cylinders vent): e-brake on the
     loco, air on the coaches. It comes back below eb_full_kmh, without power and in emergency; the independent
     loco brake always works.
   - Air brake: main reservoir with compressor cycling 8-10 bar; equalising reservoir + relay valve set the brake
     pipe at the loco; each vehicle sees the head BP delayed by distance / (200 m/s service, 250 m/s emergency);
     per-vehicle distributor (control reservoir 5.0 bar, auxiliary reservoir, graduated application/release,
     emergency stage) drives the brake cylinder with a first-order lag per brake type (R/P/G).

   - T16 combined control (EMU, Sm5; the lead powered vehicle's `control = combined`): lever < 0 = blended brake
     demand b (0..1; ATP / vigilance service demand = 1; holding brake at standstill): wanted force b x the train's
     full-service friction force; the e-brake gives what it can (curve, fade, adhesion), the EP brake (ep_brake
     vehicles: per-vehicle cylinders set electrically, fast, no brake pipe delay) fills the rest. The brake pipe
     stays charged (emergency loop only: the driver's valve is read only for EMERGENCY).

   Wave-2 hooks: RtTrain.demand[] (ATP / vigilance brake demand), RtTrain.doors_open (traction interlock).
   They are set through sim_set_demand / sim_set_doors (rt_sim.h). */
#ifndef RT_TRAIN_H
#define RT_TRAIN_H

#include "rt_types.h"
#include "rt_path.h"
#include "rt_stock.h"
#include "rt_controls.h"
#include "rt_event.h"
#include "rt_defs.h"

#define RT_BP_HIST   256          /* brake pipe history (steps): 4.3 s covers 850 m at 200 m/s */

typedef struct RtVehState {
    const RtVehicleDef *def;
    s32   off_mm;          /* train front to this vehicle's front end */
    s32   len_mm;
    s32   centre_off_mm;   /* train front to vehicle centre */
    float m_kg;            /* with payload */
    float m_eff_kg;        /* x (1 + k_rot) */
    float delay_svc;       /* brake pipe delay from the front, in steps (float) */
    float delay_emg;
    float bp_bar;          /* brake pipe at this vehicle */
    float ar_bar;          /* auxiliary reservoir */
    float bc_bar;          /* brake cylinder (automatic brake via the distributor) */
    u8    emerg;           /* distributor in its emergency stage */
    u8    sliding;         /* WSP limiting this vehicle */
    u8    pad[2];
    float brake_n;         /* friction brake force this step (magnitude) */
    float ep_bar;          /* T16: EP (direct) brake cylinder share, combined mode; the cylinder = max(bc_bar, ep_bar) */
    float grade;           /* permille at the centre, this step */
    s32   radius_m;        /* at the centre, this step */
} RtVehState;

typedef struct RtTrain {
    const RtPath *path;
    const RtConsistDef *def;
    int    n;
    RtVehState veh[RT_MAX_VEH];
    int    loco;            /* lead powered vehicle (panto, compressor, driver's valve), -1 = none */

    /* static */
    float  mass_kg, mass_eff_kg;
    s32    len_mm;
    float  cda_m2;
    float  rho;             /* air density */
    float  rail_mu;         /* rail condition multiplier */
    float  bp_scale;        /* brake pipe fill/exhaust rate scale for the train length */
    float  bp_volume_l;     /* brake pipe volume (whole train) */

    /* kinematics */
    s32    s_front;         /* mm */
    float  s_rem;           /* sub-mm remainder, [0,1) */
    s32    odo_mm;
    float  odo_rem;
    float  v;               /* m/s, signed along +s */
    float  a;               /* m/s^2, signed along +s (last step) */

    /* traction / e-brake (magnitudes, N) */
    float  te_cmd, te_n;    /* commanded (ramped) and actual (after adhesion) traction, per lead loco total */
    float  eb_cmd, eb_n;    /* electric brake */
    float  blend_n;         /* loco air brake force requested by blending */
    float  te_avail_n;      /* adhesion-limited TE available (for displays/tests) */
    float  res_n;           /* Davis + aero + curve resistance magnitude */
    float  grav_n;          /* gravity force along +s */
    float  airbrake_n;      /* total friction brake force */
    s32    dir;             /* +1 / -1 / 0: direction traction pushes (reverser) */
    u8     slip, slide, sanding, horn;
    s32    trac_block;      /* RtTractionBlock bits */
    s32    trac_latch;      /* 1 = waiting for lever <= 0 after a block */
    float  lever_prev;      /* lever of the last step (T8: traction-blocked event on a raise) */
    s32    tb_ev_cool;      /* steps until another raise may report RT_EV_TRACTION_BLOCKED (T8) */

    /* electrical */
    s32    panto;           /* RtPanto */
    float  panto_t;         /* timer in the rising/lowering state */
    u8     mb;              /* main breaker closed */
    u8     mb_switch_prev;
    u8     line_ok;         /* voltage at the pantograph */
    u8     in_neutral;
    float  line_kv;
    float  line_a;          /* catenary current (negative = regenerating) */
    float  power_kw;        /* at the rail, + traction, - e-brake */

    /* air */
    float  mr_bar;
    u8     compressor;
    u8     emerg_active;    /* driver's valve or a demand is venting the pipe */
    u8     bv_eff;          /* effective valve position after demands (RtBrakeValve) */
    u8     bp_falling;      /* exhaust in progress (event edge) */
    float  er_bar;          /* equalising reservoir (driver's valve target) */
    float  bp_head;         /* brake pipe at the driver's valve */
    float  bc_ind_bar;      /* loco independent brake cylinder */
    float  bc_blend_bar;    /* loco blending cylinder share */
    float  bc_loco_bar;     /* loco BC shown on the gauge = max(auto, independent, blend) */
    float  bp_hist[RT_BP_HIST];
    u32    hist_pos;

    /* wave-2 hooks */
    u8     demand[RT_DSRC_COUNT];   /* RtDemandLevel per source (DRIVER unused: the valve is the driver) */
    u8     doors_open;              /* traction interlock */
    u8     path_end_sent;
    u8     adh_lim;                 /* traction at the adhesion limit (slip control holding) */
    u8     air_cut;                 /* loco's automatic air brake cut out: the e-brake is working (T5) */
    s32    reverser;                /* accepted reverser position */
    s32    rev_req_prev;            /* last requested position (refusal reported once) */

    /* T16: combined control (EMU) */
    u8     combined;                /* RT_CTRL_COMBINED: one power/brake controller, blended EP + e-brake */
    u8     holding;                 /* holding brake applied (standstill, no traction) */
    u8     dual;                    /* T22 RT_CTRL_DUAL: separate traction / brake handles (combined is also 1) */
    u8     pad16;
    float  brake_dem;               /* effective blended brake demand 0..1 (driver / ATP / vigilance / holding) */
    float  svc_force_n;             /* full-service friction force of the whole train (b = 1) */
    float  ep_force_n;              /* friction force of the EP vehicles at bc_max (fill scale) */
    float  eb_max_sum_n;            /* sum of the powered vehicles' eb_max (share of the e-brake per vehicle) */
} RtTrain;

/* rail: RtRail. ready = pantograph up, main breaker closed, brakes charged. v0_ms >= 0 starts moving forward.
   Returns 0 on bad input (no vehicles). */
int  rt_train_init(RtTrain *t, const RtPath *p, const RtConsistDef *c, s32 front_mm, float v0_ms, int rail, int ready);
void rt_train_step(RtTrain *t, const RtControls *ctl, RtEventQueue *q);

/* Curtius-Kniffler adhesion (dry, unscaled) at |v| km/h */
float rt_adhesion_ck(float v_kmh);

/* average automatic-brake BC over the coaches (vehicles other than the lead loco), for the gauge
   (T16: the cylinder pressure, i.e. incl. the EP share in combined mode) */
float rt_train_bc_coaches(const RtTrain *t);
/* T16: average brake cylinder pressure over all vehicles (loco: its gauge value), the EMU "BC per bogie" gauge */
float rt_train_bc_avg(const RtTrain *t);

#endif
