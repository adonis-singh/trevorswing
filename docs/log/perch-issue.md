# perch-issue: HeroPerchTargeting sweep issue and target change update

## Handoff

State (10-01 05:50): perch targeting ported and host-verified; the ZipToPointLaunch driver side (claimed from
launch-port at 04:03) is ported and tested; wall crawl in progress (Move motion, batch and phase B ported,
oracle and replay tested).
- Perch port: `port/launch/issue.cpp`, `port/include/msm2/launch_issue.h`: 0x10c0f70 IssueSweeps and helpers
  (0x1457040, 0x1458040, 0x10bf850, 0x10c1e40, 0xf97c90, 0x1457130/0x1457440/0x1457590/0x14578a0), 0x10c5520
  UpdateTargetChange, ResolveFrame (0x10be6c0), 0x10c5a60 SetupTargeting, 0x10c00d0 MarkupCandidates,
  SetupFrame (0x10be790), IssueFrame (0x10be550), PerchTargetingFrame over a PerchWorld.
- Oracle `launch_issue_oracle`: all 0 mismatches. Recorded on dev/perch-issue-1 (list data/scratch/perch-issue/
  dev1.txt): launch_issue 11,131,545 checks, launch_frame 13,242,752, zip_ctxnum 17,625, all 0 mismatches.
  perch_issue.spec is in testset/ (02d5e04) for the next re-record.
- Frame order: [TM resolve] update, LedgePathHunter update (0xfa24f0), setup, TM resolve, issue. Only
  +0xf98 LockDelay / +0xf9c Lock are written outside the chain (the launch state).
- Host `gta/plugin/src/msm2host/perch.{h,cpp}`: HostPerch::frame (resolve, hunter, setup, issue),
  resolvedTarget(frame) for HostLaunch, targeting() for the lock writes. STAND-INs in perch.h. Tuning
  data/gta/tuning/perch.tpt from dev/perch-issue-2 (`gta/plugin/tools/perch_tuning.py <out> <session>`);
  `perch_host` 1,294 of 1,294 LS scenarios get a target, deterministic.
- Range/angle lookup 0x107d590/0x107d480: override list [cfg+0x48]+0x530, region actors (none in LS),
  default list +0x510; entry with +8 == mode, else the last mode-0 entry. 1,844 of 1,844 recorded calls match.
- 0x11414b0 numeric part (zip-port's file): ContextHead/ContextTail in port/zip/webzip_context.cpp,
  tests/zip/zip_ctxnum_test.cpp. c1c0 false, floor -1e30 / id 0, lock true. XZ->3D blend weight 0 always.
- Driver side, all ported (`port/launch/driver.cpp`, `port/include/msm2/launch_driver.h`, the driver struct is
  launch-port's `ZipToPointLaunchLocal` in launch.h): CheckExits (CheckTransitions 0x13a5ae0 up to the launch
  jump block), PathBlocked 0x13aa810, BatchB 0x13a8b30 (dodge sphere, Update 0x13aa320, PathClear 0x13a9b50,
  AimOffset 0x13a8810, camera request), ExitProbe 0x13ab030, UpdateSounds 0x13aae70, UpdateFade 0x13abba0,
  OnExit 0x13a6ba0 behind ExitFx. Engine work goes through ExitQueries/BatchQueries/ProbeQueries/DriverFx/ExitFx.
- `launch_driver` (tests/launch/driver_test.cpp) on dev/perch-issue-3 (list data/scratch/perch-issue/dev3.txt):
  165,293 checks, 0 mismatches (141 checks, updates, batch B, sound updates; 88 fades; 23 exit probes).
  `launch_driver_oracle` (tests/launch/driver_oracle.cpp, needs the game exe): AimOffset 2M, PathClear,
  ExitProbe, OnExit 200k each, 0 mismatches. The OnExit oracle logs every patched engine call on both sides.
  launch_driver.spec is in testset/ (b4abf76) for the next re-record.
- Commits: 45f5860 exits, b4abf76 batch B/Update/spec, f2d76b4 path clear + oracle, 72116ed + f9a1fb4 exit
  probe, 51e4078 sounds/fade, d90788e OnExit.
- Git trap: `git commit -- <path>` commits the working tree file. For files with others' uncommitted edits
  (launch.h, PENDING.md) hash-object a patched HEAD copy, `git update-index --cacheinfo`, plain `git commit`.
- Build: when msm2port does not build because of someone else's file, build the test object with ninja and
  link it by hand against build/port/libmsm2port.a and build/tests/libtsrec.a (data/tmp/pi/).

- Wall crawl (claimed 04:40; swing-port keeps the wall run states, attach-port WallContourProbe/WallHunter):
  survey and per-frame notes in docs/re/abilities/wall-crawl.md. Ported: Move motion 0x13eb1f0 with
  0x13eec30, 0x13ef150, 0x13edb70, 0x13ed250 (`port/wallcrawl/move.cpp`, `msm2/wallcrawl.h`: MoveLocal layout,
  MoveEnv memory, MoveWorld calls). `wallcrawl_move_oracle` (tests/wallcrawl/move_oracle.cpp): 1M cases,
  0 mismatches. Commit 475f31b (with harness/hook/specs/testset/wallcrawl.spec).
- Move batch 0x13ee5e0 (vf28 Clip, vf29 Displace, speed modes, 7 message fields) in `port/wallcrawl/frame.cpp`
  (0193a3a); phase B 0x13dca40 (vf23 wall matrix, look message/target, vf20 camera fade) as templates in
  `port/wallcrawl/base.h` for every crawl Local (24f7735). The oracle runs 0x13ee5e0 then 0x13dca40:
  1M cases, 0 mismatches; mutation scripts data/scratch/perch-issue/mutate_{frame,base}.py.
- `wallcrawl_move_replay` (tests/wallcrawl/move_replay.cpp) on dev/wallcrawl-3: 13 batches, 775 checks, 0
  mismatches. The camera component's vf+0x80 is 0x1059030 while crawling; the send runs handlers that call
  0x3093b20 again (the replay cuts the hook queues at the send).
- Recordings: dev/wallcrawl-3 (zip_wall.pad, data/tmp/rec_wc3.sh) has the batch answer hooks; phase B answer
  hooks (TimeSinceMessage, TimeInState, bones, fade notify, look target) are not in the spec yet.
- Private build dir data/scratch/perch-issue/build (the shared build/ is often mid-write by others).

- Base motion 0x13dbf30 and phase B moved to `port/wallcrawl/base.cpp` (1b12bcd); Move CheckTransitions
  0x13ea460 with vf21 contacts, 0x13dc960 Upright and 0x13ee1f0 EdgeTurn in `port/wallcrawl/check.cpp`. The
  oracle runs it last with a fake HeroTransitionManager vtable (answers by call index): 1M cases, 0 mismatches;
  mutations mutate_check.py 33/35 (two sum reassociations that only matter within one ulp of a threshold).
  The actor-less 0x378800 static needs a TEB TLS block in the oracle (epoch at +0x160).

- Move OnEnter 0x13e9ff0 with base OnEnter 0x13dbc90, vf26 0x13eae80 and clip setup 0x13ed5f0 in
  `port/wallcrawl/enter.cpp`; oracle stage 5 (cases with the object): 625k cases, 0 mismatches;
  mutate_enter.py 30/31.
- Move OnExit 0x13eadf0 with base OnExit 0x13dbd60 in `port/wallcrawl/exit.cpp`; oracle stage 6: 1M cases,
  0 mismatches; mutate_exit.py 13/13. OnExit's next argument is a ClassInfo (names via
  `re/classinfo.py -r`).

- Base activation vf10 0x13dbb10 and the Idle state (port/wallcrawl/idle.cpp, IdleCheckTransitions in
  check.cpp): oracle stage 7 on the same driver with an Idle vtable, 1M cases, 0 mismatches; mutate_idle.py
  32/39 (7 equivalent or NaN-only). EdgeTurn now takes (m, stickAng, limitDeg, flip); Tm68/Tm570/Tm113bab0
  take their varying arguments. The Move port's "+0x118 object" is HeroCameraManager [cache+0x108].

