# Ground locomotion: HeroStateIdle and HeroStateRun

Status: located (abilities, 10-02). Phase 2 (GOAL "The player in the standalone engine is Peter Parker"): the
player's ground movement is MSM2's own. The JumpLand family, ledges and the ground mover are zip-port's
(`docs/re/mover.md` for MoverStandard). The jump checks out of Idle and Run are in `ground-entry.md`.

## States

| State | processor (ClassInfo, vtable, size) | driver Local (ClassInfo, vtable, size) | test set frames (testset.1002-1507) |
|---|---|---|---|
| HeroStateIdle | 0xb2503d0, 0x5442e18, 0x170 | 0xb2507c0, 0x5443050, 0x180 | Idle ~4400, AlertedIdle ~2000 |
| HeroStateRun (walk, run, sprint, starts, stops, turns) | 0xb248790, 0x544a238, 0x188 | 0xb2488c0, 0x544aab0, 0x358 | ~6000 |

There is no walk or sprint state: Run covers all three gaits (SpeedIndex below), and starts, stops and turns are
phases of Run (`+0x144`) whose motion comes from the anim graph's root motion. Peter enters Idle and Run from the
landings (JumpLand / JumpLandIdle), from each other (Idle vf21 -> TM +0x70 0x1103340 Run; Run -> TM +0x68
0x1103080 Idle / IdleChargeJump / AlertedIdle) and leaves by the jumps, TransitionFall (ground lost), the wall
engage and the combat / interaction slots.

## Data flow of one Run frame

Driver (HeroStateRunLocal) and processor (HeroStateRun) talk through two messages whose fields are keyed by DDL
member-name hashes (`crc32_name`): the Action message (phase A) and the Update message (phase B).

Phase A, `HeroStateRunLocal` motion 0x1308910:
1. `+0x29c` moves toward 0.15 (sprinting, `+0x241`) or 0 at 2/s; HeroMoverManager_LiftFeet with it.
2. vf40 0x13055c0, vf41 0x13057d0, vf20 0x1302df0 fill the frame's input block (stick, speeds table).
3. `+0x220` = 0.75 * clamp((time in state - 0.1) / 0.9, 0, 1) (1 when `+0x34c` bit 0).
4. 0x1309840, then vf32 (+0x100) gives the desired direction `+0x158`.
5. Planar speed of the mover relative to its platform (mover +0x2d4 minus +0x3c4 / +0x304 ..., over dt +0x44c),
   divided by mover +0x6e8.
6. 0x1307780 picks SpeedIndex `+0x188` (0x17 walk, 0x18 run, 0x19 sprint) from the stick magnitude `+0x170`, the
   sprint flag and the walk/run threshold, and returns the target speed: the gait's min..max (input block [0..1]
   walk, [2..3] run, [4..5] sprint, [6] walk/run stick threshold) by stick magnitude; in a start (`+0x144` 2) it
   fades out over `+0x174` 0.03..0.10.
7. vf34 0x1304ca0: the phase machine (RunPhaseStep below; phases 8 / 9 are the crowd clips 'Crowd_Strafe',
   'StepAround_Rht').
8. vf23 0x1303ab0 (+0xb8): the facing. vf22 0x13030c0 (+0xb0): the Motion vector, see below.
9. A goto driver (HeroInputDriverGoto, [cache+0x2c8]) can bend facing and Motion inside its angle window.
10. vf51, 0x1306c60, 0x1306610, vf24 (+0xc0, 0.15, 6.0): final Motion / facing adjustments.
11. 0x0f31e30 (traversal tracker 0xb1f3990, 0.7): the path constraint 0xf31740. Only when the tracker's entity
   handle +0xfc resolves to a kind-4 entity (+0x5f) it projects Motion and Facing onto that entity's spline
   (0x29e7250, 0x429df0, 0x3108c00, 0x310f440); else false. Free roam has no such path.
12. Action message: Motion cb86ef8f (vec3), Facing b37847ee (vec3), 71e819a6 (`+0x170`, stick magnitude), c9a08f92
    (`+0x1e8`), AnimRateScale c6d5613e (`+0x1f4`), Direction bcb74ebf (`+0x19c`), SpeedIndex 8011f4c8 (`+0x188`),
    SnapFacing 7a248ff0 (`+0x150` bit 3), 5263ab89 (`+0x150` bit 4), Sprinting f877c628 (`+0x241`), 955047ae
    (`+0x34f` bit 2), Twist 31b78a49 (`+0x27c`), cb342342 (sprinting in phase 3, or `+0x17c`).
