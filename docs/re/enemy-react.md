# MSM2 enemy reactions (the bot side of a melee hit)

Static work plus MSM2 takes at peter_motorpool (dev/enemyreact-1..3, data/scratch/claude-enemyreact/take/*.spec,
fight.py; Peter against the Kraven hunters). The GTA peds stand in for the unarmed Kraven hunter
(characters/enemy/enm_kraven_unarmed/actors/enm_kraven_melee.actor).

## The hunter's data

- Actor components: ThugBot (BotBaseData: Health 50, HitReactConfig configs/BaseODHitReactConfig/
  StandardEnemyHitReactConfig.config, MeleeConfig ThugBotMelee, DeathConfig BaseODDeathConfig; BotConfigData:
  ReactGraphConfig configs/enemy/enm_Kraven_melee_ReactGraph.config, ComboGraph enm_kraven_basic_melee_combograph),
  AnimControllerComponent (AnimSets enm_Kraven_unarmed.animset, enm_thug.animset), WAMTarget, TargetData, PhysicsComponent.
- ReactGraphConfig: ReactGraph nodegraph/botreact/Enm_kraven_melee_reacts.botreact.nodegraph (asset 0x8354EB3574D2F8FC,
  362 loaded nodes: 42 OrSignal, 42 BotReactSynced, 42 BotReactFlyBack, 40 BotReactKnockUp, 20 BotReactGeneric,
  16 BotReactKnockback, 14 BotReactCheckKnockbackLevels, ...; 67 classes), ComboGraph
  Enm_kraven_melee_reactcombos.botcombo.nodegraph (3 nodes).
- HitReactConfig (BotConfigHitReactGame): HitReact HitReactGamePrius (ChainData: the knockback level a new hit gives
  while reacting, e.g. kAirborne + kKnockdown -> kAirborne; MeterData; PartialReactCooldown 0.25), AirReactions /
  StateMachineReactions / ProneGroundReactions / BackReactions per ReactType, AttackReaction(Air/Back)Overrides,
  StaggerMeterReactions, DamageBotOnWallImpact 20, CanWallFlop. AttackReaction types AR_* (KnockUp: PeakHeight,
  TimeToPeak, DescendHeight, TimeToDescend, TravelDistance, Drag, IgnoreMotionJoint, ScaleAnimToPeak,
  ReactDriverName; FlyBack; Generic; Knockback; MeleeWallFlop; AirKnockDown; GroundFlop; ...).
- Rig: the hunter body parts share one 122-joint rig (assets/extract_skeleton.py hunter: tor_04 of
  enm_kraven_machete_male); joint names as Peter's (a_body, pelvis, LF_upleg, ...) without the spine helpers
  (spine, spine_B, chest). anim/bonemap_hunter.tsv.
- Graph: anim/graph_data.py hunter -> data/anim/graph/hunter.tsag (565 classes, 1080 clips, 225 groups). Every
  Peter attack with a target has a guest class React_<attack> here (React_Combo_Ground_1..3, React_KnockUp_Attack,
  React_Ground_To_Air_Attack, React_Combo_Air_2/3, React_Combo_Ender_Air_v1, React_SwingKick, React_Combo_Wall_1..3 /
  React_Combo_Railing_1..3 by a wall or railing, React_Webstrike_Ground, React_KickThrow, ...).

## What a hit does (dev/enemyreact-2 / -3)

The hero's move start (HeroMeleeManager 0x10b87a0) sends the packet (0x69bdc0: the HitReactGame's +0x330 component
vf 0x78) and starts the hero's SyncedAnimManagerGame (0x369cc80 with the hero id) with the guest added (0x369cf80:
target id, guest class). 15-23 frames later (the hero clip's synced start) the bot's state machine enters
BotStateSyncedHitReact (params +0xac the guest class), which joins the hero's manager (0x369d2e0 its graph,
0x369cc80 with the bot id) and requests the guest class. Then the follow-up state the react graph chose:

| Peter's move | packet knockback | bot states |
|---|---|---|
| ground combo hit (open ground) | 3 | SyncedHitReact React_Combo_Ground_2 / _3 (no follow-up) |
| ground combo by a wall / railing | 3 | SyncedHitReact React_Combo_Wall_n / _Railing_n, 6 frames, WallFlop |
| other ground hit | 3 | HitReactGame React_Knockback |
| launcher (X held) | 9 (kPopUp) | SyncedHitReact React_KnockUp_Attack, 9 frames, KnockUp |
| jump after it (ground to air) | 3 | SyncedHitReact React_Ground_To_Air_Attack, 17 frames, KnockUp |
| air combo hits | 3 | SyncedHitReact React_Combo_Air_2 / _3, 11 frames, KnockUp (the juggle) |
| air ender | 6 (kFlyBack) | SyncedHitReact React_Combo_Ender_Air_v1, 9 frames, Flung (React_Flail) |
| swing kick | 3 | SyncedHitReact React_SwingKick, 7 frames, Flung |
| after Flung lands | | GroundFlop (React_Ground_Flop), 11 frames, Stunned (React_Prone_GetUp) |
| health 0 | | RagdollGame |

## Bot state machine

- Bot states are StaticStateMachine states (not components); vtable slot 1 init, slot 2 OnEnter(params), slot 5
  OnExit, slot 10 Update(dt). StaticStateMachine::vf10 0x3675f10 SetState(class info, params): outside an update it
  stores the request (+0x68 class, +0x80 params, memcpy params by their size byte +4); else the old state's exit,
  the new state's slot 1 then slot 2. Requests reach it from a ring of queued requests (0x367e180 applies them in the
  bot update), so the requester is not on the stack at OnEnter.
- Params are packed messages: +0 the state class crc (crc32_name of the class name: 0xc294e5d3
  BotStateSyncedHitReact, 0x05b3fb24 BotStateKnockUp), +4 the size byte (0x4c SyncedHitReact, 0x8c KnockUp), then the
  fields (unaligned floats from +5: the bot's position).
- State base (0x32e8060 OnEnter part): +0x18 actor, +0x40 the bot's pointer cache ([+0x40]+0xf8 the bot's mover,
  a MoverStandard as the hero's: +0x77c / +0x154 flags; [+0x40]+0xe8 the HitReactGame), +0x48 position offset.
- Class info getters (static, slot 14 thunks): KnockUp 0x3f5ba0, SyncedHitReact 0x3f6410, HitReactGame 0x3f59c0,
  WallFlop 0x3f6500, GroundFlop 0x3f57e0 (ClassInfo = classinfo.tsv address + 0x60).

| State | size | OnEnter | Update | OnExit |
|---|---|---|---|---|
| BotStateSyncedHitReact | 0xf0 | 0x888980 | 0x889560 | 0x888700 |
| BotStateKnockUp | 0x170 | 0x8484f0 | 0x8497e0 (0x84a6b0 phase, 0x849a60 motion, 0x8494b0) | 0x848470 |
| BotStateHitReactGame | 0xf8 | 0x843cf0 | 0x3300690 (BotStateHitReact's) | 0x32ff920 |
| BotStateWallFlop | 0x1f8 | 0x892850 | 0x894a30 | |
| BotStateGroundFlop | 0xc8 | 0x842f10 | 0x843370 | |
| BotStateStunned | 0x1b8 | 0x87a060 | 0x87af40 | |
| BotStateFlung | | 0x8341b0 (Local 0x835db0) | | |
| BotStateRagdollGame | 0x3a0 | 0x868d50 | 0x868ef0 | 0x868ce0 |

## The react graph and BehaviorBotReactGraph

- The bot's behavior BehaviorBotReactGraph (vtable 33 slots, vf4 0x4a84d0 per-frame, vf14 0x4a9030, vf15 0x4a9080)
  consumes the reaction the BotReactionGraphManager component (+0x84 handle) chose: vf14 takes its result at
  component + 0x9188 + (+0x16b7c) * 0x42a0 and runs vf15 on it.
- The result holds three node-def slots of 0x2e8 bytes: +0 the synced reaction (BotReactSyncedNodeDef; vf15 runs
  0x4ba8e0 -> BotStateSyncedHitReact), +0x2e8 the attack reaction, dispatched by its node def type hash:
  BotReactKnockUpNodeDef 0x925e85ca -> 0x4b89b0, FlyBack 0x8a175c3d / FlyBackOverRailing 0xf1c83d9a -> 0x4b30c0,
  Generic 0xcdf88244 -> 0x4b7620, Knockback 0x1e0ba6c3 -> 0x4b93b0, MeleeWallFlop 0x103b9074 -> 0x4b9ab0,
  GroundFlop 0xb99b3561 -> 0x4b85c0, AirKnockDown 0x945ca7c8 -> 0x4b6300, Stunned 0x54bf1bb1 -> 0x4ba4b0,
  DeathAnim 0x865071b7 -> 0x4b4fa0, GroundBounce 0x863768a1 -> 0x4b8040, StealthKill 0xe5797a58 -> 0x4b9d90,
  FaceWeb 0x8d0b3354 -> 0x4b7400, WebBlanket 0xb019c55b -> 0x4bb140, WebFaceStruggle 0xd9374815 -> 0x4bb430,
  YankFly 0x34eae0d6 -> 0x4bb780, YankedByGadget 0x7da82756 -> 0x4bbb50, StuckToAttacker 0x84552ef5 -> 0x4ba1b0,
  KnockdownWebbed 0x4037bbf9 -> 0x4b98f0, GrabbedAndHeld 0x591970a2 -> 0x4b7bd0, StruggleWithHero 0x3171c36 ->
  0x4b9fd0, AttachedToWeb 0x1111a067 -> 0x4b6dc0, TentaclePunchImpact 0x37360fa0 -> 0x4bae10, WebStruggle 0xd473048
  (inline); +0x5c8 the attack response (BotReactAttackResponseNodeBaseDef 0xce972d0a -> 0x4b6ff0).
- vf4 switches on the behavior's reaction phase (+0x34): 0 / 8 HitReactGame 0x4bfa40, 1 SyncedHitReact 0x4c0490,
  0x13 WallFlop 0x4c0860, 5 0x4bfd30, 6 0x4beda0, 0xc 0x4bf790, 0xe 0x4c10d0, 0x10 0x4bef80, ...: each watches its
  state and starts the follow-up.

## A hit that kills (2026-10-13; the exe by IDA, the install; no take shows it)

What the bot does when a synced move of the hero's takes its last health. Read from the exe; checked by tests/bot/death_oracle.cpp (0x69dae0 and 0x4bc180's launch
beside the port, 1,000,000 cases). No take has such a kill: the eleven RagdollGame entries of dev/enemyreact-2 .. -8 and combo-cadence-1 / -2 all come after a
reaction chain (Flung, GroundFlop, WallFlop, a fall) with zero launch velocity, and dev/hitfx-1 / thin-1 record only the hero's Health.

- BehaviorBotReactGraph vf15 0x4a9080 starts the result's synced slot with 0x4ba8e0 (BotReactSyncedNodeDef). 0x4ba8e0 asks 0x69dae0(bot, move, manager) and, when
  it answers yes, sets its "generic react on fail" out and returns false without starting BotStateSyncedHitReact.
- 0x69dae0 ("the bot stays out of the synced reaction"), on the move's WAMDamageProperties (def +0x268) and its WAMDamageApplicationType_Synced (0x699ec0):
  never with NoIgnore (+0x5d) or def +0x1f2; yes for a target that is down (WAMTarget state 4) unless IsProneTargeter (+0x5f); yes for a DEAD bot (0x34712c0: its
  Health's vf10) when the application's AllowUnsyncedDeathReaction (+0x28: "If TRUE and the move kills the target, we allow an unsynced death animation to play
  instead") is set; yes for a target off the ground (no state 0x1000) unless IsAirTargeter (+0x60); yes for a guest of a mode 1 manager with participant flag 0x20.
- The install (wam_peter.twam, 58 nodes with a Synced application). AllowUnsyncedDeathReaction TRUE, NoIgnore FALSE: ComboGround1-3, ComboAir1-3, ComboEnderGround,
  ComboEnderAir, AirToGround, GroundToAir, KnockUp, BackAttack, BlockBreaker, AirSlamDown, AirKillingBlow, OffWallAttack, ParkourAttack, ParryAttack, PerchAttack,
  PointLaunchAttack, WebStrikeAir / Ground / Intro, WebYankAttack. FALSE (the synced reaction always plays): ComboWall1-3, ComboRailing1-3, ComboWallThrash2-8,
  ComboEnderWall / Railing, CarryUp, SwingKick, SwingKickCombo. NoIgnore TRUE (always synced whatever the flag): the finishers, the stealth kills, DoubleParry,
  DodgeUnder, TraversalStrike*.
- CORRECTED in round fourteen: 0x4ba8e0 asks 0x69dae0 only for a node WITHOUT a follow-up. It first looks the node's OnRelease and OnDone plugs (def +0x60,
  +0x80) up in the graph's source-connection map (0x3091c80 on graph +0x108); when either has a connection it skips the test (and uses WallHitReactionTypeNone for
  the wall reaction instead of ..Light), so the synced reaction starts, on a dead bot too. Round thirteen missed this gate and kept every dead bot out; merged that
  way for half a day (the launcher, the air hits and the enders then skipped their synced clip on a kill).
  Take: dev/hitfx-1 frame 11283, Combo_Wall_1's killing punch (the death voice and the killing haptic are posted on that frame): the manager's guest slot goes
  from flags c001 to c003 at 11284 (started), the bot is snapped 0.57 m to its sync place, hit reacts (WAMTarget state 0x40), is released after 6 frames
  (flags c1c1, the wall flop) and goes limp 42 frames after the hit. That move has AllowUnsyncedDeathReaction FALSE, so it shows the gate's "plays" side twice
  over; a kill by an open-ground combo hit is still in no take.
- After a failed start vf15 re-picks once (0x4c8a70 -> 0x4c8b60): the context rebuilt without the synced flag (vf12's last argument 0), the synced node's OnRelease
  and OnDone signals queued and run, 0x4c9c90 with "later candidates win"; then vf15 runs again on the result. For a start that failed on 0x69dae0 both signals
  have no connection (the gate above), so the re-pick is empty: not ported.
- Without one, and for a BotReactKnockbackNodeDef with AllowGenericDeath (+0xca; all 16 of the hunter's) on a dead bot (0x4b93b0's first test): the death animation
  0x4b4fa0, then the generic death 0x4bc180.
  - 0x4b4fa0: WRONG as first written here (rounds thirteen to seventeen: "none of its seven classes is among the hunter's, it fails"). The seven hashes were
    converted wrongly from the pseudocode's decimals. They are 0x05b47e80 ProneGround_Knockback, 0x8ee0a6de, 0x5eb70501, 0x23a898f8 React_WebZap_Death,
    0x756eae73, 0x41b07f54 React_Knockdown and 0xfe1419ef Death; the hunter's graph has ProneGround_Knockback, React_WebZap_Death, React_Knockdown and Death.
    It succeeds for a hunter on the ground: see "Round eighteen".
  - 0x4bc180: SetState(BotStateRagdollGame, params of 0x868cb0) at once, reaction phase 24. For a bot within 0.1 m of the ground (mover +0x6dc), not wall flopping
    (phase 0x13), the params get a velocity: the behavior's last packet's HitDirection (+0x270 = packet +0x1e8) times a speed drawn by 0x38b4f0 between 3 and 6 m/s
    for the packet's knockback level (+0x1d8 = packet +0x150) 2 or 3, between 12 and 16 m/s for 4 and above; none below 2 or in the air.
- So an open-ground combo punch or kick that kills (React_Combo_Ground_n: no follow-up): no stagger, and NOT limp at the hit either (corrected in round
  eighteen from dev/kill-2): the death animation plays, React_Knockdown thrown back by its clip, and the ragdoll takes the body at the clip's
  AnimRagdollEvent. The generic death's push (3 .. 6 m/s) is left for a bot the death animation has no class for; a bot in the air gets the generic death
  without a push. Every synced reaction with a follow-up (the launcher's and the air hits' knock up, the enders' fly back, the wall and railing combos' wall
  flop) and every finisher plays as on a living enemy, and the body goes limp where the chain ends (the eleven recorded RagdollGame entries).
- Not read: whether the hit effect call 0x3409b40 is what writes the request's HitDirection (0xaf55e0 hands it the horizontal unit vector from the hero to the
  target, which the host uses); the other executors' own death tests; BotStateRagdollGame itself (0x868d50).

### Round fifteen: the start as code, the other executors, the take to record (2026-10-13)
- 0x4ba8e0 is ported whole (port/bot/react_start.cpp, msm2::bot::SyncedStart) and checked against the exe (tests/bot/start_oracle.cpp: 1,000,000 cases, the
  callee log, the BotStateSyncedHitReact params and both results equal). The start, in order: the damager's SyncedAnimManagerGame must hold the bot as a guest
  (0x36a0db0), be in mode 1 (+0xbc0) and answer 0x16ed4d0 for the slot's damage hash; the two connection lookups; 0x69dae0 for a node without a follow-up; the
  params (0x887a50): the damager's handle +0x24, the guest class +0x30 (the node's own ReactDriverName crc +0xac unless it is 0 or the node's +0xb8 is set, then
  the manager's 0x369f1c0), which the bot's graph must have (0x3258070) or the start fails; +0x46 = 1 and no wall reaction with the packet's custom data
  0x96f689f2 holding 1 or 3; the wall reaction also off for a move with def +0x1f2 or without AllowWallReactions; +0x40 from the node's +0xb4 (1, 2) or the move's
  IsAirTargeter + 1; +0x4a with the node's +0xba; the state change; 0x4b1a50(behavior, 1, slot, hit, node +0xb0); the wall reaction 0x4aecf0 with
  WallHitReactionTypeNone for a node with a follow-up, ..Light without.
- The hunter's synced nodes (react_hunter.twam): 42 BotReactSyncedNodeDef and 3 BotReactSyncedThrowNodeDef. Without any connection on OnRelease and OnDone: five
  BotReactSyncedNodeDef (four without a driver name, and React_Webstrike_Ground) and React_Venom_Dash_Blocked; every other one has OnRelease connected, none has
  OnDone connected. Three name their own driver (Dodge_Under_Slam, React_Webstrike_Air, React_Webstrike_Ground) and one more has a driver crc without a readable name; all 42 have +0xb9 (the generic react on fail) set.
- KnockUp 0x4b89b0 and FlyBack 0x4b30c0 have no death test of their own: neither reads the bot's Health, nor calls the death animation or the generic death. A dead
  bot is knocked up or flung as a living one and goes limp where the chain ends.
- The take that would show the unsynced death: re/specs/enemyreact/kill.spec (15 hooks, none per frame but the manager's solve during a synced move, the hero's
  transform and the targets' update) with `fight.py --plan x@1.2*40`: single punches 1.2 s apart in the open yard, so every hit is ComboGround1. To read from it:
  bot_syncstart's result 0 with the out byte 1 on the killing hit, bot_deathanim 0, bot_death 1, re_ragdollgame on the same frame with a velocity of 3 .. 6 m/s
  along the hit direction, no re_syncedhitreact; hp_apply's place against sam_solve on that frame (the hero's pause order); sam_solve's anchor on the frames after.

### Round sixteen: what dev/kill-1 holds, the dead test, a fly back without direction data (2026-10-13)
- dev/kill-1 (kill.spec as written) has NO kill: the hunters of peter_motorpool have 437.5 Health (Health +0xa0 / +0xd8; a punch takes 17), Peter dies at record
  frame 4142. It holds one synced start on a living hunter (frame 3924: result 1; the node, Name crc 0xe4200593, has no connection on OnRelease / OnDone, so the
  stay-out test is asked and answers no), four punches on a shield hunter that start nothing of the hooked states, and one 0x4bc180 call on a living bot (frame
  3941, dl 0, result 0). tests/bot/start_replay.cpp replays the start and that call (ctest bot_start_replay: 7 checks).
- 0x4bc180's dead test, ported (GenericDeathDue): asked with dl 0, a bot whose Health is not dead (vf10 0x43e030: 0 >= +0xd0) and has no Health +0x100 bit 1
  keeps its state and the function answers 0. BehaviorBotReactGraph calls it on living bots too (sixteen call sites); only dl != 0 or a dead bot goes on.
- The damager's manager, from the take's image: +0xc98 the move's damage hash (0x16ed4d0: none or the slot's +0x1cc; ManagerAction), the participant's +0x3c
  its guest class (0x369f1c0; ManagerClass), +0xa18 the participant count. All three in bot_death_oracle (1,000,000 cases).
- On the synced hit's frame the order is: the manager's solve, the hero's hit pause Apply (0.06 s, source the bot), the bot's synced start, BotStateSyncedHitReact's
  OnEnter with the bot's share of the pause inside it. A shield block: the bot's own Apply first, then the hero's.
- BotReactFlyBackNodeDef's executor 0x4b30c0 (read in the disassembly, not ported): it builds BotStateFlung's params (constructor 0x832d70). The base direction is
  0x4afdd0 by the node's BaseDirectionType (+0xc4). The launch comes from ModifyDirectionData (+0xd0, its type object +0xd8) by type hash (0x4b35e3: 0x27a01fab,
  0x2926d795, 0x719da14d, 0xfec8a114: the four FlybackModifiedDirection* kinds); with no data the launch velocity stays zero, gravity |-9.8|, drag -0.5,
  RestoreDefaultGravityTime (+0xc8) 1.0 when negative. Then RetainPreviousVelocityOnRepeatedDamage (+0xf0, +0x108 / +0x10c), the target bias 0x4af390 (+0xe0),
  the flight driver: none when the fly back continues the synced reaction (0x4b1b70: the bot is in BotStateSyncedHitReact and the slot's +0x2d0 is the node's
  ContinueSyncedReact plug id with +0x2dc set, or the state's +0xed has (& 6) == 6), else the packet's custom driver, the node's FlightDriver (+0xac), the move's
  react class. 17 of the hunter's 42 fly back nodes have no data (the ground combo ender's among them): there the synced clip plays on and carries the bot
  (react_combo_ender_ground_v2: 10.9 m back over 2.1 s, top 0.53 m, ending on the ground).
  The host: such a fly back after a synced reaction plays the clip to its end with its root motion, then GTA's ragdoll (enemy.cpp startReaction); STAND-IN for
  BotStateFlung (0x8341b0, not read).
- The generic hit react 0x4b5c70 (read, not ported): BotStateHitReactGame with class React_Knockback (0x30812e58), React_Knockdown (0x41b07f54) for the slot's
  level (+0x2a4) 5, or the move's own react class ([move +0x98] +0x24) for a move without def +0x1f2 at level <= 3 on a target that is not down; the horizontal
  unit vector from the damager to the bot; the wall reaction Heavy for levels 4, 5, 7, Light for 3, 6 and above 7, none below 3. 0x4b55e0 is not read.


### Round eighteen: dev/kill-2 has the kill; the death animation (2026-10-13)
dev/kill-2 (kill.spec + kill_health.spec + health.spec; record frames 2830 .. 8121) has ONE kill by an ordinary hit, at record frame 3718 (video 14.93 s).
- The bots: 0x11a2a5 and 0x11a22b have 100 Health (a punch takes 17: 83 left), 0x11a295 has 437.5. kill_health.spec's copy worked: after its first synced
  reaction (frame 3655) 0x11a2a5 is at 1.0, and the next punch (3718) finds its Health at 0.0 before the start. 0x11a295 was put to 1.0 at frame 5497 and
  three later punches (5563, 6600, 7475) each started a synced reaction with its Health still 1.0 before and after: those punches took nothing from it (why
  is not read; the copy puts 1.0 back at every start, so a damage applied after the start would have shown at the next one).
- The kill, frame 3718, in call order: the manager's solve (guest flags 0x260ca801: not started; the anchor +0xc08 at the guest's place); the hero's hit pause
  Apply (0.06 s, source the bot); bot_syncstart answers 0 with the out byte 1 (the node, Name crc 0xd4013a49, has no follow-up; the bot is dead); the death
  animation 0x4b4fa0 answers 1; two Applies on the BOT (0.06 s each: a dead bot does take its share of the pause). No BotStateSyncedHitReact.
  Frame 3719: the generic death 0x4bc180 is called FORCED (dl 1) with the behavior in reaction phase 9 and answers 1: the phase 9 handler of vf4 0x4a84d0
  (the death animation state is "done" at once: its slot 7 0x32f15f0 is params +0x5d == 0). BotStateRagdollGame's OnEnter comes at frame 3748 with the
  params built at 3719 (their place is the bot's of 3719): the state machine holds the change until the animation's AnimRagdollEvent has passed.
- The bot's place (wt_upd): unchanged 3718 .. 3721 (the hit pause), then 26 frames along one line, 7.9 -> 10.3 -> 3.9 m/s, 2.92 m in all at constant
  height, the ragdoll from 3749. That path is the root motion of ONE clip of the install, frame by frame: React_Knockdown's first Front clip (0x36e29b75,
  8.4 s, AnimRagdollEvent at 0.42 s = 25.2 frames; tests/host/webthrow_host.cpp plays it on the bot's graph: 2.855 m against the take's 2.857 m in 26
  frames, no frame's speed more than 0.33 m/s off). The bot faced the hero; the clip throws it back and 33 deg aside.
- The hero: his place repeats on 3720 .. 3722 (three frames, as on a hit the bot survives). The manager keeps the guest unstarted to the move's end; from
  3723 its anchor FOLLOWS the guest's place one frame late (the bot's 3722 place at 3723's solve). The hero is not dragged with it: he moves 0.46 m toward
  the bot over the same 25 frames. What the solve does with an unstarted guest is not read.
- Video (two sheets looked at, 14.75 .. 15.75 s and 15.7 .. 17.3 s): Peter's kick lands; the enemy bends back, is thrown backward off its feet along the
  ground, feet up, and tumbles limp about 3 m from where it stood; it lies on its back, arms out, and does not get up.

The death animation, read and ported (port/bot/death_anim.cpp; tests/bot/deathanim_oracle.cpp, 1,000,000 cases, 0 mismatches):
- vf15 0x4a9080 after a failed start that allows the generic react, in the disassembly's order: the re-pick; for a LIVING bot the generic hit react
  (0x4b5c70 or 0x4b55e0 by 0x4b1060); for a dead one 0x4b4fa0(behavior, slot, hit, 0, 0, 0), then 0x4bc180(behavior, 0), then the generic hit react.
- 0x4b4fa0 (msm2::bot::DeathAnim): the class it gives is in bot_react.h. What matters for a melee kill: a valid slot that names a move raises the knockback
  level to 5, so the class is React_Knockdown where the bot's graph has it (Death for a level above 1 otherwise); a target that is down gets
  ProneGround_Knockback; a bot off the ground (no flag 0x1000) gets nothing and falls to the generic death. The params' direction is the packet's
  HitDirection, or when that is zero the line from the damager to the bot (x, z normalized by 0x4c1850; the exe leaves the LENGTH in y). One quirk kept: for
  a damager with component 0xaeadbc0 and a graph with class 0x8ee0a6de the function writes the class and then fails.
- BotStateDeathAnimGame (class info 0x3f5330; OnEnter 0x823410 -> BotStateHitReact's 0x32f1720; anim start 0x32f1e70; Update 0x823d50 -> 0x32f20e0;
  read, not ported): 0x32ceed0 sets the direction tags on the bot's graph (kHitDirection 0xd2af81f0 = 0x32cf830 of the params' direction against the
  actor's forward; 0xd779080c, 0xd7569c2c, 0x7e41973b, 0x26cd0e89 from the block), then the class is requested with the blend 0.05 s (.rdata 0x52f9954;
  0 with the packet's custom +0x54 set), falling back to Death when the request fails. The params' constructor 0x32f0ea0 sets the direction block's flag
  bit 0: the tag is TWO-WAY for a death animation (Front when the hit direction is against the bot's forward, else Back; msm2::bot::HitDirection, in
  the oracle with its four-way and sides forms). The local driver (0x32f2530) keeps the time of the clip's AnimRagdollEvent (0x8b8bf08f; 1e30 without).
  The Update moves the bot by the clip's root motion; a per-class table (the state's vf38: +0x14 class, +0x18 .. +0x2c three ranges, +0x30 / +0x31 flags)
  can scale it by two drawn factors (+0xf4, +0xf8): the take's hunter moves by the unscaled clip.
- The groups in the install (hunter graph): React_Knockdown: Front 3 clips (ragdoll event at 0.42, 0.42, 0.37 s), Back 2 (0.52, 0.37 s), Left 2, Right 2;
  Death: Back 1, Front 6, Left 1, Right 1 (22 .. 28 frame clips, event at 0.45 .. 0.73 s, 0.4 .. 2.3 m/s).

The host (gta/plugin/src/msm2host/enemy.cpp deathAnim): a ped the hit killed whose synced start fails runs the ported DeathAnim; with a class it sets the
ported tag, requests the class, holds for the hit pause, moves by the clip's root motion in its own basis and goes to GTA's ragdoll one frame after the
advance that passed the AnimRagdollEvent, with the clip's velocity. Without a class: the generic death as before. STAND-INS: GTA's ragdoll for
BotStateRagdollGame; the packet's HitDirection taken as zero (the take's is); the lock, the damager's and the bot's components, the packet's vf15(0x22)
(the turn of a hit from behind, 0x8238a0) answered no; the other direction tags and the root motion scale table not hosted; while the pause holds the
bot's clock the ped keeps GTA's pose (MSM2 freezes the pose it has).


### Round twenty: BotStateDeathAnimGame and BotStateDeathAnimLocal, ported (2026-10-13)
Two classes play a death animation: BotStateDeathAnimGame (vtable 0x5302ce8, 0x120 bytes; base BotStateDeathAnim) on the bot's game state machine and
BotStateDeathAnimLocal (0x5367e70) on its local one. Ported whole in port/bot/death_state.cpp (msm2::bot::DeathParamsInit, DeathAnimEnter, DeathAnimStart,
DeathAnimUpdate, DeathLocalEnter / Update / Gate); tests/bot/deathstate_oracle.cpp runs the exe's functions beside them (1,000,000 cases, 28,000,000 checks,
0 mismatches). BotStateHitReactGame is another class (OnEnter 0x843cf0, Update 0x3300690): round eighteen's "shared with BotStateHitReact" was wrong.
- The params (0x823380 on 0x32f0ea0 and the TransitionData base): direction block +0x24 = (0, 0, 1) with its flags +0x40 bit 0 (two-way tag), the three
  tags kAny, class Death, rate +0x50 1.0, hit pause time +0x54 0, +0x5b 1 (fall back to Death), +0x5e 0xff (no kIndex), +0x5f 1, +0x61 1, knock-back
  distance +0x74 -1, +0x78 1, +0x80 -1 (no web blanket event). The packet's vf15(n) is "member n of the event is set": 0x22 = HitDirection (the params'
  +0x58, the turn flag), 0x11 = KineticMultiplier. A melee packet has no HitDirection, so a melee kill never turns the bot.
- OnEnter (0x823410 around 0x32f1720). The params' first 0x68 bytes go to state +0x78. Blend +0x100 = 0.05 s, 0 with a hit pause time. The scale table
  is the bot's BotConfigDeath.DeathReactionMods (config [cache +0x78] vf38; DeathReactionModifier, 0x40 bytes: DeathDriverName +0x8 with its crc +0x14,
  Min / MaxYTranslationScale +0x18, Min / MaxXZTranslationScale +0x20, Min / MaxTimeScale +0x28, PopMotionToHitDirection +0x30, DeleteOnImpact +0x31):
  the entry named as the class, else the LAST entry without a name; it draws the y scale +0xf4 and the x, z scale +0xf8 (min + (max - min) u, u =
  float(Xorshift128 >> 8) * 0x33800001) and, only for a params rate of exactly 1, the rate. NO config of the install authors DeathReactionMods (the two
  BotConfigDeath configs, the hunter's configs/baseoddeathconfig among them, hold CorpseCleanup / DeleteOnDeath / BloodPool only): no bot's death
  animation is scaled by the table, which is why the take's hunter moves by the unscaled clip. Then the mover's flags (+0x154 &= ~0x11c00, bit 0 from
  params +0x64, bit 6 DeleteOnImpact; +0x77c |= 0x10000000), vf28, the ragdoll component's handle (0xc1e7f60 -> +0xe0), the state's own hit pause for
  params +0x54 (the packet's custom HitPauseTime 0xa0fb18ac, with a shake of 0.05 x the direction), BotDeathStartEvent. Last, for a knock-back distance
  (params +0x74 > 0: 0x4b4fa0 writes it from a BotReactKnockbackNodeDef's +0xb4 .. +0xb8) on a playing instance: +0xf1 and the x, z scale
  max(0, (distance - whole + part) / part), whole = the clip's travel from now to its 0xff3aaef6 event, part = of that the span between the 0x3425fd39
  event and the AnimScaleTranslationOffEvent. So a kill through a knock-back node is thrown the node's Distance by the same clip.
- vf28 (0x8238a0 around 0x32f1e70), the animation's start. FIRST the bot's share of the damager's hit pause (0xaf6010), and a bot that is then paused
  (0x342a180) requests its class with blend 0: the bot freezes in the death clip's first pose, not in the pose it had. Then the direction tags
  (0x32ceed0), kHitLocation Torso for type 1 / 4, kIndex for params +0x5e; the class of params +0x48, else +0x44, else Death (params +0x5b); the rate;
  the turn: PopMotionToHitDirection 0x32cf790, else with params +0x58 0x32cf730 by the kHitDirection tag; and for params +0x58 with the tag Back on
  React_Knockdown and the actor's component 0xae511e0 the actor is turned about (its forward negated, 0x311dad0). Then the clip is put at its
  SyncedAnimImpactEvent when it has one after 0 (the hunter's React_Knockdown clips have none), and the web blanket event of params +0x80 once.
- Update (0x823d50 around 0x32f20e0). A hit-paused bot: vf21 with a zero delta, nothing else. Else by state: +0x106 no motion; the scaling component;
  +0xf1: the frame's root delta on the actor's rows with y times +0xf4 and x, z times +0xf8, until the clip passes its AnimScaleTranslationOffEvent
  (+0xfc; then the rate back to 1); else vf18 (BotStateBase's root motion). The bot is DELETED (0x28a4cf0, BotDeathCompleteEvent) when params +0x5a
  and the clip is within two frames of its end, or DeleteOnImpact with an impact (+0xf0).
- What holds the ragdoll (the brief's question). The phase 9 handler asks 0x4bc180 on the first frame, and the state machine takes
  BotStateRagdollGame only when BotStateDeathAnimLocal's vf16 0x32f2590 answers yes: at once for a bot that is not dead, or whose game state's instance
  is gone; else when the clip's time has reached its AnimRagdollEvent (read once into +0xe4; 1e30 without one), or, before it or without the event,
  when the clip is within +0xe0 of its end (0.05 .. 0.15 s, drawn at the entry) or the game state saw an impact; and then only with a ready ragdoll
  component. On the take's clip (event 0.419 s) the 26th advance passes it (frame 3747) and RagdollGame enters in 3748: the take.
- NOT ported: BotStateBase's vf18 0x32e8260 and vf21 0x32e85d0 (the moves themselves), the direction tags 0x32ceed0 beyond kHitDirection, the turns
  0x32cf730 / 0x32cf790, the state's handlers 0x32f13f0 (a new damage event restarts the animation as class 0x5eb70501) and 0x32f1530, OnExit 0x32f1600,
  vf29 0x32f1040, BotStateRagdollGame.

### Round twenty-one: the fly back's executor 0x4b30c0, ported (2026-10-13)
BotReactFlyBackNodeDef's executor (and BotReactFlyBackOverRailingNodeDef's: the same function, the node's vf1 tells them apart) is ported whole in
port/bot/fly_back.cpp (msm2::bot::FlyBack, FlungParamsInit, FlyBackContinues); tests/bot/flyback_oracle.cpp runs the exe's beside it (1,000,000 cases, 0
mismatches). Read from the disassembly (Hex-Rays gives `__asm` blocks for most of it). What it does, in its order:
- The continue test 0x4b1b70(behavior, slot, the node's +0x88): the bot is in BotStateSyncedHitReact, and the slot's +0x2d0 (the plug the node was reached
  through) is the node's ContinueSyncedReact plug id with the slot's +0x2dc set, or the state's +0xed has (& 6) == 6.
- BotStateFlung's params (0x832d70; 0xa0 bytes, class crc of "BotStateFlung", gravity +0x54 9.8, drag +0x58 0, restore time +0x5c -1, driver +0x78
  0xac0b39e9, +0x7c 0x9835014c, +0x80 0xe7ef5a86, flags +0x9c 0x92, +0x9d bit 0). The fields are named in msm2/bot_react.h (kFp*).
- The repeat count: the behavior's +0x3cc + 1 when its +0x3d0 (the last fly back's DamageHash) is the slot's, else 0; both are written back at the end.
- The kinetic multiplier k: the bot's component 0xb2624b0 (+0x48; +0x4c goes to the params times the node's +0x128) times the packet's KineticMultiplier
  when that member is set (vf15(0x11)), clamped to 0 .. 1; 0 without either.
- The base direction 0x4afdd0 by BaseDirectionType (+0xc4; type 0 also puts the damager's handle in the params' +0x30). Then the hit react component's
  impact record (0x29bd7b0 of its +0x358): with a target (its +0x74 set and a handle +0x48) the target's place, else its point (0x609940); its direction
  (0x6097f0); its +0x70 bit 0. A point that is not zero replaces the base direction by the unit vector from the bot to it; else a direction that is not
  zero replaces it.
- The launch by the kind of ModifyDirectionData (+0xd0; its type object +0xd8, hash +8). No data or an unknown kind: velocity zero, gravity -9.8, drag -0.5.
  - FlybackModifiedDirectionSpeedBased 0x27a01fab: OutgoingSpeed (lerped to OutgoingSpeedMax by k when that is >= 0; scaled by the damager's component
    0xb6b33c0 for a move with def flag bit 11) along the base direction's ground part, pitched by clamp(-elevation(base) - OutgoingPitch, -pi, pi) about
    (v.z, 0, -v.x): the launch's pitch is the hit's own plus OutgoingPitch. Gravity -|FlightGravity|, drag -|FlightDrag|, ApplyDragToY to the flags' bit 2.
  - FlybackModifiedDirectionDistanceBased 0xfec8a114: d = HorizontalDistance (lerped, scaled, times the bot's component 0xae12cc0's +0xf8 for a packet of
    Type 0x2e, times a draw between Min / MaxHorizontalRandomMultiplier, at least 1e-4), the height and the time by a draw between Min /
    MaxVerticalRandomMultiplier (the time by its square root); T = max(FlightTime, 0.1); speed = d drag / (exp(T drag) - 1) under a drag below 0, else
    d / T; gravity = -8 height / T^2; the launch is the base direction's ground part at that speed with y = -0.5 T gravity. The default restore time is T.
  - FlybackModifiedDirectionSpeedFromPitch 0x2926d795: the hit's pitch in degrees (its absolute value with UseSameValuesForPitchUpAndDown) picks the two
    PitchEntries around it (the nearest at or below, the nearest at or above), lerps Speed, PitchOffset, FlightGravity, FlightDrag between them, and pitches
    by -(pitch + PitchOffset) clamped to +-90 (the sign of the hit's pitch with the flag).
  - FlybackModifiedDirectionImpactBiased 0x719da14d: BasePitch inside PitchMin .. PitchMax, eased toward the hit's pitch by 1 - cos(the overshoot) outside.
  The three speed kinds also give the flight's reach: twice the ground speed times the time to the top (v.y / |gravity|; 0.25 s for a launch that does not rise).
- RestoreDefaultGravityTime (+0xc8) when >= 0, else 1 (the distance kind: T).
- RetainPreviousVelocityOnRepeatedDamage (+0xf0) on a bot that is in BotStateFlung: the launch is lerped toward the state's velocity (+0xc0) by a factor
  between the node's +0x108 and +0x10c, by where the repeat count lies between its +0x100 and +0x104.
- The target bias 0x4af390 (the node's TargetBias +0xe0, the bot in the air, the reach + 2 m; 8 m without one): asked only without an impact point and
  direction (or with the impact's flag), and for a move whose def +0x2c9 is set. When it answers yes it gives a direction and the impact point is dropped.
  Then: a direction turns the launch to its yaw, keeping speed and pitch; a point aims the launch straight at it (params +0x44 = 1, the target's handle or
  the point in the params) when the launch's ground direction is within MaxRedirectToTargetAngle of the point's (always at 180 and above).
- The flight driver (params +0x78): 0 for a fly back that continues the synced reaction; else the packet's custom data 0x9af9d386, the node's FlightDriver
  (+0xac), the move's react class ([move +0x98] +0x24).
- FlyBackOverRailing with the behavior's +0x388 == 3: params +0x70 = the railing point's height over the bot + 0.25, in 0 .. 1.5; the behavior's +0x3b4 = 0.2.
- The state change, the behavior's phase (the function's fifth argument), 0x4b1810, the effect 0x4aeac0, the wall reaction 0x4aecf0 with
  WallHitReactionTypeHeavy, the launch and -|gravity|; the behavior's +0x3bc, +0x3c0, +0x3d4, +0x498 bit 7 for a slot type 0x26 or 0x1d, six flag bits
  (+0x370; the indices at 0x991f460) and a seventh for the node's +0x171.
- NOT ported (the port asks its env): the base direction 0x4afdd0, the target bias 0x4af390, the impact record's accessors, the wall reaction 0x4aecf0,
  0x4aeac0, 0x833490 (the params' fill from the bot's actor), 0x832ff0.

BotStateFlung itself is NOT ported. Its functions (vtable 0x53030f8; BotStateFlungLocal 0x534d6e8), sized from the disassembly, not read: OnEnter 0x8341b0
(324 instructions), vf28 the animation's start 0x834c40 (238), Update 0x835a70 (185), OnExit 0x833f80, vf7 0x833cf0, vf16 0x833d20; the local state's
OnEnter 0x835db0 (152), Update 0x8360e0 (394), vf11 0x836880, vf12 0x836a50 (365), vf17 0x8370f0, vf18 0x837100. The state's velocity is its +0xc0
(0x8333d0). The takes recorded with fight.spec hold the params at every OnEnter (`re_flung`: pre p rdx 0x100, post st, xf, mv): a replay of the ported
executor's params against them needs the node and the base direction of each entry, which the takes do not name.

What was read of BotStateFlung on the way (the disassembly of OnEnter 0x8341b0 and Update 0x835a70, once; nothing run, nothing ported):
- OnEnter copies the params' 0xa0 bytes to the state's +0x78 (state +0x78 + n = params + n: the velocity is +0xc0, which 0x8333d0 reads). It sets the
  mover's flags (+0x154, +0x77c) and three of its values (+0x5c8 -5.0, +0x5cc -2.5, +0x5d0 5.5); for a bot standing lower than the params' +0x70 (1.05
  without one) it lifts the mover's feet by the difference (0x350d190, 0x350d2f0); it sets the kHitDirection tag from the launch against the actor's
  forward (Back when they agree, else Front); the state's own hit pause for the params' +0x60 (0x342a450) and the bot's share of the damager's (0xaf6010);
  then the animation: the class of the params' +0x74 when set, requested with blend 0.05 (0 for a paused bot) through vf26, else 0x834830 (not read: by
  the place of the driver +0x78 in the params it is where the flight driver is chosen and a missing driver leaves the playing clip).
- Update: a paused bot only runs vf19. Else, when the local state (0x32e90c0) has its +0x150 flag clear, the bot is moved by the ANIMATION's root motion:
  the frame's root delta of the anim component (+0x538) on the actor's rows, through 0x145a970 unless the state's flags say otherwise, handed to vf21.
  This is the reading behind the host's stand-in for a continuing fly back without data (the synced clip carries the bot). Then 0x835830 and 0x8355f0
  (not read), and the actor's component 0xad97f70 is told whether the bot rises or falls (the state's +0xfc, the sign of the velocity's y).
- Where gravity and drag are applied was not found in these two; BotStateFlungLocal's Update 0x8360e0 and vf12 0x836a50 are the next to read. The bot's
  flight runs on its mover (a MoverStandard as the hero's, cache +0xf8): hosting BotStateFlung means hosting that mover for the bot.

### Round twenty-two: the generic hit reacts 0x4b1060, 0x4b5c70, 0x4b55e0, ported (2026-10-13)
What a bot plays when its synced reaction's start kept it out and it does not die. Ported whole in port/bot/generic_react.cpp (msm2::bot::GenericReactNearGround,
GenericHitReact, GenericAirReact, HitReactParamsInit, KnockUpParamsInit); tests/bot/genericreact_oracle.cpp runs the exe's beside them (3,000,000 cases, a
third each, 0 mismatches). Read from the disassembly.
- The choice (vf15 0x4a9080 at 0x4a9277, read; not run against the exe as a whole): after the failed start with "generic react on fail" and the empty re-pick,
  a bot whose Health is not dead (vf10) and has no +0x100 bit 1 skips the death animation and the generic death; then 0x4b1060(behavior, 1.0, 1) picks
  0x4b5c70 (yes) or 0x4b55e0 (no). A dead bot gets there only when both the death animation and the generic death answered no.
- 0x4b1060(behavior, limit, withVelocity), "the bot is within the limit of the ground". A limit below 0 (or NaN): 2 m for a WAMTarget (behavior +0x70) that
  is down (bit 2 of +0x108 / +0x10c), else 0.5 m. When the WAMTarget has an object of its own (its +0x70) that object's vf11(limit) answers. Else the
  mover's ground distance +0x6e0 (below 0 or NaN: no), plus, with withVelocity, this frame's fall: min(0, vertical velocity x the actor's +0x90 x the
  frame time 0xc10e6e8); at most the limit: yes.
- 0x4b5c70(behavior, slot, hit), the ground react: BotStateHitReactGame (class info 0x3f59c0; params 0x94 bytes, constructor 0x843850 on BotStateHitReact's
  0x32ff1d0; the fields are named in msm2/bot_react.h, kHp*). The fill 0x33002b0: the packet's direction block (0x32cf5c0, not ported), +0x4c the slot's
  +0x13c, the custom class 0x9af9d386 and HitPauseTime 0xa0fb18ac (a pause time above 0 or NaN zeroes the shake +0x68), flag 8 cleared for a slot hit type
  (+0x140) of 1 or 4. Then: the two-way tag bit off; level = the slot's +0x2a4; class React_Knockback, React_Knockdown at level 5. For a move with a
  synced damage application (0x4b0f80) or a slot +0x13c of 1 the direction is the unit vector from the damager to the bot on the ground plane, and, for
  a move without def +0x1f2 at level <= 3 on a WAMTarget that is not down, the class is the move's own react class ([move +0x98] +0x24) when it is not 0
  and the bot's graph has it. Flags +0x64: 8 for the own class or level <= 4; hit type 1: bit 0, the two-way tag bit on again, shake 1.0 at level <= 2;
  else level 0: 0x100 and shake 1.0; levels 1, 2: shake 1.0; above 2: 0x100. A slot type (+0x2a0) 0x78 runs the parry fill 0x843f40 (with the packet's
  CustomDamageHeroParry, a pause time and the data's +0x28: +0x84 bit 0, shake 0.1). The damager's handle, the state change, the behavior's phase 0,
  0x4b1810, the held object let go (behavior +0x498 bit 5, +0x7c), 0x4b1350, and the wall reaction: Heavy at levels 4, 5, 7, Light at 3, 6 and above 7.
- 0x4b55e0(behavior, slot, hit), the air react: BotStateKnockUp (class info 0x3f5ba0; params 0x8c bytes, constructor 0x847d70, the same state the
  BotReactKnockUpNodeDef executor 0x4b89b0 starts; kKp*) with the class 0x346fbd90 = React_AirDefault (it answers no and does nothing when the bot's graph
  lacks it; the hunter's has it: react_airdefault, 39 frames). PeakHeight 0.4 and TimeToPeak 0.2, both times one draw 0.85 + u 0.3; DescendHeight 0.4,
  TimeToDescend 0.45, TravelDistance 0.5, Drag 0; flags +0x88 |= 0xc, 0x40 for a move with +0xd0 bit 2, 0x80 with the config's 0x3eeea0. The direction:
  from the damager to the bot on the ground plane, normalized, the damager's forward when they stand on one spot (the packet's +0x208 without a damager);
  for a bot more than 0.1 m off the ground (mover +0x6dc) its x, z renormalized and y 0; when it is still zero, from the damager again. Phase 3, the wall
  reaction Light with its second member 0, six flag bits (+0x370; the indices at 0x991f460).
- Take: dev/enemyreact-3 frame 5260 is the one 0x4b5c70 call in the takes (fight.spec's rq_4b5c70 with re_hitreactgame's params on the same frame):
  React_Knockback, level 3, slot +0x13c 1, HitPauseTime 0.06, flags 0xd, shake 0, the two-way tag bit set, a unit direction with y 0. The port gives
  those 0x94 bytes for a slot hit type of 1 (tests/bot/genericreact_replay.cpp). The class crc 0x05032174 is crc32_name("BotStateHitReactGame").
  +5 .. +0x10 of the params as OnEnter gets them are the state change's own (a place), not the executor's. No take has a 0x4b55e0 call.
- BotStateHitReactGame itself is NOT ported. Read of it (pseudocode data/re/ida/decomp/843fe0.c only, not the disassembly): vf28 0x843fe0 first asks the
  bot's share of the damager's hit pause (0xaf6010), a bot that is then paused gets its blend (+0xa4) 0, the base's animation start is 0x33003a0 (not
  0x32f1e70, the death state's), and unless flags +0x64 has 0x4000 the clip is put at its SyncedAnimImpactEvent (0x5c8c0ec0) when that is after 0. Its
  functions: OnEnter 0x843cf0 (122 instructions), vf28 0x843fe0 (87), vf21 0x843ef0 (18), Update 0x3300690 (376), the base's start 0x33003a0, the fill
  0x3300360. BotStateKnockUp (OnEnter 0x8497e0, Update 0x849a60) is not ported either.
- The lifted bot's voice (the brief's question; install and one host run, no take read). ENM_NV_PAIN_LAUNCH_MASTER is a SoundEvent of the launcher's
  SYNCED guest clips, not of a generic react: aggro_react_comboc3_kickup_thug_a / _b / _shield at 0.678 / 0.709 / 0.697 s (clips of 1.6 / 1.37 / 1.63 s;
  the host's class react_knockup_attack). The host starts that clip. In tests/host/hit_audio_host's launcher case the bot's graph is requested at the HERO
  clip's time (0.400 s, then 0.4167 after one advance) and the manager's first time set for the guest moves it to 0.7000 s on the next frame; from there
  the clip's events come as they are passed (the graph reported one at 0.700 s on the next advance). The SoundEvent at 0.672 .. 0.709 s lies in the jump and is never crossed. So the
  reaction is started and the event is lost between the host's start time (OURS: `b.graph.request(guestClass, 0, hero.time)` in frame()'s join) and the
  manager's set. MSM2's "3 to 6 frames after the impact" fits a guest clip that stands at its own impact time through the hit pause and passes the event
  on its first advances; where MSM2's BotStateSyncedHitReact starts the clip (its OnEnter) is not read.


### Round twenty-three: BotStateSyncedHitReact's start and the guest clip's start time (2026-10-13)

OnEnter 0x888980 (581 lines of disassembly, read from `re/disasm.py -a`; not ported as a function, see below), in its order:
- the base's start 0x32e8060; the state's own words cleared (+0x78, +0xd0, +0xdc .. +0xe8, bits of +0xec / +0xed); the params (0x4c bytes) copied to
  +0x7c; the mover's flags by the params' kind (+0xbc: 2 calls the bot's vf +0x170 and sets mover +0x77c bit 17; 1 calls vf +0x168).
- the damager's manager (the params' handle +0xa0 -> its SyncedAnimManagerGame component 0xb87e080, kept when 0x36a0db0(manager, bot id, 4) allows the
  bot). With a manager: a params class of 0 is replaced by the manager's (0x369f1c0), then **Join 0x369d2e0(manager, actor, the bot's anim component)**.
- the bot's share of the hit pause: 0xaf6010(damager, bot id) (round nineteen).
- the blend of the request: 0 when the bot is paused (0x342a180, which the share just made true); else, with the params' byte +0x3c and a manager, from
  0x36a0090(manager, bot id) (1e30: -1; <= 0: 0; else min(that, 0.25) over 0x28d29a0 of the playing and the new instance); else -1.
- the params' direction tag (+0x38) as graph tag 0x4548da6 (kDirection), then **the class request 0x889450 -> BotStateBase vf26 0x32e8b20 ->
  AnimGraph_Request(component, class, 0, blend)**: from the clip's start, no start time.
- **Start 0x369cc80(manager, bot id)** (after 0x351f9a0 and, for a manager request kind 1, 0x35206b0): the guest's clip ranges, and with the hero started
  **ClampGuestTime 0x36a2140**: the guest's layer time = min(its clip's length, Retime(the hero's layer time, the hero's start offset, the guest's)). With
  two participants each start offset is its clip's SyncedAnimImpactEvent time (ClipRanges). Both are port/syncanim's (syncanim_participants_oracle:
  1,218,734 checks, 0 mismatches).
- after the Start: a layer time past the clip's event 0xc6dd865e fills +0xe4 / +0xe8 and a flag bit from that event's object; +0xd4 is the clip's range
  of 0x10bcee35 (-1 without); two queued callbacks unless the bot's vf +0x50 object says no. Not hosted.

What the takes show [run: scratch readers on sam_solve's manager records, pre-solve]:
- At every guest start the guest's clip time is that Retime: bit-equal in 33 of 35 starts (dev/hitaudio-1, -2, -3, jumptoair-1); one is 1 ulp off
  (hitaudio-1 6759), one guest without start offsets differs (jumptoair-1 10268, not a hit reaction).
- The guest's record first shows the time on the frame AFTER the impact's (the start is after that frame's solve) and holds it through the hit pause.
  The lifted enemies: hitaudio-1 5340 (hero 0.2000 s, guest 0.6667 s, held 5 solves, 0.6834 at 5346, ENM_NV_PAIN_LAUNCH_MASTER and
  Stop_ENM_NV_PAIN_SONIC_LOOP_MASTER posted at 5346, +6), hitaudio-2 7096 (0.4000 / 0.6667, voice at 7102, +6) and 8343 (0.4000 / 0.6667, voice 8346, +3).
- MSM2's hero clip stands exactly on its impact time on the impact's frame in 18 of the 19 hit-reaction starts of hitaudio-1 / -2 (also where the frame's
  step is 0.04 s: 8342 0.3865 -> 8343 0.4000), so the guest's clip starts on its own impact time. Which function stops the hero's clip there is not read.
- The pair's travel in a ground combo (hitaudio-1 5108 .. 5198, along the hero's facing at 5108): the guest 0.91, 1.13, 1.55, 2.53 m ahead, the hero 0.2,
  0.95, 1.62 m: each hit moves the enemy away and the hero follows.

BotStateKnockUp after a synced reaction keeps the playing clip [read, takes]: the executor 0x4b89b0 runs the continue test 0x4b1b70 first (0x4b8a57); when
true it sets the params' flags bit 0 (+0x88), copies the synced state's +0xdc to params +0x6c and takes the playing instance's class as the params' class
(0x32e9060 -> the instance -> its class). BotStateKnockUp's OnEnter 0x8484f0 (0x8487d8): without bit 0 it requests the class (vf26, blend params +0x84)
and sets the clip's start time (the clip's 0x5c8c0ec0 event when > 0, then params +0x80 when > 0); with bit 0 it only takes the playing instance's handle
(+0x60). dev/enemyreact-2's nine re_knockup records after a synced reaction all have bit 0 (flags 0x0b, 0x0d, 0x4d) and the reaction's own class (the
launcher's: 0x71203efc React_KnockUp_Attack, peak 3.0, time to peak 0.54 .. 0.68).

The guest clips whose SoundEvent lies within two frames after their SyncedAnimImpactEvent (the window the host's old start could pass; a scan of the
hunter's baked reaction classes on the bot graph, 772 SoundEvents, 52 such, removed after the run), the in-scope ones: React_KnockUp_Attack (launch voice
+0.012 s), React_Ground_To_Air_Attack (+0.004), React_Combo_Air_1 (+0.010), React_Combo_Air_3 (+0.009), React_BackAttack (+0.001), React_WebStrike_Air
(+0.000), React_Combo_Ender_Railing_v1 (+0.013), React_Combo_Ground_1's 0.5333 s variant (+0.029), React_Combo_Wall_1 / _2 and _Railing_1 .. 3 (+0.027 ..
0.033), React_Combo_Ender_Wall_v1 (+0.021), React_WebStrike(_Ground) (+0.02), React_Knockback's six clips (+0.011 .. 0.021). Only pairs whose two impact
times differ were hit by the old jump (the launcher 0.4000 / 0.2000 against 0.6667; Combo_Ground_1 0.3021 against 0.3000 / 0.3393 / 0.5333;
Combo_Ground_2 0.3000 against 0.3349 / 0.3589); a pair with equal times started right by accident.

The generic react on the host (round twenty-three, tests/host/webthrow_host.cpp): reached only by a ground move's hit the rig gives the bot host on a ped
the real launcher lifted; the air react starts above 1 m (the host's WAMTarget ground flag is kept within 1 m, wam.cpp PedTargetFlags), so the ground
generic react (0x4b5c70 through GenericReact, which needs "near the ground" within the same 1 m) is not reachable on the host as built. No input of the
hero's reaches either: his picker starts air moves at a lifted ped and the launcher outlasts the lift.


### Round twenty-four: BotStateKnockUp, ported (2026-10-13)

BotStateKnockUp (vtable 0x5303538, class info 0x3f5ba0; the state the knock up node's executor 0x4b89b0 and the generic air react 0x4b55e0 start) is
ported in port/bot/knock_up.cpp (msm2::bot::KnockUpEnter, KnockUpPlan, KnockUpAim, KnockUpPhase, KnockUpMotion, KnockUpRate, KnockUpUpdate) and its
executor in port/bot/knock_up_node.cpp (KnockUpNode); tests/bot/knockup_oracle.cpp and knockupnode_oracle.cpp run the exe's functions beside them.
Read from the disassembly (`re/disasm.py -a`), not from pseudocode. The state's fields are named in msm2/bot_react.h (kKu*, kKp*).

Its vtable: vf2 0x8484f0 OnEnter, vf4 0x848ff0 OnExit, vf5 0x848470, vf7 0x848440 ("over": phase 3), vf8 0x848450 (with flag bit 0 never "the
instance is gone"; else BotStateBase's), vf10 0x8497e0 Update, vf11 0x8498c0, vf28 0x847f00 (the flight's plan). The components it uses, by their
class infos: BotStateKnockUpCommunicator 0xae3caf0 (added to the actor at the entry, vtable 0x5365660), AirCombatMotion 0xb215ce0,
AirLauncherDamageModifier 0xad93410, CeilingCushioner 0xae90720 (added by 0xafa480, removed by 0xafa4a0), FloatInAirReactMarker 0xad97e60,
ActorApplyShader 0xae88ed0, the WAMTarget 0xb2173d0.

**The params** (0x8c bytes, state +0x78 + n): +0x24 the damager, +0x2c a shader target, +0x34 the class requested when the descent begins, +0x38 the
class, +0x3c the damage hash, +0x40 the travel's direction, +0x4c a push velocity, +0x58 PeakHeight, +0x5c TimeToPeak, +0x60 DescendHeight, +0x64
TimeToDescend, +0x68 TravelDistance (-1: none), +0x6c the height already risen, +0x70 -|Drag|, +0x74 / +0x78 the pull's rates, +0x7c its time,
+0x80 the clip's start time, +0x84 the request's blend, +0x88 and +0x89 the flags (the header lists every bit).

**OnEnter 0x8484f0**, in its order: BotStateBase's entry; the params copied; the velocities zeroed; the bot's place kept (+0x154); the
AirCombatMotion's handle (+0x114) and its +0xe4 set; the CeilingCushioner added; a params direction of zero becomes the actor's backward; an
AirLauncherDamageModifier's +0x64 replaces TimeToDescend; the communicator added (its +0x60 value set to 1, its handle in +0x110); **the WAMTarget's
+0x10c |= 8 (0xfdd410(target, 8)) and its graph tags set again (0xfde140)**; the graph tag kHitDirection: Back when the travel is along the actor's
forward (dot > 0), else Front; then the clip: without flag bit 0 the class is requested (vf26, blend params +0x84) and the clip put at its
SyncedAnimImpactEvent when that is above 0 and at params +0x80 when that is above 0; with bit 0 only the playing instance's handle is taken. The
bot's share of the damager's hit pause (0xaf6010). The facing (+0x148): the actor's forward (params +0x89 bit 1), else 0x32cf230 of the direction
and the instance, else against the direction on the ground plane. The hit react component is told the damager. The mover: vf46(0) of [cache +0x98],
+0x77c |= 0x22000, +0x154 = (+0x154 & ~0x13c00) | 0x10. **A rise the bot already made** (params +0x6c > 0, below PeakHeight): the same parabola
(g = -2 h / T^2) is entered where it has risen that far: the time (sqrt(2 g risen + v0^2) - v0) / g comes off TimeToPeak and the height off
PeakHeight. Then vf28 (the plan), the peak event's time (+0x120: the clip's event 0x4ca735f3; without it now + (end - now) x up / (up + down)),
the ActorApplyShader message (a shader target with its high word below 0), 0xf6cc40(actor, 0x8000) for +0x89 bit 4, phase 0, the communicator's
point, 0xa27300, the handle of what the mover stands on (+0x11c), 0x3514e50(mover, -10, -10, 4 pi) unless +0x89 bit 5, mover +0x154 bit 23 for
+0x89 bit 2 (else 0x351f9a0 with the damager for bit 3), the message 0x4584b172 for bit 6.

**vf28 0x847f00, the plan**: time left up +0x124 = max(TimeToPeak, 0.033), down +0x128 = max(TimeToDescend, 0.033) (the modifier's again); gravity up
+0x12c = -2 PeakHeight / up^2, down +0x130 = -2 |DescendHeight| / down^2; the vertical velocity +0x138 = 2 PeakHeight / up. For a TravelDistance of
0 or more: without flag bits 1 and 2 the clip's root travel over up + down (0x28cbd60 from the clip's time, times the actor's scale; its ground
length with flag bit 3, else its length) gives the scale +0x134 = TravelDistance / that travel when the clip travels more than 1e-4; when +0x134
stays 0 the velocity +0x13c is the direction times TravelDistance / (up + down), or under a drag d: TravelDistance d / (exp(d (up + down)) - 1); its y
only without flag bit 3.

**The phase 0x84a6b0** (+0x104, a value of 0x3676910 with the one before and its time): 0 the rise, 1 the rise while the hero comes for the bot, 2
the descent, 3 over. With flag bit 4 a damager time 0xae1dd0(actor, damager) below 0 ends it (3). 0 -> 1 when the communicator's +0x4c is 2 or 3;
1 -> 0 when it is 4 (2 when no time is left); 0 or 1 -> 2 when the time to the peak is out (the communicator's point is cleared). On the first
frame of 2 (the value's changed bit) the class of params +0x34 is requested (blend -1) and, for a looping instance, put at a drawn place. 2 -> 3
when the time of the descent is out, **or the mover's +0x6dc is above 0: the mover is on the ground**. +0x6dc is a clock, not a height (rounds
twenty-one and twenty-two called it "the ground distance"): in dev/enemyreact-2 it is 17.42 on the knock up's first frame (seconds on the ground),
-0.017 on the next and 0.0167 lower every frame of the flight (seconds in the air, negative). The mover's height above the ground is its +0x6e0,
and +0x440 holds the same value (0.37, 0.52, 0.67 .. 2.97 m in that flight). So 0x4b55e0's test `!(0.1 >= mover +0x6dc)` (round twenty-two) is "the
bot has stood on the ground for more than 0.1 s", not "is more than 0.1 m off it".

**The motion 0x849a60**: in phase 1, when the communicator's +0x58 (the time the hero still needs) is more than the rise has left, the rise is
planned again from here: PeakHeight = vy x left / 2 (what the parabola still rises), TimeToPeak = min(2.5 x max(event + 0.33 (end - event) - now, 0),
that time) when above 0.033, no travel. The step: in phases 0 and 1 min(left, dt) with the rise's gravity; in 2 dt x (1 + s) / 2 with s =
clamp((0x2daf300(0x9f97420, 0xb) - 0.2) x 3.33, 0, 1) and the descent's gravity (0 while the actor has a FloatInAirReactMarker with +0x48). The
height: (v + v') / 2 x step with v' = v + g step; or, with flag bit 6 and an AirCombatMotion that answers (0xfaa950), its height (flag bit 3 is then
set and vy = that / dt). The travel: with a root scale the clip's ground travel of the frame (anim +0x538 block, times the actor's scale) along the
direction: velocity = length / dt x scale x direction (y 0 with flag bit 3); then the velocity moves the bot, under a drag by v (exp(d dt) - 1) / d
with v scaled by exp(d dt). The facing is turned by the frame's root rotation unless +0x89 bit 1. Flag bit 7: the height step is never negative.
The push (params +0x4c): capped at 20 m/s, decayed toward zero at -8 /s (0x3113b60), the frame moves by the mean of its two ends. The pull (+0x89
bit 0): while the communicator's +0x4c is 2 or 3 the height to the damager (+0x164) is measured; each frame ExpDecay(0, height, rate, dt) of it is
added and taken off, the rate lerped between params +0x74 and +0x78 by the pull's time. A CeilingCushioner changes the step (0xafa230). The
actor's 0x3520520 / 0x351fd90 by the squared speed against 4. The step is handed to vf21 with the facing. **The landing**: with the mover's
velocity (vf16) falling and the mover on the ground (+0x6dc above 0), or its fall of the frame larger than its height |+0x440|: the message 0x46ec60fc (with the mover's +0x400) and the
state's impact 0x849190(state, what the mover touches (+0x40c, else the carrier's), up, velocity, mover +0x420); 0x849190 is also called in the
air for a touched object at a squared speed above 1. 0x849190 is not read.

**The rate 0x8494b0** (the clip's, 0.5 .. 2): with flag bit 1 the clip reaches its peak event when the rise ends ((event - now) / left; held in phase 1
it aims a third past the event rather than run below 0.4) and its end when the descent ends; flag bit 5 caps it by the damager's time; in phase 2
it is capped so the clip does not end before the descent.

**Update 0x8497e0**: a hit-paused bot (0x342a180) only runs vf19(dt, 1); else the phase, the motion, the rate, the communicator's point 0x8496e0
(in phases 0 and 1: the bot's place plus half the velocity times the time left, with +0x5c set: where the bot will be at the top).

**OnExit 0x848ff0** (read, not ported): the loop instance is released (0x28cadb0), 0x351fd90, 0x3520050 for +0x89 bit 3; the communicator stays
with its value set to 2 when the next state is a BotStateKnockUp again with the same damage hash (+0x7c) and its +0x4c is not 4, else it is removed;
0xf6c950(actor, 0x8000) for bit 4; the AirCombatMotion's handle dropped, the CeilingCushioner removed (0xafa4a0), the mover's vf45, +0x77c &=
~0x22000, +0x154 bit 4 off and bit 16 on; vf13 of [cache +0x98] unless +0x89 bit 5. vf11 0x8498c0 (read, not ported): a bot whose mover stood on a
moving object (+0x11c) has its velocity, facing and direction taken to the world once.

**The WAMTarget's "knocked up" bit** (the hero's jump to an air target asks 0xfdd430(actor, 8): +0x108 | +0x10c bit 3). Read and run on the takes:
- SET by BotStateKnockUp's OnEnter (0x84878f: 0xfdd410(target, 8), an OR into +0x10c), at every entry, for an actor that has a WAMTarget. That is
  the frame the knock up's executor changes the state: for a launcher the frame its synced reaction is continued by the knock up node, not the hit's.
- CLEARED by the bot's state change, not by the state: the state machine's callback 0x3282dc0 calls the bot's vf49 0x3e6d50(bot, the new state's
  class, its params), which calls 0xfddfa0(target): **+0x10c = 0** (every state's bits) and the graph tags again. It runs before the new state's
  OnEnter. So the bit is on exactly while the bot is in BotStateKnockUp (to and with the frame the state machine leaves it: phase 3 by the times,
  the landing's message, a new reaction); a knock up that follows a knock up clears and sets it in one change. Neither OnExit nor the phase clears it.
- +0x10c is the word of the CURRENT STATE's bits: BotStateSyncedHitReact's OnEnter sets 0x40 (0x888b1f), BotStateHitReactGame's sets its own
  (0x843d9a), four more states theirs (0x86a183, 0x878408, 0x87a13c, 0x8991e8, 0x8a0299). +0x108 is the lasting word (0x1000 on the ground, 0x800 in
  the air: the bot's own).
- dev/jumptoair-1 (jta_wt_set with the component's bytes before): 5870 set 0x40 with +0x10c 0 before (the launcher's synced reaction), **5879 set 8
  with +0x10c 0 before** (the 0x40 gone: the change cleared it), the test (8) true from 5880; 5944 set 0x40 with +0x10c 0 before (the next hit's
  synced reaction: the 8 gone), 5947 set 8, and so on at 5970 / 5981, 5998 / 6002; 6081 set 4 (the bot down). +0x108 goes 0x243000 -> 0x240800 by 5944
  (off the ground). The hero's JumpToAirTarget starts at 5901, 22 frames after the bit.

**The executor 0x4b89b0** (BotReactKnockUpNodeDef; 602 lines): the params' constructor; the damager's handle; the class = the node's +0xb4; flag bit 6
for a move with +0xd0 bit 2; the continue test 0x4b1b70 (the node's +0x88): flag bit 0, params +0x6c = the synced state's +0xdc, the class = the
synced state's playing instance's; the node's values (the header lists the fields); one draw u: PeakHeight x (1 + lerp(+0xe0, +0xe4, u)),
TimeToPeak x (1 + lerp(+0xe8, +0xec, u)); a TravelDistance of 0 or more and below the node's +0xf8, for a packet with KineticMultiplier, is lerped
to +0xf8 by the multiplier (0 .. 1); without flag bit 0 and without a class the move's react class. The direction: the base direction 0x4afdd0 by the
node's BaseDirectionType; the hit react's impact direction replaces it when it is not zero (when it is zero and the node's +0x113 is set, the bot's
velocity becomes the push); a direction still zero: from the damager to the bot on the ground plane. Flag bit 7 from the config's 0x3eeea0. The
node's +0x110: the playing clip is interrupted (0x2991bd0, 0x28caf40, the message 0xae5b1092), +0x89 bit 1 is set and the start time is the playing
clip's time. +0x89 bit 4 for the node's +0x114 or a slot type 0x4e. The state change, the behavior's phase 3, 0x4b1810, 0x4b25a0(the node's +0x140),
0x4b1350, the effect 0x4aeac0, the wall reaction (Heavy for a travel of 4 m or more, else Light with its second member off), six flag bits.

What the takes show of BotStateKnockUp [run: tests/bot/knockup_replay.cpp on dev/enemyreact-2, -5, -7; 18 entries, 710 updates]:
- The launcher's knock up (class 0x71203efc React_KnockUp_Attack, flags 0x0b / +0x89 0x20): PeakHeight 3.00 in 0.52 .. 0.69 s (the node's time with its
  draw), DescendHeight 0.40 in 0.35 s, TravelDistance 1.25, risen 0.35 .. 0.37 (the synced clip's own rise; 0 when the knock up does not continue a
  synced reaction: flags 0x0a at enemyreact-5 3726): the state rises the remaining 2.63 m in 0.49 .. 0.64 s from a vertical velocity of 8.3 .. 11.2 m/s.
- An air combo hit on the lifted bot enters BotStateKnockUp again: class 0x16884cc6, flags 0x0d, PeakHeight 0 (up for 0.033 s), DescendHeight 0.25
  in 0.50 s, TravelDistance 1.50; and classes 0x1d3d3f95 / 0x6a3a0f03 with flags 0x4d (the AirCombatMotion gives the height; travel 1.0 / 2.5).
- Params +0x89 bit 7 is 0 or 1 from entry to entry (0xa0, 0x20): nothing writes it (the constructor keeps it), it is what the stack held.
- Every knock up of the takes that reaches phase 3 does so by the descent's time; none lands inside the state (the mover's clock stays below 0).
  The descent's step is the whole frame's in every frame (0x2daf300(0x9f97420, 0xb) at 0.5 or more).

### Round twenty-five: BotStateKnockUp hosted; who writes the communicator; BotStateHitReactGame's bit (2026-10-13)

**Who writes the BotStateKnockUpCommunicator's +0x4c and +0x58** [read: `re/ida.sh xrefs ae3caf0`, then the disassembly of each]. The component
(class info 0xae3caf0) has three setters of its own, next to BotStateKnockUp's code; its state +0x4c is a value of 0x3676910 (the value, the one
before, the time of the set):
- 0x848f50(communicator, edx: a handle, xmm2: a time): only when the state is 0, 1 or 2: state = 2, +0x58 = the time, +0x48 = the handle.
- 0x848f20(communicator): state = 3, +0x58 = 0.
- 0x848ef0(communicator): state = 4, +0x58 = -1e30 (0xf149f2ca).
Their callers are all on the hero's side (0x12xxxxx), none on the bot's:
- 0x848f50: HeroStateJumpToAirTarget's vf15 0x1241650 alone (an event handler: it reads the event's field Rate 0xef7cff89 as the hero clip's rate,
  0x28ce590, and its field Time 0x5f0458f5, default -1; with a Time and a target (+0x108) it finds or adds the communicator on the target's actor,
  0x28a42c0, and calls 0x848f50(communicator, the hero's handle of 0x29ba730, that Time)).
- 0x848f20: 0x1225670 (0x1225f12) and 0x1242f30 (0x12434b4), both with the class info in hand.
- 0x848ef0: HeroStateJumpToAirTarget's vf13 0x1241580 (its deactivate, unless the next state IsA 0xb23ada0), 0x12439e0, 0x1244da0, 0x1225050.
- The class info is also read in TP_Valid 0xfb51d0, TP_Score 0xfb57e0, 0x1242c70 and BotStateKnockUp's own 0x847bd0 / 0x8484f0. These and 0x1225670,
  0x1242f30, 0x12439e0, 0x1244da0 are NOT read beyond the call sites: what the hero's side does with the bot's point (+0x5c, +0x6c) is theirs.
So the bot's side only reads the two fields (the phase 0x84a6b0, the motion 0x849a60); the hero's jump writes them: 2 with the time he still needs
when his clip's event fires, 3 (time 0) and 4 (time -1e30) from his state's other functions.

**BotStateHitReactGame's OnEnter 0x843cf0** [read to 0x843e34 only]: the hit react component (0xadf08f0): 0x69cb80(c, 0x69acb0(c), 1) and
0x69caf0(c, the damager of params +0x7c); **0xfdd410(the WAMTarget, 0x40) at 0x843d9a**: bit 6, the same bit BotStateSyncedHitReact's OnEnter sets;
state +0xd0 = 0; BotStateHitReact's OnEnter 0x32ffac0; +0xd4 = params +0x7c, +0xe8 = -1.0 (f64), +0xe0 = params +0x88; for params +0x90 the abort
event of params +0x8c is registered (the event base 0xbedf127a is refused with a message). The rest of the state is not read.

**The hosting** (gta/plugin/src/msm2host/enemy.cpp; docs/log/claude-yankport.md "Round twenty-five" has the list of the host's own answers):
the knock up node's start runs KnockUpNode, the bot enters with KnockUpEnter and every frame runs KnockUpUpdate on the state's image; the mover's
Move places the ped; GTA's ragdoll takes it when the state is over (phase 3) or calls its impact. On the rig the launcher's flight follows
dev/enemyreact-2's 3752 .. 3792 within 0.0083 m a frame (the host's synced clip leaves the ped 0.362 m up at the release, the take's 0.370).
What the take dev/knockupenv-2 adds [run: bot_knockup_replay]: 8 entries and 275 Updates replayed with 0xfaa950's recorded answer, none set apart: in
67 Updates the AirCombatMotion is asked (flag bit 6 with a handle) and answers yes in 60, its height step 0 in most. Its 6 calls of the impact
0x849190 are all in the air, in the launchers' descents (3539 / 3540, 5270 / 5271, 6627 / 6628; the mover's clock is below 0): a touched object at
speed, not a landing. At 3539 / 3540 the bot moves 0.1 m a frame instead of 0.022 and the state goes on (its Updates of 3541 and 3542 follow). No knock up of any take
lands inside the state.

### Round twenty-six: BotStateHitReactGame, ported; what the takes hold of BotStateWallFlop (2026-10-13)

**BotStateHitReactGame** (vtable 0x5303418, 0xf8 bytes; port/bot/hit_react.cpp, the offsets' names in port/include/msm2/bot_react.h kHr* / kHp*)
[read whole from the disassembly; run: bot_hitreact_oracle, bot_hitreact_replay]. The class adds little to its base BotStateHitReact: its own are
OnEnter 0x843cf0, vf28 0x843fe0, vf31 0x843960, vf21 0x843ef0, vf7 0x843c20, vf12 0x8441b0, vf4 0x844150; Update 0x3300690, the base OnEnter
0x32ffac0, 0x33003a0, vf12's 0x3300e00, vf7's 0x32ff8a0, OnExit 0x32ff920, vf29 0x3300480, vf30 0x32ff3e0 are the base's.
- What it is, in plain words: the bot plays ONE clip (the params' class) from its start or from its SyncedAnimImpactEvent and is moved by that
  clip's root motion until the clip is over. Nothing in the state flies, falls or sticks. The takes' three kinds (13 entries): React_Knockback
  from the generic react 0x4b5c70 (level 3, flags 0xd, hit pause 0.06 s so blend 0: a 2.667 s or 3.0 s clip, left after 2.3 .. 2.7 s or cut by the
  next hit after 28 frames), and react_webstrike_incoming 0x1827be3b / react_webyank_incoming 0x282c691e (level 0, flags 0x10c, blend 1.0: the
  bot braces while the hero's web strike or yank is on its way: 0.5 .. 0.6 s clips, left after 9 .. 30 frames when the strike lands).
- OnEnter 0x843cf0: the actor's HitReactGame is told (0x69cb80, 0x69caf0 with the damager); **the WAMTarget's +0x10c gets bit 6 (0x40)**;
  +0xd0 = 0; the base's OnEnter; then +0xd4 = the damager's handle, +0xe8 = -1.0, +0xe0 = params +0x88; with params +0x90 the abort event
  (params +0x8c) is registered with the handler 0x843bb0 (EventBase is refused with a message); 0xa27300(actor, the damager); +0xf0 bit 0 =
  params +0x84 bit 1, and with it the mover manager's vf46(0).
- The base's OnEnter 0x32ffac0: BotStateBase's; +0x78 = 0; +0xa0 / +0xa1 = flag bits 7 / 15; the blend +0xa4 = params +0x68; +0xc4 = 0x351feb0.
  Without the anim component it returns here; then the direction block's tags (0x32ceed0); without [cache +0xe8] it returns; its vf10(the level);
  the anim's Distance = params +0x58; **vf28**; +0x98 = the anim's kHitDirection tag; the direction to +0x84; +0x9e / +0x9f = bits 4 / 6;
  +0xc8 = params +0x54; the facing's turn (with an instance: bit 9 away from the direction, else bit 8 to it, 0x32cf790; else bit 0 by the tag,
  0x32cf730); +0xb0 / +0xb4 = params +0x74 / +0x78; with an instance: the start time (params +0x6c above 0: 0x32564a0, 0x28ce660), the rate
  ((length - start) / params +0x70 for a play time above 0, else +0x68 / +0xb0 for a +0xb0 above 0; within -20 .. 20; a quotient that is not
  finite sets nothing), +0xa8 / +0xac the clip's AllowEarlyTransitionEvent / AnimReReactEvent (the length without one); +0xa2 = +0x9d = 0,
  +0x90 = +0x94 = 1; the travel's scale +0x94: for a Distance that is not <= 0, max(0, (Distance - whole + part) / part) with whole the clip's
  ground travel from now to its AnimScaleTranslationToDistanceEndMarkerEvent and part the share of it inside the scale window (both times the
  actor's scale; only for a part above 0), else params +0x5c when it is not 1; 0x28cb150; +0x9c = bit 12; without bit 3 the mover's +0x154 loses
  bits 10 .. 12 (and without a mover the entry ENDS here); **vf31**; bit 10: [cache +0x78] vf71(-1); +0xbc = the bot's height; bit 6:
  0x32cfef0([cache +0x130]); the mover's +0x154 loses bit 16, +0x77c gets bit 28; bit 11 and 0x336d760: an AnimArcFollower is added (+0x7c);
  a hit pause time above 0: 0x342a450 with the shake 0.05 x the direction on the ground (+0x80); +0xb8 = 0; the message
  BotStateHitReactStartEvent.
- vf28 0x843fe0, the animation's start: the bot's share of the hit pause of the damager in +0xd4, which at this point still holds the damager
  of the state's LAST use (OnEnter writes it after the base); the blend: max(blend, 0.01) for params +0x84 bit 0 (a parried hit), else 0 for a
  bot that is hit-paused or a hit pause time that is not <= 0; the base's 0x33003a0: with flag bit 14 the playing instance is taken with its
  markers (0x32e9220), else vf26 requests the custom class (params +0x44, when not 0), then the class (+0x48), then with bit 2 React_Knockback,
  each only while no instance has started (handle <= 0); without bit 14 the clip is put at its SyncedAnimImpactEvent (above 0); a play time
  (params +0x70) above 0 and not >= the clip's length sets the rate 1 and +0xd0 (the state's end); 0x3b5fd0; +0xdc = the clip's
  ReactBreakoutAvailableEvent.
- The markers 0x32e9220 (and inside vf26): +0x64 / +0x68 = the clip's AnimScaleTranslationOnEvent (0 without) / OffEvent (the length without),
  +0x6c / +0x70 = AnimScaleRotationOnEvent / OffEvent the same way.
- vf31 0x843960 (the entry's shove; its params argument is not used): d = the playing clip's whole root travel (0x28cbf10(-1)), normalized (left
  raw when its largest component is not above 0); the mover manager ([cache +0x98]) +0xd98 goes to 1.2 times itself (+0xd9c = +0xda0, +0xda4 =
  4.0, +0xdac = 0; skipped when the value and the 4.0 are there already), +0xc0 keeps the old value; 0x29ba9f0; 0x350d190(manager, (0.2 dx,
  0.2 x old +0xd98 + 0.2 dy, 0.2 dz), 0, 0.25, 1, 0). What +0xd98 and 0x350d190 are in the bot's mover manager is NOT read (0x350d190 is the
  function the hero's side calls HeroMoverManager_LiftFeet).
- Update 0x3300690: a hit-paused bot: vf21((0, 0, 0), the actor's forward, dt) and nothing else (the clock stands). Else +0xb8 += dt; for a
  +0xb4 above 0, once the clip's time is at or past +0x68, the rate becomes (length - +0x68) / +0xb4 (1 when nothing is left); "in the window"
  (0x32e8ec0): no window (+0x64 -1 and +0x68 1e30), no instance, or +0x64 < time and not time >= +0x68; the frame's root translation (anim
  +0x54c) times the actor's scale, inside the window times +0x94 (x, z) and +0x90 (y), turned by the actor's rows over their scales; or, with an
  AnimArcFollower (+0x7c), its 0x336d540; with +0x9e inside the window the step becomes its ground length along the hit direction (+0x84; for a
  direction shorter than 1e-15 squared: (length, 0, 0)); the facing = the actor's forward row turned by the frame's root rotation (0x31297d0),
  and with +0x9c through 0x28c8f30 toward the bot's target point (0x32d6d60, kind 6) between +0x6c and +0x70; vf21(step, or zero with +0xa0,
  facing, dt, 1) = BotStateBase's 0x32e85d0; with +0xa1: 0x3520520(actor, +0xc4, plus 0.01 inside the window).
- vf12 0x8441b0 (after the Update): +0xa2 = (delay +0xe0 + abort time +0xe8 >= the clock 0xc10e6e0) once the abort event came (its handler
  0x843bb0 writes the clock to +0xe8 once); the base's 0x3300e00: +0xa2 = (clip time >= +0xa8) when +0xa8 is not -1; at +0xac (not -1), once:
  0x28cba40(anim, 0) and [cache +0xe8] vf11() (the re-react: a new hit may restart the reaction); a push count above 0 (+0xc8): vf29 0x3300480
  (the bot pushes the bots it runs into: read in passing, not ported).
- vf7 0x843c20, "over": the play time +0xd0 is out (now - start >= it), or [cache +0xd8]'s +0x48 object says so, or +0xa2 or +0x78, or
  BotStateBase's vf7 0x32e81e0 (no anim or no instance: over; else 0x28cb900(anim, max(instance +0x41c, 0), instance +0x1e): the clip is over).
  Who writes +0x78 is not read.
- Not ported: vf26 0x32e8b20 (the class request and what it does to the playing instance's tags 0xdeb9e3f / 0x33655333 first), vf21's
  0x32e85d0, OnExit 0x32ff920, vf4 0x844150 (the mover manager's vf45 for +0xf0 bit 0), vf29 0x3300480, vf30 0x32ff3e0, 0x32ceed0, 0x32cf790 /
  0x32cf730 (the facing's turns), the AnimArcFollower, 0x28c8f30.

**BotReactMeleeWallFlopNodeDef's executor 0x4b9ab0** [read whole, NOT ported]. Only for a behavior +0x388 of 1 or 3 (the bot's wall record;
else false). Params by 0x891ec0; class (params +0x24) = node +0x8c, and when that is 0 the move's react class ([move +0x98] +0x24); +0x28 =
node +0x9c; +0x2c = the handle of behavior +0x390 (the wall's object); +0x34 = behavior +0x3ac; +0x38 = behavior +0x38c; the wall point +0x3c
= behavior +0x394 (3 f32); its normal +0x48 = behavior +0x3a0; +0x54 .. +0x63 = 0 (velocity and gravity); +0x88 = 1; with node +0xa0: +0x6c =
max(0, the HitReactGame's config (0x69ade0) +0x5c) and +0x80 = its +0x60, else +0x6c = 0. SetState(BotStateWallFlop, class 0x3f6500); the
reaction's phase 0x13; 0x4b1810, 0x4b25a0(behavior, 1), 0x4b1350; with node +0xa0 a WallHitReactionTypeHeavy through 0x4aecf0 and behavior
+0x3bc = 0. True.

**BotStateWallFlop in the takes** [run: fight.spec's re_wallflop / ru_wallflop; the state's functions NOT read]. dev/enemyreact-2, -3, -5 .. -8
hold 35 entries and 2,153 Updates (kill-2 one entry). The Update 0x894a30 dispatches on the phase +0x78 (a value of 0x3676910): 0 -> 0x894d30,
1 -> 0x895380, 3 -> vf18 and, when 0x32e8dc0 says so, +0x1f0 bit 1 and phase 4; then 0x891f90 and 0x893080(state, 0). OnEnter 0x892850 (433
instructions) calls 0x893080 and 0x893ce0 and sets the tags kDirection (North / South) and kElevation (Stand / Flying).
- The class it plays is the params' (+0x24): 29 of 35 are the wall combo's own synced reaction class again (React_Combo_Wall_1 / _2 / _3 7 / 8 /
  7, React_Combo_Railing_1 / _2 / _3 4 / 2 / 1: the node's class is 0, so the move's react class), 6 are React_Knockback_WallHit (3) /
  _WallHitLight (3) (bots knocked or thrown at a wall: not this executor's; which entry has which class was not tabulated).
- With a velocity of 0 in the params (32 entries: the wall punches): the wall point is 0.4 .. 2.2 m from the bot on the ground plane and 0.9 ..
  1.6 m above its feet. Phase 0 lasts 1 .. 14 frames (13 for 2 m: the bot is carried to the wall; over the whole state it ends 0.1 .. 1.8 m
  from where it was, at the same height); phase 1 (on the wall) lasts until the next hit of the combo takes the bot (9 .. 27 frames; the hits
  come about 30 frames apart) or, after the last hit, 71 .. 139 frames (1.2 .. 2.3 s); 7 of those show a phase 4 of 1 .. 3 frames before the
  state is left. Phases 2 and 3 are in no Update's record.
- With a velocity (3 entries: 7, 16 and 22 m/s, gravity -9.2 / -9.8, +0x6c 20 / 30 / 30): one is left after its first frame; the other two have
  phase 0 for 2 frames and phase 1 for 28 and 29 frames, the bot 0.6 and 0.2 m lower at the end.
- The web shooter's wall reaction (port/botstate/, BotStateWebImpact's wall kind 0x13 "WallFlop" 0x4c0860 of the react graph's watch list) is
  another class: it is the WATCH that sends a webbed bot's reaction on when the bot's trajectory check finds a wall; BotStateWallFlop is the
  state a wall flop NODE's executor (0x4b9ab0) or a wall hit (0x4aecf0's reaction types) puts the bot in. They meet in the reaction phase 0x13
  that 0x4b9ab0 sets; whether the watch's own continuation ends in 0x4b9ab0 is not read.

### Round twenty-eight: BotStateWallFlop's OnEnter (2026-10-13)
[read whole: re/disasm.py -a 0x892850, 433 instructions; run: tests/bot/wallflop_oracle.cpp (1,000,000 cases, 0 mismatches), wallflop_replay.cpp (35 entries of the six takes, 0 not explained)]

**OnEnter 0x892850** (BotStateWallFlop::vf2; rcx the state, rdx the params 0x90 bytes from 0x4b9ab0; state 0x1f8 bytes; no result). Pointers it follows in the state:
+0x18 the actor ([actor] its transform: +0x20 / 0x24 / 0x28 the forward row, +0x78 its scale; +8 u16 / +0xc u32 the id; +0x88 u16 a count), +0x40 the
component cache ([+0x50] the anim, [+0x98] the mover manager, [+0xe8] the hit react holder, [+0xf8] the mover). In order:
1. `0x32e8060(state, params)` (BotStateBase's OnEnter; it writes the base's +0x7a and +0x80 among others: the entry changes both after it).
2. Copies: +0x84 = p+0x24 (the class), +0x88 = p+0x28, +0x8c (8) = p+0x2c, +0x94 = p+0x34, +0x98 = p+0x38, +0x138 (12) = p+0x3c (the point),
   +0x144 (12) = p+0x48 (the normal), +0x198 (12) = p+0x54 (the velocity), +0x9c = -|p+0x60| (and 0x7fffffff, xor 0x80000000), +0xa0 .. +0xb8 (7 dwords)
   = p+0x64 .. +0x7c, +0xbc = p+0x80, +0xc0 = p+0x88, +0x1ec = p+0x84. +0x1f0: bit 6 = p+0x8c bit 1, bit 4 = bit 0, then `and 0xd7` (bits 3 and 5
   cleared); +0x1f1 &= 0xfc.
3. The actor's forward f: xf = [actor]; null -> (0, 0, 1); else inv = scale > 0 ? 1 / scale : 0 (`vcomiss; jbe`: a NaN scale gives 0), f = inv * (+0x20, +0x24,
   +0x28). +0x1bc (12) = f. +0xc8 = 0; the 4x4 matrix +0xf8 .. +0x137 = the identity (diagonal 1.0f at +0xf8, +0x10c, +0x120, +0x134); +0xec (8), +0xf4, +0xd0 (8) = 0.
4. `0x28a8970(&state+0x98)` -> the wall's actor; with one: its transform [wall] (null: the 64 bytes at the exe's 0xa019980) is copied to +0xf8.
5. +0x1a4 (12) = +0x198 (12). The point (+0x138) through the matrix with the translation row -> +0x180 ((y m10 + x m00) + (z m20 + m30), ...); the normal
   (+0x144) through the 3x3 -> +0x18c ((x m00 + y m10) + z m20, ...). x', z' = +0x18c, +0x194; big = max(max(|z'|, 0), |x'|); big > 0 -> a = x'/big, b = z'/big,
   r = sqrt(b^2 + a^2), (x'', z'') = (a, b) / r; else (x', z'). +0x1b0 = x'', +0x1b4 = +0.0, +0x1b8 = z''.
6. Compares: |+0x1a4|, |+0x1a8|, |+0x1ac| each `ja` 1e-4 (0x52f7dd4): none above (a NaN is not above) -> +0x1f0 bit 0 = 1; +0x1f0 &= 0xfd; +0x1c8 = 0.
7. +0x80 = ((u16 [actor+8] & 0x7ff) << 20) | ([actor+0xc] & 0xfffff); +0x7a = (+0x7a & 0xf9) | 8.
8. `0x893080(state, 1)`: Mat4_InverseAffine 0x3117860 of +0xf8, then the velocity +0x1a4 -> +0x168 (3x3, x m00 + y m10 + z m20), and (dl set) the point +0x180 -> +0x138
   (with the translation row), the normal +0x18c -> +0x144, +0x198 -> +0x150, +0x1bc -> +0x15c, +0x1b0 -> +0x174 (3x3). Pure: no call but 0x3117860. Then +0x1f0 &= 0xfb.
9. The clip: anim = [cache +0x50] (0x32e9030); `0x28ce180(anim, &h, [+0x84], 0)` -> the handle h; `0x28b6720(0xba9da60, h)` -> the instance (null: skip to 11). With it:
   object = ([inst+4] & 0x2000000 || byte [inst+0x36c]) ? inst+0x58 : [inst+0x50]; `0x28f3b50(object, 0x4548da6, 0x3444af63)`; first = `0x28d7b40(inst, 0)`;
   `0x28f3b50(object, 0x4548da6, 0xa97bead5)`; second = `0x28d7b40(inst, 0)`; first != second -> forward g again (as 3, the no-transform z is 1.0f), dot =
   (g.y * +0x1b4 + g.x * +0x1b0) + g.z * +0x1b8; +0x1f0 bit 2 = (dot <= 0 or unordered) (`vcomiss; cmovbe`). Then `0x28cc150(anim, h)`.
10. The hit react component comp: [cache +0xe8] +0x1c through 0x29bd7b0, its vf9 class tested against 0xadf08f0 (0x29ba530); none: rbx = 0 and 0x69acb0 faults (read unchecked).
    value = 0x69acb0(comp) = [[comp +0x310] +0x84], or 0x4a5d0d0a with no config; `0x69cb80(comp, value, 1)`; `0x69cfd0(comp, &(+0x18c, +0x190, +0x194), 0)`;
    +0xc4 = the actor's id (as 7); `0x69ac80(comp)` -> the slot record; with one +0xc4 = [rec +0x298], +0xc8 = [rec +0x1cc].
11. The WAMTarget: actor +0x88 (u16) > 0 -> `0x29bd860(actor+0x80, 0xb2173d0)` else `0x29bea20(actor+0x58, 0xb2173d0)`; `0xfde140(target, 0)` (called even with null).
12. +0xc0 == 1: `0x28ce990(anim, 0x6341694, 0x4796a3f6)`; == 2: `... 0xeec9fb65` (the tag set on the anim).
13. mover = [cache +0xf8] (0x32e90c0, unchecked): +0x154 &= 0xfffec3ff, +0x77c |= 0x220f0; +0x1f0 &= 0x7f; +0x1e0 = [[cache +0x98] +0xd98] (0x32e90b0);
    `0xfdd360(actor, 0x40)` (the WAMTarget's +0x108 |= 0x40, created when missing); `0x893ce0(state)` (the clip's events and plan: writes +0x60, +0x1cc .. +0x1e8; NOT ported).
Real vs stub in the oracle: real = 0x891ec0 (with 0x3674cd0, 0x34d2b30), 0x892850's own code, 0x893080 (with 0x3117860), 0x32e9030, 0x32e90c0, 0x32e90b0, 0x69acb0, 0x307b620 (the class crc);
stub = 0x32e8060, 0x28a8970, 0x28ce180, 0x28b6720, 0x28f3b50, 0x28d7b40, 0x28cc150, 0x29bd7b0, 0x29ba530, 0x69cb80, 0x69cfd0, 0x69ac80, 0x29bd860, 0x29bea20, 0xfde140, 0x28ce990, 0xfdd360, 0x893ce0, 0x3f6500.
In the six takes (35 entries) the wall actor's matrix is always the identity (a world piece), the hit react slot is always there, and the instance's two tag states differ in 2 entries (the forward is against the wall: bit 2).

### Round twenty-nine: BotStateWallFlop's start and update (2026-10-13)
[read whole: re/disasm.py -a 0x893ce0 (347 lines, all chunks), with 0x28cbd60 / 0x28cbe50, 0x28cc1a0, 0x28cc750, 0x28d2480, 0x404400, 0x3676910, 0x31297d0, 0x28a5340; run: tests/bot/wallflop_oracle.cpp]

**The start 0x893ce0** (BotStateWallFlop's own function, called last by OnEnter; rcx the state `st`, no result; port: WallFlopStart in port/bot/wall_flop.cpp). What it
makes the bot do: it makes sure the class (`st +0x84`) plays on the bot's anim, reads the clip's own times from the entity config (when the bot has to be at the wall,
when it comes off it, and more), measures how far the bot is from the wall and how long the rest of the clip's ground travel is, and sets the clip's play RATE so that
the clip brings the bot to the wall in the time left; the phase +0x78 is set to 0 (phase 0: the bot is carried to the wall). `anim` = [cache +0x50] (0x32e9030).
Constants (.rdata): -1.0f 0x52f5cbc, 1.0f 0x52f5cb8, 0.1f (0x3dcccccd) 0x52f7de8, 0.5f 0x52f7df0, 2.0f 0x52f9598, 1e30 (0x7149f2ca) 0x52f96c0, 0.15f (0x3e19999a) 0x52f9958,
0.001f (0x3a83126f) 0x52fcc00, 6.0f 0x5308310, 0.033f (0x3d072b02) 0x535ccb4, 0.666667f (0x3f2aaaab) 0x53678dc, |x| mask 0x7fffffff 0x52f5ab0.
1. `0x28cc1a0(anim, [st +0x84])` -> the graph's instance of the class (first dword == class; 0 without; its pointer is only tested). cls = [st +0x84].
2. cls != 0 and no instance: `[[st] +0xd0](st, cls, 0, -1.0f)` (BotStateBase's vf26: requests the class on the anim; it writes the instance handle to st +0x60): a false result
   ENDS the function (nothing else written); a true result sets `fresh` (bl = 1) and goes to 4. Otherwise (cls == 0, or an instance plays): 3.
3. `0x28d2480(anim +0x70, &h, 0)` (Handle_Get): h = the first handle of the list [anim +0x150] (the u32 at its start), kept if it is > 0 as a signed dword, else 0x80000007;
   st +0x60 = h.
4. `inst = 0x28b6720(0xba9da60, st +0x60)` (EntityRegistry_Lookup, may be null); `0x3256630(&cfg, [st +0x18], inst, 0.0f, 1e30f)` (EntityConfig_Begin; the config's floats
   below are read from it by hash with `0x3256e90(&cfg, hash)`).
5. With `fresh`: v = float(0x5c8c0ec0); v > 0 (`jbe` skips on <= 0 and NaN): `0x28ce660(anim, v, 0)` (the clip is put at time v).
6. +0x1cc (the time the bot is at the wall): c2 = float(0xbbdfd32d), stored at once; c2 >= 0 (`jae`; a NaN is not) keeps it, else `0x28cc750(anim, 0)` (the layer-0 time) + 0.1f;
   max(that, 0.033f) (vmaxss, so a NaN gives 0.033) -> +0x1cc.
7. now = 0x28cc750(anim, 0); left = +0x1cc - now; dt = `0x28a5370(actor)` (the actor's frame step); left > dt (`ja`) leaves it; else +0x1cc = 0x28cc750(anim, 0) + dt and
   left = dt. (The three clock reads and the step are separate calls, in this order.)
8. +0x1d0: c3 = float(0xfaac5e2) (the time it comes off the wall); c3 >= 0 keeps it, else +0x1cc + 0.15f; +0x1d0 = max(0.033f + +0x1cc, that).
9. +0x1d4 = float(0xc0e8036d). +0x1d8 = float(0x3bff28c9) stored at once; when that is not >= 0: inst2 = 0x28b6720(0xba9da60, st +0x60) and, with one, +0x1d8 = its u32 at
   +0x400 (the instance's bits, copied raw).
10. +0x1dc = -1.0f; for [st +0xc0] (the mode) < 2 (unsigned): max(float(0x28053412), +0x1d0) (vmaxss a=config first).
11. +0x1e4: `0x28cbd60(anim, &B1, 0.0f, +0x1cc)` (the clip's root motion between the times; a 0x78 block: +0x14 translation, +0x24 rotation x y z w, +0x3c a float), turned =
    0x31297d0 (RotateVector: the translation by the rotation); +0x1e4 = |(B1 +0x3c + turned.z) x scale z|; the scale is the actor's transform +0x70/+0x74/+0x78 ([[st+0x18]]),
    ones (0x837c650) without a transform.
12. +0x1e8 = ((pos.y - +0x184) x +0x1b4 + (pos.x - +0x180) x +0x1b0) + (pos.z - +0x188) x +0x1b8, pos = 0x404400(st) = the actor's transform +0x30 (without a transform a
    thread-local default of -1048576 three times, 0x52f5aac). The wall point +0x180 and the horizontal normal +0x1b0 were made by OnEnter.
13. t = 0x28cc750(anim, 0); `0x28cbd60(anim, &B2, t, +0x1cc)`: tx = B2 +0x14 x scale x, tz = B2 +0x1c x scale z; L = the length of (tx, tz) formed as big = max(|tz|, |tx|),
    sqrt((tz/big)^2 + (tx/big)^2) x big, 0 for a big that is not > 0 (the blend after `vcmpltss 0 < big`).
14. reach = +0x1e4; aimY = reach x +0x1b4 + pos.y; dx = (reach x +0x1b0 + +0x180) - pos.x; dz = (reach x +0x1b8 + +0x188) - pos.z (pos read again twice, as 12).
15. +0x1f0 bit 0 (the velocity is nearly 0) SET: D = the length of (dx, dz) the same way as 13 (big = max(|dz|, |dx|)). L >= 0.5f (`jb` on L < 0.5 or NaN goes to b):
    a. r = D > 0 ? L / D : 1e30; cap = 2.0f; floor = min(((1 - r) x 0.5f + r) + 0.1f, 1.0f).
    b. floor = 0.001f; r = ((min(max(D x 0.666667f, 0), 1.0f) x 6.0f + 2.0f) x left) / D; cap = 1e30.
    CLEAR (the bot is thrown with a velocity): speed = the length of the velocity +0x198/+0x19c/+0x1a0 (big = max(max(|z|, |y|), |x|), then (y^2 + x^2) + z^2, 0 for a big that is
    not > 0). speed > 0: q = (((pos.y - aimY) x +0x1b4 - nx x dx) - dz x nz) / speed; q > 0 and left > 0: r = left / q, else 1e30; speed not > 0: r = left > 0 ? left / 1e30 : 1e30.
    cap = 1e30; floor = min(((1 - r) x 0.5f + r) + 0.1f, 1.0f).
16. k = left / (0x28a5370(actor) again); k > 0 (`jbe` skips): floor = min(min(max(floor, r), cap), k). `0x28ce590(anim, floor, 0)` (the clip's play rate).
17. `0x3676910(st +0x78, 0)`: the phase is 0 (value, the one before when it changes, +0x7a |= 1, the clock by the flags in +0x7a at +0x7c).

**The Update 0x894a30** (BotStateWallFlop::vf10, slot 10 of the vtable 0x53039c0; rcx the state `st`, xmm1 = dt (a float, kept in xmm1 through the calls, the phase functions
read it there), no result; read whole, 40 instructions; port: WallFlopUpdate). What it does: it runs the function of the state's current phase, then always
`0x891f90` (the mover's per-frame hand-over), then converts the velocity back with `0x893080(st, 0)` (a tail jump). In order:
1. phase = (int8) [st +0x78] (a value of 0x3676910, set by the start to 0).
2. phase 0: `0x894d30(st, dt)`. phase 1: `0x895380(st, dt)`. phase 3: `[[st] +0x90](st, dt)` (slot 18 = BotStateBase's 0x32e8260, not overridden: the bot is moved by the
   clip's frame root motion, a call of vf21 [vtable +0xa8]); then `0x32e8dc0(st, 0, 0)` (BotStateBase's "the clip is over / has moved off": with the entity of +0x60 and the anim
   [cache +0x50]: both missing -> true; with the dl flag 0 and r8d 0: the clip is over by 0x28cb900(anim, time of the instance +0x41c, the instance's byte +0x1e)): when it says
   true, `[st +0x1f0] |= 2` and `0x3676910(st +0x78, 4)` (phase 4, the bot leaves the wall). Any other phase (2, 4, 5, ..., negative): nothing.
3. `0x891f90(st)` always.
4. `0x893080(st, 0)` (WallFlopToLocal with only the velocity) as the tail.

**Phase 0, 0x894d30** (the Update's phase 0 "the bot is carried to the wall"; rcx the state `st`, xmm1 = dt; 324 instructions read whole; port: WallFlopCarry). Constants: 0.5f (0x52f7df0), 1.0f
(0x52f5cb8), 12.0f (0x5319ccc), the |x| mask (0x52f5ab0), -0.0f (0x52f8d60). `M` = the actor's transform matrix [[st +0x18]] (the default matrix 0xa019980 without a transform), rows
R0 R1 R2 and the translation row (X, Y, Z); `P` = 0x404400(st) (the actor's position, as in the start). nx ny nz = st +0x1b0/+0x1b4/+0x1b8 (the horizontal normal), w = st +0x180/+0x184/+0x188,
reach = +0x1e4. In order:
1. The target point: tx = reach x nx + w.x; ty = reach x ny + P.y; tz = reach x nz + w.z (the saved flags al = [st +0x1f0]).
2. Gravity and the step velocity: vy' = dt x [st +0x9c] + [st +0x1a8], stored at +0x1a8; sx = ([st +0x1a4] + [st +0x1a4]) x 0.5; sy = (the old +0x1a8 + the new) x 0.5; sz = ([st +0x1ac] +
   [st +0x1ac]) x 0.5.
3. Flag bit 0 CLEAR (the bot is thrown with a velocity): step = (sx, sy, sz) x dt.
4. Flag bit 0 SET (the bot stands): t = `0x28cc750(anim, 0)` (the layer-0 time); `0x28cc700(anim, 0)` (the instance's +0x404, ignored); c = [st +0x1cc].
   a. NOT (t >= c) (`jae`): the engine's solve `0x28c9600(anim, out, 0, params)` with params = {tx, ty, tz, 12.0f, 0.0f, c} and a word 0x0100: step = out (3 floats).
   b. t >= c and c > [st +0x1c8] (`jbe`): d = (tx - X, ty - Y, tz - Z); `0x28cbd60(anim, block, c, t)` (the travel back from c to t); T = block +0x14/+0x18/+0x1c; step = (((R1.x y +
      R0.x x) + R2.x z) + d.x, ((R1.y y + R0.y x) + R2.y z) + d.y, ((R1.z y + R0.z x) + R2.z z) + d.z) with (x, y, z) = T.
   c. t >= c and not c > [st +0x1c8]: `0x425ee0(anim, block)` (copies the anim's frame root block, anim +0x538, 0x78 bytes except the padding after its first byte), T as in b, step =
      the same sums WITHOUT d.
   Then [st +0x1c8] = t; [st +0x1a4] = (1/dt) x step.x; [st +0x1ac] = (1/dt) x step.z (the vertical velocity +0x1a8 is not touched); the flags byte is read again.
5. The way left: dx = tx - X, dz = tz - Z; big = max(|dz|, |dx|); (a, b) = (dx, dz) / big; big2 = max(max(|step.y|, |step.z|), |step.x|); u = step / big2. rest = [st +0x1e8] - [st +0x1e4].
   rest > 0 (`jbe` else): far = 0 < big ? sqrt(b^2 + a^2) x big : 0; covered = 0 < big2 ? sqrt((uy^2 + ux^2) + uz^2) x big2 : 0; ratio = (far - covered) / rest; else ratio = 1.0.
6. u = 1 - min(max(ratio, 0), 1). dir = (nx, ny, nz), negated (xor with -0.0) when [st +0x1f0] bit 2 is set. face = `SlerpDir 0x3129880(facing [st +0x1bc], dir, u)`;
   big3 = max(max(|z|, |y|), |x|); big3 > 0: face scaled by 1/big3, then by 1/length ((y^2 + x^2) + z^2), else left.
7. `[[st] +0xa8](st, step, face, dt, 1)` = BotStateBase's vf21 0x32e85d0: the bot is moved by the step and turned to the facing.
What the bot does: while thrown it flies on its velocity with gravity; while it stands, it is moved by the clip's own root motion toward the wall point (or along it once the clip's wall time
has passed), and its facing is turned toward the wall's normal as it arrives.

### Round thirty: BotStateWallFlop's Settle and Hold (2026-10-13)
[read whole: re/disasm.py 0x891f90 (243 lines) and -a 0x895380 (538 lines, 9 chunks), with 0x28cba80 (36 lines), 0x3f8060 (128), 0x342a180, 0x35206b0, 0x351fc80, 0x2b7f7d0, 0x354cbb0, 0x2b843d0;
run: tests/bot/wallflop_oracle.cpp, tests/bot/wallflop_replay.cpp. Constants checked with re/fconst.py.]

**The Settle 0x891f90** (called by the Update after every phase; rcx the state `st`, no result; port: WallFlopSettle; it writes NO state field, only calls). What it makes the mover manager do:
it lifts the bot's capsule and probe feet by what is left of the lift the manager had when the state began (`st +0x1e0`, saved by OnEnter), the lift being reduced by how far the clip's root has
moved along its own up axis. Constants: 1e-15 (0x26901d7d), 0.02 (0x3ca3d70a), 0.8 (0x3f4ccccd), 0.05 (0x3d4ccccd), 20.0 (0x41a00000), -1.0.
1. `0x28cba80(anim, pose)`: the clip's root pose: first transform quat (x y z w) at +4 and vec3 at +0x14 (the pose at the clip's time, the layer-0 instance's), second transform quat at +0x24
   and vec3 at +0x34 (the clip's start pose). Notation: q0 = (a b c d) the first quat, q1 = (e f g h) the second, t0, t1 the vec3s.
2. P = t1 + Rotate(t0, q1) (0x31297d0 RotateVector, per component t1 first).
3. The product q1 q0 (Hamilton): X = (((a h + d e) - b g) + c f); Y' = ((g a + f d) + b h) and c e kept apart; Z = (((g d - f a) + b e) + c h); W = (((h d - a e) - f b) - c g). Its conjugate (-X, c e - Y', -Z, W)
   over its squared norm ((W^2 + Z'^2) + (Y'^2 + X'^2)) is qi, the inverse of the product (inv = 1 / norm2; (x y z w) = (inv X', Y' inv, inv Z', W inv)).
4. The up axis D = (0, 0, 1) when t1.z > 0, else (-0, -0, -1). s = (D . P) / (D . D) when 1e-15 < |D . D| (D . D is always 1: that test always holds), else 0.
5. along = Rotate(D s, qi); w = (scale.x along.x, scale.y along.y, scale.z along.z) with the actor's transform scale (+0x70 .. +0x78; 1 without a transform). Its length len: m = max(max(|w.y|, |w.z|), |w.x|),
   sqrt((y^2 + x^2) + z^2) x m of the components over m, 0 for an m that is not above 0 (the y/z order of the max matters for a NaN).
6. lift = st +0x1e0. v = min(max(lift - max(len - 0.02, 0), 0), lift x 0.8): the clip may move 0.02 m for free, the lift is what is left, at most 0.8 of it.
7. E = Rotate(D, qi); m2 = (E.x^2 + E.y^2) + E.z^2; L = E x (v / sqrt(m2)), or (v, 0, 0) for an m2 below 1e-15 (E is the third column of the rotation of qi: it vanishes when qi = (-0.5, -0.5, 0, 0)).
8. `0x3f8060(cache, lift, &L, -1.0, 0.05, 0.05)`: sets the manager's radius (+0xd98 .. +0xdac: radius target = lift when above 0) and the capsule feet (0x350d190 inside it). Then `0x350d2f0([cache +0x98], &L, 0, v x 20, 1)`: the probe
   feet at the same vector in actor space (world 0), rate v x 20 (mover_lift.h SetLift's snap below 1e-4).

**The Hold 0x895380** (the Update's phase 1, "the bot is on the wall"; rcx `st`, xmm1 = dt, no result; port: WallFlopHold). What it makes the bot do: its step is the clip's frame root motion (turned by the actor's matrix)
blended with the bot's own velocity; while the clip's time is past `+0x1dc` it also keeps a contact object on the wall and follows its point at the speed that brings the bot there by `+0x1d8`; when the step covers the way
it gives the contact up (`+0x1dc = -1`) and goes to the centre of the contact's triangle. vf21 moves the bot with that step and the facing. In order:
1. `anim` = [cache +0x50]; `0x425ee0(anim, block)` the frame root block (the port's FrameRoot); M = the actor's matrix ([[st+0x18]], 0xa019980 without a transform); turned = Rotate(M row 2, block quat at +4), facing = Normalize(turned) (0x38a3d0).
2. T = block +0x14 .. +0x1c; R = T through M: Rx = ((Ty M1x + Tx M0x) + Tz M2x), likewise y, z. v = dt x (st +0x1a4, +0x1a8, +0x1ac). t = `0x28cc750(anim, 0)` (the layer-0 time).
3. The share f: 1 for flag bit 0 (st +0x1f0); else span = +0x1d0 - +0x1cc, |span| > 1e-4 (0x38d1b717): f = min(max((t - c) / span, 0), 1); else t >= c: (c < t ? 1 : 0.5); else 0.
   A = ((R - v) f + v) per component: the step if nothing below changes it. paused = `0x342a180(actor)` (the actor's HitPause component 0xc219b00 +0x60 > 0).
4. t >= +0x1d0 (ordered) and +0x1f0 bit 7 clear: the mover ([cache +0xf8], 0x32e90c0) +0x154 |= 0x1800 and +0x1f0 |= 0x80.
5. Z = +0x1dc. A paused actor: step = 0 and straight to the move (no clean-up). Otherwise, if not (Z >= 0 and t > Z): step = A and step 6 (the clean-up). Otherwise (B):
   a. The contact object [+0xd0] (a pooled engine object: word at +8 its kind; the pool frees with 0x2b7f7d0): when there is one and its kind is not 1 and +0x1f1 bit 1 is clear: with kind 4 it hands over its point:
      16 bytes from contact +0x3c to st +0xd8 and the dwords +0x4c .. +0x58 to st +0xe8, +0xec, +0xf0, +0xf4, +0x1f1 |= 1; then it is freed (`0x2b7f7d0`) and +0xd0 = 0. A kind 1 object, or +0x1f1 bit 1 set, leaves it alone.
   b. With +0x1f1 bit 1 clear (and the object not skipped in a) and a physics component [cache +0x108]: `0x354cbb0(comp, &body)` gives the body handle, and `0x2b7e610("BotStateWallFlop::UpdateWallContact", id, body, &pos, 0.7, 1, 0)`
      makes a new contact object at the actor's position (id = actor +8 & 0x7ff << 20 | actor +0xc & 0xfffff); +0xd0 = it.
   c. +0x1f1 bit 0 clear: nothing else (step 6). Set: the point p0 = (+0xec, +0xf0, +0xf4) through the matrix `0x2b843d0([st +0xd8])` of the body (with its translation row) is P, the contact point in the world. The way d = P - actor position
      is flattened by the mover's surface normal n (the mover's vf17 [vtable +0x88] = MoverStandard 0x350f180, a leaf that copies mover +0x2f8 .. +0x300; the takes' mover has the vtable 0x83cb718): d - (d . n) n, and made a unit vector u with the length len (Normalize idiom: m = max(max(|z|, |y|), |x|); u = x/m scaled by 1/sqrt((y^2 + x^2) + z^2); len = sqrt(..) m; a vector with m not above 0 stays, len 0).
   d. k = 0.7 / (+0x1d8 - +0x1dc) when 1e-10 < |that|, else 0; s = max(k dt, (u . A)); un = u . (st +0x18c, +0x190, +0x194) (the wall's normal in the world).
   e. un not >= 0 (against the wall): +0x1dc = -1, the object freed, +0xd0 = 0; the step stays A.
   f. else s < len (not >=): step = u s; `0x35206b0(actor, 1)` (the actor's CVCMoveData 0xc22b770 +0xa0 |= 1) and +0x1f0 |= 8 if bit 3 was clear.
   g. else (the step reaches the end): with +0x1f1 bit 1 clear: `0x2b7ace0(st +0xd8, v1, v2, v3)` the contact's triangle; when it answers: centre c = ((v1 + v2) + v3) x 0.333333343 (0x3eaaaaab); the way c - P flattened as in c gives (u2, len2); Q = P + u2 min(len2, 0.07);
      the way from the actor's position to Q is made a unit vector (u3, len3, no flattening) and replaces u and len; Q through the inverse of the body's matrix (0x3117860, its 3x3 part only, no translation) is the new +0xec .. +0xf4; aim = not (len3 > s).
      Then (answer or none): +0x1f1 |= 2, the object freed, +0xd0 = 0. Then bit 3 of +0x1f0 is set as in f. With aim (also when no triangle was asked for): +0x1dc = -1, and the step = u len (the clean-up skipped this frame); else step = u s.
6. Clean-up: when +0x1f0 bit 3 is set, 0 > +0x1dc and the contact was not given up by g in this Update: `0x351fc80(actor, 1)` (+0xa0 &= ~1) and +0x1f0 &= ~8.
7. `[[st] +0xa8](st, step, facing, dt, 1)` (vf21): the bot is moved by the step and turned to the facing.
Recorded sequence (enemyreact-7 frames 3563 .. 3638, then others): bit 7 set; the object made (frame 3618); +0x1f1 bit 0 set by the first hand-over and +0xd8 .. refreshed every frame (the freed slot is made again at the same address); bit 3 set; a frame in
which the triangle's aim ran (+0x1f1 bit 1 set, +0xd0 = 0); a frame with +0x1dc = -1 (the step reaches the end, bit 3 stays); the next frame clears bit 3.

### Round thirty-one: what MSM2 does to the enemy at web hits one and two (2026-10-13)

The user's note on the RB web shots: "the ped just stands normally when webbed up?" Takes read with a scratch reader over `rec.bin` (not kept: the three
facts it prints are below): dev/webopen-1 (10 volleys of `rb*3` at hunters of a fight), dev/webshot-4 and dev/webshot-5 (`bot_setstate` 0x3675f10 with the
state's params, `webbed_add`, `tracker_effect`, `anim_request_bot`; `wt_upd`'s actor matrices for the heading; `nav_hero` for the hero). The lead's
dev/rbaudio-1 has no bot hook (its `state_enter` 0x3673ab0 saw only the hero's machine; its `wt_upd` shows the two nearest targets (4.3 and 7.9 m) standing still, the nearest at yaw 90, for 3343 .. 3470 [run]): nothing of this table is from it; its video (frames at 8.3 .. 11.6 s) shows the "?" marker over the target
after the hit.

#### What MSM2 does, per hit [run, from the takes]

The bot of the three clean cases (an unaware hunter standing, facing away: 144, 144 and 136 degrees off the shooter, 7.65 m / 7.67 m / 17.4 m away):

| | frame (from the hit) | state | class | holds | the heading |
|---|---|---|---|---|---|
| hit 1 (`webbed_add`) | 0 (webshot-4 3962, webshot-5 4083); +2 (webopen-1: hit 3409, `bot_setstate` 3411) | **BotStatePlayAnim**, params 0x90 bytes: the bot's position at +5, the state's class crc at +0x1d, a u16, **class 0xcf81507a StandToTense at +0x24**, two floats 100000.0, **speed at +0x30** (0.905 / 1.164 / 1.158: `0.9 + 0.3 u`), blend -1.0 | StandToTense (the group `StandToTense_Group`: five clips of the thug set picked by kDirection, below) | until the clip ends, or the third hit's reaction takes the bot: 34, 34 and 35 frames after hit 1 | turns to the shooter: the yaw starts to change 2 frames after the request (l180: webshot-4 / 5) or 9 frames (webopen-1's 180 to the other side), 0.2 .. 3.3 degrees a frame at speed 1.16 (3.25 steady), 74 degrees 34 frames on |
| hit 2 | 15 / 17 / 18 frames after hit 1 | nothing (no `bot_setstate` of the bot between the hits) | | the PlayAnim goes on | the same turn |
| hit 3 (the effect: `tracker_effect`, `effect_enter` 0x16c62c0) | 34, 34, 35 after hit 1 | **BotStateHitReactGame** twice (frames +0 and +1), then **BotStateWallStuck** at +2 with a wall (webshot-4 / 5) or **BotStateWebStruggle** at +62 away from one (webopen-1 3506; the second case 9698: +63) | `React_Webbed_Partial` 0x5ebf400e requested at the effect's start (see below) | WallStuck: to the take's end; WebStruggle: until the effect ends (4 s) | the heading snaps to the shooter on the HitReactGame frames: off by 0.0 .. 4.8 degrees at +1 .. +2 (webshot-4 3998: -0.4; webshot-5 4118: 0.0; webopen-1 3446: 4.8) |

Heading traces (the actor matrix's yaw `atan2(row2.x, row2.z)`, 60 Hz; cumulative degrees toward the shooter after the request): webshot-4 (speed 1.164):
0:0 4:2 8:6 12:12 16:21 20:31 24:42 28:54 32:67, snapping at 36; webshot-5 (1.158) the same to a degree; webopen-1 (0.905, the other side): 12:-2 16:-7 20:-16
24:-27 28:-41 32:-56. The same state without a web hit (the bots' own alerts: eight further StandToTense in the three takes; the angle to the hero, then the heading change): the three that turn
end **facing the hero**: needed 80 degrees, turned 79; needed 83, turned 83; needed 80, turned 72 (0, 1 and -8 degrees off the hero 99 frames on). The others: needed 0, turned 0 (twice);
needed -86, turned 0 (a bot that was walking); needed 12, turned -16 (twice: the c000 clip, which does not turn, is not warped). The turn clips (r090 / l090 nominally 90 degrees)
turned 79, 83 and 72 for angles of 80, 83 and 80, so MSM2 scales the clip's turn to the angle (a warp of the root rotation; no function of it was read).

**Between hit 2 and hit 3 and after**: the PlayAnim goes on (the clip is 0.87 .. 1.4 s long, 52 .. 84 frames at speed 1, so it is still playing at the third
hit 34 frames in). **With no third shot**: no take has an unaware hunter hit once or twice and left alone (the takes' two-shot cases are the BotStateStand type,
below). Read for the nearest thing, a bot's own StandToTense (webshot-4 5071 / 5083 / 5167, webshot-5 5220 .. 5316): after it comes `BotStatePlayAnim StandToAggro`
20 .. 93 frames after the StandToTense's request (the speeds 0.92 .. 1.06), then `Goto` / `Aim` / `Shuffle`. Whether a web-hit bot does the same is not recorded.

**Which bots**: of the 25 web-hit clusters in the three takes, 3 got StandToTense (the three standing, unaware hunters); 17 were bots already in the AI's combat states
(Aim, MeleeGame, Goto, Shuffle, Vault, PlayAnim Aggro_Fidget / Taunt) and got nothing at hits 1 and 2; 4 were the other bot type (`BotStateStand` every frame, tracker
limit 20) which has no reaction to the shots at all (docs/re/web-shooter.md "A webbed bot away from a wall"); 1 had no state in the window. So the condition the host uses
([ours: observed]) is the bot has not noticed the hero.

#### Who requests StandToTense [read: IDA `re/image_find.py imm cf81507a`, `re/ida.sh decomp`]

The constant is built by eight functions: `0x501e90` (BehaviorConfirming's vf1, its start; 0x503f90 and 0x504660 are its other two builders), `0x4fc780` (BehaviorCallFriends, from 0x4fbba0),
`0x5133e0` (BehaviorFalconInvestigateDistraction, from 0x512340), `0x52b630` (BehaviorInvestigate, from 0x5281d0), `0x5a69c0` (BehaviorStandAndInvestigate, from 0x5a5db0), `0x6b2d60`. Each
builds a BotStatePlayAnim request (class StandToTense, +0x14 a flag word 0x343, blend -1) and queues it through `0x14041f830` / `0x3277e50`. The web-hit bots' speeds (0.905,
1.164, 1.158) are **BehaviorConfirming's**: `0x501e90`, `0x503f90` and `0x504660` draw `Random24() * 1.7881393e-8 + 0.9` (the constants 0x3299999d and 0x3f666666 at 0x145326514 /
0x1453059a8, which is 0.9 + 0.3 u); the other five set no random speed (the natural StandToTense's of the takes have 1.000, 1.030, 0.954 as well: those come from either family).
BotStatePlayAnim's own OnEnter (0x330c920) sets no tag and no facing: the class request, the rate (`0x1428ce590`) and an optional random start (`0x1428ce770`, flag 0x100).
**Not read**: why the web hit puts an unaware bot into BehaviorConfirming (the perception side: the hit's event reaches the behavior selection; no hook of the takes sees it), what
sets kDirection for the group, and the warp.

#### Who requests React_Webbed_Partial [read: 0x16c6fb0]

`0x16c6fb0(effect, on)`, called from the effect's OnEnter 0x16c62c0 (at 0x16c63da) and from 0x6b0aa0 (twice), 0x8a0600, 0x8a0a50 and 0x8a0c40 (which of the callers pass on or off was not read; the effect's start is the one the takes show): with `on`
and no handle held (+0x80 <= 0) it requests the class 0x5ebf400e on the effect's actor's anim controller (`0x1428c7080`, blend -1, the handle stored at +0x80); with `off` and a
handle held it stops it (`0x1428cadb0`) and clears the handle. No hit count or webbed amount is read: it is the **effect's start**, i.e. the tracker's limit (hit 3), for every webbed
bot (the takes: webshot-5 4117 twice, 4676, 5171; webopen-1 3444, 9635 for four bots at once). The class is a **layer-3** class (`React_Webbed_Partial_Group`: react_dazed_armpartial_thug
(2.0 s) or its rifle variant, picked by kGripStyle): an arm partial over the body, held while the effect is. The enemy bake's filter is layer 0 and a layer-3 class is not
baked; the host has no partial layer for a ped (`wallstuck.h` notes it as "requested, not shown").

#### kDirection, the five clips [read: the animset's group, hunter.tsag]

`StandToTense_Group` (enm_thug.animset): entries by kDirection (0x4548da6) with kGripStyle (0x2b3256bf) kGripStyleNeutral (0x56cd1468, the unarmed ones): North 0x3444af63
alerted_c000_unarmed_thug 0.867 s; East 0xeef2044b alerted_turn_r090 1.167 s; SouthEast 0x609b31a4 alerted_turn_r180 1.4 s; West 0x13eb3383 alerted_turn_l090 0.933 s;
SouthWest 0x9d82066c alerted_turn_l180 1.3 s. MSM2's axes are right handed: facing +z with y up, +x is on the bot's left, so the WEST clips turn toward the matrix' first row r[0].
In dev/webshot-4 / 5 the bot turned toward r[0]: the l180 clip (the baked and scaled turn reproduces the take's cumulative turns to 0.7 degrees at the same speed, below).

#### The host [ours where marked]

`MeleeGuests::webTense` (traversal.h), `HostEnemies::webTense` (enemy.cpp), phase `Tense`; `HostWebShooter::hitPed` asks it for a ped whose `WorldPed::aware` is false
(`GtaWorld::pedAwareOfHero`: not in combat with the hero or fleeing, not hit before, no clear line of sight in front: the user's rule of 2026-10-12), before the World marks the ped struck
(then it is aware: the second hit does not ask again, as the takes' second taps do nothing). The bot host takes the ped, picks the direction by the shooter's angle off the ped's front
([ours: observed] the nearest of 0, 90, 180 degrees, boundaries 45 and 135: the takes' three cases are 144, 144 and 136 degrees, all the 180s), sets kDirection and kGripStyle on the bot's
graph, requests StandToTense (blend -1) at the requester's rate `0.9 + 0.3 u`, and plays it with the clip's root motion on the ped's matrix (RootStep, as the other clip reactions),
the turn scaled to the shooter's angle (`tenseWarp`: the clip's whole turn is measured over 16 pieces of its root motion; scale = angle / turn when the variant turns at all (> 20 degrees)
the same way; [ours: observed] the natural turns end facing the hero). The state ends with the clip (GTA's AI has the ped, which is aware: in the fight as the World has it) or at
the third hit: `webImpact` (the knock-back, unchanged) takes the bot from it and `EndTense` gives the two tags back (the next class picks its clips by its own; a synced guest's
class is keyed by kDirection too). `moveStart`, the synced join, `webWall`, `syncBegin` and `carryBegin` end it the same way.

Per hit: **MSM2 / host before / host now**
- hit 1: BotStatePlayAnim StandToTense, turn to the shooter / nothing (GTA's idle with web on him; `World::webImpact` only) / StandToTense's baked clip of the shooter's side, the turn.
- hit 2: nothing / nothing / nothing (the clip goes on).
- hit 3: HitReactGame x2, WallStuck or WebStruggle, React_Webbed_Partial, heading snap / the knock-back (React_ImpactWeb) and the wall state, no heading snap, no partial layer / the same, **unchanged**,
  after the Tense clip (34 frames in at 7.65 m, as the takes).
- not hosted: React_Webbed_Partial (layer 3), BotStateWebStruggle's struggle away from a wall (webopen-1 3506: the host's knock-back ends in GTA's AI), the heading snap at hit 3,
  the PlayAnim to StandToAggro after the clip.

Offline: tests/host/enemy_host.cpp "tense" (the five picks, the turn against the takes' traces: 72.7 degrees at 34 frames against 73.7 and 69.9, at most 3.17 degrees a frame against
3.25, the other side 48 against 59.6 in 33 frames, ends facing the shooter within 0.04 degrees, released after 74 frames, the third's hand-over); tests/host/webshooter_host.cpp 1b / 1c (the
RB taps at an unaware ped: StandToTense, nothing at the second, React_ImpactWeb at the third; no third: GTA has it back facing him; an aware ped untouched).
The webopen-1 side lags the take's turn by about 3 frames (the l180 clips agree; the r180's start is later in the host: not found).

### Round thirty-three: the webbed bot's pose (2026-10-13)

The user's note on the web shots' clips: "Also the ped still doesn't curl up like they do in msm." What MSM2 holds on a webbed bot, from dev/webopen-1 (frames are the
recording's FRAME records from its first, n = frame index - 2861; the video's frame n is at n / 60 s), dev/webwall-1 (video; no bot hooks) and the hooks `bot_setstate`,
`anim_request_bot`, `effect_enter`, `webbed_add`:

| moment | MSM2's bot (webopen-1 bot 22994c00, the unaware hunter at 15 m; the same in the stills of webwall-1 at 7.6 m) | layer 0 (the body) | layer 3 |
|---|---|---|---|
| hit 1 (n 548) | the web shell grows on his torso; he is walking; the turn starts 2 frames on | BotStatePlayAnim StandToTense (550) | none |
| hit 2 (566) | the same turn; shell larger | the same | none |
| hit 3 (583, the effect) | web burst; HitReactGame x2; the heading snaps to the shooter | HitReactGame's React_ImpactWeb | `anim_request_bot` 0x5ebf400e at 583 (the effect's start 0x16c702c), blend -1 |
| away from a wall, +62 (645) | BotStateWebStruggle for 205 frames (3.4 s; 645 .. 850; a second bot 6837 .. 6912): he stands with a web shell on his chest and arms in front of it, head back, the torso swaying and one arm swinging out (760, 800); no crouch | React_WebStun_Intro / React_WebStun / React_WebStun_Outro (the state's params +0x2c .. +0x34; baked, layer 0; loop duration in the params +0x58: 1.5 s and 3.0 s in the two) | the partial goes on |
| after it (850) | BotStatePlayAnim StandToAggro | | |
| at a wall (webwall-1) | thrown to the crate, legs splayed, the web mesh over the whole torso and arms (the arms are not visible) | the wall classes (hosted since round thirty-one) | the partial goes on |

React_Webbed_Partial is **not additive** (clip flags 0x800281: no 0x40): `react_dazed_armpartial_thug` (61 frames at 30 fps, 2 s) or its rifle variant, 68 joints, the
clavicles, upper arms, forearms, wrists and fingers. It is a replace partial, so it can be baked as a full pose (the other joints at the rest pose) and played through a bone
mask. React_TwitchIdle / React_WebImpactPartial (layer 1) are additive 17-18 frame twitches on spine, chest, head and arms (flags 0x8002c1) and are not hosted. The class loops
while the effect holds it (the host's graph loops it at the 2 s clip). 0x8a0600 / 0x8a0a50 / 0x8a0c40 are BotStateWebStruggle's (vtable 0x5303cc0: vf4, a state function, vf28
0x8a0900) callers of 0x16c6fb0, which turn the partial on or off with the struggle's phase (which phase passes which not read).

The host (round thirty-three): `HostEnemies::webImpact` requests React_Webbed_Partial on the bot's graph at the effect's start; `BotGraph::partials()` reads layer 3's baked
instances (weight: the graph's blend; phase: the clip's); the pose code plays the body's clip on priority 0 and the partial on priorities 1 and 2 through BONEMASK_ARMONLY_R / _L
(the hero fire animation's AnimDriver path), with the layer weights and phases set every frame. [ours]: the choice of the arm masks (the partial holds both arms and the
clavicles), the one overlay on a body that is one clip, the heading snap to the shooter at the third hit for a bot in its StandToTense (the takes: within 5 degrees at the
HitReactGame; the mechanism not read). Not hosted: BotStateWebStruggle (a ped webbed in the open is knocked out at the effect's wall window, the user's rule of the one-hit
web), React_TwitchIdle, the partial's end by the effect's 4 s (the host's bot leaves long before).
