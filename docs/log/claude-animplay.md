# claude-animplay

Workstream: the user's animation complaints E, F, J, K/H on the batch perch diagnostics
(docs/feedback/2026-10-05-batch-perch.md; sessions data/gta/sessions/sbs-perch-c{1,3,4,5}-20261005-*, captured on
f1dcf8cf1). Scratch data/scratch/claude-animplay (trans2.py class timelines, cmp.py GTA bone steps against the port's
native pose, track.py bone tracks, gvars.py graph variables by name, reqs.py MSM2's recorded graph requests,
replay.py tse_game reruns of a session's invocation.json).

## 2026-10-05 causes

E (air combo frozen). air_tricks perch: melee_air 509 (Combo_Air_1, 40 frames) -> swing_kick 518..567. The swing kick
host (HostSwingKick) ran the kick's motion on its own clip clock and requested nothing on the hero graph, and
AnimDriver's onGraph() did not list Move::SwingKick, so the GTA task stayed on combo_air_1 at its last set phase for
the whole kick (58 frames of one pose). MSM2 (testset.1005-0709/swing_kick 509 and 622) requests SwingKick
0x932e8f5d on the hero graph from HeroStateMeleeBase OnEnter (request returning to 0x1247c4d, blend argument
negative), the class the kick snapshot holds at TweakSync +0x150. The kick's vf30 sets the graph rate (0x28ce590)
and vf13's ExitAnim puts it back to 1 and calls 0x28cb150. Note: MSM2's reference did air tricks there; the host's
melee_air comes from its path (swing jump then X), a traversal divergence, not an animation one.

J (web wings pose stuck, then crumple). zip_wings perch glide 255..333: the glide host's anim graph calls were
STAND-INs (AnimRequest resolved the snapshot clip only, SetGraphSpeed / SetAnimParam / GraphReset / AnimRequestBool
did nothing, GraphInGlide false, graph phase 0 and nothing pending), and onGraph() did not list Move::Glide: the
graph kept Web_Swing_Jump_High and the ped held that clip's last phase until Wingsuit_To_Land. MSM2
(testset.1004-0159/peter_zip_wings 662..793): Wingsuit_Intro_FromAir from the glide's OnEnter (0x143d31a), then
Wingsuit_Fly, then Wingsuit_To_Land from the landing.

F (fall: Trevor holds fall_cycle, snaps to the dive at the end). charge_jump perch 191 and slingshot perch 166: the
fall requests Fall_ToDive_Slow (0x3dca48fc, rate set so it ends at the landing), which the port's graph at
f1dcf8cf1 resolved to no clip (its clip node is keyed by a group named like the class), so the instance ended at
once, the fall's AnimNearEnd re-requested Fall_Cycle (GTA 168 / 193) and the only dive was Fall_Land's
fastfall_to_land crossfade (0.25 s) at the landing. MSM2 (testset.1004-0159/peter_charge_jump) plays
Fall_ToDive_Slow 191..233. Fixed on main by 5af85ac97 (clip group keys named like a class resolve as groups); the tse_game replay at the head plays Fall_ToDive_Slow 166..204 (slingshot) and 638..686
(air_tricks).
- Root: the actor stays upright through the fall (actor up row 1.0 on every fall frame of the slingshot replay); all
  body orientation is clip content, so no root rotation is missing.
- Layers 1/2: the falls request Air_Lean (layer 1, additive lean poses by Lean, 0x12dd447) and Air_HeadAim (layer 2,
  head aim by Head_Aim_Horizontal). Both are exactly identity at 0.5 (anim/bake_swing.py evaluator over the clips:
  0.0 deg on every joint for every fall mode). In the charge_jump and slingshot falls Lean is 0.500 and
  Head_Aim_Horizontal 0.499..0.500 on every frame after the first 3 fall frames (Lean 0.02 -> 0.33 while Air_Lean
  blends in over 0.25 s), so the missing layers change nothing visible there. They do elsewhere: Lean held at 0.73
  (high_swings swing_jump 211..) or 0.79 (swing_jump_chain 333..) or 0.0 (jumps in air_tricks 487.., corners_turns
  499..) gives Air_Lean deltas of 12..50 deg on head, arms and legs (FastFall at Lean 1.0: left upper arm 50 deg).
  Not played yet: GTA's scripted task has three lerp priorities and no additive slot that survives the in-air fall
  task, and baking the layer into each air class needs Lean x blend-weight axes on every air class grid.

K/H (a few odd frames). cmp.py: GTA 6-bone steps (head, hands, feet, pelvis in ped space) against the port's native
pose steps (body joints, entity space) on the same frames:
- zip_wings swing start 107..111: GTA 0.79 / 0.40 m vs MSM2 0.70 / 0.42 m: Web_Swing_Intro_LH's start out of the fall
  pose is that fast in MSM2 (Peter's own clip). Task restarts at grid-triangle changes (108, 110, 118) keep the pose
  (track.py: bone positions continuous across every anim_playing 0 row), so the restarts are not the glitch.
- slingshot 315: a one-frame 0.61 m GTA displacement of the ped (drift_x -0.58, drift_y -0.19 in the CSV) while the
  charge holds the ped still; the bones move with the ped, the clip is continuous (baked slingshot_charge_ground has
  no step over 10 deg outside its first fingers' frames). A GTA physics push, not animation.
- slingshot 166..168: the Fall_ToDive_Slow flash (F).
- slingshot 350, swing_jump_chain 174 and 322, high_swings 369: graph cuts (new class word 14 = 0, no transition
  entry; claude-baketags measured MSM2's own steps of 104..169 deg at such cuts).
- jump_zips mid-air shake / high_swings, swing_launch: the ped's per-frame drift from the commanded position varies
  0.29..0.47 m (jump_zips 120..170) and alternates 0.1 / 0.5 m frame to frame (high_swings 130..155): the host's
  placement against GTA's physics step, not animation (handed back as a finding).
- swing_jump_chain: the GTA run left the offline replay's path (heading 306 vs 266 at 316), so its later frames have
  no native reference in that session.

## 2026-10-05 fixes (merged)

- cf7522061 (E, J): HostSwingKick::animClass() (TweakSync +0x150 of the snapshot); Ported requests it on the hero graph
  before the kick's vf27, sets the layer-0 rate to the kick's playback rate after each step (vf30's 0x28ce590) and at
  exit rate 1 + Restart(0) (vf13's ExitAnim). WingsHost gets the glide's own graph calls (graphRequest / graphSpeed /
  graphVar / graphVarGet / graphInGlide / graphReset / graphPinTag); the stand-ins in wings.cpp are gone, and
  Ported answers graphPhase / Pending / Blending / NearEnd from the hero graph (LayerTime(0), layer 0 non-empty,
  Completion().ended bit 0, NearEnd). The snapshot keeps supplying the requested clip's length / ranges / wingsuit
  vars (one variant per clip in wings.twt); its anim params are no longer read. AnimDriver's onGraph() adds
  SwingKick, Glide and DodgeToWall (Dodge_ToWall was already requested by HostDodgeToWall, and held the previous
  clip too). Offline (tse_game on the sessions' invocation.json): air_tricks swing_kick 518 / 547 SwingKick 0x932e8f5d;
  zip_wings glide 255 Wingsuit_Intro_FromAir, 319 Wingsuit_Fly, 333 Wingsuit_To_Land (MSM2 peter_zip_wings: intro 662,
  fly 741, to-land 793); glide positions identical to the old replay on all 340 frames. Tests: aim_host melee_air
  (now also the swing kick on SwingKick: fall@0 melee_air@7 swing_kick@13), groundexit_host wings_land (the glide's
  classes start with Wingsuit_Intro_FromAir), abilities_wings_host (916 s, pass), swingkick_host, animdriver_host,
  perch_takeoff_host, cliptags_host pass.
- 990eb80c0 (J, also slingshot): anim/bake_classes.py bakes Direction_Pitch (graph hash 0x9d1aea3d) as X on its 1-D
  blend range ends for the 36 classes that blend on it with no other X (Wingsuit_* 0/0.5/1, Slingshot_* charge and
  jumps, HandPlant_*, WebZip twists / to-perch). The glide moves it 0.5 -> 0.85 (zip_wings replay 256..328); the old
  bake held 0.5. Installed with claude-dodgeaim's bake from main 61d2ee985 (14:39; wingsuit_fly X 0,0.5,1 Y Lean).

## Found, not fixed (other owners)

- Jump states run no air lean: the host's jump path (AirDriver::motion, not fall_) runs the predictor, JumpVf30 and
  the lines, not batch A's vf31 0x12dd330. MSM2 (testset.1004-0159/high_swings 209, 367, 455, 746) requests Air_Lean
  and writes Lean 0.5 at every swing jump; the host leaves Lean at the swing's last value (high_swings 0.73,
  swing_jump_chain 0.79) through the jump. JumpVf31 assumes vf44 false (true for Fall only as ported), so hosting it
  for the jump classes needs their vf44.
- Ped placement shake: drift (GTA's position after its physics step minus the commanded one) in the air varies by
  0.1..0.5 m frame to frame (high_swings 130..155, swing_launch 144..155) and 0.29..0.47 m in jump_zips 120..170.
- slingshot 315: a one-frame 0.61 m GTA push of the ped during the ground charge (drift spike).

## 2026-10-05 part 3 items and GTA confirmation

- E2 rate (a2073af94): HeroStateMeleeAir OnEnter 0x1242f30, after HeroStateJump_OnEnter (rising entry: rate 0.001),
  clears +0x474 bit 6 and sets layer 0's rate to 1 (0x1243181..0x124319b); its processor vf30 / vf31 are `ret`
  (0x1243be0 / 0x1243bf0), so the host's jumpRate skipping the windup is right. The host lacked the rate-1 write, so
  Combo_Air_1 stayed at its first frame. aim_host melee_air now checks the windup clip advances (0.200 s by the kick).
  MSM2's later 1.16..1.18 rates during the windup (testset.1005-0709/swing_kick 504..509) come from outside the state
  (no caller recorded): not hosted.
- E2 facing, not fixed: the windup is a STAND-IN (Jump motion with the dev/swingkick-1 snapshot); in GTA it moves
  17 m/s along a recorded direction and the Jump facing turns Trevor to it (heading 314 -> 189), the kick then faces the
  stick (349). Needs HeroStateMeleeAirLocal vf56 0x1245250 / vf57 0x1245be0 (move root motion, target warp).
- A2 (fcfd6a8ec): AnimDriver::handBack(swing) runs the held clip on at its instance's rate (ClipPlay::rate) and
  release() blends it out over the graph's blend seconds of the class the ground state requested (Current(0)->blendSecs:
  Move 0.25 s, Idle 0.35 s in groundexit_host). GTA (animplay-e3 corners_turns): still reads as a snap because the host
  leaves JumpLand at 373 (37 frames) and MSM2 at 398 (61 frames, crouched until then): JumpLand's exit timing.
- M: air_tricks 249 is a one-frame hand-back (SprintMount's TransitionRun) before A re-enters at 250; MSM2 never mounted
  there (path divergence at 227). N: the host camera after that re-entry (6.8 m at 270) starts from GTA's camera;
  MSM2 is in Fall at 4.3 m.
- 414f8a004 also logs graph_direction_pitch in the plugin CSV (sbs_diff's grid axis for the Direction_Pitch classes;
  the first render of animplay-e1 failed on it).

GTA: animplay-e1-20261005-153427 (229865275: charge_jump, F confirmed: Fall_ToDive_Slow 229..294, checks pass),
animplay-e3-20261005-155331 (fcfd6a8ec: air_tricks, zip_wings, slingshot, corners_turns). Videos and notes:
data/scratch/claude-animplay/out/.
