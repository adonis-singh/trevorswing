# Camera shake (Camera2 shake manager)

Read from the decompile (data/re/decomp, 10-02 launch-port). Used by the point launch ("Point Launch Flight",
ExitCameraShake), the swing dive, the web zip trigger and Hero::HeroTraversalCameraShaker.

## Spawn

- HeroCameraManager vf+0xc0 0x1059ff0(cm, &id, asset id, name, stopPrev, flag): with stopPrev it stops the shake
  in cm `+0x218` (0x298a130) and sets cm `+0x21c = -1`; then 0x3361a80(&id, -1, asset, params) with params
  `{scale 1, inner -1, outer -1, 0, 0, 0, name, flag}`; with stopPrev and a live instance cm `+0x218 = id`.
- 0x3361a80: asset table lookup 0x3093c20(0x149f0c528, asset); the entry must be type 4 and its object live;
  then 0x2987410(manager 0x149efee10, &id, -1, object +0x30 = CameraShakingConfig data, params).
- 0x2987410: first free slot of 16 in the manager's handle table (`+0xb8`); handle = (generation << 17 |
  slot << 1 | 1); instance = slot * 0x3b0 + [0x149efeed0]; 0x2989e90 reset, 0x2989f80 init.
- 0x2986730(id) resolves a handle to its instance (0 when stale).

## Config (CameraShakingData 0x250, the CameraShakingConfig asset's Data at +0x30; copied into the instance at +0 by 0x304fdc0)

Layout from the reflection descriptor 0xa00d1d0 (data/re/reflect.tsv); defaults from its constructor 0x3050360.

| offset | field | default |
|---|---|---|
| +0x20 | FadeinDuration (instance +0x284 is the fade-in actually used) | 0 |
| +0x24 | Duration (-1: until stopped) | 1 |
| +0x28 | FadeoutDuration | 2 |
| +0x2c | ReferenceFOV: when > 0.01 and the camera fov > 1e-4, scale min(57.29578 / ReferenceFOV * fov, ReferenceScaleMax) | 0 |
| +0x30 | ReferenceScaleMax | 1 |
| +0x34 | UseRandomBaseOffset: add the random phase +0x278 to the time | true |
| +0x35 | OverrideViewportBlocking | false |
| +0x38 | FilterType (real or game time) | 0 |
| +0x40, +0xf0, +0x1a0 | CurveDataX, Y, Z (0xb0 each, copied by 0x304fca0) | |

Each curve block holds three CameraShakingCurveData (One, Two, Three) at block `+0x20/+0x50/+0x80`, with
Magnitude, Frequency, Offset at curve `+0x20/+0x24/+0x28` (defaults 1, 1, 0). The asset files
(data/msm2/configs/configs/camerashake) list only the fields that differ from the defaults; the point launch
flight shake therefore has UseRandomBaseOffset on and no FOV scaling.

## Instance

0x2989e90 reset: clocks 0, `+0x278 = (Xorshift128() >> 8) * 0x33800001` (one ulp above 2^-24), config
defaults, radii -1, `+0x270 = +0x274 = 1`, the rest 0.

0x2989f80(inst, mask, data, params, restart): copies the config; `+0x284 = FadeinDuration`, with restart and a
running viewport clock `+0x250[i] > 1e-4` (first set bit of the old mask) `+0x284 = max(Fadein - clock, 0)`;
clears the clocks `+0x250[4]` and phase times `+0x260[4]`; `+0x270` amplitude scale (params[0], else 1),
`+0x290` viewport mask, `+0x2a4/+0x2a8` inner/outer radius (params[1], [2], else -1), `+0x298..+0x2a0`
source point, `+0x28c` source entity handle.

Tick 0x298a170(inst, viewport, dt), once per manager frame and viewport: returns done when Duration != -1 and
`+0x284 + FadeoutDuration + Duration <= clock`. Otherwise stores dt (when > 1e-4) in `+0x280`; on a new frame
(`+0x27c` != frame counter 0x14c10e708) `clock += +0x280`, `phase += +0x274 * +0x280`, `+0x280 = 0`.

