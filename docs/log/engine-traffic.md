# engine-traffic log

Scope: PENDING Phase 2, row 4 (traffic half) and row 5. That covers path nodes, vehicle population, traffic
driving AI and ambient peds.

## Handoff (2026-10-03 11:12, Codex)

Rows 4/5/16; worktree `data/worktrees/engine-traffic`. Preserved re-lift committed as dfddd3fa:
traffic_17/21/22/23 passed in the stopped private-build runs (`relift.log`, `verify_0622.log` under
`data/scratch/engine-traffic`); shared-head rerun follows the merge. traffic_24 remains unverified: its
recorded aim/damage/car reactions reach 0xd4b773 and vehicle AI calls 0x16f5ce0, absent from this lift.
Its six t24_trace_* files and indirect-call targets exist; regenerate through lift_ai.sh after queuing this
checkpoint, then verify on the published head.

The prior init_5 job never produced a recording. Fresh init_5 captured and stopped on gta5b at 11:04;
lock released, no game remains. Thirty-one paired init calls / 62 snapshots, all 141 global page runs readable;
order and types equal init_3/4. Contact sheet `data/screenshots/gta/init_5/contact.jpg` inspected: boot screens,
then Trevor idle in underwear at Legion Square. This is a boot diagnostic, with no traversal.
`gta_init_session.py --writers init_5 <held dump> [--stores]` reports the last observed change interval and
candidate static stores, not executed-writer attribution. It uses the installed exe's initial .data, not the
decrypted dump's live .data. On traffic_23/held/veh_population.4509.bin: 1,749 eight-byte samples, 924 changed
from file state; 395 already changed before the first snapshot. Checks in init5_checks.txt; reports
init5_report.txt, init5_intervals.txt, init5_writers.txt. Candidate scan complete: 1,158 samples have direct
RIP-relative stores, 5,119 store/sample associations; pool/factory candidates added to skeleton.md.

Coordination: engine-ambient owns the translated whole boot/init chain; engine-vehicle owns vehicle CModelInfo
registration, handling and fragment setup. I keep the population/ped state inventory and traffic replays.

## Earlier handoff (00:30)

State: e77b1cbf (main). The AI step 0xdd2140 and the drain 0xf7a350 are translated
along the union of the traffic_3 and traffic_4 traces (data/scratch/engine-traffic/ai_trace and ai_trace.icalls,
the default T of lift_ai.sh): 287 functions. `tse_traffic_replay REC DUMP veh_ai --lifted`: traffic_3 2,099/0,
traffic_4 2,069/0, traffic_5 1,985/0; rand starts from the recorded thread seed (the `crt` dump), so only
traffic_5 and later replay. The replay loads only its hook's calls (veh-drive-15's 16 GB rec.bin peaks at 3.5 GB).
The population replays still need a consistent snapshot. traffic_7's fetch held the main thread and GTA stopped
answering after ~1 min (hold_test on gta5b: answers at 10 s and 40 s, none at 70 s). Since 2fca12f1 a `hold` with
no recording running holds the next call, and gta_traffic_session.py moves the hold one frame on every 15 s.
Since e1111ed9 a `hold` on the hook already held releases that call first (before, it deadlocked the main thread; traffic_8's first try failed on it). wait_gta.sh traffic_8 (systemd scope engine-traffic-t8d) waits until engine-world has had gta5b (lead 23:44), then for the lock (log wait_gta8.log, runs the worktree's script). Next, on
traffic_8: `veh_population --twice --trace`, `ped_population --twice --trace`, then lift the population entries
(extend lift_ai.sh, '->void' both; add `--call '701cb0=g[0]=0;'`) and `--lifted`; re-run veh_ai `--lifted`. The
player car's veh_ai (veh-drive-15) faults at 0xd7b8d0 until the drvintel graph is dumped (engine-vehicle). The
driving controls 0xfabbd0/0xfac350/0xf79a40 were not reached in any recording.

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

## 2026-10-01 13:05 — traffic_3: host services, the stale-page sources, the ped population entry

