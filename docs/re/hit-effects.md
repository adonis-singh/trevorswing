# Hit effects: what MSM2 does at a melee impact besides the hit pause and the slow motion

MSM2 1.131.0.0. Rounds one and two (claude-hitfx, 2026-10-12 / 13; round two: the classes' real defaults, joint tracking and roll, the special impact
sounds, the take's spec). Tags: **[exe]** read in the disassembly / Hex-Rays (RVAs), **[oracle]** run against the exe,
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
| joint tracking and roll | the same component turns the camera after the hero's `cameraTarget` joint: yaw about +Y, pitch about the camera's X row, a roll against the yaw's speed (section 5b) | 77 of 82 nodes enable it | ported (oracle), hosted on the rendered camera; the take's roll (0.6 to 0.85 degrees) is seen, not replayed: the take has no joint |
| impact sounds | ApplySounds 0xaf6ac0 -> the victim's Conduits; the clip's SoundEvents | | the event now carries the clip's AudioAttackType: the launcher's, swing kick's, dive crash's and fast kick's own impact sounds (section 7) |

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
- FOVDefaultBlendTimes: RelativeStartTime 0.0333, BlendInDuration 0.0667, RelativeEndTime 0.5; BlendOutDuration is not in the asset: the class default
  **0.7**. FOVChangePhaseOut: PhaseOutTargetPercent 0.33; the distances are not in the asset: the defaults **4.5 m** (start) and **3.5 m** (full).
- **Class defaults [exe]**: each class's SetDefaults is its vf10 (round one read vf12, which only clears names and arrays, and wrongly took every absent
  number as 0). CameraHitEffectsFOVBlendTime 0x1dcb0c0: 0 / 0.1 / 0.6 / 0.7. CameraHitEffectsCameraDistancePhaseOut 0x1dcaf90: 4.5 / 3.5 / 0.15.
  CameraHitEffectsFOVNamedEntry 0x1dcb110: FOVChange 0, no custom blending. CameraHitEffectsJointTrackingNamedEntry 0x1dcb190: yaw, pitch and roll scale
  1, MaxRoll 2, TrackInCameraSpace and OverrideResetGainValues off, ResetGain -2.8, ResetRollGain -5. CameraHitEffectsConfig 0x1dcafd0:
  JointTrackingMaxDegreesPerFrame 1.5 (asset 1000), YawSpeedToRoll 0.1, ResetGain -2.8, ResetRollGain -2.8 (asset -5), MinDistanceToCamera 3.5.
