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
- In progress: nothing recording. Dev sessions: port-zip-8 (zip_wall.pad: +0x246, slingshots, ground config),
  port-zip-10 (zip_fan.pad: fan probes, ledge crest).
- Dev session lists: `data/scratch/port-zip/ts{3,5,7,8,9,10}.txt`. port-zip-10 (zip_fan.pad) is the reference for
  the fan probes and the ledge crest request; port-zip-9 predates the ledge crest hooks (zip_check stops there).
- Caller filters (harness `callers`): on the zip_cq_* collision hooks, cam_matrix, stick_world_dir, the
  CheckTransitions world calls, SSM_RequestState and the camera mode hooks. Merged with specs that hook the
  same function unfiltered, the merged hook records every call (harness/hook/README.md).

## 2026-10-01 00:20 — port-zip-8: ground config and wall zips

- `port-zip-8` (zip_wall.pad, filtered spec, 63 MB, 4 zips), all 0 mismatches: zip_exitvel 32 (all 4 exits with
  the ground config getter 0x107d390, first coverage of td bit 23); zip_launchvel 21 (3 slingshots, charge-boost
  perk); zip_aim 11190 (326 with +0x246); zip_fan 291954 (326 with +0x246); zip_fallback 94132; zip_ct 869 (61
  calls, 4 swing-jump requests); zip_p_enter 104; zip_d_enter 60; zip_check 126; zip_effects 8; zip_setup 56;
  zip_duration 4; zip_motion 1098; zip_probes 5185; zip_td 16.

## 2026-09-30 23:30 — port-zip-10: ledge crest request verified

- `port-zip-10` (zip_fan.pad, 57 MB, 23 zips), all 0 mismatches: zip_ct 4923 (346 calls, 12 AutoLaunchSling, 22
  swing-jump requests, 1 ledge crest request with its td compared byte for byte); zip_probes 74834 (334 of 346
  with the fan, 6 steered); zip_p_enter 598; zip_d_enter 345; zip_check 690; zip_effects 46; zip_exitvel 176;
  zip_setup 322; zip_duration 23; zip_motion 6228; zip_aim 9201; zip_fan 294494; zip_fallback 97673; zip_td 90.
- Negative control: 0.45 -> next float in LedgeCrestTD gives 1 mismatch (td byte +0x48).

## 2026-09-30 23:15 — Caller filters, fan probes reached, ledge crest request, sling oracle

Commits 1806d96 .. c9f69f6.

- Caller filters in zip.spec (collision queries widened to the whole fallback builder 0x114e8b0..0x114f310, camera
  matrix, stick direction, CheckTransitions world calls, SSM_RequestState, camera mode hooks; ranges from the
  exe's chained .pdata entries and the call sites). Kept call counts in port-zip-7 with the new filters:
  fn_f2fcd0 8155 -> 22, zip_cam_mode 1536 -> 22, SSM_RequestState 104 -> 22, fn_112ede0 1183 -> 338.
- `port-zip-7` (web_zip.pad, frame+state+zip specs, 106 MB, 3069 frames, 22 zips), all 0 mismatches:
  zip_p_enter 578; zip_d_enter 330; zip_check (gate) 698; zip_effects 44 (22 camera modifier handles, the fixed
  dump); zip_ct 3798 (338 calls, 22 swing-jump requests); zip_exitvel 176; zip_setup 308; zip_duration 22;
  zip_motion 6084; zip_probes 28730; zip_aim 9207; zip_fan 294768; zip_fallback 109517; zip_td 114 (35 builds,
  22 requests, 24 attach points).
- `port-zip-9` (new `zip_fan.pad`, filtered spec, 56 MB, 23 zips): zip_probes 69734 checks, 0 mismatches, with
  the fan on in 299 of 342 probe calls and 17 steered by it (first coverage of 0x1396d00); zip_p_enter 598,
  zip_d_enter 345, zip_check 682, zip_effects 46, zip_exitvel 176, zip_setup 322, zip_duration 23, zip_motion 6156,
  zip_aim 9192, zip_fan 292088, zip_fallback 95786, zip_td 88, all 0 mismatches. zip_ct stopped at frame 3261:
  AutoLaunchSling with `+0x31c` (ledge crest), not recorded then.
- Ported the ledge crest request (`LedgeCrestTD`, 0x54-byte td, request 0x119fac0 with 0xb2383e0) and the force
  return request replay; zip.spec records hero_request_transition (filtered to 0x1380170 and 0x1395940), the
  entity handle round trip 0x34d2d20/0x34d2ea0 and the td type ids. Needs `port-zip-10` (queued).
- zip_oracle: SlingExitVelocity 0x1380750 against the port, 4,000,000 inputs: 989 NaN payload mismatches in
  vel.x with plain float code (operand order of f * dir.x), 0 after the rewrite with sf arithmetic;
  JumpAnimId 0x1392d20, 900 inputs (types/states 0..9, 16 and the wrap edges, all flag pairs), 0 mismatches;
  StickCone 4,000,000, 0 mismatches.
- Ground config (td bit 23, 0x107d390): 0 calls in port-zip-7/9; only 0x107d430 is used in free roam so far.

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
