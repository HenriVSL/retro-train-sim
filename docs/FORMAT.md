# Rata data formats: `.rrp` (baked path) and `.svc` (service)

Owner: T1 (route baker). Written by `tools/routebake.py`, read by `core/rt_pathload.cpp` (`rt_path_load`),
`core/rt_svc.cpp` (`rt_svc_load`) and `tools/rrp.py` (Python, used by `plotroute.py`).
A service is a pair `data/services/<id>.rrp` + `<id>.svc` (+ `<id>.log.txt`, the bake log, not loaded).
Bake rules and assumptions: `docs/BAKE_NOTES.md`.

## 1. `.rrp`: baked path (binary, little-endian)

The binary form of `RtPath` (`core/rt_path.h`, `RT_PATH_VERSION` = 3 since T15, 2026-11-28; 2 since T12). All integers little-endian, floats
IEEE-754 single. Every field is read byte by byte, so compiler struct padding never matters.

### 1.1 Header and section table
| Offset | Type | Field |
|---|---|---|
| 0 | char[4] | magic `RTRP` |
| 4 | u32 | version: 3 (current, `RT_PATH_VERSION`), 2 (T12) or 1 (before T12); the loader rejects anything outside `RT_RRP_MIN_VERSION`..`RT_PATH_VERSION`. v2 = v1 + the optional `VTRK`/`VTPT` sections; v3 = v2 + the optional `LANE` section |
| 8 | u32 | file size in bytes (must equal the block size given to the loader) |
| 12 | u32 | section count N (max 64) |
| 16 | N x 16 bytes | section table: `char id[4]`, `u32 offset` (from file start), `u32 bytes`, `u32 count` |

Sections start 4-byte aligned (zero padding after each). Unknown section ids are ignored (forward compatible);
order is not significant. Writer order: PATH SPED GRAD CURV OBJS STAT GEOP VTRK VTPT LANE STRS META.

| id | count | element size | content |
|---|---|---|---|
| `PATH` | 1 | 16 | `s32 length_mm, s32 origin_e, s32 origin_n, u32 flags` (flags = 0, reserved) |
| `SPED` | n_speed | 12 | `RtSpeedSeg`: `s32 s, u8 kmh[8]` |
| `GRAD` | n_grade | 12 | `RtGradeSeg`: `s32 s, s16 permille_x10, s16 pad(0), s32 z_mm` |
| `CURV` | n_curve | 8 | `RtCurveSeg`: `s32 s, s32 radius_m` |
| `OBJS` | n_obj | 24 | `RtObject`: `s32 s, u8 type, u8 aspects, u16 flags, s32 aux, s32 aux2, s32 lateral_mm, s16 name, s16 pad(0)` |
| `STAT` | n_station | 8 | `RtStation`: `s16 name, s16 code, s32 s_ref` |
| `GEOP` | n_geo | 16 | `RtGeoPoint`: `s32 s, f32 x, f32 y, f32 z` |
| `VTRK` | n_vtrack | 12 | `RtVisTrack`: `u32 first_pt, u32 n_pt, u8 kind, u8 electrified, u16 flags` (v2, optional, see 1.6) |
| `VTPT` | n_vpt | 12 | `RtVisPoint`: `f32 x, f32 y, f32 z` (v2, optional; present exactly when `VTRK` is) |
| `LANE` | n_lane | 12 | `RtLaneSample`: `s32 s, s32 lateral_mm, s32 dz_mm` (v3, optional, see 1.8) |
| `STRS` | n_str | variable | `u32 offset[n_str]` (relative to the section start) then NUL-terminated UTF-8 strings |
| `META` | 0 | variable | UTF-8 text, `key = value` lines (name, service, source + revision, licence, bake date, track list). Not loaded into `RtPath`; `rt_path_meta()` returns it |

Fixed-size sections must satisfy `bytes == count * element size` or the load fails (`RT_LOAD_SECTION`).

