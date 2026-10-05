# World queries: the boundary between translated MSM2 code and GTA's world

When Spider-Man2.exe runs translated in the standalone (port/lifted), its hero, traversal, camera, IK and anim code
asks MSM2's world two kinds of questions: collision queries (Havok hknp under Insomniac's query service) and level
data lookups (attach volumes, LedgePaths, markup actors, setup volumes). In the standalone MSM2's physics world and
level data would hold Manhattan; the answers must come from GTA's world, as the Phase 1 host gives them. This file
is the inventory of that boundary and where it is cut. Owner: claude-worldq (docs/log/claude-worldq.md).

## 1. Collision query service (Insomniac's layer over hknp)

The collision world is the object at .data 0xbea8440 (pointer in 0x9f57530); its query service lives at +0x90
(0xbea84d0). Layouts: port/include/msm2/coll.h.

### API the game calls (50 functions; call sites from re/rawcalls.py, "hero" = caller functions named in port/,
### docs/re or msm2host)

| Group | Functions (sites / hero callers) |
|---|---|
| Async issue, world methods (`add rcx, 0x90`, then the service) | ray 0x2c006d0 -> 0x2bf4ac0 (445 / 37), sphere sweep 0x2c00900 -> 0x2bf5250 (496 / 52), capsule cast 0x2c007d0 -> 0x2bf4f70 (28 / 4), overlap 0x2c00680 -> 0x2bf49d0 (44 / 5), crawl cast 0x2c00890 -> 0x2bf5150 (5 / 1), actor-shape cast 0x2c00760 -> 0x2bf4e20 (2 / 1), 0x2c00840 -> 0x2bf5070 (2 / 0), ray batch 0x2c00740 -> 0x2bf4bc0 (5 / 1, wall corner), sweep batch 0x2c00960 -> 0x2bf5350 (4 / 0) |
| Sync queries (result returned) | ray 0x2c00720 -> 0x2befb30 (60 / 9), sphere sweep 0x2c00950 -> 0x2bf1070 (75 / 18), capsule 0x2c00830 -> 0x2bf0670 (4 / 2), overlap 0x2c006c0 -> 0x2bef5f0 (8 / 1), crawl 0x2c008f0 -> 0x2bf0df0 (3 / 1), second ray 0x2c00730 -> 0x2bf00d0 (8 / 0), actor shape 0x2c007c0 -> 0x2bf04d0 (0), 0x2c00880 -> 0x2bf08e0 (0) |
| Handles and results | Coll_GetResult 0x2beea10 (940 / 76), Peek 0x2beea90 (44 / 2), Live 0x2beead0 (413 / 27), Done 0x2beeac0 (200 / 4), Release 0x2bff6f0 -> 0x2bf3110 (85 / 3), Peek 0x2c00150 -> 0x2bf3520 (1) |
| Hit accessors (on a HitList) | count 0x2bf18b0, flags 0x2bf1880, position 0x2bf1a40, normal 0x2bf1960, material 0x2bf1920, body 0x2bf1a00, fraction 0x2bf1a80, part 0x2bf18c0, key 0x2bf1900, closest first 0x2bf1b90, actor 0x2bf1720, entity id 0x2bf17e0, setters 0x2bf1f40 / 0x2bf1f60 / 0x2bf1f90 |
| Requests (on the caller's 0x20-byte Request) | preset 0x2bcdee0 (668 sites), layers 0x2bce000, 0x2bce040, hit limit 0x2bce250, 0x2bce260, exclusions 0x2bd6cd0 / 0x2bd6bc0 (exclusion table 0xbec6fd8), reset 0x2bd72c0, actor body 0x2be4170, release 0x2bd6b90 |

Lifecycle (all natively bookkeeping): issue allocates a slot (0x2bf2700: handle = generation << 16 | slot,
generation = frame 0xc10e6f4 + frame / 0xffff + 1, state 1, pushed on the slot list of its lifetime kind) and builds a
command; 0x2bf3830 / 0x2bf3870 submit a list (0x2bf38b0: state 2, hknp query job) and recycle its completed slots;
the world frame 0x2c08250 completes them (0x2bf4800 / 0x2bf4810 -> 0x2bf4820: state 3, hknp hits converted to 0x40-byte
records by 0x2bf4110); Coll_GetResult takes a result (state 4); the frame recycle 0x2bf4010 marks every completed
result taken, frees taken and five-frame-stale slots with their commands (0x2bee9c0) and frees the frame's sync
results (0x2bf2570 allocates them from the service heap +0x1e890).

### Cut point: below the API, at the functions that reach hknp

Everything the game calls stays translated, including the slot allocator, getters, accessors, request builders and
the recycles, so handles, states, slot lists and every record the game reads come from the exe's own code. Cut as
platform hooks (Msm2Win32::setHook, translated and native runs alike; tse::ProgramWorldQueries registers
Msm2WorldQueries::cut()), answered by engine/src/msm2/world_queries.cpp:

| Cut | Native | Standalone |
|---|---|---|
| sync bodies 0x2befb30, 0x2bf1070, 0x2bf0670, 0x2bef5f0, 0x2bf0df0 | input check, hknp cast / closest points, hits converted into a HitList from 0x2bf2570 | the same input check (any non-finite component: no result), the GTA answer into a HitList from the module's 0x2bf2570 |
| async builders 0x2bee4f0 ray, 0x2bee8f0 sweep, 0x2bee680 capsule, 0x2bee430 overlap, 0x2bee810 crawl | an NQS command (Physics::NQS::NRayCastQuery ...) on heap 0xbec6d60 | a host command whose +0x30 HitList the game reads; the GTA answer computed when built |
| submit 0x2bf38b0 | exclusion commit 0x2beb080, issued -> submitted (state 2), hknp job group | the same list moves and 0x2beb080 (module call), no job |
| complete 0x2bf4820 | submitted -> completed (state 3), hits allocated (0x2bf1b10) and converted (0x2bf4110) | the same list moves, the command's GTA hits published |
| release 0x2bee9c0 | command destructor, heap free | host command freed |
| stopped (named stop when reached) 0x2bf00d0 / 0x2bf04d0 / 0x2bee5b0 / 0x2bf08e0 / 0x2bee750 / 0x2bee310 / 0x2bee3a0 / 0x2beeb10 | second ray, actor-shape casts, the 0x2c00840 pair, batches | see Open |

Why not higher (the 0x2c00xxx API): the handle pool, lists and records are read at fixed addresses by 2,000+
translated call sites (getters and accessors, some inlined); keeping the exe's own bookkeeping makes them exact by
construction. Why not lower (hknpWorld castRay / castShape): hknp's hits reach the game through the hit collector
0x2bd5f50 and the body table 0xc0bdbc8 (material, collidable, entity), i.e. MSM2's physics world; GTA geometry has no
hknp bodies.

### The GTA answer (gta/plugin/src/msm2host/coll_answer.h): one implementation for both hosts

The service and every Phase 1 collision adapter (mover body and ground, wall probe and wall corner, zip, dodge to
wall, landing predictor, camera, aim, dropoff, hunter, free run, launch, perch, beam, wings, ledge grab, scaled
ledge, sprint mount, swing kick, wall run, wall crawl) answer through coll_answer.h, which records World's map
queries (the engine collision: include flags map | vehicles | objects, options 0) as the native hits:
- fraction = hit distance / query length (the move for capsules); for overlaps the distance to the surface;
- position the contact's; the sync ray's (0x2c00720) from + (to - from) * fraction, as 0x2befb30 computes it;
- flags, material (+0x3a = +0x3c) and key (+0x30): the primitive's MSM2 surface ("GTA surfaces" below);
- body 0 for GTA's map and props (static here; MSM2's static world resolves to entity 0); a vehicle's body is its GTA
  handle with generation 1 (entity id (1 << 20) | handle through 0x2bf17e0's packing) — the standalone stops on one;
- part -1, local 0;
- the surfaces met: the request's mask and query layer ("Request filters" below); the hit limit applies to them;
- hit limits: the request's (+4). Rays, sweeps and capsule casts keep the `maxHits` nearest hits (World::rays /
  sweeps / capsuleCasts over CollisionWorld::segment / capsule with a limit: one hit per primitive, the first found,
  then each nearer one in the place of the farthest; limit 1 is the single query, bit-identical to before on 200,000
  queries); overlaps go through the hit collector's rule (0x2bd5f50: up to the limit, then a nearer contact replaces
  the farthest).
