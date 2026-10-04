# GTA V ambient traffic: tasks and population — GTA5_Enhanced

RVAs are from `data/gta-re/GTA5_Enhanced.dump.exe`. The exe has no RTTI. Class names come from FiveM's
`gta_vtables.h` list, matched by task type, constructor shape and the natives that create them.

## Task chain of an ambient driver

Every task class here derives from rage aiTask. Fields at +0x10 (ped or vehicle), +0x20 (subtask), +0x34 (u16
type), +0x36/+0x37 (FSM state, current/previous). vf20 (+0xa0) is UpdateFSM(task, state, event); event 0 is
OnEnter and event 1 is OnUpdate.

| task | type | vtable | size | constructor / creator |
|---|---|---|---|---|
| CTaskCarDrive (ped) | 0x9d | 0x26aa370 | 0x100 | 0x164a620(task, vehicle, speed, drivingStyle, b). Builds the vehicle task at +0xe0 through 0xf6f030 |
| CTaskCarDriveWander (ped) | 0x97 | 0x26aa5a0 | 0x100 | 0x164b900. Created by TASK_VEHICLE_DRIVE_WANDER (0x225ce50), with speed clamped to 175 |
| CTaskVehicleCruiseNew | 0x1d3 | 0x2648950 | 0x5f0 | 0xf6f030(vehicle, missionParams, b) when vehicle +0xc28 != 0xd |
| CTaskVehicleCruiseBoat | 0x1d4 | 0x2648f40 | 0x110 | 0xf6f030 when vehicle +0xc28 == 0xd |
| CTaskVehicleGoToPointWithAvoidanceAutomobile | 0x1cc | 0x264ae10 | 0x1b0 | built in cruise state 2 OnEnter (0xf87fb0). Its base type 0x1c5 is overwritten |
| (child of 0x1cc, probably CTaskVehicleGoToPointAutomobile) | 0x1cb | 0x264b0c0 | 0x110 | built in 0x1cc state 0 OnEnter (0xf96a10) |
| (task 0x1d9) | 0x1d9 | 0x264a300 | 0x120 | 0xf6d640. CTaskCarDrive uses it when the vehicle is type 8, 9 or 1 (with 0xe3c550) |

- Vehicle mission base constructor (CTaskVehicleMissionBase): 0xf7cb90(task, sVehicleMissionParams*).
- The params block holds:
  - +0x20: f32, 1.0 by default
  - +0x24: driving style flags
  - +0x28: target arrive distance, 4.0
  - +0x2c: cruise speed
- Task field +0xb4 (u32) is the driving flags. Bit 10 selects the "use the front of the vehicle" position helper
  0x16194e0(out, vehicle, bit10, b).

### CTaskVehicleCruiseNew (vtable 0x2648950)

- UpdateFSM 0xf87540. State handlers (OnEnter / OnUpdate):
  - 0: 0xf87830 / 0xf87c30. Starts the route search into the node list at +0x108 via 0x161b5b0.
  - 2 (cruising): 0xf87fb0 / inline. OnEnter creates the 0x1cc subtask. OnUpdate:
    - target coords and speed via 0xf8b570
    - follow-route helper at +0x598 (0x1626e40, 0x1626fa0, 0x1627080, 0x1620950, 0x1620910)
  - 3: 0xf89030 / 0xf89180
  - 4: 0xf89710 / 0xf89850
  - 5: 0xf89950 / 0xf89b30
  - 6: 0xf89d00 / 0xf89e10
  - 7: 0xf89e50 / 0xf89fa0
  - 8: 0xf8a090 / 0xf8a1f0
  - 9: 0xf8a220 / 0xf8a370
  - 10: 0xf8a440 / 0xf8a550
  - 11: 0xf8a5b0
- Members:
  - +0x108: node list, 0x160 bytes, constructor 0x1619eb0.
  - +0x120: follow-route helper. 0x1621d30 builds it from the node list.
  - +0x580: 0x16367c0 object; 0x1636810 is called on it in state 2.
  - +0x5b8: f32 current target speed.
  - +0x5c0: f32, 20.0.
  - +0x5d0: timer, game time + 3000.
