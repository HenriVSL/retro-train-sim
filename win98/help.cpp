/* help.cpp - see help.h (T10). Text markup per line: "# heading", "- bullet", "|keys|text" (two columns), "@N" picture
   N, "" = small gap; "{actionName}" (rata.ini [controls] names) = the bound keys. Finnish letters as Latin-1 escapes
   (\xE4 = a-umlaut, \xF6 = o-umlaut; the fonts are Latin-1). Pictures are drawn only when wholly inside the scrolled
   content area. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "game.h"
#include "help.h"
#include "panel.h"
#include "art.h"
#include "art_rects.h"
#include "e_input.h"
#include "rt_signal.h"
#include "rt_jkv.h"

enum { PIC_NONE, PIC_SPEEDO, PIC_SIGNALS, PIC_SIGNS, PIC_JKV, PIC_VIGIL, PIC_STOPS, PIC_PANEL, PIC_BALISE, PIC_SM5, PIC_SM3,
       PIC_COUNT };
/* heights with A2's help.bmp; pic_h() gives the fallback heights without it (T17: 9 = the Sm5 desk, T23: 10 = Sm3) */
static const float kPicH[PIC_COUNT] = { 0, 206, 170, 150, 222, 92, 132, 214, 132, 200, 200 };
static const float kPicH0[PIC_COUNT] = { 0, 206, 222, 150, 206, 92, 140, 214, 0, 200, 200 };

typedef struct HelpPage { const char *tab, *title, *text; } HelpPage;

