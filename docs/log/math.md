# Workstream `math` log

## Handoff

- Owns: `port/include/msm2/math.h`, `port/math/`, `tests/math/`, `docs/re/math.md`, this log.
- Every function in `math.h` is ported from the disassembly and checked by `tests/math/oracle.cpp`
  (`math_oracle`, registered in ctest in sampled mode). Sampled and full runs (`math_oracle --full`,
  exhaustive 2^32 for 1-argument float functions, 67M to 4.3G inputs for the rest): 0 mismatches in all 77
  tests. Table in `docs/re/math.md`.
- Ported: engine vector helpers (`vec.cpp`), engine trig incl. Asin and SinCosF (`trig.cpp`), Slerp,
  SlerpDir and the three BasisFromDir variants (`slerp.cpp`), quaternion/matrix helpers (`mat.cpp`), CRT
  `expf exp pow powf cosf sinf tanf` from Wine's ucrtbase musl sources (`crt.cpp`, `wine/`).
- RE notes: `docs/re/math.md` (conventions, per-function formulas, Wine provenance, limitations).
- Camera helpers ported: `Ease` 0x3114970 (with `EaseOut` 0x3114cf0, `EaseInOut` 0x3114710; used by camera
  0xf75470, 0xf76cf0, which port-camera currently stubs with an abort) and `ProfileStep` 0x31126d0 (camera
  0xf71740, 0xf71e50). SinCosF includes the large-argument path (|x| + π/2 > 10000, Payne–Hanek with
  both tables generated in code).
- Named inline idioms (`FloatFromBits`, `SqrtSS`, `FlipSign`, `Len_*`, `LenXZ_*`, `NormXZ_*`,
  `LenDiv_MaxYZX`, `Norm_MaxYZX`) in math.h / `idiom.cpp`, each tested by executing its real site in place
  (`tests/math/site.cpp`). Replaceable local copies in other ports are listed in docs/re/math.md.
- Bit-exact includes NaN sign and payload: all port/math code uses `sf`/`sd` strict arithmetic (math.h).
  Full runs `data/math/oracle_full_strict.txt`, `oracle_full_idiom.txt`, `oracle_full_sincosf.txt`: all
  77 tests 0 mismatches (+ `oracle_full_shared.txt`). Tests must be built with clang (`data/build-math-clang`).
- Limitations: errno and user matherr not modelled.
- Recorded difftest (task 4b): `harness/hook/specs/testset/math.spec` (19 hooks, 4 calls/frame, Ease 16)
  and `tests/math/math_rec.cpp` (ctest `math_rec`; sessions from tests/testset.txt, or `MATH_SESSIONS=a,b`).
  PASS on dev sessions `dev/math-1` (midtown, high_swings.pad, spec caps 16) and `dev/math-2` (peter_tower,
  peter_zip_wings.pad): 0 mismatches over all hooks. A hook may be uncalled in a session but must be called
  in at least one. PASS on the full 18-session test set (2026-10-01, see log).
- No lock held.

## Log

### 2026-09-30

- 19:10 start. Disassembly of all helpers saved to `data/re/math/<rva>.asm` (`re/disasm.py -a`).
- 19:23 header + vec/trig sources (26bfa5b); `ctest` passes (smoke_dt).
- 19:32 Wine CRT math vendored from ValveSoftware/wine 9578fa36 `libs/musl/src/math` (05c6be0). PE oracle:
  maps Spider-Man2.exe and `~/Games/prefixes/msm2/pfx/drive_c/windows/system32/ucrtbase.dll`, binds the
  exe's CRT imports to Wine's exports, fake TEB via arch_prctl(ARCH_SET_GS), Wine debug channels off.
- 19:33 Slerp, SlerpDir, BasisFromDir (39b1cf5). Sampled oracle 0 mismatches.
- 19:40 scanned all calls from traversal ranges (0x1327000-0x1340000, 0xf40000-0xf4c000,
  0x1380000-0x13b0000, 0xf70000-0xf7a000) into the engine math region: 21 further helpers.
