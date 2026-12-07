# Changelog

## 1.1 (2026-12-07)

The Pendolino release: a second route and a third cab.

### New

- **New route Helsinki - Lahti** (104.5 km) over the Kerava - Lahti oikorata, the direct line for 220 km/h, from
  Fintraffic's open data like the first route, with the Kerava junction, passing loops and Lahti station.
- **Six new real services of 24.11.2026:** four Pendolinos (S 64 and S 72 Lahti - Helsinki, S 9 and S 115 Helsinki -
  Lahti; S 9 runs as two units, 320 m) and two InterCity trains (IC 5 Helsinki - Lahti, IC 8 Lahti - Helsinki
  push-pull). Fifteen services in all.
- **VR Sm3 Pendolino:** the 6-car tilting train (220 km/h, 4.0 MW, EP + electric brake) with its own cab desk: a
  power handle with 8 traction notches and a separate brake handle with 7 EP steps (A / Z, M / K), kN and kV dials,
  the yellow info screen, the KALL. (tilting on) and K.VIKA (tilt fault) lamps. In canted curves it runs at the
  tilting speeds, which only the JKV shows (KR% 50); a practice "tilt system failed" option on the JKV data screen
  starts the run with the normal train speeds. New Help page "Sm3".
- **The cab view leans** with the track cant in curves (every train) and with the Sm3's body tilt; the Sm3 cars lean
  in the outside views. Settings > Camera "Tilt camera with the train": On / Pendolino only / Off (`rata.ini [camera]
  tilt`).
- **Service list** grouped by line and route (InterCity Helsinki - Riihimäki, commuter K, Pendolino S, InterCity
  Helsinki - Lahti) with the filters All / InterCity / Commuter / Pendolino; it scrolls with "more above / below"
  marks. The details say which cab you get.
- **Stop status banner:** while the train stands, a line at the bottom of the view says what to do next: "Stop not
  made: drive 63 m forward to the stop mark (board 4), then open the doors", "Tikkurila: open the doors on the RIGHT
  (E)", "Doors open - departure 16:31 (in 1:20)", "Ready - wait for the green signal", "Green: depart now". Help >
  Stops explains what to do when you stop short.

### Fixes and changes

- A train standing short of the stop mark but with its passengers on the platform never "arrived" (the arrival window
  was 50 m), so the doors cost a penalty, the stop was not made and the exit signal stayed red with no word why. The
  window is now 80 m for passenger stops (the mark distance is still scored); a badly placed train is told how far
  to drive instead of being penalised.
- Door refusals say what is going on ("already open (W closes them)", "closing, wait a moment").
- One-time hint on the Sm3 and Sm5 when the JKV warns and the brake is only lightly applied: "Brake harder: each M
  press is one step of 7 - for a big slow-down use 3-4 steps" (Sm5: one 10 % step); the same advice on their Help
  pages.
- At the end of a run the JKV's stop target beyond the last platform is explained ("Lahti is the end of this run:
  stop at the platform; the signal after it stays red") instead of "signal ahead shows STOP".
- The other trains of the day follow the junction and passing-loop rules of the Lahti route on every service; a few
  InterCity services have one train more or less in their traffic.
- The service list no longer files every train with a line letter as a commuter train.
- Setup: an upgrade over 1.0 keeps your `rata.ini`; the new settings use their defaults.

## 1.0 (2026-11-28)

First release.

- Route Helsinki - Riihimäki (71.6 km) from Fintraffic's open data: track, heights, curves, speed limits per train
  type, signals, balises, stations, platforms, tunnels and bridges; Helsinki - Kerava city tracks for the commuter
  trains.
- Nine real services of 24.11.2026: six InterCity trains (IC 80, 93, 142, 151, 86, 183) with the VR Sr2 and 5-7
  coaches, three of them push-pull from the cab car; three K commuter trains (K 9065, 9128, 9289) with one or two
  Sm5 units and 14 stops each.
- Two cab desks: Sr2 (power lever, train brake valve, loco brake) and Sm5 (one controller, blended EP + electric
  brake, holding brake, Stadler info screen), with working gauges, lamps and the JKV unit.
- Sim core: train physics, air brakes, JKV train protection (Helpful and Realistic modes), Finnish signals and
  speed signs, interlocking with the day's other trains, vigilance device, doors and conductor, timetable clock,
  scoring (stop accuracy, arrival time, timing points, comfort, energy, penalties) with a report card, autopilot.
- 3D world: signals, signs, platforms, stations, catenary, bridges, tunnels, neighbouring tracks, the other trains
  running and parked; cab, chase, side and trackside cameras; quality low / high.
- Menus: service list with details, free run with any train, train gallery, in-game help (9 pages plus both desks),
  settings (video, driving aids, sound, camera, key rebinding), credits.
- Generated cab sound.
- Setup98 installer and portable zip.
