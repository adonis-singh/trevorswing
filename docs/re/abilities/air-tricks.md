# Air tricks

Status: ported (`port/abilities/air_tricks.cpp`, `port/include/msm2/abilities_air_tricks.h`), difftest
`abilities_air_tricks` (tests/abilities/air_tricks_test.cpp). The motion is the HeroStateJump air motion; the trick
code picks the trick chain from the stick and plays its clips. Test-set spec:
`harness/hook/specs/testset/abilities_air_tricks.spec`, pad `harness/pads/abilities/air_tricks.pad` (generator
`make_air_tricks.py`). Probe spec: `re/specs/abilities/air_tricks.spec`.

Player text: hold ACTION_TRICKMODE and push the left stick in the air.

## Input

Trick mode is **X** on the Xbox pad (XInput 0x4000), the same button as melee. Found with dev/trick-probe (Miles,
midtown): of X, RB, LB, RS, B and DPAD-DOWN held in the air only X raised `+0xaf8`; `+0xb02` turned on after 0.07 s
and TransitionAirTrick returned 1 on that frame.

HTM input update 0x113d250 (runs every frame, reads kTrickMode, kMelee, kWallRun, kSprint, kWingsuit,
kJump, kRoll, kSwing, kAimMode, kMoveX/Y):

- `kTrickMode` 0xf73d4998 held: `+0xaf8` = held time, `+0xafc` = released time. The held time only counts while
  `+0xb01` is set (airborne).
- `+0xb02` (trick requested) = held time > 0.07 s, kept for a short release grace (`+0xafc` < limit).
- Accessibility setting 0x5e (player settings 0xb6c9270): toggle mode, `+0xb00` flips on each press.
- While trick mode is active `kMelee` 0x2221b6d3 is disabled and re-enabled after (the buttons overlap),
  `+0xb01` tracks that.

## Entry: TransitionAirTrick 0x1133780

HTM slot 257 (+0x808), `(tm, SwingJumpData* desc, float f9c, bool force, uint8 fa0)`. Callers:
`HeroStateJumpLocal::vf32` 0x12ea7a0 (shared by the Jump family), HeroStateWingsuitGlideLocal CheckTransitions
0x14378d0, 0x143d520 (wingsuit). `fa0` comes from `dil` in the Jump vf32 call at 0x12ea848 (set earlier in vf32),
from `r13b` in 0x14378d0, and is always 0 from 0x143d520. Every recorded call (dev/air-tricks2..4) came from the Jump
vf32. The descriptor is always passed (the function reads `desc+0x4c` without a null check; its null branches are
dead).

- Refused when HTM `+0x7c0` bit 5 or `+0x7c4` bit 11 is set, or (without `force`) when `+0xb02` is 0.
- The trick keeps the hero's momentum. TM `+0x7a8` is the hero velocity:
  - hspeed (data +0x5c) = desc+0x10, else |vel.xz| (max-scaled length);
  - vy (+0x58) = desc+0x14, else vel.y;
  - gravity (+0x60) = desc+0x18, else hero gravity 0xf2fcf0;
  - jumpGravity (+0x64) = desc+0x1c, else min(hero gravity, 20);
  - direction (+0x34) = desc+0x4c if non-zero, else vel.xz normalised when |vel.xz| > 0.01, else the facing
    `+0x700`; then 0x12ded50 with up (0, 1, 0).
  (1e30 marks an unset descriptor field.)
- Data 0x12c2aa0 (jump data 0x12dec80 + `+0x9c` = f9c, `+0xa0` = fa0; 0xa4 bytes): type 0x38, `+0x74` = TM
  `+0x7d4`, `+0x92` = desc+0x0c (0x3e from the SwingJumpData constructor), `+0x40` = desc+0x40, flags bit 0.
  Requested through `[tm+0x50]` vf 0x50 (0x3676d30) with ClassInfo 0xb242f10 (HeroStateAirTrick2).

## Processor (HeroStateAirTrick2, 0x4e8 bytes)

