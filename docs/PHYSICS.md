# Rata: train physics, sim API and measured numbers (T2, 2026-11-25)

Code: `core/rt_train.*` (physics), `core/rt_sim.*` (API), `core/rt_stock.*` (stock files), `core/rt_path.cpp`
(path queries), `core/rt_math.h` (float rules), `simcli/`, `core/tests/`. Stock: `data/stock/*.txt`.
Sources and tags: `docs/research/ROLLING_STOCK.md` (E1-E3, F). Everything marked [E] is an estimate tuned by the
numbers below; tune by feel after the first play-test.

## 1. Sim API (for front ends and wave-2 modules)

`core/rt_sim.h` is the only header a front end needs (it pulls in `rt_path.h`, `rt_stock.h`, `rt_controls.h`,
`rt_event.h`, `rt_defs.h`).

```c
RtSimOptions o; sim_default_options(&o);            /* start_front_mm (-1 = rear at s 0), start_speed_kmh,
                                                        rail (RT_RAIL_DRY/WET/LEAVES/SNOW), ready, air_density */
RtSim *sim = sim_create(&arena, &path, &consist, &o);  /* ~7 KB of the arena, consist is copied */
sim_input(sim, &controls);                          /* RtControls, sampled every step */
sim_step(sim, n);                                   /* n fixed steps of 1/60 s (time acceleration = bigger n) */
const RtSimState *st = sim_state(sim);              /* every gauge, lamp and limit, + running hash */
n = sim_events(sim, ev, max);                       /* RtEvent {step, code, arg}: sounds, messages */
```

Controls (`rt_controls.h`, all levels, never one-shot): `lever` -1..+1 (traction + / e-brake -), `brake_valve`
RELEASE / RUNNING / LAP / SERVICE (+ `brake_reduction_bar` 0..1.5) / EMERGENCY, `loco_brake` 0..1, `reverser`
F/N/R (accepted only at standstill with lever <= 0), `panto_up`, `main_breaker` (closes on a 0->1 change if the
pantograph is up, voltage present and lever <= 0; after a trip switch 0 then 1), `sander`, `horn` (off/high/low).
Reserved for wave 2: `vigilance_ack`, `jkv_ack`, `doors`, `speed_hold_kmh`.

State highlights (`RtSimState`): `s_front_mm`, `s_rear_mm`, `odo_mm`, `v_ms` (signed), `speed_kmh`,
`accel_ms2` (in the travel direction), `te_kn`, `eb_kn`, `force_kn` (= te - eb, the force needle), `air_brake_kn`,
`mr_bar`, `er_bar`, `bp_bar` (loco), `bp_rear_bar`, `bc_loco_bar`, `bc_train_bar` (coach average), `bc_rear_bar`,
`compressor`, `emergency`, lamps `slip`, `slide`, `sanding`, `adh_limited`, `panto` (RtPanto), `main_breaker`,
`line_ok`, `in_neutral`, `line_kv`, `line_a`, `trac_block` (RtTractionBlock bits: why traction is off; event `RT_EV_TRACTION_BLOCKED` when they change with the
lever up and, T8, when the lever is raised against a block, at most once per second),
`limit_kmh` (lowest limit over the whole train, class + TS9 for double-deck), `limit_front_kmh`,
`next_limit_kmh`/`next_limit_dist_mm` (5 km look-ahead), `grade_permille`, `radius_m`, train data `mass_t`,
`length_m`, `vmax_kmh`, `brake_pct`, `brake_type`, and `hash`. T16 (section 7): `ctrl_mode`, `holding`,
`fixed_unit`, `n_units`, `brake_demand`, `bc_avg_bar`, `energy_kwh`, `regen_kwh`.

### Wave-2 hooks
- `sim_set_demand(sim, RT_DSRC_ATP or RT_DSRC_VIGIL, RT_DEM_NONE / SERVICE / EMERGENCY)`: ATP (JKV) and
  vigilance brake interventions. SERVICE = full service (BP target 3.5 bar), EMERGENCY = BP vented. Any demand cuts
  traction, and traction stays off until the lever has been at <= 0 (RT_TB_LEVER_ZERO). Shown in
  `st->atp_demand` / `st->vigil_demand`, event `RT_EV_ATP_BRAKE` (arg = source*16 + level).
