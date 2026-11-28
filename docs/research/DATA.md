# Open data for a Finnish train driver simulator: research (2026-11-25)

All results below were obtained by real calls on 2026-11-25. Probe area: **Tikkurila-Kerava, Helsinki-Riihimaki line (ratanumero 003) plus the Kehärata (123)**, bbox EPSG:3067 `390000,6685000,396000,6700000` (6 x 15 km). Raw samples live in the scratchpad `data_probe/` (not in the project).

## 0. Verdict in one paragraph

**Fintraffic Digitraffic Infra-API is the backbone and is much better than expected**: it has centrelines, per-track-section speed limits per train class, signals with type and direction, balises, switches with connectivity, platforms with length, stations, level crossings, tunnels, bridges, km posts, **and per-track elevation points and gradient change points**. All positions are ETRS-TM35FIN coordinates *and* ratakilometri+metres. Licence CC BY 4.0, no key. OSM adds signal aspects (states), signal position (left/right), signal form, JKV and train protection tags, and is a fallback/cross-check. NLS elevation needs a free API key and is only needed if the Infra gradients prove too coarse. Real timetables and compositions come from the Digitraffic rail API (also CC BY 4.0, no key).

Missing or awkward (details in section 7): no speed signs (nopeusmerkit) as objects, no signal aspect/state logic in Infra-API, track geometry is 2-D, the API is a revisioned Finnish-language JSON dump with ID cross references, and the unbounded queries are huge.

## 1. Digitraffic Infra-API (primary)

| Item | Value |
|---|---|
| Base | `https://rata.digitraffic.fi/infra-api/` (HTML UI with map, search box, links per object type) |
| OpenAPI | `https://rata.digitraffic.fi/infra-api/v3/api-docs` (JSON, 1.8 MB, ~1300 paths; Swagger UI at `/infra-api/swagger-ui/index.html`) |
| Mandatory | request header `Accept-Encoding: gzip` (curl `--compressed`); without it: "Use of gzip compression is required". Send `Digitraffic-User: <your-app>` (recommended header) |
| Key | none |
| Versions | `/0.9/`, `/0.8/`, ... `/latest/` is a 307 redirect to `/0.8/<revision>/...?time=...` (observed: `/infra-api/0.8/16606/...`). Pin version + revision in the pipeline for reproducible builds |
| Time param | `time=2026-11-22T22:00:00Z/2026-11-22T22:00:00Z` (validity instant; the redirect adds it) |
| Formats | `.json` (object map: `{ "<oid>": [ {object, per-validity-period versions} ] }`), `.geojson`, `.chart`, `.html` |
| CRS | default **EPSG:3067 (ETRS-TM35FIN)**, metres. `srsName=epsg:3067 / epsg:4326 / epsg:3857 / crs:84` (lowercase; `EPSG:3067` upper-case in bbox gives HTTP 400) |
| Filter | `bbox=minx,miny,maxx,maxy` (in the srs, no suffix), `count`, `startIndex`, `cql_filter`, `propertyName`, `simplify` (tracks/speed areas), `typeNames=` for `elementit` |
| Licence | **CC BY 4.0**. Attribution text from the Digitraffic terms: `Source: Fintraffic / digitraffic.fi, license CC 4.0 BY` (plus a link to the licence; say if the data was modified) |

Working examples (bbox = Tikkurila-Kerava):

```
B=https://rata.digitraffic.fi/infra-api/0.8/16606
T="time=2026-11-22T22:00:00Z/2026-11-22T22:00:00Z"; BB="bbox=390000,6685000,396000,6700000"
curl --compressed -H 'Digitraffic-User: myapp' "$B/raiteet.json?$BB&$T"
curl --compressed "$B/nopeusrajoitusalueet.json?$BB&$T"
curl --compressed "$B/elementit.json?typeNames=opastin&$BB&$T"       # also baliisi, vaihde, ...
curl --compressed "$B/laiturit.json?$BB&$T"
curl --compressed "$B/rautatieliikennepaikat.json?$BB&$T"
```
**Never query without a bbox**: `raiteet.json` for the whole country timed out at 120 s. Tile the route (e.g. 6x15 km boxes, or per-line bboxes) and cache.

