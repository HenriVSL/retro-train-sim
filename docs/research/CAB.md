# Sr2 cab (and Edo cab) visual reference

Status: research, 2026-11-25. Labels: **[SEEN]** = visible in a photo I actually opened, **[CAPTION]** = stated in a
photo caption/comment, **[GUESS]** = my inference or memory, verify before relying on it.

Honest limit: web search and Commons were weak (Commons API rate-limited me; search engines returned almost nothing
for JKV driver equipment). Only ONE good Sr2 desk photo was found. Everything beyond it is marked.

## Images looked at (local copies in scratchpad cabref/)

| # | URL | What |
|---|-----|------|
| 1 | https://vaunut.org/kuva/5062 (image https://kuvat.vaunut.org/b8f24f1edc9d742357e1e519a1c8490c.jpg) | "21.12.2003 Sr2 ajopöytä", Anssi Pesonen. THE key photo: whole Sr2 desk, JKV panel, speedometer, gauges. 1024x768 |
| 2 | https://vaunut.org/kuva/31594 (https://kuvat.vaunut.org/427b7158bfcdc897342d1d5482b844fe.jpg) | Sr1 3081 cab (old Soviet-built loco, 2005). Comparison only: shows the older Finnish brake-lever set and a JKV red-LED panel at the desk top |
| 3 | https://commons.wikimedia.org/wiki/File:Re_460_cab_(3934981734).jpg | Re 460 (Swiss sister) cab, Lok 2000 family. Same console style, MICAS-like colour screens, mirrored vs Sr2 |
| 4 | https://nic.funet.fi/pub/pics/railways/Finland/electric/index.html | Not a cab photo; caption of `fi-vr-sr2-helsinki-261111-pic1-full.jpg` says the Sr2 driver's desk is on the opposite side of the cabin from the Swiss version. Read as text only |

The vaunut IDs 61482 (Hankyu 3100 cab, Japan) and 31594 (Sr1) in the brief are NOT Sr2; 5062 is. No Edo cab photo
found (see Edo section).

## 1. Which side, overall layout

