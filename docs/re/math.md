# Shared math: engine helpers and CRT math (RE notes for `port/include/msm2/math.h`)

Binary: `Spider-Man2.exe` v1.131.0.0, RVAs. Disassembly of every function below: `data/re/math/<rva>.asm`
(`python3 re/disasm.py -a <rva>`). All listed functions are verified against the original machine code by
`tests/math/oracle.cpp` (see "Verification").

## Conventions found in the code

- AVX scalar float (`v*ss`) or double (`v*sd`), no FMA, true `vdivss`/`vsqrtss`.
- `vmaxss a, b` returns `b` if either is NaN (and for ±0 ties); `vminss` likewise. Ported as
  `fmax_sse(a, b) = a > b ? a : b`, `fmin_sse(a, b) = a < b ? a : b` with the original operand order.
- Branchless selects `vcmpXXss` + `vblendvps` are ported as C ternaries with the same predicate
  (`cmplt`/`cmple` are false for NaN; `cmpneq` is true for NaN).
- `comiss` + `jbe`/`jae` branches: `jbe` taken for `<=` or unordered, `jae` taken for `>=` ordered.
- `ucomiss` + lone `jne`/`je` (MSVC `/fp:fast` style, 0x3113210): unordered compares as **equal**.
- Constants are read from the binary and written as bit patterns (e.g. the double 0.033333333 in
  SpringStep is `0x3fa111110e340f15`, not 1/30).

### Strict arithmetic (`msm2::sf`, `msm2::sd` in math.h)

With two NaN operands, `vaddss dst, a, b` returns `a`'s NaN (quieted); with one NaN operand it returns
that one. So the NaN sign and payload of a result depend on the operand order of every `+`/`*`, on
whether a negation was a separate xor or was folded into a subtraction, and on which operand a
`max`/`min`/blend passes through. Plain C++ does not keep any of that: clang's InstCombine
canonicalises commutative operands, folds `(-m) + a` into `a - m`, and folds `-(a - b)` into `b - a`,
even under `-ffp-model=strict`. Plain C++ ports were therefore bit-exact for every non-NaN result but
had NaN-sign/payload differences in 34 of 59 tests (clang build, before the change).

All code in `port/math/` (except the vendored Wine C code, which is compiled as the C that Wine
compiled) now uses `sf`/`sd`:

- `a op b` for `+ - * /` is one inline-asm `v{add,sub,mul,div}{ss,sd} dst, a, b`; source order is
  operand order, and the compiler cannot reorder, fuse or fold it.
- unary `-` is `vxorps` with the sign bit (never folded into a subtraction);
- `widen`/`narrow` are `vcvtss2sd`/`vcvtsd2ss`, `sqrt_ss`/`sqrt_sd` are `vsqrtss`/`vsqrtsd`,
  `floor_ss`/`floor_sd` are `vroundss/sd $1`;
- `fmax_sse(a, b)`/`fmin_sse(a, b)` keep the `vmaxss`/`vminss` rule (`b` on NaN or equal),
  `fabs_bits` clears the sign bit, comparisons go through `.v` with the original predicate.

`float → sf` is implicit and `sf → float` explicit, so a port written on `sf` cannot silently fall back to
plain float arithmetic. The `Vec3` operators in math.h are strict as well. Other ports get the same
guarantee by writing their arithmetic on `sf`, in the operand order of the disassembly.

Causes of the NaN differences found and fixed while converting (all counts are from the pre-strict clang
full run):

- operand commutation of `+`/`*` by the compiler (most functions: Len, Dist, Norm, NegElev, Rotate,
  Slerp, SlerpDir, the Basis/QuatToMat family, Inverse*, MatSlerp, QuatSlerp, ...);
- explicit negations folded by the compiler into the neighbouring subtract or multiply: MoveTowards
  (`(-m) + a` became `a - m`); the same pattern exists in ProfileStep (signed `±m`), InverseAffine
  (`-t` times the rows), FromYawNegPitch and RotToward, all of which pass since the conversion;
- sign of a propagated NaN: Asin (16777214 = every NaN input differed in sign; `±π/2 − q` rewritten by
  the compiler) and the SinCosF small path (8388607 = every NaN input of one sign);
- QuatToMat4 (0x311e5a0) had been written with the QuatToMat formulas; its own order is
  `(xy − wz) + (xy − wz)`, `((yy − xx) − zz) + ww`, `(zz − (yy + xx)) + ww` etc., now ported from its
  disassembly.

No difference was inherent; none remains.

