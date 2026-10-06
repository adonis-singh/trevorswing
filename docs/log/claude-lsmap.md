# claude-lsmap: Los Santos inside native MSM2 — feasibility test (Maze Bank Tower)

## 2026-10-06 13:00–14:30 — structure mapped, smoke tests, plan

What MSM2 places in the world and where it lives (details: docs/msm2-world-format.md):

- One level (`levels\i20_city\i20_city.level`), 1797 open-world tiles of ~130 m (`tile_<col><row>`), each with
  several zones; the one that matters is `tile_XX_ground.zone`. A zone asset = 4 parts: the zone DAT1, a DAT1 holding
  the tile's static collision as one Havok 2020.2 tagfile (hknpPhysicsSceneData, 2 bodies, each a compound of
  compressed-mesh / convex / box instances with a SIMD tree), a 57 KB table (not identified), an empty part.
- Model instances are 320-byte records in zone section 0x06ABCAB2 (world matrix, local sphere + half extents, model
  index at +0x110, material-override index at +0x130), listed by offset in 0x6987F172; the count the instantiator
  uses is that list's size / 4 (FUN_142e31e7e). Models are referenced through the zone's model table 0xC6A5905E
  (ids + path offsets), requested by the zone loader FUN_142e2cc10.
- Collision instances carry the model-instance index as their shapeTag.
- Buildings are kits: hundreds of shared kit models per tile; models carry no collision (only collision-only test
  models do); geometry is in the model asset itself (16-byte quantized vertices, u16 indices, section 0xF4EA9E18).
- Swing volumes / ledge paths: inner assets of the ground zone (kinds 0xBDC5D54A / 0x4F904192), formats already
  decoded in assets/ATTACH_DATA.md and volumes/MSM2_LEDGEPATHS.md.
- Archives: the toc maps asset id -> (archive, offset, size, header); Overstrike's route works on this install
  (toc sha1 318f4345 = Overstrike's v1.130.0.0 table): a raw archive `d\mods\lsmap` + patched toc.

Smoke tests (MSM2 native, save `midtown`, Miles perched at (182, 93.7, -26) in tile_m24):
1. Patched toc + raw archive replacing tile_m24_ground.zone: the game opens `d/mods/lsmap` and boots normally.
2. Moving every model instance of tile_m24 up 30 m in place: the whole tile's buildings rise (screenshot
   data/scratch/claude-lsmap/smoke3.png). Zone records are what the renderer draws.
3. Three NEW instance records (copies of a ground slab, appended to 0x06ABCAB2 + 0x6987F172) placed in the air:
   rendered (smoke5.png). The world format takes new placements; no wall there. (Two earlier attempts looked like a
   failure only because the copied surfaces faced up and the camera was below them: backface culled.)

Plan (doing it now):
1. Converter `lsmap/` (Python, run with volumes/.venv): read GTA's Maze Bank Tower (`dt1_11_dt1_tower`, drawable
   14248 in data/engine/cache: 20 geometries, ~30k vertices, BC1/BC3 textures) from the engine cache (tsimport output).
