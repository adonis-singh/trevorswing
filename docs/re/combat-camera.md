# MSM2's combat camera: recon, ports and plan (claude-hitfx rounds six to eight)

What frames a fight in MSM2 and what hosting it takes. Ported so far (section 5): the mover's distance step, framing push, solve, zoom entry pick and vf20. Not hosted: the follow
camera still frames the host's fights. Tags: **[exe]**, **[install]**, **[take]**, **[inferred]**. The state and the next steps: section 2c.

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

## 2c. Hand-over (the end of round eight)

**Ported, oracle clean** (port/camera/combat_camera.cpp, msm2/combat_camera.h; tests/camera/combat_camera_oracle.cpp, 1,000,000 cases, 0 mismatches; the
case counts are each function's share when it was added, the last run's shares are 129824 / 200424 + 100180 + 99530 / 60111 / 59584 / 350347):

| function | what | oracle cases | code mutants (mismatches) | replay |
|---|---|---|---|---|
| 0x996a50 + 0x996fc0 | the boom distance's step and the fit distance's hysteresis | 250130 | out-strict 4518, nan-band 835, gain-swap 488637, ease-always 117011, no-snap 11153 (run when the oracle had only this function) | **every solve that ran** of dev/hitfx-3 .. 7: 10149, 12057, 21726, 2116, 2987 exact, 0 differ (the mover's whole 0x800 dump after) |
| 0x993100 + 0x994f50 / 0x9945e0 / 0x9941f0 | the framing push of the solve's pivot: frustum, planes, plane push | 199947 + 99692 + 99994 | plane3-sign 307873, far-plane-used 89625, push-nan 31549, weight-cap 171313, gain-30 188459, tiny-x 17, aspect 183451, sum-order 362 | none: its inputs are not in the takes |
| 0x996910 | the ZoomToFitEnemies entry for the blended context's name | 60111 | pick-name0 5149, pick-name-kept 14904 | the words it left before every solve that ran of the five takes (49035 of 49035), the unnamed case only: no take's context names an entry, so the name's hash kind (crc32 assumed) is unchecked |
| 0x990f30 (vf20) | the stick's scale and the stick config copy's speeds (the base 0x3343200 is FollowCameraMover_RefreshStickConfig) | 59584 | stick-gain 35643, stick-nan 510, stick-acceltime 40057, stick-turndecel 40705 | none: +0xcc4 / +0xccc are beyond the dump |
| 0x990870 (vf23) | the solve whole | 350237 (254053 ran) | flag-bit 408957, pitch-sign 230625, boom-offset 469915, moved-nan 50832, right-sign 188198, past-limit 652, shortened-nan 974, lens-ungated 70452, unscaled-start 117043 | its distance step only (above); the rest reads the mover beyond +0x800 |

What combat_camera_replay reads from a take: the mover's 0x800 bytes before each solve, dt (xmm2), the snap flag (r9b), the blender's blended
BaseCameraDistance and the second context's BoomMod.IsModified (ccm_ctx), which speed the mover points at. From the install: the ZoomToFitSpeed values
(gta/plugin/src/msm2host/combat_camera.h, LoadCombatCameraConfig). Searched: which of the three rule speeds a rule pointer is (one pointer per take,
pinned to one rule), the second context's BaseCameraDistance (+0x590: never needed modified). The game clock: taken from the first change's +0x570, then
advanced by the recording's frame dt; every later change checks it (233 of 233, 169, 199, 90, 258).

**Read only** (Hex-Rays in data/re/ida/decomp, not ported): the enter vf12 0x990180, the reset vf10 0x9906a0, vf13 0x9907f0 (FollowCameraMover's
0x9999c0, then 0x996910, 0x9975b0, 0x997ea0, 0x996b40), 0x997470, the selection
0x1065590, the two requests 0x105eb60 / 0x105f0e0, the blender's batch 0x9c4340 and enter 0x9cac70 (both call the update 0x9d2360).

**Untouched**: vf13's three large callees 0x9975b0 (351 lines), 0x997ea0 (252: the zoom-to-fit, writes the fit distance +0x554 and the speed pointer
+0x548) and 0x996b40 (185); 0x992d10 (from 0x997470); the blender's update 0x9d2360 and everything under it; the components the enter and reset call
(0x9d7190 / 0x9d7160 on the handle +0xff8, 0x9a7540 on +0xff0 (425 lines), 0x9c2850 / 0x9c2dc0 on +0xff4, 0x9d8e70 on +0x1010); the selection's six
predicates; the config classes' loaders beyond the zoom speeds and FrustumSize.

