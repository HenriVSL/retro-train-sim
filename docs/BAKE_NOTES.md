# Route bake notes (T1): how the paths are made, assumptions, known gaps

Tools: `tools/infra_fetch.py` (download + cache), `tools/routebake.py` + `rb_infra.py` + `rb_objects.py`
+ `rb_geom.py` (bake; `rb_geom` = T9 geometry smoothing, vertical curves, curvature) + `rb_vtrk.py` (T12 neighbouring
tracks), `tools/rrp.py` (file I/O), `tools/plotroute.py`, `plotgeom.py`, `plottracks.py` (PNG checks). Formats: `docs/FORMAT.md`.

## Rebuild
```sh
cd ~/Documents/86box/Shared/dev/rata
python3 -I tools/infra_fetch.py all 2026-11-24      # only downloads what is missing in tools/cache
python3 -I tools/infra_fetch.py infra ke_lh         # T21: Kerava - Lahti tiles (+ `osm ke_lh`)
python3 -I tools/routebake.py                       # all services -> data/services/*.rrp/.svc/.log.txt
/usr/bin/python3 -I tools/plotroute.py              # docs/plots/*.png (Pillow lives in the 3.9 user site)
/usr/bin/python3 -I tools/plotgeom.py               # docs/plots/*_geom.png: source vs smoothed geometry (T9)
/usr/bin/python3 -I tools/plottracks.py             # docs/plots/*_tracks_<hki|psl|tkl|ke|ri>.png: VTRK + signals (T12)
/usr/bin/python3 -I tools/plottraffic.py            # docs/plots/*_traffic.png: oncoming/ghost time-s lines, lane (T15)
clang++ -std=c++98 -Wall -Wextra -pedantic -Icore -o /tmp/test_pathload core/tests/test_pathload.cpp \
    core/rt_pathload.cpp core/rt_svc.cpp core/rt_arena.cpp && /tmp/test_pathload data/services/*.rrp data/services/*.svc
```
The bake is deterministic for a given cache (no network, no clock except the META bake date).

## Sources (pinned)
- Infra-API **0.8 revision 16606**, time instant `2026-11-22T22:00:00Z` (what `/latest/` redirected to on
  2026-11-25). Corridor Helsinki–Riihimäki: 41 tiles of 4 x 4 km covering a 1.5 km buffer around the station
  chain HKI–PSL–...–RI; layers `raiteet`, `elementit` (opastin, baliisi, vaihde, puskin, liikennepaikanraja,
  sahkoistyspaattyy, erotusjakso, ryhmityseristin, seislevy in one request), `laiturit`, `tasoristeykset`,
  `tunnelit`, `sillat`, `kilometrimerkit`; `rautatieliikennepaikat` and `liikennepaikanosat` once for the
  corridor bbox. ~300 requests, sequential, 1 s apart, gzip, `Digitraffic-User` header, retry with backoff.
- Rail API: `trains/2026-11-24` (whole day, 21 MB, for timetables + ghosts), `compositions/2026-11-24`
  (whole day), `metadata/stations`.
- OSM Overpass: `railway=signal` nodes in the corridor bbox (ODbL), **lookup only** for aspect bits.
- Every file with URL, size and fetch time: `tools/cache/SOURCES.txt`.

## Services (date 2026-11-24, a normal Tuesday; times local EET)
| id | train | run | consist (compositions API) | length | path |
|---|---|---|---|---|---|
| `ic93_20261124` | IC 93 (HKI–JY) | HKI 09:00 tr 8 – PSL tr 3 – TKL tr 2 – RI 09:50 tr 4 | Sr2 + Ed Eds ERd CEd Edo | 152 m | 71.649 km |
| `ic183_20261124` | IC 183 (HKI–TPE) | HKI 20:00 tr 7 – PSL tr 3 – TKL tr 2 – RI 20:50 tr 4 | Sr2 + Ed Ed Ed Eds ERd CEd Edo | 205 m | 71.650 km |
| `ic142_20261124` | IC 142 (KUO–HKI) | RI 12:06 tr 1 – TKL tr 1 – PSL tr 5 – HKI 12:59 tr 10 | Sr2 + Edo CEd ERd Edfs Ed Ed | 178 m | 71.524 km |
`consist` names: `ic_sr2_7ed` exists (T2); `ic_sr2_5ed` and `ic_sr2_6ed` need consist files (or the loader can
build them from the `composition` line). IC 142 runs push-pull: `lead Edo` (cab car first towards Helsinki).

**T15 (2026-11-28): nine services**, all from the same day (the three above unchanged in id/train/times):
| id | train | run | consist | length | path |
|---|---|---|---|---|---|
| `ic80_20261124` | IC 80 (JY-HKI) | RI 08:06 tr 1 - TKL tr 2 - PSL tr 5 - HKI 08:59 tr 10 | Sr2 + Edo CEd ERd Eds Ed Ed (push-pull, lead Edo) | 178 m | 71.5 km |
| `ic93_20261124` | IC 93 | HKI 09:00 tr 8 - RI 09:50 tr 4 | Sr2 + Ed Eds ERd CEd Edo | 152 m | 71.6 km |
| `ic142_20261124` | IC 142 | RI 12:06 tr 1 - HKI 12:59 tr 10 | Sr2 + Edo CEd ERd Edfs Ed Ed (lead Edo) | 178 m | 71.5 km |
| `ic151_20261124` | IC 151 (HKI-JY) | HKI 15:00 tr 9 - PSL tr 3 - TKL tr 2 - RI 15:50 tr 4 | Sr2 + Ed Eds ERd CEd Edo | 152 m | 71.6 km |
| `ic86_20261124` | IC 86 (JY-HKI) | RI 17:06 tr 1 - TKL tr 1 - PSL tr 5 - HKI 17:59 tr 10 | Sr2 + Edo CEd ERd Eds Ed (lead Edo) | 152 m | 71.5 km |
| `ic183_20261124` | IC 183 | HKI 20:00 tr 7 - RI 20:50 tr 4 | Sr2 + Ed Ed Ed Eds ERd CEd Edo | 205 m | 71.7 km |
| `k9065_20261124` | K 9065 | HKI 07:11 tr 3 - 13 stops - KE 07:45 tr 5 | Sm5 Sm5 (2 units, consist `sm5x2`) | 150 m | 28.8 km |
| `k9128_20261124` | K 9128 | KE 10:32 tr 5 - 13 stops - HKI 11:06 tr 2 | Sm5 (1 unit, `sm5x1`) | 75 m | 28.8 km |
| `k9289_20261124` | K 9289 | HKI 18:01 tr 3 - 13 stops - KE 18:35 tr 5 | Sm5 Sm5 (2 units, `sm5x2`) | 150 m | 28.8 km |
- IC choice: Sr2-hauled ICs that **stop** at Riihimaki (many northbound Oulu/Vaasa/Rovaniemi ICs pass it without a
  commercial stop, e.g. IC 37 / 27 / 47 / 51: no track at RI, the bake needs one). Morning / midday-afternoon / evening
  in each direction. IC 80 runs through Tikkurila on track 2 (the northbound track) in the data; kept as it is.