### 1.1 Object counts in the probe box (6 x 15 km)

| Endpoint | Objects | Size | Notes |
|---|---:|---:|---|
| `raiteet` (tracks) | 87 (70 `paaraide`) | 340 KB | 9 track-name prefixes: TKL 34, KE 29, HNA 10, KYT 5 ... incl. sidings |
| `nopeusrajoitusalueet` | 126 | 205 KB | speed-limit areas with geometry |
| `elementit` opastin | 131 | 115 KB | signals |
| `elementit` baliisi | 360 | 316 KB | balises (incl. JKV) |
| `elementit` vaihde | 95 | 183 KB | switches |
| `raideosuudet` | many | 318 KB | track sections (detection sections) |
| `laiturit` | 23 | 25 KB | platforms |
| `rautatieliikennepaikat` | 9 | 16 KB | stations/yards/stops |
| `tasoristeykset` | 17 | 17 KB | level crossings |
| `tunnelit` | 2 | 25 KB | Kehärata Lentoasema tunnel etc. |
| `sillat` | yes | 55 KB | bridges |
| `kilometrimerkit` | 36 | 17 KB | km posts (1000 m each) |
| `paikantamismerkit` | yes | 30 KB | positioning marks (PM) |
| `aikataulupaikat` | 11 | 10 KB | timetable places (UIC code) |
| `ratajohdot`, `sahkoistyspaattyy` | 404 | | no such endpoint under that name; electrification: `raiteet[].sahkoistetty` boolean |

Other endpoints (from the OpenAPI): `radat`, `kulkutiet` (routes), `liikennepaikkavalit`, `liikennepaikanosat`, `ratapihapalvelut`, `isannointialueet`, `liikenteenohjausalueet`, `sektorit`, `nopeustasoluokat`, `opastintyypit`, `elementtityypit`, `vaihdetyypit`, `raiteensulut`, `tilirataosat`, `turvalaiteraiteet`, `varoituslaitososuudet` and more (~48 collections).

### 1.2 Fields and sample JSON (trimmed)

**Track (`raiteet`)**: the key object. Contains centreline, speed limits, gradients, elevations, element list, neighbours.

