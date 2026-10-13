# MSM2's combat camera: recon and plan (claude-hitfx round six)

What frames a fight in MSM2 and what hosting it takes. Nothing here is ported yet. Tags: **[exe]**, **[install]**, **[take]** dev/hitfx-2, **[inferred]**.

## 1. What the take shows **[take]**

dev/hitfx-2 (59 fps, 11035 frames, the motorpool fight; the combat tracker is in combat on every frame):
- The hero camera's matrix (the one the hit effects turn, `hfx_turn`'s r9, and the mover's camera after `nav_cam2`) stands a median **7.36 m** from the hero
  (1.1 .. 10.1 m; 7 to 8 m on 7848 of 10038 frames). The lens is 80 degrees at rest (`cam_lens`; the hit effects' kicks ride on it).
- The camera manager's two camera handles (cm +0x1a8 / +0x1ac) do not change during the take.
- `nav_cam2` is the hook of 0x999a50, FollowCameraMover's vf14. It fires once a frame through the fight. **That does not mean the follow camera frames the
  fight**: `Camera2::CombatCameraMover`'s vf14 (0x990860) is a jump to 0x999a50 **[exe]**, so the hook fires for either class.
- Correction of docs/re/hit-effects.md (rounds two and three): "the hero camera has no CombatCameraMover" was inferred from the hit effects' phase-out factor
  staying 1. The factor is also 1 with a CombatCameraMover whose distance (+0x568) is beyond the phase-out's begin distance (4.5 m), and the camera stands
  at 7.4 m. Which class the fight's mover is, is **not shown by any take yet**; the hooks of section 4 show it.

## 1b. dev/hitfx-3 settles it: the combat mover frames the fight **[take]**

dev/hitfx-3 (60 fps, 10660 frames, fight:150 then wait:22) has section 4's hooks.
- `ccm_solve` (CombatCameraMover vf23 0x990870) fires from record frame 3410 to the last frame: 20297 calls, **two a frame** on 10028 frames, on one
  object whose vtable is 0x5380020. `ccm_enter` (vf12) fires once, at the start of that stretch. On the 511 frames before it only `nav_cam2` fires: the
  follow mover. So **MSM2's fight camera is the CombatCameraMover**, on the second camera actor (the camera manager's +0x1ac; +0x1a8 is the follow
  camera's; both handles are constant because both actors always exist and the camera system is asked for one or the other).
- `ccm_frame` (0x993100) and `ccm_ctx` (0x9c9760) fire once a frame; one blender.
- The mover's +0x568 (the distance the hit effects' phase-out reads) is 5.0 on the first solves and 7.0 after: the 7.4 m of dev/hitfx-2.
- The words of the mover that change over the take (every tenth frame's image before the solve compared): +0xa6 .. 0xb4, +0x102, +0x109 .. 0x114,
  +0x25c .. 0x280, +0x298 .. 0x29e, +0x2c8 .. 0x2dc, +0x2ee, +0x368 .. 0x388, +0x3ca .. 0x3d0 (the FollowCameraMover part, 0x3d8 bytes), then +0x438 ..
  0x458, +0x538, +0x548 .. 0x56c and nearly everything from +0x570 to +0x800: the dump's 0x800 bytes may be short of the object.
- Why two solves a frame, and what happened at frame 3410, are not looked at.
- The attitude: the combat tracker is in combat on every frame of this take too (attitude_replay: 10640 of 10658 frames exact, 18 a message's, 0 differ),
  so there is still **no end of a fight in any take**: no 5 s, no 1.5 s, no LastEnemyKill context.

## 1c. What makes the combat camera the hero's **[exe, read in part]**

The camera manager's update 0x10665a0 (the hook cam_cm) calls **0x1065590** (375 lines of Hex-Rays), which asks the camera system for the follow camera
(0x105f0e0(cm, blend time, mode): cm +0x1a8) or the combat camera (**0x105eb60(cm, blend time)**: cm +0x1ac) when the one it wants is not the active one
(0x2985910 / 0x2985540 on the camera system 0x9efee10).
- First a mask of reasons for the follow camera (cm +0x1310): the hero's macro flags ([cache+0xa8] +0x4c & 0x3d5004: bit 0; bit 1 with a state that is
  not class 0xb23bcc0), a component at [cache+0x1c0] (0x10cb0d0), and the hero state's class (0xb2544a0, 0xb244ea0 past its time, 0xb235280, 0xb2550a0
  and the web line fire 0xb23f190 only while the combat camera is not the active one, 0xb2407a0, seven classes 0xb25a3d0 .. 0xb25cda0: bits 2 .. 6).
