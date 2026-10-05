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
| sync bodies 0x2befb30, 0x2bf1070, 0x2bf0670, 0x2bef5f0 | input check, hknp cast / closest points, hits converted into a HitList from 0x2bf2570 | the same input check (any non-finite component: no result), the GTA answer into a HitList from the module's 0x2bf2570 |
| async builders 0x2bee4f0 ray, 0x2bee8f0 sweep, 0x2bee680 capsule, 0x2bee430 overlap | an NQS command (Physics::NQS::NRayCastQuery ...) on heap 0xbec6d60 | a host command whose +0x30 HitList the game reads; the GTA answer computed when built |
| submit 0x2bf38b0 | exclusion commit 0x2beb080, issued -> submitted (state 2), hknp job group | the same list moves and 0x2beb080 (module call), no job |
| complete 0x2bf4820 | submitted -> completed (state 3), hits allocated (0x2bf1b10) and converted (0x2bf4110) | the same list moves, the command's GTA hits published |
| release 0x2bee9c0 | command destructor, heap free | host command freed |
| stopped (named stop when reached) 0x2bf00d0 / 0x2bf04d0 / 0x2bee5b0 / 0x2bf08e0 / 0x2bee750 / 0x2bf0df0 / 0x2bee810 / 0x2bee310 / 0x2bee3a0 / 0x2beeb10 | second ray, actor-shape casts, the 0x2c00840 pair, crawl casts, batches | see Open |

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
- flags 0x6bf map, 0x43f vehicle, 0x120 water;
- body 0 for GTA's map and props (static here; MSM2's static world resolves to entity 0); a vehicle's body is its GTA
  handle with generation 1 (entity id (1 << 20) | handle through 0x2bf17e0's packing) — the standalone stops on one;
- part -1, local 0, key 0, material 0;
- hit limits: the request's (+4). Rays, sweeps and capsule casts keep the `maxHits` nearest hits (World::rays /
  sweeps / capsuleCasts over CollisionWorld::segment / capsule with a limit: one hit per primitive, the first found,
  then each nearer one in the place of the farthest; limit 1 is the single query, bit-identical to before on 200,000
  queries); overlaps go through the hit collector's rule (0x2bd5f50: up to the limit, then a nearer contact replaces
  the farthest).
The crawl body's welding (HostBody::crawlWelded: contacts on the crawled face's plane do not count, claude-clip) is
applied per contact before the request's collector, so the crawl body's 0x40 limit keeps the nearest unwelded
contacts.

### Evidence

- engine/tests/world_queries_host_test.cpp (a): the service against the Phase 1 adapters HostBody (sync ray, sweeps,
  capsule casts, overlap, async sweep and capsule) and WallProbeWorld (async ray, sweep, capsule, sync sweep, hit
  limits 1 and 8, records compared byte for byte) on 2000 downtown places, 15,992 query sets: 0 differences; and
  CollisionWorld's limits 1 / 8 / 64 against all its hits (the nearest kept; limit 1 = the single query).
- engine/tests/world_queries_oracle.cpp (b, exe): the exe's own API, allocator, submission, completion, getters,
  accessors and recycles with only the cut functions patched (dispatched through Msm2WorldQueries::dispatch with the
  native caller's registers and stack): 2000 frames, 12,000 async + 12,000 sync queries, 179,908 checks, 0 differences.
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

Not implemented in the standalone yet (section 3).

## 3. Open

- Level data (section 2): none cut yet. First, by Peter's walk / jump / swing path: attach volumes (0x3159a10 for
  registry 0x99e9dc0 from .tsvol), LedgePaths (0x2cf93b0 and the LedgePath component lookups from .tslp), setup
  volumes (VolumeHunter 0x1454640 / 0x14544d0 and env volumes 0x33dda50 / 0x33ddbe0 answering "none", which is what
  LS has).
- GTA entities as MSM2 collidables (vehicles; Phase 1 GtaWorld): a body table 0xc0bdbc8 entry per entity; until then
  a vehicle hit stops.
- Crawl casts and requests with the crawl filter 0x200 from the crawl body: Phase 1 welds contacts on the crawled
  face from the mover state (HostBody::crawlWelded, claude-clip), which the query arguments do not carry; stopped.
- Batched queries with completion callbacks (0x2c00740 wall corner rays, 0x2c00960), actor-shape casts (0x2bf04d0 /
  0x2bee5b0: the hero's hknp shape as a GTA cast), the second sync ray 0x2bf00d0 and the 0x2c00840 pair: stopped.
- Request layers and exclusions are not mapped (Phase 1's single probe answers every request); a request for
  characters or triggers only would get GTA map hits.
- MSM2 materials on GTA surfaces (flags, material, key): constant per Phase 1; native flags vary by surface (0x6bf,
  0x2bf, 0x43f, 0x6bb, 0x4e7 recorded on walls).