```json
{ "tunniste":"1.2.246.586.1.44.226100", "tunnus":"TKL 201", "kaupallinenNumero":"1", "paaraide":true,
  "ratakmvalit":[{"ratanumero":"003","alku":{"ratakm":15,"etaisyys":92},"loppu":{"ratakm":17,"etaisyys":41}}],
  "viereisetRaiteet":["...44.226109","..."], "osuvatRaiteet":["...44.226311","..."], "seuraavatRaiteet":[],
  "sahkoistetty":true, "elementit":["1.2.246.586.1.24.136880","...11.5765394","..."],   // 29 ids: signals/switches/balises on this track
  "nopeusrajoitukset":[
    {"ratakmvali":{"ratanumero":"003","alku":{"ratakm":15,"etaisyys":92},"loppu":{"ratakm":15,"etaisyys":800}},
     "nopeusrajoitukset":{"160":{"nopeus":120},"200":{"nopeus":120},"225":{"nopeus":100},"245":{"nopeus":60},"250":{"nopeus":100},"moo":{"nopeus":160},"ven":{"nopeus":80},"vet":{"nopeus":160}}},
    {"ratakmvali":{... 15+800 .. 16+100},"nopeusrajoitukset":{"160":{"nopeus":50}, ... "moo":{"nopeus":50}}} ],
  "korkeuspisteet":[{"sijainti":{"ratanumero":"003","ratakm":15,"etaisyys":615},"korkeusN60":17.812278,"korkeusN2000":18.066727,"taitepiste":"...104.1872571"}],
  "kaltevuudenmuutospisteet":[{"sijainti":{"ratanumero":"003","ratakm":15,"etaisyys":820},"laskevaKaltevuus":-0.004390244,"nousevaKaltevuus":0.001992481,"taitepiste":"...104.1699417"}],
  "geometria":[[[391677.32,6684806.72],[391681.09,6684821.70], "... 71 pts"]] }       // EPSG:3067 x,y, MultiLineString-like
```
* Speed limits are keyed by train class: `160/200/225/245/250` = axle load classes of freight (16.0-25.0 t), `moo` = EMU/motor train, `vet` = loco-hauled passenger train, `ven` = Russian wagon. For a passenger sim use `moo` (Sm4/Sm5 etc.) or `vet` (IC with loco). Tilting-train (Pendolino, Sm3) speed is **not** a class: Sm3 uses `moo`, higher tilt speeds are not represented here (see risks).
* `korkeuspisteet` + `kaltevuudenmuutospisteet` = **gradient/elevation profile along the track by ratakm**, heights in N60 and N2000. Gradient is dimensionless (0.0044 = 4.4 per mille). In the probe box: 158 height points and 158 gradient break points over 87 tracks (about 2 per main track km; points are at the breakpoints, so profile is piecewise linear, good).
* Track ends are not directly "next track" linked (`seuraavatRaiteet` often empty); connectivity comes from switches.

**Speed-limit area (`nopeusrajoitusalueet`)**: same limits by class, `ratakmvalit` with ratanumero and ratakm+etaisyys, `raiteet` list, `rautatieliikennepaikat` list, `geometria` (EPSG:3067), `eiJunapituudenValvontaa` flag. 126 objects. Equivalent to the per-track list above (use the one on `raiteet`, one fewer join).

**Signal (`elementit?typeNames=opastin`)**, 131 in the box:
```json
{ "tunniste":"1.2.246.586.1.14.290740","tyyppi":"opastin","nimi":"P515","kaytossa":true,"rotaatio":87.63,
  "ratakmsijainnit":[{"ratanumero":"125","ratakm":32,"etaisyys":621}],
  "raiteet":["1.2.246.586.1.44.232120"],"raideosuudet":["..."],"kayttokeskukset":["..."],
  "opastin":{"suunta":"nouseva","puoli":"oikea","tyyppi":"pa"},
  "geometria":[394951.73,6694252.69] }
```
Type codes (`opastintyypit`): `pa` main, `pa2` main 2-unit, `ps` combined main+distant (pää- ja esiopastin), `ps2`, `es` distant, `ra` shunting/track signal, `jo` shunting signal, `lo` locking, `su` protection signal, `vk` shunting prohibition, `to` repeater, `sm` stop mark, `al` permission mark, `ysje` (seen in data, meaning not looked up), `rd` radio signal, `me` platform pre-warning, `jp`, `rp`; `pav/psv/ps2v` = old system. Direction is `nouseva`/`laskeva` (increasing/decreasing ratakm), side `oikea`/`vasen`. Distribution in box: ps 72, ps2 27, ra 14, ysje 10, su 4, pa 2, es 2.
No aspect/states list, no signal-type form (light/semaphore) and no speed signs (nopeusmerkit are not an element type in `elementtityypit`; speed-limit starts are only in the speed areas).

**Balise (`baliisi`)**: 360 in the box; `nimi`, `ratakmsijainnit`, `baliisi:{tyyppi:"tavallinen", suunta:"laskeva"}`. Types include ordinary balises; JKV (the Finnish ATP) balise telegram contents are not published.

