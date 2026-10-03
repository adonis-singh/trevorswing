# Timecycle to shader constants (GTA V Enhanced)

Source: `data/gta-re/GTA5_Enhanced.dump.exe` (runtime dump of 1.0.1158.13, image base 0x140000000). All
addresses below are RVAs. "fn_X" is the function starting at RVA X; "@A" or "A..B" are instruction addresses
inside it. Statements marked **inferred** were not read instruction by instruction. The reference
implementation is `engine/tools/tc_constants.py`; it follows this document step by step in float32.

Notation: `kf[name]` is the timecycle variable `name` in the current frame after all steps up to the point
where it is read. `lerp(a, b, t)` means `(b - a) * t + a`, the operand order the game uses everywhere below.
`clamp01(x)` is `x < 0 ? 0 : min(1, x)` (the `minss` + `cmpltss`/`andnps` pattern).

## 1. Objects and tables

| Item | Address | Notes |
|---|---|---|
| CTimeCycle object `this` | .data 0x4819f80 | methods below take it as `rcx` |
| Frame info `F` (update thread) | `this+0x1d60` = 0x481bce0 | 0xa80 bytes; `F[0..428]` = keyframe floats in code index order |
| Frame info (render thread) | pointer at 0x481c8c0 | copy of F; render code reads through it |
| Var table | 0x293e7a0, 429 entries x 32 bytes | +0 index, +8 name, +0x10 default, +0x1c modifier blend type (0..4) |
| Var table (runtime copy) | pointer 0x432af58, count 0x432af50 | same layout, used by fn_cf41d0 / fn_cf88c0 |
| Weather keyframes | `[this+0x68] + w*0x57e0` | region stride 0x2be0, sample stride 0x360 (432 float16) |
| Time samples | pointer 0x432af80, count 0x432af88 | (hour, duration) float pairs from time.xml |

The code index order of the 429 variables differs from the order in the weather XML files; variables are
matched by name (fn_cf4480 looks each table name up in the XML region node). The tool reads names, defaults
and blend types directly from the exe table.

`F` layout beyond the keyframe: `F+0x6c0` (= `this+0x2420`) directional colour and intensity, `F+0x6d0`
sun direction, `F+0x6e0` moon direction, `F+0x6f0` light direction, `F+0x700` light intensity, `F+0x710`
sun weight, `F+0x714` moon weight (section 4).

## 2. Keyframe storage (float16, truncating)

Loading, fn_cf5630 -> fn_cf41d0 -> fn_cf4480:

1. fn_cf41d0 fills every (region, sample) row with the table defaults and converts them with fn_118f00
   (SIMD float -> half).
2. fn_cf4480 parses each value in the weather XML with `atof`, converts double to float (`cvtsd2ss`
   @0xcf466e) and stores a half at `sample*0x360 + region*0x2be0 + codeIndex*2` (@0xcf46ac). Region index is
   the order of the region nodes in the file (GLOBAL first, URBAN second in every shipped file).

Conversion float -> half (scalar version, 0xcf4672..0xcf46ac; bits = float bits, a = bits & 0x7fffffff):

```
mag = a >= 0x48000000 ? 0x7fff
    : a >= 0x38000001 ? ((bits + 0x08000000) >> 13) & 0x7fff      # exponent rebias by +16 mod 32
    : 0
half = ((bits >> 16) & 0x8000) | mag
```

This truncates the mantissa to 10 bits (round toward zero). The SIMD version fn_118f00 (0x118f80..0x11900c)
gives the same result except that it uses `a >= 0x38000000` as the lower bound. Constants: 0x2489f30
(0x7fff), 0x2489f50 (0x3800), 0x2489f70 (0x47ff), 0x2489f80 (0x4000 per word).

Conversion half -> float, fn_118be0: `lo16 = (h << 13) & 0xffff; hi16 = ((int16(h) >> 3) & 0x8fff) +
((h & 0x7fff) ? 0x3800 : 0)`, float bits `hi16 << 16 | lo16`. The same inline sequence (psraw 3, psllw 13,
pcmpgtw, constants 0x2489f30/0x2489f40/0x2489f50) is used by fn_cf4a00 @0xcf4aa0.

## 3. Sampling (fn_1c26c00)

**Time**, fn_cf60f0: `t = (s/3600 + h) + m/60` (float), `t = min(t, 23.999)`. Build `a[0] = last.hour - 24`,
`a[1..n] = sample hours`, `a[n+1] = first.hour + 24`, with durations `dur[0] = last.duration`,
`dur[n+1] = first.duration`. Take the largest `j` with `a[j] <= t`. Sample A = `j - 1` (`n - 1` if `j == 0`),
sample B = `j` (`0` if `j == n`), `tt = clamp01((t - (a[j] + dur[j])) / (a[j+1] - (a[j] + dur[j])))`.
A sample is held for its duration, then interpolated linearly to the next one. With the shipped time.xml,
00:00 has duration 4 and the sample named "09:00" has hour 10.

**Weather**: the weather manager gives (previous hash, next hash, fraction) from 0x44710ad8
(`fn_12d1d90`, `[0x4712588]*0xc4 + 0x44710adc`, `[0x471258c]`). Same weather: fn_cf4910 computes
`lerp(A, B, tt)` over 432 floats (@0xcf498a). Different weathers: fn_cf4a00(out, w1A, w2A, w1B, w2B,
weatherT @[rsp+0x228], tt @[rsp+0x230]) computes `lerp(lerp(w1A, w2A, weatherT), lerp(w1B, w2B, weatherT), tt)`
(first lerp 0xcf4f54..0xcf4f6c with factor [rsp+0x30] = weatherT; second 0xcf5096..0xcf50fc with [rsp+0x40] =
tt).

**Region**: `r = this+4` (urban blend, from fn_cf5ba0 and the camera position). `r == 1`: region 1 only.
`0 < r < 1`: region 0, then fn_cf4870 `lerp(region0, region1, r)`. `this+0x27e4 != -1` forces a region.
The tool takes `--region GLOBAL` (r = 0) or `URBAN` (r = 1).

