# Hit effects: what MSM2 does at a melee impact besides the hit pause and the slow motion

MSM2 1.131.0.0. Round one (claude-hitfx, 2026-10-12). Tags: **[exe]** read in the disassembly / Hex-Rays (RVAs), **[oracle]** run against the exe,
**[install]** read in the install's data, **[take]** seen in a recording, **[host]** measured in a GTA session of the host, **[inferred]** concluded, not seen.
The hit pause is docs/re/hit-pause.md, the slow motion docs/re/finisher-feel.md sections 16 to 18, the rumble's path from a Wwise event to the motors
docs/re/rumble.md (branch claude-polish), the camera shake instances docs/re/camera-shake.md.

## 0. In short

| what | who does it | on Peter's moves | on the host after this round |
|---|---|---|---|
| controller rumble | the **victim's Conduit**: ImpactPunchEvent / ImpactKickEvent post `HAP_Hero_melee_impact_punch` / `_kick` (a killing hit: `_killing_impact`) with a left / right switch; finisher clips post `HAP_Finisher_*` SoundEvents. Wwise Motion turns them into motor levels | every hit | was already there since the combat audio (ApplySounds 0xaf6ac0): measured, section 4. Nothing added |
| HeroMeleeVibrationEvent | 0xaf6f70 posts it to the hero with an ImpactLevel at every confirmed hit | every hit (level 1 to 3) | the level is computed (ported, oracle) and counted; **nothing answers the event** in the exe or the install (section 2), so nothing is driven by it |
| lens kick | Camera2::CombatCameraHitEffects on the combat camera: a FOV offset armed at the move's start, blended in 0.0333 s after the impact, held, returned | every move with a target: -4 / -7.5 / -10 / -12.5 degrees by level, +5 for kPopUp / kComboEnder | ported (oracle), hosted on the follow camera's lens, checked on the take's wall combo to 0.15 degrees |
| camera shake at the impact | 0xaf6870: only moves with WAMCameraProperties.ApplyCameraShake; the config by ImpactLevel or the payload's CameraShakeOverride | 7 of 82 nodes (ParryAttack x4, ComboWallThrash3 / 5 / 8); **no ground combo, no ender, no finisher shakes** | ported (oracle); the host spawns the level's config when the baked shake set has it (it does not yet: section 6) |
| joint tracking and roll | the same component turns the camera after the hero's `cameraTarget` joint (yaw, pitch, roll) | 77 of 82 nodes enable it | **not ported** (0x9d43b0, 0x9d28e0, 0x9d3e00); its words are armed and damped only |
| impact sounds | ApplySounds 0xaf6ac0 -> the victim's Conduits; the clip's SoundEvents | | unchanged; one gap found (AudioAttackType, section 7) |

## 1. The impact's chain **[exe]**

When the target answers a hit, the AnimImpactEventManager (ClassInfo 0xae905c0; docs/re/hit-pause.md section 2b) runs, in this order (0xaf67c0; 0xaf6710 and
the message handler 0xaf7a10 run the same with the hit code):

| fn | what |
|---|---|
| 0xaf64e0 | the hit pause |
| 0xaf6870 | **camera shake** |
| 0xaf6f70 | **vibration event** |
| 0xaf6ac0 | the sounds (ApplySounds, hosted since 2026-10-10) |
| 0xaf5510 | "AnimImpactEventManager::ApplyAction": the move's `ImpactCameraContextName` (def +0x3e4, WAMCameraProperties +0x90's hash) applied on the combat camera's context blender (0x9cc870). Peter: AirSlamDown `AirSlamDownImpact`, WebStrikeAir / Ground `WebStrikeImpact`; not ported |
| 0xaf50d0 | queues the hit for 0xaf8640, which posts the hit events (0x9d0f6d30 to the target with the move's flags and the payload's ImpactTool / ImpactLocation / ImpactLevel; 0xdb43e2e9, 0x106d94cd to both): not ported |