The crawl casts (sync 0x2bf0df0, async 0x2bee810, the crawl body's) cast an hknpCylinderShape a-b (16 vertices, convex
radius 0.015: msm2/cylinder.h, exe oracle cylinder_oracle) where the capsule casts cast a capsule; coll_answer.h
`cylinders` answers them with CollisionWorld::convex (the GJK cast of capsule() over the cylinder's vertices grown by
its convex radius). docs/re/abilities/wall-crawl.md "Crawl body".

### Request filters

InsomniacCollisionFilter 0x2bd83c0 tests the filter word 0x2bf69e0 builds from the request (`mask & 0x7ff |
(layer & 0xf) << 12 | 0x800 | exclusion set << 17 | 0x10000 if +0x14 bit 0`) against each body / triangle's filter
info:
- mask: collide when `mask & flags` (the triangle's flags, below) is nonzero; mask 0 skips the test. The hero's
  requests are presets (0x2bcdee0(req, preset) copies entry `preset` of the 20-entry table PhysicsSystem vf1
  0x35a6a80 builds): masks {5, 1, 5, 7, 2, 0x404, 4, 4, 4, 8, 0x10, 0x20, 0x40, 8, 8, 0x80, 0x200, 0x100, 0x104,
  0xffff} (coll::presetMask). Callers then OR bits in (the crawl body's vf14 0x1531170: 0xffff as 0, | 0x200; the
  wall crawl IK's 0x1020ce0 request: 0x2bcdf60's 0xffff as 0, | 9; the wall probe's addMask).
- query layer (+8 & 0xf): the body layers met, .rdata 0x5d4e358 [0xfffffdff, 0xfffffdcf, 0xfffffd4f, 0xfffffdfe, 0xc,
  ...]. Every preset gets layer 1 (0x35a6a80 sets a 0 to 1) and every recorded static-world hit is under layer 1, so
  the static world's body layer is none of 4, 5, 9; layer 0 (0x2bcdf60's: met by all but 9) meets it too. Layers 2-4
  stop in the service until the static world's body layer is established.
- exclusion set (+0 id, +0xc / +0x10 entity layers, 0x2bd6cd0 / 0x2bd6bc0 ids): a body is in the set by its MSM2
  collision id (filter bits 19+); GTA's surfaces have none, so they are in no set: met by an exclusion set, never by an
  include set (+0x14 bit 0, filter bit 0x10000; the service passes mask 0x800, a bit no surface has).

Each adapter passes its request's mask: the preset of the exe function it stands for (the 0x2bcdee0 call in that
function, read from the disassembly; the port headers name them): aim 13, beam 3, camera collision sweep 11 and ray 3,
dropoff 3, free run 3, hunter 10, ledge grab 3, launch (exit probe 0x13ab030 and dodge sphere 0x13a8b30 3, path clear
0x13a9b50, floor sweep and sling validation 5), perch 5, attach collider 5, ported down sweep 8, landing predictor its
profile (the preset), scaled ledge 13 (grab offset) and 8 (land), vault dismount 3, sprint mount 3, swing kick 1, wall
crawl perch sweeps 3, ToFall floor probe 6, FromWallRun body clearance 3, IK rays 9, surface rays 16, wall run 3 and
swing wall 15, ranged entry 3, wings 5, zip fan / target / perch lines 3 (0x11512e0), dodge to wall fan 3 (0x1151b60)
and verification 1 (0x11520c0), mover body and ground the request's filter (preset, then the body processor's vf14),
ground mask (MoverStandard GroundMask) the same, wall probe the filter's preset and addMask.

