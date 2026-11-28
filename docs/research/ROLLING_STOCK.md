# Rolling stock and physics for the driver sim (E-F)

Research date 2026-11-25. Legend: **[S]** = read in a document/web page (Wikipedia counts as [S2]), **[S2]** = secondary source,
**[E]** = my estimate / engineering default, **[?]** = unsure/conflicting. Finnish terms in brackets.
Many figures come from Wikipedia infoboxes, which are not authoritative; VR/manufacturer data sheets were not found.

## Sources
- en.wikipedia: VR Class Sr2 https://en.wikipedia.org/wiki/VR_Class_Sr2 ; Sr3 https://en.wikipedia.org/wiki/VR_Class_Sr3 ; Sm3 https://en.wikipedia.org/wiki/VR_Class_Sm3 ; Sm4 https://en.wikipedia.org/wiki/VR_Class_Sm4 ; Sm5 https://en.wikipedia.org/wiki/VR_Class_Sm5 ; Dr16 https://en.wikipedia.org/wiki/VR_Class_Dr16 ; Dv12 https://en.wikipedia.org/wiki/VR_Class_Dv12 ; Siemens Vectron https://en.wikipedia.org/wiki/Siemens_Vectron ; SBB Re 460 (Lok 2000) https://en.wikipedia.org/wiki/SBB_Re_460
- fi.wikipedia: Lok 2000 https://fi.wikipedia.org/wiki/Lok_2000 ; Edo (ohjausvaunu) https://fi.wikipedia.org/wiki/Edo_(ohjausvaunu) ; Sm5 https://fi.wikipedia.org/wiki/Sm5 ; Sm4 https://fi.wikipedia.org/wiki/Sm4 ; Luettelo VR:n kalustosta https://fi.wikipedia.org/wiki/Luettelo_VR:n_kalustosta
- Jt 2018 (brake weight table, train rules): https://www.doria.fi/bitstream/handle/10024/153092/lo_2018-10_jt_web.pdf
- RATO 10 (PT-code, JKV train data): https://www.doria.fi/bitstream/handle/10024/121404/lo_2014-08_rato10_web.pdf
- loco-info Re 460 (starting TE 300 kN): https://www.loco-info.com/locomotive/10897?t=Country&lng=en ; MB Drive Services Re 460 (braking 240 kN): https://mb-drive-services.com/locomotive_re-460/
- Onnettomuustutkintakeskus on train brakes (emergency brake delay example): https://www.turvallisuustutkinta.fi/suositukset/arkisto/junien-jarrujen-parantaminen/
- Vaunut.org Sr2/JKV/cab comments: https://vaunut.org/kuva/61482 , https://vaunut.org/kuva/31594 , https://vaunut.org/kuva/5062 (cab photos; **look at these for the Sr2 cab layout**, I could not view images)
- Linjavaihde forum thread on cab models (speedometer scale 20-260 etc.): https://www.linjavaihde.net/index.php?topic=362.0
- Vigilance device blog (timings): https://pjarvinen.blogspot.com/2015/08/meilla-tallaista-ei-voisi-sattua.html
- VR on Vectron/ETCS emergency brakings: https://www.savonsanomat.fi/paikalliset/2989277 , https://ts.fi/uutiset/kotimaa/4598694/

---------------------------------------------------------------------------------------------------

## E1. Vehicle data tables

