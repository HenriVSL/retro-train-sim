# Rata: service, doors, vigilance, scoring, autopilot (T4, 2026-11-25)

Code: `core/rt_service.*` (clock, stops, doors, departure handshake, composition -> consist helpers),
`core/rt_vigil.*` (vigilance device), `core/rt_score.*` (scoring + report card), `core/rt_autopilot.*` (test driver),
`core/rt_t3view.h` (T4's read-only view of T3's signal/JKV state), tests `core/tests/test_service.cpp` (67 checks,
run from `rt_tests`), stock `data/stock/eds.txt erd.txt ced.txt edo.txt`, runs `docs/runs/`.
All four modules follow the float rules of `core/rt_math.h` (the autopilot too: its controls feed the sim).

## 1. Host flow

```c
RtService svc;  rt_svc_load(text, n, &arena, &svc);               /* T1's parser (svc.lead = the `lead` keyword) */
n = rt_composition_parse(svc.composition, svc.lead, names, RT_MAX_VEH, &vmax);  /* "sr2 ed eds ..." front to back */
/* host loads data/stock/<name>.txt for each (unknown type -> rt_stock_fallback(name) + a warning) */
rt_consist_cap_vmax(&consist, vmax);                              /* "max 160 km/h" -> coach vmax (JKV SNJ) */
o.start_front_mm = svc.start_s;  sim = sim_create(&arena, &path, &consist, &o);
/* check sim_state(sim)->s_rear_mm >= 0 (the train fits behind the start) */
sim_set_service(sim, &svc);          /* T4 clock/stops/doors/vigilance/scoring + T3 exit signals/ghosts */
rt_autopilot_init(&ap, &path, &svc, &consist);                    /* optional: test driver / time skip */
each step: rt_autopilot_step(&ap, sim, &ctl); sim_input(sim, &ctl); sim_step(sim, 1);
rt_report_card(sim, buf, size);      /* text report; rt_score_state() / rt_penalty_text() for a GUI */
```
`simcli -svc data/services/X.svc [-autopilot] [-report] [-summary FILE.csv] [-script FILE] [-rail wet] [-csv F]`
does all of this (stock from `../stock` next to the .svc or `-stock DIR`; `-consist FILE` overrides the composition).
The run ends 1 s after the service is complete or failed; `-tmax` defaults to 7200 s with `-svc`.

**Consist order.** The composition line is `LOCOS + WAGONS (...)`, wagons in API location order. `lead Sr2`:
loco first, then the wagons. `lead Edo` (push-pull, IC 142): the wagons with the Edo in front (reversed if the
Edo is listed last), the loco(s) at the rear. The train model handles this as it is: vehicle 0 leads (the Edo's
cab holds the driver's brake valve, the brake pipe propagates from the front), traction and the pantograph are at
the Sr2 (`RtTrain.loco` = first powered vehicle). Results: IC 93 `sr2 ed eds erd ced edo` 363 t 152.0 m,
IC 183 `sr2 ed ed ed eds erd ced edo` 472 t 204.8 m, IC 142 `edo ced erd edfs ed ed sr2` 418 t 178.4 m, all
vmax 160 km/h (composition `maximumSpeed`), brake weight 149 % (T5: Ed/Edfs 26.4 m as the compositions give; the
`.svc` `length_m` 152 / 205 / 178).

## 2. Service model (`rt_service`)

- **Clock:** `sim->clock_s` (u32 seconds since local midnight; T3 reads it) starts at `svc.start_time` and
  advances by 1 every 60 steps (integer, `RtServiceState.sub` holds the steps). In `RtSimState.clock_s` too.
- **Stops:** `stop[0]` is the departure station: the train stands there boarded, doors locked, `depart_ready = 1`,
  `sim->depart_request = 1`. Every later C (commercial) or T (technical) stop is "the next stop"
  (`st.next_stop_idx`, `st.next_stop_dist_mm` = stop mark - front). P rows are timing points.
- **Arrival:** standstill with the front no more than `arrive_window_mm` (50 m) before the mark and the coaches
  (passenger vehicles, not the loco) within the platform +- `plat_tol_mm` (2 m); T stops: front within +-50 m of
  the mark. The arrival is tentative (phase STOPPED) until the doors are released on the right side; moving again
  before that = "re-stop" (10 points, free if the train stood more than 25 m short, e.g. at a signal).
  **T25 (play-test 1.1, S 9 stood 63 m short at Tikkurila, fully on the platform, and was stuck: no arrival, the door
  release cost 60 "before stopping at the stop mark", no dwell, no `depart_request`, the exit signal red forever, and
  nothing told the driver):** at a commercial stop with a platform the front may stand up to `arrive_short_mm` (80 m)
  short of the mark (or anywhere past it while the passenger part is on the platform); the mark distance is scored
  (the accuracy bands: beyond 25 m = 0 points). A passenger part longer than the platform: its front coach on the
  platform is enough. **Badly placed at the next stop's platform** (some part of the train on it, phase RUN: part of
  the train off the platform, more than 80 m short, or past the platform end within `missed_margin_mm`):
  `rt_service_misplaced(sim, &drive_mm)` = 1 with the distance to the mark (+ forward, - back), and a door release
  there is refused with `RT_EV_SVC_DOORS_REFUSED` arg `RT_DREF_PLACE` (no penalty, doors stay shut,
  `RtServiceState.place_mm` = the distance). Never stuck: CLOSE always closes released / open doors, and a standstill at
  a placed position is the arrival whatever happened before (tests `core/tests/test_t25.cpp`: 63 m short -> stop made,
  dwell, ready, the exit signal clears at 16:31:00, service complete without penalties; 120 m short with the rear
  35.6 m off the platform -> refused "+120 m", CLOSE, drive on -> made; 3.5 m past the platform end -> refused
  "-5.7 m", reverse to the mark, a wrong-side release (penalty) -> CLOSE -> the right side -> made).
