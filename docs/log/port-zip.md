# port-zip log

## Handoff

- Workstream `port-zip`: MSM2 web-zip port. Owns `port/zip/`, `port/include/msm2/zip*.h`, `tests/zip/`,
  `harness/hook/specs/testset/zip.spec`, `docs/re/webzip.md`, this log.
- Lock: none held.
- State: RE of the processor/driver functions in progress; spec `zip.spec` written; first dev recording pending.

## 2026-09-30 19:26 — Incident: stopped msm2-harness's game

- I ran `msm2.py lock port-zip && ...; msm2.py record ...; msm2.py stop; msm2.py unlock` as one line. The lock was
  held by msm2-harness, so `lock` failed, but `stop` and `unlock` still ran: they stopped the game of
  msm2-harness's `record_testset.py --dev high_swings` (gamescope 260532) and removed its lock. port-attach then
  took the lock. msm2-harness's `record_testset.py` (pid 260527) was still running afterwards.
- From now on every lock use is `set -e` guarded: nothing runs unless `lock port-zip` succeeded.
