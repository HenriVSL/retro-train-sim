# Rata art (A1, A2, A4, A7): notes

Owner of `art/` and the generated `win98/art_rects.h`: the art tasks (A1 sheets, A2 x2 sheets + help pictures). Code
reads the header; never edit it by hand.

## Build

```sh
cd ~/Documents/86box/Shared/dev/rata
/usr/bin/python3 -I art/build_all.py      # ~7 s; prints an md5 per sheet (x1 and x2) + header
```
- Two passes (A2): x1 (`art/out`, `data/art`, header, `data/tex`, previews) then x2 (`art/out/x2`, `data/art/x2`).
  Layout and header values are computed in x1 units only; the x2 pass must produce the identical header text
  (build_all checks it, and that every x2 sheet is exactly 2x the x1 size).
- `/usr/bin/python3` (3.9) is the Python with Pillow on this Mac (in the user site; `common.py` adds that path back
  under `-I`). Homebrew `python3` has no Pillow.
- Fonts: macOS system TrueType fonts (Tahoma, Tahoma Bold, Arial Bold, Arial Narrow Bold, DIN Condensed Bold) from
  `/System/Library/Fonts/Supplemental`. Generation needs them; the outputs are plain files, so the game does not.
- Deterministic: running twice gives identical bytes (checked). Randomness only via `common.rng(name)`.

| Generator | Output |
|---|---|
| `gen_cab.py` | `panel.bmp`, `gauges.bmp`, `jkv.bmp` (layout constants at the top of the file) |
| `gen_fonts.py` | `font.bmp` (UI fonts) |
| `gen_signs.py` | `signs.bmp` (signs + sign fonts) |
| `gen_signals.py` | `signals.bmp` |
| `gen_world.py` | `world.bmp` + `data/tex/w_<name>.bmp` |
| `gen_help.py` | `help.bmp` (help page pictures, A2) + previews `help*.png`, `x1_vs_x2_speedo.png` |
| `gen_mockup.py` | `preview/mockup.png`, `preview/signs_composed.png` (built only from the sheets + header numbers) |
| `gen_sm5.py` (A4) | `panel_sm5.bmp` (Sm5 desk), `sm5.bmp` (Sm5 lamps, pointer, bar fills); `preview/mockup_sm5.png`, `panel_sm5.png`, `sm5.png` |
| `gen_sm3.py` (A7) | `panel_sm3.bmp` (Sm3 Pendolino desk), `sm3.bmp` (round lamps, lever handles, brake knob, kN needle + hub); `preview/mockup_sm3.png`, `panel_sm3.png`, `sm3.png` |
| `gen_menu.py` (A4) | `menu_service.bmp`, `menu_gallery.bmp` (menu backdrops); `preview/menus.png`, `menus_mock.png` |
| `common.py` | BMP writer, supersampled drawing (`SS`, scale-aware), 1-bit text, x2 glyphs (`glyph_scaled`), scaled pixel drawing (`PD`), 5x7 dot font, 128-cell packer, header writer |

## Where the files go (what the front end loads)

- **`data/art/<sheet>.bmp`**: `panel`, `gauges`, `jkv`, `font`, `signs`, `signals`, `world`, `help`, and (A4)
  `panel_sm5`, `sm5`, `menu_service`, `menu_gallery`, (A7) `panel_sm3`, `sm3` (copies of `art/out/`). A4 added sheets and header names only:
  every older sheet is byte-identical and every older header line is unchanged (new sections are appended).
- **`data/art/x2/<sheet>.bmp`** (A2): the same sheets drawn natively at 2x (see "x2 sheets" below).
  `sheet_load(&s, "art/gauges.bmp", IMG_KEYED)`; the panel has no key pixels (opaque).
- **`data/tex/w_<name>.bmp`**: every world texture as its own power-of-two file (engine `tex_get("w_ballast", ...)`),
  same pixels as in `world.bmp`.
- **`win98/art_rects.h`**: all rects, dial mappings, needle pivots, LED ring radii, lamp positions, glyph tables.
- Previews for review: `art/preview/*.png` (sheets on a checkerboard, cyan lines = 256 tile edges; key = checker),
  `mockup.png` = the whole 800x600 drive screen.

## Conventions

- 24-bit uncompressed bottom-up BMP, **RGB(255,0,255) = transparent**, hard 1-bit edges (anti-aliasing only inside
  opaque areas, never against the key; checked: no near-magenta pixels).
- Sheets are cut into 256x256 tiles from (0,0) (`ART_MAX_TILES` in `win98/art.h`). **Every sprite lies in one
  tile**, so it can be rotated (`spr_draw_rot`) or used in 3D. Exception: the 800x200 panel (draw with `tiles_draw`).
- A2: sheets are packed in **128x128 cells** (x1), so a sprite inside one cell is inside one 256 tile of the x2 sheet
  too. Glyph rects carry a 1-px key border (GPAD) so the native x2 glyph has room; `ART_FONT_*_CAP_TOP/_CAP_H` still
  give the ink box. Since A2 the x1 rect VALUES of gauges/jkv/font/signs/signals moved (pixels of every sprite are
  unchanged; panel.bmp and world.bmp are byte-identical to A1). Use the names, never literal numbers.