**State at the end of round nine** (a short round: the worker's context ended): the specs of 4b are committed and the lead records the take; the host's
Hero::Attitude gives phase A the frame before's frame time (msm2::hero::AttitudeFrameTime), checked against dev/hitfx-6 over the 5 s (360 of 360
frames); no new camera port. Everything below is still to do.

**Next steps, in order**
1. The take with combat_camera.spec is the lead's (plan fight:40,walk:25,wait:25; a short second one with combat_camera_blend.spec). When it exists:
   combat_camera_replay has to take the mover's dump at either size (the label `self` is 0x800 in dev/hitfx-3 .. 7 and 0x1130 in the new take: compare
   `min(size)` bytes for the distance step, and run `Solve` whole only on 0x1130 dumps). `Solve`'s inputs in the new take: the image; dt and snap from
   the regs, collide from `stk`; the lens before from cam_lens or the frustum from ccm_planes' `stk` (left = tan * LeftMult, so FramingFrustum's
   lens need not be known: pass the frustum through); the pitch offset from ccm_dir's first call (xmm2 = pitch - offset); the camera actor's position
   from nav_cam2 of the frame before (the node's row 3); the collision's answer from ccm_collide (`out`, `scale`), its arguments (`from`, `off`,
   `out0`, `scale0`) are the check, with ccm_frame's `in` / `out` and the position (nav_cam2's row 3 after FrameB). The offset component's +0x48
   (0xc1fe940) is in no dump: its change is the framing push's difference, checked through ccm_frame.
2. What sets +0xcc4 (vf20's byte: the stick 2.5 times as fast while it is 0) is not read.
3. The blender's update 0x9d2360 (the layout notes of section 1d), then vf13's 0x997ea0 (the zoom rules: conditions on enemies; needs the framing
   targets), 0x9975b0, 0x996b40.
4. The enter and the reset (glue over the above), the selection 0x1065590 with its predicates (section 1e has what the takes show of it).
5. Host only when vf13 + the solve + the blender replay a take whole.

## 1d. The ground work of round eight **[take, exe]**

- **The mover's size is 0x1130** (ClassInfo 0xae73370 +0x78), not 0x800: the dumps of dev/hitfx-3 .. 7 are short by 0x930 bytes. The solve reads
  +0xfb0 .. +0x107c (the target, the collision source, the wanted position, the boom and side offsets, the collision scale), the framing push the
  matrix +0x1018, the handles are at +0xff0 .. +0x1014. The blender is 0x8ed8 bytes (ClassInfo 0xae767a0), the hit effects 0x120.
- **Why two solves a frame**: the mover's FrameA (vf13: FollowCameraMover's 0x9999c0 first) runs the position chain vf23 with dt 0.001, no snap, no
  collision, and FrameB (vf14 0x999a50) with the frame's dt and collision. The combat solve returns at once unless it snaps or collides: FrameA's
  call changes nothing (10148 of 10148 in dev/hitfx-3; 0 changed the image in all five takes). The activation adds a snapped call with dt 0.
