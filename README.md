# Rata

A Finnish train driver simulator for **Windows 98**, written in C++ for Visual C++ 6.0 and Direct3D 6 (stock
DirectX 6.1), and built inside Windows 98 itself.

Drive real trains on the real Helsinki - Riihimäki main line, on a real day's timetable: InterCity trains with a VR
Sr2 electric locomotive, and Helsinki - Kerava commuter trains with an Sm5 electric unit. The track, gradients,
curves, speed limits, signals, balises, stations and platforms come from Fintraffic's open railway data. The
other trains you meet are the ones that really ran on 24 November 2026.

The driving is the game: the cab desk with working gauges and lamps, an air brake that takes time to apply and
release, the Finnish JKV train protection, signals, speed signs, a vigilance device, doors and the timetable clock.
Stop at every station with the front of the train at the stop mark, open the doors on the right side, leave on
time, and get a report card at the end.

![Main menu](docs/img/menu.png)

| | |
|---|---|
| ![Sr2 cab arriving at Tikkurila](docs/img/sr2_cab_tikkurila.png) | ![Sm5 commuter cab on the city tracks](docs/img/sm5_cab.png) |
| IC 93 arriving at Tikkurila: the Sr2 desk, JKV unit on the right | K 9065 on the city tracks: the Sm5 desk and its info screen |
| ![The service list](docs/img/service_list.png) | ![A report card](docs/img/report_card.png) |
| Nine real services of 24.11.2026 | The report card: every stop, timing points, energy, penalties |
| ![Chase camera in Helsinki](docs/img/chase_helsinki.png) | |
| Chase camera leaving Helsinki, other trains in the station | |

