# Swing camera

Binary: `Spider-Man2.exe` v1.131.0.0, image base 0x140000000. All addresses are RVAs. Conventions
follow `docs/re/hooks-for-recorder.md`. Confidence: **high** = read in disassembly; **medium** =
read in Ghidra decompilation; **low** = guess.

## 1. Where the swing camera runs

The swing camera is not a separate camera class. It is a module inside `Hero::HeroCameraManager`
(vtable 0x5429498, ClassInfo 0xb21fd70) that computes offsets, FOV, pitch and roll each frame and
hands them to the follow camera. `FollowCameraUserSwing` is only a field name: a
`FollowCameraUserConfig` ref at `SharedHeroConfig+0x168` (section 4).

Call chain per frame:

| Step | RVA | Signature | Role | Conf |
|---|---|---|---|---|
| batch +0x00 | 0x105a660 | `void(Component** list, int n, float dt)` | per instance: reads anim value 0x6fa4c3e9 into `cm+0x384..+0x38c`, calls 0x1063490(cm, dt) | high |
| batch +0x10 | 0x105a9b0 | same | per instance: **0x10665a0 HeroCameraManager::Update(cm, dt)** | high |
| batch +0x18 | 0x105a760 | `void(Component**, int n)` | per instance: copies the camera component's world matrix (64 bytes from camera`+0x78`, camera handle at `cm+0x1bc`) into `cm+0x1c0..+0x1ff`; then HeroCameraManager vf16 (`+0x80`) | high |
| batch +0x20 | 0x105a570 | `void(Component**, int n)` | per instance: 0x105ba80(cm) | high |
| batch +0x28 | 0x105a5e0 | `void(Component**, int n, float dt)` | per instance: 0x1062850(cm, dt) | high |
| inside Update | 0x10665a0 -> 0xf7ee30 | `void FollowController::Update(ctrl = cm+0x3a8, float dt, bool active, bool flag)` | runs the traversal camera modules | high (call site 0x1066cbc) |
| module | 0xf74650 | `void SwingCam::Update(SwingCam* m = cm+0x3a8+0x8f0 = cm+0xc98, float dt, bool active, bool snap)` | the swing camera | medium |

`0xf7ee30` calls a list of sibling modules, each `(module, dt, ...)`: 0xf72ea0 (`ctrl+0x878`),
0xf73340 (`+0x8c0`), 0xf7a640 (`+0x458`), **0xf74650 (`+0x8f0`, swing)**, 0xf798d0 (`+0xbf8`),
0xf791c0 (`+0xc80`), 0xf71040 (`+0xcc0`), 0xf7b800 (`+0x3f8`), 0xf722c0 (`+0x5b0`), 0xf72ab0
(`+0x640`), 0xf71640 (`+0x4c0`), then 0xf7f790, 0xf7e8c0, 0xf7be60. Only the swing module is
analyzed here.

### Recording hooks

- **Per-frame swing camera state**: post-hook `0xf74650`, `rcx` = module `m` (= HeroCameraManager
  `+0xc98`). Read the fields in section 3 (`m+0x1d4` FOV, `m+0x2f4` pitch, `m+0x124..+0x12c` base
  offset, `m+0x2b4/+0x25c/+0x218/+0x1fc` X/Y/Z offsets, `m+0x2c0` roll target) and the 13-float
  result block at `*(m+0x30)`.
- **Final camera pose**: post-hook batch `0x105a760`, or read `HeroCameraManager+0x1c0` (row-major
  4x4, translation at `+0x1f0`) after it. HeroCameraManager vf17 (`+0x88`, 0x1059220) also returns
  the camera matrix.
- To find the HeroCameraManager instance: `HeroPointerCache+0x108`.

## 2. Getting the config

`0x107dcb0 GetSwingCameraConfig(HeroConfigManager* comp)` (high):
```
holder = comp+0x48
if byte[0xb220201] (debug) and holder+0xe40 != 0: return holder+0xe40      (SwingCameraConfigTest)
return 0x14543b0(comp->actor) ? holder+0x52d0 : holder+0x4ed8             (indoor : outdoor)
```
`holder+0x4ed8` and `holder+0x52d0` are two live `HeroSwingCameraConfig` copies (0x3f8 bytes each).
`0x1082130` (and 0x107a9e0) rebuild them with `0x107aae0(comp, dst, A, B)`, blending the default set
toward the accessibility set by the `SwingCameraAccessibilityBlend` setting (read via 0x3603c70 on
0xb6c9270):

| Slot | Source (HeroSwingConfig field) |
|---|---|
| `holder+0xe00` | DefaultSwingCameraConfigSet.SwingCameraConfig (HeroSwingConfig `+0x90+0x8`) |
| `holder+0xe20` | DefaultSwingCameraConfigSet.SwingCameraConfigIndoor (`+0x90+0x20`) |
| `holder+0xe60` | AccessibilitySwingCameraConfigSet.SwingCameraConfig (`+0xd0+0x8`) |
| `holder+0xe80` | AccessibilitySwingCameraConfigSet.SwingCameraConfigIndoor (`+0xd0+0x20`) |
| `holder+0xea0` | override set by `HeroSwingCameraOverrideAction` (vtable 0x543b298; 0x1197390 -> 0x1082130), used for both outdoor and indoor; cleared by 0x107c380 / 0x1197330 |
| `holder+0xe40` | SwingCameraConfigTest (`+0x110`) |

`dst 0x4ed8 = blend(override or e00, e60)`, `dst 0x52d0 = blend(override or e20, e80)`. The slot-to-
field mapping is inferred from the order of the refs; the blend itself is medium.

Callers of 0x107dcb0: 0xf74650 (the swing module), 0xf38cd0, 0xf74360, 0xf80f50, 0xf81170,
0xf811c0, 0xf812e0, 0xf817c0.

## 3. SwingCam::Update 0xf74650 (medium)

Inputs gathered at the top:
- `cfg = GetSwingCameraConfig(...)`; hero config via handle `m+0x14`.
- Current local state (HeroCharacter `+0x50` state machine, 0x3674340 / 0x36742d0) classified by
  ClassInfo: HeroStateSwingLocal (0xb24b850), HeroStateWingsuitGlideLocal (0xb2600d0),
  HeroStateFallLocal (0xb244fa0), anything derived from HeroStateJump (0xb245e90),
  HeroStateWallRunIdle (0xb25df00), HeroStateWallRunCornerHook (0xb25d9a0), and 0xb24c040 (name
  not confirmed; the nearby registration string is HeroStateWallRunCornerSling).
- `m+0xfc..+0x104` hero velocity (object at handle `m+0x10c`, vf16 `+0x80`).
- `m+0x4c..+0x8b` and `m+0x8c..+0xcb`: two 4x4 matrices; the second is the camera matrix (from the
  object at handle `m+0x10`, vf16). So `m+0xac` is the camera forward row, `m+0xbc` its position.
- From HeroStateSwingLocal while swinging: `m+0xe4..+0xec` = swing`+0x598..+0x5a0` (swing velocity),
  `m+0xf0..+0xf8` = swing`+0x5bc..+0x5c4`, `m+0xdc` = swing angle in degrees and `m+0xe0` from
  `0x1339460(swing, &m+0xe0, &m+0xdc, 1, 0)`; `m+0xd8 = clamp(m+0xdc, 0, 180)`. Flags `m+0x3b/3c/3d`
  from 0x13396f0 / 0x1339710 / 0x1339700.

Mode flags:

| Field | Meaning | How set |
|---|---|---|
| `m+0xd4` | time in HeroStateSwingLocal | += dt while swinging, else 0 |
| `m+0x38` | swinging | `m+0xd4 > 0.2` |
| `m+0x3a` | swing started this frame | rising edge of `m+0x38` |
| `m+0xd0` | swing time, signed | `max(m+0xd0, 0) + dt` while swinging, `min(m+0xd0, 0) - dt` otherwise |
| `m+0x3e` | dive | `HeroStateFallLocal+0x3a8` set, or `m+0x40`; kept through the first 0.2 s of a swing if already set |
| `m+0x39` | swing entered from a dive | latched from `m+0x3e` at swing start |
| `m+0x2d8` | dive time | += dt while `m+0x3e` |
| `m+0x43`, `m+0x2f0` | in a HeroStateJump-derived state (or in the swing state for < 0.2 s, or a wall-run corner state); time in that condition | |
| `m+0x45`, `m+0x2ec` | wingsuit; time in it | `m+0x48`, or bit 28 of `obj(m+0x110)+0x7d0` |
| `m+0x41` | selects sub-state 1 (section 3.2) | bit 2 of `obj(m+0x110)+0x7d0`; cleared in wall-run corner states |
| `m+0x300` | active last frame | when 0, every smoothed value snaps to its target |

Then, in order: `0xf77810(m, cfg)` base offset, `0xf75120` FOV, `0xf76160` X offset, `0xf76630` Y
offset, `0xf76cf0` Z offset and FOV tweak, `0xf75470(…, snap)` pitch, `0xf75c60` roll. Each is
`(m, float dt, bool active, cfg)`.

### 3.1 Smoothing ("lag")

Almost every channel uses **Spring 0x3113210** `float(cur, target, float* vel, gain, damp, speed, dt)`
(high, disassembly 0x3113210-0x311337d):
```
if dt <= 0 or (cur == target and *vel == 0): return cur
e       = target - cur
maxStep = speed > 0 ? speed * dt : 1e30
k       = pow(exp(damp * 0.033333333), dt)          (double precision)
step    = ((1 - k) * (*vel) + (*vel)) * 0.5 * dt + (1 - expf(gain * dt)) * e
step    = clamp(clamp(step, -maxStep, maxStep), -|e|, |e|)
*vel    = step / dt
return cur + step
```
`gain` is negative in practice (1 - exp(gain dt) is the fraction of the error closed per frame),
`damp` scales how much of the previous frame's rate carries over, `speed` caps the rate (units/s).
So the "lag" of each camera channel is its (Gain, Damp, Speed) triple from the config.

**MoveToward 0x3113c10** `float(cur, target, rate, dt)` = `cur + sign(e) * min(|e|, rate * dt)` (high).

### 3.2 Base offset and distance, 0xf77810 -> 0xf77400

`m+0x20` is a sub-state: 0 standard, 1 airborne (`m+0x41`), 2 wingsuit (`m+0x45`). On a sub-state
change, the old offset is saved in `m+0x130..+0x138`, blend weight `m+0x148` restarts at 0, and the
blend spring is set: states 0/2 gain -0.7, damp -16, speed 1.0; state 1 gain -1.2, damp -10,
speed 2.25.

0xf77400: in states 0/2 the target offset `m+0x13c..+0x144 = (0, 0, cfg.StandardFollowDistance
(+0x34))`; in state 1 it comes from 0xf785d0 (not read). `m+0x148 = Spring(m+0x148, 1, …)`;
`m+0x124..+0x12c = lerp(m+0x130.., m+0x13c.., m+0x148)` is the base offset. Base Z is therefore the
follow distance.

State 1 also runs 0xf78a50 (tracks a velocity-aligned frame) and 0xf77ad0 (issues a camera
re-aim through 0x105fce0; the three rates start at 800/300/400 and are reshaped by the fall pitch
and time in the sub-state). Not analyzed further.

### 3.3 FOV, 0xf75120

`F = cfg+0x48` (SwingCameraFOVData), or `cfg+0x3b8` (Wingsuit FOV data) when wingsuit and
`cfg+0x3b0` CustomizeFOVData. Current FOV `m+0x1d4` (initialised to FOVBase when < 0).
- Not diving:
  ```
  speedXZ = |(m+0xfc, m+0x104)|
  boost   = lerp(F.FOVBoostMin, F.FOVBoostMax, LinearStep(speedXZ, F.FOVBoostSpeedMin, F.FOVBoostSpeedMax))
            (or m+0x1dc when m+0x108 & 4)
  target  = F.FOVBase + boost
  rising  -> (F.BlendUpGain, F.BlendUpDamp, F.BlendUpSpeed)   (+0x1c/+0x20/+0x24)
  falling -> (F.BlendDownGain, F.BlendDownDamp, F.BlendDownSpeed) (+0x28/+0x2c/+0x30)
  ```
  After a swing that began from a dive (`m+0x3a && m+0x39`), the rising gain and speed are
  multiplied by `s = 2 * (1 - LinearStep(t, 0.4, 1.4)) + 1` (3x at the start, back to 1x after
  1.4 s; `m+0x1ec..+0x1f8`). `m+0x108 & 8` overrides the triple with `m+0x1e0..+0x1e8`.
- Diving: `target = FOVBase + Dive.DiveFOVBoost (cfg+0x15c)`, gain/damp = BlendUp, speed =
  `Dive.DiveFOVSpeed (cfg+0x160)`.
- `m+0x1d4 = Spring(m+0x1d4, target, &m+0x1d8, …)`.

Final FOV written to the result block = `m+0x1d0 (= m+0x1d4) + m+0x21c` (the swing tweak FOV from
3.6).

### 3.4 X offset (sideways), 0xf76160

While swinging: `turn = HeroStateSwingLocal+0x634` (turn rate, deg/s, signed),
`sp = clamp((|m+0xe4 xz| - 6) / 4, 0, 1)`:
```
t      = LinearStep(|turn|, X.TurnSpeedMin (+0xf0), X.TurnSpeedMax (+0xf4))
target = X.Base (+0xe8) + sign(turn) * t * X.Max (+0xec) * sp
```
Not swinging (no wingsuit): target 0. Wingsuit uses the wingsuit X data at `cfg+0x2d8`.
`m+0x2b4 = Spring(m+0x2b4, target, &m+0x2b8, X.Gain (+0xf8), X.Damp (+0xfc), X.Speed (+0x100))`.

### 3.5 Y offset (height), 0xf76630