static const HelpPage s_pages[] = {
{ "Start", "Getting started (Aloitus)",
"You drive a real InterCity train between Helsinki and Riihim\xE4ki or Lahti (or a commuter Sm5 to Kerava, or the Sm3 Pendolino to Lahti: see the Sm5 and Sm3 pages) on the real timetable. Stop at every station with the "
"front of the train at the stop sign, open the doors, and leave on time. The train protection (JKV) and the signals keep "
"you safe; this page is all you need for a first run.\n"
"# Step by step\n"
"- 1. Choose a service in the menu and press Enter twice (the JKV train data are already right).\n"
"- 2. The train stands at the platform with the train brake on. Wait for the green L\xC4HT\xD6 lamp (the conductor is "
"ready) and the message \"Exit signal is green\".\n"
"- 3. Release the train brake: press {brakeRunning} (RUNNING). The white needle (brake pipe) climbs back to 5 bar.\n"
"- 4. Power up: tap {leverUp} a few times (each tap +10 %). {leverDown} takes power off; below 0 the same lever is the "
"electric brake.\n"
"- 5. Watch the speedometer (picture): the RED LED is the highest speed the JKV allows right now - stay under it. A "
"YELLOW LED means a lower speed is coming: the JKV unit on the right says why and how far.\n"
"- 6. When the TURVA lamp lights and a VIGILANCE message pops up, press {vigilance} (the dead man's switch).\n"
"- 7. To slow down: power lever down ({leverDown}, electric brake) and train brake more ({brakeMore}) or less "
"({brakeLess}). The electric brake alone is gentle at high speed: for a big slow-down (160 to 50) use the train brake "
"({brakeMore}) too, and start early.\n"
"- 8. Near a station the info display (top left of the desk) counts down the metres to your stop sign. Stop at 0 m and "
"open the doors on the platform side: {doorsLeft} left, {doorsRight} right. The conductor closes them.\n"
"- 9. When L\xC4HT\xD6 lights again and the exit signal is green, release the brake ({brakeRunning}) and go at the "
"departure time.\n"
"@1\n"
"# Driving aids (Settings page)\n"
"- Next restriction line (on by default): the bottom line of the info display shows the next speed restriction ahead, "
"e.g. \"50 km/h 3.4 km\" (a lower limit, a red signal or your next stop).\n"
"- Brake cue (off by default): from 1 km before the point where you must start braking, \"BRAKE in 600 m\" counts down in "
"the lower left corner of the view; at the point it turns into a blinking \"BRAKE NOW ({brakeMore})\". The Helpful JKV "
"(yellow LED and its distance) is usually enough.\n"
"- Turn both off for a real driver's view (the JKV still warns you).\n"
"# Good to know\n"
"- Every message says what happened and which key helps. \"No traction: ...\" tells you why the train does not pull.\n"
"- {pause} = pause menu (this help is there too). {help} in the cab = the key list. {timeAccel} = time x2 / x4 on calm "
"open line (it drops back to x1 at signals, stops and JKV targets). {autopilot} = autopilot.\n" },

{ "Keys", "Controls (Ohjaimet)",
"All keys can be changed on the Settings page (Keys...). Hold a key to repeat where it makes sense. The Sm5 commuter "
"train and the Sm3 Pendolino use fewer keys: see the Sm5 and Sm3 pages.\n"
"# Driving\n"
"|{leverUp} / {leverDown}|power lever up / down: + traction (ajo), - electric brake (s\xE4hk\xF6jarru)\n"
"|{leverZero}|power lever to 0\n"
"|{brakeLess} / {brakeMore}|train brake valve less / more: RELEASE, RUNNING, LAP, then 6 braking steps up to full service\n"
"|{brakeRelease}  {brakeRunning}  {brakeLap}|valve RELEASE (fast refill, then press {brakeRunning}) / RUNNING (= brakes off) "
"/ LAP (hold the pressure)\n"
"|{emergency}|EMERGENCY brake (h\xE4t\xE4jarru); {brakeLess} brings the valve back to full service\n"
"|{locoApply} / {locoRelease}|loco brake (veturin jarru) apply / release (hold)\n"
"# Safety\n"
"|{vigilance}|vigilance: press when the TURVA lamp lights (any control change also counts)\n"
"|{jkvAck}|JKV acknowledge: hold at standstill to release a JKV emergency brake\n"
"|{permitSeis}|ask traffic control for permission to pass a red signal (stopped, within 600 m of it)\n"
"# Station\n"
"|{doorsLeft} / {doorsRight}|open the doors on the left / right (standing at the platform)\n"
"|{doorsClose}|close the doors (normally the conductor does it; early = penalty)\n"
"|{hornHigh} / {hornLow}|horn high / low\n"
"# Train\n"
"|{pantograph}|pantograph (virroitin) up / down\n"
"|{mainBreaker}|main breaker (p\xE4\xE4katkaisija) open / close; after a trip press it again\n"
"|{reverserFwd} / {reverserBack}|reverser forward / back (standing, power lever at 0)\n"
"|{sander}|sander (hiekoitus), hold: better grip on wet or leafy rails\n"
"# Game\n"
"|{timeAccel}|time x1 / x2 / x4 (only on calm open line)\n"
"|{autopilot}|autopilot on / off (any lever or brake key takes over)\n"
"|{pause} / {help}|pause menu / key list in the cab\n"
"|{camera}|camera: cab / chase / side / trackside (arrows orbit + zoom, Home resets)\n"
"|F11 / F12|fps counter / screenshot (shots folder)\n" },

{ "Signals", "Signals (Opastimet)",
"Signals stand on the RIGHT of the track. The top lamps say what to do at THIS signal; the lower lamps of a combined "
"signal, or a separate distant signal, tell what the NEXT signal shows (odota = expect).\n"
"@2\n"
"# Main signal (p\xE4\xE4opastin)\n"
"- Seis (red): STOP before the signal. Never pass it without permission.\n"
"- Aja 35 (green + yellow): go, but max 35 km/h through the switches after it (the JKV may allow 60 or 80: follow the "
"red LED).\n"
"- Aja (green): go at the line speed.\n"
"# Distant part (esiopastin)\n"
"- Odota seis (yellow): the next signal is red - plan to stop there. The JKV shows OPASTIN.\n"
"- Odota aja 35 (green + yellow): the next signal is Aja 35 - be at 35 km/h by its switches.\n"
"- Odota aja (green): the next signal is green too - keep going.\n"
"# At a red signal\n"
"Slow down with the red LED and stop before it. It usually turns green when the train ahead has moved on (the JKV "
"shows VARATTU when a train is in the way). If it stays red, stop within 600 m of it and press {permitSeis} to ask "
"traffic control (liikenteenohjaus) for permission; then pass it slowly, max 50 km/h until the next green signal. "
"Passing a red signal without permission (a SPAD) ends the run.\n" },

{ "Speed signs", "Speed signs (Nopeusmerkit)",
"Speed signs stand on the right of the track. The number is the speed in km/h WITHOUT the last zero: 5 = 50 km/h, "
"3 = 30 km/h.\n"
"@3\n"
"- T-101 speed sign (nopeusmerkki, round): the limit starts at the sign. A lower limit holds until the whole train has "
"passed the sign - the JKV keeps the red LED down until then.\n"
"- T-102 advance sign (etumerkki, triangle): a lower limit comes ahead. The plate under it (T-109) gives the distance in "
"metres.\n"
"- Limits above 70 km/h have no signs: the JKV knows them. The red LED always shows what is allowed now; the yellow LED "
"and NOP.RAJ. on the JKV unit warn of a lower limit ahead.\n"
"- Station signs: an orange square board (T-164) marks where a station area begins; a tall blue board (T-166) with "
"the station name stands 400-800 m before the platform.\n" },

{ "JKV", "JKV and balises (JKV ja baliisit)",
"The JKV (junien kulunvalvonta, train protection) watches your speed and brakes the train if you are too fast for "
"the signals and speed limits ahead.\n"
"@4\n"
"# Balises (baliisit)\n"
"@8\n"
"Balises are small yellow boxes between the rails. When the train passes a balise group, the JKV reads what the "
"signals ahead show and the speed limits. Between balises it learns nothing new (in the Realistic JKV mode).\n"
"# What it shows\n"
"- Speedometer: RED LED = permitted speed (sallittu nopeus) now; YELLOW LED = target speed (tavoitenopeus) at the next "
"target.\n"
"- JKV unit, top line = why there is a target. OPASTIN: a signal ahead shows STOP. SEIS: within 200 m of a red signal "
"(max 10 km/h). VAIHDE: a switch to a side track (Aja 35). NOP.RAJ.: a lower speed limit. VARATTU: the track ahead "
"has a train on it.\n"
"- '> 50' = the target speed, 'S 92' = the permitted speed, the red digits = metres to the target.\n"
"- ODOTTAA BALIISI (waiting for a balise): after every stop the JKV assumes the next signal is red until it reads the "
"next balise. Creep on (max 35 km/h, 10 near the signal); it lifts at the signal's balise.\n"
"# Warnings and brakes\n"
"- VAROITUS + short beep: a little over the red LED. Slow down - with the train brake ({brakeMore}): the electric "
"brake ({leverDown}) alone is too gentle at high speed.\n"
"- HALYTYS + continuous beep: brake now!\n"
"- JARRU: the JKV brakes the train itself. It lets go when you are below the warning limit again.\n"
"- HATAJARR: emergency brake to a stop. Hold {jkvAck} at standstill to release it.\n"
"# Permission to pass a red signal\n"
"Stopped within 600 m of a red signal that does not clear? Press {permitSeis}: traffic control gives permission and "
"the JKV lets you pass at max 50 km/h.\n"
"# JKV mode (Options page)\n"
"Helpful (default): the JKV knows signal changes at once. Realistic: it learns them only at balises, as on the real "
"railway - after a red signal clears you may have to creep to the next balise.\n" },

{ "Vigilance", "Vigilance (Turvalaite)",
"The vigilance device (turvalaite, the 'dead man's switch') checks that the driver is awake.\n"
"@5\n"
"- While moving, after 45 s without touching any control the TURVA lamp lights and a VIGILANCE message pops up.\n"
"- Press {vigilance}. Any control change (lever, brake, horn...) also counts.\n"
"- 3 s later a buzzer sounds; 2 s after that the train emergency-brakes (100 penalty points).\n"
"- After a vigilance brake: wait for the stop, press {vigilance}, then the brake valve to RUNNING ({brakeRunning}).\n"
"- At time x2 / x4 the game presses it for you, so a time skip never ends in a vigilance brake. At x1 it is your job.\n" },

{ "Stops", "Stops and doors (Pys\xE4hdykset ja ovet)",
"The info display (top left of the desk) shows the next stop, the metres to its stop sign, the platform side "
"('< vas' = left, 'oik >' = right) and the arrival time.\n"
"@6\n"
"- The stop sign on the platform: P (long-distance trains) or 1-4 (train length in hundreds of metres). Stop with the "
"front of the train at YOUR sign: the info display reaches 0 m there.\n"
"- Within 0.5 m = full points; up to 25 m off still counts. Run past the end of the platform and you miss the stop.\n"
"- If you stop short: with the whole train at the platform and no more than 80 m before the sign, open the doors - "
"the stop counts (no accuracy points beyond 25 m). Further back, or part of the train off the platform, the doors "
"stay shut and a line at the bottom of the view says how far to drive (\"drive 63 m forward to the stop mark\"): "
"close the doors ({doorsClose}) if open, drive there, stop and open them. Slightly past the platform end: reverse "
"({reverserBack}, then {reverserFwd} again after) to the sign.\n"
"- While you stand at a stop the same line tells you what happens next: doors open and the departure countdown, "
"waiting for the conductor, ready - wait for the green signal, green - depart now.\n"
"- At a standstill open the doors on the platform side: {doorsLeft} = left, {doorsRight} = right (the wrong side costs "
"points). The OVET lamp shows open doors.\n"
"- The conductor (kondukt\xF6\xF6ri) closes the doors after the stop time and the green L\xC4HT\xD6 lamp lights: ready. "
"{doorsClose} closes them yourself (too early = penalty).\n"
"- The exit signal turns green about 3 s before the departure time. Leave on time: leaving early costs points, a late "
"arrival at the next stop costs arrival points.\n" },

{ "Score", "Scoring (Pisteet)",
"Drive to the timetable, not flat out: arriving early earns nothing, and a smooth, economical run earns a little extra.\n"
"# Points per stop (max 260)\n"
"- Accuracy at the stop mark: within 0.5 m = 150, 1 m = 120, 2 m = 100, 5 m = 70, 10 m = 40, 25 m = 10.\n"
"- Arrival time, best ON time: within 5 s = 60; late or early within 30 s = 50, 60 s = 30; late up to 3 min or early up to "
"2 min = 10; more = 0.\n"
"- Comfort over the last 200 m: smooth braking and no jolt at the stop = 50.\n"
"# Timing points\n"
"- Stations you pass without stopping: within 30 s of the timetable = 5, 60 s = 3, late 2 min / early 90 s = 1.\n"
"# Energy (driving style, max 40, at the end)\n"
"- Energy used = traction minus 80 % of what the electric brake fed back, against a reference train that keeps exactly "
"to the timetable: up to 120 % = 40, 135 % = 30, 155 % = 20, 185 % = 10. Coast where the timetable has time to spare and "
"brake electrically. The report card also shows how much of the time you coasted.\n"
"- Best totals: 950 for an InterCity service, 3700 for a 14-stop Sm5 commuter service.\n"
"# Penalties\n"
"- Over the speed limit (+2 km/h): 5 to 100 by how much and how long.\n"
"- JKV warning 2, alarm 10, JKV brake 50, JKV emergency 150.\n"
"- Red signal passed without permission (SPAD): 500 and the run ends.\n"
"- Vigilance brake 100; emergency brake while moving 80.\n"
"- Doors on the wrong side or away from the platform 100; closing the doors early 20 + 1 per second.\n"
"- Leaving early: free within 5 s, then 5 + 2 per second; missed stop 300; moving off and stopping again 10.\n"
"# Grade\n"
"S = 95 % of the best and no penalties, A = 85 %, B = 70 %, C = 50 %, D below, F = the run ended. The report card at "
"the end lists every stop (mark error, arrival, points), the timing points, the energy and every penalty with the "
"reason; Tab there shows the full text card.\n" },

{ "Panel", "The cab panel (Ohjausp\xF6yt\xE4)",
"@7\n"
"|1|Info display: clock, delay (+ late, - early), next stop, metres to it and the door side ('< vas' left, 'oik >' "
"right), arrival time, score; reverser (ETEEN = forward) and time x1/x2/x4.\n"
"|2|AJO: power lever ({leverUp} more, {leverDown} less, {leverZero} to 0); up = traction (VETO), down = electric brake (SJ).\n"
"|3|JV: train brake valve ({brakeLess} less, {brakeMore} more; {brakeRelease} release, {brakeRunning} running, {brakeLap} "
"lap; {emergency} emergency). Marks T release, A running, P lap, J service, H emergency.\n"
"|4|VJ: loco brake ({locoApply} on, {locoRelease} off): brakes the locomotive only.\n"
"|5|Speedometer: needle = speed; red LED = permitted speed, yellow LED = target speed (JKV).\n"
"|6|Digital speed (km/h).\n"
"|7|Force (kN): green up = traction, amber down = electric brake.\n"
"|8|Line voltage (kV): about 25 kV when the pantograph is up and the main breaker is on.\n"
"|9|Pressure (bar): red needle PS = main reservoir, white JJ = brake pipe (5 bar = brakes released).\n"
"|10|Brake cylinder pressure JS (0 = no brake).\n"
"|11|Lamps: PK main breaker OPEN (no power: {mainBreaker} closes it), VIRR. pantograph up, EROTUS no line voltage "
"(coast through), H\xC4T\xC4 emergency brake on, LUISTO wheel slip (less power, sand {sander}), LIUKU wheel slide (brake "
"less), HIEKKA sander, TURVA vigilance (press {vigilance}), OVET doors not closed (you cannot depart), OVI V / OVI O "
"left / right doors open, L\xC4HT\xD6 conductor: ready to depart.\n"
"|12|Emergency brake button H\xC4T\xC4 (key {emergency}).\n"
"|13|JKV unit: cause, target speed, permitted speed, distance (see the JKV page).\n" },

{ "Sm5", "Commuter train Sm5 (L\xE4hijuna)",
"The Sm5 (Stadler FLIRT) is the electric commuter train of the Helsinki area. The K trains run Helsinki - Kerava and "
"stop at almost every station. One unit is 75 m (4 cars); two units run together as a 150 m train.\n"
"@9\n"
"|1|JKV unit: the same texts and numbers as on the Sr2 (see the JKV page).\n"
"|2|Lamps JKV (JKV braking), TURVA (vigilance: {vigilance}), H\xC4T\xC4 (emergency), OVI V (left doors open).\n"
"|3|Speedometer with the red (permitted) and yellow (target) JKV LEDs and the digital speed.\n"
"|4|Lamps EP (air brake working), PK (main breaker open), OVET (doors not locked), OVI O (right doors open).\n"
"|5|BC: brake cylinder pressure (bar), average of the train.\n"
"|6|MR / BP: main reservoir (red) and brake pipe (white; it stays at 5 bar, only the emergency brake empties it).\n"
"|7|Line voltage (kV), about 25 when the pantograph is up.\n"
"|8|Controller position: up = traction %, down = brake % (yellow pointer).\n"
"|9|Lamps VIRR. (pantograph), EROTUS (no voltage), LUISTO / LIUKU (slip / slide), HIEKKA (sand), L\xC4HT\xD6 (doors "
"locked, ready).\n"
"|10|Screen bar: blue up = traction the motors give, orange down = brake demand.\n"
"|11|Info: clock and delay, next stop, metres to the stop mark and the door side, the time, score, the stop mark for "
"your train (merkki 1 / 2 yks), the controller (VETO / JARRU %, PID\xC4TYSJARRU), the next restriction.\n"
"# One controller for power and brake\n"
"|{leverUp} / {leverDown}|controller up / down in 10 % steps: above 0 = traction (VETO), below 0 = brake (JARRU)\n"
"|{brakeLess} / {brakeMore}|brake side only: less / more brake ({brakeMore} from traction goes to 0 first)\n"
"- Each {brakeMore} press is one 10 % step. For a big slow-down (a lower limit ahead, a stop) use 3-4 steps at once "
"(30-40 %); one step brakes only gently and the JKV may warn and brake for you.\n"
"|{leverZero}|controller to 0 (coast)\n"
"|{emergency}|emergency brake; after the stop {brakeLess} or {brakeRunning} releases it\n"
"- There is no separate train brake valve or loco brake: the brake side asks for a braking force and the train blends "
"the electric brake (it feeds power back to the wire) and the air brake by itself. -100 % = full service, about 1 m/s2.\n"
"# EP brake\n"
"- The air brake is electro-pneumatic (EP): it applies and releases in about a second in every car at once - much "
"quicker than the Sr2's brake pipe. The EP lamp lights while it works. Brake early and gently: the electric brake then "
"does most of the work and saves energy (energy score).\n"
"# Holding brake\n"
"- At a standstill with the controller at 0 or below, the holding brake (PID\xC4TYSJARRU on the screen) keeps the train "
"still. Power up ({leverUp}) and it lets go by itself: nothing to release before departure.\n"
"# Stop marks for commuter trains\n"
"- Commuter platforms have stop marks by train length: one for 1 unit and one for 2 units. Stop with the front at the "
"mark for YOUR train: the info display counts down to it and shows the unit count (merkki 1 / 2 yks).\n"
"- Stops are short (the doors stay open about 15-20 s). They close by themselves and L\xC4HT\xD6 lights when they are "
"locked: go when the signal is green and it is time.\n"
"# JKV train data\n"
"- The Sm5 is a fixed unit: on the JKV screen JL is 'Sm5' and PIT is the number of units (1 or 2). The braking data are "
"stored in the unit, so there is no mass or brake weight to enter.\n" },

{ "Sm3", "Pendolino Sm3 (kallistuvakorinen juna)",
"The Sm3 Pendolino is VR's tilting express train: 6 cars, 159 m, 4 MW, 220 km/h. The S trains run Helsinki - Lahti on "
"the oikorata (the direct line from Kerava), mostly at 200-220 km/h. Two units run together as a 318 m train.\n"
"@10\n"
"|1|JKV unit: the same texts and numbers as on the Sr2 and Sm5 (see the JKV page).\n"
"|2|Info screen: clock and delay, next stop, metres to it and the door side, the time, score; last line the brake "
"handle (JARRU n/7), PID\xC4TYSJARRU, the next restriction or the traction notch (VETO n/8).\n"
"|3|Reverser (SUUNTA): {reverserFwd} forward, {reverserBack} back (stopped, traction at 0).\n"
"|4|Traction handle (AJO, VETO side): {leverUp} one notch up, {leverDown} down, {leverZero} to 0. 8 notches.\n"
"|5|Force (kN): right = traction, left = electric brake.\n"
"|6|Line voltage (kV), 25 kV straight up.\n"
"|7|Door lamps V A L O: left doors, doors open, L\xC4HT\xD6 (locked, ready), right doors.\n"
"|8|Speedometer 0-260 with the red (permitted) and yellow (target) JKV LEDs and the digital speed.\n"
"|9|MR / BP: main reservoir (red) and brake pipe (white; it stays at 5 bar, only the emergency brake empties it).\n"
"|10|BC: brake cylinder pressure (bar, average of the train).\n"
"|11|Lamps: PK, VIRR., EROTUS, H\xC4T\xC4, LUISTO, LIUKU, HIEKKA, TURVA, EP (air brake working), JKV, KALL. (green: "
"tilting on) and K.VIKA (amber: tilt fault - normal speeds).\n"
"|12|Brake handle (the automatic brake valve, right hand): 0 released, 7 EP steps, T full service, H emergency.\n"
"|13|Emergency button ({emergency}).\n"
"# Two handles: traction left, brake right\n"
"|{leverUp} / {leverDown}|traction handle up / down (8 notches). {leverUp} with the brake on releases the brake first.\n"
"|{brakeMore} / {brakeLess}|brake handle more / less (7 EP steps). {brakeMore} also puts the traction handle to 0.\n"
"|{brakeRunning}|brake handle released (0)\n"
"|{emergency}|emergency brake; after the stop {brakeLess} or {brakeRunning} releases it (the handle stays at full service)\n"
"- The brake handle asks for a braking force: the electric brake (it feeds power back to the wire) gives what it can and "
"the EP air brake fills in at once in every car. Step 7 = full service, about 0.9 m/s2: from 200 km/h that is 1.7 km - "
"start early, the train is fast.\n"
"- Each {brakeMore} press is one step of 7 (about 0.13 m/s2). For a big slow-down (200 -> 150 -> 100 km/h before "
"Lahti, a stop) use 3-4 steps at once ({brakeMore} {brakeMore} {brakeMore}); one step is far too gentle and the JKV "
"warns, alarms and brakes for you.\n"
"- {leverDown} only takes power off. While the brake handle is on, traction is cut; release the brake, then power up.\n"
"- At a standstill without traction the holding brake keeps the train still (PID\xC4TYSJARRU); power up and it lets go.\n"
"# Tilting (kallistus)\n"
"- In curves the car bodies lean inwards up to 8 degrees, so the passengers feel less of the curve and the train may "
"run faster than a normal train: e.g. 210 km/h where a normal train is limited to 175, 200 where it is 160. The cab "
"view leans with the train (Settings > Camera: Tilt camera).\n"
"- The tilting speeds are NOT on the lineside signs: the signs show the normal train speeds. The JKV knows the tilting "
"speeds and shows them with the red LED (KR% 50 in the JKV train data = tilting on). Drive by the JKV, not by the signs.\n"
"- KALL. (green) = tilting speeds in use. The tilt works above 70 km/h in canted curves only.\n"
"# Tilt failure\n"
"- If the tilt system fails, K.VIKA (amber) lights and the JKV switches to the normal train speeds AT ONCE: the red LED "
"drops, maybe below your speed. Brake straight away: a few km/h over it gives a warning and a JKV brake, far over it "
"(e.g. 170 km/h in a 140 curve) a JKV emergency brake.\n"
"- Practice it: tick \"Practice: tilt system failed\" on the JKV train data screen. The whole run then has the normal "
"speeds; the timetable is tighter.\n"
"# JKV train data\n"
"- The Sm3 is a fixed unit: JL 'Sm3', PIT = units (1 or 2), KR% 50 (tilting). KR% 0 = drive as a normal train.\n" },
};
#define NPAGES ((int)E_COUNT(s_pages))

