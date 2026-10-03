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

- veh-drive-9 (old spec): contact vs recording 8/23848, ProcessPhysics 20/1985 (the rest is rand at veh +0xb80).
  Recorder additions (gta-re/hook): `*b[` byte index, `crt` (Wine rand seed thread data), `graph_sample n`.
  vehicle.spec (7936f7cd): crt dumps, `stk` (stack below rsp), every ProcessPhysics call with its graph every 4th,
  loop hooks veh_post 0xe0ad80, veh_post2 0xdf1920, veh_coljob 0x1077ec0, veh_vel 0x10768f0.
- 3e53da7f simd:: and caller-owned stacks (lift.py --rsp-arg); 15 regression runs 0 mismatches (integrator drive-1,
  ProcessPhysics/contact 6-9, probes 5/8/9). --loop on veh-drive-10 (old sampling): runs; veh_post faults at
  0x116857b (arrays at [rsi+0x28..0x38] not fetched; fetch_snapshot covers veh_post/post2/vel since 32125151).

- veh-drive-11/12 (full spec; drive-12 snapshot 121 pages, its fetch stopped in round 11): probes 5960/0 and
  17880/0, veh_vel 2982/0; ProcessPhysics vs recording 505/4038 (drive-11: veh +0x980/+0x1560 and wheel words from
  frame 445 on, snapshot coverage), contact faults from frame 444. --loop on drive-11: wheels exact, collider
  velocity 2404/2752.
- 78f4880e vf +0x370 0xe0ad80 and vf +0x378 0xdf1920 lifted (drive-12: 4467/0 and 8946/0 vs the original);
  crt_asinf (port/math/wine/asinf.c, 4-term R, 2^32 inputs exact vs ucrtbase; the camera's msm2cam_wine_asinf has
  the 3-term R and differs).