Swing phase is read from the swing angle `a = m+0xd8` (0..180 deg) and the swing time `m+0xd0`.
While swinging:
```
s4      = clamp((|v| - 4) / 4, 0, 1)                         (0x4c1700 = speed)
c       = clamp(|90 - a| * 0.05, 0, 1)
trough' = (1 - c)(1 - s4)(0.5 - Y.Trough) + Y.Trough           (+0xbc)
normal case:             target = |cos a| * (Y.Peak (+0xc0) - trough') + trough'    UpSwing triple (+0xd0/+0xd4/+0xd8)
past 145 deg (from dive): base = (Peak - trough') * 0.819152 + trough';
                          target = base + LinearStep(a_raw, 145, 225) * (0.8 - base)  UpSwing triple
first half of a swing entered while falling (a < 90):
                          target = LinearStep(cos a, 0, 1) * (Y.YOffsetStart (+0xb8) - trough') + trough'
                          DownSwing triple (+0xc4/+0xc8/+0xcc)
spring dt is scaled by clamp((m+0xd0 - 0.2) * 3.333, 0, 1) * 0.85 + 0.15   (slow for the first 0.5 s)
```
Not swinging: target = `cfg.StandardFollowHeight (+0x38)` (wingsuit `cfg+0x2d4`) with the UpSwing
triple, or the swing-jump hold `m+0x2b0` with the SwingJump triple (+0x1f8/+0x1fc/+0x200) while
`m+0x2ac > 0` (`m+0x2ac` counts down by dt in 0xf74650). For 2.9 s after the wingsuit deploys
(`m+0x270` reset to 0 in 0xf74650) a fixed ramp runs instead (`m+0x270 += dt / 2.9`, hard-coded
triples (-2, -20, 3) and (-1.5, -30, 2)).
`m+0x258 = Spring(m+0x258, target, &m+0x260, …)`.

Dive blend on top:
```
fovT  = clamp((FOV - 80) / 30, 0, 1)
k     = dive ? 1.3 : 0.7;   base = (1.3 - k) * fovT + k
m+0x2d4 = MoveToward(m+0x2d4, dive ? LinearStep(m+0x2d8, Dive.TimeMin, Dive.TimeMax) : 0,
                     dive ? Dive.DiveYOffsetInSpeed (+0x11c) : Dive.DiveYOffsetOutSpeed (+0x120), dt)
yDive = base + (Dive.DiveYOffsetMax (+0x118) - base) * m+0x2d4
w     = powf(clamp(PitchOf(camera forward m+0xac) * 0.7161972 - 0.125, 0, 1), 0.9)
m+0x25c (Y offset) = m+0x258 + w * (yDive - m+0x258)
```

### 3.6 Z offset (distance) and FOV tweak, 0xf76cf0

`Z = cfg+0x80` (SwingCameraZOffsetData), or `cfg+0x300` when wingsuit.
```
speed  = |v.xz| (|v| for wingsuit)
target = powf(LinearStep(speed, Z.ZOffsetSpeedMin (+0x8c), Z.ZOffsetSpeedMax (+0x90)), Z.ZOffsetSpeedBias (+0x94))
         * Z.ZOffsetBonusMax (+0x88)            (+ Wingsuit.BaseZOffsetTweak cfg+0x2d0 for wingsuit)
dive:    target = lerp(Dive.DiveZOffsetMin (+0x124), Dive.DiveZOffsetMax (+0x128),
                       LinearStep(m+0x2d8, Dive.TimeMin (+0x110), Dive.TimeMax (+0x114)))
m+0x108 & 1: target = m+0x204
if |v.xz| > 12 and (swinging or airborne after swing):
    d      = dot(normXZ(camera forward), normXZ(v))
    extra  = (1 - clamp((d + 0.8) * 1.25, 0, 1)) * clamp((|v.xz| - 12) / 14, 0, 1)
    target += 0.3 * extra                          (camera not looking along the motion -> more offset)
    w       = clamp((d + 0.7) / 0.9, 0, 1)
rising  -> Z.BlendOut triple (+0x98/+0x9c/+0xa0);  falling -> Z.BlendIn triple (+0xa4/+0xa8/+0xac)
dive    -> (Dive.ZGain +0x12c, Dive.ZDamp +0x130, falling ? Dive.SpeedIn +0x134 : SpeedOut +0x138)
m+0x1fc = Spring(m+0x1fc, target, &m+0x200, …)
```
Swing tweak (`T = cfg+0x1b8`):
```
while swinging, not from a dive: tgt = LinearStep(Ztarget, T.OffsetBaseMin (+0x1cc), T.OffsetBaseMax (+0x1d0)) * w,
                                 rate = T.OffsetOnSpeed (+0x1d4)
while swinging from a dive and m+0xd0 > 0.35: tgt = -LinearStep(angle wrapped to 0..360, 145, 225),
                                 rate = 6 when nonzero
otherwise:                       tgt = 0, rate = T.OffsetOffSpeed (+0x1d8)
m+0x214 = MoveToward(m+0x214, tgt, rate, dt)
m+0x218 = m+0x214 * T.OffsetZMax (+0x1c0)
m+0x21c = m+0x214 * T.FOVMax    (+0x1c8)
```
`m+0x280` is a separate bump of up to -0.75 driven by `m+0x27c` (ramps at dt * 0.25; started at 0
when the wingsuit deploys out of a dive, otherwise held at 1 = no bump).

Final Z written to the result block = `m+0x12c (base = follow distance) - (m+0x218 + m+0x1fc)`.
So the speed bonus and swing tweak both subtract from the base Z; whether that moves the camera
closer or farther depends on the sign convention of the follow camera's Z axis, which is not
resolved.

### 3.7 Pitch, 0xf75470

Target pitch `m+0x2f8`, current pitch `m+0x2f4`, both in degrees; default triple = SettlePitch
(`cfg+0x26c/+0x270/+0x274`). If the camera is not in follow mode (0x105e120 false) or the module was
inactive, the current pitch is re-read from the camera matrix: `deg(PitchOf(camera forward))`.
- Dive (`m+0x3e` and dive time >= `DivePitchTimeDelay (+0x144)`): target = current =
  `min(max(Min + (Max - Min) * (1 - cos(pi * LinearStep(m+0x2d8, TimeMin +0x148, TimeMax +0x14c))) * 0.5,
  previous target), Max)` with Min/Max = DivePitchTargetMin/Max (`+0x13c/+0x140`).
- Swinging, not from a dive (or `m+0x3c`): `vp = deg(PitchOf(m+0xf0))`,
  `sp = clamp((|m+0xe4 xz| - 6) / 4, 0, 1)`.
  - moving up (`vp <= 0`): `target = -powf(LinearStep(|vp|, UpAngleMin +0x230, UpAngleMax +0x234),
    UpAngleBias +0x238) * UpPitchMax (+0x22c) * sp`; triple UpPitch (`+0x23c/+0x240/+0x244`).
  - moving down: `target = powf(LinearStep(vp, DownAngleMin +0x214, DownAngleMax +0x218), DownAngleBias
    +0x21c) * DownPitchMax (+0x210) * sp`; triple DownPitch (`+0x220/+0x224/+0x228`).
- Swinging after a dive: PostDive fields (`+0x248..+0x264`) against the swing angle; triple PostDive
  (`+0x25c/+0x260/+0x264`) or hard-coded (-3, -30, 45).
- Airborne after a swing (`m+0x43`): `vp = deg(PitchOf(velocity))`;
  `target = lerp(AirbornDefaultPitch (+0x278), AirbornMaxPitch (+0x27c), LinearStep(vp, AirbornDefaultPitch,
  AirbornMaxVelPitch (+0x280)))`; when above the default it moves toward it at
  `20 * LinearStep(airTime m+0x2f0, 1, 5)` deg/s. Otherwise target = AirbornDefaultPitch.
- Wingsuit: hard-coded curves (not listed).
- `target = 0xf739a0(m, target)` (clamp, not read); `m+0x2f4 = Spring(m+0x2f4, target, &m+0x2fc, …)`
  (snaps when the `snap` argument is set).

Back in 0xf74650 (active branch): `0x10611f0(cam, m+0x2f4, blend)` sets the follow camera pitch;
`0x1061260(cam, m+0x2a0, m+0x2a4, m+0x2a8, blend)` sets three pitch-response values computed from
swing/dive time (e.g. not diving: `m+0x2a0 = -0.3 - 5.7u`, `m+0x2a4 = 10u - 70`, `m+0x2a8 = 5 + 85u`,
`u = clamp(min(camValue, m+0xcc) * 0.5, 0, 1)`). Their meaning is not resolved.

### 3.8 Roll, 0xf75c60

Target `m+0x2c0` with triple `m+0x2c8/+0x2cc/+0x2d0`, sent to the camera by
`0x9be2c0(camera, m+0x2c0, m+0x2c8, m+0x2cc, m+0x2d0)` at the end of 0xf74650. While swinging it
uses SwingCameraRollData (`cfg+0x288`) against the swing angle and the turn rate (via
MoveToward); wingsuit uses `cfg+0x330` (RollMax `+0x338`, turn speed `+0x348/+0x34c`, rate
`+0x350`, settle `+0x354`). Only partly read.

### 3.9 Result block

After the sub-updates, 0xf74650 writes 13 floats to `*(m+0x30)` (consumer not traced):

| Index | Value |
|---|---|
| 0 | FOV = `m+0x1d0 + m+0x21c` |
| 1 | `cfg.StandardPivotHeight (+0x30)` |
| 2, 3 | 0, 0 |
| 4..6, 7..9, 10..12 | the same offset three times: `(m+0x124 + m+0x2b4, m+0x128 + m+0x25c, m+0x12c - (m+0x218 + m+0x1fc))` |

`0xf73510(m, block, cfg, dt)` then blends the block toward an external camera set (a slipstream-style
override found through 0x3093c20, only when `cfg+0x384` is nonzero) with weight `m+0x284`, springing
with `cfg+0x390..+0x398` or `cfg+0x39c..+0x3a4` (inside the WingsuitData slipstream block).

## 4. Config classes

**SharedHeroConfig** (desc 0x9c2ade0, size 0x1120): `+0x120` FollowCameraUserConfig (standard),
`+0x138` ...StandardSprint, `+0x150` ...StandardFast, `+0x168` **FollowCameraUserSwing**, `+0x180`
...Wingsuit, `+0x198` ...Traversal, `+0x1b0` ...WallCrawl, `+0x1c8` ...AimMode, `+0x288`
StickConfigSwing, `+0x2e8` AimContextSwing, `+0xe28` CameraConfig (HeroCameraConfig, inline). All but
the last are 0x18-byte refs; the 64-bit asset id is at ref`+0xc`. Readers of `+0x168` not traced.

**HeroSwingConfig** (desc 0x9c445f0, 0x10a0): `+0x90` DefaultSwingCameraConfigSet, `+0xd0`
AccessibilitySwingCameraConfigSet (HeroSwingCameraConfigSet, 0x40: `+0x8` SwingCameraConfig ref,
`+0x20` SwingCameraConfigIndoor ref), `+0x110` SwingCameraConfigTest ref.

**HeroSwingCameraConfig** (desc 0x9c455b0, 0x3f8). All readers are the 0xf7xxxx functions above.

| Off | Field | Read by |
|---|---|---|
| +0x30 | StandardPivotHeight | 0xf74650 |
| +0x34 | StandardFollowDistance | 0xf77400 |
| +0x38 | StandardFollowHeight | 0xf76630 |
| +0x3c / +0x40 | PostSwingDelay / PostSwingRampTime | not traced |
| +0x48 | FOVData (0x38) | 0xf75120 |
| +0x80 | ZOffsetData (0x30) | 0xf76cf0 |
| +0xb0 | YOffsetData (0x30) | 0xf76630 |
| +0xe0 | XOffsetData (0x28) | 0xf76160 |
| +0x108 | DiveData (0xb0) | 0xf75120, 0xf76630, 0xf76cf0, 0xf75470 |
| +0x1b8 | SwingTweakData (0x28) | 0xf76cf0 |
| +0x1e0 | SwingJumpData (0x28) | 0xf76630 |
| +0x208 | PitchData (0x80) | 0xf75470 |
| +0x288 | RollData (0x40) | 0xf75c60 |
| +0x2c8 | WingsuitData (0x130) | all modules in wingsuit mode, 0xf73510 |

Nested structs (offsets relative to the struct; add the base above for the absolute offset):

- **SwingCameraFOVData**: `+0x8` FOVBase, `+0xc/+0x10` FOVBoostMin/Max, `+0x14/+0x18`
  FOVBoostSpeedMin/Max (XZ speed), `+0x1c/+0x20/+0x24` BlendUp Gain/Damp/Speed, `+0x28/+0x2c/+0x30`
  BlendDown Gain/Damp/Speed.
- **SwingCameraZOffsetData**: `+0x8` ZOffsetBonusMax, `+0xc/+0x10` ZOffsetSpeedMin/Max, `+0x14`
  ZOffsetSpeedBias (exponent), `+0x18/+0x1c/+0x20` BlendOut G/D/S, `+0x24/+0x28/+0x2c` BlendIn G/D/S.
- **SwingCameraYOffsetData**: `+0x8` YOffsetStart, `+0xc` Trough, `+0x10` Peak, `+0x14/+0x18/+0x1c`
  DownSwing G/D/S, `+0x20/+0x24/+0x28` UpSwing G/D/S.
- **SwingCameraXOffsetData**: `+0x8` Base, `+0xc` Max, `+0x10/+0x14` TurnSpeedMin/Max (deg/s),
  `+0x18` Gain, `+0x1c` Damp, `+0x20` Speed.
- **SwingCameraDiveData**: `+0x8/+0xc` DiveCameraTimeMin/Max; `+0x10` DiveYOffsetMax, `+0x14`
  InSpeed, `+0x18` OutSpeed; `+0x1c/+0x20` ZOffsetMin/Max, `+0x24` Gain, `+0x28` Damp, `+0x2c`
  SpeedIn, `+0x30` SpeedOut; `+0x34/+0x38` DivePitchTargetMin/Max, `+0x3c` TimeDelay, `+0x40/+0x44`
  TimeMin/Max, `+0x48/+0x4c/+0x50` pitch G/D/S; `+0x54` DiveFOVBoost, `+0x58` DiveFOVSpeed; `+0x60`
  DiveShakeConfig ref, `+0x78` DiveShakeSwingConfig ref, `+0x90/+0x94` ShakeTimeMin/Max,
  `+0x98/+0x9c` MagScaleMin/Max, `+0xa0/+0xa4` FreqScaleMin/Max.
  (The Y-offset code reads `+0x14` as the "in" rate while diving and `+0x18` as the "out" rate.)
