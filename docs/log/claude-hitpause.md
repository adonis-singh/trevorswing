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

## Lead review of round one, and what IDA adds (2026-10-12, light-compute mode: no game, no merge)
Read the commit (73f56decb): the recon and a port without an exe oracle; the pause's state is hosted and nothing
consumes it. Not rerun beyond the worker's own tests. It stays on its branch until the freeze is understood.
Read by the lead with Hex-Rays (re/ida.sh), on the open point "what does bit 4 of the AnimController's +0x48 do":
- 0x28fc5c0 (the controller's post pass): flag 2 runs the per-driver pass 0x28fefd0, flag 4 runs 0x28ff400 with the
  frame's float, flag 8 a third; each only when the actor's joint 0x0b11b6b9's vector is not above a threshold. So
  flag 4 selects the POST-OFFSET pass (the hit pause's shake of the actor), not a stop of the clip's time. The clip's
  freeze is elsewhere.
- Apply's immediate path (0x342a3a0, .data byte 0xa17e880 set): the max rule on +0x60 / +0x64, the shake vector, then
  with freeze = 0: 0x28a4e20(actor), the controller's flag 4, and 0x342a000; with freeze = 1: 0x28a4d40(actor) and
  0x342a000. End (0x342a070) resets a component found by the handle at +0x5c (0x33b27c0: its +0x8c .. +0xc0 block
  back to zeros and 1.0: the post offsets) and calls 0x28a4e20(actor) again.
- 0x342a000 posts **HitPauseUpdateEvent** (0x538e3489) to the actor with two zero floats (Ghidra shows the key;
  Hex-Rays drops it). Whoever handles that event is what holds the hero's clip and mover for the pause. Not found
  statically: the key occurs in code only at this post and in the event class's own functions (image scan), and the
  event's descriptor (.data 0xa81f4b0) is referenced only by its registration 0x325920 and its class functions; the
  handlers are registered some other way (as the time scale filter 0x10b7ac0 is, through a global id, 0xc40cf0).
Next for this row, in order: (1) the take the worker specifies, plus a hook that lists the handlers run for
HitPauseUpdateEvent (the dispatcher 0x2a3eea0's delivery) and the hero's clip time per frame; (2) the exe oracle of
Apply / Tick / End; (3) the freeze wired to the hero's and the guest's clip clocks. Until (1), no clip is frozen on
the host and nothing of this branch changes what the player sees.

## Round two (2026-10-12): the take dev/hitpause-1, the exe oracle, the replay, the freeze on the host

Rebased on main (feb00de04 + the ranged target commits). No game started, no take recorded, no mutant sweep beyond three hand mutants at 300,000 cases.

**The rule (docs/re/hit-pause.md section 0, measured on dev/hitpause-1 and replayed)**: the animation is held at every anim solve during which the actor's HitPause has time left.
The tick (before the solve) subtracts the real frame time and ends the pause when `remaining <= dt`, the ending frame already steps. A pause applied before the solve of its frame
holds that frame too (4 frames for 0.06 s, 5 for 0.068 s); one applied after it (a synced guest's reaction answers late in the frame) holds the next ticks only (4 for 0.068 s).
The hero's matrix does not move, the manager's clip times of hero and guest stand still to the bit and step again together on the thaw frame.

**Who applies what in the take** (19 Apply calls in 16 frames, by return address): 9 the hero's own pause from 0xaf64e0; 3 the guests' share from 0xaf6010 (the hero's remaining time,
same frame, at BotStateSyncedHitReact's start); 3 the guest's second 0.0334 s pause from BotStateWallFlop's wall hit (0x8943c0, state field +0x1ec); 4 an attacking hunter's own
0.1 / 0.075 s from 0x330b7c0 (the melee-attack states' message handler). Combo_Ground_1 hits 0.06 s, Combo_Ground_3 / Combo_Wall_1 / Combo_Wall_2 0.068 s. Whether a hit's pause comes
before or after the solve depends on the target (a guest's synced reaction answers late, an ordinary hit reaction at once): one swing hit a guest and another enemy and showed both.

**Oracle** (tests/melee/hit_pause_oracle.cpp, 1,000,000 cases, 0 mismatches, 8,050,946 checks, 6.7 s): Apply 0x342a450, Reapply 0x342a3a0, Tick 0x342a220, End 0x342a070 (0x342a000 real),
0xaf64e0 and 0xaf6010 (the pending list) against the port on random images with NaN / infinities / signed zeros / equal values. It found four errors in round one's port: the event post
was missing (Apply and every continuing Tick post HitPauseUpdateEvent), the end test and the vector test took NaN differently from the SSE compares, and the vector is negated only when
the actor has PostOffsets. Mutants killed at 300,000 cases: end test `dt >= 0` -> `dt > 0` (23,269 mismatches), negation without PostOffsets (17,789), std::max for vmaxss (11,036).

**Replay** (tests/melee/hit_pause_replay.cpp on dev/hitpause-1, 229 checks, 0 mismatches): 19 Applies and 79 Ticks against the component images before and after, the 98 posts and Ends in
order, 25 held frames and 6 thaw frames against the manager's clip times. The test set (tests/testset.txt) was not touched: the take is a dev session; the ctest entry names it.

**Host** (commit 38ff16efc and the follow-up): HostWam stages a synced guest's hit pause for the next frame's start and applies any other target's at once, ticks before the impact manager's
update, keeps the pending list per move (cleared at AnimDamageStart / the end); `Ported::animAdvance` advances the hero's graph with step 0 and no events while `heroHitPaused()`; the three
`Paused()` environments of the melee states (0x342a180) read it; HostEnemies gives each ped a HitPause (share at the guest's join, `HostEnemies::pause` for a pause only it has) that holds
its graph, reaction clip and flight on the unscaled frame time (`EnemyHero::realDt`; it falls back to the dt if 0). The guest's component runs one frame ahead of the hero's because the
manager reads a guest's clip before the bot host advances it. Tests: hit_pause_host (real HostWam over the press rig: 4 held frames after a guest's impact, the impact's own frame and 3
more for any other target) and melee_manager_host's new section (real graph, manager and bot host: Combo_Wall_1 with the take's ticks: 4 held frames, the first the one after the impact,
hero / guest / ped bit-equal across them, lockstep afterwards; a ped's own 0.0334 s with the take's 0.0169 / 0.0179 ticks holds one frame while the hero steps). The existing
melee_manager_host (59 checks), enemy_host (21), finisher_press_host and takedown_press_host still pass.

**Stand-ins**: no HeroTargetHitPauseModifier; share asked at a synced guest's join only (KnockUp / Flung starts are not hooked); BotStateWallFlop and the enemies' own pauses not hosted;
the hero's mover and the camera are not held (not looked at); the ped's tick uses the current frame's real dt for the next frame's; the GTA ragdoll is not held. See hit-pause.md section 6.

**What the lead should look at in GTA**: unarmed on a flat street with 2 or 3 peds near a wall, press X four times about 0.4 s apart on one ped. Each punch should stop for 3 to 5 frames
(0.06 .. 0.07 s) at the moment of contact: Peter's arm and the whole pose freeze, the ped's too when it is the move's synced victim (the wall combo's second and third hit), and both resume
in the same frame; the camera is not held (not looked at). Peds hit by a single ground punch are not paused (only the hero is). A video with the exact frames of the freeze against
dev/hitpause-1 (frames 3571 .. 3575 and 3979 .. 3984) is the check.

## Lead review of round two, and the freeze live (2026-10-12)
Rebased on main eef295b1a. Through tools/capped.sh: hit_pause_oracle 1,000,000 cases, 8,050,946 checks, 0 mismatches;
hit_pause_replay on dev/hitpause-1 229 checks, 0; hit_pause_test, hit_pause_host, melee_manager_host, enemy_host,
finisher_feel_host, takedown_press_host pass. One lead mutant (the tick's countdown adding instead of subtracting):
caught by the oracle (146,807 mismatches) and by the replay (124).
Live (plugin from this branch, clean plaza, `combat_check.py --peds 1 --presses 4 --gap 0.4 --survive`, sessions
hp-20261012-213832 and -213847; data/scratch/claude/hp_live.py: runs of frames on which the hero's melee clip time
does not step): the hero holds 3 frames in Combo_Ground_1 (phase 0.159), 4 in Combo_Ground_2 (0.264), 4 in
Combo_Ground_3 (0.256) and 5 in the ender (0.255 / 0.378), in both sessions; before this branch a combo played
straight through. The take's pauses are 0.06 s and 0.068 s: 4 and 4 .. 5 frames with the apply frame. The ped's
sent clip phase stood still on 3 of the ender's 5 frames in one session and 2 of Combo_Ground_2's in the other (the
script compares the ped's phase only while its clip stays the same: a reaction that starts at the hit is not
counted). No fatal. Not looked at frame by frame in the video.