## 4. Update order (fn_1c25a80) and modifiers

After fn_1c26c00 the 0x6c0-byte keyframe is copied to F, `this+0x2488 = double(((s/3600 + m/60) + h)/24) +
days` where `days` is the day count from 1 Jan 2000 (fn_12b8140 between fn_12b7db0(1, 0, 2000) and the clock
date at 0x4712874; Gregorian day difference, **inferred** from its structure), and `F+0x6c0 = (kf0, kf1, kf2,
kf3 * (NV ? kf152 : F+0x700))`. Then, in order:

1. World box modifiers: for each box with weight > 0 and `(flags & 3) == 0`, fn_cf88c0(mod, F, weight).
   The weights (`this+8`, one per modifier, count `this+0x48`) come from fn_cf5ba0, which computes the region
   blend and tail-jumps to fn_cf5db0(this, camPos, hour, minute, second): weights cleared, fn_cf78d0 queries up
   to 32 boxes, and each box gives `w = (1 - |d| * invRange) * timeFactor * pct` with `d = max(0, |p - centre| -
   half)` per axis (a sphere of radius half.x / sqrt 3 when byte +0x3c is set; ymap boxes have it clear);
   `weights[mod] = max(weights[mod], w)` for w > 0. Box setup, fn_cf72c0 (called by fn_c59ab0 for each ymap
   CTimeCycleModifier): `pct = percentage * 0.01`, `invRange = range == 0 ? 1 : 1 / range`, start hour s, end
   e = `(endHour + 1) % 24`, or s when the two hours are equal; boxes of StreetLighting, StreetLightingtraffic and
   StreetLightingJunction are not added. Time factor: 1 if s == e; the fraction of the hour if hour + 1 == s; 1
   minus it if hour == e; otherwise `s <= hour <= e` (s < e) or `hour >= s || hour < e` (s > e).
2. Interior modifiers (fn_1c27020 / fn_1c272c0, interiors only).
3. fn_1c28510 -> fn_1c2b4a0: sun, moon and light direction (section 5).
4. fn_b9a940(0x1441a3db0, F): replaces F+0x6f0 / scales F+0x700 when a cutscene light override is active.
5. fn_1c28610: script modifier (with transitions, `this+0x27f0..0x2804`), then always
   `nextgen` (hash 0x254e1b2c) with strength `misc.NextGenModifier` (`this+0x28b8`, 1.0), or `NG_first`
   (0x3cbf7ebf) in first person; then vehicle / scope / sniper / plane / flash modifiers when those states apply.
6. fn_1c26750: interior (MLO) overrides of specific variables; interiors only.
7. fn_1c28fd0: visualsettings multipliers, height factor `hf = clamp01((camZ - misc.Multiplier.heightStart) *
   1/(heightEnd - heightStart))`: `fog_near_col_a *= lerp(1, nearFogMultiplier, hf)`, `far_clip *= lerp(1,
   farClipMultiplier, hf)`, `dof_blur_mid *= DOFBlurMultiplier * CrossPMultiplier.MidBlur`, `dof_blur_far *=
   DOFBlurMultiplier * CrossPMultiplier.Farblur`, `light_ped_rim_mult *= CrossPMultiplier.RimLight`,
   `sky_hdr *= CrossPMultiplier.SkyMultiplier`, `postfx_desaturation *= CrossPMultiplier.Desaturation`. All
   these multipliers are 1.0 in the shipped visualsettings.dat (DOFBlurMultiplier.HD 1.0, SD 0.5).
8. fn_1c28d00: two state-driven modifiers (hashes 0xd16586ab, 0x65c477df) from the object at 0x1429c8818.

Modifier application, fn_cf88c0(mod, F, s) (0xcf88c0..0xcf89dd). Only runs if `s > 0`. Each entry is
`{int codeIndex; float v1; float v2}` (float32, not half). `type = table[codeIndex].+0x1c`, `i = 1 - s`:

| type | result | code |
|---|---|---|
| 1 | `x*i + v1*s` | 0xcf8961 -> 0xcf89cc |
| 2 | `(1 - v2*s)*x + (v2*s)*v1` | 0xcf8970..0xcf898c |
| 3 | if `x < v1`: store `i*x + v1*s`; then if `x > v2`: store `x*i + v2*s` (x is the value before the entry) | 0xcf89a0..0xcf89d4 |
| 4 | `max(x*i, v1*s)` | 0xcf8910..0xcf891d |
| other | unchanged | 0xcf894d |

Type counts in the table: 0: 82 variables, 1: 260, 2: 65, 3: 11, 4: 11.

## 5. Sun, moon and light direction (fn_1c2b4a0)

Called from fn_1c28510 with `t = (((s/3600 + h) + m/60)/24)*24`, outputs `this+0x2430` (sun direction,
F+0x6d0), `this+0x2440` (moon direction, F+0x6e0), `this+0x2450` (light direction, F+0x6f0), `this+0x2460`
(light intensity, F+0x700), `this+0x2470` / `this+0x2474` (sun / moon weight). Orbit parameters come from
time.xml, loaded by fn_12b8bf0 (0x12b8c81..0x12b8dcb): `sun_roll` -> `this+0x2464` and `sun_yaw` ->
`this+0x2468` (degrees * 0.0174533), `moon_roll` -> `this+0x246c` (degrees * 0.0174533),
`moon_wobble_freq/amp/offset` -> `this+0x2478/0x247c/0x2480`. Shipped values: 122, 0, -122, 2, 0.2, 0.375.
`this+0x2484` (moon phase override) is set to -1 at init (fn_1c25160). `this+0x28b4 = misc.MoonDimMult` (0.3,
fn_1c29ef0). `days = this+0x2488`.

Sun angle (0x1c2b54f..0x1c2b5ce), constants 6, 20, 14, pi/2, pi, 3pi/2:

```
t < 6:        alpha = (t/6) * pi/2
6 <= t < 20:  alpha = ((t - 6)/14) * pi + pi/2
t >= 20:      alpha = ((t - 20) * 0.25) * pi/2 + 3pi/2
```