- **SwingCameraSwingTweakData**: `+0x8` OffsetZMax, `+0xc` OffsetZMaxDiveScale, `+0x10` FOVMax,
  `+0x14/+0x18` OffsetBaseMin/Max, `+0x1c` OffsetOnSpeed, `+0x20` OffsetOffSpeed.
- **SwingCameraSwingJumpData**: `+0x8` YOffsetMax, `+0xc` YHoldPercent, `+0x10/+0x14`
  VertSpeedMin/Max, `+0x18/+0x1c/+0x20` Blend G/D/S.
- **SwingCameraPitchData**: `+0x8` DownPitchMax, `+0xc/+0x10` DownAngleMin/Max, `+0x14` DownAngleBias,
  `+0x18/+0x1c/+0x20` DownPitch G/D/S; `+0x24` UpPitchMax, `+0x28/+0x2c` UpAngleMin/Max, `+0x30`
  UpAngleBias, `+0x34/+0x38/+0x3c` UpPitch G/D/S; `+0x40..+0x60` PostDive (AngleMin, AngleMax,
  AngleBias, PitchDownMax, PitchUpMax, Gain, Damp, Speed, Delay); `+0x64/+0x68/+0x6c` SettlePitch
  G/D/S; `+0x70` AirbornDefaultPitch, `+0x74` AirbornMaxPitch, `+0x78` AirbornMaxVelPitch.
- **SwingCameraRollData**: `+0x8` RollMax, `+0xc/+0x10` SwingAngleMin/Max, `+0x14`
  CounterPlaneScale, `+0x18/+0x1c` TurnSpeedMin/Max, `+0x20` TurnSpeedAccel, `+0x24/+0x28/+0x2c`
  ActiveRoll G/D/S, `+0x30/+0x34/+0x38` SettleRoll G/D/S.
- **WingsuitCameraData**: `+0x8` BaseZOffsetTweak, `+0xc` WingsuitFollowHeight, `+0x10`
  XOffsetData, `+0x38` ZOffsetData, `+0x68` RollData, `+0xa8` SlipstreamData, `+0xe8`
  CustomizeFOVData, `+0xf0` WingsuitFOVData.

**FollowCameraUserConfig** (desc 0x9bef570, 0x100): `+0x30/+0x34` PitchMin/Max, `+0x38`
TargetTrackingData (CameraTargetTrackData: Track Forward/Back/Left/Up Gain and Damp at
`+0x8..+0x24`, safe zones `+0x28..+0x3c`), `+0x78` VelocityFollowData (VelocityFollowerData: `+0x8`
Enabled, `+0xc` DefaultPitch, `+0x10` SpeedTrigger, `+0x14/+0x18` LookAheadTime Linear/Angular,
`+0x20/+0x24` PostInputDelay/Ramp, `+0x28..+0x64` angle-delta and turn-speed tables, `+0x7c`
MaxYawDiff, `+0x80/+0x84` Max/MinPitch). This is the type of `FollowCameraUserSwing`; its reader is
not traced.

**HeroCameraConfig** (inline at SharedHeroConfig `+0xe28`, 0x2b0): aim contexts `+0x8..+0x170`,
shakes `+0x188..+0x260` (`+0x248` ShakePointLaunchFlight, used by point launch; `+0x260`
ShakeWebZipTrigger), `+0x278` CameraFXProxyActor, `+0x290` BaseDepthOfFieldSetup.
`0x107dad0` returns it.

## 5. Port findings (port-camera, verified by tests/camera)

Module layout: `port/include/msm2/camera_layout.h` (generated by `port/camera/gen_layout.py`). Ported
functions and their verification are listed in `docs/log/port-camera.md`.

- **Pitch reset** (0xf75470 entry): if HeroCameraManager 0x105e120 returns false (the follow camera at
  cm+0x1a8 is not the active camera, or one of the six override handles cm+0x220..+0x234 is set) or the
  module was inactive last frame (`m+0x300`), `m.pitch = NegElev(camera forward) * 57.29578` and
  `m.pitch_vel = 0`. The camera matrix used is the one copied to `m+0x8c` by 0xf74650 (HeroCameraManager
  vf 0x80), verified on 291 reset frames.
- **Pitch clamp** 0xf739a0(m, pitch): zeroes `m+0x2e4/+0x2e8`; looks up a pitch-limit volume
  (0x145e410 on the camera's position); when the camera is inside it, the pitch is clamped toward an
  atan2-derived limit and `m+0x2e4 = 1 - weight`, `m+0x2e8 = clamped pitch`. Replayed in the port.
- **StateValue** (m+0x20, setter 0x3676910): byte value, previous value (+1), flags (+2; bit 0 set on
  change, bits 1-3 choose the clock), change time (+4, f32), clock handle (+8). Clock: bit 1 0x34588b0,
  bit 2 f64 img+0xc10e6f8, bit 3 the actor clock 0x28a5340 (`(img+0xc10e6e0 - a+0x98) * a+0x90 + a+0xa0`)
  of the handle's actor, else f64 img+0xc10e6e0. The SwingCam sub-state value uses flags 0x9 (actor
  clock).
- **Z bump** (0xf76cf0 tail): `m+0x27c` runs 0 -> 1 at dt/4 after a trigger; `m+0x280 = -0.75 *
  ease(t)` with the two-parameter easing 0x3114970 (Sin/Cos families 0x3114cf0, 0x3114710).
- **Swing tweak** (0xf76cf0 tail): `m+0x214` moves toward `Ramp(Ztarget, OffsetBaseMin, OffsetBaseMax) *
  w_forward` (or `-Ramp(angle, 145, 225)` after a dive), `m+0x218 = tweak * OffsetZMax`, `m+0x21c =
  tweak * FOVMax`. `w_forward = Sat((dot(vel_xz, cam_fwd_xz) + 0.7) / 0.9)` above 12 m/s while swinging
  or jumping; the Z target also gets `+0.3 * (1 - Sat((dot + 0.8) * 1.25)) * Sat((speed - 12) / 14)`.
- **Blend** 0xf73510: only acts when the slipstream target context (asset id cfg+0x384, lookup
  0x3093c20, type 4 entry, object +0x30 current per its vf 8 / vf 0x40) exists; in the recorded swings it
  never did.
- **Base offset** sub-state: 0 standard, 1 airborne (`m+0x41`), 2 wingsuit. On a change the base
  spring restarts from the current base with triple (-0.7, -16, 1) or airborne (-1.2, -10, 2.25);
  standard/wingsuit target `(0, 0, StandardFollowDistance)`. The frame's change of the base (minus the
  target's own change) is also subtracted from X, Y and Z so the total offset does not jump.

### Airborne sub-state (sub-state 1): 0xf78a50, 0xf785d0, 0xf77ad0

BaseOffset calls 0xf78a50(m, changed, dt) every time (no-op unless `m+0x41`), then 0xf77400 (in state 1
the target comes from 0xf785d0(m, cam = m+0x8c, changed, dt)), then 0xf77ad0(m, changed, cam, dt) in
state 1 unless wall-run idle (`m+0x42`); otherwise 0xf73890 releases the aim context handle `m+0x120` and,
when wall-run idle with `m+0x1cf` set, 0x105f7f0(cm) is called; `m+0x1cf` is cleared on that path only.

- **0xf78a50 directions.** snap = changed || `!m+0x300`. Target `+0x174` = component (handle `+0x114`)
  `+0x104` (snap) or `+0x11c`, kept when any component is Inf/NaN; up `+0x15c` = component `+0x110` (same
  rule). Query 0x9bf480 at the actor position: hit -> `+0x15c = (0,1,0)`, `+0x1c4 = d >= 0 ? max(d, 2) :
  -1`; miss -> `+0x1c4 = -1`. `+0x1c8` = `+0x1c4` if > 0, else `+0x1c0` if > 0, else -1. When `+0x19c <
  1e-4`: `+0x18c = target`, `+0x198 = 0`, and in state 1 the StateValue change time restarts (0x3676990).
  `+0x1a0 = 10`. Unless snap: `+0x19c = MoveTowards(+0x19c, 1, 10, dt)`; then in state 1 with `!m+0x44`:
  `+0x18c` and `+0x168` rotated by the velocity quaternion (0x35137d0 of handle `+0x10c`), `+0x18c =
  RotateToward(+0x18c, target, &+0x198, -2, -30, pi/4, dt)`, `+0x180 = SlerpDir(+0x168, +0x18c, (1 -
  cos(pi * +0x19c)) / 2)`. All other cases: `+0x168 = +0x18c = +0x180 = target`, `+0x198 = 0`, `+0x19c = 1`.
- **0xf785d0 target.** Camera forward (row 2, or ∓row 1 when |y| > 0.98) and right (row 0) flattened to
  XZ. `neg = !(fwd.z*dir.x - fwd.x*dir.z >= 0)` with dir = `+0x180`; angle = AngleBetween(fwd, dir) in
  degrees; `side = Sat((right·dir + 1) / 2)`. Below 90 degrees `s = ease(Sat(±angle/180 + 0.5))` (minus
  when neg); from 90: `t = max((angle - 90)/70, 0)`, `s = 0.075 ease(min(t, 1))` when neg, else `1 - 0.425
  ease(powf(min(t, 1), 0.9))`, ease(x) = (1 - cos(pi x)) / 2. `+0x1a8` moves toward `max(up.y, 0)` at 2/s
  (set on a change); weight = `ease(+0x1a8) * (s - side) + side`. `base_to = Slerp(A, cam[9] < 0 ? B : C,
  Sat(|cam[9]|))` with A, B, C the air camera config vectors (0x107d200 of handle `+0x14`, +0x40 / +0x70 /
  +0xa0); `base_to.x` = lerp(-x, x, weight).
- **0xf77ad0 wall-run aim context.** Handle `+0x118` (looked up by type 0xb1f48c0 when stale): height
  `+0x1a4` = its 0xf50bd0 when its `+0x88` is clear, state 1 and state time > 1.1 dt, else 1e30; `b0 =
  Sat((max(height - actor.y, 0) - 4) / 8)`, 1 unless `+0x1ce` or when `+0x44`. Axis = XZ-normal of
  `-dir.z, dir.x`; elevation e = -NegElev(up) degrees; distance = `+0x1c8` (20 when negative). Two
  rotations of up (about the axis by 15 e/45 deg or toward the distance above 45 deg, then about Y) give a
  direction, flattened and slerped by b0; a second direction from Y rotated by the distance about the axis
  slerped with -dir tilted 5 deg. `+0x1ac` = ExpDecay toward `Sat((e - 30)/45)` at -0.6 (rising) or -1.3
  (`+0x1bc` while `+0x1cd`); aim dir = SlerpDir of the two by `+0x1ac`. Gate `+0x1cf`: set when up.y > 0.5,
  or when the yaw between up and the camera forward exceeds 45 degrees; otherwise return. Then with wt =
  `m+0x44 ? 0 : Sat((state time - 0.25) / 0.41)`: a/b/c = `((K - K b0) Sat((e-30)/45) - L) wt + M` with
  (K, L, M) = (770, 670, 800), (330, 270, 300), (840, 340, 400) (`+0x1b0` triple while `+0x1cd`). Unless
  `+0x1cc`: the live aim context (handle `+0x120`, class 0xae74760) gets 0x9ad7c0(dir) and vf 0x80(a, b,
  c); otherwise 0x105fce0(cm, &h, 0, {dir, a, b, c, 0.5, 0, 0, 0, -1, 0.5, up.y > 0.7 ? 0.5 : -1, 0x6a,
  "Aim Context Wall Run", 2}) creates one and its handle h goes to `+0x120` (the slot `&h` reuses held wt).
  The aim context is a FollowModifierTargetSettle (vtable 0x5380e18): 0x9ad7c0 writes the target direction
  (+0x60), vf 0x80 0x9ad610 calls vf 0x88 0x9ad680 (yaw acc/dec/vmax +0x104..) and vf 0x90 0x9ad6a0 (pitch
  +0x110..) with (a, b, c) (`FollowModifierTargetFacing_Retarget`).
- **Engine reads of the airborne path.** 0x9bf480(pos, &d): walks the level's volume entities of ClassInfo
  0xae76490 (list 0xc0bd340, shape byte +0x5f == 2), tests the point inside one (0x2df8f30, margin 0.5) with
  entity flag bit 0 at +0x10, and gives the volume component's +0x4c as d. 0x35137d0(obj, &q): identity unless
  the object's platform handle +0x740 resolves, then that platform's rotation (0x3534300, or 0x35342e0 under
  +0x624 / +0x21b conditions). Handle `+0x118` is the hero's WallContourProbe (docs/re/wall-probe.md); its
  0xf50bd0 is `msm2::wallprobe::wall_top`: the start height of the first column 2 tap that missed or whose
  dist fell more than hero config +0xb0 + +0xc8 below the previous one's, 1e30 when all 24 pass.
- **Port interface.** The calls whose results the rest of the update reads (0xf77ad0's live test, update and
  create, the 0xf73890 releases in BaseOffset and on deactivation, BaseOffset's 0x105f7f0, Pitch's 0x105e120
  and the post-BaseOffset `+0x120` resolve) go through `SwingCamCalls` (SwingCamWorld::calls) at the point the
  original makes them. The tests replay them (`RecordedSwingCamCalls`, tests/camera/inputs.h); the host
  answers from HostCamera's override slots (`HostCamera::swingCalls`).

### SwingCam::Update 0xf74650 itself (`SwingCam_Update`)

- Returns at once when `!m+0x300 && !active`. Hero state classes: the state from 0x36742d0 (hero +0x50)
  is tested for HeroStateSwingLocal (0xb24b850), WingsuitGlideLocal (0xb2600d0), FallLocal (0xb244fa0, dive
  byte +0x3a8); the state from 0x3674340 for HeroStateJump-derived (0xb245e90, isa 0x29ba530),
  WallRunIdle (0xb25df00) and the corner states WallRunCornerHook (0xb25d9a0) / 0xb24c040.
