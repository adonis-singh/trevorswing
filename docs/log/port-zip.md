# port-zip log

## Handoff

- Workstream `port-zip`: MSM2 web-zip port. Owns `port/zip/`, `port/include/msm2/zip*.h`, `tests/zip/`,
  `harness/hook/specs/testset/zip.spec`, `harness/pads/testset/zip_*`, `harness/testset/zip_*.json`,
  `docs/re/webzip.md`, this log.
- Lock: none held. Recording: `data/scratch/port-zip/record_when_free.sh <session> <pad> <hero>` (waits for
  the lock; run it with the shell in the background, a nohup'd copy dies). Pad: `harness/pads/testset/zip_wall.pad`
  (generator `zip_pads.py`): wall zips, +0x246, slingshot launches.
- Build privately (other workstreams' uncommitted files replaced by HEAD): `data/scratch/port-zip/mybuild.sh
  <targets>`; binaries in `data/scratch/port-zip/build/tests/zip/`. All tests on a session list:
  `data/scratch/port-zip/runall.sh <testset file>` (dev lists `data/scratch/port-zip/ts{3,4,5}.txt`).
- Tests: zip_enter, zip_driver (OnEnter, gate, air time, entry effects vf19), zip_check (CheckTransitions end
  to end), zip_exit (exit velocity, launch solver 0x1396590), zip_motion, zip_probes (0x1396a30/0x1397510/
  0x1396d00), zip_target (aim incl. 0x1457950, fan, fallback), zip_td (td build 0x111b670), zip_oracle
  (0x1457950 original machine code vs port, 4M inputs).
- Ported: everything in the task list except the zip-point list ranking (0x11512e0/0x114df80/0x1457670/0x14582a0:
  never used in free-roam recordings, the query always returns the fallback entry +0x14a30), the zip point
  curve 0x310f440 and the perch-entity lookup of the fan (interfaces; 0 recorded occurrences), the vf+0xb0
  entity dispatch 0x13954d0 (+0x2fc never set).
- In progress: `port-zip-8` (zip_wall.pad, first recording with the zip.spec caller filters) and `port-zip-9`
  (zip_fan.pad, sideways air zips for the fan probes 0x1396d00) are queued via record_when_free.sh (logs
  `data/scratch/port-zip/rec8.log`, `rec9.log`). Then: `runall.sh` and `zip_td` on each (ts files `ts8.txt`,
  `ts9.txt`); check that check counts per call match port-zip-7 (the filters only drop calls the tests skip),
  zip_probes "with the fan" > 0 on port-zip-9, and whether zip_cfg_390 (ground config) is called.
- Caller filters (harness `callers`): on the zip_cq_* collision hooks, cam_matrix, stick_world_dir, the
  CheckTransitions world calls, SSM_RequestState and the camera mode hooks. Merged with specs that hook the
  same function unfiltered, the merged hook records every call (harness/hook/README.md).

## 2026-09-30 22:25 — Probes, launch solver, CheckTransitions, sling, vf19, td build, +0x1503f cone

Commits bcd9165 .. cb72f90. Dev sessions (Miles, midtown, `zip_wall.pad`): `port-zip-4` (433 MB, 2857
frames, no zip), `port-zip-5` (483 MB, 2983 frames, 2 zips, 3 slingshot launches).

- port-zip-5, all 0 mismatches: zip_p_enter 52; zip_d_enter 30; zip_check (gate) 62; zip_ct 338 (30 calls, 2
  swing-jump requests); zip_exitvel 16; zip_launchvel 21 (3 calls, all with the charge-boost perk); zip_setup
  28, zip_duration 2, zip_motion 540; zip_probes 2550 (30 calls; the fan was not active); zip_aim 8946 (321 with
  +0x246); zip_fan 213509; zip_fallback 70629. zip_effects 4 checks, 1 mismatch: the camera modifier handle,
  from a spec bug (`[rax]` dereferences); fixed in the spec, needs port-zip-6.
- port-zip-4: zip_launchvel 21, zip_aim 8571 (298 with +0x246), zip_fan 235619, zip_fallback 72832, 0 mismatches.
- Dev session 3 and the 9-session test set rerun after replacing the local F/sqrt/neg/HLen copies and inline
  normalize idioms with the math.h helpers (docs/re/math.md): unchanged counts, 0 mismatches.
- zip_oracle: 0x1457950 vs StickCone, 4,000,000 generated inputs (NaN, denormal, zero, axis, large mixed in),
  0 mismatches; negative control (one-bit change of the 2/pi constant) 1,658,517 mismatches.
- Fixed in tests: zip_check kept pointers into temporaries (segfault); zip_probes looked for the old hook
  name zip_vol.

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