Envelope 0x2989700(inst, viewport, camera transform, fov = camera node +0xf0), viewport < 4:
- with inner and outer >= 0: d2 = squared distance from the source (entity +0x30 or `+0x298`) to the viewport's
  camera position (0x2985240); the shake is skipped when outer >= 0 and d2 >= outer^2.
- w = Sat(clock / fadein) while clock < fadein; 1 until fadein + Duration; then 1 - Sat((clock - fadein -
  Duration) / FadeoutDuration) (0 when FadeoutDuration <= 1e-4); Duration -1 keeps 1.
- distance factor: `+0x270` without a distance; else (1 - Sat((d - inner) / (outer - inner))) * `+0x270`
  (outer == inner: 1 inside, 0.5 at the radius).
- a = (1 - EngineCos(w * pi)) * factor * 0.5, then the ReferenceFOV scale; apply 0x2989090(inst, transform, vp,
  a); `+0x2ac = a` for viewport 0.

Port: port/camerashake (msm2/camera_shake.h); tests/camerashake/shake_oracle.cpp runs reset, init, tick, envelope
and apply against the originals. The compares are comiss/ucomiss branches whose NaN side differs from the
decompile's C (Duration NaN counts as -1, NaN radii compute the distance, a NaN quaternion maximum gives the
identity); the port follows the asm.

Apply 0x2989090(inst, M, viewport, a): t = phase[vp] (+ `+0x278` with +0x34). Per axis, angle in degrees =
sum of Mag * sinf((t + Offset) * Freq * 2pi) (sinf 0x506fc95); X in curve order 1, 2, 3, Y in order 2, 1, 3,
Z in order 1, 2, 3. qx = QuatFromAxisAngle(M row 0, -X * pi/180 * a), qy (row 1, +Y), qz (row 2, +Z); q =
qx * (qy * (qz * MatrixToQuat(M))) with the products in the decompile's order, normalised by its max
component then 1/sqrt((w² + z²) + (y² + x²)); M rotation = QuatToMatrix4(q), translation kept, M[15] = 1.

## Traversal shaker (Hero::HeroTraversalCameraShaker)

Class 0xb1f6f00, vtable 0x541cfb8, component 0x88, constructor 0xf81020 (mode -1, clock flags 0: the game
clock 0x14c10e6e0), OnStart 0xf80e00 (pointer cache at +0x48, mode 0, rumble dirty), OnStop 0xf80e50 (release
with fade 0, 0x2987760, mode 0). Batch 0xf80ee0 calls 0xf812e0(comp, dt * comp +0x18) for components with +0x25
bit 0 set and bit 1 clear. Layout: msm2/traversal_shaker.h.

