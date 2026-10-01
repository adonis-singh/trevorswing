# engine-traffic log

Scope: PENDING Phase 2, row 4 (traffic half) and row 5. That covers path nodes, vehicle population, traffic
driving AI and ambient peds.

## Handoff (11:45)

State: 433d0c6. 0xdd2140 and 0xf7a350 are translated along the traffic_2 trace (engine/tools/traffic/lift_ai.sh;
`T=<trace> lift_ai.sh` regenerates them from another trace). `tse_vehai_replay REC DUMP --twice --lifted` passes
564/0 on traffic_2 for both sides, but that trace is mostly the light (dl=0) path. The waiter
data/scratch/engine-traffic/wait_gta.sh records traffic_3 (90 s, sample 131) when gta5 has been free for 60 s. Next:
`tse_vehai_replay traffic_3 DUMP --twice` (are the full-update calls complete now that partly dumped .data pages
are fetched?), then `--trace data/scratch/engine-traffic/t3/trace`, then `T=.../t3/trace lift_ai.sh`, then `--lifted`.
Then rec_stacks.py on traffic_3's ped_create / veh_create stacks for the ped population entry. When the tree
lift covers the cruise task, delete the f87540 / 1621d30 translations, goto_point.cpp, route_search.cpp and their
oracles in the same commit (AGENTS.md "Keep the tree clean"). Move route_search.cpp, paths.cpp and lifted.cpp behind
tse/simd.h once it exists.

Earlier state (11:10): the waiter ran traffic_2. Its full-update calls faulted at 0x33f38 on the pool key page.

