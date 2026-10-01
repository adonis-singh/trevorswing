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

## Manager

0x2987820(manager, dt): per live instance, tick each viewport (all done: release 0x29876d0); per viewport
(manager `+0xb0` count), for each live instance whose viewport mask matches, Envelope(inst, vp, camera node
`+0xc`), after the camera tree update of that viewport.
