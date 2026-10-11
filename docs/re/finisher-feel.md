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

## 5. What is on the host after this round (gta/plugin/src/msm2host/finisher_feel.h, test `finisher_feel_host`)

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