- traffic_3: 90 s, 2,701 frames, 2,640 veh_ai calls (sample 131), 302 vehicle and 89 ped creates. Snapshot: 1,370
  pages after 12 rounds.
- Translation vs original: 2,099 / 0 for both the traffic_2 translation and the regenerated one. 284 calls are full
  updates (rdx low byte 1).
- Host services on both sides: pool allocation 0x1392b0(pool, size) from a bump arena (reset per side, compared with
  the rest) and pool free 0x139650 as a no-op. Regd set 0x33e90, copy 0x8ba40 and unregister 0x33580 are plain
  pointers. Faults in the pool code went from 60 to 4 calls, and complete calls from 2,317 to 2,345. The engine host
  will need its own reference registry to null references when an entity is deleted.
- `--touched`: 2,215 of the 2,317 complete calls read no snapshot-only heap page. The 230 faulting calls with
  touches read about 16 each. snap_paths.py ranks the pointer paths to those pages: intelligence +0x820 (the active
  task: CTaskVehicleCruiseNew vtable 0x2648950 or others), its +0x10 (driver, read by ped code 0x17dd..0x191d..), +0x20
  (subtask), +0x108 (node list); intelligence +0x8c8 (read by 0xf4e952 / 0xf87369); neighbour vehicles at
  intelligence +0x20/+0x28/+0x30/+0x2b0 (0xf68237 writes [[+0x2b0]+0xc10]+0x768). The rest are static path data
  (0x44291d0 / 0x44292d0 near CPathFind), which the snapshot holds correctly.
- The one-hop pointee pages per call are 90-144 from the vehicle, 24-80 from the intelligence and about 50 from the
  task, hence the new graph caps of 160 / 100 / 200.
- Ped creation stacks (stack scan, so some frames are leftovers): 0xd6a9d0 -> {0xd6e310 -> 0xe8dfc0 -> 0xd70120,
  0xd6e980 -> 0xc0a0f0 -> 0xc0b700 -> 0xcaffa0, 0xd6e590 -> 0x17bd400 -> 0x17b1bd0 -> 0x17bd710 -> 0xd695f0} ->
  0xd6f0b0 -> factory vf 8 0xd4f030. Drivers: 0xe8a690 -> 0xe2db20 -> 0xd70120.

## 2026-10-01 16:15 — traffic_4: the calls through null pointers

- Since 3078b471 the replay counts a call through a null pointer at its return address (address ~1). On traffic_4
  these are 61 calls: vtable slots at 0xcd3eac (vf 0xc0), 0xcd3f19 (vf 0xc8), 0xcd527e (vf 0xa8) in the task tree and
  0x161e813 (vf 0x1c8) in the route code. The slot reads 0 because the vtable pointer leads into a page the replay
  maps as zeros (missing from the snapshot), which the --missing rounds on traffic_5 fetch.
- traffic_4 veh_ai against the recording: 9,172 checks, 1,557 mismatches, all in calls that read heap the
  snapshot holds from the end of the session. The per-call dumps of c2f4c0bb cover the objects behind them.

## 2026-10-01 18:50 — traffic_5 and traffic_6: snapshot consistency

- traffic_5 (16:33): the fetch stopped after 3 rounds. The original exe divided by zero (0x15a95e) on stale data and
  the replay died on SIGFPE; SIGFPE and SIGILL in a call are call faults now (address ~signal). veh_ai --lifted
  1,985/0 on its 651 pages.
- traffic_6 (18:00): 13 rounds, 67,727 pages fetched (most of them the ~65k pages one stale veh_ai call walks; they
  are unreadable in the game and stored as zero). veh_population: every call called vf +0x10 of [0x3e0c630], an
  object of another module (vtable 0x6ffff694e700 below the image at 0x6ffff6ca0000); stubbed as false like
  engine-vehicle's replay, it then stops at 0xd881a7 on pages no call reached during the session. ped_population:
  every call faults at 0xd7251f, vf +0x188 of a pool entry whose page holds another object (vtable 0x6fff0000001b):
  the pool flags and the slots were fetched minutes apart while the game ran. Hence the hook's hold.