- World textures: power-of-two sized and aligned rects, so `sheet_extract_tex(x, y, w, h, w, h)` copies them 1:1.
- Glyphs: white. UI fonts carry a 1-px black outline (tint with the vertex colour: white takes the tint, the outline
  stays black). Sign fonts have no outline: tint black on white/orange signs, keep white on blue boards.
- 7-segment and dot-matrix cells are **opaque** with the display background colour and unlit segments/dots
  ("ghosts"); the same ghosts are baked into the panel windows, so the code just draws lit cells where needed.
- Signal glows (`ART_SIGNALS_GLOW_*`) have a black background, not keyed: draw them with additive blend.
- Dial angles: degrees, 0 = up, clockwise positive; `a = a0 + (v - v0) * (a1 - a0) / (v1 - v0)`;
  ring point `x = cx + r sin a, y = cy - r cos a`. Needle sprites point up; `ArtNeedle.px/py` = pivot.

## Panel map (800x200, at screen y 400; driver on the right like the Sr2)

| x | Module | Live parts drawn by the code |
|---|---|---|
| 6-146 top | info display (MICAS stand-in, our design) | amber `ART_FONT_UI` text, 5 lines: clock, train + delay, next stop, distance + arrival, reverser/JKV |
| 6-146 bottom | lever indicators AJO (controller), JV (brake valve T/A/P/J/H), VJ (loco brake) | `ART_GAUGES_HANDLE` |
| 150-342 | speedometer 0-260 km/h, 270 deg sweep, LED sockets every 5 km/h, digital window | needle, hub, red LED (permitted, inner ring r 78), yellow LED (target, outer ring r 86), 3 amber 7-seg cells |
| 348-388 | force indicator -300..+300 kN (LED column, 15 x 20 kN per side) | green traction / amber e-brake segments |
| 392-440 | line voltage 0-30 kV, green LED arc, red 25 kV mark | green LED dots, 1 per kV |
| 444-626 top | MR/BP gauge 0-10 bar (red needle PS = main reservoir, white JJ = brake pipe), BC gauge 0-6 bar | needles + hubs |
| 442-626 bottom | 12 lamps (off baked) | lit lamp sprites |
| 632-662 | red mushroom HÄTÄ (emergency), two knobs (decor) | - |
| 668-796 | JKV unit: 8x6 red dot-matrix text + 5-digit red 7-seg distance (metres) | dot cells, 7-seg cells |

Lamps (`enum ArtLampId`, our legends in Finnish): PK = main breaker open (red), VIRR. = pantograph up (green),
EROTUS = neutral section / no line voltage (amber), HÄTÄ = emergency brake (red), LUISTO = wheel slip (amber),
LIUKU = wheel slide (amber), HIEKKA = sander (amber), TURVA = vigilance (amber), OVET = doors not closed+locked (red),
OVI V / OVI O = left / right doors released (amber), LÄHTÖ = ready to depart (green).