## Engine helpers (port/math/vec.cpp, slerp.cpp)

| RVA | Port | Signature (original) | Notes |
|---|---|---|---|
| 0x4c1700 | `Len` | `float(const Vec3*)` | `m = max(max(|z|,|y|),|x|)`, `s = 1/m`, `sqrt(((sy)²+(sx)²)+(sz)²)*m`, `0<m ? r : 0` |
| 0x42a120 | `Dist` | `float(const Vec3* a, const Vec3* b)` | `Len(a-b)` |
| 0x38a3d0 | `Norm` | `Vec3*(Vec3* out, const Vec3* v)` | `m > 0 ? v*(1/m) then *(1/sqrt((y²+x²)+z²)) : v` |
| 0x3128bc0 | `SmallestAxis` | `int(const Vec3*)` | index of smallest |component|; NaN goes to 2 |
| 0x424bc0 | `Ramp` | `float(x, a, b)` | LinearStep, see header |
| 0x3113c10 | `MoveTowards` | `float(a, b, rate, dt)` | |
| 0x3113f10 | `MoveTowardsV` | `Vec3*(out, const Vec3* a, const Vec3* b, rate, dt)` | `k = (l != 0) ? min(rate*dt, l)/l : 0` (cmpneq) |
| 0x3113120 | `ExpDecay` | `float(cur, tgt, c, dt)` | `f = expf(c*dt)`; `(1-f)*tgt + f*cur` |
| 0x3113210 | `SpringStep` | `float(cur, tgt, float* vel, c1, c2, maxRate, dt)` | CRT `exp`, `pow`, `expf`; early out if `!(dt>0)` or (cur==tgt and vel==0, unordered = equal) |
| 0x311e450 | `QuatToMat` | `Mat3*(out, const Quat*)` | 9 floats, 12-byte rows |
| 0x31235c0 | `AxisAngle` | `Quat*(out, const Vec3* axis, float ang)` | `SinCos(ang*0.5)`, `k = l > 0 ? s/l : 0` |
| 0x31297d0 | `Rotate` | `Vec3*(out, const Vec3* v, const Quat* q)` | row vector times `QuatToMat(q)` |
| 0x3113520 | `RotToward` | `Vec3*(out, from, to, float* angVel, c1, c2, maxRate, dt)` | AngleBetween, cross `from×to` normalised inline, WrapPi, SpringStep(0, a, ...), overshoot test `(cy*ay + cx*ax) + cz*az >= 0` |
| 0x3129a20 | `Slerp` | `Vec3*(out, a, b, t)` | unit vectors only if length ≥ 1e-4; length lerp `(lb-la)*t + la` |
| 0x3129880 | `SlerpDir` | `Vec3*(out, a, b, t)` | `c = (b.x*a.x + b.y*a.y) + b.z*a.z`, clamp, `o = norm(b - c*a)`, Sin/Cos of `Acos(c)*t` |
| 0x3128980 | `FromYawPitch` | `Vec3*(out, yaw, pitch, L)` | `((L*sy)*cp, L*sp, (L*cy)*cp)` via SinCos |
| 0x3128d00 | `FromLenYawPitch` | `Vec3*(out, L, yaw, pitch)` | same formula |
| 0x311d2f0 | `BasisFromDir` | `Mat3*(out, const Vec3* dir, const Vec3* up)` | `w = up×dir`; basis from the smallest axis; rows `r0` side, `r1 = r2×r0`, `r2 = Norm(dir)` |
| 0x4c15d0 | `NegElev` | `float(const Vec3*)` | `-Atan2(v.y, Len2(v))`, `Len2` max order `max(|x|,|z|)`, sum `z²+x²` |
| 0x31272c0 | `AngleBetween` | `float(const Vec3*, const Vec3*)` | `Acos(clamp((a.y*b.y + a.x*b.x) + a.z*b.z))` |

Further helpers called from traversal code (found by scanning every call from the traversal ranges into
the engine math region, `re/rawcalls.py`):

