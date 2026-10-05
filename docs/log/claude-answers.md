# claude-answers: answer_diff failures before the swing entry (rows 116..186)

Segment: Peter Fall -> Swing -> release -> upright landing, reference dev/peter_fall_answer_1004 (rec SHA 6484fac6...,
874 PAD rows, script frame 0 = recording frame 2998), GTA host run phase1-fall-gravity-20261005-003511 (main fc192fe96,
core 729f9132), report data/scratch/msm2-harness/delivery-fall/answer-reference/gravity-comparison/report.json
(host 30818 numerical differences, standalone 30164, coverage 0).

## 2026-10-05 reproduction

`build/tests/host/answer_diff data/recordings/dev/peter_fall_answer_1004 <session>/sbs_peter_fall_landing_answers.bin`
reproduces the report's host lines byte for byte (data/scratch/claude-answers/baseline/host.txt). The standalone side
is `tse_game` with the report's own argv (session answers_peter_fall_landing/invocation.json); it runs in 2 s, so host
changes are checked offline with it (data/scratch/claude-answers/tse-*/). frames.csv of the rerun equals the report's;
answers.bin differs only in host-process pointer bytes inside the Jump probes.

## Classes and what was done

Host answer of script frame s + 1 against the recorded trk_update of frame s, as answer_diff pairs them.

1. TM +0x7d0 at the swing entry (tmNoSpeedMomentum 186: host 0, MSM2 1). HTM vf12 0x1102720 copies HeroMacroState
   +0x4c to +0x7d0 at its end (0x110304e) when its state machine took a transition (dil from 0x1102f05..0x1102f45).
   In the recording the copy shows exactly on the transition frames: tm_pointlaunch (inside the states) reads 0x20 at
   186, trk_update of the same frame 0x1000; same at 117 and 610, equal on every other frame. The host only wrote
   +0x7d0 in tmInput (0x113d250). Fix: Ported::stateChange marks the frame, the end of step() copies macro() to
   +0x7d0. Standalone: tmNoSpeedMomentum now first differs at 412 (the swing jump, host 414 vs MSM2 412).
2. Frame value 0xc10e708 (TM_TransitionPointLaunch "frames since tm +0xa28": host 3249713579 at 129, MSM2 1). MSM2's
   0xc10e708 is the frame counter (recording: 0xc37 at script 129, TM +0xa28 = 0xc36). The host stamped TM +0xa28 /
   +0xa3c / +0xb68 / +0xb78 / +0xb7c with the bits of float(now) in air.cpp (JumpLocal motion, FrameClock, TmUpdate)
   and wallcrawl.cpp, but with the frame counter in the launch, swing OnExit and the other frames, so the launch's
   `LastFrame == Frame` test compared two encodings. Fix: AirFrame.frame, every 0xc10e708 use is frame_. Standalone:
   first difference now 414 (after the swing jump).
3. TM +0x7a8 / +0x778 / +0x7d4 overwritten in AirDriver::check (tm7a8.y 140: host 0.470067, MSM2 0.469963). MSM2 writes
   +0x7a8 from the mover's velocity in vf12 (0x110283a) before the states and leaves it; the recording's
   tm_pointlaunch (states) and trk_update both hold the velocity of the previous mover job (rows 134..143 checked).
   The host's tmInput already writes that, but AirDriver::check then replaced +0x7a8 with the ped displacement / dt,
   +0x778 (the horizontal stick direction 0x113d250 writes) with the camera's horizontal forward, and +0x7d4 with the
   same stick magnitude (2026-10-01 stand-ins from before tmInput). Fix: the three writes are gone. tm7a8.y now
   matches through 186.
