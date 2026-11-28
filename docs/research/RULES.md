# Finnish railway rules for the driver sim (A-D)

Research date 2026-11-25. Legend: **[S]** = from a primary/official document I actually read, **[S2]** = secondary source
(Wikipedia, forum, blog), **[E]** = my estimate / general knowledge, **[?]** = unsure, verify before relying on it.
Finnish terms in brackets.

## Sources (read these first if you need to verify)
- **Jt** = Liikenneviraston ohjeita 10/2018, *Junaliikenteen ja vaihtotyön turvallisuussäännöt* (the driver's rule book; chapters 3, 4, 8 used):
  https://www.doria.fi/bitstream/handle/10024/153092/lo_2018-10_jt_web.pdf
  Newer: Väyläviraston ohjeita 11/2023 (https://aineistot.vayla.fi/api/file/ava/Julkaisut/Vaylavirasto/vo_2023-11_jt_web.pdf, could not download here, redirect loop in curl; try a browser). Numbers below are the 2018 edition; the 2023 edition changed at least the minimum brake-weight % (14 % in the 2023 text per search snippet) so re-check.
- **RATO 10** *Junien kulunvalvonta JKV* (trackside side of JKV, definitions, curves, train data, PT-code), 2014 edition:
  https://www.doria.fi/bitstream/handle/10024/121404/lo_2014-08_rato10_web.pdf
  2021 edition (Väyläviraston ohjeita 40/2021): https://aineistot.vayla.fi/api/file/ava/Julkaisut/Vaylavirasto/vo_2021-40_rato10_web.pdf (not downloaded; search snippet says fixed supervision speeds 10/35 km/h, see B).
- **RATO 17** *Radan merkit ja merkinnät* (lineside signs), 2016: https://www.doria.fi/bitstream/handle/10024/122986/lo_2016-08_978-952-317-250-0.pdf (replaced 1.6.2020 by Väyläviraston ohje 13/2020).
- Trafi publication 1/2014 *JKV-järjestelmän merkitys...*: https://www.traficom.fi/files/14581-Trafin_julkaisuja_01-2014_-_JKV-jarjestelman_merkitys_rautateiden_turvallisuudelle_ja_kilpailun_syntymiselle.pdf
- Traficom 124/2019 (running without JKV, 80 km/h): https://traficom.fi/sites/default/files/media/publication/Nopeusrajoitusten%20noudattaminen%20ilman%20JKVt%C3%A4%20tapahtuvassa%20junaliikenteess%C3%A4%201.0.pdf
- fi.wikipedia *Suomen rautateiden opastinjärjestelmä* (aspect colours, old vs new): https://fi.wikipedia.org/wiki/Suomen_rautateiden_opastinj%C3%A4rjestelm%C3%A4
- en.wikipedia *Finnish railway signalling*: https://en.wikipedia.org/wiki/Finnish_railway_signalling
- OpenStreetMap wiki, sign code list FI:T-xxx (derived from RATO 17): https://wiki.openstreetmap.org/wiki/Fi:OpenRailwayMap/Tagging_in_Finland
- Kiskoarkea blog on the JKV panel: https://kiskoarkea.wordpress.com/2012/03/20/junakulunvalvonta-jkv/
- Vaunut.org threads (driver-written explanations): https://vaunut.org/keskustelut/index.php?topic=6417.15 (signals/JKV), https://vaunut.org/keskustelut/index.php?topic=8724.0
- Onnettomuustutkintakeskus (Sn35 signal colours): https://www.turvallisuustutkinta.fi/suositukset/arkisto/sn35-opasteen-ja-nopeusrajoitusalueen-nakyvyyden-parantaminen/
- Traficom regulation *Käyttötoiminta ja liikenteen hallinta rautatiejärjestelmässä* (TRAFICOM/364417/03.04.02.00/2023, in force 26.3.2024): https://www.traficom.fi/fi/uutiset/maarays-kayttotoiminta-ja-liikenteen-hallinta-rautatiejarjestelmassa (not read in full)
- Not found / not accessible: TURO (Radanpidon turvallisuusohjeet; horn rules there), RATO 6 (signal technical rules), the ATP-VR/RHK vehicle-side spec (exact warning margins). Where I give warning margins they are **[E]**.

---------------------------------------------------------------------------------------------------

## A. Signalling the driver sees

### A1. Signal types [S: Jt ch. 8, en.wiki]
| Finnish | Meaning | Notes |
|---|---|---|
| pääopastin (Po) | main signal, protects a route/block entry. Lights top to bottom: green, red, yellow (yellow omitted where no turnouts) [S2 fi.wiki] | placed right of track in running direction; mast or gantry (portaali) |
| esiopastin (Eo) | distant signal; **cannot show stop**, only tells what the next main signal shows | at least ~1200 m before the main signal [S2 en.wiki]; right-side distant only at Helsinki [S Jt 8.3.4] |
| yhdistelmäopastin (Yo) | main + distant (+ track signal) in one mast; distant part may be dark when main shows Seis | JKV treats it as main, distant, or both, depending on which aspects it can show [S RATO 10]. Aspect "Aja varovasti"/"Ei opasteita" on a JKV-equipped Yo is interpreted by JKV as Seis |
| suojastusopastin | block signal (line-block, "suojaväli"); phased out, no new ones [S2 en.wiki] | Seis / Aja, odota seis / Aja |
| raideopastin | yard track signal, used with *junakulkutien päätekohta* sign: Aja varovasti = departure permission | |
| tasoristeysopastin | level-crossing signal (shunting): Lähesty varovasti (dark) = 10 km/h at the crossing | |
| lukitusopastin | interlocking signal | |
| kääpiöopastin / järjestelyopastin | dwarf (shunting) signal: Seis / Aja | [S2 en.wiki] |
| radio-opastin | balise-equipped fictitious point (no visible aspect) used on radio-controlled lines, acts as main signal in JKV [S RATO 10] | |
| siltaopastin | movable-bridge signal | [S2 en.wiki] |

### A2. Main signal aspects (pääopastin) and meaning [S Jt 8.4]
| Aspect | Light colours (new system) | Meaning |
|---|---|---|
| **Seis** | red [S2] | must not pass without permission. A dark or unclear signal = Seis. |
| **Aja 35** (also "Aja Sn35") | green + yellow together [S2 turvallisuustutkinta, fremo; yellow above/below green on a main signal] | may pass; after the signal speed max = JKV-displayed speed, **or from the first turnout max 35 km/h**; ends at: next main/block signal showing a proceed aspect, a signal showing Aja, "liikennepaikka päättyy" sign, or Seis. With heavy wagons (axle load >225 kN) or Russian through-traffic wagons: 20 km/h instead of 35. |
| **Aja** | green [S2] | may pass; no extra restriction from the aspect (line speed). |

### A3. Combined-signal aspects (yhdistelmäopastin) [S Jt 8.4.3-8.4.9]
First part = what to do at this signal, second = what the *next* signal shows.
| Aspect | Meaning |
|---|---|
| Aja 35, odota seis | pass, 35 km/h from first turnout; next main/combined/block signal shows Seis, or route ends at an end-of-route sign/buffer stop, or route into occupied track (varattu raide) |
| Aja 35, odota aja 35 | next main signal shows Aja 35 or combined shows an Aja 35 variant |
| Aja 35, odota aja | next signal shows a proceed aspect |
| Aja, odota seis | pass at line speed; next signal Seis (or route ends at buffer / end-of-route sign) |
| Aja, odota aja 35 | next signal is Aja 35 (or a combined Aja 35 variant) |
| Aja, odota aja | next signal shows Aja / Aja, odota seis / Aja, odota aja 35 / Aja, odota aja |

### A4. Distant-signal aspects (esiopastin) [S Jt 8.4.10-8.4.12]
| Aspect | Meaning | Colours (new system) |
|---|---|---|
| **Odota seis** | next main/combined/block signal shows Seis. A dark distant signal = Odota seis. | [?] yellow(s); old system: flashing white, Helsinki old: steady white [S2 fi.wiki] |
| **Odota aja 35** | next main signal shows Aja 35 (a 35 km/h diverging route); must slow to 35 by the turnout | green + yellow, lights diagonal on a distant [S2 turvallisuustutkinta]; old system: flashing green |
| **Odota aja** | next signal shows a proceed aspect | steady green |
All colour entries for distant signals are **[S2/?]**: Jt text has no colours (pictures only). Signals still may have 2-light "old system" variants (flashing aspects) in places; ignore for a first version.

### A5. How aspect maps to speed (for a sim) [S Jt 3.4.1, 8.4, RATO 10]
- Green (Aja) = line speed, in practice limited by JKV's permitted speed (and any speed signs).
- Yellow/green (Aja 35) = **35 km/h from the first turnout**, but JKV may allow more: the track's actual turnout speed is encoded in the balise "vaihdenopeustieto": RATO 10 example: diverging track speeds **35, 60 or 80 km/h** (Aja 35 with switch speed info 1 = 60, info 2 = 80). Heavy (>225 kN axle) trains use 20/60 km/h instead of 35/70-80. Then the driver follows the JKV display, not the "35".
- Distant: Odota seis -> plan to stop at the main signal; Odota aja 35 -> be at 35 (or JKV target speed) at the turnout; Odota aja -> keep going.
- After passing a Seis signal with permission (Seis-opasteen ohitus, luvalla): max 50 km/h, 20 km/h in a diverging switch; applies until next proceed aspect / station-limit sign [S Jt 3.4.1].
- Leaving a station (without JKV speed info): max 35 km/h until the next main signal / Aja / "liikennepaikka päättyy" [S Jt 3.4.1].
- Passenger-train departure permission (lähtölupa) is given by the main signal aspect Aja or Aja 35 (or combined Aja/Aja 35, or raideopastin Aja varovasti with end-of-route sign) from a departure place/permission place; otherwise verbally/electronically by traffic control [S Jt 3.3].
- Shunting signals (shunting only): Aja varovasti = pass, area behind may be obstructed; Ei opasteita (combined/track signal) = pass; Lähesty varovasti = max 10 km/h at the first level crossing after the signal [S Jt 8.4.13-17].
- Hand/horn signals: Vaara = emergency stop (white/red light moved quickly up-down; 3 long low horn tones). Juna tulee = one long **high-pitched** horn tone [S Jt 8.4.15-16].

### A6. Signs (merkit) [S RATO 17 unless marked]
| Sign | Code | Meaning / numbers |
|---|---|---|
| **Nopeusmerkki** (speed sign) | T-101A/B | round sign (640 / 400 mm), number = km/h with last zero dropped ("3" = 30). Speed applies **after** the sign, except sign placed at a turnout: placed 10-40 m behind the switch tongue tips = applies after the tips. Used for 10-70 km/h for conventional (non-tilting) stock with axle load <=160 kN; higher speeds are handled by JKV only [S]. Visibility req: 30 m (<=35 km/h), 50 m (<=50), 200 m (>50) |
| **Nopeusmerkin etumerkki** (speed warning sign) | T-102A/B | triangle-ish; "some route has a speed sign with this number ahead". Not used when reduction is <=30 km/h. Placed 600-2000 m before the speed sign (preferably >=1200 m) |
| Etäisyyttä ilmoittava lisäkilpi | T-109 | distance plate under the warning sign when the speed sign is <1200 m away; metres, rounded down to 100 m |
| Merkitty nopeus päättyy | T-110 | marked speed ends, **track speed returns to 35 km/h** (only on tracks with max 35) |
| **JKV-nopeus** | T-115 | "JKV": speed after it is max what the JKV/ETCS vehicle unit shows (used instead of numbers; 80 km/h if no display) |
| Erityiskohteen nopeusmerkki | T-111A-C | speed past a specific object, only for speeds <10 km/h |
| Ajojohdin päättyy | T-121 | end of overhead wire: pantograph must not be raised after it. Also: erotusjakso (neutral section) signs T-120/122/123, Laske virroitin / Nosta virroitin T-124A/125/133, ryhmityseristin T-126 [S OSM list]. Never stop with the pantograph on a neutral section / group isolator [S Jt 9.2] |
| JKV alkaa / päättyy | T-140A / T-141A | start/end of JKV-equipped track; after the end max 80 km/h [S2 OSM] |
| Baliisiryhmämerkki | T-144A-D | marks a repeater or fictitious balise group ("B" sign); within 10 m of the balise group [S] |
| Liikennepaikka alkaa / päättyy | T-164 / T-165 | station limits |
| Matkustajalaiturin ennakkomerkki | T-166 | white board with stop name: platform starts 400-800 m ahead [S] |
| Seismerkki / Seislevy | T-150B / T-151A | do not pass without permission |
| Junakulkutien päätekohta | T-259 | end of route; don't pass without departure permission / signal |
| **Pysähdyspaikkamerkki** (long-distance stopping marks) | T-270..272 | **T-271A-D "P"** stop here (long-distance train); **T-272A-D Junan pituusmerkki**: digit = train length in hundreds of metres ("3" = stop point for trains <=300 m); placed at platform or <=100 m from it, +-5 m accuracy [S RATO 17 17.8.3-4] |
| **Runkomerkki** (commuter) | T-273..275 | digit(s) = train formation (number of sets); "P" = stop here unless a more specific mark earlier [S] |
| Yleinen varoitusmerkki | (T-xxx) | where to give the "Juna tulee" horn signal; used as TURO requires (TURO not read) [S RATO 17 17.5.41] |
| Lähestymismerkki | T-301A | distance to a main signal that has no distant signal [S2 OSM] |
| Kilometrimerkki | - | track km marker [S2 OSM] |
| Vihellysmerkki (old whistle sign) | - | officially withdrawn [S2 OSM] |
| Aurausmerkit (snowplough) | T-170/171 | raise blades / close wings at obstacles (turnouts, crossings) [S2 OSM] |
| ERTMS signs | T-600A / T-602A / T-603A | block marker, level-transition border, end of ETCS [S2 OSM] |

### A7. ETCS / Digirata [S2]
- ETCS Level 2 (no lineside signals as primary info) will replace JKV. JKV is end-of-life "during the 2030s"; ERTMS planned to cover the whole network by ~2040 [S2: fi.wiki JKV, Väylävirasto 2025 implementation plan via search snippet].
- Sr3 (Vectron) carries both ETCS and JKV (via an STM); passenger use approved spring 2020 after false emergency-brake problems [S2 en.wiki Vectron]. Slides: https://digirata.fi/wp-content/uploads/2021/03/Sirkia_teemu_ETCS_-ja_kapasiteetti.pdf
- Recommendation: model JKV only for v1; keep an abstract "supervision" interface so ETCS L2 can come later.

---------------------------------------------------------------------------------------------------

## B. JKV (junien kulunvalvonta, ATP-VR/RHK, Ebicab 900-based)

### B1. What exists
- Point-wise (balise-based, **not continuous**) ATP. Vehicle unit "JKV-veturilaite" + track side "ratalaitteet" (balises + coders at signals) [S Trafi 1/2014].
- Balise group = **two balises** (A and B) [S RATO 10]. Data reach the train only when it passes a group; if a signal changes between groups the train learns it only at the next group (possibly the signal's own) [S].
- Info point types: signal point (opastinpiste), repeater point (toistopiste, repeats distant info where no signal), fictitious point (fiktiivipiste), "etumerkkipiste" (advance sign for a speed restriction), speed-sign point, border points [S RATO 10].
- Linking (ketjutus): each group says where the next one is; missing group is detected. Max linking distance **4000 m** to first info about Seis/turnout/<80 km/h restriction [S].
- Information distance (tiedonsiirtomatka): the train must know the target point at least **1000 m** ahead (track max <=40 km/h), **2400 m** (<=160 km/h), **3600 m** (>160 km/h) [S RATO 10 10.2.2]. A forum post says ~3600 m typical [S2].
- Wheel-diameter calibration zone 1000 m +-5 m [S].
- Coverage: ~4800 km of track, 98 % of traffic, ~700 vehicles equipped (2014) [S Trafi].

### B2. What the driver sees [S Trafi 1/2014, S2 Kiskoarkea]
Two parts: **speedometer with LED rings** and **driver panel (kuljettajapaneeli)**.
- Speedometer: **red LED (inner ring) = permitted speed (sallittu nopeus)**; **yellow LED (outer ring) = target speed (tavoitenopeus)** when a restriction is known ahead. As the target approaches, the red LED moves down along the braking curve toward the yellow. For a stop signal the target is 0, but the red LED stops at the *supervision speed* (valvontanopeus), it never reaches 0 on approach.
- Panel: a **yellow text** display giving the reason for the restriction and a **red numeric display of distance to the target point (tavoite-etäisyys, m)**. Only the most restrictive limit is shown. Texts [S RATO 10 check-run requirements]: **"opastin"** (approaching a Seis signal, still in the section before its protection distance), **"seis"** (on the section directly before a Seis signal), **"vaihde"** (turnout), **"nop.raj."** (speed restriction), **"varattu"** (route into occupied track). Plus entry/status texts.
- Panel keys are used to enter train data (below), acknowledge, and reset after intervention.
- Sounds: beep at first warning, continuous beep plus flashing "brake" prompt at second [S2 vaunut.org]; exact tones **[?]**.

### B3. Braking curves [S RATO 10 definitions; S2 vaunut.org]
The vehicle unit computes **six curves** from train data + gradient (+ weather/rail condition entered by driver) [S]:
1. display control curve (näyttöjen ohjauskäyrä; used when two target points follow each other),
2. warning curve (varoituskäyrä) -> first beep / prompt to brake [S2],
3. alarm curve (hälytyskäyrä) -> continuous beep, flashing brake command; driver must brake fully [S2],
4. service-brake start curve (käyttöjarrutuksen aloituskäyrä) = defines **permitted speed** (sallittu nopeus) [S],
5. service-brake curve (käyttöjarrutuskäyrä),
6. emergency-brake curve (hätäjarrutuskäyrä).
- Over-speed supervision: exceeding the permitted speed by the warning margin -> flashing text + beep; if speed hits the intervention line -> **JKV applies service braking (käyttöjarrutus)**; driver may release when speed has fallen below the warning limit [S Trafi 1/2014]. If service braking is insufficient -> **emergency brake** [S].
- Margins in km/h between curves are **[?/E]**; for a sim: warning at +0..+3 km/h over curve, alarm +5, service intervention +8..10 (or +5 on low target speeds), emergency +15 or when the emergency curve is touched. Tune by feel.
- Gradient is used in the curve calc ("JKV:n määräävä kaltevuus", values coded in the balise message; -22,-27,-33,-40 permille unused; 5 permille used if >5) [S RATO 10].
- Deceleration model and "weather/rail condition" (kelitieto) make curves earlier in bad conditions [S2].

### B4. Behaviour at red / stop [S]
- Approach to a signal showing Seis is allowed only down to the **supervision speed (valvontanopeus)**: the speed from which an emergency brake stops the train within the **overlap (ohiajovara)** behind the signal. Newer RATO 10 (2021): fixed **10 km/h** when distance to the protected point <200 m, **35 km/h** when >=200 m (and overlap confirmed) [S2 from search snippet of the 2021 text; the 2014 text allowed varying values and a 2002 buffer-stop accident was due to a too-high 35 km/h supervision speed]. Message types OS, RSS, RT carry the data [S].
- Supervision speed applies from the point where the service-brake start curve crosses the supervision speed [S].
- Speed may exceed supervision speed at the signal only if JKV has received a proceed aspect [S].
- Passing Seis without permission: **JKV emergency brake**; with permission from traffic control, max 50 km/h afterwards [S Trafi, Jt].
- When the train is stopped JKV assumes the next main signal is red until it gets an update at the next balise group (so after a station stop with a green signal ahead you may have to creep until the antenna passes the signal's group; repeater points are placed so that a train stopped at a platform gets the next aspect shortly after starting) [S RATO 10, S2 vaunut.org].
- Release (supervision) speed (valvontanopeus/"RSS = Release Speed Stop" message): see above; the *brake release* after an intervention is when speed < warning limit [S].
- Balise failure (baliisivika): JKV makes a service brake to the type-dependent limit (**60 or 80 km/h**) or at least 2 s of braking; not made if the driver brakes within **5 s** of the fault indication and slows to the limit. System fault: braking to standstill, cleared only by restart [S RATO 10 annex 14].
- After an equipped section ends: max **80 km/h** (T-141A). Without JKV: **80 km/h** max (Jt, Traficom 2019) [S]; Jt 5.10 also requires traffic-control permission when the JKV unit fails.
- Line max speed up to 140 km/h without JKV: JKV is needed for >140 km/h because signal spacing cannot give warning [S Trafi].

### B5. Train data entry at start (junatiedot) [S RATO 10 10.2.10; Trafi 1/2014]
| Field | Meaning |
|---|---|
| **JL** | brake type (jarrulaji) letter G/P/R, or a **fixed-unit number** for pre-programmed units (EMUs, Pendolino): the unit's own braking data are already stored |
| **SNJ** | train max speed (suurin nopeus): min of all vehicles' max speeds, load/axle restrictions, and what the brake type/brake weight allow |
| **PIT** | train length (m); for fixed units: number of units |
| **PAI** | total mass (t) (not for fixed units) |
| **JP** | brake weight (jarrupaino), from the brake weight system (not for fixed units) |
| **KR%** | **50 for a tilting train with tilt active**, else 0 (fixed-unit Pendolino) |
| OSA% | free |
| kelitieto | driver's estimate of rail condition |
| **PT-code** | 15 bits = TS1..TS15 train-specific restrictions the driver's stock triggers; set from train composition (see C3) |
Min brake weight %: Jt 2018 **>=18 %**, table of minimum brake-weight percentage by train max speed [S Jt 3.6]:
| km/h | 60 | 70 | 80 | 90 | 100 | 120 | 140 | 160 | 180 | 200 | 220 |
|---|---|---|---|---|---|---|---|---|---|---|---|
| min JP% | 18 | 25 | 36 | 52 | 55 | 85 | 114 | 125 | 128 | 132 | 135 |
Brake weight % = total brake weight / total mass x 100, rounded down; a wagon with one bogie's brake cut out counts half [S].
(2023 edition reportedly minimum 14 %; table may have changed [?].)

### B6. Sim simplification suggestion [E]
Implement: balise groups at signals + repeater points (with correct "info only when passing" rule), target (v, d) + type text, six curves from a single decel parameter per brake type, warning beep/flash, service intervention with release below warning limit, emergency on SPAD, supervision speed 35/10 near red, 80 km/h cap when unequipped, entry screen with JL/SNJ/PIT/PAI/JP/KR% (pre-filled for fixed-unit EMUs).

---------------------------------------------------------------------------------------------------

## C. Speed rules

### C1. Categories (from JKV train-specific restrictions TS1..TS15; PT-code bits) [S RATO 10 table 10.2:2, valid from 1.9.2018]
| Bit | Triggered when | Effect |
|---|---|---|
| 1 | SNJ <=70 and all vehicles allow 10 km/h more | train may use "vauhtinousu" (+10 km/h on 3 named hills: Taavetinmäki Lä-Kvl km 244.0-234.0, Sitikkala Kvl-Lh km 170.2-161.5, Härmänmäki Aro-Kon km 683.0-673.0) [S Jt] |
| 2 | Eastern-interchange (Russian) freight wagon, or axle load >225 kN | 20 km/h in diverging switches instead of 35 |
| 3 | axle load >225 kN | 60 km/h (instead of 70/80) in R=900 switches |
| 4 | axle load >200 kN | speed limit on weak superstructure classes A and B |
| 5 | brake weight % <85 | limits due to short distant-signal distance |
| 6 | axle load >225 kN | axle-load speed restriction (e.g. <100 km/h) |
| 7 | train mass >=3000 t | vibration-related speed limit |
| 8 | axle load >160 kN | axle-load restriction on A/B classes (<120 km/h) |
| 9 | train contains **Ed, Edb, Edfs, Edm, Edo, Eds, ERd, Gd or Hccmqqr** (double-deck stock) | speed limit set for double-deck stock in tunnels (TS9) |
| 10 | brake type G, or P with JP% <125, or R with Sn<=120 and JP% <125 | short distant-signal-distance restriction |
| 11 | registered freight wagon or work machine | freight vibration-zone limit |
| 12-15 | not used | |
Tilting (kallistuvakorinen) trains (Pendolino, Sm3): handled through KR% = 50 -> JKV supervises the tilting speeds; they run higher curve speeds than conventional trains (VR says tilting enables 30-40 % higher speed than conventional trains [S2 en.wiki Sm3]). Exact curve-speed tables per line **[?]** (Väylä speed diagrams, not found).
Axle-load classes (kN) : 160 (<=16.3 t, general passenger/EMU limit used in speed sign rule), 200, 225 (22.5 t, Sr3 sits at exactly 22.5 t) [S].
Speed signs (T-101) are valid for conventional stock with axle load <=160 kN or "the speed shown by JKV if lower" [S RATO 17]; higher-axle-load trains get lower limits via train-specific JKV restrictions.
Sim suggestion: store per-track-segment speed per category: {tilting, passenger-conventional, passenger-double-deck(TS9 tunnels), freight >160 kN, freight >200 kN, freight >225 kN}.

### C2. Network maximum speeds [E/S2, general knowledge, not found in a document I read]
- 200 km/h on Kerava-Lahti and parts of Riihimäki-Tampere (loco-hauled IC with Sr2/Sr3 + double-deck up to 200; Pendolino 220 on Kerava-Lahti) [E/?].
- Typical other main lines 140-160 km/h; branch lines 80-120; yard/siding 35 or less.
- Sr2 approval 210 km/h, rolling stock max for coaches 200 km/h.

### C3. Switches and station areas [S Jt, RATO 10, RATO 17]
- Aja 35: 35 km/h from first switch (see A2); JKV may allow 60/80 where the diverging track allows [S RATO 10].
- Station departure without JKV info: 35 km/h until next main signal [S Jt]. With JKV the displayed speed rules.
- Through main track (pääraide) through a station: track's marked speed; a track is always a "main track" if max speed >=80 km/h [S2 OSM].
- After leaving JKV-equipped area: 80 km/h; sidings of A-class rail (K30/K33 rail <=130 mm): max 20 km/h marked [S RATO 17].
- Shunting (vaihtotyö): **35 km/h**; **50 km/h** only on main track / between stations, no pushing, last vehicle with working self-acting brake, JP% >=14, JKV supervising. Diverging switch: 20 km/h for heavy/Russian wagons. Moves up to 10 m need no permission [S Jt 4.1-4.2].
- Temporary speed restrictions (tilapäinen nopeusrajoitus, TRSt straight / TRSw switch in balise message types): signed with T-101 + T-102; encoded in temporary balise groups (ID starting with 9); planned <=3 months may not be chained; driver told through KUPLA and the electronic notice; JKV shows them as "nop.raj." [S RATO 10, Jt 3.2]. Typical: 30-80 km/h.
- Speed at stations also limited by platform and level-crossing signals (crossing signal dark -> 10 km/h at crossing in shunting only).
- Max speed from brake capability: Jt 2018 table above [S].

---------------------------------------------------------------------------------------------------

## D. Typical passenger-service driver procedures (Jt-based where possible)

### D1. Start of trip [S Jt 3.1, 3.3]
1. Take over loco/set, check vehicle (not documented here; VR instruction **[?]**).
2. Obtain **junan numero, traffic-control contacts, permission places (lupapaikat), destination, advance notice (ennakkoilmoitus), "stop at platform" info, train composition, brake capability (jarrutuskyky)** before giving the **lähtövalmiusilmoitus** (ready-to-depart report) to traffic control (liikenteenohjaus) [S].
3. Enter train data in JKV (B5); pre-set for fixed units.
4. Brake test (jarrukoe) is done in practice [E; not in Jt].
5. Train should depart on time; traffic control can allow departure up to **30 minutes early** from the departure place when traffic allows; non-passenger train must not depart >120 min late [S Jt 3.1].
6. Departure permission (lähtölupa) is needed from: departure place; permission place; a place where traffic control ordered a stop; end-of-route sign when stopped because of advance notice; after reversing; after unauthorised Seis passing [S]. Given by main signal Aja/Aja 35 (combined variants) or verbally/electronically; cancellation always verbal. Content of the verbal permission: train id, "lähtölupa" from X to Y [S2 FREMO text mirroring the real format].
7. At Helsinki, the driver must be ready to stop at the main signal *after* the one giving departure permission, as it has no advance info [S Jt 3.3].

### D2. Departure from a station [E/S2]
Doors closed and locked (the conductor, junamestari/konduktööri, gives the departure signal; **exact signal sequence [?]** - e.g. "ready" lamp/radio), signal showing Aja/Aja 35, JKV not blocking (supervision/start data OK), then power up. After a station stop JKV assumes red ahead until the next balise group is read (see B4). On lines with departure signals not visible, permission is given verbally [S2 vaunut.org].

### D3. Driving to timetable [E]
Timetable (aikataulu) in the KUPLA terminal (driver's terminal with GPS, notices and the permission display) [S Traficom 2019]. Early running is limited (see above). Energy-efficient/coasting driving is the norm; the JKV curves force braking anyway.

### D4. Approaching and stopping at a platform [S RATO 17, E]
- White station-name board T-166 400-800 m before the platform start.
- Stopping marks on the platform: **P / T-271** (long-distance), **train-length mark T-272 (digit x 100 m)**, **commuter formation marks T-273..275**; stop with the front (or cab) at the mark for your train length/formation [S RATO 17 17.8].
- Brake early; use JKV target (if "opastin/seis" is displayed, target is the signal). For fixed-unit Pendolino/EMU the stop mark = formation mark.
- Accuracy target for a game: +-5 m (marks are placed to +-5 m) [S].

### D5. Horn (äänimerkki) [S Jt; TURO not read]
- "Juna tulee" = **one long high-pitched tone**; "Vaara" = **three long low tones** [S Jt 8.4.15-16].
- Horn at the *yleinen varoitusmerkki* (general warning sign) [S RATO 17] and level crossings without full protection, workers on track [E]. Don't use unnecessarily at night in towns [E].

### D6. Violations / infringements (what the sim should punish) [S Jt/Trafi, E]
| Violation | Sim penalty idea |
|---|---|
| Passing Seis without permission (SPAD, "Seis-opasteen luvaton ohitus") | JKV emergency brake; max 50 km/h with permission; departure permission needed again [S] |
| Exceeding permitted speed / speed restriction | beep, service intervention, emergency; report |
| Moving without departure permission | [S] |
| Stopping with pantograph on neutral section / group isolator; raising pantograph past end-of-wire sign | [S Jt 9.2, RATO 17] |
| Overshooting platform stop mark / not stopping at a scheduled stop | punctuality / passenger penalty [E] |
| Doors-open or door-interlock violation | [E] |
| Not reporting JKV fault / balise fault to traffic control | [S Jt 3.1] |
| Ignoring "Odota seis" or arriving at a stop signal above the JKV curve | emergency brake |
| Breaching brake-weight/speed table | train max speed from Jt table [S] |
| Driving without JKV: max 80 km/h; with a second person who knows signals and can emergency-brake the vigilance requirement is satisfied [S Jt 3.1] | |
| Overspeed on the three vauhtinousu hills etc. | [S] |

### D7. Faults (optional gameplay) [S Jt 5, 9]
Loss of line voltage: main breaker may be reclosed when voltage returns; pantograph damage/short circuit: lower the pantograph and stop (emergency brake if needed), report; train separation (junan katkeaminen); wheel defects (pyörävika), hot box (kuumakäynti), level crossing failure (tasoristeyksen varoituslaitoksen häiriö) have procedures in Jt 5.

---------------------------------------------------------------------------------------------------

## Open questions (could not verify)
1. Exact light colours of the distant signal aspects in the modern system (Jt has pictures only). Needs RATO 6 or an image from Jt/RATO 17 appendix.
2. JKV warning margins (km/h over curve), beep patterns, panel key labels. Needs the ATP-VR/RHK vehicle spec / JKV driver manual.
3. Network speed table for tilting and double-deck (TS9) in tunnels; per-line speed profiles (Väylävirasto "nopeuskaaviot").
4. TURO text on horn use.
5. Jt 2023 edition (changes in brake table and rules).