2. Write MSM2 assets: one .model (template-based on a plain kit model: one mesh per GTA geometry, 16-byte vertices),
   one .material per GTA material (instance of `required\materials\basic_normal_gloss.materialgraph`), .texture per
   GTA texture (GTA's BC blocks copied, all mips in the SD part, toc texture meta added).
3. Place it in a ground zone over the East River (~650 m east of the spawn), as a new instance record + model table
   entry.
4. Collision: new instances in the tile's main compound (scaled hknpBoxShape instances approximating the tower's
   tiers from GTA's collision mesh), SIMD tree extended with a leaf node.
5. Swing volumes (facade panels + tier boxes from volumes/gen_volumes_v1 rules) and ledge paths (roof edges) appended
   to the zone's inner assets.
6. Record a native session (harness/run-msm2.sh, hook pad script): swing to it, wall-run, land on the roof; render
   the video.

## 2026-10-06 14:30–15:30 — Maze Bank Tower in native MSM2: renders, collides, wall run, roof, swing

Converter `lsmap/` (Python, `volumes/.venv/bin/python lsmap/build.py install|remove|report`):
- `gta.py` reads `dt1_11_dt1_tower` (drawable 14248 in data/engine/cache: 20 geometries) and GTA's collision
  triangles of `hei_dt1_11_*.ybn` (data/gta/collision). GTA -> MSM2 axes (x, z, -y), a proper rotation.
- `model.py` writes the .model on the template of a plain kit model (jp_oldbrick_wall_4x8); rebuilding that kit model
  from its decoded geometry reproduces every section and the part split except float rounding. The UV exponent is the
  byte at mesh +22 (checked on 2,700 shipped meshes: their stored UV area = area of i16/16384 UVs x 4^e), not +62 as
  first guessed. Vertex normal/tangent packing verified on shipped models.
- `material.py` (basic_normal_gloss instances), `texture.py` (GTA BC blocks, all mips in the asset + toc meta).
- `zone.py`, `dat1.py`, `toc.py` (byte-identical round trips), `havok.py` (TAG0 read/append/write; byte-identical round
  trip), `collision.py` (box shapes + instances + SIMD tree), `prisms.py` (collision mesh -> tiers of convex outlines),
  `install.py` (hard-linked copy ~/Games/MSM2-lsmap: the shipped install is never written; run with
  `MSM2_ENV=MSM2_GAME_DIR=$HOME/Games/MSM2-lsmap`, the new variable in harness/run-msm2.sh), `take.py` (live take +
  video capture).

Placement history:
1. East River 20 m off the shore (tile_q24): rendered with GTA's textures (screenshot from 260 m), but no save spawns
   near it and blind driving there took long; the tower base also floated (river surface y ~ -4.3).
2. Final: a Midtown construction lot 25 m north of the peter_tower / midtown spawn perch (tile_m24): 1263 kit instances
   moved 2 km down, their 1909 collision instances moved likewise, 21 swing volumes and 137 ledge paths dropped; tower
   base at y 0.6. Every take now starts at the tower.

Collision: first build passed straight through. Cause: the new SIMD root named its children by non-consecutive node
indices; all 2,791 internal nodes of the shipped trees checked (m24, i22, q24) use one consecutive block, used slots
first, so the query evidently computes child = data[0] + slot. Rebuilt breadth-first with consecutive blocks: Peter
wall-runs on it. The core was hollow (12 m deep facade boxes); boxes now reach the outline's inradius.

Takes (data/recordings, native MSM2, specs frame + swing + state, video.mp4):
- lsmap_maze_bank_1 (harness record, pad lsmap/pads/maze_bank.pad): swing anchored on the tower's west face
  (184, 105, -65), then away; no wall run (RT pressed in the air means swing).
- lsmap_maze_bank_2 (live): same opening swing on the tower.
- 3, 4, 5, 6: route tuning (4 circled the tower in a horizontal wall run; 5 ran up but held RT too long and sprinted off
  the roof; 6 complete but the dive-off swing anchored 200 m lower).
- lsmap_maze_bank_7 (lsmap/take.py): jump, sprint, WallRunMove up the south face 100 -> 286 m in 13 s, JumpOverLedge
  over the setbacks, JumpLandIdle on the roof, Idle, Run, Jump off the north edge, AirDive, Swing (neighbour at y 95),
  land. MSM2 only swings when an anchor is above the hero: off the top of the tallest tower around, the first anchor is
  far down. That is MSM2's rule, not a missing volume.
Video: data/lsmap/video/maze_bank_msm2.mp4 (take 2 0-9 s + take 7), copied to the Mac
~/Desktop/trevorswing-videos/lsmap/ with maze_bank_msm2.txt and a contact sheet (looked at: Peter on the facade,
running up, on the setbacks, on the roof beside the crown, at the edge, diving, landing on a neighbour).

Not done / limits of the test:
- The facade looks flat: GTA's tower texture is plain glass stripes (UV 0..0.9 over 280 m) and basic_normal_gloss has no
  reflections; an MSM2 window/glass graph would be the next material.
- No far LOD / impostor: the tower is drawn while tile m24 is streamed (seen from 260 m), not from across the city.
- Lighting: the tile's baked light grid still describes the removed lot.
- NPCs, cars and gameplay data of the lot were not looked at (only its model instances, collision, volumes and ledges).
- Pad-script takes do not replay identically (takes 3-6 diverged with the same inputs), so the take is a live run.

## Full Los Santos: what it would take

Sizes: GTA's Los Santos city area ~16 km^2 (downtown cache alone: 11.6M collision triangles, data/engine/cache
drawables 3.4 GB, textures 8 GB); MSM2's open world 1797 tiles x ~130 m (~30 km^2 incl. water).

| item | size | difficulty | notes / unknowns |
|---|---|---|---|
| bulk geometry export | ~30-50k GTA archetypes in the city, shared ones as shared MSM2 models (MSM2 itself instances kits) | medium, 3-4 days | converter scales as is; split meshes > 65k vertices; one model per archetype, instances per tile |
| materials | GTA shader families (normal_spec, alpha, decal, glass, emissive, tint palettes, detail) | medium, 4-5 days | map to MSM2 graphs (basic_normal_gloss, decal, window/glass, emissive); alpha-test and decal sort need checking |
| textures | ~tens of thousands | low-medium, 2 days | large ones need the streamed span-1 part (layout seen on shipped textures) for memory |
| tile mapping + clearing | 1797 tiles | medium, 3 days | proven on one lot: move MSM2 records/collision away, drop volumes/ledges; also decals, lights, actors, `_gameplay` / `_fx` zones |
| collision, buildings | all buildings | done in principle | prism boxes from GTA's collision (this test) |
| collision, terrain / roads / props | most triangles | hard, 1-2 weeks | needs an hknpCompressedMeshShape writer (hkcdStaticMeshTree sections, quantized vertices, data runs carrying the surface flags, Aabb5Bytes tree) — the main technical unknown; boxes cannot follow hills |
| swing volumes + ledge paths | whole map | low, 1 day | volumes/ already generates them for all of Los Santos in MSM2's record layouts; write per tile |
| far LOD | whole skyline | unknown, 3-5 days | impostor zones (`zone_impostors_*`) not decoded; without them Manhattan's impostors stay on the skyline or nothing is drawn far away |
| lighting | 6 time-of-day light grids per tile + reflection probes | wall for correct GI | baked by Insomniac's tools (zonelightbin / envprobes assets, only loaded by the exe); new geometry gets the old grid's light. Mitigation: neutral grids (format RE, ~3-5 days) |
| NPCs / traffic | streets | unknown, 1-3 weeks or leave out | unitnavdata zones, pedestrians/parking inner assets, traffic lanes not decoded; GTA's paths.tsc exists as source |
| performance / streaming | ~10+ GB raw archive | unknown | MSM2's memory budgets vs GTA density; DirectStorage reads raw archives (works here) |

Rough total for a swingable Los Santos with MSM2 traversal, no traffic/NPCs, Manhattan's baked lighting:
6-10 weeks, the compressed-mesh collision writer and the far-LOD impostors being the big unknowns; correct baked
lighting is not reachable without Insomniac's baker.