With `A = sun_roll`, `axisS = (0, cos A, sin A)` (0x1c2b601..0x1c2b627), `B = sun_roll + moon_roll`,
`axisM = (0, cos B, sin B)` (0x1c2b62e..0x1c2b645):

- Sun: `sunRaw = normalize(sin(alpha)*(1,0,0) - cos(alpha)*axisS)` (0x1c2b7ad..0x1c2b815), then rotated about
  z by `Y = sun_yaw`: `sunRot = (cosY*x - sinY*y, cosY*y + sinY*x, z)` (0x1c2b819..0x1c2b84f, pshufb mask
  0x2708cd0).
- Moon: `theta = float((fmod(days, 55) - 27)/27) * pi + alpha` (0x1c2b64c..0x1c2b689),
  `wob = sin(2*float(fmod(days, 27))*pi*freq)*amp + offset` (0x1c2b6b9..0x1c2b6fa),
  `moon = normalize(wob*(0, -sin B, cos B) + sin(theta)*(1,0,0) - cos(theta)*axisM)` (0x1c2b6ff..0x1c2b770).
  The moon is not yaw-rotated.
- Overrides: `o = kf[light_direction_override]`, `os = kf[light_direction_override_overrides_sun] * o`.
  `sunDir = normalize(lerp(sunRot, kf[sun_direction_xyz], os))`, `moonDir = normalize(lerp(moon,
  kf[moon_direction_xyz], os))` (decompiled lines 325..375; stored at 0x1c2bba0 / 0x1c2bb51).
- Weights (0x1c2b86f..0x1c2b99a): `6 <= t <= 20`: sun 1, moon 0. `t > 20`: `sunW = x < 0 ? 1 : 1 - min(1, x)`
  with `x = (t - 21.5)*4`; `moonW' = clamp01((t - 21.75)*4)`. `t < 6`: `sunW = clamp01((t - 4.75)*4)`,
  `moonW' = x < 0 ? 1 : 1 - min(1, x)` with `x = (t - 4.5)*4`. Then `moonW = clamp01(moonDir_prev.z / 0.1) *
  moonW'` (0x1c2b9b2..0x1c2b9e1; uses the previous frame's moon direction; the tool uses the current one,
  which is the steady state).
- A branch guarded by fn_2a9ab0 (0x1c2b9e6..0x1c2bae3) lerps the sun and moon towards (0,0,1) by a factor from
  fn_b0bcc0 when a height condition holds. **Not modelled**; treated as off.
- Light direction (0x1c2bba7..0x1c2bc44): `T = sunW*100 + moonW`; if `T > 1.1920929e-7`: `wS = sunW*100/T`,
  `wM = moonW/T`, `L = normalize(lerp(moon*wM + sunRot*wS, moonOv*wM + sunOv*wS, o))`, else `L = 0`.
- Intensity (0x1c2bc4d..0x1c2bca4): `I = max(sunW, moonW)`; `phase = this+0x2484 >= 0 ? this+0x2484 :
  float(fmod(days, 27))/26`; `I = (MoonDimMult*I - I) * (|phase - 0.5| + |phase - 0.5|) * moonW + I`.
- Minimum elevation (0x1c2bcaa..0x1c2bcc5): `L.z = max(L.z, [0x2708ce8 + 4*(byte[0x481c940] == 0)])`, i.e.
  0.33 when the byte is 0 and 0.03 when it is 1; then `L` is normalized again. The byte is copied from a
  settings struct field +0x6c in fn_5003a0 @0x5006d9 and is 0 in the dump. Tool option `--low-sun` sets it.
- Temporal smoothing (0x1c2bd0f..0x1c2be9e): when a player ped exists, fn_1c24a40(0x14481c8d0, ...) returns a
  rate-limited copy of `L` that rotates toward the target only while the camera moves or the time jumps, and
  the result is `lerp(smoothed, L, o)`. The steady state equals `L`; the tool outputs `L`. When comparing with
  the game after a time change, move the camera first.

All normalizations in this function use `rsqrtps` plus one Newton step
(`r*(0.5 - 0.5*x*r*r) + r`); the tool uses an exact reciprocal square root, so results can differ in the last
few bits (about 1e-7 relative).

## 6. lighting_globals (b5), deferred directional pass

fn_3f3510 (update thread, reads F directly) writes a double-buffered struct at 0x2ece210 (fields at
`+0x250 + 0x20*k`); fn_3d6b70 (directional pass) copies it through fn_3d6cd0 and calls
fn_3fd790(s1 = 1, s2 = 1, s3 = 1, scale, struct), then fn_3820e0 for the sun light. `v = F+0x6f0`,
`I = F+0x700`. NV = night vision (byte `[0x2eced10 + 0x550*idx]`); the NV multipliers kf152..154 apply only
when it is set. The interior/player factor on the directional intensity (fn_12a40, `[0x3e31acc] == 2`,
fn_7cb000(4), fn_18420, fn_22bc0) is 0 or 1 and is 1 outdoors.

| Constant | Value | Evidence |
|---|---|---|
| gLightNaturalAmbient0 | `(light_natural_amb_down_col_rgb * light_natural_amb_down_intensity, light_amb_down_wrap)` | 3f3782..3f3794; 3fd7bc.. (rgb * s1) |
| gLightNaturalAmbient1 | `(light_natural_amb_up_col_rgb * up_intensity * up_intensity_mult, 1/(1 + light_amb_down_wrap))` | 3f37d9..3f37ec; 3fd8b3 |
| gLightArtificialIntAmbient0 | `(light_artificial_int_down_col_rgb * int_down_intensity, light_natural_push)` | 3f3882..3f3893; 3fd834 (rgb * s1*s2) |
| gLightArtificialIntAmbient1 | `(light_artificial_int_up_col_rgb * int_up_intensity, d.x)` | 3f38d8..3f38eb |
| gLightArtificialExtAmbient0 | `(light_artificial_ext_down_col_rgb * ext_down_intensity, d.y)` | 3f3977..3f3989; 3fd92d.. (rgb * s1*s3) |
| gLightArtificialExtAmbient1 | `(light_artificial_ext_up_col_rgb * ext_up_intensity, d.z)` | 3f39c4..3f39d6 |
| gDirectionalAmbientColour | `scale * (light_directional_amb_col_rgb * amb_intensity * amb_intensity_mult * I, light_ambient_bake_ramp)` | 3f3b29..3f3b97; 3fdaf6..3fdb2c |
| gDirectionalLight | `(-v, reflection_tweak_directional)` | fn_3fe660 3fe677..3fe6a4 (light+0x1240, [0x481c8c0]+0x620) |
| gDirectionalColour | `(light_dir_col_rgb * dirI, 0)` | fn_3fe660 3fe6a9..3fe6df |