- **The blended context** is a CombatCameraContext in the config's layout at the **blender's +0x98** (0x320 bytes: the header's priority, ModifyType,
  blend gains and times from +0x28, BasePivot +0x50, CollisionSource +0xc8, BoomMod +0x130 = blender +0x1c8 (0x9c9730), FOV +0x190 = +0x228 (0x9c9760),
  BaseCameraDistance +0x1d8 = +0x270 (0x9c9710), PitchLimits +0x220, DynamicPitch +0x278, ZoomToFitEnemiesByName +0x2c0 with its Modify byte +0x2b8 and
  the name's hash at +0x2f4; 0x9c9700 returns the whole). A **second CombatCameraContext is at blender +0x3b8**: 0x9c9c40 / 0x9c9b80 return its BoomMod
  (+0x4e8) and BaseCameraDistance (+0x590) for layer 0, and for layer 1 search five layered entries from +0x7670. What it is (the permanent
  modifications?) is not read. So the takes' ccm_ctx dump (blender +0x228 .. +0x548) is the first context from its FOV on, then the second
  context's first 0x190 bytes: it has the blended FOV, distance, pitch limits, dynamic pitch and zoom name, and the second context's header, BasePivot,
  CollisionSource and the start of its BoomMod. Words that move in dev/hitfx-3: the FOV (80 .. 89.9, 1476 changes), the distance (4 .. 8.9, 81 changes:
  it follows the mover's held distance a frame behind), the five pitch limits (4790 changes from frame 5114), DynamicPitch (0.25 .. 0.5), a few
  flags. ZoomToFitEnemiesByName is never modified in any of the five takes.
- **The blender's update is 0x9d2360**: the component's batch update 0x9c4340 (ClassInfo +0x10) calls it with dt times the component's +0x18, and the
  mover's enter through 0x9cac70 (dt 0, the blender's +0x7f set for the call).
- **The frame points** (+0x438, the framing push's): one point of weight 1.0 on every solve of dev/hitfx-3, a second of weight 0.9 on 196; +0x53c
  (framing on) is 1 on all 20297.
- **The zoom speeds**: the mover points at the entry's DefaultZoomSpeed (0.2 / 0.2 / -1.6 / -1.6 / 0.5 s) or at a rule's (dev/hitfx-3: 160 solves on
  "Close Mode - Ground": GainIn -1.3, cooldown 0). ZoomToFitSpeed's class defaults (vf10 0x1ecac70): 1, 1, -3, -3, 0.6; FrustumSize's (0x1ec9790): 0.9
  each. The game clock 0xc10e6e0 advances by exactly the recording's frame dt.

## 1e. The switch to the combat mover and back **[take]** (cm_select, the camera manager's +0x12c0 .. +0x1440 after 0x1065590)

- cm +0x1b8 is the active camera's handle: the follow camera's (cm +0x1a8) or the combat camera's (cm +0x1ac). cm +0x1310 is the mask of reasons for
  the follow camera, +0x142c a byte that is 1 while the combat camera is wanted, +0x12c8 (f64) the clock when it last was.
- dev/hitfx-3: the switch at record frame 3410 is no hero state's (the last state enter is 43 frames before, the first attack 19 frames after).
- dev/hitfx-6 (fight:40, leave:25, wait:25): reasons 0x81 / 0x80 / 0x90 / 0x08 before the fight; at 3860 the mask is 0, +0x142c 1, the combat camera
  active. The leave (stick away, RT, jumps) switches back and forth: follow at 5664 (reasons 0x81: bit 0, the hero's macro flags, and bit 7, 0x8b4a90
  saying no), combat 5694, follow 5729, combat 5845, follow 5906, combat 5977, follow 5978, combat 5983, **follow at 6023 for good**; +0x142c drops
  at 6024 and the mask is never 0 again. The combat mover's solve goes on for 44 frames after its camera stops being the active one (to 6067: the
  blend out of it), and its enter fires at each switch to it (five in this take). On the video Peter is swimming in the river with no combat HUD at
  the end. **The attitude**: the combat tracker leaves combat at frame 6700, Hero::Attitude's +0x70 counts 5 s down and the mode goes 1 -> 0 at frame
  7000 (300 frames): attitude_replay 5887 of 5889 exact, 0 differ, once phase A's frame time is the frame before's (its countdown reads 0xc10e6e8
  before the frame's update; phase B reads the frame's).
- dev/hitfx-7 (fight:40, leave:7, wait:25): combat camera from 4440, follow 5510, combat 5635, follow 5720, combat again from 5796 **to the last
  frame**: the fight does not end. On the video Peter stands on a roof over the yard, the combat HUD and the minimap's red dots still there.
- dev/hitfx-4 and dev/hitfx-5: the combat camera to the last frame; no fight's end (the lead's reading of the videos; the solves replay).
- Not seen in any take: the deactivation by the delay alone (Activation.DeactivationDelaySecs 4 with the enemies gone and the hero on the ground),
  the LastEnemyKill context.

