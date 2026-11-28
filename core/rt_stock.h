/* rt_stock.h - rolling stock definitions: vehicle and consist text files (data/stock/NAME.txt). (T2)

   The core never opens files: the host reads a file into memory and calls the parsers here.

   Text format (LF or CRLF):   key = value      # comment
   - '#' starts a comment (also after a value). Source tags live in the comments: [S] document, [S2] Wikipedia /
     secondary, [E] estimate.
   - Unknown keys are ignored (counted in RtVehicleDef.unknown_keys so a host can warn).
   - Numbers: decimal, optional sign, optional fraction, at most 7 significant digits (the parser is exact and
     identical on every platform; see rt_parse_float).

   Vehicle file keys (units in the key name; defaults in rt_vehicle_defaults):
     name, type (loco | coach | emu), mass_t, payload_t, length_m, axles, vmax_kmh,
     te_start_kn, power_kw, te_ramp_kn_s, eb_max_kn, eb_power_kw, eb_full_kmh, eb_zero_kmh,
     adh_scale, adh_util, adh_util_brake,
     davis_a_n_t, davis_b_n_t_ms, cda_head_m2, cda_tail_m2, k_rot,
     brake_type (R | P | G), brake_kn, bc_max_bar, bc_service_bar, bc_contact_bar, brake_weight_t,
     ar_l, mr_l, compressor_barl_s, double_deck (0/1), seats
   T16 (Sm5, fixed EMU units; all optional, defaults keep the loco-hauled behaviour):
     control (loco | combined): the driver's control mode of a powered vehicle (RtCtrlMode, rt_controls.h);
       the lead powered vehicle's mode is the train's. combined = one power/brake controller (lever -1..+1,
       negative = blended brake demand), the brake valve only for emergency
     ep_brake (0/1): electro-pneumatic direct brake: the service brake is set per vehicle electrically (no brake
       pipe delay, fast cylinders); the automatic brake pipe stays as the emergency loop
     adh_mass_frac: fraction of the vehicle's mass on its driven axles (traction / e-brake adhesion; default 1)
     fixed_unit (0/1): a fixed unit with pre-programmed JKV braking data (JL = fixed unit, PIT = number of units)
     jkv_decel_ms2: those braking data (JKV curve deceleration on level track)
     hold_brake: holding brake at standstill in combined mode, fraction of the full service brake (0 = none)
   T22 (Sm3 Pendolino):
     control = dual: separate traction and brake handles (RT_CTRL_DUAL, rt_controls.h), blended brake as combined
     tilting (0/1): tilting-body vehicle (kallistuvakorinen). A train of tilting vehicles only gets the tilting speed
       class (rt_pathx.h rt_path_tilt_speeds, docs/PHYSICS.md 9) while the tilt works and the JKV's KR% is 50

   Consist file keys:
     name = IC Sr2 + 7 coaches
     class = loco | emu              speed-limit class (RT_SPD_LOCO / RT_SPD_EMU), default loco
     load = 0.4                       passenger load as a fraction of each vehicle's payload_t
     vehicle = sr2                    vehicle file name (no .txt), front to back; "vehicle = ed 3" adds three
*/
#ifndef RT_STOCK_H
#define RT_STOCK_H

#include "rt_types.h"

#define RT_MAX_VEH   16
#define RT_NAME_LEN  32

enum RtVehType  { RT_VEH_COACH = 0, RT_VEH_LOCO = 1, RT_VEH_EMU = 2 };
enum RtBrakeType { RT_BRAKE_R = 0, RT_BRAKE_P = 1, RT_BRAKE_G = 2 };