- **Sm5:** the 2026-11-24 data has **no Sm5 on the R or D lines** (R = 78 Sm4 + 10 Sm2 compositions, D = Sm4); Sm5 runs
  the HSL lines (A, E, I, K, L, P, U, Y). The Sm5 line in this corridor is the **K line Helsinki - Kerava** on the city
  tracks (all 13 stations, 34 min, 1 or 2 units), so the three commuter services are K trains. The path baker handles
  them like the ICs (waypoints = their platform tracks: HKI 3/2, PSL 2/1, city platforms 3/4, TKL 5/6, KE 5).
  Helsinki's official position is > 50 m from platform track 3: the station's path position is the centre of our
  platform there (fallback added to `build_stations`, only used when the projection fails).
- Multiple units: `composition` lists one name per unit, no `+` (`Sm5 Sm5 (2 units, max 160 km/h)`), `lead Sm5`,
  `line K`, `kind HL`; `consist sm5x1` / `sm5x2` (T16's consist files; the sim builds the consist from `composition`).

## Track model and graph
- A track (`raide`) is an Infra polyline; `d` = metres along it. ratakm is only a label: each track gets a
  ratakm->d calibration per line number from all elements on it that have both a coordinate and a ratakm
  (switches, signals, balises, buffers...; longest monotone subsequence, linear interpolation, slope +-1 beyond
  the ends). Speed-limit intervals, height points, gradient points, platforms and structures are placed
  through this calibration; signals/balises/switches use their own coordinates (projected).
- Graph: tracks are cut at switch points and at plain track joints (track ends within 0.5 m of each other
  without a switch). A move between two edges at a junction is allowed when the legs leave the junction in
  nearly opposite directions (dot < -0.5 on an 8 m chord) **and** the tracks are the same, or the switch's
  `raideyhteydet` lists the pair, or the junction is a plain joint. This gives etu<->taka and etu<->vasen/oikea
  and forbids taka<->vasen. Diverging = a vasen/oikea role; for slips/crossings (`krv`, `srr`, roles a-d)
  the most opposite leg on a 30 m chord is straight, the others diverge. Facing = the move had a choice.
- 668 tracks, 1377 edges, 831 switches in the corridor.

## Path resolution
- Waypoints = timetable points with a commercial track number (stops **and** passes that have one, e.g.
  JP 3, SAU 3, JK 2): the Infra platform (`laiturit`) with that `kaupallinenNumero` at that station part, and
  the graph edges of its track that overlap it. Points without a platform (e.g. PUR passing track) are skipped
  with a log warning.
- Dijkstra over (edge, direction) between consecutive waypoints. Cost = running time at the LOCO limit (35 km/h
  where no data), x1.3 on non-main tracks, +15 s per diverging switch, +0.5 s per junction, a right-hand
  running tiebreak (+2 s when the single parallel main track within 6 m lies on our right), and x3 + 30 s on
  tracks signalled only against us (none on this line: it is signalled both ways throughout).
  Result: the long-distance tracks (LKR/LsR at Helsinki–Kerava, then the eastern track northbound / western
  southbound on the double track) with right-hand running, matching the timetable tracks.
- Path start = start of the first platform's edge (Helsinki: the buffer end; Riihimäki: the switch behind
  the platform). Path end = end of the destination platform's edge (Helsinki: buffer end; Riihimäki: next
  switch).

## Profiles
- **Speed:** per class, see FORMAT 1.3. Overlapping entries -> per-class minimum; `suunnattu` entries only for
  our direction; `PT09` -> TS9 slot (180 km/h at km 52.0–53.3 on line 003). Diverging switch caps: all classes
  at the switch's `nopeus` over its length (estimated from the curve radius: 1.3 x sqrt(2 R 1.6 m), 20–90 m),
  from the tip forwards when facing, behind the tip when trailing. Gaps with no data inherit the previous
  limits (none on these paths).
- Observed: Helsinki yard 20 -> 50/35 -> 60, Pasila 60–80, 120/140 to Käpylä, 160 to Tikkurila, a 50 km/h
  stretch at Tikkurila platforms (km 15.8–16.1 in the data, both directions), then **200 km/h for LOCO and EMU
  from Hiekkaharju to Kerava**, LOCO 170/160 Kerava–Järvenpää, 200 to Hyvinkää, LOCO 190/160/150 into
  Riihimäki, 60 into the Riihimäki platform tracks. The IC trains themselves are limited to 160 km/h
  (composition `maximumSpeed`).
- **Height/gradient:** `korkeuspisteet` (N2000) on the path tracks, merged when closer than 15 m, linear between;
  gradient = dz/ds with the path's own s. Compared with the published `kaltevuudenmuutospisteet`: agree within
  1.5 permille except 3 spots (max 4.6 permille, short merged points in yards). Range 3.4 m (Helsinki) to
  115.6 m (south of Hyvinkää), gradients -10..+10 permille.
- **Curvature:** see FORMAT 1.3 (since T9 from the smoothed centreline). Min radius 500–600 m (Helsinki/Riihimäki
  throats); main line 1000–5000 m.
- **Vertical curves (T9):** parabolic, radius 15000 m at every gradient change (see FORMAT 1.3 GRAD).

## Objects and generated signs (RATO 17 2016 rules, see RULES.md A6)
- **Signals:** type mapping in FORMAT 1.4. Direction from `suunta` (nouseva/laskeva) and the track's ratakm
  orientation; signals facing the other way on our track get BACKSIDE. Side from `puoli` (or the actual
  offset). Parallel-track train signals facing us within 25 m: OTHER_TRACK.
