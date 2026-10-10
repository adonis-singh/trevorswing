# claude-phase1: finishing Phase 1 (user scope 2026-10-10, AGENTS.md "Phase 1 finishing scope")

Worktree data/worktrees/claude-phase1 (branch claude-phase1), scratch data/scratch/claude.

## Handoff

- The branch is main + claude-enemyreact (26 commits) + claude-audio-combat (5) + claude-spidersense (16) + the
  one-hit rule, rebased on main f85ae7727. Not merged: spider sense has ~20 always-throw paths (docs/log/
  claude-spidersense.md) not yet exercised, and the gunmen's fire timing is a stand-in.
- claude-enemyreact's uncommitted MeleeAir-with-a-target port (vf48/vf56/vf57 with the SyncedAnimManager) is the WIP
  commit b52464b9f on claude-enemyreact; it does not build (air.cpp's MeleeAirCalls and tests/state/melee_air_oracle.cpp
  lack the new calls) and is reverted here. With one hit per enemy the launcher's air juggle is not reached.
- Dev loop: one kept GTA (`session.py --owner claude --keep ...`), then per change `gta/harness/gta.sh reload
  data/worktrees/claude-phase1` (66 s: build + hot swap) and `session.py --owner claude --attach --name X
  gta/harness/combat_check.py` (20 s). Oracles: run with `ulimit -c 0`.
- Next: (1) what MSM2 picks for a killing blow and whether the bodies should fly (the react graph's FlyBack on the
  final blow; enemy_picks status), against an MSM2 take of a kill; (2) spider sense in the kept game with armed peds;
  (3) hits on vehicles and objects (ours); (4) more health; (5) RB web shooter, web yank / throw, ranged targeting,
  finishers and takedowns; (6) the offline host with stand-in peds for fuzzing combat without the game.

## 2026-10-10 Reinstall recovery, the one-hit rule, first in-game run

- MSM2: the repack installs v1.130.1; the port is built against v1.131.0 (data/re/image.npy), shipped as
  `_Update to v1.131.0/` in the install: copied over (0 differing bytes in every section against image.npy). Before it
  seven oracles crashed (stubs landed mid-function); after it all pass (spider sense 3.5 M checks, threat queue 2 M,
  threat windows 4.1 M, air hit react 6.5 M, wall flop 2.4 M, 0 mismatches).
- GTA: RUNE ISO extracted with 7z (no mount), installed under Wine into ~/Games/GTAV (install-gta5.sh), Crackfix and
  ScriptHookV copied in. Lost inputs: ipl_active.txt (the plugin now asks GTA itself, main 84b44f3ea),
  outfit_save.json (boot records it when missing).
- One hit per enemy (2d633d890): HostWam's kill check answers a kill for every GTA ped; a ped MSM2 drives dies when its
  reaction hands it back (GtaWorld::releasePed), any other at the hit.
- GTA, kept game, gta/harness/combat_check.py (2 peds 1.6 m ahead, 6 X presses 0.9 s apart):
  main f85ae7727 (session combat-main-20261010-225254): first ped knocked down, second flees, both alive.
  claude-phase1 7f1751a32 (combat-p1-20261010-225452): ped 1 dead at 0.68 s, ped 2 dead at 1.81 s, one press each;
  enemy_starts 2, joins 2, ragdolls 2; no fatal. The bodies drop next to Trevor. Sheets: combat_sheet.jpg in each
  session directory.
