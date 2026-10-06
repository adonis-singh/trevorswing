# The air melee's transitions and the TM melee transitions

Owner: claude-wam-melee (for claude-wam). Ports: `port/state/melee_transition.cpp` (`msm2/melee_transition.h`),
`port/state/melee_air_check.cpp` (`msm2/state_melee_air_check.h`). The motion and OnEnter of HeroStateMeleeAirLocal are
in `port/state/melee_air.cpp` (`msm2/state_melee_air.h`, claude-airmelee); the swing kick in
[abilities/swing-kick.md](abilities/swing-kick.md).

## HTM +0x168 0x1108c30: the move's state request

Called with the WAM attack buffer (0x90 bytes, `WamAttack`: +0x00 move handle, +0x04 start, +0x08, +0x0c target
handle, +0x14 target count, +0x80) by TM +0x170 0x1108b50, the anim transition windows' combat query and the Jump
family's motion.

1. q null: false. move = 0xfbe2c0(&q). Unless the move's +0x1b8 bit 1: TM +0x7c8 bit 2 (move +0xd0 bit 15) or TM
   +0x7c0 bit 3 declines.
2. TM +0xb60 = frame (0xc10e708). 0xf1f570([cache+0x2d8]) non-null, or no move: false. Move +0xd0 bit 10 with TM
   +0x7c4 bit 22 (unless +0x1b8 bit 1): false.
3. The direction: the move's +0x14 unless all three are zero (unordered counts as zero); then the stick TM +0x760 when
   TM +0x7d4 > 0.01, else the facing TM +0x700, written back to the move.
4. [cache+0x1f0] +0x128 = q +0x08. With q +0x14 >= 1 and the target actor (0x28a8970(&q+0x0c)): its WAMTarget
   (0xb2173d0) component: flag 0xfdde50 (+0x108 | +0x10c bit 26), sub-location 0xfddcd0(component, hero, move) +0x1c.
5. Dispatch on [[move+0x90]+0x258] vf+0x8 (crc32_name of the WAMHeroStateType_ class):

| HeroStateType | hash | result |
|---|---|---|
| ThrowHeldBot | 0x5b03475f | [cache+0x1c0] and its held bot 0x10c8cf0, else false; HeroStateThrowHeldBot (0x127f9f0: +0x24 move, +0x28 EntityHandle_FromEntity(bot), +0x30 TM +0x784..+0x78f, +0x3c 0xed30b40a, +0x40 bits 0/1 clear) |
| GroundPound | 0x20de86cc | HeroStateJumpGroundPound (0x123bd30: +0x23 3, +0x27 dir, +0x33 move, +0x37 stance); TM +0x7c4 bit 5 or 21 declines after the stance call |
| SyncedToPerch | 0x30ae4bd3 | HeroStateMeleeSyncedToPerch (MeleeData) |
| Synced, IronWhiplashIntroToGround and every other hash | 0x4e24ef8e | HeroStateMeleeSynced (0x1253fc0, MeleeData) |
| VaultIntro | 0x50c2b097 | TM +0x180 0x11097e0 (HeroStateMeleeVaultIntro) |
| SymbioteStrike | 0xace3ec00 | TM +0x1a8 0x110a310 (HeroStateSymbioteStrike) |
| WebLineFire | 0x741c8ae2 | TM +0x190 0x1109e20 (HeroStateWebLineFire) |
| Jump | 0x88c7c67c | TM +0x1b0 0x110a520 (HeroStateJumpMelee) |
| TweakSync | 0x9643ec51 | HeroStateMeleeTweakSync (0x1257b30, MeleeData): the swing kick |
| Air | 0xa8b625e1 | HeroStateMeleeAir (below) |
| IronWhiplash | 0xa916196f | HeroStateMeleeIronWhiplash (0x124e630, MeleeData) |
| IntoCollision | 0xad6cf965 | q +0x18 == 0: false; HeroStateMeleeIntoCollision (0x124d2f0: MeleeData, +0x3f q +0x18..+0x23, +0x4b q +0x64..+0x7f) |
| WebStrikeIntro | 0xc6aa87cb | TM +0x198 0x110a0c0 (HeroStateWebRushToMelee) |
| GroundPoundLand | 0xd4805b2f | HeroStateJumpGroundPoundLand (0x123d010: +0x24 3, +0x28 move, +0x2c 1) |
| Pivot | 0xe3e56aff | TM +0x188 0x1109a20 (HeroStateMeleeParkourPivot) |
| Unsynced | 0xe4a09a8e | HeroStateMeleeUnsynced (0x125d9a0, MeleeData) |

MeleeData (0x1248d40, 0x3f bytes): +0x23 dir, +0x2f move, +0x33 q +0x80, +0x37 sub-location, +0x3b stance
(0xfb9650([cache+0x1f0]), called last). The subclasses only change the type id.

The Air branch: the HeroStateType's vf+0x40(0xa8b625e1) object (MSM2 reads it without a null test). A target actor with
HeroInterestData (0xb1f1c10) +0x4c bit 0 (0xf19de0(actor, 1)) on the ground (mover +0x6dc >= 0): false. MeleeAirData
(0x1243f30 on JumpData_Ctor): +0x9c move, +0xa0 q +0x80, +0xa4 sub-location, +0xa8 dir, +0xb4 0xfb55c0(actor) (0
without), +0xb6 the WAMTarget flag without [move+0x90] +0x1f2, +0xb7 stance; JumpData_SetDirection(dir, up); the
velocity from the mover; without a target clamped to MaxInitialSpeedWithNoTarget and, with KeepMomentumWithNoTarget,
split into the speed along the direction (LinearStep(dot, 0, 0.96)) and the rest, the fall speed capped by 0x107ddc0's
+0x788; type 0x39, flags bit 0; RateScaleToMatchIncomingSpeed clears +0x40 and sets +0xb5.

