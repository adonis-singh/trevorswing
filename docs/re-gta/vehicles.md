# GTA V vehicles: handling data and physics (GTA5_Enhanced 1.0.1158.13)

RVAs from the preferred base 0x140000000. Session tools: engine/tools/vehicle/ (session.py, watch_drive.py,
live_handling.py). Decompiles: gta-re/decomp.sh <rva> -> data/gta-re/decomp/<rva>.c.

## Handling data

- Handling list: atArray of CHandlingData* at img+0x4359470, u16 count at +0x4359478 (827 entries in the live game).
  Read by 0xe1fd50 (handling by index; model info +0x4b8 holds the index). Native GET_VEHICLE_MODEL_MAX_TRACTION
  0x2266570 leads there.
- AI handling list: img+0x43dfe90 (4 entries), matched by hash against CHandlingData +0x13c, fallback hash 0xBE32B83A.
- Parser member tables (name hash, offset, type) decoded by engine/tools/vehicle/parmembers.py into
  data/engine/vehicles/parmembers.tsv; engine/importer/HandlingMembers.cs is generated from it.
- Post-load CHandlingData 0xe1eb40: bias pairs (x+x, (1-x)+(1-x)) at +0x48 (drive, with <0.1 -> (0,1), >0.9 -> (1,0)),
  +0x74 brake, +0xb0 traction, +0xd4 suspension, +0xe0 anti-roll; flag strings at +0x130/+0x134/+0x138 parsed as hex
  into +0x124/+0x128/+0x12c; +0x44 = 100/+0x40; +0x98 deg->rad, +0x9c = 1/+0x98; +0xa4 = 1/+0xa0;
  +0x8c = 1/+0x88 (1e8 if +0x88 <= 0); +0x94 = 1/(+0x88 - +0x90) (1e8 unless +0x90 < +0x88); +0xc0/+0xc4 x0.1;
  +0x10 x0.0001; +0x68 x0.2777778 (km/h -> m/s), +0x64 = +0x68 x1.2; gears (+0x50) clamped to 10; +0x80 deg->rad,
  +0x84 = 1/+0x80.
- Sub-handling vtable slot 2 = type (car 8, weapon 9, trailer 7, boat 3, special flight 10, flying = field +0xc8,
  base -1; bike/submarine/seaplane go through obfuscated jumps). Slot 3 = post-load: car 0xe1ea60 (+0x38 flag string
  -> +0x3c), bike 0xe1e9f0 (+0x18/+0x1c/+0x34/+0x38/+0x50 deg->rad, +0x20 = 1/+0x18), flying 0xe1ea40 (+0x80..+0x8c
  deg->rad), special flight 0xe1eaa0 (+0xb4 -> +0xb8).
- Model stream-in setup 0x1337d50 reads handling index model+0x4b8 and class (model+0x548 &31).
  It updates 23 class-statistic records (20 bytes each) at .data0x471da34, count0x471dc00.
  Derived speed 0x134b400 writes CHandlingData+0x140, using drag/drive force and subtype1 flight
  constants, clamped by model kind+0x340 and handling limits. +0x148's pointer writer remains unlocated.
- 0x1337f16 compares model+0x18 against .data0x4713cc0 (cbb2be0e, model trailers). On match,
  handling COMz+0x28 becomes -1; if subtype7 exists, spring+0x14 becomes -36 and damping+0x18
  becomes30. These are runtime model writes, not handling.meta conversions.
- Import: engine/importer/Vehicles.cs, check engine/tools/vehicle/handling_check.py: 826/827 CHandlingData and
  2,439/2,440 sub-handling objects byte-exact against the live game before model setup (including125
  skipped weapon bodies counted as passes by that checker). Runtime setup shared5e9368837:
 827/827 handling and2315/2315 compared nonweapon subhandling records exact. Pointer slots/runtime+140
  remain excluded from this live fixture; native model-setup oracle includes+140 and all other writes,
 200000 cases/1.2M checks/0. See docs/log/vehicle-runtime.md for fixture limitations and boot dependency.

