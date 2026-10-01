# Swing release (swing -> HeroStateSwingJump)

RVAs throughout. Decompilations: `re/decomp.sh 1338830 1338120 111a4b0 1330070`.

Status: ComputeRelease is ported bit-exact in `port/state/release.cpp` (test `state_release`, 0
mismatches on the dev sessions, see `docs/log/port-state.md`); the port is the reference where it differs
from the pseudo-code below. Corrections found while porting:

- The third output is the jump gravity, not an id: `0xf2fcf0(actor)`, the hero gravity from the
  traversal tracker, written in both the weak and the full branch.
- Pitch-dependent jump boost: `f = angle < JumpBoostPitchLowMax (or unordered) ? LinearStep(angle,
  LowMin, LowMax) : angle > HighMin ? 1 - LinearStep(angle, HighMin, HighMax) : 1`.
- The minimum vertical speed is `VertFloorJump` for automatic releases and `VertFloorRelease` otherwise,
  in both the steep and non-steep paths.
- -57.2958 is 0xc2652ee0.
- TransitionSwingJump is ported in `port/state/swing_jump.cpp`; its data layout is in
  `swing-state-machine.md`.

## Flow

1. `HeroStateSwingLocal::CheckTransitions` 0x1330070 decides to release (conditions in
   `swing-state-machine.md`, step 10).
2. `0x1338830 ComputeRelease(this, bool autoRelease /*arc==1*/, bool lineBroken, bool requested
   /*arc==2*/, Vec3* outVel /*this+0x628*/, float* outGravity /*this+0x624*/, u32* outId)`.
3. `0x1338120 ChooseReleaseAnim(this, autoRelease, lineBroken, Vec3* vel, float gravity)` returns an
   animation hash and triggers release audio events; it does not change motion. Ported in
   `port/state/swing_release_anim.cpp` (lineBroken is never read). `angle = NegElev(+0x5bc) * -57.2958`,
   `rise = vel.y > 0.001 ? vel.y / gravity : 0`; config `L0, L1, H0` = HeroSwingConfig +0x128, +0x12c, +0x130.
   Events are 0x2a3eea0(0x14bb51c20, hash, actor handle, ...) followed by writes of event +0x138, +0x13c;
   "default" is 0x13311d0(this, 0, 0) with both 0.

   | angle | auto: id, event hash, +0x138, +0x13c | manual: id, event |
   |---|---|---|
   | `!(angle >= L0)` | 0x34910153, default | `!(|mover+0x440| >= 8)` ? 0xcfb6e26f : 0x97909e70, default |
   | `!(angle >= L1)` | 0x34910153, 0x3f77347e, 1, 0 | 0x97909e70, default |
   | `angle > H0` | 0x70128191, 0xbfd0639a, 1, 2 | 0xd2d6f17c, 0xe386aee5, 0, 2 |
   | otherwise, `rise > 1 && !+0x61f` | 0xaa6e378f, 0xe5b5a000, 1, 1 | 0x4dc416b4, 0xa8c72762, 0, 1 |
   | otherwise | 0x6b092d6d, 0xe5b5a000, 1, 1 | 0x6466fa89, 0xa8c72762, 0, 1 |

   Every event gets `+0x08 |= 0x600`, `+0x18 |= 0x600`. With facing mode `+0x6a4 == 4` and processor
   `0.7 < +0x2dc < 0.85`: id = processor `+0x2e1` ? 0xad6c7fb4 : 0x047df88e. Override: when the entity
   entry 0x28b6720(0x14ba9da60, handle of [cache+0x50]+0x70) exists and its first dword equals `+0x708`,
   automatic releases return `+0x704` if nonzero, manual ones use `+0x700` if nonzero. Test set: 112
   releases, all branches except the manual fast-rise id and the facing-mode-4 ids; 17 with the override.
4. If swing mode `+0x6a4` is 2 or 3 the velocity's first component is overwritten with -0.0f
   (0x80000000), +0x62c = -0.1, +0x630 = -0.0, anim id 0xaa782917, and gravity comes from
   `0xf2fcf0(actor)` (fixed release used by those modes).
5. `HeroTransitionManager::TransitionSwingJump` (vtable +0x3c0) 0x111a4b0
   `(tm, Vec3* vel, ReleaseData* d, char animMode /*0xff = default 0x11*/, u32 flags)`: facing =
   normalized horizontal part of `vel` (falls back to `tm+0x700` when all of |x|,|z| <= 0.01),
   builds HeroStateSwingJump data (0x1387960), copies the velocity into the jump via 0x12ded50 with the
   MoverStandard +0x60c block, and requests ClassInfo 0xb2544a0 `HeroStateSwingJump`.
6. `HeroStateSwingJumpLocal` (ClassInfo 0xb2545a0) reuses the generic jump driver: motion
   0x12f0380, update 0x12f08d0 (via batches 0x1387ab0 / 0x1387b20). The jump integrates the release
   velocity with the release gravity; see the jump notes when documented.