- 0xf86ae0(task, lane, b, b): changes the target lane in the node list, then rebuilds the follow-route helper.
- Game timer: u32 at 0x2e97268 (ms).

### Controls: CTaskVehicleGoToPointAutomobile (0x1cb), ported

The task's OnUpdate does no work itself (0xfabab0). It queues {task, vehicle, dt = 0x42f3950} into a batch
(header 0x4440828, items 0x4440830, count 0x4443830). 0xf7a350 runs all four task batches; 0xf798b0 runs this one
through the job 0xf79a40, which jumps to 0xf79a50.

- 0xf79a50 (step). It computes the heading error to the target (+0xa0/+0xa4) with two atan2f calls, from the
  forward vector of the matrix at [vehicle+0xc10 ... +0x180]. Flag +0xb4 0x400 means drive in reverse: the
  forward vector and the angle are negated and the cruise speed (+0xbc) is used as -|cs|.
  - Drift correction when the driver's +0x14c8 has bit 18 or 27: angle += dot(v, right) / (|dot(v, fwd)| + 1)
    * -0.4.
  - It calls 0xfabbd0 and then 0xfac350.
  - It can force the handbrake for a sharp turn: when +0x104 is set and (speed² > 400 and |a| > 0.7, or
    speed² > 100 and |a| > pi/2).
  - Bikes (type 1) also run a lean PID on intelligence +0x9fc..+0xa14 and write vehicle +0x1f78/+0x1f84.
- 0xfabbd0 (CalculateControls):
  - Steering limit = min(0.7, 0.9 - s/60), or 0.2 when s > 42, where s is the speed of intelligence +0x8c0.
  - Throttle and brake come from the cruise speed minus the forward speed, with gains 0.125-0.5 that depend on
    the speed band and pitch factors from forward.z.
  - The traction factor is smoothed into task +0x100. It comes from the largest wheel +0x1b8 among the wheels
    that touch the ground.
- 0xfac350 (HumaniseControls):
  - Rate limits: steer 2/s (0.5/s below 0.1 m/s), brake 1/s down and 10/s up, throttle 10/s down and 1/s up.
  - Throttle cap = 0.4 + 0.6 x driver ability, plus 4 x max(0, forward.z), at most 0.99. Ability comes from
    the ped personality range (table [0x471d3d8], stride 0xb8, +0x7a/+0x7b) or from the vehicle seed.
  - It calls SwitchEngineOn 0xe0b060(vehicle, 0, 1, 0), then writes the vehicle controls: +0x9dc steer,
    +0x9e4 throttle, +0x9e8 brake, +0x9ec handbrake (+0x9f0 = game time when it goes on).
- Vehicle +0xb60 is the velocity. Its w lane (+0xb6c) is sqrt(x² + y²), written with it.
- The AI step's traces reach these three since traffic_9 (through the drain), so they are in its translation. In
  the game the drain gives the queue to job workers; traffic_19 holds a worker in 0xf79a50 (hook veh_controls, the
  queue item in .data, so the replays rebase register arguments into the image): the steer and throttle change in
  each held call, original vs recording 9/0, --lifted 3/0, engine memory 3/0 on each of the 3 calls
  (`tse::traffic::VehicleControls`, a second entry of the drain's translation).

### Route search: CPathNodeRouteSearchHelper (vtable 0x26a9550, 0x160 bytes)

The cruise task's node list (+0x108) is this helper. Construct 0x1619eb0, start 0x161b5b0(h, start, target, dir,
vel, flags, preferred list), run 0x16150f0 (up to 30 FSM steps, UpdateFSM 0x1619fd0 acts on event 1 only). They
run inside the AI step's translation (`engine/src/traffic/lifted/dd2140.inc`). The hand port of the wander and
its oracle (1M searches, 0 mismatches) are removed; the notes below are what the port found.