/* ---------------------------------------------------------------- layout */
enum { MAXL = 160, LLEN = 200 };
typedef struct HLine {
    const Font *f; u32 col; float x, h; int pic;
    char text[LLEN];
    char key[48];                                 /* "|keys|" column */
} HLine;
static HLine s_l[MAXL];
static int   s_nl, s_page, s_scroll, s_open, s_fromGame;
static Sheet s_sig, s_signs, s_help;          /* s_help: A2's help.bmp (x2 when the screen is >= 1200 wide) */
static Game  s_dg;                                /* demo desk: lever/valve positions only */

#define CX0   20.0f
#define CW    760.0f
#define CTOP  112.0f
#define KEYW  150.0f

static void expand(const char *in, char *out, int n)
{
    int o = 0;
    while (*in && o < n - 1) {
        if (*in == '{') {
            const char *e = strchr(in, '}');
            if (e && e - in < 40) {
                char nm[40];
                int a, found = 0;
                memcpy(nm, in + 1, (size_t)(e - in - 1));
                nm[e - in - 1] = 0;
                for (a = 0; a < GA_COUNT; a++)
                    if (!strcmp(in_action_name(a), nm)) {
                        const char *k = controls_keys(a);
                        while (*k && o < n - 1) out[o++] = *k++;
                        found = 1;
                        break;
                    }
                if (found) { in = e + 1; continue; }
            }
        }
        out[o++] = *in++;
    }
    out[o] = 0;
}