## CVehicle / CWheel offsets used so far

- CVehicle: +0x960 CHandlingData*, +0xc30 CWheel*[], +0xc38 wheel count, +0xc3c wheel index per wheel id (ids 11..20),
  +0x880 gear (short), +0x88c gear ratios, +0x982 bit 7 handbrake, +0x9ec/+0x9f0 handbrake timer, +0xc28 vehicle type,
  +0xc9c. Entity +0x50 dynamic component, whose +0x50 is the phCollider (+0x70 position, +0x80 velocity,
  +0x40..+0x6c orientation). Player ped [[img+0x434a958]+8], ped +0xd10 its vehicle.
- Entity +0x8: head of its known-reference list. 0x33f90(entity, holder) adds a 16-byte node {holder, u16 next index
  0xffff, u16 at +0xa} from a fixed pool (pointer encrypted at .data 0x2e97460 with key 0x2e97468, flag 0x2e97458;
  pool alloc 0x1e700f0 pops [pool+0x28], count +0x18, capacity +0x20; free 0x1e70120); 0x33e90(slot, entity) sets a
  reference and adds it; 0x33580 unregisters. ProcessControl (0xdd4d12) and the AI call 0x33f90 directly.
- .data 0x4811c58: object allocated on first use by 0x1b028f0 (ProcessControl path), 32 entity slots at +8, head
  +0x10c, count +0x110; each slot's vf +0x48 is called.
- CWheel: +0x108 id, +0x10f linked wheel index, +0x120 CHandlingData*, +0x160..+0x168 compression, +0x16c, +0x174,
  +0x178, +0x1a0 (per-substep values), +0x1b8/+0x1bc/+0x1c0, +0x1d4, +0x1d8, +0x1ec tyre health, +0x200/+0x204 flags.

## Physics call tree (from write watchpoints while driving; writer : function <- callers)

- Frame: 0x1049720 timeslice loop -> 0x1047ef0 ProcessPhysics per entity (callback 0xc7f7e0) -> 0x1049a80
  phSimulator::Update -> 0x1049b30 post-sim write-back (SetMatrix 0xc435e0; veh +0x90 written at 0xc43c64).
- Pre-sim (per vehicle, from 0xc7f7e0 via 0xfed6e0): 0xdb8a00 -> 0xdd8b90 (wheel +0x1d4 at 0xdd8c01).
- Suspension probes: 0xddcb90 -> 0xddd700 (wheel +0x160 at 0xddd848), from 0x1047ef0; also 0xea58a0 (0xea5c2c, via
  0xdc833d <- 0x103eb11).
- Wheel/body integrator (physics job, from 0x14285c): 0xf27cf0 job entry -> 0xf27f40 RK4 (substeps
  max(1, round(k*dt + 1)), k = [0x28cae28]; 4 derivative evaluations 0xf28ae0 at h = 0, h/2, h/2, h; 1/6 weights;
  orientation update 0xf29630; per-wheel setup 0xf1c580; final 0xf299b0 -> 0xf22830 writes wheel +0x16c/+0x178/+0xb0).
  0xf28ae0 calls per wheel 0xf23cb0, 0xf1db20 (forces) and 0xf1e8b0 (tyre; 0xf20010 writes wheel +0x1b8..+0x1c0).
- Collider integration: velocity written at 0x1077bea (via 0xf29d56 <- 0xf28a71 <- 0xf27ed6) and 0x1076b9e
  (0x10768f0 via 0x1078111); position at 0x10781b9 (0x1077ec0 via 0x141e3a <- 0x14285c).
- 0xdb8a00 = CAutomobile::ProcessPhysics(vehicle rcx, dt xmm1, canPostpone r8b, timeslice r9d) (12 KB, 44 direct and
  43 indirect calls); at its end 0xddbbd0(vehicle, collider = 0xc1c3b0(vehicle) = [[vehicle+0x50]+0x50], dt) builds
  the integrator job at vehicle+0x14c0 (skipped when vehicle +0xc28 == 2).
