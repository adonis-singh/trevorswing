# volumes: GTA V collision extraction and attach-candidate features

Generates, from GTA V Enhanced game files on disk, the static collision of downtown Los Santos and a
first set of format-neutral attach-candidate features (ledge/roof edges, vertical corners, pole tops,
building-tier boxes), and generated swing volumes in MSM2's `SwingVolumes` record layout
(`assets/ATTACH_DATA.md`) calibrated on MSM2's own Manhattan volumes (`MSM2_CONVENTIONS.md`), plus a runtime
file for the GTA plugin; and Los Santos ledge paths (roof edges, street-light, pole and rooftop perches, parkour
ledges on props, fence railings) in MSM2's baked
`LedgePaths` record format, decoded and measured in `MSM2_LEDGEPATHS.md`, plus their runtime file (`.tslp`). All outputs contain game-derived data and go to `data/gta/` (gitignored). No game
process is run.

## Commands

```sh
volumes/setup.sh   # once: CodeWalker.Core at a pinned commit + Linux patch, build cwextract, Python venv
volumes/run.sh     # extract -> renders + landmark report -> features -> feature renders -> v1 volumes + .tsvol + C++ check -> candidates -> LS ledge paths + .tslp + C++ check -> comparisons (about 7 min)
```

The GTA plugin reads the whole map's volumes and ledge paths:

```sh
volumes/run_world.sh   # run.sh's pipeline on 1.5 km tiles (+150 m margin) of the map in data/gta/world/<x>_<y>/ (TS_GTA_DATA), 3 at a time on 3 cores each, then merge_world.py
```

`merge_world.py` writes `data/gta/volumes/gta_swing_volumes_world{.npz,.tsvol,_stats.json}` and
`data/gta/ledgepaths/gta_ledgepaths_world{.tslp,_stats.json}`: downtown's records first and in their order (its
`.tsvol` and `.tslp` records are byte-identical, checked by merge_world.py; gen_ledgepaths.py stores float64 points in its npz), then each
tile's volumes and paths whose centre lies in the tile, outside downtown and above 2 m under sea level (the
ground estimate, tuned on downtown, takes the sea bed's relief for buildings: about 1 in 3 of the first southern
tiles' volumes were under water; the Alamo Sea's bed and steep terrain are not filtered). Tiles with no collision in the
default IPL state or without land in the tile (open sea, North Yankton) fail in one of the steps and are listed in
`data/gta/world/failed.txt` (18 of the 63 on 2026-10-06; 45 done).
The standalone engine (tse_game, side-by-sides) keeps downtown's files: MSM2's attach database holds 20K volumes.

`run.sh` steps, which can also be run on their own:

| Step | Command | Output |
|---|---|---|
| Extract | `dotnet volumes/cwextract/bin/Release/net10.0/cwextract.dll ~/Games/GTAV data/gta/collision -1100 700 -1500 100 3.0` | `data/gta/collision/{collision.npz,index.json,no_collision_archetypes.txt,init_errors.txt}` |
| Extract with small props (prop ledges, railings, ledge-path probes) | the same with `data/gta/collision_props` and `0.3` (22 s) | `data/gta/collision_props/` (same files, 42,305 records) |
| Renders, heightmap, landmarks | `volumes/.venv/bin/python volumes/render.py` | `data/gta/renders/*.png`, `data/gta/renders/landmarks.json`, `data/gta/collision/heightmap_1m.npz` |
| Features | `volumes/.venv/bin/python volumes/features.py` | `data/gta/features/{edges.npz,corners.npz,poles.json,boxes.json,summary.json}` |
| Feature renders | `volumes/.venv/bin/python volumes/render_features.py` | `data/gta/renders/features_*.png` |
| v1 swing volumes + runtime file | `volumes/.venv/bin/python volumes/gen_volumes_v1.py` | `data/gta/volumes/gta_swing_volumes_v1{.npz,.tsvol,_stats.json}` |
| C++ reader / query check | `g++ -std=c++17 -O2 -o /tmp/tsvol_check volumes/runtime/tsvol_check.cpp && /tmp/tsvol_check data/gta/volumes/gta_swing_volumes_v1.tsvol` | stdout |
| Launch / corner candidates | `volumes/.venv/bin/python volumes/candidates.py` | `data/gta/features/candidates{.npz,_summary.json}` |
| LS ledge paths + runtime file | `volumes/.venv/bin/python volumes/gen_ledgepaths.py` | `data/gta/ledgepaths/gta_ledgepaths{.dat1,.tslp,.npz,_stats.json}` |
| C++ ledge-path reader check | `g++ -std=c++17 -O2 -o /tmp/tslp_check volumes/runtime/tslp_check.cpp && /tmp/tslp_check data/gta/ledgepaths/gta_ledgepaths.tslp` | stdout |
| MSM2 vs GTA statistics | `volumes/.venv/bin/python volumes/compare_stats.py` | `data/gta/volumes/compare_v1_stats.json`, `volumes/compare_v1_stats.md` |
| MSM2 vs LS ledge-path statistics | `volumes/.venv/bin/python volumes/compare_ledgepaths.py` | `data/gta/ledgepaths/compare_ledgepaths.json`, `volumes/compare_ledgepaths.md` |
| Ledge-path render (MSM2 tile beside a GTA area) | `volumes/.venv/bin/python volumes/render_ledgepaths.py <msm2 tile> <gta cx> <gta cy> <out.png> [eye dx dy dz]` | PNG |
| Side-by-side render | `volumes/.venv/bin/python volumes/render_compare.py tile_l24 <gta x0> <gta y0> <out.png> [eye dx dy dz]` | PNG in `data/gta/renders/` |
| Area render (perspective + top view) | `volumes/.venv/bin/python volumes/render_area.py <gta cx> <cy> <half> <out.png> [eye dx dy dz]` | PNG |
| Candidate render | `volumes/.venv/bin/python volumes/candidates.py render <gta cx> <cy> <half> <out.png>` | PNG |
| GTA area vs MSM2 low-rise (object_conventions.py's measurements on a GTA area) | `TS_GTA_DATA=<tile dir> volumes/.venv/bin/python volumes/compare_lowrise.py <volumes.npz> <out.json> name:cx:cy:half ...` | JSON |

Extractor arguments: `<gta_dir> <out_dir> <xmin> <xmax> <ymin> <ymax> <min_prop_height>`. The extractor also
writes `entities.json`: every default-state HD/orphan-HD placement in the region with its archetype bounding box,
bounding sphere, LOD distance and flags (used for tree canopies and deck street lights).

MSM2 measurement (`volumes/msm2/`, reads MSM2 game files through `assets/msm2lib`, read-only):

| Step | Command | Output (`data/gta/msm2_conventions/`) |
|---|---|---|
| Geometry vs volume measurements | `cd volumes/msm2 && ../.venv/bin/python measure_conventions.py midtown/<i>of4` for i = 0..3, then `measure_conventions.py merge midtown 4` | `midtown_{panel,box,cube,slab}.npz`, `midtown_tiles.json`, `midtown_box_contents.json` |
| Point volumes vs model instances | `../.venv/bin/python point_volumes.py midtown midtown` | `points_midtown.json` |
| Summary numbers | `../.venv/bin/python analyze_conventions.py midtown` | `midtown_summary.json` |
| Setback, box, tree, light measurements | `../.venv/bin/python extra_conventions.py midtown` | `midtown_extra.json` |
| Low-rise tiles (Queens/Brooklyn) | the four steps above with `lowrise <tile ...>` (tiles in `MSM2_CONVENTIONS.md` s7) | `lowrise_{panel,box,cube,slab}.npz`, `lowrise_{tiles,summary,extra}.json`, `points_lowrise.json` |
| What volumes sit on: buildings by height, objects by class | `../.venv/bin/python object_conventions.py <label> <tile ...>`; `subset <label> <new label> <tile ...>` re-summarises some of them | `<label>_objects.json` |
| Objects only (model AABBs, whole districts) | `../.venv/bin/python object_conventions.py objects <label> <i>of<n> <district ...>` for i = 0..n-1, then `merge_objects <label> <n>` | `<label>_objects.json` |
| MSM2 render | `../.venv/bin/python render_msm2.py <tile> <out.png>` | PNG |
| Decode LedgePaths of all 1,797 tiles | `../.venv/bin/python ledgepaths.py` (16 s) | `data/msm2/ledgepaths/ledgepaths.npz` |
| LedgePaths vs Midtown geometry | `../.venv/bin/python measure_ledgepaths.py midtown/<i>of4` for i = 0..3 (about 17 min each, in parallel), then `measure_ledgepaths.py merge midtown 4` | `midtown_ledgepaths{.npz,_tiles.json}` |
| Roof-edge perch placement | `../.venv/bin/python ledge_inset.py tile_l24 tile_i22 tile_k21 tile_j28 tile_h23 tile_l26` | `midtown_ledge_inset.json` |
| LedgePaths summary numbers | `../.venv/bin/python analyze_ledgepaths.py` | `ledgepaths_summary.json` |
| Record encoder round trip | `volumes/.venv/bin/python volumes/lpformat.py check [tile ...]` (from the repo root) | stdout |

## Tools and why

- **CodeWalker.Core** (github.com/dexyfex/CodeWalker, commit `485d56b`, netstandard2.0) as a library from
  a small .NET 10 console app (`cwextract/`). It is the only maintained reader with GTA V Enhanced (gen9)
  support: it derives the AES key by hash-searching `GTA5_Enhanced.exe` (`GTA5Keys.GenerateV2`) and
  decrypts the NG tables from its embedded `magic.dat`, opens gen9 RPFs, parses `.ybn/.ydr/.ydd/.yft/.ymap/.ytyp`
  and the `_cache_y.dat` map/bounds indexes, and resolves DLC overlays (`GameFileCache`). It runs natively
  on Linux with one patch (`codewalker-linux.patch`: RPF relative paths used `\\` joins). No Wine needed.
- gtautil / RageLib forks were not used: they predate gen9 RPFs.
- **Open3D `RaycastingScene`** (Embree, CPU) for renders and the geometric ray tests on the 11.6M-triangle scene.
  No GPU or display is needed.

## What is extracted

The world state is CodeWalker's default world view: all 103 DLCs in `dlclist.xml` order (CodeWalker
skips `patchday27ng` unless selected, a CodeWalker workaround). Files superseded by DLCs
(`dt1_11_0.ybn` replaced by `hei_dt1_11_0.ybn`) are resolved through `YmapDict`/`YbnDict`; stale
cache nodes for superseded ymaps are skipped (1,171 in this region).