- Timers: `+0xd4` time in the swing state; swinging (`+0x38`) = that time > 0.2 s; `+0x3a` rising edge;
  `+0x39` (entered from a dive) latched on the rising edge from `+0x3e`. Jumping (`+0x43`, timer `+0x2f0`)
  = jump state, or not swinging with a swing time > 1e-4 (the first 0.2 s of a swing count as a jump).
  Dive (`+0x3e`, timer `+0x2d8`) = fall dive byte, external request `+0x40`, or a swing state before
  0.2 s while the previous frame was a dive. `+0xd0` signed swing time (grows while swinging, falls below
  zero after). Air flag `+0x41` = hero `+0x7d0` bit 2; wingsuit `+0x45` = request `+0x48` or bit 28.
- Wingsuit deploy (rising edge of `+0x45`): `+0x27c = prev dive ? 0 : 1`, `+0x274 = 1 - Ramp(vel.y,
  prevdive ? -30 : -40, prevdive ? -10 : -20)`, times 0.8 when not from a dive.
- While swinging: swing component +0x598 / +0x5bc, modes 0x13396f0 / 0x1339710 / 0x1339700, 0x1339460
  outputs, `+0xd8 = clamp(+0xdc, 0, 180)`. `+0x4c` actor matrix, `+0x8c` camera matrix (vf 0x80).
- Block: `[FOV, StandardPivotHeight, 0, 0, three offsets]`, each offset = base + (X, Y, -(tweak_z + Z)),
  FOV = `+0x1d0` (fov_out, the previous frame's FOV while active) + tweak FOV. It goes through the blend
  0xf73510 and is copied to `*(m+0x30)` = FollowController+0x1d8, the mode 8 block.
- Active: pitch hand-off `0x10611f0(cam, pitch)` and `0x1061260(cam, r0, r1, r2)` with (r0, r1, r2) =
  dive: blends from `(-3.75 b, -30 / b, 120 b)` to `(-3.5, -40, 90)` over `Sat((dive_time - 0.33) *
  3.03)`, b = `clamp(+0x2e0 * 0.02, 0.33, 1)`, `+0x2e0` = pitch above the camera's elevation at the dive
  start; after a dive swing (not mode 3): `(-7, -30, 120)`; otherwise with u = `Sat(min(0x105d280(cam),
  active_time) / 2)`: `(-0.3 - 5.7u, 10u - 70, 85u + 5)`. Roll hand-off 0x9be2c0(roll, gain, damp, speed)
  every call.

### FollowController::Update 0xf7ee30 (`FollowController_Update`)

- dt = (f64 img+0xc10e6e8) / (f32 img+0x9f97430) when the latter is > 0, else 0. `+0xebf` (snap) =
  argument r8b or GameLoadSystem vf17.
- Mode change (0xf7cd10 returns true): `blend_w = +0xeb4 ? 0 : 1`; block 0x170 = config (`[c+8]` +0x30,
  +0x34, +0x38, +0xd0, three 0x2ffe460 vectors at +0x40 / +0x70 / +0xa0), Z offsets times `+0xdf0` when
  handle `+0xdc8` resolves, pivot height `+= +0xdf8`; `from = +0xeb4 ? blend_raw : block 0x170`.
- Override change (0xf7d710 returns true): `out_w = 0`, `out_from = out` (had an override) or `blend`
  (new override).
- Module updates, each `(module, dt, mode == its mode && !(0x105e100(cm, 0) && !snap), snap)`; the
  module pointer `+0xdb0` comes from a 27-entry table (mode 8 -> +0x8f0). Mode 0xf uses dt = f64
  img+0xc10e700 for the rest of the update.
- Then 0xf7f790 (pivot vector, snap = `+0xebf && !+0xec0`), 0xf7e8c0 (blend), 0xf7be60 (output to the
  camera), clear `+0xebf` / `+0xec0`, tail 0xf80600 (release handle `+0xdd8` unless `+0xddc`).
- The SwingCam block therefore reaches the camera as: mode 8 block -> blend -> out (`+0xd4`) ->
  0xf7be60: `out[0]` degrees -> lens FOV, `out[1]` pivot height, `out[3]` -> camera component +0x4c,
  `out[4..12]` -> mover `off_level` / `off_neg` / `off_pos`.

### Mode selection 0xf7cd10 and mode change 0xf7da10 (`FollowController_ModeSelect`, port/camera/modesel.cpp)

Called by FollowController::Update as `(c, dt, hold)`; hold = r9b of the update (HeroCameraManager::Update passes
`cm+0x1270 > 0`, 0 in every recording). Handles `+0xdb8..` resolve to the hero's components: [0] class 0xba9e3a0,
[1] HeroMacroState, [2] HeroTransitionManager, [3] HeroWeaponManagerLocal, [4] HeroAimManager, [5]
HeroConfigManager. Macro tests are HeroMacroState vf 0x60 0x3480020 = `(+0x4c & mask) != 0`.
- Airborne latch `+0xeb9`: with the latch set, `macro(0x10003024) || (tracker 1e-4 < +0x3ec && macro(0x180000))
  || state procFlags & 8`; without it `macro(0x10001004 | (1e-4 < tracker+0x3f0) << 5)`, bit 0x1000 dropped when
  0x14543b0 (indoor). `+0xeb0` timer counts down by dt and clears `+0xebb` (which also holds the latch) at 0;
  the latch is stored only while `+0xebc`.
- Mode, unless `+0x3f0` forces one: `+0xe68` 0x1c; weapon vf 0x428(aim) 0x14; ground drag 0x16 / 0x17; macro
  0x10000 -> 3; 0x40000 -> 4 or 0xf with aim (`HeroAimManagerLocal+0x68 || macro(0x18000)`); 0x4000 -> 2; mode 8
  kept while the tracker +0x3ec test and macro 0x180000 hold; 0x180000 -> 6 + aim; aim -> 0xf; macro 4, macro
  0x1000 or (latch and mode 1) -> 8; from 2 / 3 -> 1; weapon / transition tests -> 0x1b; latch -> 8; animation
  value 0x248b72be -> 0x11 / 0x12; tracker+0x770 bit 1 -> 0x13; else 1. `pos_on` keeps the mode unless `+0xe85`
  and the mode is `pos_mode` (then it clears pos_on).
- Config: getter per mode (jump table 0xf7d6a0) on `[HeroConfigManager+0x48]`: mode 1 +0xb20, 2 / 3 +0xbc0, 4
  +0xc00, 6 / 7 +0xc80, 8 +0xc40, ... (others +0xb20). The camera volume 0x9bcef0 can force mode 9, script
  configs `+0x20` / `+0x18` / `+0x10` force 0xe / 0xd / 0xc; a null config gives mode 1 with the static config
  0x14b1f6c40 (seen once on a landing in falls_landings).
- Change when the mode or config differs, `+0xdec` != `+0xdf0` (copied: z_scale), `+0xdf4` != `+0xdf8` (copied:
  height_add) or `+0xebd`; with hold the fields are not applied. Mode change 0xf7da10: blend gain / damp / speed
  from the table at `[HeroConfigManager+0x48]+0xb00` (defaults +0x38, 0x28-byte entries {+8 from, +0xc to, +0x18
  gain, damp, speed}; exact (from, to) beats a wildcard 0), or `+0xe40..` once (`+0xe50`), or -3 / -90 / 3 without
  a table; gain and speed times `+0xe4c`, damp / (1 - (1 - e4c) / 2); `+0xe4c` = 1, `+0xdd0` = 0, `+0xdd4`
  released. The weapon mode 0x14 (aim context blender) and the volume mode 9 are not ported (abort).
Test: camera_modesel (hooks ms_a 0xf7cefc, ms_b 0xf7d102, ms_vol, ms_wpn, ms_bd, ms_be in camera.spec), and
every test that runs FollowController_Update.

### Camera stick input (FollowCameraMover 0x3345800) and HeroCameraManager vf20

- `mover+0x284` = input action 0x5404c1eb (right stick X) value, `mover+0x288` = -(action 0x2303f17d,
  right stick Y); zero when the input gate 0x33612d0 is closed; each negated when the invert-X / invert-Y
  settings (`*(img+0xc241380)` vf 0x68 / vf 0x58) are on and `mover+0x398` is set. Then 0x3489f40:
  `mover+0x29c = Atan2(x, y)`, `mover+0x298 = min(sqrt(max(x*x + y*y, 0)), 1)`; with the global
  `img+0xbb50cf9` set the angle is quantized (0x3489b70) and x, y are rebuilt as `mag * SinCos(angle)`.
  A 4-entry ring buffer of (angle, magnitude) is kept at +0x2a8 / +0x2b8.
- Action value 0x29de7d0: sum over the action's bindings of binding `+0x10` (device value after the input
  system's deadzone processing).
- **HeroCameraManager vf20 0x10595b0** returns `+0x284` of the FollowCameraMover of the active camera
  among cm+0x1a8, cm+0x1ac, cm+0x200 (else 0). Recorded: equal to `mover+0x284` after 0x3345800 on all
  4770 frames of `dev/port-swing-miles1`; full right stick gives -1 (rx = +32767) and +1 (rx = -32767).
  Swing_Steering 0x1331c40 reads it.

### Other traversal modules (ported in port/camera/controller.cpp)

- **Mode 2 WallCrawl 0xf7a640** (`ctrl+0x458`, block `mode_blocks[5]` at `+0x274`). Reads: A = the actor
  matrix translation, B = the crawl surface normal (module `+0x28` component `+0x600`,
  MoveProcessorGroundWallCrawl's); the local offsets `+0x488` / `+0x494` (through 0x3533c10 / 0x3533ae0)
  replace them when nonzero (> 1e-4). The camera matrices m1, m2 (0xf7a8ec, 0xf7a94e) are both
  HeroCameraManager vf 0x78 (0x1058fd0, the 3x3 rotation of vf16 0x1059030). Up check: the hit is read
  only when `!(B.y >= 0.75)`, from the pending query `+0x484` when it is live (0x2beead0) and done
  (0x2beeac0, Coll_GetResult), else from an immediate ray; every active update ends by issuing the next
  query 0xf7a420(A, B, 0). Segment 0xf7a420: if `|B.y| < 0.75`, n = B.xz normalised with max scaling,
  from = (A.x + 0.5 n.x, A.y, A.z + 0.5 n.z); else from = (A.x, A.y ± 0.5 by the sign of B.y, A.z);
  to = (from.x, A.y + 2, from.z). Recorded hits lie on the segment's x / z within an ulp
  (`Mode2_UpCheckSegment`, checked by ctrl_upcheck). `up = !(B.y >= 0.75) &&
  hit && hit.y - A.y < 2`; `pitch = -Atan2(m1[7], len_xz(m1[6], m1[8]))`; if `dot(b, m2 row 1) > 0 &&
  pitch > 0`, `down = Sat(min(pi/2 - acos(1), pitch) * 0.63662)`. Both are zero when `cm+0x307` or
  `+0x4be`. With `+0x4bc`, `w1` / `w2` (`+0x4ac` / `+0x4b4`) follow them with SpringStep(-1, -100, 2)
  while active and not snapping, else jump. Block = config blend(cfg_a, cfg_b, w1), `v[1] *= 1 + w2`.
  Issues probe `+0x484` and the volume query 0xf7cac0 (handle `+0xdd8`).
- **Mode 3 WallPerch 0xf7b800** (`ctrl+0x3f8`): on activation `+0x44c = perch_ok ? 1.7 : 1`, `+0x450 =
  0`, `+0x454 = !perch_ok` (perch_ok from 0xf7b830); then the volume query 0xf7cac0 at 0xf7b86f's
  position.
- **Mode 6/7 Beam 0xf71640** (`ctrl+0x4c0`, block `mode_blocks[6]` at `+0x2a8`). Direction 0xf71740:
  angle = AngleBetween(`+0x540`, target) in degrees; snap when inactive, > 135 (also resets the side) or
  < 0.1, else ProfileStep(0, angle, `+0x57c`, 1080, 540, 900, dt, 0) degrees about the normalized cross
  product. Side 0xf71e50: side / sign springs SpringStep(-1.85, -9, 45) and ProfileStep(50, 18, 20);
  scale `+0x5a0` = sign * side multiplies block v4, v10, v7.
- **Pivot mode 5** (0xf7f790): pivot = (transform point `+0xe18` - camera position) in the camera's
  inverse rotation, `(d.y*inv.r1 + d.x*inv.r0) + d.z*inv.r2` per component.
- Modes 0xb (0xf798d0), 0xf (0xf71040), 0x18 (0xf791c0), 0x19 (0xf722c0), 0x1a (0xf72ab0), 0x1b
  (0xf73340) are not ported; the tests count their frames as unported mismatches.

### Recenter (FollowCameraMover 0x3347250)

Called first by the mover step 0x3345550; returns false when the request `mover+0x24c` is zero or the
source config `mover+0x50` is null. Otherwise: local = request in the basis `+0x210` (rows dotted, `(r.y*b.y
+ r.x*b.x) + r.z*b.z`), yaw target = Atan2(lx, lz), pitch target = -Atan2(ly, len(lx, lz)) (max-scaled
length); `+0x2cc` / `+0x2d0` step toward them with AngleProfileStep (velocities `+0x2d4` / `+0x2d8`, acc
/ dec / vmax = ForceLookSettings SpeedAccel `+0xc4` / SpeedDecel `+0xc8` / SpeedMax `+0xc0` of the
source config, degrees). The request clears when both remaining differences, wrapped by `d - floor(d /
2pi + 0.5) * 2pi`, are <= 2^-23. Then vf 0xb0 (rotation 0x33433e0) and true: the step does nothing else.

### Wingsuit glide branches of the swing module

X offset and roll while in wingsuit mode and not swinging read the glide component (hook `0xf763c8`:
velocity `+0x530`, turn `+0x560`, `+0x774`, state `+0x770`). X: k = Sat((speed - 10) * 0.1), target =
k * sign(turn) * Ramp(|turn|) * XOffsetMax; with `+0x774 < 0.6` in states 1 / 2 it blends toward ∓0.65
by Ramp(`+0x774`, 0.25, 0.6) and scales the spring by s = 5 - 4l. Roll: MoveTowards(`+0x2c4`, turn,
TurnSpeedAccel), roll = ±RollMax * ramp; with `+0x774 < 0.8` in states 1 / 2, r = 1 - Ramp(`+0x774`,
0.3, 0.8) replaces the ramp when larger (sign + in state 1).

### TargetFacing target type 8 (0x9ae260 case 0x9aedc1, direction 0x9ad8a0)

Plain FollowModifierTargetFacing components (vtable 0x5380c48) come from level actors
(FollowModifierTargetFacingPrius: VectorMode, TargetVector, TargetActorHandle, TargetLocationIndex, ...;
VectorMode names kWorld, kTargetRelative, kActorPos, kActorBSphere, kActorRelative, kActorLocationIndex).
Type 8 reads the location index as a bone, so it is kActorLocationIndex; types 4 / 5 share the actor path
(5 = bounding sphere) and 7 rotates `+0x60` by the actor matrix (kActorRelative). Type 8 aims at a bone of
an entity. The handle
`+0x54` resolves through 0x28a8970; with no entity or bone `+0x5c` < 0 the component sets `+0x1bc`
(removed after the move step) and the weight stays 1. Otherwise, with P = bone position (0x36b0b70) and O
= matrix of the object `[[+0x10]]` (0xa019980 when null):
- offset = `+0x60`; when `+0xd8` > 0 and `+0xd4` > 0 it is lerped toward `+0x6c` by
  1 - LinearStep(|O.r3 - P|, `+0xd4`, `+0xd8`) (written as `(near - far) * t + far`).
- with `+0x1be` the offset is rotated by BasisFromDirPos(P, Normalize(P.x - C.x, 0, P.z - C.z), up), C =
  the context pivot (ctx+0x38); O.r2 (x, z) replaces the horizontal direction when it is shorter than 0.001.
- target `+0xc8` = offset + P; direction `+0xbc` = 0x9ad8a0(target); weight = LinearStep(|C - target|,
  `+0xdc`, `+0xe0`) when `+0xe0` > 0.

0x9ad8a0: D = target - C with D.y scaled by LinearStep(|D.y|, `+0x1a0`, `+0x1a4`). The camera offset
(ctx+0x2c) is taken into O's frame (inverse of O's 3x3), u = its (x, y), L = |u|. W = u rescaled to length
L * LinearStep(|D|, max(L - 0.25, 0), L + 0.25) (0 when L < 1e-4). Yaw = asinf(-W.x / |D.xz|), pitch =
asinf(W.y / |D - axis * dot|) about the horizontal axis normalize(D.z, 0, -D.x) (each 0 below 0.001, the
ratio clamped to ±1 by min with the length); result = D rotated by the pitch quaternion, then by the yaw
quaternion about (0, 1, 0). With `+0x1c3` the result is used only if it points along D and D minus its
component along the context up (ctx+0x14) is longer than L + 1e-4; else D. asinf is the CRT import
0x506fcb3 (Wine: musl).

The move step 0x9af8d0 gives the types 3-5 and 8 a ProfileStep end speed, once per frame (`+0x134` vs the
frame counter 0xc10e6f4): v = wrap(target - ((off - off_prev) + prev)) / (float)dt (dt = f64 0xc10e6e8, v
= 0 below 1e-4; prev = the target when `+0x124` / `+0x128` is 1e30), stored in `+0x12c` / `+0x130` when
`+0x138` is set (else 0); prev = target.

### FollowController late update 0xf7f6d0 and the perch late update 0xf7ab40

The mover offset step 0x33435d0 (vf 0xc0 of the position chain, so in both FrameA with dt 0.001 and FrameB
with the frame dt) starts by resolving the hero's HeroCameraManager (player object 0x2db88b0 of the mover's
actor, index `+0x3ac` into global 0xc2206c0 `+0x150`, component 0xc2211e0) and calling its vf31 0x1059b20
= 0xf7f6d0(cm+0x3a8, dt). That reads the camera object's vf 0x80 and vf 0x120 matrices and the pivot
0xf7c1c0, and in mode 3 (module `+0x3f8`) or 5 (`+0xd00`) calls the module's vf 0x10 (dt, &vf80, &vf120,
&pivot, block ctrl+0x170), then Blend(dt 0, no snap) and Output 0xf7be60. Other modes do nothing. So in
perch the mover offsets and lens FOV of a frame come from this second Blend / Output, inside the mover pass.