Entry (731da78): TransitionWallCrawlEnter 0x1122ad0, air entry 0x112bed0 (the host's Tm658 stub), history check
  0x1138ab0 in port/wallcrawl/entry.cpp, API msm2/wallcrawl_entry.h. tests/wallcrawl/entry_oracle.cpp: 1M cases,
  0 mismatches, 376 MB (not a heavy.sh job); mutate_entry.py 51/55. Build in my own tree
  data/scratch/perch-issue/build (the shared build/ hit a ninja dyndep assertion at 07:0x).

Enter state (40fdbc0): shared HeroStateWallCrawlEnter (OnEnter 0x13e0cd0, setup 0x13e15e0, motion 0x13e2380,
  refresh, OnExit 0x13e1110) and EnterLocal (0x13e2960/0x13e2ac0/0x13e38e0/0x13e2f70/0x13e2db0) in
  port/wallcrawl/enterstate.cpp, API msm2/wallcrawl_enterstate.h (EnterWorld). tests/wallcrawl/
  enterstate_oracle.cpp: 1M cases (seed 7), 11.49M steps, 0 mismatches, ~17 s, small. Exact-boundary inputs
  (|A.y . N| = 0.25, Norm(N).y near 0.25/0.7071, t1 - t0 = 1e-4) found a typo in the 0.7071 double; fixed.
  mutate_enterstate.py 107/112, the 5 misses are equivalent (dead store, NaN-only sum order, sign is +-1,
  Sat after a clamped acos, a double threshold with no float between). The oracle must call the startup
  initialisers 0x294f60/0x294fa0 (identity 0xa019950/0xa019980 are partly zero in the file).
  MulMat3 0x8a2460 strict order (NaN payloads): camera::MulMat3 in port/camera/turn.cpp changed with
  camera-port's OK (52e3b1b); camera_integrate/mods/turn 0 mismatches on the test set.

Mover processor surface (f7234f1): MoveProcessorGroundWallCrawl vf0 tail, IssueProbes 0x152db90, collect
  0x152e1b0, cylinder normal 0x152e590 in port/wallcrawl/surface.cpp (SurfaceWorld). Oracle
  tests/wallcrawl/surface_oracle.cpp 500k cases 0 mismatches (25 s); mutate_surface.py 59/69, misses
  equivalent. The parent MoveProcessorGroundStandard is not ported (host moves the ped).
  attach-port ports the hunter crawl test 0xf5fd80 (crawl_surface_test in msm2/wallhunter.h).

ToJump state: shared HeroStateWallCrawlToJump (OnEnter 0x1400760, setup 0x1400e00, motion 0x1401800, refresh
  batch 0x1400c70, vf16 0x14009b0, OnExit 0x1400a10) and ToJumpLocal (0x1401e30/0x1401fc0/0x1402060) in
  port/wallcrawl/tojump.cpp (ToJumpWorld). The class name string follows its own vtable, so 0x1400760 is ToJump
  (not ToFall). Oracle tests/wallcrawl/tojump_oracle.cpp 1M cases (seed 7), 9.60M steps, 0 mismatches, ~11 s.
  mutate_tojump.py 82/92, misses equivalent; NaN-pair inputs and an exact -0.7 dot were needed for 7 of them.

ToFall state (43b8c40): shared HeroStateWallCrawlToFall (OnEnter 0x13fe370, setup 0x13fea10, motion 0x13ff8c0,
  vf16 0x13fe5c0, OnExit 0x13fe630) and ToFallLocal (0x13fffa0/0x1400170/0x1400350) in port/wallcrawl/tofall.cpp;
  the code shared with ToJump moved to port/wallcrawl/exit_common.h (ExitWorld). Oracle
  tests/wallcrawl/tofall_oracle.cpp 1M cases (seed 11), 0 mismatches, ~9 s. mutate_tofall.py 87/110, misses
  equivalent. The pull-back branch boundary (dd = 0) needed an end point mirrored about the actor with a
  three-term sum: fl(fl(fl(a+b) - b) + b) == fl(a+b) for floats a, b, so a two-term end point never shows it.

ToStand state (3bcbda4): shared HeroStateWallCrawlToStand (OnEnter 0x1402360, setup 0x1402960, motion 0x1402ff0,
  refresh batch 0x14027c0, vf16 0x1402690, vf20 0x14026c0, OnExit 0x14025c0) and ToStandLocal
  (0x1403620/0x1403760/0x14036f0) in port/wallcrawl/tostand.cpp (ToStandWorld : ExitWorld). Oracle
  tests/wallcrawl/tostand_oracle.cpp 1M cases (seed 7), 0 mismatches, ~7 s. mutate_tostand.py 74/88, misses
  equivalent. The request carries the ledge point at +0x2c (entity space); who fills it is for the host wiring.

Shared Base and Move (7983487): HeroStateWallCrawlBase (activation 0x13da0d0, OnEnter 0x13da200, OnExit
  0x13da330, crawl leave 0x13da720, IK on/off 0x13db050/0x13daa60) and HeroStateWallCrawlMove (activation
  0x13e8cd0, OnEnter 0x13e8d60, OnExit 0x13e9110, message 0x13e8ff0, clips 0x13e9d90, rate and lean 0x13e9760,
  batch 0x13e92b0) in port/wallcrawl/shared.cpp (SharedWorld). These drive the crawl clip requests, the speed
  and lean graph variables, IK chains, z bias and the exit velocity. Oracle tests/wallcrawl/shared_oracle.cpp
  1M cases (seed 5), 7.43M steps, 0 mismatches, 11 s. mutate_shared.py 64/90; misses are equivalent: constant
  z-bias inputs, commuted ops whose NaN payload is clamped away, the rate spring (the original stores 1e30 and
  then r into +0x1b4, so it always springs r to r with zero velocity), side-sign reassociation (only reachable
  when the angle is already 0).

Shared Idle (e37e4b9): HeroStateWallCrawlIdle activation 0x13e69e0, OnEnter 0x13e6ab0 (rate pick from the
  controller clip, pending/idle clip request, start pose, position constraint), OnExit 0x13e70a0, aim vf23
  0x13e7210 with 0x1459690 (head share after bone 0x78d9813a), pending clip vf27 0x13e73f0, idle motion vf28
  0x13e74d0 (3 snap frames, else root motion through the scaled actor rows plus the 0xf31e30 sweep) in
  shared.cpp. Oracle `wallcrawl_shared_oracle <n> <seed> idle` 1M cases (seed 7), 9.17M steps, 0 mismatches,
  13 s. mutate_idle.py 94/108 after adding NaN controller parameters and a facing that projects to exactly
  zero; the rest are equivalent (|0.5 - v2| can never be exactly 0.1f, tag stores vs the probe call, s.b.inv ==
  Inverse(ent), max operand swaps where minss already removed the NaN, the pitch clamp hidden by the Ramp,
  commuted products, the uninitialised local of the dropped *oPitch = 0). The default constraint position is
  a guarded static (0xac3cc60, -1048576 x3) the oracle seeds; xobj +0x5f must be 0 for the z bias.

Next: Perch, Corner, ToZip, WallRunToWallCrawl/WallCrawlToWallRun, host wiring. Launch driver:
launch-port wires it into HostLaunch and asks me to review.

### 10-01 HTM crawl transitions (claim HostWallCrawl, step 1)

- Ported TransitionWallCrawlIdle 0x1123360, Move 0x1123510, ToJump 0x1125ff0, ToFall 0x1126250 and ToStand
  0x11266f0 (port/wallcrawl/transitions.cpp, msm2/wallcrawl_transitions.h): the slots the crawl states use
  between each other, so the host can run them.
- Oracle `wallcrawl_transitions_oracle`: 1M cases, 0 mismatches (seeds 1 and 7). About 151k Idle, 164k Move,
  95k ToJump, 97k ToFall and 7.4k ToStand requests compared byte for byte.
- Found by the oracle:
  - The default pose 0xa019980 is filled by the startup initialiser 0x294fa0.
  - The body processor gate is `vcomiss 0, f160; jb`, so a NaN +0x160 also refuses.
- Mutations: mutate_transitions.py 82/113. The misses are equivalent (commuted sums and products that only
  differ in NaN payloads, the ToJump Opposed test that the later Across test covers, the ref row that only
  feeds the unused side axis when the ups are parallel) or 1-ulp threshold edges.
- The RNG seed is now hashed. Before, seed k was seed 1's stream shifted by k-1 steps.

Next: HostWallCrawl (gta/plugin/src/msm2host/wallcrawl.{h,cpp}).

### 10-01 HostWallCrawl (de8c34d, headcheck PASS)

- gta/plugin/src/msm2host/wallcrawl.{h,cpp}: the air entry, Enter, Idle, Move, ToJump and ToFall states and the
  TM transitions between them, over World, HostWallHunter (crawlSurface added to wallprobe.h with attach-port's
  OK), the hero graph and HostTmInput. STAND-INs listed in wallcrawl.h. LeaveCrawl 0x13da720 is now public in
  wallcrawl_shared.h (Enter's ActorReset).
- Tuning: gta/plugin/tools/wallcrawl_tuning.py -> data/gta/tuning/wallcrawl.twc (TSWC0003 needs dev/wallcrawl-6,
  recording queued; dev/wallcrawl-5 has the TSWC0002 dump without table[-1]).
- Test wallcrawl_host (box world, hero graph): 10 checks, 0 mismatches on a scratch TSWC0003 (speedBefore 0).
  Entry at frame 18, Enter 5 frames, Move climbs 4.0 m/s to the 30 m top, ToFall over the edge (no ToStand);
  A in Move: ToJump, host jump vel (0, -1, -0.5).
- Found:
  - Speed enum [0x9e9ba70]: 574 entries (count +0xc, array +0x20, 0x30bcfd0 a linear search). 0x16..0x19 =
    0x93ecf2a, 0x588b006a, 0xfee3bf73, 0x25270fc4 (the four graph speed tag values).
  - dev/wallcrawl-5: driver Move OnEnter 0x13e9ff0 returns before shared OnEnter 0x13e8d60 starts, and no send
    happens inside the driver OnEnter. The shared OnEnter's clips call (speed mode -1) writes table[-1] whenever
    the tag holds an enum value; the fall's OnEnter writes the same tag.
  - Driver +0x118 is the HeroCameraManager; Move OnEnter always uses it.
  - Mover +0x6dc behaves as a signed contact time (walk-offs record -0.0833; landing needs > 0.01); the crawl's
    ToFall fires below -0.07.
  - Peter's graph data has no 0x7eff416 events (Miles 1): Crawl ToJump length is 1e30 for Peter.
- Board: wiring lines for swing-host (AirHooks::wallCrawl, Tm658, ported.cpp), +0x54c note for launch-port.

Next: dev/wallcrawl-6 -> TSWC0003 snapshot and the ctest; then WallCornerHunter/ToStand.

### 10-01 TSWC0003 and WallCornerHunter (e6fba3a, headcheck PASS)

- data/gta/tuning/wallcrawl.twc regenerated as TSWC0003 from dev/wallcrawl-6 (table[-1] = 0); wallcrawl ctests
  12/12 pass.
- WallCornerHunter ([cache+0x298], 0x2358 bytes) ported: port/wallcorner, msm2/wallcorner.h. RE in
  docs/re/abilities/wall-corner.md (phases, layout, requests, batch callback).
- tests/wallcorner/wallcorner_oracle (sites from tests/wallcorner/gen_sites.py; leaf roots without .pdata are
  scanned to their ret): records 30,000 checks, callback 200,000 cases, phases 4 x 30,000 random states (48.8M
  checks), 20,000 chained frames with every batch callback (46.4M checks, 1.24M callbacks, 10,174 room to stand);
  0 mismatches. Five mutations caught (data/scratch/perch-issue/wcorner/mutate.py compiles mutated copies in
  scratch and links them ahead of libmsm2port.a; never edit the tracked file for this, a killed run left it
  mutated once).
- Wall crawl ToStand: CornerRecord is now wallcorner::Record; +0x225 is "edge on the up side" (the old view called
  it valid), +0x214 pose-0 walkable length, +0x20c distance, +0x210 angle. Transitions oracle 1M, 0 mismatches.
- Open (needs a recording): the callback return as the engine uses it, +0x2350 before any spline crawl state, and
  whether phase 1 sees phase 0's rays in the same frame.

Next: the hunter on the host (HostWallCrawl, box-world test), ToStand on the host, EdgeRecord and MaxAngleDeg.

## 10-01 WallCornerHunter recording (dev/wallcorner-1, zip_wall.pad, scratch wallcorner.spec)

- Frame order in a crawl frame: driver CheckTransitions (one getter call: ToStand / EdgeRecord), driver batch A,
  message, shared batch A, hunter phase 0, phase 1, the mover's surface collect (reads +0x2350), phase 2, the ray
  batches on worker threads, driver batch B (wc_phaseb / wc_idle_b), shared batch B (wc_base_20), phase 3, another
  getter call. Phase 0 runs every frame (3573/3573); phases 1-3 in the 145 frames that start with the hunter on: from
  the frame after the toggle on (air entry frame 4156, Enter state) through the toggle-off frame (4301, Move -> out).
- Batches: 510, each on one worker thread, rays in order, never overlapping; the batch stops at the first false
  callback (patterns (1,0) 304, (0) 130, sixteen 1s 48). The three poses of a record run in parallel on different
  threads; they share fwd2 (all poses write it) and pose 0 writes fwd / normal, which the others read: a race in the
  engine. The replay starts every callback from its own snapshot (wcn_cbh), so it is exact anyway.
- +0x2350 is 40 from the first frame (no spline crawl in the session). Request params: +4 hit limit, +6 preset mask
  with 0x200 (0x207 for preset 3), +0xc is 4, not the preset (the oracle stub's guess was wrong, harmless there).
- Coll_GetResult 0x2beea10 tail-jumps into the release 0x2bff6f0, so the release hook sees the hunter's return
  address: every take is followed by a release of the same handle. Handles are 32 bits (0x103e09fc).
- MoverStandard +0x70/+0x74 (the hunter's "radius/height"): 0.86/1.3 off the crawl, 0.3/0.775 from the Idle entry
  (HmmMode crawl, 4180) to the exit (4301). In the Enter state they rise from -0.039 to 0.885 with +0x74 = +0x70 +
  0.001, not linear in the hero's climb; the mover dump in dev/wallcorner-2 is to find out what they are.
- The spec's callers range stopped at 0xf5b3c0; f5af70 has a second chunk to 0xf5bacd with the entity lookup
  0xf5b3da, so wcn_entity recorded nothing. Fixed to 0xf5bad0 for dev/wallcorner-2.
- Replay tests/wallcorner/wallcorner_rec: phases 0 and 1 replay with the whole component equal on wallcorner-1;
  phase 2 needs the entity answers (wallcorner-2).

## 10-01 WallCornerHunter on the host, roof edges, turning around

- wallcorner_rec on dev/wallcorner-2: phases, batch callbacks (sorted by pre pointer: seq is per hook and worker
  threads take numbers out of record order) and record getters, 89,735 checks 0 mismatches. Spec in the test set
  (1de0617f) after the 14:01 run.
- Host (0fb4349d, c80f37ad): HostWallCorner, ToStand, EdgeRecord/MaxAngleDeg/Corner from the hunter.
  wallcrawl_host 14/14. The 4 "off the edge" records were the floor edge at y = 0 seen low on the face (valid).
- A roof edge is Perch, not ToStand: ToStand needs record +0x225 (edge from the up-side ray), a concave corner;
  Idle's EdgeTurn holds the crawl below a convex edge and the exit is TM +0x260 0x110c8a0 (HeroStateWallCrawlPerch,
  clips Crawl_ToLedgePerch_090/180). Corner is TM +0x560 0x1124820. Crawl exits in all sessions: ToJump 82,
  ToWallRun 45, Perch 8, ToFall 3, Corner 2, ToStand 0 (data/scratch/perch-issue/crawl_exits.txt).
- The host crawl cannot turn around: TransitionMove re-enters Move with flags 1/2 (Crawl_180_Left) and Move's
  forced facing comes from the graph facing request 0x28c8f30, declined on the host. Move itself keeps its
  directions when they are more than 138.6 degrees apart.
- 0x28c8f30 ported (4efe5e57): port/anim/facing.cpp, msm2/anim_facing.h, exe oracle tests/facing 1,000,000 cases
  0 mismatches (the math leaves real; graph calls stubbed; cases where 0x28cbf10 leaves its output unwritten compare
  only what does not read it). The decompile of 0x28cbf10 hides that a NaN f14 also takes the clip length (jbe).
  Mutations: dropping the f18 flip, the f1a conjugate and regrouping the length sum all fail.
- Host crawl RequestFacing through the port (17c3d3c6): FacingW over the layer 0 instance, SwingAnim root motion,
  frameRoot (now the whole +0x538 record) and the hero pose; +0x48 hold clear (STAND-IN). wallcrawl_host 16/16:
  the descent turns around at y 6.98 and leaves through ToStand at frame 145, standing on the floor.
- WallCrawlSurfaceProbe ported (cf39d9c1): 0xf5bdf0/0xf5c940/0xf5c060 and the line intersection 0x30d52c0. Exe
  oracle: 200,000 cases of up to 24 chained frames crossing convex/concave edges (10% random records, 10% tied
  distances), 2.5M frames 0 mismatches. Mutations: the tie rule, the degree constant (one bit) and the concave sign
  fail; the 0x30d52c0 skew test is equivalent here (both lines lie in the plane across the edge). Its getters
  0xf5c880/0xf5c8e0 have no callers; the only output is graph variable 0xa1eeb2b6 (in Peter's graph, not Miles').
- Host (57bd276f): probe after hunter phase 3 and in hunterFrame; wallcrawl_host 17/17, bend 0.707 at the roof edge.
- Perch is not the roof-edge exit: HeroStateWallCrawlPerch is requested by TM +0x518 0x1123160 from the prompt
  dispatch +0x4c8 (type 0x10) and WarpToWallPerch; +0x260 is the web line fire. Dropped the claim.
- TM +0x520 FromWallRun 0x1123280 ported into transitions.cpp (6a7a8f90), the 0x13db530 fill shared with Move as
  Fill. transitions oracle mode 5: 1M cases 0 mismatches over all six; mutations on the bit-30 test and the dir
  rotation fail.
- HeroStateWallRunToWallCrawl shared + Local ported (port/wallcrawl/fromwallrun.cpp, eafafc63). Exe oracle
  tests/wallcrawl/fromwallrun_oracle.cpp drives the real batches 0x1406550/0x1406610 with the real vtable (vf20
  recorded): 3 x 400k cases 0 mismatches after three NaN operand-order fixes (the pose x components sum y first,
  OnEnter's point y/z multiply the matrix first, the plane distance sums y first). 11/12 hand mutations fail.
  A mutation loop whose builds failed silently (another build in the tree) first reported survivors; check the
  build exit code in such loops.
- Rng in the oracles: seed n+1 is seed n shifted by one draw; use seeds far apart.

## 10-01 HeroStateWallCrawlToWallRun (8915d286)

- Shared 0x140b630/0x140bbf0/0x140bde0/0x140be80 + Local 0x140dc10/0x140dca0/0x1414280/0x140df10/0x140e000 ported
  (port/wallcrawl/towallrun.cpp, msm2/wallcrawl_towallrun.h). Yaw 0x1413d20 moved to util.h (shared with
  fromwallrun.cpp). RE from objdump (the Ghidra job was queued behind heavy jobs).
- Exe oracle tests/wallcrawl/towallrun_oracle.cpp in swing-port's style (swingoracle, stubs from the ToLedge and
  Idle oracles; vf20 0x140bd80, vf19 0x140deb0, vf22 0x1414610 real): 100k cases, 2,409,804 checks, 0 mismatches;
  all 22 clips. The oracle found one port bug: the base OnEnter calls vf20 through the vtable, so the world
  vectors (and WallInfo) run once on the old local ones before the request is copied in. 5/6 mutations fail; the
  survivor (push-out dot order) is unobservable.
- Hover 0x1413e00 is a World call (the oracle patches it); swing-port's IdleHover is tied to its Idle calls.
- Next: host wiring (TransitionWallRun 0x1127070 from HostWallCrawl; TM +0x520 into HostWallCrawl).
- 9b390d3d: the hover is swing-port's wallrun::Hover template (calls HeroConfigB0, ProbeComponent); the oracle runs
  the real 0x1413e00 (0x107dd60 stubbed, the actor's component lookup answers 0xb220220 and 0xb1f48c0 too).
- Hosted: HostWallCrawl State::ToWallRun. WallCrawlHost gained wallRunFromCrawl (with the corner Hunter&, which
  0x1127070 reads), reenterWallRun, wallRunProbe, probeWall, wallRunConfig, trackerWallInfo; fall takes a
  FallRequest* (ToWallRun's TM +0xb0 passes null, and TransitionFall's null differs from the default request in
  gravity). ToWallRun's states live as long as the hero (OnEnter's vf20 reads the last use's local vectors).
  TimeInPhase 0x3673d20 is the graph's layer 0 time (launch.h), not the time in the state.
- wallcrawl_host run 4: 16 frames of Crawl_ToWallRun_R; the root motion ends 0.08 m inside the face (no capsule
  collision in the Linux test; fb0 0.5 is wallrun.twr's).
- Open: graph +0x54c is read as this frame's translation by the crawl host and as velocity per second by
  animgraph.h / HostLaunch; asked on the board.
- ef437046: 0x28cc530 (Move's kind-3 rate) is layer 0's root speed, not its duration (swing-port's finding,
  checked in the disassembly): LayerRootSpeed.

## 10-01 HeroStateWallRunToWallCrawl on the host

- HostWallCrawl State::FromWallRun: requestFromWallRun (TransitionFromWallRun 0x1123280 inside the wall run's
  check), enterFromWallRun (after the wall run's OnExits). The shared base calls are SharedOnEnter / SharedOnExit /
  SharedRefresh (vtable 0x546ab28: vf10 0x13da0d0, vf20 0x13da480); the driver is a BaseLocal (BaseActivate,
  BaseOnEnter, BaseOnExit through MoveW).
- The driver's batches come from its ClassInfo (0x168870: +0x0 null, +0x18 0x1407910 = PhaseB). 0x3673dc0 reads
  the anim component's +0xa0/+0xa8 layer bits; false on the host.
- wallcrawl_host run 5: 12 frames of WallRunToWallCrawl put the hero on the wall point with up -z, then Move
  climbs to the top; 32/32.
- Waiting on swing-port: HostWallRun LedgeCheck -> TryWallCrawlTransition -> a WallRunHost call that ported.cpp
  answers with requestFromWallRun, then a WallNext case for enterFromWallRun.

## 10-01 Corner (438e62e8, 2ddff32a, 79069a3f, 0b8a0e28)

- Port: TM +0x560 0x1124820 (TransitionCorner) and HeroStateWallCrawlCorner + CornerLocal (port/wallcrawl/corner.cpp).
  Oracles: transitions mode 6 1M 0; wallcrawl_corner_oracle 1M cases, 10.8M steps, 0 (NaN payloads compared, so the
  port keeps the exe's operand order and association; `!(x > y)` forms for the NaN branches).
- 438e62e8 broke HEAD (new TransCalls pure virtuals without the host); 79069a3f answers them as the host is.
- Host 0b8a0e28: State::Corner, CornerW over SharedW/MoveW like FromWallRunW; the roof exits (TM +0x2a8, +0xc8, +0x70,
  +0x68) are the host's ground; 0x113a490 writes TM +0xac8 / +0xad0. wallcrawl_host 35/35: climb turns over the roof at
  frame 222 (y 29.12), 42 Corner frames, hand-over at (0, 31.1, 0.28) upright.
- Joint 0xbc899af4 ('sync', a skeleton joint on peter and miles) at the clip start, 1600fe23: anim-blend baked it
  (1be80e93); SwingAnim::jointPosition(instance, hash) is Graph::JointPosition over the baked tracks, and Corner's
  ClipBone reads it on the fresh probe instance. The identity stand-in had put the hero 1.1 m high; now the hand-over
  is at (0, 30.001, 0.28) on the 30 m roof. wallcrawl_host 35/35 ("upright on the roof" now asks |y - 30| < 0.01); the
  edge-record check skips Corner frames, where the hunter builds records from the tilting hero up, off the edge.
- Found: CornerLocal's stick threshold is SpeedConfig +0x20 (0x13e9420 reads [rdx+0x20]), not +0x48.
- Recordings: no current session has a wall crawl Corner (states.py over testset.*, port-zip-*, dev/*). dev/wallcrawl-9
  (zip_wall start, Miles, crawl Enter from a run at 1816, Move 272 frames, no Corner); dev/wallcrawl-10 diverged
  before the wall (deleted). Pad frames equal recorded frames; the harness cannot place the hero. The Corner hooks in
  wallcrawl.spec install safely (3,866 frames) but have not fired.
- ToZip: Move's TM +0x3e0 is TM_TransitionWebZip(0x802, 0); edx bit 1 skips the web-zip branch, so from the crawl
  it only tries the other traversal transitions. 0 recorded uses.
- 3f41150b: the roof clip test [[cache+0x2a8]+0x50] is Hero::Attitude (vf0 0xf09960 registers it at cache +0x2a8)
  and its level from 0xf09cf0 (0 relaxed, 1/2 from combat timers): PeerRoof -> AttitudeAlert, false on the host.
- 8a5df6f6, a host bug found with a sideways run: Move's facing turn RotToward gets rates x game time scale x driver
  time scale. The host zero-initialised the drivers (+0x18 = 0; the engine Component ctor leaves 1) and passed the
  frame dt for .data 0xc10e6a0, which is the game time scale (1.0 in all 33 recorded wc_move_m calls of
  testset.1001-1727/zip_wall; set to 1 by the clock init 0x2829d0, eased by 0x2dafaf0). So the crawl steered but never
  turned toward the stick (only Crawl_180's forced facing turned it). Now it turns in 0.4 s; wallcrawl_host run 6
  (camera pitched up the face, stick sideways) crawls to x = -19.16 and takes an outside Corner (25 frames) onto the
  x = -20 face, up (-1, 0, 0). move_oracle's game time scale range is now 0.2..1.2 (was a frame-dt range).
- Offline tse_game at HEAD 9eb64940, Legion wall (185.80 -873.05 31.5, heading 145), pad crawl/wall_a.pad: jump 93,
  wall_crawl 135, Corner at the top edge 228 (ped grounded on the top, z 36.70), clip moves it 0.4 m onto the top,
  grounded handback 279, stands there to the end. Renders data/scratch/perch-issue/crawl/r/strip.png. Needs: A with
  the stick centred (the Run branch never fires offline), a clips.tsc with anim-blend's 348766be classes (scratch
  import in data/scratch/perch-issue/cache), and camera mode 2 (aborts at HEAD; run with a scratch try/return).
- Sideways offline crawl at the same wall: turns and crawls along the face at 4 m/s; stops ~0.6 m before the wall
  end (Move -> Idle by EdgeTurn after TransitionCorner declines). Correct: the end face is the wall's 0.6-1.0 m
  thickness and the hunter needs 1.45 m of pose 0 walk. tse_game's stand-in ped sweep stalls near the end (ped pos
  steps), the traversal pose is smooth.
- Recorded Corners: testset.1001-1957 falls_landings 2788 and swing_hang 2564 (first ever). wallcrawl.spec got the
  Corner replay hooks (99bf4570, fixed e7de06c4: one '[' too many killed the hook load): wc_corner_a (batch A, state,
  actor, graph +0x5b0) and wcc_* (callers 13dd150-13dfd10). dev/falls_landings (22:22) has 2 Corner entries and 30
  frames: wallcrawl_corner_replay (67ee4c93) 794 checks 0 mismatches; CornerData is a logical struct, so the test
  reads the request at its offsets; 0x28da300's 5th argument is at entry rsp+0x28.
- 48c0faac: Corner driver hooks (wc_cornerl_a, wccl_pressed/cfg/stick/rate) for the driver half of the replay
  (written, uncommitted until a recording has a Corner with them; the 23:03 dev falls_landings had none and ran
  next to the test set at 22.6 fps, so no dev recordings while a set runs).
- e9e02f63 (handed to swing-host): the Corner's 'landed' test [cache+0xa8] vf+0x60(0x4000) is HeroMacroState
  (+0x4c & mask), the crawl bit LeaveCrawl clears, not a ground processor. Landed -> CrawlBit; the host answers from
  its macro bits instead of a ray at the feet. corner_oracle 200k cases 0 mismatches, wallcrawl_host 40/40.
- ToZip and Perch stay unported: Move's web-zip call skips the zip branch (0 uses), and Perch needs interaction
  prompt entities, which LS has none of.

## 10-01 Hero mover

- RE in docs/re/mover.md: MoverStandard frame (batch 0x3510fb0, vf10/vf11/vf12), apply move, the ground processor's
  issue and collect, ground state vf26, publish 0x3513d10, movement mode vf18.
- GroundIssue (vf10 0x3529830) ported: port/mover/ground.cpp, port/include/msm2/mover_ground.h. mover_ground_oracle
  runs the exe function (0x352b260 and RotateAxisAngle real, 18 call sites and vf12/vf14 recorded): 200k cases
  (400485 issues, 990832 rays) and 1M cases seed 7, 0 mismatches. Two things the decompile hid: the side rays end at
  (E - S) + from, and the box test is vucomiss + jne, so a NaN box component counts as zero. 0x352b260 is a leaf
  (m +0x98 by the actor matrix, or m +0xa8 * up), ported inline.
- GroundCollect (vf11 0x352a330, vf16 0x3528cf0, vf17 0x3528f10, clear 0x350a890) ported on a MoverStandard struct at
  the real offsets (the oracle compares the whole 0x780 bytes). mover_ground_oracle now runs random issue/collect
  sequences against fake collision results: 1M cases, 1.5M collects, 0 mismatches; 8/9 mutations caught. The
  decompile's angle test uses the sweep normal, not the ray's, and the second AngleBetween in the steep branch is
  unused. Deleted dev/wallcrawl-{1..6,9} and dev/wallcorner-{1,2} (00:05 notice); dev/falls_landings stays until the
  next set's falls_landings runs wallcrawl_corner_replay.
- Renamed to msm2/mover.h, MoverWorld and mover_oracle (the MoverStandard functions share them). MovementMode (vf18
  0x350ec00) ported in port/mover/standard.cpp; the oracle adds it as a third step kind (Normalize 0x38a3d0 and
  ucrtbase cosf real, the request 0x2bcdee0 / +0x760 processor / 0x2bd6b90 recorded): 1M cases, 625k modes
  (139532 standing, 98329 unstandable, 386723 airborne), 0 mismatches; 6/8 mutations caught (the two survivors
  reorder operands where no reachable input differs). The steepness test reads +0x6f0 before the cosine update.
- GroundState (vf26 0x350ff60) ported in port/mover/standard.cpp (vf18 through the mover's vtable, MoveTowards,
  Ramp, Norm and ucrtbase powf real; dt, the leave/land messages and their transform recorded): 1M cases, 499k ground
  states (1,817 rollbacks, 51,727 eased targets), 0 mismatches, also at seed 0x9876543210; 11/14 mutations caught,
  the 3 survivors reorder operands. The snapshot is 0x164 bytes (+0x158..+0x2bc), not 0x1e4. The oracles' Rng
  starts at seed * golden and steps by golden, so seed 7 is seed 1 shifted by six draws; use distant seeds.
- Publish (0x3513d10) ported: the frame record +0x2c8..+0x462 in MoverStandard (SurfaceRecord for +0x250 and +0x27c,
  whose valid bytes sit at different distances). mover_oracle adds it as a fifth step: 1M cases, 250k publishes
  (16,955 with the snap delta), 0 mismatches at seeds 1 and 0x9876543210; 7/8 mutations caught (the survivor swaps
  the first two terms of a sum, which is exact).
- 10-02 01:40. Aim vf13 0x35296e0 and move end vf23 0x350f490 ported; vf13 is the only writer of the probe base
  proc +0x50 (fieldrefs over 0x3509000..0x3540000), and every grounded landing.spec frame has its ground point under
  its own target, so the probes are issued when the move is queued and read in the same frame. mover_oracle with
  both: 1M cases, 0 mismatches at seeds 1 and 0x9876543210; mutations aim 6/6, move end 3/3.
- HostMover (gta/plugin/src/msm2host/mover.{h,cpp}): MoverWorld over World::ray/sweep, hits flagged 0x6bf (map) /
  0x43f (vehicle) as in wallprobe.h, GroundMask 0x3f (shared by every recorded ground flag; the filter 8 table
  entry [0x14be27510] + 8 * 0x20 + 6 is runtime data), ActorFlag true (0x35357e0 finds the hero's mover, so the
  direct slot-0 issue, never 0x352b550). Frame: target = actor position, +0x150 = 1, GroundAim, GroundCollect,
  targetDelta, GroundState, EndMove, Publish, +0x77c &= ~3, +0x745 = 0, position = actor, snapshot. Paths the
  hero's flags never take abort. mingw -fsyntax-only clean.
- mover_host (tests/host): from each landing.spec mover dump k-1 to the next frame k, world answers from frame k's
  ground record (sweep at the hit, rays 1 m lower so collect neither merges nor replaces normals: their real hits
  are not recorded). Inputs from frame k: target, move, move time, up, probe offset, ground offset (air_tricks
  changes +0x128 every frame; zip_wall changes up and offset leaving the wall). Whole test set: 20,780 pairs,
  644,180 checks, 0 mismatches. Mutations of the frame order 4/7 (EndMove, +0x150 and the move copy change nothing
  on these values). Recorded tuning (falls_landings): hitOffset 0 in all 897 grounded frames, stepA 0.51, stepB
  -0.51, maxSlope 0.7854, speeds 5/10, rates 0.25/3/13, radius 0.18, length 50, filter 8, flags 0x2060010.

## Notes

- 0x10c5520 is not a reset. Batch update per targeting: Resolve 0x10c4190, 0x10c5520(T, dt) (target id
  +0xfa0, TargetTime +0xfa4, PriorityPosted +0xfa8, messages 0xba97209d / 0xe6500e4c / 0xca101019 /
  0xbcb32d6a through 0x2a3eea0; while TargetTime < BreakTime the break limits are copied over the outer
  ones, including f70 -> f68 i.e. DownBreak -> DownInner, as in the binary), memset(T+0x1e8, 0, 0xbe0),
  Count = 0.
- Batch issue 0x10be550 / 0x10c5900: CollRequest init 0x2bcdee0(req, 5), 0x2bce000(req, 5, 1), exclusions
  0x2bd6cd0(req, processor+0x3bc) and 0x2bd6bc0(req, T+0x10), origin 0x1457040(view, F1e3||F1e4 ? 0.55 : -1),
  gather 0x10bfbd0, issue 0x10c0f70(T, &origin, &req), 0x2bd6b90.
- The debug byte r15b (0xb223da3 && (0x99e7b04 < 0 || == record index)) goes into an argument slot that
  0x1457130 / 0x1457440 / 0x1457590 never read; SweepFlags bit 4 is always 0 from this caller.
- Constants that are not their decimal values: 0x536b74c = 0x3e4cccce, 0x533aaf8 = 0x3e999998.

## 10-02 03:20 placement 0x3515440, queued position +0x11c

- Placement (MSM2's "proxy" 0x3515440, between vf26 and vf24) chooses the actor position: eased target when vf19
  0x350f070 (not airborne, no +0x77c 0xc0), else the ground point under +0x77c bit 17 / bit 28 (frame crossed the
  ground; Jump/Fall batch A sets bit 28), else the target. Handles +0x634/+0x774 are 0 in all hero dumps; port aborts.
- Oracle: recorder at 0x35157eb, g_mvtbl[19] the exe's vf19; edge states (target level with the ground point beside
  it, position within 1e-4 under the plane). 1M cases 75k placements 0 mismatches (both seeds); mutations 7/8.
- +0x11c is the queued position (teleport 0x35130e0 sets it; vf22 0x350f230 adds gravity vy +0x718 * dt; vf27 adds
  the rider). Renamed fixedGround -> queued. HostMover::queue sets it from the actor position (host states carry
  gravity); HostMover::place = teleport. mover_host starts the job from frame k-1's +0x11c and skips the 34 pairs
  where +0x3b8 still differs. 20,791 pairs, 644,521 checks, 0 mismatches.
- Peter falls 1.3-2.4 m/frame with bit 28 set and lands; the landing frames are not in the landing.spec dumps.
- Probe start is min(target + upOffset 1.0, box centre); box = position + (0, 0.86..1.19, 0)..(0, 1.3..1.63, 0)
  (stance height, varies smoothly), now moved with the mover.

## 10-02 03:40 mover orientation vf24 0x350f4c0

- Port: `Orient` in port/mover/standard.cpp, the yaw turn 0x3512c80 as `YawTurn`. Fields: +0x5e8..+0x5f0 spring
  constants, +0x618 turn speed, +0x624 upMode / +0x628 actorMode (unsigned: vf24 tests `cmp eax, 1; ja`), +0x71c
  turn, +0x72c yaw turn. MoverWorld: RiderTurn (rider +0x740, its surface, +0x21b or mode 1) and SetActorRotation
  (0x2cf6900).
- MovingSurface +0x21b is MovingSurfacePrius UpdateRiderGravity (prius +0x28, copied in 0x352e24c). 0 on every
  MSM2 traffic vehicle (dev/surface-street-2, 3070 ms_update dumps).
- Hero: +0x624 0, +0x628 2, rates (-5, -15, 3.2), +0x71c identity in all 1568 falls_landings / zip_wall dumps.
- Oracle: 1M cases at seeds 1 and 0x9876543210, 150k orients each, 0 mismatches. First runs: 10 mismatches from the
  signed mode compare, then 10 NaN-sign mismatches in row 2 of stick::Orthonormalize (plain float, compiler swapped
  operands); made it sf in the exe order, input_stick_oracle Orthonormalize 2M / 0.
- Mutations 15/16 (data/scratch/perch-issue/mut_orient.py); survivor: z*z + x*x order in the flatten (NaN only).
- mover_host: 23,313 pairs, 1,002,459 checks, 0 mismatches (peter_fall_rt170 is gone from disk). tmux sessions from
  the agent shell do not start; long runs go in parallel foreground parts under timeout.

## 10-02 04:30 move submit vf25 0x350fb60 hosted, gravity vf22 0x350f230

- Port: `Submit`, `Gravity` (vf22), `Normalize` (0x38a3d0) in port/mover/standard.cpp. vf21 is Dt (0x29ba820).
  Hero +0x61c -10, +0x620 -60. Off the ground (0 >= +0x6dc) the speed integrates; on the ground it is 0.
- Oracle: g_mvtbl[21] = o_dt, 0x30 clear in 25 % of submits, +0x61c/+0x620/+0x718/+0x6dc/+0x716/+0x154&3/bit 21
  varied. 2x1M: 0 mismatches. Mutations 8/8 (half-step mean, -5, the 0xc0 gate, >= vs >, bit 21, +0x154&3, vyMin,
  normalise guard).
- Host: tse_game aborted in Submit: flags2 0. The air tuning mover image is 0x690 bytes (airtuning.py), so
  everything from +0x690 was 0 on the host (+0x77c, rates +0x6f8..+0x708, turn). New movertuning.py writes the whole
  0x780 mover (first fn_1455380 dump of falls_landings, +0x77c 0x80a0) to data/gta/tuning/hero_mover.tmv;
  moverReset loads it. `airTun_->mover` has no reader now (for swing-host to drop at the next TSAIR bump).
- Then SwingProcOnExit cleared 0xa0 and nothing set it: HostFallProc kept a private FallMover copy, so FallOnEnter's
  0xa0 and FallUpdateA's bit 28 / ~0x80 had no effect. swing-host's c5c3f78c makes it write the hero mover.
- After the fall exits to GTA's ground, +0x77c is 0x8000, as MSM2 shows between states and around Idle/Run
  (abilities_ground GetHeroPointerCache dumps), so vf22 runs; it was the abort before.
- 0x77c writer scan: data/scratch/perch-issue/scan77c.py. Flags per state: flags_states.py.

## 10-02 05:00 body processor located (next: port), crawl on HostMover plan

- MoveSubmit 0x3515f60 runs, per mover: vf20 (vf25, vf27, +0x774), vf14 0x3509060, then the body processor's
  vf10(1) when queued. MoveProcessorBodyStandard vf10 0x35235b0 -> 0x3526940 (body sweep) for +0x154 & 0x2000003 ==
  0x2000000 (the hero). Decompiles: data/re/decomp/{3526940,35235b0,3525b30,3522bb0,3522e10,3526300,3526400,
  3522d10,3522da0}.c. 0x3526940 builds a collision request (0x2bcdee0, 0x2bd6cd0/0x2bd6bc0, 0x2bce040 with mover
  +0x84) and the processor's vf14; samples four points (0x3526300 / 0x3526400 offsets from mover +0x4c plus body
  +0x6c, each through 0x3522bb0) and compares them with last frame's (MoveSubmit-side object [proc+0xb8] +0x6c..).
- Crawl on HostMover, in order: (1) port the body processor (standard, then BodyWallCrawl 0x15317d0); (2) HostMover
  slots for body/ground processors, crawl mode 0x10bb120 swapping in GroundWallCrawl (= GroundProc + SurfaceProc,
  both ported) and BodyWallCrawl; (3) the crawl's mover writes (+0x624 = 1 at activation 0x13dae60, up (0,1,0) and
  +0x624 = 0 on leaving 0x13da720) go to the hero mover; (4) delete Core::Mover / crawlMove. wc_move_m full mover
  dumps asked of msm2-harness (10-02 04:50).
- Corner driver replay: the 10-02 set's union predates wc_cornerl_a / wccl_* (only wc_cornerl_on/check), so it
  waits for the next daily set.

## 10-02 05:05 body processor vf10 + capsule morph ported

- port/mover/body.cpp: BodyBegin (vf10 0x35235b0 up to its vf16 call) and BodyMorph (0x3526940 with 0x3525b30,
  0x3522bb0, 0x3522e10, 0x3526300, 0x3526400); MoverStandard +0x4c Capsule, +0x67c bodyOff; BodyProc, BodyHistory,
  BodyWorld in msm2/mover.h.
- tests/mover/body_oracle: 200,000 cases, 108,584 morphs (65,638 shape changes, 53,338 up changes, 546,793
  overlaps, 88,734 casts), 0 mismatches. Mutations 7/8 (the missed one is db <= da vs <, ties only).
- Found: 0x3522bb0 sums (z*r2 + x*r0) + (y*r1 + p), not the decompile's left-to-right order; the moved test is
  ja / jbe (NaN = not moved). The ends were swapped in my notes: 0x3526300 is the low end (0.86).
- mover_oracle 200,000 cases still 0 mismatches.

## 10-02 06:10 body processor vf16 (next cast) ported

- port/mover/body.cpp BodyIssue (vf16 0x3524b30): slope bend (ground side hits by octant, ray at +-0.35 up), step-up
  limit, capsule ends, reuse of last frame's async result, capsule cast (sync/async) or sphere sweep, Paused; BodyBegin
  now calls it. BodyProc reuse fields +0x98..+0xc0; BodyWorld cast/ray/sweep queries.
- tests/mover/body_oracle runs the real vf16: 200,000 cases, 95,709 slope rays, 27,791 targets bent, 167,566 casts,
  76,838 async, 28,311 sweeps, 1,254 reused, 0 mismatches. Mutations 12/15 (missed: i &= 7 and s1 >= 1 are
  equivalent; the step limit's q < 1e-15 branch is never reached by random inputs).
- Found: every compare in vf16 is jae/jbe on the C-negated test, so NaN takes the other branch (bend, reuse, nudge);
  the forward scale is 0 unless scale > 0; the bit-20 early return uses ucomiss + jne (NaN counts as equal).
- mover_oracle 200,000 cases still 0.

## 10-02 06:15 body processor vf11 (slide step) + vf13 (collect) ported

- port/mover/body.cpp BodySlide (vf11 0x3523740) and BodyCollect (vf13 0x3524970 with 0x3522fa0, 0x3523060,
  0x3526510). mover.h: contact record +0x158..+0x1a8 (flags +0x184, s16 +0x188), bodyLow/bodyHigh +0x190/+0x19c
  (were boxMin/boxMax), history last/prev +0x48/+0x54; BodyWorld reads hits by index (fraction, position, normal,
  flags, value, s16s, entity), sorts (vf12 -> 0x2bf1b90), the async result (0x2bff6f0) and the CVCResolver.
- tests/mover/body_oracle now runs the exe's vf10 then vf13 (vf11 per step, vf16 from it) on results in the exe's
  layout (hits at +0, count +0xa), with the exe's own hit accessors and sort. 200,000 cases on seeds 1 / 7 / 11:
  ~95,000 slide casts, ~147,000 sorts, ~37,000 resolves, ~69,000 contacts each, 0 mismatches. Mutations 20/29
  detected at 20k; the rest are exact-boundary compares (1e-4, 0.002), equivalent forms (hlen, the unused hnx
  fallback) and NaN-payload orders (run at 200k: see the board).
- Found: vf11's inline copy of 0x3525b30 orders operands differently (vy^2 + vx^2, s * v vs v * s, push-out q
  dx^2 + dy^2); 0x3526940's sphere centre x is lowO.x + highO.x (y, z the other way). Both only change NaN payloads.
  .data 0xc22c070 (facing limit) and 0xa1911ac..b4 (skins 0.003 / 0.002, advance 0.002) have no writers.
- mover_oracle 200,000 still 0.

## 10-02 06:45 body processor: the wall crawl body (MoveProcessorBodyWallCrawl) ported

- port/mover/body.cpp: the standard vf10/vf16/vf11/vf13 are templates over the processor; the crawl's virtuals
  (vf15 pick, vf12 sort, vf14 request mask, vf16, vf11) are overloads. BodyCrawl (mover.h, +0xd0..+0x178): shapes,
  blend, crawl handles/results, timer, saved capsule, flags. Ported: corner pull 0x15317d0 (vf10), crawl casts vf16
  0x1530cd0 (own request, picked + blended shape), vf11 0x1530b70 (crawl result replaces the cast, capsule radius
  swap and restore), vf15 0x15311a0 (lowest fraction), 0x15315b0 / 0x15314d0 / 0x35260a0. The slide now reads the
  picked hit index everywhere (the standard pick is 0 after its sort). BodyWorld: CrawlMask, CrawlRequest,
  CrawlCast / IssueCrawlCast (0x2c008f0 / 0x2c00890), ActorQuery (0x14541f0), CornerRecord / CornerMaxAngle,
  FrameDt; BodyRequest no longer stands for vf14 (the standard one is empty). Approach (0x3113e30) moved from
  wallcrawl to math (web_wings has a second copy, MoveTowardsUpDown).
- tests/mover/body_oracle: one case in four on the crawl vtable (vf10 0x1530b40, the shared vf13), corner records
  and hunter, the crawl casts and results patched. 200,000 cases on seeds 1 / 7 / 11: ~50,000 crawl cases,
  ~117,000 crawl casts, ~6,800 corner pulls each, 0 mismatches (standard counts as before). Mutations: 31/35
  caught (two only at 200k: NaN timer, timer sign; the angle boundary after adding exact-limit angles); the rest are
  three NaN operand orders and one equivalent (a NaN distance makes the pull's cap 0 either way).
- Found: .data 0xa0199a0 (the crawl's default forward) and 0x99c187c (0.75) are only read; my ripscan.py had been
  decoding real references from the wrong start byte (now tries the longest prefix first).

## 10-02 08:00 body processor hosted on HostMover (waits for GtaWorld)

- tse::CollisionWorld::capsule (GJK ray cast, double) and ::overlap; World::capsuleCast / overlap; EngineWorld over
  them (22b8e61e, fe24c66e, merged). collision_query: 1,500 and 8,000 places, 0 failures.
- HostBody (gta/plugin/src/msm2host/mover.h) is the BodyWorld over World: sweeps and casts resolve at issue time,
  results by handle; HostMover::step is queue (vf25, vf27), collide (BodyBegin, BodyCollect), job (ground, placement).
  place() seeds the history with 0x3526510's ends and BodySave. moveBox is gone.
- First run moved rt140 by up to 1.3 m from frame 142: the queued position sat 0.45 m below the actor. vf22 added
  gravity because the hero swung with +0x77c 0x8000 (MSM2's recordings have 0x20 on every air frame). Cause 1:
  RequestSwing ran SwingProcOnEnter (|= 0xa0) before the fall's OnExit (&= 0xefffff5f). Cause 2: jump states never
  ran HeroStateJumpBase's processor OnEnter/vf13 mover writes (high_swings split at 286, 4.9 m). Patch for
  swing-host: data/scratch/perch-issue/swing_after_fall_exit.patch. With it, tse_game with the body step is
  identical to head on peter_fall_rt140, corners_turns, high_swings and swing_launch (data/scratch/perch-issue/body_paths.py).
- Still not MSM2: the wall run's queued position gets vf22 gravity (no recording dumps the mover in a wall run; the
  path does not depend on it today), and the jump processor's batch A writes (clear 0x80, set bit 28 when falling).

## 10-02 09:35 crawl body drawn inside the wall (camera-port 09:03)

- The crawl's hero matrix was right (up = wall normal, forward up the wall), but Output carried only forward, so
  tse_game drew the ped upright facing the wall: the crawl clips lie along the hero's forward, 0.5-1.1 m below the
  GTA ped origin, so half the body sat in the wall and only the feet showed.
- Output now has up and front: the hero matrix's rows in the states that pose it (crawl, perch, launch pull), else
  world up and forward. tse_game draws the ped with that rotation, origin kPedOrigin along up from the feet
  (kPedOrigin moved to traversal.h). fbf64ba3.
- Checks: bones.csv from air.pad at 145.888,-1208.345,33.244 h1.7 identical to the previous build on gta, fall,
  wall_run and jump frames (1e-4, print rounding); sheet data/scratch/perch-issue/crawl_drawn.jpg: Trevor on the
  wall, back to the camera, climbing, frames 24-44. Plugin still sets heading only (gta-host).

## 10-02 10:45 crawl mover in the test set (row 121, before hosting it)

- wc_move_m (Move batch A, wallcrawl.spec) dumps the hero MoverStandard (0x620) and the actor matrix every crawl
  Move frame: falls_landings 254 frames (the hook is defined twice in the file; read both ids). Tools:
  data/scratch/perch-issue/dumpcalls.c (frame, size, bytes of one dump label), hookcount.c.
- On these walls +0x104 up = +0x60c refUp = +0x600 normal. The actor position equals the target +0x2ac (median 0,
  90 % 1.1 cm) and moves by the Move driver's displacement of the same frame (median 0, 90 % 1.7 cm), as the host's
  crawlMove does; mover +0x110 trails the actor by one frame (the body processor's async cast).
- The crawl Move's displacement reaches the mover through the processor's message handler: vf15 0x13e8ff0 first
  calls 0x3674ba0, which reads 0xcb86ef8f (disp) and 0xb37847ee (facing) and calls MoverStandard_Move(mover, disp,
  facing, 1, 0) (0x35144f0 with facing only, 0x3514aa0 with neither). 0x13e9680 only declares the message fields.

## 10-02 11:00 answer_diff rt140: mover +0x2d4 and TM +0x740

- Lead's finding "host mover +0x2d4 is 0 every frame": it is 0 only on the seeded first jump frame. Host script frame
  s+1 holds MSM2 frame s (the host runs the mover job and the tracker update at the start of the next frame, MSM2
  late in the same one; the step of s+1 reads the same tracker). Lead's answers.bin with the tracker answers moved to
  frame-1: dt and +0x44c same on 326 of 327 frames, moverVel same to 107 and +0x2d4 to 115 (physics drift), the
  tmNoSpeedMomentum split moves from 141 to 312. Copy: data/scratch/perch-issue/ad/shift.bin.
- TM +0x720..+0x75f is the camera matrix: HTM vf12 0x1102720 copies 64 bytes from vf16 of [tm+0x658]+0x108 (store at
  0x11027c2). +0x740 is its forward with pitch (MSM2 rt140: xz 0.985, y -0.175), not a horizontal forward. Ported
  tmInput now writes cam_ there; host tm740.y -0.052 (the start pitch the run takes from GTA's hand-over row).
- HTM vf12 0x1102720 (start of MSM2's frame) writes +0x6e0 actor matrix, +0x720 camera matrix, +0x7a8 / +0x7b4
  = MoverStandard vf16 velocity (r8 0 / 1), +0x7e4 dt and the macro flags +0x7d0 (0x110304e, its only writer). In
  frame 4310 of dev/peter_fall_rt140 the order is ti_update, the jump's CheckTransitions/Motion, trk_update, the
  jump's Update. Ported now runs moverFrame and trackerFrame before tmInput, which writes the mover velocities.
  answer_diff (tracker answers at frame-1): tm7a8 same to 109 (was off from 93), tm802b5 same on all frames (2 off);
  tmNoSpeedMomentum now off at 141-142: the host's macro (from move_) sets the swing bit 0x1000 a frame after MSM2.
  First host frame of a seeded run: TM fields 0 (no tmInput before it). rt140 tse_game path: same to 145, 0.69 m
  apart at 419, path error mean 3.59 -> 3.69 m.

## 10-02 11:20 crawl mover (row 121): what MSM2 sets while crawling

- Move: MoverStandard_Move 0x35145b0(mover, disp, facing, 1, 0): +0x77c |= 1 (not read by the ported mover),
  facing 0x3514d60 (+0x680 = Normalize(facing) unless all components <= 0.001), +0x110 = actor position, 0x3511d80
  (unless +0x77c bit 1, or bit 11 without the arg: the actor's forward turned to +0x680 within the plane of its up,
  refUp when they are within 0.999), then 0x3509a00 queues actor + disp. HostMover's queue (queued = actor) is
  the same move.
- Up: the crawl activation 0x13dae60 sets mover +0x624 = 1, so Orient (vf24) turns refUp +0x60c toward the
  surface normal +0x600 with the +0x5e8 spring; the actor's up follows (+0x628 = 2). The stand-in's RotToward with
  +0x5c8..+0x5d0 is the facing turn of the Move driver (step 7), not the up.
- BodyCrawl init vf0 0x1530980: timer +0x160 = 0.5, +0x170 = (old & 0xf9) | 1 (corner pull on), handles 0xffff,
  +0x158 = hero cache; with config record r = 0x107c610([cache+0x80], 6) (r+8 = 0.3, wall-probe.md): shapes
  {low, high, radius, forward offset} [0] {r8, r12, 0.75, 0}, [1] {r8, 0.8, 0.75, 0}, [2] {r8, 1.8, 0.75, 0},
  [3] = [4] = {r8, r12, 0.75, 0}, blend from +0x120 {r8, r8 + 0.2, 0.1, 0} (+0x130 copy). Shape 0 needs
  0x14541f0(actor) (the host's corner hunter answers false); bit 1 is never set; bit 2 only by 0x1531310 /
  0x15316a0 / 0x1531710, whose only reference is a registration in 0x183620 (script). So the hero crawls with
  shapes 1 (walls) and 2; r12 is not needed and is not recorded (wh_shapecfg never fires in the test set).
- Crawl mover settings in wc_move_m (falls_landings, 254 frames) against hero_mover.tmv: capsule +0x70 0.3, +0x74
  0.775, +0x78 0.025 (ulp noise frame to frame: recomputed), probe radius +0xa4 / +0xc8 / +0xec 0.0125, +0xa8 0.3,
  +0xf4 -0.775, +0x88 5 rounds with +0x89 1 (body offset in world space), +0xb8 1 (probe offset in world space),
  +0x100 1, +0x154 0x2060000, rates +0x5c8..+0x5d0 (-1.5, -15, 5.236), +0x5f8 -0. HMM 0x350b270 is a capsule
  setter of this shape (+0x70, +0x74 * scale, +0x78, +0xac, +0xa4 = min(r/2, cap), +0x88 = 5); its crawl caller
  is not found yet. HMM 0x10bb120 (crawl mode) swaps the processors and adds WallCrawlPerchClearanceChecker.

## 10-02 12:30 wall crawl on the hero HostMover (row 121)

- HostWallCrawl no longer has its own mover (Mover struct, crawlMove, RotToward pose, SurfaceW, finish): it drives the
  hero HostMover. Ported in port/mover/standard.cpp from the decomp: SetUp 0x3509be0 (+0x5f4 = -up, +0x600 = +0x60c
  = up; so +0x5f8 is -up.y, not a setting), SetFacing 0x3514d60, QueueMove 0x3509a00, FacingTurn 0x3511d80 (snap
  branch; the spring turn and the rider turn abort), Move 0x35145b0, MovePose 0x3514690 and Teleport 0x35130e0
  (via 0x3513310). New MoverStandard fields +0x438, +0x5c8, +0x5f4, +0x680..+0x69c, +0x747.
- HmmMode(true) = HostMover::crawlStart: the wc_move_m crawl settings written under masks (standing words saved),
  BodyCrawl as 0x1530980 builds it (shapes {0.3, 0.8 / 1.8, 0.75, 0}: radius .data 0x99c187c = 0.75), the crawl
  surface processor reset. HmmMode(false) = crawlEnd restores them. The mover job (queue, body, ground, surface
  rays) runs in every crawl state's frame between the corner hunter's two phases; ported's moverFrame skips its
  own step during WallCrawl. Crawl Enter sets +0x154 bit 2, so the ground record takes the actor's row 1:
  HostMover::ActorBody answers the hero pose's row 1, scale 1.
- The crawl shape always overlaps the crawled face (0.75 radius from 0.3 m off it). The box test's capsule cast now
  follows CollisionWorld::capsule: an overlapping capsule hits at 0 only while it moves into the box. A first
  version that swept 5 spheres and skipped only the spheres starting inside hit the face with the outer ones and
  held the hero 0.33 m off it through WallRunToWallCrawl (then a 0.29 m pop into Move). With the engine's rule the
  hand-over is on the face and ToWallRun's exit ends 0.40 m off the face (the root motion alone ended 0.08 m in).
- wallcrawl_host (now with mover.cpp/surface.cpp, hero_mover.tmv as 4th argument, box world capsuleCast/overlap):
  40 checks, 0 mismatches. mover_host 985,302 checks, the 3 one-ulp +0x110 mismatches it had before this change.

## 10-02 13:05 crawl body filter, new bodies on the mode switch, ped offset (row 121)

- Crawl body filter (STAND-IN, msm2host/mover.h HostBody): MSM2's crawl body hit nothing in all 501 recorded crawl
  Move frames (wc_move_m +0x1a8 = 0, contacts +0x160 / +0x178 = 0; testset.1002-1015 falls_landings 254, swing_hang
  160, zip_wall 85, swing_walls 2; data/scratch/perch-issue/crawl_hits.py). vf14 0x1531170's +6 | 0x200 is a
  collision layer bit of the request's filter word (0x2bf69e0: u16 +6 & 0x7ff | layer bits); 0x5484a10 is only the
  profiling label. Which layers it leaves out is not located, so requests with it answer no hit. An engine-cast
  experiment that ignored overlaps let the crawl shape catch on a coplanar seam 0.46 m above the hero and changed
  frames before the crawl: reverted.
- MSM2 creates new body processors on every mode switch: 0x10baf90 (standard) and 0x10bb120 (crawl) add them through
  0x28a42c0; MoveProcessorBodyStandard vf0 0x35234d0 (also run first by the crawl's vf0 0x1530980) sets start = the
  actor position, both cast handles 0xffff, the rest 0, and creates its MoveProcessorBodyStandardHistory (ClassInfo
  0xc22be80), whose vf0 0x3523400 sets last = prev = actor position, up (0, 1, 0), no ends, radius 0, frozen 1. So
  the first body frame after a switch has no capsule morph. Ported as mv::BodyInit (crawlStart / crawlEnd copied the
  other body before; the standing body then depenetrated the 0.025-radius crawl capsule history: 0.42 m push).
- MSM2 hero on the face while crawling: mover +0x440 = 0.00 in 432 of 501 crawl Move frames. At a wall exit to jump
  (zip_wall 9384, face normal -z) the hero_update position stays the same for 6 frames while the up turns in 4, then
  launches 0.235 / 0.220 / 0.156 m per frame (data/scratch/perch-issue/crawl_exit.py). OPEN: the host pushes the
  standing capsule (radius 0.4, axis on the face plane) 0.4 m off the face in ToJump's first frames: the engine cast
  reports the overlap as a hit at fraction 0 (the 0.001 nudge of vf16 and ToJump's target 0.035 m into the face are
  closing), and vf11 pushes out by radius + skin. MSM2's Havok cast does not; its rule for starting penetration is
  not located. A kTouch closing tolerance in castPrim removed the frame-29 push only (still a hit on the edge above).
- ported.cpp: during WallCrawl pos_ stays the ped's (obs) position; taking it from the mover actor (the crawl pose)
  kept the wall run's ped-to-mover offset (0.308 m) through the whole crawl, the ped ending 0.31 m inside the face.
- tse_game (air.pad at 145.888 -1208.345): frames 0-28 equal head's (wall run, crawl to the face); ToJump at 29,
  0.40 m off the face from 31 (head stays on it), jump 38, fall, lands at 126 (head 126). Sheet
  data/scratch/perch-issue/crawlmv/sheet_s.jpg: wall run, crawl up the concrete face, turn, jump away.
- wallcrawl_host 40/40; wallcrawl oracles, corner replay, body_oracle, mover_oracle, surface_host/oracle pass;
  mover_host the same 3 one-ulp +0x110 mismatches as head.
- 13:35 The ToJump push is the overhang: on a plain face (wallcrawl_host box, the engine's overlap rule) ToJump holds
  the hero on the face while the up turns (frames 43-46), as MSM2 at zip_wall 9384. In tse_game the frame-29 hit is
  vf16's 0.001 nudge along the actor forward (up the wall) into the coping 0.46 m above the hero, which the standing
  capsule (ends 0.86 / 1.3 m, radius 0.4) starts inside; the push then repeats as ToJump's target returns to the face.
  No recording has a crawl exit under an overhang, so whether MSM2's cast reports that start overlap is open.

## 10-02 13:40 wall crawl MSM2 reference for a side-by-side

- Every Peter crawl in a recording sits 300-1200 script frames into a long chain (swing_launch 379/485, high_swings
  1143, peter_zip_wings, web_wings), which the GTA side does not reproduce; Miles' (zip_wall 1212, falls_landings
  1803) too, and the hero must match.
- MSM2 goes WallRunMove -> WallRunToWallCrawl when RT is released during a wall run (high_swings 1143: rt 0, stick
  14000/32767; RT again at 1176 -> WallCrawlToWallRun). Port: CheckTransitions' ledge_path (d.released) ->
  LedgeCheck = TryWallCrawlTransition, wired on the host (wallrun.cpp, ported.cpp requestFromWallRun).
- Dev pad data/scratch/perch-issue/crawl_dev.{pad,json}: high_swings' lines 1-9 (and its 02:56 pad_ms), the second RT
  line cut at 2339 ms (the 02:56 take wall-runs from 8421 to 8977 ms game time), 2.5 s stick forward, 1.5 s
  neutral, A, 3 s neutral. Take dev/perch-crawl1 waits for the msm2 lock (the test set records on msm2b).
- 14:16 The host enters the crawl from a wall run only on the RT release (CheckTransitions ledge_path, needs timer220
  = 0). OnEnter sets timer220 = 0.75 when the wall info is < 0.2 (a sideways entry), so the host's sideways run at
  sbs/high_swings' spot (159-184, vel_dir.y 0) never crawls. MSM2 scan of 5 Peter sessions (wr_release.py): RT-release
  crawls only from up-runs (high_swings 1142); most WallRunToWallCrawl entries have released 0 (another caller). The
  reference pad now uses the air entry (0x112bed0, hosted): jump off the peter_tower roof's parapet into the facade.

## 10-02 14:20 GTA ped rotation from Output up/front

- host.cpp set only SET_ENTITY_HEADING, so a posed hero (crawl: up = wall normal) stood upright in GTA. Now
  SET_ENTITY_QUATERNION from (front, up) (coords.h entityQuaternion; camRotation degenerates for a vertical front),
  Output::pos = feet + up * kPedOrigin (tse_game draws the ped there), read back with the last frame's up (drawnUp_).
- GTA probe pedrot-20261002-142824 (one-shot sets on Trevor standing): pitch 60, roll 90 and the 90 deg quaternion
  show on the frame, GTA stands him up within 0.5 s (GET_ENTITY_PITCH 0 after 2.5 s); the host sets it every frame.
- tse_game A/B (same tree with/without): high_swings and peter_swing_launch frames.csv byte-identical.
- anim-blend 4722 is not the hero frame: MSM2's hero up is (0, 1, 0) through peter_swing_launch's launch (172-240).

## 10-02 17:30 street 3623 drop at crawl-to-wall-run: capsule cast starting overlaps

- Cause (offline, street pad in tse_game): WallCrawlToWallRun's LeaveCrawl switches Move to the standing body
  (capsule 0.86-1.3 along up, radius 0.4, 5 rounds). Its axis lies in the crawled face; a step with any closing
  component hit at t = 0 in CollisionWorld::capsule, and body Slide -> SlidePush -> PushAlong pushed along the axis
  (down) by r + skin = 0.403 m per round: 2.0 m in one frame. The box world never closes on its axis-aligned face.
- MSM2: 14 testset WallCrawlToWallRun turns on faces tilted 2.4-6.6 deg move out 0.51-0.54 m with steps <= 0.143 m;
  ToJump holds the face 6 frames (zip_wall 9384); the crawl body hit nothing in 501 crawl Move frames while its
  shapes overlap the face. So the body cast (0x2c00830 -> hknp shape cast 0x2bf0670) does not report starting
  overlaps. castPrim now returns no hit for a start more than kOverlap = 1 mm inside (below that it still touches:
  float positions round by up to 1.2e-4 m within 4 km).
- ToWallRun HmmCrawlExit: 0x350cf90(HMM) is the mover; OnEnter sets +0x154 bit 26 (body Begin skips its Morph
  once). Ported; it alone did not cure the drop.
- Street run (overhang_pen): no drop, no pop, wall run re-entered 0.59 m off the face. wallcrawl_host and beam_host
  test worlds follow the rule (box ToWallRun 11 frames instead of 16, exit 0.35 m off; 46 checks pass).
- tse_game A/B (head vs this, 7 configs): peter_swing_launch, peter_fall_rt140(_perch), peter_jump_zips same state
  sequences (max step equal to 1 mm). swing_jump_chain diverges at a rooftop hop (738: old run deflected sideways in
  the air by a starting overlap, 0.09 m at landing); high_swings / corners_turns diverge by mm in swings and then
  chaotically. high_swings reaches an area without ground (z < 0 from frame 532 in both runs; both fall down through a
  slab at z 22.5, old 1189, new 1242); the new run then falls forever. Pre-existing, not from the cast rule.
- Street (start 125.5,-887.5,48.5 h160, overhang.pad, tse_game): head max one-frame step 2.042 m at 80 (crawl, drop
  below the cornice band); this branch 0.240 m (a jump). Contact sheet data/scratch/perch-issue/street_crawl_sheet2.png
  (top head, bottom this: the hero stays at window height through crawl -> wall run, then over the cornice).
- With kOverlap = 1 mm (merged): tse_game frames.csv byte-identical to head on peter_swing_launch, peter_fall_rt140,
  peter_jump_zips, peter_fall_rt140_perch and swing_jump_chain (the 738 hop divergence above was a < 1 mm overlap).

## 10-02 17:50 wall crawl side-by-side (sbs/peter_wallcrawl.json)

- dev/perch-crawl1 lacks zip.spec (zip_p_enter) and state-machine.spec (HeroStateJumpLocal_OnEnter) that sbs_host
  msm2rec needs. dev/perch-crawl2 (same pad, + both specs): spire jump 81, fall 102, land 125, walk-off fall 136, air
  zip 142, swing jump 157, fall 203, WallGrasp 221, crawl Enter 252, Move 277, Idle 319, ToJump 379, jump 385.
- sbs_spot.py: WallCrawlEnter and WallCrawlToJump count as wall states. Best spots (window 0-400) pass the heightmap to
  228-390, but tse_game is 13.6-15 m off MSM2's path: it lands at 125 and stands (the landing hands back to GTA's
  ped, which keeps no momentum; Peter's JumpLand carries him 1.3 m over the roof edge, Fall 136), so the A at 141 is
  a ground jump, not the air zip. A 6-frames-into-a-walk-off drop check in sbs_spot found other spots, same stand.
- Next take, crawl_dev3.pad: the air zip A 0.33 s after the takeoff (before the roof), so nothing touches the ground
  before the crawl.
- ToWallRun host: MoverFlagsSet/Clear now set/clear mover flags2 0xa0 (0x119e1c0/0x119e210, gravity off), like
  WallGrasp; wallcrawl_host 46/46, the box turn exits 0.56 m higher.
- dev/perch-crawl3 (crawl_dev3.pad: straight spire jump, air zip 0.9 s after it, a second air zip 0.65 s later, stick
  x 7000 through both): Jump 61, Fall 75, WebZip 86, SwingJump 94, WebZip 112, SwingJump 119, WallGrasp 130,
  WallCrawlEnter 150, Move 167, Idle 193, ToJump 240, Jump 246. One zip reached the wall at |vy| 13.4-14.9 > the
  grasp's 12 m/s (TransitionWallGrasp maxV), sliding down it; the second zip near the apex plants at |vy| ~0.
  Sheet data/scratch/perch-issue/crawl3_sheet.jpg (looked: spire crouch, jump, zips, plant, crawl up, jump off).
- sbs/peter_wallcrawl.json, window 0-270: sbs_spot rank 1 (-903.5,-325.5) h173.1, path 0.73 m mean (max 1.59),
  height 0.44. tse_game: the same state frames as Peter (61/75/86/94/112/119/130/246), grasp +5.43 m above the start
  (Peter +5.27), crawl end +8.98 (+8.88). Sheet data/scratch/perch-issue/wc_tse_sheet.jpg (looked: roof, jump to a
  glass tower, zips, plant, crawl up; at 200 the camera shows the facade without Trevor).

## 10-02 19:00 ToWallRun out-motion: graph +0x54c in the root frame

- MSM2 (testset exports, 54 turns): WallCrawlToWallRun moves out 0.537 m from the face in all but 4, whatever the
  turn length (7-22 frames): the out-motion is linear (0.05-0.15 m/frame with the clip rate) and stops dead at 0.537,
  the ProbeStep clamp to the target 0.5 * side out (Hover = config +0xb0 = 0.5 on a vertical face, side 1). Hero
  xform (hero_update, web_zip 7369-7378, air_tricks 5338-5342): up turns 0 -> 90 deg during the out-motion while
  the world step stays along the normal.
- Host (box world) moved out 0.35 m: the step is A * gv * side, gv = graph +0x54c. The ToWallRun clip's root pitches
  90 deg (gq x 0 -> 0.707 by the blend); wallcrawl.cpp's own frameRoot returned the step in clip space, so A
  (rotating with the root) bent it upward (across part 0.090, 0.084, 0.073, 0.057, 0.035, 0.010). SwingAnim::frameRoot
  (ported.h) gives it in the root's frame at the step's start (+0x54c). wallcrawl.cpp now uses that one; box turn
  0.090 m/frame out, clamps at -0.537, then up (MSM2: 0.537).
- graph_facing.h Layer0FrameRoot (pivot dismount, ledge vault, vault dismount, scaled ledge) is a third copy in clip
  space; same for any clip whose root rotates.

## 10-02 20:15 Ground wall engage 0x112b6c0 (323079ba)

- Port: msm2::wallcrawl::GroundWallRun (vf201 0x112b700), GroundCrawl (vf202 0x112baf0), GroundEngage; RE notes in
  docs/re/abilities/wall-crawl.md (Entry). The host had no ground to wall path at all (test set: 53 ground to wall
  run, 32 ground to crawl).
- entry_oracle ground mode: 0x112b6c0 runs for real through the fake TM's +0x648/+0x650, recorders for the binding
  lookup 0x29e1050 / held 0x29decf0, option 0x3603cd0, attach 0xf60490, ActorPosition 0x29ba760, vf+0x660, the
  wall run request ctor/fill/up and RequestTransition(0xb25edc0). Seeds 1 and 2, 1M each: 0 mismatches (4.5k wall
  runs, 78k crawls taken). The oracle's Rng gave seeds k and k + 1 the same stream shifted by one draw; seeds now go
  through one splitmix step.
- Host: HostWallCrawl::groundEngage (request only) and enterGround (Enter's activation, OnEnter, batches) in the
  state's first frame from step(); HostWallRun::requestGround feeds vf201's request to the WallRunEntryRequest
  overload. ported.cpp: groundWallCheck after the jump check and before the free-run launch (Idle runs +0x640 last,
  Run vf27 before vf28's free run); wallRunEntry_ / crawlEntry_ as launchEntry_. HostTmInput keeps a Track of the
  kWallRun tag 0x74465ea1 for 0x29decf0 (query {0, 0.4, 0}, the same as free-run's sprint test).
- Config +0x1a8..+0x1bc: no hook dumped it. wallcrawl.spec wc_aircfg now covers 0x112b700-0x112bf50 with
  `post ground rax+0x1a8 0x18`; wallcrawl_tuning.py writes TSWC0005 (wallcrawl.twc5) once dev/perch-crawl5 exists.

## 10-02 21:45 WallCrawlTracker 0xf5cff0, dev/perch-crawl6

- The host answered WallCrawlTracker +0x50 with 0 (labelled STAND-IN in TransW::Tracker) and its lifecycle calls
  (EnsureTracker, TrackerReset, TrackerStop, Tracker58, TrackerRelease) were empty. +0x50 is the time the move stick
  held one direction (10 deg, magnitude 0.25); Move's request, OnEnter and motion branch on 0.2 s of it. RE in
  docs/re/abilities/wall-crawl.md (OnEnter notes). Port wallcrawl::TrackerFrame/TrackerReset; host keeps the
  component as std::optional on Core, its frame runs in tmInput() before the HTM input update (vf12 order).
- wallcrawl_tracker_oracle: 0xf5cff0/0xf5cf40 for real, StickWorldDirection patched (all 9 arguments checked):
  1M cases 9.05M checks 0 mismatches. Mutants: 0.25 >= mag, 10 deg +-1 ulp, > vs >=, Eq0 vs == 0, ref = mag: all
  caught (the ulp ones after adding edge cases with ref 0).
- wallcrawl_host 46/46. tse_game on sbs/peter_wallcrawl (now dev/perch-crawl6, window 0-470): head and tracker builds
  identical within 1 cm.
- dev/perch-crawl6 (crawl_dev3 pad, 60 fps take, frame step p50 16.7 ms, 3/685 > 25 ms): Jump 101, Fall 128, WebZip
  155, SwingJump 171, WebZip 211, SwingJump 227, WallGrasp 253, Enter 293, Move 325, Idle 373, ToJump 442, Jump 450.
  tse_game from the same spot: jump 101, fall 129, zip 154, swing_jump 170, zip 210, swing_jump 226, wall_crawl 252
  (graph: grasp 253-291, Enter 292-323, Move 324-371, Idle 372), jump 450. Height/range from the start (path_cmp.py):
  mean 0.68 m, max 1.51 m (the ped origin sits 1 m along the wall normal on the wall); feet about 0.4-0.6 m above
  Peter's at the top, 0.25 m of it a rise after Idle starts (Peter 0.03 m).

## 10-02 21:50 Crawl processors from HostMover

- TransW::BodyProc answered MoveProcessorBodyWallCrawl +0x160 with 0 (STAND-IN) and GroundProc with true. Both
  processors exist while HeroMoverManager is in crawl mode, so they now answer from HostMover: crawling, and +0x160
  is the ported mover::BodyCrawl::timer (vf0 0x1530980 sets 0.5; vf11 0x1530b70 clears it on a frame with no crawl
  cast). FromWallRun GroundProcClear zeroes MoveProcessorGroundWallCrawl +0x778 (hm.surface.off); Corner
  BodyProcExit sets the timer back to 0.5 (0x1531660).
- wallcrawl_host crashed after 461b235c (CameraEnter now cuts): GtaCameraWorld::controller reads the hero's
  HeroTraversalTracker image, which the test never set. The test now calls world.frame with a CameraHero per frame
  (zeroed tracker image, as camera_host). 46/46, output identical to before.

## 10-02 22:15 Crawl Idle overshoot: the outro starts unsynced

- tse_game on sbs/peter_wallcrawl: at the Move -> Idle stop the host rises 0.25 m over 13 frames, Peter 0.03 m over
  3 (export 373-376: 0.014, 0.008, 0.007). Idle moves the hero by graph +0x54c (IdleSharedMotion 0x13e74d0), and
  both games request the same class at the same frame: Crawl_Outro 0x942cec71 from Move 0x13e9ef8 (recording 4051 =
  export 371; data/scratch/perch-issue/crawl_req.py).
- Crawl_Outro: select by index (var 0x33655333) over two 1-D blends (var 0x0deb9e3f, one child each), clips
  0x1da1e68c and 0xe1210941, 31 frames, 0.249 m forward each; then Crawl_Idle 0x71907ee3 after 0.35 s. Class flags 0
  (0x200 clear: phase sync on). Both clips have sync tracks over exactly their motion frames (1da1e68c 0 -> -128 over
  frames 0-6, e1210941 0 -> 127 over 0-10, flat after), the move clips periodic ones. The host plays 1da1e68c from
  clip time 0 (steps 0.009, 0.023, 0.030, 0.030, 0.023, 0.009 at 60 fps = the clip's 30 fps steps halved).
- wrx_anim_inst (0x28b6720 instance dump) at 4051: the new outro instance has phase 0 and +0x3f8 = 0.3295, the move
  instance's phase at the request (the move instance's own +0x3f8 is the Enter's last phase 0.6973). Graph::Clock's
  first pass runs with updates 0, so no node syncs and the outro starts at 0. MSM2 starts it at the synced frame.
- ToJump (442-449): the host's frames.csv origin moves about 1.4 m while Peter's position is flat. That is the origin
  convention (feet + up x 1 m, up turning from the wall normal to world up), not feet motion. The jump that follows
  matches per frame (0.036 m horizontal, 0.082 / 0.078 / 0.076 m up), one frame early (host 450, Peter 451).
- Where the start sync comes from (AnimGraph_BlendTime 0x28cff60, the request's blend and first clock): [rsp+0x38]
  is the request parameter's +0x20 record, null for the hero's requests (0x28c7080 called with r9 0 and no
  parameter). When it is set and its phase >= 0 it is copied into the layer slot's record +0x1c..+0x2f (phase < 0:
  +0x1c = -1). Either way, unless parameter word bit 0 ([rsp+0x30]), r14 = slot + 0x1c (0x28d0429) and the first
  clock fn_28db140(in, 0, 0, 0.0, src = r14, skip) runs with that record as the sync source. skip (0x28d04d0..0x28d0525) =
  1 xor (src && src->phase >= 0 && graph +4 bit 8 && !(class flags 0x200) && (flags 0xc00 || !byte [rsp+0xd0])).
  So a new instance syncs to the layer slot's record whenever it holds a phase. Open: where slot +0x1c is written
  (the layer's current window each frame?). 0x28d03af writes the previous current instance's phase into the new
  instance +0x3f8 (the 0.3295 at 4051).
- Slot +0x1c's writer: the layer advance fn_28d4b80 clocks the layer's instances in order (fn_28db140 at 0x28d4e57,
  src = [rsp+0x58], the previous instance's returned record; skip byte from the instance's +8 bit 1) and copies each
  returned record into slot +0x1c..+0x2f (0x28d4e69). So at a request the slot holds the newest instance's window from
  the last advance (the move clip's), and the new instance's first clock syncs to it.
- Tried in the port (not merged; data/scratch/perch-issue/request_sync.diff): a per-layer slot record that Advance
  sets to each clocked instance's window, and Request's first clock Node(root, 1, &slot) when slot.phase >= 0 and
  the class lacks 0x200. animgraph on testset.1002-1507 vs head 3db9a1f2: swing queries 24545/24545, events
  1250/1250, windows 1016/1016, root deltas 3777/3779 all unchanged; other callers 127356 -> 127349 exact (approx
  135153 -> 134042). The 7 are zip_back frames 9235-9236, class 0x1605bdfa (Miles, flags 0) requested at 9233 from
  0x1318ca8 after 0xafd5ec47 (9199, flags 0): MSM2's layer time runs from 0 (0.0655 at update 4, 0.0872 at 5), so
  MSM2 did not sync it; the patch synced it near the clip end (0.0517 = duration). The layer advance fn_28d4b80 has
  its own per-instance sync chain (src = previous instance's record, conditions on the previous instance's +8 bit 1,
  class 0x200, graph +4 bit 8, a mode word at [rsp+0x118] and the slot's state at 0x28d4d9c..0x28d4e37). The port
  does not model that chain, so the slot record and the request's sync need it ported as a whole.

## 10-02 23:15 Crawl tuning per hero (row 12)

data/scratch/perch-issue/crawl_cfg_hero.py (wallcrawl_tuning.calls, every distinct value per item) on Peter
dev/perch-crawl6 and Miles testset/zip_wall, testset/abilities_ground, dev/swing_walls, testset/swing_walls,
testset/fall_rt100: air c3f5283f0000a041..., crawl 0000c0bf000070c1..., speed 0000403f9a99193e..., mode 0, alt 1,
speed enum 0x23e and the 0x84-byte table are one value each over all sessions; override rax 0 everywhere. Miles has
no ground engage call in these (no crawl entry from the ground); WallRunConfig +0x1a8 lies in swing-port's 0x6c0-byte
run config compare (board 10469). Grasp (HeroTraversalConfig +0x80) is static: heroconfigshared TraversalConfig =
HeroTraversalConfigSunsetOverdrive; only hero_uniqueheroconfig_maryjane overrides TraversalConfig, Miles' does not.

## 10-03 00:45 AimAngleGeneratorLocal (head look) ported and hosted

- Port: port/anim/aim.cpp (update 0xf68eb0 with prelude 0xf699f0, stick source 0xf684c0, camera source 0xf68080,
  YawPitch 0xf67810; frame step AimFrame = 0xf69ea0, inlined in the component batch 0xf67600). Init per vf0 0xf67330:
  source 8, mask 0, flags 8, springs -1.35/-35/360, origin (0, 1.5, 0), +0x174 -1, +0x1ac/+0x1b0 0x7149f2ca.
- tests/aim/aim_replay: dev/aim-crawl2 (harness/hook/specs/testset/aim.spec + state/frame/input/stick/camera, the
  peter_wallcrawl pad on msm2b in a set gap) 1329/1329 updates, whole 0x1c0 image byte-exact (dt from State_Dt,
  the look origin's spring target from SpringStepV). dev/aim-crawl1 (no dt/origin hooks) 1224/1224 with the origin
  fields masked; mutation c1 -1.35 -> -1.36 fails 1224/1224.
- Callers by return address (aim-crawl2): the batch 0xf67590 (ret 0xf675e5) every frame in every state, first; then
  the air helper 0x12ed470 (Jump/Fall/SwingJump, 341 frames), crawl Idle batch B 0x13e8960 (71), JumpLandIdle/Idle
  0x1364b3c (76), pre-script 0x1204dcc (97). Traversal sources: only stick (0x10) and camera (8). +0x1bc = 1 only in
  WallCrawlMove/Idle; flags bit 5 only before the script.
- Host: msm2host/aim.{h,cpp} HostAim, one per hero in ported.cpp; aimFrame() runs the batch (frame step from macro
  0x4000 and mover refUp, update over xf_, cam_, the stick) before the states; HostWallCrawl Idle and HostBeam's look
  update it again and read yaw/pitch; beam's AimFlag sets bit 5. STAND-INs: no head/body joint read (origin = hero
  origin; only point sources aim from it), the non-stick/camera sources decline. Air (swing-host) handed over.
- wallcrawl_host 48/48, beam_host pass; tse_game on sbs/peter_wallcrawl: states and frames.csv unchanged (the angles
  only feed crawl Idle's look blend variables 0xb9381d66/0x9de5bef1/0x18f48f09/0x2be47be1).
- 01:00 Joint tracks rebaked (anim/bake_joints.py, 11 joints: + aimTarget 0x78d9813a, head 0x37519912, a_body, wrists,
  feet; peter 3000 / miles 4037 clips). SwingAnim::posedJoint = the layer-0 pose before frameStart's advance
  (entityPose_, what Anim_JointMatrix 0x2b15dc0 reads). Crawl AimBone / Bone and HostAim's head origin and look joint
  read it (0xd3491188 is on neither skeleton, so the origin is the head). tse_game crawl frames.csv equal to head.
- 01:05 dev/perch-crawl6 replaced by dev/peter_wallcrawl in wallcrawl_tuning.py (wallcrawl.twc5 regenerates
  byte-identical from testset/zip_wall dev/ground_jump dev/peter_wallcrawl) and the docs.
- 01:50 Crawl stand-in audit (tse_game instrumented on dev/peter_wallcrawl's crawl segment): the ones that run are
  Enter HeroMove (LiftFeet 0x350d190, 32 calls), TuneMoverCheck (1), Layer0Restart (1), Contacts (119). RootHold
  never runs; ClipParam/ControllerParam only for clip 0x428afc8e (MSM2's wc_param hook: 0 calls). Random draws from
  the shared Xorshift128 state (.data 0xc149df8); Layer0PinTag / RequestPinTag pin the tag on the host graph
  (Graph::PinTag 0x28daca0); TuneMoverCheck (the hero's VolumeHunter 0xc20f1e0 level volumes) and Contacts
  (CVCResolver 0xc22b880, MSM2 characters) are GTA-world differences, not stand-ins. wallcrawl_host,
  wallcrawl_shared_oracle, wallcrawl_move_replay pass.
- MoverManager lifts (port/mover/lift.cpp, msm2/mover_lift.h): MoverLifts = manager +0xd18..+0xdb3 (capsule channel
  d18 target / d24 current / d30 rate / d34 world / d36 ceiling -> capsule.offset +0x4c, +0x89; probe d38.. ->
  +0x8c/+0xb8; d58.. -> +0xbc/+0xdc; d78.. -> +0xe0/+0x100; radius blend d98..dac -> capsule.radius, +0xec, +0xf4;
  db0 -> pushSpeed). Setters 0x350d190 / 0x350d2f0 / 0x350d4b0 / 0x350d030 (zero-target forms 0x350c8e0 / 0x350cab0
  / 0x350cbb0 / 0x350c7e0); update 0x350daf0 steps with StepTowardV 0x3114020 (shared now, rope.cpp uses it) and
  clamps the capsule lift under recordC's ceiling in the actor frame (identity .data 0xa019980 without actor).
  tests/mover/lift_oracle: 300000 chains, 0 mismatches (manager lifts and whole MoverStandard). The oracle writes
  the identity at 0xa019980 itself: the file has only its first 1.0, a static initializer fills the rest.
- 02:20 Lift block, rest of the manager side: radius setter 0x899210, constructor block (0x350a950: zero channels,
  radius 0.4, scale 1), wall feet (0x350d190/0x350d2f0/0x350d030 world 1 rate 0), body size vf16 0x350b270 without
  the deferral (size at +0xdd0 scaled by actor y/z, radius blended over 0.25 s, capsule/probe sizes and filters),
  hero joint lift (0x10bbd60; HeroAnimMovePillTracksJoint handler 0x10bad20 sets +0xf40). lift_oracle 300,000
  chains with all 11 call kinds, 0 mismatches; mutations (body radius time 0.5, +0xd4 0x12) fail 2055/5000 chains.
  lift_replay (mover_lift.spec, hero batch pre/post) built, waits for msm2-harness's post-05:00 dev takes
  (peter_wallcrawl, swing_walls). Host wiring held back (data/scratch/perch-issue/host_lifts.patch): ~40 exe
  callers set or clear the channels (0xf38cd0 clears all three); hosting some leaves offsets stuck, so the callers
  seen in the takes go in together.
- Crawl: HMM +0xd24 is the capsule lift (LeaveCrawl's feet are {0.5 up.x, 0.5 up.y - h, 0.5 up.z}, FromWallRun fades
  it into HeroMove 0x350d190); the host had written it to exitVel and read the mover velocity for it. Renamed
  HmmFeet / HmmCapsuleLift (lift, liftLocal); both no-op STAND-INs until the lifts are hosted. shared, fromwallrun
  oracles and wallcrawl_host pass.
- 02:15 Crawl entry's 30-degree limit reads MoverStandard vf17 0x350f180 = +0x2f8 (published surface normal), not
  the hero's up. ToFall's velocity is HeroMoverManager vf22 0x350b810(0.1, off platform) = vf29's history average
  (vf23 also normalizes it into a temp vf22 drops); port/mover/history.cpp AverageVelocity, AverageSpeed on top.
  history_oracle +1M velocity cases 0 mismatches (swapping the delta fields: 14536/20000). HostWallCrawl takes
  ported.cpp's history_.
- 02:30 Crawl clip parameters: 0x28d8c00 = 0x28d8b10 mode 1 on the instance (+0x16 binding count, +0x28 table, +0x20
  blob; binary search, list indirection on flag bit 0, target & 0x7fff). Graph::InstanceParam, BoundBits wraps it;
  instance_param_oracle 5222 lookups (852 through lists) 0 mismatches. MSM2's wc_param hook saw 0 calls in
  dev/peter_wallcrawl (only clip 0x428afc8e reads them).
- 02:40 No-op audit: tse_game with a counter in every empty adapter, peter_wallcrawl 0-470: 57 run. Real logic wired
  (Corner MoverStop = mover::Hold 0x3514aa0, TM +0xb68 = frame value, mover +0x634 = constraint handle). Lift family
  (HMM reset 0x10bae50 reads +0xf38, 0x10ba850 clears the +0xef8 capsule blend, zero forms 0x350c8e0/0x350cab0/
  0x350c7e0, Grasp feet x39 per crawl) labelled STAND-IN until the lift hosting. Absent systems named in wallcrawl.h:
  HeroTargetTrackerGame (+0x2e60 origin offset, vf11 0xf2ad20), platform component (mover +0x740, 0x3533ce0),
  IK, look-at. Left for owners: camera mode/target requests (camera-port), state callbacks/messages (0x29ba030 x50,
  0x3674ba0 x50), GraphUpdate 0x28ce350 x69 (forced evaluation; anim-blend's pose emission), GraphHold x140
  (flags48, swing-host).
- animgraph fails on head c1032d62 with the same lines as on a11e0e60 (trick 88/94, fall mode 985/1244, retag 53/60).

## 10-03 03:05 crawl graph +0x48 bit 1
swing-host's Graph::flags48 (e4b7b4b5) is on main. Crawl GraphHold writes bit 1 (Idle activation 0x13e7e60 clears,
Idle OnExit 0x13e7ee0 sets, IdleFrame sets around the graph update); crawl RootHold and graph_facing.h GraphFacing
RootHold read it, so the facing request 0x28c8f30 after crawl Idle (ToJump, ToStand) takes the root-to-end branch as
in MSM2. wallcrawl_host 48 checks 0 mismatches; ground.cpp and slingshot.cpp (graph_facing.h users) compile.

## 10-03 11:10 Codex resume: Corner driver and hero lifts

- Preserved the Corner driver replay WIP, committed c4dc1e55, rebased/queued f484049e, merged e402d3f3.
  Shared e402d3f3 `wallcrawl_corner_replay` ran all 32 sessions of testset.1003-0354: 7,801 checks / 0
  mismatches, 10 shared/driver entries and 292 frames. Four sessions reach Corner: peter_fall_rt140,
  peter_zip_wings, swing_hang, zip_wall. Evidence data/scratch/perch-issue/corner_set.log. No render; Feel pending.
- Extended port/mover/lift.cpp + msm2/mover_lift.h with HeroLifts: settle 0x10bcb40, capsule blend 0x10bc630,
  cancel 0x10ba850, hero reset 0x10bae50 and manager dispatch 0x350cfe0. Commit b60a0433 (two commits, after
  fixing the initial compile error) merged de41d92b. tests/mover/lift_oracle.cpp extends the existing chains
  with all five helper calls and checks manager/hero/mover bytes plus reset callback order/arguments.
  Shared de41d92b: 300,000 chains / 0 mismatches (2,632,405 calls across 16 kinds; 90,106 ceiling-armed chains).
  Evidence data/scratch/perch-issue/lift_oracle.log. Reset callbacks expose the existing manager virtuals;
  their body/config selection effects remain outside this numeric helper port.
- Repaired recordings recovered: shared 4c6d995e lift_replay on post0005-wallcrawl (499 batches) and
  post0005-wallrun (1,270), 19,459 checks / 4 differences, all crawl frame 5292. Radius target, capsule
  radius, half radius and negHigh change when the batch vf15 calls body-size selection; deferred +0xe14 is
  zero there. Requested hmm_size 0x350b270 pre regs/size rdx 0x20 from msm2-harness. Differences stay visible.
- Setter caller inventory (all repaired post0005 ground/dodge/peterground/wallcrawl/wallrun), streamed to
  completion: data/scratch/perch-issue/lift_callers.log. Crawl callers: WallGrasp 0x1340e82/9a/b2, LeaveCrawl
  0x13da8ce/e7/900, Enter 0x13e27df, ToJump 0x14017bc/d5/ee, exits 0x13e129f/0x1400b69/75/81. Air, WallRun,
  AirTrick2/anim-entry and the generic root mover also set/clear channels; hand off all together to swing-host.
  No plugin integration edits from this agent after migration (current ownership). No game lock held.

## 10-03 11:27 Hero body-size selection

- Ported HeroMoverManager vf15 0x10b9ff0 in the existing lift API: default/alternate/override sizes,
  actor-height and raised-body adjustments, macro/class/targeting mode selection, and radius blend
  completion when alternate mode changes. Commit 5ad4e878 merged 56dad6ad; Linux/Windows headcheck pass.
- Shared 56dad6ad `lift_oracle 300000`: 300,000 chains, 2,629,181 calls across 17 kinds, including 154,967
  selector calls, 0 mismatches. Checks engine query order/arguments, the original vf16 effects, whole
  mover, lift/body/hero bytes. Evidence data/scratch/perch-issue/lift_body_oracle.log.
- Harness handoff refined: hmm_size 0x350b270 pre regs/size/stk plus hmm_bodysel 0x10b9ff0 pre/post
  manager +0xd18 (0x230 bytes). The selector completes radius blending after the size call; replaying
  size input alone would miss that write. Four differences at repaired crawl frame 5292 remain visible.
  No render or host integration; real selector config/query coverage and full-set lift replay still pending.
