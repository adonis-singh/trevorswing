# Ground states into swing (entry path for the GTA mode switch)

Status: located. `docs/re/swing-state-machine.md` (port-state) owns TransitionSwing and the swing exits;
this file only covers how the ground states get there. Spec: `re/specs/abilities/ground_entry.spec`.

## Finding: no ground state calls TransitionSwing

`python3 re/statedump.py slotcallers 3b8` lists every caller of HTM +0x3b8 TransitionSwing 0x1119d70:
HeroStateJumpLocal CheckTransitions 0x12e8950 (shared by Jump, Fall, AirTrick2, SwingJump, SwingIntroJump
and other Jump children), HeroStateSwingCornerLocal, HeroStateWingsuitGlideLocal, GroundDrag,
PickupCarryable, JumpGroundPound, SyncedWebYankToMe, and the generic helper 0x119fb80. Idle and Run never
call it. HeroStateSwingIntroJump (0xb2541a0) exists but nothing requests it.

So the path from the ground is always: ground state → airborne Jump/Fall state → TransitionSwing.

| From | How it leaves the ground | HTM slot |
|---|---|---|
| Idle (0xb2503d0), Run (0xb248790), Roll, JumpLand… | `kJump` release: TransitionGroundJump 0x110f620 → HeroStateJump (0xb245e90) | 85 (+0x2a8) |
| Run | power/venom jump 0x1107910 (Run vf35 0x13053c0) → HeroStateJump | 38 (+0x130) |
| Run, Idle | ground lost: TransitionFall 0x1103dc0 → HeroStateFall (0xb244ea0) | 22 (+0xb0) |
| Run | wall ahead: TransitionWallRun 0x1127070 (Run vf28 0x1304730) | 185 (+0x5c8) |

## Air states

HeroStateJump (processor 0xb245e90, vtable 0x5446ac8, size 0x498) and HeroStateFall (0xb244ea0, child of
Jump, vtable 0x5454c48). Drivers HeroStateJumpLocal (0xb247140) and HeroStateFallLocal (0xb244fa0,
vtable 0x5454e08).

| RVA | role |
|---|---|
| 0x12db620 | HeroStateJump OnEnter (4 KB): picks the jump data from the TransitionData (jump type `+0x354`) |
| 0x12f0380 | HeroStateJumpLocal_Motion (phaseA): air motion, HeroStuckFallTracker |
| 0x12f08d0 | HeroStateJumpLocal_Update (phaseB) |
| 0x12e8950 | HeroStateJumpLocal CheckTransitions (vf12), shared by all Jump children |
| 0x12d3750 | HeroStateFallLocal vf45: dive input, fall speed caps (see `dive.md`) |
| 0x12d3260 | HeroStateFallLocal CheckTransitions (46 B, defers to the shared one) |
| 0x12d3d70 | HeroStateFallLocal vf28: landing (RollLand / JumpLand / JumpLandIdle) |

Jump type values seen at `+0x354`: 0xc player dive, 0x27 (skips TransitionJump re-entry), 0x38 air trick,
0xb from the swing-fail dive, 0x12 slingshot launch, 0x17 swing-corner exit.

### Order of checks in 0x12e8950 (air → something)

Relevant part, after hit-react/dodge/combat checks (each returns on success):
TransitionJump +0xe0 (unless type 0x27) → wall crawl perch → +0x1c0 (rage) → +0xf8 parry (not in
dive/trick) → … → +0x130 power jump → … → +0x490 drag → +0x128 venom dash → +0x260 web line fire →
**+0x468 TransitionWingsuitGlide** (when driver `+0x2a8` <= a local time/speed value, not resolved) → **+0x3c8 TransitionSwingCorner** →
+0x258 → **+0x5c8 TransitionWallRun** (unless `+0x36c`, i.e. not while diving) → +0x658 (types < 4) →
+0x408 LedgeCrest/AutoLaunchSling → +0x488 Slipstream → build swing parameters → **+0x3b8
TransitionSwing** (unless `+0x36d`).

Swing parameters `p` passed to TransitionSwing: copied from the driver `+0x2b4` block (a cached swing
request) or the global default 0x14b247110; `p+0x32 = (type == 0xc)` (dive), `p+0x34 = +0x375 or default`.

## Config

- HeroTraversalConfig (`configs/herotraversalconfigsunsetoverdrive/...`): StandardFallGravity 27,
  StandardFallTerminalVelocity 55, StandardFallTerminalVelocityMax 100, StandardFallTermVelAccel 10,
  JumpConfigs +0x7c0 (HeroJumpConfigCollection: SingleJumpConfig and others), SprintJumpMomentum +0x1cc0
  (BuildSpeed 1.5, DecaySpeed 7, TurnSpeedMin 110, TurnSpeedMax 180, JumpAngleMax 20, JumpValueMax 0.85).
- Run +0x24c, the sprint momentum RunJumpRequest reads: Run's motion processor 0x1308910 updates it each frame
  (inline at 0x1309455; the same code is the function 0x130a240): zero unless sprinting (+0x241) and +0x144 != 3
  and the step's speed >= 0.01 m/s; else its length builds by BuildSpeed per second toward 1 while the turn rate
  between the old direction (the actor's forward when shorter than 0.001) and the step's stays below
  TurnSpeedMin, and decays by DecaySpeed times the turn ramp otherwise; it points along the step.
  `state::SprintMomentum` (port/state/ground_jump.cpp), state_ground_jump_oracle runs both copies.
- HeroMoverConfig (`configs/heromoverconfig_firsthero/heromoverconfig_peterparker.config` for Peter),
  UniqueHeroConfig per hero (run/sprint speeds: Peter RunSpeedMax 4.5–4.75, SprintSpeedMax 6.5–7),
  HeroFreeRunConfig (`hero_freerunconfig` / `hero_freerunconfig_basemiles`).
  All values in `data/msm2/configs/core/traversal.txt`.

## GTA mode switch

The faithful handover is to start the MSM2 side in HeroStateJump or HeroStateFall rather than Swing:

- GTA ped on the ground: the host runs Idle's and Run's jump check (TransitionGroundJump 0x110f620, types 3 and
  0/1) every frame; A starts HeroStateJump with its request, then 0x12e8950 calls TransitionSwing each frame. It
  fires once the hero is 0.5 m above the ground (TransitionSwing's own gate, see swing-state-machine.md). Other
  ground jumps in dev/ground_jump the host does not have: JumpLand 0x12e6910 (type 0x33, flags 0x8003) and
  HeroStateBeamIdle 0x120a530 (type 0x1c, flags 0x104).
- GTA ped falling (ragdoll off, in air), swing pressed: start HeroStateFall with the current velocity.

What has to be ported for that: HeroStateJump/Fall motion and CheckTransitions (with the slots for
abilities that are not ported yet left out). Everything combat-related in Idle/Run can be skipped.

## What Los Santos must provide

Ground height below the hero (TransitionSwing and the fall states read it) and the hero velocity at
the moment of the switch.

## Port size

- Minimal air core (Jump motion, update, shared CheckTransitions, Fall dive function), without the TM
  functions: `ability 12f0380 12f08d0 12d3750 12e8950 -x 1105420 1119d70 1107910` → 17 functions, 10.9 KB.
- All four states Idle/Run/Jump/Fall with everything they reach: 641 functions, 292 KB (mostly combat,
  interaction and animation code that the port does not need).
