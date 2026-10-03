# port-launch log

Workstream: point launch (HeroStateZipToPointLaunch): selection, zip-to-point motion, launch window,
launch velocity, transitions out. Owns `port/launch/`, `port/include/msm2/launch*.h`, `tests/launch/`,
`harness/hook/specs/testset/launch.spec`, `docs/re/pointlaunch.md`, this file.

## Handoff

- Current (10-03, Codex launch-port): rows 59/60/61 = point launch, ZipToWall, camera shakes. Worktree
  `data/worktrees/launch-port`; host integration is swing-host's (current AGENTS/PENDING), harness/specs
  are msm2-harness's. No game or game lock held. Main already contains the point/swing perch lock delay,
  launch RootHold on Graph::flags48, and the RopeConfig asset table in `webline.tswl2`.
- RootHold audit complete on pinned `testset.1003-0354`: streamed all 33 recording folders (32 in
  tests/testset.txt plus the failed air_tricks take). `pr_motion` reads graph bit 1 on 205/205 calls:
  corners_turns 10, peter_swing_launch 15, point_launch 133, swing_launch 47. No mid-launch clear.
  Evidence: `data/scratch/launch-port/root-hold-1003/gflags.log`, exit 0. Run12 launch tests reported
  passing on its first 30 sessions by testset-verify (11:00); full-set finish remains its work.
- Completed row 60 increment: WallFrame 0x13b2630's LedgePath curve branch in wall.cpp, interface now returns a
  `const ledge::CurveXform*`. Uses real closest spline parameter (8 iterations), local tangent, world
  transform and sign flip when dot <= 0 or unordered. Processor vf21 0x13b20a0 (WallTimeToTarget) also
  ported. Extended launch_wall_oracle/query_oracle. Commit ea43f70f includes the corrected two-point
  fixture (SetFromPoints requires >=3 points; straight paths use the loader layout).
- Shared headcheck ea43f70f passed Linux/all targets and Windows plugin. Curve oracle: 100,000
  cases, 0 mismatches (16,832 straight paths; rotations/scales, other entity types, zero displacement).
  Existing WallFrame/Basis/vf10-vf40/warp/driver oracle cases all pass. Query oracle: vf21 compared on
  1,000,000 processor cases, 0 mismatches. launch_host 1294/1294, perch_host and wall_request_oracle pass.
  The first curve run stopped on the two-point fixture assertion; corrected in ea43f70f, rerun passes.
  Evidence: data/scratch/launch-port/wall-curve/{wall-oracle,query-host-checks,headcheck}.log.
  Merged cb53a4c8. No host or Feel claim.
- Row 60 vf132 completed (1bc6e209/39c7be32), shared Linux/Windows headcheck PASS. vf132 300k/0,
  region shapes 300k/0, complete vf131->vf132 chain 30k/0, vf130/vf131 600k/0. First dev run had four
  degenerate-curve NaN ceiling mismatches; fixed by preserving unordered branch semantics. Log
  data/scratch/launch-port/spline-crawl/oracle-full.log. Interface SplineCrawlQueries isolates actor,
  component, region and collision world queries; no host wiring. Queueing with docs, then remaining
  ZipToWall driver effects/hand placement.
- ZipToWall recording coverage is still absent; `pz_fpath` only records 0x90 path bytes, not the curve
  arrays. HANDOFF to msm2-harness posted 11:08: use full 0xc0 path plus lp_cps point/spline/coef/segment
  layout for a future targeted take. Markups are in tile g09; host/standalone generated placements are
  still needed. Remaining row 60 ports: ZipToGround, hand placement, driver vf21 effects,
  markup gather. Camera shake batch order remains unmeasured; no new shake recording claimed.

## Log

### 2026-09-30

- 19:20 start. Traced the CheckTransitions launch block (0x13a6136-0x13a6b9a) and 0x13a9170 from
  disassembly (data/re/scratch/13a5ae0.asm, 13a9170.asm).
- 19:31 `port/include/msm2/launch.h` (HeroPointLaunchConfig 0xf8, PointLaunchExitDataSet 0x130, exit data
  0x58, momentum 0x30, driver 0x3b0, all offsets static_asserted), `port/launch/launch.cpp`. Builds with
  clang and x86_64-w64-mingw32-g++.
- 19:35 recorded `dev/launch-1` (midtown, miles, `harness/pads/testset/point_launch.pad`, all testset specs
  plus launch.spec): 3481 frames, pl_enter=2, pl_obstacle=2, all hooks installed. Only 2 of the pad's
  5 zip-to-point attempts launched in this run.
- 19:44 `tests/launch/velocity_test.cpp` (`launch_velocity`): per launch, replays the driver at
  CheckTransitions entry with the recorded exit data set, momentum array, boost perk (r12 after the set
  getter), tracker momentum and obstacle flag; compares the blend factor, speed, time to peak, vUp
  (caller xmm8/9/14/7 at the 0x13a9170 call), exit data lo/hi selection (rbx/rdi), pre- and post-obstacle
  velocity, gravity and anim, driver +0x328/+0x39c/+0x3aa/+0x38c, and the HeroStateJump data
  (vy +0x58, horizontal speed +0x5c, gravities +0x60/+0x64, anim +0x2c, flag +0x94). Result on
  `dev/launch-1`: 52 checks, 0 mismatches. Coverage: both launches boosted (fx 2), default exit set with 2
  momentum entries, one wall-branch obstacle adjust. Mutation check: changing 1.1111112 by one ulp gives 3
  mismatches.
- Constant bits read from the image: 57.2958 is 0x42652ee0 (not the nearest float 0x42652ee1); the 0.1 in
  the special launch TTP is 0x3dcccccc while the one in the ledge test is 0x3dcccccd.
- 19:44 UpdateMotion exit direction (0x13ab400 steps 1-5 and the press timer) and SetExitDir 0x13a0630 in
  `port/launch/motion.cpp`; `launch_motion` on `dev/launch-1`: 136 calls, 28 with the window open, 10
  steered, 2 presses, 816 checks, 0 mismatches. The clamp and back-exit branches are not covered.
- 19:46 `docs/re/pointlaunch.md` split from webzip-pointlaunch.md (exact formulas, level data: launch points
  are LedgePath entity components, not SwingVolumes).