| RVA | Port | Used by (traversal functions) | Notes |
|---|---|---|---|
| 0x31151c0 → 0x311bb30 | `Mul(a, b)` | 26 zip/launch functions | member `Mat4::operator*` (rcx this, rdx return slot, r8 b); packed `vmulps`/`vaddps`, row i = (a.w·b3 + a.y·b1) + (a.z·b2 + a.x·b0) |
| 0x3118560 | `Inverse(Mat4)` | 12 zip/launch functions | Mesa cofactor order; leading negative terms computed as `b - a`; det = (inv0·m0 + inv4·m1) + (inv12·m3 + inv8·m2); `ucomiss`+`jne`: det 0 or NaN gives zeros; output written while input is still read (aliasing not modelled) |
| 0x3b4cd0 | `Inverse(Mat3)` | via 0x3117860 | det ((((m4m0)m8 + (m5m1)m6) + (m3m2)m7) − (m5m0)m7 − (m3m1)m8) − (m4m2)m6; `ucomiss`+`je`: 0 or NaN gives zeros |
| 0x3117860 | `InverseAffine` | 0x1399370, 0x13ac250, 0x13ad400, 0x13ad9a0, 0x13ae5c0 | translation row ((−ty)·i.r1 + (−tx)·i.r0) + (−tz)·i.r2 |
| 0x3118e10 | `InverseRigid` | attach 0xf423e0 | transpose; translation per column with its own sum order |
| 0x311dad0 | `BasisFromDirPos` | 12 functions | same body as 0x311d2f0, Mat4 output with translation |
| 0x311e700 | `BasisFromDirY` | 0x13a3a90, 0xf44de0 | side from dir × up (negated w), rows side, Norm(dir), side × Norm(dir) |
| 0x311e5a0 | `QuatToMat4` | 0x138c530, 0x138fd70 | same formulas as QuatToMat |
| 0x3114f10 | `QuatToMat` | via 0x311b490 | byte-identical copy of 0x311e450 |
| 0x3123850 | `MatToQuat` | 0x138bff0, 0x138c530, 0x138d980 | branches on r2.z ≥ 0 then diagonal compare (NaN falls to the `<` branches) |
| 0x31233f0 | `QuatSlerp` | 0x132c290, 0x138c530, 0x138fd70 | dot (bw·aw + bz·az) + (bx·ax + by·ay); flips b if !(dot ≥ 0); plain lerp if dot > 0.9999 (0x3f7ff972) |
| 0x311b490 | `MatSlerp` | 0x1383430, 0x13a32d0, 0x13a3e40, 0x13afa90 | t clamped with Sat |
| 0x28c35d0 | `QuatNormalize` | via 0x3124020 | divides (not multiplies) by max|c| and by the norm |
| 0x3124020 | `QuatFromTo` | 0x132c290, 0x138fd70 | d = (bx·ax + by·ay) + (bz·az + 1); d < 1e-6 or NaN picks a perpendicular axis |
| 0x3122820 | `QuatToAxisAngle` | 0x13a32d0 | angle = 2·Asin(|s|) as h + h |
| 0x3126740 | `Asin` | via 0x3122820 | Acos polynomial; t² squared in float first; ±π/2 − q |
| 0x3127300 | `AngleBetweenUnnorm` | 0x138b4b0 | |
| 0x3129160 | `RotateAxisAngle` | 0x138b4b0 | Rodrigues with SinCos |
| 0x311c020 | `AxisAngleToMat` | 0x132c290 | |
| 0x3128ae0 | `FromYawNegPitch` | 0x1394c10 | SinCos of the sign-flipped pitch (not −sin) |
| 0x3113b60 | `ExpLerpV` | 0x1398960 | CRT `expf` |
| 0x5067a80 | `SinCosF` | attach 0xf43170, 0xf45ac0, 0xf489f0 | see below |

| 0x3114970 | `Ease` | camera 0xf75470 (wingsuit pitch), 0xf76cf0 (Z bump) | see "Easing" |
| 0x3114cf0 / 0x3114710 | `EaseOut` / `EaseInOut` | via 0x3114970 | see "Easing" |
| 0x31126d0 | `ProfileStep` | camera 0xf71740, 0xf71e50 | see "ProfileStep" |

Non-math callees in the scan: 0x3133b60 (memset-like), 0x50672ac/0x50672d0/0x506735c/0x50673c8 (delete,
`__chkstk`, CRT thunks).

### Easing (0x3114970, 0x3114cf0, 0x3114710, 0x3114b70, 0x3114ca0)

Shape s picks the curve family: s < 1 blends linear toward a sine curve by Sat(s); 1..2 blends sine toward
quadratic by Sat(s−1); 2..3, 3..4, 4..5 blend quadratic→cubic→quartic→quintic by LinearStep(s, n, n+1).
All comparisons are `comiss`+`jae`, so a NaN shape takes the s < 1 branch (weight Sat(NaN) = 1).

- `EaseOut(t, s)` (0x3114cf0): sine = Sin(t·π/2); quadratic (2−t)·t; higher orders with u = t−1:
  u³+1, (1−t)·u³+1, (u³·u)·u+1.
