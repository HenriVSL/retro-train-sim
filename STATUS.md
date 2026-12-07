# Rata (working title): Finnish train driver simulator for Windows 98

Owner: 86box-ba. Started 2026-11-25. VM: **VM A, shared** with 86box-4d (user, 2026-11-25), always under the VM A lock.
First route (user, 2026-11-25): **Helsinki–Riihimäki**.

## Vision (user, 2026-11-25)
- Train driver simulator on real Finnish railways (open data). Passenger trains first, cargo later.
- Simulation engine separate from visuals, so the sim core ports easily (e.g. Nintendo DS),
  but the Win98 version must not be limited by that.
- Important: gauges (cab instruments), speed limits, the real rules. Outside world visuals are secondary.

## Status
- M0 done 2026-11-25: research in `docs/research/` (DATA, RULES, ROLLING_STOCK, GENRE), design `docs/DESIGN.md`.
  User decisions: VM A shared; route Helsinki–Riihimäki; first train **Sr2 + Ed IC coaches**; design approved, start M1.
- **M1 done 2026-11-25**: route baker (3 real IC services HKI<->RI from 2026-11-24 data), portable core (physics,
  air brakes, interlocking + ghost trains, JKV, service/doors/vigilance, scoring, autopilot), 211 tests; autopilot
  drives all 3 services grade S; Mac and VC6-in-86Box replays bit-identical. Docs: PHYSICS.md, SIGNALS_JKV.md,
  SERVICE.md, FORMAT.md, BAKE_NOTES.md, docs/runs/.
- **M2 built 2026-11-25, waiting for the user's play-test**: `play.bat` on VM A, guide `playtest/m2/PLAYTEST_M2.md`.
  Front end (D3D6 800x600, ~60 fps on VM A), cab panel + JKV unit, signals/signs/platforms in 3D, generated sound,
  menu → JKV data → drive → report card. Docs: FRONTEND.md, SOUND.md, ENGINE_COPY.md, art/ART_NOTES.md.
- **M2.1 built 2026-11-25** after play-test 1 (keys, Help, Options with resolution + JKV Helpful/Realistic, auto x1,
  smoothed track geometry, repeater balises, x2 art): waiting for play-test 2 on VM A. 3D models (A3) in progress.
- **M2.2 built 2026-11-26** after play-test 2: neighbouring tracks (VTRK), 3D models lo/hi in the game, open Pasila
  deck/tunnel, driving aid (next limit + BRAKE countdown), JKV Helpful 5 km preview, T-102 up to 2 km, 5 s early
  departure grace. VC6 = Mac hashes (2026-11-28). Play-test 3: VM A `play.bat`, T40 `C:\TRAIN` (`dist/t40_copy.sh`).
- **M3 wave 1 done 2026-11-28** (T14 visuals, T15 data/9 services, T16 core Sm5 + scoring + JKV lead, A4 Sm5 desk art).
  VC6 = Mac autopilot hashes for all 9 services (2026-11-28). Build copied to the T40 C:\TRAIN (with rata.ini).
  Wave 2: T17 (Sm5 cab in the game, service list, settings/key menu, report card, credits) running; then T18 release.
- **M3 wave 2 done 2026-11-28**: T17 (Sm5 cab, service list, settings + key rebinding, report card, credits), T19 (exit-
  signal hold explained, phantom ghost fixed, dispatcher >= 8 km, Sm5 aid, door command pulses, at_stop), A5 (hi train
  models, 512 textures on high: main.cpp maxTexSize). Copied to the T40 C:\TRAIN. Play-test 4b running; next T18 release.
- **1.0 release packaged 2026-11-28 (T18)** in the worktree `rata_rel` (branch `release-1.0`, tag `v1.0`, local only):
  `dist/package.sh` -> `dist/out/rata-1.0-setup.exe` + `rata-1.0.zip`; smoke-tested on VM A. Publishing (GitHub repo +
  release) waits for the user's OK.
- **1.1 release packaged 2026-12-07 (T26)** in the worktree `rata_rel` (branch `release-1.1`, tag `v1.1`, local only):
  merged `release-1.0` (README, licences, packaging, defaults), version 1.1, CHANGELOG + README for the Pendolino /
  Lahti route; `dist/package.sh` -> `dist/out/rata-1.1-setup.exe` + `rata-1.1.zip`; smoke-tested on VM A (upgrade
  over a 1.0 install keeps rata.ini). Publishing waits for the user's OK; then merge release-1.1 back into main.
