# MSM2's combat camera: recon, ports and plan (claude-hitfx rounds six to fourteen)

What frames a fight in MSM2 and what hosting it takes. Ported so far: of the mover (section 5) the distance step, framing push, solve, zoom entry pick, vf20, vf13's three steps (the framing targets, the pivot, the collision source) and the frame points; of the
context blender (section 6) the update 0x9d2360 whole: the base context's and the external state's steps, the put, the lookup, the puts' start, the six channels, BoomMod's mix, the blend 0x9d1180 round them and the ceiling mix. Not hosted: the follow camera still frames the host's fights. Tags: **[exe]**,
**[install]**, **[take]**, **[inferred]**. The state and the next steps: section 2c.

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
  (0x1638: ContextGround, ContextAirWithGroundBias, ContextGroundWithAirBias, ContextAir, ContextPerch, ContextBeam, CeilingContext with its blending, 97
  NamedContexts); `CombatCameraContext` (0x320: BaseCameraDistance, BasePivot, BoomMod, FOV, PitchLimits, DynamicPitch, CollisionSource,
  ZoomToFitEnemiesByName, gains, duration, ModifyType kPermanent / kTemporary). In the install: configs/camera/camera_combat_context_blender.config,
  camera_combatstandard_stick.config, camera_combat_animatedsettings.config, camera_combat_custommoves.config, camera_combat_camera_hit_effects.config.
  Values seen: ContextGround pitch settle 10 .. 25 (ideal 17.5), wide 0 .. 40; ContextAir FOV 85, ContextPerch / Beam FOV 80; named "LastEnemyKillMelee"
  distance 3.5 m, FOV 65, 5 s (what claude-yankport saw as the camera coming in to 3.3 .. 3.7 m).
- Not found yet: what makes the combat camera the hero's (the camera manager's choice between cm +0x1a8 and +0x1ac, `CombatCameraConfig.Activation`), and
  the base distance's source (7.4 m in the take).

## 2c. Hand-over (the end of round seventeen)

