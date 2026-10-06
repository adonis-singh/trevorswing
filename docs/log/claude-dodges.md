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

## 2026-10-06 (second pass) TM +0xd8, the AirDodge root step, the spline dodge

- TM +0xd8 0x1105280 (the dodge button's wall) ported: TransitionDodgeWallButton (port/state/dodge_to_wall.cpp) with
  a mode in state_dodge_to_wall_oracle (100,000 cases, 0 mismatches together with the existing modes; the vcomiss
  / jae stick gate lets a NaN stick through; 3/3 mutations caught). Block +0x14b60 (0x1151b60: armed for one frame
  by HeroButtonCache_Pressed(0x5f911068, 1.0, 0, 1) or the queued input 0x11382a0, along the targeting stick +0x184
  above 0.05 or the manager hint 0x1087220, range DodgeToWallData MaxRange (default 4, vf10 0x1f1efc0), fan 10 deg,
  raise 0.5, maxDot -0.2) hosted in HostZip next to block +0x14d10 (evaluate, arm, issue, candidates); 0x1148620 is
  HostZip::dodgeButtonTarget. HostDodge::roll's TM vf27 slot calls it; a granted request enters HeroStateDodgeToWall
  after the ground state's OnExit. dodge_host dodge_ground_wall: JumpLandIdle, B with the stick toward a wall 3 m
  ahead: DodgeToWall 4 frames later (Peter on dev/air_dodge: JumpLandIdle 904, DodgeToWall 907).
- AirDodge start root step (61.3 deg at 130 on sbs-dodges-20261006-034411): tse_game's native Peter (MSM2's clips
  through the ported graph) turns 43.7, 58.4, 61.3, 41.1 deg on rows 128-131, the same as Trevor. The dodge_air clip
  turns Peter's torso 24.2 deg per clip frame (30 fps) at its start (data/anim/retarget/dodge_air_vc82e3fa0.npz;
  Trevor's retarget 21.6) and the AirDodge rate function (vf30 0x12be6f0, state_air_dodge 1,046 checks 0 mismatches on
  testset/air_dodge) plays it at 2.7x for the first 6 rows, while the dodge_jump clip blends out. The step is Peter's
  animation; the feel-check limit (60 deg) is what fails, not the port.
- The spline dodge (HeroStateSplineDodge, TM vf29 0x1105fe0) needs dodge type 0x2b, which DodgeType returns only with
  a tracker target (0xf310a0 and tracker mode not 0/1); TransitionRoll and TransitionJump reach it only then. Targets
  are claude-wam's; not hosted here.
