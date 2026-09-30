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
