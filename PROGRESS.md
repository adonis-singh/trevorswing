# Progress

Start time: **2026-09-30 15:33:47 +02:00** (from `.agent/deadline` minus 7 days).
Deadline: originally 2026-10-07 15:33:47 +02:00; extended by the user to **2026-10-28 18:15 +01:00**
(`.agent/deadline`, GOAL revision 2026-09-30 19:20: standalone engine, two phases).

Entries are dated and list evidence: test names and pass counts, recording sessions, files changed, screenshots.

## 2026-09-30 15:40 — Kickoff

- Read `GOAL.md`, `AGENTS.md`, `docs/ENVIRONMENT.md`.
- MSM2 binary survey (`~/Games/MSM2/Spider-Man2.exe`, 192 MB): plain MSVC x64 PE, no packer or DRM
  sections (`.text` 0x5297b1c bytes, full `.pdata`). The crack patched bytes relative to the
  `Spider-Man2.rne` backup (first difference at file offset 70976513).
- `strings` finds 27,192 MSVC RTTI type descriptors and `__FUNCSIG__`-style profiler strings naming
  traversal code, e.g. `Hero::SwingCollider::IssueSwingLineTest`, `SwingPointHunter::IssuePotentialValidationTests`,
  `Hero::SwingCornerCollision::StartPathCollision`, and state names `HeroStateSwing`, `HeroStateSwingJump`,
  `HeroStateSwingCorner`, `HeroStatePoleSwing`. Locating the traversal code by string and RTTI xrefs is viable.
- Created `PENDING.md` and the repo layout. Launched parallel workstreams (see `PENDING.md`, "Workstreams").
- MSM2 imports `VERSION.dll`: the hook DLL will be a `version.dll` proxy loaded with `WINEDLLOVERRIDES=version=n,b`.
- Wrote `docs/AGENT_BRIEF.md` (hard rules, machine sharing: each agent stops only its own gamescope by PID,
  in-process input injection preferred over a global uinput pad).
- Five Opus 5.5 subagents started: MSM2 harness + hook DLL (`harness/`), MSM2 static RE (`re/`, `docs/re/`),
  GTA harness + ScriptHookV plugin (`gta/`), GTA collision extraction (`volumes/`), MSM2 asset extraction
  (`assets/`). Each keeps an evidence log in `docs/log/`.

## 2026-09-30 16:25 — GTA collision extracted, first-pass attach volumes (workstream: volumes)

- Pipeline `volumes/setup.sh` + `volumes/run.sh` (about 2.5 min): CodeWalker.Core (pinned `485d56b`, one
  Linux path patch `volumes/codewalker-linux.patch`) derives keys from `GTA5_Enhanced.exe`, reads gen9 RPFs,
  extracts static bounds + embedded prop collision for x∈[-1100,700], y∈[-1500,100]. 323 ybn files, 6,389
  props, 12.47M triangles (11.62M default world state), 0 load errors. Output `data/gta/collision/`.
- Landmark check (`data/gta/renders/landmarks.json`): Maze Bank Tower roof z 325.1 (matches known roof
  ~326), FIB/IAA twin roofs both 265.9, Mile High Club crane top 305.2. Renders in `data/gta/renders/`
  (reviewed `persp_from_south.png`: downtown skyline correct).
- Features `data/gta/features/`: 96,670 edges, 79,343 vertical corners, 6,712 poles, 1,515 building boxes.
- First-pass volumes `data/gta/volumes/gta_swing_volumes_v0.npz` in MSM2's 116-byte SwingVolume layout
  (decoded by the assets workstream): 8,205 facade panels, 505 boxes, 4,640 pole tops, 1,489 tree tops.
  Median 71 volumes per 130 m tile vs 112 in MSM2 Midtown. Reviewed `volumes_v0_core_3d.png`.
- Commits `6b7c5d5`..`65c3e19`.

## 2026-09-30 19:25 — State after first wave; GOAL revised to two phases

