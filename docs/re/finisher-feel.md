# The knock-out's feel: what MSM2 does to time and to the camera around a finisher and a melee hit

MSM2 1.131.0.0. Recon of 2026-10-11 from the takes `dev/feedback-1` (video.mkv, 60 fps, fight.log), `dev/finisher-3`, `-4`, `-5`, the install's
configs and clips, and the exe (RVAs below). Each claim carries a tag: **[take]** read from a recording, **[video]** seen in feedback-1's video
(times are read off a 15 fps contact sheet, +-0.1 s), **[install]** read from a config or a clip of the install, **[disasm]** read from the
decompile / disassembly, **[guess]**. Nothing here was run in a game. The hook spec for the take that settles the open items is
`re/specs/enemyreact/finisher_feel.spec`. Parent docs: docs/re/finisher.md, docs/re/swing-camera.md.

## 1. What the take shows (dev/feedback-1, the finisher at frame 4751)

Frame numbers are the recording's; `t` is real seconds since the state enter (QPC of the frames; video time = (QPC - first frame) / 1e7 within 0.05 s).
The hero is in HeroStateMeleeSynced from 4751 to 5014 (4.4 s, the clip `aggro_finisher_26_spiderman`, graph class `Kill_v26`, 4.267 s) **[take]**.

| frame | t (s) | video (s) | time | camera |
|---|---|---|---|---|
| 4751 | 0 | 31.33 | 1.0 | follow camera (FollowCameraMover frame B 0x999a50 runs every frame) |
| 4751-4772 | 0-0.35 | 31.3-31.7 | 1.0 | the follow camera still updates but the picture changes: **a 0.35 s blend** to the anim camera [video: a slow dolly]. 0.35 = `CombatCameraAnimatedSettingsConfig.DefaultAnimated.BlendInTime` **[install]** |
| **4772** | 0.35 | 31.69 | 1.0 | **the follow camera's hook is no longer called** (4772-4969, 198 frames) **[take]**; the gap starts 21 frames after the state enter in feedback-1 and in finisher-3's X kill (11955 -> 11976) and 15 frames after it in finisher-4 (5686 -> 5701, a different driver's blend-in). First anim camera shot: low and wide behind crates **[video]** |
| ~4827 | ~1.27 | 32.6 | 1.0 | cut to a low shot behind the heavy's legs, Spidey flying over the top **[video]** |
| ~4863-4867 | ~1.9 | 33.2-33.3 | 1.0 | cut to a spark shot, then at 33.3-33.4 a close-up of Spidey crouched on the gun with bright flashes **[video]** |
| **4872** | 2.03 | 33.36 | **0.2** from here | the close-up shot and the slow motion start together |
| 4890 | 2.32 | 33.66 | 0.2 | the clip's SyncedAnimImpactEvent (clip 2.324 s: ImpactLevel kImpact_Heavy, ImpactLocation kImpact_Head, ImpactTool kKick, HitPauseDuration -1 = default) **[install]** |
| **4902** | 2.52 | 33.86 | back to 1.0 | flashes and sparks carry on until ~34.1 |
| 4911 | 2.67 | 34.0 | 1.0 | the hero clip's `CameraStartBlendOutEvent` (clip 2.674 s, the only camera event of the clip) **[install]** |
| ~4932 | ~3.1 | 34.35 | 1.0 | the last cut: a wide yard shot with a crate in front, Spidey flipping up out of frame **[video]** |
| **4969** | 3.64 | 34.98 | 1.0 | **the follow camera's hook runs again**: 58 frames = 0.97 s after the event = `DefaultAnimated.BlendToGameplayTime` 1.0 **[install, take]** |
| 5014 | 4.40 | 35.7 | 1.0 | MeleeSynced ends (AlertedIdle) |

Time, frame by frame **[take]**: the recorded sim dt (global f64 0xc10e6e8) over the mean of the last six real frame intervals (MSM2's frame clock
0x315af50 averages six: port FrameClock) is 1.00 +- 0.03 outside the slow motion. In feedback-1: 4871 1.0, **4872 0.505, 4873 0.236**, 4874-4901 0.20
(0.18-0.20), **4902 0.63, 4903 1.03**. That is MoveTowards(scale, target, 30 / s, real dt): 0.5 per 60 fps frame, the system's default channel rate
(0x2db0190: a request without a time keeps 30.0 [disasm]), with the target 0.2 for exactly 0.5 s of real time. dev/finisher-4's finisher (a 2-bar
one, the move not identified, MeleeSynced 5686-6030) slows **twice** with a different shape: the scale falls 1.0 -> 0.2 over **19-20 frames** (0.89 0.84
0.79 0.75 0.68 0.69 0.63 0.62 0.57 0.54 ... 0.20), holds 22 (30) frames and rises over **7** frames (0.29 0.55 0.68 0.79 0.88 0.94 1.0); the windows start
109 and 216 frames after the state enter (5795, 5902). dev/finisher-5 (the 1.8 s clip 0x60e0258e) and dev/finisher-3's ordinary X kill (MeleeSynced
11955, +2.0 focus at 12092) have **no slow motion**, and finisher-3's kill has the same camera gap (11976-12141, +21 to +186 frames) **[take]**: the anim
camera belongs to the move (kill moves with camera clips), the slow motion to something narrower.