- 19:50 ZipSpeedSetup 0x139f910 and the flight step 0x13a4b10 in `port/launch/flight.cpp`; `launch_flight`
  on `dev/launch-1`: 4 setups, 96 flight steps, 684 checks, 0 mismatches. 19:51 intercept clamp
  (0x139e910 caller) added; the `pl_intercept` hook is in `data/tmp/launch.spec` pending a recording.
- 20:00 `dev/launch-2` (my dev pad, all testset specs, 1.1 GB): no launches; HeroPerchTargeting had no
  target (+0xf9d = 0) in every LT+RT window. Deleted. The input dump was also too small (slot 0xe is at
  +0x310 from +0xba80); fixed to 0x320.
- 20:20 TM_TransitionPointLaunch 0x111cb10, 0x139e3a0, 0x13a08d0, 0x13a0740 ported
  (`port/include/msm2/launch_tm.h`, `port/launch/tm.cpp`; world queries behind `TmQueries`), test
  `tests/launch/tm_test.cpp` (`launch_tm`), docs section 6 rewritten. Hooks for the replay in
  `data/tmp/launch.spec` (TM state dumps, gate 0x1139300, button 0x1048c50, trigger 0x1056720, entity
  transforms 0x3535fd0 / 0x3536b80, second handle 0x13a0700, custom launch getters). New dev pad
  `data/tmp/launch_dirs.pad`: 22 attempts of camera turn, LT+RT, neutral zip, steer direction around A,
  no swings between attempts.
- 20:35 `dev/launch-3` (pad `data/tmp/launch_dirs.pad`, specs frame + dev launch.spec, 3262 frames, 115 MB):
  one zip-to-point (normal TM path), no launch jump. `launch_tm`: 3187 calls, 15941 checks, 0 mismatches
  (1 transition data compare, 25 button checks). Mutation: one bit of the default +0x78 anim hash gives 1
  mismatch; doubling the 1e-4 moving threshold gives none (tracker speeds are far from it). The launch went
  through the gate 0x1139300; 0x1048c50 was false on all 25 calls, so 0x1056720 was never called from the
  TM. 0x1056720 is ~43 calls per frame (65 MB of the 115), so it stays out of the test set spec.
- 20:40 `launch_velocity` skips sessions without launches (0 checks is not a failure there). TM hooks
  (with the input dump fixed to 0x320 and entity handles) committed to `testset/launch.spec`; union with
  the other testset specs validated by `msm2.merge_specs`.
- 20:30 `dev/launch-4` (pad `data/tmp/launch_steer.pad`: point_launch pad with the stick varied around each
  A press; specs frame + dev launch.spec): 4 launches, 3 of them back exits (stick -1). velocity 104,
  flight 1569, tm 17171 checks (4 transition data compares, 525 button checks), all 0 mismatches.
  `launch_motion` 12 mismatches at frames 3732-3743 (exit dir +0x318): the game clamps to 35 deg from the
  base dir, the port did not.
- 20:36 Cause: `msm2::BasisFromDir` returns zero side/up rows when SmallestAxis is 1 or 2 (clang drops
  the `(&e.x)[i] = 1` store), so the angle came out 0. `motion.cpp` now uses a local copy of 0x311d2f0 with
  `float e[3]` (c432685). `launch_motion` launch-4: 2130 checks, 0 mismatches (12 clamped, 38 back).
- 20:52 Test set run (testset.new, spec union frozen before 5cba009): `point_launch` 3502 frames, 5
  launches: velocity 130, motion 2706 (42 steer), flight 2120 checks, 0 mismatches; TM skipped (no TM
  hooks). The six other finished sessions have no launches; motion and flight now skip such sessions
  like velocity does. Mutation: flipping the clamp rotation sign gives 12 mismatches on launch-4.
- 22:30 Test set (9 sessions): point_launch and swing_jump_chain pass velocity/motion/flight, 0 mismatches
  (numbers in the Handoff). Removed the local BasisFromDirection copy after the math fix (720e28d); all
  dev results unchanged. Renamed the 0x3535fd0 hook to `anim_tolocal` to fix the union conflict (93062f7).
- 22:50 Test set run by port-attach failed on abilities_ground (not a launch session). Recorded
  `dev/launch-5` myself (test set point_launch pad, frame.spec + committed launch.spec; 3 launches).
- 23:00-23:30 OnEnter 0x13a5300, vf28 0x13a8aa0 and 0x13abe50 (entity world matrices and inverses,
  not a path builder) ported (`port/include/msm2/launch_enter.h`, `port/launch/enter.cpp`); test
  `tests/launch/enter_test.cpp` (`launch_enter`): replays callees from caller-filtered hooks (oe_*),
  compares the whole driver word by word before 0x144c390 and at return, and checks every recorded
  0x13abe50 call separately. First run: 9 mismatches (the sound condition had the LedgePath bit 15 test
  inverted); fixed: launch-5 114702 checks, 0 mismatches. Mutation: skipping the target inverse gives
  1458 mismatches. `tm_trigger` is now in the test set spec, filtered to the TM's call.
- 00:45 Perch targeting resolve ported and verified on dev/launch-6 (launch_select 9442378 checks, 0
  mismatches; mutations: score factor 0.25 -> 0.26 gives 38, ties to the later record 246). First run had
  25761 mismatches: Coll_GetResult releases the handle (0xffff). ZipSpeedSetupAlt 0x139f5f0 ported; the
  velocity test no longer reads the momentum array of sets without entries (low_swings abort).
- 02:10 Run of 00:50: all six launch tests pass on testset.new/point_launch (0 mismatches), including
  launch_enter and launch_select on the test set for the first time.

### 2026-10-02 (launch-port)

- 02:45 HeroMoverManager history (push 0x350e240, speed vf26 0x350bac0) ported, `port/mover/history.cpp`;
  history_oracle 1M speed cases (813,714 past the window, 67,141 zero) and 250k push cases (3,982 wraps), 0
  mismatches; breaking before the accumulation gives 8 mismatch lines. The host pushes from the mover image after
  HostMover::step (actorDelta +0x2d4, pub178 +0x3c4, velocity +0x304; HostMover queues a move every frame, so
  +0x2b8 is set). The launch's moverSpeed is now AverageSpeed(1 s). Offline ground launch
  (ground_launch.pad, 170 -835 31 h200): 258 frames, same path as before (standing start, both speeds ~0).