- `sim_set_doors(sim, open)`: traction interlock (RT_TB_DOORS).
- `core/rt_sim_int.h`: the `RtSim` struct for core modules (read `sim->train`: `s_front`, `v`, `bp_head`, ...;
  `sim->path`; push events with `rt_evq_push(&sim->evq, code, arg)`). Add module state structs there and call
  their step functions at the two marked places in `sim_step` (before the train: interlocking, JKV, vigilance,
  service; after: scoring). Event codes: train 1-99, signal 100+, JKV 200+, service/vigilance 300+ (`rt_event.h`).
- Extra path queries in `core/rt_pathx.h` (not part of the rt_path.h contract): `rt_path_speed_min_kmh`
  (over an extent), `rt_path_next_speed_change`, segment index lookups.

## 2. Model

### Kinematics
- Train front at `s_front` (s32 mm); vehicle 0 leads facing +s. `v` is signed along +s; reverser R drives to -s.
- Semi-implicit Euler at dt = 1/60 s. Position: `mm = v dt 1000 + remainder`, floor to s32, keep the float
  remainder (so 0.0002 mm steps still accumulate: test "creeps forward").
- Standstill: if |active force| <= resistive forces (brakes + starting resistance), v stays 0; a speed that would
  cross zero in a step is set to 0 (event `RT_EV_STOPPED`). Rollback on a grade works (test).
- Effective mass = sum m_i (1 + k_rot_i); k_rot 0.08 loco, 0.04 coaches [E].

### Forces
| Force | Formula | Notes |
|---|---|---|
| Traction | lever x min(TE_start, P / max(v, 0.5)) x overspeed fade, ramped at te_ramp (down 2x faster), then min(adhesion) | Sr2 280 kN / 6 MW: knee 77 km/h. Fade vmax-2..vmax+2 (Sr2 210) |
| Adhesion | mu = (7.5 / (v_kmh + 44) + 0.161) x rail x sand x adh_scale; traction uses adh_util (0.92), brakes adh_util_brake (0.85 loco / 0.8 coach) | Curtius-Kniffler. rail: dry 1.0, wet 0.7, leaves 0.45, snow 0.55. Sand: x1.3, max 1.1 x dry. Sr2 adh_scale 1.25 [E] |
| Slip lamp | demand > 1.4 x available adhesion (`slip`); `adh_limited` = at the limit at all | dry full power is adhesion-limited 10-105 km/h (no lamp); wet lights it |
| E-brake | -lever x min(EB_max, P_eb / v) x fade, needs MB + line, cut in emergency, ramped, adhesion-capped | Sr2 150 kN / 5 MW [E]; fade 8 -> 3 km/h |
| Blending | loco air BC = contact + (wanted EB - EB target after fade/power/emergency) / brake_kn x (bc_max - contact) | holds the train at rest with the lever in brake (test: holds on 10 permille); not for the e-brake ramp-up or its adhesion limit (T5) |
| Loco air cut-out (T5) | while the e-brake works (lever < 0, MB + line, no emergency, v >= eb_full_kmh) the loco's own automatic air brake is cut out: its cylinders vent (tau 0.5 s, 2 bar/s); e-brake on the loco, air on the coaches | as real locos; back below 8 km/h, without power and in emergency; the independent brake always works |
| Friction brake | brake_kn x clamp((BC - 0.3) / (bc_max - 0.3)) per vehicle, WSP cap adh_util_brake x mu x adh_scale x m g (loco: minus the e-brake force) | dead band 0.3 bar until the pads bite; wheel-slide lamp when the WSP limits or the e-brake is beyond adhesion |
| Davis | m_t x (A x start + B x v) per vehicle; start = 2 at rest -> 1 at 5 km/h | Sr2 A 20 N/t B 0.4; coaches A 15 B 0.3 [E] F1 |
| Aero | 0.5 rho CdA v^2, CdA = lead cda_head + sum cda_tail | 4.0 + 7 x 0.6 = 8.2 m2 (F1 calibration: ~31 kN at 200) |
| Gradient | -m_i g i_i / 1000 at each vehicle's centre | per vehicle: a crest is felt along the train |
| Curves | Roeckl 650/(r-55) (r >= 300) or 500/(r-30) N/kN, r clamped >= 100, x1.05 for 1524 mm, per vehicle | |

### Electrical
- Pantograph: 5 s to rise, 2 s to lower; lowering opens the main breaker. Line voltage at the lead loco's centre;
  `RT_OBJ_NEUTRAL_SECTION` objects (s, aux = length) remove it. Undervoltage trips the MB (`RT_EV_MB_TRIP`).
- MB closes only with pantograph up, voltage, lever <= 0 (else `RT_EV_MB_REFUSED`, arg = reason).
- Line: 25 kV minus 0.004 kV/A sag; current = (P_rail / 0.88 or regen x 0.85 + 150 kW aux) / kV.
  Full power ~265 A at ~24 kV; regen negative.

