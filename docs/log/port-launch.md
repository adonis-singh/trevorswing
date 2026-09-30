# port-launch log

Workstream: point launch (HeroStateZipToPointLaunch): selection, zip-to-point motion, launch window,
launch velocity, transitions out. Owns `port/launch/`, `port/include/msm2/launch*.h`, `tests/launch/`,
`harness/hook/specs/testset/launch.spec`, `docs/re/pointlaunch.md`, this file.

## Handoff

- State (23:35): all ported functions exact, 0 mismatches, on every session with launches.
  Test set (`tests/testset.txt`, 9 sessions recorded before the TM hooks): `point_launch` (5 launches)
  velocity 130, motion 2706, flight 2120; `swing_jump_chain` (1 launch) velocity 26, motion 90, flight 107;
  the other 7 have no launches. `launch_tm` and `launch_enter` skip all 9 (hooks not in those recordings)
  and fail under ctest with "no ... calls in the test set" until a re-recorded test set lands.
  The run started 22:58 (18 sessions) has the TM hooks; OnEnter hooks (5339dae) need the next run.
  Dev (`data/tmp/launch_dev.txt`): launch-1 velocity 52 / motion 816 / flight 684; launch-3 motion 282 /
  flight 189 / tm 15941; launch-4 velocity 104 / motion 2130 (12 clamped, 38 back) / flight 1569 / tm
  17171; launch-5 (test set pad, committed testset specs) velocity 78 / motion 1440 / flight 1257 / tm
  14938 / enter 114702 (3 OnEnter, 483 entity matrix updates).
- Next: when a test set with the current launch.spec lands, `ctest --test-dir build -R launch_`.
- Selection (00:45): resolve 0x10c4190 + 0x14582a0 ported (`port/launch/select.cpp`,
  `launch_select.h`, test `launch_select`): dev/launch-6 9442378 checks, 0 mismatches (9308 calls, 3469
  that resolve, 4666 candidates, 898 targets). Hooks are in the testset launch.spec
  (`max_calls_per_frame 1`: the resolving call is always the first of its frame). Gather 0x10bfbd0 and
  issue 0x10c0f70 (about 3300 + 750 asm lines) are mapped in pointlaunch.md section 6, not ported.
- ZipSpeedSetup +0x4fc path 0x139f5f0 ported (`ZipSpeedSetupAlt`), hook `pl_zipvel`; hit once in
  testset.new/low_swings (recorded without the hook, so launch_flight aborts there). dev/launch-7
  (low_swings pad, `data/tmp/rec_launch7.sh`) is recording to verify it.
- Test set promoted 00:42 (`tests/testset.txt`, 17 sessions; recorded without pl_zipvel, sel_* and OnEnter
  hooks): launch_tm PASS on all 17 (0 mismatches); sessions with launches: point_launch velocity 104 /
  motion 2112 / flight 1572 / tm 15316; swing_jump_chain 52 / 174 / 209 / 18807; peter_zip_wings 26 / 84 /
  101 / 17446; low_swings velocity 26 / motion 114 / tm 22380, flight aborts at its +0x4fc setup (no
  pl_zipvel in that recording). launch_enter and launch_select fail under ctest ("no ... calls").
  dev/launch-7 (low_swings pad) had no launch this time (select 4984680 checks, 0 mismatches with
  max_calls_per_frame 1). The run started 00:50 has all current hooks.
- Run of 00:50 (testset.new, partial at 02:10): point_launch select 3564775 / velocity 52 / motion 1380
  (13 back exits) / flight 851 / tm 12485 / enter 109982 (3 OnEnter); peter_zip_wings select 4239393 / tm
  19620 (no launch this time); low_swings select 4895881 / tm 22160 (no launch this time); all 0
  mismatches. ZipSpeedSetupAlt 0x139f5f0 is still unverified (its one occurrence was recorded without
  pl_zipvel). Next: when this run is promoted, `ctest --test-dir build -R "^launch_"`.
- Lock: not held, nothing queued.
- Harness issue: `msm2.py start` asserts the tmux pane process is gamescope right after `tmux new-session`
  (fails: "pane pid N is tmux: server"). I record through `data/tmp/record_wait.py` (retries 5 s).
  Owner: msm2-harness.
- Build: the shared build works again (`cmake --build build --target launch_tm ...`). For dev sessions:
  `data/tmp/build_launch.sh`, then `data/build-launch/direct/launch_X data/recordings data/tmp/launch_dev.txt`.
- Not ported: CheckTransitions exits other than the launch jump
  (documented order, they call other states' TM transitions); HeroPerchTargeting gather/scoring
  0x10bfbd0 and sweep issue 0x10c0f70 (the TM test replays the 0x10c0f10 record); target change
  bookkeeping 0x10c5520 (timers, HUD events); TM vf+0x460 (record type 0x14).
- Coverage gaps: custom/special launch sets, speed perk, hang/ledge/perch TM branches, CustomPointLaunch
  (OnEnter and TM), OnEnter's 0x144c390 branch,
  the in-range steer branch of UpdateMotion on launch-4 (covered on launch-1/-3 and the test set).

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