- **Aspect sets:** FORMAT 1.5. About 45 signals per path matched in OSM.
- **Balise groups:** the Infra data mostly lists one element per JKV balise group (the A/B pair is not
  split); elements of the same type within 8 m are merged anyway. Groups facing the other way are dropped.
- **T-101 speed sign:** at every change of the LOCO limit (EMU if LOCO missing) to a value 10–70 km/h
  (decreases and increases); higher limits are JKV-only (no sign). A change within 8 m of a facing switch tip
  puts the sign 15 m after the tip (rule: 10–40 m after the tips, speed valid from the tips).
- **T-102 advance sign + T-109 plate** (rule changed 2026-11-25, main session, after play-tests: the 1200 m sign
  before Tikkurila's 160 -> 50 came too late for a 470 t IC, which needs ~2.1 km): for **every** drop of the LOCO
  limit (EMU if LOCO missing) by more than 30 km/h, **also drops to > 70 km/h** that have no T-101 (JKV-only; the
  advance sign is a help for the player, flag GENERATED like all generated signs). Distance before the drop =
  max(1200 m, braking distance from the higher speed to the new one at 0.5 m/s^2 + 10 s at the higher speed),
  capped at 2000 m (RATO 17: 600–2000 m). "Higher speed" = the highest limit between the sign and the drop
  (re-evaluated when the sign moves into a faster stretch). Where the path start is closer than that: as far as
  the path allows (sign at s >= 50 m) but >= 600 m, with a T-109 plate = distance rounded down to 100 m when
  < 1200 m. Examples: 160 -> 50 at Tikkurila: 44.4 m/s, (44.4^2 - 13.9^2) / 1.0 + 444 = 2224 m -> 2000 m (was
  1200 m); 200 -> 160 (IC 142 near Kerava, Hiekkaharju): 1.25 km braking + 556 m -> 1800–2000 m.
  Count: IC 93 / IC 183 2 each (the 50 before Tikkurila at 2.0 km, 60 into Riihimäki at 2.0 km); IC 142 6
  (was 3), of which 3 JKV-only (160, 160, 80). The sim does not read T-102: autopilot hashes unchanged.
- **T-166:** 600 m (rule 400–800 m) before the first platform of each station on the path (no `me` objects in
  Infra for this route).
- **T-164/T-165:** at Infra `liikennepaikanraja` elements on the path; start/end decided by testing points
  25 m ahead/behind against the station's area polygon.
- **Stop marks:** platforms >= 150 m get T-272 marks centred on the platform: mark N (train <= N x 100 m) at
  platform centre + N x 50 m (option b of RATO 17 17.8.4). Platforms < 150 m: T-271 "P" 5 m before the end.
  Terminus (Helsinki, buffer end within 60 m): one "P" 10 m before the platform end. Our stop = smallest
  N >= length/100 (152 m -> "2", 178 m -> "2", 205 m -> "3"). Real mark positions are not in the data.
- **Level crossings:** 3 on each path, all staff/boarding crossings ("Pasila nousupaikka", "Pukinmäki
  nousupaikka", "Riihimäen välilaituri II"); the main line has no road crossings.
  **Bridges/tunnels:** railway-over structures only (~80 bridges incl. underpasses, e.g. Vantaanjoen ratasilta;
  1 "tunnel" = the Pasila station building over the tracks, 169 m).
- Not in the data / not produced: neutral section lengths (9 points only), T-115, JKV borders, warning signs,
  temporary speed restrictions (Jeti). Commuter formation marks T-273..275: generated since T15 for commuter services
  (see "Commuter formation marks (T15)").

## Ghost trains
Trains of the same date (not cancelled, not ours) with >= 2 timetable points among our path's stations in
increasing-s order (same direction). At each of our stations where both the ghost's commercial track and our
platform numbers there are known, a different track means "not on our path here"; the ghost's stretch = the
longest run of its points without such a mismatch. Kept if that stretch has a positive track match, or the
train is long-distance/cargo or commuter line R/D/T/Z/M/Y (which use the long-distance tracks), and its times
overlap our run +-30 min. Heuristic: between known tracks a ghost is assumed to stay on our path. 10–14 ghosts
per service (IC/S/R/Z, PYO, cargo). Times are scheduled times (no actuals).
**T19:** for a commuter service on the city tracks (our line not R/D/T/Z/M/Y, e.g. K) the long-distance / cargo /
R-D-T-Z exception does not apply: a ghost needs a positive track match (they run on the long-distance tracks beside
the city tracks; play-test 4: R 9635 on the K path Louhenpuisto-Puistola held K 9065's signals at Seis). K 9065 / 9128
/ 9289: 21 / 20 / 21 -> 12 / 11 / 12 ghosts (K trains only). The `.rrp` files and the IC services are unchanged
(re-bake byte-identical). Open: P/I ring-rail trains share the city tracks Pasila-Hiekkaharju but are not among the K
services' ghosts (before T19 neither; not investigated).

## Re-bake 2026-11-25 (T3)
`sm` -> `STOP_BOARD`, `al`/`jp` -> `ROUTE_END` (were `SIG_SHUNT`), Infra `seislevy` -> `STOP_BOARD`, `ryhmityseristin`
-> `GROUP_ISOLATOR` (7 per path, point objects). The three services were re-baked (`.svc` unchanged, `.rrp` +7
objects each, object indices shifted; balise links recomputed) and `test_pathload` passes. No stop boards / route
end boards lie on the three paths.

## Checks done (2026-11-25)
- `test_pathload` loads all three `.rrp` and `.svc` through `rt_path_load`/`rt_svc_load`: sorted, continuous
  geometry (no xy jump longer than the s step), 0..length spans; negative tests for bad magic.
- Station positions on the northbound paths (km): PSL 3.07, KÄP 5.68, ML 10.74, TKL 15.70, KRS 22.57,
  KE 28.70, JP 36.62, JK 47.77, HY 58.63, RI 71.24 (expected roughly 3/16/29/38/59/71: OK; km along the
  geometry are shorter than ratakm in places). Southbound mirror: RI 0.29, HY 12.90, KE 42.82, TKL 55.83,
  PSL 68.45, HKI 71.52.
- Plots `docs/plots/*.png` reviewed: yard limits low at both ends, main line 120–200, platforms and stop marks
  at the right stations, signals P (northbound) / E (southbound) in sequence, path continuous.

## Geometry smoothing (T9, 2026-11-25)
**Problem (play-test):** track and train "jump sideways". The drawing geometry was the raw Infra polyline: median
31 m between points, gaps up to 446 m, heading change per vertex on open line median 0.43 deg, p90 1.5, **max 24 deg**.
The worst kinks are joggles at track joints / switch points: a 0.5 m segment at 24 deg = a 0.2 m sideways step where
two Infra track polylines meet; the rest is vertex noise of a few cm. Drawn by linear interpolation, every vertex
was a visible kink and the camera heading snapped.

**Method** (`tools/rb_geom.py`, called from `rb_objects.smooth_geometry` after the height profile):
1. Sample the source path polyline every ~5 m of s (s unchanged everywhere: path length, objects, stations).
2. Discrete smoothing spline per coordinate: minimise `sum w (X - Q)^2 + mu sum (second difference of X)^2` with
   `mu = lambda / h^4`, `lambda = (160 m / 2 pi)^4`: a low-pass filter in s with a 160 m cut-off wavelength. Joggles
   and vertex noise vanish; real curves pass unchanged (an R 300 m arc is a 1885 m wavelength in x(s), y(s):
   radius error < 0.01 %). Positional fit = no heading drift, stations and signals stay on the line.
3. Two Huber passes (c = 0.5 m) against single bad vertices, then tolerance passes: where the fit is > 1.35 m from
   the source polyline the local weights (+-40 m) are doubled and the fit repeated (needed once, at the Helsinki
   throat km 0.62, an S-bend through the yard).
4. Pentadiagonal LDL^T in pure Python, < 0.1 s per path. Ends pinned.
5. GRAD gets vertical curves (above); GEOP z = the GRAD height at each point. CURV from the smoothed line.
`rt_path_geo` (core/rt_path.cpp, drawing only) now interpolates position with a cubic Hermite (Catmull-Rom
tangents scaled for the s spacing) and returns the derivative heading, so neither has a kink at the points.

**Metrics** (bake log `data/services/<id>.log.txt`; heading change per 5 m = the line resampled every 5 m of s;
max offset = distance of every smoothed point from the source polyline; plots `docs/plots/<id>_geom.png`):
| | IC 93 | IC 183 | IC 142 |
|---|---|---|---|
| points (source vertices -> GEOP) | 2152 -> 14331 | 2151 -> 14331 | 2093 -> 14306 |
| max heading change per 5 m, before -> after | 8.69 -> 0.50 deg | 4.76 -> 0.50 deg | 6.42 -> 0.59 deg |
| p99 heading change per 5 m | 1.32 -> 0.32 deg | 1.29 -> 0.32 deg | 1.19 -> 0.32 deg |
| max offset from the source | 1.14 m (HKI throat; else < 0.6) | 0.58 m | 1.00 m (HKI throat) |
| min radius of the smoothed line | 591 m | 591 m | 503 m |
| CURV segments / min radius, before -> after | 1699 / 550 -> 1353 / 600 m | 1712 / 550 -> 1364 / 600 m | 1582 / 475 -> 1229 / 500 m |
| GRAD segments; max height change from vertical curves | 131 -> 517; 0.13 m | 131 -> 517; 0.13 m | 126 -> 496; 0.17 m |
| smoothed length vs s axis | 71647.26 / 71648.93 m | 71648.53 / 71650.04 m | 71522.28 / 71523.88 m |
| `.rrp` size (was) | 274 KB (71 KB) | 274 KB (71 KB) | 271 KB (68 KB) |
Per vertex (as the play-test measurement): max 24 deg before; after, max 0.51 deg between consecutive stored points
(float32 data, 5 m apart; = the tightest curves, R ~ 560 m), p99 0.32. Through `rt_path_geo` sampled every 0.5 m:
max heading change 0.06 deg per 0.5 m (was 29.8 deg at a joggle); `|z - rt_path_height|` <= 1.5 cm.
The 0.32 deg p99 is simply the main-line curves (R 900–1000 m); on straights the heading change is ~0.01 deg.

## Virtual JKV repeater balise groups (T9, 2026-11-25)
After a standstill the JKV assumes the next signal shows Seis until the next info point (RULES B4). Real lines have
repeater points (toistopiste) so a train leaving a platform soon learns the exit signal's aspect; Infra lists a few
(PSL track 3, TKL track 2, RI track 4), but 5–50 m *before* the stop mark our trains use, so they are behind us. Without them the train crept under the
10 km/h supervision until its antenna reached the exit signal's group: Pasila 120 m, ~35–45 s.
Rule (`ObjBuilder.repeaters`, after the stops are known): a `BALISE_GROUP` (aux2 = 1 repeater, flag GENERATED,
aux = the next train signal) **20 m after every stop mark and after the service start position**, when
- the next facing train signal (main, combined or block) is >= 50 m ahead of the mark, and
- no info point lies within 40 m after the mark (a balise group, or the JKV's virtual point 10 m before a signal
  that has no group within 60 m before it, as `rt_jkv` builds them).
The task text asked for 30–50 m after the mark and "next signal > 200 m"; at Pasila and Tikkurila the exit signal
is only 80–200 m ahead and a real group lies between, so that rule generated nothing. 40 m still left ~18 s of creep
at Pasila for the 205 m IC 183 (stopping at mark "3", 80 m before the signal); 20 m reads ~6 s after starting.
Count: 19 (IC 93), 19 (IC 183), 8 (IC 142), at HKI, PSL, TKL, JP, SAU, JK, RI (marks for every train length).
`rt_jkv` treats every `BALISE_GROUP` as an info point (docs/SIGNALS_JKV.md 3): reading one tells all signals up to
the first Seis within the next info point + the information distance, so the repeater is an info point for the
exit signal (and beyond). A repeater within 60 m before its signal counts as that signal's group (no virtual point).
Effect (autopilot, 1 s track, time from starting until the front is 300 m past the stop mark; before = the pre-T9
files with today's core): IC 93 PSL 70 -> 33 s, TKL 75 -> 34 s; IC 183 PSL 63 -> 39 s, TKL 73 -> 35 s; IC 142 TKL
47 -> 35 s, PSL 37 -> 37 s (time below 12 km/h: 36–38 s -> 5–10 s). The HELPFUL JKV mode gives 33–37 s everywhere.

## Neighbouring tracks (T12, 2026-11-25)
**Why:** the front end drew only our own track, while the other-track signals (OTHER_TRACK) stood beside empty
ground (in Helsinki several signals side by side). `.rrp` v2 adds `VTRK` + `VTPT` (FORMAT 1.6): every track within
60 m of the path, drawing only. Code: `tools/rb_vtrk.py`, called from `rb_objects.write_outputs` after GEOP.

**Method:**
1. Candidates: graph edges (tracks cut at switches and joints) not used by our path with a point within 75 m of the
   smoothed path. Edges, not whole tracks: the unused remainder of a track our path partly runs on is included.
2. Chains: from the longest main-track edges down, follow the straight (non-diverging) continuation through switches
   and joints while the next edge is a free candidate; stop when the straight way is our path, another chain or out
   of the corridor. Diverging legs (crossovers, turnout curves) become their own chains. ~255 chains per service.
3. Smoothing: `rb_geom.smooth_xy_at` (the T9 spline, now callable on any sample grid; GEOP output unchanged
   byte for byte), cut-off 160 m for chains of main tracks only (as GEOP) and **80 m for chains with side/yard
   tracks** (with 160 m the tight yard S-bends and R 190 m turnouts were pulled up to 1.3 m off the source and
   joining chains needed 2.3 m snaps). Each chain is padded with up to 100 m of its straight continuation (any
   track, also our path) at both ends, smoothed, then trimmed: a 40 m crossover curve keeps its shape instead of
   becoming a chord. The 0.2 m joggles at joints and the up-to-2 m offsets between the cut points of different
   tracks at a switch disappear. Max distance from the Infra polylines 1.07 m (Helsinki throat; else < 0.6 m).
4. Joins: a chain end at a node shared with our path is moved onto the smoothed GEOP line; an end at a node of
   other chains onto the reference chain there (one passing through the node, else the lowest-numbered chain ending
   there: no mutual snapping); offsets blended out with a smoothstep over max(30 m, sqrt(12000 D)) (added
   curvature < 1/2000 m), at most 70 % of the chain. Three passes (path/earlier chains, later chains, re-snap onto
   chains that moved). ~400 snaps per service, max 1.04–1.22 m (Helsinki throat, where GEOP itself is 1.1 m off
   the source). Result: PATH ends lie within 1 mm of GEOP (xy and z), VTRK-to-VTRK ends within 2 cm / 7 mm.
5. Clip to 60 m from the smoothed path (fragments < 12 m dropped); split where kind or electrification changes.
6. Heights: z = the path height (GRAD) at the nearest path point + dz, dz = (the track's own Infra height - path
   height) where the track has `korkeuspisteet` (106 of 248 main tracks, 2 others), interpolated along the chain,
   0 at ends on our path and the joined chain's dz at ends on other chains, ramped at <= 10 permille (30–300 m).
   Not compared where our path has no height points (it is flat-extrapolated there). Parallel tracks: |dz| median
   1 cm, p90 0.13–0.19 m. Grade separations keep their level: Kehärata at Tikkurila–Hiekkaharju +9.6 m, the Lahti
   line flyover at Kytömaa +8.8 m, the Vuosaari freight line at Kerava -2.9 m; Pasila's city/eastern tracks
   +1.2–1.5 m (consistent over several tracks in the data). Joined levels iterate to < 5 mm (<= 6 passes).
7. Thinning: keep a 5 m sample when the chord would leave the skipped samples by > 2 cm (xy) / 1 cm (z) or exceed
   20 m. Points 4.8–20 m apart; max heading change between stored points 1.79 deg per 5 m (Riihimäki yard
   turnouts, R ~160 m); max gradient 18.9 permille (the Kehärata ramp).
Kind: `main` = Infra pääraide; `yard` = use säilytys/seisonta/huolto/palvelu or the yards ILR, PSLT, PAU, RILA, RIT,
HYT; else `side`. `electrified` = Infra sahkoistetty.

**Result** (bake logs; plots `docs/plots/<id>_tracks_{hki,psl,tkl,ke,ri}.png`: 1:1 top view + straightened s/lateral
view with all signals):
| | IC 93 | IC 183 | IC 142 |
|---|---|---|---|
| VTRK tracks / points | 266 / 17 920 | 264 / 17 895 | 261 / 16 757 |
| km main / side / yard | 202.0 / 29.9 / 23.1 | 201.9 / 29.7 / 23.1 | 203.5 / 27.9 / 23.0 |
| electrified / linked (to our path) / dead ends | 224 / 261 (67) / 43 | 222 / 258 (63) / 42 | 221 / 257 (53) / 42 |
| `.rrp` size (before T12) | 492 KB (274 KB) | 492 KB (274 KB) | 476 KB (271 KB) |
Sanity (plots): Helsinki 15 parallel tracks at the platform ends (incl. ours; the station has 19 platform tracks,
the outermost lie beyond 60 m), in pairs 5 m / 11 m apart, fanning into the throat with the crossovers; Helsinki–Pasila 6–8 parallel tracks + the Ilmala yard edge;
Pasila the platform tracks spreading on the east side; quadruple track to Kerava (4 tracks + the Vuosaari freight
line joining at Kerava, the Lahti line leaving at Kytömaa); Tikkurila the platform tracks and the Kehärata tracks;
double track Kerava–Riihimäki; Riihimäki the platform tracks and the RILA marshalling-yard fan.

**Other-track signals:** Infra signal points lie on their track's centreline (all 1168 signals in the corridor: offset
0.0 m), so the T1 `lateral_mm` of OTHER_TRACK signals (= the raw offset of that point) put them **on the neighbour's
rails** (within 0.5 m of the drawn track's centreline). Now `lateral_mm` = the drawn VTRK track's offset at `s` +
2.8 m to the Infra side (`puoli`), at most mid-gap when that side faces our track (FORMAT 1.7); `s` unchanged.
All OTHER_TRACK signals stand on a VTRK track: 153 (IC 93), 155 (IC 183), 147 (IC 142); 76 / 76 / 114 stand between
their track and ours, 43 each at mid-gap because the spacing is < 5.6 m (1.6–2.7 m from our centreline; e.g. P391/
P371 on the 3.2–3.4 m spaced double track Jokela–Hyvinkää). |lateral change| max 3.1–3.4 m. Along-track error of
`s` (raw vs smoothed line) <= 0.5 m (1.1 m once in IC 142). Sim hashes unchanged (lateral is drawing only).

**Fixed in T15** (see "Height gaps at path ends (T15)"). Was: IC 142's path has no Infra height points on its first 2.6 km (Riihimäki platform track 1
and the tracks behind it): GRAD is flat at 96.6 m there, while the real level at Riihimäki is ~91.3 m (IC 93 ends
there at 91.3 m). Fixing it changes IC 142's physics hash; VTRK follows our (flat) level there so the tracks meet.

## Height gaps at path ends (T15, 2026-11-28)
**Problem (T12 finding):** IC 142 has no Infra height points on its first 2.66 km (Riihimaki platform track 1, RI 002 and
the first 1.5 km of RII V803-V441): GRAD was flat at the first point's 96.6 m, the real level at the platforms is
~91.3 m (IC 93 ends at 91.3 m), so the train started on a false 5 m "plateau" and then a step down.
**Rule** (`ServiceBake.fill_end_heights`): a path end without height points longer than 200 m is filled from the
neighbouring tracks' own height points: every 50 m of the gap, every other track within 15 m whose height points bracket
the projected position (no extrapolation) gives its interpolated height, inverse-distance weighted (1 / (d + 1 m)).
Used only when the neighbours differ from the flat extrapolation by more than 0.5 m somewhere (else kept flat: this keeps
the Helsinki ends unchanged, 0.08 m). Interior gaps stay linear between real points.
**Result:** IC 142 / IC 80 / IC 86 (same Riihimaki start): 47 of 55 samples filled from RI 003 (6-10 m away, 90.8-91.5 m)
and RII V805-V445 (the parallel main track 4.5 m away, 93.3-96.5 m), z 90.81..96.68 m, 1-10 permille: the platform now
lies at ~91.4 m and the line climbs to the real 96.6 m point at 2.68 km. K 9065 / K 9289: Helsinki end 0..865 m filled
(8 samples, up to 1.7 m from the flat 5.1 m). IC 93 / IC 151 / IC 183 (Helsinki end, nothing within 15 m) and K 9128:
unchanged. **IC 142's physics hash changes** (IC 93 and IC 183 GRAD rows are byte-identical to before).
**Vertical-curve fix (found by T16 in the first T15 bake):** `rb_geom.vertical_profile` left a gap of 2T between two
linear pieces when it dropped a vertical curve (tangent T <= 0.5 m); the end-height correction over such a few-mm row
gave 200+ permille spikes (dense filled points made them frequent). Now T = 0 there (no gap). Max |gradient|: 11.8
permille on IC 93/151/183, 30.1 on IC 80/86/142 (the source data's short steep chords at 17.9 and 45.2 km, as before
T15), 36.1 near Kerava on the K paths (source data); `test_pathload` asserts <= 40 permille and continuous rows.

## Commuter formation marks (T15)
Commuter (K) services get **formation marks** (runkomerkit, RATO 17 sign family T-273..T-275: digit = number of units) on
every platform of their path, as `STOP_MARK` objects with flag `FORMATION` (0x0080) and aux = units (FORMAT 1.4).
**Assumed rule** (real positions are not in the data, RATO 17 17.8 gives no metres for them in our sources): like the
T-272 option b, the train is centred on the platform: mark N at platform centre + N x 75.2 m / 2 (Sm5 unit length, the
HSL commuter unit; an Sm4 stops at the same mark), for N = 1..3 while the train fits (mark <= platform end - 5 m, rear
>= platform start + 5 m). Not at a buffer terminus (Helsinki: everyone stops at the "P" 10 m before the end). The
T-272 length marks stay as for every platform. The `.svc` stop of a commuter service uses the mark for its unit count
(1 or 2), else the next larger, else the T-272 rule. 42 formation marks per K path (1, 2 and 3 on each of the 14 platforms; not at Helsinki).

## Traffic (T15): lane, oncoming and parked trains
Drawing only (T14 draws them; the sim ignores everything here; no hash depends on it). Code: `tools/rb_traffic.py`,
called from `rb_objects.write_outputs` after VTRK. Formats: FORMAT 1.8 (LANE), 2.1 (`oncoming`, `parked`). Plots:
`docs/plots/<id>_traffic.png` (time-s lines of our run, ghosts and oncoming trains; lane lateral offset and height).

**Lane.** The opposite-direction track is taken from the data, not guessed by side: the nearest-in-time opposite train of
our type (same trainType for IC, same commuter line for K) is baked as a path like ours (graph search through its
platform tracks), but at each station with its **commonest** platform track among all opposite trains of that type that
day (IC 80 used Tikkurila track 2, 28 of 33 southbound ICs use track 1); at our own terminus our platform track is
excluded (we stand there). Its edges that are not ours are mapped onto the VTRK chains that draw them; the chain samples
(5 m, smoothed, joined) are projected onto our GEOP line (lateral = perpendicular offset, dz = the chain's height
offset) and resampled on the 20 m grid; no interpolation across chain samples > 25 m apart, laterals < 1.5 m (shared
track) or a lateral jump; projections clamped at our path ends dropped. Result: IC services 3536-3575 samples (70.7-71.5
km, 1-3 runs; IC 80's gap = Tikkurila track 2, both directions on one track), lane on our **left** everywhere, 4.4 m
median, 11-27 m at Helsinki / Pasila / Riihimaki platforms, |dz| <= 1.45 m (Pasila's raised eastern tracks). K services
1418-1438 samples (28.4-28.8 km), lane on our **right** (the K line's southbound track 4 lies east of northbound track 3
in the Infra data), 7 m median, 11-18 m at the island-platform stations, 51 m at Koivukyla. `test_pathload` checks that
the lane lies on a drawn VTRK chord (max 2 cm).

**Oncoming trains.** Trains of the day whose timetable points on our path run towards decreasing s:
1. Track check at each station with a commercial track (not at our end stations): its platform track is the lane's
   (positive match), within 25 m of the lane (another platform track of the same pair: drawn on the lane), or farther
   (it is elsewhere: the run is cut there; the longest uncut run is kept).
2. Kept if it has a positive match, or (IC lane) it is long-distance / cargo / commuter line R, D, T, Z. The K lane
   needs a positive match (K trains; R/Z trains use the long-distance pair).
3. Points: passes at the station reference s at the passing time; stops: arrival and departure at its platform front
   (centred on its platform; Helsinki buffer: 10 m from the end arriving, rear 10 m from it departing); at its origin /
   destination inside our stretch it stands 240 s on the lane's platform track (only there). A train that runs on
   beyond our path end station gets an entry / exit point at our path end (speed of its first / last leg, 40-120
   km/h); trains joining at a junction (Z and Lahti-line trains at Kytomaa) appear there.
4. Kept if it meets us: (its s - our planned s) changes sign, or comes within 1 km, between our departure - 5 min and our
   arrival + 10 min.
5. Overlaps: two oncoming trains whose bodies overlap on the lane (different platform tracks of one station in reality)
   within 3 km of our planned position: the one standing off the lane's track is dropped (IC 93: R 9646 at Riihimaki,
   IC 151: R 9686, IC 86: R 9699); overlaps far from us are kept (0-3 pairs).
6. Models and length from the composition section covering its first point (FORMAT 2.1 mapping).
Counts: IC 80 10, IC 93 11, IC 142 8, IC 151 8, IC 86 11, IC 183 10 (IC, S Pendolino/Allegro, R, Z, T, VET), K 9065 / K
9128 / K 9289 9 each (K trains). Times are scheduled times.

**Parked consists** (`rb_traffic.Traffic.PLACES`): on VTRK tracks of named places, never the lane's tracks, >= 4 m from our
centreline and >= 3.5 m from the lane, only where the track runs parallel (lateral change <= 1 m over the consist,
steps 2-8 m), no two within 4 m laterally and 10 m along. Helsinki platform tracks (3 consists; front 10 m from the buffer
end facing it: `edo+ed+ed+ed+ed+ed+sr2`, `sm4x2`, `sm5x2`, `edo+ed+ed+ed+ed+sr2`), Ilmala ILR (none fit: the depot lies
> 60 m from both paths except fanning edge tracks), Pasila freight PSLT/PAU (`dr16+wagon_boxx8`), Tikkurila sidings (none
parallel), Riihimaki yard RILA/RIT (freight: `dr16+wagon_logx12`, `sr3+wagon_tankx14`, `sr3+wagon_boxx10`,
`dr16+wagon_openx8`; centred in the longest parallel stretch). The list per place is rotated by the train number,
everything else is fixed: deterministic. Counts: 8 per IC service (HKI 3, PSL 1, RI 4), 3 per K service (HKI).

## Helsinki - Lahti over the oikorata (T21, 2026-11-28)
**Data.** New corridor `ke_lh` in `infra_fetch.py` (Kerava - Kytomaa - Haarajoki - Korvensuo - Mantsala - Sipila - Henna -
Hakosilta - Lahti + the Lahti throat; rail API station positions, 4 km tiles, 1.5 km buffer): 44 tiles, 37 new (7 shared
with hki_ri around Kerava), same pinned Infra revision 16606 / time instant (still served on 2026-11-28), plus
`rautatieliikennepaikat` / `liikennepaikanosat` for its bbox and an Overpass signal lookup `osm/signals_ke_lh.json`.
The Kerava - Lahti direct line is Infra line **007** (Kytomaa junction to Lahti; line 006 = the old Riihimaki - Lahti
line, only at Lahti). Rail API: the cached 2026-11-24 day (Pendolinos ran HKI - LH that day).
**Corridor sets** (`routebake.CORRIDOR_SETS`): a service's `corridor` picks the tiles: `hki_ri` (the 9 T15 services, only
their 41 tiles: `rb_infra.load_layer` now reads the tile list from `tiles_<corridor>.json` instead of every tile in the
cache) or `hki_lh` = hki_ri + ke_lh (812 tracks, 5789 elements, 1614 graph edges). One `Baker` per set. The 9 older
services re-bake **byte-identically** (checked: all `.rrp` / `.svc` equal after every tool change of T21).

**Services** (all 2026-11-24, consist names = T22's stock files; Pendolinos `line S`):
| id | train | run (local) | consist | length | path |
|---|---|---|---|---|---|
| `s9_20261124` | S 9 (HKI-JNS) | HKI 16:14 tr 8 - PSL tr 4 - TKL tr 3 - LH 17:06 tr 1 | Sm3 Sm3 (`sm3x2`) | 320 m | 104.557 km |
| `s115_20261124` | S 115 (HKI-IMR) | HKI 21:14 tr 7 - PSL tr 4 - TKL tr 3 - LH 22:06 tr 1 | Sm3 (`sm3x1`) | 160 m | 104.559 km |
| `s64_20261124` | S 64 (KAJ-HKI) | LH 11:50 tr 4 - TKL tr 1 - PSL tr 6 - HKI 12:44 tr 11 | Sm3 (`sm3x1`) | 160 m | 104.514 km |
| `s72_20261124` | S 72 (KUO-HKI) | LH 19:50 tr 4 - TKL tr 1 - PSL tr 5 - HKI 20:44 tr 7 | Sm3 (`sm3x1`) | 160 m | 104.516 km |
| `ic5_20261124` | IC 5 (HKI-JNS) | HKI 13:14 tr 9 - PSL tr 4 - TKL tr 3 - LH 14:06 tr 1 | Sr2 + Ed Ed Edfs ERd CEd Edo (`ic_sr2_6ed`) | 178 m | 104.557 km |
| `ic8_20261124` | IC 8 (JNS-HKI) | LH 15:50 tr 4 - TKL tr 1 - PSL tr 6 - HKI 16:44 tr 9 | Sr2 + Edo CEd ERd Edfs Ed, push-pull (`ic_sr2_5ed`, lead Edo) | 152 m | 104.515 km |
- Every long-distance train on HKI - LH that day stops only at Pasila, Tikkurila and Lahti and passes Kerava without a
  commercial track (no waypoint there): the graph search goes TKL - Kerava - Kytomaa junction (KYT V691 northbound /
  V658 southbound, 160 km/h diverging, ~290 m past the KYT reference) - line 007 - Lahti. Northbound the path ends at the
  end of the Lahti track 1 edge (next switch, 118 m past the stop mark); southbound it starts at the switch behind Lahti
  track 4 (the train fits behind its mark: 339 m). S 9's two units (320 m) stop at mark "4" at Pasila, Tikkurila and
  Lahti (platforms 404-451 m); the 160 m units and IC 5/8 at mark "2". Other Pendolino days/runs: S 61 (05:54), S 2/4
  (morning, southbound) are in the same data if more services are wanted.
- **Speeds** (km/h, EMU / LOCO): Kerava - Kytomaa 200 / 170, the junction 140, 210 / 160, then 220 / 180 from line 007
  km 34.5, **220 / 220 from Haarajoki to Hakosilta** (km 39 - 93 of the path), 200 / 160 - 150, 150 / 110 and 100 into
  Lahti. Max per class: EMU 220, LOCO 220, VEN 80, F160/F200 120, F225/F250 100, no TS9 on the path.
- Heights 3.4 - 108.1 m (Lahti ~103 m); gradients -10.9..+12.8 permille northbound; southbound the known source spike
  -30.1 permille (0.9 m chord near Savio, the same as IC 80/86/142) and +17.0. Vertical curves move heights by up to
  0.55-0.75 m (long gradients on line 007; 0.13-0.17 m on the Riihimaki paths). The Lahti end (northbound, 366 m) is
  filled from the neighbouring tracks (T15 rule, 1.0 m from flat). VTRK: 242 tracks, 220-224 km main, 30-33 side, 11-12
  yard; the Kytomaa flyover keeps its level (lane |dz| up to 8.8 m, lane up to 60 m off at the junction).
- Objects per path ~820-840: 62-64 signals matched in OSM, 3-7 T-101, 5-6 T-102 (3-4 JKV-only), 6-9 generated repeaters,
  13 stop marks, 4 platforms; `.rrp` 656-674 KB.

**Tilting trains (Pendolino, KR% 50).** Checked the raw `nopeusrajoitukset` of all 236 ke_lh tracks and 1232 hki_ri
track entries: the only keys are `moo vet ven 160 200 225 245 250` and the train-specific codes `PT07` (heavy trains,
40 km/h at Lahti / Jokela) and `PT09` (TS9 double-deck). **There is no tilting-train class or PT code**: Infra 0.8 does not
publish tilt speeds (the real KR% curve speeds live in Fintraffic's line speed diagrams, not in the open data). So the
baker adds **no `RT_SPD_TILT`** and `rt_path.h` is unchanged; T22 derives tilt speeds by rule from the EMU class and the
curvature (CURV). Note: on line 007 the EMU class already allows 220 km/h (the Pendolino line speed), and EMU > LOCO in
places (220 / 180 at km 34.5-39, 200 / 160-150 before Lahti).

**Ghost rules for the new services** (svc options `ghost_junctions`, `ghost_loops`, set on the T21 services only so the
T15 services keep their bake):
- *Junctions:* a ghost that joins our path from another line (its previous timetable point is not one of our stations)
  appeared at the junction station's reference, e.g. the Riihimaki trains at Kytomaa 288 m before the switch where they
  meet the Lahti line, i.e. on our line-007 track. Now its first point is the nearest diverging switch of our path within
  1.5 km of that station + its length (rear at the switch); a ghost leaving for another line ends at that switch (31.40 km
  instead of 31.11 km northbound). 2-5 ghosts per service (IC, S, R, T Riihimaki trains at KYT; one W at Pasila; fewer
  than before the loop rule below, which now cuts the R trains at their Kerava platform track).
- *Passing loops:* at stations we pass without a platform, our own Infra track gives the comparison ("HNN 303" =
  commercial track 3). Found by the autopilot run: HV 10145 (a stock transfer to Kouvola) waits on Henna track 4 for S 9 to
  overtake; with no platform of ours at Henna it was kept on our track and held S 9 for 12.5 min (Lahti +738 s). Now it
  leaves our path at Sipila; S 9 arrives -13 s.
- **T24 (2026-11-28): both rules now apply to every service** (`routebake.py` defaults `ghost_junctions` / `ghost_loops` to
  True for all). `.rrp` byte-identical for all 15; `.svc` changed only for the six IC services of the Riihimaki line
  (ghost counts before -> after: IC 93 14 -> 14, IC 183 10 -> 10, IC 142 12 -> 12, IC 151 15 -> 16, IC 80 19 -> 18, IC 86
  15 -> 14; the Lahti-line trains joining at Kytomaa now enter at the switch and the Kerava platform-track rule cuts R
  trains, so enter / exit times moved). K, S and IC 5 / 8 `.svc` unchanged (K logs only gain an empty "ghost tracks" line).
  Autopilot scores unchanged, hashes changed (docs/PHYSICS.md section 6, T24 row).

**Traffic.** Parked places `LH` (other Lahti platform tracks: `sm4x2`, an IC set, `sm4`; max 2) and `LHY` (Lahti yard
tracks LH 7xx: freight + Sm4; max 3) added to `rb_traffic.Traffic.PLACES` (no effect on the Riihimaki paths). Counts:
| service | ghosts (junction-clamped) | oncoming | parked | lane |
|---|---|---|---|---|
| S 9 | 17 (5) | 8 (Z, IC, R) | 9 (HKI 3, PSL 1, LH 2, LHY 3) | 5211 samples, 104.2 km, left |
| S 115 | 9 (2) | 7 (Z, IC, R, S 88) | 9 | 5216, 104.3 km |
| S 64 | 13 (4) | 7 | 7 (HKI 3, LH 1, LHY 3) | 5218, 104.4 km |
| S 72 | 16 (4) | 9 (incl. S 53) | 8 | 5216, 104.3 km |
| IC 5 | 13 (4) | 9 | 9 | 5212, 104.2 km |
| IC 8 | 14 (5) | 12 (incl. S 9, S 59) | 7 | 5218, 104.4 km |
The lane = the path of the nearest opposite S / IC train (S services: S 72 / S 9 / S 64...). Riihimaki-line trains
joining at Kytomaa appear on the lane at the KYT reference (T15 behaviour, drawing only).

**Autopilot** (Mac simcli, dry, realistic JKV; Sm3 runs use T22's work-in-progress `sm3` stock):
IC 5 A 844 (PSL +2.7, TKL +2.8, LH +142.7 s: the composition caps the IC at 160 km/h while the timetable is the
Pendolino's 52 min; the real IC 5 arrived 14:08:25, the autopilot 14:08:22), IC 8 A 877 (late 30-150 s mid-route for
the same reason, HKI -1.1 s); S 9 A 863 (LH -12.6 s), S 115 A 843, S 64 A 845, S 72 A 845, all 0 penalties, stops within
0.04 m. HELPFUL JKV: same scores. Plots: `docs/plots/<id>.png`, `_overview`, `_geom`, `_traffic`,
`_tracks_{hki,psl,tkl,ke,kyt,lh}.png` (KYT/LH views new in `plottracks.py`; KYT only for paths that reach Lahti).

