# Rata: design (v0.1, 2026-11-25, 86box-ba)

Finnish train driver simulator for Windows 98 (VC6), on real Finnish railways built from open data.
Inputs: `STATUS.md` (user vision), `docs/research/DATA.md`, `RULES.md`, `ROLLING_STOCK.md`, `GENRE.md`.

## 1. Pillars

1. **Driving is the game.** Instruments, speed limits, signals, JKV and braking skill come first. Scenery is
   secondary: readable rather than pretty.
2. **Real lines from open data.** Fintraffic Infra-API (CC BY 4.0). Any line can be baked; Helsinki–Riihimäki is first.
3. **Portable sim core.** The simulation is a self-contained library with no platform code. The Win98 game is one
   front end; a Nintendo DS (or a modern PC) front end is another. The core must not hold the Win98 version back:
   the Win98 front end may use anything the PC can do.
4. **Short, scored services.** 10–30 minute runs, a timetable clock, Densha de Go-style stop scoring and a report
   card. Failures always say why (genre lesson: opaque failure is the top complaint).
5. **Small and polished.** One route, one or two trains for 1.0. Cut list in section 11.

## 2. Architecture

```
tools/ (Mac, Python 3 stdlib + Pillow)      core/ (portable C++ subset)          win98/ (VC6 front end)
  infra_fetch.py  -> cache/*.json             route   (graph, profiles, objects)   cab view: D3D6 (engine from dev/jet)
  routebake.py    -> data/routes/*.rrt   ---> train   (consist, physics, brakes)   2D panel: gauges, JKV panel
  stockbake.py    -> data/stock/*.txt         signal  (interlocking, aspects)      input map, DirectSound, menus
  svcbake.py      -> data/services/*.txt      jkv     (ATP supervision)            replay/bench modes
  plotroute.py    (PNG profiles to check)     vigil   (vigilance device)
                                              service (timetable, doors, scoring)  simcli (Mac clang + VC6):
                                              sim     (API: create/input/step/state)  headless runs, autopilot,
                                                                                      regression tests
```
- The front end talks to the core **only through `core/sim.h`**: `sim_create`, `sim_input` (abstract controls),
  `sim_step(dt)`, `sim_state()` (a read-only struct with every gauge value, lamp, JKV display, clock, upcoming
  lineside objects for drawing) and `sim_events()` (a queue: sounds to start, messages, penalties).
- The core never draws, plays sound, reads keys or the clock, or touches files directly: the host passes route,
  stock and service data in as memory blocks.
- **Same core compiles three ways:** VC6 in Win98 (the game), clang on the Mac (fast unit tests, `simcli`), later
  devkitARM for the DS. A Mac build that doesn't compile is a portability bug.

### 2.1 Core coding rules (portability)
- C-style C++ that VC6 and modern compilers both accept: no STL, exceptions, RTTI, templates beyond trivial, no
  `long long` (VC6), no `<stdint.h>` (own `rt_types.h` with `s32/u32/s16/u8`), no globals with constructors.
- Memory: the host gives the core one arena at creation; no `malloc` during `sim_step`.
- Numbers: **positions are `s32` millimetres** along a track edge (exact, no float drift over 100+ km, DS-friendly);
  speeds, forces, pressures are `float` (DS has no FPU, but one train at 60 Hz in soft-float is cheap; a later DS
  port can swap hot spots to fixed point). No `double`, and only `sqrtf`-level libm calls.
- **Deterministic:** fixed step `dt = 1/60 s`; same inputs give the same run on every platform (replays, tests).
  Time acceleration = more steps per frame (2x, 4x; skip mode = 16x with the autopilot holding speed, only between
  stations on green).
- Data files are little-endian binary (`.rrt`) or simple text (`.txt` key = value). DS and x86 are both little-endian.

## 3. Route data (`.rrt`, baked on the Mac)

Source: Infra-API 0.8, revision pinned in `data/routes/<name>.src.txt`, raw JSON cached in `tools/cache/`
(CC BY allows it; licence + attribution in the credits and README).

