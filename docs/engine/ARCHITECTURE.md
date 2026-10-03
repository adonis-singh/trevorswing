# Standalone engine architecture (Phase 2)

The engine replaces `GTA5_Enhanced.exe`. It is a C++20 program (`engine/`) that runs on the player's own GTA V
files, never redistributes game content, and hosts the ported MSM2 traversal (`port/`). This document fixes
the module layout, the import path from the game files, and how each ported GTA system is verified.

Status on 2026-09-30: the importer, the cache, the world view, collision instancing and a headless Vulkan
renderer exist and are verified for downtown (see "Current state" at the end).

## 1. Two stages: import once, then run from our own cache

```
 GTA V install (RPF archives, gen9)            first launch                 every launch
 ~/Games/GTAV  ──────────────────────►  tsimport (.NET 10, CodeWalker.Core)  ──► data/engine/cache/*.tsc ──► engine (C++)
               keys derived from GTA5_Enhanced.exe                                 mmap, no parsing
```

- **Importer** (`engine/importer/`, C#): opens the install through CodeWalker.Core, resolves the file story mode
  streams for every asset (the RPFs story mode mounts, `StoryMode.cs`), converts each asset to the engine's layout and writes the cache. It is
  the only code that knows RPF, resource and gen9 formats.
- **Cache** (`*.tsc`, format in `docs/engine/CACHE_FORMAT.md`): a small container of flat, typed arrays
  (sections). Every element struct is declared once in `engine/include/tse/cache_format.h` with a
  `static_assert` on its size; the importer writes the same layouts. Cross-references are array indices.
- **Runtime** (`engine/src`, C++20): memory-maps the cache and uses the arrays in place. It never touches the
  game files and has no .NET dependency.

### Decision: bind CodeWalker.Core in a .NET importer instead of porting the readers to C++

GOAL.md says to port or bind the community readers, not re-derive formats. We bind, for these reasons:

1. **Size and risk of a port.** CodeWalker.Core is about 178,000 lines of C#, 164,000 of them in `GameFiles`
   (RPF7/gen9 archives and encryption, resource paging and compression, ymap/ytyp/ydr/ydd/yft/ytd/ybn/ycd,
   meta/pso/rbf, gen9 vertex and shader-parameter conversion, DLC overlay resolution). A C++ port is weeks
   of work and every divergence would show up as a wrong asset, which is exactly what we are trying to rule
   out.
2. **It already runs here.** `volumes/` uses the same pinned commit (485d56b) with `volumes/codewalker-linux.patch`,
   .NET 10 and keys derived from the player's `GTA5_Enhanced.exe`. The Phase 1 collision extraction was made
   with it, which gives the engine an independent reference to verify against.
3. **The cost lands once.** Reading happens at first launch; the game loop never calls C#. Measured: the
   downtown import takes about 99 s on this machine (16 threads).
4. **The cache boundary keeps the runtime clean.** The runtime depends only on our format. If the .NET
   dependency ever becomes a problem, the importer can be replaced (NativeAOT publish, or a C++ port of only
   the readers we use) without touching the runtime, and the cache gives a byte-level oracle for that port.

Costs accepted: the importer needs the .NET 10 runtime (a self-contained `dotnet publish` removes that for
players), CodeWalker's conversion of gen9 data to its legacy structures is trusted (it is what CodeWalker's
own renderer uses), and the pinned CodeWalker checkout has no license file (see Open problems).

### What the importer does