## 4b. Hooks for the next take (each at most twice a frame)

As loadable specs since round nine: **re/specs/enemyreact/combat_camera.spec** (everything below but ccm_blend, with ccm_ctx and cm_select; the ccm_* hooks
left hit_effects.spec) and **re/specs/enemyreact/combat_camera_blend.spec** (ccm_blend alone). Pass with them hit_effects.spec, finisher_feel.spec,
hit_pause.spec, health.spec and data/scratch/claude/fight_min.spec (the union merges: 83 hooks, 84 with the blender). What to drop first if the frame
rate falls is in the spec's header.

| hook | address | calls a frame | dumps |
|---|---|---|---|
| ccm_solve | 0x990870 | 2 (3 at an enter) | `pre self rcx 0x1130`, `post self @rcx 0x1130`, `pre stk rsp+0x28 8` (the fifth argument), regs |
| ccm_enter / ccm_reset | 0x990180 / 0x9906a0 | at a camera change | `pre self rcx 0x1130`, `post self @rcx 0x1130` |
| ccm_vf13 | 0x9907f0 | 1 | `pre self rcx 0x1130`, `post self @rcx 0x1130` |
| ccm_frame | 0x993100 | 1 | `pre in r8 12`, `post out rax 12`, regs |
| ccm_planes | 0x9945e0 | 1 | regs (near, far, left in xmm1 .. 3), `pre m rcx 0x40`, `pre stk rsp+0x28 0x20`, `post planes [@rsp+0x40] 0x60` |
| ccm_collide | 0x334ae60 | 1 or 2 (the follow mover's place calls it too) | regs, `pre off r9 12`, `pre from [rsp+0x40] 12`, `pre stk rsp+0x28 0x28`, `post out [@rsp+0x28] 12`, `post scale [@rsp+0x30] 4` |
| ccm_dir | 0x3128ae0, callers 990870-990ee3 | 2 | regs (yaw, the pitch less the +0xff0 component's offset, in xmm1 / xmm2) |
| ccm_blend | 0x9d2360 | 1 | regs, `pre self rcx 0x8ed8`, `post self @rcx 0x8ed8`: 73 KB a frame, so a short take (60 s) or its own take |
| ccm_ctx, cm_select, cam_cm, cam_lens, nav_cam2, att_phase_b | as now | | |

A plan that ends a fight on the ground would show the deactivation delay: fight until the yard is empty is not reachable (it keeps sending
enemies), so `leave` on foot (no jumps, no RT) to beyond Activation's distances (30 / 50 m), then wait.

## 5. What the ported functions are **[exe]**

- **The distance** (0x996fc0, 0x996a50): the zoom-to-fit rules write a fit distance (+0x554); a difference of HysteresisOut (or -HysteresisIn) to the
  held distance (+0x558), after the cooldown since the last change, starts a change that takes the fit distance with the direction's gain; the boom's
  base distance (+0x564) eases to the goal (+0x568: the held distance, or the second context's distance when modified) by ExpDecay, or takes the
  blended distance when that one is modified. The enter's snap byte (+0x57c) removes the bands for one step.
- **The framing push** (0x993100): a frustum of the camera's lens narrowed by the config's FrustumSize, in the frame +0x1018; each frame point outside
  it pushes the pivot by ExpDecay(0, length, -10 - 30 Sat(length 4/3), dt) of twice its weight (capped at 0.5) times its plane distances.
- **The solve** (0x990870): the lens = the blended FOV in radians plus the hit effects' offset (0x9d3df0), through the camera's setter; the distance
  step; the place = target (+0xfb0) - view(yaw, pitch - the +0xff0 component's +0x360) in the mover's basis x (distance + the BoomMod offset +0x1058),
  relative to the camera actor; the framing push (its change goes into the camera actor's component 0xc1fe940 +0x48); a shift along the level view's
  right by +0x105c; the wanted position (+0xfe0); the camera collision from the source +0xfd4 (0x334ae60, scale kept at +0x107c, the two bytes +0x1078
  / +0x1079); the camera actor's node takes source + collided offset.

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