static HLine *add_line(const Font *f, u32 col, float x, float h, const char *t)
{
    HLine *L;
    if (s_nl >= MAXL) return NULL;
    L = &s_l[s_nl++];
    memset(L, 0, sizeof(*L));
    L->f = f; L->col = col; L->x = x; L->h = h;
    if (t) e_strlcpy(L->text, t, LLEN);
    return L;
}

/* word-wrap s into lines of width w starting at x (continuation lines at x + indent) */
static void wrap(const Font *f, u32 col, float x, float w, float indent, const char *s, const char *key)
{
    char line[LLEN];
    float lh = (float)f->height / g_uiK + 1.0f;
    int first = 1;
    while (*s) {
        int n = 0, lastSp = -1;
        float lw = first ? w : w - indent;
        HLine *L;
        while (s[n]) {
            char t[LLEN];
            int m = n + 1 < LLEN - 1 ? n + 1 : LLEN - 1;
            memcpy(t, s, (size_t)m);
            t[m] = 0;
            if (text_w(f, t) > lw && lastSp > 0) break;
            if (s[n] == ' ') lastSp = n;
            n++;
            if (n >= LLEN - 2) break;
        }
        if (s[n] && lastSp > 0) n = lastSp;
        memcpy(line, s, (size_t)n);
        line[n] = 0;
        L = add_line(f, col, first ? x : x + indent, lh, line);
        if (L && first && key) e_strlcpy(L->key, key, (int)sizeof(L->key));
        s += n;
        while (*s == ' ') s++;
        first = 0;
    }
}

static float s_keyw = KEYW;

static int s_deskOpen = -1;                       /* T17: the desk loaded when the help opened (restored at close) */

static void layout(int p)
{
    const char *t = s_pages[p].text;
    char raw[1200], ex[1400];
    s_nl = 0;
    /* T17: only one desk is loaded: the Sm5 page shows the Sm5 desk, the Sr2 desk pictures need the Sr2 desk (T23: the
       Sm3 page the Sm3 desk; "@10" is tested first: it contains "@1") */
    if (strstr(t, "@10")) panel_set_desk(DESK_SM3);
    else if (strstr(t, "@9")) panel_set_desk(DESK_SM5);
    else if (strstr(t, "@5") || strstr(t, "@7") || (!s_help.ok && (strstr(t, "@1") || strstr(t, "@4")))) panel_set_desk(DESK_SR2);
    /* key column as wide as the widest key text of this page (+ gap), at most KEYW */
    s_keyw = 30.0f;
    while (*t) {
        int n = 0;
        while (t[n] && t[n] != '\n' && n < (int)sizeof(raw) - 1) n++;
        memcpy(raw, t, (size_t)n);
        raw[n] = 0;
        t += n;
        if (*t == '\n') t++;
        if (raw[0] == '|') {
            char *bar;
            expand(raw, ex, (int)sizeof(ex));
            bar = strchr(ex + 1, '|');
            if (bar) { *bar = 0; s_keyw = E_MAXF(s_keyw, text_w(&g_fMed, ex + 1) + 16.0f); }
        }
    }
    if (s_keyw > KEYW) s_keyw = KEYW;
    t = s_pages[p].text;
    while (*t) {
        int n = 0;
        while (t[n] && t[n] != '\n' && n < (int)sizeof(raw) - 1) n++;
        memcpy(raw, t, (size_t)n);
        raw[n] = 0;
        t += n;
        if (*t == '\n') t++;
        expand(raw, ex, (int)sizeof(ex));
        if (!ex[0]) add_line(&g_fText, 0, CX0, 6.0f, "");
        else if (ex[0] == '#') {
            add_line(&g_fText, 0, CX0, 6.0f, "");
            wrap(&g_fMed, 0xFFFFD040, CX0, CW, 0.0f, ex + 2, NULL);
        } else if (ex[0] == '@') {
            int id = atoi(ex + 1) % PIC_COUNT;
            float h = s_help.ok ? kPicH[id] : kPicH0[id];
            if (h > 0.0f) {
                HLine *L = add_line(&g_fText, 0, CX0, h, "");
                if (L) L->pic = id;
            }
        } else if (ex[0] == '-' && ex[1] == ' ') {
            /* "- 1. text" = numbered step: show the number without the dash */
            wrap(&g_fText, 0xFFE0E6EC, CX0 + 8.0f, CW - 8.0f, 14.0f, (ex[2] >= '0' && ex[2] <= '9') ? ex + 2 : ex, NULL);
        } else if (ex[0] == '|') {
            char *k = ex + 1, *bar = strchr(k, '|');
            if (bar) {
                *bar = 0;
                wrap(&g_fText, 0xFFE0E6EC, CX0 + s_keyw, CW - s_keyw, 0.0f, bar + 1, k);
            }
        } else {
            wrap(&g_fText, 0xFFE0E6EC, CX0, CW, 0.0f, ex, NULL);
        }
    }
    s_scroll = 0;
}

