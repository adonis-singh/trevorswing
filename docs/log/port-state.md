# port-state log

## Handoff

- Workstream: the MSM2 traversal state machine around swinging. Owns `port/state/`,
  `port/include/msm2/state*.h`, `tests/state/`, `harness/hook/specs/testset/state-machine.spec`,
  `docs/re/swing-state-machine.md`, `docs/re/swing-release.md`, this log.
- Ported (bit-exact, `msm2::state`):
  - ComputeRelease 0x1338830 (`port/state/release.cpp`), test `state_release`.
  - HeroStateSwingLocal::CheckTransitions 0x1330070 with its 17 steps (`port/state/swing_exit.cpp`), test
    `state_swing_exit`. Other workstreams' functions (TM transition slots, collider, AutoRelease, landing
    requests) are behind `SwingExitEnv`.
  - TM_TransitionSwing 0x1119d70 (`port/state/swing_start.cpp`), test `state_swing_start`.
  - TM_TransitionSwingJump 0x111a4b0 (`port/state/swing_jump.cpp`), test `state_swing_jump`.
  - HeroStateSwingLocal::Update 0x133bf70 (`port/state/swing_update.cpp`), test `state_swing_update`.
  - HeroStateSwingLocal::OnEnter 0x132f260 (`port/state/swing_enter.cpp`), test `state_swing_enter`
    (0 mismatches on `dev/port-state-enter1`, `enter2`; OnEnter flag branches 1/2/4/8/0x40/0x100/0x200
    not yet recorded).
  - HeroStateJumpLocal::CheckTransitions 0x12e8950 and HeroStateFallLocal::CheckTransitions 0x12d3260
    (`port/state/air_exit.cpp`), test `state_air_exit` (0 mismatches on `air1`, `air3`).
  - The first five pass with 0 mismatches on `dev/port-state-dev3`. Driver +0x390 (SwingCollider +0x250,
    wall plant rays pending) is now dumped by the collider hooks (`wp`); before that exit/update had 1
    mismatch each on `air1`.
- In progress (helper agents, lock owners `port-state-*`, sessions `phys*`, `fdrv*`, `fent*`, `fproc*`,
  `sexit*`): the Fall state for the GTA free-fall handover: air motion vf41 0x12eb300 (+ vf42..44);
  FallLocal per-frame 0x12d4640, JumpLocal_Motion 0x12f0380, JumpLocal_Update 0x12f08d0, DiveInput
  0x12d3750, landing 0x12d3d70; TransitionFall 0x1103dc0 and the Fall/Jump driver OnEnters (host seeding
  list); the HeroStateFall processor (OnEnter 0x12d1540, per-frame 0x12df410/0x12df970); swing
  InitVelocity 0x13371b0 (entry blend start), HeroStateSwingLocal::OnExit 0x1330b80, HeroStateSwing
  OnEnter/OnExit 0x1328600/0x1328fd0.
- Build: the shared `msm2port` target does not build while `port/camera/swingcam.cpp` uses
  `std::fprintf` without `<cstdio>`; `data/state/build.sh <test>...` (not committed, in gitignored
  `data/`) builds the state tests alone into `data/state/<test>`. Run:
  `./data/state/<test> data/recordings <list>` where `<list>` holds session names (e.g.
  `tests/testset.txt`).
- Recording: `[DEVREC_OWNER=<owner>] python3 tests/state/devrec.py record <name> <pad> <spec>...` waits for
  the MSM2 lock and records `dev/port-state-<name>`. Dev sessions used: `dev/port-state-dev1` (old spec),
  `dev/port-state-dev2`, `dev/port-state-dev3` (current spec).
- The test set (`tests/testset.txt`) was recorded before `state-machine.spec` existed; the harness loop
  (`record_testset.py --loop`) re-records it once `--check` sees the committed spec change.

## 2026-09-30 — ComputeRelease and CheckTransitions

- Recorded `dev/port-state-dev1` (swing_jump_chain pad, 3759 frames; CheckTransitions 1421 calls,
  ComputeRelease 1414, TransitionSwing 851, TransitionSwingJump 25).
- `state_release` on dev1: 9898 checks, 0 mismatches.
- `state_swing_exit` on dev1: 51435 checks, 1421 mismatches, all in driver bytes +0x1a0.. (collider
  state written by 0x1468470 -> 0x14678c0 inside CheckTransitions). The spec now dumps the collider after
  0x1468470/0x1466b70 and the driver after AutoRelease 0x1339930; the test applies those as callee effects.
- Commit efdbcce.

