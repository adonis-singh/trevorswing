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

Inline idioms without a function (`Sat`, `WrapPi`, `Len2`, `SetLen`, `Proj`) are provided with the order
documented in the header; inline copies in callers can use other sum orders, check per site.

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

NaN results: when both results are NaN but sign/payload differ, the case is counted as
`nan-payload-only`, not as a mismatch. x86 propagates the first operand's NaN and the port does not pin
the operand order of commutative operations. Every non-NaN result is bit-exact.