/* ---------------------------------------------------------------- pictures */
static void demo_state(RtSimState *st, int which)
{
    memset(st, 0, sizeof(*st));
    st->jkv_on = 1;
    st->panto = RT_PANTO_UP;
    st->main_breaker = 1;
    st->line_ok = 1;
    st->line_kv = 25.0f;
    st->mr_bar = 9.2f;
    st->bp_bar = 5.0f;
    st->reverser = 1;
    switch (which) {
    case PIC_SPEEDO:
        st->speed_kmh = 72.0f; st->jkv_permitted_kmh = 100.0f; st->jkv_cause = RT_JKV_CAUSE_NOPRAJ;
        st->jkv_target_kmh = 50.0f; st->jkv_target_dist_mm = 1200000; st->force_kn = 80.0f;
        st->jkv_sig_known = RT_JKV_SIG_KNOWN;
        break;
    case PIC_JKV:
        st->speed_kmh = 105.0f; st->jkv_permitted_kmh = 92.0f; st->jkv_cause = RT_JKV_CAUSE_OPASTIN;
        st->jkv_target_kmh = 0.0f; st->jkv_target_dist_mm = 1450000; st->jkv_level = RT_JKV_WARNING;
        st->jkv_beep = RT_JKV_BEEP_CONT; st->jkv_sig_known = RT_JKV_SIG_KNOWN;
        break;
    case PIC_VIGIL:
        st->speed_kmh = 120.0f; st->jkv_permitted_kmh = 140.0f; st->vigil_level = 1;
        break;
    case PIC_SM5:                                   /* T17: A4's mock-up situation: braking for a VAIHDE target */
        st->speed_kmh = 68.0f; st->jkv_permitted_kmh = 80.0f; st->jkv_cause = RT_JKV_CAUSE_VAIHDE;
        st->jkv_target_kmh = 35.0f; st->jkv_target_dist_mm = 640000; st->jkv_sig_known = RT_JKV_SIG_KNOWN;
        st->brake_demand = 0.4f; st->bc_avg_bar = 1.6f; st->bp_bar = 5.0f; st->mr_bar = 9.0f; st->ctrl_mode = 1;
        st->s_front_mm = 9100000;
        break;
    case PIC_SM3:                                   /* T23: A7's mock-up: Pendolino to Lahti at 200, NOP.RAJ. 160 ahead */
        st->speed_kmh = 200.0f; st->jkv_permitted_kmh = 220.0f; st->jkv_cause = RT_JKV_CAUSE_NOPRAJ;
        st->jkv_target_kmh = 160.0f; st->jkv_target_dist_mm = 1850000; st->jkv_sig_known = RT_JKV_SIG_KNOWN;
        st->force_kn = 112.0f; st->te_kn = 112.0f; st->line_kv = 25.6f; st->mr_bar = 9.4f; st->bp_bar = 5.0f;
        st->ctrl_mode = 2; st->tilt_train = 1; st->tilt_ok = 1; st->tilt_on = 1; st->tilt_deg = 3.0f;
        st->s_front_mm = 48300000;
        break;
    default:
        st->speed_kmh = 96.0f; st->jkv_permitted_kmh = 120.0f; st->jkv_cause = RT_JKV_CAUSE_NOPRAJ;
        st->jkv_target_kmh = 80.0f; st->jkv_target_dist_mm = 900000; st->force_kn = 120.0f;
        st->s_front_mm = 12400000; st->jkv_sig_known = RT_JKV_SIG_KNOWN;
        break;
    }
}

/* draw the panel-local rect r at virtual (x, y), scale sc (own batch) */
static void desk_crop(int which, int rx, int ry, int rw, int rh, float x, float y, float sc, float blink)
{
    RtSimState st;
    demo_state(&st, which);
    memset(&s_dg.ctl, 0, sizeof(s_dg.ctl));
    s_dg.ctl.lever = which == PIC_PANEL ? 0.4f : (which == PIC_SM5 ? -0.4f : (which == PIC_SM3 ? 0.375f : 0.3f));
    s_dg.ctl.brake_handle = 0.0f;
    s_dg.te_max_kn = 0.0f;
    s_dg.ctl.brake_valve = RT_BV_RUNNING;
    s_dg.accel = 1;
    s_dg.drv.valve = BV_POS_RUNNING;
    ui_end();
    panel_draw_demo(&s_dg, &st, x - (float)rx * sc, y - (float)ry * sc, sc, blink, (float)rx, (float)ry, (float)rw, (float)rh);
    ui_begin(SCR_W, SCR_H);
}

static void sig_head(int kind, int lit, float cx, float top, float bottom, float sc)
{
    const ArtRect *hr = kind == 0 ? &ART_SIGNALS_HEAD_MAIN : (kind == 1 ? &ART_SIGNALS_HEAD_COMBINED : &ART_SIGNALS_HEAD_DISTANT);
    const ArtLamp *lamps = kind == 0 ? ART_SIGNALS_MAIN_LAMPS : (kind == 1 ? ART_SIGNALS_COMBINED_LAMPS : ART_SIGNALS_DISTANT_LAMPS);
    int nl = kind == 0 ? ART_SIGNALS_MAIN_NLAMPS : (kind == 1 ? ART_SIGNALS_COMBINED_NLAMPS : ART_SIGNALS_DISTANT_NLAMPS);
    int on = rt_signal_lamps(lit), i, pass;
    float x = cx - (float)hr->w * sc * 0.5f;
    Spr sp;
    if (!s_sig.ok) {                                /* no art: coloured discs */
        ui_rect(x, top, (float)hr->w * sc, (float)hr->h * sc, 0xFF181818);
        for (i = 0; i < nl; i++) {
            u32 c = (lamps[i].bit & ART_LAMP_BIT_RED) ? 0xFFFF3020 :
                    ((lamps[i].bit & (ART_LAMP_BIT_GREEN | ART_LAMP_BIT_D_GREEN)) ? 0xFF30FF60 : 0xFFFFD020);
            ui_disc(x + (float)lamps[i].x * sc, top + (float)lamps[i].y * sc, (float)lamps[i].r * sc,
                    (lamps[i].bit & on) ? c : 0xFF303030);
        }
        return;
    }
    spr_make(&sp, &s_sig, ART_SIGNALS_MAST.x, ART_SIGNALS_MAST.y, ART_SIGNALS_MAST.w, ART_SIGNALS_MAST.h);
    spr_draw_sized(&sp, cx - 2.0f * sc, top + (float)hr->h * sc - 2.0f, 4.0f * sc, bottom - top - (float)hr->h * sc, 0xFFFFFFFF);
    spr_make(&sp, &s_sig, hr->x, hr->y, hr->w, hr->h);
    spr_draw_sized(&sp, x, top, (float)hr->w * sc, (float)hr->h * sc, 0xFFFFFFFF);
    for (pass = 0; pass < 2; pass++) {
        if (pass == 1) ui_set_blend(RB_ADD);
        for (i = 0; i < nl; i++) {
            const ArtRect *lens, *gl;
            float lx = x + (float)lamps[i].x * sc, ly = top + (float)lamps[i].y * sc, r = (float)lamps[i].r * sc;
            if (!(lamps[i].bit & on)) continue;
            if (lamps[i].bit & ART_LAMP_BIT_RED) { lens = &ART_SIGNALS_LENS_RED; gl = &ART_SIGNALS_GLOW_RED; }
            else if (lamps[i].bit & (ART_LAMP_BIT_GREEN | ART_LAMP_BIT_D_GREEN)) { lens = &ART_SIGNALS_LENS_GREEN; gl = &ART_SIGNALS_GLOW_GREEN; }
            else { lens = &ART_SIGNALS_LENS_YELLOW; gl = &ART_SIGNALS_GLOW_YELLOW; }
            if (pass == 0) {
                spr_make(&sp, &s_sig, lens->x, lens->y, lens->w, lens->h);
                spr_draw_sized(&sp, lx - r, ly - r, 2.0f * r, 2.0f * r, 0xFFFFFFFF);
            } else {
                spr_make(&sp, &s_sig, gl->x, gl->y, gl->w, gl->h);
                spr_draw_sized(&sp, lx - r * 2.2f, ly - r * 2.2f, r * 4.4f, r * 4.4f, 0xFFB0B0B0);
            }
        }
    }
    ui_set_blend(RB_BLEND);
}