Earlier state (08:56): 7f6c4d8. The cruise task's UpdateFSM 0xf87540 is translated (states 0 and 2; states 3-10 are fatal
liftNotTranslated). tse_cruise_oracle passes at 20000 cases; tse_cruise_replay on traffic_1 gives translation vs
exe 433/0, but no call is complete against the recording (section 08:56). The per-frame AI entry is 0xdd2140,
not 0xe12fa0. traffic_ai.spec hooks it and tse_vehai_replay runs it plus the drain 0xf7a350 on a snapshot.
Next: the session traffic_2 (gta_traffic_session.py, queued on the board behind gta-re, launch-port and
gta-host's demo8). Then `tse_vehai_replay --trace`, then lift 0xdd2140 and 0xf7a350 with `--executed` and the
.icalls sites.

## 2026-10-01 04:20 — Closest vehicle node, bit-exact

- Ported 0xf4df20, 0xf58920, 0xf58730, 0xccffd0, 0xf59330 and 0xf60d20.
- The oracle maps the dump, puts the port's region pointers into CPathFind+0x1640, and calls the exe functions
  through ms_abi function pointers.
- First run: 48 of 20,000 region scans differed. The exe binary-searches using the vehicle node count at
  +0x1c, not the total count at +0x18, because ped nodes are sorted separately. After that fix: 0 mismatches.

## 2026-10-01 06:10 — Route search wander, bit-exact

- Ported CPathNodeRouteSearchHelper: construct 0x1619eb0, start 0x161b5b0, run 0x16150f0, states 0/1/2/3/5/6,
  the wander fill 0x161a390, NextNode 0x161b940, TurnClass 0x161f810, StoppedVehicleOnLink 0x161e560, lane ends
  0x161e0d0, merge link 0x161f6c0, 0x161da80, lane pass 0xf57310, recent junctions 0xf633d0, start link 0xf78010.
- The oracle binds the exe's rand import to an LCG shared with the port, stubs the camera frame 0xd6ba20, the
  viewport sphere test 0x160e10 and the streaming request 0xf4dd70, keeps the bias point's thread-safe static
  closed with a TLS epoch of INT_MAX, and builds a fake vehicle pool.
- First full run: 14/2000 searches differed. A direct NextNode test showed the cause: the take-at-once condition
  in pass 2 is `(lanesDiffer || notOuterLane) && (laneP < straightLanes) == (link is the straight one)` in the asm
  (0x161cfe3); Ghidra printed it as `lanesDiffer || (notOuterLane && ...)`. After that: 0 mismatches.

## 2026-10-01 06:32 — Cruise task state 0 and follow-route build, translated

- Switched from hand ports to lift.py translations for the cruise task: the rest of the vehicle AI is large
  (0x1621d30 alone is 19 functions, 7,200 lines translated) and the swarm already runs translated GTA code on
  GTA-layout objects.
- `engine/src/traffic/lifted.cpp`: the runtime header is included inside `tse::traffic`, so `liftCode` /
  `liftBadTarget` are defined there without clashing with other modules. Task vfuncs (0x240 node list, 0x250
  follow route, 0x230 target, 0x2a8 search flags = 0xa, 0x2b8, 0x2c0, 0x90) switch on the vtable and trap on unknown
  ones. Vehicle vfuncs 0x1b0 / 0x1d0 / 0x78 are the same in every automobile vtable (0x263bf70, 0x263e0f0,
  0x263ee40: 0xc14d80, 0xc153c0, 0xf33740), dispatched with `@`.
- Findings: 0x8baa0 (regd entity ref) returns [ref+8] unless the network flag 0x29cb211 is set. 0xe90870 is the
  vehicle's road record or the handling's AI handling (+0x150: curves +0x20, count u16 +0x28; record +8 angle in
  degrees, +0xc speed). The three-point-turn check 0xf8a7c0 calls the navmesh path server (0x112ebf0 request,
  0x112ff40 status, 0x1130d60/0x1131040 results, 0x1131cc0 cancel) through 0x16195e0/0x1619530/0x1618860, and
  0x11320b0 before it. Callers leave the w lane of probe positions uninitialised.

## 2026-10-01 07:12 — Cruise state 2 OnEnter, translated

- 0xf87fb0 translates whole (39 functions): target speed 0xf8b570 (driver ability 0xf40fc0, script road speed
  zones at 0x44357c0 with the count at 0x4437340, follow-route look-ahead 0x1627c40 / 0x1624750 / 0x16258f0,
  vehicle velocity vf 0x388 = 0xeb6ea0), the 0x1cc constructor 0xf7cb90 (vtable 0x264ae10 over base 0x264cb20 over
  CTask 0x262d9a0, a member object with vtable 0x26a8dc0 from 0x15fb1f0), SetSubTask 0xcd45e0.
- 0x16258f0 reads a function-local static (vec 0.2 at 0x47b4180) behind MSVC's thread-safe init guard 0x47b4190,
  which compares against the thread's epoch in the TLS block (gs:[0x58][tls index 0x2e97518] + 0x634). The
  translation gets a fake TEB `gTeb` whose TLS slots all point to one zeroed block: guard 0 and epoch 0 read as
  "initialised", and InitGlobals writes the 0.2 values. The init header/footer 0x241a5bc/0x241a624 are traps.
- lift.py gained adc/sbb and pextrb/pextrw/pextrd (1f7790a).
- Oracle: the scene now has the subtasks' real types (0x1cc, 0x1cb), subtask state and speed, a driver ped in 70%
  (intelligence, model, personality table in the arena), 15% near-stationary vehicles (speed < 0.3, the
  stationary branch at 0xf8b831), a pending subtask at +0x28 in 20% (deleted through the log), script speed zones
  around the vehicle in 20%. Changed statements caught: f8b708 25 cases of 1470, f8b831 391, f41029 1, the
  removed delete 293 (2000-case runs).

## Cruise state 2 OnUpdate, translated (07:28)

0xf881d0 calls the route search 0x16150f0 itself, so the hand port (route_search.cpp) is no longer bound into the
translation; the whole search is translated. New host functions: gCameraFrame (0xd6ba20) and gSphereVisible
(0x160e10). Scene fixes the update needed (each found as an exe-side crash on random bytes): the scanner lists in the
intelligence (+0x20 count +0xa0, +0xc8 count +0x148), the lane-change entity at cruise +0x598 (an entity pointer, not a
pointer to the lane-change block), intelligence +0x8a0 (another entity), and the attachment chain entity +0x50 -> +0x48
(node: flags +0x5c, parent +0). The table at 0x44c14e0 is 0xc0 bytes: the second half at 0x44c1520 is indexed up to
31*4+3, so 0x44c159c is inside it (gd44c1590 is gone). Results: see the board post at 07:28.

## 2026-10-01 08:20 — Cruise UpdateFSM; the per-vehicle AI step located

- One translation of the cruise UpdateFSM 0xf87540 (vf 0xa0) instead of four state functions. lift.py: jump tables
  with `mov reg, imm` between add and jmp, shld/shrd, xchg, pinsrb, palignr, and `--site` on `jmp reg` (virtual tail
  call). Oracle 20000 cases, 0 mismatches (66264 global checks). The cruise restart flag +0xf1 bit 0 is set in 10% of
  scenes (UpdateFSM then calls vf 0x2a0 0xf86a90).
- The per-vehicle AI step is 0xe12fa0(vehicle, ?, out), called from the vehicle types' ProcessControl (0xe105e0,
  0xf09550, 0xf0d390, 0xf10f20). It runs 0xdd2140, which calls the vehicle intelligence vf 0x38. For the base class
  (vtable 0x2646660, built by 0xf66740 from 0xf783f0 for every vehicle type except 8 and 9) and the type-1 class
  0x2653fa0, vf 0x38 is 0xf68200 (CVehicleIntelligence::Process). It then calls the deferred-work drain 0xf7a350 and
  0xeb8a00.