Evidence from the workstream logs (`docs/log/*.md`), reviewed by the lead:
- MSM2 harness: `harness/msm2.py boot` reaches gameplay in 50.6–54.0 s (5 runs); the Midtown save starts
  the hero at a bit-identical position on two boots (`data/recordings/midtown_start_1/2`). Pad input is
  injected by hooking `XInputGetState` (game polls it exactly once per frame). Simulation dt is variable
  (smoothed/capped f64 at `img+0xc10e6e8`); recordings store it per frame. MSM2 lock and one-shot
  `msm2.py record` added (commits d19f850, d384e55). Test set: 9 sessions defined in `harness/testset/`,
  4 recorded before the run was interrupted.
- RE: 151 functions documented in `docs/re/functions.md` (swing physics, state machine, release, attach
  scoring, web-zip, point launch, camera, config map). Traversal code uses AVX scalar floats, no FMA, no
  rsqrt/rcp; engine acos/atan2/sin/cos are in-house double-precision; CRT math is imported (under Proton
  this is Wine's builtin ucrtbase, confirmed in the prefix).
- Assets: toc/DSAR/dag reader, 4,544 configs dumped, hero skeletons (233/235 joints), 727 Peter / 902 Miles
  swing-related clips to glb with root motion (Blender check max error 4.4e-05 m), baked SwingVolumes decoded
  (100,280 volumes city-wide).
- GTA: boot to Trevor downtown in ~74 s using a legacy 100% save (RUNE stores saves under
  `C:\users\Public\Documents\Socialclub\RUNE\...`); plugin with hot reload, raycasts (dummy traffic has no
  collision), self-integrated rope swing demo landing on a roof (`data/screenshots/gta/swing_*.png`).
- Lead: CMake/CTest skeleton, TSREC001 C++ reader (`tests/common/recording.h`), `smoke_dt` 1236/1236 PASS
  on `swing_from_midtown_save` (the older `swing_spec_midtown` used a different dt source and was dropped).
- Subagents were lost twice when the lead session was interrupted; orphaned GTA and MSM2 instances were
  stopped and the MSM2 lock released. Agents now keep a handoff section in their logs.
- GOAL.md revised: end state is a standalone engine (Phase 2); Phase 1 step 3 (port + differential tests)
  is the current priority. `PENDING.md` rewritten to cover both phases.

## 2026-09-30 19:40 — Second wave: 14 parallel workstreams

- Step 3 porting started in parallel: math (engine math + Wine ucrtbase CRT, oracle-execution sweeps),
  port-swing (UpdateMotion/Physics), port-state (state machine, release, swing jump, ground→swing entry),
  port-attach (SwingPointHunter, flag semantics), port-zip, port-launch, port-camera.
- msm2-harness finishes the 9-session test set, re-records it when porters add specs, adds video capture
  and a side-by-side tool. gta integrates the port library into the plugin (mingw), host adapter and mode
  switch, cross-game table. anim proves the ycd route and retargets clips. volumes finishes v1.
  re-traversal locates the full traversal set (step 7). Phase 2 started: engine-world (importer + first
  Vulkan renders), gta-re (GTA static analysis, oracle recorder, locomotion).
- `docs/AGENT_BRIEF.md` now has game locks, porting/test conventions, oracle execution of pure functions,
  and handoff rules. Table of workstreams in `PENDING.md`.

## 2026-09-30 21:25 — Test set recorded; first suite run on it (lead)

- Test set: 9 sessions in `data/recordings/testset/` (corners_turns, falls_landings, high_swings, hitches,
  low_swings, peter_zip_wings, point_launch, swing_jump_chain, web_zip), listed in `tests/testset.txt`
  (commit 84bd340).
- Full build 0 errors; `ctest` on the 9 sessions: 12 of 38 tests pass. Passing: smoke_dt,
  swing_physics_oracle (original Physics code run on Linux reproduces recorded calls), swing_shadow,
  swing_motion_shadow, attach_oracle, camera_mover, launch_velocity, launch_motion, launch_flight,
  zip_exit, zip_driver, zip_enter.
- Most failures report 0 checks: the test set was recorded before those workstreams committed their specs
  (state-machine, camera, math, later swing hooks). A re-record with the current spec union is needed.
  Real mismatches remain in e.g. zip_duration (1 of 63), math_oracle (3 functions with mismatches).
- Not yet "verified" for any system: that needs every test of the system passing on all 9 sessions with a
  test set that contains its hooks.