OnEnter 0x12c2680: `+0x4e2` = data +0xa0, HeroStateJump OnEnter, `+0x4c0` = HeroTrickConfig (0x107dd40), event
0xfb573a8, then 0x12c3750 with dt 0 and 0x12c3350. OnExit 0x12c25f0: HeroStateJump OnExit, 0x1164280 on the reward
component, event 0x4e04e526.

Trick direction 0x12c3750 (processor, dt):
- `+0x4e1` = 0x1138620(tm); stick magnitude 0x1136cb0, world stick 0x1136c70, camera forward 0x1136c40
  (flattened and normalised).
- Magnitude <= 0.1: direction 10 (none). Else |stick . camera| > 0.7 gives 0 (forward) or 3 (back, dot < 0);
  otherwise the sign of stick.x * cam.z - stick.z * cam.x: positive 1 (left), else 2 (right).
- With `+0x4e2` set and `+0x4a8` = `+0x4b8` = 10: 8 (reverse fall), or 9 (fast fall) when Tracker_JumpState is 2.
  Otherwise 10 becomes 0 before a chain is chosen (`+0x4c8` = 0).
- On a change `+0x4b4` (trick wanted) = direction, +4 once a phase is running; 8/9 as is. `+0x4dc` counts the time
  the direction is held.

Clips 0x12c3350 (processor):
- First direction picks the chain (`+0x4c8` = config + offset, `+0x4b8` = trick): 0 UpChain +0x30, 1 LeftChain
  +0x1b0, 2 RightChain +0x270, 3 DownChain +0xf0, 8 ReverseFallChain +0x330, 9 FastFallChain +0x3f0.
- Phase `+0x49c` (StateValue, 0x3676910): 0 → request TransitionIntoPose (TrickModeData +0x14) and queue
  PoseName (+0x24); phase 1 if the clip has an entity, else PoseName right away (phase 2). Phase 1/3 end when
  0x3673dc0 reports the clip done: the queued clip plays (phase 2/4). A clip whose EntityConfig_Range key
  0x2c38e1a9 is < 0 is chainable (`+0x4e0`): a new wanted trick (with `+0x4e1`) starts chain trick 0x12c30d0
  without waiting.
- Each start sets AnimGraph variable 0xfb7ab66d by trick (0x12c3a20) and grants the trick reward 0x1163d30.

Chain trick 0x12c30d0 (processor, trick 4..7): clip = 0x12c2d80 (AirTrickTransitionOverride from the hero's entity
config) or ChainTricks Up/Left/Right/Down name (TrickModeData +0x3c/+0x7c/+0x9c/+0x5c), loop clip queued
(+0x4c/+0x8c/+0xac/+0x6c), phase 3, events 0x2c38e1a9, 0x8d92bc1b, 0x59718b4f.

AirTrickTransitionOverride 0x12c2d80 (processor, trick), port `TrickOverrideClip`: the anim graph component's
current entity (Handle_Get `[cache+0x50]+0x70`, EntityRegistry_Lookup; 0 without either) gives the clip time
`entity+0x400 * entity+0x3f4` and the first-event times (EntityConfig_Range 0x3257000) of the clip events
AirTrickTransitionOverrideOneTransitionEvent 0x4a199123 and ...TwoTransitionEvent 0x1b3919d9 (a time under 0.0001
counts as 1e30). The event closer to the clip time (Two when `!(|t - two| >= |t - one|)`) is searched
(0x3256dd0) and its payload read into a stack event: fields Up +0x138, Down +0x148, Left +0x158, Right +0x168 (crc32
field names 0x76fcc3ad, 0x2c6f508b, 0x4af727d8, 0xad99b9d5), each a string whose hash word is at +0xc. Trick 4
returns Up, 5 Left, 6 Right, 7 Down, others 0; 0 when the event or its payload is missing. In dev/air-tricks4/5 it
returns clips for tricks 5 and 7. The trick anim event payload types are crc32 of the class names:
TransitionOn 0x2c38e1a9, TransitionOff 0x52cc806a, SetToFallDriver 0xf5731f11, Revolution 0x0d89b467.

## Driver (HeroStateAirTrick2Local)

