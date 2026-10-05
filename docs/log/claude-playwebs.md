# claude-playwebs: "no webs at some places", "web wings sometimes don't work" (live play, 2026-10-05)

Source: the user's live session log data/gta/ctl/play1.csv (+ _answers.bin), frames 67490-130xxx, 22:58-23:13.
Triangle = Pad::Y = 0x8000 (GTA frontend action 204); the host reads it with IS_DISABLED_CONTROL_PRESSED, so GTA
does not eat it, and play1 has no Triangle press while GTA had the ped (0 presses with host=gta).

## Web wings: a stale ability lock (host bug, fixed in dcac38b6b)

- play1: glide entered 5 times (frames 69436, 70285, 71852, 73008, 75083) and never after the glide->swing at 75144,
  though ~90 later presses came from the same states (fall, swing_jump, swing_release, jump).
- MSM2 (toggle mode, setting 0x5a = 1): when the glide ends, the TM input update clears +0xae6 and takes a timed
  HeroAbilityLock 0x3e for 0.4 s; TransitionWingsuitGlide fails while TM +0x7c4 bit 30 (lock 0x3e) is set.
- Host: the lock's timed entries store an absolute end (now + 0.4). Ported::reset() restarts the actor clock now_ at
  the GTA air time (first ground frame after GTA had him airborne, or an RT entry from GTA's air) but left the entries
  at the old clock. From the answers log (tracker dt, TM +0x7d0 bit 28 = in glide): glide end 75146 at clock 68.6,
  lock until 69.0; reset at 75496 (GTA had him "in air" on a ledge for 280 frames); later resets at clock 82.9, 81.4,
  82.2, 38.3, 63.8, 95.6, so the clock rarely passed 69.0 again and every Triangle press failed on that lock.
- Fix: reset() moves the timed entries with the clock (end += airTime - now_), keeping their remaining time; like the
  tracker's own lock timers they only run on host frames. tse_game: idle+slingshot+glide replay identical before and
  after; a long replay (rows 14934-26000) diverges at a wall run where a stale lock also changed the old run.

## RT without a swing (60 of the presses in play1)

| count | case | why |
|---|---|---|
| 30 | falls/jumps above the rooftops, e.g. 79386 h 165, 81326 h 44 at -69 m/s | no swing volume above him within 60 m (data/gta/volumes, checked with volumes/runtime.py): MSM2's hunter has nothing to attach; the swing starts once he falls below the roofs (11 cases 0.3-1 s later) |
| 13 | glide/release/fall under 2.5-7 m, landing before the press counts | landing; TransitionSwing also needs mover +0x440 >= 0.5 m |
| 9 | RT next to a wall (-191,-594,49 rooftop; 78518) | MSM2 turns RT at a wall into a wall run. Host issue seen there: wall_run_outro_up holding still at zero velocity for ~0.6 s (75594-75666) before a fall |
| 5 | RT on the ground in GTA mode | MSM2: RT alone on the ground does nothing (A jumps) |
| 3 | jump rising faster than TransitionSwing's limit (vz 10-14) | MSM2 rule |

- Coverage guard: one exit, frame 93398 at x = -1100 (west edge of the engine cache, Del Perro), correct.

## Wall run stop at the top of a low wall (host bug, fixed in 0af8a3f58)

- play1 75594-75666, rooftop -191,-594,49, five times: jump + RT into a wall, wall run 2.5 m up, then 0.6 s still at
  zero velocity (graph 0x2f0e6f14 = HeroStateWallRunIdle's up clip), then a fall when RT was let go.
- MSM2: the wall run requests HeroStateWallRunIdle when the wall top is within 2.5 m (docs/re/wallrun.md step 12).
  In Idle, holding RT with the stick into the wall does not run up again (ReEnter refuses the up direction within
  2.3 m of the top), so the stop while RT is held is MSM2's. Letting go of RT tries TransitionWallCrawl from 0.75 m
  above the point (onto the wall top) before the fall.
- Host: Idle's TransitionWallCrawl returned false, so the release always fell. It now goes to HeroStateWallRunToWallCrawl
  through the same HTM +0x520 hook as the running wall run. tse_game replay of rows 8000-8300: Idle, then crawl on
  the release (frame 179). Idle has no MSM2 recording (only the exe oracle); why the wall run took Idle there and not
  TopMount (MSM2 tries TopMount for tops under 6 m first) is not checked.

## tse_game / GTA segfault on a ground wall crawl entry (host bug, fixed in 73ff9a040)

- GtaCameraWorld::controller read CameraHero.tracker == null: the crawl's OnEnter camera cut runs before the
  traversal's first camera frame, and CameraHero was only set by a camera frame. GTA hits it when the first entry after
  boot or after a fatal hand-back (Host::recover rebuilds the traversal) is a ground wall crawl (walking into a wall).
  A segfault is not a C++ exception, so in GTA it is a crash, not a hand-back. Later entries read the previous
  traversal's stale hero instead.
- Fix: placeCamera (every hand-over from GTA) sets the camera's hero for the current pose. The play1 rows 7727+ replay
  now runs; the idle+slingshot replay is byte-identical.
