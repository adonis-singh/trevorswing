# volumes: GTA V collision extraction and attach-candidate features

Generates, from GTA V Enhanced game files on disk, the static collision of downtown Los Santos and a
first set of format-neutral attach-candidate features (ledge/roof edges, vertical corners, pole tops,
building-tier boxes), and generated swing volumes in MSM2's `SwingVolumes` record layout
(`assets/ATTACH_DATA.md`) calibrated on MSM2's own Manhattan volumes (`MSM2_CONVENTIONS.md`), plus a runtime
file for the GTA plugin. All outputs contain game-derived data and go to `data/gta/` (gitignored). No game
process is run.

## Commands

```sh
volumes/setup.sh   # once: CodeWalker.Core at a pinned commit + Linux patch, build cwextract, Python venv
volumes/run.sh     # extract -> renders + landmark report -> features -> feature renders -> v1 volumes + .tsvol -> comparison (about 5 min)
```

`run.sh` steps, which can also be run on their own:

| Step | Command | Output |
|---|---|---|
| Extract | `dotnet volumes/cwextract/bin/Release/net10.0/cwextract.dll ~/Games/GTAV data/gta/collision -1100 700 -1500 100 3.0` | `data/gta/collision/{collision.npz,index.json,no_collision_archetypes.txt,init_errors.txt}` |
| Renders, heightmap, landmarks | `volumes/.venv/bin/python volumes/render.py` | `data/gta/renders/*.png`, `data/gta/renders/landmarks.json`, `data/gta/collision/heightmap_1m.npz` |
| Features | `volumes/.venv/bin/python volumes/features.py` | `data/gta/features/{edges.npz,corners.npz,poles.json,boxes.json,summary.json}` |
| Feature renders | `volumes/.venv/bin/python volumes/render_features.py` | `data/gta/renders/features_*.png` |
| v1 swing volumes + runtime file | `volumes/.venv/bin/python volumes/gen_volumes_v1.py` | `data/gta/volumes/gta_swing_volumes_v1{.npz,.tsvol,_stats.json}` |
| MSM2 vs GTA statistics | `volumes/.venv/bin/python volumes/compare_stats.py` | `data/gta/volumes/compare_v1_stats.json`, `volumes/compare_v1_stats.md` |
| Side-by-side render | `volumes/.venv/bin/python volumes/render_compare.py tile_l24 <gta x0> <gta y0> <out.png>` | PNG in `data/gta/renders/` |

Extractor arguments: `<gta_dir> <out_dir> <xmin> <xmax> <ymin> <ymax> <min_prop_height>`. The extractor also
writes `entities.json`: every default-state HD/orphan-HD placement in the region with its archetype bounding box,
bounding sphere, LOD distance and flags (used for tree canopies and deck street lights).

MSM2 measurement (`volumes/msm2/`, reads MSM2 game files through `assets/msm2lib`, read-only):

| Step | Command | Output (`data/gta/msm2_conventions/`) |
|---|---|---|
| Geometry vs volume measurements | `cd volumes/msm2 && ../.venv/bin/python measure_conventions.py midtown/<i>of4` for i = 0..3, then `measure_conventions.py merge midtown 4` | `midtown_{panel,box,cube,slab}.npz`, `midtown_tiles.json`, `midtown_box_contents.json` |
| Point volumes vs model instances | `../.venv/bin/python point_volumes.py midtown midtown` | `points_midtown.json` |
| Summary numbers | `../.venv/bin/python analyze_conventions.py midtown` | `midtown_summary.json` |
| MSM2 render | `../.venv/bin/python render_msm2.py <tile> <out.png>` | PNG |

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
| `label`, `label_names` | (N,) u1 | generator: facade_panel, roof_box, tower_box, tree_point, deck_box, deck_light, canopy_box |

Every generated volume is upright (local Y = world up). Generators (see the module docstring for the rules):

- **facade_panel** (flags 2): `facades.py` finds building outlines on a map-only 1 m heightmap (roof patches,
  simplified outlines, runs where the roof is > 3 m above the outside surface), measures each run's wall plane
  with horizontal rays, and places a 0.4 m panel with its outer face on the wall, local +Z outward. The bottom
  goes 1 m below the outside ground when the facade reaches the street, else it sits on the lower roof (setback);
  the top is the roof edge; runs wider than 43 m are split evenly.
- **roof_box / tower_box** (flags 0): heightmap tiers (`features.py` boxes): small tiers on a roof, and stacked
  boxes for every tier of small-footprint towers.
- **tree_point** (flags 16): 1 m cubes in the canopy of trees >= 8 m (entity archetype bounding boxes from
  `entities.json`): 4 per tree for canopies >= 8 m wide, 1 otherwise, tallest-first with 12 m spacing.
- **deck_box / canopy_box** (flags 1): thin slabs (<= 4 m) with >= 4.5 m of open space below; decks have a road
  top, canopies are street level; cut into 16 m pieces along the slab.
- **deck_light** (flags 1): 0.95 m cubes 0.2 m below the top of street lights standing on decks.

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
200 random 65 m queries against brute force.

Axis mapping. GTA is z-up, MSM2 is y-up. Both are treated as right-handed, and the proper rotation
`(x, y, z)_gta -> (x, z, -y)_msm2` maps GTA world into MSM2 world. MSM2's handedness is inferred from its data,
not confirmed in code.

### `data/gta/volumes/gta_swing_volumes_v0.npz`

First pass (tier boxes wrapped with panels, pole and trunk-top cubes); superseded by v1. Same fields, with
`kind` labels facade_panel, solid_box, pole_top, tree_top.

## Verification

`render.py` ray-casts the default-state scene: top-down height map with landmark annotations, seven
perspective views, and `landmarks.json` (top z, roof z, street z, footprint area/bbox, triangle counts,
top record). Checked against the landmark positions from the task (see `docs/log/volumes.md`).