- 0x1077ec0 is itself a job over a batch of colliders, run from the job dispatcher 0x141e20 (`call [rsi+8]`) by several
  workers sharing one job record: +0x88 mode (0 velocity: 0x10768f0 via 0x1078111; 1 position: 0x10768f0 via
  0x1078198, then collider +0x70 at 0x10781b9; 2), +0x90 atomic work counter, +0x98 count, +0xa0 u16 index list,
  +0xa8 collider array, +0xb0 dt. Its tree includes broadphase/level updates (0x1ca91e0, 0x1cb* functions).
- Writers by watchpoint: collider +0x1e0/+0x1f0 (accumulated force and torque) by the integrator at 0x1077bb1/0x1077bd1
  and by the collider job at 0x1077637/0x107774b (via 0x107826a, before 0x10768f0), zeroed in 0x10768f0 at
  0x1076c66/0x1076c6e; veh +0x1560 set at 0xddbd1e (ProcessPhysics -> 0xddbbd0), cleared at 0xf27f06 (integrator);
  collider +0x140 (last matrix) at 0x1076800 in 0x10767e0 (instance matrix -> collider +0x140/+0x180; from 0x1080ae0
  <- 0x1080dd0 <- 0x1049a80).
- veh +0x980 bit 2 (0x4, set in 0xdd89c0) skips the wheel contact block: set without an instance/level index, when
  0xfea500 finds [[veh+0x50]+0x48]+0x5c & 0xf (0xdd89dd; vehicle.spec dumps that object, v50_48), veh +0x2e & 6 or
  veh +0x29; otherwise decided by 0xe8b430 (veh +0x984/+0x987/+0x370/+0x383, vf +0x488), 0x13be620 (+0x978 & 1)
  and collider [+0x20]+0x14. The collider comes from [[veh+0x50]+0x50] (0xc1c3b0); without one (0xdd8a5d) 0xe8b430
  returning 0 sets the bit. A parked car has none, so veh-drive-13's calls without the graph dump set it from the
  snapshot (all 67 failing ProcessPhysics calls); vehicle.spec dumps [veh+0x50] per call (v50).
- veh +0x987 per wheel in 0xdf3000: bit 1 (0x02, at 0xdf3023) when wheel +0x180 (the touched entity) is set and
  wheel +0x78 > 0; bit 2 (0x04, at 0xdf3015) unless the entity's type [+0x28] is 3 with [+0xd8] & 7 == 3, or type 5
  with conditions on +0x3e0/+0x2f8/+0x410. vehicle.spec dumps the wheels and their +0x180 entities for veh_post2.
- Wheel +0x20a (0xea6d09) is the flags byte +0x1c of the contact's material entry [[e+0x40]+0x40*b[e+0x53]], e the
  contact in the array [r8+0x30] (0x60 apart, end [r8+0x28]) read through the iterator [r8+0x20]; vehicle.spec
  dumps the four (cmat0..3).
- 0xea58a0 takes the contact's child bound from the same element: [[e+0x30]+0xa0+8*b[e+0x53]] (0xea5f40, 0xea5fc3;
  e = [[rsp+0x48]], one element per call). The child keeps a pointer as two dwords, high half +0x4c, low half +0x5c
  (rebuilt at 0xea6010, 0xea6170, 0xea6261; then [p+0x28]). vehicle.spec dumps the four children (cchild0..3);
  [rdx+0x30] is a byte (read at 0xea5acc), not the bound.
- ProcessControl 0xdbbf90 (CAutomobile vtable +0x490, once per frame; vehicle.spec veh_control from veh-drive-14)
  writes, of the vehicle words that change between physics steps, +0x8 (714 of 831 calls), +0x988 (every call),
  +0x9d4 (556), +0x9dc steer (554), +0x9e4 (8), +0xa20 (564), +0x824 (591), +0x97c, +0x984, +0x800..+0x818; the
  collider and the wheels not at all. +0xdc, +0xa08, +0xaa4, +0xadc, +0x138c, +0x1d84 (once per frame in the step
  loop) come from elsewhere.
