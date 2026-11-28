# Rata: interlocking, ghost trains and JKV (T3, 2026-11-25)

Code: `core/rt_signal.h/.cpp` (interlocking, dispatcher, departure handshake, ghosts), `core/rt_jkv.h/.cpp` (JKV),
tests `core/tests/test_signal.cpp` (run by `rt_tests`), hooks in `core/rt_sim.cpp`. Research: `docs/research/RULES.md`
A and B; design: `docs/DESIGN.md` 5-6. Float rules: `core/rt_math.h` (all of T3 follows them; Mac = VC6 verified).

## 1. Interlocking (`rt_signal`)

**Block signals** = our facing `SIG_MAIN` / `SIG_COMBINED` / `SIG_BLOCK` objects (no `BACKSIDE` / `OTHER_TRACK`). Two
of ours at the same `s` count as one. Block k runs from signal k to signal k+1 (the last one to the path end). Each
block knows its first diverging switch (`SWITCH` with `DIVERGING`, speed = `aux`, 0 -> 35).

Every step (pre-train hook, after T4's service step), from the last signal backwards:
1. **Route set?** The dispatcher sets routes for signals up to `max(8 km, JKV horizon + 1 km)` ahead of our front
   (at most 16 km), and always the next 3 (T19; was 6 km). JKV horizon = `rt_jkv_horizon_mm()`: what the JKV can know
   in either mode now or at its next info point (known horizon; next info point + its information distance; the
   HELPFUL preview at max(v, line limit): braking distance + 60 s, >= 5 km); 0 on a path without balises. So a
   route-not-set Seis never appears where the JKV, the driving aid or the driver could see it; Seis inside the
   horizon is always real (a train in the block, or a stop's exit signal held for the departure).
2. **Occupied?** Any train (ours or a ghost, with its length) overlapping the block -> Seis.
3. **Departure hold:** the exit signal of a timetabled stop (first block signal after the stop mark of a C or T stop
   that has a departure time) shows Seis until it is the first signal ahead of us, `sim->depart_request` is set
   (T4: doors closed, dwell done), the block is free, the **5 s** dispatcher delay since then is over, and the
   clock is no more than **3 s** before the departure time (T5). A train ready in time (T4 gives the ready signal
   10 s before the departure; at the service start the train is ready and the delay counts as done) therefore has a
   proceed aspect 3 s before its departure time, so it can leave on time; moving off before the departure time is
   still scored as early (T4). A train ready later gets the signal 5 s after its ready signal. The clearance is
   latched (event `RT_EV_DEPARTURE_CLEARED`); passing the signal ends it.
4. **Dispatcher delay:** a route clears 5 s after it became possible (signals already set when the sim/service
   starts are set at once).
5. **Aspect:** Seis unless 1-4 allow; then Aja 35 if the block takes a diverging switch, else Aja; then limited to
   the signal's aspect bits (a signal without the Aja 35 lamp shows Aja; without Aja it shows Aja 35).
6. **Distant part** (combined and block signals with odota bits, and our `SIG_DISTANT`s): mirrors the next block
   signal (Odota seis / Odota aja 35 / Odota aja, limited to its bits; missing Odota aja 35 -> Odota aja). The last
   signal's distant part shows Odota seis (end of the route). A combined/block signal at Seis has a dark distant part.

`sim_signal_aspect(sim, obj)` works for every path object (RtAspectBits of the lit lights, 0 = dark):
| object | lit |
|---|---|
| our block signal | main part + distant part as above |
| our distant signal | mirror of the next block signal |
| parallel-track train signal (`OTHER_TRACK`) | Seis (distant: Odota seis); not interlocked |
| backside signal, shunting signal, stop board, route end, anything else | 0 |
`sim_signal_main()` gives the main aspect as `RtAspect` (Seis for everything else). `rt_signal_lamps(lit)` is THE
colour table: Seis red; Aja green; Aja 35 green + yellow; Odota seis yellow **[?]**; Odota aja 35 green + yellow
(diagonal) [S2]; Odota aja green [S2]. Change colours only there.

**SPAD:** when the front passes a block signal, the aspect it showed in the previous step is used. Seis without
permission -> `RT_EV_SPAD` (arg = object) and the JKV emergency; with permission (`sim_jkv_permit_seis`) ->
`RT_EV_SIG_PASSED_PERMITTED` and 50 km/h until a signal showing a proceed aspect is passed.

## 2. Ghost trains

From the `.svc` ghost records (up to 32). Times = scheduled (arrival/departure at each point; arr == dep for passes).
- **Schedule position:** at its points during [arr, dep] (dwell), linearly interpolated in time between points
  (fine time = `clock_s` x 60 + steps since the clock last changed, so ghosts move every step).
- **At the service start** a ghost already running is placed at its scheduled position if that is free; later
  ghosts **enter only at their first point**, and only when no train is within 400 m of their extent, the blocks
  under them are free, and those blocks' signals show Seis (never into a route set for us).
- **Movement:** the front follows the schedule but never closer than **400 m** behind the rear of any train ahead,
  never past a signal whose block is occupied (stops 20 m before it), and catches up at most at **160 km/h**
  (740 mm per step). No acceleration model.
- **Leaving:** after its last point's time, once its front reached the last point. Events `RT_EV_GHOST_ENTER/LEAVE`.
- Host: `sim_ghost_count`, `sim_ghost(sim, i, &front_mm, &len_mm)` (1 while on the path) for drawing a train.
- What a player meets (test driver, running ~10 min early, `T3FULL=1 [T3SVC=...] ./rt_tests`): IC 93 / IC 183 see
  only exit holds and clear signals (the commuter trains ahead are 15+ min away); IC 142 catches a commuter train
  between Järvenpää and Tikkurila and meets a row of Seis / Aja, odota seis aspects.

## 3. JKV (`rt_jkv`)

**Equipped** = the path has balise groups (synthetic test paths have none: JKV off, T2 tests unchanged).
`JKV_START` / `JKV_END` boards switch it (none on our paths); `sim_jkv_enable(sim, 0)` = unit off.

**Point-based information.** Info points = balise groups + a *virtual point* 10 m before every block signal that has
no balise group within 60 m before it in the data (most signals: the Infra data lists only 1 element per group and
only ~55 of 151 groups are near our signals). Passing an info point, the JKV learns
- the signal aspects from the next signal up to the first Seis, as far as *the next info point + the information
  distance* (1000 m if the line limit there is <= 40, 2400 m <= 160, else 3600 m; RULES B1), always at least the
  next signal;
- the speed profile and the path end within the same horizon.
After a **standstill** the JKV assumes the next block signal shows Seis until the next info point (RULES B4): after a
platform stop you creep until the antenna passes the exit signal's group (or a repeater point). Since T9 the baker
adds a virtual repeater group (`aux2` 1, GENERATED, `aux` = the next train signal) 20 m after each stop mark and the
service start where no info point follows within 40 m (BAKE_NOTES "Virtual JKV repeater balise groups"): the JKV
reads it like any group, so the creep after a stop is ~6 s instead of 35–45 s (Pasila, Tikkurila).

**Info mode (T9)**, set by the host: `sim_jkv_set_mode(sim, RT_JKV_MODE_REALISTIC | RT_JKV_MODE_HELPFUL)`,
`sim_jkv_mode(sim)`; `sim_create` starts REALISTIC; simcli `-jkv realistic|helpful`.
- REALISTIC: the point-based behaviour described here, unchanged (all earlier tests and hashes).
- HELPFUL: every step the JKV knows the *current* aspects of the block signals from the next one up to the first Seis
  within the information distance from the front (`max(known horizon, front + 1000/2400/3600 m)`, always at least
  the next signal), as if every change reached it at once (a continuous cab-signal system), and it never assumes Seis
  after a standstill. A signal that clears releases its target in the same step; `jkv_sig_known` is always 1 (known)
  while the JKV is on. Info points are still read (events), they add nothing. Everything else (curves, margins,
  speed targets, SPAD, permissions) is the same. Meant for new players (the front end's Options switch, T10).
  Implementation: `helpful_refresh()` in `rt_jkv.cpp` (integer only, no float-rule impact).
- **HELPFUL preview (T13):** the horizon is `max(information distance, v^2 / 2a + 60 s x v)` from the front (a = the
  JKV deceleration, v = current speed), at least **5 km**, at most 15 km (`preview_mm()`, float rules), and every target
  the JKV knows is **displayed at once**: yellow LED, cause text and distance of the most restrictive one (lowest
  permitted curve, also when that is still above the ceiling). The permitted curve, the margins and the supervision
  are unchanged: the red LED drops only at the real braking point. In HELPFUL the knowledge is continuous only: info
  points just raise `RT_EV_JKV_INFO` (they no longer extend the horizon). Measured (test, 155 km/h towards a 50 zone):
  target shown 5.0 km ahead (realistic: 2.1 km, i.e. only when the red LED starts to drop); IC 183 at 160 towards
  Tikkurila: 5.0 km (the play-test showed "NOP.RAJ. 50 in 2230 m" at the braking point = zero preview).
  REALISTIC is unchanged (point-based, RATO information distances; all realistic hashes the same).

**Targets** (only what the JKV knows):
| target | speed | position | cause text |
|---|---|---|---|
| known Seis (or assumed after a stop) | 0, supervision **10** km/h within 200 m of it, else **35** | the signal | `opastin`; `seis` within 200 m; `varattu` within 200 m when the block is occupied by a train [simplification] |
| known Aja 35 | switch speed (aux, default 35) | first diverging switch of the block (also after passing the signal) | `vaihde` |
| speed limit drop (train class, + TS9 for double-deck) | new limit | segment start | `vaihde` if a diverging switch is within -5..+100 m, else `nop.raj.` |
| path end | 0 (supervision as Seis) | `length_mm` | `opastin` / `seis` |

**Ceiling:** min(line limit over the train length PIT (class + TS9), SNJ, 50 after a permitted Seis pass, the Aja 35
switch zone (switch + 60 m, over the train length), 80 when off).

**Curves** from one deceleration: `a = brake weight % x 0.003 x type factor (R 1, P 0.85, G 0.55)`, clamped 0.2..0.7
m/s2 (IC Sr2 + 7 coaches: 149 % -> 0.446), minus g x the steepest downhill between front and target (max 25
permille; no credit uphill), floor 0.1. With `S(d) = sqrt(vt^2 + 2 a d)`:
1. display curve `S(d - v (3 + 8 s))` (the display control curve): REALISTIC picks the displayed target by it (lowest
   display curve) and shows it (yellow LED, cause, distance) once it is below the ceiling, i.e. **8 s of travel before
   the red LED starts to drop** (T16; measured: 155 km/h towards a 50: shown 2469 m before the limit, the permitted
   curve drops at 2127 m, lead 343 m = 8 s x v). HELPFUL shows every known target at once (T13 preview);
2. warning = permitted + 3 km/h (2 when permitted <= 40): `RT_EV_JKV_WARNING`, short beep;
3. alarm = permitted + 5 (4): `RT_EV_JKV_ALARM`, continuous beep;
4. **permitted** (service-brake start curve, red LED) = `S(d - 3 s x v)` floored by the supervision speed, min over
   the targets and the ceiling;
5. service intervention = permitted + 8 (5): `sim_set_demand(ATP, SERVICE)` (`RT_EV_JKV_INTERVENTION`), released when
   the speed is below the warning limit (`RT_EV_JKV_RELEASE`);
6. emergency = `S(d)` (no reaction shift) + 15 (10), or a SPAD: `sim_set_demand(ATP, EMERGENCY)`
   (`RT_EV_JKV_EMERGENCY`, arg 0 curve / 1 SPAD), held to standstill; released by `jkv_ack` (curve) or by the
   permission (`sim_jkv_permit_seis`, SPAD) -> `RT_EV_JKV_EMERG_RELEASE`.
Measured (test): permitted speed = the hand formula within 0.03 km/h; from 150 km/h towards a Seis the JKV warns,
alarms and brakes at permitted + 8, releases below permitted + 3, no emergency.

**Train data** (`RtJkvTrainData`, RULES B5), defaults from the consist: JL = worst brake type, SNJ = min(vehicle
vmax, the brake-weight table speed), PIT = length rounded up, PAI = mass, JP = brake weight (rounded down),
KR% = 0. `sim_jkv_get_train_data` / `sim_jkv_set_train_data` (the entry screen; recomputes the deceleration).
**Fixed units (T16, Sm5):** when every vehicle is a `fixed_unit` with `jkv_decel_ms2`, JL = `RT_JKV_JL_FIXED` (3),
PIT = the number of units (the ceiling uses PIT x unit length), PAI = JP = 0, SNJ = vmax (160), and the deceleration is
the unit's stored value (Sm5 0.8 m/s2 [E], clamped 0.2..1.2; gradient correction as before). `sim_jkv_decel(sim)`
returns the deceleration in use. The entry screen should show JL as the unit (e.g. "Sm5") and PIT as units.
**Tilting (T22, Sm3):** a tilting train (stock `tilting = 1`) defaults to KR% = 50: while its tilt works the JKV
supervises the tilting speed class (docs/PHYSICS.md 9: the path's EMU limits, raised by the RATO 2 rule where a
curve sets a conventional limit). KR% 0 (entered with `sim_jkv_set_train_data`) or a tilt failure
(`sim_set_tilt(sim, 0)`) switches the whole sim to the tilt-off limits at once (`RT_EV_TILT` arg 0): the ceiling
drops, so a train at the tilting speed gets a warning / intervention / emergency by the usual margins (test: 170 km/h
in a 175 / 140 curve -> emergency). The Sm3's stored deceleration is 0.75 m/s2 (full service ~0.92); SNJ 220.
Tilting speeds are not on lineside signs: the JKV display (and the aid) are the driver's source, as in reality.

### The tunable table (top of `core/rt_jkv.cpp`, struct `JkvTune T`)
| value | default | meaning |
|---|---|---|
| warn / alarm / service / emerg | 3 / 5 / 8 / 15 km/h | margins (emergency over the emergency curve) |
| low_kmh + low margins | 40; 2 / 4 / 5 / 10 | at low permitted speeds |
| t_perm_s, t_disp_s | 3 s, 8 s | reaction allowance of the permitted curve; display curve lead |
| sup_near / sup_far / sup_dist | 10 / 35 km/h, 200 m | supervision speed at Seis |
| seis50, off | 50, 80 km/h | after a permitted Seis pass; without JKV |
| decel_per_pct, min, max, R/P/G | 0.003, 0.2, 0.7, 1 / 0.85 / 0.55 | deceleration from the train data |
| grade_max, decel_floor | 25 permille, 0.1 m/s2 | gradient correction |
| info distances | 1000 / 2400 / 3600 m (<= 40 / <= 160 / above) | RULES B1 |
| virt_mm, link_mm | 10 m, 60 m | virtual info point; group-to-signal link |
| sw_zone, max_target | 60 m, 10 km | Aja 35 zone; target distance cap |
| beep_short | 30 steps | short beep |
| preview_s, preview min / max | 60 s, 5 km / 15 km | T13 HELPFUL horizon: braking distance + 60 s at the current speed |
Interlocking/ghost tunables (top of `core/rt_signal.cpp`): route window 8 km / JKV horizon + 1 km / max 16 km / 3
signals (T19; was 6 km), dispatcher delay 5 s,
departure pre-clear 3 s (`SIG_DEP_PRECLEAR_S`),
default switch speed 35, ghost headway 400 m, ghost stop 20 m before a signal, ghost catch-up 160 km/h.

## 4. Simplifications vs real JKV / interlocking, and [?]
- Margins, beeps and curve offsets are **[?/E]** (RULES B3, open question 2): tune by feel. The real unit has
  six curves with brake build-up times; here they are offsets of one parabola.
- No real balise telegrams, linking or balise-failure behaviour; virtual info points stand in for the many signal
  groups missing from the data.
- **Display curve (T13 finding, fixed in T16):** REALISTIC used to select the displayed target by its permitted curve,
  so the 8 s display lead `t_disp_s` never acted and the yellow LED appeared at the braking point. Since T16 the
  display curve selects it (`consider()`): the target appears 8 s before the braking point. The permitted, warning,
  intervention and emergency curves are unchanged; realistic hashes changed (the displayed cause is hashed).
- "Varattu" is shown for Seis caused by a ghost in the block (the real meaning is a route into an occupied track).
- Aja 35 restriction lasts over the switch zone (JKV switch speed), not "until the next signal" (the driver rule
  without JKV, RULES A2).
- The JKV supervises speed in both directions (rolling back towards a signal it believes at Seis can trigger it).
- No interlocking of the parallel tracks, no flank protection, no overlaps; ghosts don't brake realistically.
- 80 km/h outside JKV is shown as the permitted speed but not enforced (no unit = no enforcement).
- Distant signal colours **[?]** (RULES open question 1): `rt_signal_lamps`.
- Supervision speed 10/35 by distance follows the 2021 RATO 10 snippet **[S2]**.
- Stop boards / route-end boards: drawn only (0), none on our paths.

## 5. What the front end (M2) uses
- `sim_set_service(sim, &svc)` after `sim_create` (T3 + T4 init).
- Each frame: `st->sig_next_obj / sig_next_dist_mm / sig_next_aspect`; JKV panel `jkv_on`, `jkv_level`,
  `jkv_permitted_kmh` (red LED), `jkv_target_kmh` (yellow LED, only when `jkv_cause != NONE`),
  `jkv_target_dist_mm`, `jkv_cause` (text), `jkv_beep` (0 off / 1 short / 2 continuous).
- Draw signals: `sim_signal_aspect(sim, i)` -> `rt_signal_lamps()` for every visible signal object; ghosts with
  `sim_ghost()`.
- T8: `st->jkv_sig_known` (`RtJkvSigKnown`): 0 unknown = no info point read since the last standstill (the JKV assumes
  Seis) or the signal is beyond its horizon (also 0 when the JKV is off), 1 known = read and still the signal's
  current aspect (or no signal ahead), 2 stale = read, but the signal changed since (e.g. a Seis that cleared after
  the group was passed; the JKV keeps the old aspect until the next info point). The front end shows "odottaa
  baliisitietoa" when it is not 1 while the driver sees a proceed aspect.
- T8: `sim_can_request_seis_permit()` = THE permission rule: standstill (< 0.5 km/h) and the next block signal at Seis
  within `RT_PERMIT_NEAR_MM` (600 m) -> `RT_PERMIT_AT_SEIS`, or a SPAD emergency held -> `RT_PERMIT_AFTER_SPAD`; 0 when
  not (also while a permission is pending); `sim_seis_permit_why_not()` -> `RtPermitWhy` (moving / no Seis near /
  pending). Neither changes the sim (no hash change).
- Controls: `RtControls.jkv_ack` (release a curve emergency at standstill); traffic control permission
  `sim_jkv_permit_seis()`; train data entry `sim_jkv_get/set_train_data()`; `sim_jkv_enable()`.
- T9: `sim_jkv_set_mode(sim, RT_JKV_MODE_HELPFUL)` after `sim_create` / `sim_set_service` (any time; default
  REALISTIC). Changes the sim: replays must record the mode.
- Events 100-106 (signals) and 200-209 (JKV): `rt_signal.h`, `rt_jkv.h` (names in simcli `ev_name`).
- T13: `sim_aid(sim, &aid)` (section 7) for a driving-aid line / brake marker; in HELPFUL the JKV target appears up to
  5 km ahead (more `RT_EV_JKV_NEW_TARGET` short beeps than before: a far target can be replaced by a nearer, more
  restrictive one).

## 6. Tests and hashes
`rt_tests` (T3 part: 63 checks, + 21 T8 checks in the same file: traction-blocked event on a lever raise and its
1 s rate limit, the permit query in each case, `jkv_sig_known` unknown -> known at the group after a departure and
stale when a read Seis clears): aspects and capability bits, distant mirroring, ghost sequence (1 km signal:
Seis -> Aja, odota seis -> Aja, odota aja as a ghost runs away), ghost entry blocked / ghost behind stops before
our block, departure handshake (ready early: clears 3 s before the departure time; ready mid-dwell 20 s before:
the same; ready late: 5 s after `depart_request`; held without it), JKV curve vs hand
calculation, intervention + release, supervision 10 / 35, SPAD + permission, unequipped path, and a real-path
smoke run (IC 93 with its service, T4 doors, ghosts: 8 km, HKI and PSL departures, no SPAD/emergency).
Manual: `T3FULL=1 [T3SVC=ic142_20261124] ./rt_tests ../data/stock` drives a whole service and prints every
change of the next signal's aspect.
T9 (`t9_helpful`, 10 checks): default mode realistic; helpful: exit Seis known while standing, the exit clears ->
known at once, no target, permitted > 100; the departure from 500 m reaches > 40 km/h at 900 m with no permitted speed
below 40 after 700 m and never "unknown" while moving (realistic: creeps to the 990 m group); moving towards a Seis
that clears: realistic keeps the stale target, helpful drops it in the same step (permitted well above realistic).
Hashes (Mac = VC6 in VM A, after T9 2026-11-25 re-bake; after T5 in brackets): `sig_ic93.txt` on ic93 `75619d32`
(`ccbc3287`; `382b02dd` before T5); `route_short.txt` on ic142 `8db33ed4` (`aac329e5`; `453c794d`, `06e2a6e3` before
JKV); T4's `simcli -svc <id>.svc -autopilot -hash` ic93 / ic183 / ic142 `c4b4fe62` / `e7189610` / `69ffe694`
(`b7d3cfbf` / `6e52d118` / `1cd499d2`; changes whenever the path, the autopilot or the physics change); with `-jkv
helpful` **`af539f35` / `c837dc2b` / `05b9d786`** after T13 (the preview changes the displayed cause, which is hashed;
T9: `010f7d84` / `102863f3` / `ccc0025c`; driving and scores are identical); the full `rt_tests` output is identical
(280 checks incl. T4, T8, T9 and T13, T3 smoke hash `1655584b`, was `5a72b2c0`). The synthetic replays `07b443a6` /
`4fa8e18b` hash no signal state. T13 changed no realistic hash.
Autopilot results in both modes: `docs/runs/README.md` (all grade S; helpful = realistic within a few seconds now that
the repeaters remove the platform creep).
**T16 (2026-11-28):** realistic display lead (above) and T15's re-bake of all services: hashes in `docs/PHYSICS.md` 6
and `docs/runs/README.md`; `sig_ic93.txt` `75619d32` -> `b1af1b86`. Test (`test_t16.cpp`): the display lead is 8 s x v
within 25 m, no warning, the permitted curve still drops 2.13 km before the limit at 155 km/h.
**T19 (2026-11-28, `core/tests/test_t19.cpp`, 31 checks):** JKV Seis targets by cause on k9065 / ic93 in both modes and
with a 60 s late start (none from routes not set, none from occupancy, no long-distance ghosts on the commuter path),
the Sm5 aid (plan decel 0.85..0.90, 1.5 s + 3.5 s, brake point vs the autopilot), door commands and `at_stop`
(docs/SERVICE.md 2), `sim_signal_why`. The 8 km route window changed no hash (IC services identical); the K services'
hashes changed with their re-baked ghosts (docs/PHYSICS.md 6, docs/runs/README.md). Two T3 checks follow the window
(5 km: Aja, odota aja; 7 km: Aja, odota seis; 9 km: Seis at the start). 375 checks pass.
T13 (`core/tests/test_aid.cpp`, 29 checks): HELPFUL shows a 50 km/h limit 5.0 km ahead at 155 km/h (realistic 2.1 km),
the permitted speed is identical in both modes every step (160 at 2300 m, 157.2 at 2050 m), no warning; the aid (section
7); the early-departure grace (docs/SERVICE.md 4).

## 7. Driving aid (T13: `sim_aid`, `core/rt_aid.h/.cpp`)

A read-only query for the front end's driving-aid line / brake marker (never changes the sim: no hash change, tested).
```c
RtAid aid;                       /* rt_sim.h, RT_AID_VERSION 1 */
if (sim_aid(sim, &aid)) {        /* 1 = a relevant restriction ahead */
    aid.next_kmh;                /* its speed (0 = stop) */
    aid.next_dist_mm;            /* distance from the front */
    aid.brake_in_mm;             /* to the service-brake point (<= 0: now / late); = next_dist_mm when at or below next_kmh */
    aid.brake_now;               /* 1 = brake now */
    aid.cause;                   /* RT_AID_LIMIT 1 / RT_AID_SIGNAL 2 (Seis, Aja 35 switch, route end) / RT_AID_STOP 3 */
}
```
**What it knows** (what the driver sees or knows): limit drops for the train's class + TS9 (route knowledge, speed
boards); the next block signal's current aspect (Seis -> 0 at the signal; Aja 35 -> the switch speed at its first
diverging switch) and its distant part (Odota seis / Odota aja 35 = the aspect of the signal after it); further
signals only as far as the JKV knows them (up to the first Seis); an Aja 35 just passed whose switch is still ahead;
the next scheduled C/T stop mark while running towards it; the route end.
**Which one:** restrictions below `v_ref = max(v, line limit at the front for the class incl. TS9, capped at the
train's max)` within the horizon `max(5 km, need(v_ref -> 0) + 60 s x v_ref)` (<= 15 km); the one whose brake point
comes first at `v_ref` wins (ties: the lower speed). So a slow train still sees the next stop / limit.
**Brake point** at the current speed v: `need = (v^2 - vt^2) / 2a + v x (t_build + t_margin)`, `brake_in = distance -
need`. `a` = planning service deceleration from the train data: the full-service friction force of every vehicle
(`brake_kn x (bc_service - contact) / (bc_max - contact)`) over the effective mass (load, rotating mass) x 0.85,
clamped 0.2..0.95 (T19: was 0.8; IC 183 `sr2 ed ed ed eds erd ced edo` 472 t: **0.496 m/s2**; `ic_sr2_7ed`: 0.50;
**Sm5 x2: 0.892**, EP full service 1.05), less the mean downhill of the braking zone (energy: g x height lost over the
zone; no uphill credit; floor 0.1); the e-brake is not counted. `t_build` 5 s (R; P 8, G 15), `t_margin` 10 s;
**T19: every vehicle EP-braked (Sm5): `t_build` 1.5 s, `t_margin` 3.5 s.** `brake_now` = above vt and `brake_in <= 0`,
or already decelerating (accel <= -0.1 m/s2) with `brake_in < v x t_hold` (t_hold = t_build; EP: t_build + t_margin
= 5 s) (no flicker while braking on the curve).
**Measured:** IC 183 at 159 km/h towards Tikkurila's 50: brake point **2441 m** before the limit (JKV permitted curve
starts ~2130 m before: the aid leaves ~300 m / 7 s for the brake to build up); synthetic level 50 zone: brake_now at
2294 m at 154 km/h, a full service from there reaches 50 before the zone with no JKV warning; hand formula within 1 m.
**T19 Sm5 measured (k9065, autopilot = a smooth driver: EMU braking ~0.6-0.72 m/s2):** at the 11 stop brakings from
> 80 km/h the aid's brake point is on average **+11 m** from where the autopilot starts braking (worst +168 m, where the
autopilot braked early for a JKV target); with the T13 values (0.80 cap, 5 s + 10 s) it was **-369 m on average, worst
-403 m** = "BRAKE" ~12 s too early (play-test 4: "the brake alarm is going usually way too early"). At 117.5 km/h the
brake point is 762 m before the stop (was 1155 m). IC values and all IC aid numbers are unchanged.
Tunables: `rt_aid_tune` in `core/rt_aid.cpp` (plan_frac 0.85, decel 0.2..0.95, floor 0.1, t_build 5/8/15 s, t_margin
10 s, EP 1.5 s / 3.5 s, horizon 60 s / 5..15 km, braking threshold -0.1 m/s2); `rt_aid_build_s()`, `rt_aid_margin_s()`. `simcli ... -aid` prints the aid whenever it changes
(with the JKV permitted / target for comparison).

