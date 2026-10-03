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

## 2026-10-03 20:32 — driving replay and native CRT memory

- ProcessControl's retained veh-traffic-1 failures (frames445/484/764, vector fourth lane)
  reproduced on shared5e9368837. Native1093210 copies16 bytes from1050b60's 12-byte local;
  its fourth lane is prior stack contents. GDB watch identified the memory-copy callee's
  saved RSI/RDI as the last writer, not a physics arithmetic difference. Installed
  vcruntime140 forwards memcpy/memmove/memset to UCRT; the replay's host-C++ shim and
  lifted byte-only helper do not preserve the same native register/stack effects.
- Added portable native_memory.h for installed Wine UCRT17160 (memcpy/memmove) and5e520
  (memset), plus independent native trampoline checking all16 GPRs,16 XMMs, complete
  caller stack and data arena. Shared74f15deea Linux/Windows PASS; crt_memory_oracle
  300000 calls/10200000 checks/0, lengths0..4096, alignments/overlaps/stack sources.
  This commit alone does not switch runtime call sites. engine-ambient owns runtime.h/
  lift.py integration; vehicle relift and native oracle import rebinding follow that.
  Logs:data/scratch/vehicle-runtime/memory. Source watch:data/scratch/vehicle-runtime/control.
- Harness driving-task-tls-1003:987 frames/7909 paired callbacks, allocator TLS+5c0,
  timer and vehicle inputs,997 compose jobs. Snapshot114 pages/0 unreadable; second
  native round requires0 missing heap/data pages. Pinned sharedac08efe98, all8 native
  callbacks replayed. AApre990 calls now completes without allocation faults but390
  recorded mismatches remain; AAsignals741/990 recorded failures remain. AAframe985,
  ADpre990, both post990 each, ADsignals989, ADframe985 match native recorded memory
  and captured returns where supported. Old ports' AAframe/ADpre stop at newly reached
  branches; other four existing ports15836 checks/0. All failures remain explicit.
- Complete fresh native traces:AAframe911 instructions,ADpre533,AApre3809/25 indirect
  targets,ADframe9 instructions. Extended frame translation with union of old/new
  traces, including1034630 reset; queued4ae65fd05. Added AApre16d7130 observed tree
  (103 functions) and replay/API entry; queuedf9fa4b482, syntaxPASS. Shared numerical
  replay pending. ADframe still skips real MoVE1634bd0: no dummy callback added.
- No new game/render/Feel claim. Harness owns next capture; entry/exit boundaries
  must be located before requesting a natural Y-entry/exit take. Generic MoVE/compose
  stays anim-blend; driving bridge stays vehicle-runtime.

- Shared e480ecfac follow-up: expanded AAframe/ADpre plus fresh AApre total4954
  calls/19816 port-native checks/0. Both frame callbacks on fresh capture1975
  calls/5925 native-recorded checks/0; old capture's997 known recorded failures
  retained, its port-native7956/0 unchanged. Fresh AApre990/3960 port-native checks0,
  native-recorded390 failures remain. Existing CRT rand input is absent from this
  spec (16d7a61 writes task+2e0); handed to harness for the next natural take, not
  seeded from output. Entry/exit native boundaries located in vehicles.md.

- Extended CRT oracle with destinations overwriting native saved RSI/RDI slots.
  Before fix30000 calls/1655 mismatches; native POP reads now observe copied bytes.
  Shared50f78e074 crt_memory_oracle300000 calls/10200000 checks0, Linux/WindowsPASS.
  Added native_memory.h to plugin snapshot manifest (queuedb4e0115be) after runtime
  integration4a9dc4354 was rejected by Windows snapshot's missing dependency.
- Input audit confirms fresh vehicle+14c0=13f2fc30 while the late memory snapshot's
  [vehicle+50]+50 is null at all sampled frames35..1000. Native dd0700/eb6ea0 loses
  the live velocity source; harness ACK next-natural v50/col100/400 +AApreCRT40.
  This identifies missing inputs, not a retroactive correction of recorded outputs.
