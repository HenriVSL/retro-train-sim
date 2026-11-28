# Rata 3D models (A3, 2026-11-25; A5 better train models, 2026-11-28)

**A5 (2026-11-28)** rebuilt the **hi** rolling stock (user: "models for other trains could be a bit higher quality",
seen on the T40 at 1400x1050, quality high). Summary in the A5 section at the end; lo meshes keep A3's triangle counts.
**A6 (2026-11-28)** rebuilt the **Dr16** (lo + hi) as what it really is, a hood unit with one off-centre cab (user:
"dr16 shape is wrong. It should have distinct box shape with the cab in the middle"); see the A6 section at the end.

Every model exists twice: **`<name>_lo`** (86Box VM budget: Pentium II 233 + Voodoo3, 800x600) and **`<name>_hi`**
(the user's ThinkPad T40 at 1400x1050 and stronger PCs). `rata.ini [video] quality = low|high` picks the set
(model contract, `docs/TASKS.md` M2.1). Wired into the game by T11 / T14 (`docs/FRONTEND.md`).

- Meshes: `data/mesh/<name>_lo.msh`, `data/mesh/<name>_hi.msh` (engine `.msh`, `engine/world/e_mesh.h`;
  load with an explicit path, e.g. `mesh_load(&m, "mesh/sr2_lo.msh", 0)`: the engine's bare-name default is
  `data\meshes\`, our folder is `data\mesh\`).
- Textures: `data/tex/m_*.bmp`, 24-bit, power of two, `_hi` = 256x256 (**vehicles: 512x512 since A5**), `_lo` =
  128x128 **with the same layout and UVs** (the lo texture is the hi one box-filtered). Keyed textures use
  RGB(255,0,255).
- Previews: `art/preview/models/<name>.png` (hi views, lo LODs, wireframes; vehicles since A5: new hi LOD0 next to
  A3's old hi when `RATA_OLD_MODELS=<dir with A3's mesh/ + tex/>` is set), `consist_*.png` (whole trains),
  `scene_lineside.png` (cab-height composition, lo and hi).
- Build (Mac, ~30 s, deterministic): `/usr/bin/python3 art/models/build_models.py` (validates budgets and formats,
  copies changed files into `data/`, writes previews and `art/models/summary.txt`); `--check` rebuilds into a temp
  dir and compares md5 (all identical); `trains|freight|lineside|station|trees` builds one generator.

## Files (art/models/, owned by A3)

| File | What |
|---|---|
| `assetkit/` | our copy of the jet/racer asset kit 1.2 (mesh/BMP writers, validator, software preview renderer); `validate.py` gained the classes below (logged in `docs/ENGINE_COPY.md`) |
| `mk.py` | painting canvases in metres, atlases with named regions + swatches, closed lofts with per-face UV rules, box/cylinder/beam helpers, neutral daylight prelight |
| `rs.py` | rolling-stock builder: `Vehicle` (body stations, painters, bogies, LOD chain, tags), pantograph, buffers, gangway, plough; A5: 4-level hi chain, 512 atlas, detail sub-regions, 3D nose livery (`livery3d_side/front`, `front_z`) |
| `rsd.py` | A5: detailed parts for hi LOD0 (bogies, pantographs, insulators, breaker, roof units, buffers + hooks + hoses, Scharfenberg, bellows, steps, rails, ploughs) + medium parts for LOD1 |
| `body.py` | A5: monotone nose curves, body stations at three resolutions from one shape function, window / door / cab-door painters |
| `obj.py` | static-object helpers: planar face mapping, mapped boxes, polygons, radial mapping (trees) |
| `gen_trains.py` | Sr2, Ed, Edo, Sm5 (end, mid, mid+panto, Jacobs bogie), Sm4 (car, car+panto), Sm3 (end, mid, mid+panto) |
| `gen_freight.py` | Sr3, wagon_box, wagon_tank, wagon_log, wagon_open (+ Dr16 from `dr16.py`) |
| `dr16.py` | A6: Dr16 hood unit (own atlas layout, body parts, LODs, `dr16_views.png` preview) |
| `gen_lineside.py` | signal heads + mast + gantry, catenary mast + portal, level crossing (post, boom, sign), bridges, tunnel portal |
| `gen_station.py` | platform canopy, shelter, station building, houses, apartment block, industrial hall |
| `gen_trees.py` | spruce, pine, birch |
| `preview_models.py`, `build_models.py` | previews, runner |

## Budgets and the reasoning

**VM (lo).** Today's scene draws ~1,240-1,440 tris/frame at 57-60 fps; uncapped the Helsinki frame takes 15.7 ms of
the 16.7 ms 60-fps budget, and the engine's CPU transform + submit is ~5.3 ms for ~1,400 tris, i.e. **~3.8 us per
triangle** (FRONTEND.md). Headroom is ~1 ms = ~250 tris. So lo models must cost about what the sprites/boxes they
replace cost, and spend triangles only near the camera:

| Thing | Today (scene.cpp) | lo model | Typical open-line view |
|---|---|---|---|
| catenary mast | 2 quads (4 tris) | 10 tris < 150 m, 4 beyond | 3 near + 12 far: 78 vs 60 tris |
| signal | mast + head quads (~4) | mast 8 + head 12 | 2 signals: 40 vs 8 |
| tree | crossed sprite | crossed billboard, same 4 tris, same `w_tree_*` textures | no change |
| house / station / block / hall | 1 sprite (2) | 14 / 19 / 10 / 14 (one LOD) | 10 buildings: 150 vs 20 |
| ghost train vehicle | textured box (~12) | 52-174 < 120 m, 28-72 < 400 m, 20 beyond | 7 cars (1 near, 2 mid, 4 far): ~370 vs ~84 |
| platform | quads | canopy 28 per 12 m, shelter 24 | station only |

Estimate: +~200 tris on the open line (~0.8 ms), +~300 more while a ghost train is close (~1.1 ms) -> the VM may drop
from 60 to ~50 fps in the worst moments. Levers for integration: `mesh_lod(..., lodScale)` with lodScale ~0.7 on the
VM, keep the old sprites for buildings beyond ~300 m, draw only the nearest 2-3 vehicles at LOD0. Measure with
`-bench`. Textures: all lo textures together ~0.7 MB of Voodoo memory (17 x 128x128x16 bit + mips).

**T40 (hi).** Pentium M (~6-8x the P2-233 in this CPU-transform engine, estimate) + Mobility Radeon at 1400x1050:
plan ~8-12k tris/frame. hi = 5-15x richer: real bogies (wheels, frames, springs), buffers, gangways, pantographs with
insulators, roof equipment, rounded profiles (14-16 point sections), 3D lattice posts and cantilever tubes, hooded
signal lenses, balconies, chimneys, eaves, 3D trees. hi textures are 256x256 (2x the texel density of lo).
hi LOD chain for vehicles (A5): **LOD0 detailed < 60 m** (1.9-3.7k tris), **LOD1 medium < 250 m** (0.3-1.0k),
LOD2 = the lo LOD0 < 800 m, LOD3 = the lo LOD1 (4-point body) beyond (the brick is gone: the engine's `Mesh` has
`lod[4]`, and beyond 1500 m the front end draws its own box anyway). A3's chain was LOD0 < 160 / lo0 < 600 / lo1 <
1200 / brick.

Validator classes (`art/models/assetkit/validate.py`):

| Class | LOD tris |
|---|---|
| `rs_lo` | LOD0 24-260, LOD1 8-90, LOD2 4-24 |
| `rs_hi` | A5: LOD0 400-3900, LOD1 100-1500, LOD2 24-260, LOD3 8-90; max 5800 vertices per LOD |
| `obj_lo` | LOD0 2-200, LOD1 2-60 |
| `obj_hi` | LOD0 8-1600, LOD1 2-300; max 5800 vertices per LOD (A5) |
| `tree_lo` / `tree_hi` | 4-6 / LOD0 30-400 + billboard 4-6 |

## Triangle counts (from `art/models/summary.txt`; LOD max distances in metres, x lodScale)

| Model | lo tris (LODs) | hi tris (LODs) | Texture |
|---|---|---|---|
| sr2 | 174 / 60 / 20 | **3676** / 952 / 174 / 60 (A3: 1580) | m_sr2 (512) |
| ed | 100 / 60 / 20 | **2204** / 720 / 100 / 60 (A3: 1080) | m_ed (512) |
| edo | 112 / 68 / 20 | **2686** / 852 / 112 / 68 (A3: 1128) | m_edo (512) |
| sm5_end | 126 / 72 / 20 | **1932** / 672 / 126 / 72 (A3: 714) | m_sm5e (512) |
| sm5_mid / sm5_midp | 94 / 116 (LOD0) | **600 / 1160** (LOD0; A3: 232 / 404) | m_sm5m (512) |
| sm5_bogie | 8 | **522** / 284 / 8 (60 / 250 m) | m_sm5m |
| sm4 / sm4p | 112 / 144 (LOD0) | **2184 / 2730** (LOD0; A3: 942 / 1124) | m_sm4 (512) |
| sm3_end | 100 / 60 / 20 | **2468** / 738 / 100 / 60 (A3: 942) | m_sm3e (512) |
| sm3_mid / sm3_midp | 52 / 84 (LOD0) | **1452 / 2034** (LOD0; A3: 754 / 936) | m_sm3m (512) |
| sr3 | 150 / 44 / 20 | **3394** / 840 / 150 / 44 (A3: 1436) | m_sr3 (512) |
| dr16 | **100** / 44 / 20 (A6; was 86) | **2794** / 798 / 100 / 44 (A6 hood unit; A5: 2574, A3: 1172) | m_dr16 (512, own layout) |
| wagon_box | 52 / 28 / 20 | **1866** / 516 / 52 / 28 (A3: 932) | m_wagon_box (512) |
| wagon_tank | 106 / 44 / 20 | **2546** / 754 / 106 / 44 (A3: 1170) | m_wagon_tank (512) |
| wagon_log | 84 / 52 / 20 | **2104** / 724 / 84 / 52 (A3: 1140) | m_wagon_log (512) |
| wagon_open | 36 / 28 / 20 | **1798** / 438 / 36 / 28 (A3: 854) | m_wagon_open (512) |
| sighead_main / _dist / _comb | 12 / 12 / 12 | 256 / 194 / 380 | m_line |
| sig_mast | 8 | 84 / 10 | m_line, m_linek |
| sig_gantry | 22 | 160 / 18 | m_line, m_linek |
| cat_mast | 10 / 4 | 178 / 10 | m_line, m_linek |
| cat_portal | 36 | 280 / 18 | m_line, m_linek |
| lc_post / lc_boom / lc_sign | 32 / 22 / 12 | 226 / 130 / 54 | m_line, m_linek |
| bridge_girder / bridge_truss | 18 / 8 | 320 / 398 | m_line, m_linek |
| tunnel_portal | 59 | 171 | m_line |
| station | 19 | 229 / 14 | m_bldg |
| house_red / house_yellow | 14 | 116 / 14 | m_bldg |
| block / hall | 10 / 14 | 350 / 104 | m_bldg |
| platform_canopy / shelter | 28 / 24 | 212 / 98 | m_bldg |
| tree_spruce / _pine / _birch | 4 | 136 / 294 / 348 (+ billboard LOD1 4) | w_tree_* (A1) / m_tree_hi |

## Conventions

Axes: metres, +X right, +Y up, +Z forward (D3D left-handed). Every static mesh is **pre-lit** (vertex colours
baked with a neutral daylight; draw with `mesh_draw` / `mesh_draw_ex`, no CPU lighting). Rolling stock is lit from
straight above, so a vehicle looks the same running in either direction. Materials: one opaque atlas per vehicle;
lineside uses `m_line` (opaque) + `m_linek` (RB_ALPHATEST, cull_none: lattices, truss sides, crossbuck, cantilever
card, railings, ladders); trees hi use `m_tree_hi` (ALPHATEST, cull_none).
`radius` in the .msh is measured from the origin; vehicles have their origin at one end, so for culling use the
box centre (`(box.min + box.max) / 2`, half-diagonal ~ L/2).

### Rolling stock: origin, chaining, tags

- **Origin = rear coupler face centre on rail top** (y = 0 is the rail top), body along **+Z**, front coupler face
  at z = L. Lengths (coupler to coupler): sr2 19.00, sr3 19.05, dr16 17.60, ed 26.40, edo 27.40, sm4 27.20 (x2 =
  54.4), sm5_end 19.80 + sm5_mid 17.80 (2 + 2 = 75.2), sm3_end 27.15 + sm3_mid 26.15 (2 + 4 = 158.9), wagon_box 17.6,
  wagon_tank 14.5, wagon_log 19.6, wagon_open 14.0. Widths 3.0-3.2 m, double-deck height 5.1 m over rail.
- **Chain** front to back: with the train front at track position s0, vehicle i (forward) has its origin at
  s0 - (L0 + ... + Li). A **reversed** vehicle (e.g. the rear Sm4/Sm5/Sm3 car, an Edo leading or trailing) is the
  same mesh turned 180 deg about Y with its origin at the *front* of its slot (s0 - (L0 + ... + L(i-1))).
- **Placement on curves**: put the two support tags on the track centreline: `bogie_r` and `bogie_f` (bogie pivots
  on rail top; for articulated Sm5 cars these are the joint centres z = 0 / z = L or the motor bogie). Yaw = chord
  between them, pitch from the height difference. Sm5 Jacobs bogies are a separate mesh **`sm5_bogie`** (origin =
  bogie centre on rail top): draw one at each of the 3 joints of a unit (the end cars carry only their cab-end motor
  bogie).
- Tags in every vehicle: `coupler_f` (0, 1.06, L), `coupler_r` (0, 1.06, 0), `bogie_f`, `bogie_r`.
  Cab ends: `lamp_<e>l`, `lamp_<e>r` (white headlights), `lamp_<e>t` (top light), `tail_<e>l`, `tail_<e>r` (red),
  with `<e>` = `f` (front, z = L) or `r` (rear cab of locos, z = 0); **l/r as seen by someone standing in front of
  that end** (front end: l = +X; rear end: l = -X). Direction = outward. Pantograph contact point: `panto`
  (head at rail + 6.0 m, the scene's contact wire height; raised pantos are modelled up, the other one folded).

A5: the lamp tags now sit **on the nose surface** (z from the nose shape, +2 cm), so glows no longer float in front
of sloped noses (A3 used one z per cab, e.g. Sm3 L - 0.4 although its lamps are 1.3 m back on the flanks). x / y are
A3's except the top lamps (moved onto the cap above the windscreen). Names unchanged.

| Vehicle | Bogies z | Lamps (front cab: x, y) | Doors per side (z centre, width; both sides) |
|---|---|---|---|
| sr2 | 4.0, 15.0 | +-1.15 / 1.56 (red +-0.94), top 3.67 | cab doors only |
| sr3 | 4.58, 14.48 | +-1.18 / 1.68 (red +-0.97), top 3.70 | cab doors only |
| dr16 (A6) | 4.0, 13.6 | on the hood END faces (front = short hood z 16.65, rear = long hood z 0.95; tags +8 cm): +-0.86 / 1.88 (red +-0.86 / 2.28), top 3.21 (twin lamps) | one cab door per side, z 10.66-11.30 |
| ed | 3.0, 23.4 | - | 6.55, 19.85 (1.3 m, floor at body bottom ~0.45) |
| edo | 3.0, 24.4 | +-1.27 / 2.17 (red +-1.08), top 4.58 | 6.55, 20.85 |
| sm5_end | joint 0, motor 16.5 | +-1.28 / 1.35 (red +-1.05), top 3.69 | 7.25 |
| sm5_mid(p) | joints 0, 17.8 | - | 4.0, 13.8 |
| sm4(p) | 3.2, 23.6 | +-1.28 / 1.45 (red +-1.07), top 3.57 | 6.6, 19.1 |
| sm3_end | 3.3, 20.95 | +-1.15 / 1.26 (red +-0.94), top 3.485 | 1.55 (0.95 m) |
| sm3_mid(p) | 3.3, 22.85 | - | 1.55, 24.6 |
| wagons | box 2.6/15.0, tank 2.3/12.2, log 2.7/16.9, open 2.1/11.9 | - | - |

Consists in the previews: IC = sr2 + ed x3 + edo (reversed, cab at the rear); push-pull = edo leading + ed + sr2
(reversed); Sm5 = end + mid + midp + end (reversed) + 3 sm5_bogie; Sm4 = sm4 + sm4p (reversed); Sm3 = end + mid +
midp + mid + mid + end (reversed); freight = dr16 / sr3 + wagons.

### Lineside and station objects

Lineside objects stand on the **ground** (y = 0), the rail top being +0.65 m as in `scene.cpp`; the side meant to be
seen faces **-Z** (toward the approaching train). Track structures (bridges, tunnel) use **rail top** as y = 0 at
the track centre.

| Mesh | Origin / placement | Tags (x, y, z) |
|---|---|---|
| `sighead_main` (0.60 x 1.40 m) | bottom centre of the head, face plane z = 0 facing -Z | `lamp_g` (0, 1.14, -0.05), `lamp_r` (0, 0.70), `lamp_y` (0, 0.26), lens r 0.16; `top` |
| `sighead_dist` (0.68 x 1.00) | same | `lamp_dg` (-0.14, 0.72), `lamp_dy` (0.14, 0.32), r 0.14 |
| `sighead_comb` (0.68 x 2.24) | same | `lamp_g` (0, 1.98), `lamp_r` (0, 1.54), `lamp_y` (0, 1.10), `lamp_dg` (-0.14, 0.64), `lamp_dy` (0.14, 0.26) |
| `sig_mast` | mast foot on the ground | `head` (0, 4.95, -0.12): put a head's origin here (head bottom = rail + 4.3, as today) |
| `sig_gantry` | ground, centred between two tracks at x = +-2.25 | `head_0` (-2.25, 8.60, -0.47), `head_1` (2.25, 8.60, -0.47): heads stand on the beam |
| `cat_mast` | mast foot; the track centre is at **x = -3.4** (mast on the right of the track) | `contact` (-3.4, 6.65, 0) = rail + 6.0, `messenger` (-3.4, 7.85, 0) = rail + 7.2 |
| `cat_portal` | right mast foot; masts at x = 0 and -11.3, tracks at -3.4 and -7.9 | `contact_0/1`, `messenger_0/1` |
| `lc_post` | post foot beside the road, faces road traffic (-Z) | `lamp_l` (-0.25, 2.25, -0.13), `lamp_r` (0.25, 2.25, -0.13) (alternating red), `boom` (0.75, 1.0, 0) |
| `lc_boom` | origin = pivot (put it at `lc_post`'s `boom`), lowered along +X (6 m); rotate about Z by +90 deg to raise | `lamp_0..2` on the boom |
| `lc_sign` | post foot, faces -Z | - |
| `bridge_girder`, `bridge_truss` | rail top at the track centre, section z = 0..20 m; chain sections with `next` (0, 0, 20) | |
| `tunnel_portal` | rail top at the track centre; portal face at z = 0 facing -Z, lining 12 m deep (+Z); exit portal = rotate 180 | `inside` (0, 0, 12) |
| `platform_canopy` | platform edge on the **platform top**, platform toward +X, 12 m section along +Z (`next`); left-side platform: rotate 180 | `lamp_0/1` |
| `shelter` (4.0 x 1.6 x 2.6) | footprint centre on the platform top; open side -Z | |
| `station` (22 x 9 m) | footprint centre, front (doors, sign plate) faces -Z: turn it to face the track | `door` |
| `house_red`, `house_yellow` (10 x 7), `block` (40 x 12 x 16), `hall` (40 x 20 x 8) | footprint centre, front -Z | |
| `tree_*` | trunk foot; yaw randomly | |

Signal lamp positions match A1's sprite heads (`ART_SIGNALS_*_LAMPS`, 0.02 m per px), so the existing glow code can
use the tags directly; the 3D lenses are painted unlit (dark tint), the front end adds the glows.

## Liveries (current, researched briefly) and guesses

- **VR green/white (2009-)** is the current scheme of Sr2 (repainted from 2010, from no. 3221 on), Sm3 (originally
  red/white), the InterCity double-deck coaches, Sr3 and Sm4 (Wikipedia: VR Class Sr2, VR Class Sm3). Our versions:
  white bodies, VR green (0, 135, 70) lower bands / doors / cab fronts, dark grey window bands, grey roofs.
  The exact patterns are **guessed** (no photos could be viewed): Sr2 green lower body sweeping up at the cab ends;
  Ed green doors + bottom stripe + dark upper-deck window band; Sm3 green stripe under the window band, light roof.
- **Sm5 (HSL)**: "repainted in a distinctive purple" (Wikipedia; fi.wikipedia: since 2015 violet, white and dark
  grey; HSL 2015: "the sides ... will be painted purple"). A5 ours: violet lower body up to the window band, the violet
  sweeping up over the nose to the windscreen mask, dark grey window band, white upper body, light grey roof, violet
  doors, black windscreen mask with a destination display. The exact split is **guessed** (no photo could be viewed);
  no yellow door lining (could not be confirmed).
- **Dr16** (A6, researched from photos): VR white/green (the 2009- scheme, on repainted units such as 2805, 2809,
  2815): white hoods + cab, green band along the hood bottoms rising into a slanted stripe on the long hood, big green
  "VR" on the cab sides, mid-grey frame with a white deck edge, yellow end steps. (The other scheme seen to the end is
  white/red with grey hood panels; A3's all-red was a guess and wrong.) **Freight wagons**: brown, tank dark grey with
  an orange hazard plate, log wagon with timber stacks, gondola with a stone load (generic, no specific VR types).
- **Sm3 is a 6-car unit**: 2 x 27.15 + 4 x 26.15 = 158.9 m matches the documented length exactly (the brief said 7).
- Dimensions not in ROLLING_STOCK.md are estimates: Sm5 end/middle car split 19.8/17.8 m, all bogie positions,
  Ed/Edo door positions (one door per side at each end of the low-floor section), heights (Sr2 4.3 m body,
  Sm5 4.15, Sm3 3.85, Ed 5.1 m), floor/body-bottom heights, Edo cab shape.
- Not modelled: VR logos and numbers (the left body side shows the side painting mirrored, so no text on sides),
  CEd/Edfs/Eds/ERd variants (use `ed` for now; a variant can be a second texture with the same UV layout through
  `mesh_draw_ex`'s texture override), snow, night lighting, opening doors.
- Signal heads, gantry height (beam at ground + 7.9..8.6 m, above the catenary) and the lattice catenary masts are
  generic designs matching A1's art, not exact RHK drawings. The crossbuck is the red-bordered white St Andrew's
  cross; lights alternate red.

## Integration notes (for the later task)

- Pick `_lo`/`_hi` by `rata.ini [video] quality`; LOD by distance with `mesh_lod(m, dist, lodScale)`.
- Static draw: `mesh_draw_ex(m, &world, lod, texOverride, tint, pass)`; opaque pass first, alpha-tested parts in the
  alpha pass (lattice, trees). Vehicles are opaque only.
- World matrix per vehicle from the two bogie points on the track (see above); signals: mast at the object's lateral
  offset, head at `head`; catenary: one `cat_mast` per span with its contact tag on the wire polyline.
- Expect ~+1-2 ms on the VM in busy views; tune with lodScale before cutting models.

## A5: better train models (2026-11-28)

**What changed (hi only; lo meshes keep A3's counts, their shapes follow the new noses where it was free):**
- **Noses / cabs** rebuilt from monotone profile curves (`body.mono`) for top line, bottom line and plan width:
  Sm5 Flirt (bulging chin, raked windscreen, rounded cap), Sm3 Pendolino (7 m nose, convex top line, wrap-around
  windscreen 2.1-4.4 m back, pointed plan), Sr2 Lok 2000 (lower front leaning back from the buffer beam, raked
  windscreen, strongly rounded corners), Edo (vertical lower front, raked cab-level windscreen), Sm4, Sr3 Vectron
  (near-vertical front, chamfered roof edge), Dr16 (two front windows). Body sections at three resolutions from one
  shape function: lo (A3 count), mid (LOD1), det (LOD0: 21 points with skirt + tumblehome + roof crown).
- **3D nose livery**: a per-vehicle colour function `col(x, y, d)` (d = distance from the cab face) paints the nose
  zone of the side canvas and the whole front canvas (a depth image of the nose seen from the front gives d per
  pixel), so stripes, windscreen masks and lamps wrap around the nose with no seam between the front and side
  projections (A3's black triangles on the Sm3 nose are gone). Lamps are painted where the tags are.
- **Textures 512x512** for the 14 vehicle atlases (same layout and UVs; side canvases painted at 80 px/m, fronts at
  160): framed windows with tinted glass and seat backs, doors with gaps, rubber seals, windows and open buttons,
  cab doors, panel joints, crisper louvres; detail sub-regions in the bogie region (louvres, fan grille, radiator
  grille, bellows folds, tread plate) for roof units and gangways. lo stays 128 (box-filtered from the same atlas).
- **Parts** (`rsd.py`): bogies with shaped side frames, 12-segment wheels, axle boxes with covers, primary springs,
  air springs (passenger) / flexicoil springs, dampers and motors (loco), brake blocks + double coils (freight
  Y25-style); single-arm pantographs with 4 post insulators, base frame, lower arm + guide rod, A-frame upper arm,
  head with two strips and bent horns, air-bellows drive (raised and folded versions); main breaker on insulators,
  surge arrester, HV roof cable; roof AC / equipment units with louvred sides and fan grilles; buffers with housing,
  plunger and head, hook, hanging coupler link and brake hoses; Scharfenberg couplers (EMU cabs); bellows gangways;
  boarding steps and grab rails at cab doors; V ploughs with a blade; horns; underframe boxes, fuel tank, air tanks.
  Wagons: Y25-style bogies, sole bars, brake cylinder + reservoir, shunter steps and rails, box-wagon roof ribs and
  end ladders, tank dome + walkway with railings + ladders + 24-sided tank, log-wagon end stake frames + extra logs,
  gondola stanchions + rim.
- **LOD chain** (hi): LOD0 < 60 m, LOD1 < 250 m (medium body, `bogie_mid` / `panto_mid` / `buffers_mid`),
  LOD2 = lo LOD0 < 800 m, LOD3 = lo LOD1. `sm5_bogie_hi`: 522 < 60 m / 284 < 250 m / 8.
- **Budget limits found in the front end**: one mesh part per LOD must have < 6000 vertices and <= 12000 indices
  (`win98/scene.cpp` `BATCH_V`; a bigger part is silently skipped, `scene_mdl.inl` line ~167): validator `verts_max`
  5800 and LOD0 <= 3900 tris. Largest: sr2 3676 tris. `e_mesh.cpp` logs "mesh lod over lit max" for LODs over 4096
  vertices (only `mesh_draw_lit` has that limit; the scene path does not use it).
- **Previews**: every vehicle sheet shows the new hi LOD0 next to A3's hi (3/4 front, side, close front), the new
  front view, 3/4 rear, LOD1, wire, lo LOD0/1; consists as before.

**Texture size and the front end (no win98/ change made):** `win98/main.cpp` sets `ri.maxTexSize = 256`, and
`r_d3d6.cpp d_tex_create` then uses the 256 mip of any bigger texture (log `warn: tex 512x512 over max 256x256, using
level 1`, one line per vehicle texture). So **today the T40 shows the 512 atlases at 256** (still a little crisper than
A3's, box-filtered from the 2x painting). To get 512 on capable cards, the front-end agent can change one line in
`main.cpp` (before `r_init`): `ri.maxTexSize = g_quality ? 512 : 256;` - the Voodoo3 stays at 256 by its own caps
(`s_cp.maxTexW` from `dwMaxTextureWidth`), lo textures are 128 anyway. Side effects to check: other art loaded whole
through `tex_get` that is bigger than 256 (gauges 512, jkv / font / signs 512, help 1024, x2 sheets) would also load
at 512 on high (sharper, more VRAM); hi vehicle textures need ~0.7 MB each at 16 bit with mips (14 = ~9.6 MB vs
~2.4 MB at 256); `[video] texBudgetKB` is 16000 on big screens (a warning only, textures are managed). The gallery's
L (lo/hi) switch keeps the renderer's setting from start-up. Data size: the hi vehicle BMPs grow from 2.7 to 11 MB.

**Guesses:** all nose dimensions are by eye from memory of the real trains (no drawings), Sm5 livery split (above),
Edo cab shape, roof equipment positions, underframe boxes.

## A6: Dr16 rebuilt as a hood unit (2026-11-28)

**Research** (Wikimedia Commons Category:VR Class Dr16, 8 photos looked at; en/fi Wikipedia):
- en.wikipedia https://en.wikipedia.org/wiki/VR_Class_Dr16 : "a single, off-centre cab"; 17.60 x 3.2 x 4.73 m;
  prototypes white/red, series white/red with grey on the engine covers (from 2803), 2816 / 2819 repainted white/green
  2010-11, ArcticRail livery on 2811. fi.wikipedia https://fi.wikipedia.org/wiki/Dr16 : VR withdrew the class from
  regular service on 8 Sep 2025; ArcticRail runs 2811 / 2813.
- Photos (Commons file pages): side views 2806 https://commons.wikimedia.org/wiki/File:VR_Dr16_locomotive_in_Oulu_Jul2009_001.jpg
  and 2813 https://commons.wikimedia.org/wiki/File:VR_Dr16_locomotive_in_Tornio_Sep2008_001.jpg ; short-hood end 2806
  https://commons.wikimedia.org/wiki/File:VR_Dr16_locomotive_in_Oulu_Jul2009_003.jpg ; long-hood end 2811
  https://commons.wikimedia.org/wiki/File:VR_Dr16_2811.jpg ; white/green 2805
  https://commons.wikimedia.org/wiki/File:VR_Dr16_2805_Hyvink%C3%A4%C3%A4.JPG , 2815
  https://commons.wikimedia.org/wiki/File:Dr16_locomotive_2815_in_Tornio_20130917_001.jpg , 2809 (2023)
  https://commons.wikimedia.org/wiki/File:Finnish_train_T_5137_in_Tornio_20230128_001.jpg ; 2806 still white/red in 2025
  https://commons.wikimedia.org/wiki/File:Finnish_train_PYO_269_in_Tornio_20250708_001.jpg .
- Findings: hood unit on a full-width frame with walkways + railings; long hood (radiator grille at its outer end,
  exhaust stack right behind the cab), one full-width cab (curved roof, AC unit on top, door + ladder on each side,
  two front and two rear windows), short hood; hood tops about at the cab window sills; flat hood ends with two low
  lamps + red tail lamps per side and twin top lamps on the hood top edge; Bo'Bo' bogies (1250 mm wheels) mostly
  hidden behind the deep frame side; yellow steps at the frame corners. The user's description is right (the cab sits
  between the hoods, off-centre toward the short hood). Not the Dv12 (also a centre-cab hood unit, but smaller, 14 m).

**Model** (`art/models/dr16.py`, dimensions measured from the two side photos, scaled to 17.6 m; +-0.3 m):
frame z 0.55-17.05 (deck 1.33, side 0.70-1.33, 3.2 wide), long hood 0.95-9.85, cab 9.85-13.20 (3.08 wide, eaves
4.18, roof 4.42, AC unit to 4.72), short hood 13.20-16.65, hoods 2.12 wide x 3.30 high, stack z 9.45 to 4.62.
**+Z = the short-hood end** (cab front); the rear (`_r` tags) is the long-hood end. Bogies 4.0 / 13.6 kept (the photos
give ~3.7 / 13.2; kept so tags and the front end's chord stay as they were), wheelbase 2.8, wheels 1.25 m.
- hi LOD0 2794 tris / 4736 verts: rounded hoods + cab roof, frame with raised ends, stack with rim + base, AC unit
  (louvres + fan), horns, mirrors, door rails + steps, loco bogies, fuel tank + air reservoirs, walkway railings
  (posts, top + mid rails, end platforms), lamp housings (low white, red, twin top), buffers + hook + hoses, yellow end
  steps. LOD1 798 (medium body, bogie_mid, top rails, buffers_mid). lo 100 / 44 / 20 (chamfered boxes + stack +
  bogie sides / boxes / frame + hood + cab boxes); hi LOD2/3 = lo LOD0/1.
- Own atlas layout (ref 256): long hood side, short hood side, both hood ends, hood roofs, cab end walls (above
  y 3.25), frame side, **two cab sides** (+X and -X painted separately so "VR" reads correctly on both sides; the
  hoods share one mirror-symmetric painting), A3's `sw` + `bogie` / detail regions unchanged (swatches + `frame`,
  `rail`, `yellow`, `deck`). Extra preview `art/preview/models/dr16_views.png` (both sides, rear end, cab close, top).
- Tags: same 14 names as before in lo and hi (coupler_f/r, bogie_f/r, lamp_f/r l/r/t, tail_f/r l/r); only the lamp
  positions moved (onto the hood end faces). `tools/mshtags.py`: 0 problems. Validator 0 errors, `--check` identical.
- Guesses: exact panel / louvre / port positions, the green stripe's exact shape and position on the long hood, the
  simplified VR logo, cab window sizes, roof fan grilles, underframe boxes. Not modelled: numbers, the TRANSTECH
  label, the white/red scheme (could be a second texture on the same UVs via `mesh_draw_ex`'s texture override).