- Without such a reason, the combat camera is wanted when one of these holds: 0x10cb0d0; 0x9d8a90 on the combat camera actor's component 0xae76cb0;
  0x9ca240 or 0x9ca220(blender, 4) on its context blender; cm +0x142c; the CombatCameraManager's mode (0x10395d0) is 2; the global 0xc1e5a60 is 1.
  Else, when the combat camera is already active, a time since cm +0x12c8 keeps it; else 0x8b4a90 on the component cm +0x1314 decides (reason bit 7
  when it says no).
- Then the gates cm +0x1308 / +0x130c, the global 0x99e7658 (2 forces it, 1 follows the decision) and bit 5 of [cache+0x250] +0x76f.
None of the predicates (0x9d8a90, 0x9ca240, 0x9ca220, 0x8b4a90, 0x10cb0d0, 0x10395d0) is read yet: **the rule is located, not known.** For the next
take: `hook cm_select 1065590` with `pre cm rcx+0x12c0 0x180` and `post cm @rcx+0x12c0 0x180` (once a frame) has the reasons' mask and the gates.

## 2. The classes **[exe, install]**

- `Camera2::CombatCameraMover` (vtable 0x5380020, 32 slots, ClassInfo 0xae73370) is a FollowCameraMover (the port has that one: msm2/camera_layout.h, the
  host's camera.cpp) with these slots of its own: vf10 0x9906a0 (reset, 61 lines of Hex-Rays), vf12 0x990180 (enter, 285), vf13 0x9907f0, vf20 0x990f30
  (67), **vf23 0x990870 (the solve, 349 lines)**, vf22 0x991060 (44: the hit effects' turn 0x9d3e00 and lens), vf27 0x991130, vf30 0x990ef0. The solve
  calls 0x993100 (181 lines; only caller) and 0x996a50 (54; also from the enter), the blended context's getter 0x9c9760 and the hit effects' lens 0x9d3df0.
- `Camera2::CombatCameraContextBlender` (vtable slots at 0x9c3400 .. 0x9c3fb0, ClassInfo 0xae767a0): the component the hit effects hold at +0x6c. Its
  blended `CombatCameraContext` (0x320 bytes) is at +0x228 (0x9c9760). Its own update is not located.
- `Camera2::CombatCameraFramingTarget` (vtable slots 0x9872e0 ..) and `Camera2::CombatCamera` (0x986230 ..): not read.
- The configs, reflected: `CombatCameraConfig` (0x830 bytes: ContextBlender, AnimatedSettings, HitEffects, ManualPitchMin / Max, Activation,
  PitchFramingContexts, ZoomToFitEnemiesEntries, PostStickInput, DynamicPitch, CloseCameraPitchBias, PivotTracking, TargetTrackingData, FrustumSize,
  PivotHeightLimiting, AutoRotation (0x1c0 bytes), PreRotateDefaults, LastEnemyKillCameras, PlayerKilledCameras); `CombatCameraContextBlenderConfig`
  (0x1638: ContextGround, ContextGroundWithAirBias, ContextAir, ContextAirWithGroundBias, ContextPerch, ContextBeam, CeilingContext with its blending, 97
  NamedContexts); `CombatCameraContext` (0x320: BaseCameraDistance, BasePivot, BoomMod, FOV, PitchLimits, DynamicPitch, CollisionSource,
  ZoomToFitEnemiesByName, gains, duration, ModifyType kPermanent / kTemporary). In the install: configs/camera/camera_combat_context_blender.config,
  camera_combatstandard_stick.config, camera_combat_animatedsettings.config, camera_combat_custommoves.config, camera_combat_camera_hit_effects.config.
  Values seen: ContextGround pitch settle 10 .. 25 (ideal 17.5), wide 0 .. 40; ContextAir FOV 85, ContextPerch / Beam FOV 80; named "LastEnemyKillMelee"
  distance 3.5 m, FOV 65, 5 s (what claude-yankport saw as the camera coming in to 3.3 .. 3.7 m).
- Not found yet: what makes the combat camera the hero's (the camera manager's choice between cm +0x1a8 and +0x1ac, `CombatCameraConfig.Activation`), and
  the base distance's source (7.4 m in the take).

## 2b. Hand-over (the end of claude-hitfx round seven)

Nothing of the combat camera is ported, nothing has an oracle, nothing is hosted: the follow camera stays. What exists:
- This document; the take dev/hitfx-3 with the mover's image before and after every solve (0x800 bytes), the blended context per frame (0x320 bytes at
  the blender's +0x228) and the framing call's registers.
- Read (Hex-Rays in data/re/ida/decomp): the selection 0x1065590 and its two requests 0x105eb60 / 0x105f0e0 (section 1c); Hero::CombatCameraManager's
  handle cache 0x10387f0 (on the combat camera actor: +0x58 the mover, +0x5c the context blender 0xae767a0, +0x60 0xae76ab0, +0x64 0xae76cb0,
  +0x68 0xc1fe940).
- Not read at all: the solve 0x990870, its helpers 0x993100 / 0x996a50, the enter 0x990180, the reset 0x9906a0, vf13 0x9907f0, vf20 0x990f30, the
  blender's update (not located: its vtable slots are 0x9c3400 .. 0x9c3fb0, its component class 0xae767a0), CombatCameraFramingTarget, the configs'
  loaders.
- First steps for whoever continues: (1) diff consecutive ccm_ctx dumps of dev/hitfx-3 to see which of the context's fields move and when, and find the
  blender's update by the writers of blender +0x228 (re/fieldrefs.py on 0x9c3000 .. 0x9cb000); (2) the mover's size from its allocation (ClassInfo
  0xae73370) before trusting the 0x800 dump; (3) port 0x996a50 (54 lines) first: it is the smallest function with both the enter and the solve as
  callers, a good first oracle; (4) a take in which the fight ends (every enemy down, then 20 s) for the attitude and the last-enemy-kill context, with
  cm_select.

## 3. The plan (more than one round)

1. A take with section 4's hooks: which mover runs, its whole image before and after each solve, the blended context per frame.
2. Read and port in this order, each with an exe oracle (1M cases, hand mutants) and a replay of the take: the context blender's blend (its update, then
   the contexts' selection by ground / air / perch / beam / ceiling and the named contexts' timers); the mover's enter and reset; the solve's helpers
   0x996a50 and 0x993100; the solve 0x990870; vf20 and vf13; the activation rule in the camera manager.
