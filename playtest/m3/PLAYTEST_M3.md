# Rata M3 play-test ("1.0 polish": Sm5 commuter cab, service list, settings, report card)

Drive a real InterCity (Sr2 + coaches) Helsinki - Riihimäki, or now also a **commuter Sm5 "K" train** Helsinki -
Kerava, from the cab: signals, JKV, stops, timetable and a report card at the end. Built 2026-11-28 (T17).
Screenshots in this folder: `menu.png`, `svclist.png`, `sm5_stop.png`, `report_k9065.png` (more in `docs/shots_t17/`).
The older guide `playtest/m2/PLAYTEST_M2.md` still describes the Sr2 driving in detail.

## Starting

- **VM A** (Windows 98, share `M:`): Start > Run > `M:\dev\rata\play.bat`, or from the Mac
  `~/Documents/86box/samba/w98 start 'M:\dev\rata\play.bat'`. Please take the VM A lock while you drive:
  `~/Documents/86box/samba/vmlock acquire user "rata play-test"`, `vmlock release user` afterwards.
- **T40:** `C:\TRAIN\play.bat` (the main session copies the build).
- Switches pass through: `play.bat -window`, `play.bat -svc k9065` (skip the menus).

Esc = pause menu (continue / help / restart / end and show the report card / menu / exit). F1 = key list for the
train you drive, F2 = camera, F11 = fps, F12 = screenshot to `shots\`. Log: `rata.log`.

## What's new in M3

**Main menu:** Drive a service / Free run / Trains / Help / Settings / Credits / Exit, over A4's platform picture.

**Service list (Drive a service):** all 9 real services of 24.11.2026, grouped **InterCity (Sr2)** and **Commuter
(Sm5)**; Left/Right (or Tab) filters All / InterCity / Commuter. Each row: train number, route with departure and
arrival times, number of stops, train (e.g. "Sr2 + 5 coaches, push-pull", "Sm5 x2") and length. The box on the right
shows the selected train: route and running time, composition, which cab you get, and every stop with its time.
**Enter** = drive, **F** = free run with this train on its route (no timetable). Rata remembers your last service
and filter (`rata.ini [game] last_service`, `last_filter`). "Free run" in the main menu opens the same list in
free-run mode. After the report card you come back to this list.

| Services | Route | Train |
|---|---|---|
| IC 80, IC 142, IC 86 | Riihimäki -> Helsinki (08:06, 12:06, 17:06) | Sr2 + 5-6 coaches, push-pull (you drive the Edo cab car, Sr2 desk) |
| IC 93, IC 151, IC 183 | Helsinki -> Riihimäki (09:00, 15:00, 20:00) | Sr2 + 5-7 coaches |
| K 9065, K 9289 | Helsinki -> Kerava (07:11, 18:01), 14 stops | Sm5 x2 (150 m) |
| K 9128 | Kerava -> Helsinki (10:32), 14 stops | Sm5 x1 (75 m) |

**Sm5 cab (commuter trains):** A4's Sm5 desk: JKV unit on the left, speedometer with the JKV LEDs and digital speed,
BC gauge, MR/BP gauge, line voltage and controller meters, lamp buttons (incl. EP brake and JKV), and the Stadler
screen with the traction/brake bar and the info panel (clock, delay, next stop, metres, door side, arrival /
departure time, score, **the stop mark for your train "merkki 1 / 2 yks"**, the controller VETO / JARRU %,
PIDÄTYSJARRU, the next restriction).

| Sm5 key | What |
|---|---|
| `A` / `Z` (hold repeats) | the one controller up / down in 10 % steps: above 0 = traction, below 0 = brake (electric + EP air brake blended by the train) |
| `K` / `M` | brake side only: less / more brake (`M` from traction goes to 0 first) |
| `X` | controller to 0 (coast; at a standstill the holding brake holds the train) |
| `Backspace` | emergency brake; after the stop `K` (or `2`) releases it |
| `Q` / `E` / `W` | doors left / right / close (they close by themselves; LÄHTÖ = doors locked, ready) |
| others | as on the Sr2: Space/V vigilance, J JKV ack, L permission, H/N horn, P/O pantograph / breaker, F/R direction, T time, F9 autopilot |

**Starting an Sm5:** nothing to release: when LÄHTÖ is lit, the signal is green and it is time, press `A` - the
holding brake lets go by itself. Stop with the front at the **commuter stop mark for your formation** (1 or 2 units).
The JKV screen at the start shows the Sm5 as a fixed unit: JL "Sm5", PIT = number of units; just press Enter.

**Settings (was Options):** Video (resolution, display, quality), Driving (JKV Helpful / Realistic, **Next restriction
line** on/off, **Brake cue** on/off), Sound, Camera (desk in the outside views, cab camera smoothing, outside view
range), **Keys...**: every action with two keys; Enter on a key, then press the new key (Esc cancels), Del clears,
conflicts are marked red with a warning, "Reset all keys to the defaults". Everything is saved to `rata.ini` at once.

**Driving aids split (from play-test 4):** the next-restriction line on the info display stays **on**; the
"BRAKE in 600 m" / "BRAKE NOW" cue is now its own setting and **off** by default.

**Report card:** a proper screen: grade box, every stop (timetable / arrived / arrival delta / stop-mark error /
accuracy, time and comfort points), timing points not passed on time, **energy** (used vs the timetable reference in
%, coasting share, the energy bonus), penalties with time, km, points and the reason, and the total. Tab shows the
full text card (comfort details). Scoring since M3: arriving early earns nothing (best = on time), timing points
peak at on time, energy up to +40. Best: IC 950, Sm5 3700.

**Credits** (main menu): data attribution (Source: Fintraffic / digitraffic.fi, license CC 4.0 BY), what was made here.

**Fixes from play-test 4:** the info display shows **"lähtö HH:MM"** (departure) from the arrival until the train
leaves the stop (it fell back to the arrival time while pulling away); the door keys are one-shot commands (Q / E
always open, no need to press W first); OPASTIN for a red signal further ahead than the next signal now says so
("a signal further ahead (in 1.8 km) shows STOP - the next signal says 'expect stop'"), and the next stop's exit
signal held until the departure (the usual commuter-line "red ahead") only gets a calm line "JKV target: Pasila's exit
signal (red until departure) - you stop at the platform before it"; real reds (occupied block, VARATTU) still warn.

## Frame rate (VM A, 800x600 Low, autopilot)

Sm5 cab: open line 53 fps, Tikkurila approach 56; the Helsinki platform start 40 (the station scene, as with the Sr2
there). The Sm5 desk costs about the same as the Sr2 desk (panel 0.85 ms per frame).

## Known gaps

- The Edo cab car (push-pull IC) still uses the Sr2 desk.
- Commuter stop marks: the core is being fixed in T19 so the distance always counts to the right formation mark.
- Key rebinding: Esc cannot be chosen as a new key in the capture (it cancels); "Reset all keys" brings it back to
  the pause action. Joystick buttons are not offered (keyboard only).
- Settings for resolution / display / quality still need a restart ("Apply and restart Rata").

## Feedback checklist (a few words each)

1. **Sm5 controller:** is one lever with 10 % steps right? Do K/M on the brake side help? Is the blended brake (EP +
   electric) easy to stop with, and does the holding brake departure feel natural?
2. **Sm5 desk:** can you read it at a glance (speed, JKV, BC, the TFT bar and info panel)? Anything missing?
3. **Commuter stops:** 14 stops in 34 min - fun or hectic? Can you find the formation marks (merkki 1 / 2 yks)?
4. **Service list:** is the grouping / filter clear, and the details box useful? Free run with any train OK?
5. **Settings / Keys:** did rebinding work, were conflicts clear? Camera options useful?
6. **Report card:** is the new scoring understandable (on-time arrivals, energy, coasting)? Too strict / too easy?
7. **Driving aids:** is the next-restriction line enough now that the brake cue is off by default?
8. **Departure times and doors:** does "lähtö" now always show at a stop, and do Q / E open the doors every time?
9. **Credits / Help:** is the new Sm5 help page enough to drive it the first time?
10. **Frame rate** on the VM and the T40 (F11), and anything that looks wrong in the cab or the world.