0xf7ab40 (AimContextWallPerch, vtable 0x54293f8, slot 2):
- Perch frame: BasisFromDirPos(A, B, (0,1,0)) with A = 0x3536b80(module `+0x30`) and B = 0x3536740(module
  `+0x24`) of the entity at `+0x20`. The vf 0x80 row 2 in that frame: yaw = atan2(x, z), pitch = atan2(y,
  |xz|) in degrees.
- 0xf7bbf0 resolves an actor; with its AnimControllerComponent (0xba9e3a0): side `+0x50` flips to 0 when
  yaw < -55 and to 1 when yaw > 55 (then `+0x4c` = |yaw| > 145 ? 1 : 0, `+0x48` = 0). The pitch range (> 45,
  > 0, > -45, else) picks two clip ids (5 pairs, by side) for 0xf7b490, which samples the animation
  controller (0x28ce180, EntityRegistry 0xba9da60, 0x28d79e0, 0x28cc150) and returns an offset in the camera
  frame; direction = Slerp(first, second, sat((pitch - lower bound) / 45)). Without it: (0, 0, 1).
- `+0x4c` = SpringStep(`+0x4c`, 1, `+0x48`, -4, -10, 3.66), 1 above 0.995. First update (`+0x5e`, set by
  the constructor) or weight 1: `+0x3c` = direction, weight 1. Else direction = Slerp(`+0x3c`, direction,
  weight).
- `+0x54` springs to 1.7 (-3, -12, 2.5) while the actor at `+0x18` has `+0x68` == 0, else to 1 (-4, -10,
  3.66); its velocity `+0x58` is zeroed when that choice (`+0x5c`) changes.
- Block ctrl+0x170 floats 4-12 = three copies of (`+0x54` * dir.x, dir.y, `+0x54` * dir.z).

## 5a. Host camera (gta/plugin/src/msm2host/camera.{h,cpp}, camera-port, 2026-10-01)

`msm2host::HostCamera` runs the port in MSM2's order with the engine behind a `CameraWorld`. It owns the
FollowController, the mover, the camera matrix, the lens FOV, the collision component, the Follower modifier
and the applied camera settings. `tests/camhost/camera_host` drives it in a closed loop over a recording
(state carried from call to call, engine reads replayed). It prints, per field, the words it had to copy in
from the recording before a call: those are the writes the host does not make yet.

Order per frame: `update()` = mover stick config choice 0x1062c30, settings choice 0x1062ef0, then
FollowController::Update 0xf7ee30 (Output 0xf7be60 runs inside it); then `targetUpdate()` (the camera's
CameraTargetBlender, batch 0x3333460), `frameA()` (0x9999c0) and `frameB()` (0x999a50). CameraEnter 0x105ea30
(HeroStateSwingLocal_OnEnter) = `enter()`: FollowController::Update (xmm1 = 0.001 is not read), then the
settings choice; the caller then sets cm+0x80 = 1, cm+0x84 = 2.

Perched start (Seed::perch, every Peter opening, claude-perchcam 2026-10-05): MSM2's level starts on the perch, so
the host's camera is not placed from GTA's: `GtaCameraWorld::atHero` (the tuning snapshot with the target at the
perched hero) with SwingCam's init 0xf74020 (`SwingCam_Init`: the snapshot holds a swing's pitch state, a level
start the init's), FollowController::Update with snap (mode 6, the perch config: lens 62, the perch outer limits) and
`activateFirst()`, the camera-system activation with no previous camera (FollowCameraMover_Activate: behind the
hero's forward at the Follower's default pitch, 10 deg, then the snap); no blend node. On dev/peter_slingshot the
row-0 lens / override angle and the perch gather's outer limits are then MSM2's until the camera's mode-8 switch,
and the camera is along the hero as MSM2's. Residual: MSM2's perched camera turns slowly while its mover yaw and
pitch stay put (TM camera forward vs the hero -0.039 deg at row 0, -0.107 at 112; pitch -10.035 -> -10.049; eye
offset 0.9843 -> 0.9887), from before the recording starts; the host's stays at the activation pose.

HeroCameraManager API on the Follower of cm+0x1a8 (port/camera/follower_api.cpp; each does nothing without a
Follower; 0x1060870 acts on cm+0x1ac too):

| Wrapper | Follower method | Effect |
|---|---|---|
| 0x10611f0 | 0x9abda0 | pitch override +0x468, owner +0x478 |
| 0x1061260 | 0x9abdb0 | speed / accel / decel overrides +0x46c..0x474, when owner is 0 or matches |
| 0x105c440 | 0x9abac0 | the four overrides = 1e30, owner = 0, when owner is 0 or matches |
| 0x105f7f0 | 0x9abc80 | input_time = game time 0x14c10e6e0 |
| 0x1061950 | 0x9abde0 | input_time = 0 |
| 0x105d280 | 0x9abb60 | max(max(t - input_time, 0) - post_input_delay, 0) |
| 0x105e120 | 0x9abb90 | false unless cm+0x1a8 is the active camera and no override camera (cm+0x220..) is live; then true without a Follower, else 0x105d280 >= 1e-4 |
| 0x1060cd0 | 0x9abca0 | roll_src +0x44c, roll_gain +0x458 |
| 0x1060870 | 0x9abcc0 | disable reasons +0x506..0x509, enabled +0x505; reset zeroes tf yaw/pitch acc and sets input_time |

SwingCam's calls, in order: the sub-updates (Pitch reads 0x105e120), 0x1061950 at dive start, 0x105d280,
then 0x10611f0 + 0x1061260 (pitch and response, owner = global 0x14b1f6c24) or 0x105c440 + 0x105f7f0 on
deactivation, then 0x9be2c0 (roll target into CameraRollEffect 0xae76390 +0x4c..+0x5c). Output's 0x9bd8a0
sends out.v[3] to CameraPitchEffect 0xae76290. The two effects change the rendered matrix (section 5b;
port/camera/effects.cpp, hosted in HostCamera: applyRoll / applyPitch / removeRoll / removePitch).

Camera settings. `FollowCameraUserConfig` assets (0x100 bytes, `camera_config.h`): PitchMin / PitchMax
(deg), TargetTrackingData (CameraTargetTrackData 0x40), VelocityFollowData (VelocityFollowerData 0x88).
0x105def0(cm, asset) applies one:
- cm+0x1318 = asset ID;
- target tracking part into the CameraTargetBlender (0x3333540);
- Follower part (0x9884b0): with Enabled, 0x9ab960 copies it into the Follower and creates the Follower
  first if the camera has none ("Follow Camera Follower"); without Enabled it removes the Follower. This
  explains the Follower replacements seen in abilities_ground and zip_wall;
- mover pitch_min / pitch_max (+0x2dc / +0x2e0) = PitchMin / PitchMax in radians, or the overrides at
  cm+0x12d4 / +0x12d8 when they are not 1e30.

0x1062ef0 chooses the asset (references at [[cm+0x78]+0x80]+0x48):
- component flag [[cm+0x78]+0x120]+0x68 → +0x240;
- otherwise hero wingsuit flag (+0x7d0 bit 28) → +0x1e0;
- otherwise mode 8 → +0x1c0 (camera_SwingFollowUser_Follow) while the object at 0x14b223c48 is a
  HeroStateSwing, else +0x200 (camera_TraversalAirborne_Follow);
- otherwise mode 2 → +0x220;
- otherwise 0x107d9e0: +0x260 with query 0x3603cd0(0xb6c9270, 0x6c), +0x160 with cm+0x3a0, else +0x140
  (HeroFollowCamConfig).

The chosen asset goes to cm+0x398. When it changes, it is applied unless an override slot (cm+0x2c0..0x2d0,
the highest non-null wins) is set. Slots are set through 0x1061440 and cleared through 0x105c520. Slot 1 holds
the camera config volumes (0x1066f40, also in HeroCameraManager::Update); HeroStateSurfBase 0x137e030
uses another. No slot was used in the test set. Because the choice runs before FollowController::Update, the
mode it reads is the one of the previous frame. In high_swings the airborne asset follows each release by a
frame, and the swing asset takes over at CameraEnter.

The camera reset 0x105f0e0 (25 call sites: hero states, teleports):
- nothing when the override camera cm+0x200 is the camera system's active camera;
- cm+0x1303 = 0;
- when cm+0x1a8 is not the active camera: FollowController::Update (snap when the blend speed is 0, dt 0.01),
  camera-system blend, blender 0x33336f0, mover 0x995030;
- then always: 0x105def0 with the settings in force (highest slot cm+0x2d0..0x2c0, else cm+0x398), the mover
  reset 0x99a5c0(mover, 1), and the mover stick config choice 0x1062c30. 0x99a5c0 runs the mover's vf 0xf0
  0x999f60 (LookCameraMover::vf30 0x3343d60, follower+0x4fc = time + 0.001, vf 0x98 of the follower and
  every modifier) only while mover+0x3d0 is clear, then sets it; it is 1 on every recorded frame.
The host has the active-camera case as `HostCamera::reset` (it throws if mover+0x3d0 is clear) and the other
case as `HostCamera::resetInactive(snap)` (FollowController::Update returning to 0x105f219, then reset; snap =
0x29838f0 of the camera component is 0). resetInactive leaves out 0x33336f0, which copies blender +0x6c / +0x88
/ +0x9c / ... from the cm+0x1ac camera's blender when that camera exists (the cm+0x1ac branch is not ported;
testset air_tricks: 2 such writes after its combat camera, synced by camera_host). In set3
the only caller is Hero::HeroStateScaledAnimToLedge, from its camera callback (StateUpdateCameraCallbackEvent,
dispatched by HeroCameraManager::Update through 0x29ba890 before the stick config choice), on every frame of
the ledge pull-up (23 frames).

Mover stick config choice 0x1062c30 (HeroCameraManager::Update before the settings choice, and the reset),
when cm+0x1a8 is the current camera. The configs are CameraStickConfig refs at [[cm+0x78]+0x80]+0x48:
- [[cm+0x78]+0x128]+0x68 set: +0x340 when [[cm+0x78]+0xa8] vf 0x60(0x10000), else +0x320 when the hero's
  component 0xae8e5a0 has +0x48 set, else +0x2e0;
