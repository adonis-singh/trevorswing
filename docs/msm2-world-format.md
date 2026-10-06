# MSM2 world content: what a map needs, and what the lsmap converter writes

How Marvel's Spider-Man 2 (PC v1.130/1.131, the install in ~/Games/MSM2) stores its open world, read from the files
and the zone loaders in Spider-Man2.exe, and proven by adding GTA V's Maze Bank Tower as new content
(lsmap/build.py, docs/log/claude-lsmap.md). "Required" = the game needs it for a building to exist and be traversed;
"optional" = the game runs without it (the content just lacks that feature).

## Archives and the toc

- `toc` (DAT1 behind magic 0x34E89035): per asset id (CRC64 of the lower-case path, `msm2lib.core.crc64_path`) the
  archive, offset, size and a header offset; 256 spans (span 0 = assets with headers, span 1 = streamed texture mips,
  the rest audio/localisation); texture ids + 72-byte texture metas. Readers: assets/msm2lib/core.py, lsmap/toc.py
  (byte-identical round trip). Layout as Overstrike's TOC_I29.
- Archives `d/<name>`: DSAR (LZ4 / GDeflate blocks) or raw. New content goes into a raw archive (lsmap:
  `d\mods\lsmap`) plus a patched toc (archive table entry + asset entries, inserted sorted). The game opens it and
  reads from it (verified: the file is open in the game process, and edited zones render).
- An asset = header {u32 type, u8 0, u8 part count, u16 extra, (u32 size | flags, u32 x) per part} + parts. The
  header lives in the toc, the parts in the archive. lsmap/dat1.py.
- `dag` / `dagstr`: names and dependencies, for tools; the game does not need entries for new assets (none added).

## World structure

- One level `levels\i20_city\i20_city.level`; the open world is 1797 tiles of ~130 m (`tile_<col><row>`, column
  letter = x / 130 m east, row = z / 125 m south; Y is up, -Z is north). Each tile has several zones (`_ground`,
  `_gameplay`, `_fx`, `_light_grid`, `_aud_*`, embedded `*.embed.zone` states). Everything a building is lives in the
  tile's `_ground.zone`. Far away the tile is drawn by `zone_impostors_*` (baked impostors, optional for new content:
  without one a new building is simply not drawn beyond the tile's streaming range).
- Zone asset (type 0xA23BC2E8), 4 parts: 0 the zone DAT1, 1 a DAT1 "Zone PID Physics" whose only section 0x9629C287
  is the tile's static collision as one Havok 2020.2 tagfile, 2 an unidentified table (kept as is), 3 empty.

### Zone DAT1 sections (the ones that matter)

| section | content | for a new building |
|---|---|---|
| 0x06ABCAB2 | placed records, 128-byte common header {f32 world[4][4] (row vectors, scale included), local bounding sphere centre + radius, local half extents, u32 kind (top byte = class), f32 scale[3], u32 size \| flag} + class body. Class 0 model instance (320/352/384 bytes; +0x110 u16 model-table index, +0x100 128-bit instance id, +0x130 material-override index or -1), 1 light, 2 (volumes), 3 decal, 5 (184/160) | required: one class-0 record (appended) |
| 0x6987F172 | u32 offsets of the class-0 records = the model-instance index; the instantiator's count is this section's size / 4 (FUN_142e31e7e), so appending a record + offset adds an instance | required |
| 0xC6A5905E | model table: n u64 asset ids then n u32 path offsets (into the DAT1 string blob); requested by the zone loader FUN_142e2cc10 | required: one entry |
| 0x97FF6EB5, 0xBCF43558, ... | offsets of lights, decals, ... | optional |
| 0x4D7BC1C7 | inner assets {u32 kind, u32 size, DAT1}: kSwingVolumes 0xBDC5D54A, kLedgePaths 0x4F904192, kPedestrians, kBreakables, kItemSpawner, kWallCrawlBlockerVolumes, kSimpleEnterVolumes, kSoundEmitter | swing volumes + ledge paths: required for traversal to attach; the rest optional |
| 0x3D8DBDB8 | zone header (identity matrix, zone id) | kept |
| 0x81999057, 0x78684035, 0xDC625B3D | component overrides, actor types, actor names (scripted / interactive content) | optional |

Edits keep every unchanged section at its offset and append grown sections (lsmap/dat1.py `save_stable`), so
absolute offsets other data holds stay valid. Proven in game: moving tile_m24's records moved its buildings;
appended records render.

### Models (type 0x1B069A8A)

Buildings are kits: a tile places hundreds of shared kit models (walls, windows, trims) plus its own ground models.
A model asset has two parts, split at the geometry section; sections (lsmap/model.py has the field list):
0x283D0383 bounds and position scale; 0x78D9CBDE meshes (128 bytes each: counts, offsets, position scale, material
index, surface/UV area, centre and half extents in units of 256 x scale, UV exponent at +22); 0xF4EA9E18 geometry
(16-byte vertices: i16 xyz, i16 bitangent word, u32 normal + tangent, i16 uv; u16 indices, per-mesh blocks);
0x3250BB80 material paths + ids; 0x06EB7EFC / 0x811902D7 LOD "looks" (8 LOD slots; one look "Default");
0x707F1B58, 0xDF9FDF12, 0x4CCEA4AD copied from a kit template. Normal/tangent packing checked against shipped models
(decoded normals match face normals, decoded tangents match UV gradients). Kit and ground models carry no collision.

### Materials (type 0x3B180DB4) and textures (type 0x3E7886C8)