typedef struct RtVehicleDef {
    char  name[RT_NAME_LEN];
    u8    type;            /* RtVehType */
    u8    brake_type;      /* RtBrakeType */
    u8    double_deck;     /* counts for TS9 tunnel limits */
    u8    pad;
    s32   axles;
    s32   seats;

    float mass_t;          /* empty mass */
    float payload_t;       /* full passenger load; the consist's load factor scales it */
    float length_m;        /* over buffers */
    float vmax_kmh;

    /* traction (0 = unpowered) */
    float te_start_kn;     /* starting tractive effort at the rail */
    float power_kw;        /* power at the rail (TE = P/v above the knee) */
    float te_ramp_kn_s;    /* how fast the drive changes its force */
    float eb_max_kn;       /* electric brake force limit */
    float eb_power_kw;     /* electric brake power limit (F = P/v above the knee) */
    float eb_full_kmh;     /* electric brake fully available above this speed */
    float eb_zero_kmh;     /* ... and gone below this one (linear fade in between) */

    /* adhesion */
    float adh_scale;       /* multiplier on Curtius-Kniffler mu(v) for this drive (modern AC drives > 1) */
    float adh_util;        /* fraction of available adhesion the slip control uses in traction */
    float adh_util_brake;  /* ... and the wheel-slide protection uses in braking */

    /* resistance */
    float davis_a_n_t;     /* N per tonne */
    float davis_b_n_t_ms;  /* N per tonne per m/s */
    float cda_head_m2;     /* aero Cd*A when this vehicle leads */
    float cda_tail_m2;     /* aero Cd*A added when it trails */
    float k_rot;           /* rotating mass factor */

    /* air brake */
    float brake_kn;        /* friction brake force at bc_max_bar */
    float bc_max_bar;      /* brake cylinder pressure in emergency */
    float bc_service_bar;  /* brake cylinder pressure at full service (1.5 bar reduction) */
    float bc_contact_bar;  /* BC pressure where the pads start to bite (dead band) */
    float brake_weight_t;  /* jarrupaino, for the JKV / brake-weight % */
    float ar_l;            /* auxiliary reservoir volume (BC volume = 0.3 x this) */
    float mr_l;            /* main reservoir volume (locos) */
    float compressor_barl_s; /* compressor delivery, bar*litre per second (locos) */

    /* T16: EMU / fixed units (see the key list above) */
    u8    ctrl_mode;       /* RtCtrlMode (rt_controls.h): RT_CTRL_LOCO 0 / RT_CTRL_COMBINED 1 / RT_CTRL_DUAL 2 (T22) */
    u8    ep_brake;        /* electro-pneumatic direct service brake */
    u8    fixed_unit;      /* fixed unit for the JKV (JL fixed, PIT = units) */
    u8    tilting;         /* T22: tilting body (Sm3) */
    float adh_mass_frac;   /* share of the mass on driven axles (1 = all) */
    float jkv_decel_ms2;   /* fixed unit: the JKV's stored braking deceleration (0 = none) */
    float hold_brake;      /* combined mode: holding brake at standstill, fraction of full service (0 = none) */

    s32   unknown_keys;    /* parse diagnostics */
} RtVehicleDef;

typedef struct RtConsistDef {
    char  name[RT_NAME_LEN];
    s32   speed_class;     /* RtSpeedClass: RT_SPD_LOCO or RT_SPD_EMU */
    float load;            /* 0..1 of payload */
    s32   n;
    char  file[RT_MAX_VEH][RT_NAME_LEN];   /* vehicle file names from the consist file */
    RtVehicleDef veh[RT_MAX_VEH];          /* filled by the host via rt_vehicle_parse */
} RtConsistDef;

/* ---- generic text helpers (also used by simcli's script parser) ------------------------------------ */

/* Exact decimal -> float: mantissa (<= 7 digits, rest truncated) / power of ten, both exact floats, so one
   correctly rounded division; identical on x87 and SSE/NEON. Returns chars consumed (0 = not a number). */
int rt_parse_float(const char *s, float *out);

/* Iterate "key = value" lines. *pos is the read offset (start at 0). Key and value are trimmed, the comment
   is stripped. Returns 1 per pair, 0 at the end. Lines without '=' are skipped. */
int rt_kv_next(const char *text, u32 len, u32 *pos, char *key, int key_size, char *val, int val_size);

/* case-insensitive ASCII compare */
int rt_stricmp(const char *a, const char *b);

/* ---- stock --------------------------------------------------------------------------------------- */
void rt_vehicle_defaults(RtVehicleDef *v);
int  rt_vehicle_parse(const char *text, u32 len, RtVehicleDef *out);   /* 1 ok, 0 error (no mass/length) */
int  rt_consist_parse(const char *text, u32 len, RtConsistDef *out);   /* fills name/class/load/n/file[] */
/* after the host filled veh[0..n-1]: */
float rt_consist_mass_t(const RtConsistDef *c);      /* with payload x load */
float rt_consist_length_m(const RtConsistDef *c);
float rt_consist_vmax_kmh(const RtConsistDef *c);    /* lowest vehicle vmax (SNJ input) */
float rt_consist_brake_pct(const RtConsistDef *c);   /* brake weight / mass x 100 */
/* T16: speed-limit class from the stock: RT_SPD_EMU when the lead vehicle is an EMU (type = emu), else
   RT_SPD_LOCO. Hosts that build a consist from a .svc composition call this (a consist file's "class" wins). */
void  rt_consist_set_class(RtConsistDef *c);
/* T22: 1 = every vehicle tilts (tilting = 1): the train may use the tilting speed class (KR% 50) */
int   rt_consist_tilting(const RtConsistDef *c);
/* T16: number of fixed units in the consist (vehicles with fixed_unit = 1), 0 = none */
int   rt_consist_units(const RtConsistDef *c);

#endif
