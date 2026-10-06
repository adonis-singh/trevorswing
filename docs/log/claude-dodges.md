# claude-dodges

Workstream: host MSM2's dodges as MSM2 runs them in traversal (B = the dodge button, Back/View = cancel): the states
B reaches from the ported traversal states, the HeroDodgeManager they need, the MSM2 references and the GTA
side-by-sides. Worktree data/worktrees/claude-dodges, scratch data/scratch/claude-dodges.

## 2026-10-06 What B reaches in MSM2 (from the ported transition tables and recordings)

- Air states (Jump, Fall, SwingJump, the dodges themselves), swing, glide, point launch, swing kick: TM +0xe0
  TransitionJump 0x1105420. With TM +0x802 bit 2 and |v.xz| >= 4 it is HeroStateTraversalDodge (type 0x2c,
  TM vf33 0x1106930); otherwise HeroStateAirDodge (type 0x24, DodgeType 0x1087060 in a JumpBase state).
- Perch (BeamIdle / BeamMove, kind 1): HeroStateJumpDodge type 0x22, landing in HeroStateJumpDodgeLand.
- HeroStateDodgeToWall (AirDodge vf12 near a wall): A = TM +0x158 0x1108580 HeroStateJumpDodge 0x21 off the wall;
  B = TM +0xc8 TransitionRoll 0x11048d0 -> TransitionJump: an AirDodge away from the wall (the manager's hint).
- AirDodge / JumpDodge vf33: the dodge wall grasp TM +0x678 0x112cac0 (HeroStateWallGrasp). TraversalDodge's vf33 is
  HeroStateJumpLocal's 0x12ea880 (the jump grasp). WallGrasp with A and the stick neutral (grasp request +0x46 set):
  TM +0x158 0x1108580 HeroStateJumpDodge 0x23 (the "wall jump dodge" of dev/peter_wall_dodge_ref).
- Fall in tracker modes 2/4/5 (dive): vf71 0x12d39a0, the fall action: manager start type 9 and the
  'HeroStateFallAction' push the Fall processor's vf15 0x12d1840 stores (+0x4d9, +0x4dc).
- Ground B: HeroStateRoll (not hosted: the roll's TransitionRoll declines at its HeroStateRoll request, STAND-IN in
  dodge.cpp); TM +0xd8 0x1105280 (the ground dodge into a wall) is not hosted.

## 2026-10-06 Ported (exe oracles, 0 mismatches)

- HeroDodgeManager air dodge cooldown block of 0x108dde0 (DodgeManagerCooldown): dodge_manager_oracle 2.2M checks;
  TraversalDodgeData defaults (vf10 0x1f1f7b0) loaded into DodgeConfig.
- HeroStateJump DodgeStart 0x12de090 (processor vf37 of every jump class), manager chain 0x108ac10:
  dodge_manager_oracle jumpStart 2.6M checks; the dodges' floor clamp 0x145a970 (mover::FloorClamp):
  dodge_floor_oracle 2M checks.
- TM vf207 0x112cac0 (dodge wall grasp): wallcrawl_grasp_oracle mode 6, 1M cases.
- AirDodge / JumpDodge driver batches 0x12bfe10, 0x12c0000, 0x12e3ab0, 0x12e3d70 (state_dodge_batch.h):
  dodge_batch_oracle 1.2M checks; AirDodgeToWallData, JumpDodgeToWallData, JumpOffYankData loaded.
- TM vf25 0x11048d0 TransitionRoll up to the roll request: transition_roll_oracle 1.5M checks;
  DodgeIntoWallGraspMaxAngle loaded.

## 2026-10-06 Hosted

- HostDodge (msm2host/dodge.{h,cpp}): the manager bytes (0x10839d0's fields), start / jumpStart / chain / continue /
  cooldown / hint, TransitionJump, TransitionRoll, the off-wall JumpDodge; one per hero, updated every frame.
- AirDriver: TraversalDodge, AirDodge and JumpDodge (0x21 / 0x22 / 0x23) with their driver and processor OnEnter,
  CheckTransitions (vf12 DodgeToWall, vf25-vf29, vf33 grasps, vf64/67/68), motion batches, OnExit; air tuning
  TSAIR018 (airtuning.py: kinds keyed by type and vtable; data/gta/tuning/high_swings.tsair18).
- HostGround: HeroStateJumpDodgeLand (JumpDodge vf28).
- TransitionJump wired from every air state, swing, glide, launch, kick, beam; DodgeToWall's B (roll) and A (wall
  jump); WallGrasp's jump dodge (TM +0x158, type 0x23); the Fall's fall action.
- TM inputs: +0x802 bit 2 (vf12 0x1102720's traversal-dodge gate: tracker +0x76f bit 5, mover +0x45c not standing,
  !(+0x7ff bit 2)); game setting 0x6a (= 0, dev/dodge_setting, re/specs/abilities/dodge_setting.spec) in
  buttons.tbc.
