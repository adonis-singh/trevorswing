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