The damage request's "hit effect" 0x3409b40 (called from 0xaf55e0, the STAND-IN `HitEffect` of the host's impact Env) is a thin wrapper of 0x340bf10: it builds a
second DamageRequest from the first (attacker, target, the three vectors when they are not zero, the target's material) and runs the generic shot / hit
pipeline (0x3424ce0, 0x340d110) on targets that are a ShotBase (0xc241da0) or pass 0x28a5b60. It is the particles' and decals' path, not the camera's or the
rumble's; not ported, and nothing of this round depends on it.

**0xaf6f70 (vibration)**: needs `mgr +0x1188` bit 5 (the Init argument `+0x19`), then a receiver: the owner `[mgr +0x10]` when `mgr +0x1189` bit 2 (the owner
has a HeroLocal component, ClassInfo 0xb1eff90), else the target when the target has one (an enemy's manager hitting the hero). Level: the payload's
`VibrationLevel` (+0xcc) when it has `OverrideVibration` (+0xc8), else the move's `WAMFXProperties.VibrationLevel` (def +0x3f8 +0x28 = +0x420; no move: nothing).
Level 0 posts nothing; else `HeroMeleeVibrationEvent` (0x6845dc9d, ImpactLevel at +0x138, flags 0x200) to the receiver.

**0xaf6870 (camera shake)**: needs `mgr +0x1188` bit 4 (the Init argument `+0x18` = the move's `WAMCameraProperties.ApplyCameraShake`, def +0x3c4), the same
receiver test, and a payload. The config is the payload's `CameraShakeOverride` (the asset id at +0xdc, taken when its top bit is set), else by the payload's
`ImpactLevel` (+0x4c) 1..4 the statics `configs/camerashake_explosionmedium/camerashake_meleeimpact_{light,medium,heavy,extreme}.config`; it is spawned by
0x3361a80(&id, -1, asset, no params) (docs/re/camera-shake.md).

**Oracle [oracle]** (tests/melee/hit_effects_oracle.cpp, both words among its 1,000,000 cases): 150,067 cases of 0xaf6f70 (70,629 posted), 149,870 of 0xaf6870
(67,943 spawned), 0 mismatches.

## 2. HeroMeleeVibrationEvent has no consumer **[exe, install, take]**

- Posted **[take]**: dev/claude_audio_combat frame 3423 (a punch on a hunter), on the frame of the impact, to the hero's handle, after HitPauseUpdateEvent and
  before the victim's sounds; also at blocked hits (3569, 4519).
- No handler **[exe]**: the event's type id (the global 0xba79cc0 its constructors 0x2377050 / 0x2378ff0 store at event +0x130; the registry entry 0x9d599a0)
  is read by no other code (TimeScaleStartEvent's id 0xc142390, for comparison, is read by the two functions that register handlers for it). The key
  0x6845dc9d occurs in code only at the three posts (0xaf6f70, 0x134ac80 HeroStateWebLinePullReactLocal, 0x18871e0 WeaponWebShooter) and in the event class's
  own functions. HapticsManager (0xb1e4080) handles one event (id 0xba806d8, another class) and drives the trigger effects.
- No data **[install]**: none of the 1,994 Conduits has an entry for it (parsed by event name), and its key is in no config, actor or node graph (19,669
  assets scanned). HeroGadgetVibrationEvent, its sibling, has 8 filters in hero_aud_shared_spiderhero (web shooter haptics). Three hero clips carry a
  HeroMeleeVibrationEvent as a clip event (two stealth kills, a suit power): equally unanswered.
- "No reference" is not proof (handlers can be registered through tables built at run time), but there is nothing to port: the event's level is what the
  port computes, and the rumble a player feels at a hit comes from section 3.

## 3. The rumble of a hit is the victim's Conduit **[install, take, host]**

`conduit\characters\enemy\enm_aud_thug_melee\enm_aud_shared.conduit` (the host's enemy Conduit list holds it), on the event ApplySounds sends the victim:

| event | filter | responses |
|---|---|---|
| ImpactPunchEvent | HAP Left / HAP Right / HAP Failsafe (IsDead 0, HeroAttackTypeName 0, attacker the local hero, by UsesLeftHand / UsesRightHand) | switch `HAPTICFISTPUNCHPAN` LEFT / RIGHT, sound `HAP_Hero_melee_impact_punch` |
| ImpactPunchEvent | attacker = kLocalHero (IsDead 0, attack type 0, not rage) | `CHR_HERO_melee_impact_punch` |
| ImpactPunchEvent | killing impact (IsDead 1) | `HAP_Hero_melee_impact_punch_killing_impact`, `Play_FOL_Enemy_Impact_Death` |
| ImpactPunchEvent | special: UppercutLauncher / DiveCrash (HeroAttackTypeName) | `CHR_SPIH_Melee_Impact_Punch_Launcher` / `_DiveCrash`, `HAP_Hero_melee_impact_punch` |
| ImpactKickEvent | HAP Left / Right / Failsafe (cooldown 0.04 s, by UsesLeftFoot / UsesRightFoot) | switch `HAPTICFOOTKICKPAN`, `HAP_Hero_melee_impact_kick` |
| ImpactKickEvent | attacker = kLocalHero / killing impact / special: FastKick, SwingKick | `CHR_HERO_melee_impact_kick` / `HAP_Hero_melee_impact_kick_killing_impact` + `Play_FOL_Enemy_Impact_Death` / `CHR_SPIH_Melee_Impact_Kick_FastKick`, `_SwingKick` + `HAP_Hero_melee_impact_kick` |
| both | the vanity Conduit (enm_aud_vanity_hunter_default): foley sweetener | `CHR_ENM_Hunter_Dmg_Med` |

The `HAP_` events are Wwise Motion sounds; the sink publishes the two motors' peaks (docs/re/rumble.md). The victim's intensity switch
`Enemy_Impact_Intensity` (the ImpactLevel's name, set by ApplySounds) and the pan switches shape them. Finishers add the clips' own SoundEvents
(`HAP_Finisher_Impact_01/02`, `HAP_Finishers_Kicks / _Punches / _Jump_Heavy / _Web_Thwip / _Web_Yank`, `HAP_Finisher_Bass_Drop_*`, `HAP_Melee_Takedown_*`).

**[take]** dev/claude_audio_combat 3423 (punch, the only unblocked hit of the take): `CHR_ENM_Hunter_Dmg_Med`, `HAP_Hero_melee_impact_punch`,
`CHR_HERO_melee_impact_punch` on the victim's object, on the impact's frame.
**No take has the motors at a melee hit**: dev/claude_polish_rum_air_combo has the rumble hooks but hits nobody (an air combo off a tower).

## 4. The host's rumble today **[host]**

The audit's "no controller rumble" does not hold: the host has posted these events through MSM2's own Wwise since the combat audio merged, and the pad
gets Wwise Motion's peaks (`rumble_left` / `rumble_right` of the session csv, 0..1):

| session (2026-10-12) | frame | posts on the impact's frame | the motors after it |
|---|---|---|---|
| hp-213847 | 10452 | Dmg_Med, HAP_Hero_melee_impact_kick, CHR_HERO_melee_impact_kick | left 0.65, 0.91, 0.59, 0.10 then below 0.04 (4 frames; right 0.01): the left foot's pan |
| hp-213847 | 10485 | Dmg_Med, HAP_Hero_melee_impact_punch, CHR_HERO_melee_impact_punch | right 0.99, 1.0, 1.0, 0.97, 1.0, 0.87 then 0.04 (6 frames; left 0): the right hand |
| hp-213847 | 10524 | kick | right 0.81, 0.67, 0.89, 0.49, 0.15, 0.12 |
| rt-melee-231450 | 13465 | Dmg_Med, Play_FOL_Enemy_Impact_Death, HAP_Hero_melee_impact_kick_killing_impact | both 1.0, 0.92 / 1.0, 0.93 / 1.0, 0.98 / 1.0 then 0.05 (4 frames) |
| rt-fin-231604 (a finisher) | 17922 .. 18101 | HAP_Finishers_Jump_Heavy, HAP_Finisher_Swtnr_Sub_bass_01, HAP_Finishers_Kicks, HAP_Finishers_Web_Thwip, HAP_Finishers_Web_Yank, the killing kick, HAP_Finisher_Bass_Drop_2D_Sine_500ms_01 | 0.5 .. 1.0 on both motors for most of 3 s |

Whether these levels equal MSM2's is not known (no reference): the take of section 9 settles it.

## 5. The lens kick: Camera2::CombatCameraHitEffects **[exe, oracle, install, take]**

The component (ClassInfo 0xae768b0, vtable 0x5383ce8, 0x120 bytes) is created by the combat camera (0x98f8c0: its config, the context blender's
handle of camera +0x1008; the component's handle goes to camera +0x1014). Each frame the camera sets its node's lens to
`0x9d3df0(component, context FOV in degrees x 0.0174533) = base + [+0xe0]` (0x990870 -> 0x2983b20) and lets 0x9d3e00 turn its transform (0x991060).
Fields: `+0x48` config, `+0x68` camera node id, `+0x6c` context blender handle, `+0x70` the tracked actor's AnimController handle, `+0x74` move,
`+0x78` joint entry name, `+0x7c..+0xad` joint samples, `+0xb0` reset gain, `+0xb4 / +0xb8` tracking pitch / yaw, `+0xbc` hold, `+0xc0` clip record id,
`+0xc4 / +0xc8` yaw / pitch scale, `+0xcc` joint StateValue, `+0xd8` FOV entry name, `+0xdc` impact time, **`+0xe0` the lens offset (radians)**, `+0xe4` from,
`+0xe8` to, `+0xec` BlendInDuration, `+0xf0` BlendOutDuration, `+0xf4` RelativeStartTime, `+0xf8` RelativeEndTime, `+0xfc` phase-out factor,
`+0x100` FOV StateValue (0 idle, 1 armed, 2 held, 3 blending out), `+0x10c` roll entry, `+0x110` roll, `+0x114` roll scale, `+0x118` max roll, `+0x11c` roll gain.

**Start.** The melee manager's CombatCameraStart 0x103a570(mgr, move, force) first asks for the anim camera (0x103bb90), then, **only when one of the move's
targets resolves** (the loop over move +0x60, count +0x68), runs 0x9d3570(component, Camera, move) on both main cameras (HeroCameraManager +0x1a8, +0x1ac).
The manager's CombatCameraMoveEnd 0x103b000 runs 0x9d3fe0 (the move handle 0, the joint state 0; the FOV state runs on).
- 0x9d3570: from the move's `WAMCameraProperties` (def +0x348): fovLevel = `FOVLevel` (+0x2c) when `OverrideImpactFOV` (+0x28) else -1; rollLevel =
  `RollLevel` (+0x34) when `OverrideImpactRoll` (+0x30) else -1; jointLevel = rollLevel when `EnableCameraJointTracking` (+0x38) else 0. Named FOV entry: the
  move's name (def +0x34), else `kPopUp` when the move's selector tags (+0xd0) have bit 9, else `kComboEnder` when they have bit 3 (enum 0x2647efd). Named
  joint entry: the move's name.
- 0x9d36c0: needs the camera's node (0x2983930), its tracked actor, that actor's AnimController (0xba9e3a0) and the record of its current clip (table
  0xba9da60), else it writes nothing. In that clip it looks for a `MeleeCameraTrackJointEvent` (0x9ea2ec8c: `UseNamedEntry` +0x138 with `Name` +0x14c, else
  `ImpactLevel` +0x150) and, without one, for a `SyncedAnimImpactEvent` (0x5c8c0ec0: the payload's ImpactLevel); **the event's time is the impact time**
  (+0xdc; -1 without an event). FOV entry: the named one, else of fovLevel (0: none), else of the clip's level, else of the clip's name; the level names are the
  enum's (`kImpact_Light` ..). **No entry, or an impact time below 0: no kick** (`from = current`, `to = 0`). Else `to = FOVChange x 0.0174533`,
  `from = current`, the four times from the entry (`UseCustomBlending`) or `FOVDefaultBlendTimes`; a narrower lens (`to < 0`) on a camera whose actor has a
  CombatCameraMover (0xae73370) is phased out: `to *= LinearStep(mover +0x568, DistanceToStartPhaseOut, DistanceForFullPhaseOut - 1e-4) x
  (PhaseOutTargetPercent - 1) + 1`. The FOV state becomes 1 (byte 0x9937488 on). Then the joint entry and the roll entry the same way.
- **[take]** the start comes after the component's update of its frame: the lens takes one more step at 3992, then stands still.

**Update** 0x9d4930(component, dt) (dt x the component's time scale): the clip record gone or its flag bit 21 set: both states 0. Then the joint dampers
(`+0xb4`, `+0xb8` toward 0 at ExpDecay(+0xb0), `+0x110` at ExpDecay(+0x11c)), the FOV 0x9d4060, and the reset 0x9d3210 once all three have returned below
1e-4 and the FOV is idle and back. 0x9d4060:
- idle (state 0 or no record), or the context blender has a custom context (`[+0x6c] +0x57c8` not 0: `to = 0`, state 0):
  `offset = ExpDecay(offset, 0, -2, dt)`; returns `|offset| <= 1e-4`.
- else with `t` = the clip's time (record +0x400 x +0x3f4), `start = max(impact + RelativeStartTime, 0)`, `end = start + BlendInDuration`:
  `t < start`: target = from; `t <= end`: target = from + LinearStep(t, start, end) x (to - from); `t < impact + RelativeEndTime`: state 2, target = to;
  else state 3: while the state's age `<= BlendOutDuration`: target = (1 - smootherstep(age / BlendOutDuration)) x to, then state 0, target 0.
  `offset = ExpDecay(offset, target, -20, dt)`.

**The install's numbers [install]** (`configs/camera/camera_combat_camera_hit_effects.config`; the fields 1.131's CameraHitEffectsConfig reflects:
FOVNamedEntries, JointTrackingNamedEntries, FOVDefaultBlendTimes, JointTrackingMaxDegreesPerFrame 1000, JointTrackingYawSpeedToRoll 0.1,
JointTrackingResetGain (absent), JointTrackingResetRollGain -5, JointTrackingMinDistanceToCamera (absent), FOVChangePhaseOut; the asset's `HitEffects`,
`ImpactLevelValues` and `RollNamedEntries` blocks are older members the class no longer has):
- FOV entries: kImpact_Light **-4**, kImpact_Medium **-7.5**, kImpact_Heavy **-10**, kImpact_Extreme **-12.5**, kPopUp +5, kComboEnder +5, BlockBreaker +5,
  BlockBreakerAir +5, YankTowardsAutoAttack +10, ParryAttack +5, BackAttack +10, the RageCombo entries; none with custom blending.
- FOVDefaultBlendTimes: RelativeStartTime 0.0333, BlendInDuration 0.0667, RelativeEndTime 0.5, BlendOutDuration absent = 0 (the classes' SetDefaults
  0x1dcaaa0 / 0x1dcabc0 / 0x1dcabf0 set no number). FOVChangePhaseOut: PhaseOutTargetPercent 0.33, both distances absent = 0.
- Joint entries: kImpact_Light yaw 0.7 pitch 1 roll 1 max roll 1.5; Medium 0.9 / 1.2 / 1.5; Heavy 1.2 / 1 / 2, 2.5; Extreme 1.8 / 1 / 2, 3; and named ones.
- `camera_follow_camera_hit_effects.config` has none of the reflected fields: **the follow camera has no kick**.
- Peter's 82 WAM action nodes (data/gta/tuning/wam_peter.twam): OverrideImpactFOV on 40 (FOVLevel Light 8: ComboGround1, ComboWall1, ComboAir1, ..;
  Medium 15: ComboGround2 / 3, ComboWall2 / 3, the wall thrashes, ComboAir2 / 3; Heavy 8: the enders, BackAttack, AirSlamDown, SwingKick; Extreme 2;
  None 7: the parkour moves, ComboEnderWall); the 42 others (every finisher, StealthKill, WebStrike intro, KnockUp, CarryUp, ..) take the clip's level.
  EnableCameraJointTracking on 77; ApplyCameraShake on 7; VibrationLevel Light 51, Medium 17, Heavy 14.
- Peter's 2,509 combat clips: 495 impact events: ImpactLevel Heavy 148, Extreme 94, Light 66, Medium 48, None 5, absent 134; OverrideVibration on 55;
  CameraShakeOverride on 32 (24 of them the iron arms' barrage); 10 MeleeCameraTrackJointEvent (the air combos, the ground punch), none with a name.

**The take [take]** dev/hitpause-1 (the shown lens `cam_lens`, the combat camera's 80 degrees):
- The wall combo with targets (cc_start 3957 Combo_Wall_1, 3992 Combo_Wall_2, 4029 Combo_Ground_3): impact at 3979, the clip stands still 4 frames (the hit
  pause), the lens moves from 3986: 79.783, 79.233, 78.449, 77.774, 77.267, 76.907, 76.652, and stands at **76.652** (-3.348: Light's -4 not yet reached, the
  steps' ratio 0.71 = exp(-20 x 16.7 ms)) from the next start at 3992. Combo_Wall_2 (two impacts, 4008 and 4013): the lens moves from 4019 to **72.657** at 4029
  (-7.343, Medium's -7.5 not yet reached). Combo_Ground_3: from 4054 to **72.500** (-7.5) by 4072; from 4076 (the hero is hit) back to 80 at exp(-2 t).
  The phase-out factor is 1 on all three: with the install's values (distances 0) the formula gives 0.33 at any positive distance, so the shown camera has
  no CombatCameraMover or its +0x568 is not positive **[inferred]**.
- The three ground combos without a synced guest (Combo_Ground_1 hits at 3571, 4459, 5301; Combo_Ground_3 at 4518): **the lens stays at 80.00000**. The moves
  have FOVLevel Light / Medium, so the effects were not started: 0x103a570 starts them only for a move with a target **[inferred: the move's target list is
  not in the take]**; a custom camera context would cancel them too.
- The camera's matrix (cam_cm +0x1c0) does not move at these hits (0.00 cm, roll 0): no shake, as the moves have no ApplyCameraShake.

**Oracle [oracle]**: 300,458 cases of 0x9d3570 with 0x9d36c0, 0x9d33b0 and 0x9d3420 (71,799 took a FOV entry, 11,930 of them phased out), 349,515 of 0x9d4930
with 0x9d4060 and 0x9d3210 (FOV state 0 / 1 / 2 / 3 / other: 102,353 / 67,102 / 66,784 / 67,024 / 46,252; 28,632 resets) and the lens 0x9d3df0, 50,090 of
0x9d3fe0: component images compared, 0 mismatches of 2,791,231 checks over the 1,000,000 cases. The two event objects' payload deserialization is not run
(the stub constructors write the three fields the function reads). Three hand mutants, each killed at 300,000 cases: the blend-out's `age <= out` as `<` (864
mismatches), the start accepting a NaN impact time (1,038), the vibration ignoring OverrideVibration (17,212).

## 6. The camera shake **[exe, install]**

- At an impact: section 1's 0xaf6870. `camerashake_meleeimpact_light / medium / heavy / extreme` are CameraShakingConfig assets (0xA4F48704FF7142AF,
  0x89C76913422CD9A2, 0xB71FF619ED42B351, 0xA2A96120B6C9602E), played by the ported shake instances (port/camerashake).
- On the clips: `CameraShakeAnimEvent` (0x4673a5c8, `Shake.ShakeDataConfig`, optional radii, `FollowActor`): 78 in Peter's combat clips, all on abilities
  (iron arms, symbiote, anti-venom, ground pound) except `wallcrawl_stealthtakedown_1` (one, without a payload). Its handler is not read. No ground combo,
  ender or finisher clip has one.
- So an ordinary hit, an ender and a finisher of Peter's base moves do **not** shake the camera in MSM2; ParryAttack and three wall thrashes do.

## 7. The sounds of an impact **[exe, install, take, host]**

Sources: (a) ApplySounds 0xaf6ac0 -> the victim's Conduits (section 3); (b) the hero clip's SoundEvents (whooshes, efforts `HERO_NV_ATTACK_*`, the finishers'
`Pete_Finish_*` / `CHR_SPIP_Finish_Kill_*` and `HAP_Finisher_*`), posted by the anim system; (c) the victim's reaction clips' SoundEvents and its
MeleeHitTakenEvent Conduit filters (pain); (d) nothing from the hit effect 0x3409b40 or the vibration event.

| move (host clip) | MSM2 at the impact | the host's posts (sessions of 2026-10-11 / 12, `audio_posts`) |
|---|---|---|
| a punch that does not kill | **[take]** claude_audio_combat 3423: CHR_ENM_Hunter_Dmg_Med, HAP_Hero_melee_impact_punch, CHR_HERO_melee_impact_punch | the same three (combo_ground_2: 14 times) |
| a kick that does not kill | **[install]** Dmg_Med, HAP_Hero_melee_impact_kick, CHR_HERO_melee_impact_kick | the same three (combo_ground_1 / 3, the enders) |
| a killing punch / kick | **[install]** Dmg_Med, HAP_.._killing_impact, Play_FOL_Enemy_Impact_Death (no CHR_HERO_melee_impact: its filter needs IsDead 0) | the same three (most hits: every hosted hit kills) |
| combo_ground_1 / 2 / 3, enders: the swing | the clip's SoundEvents | Play_Hero_Melee_Whoosh_Kick_Heavy / _Light, _Punch_Light, Play_Hero_Foley_Swoosh_Light / _Medium, HERO_NV_ATTACK_MASTER / _LARGE_MASTER |
| kill_v6 .. v26 (finishers) | the clip's SoundEvents | Pete_Finish_* / CHR_SPIP_Finish_Kill_v23 / 24 / 26, Play_FOL_Hero_Finisher_Impact_01, _Swoosh_Long / _Short, HERO_NV_ATTACK_*_FINISHER_MASTER, HAP_Finisher_Impact_01 / 02, HAP_Finishers_Kicks / Punches / Jump_* / Web_Thwip / Web_Yank, HAP_Finisher_Bass_Drop_*, plus the impact's three |
| stealth_kill_v1 .. v4 (takedowns) | the clip's SoundEvents | HERO_NV_*_FINISHER_MASTER, HAP_Melee_Takedown_Web_Yank / Web_Tension / Throw_* / SpinKick_*, Play_FOL_Enemy_Grabbed_*, the impact's three |

MSM2's side of every row but the first rests on the install's Conduit and clips, not on a take: dev/claude_audio_combat has one unblocked hit.
**One gap found, not fixed**: the event's `HeroAttackTypeName` is always 0 on the host (hero_audio.cpp), but 23 of Peter's clips name an `AudioAttackType`
on the impact payload (UppercutLauncher 7: the KnockUp uppercuts; SwingKick 2; DiveCrash 3; FastKick 11: the wall attacks and iron arms). For those MSM2's
Conduit plays `CHR_SPIH_Melee_Impact_Punch_Launcher` / `_Kick_SwingKick` / `_Punch_DiveCrash` / `_Kick_FastKick` instead of the generic impact, and the
host plays the generic one. The fix needs the payload's nested `AudioAttackType.EnumValue` in the baked clip events (a graph data bake).

## 8. The port and the host

- port/melee/hit_effects.cpp (msm2/hit_effects.h): `ImpactVibration` (0xaf6f70), `ImpactShake` (0xaf6870), `MoveStart` (0x9d3570), `Start` (0x9d36c0),
  `Fov` / `Joint` (0x9d33b0 / 0x9d3420), `Update` (0x9d4930), `FovUpdate` (0x9d4060), `Reset` (0x9d3210), `End` (0x9d3fe0), `Lens` (0x9d3df0).
- gta/plugin/src/msm2host/hit_effects.h: `LoadHitEffectsConfig` (the install's config through assets::ConfigNode) and `HostHitFx` (the component image, its
  start, frame and lens). HostWam (wam.cpp) hands over `HitFxOp`s: the start at CombatCameraStart when a target resolves (with the clip's event), the end at
  CombatCameraMoveEnd, and per impact the vibration level and the shake level (the impact payload image now carries ImpactLevel, OverrideVibration and
  VibrationLevel). Ported::frame updates the component, runs the ops, and adds the offset to the lens the camera shows (and the anim camera blends from).
- tests/host/hit_effects_host.cpp: 26 checks: the install's numbers; a finisher over the press rig (the real HostWam and wam_peter.twam): the start on the
  move's first frame, the lens untouched until 0.0333 s after the impact, Extreme's -12.5 degrees held, the damper bit for bit, the idle return, the
  vibration level (the move's Light; the payload's override; None posts nothing), no shake; and **the take's wall combo**: 126 frames, the lens offset within
  0.145 degrees of the take's on every frame, 0.005 at rest, lowest -7.500.

Stand-ins and what is ours (also in hit_effects.h):
1. The host has no MSM2 combat camera: the kick is added to the hosted follow camera's lens (MSM2's follow camera has none; its combat camera's lens is 80).
2. The phase-out is off (no CombatCameraMover distance), as the take's kicks show it.
3. No custom camera context cancels the kick.
4. The clip record is the current instance of the class the move started with; MSM2 keeps the record while the instance lives.
5. Of a clip with several impacts the last one's time and level are used (the take's Combo_Wall_2); 0x3256dd0's own order is not read.
6. The vibration flag (mgr +0x1188 bit 5) is taken as set; the owner is the local hero.
7. A payload's CameraShakeOverride is not spawned; the four level shakes are spawned only when the baked set (data/gta/tuning/camerashake.tcs) has them:
   gta/plugin/tools/camera_shakes.py now bakes them, **the bake has not been run** (the lead's).
8. Joint tracking, roll, the impact camera context (0xaf5510) and the hit events of 0xaf8640 are not ported.
9. Nothing has run in a game.

## 9. The take to record

Hooks (besides state_enter, hero_update, nav_hero, cam_cm 0x10665a0, cam_lens 0x29851a0, cc_start 0x103a570, cc_solve 0x36a25d0, cc_end 0x103b000, hp_apply
0x342a450, ts_update, and video with sound):
```
hook hfx_move 9d3570            # the hit effects' move start: rdx the Camera, r8 the move
  pre regs
  pre comp rcx 0x120
  post comp @rcx 0x120
hook hfx_arm 9d36c0             # r8 fovLevel, r9 jointLevel, stack: rollLevel, the two entries, fromMove
  pre regs
  pre stk rsp+0x28 0x28
  post regs
  post comp @rcx 0x120
hook hfx_update 9d4930          # xmm1 dt
  max_calls_per_frame 4
  pre regs
  pre comp rcx 0x120
  post comp @rcx 0x120
hook hfx_event 3256dd0          # the clip event lookup: r8 the key (0x9ea2ec8c / 0x5c8c0ec0); which impact of a clip with two
  max_calls_per_frame 16
  pre regs
  post regs
  post ev @rax 0x10
hook hfx_dist 994570            # the CombatCameraMover's distance (the phase-out)
  max_calls_per_frame 4
  pre regs
  post regs
hook hfx_track 9d43b0           # joint tracking (next round's port): the sample, the solve, the camera's turn
  pre comp rcx 0x120
  post comp @rcx 0x120
hook hfx_solve 9d28e0
  pre regs
  pre comp rcx 0x120
  post comp @rcx 0x120
hook hfx_turn 9d3e00            # (component, out, dt, the camera matrix r9)
  pre regs
  pre cam r9 0x40
  post out @rdx 0x40
hook imp_vib af6f70             # the vibration event and the camera shake of an impact
  pre regs
  pre flags rcx+0x1188 2
hook imp_shake af6870
  pre regs
  pre flags rcx+0x1188 2
hook shake_spawn 3361a80        # r8 the config's asset id
  pre regs
hook actor_event 2a3eea0
  pre args reg:rcx,rdx,r8 24
hook cond_sound 29cc9a0
  pre ev rdx 0x80
  pre resp r8 0x160
  pre name [r8+0x148] 64
hook ak_post_event 4d5d620
  pre args reg:rcx,rdx 16
  pre objpos rdx 12
hook ak_set_switch 4d642f0
  pre args reg:rcx,rdx,r8 24
hook rumble_send 2d2b370        # the motion sink's peaks, and the pad's motors (docs/re/rumble.md)
  pre sink rcx 0x18
  pre peaks [rcx+0x10] 16
hook rumble_motor 31c12f0
  pre args reg:rdx,r8,xmm3 32
hook rumble_xinput 3222230
  pre regs
  pre user rcx+0x11c 4
```
fight.py plan, 60 fps, on hunters, each step with the hero within 1.5 m of a standing enemy so the move takes a target: `x@0.4*4,wait:3` three times (ground
combo and ender with targets: the lens, the punch / kick rumble left and right), the same against a wall (the take's wall combo again), `x@0.4*1,wait:2` on an
enemy with a sliver of health (the killing impact's haptics), a held X launcher and its air combo (UppercutLauncher's sound, the air combos'
MeleeCameraTrackJointEvent), `finisher` twice (Kill_v11 and one with an anim camera: the lens through the blends), a takedown from stealth.