### Locomotives (electric)
| | **Sr2** (Lok 2000 derivative, 1995-2003) | **Sr3** (Siemens Vectron AC, 2015-2026) |
|---|---|---|
| Built / fleet | 46 units, 3201-3246 [S2]; 36 in service [S2 fi.wiki list] | 80 units VR 3301-3380 (+3 Fenniarail 201-203) [S2] |
| Mass | 82 t [S2 en.wiki]; fi.wiki 82-84 t | 90 t [S2], axle load 22.5 t |
| Length (buffers) | 19.02 m [S2 en.wiki]; fi.wiki says 18.5 m [?] | 19.049 m [S2] |
| Axles | Bo'Bo', wheel dia 1100 mm [S2] | Bo'Bo' [E] |
| Power | **6000 kW max (8050 hp) / 5000 kW continuous** [S2]; 4 x 1560 kW asynchronous motors at 2600 V, GTO inverters (so ~6.2 MW sum) [S2] | **6.4 MW** [S2] |
| Starting TE | 280 kN [S2 en.wiki] (Re 460 original: 300 kN [S2 loco-info]) | ~300 kN (Vectron generic, **unverified for Sr3**) [?] |
| Max speed | **210 km/h** [S2] (230 designed; 232 km/h test; some units marked 230 earlier) | **200 km/h** [S2] |
| Electric brake | regenerative (three-phase drive, energy recovery) [E from Lok 2000 design; Re 460 sources quote 240 kN braking force [S2 MB Drive, ?]] | regenerative [S2 en.wiki Vectron, "electrical regenerative braking is also used"]; peak ~150-250 kN [E] |
| Air brake | pneumatic, UIC-type with direct driver's valve and bogie disc brakes [E]; both locos are "R"-class passenger brake stock [E] | same [E] |
| Control | driver's desk on the **right** (differs from SBB's) [S2 fi.wiki]; "MICAS S2" loco bus, fibre optic [S2]; Sr2 can push-pull with Edo cab car since 2013 [S2] | ETCS + JKV via STM; passenger approval 2020 after STM false-braking issues [S2] |
| Couplers | UNILINK: SA3 + chain/buffer [S2] | SA3 [S2] |
| Notes | "nopeusohje" (speed hold) in cab: pulls until set speed, then electric-brakes above it [S2 vaunut comment, ?]; Sr2/Sr3/Sm have a parking mode when leaving the cab [S2 ?] | Roof hump, no front air intakes; diesel "last mile" engines for sidings [S2] |

### Locomotives (diesel, for later freight)
| | **Dr16** | **Dv12** |
|---|---|---|
| Mass | 82 t (84 t) [S2], axle 20.5-21 t | 62.2 t, axle load 15.6 t [S2] |
| Length | 17.60 m [S2] | 14.00 m [S2] |
| Power | 1500-1677 kW (Pielstick 12PA4-V-200VG, derated to 1500 kW in 1997) [S2] | 1000 kW (Tampella MGO V16 BSHR) [S2] |
| TE | 270 kN [S2] | 200 kN [S2 ?] (start; hydraulic) |
| Max speed | 140 km/h [S2] | 125 km/h passenger gear / 85 km/h freight gear [S2] (gear switched when stopped) |
| Transmission | diesel-electric, AC induction motors [S2] | hydraulic Voith L 216 rs [S2] |
| Fleet | 2801-2823 (23) [S2 fi.wiki list] | 192 built, ~88 in service [S2] |
Both have JKV [E]. Brake data not found. Use estimates from E3.

### Passenger coaches (InterCity, double-deck) [mostly **E**]
| | **Ed** (2nd class double-deck) | **Edo** (cab car "ohjausvaunu") | **Edfs / Eds** (service) |
|---|---|---|---|
| Mass | ~55 t [E, ?] | **57 t** [S2 fi.wiki] | ~58 t [E] |
| Length | ~26.4-27.4 m [E] | **27.4 m** [S2] | ~27 m [E] |
| Max speed | 200 km/h [S2] | **200 km/h** [S2] | 200 km/h [E] |
| Seats | **113** [S2 fi.wiki list] | **101** [S2] | Edfs 71+2, Eds 83+2 [S2] |
| Built | 129 total, 75 in service [S2] | 42 units 28601-28642, built 2013-2017 [S2] | Edfs 31, Eds 12 [S2] |
| Brakes | disc brakes, air (R) [E] | same; includes driver's cab for push-pull [S2] | |
| Notes | double-deck: counted for TS9 tunnel speed limits in JKV [S RATO 10] | Sr2/Sr3 compatible [S2] | |
Typical IC consist: Sr2/Sr3 + 6-10 coaches (+Edo at the end for push-pull) -> mass 82 + 8 x 55 = **~520 t**, length 19 + 8 x 27 = **~235 m** [E].
Required minimum brake weight for 200 km/h = **132 %** of mass [S Jt 2018].