- **Graph:** nodes = switches and track ends; edges = track pieces (Infra `raiteet` split at switches, joined by
  `vaihde.raideyhteydet`). Each edge holds a polyline (EPSG:3067 metres, kept as-is: flat projection, no
  reprojection) and its length in mm, measured from the polyline (ratakm is only a label: km aren't 1000 m).
- **Per-edge profiles,** keyed by distance along the edge:
  - speed limits per class: `moo` (EMU), `vet` (loco-hauled passenger), freight axle-load classes (stored for later);
  - gradient (permille, from `kaltevuudenmuutospisteet`) and height (from `korkeuspisteet`);
  - curvature radius (computed from the polyline, smoothed) for curve resistance and camera/scenery;
  - electrification and neutral sections (if the element types are found; else none for v1);
  - tunnels, bridges, level crossings, km posts.
- **Objects:** signals (Infra `opastin`: type main/distant/combined/block/shunting, direction, side, name), balise
  groups (Infra `baliisi`, paired into groups), platforms (track, extent, length, station), stations (`lyhenne`,
  name). OSM is used **only as a lookup** (signal aspect sets via `ref` = Infra `nimi`), never shipped, to stay clear
  of ODbL share-alike; missing aspect sets get rule-based defaults by signal type.
- **Generated lineside signs:** speed signs (T-101) and advance signs (T-102, 600–2000 m ahead, T-109 distance plate)
  from speed-limit changes, using the RATO 17 rules (only 10–70 km/h get T-101 signs; higher limits are JKV-only);
  platform advance boards (T-166), stop marks (T-271 P, T-272 length, T-273–275 formation) at platform ends by
  direction, station limit signs T-164/T-165.
- **Services pick a path** through the graph (sequence of edges with switch positions), resolved by the baker from
  the timetable's platform tracks (`commercialTrack`) and the shortest sensible route; stored in the service file.
  The interlocking sets that path at run time (section 5).
- Size target: Helsinki–Riihimäki < 1 MB binary.

`plotroute.py` draws each baked route as PNG strips (speed limits per class, gradient, signals, platforms, km) so a
human can check the bake against real-world knowledge before driving it.

## 4. Train physics (`core/train`)

Stock definitions are text files (`data/stock/sr2.txt`, `ed.txt`, `sm5.txt`...): mass, length, axles, max speed,
TE curve (start TE, power, knee), electric brake curve, air brake (type R/P/G, max decel, build-up/release times),
Davis A/B per tonne, CdA, rotating-mass factor, brake weight %, double-deck flag (TS9), fixed-unit JKV flag.
Starting values: `ROLLING_STOCK.md` E1–E3 and F, marked as estimates and tuned by feel.

- **Consist** = ordered list of vehicles; the train occupies `[rear, front]` along its path. Gradient and curve
  forces are summed **per vehicle** at that vehicle's position, so a long train over a crest feels right.
- Step: `F = TE(v, notch) [adhesion-capped] - F_edyn - F_air(t) - Davis(v) - Σ m_i g i_i - curve`, then
  `a = F / (m (1 + k_rot))`. Wheel slip/slide: simple model (TE beyond adhesion is lost, a slip lamp lights,
  sander adds 25 %). Rail condition: dry / wet / leaves (scenario setting).
- **Air brake model** drives real gauge needles: main reservoir (MR, compressor cycling 8–10 bar), brake pipe (BP
  5.0 bar, reduction by the driver's valve, propagation delay = length / 200 m/s), brake cylinder (BC, first-order lag
  per brake type), plus the independent loco brake. Emergency vents BP to 0.
- **Electric brake** blends first (combined controller negative range), fades out below ~8 km/h; air takes over.
- Traction power cut when the pantograph is down, the main breaker is open or the train is in a neutral section.

## 5. Signalling and interlocking (`core/signal`)

The data has signal positions and types, not aspects, so the core runs a **simplified interlocking**:
- Blocks are the track between consecutive main/block signals along the path. A signal shows **Seis** if its block
  is occupied, the route isn't set, or departure permission hasn't been given at a departure signal.
- Otherwise **Aja 35** if the set route takes a diverging switch, else **Aja**. Distant and combined signals
  show the next main signal's state (Odota seis / Odota aja 35 / Odota aja).
- **Other traffic, v1:** "ghost trains" (timetabled trains ahead of the player from the same timetable data) occupy
  blocks without being drawn in detail. This gives real cautious aspects and red signals without AI driving.
  The route is set ahead of the player a few blocks at a time, like a real dispatcher.
- Lights per aspect (from `RULES.md` A2–A4). Distant colours marked [?] in research; use the best guess and keep
  them in one table so they're easy to fix.

## 6. JKV (`core/jkv`)

Implements `RULES.md` B6 faithfully, behind a generic `supervision` interface (ETCS later):
- Information only at balise groups (point-based, including repeater points; after a stop JKV assumes red ahead
  until the next group). Lookahead from the groups: next target (speed, distance, cause).
- Curves from a per-train deceleration (JKV train data JL/SNJ/PIT/PAI/JP/KR%, the Jt brake-weight table) and the
  gradient: warning, alarm, service-brake start (= permitted speed), service, emergency.
- Display: speedometer red LED = permitted speed, yellow LED = target speed; panel yellow cause text
  (`opastin`, `seis`, `vaihde`, `nop.raj.`, `varattu`) and red target distance; beeps.
- Intervention: warning beep → alarm → JKV service brake (release when speed < warning limit) → emergency on the
  emergency curve or on passing Seis. Supervision speed 10/35 km/h near red. 80 km/h cap where unequipped.
- Train data entry screen at the start of a service (pre-filled for EMUs; the player can check it). Difficulty
  "Easy" fills it in automatically.

## 7. Driver's tasks (`core/service`, `core/vigil`)

- **Services** from real timetables (rail API, frozen at bake time): train number, stops, arrival/departure times,
  platform tracks, composition. The core keeps the clock (scenario start time, then sim time).
- **Station stop:** approach, stop at the right stop mark (T-272 by train length, T-273–275 by formation), doors
  release → open → dwell → close (conductor's ready signal) → departure permission (signal Aja/Aja 35 or a message)
  → depart. Doors only open at a standstill on the platform side.
- **Vigilance device (turvalaite):** lamp after N s without a control action (30–60 s, tunable), buzzer after 3 s,
  brake after 2 more s.
- **Pantograph and main breaker:** neutral-section signs if present in data.
- **Horn:** high/low tones; at level crossings and warning signs (scored lightly).
- **Scoring (report card):** per stop: distance from the mark (0 m bonus, ±5 m good), arrival vs timetable,
  smoothness (jerk at stop), and penalties: overspeed (by how much and how long), JKV interventions, SPAD (ends the
  run with an explanation), emergency brake use, doors, missed stop, passenger comfort (max deceleration). Every
  penalty is logged with km position and reason.

## 8. Win98 front end (`win98/`)

- **Engine:** copy of `dev/jet`'s engine (D3D6 renderer, DirectSound audio, input, config, files, log) into
  `dev/rata/engine/` (our own copy; never edit `dev/jet`). 640x480 or 800x600, 16-bit, 60 fps display-locked
  (CLAUDE.md §6).
- **Screen layout:** forward 3D view in the upper part, cab panel along the bottom (a pre-rendered bitmap with
  live needles, LED rings, lamps and the JKV panel). The panel layout is our own, after the real Sr2/Sm5 desks as
  far as photos allow; it doesn't need to copy a real cab exactly. Toggle a "panel only" big-gauges view.
- **3D world (secondary):** the track from the route polylines (rails, sleepers texture, ballast), catenary masts,
  signals with correct lights, signs (generated textures with the real numbers), platforms with station name boards,
  level crossings, simple tunnels and bridges, flat ground with tree/building billboards and a sky. Night/snow later.
- **Controls (keyboard first, rebindable):** combined traction/e-brake lever (A/Z style steps), train brake valve
  positions, loco brake, emergency, horn high/low, doors, pantograph, main breaker, JKV acknowledge, vigilance,
  time acceleration, view toggles. In-game key help.
- **Sound (sparing):** motor/converter whine by load, wheel and rail joints, brake hiss and compressor, horn, JKV
  beeps, vigilance buzzer, door chimes. Station announcements are cut.
- **Menus:** choose service → JKV data → drive → report card. Free-run (practice) mode.
- Modes for testing: `-bench N`, `-replay file`, `-autopilot` (the core's test driver), logs to text
  (debug from logs, screenshots only for visuals).

## 9. Testing

- `core/tests` + `simcli` on the Mac (clang, `make test`): physics sanity (0–100 times, stopping distances against
  `ROLLING_STOCK.md`), JKV curves, signal aspects, determinism (same replay → same hash), a full autopilot run of
  every service with a log and a report card.
- The same `simcli` built by VC6 in Win98 must give the same replay hash (proves the core portable).
- Front end: shots via `shot86.sh`, fps in `-bench` mode, under the VM A lock.

## 10. Milestones

| M | Content | Exit |
|---|---|---|
| M0 | Research + this design | user reviews the design |
| M1 | Route baker for Helsinki–Riihimäki (graph, path through stations, all profiles, objects, generated signs) + `plotroute` PNGs; core: physics, brakes, controls, speed limits, interlocking with ghost trains, JKV, vigilance, service stops + scoring; `simcli` with autopilot; Mac tests + VC6 build of `simcli` | autopilot drives a real service end to end with a clean report; numbers checked |
| M2 | Win98 front end: cab panel with all gauges, JKV panel, 3D track view with signals/signs/platforms, keyboard controls, basic sound, menu → service → report card | **first user play-test** |
| M3 | Polish from play-test: feel tuning, sounds, more services (both directions, other train), time acceleration, free-run, tutorial service, options, credits/attribution | user play-test |
| 1.0 | Release: installer (Setup98) + zip, README with data attribution | release |
| later | Freight (Dr16/Sr3 + wagons, P/G brakes), more lines (Riihimäki–Tampere, Kerava–Lahti...), night/snow, DS front end | |

## 11. Cut for 1.0 (genre scope traps)
Dispatcher and multiplayer modes, shunting, freight, cold-start procedures, route/scenario editors, AI trains drawn
and driven in detail, detailed scenery, many locos, station announcements, ETCS.

## 12. Open decisions
- ~~First train~~ **decided (user, 2026-11-25): Sr2 + Ed InterCity double-deck coaches** (real IC services
  Helsinki–Riihimäki, stops Pasila, Tikkurila, Riihimäki; Edo cab car / push-pull for the return run is a later variant).
  Sm5 commuter may follow after 1.0.
- Distant-signal light colours and JKV margins/beeps: best guesses, tunable in one table each.
- Pendolino tilt speeds aren't in the data (only matters if the Sm3 is added).