`d = v + (0, 0, -2*v.z*light_directional_amb_bounce_enabled)` (0x3f3660..0x3f36c1), i.e. `v` mirrored in z
when bounce is enabled. `dirI = light_dir_mult * I` (times NV and interior factors), set to 0 if `dirI < 1e-6`
or all three colour components are below 1e-6 (0x3f3af7..0x3f3b25). `scale` is 1 unless fn_318230() and a
flag hold, then `dirI < 0 ? 1 : 1 - min(1, dirI)` with `dirI` read from the sun light (+0x1288) (fn_3d6b70
0x3d6c0e..0x3d6c50; **not modelled**, 1 in the tool).

The shader uses them as (PS_directional_standard): natural ambient factor `max(0, (NatAmb0.w + N.z) *
NatAmb1.w)`; directional ambient factor `sat(dot((ArtInt1.w, ArtExt0.w, ArtExt1.w), N))`.

Sun light source (CLightSource at `[0x3d39ec0] + 0x1220`): colour `light_dir_col_rgb` at +0x10, intensity
`dirI` at +0x68, direction `-v` at +0x20, type 8 / flags 0x42 (fn_3f3510 0x3f3b9f..0x3f3bff).

## 7. lighting_locals and misc_globals

- `deferredLightParams[1] = (-v, 0)` (fn_3820e0 0x382138..0x38214d), `[3] = (light_dir_col_rgb * dirI, 0)`
  (0x38227b..0x382298), `[4] = (8, 0, 0, 0)` (0x38233d..0x382354). 14 float4 are uploaded by fn_3dcf10
  @0x38238e; [0] position, [2] tangent, [5..13] from fn_3dca50 were not needed for a directional light.
- `globalScalars3 = (1, 1, 1, 1)` in the main lighting setup fn_3cd720 @0x3cdedd..0x3cdeef. 20 other callers
  of the setter fn_c04a40 exist; that the directional pass runs under this value is **inferred**.
- `globalScalars2.w = light_ped_rim_mult` (after step 7 of section 4): fn_1c29910 @0x1c299be -> fn_c048b0
  (stores 0x28b189c = globalScalars2 data 0x28b1890 + 0xc).
- `gAmbientOcclusionEffect = (light_amb_occ_mult, light_amb_occ_mult * _ped, _veh * light_amb_occ_mult,
  light_amb_occ_mult_prop)`: fn_1c29910 0x1c2997c..0x1c299b9 -> fn_c044a0 (data 0x28b1a20, name at 0x27d7afc).
- `gGlobalFogIntensity = fogray_intensity`: fn_1c29910 @0x1c29cb3 -> fn_c06e50 (var 0x42e266c).
- globalScalars.xyzw and globalScalars2.xyz: setters located (fn_c01550, c02a70, c02e70, c03690, c039d0,
  c03c80, c03eb0; fn_c040e0, c04290, c04400, c06350, c06c30), values **not traced**.

## 8. Fog (fn_1c29910, render thread, reads `[0x481c8c0]`)

Camera block `cam = 0x2e977e0 + 0x460*[0x3ed60f4]`; `camZ = cam+0xf8`. With `fogEnd = max(far_clip,
fog_start)` (0x1c29a4c), `falloff = fog_falloff/1000`, `H = exp(min((camZ - fog_base_height) * -falloff, 20))`
(0x1c29ae6..0x1c29b2a), `hazeD = fog_haze_density/10000`:

| Constant | Value | Evidence |
|---|---|---|
| globalFogParams[0] | `(fog_start, fogEnd, zStart, flag)` | 0x1c29a28..0x1c29ba8 |
| globalFogParams[1] | `(-hazeD, fog_haze_alpha, fog_horizon_tint_scale/fogEnd, -min(1, fog_density/10000 * H))` | 0x1c29bb0..0x1c29bde |
| globalFogParams[2] | `(fog_haze_start, fog_alpha, falloff, clamp01(1 - exp(hazeD*fogEnd)) * fog_haze_alpha)` | 0x1c29be4..0x1c29c2a |
| globalFogParams[3] | `(sunDir, fog_sun_lighting_calc_pow)` (F+0x6d0) | 0x1c29c30..0x1c29c75 |
| globalFogParams[4] | `(moonDir, fog_moon_lighting_calc_pow)` (F+0x6e0) | 0x1c29c7e..0x1c29ca0 |

`zStart`: with `n = normalize(cam+0x408, cam+0x40c, -1)` and `z = n.z*fog_start`, `zStart = (z < -[cam+0x400])
? (cam+0xa8 * z + cam+0xb8) / (-z) : 0` (projection matrix terms; 0x1c29a51..0x1c29ba2). `flag` is replaced
in fn_c05d90 by `byte[0x42e2090 + threadIdx] ? 1 : 0`. Both need the running game. The w of [2] is 0
whenever `fog_haze_density >= 0` because the exponent is positive; this is what the code does.
If `F+0x750` is set, [3] and [4] use `F+0x740` and the colours below use packed bytes at `F+0x758`; it is
cleared every update (fn_1c25a80).