- 4d5bf9b0 tls dumps in vehicle.spec; the replay points the TLS slots at the recorded block, takes arg5 from the
  recorded stack slot (the trampoline overwrote the caller's [rsp+0x28] with 0 on stk recordings) and skips the
  dead stack below rsp+8 in the --port compare. Regression: probes drive-9/11, contact/physics drive-9, integrator
  drive-1, post/post2 drive-12 all as before.
- Lesson: never build tse_vehphys_replay while a fetch runs; a failed link deletes the binary and ends the fetch.

- 385b45f1 (+7d6d0c3a, 4c933a23): the whole step translated: collider job 0x1077ec0, velocity update 0x10768f0,
  last matrix 0x10767e0 lifted; the integrator re-lifted in image style (reads .data, --rsp-arg, no globals);
  --bindings (subHandlingType 20/20, crt 8/8); --loop --trace --hook H (exec sets = per-call + loop traces).
  --loop --lifted on drive-12 byte-identical to the original loop (28,601 events).
- 6734060b veh-drive-13 (first with the real TLS): the real TLS takes 0x2a9afe (TLS +0x590 & 6 == 0) in
  ProcessPhysics and vf+0x378, re-lifted along drive-13's traces; translation vs original 0 everywhere, --loop
  --lifted byte-identical on drive-13 (29,854 events). Original vs recording 0 on integrator, probes, vel, post,
  post2, last matrix; ProcessPhysics 159/6039 (992 calls fault on the fragType child array page, never fetched:
  the fetch ran a tracer built before the TLS pointing), contact 181/22548 (material entries, now dumped).
- Dev builds go to data/worktrees/engine-vehicle/build. The fetch's tracer is the head build
  (data/build-head/latest, resolved when the fetch starts); drives record on gta5b (waiter.sh).

- 7dc15422 gta_access.h (shared first-access logger), --loop --access; d076e8b7 tse_vehicle_host_replay +
  capture_loop.h; 75e7baf2/0f9992ca GtaCapture blocks at their game addresses, format TSCAP002 (sultan.tscap
  regenerated from data/scratch/engine-vehicle/access_d13.txt); 9c1f7daa tse::kGtaMxcsr (DAZ off) everywhere.
  a8f0f3e2 contact child bounds per contact (the old cbound/cchild read [rdx+0x30], a byte). dff1c541 veh_control
  (ProcessControl 0xdbbf90). veh-drive-14 recorded 20:06; its fetch died in round 3 on InitOnceBeginInitialize
  (bound since, single-thread INIT_ONCE semantics) and the waiter stopped the game, so its snapshot is partial.

- a0c3db3a ProcessPhysics veh +0x980 bit 2: all 159 drive-13 mismatches (67 calls) read the collider
  [[veh+0x50]+0x50] from the snapshot, where the parked car has none (0xdd8a5d path); per-call dump v50.
  28a92446 veh_ai (0xdd2140 on the player's car, traffic_ai.spec dumps) in vehicle.spec and the fetch.
  fcd47ebf one lifted CRT in core (tse_winemath), vehicle crt.h deleted, --bindings checks the core functions.
  veh-drive-15 recorded ~20:50 (waiter KEEP=1; /tmp/evreg/after15.sh runs the watchpoints into
  data/scratch/engine-vehicle/watch15.log and stops the game after the fetch).

- 441f1787/f53fe16b: CRT declarations in core/lifted/crt.h, one translation TEB core/lifted/teb.h (useTls).
  5dcd7881 pe::on_unresolved: an unbound import is a call fault, not a tracer abort.
- veh-drive-16 (21:19, fetch rounds 0-2; a recorder reply took over 30 s): ProcessPhysics vs recording 1,746/14,940.
  Cause: veh_physics never dumped the collider (veh +0x14c0) per call; the snapshot's (parked, 0.001 m/s) sends
  0xe74170 down the reversing-timer path (store 0xe743a7 zeroes veh +0x8f0; gdb hardware watchpoint on call 74).
  veh_post2 11,492/25,992: the .data flag 0x2a9ab0 reads (index 0x2fa6d90, bytes 0x2fa8b78) from the snapshot.
  Spec fixes (7306e376, 625da859, fbc0cabe): collider pre/post on veh_physics, .data pages on veh_post2,
  intelligence/task tree on veh_control (0xf4e936 walk), driver list on veh_ai (0xd7b8d0).
  Re-lift along drive-16's traces: veh_physics --port drive-16 4,980/0, drive-13 2,013/0.
- 077ce8ef pool alloc/free and regd host services in gta_dump.h (kHostServices, reset_arena), shared with
  tse_traffic_replay; veh_control on drive-16 208 checks, the pool faults gone.
- veh-drive-17 (00:01, gta5b): the game stopped answering in frame 169's simulator step (after the wheel contacts,
  before the last matrix); 2 frames recorded, wait_script timed out. Retry queued
  (data/scratch/engine-vehicle/q17.sh keeps hook17.log/console17.log).
- 737d9961 ProcessControl 0xdbbf90 lifted along drive-16's trace (52 functions; 0xdd2140 calls
  tse::traffic::VehicleAIStep). drive-16 has only 26 complete veh_control calls: the rest fault in the task-tree walk
  0xf4e936 and at 0xf68237, or wait in the thread-safe static at 0xdd4665 (guard 0x4360248, a .data page the
  recording missed). 462ff5e5 dumps the 43 .data pages those calls read (--touched/--missing) per veh_control call.
- drive-16 veh_contact's 2 mismatches vs recording (frame 307, wheel +0x200 bit 0x400000 set at 0xea6b90): the calls
  that touch another object read its bound [[rsi+0x78]+0xf0] (0xea6402, child flags +0x53) from the snapshot only.
  Translation vs original is 0 on them.

- One vehicle translation (a5708533 and following): lift_physics.sh lifts db8a00.inc with an --entry per hook (220
  functions; the separate trees had 242), lift_probe.sh and probe.cpp merged in. 0x1077ec0/0x10768f0/0x10767e0 are
  --extern into tse_simulator (veh_vel --port drive-13 8,460/0 through it). Exec traces moved to
  data/engine/vehicles/exec. Single tree --port: drive-13 ProcessPhysics 2,013/0, contact 16,911/0, probes
  16,920/0 each; drive-16 ProcessPhysics 4,980/0, contact 17,286/0.