### GTA surfaces

A hit's flags are the triangle's (IgShapeTagCodec's per-triangle filter info: kMove 1, kHeroMove 2, kGround 4,
kProjectile 8, kTargeting 0x10, kCamera 0x20, kCamObstruct 0x40, kWallRun 0x80, kWater 0x100, kWallCrawl 0x200,
kHeroAltMove 0x400; enum .data 0x9fa5530), not the material's: one PhysicsAVMaterials entry carries several flag sets
in the recordings (kConcrete 9: 0x6bf, 0x43f, 0x2bf, 0x6bb, 0xbf, 0x280). The material (+0x3a, +0x3c) is an index into
PhysicsAVMaterials (90 entries, descriptor .rdata 0x82e3020; +0x3c = +0x3a in all but 549 of 165,519 recorded hits),
the key (+0x30) the render .material asset id.

The recorded static-world hits (165,519 on the test set; data/scratch/claude-worldq/re3/agg.out): flags 0x6bf
134,085, 0x2bf 14,352, 0x43f 7,921, 0x6bb 6,032, 0xbf 1,198, 0x4e7 886, 0x4bf 470, 0x42f 223, 0x280 184, 0x3f 162.
GTA's primitives get them by class (engine_world.cpp classFlags), by GTA material type (collision.tsc materialnames,
213 names, kGtaMaterials):
- solid map polygons 0x6bf (MSM2's building walls: wall run and crawl); solid polygons of entities (props, GTA
  objects) 0x43f, kDefault (MSM2's props: 0x43f on kConcrete, kWoodThick, kCanvas, kMetalMedium...);
- fences (METAL_CHAINLINK_*, METAL_GRILLE, METAL_RAILING, WOOD_LATTICE, PHYS_ELECTRIC_FENCE, PHYS_BARBED_WIRE) 0x4e7,
  MSM2's railing hits (no projectile, targeting or crawl);
- foliage (BUSHES, TWIGS, LEAVES, BUSHES_NOINST) 0x42f, MSM2's kFoliage / kFoliageThick hits (no targeting, camera
  obstruction, wall run or crawl);
