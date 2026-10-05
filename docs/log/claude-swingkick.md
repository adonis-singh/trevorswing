# claude-swingkick log

Owner: claude-swingkick (Claude), worktree data/worktrees/claude-swingkick, scratch data/scratch/claude-swingkick.
Workstream: the swing kick's web line as MSM2 runs it (claude-airmelee "Swing kick web": the hunter, the kick web
point, WebLineEventManager and the WebShooterLine entity), drawn by the host's web drawer.

## 10-06 01:30 Reference take dev/swingkick-web

- Pad harness/testset/swing_kick.json (Peter, peter_tower), specs: data/scratch/claude-swingkick/take/skweb.spec
  (hunter batches 0xf3d2d0 / 0xf3d350, rays 0x2c006d0 and results 0x2beea10 / 0x2bf1a40 from 0xf3de10 / 0xf3ed70,
  AimPoint 0xf3d860, TweakSync batch 0x12579a0 and web point 0x125af80, SetPoint 0x10330e0, line batch 0x1033490,
  Update 0x1034e00, Die 0x1033870), claude-airmelee's webkick.spec, testset webline / state / abilities_swing_kick.
  2948 frames (expect_states stops at the second TweakSync), kicks 3839-3856 (early exit) and 4543-4640.
- MSM2 frame order (kick 2): frame start: clip events of the last advance (StartWebLine 0x1032d90 at 4550 -> spawn ->
  Attach -> acquire kind 2 slot 1 -> Update(0) -> SetFarPoint); the WAM picker 0xfcb280's AimPoint; the state
  machine (TweakSync vf27 at 4543 aims the hunter at +0x524); hero_update: hunter batch A (results), TweakSync batch
  (vf30 step, then 0x125af80), hunter batch B (24 rays), line batch (Update(dt) -> SetFarPoint), rope manager update.
- 4543: no result (f50 0) -> +0x530 = +0x524 + (0, 50, 0), AimPoint(+0x524, -1, -1); 4544: batch A finds
  (255.84, 68.56, -19.20) from the rays issued at 4543 -> +0x530, +0x570 = 2, hunter reset; the line (4550) takes it.
- The WAM picker 0xfcb280 (0xfcbf56) aims the hunter at Driver_ActorPosition (the hero) with (1.0, -1) every frame of
  a window that starts with the MeleeAir windup's entry (4531, 3829, and in windups without a kick) and lasts 53-75
  frames (graph query 0x1056430(…, 0x2221b6d3) / target +0x4c == 2, WAM not ported). Batch A's choice reads the
  current aim point +0x94, so the kick's second frame chooses among the hits relative to the hero position the WAM
  set that frame.
- The clip event (aggro_melee_swingkick_far_spiderman, 0.1 s): HandType kRightHand, OverrideLocation {Type
  WebLineLocationOffset, Obj {Offset (0,0,0)}}, OverrideRopeType kSwing; StopWebLineEvent at 1.2 s without payload.
- Who stops the kick's line at the TweakSync exit (dev/swingkick-web2, skstop.spec: 0x1034720 with 0x600 bytes of
  stack): TweakSync vf13 -> HeroStateMeleeBase vf13 0x12474f0 (return 0x124760f) -> melee component 0x10b85xx ->
  component framework 0x29ba68b -> WebLineEventManager vf3 0x1031fd0 (stops both sides' rings, +0xb8 / +0xbc = 0).
  The same reset runs at every melee state exit (the MeleeAir windup's exit into the kick: 3901 before the kick's
  state_enter). The clip's StopWebLineEvent stops it through 0x1032e70 -> 0x1032f50 when the kick runs to 1.2 s.
