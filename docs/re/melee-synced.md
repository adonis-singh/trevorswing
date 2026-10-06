# HeroStateMeleeSynced, the combat words and what the ground combat reads

Static work and one MSM2 take (dev/combat-1: peter_motorpool, ground combat against the hunters, combat1.spec).

## HeroStateMeleeSynced (port/state/melee_synced.cpp, msm2/state_melee_synced.h)

- ClassInfo 0xb23bfc0, 0x470 bytes, vtable 0x54499f0, on HeroStateMeleeBase (0xb23b0c0, 0x458, vtable 0x5449480). Its
  driver HeroStateMeleeSyncedLocal (0xb23c0c0, 0x1a0) is HeroStateMeleeBaseLocal with vf11 0x1254120 (base 0x1249bb0,
  then vf20 0x124a870 when the class is SyncedLocal) and vf18 0x1254160; vf25 / vf26 0x124ad70 / 0x124ad80 answer true,
  vf27 0x124ad90 false. CheckTransitions is the shared 0x1249e80 (msm2/state_melee_land.h).
- TM +0x168 0x1108c30 sends every WAM move whose HeroStateType is WAMHeroStateType_Synced, or names no hosted state, here:
  the ground combo (Combo_Ground_1/2/3, the enders), KnockUp / CarryUp launchers, BackAttack, BlockBreaker, the parry
  attacks, DodgeUnder.
- +0x44c is the clip start time: the HeroStateType's AnimStartTime (+0x30), Synced moves with move bit 21 the clip's
  HeroAnimParryImpactEvent range; 0x28ce660 jumps layer 0 to that time (it is not a rate cap).
- vf26 reads the clip ranges SyncedAnimImpactEvent 0x5c8c0ec0 (else AnimDamageEvent 0x949cd751) into +0x430,
  AnimMeleeSpeedMatchOffEvent 0x581166e2 into +0x438, JumpLandEvent 0x85074850 into +0x444, EnableJumpToAirTargetEvent
  0x6552220d into +0x456 bit 0. vf40 / vf41 take HeroDisableGravityEvent 0x022988d2 (AllowSteppingOffLedges 0x37f6fbb5,
  +0x138) / HeroEnableGravityEvent 0x8795799c; 0x32582c0 drops an event of an instance blending out (flags bit 21
  without bit 31). The graph data keeps these event types since 74d2072f9.
- vf28 (HeroStateType RateScaleToMatchIncomingSpeed, +0x454 bit 4, and +0x438 > 0) is 0x1248fc0
  (msm2/state_rate_scale.h): the clip rate so the hero's speed toward the target covers the way by +0x438: way = target
  (or its location) less the hero, or with the hero's SyncedAnimManager (+0xbb4 0) the clip's root motion to +0x438 in
  the hero's basis (then no 0.5 m margin); rate = speed along it / (way - margin) per second, clamped to 0.66 .. 3.