- 0xffadd0 (from 0xde16d0) walks the fragType's child array [fragType+0xc8] (fragType = cache [[ent+0x78]+0xf0]
  +0x10/+0x18/+0x20 by LOD [ent+0xb8]; group index u8 child +0x4e), static asset data the snapshot must hold.
- Controls written by the AI (engine-traffic, docs/re-gta/traffic.md): +0x9dc steer, +0x9e4 throttle, +0x9e8 brake,
  +0x9ec handbrake.
- 0xddbbd0 fills the job at vehicle+0x14c0 {+0 collider, +8 vehicle, +0x10 out = vehicle+0x14b0, +0x18 dt} and
  tail-jumps to 0x141f70, the job enqueue (lock-free queue in .data near 0x2e7cf20, cmpxchg; its result is unused).
- 0xdb8a00 reads the player's controls itself: 0x1b806f0(driver ped) -> 0x4f0c30(1) = CControl at .data 0x3d7ec30
  (0x3da71f8 when ([..]+0x1098 & 0x700) == 0x100); also the driver's motion task [ped+0x1898] and intelligence
  [ped+0x10a0]+0x388. 0xdde960 compares the model index [[vehicle+0x20]+0x6c] with a .data list at 0x4714964.
  0x701cb0 calls vf +0x10 of the object at .data 0x3e0c630 (else 0x12f3b0(0x341d398)).
- phArchetype vtable 0x26585c0, vf +0x70 = 0xdac9a0 (returns [archetype+0x40]).
- CAutomobile vtable 0x263bf70: +0x370 = 0xe0ad80, +0x378 = 0xdf1920 (post-simulation), +0x3b8 = 0xdb8a00. 0xe0ad80
  writes the instance matrix back through SetMatrix 0xc435e0 (the velocity copies veh +0x7e0.., +0xbb0.. and the
  matrix +0x110.. come from here); 0xdf1920 is also called inside ProcessPhysics and resets wheel +0x200, +0x68,
  +0x170, +0x1ac.
- Order per physics slice (2 slices per frame, vehicle.spec recordings): ProcessPhysics 0xdb8a00, integrator job
  0xf27cf0 (worker thread), probe prepare 0xddd050 x4 then consume 0xddd700 x4, collider jobs 0x1077ec0 on several
  workers (the vehicle's collider through 0x10768f0, twice), wheel contact 0xea58a0 x4, 0xe0ad80 x1, 0xdf1920 x2.
- rand in ProcessPhysics: the import call at 0xdba11d (branch at 0xdba15d, revs veh +0x8c8 above handling
  +0xbc + +0xdc) draws an engine-shake factor; the force goes into veh +0xb80 at 0xdbb520. Wine's ucrtbase rand
  (RVA 0x6d200) keeps its seed in the thread data at +0x1c; the recorder term `crt` is that thread data pointer, so
  vehicle.spec dumps the seed before and after.
- 0xea58a0 reads stack it never writes: `insertps xmm13, [rsp+0xec], 0x30` fills the w lane with whatever the stack
  held, stored at 0xea7c96 `movaps [rax+0x20], xmm13`. Translations take the caller's stack (lift.py --rsp-arg);
  vehicle.spec dumps 0x4030 bytes below the entry rsp (`stk`).
- Thread-locals: ProcessPhysics, 0xdf1920 and the integrator read the thread's TLS block (gs:[0x58] slot
  [img+0x2e97518]) at +0x590, +0x634, +0x638 (the branch at 0x2a9ac7) and +0x15cd0; vehicle.spec dumps it (`tls`)
  from veh-drive-13 on. Older recordings replay with a 0x7f-filled block.
- asinf (import slot 0x512262c) is Wine's older FreeBSD form with acosf's 4-term R, not upstream musl's 3-term R:
  port/math/wine/asinf.c, equal to the replay's ucrtbase on all 2^32 inputs.

## Engine port

