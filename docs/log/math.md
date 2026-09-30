# Workstream `math` log

## Handoff

- Owns: `port/include/msm2/math.h`, `port/math/`, `tests/math/`, `docs/re/math.md`, this log.
- Header committed (2026-09-30 ~19:50): types Vec3/Vec4/Quat/Mat3/Mat4, every helper from
  swing-physics.md section 1 plus SmallestAxis 0x3128bc0, FromLenYawPitch 0x3128d00, BasisFromDir 0x311d2f0,
  engine trig and CRT declarations.
- Implemented from disassembly (not yet oracle-tested): `vec.cpp` (Len, Len2, Dist, Norm, SetLen, Proj,
  SmallestAxis, Ramp, MoveTowards, MoveTowardsV, ExpDecay, SpringStep, QuatToMat, AxisAngle, Rotate,
  RotToward, FromYawPitch, FromLenYawPitch, NegElev, AngleBetween, WrapPi), `trig.cpp` (Atan2, Acos, SinCos,
  Sin, Cos).
- Trap stubs (not ported yet): `slerp.cpp` (Slerp, SlerpDir, BasisFromDir), `crt.cpp` (all crt_*).
- No lock held.
- Next: port Wine CRT math, Slerp/SlerpDir/BasisFromDir, oracle test in tests/math, math.spec + difftest.

## Log

### 2026-09-30

- 19:17 start. Disassembly of all helpers saved to `data/re/math/<rva>.asm` (`re/disasm.py -a`).
- 19:50 header + first sources; `cmake ... && ctest` passes (smoke_dt), mingw compiles port/math.
