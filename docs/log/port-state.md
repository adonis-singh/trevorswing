# port-state log

## Handoff

- Workstream (swarm name `state-port`): the MSM2 traversal state machine around swinging and the Fall
  state for the GTA free-fall handover. Owns `port/state/`, `port/include/msm2/state*.h`, `tests/state/`,
  `harness/hook/specs/testset/state-machine.spec`, `docs/re/swing-state-machine.md`,
  `docs/re/swing-release.md`, this log.
- Ported (bit-exact, `msm2::state`), 15 difftests `state_*` (tests/state/CMakeLists.txt):
  - Swing: ComputeRelease 0x1338830, HeroStateSwingLocal CheckTransitions 0x1330070 / Update 0x133bf70 /
    OnEnter 0x132f260 / OnExit 0x1330b80, InitVelocity 0x13371b0, HeroStateSwing processor OnEnter
    0x1328600 / OnExit 0x1328fd0, TM TransitionSwing 0x1119d70, TransitionSwingJump 0x111a4b0.
  - Air: HeroStateJumpLocal CheckTransitions 0x12e8950 and the Fall wrapper 0x12d3260; air motion vf41
    0x12eb300 with its driver virtuals; FallLocal per-frame (0x12d4640, JumpLocal_Motion 0x12f0380,
    JumpLocal_Update 0x12f08d0, DiveInput 0x12d3750, ...); TransitionFall 0x1103dc0; Jump/Fall driver
    OnEnter 0x12e82d0 / 0x12d2db0; HeroStateFall processor (activation, OnEnter 0x12d1540, OnExit
    0x12d1740, batches 0x12df410 / 0x12df970).
  - Release chain inside CheckTransitions / OnExit: AutoRelease 0x1339930, ChooseReleaseAnim 0x1338120,
    ReleaseMomentum 0x1338550 (2026-10-01 03:00 entry).
- Status on the 18-session test set (2026-10-01 01:45-02:15): all 15 tests 0 mismatches except
  state_fall_proc HeroStateFall_OnEnter (4 mismatches: graph +0x74 bit 2 set by an anim var setter before
  the anim request). Fix cafcd6d (g74 dumps on anim_setvar / anim_setvari / fn_28ceaf0) needs the next
  test-set re-record; until then state_fall_proc aborts on the missing dump. Verify on
  `dev/port-state-dev5`.
- 2026-10-01 03:00: the release chain needs the `ab` (CheckTransitions), `smc0/sms0/sma0` (OnExit) dumps
  and the ChooseReleaseAnim hooks from 4da1c80, so state_swing_exit and state_swing_onexit abort on test-set
  recordings made before the 02:52 re-record. All 15 pass on `dev/port-state-ar1`.
- Host Fall seeding: docs/re/swing-state-machine.md "Host seeding of a Fall entry", "Seeding a Fall
  entry: processor fields", and "Free fall into swing, as recorded".
- Not recorded: see the per-function lists in the dated entries below (e.g. OnEnter flags 2 / 0x100,
  air-motion root-motion branch, Fall processor branches).
- Build: `data/state/build.sh <test>...` (gitignored `data/`) compiles port/math, the recording reader
  and all of port/state, links `data/state/<test>`. Run: `./data/state/<test> data/recordings <list>`
  with `<list>` = `tests/testset.txt` or a file of dev session names.
- Recording: `[DEVREC_OWNER=<owner>] python3 tests/state/devrec.py record <name> <pad> <spec>...` (pass
  the specs as separate arguments; zsh does not split `$S`) waits for the MSM2 lock and records
  `dev/port-state-<name>`.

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

## 2026-09-30 23:30 — swing InitVelocity, driver OnExit, processor OnEnter/OnExit (port-state-sexit)

- Ported: 0x13371b0 Swing_InitVelocity (`port/state/swing_init_vel.cpp`; `swing_enter.cpp` now calls it
  instead of applying the recorded effect), 0x1330b80 HeroStateSwingLocal::OnExit
  (`port/state/swing_onexit.cpp`), 0x1328600 / 0x1328fd0 HeroStateSwing processor OnEnter / OnExit and
  0x1329d70 (`port/state/swing_proc.cpp`), header `port/include/msm2/state_swing_proc.h`.
