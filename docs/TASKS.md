# Rata: tasks

Owner: 86box-ba. Status marks: [ ] todo, [~] in progress, [x] done (with date and a one-line result).

## M1: route baker + headless sim core

Goal: an autopilot drives a real Sr2 + Ed InterCity service Helsinki → Riihimäki end to end in `simcli`
(Mac and VC6), obeying limits, signals and JKV, stopping at the marks, with a clean report card.

### Wave 1 (parallel)

**[x] T1 Route baker (tools/, core/rt_pathload.*)** - done 2026-11-25: IC 93 / IC 183 HKI->RI and IC 142 RI->HKI (2026-11-24) baked to `data/services/` (71.5-71.7 km, ~700 objects, 10-14 ghosts each), loaders + Mac test pass, plots in `docs/plots/`; formats `docs/FORMAT.md`, rules/assumptions/gaps `docs/BAKE_NOTES.md`. Open: consist files `ic_sr2_5ed`/`ic_sr2_6ed`, VC6 compile of rt_pathload/rt_svc not yet tried (VM not used).
- `tools/infra_fetch.py`: fetch and cache Infra-API 0.8 layers for a bbox (pinned revision, gzip,
  `Digitraffic-User` header, lowercase `epsg:3067`, bbox tiles), and rail-API timetables/compositions for chosen
  trains/dates; cache under `tools/cache/` with a `SOURCES.txt` (URLs, revision, date).
- `tools/routebake.py`: build the track graph (tracks split at switches, `raideyhteydet`), resolve a service path
  from the timetable's station platform tracks, flatten into an `RtPath` (`core/rt_path.h`), write
  `data/services/<id>.rrp` (binary, little-endian, versioned header). Profiles: speed per class, gradient + height,
  curvature from the polyline (smoothed), objects (signals with aspect sets from rule defaults + OSM lookup,
  balise groups, platforms, stations, switches with diverging flag, level crossings, tunnels, bridges, km posts,
  electrification items if found) and generated signs (T-101/T-102/T-109 per RATO 17 rules, T-164/165, T-166,
  T-271/T-272 stop marks). Geometry points for drawing.
- `.svc` service text file: train number, date of the source timetable, consist name, start s and time, stops
  (station, s of the stop mark for our train length, platform side, arrival/departure times, commercial or
  technical stop), end s, and **ghost trains** (other trains running the same direction on this path in a window
  before/after: their passing times at stations, so the interlocking can move them along the path).
- Services to bake: two real IC trains Helsinki → Riihimäki (Sr2/Sr3 + double-deck coaches, from compositions)
  and one Riihimäki → Helsinki. Prefer trains whose composition says Sr2.
- `core/rt_pathload.h/.cpp`: `rt_path_load(const void *data, u32 size, RtArena *a, RtPath *out)` with
  version/size checks, and `rt_svc_load` (parse `.svc` text into a struct defined in `core/rt_svc.h`, owned by T1).
- `tools/plotroute.py`: PNG strips per service (speed limits for LOCO and EMU, gradient/height, signals,
  stations/platforms, km) into `docs/plots/`.
- `docs/FORMAT.md`: `.rrp` and `.svc` formats.
- Done when: path is continuous from the Helsinki platform to the Riihimäki platform; total length and station
  positions are plausible (about 69–72 km); limits per class look right on the plots; a tiny Mac test loads the
  file through `rt_path_load` and prints a summary.