- 03:20 HeroTraversalCameraShaker hosted (`Ported::shakerFrame`, before HostShakes::update). HostShakes::spawn
  takes 0x1059ff0's stopPrev: stop the shake in HeroCameraManager +0x218 with 0x298a130 (Stop keeping its own
  fadeout), and +0x218 = the new handle when it loops (0x2989f40: 0 > Duration). Spawn args: "Dive Shake"
  (+0x174, stopPrev 0, flag 0), "Dive To Swing" (+0x18c, stopPrev 1, flag 0). Inputs: velocity MoverStandard
  vf16 with r8 = 0 (platform included: moverVel(false)); the swing angle 0x1339460 with keepSign 0 (only the
  tilt depends on it, so the camera's arc is the same); tracker +0x76f bit 5 is the in-traversal bit, field
  renamed Fast -> Traversal. Offline swing run (swing_run.pad from 170 -835 90 h200) vs head 0403d6ca:
  hero path identical (386 frames), rendered camera rotated in swing 0.388 deg max (85 of 98 frames > 0.01)
  and swing jump 0.146 deg; zero in fall, air dive and gta frames. The swing-fail air dive is
  HeroStateAirDive, which does not set the dive flag (only the Fall sites 0x12d2e89 / 0x12d4e4e call
  0xf81160). The player dive (LS in the fall) aborts offline on the unhosted air dodge, in head too.

- 04:50 Processor batch B 0x139e220 ported (`ProcBatchB`, proc_enter.cpp) with IssueAirSlingValidation 0x13a00d0
  (`AirSlingValidation`, proc.cpp). The host ran only batch A, and IntroProbeHit was a STAND-IN false, so the
  intro fly never stopped at an obstacle. `launch_proc_oracle` (new): the original with its query and sweep
  calls patched to loggers vs the port, 300,000 random states (161,524 with the end pulled toward the hero),
  0 mismatches; a mutation of the flat-XZ case gives 29,047 mismatches. HostLaunch::batchB runs ProcBatchB after
  the driver's BatchB (order not measured; both read only the target and phase); SlingSweep = World::sweep;
  IntroProbeHit reads both results and releases the handles. launch_host 1294/1294; offline swr80 timeline
  unchanged. vf36 (sounds) is an engine call, empty on the host. OnExit 0x139a7a0 decoded in the RE doc.

10-02 05:00 Processor OnExit 0x139a7a0 ported (ProcOnExit, port/launch/proc.cpp; ProcExitEngine in launch.h).
  launch_proc_oracle runs the original with its 29 calls patched to loggers (fake [cache] objects present or
  null at random, next state none / HeroStateFall / HeroStateJump, handles that resolve or not) and compares call
  logs, processor bytes, mover 0x800 bytes, [cache+0x2a8] and the message: 300,000 cases, 0 mismatches.
  Mutations (0x40000 bit, F517 inverted, +0x244 not cleared) give 114,407 / 254,641 / 187,231 mismatches.
  The exe does not null-check component 0xbe27550 before passing +0x3bc (the hero always has it).
  HostLaunch::check runs it after the driver OnExit, as swing does (swing-state-machine.md): ExitTo::Fall when
  TmFall took the transition, else Other; up (0, 1, 0) (base vf40). Real: graph Restart(0), SetVarInt(0x4548da6,
  0xfe3ea8d6), tracker +0x13a = 1 (new LaunchHost::TrackerExit, ported.cpp). STAND-IN: mover (the host makes
  none of the enter-side mover writes, so Mover() is null), listener signals, [cache+0xa8]/[cache+0x2a8], the
  exit message. launch_host 1294/1294.

10-02 06:55 GTA ground point launch: launch10 (main f0fcf862) and launch11 (ped settled 120 frames, gamecam pitch +9 ->
  cam_rx -3) give gta -> jump -> gta: the LT+RT chord takes no launch, A gives a stand jump. Offline tse_game at
  170 -835 31.2 h200 with ground_launch.pad launches on the chord frame (target 184,-868.7,42.4), also with the
  follow camera pitched 9 deg down (local build). Not the cause: camera pitch, ped settling, the ignored ped in
  GtaWorld::beginFrame. Open: whether lt reaches the host on the ground and whether the perch target locks (gta-host
  adds lt / perch_lock to status and the log CSV). frameRoot's loop-wrap STAND-IN: no wrap in the offline swing ->
  wall run -> point launch run (31 launch frames); launch_host never calls frameRoot.

10-02 08:45 GTA ground point launch, launch12-20261002-071506 and launch13-20261002-083317 (lt, perch_lock/ready/found/
  count in launch.csv). The LT+RT chord reaches the host (lt 1). HostPerch's PerchTargeting has Count 0 on every
  ground() frame before the host's first entry (launch13 3017-3172, launch12 3150-3293), whatever the camera pitch
  (-0.1 to -12 deg); from the first air step frame on it has 2 (one Found), also on the ground frames after each
  landing (Count 0 only on the reset frame). launch13 (data/scratch/launch-port/reground.py: chord, A hop, landing,
  chord): first chord nothing, second chord point_launch@3360 -> beam_idle 183.8,-868.3,42.1 -> perch jump -> fall
  -> perch_enter -> beam_idle. Offline tse_game (same ground_launch.pad, start z 31.2 and 32.2) runs ground() before
  any step too and launches at frame 40 to the same beam_idle 183.8,-868.3,42.1 at frame 132. So the host matches
  offline once candidates exist; the GTA-only pre-entry difference is not dt (15-18 ms), the camera (in place from the
  first frame), the tuning (both high_swings.tst) or Ported::reset (runs on both sides). Gather reads no world, so it
  is among Gather's inputs: the zip targeting view (+0x14 Facing), the perch hunter's list 3, the hero position.

10-02 09:20 Cause of the pre-entry ground miss: the plugin is enabled from boot, so ground()'s first frame (reset) runs at
  the boot spot 195,-933 h150; demo_launch's tp freezes and moves the ped without an airborne frame, so no second
  reset. reset()'s placeCamera sets camRendered_ (ZipFrame::cameraFinal, the zip targeting's rendered camera), and
  on the ground only cameraFrame (air steps) updated it, so the targeting view stayed 100 m away. 02fac1bd: ground()
  sets camRendered_ = s.camera each frame (walking far in GTA mode had the same staleness). launch14-20261002-091615,
  plain demo_launch.py ground: perch Found 1 / Count 2 from the first logged frame, chord at 3151 -> point_launch ->
  beam_idle 183.82,-868.31,42.06 (offline tse_game: 183.8,-868.3,42.1 at frame 132) -> perch jump -> fall ->
  perch_enter -> beam_idle. demo_launch.py ground now asserts point_launch -> beam_idle.