- Joint entries: kImpact_Light yaw 0.7 pitch 1 roll 1 max roll 1.5; Medium 0.9 / 1.2 / 1.5 (max roll the default 2); Heavy 1.2 / 1 / 2, 2.5; Extreme 1.8 / 1 / 2, 3;
  and named ones (WebYank_Direction overrides the reset gains: -1.5 / -5; two WebSling entries name TrackInCameraSpace false, the default).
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
  The phase-out factor is 1 on all three. 0x9d36c0 phases a narrower lens out only when the camera's actor has a CombatCameraMover, and the hero camera's
  mover in this take is a FollowCameraMover (its vf14 0x999a50, the hook nav_cam2, runs every frame of the fight): no phase-out **[inferred; the new
  take's hfx_arm +0xfc settles it]**. With a CombatCameraMover the factor would be 1 beyond 4.5 m and 0.33 inside 3.5 m.
- The three ground combos without a synced guest (Combo_Ground_1 hits at 3571, 4459, 5301; Combo_Ground_3 at 4518): **the lens stays at 80.00000**. The moves
  have FOVLevel Light / Medium, so the effects were not started: 0x103a570 starts them only for a move with a target **[inferred: the move's target list is
  not in the take]**; a custom camera context would cancel them too.
- cam_cm +0x1c0 is the manager's level yaw frame (its pitch is exactly 0 on every frame of the take), not the rendered camera: round one read "no roll, no
  shake" from it. The rendered camera is the camera actor's matrix after FollowCameraMover vf14 (nav_cam2): section 5b. That these moves do not shake rests on
  the install (no ApplyCameraShake), not on a matrix.

**Oracle [oracle]** (round two's run, tests/melee/hit_effects_oracle.cpp, 1,000,000 cases, 2,693,356 checks, 0 mismatches): 99,911 cases of 0xaf6f70 (46,972
posted), 100,276 of 0xaf6870 (45,554 spawned), 199,852 of 0x9d3570 with 0x9d36c0, 0x9d33b0 and 0x9d3420 (47,641 took a FOV entry, 7,992 of them phased out),
219,174 of 0x9d4930 with 0x9d4060 and 0x9d3210 (FOV state 0 / 1 / 2 / 3 / other: 64,137 / 42,012 / 41,873 / 41,764 / 29,388; 17,894 resets) and the lens
0x9d3df0, 40,065 of 0x9d3fe0, 160,336 of 0x9d43b0 and 180,386 of 0x9d3e00 with 0x9d28e0, 0x311b050 and 0x311a840 (108,748 solved a step, 54,173 of them in
camera space): component images and the turned matrix compared. A quarter of the tracking cases take any float (NaN, infinities, signed zeros). The two event
objects' payload deserialization is not run (the stub constructors write the three fields the function reads). The static identity matrix 0xa019980 is
written by the test: the file holds its first float only (the game's initializers fill it), which first showed as 135 false mismatches in 30,000 cases.
Hand mutants, at 300,000 cases each. Round one, killed: the blend-out's `age <= out` as `<` (864 mismatches), the start accepting a NaN impact time (1,038),
the vibration ignoring OverrideVibration (17,212). Round two: the solve's pull-back test `>=` as `>` killed (3), the roll target's clamp order killed
(24,219), the sample's step threshold `> 0.01` as `>=` **survived** (no random step is exactly 0.01).

## 5b. Joint tracking and roll **[exe, oracle, take]**

- **Sample** 0x9d43b0(component), the component's pre-update: clears the step (+0xa0); without the clip record or with the joint state (+0xcc) 0 that is
  all. Else: the hold flag +0xbc = the tracked actor's AnimController +0x48 bit 12; the joint `cameraTarget` (0x6fa4c3e9) in the hero's model space: its
  matrix's translation by 0x2b15dc0, or the clip's own pose of it at the clip's time (0x28da300) when the record's +4 has bit 20 or 21 or the dword
  0x9efc0e4 is 2; P = QuatToMat4(controller +0x5b4, position +0x5c4) x QuatToMat4(+0x5d4, +0x5e4) (0x311e5a0, 0x31151c0); sample (+0x88) = the joint
  through P's rotation; the joint as read goes to +0x94. The first sample (+0xad 0) only becomes the last sample (+0x7c). Later ones: step (+0xa0) =
  (sample - last) x InverseAffine(P)'s rotation (0x3117860), and +0xac is set when a component of the step is above 0.01.
- **Solve** 0x9d28e0(component, dt, camera matrix), called by the turn: needs the camera node, dt > 0 and a pending step (+0xac, cleared). The joint and the
  step go to the world through the tracked actor's matrix. With TrackInCameraSpace (+0xae): in the camera's frame, the camera first pulled back along its
  Z row until the joint is `JointTrackingMinDistanceToCamera` ahead; yaw = the wrapped difference of Atan2(x, z) of the joint now and one step ago, pitch
  that of their elevations (0x4c15d0). Without it (every entry of the install): in a level frame at the camera (0x311dec0 with +Y and the camera's Z row),
  pulled back the same way; the step's part along +Y gives the pitch, the rest the yaw, both scaled by the frame's Y against the camera's Y row. Then
  `limit = dt x JointTrackingMaxDegreesPerFrame x 0.5236`; +0xb4 (yaw) += clamp(yaw x YawScale, +-limit); +0xb8 (pitch) += clamp(pitch x PitchScale,
  +-limit); and unless the hold flag is set, the roll +0x110 = ExpDecay(roll, clamp(-(that yaw / dt) x YawSpeedToRoll x RollScale, +-MaxRoll),
  -|JointTrackingResetRollGain|, dt).
- **Turn** 0x9d3e00(component, out, dt, camera matrix): the solve, then the camera's rotation rows turned by the yaw about +Y (0x311b050), by the pitch
  about its own X row and by the roll about its own Z row (0x311a840: Rodrigues about the normalized axis); the translation is the camera's. Callers: the
  hero camera's mover FollowCameraMover vf14 0x999a50 (the base mover's update, then the turn written to the camera actor: an overlay, the mover derives
  the next frame's matrix from its own yaw and pitch), and 0x991060 / 0x99aae0.
- Each update (section 5) pulls the yaw and pitch back toward 0 at the reset gain (+0xb0: the entry's with OverrideResetGainValues, else the config's
  -2.8) and, once the move's tracking is off, the roll at its gain (+0x11c: the config's -5).
- **The take [take]** dev/hitpause-1, nav_cam2 (the camera actor after 0x999a50): the roll goes 0 -> -0.22, -0.49, -0.635 degrees over 3984 .. 3992 (after
  Combo_Wall_1's hit; it stands from the next move's start, when the joint state is set again and the roll's own damper does not run), -0.63 -> +0.72 over
  4016 .. 4026 (Combo_Wall_2), +0.72 -> -0.85 over 4050 .. 4064 (Combo_Ground_3), then back to 0. The yaw and pitch the tracking adds cannot be told from
  the camera's own motion there, and the take has neither the joint nor the component: no replay. The new take's hfx_track / hfx_solve / hfx_turn give one.
- Not read: what the AnimController's two transforms at +0x5b4 / +0x5d4 are and what sets its +0x48 bit 12.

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
**The gap round one found is closed**: 23 of Peter's clips name an `AudioAttackType` on the impact payload (UppercutLauncher 7: the KnockUp uppercuts; SwingKick
2; DiveCrash 3; FastKick 11: the wall attacks and iron arms), and the event's `HeroAttackTypeName` (+0x144) is the crc32 of that value (ApplySounds copies
the payload's +0xb4, the nested Dynamic_Enum_Value_Type.EnumValue's stored crc). For those MSM2's Conduit plays `CHR_SPIH_Melee_Impact_Punch_Launcher` /
`_Kick_SwingKick` / `_Punch_DiveCrash` / `_Kick_FastKick` (with the haptic, without the pan switch) instead of the plain impact. The host sent 0; it now
sends the value the baked clip events already hold (field 0xa7cf9ee5; anim/graph_data.py flattens nested payload objects), through
`ImpactConduitEvent` (conduit.cpp). tests/host/impact_sound_host.cpp: 9 checks against the install's Conduits (plain punch and kick with their pan, the four
named types, a killing uppercut).