- Node list (+0x74 preferred, +0xe8 result): 14 entries {u32 node, s16 link (absolute index in the node's region
  link array), s8 lane, pad}, +0x70 s16 target index, +0x72 dirty byte (set on every write).
- States: 0 start (0x161a0d0); 1/2 start link (0x161a290, FindNodePairToMatchVehicle via 0xf78010, hint link
  [0x442bd74] = none in the dump); 3 wander fill (0x161a390, flags bit 3); 4 route to the target (0x161ae70, not
  ported); 5 done (result = entries before the first empty one); 6 failed. A failed start search multiplies the
  radius (+0x10) by +0x60 (2.0), at most 1e8, and the next search tries again from there.
- Wander 0x161a390: entries 2..13, each from the two before it by NextNode 0x161b940 (flags & 0x200080: 0x161faf0
  instead, not ported). Lanes: a link that gains lanes picks (cur + rand/32767) / oldLanes x newLanes; at
  junction nodes (link count > 2) a right turn from the outer lane goes to the outer lane and a left turn from lane
  0 stays in lane 0. Junction nodes of special type 1 or 2 are recorded in CPathFind +0x4be8 with the game time
  (+0x4c68), 32 slots, oldest replaced (0xf633d0).
- Visibility bias: when the player is more than 500 m from (1783, 3773, 32) or byte 0x29cb211 is set, the search
  gets a direction to the player (or to node [0x43ddb00] when [0x43ddf10] > 0). With MWC u > 0.5 and camera frame
  +0x1c == 0, links whose next node sphere (r 1) is off screen (0x160e10) are scored by the lane direction's dot
  with it, and the best one is preferred. This steers traffic toward the player.
- NextNode 0x161b940: link order from rand() % count and one rand() bit (direction). Pass 1 classifies each link
  by turn (normalised 2D cross and dot of P->C, C->N; dot > 0.62 straight, else cross > 0 left (4) or right
  (2), dot < -0.3 sharp) and filters (link +6 bit 1, switched-off nodes, +0x20 bit 3 vs flags 0x200, flags
  0x40000 type-19 nodes, the merge link 0x161f6c0 with flags 0x1100, StoppedVehicleOnLink 0x161e560 for nodes with
  +0x20 bit 8). Of several straight links, all but the one with the smallest |cross| become turns. Pass 2 takes the
  first link whose class is allowed (lane 0 may turn left, the outer lane right, flags 0x100 straight only) and
  that 0x161da80 accepts. On a junction with turn lanes it waits for the link that matches the lane (taken at once
  only if (laneCount differs or not outer lane) and (lane < straight lanes) == (link is the straight one)).
  Fallbacks F1-F7 relax the rules. Ghidra misgroups that condition; the asm at 0x161cfe3 is the reference.
- StoppedVehicleOnLink 0x161e560: segment from node N to its other neighbour against the vehicle pool
  [[0x435f240]] (+0x10 count, +0x38 used bitset, +8 slot pointers, +0x20 stride): any vehicle slower than 0.25
  (+0xb6c) whose box (vf 0x1c8/0x1d0 +-0.5 m, matrix +0x60) the segment touches (separating axis test).
- Inputs besides the graph: CRT rand(), MWC 0x286ad30, player ped [[0x434a958]+8]+0x90, the static bias point
  0x47b4150 (thread-safe static), timer 0x2e97268.

### Ambient behaviour pick (0x164b9d0, CTaskCarDriveWander)

- RNG: multiply-with-carry at 0x286ad30, multiplier 0x5cdcfaa7. index = (state & 0x7fffffff) % n.
- It chooses among 5, 6 and 7 (writes ped intelligence +0xb54/+0xb58, vehicle +0x96a bits).

## Vehicle fields read by these tasks