- **Driver sits on the RIGHT** in direction of travel **[CAPTION, #4]**, mirror image of the Swiss Re 460 (left)
  **[CAPTION]**. Photo #1 shows the seat at lower right with the controller console right in front of it
  **[SEEN]**, consistent. Finnish trains drive on the right and signals are on the right.
- The cab is a full-width cab with a service corridor behind it running through the loco **[fi.wikipedia Sr2]**.
- The desk is a low, wide, light-grey/beige plastic panel (dark brown-grey top edge) with the driver's panel
  angled toward the driver, and a **separate dark slate-blue-grey controller console** to the driver's
  right/front, in which the lever(s) move in an arc slot **[SEEN]**. The desk top has a white/light-grey front lip.
- Left of the desk (the assistant / door side) there is a separate panel with a **numeric keypad** and
  amber/yellow-outlined keys (MODE, HOME, ENTER, CLEAR) = the data/driver terminal keyboard **[SEEN]**, and a
  coiled-cord handset (radio/telephone, black) hanging at the left edge **[SEEN]**.
- On the floor: a large black carpeted/rubber **dead man's pedal plate** **[CAPTION]**, bottom centre in photo #1
  with a yellow dot at its top-left **[SEEN]**. A small red fire extinguisher sits behind the seat **[SEEN]**.
- Timetable holder (light-grey strip, lit) on the lower front edge of the left part of the desk **[SEEN + CAPTION]**.

## 2. ASCII layout (driver's view, desk as seen from the seat; positions from photo #1)

```
 left door side                                                         right side wall
 +--------------------------------------------------------------------------------------+
 |  [timetable holder, flat, light]   |                              (red mushroom: E-stop?)|
 |                                    |  [MICAS/ status display, small, dark, orange/red   |
 |  (blank grey plate)    .--------.  |   text]  [row of small green/white/amber lamps     |
 |                        |  SPEED |  |   + 2 grey push-buttons]  [numeric keypad 3x4]     |
 |                        | OMETER |  |                                                    |
 |                        | black  |  |  lamp matrix    (2 round gauges) | JKV panel:      |
 |                        | dial   |  |  (red/amber/    [brake pressure] | text display    |
 |                        '--------'  |  green squares) [ x2 needles   ] | red, 8 rows,    |
 |  [4 amber lamps]  [2 toggle sw.]   |  [bar+arc: force / line voltage] | keys either side|
 |                                    |  buttons below                   | + 3 round knobs |
 |                                    |                                  | + radio unit    |
 +--------------------------------------------------------------------------------------+
                                                         [controller console, arc slot,
 [keypad panel + handset on far left]                      black handle, small lamp cluster]
                 [dead man's pedal, floor]                                   [SEAT]
```
Order left-to-right on the sloped main panel **[SEEN]**: speedometer (far left, big) -> status display / keypad
(top middle) -> vertical bar indicators + two small round gauges + lamp matrix (middle) -> red E-stop-style mushroom
button -> JKV panel + knobs + radio (right) -> controller console below-right in front of the seat.

## 3. Instruments, one by one

**Speedometer (left, largest)** **[SEEN]**: round, **black face**, white numerals and white tick marks around about
270 degrees (start bottom-left, clockwise), **white needle**, centre has a black hub. Numbers every 20 km/h; the top of the scale
reads 200/220/240/260 on the right side **[SEEN: "260" legible; Sr2 top speed 220, display scale up to 260, GUESS
for exact range 0-260]**. A small white rectangular **digital window** (LCD/LED odometer or speed) sits in the lower
half of the dial **[SEEN]**. At the bottom of the dial a few tiny **amber/red LEDs** (and a yellow bar, lower right) **[SEEN]**.
It is mounted in a black square bezel recessed into the grey desk, a hood/shade bar above it.
This is the JKV-capable speedometer: the LED ring on its rim (red = permitted speed, yellow = target speed, per the
brief) is NOT clearly resolvable in the photo; I could only see small LED marks, and the sources I found only confirm
that the "speedometer shows permitted speed and, when ahead info exists, target speed" (Traficom/Trafi JKV text via
search result, not opened). Treat ring colours as **[GUESS from brief]**.

**Two round brake-pressure gauges (middle, above the lamp matrix)** **[SEEN]**: small, black faces, white scale,
a coloured arc/sectors along the rim (green/yellow-ish and red, hard to resolve), two needles in at least one of them
(white/one pale + one other). Probable assignment **[GUESS]**: left = brake pipe + main reservoir (2 needles, 0-10 bar,
red needle for main reservoir, white/black for brake pipe, as the Finnish standard); right = brake cylinder (0-5 bar,
one needle). Finnish practice mixes the two needles on one dial; confirm if possible.

**Two vertical bar/arc indicators (centre-left)** **[SEEN]**: one a column of tiny dots with a lit yellow-green
marker = **tractive/braking force indicator** (bar of segments, ticks both sides of zero) **[GUESS on meaning]**;
next to it a curved bright-green arc with a "V" and tick marks = **line voltage (contact wire) meter**, 0-~25 kV region
(arc, bright green LED fill, scale numbers like 5/10/15/20/25 kV unreadable) **[GUESS on scale; arc and green colour SEEN]**.

**Lamp matrix** **[SEEN]**: ~10-15 square illuminated push-lamps in red, orange/amber, green, in a grid right of
the bar indicators and under the top row (circuit-breaker open, doors, brake faults, wheelslip, etc. **[GUESS]**).
Colour convention: red = fault/stop, amber/orange = warning/status, green = OK.
Plus a row of 4 large amber-yellow square lamps/buttons lower-left, under the speedometer **[SEEN]**.

**Top status display (MICAS)** **[SEEN, small]**: a smallish dark rectangular display (about 6x3 cm) angled under a
chrome/white lip, showing dim orange/red text lines, with a short row of lamps (red, green, amber) and two grey
push-buttons beside it, and a 12-key numeric keypad (black keys, white numerals) to the right. This 2003 photo shows
NO large colour TFT; the colour screens of the Re 460 (photo #3) are a later/Swiss generation, so the Sr2 "MICAS
display" is a text/alphanumeric display in this photo. **[CAUTION: newer Sr2s or refits may have a colour display; unverified.]**

**Red mushroom button** **[SEEN]**: large round raspberry-red button at the end of the left panel, with a small red label
beside it. Probably emergency/ "hätäjarru" or tractor-cut **[GUESS]**.

**Controls on the desk top right (right of JKV panel)** **[SEEN]**: three round black knobs with white pointer
marks (the left one with curved white scale marks; the right one with blue/red thermometer symbols = heating
cold/warm), a black rotary multi-position switch with a wiper/windscreen symbol (**wipers**), two white
push-button labels, small green and red lamps, and a **round speaker/horn-grille plate** on the wall
(the cab loudspeaker for the radio). A built-in radio unit (cassette-sized, black, with a small display) sits
below the JKV panel **[SEEN]**.

**Controller console (the part driven by the driver's right hand)** **[SEEN]**: dark slate-blue-grey,
sloped box at the driver's right front; on its top a wide arc slot with scale ticks, a **black wide, squarish
handle** (the combined traction/brake lever as in the Re 460, photo #3, which has a similar big handle on the
equivalent console) **[SEEN; function GUESS from Lok 2000 practice]**. Beside it a smaller black knob and a
small red thing (probably the brake-valve or release handle) peeking behind **[SEEN, function GUESS]**. A small
cluster of lamps (red/amber) with push buttons at the back-left corner of the console **[SEEN]**.
For a stylised panel, only the instrument fascia matters; the lever can be a 2D handle in an arc slot.

Where are pantograph / main breaker, horn, vigilance, doors? **[GUESS, not verifiable from the photo]**: pantograph
and main breaker switches are normally lit rocker/push-button pairs on the desk (Lok 2000: pushbutton sets at the
left of the desk, near the lamp matrix; the Sr1 photo #2 shows a row of white rocker switches on the far left
panel for such functions). Horn is a lever/pedal or a button on the controller console; vigilance (dead man) is
the floor pedal **[CAPTION]**. Door controls: side-door buttons on the lower-left panel. Mirror release: **yellow
button** **[CAPTION]**.

## 4. JKV driver panel (ATP, Ebicab-based)

From photo #1 (zoomed) **[SEEN]**: a tall, narrow black unit, top-right of the desk, with a logo plate that reads
approximately "EBI?? TDR" (Ebicab/Bombardier-Adtranz-style "TDR" = text display?; legible only as "EBI.. TDR")
**[GUESS on exact name]**. Face: a **red LED/segment text display of 8 lines** (each line a red dotted text, the
2nd/3rd with short numbers at the right, likely distance in metres / speeds) with a **column of small red
square push-keys on both the left and the right side of the display** (8+8) and a row of **4 keys at the bottom**
plus a small slot/key-switch at the very bottom with a key ring **[SEEN]**. So in this 2003 photo the text is
**RED**, not yellow. Yellow text + red distance digits (from the brief) probably describes the later/other
unit generation or Sr1 JKV panel; I could not confirm. In the Sr1 photo (#2) a similar small narrow panel with a
red vertical LED column sits at the right of the desk top **[SEEN]**.

Use for art: dark panel, red dotted text, 16 red keys with tiny white labels, one key slot.

JKV facts (not photos): speedometer shows permitted speed (and target speed when known); flashing text + sound
on overspeed; service braking at the braking limit; without JKV max 80 km/h; international name ATP-VR/RHK;
balise-based Ebicab **[search summaries of Traficom/fi.wikipedia, not opened in full]**.

## 5. Gauge suggestions for a drawn panel (ranges are partly GUESS)

- Speedometer: 0-260 km/h scale printed (loco 220), black face, white numbers every 20, white needle,
  small digital window, red ring LED = permitted, yellow = target (**GUESS from brief**).
- Brake gauge A: brake pipe + main reservoir, 0-10 bar, two needles (white + red) **[GUESS]**.
- Brake gauge B: brake cylinder, 0-5 bar (or 0-10), one needle **[GUESS]**.
- Force indicator: vertical LED bar centred on 0, traction up/brake down, yellow-green **[SEEN look, GUESS scale]**.
- Line voltage: bright green arc LED, 0-30 kV, normal 25 kV (Finland 25 kV 50 Hz; the quarter mark) **[GUESS scale]**.
- Palette: desk light warm grey (#8a8780-ish), dark console blue-grey (#3b4650), instrument faces near-black,
  white numerals, amber (#ff8a00), red (#d02020), green (#30c030) lamps.

## 6. Edo cab note

No photo found. **[GUESS]**: Edo push-pull cab (cab car at one end of a double-deck coach, driver sits on the same
side, desk smaller than a loco desk, similar Lok 2000-style controls driving the Sr2 via train bus; has JKV
unit, speedometer, brake gauges, mini display, controller console). Controls-wise the game can reuse the Sr2 desk
with fewer lamps. A RailPictures photo of an Edo at Paltamo exists (https://www.railpictures.net/photo/859456,
exterior only, not opened). Best next step: browse vaunut.org's Edo category and the 2013 vaunut article about the
new Edo steering car.

## 7. Confirmed vs guessed

Confirmed: driver right; layout order; speedometer round/black/white; photo-based look of JKV panel (red text, side keys);
two round gauges + vertical bar + green arc; amber/red/green lamp matrix; keypad; dead-man pedal; yellow mirror button;
controller console arc with black handle.
Guessed: exact gauge ranges/needle roles, LED ring colours, lever functions, switch locations, Edo cab, yellow-text JKV,
colour MICAS screen in Sr2.
