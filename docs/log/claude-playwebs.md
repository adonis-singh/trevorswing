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

## Other

- tse_game segfault (offline replay of play1 rows 7727+, ground wall-crawl entry): GtaCameraWorld::controller from
  HostWallCrawl enterRequested -> CameraEnter. Not reproduced in GTA.

## Web wings feel: "couldn't go up even with plenty of speed" (play1's 5 glides)

- Pitch sign is right: stick back (ly -1) climbs, forward dives. 71852: entry 66 m/s, ly -1 -> vz +4 to +42 m/s while
  speed drops to 28 (speed into height); 70285 the same. Triangle and ly come through GTA's controls unchanged (ly =
  -INPUT_MOVE_UD, GTA's 0.25 dead zone undone in input.cpp).
- What reads as "no climb": control authority after deploy ramps from 0 at 0.66 s to full at 1.5 s in state (setup
  config S +0x148/+0x14c, 0.85/2.0 in the alternate mode; wings.twt from the MSM2 recordings). 67490 (62 m/s): ly -1
  from the deploy, no climb for ~0.7 s, then +5 m/s. At 25-28 m/s (73008, 69436) a pull-up only slows the sink.
  This is MSM2's driver as recorded (abilities_wings_host exact on 403k checks with recorded axes).
- Perks: the selected set is the recorded Peter save's: WingsuitLift (lift x1.0 instead of 0.85), WingsuitDiveBoost,
  WingsuitSteering; WingsuitDrag is not in it (drag x1.15 instead of 1.0). `perks save,WingsuitDrag` would add it.
