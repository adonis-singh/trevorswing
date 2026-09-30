# Pending

Status values: **not started**, **located** (function addresses known and documented in `docs/re/`),
**ported** (C++ in `port/` compiles and runs), **verified** (differential tests pass bit-exact on every
recorded session in the test set).

## Traversal systems (MSM2)

| System | Status | Notes |
|---|---|---|
| Swing state machine (`HeroStateSwing*` enter/update/exit, transitions) | not started | |
| Swing physics (pendulum/web constraint, gravity, speed, release) | not started | |
| Swing jump / release (`HeroStateSwingJump`) | not started | |
| Attach-point query and scoring (`SwingPointHunter`, swing line tests) | not started | |
| Web-zip | not started | |
| Point launch | not started | |
| Swing camera | not started | |
| Swing corner (`HeroStateSwingCorner`, `SwingCornerCollision`) | not started | |
| Traversal tuning data (config assets the above read) | not started | |
| Wall crawl / wall run (bonus) | not started | |
| Air tricks (bonus) | not started | |
| Web wings (bonus) | not started | |

## Infrastructure and GTA side

| Item | Status | Notes |
|---|---|---|
| MSM2 headless harness (boot to free roam, input, screenshots) | not started | |
| MSM2 hook DLL loaded under Proton | not started | |
| Per-frame traversal recorder | not started | |
| Differential test runner | not started | |
| GTA harness (boot to story free roam as Trevor, screenshots) | not started | |
| ScriptHookV plugin skeleton driving Trevor | not started | |
| GTA collision extraction (downtown Los Santos) | done | `volumes/run.sh`, landmarks checked |
| Attach-volume generation from GTA collision | v0 generated | MSM2 record layout; not yet calibrated to MSM2 designer conventions or tested with ported scoring |
| MSM2 asset extraction (skeleton, swing animations, tuning configs, attach volumes) | not started | |
| Animation retargeting onto GTA ped skeleton | not started | |
| Cross-game interactions (`docs/cross-game.md`) | not started | |
| Demo video | not started | |

## Workstreams

| Workstream | Owns | Runtime it may run |
|---|---|---|
| MSM2 harness + hook DLL | `harness/` | MSM2 (tmux `msm2`) |
| MSM2 static reverse engineering | `re/`, `docs/re/` | none (static only) |
| GTA harness + ScriptHookV plugin | `gta/` | GTA V (tmux `gta5`) |
| GTA collision extraction + attach volumes | `volumes/` | none (reads game files) |
| MSM2 asset extraction | `assets/` | none (reads game files) |