- Translated with lift.py along the instructions the recordings executed (lift.py --executed, liftUnreached
  elsewhere; exec sets data/engine/vehicles/exec/exec_<rva>.txt, the union of tse_vehphys_replay --trace per call
  and --loop --hook H --trace on each recording): engine/tools/vehicle/lift_physics.sh, one translation with an
  entry per function (each callee once): ProcessPhysics 0xdb8a00 processPhysics, ProcessControl 0xdbbf90
  processControl (its AI step 0xdd2140 is tse::traffic::VehicleAIStep), probes 0xddd050/0xddd700
  probePrep/probeConsume, wheel contact 0xea58a0 wheelContact, vf +0x370 0xe0ad80 writeBackMatrix, vf +0x378
  0xdf1920 automobileVf378; the collider job 0x1077ec0 colliderJob, its velocity update 0x10768f0 colliderVelocity and
  the simulator's last matrix 0x10767e0 colliderLastMatrix call the simulator translation's exports (lift.py
  --extern, engine/src/physics/simulator). lift_integrator.sh: integrator job 0xf27cf0 integrateJob, whole call tree. All read the image's .data and take
  the caller's rsp (lift.py --rsp-arg: the caller owns the stack, 0x10000 below, 0x30 above). Bindings: sub-handling
  GetType through tse::veh::subHandlingType, CRT imports through port/math (Wine), bsearch at 0x1ea85b1
  (0x1ea8580: a .data table {u8 valid, entries*, u16 count} of 16-byte {u32 hash, ..., ptr} entries sorted
  unsigned, comparator 0xae8f00), rand (the lifted runtime's crtRand, one seed), job enqueue 0x141f70 = enqueueJob, external module query
  0x701cb0 = 0.
- engine/tests/vehicle_physics_replay.cpp (tse_vehphys_replay) runs the recorded calls of any vehicle.spec hook
  on the dump with the session snapshot (snap.bin: engine/tools/vehicle/fetch_snapshot.py takes the pages the
  calls miss from memory.bin, the game's whole memory written by the hook's dump_memory right after the drive), the
  call's dumps over it, the writable sections reset per call, the TLS slots on the call's `tls` dump and the job enqueue stubbed.
  --port compares the translation with the original on all memory; --missing (pages to fetch; with --memory every
  page the snapshot lacks holds memory.bin's bytes, so one run lists all of them: veh-drive-18 961 pages, 2 runs per
  hook, where the earlier pointer-following fetch had 8,919 after 9 rounds and still grew), --trace (executed
  instructions, indirect-call targets), --touched (heap pages read, first instruction, source dump); --bindings
  checks subHandlingType against every vtable's slot 2 and the lifted runtime's CRT functions against ucrtbase, NaN payloads
  included.
- tse_vehphys_replay --loop OUT [--lifted] runs the recorded step (the order above) on one persistent memory, the
  first ProcessPhysics graph as start state, and compares each call's pre dumps with memory before applying them:
  a word that differs was written by something outside these functions, an input the engine's host must produce.
  With --lifted every hook runs its translation instead; the output must equal the original loop's byte for byte.
- Replay inputs: the snapshot is later than the calls, so whatever a call reads from it is stale (the player's
  CControl at .data 0x3d7ec30 read after the pad was released left the drive force at veh +0xb80 zero). --touched
  lists those pages; vehicle.spec dumps them per call: .data pages directly, heap pages by pointer paths that hold
  in several recordings (engine/tools/vehicle/page_paths.py), the driver ped [veh+0xca8] and its list
  [[ped+0x10a0]+0xbb8] (next +0x10, walked at 0xdcf280).
- tse_vehicle_host_replay <capture> <GTA dir> <out> <recording> (engine/tests/vehicle_host_replay.cpp, the loop in
  capture_loop.h) runs the same recorded step on engine memory: tse::mapGtaImage and the capture
  (data/engine/vehicles/sultan.tscap from the --loop --access log, engine/tools/ped_image.py --emit), a host stack
  and TEB; before each call its pre dumps are compared with memory and applied, as in --loop. veh-drive-13: every
  call of every hook runs except one contact call; leaving out each hook's first call (words the capture does not
  hold), 10,601 words differ against 11,881 in the dump-based --loop --lifted; the only ones it adds are the old
  [rdx+0x30] dump's, caller stack inputs and fields written outside the hooks.
