# claude-yank: the web yank / spin throw, finishers and takedowns (user scope 2026-10-10)

Worktree data/worktrees/claude-yank (branch claude-yank), scratch data/scratch/claude-yank. Lead's own workstream.

## Handoff

- Recon: docs/re/web-yank.md. Hold Y on an enemy in MSM2 = HeroStateWebLineFire (ported, hosted for the web strike)
  then HeroStateSyncedThrow (0xb23e310 / Local 0xb23e410, 2.2 KB of own code) through TM +0x268 (0x110d4b0) /
  TM +0x480 (0x1120e60). Nothing ported yet.
- The throw, the finishers, the takedowns and MeleeAir with a target all run on MSM2's SyncedAnimManagerGame
  (ClassInfo 0xb87e080, base SyncedAnimManager 0xc24eb60; code 0x3699000..0x36a1800: 162 functions, 31 KB; largest
  0x369f486 2902, 0x369e430 2399, 0x36a1160 1712, 0x3699f7a 1589, 0x369b383 1378 bytes). The host stands in for it
  (HostMeleeSynced: guest-anchored sync-joint alignment). Next step: port it with oracles, starting with the calls the
  ported states already make through engine interfaces (start 0x369cc80, add 0x369cf80, join 0x369d2e0, motion
  0x369f210, rate 0x36a0970, participant time 0x369e370, started 0x36a1040), against the recorded managers of
  dev/enemyreact-2 / -3 (hooks sam_add, sam_start, sam_motion).
- No finisher or takedown reference exists: dev/enemyreact-3's `finisher` presses started no state (no focus). A take
  with a full focus bar (and a stealth takedown) is needed once the test set recording frees MSM2.
- Parallel: claude-webshooter (RB web shooter, hero side) and claude-rangedtarget (ranged targeting), two Sonnet 5.5
  workers, offline ports with oracles; the lead reviews and wires them.
- Ours, later: the same throw on vehicles (cars, tanks, helicopters) and the weapon yank.

## 2026-10-11 Finisher takes: the focus bars held full, no finisher yet

- Hook: new spec action `copy <dst> <src> <size>` (harness/hook README): game memory copied at a hook's entry.
  re/specs/enemyreact/focus.spec uses it on FocusAvailable 0x10f2b60 to copy each bar's max over its fill (four
  (fill, max) pairs at HeroSpiderAssaultManager +0xe8) and records the manager and AddFocus 0x10f1ed0.
- fight.py: a target whose actor is not upright (up y < 0.8) is down and skipped (defeated, webbed enemies keep their
  WAMTarget with flags 0x43000); the nearest target is the one with the least horizontal distance + 2 x height
  difference, and no reach is met across more than 2.5 m of height (the hero stood on a roof beside a downed enemy
  with the live ones 19 m away on the ground).
- dev/finisher-3 (plan x, finisher, x*2, finisher, x*3, finisher, finisher, x, finisher; focus.spec + picks.spec +
  state.spec; 10714 frames): bars 100/100 x 3 throughout; after the first hit's AddFocus (frame 12092, amounts 3
  and 2) the manager's +0x110 = 2 and the combo count +0x118 = 3. Y+B (pad 0xa000, 9 frames) at record frames
  ~12573 (AlertedIdle, a standing enemy 2.9 m away), ~12891, ~12972 and ~13094 started no state and no WAM move
  (wam_start only on the X presses: 11955, 12819, 13020). Peter died at 13078. The hook's HUD shows three full bars.
  So the active finisher has a gate besides the bars and the combo count; not found yet. dev/finisher-1 and -2
  (same result, walking to a downed enemy) are deleted.
- fight.log's step frames are about 40 frames behind the recording's (the tail's last parsed frame).

## 2026-10-11 (2) The first finisher reference: dev/finisher-4

Why the earlier takes had none (claude-finisher's recon, docs/re/finisher.md, and what the takes then showed):
- The driver's nearest targets were the yard's mounted guns (WAMTargets that are never kOnGround / kNearGround,
  flags 0x40800), on roofs and walls. fight.py now skips them, sprints (RT) at what blocks it and runs up walls, and
  takes no reach across more than 2.5 m of height. Peter reaches the hunters in the yard at the first step.
- enemyreact/picks.spec's graph hooks ran for every enemy's graphs once a fight started (1800 calls a frame, 5 to 13
  fps): they record `within wam_pick` now. fight.spec's react graph hooks (rg_node_*) do the same and are left out
  of these takes.
- The hunters shot Peter dead within three seconds: re/specs/enemyreact/health.spec puts his health (Health +0xd0)
  back to 200 at HeroHealth's own handlers.
- The combo count (HeroSpiderAssaultManager +0x118, the finishers available) only rises in AddFocus on a hit:
  focus.spec copies the bar count over it.

dev/finisher-4 (plan finisher, x, finisher, finisher, x*2, finisher, finisher; specs finisher_gates (claude-finisher),
health, focus, picks, testset/state; 3977 frames at 60 fps): two finishers, wam_start at frames 4380 and 5686, each
with SpendFocus -200 (level 2), hero state HeroStateMeleeSynced; sheet looked at: an air kick into a hunter in the
yard, and the close-up ground finisher (the suit glowing, the ability wheel locked). The other three presses started
nothing (their gates are in the take's fin_* hooks).

Yank takes, not kept: Y held on an unaware hunter is the web strike (WebLineFire, TraversalStrikeFlight,
MeleeSynced); in a fight it went WebLineFire -> HeroStateWebYankGeneric (HTM +0x268 ran), not SyncedThrow, before
Peter died. re/specs/enemyreact/synced_throw.spec (HTM +0x268 / +0x480, HeroStateSyncedThrow and Local) is ready for
the next one; re/specs/gadgets/shot_target.spec for what a web shot does to its target.

dev/yank-1 (plan x, then yhold x 6; synced_throw.spec + health.spec + testset/state.spec; 5049 frames at 60 fps):
WebLineFire -> HeroStateWebYankGeneric at frames 4521, 5189, 6557, 7222 and WebLineFire -> HeroStateSyncedThrow at
5857 (120 frames: st_enter / st_manager / st_data / st_exit once, st_step / st_1277180 / both batches / stl_check /
stl_batch 120 calls, HTM +0x268 five calls, HTM +0x480 none). The yank needs the fight started and Y held 1.5 s; on an
unaware hunter the same press is the web strike.

## 2026-10-11 (3) The Web Whip reference: dev/whip-1

claude-yankport's recon (docs/re/web-yank.md): the weapon yank is yank kind 0x13 -> HeroStateWebYankAndThrow, picked
when RB is pressed during the yank, the hero has the WebWhipPitchPerk and the target holds a droppable weapon. The
save owns the skill (pause menu, Skills: the Shared tree is 100 %, 5 points unspent); the earlier takes never pressed
RB. fight.py's new step `whip` holds Y 1.6 s with RB pressed 0.9 s in.

dev/whip-1 (plan x, then whip x 8; re/specs/enemyreact/web_whip.spec + web_yank_generic.spec + synced_throw.spec +
health.spec + testset/state.spec; 6365 frames): WebLineFire -> WebYankGeneric -> HeroStateWebYankAndThrow one frame
later at record frames 3917, 5233 and 5927; WebYankGeneric alone at 4578, 7294 and 8648; HeroStateSyncedThrow at
6634; one line fire (7897) went nowhere.
