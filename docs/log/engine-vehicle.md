# engine-vehicle log

## Handoff

Claim: PENDING Phase 2 row 4, vehicle half (GTA vehicle physics from handling.meta, vehicle import and draw, entering
and driving in tse_game). RE notes: docs/re-gta/vehicles.md.

Done:
- e623277 `tsimport --vehicles <gta> <out>` -> vehicles.tsc (engine/importer/Vehicles.cs). 826/827 CHandlingData and
  2,439/2,440 sub-handling objects byte-exact vs the live game (engine/tools/vehicle/handling_check.py against
  data/engine/vehicles/live_handling.bin). Not done: weapon handling bodies; TRAILER's runtime changes.
- 9942b2a tools: vehtool (RPF extract), parmembers.py, dispindex.py, session.py (GTA session as owner engine-vehicle),
  watch_drive.py (reset car, press RT, write watchpoint), live_handling.py.

- 53ccafd integrator job 0xf27cf0 tree (30 functions) lifted into engine/src/vehicle/f27cf0.inc
  (engine/tools/vehicle/lift_integrator.sh; needs the lift.py additions movsd, cmpneqss, pslld, pmovsxdq, movmskpd,
  unpckhpd, lock prefix, --stack, --gs, which are in engine-world's working copy of lift.py), library tse_vehicle
  (tse::veh::integrateJob). Test tse_vehicle_replay: subHandlingType vs vtable getters 20/20; crt sqrtf/acosf/atan2f
  (port/math/wine) vs Wine ucrtbase 0 mismatches; the integrator replay waits for a vehicle.spec recording. Open:
  archetypeSlot70 (phArchetype vtable +0x70 at 0xf239b5, tyre wear path) traps until the recording shows its vtable.
- 19be1a1 tse_dump_replay (engine/tests/dump_replay.cpp): any recorded call on the mapped dump; logs unrecorded heap
  pages, .data pages touched, executed instructions, indirect-call targets. engine/tools/vehicle/trace_data.py.
- 1d28337 vehicle models: engine/importer/VehicleModels.cs -> vehmodels.tsc (body + physics-child parts, wheels as
  CodeWalker), main import pass reads engine/tools/vehicle/models.txt, dev mode `tsimport --vehmodels`.
  86d6b04 runtime tse::veh::VehicleModels::pose -> SkinnedMesh, tse_vehicle_view. Render:
  data/engine/vehicles/renders/sultan_rest.png (own full import data/engine/vehicles/cache_full; paint colour not
  applied). Commit lesson: shared files (renderer.cpp, CMakeLists, Program.cs) change under you between diff and
  commit; d610cc2/b0438f1 swept others' hunks and were fixed by b518995/f71446d. Stage only your hunk.

- Integrator verified on veh-drive-1 (drive1.pad, 1199 calls): tse_vehicle_replay port vs original 8393 checks 0
  mismatches, original vs recording 8393/0, original vs original (0x00/0xff stack fills) 8393/0 (bd4d9d7). Words
  only another thread wrote during the call (wheel +0x160/+0x164 suspension history, veh +0x2d4, collider
  +0x80..0x12c/+0x1e0..0x1f8) are counted, not compared. The port bug was lift.py's 16-byte copy of lea'd .rdata
  tables (rsqrt table 0x2489dd0); efcf1b7 copies a 4 KB window. Debugging tool: lift_integrator.sh --probe <func>
  plus TSE_PROBE_CALL=<call> tse_vehicle_replay (port's register file before every instruction vs the original
  single-stepped; first diverging instruction).
- ec44abe recorder `graph <label> <expr> <size> <depth> <max_pages>` (pages reachable from an object);
  vehicle.spec: veh_integrate model info, veh_physics graph from the vehicle (depth 3, 400 pages, 1 call/frame).

- tse_vehphys_replay (engine/tests/vehicle_physics_replay.cpp): recorded calls of any vehicle hook on the mapped
  dump with the call's own pre dumps over a fetched snapshot (engine/tools/vehicle/fetch_snapshot.py, run by
  waiter.sh in the recording's game process). Original vs recording, --port translation vs original (all memory,
  submitted integrator jobs, rand seed, thread-locals), --trace (executed RVAs + indirect call/jump targets),
  --touched (pages read from the snapshot: stale, they are later than the call), --skip/--calls, --concurrent.
- Translated with lift.py --executed (engine/tools/vehicle/lift_probe.sh, lift_physics.sh), 0 mismatches vs the
  original: probes 0xddd050/0xddd700 (90fe24b, veh-drive-5 4,836/4,715 calls); ProcessPhysics 0xdb8a00 (8c322da,
  a593939; veh-drive-6 321 calls, veh-drive-7 294); wheel contact 0xea58a0 (adc2c5f, 5a374eb; veh-drive-6 4,345,
  veh-drive-7 4,041). Bindings: bsearch = unsigned u32 hash compare 0xae8f00, rand = crt.h gRandSeed, job enqueue
  0x141f70 = enqueueJob, external module query 0x701cb0 = 0.
- Stale inputs: veh-drive-6 ProcessPhysics vs recording had 143 mismatches; the force at veh+0xb80 was 0 because
  the player's CControl pages came from the snapshot (pad released). vehicle.spec now dumps per call the .data
  pages --touched reported plus heap objects found by engine/tools/vehicle/page_paths.py, which keeps only pointer
  paths that hold in several recordings (single-session BFS paths were coincidences). veh-drive-7: 7 mismatches,
  17 calls faulting on the driver's list at [[ped+0x10a0]+0xbb8] (nodes now dumped, 5951b7e).
- A second `load` of the same spec in one game process is fatal (no unload), so per-session two-pass recording
  does not work; heap dump paths must be session-independent.

Next:
- veh-drive-8 (queued with 5951b7e's spec): --touched, page_paths.py over veh-drive-6/7/8, more per-call dumps until
  ProcessPhysics and the contact are 0 vs the recording; the remaining no-path readers are 0xdd6879 (driver
  [ped+0x1898], dumped now), 0x1c44f6b (quaternion argument), 0x329e5, 0xf47d40, 0x1034cd1, 0x1e35780. The
  veh_contact bound pages came from the snapshot too (bnd0/bnd1 dumps added); its pages at ([rsi+0x4c]<<32 |
  [rsi+0x5c])+0x28 need an expression the spec does not have.
- Real TLS: the replay's thread-locals are 0x7f-filled (thread statics read as initialised); GTA's physics thread
  values at +0x590/+0x638 pick paths. A recorder expression for gs:[0x58] would let the spec dump them.
- Engine side: a GTA-layout vehicle image (CVehicle, wheels, collider, handling from vehicles.tsc) to run
  processPhysics -> integrateJob per slice, probes fed from tse::CollisionWorld, then enter/drive in tse_game and
  the control interface for engine-traffic (+0x9dc steer, +0x9e4 throttle, +0x9e8 brake, +0x9ec handbrake).

Driving a car in a GTA session: load gta-re/hook/specs/frame.spec (recorder `live` needs frame ticks), spawn with
plugin `spawn_vehicle sultan x y z h`, seat with `native SET_PED_INTO_VEHICLE v i:<ped> i:<veh> i:-1`, `pad off` in
the plugin, wiggle the stick with recorder `live` so the game leaves KBM mode, RT = `live 0 0 255 0 0 0 0`.
Recorder commands must be sent split into words (session.re) or path arguments are not converted and the recorder
exits the game.