- ped_population's pool walk 0xd6c270 (pool r13: +0x8 storage, +0x10 flags, +0x1c stride) calls the model-hash map
  lookup 0xfe9a20 (buckets [0x444aff0], count [0x444aff8], key [archetype+0x18], value at entry+4).

## 2026-10-01 23:10 — traffic_7: how long GTA survives a hold

- traffic_7 (19:50): the hold took the last recorded veh_population call (seq 3474), rec_stop and round 0 (177 pages)
  went through, and round 1's peeks got no reply after 60 s. hold_test.py on gta5b, holding veh_population with no
  other traffic: gtactl and the hook's ctl answered at 10 s and 40 s, and nothing answered at 70 s.
- So the session holds the main thread for at most 15 s plus one replay round (~24 s), then sends `hold` again: the
  held call goes on, one frame runs, and the next veh_population call waits. Each round prints how many frames ran.
- veh-drive-15 (engine-vehicle's, player car): its rec.bin is 16 GB, and the replay was killed at 7.4 GB.
  `Recording::load(dir, {hook})` keeps only the hook's calls (peak 3.5 GB). veh_ai then faults at 0xd7b8d0 on the
  driver's intelligence graph, which that recording does not dump.

## 2026-10-02 00:50 — --paths: the AI on the engine's path regions

- `tse_traffic_replay ... --lifted --paths paths.tsc`: for the translation's run, each CPathFind map slot
  (0x4426e10 +0x1640, slots 0-1023) whose region and nodes are mapped points at the engine's region, with the game's
  node distances (+0x18) copied in and copied back after. Slots 1694 and 1717 (island half) hold 0xffffffff and -1
  in story mode, so only the map half is used.
- traffic_5: 1,985 checks, 0 mismatches, 0 slots swapped per run. traffic_5's snapshot has none of the 59 loaded
  regions' pages (0x305f0000..0x97088000): the calls that read regions are among the 445 with unrecorded pages, so
  the check needs traffic_8's complete snapshot.

## 2026-10-02 06:05 — traffic_8: the stepped hold and a freed vehicle

- traffic_8 (05:29): the session got through 29 fetch rounds with the hold stepping every 15 s (2,523 pages,
  81 frames run, GTA answered throughout). veh_population: every call, the last (held) one included, calls vf +0x388
  at 0xeb90b3 on 0x6c28cb0, whose first word is 0x6c28cb8 (itself + 8: a freed slot or an empty list), and
  [+0x388] = 8. The early calls are minutes older than the snapshot, and in the 81 frames that ran the game can
  delete a car.
- The replay counts calls to addresses below 0x10000 at their return address and takes --last N.
- /proc/<pid>/mem with the whole process stopped is not available: ptrace_scope is 1 and the game runs under the
  tmux server, not under the session.
- Next session (3dacd560): only the last call of each population hook, missing pages plus two pointer levels per
  round through the hook's peek_pages (as gta_held_step.py), so the fetch should end before the first step.

## 2026-10-02 07:00 — traffic_9: dump_memory at the held call

- gta_traffic_session.py (d1a6b366): after the 90 s recording, `hold veh_population` (call 3465), rec_stop,
  `dump_memory <rec>/memory.bin` (3,747 chunks, 3.52 GB, 29.9 s), release, stop. The game waited about 35 s.
  snap.bin is then built offline from the dump (engine/tools/gta_memory.py): veh_ai's first 400 calls and the
  population hooks' last call replayed with --missing, the missing pages and the heap pages they point to added
  each round. Rounds 0-3: 2,269, 3,466, 4,979, 6,343 pages.
- lift_ai.sh takes several traces (TRACES) and lifts 0xf03890 and 0xd6a9d0; icall_sites.py takes the union of
  several .icalls files.
- 07:20 the replay runs on memory.bin directly (heap pages on first access, .data from the dump); snap.bin, the
  offline fetch and --missing are gone. ped_population's held call runs to the end and --twice passes. veh_population
  reached the job enqueue 0x141f70 from 0xf07670, which the replay now runs inline (tail jump to [job+0x60]).
- 07:40 lift_ai.sh lifts 0xf03890, 0xd6a9d0 and the job 0xf02a30 from traffic_9's traces. Both population
  translations match the original on the held call. veh_ai showed two translation differences:
  1. Two .rdata vtables were embedded as host copies, so their addresses differed when stored in objects. Fixed
     with lift.py --vtables-global.
  2. The w lane of a stack vector at 0x1050be2 holds what earlier code left on the stack. In the original, the
     host vc_memcpy had pushed rsi/rdi there.
  Host functions now run on their own stack (tr_host_call thunks). invoke zeroes every register other than the
  arguments, as a translation's Cpu{} does. The arena is 0xcd from creation: the first block of a run was zero
  and the reruns 0xcd. traffic_9 veh_ai --last 400 --twice --lifted: 384/0, with --paths 384/0.
- veh_population vs the recording: 9 words of the job's input differ, among them 0x2e9722c (0x1c52 at the call,
  0x1c5b in the dump). Other threads ran during the hold, so dump_memory now suspends every other thread.