static void label2(float cx, float y, const char *a, const char *b)
{
    ui_text(&g_fText, cx, y, 0xFFFFFFFF, 1, a);
    if (b) ui_text(&g_fSmall, cx, y + 17.0f, 0xFFB0C0D0, 1, b);
}

static void sign_draw(const ArtRect *r, const ArtRect *box, const ArtGlyph *font, int capTop, int capH, const char *txt,
                      u32 tint, float x, float y, float sc)
{
    Spr sp;
    if (!s_signs.ok) {
        ui_rect(x, y, (float)r->w * sc, (float)r->h * sc, 0xFFE0E0E0);
        if (txt) ui_text(&g_fBig, x + (float)r->w * sc * 0.5f, y + 10.0f, 0xFF000000, 1, txt);
        return;
    }
    spr_make(&sp, &s_signs, r->x, r->y, r->w, r->h);
    spr_draw_sized(&sp, x, y, (float)r->w * sc, (float)r->h * sc, 0xFFFFFFFF);
    if (box && font && txt) {
        float w = (float)glyphs_width((const ArtGlyphT *)font, txt);
        float pen = (float)box->x + ((float)box->w - w) * 0.5f;
        float top = (float)box->y + ((float)box->h - (float)capH) * 0.5f - (float)capTop;
        glyphs_draw_s(&s_signs, (const ArtGlyphT *)font, x + pen * sc, y + top * sc, sc, tint, txt);
    }
}

static void side_text(float x, float y, const char *const *lines, int n)
{
    int i;
    for (i = 0; i < n; i++) if (lines[i][0]) ui_text(&g_fText, x, y + (float)i * 18.0f, 0xFFE0E6EC, 0, lines[i]);
}

static void hspr(const ArtRect *r, float x, float y, float sc)
{
    Spr sp;
    spr_make(&sp, &s_help, r->x, r->y, r->w, r->h);
    spr_draw_sized(&sp, x, y, (float)r->w * sc, (float)r->h * sc, 0xFFFFFFFF);
}

static void badge(int n, float cx, float cy)
{
    if (n >= 1 && n <= ART_HELP_BADGES) {
        const ArtRect *r = &ART_HELP_BADGE[n - 1];
        hspr(r, cx - (float)r->w * 0.5f, cy - (float)r->h * 0.5f, 1.0f);
    }
}

/* A2's pictures (help.bmp); returns 0 to fall back to the composed ones */
static int draw_pic_a2(int id, float y, float blink)
{
    int i;
    if (!s_help.ok) return 0;
    switch (id) {
    case PIC_SIGNALS: {
        static const struct { const ArtRect *r; const char *a, *b; } c[8] = {
            { &ART_HELP_SIG_SEIS, "Seis", "stop" }, { &ART_HELP_SIG_AJA35, "Aja 35", "35 at switches" },
            { &ART_HELP_SIG_AJA, "Aja", "go" }, { &ART_HELP_SIG_ODOTA_SEIS, "Odota seis", "next is red" },
            { &ART_HELP_SIG_ODOTA_AJA35, "Odota aja 35", "next is Aja 35" }, { &ART_HELP_SIG_ODOTA_AJA, "Odota aja", "next is green" },
            { &ART_HELP_SIG_AJA_ODOTA_SEIS, "Aja, odota seis", "combined" }, { &ART_HELP_SIG_AJA35_ODOTA_AJA, "Aja 35, odota aja", "combined" } };
        for (i = 0; i < 8; i++) {
            float x = CX0 + 16.0f + (float)i * 93.0f;
            hspr(c[i].r, x, y, 1.0f);
            label2(x + 30.0f, y + 128.0f, c[i].a, c[i].b);
        }
        return 1;
    }
    case PIC_SIGNS:
        hspr(&ART_HELP_SIGN_T101, CX0, y, 1.0f);
        label2(CX0 + 62.0f, y + 128.0f, "T-101: 80 km/h", "from the sign");
        hspr(&ART_HELP_SIGN_T102_T109, CX0 + 150.0f, y, 1.0f);
        label2(CX0 + 212.0f, y + 128.0f, "T-102 + T-109", "80 km/h in 800 m");
        sign_draw(&ART_SIGNS_T164, &ART_SIGNS_T164_TEXT, ART_FONT_NARROW, ART_FONT_NARROW_CAP_TOP, ART_FONT_NARROW_CAP_H,
                  "Krs", 0xFF000000, CX0 + 330.0f, y + 16.0f, 1.4f);
        label2(CX0 + 330.0f + 45.0f, y + 128.0f, "T-164", "station begins");
        return 1;
    case PIC_JKV: {
        static const char *const t[7] = { "your speed (needle and digits, km/h)", "red LED: permitted speed now",
                                          "yellow LED: target speed ahead (80)", "why: OPASTIN / SEIS / VAIHDE / NOP.RAJ. / VARATTU",
                                          "target speed (> 80 = 80 km/h)", "permitted speed (S 160)", "metres to the target point" };
        hspr(&ART_HELP_JKV, CX0, y, 1.0f);
        for (i = 0; i < 7; i++) {
            badge(i + 1, CX0 + 410.0f, y + 16.0f + (float)i * 26.0f);
            ui_text(&g_fText, CX0 + 424.0f, y + 8.0f + (float)i * 26.0f, 0xFFE0E6EC, 0, t[i]);
        }
        return 1;
    }
    case PIC_BALISE:
        hspr(&ART_HELP_BALISE, CX0, y, 1.0f);
        hspr(&ART_HELP_BALISE_INFO, CX0 + 270.0f, y, 1.0f);
        {
            static const char *const t[5] = { "Left: a balise group between the", "rails. Right: the antenna under the",
                                              "cab reads it; the JKV learns the", "next signal, the speed limits and", "the distances." };
            side_text(CX0 + 540.0f, y + 10.0f, t, 5);
        }
        return 1;
    case PIC_VIGIL:
        hspr(&ART_HELP_VIGIL, CX0, y + 14.0f, 1.0f);
        desk_crop(PIC_VIGIL, ART_PANEL_LAMP_AT[0].x - 4, ART_PANEL_LAMP_AT[0].y - 4, 4 * 46 + 6, 3 * 24 + 6, CX0 + 150.0f, y, 1.0f, blink);
        {
            static const char *const t[3] = { "TURVA lit (second row, right):", "press the vigilance key now.", "It blinks when the buzzer sounds." };
            side_text(CX0 + 360.0f, y + 12.0f, t, 3);
        }
        return 1;
    case PIC_STOPS:
        hspr(&ART_HELP_STOP_MARKS, CX0, y, 1.0f);
        {
            static const char *const t[5] = { "Plan view: the platform marks 1 2 3 4.", "This train is 200 m long, so it stops",
                                              "with the cab at mark 2.", "P = stop here (long-distance trains,", "short platforms)." };
            side_text(CX0 + 270.0f, y + 10.0f, t, 5);
        }
        return 1;
    case PIC_SM5: return 0;                         /* T17: drawn by draw_pic (own callouts) */
    case PIC_SM3: return 0;                         /* T23: the same */
    case PIC_PANEL: {
        float sc = CW / 800.0f;
        desk_crop(PIC_PANEL, 0, 0, 800, 200, CX0, y, sc, blink);
        for (i = 0; i < ART_HELP_PANEL_CALLOUTS; i++)
            badge(i + 1, CX0 + (float)ART_HELP_PANEL_CALLOUT[i].x * sc, y + (float)ART_HELP_PANEL_CALLOUT[i].y * sc);
        return 1;
    }
    default: break;
    }
    return 0;
}