### Electric multiple units
| | **Sm3** Pendolino | **Sm4** (2-car commuter set) | **Sm5** (Stadler Flirt) |
|---|---|---|---|
| Fleet | 18 sets (7101-7618), 16 in service [S2 fi.wiki list] | 30 sets 6301-6330 [S2] | 81 sets [S2] |
| Formation | **6 cars** (2 x 27.15 + 4 x 26.15 m = 158.9 m; corrected by A3 2026-11-25, was "7 cars [S2 ?]") | 2 cars (B'2'+2'B') [S2] | 4 cars (Bo'2'2'2'Bo') [S2] |
| Length | **158.9 m** [S2] | 54.37 m [S2 fi.wiki] (26.45 m per car [S2 en.wiki]) | **75.2 m** [S2] |
| Mass | **328 t** [S2] | **114 t** [S2] | **132 t** [S2] |
| Axle load | 14.3 t [S2] | [?] | 17.4 t [S2 fi.wiki] / 20.5 t [S2 en.wiki] [?] |
| Power | **4000 kW** (8 x 500 kW) [S2] | **1200 kW** continuous [S2] (two 600 kW or four ~300 kW motors, sources conflict [?]) | **2000 kW continuous, 2600 kW hourly** (4 x 500 kW cont.) [S2 fi.wiki/en.wiki] |
| Tractive effort | [?] (est. start ~200 kN [E]) | [?] (est. start 110-130 kN [E]) | **200 kN up to 47 km/h** [S2 fi.wiki] |
| Max speed | **220 km/h** [S2] (test 242 km/h) | **160 km/h** [S2] | **160 km/h** [S2] |
| Acceleration | 0-100 in 57 s (**0.5 m/s2** avg); 0-200 in 193 s (0.37 m/s2) [S2] | ~0.9-1.0 m/s2 [E] | **1.2 m/s2** [S2 en.wiki]; ~1.0 realistic average [E] |
| Deceleration | **140-0 in 39 s (-1.01 m/s2); 200-0 in 59 s (-0.94 m/s2)** [S2 en.wiki] (emergency/full) | service ~0.8-1.0, emergency ~1.1-1.2 m/s2 [E] | service ~1.0-1.1, emergency ~1.2-1.3 m/s2 [E] |
| Regenerative | yes [E] | yes, up to 30 % energy saving [S2 en.wiki] | yes [E] |
| Seats | 309 [S2] | 192(+8) + 100 standing [S2 en.wiki] (184+100 per fi list) | 232+28 (units 01-41), 204+34 (42-81) [S2 fi.wiki] |
| Doors | 2 per side per car approx. [E] | 4 per side [S2] | [E] |
| Platform/floor | floor 1270 mm [S2] | floor 580 mm [S2] | [E] |
| Tilting | body tilts up to **8 deg** above 70 km/h [S2]; KR% = 50 in JKV | no | no |
| JKV | ATP-VR/RHK [S2]; fixed-unit data pre-programmed in JKV [S RATO 10] | same [E] | same [E] |
| Gradient | | | up to 35 permille [S2 fi.wiki] |

---------------------------------------------------------------------------------------------------

## E2. Tractive-effort curves (for the sim) [E, built from sourced start TE + power]
TE(v) = min( TE_start, P / v, adhesion_limit(v) ), v in m/s, P in W. Use for each vehicle (wheel-rail values; apply drivetrain efficiency only if power is electrical at the pantograph).

**Sr2** (P = 6000 kW peak, 5000 kW continuous, TE_start 280 kN [S2]):
| v km/h | 0 | 20 | 50 | 77 | 100 | 120 | 150 | 180 | 200 | 210 |
|---|---|---|---|---|---|---|---|---|---|---|
| TE kN (6.0 MW peak) | 280 | 280 | 280 | 280 | 216 | 180 | 144 | 120 | 108 | 103 |
| TE kN (5.0 MW continuous) | 280 | 280 | 280 | 260 | 180 | 150 | 120 | 100 | 90 | 86 |
- Knee (constant TE -> constant P) at ~**77 km/h** (peak) / ~64 km/h (continuous) [E, derived].
- Adhesion cap at start: 82 t x 9.81 x mu(0.30) = **241 kN**. The quoted 280-300 kN needs mu ~0.35-0.37, achievable with slip control; in the sim allow TE = min(280, adhesion) with mu 0.33 dry [E].
- Power-limited rule of thumb at 200 km/h with ~520 t: 108 kN available vs ~30-40 kN resistance on level (see F1) -> still accelerating ~0.1 m/s2 [E].

**Sr3** (6.4 MW, 90 t, 4 x 22.5 t, start 300 kN [?]): knee at 6400/300 = 21.3 m/s = **77 km/h**; at 100 km/h 230 kN, 150: 154, 200: 115 kN [E]. Adhesion cap at 90 t, mu 0.33: 291 kN.
**Dr16**: P ~1500 kW at traction (diesel electric ~85 % -> ~1.3 MW at rail) [E]; TE start 270 kN [S2], knee ~ 17 km/h; 100 km/h: ~47 kN [E].
**Dv12**: 1000 kW, ~0.85 -> 850 kW at rail; start 200 kN [S2, ?]; knee ~ 15 km/h; 100 km/h: 31 kN [E]; hydraulic converter smooths it.
**Sm5**: 200 kN to 47 km/h [S2] -> P_knee = 200 x 13.05 = 2.6 MW (matches the hourly rating), continuous 2.0 MW -> TE at 100 km/h ~ 72 kN, at 160 km/h ~ 45 kN [E].
**Sm4**: 1.2 MW; assume start ~ 120 kN, knee ~ 36 km/h, 100 km/h: ~43 kN [E].
**Sm3**: 4.0 MW continuous; start ~ 200 kN (from 0.5 m/s2 x 328 t + resistance) [E]; knee ~72 km/h; 200 km/h: ~72 kN [E].

### Dynamic / regenerative braking [E, unsourced numbers]
- Sr2/Sr3: electric brake force is power-limited like TE: peak ~150-250 kN up to ~60-80 km/h, then P/v, fades below ~10 km/h [E]. Electric brake fades out below ~5-10 km/h; air brakes blend in.
- EMUs: regeneration + disc (Sm5) with blending; electric portion ~ 0.6-0.8 m/s2 equivalent [E].
- Regen needs a receptive line: in the sim ignore line receptivity, optionally block regen if "contact line voltage" event.

---------------------------------------------------------------------------------------------------

## E3. Brake systems and deceleration [E mostly]
| Item | Value | Status |
|---|---|---|
| Air brake type | UIC standard automatic air brake (brake pipe "jarrujohto" 5.0 bar, main reservoir pipe "pääilmasäiliö/pääilmajohto" 8-10 bar) with brake types **G, P, R** (R = "rapid" passenger, the one used by IC/EMU) | [S Jt/RATO 10 name G/P/R; pressures E] |
| Brake valve (kuljettajan jarruventtiili) positions | Release (täysi vapautus/"ajo" with over-charge), Running, Hold (pito), Service application (käyttöjarrutus, range), Full service/Suppress..., **Emergency (hätäjarru)** | [E, typical UIC/Knorr; Finnish names unverified] |
| Service reduction | 0.4 to 1.5 bar BP drop for a full service (full service ~1.5 bar), emergency drops BP to 0 | [E, UIC] |
| Max brake cylinder pressure | ~3.8 bar (R position/ loaded), ~3.0 empty | [E] |
| Application delay (rising to 95 % cylinder pressure) | P-mode 3-5 s, **R-mode 5-7 s** on long trains (~230 m) for service, **~3.5 s from valve to brakes starting to act** seen in an Finnish accident at emergency [S Onnettomuustutkintakeskus]; EP/direct-electropneumatic brake on EMUs: <2 s | [E; one S data point] |
| Release delay | P ~15-25 s, R ~10-15 s (BP recharge) | [E] |
| Brake-pipe propagation speed | ~250-280 m/s emergency (UIC); service ~150-200 m/s | [E] |
| Deceleration (service, loco-hauled IC from 160-200) | 0.5-0.7 m/s2 | [E] |
| Deceleration (emergency, loco-hauled IC) | 0.8-1.0 m/s2 | [E] (Pendolino sourced 0.94-1.01) |
| Sm3 | 140-0 in 39 s (1.01 m/s2), 200-0 in 59 s (0.94 m/s2) | [S2 en.wiki Sm3] |
| EMU Sm4/Sm5 | service 1.0-1.1, emergency 1.2-1.3 m/s2 | [E] |
| Freight (Dr16 + wagons) | service 0.3-0.5, emergency 0.5-0.7 m/s2; slow application (G/P ~ 20-40 s) | [E] |
| Stopping distance 200 km/h, 520 t IC, 0.9 m/s2 | v2/(2a) = 55.6^2/1.8 = **1.7 km** plus ~4 s delay (+ 220 m) = ~1.9 km | [E, derived] |
| Signal braking distance | Finnish distant signals are >=1200 m ahead; at 200 km/h this isn't enough for the train, hence JKV | [S Trafi] |
| Parking brake / spring brake | present; "seisontajarru" on loco bogies | [E] |
| Brake test | "jarrukoe" before departure | [E] |

JKV min brake weight % table: see RULES.md section B5 (132 % required for 200 km/h) - use that to decide the max speed the train data allow [S Jt 2018].

---------------------------------------------------------------------------------------------------

## E4. Cab: instruments and controls [mostly E; photos needed]
Sources for the Sr2 cab are thin. The only real descriptions: **desk on the right side** [S2 fi.wiki Lok 2000]; **speedometer very like the one in Dv12/Dr (Deuta?), scale printed 20-260 km/h on Sr2** (Dv scale is double-labelled) [S2 Linjavaihde forum]; JKV panel + speedometer LED rings (see RULES B2); KUPLA terminal with GPS (the driver's data terminal) [S Traficom 2019]. For real images use the Vaunut.org cab photos listed above and Wikimedia Commons "VR Sr2 cab".

### Instruments (typical electric loco, to be refined against photos) [E]
| Group | Instrument |
|---|---|
| Speed | speedometer (analog, 0-260/300 with JKV LED rings: red = permitted speed, yellow = target speed [S Kiskoarkea]); digital speed readout [E] |
| JKV | driver panel: yellow text (cause: "opastin", "seis", "vaihde", "nop.raj.", "varattu"), red distance display (m), data entry keys, status LEDs [S] |
| Brake | brake-pipe (BP) pressure gauge, brake-cylinder (BC) gauge(s), main reservoir (MR) pressure gauge [E]; 2-needle gauges typical |
| Traction | traction effort indicator / ammeter (kN or A) as dial or bar; line voltage ~25 kV with range ~19-27.5 kV (Finnish 25 kV 50 Hz; permanent range 19-27.5 kV [E, EN 50163]); current as % of max [E] |
| Misc | fault/status display (MICAS), main-breaker indicator, pantograph state, door-closed lamp, brake-fault, turvalaite lamp [E] |
| Registrator | event recorder (rekisteröintilaite) [S Rautatietekniikka 4/2015 for Dr18] |

### Controls [E]
| Control | Notes |
|---|---|
| Combined master controller ("ajokytkin/ ajo-jarruvipu") | one lever: positive notches/scale = traction, neutral, negative = electric brake; "speed-hold" function (nopeusohje) on Sr2 [S2 forum, ?] |
| Independent (loco) brake & train brake valve | train brake valve (kuljettajan jarruventtiili): positions listed in E3; separate small loco brake lever [E] |
| Pantograph and main breaker switches | "virroitin ylös/alas", "pääkatkaisija sisään/ulos"; lower pantograph at T-124A sign etc. [S2 OSM, S Jt] |
| Horn | pedal or button, two tones (high / low) [S Jt for "juna tulee" tone type] |
| Sander (hiekotus) | button [E] |
| Direction (suuntakytkin / reverser) | [E] |
| Door control | for train doors, closed/locked indicator [E] |
| JKV acknowledgement | [S] |
| Cab selection | for push-pull: key to select cab, Edo is the control cab [S2] |
| Emergency stop buttons | [E] |

### Vigilance device (kuljettajan valvontalaite / "turvalaite")
- The Finnish term "turvalaite" is also the lamp name on the desk. Behaviour reported on a blog: periodically the lamp lights ~**3 s**, then a buzzer sounds ~**2 s**, then (if no response) the brakes apply [S2 blog, weak, **?**]. Interval between demands not found; use 30-60 s [E] and reset on any control action (typical dead-man principle).
- Jt: the vigilance requirement is also satisfied by a second competent person in the cab [S Jt 3.1].

---------------------------------------------------------------------------------------------------

## F. Physics guidance

### F1. Resistance: Davis form R(v) = A + B*v + C*v^2  (R in kN, v in m/s) [E]
Use a *per-vehicle* A, B plus *train-level* aero C. Values are textbook defaults, **not** from Finnish sources.
| Component | A (N/t of mass) | B (N/t per m/s) | C (aero) |
|---|---|---|---|
| Sr2/Sr3 locomotive (bogie, 4 axles) | 20 | 0.4 | head-end: Cd*A ~ 3.0 m2 (see below) |
| IC double-deck coach | 15 | 0.3 | skin-friction add ~0.25 m2 per car (Cd*A) |
| Fixed EMU (Sm5-like) | 18 | 0.35 | head 2.0 m2 + 0.15 m2 per car |
| Pendolino | 17 | 0.3 | head 2.5 m2 + 0.2 m2 per car |
| Freight wagon (loaded) | 15 | 0.35 | 0.3 m2 per wagon, plus open wagons more |
Aero force = 0.5 * rho * (Cd*A_total) * v^2, rho = 1.2 kg/m3 (1.3 in Finnish winter) [E].
Worked example, Sr2 + 8 Ed (520 t) at 200 km/h (55.6 m/s): rolling+bearing = 520 t x (15..20 N/t + 0.3 x 55.6) ~ 17-18 kN. Aero with naive CdA_tot = 3.0 + 8x0.25 = 5 m2 gives only ~9 kN, but real IC trains show ~25-35 kN total at 200 km/h, so use **CdA_tot ~ 8-10 m2** (pantograph, bogies, gaps) -> aero ~15-18 kN; total ~**33-36 kN** (~1.9 MW at wheel). At 120 km/h (33 m/s): ~22 kN. [E, calibrate]
Tunnel/cross-wind/cold: x1.1 in snow/cold (grease stiffness) [E].
Starting resistance: 2x A at standstill (<5 km/h) [E].

### F2. Gradient and curve [E, textbook]
- Gradient: R_g = m * g * sin(theta) ~ m * g * i (i in permille/1000) -> **9.81 N per tonne per permille**. Finnish main lines usually <=10 permille (mostly <=5), a few hills ~ 12-20 permille [E/?]. (JKV curves see gradient, coded in balises; values listed in RATO 10.)
- Curve resistance (Roeckl) [E]: **R_c = 650/(r - 55) N per kN?** In classic form w_c = 650/(r-55) kg/t for r >= 300 m, and 500/(r-30) kg/t for r < 300 m (standard gauge); multiply by 9.81 N/t per kg/t. Finnish 1524 mm gauge: scale by ~ 1.05 [E].
  e.g. r = 800 m: w = 0.87 kg/t = 8.5 N/t -> for 520 t: 4.4 kN.
- Superelevation/tilting: cant deficiency conventional 130-150 mm vs tilting 260-300 mm [E]; speed limit v = sqrt( (h + d) * r / 11.8 ) (v km/h, r m, mm) [E].

### F3. Adhesion
- Curtius-Kniffler: mu(v) = 7.5/(v_kmh + 44) + 0.161 [E]. mu(0) = 0.33; mu(100 km/h) = 0.21; mu(200) = 0.19. Modern AC slip control exploits ~85-95 % of that.
- Condition multipliers [E]: dry 1.0; wet 0.7; autumn leaves/greasy 0.4-0.5; snow/frost/icing 0.35-0.6; sanded +20-30 %.
- JKV "kelitieto" lets the driver tell the vehicle unit the rail condition, which lengthens the braking curves [S Trafi/S2].
- Braking adhesion usage: wheel-slide protection (WSP) limits to ~80 % of mu [E]; for 0.9 m/s2 deceleration need mu >= 0.092 at train level -> OK in all but very bad conditions; in leaf-fall sim reduce decel to 0.4-0.6 m/s2 [E].

### F4. Brake build-up model (simple, recommended) [E]
- Brake command -> BP reduction rate (service ~ -0.2 bar/s, "full service" -1.5 bar total) -> BC pressure tracks the reduction with propagation delay `t_delay = L_train / c` (c ~ 150-250 m/s) + first-order lag (tau ~ 2 s for R mode).
- BC pressure -> brake force F_b = mu_shoe * K * BC*; distribute per axle. For a one-line approximation: decel(t) = a_max * f(t) where f follows a ramp 0 -> 1 over **R-mode: 4-7 s, P: 8-12 s, G: 20-40 s** with delay 1-3 s, **emergency: 3-4 s delay then 0.9 of full in ~6 s** [E; the 3.5 s Finnish accident data point].
- Release: BC drops with exponential tau ~ 5-8 s; BP recharge ~ +0.1-0.2 bar/s.
- Electric brake blends first: Sr2 regenerative up to P-limited force, rest air; EMUs similar. In emergency only air brake (and often electric brake cut), which is why deceleration is lower for regenerative stock if you rely on electric brake in service.

### F5. Sim step recipe
```
F_trac  = TE(v, notch) capped by adhesion
F_brake = F_air(t) + F_electric(v, notch)
F_res   = Davis(v) * m_total_equiv + m*g*i + curve
a       = (F_trac - F_brake - F_res)/ (m * (1 + k_rot))   k_rot ~ 0.06-0.08 (loco), ~0.05 (EMU)
```
Rotating mass factor k_rot ~ 0.06 [E].

---------------------------------------------------------------------------------------------------

## G. Open items needing better sources
1. Official Sr2 / Sr3 data sheets (TE curve, electric brake curve, brake system model, vigilance times) - try VR/Siemens Mobility Finland, "Rautatietekniikka" magazine, Transtech.
2. Ed/Edo/Edfs exact mass and length; Sm4 brake type and motor config; Sm3 seven-car TE.
3. Finnish brake valve naming (Knorr/Oerlikon?), and what Finnish drivers call each handle position.
4. Cab photos with labelled gauges: https://vaunut.org/kuva/61482, https://vaunut.org/kuva/31594, https://vaunut.org/kuva/5062 (could not view).
5. Dr16/Dv12 brake and cab details.