Recordable: after a release frame, `HeroStateSwingLocal+0x628` (Vec3) = release velocity,
`+0x624` = release gravity, `+0x60c` / `+0x610` = blend times, `+0x618` = release angle (degrees).

## Helpers

- `0x424bc0 LinearStep(x, a, b)`: `d = b - a`; if `|d| > 0.0001`: `clamp((x - a) / d, 0, 1)`;
  else `x < a ? 0 : (a < x ? 1 : 0.5)`. (high, disassembly)
- `0x4c15d0 Pitch(v)`: `h = robustLength(v.x, v.z)`; returns `-atan2(v.y, h)` with the engine atan2
  0x3126910. (high)
- `0x1337be0 EvalAngleCurve(angle, curve, param)` (medium; uses powf).

## ComputeRelease 0x1338830 (medium: from decompilation, constants checked in the decompiler output)

Config sources: `trk = cache->HeroTraversalTracker (cache+0x250)` (fields named `trk+off`),
`tun = 0x107dd00(cache+0x80 component)` = `HeroSwingConfig` (fields `tun+off`). Field names from the
reflection descriptors (high, full table in `config.md`):

| Offset | Field |
|---|---|
| tun+0x128 / +0x12c | ReleaseAngleLowStart / ReleaseAngleLowFinal |
| tun+0x138 / +0x13c | JumpFromFallHorzDamp / JumpFromFallHorzMin |
| tun+0xbb0 / +0xbb4 / +0xbb8 | ExitAngleModData.RedirectSpeedSlow / RedirectSpeedFast / RedirectSpeedBias |
| tun+0xbc0 (+0xbc8 count) | ExitAngleModData.RedirectZonesSlow: `SwingJumpRedirectZone[]`, 0x20-byte elements: LineAngleStart +0x8, LineAngleEnd +0xc, ExitAngleStart +0x10, ExitAngleEnd +0x14, ExitBias +0x18 |
| tun+0xbd0 (+0xbd8 count) | ExitAngleModData.RedirectZonesFast (same element type) |
| trk+0x588 / +0x58c | ReleaseParams.HorzBoostData.ReleaseBoostXZ / ReleaseBoostAltMin |
| trk+0x590 | HorzBoostData.JumpBoostXZ |
| trk+0x594 / +0x598 / +0x59c / +0x5a0 | HorzBoostData.JumpBoostPitchLowMin / LowMax / HighMin / HighMax |
| trk+0x5b0 / +0x5e0 / +0x610 / +0x640 | VertBoostData.ParamsFall / ParamsLow / ParamsMid / ParamsHigh (`SwingReleaseParamSet`: ExitAngle +0x8, FullAngleWidth +0xc, SwingSpeedMin/Max +0x10/+0x14, JumpBoostMin/Max/Cap +0x18/+0x1c/+0x20, VertFloorRelease +0x24, VertFloorJump +0x28) |
| trk+0x678 / +0x6a0 / +0x6c8 | ReleaseGravityData.LowData / MidData / HighData, so ExitAngle is at +0x680 / +0x6a8 / +0x6d0 (`SwingReleaseGravityPoint`: ExitAngle +0x8, SpeedSlow +0xc, SpeedFast +0x10, ReleaseGravitySlow/Fast +0x14/+0x18, JumpGravitySlow/Fast +0x1c/+0x20) |
| trk+0x6f0 | ReleaseParams.JumpLockoutTime ("time after attachment before jumps can be performed") |

