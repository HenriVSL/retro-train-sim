# Rata M2 play-test (first drive from the cab)

Drive a real InterCity between Helsinki and Riihimäki from the Sr2 cab: signals, JKV, stops, timetable and a
report card at the end. Built 2026-11-25 for VM A. Screenshots: `shot_menu.png`, `shot_start_ic93.png` (this folder).

## Starting

On **VM A** (Windows 98), the share is `M:`:
- **In Windows:** Start > Run > `M:\dev\rata\play.bat` (or double-click `play.bat` in `M:\dev\rata`).
- **From the Mac:** `~/Documents/86box/samba/w98 start 'M:\dev\rata\play.bat'`
- Options pass through: `play.bat -window` (windowed), `play.bat -svc ic93` (skip the menu; `ic93`, `ic183`, `ic142`).
- So the other sessions leave VM A alone while you drive: `~/Documents/86box/samba/vmlock acquire user "rata play-test"`,
  then `vmlock release user` when you're done (or tell 86box-ba, 86box-d5 and 86box-4d).

Fullscreen 800x600 by default, about 60 fps. Esc = pause menu (continue / **help** / restart / end and show the report
card / menu / exit). F1 = key list, F12 = screenshot to `shots\`, F11 = fps counter. The log is `M:\dev\rata\rata.log`.

**New in M2.1 (T10):**
- **Help (Ohje)** in the main menu (also F1 there, and in the pause menu): Getting started, Controls, Signals, Speed
  signs, JKV and balises, Vigilance, Stops and doors, Scoring, The cab panel (with pictures). Left/Right = page,
  Up/Down = scroll.
- **Options (Asetukset)** in the main menu: resolution (the 16-bit modes your card lists among 800x600, 1024x768,
  1280x960, 1280x1024, 1400x1050, 1600x1200), fullscreen / windowed, graphics quality (low / high, for the coming 3D
  models), **JKV Helpful / Realistic** (Helpful = the JKV knows signal changes at once; Realistic = only at balises, as
  on the real railway), sound volume. Saved to `rata.ini`; resolution / display / quality need a restart ("Apply and
  restart Rata" does it). The 3D view uses the whole width, the desk scales with the screen (sharp x2 art from 1200 px
  wide). On the T40 choose 1400x1050.
- **Time x2 / x4 only on calm open line:** it drops back to x1 (with a message why) at a JKV target, a JKV warning, a
  signal that is not green, within 3 km of the next stop, and at any penalty or emergency. While x2 / x4 runs, the
  vigilance device is acknowledged for you (no more surprise vigilance brakes during a time skip). With the autopilot
  on (F9), x4 runs anywhere.
- **Messages explain** what happened, what to do and which key (e.g. "JKV braked: you were over the permitted speed
  (red LED). Slow down; it releases below the warning limit"). A new JKV target (OPASTIN, SEIS, VAIHDE, NOP.RAJ.,
  VARATTU) gets a one-line explanation when it appears.
- **New key map** (below). Space and V both acknowledge the vigilance device.

**New in M2.2 (T11, after play-test 2):**
- **3D models** (Options > Graphics quality: Low for the VM, High for the T40 / strong PCs): real trains instead of
  boxes for the other trains (Sr2 + double-deck coaches, Sm5 / Sm4 commuter units, Sm3 Pendolino, freight), 3D signals,
  catenary masts and portals, platform canopies, shelters and station buildings, houses / blocks / halls, bridges,
  level crossings, 3D trees on High.
- **The neighbouring tracks are drawn** (from the track data): yards, double and quadruple track, switches where tracks
  meet, wires on electrified tracks. Other-track signals stand beside their own track.
- **Tunnel fixed:** the Pasila station deck is open at both ends (it was a wall you drove through).
- **Driving aids** (Options > Driving aids, on by default): the last line of the info display shows the next speed
  restriction ("50 km/h 3.4 km"); from 1 km before the point where braking must start, "BRAKE in 600 m" counts down
  in the lower left of the view, then "BRAKE NOW (M)" blinks. Braking only with the power lever (Z) at speed gives a
  one-time tip: the electric brake is gentle at high speed, use the train brake (M) too.
- VM A at 800x600 Low: 53-57 fps average in the Helsinki yard, at Pasila, the Tikkurila approach and behind another
  train (was ~60 without the models and tracks).

**New in M3 (T14, after play-test 3):**
- **Flyovers are bridges now:** where a raised track crosses over ours (Kehärata north of Tikkurila ~18.5 km, the
  Lahti line at Kytömaa ~32 km; IC 142: ~39.5 and ~53 km) you drive under a deck with railings on columns that stand
  clear of every track; the old concrete walls are gone (walls of a ramp beside our track keep 2.5 m away).
- **Other trains you meet:** real oncoming trains of the same day (IC, Pendolino, commuter units) run on the other
  track at their timetable times, with head and tail lights and a roar when one passes you; trains stand parked at
  the Helsinki platforms and in the yards.
- **Outside views: F2** cycles Cab -> Chase (behind and above your loco) -> Side (beside it) -> Trackside (standing
  beside the line ahead while your train passes, then it moves on). Arrows orbit / zoom Chase and Side (Home resets),
  Up in Trackside moves the camera further ahead. The desk is hidden there; a small box shows speed, limit, JKV
  permitted speed and the next signal. All driving keys still work.
- **Trains (Junat)** in the main menu: every vehicle and train set on a turntable with its name in Finnish and
  English, length and a short description. Left/Right = next, Up/Down = zoom, Space = stop turning, L = lo / hi models.
- 9 services now (6 IC, 3 Sm5 commuter "K" trains; the Sm5 cab comes in the next build).

## Services

| Service | Route | Train |
|---|---|---|
| IC 93 | Helsinki 09:00 -> Riihimäki 09:50, stops Pasila, Tikkurila | Sr2 + 5 coaches, 363 t |
| IC 183 | Helsinki 20:00 -> Riihimäki 20:50, stops Pasila, Tikkurila | Sr2 + 7 coaches, 472 t (the heaviest) |
| IC 142 | Riihimäki 12:06 -> Helsinki 12:59, stops Tikkurila, Pasila | push-pull: Edo cab car in front, Sr2 at the back |
| Free run | the IC 142 path, no timetable | limits, signals and JKV only |

Real timetables and train compositions from 2026-11-24 (Fintraffic open data). After the service menu comes the
**JKV train data** screen (the values are pre-filled): just press **Enter**.

## Keys (rebindable in `rata.ini [controls]`)

**Start-up (at the departure platform).** The train is ready: pantograph up, main breaker closed, reverser
forward, lever at 0, doors closed, and the **train brake applied (0.6 bar)**.
1. Wait for the green **LÄHTÖ** lamp (conductor ready) and a proceed aspect on the exit signal ("Exit signal cleared").
2. **Release the train brake: `2`** (RUNNING) or `K` step by step. Traction is cut while the brake pipe is below
   4.5 bar, so give it a few seconds (white JJ needle back near 5 bar).
3. **Lever up with `A`** (each tap +10 %). If something blocks traction you get a "No traction: <reason>" message.
4. Leave on time: moving off before the departure time costs points.

| Use | Key | What |
|---|---|---|
| Power / e-brake | `A` / `Z` (hold repeats) | combined lever up / down in 10 % steps: + traction, - electric brake |
| | `X` | lever to 0 |
| Train brake | `K` / `M` (hold repeats) | valve less / more: RELEASE, RUNNING, LAP, service 0.4 ... 1.5 bar (M stops at full service) |
| | `1` / `2` / `3` | RELEASE (fast recharge, then go to 2) / RUNNING / LAP (hold) |
| | `Backspace` | EMERGENCY (`K` brings it back to full service) |
| Loco brake | `G` / `B` (hold) | independent loco brake apply / release |
| Doors | `Q` / `E` / `W` | open doors left / right, close (normally not needed: the conductor closes them; closing early costs points) |
| Electrics | `P` / `O` | pantograph up/down, main breaker (after a trip press `O` again) |
| | `F` / `R` | reverser forward / back (standstill, lever 0) |
| Safety | `Space` or `V` | vigilance acknowledge (any control change also counts) |
| | `J` (hold) | JKV acknowledge (releases a JKV emergency brake at standstill) |
| | `L` | ask traffic control for permission to pass a signal at Seis (only when stopped within 600 m of it, or after a SPAD stop; otherwise a message says why not) |
| Other | `H` / `N` | horn high / low |
| | `S` (hold) | sander |
| | `T` | time x1 / x2 / x4 (only on calm open line; vigilance is pressed for you meanwhile) |
| | `F9` | autopilot on/off (a lever or brake key takes over again) |

**Stopping at a station:** stop with the train front at the stop mark (P / 1-4 boards by train length; the info
display counts the metres down), then open the doors on the platform side (`Q` left / `E` right: the info display
shows `< vas` or `oik >`). The conductor closes them, LÄHTÖ lights up, the exit signal clears ~3 s before the
departure time.

## Signals and JKV

- **Signals:** Seis = red, Aja = green, Aja 35 = green + yellow (35 km/h through the diverging switches). Distant
  parts below: yellow = expect Seis, green = expect proceed. Passing Seis without permission = SPAD: emergency
  brake and the run ends.
- **Speedometer LEDs:** red = JKV permitted speed, yellow = JKV target speed. Stay under the red LED.
- **JKV unit** (right): the cause of the target (OPASTIN = Seis ahead, SEIS = within 200 m of it, VAIHDE = switch,
  NOP.RAJ. = speed restriction, VARATTU = occupied), `> NN` target speed, the red digits = metres to the target,
  `S NN` = permitted speed, then VAROITUS (warning beep, +3 km/h) / HALYTYS (alarm, +5) / JARRU (JKV service brake,
  +8, released when you are back under the limit) / HATAJARR (emergency).
- **After every stop the JKV assumes the next signal is at Seis** until it reads the next balise: the unit shows
  **ODOTTAA / BALIISI** (and a one-time message) while the signal you see is already clear. Creep towards the signal
  (max 35 km/h, 10 km/h within 200 m of it); the restriction lifts at the balise just before the signal.
- **Vigilance:** after 45 s without touching a control the TURVA lamp lights, then a buzzer, then an emergency brake.
  Press `Space` or `V`. At time x2 / x4 the game presses it for you.
- Below the gauges: the 12 lamps (PK main breaker open, VIRR. pantograph, EROTUS no line voltage, HÄTÄ emergency,
  LUISTO / LIUKU wheel slip / slide, HIEKKA sander, TURVA vigilance, OVET / OVI V / OVI O doors, LÄHTÖ ready).

## The report card (end of the service, or Esc > end)

Per stop: **stop accuracy** (within 0.5 m = 150 points ... 25 m = 10), **arrival time** vs the timetable (within 5 s
= 60), **comfort** over the last 200 m (deceleration, jerk, the final jolt; 50 max). Timing points passed within
+-60 s: 5 each. Best possible 910. Penalties: overspeed (limit + 2 km/h), JKV warning / alarm / brake / emergency
(2 / 10 / 50 / 150), SPAD (500, run ends), vigilance brake, emergency brake while moving, doors on the wrong side or
closed early, departing early, missed stop (300), re-stopping. Grade S (95 % and no penalties) / A / B / C / D / F.

## Known gaps

- **Sound:** included (generated, never heard by anyone yet): levels are guesses. Change the volume and the group
  gains in `rata.ini` `[sound]`, or start with `-nosound`. Tell us what is too loud, too quiet or annoying.
- No switch / buffer-stop models yet on the neighbouring tracks (the ballast and rails show where tracks meet); side
  tracks have wires but no masts of their own. High quality has not been measured on the T40 yet (tell us the fps).
- IC 142's Edo cab car uses the Sr2 desk.
- No night, weather or snow; the fog and sky are fixed.
- At the departure station the info display shows that station with a negative distance until you leave.
- Brake, adhesion and JKV margins are first estimates, waiting for your feel.

## Most useful feedback

1. **Driving feel:** acceleration, the lever steps, how the electric brake and the air brake work together.
2. **Brake feel:** delay of the train brake, how hard full service is, how easy it is to stop at the mark.
3. **JKV strictness:** too early / too late / too nagging? Is the after-stop creep (ODOTTAA BALIISI) clear?
4. **Panel readability:** can you read the speed, LEDs, gauges, JKV texts and the info display at a glance?
5. **Stop marks:** can you find them, and is the distance count-down enough?
6. **Timetable pressure:** too easy, too tight?
7. **Frame rate:** any stutter (F11 shows fps), and where.
8. **Help pages:** is anything unclear or missing for someone who is not a train expert?
9. **Messages and time x4:** do the pop-ups tell you enough? Does the drop back to x1 come at the right moments?
10. **T40 at 1400x1050:** does the desk look sharp and line up (needles, LEDs, lamps)?
11. **3D world (M2.2):** do the trains, signals and tracks look right? Frame rate on Low (VM) and High (T40)? Are the
    driving aids (next restriction, BRAKE countdown) helpful or too much?
12. **M3 (T14):** do the flyovers look right now? Do you see oncoming / parked trains, and does the passing roar
    fit? Are the F2 views useful while driving? Anything wrong in the Trains gallery?

A few words per point are enough; the log (`rata.log`) has the details of every run.