- Most materials are small instances of a shared material graph (`required\materials\basic_normal_gloss.materialgraph`
  and a few others) with texture slots (crc32 of the slot name -> path) and float parameters (section 0xF5260180).
  New materials need no shader: lsmap writes basic_normal_gloss instances (colour, normal, gloss).
- Textures: a DAT1 header (0x4EDE3593: sizes, dimensions, DXGI format, mip counts) + the mips; big textures put
  their top mips in span 1 (streamed). New textures here keep every mip in the asset (allowed: shipped small textures do
  the same) and get a toc meta entry. GTA's BC1/BC3 blocks are copied as they are (DXGI 71/72, 77/78; BC5 83).

### Collision (zone part 1, required)

hknpPhysicsSceneData -> one hknpPhysicsSystemData with two static bodies; each body's shape is an hknpCompoundShape
whose instances are the tile's collision pieces: hknpCompressedMeshShape (one per kit model, ~770 per tile),
hknpConvexShape, hknpBoxShape, hknpCylinderShape, nested compounds. hknpShapeInstance = {quat rotation, float3
translation, u16 leafIndex, u8 flags, float3 scale, u16 shapeTag = the model-instance index, u16 destructionTag,
relptr shape}. A compact hkcdSimdTree bounds the instances (node 0 empty, node 1 root, 4 SoA boxes per node; internal
nodes name their children as one consecutive block, used slots first; leaves hold instance indices, unused leaf slots
0xFFFFFFFF). A shape's userData low 11 bits are its surface's query flags (Physics::IgShapeTagCodec): kMove 1,
kHeroMove 2, kGround 4, kProjectile 8, kTargeting 0x10, kCamera 0x20, kCamObstruct 0x40, kWallRun 0x80, kWater
0x100, kWallCrawl 0x200, kHeroAltMove 0x400; building walls are 0x6BF. Body 1 holds the buildings.

New collision (lsmap/collision.py): new hknpBoxShape objects (the template box's hull topology, written vertices /
planes / obb) placed by new instances appended to body 1's compound (instance array rewritten at the end of DATA),
the SIMD tree extended (old root moved, new root = old tree + the new subtree), compound bounds updated. The tagfile
is DATA (x64 object layout, relative pointers inside) + TYPE + ITEM/PTCH; new objects are new ITEMs so the loader
sets their vtables. Removing existing collision = moving its instances away (the tree keeps the old boxes, queries
miss). Writing compressed meshes (hkcdStaticMeshTree) is not needed for boxes; it would be for arbitrary meshes.

### Swing and traversal markup (inner assets)

- SwingVolumes (0xBDC5D54A): u32 count + 116-byte records {row-vector matrix, half extents, centre, radius, 1,
  0 x4, flags} (assets/ATTACH_DATA.md). Facades are 0.4 m panels with local +Z outward, flags 2 (AttachToInterior).
  Required for web lines to attach to new buildings.
- LedgePaths (0x4F904192): perch / ledge / roof-edge splines (volumes/MSM2_LEDGEPATHS.md, encoder volumes/lpformat.py).
  Roof-edge loops 0.1 m inside the roof outline give perches and ledge grabs. Required for perching on roof edges;
  wall run / wall crawl / landing need only collision.
- Swing corners need no markup (a ray fan against collision). Setup volumes, swing-under volumes, wall-crawl
  blockers: optional.

## What a full map needs, required vs optional

| item | where | required? | lsmap feasibility test |
|---|---|---|---|
| clearing existing content | move class-0 records away, move their collision instances away, drop their swing volumes / ledge paths | required when replacing | 1263 instances, 1909 collision instances, 21 volumes, 137 ledge paths of a Midtown lot |
| geometry | .model per building (or per tile chunk), class-0 records | required | written (19 meshes, 26k vertices) |
| materials + textures | .material instances of shipped graphs, .texture | required | written (19 materials, 33 textures) |
| collision | zone part 1 Havok scene | required | boxes from GTA's collision mesh (300) |
| swing volumes | zone inner asset | required for swinging on it | facade panels (116) |
| ledge paths | zone inner asset | required for perches | roof-edge loops (9) |
| streaming | tile ground zones, streamed by the level by tile | required (content must sit in a tile zone) | hosted by tile_m24 |
| LOD | model looks (8 slots), impostor zones far away | optional (one LOD works; no impostor = not drawn from afar) | one LOD, no impostor |
| lighting | per-tile `zonelightbin` light grids (6 times of day) + `envprobes_*` reflection probes, baked | optional for new geometry: it is lit by the tile's existing grid/probes and the dynamic sun; baked data for a new layout cannot be generated without Insomniac's baker | existing |
| NPC / traffic | `unitnavdata.zone`, kPedestrians, kParkingSpaces, traffic lanes (not located) | optional | none (the lot's peds/cars untouched) |
| gameplay (crimes, missions, collectibles) | `_gameplay` zones, actors | optional | none |

## Proven in game (2026-10-06, native MSM2, docs/log/claude-lsmap.md)

- The converted tower renders with GTA's textures; Peter's web line attaches to it (swing_motion attach point on its
  west face), he wall-runs along and straight up it (HeroStateWallRunMove from y 100 to 286), jumps over its setbacks,
  lands and stands on its roof (HeroStateJumpLandIdle), and dives off it.
- The first collision attempt passed through: the SIMD tree's new root named its two children by non-consecutive
  node indices. Every shipped internal node names its children as one consecutive block; built that way, the boxes
  collide.
