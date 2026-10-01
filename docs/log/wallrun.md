# wallrun log (swing-port)

## Handoff

- Claim (board 10-01 02:30): port HeroStateWallRunMoveLocal per-frame motion (and later wall crawl).
  Files: port/wallrun/, port/include/msm2/wallrun*.h, tests/wallrun/, re/specs/wallrun/,
  harness/hook/specs/testset/wallrun.spec, harness/pads/wallrun/, docs/re/wallrun.md, this log.
- State: wallrun.spec committed for the 02:52 test-set re-record (Motion inputs, before/after driver state of
  15 local helpers, config getters, 25 external callees as registers). Ported and verified: 0x1426cc0,
  0x1426590, 0x14237c0, 0x1414020, 0x1413b90 (wallrun_oracle 5,000,000 checks, wallrun_helpers on dev/wallrun-dev1
  3,126 checks, 0 mismatches each).
- Next: port the helpers with engine calls (speed 0x1423940 + 0x14249a0, anim 0x1427ce0, exit flags 0x142a110,
  facing 0x1424d10, steering 0x14233c0/0x1423c00/0x1429b30, input 0x1429030, wall following 0x1425510), each
  difftested from its recorded before/after state, then Motion 0x1428000 whole.

## 2026-10-01 02:40 — Start

- Wall run entered 150+ times over the 18 test-set sessions (WallRunMove in every one), so the host needs it.
- Motion 0x1428000 call tree: 20 local functions (24.6 KB) and ~45 engine callees (list in docs/re/wallrun.md).

## 2026-10-01 03:05 — Spec, first helpers

- dev/wallrun-survey1: 373 Motion frames; all local helpers but 0x1427620 run.
- harness/hook/specs/testset/wallrun.spec (9155f63, 4fee844, cbb1222), in the 02:52 re-record.
- dev/wallrun-dev1 (first spec version): 382 Motion frames, 14 entries, 25.1 MB.
- Ported 0x1426cc0 / 0x1426590 / 0x14237c0 / 0x1414020 / 0x1413b90 (port/wallrun/frame.cpp, e4dcddd, 0862c4d).
  - The wall frame is the identity in all 1,929 recorded frame conversions, so the recorded test cannot see their
    arithmetic: wallrun_oracle runs the originals from the exe on random inputs (rigid and arbitrary frames,
    signed zeros, NaN, huge, denormal): 1,000,000 cases per function, 5,000,000 checks, 0 mismatches.
  - First run: 178,987 mismatches in the point conversions (Ghidra flattened `(P + Q) + (z*c + t)`), then 86 NaN
    operand-order mismatches in 0x1426590; both fixed from the asm. Mutation (one dir operand order) -> 73.
  - wallrun_helpers on dev/wallrun-dev1: 3,126 checks (1,174 + 382 conversions, 1,188 lerps, 382 x 0x1414020),
    0 mismatches.