Mode select 0xf817c0 (+0x50 is a timed enum, 0x3676910 / 0x3676890): reads swing (state IsA 0xb24b740),
slingshot plant (IsA 0xb2492b0), glide (HeroCharacter +0x7d0 bit 28), suppressed (+0x801 bit 1), hero camera
(0x105e290: the viewport's camera is one of HeroCameraManager +0x1a8/+0x1ac/+0x1b0), in traversal (tracker
+0x76f bit 5, set by the tracker frame after a swing, ground jump or glide), velocity (pointer cache +0xf8 =
MoverStandard vf16(&v, 0), platform included) and speed (+0xf0 vf 0xd0(3, 1, 0): the average over 1 s, see
mover.md); +0x70 = 0. The dive flag +0x7c is set by 0xf81160 where HeroStateFallLocal +0x3a8 goes from 0 to 1
(0x12d2e89 in OnEnter, 0x12d4e4e) and cleared by 0xf81150 (Fall OnExit). The spawns: "Dive Shake" (+0x174,
stopPrev 0, flag 0) and "Dive To Swing" (+0x18c, stopPrev 1, flag 0); the swing angle is 0x1339460's arc with
keepSign 0 (the camera's call passes 1, which only changes the tilt).
- Hero camera lost (suppressed or not the hero camera) outside mode 0: done = Camera2 viewport 0 blend progress
  0x2985020 > 0.9999 or remaining 0x2984fe0 < 0.002 (NaN: done); release the shake (fade 0 if done, else 0.2),
  done: 0x2987760; mode 0.
- 0 / 5 (only with the hero camera): dive 1, swing 2, glide 3, slingshot 4, in traversal 5; mode 5 with none of them:
  release 0.5, mode 0.
- 1: swing: after 0.75 s in the dive spawn "Dive To Swing" (HeroCameraConfig +0x18c, stopPrev), release 0.2,
  mode 2; glide: release 0.5, mode 3; dive cleared: release 0.5, mode 0.
- 2 / 4 / 3 end with their flag: release 0.35, mode 0 (3 also clears +0x74).

Update 0xf812e0 per mode, on the instance 0xf80f50 resolves (spawning HeroCameraConfig +0x174 when stale):
- 1: k = LinearStep(time in mode, +0x198, +0x19c); Amplitude = lerp(+0x1a0, +0x1a4, k), TimeRate = lerp(+0x1a8,
  +0x1ac, k).
- 2 0xf81c00 (HeroStateSwingLocal 0xb24b850): amount = Sat((|vel +0x598| - 28) / 17) * Sat((t - 0.15) * 1.818182)
  * (1 - Sat((|90 - angle| - 30) / 30)), angle = clamp(0x1339460's second output, 0, 180); Amplitude and TimeRate
  = max(fast scale, amount * 1.25).
- 3 0xf81fb0 (HeroStateWingsuitGlideLocal 0xb2600d0 speed |+0x530|, pitch NegElevation(+0x548), +0x5f0; without
  it the hero velocity): target = Sat(2t - 0.5) * lerp(Sat((speed - 35) / 15), 1, Sat((pitch - 5) / 25)) *
  (1 - 0.34 Sat((+0x5f0 - 0.5) / 3.5)) * Sat((speed - 16) / 22); +0x74 moves towards it at 1/s up, 0.5/s down;
  both scales = +0x74 * 1.2.
- 4 (0xb2493b0 +0x164): v = Sat; TimeRate 0.35v + 0.8, Amplitude 0.25v.
- 5: the fast scale (also 0xf81080): speed = max(|vel.xz|, +0x6c); above 40, k = Sat((speed - 40) * 0.05)^1.5,
  TimeRate 0.3k + 0.9, Amplitude (k + 1) * 0.33; else 0.
Then 0xf815f0 UpdateRumbleEvents: message 0x532948e2 when (+0x70 > 1e-4) changes; "Swing_Rumble" 0x2d38870 on
component 0xc0db720 when dirty or +0x70 moved by more than 1e-4.

Port: port/camerashake/traversal_shaker.cpp; tests/camerashake/shake_oracle.cpp runs 0xf812e0 (with 0xf817c0,
0xf81c00, 0xf81fb0, 0xf80f50, 0xf815f0), 0xf80e00 and 0xf80e50 from the exe on random components and inputs,
with the hero's objects faked at their call sites, and compares the component, the camera manager calls in
order, the instance scales and the rumble calls.

Hosted: msm2host Ported::shakerFrame, after the camera frame and before HostShakes::update; HostShakes::spawn
takes 0x1059ff0's stopPrev (HeroCameraManager +0x218). The order of the batch against the manager's update
0x2987820 is not measured.

State impacts through 0x1059ff0 on the host: HeroStateWallGraspLocal OnEnter 0x1340f70 (HeroCameraConfig +0x1b8
ShakeWebRushLandWall, "Wall Grasp Impact", stopPrev 1, flag 1; wallcrawl.cpp) and PerchEnter's impact 0x134eaa0
(+0x1a0 ShakeWebRushLandPerch, "Perch Entry Impact", 1, 1; beam.cpp). The perch one plays only when the request's
+0x4c is set, which TransitionPerch does not do, so no hosted entry plays it yet.

## Manager

0x2987820(manager, dt): per live instance, tick each viewport (all done: release 0x29876d0); per viewport
(manager `+0xb0` count), for each live instance whose viewport mask matches, Envelope(inst, vp, camera node
`+0xc`), after the camera tree update of that viewport.