- 19:43 ported 20 of them (15f296b): Mul 0x31151c0, Inverse 0x3118560 / 0x3b4cd0, InverseAffine 0x3117860,
  InverseRigid 0x3118e10, QuatToMat4 0x311e5a0, MatToQuat 0x3123850, QuatSlerp 0x31233f0, MatSlerp
  0x311b490, QuatNormalize 0x28c35d0, QuatFromTo 0x3124020, QuatToAxisAngle 0x3122820, Asin 0x3126740,
  AngleBetweenUnnorm 0x3127300, RotateAxisAngle 0x3129160, AxisAngleToMat 0x311c020, FromYawNegPitch
  0x3128ae0, ExpLerpV 0x3113b60, BasisFromDirPos 0x311dad0, BasisFromDirY 0x311e700. 0x3114f10 is
  byte-identical to QuatToMat 0x311e450. All 0 mismatches in the sampled oracle on first run.
- 19:46 SinCosF 0x5067a80 (bbf8124), the static-CRT sincosf used by attach scoring. Oracle calls it through an
  asm thunk that sets all four xmm0 lanes and sets `__isa_available` (0xaabb8b0) to 6. Sampled: 0 mismatches
  over 70.4M floats (in-range ones compared) and 16.8M inputs with caller lane 1 = 1e6 (large-argument path).
- 19:49 full oracle run finished (`data/math/math_oracle_full --full`, 2m55 wall on 32 threads): 55 tests, 0
  mismatches. Exhaustive 2^32: Sin, Cos, SinCos, SinCosF, Acos, Asin, crt_expf/cosf/sinf/tanf. Atan2 and
  crt_powf 1.07G/2.1G, crt_exp/crt_pow 1.07G, vector/matrix helpers 67M to 1.07G each. Output copied to
  `data/math/oracle_full.txt`.
- 19:55 easing 0x3114970/0x3114cf0/0x3114710 (+0x3114b70, 0x3114ca0 as private helpers) in `port/math/ease.cpp`
  (6a960aa). Full oracle: EaseOut, EaseInOut, Ease 1.07G inputs each, 0 mismatches.
- 19:58 ProfileStep 0x31126d0 in `port/math/profile.cpp` (b597b33). Full oracle 268M inputs, 0 mismatches
  (1728 nan-payload-only).
- 20:03 dev/math-1 recorded (midtown, high_swings.pad, frame.spec + math.spec with caps 16; 3498 frames).
  `math_rec` PASS for 18 hooks (~56k calls each, m_rottoward 8.9k); m_ease never called (needs wingsuit).
  `msm2.py stop` failed afterwards (no data/locks/msm2/gamescope; record had already stopped the game);
  unlock succeeded.
- 20:05 spec caps lowered to 4 calls/frame (Ease 16) to keep test-set recordings small; spec and difftest
  committed (30d8c86).
- 20:12 dev/math-2 recorded (peter_tower, peter_zip_wings.pad; 4163 frames, 180 MB). `MATH_SESSIONS=dev/math-1,
  dev/math-2 math_rec`: PASS, all 19 hooks, 0 mismatches (m_ease 651 calls, others 7.8k-16.7k per session).
- 21:24 basis_core bug (reported by port-swing, port-launch): `(&e.x)[SmallestAxis(d)] = 1.0f` indexes past
  member `x`, which is UB; clang -O2 drops the store for index 1 and 2. The oracle missed it because
  `data/build-math` was configured with gcc, which keeps the store; the input distribution was fine (the
  smallest axis is 0, 1 and 2 about equally often). The project builds with clang (docs/AGENT_BRIEF.md).
  Fix: `float ea[3]` array (8f002e6); `tests/math/CMakeLists.txt` now stops with a fatal error unless the
  compiler is Clang. New build dir `data/build-math-clang`. Full sweeps BasisFromDir, BasisFromDirPos,
  BasisFromDirY: 134M inputs each, 0 mismatches. Check that the test now catches it (21:45): with the old
  `(&ev.x)[i] = 1` store put back, the clang-built sampled oracle reports 5333501 / 5354312 / 5333501
  mismatches of 8388608 inputs for BasisFromDir / BasisFromDirPos / BasisFromDirY; restored: 0.
- 21:26 same idiom in my own `mat.cpp` inverses (writing a Mat through `&m.r[0].x` as float[16]),
  `math_rec.cpp` eq() and `oracle.cpp` same(Mat4): replaced with memcpy (b048819).