13. Sprint momentum `+0x24c` (SprintMomentum, ported in `port/state/ground_jump.cpp`), timers `+0x28c` / `+0x290`.

Processor vf15 0x12ff8e0 (the Action handler) copies Motion to `+0x114`, Facing (default mover +0x680, the actor
forward), 5becae87 to `+0x13c` (default -101), stick magnitude, then calls vf22 (+0xb0) and
`MoverStandard_Move(mover, Motion, Facing, SnapFacing, 1)`. So Run's position comes from Motion, not from root
motion, except in the phases where vf22 takes the graph's root motion.

Phase B 0x130a1d0: vf 0x108 0x1304ba0 (a look message with vf30's yaw / pitch, then 0x28ce350 on the graph),
vf 0x118 0x13053c0 (vf 0x138 0x1305560: `+0x20c` = max(event 0x12e34fa1's time, 0) when negative or the phase
changed since `+0x155`; [cache+0xd8] +0x888 = 3 (4 if vf 0x130 were false); [cache+0x128] +0xc9a6 = reversing
(`+0x228` > 0) or phase 2 / 3), then the Update message 0x1307c20 when the last message is older than global
0x99e8170 (0.1 s), `+0x1e8` changed since the last Update (`+0x1ec`) or `+0x154`. 0x1307c20: Yaw 3cb31d7d and
Pitch 3ecc7218 (vf30's look offsets plus the actor's heading and pitch from its row 2, wrapped to +-pi),
SpeedIndex, c9a08f92 (only when changed or `+0x154`), Direction; vf31 (+0xf8) adds nothing for Run. Run's exits
send it too.

CheckTransitions vf28 0x1304730, in order: transition manager vf 0x330; with `+0x240`, 0x1135fd0 (clock past tm
+0xa80) and TransitionWallRun(8); while `+0x28c` is 0: Strafe (+0x6e8, not when sprinting) and StrafeStand
(+0x6f0, alerted = [cache+0x128] +0x68); then, unless `+0x290` > 0: AimModePreFire (+0x2a0) with the idle anim
(`+0x210`, else 0x372c3dd7 in combat stance [cache+0x2a8] +0x50 == 2, else 0xc4a88e8a) and 0x113b4e0 (needs the
start / stop past `+0x204`); +0x88 in the first 0.25 s (not with `+0x34c` bit 2); TransitionIdle (+0x68) once
the start's fade `+0x174` is past 0.04, facing `+0x164` when it is within 60 deg of mover +0x680 (not at walk)
or `+0x338` with `+0x34f` bit 1, flag `+0x34f` bit 3, blend `+0x220`. 0x113b4e0 and Idle send the Update.

Processor vf20 0x12ffdb0: the lean. Turn rate from the angle between the actor forward and the facing (signed
by the up axis, times 57.3), sprung into `+0x130` with the Steering config (walk 0x107c820 / sprint 0x107ccc0 /
SpeedIndex 0x17 0x107cfe0: +0x30..+0x3c spring constants for turning in and out, +0x40 / +0x44 lean range), the
lean amount `+0x14c` springs toward 1 or 0 after `+0x154` 0.07 s below 0.2.

## vf22 0x13030c0: Motion

- Mover +0x45c == 1 with `+0x34d` bit 3: zero (`+0x348` counts the time at 1).
- Start / stop phases (`+0x144` 2 or 3) with `+0x34c` bit 3: in the stop with `+0x150` bit 0, the mover velocity x dt.
  Before graph time `+0x1fc`: the root position moved by L since the last copy of the graph's root record (graph
  +0x5b0, 0x78 bytes, kept at `+0x2ac`); L along the stop direction `+0x1c4` when stopping (phase 3, `+0x34d` bit 1
  or `+0x21a`) and the root moved forward (z > 0), else phase 3 returns L along the start direction `+0x1dc` and
  phase 2 moves along `+0x1dc` at the computed speed. Before `+0x200` the direction is `+0x1dc`.
- Speed config by SpeedIndex (0x107cfb0 walk, 0x107ccb0 sprint, 0x107c810 run): `+0x1a0` = lerp(+0x20, +0x24,
  LinearStep(time in state, +0x28, +0x2c)), 300 x max(ramp, 0.05) when `+0x26c` > 0.0001; speed = Approach(max(+0x30,
  current speed), target, that, +0x34, dt), the target itself when `+0x34c` bit 0. Motion = speed x dt along the
  stick direction; `+0x324` 1 / 2 (unless `+0x150` bit 2 and not sprinting) slerp the stick direction toward the actor
  forward by LinearStep(`+0x328`, 0, 0.001) (x steering +0x2c for 2). Phase 9 adds graph +0x54c x the actor's side axis.

## Ported so far

- TransitionGroundJump 0x110f620 and Run vf45 0x1305920 (RunJumpRequest), SprintMomentum: `port/state/ground_jump.cpp`.
- MoverStandard (Move 0x35145b0, ground probe, placement, orientation, body): `port/mover/` (perch-issue).
- Run speed 0x1307780 (RunSpeed), facing vf23 0x1303ab0 (RunFacing), Motion vf22 0x13030c0 (RunMotion), phase A
  0x1308910 (RunFrame: lift feet, start ramp, planar mover speed, goto steering, obstacle push, the Action message,
  sprint momentum, timers, sprint FX), stick step 0x1309840 (RunStick: smoothed / raw stick, reversal hold +0x228,
  back-stick hold +0x278, walk-band lift, input mode, sprint latch +0x241 with cooldown +0x244 and hold +0x248):
  avoid-point steering 0x1306c60 (RunAvoid: [cache+0x2c0] points, push +0x32c, slow-down, twist +0x27c), wall slide
  0x1306610 (RunWall: wall normal +0x260 from the mover contact or component 0xc22b880, timer +0x26c, powf blend),
  speed table vf 0x98 0x1302e50 (RunInput, via vf20 0x1302df0: table from the actor override 0x1452450, the
  mover manager 0x10bac20 or 0x107ca30 by speed index; run / sprint maxima blended by +0x258, which follows how
  straight the actor faces mover +0x680 at rate +0x25c; tracker +0x32c sprint bonus; cut 0x10a7a00), and in RunFrame
  vf148 0x13057d0 (+0x190 = speed index of graph tag 0x6341694), vf198 0x13063d0 (+0x34f bit 2 when transition
  manager +0x800 has bits 0-3, sprinting, and not 0x109c240([cache+0x2c8], 1)), vf24 0x1304050 (motion += drift
  0xf1d0f0(handle +0x140, 6) x 0.15 dt when its squared length > 0.0001), vf140 0x13055c0 + tail 0x1307f40
  (RunPhaseEvents: in phases 2-6, once per phase (reset by +0x219), +0x1f8 next 0x3bff28c9 event, +0x1fc 0x3889fb34,
  +0x200 0x54638a5f, +0x208 0xdaec0b0d, +0x21c 0xdaa19778; +0x204 / +0x210 / +0x34f bit 3 from the clip's
  AllowIdleTransitionEvent 0x372bbe14, track first, else max(+0x200, 0.2)):
  `port/state/run.cpp`, exe oracles state_run_{speed,facing,motion,frame,stick,avoid,wall,input,phase_events}_oracle.
  RunFrame calls RunPhaseStep for vf110 (state_run_frame_oracle runs the exe's vf110 with vf160/170/190).
  RunFrameEnv still stands for the unported obstacle push 0xf31e30.
- The phase machine vf110's pieces (state_run_phase_oracle): SetPhase 0x3676910 (phase timer +0x144), RunStopEnded
  vf190, gait switches 0x1308390 / vf160, stop clip 0x1308250, turn-around start 0x13084c0 (clip +0x2a4, direction
  9 / 10 / 11 from the reversal +0x230 in the actor frame, +0x34c bit 6 blocks) and start vf170 0x1305c20 (direction
  5 / 4 / 8 / 10 / 11 at 45 / 135 deg; clip +0x2a0, or +0x2a4 with +0x34d bit 1, gets graph vars 0xe2e03384 =
  enum[gait], 0xbcb74ebf = 0x1301da0(direction), 0x4548da6 = enum[direction]; not ready or not a turn with +0x34d
  bit 0: phase 4 (sprint and +0x243) or 1; +0x34d bit 2 skips the pick and takes the graph's current clip id).
- vf110 0x1304ca0 itself (RunPhaseStep, same oracle): 0 idle -> start (+0x34c bit 2) or 1 / 7; 1 run: turn-around
  when +0x228 > 0.1, stop clip with sprint and +0x243, gait switches, CrowdMode 0xb2488a4 1 / 2 -> clip
  crc32('Crowd_Strafe') 0x74dfc17b phase 8 / crc32('StepAround_Rht') 0x61938555 phase 9 after 3 s (seed 0xedb88320,
  no final xor, 0x307b620); 2 start: turn-around past +0x200, ends by vf190 with the gait switch against +0x198;
  3 turn-around: ends on the graph's 0.05 s end, +0x218 hold, +0x20c with HasCombat, or the +0x1f8 event, and
  re-turns past max(+0x200, +0x1fc); 4 / 5 / 6 / 7 stops and switches end into 1 / 7 by graph time against +0x1f8
  while graph +0xa0 bit 0 runs; 8 / 9 hold +0x1f4 for 3 / 2 s. Ending a clip zeroes the mover's +0x69c.
- CheckTransitions vf28 0x1304730 (RunCheckTransitions) and the Update message 0x1307c20 (RunSendUpdate):
  state_run_transition_oracle. The transition manager's requests stay env (RunTransitionEnv).
- Phase B 0x130a1d0 (RunPhaseB) with vf 0x108, vf 0x118 / 0x130 / 0x138 and the look offsets vf 0xf0 0x1304ae0
  (refresh while the clock is before `+0x350`, +0x1b4 bit 7 = not sprinting): same oracle.
- Run processor 0xb248790 (vtable 0x544a238, 0x188 bytes, RunProc) message handler vf15 0x12ff8e0 (RunProcMessage)
  with the facing rates vf22 0x13002b0, look variables vf28 0x1301570, foot effect vf24 0x1300e70, sprint sounds
  0x685bab4e / 0xe5c69711 and the idle anim vf21 0x1300280: state_run_proc_oracle (the exe's vf15 with its real
  vf23 and everything below it; one env, RunProcEnv : RunProcGraphEnv). The Action fills the processor,
  moves the mover (MoverStandard_Move, turn = snap) and, unless beda8e97 / 5263ab89 say otherwise, runs vf23.
- Processor vf23 0x1300360 (RunProcGraphVars): graph 0x6341694 from +0x168, 0xe2e03384 to the Action's gait at most
  every 0.15 s (layer phase kept when the clip did not change), speed +0x138 = Action 5becae87 or the mover's last
  move (actor delta - contact - platform, over the move time; 3D when 0x557e5c21 = 0x4655a8c0, else along the
  surface), lean 0xf8d44865 only for clip 0 / 0xafd5ec47, direction 0xbcb74ebf (4 -> 2, 5..7 -> 0, 8 -> 3,
  9..11 -> 1), the clip variant +0x170 by weight (Xorshift128 >> 8 x 2^-24; repeat only when the entry allows),
  the clip request (vf31) with pins on it and the linked graph, rate clamp(speed / max(root speed, 0.1) x actor
  scale, +0x144, 1.5) through vf25, Move_Twist 0xfe11281c / Twist 0x31b78a49 for clip 0 and gait 0x588b006a:
  state_run_proc_oracle (vf23 on its own and inside vf15) 1M/0, 91/91 non-equivalent mutants.
- Lean vf20 0x12ffdb0 and stop rate vf25 0x1300fb0, called by vf23 (same oracle, the exe's own vf20 / vf25 inside
  vf23; 37/37 and 12/12 mutants). Lean: on a ride (actor component 0xc2356e0) +0x148 eases to bank x -2/pi while the
  ride moves along its direction (> 0.8), at 2 dt unless already on the bank's side. Else +0x130 springs (steer config
  +0x30 / +0x38 by shrinking / growing, max 2040) to the facing's signed XZ angle off the actor's forward (sign from
  the cross product along the actor's up), mapped by +0x40..+0x44 to +-[0.0001, 0.9999]; the lean weight +0x14c
  springs to 1 (-4.25, -40) while |lean| > 0.2, +0x181 or 0.07 s after, else to 0 (-1.25, -60). Stop rate: while
  the stop anim +0x108 plays (not looping), rate = layer time left / (stop target distance / speed).
- Slope vf26 0x1301140 with vf27 0x1301250, turn vf29 0x1301740 and pins vf30 0x13019f0, called by vf23 (same oracle,
  the exe's own). Slope: graph 0xe656b7c = the last move's slope in degrees (atan2 of the move projected on the
  contact normal +0x370 when 0x557e5c21 = 0x4655a8c0 and +0x45f, else the signed angle to the move without its
  +0x2ec part; 0 under 0.01 per axis), after the first frame (+0x17b, set once time in state > 0) moved there at
  shared config +0xd90 per second. Turn: graph 0x2960a194 = the Action motion's yaw in the actor frame; once the clip
  is requested (+0x179) it decays there at -3 (0x3113170, AngleExpDecay), or on a graph event more than 135 degrees
  off it snaps and pins; Twist = 0.5. Pins: 0x28db0d0 on bcb74ebf / 2960a194 / cb342342 / 89d4facb / bff41680 and
  0x28daca0 on 6341694 / e2e03384 / 6db5aa73 / 5398d53b, on the layer instance and its linked-graph twin. vf31 is
  Lookup(AnimGraph_Request 0x28c7080(graph, clip, 0, blend, 0)), vf32 shared config +0xd98. 57/57 non-equivalent
  mutants.
- Init vf10 0x12ff520, OnEnter vf11 0x12ff7a0, OnExit vf13 0x12ff6f0 and the anim event handler 0x1301e60
  (RunProcInit / RunProcEnter / RunProcExit / RunProcEvent, same oracle). Init: base 0x119deb0, flags 0x41, the [n]
  values of RunProc (speed = 0x107ca30 table +0x34, look maxima from globals 0x99c191c / 0x99c1918), ability unlock
  (HeroAbilityLock vf+0x58(1, 3)), camera hint 0x50f95785, state tag -1, subscription of 0x1301e60 (restarts the graph
  layer at event +0x138). OnEnter: data +0x45 -> +0x168, +0x2f -> idle anim, +0x46 bit 7 keeps the clip (requested);
  vf22, weapon modes 3 / 2, hero graph 0xfbb0a0(0x28320e0e), vf23 forced unless requested, vf24. OnExit: foot effect
  params off and stopped, Move_Twist released (0x28cae60), graph 0x5357f7e0 = 0xe933da1c, sprint end sound.
- Driver activation vf10 0x13022e0, OnEnter vf11 0x13027c0 and OnExit vf13 0x1302bf0 (RunActivate / RunEnter /
  RunExit, RunLifeEnv), refresh vf25 0x1304100 (RunRefresh: RunInput, RunStick, RunSpeed, RunPhaseStep at dt 0) and
  the processor copy vf26 0x1304160 (RunSyncProc: clip, direction, gait, sprint, motion through a local Action;
  its AnimRateScale is not read back): state_run_frame_oracle, 139/139 mutants. Activation resets the driver to its
  [n] values (gait -1, walk time 9, straight blend 0.35, twist 0.5, start / turn clips 0xccf0abb4 / 0x6c5e4010, the
  phase clock on the actor's clock, phase 0), takes the momentum a Run left for the next Run (globals 0xb248891 /
  0xb248898: RunRestart), sets [cache+0xd8] +0x870, clears graph +0x48 bit 1, sets mover +0x77c 0x100000 when
  HeroMoverManager +0xf3d, `+0x34c` bit 1 = [cache+0xa8] +0x78 > 0.1, and subscribes 0x1307b90. OnEnter reads the
  same data block as the processor (RunEnterData: clips +0x23 / +0x27 / +0x2b, forced gait +0x33 / +0x37 / +0x3b,
  timer +0x3f, gait index +0x45, flags +0x46 into `+0x34c` / `+0x34d` / `+0x21a`), sprints when forced to 0x19, sets
  the aim generator ([cache+0x118] +0x194 = 20, +0x1b4 bit 7 = not sprinting), then vf25, vf26 and three
  subscriptions. OnExit undoes those, sets graph +0x48 bit 1, and on a sprint exit hands HTT the jump blends (to
  HeroStateJumpLocal) or ends the sprint tracker (0xf33050), saving the momentum when the next state IsA RunLocal.
- Ground exits vf 0xd8 0x1304320 (RunGroundTransitions, Run and 3 other classes) and vf12 0x1302b90 (RunTransitions:
  with 0x115e000([cache+0xd8]), vf 0xd8 then CheckTransitions): state_run_transition_oracle. Order: 0x113b030,
  Death, Swim, Drag, TransitionFall (horizontal mover velocity, force when `+0x348` > 0.2, request +0x98 bit 3 =
  sprint), Captured +0x3b0 (idle allowed per 0x1307bd0, 0x372c3dd7 in combat stance else 0xc4a88e8a, `+0x220`);
  while `+0x28c` is 0: Run, ProximityPickup, 0x113b8b0, PlaceCarryable, PerchEnter, +0x1c0, Parry, +0x1f8; BotStruggle;
  while 0: +0x170(0.2), +0x688 once the graph is past the stop end `+0x20c` (vf37 0x13054f0), WebYank, WebZip (2 at
  walk else 0x102), WebLineFire, the Run jump vf45, Roll(0.2); +0x98; while 0: +0x720, BeamMove, the ground wall
  engage +0x640; YankCollectible.
- HeroStateIdle processor 0xb2503d0 (vtable 0x5442e18, IdleProc) vf10..vf31, turn, clip pick, tick and the clip
  event: `port/state/idle.cpp`, state_idle_oracle 100,000 cases (13.3M checks), 0 mismatches. vf23 is
  SetGraphFloat(0xb26c1350, vf24(dir)) (Ghidra inlines 0x28cebc0); OnEnter calls vf32 (+0x100, empty). Its data
  (IdleData, 0x3e bytes) is the base of JumpLandIdle's.
- HeroStateIdleLocal driver 0xb2507c0 (vtable 0x5443050, IdleDriver): init vf10, OnEnter vf11, vf12, OnExit vf13,
  Motion vf19 (graph root x actor scale along the facing, capped at speed x dt, crouch 0.1), transitions vf20, run
  exit vf21 (TM +0x70 run 2 - hold once the clip allows, +0x88 run facing, 0x113b4e0, then vf22), stance vf22 (TM
  +0x68 idle to the stance clip), vf23 strafe stand (+0x6f0), phase A 0x1364850 and phase B 0x13649f0 (look message
  eased in over +0x16c, Update every 0.1 s): `port/state/idle_driver.cpp`, state_idle_driver_oracle 100,000 cases
  (7.7M checks), 0 mismatches; 16/17 mutants at 20,000 cases (the Norm operand order needs an inf and a NaN
  component: math_oracle idiom_NormVK_MaxZYX). vf19's facing is NormVK_MaxZYX (v*k). vf20's TM
  slots in order, with their arguments: 0x113b030; +0xb0(&{0,0,0}, 0, 0); +0x3b0(0, -1, 1.0); +0x490(1, 0, 0, 1, 0,
  0); +0x728; 0x113b8b0(0); +0x78; +0x1c0; +0xf8(0); +0x1f8; +0x688(0, 0, 0); +0x98; +0x270; +0x3e0(2, 0, 0); +0x6b0;
  +0x740; +0x170(0.2); +0x260(0, 1); +0x4b0; +0x2a8(3, 0x22, 0, 0, 0.2); +0xc8(0.2, 0, 0); +0x720; +0x2a0(0x1622dd14);
  +0x298(0x1622dd14, 0); +0x250; +0x6b8(0); +0x640; then vf23.
- Idle vf21 reads TimeInPhase separately in allow-idle 0x1361c60, clip-ended 0x1361c20 (unused result),
  and exit-ready 0x1361ca0. The port preserves all three reads; the oracle logs and varies their answers
  (shared 3b7b6ba2, 100k cases, 7.7M checks / 0 mismatches). `state_idle_driver` replays vf12/vf20..vf23;
  shared 4d12b338: repaired Peter ground 79,679 / 0 and dodge 13,720 / 0. Ground's 500 missing derived
  boundaries and the old 03:54 set's missing helpers/hold/stance dumps still fail, so no whole-set verification.
  Dispatch follows the recorded vtable, and virtual callees' driver writes are replayed before comparison.

## Hosting map

Where a hosted Run (driver + processor in zip-port's ground driver) gets each env answer:

- Recording snapshot (a run tuning file from a ground_move.spec recording): the driver and processor images at
  their first OnEnter, speed configs 0x107c810 / 0x107cfb0 / 0x107ccb0 and steering configs 0x107c820 /
  0x107cfe0 / 0x107ccc0, the speed table 0x107ca30, the sprint momentum (HeroTraversalConfig +0x1cc0), stick min
  0x99c1820, walk band and avoid tuning 0x99e8174.., avoid slow 0x99fd418, update interval 0x99e8170, the gait enum
  table [[0x9e9ba70]+0x20], the variant container (processor vf32 0x1301c40) and its variants 0x1eff7d0, the slope
  rate (shared config +0xd90), FootFxKeep 0xb1f1a20.
- Host graph (SwingAnim::heroGraph()): GraphTime / LayerTime (LayerTime(0)), NearEnd(0.05), LayerDuration,
  LayerPhase, the clip and event queries (FirstEvent / EventsOf on Current(0)), Request (vf31), SetVar /
  SetVarInt / SetTag, PinTag, SetRate, Restart, Remove (ReleaseClass), GaitIndex (enum index of var 0x6341694),
  RequestFacing 0x28c8f30 (graph_facing.h).
- Host mover (HostMover, MoverStandard image): MoverVelocity (vf+0x80), MoverFacing (+0x680), +0x69c clear,
  MoverMove 0x35145b0, +0x77c flags.
- Host input (HostTmInput / TmInputHost): StickDir is vf 0x120 0x1305460 = StickWorldDirection 0x144e060(actor,
  null, realign 1, window t, dead zone (+0x1aa ? 0 : global 0x99c1824 0.12), up null, kMoveX 0x4453c00, kMoveY
  0x73420c96, +0x1aa, !+0x1aa, 0); StickMagnitude 0x1136cb0, RunButton 0x1138aa0, vf 0x150 0x1305810 = (+0x23c is
  1 or 5) && !0x11385e0(tm, 1); InputMode 0x10bac40.
- Host TM requests: Fall, Jump (vf45, already hosted by Traversal::ground), Idle (zip-port's Idle), the wall
  engage +0x640 (groundWallCheck); the other TM slots decline.
- Constant on the host (no such object in LS / the host): avoid list (none), goto driver (inactive), the obstacle
  push (false in free roam), combat stance / alert / weapon (off), crowd mode 0, ride component (none), linked graph
  (none), Mary Jane (false), stick modifier 0xf31670 (unchanged), half-stick zone (false).

## Hosted

`gta/plugin/src/msm2host/run.{h,cpp}` (HostRun) runs the driver and the processor by the map above, with
`data/gta/tuning/run.tsrn` from `gta/plugin/tools/run_tuning.py`; `tests/host/run_host` drives it on a flat floor.
Each RunHost exit is a TM request whose TM function checks its own conditions; the host owning HostRun applies them:
- TransitionFall 0x1103dc0 unforced falls only when -0.07 > MoverStandard +0x6dc (time on the ground).
- TM vf17 0x1103a90(1, 0) (PathBlockedStop) stops only when TM +0x7c0 bit 4 is clear and the stick is released
  (0.02 > TM +0x7d4), then the tracker path probe 0xf31740 and TM +0x7d3 bit 0 can still refuse.
- The perch, beam, zip, wall, free-run, roll and jump requests decline wherever their own hunters find nothing.
AllowIdleTransitionEvent fields: DriverName 0x7a8704f5 (+0x144), 0xb095e675 (+0x148, 1 after reset 0x20f3ba0).

## Next

ground_move.spec has the Run driver's and processor's engine callees (rn_*); state_run replays them once a
recording has them (the combined dev take after the 10-03 set), and the same take gives run.tsrn and the rn_* return
counts for the host answers still marked STAND-IN (RunSpeedCut; WalkStickFull's mover manager modes). Then HostRun inside
zip-port's HostGround (Idle).
