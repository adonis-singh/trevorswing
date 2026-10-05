# claude-airmelee log

Owner: claude-airmelee (Claude), worktree data/worktrees/claude-airmelee. Workstream: air melee motion and facing,
air lean, landing end timing, ped placement, hand-back, mount legs, the swing kick's web (coordinator brief 10-05 and
user feedback parts 5/6). Scratch: data/scratch/claude-airmelee (takes, scripts, renders in out/).

## Task 1: combo air 1 turns Trevor to the camera, then he snaps forward for the kick

Cause: the host ran HeroStateMeleeAir with the plain Jump motion over a recorded windup FallData; MSM2's
HeroStateMeleeAirLocal overrides vf39/vf40/vf46/vf48/vf56/vf57/vf58 (its own speed records toward the move's
direction, no target) and its OnEnter sets the tail from the move.

Fix (merged):
- cc3ab8505 motion: speed records 0x1465a30/0x1466b20 and inits 0x1459c50/0x1459e40, RangeMap 0x1466550,
  vf39/vf40/vf46/vf48/vf56/vf57/vf58; state_melee_air_oracle.
- 5606defaa HTM +0x168 0x1108c30's request (gates, mover velocity, MaxInitialSpeed cap, KeepMomentum turn);
  state_melee_air_request_oracle.
- 904fa5cad OnEnter 0x12444a0 around HeroStateJumpLocal_OnEnter; state_melee_air_enter_oracle.
- 6f372426b hosted in HostAir (windupRequest / enterWindup, FrameEnv vf39 and vf41 overrides); the recorded
  windup FallData is gone. tse_game replay of air_tricks: heading stays 337-339 through melee_air (was a 180 deg
  turn) and the speed is the records' (was 17 m/s).
Still not MSM2 (STAND-IN, commented in air.cpp): the WAM attack pick (ComboAir1 without targets, its
HeroStateType and config as dev/airmelee-sk recorded them), the processor OnEnter 0x1242f30 image, the
vertical-offset component 0x1053150 (answers true / 0 as in all 161 recorded calls) and the CeilingCushioner.

## Task 2: air lean

b83918556: every Jump-derived processor runs batch A's vf31 0x12dd330 (their vf44 0x12de770); state_fall_proc
checks vf31/vf34/vf21 in every Jump-class batch. Additive layers 1/2 (Air_Lean / Air_HeadAim): not applied. GTA's
scripted anim task has three lerp priorities and no additive slot, and baking them in needs more grid axes than the
three slots carry; there is no exact application with the current playback.

## Task 3: landing ends too early ("snaps up nearly instantly")

Cause: JumpLand's motion prologue reads the clip's AllowSpeedTransition range into +0x368 (the hold before a gait
change may leave the landing). anim/graph_data.py kept only EVENT_TYPES and AllowSpeedTransitionEvent
(0xdaec0b0d) / AllowStopTurnEvent (0x36671470) were not among them, so on the host every Land clip lacked the range
(+0x368 = -1). MSM2's first corners_turns landing plays 0x39569193 (1.8 s) with AllowSpeedTransition at 1.0 s.

Fix (merged): 742139075 the prologue 0x12e6ee0/0x12e6c60 ported and hosted (stop-turn bits and event, handspring
range with the QuickRecoveryPerk, +0x368); state_jump_land_motion_oracle. 4faa64439 graph data keeps both event
types (peter.tsag / miles.tsag regenerated and installed 18:34). tse_game replay of the corners_turns answers:
JumpLand 336 -> 397 (61 rows, was 37); MSM2 337 -> 398 (61). GTA airmelee1-20261005-183548: the same 336 -> 397;
render: Trevor's landing pose follows Peter's through 394.

Consequence: with the prologue hosted, a landing whose clip has the HandspringExitOn range takes TM +0x2a8 with Jump
type 0x33 (the handspring). peter_air_tricks_perch reached it in GTA (plugin fatal "0xf3c0d0 jump type", sessions
183131 and 183548 at rows 466/567). 5c2c93154 hosts it: AirTuning kind 0x33 from testset/swing_jump_chain (frame
5773), HeroTraversalConfig +0x990 motion and +0x1b80 speed, TSAIR017 (high_swings.tsair17 = tsair16 with the kind
and fields spliced in, data/scratch/claude-airmelee/tsair17.py, merged 993d47696); air_host checks its vf41 in
corners_turns (60), hitches (70), low_swings (22): 0 mismatches.

eef2bb83c: graph data also keeps AnimMeleeDamageEvent, SyncedAnimImpactEvent and MeleeAirFallNoTargetEvent (MeleeAir
vf39 reads their ranges). Other ported states query clip events the graph data drops too (FinalizeMotion,
AllowWallRunSteering, AllowWallRunTransition, AllowFiring, AnimInitialMotionComplete, WAMPoseTag, AnimEnableGround,
AnimLand, AnimScaleDriverRateOn/Off): keeping them all sends wallrun_host into the unhosted root motion 0x425ee0, so
they are left to their owners (list in the commit message).

## Task 4, the hand-back "tp's a bit back", and feedback part 7 (fall landing flip, slingshot snap)

