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

Next:
- Port the wheel/body integrator 0xf27cf0 -> 0xf27f40 -> 0xf28ae0 and callees with in-process oracles (pe::map the
  dump, call the originals on byte-compatible buffers), using engine-world's engine/tools/lift.py for long functions.
- Then pre-sim 0xdb8a00/0xdd8b90, suspension probes 0xddcb90/0xddd700, collider integration 0x10768f0/0x1077ec0,
  a recorder spec for scripted drives, yft import and draw, enter/exit and driving in tse_game.

Driving a car in a GTA session: load gta-re/hook/specs/frame.spec (recorder `live` needs frame ticks), spawn with
plugin `spawn_vehicle sultan x y z h`, seat with `native SET_PED_INTO_VEHICLE v i:<ped> i:<veh> i:-1`, `pad off` in
the plugin, wiggle the stick with recorder `live` so the game leaves KBM mode, RT = `live 0 0 255 0 0 0 0`.
Recorder commands must be sent split into words (session.re) or path arguments are not converted and the recorder
exits the game.
