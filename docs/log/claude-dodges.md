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
- Ground B: HeroStateRoll (hosted in the third pass below; before it the TransitionRoll declined at its request, in
  dodge.cpp); TM +0xd8 0x1105280 (the ground dodge into a wall) is hosted in the second pass.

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

## 2026-10-06 (third pass) JumpDodge 0x23 timing, HeroStateRoll hosted

- JumpDodge 0x23 (the wall grasp's jump dodge) ran 0.87 s on the host against Peter's 1.53 s. dev/peter_wall_dodge_jd
  (only the jump_dodge spec hooks, full frame rate): MSM2's 0x23 request has vy 11.11, gravity 24.69, processor
  +0x474 0xc1 (bit 6: the clip fitted to the landing), rise rate 1.087, JumpDodge 238 -> Fall 327. Two host
  differences: 0xf3c0d0 gives types 0x21 and 0x23 the same motion config (+0x798, DodgeJumpFromWall) and the host
  used 0x23's own entry (vy 11.43, gravity 32.65); JumpPeakEvent's AnimGoesToGround (+0x138) defaults to 1 (DDL vf10
  0x39a6000) when the clip's event has no value, and the host read 0, so +0x474 bit 6 stayed clear and the clip ended
  at its own length. Fixed in dodge.cpp (Fill::motion) and fallproc.cpp (JumpPeakFlag). tse_game on the wall take:
  jump_dodge 269 -> fall 361 (Peter 265 -> 358). dodge_host dodge_wall_jump now lands in HeroStateJumpDodgeLand.
- HeroStateRoll (port/state/roll.cpp, state_roll_oracle) hosted in HostGround: State::Roll, request(RollRequest),
  processor and HeroStateRollLocal envs (ground.cpp DodgeRollProcEnv / DodgeRollEnv / DodgeRollAir), frame order
  CheckTransitions, graph advance, processor recovery + motion, driver motion + action. HostDodge::roll returns the
  request (RollResult::roll); the ground states and DodgeToWall (B on the ground) enter it. The landing predictor
  runs on the processor's +0x110 block (HostPredict::predict with a result block); the DropoffHunter direction
  override +0x490/+0x49c is set by the roll and cleared at every state change (0x11396f0). Not on the host, named in
  ground.cpp: targets, platforms, combat/lock/camera-group components, invulnerability, leg IK (STAND-IN as Idle's).
- dodge_host: dodge_ground_roll / dodge_ground_roll_dir (JumpLandIdle, B: roll 34 frames = 1.13 s, 3.96 m; Peter on
  dev/peter_roll_alerted_ref: AlertedIdle, B: Roll 7.03 -> 8.15 s = 1.12 s), dodge_ground_wall_roll (B in a ground
  DodgeToWall: Roll 3.91 m away from the wall; dev/air_dodge 907 -> 925).
- MSM2 takes: dev/peter_roll_alerted_ref (B in AlertedIdle: Roll), dev/peter_ground_roll_back_ref (B + stick back in
  AlertedIdle: Run for 2 frames, then Roll; no wall within the dodge button's reach there).

## 2026-10-06 (fourth pass) re-renders on main 47f7dcf71 (frozen hosted ped, settled hand-back)

- sbs-dodges-fix-20261006-104900 (renders --diagnostic, ~/Desktop/trevorswing-videos/dodges on the Mac):
  air_dodge: every state and start row equal to Peter's through 291 (JumpDodge 102, AirDodge 128, Fall 160, Swing 169,
  SwingJump 242, TraversalDodge 259, Fall 291); feel lint passes; fails only root_step_max 61.3 deg at 130 (Peter's
  own clip at the AirDodge's 2.7x rate, see the second pass; the lint's authored-cut exemption covers row 128 only).
  wall_jump_dodge: jump_dodge 269 -> fall 361 (Peter 265 -> 358, was 0.87 s before the 0x23 fix); camera over MSM2's
  0.1 on 13 rows from 270; GTA's landing (390) is after Peter's window.
- MSM2 takes for the roll and the ground wall dodge press B in JumpLandIdle (5.85 s): the host hands back to GTA once
  Idle settles, so a B in AlertedIdle (7.0 s) would reach GTA's own locomotion. dev/peter_roll_ref: JumpLandIdle 341,
  Roll 354 (5.92 s) -> AlertedIdle 420 (1.10 s). dev/peter_ground_wall_dodge_ref: JumpLandIdle 338, B with the stick
  back: Run 349, DodgeToWall 353 (5.93 s) -> Fall 421 -> JumpLandIdle 492. present_reference's map refused one take
  (the producer's last buffer with result -5 at the stop); the retake mapped.
- sbs_spot.py: HeroStateDodgeToWall is a wall check (host state dodge_to_wall).
- HeroStateRoll at a drop edge called TM +0xc8 with flags 0x40 and the host threw (tse_game spot 616.65,-604.08 of
  the ground wall search); GroundHost::roll now takes the flags (HostDodge::roll passes them on).
- anim/bake_classes.py CONFIGURED: Dodge_Ground (HeroDodgeConfig DodgeGround AnimName; RecoveryAnimName empty,
  WaitForDodgeRecovery 0, printed by dodge_host). Rebaked (930 classes, 8826 clips, 5 dictionaries); the plugin had
  stopped at the roll with "class ec2a937d has no baked clip" (sbs-dodges-roll-20261006-111809).
- sbs-dodges-roll-20261006-113229 (spot -964.47,-1055.68 heading 327.1): roll 354 -> idle 420 as Peter's Roll 354 ->
  AlertedIdle 420; checks pass; the state diff fails from 211 (GTA's lower roof is longer: Trevor runs off it at 235,
  lands at 260 and waits in JumpLandIdle for the B). Trevor's roll speed is 0 from 379 at the canal edge (not logged
  why; HeroStateRollLocal stops at a DropoffHunter drop 1 m ahead). The top-40 spot search's best spot landed on a roof
  GTA does not end and handed back in Idle before the B; -155.6,-148.75 had GTA's camera 5.9 m off at the hand-over.
- sbs-dodges-gwall-20261006-113722 (same spot, heading 325.4; 4 of 160 played perches reach DodgeToWall): Run 349,
  DodgeToWall 353, Fall 421 on both sides; feel lint fails only penetration (camera in a hedge on rows 372, 379).
- Videos with notes: ~/Desktop/trevorswing-videos/dodges/{air_dodge,wall_jump_dodge,ground_roll,ground_wall_dodge}
  _DIAGNOSTIC.{mp4,txt} and _sheet.png on the Mac.
