# port-launch log

Workstream: point launch (HeroStateZipToPointLaunch): selection, zip-to-point motion, launch window,
launch velocity, transitions out. Owns `port/launch/`, `port/include/msm2/launch*.h`, `tests/launch/`,
`harness/hook/specs/testset/launch.spec`, `docs/re/pointlaunch.md`, this file.

## Handoff

- State (19:45): launch velocity (CheckTransitions 0x13a5ae0 launch block) and obstacle adjust 0x13a9170
  ported in `port/launch/launch.cpp`; `launch_velocity` difftest passes on `dev/launch-1` (2 launches,
  52 checks, 0 mismatches). Not yet on a test set session: the current test set run started before
  `launch.spec` was committed; the next `record_testset.py` run records `point_launch` with it.
- Lock: none held.
- Harness issue: `msm2.py start` asserts the tmux pane process is gamescope right after `tmux new-session`,
  before the pane has exec'd (fails every time: "pane pid N is tmux: server"). I record through
  `data/tmp/record_wait.py`, which retries `gamescope_pid` for 5 s. Owner: msm2-harness.
- Dev tests: `./data/build-launch/tests/launch/launch_velocity data/recordings data/tmp/launch_dev.txt`
  (the file lists `dev/launch-1`).
- Next: UpdateMotion exit direction (0x13ab400), flight 0x13a4b10, speed setup 0x139f910, OnEnter
  0x13a5300, TM_TransitionPointLaunch 0x111cb10; docs/re/pointlaunch.md.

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