- 21:41 NaN policy: comparisons are now on raw bits, a NaN-only difference is a mismatch. The pre-strict
  clang full run had NaN-only differences in 34 of 59 tests (`data/math/oracle_full_clang.txt`). Causes:
  the compiler commutes `+`/`*` operands, folds negations into subtracts/multiplies, and rewrites sign flips;
  x86 propagates the first operand's NaN, so all of these change NaN bits. Added `msm2::sf`/`sd` (math.h):
  each operator is one inline-asm AVX instruction in source operand order, unary minus is an xor. All of
  `port/math/` rewritten on them; QuatToMat4 re-ported from its own disassembly (its order differs from
  QuatToMat). Oracle Rng gained signalling and payload NaNs of both signs. Full run
  (`data/math/oracle_full_strict.txt`, 2m20 wall): 59 tests, 0 mismatches including NaN bits. `math_rec` on
  dev/math-1, dev/math-2: PASS (481cec1).
- 21:54 named inline-idiom helpers (e90f47c): `FloatFromBits`, `SqrtSS`, `FlipSign` (math.h) and
  `Len_MaxYZX`, `LenDiv_MaxYZX`, `Norm_MaxYZX`, `LenXZ_MaxZX`, `LenXZ_MaxZ0X`, `LenXZ_MaxXZ`,
  `NormXZ_MaxZX`, `NormXZ_MaxZ0X` (idiom.cpp). `Len2` and the BasisFromDir 2D normalize now call them.
  New test runner `tests/math/site.cpp` executes a real site's instructions in place (register context
  in, jmp patched over the site end, context out). Full run `data/math/oracle_full_idiom.txt`: 16 tests,
  0 mismatches (FloatFromBits/SqrtSS/FlipSign exhaustive, site idioms 268M each, BasisFromDir*,
  NegElev). Negative control: wrong max order 920721 mismatches, wrong k*v order 131018. List of
  replaceable local copies per port in docs/re/math.md. Found: launch.cpp `LenZX` cites 0x13a9211,
  which is max(|x|,|z|), not its max(|z|,|x|).
- 21:40 ctest in data/build-math-clang: 24 of 39 fail, all with "0 checks" or "hook not in session"; no test
  reports a value mismatch. The test set was re-recorded 19:57-21:03 with a spec (`sph_*` hooks) that lacks
  most workstreams' hooks, including math.spec.
- 22:10 SinCosF large-argument path (|x| + π/2 > 10000) ported (9472444): Payne–Hanek reduction against the 1/(2π)
  word table 0xc95e300, 256-entry sin/cos table 0xc95ef00, inf/NaN lane handler 0x506d930; the abort is
  gone. Both tables are generated in `trig.cpp` (formulas in docs/re/math.md); the table-2 cos entry is
  sign(cos)·2^round(log2|cos|), found by dumping all 256 entries. New tests `SinCosF_large` (9990-10010,
  1e4-1e6, exponents 140-254, specials; random caller lane) and `SinCosF_tables` (all 256 exponents of the
  reduction table, all 256 entries of table 2); the SinCosF test no longer skips large inputs. Full run
  (`data/math/oracle_full_sincosf.txt`, 27 s wall): SinCosF 2^32, SinCosF_large and SinCosF_lane1_1e6
  268M each, tables 256: 0 mismatches. Earlier SinCosF "2^32, 0 mismatches" figures compared only
  inputs below the large-path threshold. Sampled oracle all 73 tests 0; `math_rec` dev/math-1, dev/math-2
  PASS.

### 2026-10-01

- 01:48 `math_rec` on the 18-session test set (tests/testset.txt, recorded 00:50-01:36 with math.spec in
  the union): PASS, exit 0. 19 hooks, 4304684 calls, 19675226 checks, 0 mismatches; m_ease called in 6
  sessions (4404 calls), the other hooks in all 18. Output `data/math/math_rec_testset18.txt`. PENDING row
  set to verified.
- 01:50 engine-math-region functions that other ports implemented locally, added to math.h with PE-oracle
  tests: `AngleProfileStep` 0x3112b60, `AngleSpringStep` 0x3113380 (camera has copies), `AngleBetweenXZ`
  0x3127540 (state `AngleXZ`), `RotateInverse` 0x3129720 (abilities `RotateInv`). Names `AngleXZ` and
  `RotateInv` in msm2 made the state and abilities calls ambiguous (`using namespace msm2`), hence the new
  names. Full run `data/math/oracle_full_shared.txt`: 268M/268M/134M/268M inputs, 0 mismatches. Temporary
  oracle tests against the other ports' copies (not committed): camera AngleProfileStep/AngleSpringStep
  and state AngleXZ give the exe's bits (16.8M/8.4M/16.8M, 0 mismatches). abilities RotateInv writes
  through `&o.x` indexing (UB). Full clang build of all targets passes.