JKV text suggestions (uppercase only; the dot font has A-Z ÄÖÅ 0-9 . - : / + % = ? ! < > ( ) , * #): row 0 cause
(`OPASTIN`, `SEIS`, `VAIHDE`, `NOP.RAJ.`, `VARATTU`), row 2 `TAV  80` (target km/h), alarms flashing; distance in
the 7-seg window.

## World scales (also in the header comments)

Ballast 4.8 m across x 2.4 m along (4 concrete sleepers at 0.6 m; rail head centres at u 0.334 / 0.666, gauge 1524 mm);
grass 8 m; platform top/edge 3.2 m (edge: kerb, white tactile strip); tunnel wall 4 m; crossing 3.2 m; road 6 m wide;
field 16 m; spruce ~8x16 m, pine ~9x18 m, birch ~7x14 m billboards; lattice catenary mast ~0.5x8 m + cantilever
~3.5x0.9 m; forest wall 64x16 m per repeat; girder 16x4 m per repeat; noise wall 8x2 m; platform side 6.4x1.6 m;
station building ~24x12 m, house ~10x10 m, shed ~14x14 m, 7-storey block ~40x40 m, industrial hall ~40x20 m,
shelter ~8x4 m; ghost train side ~26x4.2 m per car (generic white/green VR-style livery), front ~3.2x4.2 m;
tunnel portal ~12x12 m. Snow variants: not done (optional later).

Signs (real sizes, RATO 17): T-101 disc 0.64 m (or 0.40), T-102 triangle ~0.7 m, T-109 plate ~0.7x0.25 m,
T-164 ~0.6 m square, T-166 ~0.3x2.2 m board, stop marks ~0.3x0.9 m, km plate ~0.4x0.25 m; post `ART_WORLD_POLE`.
Signal heads ~0.6 m wide (MAIN 30x70 px sprite = ~0.6x1.4 m), bottom ~4.8 m above the rail.

## Guesses and open points

Sources: the Sr2 desk photo (vaunut.org 5062, docs/research/CAB.md), RATO 17 sign drawings on Wikimedia Commons
(T-101, T-102, T-115, T-164, T-166, T-270..272 files listed on the OSM wiki page "Fi:OpenRailwayMap/Tagging in
Finland"), and a lineside photo (Commons `Suojastusopastin_Km547.jpg`: speed sign + km post).

- **T-101 / T-102 digits black**, red rim, white face: photos show black digits; the Commons RATO 17 drawing shows red
  digits. Change `tint` in the front end if red is wanted.
- **T-165** drawn as the T-164 orange board with a black diagonal stripe (`ART_SIGNS_T165_STRIPE` overlay). The Commons
  file with the stripe is named "Liikennepaikan vaihtotyön raja", so the real T-165 may differ. Unverified.
- **T-166** is a narrow **blue** board with the stop name in white letters stacked vertically (RATO 17 drawing), not a
  white board as the brief said. The horizontal platform name board (`ART_SIGNS_STATION_BOARD`, blue with a white rim)
  is our design.
- **General warning sign** (yleinen varoitusmerkki): design unknown; drawn as a white board with a black "V" (old
  whistle-sign idea). Replace when known.
- **km post**: white plate with black border and digits (photo); real plates may be vertical on some lines.
- **Signals**: black heads, main lamps green/red/yellow top to bottom (RULES A1); distant lamps of the combined and
  distant heads placed diagonally (green upper-left, yellow lower-right) - a guess, like the distant colours in
  `rt_signal_lamps`. Head outlines generic.
- **Gauges**: ranges per the art contract; MR green band 8-10 bar, BP red mark at 5.0 bar, BC amber band 3.5-4.5 bar
  (guesses). Speedometer sweep 270 deg (the photo suggests ~280-300); LED sockets every 5 km/h (real LED pitch unknown);
  red inner = permitted, yellow outer = target per RULES B2.
- **Force bar** scale (15 x 20 kN per side) and **voltage arc** (0-30 kV, 1 LED/kV) are stylised from the photo.
- **JKV unit**: 6 text rows x 8 columns (real ~8 rows), red text as in the photo, side keys decorative, bottom key labels
  (KUIT = kuittaus, TIED = tiedot) ours; brand logo replaced by "JKV".
- **Info display, lever indicators, lamp set and legends** are our designs for readability (the real desk's switch
  positions are unknown, CAB.md section 3).
- **Desk colour**: the real Sr2 fascia is mid warm grey with a dark blue-grey controller console; as briefed we used
  dark blue-grey for the whole desk (instruments read better). Change `DESK_*` / `MODULE` in `gen_cab.py` if wanted.
- Edo cab: same panel can be reused (no separate art).
- The mock-up's 3D view is a crude software render without mipmaps (looks noisier than D3D will).

## x2 sheets (A2)

`data/art/x2/<sheet>.bmp` = every sheet redrawn by the same generators at scale 2 (vector parts supersampled at 2x,
TrueType text at 2x size, noise textures at 2x resolution; nothing is upscaled). **Every value in `art_rects.h` times
2 addresses the same sprite in the x2 sheet**: rects, glyph x/y/w/h/ox/oy/adv, line/ascent/cap, needle pivots, dial
centres, LED/arc radii, lamp and callout points, lever y values, 7-seg pitches. Dial value/angle ranges stay.
Front end: use x2 when the screen is >= 1200 px wide (T10 `sheet_load_ui`).

| Sheet | x1 | x2 | x2 tiles |
|---|---|---|---|
| panel | 800x200 | 1600x400 | 14 (tiles_draw) |
| gauges | 512x512 | 1024x1024 | 16 |
| jkv | 512x256 | 1024x512 | 8 |
| font | 512x256 | 1024x512 | 8 |
| signs | 512x384 | 1024x768 | 12 |
| signals | 256x256 | 512x512 | 4 |
| help | 1024x512 | 2048x1024 | 32 |
| world | 1024x768 | 2048x1536 | **48** (more than ART_MAX_TILES 32: load it only if the limit is raised, or keep x1 for 3D) |

- **Spanning 256 tiles at x2** (x1 sprite over 128 px): `ART_GAUGES_SPEEDO_FACE`, `_FACE_FORCE`, `_FACE_VOLT`,
  `ART_JKV_FACE` (optional sprites, baked into the panel anyway; draw with `tiles_draw_rect`), `ART_HELP_JKV`,
  `_BALISE`, `_BALISE_INFO`, `_STOP_MARKS` (2D pictures), every world texture/billboard over 128 px (extracted with
  `sheet_extract_tex`, which clamps to 256: at x2 those come out at x1 resolution unless the clamp is lifted for
  cards that take 512; the <= 128 ones gain the full 2x).
- **Split for x2 (new names, A2)**: `ART_SIGNS_STATION_BOARD_L/_R` (120x44 each) and `ART_SIGNS_T166_TOP/_BOT`
  (32x112 each). Each half lies in one x2 tile, so a 3D sign can be two quads at x2; at x1 the whole rects still work.
- Fonts: UI fonts at x2 are anti-aliased white inside a 2-px hard black outline (tint as before); sign fonts are
  1-bit hinted. A few glyphs are 1 px off their exact 2x spot (hinting); `x` (multiply sign) loses a little outline.
- JKV dot matrix at x2: round LED dots in the same 2-px grid; 7-seg cells re-drawn at 2x.
- Check script used during A2: every header sprite compared x1 vs x2/2 (masks agree; no opaque pixel outside the 2x
  rects; no near-key colours).

## Help pictures (A2, `help.bmp`)

Opaque cards are drawn as they are; keycaps, badges and `ART_HELP_VIGIL` are keyed. Sizes are readable at 800x600
1:1 (signal cards 60x124, sign cards 124x124, scenes 252x124, JKV picture 392x216).

| Name | Picture | Suggested caption / text |
|---|---|---|
| `ART_HELP_SIG_SEIS` | main signal, red | **Seis** (stop): do not pass. Dark or unclear signal = Seis. |
| `ART_HELP_SIG_AJA35` | main, green + yellow | **Aja 35**: proceed; from the first switch max 35 km/h (or what the JKV shows). |
| `ART_HELP_SIG_AJA` | main, green | **Aja**: proceed at line speed. |
| `ART_HELP_SIG_ODOTA_SEIS` | distant, yellow (lower right) | **Odota seis**: the next main signal shows Seis - start braking. |
| `ART_HELP_SIG_ODOTA_AJA35` | distant, green + yellow (diagonal) | **Odota aja 35**: the next signal shows Aja 35 - be at 35 km/h at the switch. |
| `ART_HELP_SIG_ODOTA_AJA` | distant, green (upper left) | **Odota aja**: the next signal shows proceed. |
| `ART_HELP_SIG_AJA_ODOTA_SEIS` | combined: green + distant yellow | **Aja, odota seis**: pass this one; the next is at Seis. |
| `ART_HELP_SIG_AJA35_ODOTA_AJA` | combined: green + yellow + distant green | **Aja 35, odota aja**: 35 here, the next shows proceed. Upper lamps = this signal, lower lamps = the next one. |
| `ART_HELP_SIGN_T101` | T-101 "8" on a post | Speed sign: the number x 10 km/h applies from the sign (8 = 80 km/h). |
| `ART_HELP_SIGN_T102_T109` | T-102 "8" + T-109 "800" | Advance sign: an 80 km/h limit is coming; the plate says it is 800 m ahead. Brake in time. |
| `ART_HELP_BALISE` | driver's view, two yellow boxes between the rails (arrow) | A balise group (baliisi): the track tells the train what is ahead. |
| `ART_HELP_BALISE_INFO` | train over balises, waves to the antenna, bubble: red signal, "8", "1250 m" | When the antenna passes a balise group, the JKV learns the next signal, speed limits and distances. Between groups it does not see changes (after a stop it assumes Seis: "ODOTTAA BALIISI"). |
| `ART_HELP_JKV` | speedometer + JKV unit with callouts 1-7 (list below) | The JKV (train protection) watches your speed. |
| `ART_HELP_STOP_MARKS` | plan view: platform marks 1 2 3 4, train nose at 2 | Stop with the cab at the mark of your train length (1 = up to 100 m, 2 = 200 m, ...; P = stop here on short platforms). |
| `ART_HELP_VIGIL` | lit TURVA lamp + buzzer | Vigilance (turvalaite): when the lamp flashes and the buzzer sounds, press Space or V; otherwise the train brakes. Any control action also resets it. |
| `ART_HELP_KEY_<K>` | keycaps A Z X K M G B Q E W V H N J P O F R S L T 1 2 3 UP DOWN LEFT RIGHT ESC F1 F9 F11 F12 ENTER BACKSPACE SPACE | key icons (use the current binding's name when rebound) |
| `ART_HELP_BADGE[n-1]` | yellow numbered badges 1-20 | callout numbers |

**JKV picture callouts** (`ART_HELP_JKV`; example: 142 km/h, permitted 160, speed limit 80 km/h in 1250 m):
1. needle and digital number: your speed (km/h)
2. red LED: permitted speed now - go over it and the JKV warns, then brakes
3. yellow LED: target speed ahead (here 80 km/h)
4. cause of the target: OPASTIN / SEIS (signal at stop), VAIHDE (switch), NOP.RAJ. (speed limit), VARATTU (occupied track)
5. target speed ("> 80" = 80 km/h)
6. permitted speed ("S 160")
7. distance to the target point in metres

**Cab panel callouts** (`ART_HELP_PANEL_CALLOUT[n-1]`, panel coordinates; draw the panel live or as a demo and put
`ART_HELP_BADGE[n-1]` centred on each point; preview `art/preview/help_panel.png`):
1. info display: clock, delay (+ late / - early), next stop, distance to it and the door side, arrival time, score
2. AJO: traction / electric brake lever (A more, Z less, X to 0); up = power (VETO), down = electric brake (SJ)
3. JV: train brake valve (K less, M more; 1 release, 2 running, 3 lap; Backspace emergency); marks T release,
   A running, P lap, J service, H emergency
4. VJ: loco brake (G off, B on): brakes the locomotive only
5. speedometer: needle = speed; red LED = permitted speed, yellow LED = target speed (JKV)
6. digital speed (km/h)
7. force: green up = traction, amber down = electric brake (kN)
8. line voltage (kV): about 25 kV when the pantograph is up and the main breaker is on
9. pressure: red needle PS = main reservoir, white JJ = brake pipe (5 bar = brakes released)
10. brake cylinder pressure JS (0 = no brake)
11. warning lamps (list below; draw each with `ART_GAUGES_LAMP_ON[i]` next to its text)
12. emergency brake button HÄTÄ (Backspace)
13. JKV unit: cause, target speed, permitted speed, distance (see the JKV page)

**Lamp list** (index = `ArtLampId`, lamp sprite `ART_GAUGES_LAMP_ON[i]`):
PK = main breaker OPEN: no power (O closes it) / VIRR. = pantograph up (P) / EROTUS = no line voltage or neutral
section: coast through / HÄTÄ = emergency brake on (stop, then release) / LUISTO = wheel slip while powering: less
power, sand (S) / LIUKU = wheel slide while braking: brake less / HIEKKA = sander on (S) / TURVA = vigilance: press
Space or V now / OVET = doors not closed and locked: you cannot depart / OVI V = left doors released or open (Q) /
OVI O = right doors released or open (E) / LÄHTÖ = conductor: ready to depart.

## Sm5 desk (A4, `panel_sm5.bmp` + `sm5.bmp`)

### Research (2026-11-28)
Photos looked at (copies in the A4 scratchpad `sm5ref/`, not kept in the project):
1. Commons `File:Sm5 ohjaamo.JPG` (Otto Karikoski, 2012-08-11, 3072x2087; "Driver's cab of class Sm5 EMU"): the whole
   upper desk panel, sharp. THE key photo.
2. Commons `File:Sm5 ohjaamo vuonna 2023.jpg` (Eelis Linturi, Kerava, summer 2023, 809x448): same desk 11 years later,
   wider view incl. the desk top, both control clusters and the controller.

Labels: **[SEEN]** visible in those photos, **[GUESS]** ours.
- **[SEEN]** Central driver position (desk symmetric about the seat). Anthracite / slate-grey desk, light-grey hood
  edge on top, instruments recessed in black bezels.
- **[SEEN]** Upper panel left to right: JKV unit -> column of 4 lit square push-buttons -> analogue speedometer in a
  square black bezel -> 4 more buttons -> two small round gauges above two edgewise meters -> Stadler colour TFT.
- **[SEEN]** JKV unit = an **EKE "TDR"** unit, not the Sr2 one: black housing, one tall red LED text display (rows
  `VAR.NOP`, `NOPEUS 0 KM/H`, `TAV.NOP KM/H`, `SAL.NOP KM/H`, date, time), 8 dark-red keys down each side, a key row at
  the bottom. Ours: a variant face with the **same grid as the Sr2 JKV** (8x6 dot cells + 5-digit 7-seg in one red
  display) so the front end's JKV code is reused; the real unit shows values as text rows and has no 7-seg window
  **[GUESS/ours]**. "EKE TDR" logo replaced by "JKV".
- **[SEEN]** Speedometer (EKE): black face, white ticks every 5 km/h, numbers every 20, **0-260 km/h**, 0 at lower left,
  260 at lower right (~270 deg), white needle, "km/h" under the top. Matches the Sr2 dial logic, so ours keeps the
  Sr2 geometry. Not resolvable: LED rings and a digital window; our red/yellow JKV LED rings, the amber digital speed
  and the red 160 km/h mark are **[GUESS/ours]** (the real desk shows permitted/target speeds on the JKV text rows).
- **[SEEN]** Round gauges: left 0-6 bar, one needle (brake cylinder); right 0-~12 bar ("10", "12" legible), two needles
  white + red. Ours: left = BC (JS), right = MR (red, PS) + BP (white, JJ) 0-12 bar. Needle assignment, the MR green
  band 8.5-10 bar and the BC amber band are **[GUESS]**.
- **[SEEN]** Edgewise meters: left "V"/kV, scale 0-30 with a green band ~20-29 and a yellow pointer near 27 (line
  voltage); right "%", scale 50 / 0 / 50 (ends ~100), green upper half, red lower half, yellow pointer at 0. Ours: kV
  pointer = line voltage; **% pointer = the combined controller position** (-100 % full brake .. +100 % full
  traction): the real meter's exact quantity (demand vs achieved effort) is **[GUESS]**.
- **[SEEN]** Button columns: left = red (symbol), red "SIFA" (vigilance, Stadler's German legend), red (symbol),
  **yellow door-left (arrow + bar)**; right = orange, red warning triangle, red door symbol, **yellow door-right**.
  Only SIFA and the door arrows are readable; our legends JKV / TURVA / HÄTÄ / OVI V and EP / PK / OVET / OVI O and the
  6 lamps under the gauges (VIRR., EROTUS, LUISTO, LIUKU, HIEKKA, LÄHTÖ) are **[GUESS/ours]** (same lamp meanings as
  the Sr2 desk, plus EP and JKV).
- **[SEEN]** TFT ("Pääkuva" main screen): light-grey screen, bar charts (line voltage "27.0" kV, a "Veto-/jarruvoima"
  chart -100..100, a third bar ~120 = battery voltage?), an arc speed gauge with a digital "0 km/h", green status chips
  ("PER ON"), icon soft keys on top, number keys 1-0 below, screen labels Jarrutesti, Junan päänäkymä, Vetovoima, Jarrut,
  Ilmastointi. Ours: the traction/brake chart (light blue fill as in the photo; **orange brake fill [GUESS]**), icon
  keys, number keys and labels as decor, and a **dark info panel [ours]** where the photo has the speed arc, so the
  Sr2's amber info text is reused unchanged and stays readable. Stadler logo omitted.
- **[SEEN]** Below the speedometer: a white strip, a JKV operating panel (lamps labelled roughly SEIS OHITUS, NOPEUDEN
  KOHOTUS, JARRUJEN IRROTUS, VAIHTOTYÖ, knobs VALO / ÄÄNI, numeric keypad). Not on our strip except two knobs (decor).
- **[SEEN]** Desk top: the **combined power/brake controller is to the driver's RIGHT** (ball-knob lever in a long
  slot; a smaller keyed lever, probably the direction switch, left of it), coloured square push-buttons and rotary
  switches on the left desk wing, a gooseneck radio microphone. The brief's "controller on the left" does not match
  these photos. The emergency button was not visible (none baked; use the HÄTÄ lamp).

### Panel map (800x200, at screen y 400)

| x | Module | Live parts drawn by the code |
|---|---|---|
| 5-133 | JKV unit (`ART_PANEL_SM5_JKV`): text grid + 7-seg at the Sr2 offsets | dot cells from `ART_PANEL_SM5_JKV_TEXT`, red 7-seg from `ART_PANEL_SM5_JKV_SEG_CELL0` |
| 137-171 | lamps JKV, TURVA, HÄTÄ, OVI V | `ART_SM5_LAMP_ON[i]` at `ART_PANEL_SM5_LAMP_AT[i]` |
| 173-365 | speedometer 0-260, Sr2 geometry (`ART_DIAL_SPEEDO_SM5`, LED radii 78/86, 5 km/h step) | Sr2 needle + hub, red/yellow LEDs, 3 amber 7-seg cells at `ART_PANEL_SM5_SPEEDO_DIGI_CELL0` |
| 367-401 | lamps EP, PK, OVET, OVI O | as above |
| 406-494 top | BC gauge 0-6 bar (`ART_DIAL_BC_SM5`) | white needle + small hub |
| 498-586 top | MR/BP gauge 0-12 bar (`ART_DIAL_MRBP_SM5`) | red needle PS, white needle JJ, small hub |
| 406-442 bottom | line voltage edgewise meter 0-30 kV | `ART_SM5_POINTER` centred at (`ART_PANEL_SM5_KV_X`, y from `ART_SM5_KV_Y0/_Y1`) |
| 446-482 bottom | controller position (% meter, -100..+100) | `ART_SM5_POINTER` at (`ART_PANEL_SM5_LEVER_X`, y from `ART_SM5_LEVER_Y_P100/_ZERO/_M100`) |
| 488-560 bottom | lamps VIRR., EROTUS / LUISTO, LIUKU / HIEKKA, LÄHTÖ (2x3) | lit lamps |
| 566-582 | knobs VALO, ÄÄNI (decor) | - |
| 590-796 | TFT: traction/brake bar (`ART_PANEL_SM5_BAR`, +100 top, zero `ART_PANEL_SM5_BAR_ZERO_Y`), info panel (`ART_PANEL_SM5_INFO`, 7 lines) | `ART_SM5_FILL_TRACTION` / `_BRAKE` stretched (`spr_draw_sized`), amber `ART_FONT_UI` text (`ART_SM5_INFO_TINT`) |

Lamp index: 0-11 = `enum ArtLampId` (the Sr2 meanings, so the lamp-state code is shared), 12 = `ART_LAMP_SM5_EP`
(EP brake active, orange), 13 = `ART_LAMP_SM5_JKV` (JKV intervention / fault, red); `ART_LAMP_SM5_COUNT` 14.
Door lamps show an arrow + bar (as on the real yellow buttons) and the side letter V / O.
x2: `data/art/x2/panel_sm5.bmp` 1600x400 (14 tiles, like panel.bmp; load one desk at a time), `sm5.bmp` 1024x256.
Mock-up: `art/preview/mockup_sm5.png` (R train braking for Tikkurila: 68 km/h, permitted 80, target 35 "VAIHDE"
in 640 m, controller -40 %, brake bar 40 %, BC 1.6 bar, EP + VIRR lit).

## Menu backdrops (A4, `menu_service.bmp`, `menu_gallery.bmp`)

640x480 opaque pictures (x2 1280x960), drawn stretched over the whole UI screen (`tiles_draw_rect(ts, 0, 0, 640,
480, 0, 0, 800, g_uiH)`; at 5:4 stretch 6 % or scale to cover and crop the sides). Not 800x600: its x2 would be
1600x1200 = 35 tiles (> `ART_MAX_TILES` 32); 640x480 = 6 tiles, x2 = 20 tiles, and soft scenery takes the 1.25x
bilinear stretch well. No text baked (only the scenic "Tikkurila" board).
- **Service select** (`menu_service`): a commuter platform at dusk seen along the platform: canopy with lights, blue
  name board, two tracks with catenary, suburb skyline with lit windows, a far train's headlights. The left part is
  darker and calm: `ART_MENU_SERVICE_CALM` (16, 64, 372x392 in backdrop pixels) is the suggested list panel.
- **Gallery** (`menu_gallery`): a brick depot hall at night (6 numbered stalls, roof trusses, 3 lamps with light
  cones) with a **turntable** in a spotlight; stand the rotating model on its centre `ART_MENU_GALLERY_STAGE_C`
  (320, 352), ellipse radii `ART_MENU_GALLERY_STAGE_RX/_RY` (236/62), floor horizon `ART_MENU_GALLERY_HORIZON_Y` 262.
- Backdrop pixels x 1.25 = UI units at 4:3. Previews: `art/preview/menus.png` (both, with the CALM rect and the stage
  centre marked), `art/preview/menus_mock.png` (stretched to 800x600 with a sample list / caption in the UI fonts).
- Style: stylised flat shapes + light noise and vignette; the platform layout (canopy, tactile strip, name board) is
  generic Finnish, not a survey of the real Tikkurila.

## Sm3 desk (A7, `panel_sm3.bmp` + `sm3.bmp`)

### CONTROL LAYOUT (for T22 / T23): separate traction and brake handles

**The real Sm3 desk has SEPARATE traction and brake controls, not one combined controller** (both photos below,
[SEEN]):
- **Left hand, lever deck left of the writing table:** a **power / electric-brake lever** (black T-handle) whose green
  gate reads **VETO** (forward = traction) - **0** (middle notch) - **SÄHKÖJARRU** (back = electric brake). Next to it
  a grey **speed selector** lever (gate "NOPEUS", notches 0 ... ; cruise set speed) and the grey **reverser**
  (ETEEN / 0 / TAAKSE).
- **Right hand:** a separate **automatic brake valve** (black ball knob on a chrome stem in a slot under the right-hand
  lamp panel) and the **red emergency mushroom** at the far right.
- So `RT_CTRL_DUAL` (A/Z traction handle, K/M brake handle, Backspace emergency) is right. The real power lever also
  gives the electric brake when pulled back; the dual mode's blended brake handle (e-brake first, EP fills in) is a
  fair simplification of "SÄHKÖJARRU + brake valve". The art draws the power lever over its full gate
  (+1 VETO .. 0 .. -1 SJ); the dual mode uses only 0..+1 (8 notch ticks = `RT_DUAL_TRAC_NOTCHES`), the brake valve
  0..1 (7 steps = `RT_DUAL_BRAKE_STEPS`) + emergency.

### Research (2026-11-28)
Photos looked at (copies in the A7 scratchpad `sm3ref/`, not kept in the project):
1. Commons `File:Sm3 cockpit.jpg` (SignalPAD via Flickr, 2009-05-22, 2048x1536; night shot): close view of the left
   half: EKE TDR, the Parizzi screen with a fault page ("PÄÄKATKAISIJA"), the lever deck (gates readable), switch rows.
   https://commons.wikimedia.org/wiki/File:Sm3_cockpit.jpg
2. Commons `File:Sm3 cockpit2.jpg` (SignalPAD, 2009-05-22, 3072x2304; depot, lit): THE key photo: whole desk from
   the left, seat, levers, all instruments, the right panel with brake valve and emergency button.
   https://commons.wikimedia.org/wiki/File:Sm3_cockpit2.jpg
No other usable Sm3 cab photo was found (web searches: Sm3 ohjaamo, Pendolino cab, ETR 460 cabina). Fine labels are
mostly not resolvable; colours and layout are.

Labels: **[SEEN]** visible in those photos, **[GUESS]** ours.
- **[SEEN]** Desk: mid-grey plastic, instruments on **black panels**; the driver's seat stands in front of the
  writing table (centre-right of the cab), traction levers at the left hand, brake valve at the right hand. Exact seat
  position against the cab centre line **[GUESS]** (photo from the left).
- **[SEEN]** Left to right on the upper desk: **EKE TDR** JKV unit (same unit as the Sm5: red LED text, red keys both
  sides) -> **Parizzi** monochrome screen (yellow text and train diagram on blue-grey, yellow keys above, right and
  F1-F10 below; header "Sm3 PENDOLINO") -> black panel: small "V" dial (0-200, battery?), **big kN dial** (0 at the
  top with an orange mark, 100-300 to the left, 100-400 to the right), red lamp, **kV dial** (~20/25/29 legible, red
  zones, pantograph symbol), a row of four round lamps **V (yellow) A (red) L (yellow) O (yellow)**, small 7-seg
  windows -> **EKE speedometer** in a square bezel -> red 7-seg display with 4 arrow keys -> right panel.
- **[SEEN]** Speedometer: dark face, white ticks, numbers every 20 from 20 to 260 (**0-260 km/h**, same range as the
  Sr2/Sm5 dials, so the Sr2 geometry is kept), "km/h", a red LED at 0 and **red + yellow legends** at the lower right,
  i.e. the dial has the JKV permitted / target LED rings. Legend texts unreadable; ours "SALL." / "TAV." **[GUESS]**.
  The amber digital window inside the dial and the red 220 km/h mark are **[ours]**.
- **[SEEN]** Right panel: MR/BP gauge **0-12 bar, two needles (red + white)**, BC gauge with an **orange-brown face,
  0-10 bar**, one needle; below them a 2x6 grid of round lamps (mostly red, some amber) with green legends, three
  yellow lamps and a rotary switch at the right, the ball brake valve, a small panel and the red mushroom.
- **[GUESS]** Lamp meanings: legends are unreadable, so our grid uses the shared set: PK, VIRR., EROTUS, HÄTÄ,
  LUISTO, LIUKU / HIEKKA, TURVA, EP, JKV, **KALL.** (tilt active, green), **K.VIKA** (tilt fault / tilt off, amber).
  The real V A L O row is read as door lamps: V = left doors (OVI_V), A = doors open (OVET, "auki"), L = LÄHTÖ
  (we made it green; real yellow, maybe "lukittu"), O = right doors (OVI_O).
- **[SEEN]** Lever deck: black plate, **green gate graphics** with tabs per notch; labels ETEEN/TAAKSE, NOPEUS, VETO,
  0, SÄHKÖJARRU legible. NOPEUS notch numbers (0, 2, ...?) not legible: ours 0 .. M with 3 blank ticks **[GUESS]**.
- **[GUESS]** Brake valve positions: the real slot runs roughly parallel to the desk edge (drawn horizontal); marks
  0 (released / running), 6 step ticks, T (full service), H (emergency, red) are ours.
- Not on our panel: lower switch rows (MERKKIVALOJEN KOESTUS, TUULILASIN LÄMMITYS, PEILIT ..., white rocker
  switches), the radio handset, VIRTA-AVAIN key, PÄÄKATKAISIJA red button + VIRROITIN ALAS/YLÖS switches (left deck),
  the small V dial, the red 7-seg display, the right switch strip.

### Panel map (800x200, at screen y 400)

| x | Module | Live parts drawn by the code |
|---|---|---|
| 5-133 | JKV unit (EKE TDR face of the Sm5, `ART_PANEL_SM3_JKV`) | dot cells from `ART_PANEL_SM3_JKV_TEXT`, red 7-seg from `ART_PANEL_SM3_JKV_SEG_CELL0` |
| 137-293 top | Parizzi screen = info box (`ART_PANEL_SM3_INFO`, 148x81, dark blue) | yellow `ART_FONT_UI` text (`ART_SM3_INFO_TINT`), 5 lines from `ART_PANEL_SM3_INFO_TEXT` |
| 137-293 bottom | lever deck: SUUNTA (x 152), NOPEUS (x 197, decor, handle baked at 0), AJO (x 242) | `ART_SM3_HANDLE` at (`ART_PANEL_SM3_LEVER_X_SUUNTA`, `ART_SM3_SUUNTA_Y_E/_0/_T`); `ART_SM3_HANDLE_AJO` at (`ART_PANEL_SM3_LEVER_X_AJO`, y = `ART_SM3_AJO_Y_ZERO - lever * (ART_SM3_AJO_Y_ZERO - ART_SM3_AJO_Y_P100)`) |
| 298-410 top | kN dial -400..+400 (`ART_DIAL_FORCE_SM3`, 0 up, traction right, e-brake left) | `ART_SM3_NEEDLE_FORCE` + `ART_SM3_HUB` |
| 299-379 bottom | kV dial 15-35 (`ART_DIAL_KV_SM3`, 25 up) | `ART_GAUGES_NEEDLE_WHITE` + `_HUB_SMALL` |
| 388-406 | lamps V A L O (OVI_V, OVET, LAHTO, OVI_O) | `ART_SM3_LAMP_ON[i]` at `ART_PANEL_SM3_LAMP_AT[i]` |
| 416-608 | speedometer 0-260 (`ART_DIAL_SPEEDO_SM3`, Sr2 geometry, LED radii 78/86, 5 km/h step) | Sr2 needle + hub, red/yellow LEDs, 3 amber 7-seg cells at `ART_PANEL_SM3_SPEEDO_DIGI_CELL0` |
| 614-702 top | MR/BP 0-12 bar (`ART_DIAL_MRBP_SM3`) | red needle PS, white needle JJ, small hub |
| 706-794 top | BC 0-10 bar, orange face (`ART_DIAL_BC_SM3`) | white needle, small hub |
| 622-786 | lamp grid 2x6 with green legends | lit lamps |
| 618-754 bottom | brake valve slot (y `ART_PANEL_SM3_BRAKE_Y`) | `ART_SM3_KNOB` at x = `ART_SM3_BRAKE_X0 + b * (ART_SM3_BRAKE_X_FULL - ART_SM3_BRAKE_X0)`, emergency `ART_SM3_BRAKE_X_EMERG` |
| 766-792 | red emergency mushroom (decor, `ART_PANEL_SM3_ESTOP_C`) | - |

Lamp index: 0-11 = `enum ArtLampId` (shared lamp-state code), 12 = `ART_LAMP_SM3_EP` and 13 = `ART_LAMP_SM3_JKV`
(same values as the Sm5's), 14 = `ART_LAMP_SM3_TILT` (KALL., green: tilting active, tilt speeds allowed),
15 = `ART_LAMP_SM3_TILT_FAULT` (K.VIKA, amber: tilt fault / switched off, normal speeds); `ART_LAMP_SM3_COUNT` 16.
Lamps are round, 18x18 (`ART_SM3_LAMP_W/_H`); legends are baked on the panel, door lamps carry their letter.
x2: `data/art/x2/panel_sm3.bmp` 1600x400 (14 tiles, load one desk at a time), `sm3.bmp` 256x256 (x2 512x512, every
sprite inside one 128 cell). Mock-up: `art/preview/mockup_sm3.png` (Pendolino to Lahti at 200 km/h, permitted 220,
target 160 "NOP.RAJ." in 1850 m, power lever +0.35, 112 kN, 25.6 kV, MR 9.4 / BP 5.0, BC 0, brake valve released,
reverser E, VIRR. + KALL. lit).