| off | meaning |
|---|---|
| +0x180 | pointer to a matrix (+0x30 = position) |
| +0x960 | CHandlingData* (+0x140 read as a speed by CTaskCarDrive: 0.9 x, min 40) |
| +0xc10 | CVehicleIntelligence* (+0x7c8 task manager, +0x8c8/+0x8d0 the cruise task's pointers, +0x9ae) |
| +0xc28 | vehicle type (0xd boat; 8, 9 and 1 take another path in CTaskCarDrive) |
| +0xb60..0xb6c | 16 bytes passed to the route search |
| +0x13d4..+0x13e0 | a pending node and lane (consumed by cruise OnEnter state 0) |

## Ped AI (0x1b64bf0)

- An ambient ped's AI runs in 0x1b64bf0(ped, dl full update, xmm2 dt), from CPed vf +0x1e8 0x1b654f0 (at 0x1b656bd;
  dl = the time slice 0xd67680(ped), dt [0x247b360]) and from 0x1b80e70's tail jump 0x1b80f32 (dl = 1, or the time
  slice; dt 0). 0x1b80e70's other branch, through 0xd67610(intelligence, dl), had no call in 10 min of traffic_16.
- 0x1b64bf0 runs 0x1b80710(ped, 1) and the intelligence (ped +0x10a0; intelligence +0x358 is the ped) update
  0xd65400(intelligence, dl, dt) -> 0xd66030. With dl = 0, 0xd66030 returns before the task tree (577 instructions
  in traffic_17). With dl = 1 it runs the task tree 0xcd46e0 (the vehicle AI's too) on the task manager at
  intelligence +0x368 (5505 instructions in traffic_18). The time slice returns `mov al, 1` over a shifted field, so
  only dl is meaningful. The hook selects full updates of ambient peds with `when dl+1*q[rcx+0x10a8] == 1`
  (ped +0x10a8 is the player info, 0 for every ped but the player).
- Task trees (task: +0x10 ped, +0x18 parent, +0x20 subtask, +0x34 u16 type): [intelligence +0x370] holds the
  primary trees by priority, +0x30 the event response and +0x40 the default; [+0x380] +0x28/+0x30 the secondary
  trees, [+0x388] +0x20 the motion tree. Held calls: default 0x78 > 0xdd (wander) > 0x23 > 0x26 (ambient clips),
  or 0x78 > 0x76 (scenario); the player's 0x6 > 0xa. After a pistol shot owned by the player (traffic_21) the
  event response tree is 0x160 > 0x1bd > 0xda > 0x23 > 0x26, or 0xda alone (smart flee, next to wander 0xdd).
  traffic_23 holds only peds with an event response tree: about 1 s after a shot 0x160 > 0x1bd (state 3), after
  a no-damage explosion and a script fire 0x160 > 0x1bd (state 6) > 0xda > 0x23 > 0x26; the default tree stays.
- 0xd67680 time-slices peds: it refuses when ped +0x1128 bit 6 is clear or one of +0x14c0 bit 5, +0x14b1 bit 2,
  +0x14a6 bit 1 is set, and otherwise needs the ped's address inside this frame's range [0x4353a90, 0x4353a98] (the
  range may wrap; byte 0x4353aa0) and ped +0x1098 << 18 >= 0x20000000.

## Population (0xf03890 vehicles, 0xd6a9d0 peds)

- 0xf03890, the vehicle population process, runs once per frame from the update-list runner 0x15c260. When the
  population job's status word (.data 0x43df970) is 0, it calls 0xf07670 (at 0xf0391e and 0xf03f2a). 0xf07670
  fills the job's input at .data 0x43df780 (frame counter 0x2e9722c to +0x58, positions and radii from the camera
  and player), sets the job record 0x43df830 {+0 input 0x43df780, +8 0x439d940, +0x10 status 0x43df970, +0x60
  function 0xf02a30} and the status to 1, then tail-jumps to the job enqueue 0x141f70.
- The job worker 0x1427f0 pops a record and calls [job+0x60](job). +0x50/+0x58 are dependencies (counter at
  +0x68), +0x6e bit 0 gives the job a stack buffer at [job]. +0x92 is the queue (0x6008-byte queues at 0x2e70f00).