**Switch (`vaihde`)**: 95; `vaihde:{tyyppi:"yvv", kaarresade:"900", risteyssuhde:"1:18", nopeus:80, raideyhteydet:[{mista,mistaRooli:"etu",minne,minneRooli:"vasen"|"taka"...}]}`. **`raideyhteydet` gives the track-graph edges** (front/back/left/right roles), so the topology (which track you take through a station) can be built from switches. 382 connections in box. `nopeus` = diverging speed.

**Platform (`laiturit`)**: 23; `tyyppi:"henkilo"`, `korkeus:"korkea"`, **`pituus` (length m)**, ratakm interval, `raiteet`, platform polygon `geometria`, `rautatieliikennepaikka` (station id). Good for stopping marks.

**Station (`rautatieliikennepaikat`)**: `lyhenne:"Hna"`, `nimi`, `nimiSe`, `uicKoodi`, `virallinenSijainti` (E,N), `virallinenRatakmsijainti`, `ratakmvalit`, `raiteet`, `tyyppi` (liikennepaikka, seisake, ...), area polygon. The 3-letter code matches the rail API `stationShortCode` (HKI, PSL, ...: join key for timetables).

**Level crossing, tunnel, km post**: crossing has `nimi`, `virallinenSijainti` (ratanumero+km+m), `varoituslaitos` ("Puolipuomilaitos"), `tielaji`, `sahkoistys`, coordinates, `rotaatio`. Tunnel has name, ratakm interval, geometry. Km post (`kilometrimerkit`) has ratanumero, ratakm, `pituus` (km length, e.g. 999 when a km is short or long: **real km lengths differ from 1000**, which matters for converting ratakm to distance; use the geometry/`etaisyys` rather than assuming 1000 m).

### 1.3 Position model

Every object has either `ratakmsijainnit` / `ratakmvalit` as `{ratanumero, ratakm, etaisyys}` (km + metres) or a coordinate in EPSG:3067, usually both. Ratanumero is the line code ("003" Helsinki-Riihimaki ... "123" Kehärata; spurs like "KE 666" for the Kerava depot). Positions on a track-by-track basis: the signal lists its `raiteet` (the tracks it sits at), so snapping by ID is trivial. Distance along a track is obtained by projecting the object point onto the track polyline, or by interpolating ratakm along the polyline.

### 1.4 Quality verdict (Infra-API)

* Geometry: dense polylines (about 70-130 vertices per few km), probably ~1-2 m accuracy; smooth enough to fit splines.
* Speed limits: authoritative (the Väylävirasto register), with classes. Excellent. Lacks temporary speed limits (those are separate: Jeti notices, see 3).
* Signals: positions authoritative, types and direction OK. No aspects.
* Gradients: provided. Excellent, better than any DEM path.
* Update frequency: revision-based; "time" parameter allows future/past infrastructure states.

## 2. Digitraffic rail API (timetables, compositions)

Base `https://rata.digitraffic.fi/api/v1/`, no key, `Digitraffic-User` header, gzip. CC BY 4.0 same attribution.

| Endpoint | Probe result |
|---|---|
| `GET /trains/{date}/{number}` e.g. `/trains/2026-11-24/9` | 200, 140 `timeTableRows` (HKI-...), per row: `type` ARRIVAL/DEPARTURE, `stationShortCode`, `scheduledTime`, `actualTime`, `commercialStop`, `commercialTrack` (platform), `trainStopping`, `stopSector` |
| `GET /trains/latest/{number}` | 200 |
| `GET /compositions/{date}/{number}` | 200: `journeySections[]` with `maximumSpeed:220`, `totalLength:320`, `locomotives[{locomotiveType:"Sm3"}]`, `wagons[{length,location,wagonType}]` (units 2590-2814 mm... length in cm) |
| `GET /metadata/stations` | 563 stations: `stationShortCode`, `stationUICCode`, `latitude`, `longitude`, `passengerTraffic`, `stationName` |
| `GET /live-trains/station/HKI/RI?...` | my first try gave 400 on parameter combination; use `?minutes_before_departure=...` or `departing_trains=N` as documented in the API docs |
| Other | `/live-trains`, `/trains?...`, `/metadata/train-types`, `/metadata/cause-category-codes`; MQTT live feed; GTFS at `https://rata.digitraffic.fi/api/v1/gtfs/`, NeTEx |