## 8. Play-test 4 findings and fixes (T19, 2026-11-28)
"The JKV warns about red lights that I can see are green" (Sm5 K 9065 from Helsinki, HELPFUL; T40 log):
- **Route window vs JKV horizon: not the cause.** Measured with the autopilot (`test_t19.cpp`, every step: is the
  JKV's first known Seis a route not set / dispatcher delay?): 0 steps on k9065 and ic93 in both modes, also with a
  60 s late start. The 6 km window already covered the 5 km HELPFUL preview. Still made structural (section 1: the
  dispatcher now sets routes beyond `rt_jkv_horizon_mm() + 1 km`, >= 8 km); no service hash changed by it.
- **Cause 1: the next stop's exit signal held for the departure.** From Helsinki the HELPFUL JKV showed "OPASTIN 0 in
  3096 m" = Pasila's exit signal (Seis until the train stands at Pasila and is ready), and after each stop the next
  stop's exit signal: on a commuter route that is a Seis target all the time while every visible signal is green.
  It is real in the sim (the train stops before it); the front end can tell it apart with **`sim_signal_why(sim, obj)`
  = `RT_SW_DEPARTURE`** (T19, read-only; obj = the JKV target's signal, e.g. `st.sig_next_obj` when the target is at
  the next signal) and word it ("exit signal: waits for the departure") instead of "signal ahead shows STOP (maybe a
  train ahead)".