- ProcessControl is (vehicle, dl, xmm2): with only rcx the translation stored 0 where the original stored the
  recorded xmm2 into the record 0xdd4b10 appends to .data 0x4445198 (+0x10). The AI step on its private stack made
  the regd add 0x33f90 store a different stack address (engine-traffic's de167272 takes rsp; the call writes the
  return address 0x140dbc2dc). 94d37e36: veh_control --port drive-16 78/0 (all complete calls).
- veh-drive-17 (03:31-05:18, gta5b): 832 frames, 17.9 GB. Fetch stopped after round 2 (989, 1,747, 3,093 pages:
  growing). veh_control original vs recording 591/4,720 (drive-16: 26/208); new paths: the translation reaches
  untranslated code in 590 calls and ProcessPhysics an unlifted site target (0x1084be9 -> 0x103d600). Traces in
  data/scratch/engine-vehicle/t17 for the re-lift.
- veh_coljob per call is not useful (drive-13: all 106,417 calls fault at 0x1077f9a); the loop covers it.
- drive-17's fetch: each round re-ran 9 hooks over 832 frames (~30 min) while the game held gta5b, and the pointer
  hop grew the snapshot 1,194 -> 3,336 -> 8,767 pages; killed after round 2 (1 h 47 min). Its veh_control faults
  (0x1ec8bec reads [rdi+0x50] = 0 in 224 calls) are pages it never got. 7fbec76b: the hook's dump_memory writes the
  whole committed memory (TSMEM001) right after the recording, the game stops, and fetch_snapshot.py runs its rounds
  offline on memory.bin (engine/tools/gta_memory.py). b38fe7d1: record_drive also captures one held simulator step
  with the car driving (<name>-sim, gta_held_step.py, ragdoll.spec sim_step) for the simulator's vehicle paths.
- Re-lift with drive-17's traces of veh_physics, veh_control, veh_contact (t17, unioned into data/engine/vehicles/exec):
  ProcessControl 3,201 -> 7,807 instructions, db8a00.inc 220 -> 536 functions. 23 functions are also in
  engine-traffic's dd2140.inc and 24 in the simulator's 1080ae0.inc (small helpers; to share by --export/--extern).
- veh-drive-18 (07:04, 3.5 GB memory.bin): the offline pointer-following fetch took 8,919 pages in 9 rounds
  (2 h 20 min) and still grew (veh_control touched ~6 new pages per round). 750734a1 --memory: every heap page a
  call's dumps cover in part, and every .data page outside the snapshot, holds memory.bin's bytes under the dumps;
  the ones a call used go to --missing. Filling only faulted pages was not enough: a page under a call's dump held
  0xcd around it in the fill run and snapshot bytes after another call listed it (veh_physics 346 vs 1,383
  integrator jobs). Now: 961 pages in one run, the second run lists nothing new (only 1 page memory.bin lacks).
- drive-18 --port on that snapshot, translation vs original 0 mismatches: contact 16,695, probes 16,800 each,
  vf+0x370 4,191, vf+0x378 8,391, collider velocity 8,400, last matrix 4,200, integrator 4,200; original vs recording
  0 on all of these but contact (169/22,260). ProcessPhysics reached 0xdd8a69 untranslated in 2 calls, ProcessControl
  stops in VehicleAIStep (0xf67f01 735 calls, 0xf68f5b 2, 0xf73c34 52).
- Re-lift with drive-18's traces (ProcessControl 7,807 -> 15,033 instructions): db8a00.inc 268 -> 381 functions
  (the "536" posted before counted two lines per function). New: kernel32 InitOnceBegin/Complete (0x15b8f70) as
  initOnceBegin/initOnceComplete in physics.cpp. The tracer now records register jumps too (0xbc6a38 jmp rax ->
  0x10473e0 was liftBadTarget) and skips the replay's own patch_jump stubs; lift_physics.sh takes its --site list from
  engine/tools/traffic/icall_sites.py (same 216 sites as its awk); lift.py decodes a register jmp as a jump table
  before using its --site (0x4f9ff8 is a table in a leaf function, which icall_sites.py cannot tell without .pdata).
