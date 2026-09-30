# port-zip log

## Handoff

- Workstream `port-zip`: MSM2 web-zip port. Owns `port/zip/`, `port/include/msm2/zip*.h`, `tests/zip/`,
  `harness/hook/specs/testset/zip.spec`, `docs/re/webzip.md`, this log.
- Lock: none held. Recording helper (waits for the lock, stop/unlock only after our own lock):
  `data/scratch/port-zip/record_when_free.sh <session> <pad> <hero>`.
- Verified, 0 mismatches (dev sessions, Miles, midtown, `web_zip.pad`):
  - processor OnEnter + attach points (`zip_enter`), duration, motion setup, per-frame motion (`zip_motion`),
    driver OnEnter and CheckTransitions gate + air time (`zip_driver`), exit velocity (`zip_exit`): sessions 1-3;
  - aim 0x1148b20, fan 0x114c900, fallback target 0x114e8b0 with 0x114d3c0 and the RNG (`zip_target`): session 3
    (the first with the camera, cone and collision query hooks).
- Test set: all hooks are in `testset/zip.spec`, including the collision query hooks (`zip_cq_*`, ~300 MB per
  session). The test-set run started 19:54 merged an older zip.spec; the next run gets all of it.
- Not ported: transition data build in 0x111b670 (0x1393920/0x1393a40/0x1393380/0x13934e0 need entity handle
  and matrix lookups), aim path with +0x1503f (0x1457950), fan perch path (+0x246 with a perch zip point), exit
  variant 0x1396590 (+0x30d), probes 0x1396a30/0x1397510/0x1396d00, entry effects vf19, the vcall exits.
- Untested branches: +0x246 targeting mode (0 calls in session 3), indoor/ground/combat configs, root motion.
- Run: `build/zip/tests/zip/<test> data/recordings <testset file>` (build: `cmake --build build/zip --target
  zip_enter zip_motion zip_driver zip_exit zip_target`); dev testset files `data/scratch/port-zip/ts{1,2,3}.txt`.

## 2026-09-30 20:25 — Targeting (aim, fan, fallback) and exit timing verified

- Recorded `dev/port-zip-3` (20 zips, 3214 frames, 371 MB) with frame/state/zip specs and the collision query
  hooks. `zip_target` on it: zip_aim 9645 checks (3215 calls), zip_fan 296017 checks (3215 calls), zip_fallback
  115676 checks (3562 calls, 1789 with a target); all 0 mismatches.
- Session 3, other tests: zip_p_enter 523, zip_setup 280, zip_duration 20, zip_motion 5022, zip_d_enter 300,
  zip_check 578 (20 exit jumps, 259 closed-gate frames), zip_exitvel 160; all 0 mismatches. zip_check on
  session 1: 663, session 2: 756, 0 mismatches.
- The aim mismatches of session 2 came from the camera: the context copy (+0x94, vf17 0x1059220) is one frame
  behind; the aim reads vf16 0x1059030 (hook `cam_matrix`).
- Fan length is 128 m, 150 m with +0x246 (vblendvps picks 128 when +0x246 == 0).
- Fan flags +0x15038..+0x1503a change during some fan calls (20 in session 3) without the fan writing them
  (writers 0x114b750/0x114b8f0 are pointer-called, 0x114bd20 is called from 0x11520c0); the test takes them from
  the post dump.
- Files: `port/zip/webzip_target.cpp`, `port/include/msm2/zip_target.h`, `tests/zip/zip_target_test.cpp`,
  `webzip_driver.cpp` (ExitAirTime), `zip_driver_test.cpp`, `zip.spec`, `docs/re/webzip.md`.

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