3. The configs from the install at run time (assets::ConfigNode), with the classes' vf10 defaults (the hit effects' config taught that the asset leaves
   defaults out).
4. Host it behind the camera frame in ported.cpp only when the whole update replays against a take; the hit effects (already ported) then ride on it, with
   its phase-out live for the first time. Until then the follow camera stays.

## 4. The hooks for the next take (in re/specs/enemyreact/hit_effects.spec, not recorded)

| hook | address | calls a frame | dumps |
|---|---|---|---|
| ccm_solve | 0x990870 (vf23) | 1 while the combat mover is the hero camera's (0 would settle section 1 the other way) | the mover's 0x800 bytes before and after |
| ccm_frame | 0x993100 | 1 (its only caller is the solve) | the registers |
| ccm_ctx | 0x9c9760 | up to 4 (callers 0x990964, 0x99728f, 0x122f29e, 0x12300cd) | the blended context's 0x320 bytes |
| ccm_enter / ccm_reset | 0x990180 / 0x9906a0 | at a camera change | the mover after |

Two cautions for the recorder: 0x990870 begins with `test rdx, rdx` / `je rel32` (the hook has to move a conditional branch), and 0x9c9760 is an
eight-byte leaf (`lea rax, [rcx+0x228]` / `ret`). If either refuses to hook, ccm_frame and the mover's vf14 (nav_cam2, with a larger dump) are enough
for a first replay. The mover's size is not read: 0x800 is a guess above the +0x568 the hit effects read.
