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

Next:
- GTA session (queue after engine-traffic): engine/tools/vehicle/record_drive.py with vehicle.spec (veh_integrate,
  veh_physics); then tse_vehicle_replay (original and port vs recording) and tse_dump_replay on veh_physics to list
  missing pages/.data and executed code of 0xdb8a00.
- Lift 0xdb8a00 along its executed paths; suspension probes 0xddcb90/0xddd700 fed from tse::CollisionWorld;
  collider integration 0x10768f0/0x1077ec0; enter/exit and driving in tse_game.

Driving a car in a GTA session: load gta-re/hook/specs/frame.spec (recorder `live` needs frame ticks), spawn with
plugin `spawn_vehicle sultan x y z h`, seat with `native SET_PED_INTO_VEHICLE v i:<ped> i:<veh> i:-1`, `pad off` in
the plugin, wiggle the stick with recorder `live` so the game leaves KBM mode, RT = `live 0 0 255 0 0 0 0`.
Recorder commands must be sent split into words (session.re) or path arguments are not converted and the recorder
exits the game.