Colours (0x1c29cce..0x1c29e81, then fn_c06200 packs 4 float4 into `globalFogColor`, var 0x42e2654, 0x40
bytes): `hdr = fog_hdr` (times `reflection_hdr_mult` in pass type 3), `sun = fog_col_rgb*hdr`, `moon =
fog_moon_col_rgb*hdr`, `east = fog_east_col_rgb*hdr`, `near = fog_near_col_rgb*hdr`, `haze =
fog_haze_col_rgb*fog_haze_hdr`, `p = pow(clamp01(H), 0.3)`, `E = lerp(east, near, p)`, `S = lerp(E, sun,
max(moonW, sunW))`.

| Constant | Value |
|---|---|
| globalFogColor | `(S, haze.r)` |
| globalFogColorE | `(E, haze.g)` |
| globalFogColorN | `(near, haze.b)` |
| globalFogColorMoon | `(moon, 0)` |

fn_c06200: `[0] = insertps(p1, p4, 0x30)`, `[1] = insertps(p2, p4, 0x70)`, `[2] = insertps(p3, p4.zw, 0x30)`,
`[3] = blendps(0, p5, 7)`.

## 9. postfx_cbuffer (partly)

The postfx update fn_2e06b0 fills a double-buffered block at `0x2eced10 + 0x550*idx`; fn_2c5b60 uploads
Filmic0/1, Dark/BrightTonemapParams0/1 and TonemapParams from it, fn_2c86f0 uploads ExposureParams0..3,
fn_2ebd10 uploads Gamma. Tonemap source selection (fn_2e06b0 decompiled lines 1462..1560): if
`postfx_tonemap_filmic_override_dark > 0` or `_override_bright > 0`, dark = timecycle dark set
(`postfx_tonemap_filmic_a..w`, `_exposure_dark`) and bright = timecycle bright set when both overrides are
> 0, the timecycle dark set when only the dark override is > 0, the visualsettings bright set when only the
bright override is > 0. Otherwise dark/bright = visualsettings `Tonemapping.dark/bright.filmic.A..W,
exposure` (globals 0x2ecfb50..0x2ecfb8c). With `delta = (EVd == EVb) ? 1 : EVd - EVb` and the current
adapted exposure `EV` (`[0x2ecfa98 + 4*(idx^1)]`, GPU-driven):

| Constant | Value |
|---|---|
| TonemapParams.xy | `(1/delta, -EVb/delta)` |
| BrightTonemapParams0 / 1 | `(A, B, C, D)_bright` / `(E, F, W, 0)_bright` |
| DarkTonemapParams0 / 1 | `(A, B, C, D)_dark` / `(E, F, W, w)_dark`, `w = 0` unless `E_dark == 0`, `W_bright < 0.01` and a postfx flag; see fn_2c5b60 lines 133..185 |
| Filmic0 | `(A, B, 1/f(W), 1/W)` of the blended set |
| Filmic1 | `(B*C, D*E, D*F, E/F)` of the blended set |

Blended set = `lerp(bright, dark, clamp01((EV - EVb)/delta))`; `f(W) = ((A*W + B*C)*W + D*E)/((A*W + B)*W +
D*F) - E/F`. The tool prints Filmic0/1 only when `--exposure` is given. ExposureParams0..3 and Gamma are
built from adaptation state fields of the same block (ExposureParams0 = (blk+0x98, +0x9c, +0xa0, +0xb8),
ExposureParams1 = (blk+0xb0, +0xb4, +0xbc, frame time 0x2e97274), fn_2c86f0 lines 44..66); their
computation is **not traced**.

### Bloom (engine/shaders/bloom.frag, ported)

Postfx technique index = fxdb program number - 9443 for the low indices (one pass each): 0x4e PS_CalcBloom0 09521,
0x4f PS_CalcBloom1 09522 (copy), 0x50 PS_CalcBloom_SeeThrough 09523, 0x56 PS_DownSampleBloom 09529 (one bilinear
tap), 0x60/0x61 PS_GaussBlur9x9_H/V 09539/09540 (5 linear taps at offsets 0, 1.3846, 3.2308 BloomTexelSize, weights
0.2270, 0.3162, 0.0703), 0x62 PS_BloomComposite 09541 (`BloomParams.w * tex`), 0x63 its SeeThrough variant. Index 0x7f
(the copy into the bloom buffer below) would map to a bilateral blur under this rule, so the rule does not hold that
high; 0x7f is taken to be a copy.

- **BloomParams** (fn_2c8530, from block +0xa4/+0xa8/+0xac): with `t` = postfx_bright_pass_thresh, `w` =
  postfx_bright_pass_thresh_width: `x = max(0, t - w/2)`, `z = 1 / (max(0, t + w/2) - x)` when `w > 0`, else `x = t,
  z = 1`; `y` = postfx_intensity_bloom (`-bloom.pbrintensity` when the airy bloom is on and pbrintensity > 0); `w = 0`.
  fn_2e06b0 fills block +0xa4..+0xb8 from the frame at 0x14481bce0 (= var index x 4): +0xa4 thresh (0x144), +0xa8
  width (0x140), +0xac intensity (0x148), +0xb0/+0xb4 postfx_exposure_min/max (0x138/0x13c), +0xb8 postfx_exposure
  (0x134). While the adapted exposure is falling it lowers the threshold between `bloom.threshold.expsoure.diff.min`
  and `max` (both 0 in visualsettings, so inactive). tc_constants.py and tse_tc_dump print BloomParams; tc_check
  compares it.
- **Targets** (fn_2c9530), for a W x H screen: bloom buffer 0x2ed3008 and level 0 0x2ed2f40 at W/2 x H/2, levels 1..3
  (0x2ed2f48/58/68, "Bloom Buffer Quarter/Eighth/Sixteenth 0") at 1/4, 1/8, 1/16, each with a blur temporary ("... 1",
  0x2ed2eb0, f50, f60, f70).
