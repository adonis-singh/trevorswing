# wallrun log (swing-port)

## Handoff

- Claim (board 10-01 02:30): port HeroStateWallRunMoveLocal per-frame motion (and later wall crawl).
  Files: port/wallrun/, port/include/msm2/wallrun*.h, tests/wallrun/, re/specs/wallrun/,
  harness/hook/specs/testset/wallrun.spec (not yet), harness/pads/wallrun/, docs/re/wallrun.md, this log.
- State: static RE of Motion 0x1428000 in progress (docs/re/wallrun.md); survey recording
  dev/wallrun-survey1 (swing_jump_chain pad, survey spec) queued (data/scratch/rec16.log).
- Next: from the survey, which helpers run; then the full input spec, the port, the difftest.

## 2026-10-01 02:40 — Start

- Wall run entered 150+ times over the 18 test-set sessions (WallRunMove in every one), so the host needs it.
- Motion 0x1428000 call tree: 20 local functions (24.6 KB) and ~45 engine callees (list in docs/re/wallrun.md).