- `EaseInOut(t, s)` (0x3114710): sine = (1−Cos(t·π))·0.5; quadratic 2t·t below 0.5, (4−2t)·t−1 above;
  cubic 0x3114b70, quartic 0x3114ca0, quintic inline (16t⁵ below 0.5, expanded polynomial in 2t−2 above).
- `Ease(t, a, b)` (0x3114970): in = ease-in with shape a (sine Sin((t−1)·π/2)+1, then t², t³, t⁴, t⁵);
  out = EaseOut(t, b); k = EaseInOut(t, (a+b)·0.5). If max(a, b) > 1e-4: when a < b and a < 1,
  k += (1 − √(a / min(b, 1)))·(1 − k); else when b < a and b < 1, k *= √(b / min(a, 1)).
  Result (out − in)·k + in.

### ProfileStep (0x31126d0)

`float ProfileStep(x0, x1, float* vel, acc, dec, vmax, dt, vEnd, float* outT)`, arg 2 in xmm1, `vel` in r8,
`acc` in xmm3, the rest on the stack. Works in the direction of d = x1 − x0 (sign s = 0 ≤ d ? 1 : −1,
velocities flipped when s = −1). vEnd is clamped to ±min(|vEnd|, vmax) and zeroed when |vEnd| < 1e-4.
Returns x1 with *vel = 0, *outT = 0 when |d| and |v| are both below 1e-4 (or NaN), and when the distance D
cannot absorb the speed change. If reaching vEnd needs more than D, acc (or dec) is raised to fit D.
Trapezoid when accel-to-vmax plus decel-to-vEnd distances fit in D; otherwise a triangle profile whose
duration solves A·T² + B·T + C = 0 (A = acc·dec/(2acc+2dec), q-form roots, FLT_MAX when no root, max of the
two roots). Then evaluates position and speed at dt in the accelerate, cruise or decelerate phase,
clamps the position to D, and writes *vel = v·s, *outT = duration.

### SinCosF (0x5067a80)

MSVC static-CRT `sincosf` returning (sin, cos) in xmm0 lanes 0/1. `|x| < 2^-13` or NaN (`comiss`+`jb`):
sin = x, cos = 1 − (|x|·|x|)·0.5. Otherwise builds xmm0 = (x, |x| + π/2, caller xmm0[1], 0) and jumps to
the vector sinf dispatcher 0x5067a60: `cmp __isa_available (0xaabb8b0), 2; jge 0x5069580` else 0x5068c40.
`__isa_available` ≥ 2 means SSE4.2, so the game takes 0x5069580 (non-VEX SSE4.1 code, no FMA). Its fast
path (all four lanes ≤ 10000): n = (|v|·(1/π) + 1.5·2^23) − 1.5·2^23, parity from the low mantissa bit,
r = |v| − n·C1 − n·C2 − n·C3 − n·C4 (Cody–Waite, 0x40490000, 0x3a7da000, 0x34222000, 0x2cb4611a),
sin = ±(r' + (r²·P(r²))·r') with P = ((S4·r² + S3)·r² + S2)·r² + S1. Any lane with !(|v| ≤ 10000)
sends the vector to the large-argument path, which computes every lane with !(|v| ≤ 10000) and keeps
the fast result for the others, so each lane depends only on its own input (oracle: caller lane 1e6 and
random caller lanes change nothing). The cos lane |x| + π/2 exceeds 10000 from |x| > 9998.43.

Large-argument lane (port `vsinf_large`):
- Reduction: M = mantissa with the hidden bit, e = biased exponent. Three 32-bit words T0..T2 of 1/(2π) from
  the table at 0xc95e300 (12 bytes per exponent e), word k = fraction bits p .. p+31 of 1/(2π) with p = e−149+32k
  (bits numbered from 1 after the binary point, zero for positions < 1), i.e. the 96 bits of floor(2^(e−54)/(2π)) mod 2^96. M·T is formed with pmulld on
  16-bit limbs into two words P0, P1 (fixed carry chain, see code).
- Float reconstruction with the sign of x: F1 = 1.P0[31:9] (exponent 0x3f8), F2 = next 23 bits scaled
  2^-23 (built on 0x34000000 and subtracted), F3 = next 18 bits (on 0x28800000). F1r = F1 + 49152
  (0x47400000) rounds to 1/256 turns; N = F1r − 49152, table index j = low byte of F1r's bits.