| Stage | Source | Output section(s) | Notes |
|---|---|---|---|
| World | all 5,420 active ymaps, ytyp archetypes via `GameFileCache.GetArchetype` | `ymaps`, `archetypes`, `entities`, `tcmods` | entities of the region (+60 m margin) plus the closure of their LOD ancestors; MLO instances skipped (262) |
| Drawables | ydr, ydd, yft (`YdrDict/YddDict/YftDict` after DLC overlays) | `drawables`, `models`, `geoms`, `materials`, `params`, `values`, `vertices`, `indices` | one 48-byte vertex layout, u16 indices per geometry, all four LODs, shader params with names and values, fragment and skeleton poses applied as model transforms |
| Textures | embedded dictionaries and ytd, CodeWalker's lookup order (see below) | `textures`, `texdata` | kept in their GPU format (BC1-7, BGRA8, ...), mips stored consecutively, uploaded without decoding |
| Collision | static ybn overlapping the region, archetype bounds of placed props | `bounds`, `parts`, `polys`, `verts`, `materialnames` | composites flattened to parts; box/sphere/capsule/cylinder kept analytic; interiors skipped (602 ybn) |
| Timecycle | `time.xml`, `w_*.xml` keyframes, `weather.xml`, all `timecycle_mods_*.xml` (base, update, DLCs), `visualsettings.dat` | `samples`, `regions`, `tcvars`, `weathers`, `tcvalues`, `mods`, `modvalues`, `visual`, ... | per weather `[region][var][sample]`; missing values stored as NaN |

Texture lookup follows CodeWalker's renderer, in this order: the drawable's embedded texture; the asset's HD
dictionary; the archetype's dictionary and its HD dictionary; the `gtxd` parent chain (each with HD); the
global `mapdetail` and `vehshare` dictionaries; the drawable's embedded dictionary. HD dictionaries are skipped
for archetypes with flag 16 (suppress HD TXDs).

## 2. Build layout

`engine/CMakeLists.txt` is added by the top-level `CMakeLists.txt` (not when cross-compiling the plugin). It
builds with the repository's global flags (`-ffp-contract=off -fno-fast-math -mavx2 -mno-fma`), which the
traversal port needs for bit-exact floats.

| Target | Contents |
|---|---|
| `tse_core` | cache reader (`cache.cpp`), world view and collision instancing (`world.cpp`) |
| `tse_render` | Vulkan renderer (`render/renderer.cpp`), shaders compiled by `glslc` at build time |
| `tse_verify` | cache consistency check |
| `tse_collision_dump` | collision in world space through the runtime code, for comparison with Phase 1 |
| `tse_render_views` | renders a list of cameras to PNG |
| `engine/importer` | `tsimport` (.NET, built by `engine/importer/build.sh`, not by CMake) |

## 3. Runtime modules

Each module owns one kind of state and talks to the others through plain structs. The main loop is a fixed
order per frame: input, script/world state, traversal or GTA locomotion, physics, animation, streaming,
render.

### 3.1 Core and world (`tse_core`, exists)

- `Cache`: memory-mapped sections, typed spans, strings.
- `WorldView`: entity transforms, the world state (which ymaps are loaded) and the LOD tree.
  - A ymap is loaded when its parent is loaded. Map-group (IPL) ymaps load only if the group is active,
    and scripted ymaps never load by default. The active group list is an input: today it is GTA's own state,
    recorded by the Phase 1 plugin (`data/gta/ipl_state.json`, 32 active groups); later it comes from the
    ported scripts that request IPLs.
  - LOD selection is CodeWalker's LodManager walk: start at root entities within their `lodDist`, and replace a
    parent by all its children when every child is loaded and either the camera is inside the parent's
    `childLodDist` or any child is inside its own `lodDist`. A parent whose children are not all present
    (MLO instances, script-only ymaps, children outside the imported area) keeps drawing, as GTA keeps a LOD
    until its children are streamed in.
  - Drawable LOD by distance with the drawable's four `lodDist` values.

### 3.2 Streaming (to build)

Downtown fits in memory (1.55 GiB of geometry plus 18,718 textures on the GPU), so the current renderer
uploads everything once. For the full map: split the cache into cells of fixed size along the ymap
`entMin/entMax` extents, keep the world, archetype and LOD-tree sections resident (small), and stream
drawables and textures per cell with a byte budget. The LOD tree already tells us which assets can be needed
at a camera position. The importer will run per region on demand, so first launch does not have to convert
the whole map up front.