**[x] T2 Train physics + sim skeleton + simcli (core/, simcli/, data/stock/)** - done 2026-11-25: 84/84 tests,
  0-100 64.5 s, emergency 200->0 1788 m, full service 0.64 m/s2; VC6 builds clean and prints the same replay hashes
  as the Mac (needed one float op per statement: 86Box's x87 ignores precision control). Numbers + hooks:
  `docs/PHYSICS.md`.
- `core/rt_arena.cpp` (`rt_alloc`), `core/rt_path.cpp` (the query functions declared in `rt_path.h`).
- `core/rt_stock.h/.cpp`: parse vehicle and consist text files (`data/stock/sr2.txt`, `ed.txt`, `edfs.txt`,
  consist `ic_sr2_7ed.txt` etc.); values from `ROLLING_STOCK.md` with estimate tags as comments.
- `core/rt_train.h/.cpp`: consist on the path, per-vehicle gradient/curve forces, TE(v) with adhesion and slip,
  electric brake with blending, Davis resistance, air brake model with MR/BP/BC pressures (driver's brake valve:
  release, running, lap, graduated service, emergency; independent loco brake), pantograph/main breaker/line
  power, sander, rail condition.
- `core/rt_controls.h`: abstract control inputs (the front end and the autopilot both drive these).
- `core/rt_sim.h/.cpp`: the API from DESIGN §2 (`sim_create`, `sim_input`, `sim_step`, `sim_state`, `sim_events`)
  with the train only for now, structured so signal/JKV/service modules plug in (wave 2).
- `simcli/`: run a path (synthetic test paths built in `core/tests/`, later real `.rrp`) + consist + input script
  (timed control changes), write a CSV log; `Makefile.mac` (clang) and NMAKE `Makefile` (VC6).
- Tests (Mac): 0–100 and 0–160 km/h times, max speed on level, climbing a 10 permille grade, service and emergency
  stopping distances from 160 and 200 km/h compared with `ROLLING_STOCK.md`, brake build-up timing, determinism
  (replay hash). Report the numbers in `docs/PHYSICS.md`.
- Done when: Mac tests pass, numbers are plausible and documented; VC6 builds `simcli.exe` with no warnings and
  it prints the same replay hash as the Mac build (if VM A is free; else report).

### Wave 2 (parallel; T3 and T4 share the mini-contract below)

**Wave-2 mini-contract** (both agents code against this; T3 owns the signal/JKV side, T4 the service side):
- `RtSimState` gets a signalling block, added by **T3**:
  `s32 sig_next_obj` (path object index of the next facing main/combined/block signal ahead of the front, -1 none),
  `s32 sig_next_dist_mm`, `u8 sig_next_aspect` (RtAspect in `core/rt_signal.h`: SEIS / AJA35 / AJA),
  `u8 jkv_on`, `u8 jkv_level` (RtJkvLevel: normal / warning / alarm / service / emergency),
  `float jkv_permitted_kmh`, `float jkv_target_kmh`, `s32 jkv_target_dist_mm`, `u8 jkv_cause` (RtJkvCause:
  none / opastin / seis / vaihde / nopraj / varattu), `u8 jkv_beep`.
  Plus `int sim_signal_aspect(const RtSim*, u32 obj_index)` returning the lit aspect of ANY signal object (the front
  end draws every visible signal with it; distant/combined include the "odota" part).
- `RtSimState` gets a service block, added by **T4**: `u8 at_platform`, `u8 doors` (closed / released / open),
  `u8 depart_ready` (doors closed and dwell done), `s32 next_stop_idx`, `s32 next_stop_dist_mm`, `float delay_s`
  (+ = late), `u32 clock_s` (local time of day), `u8 vigil_level`, score fields.
- **Departure handshake:** T4 sets `sim->depart_request = 1` (field in `RtSim`, added by T4 in `rt_sim_int.h`)
  when the train is ready to leave a stop. T3's interlocking clears the departure (exit) signal only when
  `depart_request` is set, the clock is at or past the departure time, and the blocks ahead are free.
- **Clock:** T4 owns the service clock (`sim->clock_s`, from the `.svc` start time); T3 reads it for ghost-train
  positions.
- `rt_sim.cpp` hooks: T3 adds `rt_signal_step`/`rt_jkv_step` calls at the pre-train hook; T4 adds
  `rt_service_step`/`rt_vigil_step` (pre-train) and `rt_score_step` (post-train). Touch only your own lines;
  keep the order: service, signal, jkv, vigil, train, score.

**[x] T3 Interlocking + ghost trains + JKV** (`core/rt_signal.*`, `core/rt_jkv.*`, `core/tests/test_signal.cpp`) -
  done 2026-11-25: blocks/dispatcher/departure handshake/ghosts + point-based JKV with six curves, SPAD, permission;
  60 T3 checks pass (all 211 rt_tests), Mac = VC6 identical (`sig_ic93` hash `382b02dd`); baker emits STOP_BOARD /
  ROUTE_END / GROUP_ISOLATOR, services re-baked. Model + tunables: `docs/SIGNALS_JKV.md`.
- Blocks between facing main/block/combined signals; route set ahead a few blocks; aspects Seis/Aja 35 (diverging
  switch in the block's route, per RULES A2, speed from switch aux when known)/Aja; distant + combined "odota" parts;
  ghost trains from `.svc` moved by their timetable (with a little dwell) occupy blocks; departure handshake.
- JKV per RULES B and DESIGN §6: point-based info at balise groups (assume Seis after a stop until the next group),
  targets from signals, speed limits (per the train's class incl. TS9), switches (Aja 35), end of path; six curves
  from train data (JKV entry fields JL/SNJ/PIT/PAI/JP/KR%, filled from the consist by default, settable by the host);
  warning / alarm / service intervention with release / emergency; supervision speed 10/35 near red; SPAD =
  emergency + event; events with codes 100+ (signals) and 200+ (JKV). All margins in one tunable table.
- Baker: emit the new `RT_OBJ_STOP_BOARD` / `RT_OBJ_ROUTE_END` / `RT_OBJ_GROUP_ISOLATOR` types (`tools/rb_objects.py`)
  and re-bake the three services.
- Tests: aspect sequences with/without ghosts, JKV curves vs hand calculations, intervention behaviour, SPAD.

**[x] T4 Service, doors, vigilance, scoring, autopilot** (`core/rt_service.*`, `core/rt_vigil.*`, `core/rt_score.*`,
`core/rt_autopilot.*`, `data/stock/` additions, simcli integration) - done 2026-11-25: autopilot drives all three
  services end to end with grade S, 0 penalties, every stop within 4 cm of the mark and within 14 s of the timetable;
  67 T4 tests; VC6 simcli gives the same hashes and report cards. Model, tables, results: `docs/SERVICE.md`, `docs/runs/`.
- Consist from the `.svc` composition (stock files for Eds, ERd, CEd, Edo, push-pull with `lead Edo`); train placed
  at the `.svc` start s; service clock; stops with stop marks, doors (release/open/close only at standstill within
  the platform, correct side), dwell, depart request; passing points used for the delay readout.
- Vigilance device per DESIGN §7 (tunable times), reset by any control action.
- Scoring per DESIGN §7 with a text report card (`simcli -report`), each penalty with time, km and reason.
- Autopilot (`rt_autopilot`): a driver that uses only what a real driver sees (sim state: limits, signs, the next
  signal aspect, JKV display, stops) to drive a service to the timetable with smooth braking to the stop marks. Used
  by tests, `-autopilot` modes and time-skip later.
- Runs: the three real services end to end on the Mac (report cards in `docs/runs/`), and VC6 `simcli` on VM A with
  matching hashes (only when the VM A lock is free).

## M2: Win98 front end (first user play-test)

Goal: the user drives IC 93 / IC 183 / IC 142 on VM A from the Sr2 (or Edo) cab: 3D track view above, cab panel
below, keyboard controls, JKV, signals, stops, report card. Fullscreen 800x600x16 (D3D6, `-window` for windowed),
display-locked 60 fps where possible, never under 30 on VM A. Art and code are separate agents (user preference).

**Art contract (A1 produces, T6 consumes):** `art/` holds the Python generators (deterministic, Pillow) and the
output BMPs (24-bit, RGB(255,0,255) key, no anti-aliasing against the key; textures power-of-two, max 256x256
for the Voodoo3), and `win98/art_rects.h` (generated) with named rectangles per sheet. Sheets:
`panel.bmp` (800x200 cab desk background; holes/positions for instruments listed in the header as centres and
radii), `gauges.bmp` (speedometer 0-260 km/h face, pressure gauge faces MR/BP 0-10 bar and BC 0-6 bar, force
indicator -300..+300 kN, line voltage 0-30 kV, needles as separate sprites, LED dots red/yellow for the speedo
ring, lamps on/off), `jkv.bmp` (JKV panel face + red dot-matrix font + red 7-segment digits), `font.bmp`
(UI font, Finnish letters ä ö å), `signs.bmp` (T-101/T-102 blank faces + digit glyphs, T-164/165, T-166 board
blank, stop marks P and 1-4, km post, warning sign), `signals.bmp` (signal head front/back, lamp glow sprites
per colour, mast), `world.bmp` (ballast+sleepers, rail side, platform edge/surface, catenary mast, wire, grass,
tree billboards, building billboards, tunnel mouth, bridge girder, sky gradient). The panel layout follows
`docs/research/CAB.md` (driver right, big speedometer, JKV unit, gauges), stylised and readable at 800x600.

- [x] **T5 M1 fixes** (core): loco wheel-slide lamp with electric + air brake (cut the loco's own automatic air
  brake while the electric brake is active, as real locos do); exit signal clears so departure can be exactly on
  time when the train was ready early (dispatcher clears at departure time, not +5 s); `.svc` `lead` stored by
  `rt_svc` (remove T4's helper); Ed length 26.4 m per composition data. Re-run tests/runs; update hashes + docs.
  - done 2026-11-25: loco air cut-out + blending/WSP fixes (no slide lamp on dry, lit on leaves), exit clears 3 s
    before dep (ready 10 s early, autopilot pre-releases on the loco brake): departures +0.1..0.8 s; `RtService.lead`;
    Ed/Edfs 26.4 m; 220 tests pass, runs S 895/885/890 (poor rail all S), hashes Mac = VC6 (`b7d3cfbf` ic93).
- [x] **A1 Art** (`art/`, `win98/art_rects.h`): per the contract above. Preview PNGs in `art/preview/` (also a
  mock-up of the whole 800x600 screen: 3D view + panel) for the main session and the user to check. - done
  2026-11-25: 7 sheets in `data/art/` (+ world textures as `data/tex/w_*.bmp`), generated header, `art/preview/mockup.png`;
  rebuild `/usr/bin/python3 -I art/build_all.py` (deterministic); conventions, panel map, guesses: `art/ART_NOTES.md`.
- [x] **T6 Front end** - done 2026-11-25: `rata.exe` (root `Makefile`, VC6 /W3 clean) with menu -> JKV data -> drive ->
  pause / report card, A1's art (panel, gauges, JKV, signals, signs, world) + fallbacks, 3D view (track, catenary, live
  signals, signs with real numbers/names, platforms, crossings, bridges, tunnel, ghosts, scatter, sky/fog), keyboard
  controls (`rata.ini`), autopilot / x1-x4, sound hook for T7; VM A 57-60 fps (min 1 s 53). Docs: `docs/FRONTEND.md`,
  `docs/ENGINE_COPY.md`, shots `docs/shots_t6/`. Needs the user's hands for keyboard play-testing.
  **T6 Front end** (`engine/` copied from `dev/jet/engine` per `dev/jet/docs/ENGINE_COPY.md`, `win98/`,
  root `Makefile` target `rata.exe`): main loop (sim stepped at 60 Hz fixed, render display-locked), service
  select menu (3 services + free-run), JKV train data screen (pre-filled, confirm), drive screen, pause, report
  card screen. 3D view from the driver's eye: track built from `rt_path_geo` (ballast/sleeper strip, rails),
  parallel tracks hinted, catenary masts + wire, signals with live lamps (`sim_signal_aspect`, `rt_signal_lamps`),
  signs (generated textures with real numbers/names), platforms + station name boards, level crossings, tunnels,
  bridges, ghost trains as simple boxes when near, flat ground + trees + sky, fog/draw distance tuned for fps.
  Cab panel: all instruments live from `sim_state` (speedometer with JKV LED ring red = permitted, yellow = target,
  digital speed; MR/BP/BC gauges; force; line voltage; lamps: slip/slide, main breaker, pantograph, doors,
  vigilance; JKV panel cause text + distance + level; clock, delay, next stop + distance; brake valve and lever
  positions). Keyboard controls (rebindable via `rata.ini`), key help overlay (F1), messages/penalty pop-ups,
  time acceleration 1x/2x/4x and autopilot toggle (for testing and skipping). Placeholder art until A1 delivers.
  Modes: `-bench N`, `-autopilot`, `-svc id`, log to `rata.log`. Test on VM A only under the VM A lock.
- [x] **T7 Sound** (after T6 skeleton): generated WAVs (Python): Sr2 traction/converter whine by load, rolling
  noise + rail joints by speed, brake release/apply hiss, compressor, horn high/low, JKV beeps, vigilance buzzer,
  door chime, signal/switch clacks; waveOut/DirectSound mixing via the engine's audio module in a worker thread.
  - done 2026-11-25: 30 generated WAVs (`snd/gen_sounds.py` -> `data/snd/`, 0.87 MB) mixed by `win98/snd.cpp` on
    e_audio voices (no thread needed: au_update per frame, all 32 voices bound at boot); 20 state-driven loops +
    event one-shots + per-axle rail joints from the path; `rata.ini [sound]`; VM A 59.7-59.9 fps, sound 0.15-0.18 ms
    per frame; Mac previews `snd/preview/*.wav` + spectrograms. Docs: `docs/SOUND.md`.
- [x] **T8 Core API polish + play-test package** (core/, win98/game.cpp controls.cpp panel.cpp, `play.bat`,
  `playtest/m2/`) - done 2026-11-25: `RT_EV_TRACTION_BLOCKED` also on a lever raise against a block (1 per s; the
  front end's own hint removed), `sim_can_request_seis_permit()` + `sim_seis_permit_why_not()` (the L key uses them,
  refusals say why), `RtSimState.jkv_sig_known` (unknown / known / stale; JKV unit `ODOTTAA BALIISI` + one pop-up);
  21 new checks (241 pass), Mac = VC6 output identical, no hash changed. Root `Makefile` default `all` = rata.exe +
  simcli/rt_tests (clean VC6 build /W3 clean); `play.bat` (fullscreen, switches pass through) tested on VM A;
  guide `playtest/m2/PLAYTEST_M2.md` (+ 2 screenshots).
- [x] M2 play-test package `playtest/m2/` with `PLAYTEST_M2.md` (how to start, keys, what to look for) - in T8.

## M2.1: fixes from the user's first play-test (2026-11-25)

User feedback: sounds OK. Resolution must be selectable (T40 runs 1400x1050). Track is jumpy sideways (geometry:
median 31 m between points, gaps up to 446 m, kinks up to 24 deg). Controls: A/Z power, K/M brake valve, Q/E doors
open left/right, W close, Space also vigilance. Help page in the main menu explaining everything for a non-train-nerd
(balise, JKV texts, signals...). "I was stopped for no reason" = vigilance brake while at time x4 (the 5 s warning
lasted 1.25 real seconds). Config menu later. Better 3D models for stronger PCs (separate model agent, quality levels).

**Key map (decided):** A/Z traction lever, X lever to 0; K/M brake valve less/more, 1/2/3 release/running/lap,
Backspace emergency; G/B loco brake; Q open doors left, E open right, W close; Space and V vigilance; H horn high,
N horn low; J JKV acknowledge; P pantograph, O main breaker; F/R reverser; S sander; L permission to pass Seis;
T time x1/x2/x4, F9 autopilot, Esc pause, F1 help, F11 fps, F12 screenshot.

**Art scale contract:** `data/art/x2/` holds the same sheets drawn at exactly 2x (panel 1600x400 etc.); every
`art_rects.h` value times 2 addresses the x2 sheet. Front end uses x2 when the screen is >= 1200 px wide.
**Model contract:** meshes in `data/mesh/` in the engine's mesh format (assetkit), each as `<name>_lo` (VM budget)
and `<name>_hi` (T40/strong PCs); list, sizes, origins and budgets in `art/MODELS.md`. `rata.ini [video] quality =
low|high` picks the set (default low).

- [x] **T9 Track geometry + repeater balises** (tools/, re-bake): smooth centreline (outlier/kink rejection, fit,
  resample ~5 m, smooth heights), curvature from the smoothed line; virtual JKV repeater balise group shortly after
  each stop mark so a train leaving a platform learns the next aspect soon (RULES B4). Re-bake, update tests/hashes.
  - done 2026-11-25: smoothing spline (160 m cut-off, Huber + 1.5 m tolerance passes) every 5 m: heading change per
  5 m max 8.7 -> 0.5 deg, p99 1.3 -> 0.32, <= 1.14 m from the source, min R 500-600 m; vertical curves (R 15 km) in
  GRAD, GEOP z = GRAD height; `rt_path_geo` Hermite + derivative heading; 19/19/8 repeater groups 20 m after the stop
  marks (Pasila/Tikkurila creep 35-45 s -> ~5 s). Extra (main session): JKV info mode `sim_jkv_set_mode`
  REALISTIC (default) / HELPFUL (continuous aspects, no assumed Seis), simcli `-jkv`, 10 tests. 251 tests pass, all
  6 runs grade S, Mac = VC6. Docs: BAKE_NOTES (T9 sections), FORMAT, SIGNALS_JKV 3, PHYSICS 6, runs/README.
- [x] **T10 Front end fixes** - done 2026-11-25: key map + `rata.ini`, vigilance auto-ack at x2/x4, time accel only on
  calm open line (auto drop to x1 with the reason), explaining pop-ups (+ JKV target explanations), Options page
  (resolution from the card's modes, display, quality hook, JKV Helpful/Realistic, volume; apply = restart), scaled UI +
  desk (x2 art when >= 1200 px and >= 16 MB VRAM), 9 Help pages with A2's pictures, camera on `rt_path_geo` + heading
  smoothing. VM A: 800x600 59.8 fps, 1024x768 53.8. Docs `docs/FRONTEND.md` (T10 section), shots `docs/shots_t10/`.
  Spec: key map above, vigilance auto-acknowledged while time accel > 1, resolution choice
  (menu + `rata.ini [video]`: 800x600, 1024x768, 1280x1024, 1400x1050 if the device lists it), panel and UI scaled
  (x2 art when available), main-menu Help pages (driving basics, controls, signals, speed signs, JKV and balises,
  vigilance, stops/doors, scoring) with A2's pictures, clearer pop-ups (say what to do and which key), camera
  smoothing as a safety net, quality setting hook for models.
- [x] **A2 Art x2 + help pictures**: x2 sheets per the contract; help illustrations (signal aspects, speed signs,
  annotated panel and JKV unit, balise on the track). - done 2026-11-25: all 8 sheets natively at 2x in `data/art/x2/`
  (header x 2 exact, checked; panel/world x1 byte-identical, other x1 rect values moved to 128-cell packing), new
  `help.bmp` (`ART_HELP_*`: 8 signal aspects, T-101/T-102+T-109, balise view + balise->JKV, JKV callouts, stop marks,
  vigilance, keycaps, badges + panel callout points); legends + x2 notes in `art/ART_NOTES.md`, previews `art/preview/help*.png`.
- [x] **A3 3D models**: trains (Sr2 + double-deck IC set, Edo, Sm5, Sm4, Sm3 Pendolino, freight Dr16/Sr3 + wagons
  for later), station items (platform canopy, shelter, station building), signal heads + masts 3D, catenary portal
  and mast, level crossing, bridge, trees/buildings; lo + hi sets; preview renders. Integration is a later task.
  Result (2026-11-25): 41 models x lo/hi = 82 meshes in `data/mesh/` + 35 `data/tex/m_*.bmp`, generated by
  `art/models/build_models.py` (deterministic, validated); lo coach ~100 tris (LOD chain to 20), hi 700-1,600;
  list, origins, tags, chaining, budgets in `art/MODELS.md`, previews in `art/preview/models/`.

## M2.2: play-test 2 feedback (2026-11-25)

User: several signals side by side in Helsinki but only one track drawn (draw the neighbouring tracks: the data has
them); the Pasila tunnel is closed at the far end (you drive through its wall); buildings still 2D (models not wired
in yet). Asked about buildings from a mapping source (NLS CC BY with key, or OSM ODbL): answered, not planned yet.

**Visual tracks contract (T12 produces, T11 draws):** `.rrp` v2 adds an optional `VTRK` section (drawing only):
neighbouring tracks within ~60 m of the path (all Infra tracks in the corridor incl. sidings/yard tracks and the
connecting switches), smoothed and resampled ~5 m like GEOP, same origin; `rt_path.h` gets
`RtVisTrack { u32 first_pt, n_pt; u8 kind (main/side/yard); u8 electrified; u16 flags; }` and
`RtVisPoint { float x, y, z; }` with `n_vtrack/vtrack/n_vpt/vpt` in `RtPath` (0 when absent), `RT_PATH_VERSION 2`;
the loader accepts v1 and v2. Our own path is NOT repeated in VTRK.

- [x] **T12 Neighbouring tracks** (tools/, core/rt_path.h + rt_pathload, re-bake, plots). Done 2026-11-25: `.rrp` v2 VTRK/VTPT
  (FORMAT 1.6 has the struct usage for T11), ~265 tracks / 255 km per service, files 476–492 KB; other-track signals moved
  beside their drawn track (FORMAT 1.7); also the T-102 rule (BAKE_NOTES). Hashes unchanged.
- [x] **T11 Models + tracks + tunnel** (win98/): wire in A3's models per `[video] quality`, draw VTRK tracks (ballast,
  rails, sleepers; switches where tracks meet), fix the tunnel (open at both ends, portal on each), then bench.
  - done 2026-11-25: all 41 models drawn by quality (CPU-batched, frustum + LOD, lodScale 0.7/1.0): ghost consists by
    category (bogie-chained, lamps), 3D signals, masts/portals, LC, bridges, canopies/shelters/stations, buildings, 3D
    trees (high); VTRK tracks (no-Z ballast pass, raised tracks with sides, wires); open tunnels (portals / wide deck);
    driving aids + weak-brake hint (T13 API). VM A 800x600 low: 52.6 / 53.1 / 57.0 / 57.1 fps (Helsinki yard, Pasila,
    Tikkurila approach, ghost 90 m ahead), worst second 43.6; 1.6-2.3k tris. High runs on the VM (~9-12k tris, for the
    T40, not benched). Docs: FRONTEND.md T11, shots `docs/shots_t11/`.
- (details for T11) **Model integration**: load `data/mesh/*_lo|_hi` (explicit `mesh/` path) per `[video] quality`; real trains for
  ghost trains (consist from their timetable category: commuter Sm5/Sm4, IC Sr2+Ed, Pendolino Sm3, freight), signals,
  catenary masts/portals, platform canopies/shelters, stations, level crossings, bridges, tunnel portals, 3D trees on
  high; LOD scale (~0.7 on the VM); bench on VM A (>= 50 fps at 800x600 low).
- [x] **T13 Driving aid + JKV preview + early-departure tolerance** (core/rt_jkv, rt_score, new rt_aid, rt_sim.h, tests).
  Play-test: IC 183 at 160 saw "NOP.RAJ. 50 in 2230 m" (Tikkurila) exactly at the JKV braking point (zero preview),
  braked on the e-brake only -> warning, alarm, 2 interventions; -31 for leaving Pasila 1 s early. Done 2026-11-25:
  HELPFUL JKV knows targets out to max(info distance, braking distance + 60 s), >= 5 km, and shows them at once (permitted
  curve unchanged; realistic unchanged); `sim_aid()` (`RT_AID_VERSION 1`, `RtAid`: next restriction + service-brake point
  from the train's brake data, ~0.5 m/s2 + 5 s build-up + 10 s margin; Tikkurila 2441 m before the limit at 159 km/h),
  read-only, `simcli -aid`; early departure free within 5 s (`depart_early_grace_s`), then 5 + 2/s. 29 new checks (280
  pass), realistic hashes unchanged, helpful hashes new (VC6 re-check pending: VM A was locked). Docs: SIGNALS_JKV 3 + 7, SERVICE 4, PHYSICS 6, runs/README.
- [x] Later: IC 142 has no Infra height points on its first 2.6 km (Riihimäki): profile flat at 96.6 m vs real ~91.3 m
  (found by T12). Fill from neighbouring tracks' heights or NLS DEM; changes IC 142's hash. - done in T15 (2026-11-28).
- [ ] Later: scoring for arriving far too early (timetable slack: the user reached Riihimäki 8.8 min early) and maybe an
  energy/coasting score, so driving to the timetable matters more than running at the limit.
- [ ] Later (core): REALISTIC JKV picks a display target only once the red-LED curve is below the line limit, so the
  documented 8 s display lead (`t_disp_s`) never acts and the yellow LED appears exactly at the braking point (T13
  finding, SIGNALS_JKV §4). Fix = realistic hashes/runs change. (VC6 hash check of T13 done 2026-11-28: all 6 autopilot hashes identical to the Mac.)

## M3: "1.0 polish" (user decisions 2026-11-28: Sm5 commuter drivable in 1.0; public GitHub repo + release)

Play-test 3 feedback: raised tracks crossing over ours (Kehärata leaving Tikkurila, Lahti line at Kytömaa) are solid
walls; the train models are never seen (ghosts stay > 1.5 km ahead, no oncoming/parked trains, no outside view).

**Traffic contract (T15 produces, T14 draws; visual only, the core sim ignores it):**
- `.rrp` v3 optional section LANE: `RtLaneSample { s32 s; s32 lateral_mm; s32 dz_mm; }` every ~20 m where the
  opposite-direction main track runs beside our path (lateral/height of its centreline relative to our path at s);
  `n_lane/lane` in `RtPath` (0 when absent), `RT_PATH_VERSION 3`, loader accepts v1–v3.
- `.svc` new lines, parsed into `RtService` by `rt_svc` (arrays, counts 0 when absent):
  `oncoming <train> <kind> <length_m> <models> | <HH:MM:SS> <s_mm> | <HH:MM:SS> <s_mm> ...` (real opposite-direction
  trains from the same day's timetable, times at path positions, moving towards decreasing s on lane 0);
  `parked <models> <s_front_mm> <lateral_mm> <dir>` (standing consists at Helsinki platforms, Ilmala/Riihimäki yards;
  dir +1 = facing increasing s). `<models>` = A3 model names joined by `+` (e.g. `sr2+ed+ed+ed+edo`, `sm5x2`).

**Sm5 contract (T16 core, A4 art, T17 front end):** `data/stock/sm5.txt` (fixed unit, 4 cars 75.2 m, 132 t, 2.0/2.6 MW,
200 kN to 47 km/h, 160 km/h, EP brake with fast build-up, regen blending, JKV fixed-unit JL); core control mode
`RT_CTRL_COMBINED` (one power/brake controller: lever −1..+1, negative = blended brake demand; emergency separate)
selected by the stock file; commuter stop marks T-273..T-275 by formation (1 or 2 units). Front end: Sm5 desk art
(A4) with the same instrument logic where it applies (speedo + JKV, brake demand bar instead of BP/BC needles if the
real desk has it), keys A/Z = controller, K/M also step the brake side.

### Wave 1 (parallel)
- [x] **T14 Visuals** (win98/): overpasses (raised VTRK crossing over our path/other tracks = bridge deck + piers with
  clearance, no walls; embankments only where nothing passes under), oncoming + parked trains from the traffic
  contract, outside camera of our own train (F2 cycles cab / chase / side / trackside), rolling-stock gallery in the
  main menu (rotate models, names, lo/hi). Done 2026-11-28: flyover decks with railings, columns >= 3.45 m from every
  centreline below, abutments, ramp walls kept 2.5 m from our track, no mast under a deck, the Infra "risteyssilta"
  bridge objects no longer drawn as our girders/truss (Kehärata 18.5 km, Kytömaa 32.1 km; IC 142 39.5 / 53.0 km);
  oncoming trains on LANE by the clock with lamps + passing roar (`snd_passing`), parked consists snapped to VTRK;
  F2 cameras with orbit/zoom and a small HUD (desk hidden, `[camera] panel`), our consist from the stock list;
  "Trains (Junat)" gallery (17 entries, fi/en text, lo/hi, A4's roundhouse backdrop); K services load and run
  (`rt_consist_set_class`). VM A low: Helsinki yard 53.8 fps, flyover 51.4, oncoming pass 53.3; platform start 48.5
  (48.7 without traffic), chase in the station 40. Docs: FRONTEND.md T14, shots `docs/shots_t14/`, play-test guide.
- [x] **T15 Data** (tools/, data/services, rt_path.h LANE + rt_svc): traffic contract; more services from 2026-11-24
  (IC both directions morning/day/evening, ~6 total) and Sm5 R/D services (~3, commuter stop marks); IC 142 height gap
  at Riihimäki; FORMAT.md.
  - done 2026-11-28: `.rrp` v3 LANE (the opposite track real trains use, from VTRK: IC lane on our left, K lane on our
    right per the data) + `.svc` `oncoming` (8-11 real trains per service) / `parked` (8 IC, 3 K) / `line`, parsed by
    rt_svc (lines up to 2047 bytes); 9 services: IC 80/93/142/151/86/183 + K 9065/9128/9289 (no Sm5 on R/D that day:
    the Sm5 services are K trains HKI-KE, formation marks T-273..275); end-of-path height fill (IC 142 hash changes) +
    vertical-curve spike fix; test_pathload all ok; IC autopilot all S. Docs FORMAT 1.8/2.1, BAKE_NOTES T15 sections,
    plots `docs/plots/*_traffic.png`. VC6 compile not run (VM A lock held by T14).
- [x] **T16 Core** (core/): realistic JKV display lead (yellow LED before the braking point, `t_disp_s`); scoring for
  timetable keeping (no reward for arriving minutes early; light energy/coasting bonus); Sm5 support per the contract
  (stock, combined controller, EP brake, fixed-unit JKV, commuter marks, autopilot tuned); tests, runs, hashes.
  - done 2026-11-28: REALISTIC JKV picks/shows the target by the display curve (yellow LED 8 s x v before the braking
    point; supervision curves unchanged). Scoring: arrival and timing points peak at on time (early loses: 8.8 min early
    = 0 time points), energy used (traction - 80 % regen) vs a timetable-speed reference, max 40 (best 950 IC / 3700
    Sm5). Autopilot: grid running-time estimate, coasting where the slack allows, cruise cap, Aja 35 route knowledge;
    combined-controller driving for the Sm5. Sm5: `data/stock/sm5.txt` + `sm5x1/sm5x2`, `RT_CTRL_COMBINED`, EP + regen
    blending, holding brake, driven-axle adhesion, JKV fixed unit (`RT_JKV_JL_FIXED`, PIT = units, 0.8 m/s2), formation
    marks (`rt_service_stop_s`), EMU door timings; new state fields. 0-100 29.1 s, service 1.05, emergency 1.24 m/s2.
    Autopilot: all 6 IC S (932-942/950), Sm5 K 9065/9289 S (3610/3700), K 9128 A (3330); 0 penalties; flat out IC B/C.
    343 tests (+63 test_t16.cpp). Hashes changed (docs/PHYSICS.md 6, runs/README.md); VC6 not re-checked (VM A held).
    Docs: PHYSICS 7, SIGNALS_JKV 3-4, SERVICE 2/4/5/6, runs/README.
- [x] **A4 Art** (art/, data/art): Sm5 cab desk sheet (x1 + x2) after the real Stadler Flirt / HSL Sm5 desk (research
  photos), names in art_rects.h (new names only); service-select and gallery menu backdrops.
  Done 2026-11-28: `data/art/panel_sm5.bmp` + `sm5.bmp`, `menu_service.bmp` + `menu_gallery.bmp` (+ x2), generators
  `art/gen_sm5.py`, `art/gen_menu.py`; names `ART_PANEL_SM5_*`, `ART_DIAL_*_SM5`, `ART_SM5_*`, `ART_LAMP_SM5_*`,
  `ART_MENU_*` (older sheets and header lines unchanged). Speedo / gauges / JKV reuse the Sr2 geometry + sprites;
  controller = yellow pointer on the % edgewise meter; real desk research in `art/ART_NOTES.md` "Sm5 desk" (photos
  show the controller to the driver's RIGHT). Previews `art/preview/mockup_sm5.png`, `menus.png`, `menus_mock.png`.

### Wave 2
- [x] **T17 Front end**: Sm5 cab (A4 desk, combined controller), key-rebinding + settings menu, service list for ~9
  services (filter IC / commuter), credits page (Fintraffic CC BY 4.0), polish from play-test 4.
  - done 2026-11-28: Sm5 desk (one desk loaded at a time, shared needles/JKV code, TFT bar + 7-line info, 14 lamps),
    combined controller keys (A/Z, K/M brake side, Backspace + K/2 release), fixed-unit JKV screen, Sm5 F1 list + Help
    page; main menu + service list (grouped / filtered, details, last choice, free run with any train) on A4's backdrop;
    Settings (aids split: next-restriction line on, brake cue off; camera options) + Keys page (capture, conflicts,
    reset, saved to [controls]); report card screen (stops, timing points, energy, penalties, grade; Tab = text);
    credits; play-test 4 fixes (lahto via `st.at_stop`, one-step `RtDoorCmd`, OPASTIN wording incl. `RT_SW_DEPARTURE`).
    VC6 /W3 clean. VM A 800x600 low: Sm5 open line 53.2, Tikkurila 56.4; K 9065 Helsinki start 39.9 with the morning
    traffic (52.7 without; Sr2 there 52.8); Sm5 desk 0.81-0.88 ms = Sr2. Docs FRONTEND.md T17, shots `docs/shots_t17/`,
    guide `playtest/m3/PLAYTEST_M3.md`.
- [x] **T19 Core fixes from play-test 4** (core/, tools/ ghost rule, tests, docs). Play-test 4 (Sm5 K 9065, HELPFUL):
  "JKV warns about red lights that are green", "Sm5 brake alarm way too early"; added by the main session: stop
  distance / at-stop state, door key needing W first.
  - done 2026-11-28: route-not-set Seis inside the JKV horizon measured 0 (not the cause); the causes were the next
    stop's exit-signal hold (shown as OPASTIN 0 from Helsinki; new read-only `sim_signal_why()` = `RT_SW_DEPARTURE` for
    the front end's wording) and a phantom R 9635 ghost on the city track (baker: commuter city-track services take
    only track-matched ghosts; K services re-baked, 21 -> 12 ghosts, `.rrp` and IC unchanged). Dispatcher window now
    max(8 km, `rt_jkv_horizon_mm()` + 1 km) (no hash change). Sm5 aid: EP 1.5 s build-up + 3.5 s margin, decel cap
    0.95 (plan 0.892): brake point vs the autopilot -369 m -> +11 m (IC unchanged). Door control = one-step commands
    `RtDoorCmd` (LEFT / RIGHT / CLOSE; consumed each step); `next_stop_dist_mm` already used the formation mark;
    new `st.at_stop` / `at_stop_idx` (stop made until the platform is left). 375 tests (+31 test_t19.cpp); IC hashes
    unchanged, K hashes new (PHYSICS 6, runs/README). VC6 not checked (VM A held by T17). Docs: SIGNALS_JKV 1/3/6/7/8,
    SERVICE 2/7, BAKE_NOTES, runs/README. **T17: send door commands for one step; show the departure time while
    `st.at_stop`; word exit-signal holds by `sim_signal_why`.**
- [x] **T18 Release 1.0**: README (EN, data attribution, how to play), LICENSE (MIT for code; data CC BY 4.0
  Fintraffic), Setup98 installer + zip (`dev/setup98/AGENTS.md`), GitHub repo + release v1.0 (main session, after the
  user's OK on the final build). **Done 2026-11-28 in the worktree `rata_rel` (branch `release-1.0`, tag `v1.0`):**
  README.md, LICENSE, DATA_LICENSE, CHANGELOG.md, docs/img, shipped rata.ini (800x600 fullscreen low), play.bat
  without the M:\dev\rata fallback; `dist/package.sh` -> `dist/out/rata-1.0-setup.exe` + `rata-1.0.zip`
  (manifest `dist/rata-setup.ini`, Id `RataTrainSim`). Clean VC6 build /W3 0 warnings, Mac tests 375/375, VC6 = Mac
  hashes (IC 93, K 9065). Smoke test VM A: silent install (239 files MD5 = release folder), IC 93 autopilot from
  C:\Program Files\Rata, plain uninstall (keeps rata.log + shots only), zip build via play.bat. Not published.
- [x] **A5 Better train models** (art/models/, data/mesh + data/tex m_*): user (T40, 1400x1050, high): "models for
  other trains could be a bit higher quality". Done 2026-11-28: hi rolling stock rebuilt - real nose shapes (Sm5
  Flirt, Sm3 Pendolino, Sr2 Lok 2000, Edo, Sm4, Sr3, Dr16) with a 3D nose livery painted into front + side
  projections, 512x512 vehicle atlases (framed tinted windows, outlined doors, crisper liveries; Sm5 HSL violet /
  white / dark grey, guessed split), detailed bogies, pantographs with insulators, roof units, buffers + hoses,
  Scharfenberg couplers, bellows, steps, rails, underframe; wagons detailed too. hi chain LOD0 < 60 m (1.9-3.7k tris)
  / LOD1 < 250 m (0.3-1.0k) / lo LOD0 < 800 / lo LOD1; lo meshes keep their counts. Names, origins, tags kept (lamp
  tags moved onto the nose surfaces). Validator 0 errors, `--check` identical. **Front end:** 512 textures show at
  256 until `win98/main.cpp` sets `ri.maxTexSize = g_quality ? 512 : 256` (details: `art/MODELS.md` A5).
- [x] **T20 Gallery fix** (win98/): user (T40, 1400x1050, high): "sometimes models float in air at weird angles in the
  model viewer". Done 2026-11-28: cause = `gallery_draw` set its viewport / projection / view only after appending the
  models; with A5's hi meshes a consist overfills a batch (one atlas, BATCH_V 6000 vertices: Sm4 = 6.4k, 4 Ed LOD0 =
  12.8k) and `flush_full` drew that batch mid-append with the previous frame's full-screen viewport, so some cars came
  out stretched and shifted up (only consists, and depending on zoom / LOD: "sometimes"). Fix: render state first
  (`scene_gal.inl`); Sm5 Jacobs bogies in the gallery by distance LOD (were always LOD0). Tags / meshes are fine
  (`tools/mshtags.py`: 0 problems in all 36 vehicle meshes, lo = hi bogie / coupler tags); the scene sets its state before
  drawing, so ghosts / oncoming / parked / own train were not affected (checked on high). Test switch
  `-galleryshots [-galleryzooms ..]`. Docs: FRONTEND.md T20, shots `docs/shots_t20/`.
- [x] **A6 Dr16 model** (art/models/dr16.py, data/mesh/dr16_*, data/tex/m_dr16_*): user: "dr16 shape is wrong. It
  should have distinct box shape with the cab in the middle." Done 2026-11-28: photos (Commons) confirm a hood unit
  with ONE off-centre cab (en.wiki: "a single, off-centre cab"); rebuilt lo + hi: full-width frame with walkways and
  railings, long hood with radiator grille + exhaust stack behind the cab, cab with curved roof + AC unit, short hood
  at the front (+Z), hood-end lamps; VR white/green livery with "VR" readable on both cab sides (own atlas layout).
  hi 2794 / 798 / 100 / 44, lo 100 / 44 / 20, same file names, origin, length, bogies and tag names (lamp positions
  moved to the hood ends). Details: `art/MODELS.md` A6.

## Roadmap after 1.0 (agreed with the user 2026-11-28)
- **1.1 Pendolino (Sm3):** tilting (KR% 50 → tilt curve speeds), 220 km/h, fixed-unit JKV, own cab desk; new route
  Kerava–Lahti oikorata (Pendolinos pass Riihimäki without stopping: baker needs through-running paths).
- **1.2 Freight (Dr16):** heavy trains (1000–2000 t), G/P brakes (20–40 s build-up), diesel-electric traction, axle-load
  speed classes (already in the data), wagon types, freight scoring (yard on time, no stops).

## 1.0 release + 1.1 Pendolino (started 2026-11-28; user: "Release 1.0 now", "start 1.1")

Git: repo initialised 2026-11-28, baseline commit tagged `v1.0-rc1`. **1.0 packaging happens in a separate worktree**
`Shared/dev/rata_rel` (= `M:\dev\rata_rel`) checked out at the tag, so 1.1 work in `dev/rata` can't leak into it.

- [x] **T18 Release 1.0** (worktree rata_rel): README, LICENSE (MIT code; data CC BY 4.0 Fintraffic attribution),
  credits/version 1.0, rata.ini shipped defaults (800x600 low; quality high suggested in README for strong PCs),
  Setup98 installer + portable zip (`dev/setup98/AGENTS.md`), smoke test of the installed game on VM A, release
  notes. Publishing (GitHub repo + release) is done by the main session only after the user's OK.
  **Done 2026-11-28:** worktree `rata_rel`, branch `release-1.0`, local tag `v1.0` (not pushed). `dist/package.sh` ->
  `rata_rel/dist/out/rata-1.0-setup.exe` (14.3 MB) + `rata-1.0.zip` (14.7 MB); smoke-tested on VM A (install, IC 93
  autopilot run, uninstall, zip via play.bat). Details in rata_rel `docs/TASKS.md` (M3 list, T18).

### 1.1: Pendolino (Sm3) + Kerava–Lahti oikorata
**Contracts:** routes become several (`data/services/` gets Lahti services; the service list groups by line);
Sm3 = fixed unit, 6 cars 158.9 m, 328 t, 4.0 MW, 220 km/h, EP brake, tilting (JKV KR% 50); control mode
`RT_CTRL_DUAL` (separate traction and brake handles: A/Z traction notches, K/M brake steps, Backspace emergency) unless
the real desk research (A7) says combined; tilting trains get a tilt speed class (`RT_SPD_TILT`, filled by the baker
if the data has it, else derived by a documented rule) used when the consist tilts and KR% = 50.

- [x] **T21 Data**: fetch + bake Helsinki–Kerava–Lahti (oikorata, line km incl. the Kerava junction), real Pendolino
  services HKI→LH and LH→HKI (2–3 each way, 2026-11-24 or a recent weekday), 1–2 Sr2 IC services on the same line for
  variety, VTRK/LANE/traffic like the other routes, plots; check the raw Infra speed classes for tilting-train limits.
  - done 2026-11-28: corridor `ke_lh` (37 new Infra tiles, line 007 Kerava/Kytomaa - Lahti, same revision 16606) baked as
    corridor set `hki_lh` (the 9 older services load only their tiles and re-bake byte-identically). 6 services of
    2026-11-24: Pendolinos S 9 (`sm3x2`, 320 m) + S 115 HKI 16:14 / 21:14 -> LH, S 64 + S 72 LH 11:50 / 19:50 -> HKI
    (`sm3x1`, `line S`), IC 5 HKI -> LH, IC 8 LH -> HKI (push-pull); stops PSL, TKL, LH (Kerava passed), 104.5-104.6 km,
    max EMU/LOCO 220. **No tilting-train class in the Infra data** (keys moo vet ven 160-250 PT07 PT09 only): no
    `RT_SPD_TILT`, rt_path.h unchanged, T22 derives tilt speeds by rule. New ghost rules for these services (junction
    entry at the switch, passing-loop tracks: HV 10145 at Henna held S 9 12 min before). Lahti parked places. 7-12
    oncoming, 7-9 parked, 9-17 ghosts. test_pathload all ok (15 services), rt_tests 375 ok; autopilot IC 5 A (+143 s at
    Lahti = the real arrival: 160 km/h IC vs the 52 min timetable), IC 8 A, S 9/115/64/72 A on time (T22's WIP sm3).
    Docs BAKE_NOTES "Helsinki - Lahti (T21)", FORMAT 1.3/2; plots incl. `_tracks_kyt/_lh`. No C++ changed (no VC6 run).
- [x] **T22 Core**: Sm3 stock + tilting speed class/rule (research Finnish practice), dual control mode, JKV KR%
  tilting supervision, autopilot for Sm3 at 220 km/h, tests, runs. Done 2026-11-28: docs/PHYSICS.md 9 (RATO 2 Liite 1
  rule; finding: the EMU class above 160 already holds the tilting speeds, tilt off lowers them), SIGNALS_JKV.md
  (KR%), SERVICE.md (dual autopilot), `test_t22.cpp`.
- [x] **A7 Art**: Sm3 Pendolino cab desk (x1 + x2) from real photos. Done 2026-11-28: **real desk = separate controls**
  (left hand power / e-brake lever VETO-0-SÄHKÖJARRU + reverser + speed selector; right hand automatic brake valve +
  emergency mushroom) -> `RT_CTRL_DUAL` confirmed. `art/gen_sm3.py` -> `panel_sm3.bmp` (EKE TDR JKV, Parizzi screen as
  yellow info box, lever deck, kN + kV dials, EKE speedo 0-260 Sr2 geometry, MR/BP + orange BC gauges, 16 lamps incl.
  EP/JKV/KALL./K.VIKA, brake valve slot) + `sm3.bmp`; names `ART_PANEL_SM3_*`, `ART_DIAL_*_SM3`, `ART_SM3_*`,
  `ART_LAMP_SM3_*` (appended; older sheets/header lines unchanged). Docs + photo sources: ART_NOTES "Sm3 desk";
  previews `art/preview/mockup_sm3.png`, `panel_sm3.png`, `sm3.png`.
- [x] **T23 Front end** (after wave 1): Sm3 cab, tilt camera roll in curves, multi-route service list, Help page.
  Done 2026-11-29: A7's Sm3 desk with every instrument (KALL. / K.VIKA), dual handles (A/Z 8 notches, K/M 7 EP steps,
  M cuts traction, Backspace emergency), Sm3 F1 list + Help page "Sm3", practice tilt failure on the JKV screen
  (`-tiltfail`); cab camera rolls with the cant (every train, 0.5 share) + the Sm3 tilt (Settings > Camera "Tilt camera
  with the train"), tilted sky / haze, Sm3 bodies lean in outside views; service list grouped by line / route (IC
  HKI-RI, K, S HKI-LH, IC HKI-LH; filters All / IC / Commuter / Pendolino; game.cpp's "any line = commuter" fixed).
  VM A 800x600 low: Sm3 58.4 fps on the oikorata and in the Lahti curves, 40 at the Helsinki 16:14 start (traffic; 53
  without). FRONTEND.md T23, shots `docs/shots_t23/`, guide `playtest/m4/PLAYTEST_1.1.md`.
- [x] 1.0 published 2026-11-28: https://github.com/HenriVSL/retro-train-sim (release v1.0, installer + zip). TODO before 1.1 release: merge branch release-1.0 into main (README, licences, defaults, credits).
- [x] **T24 Data**: T21 ghost rules (junction clamp, passing loops) enabled for all 15 services (`routebake.py` defaults). `.rrp` identical; `.svc` ghost lists changed for ic93/183/142/151/80/86 only (counts 14/10/12/15/19/15 -> 14/10/12/16/18/14), autopilot scores unchanged, new hashes in PHYSICS section 6 and docs/runs. `rt_tests` 454 passed, 0 failed (2026-11-28).
- [x] **T25 Stuck at a stop** (play-test 1.1 on the T40, S 9 at Tikkurila: "When should I leave? Game never tells and
  light stays red"; front 15980.0 m, mark 16042.953 m = 63 m short, fully on the platform). Done 2026-11-29. **Root
  cause:** the arrival window was 50 m before the mark, so the train never "arrived"; the door release then took the
  "doors before stopping at the stop mark" path (-60, doors open, stop not made), so no dwell, no `depart_request`
  and the exit signal stayed Seis; nothing told the driver. **Core:** `arrive_short_mm` 80 m for C stops (passenger
  part on the platform; longer than the platform: front coach on it), the mark distance scored as before (0 accuracy
  points beyond 25 m); badly placed at the next stop's platform -> release refused `RT_DREF_PLACE` (no penalty) +
  `rt_service_misplaced()` distance; NOT_STOP text no longer claims "before stopping". Autopilot hashes and report
  cards of all 15 services unchanged. Tests `core/tests/test_t25.cpp` (22). **Front end:** stop-status banner at the
  bottom of the view (`game_stop_status()`: "Stop not made: drive 63 m forward to the stop mark (board 4), then open
  the doors", "Doors open - departure 16:31 (in 1:20)", "Doors closing - waiting for the conductor", "Ready - wait
  for the green signal", "Green: depart now"...), one pop-up per change, clearer door refusals ("already open (W
  closes them)"), Help "Stops" page "if you stop short". Added on request (S 9 into Lahti): one-time "Brake harder:
  each M press is one step of 7" hint for Sm3 / Sm5 (JKV warning or aid brake point with brake demand < 30 %), Help
  Sm3 / Sm5 brake-step advice, and "Lahti is the end of this run: stop at the platform; the signal after it stays
  red" for a Seis target beyond the final stop. Docs SERVICE.md 2, FRONTEND.md T25, shots `docs/shots_t25/`.