**Ported, oracle clean.** The mover: port/camera/combat_camera.cpp, msm2/combat_camera.h, tests/camera/combat_camera_oracle.cpp (1,000,000 cases and 200,000 more
of each of 0x996b40, 0x9975b0, 0x997ea0, the frame points and, since round fourteen, the zoom-to-fit rules' frame: 6,221,839 checks, 0 mismatches; run once with 5,000,000:
1,000,000 cases of each of the five, 31,101,041 checks, 0 mismatches; the case counts of the rows above 0x996b40 are each function's share of the first 1,000,000). The blender: port/camera/combat_context_blender.cpp, msm2/combat_context_blender.h,
tests/camera/combat_context_blender_oracle.cpp (**2,000,000 cases, 8,566,306 checks, 0 mismatches** since round twelve; the shares of the rows up to 0x9cf4c0 are those of the 1,000,000-case runs in which each function was added). Replays: tests/host/combat_camera_replay.cpp (thirteen takes; **since round fourteen vf13's three steps with their inputs read on dev/camera-7, since round fifteen on dev/camera-8 too**) and
tests/host/combat_context_blender_replay.cpp (dev/camera-2, 4, 6). **Since round fifteen the zoom-to-fit rules' frame replays on dev/camera-8 with the rules' answers read, and the rules' conditions and actions are ported** (the rows 0x996760 and 0x993500; their oracle is tests/camera/combat_camera_rules_oracle.cpp, a test of its own: `combat_camera_rules_oracle`). **Since round sixteen the CloseMode condition and the shape test are ported too (the rows 0x9962a0 and 0x2af2560: the same test runs the exe's three with their callees real before its stubs go in), the fit distance comes out of the port alone on every call of dev/camera-9 (the row 0x998350), and the source list's filler is ported (the row 0x9972e0; its oracle is `combat_camera_sources_oracle`, a third test).** **Since round twelve the blender's update replays whole on every update of the three takes** (3508, 6194, 6008; 0 differ), with the install's config. **Since round eleven's takes** the solve also replays whole on dev/camera-4 / 5 / 6 (4627, 1063,
2143 solves, 0 differ; the push moves the pivot on 21 of camera-5's) and the blender's update from its blend on (0x9d1180 with the six channels and BoomMix, then
0x9d18c0) after **6141 of 6141 and 5955 of 5955 updates** of dev/camera-4 and 6 that put no context on (53 left out in each); the table's replay column has the
numbers of dev/camera-1 .. 3. Even these fights ease by gains only: the timed curve, a hold time's end, 0x9d2410 and BoomMod's clamp are still seen by the
oracle alone (the same mutants survive the replay).

| function | what | oracle cases | code mutants (mismatches) | replay |
|---|---|---|---|---|
| 0x996a50 + 0x996fc0 | the boom distance's step and the fit distance's hysteresis | 250130 | out-strict 4518, nan-band 835, gain-swap 488637, ease-always 117011, no-snap 11153 | every solve that ran of dev/hitfx-3 .. 7 (10149, 12057, 21726, 2116, 2987; the mover's 0x800 bytes) and, inside the solve, of dev/camera-1 .. 3 |
| 0x993100 + 0x994f50 / 0x9945e0 / 0x9941f0 | the framing push of the solve's pivot: frustum, planes, plane push | 199947 + 99692 + 99994 | plane3-sign 307873, far-plane-used 89625, push-nan 31549, weight-cap 171313, gain-30 188459, tiny-x 17, aspect 183451, sum-order 362 | dev/camera-1 .. 3: the frustum (ccm_planes' six arguments), the six planes and the pivot out from the pivot in on **8639 of 8639** solves; the push moves the pivot on 13 of them (all in camera-3) |
| 0x996910 | the ZoomToFitEnemies entry for the blended context's name | 60111 | pick-name0 5149, pick-name-kept 14904 | the words it left before every solve that ran of the eight takes, the unnamed case only (no take's context names an entry) |
| 0x990f30 (vf20) | the stick's scale and the stick config copy's speeds | 59584 | stick-gain 35643, stick-nan 510, stick-acceltime 40057, stick-turndecel 40705 | none (not hooked) |
| 0x990870 (vf23) | the solve whole | 350237 (254053 ran) | flag-bit 408957, pitch-sign 230625, boom-offset 469915, moved-nan 50832, right-sign 188198, past-limit 652, shortened-nan 974, lens-ungated 70452, unscaled-start 117043; against the replay (camera-3): shortened-strict 13, pitch-sign 2508, push-gain 13 solves differ | **whole on dev/camera-1 .. 3: 4060, 1357, 3222 solves, 0 differ**: the mover's 0x1130 bytes after, the collision's five arguments, the position the camera actor's node has after FrameB |
| 0x996b40 with 0x993460 | vf13's last step (CollisionSourceStep, LimitHeight): the collision source +0xfd4 from the hero's matrix, the offset component 0xc22b320, the blended CollisionSource and the ceiling's limit (PivotHeightLimiting) | 200000 (after the others) | source-zero-test 370, source-local-axes 54420, source-held-swap 195678, source-joint-edge 9269, source-near-from 33803, source-no-along 136717, source-offset-world 131224, limit-floor-default 4924, limit-order 20159, limit-nan-order 1215 | dev/camera-4 / 5 / 6: the write set only (4627, 1062, 2142 calls). **dev/camera-7, inputs read: 2820 of 2832 calls whole** (2 without a dump; **10 not replayed**: on 375 calls of a finisher the source's x and z are not the actor's; 365 replay with that x and z taken from the image after, 10 are an ulp or two off in the height under a hero whose up is not 1: the node's own matrix, which vf11 copies from +0x78, is in the dump for 8 bytes). Read: the actor's matrix, the blender's blended CollisionSource, 0x993460's answer. Searched: held or not. **0x993460 itself is not replayed** (its answer is read; it never changes the height in the take). Against this replay: source-near-from 75 calls, source-joint-far 687, source-joint-edge 399; source-no-along survives. **dev/camera-8 (the node's own matrix read, +0x78 of the 0xc0-byte dump): 3320 of 3321 calls whole** (1 without a dump), none open: the node's matrix is not the actor's on 320 calls of a finisher, and with it they replay, so round fourteen's ten open calls were that. On 80 calls of a launch the source's x leaves the node's by up to 0.45 m and eases back: the offset component 0xc22b320, in no dump, its x and z **searched** (taken from the image after; only the height is checked there). **0x993460 with the ground component's probe read: 6642 of 6642 calls** (a floor on all, a ceiling on 542) with PivotHeightLimiting's class defaults 0.5 / 0.5 (vf10 0x1ec9ab0; since round sixteen from the loader: Config::groundLimit / ceilingLimit); the height is never lowered in that take. **dev/camera-9 (the garage's ceiling): 0x993460 7000 of 7000 calls, under a ceiling on 3428, the height lowered on 41: the two limits are seen by a take now. 0x996b40 3496 of 3500 whole** (4 without a dump). The offset (the actor's **MoverStandard** 0xc22b320, +0x4c with the byte +0x89; in no dump: the lookup is Actor_FindComponent, too hot to hook) is **searched** in three steps: none (3051 calls); the one the image after shows in x and z, in the world's axes (423); the node's place less the actor's in the world's axes (the 22 calls of a knock-down, frames 4608 .. 4629, where the hero's up is tilted and its share moves x too: exact there, and not the rule elsewhere) |
| 0x9975b0 | vf13's second step (TrackTargets): the main target's pick (the framer component's, the lock's, the attack component's, the one kept) and the framing targets +0x580 from the source list +0xa04 | 200000 (1,000,000 in the long run) | track-framer-edge 4546, track-lock-nan 444, track-attack-lockmode 19325, track-attack-nomax 150, track-last-edge 119, track-hold-always 70320, track-stale-list 46580, track-main-filtered 108514, track-vertical-unit 68551, track-cap 760, track-pitch-sign 93748, track-pitch-most-swap 271, track-held-kept 98516, track-stamp-byte 96081, track-stamp-now 22621; against the replay: attack-nomax, stale-list, main-filtered, pitch-sign and stamp-now fail it, the other ten survive it (the pick's inputs are searched, the components are in no dump, no call has 32 targets) | dev/camera-4 / 5 / 6 with searched inputs: 4620 of 4621, 1056 of 1058, 2140 of 2140 (round thirteen's replay; it fails 6 calls of dev/camera-7, where the lock is not valid and the attack component names the target). **dev/camera-7, inputs read: 2830 of 2830 calls whole**: 53776 targets built, 1036 main targets placed by 0x9952d0 (its answer and its writes read from ccm_tmain), no source within the distances left out. Read: the lock's mode, target and clock, the framer's target, the attack component's answer and clock, every place, the clocks and the frame number. Searched: 0x9d9300's answer ("no" needed on 6 calls) and 0xf27050's target. Not in a dump: the framing target components. Against this replay: track-lock-valid-ignored 6 calls, track-last-edge 112, track-hold-always 5, track-stamp-now 922, track-entry-distance and a halved config distance by the sources then built; track-framer-edge, track-lock-nan, track-attack-lockmode, track-vertical-unit, track-cap, track-pitch-most-swap, track-max-distance (50 m: the entry's 35 m drops first), track-main-filtered and track-attack-max survive it. **dev/camera-8 (no ccm_tpos): 3320 of 3320 calls with the pick's inputs read and the places searched** (the hero's among nav_hero's of three frames, a built source's from the image after); round thirteen's replay with a searched pick fails 20 of these calls and no longer runs on takes that have ccm_tmain |
| 0x997ea0 with 0x9d5ea0 | vf13's third step (PivotTrack, PivotBlend): the pivot +0xfbc = the camera actor's place + the blended BasePivotOffset in the hero's axes, lowered toward the ground by the context's screen share, the pivot component's blend, the ceiling's limit, the copy to the target +0xfb0. **Not the zoom rules** (rounds eleven and twelve named it so from its place in vf13) | 200000 (1,000,000) | pivot-sum-order 16161, pivot-ground-unfound 29212, pivot-reach-floor 6921, pivot-floor-10 405, pivot-sidehold-nan 1327, pivot-shift-sign 10692, pivot-gain 138107, pivot-ground-eps 23088, pivot-clamp-unfound 35803, pivot-no-limit 10015, pivot-snap-never 26559, blend-limit-negative 29606, blend-fraction-unclamped 7417 | dev/camera-4 / 5 / 6: the write set only (4627 / 1062 / 2142 calls). **dev/camera-7, inputs read: 2832 of 2832 calls whole** (2 snaps; the pivot lowered toward the ground after 2200). Read: the hero's matrix, the camera actor's place, the blended BasePivot, the ground's height as ProfileStep got it, the offset component's y, the pivot component and its config, the lens the last solve set, 0x993460's answer. Searched: found-or-not where the ground's height is the base's own (1690), the aspect (another than the last solve's on 33). 0x9d5ea0 on its own 2832 of 2832, **the blend never on**. Against this replay: pivot-gain 1586 calls, pivot-ground-eps 1, pivot-shift-sign 305, a lens not divided by the aspect 530; pivot-reach-floor, pivot-floor-4, pivot-sum-order, pivot-sidehold-never, pivot-ground-unfound, pivot-clamp-unfound, pivot-no-limit and blend-fraction survive it (no ceiling, no blend, no side hold in the take). **dev/camera-8: 3321 of 3321 calls whole with the node's own matrix read** (the enter's snap needs it: the node's axes are not the actor's there) **and the ground component's found byte and height read** (3320; the snap's height is the image's): nothing searched but the aspect (26 calls) |
| 0x997470 with 0x992d10 | the frame points +0x438 (FramePoints, FramePointsOf): the hero's top point (a joint, else 1.2 m up) at weight 1 and, from 4 m of distance with the hero's component 0xb244ea0, a middle one at 0.9 | 200000 (1,000,000), half of them 0x992d10 on its own | points-single-edge 2821, points-mid-weight 50329, points-top-height 67225, points-ramp-from 21497, points-cap 8774, points-flat-half 15871 | none: its callers (the enter, the batch function 0x991370, 0x997170) are not hooked on their own. The takes' images agree in kind (one point of weight 1.0, a second of 0.9: section 1d) |
| 0x998350 with 0x994b50 | the zoom-to-fit rules' frame (ZoomFit, PlaneFit; the batch function 0x9912d0 calls it): the three rule lists' order, the close mode's byte and clocks, +0x1088, the speed's choice, DefaultDistance, the bonus for the framing targets off the screen. **The conditions 0x996760 / 0x995bf0 and the actions 0x993500 are stubs in the oracle and the caller's in the port (FitWorld): not ported** | 200000 (1,000,000), 30,000 of them 0x994b50 on its own | fit-default-every 206613, fit-close-every 190883, fit-close-speed-ungated 7273, fit-always-speed-ungated 19710, fit-rulefit-ungated 20330, fit-rulefit-close 59592, fit-close-start-always 49125, fit-close-end-swap 30543, fit-close-byte-kept 30543, fit-default-edge 8454, fit-bonus-rule-order 3885, fit-bonus-flag 5936, fit-bonus-edge 39, fit-frame-position 2971, fit-no-rise 12731, fit-reach-edge 3693, fit-reach-linear 16809, fit-farthest 54306, fit-grow-edge 2025, fit-bonus-uncapped 8532, fit-no-sentinel 29978, plane-far-used 119, plane-floor 13271, plane-sign 51354, plane-max-swap 4400, plane-w-order 7333; **0, equivalent**: fit-frame-w (0x9945e0 does not read the position row's w), fit-min-swap (0x994b50 never returns a NaN), plane-behind-edge (a point on a plane gives a zero or, over a zero, a NaN the max drops), plane-along-first (the first plane's sum has its two products in the other order: a difference only between two NaNs of different payloads) | **dev/camera-8, the rules' answers read: 5613 of 5613 calls with an entry whole** (the mover's 0x1130 bytes; 276 of 276 without an entry leave the image). Read: the entry (its numbers and rule counts are the install's), every 0x996760 answer and every 0x993500 call (87086 calls in the port's order), the framing frustum as 0x9945e0 got it inside the call (its planes of the frame matrix at the pivot: 5613 of 5613). Taken from the image after: +0x10a8 .. +0x112f, which the CloseMode condition writes (changed on 40 calls). The default rule applies on every call, an always-enforced rule (the sixth: a kSlayer within 10 m, ClampMinimum 5) on 2891, a close rule never; **the bonus for targets off the screen raises the distance on 2685 calls**; no rule's speed, no close mode, so the clocks are not seen. **dev/camera-9 (ccm_cond, ccm_close), by the port ALONE: 5029 of 5029 calls with an entry whole** (342 without one): RuleApplies with ShapeFacts (the port's shape test and CloseMode condition) and RuleAct on the mover, nothing taken from the image after; the take's 70406 answers of 0x996760 and 70406 of 0x995bf0 (no condition asked that the take did not ask), the close words after the CloseMode condition (5029 of 5029), every action's distance and answer (7745), the order. The close mode is on after 57 calls (its clocks written on 2, a rule's speed on 57), the sixth always-enforced rule applies on 2659, the bonus on 398. Read: the mover before, the entry, the frustum, the blender's base context name, the game clock (ccm_blend's clock dump of the frame), the node's place (its own matrix's, +0xa8 of ccm_zoom's dump at the last vf13 before: vf10 0x985f50 returns it; the next vf13's and the neighbouring frames' clocks were never needed). **Derived**: the framing target components' stamps (the clock of the last 0x9975b0 that built the target as the main one or from a source with its seen byte; more than 0.1 s old on 3722 lookups, never stamped on 5331) and the enemy-class facts (an actor is of a rule's class unless a no of that rule had it in the shape). Read: rage mode and grabbed (the condition's own answer). **What the take does not check**: the sphere (rule six's 10 m: a radius of half or of 1.1 times replays the same, the derived class facts bend with the shape), the shape's height and forward offsets, the stamp's 0.1 s (0.001, 0.05 and 0.2 replay the same: a stamp is this frame's or old) |
| 0x996760 with 0x995bf0 | a rule's conditions (RuleApplies): the list of target indices (none past 32 targets), every condition in order until one fails, the DebugState words; the twelve condition classes; the CloseMode one's own function 0x9962a0 and the shape test are RuleFacts::CloseMode / ::InShape, **ported in round sixteen (the rows below; ShapeFacts joins them)**. What a condition reads outside the mover is RuleFacts (the framing target component's bot type, shooter bit and distance type; the ranged bias, symbiote shade, aerial move, rage mode and grabbed lookups; the blender's base context) | 1,000,000 (tests/camera/combat_camera_rules_oracle.cpp: the exe's 0x996760, 0x995bf0, 0x994d50 and the array getters on objects built by the test; the callees out are stubs that log, and the port's RuleFacts calls must come in the same order) | (of 1,000,000 cases, 10,972,813 checks) some-total-min-edge 14591, some-total-max-edge 14360, some-max-total-ungated 284029, some-shooter-ignored 42612, some-bot-shift 3847, some-comp-missing-counts 31790, some-bot-missing-counts 85957, some-exclude-no-recheck 53246, some-exclude-shift 45099, some-exclude-before-count 68507, count-min-edge 116775, count-max-edge 95641, count-most-zero 42655, all-uses-list 5600, all-min-first-dropped 60146, dtype-any-comp 75392, flying-air-ungated 36993, flying-byte-offset 33539, giant-bit 58427, base-empty-inverted 23985, base-nomatch-false 32156, base-match-true 22532, applies-count-32 94974, applies-ask-after-fail 2377844, any-shape-first 202453; against the replay: base-nomatch-false and applies-count-32 survive it (the take never has 32 targets and its close rules answer no either way) | dev/camera-8, inside 0x998350's replay: the rule without conditions (5613 calls) and the two close rules, whose BaseContext gets the blender's base context name of the last update before (read) and whose CloseMode answer is **derived** from the rule's own answer (5613 calls). **Weak**: both close rules answer no on every call of the take, so a wrong BaseContext is not seen. The eleven always-enforced rules' 61743 answers are read (the targets' components and the shape test are in no dump). **dev/camera-9: RuleApplies on all fourteen rules of every call, 70406 of 70406 answers and every condition's own answer (ccm_cond)**, inside the row 0x998350's replay; BaseContext holds for one close rule on every call, so a wrong name fails the replay now |
| 0x993500 with 0x994d50 | a rule's action on the fit distance (RuleAct, ConditionShape): ScaleByEnemyCount (all targets, or those in its own shape or in a condition's), ClampMinimumDistance, ClampMaximumDistance (a distance below 0 is replaced), SetDistance, CloseMode (the share of +0x112c between EnemyDistForMin and EnemyDistForMax, from MinCamDist to MaxCamDist or, below 0, to the default rule's +0x1088); the answer is "above 0". **ScaleByEnemyDistance (0x8bf90039, about 100 instructions; no rule of the install has one) is NOT ported** | the same 1,000,000 cases (10,972,813 checks in all, 0 mismatches) | shape-of-distance-type-missing 1451, shape-of-grabbed 1406, scale-shape-order 13474, scale-index-edge 7172, scale-count-all 14, share-eps-edge 935, share-below-nan 937, share-half-edge 10989, share-unclamped 195749, scale-minmax-swap 176401, clampmin-order 1745, clampmax-order 508, clampmax-zero-edge 2476, close-most-edge 29884, close-most-fit 31742, close-distance-word 119022, act-answer-nan 8225, act-answer-zero 24657, setdistance-noop 220580; **0, equivalent**: clampmax-nan (a NaN distance tested with `< 0`: vminss gives the second operand, the rule's number, for a NaN anyway); against the replay: scale-minmax-swap, share-unclamped (5132 fits differ), scale-count-plus-one (455), clampmin-as-set (2891) and act-answer-never fail it; share-eps-edge, clampmin-order and act-answer-zero survive it | dev/camera-8: **every action's distance and answer, 8504 of 8504 from RuleAct** (ScaleByEnemyCount without a shape and ClampMinimum only: the take has no close mode). dev/camera-9: 7745 of 7745, 57 of them the CloseMode action |
| 0x9962a0 | the CloseMode condition (CloseModeHolds): a level frame 3 m behind the node along the frame matrix's forward row (0x311dad0); a listed target whose component's stamp is at most 0.1 s old is close in the start sector (MaxCloseDistanceToStart, 0.610865 rad, the close heights) outside 2.65 m of the apex, or in the end sector (MaxCloseDistanceToEnd, 0.663225 rad) outside 1.5 m; the close list +0x10a8 / +0x1128 against MaxCloseEnemies; the danger cylinder at the node (identity axes) for a target that is not close; the answer by the start count (the whole count while +0x1090 is set) and RequireAttackToStart with the main target +0xcc8; +0x112c the nearest close target's distance to the node | 1,000,000 (the exe's 0x9962a0 with 0x311dad0, 0x2af2560 and 0x3117860 real; the node's vf10 and the handle lookup 0x29bd7b0 are the test's): yes in 438,821, all 32 targets close in 31,366, the clock exactly 0.1 s past stamps in 100,312 | close-forward-raw 378803, close-apex-at-node 1336346, close-apex-ahead 1483754, close-down-raw 651267, close-start-angle-wide 19942, close-start-end-swap 46415, close-end-inner-265 445173, close-inner-ignored 541447, close-end-inner-ignored 510552, close-end-starts 40272, close-no-end 774481, close-stale-edge 90858, close-stale-tenth (0.1 as a double) 107924, close-stale-ignored 551619, close-no-comp-skipped 598718, close-danger-in-frame 219322, close-danger-ignored 350182, close-danger-down-raw 131226, close-danger-up-swap 183326, close-list-cap-31 31366, close-cap-edge 349399, close-cap-zero 584465, close-cap-after 379779, close-nearest-from-apex 438821, close-nearest-level 413395, close-nearest-farthest 366292, close-main-component 137836, close-main-last 102662, close-on-starts-kept 55796, close-on-any-bit 10844, close-count-always 40272, close-attack-while-on 104612, close-attack-ignored 90298, close-distance-squared 419466, close-reset-skipped 561179, close-count-kept (a crash: the list's index runs past the mover); **0, equivalent**: close-forward-zero-edge (a forward that is zero on the level gives a singular frame, whose Mat3 inverse is zero either way: about 25,000 such cases), close-max-order (only a NaN forward tells the two orders apart, and a NaN frame's inverse is zero too: about 1,400 cases), close-inner-angle (inside the start sector the inner one's angle holds anyway), close-distance-edge (the nearest squared distance is never below 0 or a NaN). Against the replay (dev/camera-9, calls of 5029 that differ): apex-at-node 1102, forward-raw 175, start-angle-wide 3, inner-ignored 127, end-inner-ignored 133, no-end 459, stale-ignored 13, danger-ignored 1812, cap-edge 718, cap-ignored 164, nearest-from-apex 57, attack-ignored 31; end-starts, on-starts-kept, attack-while-on, down-raw, danger-in-frame and a stale age of 0.001 / 0.05 / 0.2 survive it | **dev/camera-9, on its own from ccm_close: the answer and the mover's 0x1130 bytes after on 5029 of 5029 calls** (yes on 57, a close target listed on 1089), and inside the row 0x998350's replay. The condition's numbers are the install's (RequireAttackToStart, MaxCloseEnemies 1, 10 / 12 m, 2 up and down, the danger cylinder 8 m by 5 up and down). Read: the node's place, the clock. Derived: the stamps |
| 0x2af2560 (0x2af2570), 0x993c20 with 0x36b03d0 | the shape test (ShapeHolds: a sphere, type 0; a sector, type 4, by Mat3 inverse 0x3b4cd0 and EngineAtan2; a cylinder, type 6, by InverseAffine of the frame at the heights' middle, the 0.0001 tolerance rounding its rim) and a rule shape's frame (FitShapeAt: TargetShapeSphere / Cylinder, another class is type -1; 0x311dec0 at the node's place raised by ShapeHeightOffset, up +Y, along the frame matrix's forward row, then along its own forward row by ShapeForwardOffsetXZ). **Not ported: the types 1, 2, 3, 5, 7, 8 (four more TargetShape classes: 0x1853af36 a sector, 0x22e58d0a, 0x3b60e53d, 0xfc737cbb; the loader counts them `unported`) and 0x2af2570's branch for a tolerance above 0.0002** | 1,000,000 of 0x2af2560 (319,547 spheres, 320,455 sectors, 320,198 cylinders, 39,800 types past the table; 200,301 exactly on a bound) and 250,000 of 0x993c20 (0x36b03d0 and 0x311dec0 real) | sphere-no-tolerance 104104, sphere-edge 71004, sphere-sum-order 1481, sector-up-edge 128347, sector-down-edge 131806, sector-down-nan 6409, sector-radius-edge 147849, sector-radius-3d 467276, sector-angle-edge 19775, sector-angle-nan 266, sector-atan-swap 1629715, sector-angle-signed 84695, sector-transpose 22929, sector-x-order 37, cyl-mid-zero 135035, cyl-half-whole 137995, cyl-half-signed 3446, cyl-no-tolerance 85250, cyl-tolerance-unscaled 2356, cyl-over-edge 70810, cyl-rim-edge 32145, cyl-rim-nan 58724, cyl-rim-square 1007, cyl-radius-second 91799, shape-cyl-heights-swap 99786, shape-sphere-as-cyl 200466, shape-height-dropped 173090, shape-up-forward-swap 240063, shape-forward-row-right 246698, shape-forward-nan 1056, shape-forward-along-right 158997; **0, equivalent**: cyl-w-kept (InverseAffine does not read the place row's w), shape-forward-w-kept (0x311dec0 leaves a 1 there). Against the replay: cyl-radius-half fails it (398 calls: the danger cylinder); **sphere-no-tolerance, sphere-radius-half, sphere-radius-tenth-more, sector-angle-edge, sector-up-edge, shape-height-dropped, shape-forward-nan and cyl-mid-zero survive it** | dev/camera-9: the sectors and the danger cylinder inside 0x9962a0's replay (5029 of 5029). **The sphere and FitShapeAt are checked by no take**: the one rule with a shape that applies (the sixth: a kSlayer within a 10 m sphere) has its class fact derived through the shape test itself |
| 0x9972e0 with 0x992490 | the source list's filler (FillSources, AddSource): nothing while +0x1080 is 0; the frame number to +0xa00, the counts +0xc84 .. +0xc90 cleared, every actor of the query's result and then the lock's target (when the list did not have its handle); a valid actor counts (+0xc88, +0xc8c in the air, +0xc90 once one is on screen) and is listed unless it is a RidableRider or the 33rd: its FramingTarget's and its HeroRangedTargetBiasComponent's handles, its handle, its WAMTarget word, the air, on-screen and seen bytes. **Not ported (the caller's): the next query's request 0x36ad460 into +0xcd0** | 1,000,000 (tests/camera/combat_camera_sources_oracle.cpp, 2,000,000 checks: the mover whole after 0x9972e0; sixteen lookups are stubs that answer from the case): the filler on in 899,266, 32 sources after in 52,091, the lock's target in the list in 278,643 and added after it in 251,874 | fill-off-ignored 100734, fill-frame-kept 899266, fill-air-kept 899266, fill-plain-kept 98045, fill-lock-always 224987, fill-lock-listed-only-if-added 27869, add-invalid-counted 743103, add-air-after-excluded 730272, add-plain-last 380350, add-word-after-excluded 663250, add-excluded-listed 662617, add-cap-33 36165, add-cap-31 52091, add-handles-swap 816975, add-bytes-swap 792982, add-air-byte-plain 792896; **0, equivalent**: the lock's target added without asking whether its handle is an actor's (an actor that is none is not valid anyway: the field is gone from FillIn) | **dev/camera-8 and dev/camera-9: the filler's words (+0xa00 .. +0xc93) after 3319 of 3319 and 3492 of 3492 fills** (2571 and 1879 with the filler off leave the image); 92904 / 97664 actors handed in (28 a fill: every enemy of the yard), 3135 / 3417 not valid. Read: the handles in order and whether each was listed (ccm_add), the frame number. **Taken from the image after, so not checked**: a listed actor's facts and the next query's handle. Not seen: which add is the lock's target's, a valid actor that is not listed (none in the takes), an actor in the air (none). Another thread writes the mover from +0xc94 during 8 / 12 of the fills (the fill runs on a worker) |
| 0x9952d0 with 0x1455380 / 0x1456130 | the main target's place (TargetPlace; round seventeen): the actor's place, replaced for a flung target (BotStateFlung) by his landing from the landing predictor at +0xcd8 (msm2::predict, ported before for the hero's jump), for a knocked-up one (BotStateKnockUp) by his place at the rise's top within 0.35 s, cut at the hero's distance, for a yanked one (BotStateWebYank) by the state's place; the word +0xf80 | 1,000,000 (tests/camera/combat_camera_target_oracle.cpp, 5,000,000 checks; run once with 5,000,000 cases, 0 mismatches): the exe's 0x9952d0 with 0x378800, the state classes, the state lookup 0x3675a90 / 0x367bc40, the states' getters, 0x55a600, the reset and **the landing predictor 0x1455380 / 0x1454d00 / 0x46bbf0 real**; stubs: the three component lookups and the predictor's casts (answering from a fake world, logged). Flung in 422,502 (a landing in 190,819), knocked up in 239,206, yanked in 142,521, a state of a class derived from more than one of the three in 52,857; at a threshold: the height over the landing 11,359, the back step's discriminant at 0 9,352, the rise's time 15,002, the hero's distance 29,726, a tiny offset 14,908. **The predictor's own world is kept finite**: port/predict/landing.cpp sums a hit place's products along up in another order than the exe, so a hit place with an infinity and a NaN gives a NaN of the other sign (23 of 20,000 cases with such places; not this round's file) | 87 made, **73 caught**: place-reset-skipped 412603, -reset-partial 412603, -reset-word-kept 56636, -reset-always 690700, -reset-needs-body 11845, -gravity-signed 309377, -gravity-up 627003, -rise-order 3042, -rise-from-place 791340, -rise-point 591716, -maxtime-2 786288, -radius-zero 370407, -flags-2 143097, -flags-4 28183, -flags-7 393144, -accel-unsigned 321305, -hit-ignored 165311, -over-signed 8952, -over-up 23786, -over-no-radius 68042, -over-edge 2811, -over-zero 6396, -over-always 19888, -over-never 44679, -landing-velocity-start 50298, -half-sign 38121, -linear-sign 258, -linear-form 8, -linear-zero-b-zero 175, -disc-4 33514, -disc-edge 5614 (15 before the discriminant cases), -disc-zero-always 37529, -disc-zero-half 5614, -pick-max 34572, -back-edge-zero 9730, -back-edge-time 15531, -back-any-time 15546, -back-z-order 108, -back-x-order 109, -back-sign 41379, -land-point 124547, -land-not-lowered 148305, -land-assoc 2724, -land-direct 3526, -level-first-too 101919, -level-never 80044, -level-order 51, -level-whole 76107, -level-y-kept 71471, -word-not-written 156570, -word-without-body 11845, -word-before-level 101919, -states-ignored 80762, knock-rise-dropped 51309, -most-035 64526, -most-strict 249, -most-falling-too 77125, -gravity-signed 66756, -time-min-order 20, -time-uncapped 49955, -time-always-most 79305, -no-fall 110013, -fall-whole 108531, -toward-from-hero 37614, -past-most 61632, -past-edge 3795, -past-never 29343, -cut-tiny-edge 4667, -cut-tiny-ignored 9305, -cut-unclamped 1901, -cut-direct 3490, -cut-along-only 22558, -after-yank 142345, yank-direct 46806, knock-adds-to-flung 16244. **14 at 0**: three sums with their first two products swapped and two products regrouped round a power of two (over-order, b-order, toward-order, disc-assoc, fall-assoc: a difference only between two NaNs or at an overflow); the back step's roots (root-branch, root-one-form, roots-swap, pick-min, pick-strict, pick-no-floor: with a height over the landing above 0 and gravity's half above 0 the two roots have one sign, so b is never 0 there, a negative pair gives 0 either way and no root is 0: read from the code, equivalent); disc-zero-general (at a discriminant of 0 the general formula's two roots round to the special one in all 9,352 cases built for it: not shown equivalent); back-nan-time (the predictor's time is never a NaN); time-zero-pull (the test guards a division whose result the min drops) | **none by the port**: the takes' ccm_tmain has the mover and the answer, not the actor, his state or the casts' answers. What the takes show [take: read with a script, to 3 decimals]: the flung branch on 6 / 20 / 1 calls of dev/camera-7 / 8 / 9 (of 1036 / 864 / 874); the first call of each (the word 0 before) answers the arc's start lowered by the body point's height (0.85, 1.5, 1.5 m) with no landing yet; camera-7's five landings on the floor answer the floor's height 1.213 (the landing arc point 1.663 less the radius 0.45: the back step); camera-8's nineteen on a wall (normal 0, 0, 1) answer the landing point 1.5 m lower with no back step. The hooks for a take that replays it are in the spec (ccm_tmain's actor and node, ccm_tm_state, ccm_tm_pred, combat_camera_predict.spec) |
| 0x9914d0 with 0x3344100 | the frame batch (FrameBatch; round seventeen; ClassInfo +0x10): the filler's byte +0x1080 (0x3361940 of the mover's actor: the active camera), +0x106c turned by the node's vf20 rotation, the four BoomMod words +0x1058 .. +0x1064 from the blender, then LookCameraMover's 0x3344100: off the active camera the frame number to +0x268; else vf13 and vf14 (FrameA, FrameB: the caller's) unless +0x268 is this frame's, with dt = frame time / time scale x vf28; the stick words +0x37c .. +0x387 cleared; the settle byte +0x2fc | 1,000,000 (tests/camera/combat_camera_frame_oracle.cpp, 3,000,000 checks: up to four movers a call, the exe's 0x9914d0 with 0x3344100, RotateVector and the blender's getters real; the movers' vf13 / vf14 / vf28 and the three components' updates are the test's and log their dt): 1,229,810 movers whole, 472,053 off the active camera, 298,902 skipped, 1,248,735 at a threshold of the settle test | 26 made, 26 caught: frame-skip-bit1-ignored 147954, -skip-bit0-ignored 147571, -active-kept 990149, -turn-always 224194, -turn-inverse 534010, -boom-swap 764315, -extra-from-blend 764315, -alt-ignored 363465, -off-camera-only 343830, -off-active-only 344766, -off-number-kept 296726, -off-byte-kept 371584, -dt-unscaled 215724, -dt-double-divide 97083 (0 until the oracle's frame times were doubles that are no float's), -dt-scale-edge 10065, -dt-no-vf28 213359, -gate-ignored 263461, -b-before-a 585638, -stick-kept 677023, -settle-298-edge 15264, -settle-298-ignored 76076, -settle-edge 87928, -settle-nan 3760, -settle-max-order 4804, -settle-one-word 137032, -281-kept 675895. Against the replay (dev/camera-9): boom-swap, extra-from-blend, off-camera-only, off-number-kept, b-before-a and stick-kept fail it; **the other twenty survive it** (the take's time scale and vf28 are 1, +0x270 and +0x2fc never set, the node's turn none, the active byte taken from the image after) | **dev/camera-8 and dev/camera-9, "the frame as one"** (below): from the batch's image before, the words before vf13 give vf13's image on 3320 of 3320 and 3496 of 3496 calls, FrameA's dt is vf13's and FrameB's the second solve's on all, the clears after the last solve give the batch's image after on all; 2569 / 1875 calls off the active camera leave the image as the port does (the frame number from the clock dump). Read: the blender's BoomMod words (its image after the frame's update), the frame number, frame time and time scale. Taken from the image after: +0x1080. Searched: the turn (none), vf28 (1) |
| 0x9ce830 = 0x9d0150 = 0x9cfb00 (one code), 0x9cee80, 0x9d07a0, with 0x9d2410 | the blender's channel blend for BaseCameraDistance, FOV, DynamicPitch, BasePivot (lerp 0x9c7130, copy 0x1ed8a40) and PitchLimits (0x9c73d0, 0x1ed94e0); the fade's spring | 150569 + 149871 + 150410 + 148847 + 200445, 49931 | held-edge 36365, ratio-half 119, clock-swap 233632, hold-negstep 1849, total-edge 3287, spring-damp 107039, free-edge 35271, countdown-nan 0 (equivalent: the countdown runs only on a timer >= 0), pivot-mask2 172639, pivot-lerp-num 332176, pitch-flag 351373, pitch-ratio-order 1321, pivot-peak-order 3267; against the replay: free-edge 16 updates, mix-share 41 | dev/camera-2: the channel's bytes after **every update that puts no context on** (3492 .. 3495 of 3508 a channel; 13 .. 16 left out), the second context's part, the blended part while the ceiling weight is 0 (1789 of 1789). The take shows little: the base layer at rest, one spring layer in and out on FOV (84 layer-frames); **no timed fade, no hold time, no 0x9d2410** (curve, clock and spring-rate mutants survive the replay) |
| 0x9d18c0 | the ceiling context's weight and mix | 50054 | ceiling-gain 391, ceiling-gate 23172, ceiling-modify 26041, ceiling-unfound 15511; against the replay: ceiling-gain-swap 989 updates, ceiling-pitch-skip 982, and the loader's IdealSettleDegs default 982 | dev/camera-2, with the install's ceiling context (LoadCombatCameraContextBlenderConfig): the weight after **1357 of 1357** updates of the active camera (the hero's ceiling distance searched: none 721, 3 m or nearer 32, between 604), the mixed BasePivot and PitchLimits **1347 of 1347** |
| 0x9d1180 | the update's blend whole: the six channels with their Modify bytes and mask bits, the mover's held distance into the distance parts, BoomMod's and ZoomToFit's top layer (copies 0x1ed8d50, 0x1ed95d0) | 99873 (the blender's whole 0x8ed8 bytes and the calls of the three stubs) | held-gate 82, pick-weight-kept 48875, zoom-bit 99486, boom-arg-swap 99873, pick-every-layer 156598, held-set-always 51484, pick-hold-clock 37117; against the replay: held-weight 18 updates, zoom-bit 3492, pick-weight 41 | dev/camera-2, 0x9d1180 then 0x9d18c0: **the blender's bytes from +0x90 on after 3492 of 3492 updates that put no context on** (16 left out). The strings' words (the joint's name, ZoomToFit's name) are taken from the image after |
| 0x9c8da0 | BoomMod's mix (BoomMix; section 6): the gain of the newest layer, the offset's target, the dynamic framing's side, both eased | 100320 on its own, and inside 0x9d1180's 100007 | stamp-later-equal 41466, gain-time-swap 73186, offset-sign 3990, asked-swap 8479, turn-sign 1322, cross-edge 5572, no-retry 9974, put-frame 24680; rest-edge 0 (an eased framing offset of exactly 0.05: not reached by the cases); against the replay: spring-gain-word 717 updates, offset-target-zero 41; gain-time-swap, offset-clamp-min and stamp-later-equal survive it | dev/camera-2, inside the update's replay (3492 of 3492; the two BoomMod parts are checked now). The take has BoomMod on 41 updates, all by a spring's gain and without a clamp; **no dynamic framing** (the side is never held, the scene never asked, the frame number never read) |
| 0x9cf4c0, with 0x9c7210 and 0x1ed8e70 | CollisionSource's channel: BasePivot's copy of the channel code (identical but for the offsets); the lerp eases the height and, for a named joint the hero has, HeightOfJoint to max(the joint's height, 1); the copy | 100125 on its own, and inside 0x9d1180 and 0x9d18c0 | joint-from-edge 844, joint-floor-order 950, joint-unnamed 69325, source-copy-mask 198992, source-name-always 177614, source-peak-order 2483; against the replay: source-height 2068 updates; source-copy-mask and a wrong `from` survive it | dev/camera-2, inside the update's replay (3492 of 3492): the joint's height is asked on 2068 updates and searched: it is the blended HeightOfJoint the image after shows (the layer is at weight 1) |
| 0x9cc9f0, with 0x9c4840, 0x9ce780 and the eight parts' puts 0x9cd8d0 / 0x9cdc20 / 0x9cdf60 / 0x9cd730 / 0x9ce100 / 0x9cddc0 / 0x9cda70 / 0x9ce2b0 (one code) | the put (ContextPut): a context's parts left waiting in their channels' layer, put on or taken off; priorities, requestors, names | 249943 | (of 1,000,000 cases) put-priority-edge 8339, put-hero-swap 23827, put-takeoff-kind 30550, put-add-edge 96566, put-zoom-noswap 15926, put-hold-zero 33708, part-held-nan 301, part-priority-le 27618, part-name-flag-kept 6543, part-requestor-zero 1508, part-takeoff-priority 82459, keep-fade-nokeep 35969, fadeof-hold-permanent 60538, fadeof-out-gain 31730; against the replay: put-add-edge, put-takeoff-kind and keep-fade-nokeep fail it; put-hero-swap and part-priority-le survive it | **every ccm_put call of dev/camera-4 and 6 on its own: 59 of 59, 61 of 61** (the blender's 0x8ed8 bytes after): 13 / 17 by the update on layer 0, 46 / 44 from outside on layer 4 (42 of them take every part off). The takes have no contest of priorities and never read the hero's handle |
| 0x9c6c40, with the six parts' starts 0x9c5b70 / 0x9c5e00 / 0x9c6320 / 0x9c58e0 / 0x9c65b0 / 0x9c6090 (one code) and 0x9c7090 | the puts' start (PutsStart): a waiting put becomes the layer's asked value and fade, or starts its fade-out; BoomMod's and ZoomToFit's inline | 124844 | start-top-nan 359, start-velocity-lost 99273, start-layer4-active 127529, start-snap-every-layer 61818, start-result-always 18192, pick-weight-kept 58111, pick-out-by-peak 34856, fadetake-velocity 97364; **start-out-peak-order 0** (the product's operand order: differs only for two NaNs of different payloads, the cases' NaNs have one); against the replay: start-result-always, start-layer4-active, pick-weight-kept and fadetake-velocity fail it; start-velocity-lost and start-snap-every-layer survive it | inside the update's replay (below): a put waited or a layer was put on on 16 / 53 / 53 updates |
| 0x9c93b0 | the lookup (FindContext): a context put on by name, a base context, a named one of the config | 62769 | find-base-first 43900 | every ccm_find call of dev/camera-4 and 6: the context's place (14 of 14, 18 of 18: a base context 13 / 17, none 1 / 1) and bytes; the 4 / 2 named ones are the install's of that name, by field |
| 0x9d1e80 | the base context's step (BaseContextStep) | 124918 | base-air-and 25008, base-half-edge 6352, base-fifth-double 11732, base-y-nan 76, base-put-order 36154; against the replay: base-put-order fails it; base-air-and and base-half-edge survive it | inside the update's replay: the base context changes on 1 / 7 / 9 updates (Ground and AirWithGroundBias alone) |
| 0x9d1b30 | the external state's step (ExternalStateStep) | 62314 | ext-off-priority 66, ext-timed-edge 1207, ext-scale-nan 44 | **none: no take uses the external state** (+0x74 and +0x78 stay 0; the step only stamps its clock) |
| 0x9d2360 | the update whole (BlenderUpdate) | 124588 | update-scale-edge 7526, update-ceiling-idle 21251, and every mutant above shows in it; against the replay: joint-name-mark (the lerp's missing mark, below) 3 checks | **the blender's 0x8ed8 bytes after every update: dev/camera-2 3508 of 3508, dev/camera-4 6194 of 6194, dev/camera-6 6008 of 6008**, with the install's config. Read and searched inputs: the replay's header; dev/camera-2 has neither the clocks nor the hero's flags, so its hero state is searched among four and its one base change (the enter) is weak evidence |

**What combat_camera_replay reads and searches** is in its header. In short, read: the mover before, dt, snap, collide, the blended FOV / distance and the second
context's BoomMod.IsModified (ccm_ctx inside the solve), the hit effects component (hfx_turn before the solve), the camera actor's position (nav_cam2 of the solve
before), the collision's answer (ccm_collide), the install's zoom speeds and FrustumSize (0.8, 0.8, 0.8, 0.92). Searched: the rule speed behind a rule pointer; the second
context's distance (never needed); the pitch offset (0, else pitch less ccm_dir's xmm2: not 0 on 635 / 1282 / 2532 solves); the actor's position at an enter (the frame
matrix's position, on all 12); the scale limit (never passed: the limit is >= 1); the viewport's aspect (**it moves one ulp either side of 16 / 9 from frame to
frame**: the float that gives ccm_planes' top and bottom). Not checked: the offset the push leaves in the component 0xc1fe940.

**Found in round twelve, both hidden before**: (1) CollisionSource's lerp 0x9c7210 marks the joint name's bit (2) of the part it writes, inside 0x1edcbb0; the
oracle stubbed that function, and the replays never saw a layer's first lerp (those updates were left out). The port has the mark now, the oracle runs the real
0x1edcbb0 (24926 mismatches of 200,000 cases without the mark). (2) Three base contexts were named wrongly since round ten: the hashes are the CRCs of the
names, 0xb085c380 is **AirWithGroundBias**, 0x7310f4c8 **GroundWithAirBias**, 0x96359132 **Air**, and the config holds the contexts in the class's order
(Ground, AirWithGroundBias, GroundWithAirBias, Air, Perch, Beam); the loader filled them in another order (nothing read the five then).

**The config** (round twelve): LoadCombatCameraContextBlenderConfig (gta/plugin/src/msm2host/combat_camera.h) builds whole contexts from the install over the
classes' vf10 defaults: the header's enums by name, the eight parts, the joint's and the zoom entry's names as length and hash, the 97 NamedContexts with their
names' hashes. Checked by field against the takes' image of the config (7 of 7 contexts, CeilingContextBlending, the count 97), against the 17 / 19 puts of
config contexts and the 4 / 2 named contexts the lookups returned. Not checked: a named context no take touches (91 of 97), a BasePivotOffset the asset gives
without its Y (the port keeps the class default 1.3 then: inferred).

**The mover's frame, corrected in round thirteen [exe: disassembly].** vf13 0x9907f0 is FollowCameraMover's 0x9999c0 (37 instructions, seven calls: not ported
on the combat mover's image), then, with a camera node (0x3346a20), the zoom entry pick 0x996910, **0x9975b0 the framing targets, 0x997ea0 the pivot, 0x996b40 the
collision source**: all four ported. The zoom rules are elsewhere. The mover's ClassInfo 0xae73370 (set up by 0x8bf00) has three batch functions beside the
vtable, as the blender's has its update at +0x10:
- ClassInfo +0x00 **0x991370** (78 instructions): calls the frame points 0x997470.
- ClassInfo +0x10 **0x9914d0** (109, fifteen calls): **ported in round seventeen (FrameBatch; the table's row and "the frame as one" below)**.
- ClassInfo +0x20 **0x9912d0** (43) calls **0x998350 (267 instructions, thirteen calls): the zoom-to-fit rules; it is the only writer of the fit distance +0x554**
  after the constructor's 5.0 (0x9968e0 jumps into it too). This is the worker thread's second 0x9945e0 call of a frame (section 1f). **Its own code is ported in
  round fourteen (ZoomFit); the rules it runs are not**: for each rule of the entry's three lists it asks 0x996760(mover, rule, node) (100 instructions: every
  condition of the rule through **0x995bf0**, 424 lines of listing with 20 calls into components and actors; a condition gets the list of target indices and may
  take targets out for the next ones) and, when that says yes, **0x993500(mover, &fit, rule, node)** (344 lines, 16 calls: the rule's action on the fit distance;
  with 0x993c20, 69, and 0x994d50, 37). The classes are reflected with every field and offset: `re/reflect.py 'ZoomToFitAction_|ZoomToFitCondition_'`. The
  install's one entry ("Default"): DefaultDistance 5, EnemyOffScreenMaxIgnoreDist 20, one DefaultModeRules rule (ScaleByEnemyCount 5 .. 7 m for 4 .. 10 enemies),
  two CloseModeRules rules (the conditions BaseContext and CloseMode, the action CloseMode; Air and Ground), eleven AlwaysEnforcedRules (ClampMinimumDistance /
  ClampMaximumDistance under conditions on MSM2's enemy classes and distance types). The rule's +0x68 and a condition's +0xc are DebugState words.
- The batch functions take (movers rcx, count edx) and skip a mover whose byte +0x25 has bit 1 set or bit 0 clear.
- ClassInfo +0xd0 0x993d50 -> 0x991a30 (152): writes +0xc94 and +0xf80 (a message handler by its place). Not read.
The source list 0x9975b0 reads (+0xa00 the frame number, +0xa04 the entries, +0xc84 the count, +0xc88 / +0xc8c / +0xc90) is filled by **0x9972e0** (87, twelve
calls: nothing while the mover's +0x1080 is 0; else it stamps +0xa00, clears +0xc84 .. +0xc90, walks a list at +0xcd0 through 0x36ac620 and adds entries
through 0x992490(closure, handle), 160) from Camera2::CombatCamera's 0x986f20 / 0x987190; 0x997d40 is a second filler with no caller found. **Ported in
round sixteen (FillSources, AddSource) [exe: disassembly; run: oracle, takes].** The list is the result of a deferred actor query the filler itself asks
for at its end, for the next frame: 0x36ad460(the manager 0xa34dc10, out, 0x40, 0x36a5fe0(0x36a5f00(the node's actor)), 2, 0), whose handle goes to +0xcd0
(read only: at most 64 actors, a mask from the hero's actor: inferred to be the actors hostile to him; in the takes it is every enemy of the yard, 28, dead
ones too, which 0x34711b0 then refuses). After the list the lock's target (0x9d8ab0 of the component +0x1010) is added when the list did not have it.
0x992490 reads of an actor: 0x34711b0 (valid: the actor, 0x3471e50, a Health component 0xc21e6b0 that passes), 0x3f95b0 (bit 29 of the WAMTarget
0xb2173d0's +0x108 | +0x10c: in the air), the **BotOnScreenTracker**'s (0xad96550) +0x50 or without one 0x28a6d00 (on screen: the entry's +0x11, the mover's
+0xc90), a **RidableRider** (0xad98d80: counted, not listed), 0xfdd8a0 (the WAMTarget word: bit 26 a giant), the FramingTarget's and the
**HeroRangedTargetBiasComponent**'s (0xb1f6500) handles, and for the entry's +0x12 the hero's **HeroRangedTargetCollider** (0xb222370, the mover's handle
+0xffc, set at the enter): its slot for the actor (0x10d2f20(collider, id, -1)) has one of the bytes +0x75, +0xb5, +0xd5, +0x115, +0x135, the clear lines
and sweeps of docs/re/ranged-target.md. That byte is what stamps a framing target that is not the main one.
- **What a host supplies for the filler [ours, proposed]**: once a frame `FillSources(mover, FillIn{frame number, list, lockTarget, lock})` with a
  `SourceActor` for every ped it counts as an enemy (its own query replaces MSM2's): `actor` a handle of the ped (its bits are what TrackWorld::ActorId
  returns), `valid` (alive and a target), `air` false, `onScreen` (the ped is on the screen: it feeds the FramingTarget's held time and the stick's
  scale byte +0xcc4), `excluded` false, `word` 0, `framing` a handle of the FramingTarget the host keeps for the ped (not 0), `other` 0, `seen` (the
  host's line of sight from the camera or the hero to the ped: MSM2's is its ranged-target collider's; it decides which enemies the close mode counts).
  The mover's +0x1080 is set by Camera2::CombatCamera (not read: the host sets it while the combat camera is the hero's). The main target's
place is **0x9952d0** (428 instructions, 23 calls; **ported in round seventeen: TargetPlace, the table's row**; before that read by its calls: the target's **StaticStateMachine**
0xc247f40 through 0x3f5600 / 0x3f5ba0 / 0x3f68c0 with 0x3675a90, its MoverStandard 0xc22b320, 0x1456130 / 0x1455380, 0x8333d0 / 0x833130, 0x848400 /
0x8483f0, 0x55a600, 0x8a3230; the byte +0xf7c: **not ported**, a host has TrackWorld::Position for it: [ours] the ped's place until it is). 0x997170 (48) also calls the frame points and clears +0xc94.

**The rules, read in round fifteen [exe: disassembly; the classes' vf10 for the defaults; the enum tables].** A rule (ZoomToFitRuleContainer, 0x78) has an
array of conditions (+0x18, 0x30 bytes each, the object at +0x18; getter 0x1ec60e0) and an action object (+0x28); each object's vf1 returns its class's name
hash, which 0x995bf0 and 0x993500 switch on. 0x996760 hands every condition the same list of target indices (32 words on its stack, the count behind them).
- The shape test: 0x993c20(mover, shape out, matrix out, ZoomToFitShape, node) turns the TargetShape object into a runtime shape (0x36b03d0: Sphere 0x8d3ae645
  -> type 0 with the radius; Cylinder 0xcea9a73a -> type 6 with the radius twice, HeightUp, HeightDown; four more classes -> types 2, 3, 4, 8) and builds its
  frame with 0x311dec0 (ported elsewhere: msm2::launch::BasisFromUpRef) at the node's place (its vf10) raised by ShapeHeightOffset, up +Y, along the frame
  matrix's forward row +0x1038, moved along its forward row by ShapeForwardOffsetXZ; 0x2af2560(shape, matrix, point) is 0x2af2570 with a tolerance of 0.0001:
  a jump table over nine types (the sphere: (radius + 0.0001) squared >= the squared distance; the cylinder at 0x2af2b84, about 90 instructions with
  Mat4_InverseAffine 0x3117860; the sector, type 4, at 0x2af2886). **Ported in round sixteen** (ShapeHolds, FitShapeAt; ShapeFacts::InShape) for the
  types 0, 4 and 6: the install's shapes are spheres and cylinders, the close mode builds sectors.
- The conditions (what each tests, for the host):
  - **BaseContext** (0x8840321e): the blender's base context name (+0x70) is among BaseContextNames -> AllowNames, else its opposite. Ported.
  - **CloseMode** (0x2cfb3406): 0x9962a0, **ported in round sixteen** (CloseModeHolds; the table's row says what it does). In words: an enemy is close
    when it stands in a wedge in front of the hero (35 degrees either side of the camera's level forward, measured from a point 3 m behind the hero, out to
    MaxCloseDistanceToStart from that point and not within 2.65 m of it, between the close heights); once the close mode is on, the wedge is 38 degrees
    and reaches MaxCloseDistanceToEnd (not within 1.5 m). Only enemies seen within the last 0.1 s count (the stamp: the main target, or a source with a
    clear line in the hero's ranged-target collider). More close enemies than MaxCloseEnemies (the install: 1), or an enemy that is not close but within the
    danger cylinder round the hero (8 m, 5 m up and down), and there is no close mode. To begin it needs an enemy in the start wedge and, with
    RequireAttackToStart (the install), the main target among the close ones; +0x112c is then the nearest close enemy's distance, which the CloseMode
    action turns into the camera distance.
  - **SomeEnemiesWithinShape** (0x32860699): the total +0xcb8 within MinTotalEnemyCount / MaxTotalEnemyCount (a negative max: none); counts the listed
    targets in the shape that, with OnlyCountShooters, have a framing target component with +0x5e bit 0 and, with BotTypes, one whose bot type +0x5d is a set
    bit of the mask; with ExcludeEnemiesInShapeFromNextConditions a counted target leaves the list (the last one takes its place); holds with at least
    MinEnemyInShapeCount and at most MaxEnemyInShapeCount (a negative max: none). **AllEnemiesWithinShape** (0x78d7a82f): every target (not the list) in the
    shape, the count within MinEnemyCount / MaxEnemyCount.
  - **AnySpecificDistanceTypesWithinShape** (0x75cd9fe3): a listed target whose framing target component's distance type (0x9876d0: its prius' +0x10 +8;
    kNone 0, kMedium 1, kMedium2 2, kFar 3) is DistanceType and that is in the shape (the shape is at +0x18 here, +0x10 elsewhere).
  - **AnyFlyingEnemyWithinShape** (0xa729d59c): +0xcc0 is not 0 and a listed target with its byte +0x20 set (the source's +0x10) in the shape.
    **GiantEnemyWithinShape** (0x8b24db96): a listed target whose word +0x1c (the source's +0xc) has bit 26, in the shape.
  - **SymbioteShadeWithinShape** (0xde02c210): a listed target whose actor has the component 0xae55f20, in the shape. **EvidentAerialMoveWithinShape**
    (0x8f2925b4): one whose actor answers 0x9918b0(actor, 1). **EnemyWithRangedBiasWithinShape** (0x3eb44e5b): one whose component at the target's +4 answers
    0xf6cb90(component, Biases).
  - **RageModeActive** (0x22ae9046): the node's actor's component 0xb222270 has +0x90 bit 0. **GrabbedByEnemy** (0x0337ebcf): 0x16ed3a0(the node's actor's
    id, 0, 4, -1) is not null.
- The class defaults (vf10): ScaleByEnemyCount 0x1eca3d0 (no shape, counts 1 / 1, distances 4 / 4), CloseMode 0x1eca380 (MinCamDist 3, MaxCamDist -1,
  EnemyDistForMin 6, EnemyDistForMax 20), ClampMinimumDistance 0x1eca360 and ClampMaximumDistance 0x1eca340 (6: **the install's GrabbedByEnemy rule has a
  ClampMaximumDistance without a number, so 6 m**), SetDistance 0x1eca550 (5); Some 0x1eca960 (all four counts -1), All 0x1eca5f0 (-1 / -1), BaseContext
  0x1eca750 (AllowNames 1: the install's first close rule), the rule container 0x1ecab90 (MaxBonusDistIfNoOnScreenEnemies 3), **PivotHeightLimiting 0x1ec9ab0
  (GroundLimit 0.5, CeilingLimit 0.5**: the install gives neither).
- The enums (re/enums.py): BotTypes are flags 0xbcd97797 (kUnknown 1, kThug 2, kElectricThug 4, kSlayer 8, kDrone 16, kGrenadier 32, kSwordsman 64, kAlly
  128, kCivilian 256, kCorrupted 512, kBoss 1024, kQTE 2048, kBeast 4096, kTurret 8192, kFalcon 16384; the component's +0x5d is the bit's number), Biases flags
  0x8cb3a3dc (kSpecialAirLaunchedTarget 0x8000).
- **The install's eleven always-enforced rules, and what a GTA fight answers [ours, proposed: nothing is hosted]**: (1 .. 3) a target of distance type
  kMedium / kMedium2 / kFar within 15 m (4 m up and down) -> at least 5 / 6 / 7 m; (4) a flying enemy within 8 m -> at least 6; (5) rage mode -> at most 4;
  (6) a kSlayer within 10 m -> at least 5 (**this one applies on 2891 of dev/camera-8's 5613 calls: the motor pool's enemies**); (7) a giant within 10 m ->
  at least 8; (8) grabbed -> at most 6; (9) a symbiote shade within 10 m -> at least 8; (10) an evident aerial move within 20 m -> at least 8; (11) a target
  with the ranged bias kSpecialAirLaunchedTarget within 20 m (0 .. 3 m up, the shape 1.5 m up) -> at least 10 with a speed of its own. GTA's peds are none of
  these classes, so a host answers no to all eleven: the facts are a distance type of kNone, no flying byte, no giant bit, bot type kThug (or kUnknown), no
  shade, no aerial move, no ranged bias, no rage mode, never grabbed. Against dev/camera-8 that changes nothing: rule 6 applies there, but its 5 m is the default
  rule's own least (the distance types would be the place to frame GTA's gunmen wider: a choice for the user, not MSM2's data). The default rule (5 .. 7 m for 4 .. 10 targets) and the bonus for targets off
  the screen need no fact outside the mover. The close mode needs no fact of MSM2's enemy classes: the node's place, the clock and each framing target's stamp
  (ShapeFacts), so a hosted mover has it as MSM2 does once the filler's seen byte is given (below).
- **What a host supplies for the rules (round sixteen)**: ShapeFacts with `mover`, `place` (the hero node's place: its own matrix's position), `now` (the
  game clock), `Stamp(target)` (the FramingTarget the host keeps for the actor of the target's handle +0: TrackTargets writes its stamp), `BaseContext()`
  (the hosted blender's +0x70) and the nine enemy-class facts ([ours]: no). RuleWorld(mover, entry, facts) is then ZoomFit's world.

**The frame as one (round seventeen) [take: the hooks' images of dev/camera-8 / 9 in time order; run: combat_camera_replay].** A frame of the
combat mover is, in this order: (1) the frame points' batch 0x991370 (FramePoints); (2) the source list's filler 0x9972e0 from Camera2::CombatCamera
(other threads; FillSources); (3) the batch 0x9914d0 (FrameBatch): the words before, then vf13 0x9907f0 = FollowCameraMover's 0x9999c0 (FrameA: the
up change 0x99ab50, LookCameraMover's 0x3345320, the lens; inside it the solve vf23 with dt 0.001, which returns at once), PickZoomEntry,
TrackTargets (with TargetPlace), PivotTrack, CollisionSourceStep; then vf14 0x990860 = FollowCameraMover's 0x999a50 (FrameB: the stick's step,
then the solve with the frame's dt and collide); then the clears; (4) the zoom rules' batch 0x9912d0 (ZoomFit with CloseModeHolds). The replay
chains the batch from its image before to its image after (the table's row 0x9914d0) and checks the seams: the image a hooked step leaves is
the image the next finds on **13280 of 13280 and 13984 of 13984** seams inside ported code (the first solve -> 0x9975b0 -> 0x997ea0 -> 0x996b40
-> vf13's end), and the zoom rules' batch finds the image the batch left on 3320 / 3496 frames. **What is NOT ported of the frame, and what it
writes** (dev/camera-9, frames of 3496 with a change):
- FrameA's own stretch before its solve (0x9999c0 on this image): +0x25c, +0x268 (the frame number) and +0x2c8 on every frame; the basis words
  +0x218 / +0x228 on 53; the frame matrix +0x1018 .. +0x1047 on 53 and its place +0x1048 .. +0x1053 on 3229. Nothing else (3496 of 3496).
- FrameB's own stretch before its solve (0x999a50: the stick): +0x274 .. +0x27f on 3488 and the angles and their speeds +0x2cc .. +0x2db on 3494,
  the frame matrix's rows +0x1018 .. +0x1043 on up to 3473, +0x3c8 .. +0x3cf on 13, +0x2f8 on 2, the stick config copy +0xa4 .. +0x113 on 1.
  Nothing else. msm2/camera.h has both ported for the follow camera on its typed struct (FollowCameraMover_FrameA / _FrameB with their own
  position chain); on the combat mover's image they are the next thing to port: the frame matrix +0x1018 is theirs.
- Between frames: the stick's words +0x368 .. +0x36f and +0x37c .. +0x387 (2452 frames: the input, which FrameBatch clears), the message
  handler 0x991a30's +0xc94 / +0xca0 (5), +0x1068 .. +0x106f and +0x1074 .. +0x1077 (24: a writer not found; FrameBatch turns +0x106c by the node's rotation).
**What a frame reads outside the mover, and who supplies it** (R read from a dump in the replay, A taken from the image after, S searched, D derived):

| step | input | replay | a host supplies |
|---|---|---|---|
| FramePoints (batch 0x991370) | the hero's place, his three joints, whether he has the component 0xb244ea0 | not replayed (in no dump) | the ped's place and bones |
| FillSources | the frame number; the query's actors in order and whether each was listed; each actor's facts; the lock's target | R; R (ccm_add); A; not seen | its own list of enemy peds: valid, onScreen, seen, a FramingTarget handle |
| FrameBatch | the active byte; the node's turn; the blender's four BoomMod words; frame number, frame time, time scale; vf28; a camera component | A; S (none); R; R; S (1); assumed | whether the combat camera is the hero's; no turn; the hosted blender; its clock; 1 |
| FrameA / FrameB (not ported here) | the stick, the camera node's matrix, the follow modifiers | their writes are the take's | the stick; until ported, the frame matrix and the angles |
| PickZoomEntry | the blended context's ZoomToFit name | R (the words it left) | the hosted blender |
| TrackTargets | the lock's mode, target, clock, valid; the framer's target; the attack component's answer, clock, target; the hero's place; clock, frame time, frame number; every source's place; the framing target components | R; R; R / S (the target); R or S; R; R (camera-7) or S; A (kind) and D (stamps) | the lock and attack targets of its own targeting, the peds' places, a FramingTarget per ped |
| TargetPlace (inside TrackTargets) | PlaceIn: the main target's place, handle bits, state (flung / knocked up / yanked with its numbers), MoverStandard, the hero's place; the predictor's casts | the answer and the mover's words are the take's (not replayed) | the ped's place; flung / knocked up from the hosted bot states; HostPredict for the casts |
| PivotTrack | the hero node's matrix, the camera actor's place, the blended BasePivot, the ground component, the lens and aspect, the offset component, the pivot component | R; R; R; R; R / S (aspect on 26); R; R | the ped's matrix, the camera's place, the hosted blender, a ground probe |
| CollisionSourceStep | the hero's matrix and place, the MoverStandard's offset, held, the blended CollisionSource, the ceiling and floor probe | R; S; S; R; R | the ped's matrix, no offset, the probe |
| Solve | dt, snap, collide; the blended FOV and distances; the hit effects component; the lens and aspect; the pitch offset; the camera actor's place; the scale limit; the collision | R; R; R; R / S; S; R; S; R (ccm_collide) | the frame's dt, the hosted blender and hit effects, its own camera collision |
| ZoomFit (batch 0x9912d0) | the entry, the clock, the frustum; the node's place; the stamps; the base context; the nine enemy-class facts | R; R; D; R; D (R for rage and grabbed) | the install's entry, its clock, ShapeFacts ([ours]: no to the nine) |

**Read only**: the enter vf12 0x990180 (300 instructions, 41 calls: it calls 0x997ea0 with snap, 0x997470, 0x996a50), the reset vf10 0x9906a0 (78, 15), the selection
0x1065590 and its requests (Hex-Rays in data/re/ida/decomp).

**Untouched**: everything in "the mover's frame" above that is not marked ported; the put's nine other callers (0x9c81e0, 0x9c82a0, 0x9c8350, 0x9c86b0, 0x9c9ed0,
0x9ca070, 0x9cc7a0, 0x9cc870, 0x9cc990); who sets the external state (+0x78) and the contexts put on by name (+0x6e0); the three components 0x9975b0 asks for a main
target (handles +0x1010: mode byte +0x54, target +0x74, clock +0x60, 0x9d9300; +0xff8: 0x9d6e30; +0x1000: 0xf271a0 / 0xf27050, clock +0x88) and the component
Camera2::CombatCameraFramingTarget (0xae71e80) each framed actor carries; the pivot component at the handle +0x100c (what moves its two points +0x7c / +0x90 and its
weight +0xbc); the ground component at +0xfec; the selection's six predicates; what the hero's four flags of the base context's step are.

**Nothing is hosted and nothing in the plugin's behaviour changes.**

**Since claude-camhost round one: the selection is ported (section 7); it replaces step 4 of the list below and corrects section 1c.**

**Next steps, in order** (what a host needs first comes first)
1. A take for the main target's place (the hooks are in the spec, not yet loaded in a game): `harness/fight.py --plan
   fight:12,xhold,x@0.3*4,yhold*3,xhold,x@0.3*4,launch,airlaunch,yhold*2,finisher,fight:8,xhold,yhold*2,x@0.3*4,finisher,leave:20,wait:20` on
   peter_motorpool with combat_camera.spec, combat_camera_blend.spec, hit_effects.spec, finisher_feel.spec, hit_pause.spec, health.spec,
   data/scratch/claude/fight_min.spec and, last, combat_camera_predict.spec (drop it, then ccm_tm_state, if the frame rate falls). Then
   TargetPlace replays from ccm_tmain's actor and node, ccm_tm_state's state and ccm_tm_pred's body: xhold knocks up, the fourth x flings,
   yhold yanks (**inferred** from the moves' names: which state each gives is what the take will show).
2. FollowCameraMover's FrameA (0x9999c0: 0x99ab50, 0x3345320) and FrameB (0x999a50) on the combat mover's image: the last unported writers
   inside the frame ("the frame as one" lists their bytes). msm2/camera.h has both for the follow camera on a typed struct.
3. The frame points' batch 0x991370 on its own (ccm_batch0's images are in dev/camera-8 / 9; its inputs are in no dump: the hero's joints).
4. The enter, the reset, the selection and the host: the second worker's (section 7).
5. Last: ScaleByEnemyDistance (no rule of the install has one; the loader counts it `unported`), the shape types 1, 2, 3, 5, 7, 8; the
   next query's request 0x36ad460 (a host has its own list).
6. Weak spots still open: no take checks the sphere shape or FitShapeAt (a take would need an enemy of a class a rule names standing at
   10 m: the kSlayer rule's sphere; the derived class facts bend with the shape, so the dump that settles it is the framing target
   component's +0x5d read at ccm_cond, in no hook); the filler's actor facts are taken from the image after (the dump that holds them: the
   actor at ccm_add, its WAMTarget and BotOnScreenTracker, behind Actor_FindComponent); the MoverStandard offset and the scale limit as before.
7. port/predict/landing.cpp (not the camera's file): a hit place with an infinity and a NaN gives a NaN of the other sign than the exe's
   (the order of the products along up); found by this round's oracle, which keeps the predictor's world finite.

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

## 1f. dev/camera-1 .. 3 **[take]** (round ten; the first takes with the mover whole and with the blender)

All three start on the perch over the motorpool, drop, and take one unaware guard down from behind; the fight proper starts when the yard is alerted. **None of them
has a fight's end**: `cm_select`'s byte +0x142c is 1 from the first activation to the last frame of each, the HUD and the minimap's red dots stay.
- **camera-1** (fight:40, walk:25, wait:25; frames 3048 .. 8803): reasons 0x81 / 0x80 / 0x90 / 0x08 with the follow camera for the first 27.8 s (the approach and the
  takedown), the combat camera from frame **4717** to the end, but for 29 frames (7504 .. 7533: reason 0x08, a hero state's). Walking does not leave the fight: at
  the end Peter stands in a corner behind barrels with the hunters round him, hit and on fire.
- **camera-2** (with ccm_blend; fight:25, walk:15, wait:20; frames 2835 .. 6338): the combat camera from **4265**; the walk takes Peter onto a wall, and the camera goes
  back and forth (follow 4479 .. 4572, 4698 .. 4729, 4784 .. 4878, 5022 .. 5529; the reasons go 0xc0, then 0x81); combat camera from 5529 to the end, Peter fighting a
  group under a roof (the ceiling context is at work: 984 updates).
- **camera-3** (fight:30, leave:25, wait:25; frames 2916 .. 8022): the combat camera from **3988**; the leave (RT and jumps) switches four times (follow 4961 .. 5566,
  6027 .. 6087, 6138 .. 6161, 6234 .. 6368) and ends in a garage with the hunters round Peter: combat camera to the end. The plan that ended the fight in dev/hitfx-6
  did not end it here.
- A frame's order: the camera manager's update with the selection (and an enter inside it: vf12, with a snapped solve of dt 0), the follow mover's FrameB, **the
  blender's update**, the combat mover's vf13 (FrameA: its solve returns at once), its FrameB (the solve), then on a worker thread a second 0x9945e0 call. The blender
  (0x8ed8 bytes) lies 0x1160 behind the mover in memory. The blender updates every frame, combat camera or not (its +0x7e says whether its camera is the active one).
- ccm_reset never fires in the three takes.

## 1g. dev/camera-4 .. 6 **[take]** (round eleven; recorded by the lead with round eleven's hooks, 60 fps)

- **camera-4** (the blender plan: fight, launchers and air combos, jumprb, two finishers, leave:20, wait:20; frames 2880 .. 9070; both specs, the clock dump 0x50
  bytes: no frame number): the combat camera from frame **3834**, on to the end with switches during the leave; no fight's end.
- **camera-6**: the same plan with the frame number in the clock dump (0x58).
- **camera-7** (round fourteen's take, recorded by the lead: camera-6's plan with round thirteen's hooks; frames 2749 .. 8359, the frame rate dips to about 20
  fps in places): vf13 runs on 2830 frames, the enter twice, no reset. The pivot blend's component is never on (+0xb0 is 0), the ceiling never limits a
  height, the pivot is lowered toward the ground after 2200 calls. During a finisher (frames 4451 .. 4869) the collision source's x and z leave the actor's
  for 375 calls (up to 0.2 m): the node's own matrix or the offset component, not seen.
- **camera-5** (fight:25, a go-to to the start perch, wait:35; frames 2860 .. 7473; combat_camera.spec only): **the combat camera is switched off for good**: the
  camera manager's wanted byte (+0x142c) goes 1 -> 0 at frame **5001** with the hero about 40 m from the yard's centre on his way up (reasons 0x80: 0x8b4a90 says
  no, from 4991) and stays 0; the mover's solves end at 4946; five enters, no reset. The fight itself does not end (Hero::Attitude's +0x70 is still 5.0 on the last
  frame: the snipers). This is the take for the selection's port. Still unseen: the LastEnemyKill camera (it needs a save with a small group to knock out).
- **The puts** (ccm_put: 59 in camera-4, 61 in camera-6; ccm_find 18 / 20): 0x9cc9f0(blender, context, name hash r8d, layer r9d, operation [rsp+0x28], ...).
  - 13 / 17 by the update's 0x9d1e80, owner "Internal", layer 0, operation 2, always in pairs on a change of the base context (the old one's hash, then the new
    one's: 0x9987cd0f Ground and 0xb085c380 **AirWithGroundBias** alternate in the air combos: round twelve's correction of the name); the contexts have
    ModifyType 1 (kPermanent), GainIn -2. Both are puts on (the second replaces the first in the waiting layer), priority 2 (kDefault).
  - 42 in each take from outside the update with the owner string "void __cdecl Hero::Comba..." (a function's name: Hero::CombatCameraManager's), layer 4,
    priority 1, hash 0, an empty context of ModifyType 3 (kResetAll) and byRequestor set: a take-off of whatever that owner put on layer 4.
  - 2 + 2 / 1 + 1 with no owner name on layer 4, priority 0 then 1: the named contexts of moves (the finishers). (The fifth argument is a priority, not an
    operation: section 6.)
  - None by 0x9d1b30 ("External State"): the external state is not used in these fights.
- ccm_flag: 18508 / 8568 calls (the hero's four flags a frame while 0x9d1e80 runs); ccm_boom once an update.

## 4b. The takes' hooks (each at most twice a frame)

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

Cautions for the recorder: 0x990870 begins with `test rdx, rdx` / `je rel32` and 0x9c9760 is an eight-byte leaf; both hook. ccm_planes also fires once a frame
from a worker thread (another caller of 0x9945e0), ccm_dir and ccm_frame twice on an enter's frame.

## 4c. The hooks added in round eleven, and the plans asked for

**Round sixteen adds no hook and asks for no take.** dev/camera-9 (the lead's take with round fifteen's hooks: 5371 frames at 60 fps) has the close mode on after 57 calls of 0x998350 (the air combos), the garage's ceiling over 3428 calls of 0x993460 and a knock-down of the hero (frames 4608 .. 4629).

**Round fifteen's hooks, loaded in dev/camera-9** (combat_camera.spec; 32 hooks in the file): ccm_cond (0x995bf0: one condition of a rule with its answer in al, the condition's 0x60 bytes and the 0x84-byte list of target indices before and after; at most 15 calls a frame with the install's entry) and ccm_close (0x9962a0, the CloseMode condition, with the mover whole before and after: it runs only while the base context is an air one). The take asked for: the usual set with combat_camera_blend.spec and the plan of dev/camera-6. If the rate falls, drop ccm_batch0, ccm_batch1 and ccm_fill's dumps first (round fifteen did not get to them; dev/camera-8 has them).

**Round fourteen's hooks, loaded in dev/camera-8** (30 hooks in the file then): ccm_fit (0x998350 with the mover whole before and after and the
entry's 0x88 bytes), ccm_rule_on (0x996760: the rule in rdx, the answer in al), ccm_rule (0x993500: the rule's 0x78 bytes, the fit distance before and after, al),
ccm_fill (0x9972e0 with the mover whole), ccm_add (0x992490, up to 48 a frame), ccm_batch1 (0x9914d0) and ccm_batch0 (0x991370) with the first mover of the
batch whole; `node` on ccm_zoom and `target` on ccm_pitch are 0xc0 bytes (the node's own matrix +0x78 .. +0xb8); `probe` on ccm_limit (the ground component's
+0x2bc: ceiling and floor) and `ground` on ccm_pstep (found +0x24c, height +0x1b8). **ccm_tpos is dropped** (0x378800 is called from everywhere; dev/camera-7,
which has it, replays 0x9975b0 whole). About 44 KB a frame more than dev/camera-7 for the five new mover dumps: if the rate falls, drop ccm_batch0, then
ccm_batch1, then ccm_fill's dumps. The take asked for: the usual set with combat_camera_blend.spec and the plan of dev/camera-6
(`fight:12,xhold,x@0.3*4,xhold,x@0.3*4,jumprb@2*2,finisher,fight:8,xhold,x@0.3*4,finisher,leave:20,wait:20`).

**Round thirteen's hooks, loaded in dev/camera-7** (24 hooks in the file then): `node` and `heroxf` on ccm_zoom; for 0x9975b0 ccm_tlock (0x9d8ab0),
ccm_tframer (0x9d6e30), ccm_tattack (0xf271a0), ccm_tmain (0x9952d0 with the mover whole before and after) and ccm_tpos (0x378800, up to 40 a frame: the hero's and
every source's position); for 0x997ea0 ccm_pbase (0x3333780), ccm_poff (0x3333910), ccm_pblend (0x9d5ea0 with the component and its config), ccm_pstep (ProfileStep)
and ccm_pease (ExpDecay), each limited to its caller's range. ccm_limit now fires twice a frame (0x997ea0 calls 0x993460 too). Drop order if the frame rate falls:
ccm_tpos, then ccm_pstep / ccm_pease. The take asked for: the usual set with combat_camera_blend.spec and the plan of dev/camera-6.

Round twelve added to combat_camera.spec, **not loaded in a game**: `ccm_limit` (0x993460: the collision source's height before and after the ceiling's limit)
and two dumps of ccm_pitch (`target` rdx 0x80, `actor` [rdx+0x10] 0x100: where the hero's matrix and position may lie). The two spec files merge with the usual
set (85 hooks). No take is needed for them alone; they ride on the next take of the mover.

In the two spec files since commit 7de12b3de: combat_camera.spec has vf13's three callees with the mover whole (ccm_track 0x9975b0, ccm_zoom 0x997ea0, ccm_pitch
0x996b40; the framing targets the zoom rules read are the mover's own +0x580 .. +0xcb8, 36 bytes each, count +0xcb8: 0x9945c0 is their getter).
combat_camera_blend.spec has ccm_blend with the config's image and the clocks (time scale, game clock, frame time, frame number), ccm_put 0x9cc9f0 with the
blender whole before and after, ccm_find 0x9c93b0, ccm_boom 0x9c8da0 and ccm_flag (0xfb94e0 as 0x9d1e80 calls it: the hero's four state flags). The ceiling's
Ramp is not hooked (rip-relative second instruction; the replay searches the distance).

Plans sent to the lead:
- the blender: `fight:12,xhold,x@0.3*4,xhold,x@0.3*4,jumprb@2*2,finisher,fight:8,xhold,x@0.3*4,finisher,leave:20,wait:20` (air combos for the air contexts, finishers
  and moves for the named ones and for BoomMod with dynamic framing, the garage for the ceiling).
- a fight's end with the mover whole: `fight:25,goto:-689.1,33.5,-2444.0,wait:35` with a new step that goes to a point: the start perch, the first hero position
  of every peter_motorpool take, a roof 78 .. 88 m south of the yard's centre (about (-680, 1.3, -2365)), beyond Activation's 50 m. `leave` has no fixed
  direction: dev/hitfx-6's ran south into the river (out of combat 190 m out at (-721.7, -3.2, -2571.8)), dev/camera-3's got 44 m away and came back, dev/camera-1's
  walk ended 17 m from the centre.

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

## 6. The context blender **[exe, take]** (round ten)

`Camera2::CombatCameraContextBlender` (0x8ed8 bytes): +0x48 the mover's handle, +0x50 the config (0x1638 bytes: six base contexts from +0x30, CeilingContext +0x12f0,
CeilingContextBlending +0x1610, the named contexts' array), +0x70 the base context's name hash (the CRC of the name: 0x9987cd0f Ground, 0xb085c380 AirWithGroundBias, 0x7310f4c8
GroundWithAirBias, 0x96359132 Air, 0x7097b112 Perch, 0x81026eec Beam; the config holds them in this order), +0x74 / +0x78 the external state's name now and asked, +0x7c / +0x7d two bytes that force the
states to be put on again, +0x7e the camera is the active one, +0x80 / +0x88 (f64) the clock at the last change of either state, +0x90 the ceiling weight, **+0x98
the blended context** (what the mover reads), **+0x3b8 a second context** (each part the top held layer asked for), +0x6e0 the contexts put on by name (0x328 each: the
hash, then the context; the mask of used ones at +0x3960), then a channel a part, all eight in one layout: BasePivot +0x3968, CollisionSource +0x4538, FOV +0x4fc8,
BaseCameraDistance +0x57d8, PitchLimits +0x5fe8, DynamicPitch +0x6938, BoomMod +0x7148, ZoomToFitEnemiesByName +0x7b38; +0x8488 a mask of the layers put on
since the last update, +0x8490 a hash map of the named contexts (name hash to index).

**The update 0x9d2360(blender, dt)** (the component's batch 0x9c4340: dt times the component's +0x18; once a frame, before the mover's vf13): +0x7e = the blender's
camera is the active one (0x3361940); the unscaled time = the frame time 0xc10e6e8 / the time scale 0xc10e6a0 (0 when the scale is not above 0); while active
0x9d1e80 and 0x9d1b30; 0x9c6c40; 0x9d1180(unscaled, dt); while active 0x9d18c0(unscaled).
- **0x9d1e80** (ported: BaseContextStep) picks the base context: Perch with the hero's flag 0x400, Beam with 0x200 (0xfb94e0 on the +0x1f0 object of the hero's
  component 0xb1f26d0); with flag 2, or flag 8 and a y below 0 of the vector the component's +0xf8 object's vf16 answers: once 0.5 s have passed since the last
  change (blender +0x80), GroundWithAirBias when the mover's +0xcc0 is above 0, else Ground; else (the hero in the air), while the mover's clock +0xcb0 is at most
  0.2 s old, Air when +0xcc0 is above 0 or every framing target (mover +0x580, 0x24 bytes each, count +0xcb8) has the flag 0x800, else AirWithGroundBias. On a
  change (or the byte +0x7c) it puts the old context and then the new one on layer 0 (priority 2, the requestor is the handle of the blender's actor, owner
  "Internal") and stamps +0x80.
- **0x9d1b30** (ported: ExternalStateStep): when the state asked for (+0x78) is not the one on (+0x74), or the byte +0x7d is set: the one on is taken off layer 2
  (priority 1, by name and by requestor), the one asked for put on (owner "External State"). "LastStand" (0xec8b1cf9) is asked off by the step itself 0.5 s after
  its start once the float 0x9f97444 is 1. A bit of 0x99371ec makes it trace the put (not ported).
- **The put 0x9cc9f0**(blender, context, name hash, layer, priority, requestor, takeOff, every, byName, byRequestor, the name's text, the owner's name) (ported:
  ContextPut) leaves each part the context modifies waiting in its channel's layer, with a fade built from the context's header (0x9c4840: BlendType kGain is a
  spring of GainIn / GainOut, kTime the timed curve over TimeIn / TimeOut; kTemporary holds for Duration on the DurationType's clock, kPermanent until taken off).
  ModifyType kResetSelected / kResetAll and the takeOff argument make take-offs; `every` (and kResetAll) takes the unmodified parts off too, with a fade that says
  "keep the layer's own" (+0x45). The priority: the argument when above 0, else the context's DefaultPriority; kAutoDetermine becomes kHeroHighPriority for the
  hero's own handle (0x99c92c0) and kDefault else. A part's put (one code for the eight parts) refuses a request of lower priority than the waiting or the held
  one of another requestor; a take-off byName / byRequestor acts only on the held context of that name / requestor. ZoomToFit's part gets the two bytes swapped.
- **0x9c6c40** (ported: PutsStart) starts what waits: a layer put on takes the waiting part and fade, stamps the frame number, and starts from the blended part
  (from its own value, keeping its spring's velocity, when a layer above has a weight and it has one); with the byte +0x7f (the enter's update) layer 0 starts at
  full weight; a layer taken off takes the waiting fade (0x9c7090, unless that one says keep) and starts to fade out. Layer 4's puts are dropped while the camera
  is not the active one. BoomMod's and ZoomToFit's layers switch at once.
- **0x9c93b0** (ported: FindContext): a context put on by name (+0x6e0), else one of the six base contexts, else the config's named one through the map.
- **0x9d1180** (ported: ContextsBlend) runs the six channels (below); each leaves its result in the Modify byte before the blended part and the second context's
  IsModified in the one before that part, and a bit in both contexts' masks (0x200, 0x800, 0x8000, 0x20000, 0x80000, 0x200000, then 0x2000 and 0x800000). While no
  layer sets the second context's distance, the blended distance goes to the mover's held copy (+0x55c) by the weight the channel left short of 1 (blender +0x5fd0)
  and the second context's takes it. BoomMod (five 0x58 layers from +0x7670) and ZoomToFitEnemiesByName (five 0x50 from +0x7fe8) are not blended: the top layer in
  use is copied to both contexts, a layer whose hold time ends is taken off at once; 0x9c8da0 runs between the two.
- **0x9d18c0** (ported: CeilingMix) eases +0x90 to Ramp(the hero's ceiling distance, BeginDist 5, EndDist 3) and mixes the ceiling context's modified parts (the
  install's: BasePivot and PitchLimits) into the blended context.

**BoomMod's mix 0x9c8da0**(blender, the blended OffsetDist and DynamicFramingOffset and the second context's DynamicFramingOffset from before the pick, unscaled
dt) **[exe: the disassembly, Hex-Rays not used]** (ported in round eleven: BoomMix):
- The gain: of the layers from 4 down to the first whose weight (+0x7af8 + 4 i) is above 0, the one with the highest stamp (+0x7b0c + 4 i, u32: the frame number
  of its put; a later equal stamp does not replace). Its fade's spring gain (+0x28) when it is a spring's, else max(-2.30258 / max(time, 0.1), -15) with the
  fade-out time (+0x10) when the fade's target (+0x38) is not above 0, else the fade-in time (+0xc).
- The targets, both 0 unless the second context's BoomMod is modified (blender +0x4e0). Offset: min(max(distance + OffsetDist, DistMin), DistMax) - distance (the
  second context's distance +0x5b8 and BoomMod +0x510 / +0x514 / +0x518), not above 0 for a negative OffsetDist, not below 0 for a positive one.
- The dynamic framing (ApplyDynamicFraming +0x51c) keeps a side in blender +0x8ec0 (0 none, 1 left, 2 right) and a retry byte +0x8ed0. The side is decided when
  the highest stamp is the frame before's (the frame number 0xc10e6f4 less 1), or on a retry; never on the put's own frame (the framing target stays 0 then).
  A side asked for at blender +0x6d8 wins (2 gives side 1, 1 gives side 2). Else by geometry: a direction (blender +0x8ec4 when not zero; else the +0x88
  vector of the mover's component 0x994a40 when 0x9d8a90 says so and it is not zero; else from the hero's actor to the mover's target actor, handle mover
  +0xcc8; else the hero's forward), flattened, turned 3 degrees by 0x3129560 toward the side already held; with the hero's position relative to the camera
  actor's: behind the camera (dot < 0) keeps the old framing offset for the frame and sets the retry byte; else the side is 1 when the cross product's sign is
  not negative or DynamicFramingOffsetRight (+0x524) is 0, else 2 (none when both offsets are 0). The framing target is |Left (+0x520)| for side 1, -|Right| for 2.
- ApplyPitchFraming (+0x528): 0x9d6d30(the mover's component at handle +0xff8, the target actor's handle bits); else, and without a modified BoomMod, 0x9d6cd0
  on it.
- Both ease by ExpDecay(old, target, gain, unscaled dt): the blended BoomMod's OffsetDist (+0x1f0) and DynamicFramingOffset (+0x20c), IsModified (+0x210) 1, masks
  |= 0x181; the second context's OffsetDist and DynamicFramingOffset take the targets (masks |= 0x81). The side returns to 0 when the eased framing is within 0.05
  and its target is 0.

**A channel** (ported: ChannelBlend) holds for a part of V bytes four arrays of five parts (the puts that wait, the value a layer started from, the value
it has reached, the value asked for), two arrays of five 0x48-byte fades (the waiting puts', the layers'), five weights, five stamps, the weights' sum, a byte
"a put waits" and the top layer. From layer 4 down, each layer in use (its asked
part's IsModified) steps its weight: by SpringStep to its target, or by the clock: in over the fade-in time with the curve 6u^5 - 15u^4 + 10u^3, out from the peak over
the fade-out time. A layer fading in or held is `from` + (`asked` - `from`) x weight and counts its hold time down (on the unscaled or the scaled time by the
context's DurationType); when that ends it starts to fade out (the spring's gain through 0x9d2410, or the fade-out time x the peak). A layer that fades out to 0.01
is taken off. The layers are mixed into the blended part from the top until the weights reach 0.99; the first held layer's asked value is the second context's part.
The six copies of this code differ in the part's lerp and copy and in the operand order of two instructions (msm2/combat_context_blender.h: `peakFirst`, `ratioFirst`).

**The parts** (`re/reflect.py '^CombatCameraContext'`): BasePivot 0x70 {BasePivotOffset: a DDLVector3 object +0x28 with x y z at +0x48, MaxGroundInfluenceScreenPct
+0x58, IsModified +0x5c}; CollisionSource 0x60 {CollisionSourceHeight +0x28, CollisionSourceHeightJoint (a string) +0x30, IsModified +0x40,
CollisionSourceHeightOfJoint +0x48}; BoomMod 0x58 {OffsetDist +0x28, DistMin, DistMax, ApplyDynamicFraming +0x34, the framing offsets, IsModified +0x48}; FOV,
BaseCameraDistance, DynamicPitch 0x40 {the number +0x28, IsModified +0x2c}; PitchLimits 0x50 {MinWideDegs +0x28, MinSettleDegs, IdealSettleDegs, MaxSettleDegs,
MaxWideDegs, BiasTowardsMinForCloseCamera +0x3c, IsModified +0x3d}; each ends with SourceNameHash, Priority, Requestor. A context's header: DefaultPriority +0x28,
ModifyType +0x2c, BlendType +0x30, DurationType +0x34, Duration +0x38, GainIn +0x3c, TimeIn +0x40, GainOut +0x44, TimeOut +0x48.

## 3. The plan (more than one round)

1. A take with section 4's hooks: which mover runs, its whole image before and after each solve, the blended context per frame.
2. Read and port in this order, each with an exe oracle (1M cases, hand mutants) and a replay of the take: the context blender's blend (its update, then
   the contexts' selection by ground / air / perch / beam / ceiling and the named contexts' timers); the mover's enter and reset; the solve's helpers
   0x996a50 and 0x993100; the solve 0x990870; vf20 and vf13; the activation rule in the camera manager.
3. The configs from the install at run time (assets::ConfigNode), with the classes' vf10 defaults (the hit effects' config taught that the asset leaves
   defaults out).
4. Host it behind the camera frame in ported.cpp only when the whole update replays against a take; the hit effects (already ported) then ride on it, with
   its phase-out live for the first time. Until then the follow camera stays.

## 7. Selection, enter, host (claude-camhost; log docs/log/claude-camhost.md)

### 7a. When the combat camera is the hero's **[exe: disassembly; oracle; take]**

Ported: port/camera/combat_selection.cpp, msm2/combat_selection.h; oracle tests/camera/combat_selection_oracle.cpp; replay tests/host/combat_selection_replay.cpp.
Two functions decide, both on the hero camera manager `cm` (the object 0x10665a0 updates; its follow camera's handle is +0x1a8, its combat camera's +0x1ac,
the one last chosen +0x1b8):

1. **0x105ba80, the manager's batch update** (0x105a570 walks the managers; `ActivationWeigh`), once a frame: it weighs the manager's enemy list (+0x1320,
   at most 64 actor handles, count +0x1420; the update 0x10665a0 copies it each frame through 0x36a8a70 from the component at the handle +0x25c, whose
   class is not read: 19 .. 26 enemies in dev/camera-5, the whole yard) into the **wanted byte +0x142c**. Each enemy that resolves and has no RidableRider
   component adds `1 - t`, t its distance from the hero between `PerEnemyMinDist` and `PerEnemyMaxDist` of CombatCameraConfig.Activation: **CombatCameraOff
   20 .. 30 m while the combat camera is not the active one, CombatCameraAlreadyOn 30 .. 50 m while it is** (the install; the class defaults are 15 .. 30
   for both). While the hero moves faster than 1 m/s (vf27 of [cache+0xf0]: speed and direction; the function is not identified) an enemy behind him (the
   flat direction to it against his direction at -0.7 or less) and farther than CombatCameraOff.PerEnemyMinDist adds nothing. The byte is 1 when the total
   reaches **ActivationThreshold 0.6**. So: one enemy within 24 m switches it on (20 m: weight 1; 24 m: 0.6), two at 27 m do; once on, one enemy within
   38 m keeps it; running away with every enemy behind and beyond 20 m drops it at once. It also writes the count weighed (+0x1424) and the last weighed
   handle (+0x1428).
2. **0x1065590, the selection** (`Select`), once a frame from the update, in this order:
   - A hold-off time +0x12d0 above 0.0001 s counts down and nothing else happens (reason 8). 0x1060f20(cm, seconds) raises it (max); its one direct caller
     is HeroStateWallCrawlToJumpLocal's vf13; the takes have about 3 s of it before the first fight (who set it there is not read).
   - In mode 4 of the table at [cache+0x78] (0x1069280) the follow camera is asked for at once if the combat camera is the active one.
   - **Reasons for the follow camera** (mask +0x1310): 1 one of the hero's macro flags 0x3d5004 ([cache+0xa8] +0x4c); 2 macro flag 2 outside
     HeroStateMeleeParkourPivot; 0x100 the component [cache+0x1c0] saying no (0x10cb0d0: inside a CameraContextVolume, or bit 1 of the hero's byte
     +0x770); 4 HeroStateSwingJump without macro flag 0x2000; 0x10 HeroStateFall for more than 1 s; 0x20 HeroStateSyncedAnimAttach; 0x40
     HeroStateWallCrawlEnter and the six WallCrawlTo* exits; and without a bit: HeroStateWebYankCollectible, and **HeroStateWebZip and HeroStateWebLineFire
     (without bit 4 of the state's +0x1d8) keep whichever camera is the active one** (they overwrite the answer so far). Macro flag 0x80000 overrules a
     reason while the combat camera is the owned one ([cm+0x48] +0x20) and no script holds the camera.
   - With a reason for the follow camera, or the script word [[cache+0x120] +0x68] not zero: follow (reason 0x80).
   - **Else the combat camera is wanted when one holds**: the volume component said yes; the combat camera actor's CombatCameraPreRotate component is in
     a mode (0x9d8a90: its byte +0x54); its context blender holds a full timed entry (0x9ca240) or has something on layer 4 (0x9ca220: the moves' and
     the Hero::CombatCameraManager's contexts, section 1g); **the wanted byte**; the hero's CombatCameraManager is in mode 2 (0x10395d0: its pivot blend
     is on); the debug global 0xc1e5a60 is 1. Then the clock +0x12c8 is stamped while either camera is the active one.
   - **Else the active combat camera is kept for Activation.DeactivationDelaySecs (4 s in the install; class default 5) after the last stamp**; else the
     component at +0x1314 may still ask for it (0x8b4a90: its +0x4a4 object's byte +0x120 is 2; the handle is 0 in every take); else follow (reason 0x80).
   - Gates: +0x130c not zero forces the combat camera, +0x1308 not zero forbids it (unless the pivot blend is on); the global 0x99e7658 (1 in the
     image) is 2 for always, 1 for the reasons, else never. **Bit 5 of the hero's byte [[cache+0x250] +0x76f] keeps the follow camera while it is the owned
     one** (reasons 0 and the wanted byte 1 with the follow camera: 134 calls of dev/camera-5; what sets the bit is not read).
   - The request goes out only at a change of the owned camera: 0x105eb60(cm, -1) for the combat camera, 0x105f0e0(cm, -1 or 0.4 with a script, 0) for
     the follow camera. +0x1b8 gets the chosen handle, the byte +0x12de is cleared.
   "Active" is the camera system's answer for the manager's player (0x9efee10): the camera it blends to (0x2985540), else the current one (0x2985910).

Section 1c's reading is corrected by this: reason 8 is the hold-off time (not a hero state's), reason bit 7 is "no reason for the combat camera or a
reason against it" (not 0x8b4a90 alone), and the distance to the enemies is not in the selection but in the batch update.

| function | oracle cases | code mutants (mismatches of 6,000,000 checks) | replay |
|---|---|---|---|
| 0x1065590 with 0x1069280, 0x10cb0d0, 0x9d8a90, 0x9ca240, 0x9ca220, 0x10395d0 / 0x9d5df0, 0x103b5f0, 0x8b4a90 / 0x329f0b0 (the predicates run as the exe's own code on fake objects) | 1,000,000 of 2,000,000 (half with their numbers on the thresholds), 0 mismatches: the manager's 0x1440 bytes, the request and its blend time, the pivot blend's call | hold-edge 33111, hold-dt-edge 10942, hold-dt-nan 3854, back-time-swap 90537, cinematic-chosen 9504, macro-mask 555, macro2-pivot 143488, macro2-stateless 25548, swingjump-flag 28494, fall-edge 11787, zip-adds 1639, linefire-bit 5691, yank-dropped 12346, wallcrawl-before-zip 105795, overrule-bit 19466, overrule-active 22447, pivot-owned 49944, script-ignored 57995, stamp-combat-only 29288, stamp-always 121428, keep-edge 3712, keep-nan 902, keep-double 746, keep-owned 15065, far-unresolved 15978, wanted-ignored 59794, prerotate-ignored 10079, debugforce-any 2646, gate-debug 19678, gate-force 72388, block-pivot 7794, herobyte-bit 66688, follow-guard 59940, combat-request-active 144872, clear-12de 875198, pending-ignored 52577, holds-nan 49, holds-byte 79819, layer-bit 48648, mode-order 11219, volume-bit 80628, volume-nohero 39788, far-kind 12546; **0, equivalent**: overrule-script (with a script word the answer is the follow camera whether or not macro flag 0x80000 overrules the reason) | **every cm_select call of eight takes: 42,822 calls, 0 differ** (dev/camera-5 4616, camera-2 3506, camera-3 5109, camera-4 6190, camera-6 6009, camera-7 5611, camera-8 5889, hitfx-6 5892): the mask, the stamp, the hold-off, +0x12de, the chosen camera, and a request for the combat camera on exactly the frames of the mover's enters (33 enters). 34,063 calls replay with the read inputs alone; 8,759 need one or two searched inputs (below) |
| 0x105ba80 | 1,000,000 (6,092,386 enemies weighed), 0 mismatches | dists-swap 95093, behind-edge 1938, behind-dist 605, behind-dist-edge 1823, speed-edge 2766, range-eps 7588, equal-half 4952, below-nan 4354, threshold-edge 37010, rider-counted 240825, nowhere-zero 7410, handle-slot-mask 363044, flat-zero-edge 40, flat-with-height 172, distance-flat 1328, distance-zero-edge 11766, clamp-order 50130 | **none**: the enemies' places and the hero's speed are in no dump. The takes agree in kind (dev/camera-5: the byte goes 0 -> 1 with 19 enemies listed at frame 3730 and 1 -> 0 at 5001 on the way out). Hooks for a take: re/specs/enemyreact/combat_selection.spec |

**What the replay reads and searches.** Read: the frame time, the manager's words before the call (cm_select), the cameras' handles and the chosen one
(cam_cm), the wanted byte, the hero state's class and the time in it (state_enter; a Local class counts as its base), DeactivationDelaySecs from the install.
Kept by the replay: the owned camera (taken as the camera system's active one), the clock between stamps. **Searched** (no dump has them; tried only when
the read inputs do not give the take's words): one of the macro flags 0x3d5004 (the calls with reason 1: 542 in dev/camera-5, 6,682 in all), macro flag
0x2000 (a SwingJump without reason 4: 1,037), bit 5 of the hero's byte (1,102), a script's camera (7, dev/camera-8), the fall's second counted a frame
the other way (10). Never needed: another reason for the combat camera than the wanted byte, the far reason, macro flags 2 and 0x80000, the other camera
still active. A searched replay absorbs mutants (the list in the log): against it fail only swingjump-flag (79 calls of dev/camera-5), herobyte-bit (134),
stamp-combat-only and wanted-ignored (62 of dev/camera-4); the oracle is the check, the replay shows the rule on real frames.

### 7b. The switch between the two cameras **[ported: port/camera/combat_request.cpp, combat_request_oracle 2 x 1,000,000 cases, 0 mismatches]**

The camera system blends (0x35df670 on 0xa196530 with a request built by 0x2984ae0: +0x40 the blend type, +0x54 the time, +0x5c / +0x60 0.2 / 0.2, +0x70
flags; the node blend itself is ported: port/camera/blend.cpp, 0x2987f60). The request functions choose the time, type and flags; their steps in the
exe's order are in docs/log/claude-camhost.md "Round five (Sonnet)". In short (the corrections of that round against this paragraph's earlier text are
marked NEW):
- **0x105eb60(cm, time), to the combat camera**: nothing if the override camera +0x200 is the owned one or the combat camera is already the one shown
  (current 0x2985910, then pending 0x2985540, both asked). `!(time >= 0)` (a NaN too) becomes **0.25 s with the pre-rotate component's byte +0x54, else
  0.5 s when the blender holds a full timed entry (0x9ca240), else 2.0 s**; 0 with the manager's byte +0x1270 or +0x12de. Type 1, flags 0x81; NEW: the
  8.0 is at the request's +0x6c (not +0x58) and only this request writes it. With the follow camera shown the follow camera actor's component
  0xc1fe940 is copied onto the combat camera actor's (0x33336f0): the combat camera starts from the follow camera's angles.
- **0x105f0e0(cm, time, mode), to the follow camera**: `time < 0` becomes **0.75 s** (a NaN passes through; the 0.4 s of a script's camera is the
  selection's argument); 0 with +0x1270 (NEW: +0x12de is not looked at here). NEW: flags 0x80 plus 2 when `!(time >= 0.0001)`; **in mode 0 with the
  combat camera shown (the blend back from combat) the type is 1, not 0**, the component 0xc1fe940 is copied the other way, and the time is 0 (a cut)
  when the combat mover's byte +0x1079 is set; mode 2 sets flag 0x20; bit 0 is set for modes 1 and 2 and cleared above. NEW: it also runs when the
  follow camera is already shown (its tail only: the FollowController's update with 0.01 s, a temporary user config, 0x105def0, 0x99a5c0, 0x1062c30),
  and always clears the manager's +0x1303.
- NEW: **the mover's enter vf12 0x990180 does not run inside either request**: neither calls it; both end in the camera system's apply 0x35ddd00
  (stubbed in the oracle; what it does, and whether the enter runs from it, is not read). The takes have ccm_enter on the request's frame with a
  snapped solve of dt 0; the reset vf10 0x9906a0 fires in no take.
- The host (combat_camera_host.h) still uses named constants for the times and type 0 for the blend back: to be moved onto the port (the list of
  what the host must answer is in the log).
Neither request function has an oracle or a port; the times above are read from the listing.

### 7c. Not done, and what a host needs **[plan of round one; 7d and 7e are what round two did of it]**

Not ported: the two requests (7b), the mover's enter 0x990180 and reset 0x9906a0, Camera2::CombatCamera 0x986f20 / 0x987190, the Hero::CombatCameraManager
(its mode word +0xc0, its puts on layer 4), the put's nine callers. **Nothing is hosted.** A host cannot build the mover's image from nothing: the
constructor's words and the enter's (the config pointer +0x3d8, the stick config copy +0x70, the zoom entry, the frame matrix +0x1018, the handles
+0xff0 .. +0x1014) are in no port; every replay starts from a take's image. So the order for the first host is: the mover's constructor defaults and the
enter (with the take's five enters of dev/camera-5 and the two of dev/camera-8 as replays: ccm_enter has the image before and after), then the host object
(the selection each frame with the answers below, the request's blend by port/camera/blend.cpp with 7b's times, the blender's update, vf13's steps, the
solve). The selection's inputs in the host: the wanted byte from `ActivationWeigh` over GTA's peds in the fight **[ours: which peds are the list]**; the
macro flags and the state classes from the hosted hero (the mapping of the host's moves to the fourteen classes is to be written); the volume, the
pre-rotate, the script word, the far component, the hero's bit 5: no **[ours]**; the blender's two answers from the hosted blender's image
(`BlenderHoldsCamera`, `BlenderLayerOn`); the active camera from the host's own blend.

### 7d. How the mover starts **[exe: disassembly; oracle; take]** (round two)

Ported: port/camera/combat_enter.cpp, msm2/combat_enter.h; oracle tests/camera/combat_enter_oracle.cpp; replay tests/host/combat_enter_replay.cpp.
- **The C++ constructor 0x991a30** (ClassInfo 0xae73370 +0xc0 and +0xd0 jump to it through 0x993d50; rounds thirteen and one took it for a message handler):
  three asset references at +0x3d8 / +0x3f8 / +0x418 (pointer, entry, two ids of -1, a held byte), the frame point count, the 32 framing targets and
  the 32 sources zeroed but their padding, the last target, the main target's actor, +0xcd0, 48 words of 0xffff at +0xe64 (0x992140 on +0xcd8), +0xf80,
  +0xf84 / +0xf88 = 0xffff, the twelve component handles +0xfec .. +0x1017, +0x1084, +0x1128. `Construct`.
- **The init vf0 0x98f8c0(mover, {actor data, prius})**, after FollowCameraMover's vf0 0x9998f0: the three config pointers (+0x3d8 the
  CombatCameraConfig of the prius' asset id +8; +0x3f8 and +0x418 two more assets, classes [0x9c1cb68] +8 and 0xc54baccb, not read further),
  LookCameraMover's 0x3346f60, then the plain defaults: the frame matrix = the camera actor's node matrix, the target +0xfb0 and the wanted place +0xfe0
  = the actor's position, **every distance (+0x554, +0x558, +0x55c, +0x564, +0x568) 5.0 m, the gain +0x560 -3, the distance's clock +0x570 -100 s, the
  snap byte +0x57c 1, the collision scale 1, the framing push +0x53c on, the stick scale +0xccc 1**, the zoom entry / rule speed / name, the clocks, the
  close mode's words, the boom words and the ground's words zero; and seven components added to the camera actor (0x28a42c0), their handles to the
  mover: the context blender 0xae767a0 (+0x1008), 0xae76690 (+0xff4), the pre-rotate 0xae76cb0 (+0x1010), the pivot blend 0xae76ab0 (+0x100c),
  0xae73f70 (+0xff0), 0xae76bb0 (+0xff8), the hit effects 0xae768b0 (+0x1014). `Init`. vf5 0x991150 is the destructor.
- **The enter vf12 0x990180(mover, the camera left, the request)** as the listing has it (round one's reading from Hex-Rays missed the first test and
  the +0xff0 call; it has no stack flag):
  1. `blending` = 0x29838f0 of the mover's camera component above 0: the camera's weight in the camera system (0x2985020 on 0x9efee10). **A camera that
     still has a weight is entered without a snap**: steps 5 on are skipped.
  2. The hero's components by class into handles: 0xc2208d0 -> +0xcd4, 0xb222370 -> +0xffc, 0xb1f2fe0 -> +0x1000, 0xb1eff90 -> +0x1004, 0xc22b320 -> +0xfec;
     all zero without a node or a hero.
  3. +0x57c = 1 (the distance's snap), +0x1080 = 1 (the source filler runs); the blender's enter 0x9cac70 (its word +0x90 cleared and, unless blending,
     one update of dt 0 with its byte +0x7f set); the distance step 0x996a50 with dt 0; the zoom entry pick 0x996910; +0x578 = 0, +0x548 = 0.
  4. The components' enters (none of the four is tested for null): 0x9c2dc0 on +0xff4 (unless blending, the byte +0xc9ac of its +0x58 object cleared),
     0x9a7530 on +0xff0 (a `ret`), 0x9d7160 on +0xff8 (unless blending: +0x70 = 1, +0x78 = -1, +0x80 = FLT_MAX), 0x9d8e70 on the pre-rotate (its mode
     +0x54 to 0 when its clock +0x60 is more than 0.1 s old; +0x6c cleared).
  5. With a node: the collision source 0x996b40 (its third argument, 1 here, is not read) and the pivot 0x997ea0 with dt 0 and snap.
  6. The view taken over: the matrix of the camera left's actor unless the request's flags (+0x70) have bit 4; else the node's (vf11) with bit 1;
     else the mover's own actor's. Yaw = atan2(forward.x, forward.z), pitch = 0x4c15d0 of it. **The pitch is clamped to the blended PitchLimits (blender
     +0x2b8: +0x2c .. +0x34, degrees) only while the hero's component 0xb1eff90's +0x128 (the time since the stick was used) is above
     PostStickInput.NoTurnUnlessHighPriorityResponse (CombatCameraConfig +0xf4)**: round one had the clamp unconditional.
  7. The camera actor is placed at target (+0xfb0) - direction x (the boom offset +0x1058 + the distance +0x564), looking along the direction with the
     view's up row (0x311dad0, 0x2cf66b0); that place to +0xfe0; the hit effects' reset 0x9d3210; the collision scale 1 and its two bytes 0; the frame
     matrix = the actor's matrix; the frame points 0x997470(mover, hero, 0).
  8. The jump into FollowCameraMover's vf12 0x999960 (ported long ago: FollowCameraMover_Activate), whose calls are the combat mover's own virtuals:
     the pivot vf27 0x991130 (= +0xfd4, the collision source), the reset vf30 0x990ef0 (FollowCameraMover's 0x999f60, then 0x9a7c60 on the component
     +0xff0: not read), the snap = vf22 0x991060 (LookCameraMover's rotation 0x33433e0, the frame matrix = the actor's matrix, the hit effects' turn
     0x9d3e00) and the solve vf23 with snap: **this is the "snapped solve" the takes show on an enter's frame**.
- **vf10 0x9906a0 is not a reset: it is the mover's frame start, every frame** (`FrameStart`): +0x1080 = "this camera is the active one" (0x3361940), the
  vector +0x106c turned by the node's rotation, **the blended BoomMod's OffsetDist and framing offset (blender +0x1c8: +0x28, +0x44) to +0x1058 / +0x105c and
  the second context's (+0x4e8) to +0x1060 / +0x1064**, LookCameraMover's vf10 0x3344100, and while +0x1080 the updates of the components +0xff8
  (0x9d7190), +0xff0 (0x9a7540) and +0xff4 (0x9c2850), each when it is there. (ccm_reset fires in no take because the hook's name was looked for at a
  camera change; the function was never missing.)

| function | oracle cases | code mutants (mismatches of 5,000,000 checks) | replay |
|---|---|---|---|
| 0x991a30 | 62,500 of 1,000,000 (the mover from +0x3d8 on a random image; 0x991e00 and 0x992140 as the exe's code) | ctor-ids-zero, ctor-target-whole, ctor-source-whole, ctor-list-47, ctor-handles-short, ctor-f84-zero: 62500 each (every case) | the built mover against the image before the first enter of nine takes (below) |
| 0x98f8c0 | 62,500 (a constructed mover whose other words are random; the assets absent; 0x9998f0 / 0x3346f60 logged) | init-distance-4, init-gain-pos, init-clock-zero, init-snap-off, init-framing-off, init-stick-float, init-wanted-kept, init-handles-swap, init-scale-zero, init-pointcount-kept: 62500 each | the same |
| 0x990180 with 0x9cac70, 0x9c2dc0, 0x9a7530, 0x9d7160, 0x9d8e70 / 0x3676910, 0x9c9770 and the math as the exe's code | 750,000 (half with their numbers on the thresholds: the stick's time on the config's, the taken pitch on a limit, a view straight up or down, a zero view; 25,617 still blending; views 323,085 from / 161,564 node / 239,734 own; the clamp asked 118,488) | enter-handles-nohero 54806, enter-handle-order 621142, enter-nohero-keeps-attack 114563, enter-snap-byte 747014, enter-sources-byte 747062, enter-zoom-before-distance 1500000, enter-dir-kept 750000, enter-speed-kept 750000, enter-blending-ignored 102796, enter-pivot-first 1333114, enter-nodeless-steps 230976, enter-own-bit 345711, enter-node-bit 346571, enter-from-despite-own 345621, enter-node-without-node 25648, enter-yaw-swap 929031, enter-idle-edge 42207, enter-idle-nan 16028, enter-idle-nohero 23363, enter-clamp-always 633883, enter-clamp-never 128280, enter-max-nan 23556, enter-min-nan 26091, enter-limits-swap 158565, enter-deg 124197, enter-no-boom 701483, enter-sum-order 20, enter-plus 903869, enter-up-world 1069698, enter-set-always 288680, enter-wanted-kept 724301, enter-scale-kept 724301, enter-pastlimit-kept 721438, enter-frame-placed 72170, enter-points-before-frame 724383, enter-hit-after-scale 724383, enter-wanted-after-hit 724383, enter-bytes-after-blender 724369, enter-dir-before-zoom 750000, enter-flags-without-request 19300, framer-blending 25699, framer-max 724301, framer-word 724301, prerotate-edge 125098, prerotate-tenth 250590, prerotate-before-always 1421, prerotate-changed-bit 351793, prerotate-clock-kept 375142, prerotate-byte-kept 747052, blender-word-kept 750000, blender-flag-left 1448766; **0**: enter-max-edge (`lo >= pitch` for `>`: equal numbers give the same pitch but for a zero's sign) | the takes' ccm_enter images (below) |
| 0x9906a0 with 0x9c9730, 0x9c9c40, 0x31297d0 as the exe's code | 125,000 (active on 75,437) | frame-active-kept 99599, frame-turn-inverse 82152, frame-turn-nodeless 9960, frame-boom-swap 125000, frame-side-word 125000, frame-hold-word 125000, frame-updates-always 49956, frame-base-last 149828, frame-auto-first 133532 | none (ccm_reset is in the takes' spec; no take has a call: not looked into) |

**The oracle's stubs.** The steps that are ports with oracles of their own (the blender's update 0x9d2360, the distance step, the zoom entry pick,
the collision source, the pivot, the frame points, the hit effects' reset, FollowCameraMover's vf12 and vf0, LookCameraMover's init and vf10, the three
component updates) are stubs that log their call with a sum of the mover and the blender as they are at the call, and write the case's numbers into the
words the enter reads after them; the port's world does the same. So the order, the arguments and what is read after each are checked; the steps'
own code is not run here. Seven of the 76 mutants were at 0 on their first run: five the oracle could not see (the snap byte set before a stub that clears it, two writes moved
across a stubbed call, the stick scale's upper word on a constructed image, the pre-rotate's state value with no other flag bit): the sums, a
randomized init image and random upper flag bits were added for them and they are caught now; one equivalent form of the max (replaced by one that is
not); and enter-max-edge, which stays at 0.

**The replay (combat_enter_replay) does not run the enter from the image before to the image after**: no take has its inputs (the view taken over, the
blender, the components' words). It checks what the two images decide, on **36 enters of nine takes** (dev/camera-2 5, -3 5, -4 6, -5 5, -6 3, -7 2,
-8 2, -9 7, selection-1 1; dev/hitfx-6 has no image): (1) a mover built by `Construct` and `Init` against the image before the first enter, every
byte they write from +0x438 on, with the config pointers, the seven handles, the frame matrix and the place **read from the take's image
(searched)**: **2246 of 2246 bytes on dev/camera-7, -8, -9; 2235 of 2246 on the other six, where the last target +0xc94 and its clock +0xca0 are
already set** (the hero had a target before the camera was the combat one; their writer is not read); (2) after every enter +0x1080 is 1, +0x548 is 0,
the hero's handles are set, the seven init handles are kept, the up is (0, 1, 0) (+0x578 is 1 after a first enter: the snapped solve's distance step);
(3) the frame matrix is the rotation of the angles (FollowCameraMover_Rotation on the image's head) **within 2e-6 a number, bit for bit on 10 of 36**:
the exe reads it back from the actor's transform; (4) no byte changes outside the write set (+0x210 .. +0x3d8, +0x438 .. +0x53c, +0x540 .. +0x580,
+0xcd4, +0xfb0 .. +0x1008, +0x1018 .. +0x1058, +0x1078 .. +0x1081). **An enter replayed whole needs a take with the inputs**: 7f.

### 7e. The host object **[host; offline test; not seen in a game]** (round two)

gta/plugin/src/msm2host/combat_camera_host.h (`HostCombatCamera`, header only: a new .cpp would have to be added to every build that lists the host's
sources), called from ported.cpp's cameraFrame after the follow camera's frame, behind **msm2host::g_combatCamera (off; ctl `combat_camera 1`)**.
Output::combatCamera says what is shown (0 follow, 1 the blend in, 2 the combat camera). Each frame:
1. `ActivationWeigh` (0x105ba80) over the enemies, then `Select` (0x1065590): both ports, with the host's answers below.
2. A request for the combat camera: the mover is built once (`Construct`, `Init`), then `Enter` and FollowCameraMover_Activate with the mover's own
   virtuals (7d step 8), then the camera system's blend node from the follow camera's view to the combat camera's node (type 1, flags 0x81, as
   HostCamera::push builds one), stepped by CameraBlend_Update (port/camera/blend.cpp). **The blend times are constants read in the listing of
   0x105eb60 / 0x105f0e0 (7b), not ported and not oracle-checked**: 2.0 s, 0.5 s while the blender holds a full timed entry; back 0.75 s (the
   selection's -1 through HostCamera::activateFrom, which has that time), 0 when the mover's +0x1079 is set.
3. While the combat camera is the hero's: `FillSources`, `FrameStart`, `BlenderUpdate` with the install's config, `ZoomFit` with the install's rules
   (`RuleWorld` on `ShapeFacts`), the turn, the rotation into the frame matrix, `PickZoomEntry`, `TrackTargets`, `PivotTrack`,
   `CollisionSourceStep`, `FramePoints`, `Solve`. The order is the host's (the engine's batch order is not read).
4. A request for the follow camera: HostCamera::activateFrom(the combat camera's top node, 0, the time): the follow camera's own activation from
   that view and the camera system's blend back, both hosted before this round.
The follow camera keeps running underneath every frame (in MSM2 an inactive camera's mover does not).

**STAND-INS (behind `CombatMoverInputs`, ported.cpp's `Inputs`)**, each for a function that is not a port:
- `MainTarget`: for the three components 0x9975b0 asks (the lock +0x1010, the framer +0xff8, the attack component +0x1000): the ped the hero's last
  started melee move aims at (HeroWAMUser's moveTargets[0]) while it is an enemy.
- `Place`: for the main target's place 0x9952d0: the ped's feet.
- `Turn`: for FollowCameraMover's 0x9999c0 / 0x999a50 on the combat mover (the stick with the combat camera's own stick config) and the camera actor's
  auto-rotation component 0xae76690 (not read): **the combat mover's yaw and pitch change by what the follow camera's mover turned this frame** (the
  stick and the follow camera's Follower). The combat camera does not turn by itself to frame an enemy.
- `Free`: for the camera collision 0x334ae60: one sphere sweep (0.2 m) of the host World along the boom; the scale drops at once and comes back at 2 a
  second.
**[ours] (the host's answers, in the code's comments too)**
- The manager's enemy list = World::enemies: **every living human ped within 50 m, in a fight or not** (GtaWorld: not IS_PED_DEAD_OR_DYING; a ped the
  hero's hit killed stays until its MSM2 reaction ends and GTA's death comes; a ped in a vehicle counts as a rider: weighed and listed as MSM2's
  RidableRider is not). **So with the switch on the combat camera comes on near any ped within 24 m, on a street too.** `WorldEnemy::fighting` (the set the
  hosted CombatTracker counts) is there to weigh the fighters only: one line in HostCombatCamera::frame; the lead's or the user's call (the user's rule of
  2026-10-06: "in combat should only begin once fight begins").
- The hero's speed and direction for the weigh: his flat velocity (vf27 of [cache+0xf0] is not identified).
- The selection: the hosted macro flags; the hosted move as the state classes (SwingJump, Fall, Zip -> HeroStateWebZip, WebStrike ->
  HeroStateWebLineFire, **the whole wall crawl as the enter and its exits**); no camera volume, no pre-rotate, no script's camera, no far component,
  the hero's byte +0x76f clear, the CombatCameraManager's mode 0, the hold-off never raised.
- The camera actor's component 0xc1fe940 (the pivot's base): the follow camera's own target blender's place, for both cameras (MSM2 copies the
  component over at a request).
- The blender: a zeroed image with the byte +0x7c set (**its constructor is not a port**); its hero flag 2 = the hosted hero is on the ground, the
  other three flags and the ceiling never; no joint heights, no dynamic framing scene, no puts from moves or from a Hero::CombatCameraManager (layer 4
  stays empty: no move's own camera context).
- The mover's FollowCameraMover part: zero but the pitch limits (CombatCameraConfig.ManualPitchMin / Max when the install has them, else -80 / 80:
  the class's own are not read); FollowCameraMover's init 0x9998f0 and LookCameraMover's vf10 are not run on it.
- The ground probe (the hero's component 0xc22b320): a ray of the host World 30 m straight down; no ceiling.
- A source: on screen = its chest inside the combat camera's frustum; seen = a clear ray from the hero's chest to its chest; never in the air, a
  giant, with a ranged bias. The rules' enemy-class facts: no, all nine (section 2c).
- The hit effects (lens kick, joint tracking, roll, shakes) ride on the shown camera in ported.cpp as on the follow camera; the combat camera actor's
  own hit effects component, auto-rotate, framer, pre-rotate and pivot blend components are not hosted.
- The camera's aspect: 16 / 9. The collision scale's limit (+0x2bc of 0xc200c50): never passed.

**The host test** tests/host/combat_camera_host.cpp (the whole traversal on ped_world.h's floor, two peds 7 and 9 m ahead from frame 20, dead at
10 s; the same pad script with the switch off and on): asked on frame 20; the blend in 119 frames; kept 239 frames after the peds' death; the blend back
44 frames; the largest step 0.0942 m and 0.326 deg, the follow camera's own in the same script (the limits); no one-frame step among its neighbours;
the stick turns it as the follow camera (-8.09 deg both); the hero and both peds inside the shown frustum on 461 of 461 frames of the combat camera. The
combat camera sits about 5 m behind the hero at 1.3 m with a vertical lens of 50.5 deg (the follow camera: 39.4), the install's Ground context and
default rule. **Host mutants**: 16, each a build of the traversal and the test. **Caught, 9**: blend-cut (the 2.0 s as 0: three checks: the blend's length, a step above the limit, a one-frame step), blend-half (1.0 s: the length), keep-none (the delay as 0: the 4 s), back-cut (the blend back as 0: three checks), no-solve (the frame's solve left out: a step above the limit at the blend back), wanted-never (six checks), no-pivot (a step above the limit), no-rotate and turn-none (the stick's turn). **Not seen by the test, 7**: blender-frozen (no update after the enter: the fight never changes its context), enter-not-snapped (the activation's snap left out: the next frame's solve places the camera inside the blend), blend-type0 (the blend's from pose not following the to node), fall-ignored (no fall in the script), sources-none, seen-never and fill-skipped (**the source list is not seen at all**: with two peds the default rule gives its least distance, 5 m, with or without them, and both stay on screen). A fight of five or more peds, a ped behind the camera and an air combo would see these; the script has none.

### 7f. Not done after round two, and the take that an enter's replay needs

Not ported: the two request functions 0x105eb60 / 0x105f0e0 (the times are read: 7b), 0x105ba80's replay on dev/selection-1 and the selection's searched
inputs read from it (round two's step 1: not started), Camera2::CombatCamera's update, the components at +0xff0 / +0xff4 / +0xff8 / +0x100c / +0x1010
(their enters' words are in 7d; their updates are not read), the blender's constructor, FollowCameraMover's init on the combat mover, the reset's
0x9a7c60, the put's callers. For an enter replayed whole (the image after from the image before) a take needs, on ccm_enter's frame: the request's
flags and the camera left's actor matrix (pre regs are there: rdx, r8; add `pre req r8 0x80` and the matrix behind `[[rdx+0x10]]`), the weight
0x29838f0 answers, the blender whole after its enter update (ccm_ctx has part), and the hero's component 0xb1eff90's +0x128.