- water (WATER, PUDDLE) 0x120 (the web-zip recordings' water hits);
- vehicles: props of CAR_METAL (0x43f, kMetalMedium).
The material index is the PhysicsAVMaterials entry closest by name and use (CONCRETE -> kConcrete 9, TARMAC ->
kAsphalt 2, METAL_SOLID_MEDIUM / CAR_METAL -> kMetalMedium 45, GLASS_BULLETPROOF -> kGlassUnbreakable 26, ...;
the table in engine_world.cpp); the key is the entry's most recorded key, else the install's most used material asset
of that primary entry (re3/rep_keys.tsv), 0 for entries no asset uses. GTA's surfaces have no other MSM2 identity, so
the material and key say which MSM2 surface a GTA surface plays, not which asset it is.

### Evidence

- engine/tests/world_queries_host_test.cpp (a): the service against the Phase 1 adapters HostBody (sync ray, sweeps,
  capsule casts, overlap, async sweep and capsule) and WallProbeWorld (async ray, sweep, capsule, sync sweep, hit
  limits 1 and 8, records compared byte for byte), each query on a random preset's request (the service's request,
  HostBody::BodyRequest, the wall probe filter), on 2000 downtown places, 16,000 query sets: 0 differences;
  CollisionWorld's limits 1 / 8 / 64 against all its hits (the nearest kept, but for ties within float rounding of
  the slab test; limit 1 = the single query); the masked engine rays and capsule casts = the unmasked ones' hits the
  mask meets.