### 1.2 Checks done by `rt_path_load`
Magic, version, file size, every section inside the block, element sizes; `length_mm > 0`; SPED, GRAD and CURV
non-empty, first `s == 0`, strictly increasing, `<= length_mm`; objects, stations and geo points sorted by `s`
(non-decreasing), objects inside `[0, length_mm]`; object `type` in `1 .. RT_OBJ_TYPE_COUNT-1`; every string
index is -1 or valid; every string NUL-terminated inside STRS; `VTRK` and `VTPT` both present or both absent
(else `RT_LOAD_SECTION`), every visual track `n_pt >= 2`, inside `VTPT`, `kind <= 2`, `electrified <= 1`
(else `RT_LOAD_DATA`); absent = `n_vtrack = n_vpt = 0`, `vtrack = vpt = 0`. `LANE`: element size (else
`RT_LOAD_SECTION`), `s` strictly increasing inside `[0, length_mm]` (else `RT_LOAD_DATA`); absent = `n_lane = 0`, `lane = 0`. Everything (arrays and strings) is copied into
the arena, so the file block can be freed afterwards. On failure `*out` is zeroed (arena memory already taken
is not returned). Error codes: `RtLoadErr` in `core/rt_pathload.h`, text via `rt_load_errstr()`.

### 1.3 Meaning of the data
- **Coordinates:** `s` in mm from the path start (the start platform track's end or the switch behind it) to
  `length_mm` (the end of the destination platform track: buffer stop at Helsinki, next switch elsewhere).
  `s` comes from the Infra geometry (polyline length), never from ratakm.
- **SPED** (`kmh[class]`, 0 = no data for that class; T21: the Infra data has **no tilting-train class** and no PT code
  for tilting trains on the Lahti line or the main line, so there is no `RT_SPD_TILT`: tilt speeds are derived by rule in
  the core, BAKE_NOTES "Tilting trains (T21)"): class order = `RtSpeedClass`:
  `EMU` = Infra `moo`, `LOCO` = `vet`, `VEN` = `ven` (Russian broad-gauge wagons / eastern traffic, 80 km/h),
  `F160/F200/F225/F250` = Infra axle-load classes `160/200/225/250` (kN; freight), `TS9` = Infra train-specific
  code `PT09` (JKV TS9, double-deck stock such as Ed/Edo; 0 = no TS9 limit, use LOCO). Infra class `245` and
  `PT07` (heavy trains >= 3000 t) are not stored. Directional limits (`suunnattu`) are applied only for our
  direction; overlapping entries are combined with the per-class minimum. Diverging switches cap all classes at
  the switch's diverging speed over the switch length (see BAKE_NOTES).
- **GRAD:** piecewise-linear height profile from Infra `korkeuspisteet` (N2000): segment `i` runs from `s[i]` to
  `s[i+1]` with constant `permille_x10` (+ = uphill in path direction) and `z_mm` = height at `s[i]`.
  The first segment (s = 0 up to the first height point) is flat at the first point's height.
  Since T9 (2026-11-25) every gradient change carries a parabolic vertical curve (radius 15000 m, tangent length
  capped at 45 % of the shorter neighbour segment), written as chord segments of <= 20 m; rows are continuous
  (`z_mm` = the previous row's end height, +-1 mm) and each gradient is rounded so its end meets the profile.
  ~500 segments per path (was ~130); heights differ from the linear profile by <= 0.17 m.
- **CURV:** constant radius from `s[i]` to `s[i+1]`; 0 = straight (|R| > 6000 m), > 0 curve to the left, < 0 to
  the right (path direction). Since T9 from the **smoothed** centreline (GEOP): heading change over two 10 m
  chords at every 5 m point, 35 m moving average, sampled every 10 m, radius rounded to 25 m (< 1000 m) or 100 m,
  20 m flip-backs dropped. Not survey quality; good enough for curve resistance and the camera.
- **STAT:** timetable points of the service in path order (stations, stops and operating points such as
  `LOP`, `KYT`), `code` = rail API `stationShortCode`, `name` = rail API station name without " asema",
  `s_ref` = Infra official position projected onto the path (clamped to the path ends).
- **GEOP:** drawing geometry: EPSG:3067 metres minus `(origin_e, origin_n)`, z = path height (m).
  Since T9 (2026-11-25): the **smoothed centreline**, one point every ~5 m of s (14 300 points, ~230 KB), first
  point at s = 0 and last at `length_mm`; `(origin_e, origin_n)` = the centre of the path's bounding box (keeps
  |x|, |y| < ~32 km, float32 steps ~2 mm); z = the GRAD height at the point's s (= `rt_path_height` within
  1.5 cm between points). s is unchanged (the source polyline length): the smoothed line is 1.6 m (0.002 %)
  shorter over 71.6 km and never more than 1.2 m from the source polyline. Method and metrics: BAKE_NOTES
  "Geometry smoothing (T9)". Draw it by linear interpolation (5 m chords sag < 1 cm at R 300) or with
  `rt_path_geo` (cubic Hermite position, derivative heading). Files baked before T9: the raw Infra vertices
  (~30 m apart, kinks up to 24 deg at joints), origin = floor of the first point.