10-02 10:05 Standing ledge (a596aa7e). 0xf32d30(trk, &ref): vmovups 0x44 bytes ref -> trk +0x54, f64 [0xc10e6e0] (game
  time) -> trk +0x98; ctor 0xf2c980 empties +0x54 (0xfa5480) and zeroes +0x98. 13 call sites (re/rawcalls.py f32d30;
  xref.py callers misses them), every one after a SetRef 0xfaa0a0, none clears it: StartFlying 0x13a12f0 step 4 and
  its copy 0x13a0560 (no direct callers), LedgePath OnEnter 0x12182b0 / 0x1218690 / 0x1218f10 and 0x12065f0,
  0x1206fe0, 0x1382e20, 0x1383430, 0x13b6ce0, 0x13b7950, 0x11ea330, 0x113ed30. Host: msm2::tracker::SetLedge;
  HostLaunch TrackerLedge = SetRef(+0x100, +0x234, 0, null) then SetLedge; Ported's ctor empties the snapshot's
  +0x54 (high_swings.tst holds MSM2 handle 0x81a4d01bafca211a at 182.0,93.7,-26.1); PerchFrame carries it to the
  post filter, OnLedge = ReachesWalking(ref, 0x81, h, 4, true, null) (abilities b617c969). The post filter's
  ground branch tests view +0x1e6 = targeting +0x23a = zip ctx f23a = macro bit 0x100000 (beam), which the host's
  macro() never sets (Perch 0x20 STAND-IN), so the branch is not reached on the host yet. tse_game beam_chord.pad
  (ground chord to the plaza beam, jump off, chord again): identical to main frame for frame; TrackerLedge fires
  once (handle 7150, t 0.5).

10-02 10:57 dev/peter_swing_launch and the webzip TM's point launch. The rt140 opening lands on the lower roof at
  script 135-149 (testset.1002-0256 136, dev 135), so RT at 140 can come after the landing (first dev take: Jump,
  JumpLand, ground jump, two point launches, no swing). RT moved to 120: Fall 118, Swing 123, ZipToPointLaunch 180,
  BeamIdle 230, WebZip 298 (sheet data/scratch/launch-port/psl_msm2_sheet.jpg). tse_game at rt140's spot with its
  takeoff seed: swing 122, point_launch 180, launch_jump 289. answer_diff kind LaunchStart (3aed1e62): MSM2 calls
  0x111cb10 from inside TM_TransitionWebZip 0x111b670 (zip_tm_webzip encloses it at 110 and 125), which calls
  +0x400(edx = its flags, r8 = 0) at 0x111ba0e after +0x450/+0x458/+0x3d8/+0x430/+0x440/+0x3f8 and before the zip
  branch; the host's air, beam, glide and early-swing webzip went straight to HostZip::start. 6198cdab: Ported::
  webZip = webZipLaunch then zipStart, AirHooks::webZip returns None/Zip/PointLaunch. After it the jump (type 0x1c,
  104-122) and fall (333-393) frames call the TM as in MSM2; rt140 and air_zip.pad frames.csv byte-identical to
  head. TM +0x7c4 (MSM2 0x08000200) and +0x7ff (1) are 0 on the host; the port reads +0x7c4 bits 0/1/2/10 and
  +0x7ff bits 2/4, all 0 in both.

10-02 12:05 Verify fb8b7822 on testset.1002-0256 (26 sessions): 18 launch_* tests VERIFIED, launch_post 1/228M on
  low_swings (frame 12316, the hero-bound race; the accept needs `post hero [[@rcx+0x10]] 0x80` on pf_post, not in
  launch.spec yet), launch_wall EMPTY. answer_diff LaunchStart after 91e85fa9 on peter_swing_launch: TM +0x7d0 differs
  at 123 only (host 0x1000 swing, MSM2 0x20 air: MSM2's swing-start webzip call reads last frame's value); the TM
  reads +0x7d0 bits 8/11/16/18/19/20, neither value has them. Flight: MSM2 13.2 m in 40 frames to the beam, host
  26.6 m in 84 frames to its roof edge (0.33 vs 0.32 m per frame); the host's 24-frame hold before launch_jump is
  the launch window waiting for A. testset.1002-1015 has swing_launch (wall-run launch, ZipToPointLaunch at 218,
  BeamIdle 258); dev/swing_launch from the same pad took another path (launch at 258, Jump 289).

10-02 12:40 demo28's 83.5 deg root step at swing -> point_launch (frame 4722, @gta-host): one frame. b0 rx -18.5
  (4721) -> -56.3 (4722, web_swing_sling_high_2h at t 0.0, weights 1|0|0) -> +26.1 (4723), then 3-6 deg per frame.
  The baked class clip's root track (trevorswing@class.ycd.xml) turns 14-27 deg per clip frame over frames 0-4,
  and the class comes from the ported processor OnEnter. demo29, the same transition 3 frames into the flop's
  blend: 21.7. So the spike is GTA's playback on the new clip's first frame while the previous blend runs.