- otherwise mode 8 → +0x360; cm+0x1303 → +0x2a0; cm+0x3a0 → +0x380; else +0x280.
A different choice goes to the mover through 0x3346f60 (+0x50 config, +0x58 asset handle, +0x60 listener).
The step refreshes the stick config copy from mover vf 0x58 0x3344290 (an override component's config) or
+0x50. Port: `MoverConfig_Select`; the host keeps the choice (`stickConfig()`) and hands it to the step.
The cm+0x1ac camera branch (0x107dfd0, 0x107e000, 0x107dfb0) is not ported. Hook mv_sel (0x1062dc8) dumps
the inputs; the vf 0x60 flag and the component test are not dumped, so the test derives them from the
game's choice when +0x68 is set.

The camera cut 0x105bf70(cm, blend time xmm1, direction r8, r9b) is called by hero states (0x104b8f0,
0x104c100 twice, 0x1206b20, 0x1206d60, 0x13e3110, 0x13e38e0). When cm is the camera system's active camera,
it runs FollowController::Update with snap and dt 0.01, then the camera-system blend (0x29873f0, 0x35df670).
Otherwise it writes the direction to component+0x234 and calls the reset 0x105f0e0. The host has the first
case as `HostCamera::cut` and `cutPush` (hook cam_cut; zip_wall's 8 restarts in dev/camera-set2 are these calls).

The cut's camera-system blend (port/camera/blend.cpp, activate.cpp; host `HostCamera::cutPush` / `systemUpdate`):
- Descriptor (0x80 bytes, init 0x2984ae0): +0x40 type 0, +0x48 direction, +0x54 blend time, +0x5c / +0x60 ease
  shapes 0.2 / 0.2, +0x64 byte, +0x68, +0x6c distance limit (type 1), +0x70 flags (init bit 0). The cut sets
  +0x48 = direction, +0x54 = time, flags |= 0x2180 (| 0x20 with r9b), 0x29873f0(desc, 1) sets bit 0 again, and
  with cm+0x1270 a second 0x29873f0 call after time = 0. 0x35df670 sets bit 0 when bit 8 is set.
- 0x2986790 (system 0x9efee10, layer, index, desc) pushes a blend node (pool param_1[1], stride 0x170) on top of
  the layer's node: +0x148 from = a copy of the previous top node (its matrices +0xc / +0x4c, lens +0xcc..+0xf0,
  +0xfc block), +0x150 to = the new camera's node, +0x158 elapsed 0, +0x15c duration = desc +0x54, +0x160 type,
  +0x164 flags, +0x168 / +0x16c = desc +0x5c / +0x60 times 5. Before that the new camera's mover gets vf12
  0x3344360(mover, previous camera, desc).
- Blend update 0x2987f60(system, node, layer, parent): elapsed += node +0xf4 (dt); t = elapsed / duration clamped
  to [0, 1] (1 when duration <= 1e-4); w = Ease 0x3114970(t, +0x168, +0x16c) (1, 1 by default). Flag 4: the from
  matrix follows vf 0x98 / 0xa0 / 0x58 of the object node vf 0x10 returns; flag 0x20: its translation adds that
  object's vf 0x88 vector (flag 0x40 becomes 0x20 once dt > 1e-4); flag 0x10000: from translation += dt * from
  +0xdc. Then the node matrix = 0x311b520(from, to, w) (MatSlerp of the rotations with Sat(w), translation lerp by
  w), or, when the forwards (+0x1c rows) are >= 3.04159 rad apart, a rotation by w * pi about an axis
  (0x311c170) first; lens +0xcc..+0xf0 lerped by w, +0xfc by 0x2d40a60. At w = 1 the to node replaces the blend.
- vf12 with the cut's flags (bit 0, bit 13, no look-at point): yaw +0x2cc / pitch +0x2d0 from the forward of the
  system's current matrix 0x2985240(system, 0, 0, 1) in the mover basis +0x210 (|fwd.y| > 0.995 goes through the
  up and a quaternion), +0x2d4 / +0x2d8 from the previous camera's component 0xc200760, mover reset vf 0xf0,
  then rotation vf 0xb0 and the snapped position chain vf 0xb8(target, 0, 1, 1).
- dev/camera-cut1 (crawl Enter, desc flags 0x2181, time 0.5333): the push copies the top node as it was after the
  previous frame's update (+0xc == +0x4c), so the shown view does not move on the push frame; the to node holds the
  camera after the activation (1.6 m from the from node); the node's view then eases to it over the blend time
  (largest eye step 0.103 m). A blend node's +0x4c is its +0xc of the previous update.
- Oracles against the exe: camera_blend_oracle (0x2987f60, 1,000,000 cases), camera_activate_oracle (0x999960,
  300,000 cases), 0 mismatches.
- Open: the class of the node's vf 0x10 object (flag 0x20's vector, cuts with r9b = 1; the crawl Enter's is 0).

### Collision query (CameraCollisionLine vf 0x58 0x334bcd0, port/camera/collision.cpp)

CameraCollision_Update 0x3349f90 asks vf 0x60 0x334a440 (`CollisionQuery` in the port) for the target distance
(d2) and the hard limit (d1) along mv.off_world from mv.pivot, margin = component radius (+0x48), hits nearer
than mv.coll_f364 ignored. vf 0x60 builds the filter (layer 0xb, flags 0x20, the actor's collision group +0x78,
the hero actor and its rigid body ignored) and calls vf 0x58 once. When 0x35357e0 finds the actor's moving
platform, the first call also ignores the platform's collision set (0x334a9f0 fills component+0x80), and a
second call with the filter's include bit (+0x14 bit 0) hits only that set, from `from` - vf 0x98 of the camera
target (ctb_o, the offset the blender adds to its position: CameraTarget 0x2983fe0 returns zero, CameraTargetManual
0x985ff0 its +0xb8; equal to the two cq_line starts' difference in point_launch); d2 / d1 are the minimum of the two and the clamp reads the second call's line (both write the
component's). Recorded in point_launch (90 two-query calls); the GTA host has no platform input yet and makes one call. vf 0x58 (`CameraCollisionLine_Query`), with sphere sweeps 0x2c00950 (`CollisionSweeps`; a null result
means no hits):
- dist = |dir| (RobustLength); a = b = dist; samples n = 0, first = 1, lim = 2; return unless +0x74.
- near = from + dir set to length r_target (+0xb0); sweep near -> from + dir with r_target: each hit's distance d
  along the normalized dir (projection from `from`); a = min(a, max(d - margin, 0)). Hits with flag bit 6 (soft)
  add an entry sample min(max(d - margin, 0) / dist, 1) and only count within 0.35 of the end.
- Reverse sweep with r_target: soft hits add exit samples min((d + margin) / dist, 1).
- Only if the first sweep returned a result: sweep with r_limit (+0xb4) for b, soft hits again only near the end.
- 0x334c7d0: sort the samples, drop the ones nested inside another entry / exit pair, first = first entry, lim =
  last exit (read by vf 0x68 0x334c4c0, `CollisionLine_Clamp`).
Test: camera_collquery (hooks cq_line, cq_sweep, cq_n, cq_pos, cq_flags; a and b come from coll_query because the
query reuses its stack argument slots once a sweep hits). The GTA host runs it on GTA sphere sweeps
(`msm2host::WorldCollisionQuery`).

### CameraTargetBlender (port/camera/target_blender.cpp, `camera_target.h`)

Camera2::CameraTargetBlender (ClassInfo 0xc1fe940, 0x130 bytes, ctor 0x33336b0) smooths the camera target
position. The getter 0x3333780(out, actor) returns blender+0x48. Without a blender it uses the Camera
component's target (vf 0x50), then the actor position. The batch 0x3333460 calls the update
0x33343f0(b, out, target, hold_req) per blender. The target is the CameraTarget component (ClassInfo
0xbae3290, Camera+0x88) with vfuncs 0x50 position, 0x58 matrix, 0x60 up, 0x68 velocity, 0x98 offset.
- Settings 0x3333540(b, TargetTrackingData, snap) copies the CameraTargetTrackData gains and safe zones;
  with snap the current up / forward gains jump to the new values, otherwise they ease towards them.
- Update 0x33343f0: with no hold request, no snap / hold flag and no debug flag, it eases the up gains
  (ExpDecay rate -4) and forward gains (-2.5) and runs the tracking step 0x3334c70. Otherwise it puts the
  position on the target (plus the hold offset in target space), optionally setting the axis velocities
  from that jump. Then catch-up, hold-offset decay (MoveTowardsV) and lead interpolation.
- Tracking step 0x3334c70: adds the target offset, splits the lag (target minus position) into up, forward
  and left parts in the actor frame, applies the left-angle and forward-distance safe zones (Hermite blend
  0x3114bd0), springs each part (SpringStep, signed per-axis or by length), lets the up lag follow a falling
  target after fall_delay, and writes position, delta and to_target.
Test: tests/camera/camera_target (hooks ctb_update plus the mid-function reads ctb_dt, ctb_p, ctb_m,
ctb_v, ctb_o, ctb_m2, ctb_v2, ctb_vel in camera.spec).
The host owns the camera actor's blender (`HostCamera::blender()`): `targetUpdate()` runs the update with the
host's camera matrix as the owner transform and the world's CameraTarget reads, and the mover pivots on its
position in the frame of the target matrix. Hero states' setters (swing UpdateMotion's 0x3333e10, ...) go to
`blender()`; camera_host replays them from the ctb_s_* hooks.

Remaining external writes (camera_host on the 01:36 set) cover:
- controller: swingcam vel_ovr, eb0 / eb8, +0x3e8 / +0x3f0, pivot / position fields, and SwingCam z / jump
  hold / aim / pitch overrides set by hero states;
- mover: +0x50 / +0x58 / +0x60 (the host chooses the config, but these hold engine addresses and handles);
- collision dt / limits;
- Follower input_time from other 0x105f7f0 callers.

## 5b. GTA camera world (gta/plugin/src/msm2host/camera_world.{h,cpp}, camera-port, 2026-10-01)

`msm2host::GtaCameraWorld` is the `CameraWorld` for GTA: it answers every engine read of the host camera from a
`CameraHero` (what the camera reads of the hero each frame, in MSM2 space), the tuning file
`data/gta/tuning/camera.tct5` (made by `tests/camhost/camera_tuning` from dev/camera-set7, dev/camera-set8,
testset.1002-1507/web_wings, which has the wingsuit settings asset, point_launch (also mode 7's block config) and
dev/camera-sling1 (the slingshot camera asset)):
settings assets, stick configs, curves, block configs,
blend table) and GTA sphere sweeps (`CollisionSweeps`). camera_host runs every session twice: the recorded
world, then the GTA world on the calls of the hosted states (macro 0, 0x20, 0x40, 0x1000, 0x2000, 0x2020, and
the glide 0x10000000 without an updraft), with `CameraHero` built from recorded hero values only.

What the hero values are in MSM2:
- Camera target matrix (`HostCamera::target`): HeroCameraManager vf 0x120 0x1059a40 returns the matrix of the
  CameraTargetManual component (ClassInfo 0xae71c80, handle cm+0x1bc set in 0x1057dc0) through its vf 0x58
  0x985f70 (+0x78). 0x1064220 (5d) writes it inside HeroCameraManager::Update: in camera-set7 the Output pivot
  (`fc_pivot_m`) equals from + (out - from) w + offset of the same update's post-state on 3454 of 3491 updates.
  The pivot blend's camera and the CameraTarget reads see the same matrix. (0x1486c00 writes a CameraTargetManual
  of the hero actor from the joint `pitch_pivot`, 0x2b15dc0 times the actor; that is not the matrix the camera
  reads.)
- Actor matrix (`CameraHero::actor`): SwingCam's actor_mat (0xf74c1a, `[[0x28a8970(&m.h_actor)]]`) is the hero
  actor transform after the hero update (1720 / 1720 against the next hero_update's pre transform).
- Settings choice swing flag (`CameraHero::settingsSwing`): 0x14b223c48 is the current state's class, written
  only by HeroTransitionManager vf12 0x1102720 (0x3674340 vf 0x48), once per frame before the camera update.
  CameraEnter runs at the swing entry before that write, so its settings choice sees the state the hero left
  (12 / 12 enters in camera-set7 choose the airborne asset, then the update chooses the swing asset).
- Pivot follow vectors (`CameraHero::move`): the hero movement component (type 0xc22b320) +0x2d4 (frame
  displacement), +0x3c4, +0x304. Pivot q is identity and target (0, 1, 0) in the hosted states. After the
  hero update MSM2's MoverStandard holds these frame-relative (+0x2d4 = the frame's displacement), not as world
  positions. In the hosted states of the 20-session set +0x304 is always 0 and +0x3c4 is 0 except in the Jump
  out of HeroStateWallCrawlToJump (low_swings, 15 frames: +0x3c4 = (0, -0.003, 0)); zeroing them there gives
  15 gta_ctrl mismatches, elsewhere none.
- Glide (`CameraHero::glideState`, `glide`): the HeroStateWingsuitGlideLocal object (0xb2600d0), read only in
  wingsuit mode (macro bit 28) while not swinging: the X offset and roll read +0x530 / +0x560 / +0x770 / +0x774
  (hook swx_glide); SwingCam copies +0x5e8 and 0x1442db0 into the module in the glide state. 0x1442db0 is
  (+0x5f0 > 1e-4) && the updraft handle +0x5d0 resolves && its +0x94: false in GTA, which has no updrafts. The
  settings choice takes the wingsuit asset (+0x1e0). camera_host GTA pass on the 20-session set: 1,888 glide
  updates hosted (web_wings 1,236, peter_zip_wings 652), all checkers 0 mismatches.