### 3.3 Renderer (`tse_render`, first version exists)

Vulkan 1.3, headless now; a swapchain is added for the interactive build.

- Dynamic rendering, synchronization2, descriptor indexing with one bindless array of sampled images.
- All geometry in one vertex buffer and one index buffer; one multi-draw-indirect call per pass, draw id in
  `firstInstance` indexes a per-draw storage buffer (object-to-world matrix, texture, palette, flags).
- BC textures are uploaded as stored; image memory is sub-allocated in 1 GiB blocks.
- Reversed-Z infinite projection, vertical field of view (as GTA's `SET_CAM_FOV`), Z-up world.
- Passes: opaque and cutout (render buckets 0 and 3), decals (bucket 2, alpha scaled by vertex alpha, depth
  bias), then alpha and water (buckets 1 and 6) back to front.
- Material handling follows CodeWalker's `BasicShader`. The colour texture is `DiffuseSampler`; for terrain
  it is the first layer. `_tnt` shaders multiply by `TintPaletteSampler` at column = vertex colour0.b
  (colour1.b for `trees*`) and row = entity tint. Shaders that write no albedo are not drawn: shadow
  proxies, normal/spec/ambient/emissive-only decals, cables and distance maps.
- Lighting today is a placeholder: a Lambert sun, hemispheric ambient and exponential fog. **GTA's lighting is future work (Phase 2 part 2):** deferred lighting with GTA's BRDF,
  normal/spec maps, the timecycle-driven sun, sky, ambient and fog (`timecycle.tsc` is already imported),
  cascaded shadows, SSAO/vertex AO, emissive and LOD lights, water, terrain layer blending, wind, and post
  effects. Oracle: screenshots from the real game at scripted cameras, times and weathers, diffed per pixel
  with a documented tolerance (GOAL.md: the renderer is the one tolerance-based system).

### 3.4 Physics and collision (to build on `collision.tsc`)

- Static world: a BVH per streamed cell over bound parts (triangles plus analytic boxes, spheres,
  capsules and cylinders), built at load. Props: bounds in archetype space, instanced by entity matrix
  (unscaled, as GTA places them).
- Queries needed first: ray casts and shape tests with GTA's include flags (`typeFlags/includeFlags` are
  imported per part), ground probes, and capsule sweeps for the player ped.
- GTA's own physics behaviour (ped capsule response, vehicle physics from `handling.meta`, ragdoll) is a set
  of ported systems (section 5), not something we design. They are recorded and verified like everything else.

### 3.5 Animation (to build)