### Air brake
| Part | Model | Values [E] |
|---|---|---|
| Main reservoir | compressor (on MB/aux power) cuts in < 8.0, out at 10.0 bar; minus air drawn (BP charge, AR recharge, loco cylinders) / volume, leak 0.002 bar/s | 800 l, 45 bar.l/s (8 -> 10 bar in ~36 s) |
| Driver's valve -> ER | RELEASE: 5.4 bar overcharge; RUNNING: 5.0 (overcharge bleeds 0.01 bar/s); LAP: hold; SERVICE: 5.0 - reduction (down 0.4 bar/s, up 1.0 bar/s = graduated release); EMERGENCY: 0 | full service 1.5 bar |
| Relay -> BP at loco | follows ER: fill 0.35 bar/s (RELEASE 0.9), exhaust 0.6 bar/s, scaled 200 m / train length; emergency vent 6 bar/s; never above MR - 0.05 | |
| Propagation | each vehicle reads the head BP history delayed by distance / 200 m/s (250 m/s in emergency), 256-step ring | 207 m train: 0.97 s / 0.77 s to the last vehicle's centre |
| Distributor | CR = 5.0; BC target = (5.0 - BP) x bc_service / 1.5, max bc_service (2.6 bar); emergency stage below 3.0 bar (off above 3.3): bc_max 3.8; BC <= AR; AR recharges from BP (tau 4 s), loses 0.3 bar per bar of BC | |
| Cylinder lag | first order + rate cap, R: apply tau 0.8 s / 1.0 bar/s, release tau 3 s / 0.45 bar/s; P 1.2/0.85, 4/0.25; G 5/0.18, 10/0.08 | |
| Loco | BC = max(distributor (0 while cut out by the e-brake), independent brake (direct from MR, tau 0.6 s), blending) | |
| Traction cut | BP at the loco < 4.5 bar, emergency, demands, doors, MB/line | `trac_block` bits |

**Deviation (deliberate):** a real UIC distributor gives the same maximum BC at full service and in emergency. Here
full service is capped at 2.6 bar and only the emergency stage gives 3.8 bar, so that full service is ~0.64 m/s2 and
emergency ~0.94 m/s2 as asked by the design (practised full service vs emergency). Set `bc_service_bar =
bc_max_bar` in a vehicle file to get the UIC behaviour.

## 3. Stock files

`data/stock/sr2.txt`, `ed.txt`, `edfs.txt`: key = value with [S]/[S2]/[E] tags (all keys in `rt_stock.h`).
Consist `ic_sr2_7ed.txt`: Sr2 + 3 Ed + Edfs + 3 Ed, load 0.4 -> **465.0 t, 203.8 m, vmax 200 (coaches), brake
weight 149 %** (>= 132 % needed for 200 km/h, RULES B5). Ed: 51 t empty + 9 t payload, 26.4 m [S] (rail API
compositions: Ed, Edfs, Eds, ERd, CEd 2640 cm, Edo 2740 cm; T5, was 26.8 m [E]).

## 4. Measured numbers (Mac `rt_tests`, identical on VC6; level dry unless noted, 465 t IC)