## 8. The port and the host

- port/melee/hit_effects.cpp (msm2/hit_effects.h): `ImpactVibration` (0xaf6f70), `ImpactShake` (0xaf6870), `MoveStart` (0x9d3570), `Start` (0x9d36c0),
  `Fov` / `Joint` (0x9d33b0 / 0x9d3420), `Update` (0x9d4930), `FovUpdate` (0x9d4060), `Reset` (0x9d3210), `End` (0x9d3fe0), `Lens` (0x9d3df0), `Track`
  (0x9d43b0), `Solve` (0x9d28e0), `Turn` (0x9d3e00), `TurnY` (0x311b050), `TurnAxis` (0x311a840); the config structs carry the class defaults.
- gta/plugin/src/msm2host/hit_effects.h: `LoadHitEffectsConfig` (the install's config through assets::ConfigNode) and `HostHitFx` (the component image, its
  start, frame and lens). HostWam (wam.cpp) hands over `HitFxOp`s: the start at CombatCameraStart when a target resolves (with the clip's event), the end at
  CombatCameraMoveEnd, and per impact the vibration level and the shake level (the impact payload image now carries ImpactLevel, OverrideVibration and
  VibrationLevel). Ported::frame samples the cameraTarget joint of the hero's pose while a move tracks, updates the component, runs the ops, turns the
  rendered camera's matrix, and adds the offset to the lens the camera shows (and the anim camera blends from).
- tests/host/hit_effects_host.cpp: 34 checks: the install's numbers with the class defaults; a finisher over the press rig (the real HostWam and
  wam_peter.twam): the start on the move's first frame, the lens untouched until 0.0333 s after the impact, Extreme's -12.5 degrees held, the damper bit for
  bit, the idle return, the vibration level (the move's Light; the payload's override; None posts nothing), no shake; the tracking on a sliding joint (the
  camera yaws 1.48 degrees after a joint 6 m ahead that moves 1/3 m sideways, rolls 0.54 degrees against it, no pitch, all back to 0 after the move); and
  **the take's wall combo**: 126 frames, the lens offset within 0.145 degrees of the take's on every frame, 0.005 at rest, lowest -7.500.

Stand-ins and what is ours (also in hit_effects.h):
1. The base lens and matrix are the hosted follow camera's (MSM2's hero camera in a fight shows 80 degrees).
2. The phase-out is off: no CombatCameraMover (section 5's take).
3. No custom camera context cancels the kick.
4. The clip record is the current instance of the class the move started with; MSM2 keeps the record while the instance lives.
5. Of a clip with several impacts the last one's time and level are used (the take's Combo_Wall_2); 0x3256dd0 hands the search to 0x28d7820 / 0x2938e10
   over the whole clip, whose pick among several is not read: the new take's hfx_arm +0xdc settles it.
6. The vibration flag (mgr +0x1188 bit 5) is taken as set; the owner is the local hero.
7. A payload's CameraShakeOverride is not spawned. The four level shakes are in the baked set since the lead's rebake (42 shakes).
8. The tracked actor's AnimController transforms are taken as identity and its hold flag as clear; the turn is applied to the rendered camera only (MSM2
   writes it to the camera actor, whose matrix the hero's controls read); the joint is the current frame's pose (which frame's pose the pre-update sees is
   not known).
9. The impact camera context (0xaf5510) and the hit events of 0xaf8640 are not ported.
10. The joint tracking has not run in a game; the lens kick has (the lead's hfx-combo and hfx-whiff sessions of 2026-10-13).

## 9. The take to record

The hooks are re/specs/enemyreact/hit_effects.spec (16 hooks; its header names the specs to record it with and the plan). No hot function is hooked: a first
version with 0x3256dd0, 0x29bd7b0, 0x2b15dc0, 0x2b16f20 and 0x28da300 behind `callers` ranges and 0x2a3eea0 ran the fight at about 5 fps. What it settles:
which moves start the effects and with which entry, impact time (+0xdc) and phase factor (+0xfc); the component per frame (hfx_update); the tracking's
sample, solve and turn with the joint (+0x94), the sample after the AnimController's transforms (+0x88) and the hold flag (+0xbc); the impact's vibration
and shake flags; the victim's Conduit sounds; the motors' levels at a hit. The rendered camera is nav_cam2 (fight.spec).