static void draw_pic(int id, float y, float blink)
{
    if (draw_pic_a2(id, y, blink)) return;
    switch (id) {
    case PIC_SM5: {                                 /* T17: the Sm5 desk with numbered callouts */
        static const struct { int n; float x, y; } mk[11] = {
            { 1, 69, 12 }, { 2, 154, 10 }, { 3, 269, 12 }, { 4, 384, 10 }, { 5, 450, 10 }, { 6, 542, 10 }, { 7, 424, 108 },
            { 8, 464, 108 }, { 9, 524, 96 }, { 10, 624, 46 }, { 11, 712, 34 } };
        float sc = CW / 800.0f;
        int i;
        if (panel_desk() != DESK_SM5) {
            ui_rect(CX0, y, CW, 190.0f, 0xFF202830);
            ui_text(&g_fMed, CX0 + CW * 0.5f, y + 86.0f, 0xFFFF9060, 1, "(the Sm5 desk art data\\art\\panel_sm5.bmp is missing)");
            break;
        }
        desk_crop(PIC_SM5, 0, 0, 800, 200, CX0, y, sc, blink);
        for (i = 0; i < 11; i++) {
            float x = CX0 + mk[i].x * sc, yy = y + mk[i].y * sc;
            if (s_help.ok) badge(mk[i].n, x, yy);
            else {
                char t[4];
                e_snprintf(t, (int)sizeof(t), "%d", mk[i].n);
                ui_disc(x, yy, 9.0f, 0xFFFFD020);
                ui_text(&g_fSmall, x, yy - 7.0f, 0xFF000000, 1, t);
            }
        }
        break;
    }
    case PIC_SM3: {                                 /* T23: the Sm3 desk with numbered callouts */
        static const struct { int n; float x, y; } mk[13] = {
            { 1, 69, 12 }, { 2, 215, 8 }, { 3, 166, 112 }, { 4, 266, 120 }, { 5, 390, 12 }, { 6, 304, 120 }, { 7, 397, 104 },
            { 8, 430, 14 }, { 9, 620, 10 }, { 10, 792, 10 }, { 11, 614, 136 }, { 12, 690, 166 }, { 13, 762, 160 } };
        float sc = CW / 800.0f;
        int i;
        if (panel_desk() != DESK_SM3) {
            ui_rect(CX0, y, CW, 190.0f, 0xFF202830);
            ui_text(&g_fMed, CX0 + CW * 0.5f, y + 86.0f, 0xFFFF9060, 1, "(the Sm3 desk art data\\art\\panel_sm3.bmp is missing)");
            break;
        }
        desk_crop(PIC_SM3, 0, 0, 800, 200, CX0, y, sc, blink);
        for (i = 0; i < 13; i++) {
            float x = CX0 + mk[i].x * sc, yy = y + mk[i].y * sc;
            if (s_help.ok) badge(mk[i].n, x, yy);
            else {
                char t[4];
                e_snprintf(t, (int)sizeof(t), "%d", mk[i].n);
                ui_disc(x, yy, 9.0f, 0xFFFFD020);
                ui_text(&g_fSmall, x, yy - 7.0f, 0xFF000000, 1, t);
            }
        }
        break;
    }
    case PIC_SPEEDO: {
        static const char *const t[8] = { "Speedometer: 72 km/h. The red LED is at 100:", "you may drive up to 100 km/h now.", "",
                                          "The yellow LED at 50 and the JKV unit say:", "NOP.RAJ. = speed limit 50 km/h in 1200 m.", "",
                                          "The red LED will slide down towards 50:", "brake so that you stay under it." };
        desk_crop(PIC_SPEEDO, ART_PANEL_SPEEDO_FACE.x, ART_PANEL_SPEEDO_FACE.y, ART_PANEL_SPEEDO_FACE.w,
                  ART_PANEL_SPEEDO_FACE.h, CX0, y, 1.0f, blink);
        desk_crop(PIC_SPEEDO, ART_PANEL_JKV.x, ART_PANEL_JKV.y, ART_PANEL_JKV.w, ART_PANEL_JKV.h, CX0 + 230.0f, y, 1.0f, blink);
        side_text(CX0 + 400.0f, y + 20.0f, t, 8);
        break;
    }
    case PIC_SIGNALS: {
        static const struct { int kind, lit; const char *a, *b; } s[7] = {
            { 0, RT_ASP_SEIS, "Seis", "stop" }, { 0, RT_ASP_AJA35, "Aja 35", "35 at switches" }, { 0, RT_ASP_AJA, "Aja", "go" },
            { 1, RT_ASP_AJA | RT_ASP_ODOTA_SEIS, "Aja, odota seis", "go, next is red" },
            { 1, RT_ASP_AJA | RT_ASP_ODOTA_AJA, "Aja, odota aja", "go, next is green" },
            { 2, RT_ASP_ODOTA_SEIS, "Odota seis", "distant: next red" }, { 2, RT_ASP_ODOTA_AJA, "Odota aja", "distant: next green" } };
        int i;
        ui_rect(CX0, y, CW, 176.0f, 0xFF5A7088);
        ui_rect(CX0, y + 150.0f, CW, 26.0f, 0xFF4A5A3A);
        for (i = 0; i < 7; i++) {
            float cx = CX0 + 54.0f + (float)i * 108.0f;
            sig_head(s[i].kind, s[i].lit, cx, y + 8.0f, y + 164.0f, s[i].kind == 1 ? 1.2f : 1.5f);
            label2(cx, y + 180.0f, s[i].a, s[i].b);
        }
        break;
    }
    case PIC_SIGNS: {
        float sc = 1.4f;
        ui_rect(CX0, y, CW, 112.0f, 0xFF5A7088);
        sign_draw(&ART_SIGNS_T101, &ART_SIGNS_T101_TEXT, ART_FONT_SIGN_DIGITS, ART_FONT_SIGN_DIGITS_CAP_TOP,
                  ART_FONT_SIGN_DIGITS_CAP_H, "5", 0xFF000000, CX0 + 40.0f, y + 8.0f, sc);
        label2(CX0 + 40.0f + 32.0f * sc, y + 116.0f, "T-101: 50 km/h", "from here");
        sign_draw(&ART_SIGNS_T101, &ART_SIGNS_T101_TEXT, ART_FONT_SIGN_DIGITS, ART_FONT_SIGN_DIGITS_CAP_TOP,
                  ART_FONT_SIGN_DIGITS_CAP_H, "3", 0xFF000000, CX0 + 200.0f, y + 8.0f, sc);
        label2(CX0 + 200.0f + 32.0f * sc, y + 116.0f, "T-101: 30 km/h", "from here");
        sign_draw(&ART_SIGNS_T102, &ART_SIGNS_T102_TEXT, ART_FONT_SIGN_DIGITS_S, ART_FONT_SIGN_DIGITS_S_CAP_TOP,
                  ART_FONT_SIGN_DIGITS_S_CAP_H, "5", 0xFF000000, CX0 + 360.0f, y + 2.0f, sc);
        sign_draw(&ART_SIGNS_T109, &ART_SIGNS_T109_TEXT, ART_FONT_NARROW, ART_FONT_NARROW_CAP_TOP, ART_FONT_NARROW_CAP_H,
                  "800", 0xFF000000, CX0 + 360.0f, y + 2.0f + 60.0f * sc, sc);
        label2(CX0 + 360.0f + 32.0f * sc, y + 116.0f, "T-102 + T-109", "50 km/h in 800 m");
        sign_draw(&ART_SIGNS_T164, &ART_SIGNS_T164_TEXT, ART_FONT_NARROW, ART_FONT_NARROW_CAP_TOP, ART_FONT_NARROW_CAP_H,
                  "Krs", 0xFF000000, CX0 + 540.0f, y + 8.0f, sc);
        label2(CX0 + 540.0f + 32.0f * sc, y + 116.0f, "T-164", "station begins");
        break;
    }
    case PIC_JKV: {
        static const char *const t[8] = { "105 km/h, but the red LED is at 92:", "too fast! VAROITUS blinks and it beeps.", "",
                                          "OPASTIN: a red signal in 1450 m", "(> 0 = stop there; the yellow LED is at 0).", "",
                                          "S 92 = the permitted speed. Brake now,", "or the JKV brakes (JARRU) for you." };
        desk_crop(PIC_JKV, ART_PANEL_SPEEDO_FACE.x, ART_PANEL_SPEEDO_FACE.y, ART_PANEL_SPEEDO_FACE.w,
                  ART_PANEL_SPEEDO_FACE.h, CX0, y, 1.0f, blink);
        desk_crop(PIC_JKV, ART_PANEL_JKV.x, ART_PANEL_JKV.y, ART_PANEL_JKV.w, ART_PANEL_JKV.h, CX0 + 230.0f, y, 1.0f, blink);
        side_text(CX0 + 400.0f, y + 20.0f, t, 8);
        break;
    }
    case PIC_VIGIL: {
        static const char *const t[3] = { "The TURVA lamp (amber, second row, right) is lit:", "press the vigilance key now.",
                                          "It blinks when the buzzer sounds." };
        desk_crop(PIC_VIGIL, ART_PANEL_LAMP_AT[0].x - 4, ART_PANEL_LAMP_AT[0].y - 4, 4 * 46 + 6, 3 * 24 + 6, CX0, y, 1.0f, blink);
        side_text(CX0 + 220.0f, y + 12.0f, t, 3);
        break;
    }
    case PIC_STOPS: {
        static const ArtRect *const r[5] = { &ART_SIGNS_STOP_P, &ART_SIGNS_STOP_1, &ART_SIGNS_STOP_2, &ART_SIGNS_STOP_3, &ART_SIGNS_STOP_4 };
        static const char *const lb[5] = { "P: long-distance", "1: 100 m train", "2: 200 m train", "3: 300 m", "4: 400 m" };
        int i;
        ui_rect(CX0, y, CW, 112.0f, 0xFF5A7088);
        for (i = 0; i < 5; i++) {
            float x = CX0 + 50.0f + (float)i * 130.0f;
            sign_draw(r[i], NULL, NULL, 0, 0, NULL, 0, x, y + 4.0f, 1.25f);
            ui_text(&g_fSmall, x + 18.0f, y + 116.0f, 0xFFFFFFFF, 1, lb[i]);
        }
        break;
    }
    case PIC_PANEL: {
        static const struct { int n; float x, y; } mk[10] = {
            { 1, 140, 14 }, { 2, 140, 122 }, { 3, 300, 20 }, { 4, 376, 16 }, { 5, 410, 180 }, { 6, 520, 12 }, { 7, 614, 12 },
            { 8, 626, 112 }, { 9, 646, 66 }, { 10, 790, 14 } };
        float sc = CW / 800.0f;
        int i;
        desk_crop(PIC_PANEL, 0, 0, 800, 200, CX0, y, sc, blink);
        for (i = 0; i < 10; i++) {
            char t[4];
            float x = CX0 + mk[i].x * sc, yy = y + mk[i].y * sc;
            e_snprintf(t, (int)sizeof(t), "%d", mk[i].n);
            ui_disc(x, yy, 9.0f, 0xFFFFD020);
            ui_text(&g_fSmall, x, yy - 7.0f, 0xFF000000, 1, t);
        }
        break;
    }
    default: break;
    }
}

