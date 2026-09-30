# MSM2 static reverse engineering log

Binary: `~/Games/MSM2/Spider-Man2.exe` v1.131.0.0, image base 0x140000000. All addresses are RVAs unless
marked VA (VA = 0x140000000 + RVA).

## 2026-09-30 15:40 — Tooling

- `re/msm2.py` (image loader, cached as `data/re/image.npy`, .pdata table), `re/rtti.py`, `re/xref.py`,
  `re/disasm.py`.
- `python3 re/rtti.py build`: 27,188 type descriptors, 27,182 complete object locators, vtables resolved
  (`data/re/rtti.tsv`, `data/re/vtables.tsv`). Runs in 0.8 s.
- `python3 re/xref.py build`: 1,016,285 RIP-relative candidates, 778,279 direct call/jmp sites to .pdata
  function starts, 1,755,852 absolute pointers in .rdata/.data. Runs in 2.7 s.
- Check: `python3 re/xref.py refs 'SwingCollider::Issue'` returns
  `lea rax, [rip+...]` at 0x146720a in fn 0x1467160 (IssueSwingLineTest), consistent with a profiler
  scope marker at function entry.

## 2026-09-30 16:05 — Swing state, physics loop, attach scoring, recorder hooks

- Tools added: `re/decomp.sh` + `re/ghidra/Decompile.java` (Ghidra 11 headless, project imported once
  without auto-analysis into `data/re/ghidra`, ~3 s per batch, output `data/re/decomp/<rva>.c`),
  `re/classinfo.py` (parses a class's registration function, prints ClassInfo update slots),
  `re/fieldrefs.py` (instructions using `[reg+disp]` in a range), `re/disasm.py -a` (all chunks).
- Swing: `HeroStateSwingLocal` ClassInfo 0xb24b850: +0x00 batch 0x13310f0 -> UpdateMotion 0x133b2b0,
  +0x18 batch 0x1331160 -> Update 0x133bf70. Physics 0x1334640 loops 4 times with `h = dt * 0.25`
  (constant 0.25 multiply read in the disassembly), matching the GDC 2019 statement of 4 iterations.
- Attach points: `SwingPointHunter::ScoreCandidate` 0xf46860 returns the sum of five terms and writes each
  term to the debug candidate record (+0x9af4..+0x9b08 relative to the hunter); rejects return -1.
  Candidate generation 0xf43170 keeps at most 16 records (+0xfc30, 100 bytes, count +0x10270).
  SelectBest 0xf4a540 = argmax of score over records with a clear line test.
- Object graph: `HeroPointerCache` (ClassInfo 0xb1f26d0) slot map obtained by scanning all 100+ callers of
  0xf230a0 for `mov [rax+disp], reg` right after the call and resolving the calling function's vtable.
  Hero velocity = MoverStandard vf16 0x350f0e0 `(pos@+0x2d4 - prev@+0x3c4) / dt@+0x44c`.
- Every state OnEnter chain reaches leaf `State::vf11` 0x3673ab0 (checked for HeroStateSwing,
  HeroStateSwingLocal, HeroStateWebZipLocal).
- Tool gap: `xref.py callers` only indexes calls to .pdata starts, so callers of leaf functions
  (e.g. 0x3673ab0) show as 0.
- Wrote `docs/re/hooks-for-recorder.md`.

## 2026-09-30 16:40 — Float codegen

- `re/insnstats.py` over the swing, hunter and zip ranges: 0 FMA, 0 rsqrt/rcp; AVX scalar only (counts in
  `docs/re/codegen.md`). Whole binary: 4,602 FMA/rsqrt/rcp sites (`data/re/fma_sites.txt`), so FMA is
  allowed by the compiler target but absent from traversal code.
- 206 functions reachable by direct calls (depth 4) from the swing/hunter entry points: only 0x2bec040
  (vrcpps, collision line tests) uses an approximation.
- `re/rawcalls.py` (raw E8/E9 scan, covers leaf functions and import thunks). UCRT math thunks found;
  traversal code calls powf, expf, cosf, sinf, tanf directly (sites in codegen.md).
- Engine acos 0x3126590: double-precision Abramowitz-Stegun polynomial with 3 refinement steps on
  1/sqrt(1-|x|). AngleBetween 0x31272c0 sums the dot product as (y*y' + x*x') + z*z'.
- MXCSR: engine thread starts OR in 0x8040 (FTZ|DAZ) at 0x2a6d4bf, 0x2af679a, 0x2b3ca23, 0x2bf96b0,
  0x2decdeb.

## 2026-09-30 16:50 — State machine, release, physics, attach points, zip, camera, config map

- `docs/re/swing-state-machine.md`: TransitionSwing 0x1119d70 start conditions; CheckTransitions 0x1330070
  17-step exit table with TransitionManager slots resolved (`re/vtslots.py`). `docs/re/swing-release.md`:
  ComputeRelease 0x1338830 -> TransitionSwingJump 0x111a4b0 -> HeroStateSwingJump.
- Subagent notes reviewed and committed: `swing-physics.md` (Physics 0x1334640, 4 sub-steps, 16
  subfunctions), `attach-points.md` (SwingPointHunter pipeline, scorer 0xf46860), `webzip-pointlaunch.md`,
  `swing-camera.md`. Spot checks in disassembly: drag 0x1332a60 offsets and 0.0005 factor; loop
  `cmp r15d, 4` and `h = dt*0.25`; gravity constants; scorer total `((T4+T5)+T3)+(T2+T1)` at 0xf47487;
  0xf7ee30 -> 0xf74650 with `ctrl+0x8f0`; 0x107dec0 config path. One error fixed: physics notes had
  0x31272c0 as acos; it is AngleBetween, which tail-calls acos 0x3126590. acos has 3 refinement steps
  (codegen.md said 2) and an Estrin-order polynomial (now written out in codegen.md).
- `re/reflect.py` (reflection descriptors): 15,541 types, 119,719 members after requiring every member
  name to be an identifier string in .rdata. Rules: 8-byte vtable header per struct, member count 0 =
  dynamic array. `docs/re/config.md`: HeroTraversalTracker swing block laid out by 0xf2ef00
  (+0x370 HeroMomentumStage, +0x418 SwingPointParameters, +0x478 SwingMotionParameters, +0x578
  SwingReleaseParameters, +0x6f8 SwingAnimParameters, +0x708 SwingDragItem). Every physics, release and
  hunter config read now has a field name, each checked against its use.
- `GetHeroSwingConfig` 0x107dd00 = `[[comp+0x48] + (byte 0xb220200 ? 0x618 : 0x5f8)]`.
- Hook doc corrections: +0x5bc is the arc-tangent direction, not the line; +0x590 is the nominal line
  length. New `re/specs/swing-physics-inputs.spec` captures all Physics inputs for differential tests.
- `docs/re/functions.md` + `re/names.tsv`: 151 functions in 9 tables; disasm/decomp now label them.
