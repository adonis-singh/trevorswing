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
