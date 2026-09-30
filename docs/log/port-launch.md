# port-launch log

Workstream: point launch (HeroStateZipToPointLaunch): selection, zip-to-point motion, launch window,
launch velocity, transitions out. Owns `port/launch/`, `port/include/msm2/launch*.h`, `tests/launch/`,
`harness/hook/specs/testset/launch.spec`, `docs/re/pointlaunch.md`, this file.

## Handoff

- State (20:25): ported and exact on `dev/launch-1` (2 launches): launch velocity + obstacle adjust
  (`launch_velocity` 52 checks), UpdateMotion exit direction (`launch_motion` 816), zip speed setup + flight
  step (`launch_flight` 684), all 0 mismatches. TM_TransitionPointLaunch 0x111cb10 with the transition data
  builders ported (`port/launch/tm.cpp`, `launch_tm` test written, not yet run on a session with the TM
  hooks). Not yet on a test set session: `point_launch` is recorded with `launch.spec` in the next
  `record_testset.py` run.
- Recording `dev/launch-3` is queued (background loop `data/tmp/rec_launch2.sh`, pad `data/tmp/launch_dirs.pad`,
  specs frame.spec + `data/tmp/launch.spec` which adds the TM hooks). `dev/launch-2` had no launches
  (no launch point targeted after the pad ran Miles off the start spot) and was deleted.
- Lock: queued behind other workstreams; the loop releases it after recording.
- Harness issue: `msm2.py start` asserts the tmux pane process is gamescope right after `tmux new-session`
  (fails: "pane pid N is tmux: server"). I record through `data/tmp/record_wait.py` (retries 5 s).
  Owner: msm2-harness.
- Build: the shared msm2port target does not build while `port/include/msm2/zip.h` (port-zip) has an
  invalid offsetof; `data/tmp/build_launch.sh` builds the launch tests directly into
  `data/build-launch/direct/` (`launch_{velocity,motion,flight,tm} data/recordings data/tmp/launch_dev.txt`).
- Next: run `launch_tm` on `dev/launch-3`, fix mismatches, move the TM hooks into the testset spec;
  OnEnter 0x13a5300; perch targeting scoring (0x10c0f70) is not started.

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