- Tests (full post-state: driver 0x730; tracker 0x780 and the other objects OnExit writes; processor 0x2f0,
  mover 0x780 and the swing counters for the processor):

| Session (pad) | state_init_vel | state_swing_enter | state_swing_onexit | state_swing_proc |
|---|---|---|---|---|
| dev/port-state-sexit1 (swing_jump_chain) | 17 calls, 17 checks, 0 | 17 calls, 442, 0 | 17 calls, 423, 0 | 17 + 17 calls, 950, 0 |
| dev/port-state-fent1 (falls_landings) | 2, 2, 0 | 2, 52, 0 | 2, 48, 0 | 2 + 2, 112, 0 |
| dev/port-state-sexit2 (fall_rt130) | 1, 1, 0 | 1, 26, 0 | 1, 21, 0 | 1 + 1, 57, 0 |

  In sexit2 the hero hit a wall and swung from HeroStateJump (frame 3177), not from the free fall. The
  Fall -> Swing entries are sexit1 frames 3884 and 6482: +0x598 = the Fall velocity, +0x5f8 = 1.

  InitVelocity also 0 mismatches on 66 calls of port-swing-motion-miles1/2/3 and -peter1/2 with a probe
  (hunter from sph_gather, mover velocity from the processor's +0x26c), before the new dumps existed.
- Hooks added to `state-machine.spec` (section "Swing entry/exit"): fn_13371b0 mover/hunter dumps; OnExit
  object dumps and callees fn_1338550, fn_f33650 (tracker pre/post), fn_10f1ed0, fn_10ece70, fn_f74360,
  swing_camturn, fn_2a3eea0; processor OnEnter callees fn_34d2e50, fn_132c020, fn_132b040, anim_swing_vars
  (processor pre/post), Swing_ArcAngles tilt, macro_set, anim_restart, anim_setvari, zip_trk_329f0,
  fn_35206b0, fn_3534390, fn_3533c80, fn_3533cd0, fn_418b20, fn_29ba890; processor OnExit callees
  anim_chestoff, fn_1461890, fn_28ce180, fn_3257000, fn_28cc150, fn_351fc80, fn_3533ce0, fn_ab5170,
  fn_10ebd00, fn_ab2710, fn_10ebbc0, fn_ab25e0, fn_28cae60, macro_clear.
- Not recorded yet: OnExit rumble A (0x10f1ed0: strength <= 1e-4 in every call), the loop bonus 0xf2d780
  (+0x675), +0x729 = 1 (no 0xf33650); processor OnEnter platform attach 0x3534390, attach event 0x29ba890,
  loop flag 0x200, global 0xb24b632 set, data flag 2; processor OnExit chest offset component, next =
  HeroStateForceReturn (0x10ebbc0); InitVelocity with +0x729 = 1 or a hunter velocity override.
- Incident: a script of mine truncated the working copy of `state-machine.spec` for about a minute (my
  commits were built from HEAD and were not affected). I restored HEAD plus the uncommitted air-motion
  section (vf41 0x12eb300 hooks) from that helper's edit, and checked it against the merged spec of
  `dev/port-state-fdrv1` (recorded at 22:58): every hook line matches.

## 2026-09-30 23:40 — air motion vf41 0x12eb300 (port-state-phys)

HeroStateJumpLocal vf41 (gravity, vy +0x25c, air control, displacement message) and the driver virtuals it
calls are ported: `port/state/air_motion.cpp` (`AirMotion`), `port/include/msm2/state_air_motion.h`, test
`state_air_motion` (`tests/state/air_motion_test.cpp`), formulas in docs/re/swing-state-machine.md "Air
motion vf41 0x12eb300", names in re/names.tsv. Ported: vf41 0x12eb300, vf49 0x12ed340, Fall vf49 0x12d36b0,
vf40 0x12eb0e0, vf24 0x12e9c30, vf22 0x12e9b10, vf46 0x12ed210, vf52 0x12ed4c0, vf53 0x12ed550, Fall vf54
0x12d3710, vf56 0x12ed990, Fall vf56 0x12d3330, Fall vf70 0x12d3550, vf57 0x12ee4e0, vf58 0x12ee9f0, vf48
0x12ed250, vf60 0x12eea60, Fall vf60 0x12d34a0, vf61 0x12eee70, Fall vf55 0x12d3730, vf62 0x12ef300,
0x12efda0, and mover vf16 0x350f0e0 / vf17 0x350f180 inline.

The test replays every recorded vf41 call. Each ported driver function must be entered in the recorded
order; its entry and exit driver bytes and its result are checked, then the recorded driver is taken over.
Engine calls answer from the recording with their arguments checked. Final driver, HeroCameraManager +0x15c
and global 0xb247134 are checked. JumpOverLedge and WallRunTopCrest (vf56/vf57 overrides 0x12f3ab0,
0x12f4030) are skipped and counted.

| Session (pad) | Checks, mismatches | Fall | Jump | SwingJump | JumpDismount | skipped OverLedge / TopCrest |
|---|---|---|---|---|---|---|
| dev/port-state-phys1 (falls_landings) | 141032, 0 | 527 | 590 | 17 | 44 | 74 / 62 |
| dev/port-state-fdrv1 (falls_landings) | 139803, 0 | 504 | 495 | 120 | 44 | 118 / 54 |
| dev/port-state-fent1 (falls_landings) | 148341, 0 | 591 | 545 | 52 | 44 | 62 / 0 |
| dev/port-state-sexit1 (swing_jump_chain) | 144191, 0 | 268 | 340 | 652 | 0 | 111 / 116 |
| dev/port-state-fproc2 (swing_jump_chain) | 173662, 0 | 280 | 168 | 1055 | 0 | 148 / 123 |
| dev/port-state-phys2 (point_launch) | 176650, 0 | 535 | 496 | 444 | 11 | 0 / 0 |

Total over the 6 sessions from 3 pads: 923679 checks, 0 mismatches.

- state_air_exit (112010 checks) and state_fall_update (11500 + 6551) stay at 0 mismatches on phys1 with
  the new hooks.
- One fix during the run: vf58 is `!vf46 || +0x198 nonzero` (first reading had `vf46 &&`).
- Hooks: section "Air motion vf41 0x12eb300" of `state-machine.spec` (vf41 pre dumps, every ported vfunc
  with driver dumps, engine callees filtered to the ported functions' return ranges). The test set
  sessions in tests/testset.txt predate these hooks; ctest needs them re-recorded.
- Not recorded in any session: the root-motion branch (`+0x274 >= 0`), vf56 start phase (`+0x361` with
  `+0x371` or type != 0x38), vf62 (`+0x375`, set only by air tricks, or 0x12efda0 with `+0x376`), stick turn
  (`+0x291`: camera 0x1059030, 0x1457950), platform velocity 0x352f6f0, the Fall vertical override
  0xfaa7b0, tracker facing 0xf30380, tracker gravity 0xf2fce0, the Fall vf70 push (processor +0x4d9), and
  no environment (`[cache+0x2f8]` null). phys2 (point_launch) reaches none of these either. The extra
  gravity term (`+0x374`) is also never set.
- Branches that are recorded (5-session count): vf56 first-frame air velocity (`!+0x363`) 149, boost
  projection 27, boost active 358, boost contact decay 18; vf53 computed 6228, skipped 976; vf41 contact
  correction 711, contact lift damping in vf60 372, ceiling hit 7; vf60 lift time > 0 in 158 calls.

## 2026-10-01 00:40 — new test set sessions, air_exit keep-set, dive1

- `testset.new` (harness re-record with state-machine.spec as of ~23:15, before the helpers' later hooks),
  9 sessions (abilities_ground, corners_turns, fall_rt100, fall_rt130, fall_rt170, falls_landings,
  high_swings, hitches, low_swings), 0 mismatches for: state_release 31465 checks, state_swing_exit
  167784, state_swing_start 14356, state_swing_jump 1428, state_swing_update 18080, state_swing_enter
  1950, state_fall_enter 6057, state_transition_fall 30974, state_init_vel 75, state_swing_proc 4141,
  state_air_exit 790456. state_air_motion, state_fall_update, state_fall_proc and state_swing_onexit need
  dumps added after that snapshot (missing-dump abort) and wait for the next re-record.
- state_air_exit first failed there: the test built its call tree without a keep-set (the foreign hook
  `state_proc` 0x3674340 appeared before 0x113df90), and HeroStateJumpWallGraspLocal (vtable 0x5457d18,
  0x3a0 bytes, overrides only OnEnter; processor HeroStateJumpWallGrasp 0x5457b70) was not in its class
  lists. Fixed in 58d0857.
- Free fall into swing: only `fall_rt170` swings straight out of HeroStateFall (8 frames after the press);
  in `fall_rt100/130` the attach query 0xf47550 finds nothing during the fall. Written up in
  docs/re/swing-state-machine.md "Free fall into swing, as recorded".
- `dev/port-state-dive1` (harness/pads/swing/swing_dive.pad, all current hooks, 3496 frames): swing OnEnter
  flags 0x0 x4, 0x240 x2 (dive + dive perk), 0x80 x1. 0 mismatches: state_release 2366, state_swing_exit
  12678, state_swing_start 2148, state_swing_jump 147, state_swing_update 1368, state_swing_enter 182,
  state_air_exit 118169, state_air_motion 150978, state_fall_update 31947 + 12108 + 7789,
  state_fall_enter 819, state_transition_fall 2419, state_init_vel 7, state_swing_onexit 165,
  state_swing_proc 395, state_fall_proc 13 of 14 parts. HeroStateFall_OnEnter: 3 mismatches (frames 6235,
  6367, 6500, graph +0x74 flag 0x20 on dive entries), open.

## 2026-10-01 00:55 — HeroStateFall processor: batches, activation, OnEnter, OnExit (port-state-fproc)

Ported (`port/state/fall_proc.cpp`, `port/state/fall_proc_enter.cpp`, header
`port/include/msm2/state_fall_proc.h`): batch A 0x12df410 `FallUpdateA`, batch B 0x12df970 `FallUpdateB`,
vf29 0x12d18a0, vf30 0x12d2280, vf31 0x12dd330, vf33 0x12dda00, vf34 0x12ddc80, vf35 0x12dddb0, vf21
0x12dfbc0, vf47 0x12de780, vf40 0x12d24b0, anim select 0x12d2a70, lean 0x12d28f0, vf28 0x12dce10, AngleXZ
0x3127540, activation vf10 0x12dc8b0 with 0x12dfad0 and 0x119deb0 `FallActivate`, OnEnter 0x12d1540 with
HeroStateJump_OnEnter 0x12db620 and vf20 0x12dfb60 `FallOnEnter`, OnExit 0x12d1740 (slot +0x68) with
HeroStateJump_OnExit 0x12dc930, vf43 0x12de710 and vf38 0x12de0f0 `FallOnExit`. Doc:
docs/re/swing-state-machine.md "HeroStateFall processor" (with the fields a host must set to seed a Fall).

Test `state_fall_proc` (tests/state/fall_proc_test.cpp): every call of the processor functions on a Fall
processor (vtable 0x5454c48), replayed from its recorded pre-state; engine callees answer from the recording
with their arguments checked; processor (0x4e8 bytes), mover, global 0xb245df8, graph +0x74 and
`[cache+0x2d8]+0x240` compared after the call. vf30, lean and HeroStateJump_OnExit tail-jump into hooked
callees and are checked through their callers only.

| Suite | fproc4 (swing_jump_chain): calls, checks | fproc5 (falls_landings): calls, checks |
|---|---|---|
| HeroStateJump_UpdateA | 203, 6189 | 429, 12822 |
| HeroStateFall_UpdateB | 203, 1015 | 429, 2145 |
| vf29 | 203, 1233 | 429, 2371 |
| vf31 | 203, 658 | 429, 1373 |
| vf33 | 203, 2639 | 429, 5577 |
| vf34 | 203, 203 | 429, 429 |
| vf35 | 203, 406 | 429, 858 |
| vf21 | 217, 217 | 439, 439 |
| vf47 | 203, 1015 | 429, 2145 |
| anim select | 19, 136 | 22, 127 |
| activation vf10 | 14, 112 | 10, 80 |
| OnEnter | 14, 1186 | 10, 854 |
| OnExit | 14, 336 | 10, 217 |

0 mismatches in every suite on both sessions (`dev/port-state-fproc4`, `dev/port-state-fproc5`, all hooks
of commit d7db54f). fproc2 and fproc3 and `dev/port-state-dive1` (older specs) pass as well once the
missing dumps are substituted (OnEnter 0x993a5ec = 0.01 in fproc2; the anim request's graph bit in fproc3
and dive1). The dive1 OnEnter mismatches of the 00:40 entry are that bit: 0x28c7080 sets graph +0x74 bit 5.

- Fixes found by the recordings: `+0x45c` = crc "Air_HeadAim" 0xc10f3dee; the test no longer copies the
  processor after the subscription 0x29b9ef0 (it writes nothing there); graph +0x74 bit 5 comes from the
  engine (anim request, layer restart/remove listeners), now taken from dumps around those calls.
- Hooks (state-machine.spec, sections "HeroStateFall processor" and "HeroStateFall processor activation"):
  batch, virtual, OnEnter/OnExit/vf10 hooks with processor, mover, cache, graph and global dumps; engine
  callees filtered to the ported return ranges; g74 dumps on anim_request, anim_restart, fn_28cae60.
- Not recorded (the port aborts or the env fails): config resource subscription and release (0x29d8a00,
  0x29d8ab0, 0x29618e0), the vf35 web line (0x3093c20, 0xaac7a0, vf36), 0x12deef0 in OnEnter, vf43's
  0x105c6b0, 0x10b4640 and 0x29ba570 in OnExit, the weapon manager vf 0xd8 (0x115a8f0) in OnEnter.
- The test set sessions in tests/testset.txt predate these hooks; ctest needs them re-recorded.

## 2026-10-01 02:30 — 18-session test set; Fall processor OnEnter graph flag; dev5

- All 15 state tests on the 18-session `tests/testset.txt` (00:50 spec union): 0 mismatches for
  state_release 79366 checks, state_swing_exit 422993, state_swing_start 33006, state_swing_jump 4347,
  state_swing_update 45604, state_swing_enter 4655, state_air_exit 1749977, state_air_motion 2288845,
  state_fall_update 492020 + 185538 + 70758, state_fall_enter 12880, state_transition_fall 50495,
  state_init_vel 179, state_swing_onexit 4227, state_swing_proc 9959, state_fall_proc 13 of 14 parts.
  HeroStateFall_OnEnter had 4 mismatches (low_swings 6925, swing_dive, swing_jump_chain, zip_wall): graph
  `+0x74` bit 2 was set before the anim request by an anim variable setter (unmodelled).
- Fix cafcd6d: `g74` pre/post dumps on anim_setvar 0x28cebc0, anim_setvari 0x28ce990 and fn_28ceaf0 in
  state-machine.spec, applied by fall_proc_test. 4d499ca: release.cpp BlendParams/CopyParams per field
  (math reported the member-indexing UB), fall_proc.cpp uses math's AngleBetweenXZ instead of its copy.
- `dev/port-state-dev5` (swing_jump_chain.pad, current spec, 3762 frames; 3 setter calls 0x300 -> 0x304 /
  0x320 -> 0x324): all 15 tests 0 mismatches (state_fall_proc HeroStateFall_OnEnter 972 checks,
  state_air_motion 140139, state_air_exit 114358, state_swing_exit 32526, ...). state_fall_proc aborts on
  the current test set (no g74 dumps on the setters) until the next re-record.

## 2026-10-01 03:00 — AutoRelease, ReleaseMomentum, ChooseReleaseAnim (port-state-ar1)

- AutoRelease 0x1339930 (ac5883e): `SwingAutoRelease`, called by `SwingCheckTransitions`. Uses port-swing's
  `Swing_ArcAngles`. SwingExitEnv: `AutoBreak()` ([driver+0x3b8], tracker +0x548), `VolumeHeight()`
  (0x1007ff0). Test set (scratch variant with the AutoBreak params from the swing_physics tracker dump):
  state_swing_exit 422993 checks, 0 mismatches. 11401 calls: 0 x11390, 1 x7, 2 x4. Not reached: volume/apex
  branch (+0x3c8 never set), assist-mode break angle.
- ReleaseMomentum 0x1338550 (f60d448): `SwingReleaseMomentum`, called by `SwingDriverOnExit`.
  SwingOnExitEnv: `MomentumConfig()` (HeroSwingConfig +0xda8), `MomentumStages(auto)`, `MomentumPerk()`.
  Not reached: the loop-completed branch (+0x675 and mode 1), the perk (no component in the test saves).
- ChooseReleaseAnim 0x1338120 (0aba863): `SwingChooseReleaseAnim`, called by `SwingCheckTransitions`.
  SwingExitEnv: `ReleaseEvent`, `DefaultReleaseEvent`, `ProcessorF2dc`, `AnimOverrideKey`. Test set (scratch
  variant, events matched to the recorded call, override inferred from the result): 422769 checks, 0
  mismatches; 112 releases, every branch except the manual fast-rise id and the facing-mode-4 ids; 17 with
  the override.
- Spec: ac5883e (ab, zip_volh pre regs), 8a20880 (OnExit momentum dumps, fn_1596290 perkm), 4da1c80
  (fn_2a3eea0 / anim_instance callers, fn_13311d0).
- `dev/port-state-ar1` (hitches pad, 3353 frames): all 15 tests 0 mismatches; state_swing_exit 24733,
  state_swing_onexit 232 (momentum on all 10 exits).
- Host (`gta/plugin/src/msm2host/ported.cpp`, swing-host's): AutoBreak from the tuning tracker, VolumeHeight
  throws (no volumes), momentum STAND-IN with zero stages until tools/tuning.py snapshots the stage arrays,
  release events no-ops, override key null.


## 2026-10-01 06:20 — 02:52 test-set re-record (run 3)

- All 15 state tests on the 18 sessions (swapped in 05:14, union spec includes state-machine.spec at 4da1c80),
  tests at 3ad05b1, 0 mismatches: state_release 59862, state_swing_exit 372301, state_swing_start 31404,
  state_swing_jump 3927, state_swing_update 40180, state_swing_enter 4316, state_init_vel 166,
  state_swing_onexit 3538, state_swing_proc 9170, state_air_exit 1687515, state_air_motion 2148537,
  state_fall_update 724379 (motion 469789, update 178698, batchA 75892), state_fall_enter 12970,
  state_transition_fall 55222, state_fall_proc 425670 over 14 parts (processor OnEnter 14711, OnExit 3878).
- Three tests first aborted: air_motion and fall_update did not list HeroStateJumpWallGraspLocal (vtable
  0x5457d18, in web_zip; vtable equal to Jump's from slot 12 on, so motion is Jump's), and release_test built
  its tree from every hook, which the tail-call recording (hook DLL ce071b7) makes unbalanced; it now keeps only
  Swing_ComputeRelease. Fixed in 3ad05b1.
- Coverage (data/state/an_cov3.py): one OnExit with the loop completed in mode 1 (swing_dive), so
  ReleaseMomentum's loop branch is checked. Still never reached: the volume branch of AutoRelease (0x1007ff0
  never called, +0x3c8 always 0), the momentum perk, release ids 0x4dc416b4 / 0xad6c7fb4 / 0x047df88e.

## 2026-10-01 06:55 — Jump/Fall driver OnExit (port-state-aoe1)

- Ported HeroStateJumpLocal::OnExit 0x12e8050 and HeroStateFallLocal::OnExit 0x12d2f60 (6fa8f91):
  `port/state/air_onexit.cpp`, `msm2/state_air_onexit.h`. FallDriver gained names for +0x30c, +0x37a, +0x3a0
  (float dive time), +0x3b9; TraversalTrackerExit gained +0x3fc.
- state-machine.spec: OnExit dumps (cache, clock, tracker pre/post, written fields pre/post, dodge, mover
  +0x2bc block, actor, swing config) and callee hooks limited to the two OnExits.
- `dev/port-state-aoe1` (swing_dive pad, 5300 frames): state_air_onexit 47 Jump + 15 Fall exits, 1580 checks,
  0 mismatches; the other 15 state tests 0 mismatches. Mutations (dive formula, pitch constant) caught.
- Driver +0x34 changed during one Jump OnExit (0x18070 -> 0x17c23); per-instance and constant otherwise, so it
  is the engine's component-list slot, moved by 0x29ba570; the test takes it from the recording.
- Coverage (data/state/an_aoe.py): dive tracker update 2, pitch limits 2, camera shaker 2, rider exit 2;
  not reached: +0x378, +0x37a with WebZip next, +0x3b7, null next.