- 0xf68200: timeslice (+0x220, table 0x44c14e0), scanners 0x1164670 (+0x10 vehicles, +0xb8 peds), 0x1166fc0
  (+0x158 objects), junction tracking (inline 0xf4e880), the task manager update 0xcd46e0(intel+0x7c0, dt), then it
  pushes (0, vehicle, dt) to queue 0x4437478.
- Deferred queues (0x18-byte entries at +8, count +0x3008, worker count +0x4968): 0x443beb8 is fed by the 0x1cc
  task's state 0 OnUpdate (0xf96c20), with callbacks 0xf78d50 (steering and avoidance, 0xf97c20), 0xf78d60 and the
  serial 0xf78d70. 0x4440828 is fed by 0xfabab0 (0x1cb), callback 0xf79a40. 0x4437478 is fed by 0xf68200, callback
  0xf7a090. 0x4445198 has callback 0xf7a330. With +0x4968 = 0 every callback runs on the calling thread in queue
  order. Otherwise jobs go to workers (0x141e70) and the drain calls 0xcd5750 / 0x4d980.
- Size: `lift.sh check f68200 --open-sites` reaches 398 functions, mostly paths ambient cars do not take (0xf67ca0
  for vehicle types 0xb/0xc, player and network lookups through 0x1b60c10 -> 0x160120, strings and streaming).
  The plan is engine-vehicle's: record 0xe12fa0 calls, fetch a heap snapshot from the live game, trace the original
  on it, then lift with `--executed` so unexecuted code is fatal (liftUnreached).

## 2026-10-01 08:56 — The per-frame AI entry is 0xdd2140; cruise replay on traffic_1

- traffic_1 (90 s at Legion Square, wanted 0) showed that the 08:20 claim was wrong. 0xe12fa0 ran 327 times, against
  68,615 cruise FSM calls. 0xe12fa0 is the AI step for a newly created car: 0xf09550, which creates ambient cars,
  calls it.
- engine/tools/traffic/rec_stacks.py lists the return addresses in recorded stack dumps. The cruise FSM's chain
  (2971 of 3560 dumps): 0xf87540 < 0xcd5240 < 0xcd5130 < 0xf68a90 < 0xcd46e0 < 0xf68200 < 0xdd4b10 < 0xdd2140.
  0xdd2140(vehicle, edx, xmm2 dt) is called from the vehicle ProcessControl 0xdbbf90, among lights, damage and
  audio work. The deferred queues are drained once per frame by 0xf7a350, from the world control pass 0xc50bf0.
  That pass processes the entity lists (0xfed690(0x40), 0xfed690(0x4000), 0xc7fbf0), then drains. 0xe12fa0 is the
  same step and drain for one vehicle.