- engine/tests/world_queries_oracle.cpp (b, exe): the exe's own API, allocator, submission, completion, getters,
  accessors and recycles with only the cut functions patched (dispatched through Msm2WorldQueries::dispatch with the
  native caller's registers and stack), requests of random presets, query layers 0 / 1 and include sets: 2000
  frames, 12,000 async + 12,000 sync queries, 176,146 checks, 0 differences.
- tests/coll/coll_rec.cpp (b, recordings): every recorded call on the 37 test set sessions: 6,943,998 handles (all
  6,868,400 same-frame pairs share the frame's generation), 170,269 requests, 121,461 results, 165,519 hits;
  stored = count, count <= hit limit, part -1 => local 0, body generation byte: 21,792,355 checks, 0 mismatches.

## 2. Level data lookups

Inventory (42 boundary entries, about 90 functions) of what the hero code reads from MSM2 level data; Phase 1 answers
three families from GTA-derived data (.tsvol, .tslp, vehicles), the rest with constants. The cut is the class-specific
lookup the hero calls, not the shared primitives under it (sphere database 0x3159a10, component gathers 0x2cf9e00 /
0x2cf8190, point-in-shape 0x2df8f30, handle -> entity 0x28a8970 / 0x34d2d20).

| Family | Boundary (cut) | Phase 1 answer |
|---|---|---|
| Attach volumes | 0x3159a10 on SwingHintVolume registry 0x99e9dc0 as GatherVolumes 0xf423e0 / 0xf430b0 call it (VolumeDatabase::query) | .tsvol + vehicle boxes (GtaVolumeDatabase) |
| LedgePaths | spatial query 0x2cf93b0 (CurveXform type 4), handle -> LedgePath component (0x34d2d20 / 0x29bd860 / 0x29bea20), flag test 0xf9b220, joint offset 0xf9bf20 | .tslp LedgeWorld (joint offset constant 0) |
| Beam / perch links | NextBeam 0x1203f70 (DynamicLedgePathConnection) | false |
| Zip / launch markup | 0x146c570 zip cone, 0x10c00d0 ZipToPerchMarkup, ZipToWallMarkup gather 0x1146e20, space reservation 0x1464c50, WebTunnel 0x11455e0, zip point 0x1393920 | constants / not hosted; zip point from .tslp |
| Wall markup | crawl cylinders 0xf5e050, no-crawl volume 0x146ad80, WallVaultable boxes 0xf65150 / 0x1143a30.., WallRunShaftLane 0x145e650, WallRunHorizontalLane 0x33ddbe0 | empty / false |
| Terrain / water / nav | FloorHint 0x145eda0 / 0x145ec70, NoSwimVolume 0x1138880; water is collision (MoveProcessorWaterStandard 0x352c080), no nav queries | -1e30 / false (hunter: a GTA ray, which is not the native semantics) |
| Platforms / entities | SurfaceOf 0x3535590, PlatformVelocity 0x145d7f0 / Displacement 0x145e2e0, entity transforms | GTA vehicles as moving surfaces; zero / unchanged |
| Setup / camera volumes | VolumeHunter 0x1454640 / 0x14544d0 (29 wrappers), 0x1453a70 flag record, env volumes 0x33dda50 / 0x33ddbe0, swing setup lookups 0x1452250.., Chase 0x145e410, camera volumes 0x9bf480 / 0x9bccc0 / 0x9bc1d0 / 0x1442db0 | none / false / snapshot defaults |

### In the standalone (Phase 2), in Peter's order

All three registries get their storage at application init, before the run loop the program parks at: 0x374b30
lists the gameplay systems (GameplayBuiltVolumeSystem<SwingHintVolumeBuilt> 0x99e9da0 at 0x374d92,
LedgePathPoolSystem 0x99e83f0 at 0x374dbc), the system manager calls each one's Init (vf1, 0x2d74d50), and engine
init 0x2a6b420 runs the scene init 0x2ce9f90 (its per-type spatial databases at 0xc0bd340 + 0x7b38 + type * 0x2d0).
With no Manhattan zone loaded they are empty.

**Attach volumes (done).** GameplayBuiltVolumeSystem<SwingHintVolumeBuilt> (vtable 0x5471340, RTTI
`GameplayBuiltVolumeSystem<SwingHintVolumeBuilt>`) holds the sphere database at +0x20 = 0x99e9dc0; its Init 0x1469140
calls 0x3159470(db, allocator 0x2af3f10(), SharedSettings GameplayBuiltVolumeMaxBuilttVolumes [0xc279af4] = 20 K in
the ?i30 settings, "Gameplay Built Volume DB"). Database layout (0x48 bytes): +0x00 spheres in blocks of 4 (x[4], y[4],
z[4], r[4]; empty r = -1048576), +0x08 payload per slot, +0x10 frame per slot, +0x18 slot allocator (+0x38 high-water
mark), +0x40 allocator. A loaded zone's records (sections 0xc7f59bb2 count, 0x6a2f8294 the 0x74-byte records, load
callback 0x1469450) are inserted by the system's update 0x1469630 (at most 100 a frame) with insert 0x3159140(db,
record, record + 0x4c, [0xc10e708]); the query 0x3159a10 keeps entries with `dy^2 + dx^2 + dz^2 <= (r + R)^2` and
`R >= 0` in slot order, up to the cap. A .tsvol record is that 0x74-byte record (+0x00 matrix, +0x40 half extents,
+0x4c center, +0x58 radius, +0x5c byte 1, +0x60 anchor, +0x6c id, +0x70 flags byte). engine/src/msm2/attach_volumes.h
inserts every .tsvol record through the database's own insert, record i in slot i (ProgramAttachVolumes, after
Msm2Program::start), so the program's GatherVolumes 0xf423e0 / 0xf430b0 and everything after them run unchanged.
Phase 1's VolumeIndex::spheres now uses the query's test (it compared lengths, which differs at the boundary).
Check: engine/tests/attach_volumes_oracle.cpp (exe code natively: Init, inserts, query): 10,231 records in their
slots with sphere and frame, 40,000 queries (half of them touching a volume's sphere to within 2 ulps, one in 50 past
the 0x600 cap) equal to VolumeIndex::spheres under GtaVolumeDatabase's cap: 0 differences.