- **Doors** (`RtControls.doors` = a one-step command since T19, `RtDoorCmd`: `RT_DOORCMD_NONE` 0, `LEFT` 1,
  `RIGHT` 2, `CLOSE` 3; the host sends it with `sim_input` for one step (the key press) and NONE after; the core acts
  on every command and consumes it in that step, so a host that keeps it set gets the same command each step: one
  release, the rest refused "busy"). Was until T19: a level that acted on changes, so after the conductor's
  automatic close or a release refused while rolling the host's level stayed 1 and the next key press did nothing
  (play-test 4: "I need to press W and then Q or E"). LEFT / RIGHT: release refused while moving (event, no penalty; T25: also refused, `RT_DREF_PLACE`, when badly placed at the next stop's platform) -> released -> `door_open_s` 3 s -> open (passengers) ->
  dwell: at least `dwell_min_s` 20 s open and until `dep - ready_early_s - door_close_s - conductor_s` -> the
  conductor closes them (closing chime event, `door_close_s` 5 s) -> locked -> `conductor_s` 3 s -> ready signal
  (`ready_early_s` 10 s before the departure time when the dwell allows): phase READY, `st.depart_ready = 1`,
  `sim->depart_request = 1` (T3's exit signal then clears 3 s before the departure time, or 5 s after a late
  ready signal: docs/SIGNALS_JKV.md). `sim_set_doors` keeps the traction interlock while the doors are not locked.
  Released on the wrong side or away from a platform: the doors open anyway (penalty); CLOSE and release the
  right side. CLOSE is ignored when the doors are closed or closing. Driver closing before the dwell ends: penalty (+1 point per second early), the stop still proceeds.
  Technical stops: no doors, ready after `dwell_tech_s` 10 s and `ready_early_s` before the departure time. Terminus: doors open for
  `terminus_dwell_s` 20 s -> service complete (`st.svc_result = 1`).
- **Departure:** moving off from DWELL/READY ends the stop (penalty if more than 5 s before the departure time, T13:
  section 4);
  `depart_request` is cleared when the whole train has left that platform (or 400 m past the mark).
- **Missed stop:** first coach more than 5 m past the platform end (T stop / no platform: 50 m past the mark)
  without the stop made: 300 points, next stop; at the terminus the service fails.
- **Delay readout** `st.delay_s` (+ = late): set when a timing point is passed (front at its `s_ref`, vs `dep`), at
  an arrival (vs `arr`) and at a departure (vs `dep`).
- State fields (`RtSimState`): `clock_s svc_active svc_phase svc_result at_platform doors door_side depart_ready
  vigil_level next_stop_idx next_stop_dist_mm next_stop_side next_stop_kind delay_s score_total score_penalty
  n_penalties`, T19 `at_stop at_stop_idx`.
- **`next_stop_dist_mm`** is measured to the mark in use, `rt_service_stop_s(sim, k)` (formation mark for fixed units,
  else the `.svc` `s_stop`; checked T19 for Sm5 x1 on k9128: 0 m when standing at the mark). It is the real distance,
  so a train that stopped short (the arrival window allows 50 m) keeps a positive value while standing (play-test 4:
  "+30 m" at Pasila): use `at_stop` for "at the stop".
- **T19 `at_stop` / `at_stop_idx`** (`u8`, in the former `pad_svc`): 1 from the moment stop `at_stop_idx` is made
  (doors released on the right side at a C stop = phase DWELL; standing at a T stop; the service start at stop 0)
  through READY and while departing, until the train has left that platform (rear past the platform end; without a
  platform 400 m past the mark: the `depart_request` clear rule). `next_stop_idx` already names the next stop once
  the train moves off, so the front end shows `svc.stop[at_stop_idx]`'s departure time while `at_stop` is 1, and the
  next stop otherwise. 0 at STOPPED (stop not made yet), at the terminus (DONE) and without a service.

**T16 EMUs (Sm5, every vehicle a fixed unit):** door timings `rt_service_defaults_emu()`: door_open_s 2,
dwell_min_s 12, door_close_s 4, conductor_s 0 (driver-only operation: the doors-locked lamp is the ready signal), so a
24 s commuter dwell (the timetables' arr -> dep) leaves time for the 3 s exit-signal pre-clear. **Commuter formation
marks:** at each commercial stop the stop mark is the path's formation mark (`STOP_MARK` with `RT_OBJF_FORMATION`,
T-273..T-275, `aux` = units, baked by T15) on that stop's platform for the train's unit count (1 or 2); without one
(e.g. the Helsinki buffer "P") the `.svc` `s_stop`. `rt_service_stop_s(sim, k)` returns the mark in use (arrival,
stop error, `next_stop_dist_mm`, the autopilot); T15 bakes `s_stop` = the mark for the service's own formation, so a
service driven with its own formation gives the same marks (checked on k9065).

Tunables `RtSvcConfig` (`rt_service_defaults`): dwell_min_s 20, dwell_tech_s 10, terminus_dwell_s 20,
door_open_s 3, door_close_s 5, conductor_s 3, ready_early_s 10 (T5), arrive_window_mm 50000 (T stops +-50 m),
arrive_short_mm 80000 (T25: C stops), plat_tol_mm 2000, missed_margin_mm 5000, clear_request_mm 400000. Host tuning: write `sim->service.cfg` after `sim_set_service` (core-internal access) or
change the defaults.

Events 310-322: arrived, doors_released, doors_refused, doors_open, doors_closing (arg 0 conductor / 1 driver:
the chime), doors_closed, depart_ready (conductor's signal), departed, passed (timing point), missed, restop,
stop_made, service_end.

## 3. Vigilance (`rt_vigil`, turvalaite)

Runs only above `active_kmh` (3 km/h) and only with a service (or `rt_vigil_enable`; T2 tests/replays don't see it).
`interval_s` 45 s without a control change -> lamp (event 300), `lamp_s` 3 s later the buzzer (301),
`buzzer_s` 2 s later an emergency brake demand `sim_set_demand(RT_DSRC_VIGIL, EMERGENCY)` (302).
Any change of a control (lever, valve, reduction, loco brake, reverser, panto, MB, sander, horn, doors, speed hold,
rising edge of the JKV or vigilance key) acknowledges (303) and restarts the timer. The brake demand stays until the
train is at a standstill and the driver acknowledges (304). `st.vigil_level` 0 off / 1 lamp / 2 buzzer / 3 brake.

## 4. Scoring (`rt_score`) and the report card

Per scheduled stop (committed at the door release / technical stop): **accuracy** |front - mark| <= 0.5 / 1 / 2 /
5 / 10 / 25 m -> 150 / 120 / 100 / 70 / 40 / 10; **arrival time** (T16: peaked at on time, both ways) late or on
time <= 5 / 30 / 60 / 180 s -> 60 / 50 / 30 / 10, early <= 5 / 30 / 60 / 120 s -> 60 / 50 / 30 / 10, beyond: 0
(was: more than 60 s early = 20, so 8.8 minutes early at Riihimäki still earned points); **comfort** 50 minus 10/20 each for max deceleration > 0.75/0.95 m/s2,
jerk (0.5 s samples) > 0.5/1.0 m/s3 and the deceleration in the last moving step (stopping jolt) > 0.35/0.6 m/s2,
all over the last 200 m. **Timing points** (T16, peaked): late <= 30 / 60 / 120 s or early <= 30 / 60 / 90 s -> 5 / 3 /
1, else 0 (was: 5 within +-60 s). **Energy (T16, light):** energy used = traction energy at the wheels - 80 % of what
the electric brake fed back (`regen_credit`), compared with a reference: every section between two C/T stops run at
exactly its timetable average speed (one acceleration 0.5 m_eff v^2 + Davis/aero resistance x distance + m g x height
gained, per section >= 0). Used / reference <= 120 / 135 / 155 / 185 % -> 40 / 30 / 20 / 10, else 0, awarded when the
service is complete; the report also shows the coasting share (moving > 10 km/h with no traction and no brakes) and
the kWh. Running flat out to arrive minutes early typically uses 140-260 % (the reference rewards keeping to the
timetable, coasting where it allows and braking electrically). The best possible score is the sum: 950 for the
HKI-RI IC services (3 stops x 260 + 26 points x 5 + 40), 3700 for the 14-stop Sm5 services (14 x 260 + 4 x 5 + 40).
Band lookups for a GUI: `rt_score_time_pts`, `rt_score_pass_pts`, `rt_score_energy_pts`; state
`energy_used_kwh`, `energy_ref_kwh`, `energy_pct`, `energy_bonus`, `coast_pml`, `pass_bonus` (`rt_score.h`).

Penalties (each logged with clock, km, points and a plain-English reason; `RT_EV_SCORE_PENALTY` arg = log index):
| code | points | when |
|---|---|---|
| OVERSPEED | base 5 / 15 / 40 / 100 for max excess <= 5 / 10 / 20 / more km/h, + 2 / 5 / 20 / 50 per 10 s | speed > limit + 2 km/h (limit = lowest over the train, incl. TS9, and the train's max speed); one episode until back at or under the limit |
| JKV_WARNING / ALARM / SERVICE / EMERGENCY | 2 / 10 / 50 / 150 | each escalation of `st.jkv_level` |
| SPAD | 500, run ends | T3's `RT_EV_SPAD` |
| VIGIL_BRAKE | 100 | vigilance emergency brake |
| EMERGENCY | 80 | driver's valve to emergency while moving |
| DOORS_WRONG_SIDE / NO_PLATFORM / NOT_STOP | 100 / 100 / 60 | released at the wrong side / away from a platform / at a platform where the train doesn't stop (a pass, a technical stop, a stop already left). T25: no longer "before stopping at the mark": at the next stop's platform a badly placed release is refused (`RT_DREF_PLACE`) and a placed one makes the stop (that case was a false positive: the core never releases while moving) |
| DOORS_EARLY | 20 + 1 per s | driver closed before the dwell ended |
| DEPART_EARLY | 0 within 5 s, then 5 + 2 per s beyond the 5 s (max 150) | moved off before the departure time (T13: 6 s early = 7, 20 s = 35, 1 min = 115) |
| MISSED_STOP | 300 | ran past the platform |
| RESTOP | 10 | moved again after stopping at the stop (not if > 25 m short) |

Grade from (bonus - penalties) / best: S >= 95 % and no penalties, A >= 85, B >= 70, C >= 50, D below, F when the
run ended (SPAD) or the terminus was missed. All weights: `RtScoreConfig` (`rt_score_defaults`).
**Early departure (T13):** leaving up to `depart_early_grace_s` (5 s) before the departure time is not penalised
(the play-test got -31 for leaving Pasila 1 s early); beyond it `pen[DEPART_EARLY]` (5) + `depart_early_per_s` (2) x
(seconds early - 5), at most `depart_early_max` (150). Seconds early = departure time - the clock second in which the
train moved off. The penalty text says "... 12 s before the departure time (5 s allowed)". Tests: 1 and 5 s free,
6 s = 7, 20 s = 35 (`test_aid.cpp`). (The exit signal clears 3 s before the departure time, so a train held by its
exit signal can't be penalised at all.)
`rt_report_card()` writes the card (header, result, per-stop table with comfort line, late/early timing points,
penalty log, totals, grade) without stdio; `rt_penalty_text()` gives one reason line, `rt_fmt_clock()` HH:MM:SS.

## 5. Autopilot (`rt_autopilot`)

Inputs: the cab state (`RtSimState`), signals/JKV via `rt_t3view.h`, route knowledge (the path's speed profile
for its class + TS9), the timetable (`RtService`), train knowledge (mass, TE/e-brake curves, brake forces from the
consist). Output: `RtControls` only.

- **Targets** (lowest wins, each with a feed-forward deceleration): cruise = limit over the train / train max - 3
  km/h (and the timetable cap); limit drops ahead (8 km) on a braking curve at `limit_decel` 0.30 m/s2, shifted by
  v x 3 s (build-up) and 40 m; the stop mark on a three-part profile 0.45 m/s2 above 45 km/h, 0.28 to 10 km/h,
  0.15 below (gentle, jolt-free stop on the e-brake/blending); next signal Seis: the same stop profile 30 m before
  it; Aja 35: 35 - 3 at the signal; JKV permitted - 2.5; JKV target (speed - 2.5 on the limit curve; 0 -> stop 30 m
  before; a Seis/opastin target whose signal the driver sees clear -> approach at 8 km/h until the JKV reads the
  balise; a zero target behind our stop mark is covered by the stop).
- **Control:** a = ff + 0.5 x (v_target - v) (clamped -0.9..0.5 m/s2), + an integrator on the acceleration error;
  force = m_eff a + resistance - gravity. Traction: lever = force / TE(v). Braking: the lever (e-brake + blending,
  fast) does the fine control; the train brake (air) is added in 0.1 bar steps when the need exceeds 85 % of the
  e-brake (air sized for the rest above 65 %), held with hysteresis, released in 0.1 bar steps when the lever has
  little to do and fully released below 50 km/h in a stop (the last part on the e-brake only). Lever rate 0.8/s
  (1.6/s when well above target), through neutral between traction and brake. A wheel-slide lamp (since T5 only on
  genuinely poor rail: the loco's automatic brake is cut out while the e-brake works, so e-brake + air no longer
  slide on dry rail and the old 0.85 lever cap with the air on is gone) eases the e-brake (lever limit) and turns the
  sander on; the air decisions use the eased e-brake capacity, the final part of a stop keeps the coaches' air on
  while the lever is eased or the rail is known to be poor, and about 1.5 s of slide (leaky count) lowers all
  planned decelerations by 10 % (min 50 %).
- **Stations:** stands with 0.7 bar on the train brake; releases the doors on the platform side; waits for the
  ready signal, the departure time and (if within 600 m) a clear exit signal; `depart_prep_s` 3 s before the
  departure (exit signal clear or out of sight) it releases the train brake and holds the train on the loco brake
  (`prep_loco_brake` 0.5), so it moves off within a second of the departure time (T5); acknowledges the vigilance lamp; re-closes
  a tripped main breaker.
- **Timetable (T16):** every 5 s a forward simulation over a 100 m grid from the front to the next stop (line speed
  over the train length - margin, braking curves for limit drops at `limit_decel` and the stop profile, 35 km/h at
  the signal before each diverging switch = the Aja 35 the interlocking will show, gradients, TE(v) and Davis + aero
  resistance) estimates the time to every timing point and the stop for three policies: (1) full speed - late at a
  point >= 2 km away: no cap; (2) **coasting from here** (power off, brakes released; down to 65 % of the cruise
  speed, then holding it): chosen when every point is at most 10 s late / 20 s early and the stop at most 5 / 15 s
  early -> coast; (3) else the **cruise cap**: the lowest cruise speed (>= 40 km/h) up to the next point >= 2 km away,
  full speed after, that makes every point (aim 5 s early). Above the cap it coasts (from cap + 1 km/h; brakes from
  cap + 4 km/h, e.g. downhill); a real restriction whose curve the train has reached overrides the cap; once the
  stop's profile is within 2 m/s of the speed the stop profile decides alone. Result: arrivals within -8..+3 s,
  energy 103-119 % of the reference, coasting 25-40 % on the IC runs.
- **Combined control (T16, Sm5):** the brake side is the controller: lever = -(needed force / full-service force);
  no brake valve, holding brake at stops (lever 0), EMU stop profile 0.72 / 0.60 / 0.28 m/s2, limit braking 0.65,
  acceleration up to 1.0 m/s2, cruise 1.5 km/h under the limit, lever 1.0/s (no doubling) and the braking
  feed-forward eased in over 1.5 s (comfort), a_cmd >= -(0.72 + 0.03).
- **Dual control (T22, Sm3):** the same as combined; the output goes to the two handles (brake demand on
  `brake_handle`, traction on `lever`, never both). The speed profile is `sim_path(sim)` every step (a tilting
  train's tilting limits; after a tilt failure the tilt-off ones). A Seis signal (or JKV zero target) just past the
  next stop mark: it stops at the mark (at least 5 m before the signal) instead of 30 m before the signal (S 9 at
  Pasila track 4: was 4.35 m short). Sm3 tunables: `dual_stop_decel_hi` 0.68 m/s2 (stop profile above 45 km/h; the
  clamp 0.71 keeps the 0.75 comfort limit), `dual_lever_rate` 0.7/s, and the integrator takes only steady errors
  (|a_cmd - a| <= 0.15 m/s2: no wind-up on the brake build-up after a traction -> stop-braking step; was 0.81 m/s2 in
  the last 200 m). Runs (`docs/runs/s*_report.txt`, 2026-11-28 bakes of T21): S 9 / S 115 HKI-LH, S 64 / S 72 LH-HKI
  complete within -14..+12 s, 93-94 % grade A, energy 109-119 %, coasting 22-26 %, comfort 40-50 per stop, no
  penalties or JKV interventions; `-apflat` reaches 217.5 km/h (220 - 2.5 JKV margin).

Tunables: `RtApConfig` (`rt_autopilot_defaults`), listed in `core/rt_autopilot.h` (T16: `time_slack_s` 5,
`stop_slack_s` 5, `coast_late_s` 10, `coast_early_s` 20, `coast_early_stop_s` 10, `coast_floor_frac` 0.65,
`cap_band_kmh` 4, the `emu_*` set, `ff_ramp_s` 1.5). `simcli -apflat` makes it ignore the timetable (scoring tests).

## 6. Results

**T16 (2026-11-28, Mac, dry rail, JKV realistic; T15's re-bake: 6 IC + 3 Sm5 services; details `docs/runs/README.md`):**
| Service | Score | Stops: arrival vs timetable | Energy (used / reference) | Flat out (`-apflat`) |
|---|---|---|---|---|
| IC 93 HKI-RI | 942/950 S | PSL +3.4, TKL +3.0, RI +1.1 s | 103 % | 747 B (RI 9.9 min early: 0 time points, 140 % energy) |
| IC 151 HKI-RI | 942/950 S | PSL +3.8, TKL +3.0, RI +1.1 s | 103 % | 727 B |
| IC 183 HKI-RI | 942/950 S | PSL -1.4, TKL +3.1, RI -0.1 s | 110 % | 764 B |
| IC 142 RI-HKI | 938/950 S | TKL -5.5, PSL -1.7, HKI +0.4 s | 111 % | 660 C |
| IC 80 RI-HKI | 932/950 S | TKL -2.9, PSL -2.0, HKI +0.4 s | 119 % | 659 C |
| IC 86 RI-HKI | 938/950 S | TKL -6.2, PSL -1.7, HKI +0.2 s | 109 % | 659 C |
| HL 9065 HKI-KE (Sm5 x2, 14 stops) | 3610/3700 S | -9.7..+16.8 s (KE -1.4) | 88 % | 3590 S (no slack) |
| HL 9128 KE-HKI (Sm5 x1) | 3330/3700 A | +10..+36 s mid-route (an Aja 35 departure from Kerava, tight sections), HKI +1.8 | 84 % | 3310 A |
| HL 9289 HKI-KE (Sm5 x2) | 3610/3700 S | as 9065 | 88 % | 3590 S |
No penalties in any run (realistic or helpful), all stops within 0.04 m (IC) / 0.02 m (Sm5); wet rail: same grades.

**Before T16** (T9 re-bake 2026-11-25, JKV realistic):

| Service | Run time | Stops: arrival vs timetable, stop error | Departures vs timetable | Timing points | Penalties | Score |
|---|---|---|---|---|---|---|
| IC 93 HKI 09:00 -> RI 09:50 (lead Sr2, 152 m) | 50:09 | PSL +3.4 s -0.03 m, TKL -6.7 s -0.03 m, RI +9.4 s -0.04 m | on the second | 25/26 (PLA -72 s) | 0 | 885/910 S |
| IC 183 HKI 20:00 -> RI 20:50 (lead Sr2, 205 m) | 50:10 | PSL -11.4 s -0.03 m, TKL -22.1 s -0.03 m, RI +10.5 s -0.03 m | on the second | 24/26 (TNA -76 s, PLA -92 s) | 0 | 870/910 S |
| IC 142 RI 12:06 -> HKI 12:59 (lead Edo, push-pull, 178 m) | 52:56 | TKL -13.3 s -0.04 m, PSL -7.2 s -0.04 m, HKI -3.3 s -0.03 m | on the second | 26/26 | 0 | 890/910 S |
T9: the virtual repeater balise groups after the stop marks remove the 35-45 s JKV creep after the platform stops
(BAKE_NOTES), so the northbound trains reach Tikkurila and pass Puistola earlier; the autopilot arrives up to 22 s
early at Tikkurila (10 time points less) - tuning the autopilot's early margin would get them back. With `-jkv
helpful` the results are the same (IC 183 TKL -27.2 s). After T5 (before T9): 895 / 885 / 890. T13 (JKV preview in
helpful, early-departure grace): identical runs and scores in both modes (only the helpful hashes changed).

No JKV warnings or interventions, no overspeed, no wheel-slide lamp, max deceleration 0.28 m/s2 in the last 200 m
(0.35 at Helsinki, the 20 km/h yard), standstill jolt <= 0.10 m/s2. **Departures are within 1 s of the timetable**
(T5; they were 6-7 s late: the exit signal cleared ~5 s after the departure time and the brake release took
~2 s): the ready signal comes 10 s early, the exit signal clears 3 s before the departure time, the autopilot
releases the train brake on the loco brake and powers up at the departure time. Puistola (PLA) is passed ~60 s
early on the northbound runs: its timetable time leaves 66 s for the last 2 km into Tikkurila including the 50 km/h
zone, which no train can do; arriving on time at Tikkurila wins (after T9 IC 93 passes it
72 s early). Without the timetable cap the trains arrive 8-9 minutes early at Riihimäki
(the timetable has slack, especially Hyvinkää -> Riihimäki).
Poor rail (`-rail wet|snow|leaves`, all three services): grade S, no penalties, every stop within 0.04 m (before
T5 leaves overshot IC 142 Tikkurila by 14 m, grade B). Cross-platform: VC6 `simcli.exe` in VM A prints the same
hashes (see `docs/runs/README.md`).

## 7. Notes for the front end (M2)
- Drive doors with `RtControls.doors` = `RtDoorCmd` (T19: one step per key press: `RT_DOORCMD_LEFT` / `RIGHT` /
  `CLOSE`, else `RT_DOORCMD_NONE`); show `st.doors`, `st.depart_ready` (the
  conductor's ready lamp/whistle on `RT_EV_SVC_DEPART_READY`), the closing chime on `RT_EV_SVC_DOORS_CLOSING`.
- Vigilance: lamp on `st.vigil_level >= 1`, buzzer at 2, a key that sets `RtControls.vigilance_ack` while held.
- Clock and delay: `st.clock_s`, `st.delay_s`; next stop name/distance from `svc.stop[st.next_stop_idx]` and
  `st.next_stop_dist_mm`; platform side `st.next_stop_side`.
- Penalty toasts: on `RT_EV_SCORE_PENALTY` read `rt_score_state(sim)->pen[arg]` and `rt_penalty_text()`; stop
  results on `RT_EV_SCORE_STOP` (`stop[arg]`); end screen = `rt_report_card()` (monospace text) or the structs.
- T13 driving aid: `sim_aid(sim, &aid)` each frame (read-only; docs/SIGNALS_JKV.md 7): "next 50 km/h in 2.4 km,
  brake in 300 m" and a BRAKE marker on `aid.brake_now`.
- Time skip: run the autopilot with more steps per frame; it is deterministic, so a replay of the controls works.