- **Cause 2: a phantom ghost train on the city track (data).** The 94 -> 77 km/h drop with warnings and an
  intervention at 4.0-4.2 km was the next signal (4526 m) at Seis because R 9635 (a regional train, which really runs
  on the long-distance tracks beside the city tracks) was a ghost on our K path from Louhenpuisto (4.04 km) to
  Puistola: the player stood at Pasila ~1 min late, the R train entered at Louhenpuisto at 07:15:56 just in front (the
  held exit signal = no route set for us there), occupied the blocks ahead and cleared them one by one. The baker kept
  long-distance / R / Z ghosts without a track match on every path (right for IC paths). Fix (`tools/rb_objects.py`
  `ghost_trains`, BAKE_NOTES): for a commuter service on the city tracks (line not R/D/T/Z/M/Y) a ghost needs a
  positive track match. K 9065 / 9128 / 9289: 21 / 20 / 21 ghosts -> 12 / 11 / 12 (only K trains); the `.rrp` files
  and all IC services are byte-identical. Measured (test, old data, 60 s late start): 2 VARATTU targets from the R
  ghost and 299 steps of a dispatcher-delay Seis behind it (nearest 575 m); new data: 0 / 0.
- Counts now (`rt_tests` T19, helpful): k9065 13 Seis targets, all exit-signal holds; ic93 3, all exit holds; none from
  routes not set or occupancy, 0 JKV warnings / interventions.