- 08:40 traffic_11: the hook's `hold <hook> <path>` lets the held thread dump the memory at the call's entry
  (149 threads suspended, 31 s). The same 9 words still differed. Two causes, neither of them threads:
  1. The session ran rec_stop before release, so the held call (veh_population is sampled every 9th) had no post
     dumps. `--last 1` checked call seq-9 against the dump.
  2. The replay read the post of an image dump (`d43df000`) at the live address. The fault handler loaded that
     page from the dump, so the "replay" value was the dump's. place_pre writes image dumps at g_exe.base. Found
     at the accumulator 0x43df980 (time step 0x2e97274 = 0.0193 in the dump; the game added 0.48; the replay
     showed +0).
  Fixes: the session releases each hold before rec_stop and dumps to `held/<hook>.<seq>.bin` (3 vehicle and
  3 ped held calls per session from traffic_13). `--held` runs each held call on its own dump. Posts are read at
  the replay's image, and a live image page faults. traffic_12 call 3582 --held: original vs recording 2/0
  (one-sided: job status +0x970, which the game still had pending on a worker), --twice 1/0, --lifted 1/0
  after re-lifting with the traffic_10 and traffic_12 traces (0xf03dec, the accumulator path).
- 10:50 traffic_13 (3 held veh_population and 3 held ped_population calls), `verify_held.sh traffic_13 build`:
  veh_population original vs recording 36/0, --twice 3/0, --lifted 3/0, host replay on the engine's memory
  12/0 for each of 3519, 4122 and 4734. ped_population first stopped at 0xd6b505 (untraced). After re-lifting
  with the traffic_13 held-call traces: original vs recording 21/0, --twice 3/0, --lifted 3/0, host replay 7/0
  for each of 3820, 4423 and 5035. verify_held.sh now stops when a replay crashes instead of building captures
  from empty touched lists.
  veh_ai has no traffic_13 trace: the session waited 300 frames after the last held dump, so the last 400
  veh_ai calls ran on a dump taken before them. The session now waits before each pass and stops right
  after the last held call.