- Landing flag (`CameraHero::landing`): procFlags bit 3 of the hero's state, which the ported fall processor
  sets (`FallUpdate`, port/state/fall_proc.cpp) for the states the air driver runs (type 2 at once, type 1 after 1.5
  s and types 0xb / 0xc while the landing predictor's time to land exceeds 1 s); the host reads it from the air
  driver's processor (`AirDriver::procFlags`). It sets the airborne latch +0xeb9, so a high jump or fall goes to
  mode 8 and SwingCam's pitch (dev/peter_slingshot: latch at 143 when the predicted landing passes 2 s).
- Jump latch hold: HeroStateJumpLocal OnEnter 0x12e82d0 calls 0xf3d150(actor, type, cm+0x1263) and on true 0xf7dea0
  (cm+0x3a8, 1): +0xebb = 1, +0xeb0 = -1, so the mode selection keeps the latch with no countdown until a state change
  (HeroCameraManager vf34 0x1058d10: with +0xebb and +0xeb0 < 0, 0xf7dec0(0.001) releases it the next update).
  0xf3d150: types 6, 7, 0x13 true; 0x11, 0x12, 0x3a, 0x3b !indoor (0x14543b0); else the held byte
  (`msm2::state::JumpCameraLatch`). dev/peter_jump_zips: zip 1's swing jump (type 0x12) at 117.
- Time scale (`CameraHero::timeScale`): img+0x9f97430, MSM2's slow motion at ability starts (FollowController
  dt = clock / scale). The GTA host runs at 1.
- Mode 1 block target (`g.m1_target`): the mode 1 module's component is the HeroTraversalTracker (ClassInfo
  0xb1f3990); the target is the charge jump charge +0x2fc while +0x76e bit 0 is set (Tracker_UpdateChargeJump
  0xf34cb0), else 0.
- Collision on (`CameraHero::collision`): the hero camera's CameraCollisionBase +0x74 (constructor 0x3349e70
  sets 1; setter 0x334af70 through 0x105f890(cm, on), on the camera of cm+0x1b8). Only HeroStateSprintMount
  calls it: vf11 0x1318650 clears it, vf13 0x1319690 sets it. While clear, the line query vf 0x58 returns
  before any sweep (testset.new air_tricks frames 6499-6525). The GTA host leaves it on.
- Target turn (`CameraHero::targetTurn`): CameraTargetManual vf 0xa0 0x986010 returns its quaternion +0xc4
  (identity from the constructor 0x985ea0); the mover multiplies its basis by it once per frame (0x3345320 /
  0x3347190, hook upd_q). Non-identity in 3 of the 20 test-set sessions (abilities_ground 335 frames, up to
  0.0076 per axis; falls_landings 314; point_launch 41). The writer is not found (no direct store to +0xc4 in
  the CameraTargetManual users 0x1057dc0 / 0x1484820 / 0x1486c00 / 0x1487010). The GTA host leaves it identity.

GTA pass frames that are not hosted (recorded world, checks counted apart): override cameras from callers other
than WebZip's re-aim (0x1395284), from the cm_ovr_ctx call to the end of the TargetSettle run that follows it;
frames with a Camera2::CombatCameraMover (vtable 0x5380020) step; frames where the camera blender's target is
another object (ctb_o nonzero). The WebZip re-aim is hosted: the pass creates the host's slot with
`settleSlot(slot, desc)` from the recorded description. A write from another caller replaces the slot's
modifier in MSM2 (0x105fa00 removes it first), so the pass calls `HostCamera::foreignOverride(slot)`, which
drops the host's slot unless the write is refused (low_swings: a zip re-aim at 4869 replaced at 4896). camera_host
on the 09:5x test set (20 sessions): both passes 0 mismatches (GTA pass: ctrl 48,084, b_mods 50,176, b_coll
343,467, fx 424,913 checks).

Override cameras. 0x1060630(cm, out, slot, desc) adds a FollowModifierTargetFacing (0xae74670) to the camera
actor and stores its handle in cm+0x220 + 4 * slot; 0x1060ae0 does the same for slot 0. While any of the six
slots is live, 0x105e120 (follow_active) is false. In camera-set7 slot 0 holds a new handle for 30 to 50 frames
at a time, 17 times, during swings; the known callers (weapon aim blender 0xf7da10 / 0xf80670, takedown
0x8bcd80, AimContextTargetedDash 0xf79200, animated combat cam 0x103b620 / 0x103bb90, web tunnel 0x138eba0)
do not explain these. Hooks cm_ovr_tf / cm_ovr (stack dumps) are in camera.spec for the next recording.

Camera effects (port/camera/effects.cpp; camera_effects on dev/camera-set8: roll 14376, pitch 14649 checks, 0
mismatches):
- CameraRollEffect (0x88 bytes, vtable 0x5383508): springs roll +0x48 and roll2 +0x60 (`EffectSpring` {value,
  target, vel, gain, damp, speed}), quaternion +0x78, time scale +0x18, flags +0x25 (bit 0 live, bit 1
  disabled). Apply batch 0x9bdfb0 (components, count, dt): each spring steps with dt * time scale (0x9be210:
  snaps to the target when the actor has component 0xbae3190 and 0x2983a60(c, 1) is false, else SpringStep);
  q = AxisAngle(M.row2, (roll + roll2) * 0x3c8efa35); M' = M * QuatToMat4(q) with row 3 = (M.r3.xyz, 1), set
  through 0x2cf66b0. Remove batch 0x9bdd90 multiplies by the inverse quaternion. Setters 0x9be2c0 (roll:
  target, gain, damp, speed) and 0x9be3a0 (roll2).
- CameraPitchEffect (0x70 bytes, vtable 0x5383498): spring +0x48, quaternion +0x60. Apply 0x9bd580 snaps
  (Output's 0x9bd8a0 sends speed -1, so always); angle = (1 - clamp(|M.r2.y|, 0, 1)) * value * deg2rad about
  M.row0. Remove 0x9bd370.
- Type descriptors 0x8fc30 (roll) and 0x8fad0 (pitch): +0 = remove batch, +0x10 = apply batch, run in different
  update phases. Recorded frame order (set8): fx_roll_rm, fx_pitch_rm, hero update, HeroCameraManager::Update,
  target blender, mover frames A and B, fx_roll, fx_pitch, final camera. dt = the clock dt as float, time scale
  1. The spring gate 0x2983a60 is false while another camera is active (testset air_tricks: its combat camera,
  Camera2::CombatCameraMover 0x5380020); the springs then snap (`applyRoll` / `applyPitch(dt, live)`). The roll setter runs only when SwingCam_Update gets
  past its early return (`SwingCamUpdateOut::roll_set`); the pitch setter runs on every Output.
- Unknown writer: in 2268 of set8's 4883 frames the transform the roll apply reads differs from frame B's output
  by a small rotation (up to ~0.1 degree, with roll) and no hooked call runs in between; camera_host syncs to
  the recorded transform there and reports the count. Most likely the camera system's shake:
  Hero::HeroTraversalCameraShaker (type 0x10a880, class 0xb1f6f00) has a batch 0xf80ee0 at descriptor +0x18
  that runs 0xf812e0 per live component. By mode (+0x50: 1 by a config range, 2 0xf81c00, 3 0xf81fb0, 4 from a
  component's +0x164, 5 by speed |(+0x60, +0x68)| or +0x6c above 40) it writes two scales at +0x270 / +0x274 of
  a shake instance (handle +0x5c), which 0xf80f50 creates through [[+0x48]+0x108] vf 0xc0 from the shake asset
  at config +0x174. The shake player is ported (port/camerashake, docs/re/camera-shake.md) and hosted as
  msm2host::HostShakes on the matrix cameraFrame hands to GTA; the shaker that spawns and scales this one is
  ported (port/camerashake/traversal_shaker.cpp, docs/re/camera-shake.md), hosted in msm2host Ported::shakerFrame. Size on the 09:5x
  test set (rotation between frame B's camera and the roll apply's input): 267 to 4113 frames per session, at
  most 0.37 degree on any frame (none above 0.5), position at most 1.4 mm.
- HostCamera hosts both (9f41fb6), initial state from the tuning (CameraTuning roll_fx / pitch_fx). camera_host
  on set8: host_fx 57,957 checks (springs, quaternions, transform after every apply and remove), 0 mismatches;
  the fields the port does not write (+0x0..+0x47: header, actor, game counters at +0x28 / +0x30) are not
  compared.

camera_host on camera-set7 (b681c2f): the recorded-world pass has 0 mismatches on all 14 checkers. The GTA pass
(20713 calls hosted) matches out_fov, frame A, camq, apply, target and stick. It differs in the controller
(807 / 3322: the camera matrix cm_mat, i.e. the effects, and SwingCam fields that read it), follow_active (62:
the override cameras) and frame B (151 calls on the same frames).

In the GTA host (ported.cpp `cameraFrame`, b9d9e04). Lens FOV: the controller output is in degrees and
`Camera_SetFov` stores it in radians. It is a horizontal FOV at 16:9: MSM2's projection (render_view 0x2c61a80,
view +0x40 / +0x54) at 62 degrees holds x scale 1.66428 = 1 / tan(31 deg) and y scale -2.95872 = 16/9 of it
(dev/peter_fall_answer_1004). GTA's camera FOV is vertical, so the host outputs 2 atan(tan(h / 2) * 9 / 16).
Where the lens comes from: each mode's config block (CamBlockConfig +0x30, block v[0]) through the controller's
blend and Output, plus the mover's stick fov_add (FrameA) and the SwingCam block in mode 8; the camera system's
node blend then gives 0x29851a0, which the hero's targeting reads. Configs (camera.tct5): mode 1 (holder +0xb20)
65, mode 6 perch (+0xc80) 62, mode 8 (+0xc40) 80, the static default 65; Peter's swing runs it up to 92. The
hand-over placement (GtaCameraWorld::place) uses the mode 1 lens; GTA's FOV enters only as the FOV of the previous
camera node the activation blend 0x2987f60 eases from (it lerps the node lens +0xcc..+0xf0), never as the lens
(docs/log/claude-lens.md). Camera matrix rows: row 2 points from
the camera to the target (tuning start: dot 0.95 with the direction to the blender position), row 1 up, as in
GTA's camera rotation. Mover yaw / pitch from a world direction f: yaw = atan2(f.x, f.z), pitch = -atan2(f.y,
|f.xz|) (the tuning start state matches: 2.0967 / 0.1745 for row 2 (0.852, -0.175, -0.493)).

## 5c. Override cameras (port/camera/override.cpp, HostCamera slots, camera-port, 2026-10-01)

HeroCameraManager keeps override camera slots 0..5 for its two follow cameras: cm+0x220 + 4 * slot for the main
camera cm+0x1a8, cm+0x238 + 4 * slot for cm+0x1ac. While any is live, 0x105e120 (SwingCam's follow_active) is
false. Writers:

- 0x105fce0(cm, out, slot, desc): returns 0 when cm+0x1262 is set; for the main camera and slot 0, 1 or 3, also
  when slot 5 holds a TargetFacing with destroy_on_complete 0, and for slot 0 when slot 1 is live and
  [[cm+0x78]+0x120]+0x68 == 2. Otherwise 0x105fa00 and the slot handle.
- 0x105fa00 removes the slot's component (0x29bd730) and creates a FollowModifierTargetSettle (vtable 0xae74760)
  from a Prius (defaults 0x1a69f60 / 0x1a6a100) filled from the 0x48-byte desc (`CameraSettleDesc`): priority 9
  for slot 5, 8 for 4 and 1, 7 for 3, 6 for 2, else 5; type (flags & 1) + 1; dir, rates, tolerance and offsets,
  min_active, delay, mode; flags bit 3 / bit 2 / ~bit 1 / ~bit 5 give Prius +0x84 / destroy_on_input /
  destroy_on_complete / f1ba. After the init: timer > 1e-4 sets f1ba and the timer (0x9ae0d0, 0x9ae160); flags
  0x40 sets rotate_dir (0x9ae0c0).
- TargetFacing init 0x9ad000 (field list in `TargetFacingInit`), then the settle init 0x9b03d0: mode, delay,
  min_active = 0, moving_time = 2.
- 0x105ff20 via 0x1060330 (slot 5 also removes a live TargetFacing with +0x1bb): a FollowModifierTargetFacing
  0xae74670 (or BossTargeting / CylinderFacing by desc +0x51 / +0x52), priority 8/9/5/6 by slot, yaw / pitch
  bias from desc[6] / desc[7] in degrees. Called by WebZip vf19 with +0x309 (entity target). Not ported.
- 0x105c380(cm, slot, complete): complete sets the component's +0x1bb (destroy_on_complete), else removes it
  (0x29ba570), on both cameras.

In the mover's modifier pass the TargetSettle runs after the Follower (recorded order follows priority: Follower 0,
TargetSettle 5); comp_flags is 1 while live and the TargetFacing update's removal sets bit 1.

Callers seen in recordings (dev/camera-set8 cm_ovr_ctx, set7 TargetSettle states):

- HeroStateWebZipLocal vf19 0x1394c10 (entry effects). Order: 0xf7df50(FC, cm+0x788, 1) (forced mode request
  slot 1 = the current mode, so a zip from a swing keeps mode 8); with +0x304, 0x105f970(cm, 0, 1); once per zip
  the camera mode 0x1061090; the +0x305 timer; with +0x309 0x1060330; else, when 0x105e270 and !+0x30d, the re-aim
  (`WebZip_CameraReaim`): direction = +0x2bc (or Norm(+0x2a4 - actor) with +0x2fc / +0x2fd), replaced by the
  camera's row 2 when its xz length is below 0.01; yaw and pitch differences against the camera (pitch target =
  the ground asset's VelocityFollowData.DefaultPitch, 10 degrees) above 5 degrees decide what turns; +0x310 =
  yaw difference > 135; with SwingCam was_active (cm+0xf98) and the pitch turning, yaw difference < 50 and
  0xf73970 true (pclamp_w > 1e-4) the pitch target becomes pclamp_pitch (the pitch test then subtracts the
  degrees from the radians, as the original does). desc: the new direction, rates (900, 460, 1350) or with +0x305
  (675, 345, 1012.5) times max(angle / (pi/2), 0.05), tolerance 1, min_active / delay / timer -1, flags 0x4c,
  mode 0. +0x28c = the handle whenever 0x105fce0 is called; a nonzero handle also runs SwingCam 0xf745e0 (pitch =
  pitch_target) and 0x105f7f0.
