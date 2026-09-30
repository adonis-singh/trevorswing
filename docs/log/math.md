# Workstream `math` log

## Handoff

- Owns: `port/include/msm2/math.h`, `port/math/`, `tests/math/`, `docs/re/math.md`, this log.
- Every function in `math.h` is ported from the disassembly and checked by `tests/math/oracle.cpp`
  (`math_oracle`, registered in ctest in sampled mode). Sampled and full runs (`math_oracle --full`,
  exhaustive 2^32 for 1-argument float functions, 67M to 4.3G inputs for the rest): 0 mismatches in all 59
  tests. Full output in `data/math/oracle_full.txt`, table in `docs/re/math.md`.
- Ported: engine vector helpers (`vec.cpp`), engine trig incl. Asin and SinCosF (`trig.cpp`), Slerp,
  SlerpDir and the three BasisFromDir variants (`slerp.cpp`), quaternion/matrix helpers (`mat.cpp`), CRT
  `expf exp pow powf cosf sinf tanf` from Wine's ucrtbase musl sources (`crt.cpp`, `wine/`).
- RE notes: `docs/re/math.md` (conventions, per-function formulas, Wine provenance, limitations).
- Camera helpers ported: `Ease` 0x3114970 (with `EaseOut` 0x3114cf0, `EaseInOut` 0x3114710; used by camera
  0xf75470, 0xf76cf0, which port-camera currently stubs with an abort) and `ProfileStep` 0x31126d0 (camera
  0xf71740, 0xf71e50). Not ported: SinCosF large-argument path (|x| > 9998, aborts).
- Limitations: NaN sign/payload not pinned (counted as nan-payload-only); errno and user matherr not modelled.
- Recorded difftest (task 4b): `harness/hook/specs/testset/math.spec` (19 hooks, 4 calls/frame, Ease 16)
  and `tests/math/math_rec.cpp` (ctest `math_rec`; sessions from tests/testset.txt, or `MATH_SESSIONS=a,b`).
  PASS on dev sessions `dev/math-1` (midtown, high_swings.pad, spec caps 16) and `dev/math-2` (peter_tower,
  peter_zip_wings.pad): 0 mismatches over all hooks. A hook may be uncalled in a session but must be called
  in at least one. ctest `math_rec` fails on the current test set until the harness re-records it with
  math.spec in the union (committed 30d8c86).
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