10-02 12:45 Processor mover writes on the host (1c568588). MSM2's hero mover at the processor OnEnter (pe_enter
  m154, testset.1002-1015/swing_launch and dev/peter_swing_launch): +0x154 0x2060000, so 0x119e1c0's +0x77c |= 0xa0
  and TakeMoverBit18 (+0x50f = 1, bit 18 cleared for the flight) both act. The host's swing OnExit clears +0x77c
  0xa0 (SwingProcOnExit And32 0xffffff5f) and HostLaunch wrote nothing, so the flight ran with 0x8000: vf22's own
  fall and the placement's easing were on, and bit 18 bent moves on steep faces. Now LaunchFrame::mover carries the
  image: OnEnter MoverFlags / TakeMoverBit18, IntroAttach (+0x154 |= 1, F504 && F4ff), the hold's SetUp (+0x104
  and 0x3509be0: +0x5f4 = -up, +0x600 and +0x60c = up, from its disassembly), OnExit with the mover (bit 0, 0x200,
  0xa0 cleared, bit 18 restored, up, MoverUp, rider release 0x3533ce0(.., 0) = HostSurfaces::release(false)).
  MoverTimeScales stays a STAND-IN (hero component 0xc22b210). launch_host 1294/1294 with the image checked on
  every launch frame and after the exit. tse_game swing_launch spot (sl.pad, seeded): same state timeline as head
  (point_launch 250, launch_jump 331), z up to 0.19 m off head in the flight (318), 0.03 m after; psl.pad (no
  launch) byte-identical.

10-02 13:10 answer_diff PerchGather (c41be8a3): HostPerch::issue logs the gather's view (0x200), targeting tail
  (+0xf28, 0x98) and target between Gather and IssueSweeps; answer_diff compares them with gt_gather (pre cfg,
  ttail; post tgt) per script frame. The view is the zip context +0x14: Facing = camera forward row, OverrideAngle
  = context fov_deg, Eye = hero position. dev/peter_swing_launch at rt140's spot (tse_game head + branch): from
  the swing on, pitch and FOV follow MSM2 (168: facing y -0.27 vs -0.32, FOV 80.4 vs 80.7; 193: 86.9 vs 87.6);
  frames 93-118 differ because the host still has tse_game's flat ground camera (FOV 79.3). MSM2 holds a kind 2
  perch target from 76 to 198 (33 m ahead, 10 m down at 93; 12 m ahead, 4 m down at 180) and enters
  ZipToPointLaunch at 181; the host has no target until 264 (a ledge at 331,76,117). So no host launch there: GTA
  has no ledge where MSM2's is. sbs_spot.py gets a 'perch' check (GTA LedgePath point at MSM2's launch target)
  to place the launch side-by-side.