| RVA | role |
|---|---|
| 0x12c3ba0 | OnEnter (ported): JumpLocal OnEnter 0x12e82d0, then `+0x15c` = data +0x5c * data +0x34 (0x12dee60), `+0x363` = 1, `+0x3bd` = data +0xa0, `+0x3a0` = first dword of the entity of `[cache+0x50]+0x70`, `[cache+0x250]+0x76e` \|= 0x10, CameraTargetBlender (component 0xc1fe940 of the camera manager's actor `+0x1a8`) lead blend 0x3333f10(3.0, 2.0), and camera manager `+0xcd8` = 1 (0xf744b0 on `+0xc98`) when data +0xa0 |
| 0x12c3cf0 | CheckTransitions (ported): vf35 first. Chainable (0x12c2ae0): JumpLocal CheckTransitions 0x12e8950, then if `+0x3b8` > 0.05 (or NaN), `+0x3bc` = 0 and vf29. Otherwise WebZip +0x3e0 (flags 0x10 for type 0x11), +0x130, +0x128, SwingCorner +0x3c8 (0, 0), PointLaunch +0x400 (0x100010, 0); then with a mover: stay while mover +0x6e0 >= 4 and processor vf28 >= 0.25; else JumpLocal CheckTransitions, `+0x3bc` = (h < 0x35139b0(mover)) && `+0x3b8` < 0.0001, vf29 |
| 0x12c4040 | vf29 (ported): Fall request from DefaultFallRequest: anim = landing ? (`+0x3a8` or 0xaeed5231) : processor `+0x4d8`; +0x08 = landing ? (`+0x3ac` or 0x1fc77309) : 0; minStartY `+0x300`, +0x58 type, +0x60 `+0x254`, +0x74 `+0x180`, jumpGravity = hero gravity, flag bits from `+0x364`, `+0x373`, `+0x3bd`, processor `+0x4a8` == 3 (fall flag 2). Landing: flags99 \|= 8 and the direction = the land normal ([cache+0xf0] vf 0xb0 (3.0, 1)) scaled by 1/max component and normalised, else the actor forward / scale, else (0, 0, 1). TM +0xb0 TransitionFall(driver vf190 velocity, force 1); on success the landed event (landing only) and 0x12efcd0(d, 0.1). The constructor 0x1134e30 leaves request bytes 0x55..0x57, 0x9a..0x9f and bits 4..7 of 0x99 unwritten |
| 0x12c3ee0 | OnExit: tracker `+0x76e` &= ~0x10, 0x1136170 |

| Class | ClassInfo | vtable | notes |
|---|---|---|---|
| HeroStateAirTrick2 | 0xb242f10 | 0x5453038 | child of HeroStateJump, size 0x4e8 |
| HeroStateAirTrick2Local | 0xb243000 | 0x54531e0 | child of HeroStateJumpLocal |

## Config

- `configs/hero/hero_trickconfig_peter.config` and `configs/hero/hero_trickconfig_miles.config`,
  HeroTrickConfig (size 0x4b0): `UpChain` +0x30, `DownChain` +0xf0, `LeftChain` +0x1b0, `RightChain`
  +0x270, `ReverseFallChain` +0x330, `FastFallChain` +0x3f0. Each TrickModeData (0xc0) holds `PoseName`,
  `TransitionIntoPose` and `ChainTricks.{Up,Down,Left,Right}Name(+Loop)` animation names, for example
  `Trick_Back`, `Trick_Mode_to_Back`, `Trick_Back_to_Left_Loop`. Peter and Miles differ only in these
  names.
- `configs/hero/hero_trickrewardconfig.config` (TrickRewardConfig): focus/cooldown rewards per trick.
- Perks: TrickCooldowns (`skill_perk_traversalability_trickcooldowns`, Multiplier 1.5),
  TraversalAbilityTrickChargePerk (consumer 0x1163800), AerialEscapadesPerk (0x10ece70).
- Swing-kick variants of the trick clips exist (`Trick_*_ReSwing_Kick`), see `swing-kick.md`.

## What Los Santos must provide

Nothing. The clips come from MSM2's animsets (retargeting workstream).

## Port size

`ability HeroStateAirTrick2 1133780 -x HeroStateJump`: 32 functions, 10.6 KB beyond the Jump state.