- **Bright pass** (fn_2e99f0): 0x4e from the scene HDR into level 0, then 0x7f into the bloom buffer. PS_CalcBloom0
  takes a 3x3 box of the HDR at TexelSize, `m = clamp((max(1e-9, mean(exposure * c * Filmic0.w)) - x) * z)`
  (exposure from the 1x1 exposure texture's x, Filmic0.w = 1/W of the blended filmic set) and writes `m * max(c, 0)`
  (0 for NaN/inf).
- **Chain** (fn_2d5d70, the path with airy disabled): four levels, each a 0x56 downsample of the previous level and N x
  (0x60, 0x61) blur passes (fn_2d4940; N = 1, 1, 2, 2). Then three 0x62 composites from the smaller level into the
  next larger one with BloomParams = (0, 0, 0, `bloom.blurblendmult.large / med / small` = 0.5, 2.0, 1.0;
  0x2884d90/94/98, written by fn_305fc0), a final blur of level 0, and a 0x62 composite (w still `small`) into the
  bloom buffer. The composites do not blend: each overwrites its target, so the bloom buffer holds the blurred level 3
  times 0.5 x 2.0 x 1.0 x 1.0, and the three larger levels only serve as intermediate targets.
- **Pass states** (fxdb effect `postfx`, after the sampler records; the blit fn_2c5360 sets no state of its own): u32
  count + rasterizer records (1), depth-stencil records (2), blend records (4: u32, then 8 render targets x [enable,
  src, dst, op, srcA, dstA, opA, write mask] in D3D11 enum values; 0 off, 1 ONE+ONE, 2 DEST_COLOR x src, 3 SRC_ALPHA /
  INV_SRC_ALPHA), samplers (u32 15, 36 bytes each), 4 x u32 not decoded, u32 pass count (157), then one 24-byte
  record per pass: [u8 VS, PS index into the effect's program lists][6 x 0][u8 rasterizer, depth, blend, ?][12 bytes
  not decoded]. Technique t is record t (PS list position = program number - 9442); records up to 112 hold PS
  index t + 1, 113 reuses PS_DepthEffects, from 114 on record t holds index t (114 PS_LensDistortion, 115
  PS_LensArtefacts, 116 PS_LensArtefactsCombined, 117-119 PS_LightStreaksBlurLow/Med/High). 0x62 PS_BloomComposite,
  0x7f, 115, 118, 119: blend 0; 0x63 BloomComposite_SeeThrough, 116, 117: blend 1; PS_Bloom_Min: blend 3.
  PS_DepthEffects (fog) also carries blend 0 though it must blend, so 0 may mean "keep the code's state". The bloom
  chain's code state is blending off either way: fn_2d5d70 first calls fn_2c3870, which binds the blend state
  0x2884dbe (created in fn_2cf060 @0x2cf8cb: render target 0 enable 0) with blend factor 1 and sample mask -1, and
  no blit in the chain (fn_2d4940, fn_2d4fe0, fn_2c5360) changes it.
- **Composite bloom input** (fn_2ebd10 0x2f2fca-0x2f438f): r14d = settings object 0x1429c8818 field +0xb8 (capped at
  1 in one display mode). Above 0, fn_2d5d70 runs the chain into the bloom buffer 0x2ed3008 (into [0x143d6aa10] with
  its last argument 1 when the viewport flag at +0x2 is set) and the composite's BloomTexture (handle 0x2ed2d9c,
  bound inline at 0x2f438f) is that target's texture ([rt + 8] + 0x30); at 0 it is g_BlackTexture (0x144819b48,
  copied from 0x144f07120 at 0x141c16ea1, named at 0x141f2c135).
- **Composite** (PS_Composite 09453 with VS_PassthroughComposite 02784): `hdr * globalScalars3.w + bloom * 0.25 *
  BloomParams.y / exposure` (VS TEXCOORD.w = 1/exposure), before the vignette and the exposure multiply; when y < 0 it
  blends towards `globalScalars3.w * bloom` by |y| instead (airy only).
