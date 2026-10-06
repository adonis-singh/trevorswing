# claude-roll

Workstream: port MSM2's ground dodge roll HeroStateRoll (static RE and exe oracles; hosted by claude-dodges).
Worktree data/worktrees/claude-roll, scratch data/scratch/claude-roll.

## 2026-10-06 HeroStateRoll ported

- port/include/msm2/state_roll.h, port/state/roll.cpp:
  - processor HeroStateRoll (ClassInfo 0xb248220, vtable 0x5458238, 0x510 bytes): vf10 0x12fa420, OnEnter 0x12fa4d0,
    OnExit 0x12fad30, vf15 0x12fac50, recovery batch 0x12fafc0, motion 0x12fbdc0 (batch 0x12fb0f0), hit reaction
    0x12fb420, WebFX handler 0x12fb9f0 (RollProcFxEvent).
  - driver HeroStateRollLocal (ClassInfo 0xb248520, vtable 0x5458570, 0x1e0 bytes): OnEnter 0x12fcac0,
    CheckTransitions 0x12fcf70, OnExit 0x12fd3e0, motion 0x12fe000 (batch 0x12fd5a0) with the clip config 0x12fdb30
    and the window 0x12fd8f0, action batch 0x12fd610, update message 0x12fde60.
  - HeroDodgeManager roll type 0x10865b0 (RollType), roll kind 0x12fb600 (RollKind), HeroDodgeGround offsets 0x1086f00
    (DodgeGroundOffset), the request RollRequest (0x12fb200 on 0x119e0f0, 0x30 bytes).
- TM vf25 TransitionRoll 0x11048d0: the tail from 0x1104c85 (roll type, entry, hint / facing / target / stick
  direction, 0x1085810, the request, [tm+0x50] vf+0x50(0xb248220), the dodge button consumed) replaces the old Roll()
  boundary. TransitionRoll now takes TransitionRollWorld {frameTime, stickMin, typeId}.
- transition_window: 0x1456a40 TransitionWindowDefensive, 0x1456ab0 TransitionWindowOffensive.
- FaceTarget 0x12fb650 takes the target position as a pointer (null without a target: the forward stands in for the
  direction to it, as the roll's OnEnters call it).
- DodgeConfig: ground[8] (HeroDodgeConfig +0x138..+0x4f0; defaults HeroDodgeGround vf10 0x1f1eb00, its DodgeTimeScale
  object 0x1f223b0 not modelled) and counterAway (+0x58 / +0x5c / +0x60; defaults 3, 1, 60). The installed config:
  DodgeGround TranslationDistance 4, TravelTime 0.9, DefaultBreakoutTime 0.25, ParryBreakoutTime -0.167, anim
  0xec2a937d; CounterDodgeAway 4 / 1.5 / 60.
- Host (msm2host/dodge.cpp): the new TransitionRoll env; the request stays a STAND-IN (declines) until it is hosted.

## Oracles (0 mismatches)

- state_roll_oracle: 200k cases x 16 functions, 19.4M checks (call logs, results, processor / driver bytes, the mover,
  mover manager, camera and interpolator bytes).
- state_transition_roll_oracle: 500k TransitionRoll cases, 1.5M checks (60.9k roll requests); 1M RollType cases
  against 0x10865b0, 2M checks.
- state_dodge_config_oracle: HeroDodgeGround defaults, 0x1086f00 selector and the counter-away defaults added
  (5.8M checks). state_direction_oracle: FaceTarget without a target added (13M checks).
  state_transition_window_oracle: 0x1456a40 / 0x1456ab0 against the setters added (2.4M checks).
- Mutations (24, data/scratch/claude-roll/mutate.py): all caught after the roll oracle got threshold-equality cases
  and the window oracle the setters; one equivalent mutant (OnEnter's +0x1dc mask, bits the entry rewrites) was
  removed from the port.
- The 21 state_* dodge / roll / window / direction / transition tests pass (ctest).

## Not covered

- TransitionRoll's type 0x16 direction with a target (across the line to it, on the facing's side) is ported but no
  oracle reaches it: RollType returns 0x16 only without a target.
- The hit reaction 0x12fb420 is ported with env calls (CounterOwner, CounterHit, Staggered, Melee, MeleeHit,
  MeleeReact); the host has no targets.