- Fraction s = (F1 − N) + F2, split sh = s & 0xfffff000, sl; tail = F3 + (F2 + dm). Multiply by 2π in
  pieces CH 0x40c91000, C 0x40c90fdb, CL 0xb795777a: yh + yl = sh·CH + (CH·sl + sh·CL) + (C·tail + CL·sl).
- sin(2πj/256 + r) from the table at 0xc95ef00, 256 × {e0, e1, e2, e3}: e1 = float(sin a), e2 =
  float(sin a − e1), e3 = sign(cos a)·2^round(log2|cos a|) (the tie |cos a| = 1/√2 at j = 32, 96, 160, 224
  takes the larger power; e3 = 0 at cos a = 0), e0 = float(cos a − e3), a = 2πj/256, all zeros +0. The
  port builds it at startup in long double; `SinCosF_tables` compares all 256 entries and all exponents
  of the reduction table against the exe. Polynomials C4 0x3d2aaa7c, −0.5; S2 0x3c08885c, S1 0xbe2aaaab;
  the result is a compensated sum (order in the code).
- Lanes with exponent 0xff are overwritten afterwards by the handler 0x506d930: inf → x·0 (default NaN),
  NaN → x·x.

Inline idioms without a function (`Sat`, `WrapPi`, `SetLen`, `Proj`) are provided with the order
documented in the header; inline copies in callers can use other sum orders, check per site.

## Inline length / normalize idioms (port/math/idiom.cpp)

MSVC inlines a robust length / normalize: m = largest |component| by a vmaxss chain, scale by 1/m,
then sqrt. The helpers are named after the operation and the vmaxss chain: `_MaxYZX` is
`vmaxss(vmaxss(|y|,|z|),|x|)`, `_MaxZ0X` is `vmaxss(vmaxss(|z|,0),|x|)` (the Vec3 form inlined for
(x, 0, z)). `vmaxss a, b` returns `b` when either is NaN, so the chain order decides whether a NaN
component gives m = NaN (length 0, normalize returns the input) or a NaN result.

Which operand orders change bits:

- 2D forms: only the max chain. m is finite only if the last chain operand is not NaN, so at most one
  NaN reaches the sum and the products, and their operand order cannot matter. The helper's `z` parameter
  is the operand that enters the chain first; for a site with the axes the other way round, pass the
  arguments swapped (`LenXZ_MaxXZ(x, z)` is bit-identical to `LenXZ_MaxZX(z, x)`).
- 3D forms: y and z can both be NaN while m is finite, so the sum order and the operand order of the
  final `k*v` products matter as well. Multiplications by the finite scale `s` never matter.
- Chains with the lone operand first (`vmaxss(|x|, vmaxss(|z|, 0))`, `vmaxss(|x|, vmaxss(|z|,|y|))`)
  are different idioms; no helper covers them.

Every helper is checked by running the site's own instructions in place (`tests/math/site.cpp`: the
test loads a register context, jumps to the site start inside the mapped exe, and a 14-byte jmp patched
over the site end returns). Full run 2026-09-30 (`data/math/oracle_full_idiom.txt`), 0 mismatches:

| helper | site (function) | inputs |
|---|---|---|
| `FloatFromBits(uint32_t)` | bit round trip | 2^32 |
| `SqrtSS(sf)` | 0x13a65ca vsqrtss | 2^32 |
| `FlipSign(sf)` | 0x3113c5d vxorps sign mask (MoveTowards) | 2^32 |
| `Len_MaxYZX(v)` | 0x13332f9-0x1333371 (Swing_SteerToTangent) | 268M |
| `LenDiv_MaxYZX(v)` | 0x133142e-0x1331489 (Swing_LookAhead) | 268M |
| `Norm_MaxYZX(v)` | 0x1334edb-0x1334f37 (swing physics) | 268M |
| `Len(v)` (= Len_MaxZYX) | 0x13a07e3-0x13a083a (point launch) | 268M |
| `LenXZ_MaxZX(x, z)` | 0x13a6adb-0x13a6b14 (point launch) | 268M |
| `LenXZ_MaxZ0X(x, z)` | 0x13a6589-0x13a65dd (point launch) | 268M |
| `LenXZ_MaxXZ(x, z)` (= Len2) | 0x13a920c-0x13a925f (point launch) | 268M |
| `NormXZ_MaxZX(x, z)` | 0x311d552-0x311d5c7 (BasisFromDirection) | 268M |
| `NormXZ_MaxZ0X(x, z)` | 0x1331681-0x13316cb (Swing_LookAhead) | 268M |