## 2026-09-30 — TransitionSwing, TransitionSwingJump, dev2

- New `harness/hook/specs/testset/state-machine.spec` (merges with all test-set specs, no hot hooks).
- Recorded `dev/port-state-dev2` (swing_jump_chain, 3961 frames; CheckTransitions 657, ComputeRelease
  656, TransitionSwing 1315, TransitionSwingJump 11).
- `state_release` dev2: 4592 checks, 0 mismatches.
- `state_swing_exit` dev2: 24443 checks, 0 mismatches (includes the full 0x58-byte SwingJump data
  passed to TransitionSwingJump).
- `state_swing_start` dev2: 2619 checks, 11 mismatches. All 11 are the successful requests: the spec
  hooked HeroLocal 0xf00f60, which is never called; the request goes to `tm+0x50` =
  SyncStateMachine::RequestState 0x3676d30. Spec fixed (`SSM_RequestState`), dev3 re-records it.
- Commit cc98ac1.

## 2026-09-30 — dev3: all ported functions at 0 mismatches

- Ported HeroStateSwingLocal::Update 0x133bf70 (`port/state/swing_update.cpp`): buffered-jump window
  (+0x710/+0x714/+0x718/+0x719 from the HeroSwingConfig +0xba8 list and the arc angle), world attach point
  +0x51c, platform-yaw rotation of seven vectors, the update-message timer (0x3678de0), +0x724 = 0.
  Swing_ArcAngles, the collider update 0x14686c0, the attach transform 0x1339720, the platform yaw
  0x3534300 and the message 0x3678e20 are behind `SwingUpdateEnv`; the test applies their recorded
  effects (collider 0x250 bytes at +0x140, +0x490..+0x4f3, +0x108). The jump event 0x1056720 (179
  callers) is not hooked; the test derives it from the post-state, so +0x719 is not independently checked
  when no buffered jump is pending.
- Spec: request hook moved to SSM_RequestState 0x3676d30; Update callee hooks added.
- Recorded `dev/port-state-dev3` (swing_jump_chain, 3938 frames; CheckTransitions 1388, ComputeRelease
  1382, TransitionSwing 1078 with 24 successful, TransitionSwingJump 21, Update 1388).
- Results on dev3:

| Test | Checks | Mismatches |
|---|---|---|
| state_release | 9674 | 0 |
| state_swing_exit | 51554 | 0 |
| state_swing_start | 2204 | 0 |
| state_swing_jump | 441 | 0 |
| state_swing_update | 5552 | 0 |

## 2026-09-30 22:10 — first test-set sessions with state-machine.spec

- The harness run with specs merged at 21:04 recorded 7 of 9 sessions into `testset.new` (it failed on
  point_launch coverage and was restarted, so the sessions were deleted). Results on those 7:
  state_swing_jump 1554 checks, 0 mismatches; state_swing_start 14997 checks, 5 mismatches;
  state_swing_exit 123053 checks, 4790 mismatches (about one per call in every session).
- Cause: in the union of all specs, other workstreams hook functions my ports compute inline (math spec
  `m_norm` 0x38a3d0 in TransitionSwing, `m_rotate` 0x31297d0 in Update, and hooks under unhooked callees
  such as camera's `state_proc` 0x3674340 under 0x119f3f0), which the call tree listed as callees.
  Fix: `st::Tree(rec, keep)` builds the tree from the hooks a test models only (commit ee5eb21). dev3
  still 0 mismatches; the test set must be re-run to confirm.
- `data/state/build.sh` now compiles every `port/math/*.cpp` (the math library gained files).

## 2026-09-30 22:55 — driver +0x390 fixed; dev4

- Driver +0x390 is SwingCollider +0x250 `wallPending` (wall plant rays issued, not yet read): the
  collider update 0x14686c0 sets it, the line check 0x1468470 / wall hit 0x1466b70 in CheckTransitions
  read and clear it. The collider hooks dumped only 0x250 bytes. state-machine.spec now adds
  `post wp @rcx+0x250 8` to the three hooks; exit_test and update_test apply it. Commit 22553da.
- `dev/port-state-dev4` (swing_jump_chain.pad, current spec, 3934 frames; the flag is set on 3 collider
  updates): state_release 6342 checks, state_swing_exit 33793, state_swing_start 2156, state_swing_jump
  399, state_swing_update 3636, state_swing_enter 400, state_air_exit 116586; 0 mismatches in all.
- `record_testset.py --check` no longer fails on the launch/anim spec conflict; it reports the committed
  spec change, so the harness loop will re-record the test set with state-machine.spec.