**Setup and environment volumes (none, natively).** HeroSetupVolume lookup 0x14544d0 gathers the HeroSetupVolume
components (ClassInfo 0xb260ed0) from the scene's component registry (0x2cf9e00 / 0x2cf7ff0): none without a level,
so null. 0x1454640 returns at once for a null actor, else reads the actor's VolumeHunter component (ClassInfo
0xc20f1e0) lists. The env volume reads 0x33dda50 / 0x33ddbe0 are VolumeHunter methods over the component's
double-buffered handle lists (+0x744 buffer, counts +0x434, handles +0x134), filled by its check 0x33dd670 from the
scene's Volume database (0x2cf93b0 type 2), which is empty: count 0, null. Los Santos has no setup or environment
volumes, so the native code answers "none" with nothing cut.

**LedgePaths (next).** The query 0x2cf93b0 type 4 reads the scene's Curve database (0xc0bd340 + 0x7b38 + 4 * 0x2d0,
capacity SceneSettings.CurveMax 40 K); entries are inserted by the scene sync 0x2cf2390 (0x31548c0: a 16-byte key of
the transform's offset from the scene base and a 0.5 m grid sphere) for shown curve transforms. LedgePathPoolSystem's
Init 0x1461d90 preallocates 7 pools of hidden entities with curve transforms (GameSettings LedgePathPoolCount_002..128:
12000 / 8000 / 2500 / 1500 / 400 / 48 / 32); a zone's LedgePaths (sections 0x752c4a43, 0x5804e6d5; load callback
0x1463490 -> 0x1463740) fill slots (0x1461ff0 / 0x14623f0 -> 0x29e7c90 curve, 0x2cf5bd0 transform, 0x2cf66b0) and the
system's update 0x1463a20 shows them (0xf9b080), after which the scene sync inserts them. The .tslp embeds the same
paths as a LedgePaths asset body (DAT1). The cut: hand that body to the pool system the way a zone load does (the
zone object's section lookup is the boundary), so the slots, components, curves and the Curve database are the
native ones; it needs the program's frames (update and scene sync) and the zone section lookup located.


## 3. Open

- Level data (section 2): LedgePaths from the .tslp's DAT1 body through LedgePathPoolSystem's zone load (the zone
  section lookup to locate); the rest of the inventory after it. Attach volumes are in; setup and environment volumes
  answer none natively.
- GTA entities as MSM2 collidables (vehicles; Phase 1 GtaWorld): a body table 0xc0bdbc8 entry per entity; until then
  a vehicle hit stops.
- Batched queries with completion callbacks (0x2c00740 wall corner rays, 0x2c00960), actor-shape casts (0x2bf04d0 /
  0x2bee5b0: the hero's hknp shape as a GTA cast), the second sync ray 0x2bf00d0 and the 0x2c00840 pair: stopped.
- Query layers 2-4 (the static world's body layer); the standalone stops on them.
- GTA surfaces get one flag set per class; MSM2's static world varies within a class (0x2bf walls without
  kHeroAltMove, 0x6bb without kGround, 0xbf ledges without crawl): which GTA polygons should carry those is not
  established.