**Download:** [`rata-1.0-setup.exe`](https://github.com/HenriVSL/retro-train-sim/releases/download/v1.0/rata-1.0-setup.exe) (installer) or
[`rata-1.0.zip`](https://github.com/HenriVSL/retro-train-sim/releases/download/v1.0/rata-1.0.zip) (portable), version 1.0, from the
[release page](https://github.com/HenriVSL/retro-train-sim/releases/tag/v1.0).

## Features

- **Two trains, two different cabs.** The VR **Sr2** locomotive with InterCity coaches: power lever, a train brake
  valve (release / running / lap / service steps / emergency) and a separate loco brake; push-pull services are
  driven from the cab car. The **Sm5** electric unit (1 or 2 units): one combined controller for traction and brake,
  a blended electric + EP air brake and a holding brake.
- **Real physics:** mass, traction and braking curves, gradients, curves, rolling and air resistance, an air brake
  with brake pipe and brake cylinder pressures, wheel slip and slide, sanding.
- **JKV train protection** (the Finnish ATP): permitted and target speeds on the speedometer LEDs, the JKV unit's
  messages, warnings, alarms, JKV braking and emergency braking. Two modes: Helpful (the JKV learns signal changes at
  once, for new players) and Realistic (only at balises).
- **Signals and signs** after the Finnish rules: main and distant signals (Seis, Aja, Aja 35, Odota seis ...),
  speed signs and advance signs, station boards, stop marks by train length, permission to pass a red signal.
- **Real timetables and real traffic:** the other trains of the day run in the interlocking, hold signals at red and
  pass you on the neighbouring tracks.
- **Scoring:** points for stopping accuracy, arriving on time, passing timing points on time, comfort and energy
  (coasting and electric braking pay off); penalties for speeding, JKV interventions, red signals, doors and leaving
  early. Grades S to F and a detailed report card.
- **Help** pages in the game (F1 in the menu): getting started, controls, signals, speed signs, JKV and balises,
  vigilance, stops and doors, scoring and both cab desks with numbered call-outs.
- **Free run** with any train on its route (no timetable), a 3D **train gallery**, outside cameras (chase, side,
  trackside), time x2 / x4 on calm stretches, an autopilot that can drive any service to show how it's done.
- **Settings:** resolution (800x600 up to 1600x1200), quality low / high, JKV mode, driving aids, sound levels,
  cameras, and every key rebindable.
- Generated cab sound: traction motors, transformer, compressor, brake air, rail joints, switches, horn, JKV and
  door alarms.

## The services

All nine are real trains of Tuesday 24 November 2026, with their real times, tracks and compositions.

| Train | Route | Time | Stops | Train |
|---|---|---|---|---|
| IC 80 | Riihimäki - Helsinki | 08:06 - 08:59 | 3 | Sr2 + 6 coaches, push-pull (you drive the cab car) |
| IC 93 | Helsinki - Riihimäki | 09:00 - 09:50 | 3 | Sr2 + 5 coaches |
| IC 142 | Riihimäki - Helsinki | 12:06 - 12:59 | 3 | Sr2 + 6 coaches, push-pull |
| IC 151 | Helsinki - Riihimäki | 15:00 - 15:50 | 3 | Sr2 + 5 coaches |
| IC 86 | Riihimäki - Helsinki | 17:06 - 17:59 | 3 | Sr2 + 5 coaches, push-pull |
| IC 183 | Helsinki - Riihimäki | 20:00 - 20:50 | 3 | Sr2 + 7 coaches |
| K 9065 | Helsinki - Kerava | 07:11 - 07:45 | 14 | Sm5 x 2 (150 m) |
| K 9128 | Kerava - Helsinki | 10:32 - 11:06 | 14 | Sm5 x 1 (75 m) |
| K 9289 | Helsinki - Kerava | 18:01 - 18:35 | 14 | Sm5 x 2 (150 m) |

The InterCity runs are 71.6 km (about 50 minutes), the commuter runs 28.8 km with a stop every 2 km.

## System requirements

- Windows 98 or 98 SE (developed and tested on 98 SE)
- DirectX 6.1 or later
- A Direct3D 3D card with 16 MB or more (3dfx Voodoo3 class or better) and a 16-bit 800 x 600 display
- A Pentium II or faster with 128 MB RAM; about 75 MB of disk space
- A sound card (optional)

It runs at 50-60 fps at 800x600 with quality **low** on a Pentium II 233 with a Voodoo3 (40 fps in the big
stations). On a faster PC choose quality **high** in Settings > Video (more 3D models, longer view distance, sharper
desk art from 1200 pixels wide). Developed in an 86Box emulator (Pentium II 233, 128 MB, Voodoo3) and played on an
IBM ThinkPad T40 at 1400x1050, quality high.

## Install

Two ways; both contain the same game.

- **Setup** (`rata-1.0-setup.exe`): installs into `C:\Program Files\Rata` by default, with a Start menu folder and
  an optional desktop shortcut, and checks for DirectX 6. An upgrade keeps your `rata.ini` (settings and keys).
  Uninstall from the Start menu or Control Panel > Add/Remove Programs; it asks before deleting your settings and
  logs. Silent install: `rata-1.0-setup.exe /S` (`/D=C:\Games\Rata` as the last switch picks the folder).
- **Portable zip** (`rata-1.0.zip`): unzip anywhere (it makes a `Rata` folder) and run `rata.exe` or `play.bat`.
  Everything stays in that folder.

The game writes only into its own folder: `rata.ini` (settings), `rata.log` and screenshots in `shots\`.

## How to play

Start Rata, choose **Drive a service**, pick a train and press Enter twice (the JKV train data screen is already
filled in). For a first run, read **Help > Getting started** (F1); it is all you need.

### Starting a train

**Sr2 InterCity:**
1. The train stands at the platform with the train brake on. Wait for the green **LÄHTÖ** lamp (the conductor is
   ready) and the message "Exit signal is green".
2. Release the train brake: **2** (RUNNING). The white brake pipe needle climbs back to 5 bar.
3. Power up: tap **A** a few times (+10 % each). **Z** takes power off; below 0 the same lever is the electric brake.
4. Stay under the **red LED** on the speedometer (the speed the JKV allows now). A yellow LED means a lower speed
   is coming; the JKV unit says why and how far.
5. When the TURVA lamp lights and a VIGILANCE message pops up, press **Space** (the dead man's switch).
6. To slow down: **Z** (electric brake) and the train brake **M** more / **K** less. For a big slow-down use the
   train brake too, and start early: a 470 t train needs about 2 km to stop from 160 km/h.
7. The info display (top left of the desk) counts down the metres to your stop mark. Stop at 0 m and open the doors
   on the platform side: **Q** left, **E** right. The conductor closes them.
8. When LÄHTÖ lights again and the exit signal is green, release the brake (**2**) and leave at the departure time.

**Sm5 commuter:** nothing to release. When LÄHTÖ is lit, the signal is green and it is time, press **A**: the
holding brake lets go by itself. The one controller goes up for traction and down for brake (**A** / **Z**, 10 %
steps; **K** / **M** move on the brake side only). Stop with the front at the stop mark for your train's length
(1 or 2 units, "merkki 1 / 2 yks" on the screen).

### Keys (defaults; change them in Settings > Keys)

| Key | Action |
|---|---|
| A / Z | power lever up / down (Sm5: the controller, traction above 0, brake below) |
| X | lever / controller to 0 |
| K / M | train brake less / more (Sm5: brake side only) |
| 1 / 2 / 3 | brake valve RELEASE / RUNNING (brakes off) / LAP (Sr2) |
| Backspace | emergency brake |
| G / B | loco brake apply / release (Sr2) |
| Space or V | vigilance acknowledge |
| J | JKV acknowledge (hold at a standstill to release a JKV emergency brake) |
| L | ask traffic control for permission to pass a red signal |
| Q / E / W | doors left / right / close |
| H / N | horn high / low |
| P / O | pantograph up / down, main breaker |
| F / R | reverser forward / back |
| S | sander (hold) |
| T | time x1 / x2 / x4 (calm open line only) |
| F9 | autopilot on / off (any lever or brake key takes over) |
| F2 | camera: cab / chase / side / trackside (arrows orbit and zoom, Home resets) |
| F1 | key list in the cab |
| Esc | pause menu: continue, help, restart, end with the report card, menu, exit |
| F11 / F12 | fps counter / screenshot to `shots\` |

### Signals and the JKV in short

- **Seis** (red): stop before the signal. **Aja** (green): go at the line speed. **Aja 35** (green + yellow): go, at
  most 35 km/h through the switches after the signal. The distant part (**Odota seis** yellow, **Odota aja**
  green) tells what the next signal shows.
- Round **speed signs** start a new limit at the sign; a lower limit holds until the whole train has passed it.
  Triangular **advance signs** warn of a lower limit ahead. Limits above 70 km/h have no signs: the JKV knows them.
- The **JKV** shows the permitted speed (red LED) and the target speed (yellow LED), and on its unit the reason
  (OPASTIN = a signal ahead shows stop), the target speed, the permitted speed and the metres to the target. A little
  over the red LED it warns (VAROITUS), then alarms, then brakes the train itself; ignore it further and it
  emergency-brakes to a stop.
- Passing a red signal without permission ends the run. Stopped within 600 m of a red signal, press **L** to ask for
  permission when traffic control can give it.

Every message in the game says what happened and which key helps. The in-game Help has the full rules, pictures of
every signal and sign, and both desks explained part by part.

Switches for `rata.exe` (or `play.bat`): `-window` (windowed), `-svc ic93` (skip the menus and drive IC 93; also
`ic80 ic142 ic151 ic86 ic183 k9065 k9128 k9289`), `-nosound`.

## How it's built

- **Portable sim core** (`core/`): physics, air brakes, interlocking with the day's other trains, JKV, signals,
  service and doors, vigilance, scoring and the autopilot, in plain C-style C++ with no platform code, so it can
  move to other machines (a Nintendo DS front end is a design goal). It runs with a fixed 1/60 s step and is
  deterministic: an autopilot run gives bit-identical results on the Mac (clang) and in Windows 98 (VC6).
  `simcli/` runs services headless and holds 375 unit tests (`cd simcli && make -f Makefile.mac test` on a Mac).
- **Open data pipeline** (`tools/`, Python 3 standard library): `infra_fetch.py` downloads the Digitraffic Infra-API
  layers (pinned to Infra-API 0.8 revision 16606) and the rail API timetables and compositions of 24.11.2026 into a
  local cache; `routebake.py` turns them into the game's route files (`data/services/*.rrp`, `*.svc`): track
  geometry smoothed into curves and vertical curves, speed limits per train type, signals with their aspects,
  balise groups, platforms and stop marks, generated speed signs after the Finnish rules, neighbouring tracks and
  the other trains' paths. The cache is not in the repository; the fetch rebuilds it. Notes: `docs/BAKE_NOTES.md`,
  formats: `docs/FORMAT.md`.
- **Win98 front end** (`win98/`, `engine/`): our own small Direct3D 6 engine (shared with the workshop's earlier
  games), 16-bit fullscreen, display-locked at 60 fps; the cab desks are 2D art with live gauges, the world is
  low-poly 3D.
- **Art and sound are generated** by deterministic Python scripts: the cab desks, gauges, help pictures, signs and
  3D models (`art/`, Pillow) and every sound (`snd/`, standard library only, no samples). The results are committed
  in `data/`.
- **Visual C++ 6.0, built in Windows 98:** run `VCVARS32.BAT`, then `nmake` in the project folder. That builds
  `engine\engine.lib`, `rata.exe`, and `simcli\simcli.exe` + `simcli\rt_tests.exe`. `dist/package.sh` packs the
  installer (with [Setup98](https://github.com/HenriVSL/setup98)) and the zip from a built tree.

| Folder | What |
|---|---|
| `core/` | portable sim core and its tests |
| `simcli/` | headless runner and test build (Mac and VC6) |
| `win98/` | the game: screens, cab desks, 3D scene, sound, help, settings |
| `engine/`, `sdk/` | Direct3D 6 engine, DirectX 6 GUIDs |
| `data/` | route files, rolling stock, art, textures, models, sounds |
| `tools/` | data download and route baker, plots |
| `art/`, `snd/` | art and sound generators |
| `docs/` | design, physics, signalling, service rules, formats, research, task notes |

## Data and attribution

The railway data is from Fintraffic's open data service Digitraffic:

> Source: Fintraffic / digitraffic.fi, license CC 4.0 BY

Tracks, heights, signals, balises, speed limits, stations and platforms are from the Digitraffic Infra-API;
timetables, train compositions and the other trains of 24.11.2026 from the Digitraffic rail API. **The data was
modified:** smoothed, combined with generated objects and baked into the game's route files. Licence: [Creative
Commons Attribution 4.0 International](https://creativecommons.org/licenses/by/4.0/); see
[DATA_LICENSE](DATA_LICENSE).

Signal aspect capabilities of some signals were looked up from OpenStreetMap, © OpenStreetMap contributors (ODbL).

Rata is not affiliated with or endorsed by Fintraffic, VR, HSL or Stadler. The cabs are modelled on the real VR Sr2
and HSL Sm5 desks from photos; all art and sound in the game were made for Rata.

## Credits

Designed and directed by Henri Lavikainen; developed with Claude (Anthropic) coding agents, 2026. The engine comes
from the workshop's earlier games ([Ashfall](https://github.com/HenriVSL/ashfall)); the installer is
[Setup98](https://github.com/HenriVSL/setup98). UI text uses the Windows system fonts.

## License

Code, generated art and sounds: MIT License, Copyright (c) 2026 Henri Lavikainen. See [LICENSE](LICENSE).
Railway data in `data/services/`: Fintraffic, CC BY 4.0, modified. See [DATA_LICENSE](DATA_LICENSE).