## HTM +0x170 0x1108b50 and +0x148 0x11083e0

+0x170: TM +0x7c0 bit 3: false. TM +0xb60 = +0xb74 = frame; the busy object: false; 0xfc5590(&q); [cache+0x208] and
0xfc7740(picker, &q, 0, 0, 0, 0, 0), 0xfbe2c0(&q) non-null, then +0x168(&q).

+0x148(target, &w, time, impact, &out): lock = 0xfc8c30([cache+0x208]) (picker +0x2f8 when its target is set), t =
0x28cc750([cache+0x50], 0); *out = 0. With lock, t <= lock +0x8 and a target: *out = 1; from w.start[0] (with impact
and time >= 0: min(time + 0.1, w +0x28)) and outside [w +0x20, w +0x24): TM +0x140(target, 1, 0); *out = 0 when that
declines.

## HeroStateMeleeAirLocal CheckTransitions 0x1244950 (driver vf12)

1. tip = TimeInPhase, ended = 0x3673dc0, paused = 0x342a180(actor), the target actor 0x28a8970(&+0x3ac), the processor
   (0x36743a0([drv+0x48], 0) IsA HeroStateMeleeAir), mask = paused ? 0 : ~0x40, flags = 0x14568e0(+0x3e0, tip, ended).
2. tip >= start[0]: +0x480 bit 1 |= jump pressed (HeroButtonCache_Pressed(0xd69724b0, 0, 0, 0) or 0x1056430(0xd69724b0,
   0, -1, 0, 0)); sticky.
3. tip >= start[1]: 0x10b85f0([cache+0x178]); tip >= end: 0x10b8180.
4. Bit 1 with exactly one target (+0x3a8 == 1): the AnimImpactEventManager's time and impact, TM +0x148; its out byte
   before start[1] clears mask bit 3.
5. q = 0x14563b0 with +0x04 = the jump type +0x354. On the ground (mover +0x6dc >= 0) with the processor's +0x4e4 bit 6:
   0x11a0420, else 0x119fb80.
6. Then: flags bit 0 and +0x304 > 0.5: TM +0x2a8(0, 4, 0, 0, 0.2). In the air window (fall flag bit 6, or +0x278 > 0
   and tip >= +0x278, or +0x480 bit 4 with +0x25c < 0): vf26 then vf28. With the fall flag: TM +0x700(0x7855324c)
   (swim), then unless 0x10b7f30 (slow motion channel 4): vf27 (JumpLocal 0x12e9f30) then vf29.

vf26 0x1245de0: the processor's +0x498 target resolved and not synced to the actor (0x36a1040): false; else mover
+0x6dc >= 0. vf28 0x1245e80: +0x278 >= 0 and tip >= +0x278: TransitionIdle(0, 0, 0, 0, -1, null, 1, 0, 0, 0, 0, 0, 0);
else JumpLocal vf28 0x12ea100 (JumpLanding: perch, then JumpLand / JumpLandIdle). vf29 0x1245d90: +0x250 = 0, +0x36b =
3256ed0(actor, JumpToFallEvent 0xa47f1d9e) >= 0, then JumpLocal vf29 0x12ea620 (TransitionFall).

So MeleeAir lands only from the window logic: the processor's stop bit sends it to the ground window (Idle / Run
requests of 0x11a0420), and in the air the landing needs the fall flag, +0x278 or KeepMomentum while falling, then
mover contact (vf26) and JumpLanding (vf28). The GTA host's height test (Ported::grounded < 0.3 m) lands it without
contact, which is why it flipped between melee_air and jump_land_idle.

## Tests

- `state_melee_transition_oracle` (tests/state/melee_transition_oracle.cpp): 0x1108c30 on random queries, moves, all 16
  HeroStateType hashes plus unknown ones, targets, TM words and movers; 0x1108b50; 0x11083e0. 300,000 / 75,000 /
  300,000 cases by default; 50,000-case run: 450,000 checks, 0 mismatches. Mutants (grounded with NaN, the lock range
  compare, MeleeData +0x33 from q +0x08, GroundPound's gate order) fail it.
- `state_melee_air_check_oracle`: 0x1244950 (500,000 cases by default; 100,000-case run 475,000 checks, 0 mismatches,
  the ground window in 27 %), vf26 / vf28 / vf29. Mutants (non-sticky press bit, the mask bit 3 compare with NaN, keep
  momentum with vy == 0, vf28's +0x278 > 0) fail it.
- `state_melee_air_check_replay` on tests/state/melee_air_sessions.txt: dev/wammelee-2 (swing_kick pad) and
  dev/wammelee-3 (claude-wam's air_combo pad, 5 taps per jump) recorded with re/specs/abilities/melee_air_check.spec
  (every callee answer of the ported functions; ClassInfo_IsA of the processor and vf26's 0x29bd7b0 are not hooked),
  and the MeleeAir requests of dev/wam-5 / dev/airmelee-sk (claude-airmelee's ma_tm168 / ma_move / ma_enter, compared
  with the OnEnter data; the gates, stance and 0x107ddc0 (20, 2, 1 in wammelee-2) taken from the entered state). 616
  checks of 0x1244950 (22 true, all in the air window), 587 vf26, 3 vf29, 264 of 0x1108c30 (40 requests: 22 MeleeAir,
  13 MeleeSynced, 5 TweakSync), 3093 of 0x1108b50, 11 old-session MeleeAir requests: 14,499 checks, 0 mismatches.
  None of the takes has a target, the ground window, vf28 or TM +0x148 (no enemies): those are covered by the oracles.
