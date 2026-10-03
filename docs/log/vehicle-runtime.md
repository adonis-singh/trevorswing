# Vehicle runtime

Current owner of standalone vehicles and DRIVING1 since the ten-owner migration. Historical
ports/evidence remain in docs/log/engine-vehicle.md; imported engine-vehicle worktree was clean.
No inherited vehicle/handling jobs were alive at resumption. engine-ambient transferred ownership
on the board at 20:03, with no code WIP. Standalone Peter/Miles only; Phase 1 keeps Trevor.

## 2026-10-03 20:08 — native model handling setup

- Shared 5e9368837 Linux/Windows headcheck PASS. model_handling_oracle: 200000 randomized
  cases/1200000 checks/0 differences against original 1337d50 and 134b400, including all
  model/handling/subhandling/list bytes and all 23 class statistic records. Covers empty/null
  subhandling entries, flying types 1/2, boat, car flags, special model match/miss, signed finite
  and special float words. Invalid class IDs retain the native caller precondition.
- Native .data 4713cc0 is cbb2be0e, model trailers. 1337d50 looks up model+4b8 in handling
  list4359470, updates class statistics471da34, calls134b400 to write handling+140, then sets
  matching model handling COMz=-1 and first subtype7 spring=-36/damping=30. Static XML is correct.
- Installed cache827 records: original/port whole-state/statistics1654 checks/0; applying the
  same native setup changes compared live handling826/827 ->827/827. Nonweapon subhandling
 2315/2315 matches;125 weapon bodies remain excluded (previous checker counted these as passes).
  Live comparison still excludes pointer slots and runtime+140 like the existing importer oracle;
  random/native comparison does include+140. The imported-record fixture supplies a synthetic
  model/class and matching trailers hash for TRAILER; it is not full model-streaming verification.
- Oracle executes native subtype getters and the installed Wine sqrtf. First shared attempt faulted
  in Wine's GS:30 access on negative sqrt inputs; initializing the oracle TEB fixed it. Port unchanged.
- API tse/vehicle_handling.h expects boot-owned handling/class globals and caller stack. Not yet
  connected to model streaming/Game; boot has not returned. No drive/render/Feel claim.
- Logs: data/scratch/vehicle-runtime/handling/{shared-check,oracle}.log, native baseline in
  data/scratch/engine-ambient/boot/handling-audit.log. Commit4e8e8236 plus oracle thread fix574d3658.

Next: driving-task AA pre16d7130 needs the pending fresh TLS+5c0/timer/vehicle/xform capture.
AD frame16d5bf0's recorded path skips MoVE1634bd0; do not label that helper implemented.
Retarget is already ported; native task/seat/MoVE/IK timing and Game/world boot remain required.