10-02 13:35 Launch flight shake outlived the launch (user 13:05 item 12; camera-port's 5b3cf6fa, merged first, does
  the same stop with the camera manager's calls, so mine was dropped). The flight shake
  (ShakePointLaunchFlight, looping) is released in UpdateMotion only in the window phase with +0x3a8 bit 5,
  and by the driver OnExit 0x13a6ba0 through the camera manager: 0x1062330(cm, +0x37c, 0.25). The host's
  ExitFx said no camera manager, so a launch that ends in a perch (TmLedgePerch -> beam_idle) kept the shake until
  the hand-back reset. Offline, demo_video's launch segment (tse_game 170,-835,80 h200, demo_launch.pad):
  beam_idle, jump and fall had 0.047 deg/frame mean camera jitter (second difference of the forward vector),
  as in demo30 (0.08 in GTA); with the stop 0.008 over the 60 frames after beam_idle, then 0.

10-02 13:43 StartFlying with td +0x82 bits 1/2 (from TM +0x7d0 bits 19/20, or TM flags 0x40) aborted tse_game
  ('LS has no BendableLine'), found by sbs_spot at 22.5,-1025.5 h241.9 (peter_swing_launch: point_launch 180,
  beam_idle 223; MSM2 181/230). 0xba40e0 goes to the tracker ledge entity's BendableLine component, which LS
  paths lack: no-op. 0xf32780(hero) = HeroTraversalTracker (0xb1f3990) +0x1bc = 0 (disassembly), now
  LaunchHost::TrackerF32780 (d684bd1e).
10-02 14:50 peter_swing_launch at the json spot (-865.5,-217.5,60 h32.5), tse_game answers vs dev/peter_swing_launch:
  PerchGather outer angles are ~10% wider on the host on 107/137 frames because SetupTargeting scales them by
  max(view FOV / tuning FOV, 1) and the host's FOV is GTA's at the hand-over (79.3 vs 62 deg at 93): camera
  input, not the gather. Host target (-883.6,48.1,190.1) seen from the eye: 3-7 deg lower and ~7 deg further
  left than MSM2's beam (dist within 0.6-1.1 m); selected 94-102 a 3.4 m roof ledge, none 103-149, the beam
  150-191 (MSM2 the beam 76-192). Launch 180 vs 181, dist at launch 15.3 vs 13.2 m.
  Driver OnExit with camera mode 8 and +0x3a5 bit 0: 0xf329e0/0xf32d20 on [cache+0x250] are 1-store setters,
  tracker +0x3ec = 0.1 and +0x3f0 = 0.66; LaunchHost::TrackerPerch (a1f9c9c6) replaces the stand-in.
10-02 15:20 sbs-20261002-144240 peter_swing_launch (GTA): flight frame for frame with Peter (fly phase 206, speed
  24.4 vs 25.9 m/s, arrival 217), then the host enters beam_idle at 217, MSM2 at 230. MSM2 holds the window phase
  (HandPlant_ToPerch 0xa3d840c8) for WindowMinT 0.200 (pr_rate +0x4dc from the OnEnter at 180); the host's
  WindowClipRange finds no AllowEarlyTransition 0x3bff28c9 in peter.tsag's clips 0xd0a85eda / 0x86c51f75 (class
  from MASTER; Miles' own 0x96aaf654 has it at 0.200), so WindowMinT = 0 and WindowEnd takes the ledge perch on
  the first window frame. Forcing 0.2 offline: beam_idle 229. Handed to anim-blend (graph data).
10-02 15:50 The remaining frame (offline beam_idle 229 vs Peter 230, regenerated peter.tsag): the host's window phase
  runs 13 checks, TimeInPhase 0 to 0.203 against WindowMinT 0.200, the same count as MSM2's; it starts one frame
  earlier (first window check 216, MSM2's phase change in 217). Arrival depends on the target distance (15.3 vs
  13.2 m at the launch, different ledge), so this is the spot, not the window logic.
10-02 16:10 Sling over the swing intro (demo28's question), MSM2 reference dev/peter_swing_intro_launch (Peter,
  peter_tower, peter_swing_launch's pad with LT pulses 10 frames after the RT press; pad and json in
  data/scratch/launch-port/peter_swing_intro_launch.*): Web_Swing_Intro_2LH requested at 7615, pl_enter at 7618
  with Web_Swing_Sling_Mid_2H on the same frame. So MSM2 also starts the sling over the intro. Video sheet
  (data/scratch/launch-port/sheet/sheet.jpg, frames 7600-7690): arms-spread fall at 7614/7616, upright arms-up
  sling pose at 7618, knees tucked 7622-7625, flight from 7640. The take ran at ~21 fps (48 ms frames at 7616-7618), so the pose change takes ~0.1 s.
10-02 17:05 answer_diff of sbs-20261002-163023 peter_swing_launch (main 78e2c4b3, old tsag: beam_idle 217), launch
  items: (1) tracker update at the launch frame 180 reads TM +0x7d0 bit 12 (tmNoSpeedMomentum) 1 on the host, 0
  in MSM2: the host's tracker update still sees the swing macro 0x1000, MSM2's already the launch's; speed
  momentum +0x738 grows one frame late (a running max, equal from 181; bit 12 agrees 181-229). Frame order, not
  the launch port. (2) 'frames since tm +0xa28' differs on 4 frames: it only feeds tm.cpp's once-per-frame guard
  (LastFrame == Frame), so any value but 0 acts the same. (3) TM_TransitionPointLaunch called by the host only
  at 218-229: it is in beam_idle there (the old tsag's early exit).
  TrackerFlag (0xf32d80) also sets HeroMoverManager +0xf12 = 1 (0x10baf20); the only reader of it and of tracker
  +0x76f bit 7 is HeroMoverManager 0x10bb420 (from 0x10bbd60), not on the host, so the stand-in has no effect.
10-02 18:35 sbs-20261002-175741 peter_swing_launch (main, new tsag): host in the launch through 229 as Peter. Root
  step 48.7 deg at 217 (feelcheck max; entity heading -13 -> 35 at the window phase start). Cause: the hero faces
  the target direction from its position (FaceTargetForward 0 in MSM2's take too), the intro carries the swing
  velocity, and the plant takes the target orientation. Peter's velocity at the launch points 0.2 deg from his
  target (pr_rate +0x1f4 row 3), so his yaw stays -163 from 180 to 229 (pl_motion xform). Host: 2.4 deg off in
  tse_game, 9.4 deg off in GTA (its swing comes in 1.5 m and 4.5 deg off tse_game's), growing to -23.6 by 198, and
  the plant turns it back in one frame (tse_game 20.5 -> 34.1, GTA -13 -> 35). Test set point_launch: MSM2 turns
  to the target in the intro / approach phases and holds 0 through fly and window on all 6 launches
  (data/scratch/launch-port/yaw_phases.py). So the step is the spot (GTA ledge off the swing's line) and the
  swing's direction, not the launch port.
10-02 19:00 sbs_spot `bearing` reject (45439813, sidebyside OK 18:43): launch_bearing = angle on the launch frame
  from the horizontal velocity to the direction to the arrival; reject when tse_game's differs from Peter's by more
  than 2 deg. peter_swing_launch json spot: tse_game -3.6, Peter 0.1 (also rejected on class and perch).
  GTA vs tse_game on that session (sbs-175741, rows aligned on the takeoff seed, 93 = GTA row 131): jump and fall
  agree to 5 mm. GTA's ped moved 0.125 m before the handover (gta_travel_m), and at the attach (122) the host picks
  an anchor 8.6 m from tse_game's (relative to the hero: GTA -31.3,11.2,27.5; tse_game -22.7,9.2,27.0). tse_game
  started from GTA's placed position (-865.4326,-217.6058) picks GTA's anchor to 1 cm. With that, everything the csvs
  show agrees (anchor, rope length within 1 cm, graph class, per-row dt = pad, stick, RT, camera within 0.1 deg up to
  132, no collision): GTA still leads along the arc, 0.028 m at 130, 0.12 at 140, 0.63 at 160, 1.55 at 180 (about
  3 m/s^2 more), then both arrive on the same perch at 220. The same with 684cb808's tse_game (the session's main).
  Same tuning (high_swings.tst) and volumes. Repro: data/scratch/launch-port/gta_vs_tse (tse_game frames, pad).
10-02 20:05 wallrun_side spot search (lead 18:58; sbs/peter_wallrun_side.json on testset.1002-1507/peter_zip_wings,
  Peter wall rows 218-224 and 261-278, jump 279). --top 200 --refine 16: 0 of 392 passed with the first wall_gap
  (max over rows > 0.7 m). Calibration on wallrun_up's facade (274.5,-49.5 h285, which swing-port found fine): the
  actor holds 0.50 m from the face on the run, 0.7-1.2 on the arrival rows, 1.62 over a ledge, and no wall within 3 m
  above the roof at the crest, so the max always fails; median 0.79. Reject is now median > 1.0 m (27f0fe83).
  --top 200 (data/scratch/launch-port/spot/wrs_all.jsonl, every spot kept by all_spots.py): 15 match all 61 of
  Peter's wall rows within 3 rows; their medians 0.4-0.69. Passing all checks (height err, path err, host states):
  312.5,-127.5,88.16 h343.1 10.0 / 10.6 (wall_run 219, wall_run_jump 277, wall_run 286); -269.5,-741.5,123.0 h281.2
  10.8 / 11.4; -767.5,-289.5,53.0 h78.8 15.6 / 16.1; 466.5,-63.5,87.86 h50.6 19.3 / 20.0; 274.5,-49.5,83.27 h258.8
  20.5 / 22.2. Class only: -59.5,-619.5,82.24 h50.6 3.0 / 3.9 (wall_run 221-279, jump 279); -493.5,-341.5,93.67
  h174.4 4.2 / 5.6. The spot in the config (-975.5,-1283.5 h275): wall_gap 2.1, wall.
10-02 21:00 Launch web lines vf36 0x139cf50 ported (`WebLines`, port/launch/proc.cpp). What was called the phase
  sounds is the launch's hand lines: vf37/38/39 give entity +0x100, Target row 3, joint 0 (so SetFarEntity only);
  +0x244 is the hero's ManualSpaceReservation 0xb262970 (renamed WebLineRelease -> ReservationRelease in OnExit);
  +0x516 WebLinesOn (1 at vf10 0x1399c10, the host's captured processor image has it), +0x518 Lines[2]. Acquire
  kind 3: Lines[0] slot 1 for EventMode 0/1/3, the next slot 0 for 2/3, cfg from the RopeConfig asset ref +0x534
  when negative. Stop: 0x10ebec0 = the manager's delayed pair release when Lines[0] is 0. launch_query_oracle runs
  the real vf36 with the real vf37-39 against the port; patched: TimeInPhase, the reservation resolve and its two
  setters, the asset lookup 0x3093c20 (record table globals 0x9f0c560/568, type descriptor 0x9c3fef8 pointed at
  fakes), the rope calls 0xaac7a0/0xab5230/0xab5290/0xab25e0/0x10ebec0 logged in order. Mutations caught: `>=` on
  EventTime (1187 of 20k), `<= 0` on the asset ref (399 of 20k). Host: WebQ with Ropes() false (STAND-IN until
  webline's host RopeManager), the rope calls unreachable; batch B and OnExit run the ported function.
10-02 21:55 peter_swing_launch second launch (sidebyside 20:43): a world difference. Peter's take: BeamIdle 230,
  BeamMove 0x1204860 (mode 4) at 231 returns 0, SideInput 0xf116a0 returns 1 from 232 (stick -0.29,0,-0.96 toward a
  clear side), walk-off 0x1204a40 type 0x18 at 248 into Run. tse_game on the config (head 76c9854d): beam_idle 225,
  beam_move 226 on the same stick (the GTA ledge runs along it), point_launch 227 to a kind-3 perch 40.7 m ahead.
  zipFrameIn's moverMode 2 -> +0x716 (MSM2 0 on the perch from 216) changes the gather answers from frame 21 but no
  state; proposed to swing-host as a PATCH.
10-02 22:10 Launch web lines on WebRopes: WebQ forwards Acquire/SetFarEntity(local 0)/ReleaseHandle(0, 0)/
  ReleaseDelayed to LaunchFrame::webs; RopeAsset returns 0 (kind 3's +0x448) until lw_acquire (launch.spec, the
  two acquire sites of vf36, cfg [rsp+0x28] 0x1c8 with its sway, asset id rbx+0x534) has recorded the three
  RopeConfig assets. launch_host: 1,294 launches, 15,496 frames holding lines, both handles 0 after every exit.
  tse_game peter_swing_launch: lines held 183-207 and 246-278 (the stand-in drew 149 frames, up to the window);
  Peter's video shows them about 180-198, the release timing gets checked on the 00:05 set's wl_* calls.
  Test set facts for host constants: 0x1464c50 (post filter space reservations) 106,415 calls, all true; chord
  gate 0x1139300 122,164 calls, debug binding 0, 0xbbc910 false, no InputMode 1 query.
10-02 22:50 Row 12, launch part: launch.tpl and perch.tpt items are equal for Peter and Miles on testset.1002-1507
  (launch_tuning.py on 2 Peter + 3 Miles launch sessions, swing_launch has no pl_obstacle; perch_tuning.py on 6
  Peter + 13 Miles sessions); differences are heap pointers and driver runtime leftovers. docs/re/miles.md.
10-02 22:45 Launch line timing on the 22:22 union take of dev/peter_swing_launch (overwritten since; jump 89, fall
  109, no swing, launch 160, BeamIdle 210, BeamMove 211, a second launch 212 without lines): lw_acquire at 164
  (kind 3 slot 1 -> 0x10000, then slot 0 -> 0x10001), wl_release of both at 182. tse_game on the same pad
  (head ffae2cac): launch 160, lines held 163-181, released 182. Not the same launch: that take's Peter launched
  off the ground after JumpLand 150, the host off a swing. MSM2 takes the second launch off BeamMove too, so the
  host's relaunch is not only a GTA world difference.
10-02 23:00 Re-take 22:47 (launch 165 off the swing at 137): EventTime 0.133051 (clip 6b0e4660), RangeTime 0.1
  (clip 9c31e260), LayerTime(0) = 1.65 x the frame's dt from the launch's first frame (pr_ltime, rec dt), lines
  acquired at 169 (first frame with t > EventTime), released at 194 (t 0.116 in the range clip). The host's
  ClipEvents gives the same EventTime and plays the intro at the same 1.65 rate (debug print, not committed).
  WebQ::RopeAsset now calls WebRopes::asset (its STAND-IN is webline's).
10-02 23:20 Row 12, the rest of the per-hero tuning. Suited actors in the asset DAG: hero_spiderman.actor ->
  uniqueheroconfigboxman, hero_milesmorales.actor -> hero_uniqueheroconfig_milesspiderman; neither has UniqueMotion
  or OverrideFreeRunConfig (only the civilian basemiles/peterparker configs do), both reach hero_freerunconfig.
  Tricks: data/gta/tuning/air_tricks.tstrick is Miles' (testset/air_tricks); its 60 clip name hashes (into-pose,
  pose, 4 x name/loop per chain) are crc32_name of hero_trickconfig_miles' strings (name record: char*, u32 length,
  u32 hash). Peter's config differs in ReverseFallChain (absent; peter.tsag has no Reverse_Trick_Mode or
  Reversefall_to_Reverse_Trick_Mode class) and FastFallChain.TransitionIntoPose (''). What MSM2 stores for an empty
  or absent name is not known from the config files, so Peter's snapshot comes from a recording: test set session
  peter_air_tricks (3f3f832d).
10-03 00:10 Hero graph +0x48 bit 1 (read by the facing 0x28c8f30 and 0x28c9eb0, the RootHold of anim/warp.cpp and
  anim/facing.cpp; the host's 5 RootHold() return false). Writers in the exe (.text scan): `or [graph+0x48], 2` in
  0x12e8050 (JumpLocal OnExit; callers 0x1221810 0x12411e9 0x1244da9 0x12bf0fb 0x12c13f9 0x12c3eed 0x12d2f7b (Fall
  OnExit) 0x12e0369 0x12e22fa 0x12f39e2 0x13884f9 (AirDodge OnExit), 5 vtables). `and [graph+0x48], ~2` after
  [cache+0x50]: Run vf10 0x13022e0, Idle/RemoteHack/JumpLandIdle vf10 0x1363310, PlayScriptedAnim vf11 0x1352e60,
  StationaryFire vf11 0x1371fb0, StrafeStand vf11 0x1376700, WallCrawlIdle vf10 0x13e7e60. Set, 0x28ce350(graph, 1),
  clear in 0x11e0a80 0x11e2820 0x1304ba0 (Run phase B) 0x1324490 0x13271e0 0x1353780 0x13649f0 0x13e8960 (crawl
  batch B) 0x13e8b70. Test set (peter_fall_rt140, peter_swing_jump_chain, swing_walls, zip_wall, point_launch;
  state-machine.spec g48): 171 Jump/Fall OnExits, bit 0 before and 1 after in every one. None of the clears is in
  the launch's code, so a launch entered from Jump or Fall should see it set: pr_motion gflags (00:05 set).
10-03 00:35 0x28ccbe0 (67aa3c08): Mul(Mat(clip +0x628), InverseRigid(Mat(pose +0x5b0))) decomposed (MatToQuat,
  row 3), then with arg 1 t + step.t (+0x54c) and QuatMul(q, step.q) (+0x53c). Cache refill 0x28cbe50(layer 0,
  +0x628, 0, 1e6) when the instance id +0x3c8 differs from +0x6a0 (0 stored as -1); identity clip without an
  instance. facing_oracle: 1M cases, 0 mismatches, seeds 1 and 7 (41 % refills, 10 % no clip). The launch's facing
  requests leave F14 at 1e30, so with the bit set every launch facing request takes this path.
10-03 01:05 peter_swing_launch relaunch (tse_game head on the sidebyside spot, --answers PerchGather vs MSM2 gt_gather).
  MSM2: the gather target (the beam, handle e46182cd/c4b2185b = tracker +0x54 after StartFlying) Selected until
  196, 0 from 197; view Ground1e8 from 202, all three from 216; nothing gathered on the beam (perch_target_get 0
  216-236, so no relaunch on the LT press at 221). Host: target dropped at 193, landing 206, at 207 a new target
  (LedgePath 0x4b6, (539.0, 24.2, 882.9) MSM2 space, 38 m), launch at 208. The relaunch is GTA geometry. The
  gather's Standing() 0 is MSM2's too: 0xf2f5b0 returns tracker +0xa0 (a second LedgeRef, ctor 0xfa5480), set
  only by StealthKillPerchPullUp / WebYankEnviroPerch / WebYankStrugglePerch vf11 (0xf32800) and cleared by
  their vf13 (0xf2ed80). The host's launch from the beam plays start class 0x3cdbe66b 208-241 with the hero
  still (line at 226), then 0x32fec5df, flight class 0x7efc1e57 (26-44 m) from 250. MSM2 from standing
  (testset point_launch 1689): still 14 frames, 11 m flight. No MSM2 recording has BeamIdle -> point launch.

## 10-03 02:55 perch lock delay, root hold

- 0x10bfb90(targeting, v): +0xf9d LockReady = !(v > 0) (NaN too), +0xf98 LockDelay = v when v > 0, else -1
  (.rdata 0x1452f5cbc). Ported as launch::SetLockDelay (select.cpp); issue_oracle leaf 200,000 cases, 0 mismatches.
  Launch driver OnExit after a launch jump calls it with min(rise * 0.4, 0.25) (b095e664); swing OnExit with 0.3
  on a jump release, which wrote to an 8-byte dummy in ported.cpp until ea9e42b7. The delay only counts while
  the targeting holds a lock, so tse_game frames are unchanged on peter_swing_launch and high_swings.
- FacingQ::RootHold reads Graph::flags48 bit 1 (a3848b60). tse_game peter_swing_launch vs head: identical to
  242; the host's post-jump relaunch 243-249 turns up to 0.5 deg more (RootToEnd facing). Still to check against
  MSM2: gflags bit 1 on launch frames (roothold.py) in the 00:05 set.

### 2026-10-03 (Codex launch-port)

- Streamed graph RootHold on pinned testset.1003-0354: 205/205 pr_motion calls have Graph::flags48 bit 1
  (corners_turns 10, peter_swing_launch 15, point_launch 133, swing_launch 47), no mid-launch clear.
  All 33 rec.bin folders visited; 32 are in tests/testset.txt. Evidence root-hold-1003/gflags.log.
- c4ed3382/df898282 remove the abort from WallFrame's type-4 LedgePath surface: real closest spline
  parameter with 8 iterations, tangent transformed by path rows, sign flip on nonpositive/unordered
  reference dot. WallFrameEngine returns the real CurveXform. 777e0f1c adds processor vf21's zero TTT
  while Window is open. ea43f70f corrects the two-point oracle fixture to use the straight loader layout;
  SetFromPoints rejects fewer than 3 points. No port mismatch was observed on the failed fixture run.
- Shared headchecks 777e0f1c and ea43f70f PASS (Linux targets, mingw plugin). launch_query_oracle,
  launch_host, perch_host, launch_wall_request_oracle pass on 777e0f1c; corrected launch_wall_oracle
  passes on ea43f70f. Curve 100,000/0, vf21 in processor query 1,000,000/0, wall requests 600,000/0,
  host 1294/1294. Wall oracle also passes Basis 1M, plain frames 100k, processor overrides 500k,
  warp/late root 300k, driver overrides 400k. Logs under data/scratch/launch-port/wall-curve.
- No ZipToWall recordings in the pinned set, no host integration or render. HANDOFF to msm2-harness
  11:08: future pz_fpath must include the full 0xc0 path and Curve arrays, as lp_cps does. Feel status
  stays partial/ported pending recorded coverage and the user's side-by-side acceptance.

- 11:35 1bc6e209/39c7be32 port HTM vf132 TransitionZipToSplineCrawl with region up query 0xf9c190
  and region shape membership 0x2df8f30. vf131's curve abort is gone; it computes the nearest tangent
  and delegates. Eye at TM +0x750 named in TmFields. Actor/world/collision boundaries in
  SplineCrawlQueries; ray lifetime spans all branches and the request. Shared headcheck PASS;
  oracle-full: vf130/vf131 600,000/0; vf132 300,000/0 (218,058 requests, 174,640 accepted), region
  300,000/0 (60,090 boundary, 15,032 special), chained vf131->vf132 30,000/0 (13,407 requests).
  Query ray endpoints, TD bytes and external call order match. No replay or render coverage.
