# Rata 1.1 play-test: Pendolino Sm3, the Lahti route, tilting

New in 1.1: the **Kerava - Lahti oikorata** (the direct high-speed line, 220 km/h) with real services of 24.11.2026,
the **Sm3 Pendolino** tilting train with its own cab, and InterCity trains to Lahti. Built 2026-11-29 (T21 data, T22
core, A7 desk art, T23 front end). Screenshots: `docs/shots_t23/` (cab at speed, a curve before / in it, side and
chase views, tilt failure, service list, help page, JKV screen, settings). The older guides
(`playtest/m3/PLAYTEST_M3.md` Sm5 + service list, `playtest/m2/PLAYTEST_M2.md` Sr2) still apply.

## Starting

- **VM A**: Start > Run > `M:\dev\rata\play.bat` (or `~/Documents/86box/samba/w98 start 'M:\dev\rata\play.bat'`).
  Please take the VM A lock while you drive: `~/Documents/86box/samba/vmlock acquire user "rata play-test"`,
  `vmlock release user` afterwards.
- **T40:** `C:\TRAIN\play.bat` (the main session copies the build).
- Skip the menus: `play.bat -svc s9` (S 9), `s115`, `s64`, `s72`, `ic5`, `ic8` (and the 1.0 ids).

Esc = pause menu, **F1 = key list for the train you drive**, F2 = camera, F11 = fps, F12 = screenshot. Log `rata.log`.

## What's new

**Service list:** 15 services in 4 groups by line and route, in this order:

| Group | Services | Train |
|---|---|---|
| InterCity Helsinki - Riihimäki | IC 80, 93, 142, 151, 86, 183 | Sr2 + coaches |
| Commuter K Helsinki - Kerava | K 9065, 9128, 9289 | Sm5 x1 / x2 |
| **Pendolino S Helsinki - Lahti** | **S 64** (LH 11:50 -> HKI), **S 9** (HKI 16:14 -> LH, 2 units, 320 m), **S 72** (LH 19:50), **S 115** (HKI 21:14) | **Sm3** |
| **InterCity Helsinki - Lahti** | **IC 5** (HKI 13:14 -> LH), **IC 8** (LH 15:50 -> HKI, push-pull) | Sr2 + coaches |

Filter tabs (Left/Right or Tab): **All / InterCity (both routes) / Commuter / Pendolino**. The list scrolls when it
does not fit ("more above / more below"). The details box says which cab you get.

**Sm3 Pendolino cab** (A7's desk from the real photos): JKV unit left, the yellow Parizzi info screen (clock, delay,
next stop, metres, door side, time, score; last line: brake handle JARRU n/7, PIDÄTYSJARRU, the next restriction or
the traction notch VETO n/8), the lever deck (reverser SUUNTA, speed selector = decoration, power lever AJO), kN and
kV dials, door lamps V A L O, the speedometer with the JKV LEDs, MR/BP and orange BC gauges, 16 lamps incl. **EP**,
**JKV**, **KALL.** (green: tilting on) and **K.VIKA** (amber: tilt fault), the brake handle knob (right) and the red
emergency button.

| Sm3 key | What |
|---|---|
| `A` / `Z` (hold repeats) | **traction handle** up / down, 8 notches. `A` with the brake on releases the brake first. `Z` only takes power off (it never brakes) |
| `X` | traction handle to 0 |
| `M` / `K` (hold repeats) | **brake handle** more / less, 7 EP steps (7 = full service ~0.9 m/s²). `M` also puts the traction handle to 0 |
| `2` (or `1`) | brake handle released (0) |
| `Backspace` | emergency brake; after the stop `K` or `2` releases it (the handle then stands at full service) |
| others | as on the Sm5: Q/E/W doors, Space/V vigilance, J JKV ack, L permission, H/N horn, P/O, F/R, T time, F9 autopilot |

Start: when LÄHTÖ is lit, the exit signal is green and it is time, press `A`: the holding brake lets go. From 200 km/h
full service needs 1.7 km: brake early.

**Tilting:** in canted curves above 70 km/h the car bodies lean inwards (up to 8°) and the Sm3 may run faster than a
normal train: the JKV (red LED) shows the **tilting speeds**, the lineside signs show the normal speeds - drive by
the JKV. KALL. = tilting speeds in use. The JKV train data screen has KR% 50 (tilting) by default.

**The cab view leans:** every train's cab view now rolls gently with the track cant in curves, and the Sm3's view leans
with its body tilt on top - the world tilts in the window like in a real Pendolino. In the chase / trackside views the
Sm3 car bodies lean into the curves. Settings > Camera > **Tilt camera with the train**: On (cant + tilt) / Pendolino
only / Off.

**Tilt failure (practice):** on the JKV train data screen of an Sm3, tick **"Practice: tilt system failed"**: the run
starts with K.VIKA lit and the normal train speeds (e.g. S 160 instead of 200 at the Lahti approach).

**Help:** new page **Sm3** (desk with 13 callouts, the two handles, EP brake, holding brake, tilting, what a tilt
failure does, the JKV data).

## Please check

1. **Drive S 9 or S 115 (HKI -> Lahti)** by hand: do the two handles feel right (A/Z traction notches, M/K brake steps,
   M cutting traction)? Is the F1 list clear? Can you stop at the marks at Pasila, Tikkurila and Lahti?
2. **Tilting view:** is the cab roll in curves nice or too much / too little? (Settings > Camera to compare; the cant
   share is `rata.ini [camera] cantRoll`, default 0.5.) Does it ever feel wrong on the Sr2 / Sm5?
3. **JKV-only speeds:** is it clear that the red LED (not the signs) gives the Sm3's speed? Pop-ups OK?
4. **Tilt failure practice:** does the K.VIKA start make sense? Is the timetable still possible?
5. **IC 5 / IC 8 to Lahti** (Sr2 at 160 km/h on the oikorata) and the **service list** with 15 entries: grouping,
   filters, scrolling.
6. fps on the T40 at your resolution in the Lahti curves (F11).

## Known gaps

- The track ribbon is drawn without cant: only the camera (cab) and the Sm3 bodies (outside views) lean; other
  trains in outside views stay level.
- No mid-run tilt failure yet (only the practice tick at the start).
- The real Sm3 power lever also has an electric-brake half (SÄHKÖJARRU); in Rata the brake handle blends the electric
  and EP brakes, so the lever only uses its traction half.
- `play.bat`'s comment still lists only the 1.0 service ids (kept unchanged until the release-1.0 merge); `-svc s9`
  etc. work.