Ped coordinates are continuous through every hand-back (sbs csv). The visible jump was the pose: Host::exit cleared
GTA's tasks immediately on every grounded hand-back and then started the held clip with TASK_PLAY_ANIM at phase 0,
setting its time with SET_ENTITY_ANIM_CURRENT_TIME in the same frame, which does not reach the first pose. corners_turns
(183548): Trevor upright on the hand-back frame, root ~14 cm back, feel lint hand_back_snap neck 3657 (limit 907);
pose-falllanding: the held roll restarted from its start, upside down for a few frames ("random flip"); ragdoll stayed
0 in both (not a ragdoll or penetration).
Fix (merged): bfbbe01f1 clears only while IS_PED_FALLING (GTA's fall task; 0 after every hosted landing); a99733c6a
starts the held clip at its phase through TASK_PLAY_ANIM's start-phase argument. GTA airmelee4-20261005-193513:
hand_back_snap empty in corners_turns and peter_fall_landing (was neck 3657 at 398 and 795), the landing pose carries
on into GTA's locomotion, no flip after the fall landing; slingshot: the superhero landing pose is held to the
hand-back and rises over ~8 frames, lint still flags 731 (spine 2047 vs 697).

web_wings (feedback c): reproduced in airmelee4 at 10869-10871 (swing_jump after the zip, 26 m/s, 8 m above a roof):
GTA's IS_ENTITY_IN_AIR drops to 0, GTA moves the ped 1.3 m up against the commanded position (drift_z 1.31, expected
v dt 0.14) and the root bone is 0.75 m below its usual offset for that one frame; no collision row, ragdoll 0. GTA
resolves its ped capsule against its own map (an object the host World does not have), and that frame is drawn.
Not fixed: disabling the ped's collision while hosted would remove these pushes but CrossGame reads the vehicle
impacts from GTA's collision of the same ped.

## Mount legs (sprint_mount_rl X 2.37)

The mounts, jump dismounts and vaults blend their clips on Vault_Distance (X) and Vault_Height; the bake held
Vault_Height at 0.5. 9ab11c6e2 bakes it on its 1-D blend range ends (rebaked from main 18:16-18:29, installed).
airmelee4 air_tricks: sprint_mount_rl at X 2.35 with Vault_Height 1.08, the lead foot on the parapet.

## Swing kick web (feedback G3)

The coordinator's lead (kind-7 rope from HeroRopeAttachEvent at air_tricks f4542) is a different web: testset
air_tricks f4542 is inside HeroStateAirTrick2 (entered 4522), whose trick clips carry HeroRopeAttachEvent /
HeroRopeReleaseEvent (handlers 0xaae010 / 0xaae380, kind-7 update 0xaaea70). The kick's own line:
- Its clips (aggro_melee_swingkick_*) carry StartWebLineEvent (0.1 s, kRightHand, OverrideLocation of type
  0xe0f919f8, OverrideRopeType kSwing) and StopWebLineEvent. The hero component WebLineEventManager (ClassInfo
  0xb21e980, init 0x1031e60) handles them: 0x1032d90 -> 0x1032350 spawns a WebShooterLine entity (0xb21ea90) whose
  0x1034080 acquires a kind-2 rope (slot 1, cfg 0 = KindConfig, user 5 or 0x15) and 0x1034e00 updates its far end
  each frame; StopWebLine 0x1032e70 -> 0x1032f50 -> 0x1034720 releases it (0x1033eb0), the entity dies 2 s later.
- The far end: location 0xe0f919f8 takes the manager's per-slot point (mask +0xc8, points +0xd0) when set. The kick
  state sets it: HeroStateMeleeTweakSync 0x125af80 (hunter mode +0x570 1) puts MeleeSwingPointHunter's result
  (0xf3d9b0 / 0xf3d960; rays 0xf3de10, results 0xf3ed70 / 0xf3e1e0) or +0x524 + (0, 50, 0) into 0x10330e0.
  dev/airmelee-wk (this take, testset swing_kick): SetFarPoint (211.9, 58.1, -36.5) every frame, hero at y 21.5.
  testset air_tricks' kick after a trick instead hangs the line on the hero's RT_webEnd joint (SetFarJoint).
- Ported: the rope far end on an entity joint (f243c38c6, webline_far_end_oracle). Not ported: the hunter, the
  TweakSync web point, WebLineEventManager and WebShooterLine (about 2500 lines of decompiled code with their
  component lookups); without the hunter the point is not computable, so no stand-in line was added.

## GTA sessions and renders (data/scratch/claude-airmelee/out)

- airmelee1-20261005-183131 / -183548: corners_turns (183548 has the AllowSpeedTransition fix: JumpLand 336 -> 397, MSM2
  337 -> 398); peter_air_tricks_perch stopped at the unhosted handspring (fixed by 993d47696).
- airmelee3-20261005-185407: corners_turns stopped at "no layer-0 instance pushed a pose" in GTA mode at row 873 after
  a sprint hand-back (the fatal now names the instances, 81b018b9e); not reached again in airmelee4.
- airmelee4-20261005-193513 (all fixes): corners_turns, peter_fall_landing, peter_slingshot_perch, web_wings_perch,
  peter_air_tricks_perch (the run completed; sbs_host then stopped the session on its 0.015 m pre-hand-over travel
  check, as in webs2/webs3). airmelee5-20261005-194854: peter_jump_zips_perch. Diagnostic renders and sheets copied to
  out/ (airmelee2_corners_turns: the landing fix before the hand-back fixes).
- The air_tricks runs never reached MeleeAir (the host's path differs from MSM2's before the X presses); the melee air
  evidence is the tse_game replay above.