Verdict: good enough to drive scenarios: stop times (dwell = departure minus arrival at the same station), platform numbers, rolling stock (Sm3/Sm4/Sm5, locomotive types Sr2/Sr3, wagon counts) and max speed. Note timetable rows are times at stations only (no running-time curve between), so the sim must compute acceleration itself. Station short codes map to Infra-API `lyhenne` (case differs: `Hna` vs `HNA`).
History is available per date; fetch a few sample trains and freeze them as scenario JSON (do not hit the API at runtime from Win98).

## 3. Jeti API (not needed for the base map)

`https://rata.digitraffic.fi/jeti-api/` (OpenAPI at `/jeti-api/v3/api-docs`): track-work and traffic notices (`ennakkoilmoitukset`, `loilmoitukset`, `vuosisuunnitelmat`). Could provide temporary speed restrictions or works for flavour scenarios; not needed for the map. Same Fintraffic CC BY 4.0 licence.

## 4. OpenStreetMap (Overpass)

Probe: `curl -A myapp --data-urlencode 'data=[out:json];(way["railway"="rail"](60.30,24.95,60.42,25.10);node["railway"~"signal|switch|milestone|level_crossing|station"](60.30,24.95,60.42,25.10););out tags center qt;' https://overpass-api.de/api/interpreter` returned 390 elements (199 ways, 191 nodes: 122 signals, 25 switches, 27 milestones, 9 level crossings, 8 stations) in 244 KB.

| Layer | OSM tags observed |
|---|---|
| Track | `railway=rail`, `gauge=1524`, `electrified=contact_line`, `voltage=25000`, `frequency=50`, `maxspeed=120`, `ref=123` (line number), `railway:track_ref=567` (track), `usage=main/branch`, `service=crossover/siding`, `tunnel=yes`, `railway:preferred_direction`, `railway:track_class=D`, `railway:traffic_mode`, `railway:train_protection=FI:ATP-VR/RHK`, `railway:jkv=yes`, `railway:radio` |
| Signal | `railway=signal`, `railway:signal:main` / `:distant` / `:combined=FI:Yo` / `:station_distant=FI:T-164`; `…:form=light`; `…:states=FI:Po0;FI:Po1;FI:Po2;FI:Eo0;FI:Eo1` (aspect set!), `railway:signal:direction=forward/backward`, `railway:signal:position=right/left`, `ref=P634`, `railway:vacancy_detection=axle_counter`, `railway:signal:catenary_mast` |
| Switch | `railway=switch`, `railway:switch=default`, `railway:maxspeed:diverging`, `railway:turnout_side`, heated/electric |
| Km post | `railway=milestone`, `railway:position=25`, `railway:line_ref=123`, `length=1000` |
| Level crossing | `railway=level_crossing` |

