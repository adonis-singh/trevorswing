# MSM2 swing attach data (level markup)

How Insomniac's swing attach volumes are stored in the shipped Manhattan data, decoded from the files
on disk (no game run). Tools: `assets/msm2lib/zone.py`, `assets/scan_swing_volumes.py`,
`assets/render_swing_volumes.py`. Output (gitignored): `data/msm2/attach/`, renders in `data/msm2/renders/`.

## Where the data lives

- The open world is 1797 tiles, `levels\i20_city\openarea\open_world\tile_<col><row>\tile_<col><row>_ground.zone`
  (other per-tile zones: `_gameplay`, `_building`, ... carry an empty or no SwingVolumes asset).
  Tiles are about 130 m apart. District per tile comes from the impostor zone names
  `i30_open_world_impostors_<district>_<tile>_ground.zone`; Midtown is columns h..q, rows 20..29 (101 tiles).
- Each `ground.zone` has an inner-asset list (zone section `0x4D7BC1C7`: repeated `{u32 kind, u32 size, DAT1}`).
  The inner asset of kind `0xBDC5D54A`, named `SwingVolumes` (DAT1 type `0x08BEED8C`), is the baked volume set.
  The exe names this system `GameplayBuiltVolumeSystem<SwingHintVolumeBuilt>` (`kSwingVolumes`, "Swing Volume Data").
- These are **built** from Houdini-generated `SwingHintVolume` actors: the zone's actor-name table
  (`0xDC625B3D`) lists names like `0x869973152b3d3410_SwingHintVolume_29_0` (`<building/prefab id>_SwingHintVolume_<n>_0`).
  Open-world tiles do not reference `actors\swinghintvolume\swinghintvolume.actor` directly; that actor is
  used by 18 mission/instance zones, `swinghintvolume_nobuild.actor` by 7 embed zones.

## SwingVolumes record format (verified on all 100,280 records)

```
section 0xC7F59BB2: u32 count
section 0x6A2F8294: count x 116 bytes, little endian
  +0   f32[4][4] transform   row-vector world matrix: rows 0..2 = local X, Y, Z axes (unit), row 3 = center, col 3 = (0,0,0,1)
  +64  f32[3]    half_extents  box half size along local X, Y, Z (meters)
  +76  f32[3]    center        == transform row 3 (max diff 0)
  +88  f32       radius        == |half_extents| (max diff 3e-5), bounding sphere for the sphere database
  +92  u32       u0            1 (99.5%) or 3 (544 records); meaning unknown
  +96  u32[4]    zero          always 0
  +112 u32       flags         SwingHintVolumePrius bools (below)
```

World space is Y-up, meters (same as models). 99.84% of transforms are orthonormal; 158 prop-markup
records have unit rows that are skewed (126), degenerate (15, a zero row) or mirrored (8).

### flags

The exe's SwingHintVolumePrius property-name table (`.rdata` file offset 0x86a80a0, and again at 0x86a8330)
lists five bools in this order, with their editor descriptions next to them:

| bit | property | editor description |
|---|---|---|
| 0x01 | AttachToBottom | Allow lines to attach to the bottom plane of the volume |
| 0x02 | AttachToInterior | Allow lines to attach to the interior and top planes of the volume |
| 0x04 | ZFaceAttachOnly | Limit attachments only to the positive z-face of the volume |
| 0x08 | DynamicMotion | Update the system position with the volume, not supported by built volumes |
| 0x10 | CustomLineAttach | If set, all lines using this volume attach to the actor position |

The bit assignment is inferred from that declaration order and is **not yet confirmed in code** (the RE
workstream should confirm it in the SwingHintVolumeBuilt loader or the attach query). It fits the data.
Bits 0x04 and 0x08 never occur; 0x08 is documented as unsupported for built volumes. The geometry of each
value matches the meaning:

| flags | count (city) | Midtown | geometry (median size x,y,z in m) | reading |
|---|---|---|---|---|
| 0 | 38,611 | 4,348 | solid boxes 4.4 x 8.2 x 4.0; building masses, setbacks, roof structures | side faces only |
| 2 | 23,773 | 8,585 | thin panels 11 x 42.5 x 0.4, bottom at ground (y=0), local +Z outward | building facade wrap, top plane allowed |
| 1 | 4,817 | 42 | slabs and girders 9 x 3 x 7; bridges, elevated roadways (East River 778, tile_u41 bridge approach, Park Ave viaduct) | swing-under structure |
| 3 | 95 | 44 | panels 8 x 19.7 x 0.9 | panel + bottom |
| 16 | 5,816 | 630 | cubes about 1 m, at tree-top height (~15 m), park and street-tree layouts | tree markup, line attaches to the volume center |
| 17 | 27,168 | 264 | slabs 4 x 2 x 5 at ~21 m, mostly Queens/Brooklyn/Central Park | tree canopies, center attach + bottom |

Kind-2 panels: local +Z points away from the local centroid of neighbouring panels for 67% vs 20%
toward it (30 m neighbourhood), i.e. +Z is the outward face normal. Thickness is 0.4 m for 94% of Midtown panels.

## Statistics

City (all tiles): 100,280 volumes in 1385 of 1797 tiles. Per district: brooklyn 17,763, midtown 13,913,
queens 12,489, financial_district 8,720, greenwich 7,217, upper_east 7,033, chinatown 6,698, harlem 4,329,
upper_west 4,248, central_park 3,759, hells_kitchen 3,663, others below 3,300 (`data/msm2/attach/stats.json`).

Midtown (101 tiles, 13,913 volumes, median 112 per tile, max 953):

- 98.8% are rotated only about Y (vertical boxes). The in-game street grid is axis-aligned: 83% have
  yaw within 5 degrees of a world axis, the rest spread (angled buildings, props).
- Facade panels (flags 2): width p5/50/95 = 1.0 / 10.5 / 43 m, height 0.65 / 49 / 147 m, thickness 0.4 m;
  bottom at y=0 (p50), top p50 57 m, p95 301 m, max 330 m.
- Boxes (flags 0): x 0.57 / 4 / 36, y 0.5 / 15.7 / 160, z 0.4 / 4 / 33.5 m; bottom p50 5.4 m; top p50 46 m, max 442 m.
- tile_i22 (Times Square area): 217 volumes, x -367..-271, y 0..251, z -406..-282.

Renders (`data/msm2/renders/`):

- `attach_tile_i22_top.png`, `attach_tile_i22_3d.png`: Midtown 3x3 tiles around tile_i22 (2343 volumes)
- `attach_tile_l24_top.png`, `attach_tile_l24_3d.png`: Midtown 9x9 tiles h20..p28 (11,093 volumes)
- `attach_tile_u41_3d.png`: bridge (flags 1), `attach_tile_l29_top.png`: park trees (flags 16), `attach_tile_an15_*`: Queens trees (16/17)

Samples as JSON (center, axes, half extents, flags): `data/msm2/attach/sample_tile_i22_r1.json`, `sample_tile_l24_r4.json`.
All records: `data/msm2/attach/swing_volumes.npz` (fields as above + `tile_index`, `tile_names`).

## Other swing markup (located, placement not decoded)

These are ordinary zone actors (not baked). Actor assets and the zones that use them (from dag dependencies):

| actor asset | zones | notes |
|---|---|---|
| `actor\volume\vol_swingcornermarkup\vol_swingcornermarkup.actor` (SwingCornerMarkup) | 310, mostly open-world ground tiles (e.g. tile_m24, tile_i22) | corner swing markup |
| `actor\volume\vol_swingundervolume\vol_swingundervolume.actor` (SwingUnderVolume) | 74, mostly Brooklyn/Queens tiles (t43, y44, aa44, r43, v36) | |
| `volume\vol_heroswingsetupvolume\vol_heroswingsetupvolume.actor` (HeroSwingSetupVolume) | 18 (aa44, z43, falcon chase, missions) | switches SwingSetupConfig per region; also `_combat_area` (tile_a07), `_openwater` (i20_global_gp) |
| `volume\vol_swinghintvolume_dynamic\...actor` (SwingHintVolume, `DynamicMotion: true`) | 386, crime overlays | moving hint volumes |
| `actor\volume\vol_swinghintvolume_dynamicheight\...actor` (+SwingVolumeDynamicHeight, `AttachToBottom`, `DynamicMotion`) | 4, Sandman finale | properties MaxDeltaDown, MaxDeltaUp, RelativeHeroHeight |
| `actor\volume\vol_swingjumpboost\vol_swingjumpboost.actor` (SwingJumpBoostVolume) | 1 | |
| SwingPushVolume (`Hero::SwingPushVolume`) | no actor asset found | |

