# Rata: cab sound (T7, 2026-11-25)

Everything is generated (no recordings): `snd/gen_sounds.py` writes `data/snd/*.wav` (30 files, 0.87 MB, mono 16-bit,
deterministic); `win98/snd.cpp` mixes them with the engine's DirectSound voices (`engine/plat/e_audio`) through the
hook T6 left (`snd_init / snd_event / snd_frame / snd_pause / snd_shutdown`, called from `main.cpp` / `game.cpp`;
no other front-end file changed). Silent mode when DirectSound fails, with `[sound] enable=0` or `-nosound`.

```sh
/usr/bin/python3 -I snd/gen_sounds.py      # the WAVs (~2 s); args = only those sounds
/usr/bin/python3 -I snd/preview_mix.py     # Mac-side mix previews of a simcli IC 93 run -> snd/preview/*.wav (~10 s)
/usr/bin/python3 -I snd/spectro.py         # spectrogram PNGs of every WAV + preview -> snd/preview/spec/
```

## 1. Listening
You can't hear the VM from here, so the same mixing rules run on the Mac (`snd/preview_mix.py`, a line-by-line copy
of `snd_frame`; keep the two in step). Previews (22050 Hz mono, `snd/preview/`, each with a `_log.txt` of every
one-shot and loop start/stop):

| File | What |
|---|---|
| `ic93_1_pasila_arrival.wav` (74 s) | IC 93 autopilot: switches out of Helsinki, the tunnel (entry whump, roar), e-brake + air brake, stop at Pasila, compressor, doors open |
| `ic93_2_pasila_departure.wav` (53 s) | door beeps + close, conductor's chime, brake release hiss, horn high ("juna tulee", added), start: inverter steps |
| `ic93_3_high_speed.wav` (50 s) | 157 km/h open line: rolling, wind, rail joints at signals / switches / bridges, horn high + low (added), braking |
| `alerts_sampler.wav` (26 s) | standstill: breaker, compressor, horn high/low, JKV short beep, JKV alarm + intervention gong, vigilance buzzer, door beeps + close, chime |

Spectrograms (`snd/preview/spec/*.png`, log frequency 40 Hz..Nyquist, RMS strip on top) show e.g. the inverter's
stepped pitch during the departure. The autopilot never uses the horn, so the previews add it where a driver would.

## 2. Sounds (`data/snd/`)
Rates are chosen per sound (generated at 22050 Hz, decimated where the content allows): the AWE64's hardware
buffers are uploaded to the card when a voice is bound to a sound (~90 us per KB), so small buffers matter.
L = loop (seamless; rotated to start at a quiet zero crossing so a voice starts without a click), S = one-shot.