- WebZip vf21 0x1395370 (exit): 0xf7bfc0(FC, 1); with +0x309 0x105c380(cm, 0, 0); when the camera is active,
  !(actor+0x7ff bit 2) and (param_3 or (+0x312 and none of +0x2fc, +0x2fd, +0x301, +0x309, +0x30a and mode 8)):
  SwingCam 0xf745f0 {1.6, 1.33, -1, -20, 1.5, -8, -25, 8} (ovr_flags |= 0x13, Z override) and the camera-system
  shake cm vf 0xc0.
- HeroStateZipJumpStartLocal (0x12f4dcc): rates 1080 / 240 / 800 times a scale, tolerance 0.5, yaw_off_max xmm6,
  timer xmm1, flags 0xc. Not ported.
- SwingCam's wall-run aim contexts (0xf77ad0, through the aim_set call site): 70 degrees up, acc 800, dec 300,
  vmax 400, tolerance 0.5, delay 0.5, timer 0.5 (or -1), flags 0x6a, mode 2. Hosted: SwingCam makes them
  through `HostCamera::swingCalls` (slot 0, the slot's handle in m.h_120).

Tests: camera_override checks the re-aim, +0x310, the 0x105fce0 call and the TargetSettle init against the first
recorded TargetSettle state (start_time taken from it). It needs cam_sel for the ground asset; with DefaultPitch 10
from the set7 tuning the 05:13 set's zip sessions give 174 checks, 0 mismatches. The SwingCam pclamp branch is not
exercised (pclamp_w is 0 at every recorded entry). On the host: `HostCamera::settleSlot` / `clearSlot`, and
`ZipCamera` (camera_world.h) for the zip host's calls.

## 5d. Hero camera target (port/camera/hero_target.cpp, `camera_target.h`, camera-port, 2026-10-02)

HeroCameraManager::Update 0x10665a0 calls 0x1064220 after 0x10651d0 / 0x1066f40 and before the FollowController.
It writes the CameraTargetManual of handle cm+0x1bc (ClassInfo 0xae71c80, reached through cm vf 0x120 = comp +
0x78): the matrix the blender and the mover follow, its velocity relative to the surface, the surface velocity and
turn. Field layout in `HeroCameraTarget` (cm+0x80..+0x18c), `HeroCameraTargetYaw` (cm+0x2f0) and
`CameraTargetManual`.

- 0x1064e60 (begin): on a mode change (src.mode != prev.mode) or a restart (flags2 bit 1), point B becomes the
  last output (mode_b 5, B = prev.out); b_kind from b_kind_req on a restart, else 1 when either mode is 2-4,
  else 2; the blend time is duration_req (or the running time); B's clamp flags come from prev's A flags. Then
  release 3 / 4 drops to mode 0 once the mover's contact time (+0x6dc) is >= 0.
- 0x1063c60 (source): with dt > 1e-4, modes 3 / 4 and flags bit 0, A and B ride the hero's surface
  (0x3533c10(0x35139d0(mover), p)). A and B by 0x105d2e0 (modes in the header); flags2 bit 2 holds B - A from
  the blend start (b_kind 2: only its part along the target's up, row 1 before this update). The timer runs
  down; out = B + (A - B) * (1 - cos(pi k)) / 2 with k = 1 - time / duration.
- 0x105d2e0 tail: when the mover's +0x460 is set and [[cm+0x78]+0xa8] exists with vf 0x60(0x800) false, y is
  at least pointB.y (+0x398) + 0.25 - cm+0x3e4.
- 0x1064220: w (+0x174) steps toward 1 with ProfileStep after `delay`; from (+0x168) rides the camera's surface
  [[cm+0x78]+0x100]; the offset +0x130 eases toward +0x13c (rate -5), both turned by the surface rotation with
  off_platform; position = from + (out - from) w + off (off in the actor frame with off_local), rows 0-2 the
  actor's. Surface velocity 0x35136a0 (or cm+0x12e4) plus dt * push (+0x15c, its part along the contact normal
  +0x16c removed when the mover has contact), push cleared. The joint handle cm+0x12b0 transforms the matrix
  (0x35c35a0). Velocity ((pos - cm+0x1f0) - surface_vel) / dt for dt >= 0.001, or +0x14c. Turn: identity
  (cm+0x1306), cm+0x12f0 (cm+0x1300), else the surface rotation 0x35137d0 followed, unless cm+0x1304, by a yaw
  spring: the surface turn's yaw (mover+0x72c) accumulates in cm+0x2f0 and springs back to 0 (SpringStep -1.8,
  -8, pi/2) once above 5 degrees; the turn gets the unsprung part. Last: prev = src.
- 0x1061090(cm, slot, &p, flags), the setter SprintMount, ScaledLedge, zip, crest, fall, wall run and wall
  crawl call: slot 0 and finite p only. A = p; flags bit 0 clears the surface ride, bits 3 / 4 set A's clamps;
  without bit 1 the source updates with dt 0; bit 2 puts the target on p with zero velocity; bit 5 snaps the
  blender (0x3334000(b, 0)).

Test: camera_target_oracle runs 0x1064220 and 0x1061090 from the exe against the port on random states
(1,000,000 updates and 250,000 setter calls, every mode, blend, offset, push, joint and yaw spring path): 0
mismatches over the whole HeroCameraManager and component.

Writers of the target block: hero states write cm+0x14c..+0x158 (the velocity override, `SwingCameraHint`)
directly through [[state+0x128]+0x108] (Swing_Physics 0x1335f04, the swing / glide / dodge exits); 0x1064c30 sets
the offset (+0x130 / +0x13c); 0x1058d10, 0x105f5b0, 0x105f690, 0x105f740 and CameraEnter 0x105ea30 set the mode;
0x105c590 sets w = 0, 0x1064d90 the delay. Test set 19:57 (cam_update post-states): modes 0, 1 and 3 only, blends
rare, offsets on 4-40% of frames, the velocity override common (1126 of 3199 frames in web_wings); the joint
cm+0x12b0, the turn / surface velocity overrides and the yaw spring never.

Writers of the mode cm+0x80 (hardware watch, dev/camwatch-mode: corners_turns, 223 writes; release cm+0x84 is 2 in
every frame of testset.1002-0256):
- HeroCameraManager vf34 0x1058d10 (84): HTM 0x11396f0 calls it at every hero state change through the state
  machine's change callback (0x36746af), before the new state's OnEnter (vf11, 0x36746db). With release 2: cm+0xd0
  &= 0x5f, mode 0, or 1 while the mover's +0x45c is set. It also clears cm+0x1308 / +0x130c bit 1, runs the
  +0x12a0 countdown (set in 4 of 10 sessions), calls FollowController 0xf7dec0 (+0xeb0 = 0.001, +0xebb = 1) when
  +0x1263 is set and +0x1258 > 0 (a 0..1 ramp present in every session), clears +0x142d; 0xf7cab0 is `ret`.
- OnEnters: HeroStateJumpLocal 0x12e82d0 (41: 3, then 0x1061090(cm, 0, p, 0)); CameraEnter 0x105ea30 (18: 1, after
  the settings choice); WallRunBase 0x1414180 (13: +0xd0 |= 0x80, 1); web zip entry effects 0x1394c10 (4: 3 when
  cm+0xd4 or 0x105cfe0(cm, 0) = cm+0x80 is 3, then 0x1061090 at Driver_ActorPosition); WallRunScaledAnimToPoint
  0x142d010 (1: 3).
- HeroStateWebZipLocal vf21 0x1395370 (4: 1); the swim states 0x13264f0 / 0x1324310 (not part of traversal).

The jump states move A every frame (port/state/jump_camera.cpp, `jump_camera.h`): the driver's vf10 0x12e7c20
registers vf43 0x12ec730 for StateUpdateCameraCallbackEvent (.data 0xba5b4d0), which 0x10665a0 dispatches
through 0x29ba890 (at 0x1066641) before 0x1064220 (at 0x1066947). vf43 calls vf44 0x12ec760 (vtable slot +0x160 of
HeroStateJumpLocal 0x5446e00 and HeroStateFallLocal 0x5454e08), then clears driver +0x372 and +0x39d. vf44 starts
from the vf36 matrix's translation minus 0x105cee0 (the offset +0x130, turned by that matrix with +0x149), or the
driver's own matrix +0x208 while +0x39d is set. The floor is (mover pointB.y + 1.1) - cm+0x3e4 while +0x460 is
set. The ceiling comes from the processor's landing predictor (+0x108: +0x394 ceilUp, +0x39c gap, +0x3a0 gap
time), reset when it is under 0.75 m above the clamp plane or 40 m below the start. With driver +0x368 clear,
the point rises with the landing toward the hero, is set (0x1061090 flags 0x19), and +0x368 is set once the
hero leaves the view (0x2c6e280 over the camera entity's six planes, the hero and his bounding sphere), falls
2.7 m below the start, or is under the point while falling. JumpOnEnter sets +0x368, so the usual branch is the
other one: the hero's XZ move this frame (mover +0x2d4 - +0x3c4) and Y move spring toward the target (SpringStep
-3, -20, 8 on +0x1fc z / y; XZ skipped with +0x372), the XZ part no longer than the hero's move, the height kept
between capsule height - 2.5 (plus the radius under a low ceiling) and ceiling gap - 2.5, eased by MoveTowards
and the gap time, at least -|mover +0x440| and the floor. The point goes through 0x1061090 flags 0x19 into
driver +0x1c0, and +0x1fc into 0xb247100 (the carry the next Fall OnEnter reads). Test: state_jump_camera_oracle
runs 0x12ec730 from the exe against the port on random drivers, predictors, movers and cameras (1,000,000 calls,
both branches, view and bounds paths): 0 mismatches over the driver, the 0x1061090 calls and 0xb247100.

On the host: `HostCamera::targetFrame` (before update(), as in 0x10665a0), `targetAt` (0x1061090), `targetEnd`
(BatchC 0x105a760 keeps the matrix for the next velocity), `targetStateChange` (vf34's target part), `managerBytes`
(what the hero states write); GtaCameraWorld::targetInputs reads the hero mover image, no platforms. The states
reach the target through `CameraTargetCalls` (ported.cpp): vf34 before the air (AirDriver::begin), swing, zip,
sling, ledge crest, point launch, wall run, kick and glide OnEnters; the Jump OnEnter's mode write and 0x1061090,
the crest CameraHold, the zip's mode 3 and its exit's (ZipCamera::exit) mode 1. The jump callback runs as
`AirDriver::cameraCallback` in ported.cpp `cameraFrame` before targetFrame, while the hero is in a jump-family
state (not the air dive, air trick or melee windup). Not hosted yet: vf34 at the wall
run's and wall crawl's own state changes, the wall run / crawl CameraEnterFlags and CameraPush. Hook ct_update (camera.spec) records the
update's actor, mover and macro reads for a recorded check.

## 5e. Slingshot camera (HeroStateSlingshotPlant, camera-port, 2026-10-02)

The state's camera calls (Local OnEnter 0x1311330, aim 0x1312420, OnExit 0x1311690), on the host through
`SlingshotCamera` (slingshot.h, ported.cpp `SlingshotCameraImpl`):
- Hold 0x105c230 = 0x1063030(cm, 0, 1): returns at once unless the moving-surface handle cm+0x310 resolves
  (0x28a8970); 0 on every frame of dev/camera-sling1 (hook cam_hold), and the host has no MSM2 platforms.
- Blend-in 0x1311d50 (once, +0x175 guard) when HeroSlingshotConfig +0x1d4 names an asset: the asset is
  `configs/camera/camera_slingshotplant_aimcontext.config` (CameraAimContextConfig; id 0x8c5f07bb7dfe21cb). Its block
  read 0xf7dd50 is CamBlock_Copy (+0x30 FieldOfView 80, +0x34 PivotHeight 1.35, +0x38 side, +0xd0 LocalPitch -2.5,
  +0x60 OffsetLevel, +0x90 OffsetDown, +0xc0 OffsetUp; checked on camera_beam_aimcontext against a recorded config);
  then the three offset x are replaced by the controller's blend v[4], v[7], v[10]; 0xf7def0 sets e40 = {+0x1e0,
  +0x1e4, 1/+0x1e8} = {-0.8, -8, 1/3} and e50; 0xf7ddf0 writes the block to +0x344 (mode_blocks[9], mode 0x1c) and
  e68. The camera tuning (TCT5) holds the asset as `sling_cfg` (hook cam_aimblock).
- Aim view: 0x105fce0 slot 0 with {aim, 1080, 540, 540, 3, 0, 0, 0, -1, 2, -1, flags 2, mode 0}, then 0x9ad7c0 on
  the resolved TargetFacing each frame.
- OnExit: release 0x105c380(cm, 0, 0); with +0x175 the blend-out 0xf7bf50(ctrl, +0x1ec, +0x1f0, 1/+0x1f4, 0.01) =
  {-3, -10, 4} after 0.01 s (e58 / e5c, FollowController_Update ends the override); the target blender lead
  0x3333f10(30, 0) and 0x3333eb0(3).
- MSM2 (dev/camera-sling1, peter_slingshot): out FOV 61 -> 75 over the 136-frame plant, pitch 0 -> -1.9, then the
  override ends at the launch (frame 599).
- The other cuts of the test set: 0x104bc10 at AimModeIdle's entry and 0x104c84c a few frames before
  SlingshotPlant and after WallCrawlPerch (zip_wall, point_launch, abilities_ground, dev/camera-sling1 frame 451);
  both are HeroCameraManager functions reached from callbacks registered at 0x11c13a / 0x11c463. Not hosted.

## 6. Unresolved

- Sign convention of the block Z offset in the mover (the block's consumer is the FollowController,
  section 5).
- Override selection 0xf7d710 (replayed in the port); weapon (0x14) and camera volume (9) paths of the mode
  selection.
- Pitch clamp volume query 0x145e410 (replayed).
- Airborne queries replayed in the port tests: 0x9bf480 (volume distance), 0xf50bd0 (`wall_top`, no oracle
  yet), 0x35137d0 (velocity quaternion); the GTA host answers them as "Airborne sub-state" describes.
- Deadzone / response processing that produces the right stick binding values.
- PostSwingDelay / PostSwingRampTime readers.
- Name of ClassInfo 0xb24c040.