- The world control pass 0xc50bf0 calls 0xf03510, which yields (0x1387e0) until the status is 0 and then uses the
  results (0xf03640). Runtime enqueue/wait dispatch through required full-register native services;
  only recording fixtures execute workers inline. PopulationJob exposes the existing worker bodies.
  Boot-created jobs, retained inputs/results, counters and TLS remain required.
- 0x2e9722c is a global frame counter (code tests its low bits: `& 3` to `& 0x7f`).
- Each call adds min(time step 0x2e97274, 0x286ba64) * rate (u32 [0x28cadb4] * [0x28cadb8], 25 * 1 in traffic_12)
  to the accumulator 0x43df980 (0xf03da8). 0xf07240, called at 0xf03ed7 with 0x439d870/0x439d890, writes the
  population focus 0x439d8f0 (0x13b9130), which 0xf07670 copies into the input (+0x10 from 0x439d908, +0x20 from
  0x439d900).
- Historical traffic_12/14/21 figures below describe recording fixtures, not a live boot/world proof.
  Exact checks need the memory at the call's entry. The traffic session holds population calls with a memory path
  (hook `hold <hook> <path>`: the held thread dumps the memory, all other threads suspended, before the hold
  replies) and releases each hold before `rec_stop`, so each held call has its post dumps. `tse_traffic_replay
  --held` runs each held call on its own dump. traffic_12 call 3582: original vs recording 2/0. The only
  one-sided word is the job status +0x970: 1 in the game (job still on a worker at the post dump), 0 in the replay
  (the job runs inline).
- The job's results, which 0xf03640 reads (count 0x439d940, 0x3c-byte entries from 0x439d980), are dumped by the hook
  `veh_population_results` when the main thread consumes them. traffic_14: equal to the inline job's on all 3 held
  calls.
- Creation and deletion run in the population call. Vehicles: 0xf040cf -> 0xf06c10 -> 0xf09550 and 0xf04080 ->
  0xe121a0 -> 0xe12410 call the factory 0xed0680 (traffic_15: 228 and 69 of 298). The factory's fifth argument, a matrix, is on the
  stack, so the replay copies the recorded stack's argument slots (rebased) to its entry rsp. The ped factory's create (0xd4f6c8 in 0xd4f030) frees through
  the thread's current allocator, the vtable at TLS +0x5c0 (0x18d0; TLS block `[teb+0x58]+8*w[img+0x2e97518]`, flag
  +0x638), so the population hooks dump `tls_block` and the replays point every TLS slot at the game thread's block.
  A vehicle's destructor (0xdc9750, vtable 0x2641f60) takes the mutex [0x2fbc258] (0x388070) and the physics
  process list's mutex [0x4469698] (0x1047e70, list 0x44696a0, count 0x44696a8) through RAGE's lock 0x138250
  (WaitForSingleObject INFINITE) and unlock 0x1382a0 (ReleaseMutex). Runtime retains actual lock providers;
  the single-thread recording fixture controls those services explicitly. Ped creation formats variation names (`%s_%03d`, `%s_diff_%03d_%c`, sprintf 0x1c9a0), compares names
  with _stricmp (0x15c5dff) and starts a timer 0x12d3c0 (QueryPerformanceCounter) in the job 0x94ec30, which the
  ped population enqueues (call at 0x941604) through the required job provider, like 0xf02a30.
- The CRT the population reaches: strstr (vcruntime140, 0x134df54), strcmp (from 0x247a2f0) and
  __stdio_common_vsprintf with a count (snprintf into 0x20 bytes), translated as liftStrstr, liftStrcmp and
  liftVsprintf. One word is the CRT's stack residue: 0x1354e82 passes 0x1a75d70 a vec3 at rsp+0x40 whose w lane
  (rsp+0x4c, never written) it copies into the vehicle's records (e.g. +0xc of 0x13e9cb60, 4 records 0x30 apart).
  In the game that word is 0x6fff, the high half of a return address of Wine's ucrtbase printf (its memmove/memset
  calls); the translation leaves its own stack there. The replay runs vsprintf as liftVsprintf on the host stack, so
  both sides agree; against the game this w lane differs (traffic_21).