Negative control: with the max order of `LenXZ_MaxZX` swapped the test reports 920721 mismatches
(of 16.8M sampled), with `zs * k` instead of `k * zs` in `Norm_MaxYZX` 131018 NaN-only mismatches.

### Local copies in other ports that these replace

Not edited here; owners can switch. "Same bits" means the copy and the helper give identical results
for every input by the rules above (operand orders that differ are ones that cannot matter).

port/launch:

- `tm.cpp` `RobustLen3(x, y, z)` → `Len({x, y, z})` (its cited site 0x13a07e3 is the `Len` site above).
  `RobustLenXZ(x, z)` → `LenXZ_MaxZX(x, z)`. Both use `std::sqrt`, same value.
- `launch.cpp` `LenXZ0` → `LenXZ_MaxZ0X` (site 0x13a6591, tested above).
- `launch.cpp` `LenZX` (max(|z|,|x|)) cites two sites that differ: 0x13a6adb is max(|z|,|x|)
  (`LenXZ_MaxZX`), but 0x13a9211 is `vmaxss xmm5, |x|, |z|` = max(|x|,|z|) (`LenXZ_MaxXZ` / `Len2`).
  For a NaN x with finite z the game returns NaN at 0x13a9211 and `LenZX` returns 0. The call at
  launch.cpp:228 (`o.HorzSpeed`) needs the order of whichever site it ports.
- `launch.cpp:91` (vx, vz normalize, `ax` = |vz| first) → `NormXZ_MaxZ0X(vx, vz)`.
- `motion.cpp` `norm_inline` → `Norm`. `BasisFromDir311d2f0` (local copy made because of the basis_core
  UB) → `BasisFromDir`, fixed in 8f002e6. `motion.cpp:81` → `Norm_MaxYZX({dx, dy, dz})`;
  `motion.cpp:106` → `NormXZ_MaxZ0X(bx, bz)`.
- `flight.cpp` `dir_dist` uses `vmaxss(|x|, vmaxss(|z|,|y|))`: no helper.
- `F`, `sqrt_ss`, `fneg_bits` locals in launch.cpp, motion.cpp, flight.cpp → `FloatFromBits`, `SqrtSS`,
  `FlipSign`.

port/state:

- `swing_exit.cpp` `ScaledLen3` → `Len`.
- `swing_enter.cpp` `HorizDir(v)` → `NormXZ_MaxZ0X(v.x, v.z)` with y = 0; `swing_jump.cpp:23` same.
- `release.cpp:78` uses `vmaxss(|x|, vmaxss(|z|,|y|))` and sum (x²+y²)+z²: no helper.
- `F`, `Sqrt`, `Neg` locals in swing_jump, swing_exit, swing_start, swing_enter, release, air_exit →
  `FloatFromBits`, `SqrtSS`, `FlipSign`.

port/swing:

- `steer.cpp` `LenYZX` → `Len_MaxYZX` (same site 0x13332f9). `Len2ZX` → `LenXZ_MaxZX` (its sum
  x²+z² cannot change bits). `steer.cpp:181` → `NormXZ_MaxZ0X(V.x, V.z)`.
- `physics.cpp` `NormYZ` → `Norm_MaxYZX` (same site 0x1334edb).
- `common.cpp` `Swing_NormXZ` (used by input.cpp, facing.cpp, motion.cpp) → `NormXZ_MaxZ0X(x, z)`; its
  `__builtin_sqrtf` gives the same value as vsqrtss.
- `floor.cpp` `Swing_LookAhead`: the divide-by-m speed (line 66-68) → `LenDiv_MaxYZX(V)`; the XZ
  normalize (line 85-93, z = −V.x first in the chain) → `NormXZ_MaxZ0X(V.z, -V.x)` (both sites tested
  above). `Swing_SpeedLimit:121`, lines 170 and 222 → `LenXZ_MaxZX`; line 213 → `Norm_MaxYZX`.
- `contact.cpp:52` → `NormXZ_MaxZ0X(px, pz)`, `contact.cpp:144` and `arc.cpp:20` →
  `NormXZ_MaxZ0X(hx, hz)`.

port/zip:

- `webzip_exit.cpp` `HLen` → `LenXZ_MaxZX`; line 33 → `Norm`; lines 84 and 102 →
  `NormXZ_MaxZ0X(dx, dz)` / `(vx, vz)`; line 111 (max(|vx|,|vz|)) → `LenXZ_MaxXZ`.