- **STRS:** UTF-8 (Finnish names: "Järvenpää", "Riihimäki").

### 1.4 Objects (`OBJS`)
Sorted by `s`; at equal `s` signs come before signals. `lateral_mm`: + = left of the path centreline (actual
offset from the Infra coordinate when it is off the centreline, else +-2.8 m for signals by Infra side,
+-2.5 m for signs, +-3.0 m for platforms/stop marks, 0 for track-bound items). `RT_OBJF_LEFT` matches the sign
of `lateral_mm`. `name` = string index or -1.

| type | source | aux | aux2 | notes |
|---|---|---|---|---|
| `SIG_MAIN` | Infra opastin `pa pa2 pav rd ys ysj ysjv ysv` | 0 | 0 | `aspects`: see 1.5 |
| `SIG_COMBINED` | `ps ps2 psv ps2v ye yse ysje ysve y4` | 0 | 0 | main + distant |
| `SIG_DISTANT` | `es`, `to` (repeater signal, shows the main signal's state) | 0 | 0 | |
| `SIG_BLOCK` | `su` | 0 | 0 | |
| `SIG_SHUNT` | `ra rp jo lo vk yv` | 0 | 0 | aspects 0, drawn only |
| `STOP_BOARD` (T-150B/T-151A) | Infra opastin `sm` and `seislevy` elements (no direction in the data: never BACKSIDE) | 0 | 0 | added 2026-11-25 (T3); none on the three paths |
| `ROUTE_END` (T-259) | Infra opastin `al`, `jp` (junakulkutien päätekohta) | 0 | 0 | added 2026-11-25 (T3); none on the three paths |
| `GROUP_ISOLATOR` (T-126) | Infra `ryhmityseristin` | 0 | 0 | point; added 2026-11-25 (T3): 7 per path |
| `BALISE_GROUP` | Infra baliisi facing our direction, elements within 8 m merged | index of the nearest of our train signals within 50 m, else -1 | balise type: 0 ordinary (signal point), 1 repeater point (toistopiste), 2 fixed (kiintea), 3 other | `name` = first balise id |
| `BALISE_GROUP` (generated, T9) | virtual JKV repeater point 20 m after a stop mark (or the service start) when no info point lies within 40 m after it and the next train signal is >= 50 m ahead (BAKE_NOTES) | index of that next train signal (main / combined / block) | 1 (repeater) | flag GENERATED, `name` -1, `lateral_mm` 0 |
| `SPEED_SIGN` (T-101) | generated | km/h | 0 | flag GENERATED |
| `SPEED_ADV` (T-102) | generated (rule: BAKE_NOTES; since 2026-11-25 also before drops to > 70 km/h that have no T-101) | km/h | T-109 distance plate in m (0 = none) | flag GENERATED |
| `STATION_START` / `STATION_END` (T-164/165) | Infra liikennepaikanraja elements on the path | STAT index of that station, -1 if the station is not a timetable point | 0 | flag GENERATED (the border is real, the sign is inferred); `name` = Infra station name |
| `PLATFORM_ADV` (T-166) | generated (Infra opastin `me` if present, none on this route) | STAT index | 0 | `name` = station name |
| `PLATFORM` | Infra laiturit on a path track | length on the path, mm | STAT index or -1 | from `s` (entry end in our direction); LEFT flag = platform side; `name` = Infra id ("Laituri TKL L2") |
| `STOP_MARK` | generated | T-272 digit (hundreds of m), 0 = T-271 "P"; with flag `FORMATION` (T15): number of units 1..3 | STAT index or -1 | flag GENERATED; `FORMATION` = commuter formation mark (runkomerkki, T-273..T-275), only on the platforms of commuter services (BAKE_NOTES "Commuter formation marks") |
| `SWITCH` | every switch the path passes (tongue-tip point = Infra switch point) | diverging speed km/h (0 unknown) | 0 = facing (path enters at the tip side / has a choice), 1 = trailing | flag DIVERGING if the path takes the branch; `name` = "TKL V203" |
| `LEVEL_CROSSING` | Infra tasoristeykset whose crossing point is on a path track | 1 = barriers or light/sound warning, else 0 | 0 | |
| `TUNNEL` / `BRIDGE` | Infra tunnelit / sillat where a path track is in `ylittavatRaiteet` (railway passes through / over) | length mm | 0 | road bridges over the line are not included |
| `KM_POST` | Infra kilometrimerkit within 25 m of the path, of a line the path track belongs to | ratakm | ratanumero as number (-1 if not numeric) | |
| `NEUTRAL_SECTION` | Infra erotusjakso element | 0 (length not in the data) | 0 | point only |
| `WIRE_END` (T-121) | Infra sahkoistyspaattyy | 0 | 0 | none on this route |
| `BUFFER_STOP` | Infra puskin | 0 | 0 | |

Flags: `BACKSIDE` = a signal on our track facing the other way (bidirectional signalling: most of the line);
`OTHER_TRACK` = a train signal of a parallel track within 25 m facing our way (visual only, never for the
interlocking); `ASPECTS_OSM` = aspect bits refined from the OSM lookup; `FORMATION` (0x0080, T15) = a STOP_MARK that is a
commuter formation mark (aux = units).
Files baked before 2026-11-25 carry `sm`/`al`/`jp` as `SIG_SHUNT` and no group isolators (same `RT_PATH_VERSION`).
Not produced (no data): `JKV_SPEED_SIGN` (T-115), `JKV_START/END` (the whole route is JKV-equipped),
`WARNING_SIGN`.

### 1.5 Signal aspect bits
Rule defaults (for our signals, `RtAspectBits`): main/combined main part `SEIS|AJA`, plus `AJA35` if the path
has a switch between this signal and the next train signal; block `SEIS|AJA|ODOTA_SEIS|ODOTA_AJA`; distant and
combined distant part `ODOTA_SEIS|ODOTA_AJA`, plus `ODOTA_AJA35` if the next main signal can show `AJA35`.
OSM refinement: the OSM node with `ref` = Infra `nimi` within 60 m; `railway:signal:*:states`
`FI:Po0/Po1/Po2` = SEIS/AJA/AJA35, `FI:Eo0/Eo1/Eo2` = ODOTA_SEIS/ODOTA_AJA/ODOTA_AJA35 (OSM wiki
Fi:OpenRailwayMap/Tagging_in_Finland). The OSM bits replace the rule bits of the part (main or distant)
they describe. Only the bits are used; no OSM data is stored.

### 1.6 Neighbouring tracks (`VTRK` + `VTPT`, v2, T12): drawing only
Every Infra track within 60 m of the (smoothed) path that the path does not use: parallel main tracks, platform,
passing and connecting tracks, sidings, yard/depot tracks, crossovers and the connecting legs of switches. **Our
own path is not repeated** (draw it from GEOP). The sim never reads these; no hash depends on them.
- Track `i` is the polyline `vpt[vtrack[i].first_pt .. first_pt + n_pt - 1]` (`n_pt >= 2`; tracks are stored one
  after another, all points used). Points in the GEOP frame: EPSG:3067 metres minus `(origin_e, origin_n)`,
  z = rail height in metres.
- Points are 5–20 m apart: the smoothed line (5 m samples) thinned so that every chord stays within 2 cm (xy)
  and 1 cm (z) of the dropped samples. Draw by linear interpolation; for sleepers/masts walk the polyline by
  length (cumulative chord length), not by index.
- Smoothed like GEOP (BAKE_NOTES "Neighbouring tracks (T12)"); an end that joins our path lies on the GEOP line
  (within ~1 cm of the chord) and an end that joins another VTRK track lies on that track, so tracks meet without
  gaps. Heights: our path's height at the nearest path point, plus the track's own Infra height difference where
  the track has height data (flyovers / underpasses keep their level: Kehärata at Tikkurila ~+9.6 m, the Lahti
  line at Kytömaa ~+8.8 m, the Vuosaari freight line at Kerava ~-2.9 m), ramped to our level (<= 10 permille)
  where they join our path.
- `kind` (`RtVisKind`): 0 `RT_VTRK_MAIN` (Infra pääraide), 1 `RT_VTRK_SIDE` (other tracks: platform/passing
  tracks, crossovers, connecting tracks), 2 `RT_VTRK_YARD` (Infra use säilytys/seisonta/huolto/palvelu, or
  in the yards ILR Ilmala, PSLT Pasila freight, PAU Pasila car-train, RILA/RIT Riihimäki, HYT Hyvinkää).
  `electrified` = Infra `sahkoistetty` (catenary). A track is split where kind or electrification changes; the
  two parts share the split point and carry LINK at it.
- `flags` (`RtVisFlags`; `END_x = START_x << 1` = the same for the last point):

| flag | value | meaning |
|---|---|---|
| `RT_VTRKF_START_LINK` / `END_LINK` | 0x0001 / 0x0002 | this end meets another drawn track (our path or a VTRK track): no track end to draw |
| `RT_VTRKF_START_PATH` / `END_PATH` | 0x0004 / 0x0008 | ... and that track is our path |
| `RT_VTRKF_START_SWITCH` / `END_SWITCH` | 0x0010 / 0x0020 | the end is at a switch point (draw the switch where the tracks meet) |
| `RT_VTRKF_START_DEAD` / `END_DEAD` | 0x0040 / 0x0080 | the track ends here (dead end: platform end, siding end) |
| `RT_VTRKF_START_BUFFER` / `END_BUFFER` | 0x0100 / 0x0200 | ... with an Infra buffer stop (puskin) within 30 m |
| `RT_VTRKF_PLATFORM` | 0x0400 | an Infra platform lies along this track |

  An end with neither LINK nor DEAD is cut at the 60 m corridor edge (the track continues out of view).
- Size: ~260 tracks, ~17 000–18 000 points (~255 km: 202 km main, 28–30 km side, 23 km yard) per service,
  ~210 KB; whole `.rrp` 476–492 KB; ~210 KB more arena (`sizeof(RtVisTrack)` 12, `RtVisPoint` 12).

Usage (front end, e.g. T11):
```c
u32 i, j;
for (i = 0; i < path->n_vtrack; i++) {               /* 0 for v1 files: draw nothing */
    const RtVisTrack *t = &path->vtrack[i];
    const RtVisPoint *v = path->vpt + t->first_pt;    /* same frame as path->geo[] */
    for (j = 0; j + 1 < t->n_pt; j++) {
        /* segment v[j] -> v[j + 1]: ballast + rails (+ sleepers every 0.6 m along its length);
           style by t->kind (RT_VTRK_YARD: lighter ballast), catenary masts only if t->electrified */
    }
    if (t->flags & RT_VTRKF_START_SWITCH) { /* tracks meet at v[0]: switch / frog model here */ }
    if (t->flags & RT_VTRKF_END_BUFFER)   { /* buffer stop at v[t->n_pt - 1] */ }
}
```

### 1.7 Other-track signals and VTRK (T12)
Infra signal points lie on their track's centreline. Before T12 the `OTHER_TRACK` signals carried the raw offset
of that point (= the neighbour track's centreline, drawn on the rails). Since T12 `lateral_mm` = the drawn VTRK
track's offset from GEOP at `s` + 2.8 m to the Infra side (`puoli`, seen in our direction); when that side is
towards our track the mast stands at most at mid-gap (`|offset| / 2`; 1.6–2.7 m from our centreline on the
3.2–5.4 m spaced double/quadruple track: 43 signals per service). `LEFT` follows the sign. `s` is unchanged. Every `OTHER_TRACK` signal of
the three services stands on a VTRK track (checked in the bake log).

### 1.8 Opposite-direction lane (`LANE`, v3, T15): drawing only
Where the main track that **real opposite-direction trains** use runs beside our path: one `RtLaneSample` per 20 m grid
point `s = k * 20000` (`RT_LANE_STEP_MM`), sorted. `lateral_mm` = offset of the lane's drawn centreline from ours at `s`
(+ = left in the path direction), `dz_mm` = lane rail height - `rt_path_height(s)`. A missing grid point = no lane there
(the lane shares our track, e.g. IC 80 at Tikkurila where both directions use track 2; or crosses over): never join
two samples more than 20 m apart. The sim never reads it; no hash depends on it.
- The lane is exactly a drawn `VTRK` track (checked: every 25th sample lies within 2 cm of a VTRK chord), so oncoming
  trains drawn at `(s, lateral_mm, dz_mm)` stand on drawn rails.
- Which track (BAKE_NOTES "Traffic (T15)"): the path of the nearest-in-time opposite train of our type (IC for IC services,
  K for K services) through the commonest platform tracks of all such trains, resolved like our own path. IC services:
  the long-distance track on our left (right-hand running; 4.4 m median, up to 20-27 m at Helsinki / Pasila
  platforms). **K services: the opposite city track lies on our right** (the K line data: northbound track 3,
  southbound track 4, the southbound track east of the northbound one; 7 m median, 11-18 m at the island-platform
  stations, up to 51 m at Koivukyla).
- Size: IC ~3570 samples (71.4 km of 71.5-71.7 km, 1-3 runs, 42 KB), K ~1420-1440 (28.4-28.8 km of 28.8 km).

Usage (front end, e.g. T14):
```c
/* lateral/height of the lane at s (mm); 0 = no lane here (gap) */
static int lane_at(const RtPath *p, s32 s, float *lat_m, float *dz_m)
{
    u32 lo = 0, hi, m;
    float t;
    if (p->n_lane < 2 || s < p->lane[0].s || s > p->lane[p->n_lane - 1].s) return 0;
    hi = p->n_lane - 1;
    while (hi - lo > 1) { m = (lo + hi) / 2; if (p->lane[m].s <= s) lo = m; else hi = m; }
    if (p->lane[hi].s - p->lane[lo].s > RT_LANE_STEP_MM) return 0;          /* gap */
    t = (float)(s - p->lane[lo].s) / (float)(p->lane[hi].s - p->lane[lo].s);
    *lat_m = (p->lane[lo].lateral_mm + t * (p->lane[hi].lateral_mm - p->lane[lo].lateral_mm)) * 0.001f;
    *dz_m  = (p->lane[lo].dz_mm + t * (p->lane[hi].dz_mm - p->lane[lo].dz_mm)) * 0.001f;
    return 1;     /* world point = rt_path_geo(s) + left normal * lat, z + dz */
}
```

## 2. `.svc`: service (text)

UTF-8, LF or CRLF, one record per line: `keyword field field ...`, fields separated by spaces, `#` starts a
comment, `-` = empty field. Times are local Finnish time `HH:MM:SS` since midnight of the service date (may
exceed 24:00), `-` = none. Positions are path `s` in mm. Unknown keywords are ignored.

```
RATA-SVC 1                       # magic + RT_SVC_VERSION (must be the first non-comment line)
id ic93_20261124
train 93
date 2026-11-24                  # date of the source timetable
kind IC                          # rail API trainType ("HL" for commuter trains)
line K                           # T15: commuter trains: commuterLineID (RtService.line); T21: Pendolinos `line S`
consist ic_sr2_5ed               # consist file in data/stock (without .txt)
lead Sr2                         # vehicle at the front in the path direction (Edo = cab car, push-pull); RtService.lead
composition Sr2 + Ed Eds ERd CEd Edo (5 coaches, max 160 km/h)   # rest of line, from the compositions API
path ic93_20261124.rrp
length_m 152                     # real train length (compositions API)
start 162000 09:00:00            # train front s at the start, scenario clock
end 71310811                     # front s that ends the service (last stop mark)
stop CODE s_ref s_stop plat_s0 plat_s1 SIDE TRACK ARR DEP KIND NAME...
ghost TRAIN KIND LEN_M ENTER_S EXIT_S NPT
gp S ARR DEP STOPS               # NPT of these follow each ghost line
```
- `stop`: one per timetable point in path order (first = departure, last = destination). `s_stop` = the stop
  mark for our length (T-272 digit >= length/100, else the last mark; T-271 "P" at short platforms and at the
  Helsinki buffer end); equals `s_ref` for passes. `SIDE` = `L`/`R`/`B`/`-` platform side in path direction.
  `TRACK` = commercial track. `KIND`: `C` commercial stop, `T` technical stop, `P` pass (timing point).
- `start`: at a terminus start (Helsinki) the train stands with its rear 10 m from the platform end:
  `start = platform start + 10 m + length`. Elsewhere `start` = the stop mark for our length.
- `consist`: the consist file in `data/stock`; for multiple units (T15) `sm5x1` / `sm5x2` (T16's files). The sim builds the
  consist from `composition`: loco-hauled `"Sr2 + Ed Eds ... (5 coaches, max 160 km/h)"`, multiple units
  `"Sm5 Sm5 (2 units, max 160 km/h)"` (no `+`: one stock file per unit, front to back; `rt_composition_parse` gives
  `sm5 sm5`). `lead Sm5`.
- Commuter services (K line): `stop` `s_stop` = the formation mark for the unit count (1.4 `FORMATION`, BAKE_NOTES).
- `line` (T21): the commuter line letter for commuter trains; long-distance services may name a line for the service list
  (the Pendolino services write `line S`, the rail API has no line id for long-distance trains); absent for the IC
  services. The route of a service = its first and last `stop` codes (HKI-RI, HKI-KE, HKI-LH and back). Note for the
  front end: `win98/game.cpp` (1.0) treats any non-empty `line` as a commuter service (T23 to change).
- Pendolino services (T21): `consist sm3x1` / `sm3x2`, `lead Sm3`, `composition Sm3 Sm3 (2 units, max 220 km/h)` (one name
  per unit, like the Sm5), `length_m` = the compositions API length (160 m per unit; the stock unit is 158.9 m), stops at
  the T-272 length marks (not formation marks: they are long-distance trains).
- `ghost`: another train of the same date running the same direction over a stretch of our path, whose times
  overlap our run +-30 min. `KIND` = commuter line letter or trainType. `LEN_M` from compositions, else an
  estimate (commuter 160, long-distance 200, cargo 500). `ENTER_S`/`EXIT_S` = first/last of its points on our
  path. `gp` = its timetable points that are on our path (station `s_ref`, scheduled arrival/departure,
  `STOPS` 1 = scheduled to stop). How the stretch is chosen: BAKE_NOTES "Ghost trains".

### 2.1 Traffic lines (T15, drawing only; the sim ignores them)
```
oncoming TRAIN KIND LEN_M MODELS | HH:MM:SS FRONT_S | HH:MM:SS FRONT_S ...
parked MODELS S_FRONT_MM LATERAL_MM DIR
```
- `oncoming`: a real opposite-direction train of the same day (BAKE_NOTES "Traffic (T15)" for the selection), drawn
  on the `LANE` (1.8). `KIND` = commuter line letter or trainType (`IC`, `S`, `R`, `Z`, `K`, `T`, `VET`...), `LEN_M`
  from its composition. Each point = (time, **front** position in mm on our path); times strictly increasing, s
  non-increasing (it runs towards s = 0; its body extends from the front to front + length, towards higher s).
  Linear between points; a stop is two points at the same s (arrival, departure); at its own origin / destination
  inside our stretch it stands 240 s before departure / after arrival when that platform track is the lane's.
  It exists only from the first to the last point (enters at our path end / a junction such as Kytomaa, leaves at
  our path start or its terminus). 2..80 points per line. Positions: station passes at the station reference
  `s_ref`, stops at its own platform (projected): centred on it, at a Helsinki buffer 10 m from the end (arriving)
  or with the rear 10 m from it (departing). Where the lane has a gap the front end should not draw it there.
- `parked`: a standing consist. `S_FRONT_MM` = path s of the front end, `LATERAL_MM` = offset from our centreline
  (+ left, constant: chosen where the track is parallel within 1 m over the consist), `DIR` = `+1` front faces
  increasing s (body towards lower s) or `-1` (body towards higher s).
- `MODELS`: A3 model names (`art/MODELS.md`, without `_lo`/`_hi`) joined by `+`, front to back in the consist's own
  direction (oncoming: its direction of travel; parked: `DIR`); a name may end in `xN` = N copies (N 1..99).
  Vehicles: `sr2 sr3 dr16 ed edo wagon_box wagon_tank wagon_log wagon_open`; units (one whole multiple unit made of its
  car meshes, A3 chaining): `sm5` (end+mid+midp+end, 75.2 m), `sm4` (2 cars, 54.4 m), `sm3` (6 cars, 158.9 m).
  The baker writes `xN` for units (`sm5x2`, `sm4x2`) and for runs of >= 3 freight wagons (`dr16+wagon_logx12`);
  passenger coaches one by one (`sr2+ed+ed+ed+edo`, `edo+ed+ed+ed+ed+ed+sr2` = push-pull, cab car leading). A loco or
  cab car at the rear faces backwards (cab outwards). Mapping: Sr2/Sr3 -> sr2/sr3 (Sr1 -> sr3), diesels -> dr16, every
  passenger coach -> ed (no single-deck model: night-train Edm/Rx/... are drawn as ed), Edo -> edo; Sm5 -> sm5, Sm4/Sm2
  -> sm4, Sm3/Sm6 -> sm3; freight wagons by UIC letter (Z tank, G/H box, E/F open, R/S/L/K/O log wagon).

### 2.2 Parser
Parsed by `rt_svc_load(text, size, arena, RtService *)` into `core/rt_svc.h` (two passes: count, then fill;
arrays in the arena). Lines up to 2047 bytes and 256 tokens (T15; was 511 / 16: **binaries built before T15 reject
the new files** as `RT_LOAD_SYNTAX`). `oncoming` -> `RtService.oncoming[n_oncoming]` (`RtSvcOncoming`: train, kind,
len_m, models, `pt[n_pt]` of `RtSvcOncPt {t, s}`), `parked` -> `parked[n_parked]` (`RtSvcParked`: models, s_front,
lateral_mm, dir), `line` -> `RtService.line`; counts 0 and pointers 0 when absent. Errors: `RT_LOAD_BADMAGIC`,
`RT_LOAD_VERSION`, `RT_LOAD_SYNTAX` (malformed line, line longer than 2047 bytes or more than 256 tokens in an
`oncoming` line, wrong number of `gp` lines, an `oncoming` point that is not `| time s`, models longer than 127
bytes), `RT_LOAD_DATA` (fewer than 2 stops, no id/path, oncoming times not increasing or s increasing or < 0,
parked dir not +-1), `RT_LOAD_NOMEM`.

## 3. Attribution
Baked data derives from Fintraffic Infra-API and rail API: `Source: Fintraffic / digitraffic.fi, license CC 4.0
BY` (modified: baked into paths). The META section and the `.svc` header carry this line.