- The state builds a SyncedAnimManagerGame (0xb87e080 component, ClassInfo base 0xc24eb60) from the move in vf25:
  guests the targets (the WAMTarget with the largest +0x140 first with move bit 21), the move anim's guest class, the
  sub-location; 0x16ed1a0 (action +0x34), 0xfb9900 (the HeroStateType's anchor modifiers), the start 0x369cc80. Its
  update 0x36a3d60 sets the hero graph's participant tag 0x93c5124a (0x7ad14d6d for entry 0, the host) and solves the
  anchor 0x36a25d0 from the guests' clips; vf30's motion is its 0x369f210.
- In dev/combat-1 the one synced attack with a target (combo_ground_2 at frame 3854, one guest) left Peter 0.56 m (XZ)
  from the hunter at its SyncedAnimImpactEvent (0.3 s): from 1.42 m at the start.

## What MSM2 entered against the hunters (dev/combat-1)

X near a hunter: HeroStateMeleeIntoCollision (four times; the WAM picks it with a WAMCollisionFeature: the target near
collision; the host's WAMCollisionFinder has no records, so it is not picked in GTA), HeroStateMeleeTweakSync after a
jump (the air punch into a target), HeroStateMeleeSynced (combo_ground_2), HeroStateParry (B with an incoming attack,
four times), HeroStateRoll, HeroStateHitReact / AirHitReact / ReactRecover (Peter hit), HeroStateDeath.
HeroStateMeleeIntoCollision (0x4f8 bytes, vtable 0x5449758) overrides vf10, vf11, vf13, vf20, vf25 (388 instructions:
a SyncedAnimManagerGame anchored at the collision point, data +0x3f..+0x66), vf30 (197), vf42; not ported.

## CombatTracker (msm2/combat_tracker.h, port/state/combat_tracker.cpp)

- ClassInfo 0xae801b0, 0xb8 bytes, [cache+0x148]. Batch 0xa589b0 runs 0xa596f0(tracker, dt * +0x18). +0x48 the state:
  1 out of combat, 2 in combat, 3 a started combat (0xa59330 / 0xa59450 / 0xa59530 set them; +0x80 bits 3 / 2 / 1 stop
  a repeat). Into 3 with +0x8c bit 1 (forced) or the mode global 0xc1e5a60 == 1 with an attacker; 2 with an attacker
  (+0x8c bit 0: the +0x58 component's +0xfff4 count), a combat volume (+0x90 > 0) or mode 3; else 1. In 2 / 3 the
  countdown +0x84 runs +0x88 seconds without an attacker before +0x80 clears and the next update leaves. State 1 runs
  the passive yank POI timers (+0x9c, +0xa0, +0xa4; +0x5c's vf+0x60).
- CombatTrackerPrius (DDL defaults 0x1a86820, and the hero's values in dev/combat-1): CombatEndedQuietTime 3,
  YankPOITimerOff 2.5, YankPOITimerOn 2, NoYankPOIStates 0x3024.
- dev/combat-1: the +0x58 count is 4..28 from the first frame on the start perch (the base's hunters, far away), so the
  state is 2 there; 3 from frame 3498 when hunters engage; 0 then 1 after a death.

## HTM vf12's enemy words (0x1102a83..0x1102e74)

From TargetData [TM+0x668] +0x140 (0x36a8a70, at most 32 actors: the actors targeting the hero), each targetable
(0x36abf60) at distance d from TM +0x710: TM +0x7ec = the nearest d (1e30 without); +0x801 bit 7 any, bit 6 one within
50 m (or bit 1); +0x802 bit 4 one within 50 m (20 m while the previous frame's bit 3 was set) that has no
ChaseController 0xae77f60 or RidableRider 0xad98d80 component (or bit 1); +0x802 bit 0 CombatTracker state 3, bit 1 an
aim target (0x10481a0 types 8 / 1). Then bit 3 (X is trick mode) = tracker +0x76f bit 5 && !bit 4 && !(+0x7d0 bit 14);
without an actor, +0x801 bit 7 = state 2 or 3. In dev/combat-1 the list is empty (+0x7ec 1e30) until hunters attack;
bit 4 followed d < 20 / 50 there.

## The jump configs' overrides

0xf3c0d0 (HeroJumpMotionDataSet by jump type) and 0xf3c610 (HeroJumpSpeedDataSet) return the set's last override entry
with OverrideMode 0 while TM +0x7ff bit 2 (0x11389b0) or +0x801 bit 6 (0x11387d0, an actor targeting the hero within
50 m) is set. Arrays: motion set +0x80 (stride 0x90: mode +8, HeroJumpMotionData +0x10), speed set +0x38 (stride
0x40). Dumped (dev/combat-1 jo_cfg): SingleJumpConfig's entry equals its standard data; Sprint and ParkourLaunch
JumpHeight 2 (2.5 / 2.25) and VelocityAccelAccelMin 5 (6); WebZip VelocityAccelAccel 12 / 20, VelocityAccelTime
0.25 / 0.55, FacingToInputTime 0.25 / 0.65; VenomDash; SprintJumpSpeed launch 12 / 20 (20 / 30), ParkourLaunchJumpSpeed
10 / 20 (14 / 30), SwingJumpSpeed WalkSpeedMax 2 (3), RunSpeedMax 8 / 12 (14 / 16). Type -> set: Single for types 0, 3,
4, 5, 0xb, 0xc, 0x1b, 0x1d, 0x1e, 0x2a, 0x2b, 0x36, 0x38; Sprint 1, 0x37, 0x3a, 0x3c; ParkourLaunch 2; WebZip 0x12;
speed: Sprint 1, 0x13, 0x37; ParkourLaunch 2; Swing 0x11, 0x12, 0x2c, 0x32, 0x35, 0x3a, 0x3b.

## HeroEmoteManager's passive lock

Ability lock 3 (TM +0x7c0 bit 3: TM +0x170 refuses) is held while +0xf6 (0x1092690 then 0x1090660) is set: the avoid
component [cache+0x2c0] has points (+0x184: civilians the hero steers around), CombatTracker state 1, the TM's mover
mode 0, no halo actor within 10 m (0x347fab0 on [cache+0x2c8] +0x1ac) and no melee halo actor within 2 m ahead (+0x1b0,
dot with the stick or the facing > 0.3). Not ported: with every GTA ped an enemy there are no civilians to avoid (the
host has no avoid component either), so the lock is never held.

## TweakSync moves and their warp window

WAMHeroStateType_TweakSync moves in Peter's graph: SwingKick, AirToGround (Air_To_Ground_Attack, one target: the air
punch into a ped below / ahead), OffWallAttack, PerchAttack. HeroStateMeleeTweakSync reads its root component's window
(+0x94 / +0x98: msm2/abilities_swing_kick.h startTime +0x57c, endTime +0x578) in vf27; MSM2's SyncedAnimManagerGame
fills it in 0x369e430 from the participants' clip ranges (SyncedAnimStartEvent 0x89565fe0, StartTrans 0x0948fe0d,
StartRot 0xa469793b, Connect 0x2bb08463, ConnectTrans 0x3f0578ae, ConnectRot 0x6cbf87d9, Release 0xf31c709e,
SetAnchorType 0xc5c71e93). On both recorded clips the window is the hero clip's SyncedAnimStartEvent ..
SyncedAnimImpactEvent: Peter's swing kick 0x5d236361 (0.336 .. 0.700 s, swing_kick.tssk) and Miles'
0x40077f22 (0.297 .. 0.604 s, testset/air_tricks); the host takes that (Ported::GraphKickClip, STAND-IN).

## The target picker's activation

HeroWAMTargetPicker vf0 0xfacb00 sets flags bits 1-2 off, the result id and ring 0, every slot's generation 1, the aim
direction 0 and the aim mode 1 (+0x318c: a pick without a direction or stick input scores along the hero's forward).
With the aim mode 0 (a zeroed picker) PickDir returns no target for the filters with flag 4 (ground 0x120d, air, swing
kick, perch): X without the stick never targets.