/* ---------------------------------------------------------------- API */
void help_open(int fromGame)
{
    if (!s_open) {
        sheet_load(&s_sig, "art\\signals.bmp", IMG_KEYED);
        sheet_load(&s_signs, "art\\signs.bmp", IMG_KEYED);
        sheet_load_ui(&s_help, "art\\help.bmp", IMG_KEYED);
        s_open = 1;
        s_deskOpen = panel_desk();
    }
    s_fromGame = fromGame;
    if (s_page < 0 || s_page >= NPAGES) s_page = 0;
    layout(s_page);
    log_printf(LOG_INFO, "help: open page=%d from_game=%d pics signals=%d signs=%d help=%d (x%d) lines=%d", s_page, fromGame,
               s_sig.ok, s_signs.ok, s_help.ok, s_help.k > 1 ? s_help.k : 1, s_nl);
}

void help_close(void)
{
    if (!s_open) return;
    if (s_deskOpen >= 0) panel_set_desk(s_deskOpen);   /* T17 */
    s_deskOpen = -1;
    sheet_free(&s_sig);
    sheet_free(&s_signs);
    sheet_free(&s_help);
    s_open = 0;
}

static float view_h(void) { return (float)SCR_H - 40.0f - CTOP; }

int help_input(void)
{
    int p = s_page;
    if (in_key_hit(VK_ESCAPE) || in_key_hit(VK_RETURN) || in_key_hit(VK_F1)) return 1;
    if (in_key_hit(VK_RIGHT) || in_key_hit(VK_NEXT) || in_key_hit(VK_TAB)) p = (p + 1) % NPAGES;
    if (in_key_hit(VK_LEFT) || in_key_hit(VK_PRIOR)) p = (p + NPAGES - 1) % NPAGES;
    if (p != s_page) { s_page = p; layout(p); return 0; }
    {
        /* scroll in lines; stop when the end is visible */
        float h = 0.0f;
        int i, maxTop = 0;
        for (i = s_nl - 1; i >= 0; i--) { h += s_l[i].h + 1.0f; if (h > view_h()) { maxTop = i + 1; break; } }
        if (in_key_hit(VK_DOWN) && s_scroll < maxTop) s_scroll++;
        if (in_key_hit(VK_UP) && s_scroll > 0) s_scroll--;
        if (in_key_hit(VK_END)) s_scroll = maxTop;
        if (in_key_hit(VK_HOME)) s_scroll = 0;
    }
    return 0;
}

/* -helpshot N: open help page N directly (screenshots) */
void help_set_page(int p)
{
    if (p >= 0 && p < NPAGES) s_page = p;
}

void help_draw(float blink)
{
    int i;
    float x = 20.0f, y, bottom = (float)SCR_H - 40.0f;
    ui_begin(SCR_W, SCR_H);
    draw_backdrop_plain();
    ui_text(&g_fBig, 20, 12, 0xFFFFFFFF, 0, "Help (Ohje)");
    ui_text(&g_fSmall, 780, 20, 0xFF90A0B0, 2, s_fromGame ? "the game is paused" : "Rata - Finnish train driver simulator");
    for (i = 0; i < NPAGES; i++) {                  /* tab row */
        float w = text_w(&g_fMed, s_pages[i].tab) + 14.0f;
        if (i == s_page) ui_rect(x - 4.0f, 44.0f, w, 22.0f, 0xFF406080);
        ui_text(&g_fMed, x + 3.0f, 47.0f, i == s_page ? 0xFFFFFFFF : 0xFFA0B0C0, 0, s_pages[i].tab);
        x += w + 4.0f;
    }
    ui_rect(0, 70, SCR_W, 2, 0xFFC03020);
    ui_text(&g_fBig, 20, 80, 0xFFFFD040, 0, s_pages[s_page].title);
    y = CTOP;
    for (i = s_scroll; i < s_nl; i++) {
        const HLine *L = &s_l[i];
        if (y + L->h > bottom) break;
        if (L->pic) draw_pic(L->pic, y, blink);
        else if (L->text[0]) {
            if (L->key[0]) ui_text(&g_fMed, CX0, y, 0xFFFFD040, 0, L->key);
            ui_text(L->f, L->x, y, L->col ? L->col : 0xFFE0E6EC, 0, L->text);
        }
        y += L->h + 1.0f;
    }
    if (s_scroll > 0) ui_text(&g_fSmall, 780, CTOP - 14.0f, 0xFFFFD040, 2, "more above (Up)");
    if (i < s_nl) ui_text(&g_fSmall, 780, bottom + 2.0f, 0xFFFFD040, 2, "more below (Down)");
    ui_textf(&g_fSmall, 20, (float)SCR_H - 24.0f, 0xFF8090A0, 0, "Left/Right page %d/%d   Up/Down scroll   Esc back%s",
             s_page + 1, NPAGES, s_fromGame ? " to the game" : "");
    ui_end();
}
