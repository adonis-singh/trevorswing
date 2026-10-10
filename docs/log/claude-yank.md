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