| File | Hz | s | Kind | Content | Pitch 1.0 = |
|---|---|---|---|---|---|
| trac_motor | 22050 | 1.0 | L | motor magnetic + gear-mesh whine (78 Hz electrical, 780 Hz gear) | 100 km/h |
| trac_inv | 11025 | 1.0 | L | GTO inverter carrier 450 Hz with sidebands | band start pitches below |
| aux_hum | 7350 | 1.0 | L | 25 kV/50 Hz transformer (100 Hz + harmonics) | |
| aux_blow | 7350 | 2.0 | L | cooling blowers | full load ~1.15 |
| roll_lo | 7350 | 3.0 | L | rolling rumble, bogie resonances | ~100 km/h |
| roll_hi | 11025 | 2.0 | L | wheel/rail roar | |
| wind | 7350 | 4.0 | L | wind with slow gusts | |
| squeal | 22050 | 1.0 | L | flange squeal (3.15 + 4.7 kHz wobbling) | |
| tunnel | 11025 | 2.0 | L | tunnel roar (comb-filtered rumble) | |
| lc_bell | 11025 | 1.0 | L | level-crossing bell, 2 strikes/s | |
| air_hiss | 22050 | 1.0 | L | compressed-air exhaust (driver's valve 1.0, BC release 0.72, BP charging 0.5, pantograph 0.9, sander 1.35) | |
| brk_grind | 11025 | 2.0 | L | friction brake rumble | |
| comp_loop | 11025 | 1.0 | L | main compressor running (48 Hz motor, 16 Hz pulsing) | |
| horn_hi / horn_lo | 22050 | 1.0 | L | Sr2 two-tone horn, two reeds each: 466/468 Hz and 370/371 Hz (a major third) | |
| jkv_alarm | 11025 | 1.0 | L | JKV continuous alarm: 1650/1390 Hz pulses, 4 per second | |
| vig_buzz | 11025 | 1.0 | L | vigilance (turvalaite) buzzer, raspy 150 Hz | |
| clack | 22050 | 0.14 | S | one wheelset over an insulated rail joint | |
| clack_sw | 22050 | 0.20 | S | over a switch frog / bridge expansion joint (heavier, metallic); at pitch 0.5 the "coming to a stand" bump | |
| emerg | 11025 | 2.6 | S | emergency brake: brake pipe vented at full bore | |
| comp_stop | 11025 | 1.6 | S | compressor run-down + unloader valve | |
| jkv_beep | 11025 | 0.5 | S | JKV short warning beep 1650 Hz (the core's SHORT beep lasts 0.5 s) | |
| jkv_brake | 11025 | 1.05 | S | JKV intervention gong (1100 -> 825 Hz) | |
| click | 22050 | 0.07 | S | cab control click (lever 1.0, brake valve 0.8, door button 0.85, reverser 0.62, compressor contactor 0.5) | |
| chime | 11025 | 1.6 | S | "ding-dong": the conductor's ready-to-depart signal | |
| mb_close | 11025 | 0.6 | S | main breaker clunk + transformer inrush (open/trip: pitch 1.3/1.25, quieter) | |
| panto | 22050 | 0.6 | S | pantograph head on the wire + a little arcing (fully lowered: pitch 0.72) | |
| door_beep | 7350 | 2.5 | S | door closing warning beeps from the coaches (muffled) | |
| door_close | 7350 | 1.4 | S | doors along the train shutting, staggered thuds (doors opening: pitch 1.12, quieter) | |
| tunnel_in | 7350 | 1.2 | S | pressure whump entering a tunnel above 50 km/h | |

## 3. What drives each sound (`snd_frame`, per rendered frame)
Each loop has a target volume and pitch from the state; the voice follows exponentially (tau up / down / pitch in
`kLoop[]`), starts when it reaches 0.008 (-42 dB) and stops after 0.3 s below 0.004. Volumes are linear amplitude
x the group gain x the master (`au_master`). `v` = speed km/h, `load` = max(te/280 kN, eb/150 kN), `pw` = pantograph
up + main breaker closed + line voltage, `lg` = loco gain (1 with the Sr2 in front; push-pull with the Edo cab car
leading: 1/(1 + (d-15)/30) by the loco's distance, IC 142 = 0.16).

| Loop | Volume | Pitch |
|---|---|---|
| inverter | 0.26 sqrt(load) x (1 - smoothstep 55..100 km/h) x lg | GTO steps: bands 0/5/12/22/35/52/75 km/h start at 0.55/0.62/0.70/0.77/0.85/0.93 and rise x1.35 across the band (drop at the next); above 75 km/h proportional |
| motor | 0.30 (0.15 + 0.85 sqrt(load)) x smoothstep 2..25 km/h x lg (0.15 = gear whine when coasting) | v/100 (0.1..2.2); +-4 % wobble at 5 Hz while the slip lamp is on |
| hum | pw (0.11 + 0.05 load) lg | 1 |
| blowers | pw (0.10 + 0.10 load_avg[5 s]) lg, tau 2 s / 2.5 s | 0.85 + 0.30 load_avg; spins up from 0.45, down to 0.35 |
| roll_lo | 0.42 (v/50)^0.7 (<= 1) x (0.85 + 0.15 v/160) x (1 + 0.8 tunnel) x (1 + 0.35 bridge) | (0.6 + 0.55 v/160) x (1 - 0.06 bridge) |
| roll_hi | 0.30 smoothstep 30..170 km/h x (1 + 0.5 tunnel) | 0.8 + 0.35 v/200 |
| wind | 0.30 (v/200)^2 x (1 + 0.3 tunnel) | 0.85 + 0.3 v/200 |
| tunnel | 0.40 tunnel x (v/70)^0.8 | 0.8 + 0.3 v/160 |
| squeal | 0.12 x sat((700 - R)/250) x smoothstep 8..20 x (1 - smoothstep 70..110) x slow flutter (R = `radius_m` at the front; our paths' tightest curve is 550 m, so it is rare and faint) | 1 |
| lc_bell | 0.22 x (1 - d/450)^1.5 for a crossing with a warning system (aux = 1) 0..450 m ahead, fading over 40 m behind (none on the current three paths) | 1 |
| exhaust | 0.40 x (sat((-dBP/dt - 0.02)/0.4))^0.7; emergency: 0.5 while BP > 0.2 bar | 1 .. 1.08 |
| release | loudest of: BC release 0.30 (-dBCloco/dt)^0.7 lg + 0.16 (-dBCtrain/dt)^0.7; BP charging 0.12 (dBP/dt)^0.7; pantograph moving 0.10 lg; sander 0.06 (dead bands 0.02..0.03 bar/s) | 0.72 / 0.5 / 0.9 / 1.35 |
| grind | 0.30 (air_brake_kn/250)^0.6 x smoothstep 0.5..12 km/h | 0.7 + 0.5 v/160 |
| compressor | 0.30 lg while `compressor`, tau 0.6 s / 0.12 s | spins up from 0.55 (tau 0.8 s) |
| horn_hi / horn_lo | 0.55 while `horn` = HIGH / LOW, attack 25 ms, release 70 ms | starts at 0.965 -> 1.0, release towards 0.975 |
| jkv_alarm | 0.35 while `jkv_beep` = CONT | 1 |
| vigilance | 0.30 while `vigil_level` = 2 (buzzer) | 1 |

Pressure derivatives are per sim second (time acceleration does not make the hiss louder), smoothed with 0.12 s.

**One-shots from events** (`snd_event`): MB_CLOSED mb_close 0.45; MB_OPENED / MB_TRIP mb_close 0.32 / 0.42 at
pitch 1.3 / 1.25; PANTO_UP panto 0.35; PANTO_DOWN panto 0.28 at 0.72 (all x max(lg, 0.3)); REVERSER click 0.45 at
0.62; EMERGENCY emerg 0.60; STOPPED (after > 3 km/h) clack_sw 0.22 at 0.5; JKV_INTERVENTION / JKV_EMERGENCY jkv_brake
0.40; JKV_PERMIT jkv_beep 0.18 at 1.25; DOORS_RELEASED click 0.35 at 0.85; DOORS_OPEN door_close 0.20 at 1.12;
DOORS_CLOSING door_beep 0.22; DOORS_CLOSED door_close 0.30; DEPART_READY chime 0.30.
**From state edges:** compressor on = contactor click 0.30 at 0.5, off = comp_stop 0.30; `jkv_beep` OFF -> SHORT =
jkv_beep 0.35; tunnel entry above 50 km/h = tunnel_in 0.5 x sat((v-50)/100 + 0.3); the driver's lever step / brake
valve position change = click 0.22 / 0.28 (not under the autopilot, which moves the lever continuously).

**Rail joints** (built per session from the path, `build_session`): insulated joints at every main / combined /
block signal (gain 0.42), switch tongue tips (0.26, pitch 1.15) and frogs (0.80, `clack_sw`; 17 / 25 / 34 m from the
tip by the diverging speed <= 35 / <= 60 / faster, before the tip for trailing switches), bridge ends (0.55,
`clack_sw` at 0.85) and level crossings (0.32). IC 93: 403 joints (98 signals, 71 switches, 80 bridges), mostly
welded rail in between. Every axle of the vehicles within ~70 m of the cab clacks when it crosses a joint: axles at
[overhang, +wheelbase, L - overhang - wheelbase, L - overhang] per vehicle (loco 2.6 + 2.8 m, coach 2.45 + 2.5 m),
gain 1/(1 + d/8 m) by the distance from the driver's ear (1.5 m behind the front), cut below 0.12 (10 axles for
Sr2 + Ed). Speed factor 0.2 + 0.8 v/100 (<= 1.1), +-6 % pitch and +-10 % level variation per joint/axle, the
frog's second axle of a pair x0.8. At most 4 clacks per frame; 3 voices each for `clack` and `clack_sw`, a clack
is skipped when its 3 are busy (quiet far axles at speed).

**Pause / session end:** `snd_pause(1)` stops every voice; loops fade back in at the next `snd_frame` (which is only
called while driving and not paused). After the service ends (`svc_result`), everything fades out over 4 s (the
report card follows at 5 s). A new session (other state pointer or the step counter going back) resets everything.

## 4. Tunables
- `rata.ini [sound]`: `enable` (0 = silent), `volume` (master 0..1, default 0.8), group gains 0..2 (default 1):
  `motor` (inverter, motor, hum, blowers, compressor), `rolling` (rolling, wind, tunnel, squeal, tunnel_in, stop
  bump), `air` (exhaust, release, grind, emergency), `alerts` (JKV, vigilance, chime, door beeps, crossing bell),
  `horn`, `clacks`, `cab` (breaker, pantograph, clicks, doors); `globalFocus` (1 = keep playing when the window loses
  focus). Switch `-nosound`.
- `win98/snd.cpp`: `kLoop[]` (group, taus, pan, start pitch), the curves in `snd_frame`, `kJointGain/Pitch/Snd`,
  `kInvV/kInvP` (inverter steps), `SND_CAB_BACK_MM`, `kWarm[]` (voice binding at boot, see 5).
- `snd/gen_sounds.py`: the sounds themselves (frequencies, filters, envelopes, rates). Re-run, no rebuild needed.

## 5. Performance and the voice budget (VM A: SB AWE64, 25 hardware buffers, 1 MB card memory)
- Each e_audio voice is a static DirectSound buffer bound to one sound; binding = create + fill + upload to the card
  (measured 4 ms for 44 KB, 12-16 ms for the first 132-176 KB versions: hitches on the first drive frame). So
  `snd_init` binds all 32 voices once at boot (`kWarm`, ~90 ms, 25 hardware + 7 software): every loop (air_hiss
  twice), clack x3, clack_sw x3 and the one-shots; only tunnel_in, lc_bell and jkv_alarm (18-22 KB, ~2 ms) re-bind a
  voice when used. e_audio evicts the free voice used longest ago, so the rare one-shots are warmed first. **Rule
  when adding a sound: distinct sounds + extra copies <= 32**, and keep rare ones small.
- `snd_frame` + `au_update`: **0.14-0.18 ms per frame** (prof section `snd` in the bench report); au_update ~30-60
  us average, 1-3 DirectSound calls per frame (SetVolume 26 us, SetFrequency 30 us). Benches (`-bench`, autopilot,
  no VNC): IC 93 Helsinki yard `-skip 100 -bench 60` **59.85 fps** (min 1 s 59.4; T6 without sound 57.4), Tikkurila
  approach `-skip 790 -bench 40` 59.7-59.8 (T6 59.5), open line 157 km/h `-skip 600` 59.2-59.8. With and without
  sound in the same session the numbers are within the run-to-run spread.
- No per-frame allocation; loops are tracked by handle (no `au_playing`), clack busy times from QPC.
- Diagnostics in `rata.log`: `snd: init/warm/session`, `snd: stat` every 60 s (voices, plays, active loops with
  volume), at exit `snd: plays` (count per sound), `loop_max_vol`, `stops`, `worst_us` per part, and `snd: slow
  play/stop/frame` lines (> 3 / 3 / 8 ms, at most 20-40 each).

## 6. Known issues / notes
- **timeGetTime and the Win16Mutex:** on Win98 `timeGetTime` thunks to 16-bit MMSYSTEM and waits for the
  Win16Mutex. With a VNC viewer connected and keys being injected (or agent98 busy with `w98 ps`), single calls took
  80 ms (seen in `snd: slow frame` lines). snd.cpp avoids its own calls, but e_audio calls it once per au_update and
  au_play. Real play (86Box window, no VNC) is not affected; a one-line engine change (e_audio: `plat_now_us()/1000`
  instead of `timeGetTime()`) would remove it - not done here (engine file, Ashfall's copy has the same).
- No passing-train whoosh: ghost trains (`sim_ghost`) run ahead of us on our own path, never past the cab.
- Level-crossing bells only for crossings with a warning system (`aux = 1`); the three current paths have none.
- Recorded or "real" Sr2 sounds would beat synthesis; the generators aim at a recognisable, unobtrusive character
  over a 50-minute run (welded rail = sparse clacks, quiet coasting, alerts short). Tune by ear in the VM.