- 13:00 traffic_14/15 (tls_block): ped call 4068 of traffic_14 faulted at 0x1918 reading the replay's fake TLS
  (creation frees through the allocator at TLS +0x5c0). The population hooks now dump the game thread's TLS block
  and both replays point every TLS slot at it (traffic_15 on). Then, on traffic_15: WaitForSingleObject from RAGE's
  mutex lock 0x138250 (vehicle destructor 0xdc9750 -> 0x388070 and the physics list removal 0x1047e70), hosted as
  succeed-for-a-handle with unlock 0x1382a0; QueryPerformanceCounter from the timer start 0x12d3c0, 0 on both
  sides; ucrt _stricmp crashed on the replay stack (locale), now liftStricmp on both sides; the lift needed
  __stdio_common_vsprintf (variation names "%s_%03d", liftVsprintf), psraw, the .data function pointer slot
  0x3ed99a0 (icall_sites.py gives it a --site), the ped job 0x94ec30 (call 0x941604, run inline), jump tables
  at 0x94f659 (shufps and a base write between ja and movsxd, a second ja) and 0xe12c06 (a leaf without .pdata,
  so icall_sites gave it a --site; jump tables now win, engine-vehicle's 8337f7dd hunk), and the qsort
  comparator 0x10e0de0. The traffic_15 traces were redone with the TLS replay: the old ones took another path.
  veh_population: original vs recording 36/0, --twice 3/0, --lifted 3/0, engine memory 12/0 on 3798, 4104
  and 4410. ped_population: original vs recording 21/0, --twice 3/0, --lifted 3/1: call 4410 stores the .rdata
  string 0x27fa11d ("Ped") and the translation stored its host copy's address; engine memory 7/0 on 3798 and
  4104, 4410 faulted at 0xa0144000. lift_ai.sh now uses --rdata-global (engine-ambient's option): --lifted 3/0.
  4410's fault: --touched recorded only pages first read by image code, and the original copies through
  ucrtbase's memcpy (0x100f680). It records every page now: engine memory 7/0 on all 3 ped calls.
- 17:30 traffic_16-18 (gta5b): traffic_16's ped_ai hook 0xd67610 had no call in 10 min (deleted). Ambient ped AI is
  0x1b64bf0(ped, dl, dt). traffic_17 clears 150 m of cars at legion before each held pass and holds veh_create
  0xed0680 per pass. The held population calls now create cars (ed0680 in the trace; the translation first stopped
  at the untraced 0xe124ae, then at the comparator 0x1d41ac0). veh_create faulted at 0xed0bbc: its fifth argument
  (a matrix, [rsp+0x28]) was 0 on the zeroed replay stack. The replay copies the recorded stack's argument slots to
  its entry rsp; a raw copy left a live image pointer (rva 0x4357cb0, fault at 0xc44173), so they are rebased.
  veh_create 3/3 run, --twice 3/0, --lifted 3/0 (an --entry of the f03890 lift). traffic_17's ped_ai held calls
  all had dl = 0: 0xd66030 returns before the task tree (577 instructions). The time slice returns `mov al, 1`
  over a shifted field (rdx 0x800001), so the hook's expressions got byte registers and numbers and ped_ai
  records `when dl == 1`. traffic_18: 5505 instructions per held call; original vs recording 6/0, --twice 3/0,
  --lifted 3/0. tse_traffic_host_replay compares heap post dumps the capture holds (input: the memory before the
  call), ped_ai engine memory 2/0 x3; veh_population 12/0 x3, ped_population 7/0 x3 on traffic_17.
- 18:15 relift on main's lift.py (a58256d8): veh_create --lifted 3/0, ped_ai 6/0, 3/0, 3/0, engine 2/0 x3,
  veh_population 36/0, 3/0, 3/0, engine 12/0 x3, ped_population 21/0, 3/0, 3/0, engine 7/0 x3, veh_ai --lifted
  392/0. Driving controls: every veh_ai trace since traffic_9 reaches 0xfabab0, 0xf79a50, 0xfabbd0, 0xfac350, so
  they were already translated. traffic_19 holds 0xf79a50 (veh_controls, sample 7) on its job worker. The queue
  item rdx is in .data (0x4440860): the replays rebase register arguments into the image (first run: fault at
  0xf79a7b). Steer/throttle at entry vs after, e.g. 0.1121/0.0330 -> 0.1389/0.0359 (seq 71743). Original vs
  recording 9/0, --twice 3/0, --lifted 3/0, engine memory 3/0 x3.
- 19:00 traffic_19 (all six hooks; its held population calls created no car) reached paths no trace had:
  ped_population 0xd6b2f5, veh_create 0x1395f5, veh_ai 0xcd527e -> 0xfb5760, and ped_ai 0x194a870 calls modff
  (lift.py CRT modff -> liftModff, musl's, against the replay's Wine ucrtbase). Re-lifted with the traffic_19
  traces: veh_population 36/0, 3/0, 3/0, engine 12/0 x3; ped_population 21/0, 3/0, 3/0, engine 7/0 x3; ped_ai
  6/0, 3/0, 3/0, engine 2/0 x3 (23,741 instructions); veh_controls 9/0, 3/0, 3/0, engine 3/0 x3; veh_create
  --twice 3/0, --lifted 3/0; veh_ai --lifted 385/0. traffic_17 stays for the population with creation.
- 20:45 traffic_20 (an ownerless pistol shot into the air before each held pass) reached 1,478 new instructions
  in 31 functions and one new instruction, cvttsd2si (lift.py through simd::cvttsd_si32/64). Re-lifted with the
  traffic_20 traces, all passing on traffic_20, 19 and 17: veh_population 36/0, 3/0, 3/0, engine 12/0 x3;
  ped_population 21/0, 3/0, 3/0, engine 7/0 x3; ped_ai 6/0, 3/0, 3/0, engine 2/0 x3; veh_controls 9/0, 3/0, 3/0,
  engine 3/0 x3; veh_create --lifted 3/0; veh_ai --lifted 394/385/392. Task trees of the held peds
  (data/scratch/engine-traffic/ped_tasks.py, type at task +0x34, subtask +0x20): intel+0x370 -> +0x40 is the
  main tree, e.g. 0x78 > 0xdd wander > 0x23 > 0x26 ambient clips, or 0x78 > 0x76 scenario; +0x388 -> +0x20 the
  motion tree (0x108/0x109 > 0x10c/0x10d). No flee or cower: the shot caused no reaction. One held ped of three was
  the player (CTaskPlayerOnFoot 0x6 > 0xa; [ped+0x10a8] player info, 0 for ambient peds). The hook got a u64
  index term (n*q[expr]); ped_ai records `when dl+1*q[rcx+0x10a8] == 1` (full updates of ambient peds); the
  traffic session's shot is owned by the player ped (traffic_21).
- 22:10 traffic_21 (shot owned by the player ped, ped_ai held on ambient peds only): 2 of 3 held peds run an event
  response tree, 0x160 > 0x1bd > 0xda > 0x23 > 0x26 or 0xda, at intelligence +0x370 -> +0x30. New paths: strstr
  (vcruntime140, unresolved in the replay: exe_strstr), strcmp, vsprintf with a count, and a switch with `mov sil, 1`
  between ja and lea (0x1a678ae; lift.py's jump_table now takes immediate moves there). veh_population --lifted
  differed in 4 w lanes (0x13e9cb6c, 0x30 apart): 0x1354e82's stack vec3 w lane is the stack word ucrtbase's printf
  leaves (0x5e00 in the replay, 0x6fff in the game); the replay runs vsprintf as liftVsprintf on the host stack.
  traffic_21: veh_population 36/0, 3/0, 3/0, engine 12/0 x3; ped_population 21/0, 3/0, 3/0, engine 7/0 x3; ped_ai
  6/0, 3/0, 3/0, engine 2/0 x3; veh_controls 9/0, 3/0, 3/0, engine 3/0 x3; veh_create --lifted 3/0; veh_ai 373/0.
  traffic_19 deleted (covered by 20 and 21).
- 22:45 traffic_22 (no-damage explosion, script fire, player on the road; one held pass each): the held ped AI
  call is the next ambient one, and none of the three held peds reacted. The hook gets `hold <hooks> [path] if
  <expr>` (hold only a call where expr is nonzero). traffic_22 stays for its road pass (drivers braking).
- 23:40 traffic_23 (shot, explosion, fire; ped_ai held `if [[[rcx+0x10a0]+0x370]+0x30]`, the event response slot
  of the intelligence's task trees): all 3 held peds react. Shot: 0x160 event response > 0x1bd threat response
  (state 3); explosion and fire: 0x160 > 0x1bd (6) > 0xda smart flee > 0x23 > 0x26. Their main tree (+0x40) stays
  0x78, the motion tree 0x109 > 0x10d. Every held hook passes (ped_ai 6/0, 3/0, 3/0, engine 2/0 x3; populations,
  veh_controls, veh_create as traffic_21) on the lift before the rebase onto main's lift.py; re-lift running.
  traffic_20 deleted (covered by 21 and 23). Next session traffic_24: aim at a civilian, shoot one in the legs, an
  empty car passing 1.5 m from one (gta_traffic_session.py aim, hit, car).
- 01:20 Traffic in tse_game. Every translation (population, ped AI, vehicle AI, controls, creation) runs on GTA's
  memory: pools (vehicles, peds, tasks, events), model infos with loaded models (CVehicleModelInfo, fragType,
  CPedModelInfo), the population's zone and ped/vehicle sets, path regions, the timers. tse_traffic_host_replay
  gets them from held-call dumps. tse_game has none of it. Option (a): a world snapshot the player's own GTA writes
  once (the hook's dump_memory at Legion, as engine-vehicle's drives do), tse_game maps it with the image and steps
  the translations from it; checked frame by frame against a GTA recording that starts from the same snapshot.
  Option (b): translate GTA's boot (pool setup, archetype/model info registration, model streaming) first; exact
  in the end, but nothing runs until all of it does. Proposed (a) first, with snapshot parts replaced by translated
  init after; decision on the board.
- 01:40 Row 16 (lead 01:19: the snapshot is a test fixture; tse_game builds the state by translated init). GTA's
  gameSkeleton is .data 0x29c7b10: 232 registered systems with init/shutdown functions, init and shutdown modes
  (dependency levels of registry indices) and update modes; engine/tools/gta_skeleton.py prints all of it from a
  dump, the same on traffic_21 and traffic_23 (docs/re-gta/skeleton.md). The traffic translations name 1,759 .data
  globals; 1,367 differ between traffic_23's dump and the exe file (455 heap pointers, 87 image pointers, 825
  values): the state the game wrote. No RTTI in the Enhanced exe. Pools: {vtable, storage, flags, i32 size, i32
  item size}, e.g. the ped pool 256 x 0x1980 (CPed vtable 0x2703400); vehicles are in another pool kind
  ([[0x435f240]], count +0x10, used bitmap +0x38). Held-call page reads by first reader: vehicle population mostly
  0xeb8fb0 (walks every vehicle), 0xa18de0 (vehicle +0x998 object), 0xf14f70, 0xeb6ea0; ped population 0xd6c570.
  Next: which init writes which of the 1,367 globals (session init, type 8, reruns at a session start and can be
  held; types 1/2/4 run at boot, maybe before the hook can install), and the data files the model infos, handling,
  pop groups and zones come from.
- 02:05 Boot-time init capture. The hook's control channel runs from DLL load, before the TLS stubs decrypt the
  code; code hooks only work after that. engine/tools/traffic/gta_init_session.py boots, polls `peek img+0xf02370 16`
  until it equals GTA5_Enhanced.dump.exe, loads gta-re/hook/specs/init.spec (gta_skeleton.py --spec: one regs hook
  on each of the 173 distinct registered init functions; 2-byte jmp stubs 0x116ed70/0x1bcec50 and null inits left
  out) and records until free roam: which inits run after the hook is in, in which order, with which type (ecx).
  Queued on gta5b as init_1 after traffic_24. CVehiclePopulation init 0xf02370 switches on the type: 1 (tables,
  0xf01c20, 0xf02040), 4, 8 (0xe14660, resets the population state). The engine reads game data only through the
  importer (StoryMode.cs -> cache), so translated init gets its files from the cache, not through GTA's fiDevice.
- 02:45 init_1 (173 hooks incl. the shared stub 0x1f90) and init_2 (172) both died at story load with no hook
  FATAL; the recorder buffers 4 MB, so init_2's file was empty. No jump lands inside a hooked prologue (scan of all
  rel32 call/jmp/jcc targets). init_3 with only the 16 traffic systems ran to free roam: all their init calls,
  types 1/2/4/8, recorded after the hook loaded 4 s into the game (docs/re-gta/skeleton.md). Data files are not named
  in the exe; they come through the data file manager. fiDevice::GetDevice 0x10caf0 sees every path:
  gta-re/hook/specs/files.spec; init_4 records it with the init hooks. Traffic_24 (aim, hit, car): ped_ai trees
  aim 0x59 > 0xe1 > 0x23 > 0xf (new), hit 0x160 > 0x1bd, car 0x160 > 0x1bd > 0xda > 0x23 > 0x26.
- 03:05 init_4 (gta5b 02:53-02:57): init.spec + files.spec (GetDevice 0x10caf0 with path and stack). 58k opens in
  the recording (mostly audio .awc and .rpf during play); the traffic data files and the init call each one is
  loaded in are in docs/re-gta/skeleton.md. handling.meta + VehicleaiHandlingInfo.meta load inside CHandlingDataMgr
  type 2 (parser 0x1275a40), popgroups.ymt/popcycle.dat/zonebind.ymt inside CPopCycle type 4, vehiclepopulation.xml +
  cargens.meta inside CVehiclePopulation type 8; vehicles.meta, peds.ymt, carcols.ymt, carvariations.ymt, the zone
  IPLs, mapzones.xml, junctions.pso and pathzones.xml are loaded between the inits by other loaders. Report:
  gta_init_session.py --report init_4.

## 2026-10-03 (consolidated world owner)

- Inherited traffic branches are already on main after rebase; no unique commit
  was dropped. Shared f7cbdb7e traffic_22/23/24: 45 held calls, 216 original/game
  checks, 45 original/original checks, 45 port/original checks, zero mismatches.
  Population/ped AI/controls engine-memory checks pass 36 calls/216 checks;
  vehicle creation lacked host dispatch on nine calls. The mistakenly requested
  held veh_ai hook has no captures in these sessions and is excluded from evidence.
- Found verify_held.sh swallowed capture/host nonzero exits and empty hooks. It
  now propagates failures, retains complete host logs, rejects missing captures,
  pins the build path and obeys root/active-owner STOP. Regression fixture 6/6
  PASS (success, original mismatch, host failure, capture failure, missing hook,
  root STOP): data/scratch/engine-traffic/held-runner-check.log.
- Added exact existing VehicleCreate/VehicleAIStep dispatch to engine-memory
  replay; VehicleCreate also checks its returned vehicle against recorded RAX.
  Shared build and nine creation calls remain pending; no verified claim.
- Shared 3be2c602 creation checks reach all nine calls: eight returned vehicle
  checks pass; traffic_22 seq508 faults in c44040 reading its matrix. Cause is the
  typed fifth stack argument: its recorded image pointer was relocated by the
  capture, then raw pre-stack restoration overwrote it. Relocate only the known
  Matrix* at entry rsp+0x28 after restoration; no broad pointer guessing.
- Added replay-binary path validation before writing build provenance, after my
  first creation runner used an incorrect full directory name and exited127.
  The corrected runner resolves the commit from git. Full final recheck pending.

- Final shared a3f6bb6e creation recheck: all nine held calls PASS on engine
  memory (nine returned-vehicle RAX checks); original/original and port/original
  each pass nine full-state comparisons. All three session runners exit0.
  Together with f7cbdb7e's unchanged four hooks: 45 held calls, 216 original/game
  checks, 45 original/original and 45 port/original checks, 225 engine-memory
  output checks, zero compared mismatches. Recorded-only and port-only writes
  remain reported separately; return equality does not prove placed model assets.
  Evidence: data/scratch/engine-traffic/shared-{held,create-relocated}.log and
  traffic_{22,23,24}/held-check/build.txt with per-call host logs. Runtime
  integration still needs boot-created pools/models/world state.