- `webzip_target.cpp:26`, `:317`, `webzip_motion.cpp:42` → `NormXZ_MaxZ0X`.
- `webzip_probes.cpp:66` uses `vmaxss(|x|, vmaxss(|z|,0))`: no helper.
- `F`, `sqrt_ss`, `Sqrt`, `neg` locals in webzip_exit, webzip_motion, webzip_target, webzip_probes →
  `FloatFromBits`, `SqrtSS`, `FlipSign`.

Also outside the four listed directories: `port/attach/internal.h` `len_ab(a, b)` is max(|a|,|b|), so
`len_ab(z, x)` → `LenXZ_MaxZX(x, z)` and `len_ab(x, z)` → `LenXZ_MaxXZ(x, z)`; `dir_xz` →
`NormXZ_MaxZ0X`. `port/camera/turn.cpp` `len2_recip(x, y)` → `LenXZ_MaxZ0X(x, y)`, `swingcam.cpp`
`len_xz` → `LenXZ_MaxXZ`; `swingcam.cpp:595` is `vmaxss(vmaxss(0,|z|),|x|)` (0 first), not `_MaxZ0X`.
`port/abilities/swing_corner.cpp` `LenXZ0` → `LenXZ_MaxZ0X`, `LenXZ(x, z, zFirst)` →
`LenXZ_MaxZX` / `LenXZ_MaxXZ`.

### Engine functions other ports implemented locally

These are real functions in the engine math region, now in math.h with full-range oracle tests
(`AngleBetweenXZ`, `AngleProfileStep`, `AngleSpringStep`, `RotateInverse`; `data/math/oracle_full_shared.txt`).
The names differ where the local name would make calls ambiguous in files with `using namespace msm2`.

- 0x3112b60 / 0x3113380: `port/camera/targetfacing.cpp` `msm2::camera::AngleProfileStep` /
  `AngleSpringStep` → `msm2::AngleProfileStep` / `msm2::AngleSpringStep`. The camera copies give the
  exe's bits too (oracle run against the exe, 16.8M / 8.4M inputs incl. NaN payloads, 0 mismatches).
- 0x3127540: `port/state/fall_proc.cpp` `msm2::state::AngleXZ` → `AngleBetweenXZ`. The state copy gives
  the exe's bits (16.8M inputs, 0 mismatches).
- 0x3129720: `port/abilities/swing_corner.cpp` `RotateInv` → `RotateInverse`. Same formula, but the copy
  writes the result through `float* out = &o.x; out[i]`, the member-indexing UB that clang -O2
  miscompiled in basis_core; switch or use an array.

## Engine trig (port/math/trig.cpp), all double precision, result rounded to float

- `Cos` 0x3126af0: `u = x*(1/2π)` (double `0x3fc45f306dc9c883`), `t = (u - floor(u))*4`,
  `y = (2-t >= 0) ? 1-t : t-3`, `P(y)` odd polynomial of degree 9 approximating `sin(πy/2)`,
  coefficients at 0xa019a90..0xa019ab0, evaluated as `A = (y*c7)*y² + y*c5; B = (y*c3)*y² + y*c1;
  r = (A*y⁴ + B) + (y*c9)*y⁸`.
- `Sin` 0x3127090: same with `u = x*(1/2π) - 0.25`.
- `SinCos` 0x3126ed0 `(float* s, float* c, float x)`: one reduction, sine argument
  `t<=1 ? t : (t>=3 ? t-4 : 2-t)`, cosine argument as in Cos. Its sine differs from `Sin` in rounding.
- `Atan2` 0x3126910 `(y, x)`: `r = |x|>=|y| ? y/x' : x'/y` with `x' = (|y| == 0) ? 1 : x`; degree-15 odd
  polynomial (coefficients 0xa019af0..0xa019b28, Estrin-like grouping), sign and ±π, ±π/2 offsets by blends.
- `Acos` 0x3126590: A&S 4.4.46, `1/sqrt(max(1-t,0))` refined 3 times by Newton, Estrin polynomial,
  details in `docs/re/codegen.md`.

## CRT math (port/math/crt.cpp, port/math/wine/)

Traversal code calls these UCRT imports (scan of 0x1327000-0x1340000, 0xf40000-0xf4c000,
0x1380000-0x13b0000, 0xf70000-0xf7a000 and the engine helpers): `cosf`, `expf`, `exp`, `pow`, `powf`,
`sinf`, `tanf`. Under GE-Proton 11-3 the game loads Wine's builtin `ucrtbase.dll`
(`~/Games/logs/steam-2651280.log`: `Loaded ...\ucrtbase.dll ... builtin`). Its math is musl libm from
Wine's `libs/musl` (Wine tree ValveSoftware/wine 9578fa3613f3379179b576968bc77c8161ab6ea8, the `wine`
submodule of proton-ge-custom tag GE-Proton11-3). The needed files are vendored in `port/math/wine/`
unchanged except: `libm.h` (math_error returns its `retval`, no errno), `features.h`/`rename.h` (all
symbols get an `msm2_wine_` prefix), `#include <features.h>` → `"features.h"`. Compiled with `-fno-builtin`
like Wine.