- After the re-lift, drive-18 translation vs original: ProcessPhysics 4,977/0, ProcessControl 2,367/0 (AI step
  included, with the dbbf90 trace added to lift_ai.sh, PATCH to engine-traffic), contact 16,695/0. The control mismatches
  came from the replay: the stack the call can still write reaches past the 0x4000 dump (dead window is now the exe's
  1 MB stack reserve), and invoke left host registers in rbx/rsi/rdi/r10-r15 (now zeroed, like the translation's Cpu).
- --loop on drive-13: original and translation byte-identical. On drive-18 (the first recording with veh_control
  in the loop) the original itself faults in 469 of 763 ProcessControl calls: a pool's free list at 0x1e70111
  (+0x28 head, +0x18 count) runs dry, since the AI step allocates tasks there and the game frees them outside the
  recorded calls; the pool headers are in no dump. From there the translation takes untraced paths (0x6d812c ...), so
  drive-18's loop is no check of ProcessControl until the loop restores those pools. A call to an untranslated
  target (liftBadTarget) now stops that call under --port/--loop instead of aborting the run.
- 376db117: the exe runner both replays had copies of (GameMemory, bound_iat, patch_jump, invoke/Args, trace_step)
  is in engine/tests/gta_dump.h. Checks: drive-18 veh_post 4,191/0, veh_control 2,367/0, --memory --missing and
  --trace as before; traffic_15 veh_ai output same as head with and without --lifted (only a host fault address).
- veh-drive-19 (14:31, spec engine-vehicle-spec 889032cf: veh_control +56 .data pages, 137 dumps) hung right after
  rec_start: frame counter frozen at 6994, ctl no reply, hook.log ends at wait_frames 92. The spec commit stays off
  the branch until a drive with the drive-18 spec tells whether the spec or a hook change since 07:04 does it.
- veh-drive-19 again (16:14, main's drive-18 spec): 867 frames, no hang, so the hang came with the 56 pages (all of
  them are readable in memory.bin; the highest, 0x5122000, is the last .idata page). Fetch: 1,078 pages in 2 rounds.
- The loop's pool drain: the known-reference add 0x33f90(entity, holder) is called directly by ProcessControl
  (0xdd4d12) and the AI (0xf68853, 0xf96dcb, 0xfabaed, 0xfb1117, 0x15fc070); its 16-byte nodes come from a fixed
  pool (pointer encrypted at .data 0x2e97460) and only go back through the unregister 0x33580, which the replays and
  translations host as a no-op. 0x33f90 is now a no-op host service too (gta_dump.h, lift_physics.sh, lift_ai.sh).
  drive-18 exe loop: ProcessControl 294 -> 786 of 831 calls run. The translation's loop then reached what the exe
  ran there and no per-call trace had; loop traces (--loop --hook X --trace) of veh_control, veh_physics, veh_post
  and the drive-19 per-call traces went into exec/: db8a00.inc 381 -> 389 functions, dd2140.inc 654 -> 656.
  Translated loop: ProcessControl 785 calls; physics and post run all. The rest stop on objects the loop's memory
  does not hold (from frame 171: [r14+8+i*8] at 0x1b02ae4 with vtable slot +0x48 = 0, garbage at 0x187b), where the
  exe faults and the translation leaves its trace, so the two loops differ from there. r14 is the object at .data
  0x4811c58 (allocated on first use in 0x1b028f0: 32 entity slots at +8, head +0x10c, count +0x110), which no
  veh_control dump covers; the loop reads the snapshot's copy, whose entities are gone by then.
- drive-19 --port (not lifted from before this round, then with its traces): ProcessPhysics 5,193/0, ProcessControl
  2,487/0, contact 16,632/0, probes 16,632/0; drive-18 ProcessControl 2,367/0. ProcessControl original vs recording
  929/6,632 (31 calls fault at 0xcd5110 on a non-canonical task-list link, the AI's [rax+0x20] chain).
- The car in the simulator step: tse_simulator_replay --trace on veh-drive-19-sim (988 instructions the sim_step
  trace lacks) and the drive-18-sim trace are exec/exec_sim_1080ae0.txt; lift_simulator.sh reads it and
  exec_ea58a0.txt. veh-drive-19-sim: 12,748 words, 0 differ (main: unreached 0x1f1669a). rag_step(_1.._4),
  rag_drop_0..7, rag_switch as on head 83d8d884 (0 differ). veh-drive-18-sim does not replay (recorded before
  step_timer); sim_step holds only the trace.
  The wheel contact 0xea58a0 stays two copies: shared (simulator --export, lift_physics --extern) drive-19 contact
  --port was 16,632/3 (frames 215, 224: 0 written where the original writes 1 at +0x288 of a page), because the
  simulator's translation runs the regd set 0x33e90 as code (its replays run on the game's memory) and the vehicle
  translation and tse_vehphys_replay's exe host it as one write.
- ProcessPhysics original vs recording: drive-19 36/17,310 -> 0, drive-18 302/16,590 -> 5. ProcessPhysics submits the
  integrator job 0xf27cf0 (job veh +0x14c0, function at +0x60, pending count veh +0x1560); a game worker may finish it
  (drive-19: 6 calls), be partway through it (drive-18 frame 174: wheel words written, count still 1) or not have
  started it when the post dumps are taken. tse_vehphys_replay now runs every submitted job after the call on both
  sides (0x1000 below the entry rsp); a recorded word must equal its value after the jobs or, while the recording's
  count shows a job pending, before them. Translation vs original, now with the jobs: drive-19 5,193/0, drive-18
  4,977/0. The integrator touches .data 0x6ffff9d3a000 (drive-19) the snapshot lacks: fetch_snapshot.py once merged.
  drive-18's 5 left (frames 324, 503, 658): wheel words the dump caught at a value between the job's writes (frame
  658 w0 +0xa0..+0xa8 = 0, which the integrator zeroes before filling), so no single before/after value matches.
- veh-traffic-1 (22:40, gta5b; record_drive.py --traffic: drive1.pad, vehicle.spec hooks on every 7th call of any
  vehicle): 830 frames, 4.35 GB memory.bin. Sheet: the Sultan drives down the street among a few cars, onto the
  sidewalk at a storefront in a burnout, across the road and against a yellow sculpture wall. Vehicles per hook:
  ProcessPhysics 3,622 calls / 80 vehicles, ProcessControl 1,812 / 50, integrator 1,189 / 32, probes 5,119 / 18,
  contact 1,618 / 13, vf+0x370 1,817 / 37, vf+0x378 2,883 / 36. Traffic cars rarely submit the integrator job
  (123 jobs in 3,621 ProcessPhysics calls). Its held simulator step stopped at unreached 0x1f1c9c1; its trace (940 new
  instructions) is in exec_sim_1080ae0.txt. Two earlier boots on the pre-rebase plugin (bf76a084) died loading STORY.

## 10-03 01:13 tse_vehphys_replay: guard page under the fallback stack (0745f109, merged 4aecd7ac)

- fetch_snapshot veh-traffic-1 sat 1 h in veh_ai (dd2140; its spec dumps 'stack', not 'stk', so the calls run on
  g_stack). One call ran past the 128 KB g_stack, a .bss array, through main::altstack into the globals, and left
  -1 in g_icalls_call's tree; the clear() after sigsetjmp then faulted, longjmp'd to the same sigsetjmp, and looped.
  perf showed it: user ip in _Rb_tree::_M_erase with r14 = -1, the rest sigprocmask and on_fault.
- g_stack is now an mmap with a PROT_NONE page below. veh_ai on veh-traffic-1: 906 calls in ~20 min, the overflow
  is one fault (address 0x7fe43bf72fe0, the guard), 820 unrecorded heap and 168 .data pages for the fetch.

Next:
- veh-drive-17: why the game stops (hook log); then all hooks vs recording, --port, --loop on it.
- veh_control --port on drive-17 (after engine-traffic's CRT change, one rand seed); veh_control in --loop and the
  host replay.
- The vehicle in engine-ambient's simulator step translation (0x1080ae0, engine/src/physics/simulator): it contains
  0x1077ec0/0x10768f0/0x10767e0, so vehicle/1077ec0.inc, 10768f0.inc and 10767e0.inc go then; its open indirect sites
  include the vehicle collision callback (0x103eb11 -> 0xdc2340 -> 0xea58a0).
- Enter/drive in tse_game with the pad in CControl 0x3d7ec30.

Driving a car in a GTA session: load gta-re/hook/specs/frame.spec (recorder `live` needs frame ticks), spawn with
plugin `spawn_vehicle sultan x y z h`, seat with `native SET_PED_INTO_VEHICLE v i:<ped> i:<veh> i:-1`, `pad off` in
the plugin, wiggle the stick with recorder `live` so the game leaves KBM mode, RT = `live 0 0 255 0 0 0 0`.
Recorder commands must be sent split into words (session.re) or path arguments are not converted and the recorder
exits the game.

## 10-03 11:20 FragmentStore placement oracle (WIP)

- `fragment_pages.py` reads FragmentStore `.data 0x3ed6308` slots and the root's pgBase page map,
  not a pointer histogram. `veh-drive-19`: Sultan slot 2006, 22 pages / 1,744,896 bytes;
  Sultan_hi slot 2007, 23 pages / 3,571,712 bytes, all recovered. Fixtures in
  `data/engine/vehicles/fragment-pages/drive19-{sultan,sultan_hi}.tsfp`; extraction log
  `data/scratch/engine-vehicle/sultan-extract.log`. Raw files and flags come from vehtool extract.
- FragmentStore vf12 `0x930010` calls `.data 0x3ed8d68` = `0x4dac40`; this constructs
  datResource `0x127bf80`, places fragType via `0x103c880` -> `0x10069f0`, clears the map,
  and destroys datResource. Bound callback `.data 0x2945eb8` = `0x1f119c0` in the dump.
- `lift_fragment.sh` generates 177 functions with open virtual dispatch (unseen targets fail).
  It fails on the asset error dialog, CRT exceptions and absent optional callbacks; the resource
  bracket and single-thread locks match the bounds oracle. Syntax check of API and oracle passes;
  shared-head build and original/translation/live comparisons are next, not verified yet.
- `tse_fragment_place_oracle` restores recorded global/heap state for both original and translation,
  places the same raw resource pages at the recorded addresses and compares every resource word.
  `--trace` runs only the original and writes executed RVAs / indirect targets even on a stop.
  Original/live differences are reported separately and fail; image pointers compare as RVAs.

## 10-03 11:35 Traffic vehicle trace expansion and fragment GPU service (WIP)

- Merged the completed `tr_t1` traces (veh-traffic-1) into the canonical physics exec sets:
  ProcessPhysics 16,007 distinct RVAs, ProcessControl 43,523, contact 1,819. Regenerated the vehicle
  tree; the AI entry remains engine-traffic's VehicleAIStep. Shared-head full-session replays are next.
- Original fragment placement reaches `0x1e88742`: ID3D12Resource vf11 GetGPUVirtualAddress.
  The dump deliberately omits non-game MEM_IMAGE mappings (gta-re/hook/src/tools.cpp:dump_memory).
  COM object `0xea9e1830` has vtable `0x6ffff4ac5740`; installed d3d12core.dll's vtable RVA
  `0x425740` determines its recorded base `0x6ffff46a0000`. Getter RVA `0x3b4960` is exactly
  `mov rax,[rcx+0x158]; ret`. Oracle --module maps that installed PE DLL at its recorded base;
  the translation's FragmentBuffers::gpuAddress is a renderer service (oracle reads the backing field).
- Fragment generation now consumes the original exec/indirect traces and publishes atomically; unseen
  paths remain fatal, and --check does not destroy the current generated file. Current trace still stops
  at the omitted DLL; complete original trace through --module and re-lift are next, no comparison PASS.
- engine-ambient owns CHandlingDataMgr parser/init (not reached yet), so vehicles.tsc remains a
  handling oracle instead of being placed as a second initializer.

## 10-03 13:48 Consolidated replay of traffic-car branches

- Published a3f6bb6e, both full recordings and all seven physics/control/probe/contact/post boundaries.
  Drive19 translation/original comparisons pass on all completed calls; native/recording control retains
  stale-task faults and differences. Traffic1 reveals missing probe/post branches: ddda52 (970 calls),
  dde67f (41), ff1c03 (5), and six post2 paths (982 total). No whole-session verification claim.
- Native full-session traces now union into data/engine/vehicles/exec: probe113 new instructions,
  e0ad80 post2 new instructions, df1920 post4,585 new instructions and22 indirect targets. Regenerated db8a00.inc atomically; shared rerun pending.
  Trace provenance/data/scratch/engine-vehicle/trace-missing.log; original/recording differences and faulted
  calls remain visible, never used as translation successes.
- Three ProcessControl memory differences (frames445/484/764) remain. Hardware access watch proves
  frame445 at77fbebbc comes from109321b copying a stack vector's fourth word; 1050bcc..1050bfe write
  only the first three words of each input vector. Native copied0, translationa0200001. The unused-input
  hypothesis still needs read/poison evidence before changing comparison policy; no masking was added.
  control-access.log/control-values.log hold the trace. Replay now prints differing byte values.
- Vehicle capture helper uses active consolidated owner engine-ambient, retaining its source worktree.

## 10-03 14:15 Published expanded vehicle regression

- Published2033af07 Linux/Windows headcheck PASS. Both complete recordings rerun on the shared binary
  for changed probe/post/post2 branches plus the remaining ProcessControl failures. Traffic1 translation
  versus original: probe14,556/0 (4,852 completed calls), post5,451/0 (1,817), post2 8,640/0 (2,880).
  No unreached branch remains in these three boundaries. Drive19 remains16,632/0,4,149/0,8,307/0.
- Traffic1 ProcessControl still4,179 checks/3 mismatches; Drive19 control2,487/0. Native faults and
  original/recording snapshot differences remain failures (suite exit1), so this is not whole-session
  verification. No comparison masks or input padding changes. Logs/build provenance under
  data/scratch/engine-vehicle/shared-2033af07cb36e3f3e9ed4d0b5fdcfaa5762c3e07; shared-expanded.log.
- DRIVING1 native root/child seat task boundaries are handed to msm2-harness; it owns the spec and
  recorder edits. Runtime task clocks/seat/IK remain engine-ambient's work, and character retarget is
  anim-blend's. The approved Peter skeleton adaptation is standalone only; Phase1 Trevor stays unchanged.

## 10-03 14:56 Native driving-task replay preparation

- Repaired driving-task-clock-1003 is owned/captured by msm2-harness:994 frames,7,961 paired aa/ad
  callbacks, complete memory. Own first four calls per boundary on published626139d6 recovered99
  required pages, all readable; second extraction round has0 missing pages. Five callbacks20 native/
  recorded task comparisons/0. AA pre has2 native faults/2 timestamp differences; AA signals4 failures
  from later vehicle/seat state; AD pre4 failures only +130 (game ms). No translation/full-set claim.
- Existing fetch_snapshot.py now accepts selected NAME:RVA boundaries, a call limit and pinned
  published build, retaining complete per-round native logs on request and honoring active owner/root
  STOP. Defaults retain the physics set. No second snapshot reader or recorder; no harness/spec edits.
  The first attempt lacked snap.bin and performed no calls; the canonical extractor creates that
  derived fixture, then fills from immutable memory.bin. Original capture files remain unchanged.
- Named missing inputs handed to harness for its next natural drive: timer2e97240/0x40, native
  vehicle and pointed transform on aa/ad entries. Ports can compare against the original on the same
  supplied state while these original/recording failures stay explicit. Logs driving-fill.log and
  driving-native/round1-*.log; failed fields remain visible, no masks.

## 10-03 15:12 Repaired DRIVING1 native replay

- Harness driving-task-clock-1003:994 frames/all eight task callbacks7961 paired calls,
  complete4.408GB memory. Extended the existing fetch_snapshot tool, pinned published626139d6;
  added5 missing pages/0 unreadable, derived snap.bin now104pages. Both rounds kept in
  data/scratch/engine-vehicle/driving-native-full. Snapshot helperf119e0ae merged6d3292d6.
- Complete native vs recorded task outputs: AApost996/0, ADpost996/0, ADF0993/0,
  ADsignals995/0. AAF0993/1 at frame250/+1e0; AApre484faults +172/512 mismatches;
  AAsignals996/996; ADpre996/996. No missing pages on second round. The remaining
  calls still fail on stale/missing per-frame inputs; no output masking or post-state seeding.
- Timer+vehicle/xform inputs handed to sole harness owner for next natural drive. Porting
  native task callbacks next; source MoVE side effects are not covered by task-only post dumps.

- Native AApost16df240/ADpost16d5ba0 plus seat lookup133ced0 ported without path filtering
  (lift_driving.sh). Differential oracle200k cases/1.2M checks/0:40k null vehicles,
  80,599 nonpositive signed seat counts,49,788 present/29,613 absent occupants; complete
  task/vehicle bytes and native return values compared. Existing vehicle replay now accepts
  both ports; shared recording replay follows merge. ADF0 trace all993 calls covers only9
  instructions and skips helper1634bd0; that helper is a full MoVE update, not a simple clock.
  It remains unported rather than being replaced with an empty callback.

-65e00b7d mergedc46f1951 with Linux/Windows headcheck. Shared oracle repeats1.2M/0;
  full fresh AA/AD post native1992/0 and port/original5976/0 (whole memory/jobs/rand).
  Pinned path retained in driving-shared-build.txt and driving-shared-check.log. Return
  values are covered by the independent oracle; generic replay compares memory, not returns.

## 10-03 15:34 Driving signal translation

- Native AA16e0140/AD16d5c20 traces over the fresh full driving capture:1578/67 executed
  instructions,42 combined functions ported. Same external-control-module query701cb0 binding
  as vehicle physics/gta_dump.h; task calls themselves and MoVE get/set helpers run translated.
  Unobserved instructions/indirect targets fail explicitly. Regeneration traces retained in
  data/engine/vehicles/exec/exec_{16e0140,16d5c20}.txt; no additional live game needed.
- Added native RAX capture to the shared dump invocation and driving ABI return comparison:
  signal returnsAL, post returnsEAX. Fresh recorded AA signal return996/0 despite its retained
  996 stale-state task mismatches; translation/native3984 checks/0 (all memory, return, jobs,
  rand). ADsignal native1990/0, translation/native3980/0. Development replay linked published
  c46f1951 libs plus owned source; shared head replay follows queue. No native runtime/Feel claim.

- Publishedf88ab0b2 full fresh replay all4 callbacks completed:3983 task calls/
  15932 port/native checks/0, including native continuation return, all memory/jobs/rand.
  Native task+return7966 checks/996 failures are all previously reported AA stale-state
  task differences; its996 returns match. Shared logs driving-signals-shared.log and perhook
  *-port-shared.log. No missing heap/data pages or unobserved lifted paths in this capture.

## 10-03 16:05 Driving frame callbacks

- Repaired driving-task-clock-1003 traces cover parent vf+f0 16df820 (993 calls,897 instructions,
  two indirect targets) and child pre-frame16d43c0 (996 calls,534 instructions). Combined45-function
  translation uses the existing recorded-reference services; unobserved paths still fail explicitly.
- Development differential replay:1,989 calls/7,956 port-native checks/0, including EAX returns,
  all mapped writable memory, jobs and random state. No unrecorded heap/data pages. Native-recorded
 3,978 checks/997 differences: parent frame250 task+1e0 once; child task+130 timestamp996 times.
  No comparison mask/post seeding. Timer capture is already handed to the sole harness writer.
- Generated code:engine/src/vehicle/driving_frames.inc; generator:engine/tools/vehicle/lift_driving_frames.sh.
  Trace regeneration data remains ignored under data/engine/vehicles/exec. Standalone seat/MoVE
  scheduling and driving animation integration remain open; no runtime/Feel/whole-set verification.
  Logs:data/scratch/engine-vehicle/{driving-frames-dev.log,drv_aa_vff0-port-dev.log,drv_ad_16d43c0-port-dev.log}.

- Published 8cbf93a8 Linux/Windows headcheck passed. Both added callbacks repeat on that exact
  shared tse_vehphys_replay: 1,989 calls/7,956 port-native checks/0, no missing pages or unobserved
  paths. Native-recorded 3,978 checks/997 failures remain as above, all continuation returns match.
  Pin/log: data/scratch/engine-vehicle/driving-frames-shared{.log,-build.txt}.