Import `ycd` clips and ped skeletons (`yft`/`ydd` skeletons are already read by the drawable import; the
anim workstream's `gta/ycdtool` and `anim/` retargeting are the starting point). Runtime: clip sampling,
blend trees as GTA's move network uses them for the player (ported and verified from recordings), skinning
on the GPU (skinned models are already flagged in `models.flags`).

### 3.6 Traversal host (to build; the code exists in `port/`)

The MSM2 port is runtime-independent: it calls out through small interfaces (`msm2::SwingWorld` and the
`msm2host::World` used by the Phase 1 plugin: volume gather, ray, entity transform, floor and ground
queries). The engine implements the same interfaces, using the generated attach volumes
(`.tsvol`, `volumes/`) and engine collision queries (3.4) instead of GTA shape tests. The GTA to MSM2
coordinate transform stays in `gta/plugin/src/msm2host/coords.h`, and the host logic (mode switch, pad
mapping, applying the traversal output to the ped) moves from the plugin into `engine/src/traversal/`
unchanged. The port's differential tests (`tests/`) keep running against the same library build.

### 3.7 GTA systems, ported later

In GOAL.md order: player locomotion and its animation, vehicles and traffic, pedestrians and their
reactions, police/wanted, weather cycle and day-night (timecycle data already imported), ambient audio.
Each is located in `GTA5_Enhanced.exe`, ported function by function, and verified as below.

## 4. Verification

### 4.1 Import (done for downtown)

- `tse_verify <cache>`: checks every cross-reference and range in all five files (entity → archetype →
  drawable → model → geometry → material → parameter → texture, vertex and index ranges, texture data
  ranges and headers, bound → part → poly → vertex, timecycle table sizes), requires finite positions,
  transforms and unit quaternions, and prints coverage counts. Exit code = number of problems. Texture byte
  sizes are checked against their mip chains by the importer when writing and by the renderer on upload.
- `tse_collision_dump` + `engine/tools/verify_collision.py`: instantiates collision in world space through
  the runtime code and compares it with the Phase 1 extraction (`data/gta/collision/`, made by an
  independent C# path through CodeWalker, with tessellated primitives). Per record (static ybn by file name,
  prop entity by archetype and position): triangle count, box/sphere/capsule/cylinder/disc counts, and
  every triangle vertex in order.
- `import_report.json`: counts per category and every failure with its asset; each failure category is
  explained in `docs/log/engine-world.md`.

### 4.2 Renderer

`tse_render_views` renders the camera list `engine/tools/cameras.txt` (the Phase 1 collision-render cameras and
the scripted-camera GTA screenshots), and `engine/tools/side_by_side.py` puts each render next to its
reference. With GTA's lighting in place, this becomes a per-pixel diff at the same camera, time and weather,
using screenshots taken by the Phase 1 plugin, with a documented tolerance and a list of effects that are
not reproduced.

### 4.3 Ported GTA systems (differential tests against Phase 1 recordings)

The Phase 1 plugin (and a hook DLL where natives are not enough) is the GTA oracle recorder, in the same way
the MSM2 harness records MSM2:

1. **Record.** In the real game with scripted inputs, each frame: the inputs (pad, frame time), the state the
   system reads before the call (ped/vehicle state, world queries and their results), and the outputs and
   state after it. Sessions go to `data/gta/sessions/<name>/`.
2. **Replay.** A test executable (like `tests/` for the MSM2 port) feeds the recorded inputs and starting state
   to the port, answering world queries from the recording where the query itself is not what is being
   tested, and compares outputs and state every frame, bit for bit (same float operation order, no FMA, AVX
   scalar, as in the port).
3. **Done** means passing on every session in the test set. The engine then runs the same system live against
   its own world, and a side-by-side video of the same scripted session (real GTA and engine) is the
   end-to-end check.

Engine-side world queries (ground height, ray casts) are verified separately against GTA's answers recorded
in the same sessions (for example `START_SHAPE_TEST_*` results logged by the plugin), so a replay failure can
be attributed either to the system port or to the world.

### 4.4 Standalone traversal diagnostics

`tse_game` samples diagnostics after each `Game::step`. `frames.csv` retains the
position/camera/input columns and records native graph playback,
layer-0 graph handle/flags/time/phase/weight, native mover contact time and host fall
state. Grounded on a traversal frame means native contact time is positive.
`anim_dict` is `msm2_graph` when a layer0 instance has positive weight;
`anim_clip` stays blank because the standalone runtime does not use baked GTA
clips. `native_playback_class/handle/weight` identify the newest positive-weight
layer0 instance, which can be the predecessor of a new weight0 request.
`graph_class/handle/weight` describe the graph's requested Current instance.
Playback requires a native entity pose and an actual traversal step.

`pose_source` is `msm2_native_pose` only when `Game::render/present` recorded
nonzero `native_character_draws` through the native suit renderer. Each step
clears that count; `tse_game` renders before sampling the same frame's CSV.
Headless and unrendered frames use `unrendered` and count0. Native graph presence
does not prove character rendering. Voice and ragdoll answers are blank with
availability0 until those systems are integrated.

`native_pose.csv` records current and previous native entity poses by joint hash:
local scale/quaternion/translation, mask, pose flags and full entity matrices.
`frames.csv` also records native root quaternion/entity matrix and the traversal's
actual current/previous actor matrices. These use MSM2 axes, row vectors and the
feet origin; compose entity*actor before conversion to GTA axes. Actor cells are
blank when the traversal did not step, and root cells are blank before a pose is
ready. The native entity's queued pose timing is preserved.

`graph.csv` snapshots actual actor variables (hash,type,raw bits;0=int/1=float) and
tags (hash,raw value) sorted by hash. The GTA adapter's `bones.csv` output and
standalone clip player have been removed; the native entity has one pose log.
`Game::characterFrame` exposes current/previous native Pose pointers with actual
actor placement for the native Renderer; pointers are valid until the next step.
The renderer receives the matching Rig, selected SuitLook and actual frame time,
and owns the part bindings and current/prior part matrices. Suit menu confirmations
feed the installed material variants and traversal flags to Game.
Game passes the actual camera up axis (camera matrix row1 converted to GTA axes)
with eye/forward/FOV; the renderer uses that basis so native roll/pitch effects
reach the image. `frames.csv` appends `ux,uy,uz` at full float precision for
comparison. `--frames-from ROW` defaults0 and limits image generation without
truncating physics/CSV; with `--frames-every1`,PNG names preserve actual rows.
The harness owns comparisons and acceptance gates for these outputs.

### 4.5 Scripted traversal start context

`tse_game --enter-swing` and plugin `swing_enter_swing` enter through the native
Swing driver and processor with the recorded request and hero placement. Setup
precedes the shown segment; the runtime computes subsequent movement and camera.
The harness records which row and attach are seeded.

`--seed-swing-tracker HEX` (plugin `swing_seed_swing_tracker HEX`) supplies the
1920-byte native traversal tracker snapshot from the actual frame before that
entry. It accompanies a Swing start and is consumed once, after the initial
tracker update and before `SwingOnEnter`. Only the numeric momentum, setup,
exertion and flag ranges declared in `Ported::restoreSwingTracker` are restored;
the runtime retains its own references, targets and clock history. A tracker seed
does not supply future answers or imply a matching camera history. The harness
owns snapshot selection, readability checks and invocation hashes.

`--seed-swing-camera HEX` supplies the first native SwingCam pre-update image
(776 bytes). Its local springs, offsets, durations and override flags are consumed
once before `CameraEnter`; native handles, pointers, world vectors and absolute
clocks remain host-owned. Optional `--seed-follow-turn YAW PITCH` also supplies the
native Follower's angular speeds from that entry's `mod_follower` pre-update,
fields +0x11c and +0x120, in radians/s. It requires the Swing camera seed and
restores only those two scalars. Subsequent camera updates and collision probes
run against the runtime's own state and world.

## 5. Current state and open problems

- Imported (downtown, x -1100..700, y -1500..100, +60 m): 75,785 entities, 16,072 archetypes, 16,070
  drawables, 31.9 M vertices, 31,545 textures (5.75 GiB), 2,713 collision bounds (3.36 M triangles), full
  timecycle data. 292 import failures, all explained (absent or placeholder textures, 2 LOD drawables missing
  from their ydd in the game data).
- `tse_verify`: 0 problems. Collision: all 6,712 Phase 1 records matched, 0 count mismatches, 0 geometry
  mismatches over 1.88 M triangles (max 0.12 mm, float32 rounding).
- Renders: `data/engine/renders/*.png`, side by side in `data/engine/renders/side_by_side/`.

Open problems:

1. GTA's lighting, sky, shadows, water, terrain blending, emissive and LOD lights (Phase 2 part 2).
2. Interiors: MLO instances are not imported; LOD parents of MLOs stay drawn instead.
3. Streaming and full-map import (cache size scales with the imported area; downtown is 8.1 GB, about the
   size of the same data inside the game's archives, because textures stay compressed).
4. Scripted world state: IPL groups are taken from one Phase 1 recording (one save, free roam); mission
   scripts change them.
5. The pinned CodeWalker checkout has no license file; shipping the importer to players needs that settled.