1. **Static exterior bounds** (`kind: "ybn"`): every `.ybn` whose cache-file extents overlap the region,
   minus interior bounds (local-space; listed in manifest interiors), minus `hi@` (weapon-only
   high-detail duplicates, type flags `MAP_WEAPON` only) and `ma@` (no type flags) files. Whole files are
   kept, so geometry extends somewhat past the region edge.
2. **Placed props** (`kind: "entity"`): root, non-MLO entities of every ymap whose entity extents overlap
   the region (plus 60 m margin), lod level HD or ORPHANHD, CEntityDef flag 4 (embedded collision
   disabled) not set. Collision comes from the archetype's drawable: `.ydd` entry, `.ydr`, or `.yft`
   (`PhysicsLOD1.Bound`, else the drawable bound). Transformed by entity position and orientation.
   Entity scale is **not** applied (my understanding is that RAGE does not scale prop physics; not
   verified in-game). The scale is recorded; 42 kept entities have scale != 1. Props whose world-space collision is shorter than `min_prop_height` (3 m) are dropped
   (litter, benches, bins; 40,227 entities). 14,717 entities have no embedded collision at all (weeds, ivy, litter, building
   detail meshes whose collision is in the static `.ybn`; none reference a physics dictionary). See
   `no_collision_archetypes.txt`.