- **Lens artefacts** (fn_296960, after the bloom chain; live constants from gta_postfx_peek.py --lens at three shots,
  10-02): fn_309940 gives the lens object (global 0x2e9e9c8) its ghost sources +0xa0..+0xb8 = the bloom buffer
  0x2ed3008 and levels 1..3 (fn_2c9530 @0x2ca42e), level targets +0xc0..+0xd8 (0x2ed3100.., 1/2..1/16), streak
  targets +0xe0..+0xf8 (0x2ed30d0.., 1/2..1/16), the lens target +0x100 (0x2ed3170, 1/2) and its passes (+0x114 115,
  +0x118 0x62, +0x11c 117 118 119 116; 120-122, the Half variants, when 0x2ed30c0 is set). fn_296960 clears the
  lens target and calls fn_2972b0 per enabled ghost of lensartefacts.ymt (8 ghosts, imported into `lensartefacts`):
  Params0 (scale, offset), Params1 (intensity, fade axis, fade start, end), Params2 (ARGB colour / 255), TexelSize of
  the source; the target is the lens target when the ghost's streak field is 4, else its level target, after which
  fn_298b90 picks the direction pair from the streak field (0 (-1, 0) / (1, 0), 1 vertical, 2, 3 diagonals) and
  fn_29a660 runs per direction: LightStreaksColorShift0 = the ghost colour (fn_1ede470), LightStreaksBlurDir (dir, 4 /
  32 / 64, 2), Params1 again; Low from the ghost target into +0xe8 (1/4), Med into +0xf0, High into +0xf8, then three
  0x62 composites with BloomParams (0, 0, 0, 1) from 1/16 up to the lens target. Ghosts 0-6 (streak 4) are mirrored
  ghosts in blue; ghost 7 (scale 1, buffer 0, streak 0) is a horizontal streak. The paired Combined path
  (fn_298010, [lens + 0x1a2]) does not run. The blend of the ghost and streak draws is not decoded (fn_2972b0 binds
  the lens object's state, fn_119c940 with +0x16a); the engine adds the ghosts and the composites and overwrites with
  the blurs. Composite: `+ lens * mix(P0.z, P0.w, clamp((TEXCOORD.z - P0.x) * P0.y)) * P2.w` with TEXCOORD.z the
  exposure multiplier, P0 = (postfx_exposure_min, 1 / (|max - min| + 1e-6), lens_artefacts_min_exp_intensity,
  lens_artefacts_max_exp_intensity) and P2.w = lens_artefacts_intensity (fn_2ebd10 @0x2f396f; vars 201-203 via
  postfx block +0x3f0..+0x3f8, fn_2e06b0 @0x2e2821); live P1.x = 1 (lens + 0x10, not traced).
- **Light rays** (screen-space, "SSLR"; gta_postfx_peek.py at persp_from_east 19:30 and two cameras facing the sun,
  10-02; no other peeked frame draws them). Not ported: they add nothing (below). fn_2e06b0 @0x2e2949 (flag
  0x2ecfb10 set): the sun direction (block +0x230) projected to NDC gives `fade = 1 - min(1, max(|x|, |y|) /
  1.3)^3` (0 behind the camera); block +0x210..+0x218 = light_ray_col * light_ray_mult * fade (equal to the live
  lightrayParams to 5 digits at fades 0.864, 0.988, 0.9999), +0x21c..+0x228 = light_ray_dist, add_reducer,
  blit_size, length; the rays run when the faded colour sum is above 0. fn_2ebd10 then (0x2fd500-0x2fe35b):
  - pass 0x45 PS_SSLRMakeCutout_TAA (09512) into "SSLR Cutout" 0x2ed3078 (256 x 256): `BloomTexture.x *
    PostFxTexture2.w`, PostFxTexture2 the TAA sky mask (PS_Temporal 09643 and PS_TemporalSkyMask 09644 write
    depth == 0, temporally filtered, to alpha); 0x46 / the tiled 0x47 (fn_2ff410, 0x2888734) are the other cutouts.
    BloomTexture there is "SSLR Intensity": the texture bind log (gta_postfx_peek.py --textures) has bloom level 1
    bound at 0x2f778b, then the frame passes 0x2f8024 (a pfx_set return) and 0x2f802b binds SSLR Intensity inline
    before the cutout. Only this chain writes SSLR Intensity, so from a cleared start the rays stay 0. The oracle
    agrees: rays seeded at 1 (or cut out of bloom level 1) light the buildings' faces by 5-11 red levels at 200-400 px
    from the sun, where GTA's frame differs from the engine's by under 1;
  - pass 0x48 PS_SSLRExtrudeRays (09515, VS 02828) into "SSLR Intensity2" 0x2ed3068 (W/4 x H/4, cleared, blend off),
    a 4-vertex strip at sslrCenter = camera + 10 sun direction +- blit_size along the camera's right and up (camera
    +0xc0, +0xd0, +0xf0 at 0x2f7bc4): 15 cutout taps from the pixel towards the sun at steps (sun - uv) / 15 *
    length / 10, offset by the 3 x 3 dither `(fract(x/3) * 3 + 1 + fract(y/3) * 9) / 9`, weighted 1.5 - 0.06 (i + 1);
    `pow(max(max(c / 10, (1.5 c + sum) / 16.8) * 0.5 * (1 - |quad position|), 0), 1/4)`;
  - 0x60 / 0x61 GaussBlur9x9 into "SSLR Intensity" 0x2ed3070 and back into Intensity2. The three targets are format
    2 at 8 bits (fn_2c9530 @0x2ca607; the bloom chain's are 0x1f at 32), so each pass clamps to 0..1.
  sslrParams = (add_reducer, length, 1, block +0x404 10000) (@0x2f797d; z stays 0 when the rays do not run). The
  composite (09492) adds `SSLRTex.x^8 * lightrayParams.xyz` (Intensity2 at the lens-distorted uv, lightrayParams x 4
  at @0x2fe367) to the HDR before the lens and bloom terms. fxdb resource records name the textures ([02 01 reg]
  + joaat): 09512 PostFxTexture2 t14, BloomTexture t25; 09515 SSLRTex t31. Handles: BloomTexture 0x2ed2d9c,
  PostFxTexture2 0x2ed2d60, SSLRTex 0x2ed2cd4.
- The airy bloom struct at 0x2ecff50 (fn_307380: enable, downsampledInput, `bloom.airy.weight%d` x 8, colours) is
  disabled (enable 0 in visualsettings and the dump). Its colour keys are looked up as `bloom.airy.color%d.*` while
  visualsettings.dat spells them `colour`, so they never load.
- Inferred, not traced: the CalcBloom0 source (a stack slot in fn_2ebd10, taken to be the full-resolution HDR target) and TexelSize there (1 /
  screen). The engine uses RGBA16F for the chain.

## 10. Sky (sky_system_locals, main pass)

The sky table is the object at `sky + 0x60`. fn_b745e0 creates its entries: per shader variable a handle byte, then the value
at handle + 0x10 (vectors) or + 4 (scalars). Timecycle frame offsets below are variable index x 4 into `[0x14481c8c0]`.
Per frame, fn_b1cca0 calls four functions in turn:

1. fn_1c2cd60 copies the frame into the table: the azimuth east / west / transition colours (sky_azimuth_*_col_rgb, the
   value slot holding (r, g, b, r)) and their `_inten`; sky_azimuth_transition_position; the zenith and zenith-transition
   colours and their `_inten`; sky_zenith_transition_position, _east_blend, _west_blend and sky_zenith_blend_start; sky_hdr;
   sky_sun_col; sky_sun_disc_col; sky_sun_disc_size; sky_sun_hdr; sky_sun_miephase, _miescatter and _mie_intensity_mult;
   and the moon, star and cloud variables. When the script flag at F+0x750 is set, the sun colour comes from packed bytes at
   F+0x754 instead (not ported). fn_1c2d280 copies the sun and moon directions (F+0x6d0, F+0x6e0).
2. fn_b73f70 derives the following values (the constants were read from the dump):
   - `zenithConstants = (zenith_transition_position, east_blend, west_blend, 1 - zenith_blend_start)`
   - `g = -0.49 - 0.5 * sky_sun_miephase`
   - `sunConstants = (2g, g^2 + 1, (1 - g^2) / (g^2 + 2) * 1.5 * sky_sun_miescatter / 1000, sky_sun_mie_intensity_mult)`

   It also computes the cloud terms and the lunar cycle.
3. fn_b75d00 uploads the table. Each colour goes through fn_b78570 as `intensity * c * c`, using the timecycle colour
   squared. For the other entries:
   - `hdrIntensity = sky_hdr * s`
   - `sunColorHdr = sky_sun_col^2 * sky_sun_hdr * s`
   - `sunDiscColorHdr = sky_sun_disc_col^2 * sky_sun_hdr * s`

   `s = 1`, except in pass 3 (reflections), where it is the value at table + 0x188.
4. fn_b776f0 places the sun and moon on the dome:
   - `sunPosition = sun_dir * 20000 + (cam.x, cam.y, horizonLevel)`
   - `SunDirection = normalize(sunPosition)`
   - The moon is computed the same way.

The dome's world matrix is a uniform scale of 20000 translated to `(cam.x, cam.y, horizonLevel)`, where
horizonLevel is the global at 0x1441526a4 and is also uploaded as `horizonLevel`. The value in the process dump is 0,
and its writer was not found. The shader formulas are in vs_sky_normal_sun_moon (03007) and ps_sky_normal_sun_moon (09748):
- The azimuth gradient uses `sqrt(0.5 - 0.5 x)` from east to west.
- The zenith blend uses `|z - horizonLevel|`.
- The sun glow is the Cornette-Shanks phase function with sunConstants, peaking towards SunDirection.
- The fog colour and alpha are the same as PS_DepthEffects, evaluated at the dome point.

`tc_constants.py` section `sky_system_locals` and `lighting.cpp` compute the main-pass values. The sun and moon
discs, the moon and stars, and the sky plane are read in the writer but not ported.

### Clouds

fn_b73f70 and fn_b75d00 (s = 1 in the main pass) give, from the sky_cloud_* timecycle variables:
- `cloudConstants1 = (base_strength, density_mult, density_bias, fadeout)`
- `cloudConstants2 = (shadow_strength, offset, overall_color, cloud_hdr)`
- `cloudConstants3 = (dither_strength / 1024, 0, 0, 0)`
- `cloudDetailConstants = (edge_strength, cloudgen.edge.detail.scale (16), overall_strength, cloudgen.overlay.detail.scale (8))`
- `smallCloudConstants = (small detail_scale, detail_strength, density_mult, density_bias)`
- `smallCloudColorHdr = cloud_hdr * small_col` (not squared)
- `cloudMidColour = mid^2`, `cloudBaseMinusMidColour = base^2 - mid^2`,
  `cloudShadowMinusBaseColourTimesShadowStrength = (shadow^2 - base^2) * shadow_strength`
- `sunColor = sky_sun_col^2`, `moonColor = sky_moon_col^2`
- `effectsConstants = (sun_influence_radius, sun_scatter_inten, moon_influence_radius, moon_scatter_inten)`
- fn_1c2d2c0: `noiseFrequency, noiseScale, noiseThreshold, noiseSoftness, noiseDensityOffset` =
  `sky_cloud_gen_{frequency, scale, threshold, softness, density_offset}`

Time-dependent entries (t = float of the render frame's double +0x728 = timecycle +0x2488, the day count of section 5:
days from 2000-01-01 to the clock date (fn_1412b8140) plus the time of day / 24; table +0x4c8 holds its float):
- `speedConstants = fmod(t * cloud.speed.{small, overall, edge} / 11 + 0.5, 1)`, `.w = .x`.
- `lunarCycle = (-sin a, cos a, 0, sin a)`, `a = fmod(t, 27) / 26 * 5.6 - 2.9` (frame +0x724 overrides when >= 0).
- (game state, read per shot by `gta_lights_peek.py` sky_state) `noisePhase += frametime * cloud.speed.large * 1e-4 * normalised wind xy`, mod 1 (fn_b77b80).

fn_b1cca0 picks the technique variant: clouds when `density_mult > density_bias` or (`small detail_strength > 0` and
`small density_mult > small density_bias`); sun when sky_sun_hdr >= 1e-4 and the sun direction z >= -0.1; moon likewise
with sky_moon_iten. Stars when sky_stars_iten >= 1e-4.

The cloud shader samples PERLIN_NOISE_MAP, a 512x512 target drawn every frame by ps_perlin_main (09807) from
basePerlinNoise3Channel with the noise* values, and draws the skydome.ydd mesh (scale 20000, centred at
(cam.x, cam.y, horizonLevel)). tc_check covers the timecycle-derived cloud values (599 conditions, 371,380 values,
0 differences).

## 11. Not determined

- Exact projection-dependent `globalFogParams[0].z` and the thread flag `globalFogParams[0].w`.
- globalScalars.xyzw, globalScalars2.xyz, gReflectionTweaks.
- ExposureParams0..3, Gamma, and the adapted exposure that drives the Filmic blend.
- Sky: horizonLevel's writer (0 in the dump), the disc, moon, star and sky plane terms (read, not ported).
- fn_2a9ab0 branch in the sun function, the cutscene override fn_b9a940, interior factors and night vision.
- Whether the settings byte 0x481c940 is 0 during normal play (it selects the 0.33 vs 0.03 minimum light z).
- The small double-rounding difference between the game's `atof` -> double -> float and the importer's
  direct float parse (affects values within one float32 ulp of a float16 truncation boundary).

## 12. Tool

```
volumes/.venv/bin/python engine/tools/tc_constants.py EXTRASUNNY 12:00 [--region URBAN] \
    [--next-weather CLOUDS --weather-blend 0.3] [--mod NAME:STRENGTH] [--box-mod NAME:STRENGTH] \
    [--date 2013-09-17] [--cam-z 30] [--low-sun] [--exposure 0.5]
```

Reads `data/engine/cache/timecycle.tsc` (weathers, samples, modifiers, visualsettings, time.xml) and the
var table from the exe dump. Prints JSON with the inputs, the sun/moon state, every constant above, the list
of constants not computed, and all 429 timecycle variables after the full update. `--mod` applies at the
script-modifier stage (after the sun), `--box-mod` at the world-box stage (before the sun). The default date
2011-01-01 is the clock date in the dump; the moon position and phase depend on it.
