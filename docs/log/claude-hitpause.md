# claude-hitpause log

## Round one (2026-10-12): the hit pause, recon, port of the component, state hosted

Branch claude-hitpause from claude-finisher 15cd49483. Nothing was run live; no take recorded; no mutant sweep.

**Chain** (docs/re/hit-pause.md has the evidence and tags): the clip's SyncedAnimImpactEvent payload `HitPauseDuration` (+0x38; -1 / absent = the move's
WAMDamageProperties +0x54, `mgr +0x1174`, which is 0 in all 82 of Peter's action nodes) -> AnimImpactEventManager 0xaf64e0 (gates SkipHitPauseOnNonBots / NonTargets,
`Apply` 0x342a450 on the hero, the target on a pending list) -> the target's share through the confirmation handler 0xaf7a10 or the bots' call to 0xaf6010 (the hero's
remaining pause, or the HeroTargetHitPauseModifier's) -> HitPause component (ClassInfo 0xc219b00): remaining `+0x60` counts down on the **real** frame time (0x342a8a0:
sim dt over the global scale), flags the actor's AnimControllerComponent `+0x48 |= 4` every frame, optional shake through PostOffsets. The global time scale
system is not involved. Combo clips name 0.01 .. 0.1 s (200 of 503 clips with impacts); finishers name none (-1 / 0 / absent): a finisher has no hit pause.

**Takes' numbers**: no take hooks the pause. The hero's actor matrix stands exactly still for 3 to 5 frames after lunges / impacts in all six takes
(scripts data/scratch/claude-hitpause: series.py, freeze_scan.py, pair.py), glob 1.000, Frame.dt unchanged: consistent with 0.04 .. 0.067 s pauses; the
clip / impact of each stand-still and the target's pause are not proven (hit-pause.md section 4).

**Ported** (port/include/msm2/hit_pause.h, port/melee/hit_pause.cpp): Apply, End, Tick, IsPaused, the system dt, the duration rule and target gates of 0xaf64e0.
Checked by tests/melee/hit_pause_test (a fake actor, no game files): frames per duration (0.03 s = 2, 0.04 / 0.05 = 3, 0.067 = 5, 0.09 = 6, 0.1 = 7 at 60 fps, the
apply frame included), the same under global scales 0.2 and 0.05 (real clock), Apply's max rule, deferred states, shake sign, the duration / target gates. **No exe
oracle was run** (the 1,000,000-case oracles of the other melee words need the swingoracle stubs for 0x28a4e20 / 0x28a4d40 / 0x29bd7b0 / 0x29ba570 / 0x28a42c0:
NOT DONE), and no replay (no take has the data).

**Hosted**: HostWam (wam.cpp / wam.h) applies the pause at an impact's confirmation (requestSent with an impact index) to the hero and the hit ped (payload / move
duration, the Skip gates from the move def +0x2c0 / +0x2c1, every GTA ped a bot) and ticks it each frame on the real input dt (ported.cpp setRealDt(inputDt_));
`heroHitPaused()` / `pedHitPaused(ped)` report it. Compiles; melee_manager_host PASS (it does not exercise it).

**NOT DONE, in build order**: 1. a take with the hooks of section 5 of the doc (Apply's arguments, the AnimController flag use, the clip time per frame) to settle what
bit 4 does to the clip; 2. the exe oracle of Apply / Tick / End (1,000,000 cases) and 0xaf64e0; 3. wire `heroHitPaused()` to the hero's melee clip advance (ported.cpp) and
`pedHitPaused()` to the ped's reaction clip (enemy.cpp `b.graph.advance(...)`, the guest clock EnemyHero::dt; another worker's file); 4. an offline host test checking the
paused frames against a take; 5. the target's share exactly (handler 0xaf7a10 byte +0x150, 0xaf6010, HeroTargetHitPauseModifier), the pending list, the whip's message,
the other Apply callers; 6. the camera/rumble parts of the impact (not in this mechanism); 7. the class default of an absent HitPauseDuration.