Quality: `maxspeed` is set on 179 ways but is **one value per way and not per train class**, lower fidelity than Infra. **No speed-sign objects** (no `railway:signal:speed_limit` found in the box). Signal refs match Infra-API `nimi` well: 76 of 89 OSM refs found among 127 Infra names (OSM mapping is volunteer, partial). Signal states are the unique value: they tell which aspects exist (Po0/Po1/Po2 = proceed/Eo = stop), which Infra-API lacks. Coordinates WGS84 lat/lon.
Licence: **ODbL 1.0**, attribution `© OpenStreetMap contributors`; derived databases must stay ODbL (share-alike on the *database*, a game's binary data file derived from OSM is a "derivative database" risk; use OSM only for aspect metadata or accept publishing that derived data under ODbL). Rate limits: public Overpass is shared, fine for one-off route extracts.

## 5. Elevation: NLS (Maanmittauslaitos) and others

* **Primary: use Infra-API `korkeuspisteet`/`kaltevuudenmuutospisteet`**; no DEM needed for the rail profile.
* NLS Elevation model 2 m (and 10 m): open data, **CC BY 4.0**, attribution: name of the licensor (National Land Survey of Finland), dataset name, and delivery date, e.g. `Contains data from the National Land Survey of Finland Elevation Model 2 m, 11/2026`. Accuracy in quality class I about 0.3 m, class II 0.3-1 m; formats Ascii grid / GeoTIFF; ground surface (trees removed, but embankments and cuttings are real).
* **API key is required** (verified: `https://avoin-paikkatieto.maanmittauslaitos.fi/...` and the WCS return **HTTP 401** without a key). The key is free: register in NLS's "My Account" (Oma tili) service, create an API key, append as `api-key` parameter. Endpoints (documented): WCS `https://avoin-karttakuva.maanmittauslaitos.fi/ortokuvat-ja-korkeusmallit/wcs/v2?service=WCS&request=GetCapabilities` and the file download OGC API Processes `https://avoin-paikkatieto.maanmittauslaitos.fi/tiedostopalvelu/ogcproc/v1/`. I could not test them further without a key (not registered by this research).
* The price table on the product page ("Elevation model 2m, entire Finland 1890 EUR") applies to ordered/processed sheets, not the open API/download; confirm when registering.
* Use of the DEM: scenery terrain around the track (embankments, hills, lakes), not for the track gradient. Sampling along the track needs the 2 m grid (WCS GetCoverage per bbox, GeoTIFF).

## 6. Other sources

* Väylävirasto "Ratatietoja / Rataverkon kuvaus": PDFs (track diagrams, speed tables), not machine readable; Infra-API is the machine-readable form of the same register.
* Digitransit/GTFS (passenger timetables) and NeTEx exist but add nothing the rail API does not.
* OSM Finland extract: `https://download.geofabrik.de/europe/finland.html` (ODbL), a full dump (~700 MB) is an alternative to Overpass if repeated tiny queries are not wanted.
* Signal aspect semantics, JKV balise telegrams, nopeusmerkit positions: Väylävirasto rules (Rataverkon rautatieliikenteen turvalaiteopas, "Liikenteenohjaus", JKV documents) are published as PDFs only. Not machine-readable.

## 7. What is missing or awkward

1. **No speed signs (nopeusmerkit) objects**: derive "speed sign at start of each limit" from the speed-limit changes (visible sign positions are 1 per limit section start; in reality also the preceding warning sign; approximate).
2. **No signal aspect logic** in Infra-API: we know signal type, direction, position and (from OSM) the available states, but not the current aspect; simulate from the next-signal occupancy and route (the `kulkutiet` endpoint exists in the OpenAPI; my test call was cut off and is untested).
3. **Speed limits per class only**: Pendolino tilt speeds (up to 220 km/h in places vs 200-ish in classes) and Allegro/Sm6 are not separately distinguishable; `moo` limit is the closest. Real train max speed is in the `compositions` `maximumSpeed`.
4. **JKV braking curves/balise telegrams** are not published, only balise positions and type.
5. **2-D geometry**: height must be joined from `korkeuspisteet` by ratakm (not per vertex).
6. **Ratakm is not a continuous metre axis**: km posts have `pituus` 999 etc. and ratakm can restart/overlap at line splits. Build the distance axis from the polyline and store ratakm only as a label.
7. **Multiple objects per validity period** (each OID is an array of versions); pick the version valid at the chosen `time`.
8. **Huge/unfiltered queries time out**; bbox is mandatory. The `/latest/` alias hides the revision: pin it.
9. `ratajohdot`/electrification-ends endpoints returned 404 in `0.8` (the object list differs between 0.8 and 0.9); electrification is `raiteet[].sahkoistetty` and overhead-line elements (`elementit` types such as `sahkoistyspaattyy`, `erotusjakso`, `ryhmityseristin`, per the UI list) exist but need `typeNames=` queries. Not yet tested.
10. Switch positions in OSM vs Infra do not need joining; use Infra only.

## 8. Recommended pipeline

| Layer | Source | Notes |
|---|---|---|
| Centreline + topology | Infra `raiteet` + `vaihde.raideyhteydet` | Build graph: nodes = switch/track ends, edges = track polylines. Pick the main route (a path of tracks), resolve platform tracks via station `raiteet` |
| Speed limits | Infra `raiteet[].nopeusrajoitukset` (class `moo` or `vet`) | Convert ratakm interval to distance along polyline |
| Signals | Infra `opastin` (+ `baliisi` for JKV-balise marks) | Snap by `raiteet` ID, orient by `suunta` (nouseva = increasing km) and side `puoli`; aspect set from OSM `railway:signal:*:states` joined via `ref` = Infra `nimi` (76/89 matched in probe) |
| Stations/platforms | Infra `rautatieliikennepaikat` + `laiturit` | Stop mark = platform `ratakmvali` end by direction; platform length `pituus` |
| Crossings, tunnels, bridges, km posts | Infra `tasoristeykset`, `tunnelit`, `sillat`, `kilometrimerkit` | |
| Elevation / gradient | Infra `korkeuspisteet` + `kaltevuudenmuutospisteet` | Piecewise-linear gradient from the break points |
| Terrain scenery (optional) | NLS 2 m DEM (key) + NLS topographic data / OSM | Later |
| Timetable scenarios | Rail API `trains/{date}/{n}`, `compositions`, `metadata/stations` | Freeze as JSON, map `stationShortCode` to Infra `lyhenne` |

Build tool (Mac side, Python, no pip needed beyond stdlib; coordinates stay in EPSG:3067, so no reprojection needed for the game, pyproj not installed here): fetch per-bbox JSON once, cache in the project, emit compact binary route files that the VC6 game reads. The Win98 game never touches the network.

Attribution to show in the game's credits and README:
`Source: Fintraffic / digitraffic.fi, license CC 4.0 BY` (Digitraffic Infra-API, rail API); `Contains data from the National Land Survey of Finland Elevation Model, <MM/YYYY>` (if used); `© OpenStreetMap contributors (ODbL)` (if used).

## 9. Open questions / risks

* Pendolino/Sm3 tilt speeds are not in the data; need a manual table or accept `moo` limits.
* Is the revision stable for years? Pin version+revision and keep the cached JSON in the repo (CC BY allows redistribution; licence file needed).
* Connectivity: track `seuraavatRaiteet` often empty; verify the switch-graph builder reproduces a continuous Helsinki-Riihimaki route through yards (Tikkurila, Kerava, Järvenpää, Hyvinkää, Riihimäki).
* `kulkutiet` (routes) was not successfully tested; needs a try to see if it lets us pick "which track through the station" automatically.
* Signals: JKV balise content and signal aspect rules are paper-only; the sim will need hand-coded signalling rules (Finnish signalling: Po0/Po1/Po2, Eo0/Eo1 aspects).
* Temporary speed restrictions (Jeti/Rail API `nopeusrajoitus` messages) are separate; optional.
* NLS API key not yet created; DEM access not tested; confirm the free open download works without the "processing fee".
* ODbL share-alike if OSM-derived data ships in the game; prefer Infra-only for shipped data and use OSM only as a lookup for aspects (or re-type those by hand).
* Infra-API licence text confirmed on the Digitraffic terms page (CC 4.0 BY for Fintraffic open data); the Infra-API HTML pages themselves show no separate licence line.
* Win98 constraints: all data pre-baked, so the on-disk route file must be small: 6 x 15 km probe = about 1.5 MB raw JSON for all layers; a 100 km route is roughly 10 MB JSON, a few hundred KB as binary.
