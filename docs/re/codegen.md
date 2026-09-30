# MSM2 float code generation (what the port must match)

Binary: `Spider-Man2.exe` v1.131.0.0. RVAs throughout. Measured with `re/insnstats.py` (histogram of
FP/SIMD mnemonics over .pdata functions) and the call scans described below.

## Instruction set

Swing, swing-point hunter and zip/launch code (RVA ranges 0x1327000-0x1340000, 0xf40000-0xf4c000,
0x1380000-0x13b0000; `python3 re/insnstats.py 1327000 1340000 f40000 f4c000 1380000 13b0000`):

| Count | Mnemonic |
|---|---|
| 7557 | vmovss |
| 5815 | vmulss |
| 2727 | vaddss |
| 1611 | vsubss |
| 1051 / 410 | vmaxss / vminss |
| 1046 / 137 | vcomiss / vucomiss |
| 964 | vandps (abs via 0x7fffffff mask) |
| 770 | vdivss |
| 460 | vblendvps (branchless select after vcmpss) |
| 389 | vsqrtss |
| 6 | vroundss |
| 3 | vmulps (only packed arithmetic in these ranges) |
| 0 | any vfmadd/vfmsub/vfnmadd, rsqrtss/ps, rcpss/ps |

- All arithmetic is **VEX-encoded AVX scalar single precision** (`*ss`). Packed instructions are used only
  for moves, masks and shuffles. There is no FMA and no reciprocal or reciprocal-sqrt approximation in
  this code. The binary as a whole does contain 4,602 FMA/rsqrt/rcp sites (`data/re/fma_sites.txt`,
  from `python3 re/insnstats.py -f 'fmadd|fmsub|fnmadd|fnmsub|rsqrt|rcp' 1000 5299000`), so the compiler
  target allows FMA, but it is not used in the traversal code.
- Of the 206 functions reachable by direct calls (depth 4) from the swing, hunter and selection entry
  points, exactly one uses an approximation: 0x2bec040 (`vrcpps`), inside the collision line-test system
  (reached via 0x2c006d0 -> 0x2bf4ac0 -> 0x2bee4f0). The port uses the host game's collision, so this does
  not need matching. Virtual calls are not followed by this scan.
- Port compile settings: `-mavx -mno-fma -ffp-contract=off`, scalar float, no `-ffast-math`. Every
  `a*b+c` must stay two rounded operations.

## Division, square root, normalization

- Division is a true `vdivss`. Normalization is `inv = 1.0f / len; v *= inv` (one division, then
  three multiplies), not `v / len`.
- Robust length (used everywhere a length or normalize is taken): `m = max(|x|, |y|, |z|)`;
  if `m > 0`: `s = 1/m` (or `x/m` per component); `len = sqrt((x*s)^2 + (y*s)^2 + (z*s)^2) * m`,
  selected with `vcmpss`/`vblendvps` so that `m <= 0` gives 0. The order of the max operations and of
  the sum matters; each function's notes give it exactly. Example: scorer 0xf46860 lines 67-79 of the
  decompilation, SwingPointHunter 0xf43170 around 0xf44b7c.
- `vsqrtss` is the only square root (IEEE correctly rounded).

## Summation order

The compiler does not reorder float sums; the source order survives and is sometimes not x, y, z.
Example: `0x31272c0 AngleBetween(a, b)` computes `dot = (a.y*b.y + a.x*b.x) + a.z*b.z`, clamps it with
`vmaxss -1.0` then `vminss 1.0`, then tail-calls the engine acos 0x3126590. Ports must copy the order
per function from the disassembly, not from the decompiler (Ghidra sometimes prints sums reordered).

## Transcendental functions

Two sources, both must be reproduced exactly:

1. **Engine math library** (around 0x3110000-0x3135000), deterministic IEEE code that can be ported
   bit-for-bit:
   - 0x3126590 `acosf`-style function, all in double (checked instruction by instruction):
     ```
     t = |x|; om = 1 - t; hh = om*0.5; t2 = t*t; t4 = t2*t2
     r = 1 / sqrt(max(om, 0))                                // vsqrtsd + vdivsd
     r = r*1.5 - (r*r)*(r*hh)   (three times)
     p = ((c7*t + c6)*t2 + (c5*t + c4))*t4 + ((c3*t + c2)*t2 + (c1*t + c0))   // Estrin, not Horner
     q = p * (x >= 0 ? om : t - 1) * (t - 1 >= 0 ? 0 : r)
     return (float)(q + (x >= 0 ? 0 : pi))
     ```
     c0..c7 at .data 0xa019b50-0xa019b88: 1.57079631, -0.214598802, 0.0889789874, -0.0501743046,
     0.030891881, -0.0170881256, 0.0066700901, -0.0012624911 (Abramowitz-Stegun 4.4.46).
   - 0x31272c0 AngleBetween (above), 0x3126910 (called by the scorer), 0x31235c0 / 0x31297d0
     (quaternion rotation, used in the physics loop), 0x3124e20 (calls UCRT acosf/atan2f/sin/cos).
2. **UCRT imports** (`api-ms-win-crt-math-l1-1-0.dll`, i.e. `ucrtbase.dll`), called through thunks at
   0x506fc8f-0x50700f0 (`python3 re/rawcalls.py -m` lists every thunk and its call count;
   `python3 re/rawcalls.py <thunk>` lists the call sites):

   | Function | Thunk | Called directly from traversal code |
   |---|---|---|
   | powf | 0x506fc8f | 0xf41830, 0xf43170, 0xf489f0, 0xf490b0, 0xf492c0, 0x132af10, 0x132b040, 0x132c290, 0x1337be0, 0x1338830, 0x1384430, 0x138c530, 0x139caf0, 0x13a74c0 |
   | expf | 0x506fca1 | 0x13366c0 (physics loop) |
   | cosf | 0x506fc9b | 0xf45ac0, 0x1336440, 0x13366c0, 0x133c4c0 (physics loop / floor), 0x13a5ae0 |
   | sinf | 0x506fc95 | 0x1396590 (web-zip) |
   | tanf | 0x506fca7 | 0xf45ac0 |
   | acosf, atan2f, sin, cos | | via 0x3124e20 |

   Under Proton the game loads Wine's `ucrtbase.dll`, whose `powf`/`cosf`/`expf` are not guaranteed to
   match Microsoft's bit-for-bit. The port must call **the same ucrtbase the recording ran with**. When
   the port runs inside GTA V under the same Proton prefix, calling the prefix's `ucrtbase.dll` exports
   matches the recording. Which ucrtbase (builtin or native) the MSM2 prefix loads needs checking by the
   harness (`WINEDEBUG=+loaddll`).

## Floating-point environment

- Engine thread start routines set MXCSR bits 0x8040 = **FTZ | DAZ** (`vstmxcsr; or eax, 0x8040;
  vldmxcsr`) at 0x2a6d4bf (fn 0x2a6d3f0, which also sets up the thread's TLS index), 0x2af679a,
  0x2b3ca23, 0x2bf96b0, 0x2decdeb. Rounding mode stays round-to-nearest. The port should set FTZ and
  DAZ on the thread that runs the simulation. Confirm at runtime by reading MXCSR inside the
  `swing_motion` hook.
- Frame dt is stored as a double (0xc10e6e8) and converted with `vcvtsd2ss`/`vcvtpd2ps`
  (round-to-nearest) before use; component dt = `(float)dt * timeScale`.

## Data layout

- Vec3: 12 bytes, x, y, z floats, packed without padding in structs (e.g. HeroStateSwingLocal +0x404,
  +0x598). Loaded with `vmovsd` (x, y) + `vmovss` (z) or three `vmovss`.
- World transform: row-major 4x4 floats, 64 bytes, rows X/Y/Z basis then translation at +0x30. Y up.
  Points transform as `p' = p.x*row0 + p.y*row1 + p.z*row2 + row3`. Identity at VA 0x14a019980.
- Attach-object transform in HeroStateSwingLocal (+0x490) is 3x4 (48 bytes) with its inverse rotation
  at +0x4d0.
- Quaternions (x, y, z, w) 16 bytes, rotated by 0x31235c0 / 0x31297d0 (details in swing-physics.md).
- Unset sentinel: 1e30f (0x7149f2ca), sometimes -1e30f.