Not reproduced: `errno`, and a user `_matherr` handler. The game has one `__setusermatherr` call site;
if it installs a handler, only error cases (overflow/underflow/domain) could differ.

## Verification (tests/math/oracle.cpp)

`math_oracle` maps `Spider-Man2.exe` at 0x140000000 and Wine's `ucrtbase.dll` at 0x180000000 (both preferred
bases, no relocation), binds the exe's `api-ms-win-crt-*` imports to the ucrtbase exports, stubs the few
Win32 imports on Wine's error path (GetLastError/SetLastError inlines need a fake TEB in GS; TlsGetValue
returns a per-thread buffer; the `msvcrt` debug channel is switched off), sets FTZ|DAZ, and compares
original and port. 1-argument float functions are swept over all 2^32 inputs with `--full`.

Comparison is on raw bits: a result counts as a match only if every output float/double is bit-identical,
NaN sign and payload included. The report also counts "NaN-only components" (both NaN, bits differ);
they are mismatches, the column only says why. The random generators mix in ±0, ±inf, denormals,
quiet and signalling NaNs of both signs with several payloads (`0x7fc00000`, `0xffc00000`, `0x7f800001`,
`0xff812345`, `0x7fd00abc`, `0xffe55555`), so two-NaN operand pairs are exercised.

The test must be built with clang (`tests/math/CMakeLists.txt` stops with a fatal error otherwise), the
compiler the port ships with. An earlier gcc build of the test hid the basis_core store-through-member
UB, which clang -O2 miscompiles (see `docs/log/math.md`, 2026-09-30).

Full run (`math_oracle --full`, clang Release, 2026-09-30, `data/math/oracle_full_strict.txt`; the
SinCosF rows from `data/math/oracle_full_sincosf.txt` after the large-argument port, where SinCosF
compares all 2^32 inputs; earlier runs skipped inputs with |x| + π/2 > 10000):

| test | inputs | mismatches (bits, NaN included) |
|---|---|---|
| Sin, Cos, SinCos, SinCosF, Acos, Asin | 4294967296 each | 0 |
| SinCosF_lane1_1e6, SinCosF_large | 268435456 each | 0 |
| SinCosF_tables (reduction words for all 256 exponents, 256 table entries) | 256 | 0 |
| Atan2 | 1073741824 | 0 |
| crt_expf, crt_cosf, crt_sinf, crt_tanf | 4294967296 each | 0 |
| crt_powf | 2147483648 | 0 |
| crt_exp, crt_pow | 1073741824 each | 0 |
| Len, Dist, Norm, NegElev, AngleBetween, SmallestAxis | 268435456 each | 0 |
| Ramp, MoveTowards, EaseOut, EaseInOut, Ease | 1073741824 each | 0 |
| ProfileStep, MoveTowardsV, ExpDecay | 268435456 each | 0 |
| SpringStep | 134217728 | 0 |
| QuatToMat, QuatToMat_3114f10, QuatToMat4, MatToQuat, AxisAngle, Rotate | 268435456 each | 0 |
| RotToward, MatSlerp | 67108864 each | 0 |
| Slerp, SlerpDir, QuatSlerp | 134217728 each | 0 |
| FromYawPitch, FromLenYawPitch, FromYawNegPitch | 268435456 each | 0 |
| BasisFromDir, BasisFromDirPos, BasisFromDirY | 134217728 each | 0 |
| RotateAxisAngle, AxisAngleToMat, ExpLerpV, AngleBetweenUnnorm | 268435456 each | 0 |
| QuatNormalize, QuatFromTo, QuatToAxisAngle | 268435456 each | 0 |
| AngleBetweenXZ, AngleProfileStep, RotateInverse (`oracle_full_shared.txt`) | 268435456 each | 0 |
| AngleSpringStep | 134217728 | 0 |
| Mul, Inverse4, Inverse3, InverseAffine, InverseRigid | 134217728 each | 0 |

The `crt_*` ports are the vendored Wine C code, not written on `sf`; their NaN outputs still match
bit for bit (every 1-argument function over all 2^32 inputs, NaNs included).
