# port-zip log

## Handoff

- Workstream `port-zip`: MSM2 web-zip port. Owns `port/zip/`, `port/include/msm2/zip*.h`, `tests/zip/`,
  `harness/hook/specs/testset/zip.spec`, `docs/re/webzip.md`, this log.
- Lock: none held. Recording helper (waits for the lock, stop/unlock only after our own lock):
  `data/scratch/port-zip/record_when_free.sh <session> <pad> <hero>`.
- Verified on dev sessions `dev/port-zip-1` and `dev/port-zip-2` (Miles, midtown, `web_zip.pad`), 0 mismatches:
  processor OnEnter subset (`zip_enter`), duration + motion setup + per-frame motion (`zip_motion`), driver
  OnEnter (`zip_driver`), exit velocity (`zip_exit`, session 2 only: session 1 has a wrong hero position expr).
- Next: target selection (aim 0x1148b20, fan 0x114c900, fallback target 0x114e8b0, transition 0x111b670 ->
  transition data), CheckTransitions exit timing and +0x2f4, the +0x30d exit variant 0x1396590, other configs.
- Run: `build/zip/tests/zip/<test> data/recordings <testset file>` (build: `cmake --build build/zip --target
  zip_enter zip_motion zip_driver zip_exit`).

## 2026-09-30 20:05 — Motion, entry and exit velocity verified on dev sessions

- Recorded `dev/port-zip-1` (21 zips) and `dev/port-zip-2` (24 zips) with frame/state/zip specs.
- Results on `dev/port-zip-2`: zip_enter 633 checks, zip_setup 336, zip_duration 24, zip_motion 6588 (366 frames),
  zip_driver 360, zip_exitvel 192 checks; all 0 mismatches. `dev/port-zip-1` the same except zip_exit (hero
  position dump expression was `[[rcx]]+0x30`, fixed to `[rcx]+0x30`).
- Only the outdoor WebZipSetupConfig getter (0x107d430) ran in both sessions; the indoor, ground-cfg and combat
  configs are untested. No frames with root motion (+0x1bd).
- Driver fields written by the entry effects vf19 0x1394c10 (+0x28c, +0x2e0, +0x313, +0x314) are not ported;
  they feed only web-line visuals (0x13959f0, 0x1397370, 0x1397b90).
- Session 2 also has world-query hooks (collision issue/result, stick direction) for the target tests: 331 MB.
  They are too heavy for the test set as is (about 1.4 M calls per session); see the targeting entry.

## 2026-09-30 19:26 — Incident: stopped msm2-harness's game

- I ran `msm2.py lock port-zip && ...; msm2.py record ...; msm2.py stop; msm2.py unlock` as one line. The lock was
  held by msm2-harness, so `lock` failed, but `stop` and `unlock` still ran: they stopped the game of
  msm2-harness's `record_testset.py --dev high_swings` (gamescope 260532) and removed its lock. port-attach then
  took the lock. msm2-harness's `record_testset.py` (pid 260527) was still running afterwards.
- From now on every lock use is `set -e` guarded: nothing runs unless `lock port-zip` succeeded.
