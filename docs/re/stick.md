# StickWorldDirection 0x144e060

The left stick as a world direction, magnitude and angle. Port: `port/input/stick.cpp`,
`msm2::stick::StickWorldDirection` (`port/include/msm2/stick.h`). Tests: `input_stick_oracle` (helpers run
against the exe's machine code) and `input_stick` (recorded calls, `harness/hook/specs/testset/stick.spec`).

## Signature

`Vec3* 0x144e060(Vec3* out, Actor* actor, float* mag, float* ang, bool a5, float a6, float a7,
const Vec3* a8, u32 a9, u32 a10, bool a11, bool a12, u32 a13)`

| arg | meaning | values seen |
|---|---|---|
| a5 | re-level the camera basis to up whenever \|fwd . up\| <= 0.98 (else only below 0.8) | 1 at every call site |
| a6 | Input_Axis averaging window (s) | 0, 0.02, 0.08, 0.1, 0.14 |
| a7 | radial dead zone floor | 0, 0.02, 0.08, 0.12 (g 0x99c1824), 0.16 |
| a8 | up vector; null = component 0xc22ae20 +0x2f8, (0,1,0) without it | non-null at 0x113d363, 0xf5dad3 |
| a9, a10 | input actions of the x and y axes | always 0x4453c00, 0x73420c96 (move stick) |
| a11 | skip the scripted-stick override | 1 at 0x10e3cc6 |
| a12 | snap the angle toward the 4 stick axes | 1 except 0x10e3cc6 (mostly 0) |
| a13 | action whose held binding halves the magnitude | 0xcf8dea56 at 0x14291d7, 0x1414545 |

Survey: `dev/harness-stick1` (swing_walls pad), 21,645 calls from 18 call sites.

## Flow

1. Override: if `!a11` and (a9, a10) is the move stick and the actor has component 0xb1f41a0, return its
   stored direction (+0x48), magnitude (+0x58) and angle (+0x54) (0xf3f6d0).
2. Fallback = transform row 2 / scale z (`[actor]+0x20`, `+0x78`; 1/s only when s > 0), (0,0,1) without a
   transform. No input component 0xb1e7120: return the fallback, mag/ang untouched. No device
   (`+0x50`) or input lock (`[0x14a196420+0x34] >= *0x1499e83a0`, 0.8): mag = ang = 0, return the fallback.
3. Stick read 0x348a9e0(device, a9, a10, a6, &mag, &ang, 0.01, 0.99, a7): `x = Input_Axis(a9)`,
   `y = Input_Axis(a10)` (0x348aad0: time-weighted average of the binding's history over a6 seconds, the
   largest |value| over bindings; not ported, an input of the port), dead zone 0x348ad30, `ang = Atan2(x, y)`,
   `mag = min(sqrt(max(y*y + x*x, 0)), 1)`.
4. Dead zone 0x348ad30(x, y, inner 0.01, outer 0.99, dz): if |x| >= 0.99, `x = ±sqrt(max(1 - y*y, 0))`
   (sign of x), else the same for y. With the radial switch (byte 0x14bb50cf9) set: below magnitude
   `max(inner, 1e-4)` both axes are 0; otherwise `(s, c) = sincosf(Atan2(x, y))` (CRT 0x5067a80) and each
   axis is remapped `sign * Sat((|v| - dzv) / (outer - dzv))` with `dzx = max((1-|c|)*inner, dz)`,
   `dzy = max((1-|s|)*inner, dz)`; when |outer - dzv| <= 1e-4 the result is 0 / 0.5 (|v| == dzv) / 1.
5. a13: if non-zero and its binding (0x29e1050) reads held (0x29de910(device, binding, 0)), `mag *= 0.5`.
   *mag and *ang are written here (ang before the snap).
6. Up = a8 or the actor's up. Basis 0x144d500(actor, a5, &up) over the camera rows 0x144d370 (camera component
   0xb21fd70 via 0x105d7d0, else actor transform rows over scale):
   `d = (u.y*f.y + u.x*f.x) + u.z*f.z`. |d| > 0.98: `v = d >= 0 ? -row1 : row1` minus its up component,
   `Norm`, `BasisFromDir(v, up)`. Else when |d| < 0.8 or a5: rows (row0 x up rebuilt) = (r2 x up', up, row0 x
   up) then 0xdec1d0 (r0 = Norm(r1 x r2) flipped toward the old r0, r2 = Norm(r0 x r1) flipped toward the old
   r2, r1 = Norm(r1)).
7. a12: `ang' = 0x3489b70(ang, 1.05, 4, 0)`: sector width W = 2pi/n; `t = WrapPi(ang + W/2 - off)` (+2pi if
   negative), `i = floor(t/W)`, centre `c = WrapPi(i*W + off)`, `u = Sat(|t - (i+0.5)W| / (W/2))`,
   result `WrapPi(powf(u, 1.05) * WrapPi(ang - c) + c)`: a slight pull toward the 4 stick axes.
8. Direction 0x348b030(basis, up, ang'): side and forward rows with their up component removed, `Norm`ed;
   `Norm(side*sin + fwd*cos)` with `SinCos` 0x3126ed0. Returned when mag > 1e-4, else (0,0,0).

## Verification

- `input_stick_oracle 20000000` (2026-10-01): DeadZone, SnapAngle, StickDirection, Orthonormalize,
  CameraBasis, 20M random finite inputs each against the exe's code (0x348ad30, 0x3489b70, 0x348b030,
  0xdec1d0, 0x144d500 through a fake actor), 0 mismatches. Mutations (basis threshold 0.97, step value 0.4)
  are caught.
- `input_stick` on `dev/harness-stick1`: 21,645 calls, 71,184 checks (dir, mag, ang, camera basis),
  0 mismatches.