- Population: 182 of the 235 recorded vehicle creates (factory vf 8 = 0xed0680) come from 0xf09550 with
  (0xa, 5), and 40 from 0xe12410. 0xf03890 runs both: through 0xf06c10 -> 0xf09550, and 0xe121a0 -> 0xe12410. Its
  only reference is from the obfuscated section (0x5705e04), so 0xf03890 is the per-frame population entry.
- tse_cruise_replay on traffic_1. The exe needs the regd-reference stubs (0x33e90 / 0x8ba40 / 0x33580) that the
  oracle has; otherwise it reaches the reference pool's allocator. Recorded dumps inside ucrtbase (0x180000000, the
  same module in both processes) are skipped. A side that faults after reading unrecorded input is abandoned.
  Translation vs exe: 433 calls, 0 mismatches. Against the recording, 3340 of 3367 calls read heap the per-call
  graph lacks. The other 14 read the MWC state 0x286ad30, which the spec dumped only post; pre dump now added.
  The replay also does not detect reads of unrecorded .data, which tse_vehai_replay does. Conclusion: verify the
  AI through 0xdd2140 with a snapshot. traffic_ai.spec and tse_vehai_replay are retargeted (fa30fd9).

## 2026-10-01 11:10 — Replay and lift tooling for the AI tree

- tse_vehai_replay takes engine-vehicle's fixes (bound IAT restored per call, snapshot copies clamped to the
  section, 5 s per-call watchdog against loops over stale snapshot data). It runs 0xdd2140 and then the drain.
  `--twice` reruns every call that ran to the end on covered memory from the same starting memory and compares
  every byte of the heap runs and the image's writable sections. The translation will run as that second side.
- The trace records indirect calls and indirect jumps. engine/tools/traffic/icall_sites.py turns the .icalls file
  into lift.py `--site SITE=@T1,T2` arguments. It leaves out jumps whose targets are all inside the same
  function (jump tables) and lists targets outside the image on stderr.
- lift.py: `--site @` on `call reg` (dispatch on the register value), and signatures without parameters.
- population.spec (vehicle factory vf 8 0xed0680, ped factory vf 8 0xd4f030, population entry 0xf03890) is loaded
  in traffic_2 to find the ped population entry from the creation stacks.
- Static reach without virtual calls (`lift.sh check RVA --open-sites`): 0xdd2140 17 functions, 0xf7a350 34,
  vehicle ProcessControl 0xdbbf90 1537, population 0xf03890 2971, factory create 0xed0680 214. The executed
  subset is what gets lifted.

## 2026-10-01 11:45 — AI step and drain translated, translation vs original on traffic_2

- traffic_2 (veh_ai sample 397, 898 calls): 728 calls ran to the end of the step and the drain. The 144 full-update
  calls (dl=1) fault at 0x33f38 / 0x15ac33, where the regd pool's key (.data 0x2e97458/60/68) is read from page
  0x2e97000. Only 0x20 bytes of that page were dumped (pre timer), and the replay counted the page as covered, so
  the key came from the dump exe. Since 69e314a, a .data page counts as covered only when the snapshot or one dump
  spans all of it. The rest is PROT_NONE and gets fetched by the snapshot rounds.
- lift_ai.sh lifts 0xdd2140 ('rcx:ptr,rdx:u64,xmm2:f32->void'; rdx is passed whole because the caller leaves
  garbage in the upper bits) and 0xf7a350 with --follow --open-sites --executed TRACE, the sites from
  icall_sites.py, the lock imports as no-ops and gs = tse::traffic::gTeb. The replay copies its TEB header into
  gTeb. Globals are read at 0x140000000 + rva, where the replay maps the dump.
- `tse_vehai_replay --lifted`: each call that ran to the end without unrecorded heap pages is rerun from the same
  memory with the translation, and every byte of the heap runs and the writable sections is compared with the
  original's run. Uncovered .data pages hold the dump's values on both sides, so they don't exclude a call here.
  traffic_2: --twice 564/0, --lifted 564/0.