The actor assets carry only the component class plus overrides (`vol_swinghintvolume_dynamic` sets
`DynamicMotion: true`). Where the instances are placed is not decoded yet. What is known about the ground
zone (tile_i22), from the zone loader `FUN_142e2cc10`, which looks up every section listed here:

- `0x78684035` is the actor type table. It has `size / 12` entries: n u64 actor asset ids, then n u32
  path-string offsets. tile_i22 has 96 types, all resolved by name, and `vol_swingcornermarkup` is
  index 52. The loader requests each one as an asset (`FUN_1428a7690`). It is a list of types, not
  instances.
- `0x06ABCAB2` is a sequence of render records with a common 128-byte header. The header holds a world 4x4
  (row-vector) at +0, a type code at +92 whose top byte is the class, half extents at +112, and the record
  size at +124 (low 24 bits; bit 31 is a flag). tile_i22 walks exactly: 9,654 records.
  - Class 0: model instances (320/352 bytes, 7,755 records, indexed by `0x6987F172`).
  - Class 1: lights (256 bytes, 886, indexed by `0x97FF6EB5`).
  - Class 2: 184/264-byte records (indexed by `0xBDAB2B0D` and others).
  - Class 3: decals (704 bytes, with material path; indexed by `0xBCF43558` and `0x91DE11D9`).
  - Class 5: 160-byte records (85, indexed by `0x927C4EC3`).
- `0xDE61C274` holds 153 local 4x4 matrices (mostly identity).
- `0x81999057` is a list of serialized component-override objects (for example door interaction
  anims), with no transforms.
- `0x0CF58A6E`, `0x5E54ACCF` and `0xD86A7934` are link tables of 64-bit ids.
- No other section of the ground zone contains world-space matrices or position triplets. The actor
  instance transforms are therefore stored somewhere else, possibly as compressed transforms or in a
  streamed per-zone entity asset.
- Leads for RE: the zone loader cluster at RVA 0x2e29000..0x2e35000 (`FUN_142e2cc10` and the functions
  that use `0xD86A7934` at 0x2e32293 and `0x5E54ACCF` at 0x2e32343).

Inner asset kinds are CRC32 of enum names in the exe: `0xBDC5D54A` kSwingVolumes, `0x4F904192`
kLedgePaths, `0xDC36C889` kPedestrians, `0x25E7B810` kBreakables, `0x597ACFF3` kItemSpawner,
`0xDDCBC64D` kWallCrawlBlockerVolumes, `0xC09E4703` kSimpleEnterVolumes, `0x15BFF165` kSoundEmitter
(also kFlocks and kParkingSpaces). Swing volumes and ledge paths are the only baked traversal markup.

LedgePaths (inner asset `0x4F904192`, DAT1 type `0xD8CC8FD1`; tile_i22 has 501 paths, 269,680 bytes):
variable-size entries starting with a world 4x4, a u64 id, a u32 count and a second copy of the matrix,
followed by spline control data. They back perch, ledge and zip-launch-ledge markup (`perchpoint_ledgepath`,
`gbl_curve_ziplaunchledge`, `buildingedge_ledgepath`). Layout beyond the header is not decoded.

## Implications for the GTA volume generator

- Generate oriented boxes (center, 3 unit axes, half extents), Y-up in MSM2 terms, with a bounding radius.
- Buildings: one thin (0.4 m) panel per facade face, local +Z = outward normal, local Y up, from the ground
  to the roof line, width = face width (median 10.5 m, max about 43 m per panel), flags AttachToInterior;
  plus solid boxes (flags 0) for masses, setbacks and rooftop structures.
- Bridges and overpasses: slabs with AttachToBottom.
- Trees and small props: ~1 m cubes at the canopy top with CustomLineAttach (the line goes to the center).
- Density reference: Midtown median 112 volumes per tile (about 130 x 130 m).
