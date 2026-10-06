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