Ordinary melee hits (feedback-1 frames 3525-3660, a four-hit X combo and a kick) **[take]**: the global dt is 1.00 throughout (no hit pause on the
world's clock, no slow motion); the follow camera's orientation does not move at all (yaw -36.70, pitch -10.31, roll 0.00 +- 0.01 deg through every
hit; its position follows the hero by up to 0.1 m per frame). MSM2's per-hit camera work is therefore in the lens (FOV, section 4) and in actor-level
hit pause, neither of which the takes record.

## 2. How MSM2 does the anim camera (the finisher's shots)

**[disasm]** unless tagged.

- The melee manager's move start (0x10b87a0, ported: port/melee/manager.cpp:155) calls `CombatCameraStart(move, force)` = **0x103a570**
  (`CombatCameraManager`, HeroPointerCache +0x110, ClassInfo 0xb21eef0) with `force = (target free && !perch strike) || move def +0x381`. It looks the
  move up (0xfbe2c0), and when forced calls **0x103bb90**(mgr, target actor, hero handle, key = move def's +0x394 or the
  variety's +0x14, [variety +0x24], 0, 0, bit = move selector bit 20 or 7) = the request of the anim camera. It then tells the cameras `cm+0x1a8` and
  `cm+0x1ac` (HeroCameraManager main cameras) that carry a `CombatCameraHitEffects` (ClassInfo 0xae768b0) about the move (0x9d3570).
- **0x103bb90** creates the camera actor with **0x1061f20** (HeroCameraManager: an actor with a `Camera2::MeleeRelAnimCamera` component, ClassInfo
  0xae72580, vtable 0x537f088, and its `MeleeRelAnimCameraMover` ae73880 (vtable 0x53805a8)), adds the actors the camera ignores, looks the camera's
  **definition** up with 0x993e70(mover list, key, default key 0x124ca461, target) and starts it with **0x99ef80**(mover, key, hero, orientation, target
  handle, target, aim, definition, flag, flag). On success it stores handles, starts the move's camera shake (+0x70 component, from the definition)
  and registers two callbacks (0x1039f80, 0x103a030); then 0x105b600(cm, hero, definition +0x18, 1, 2, 1, 0, 1) and **0x105e980(cm, 0.1, 0.1, 1.0)**
  (the follow camera's blend parameters). On failure it falls back to the follow camera.
- The camera's shots are **animation clips**, not code: for aggro_finisher_26 there are four `.animclip` camera clips in the install,
  `characters/hero/hero_spiderman/animations/aggro_finisher_26_camera`, `_camera1`, `_camera2`, `_camera3`, each 129 frames at 30 fps (4.267 s, the
  move's length), no joints, only the **root motion track** (rotation xyzw + translation per frame, no FOV channel, scalar flag clear) [install]. Their
  tracks start at the identity and are **relative** (translations of 0-6 m, rotations to 100 deg): `RelativeAnimCameraMover` /
  `MeleeRelAnimCameraMover` (RelativeAnimCameraPrius: HorizontalFOV, NearClip, FarClip, HorizontalLength, RelativeActor, **CameraAnimList**,
  DoCollision) places them relative to the hero or the target. Inside one clip the track is continuous (largest step 0.27 m / 8 deg per frame,
  no jump); the clips carry **no events**. Four clips of the full length and four shots in the video: the working reading is that each clip is one
  shot sampled for its part of the move and the cuts are switches between the clips **[guess, 60 %]**; where the cut times live is not found
  (not in the clips, not in the hero clip's events, not in CombatCameraAnimatedSettingsConfig).
- Per-camera settings: `configs/camera/camera_combat_animatedsettings.config` (CombatCameraAnimatedSettingsConfig) lists `AnimatedCameras` by
  `CameraDriver` name (Kill_Heavy_v1 BlendToGameplayTime 1.5, Stealth_Kill_Heavy_v1 BlendInTime 1 / BlendToGameplayTime 0.75, React_Slam ...) and
  `DefaultAnimated {BlendInTime 0.35, BlendToGameplayTime 1, CameraDriver ""}`; the finisher's driver is not in the list, so the defaults apply
  (which are the 0.35 s and ~1 s of the take). `ProceduralSettings` (AnimCamProceduralSettings: mirroring to the hero's left side, procedural pitch,
  boom scale, offscreen-target FOV) are per entry. `camera_combat_custommoves.config` (CustomCamBoomMods, CustomCamFOV) is per move.
- The follow camera's hook (0x999a50) is not called while the anim camera is the active one and for the blend-in's last frames; it returns after
  the blend back: 0.35 s in, `BlendToGameplayTime` out from the `CameraStartBlendOutEvent` **[take + install]**.
- Other pieces of the same family (not read): `Camera2::SyncedAnimAttachCamera` / `...Mover` (created in 0x11ecc60, 0x13ad400: the attach states),
  `CombatCameraKillingBlowCameraTarget` (ae769a0; 0x1039d40 picks it when the target has no other enemy tracked: 8 slots tested with 0x928750),
  `MeleeRelAnimCamWallAvoider` (0x9d9980), `MeleeRelAnimCamAnchorOverride` / `SettingsOverride` (components), the anim events `ActivateCameraEvent`,
  `AnimCameraSetProceduralSettingsEvent`, `MeleeAnimCameraStopEvent` (35 clips of the finisher / kill set), `CameraStartBlendOutEvent` (28),
  `CameraStopTrackingVictimEvent`.

## 3. How MSM2 does time

**[disasm]** unless tagged.

- The global time scale lives in `TimeScaleSystem` (global object 0x9f97420, vtable 0x82b78b8, ClassInfo 0xc10ea18, per-frame resolve **0x2dafaf0**):
  28 channels (index < 0x1c). Per channel: scale `+0x18 + 4 c`, the channel's rate/time `+0xf8 + 4 c` (default 30.0), a request record of 0x24 bytes at
  `+0x560 + 0x24 c` (scale at +4 = 1e30 when none, handle +0, a 24-byte name from +0xc), enabled flag `+0x950 + c`. The global scale is `+0x10`
  (= 0x9f97430, which the camera, the combo decay, the ground states and 50 more read) and the double `0xc10e6a0`. `0x2db0130` (request) keeps the
  smallest scale asked in a frame per channel; `0x2dafaf0` turns the requests into channel scales (`0x2db0190` set), takes the channel with the
  smallest scale (higher +0x248 priority wins ties), and moves the global scale with **MoveTowards(scale, target, rate of that channel, real dt
  0xc10e700)** (0x3113c10, port math MoveTowards); it posts the start / stop events 0x746f85e0 / 0xbd895b40 / 0xcf03229 / 0x1b1bc0ab. `0x2db0240`
  enables or disables a channel (a disabled channel ignores requests), `0x2daf240` clears one (removes its TimeScale components), `0x2daf320` asks
  whether it is enabled, `0x2daf1b0` starts a `TimeScaleBase` / `TimeScaleRamped` component (the prius' Channel at +0x28) on the system's actor.
- `TimeScaleBase` (component 0x78 bytes, ClassInfo 0xc10e740) and `TimeScaleRamped` (0x90, 0xc10e840): the prius' TimeScale, Duration, DurationUnits
  (kRealWorldTime / kGameTime / kAnimTime: 0x2dae6a0 gives dt / the global scale, dt / the actor's anim scale ...), BlendInDuration / Exponent,
  BlendOutDuration / Exponent. `TimeScaleRamped::vf10` **0x2dade10** runs state 0 (blend in: `1 + (scale - 1) * powf(t / blend, exponent)`, t clamped to
  0..1), 1 (hold until Duration), 2 (blend out with the exponent, posts `TimeScaleChannelBlendOutEvent`), 3 (finish: removes itself), and asks the
  system with 0x2db0130(channel, value). The host's dodge envelope (threat_host.cpp) is a stand-in for exactly this.
- The melee manager touches channels **0 and 0x15** at every move start (clear, and reset channel 0 when the move has no target) and move end
  (re-enable and clear) (port/melee/manager.cpp:188-193, 306-309); the web strike (0x108a940) the dodge's channel 10; the aim mode channel 9...
- **Slow motion of kill cameras**: `CombatCameraKillingBlowHelper` (ClassInfo 0xae76ab0, vtable 0x5383e30; start 0x9d5900(hero, target, settings),
  end 0x9d60a0 which clears **channel 0x11**, update **0x9d6550**, time scale **0x9d66e0**): 0x9d66e0 requests channel 0x11 with
  `(settings +0x90 - 1) * w + 1` where w (+0xc0) is a blend weight evaluated by 0x9d5640 from the anim time of the move around an offset (+0xcc): a
  quintic smoothstep (6t^5 - 15t^4 + 10t^3) over `In` and `Out` windows (`Start`, `End` seconds) followed by an exponential decay (ExpDecay 0x3113120,
  rate -5). Its settings are `configs/camera/camera_standard_combat.config` -> `LastEnemyKillCameras` (CombatCameraConfig +0x390): per melee attack
  `ProceduralTimeScale {Blend {In {Start 0, End 0.1}, Out {Start 0.2, End 0.7}}, TimeScale 0.2}`, `TimeScale {Gain -10, In {Start 0.3, End 0.2}, Out
  {Start -0.15, End 0.05}, Target 0.1}`, ProceduralFOV (65), ProceduralDOF, ProceduralPositioning (boom 3.5), FOV Target 40 ... **[install]**. The
  value 0.2 and the 0.3 / 0.2 are the take's plateau and the 0.30 s lead / 0.20 s tail around the impact **[take]**; but neither a smoothstep nor
  ExpDecay (0.2 s time constant) produces the take's **two-frame** ramps, and the take's windows are fixed times, so this helper is the *kill camera's*
  scale (the last enemy), not proven to be what the finisher used. **[guess, 50 %]**
- `HeroTimeScaleManager` (Hero::, ClassInfo 0xb223b40, update 0x1100c90, 5 records of 0x28 bytes from +0x70) gives the hero his own scale on top of the
  world's (`ActorTimeScaleMatch*`, `HeroTimeScaleAction`: HeroTimeScale / WorldTimeScale); that the hero runs at **real speed** during the finisher's
  slow motion is what the take supports: the window opens at clip 2.03 s and closes at 2.52 s on the real clock around the clip's impact at 2.324 s
  (if the hero were slowed to 0.2 the window would end 0.19 s before the impact) **[take, 70 %]**.
- Who asked for the 0.2 in feedback-1 is **not found**: no `TimeScaleStartEvent` / `AnimCameraTimeScaleStartEvent` / `AnimHitPauseEvent` in the
  finisher / kill clips (a scan of the 898 clips named *finisher* or *kill* under hero_spiderman/animations: only `aggro_kill_down_flipslam_spiderman` (clip 1.333 s)
  and the *camera clip* `kill_v23_spiderman_cam1` (1.560 s) carry a `TimeScaleStartEvent` (a TimeScaleBasePrius payload, hash 0x2c29528c: so a clip can
  start a time scale, from its camera clip too), two `kill_symbiote_*_miles` clips a `HitPauseUpdateEvent`, two stealth takedowns a
  `HeroMeleeVibrationEvent` (ImpactLevel kImpact_Heavy: a clip-driven rumble); kill_v26 and its camera clips have none of them), none of the callers of 0x2db0190 / 0x2daf1b0 listed under it is a melee state
  (BotStateLightningRush, SimpleDodge, the aim manager, web strike, swing corner, threat manager, GUI ...). The candidates left: the combat camera
  manager's callbacks 0x1039f80 / 0x103a030 (registered by 0x103bb90), the hit effect 0x3409b40 of the damage request, a conduit event of the clip
  (ConduitAnimEvent 0xd0d37c85 at 0.894 s kind 3, one more in the move) or an event handler. The hook spec's `ts_req` / `ts_set` / `ts_enable` /
  `ts_clear` / `ts_start` record every caller's return address and arguments.

## 4. What MSM2 does to the camera at an ordinary hit

- `CombatCameraHitEffects` (component 0xae768b0, on the combat camera): `configs/camera/camera_combat_camera_hit_effects.config` and
  `camera_follow_camera_hit_effects.config` (CameraHitEffectsConfig) **[install]**: per **ImpactLevel** (the impact event's payload: Light / Medium /
  Heavy / Extreme) a FOV change (Light -5, Medium -10, Heavy +10 (the table by name has kImpact_Heavy -10), Extreme -15 degrees; the named table:
  kImpact_Light -4, Medium -7.5, Heavy -10, Extreme -12.5, kPopUp +5, kComboEnder +5, BlockBreaker +5, YankTowardsAutoAttack +10, RageCombo ...),
  blended with `FOVDefaultBlendTimes {BlendInDuration 0.0667, RelativeStartTime 0.0333, RelativeEndTime 0.5}`, `HitEffects.FOV {BlendInDuration 0.1,
  BlendOutDuration 0.7, BlendOutStartTime 0.6, PreImpactFOVStartTime 0.1, PostImpactFOVEndTime 0.2, MultipleEnemiesStrengthMult 1}`; **joint
  tracking** (the camera follows the hit joint: Yaw / Pitch / Roll scales per level 0.7-1.8, MaxRoll 1.5-3 deg, ResetSpeed 2.8,
  MaxDegreesPerFrame 1000, ResetRollGain -5) and **RollOnImpact** (Extreme 1.5 deg, BlendIn 0.1, BlendOut 1.0). The camera's roll and orientation
  stayed fixed in the take's ordinary hits (section 1), so the visible part is the **lens**, which no take records (the nav hooks dump the matrix only).
- The impact payload (`SyncedAnimImpactDataHero`, SyncedAnimImpactEvent +0x140 ImpactData, port/melee/anim_impact.h's 0xf8-byte image): ImpactJoint,
  ImpactTool, ImpactLocation, **ImpactLevel**, AudioAttackType, HitPauseDuration (+0x38, -1 = the manager's default +0x1174), NoSound, DamageDuration,
  OverrideVibration / VibrationLevel (the **rumble**), **CameraShakeOverride** (a CameraShakingConfig; docs/re/camera-shake.md) [reflect.tsv]. The host
  today keeps ImpactJoint, HitPauseDuration, DamageDuration, NoSound and the weight (wam.cpp loadData) and **ignores ImpactLevel, vibration and the
  camera shake**.
- dev/feedback-1 kill_v26's single impact: `ImpactLevel kImpact_Heavy`, `ImpactLocation kImpact_Head`, `ImpactTool kKick`, hit pause -1 **[install]**.

## 5. What was on the host after round four (replaced in round five by the ported time scale pieces, section 8)

One piece, the world's slow motion, as a stand-in (nothing here is an exe oracle's):

- `FinisherFeel`: for every impact of a finisher move (selector bit 0) the target is 0.2 while the clip's time is in [impact - 0.3, impact + 0.2); the
  scale follows it with MoveTowards at 30 / s of real time (port math, 0x3113c10). The three numbers are read at run time from
  `camera_standard_combat.config` (`LoadKillCameraTimeScale`): `ProceduralTimeScale.TimeScale` and `TimeScale.In.Start` / `.End`; that the last two are the
  window is a coincidence of values the take supports.
- `HostWam::impactClock` hands it the impact component's clip time and impact times; `HostThreats::setExternalTimeScale` merges it with the dodge's
  envelope (the smaller wins) into the output the plugin applies with SET_TIME_SCALE; `Ported::step` divides its dt by the scale so the hero and the
  synced victim run at real speed while GTA's world slows.
- The replay (`finisher_feel_host <recordings> data/anim/graph/peter.tsag $HOME/Games/MSM2`): the model starts within the take's frame (4872) and
  its plateau is 30 frames against the take's 29; every frame's scale is within 0.115 of the take's (the take's own noise is +-0.03; a transition
  frame is one frame late or early). dev/finisher-4's finisher (slower ramps, two windows) and dev/finisher-5 (no slow motion) are **not** modelled.
- No camera: the host's finisher keeps the follow camera. The anim camera (section 2) needs the camera graph's clips sampled relative to an
  anchor, the shot switching, the blend in / out and the lens; none of it is ported.

## 6. Open, and which dump settles each (re/specs/enemyreact/finisher_feel.spec)

| open | dump |
|---|---|
| who requests the 0.2 and with what (channel, scale, rate, the prius) | `ts_req` / `ts_set` / `ts_enable` / `ts_clear` / `ts_start`: arguments and return addresses of every call; `ts_update`: the system image before / after the resolve |
| the ramps of dev/finisher-4's finisher (19 frames in, 7 out) | `ts_ramped` (component image before / after), `ts_update` |
| which camera clips play for which move and when they cut | `cc_start`, `cc_req`, `cc_pick` (the definition 0x993e70 returns), `cc_mover`, `cc_mrel` (the mover's clip time, clip choice, anchor) |
| the last-enemy kill camera's blends and whether the finisher uses it | `cc_kb_update`, `cc_kb_scale`, `cc_kb_blend`, `cc_on` |
| the camera's lens and final pose in every frame | `cam_cm` (HeroCameraManager::Update, the manager with the matrix at +0x1c0), `cam_lens` (0x29851a0's FOV) |
| hit pause | not dumped: add the hit effect 0x3409b40 and the damage request's HitPauseDuration use (0x342a450) once `ts_*` shows the channel |

## 7. Round five: what dev/finisher-feel-1 settles (recon of 2026-10-11, A)

Take `data/recordings/dev/finisher-feel-1` (hooks of finisher_feel.spec + health, focus, state; video.mkv 59.94 fps). Frame numbers are the recording's; video second of a
frame = the fight.log step's video + (frame - step frame) / 60. Hero states (HeroStateMeleeSynced) of the three finishers **[take]**:

| finisher | hero state | frames | camera driver key (cc_mover rdx / def +0x14) | anim camera | slow motion |
|---|---|---|---|---|---|
| 1 (1 bar, step 3889 = 17.51 s) | 3930-4160 (3.8 s) | `0xc6c10a58` = **Kill_v6** (CRC of the name) | started (cc_req ret 0x103a656 -> 0x993e70 -> 0x99ef80 returns 1; no new camera actor, the one made at 3746 is reused) | one TimeScaleRamped window, 3983-4002 |
| 2 (2 bars, 4634 = 30.08 s) | 4676-4873 (3.3 s) | `0x60e0258e` (the 1.8 s clip of dev/finisher-5; name not found) | **not started**: 0x99ef80 and 0x103bb90 return 0, the follow camera runs every frame (no gap) | none |
| 3 (2 bars, 6584 = 62.73 s) | 6617-6959 (5.7 s) | `0x9f92d28e` = **Kill_Heavy_v1** | started (rax 1) | two windows, 6723-6775 and 6830-6888 |

The step at 5791 produced no finisher (hero AlertedIdle at 5790; it was hit instead).

### 7.1 Who asks for the slow motion **[take, disasm]**

All 138 `ts_req` calls (0x2db0130) are for **channel 0x15 (21)**: 135 have the **return address 0x2dae058 = TimeScaleRamped::vf10 (0x2dade10)**, the last of each window (3) the
**0x2dada74 = TimeScaleBase::vf3 (0x2dada40), the component's release (scale 1.0, handle of the component, no name), run by the component's removal 0x29ba570** (state 3). Nothing else
calls the time scale system in the three finishers: ts_set / ts_enable / ts_clear are the per-frame resolve's and the melee manager's (channels 0 and 0x15 reset at
every move start and end, as port/melee/manager.cpp does), `ts_start` (0x2daf1b0) was **never called**. So each slow motion is one `TimeScaleRamped` component
(0x90 bytes, ClassInfo 0xc10e840) updated each frame, asking `0x2db0130(system 0x9f97420, 21, scale, handle, name, 0)` with
`scale = 1 + (TimeScale - 1) * powf(t / BlendInDuration, BlendInExponent)` (state 0), `TimeScale` (state 1, until Duration), `TimeScale + (1 - TimeScale) *
powf(t / BlendOutDuration, BlendOutExponent)` (state 2); state 3 removes the component. Component fields from the `ts_ramped` dumps (+0x50 TimeScale, +0x4c Duration,
+0x54 channel, +0x58 units = 1, +0x78 BlendIn, +0x7c BlendOut, +0x80 / +0x84 exponents, +0x88 state, +0x8c clock):

| window | frames | after state enter | TimeScale | Duration | BlendIn | BlendOut | exponents in / out | units |
|---|---|---|---|---|---|---|---|---|
| A (Kill_v6) | 3983-4003 (state 0: 3983-3988, 1: 3989-3998, 2: 3999-4003) | +53 = 0.88 s | 0.15 | 0.15 | 0.1 | 0.1 | 0.65 / 0.5 | 1 |
| B (Kill_Heavy_v1) | 6723-6776 (0: -6747, 1: 6748-6771, 2: 6772-6776) | +106 = 1.77 s | 0.2 | 0.4 | 0.4 | 0.1 | 0.65 / 0.5 | 1 |
| C (Kill_Heavy_v1) | 6830-6889 (0: -6853, 1: 6854-6883, 2: 6884-6889) | +213 = 3.55 s | 0.2 | 0.5 | 0.4 | 0.1 | 0.65 / 0.5 | 1 |

- Units 1: `0x2dae6a0` divides the sim dt by the global scale (real dt while the global scale > 0), so the clock `+0x8c` advances by the **real** frame time (0.0166 per
  frame throughout, also at scale 0.2) and the three numbers are real seconds. The state changes when the clock reaches Duration / BlendIn; the leftover time is
  carried into the next state (the first frame of state 1 shows t = 0.0009, of state 2 0.0159).
- Window A's ramp is the component's blend-in (scale 1 -> 0.15 in 6 frames: 0.734 0.582 0.458 0.341 0.238 0.15), 10 frames hold, 5 frames out (0.489 0.636 0.755 0.857
  0.946 1.0). B and C ramp in over 24 frames (0.899 0.843 0.794 ... 0.224 0.202 0.2), hold, ramp out over 6. **These are finisher-4's shapes** (19-20 frame ramp in,
  7 out, two windows 109 and 216 frames after the state enter): finisher-4's move was Kill_Heavy_v1 too.
- The system's resolve is then trivial: channel 21's request wins (the smallest scale, tie broken by priority), the global scale is MoveTowards(scale, target, rate of the
  channel (30.0), real dt) and the target is the request (ts_update image: channel 21 scale 0.2, rate 30.0, active channel 0x2b8 = 21). With the components'
  per-frame requests the global scale per frame is exactly the recorded one: `timescale_replay` (port/timescale) reproduces all 138 component frames (image, request, handle) and all
  4356 resolves of the take with the global scale equal to the bit.
- **feedback-1's two-frame ramps** (1.0 -> 0.5 -> 0.236 -> 0.2, 0.5 s hold, 0.63 -> 1.03 out) are what a TimeScaleRamped with BlendIn 0 gives under MoveTowards 30/s
  (0.5 per frame) **[guess, 70 %: that take has no ts_* dump]**; so the finisher's window is one TimeScaleRamped per move, parameters per move: A (0.15, 0.15, 0.1, 0.1),
  B / C (0.2, 0.4 or 0.5, 0.4, 0.1), feedback-1's kill_v26 (0.2, ~0.5, 0, 0).
- **Channel 0x15 is `kHeroMeleeKill`** (the TimeScale channel enum, hash 0xd4d128f9: 0 kHeroMelee, 1 kQuickSelect, 2 kBoss, 3 kIncomingAttack, 10 kDodge, 17 kCombatKillingBlow, 19 kAirAssist, 20 kHeroTimeScale, 21 kHeroMeleeKill, 22 kGeneric ...): the melee kill's own channel, which the melee manager resets at every move start and end (port/melee/manager.cpp). The install's configs (22 TimeScale prius objects: dodge, bot attacks, bosses, air assist, traversal strike) have **no** object with the take's numbers or the channel kHeroMeleeKill, so the numbers are not in a JSON config.
- **Who creates the component, and where its numbers come from, is still not found.** The creation is not by 0x2daf1b0 (never called). The exe's other creators
  (0x7c4650, 0x8057c0) go through 0x2daf1b0 too. Generic creation by `0x28a42c0(actor, ClassInfo, prius)` (the call the host stubs for the focus damage mod) is
  the remaining path; the `TimeScaleStartEvent` / `AnimCameraTimeScaleStartEvent` clip events carry a TimeScaleRampedPrius (hash 0x783bab7f: fields TimeScale
  0x5fe2ecba, Duration 0x7c5e3db0, BlendInDuration 0x461f415e, ...) but a scan of all 155,240 clips finds **no event with these numbers** and **none in a Peter finisher /
  kill clip** (only aggro_kill_down_flipslam and kill_v23_cam1, other numbers; the AnimCamera variants only in Miles' megavenom clips). Window times
  (+0.88, +1.77, +3.55 s after the state enter) are therefore not clip events I can show; the likely home is a per-move table or the hit effect of the damage
  request (0x3409b40). The new hook `ts_comp` (0x28a42c0, filter ClassInfo = rdx 0xc10e840 offline, return address and prius) in finisher_feel.spec settles it.

### 7.2 The camera chain **[take, disasm]**

- **Camera actor**: one per hero, created lazily by 0x1061f20 (cc_cam_create) from the **first request that is any hit reaction** (cc_req from 0x11c7d22, 0x11cb232,
  0x12c085d: the hero's hit react / recover / air react states: 3746, 4366, 7058 in this take, 3 creations for 12 requests), not by the finisher. 0x103bb90 then
  picks the camera definition with 0x993e70 (`cc_pick`) and starts the mover with 0x99ef80 (`cc_mover`). The finisher's request comes from the melee
  manager's move start (cc_start ret 0x10b8dfe -> cc_req ret 0x103a656).
- **Which clips**: the key is the **camera driver name** (CRC of Kill_v6 / Kill_Heavy_v1; the move def's +0x394). `0x993e70` returns the `CombatCameraAnimatedSettingsConfig` entry for
  the driver (`AnimatedCameras` by CameraDriver; no entry -> DefaultAnimated): for Kill_v6 the default **BlendInTime 0.35, BlendToGameplayTime 1.0** (def +0x18, +0x1c),
  for Kill_Heavy_v1 its own entry **0.25 / 1.5** (key stored at def +0x14); both equal the install's numbers. The clips themselves come from the mover's `CameraAnimList`
  through the anim graph (the camera actor requests the camera graph class via AnimGraph_Request in the mover's start 0x99b650 and the update 0x99b7a0 calls
  0x99ffa0 / 0x99f7c0 / 0x143347b60 / 0x9a02f0): the shots are not chosen by code I can show, and the take has **no per-frame dump of the camera actor**.
- **Timing [take]** (hero state enter = frame E): the follow camera's hook (0x999a50) is not called from E + 19 (Kill_v6, blend in 0.35 s = 21 frames) / E + 13 (Kill_Heavy_v1, 0.25 s
  = 15) to the end of the blend out: Kill_v6 **3949-4055 (gap), the follow camera returns at 4055 = E + 125 (2.08 s)**; Kill_Heavy_v1 **6630-6921, returns at E + 304
  (5.07 s)**. Return minus blend-out time = the `CameraStartBlendOutEvent` of the hero clip: 4055 - 60 = 3995 (E + 65 = 1.08 s) and 6921 - 90 = 6831 (E + 214 = 3.57 s: the
  frame of slow-motion window C, 6830; window A's blend-out state starts 3999 = about 4 frames later than 3995). `cc_mrel` (0x99b5e0 = the mover's stop, vf3) runs 60 frames
  (1.0 s) after the return (4115, 7012) and the combat camera manager's end (0x103b000) with the move end (4160, 6959).
- **The finisher without a camera**: key 0x60e0258e: 0x99ef80 returns 0 (0x99db60 fails: the move has no camera list), 0x103bb90 falls back, the follow camera runs
  throughout; no cut, no time scale (the dev/finisher-5 clip).
- **`cam_cm` is not the final camera while an anim camera runs**: the manager's matrix at +0x1c0 keeps the position of the last follow frame (-689.45, 1.213, -2363.94) and
  yaws about 11 deg per frame for 15 frames (3931-3946) then stops; position steps 0.2 m/frame only from 4032 (the blend back). So the recorded cam_cm cannot verify
  the shots; **the take has no data that reproduces the finisher camera's per-frame pose** (the follow camera dump nav_cam2 stops during the gap). B(2) needs
  the new hooks below.
- **Shots [video, +-0.25 s]** of Kill_v6 (contact sheet from video second 18.1 at 4 fps): two close shots at the hero's chest / the victim's belt (18.1-18.35), a low shot at
  the crouching hero beside the victim (18.6-18.85), the hero hanging on the wall from the top (19.1-19.6), a blue close-up blur (19.85), a hero-in-front-of-crate shot with
  splinters (20.1-20.85), then a locked wide shot of the crate wall until the follow camera returns (frame 4055 = 17.51 + (4055-3889)/60 = 20.28 s).
  Cuts are hard (no blend visible), several per move.

### 7.3 Hooks added for what is still missing (finisher_feel.spec)

`ts_comp` (0x28a42c0: the component factory, filtered offline by ClassInfo 0xc10e840: caller and prius = the numbers' origin) and `cc_mupd` (0x99b7a0, the mover's update,
every frame while an anim camera runs: the mover image before and after = clip time / shot state, and the **camera actor's transform [[rcx+0x10]] 0x40** = the final pose).

## 8. Round five on the host and in the port (what is exact, what is a stand-in)

- **Ported with an exe oracle** (port/timescale/timescale.cpp, tests/timescale/timescale_oracle.cpp, 1,000,000 cases / 7.1 M checks / 0 mismatches): TimeScaleSystem request 0x2db0130,
  set 0x2db0190, per-frame resolve 0x2dafaf0 (with the slowing bitmask 0x2dafa60 and MoveTowards 0x3113c10), TimeScaleRamped::vf10 0x2dade10 with the clock step 0x2dae6a0, and the
  release 0x2dada40. `timescale_replay` on dev/finisher-feel-1: 138 component calls, 4356 resolves, 0 mismatches.
- **Host** (gta/plugin/src/msm2host/finisher_feel.h): `FinisherFeel` runs a `TimeScaleSystem` image and `TimeScaleRamped` components through those functions; the stand-in (a window and a
  MoveTowards) is gone. What stays a stand-in: **who starts a component and with which numbers** (feedback-1's: every finisher impact, scale and window from
  `camera_standard_combat.config`, Duration lead + tail, blends 0), one channel, no system events. The test replays the take's three components through the same class
  (`FinisherFeel::start` with the recorded prius): 282 frames, 212 equal to the bit, all but two transition frames within 0.03 of the take's frame or a neighbour.
- **The finisher camera** was not done in round five (the take did not record the anim camera's pose); round six's take did: sections 9 and 10.

## 9. Round six: the anim camera's per-frame pose (dev/finisher-feel-2, recon of 2026-10-11, A)

Take `data/recordings/dev/finisher-feel-2` (finisher_feel.spec with `cc_mupd` and `ts_comp`; 60 fps video). Frame numbers are the recording's; the video second of a frame is
28.99 + (frame - 4433) / 60. **Only one finisher of the take has an anim camera** (frame 4463, the 1-bar Y+B finisher); the other attempts are plain hits (`cc_req` answered 0 by
0x99ef80: no camera list) and the 2-bar finisher at 8762 is the clip 0x60e0258e again (0x99ef80 returns 0, follow camera throughout). So everything below is **one move, one take**.

### 9.1 What the take shows **[take]**

- **The move**: camera driver key `0x7be98e31` = CRC of **Kill_v11** (no entry in `AnimatedCameras`, so `DefaultAnimated`: blend in 0.35 s, blend out 1.0 s). Hero clip
  `characters/hero/hero_spiderman/animations/combat/aggro_kill_popup_spinkick_spiderman` (3.5 s; events: CameraStartBlendOutEvent at 2.103 s, SyncedAnimImpactEvents at 0.333 and
  1.767 s; **no TimeScale event**). Camera clips of the same folder `aggro_kill_popup_spinkick_camera1` .. `camera4` (30 fps, 75 frames = 2.467 s, no joints, root track only
  (16-byte records), no events, no FOV channel). The naming rule: the hero clip with `_spiderman` replaced by `_camera[1-4]` (26's: `aggro_finisher_26_camera`, `_camera1..3`).
- **Timeline** (E = 4463 = the state enter = `cc_start` = `cc_req` = `cc_pick` = `cc_mover` (rax 1) = the first `cc_mupd`; 4463 has two `cc_mupd` calls, then one per frame to 4734):

| frame | E+ | what |
|---|---|---|
| 4463 | 0 | HeroStateMeleeSynced; mover started; first camera pose |
| 4475, 4590 | 12, 127 | the two TimeScaleRamped components are created (9.4) |
| 4484 | 21 | the follow camera's hook (0x999a50) stops: the blend in (0.35 s = 21 frames) is over, the anim camera is the shown one |
| 4614 | 151 | `CameraStartBlendOutEvent` (reading: the follow hook is back 60 frames = BlendToGameplayTime 1.0 s later) |
| 4674 | 211 | the follow camera's hook runs again |
| ~4689.5 | ~226 | the camera clip's end: scaled clip time = 2.467 s (9.2); the pose is held after it (no change 4691..4734, dpos 0) |
| 4735 | 272 | `cc_mrel` = the mover's stop (60 frames after the follow camera's return, as in round five) |
| 4754 | 291 | the melee move ends (cc_end, HeroStateAlertedIdle) |

- **Shots: one.** The video (contact sheet of 16 frames over 29.2 .. 34.4 s, looked at) is a continuous orbit from the front of the hero (close, behind a shield thug) around the crate,
  swinging past the victim in the middle and whipping round to face the vehicle at about 4643 .. 4655, then the follow camera pulls out. **No hard cut**: the largest per-frame step of the camera
  actor's transform is 0.74 m (frame 4649) / 6.9 deg (4646); the whip is the clip's own fast segment (camera4 turns 95 -> 153 deg in 6 clip frames). The "four shots with hard cuts" of
  feedback-1's kill_v26 are therefore **not** how Kill_v11 works: there the mover plays one of four clips here (the pick, below), so kill_v26's cuts need another explanation
  (several clips used in sequence by a variety flag) which this take cannot show.
- **Which clip**: the start 0x99db60 builds a candidate list from the move's camera clips (the mover +0x2c8 list; per candidate: facing against the target by the move def's angles
  `+0x20` / `+0x30`) and, when the def's `+0x2c` flag is set, keeps the best one else all of them, then picks **at random** (the global Xorshift128, 0x307ec20: the pick is `FUN_14099db60`'s return).
  Here it played **camera4**: the actor's rotation angle against its first frame follows camera4's at the scaled clip time (frame: camera4 / actor, degrees: 4533 46 / 51, 4593 86 / 92, 4643 126 / 129, 4653
  168 / 169, 4663 177 / 177, 4693 178 / 173); the other three clips end at 11, 84 and 121 deg.
- **The camera's clock is the scaled game time.** Σ(global time scale / 60) from E is 2.481 s at 4690 and the camera stops moving there (the clip is 2.467 s); during the two slow-motion
  windows (scale 0.05: 4505 .. 4520 and 4620 .. 4637) the camera creeps (0.003 m a frame against 0.03 outside). Clip time at frame f = Σ_{E..f} scale_f / 60 (scale = TimeScaleSystem +0x10).
- **Pose model** (what the 273 frames support; the recorded transform is the camera actor's matrix `[[mover+0x10]]` after the update): `pose(f) = (Ry C(tau) Ry^-1) * A`, row-vector
  convention, `C(tau)` the clip's root pose at clip time tau (rotation from the quaternion, translation) and `Ry` = diag(-1, 1, -1): the clip's translation enters mirrored in x and z
  with the rotation angle unchanged (the 180 deg about Y between the clip's frame and the camera's; the take also has ProceduralSettings mirroring, not told apart). `A`, the clip's start
  pose, is a world matrix: in the hero's anchor frame (mover +0x54, the hero's yaw and position, yaw 122.4 deg, (-691.68, 1.21, -2363.95) at E) it is **(0.72, 1.54, 3.16) with the
  camera looking back at the hero** (yaw 190 deg from the anchor's, pitch 14.8 deg down): the camera starts 3.2 m in front of the hero and 1.5 m up. Solving `A = M(tau)^-1 pose`
  per frame gives a constant to 0.1 m / 1 deg over 4576 .. 4636 ((-689.0, 2.78, -2367.1), yaw -39.5, pitch 14.9) and 0.8 m / 8 deg elsewhere, where the camera's own collision,
  wall-avoidance and the (+0xac) distance blend act; how A comes about is **not derived** (the start's FUN_14099e1e0 composes it from the synced anim manager's anchor of the pair).
- **The mover image** (0x600 bytes; reading from the decompile of 0x99b7a0 / 0x99ffa0 / 0x99f7c0 / 0x9a02f0 / 0x99b650 / 0x99bad0 / 0x99d0a0 and the 273 images): +0x10 the actor
  (its transform is the pose), +0x54 the **anchor matrix** (a 4x4: the hero's yaw-only basis and position; 0x99ffa0 re-takes it with 0x3349570 when the +0x2b8 flags allow, it
  follows the hero by 1.6 m over the move), +0xa4 the camera graph class (= the driver key 0x7be98e31), +0xac a 0..1 weight, +0x128 / +0x130 the camera def, +0x148 / +0x150 the
  hero / target handles, +0x168 .. +0x1a8 .. +0x1e8 .. +0x228 four 4x4 matrices (+0x1a8 = the actor transform before the last step vf14 0x99d0a0, which then clamps the rotation
  and writes it: the final pose differs from it by 0.8 .. 9 deg), +0x268 the camera's collided position (= the pose's translation), +0x274 / +0x280 look direction and its smoothed
  velocity (0x9a02f0), +0x28c its rate, +0x294 / +0x298 the lens (1.3090 rad = **75 deg** and 1.3963 = 80), +0x2a8 the camera's offset (0, 1.35, 0) .. (0, 2.1, 0) (0x99f7c0: the
  hero's head above the anchor, widened to 2.1 m in the middle of the move), +0x2b8 flags. `[[mover+0x10]]` order inside 0x99b7a0: 0x99ffa0 (anchor), 0x99f7c0 (offset, with a world
  ray 0xc00950 when flag 8), 0x143347b60 (vf13 0x99be40: the clip's pose, 26 KB; vf14 0x99d0a0: the final write), 0x9a02f0 (the look direction smoothing).
- **The lens** (`cam_lens`, the camera system's top node, degrees): 79.9 until 4471, rises to 85.8 at 4491 (the blend in toward the anim camera's 75 plus the hit effects' FOV kick),
  falls to **75.0 from 4564 to 4676**, 75.9 at 4692, 78.1 at 4708, 79.8 at 4724 and 80.0 at 4740 (the blend out toward the follow camera's 80 deg).
- **`cam_cm`** (+0x1c0) is the follow camera's last matrix (it sits at the hero, -691.68 1.21 -2363.95, yaw 131.4 deg from 4495): as in round five it says nothing about the anim camera.

### 9.2 `ts_comp` and who creates the slow motion **[take, disasm]**

- `ts_comp` (0x28a42c0) is called 13,763 times in the take; **only two for ClassInfo 0xc10e840 (TimeScaleRamped)**, at 4475 and 4590 (E+12, E+127), both with the return address
  **0x2daf406 inside `fn_2daf370`**. That function is an **event handler** (registered by 0x2daed10; `ts_start` 0x2daf1b0 is therefore a different, never used entry): it takes the event (rdx):
  `+0x138` flag, `+0x140` a **prius pointer carried by the event**, `+0x148` the prius' type descriptor (its hash picks the ClassInfo from the table 0xbae4948: TimeScaleRamped for a
  TimeScaleRampedPrius), `+0x2c` a handle stored in the new component's +0x48; it makes the component on the system's owner actor if the prius' channel (+0x28) is < 28 and enabled
  (+0x950 + c). So the creators are **events posted to the time scale system carrying a TimeScaleRampedPrius**: the clip events `TimeScaleStartEvent` family (round five) or code posting the same
  event; the hero clip of Kill_v11 and its four camera clips carry none, so the post is code (a conduit action, a hit effect or a sync-anim impact), **who posts it is still not found**.
- The two components of Kill_v11 (prius image: +0x28 channel 21, +0x40 TimeScale 0.05, +0x44 Duration 0.3, +0x48 units 1, +0x58 / +0x5c blend in / out 0.5 / 0.5, +0x60 / +0x64 exponents
  **0.5 / 0.15**): TimeScale **0.05**, Duration 0.3 s of real time, BlendIn 0.5, BlendOut 0.5, exponents 0.5 / 0.15; state 0 4475 .. 4503, hold 4504 .. 4521, blend out 4522 .. 4551 (30 frames), done 4552;
  the second the same from 4590 (4638 .. 4667 blend out). So **per-move numbers differ again** (Kill_v6 0.15 / 0.15 / 0.1 / 0.1, Kill_Heavy_v1 0.2 / 0.4 or 0.5 / 0.4 / 0.1,
  Kill_v11 0.05 / 0.3 / 0.5 / 0.5 with exponents 0.5 / 0.15) and the host's one window per impact stays a stand-in. Creation times 12 and 127 frames after the state enter (0.2 s and
  2.12 s of real time) do not match a hero-clip event time at hero speed 1; the hero's own clock in the windows is unknown (the CameraStartBlendOutEvent at clip 2.103 s is E+151 frames
  = 2.52 s real = 1.64 s of scaled time: a mixed clock).

### 9.3 What is derived and what is not (the pose, B)

- **Not ported**: the mover's update 0x99b7a0 and its callees. They are not a pose function: they read the camera actor's components (0x14bae3190 / 0x14ba9e3a0 / 0x14b21fd70 / 0x14c22b320 ...), the
  hero and target actors by handle, the synced anim manager's anchor of the pair (0x36a0340 inside 0x99e1e0), the camera graph's clip sample (the actor's transform is written by the
  anim controller before the mover's vf13 0x99be40, 26 KB, runs), a world ray (0x2c00950 in 0x99f7c0 / 0x99bc00) and the global Xorshift128. An exe oracle for any of them needs those engine
  services stubbed one by one, and the take dumps none of their outputs (the clip sample, the synced anchor, the ray). **No function of the chain has an oracle or a replay.**
- **The model** (anim_camera.h, section 9.1's pose model) reproduces the recorded camera actor transform of the 213 updates of the shown camera (4463 .. 4674) to a median of 0.42 m / 4.2 deg
  and 90% 1.37 m / 9.2 deg, worst 1.5 m (frame 4487) / 14.2 deg (4644); in the clip's middle (4560 .. 4639) median 0.08 m, 90% 0.19 m, worst 0.33 m, rotation median 3.8 deg (a constant bias
  of the model: vf14's final clamp). The large errors are 4476 .. 4548, where the take's camera is pulled toward the hero by the crates (the +0xac weight < 1: the camera ray of
  0x99f7c0, which the model does not run) and 4644 (the whip, where the real camera lags the clip by a frame).
- **Not derived**: the start pose `A` (0x99e1e0 + 0x99db60), the candidate filter and the random pick (Kill_v11 played camera4 of four), the cut times of multi-clip moves (kill_v26), the
  wall avoidance (0x9d9980 `MeleeRelAnimCamWallAvoider`), the distance weight (+0xac), the lens' source (+0x294 = 75 deg = the camera def's HorizontalFOV?), the follow camera's behaviour
  during the move (its hook is off from E+21), hit-effect FOV kicks (the lens rose to 85.8 deg).

## 10. Round six on the host (SUPERSEDED by section 12: the model, its Start constants and the hero-facing pick described here are deleted)

`gta/plugin/src/msm2host/anim_camera.h`, hooked in ported.cpp (`animCameraFrame`), wam.cpp (`CombatCameraStart`): MSM2's order is kept:
1. the melee manager's move start calls CombatCameraStart(move, force) (port/melee/manager.cpp): HostWam records the move's driver key (def +0x394, else variety +0x14);
2. at the end of that frame's camera update the host looks the key up in `finisher_cameras.tsv` (built from the install by `gta/plugin/tools/finisher_camera_tuning.py`: 38 kill moves
   with camera clips) and, when the move forces the camera, picks one of its clips (its own generator), reads it from the install and decodes its root track;
3. each frame the anim camera advances its clip on the world's scaled time, sits at `(Ry C Ry) * Start * anchor` (anchor = the hero's yaw-only matrix), and the shown camera is the ported
   node blend (CameraBlend_Update) from the follow camera's view to it over BlendInTime, then the anim camera, then back to the follow camera over BlendToGameplayTime from the hero
   clip's CameraStartBlendOutEvent (or the clip's end, or the move's end), the lens following the same blend (75 deg for the anim camera); blend times from the install's
   camera_combat_animatedsettings.config by driver (DefaultAnimated when no entry).
Stand-ins (also in the header): the pose model, `Start`, the clip pick, one shot for every move, the follow camera updating during the move, no collision / wall avoidance, no lens kick
or camera shake, 75 deg lens. The offline test `tests/host/finisher_camera_host.cpp` replays the take's 273 mover updates through the class: the numbers above, the blend in ending at
frame 4482 (the take's follow hook stops at 4484) and the blend out ending at 4674 (the hook's return), and the largest per-frame step of the shown camera 0.06 m at the start and 0.01 m at
the end (no jump at either end), 0.14 m in the middle.
**Not checked in a game**: the pose on a GTA ped's finisher (the start pose and the anchor are the take's), the camera shown through GTA's camera (viewFov_ and cam_ take the blended
values), what a move without a camera clip does (the follow camera stays: Kill_v23, Kill_Heavy_v2 ... have none; MSM2 answers 0x99ef80 = 0 for them too).

## 11. Round six, continued: the live session fin-cam-20261011-133427 (Kill_v11 on a GTA ped) and its causes (the pick's reference direction was wrong: section 12)

Diagnosis (combat.csv / combat_world.csv, hero (195.0, -933.0) heading 150, target ped (194.1, -934.5) 1.8 m ahead; the take's targets stand 0.6 .. 1.3 m ahead of the hero too):
- **Wrong clip.** The host picked a clip with its own generator: its end state was `camera1` (rotation 11 deg, 0.9 m of travel). The shown camera then sat at (194.1, -935.9) for 2 s: 2.96 m ahead of the hero
  and 0.7 m to his left, i.e. at `Start` (0.7 right, 3.2 ahead), **behind the target ped (1.4 .. 2 m from it)** looking back, the target's back filling the frame. MSM2 does not pick at random: with the
  camera def's `+0x2c` byte set (the take's cc_pick def: +0x20 = 180 deg, +0x24 / +0x28 = 90, +0x2c = 1) 0x99db60 keeps the **one best** candidate, the one whose end facing has the largest dot with the
  reference direction. From the take's clips and anchor: end facing dots with the hero's facing camera1 -0.99, camera2 0.04, camera3 0.31, **camera4 0.99** (camera4 is what MSM2 played, and it
  ends behind the hero looking where he looks: the blend out to the follow camera needs no swing). `HostAnimCamera::pickBest` now does this (the reference direction read as the hero's facing: a guess the
  take supports).
- **Jumps of 2.0 m / 45.8 deg.** The blend in ran about 3.5 times too fast: frames 9857 .. 9862 move the camera 6.6 m (the 21-frame blend's own peak is 0.58 m a frame; the session's steps were
  0.50, 1.93, 2.02, 1.42, 0.75 m). The hero's `dt` in `Ported::step` is the plugin's scaled frame time divided by the knock-out's scale; GTA's own scale lags the model's (host_dt 0.0153, 0.0131, 0.0108 ...
  while the model's scale was already 0.2: dt/scale up to 3.5 times the real 16.7 ms, qpc_us steps 16.4 .. 17.0 ms), so a blend run on it finishes early. The camera system's blends now run on the wall clock
  (std::chrono::steady_clock, clamped to 4 ms .. 100 ms) and the clip clock on `rawStepDt_` (step's dt before the division).
- The blend in from a follow camera **behind** the hero to the anim start (3.2 m ahead, looking back) is a half turn; MSM2's follow camera at 4462 was 33 deg from it. With the 21-frame blend and
  a follow camera 4.6 m behind the hero the shown camera steps at most 0.62 m / 12.3 deg a frame (the take's own camera actor: 0.74 m / 6.9 deg).
- Checked and not the cause: the host's hero yaw (it faces the target, as the take's hero faces his: anchor yaw 122 deg, targets at local z +0.6 .. 1.3); the mirror (the model reproduces the take's 213 frames with
  it, mutants without it fail); the anchor (the hero's yaw-only matrix: `A_local` is constant to 0.01 m over 4560 .. 4640 with the per-frame anchor, 0.6 m worse with a start-frame anchor).
  What is **not** checked: whether MSM2's anchor is the hero's or the synced anchor between hero and target (in the take both are within 1.3 m and 17 deg; `cc_anchor` / `cc_syncanchor` settle it).

`finisher_camera_host` now also checks: the pick is camera4 (dots printed); the hero's chest is inside a 40 deg view cone in 212 of 212 frames of the take and of the model; a bystander's bounds (0.35 m
x 1.8 m, wt_upd actors 0.3 .. 2.5 m from the hero) occlude the line to the hero in 6 frames of the take and 5 of the model; the shown camera's step stays within the take's own largest (0.736 m, 6.88 deg
for the actor); a follow camera 4.6 m behind the hero blends in within 0.74 m and 16 deg a frame. Mutants caught: the replay on camera1 (4 failures: the pose tolerances and the occlusion), a pick
that always takes the first clip (1), the blend run at 3.5x dt (4), the start pose facing away from the hero (6).

## 12. Round seven: the camera chain read from the exe and checked on dev/finisher-feel-3 (five moves)

Take `data/recordings/dev/finisher-feel-3` (finisher_feel.spec with the pose-chain hooks): five anim cameras, 1228 mover updates, 1111 pose steps: frame 5111 **Kill_Heavy_v1**
(key 0x9f92d28e, clip `aggro_kill_hit_webface_headslam_cam2`), 6789 **Kill_v25** (0x57a919eb, `aggro_kill_v25_camera2`), 7718 **Kill_v13** (0x95e7ef1d, `aggro_kill_launch_slam_cam01`),
8483 **Kill_Air_To_Ground_v1** (0x44df56fe, `aggro_melee_killhit_webkick_cam1`), 9410 **Kill_v23** (0xbecabcde, `kill_v23_spiderman_cam3`); the finisher at 4396 (key 0x60e0258e) has no camera.
Every claim below is [take] unless tagged [disasm]; the ports are in port/camera/anim_mover.cpp (oracle results in docs/log/claude-finisher.md "Round seven").

**The chain** (`0x99b7a0` Update, ported): when the camera component is the active camera (or `.data 0xa1967e4 == 0`) and the camera actor's anim component is playing: `0x99ffa0` (anchor
from the synced anim manager: on every recorded call `0x99e1e0` took the synced path, `cc_anchor` == `cc_syncanchor`), `0x99f7c0` (the driver offset at +0x2a8 and a ray, not ported), `0x3347b60`
(vf13 `0x99be40`, then vf14 `0x99d0a0`), `0x9a02f0` (look direction). Flags +0x2f0, +0x300, +0x3a0, +0xc3, +0xb8, +0xc4, the hero-joint attachment +0x50 and the explicit clip id +0x114 are 0 on every
recorded update: the pose is **base vf13 `0x3347ed0` section B only**.

**The pose** [disasm + take, 1111 updates]: `pose = Ry * ((C(tau) * Start) * X)`, row vectors, `Ry = diag(-1, 1, -1, 1)` (the rows 0 and 2 negated: the constant 0x532da00), where
- `C(tau)` = the camera clip's root-motion pose at the clip time (the first transform of 0x28cba80's state, quat at +4, vec3 at +0x14),
- **`Start` = the clip's own start pose**, stored in the header of its motion section 0xE08AA35F: **quat xyzw at +4, translation at +0x24** (the second transform, quat at +0x24, vec3 at +0x34 of the
  state). It matches `C(tau)^-1 * Ry * pose * X^-1` to 1e-4 in rotation and 0.3 mm in translation for all five moves. Round six's constant `Start` (0.7075, 1.5439, 3.1709) was Kill_v11's camera4.
- `X` = the mover's anchor (+0x54: the hero's yaw-only matrix with the hero's position, from the synced anchor) with +0x94 added to its translation (0 on every update).
With the clip chosen as below, the spread of `K = C^-1 * Ry * pose * X^-1` over a move is 0.000 .. 0.016 m median (0.3 m worst, the collision pull of vf14) for Heavy_v1, v25, webkick, v23 and v13.
The clip clock is the sum of the frames' scaled sim dt from the first update. After the clip's end Heavy_v1, v23 and webkick hold the last pose; **Kill_v13's cam01 restarts** (the loop fits to 0.03 m in 28
updates, the hold is 6.8 m off): which clips loop is not in the motion header (all five have the same flags) and is open.

**The clip pick** [disasm `0x99db60` + take, 5 of 5]: per candidate variant the camera graph is set to it and the clip's start pose sampled (0x28d79e0 at 0: the second transform); `M = Start_c * X`
(X from 0x99e1e0), rows 0 and 2 negated, `F` = row 2 horizontal (x, z) normalised; `R` = **the follow camera's forward** (x, z) normalised: the orientation struct (`cc_pickclip.ori`, r9) is the
**follow camera's matrix** (equal to nav_cam2's at the start frame in all five moves, forward at +0x20 / +0x28); `dot = F . R` (clamped to -1 .. 1); a candidate passes when `dot >= cos(def + 0x20)`
(180 deg: all pass) or the caller's flag; with the def's byte +0x2c set (all five defs) **the best dot wins**, else all pass and `Xorshift128` picks one. Played clip = best dot in all five moves
(0.886 of 0.031 / 1.000 of 0.828 .. / 0.916 of 0.905 / 0.818 of 0.598 / 0.945 of 0.932). Round six read R as the hero's facing and the pose with the model's Start: wrong (4 of 5 picks differ with it).
The pick returns the **variant id** (a hash of the table at .data 0x14a885c28 + 0x20 + 0x88 + 4 i, 32 entries; two moves returned the same id 0x6f92d090), not a clip id.

**vf14 / base vf14 / vf16 / vf15** [ported, oracle; replay on 1111 updates]: the driver P (vf15) is the offset (+0x2a8, the hero's head height, 1.35 .. 2.1 m) in the camera component's node frame; vf16 casts
P -> camera node position Q and returns the distance to the hit (100 without one); the weight `w = clamp(ray / |Q - P|, 0, 1)` is a spring (-2, -80, 500) toward it when it rises and snaps down
when it falls (so a wall pulls the camera in at once and it eases back); the node is set to `P + w (Q - P)`. While `w < 1` (config byte .data 0x9937338 = 1 in the take) the camera aim is pulled toward the
hero by up to 90 deg and its roll corrected within 75 deg (0x99e7c0). Replay: position error 0 on all 1111 updates, matrix element error <= 6e-8 (v13, v25), 1e-5 (v23), 0.004 (Heavy_v1), 0.117 on one
update (Air_To_Ground at its first frame; the hero matrix is nav_hero of the next frame, an approximation).

**LookDirection `0x9a02f0`**: nonzero only while a wall is hit (the first ~20 updates of Heavy_v1 and Air_To_Ground, 1.6 .. 10 m/s ramps). It reads a def at mover +0x128 that is **not the pick's
def** (a loaded asset, not dumped): the replay fits it (+0x38 .. +0x50 = 2 1 10 10 100 30 0.5: 1109 of 1111 bit-exact), the spec now dumps it (`cc_mupd.def128`).

**The lens** (+0x294 = 1.3090 rad = 75 deg in the take) is the clip's graph variable 0x3ea1c1a6 (base vf13 -> 0x2983b20 on the camera component); the clip's variable table is read through 0x28cbff0.

**Time scale of the kill_v23 camera** : `kill_v23_spiderman_cam1` carries a `TimeScaleStartEvent` (round five); the take shows Kill_v23 played cam3 (the TimeScaleRampedPrius events of the other clips of the folder
are the candidates for who posts the slow motion; not checked: the take has `ts_comp` but cc_animstate / clip events were not dumped).

## 13. Round eight: why the live camera showed an empty plaza (Kill_v13) and lost the hero (Kill_v23): the synced anchor

Sessions `data/gta/sessions/fin-cam3-20261011-1440*` (four Y+B finishers on one ped), the take `dev/finisher-feel-3`. Everything below is [take] or [session csv] unless tagged.

**The anchor is the cause, not the pose chain.** `tests/host/finisher_camera_host` runs `HostAnimCamera` on the take's five moves; with the take's anchor (the mover's +0x54) it reproduces the camera actor (median 0.002 .. 0.008 m, worst 0.18 m) and keeps
the hero in view in as many frames as MSM2. With the hero's yaw-only matrix as the anchor (what the host uses when no manager anchor is available, and, as the sessions show, what it effectively had) the same chain is rotated by 180 deg in Kill_v13 and Kill_v23
(rotation error median 179.5 deg, position error median 4.2 m / 5.8 m) and the hero is in view in 28 of 182 (v13) and 80 of 198 (v23) updates; per 0.1 s, v13: `####+.....` then nothing, v23: `#############-.....` then nothing (the lead's observation: the first ~0.5 s / ~1.3 s are fine, the rest looks at the wall or the plaza).
MSM2's anchor (cc_syncanchor, the only hosted anchor the take dumps) against the hero at the first update, hero-local (right, forward) and yaw difference: Heavy_v1 (-0.02, -0.08) / 3 deg; v25 (1.57, 2.56) / 32 deg and (0, 1.1) / 0 deg from E+40; **v13 (-6.1, 3.6) / 121 deg, then (0, 5.6 .. 5.95) / 180 deg (the anchor stays within 0.3 m of one world point, 7.0 m from the hero's start,
and faces back at him)**; A2G (0, 0) / 32 deg, then (0, -2.75); **v23 (1.65, 2.23) / -155 deg, then (0.1, 0.8 .. 4.6) / 180 deg**. The hero never goes near that point (v13: within 2.6 m of his start).

**What the live host's anchor was** (inferred from the shown camera in the hold phase, where the clip time is the clip's end: `X = (C(end) * Start)^-1 * Ry * pose`, scratch tool, not committed): Kill_v13 (session 144002, frames 9150 .. 9170, clips 0 and 2 agree): the anchor is **the hero's position to 0.05 m with the hero's heading (150 deg)**; the determinant of the inferred rotation is 0.75, so the inference is
approximate (the camera's own collision / aim pull act), but position and heading agree on every frame. Kill_v11 (session 144016, the good one): the same inference with its picked clip gives a rigid anchor (determinant 0.993) 0.86 m right of and 1.8 m ahead of the hero, heading 178 deg: a solved anchor, as MSM2's. So the manager's solve does work for Kill_v11 and does not produce MSM2's anchor for v13.
**Kill_v23's shown camera is not in its clip's hold phase** (the clip is 3.33 s and the slow-motion windows stretch the move), so its anchor was not inferred; its stand-in numbers above are the take's.

**Why the host's anchor differs (found in the code, not yet confirmed in a game)**: `HostMeleeSynced::AddAnchorModifier` (melee.cpp) returns 0 ("The anchor modifiers act on the manager's anchor solve, which the host manager does not run: no component") although the move's HeroStateType names one (`AnchorModifierType()`, +0xaf / +0xb8: `SAAMFixedDistance` 0xdfd5e633, `SAAMAlignToTargetLocation` 0x7c955b43;
ClassInfo 0xb87de70 / 0xb87dc70, parent SyncedAnimAnchorModifierBase 0xc24ea60). The solve 0x36a25d0 ends with "every anchor modifier component of the owner turns the anchor in place" (0x369be80). Read from the exe [disasm]: SAAMFixedDistance (vtable 0x54bd9d0) Init vf 0x58 = 0x16eb460 computes two scale factors (+0xa8, +0xac) as the configured distances (+0xa0 horizontal, +0xa4 vertical)
over the owner's clip root travel (0x28cbd60 over the clip time range); Solve vf 0x60 = 0x16eb600 copies the anchor and, with flag +0x98 bit 1, **replaces its translation by the guest participant's locator2 translation (participant +0x180) plus the owner's accumulated root travel (owner component +0x54c .. +0x554) scaled by those factors and turned by the owner's frame**: the anchor sits a configured distance
from the guest along the hero's clip travel, which is how it ends 6 m from the hero in v13. SAAMAlignToTargetLocation (vtable 0x54bd8c0) Solve is 0x16ead10 (not read). The hosted move logs `animcam: ... anchor modifier type 0x...` at the camera start (ported.cpp) so the next session says which moves have which; the take's `cc_solve` hook (finisher_feel.spec, new) dumps the manager image before and after the solve (kind, mode, project, host index, participants' xform / locators / clip times, anchor), which a modifier port needs as its oracle input and its replay target.
Not ported, so not an exact claim: a move whose HeroStateType has no modifier would still get a different anchor from something else (Kill_v23 / A2G are not yet attributed to a modifier type).

**What each missing piece adds, per move** (host config minus one supplied piece, positions in m / rotation in deg, median .. worst; `finisher_camera_host` prints the full table):
- ray (0x2c00950 inside vf14 and 0x99f7c0): Heavy_v1 0.025 .. 1.99 m / .. 33.7 deg, v25 .. 0.20 m, Air_To_Ground .. 4.59 m / .. 26.5 deg, v23 .. 0.43 m, v13 none (no wall). It decides the wall pull `w` and with it the aim pull (below): the largest piece after the anchor.
- aim joint (0x99f6f0, +0x1e8): rotation only, and only while `w < 1`: Heavy_v1 90% 4.6 deg (worst 33.7 with the ray), Air_To_Ground worst 26.5 deg; v25 / v13 / v23 none.
- driver offset (0x99f7c0, +0x2a8 .. +0x2b0): Air_To_Ground only (90% 0.67 m, worst 0.89 m / 61.6 deg), the other four 0.00 .. 0.01 m.
- vf15's node (the camera component's node, the hero's here): Air_To_Ground (worst 0.46 m / 24.7 deg, the hero falls during the move), the others none.
- the look direction 0x9a02f0 is not run; nothing of the pose depends on it (its output feeds 0x99f7c0 only), so its effect shows through the offset and the ray.
- clip end: the played camera clip against the hero's clip: Heavy_v1 4.57 / 4.57 s, v25 3.6 / 3.6, A2G 1.7 / 1.7, v23 3.37 / 3.37, **v13 3.1 / 3.6 (cam01 and cam02 are 93 frames, cam03 108)**: v13's restart covers exactly the 0.5 s by which the camera clip is shorter than the hero's (28 updates), inside the blend out (cc_pick at E+151 as in v11, follow camera back at E+211 = the release). Kill_v11's camera4 (2.47 s of the hero's 3.5 s) holds its last pose for 44 updates, so "loops while the hero clip is longer" is NOT the rule (all camera clips of both moves have the same animclip flags 0x1800211); the rule is open and its visible effect is confined to the blend out.
- lens (graph variable 0x3ea1c1a6, 80 .. 50 deg in the take against the host's 80): framing only; not decoded.

**The clip table is gone.** `FinisherCameraClips` (anim_camera.h) finds the camera clips from the hero clip's name in the install's dag (`<stem>_cam*.animclip` and `<stem>_camera*.animclip`, the stem with and without a trailing `_spiderman`, beside the hero clip) and the hero clip from the hero graph's current instance (`FinisherAnim::currentHeroClipAssets`, the instance's reached clip nodes, `Clips::AssetOf`, `Dag::PathOfId`). The rule gives the old tool's list for all 43 moves
with camera clips and none for the 5 moves with a hero clip but no camera clip (48 hero-clip moves, 0 differences; the dag builds in 0.21 s once, first camera start).

## 14. Round nine: the camera's anchor is the manager's sync anchor 0x36a0340, not the solved anchor, and no recorded finisher has an anchor modifier

Supersedes the "Why the host's anchor differs" paragraph of section 13 (its modifier reading was wrong for every recorded finisher). All [take] / [disasm], numbers in docs/log/claude-finisher.md "Round nine".
- dev/finisher-feel-4's 558 `cc_solve` records replay exactly with no modifier (the ported solve 0x36a25d0); `ts_comp` shows no SAAM component created in feel-3 / feel-4 (27 managers); Peter's WAM graph names a modifier only
  in the two CarryUp actions (SAAMFixedDistance, horizontal -1, vertical 4 m). The Finisher* actions have no HeroStateType in the asset.
- `0x99e1e0` asks `0x36a0340(manager, out, participant id = the hero (participant 0 in all 124 calls), 0, mover byte +0x2a0)`: `Orthonormalize(inverse(pose * start) * actor)` with pose = poseQuat / posePos (+0x2a4 / +0x2b4),
  start = samples[2].q (+0xa4) and samples[0].p (+0x60), actor = the entity's actor matrix (0x3967b0) and the object's position (+0x30); `Orthonormalize` = 0x43ef00 (row 0 from the cross of rows 1 and 2 faced to the old row 0,
  row 2 from row 1 and row 0 faced to the old row 2, row 1 normalised). The participant: the named one while its entity lives and its flags bit 0 (bit 6 with a flag) is set, else the first, else the named one's actor matrix, else the owner's. With a
  flag set and the clip time before a window (times[1] / times[4]) the first or host participant of another kind / mode takes posB and the placed copy's position (flagA) and anchorQuat and the placed copy's rotation (flagB).
- feel-4 at 6541: camera (-692.30, 4.55, -2370.00) = the hero's xform; the solved anchor +0xc08 (-693.91, 1.21, -2368.79) = the guest's; they differ by 3.3 m at the first update and by 1.3 m for the rest of the move.
  The port reproduces the camera's matrix from the manager image: translation within 0.14 m in the first frame's seven calls and within 1e-2 after, the whole matrix within 5e-3 in 76 of 124 calls (the rest differ by the
  stand-in actor rotation in the replay, not by the function: from frame 6583 on 1e-4 .. 1e-2).
- Consequence for section 13's numbers: "MSM2's anchor sits 7 m from the hero and faces back at him" is this function's value, i.e. the hero's actor transform moved back by the clip's root pose and start offsets (a clip authored with its
  root far from its sync origin); the host's earlier "hero's position and heading" was +0xc08 of a manager at kind 0. Not yet checked live or on a take of v13 / v23.

## 15. Round ten: the camera clip's lens curve, and the blend back to the follow camera

Everything [take] is dev/finisher-feel-3 (five moves) unless tagged [disasm]; numbers in docs/log/claude-finisher.md "Round ten".

**The lens is a variable curve of the camera clip [disasm + install + take].** Base vf13 asks the camera actor's graph for the output named 0x3ea1c1a6 (0x28cbff0) and stores it as the mover's +0x294 (the lens, radians); vf14 hands that to the camera
(raised toward 100 deg while the wall weight +0xac is below 1, byte .data 0x9937339 = 1 in the exe image). The graph's output table (graph +0x6a4: count, hashes at +4, values at +0x208, 16 bytes each, at most 0x40) is built by 0x293c220 from the clip:
for each record of the clip's section 0x14014cb6 it stores the hash and the value `0x28bbc80(clip, record, clip time)`.
- Records are 40 bytes (0x28b6a50 rewrites them in place; the key data pointer is section 0x116eb684's base plus the record's u32 at +0x10): u32 hash +0, u8 components +0x14, u8 flags +0x15, u16 key count +0x20. Flags bit 0 is a Catmull-Rom curve over
  uniformly spaced keys at the clip's frame rate (0x28bc1a0); bit 1 a timed-key curve (0x28bbcd0, not ported). All 1367 `_cam` clips of the install with records have bit 0 and one component (hashes 0x3ea1c1a6 on 1282, 0xca643770 on 339, the four DOF
  values 0xa0757aad / 0x60dfabf9 / 0x8c958e11 / 0x59b59c47 on about 100 vehicle clips, three other hashes on 22 + 3 + 3 clips). 0xca643770 is a focal length in mm (31 .. 22 .. 35 against a lens of 66 .. 85 .. 60 deg in Kill_v13); nothing in the mover reads it.
- The sample: t clamped to 0 .. duration (vmaxss, vminss), times the clip's rate, floor and fraction; keys i-1 .. i+2 clamped to the key range (wrapped in a looping clip, flag +0x30 bit 5), weights (2f^2 - f^3 - f) / 2, (3f^3 - 5f^2) / 2 + 1, 2f^2 - 1.5 f^3 + f / 2,
  (f^3 - f^2) / 2. A clip with one key is a constant.
- The played camera clips: Kill_Heavy_v1 cam2 80.0 deg constant (1.3963), Kill_v23 cam3 64.0 deg constant (1.1170), Kill_v11 camera4 75.0 deg constant, Kill_v25 camera2 a 108-key curve 50.0 -> 90.9 -> 50.0 deg, Kill_v13 cam01 a 93-key curve
  66.5 -> 85.4 -> 60.3 deg. The take's `cam_lens` (the shown lens, radians) follows these through the blend in and out (v25 0.87 .. 1.59, v13 1.52 -> 1.05 -> 1.40, v23 1.12). The "80 -> 50" of round eight is Kill_v25's curve against the follow camera's 80.
- Against the take: the mover's +0x294 after each update equals the clip's curve at the mover's clip clock bit for bit on 340 of 340 (Heavy_v1) and 198 of 198 (v23) updates, median error 0 .. 1e-7 rad on the curved clips; the worst is 0.019 rad (1.1 deg) in Kill_v25 for 40 updates
  after a hit-pause window and 0.009 rad in Kill_v13, a clock offset of about 5 ms between the mover's scaled clock and the graph's (not diagnosed).

**The follow camera and the blend back [take].** `nav_cam2` (0x999a50, the follow camera processor) stops when the blend in is over (E+14 for Heavy_v1's 0.25 s, E+20 / 20 / 21 / 20 for the others' 0.35 s) and runs again at R = E+306 / 206 / 151 / 62 / 164
(Heavy_v1, v25, v13, A2G, v23); the mover is released at E+397 / 267 / 211 / 123 / 225, i.e. BlendToGameplayTime later in game time (1.52 s for Heavy_v1, whose entry says 1.5, and 1.02 s for the others). So **R is the start of the blend back**, the anim camera keeps updating through it (the clip
holds, or restarts in Kill_v13), and the release ends the mover (reading, not checked: Update 0x99b7a0's first test, the camera component being the active camera, fails once the follow camera has taken over, and the tail of Update releases the camera).
- **At R the follow camera is activated from the anim camera's view**: its yaw and pitch equal the anim camera's at R within 1 deg in all five moves (-165 / 6, -130 / -3, 40 / 1, 139 / 1, 123 / -2 deg), its position is 6.1 .. 7.3 m from the hero along that direction (the hero is within 8 deg of its axis in all five), not where it stood when the hook stopped (Kill_v13: 12 m away). That is `FollowCameraMover_Activate` with a previous view (HostCamera::activateFrom, 0x105f0e0 -> 0x2986790, the machinery the host already uses to take over from another camera).
- **When R comes is not found.** In game time from the move's start R is 3.97 / 3.06 / 2.56 / 0.75 / 2.77 s; the camera clip ends 0.595 / 0.536 / 0.542 / 0.948 / 0.599 s later; the hero clip ends 0.56 / 0.50 / 1.01 / 0.92 / 0.56 s later (the hero state's end, cc_end 0x103b000, comes at the
  hero clip's end + 0.02 .. 0.07 s, so the game clock is the hero's clock). Kill_v13 and A2G have a CameraStartBlendOutEvent (2.866 s and 0.932 s into their hero clips): R is 0.31 and 0.18 s before it. Heavy_v1, v25 and v23 have none. The camera def (cc_pick's) is the same
  for v25 / v13 / A2G / v23. So neither the event nor the clips' ends give R; round six's "event at E+151 for Kill_v11" was a guess (the lens of Kill_v11 stays at 75 deg until E+213 and returns by E+277: the blend back there starts at the hook's resume, E+211).
- The rest of the lens: the shown lens returns to the follow camera's 80 deg over the blend (cam_lens, Kill_v11 and the others).

## 16. Who asks for the slow motion: the clips' own events, hidden by a parsing error (lead, 2026-10-12) **[install data, exe, takes]**

The open question of sections 7.1 and 9.2 is answered. The finisher's slow motion is posted by **clip events**:
`TimeScaleStartEvent` (0x659a8191) on the **hero clip** and `AnimCameraTimeScaleStartEvent` (0xdc029525) on the **camera
clip** the anim camera plays, each carrying a `TimeScaleRampedPrius` (or `TimeScaleBasePrius`) as its payload
(`Data: {Type, Obj}`); `TimeScaleCancelEvent` (0x298310ec) is the third of the family. The events were always in the clips.
They were missed because an event record is `{u32 hash, u32 group, u16 kind, u16 time, u16 payload offset / 4, u16 x}` and
two readers of this repo take the last two fields as one u32 offset: `anim/graph_data.py clip_events` and
`port/assets/assets.cpp ClipEvents` (which then skips the record as "no payload object"). The exe reads a u16
(0x2938e10: `section + 4 * *(u16*)(entry + 12)`, Hex-Rays; port/animgraph/graph.cpp already says so at 293933f). The
second u16 is 0x50 on 254 of the 260 TimeScaleStartEvent records, all 20 AnimCameraTimeScaleStartEvent and all 16
TimeScaleCancelEvent records of the hero's 2,509 combat clips, and 0 on nearly everything else: the scan of section 7.1
("no event with these numbers in 155,240 clips") dropped exactly the events it was looking for. Others dropped in the
same clips: 48 SoundRattleEvent, 12 AnimSpawnActorEvent, 5 AnimScript*, 4 + 4 DebugAnimRateWindow*, and one each of
ConduitAnimEvent, SyncedAnimImpactEvent, SyncedAnimReleaseEvent, SyncedAnimConnectEvent, AnimSpawnCocoonEvent
(data/scratch/claude/event_stats.py; which clip holds the one dropped impact / release / connect is not looked up yet).

The takes' windows against the clips' events (event time = u16 / 65535 x clip duration):

| move (take) | clip | events in the clip | the take |
|---|---|---|---|
| Kill_v11 (feel-2) | hero `aggro_kill_popup_spinkick_spiderman` | TimeScaleStartEvent at 0.197 s and 1.440 s: TimeScale 0.05, Duration 0.3, BlendIn 0.5 / exp 0.5, BlendOut 0.5 / exp 0.15, kRealWorldTime, IsEnabled | two components at E+12 frames (0.2 s) and E+127, exactly these numbers |
| Kill_Heavy_v1 (feel-1, feel-3) | hero `aggro_kill_hit_webface_headslam_spiderman` | at 1.79 s: 0.2, Duration 0.4, in 0.4 / 0.65, out 0.1 / 0.5; at 3.00 s: 0.2, Duration 0.5, same blends | windows B (+1.77 s) and C with exactly these numbers |
| Kill_v6 (feel-1) | hero `aggro_kill_hit_webwhip_spiderman` | at 0.899 s: 0.15, Duration 0.15, in 0.1 / 0.65, out 0.1 / 0.5, kRealWorldTime | window A (+0.88 s), exactly these numbers |
| Kill_v25 (feel-3) | camera `aggro_kill_v25_camera1` .. `4` | AnimCameraTimeScaleStartEvent at 0.833 s (0.5, Duration 0.066, in 0.01, out 0.066, kGameTime) and 1.900 s (0.25, Duration 0.1) | 13 frames at 0.5 from +51 frames, 29 frames at 0.25 from +119 |
| Kill_v23 (feel-3) | hero `kill_v23_spiderman`: none; camera `kill_v23_spiderman_cam1` only: TimeScaleStartEvent at 1.56 s (TimeScaleBasePrius 0.09 for 0.04); cam2 .. cam4 none | scale 1 throughout: the take played cam3 (section 17). A TimeScaleStartEvent on a camera clip IS delivered (Kill_Air_To_Ground_v1's camera clip, section 17), so the forwarder 0x7c6640 is reached although no static reference to it exists in the image (IDA, a rel32 and an immediate scan): how is open, and "no reference" was not proof that it is dead |

The mixed clock of section 9.2 follows: the second event of a move comes later in real frames by what the first window
stretched. No event of these clips names a `Channel`; the takes' components are on channel 21 (kHeroMeleeKill): where the
21 comes from (the prius class default or the handler 0x2daf370) is not read yet.
Also in the clips and not hosted: `HeroAnimSetLocalTimeScaleEvent` (0x85847721, 30 in the combat clips): the hero's own
rate inside a move, the likely answer to "THE HERO" stand-in of finisher_feel.h.
Other posters in the exe: 0x69dfd0 (called from 0x699a30 and 0x69e290) posts one with hard-coded numbers on channel 2
(0.1 for 0.2 s). The key 0x659a8191 occurs nowhere else in code (image scan: 0x69dfd0, the dead 0x7c6640, the handler's
registration 0x2daed10 and the event class's own functions 0x2fb7c90 .. 0x2fb9770).
How it was found: the constant's nine places in the image, seven Ghidra decompilations, IDA for the references to
0x7c6640 and the record's read, then a byte scan of the install's assets for the event key and the prius type hash
0x783bab7f (conduits: only an audio listener; configs: the known air-assist and dodge objects; animclips: 71 and 78 of
the 272 hero kill clips).

## 17. Round eleven: the events hosted; two answers (claude-finisher, 2026-10-12)

Hosted in gta/plugin/src/msm2host/finisher_feel.h and checked against the takes by tests/host/finisher_feel_host (docs/log/claude-finisher.md "Round eleven": the
windows of Kill_v11, Kill_Heavy_v1, Kill_v6, Kill_v25 and Kill_Air_To_Ground_v1 start within 2 frames of the take's, with its length and lowest scale; Kill_v13 and
Kill_v23 stay at 1). Two answers to section 16's open points:
- **A TimeScaleStartEvent on a camera clip is delivered** (the last row of section 16's table): Kill_Air_To_Ground_v1's hero clip has no TimeScale event, its
  camera clips `aggro_melee_killhit_webkick_cam1..5` have one each, and the take (feel-3 frame 8495, E+12 frames) starts a component with cam1's numbers (0.25,
  Duration 0.05, blends 0.1 / 0.1, exponents 0.65 / 0.5, units kGameTime) on channel 21. Kill_v23's take played cam3, which has none.
- **The channel when a clip names none**: TimeScaleStartEvent -> 21 (kHeroMeleeKill), on hero and camera clips; AnimCameraTimeScaleStartEvent -> 0 (Kill_v25's
  components, with the exponents at the prius class default 0.65 / 0.65). Both prius classes default to channel 0 in the exe's own default image, so the 21 is written
  by the event class or the handler (not read).
The event time is compared with the clock of its own clip (hero clip: scaled game time, which is why the second event of Kill_v11 is 2.12 s after the first in real
time; camera clip: the same scaled time), the move's first frame at clip time 0.

## 18. The channel of a clip's TimeScaleStartEvent: the melee system's filter 0x10b7ac0 (lead, 2026-10-12) **[exe: IDA / Hex-Rays]**

The time scale system's handler 0x2daf370 does not choose a channel: it creates the component from the event's prius
as it arrives (`+0x28` Channel must be <= 27 and enabled in the system, the component's +0x48 gets the event's +0x2c).
The 21 of the takes is written before that by a filter the melee system registers on the event (0xc40cf0:
`sub_142A3F830(0x14bb51c20, [0x14c142390], 0x10b7ac0)`, and 0x10b7a80 on a second event whose channel is the event's
own +0x138 field, presumably the cancel):
- 0x10b7ac0(event): with a prius (+0x140) and the enabled flag (+0x138): if 0x32582c0 answers (a per-event condition on
  +0x38 / +0x3c against the table 0xba9da60; not read further) the event is disabled; then if
  0x10b7090(prius Channel, event +0x2c) the prius' Channel becomes **21** (kHeroMeleeKill).
- 0x10b7090(channel, actor): false unless `channel == 0`; the hero (handle at .data 0x99c92c0) must exist; the event's
  actor must be the hero or own a `Camera` component (ClassInfo 0xbae3190); then true when the hero's current WAM move
  (HeroMeleeManager 0xb221b40 +0x118 -> 0xfbe2c0) kills its target: `[move +0x194]` when the move carries its own
  WAMDamageProperties (`+0x1b8` bit 2) else `[def +0x2c4]`, both `KillsTarget` (WAMDamageProperties +0x5c); or when
  HeroStealthAttackManager (0xb223640) `+0x15a0` bit 0 is set (a takedown).
So an unnamed TimeScaleStartEvent of the hero's clip or of his camera's clip runs on kHeroMeleeKill in a killing move
and on 0 (kHeroMelee) otherwise; a named channel is never touched; AnimCameraTimeScaleStartEvent is a different event
and is not filtered (Kill_v25's components are on 0). This also shows how a camera clip's TimeScaleStartEvent is
meant to arrive (the Camera actor is one of the two accepted senders).
Found with: a byte scan of the image for `mov dword [reg+28h], 15h` (18 places, one in the melee code), Hex-Rays on
0x10b7ac0 / 0x10b7090 / 0x10b7a80 / 0xc40cf0, `re/ida.sh callers`, and data/re/classinfo.tsv / reflect.tsv for the
component and field names.
Host: FinisherFeel fires an unnamed TimeScaleStartEvent on 21 when HostWam::moveKills() (the current move's
KillsTarget), else on 0. Not hosted: the 0x32582c0 disable, the stealth manager's flag.
