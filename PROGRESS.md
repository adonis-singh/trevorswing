# Progress

Start time: **2026-09-30 15:33:47 +02:00** (from `.agent/deadline` minus 7 days).
Deadline: **2026-10-07 15:33:47 +02:00**.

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