```
v = MoverStandard.GetVelocity(excludePlatform = true)          // cache+0xf8, vf16
angle = Pitch(this+0x5bc) * -57.295776f                        // = atan2(dir.y, |dir.xz|) in degrees
speed = robustLength(v)
this+0x618 = angle
out = v

if (autoRelease && global byte 0x99e81e8) {
    a90 = angle + 90
    c0 = EvalAngleCurve(a90, curve(tun+0xbc0), tun+0xbc8)
    c1 = EvalAngleCurve(a90, curve(tun+0xbd0), tun+0xbd8)
    k  = powf(LinearStep(speed, tun+0xbb0, tun+0xbb4), tun+0xbb8)
    target = (c1 - c0) * k + c0
    n = v / robustLength(v)                                     // skipped if v == 0
    axis = (n.z, 0, -n.x)
    out = rotate(out, quat(axis, (target - a90) * -0.017453292))  // 0x31235c0, 0x31297d0
    angle = target - 90; this+0x618 = angle
}

steep = tun+0x128 <= angle
if ((time >= trk+0x6f0 ? (!steep && !autoRelease) : !steep) || lineBroken) {
    // weak release: keep at most a quarter of the gain over the swing's vertical speed
    if (this+0x59c < out.y) out.y = (this+0x59c - out.y) * 0.25 + out.y
    *outGravity = 24.0
    *outId = 0xf2fcf0(actor)
    this+0x60c = 0.5; this+0x610 = 0.33 (0x3ea8f5c3)
    return
}

curve = select by angle:                                        // 0x141f92b80 copies a curve block
    steep: angle <  trk+0x5e8 + trk+0x5ec          -> trk+0x5e0
           angle >  trk+0x648 - trk+0x64c          -> trk+0x640, this+0x61d = 1
           otherwise blend 0xf2ec10 between (trk+0x5e0, trk+0x610) or (trk+0x610, trk+0x640)
    not steep: trk+0x5b0, and horizontal speed limit:
           hs = robustLength(out.x, out.z)
           if (hs > tun+0x13c) {
               m = max(tun+0x13c, hs * tun+0x138)
               w = clamp((|angle| - 20) * 0.028571429, 0, 1)
               s = (m / hs - 1) * w + 1
               out.x *= s; out.z *= s
           }
// curve fields used below: e0, e4, e8, dc, d8, d4, d0 (local copy at stack 0xd0..0xe8)

if (autoRelease) {
    t = LinearStep(speed, curve.e8, curve.e4)
    bonus = (this+0x61d && this+0x72b) ? 6 : 0
    out.y += min(bonus + (curve.dc - curve.e0) * t + curve.e0, max(curve.d8 - out.y, 0))
}

if (out.y > 0 && !requested) {
    hs = robustLength(out.x, out.z); d = normalize(out)
    k = max(min(d.y * trk+0x588, max(1 + this+0x604 - hs, 0)), trk+0x58c - hs)
    out += normalize((out.x, 0, out.z)) * k
    if (autoRelease) {
        f = angle < trk+0x598 ? LinearStep(angle, trk+0x594, trk+0x598 /*xmm2 carried, verify*/) :
            angle > trk+0x59c ? 1 - LinearStep(angle, trk+0x59c, trk+0x5a0) : 1
        f *= trk+0x590
        f *= perk multiplier (component ClassInfo 0xb6b7710 -> 0x1596290(...)+8) if present
        out += normalize((out.x, 0, out.z)) * f
    }
}
out.y = max(autoRelease ? curve.d0 : curve.d4, out.y)          // minimum release vertical speed

// gravity: piecewise blends by angle and speed (all trk fields)
*outGravity = trk+0x68c
if (angle >= trk+0x6a8) {
    a = LinearStep(angle, trk+0x6a8, trk+0x6d0)
    s1 = LinearStep(speed, trk+0x6ac, trk+0x6b0)
    s2 = LinearStep(speed, trk+0x6d4, trk+0x6d8)
    lo = autoRelease ? lerp(trk+0x6bc, trk+0x6c0, s1) : lerp(trk+0x6b4, trk+0x6b8, s1)
    hi = autoRelease ? lerp(trk+0x6e4, trk+0x6e8, s2) : lerp(trk+0x6dc, trk+0x6e0, s2)
    g = (hi - lo) * a + lo
} else {
    a = LinearStep(angle, trk+0x680, trk+0x6a8)
    s = LinearStep(speed, trk+0x684, trk+0x688)
    lo = autoRelease ? lerp(trk+0x694, trk+0x698, s) : lerp(trk+0x68c, trk+0x690, s)
    hi = autoRelease ? lerp(trk+0x6bc, trk+0x6c0, s) : lerp(trk+0x6b4, trk+0x6b8, s)
    g = (hi - lo) * a + lo
}
// lerp(a, b, t) is written as (b - a) * t + a

// apex control, keeps time-to-apex T = vy / g
if (this+0x3d0 == 1e30) {                                       // no height cap
    if (this+0x71c > 0.0001) {
        T = out.y / g;  H = out.y * T - T * T * g * 0.5
        out.y *= (LinearStep(angle, 0, 30) * this+0x71c + H) / H
        g = out.y / T
    }
} else {                                                        // cap apex at world height this+0x3d0
    T = out.y / g;  H = out.y * T - T * T * g * 0.5
    if (pos.y + H > this+0x3d0) { out.y *= (this+0x3d0 - pos.y) / H; g = out.y / T }
}
*outGravity = g

// blend times
b = min(max(max(out.y / g, 0.1) * 1.25, 0.1), 2.0)
this+0x610 = (angle < tun+0x12c || !autoRelease) ? 0.35 : min(b, 1.35)
this+0x60c = max(b, this+0x610 + 0.0001)
```

The operation order inside each expression follows the decompiler output and must be re-checked
against the disassembly before porting (`python3 re/disasm.py -a 1338830`).

Open items: the exact rotation axis construction in the autoRelease branch, the curve block layout
(`0x141f88f80` constructor, `0x141f92b80` copy), the `+0x604` field, and the generic jump motion
0x12f0380 that consumes the release velocity and gravity.