Every bound type is triangulated: BVH/geometry triangles as-is; polygon boxes (4 diagonal corners,
CodeWalker's reconstruction); polygon spheres/capsules/cylinders and standalone box/sphere/capsule
(local Y axis)/cylinder (local Y)/disc (local X) bounds tessellated with 12 segments. Round primitives
are also written analytically (`prim_*` arrays).

## Output format

Coordinates: GTA world space, metres, x east, y north, z up. float32.

### `data/gta/collision/collision.npz`

| Array | Shape, dtype | Meaning |
|---|---|---|
| `vertices` | (V,3) f4 | world-space vertices |
| `triangles` | (T,3) i4 | vertex indices |
| `tri_record` | (T,) i4 | index into `index.json` `records` |
| `tri_material` | (T,) u1 | index into `index.json` `materials` (from `materials.dat`) |
| `tri_material_flags` | (T,) u2 | RAGE bound material flags |
| `tri_type_flags` | (T,) u4 | composite child type flags; bit names in `index.json` `type_flag_bits` (GTA ArchetypeFlags: bit1 MAP_WEAPON, bit2 MAP_MOVER, bit5 MAP_VEHICLE, bit19 FOLIAGE, ...). 0 = bound not in a composite |
| `tri_include_flags` | (T,) u4 | composite child include flags (same bit names) |
| `tri_prim` | (T,) u1 | source primitive: `index.json` `prim_kinds` = Triangle, Box, Sphere, Capsule, Cylinder, Disc |
| `prim_kind`, `prim_a`, `prim_b`, `prim_radius`, `prim_material`, `prim_type_flags`, `prim_record` | (P,...) | analytic round primitives in world space (axis a to b, radius; a == b for spheres) |

### `data/gta/collision/index.json`

Top level: `format`, `game`, `region_xy`, `min_prop_height`, `selected_dlc`, `materials`, `prim_kinds`,
`type_flag_bits`, `map_groups` (manifest map-data groups = IPLs), `stats`, `records`.

Each record: `id`, `kind` (`ybn`|`entity`), `name` (ybn file or archetype), `source` (RPF path of the
ybn / ydr / ydd / yft), `tri_start`, `tri_count`, `vert_start`, `vert_count`, `bbox_min`, `bbox_max`,
`bound_types` (counts per bound class), `map_group` (IPL group name if the ybn or ymap belongs to one, else
null). ybn records add `layer`, `cache_min`, `cache_max`. Entity records add `asset`
(`ydr`|`ydd`|`yft_physics`|`yft_drawable`), `ymap`, `ymap_source`, `scripted` (name of the scripted
ymap in its parent chain, else null), `position`, `rotation_xyzw`, `scale_xy_z`, `entity_flags`,
`archetype_flags`, `lod_level`, `physics_dictionary`.

**Default world state** (`gta_collision.Collision.default_mask()`): records with no `map_group` and no
`scripted`, and triangles without the FOLIAGE type flag. IPL-gated collision is kept in the file but
excluded here (list of groups in `docs/log/volumes.md`).

`gta_collision.load()` returns all of the above as numpy arrays plus the index.

### `data/gta/collision/heightmap_1m.npz`

`x` (W,), `y` (H,) cell centres; `z` (H,W) top surface z of the default-state collision (NaN = no hit);
`tri` (H,W) triangle index into `collision.npz` (-1 = no hit).

### `data/gta/features/` (first pass, format-neutral)

- `edges.npz`: convex horizontal ledge/roof edges. `p0`, `p1` (N,3) endpoints, `outward` (N,3)
  horizontal unit normal pointing off the ledge, `drop` (N,) metres to the next surface below, measured
  0.3 m outward (min of 3 samples), `top_exposed` (N,) nothing above the edge (heightmap top equals the edge z),
  `record` (N,) source record, `length` (N,). An edge is kept if it borders an up-facing face
  (normal z > 0.85) next to a non-up face on the convex side, or is an open edge of an up-facing face, and has a surface
  at least 2 m below its outward side, no wall within 0.4 m outward, length >= 1 m after merging collinear chains.
- `corners.npz`: convex vertical corners between two wall faces (|normal z| < 0.3, dihedral > 25 deg),
  vertical edges chained. `xy`, `z0` (bottom clipped to the surface just outside), `z1`, `n0`, `n1`
  (wall normals), `outward` (horizontal bisector), `record`. Span >= 3 m, no geometry within 0.5 m outward.
- `poles.json`: list of `{source: "entity"|"ybn_primitive", record, name, base, top, height, ...}`.
  Entity poles: props >= 4 m tall whose lower 60% fits in 1.5 m xy, with `arm_tip`/`arm_reach` (street
  light arms, signal masts). Primitive poles: vertical capsules/cylinders (radius < 0.6 m) in static ybns,
  stacked pieces merged, >= 4 m. `tree_trunk: true` when material is TREE_BARK.
- `boxes.json`: oriented boxes per building tier from the heightmap (`z_bottom` local street level, `z_top`
  tier roof, `center_xy`, `axis_u/v`, `half_u/v`, `footprint_fill`). This is a stand-in for MSM2's box volumes
  (`SwingHintVolume` etc.; see `docs/re/gdc-notes.md`); footprints with fill < 0.5 are skipped.
- `summary.json`: counts and parameters.

Round primitives (sphere/capsule/cylinder/disc) are excluded from edge/corner detection since their
facets come from tessellation; boxes and triangles are used.

### `data/gta/features/candidates.npz` (launch / perch / corner candidates, format-neutral)

Written by `candidates.py` from the same building tiers as the v1 volumes; `gen_ledgepaths.py` turns them into
MSM2 ledge-path records (below). Swing corners need **no markup**: `SwingCornerMarkup` has one property, `AllowBoostCornering`
(default 1 when absent), and targeting is a 5-ray fan against collision (`docs/re/abilities/swing-corner.md`). So
nothing is generated for corner markup; the corners below are for perch/launch use and for checking coverage.

| Arrays | Meaning |
|---|---|
| `ledge_p0`, `ledge_p1` (N,3), `ledge_outward` (N,3), `ledge_drop` (N,), `ledge_chain` (N,), `ledge_tier` (N,) | roof-edge segments: one per facade run of a tier at least 6 m above its street, at the roof height; `drop` = roof minus local street; consecutive runs of an outline ring meeting within 1 m of height share a `chain` id (a polyline) |
| `corner_p` (M,3), `corner_n0`, `corner_n1`, `corner_outward` (M,3), `corner_angle` (M,), `corner_drop` (M,), `corner_tier` (M,) | convex roof corners where two consecutive runs of one outline meet: turn >= 30 deg, both faces >= 3 m and >= 6 m high; position = intersection of the two wall lines at the lower roof height; `angle` = interior angle; `outward` = normalised sum of the face normals |
| `pole_top`, `pole_base` (K,3), `pole_source` (K,) 0 entity 1 ybn primitive, `pole_name` (K,) into `pole_names` | tops of pole props and vertical primitives >= 4 m (no trees or bushes) |

The corner rule is the prominence filter for `corners.npz`: 79,343 raw vertical corners become 2,637 roof corners
(interior angle p50 91 deg, height above street p5 / p50 / p95 7 / 16 / 104 m).

### `data/gta/volumes/gta_swing_volumes_v1.npz` (MSM2 record layout, GTA world space)

Written by `gen_volumes_v1.py` from the rules measured on MSM2's baked Manhattan volumes
(`volumes/MSM2_CONVENTIONS.md`). One row per volume, same fields as MSM2's baked `SwingVolumes` records
(`assets/ATTACH_DATA.md`, 116-byte record):

| Array | Shape, dtype | Meaning |
|---|---|---|
| `transform` | (N,4,4) f4 | row-vector matrix: rows 0..2 = local X, Y, Z unit axes, row 3 = center (GTA world) |
| `half_extents` | (N,3) f4 | half size along local X, Y, Z |
| `center` | (N,3) f4 | = `transform[:,3,:3]` |
| `radius` | (N,) f4 | `|half_extents|` |
| `u0` | (N,) u4 | 1 (MSM2's common value) |
| `flags` | (N,) u4 | MSM2 flag bits (docs/re/attach-points.md): bit0 bottom face, bit1 +Z face only, bit4 two-sided sides + top face; 0 = four side faces |
| `label`, `label_names` | (N,) u1 | generator: facade_panel, tier_box, roof_box, tree_point, mast_point, flag_point, deck_slab, deck_light |

Every generated volume is upright (local Y = world up). The rules and the MSM2 numbers behind them are in
`MSM2_CONVENTIONS.md` (sections s1-s5, also cited in `gen_volumes_v1.py`). Building geometry comes from `tiers.py`:

1. Slabs: heightmap cells whose top is a thin slab (<= 4 m) with >= 4.5 m of open space below and open to the
   sides. A connected slab is a deck when >= 30% of its top is road material, else a canopy when it is within 15 m
   of the ground. Both are removed from the building tiers.
2. Tiers: cells >= 3 m above the ground estimate, grouped 4-connected with height steps < 1 m, >= 8 cells.
3. Outline rings per tier (contours simplified with 1.5 m tolerance), cut into facade runs where the roof is >= 3 m
   above the outside; runs split only at roof-height jumps > 2.5 m and merged across ring vertices when collinear
   within 1.5 m. Each run's wall plane is snapped with 9 horizontal rays. Each run gets a local street: the lowest
   heightmap surface within 60 m outward (not below the ground estimate), median of 5 positions.

Generators:

- **facade_panel** (flags 2): one 0.4 m panel per run, outer face on the wall, local +Z outward, bottom 1 m below
  the run's local street (setback tiers included), top at the tier roof, split evenly above 60 m. Tiers under 6 m
  above their street are skipped. A rooftop stage (a tier standing on a roof, at most 37 m above it, not boxed:
  ridges, crowns, penthouses with irregular footprints) starts 1 m below that roof instead of the street.
- **tier_box** (flags 0): a tier filling >= 85% of its min rotated rectangle (towers standing inside a podium count
  as filled footprint), at most 55 x 28 m, not a rooftop stage: one box from the street to the roof instead of
  panels.
- **roof_box** (flags 0): a tier standing on a roof (>= 80% of its boundary, roof >= 4 m above street), long side
  <= 41 m, 2-37 m above that roof, rectangle fill >= 0.7: box from the roof to its top. Lower roof clutter is skipped;
  larger upper stages fall through to the panel / tier_box rules.
- **tree_point** (flags 16, or 0 for trees >= 15 m): trees >= 12 m tall (entity bounding boxes), tallest first,
  >= 7 m apart; 4 cubes of 1 m at the crown diagonals (0.44 x half width, 3.49 m below the top, +-2 m stagger) for
  crowns >= 8 m wide, else one cube 2.69 m below the top.
- **mast_point** (flags 0): 2 m cube 1.16 m below the top of masts/antennas standing >= 4 m above ground.
- **flag_point** (flags 2): 0.5 m panel 0.22 m above the top of `prop_flag*` props.
- **deck_slab** (flags 1): deck slabs cut into ~150 m2 pieces (k-means), min rotated rectangle each, top on the
  road surface, 3 m thick, at least 1.5 m clear of the ground below.
- **deck_light** (flags 1): 0.95 m cubes 0.2 m below the top of street lights standing on decks.

Not generated, following MSM2: ordinary street lights and signals, canopies and building overhangs.

### `data/gta/volumes/gta_swing_volumes_v1.tsvol` (runtime file for the GTA plugin)

Written and checked by `runtime.py` (C view: `volumes/runtime/tsvol.h`). Little endian; offsets are from the
start of the file.

| Offset | Type | Field |
|---|---|---|
| 0 | char[8] | magic `TSVOL\0\0\1` |
| 8 | u32 | version = 1 |
| 12 | u32 | record_size = 116 |
| 16 | u32 | volume_count |
| 20 | u32 | grid_nx |
| 24 | u32 | grid_nz |
| 28 | u32 | grid_item_count |
| 32 | f32[12] | `gta_to_msm2`, 3x4 row-major `[R | t]`: `p_msm2 = R p_gta + t`, R rows (1,0,0), (0,0,1), (0,-1,0), t = 0 |
| 80 | f32 | grid_origin_x (MSM2 x of the low edge of cell column 0) |
| 84 | f32 | grid_origin_z (MSM2 z of the low edge of cell row 0) |
| 88 | f32 | grid_cell (metres, 32) |
| 92 | u32 | records_offset (128) |
| 96 | u32 | cell_start_offset: `grid_nx * grid_nz + 1` u32 prefix sums; cell (ix, iz) = `iz * grid_nx + ix` |
| 100 | u32 | cell_items_offset: `grid_item_count` u32 volume indices |
| 104 | u32 | labels_offset: `volume_count` u8 generator labels (order of `label_names` above) |
| 108 | u32[5] | reserved, 0 |

Records are MSM2's baked 116-byte `SwingVolumes` record, **already in MSM2 space** (Y up, metres):

| Offset | Type | Field |
|---|---|---|
| 0 | f32[4][4] | row-vector transform: rows 0..2 = local X, Y, Z unit axes, row 3 = center; column 3 = (0,0,0,1) |
| 64 | f32[3] | half_extents |
| 76 | f32[3] | center (= row 3) |
| 88 | f32 | radius = `|half_extents|` |
| 92 | u32 | u0 = 1 |
| 96 | f32[3] | local anchor point (0,0,0), the runtime field at +0x60 (docs/re/attach-points.md) |
| 108 | u32 | id = 0 (as in MSM2's baked data) |
| 112 | u32 | flags (as above) |

The plugin converts a GTA position to MSM2 space with `gta_to_msm2` (`(x, y, z) -> (x, z, -y)`), queries, and
converts attach points back with the transpose of R. The transform applies to every row of a GTA-space record
(axes and center); local axes stay as they are, so half extents and flags carry over unchanged.

Spatial index (ours). The RE docs describe MSM2's gather as a sphere query on an undocumented registry
(`docs/re/attach-points.md` section 4, registry at 0x1499e9dc0, radius cfg+0x08 + 3 with BroadSearchRadius 62,
at most 0x600 candidates, 128 kept). The registry's layout is not documented, so this file uses a **uniform XZ
grid of our own**: each 32 m cell lists every volume whose XZ disc (center, radius `|(hx, hz)|`, exact because
volumes are upright) overlaps the cell. A query visits the cells overlapping the query square, de-duplicates, and
keeps volumes whose disc is within the radius. `runtime.validate` checks the round trip against the npz and
200 random 65 m queries against brute force; `runtime/tsvol_check.cpp` checks the C++ reader (`tsvol::View`) the
same way with 20,000 queries and verifies every record is a unit right-handed frame.

Query semantics for the plugin. `View::query(x, z, radius, seen, fn)` returns every volume with
`|center_xz - (x, z)| <= radius + |(hx, hz)|` in increasing index order; this is exactly MSM2's XZ reject
(`dist > |(hx, hz)| + cfg8`, attach-points.md section 4) with `cfg8` = radius. MSM2's own registry is a 3D sphere
query and it keeps the first 128 records in registry order, which is not known; with `radius` = 65 the XZ result
is a superset of MSM2's candidates (height is not filtered), and the plugin applies the 128 cap in index order.
Record order is generator order (panels and boxes by tier, then trees, masts, flags, deck slabs, deck lights). On the v1 file a 65 m query
returns 64 volumes on average and exceeds 128 in 0.7% of random positions near volumes.

Axis mapping. GTA is z-up, MSM2 is y-up. Both are treated as right-handed, and the proper rotation
`(x, y, z)_gta -> (x, z, -y)_msm2` maps GTA world into MSM2 world. MSM2's handedness is inferred from its data,
not confirmed in code.

### `data/gta/ledgepaths/` (LS ledge paths, MSM2 LedgePaths records)

Written by `gen_ledgepaths.py` from `candidates.npz` and the placed props in `data/gta/collision_props`; rules and
MSM2 numbers in `MSM2_LEDGEPATHS.md` section 6.

- `gta_ledgepaths.dat1`: an MSM2 LedgePaths asset body (DAT1 type `0xD8CC8FD1`, sections count `0x752C4A43` and
  entries `0x5804E6D5`), records in MSM2 space, encoded by `lpformat.py` (linear curves). It decodes with the same
  decoder used on the game's tiles (`msm2/ledgepaths.py`).
- `gta_ledgepaths.npz`: `label`/`label_names` (roof_edge, pole_perch, light_perch), `npts`, `start`, `looping`,
  `length`, `drop` (candidate roof minus street), `points_gta`, `points_msm2`.
- `gta_ledgepaths.tslp`: runtime file for the plugin; `gta_ledgepaths_stats.json`.

Kinds: `roof_edge` = PerchType 3, flags 0xed (one path per roof-edge chain, snapped onto the measured edge, points
at corners, loops around closed rings); `light_perch` = PerchType 1, flags 0x140048, 0.44 m on street-light and
signal tops; `pole_perch` = PerchType 4, flags 0x410004c, 0.2 m on other pole tops.

`.tslp` layout (little endian, offsets from the file start; C view `runtime/tslp.h`):

| Offset | Type | Field |
|---|---|---|
| 0 | char[8] | magic `TSLP\0\0\0\1` |
| 8 | u32 | version = 1 |
| 12 | u32 | path_record_size = 56 |
| 16 | u32 | path_count |
| 20 | u32 | point_count |
| 24, 28 | u32 | grid_nx, grid_nz |
| 32 | u32 | grid_item_count |
| 36 | f32[12] | `gta_to_msm2` `[R | t]` (as `.tsvol`) |
| 84, 88, 92 | f32 | grid_origin_x, grid_origin_z, grid_cell (32 m) |
| 96 | u32 | paths_offset (128) |
| 100 | u32 | points_offset |
| 104 | u32 | cell_start_offset (`grid_nx * grid_nz + 1` u32 prefix sums) |
| 108 | u32 | cell_items_offset (u32 path indices) |
| 112, 116 | u32 | dat1_offset, dat1_size: the MSM2 asset body above, same path order |
| 120 | u32[2] | reserved |

Path record (56 bytes): u64 actor_id (entry +0x40), u64 flags (LedgePath component +0x78), u32 first_point,
u32 point_count, u16 material (+0x82), u8 flags2 (+0x86 without the 0x80 the loader ORs in), u8 perch_type (+0x87),
u8 looping, u8 label, u16 0, f32[3] center (XZ bounding-circle centre, y = mean point height), f32 radius (XZ
bounding circle), f32 length, u32 0. Point (24 bytes): f32[3] position (MSM2 world), f32[3] up.

`tslp::View::query(x, z, radius, seen, fn)` returns every path whose XZ circle lies within `radius` of (x, z), in
index order (same grid scheme as `.tsvol`); `View::closest(i, q)` gives the closest point, segment tangent and
distance on path i. `runtime/tslp_check.cpp` walks the embedded DAT1 with the MSM2 entry size rule and compares
every header and point with the path records, checks 20,000 grid queries against brute force and `closest`
against dense sampling.

### `data/gta/volumes/gta_swing_volumes_v0.npz`

First pass (tier boxes wrapped with panels, pole and trunk-top cubes); superseded by v1. Same fields, with
`kind` labels facade_panel, solid_box, pole_top, tree_top.

## Verification

`render.py` ray-casts the default-state scene: top-down height map with landmark annotations, seven
perspective views, and `landmarks.json` (top z, roof z, street z, footprint area/bbox, triangle counts,
top record). Checked against the landmark positions from the task (see `docs/log/volumes.md`).