| Measurement | Value | Expectation (ROLLING_STOCK / design) |
|---|---|---|
| 0-100 km/h | **64.5 s**, 933 m | 50-70 s |
| 0-160 km/h | **120.6 s** | |
| 0-200 km/h | **179.2 s** | Sm3 does 193 s (S2) |
| top speed, level, full power | **210.7 km/h** (overspeed fade at Sr2 vmax 210) | train SNJ is 200 (JKV's job) |
| resistance at 200 km/h | **30.8 kN** | ~33 kN (F1) |
| at adhesion limit during 0-200 (dry, full lever) | 66 s (10-105 km/h), no slip lamp | |
| 0-100 km/h wet rail | **92.8 s**, slip lamp on | |
| 10 permille, full power: speed after 30 km | **209 km/h** (still at the vmax fade; P/v 103 kN > 46 kN grade + 33 kN) | |
| 10 permille, lever 0.5: balancing speed | **157.5 km/h** | |
| 10 permille hill start 0-50 km/h | **36.8 s** | |
| emergency from 200 km/h | **1787 m, 62.6 s**, mean 0.89, peak 0.94 m/s2 | 1.7-2.0 km, 0.9-1.0 m/s2 |
| emergency from 160 km/h | **1175 m, 50.8 s** | |
| full service from 200 km/h | **2658 m, 93.4 s**, mean 0.60, peak 0.64 m/s2 | 0.6-0.7 m/s2 |
| full service from 160 km/h | **1755 m, 76.1 s** | |
| service 0.7 bar from 160 km/h | 3823 m, peak 0.28 m/s2 | |
| e-brake only (lever -1) from 160 km/h | 3097 m, peak 0.34 m/s2 | 150 kN / 489 t effective |
| e-brake + full service from 160 km/h, dry (T5) | 1359 m, **no wheel-slide lamp** (loco air cut out) | was: lamp lit ~50 s on dry rail |
| e-brake + full service from 160 km/h, leaves (T5) | wheel-slide lamp lit 64 s (genuinely low adhesion) | |
| full service at rest: rear BP starts falling | 1.55 s | |
| full service: rear BC > 0.3 bar (pads bite) | 2.35 s | |
| full service: loco / rear BC at 95 % | 5.6 s / **6.5 s** | R: 5-7 s on ~230 m |
| release from full service: rear BC < 0.1 bar | **13.3 s** | R: 10-15 s |
| emergency: rear BC > 0.3 bar / 95 % | 1.1 s / **4.9 s** | 3-4 s to act, ~6 s to 90 % |
| determinism hash (rt_tests, mixed, 600 s) | `aab4d510` (T5; was `2901547f`) | |

Other checks (90 in `rt_tests`): parser exactness, path queries and fallbacks, starting resistance holds a tiny
lever, mm-remainder creep, reverser refusal/accept, neutral-section MB trip + re-close, crest gravity cancels,
ATP service demand + lever-zero latch, doors interlock, limits over the train extent and TS9, cold start
(pantograph, MB, compressor), compressor cycling after a release; T5: e-brake + full service without a slide lamp
on dry rail (loco automatic brake cut out, back at rest), with it on leaves, loco air in emergency, independent
brake with the e-brake.

## 5. simcli

```
cd simcli && make -f Makefile.mac test          # Mac: tests + replay hashes
./simcli -path test:level|climb10|crest|curves|steps|mixed | ../data/services/X.rrp
         -consist ../data/stock/ic_sr2_7ed.txt -script scripts/accel.txt [-csv out.csv] [-every N] [-tmax S]
         [-start M] [-v0 KMH] [-rail wet] [-cold] [-events] [-hash] [-trace FILE]
```
Script lines fire in order when their conditions hold: `t=S`, `v>=K`, `v<=K`, `s>=M`, `d>=M`, `after=S`, `stop`;
actions `lever=`, `brake=release|running|lap|service:R|full|emergency`, `loco=`, `panto=`, `mb=`, `rev=F|N|R`,
`sand=`, `horn=off|high|low`, `atp=`, `vigil=`, `doors=`, `mark=NAME`, `end`; T22: `bh=` (dual brake handle 0..1),
`tilt=0|1` (tilt failure / back). Scripts: `scripts/accel.txt`,
`emerg.txt`, `service.txt` (use `-v0 200`), `cold.txt` (`-cold`), `replay.txt`, `replay2.txt`, `route_short.txt`.
The summary prints marks with deltas (stopping distances), max speed, BP/MR range and the hash. `-trace` writes the
hashed state bits every step: diff two builds' traces to find the first divergent step.

## 6. Determinism across Mac / VC6 / real x87 (important for every core author)

**Finding (2026-11-25):** 86Box's emulated x87 ignores the precision-control bits and computes in host double, so
`_controlfp(_PC_24)` does not help in the VM, and values kept in FPU registers between operations are more precise
than the Mac's floats. VC6 also folds constants across a chain (`y * 3.6f * 0.2f` became `y * 0.72f`) even with
`/Op`. Fix, as now used throughout the T2 core: **one float operation per statement** (assign every + - * /
result to a float variable before using it again; no expressions in comparisons, inline-helper arguments or
returns), VC6 `/Op` (stores every assignment), Mac `-ffp-contract=off`, f-suffixed literals, no int > 2^24 to
float in the step. A single operation on two floats evaluated in double and rounded to float is the correctly
rounded float result, so Mac, 86Box and a real x87 (any precision mode) agree. Rules in `core/rt_math.h`.

Results (VC6 build in VM A, `w98 run`, vs Mac), current after T9 (2026-11-25: re-baked paths with smoothed CURV,
vertical curves in GRAD and repeater balise groups; JKV info mode added, default realistic). Earlier hashes in
brackets: after T5, then before T5:
| Run | Mac | VC6 (86Box) |
|---|---|---|
| `simcli -path test:mixed -script scripts/replay.txt -hash` | `07b443a6` (`ac761662`) | `07b443a6` |
| `simcli -path test:crest -rail wet -script scripts/replay2.txt -hash` | `4fa8e18b` (`1b608091`) | `4fa8e18b` |
| `simcli -path ../data/services/ic142_20261124.rrp -script scripts/route_short.txt -hash` (with T3 signals + JKV) | `8db33ed4` (`aac329e5`; `453c794d`; `06e2a6e3` before JKV) | `8db33ed4` |
| `simcli -path ../data/services/ic93_20261124.rrp -script scripts/sig_ic93.txt -hash` (T3) | `75619d32` (`ccbc3287`; `382b02dd`) | `75619d32` |
| `simcli -svc ../data/services/<id>.svc -autopilot -hash` (T4): ic93 / ic183 / ic142 | `c4b4fe62` / `e7189610` / `69ffe694` (`b7d3cfbf` / `6e52d118` / `1cd499d2`) | same |
| the same with `-jkv helpful` (T13 JKV preview; T9 in brackets): ic93 / ic183 / ic142 | `af539f35` / `c837dc2b` / `05b9d786` (`010f7d84` / `102863f3` / `ccc0025c`) | **same on VC6** (checked 2026-11-28 by the main session, all three) |
| T16 (2026-11-28, re-baked services by T15; realistic JKV display lead, new autopilot): `-svc <id>.svc -autopilot -hash` ic93 / ic183 / ic142 / ic151 / ic80 / ic86 / k9065 / k9128 / k9289 | `b08e2b6c` / `1c55d0ab` / `f5080808` / `3b24fef7` / `ef0f095b` / `3e6bc64d` / `17786a19` / `71145e8c` / `14a76df5`; `-jkv helpful`: `3b2ce50f` / `a176a7ff` / `094c7b72` / `59975207` / `5a26aac4` / `fd8b4fac` / `85e26b14` / `6bc43370` / `eb018de2`; `sig_ic93.txt` `b1af1b86`; replays `07b443a6` / `4fa8e18b` unchanged | not checked (VM A locked during T16) |
| T19 (2026-11-28: K services re-baked without long-distance ghosts; 8 km route window; door commands): ic93 / ic183 / ic142 / ic151 / ic80 / ic86 unchanged (realistic and helpful), `sig_ic93.txt` `b1af1b86`, replays unchanged; k9065 / k9128 / k9289 | `b46c5a7a` / `3f91c351` / `b46c5a7a`; `-jkv helpful`: `36a5828f` / `7c9633ee` / `36a5828f` (k9065 and k9289 now run identically: same path and the same K ghosts relative to their timetable) | VC6 not checked (VM A held by T17) |
| T22 (2026-11-28, Sm3 + tilting + dual control): every row above unchanged (Mac); new: `simcli -path test:level -consist ../data/stock/sm3x1.txt -script scripts/accel.txt -hash`; `-svc <id>.svc -autopilot -hash` on T21's Pendolino bakes s9 / s64 / s72 / s115 (and its IC ic5 / ic8) | `91f84852`; `34cb3413` / `f1e9f1d0` / `3c29b2dc` / `5f9504e5` (`fb77fc0b` / `44681862`); `-jkv helpful`: `c4b8c4bf` / `b6f44555` / `9f22edbe` / `4e96189a` | **same on VC6**: `91f84852`, s9 / s64 / s72 / s115 `34cb3413` / `f1e9f1d0` / `3c29b2dc` / `5f9504e5`; the whole `rt_tests` output (454 checks, all printed numbers) identical on VC6 (before the last autopilot comfort tweak, which touches only the Sm3 runs) |
| T24 (2026-11-28: the T21 ghost rules (junction clamp, passing loops) now for every service; `.rrp` unchanged, `.svc` ghost lists changed for the 6 IC services, K and S/Lahti services unchanged): `-svc <id>.svc -autopilot -hash` ic93 / ic183 / ic142 / ic151 / ic80 / ic86 (scores unchanged: 942 / 942 / 938 / 942 / 932 / 938; helpful ic80 942) | `b5906a41` / `54a19df0` / `5836a6c5` / `5e5fb3a5` / `af4abb54` / `8d99b04f` (were `b08e2b6c` / `1c55d0ab` / `f5080808` / `3b24fef7` / `ef0f095b` / `3e6bc64d`); `-jkv helpful`: `688c0bb2` / `a5c31648` / `f8490ea9` / `5d20dbb9` / `449e79f0` / `4cfcc31f` (were `3b2ce50f` / `a176a7ff` / `094c7b72` / `59975207` / `5a26aac4` / `fd8b4fac`); k9065 / k9128 / k9289, s9 / s64 / s72 / s115, ic5 / ic8 and the replays unchanged; `rt_tests` 454 passed | VC6 not checked |
| `rt_tests` full output (all numbers, det hash `aab4d510`, T3 smoke hash `1655584b`) | 343 passed (90 T2; T8: +21; T9: +10 JKV mode checks; T13: +29 aid / preview / early departure; T16: +63 test_t16.cpp; T3 smoke hash now `8ff929e1`); T19: 375 (+1 T3 window check, +31 test_t19.cpp), det hash and T3 smoke hash unchanged | not re-checked after T13 (VM A held); 251 identical after T9 |

VC6: `~/Documents/86box/samba/w98 build 'rata\simcli'` (no warnings at /W3), then
`w98 run 'M:\dev\rata\simcli\simcli.exe -path test:mixed -consist ..\data\stock\ic_sr2_7ed.txt -script scripts\replay.txt -hash' -C 'M:\dev\rata\simcli' -t 180`.
Any hash change on one platform only = a float-rule violation (or a compiler difference): bisect with `-trace`.

## 7. Sm5 and the combined controller (T16, 2026-11-28)

**Stock** `data/stock/sm5.txt` = one whole 4-car unit (Bo'2'2'2'Bo', 75.2 m, 132 t + 24 t payload x load; a 2-unit
train is `sm5 sm5`, consists `sm5x1.txt` / `sm5x2.txt`, class `emu`). Sources ROLLING_STOCK E1-E3/F1: 200 kN to
47 km/h and 2.6 MW (hourly) [S2], 160 km/h [S2]; e-brake 110 kN / 3 MW, Davis 18 / 0.35, CdA 3.0 (+1.0 per coupled
unit), brakes and the JKV data [E]. New stock keys (all optional, `rt_stock.h`):
| key | Sm5 | meaning |
|---|---|---|
| `control = combined` | yes | train control mode `RT_CTRL_COMBINED` (rt_controls.h) from the lead powered vehicle |
| `ep_brake = 1` | yes | electro-pneumatic direct service brake: per-vehicle cylinders set electrically, timing tau 0.35 s / 3 bar/s (release 0.5 s / 2 bar/s), no brake-pipe delay; the brake pipe stays as the emergency loop (its distributors use the same fast timing) |
| `adh_mass_frac = 0.53` | yes | share of the mass on the driven axles (4 of 10; axle load 17.4 t [S2]) for traction and e-brake adhesion |
| `fixed_unit = 1`, `jkv_decel_ms2 = 0.8` | yes | JKV fixed unit (RULES B5): JL = `RT_JKV_JL_FIXED`, PIT = number of units, PAI/JP 0, deceleration = the stored 0.8 m/s2 |
| `hold_brake = 0.3` | yes | holding brake at standstill (30 % of full service) while no traction is applied |
`rt_consist_set_class(c)` sets `RT_SPD_EMU` when vehicle 0 is an EMU (simcli does this for `-svc`; the front end
must too), `rt_consist_units(c)` counts fixed units.

**Combined control** (`RT_CTRL_COMBINED`, `rt_controls.h`): one controller `lever` -1..+1. Positive = traction as
before; negative = blended brake demand b = -lever (ATP / vigilance SERVICE demand = 1; holding brake at standstill
= max(b, 0.3) while the lever gives no traction). Wanted force = b x the train's full-service friction force
(Sm5: 162 kN). The e-brake gives what it can (curve x low-speed fade, adhesion), the EP brake fills the rest at once
(based on the e-brake's target, so the total neither overshoots while the e-brake ramps up nor dips while it fades).
`brake_valve` is read only for `RT_BV_EMERGENCY` (brake pipe vented, distributors at bc_max, e-brake off); other
positions, `brake_reduction_bar` and `loco_brake` are ignored. Traction blocks as before (doors, demands, MB).
The loco-hauled path is untouched: every T2-T13 hash is the same (`aab4d510`, `07b443a6`, `4fa8e18b`).

**Gauges for an EMU desk** (`RtSimState`): `ctrl_mode` (1), `brake_demand` 0..1 (show as %), `bc_avg_bar`
(average cylinder pressure over all vehicles = "BC per bogie"; with one unit `bc_train_bar` is 0 because there are
no coaches), `bc_loco_bar` (= the lead unit), `holding` (holding-brake lamp), `mr_bar`, `bp_bar` (stays 5.0 except in
emergency), `n_units`, `fixed_unit`; `energy_kwh` / `regen_kwh` (traction at the rail / e-brake recovered, both trains).

**Measured** (`rt_tests` T16 part, level, dry, load 0.4: 1 unit 141.6 t, 2 units 283.2 t):
| measurement | value | expectation |
|---|---|---|
| 0-100 km/h, 1 unit / 2 units | **29.1 s** / 29.8 s (wet rail 35.4 s) | 25-30 s (ROLLING_STOCK E1: 1.2 m/s2 peak, ~1.0 average) |
| 0-155 km/h | 63.6 s | |
| start TE dry / wet | 200 / 160 kN (driven-axle adhesion) | |
| full service (lever -1) from 100 | **26.5 s, 368 m, mean 1.05 m/s2**, peak 1.08 | 1.0-1.1 (E3) |
| full service from 160 | 41.6 s, 919 m, mean 1.07 m/s2 | |
| emergency from 100 / 160 | **22.4 s, 322 m, mean 1.24** / 35.1 s, 795 m, 1.27 m/s2 | 1.2-1.3 (E3) |
| EP brake at rest, lever -1: BC 95 % of 3.2 bar | **1.37 s**, brake pipe stays 5.00 bar | EP < 2 s (E3) |
| lever -0.5 at 100 km/h | 78 kN e-brake, 0 friction | e-brake first |
| lever -1 at 100 km/h | 110 kN e-brake + 52 kN EP = 162 kN | EP fills in |

## 8. Open / later
- Tuning by feel after the play-test: adhesion scale, e-brake force, brake timing, Ed masses (no data sheet).
- Speed hold (nopeusohje) reserved in RtControls; push-pull (Edo cab car) and multiple powered vehicles' panto/MB
  are not modelled (traction already sums all powered vehicles).
- Line receptivity for regen, wire-end signs (T-121), sand consumption, brake fade with temperature, wind.

## 9. Sm3 Pendolino: dual control, the tilting speed class (T22, 2026-11-28)

**Stock** `data/stock/sm3.txt` = one whole 6-car tilting unit (158.9 m, 328 t + 25 t payload x load, 24 axles of
which 8 driven, 309 seats; consists `sm3x1.txt` / `sm3x2.txt` (= `sm3 sm3`, 317.8 m), class `emu`). Sources:
ROLLING_STOCK.md Sm3 column [S2] (4.0 MW, 220 km/h, 0-100 57 s, 0-200 193 s, 140-0 39 s, 200-0 59 s, tilt 8 deg),
RULES.md B5 (KR%), RATO 2 (2010) Liite 1 (tilting). New stock keys: `control = dual` (RT_CTRL_DUAL), `tilting = 1`
(`rt_consist_tilting(c)` = every vehicle tilts). Values: TE 190 kN to 4.0 MW at the rail (knee 76 km/h), adh_mass_frac
0.33, e-brake 150 kN / 4 MW, EP brake 360 kN at 3.8 bar (full service 3.4 bar), Davis 12 / 0.25, CdA 9.0 (+1.5 per
coupled unit), fixed unit, JKV stored deceleration 0.75 m/s2, brake weight 500 t (148 %), holding brake 0.3 [E].

**Dual control** (`RT_CTRL_DUAL`, rt_controls.h): `lever` 0..1 = traction handle, `brake_handle` 0..1 = brake handle
(the blended demand of section 7: 1 = full service; > 0 cuts traction; a negative lever is 0). Front-end notches:
`RT_DUAL_TRAC_NOTCHES` 8 (keys A / Z), `RT_DUAL_BRAKE_STEPS` 7 (keys K / M); the core takes any value. Backspace =
`RT_BV_EMERGENCY` as on the Sm5; holding brake at a standstill without traction; ATP / vigilance service = full
service. State: `ctrl_mode` 2, `brake_handle`, `brake_demand`, `bc_avg_bar`, `holding`. The physics are the combined
mode's (e-brake first, EP fills in at once); the autopilot drives both handles (`RtAutopilot.dual`).

**Measured** (`rt_tests` T22, level, dry, load 0.4: 338.0 t; identical on VC6):
| measurement | value | expectation (S2) |
|---|---|---|
| 0-100 km/h, 1 unit / 2 units / wet rail | **56.9 s** / 57.5 s / 62.4 s | 57 s |
| 0-160 / 0-200 km/h | 118.8 s / **187.3 s** | 193 s |
| top speed, level | 220.2 km/h (overspeed fade at vmax) | 220 |
| full service (brake handle 1) 200-0 | **60.2 s, 1662 m, mean 0.92 m/s2** (2 units: same) | 59 s |
| full service 140-0 | 42.7 s, 832 m | 39 s |
| emergency 200-0 / 140-0 | 54.0 s, 1514 m, 1.03 m/s2 / **38.5 s**, 764 m | (magnetic track brake folded into the EP force) |
| driving aid planning deceleration | 0.764 m/s2, build-up 1.5 s + margin 3.5 s (all EP) | |

**The tilting speed class.** The Infra data have no tilting class (DATA.md). RATO 2 (2010, `lo_2010-03`, Liite 1
"Kallistuvakorisen kaluston Sm3 ja Sm6 nopeus"): the tilt acts above 70 km/h in canted curves only; curve speed
V = sqrt(R (D + I) / 12.5) with cant deficiency I <= 293 mm for the Sm3 / Sm6 (conventional passenger trains: 130 mm
above 120 km/h, else 105; 2.6.3.1), cant D <= 150 mm (2.6.3), 8 deg body tilt at 1.706 m/s2; with the tilt off
the speed is the conventional stock's; and "the JKV cannot give different train-type speeds for tilting stock, so
their maximum speed is always set with the Sm3's values". The rule (`rt_pathx.h`, `rt_path_tilt_speeds`, integer
maths, table `rt_tilt_rule`), per speed segment of the train's class (limit Vc):
1. straight (no |R| <= 20 km), Vc <= 70, or a diverging switch on the path in the segment: Vc;
2. R = the tightest radius; normal cant Dn = min(8 Vc^2 / R, 150) (RATO 2.6:6; < 20 mm = uncanted: Vc);
   Vconv = sqrt(R (Dn + I_conv) / 12.5). Vconv > Vc + 10: the curve doesn't set Vc: Vc. Vconv < Vc - 10: Vc is
   already beyond a conventional train = the EMU class already holds the tilting speed: Vc with the tilt, and with
   the tilt off Vconv floored to 5 km/h (at least the loco-hauled class);
3. else the curve sets Vc: D = 12.5 Vc^2 / R - I_conv (20..150), Vt = sqrt(R (D + 293) / 12.5) floored to 5 km/h,
   capped at the line's design max (the highest Vc within 2 km either side), 220 and vmax.
**Finding:** on our routes the EMU class (`moo`) above 160 km/h already IS the tilting speed (only Sm3 / Sm6 run
EMU speeds above 160): e.g. Kerava-Lahti oikorata 210 (loco-hauled 160) in R 1400, where a conventional train may
run at most 177; HKI-RI km 28-36 200 (loco-hauled 170) in R 1500. So the rule raises nothing on HKI-RI / HKI-LH
(none of their curves sets a conventional limit) and lowers 4-7 segments per route when the tilt is off (s9:
210 -> 175, 220 -> 195 / 205, 200 -> 180 / 160 / 150, 150 -> 125). On a synthetic curvy line it raises 160 -> 200 in
R 1200 and 140 -> 175 in R 900 (+25 %). A baked tilting class would win (hook `baked_tilt_kmh` in rt_path.cpp; the
rt_path.h contract has none yet).

**In the sim:** a tilting train gets `sim->path = &path_tilt` (a copy of the host's path whose speed array switches
between the tilting and the tilt-off arrays; same segmentation). Every module (speed limit over the train, JKV,
aid, autopilot via `sim_path`, scoring) uses it. Tilting limits apply while `tilt_ok` and the JKV train data say
KR% 50 (default for a tilting train; `sim_jkv_set_train_data` with KR% 0 switches back). `sim_set_tilt(sim, 0)` =
tilt failure: the tilt-off limits at once (`RT_EV_TILT` arg 0); at 170 km/h in a 175 / 140 curve the JKV gives an
emergency (170 > 140 + 15). Lineside signs show the conventional speeds; speeds above 70 km/h and tilting speeds are JKV-only (RULES T-101).
State: `tilt_train`, `tilt_ok`, `tilt_on`, `limit_conv_kmh` (tilt-off limit over the train), `cant_mm` (display cant
at the front for every train: max(normal cant, assumed cant), signed like `radius_m`), `tilt_deg` (body tilt, Sm3:
4.67 x aq up to 8 deg, aq = V^2 / (12.96 R) - D / 163, above 70 km/h while the tilt works, 5 deg/s; + = rolls left;
display only, never hashed). Non-tilting trains: unchanged (every earlier hash is the same).
