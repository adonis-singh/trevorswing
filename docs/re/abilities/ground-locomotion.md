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
7. vf34 0x1304ca0 (crowd step-around: 'Crowd_Strafe', 'StepAround_Rht').
8. vf23 0x1303ab0 (+0xb8): the facing. vf22 0x13030c0 (+0xb0): the Motion vector, see below.
9. A goto driver (HeroInputDriverGoto, [cache+0x2c8]) can bend facing and Motion inside its angle window.
10. vf51, 0x1306c60, 0x1306610, vf24 (+0xc0, 0.15, 6.0): final Motion / facing adjustments.
11. 0x0f31e30 (traversal tracker, 0.7): pushes Motion around obstacles.
12. Action message: Motion cb86ef8f (vec3), Facing b37847ee (vec3), 71e819a6 (`+0x170`, stick magnitude), c9a08f92
    (`+0x1e8`), AnimRateScale c6d5613e (`+0x1f4`), Direction bcb74ebf (`+0x19c`), SpeedIndex 8011f4c8 (`+0x188`),
    SnapFacing 7a248ff0 (`+0x150` bit 3), 5263ab89 (`+0x150` bit 4), Sprinting f877c628 (`+0x241`), 955047ae
    (`+0x34f` bit 2), Twist 31b78a49 (`+0x27c`), cb342342 (sprinting in phase 3, or `+0x17c`).
13. Sprint momentum `+0x24c` (SprintMomentum, ported in `port/state/ground_jump.cpp`), timers `+0x28c` / `+0x290`.

Processor vf15 0x12ff8e0 (the Action handler) copies Motion to `+0x114`, Facing (default mover +0x680, the actor
forward), 5becae87 to `+0x13c` (default -101), stick magnitude, then calls vf22 (+0xb0) and
`MoverStandard_Move(mover, Motion, Facing, SnapFacing, 1)`. So Run's position comes from Motion, not from root
motion, except in the phases where vf22 takes the graph's root motion.

Phase B, `HeroStateRunLocal` update 0x1307c20: Update message with Yaw 3cb31d7d and Pitch 3ecc7218 (head aim:
vf30 angles plus the actor's own, wrapped to +-pi), SpeedIndex, c9a08f92 (only when changed or `+0x154`),
Direction; vf31 (+0xf8) adds to it.

Processor vf20 0x12ffdb0: the lean. Turn rate from the angle between the actor forward and the facing (signed
by the up axis, times 57.3), sprung into `+0x130` with the Steering config (walk 0x107c820 / sprint 0x107ccc0 /
SpeedIndex 0x17 0x107cfe0: +0x30..+0x3c spring constants for turning in and out, +0x40 / +0x44 lean range), the
lean amount `+0x14c` springs toward 1 or 0 after `+0x154` 0.07 s below 0.2.

## vf22 0x13030c0: Motion

- Moving platform (mover +0x45c == 1) with `+0x34d` bit 3: zero.
- Start / stop phases (`+0x144` 2 or 3) with `+0x34c` bit 3: the graph's root motion block (graph +0x5b0..+0x624,
  copied to `+0x2ac..+0x320`); its translation since the last frame along `+0x1dc` (the start direction), or along
  `+0x1c4` in the stop phase; phase 3 returns it as is.
- Otherwise: speed config by SpeedIndex (0x107cfb0 walk, 0x107ccb0 sprint, 0x107c810 run): `+0x1a0` = lerp(+0x20,
  +0x24, LinearStep(time in state, +0x28, +0x2c)); the speed moves toward the target (0x1307780's) by 0x3113e30 with
  acceleration `+0x1a0` (300 x ramp when `+0x26c` > 0), the config's +0x34 and dt; Motion = speed x dt along the
  facing, or for `+0x324` 1 / 2 slerped from the facing to the actor forward over 0.001 s; phase 9 adds the
  platform's velocity (graph +0x54c) along the actor axes.

## Ported so far

- TransitionGroundJump 0x110f620 and Run vf45 0x1305920 (RunJumpRequest), SprintMomentum: `port/state/ground_jump.cpp`.
- MoverStandard (Move 0x35145b0, ground probe, placement, orientation, body): `port/mover/` (perch-issue).

## Next

Hooks for the test set (ground_move.spec): Run phase A 0x1308910 and B 0x1307c20, Idle phase B 0x13649f0, both
drivers' OnEnter / OnExit / CheckTransitions, the processors' message handlers, with the driver, processor and
mover dumps. Then the port in this order: 0x1307780 speed, vf23 facing, vf22 Motion, the Action handler and lean,
phase B, Idle; each with an exe oracle and a difftest on the test set.