- tse::GtaCapture maps each block at its address in the game process: GTA keeps pointers in forms no relocation
  finds (the child bound's dword halves above), so only pointers into the image are relocated.

### Native entry/exit capture boundaries (vehicle-runtime, 2026-10-03)

Resolved from the installed native-handler table and constructor writes, not community addresses:

| Task | Native script path | Constructor, vtable, allocated bytes | Player callbacks |
| --- | --- | --- | --- |
| Enter vehicle | TASK_ENTER_VEHICLE225ca60 ->224da70 |164b4b0,26abee0,0x280 |pre165d590,post166e2f0,frame1670b10,signals1670bd0 |
| Leave vehicle | TASK_LEAVE_VEHICLE ->224dd70 (string xref224de4b) |1647000,26ad3d0,0x1f0 |pre168e950,post16952f0,signals1695d20;frame1bb0 is empty |

Both constructors call165bf20, which stores the native vehicle at task+0xb8 and
entry/seat indices at+c4/+c8/+cc; task+10 is the owning ped after scheduling.
Capture callbacks only when `[rcx+0x10] == [[img+0x434a958]+8]`, with exact task
extent, ped, native vehicle+transform, TLS, timer and CRT state. Existing mvparams/
compose specs cover the downstream pose; their jobs must stay associated with the
same ped. Harness owns any new specs/take. Entry constructor164b4b0 and destructor165c0a0/165c1b0, exit constructor1647000
and destructor16f7b50(flags0) are now native-checked APIs in tse/vehicle_tasks.h.
Shared60d01dc4e compares100k enter/release/exit/release cases and1.6M guarded task,
return,input,reference-pool and exit-config checks without a mismatch. Allocation
remains caller-owned; actual scheduler removal and last-owner virtual deletion
remain required runtime services. The controlled oracle retains resource counts>1.
Four entry callbacks are translated on exit-history-1003:861calls/3444 state and
return comparisons match both original and recording on shared37e161a20. Its
entry frame reaches native1634bd0 MoVE; this is not a full composition/IK claim.
Actual boot-created pools and standalone Game hosting remain open. Physical Y
exit callbacks are now captured and ported below; full lifecycle coverage is incomplete. Evidence:data/scratch/vehicle-runtime/entry/{recorded/shared,exit-release-shared}.

### Control and boot task routing (vehicle-runtime, 2026-10-03 23:35)

Native CControl update6d58b0 uses caller-owned channel0x48, optional64*0x14 history
at+40 and actual phase/sample time. Held6d6340 consumes duration, threshold and
8-byte dead-zone/flags options. The existing entry/exit queries reuse these whole
translations; no input injection or time producer is supplied by this API.

`tse/vehicle_boot.h` registers21 existing full-CPU roots in the native boot dispatcher.
It borrows required traffic services and current nativeTeb(), is retained until guest
workers join, and neither allocates nor seeds player/vehicle/world state. World owner
composes the provider with BootWorldFrame. On sharedf996fe951a,14 direct and14
registered boot callback routes have48228 exact native state/return comparisons;
4 native-versus-recorded task differences remain in each route. Controller history
recorded outputs are exact1278 update/842 held calls. Actual startup, complete native
entry/exit coverage, MoVE clip composition/seat/hand-foot IK and Game driving remain open.

### Physical exit callback and authored network inputs (2026-10-04 00:26)

The physical-device take `exit-device-history-1003` contains637frames and1,202
paired enter/exit calls, with no forced task. Sharedda43b58bf8a has421exit calls
/1,684 state-and-return checks exact against both original and recording. Its
four entry roots have3,124 original-recorded checks exact, but uncovered native
branches still stop the older translation. The new instruction-trace union keeps
the older corpus and covers these actual branches; sharedf9c13a885 now passes all
781entry and421exit calls against both original and recording, direct and boot.
AD frame16d5bf0's180 captured calls all see pedmode2 and return0 without MoVE.
The complete twelve-instruction wrapper now handles the other modes through the
one existing1634bd0 body; shared e682 checks200k wrapper cases/1.8M direct+boot
comparisons0 with that callee controlled. This is not a native pose/IK claim.

Exit decision consumes the same-thread nested controller query PRE memory, and
TLS only when its two bracketing dumps have identical full bytes. No task output
or query result is used as input. Release594 now matches; press582 still returns
native5 versus recorded1 and writes task+144. Its actual timed/edge queries agree
with the recording. Native code also reads current `[ped+10a8]+81c` and
`[ped+10a0]+be4`; these child objects were not captured by that root. The late
snapshot is not evidence of their call-time values. Narrow PRE capture was
requested from the harness for the next natural vehicle take only.

The installed native authored taskentervehicle/taskexitvehicle/taskinvehicle
networks load through the existing mrftool→mrf_export→gtaport reader,3/3:87/88/555
nodes and26/28/230 clips. Extracted game content remains ignored in
`data/engine/vehicles/move`. Clip containers use the existing reader; no replacement
network is authored. The existing player compose capture already follows director
root/worker ownership; mvparams' nps tracking finds arbitrary vehicle helpers,
but GetFlag/GetFloat caller filters need bounded vehicle caller coverage. Runtime
network construction, native solver input/output and Peter/Miles Game consumption
remain required.

Sharedf9c13a885 complete64-route replay:77,248 port/original comparisons with
zero differences,5/5 oracles pass and frozen190/225-page snapshots unchanged.
The physical take's two AA boundaries fault at162d445 in361 original calls per
route before comparison: task+1a0's helper+10 contains reused end-of-take bytes
422721da41e4bc23. The current helper/network objects were not captured. AD pre
has360 recorded state/return differences; exit decision has2; the older take
retains4 recorded differences per route. These are explicit input failures and
prevent whole-driving verification. The new AD frame has180calls/720 port-native
and540 native-recorded checks exact per route, mode2 only. Evidence:
`data/scratch/vehicle-runtime/entry/native-exit/covered-shared/verdict.json`.

## Vehicle physics service and boot entry contract (2026-10-04)

The existing db8a00 translation exports fullCPU roots db8a00/dbbf90,ddd050/ddd700,
ea58a0,e0ad80 anddf1920. The canonicalf27cf0 integrator body also exports its
fullCPU entry for the job descriptor's+60 routine. BootVehicleBindings registers
these eight alongside the23 existing task/control/model roots, before workers
start; retain the provider through join. No solver/collider tree is duplicated:
1077ec0/10768f0/10767e0 remain the physics owner's existing exports. GS reads use
the current actual caller TEB. Unobserved branches and articulated/static-init
branches not covered by this integrator translation still stop explicitly.

Vehicle native141f70 submission,701cb0 external-module query,33e90/8ba40/33580/
33f90 references anddd2140 AI now traverse the same required TrafficServices
boundary as native tasks. Imports5121374/51215ac locks,512292c rand,512291c search
and5121564/512156c initialization likewise require that service. CALL supplies
its actual pushed return slot, JMP its existing slot; every other register and
stack write is retained. Runtime contains no job-vector substitute, false module
query or no-op reference/lock implementation. BootTrafficServices forwards to
actual boot dispatch; world-population owns the reused fullCPU VehicleAIStep
overload and world registration. No model/world/task state is initialized here.

Only tests' VehicleFixture retains the serialized job list, plain references,
modulefalse, single-thread locks/search/init behavior used by the original oracle
patches. The recording replay checks direct andactual boot routes from the same
PRE inputs. IntegratorRAX is compared in full against original code; older takes
have no post-register dump, explicitly reported as unavailable return coverage
against the recording. Memory comparisons and existing recording failures remain.