4. TM +0x7ff bit 0 / bit 1 and +0x7e8 (TM_TransitionPointLaunch tm +0x7ff: host 0, MSM2 1 on all 701 frames from
   129). vf12 0x11028a7..0x110292a: bit 0 = the hero graph's layer-0 instance resolves, bit 1 = its sync record
   (+0x3d0) lo < hi, +0x7e8 = (hi - lo) * frac + lo (0 with a negative phase). Ported in the host's tmInput (the
   host's place for vf12's head). Bits 2..7 come from 0x1453a70's environment query (0x110295d..0x1102a50) and are
   still not hosted (0 on both sides here). Standalone: tm +0x7ff first differs at 636 (host 1, MSM2 3: bit 1).
5. Pointer words in config / setup / tracker blocks (config, setup.low/high/fixed, tracker (state) at 116 on all 758
   frames). The host's HeroSwingConfig and setups are data/gta/tuning/high_swings.tst, copied with their pointer words
   from another MSM2 process. Proof of that process: gta/plugin/tools/tuning_source.py checks that the first trk_update
   call of testset.1003-0354/high_swings holds exactly the .tst's config and three setups (+ drag records) and writes
   data/gta/tuning/high_swings.tst.source (image base 0x6ffff0d40000, the call's 29 dumps). answer_diff
   --tuning-source <file> refuses a host block that is not those bytes, then compares 8-byte words through
   tests/host/answer_words.h: equal, or both image addresses with one RVA (Spider-Man2.exe SizeOfImage 0xce54000),
   or both at one offset of the same-label dump whose two contents are equal up to such image words. Result:
   setup.low/high/fixed are equal on all 758 frames (24 image RVA words + the drag pointer to drec8). config keeps 38
   differing words: 96 image RVA and 5 dump-offset words are the same object, the other 38 are heap pointers
   (+0x10, +0x30, +0x48, ... ; host 0x1a5xxxxx, MSM2 0x1a6xxxxx) whose pointees no dump of the 37-hook reference
   holds (in the source recording they lie in Swing_ComputeRelease zs0/zf0, fn_1f945f0 e, HeroStateSwingLocal_OnExit
   sma0, wl_rope_update swayp, or nowhere); dk0a (+0xc18, +0x1f8) differs beyond its 3-record array at +0xd0, so it is
   not proven either. These stay FAIL. tracker (state): 22 image words, 84 other words differ (world positions,
   handles, frame counters, the snapshot's history): not a pointer question.
   Test: answer_words (CTest, hand-made processes).
6. Kind 10 / 11 (JumpRate vf30, JumpExit vf27, 311 records): answer_diff now reads them. Against a recording with
   HeroStateJump_vf30_inputs / JumpLocal_vf27_inputs (dev/peter_fall_jump_gate_1005, 7399...) it compares the fields
   vf30 / vf27 read at their native offsets (processor +0x3b8..+0x3dc, +0x43c, +0x474; driver +0x268..+0x2a0,
   +0x354, +0x374; proc +0x3a4; mover +0x6dc; Hero50 +0xa0/+0xa8), a host exit probe counting as a call only past
   vf27's own gate (type not 0xb/0xc/0x38, time in state >= 0.05). Against 6484 both hooks are absent: 2 coverage
   failures and "99 / 212 host records of answer kind 10 / 11 not compared". An unknown kind fails; kind 9
   (CameraCollision, 491 records) is named as not compared here.

## Remaining differences up to 186, with the reason (standalone with the fixes, and the GTA run's report)

- Row 116 (mover716 host 2 / MSM2 0, tm740/tm760/tm7d4 host 0): the seeded handover. MSM2's frame 116 is
  HeroStateBeamIdle on the tower (mover standing, its 0x113d250 ran with pad 116 and the MSM2 camera); the host's
  first step is 117 (seed_takeoff with the recorded Jump request) and its tracker update for "116" sees the seed's
  airborne mover job and a TM no tmInput has written yet. Nothing in the host can be that frame without running
  BeamIdle: the session would have to start perched (Seed::perch) so the host runs the frames before the takeoff.
- tm740 117..146 (MSM2 pitch -10.08 deg settling to -10.00 by 147, host exactly -10.00), perch gather view facing /
  eye / override angle (host lens FOV 79.317 deg = GTA's vertical FOV turned horizontal, MSM2 62), the outer limits
  that scale with it (horz 17.41/16, up 50.99/45, down 24.20/22), hunter camera - hero, and the 0.135 deg camera yaw
  relative to the hero at 116 (stick 70.2014/70.0666, camera 83.8616/83.7232 deg from the hero's forward) that turns
  the jump direction (JumpEnter +0x34 at 145: 23.666/23.709): the host camera starts from GTA's camera at the
  hand-over (Seed::camera, cameraFov, harness placement within 1 deg), not from MSM2's camera state. Camera owner.
- moverVel.xz 147, tm7a8.xz 148, hunter velocity.xz 147: position rounding at different world coordinates. Mover
  velocity is fl(actor) - position over dt; the host runs at LS coordinates (274, 83, 49), MSM2 at (182, 94, -26).
  data/scratch/claude-answers/rounding.py: rows 116..185 the actorDelta y is identical or one ulp(p.y) apart and the
  horizontal length within (ulp(x_h)+ulp(z_h)+ulp(x_m)+ulp(z_m))/2 on every row; 186 (swing entry) is the first row
  outside.
- tm +0x7c4 0x08000200 (MSM2) vs 0: HeroAbilityLock set-0 counted locks 41 and 59 (with 64, 71, 73, 78, 80, 81 in
  +0x7c8) present from load in every Peter recording (testset high_swings al_mask lock dump; dev/peter_retained_graph_1004
  al_add at load, all from fn_33d0010 ret 0x33d00af, a loop over a caller's bitmask; Miles: 41, 59, 70, 73, 78, 80,
  81). The host's lock has none. The caller of fn_33d0010 that supplies the mask is not captured (al_add keeps only
  the immediate return); fn_33d0010 has 10+ static callers.
- perch gather target selected / target fields, prompt slot 14 (code 6 flags 11 is the perch target prompt the host
  writes only with a target), hunter selected valid/point/lift, floor - hero: GTA's geometry and LS perch points
  against MSM2's; the outer limits above also differ.
- TM_TransitionPointLaunch called on 0..116 by MSM2 only: GTA owns those rows.
- config 38 heap pointer words: pointees not captured in the 37-hook reference (above).

## Merged and checked (2026-10-05 02:25)

Commits 9338ae992 (host TM inputs), 86b0728cc (reader, answer_words, tuning_source.py, sbs_diff passes
--tuning-source), 56e01e4c4 (this log), 6589df0c0 (point launch `called` compares from the host's first answer frame;
the 117 MSM2 calls before it are GTA's rows and are printed as not compared) merged as 6061fa814 (headcheck with the
mingw plugin PASS). data/gta/tuning/high_swings.tst.source generated by tuning_source.py from testset.1003-0354/high_swings.

CTest on the rebased worktree build, 11/11 PASS: air_host, airdive_host, ground_host, dodge_binding (its controlled
TM now sets +0x7a8 / +0x778 itself, as vf12 / 0x113d250 do before the states), wallcrawl_host, camera_seed_oracle,
clip_events_test, run_host, answer_words, live_pad, suit_menu. The same 8 pre-existing ones PASS on head 07ff5275c.

answer_diff with --tuning-source (data/scratch/claude-answers/final/):
- GTA run 003511 (old host code): 2 coverage failures (6484 has no Jump vf30/vf27 PRE hooks), 28427 numerical
  (raw reader 30818). setup.low/high/fixed same on 758 frames.
- tse_game on the merged host code (same argv): 2 coverage failures, 27291 numerical (report: 30164). Up to 186 gone:
  tmNoSpeedMomentum 186, frames since tm +0xa28 129, tm7a8.y 140 / tm +0x7a8 vel.y 140, tm +0x7ff 129.
- First failing rows now: 116 (config's 38 unproven heap pointer words, tracker (state), mover716 / tm740 / tm760 /
  tm7d4 of the seeded hand-over), 117 (point launch called by MSM2 only: BeamIdle's CheckTransitions of the take-off
  frame, the host enters the seeded Jump).
