# claude-hitfx: what a melee impact does besides the pause and the slow motion (rumble, camera, sound)

Worktree data/worktrees/claude-hitfx, branch claude-hitfx. The findings are docs/re/hit-effects.md; this is the round's log.

## Round one (2026-10-12)

**Asked**: the scope audit's gap "nothing on the host reads an impact's ImpactLevel / VibrationLevel / HeroMeleeVibrationEvent or runs the hit effect: no rumble,
no camera reaction; the knock-out's sound never compared".

**Found**
1. The rumble was not missing. MSM2's rumble of a hit is Wwise Motion from the victim's Conduit (`HAP_Hero_melee_impact_punch / _kick`, the killing variants,
   a left / right pan switch) and from the finisher clips' `HAP_Finisher_*` SoundEvents. The host has posted exactly these since the combat audio merged
   (ApplySounds 0xaf6ac0): sessions hp-20261012-213847, rt-melee-20261012-231450 and rt-fin-20261012-231604 show the posts and motor levels up to 1.0 for 4 to 6
   frames per hit (left for a left kick, right for a right punch). What is unknown is whether the levels equal MSM2's: no take has the motors at a hit.
2. HeroMeleeVibrationEvent (0xaf6f70) is posted at every hit and answered by nothing: no reader of its type id in the exe, no Conduit, config, actor or node
   graph of the install names it. Ported with its level rule; the host counts it.
3. The camera's reaction is Camera2::CombatCameraHitEffects on the combat camera: a lens offset armed at the move's start (only for a move with a target),
   blended in 0.0333 s after the clip's impact event, held to 0.5 s, returned at exp(-2 t). -4 / -7.5 / -10 / -12.5 degrees by level; the move names the
   level (FOVLevel) or the clip's impact does. The follow camera's config has no entry.
4. Ordinary hits, enders and finishers of Peter's base moves do not shake the camera: ApplyCameraShake is on 7 of 82 nodes (ParryAttack, three wall
   thrashes) and no such clip has a CameraShakeAnimEvent. dev/hitpause-1's camera matrix does not move at the hits.
5. The damage request's "hit effect" 0x3409b40 is the generic shot / hit pipeline (particles, decals): neither camera nor rumble.

**Done**
- docs/re/hit-effects.md.
- port/melee/hit_effects.cpp (msm2/hit_effects.h): 0xaf6f70, 0xaf6870, 0x9d3570, 0x9d36c0, 0x9d33b0, 0x9d3420, 0x9d4930, 0x9d4060, 0x9d3210, 0x9d3fe0,
  0x9d3df0. tests/melee/hit_effects_oracle.cpp: 1,000,000 cases, 2,791,231 checks, 0 mismatches, run once (the first full run; a 20,000 case run before it
  found a wrong stub of mine, no port difference). Three hand mutants killed at 300,000 cases (864 / 1,038 / 17,212 mismatches).
- Host: gta/plugin/src/msm2host/hit_effects.h (the install's config, HostHitFx), the ops from HostWam, the lens in Ported's camera frame, the level shakes
  when the baked set has them. anim_camera.h's "NO LENS KICK" line is gone: the lens the anim camera blends from carries the offset.
- tests/host/hit_effects_host.cpp: 26 checks pass, among them the take's wall combo (dev/hitpause-1 frames 3950 .. 4075): the lens offset within 0.145 degrees
  on every frame, 0.005 at rest. hit_pause_host (6), finisher_press_host (47), takedown_press_host (92) and melee_manager_host (59) still pass.
- gta/plugin/tools/camera_shakes.py bakes the four melee impact shakes too. **The bake was not run** (camerashake.tcs has 38 shakes, none of them these):
  until it is, the host spawns no impact shake (HostShakes::has). Wall-clock time of that bake: not measured by me.

**Edits in files other workers touch** (kept small):
- wam.h: `HitFxOp`, `takeHitFx`, `hitFx_`, `hitFxStart`, `impactFx`, one include.
- wam.cpp: `ImpactLevelOf`; three more payload fields in the impact Env's `loadData` (ImpactLevel +0x4c, OverrideVibration +0xc8, VibrationLevel +0xcc);
  one call in `CombatCameraStart`; `CombatCameraMoveEnd` pushes the end; one call in `requestSent`; the two new functions.
- ported.cpp: one include, two members, `hitFx_.reset` at the mode entry, three lines in the camera frame, the new `hitFxOps`.
- camera_shake.h: `has`. anim_camera.h: the comment. hero_audio.cpp: a comment corrected (the claim "no Peter clip sets an AudioAttackType" was wrong).

**Not done, and why**
- Joint tracking and roll (0x9d43b0, 0x9d28e0 446 lines of Hex-Rays, 0x9d3e00): the camera's turn after the hero's cameraTarget joint. Needs the joint's
  position in camera space each frame and a take of its words (docs/re/hit-effects.md section 9 has the hooks).
- The comparison of the rumble's levels and of the sounds with MSM2: no take has them (one unblocked hit with audio posts, none with the motors).
- The finisher's lens through the anim camera's blends against a take (finisher-feel-1 .. 4 have cam_lens): not replayed.
- The AudioAttackType gap of the impact sounds (section 7): needs the nested payload value in the baked clip events.
- The impact camera context 0xaf5510 (AirSlamDown, WebStrike) and the hit events of 0xaf8640.
- Nothing ran in a game: the lens kick has never been seen on GTA's camera.

**Mistakes of mine on the way**: I first took the hold's start time for a clip with two impacts from the first one (the take follows the later: a frame
early otherwise) and ran the component's update after the start of the same frame (the take shows the update first); both found by the take replay, both in
the host now. The phase-out's factor cannot be the formula's with the install's zero distances and the take's full kicks: left off, as a stand-in.

Tools used: re/ida.sh (decomp, xrefs, data), re/disasm.py, re/image_find.py, assets/scan_assets.py, assets/msm2lib (Conduits by event name, clip payloads, the
WAM nodes' camera and FX properties). New tool: assets/conduit_events.py (a Conduit's filters and responses by event name: how the rumble's source was
found; assets/scan_assets.py's byte scan cannot find an event a Conduit names). Scratch data/scratch/claude-hitfx deleted.

## Lead review of round one, merged (2026-10-13 00:30)

Rebased on main 0ad58c074, whole tree built. hit_effects_oracle 1,000,000 cases, 2,791,231 checks, 0 mismatches;
mutants of mine: the blend out's (1 - s) made s: 45,979 mismatches; its age test made >=: 1,589; the reset's
"returned and settled" made "or": 32,921. hit_effects_host and the six host tests round it pass.
Live (the kept GTA, this build), no fatal:
- hfx-combo (four X 0.4 s apart on a ped that survives, one_hit 0): GTA's rendered lens 39.4 -> 36.8 after the first
  hit -> 34.4 after the second, held, then out to 43.0 at the ender (its +5) and back to 39.4 over about 2 s; the
  largest step in one frame 1.6 degrees.
- hfx-whiff (three X with no ped): the lens stays at 39.43 on every frame.
The camera shake table is rebaked with the four melee impact shakes (camera_shakes.py: 42 shakes, 25,212 bytes, under
a second; data/gta/tuning/camerashake.tcs replaced).
The worker's finding stands as the row's state: the host already rumbles at every hit (Wwise Motion through the
victim's Conduit), ordinary hits and finishers of Peter's base moves have no camera shake in MSM2; MSM2's motor levels
at a melee hit are in no take. Open: the AudioAttackType of 23 clips (special impact sounds), joint tracking and roll
of the hit effects, the take of docs/re/hit-effects.md section 9.

## Round two (2026-10-13)

**Asked**: the take's spec first; the AudioAttackType gap; joint tracking and roll with an oracle, hosted; if time, the phase-out and the two-impact clip.

**Done**
1. `re/specs/enemyreact/hit_effects.spec` (16 hooks; it merges with finisher_feel, hit_pause, health, focus and fight.spec: 182 hooks). My first version
   hooked five hot functions behind `callers` ranges and every actor event's post; the lead's first take with it ran at about 5 fps and was thrown away. The
   committed spec is the light one: the component's own pre / post dumps hold what those hooks were for (the impact time chosen +0xdc, the joint +0x94, the
   sample after the controller's transforms +0x88, the hold flag +0xbc). 0x994570 (the CombatCameraMover's distance) is a 9-byte leaf and was never hooked:
   the phase factor is the component's +0xfc.
2. The special impact sounds: `HeroAttackTypeName` from the clip payload's AudioAttackType (docs/re/hit-effects.md section 7). The baked clip events
   already hold the nested value, so nothing is read anew; the event builder moved from hero_audio.cpp into conduit.cpp (`ImpactConduitEvent`) so it can be
   tested without the Wwise engine: tests/host/impact_sound_host.cpp, 9 checks against the install's Conduits. Checked on the install's clips with the
   bake's own `payload_fields`; not checked on the TSAG files or in a game.
3. Joint tracking and roll: `Track` (0x9d43b0), `Solve` (0x9d28e0), `Turn` (0x9d3e00), `TurnY` (0x311b050), `TurnAxis` (0x311a840) in
   port/melee/hit_effects.cpp; in the oracle (1,000,000 cases, 2,693,356 checks, 0 mismatches, run once after two development runs of 30,000 and one of
   60,000). Hosted in HostHitFx (track, turn) and Ported's camera frame.
4. A wrong finding of round one, corrected: the config classes' SetDefaults is vf10, not vf12, and the defaults are not 0 (BlendOutDuration 0.7 s, the
   phase-out's 4.5 / 3.5 m, reset gain -2.8, minimum distance 3.5 m, joint entries 1 / 1 / 1 / 2 degrees). The host loaded the asset with zeros for them:
   its lens kick dropped to the slow decay after the hold where MSM2 blends out over 0.7 s. Found when the tracking's reset gain "0" made no sense (the
   offsets would never return). The structs now carry the defaults and the loader keeps them for absent fields.
5. A second wrong reading of round one, corrected: cam_cm +0x1c0 is a level yaw frame, not the rendered camera. The camera actor after
   FollowCameraMover vf14 (nav_cam2) rolls 0.6 to 0.85 degrees in dev/hitpause-1's wall combo.

**Numbers**
- hit_effects_oracle: 1,000,000 cases, 0 mismatches. Mutants at 300,000 cases: the solve's pull-back `>=` as `>`: 3 mismatches (killed); the roll target's
  clamp order: 24,219 (killed); the sample's threshold `> 0.01` as `>=`: 0 (**survived**: no random step is exactly 0.01).
- The development runs' mismatches were mine, not the port's: a stub that checked the model pointer without the +0x5f rule (898 stub errors), and the
  static identity matrix 0xa019980, which the file holds only the first float of (135 false mismatches of the turn in 30,000 cases; the port was right).
- On the tree rebased on main cae7f1701 (TSAG0005): hit_effects_host 34 / 34, impact_sound_host 9 / 9, hit_pause_host 6, finisher_press_host 51,
  takedown_press_host 96, melee_manager_host 59, the oracle again at 200,000 cases (539,052 checks, 0 mismatches). ported.cpp, wam.cpp, conduit.cpp and
  hero_audio.cpp compile with the mingw toolchain (objects only; the plugin was not linked).

**Edits in files other workers touch**
- ported.cpp: the camera frame's hit-effects block (the joint sample, the turn of `cam_`): 6 lines. No change to wam.* this round.
- conduit.h / conduit.cpp: `ImpactConduitEvent` and the payload enum tables (moved from hero_audio.cpp); hero_audio.cpp: `impactSound` calls it.

**Not done, and why**
- The tracking against a take: dev/hitpause-1 has the rendered camera but neither the joint nor the component. The new take has both.
- What the AnimController's transforms at +0x5b4 / +0x5d4 and its flag +0x48 bit 12 are: not read; identity and clear on the host.
- Which impact of a two-impact clip 0x9d36c0 uses: 0x3256dd0 runs the clip's events through 0x28d7820 / 0x2938e10; the pick is not read. The host keeps the
  last (the take's Combo_Wall_2).
- The phase-out: read (it needs a CombatCameraMover; the take's mover is a FollowCameraMover) but not proven: the new take's +0xfc.
- Nothing of round two has run in a game.

## Lead review of round two, merged (2026-10-13 00:50)

Picked onto main cae7f1701 with three other rounds. hit_effects_oracle (with Track / Solve / Turn) 0 mismatches,
hit_effects_host and impact_sound_host pass. A mutant of mine on Solve's pull-back in camera space (the test made >
and the distance's sign turned): 54,590 mismatches of 2,693,356 checks.
The take: dev/hitfx-1 (peter_motorpool, video, 59 fps with the hooks, 9895 record frames; the light spec + finisher_feel
+ hit_pause + health + focus + a seven-hook cut of fight.spec in data/scratch/claude/fight_min.spec). Steps: fight:70
ends at frame 7214 (video 72.12 s); x@0.4*4 at 7438 (75.86), 7877 (83.20), 8432 (92.49); xhold 8873 (99.86);
x@0.35*4 9125 (104.06); finisher 9557 (111.29); fight:25 ends 11589 (145.27); finisher 11637 (146.08); x@0.7*2 12171
(155.00). Two takes before it were thrown away: with the whole fight.spec in the union its react-graph hooks
(rg_node_*: 1,190 calls a frame, 1.3 GB) took the game to 2 .. 5 fps. fight.spec must not go into a union whole.
Not looked at live in this pass: the lens' 0.7 s blend out, the tracking's turn and roll, the launcher's sound.

## Round three (2026-10-13): the take dev/hitfx-1

**Asked**: replay the component per frame from the take with 0 mismatches as the bar, settle the phase-out and the two-impact pick, replace the stand-ins
the take lets me replace; the motors against the host's; the sounds per hit; the knock-out by an ordinary hit. Numbers and tables: docs/re/hit-effects.md
section 10.

**Done**
- `tests/host/hit_effects_replay.cpp` (ctest hit_effects_replay, 0.3 s): the config 75 / 75 dumps bit for bit; the start 75 / 75; the update
  6006 / 6006; the turn with the solve 17341 / 17341; the sample 5529 of 6006 bit for bit, 413 within 0.1 mm, 64 through a quarter turn the take has no dump
  of. So the bar is met for four of five, and the sample's is not: the AnimController's two transforms are not in the take. Next take's hook: `hfx_ctl`
  (in the spec, not recorded yet, mid-function like fight.spec's mel_ev38).
- The phase-out: off, settled (+0xfc is 1 at all 75 starts).
- The impact time: read as the first event (0x3256dd0 = 0x28d7820 with one output). The host took the last: `HostWam::hitFxStart` now takes the front
  (wam.cpp, 3 lines). The take has no clip with two impact events, so this rests on the code, and round one's "Combo_Wall_2 has two impacts" was wrong
  (two hit pauses; one event at 0.3353 s). 61 of 75 starts equal the install clip's first impact event; 11 are scaled clips; 3 are Combo_Ender_Railing_v1,
  where MSM2 finds no event and kicks the lens at the move's start (open).
- The transforms: `kControllerIdentity` (the 16-bit identity MSM2 stores) in the host's track in place of the plain identity.
- The motors: the same events give the same motors on ordinary hits and the ordinary kill; nothing changed. `HAP_UI_FinisherAvailibility` drives no motor.
- The sounds: the victim's kStandard DeathEvent at a kill outside an active finisher (ENM_NV_DEATH_MASTER), `DeathConduitEvent` in conduit.h / .cpp, sent by
  `HeroAudio::impactSound`; `ImpactSound::finisher` (actor_events.h) from the move's selector bit 0 (wam.cpp impactSound, 2 lines).
  impact_sound_host: 10 checks.
- The knock-out: no slow motion and no kill camera in MSM2; the death voice, the death foley and 0.3 s of both motors tell it. Looked at on the video.

**Edits outside my own files**: wam.cpp (hitFxStart's event pick; impactSound's finisher flag), actor_events.h (one field), hero_audio.cpp (two lines in
impactSound), conduit.h / .cpp (one function). ported.cpp untouched.

**Mistakes of mine on the way**: the first replay of the sample kept the animation flag of the no-clip try when it printed the failures (101 false
differences); my first check of the impact time used the last event and the raw clip time and so "found" 14 differences, 11 of which are scaled clips.
A probe instance (Graph::Probe) of Combo_Ground_2 finds no impact event because it has no tags: not evidence about the game.

**Not done, and why**
- The sample's 477 frames: the transforms (above).
- Combo_Ender_Railing_v1's missing event: the same query finds it on a fresh instance; what differs in the game at that start is not read.
- The perfect-hit sweetener (Hero::HeroJustFrameTracker: 0xfac120, 0xfac310, 0xfac790): a tracker of its own with a press judgement and a suit flash; not
  ported. The yellow veins on the suit in the take are, by the look of it, its material parameter.
- The killing impact's haptic inside Kill_Heavy_v1 gives no motor output in MSM2 although it is posted: not explained; no host session of that variant.
- The launcher (the held X at 8873 made no impact) and the first finisher (did not start) are not in the take.
- The host's session csv shows `host_cam_fov` 39.43 through its hits (sessions of 10-12): that column does not carry the lens kick, so the kick against
  the host's own numbers was not compared here.
- Nothing of this round has run in a game.

## Lead review of round three, merged (2026-10-13 01:50)

Rebased on main 96929389a, whole tree built; hit_effects_replay (dev/hitfx-1), hit_effects_host, impact_sound_host,
hit_effects_oracle and the six host tests round them pass. No port changed, so no new mutants; the first-impact pick
has no clip with two impact events to test it on, as the worker says.
Live (GTA booted 01:44, this build), no fatal: hf3-x (one X, a ped 1.6 m ahead, dead at 2.32 s): at the hit's row
the posts are f96e4388 (ENM_NV_DEATH_MASTER), f6a08e48 (CHR_ENM_Hunter_Dmg_Med) and two more, the death voice first;
hf3-fin (Y+B): no f96e4388 on any row. Not heard: the games run silent.
The round's answer to the user's "satisfying msm feel when u knock em out": MSM2 has no slow motion and no kill
camera at an ordinary killing hit (time scale 1.0, a 0.068 s hit pause, the move's own lens kick, no shake); the kill
is told by the death voice, the death foley and about 0.3 s of both motors. The host has all three now. Missing: the
timed-press sweetener and suit flash (HeroJustFrameTracker), the ender kick's early start on Combo_Ender_Railing_v1.

## Round four (2026-10-13): the timed impact, the railing ender's lens, AlertedIdle

**Asked**: (1) port, oracle, host and replay Hero::HeroJustFrameTracker; (2) find why Combo_Ender_Railing_v1's impact time is 0; (3) host AlertedIdle
(PENDING 12) with an offline proof; (4) spec lines for the next take.

**Done**
1. **The timed impact** (docs/re/just-frame.md). `port/melee/just_frame.cpp`: the tracker's start, update, tick and AttackFailedEvent handler.
   just_frame_oracle: 1,000,000 cases, 2,300,074 checks, 0 mismatches; three hand mutants killed (8,959 / 9,571 / 616 mismatches at 300,000 cases).
   Hosted in HostWam (wam.h / wam.cpp: the tracker's image, `JustFrameEnv`, `justFrameUpdate()`, the three Comp54 hooks, `SendAttackFailed`): a timed
   impact sends the hero HeroTimedImpactEvent, which his Conduits answer with Play_FOL_Hero_Combat_PerfectHit_Swtnr. just_frame_host: 7 checks.
   The suit flash is named and left out. **No replay against dev/hitfx-1**: the take has neither the pad's presses nor the tracker.
2. **The railing ender: not found.** What is excluded is in docs/re/hit-effects.md 10.1 (the model's locator filter, the walker, the query's arguments);
   the suspect left is the instance's state at that start. The hooks that would show it are in the spec (hfx_find, hfx_find_track).
3. **AlertedIdle.** The stance the user sees is the hero graph's awareness tag, which Hero::Attitude (already ported and hosted) writes from its mode; the
   host's attitude never left 0 because its inputs had no combat. Now: `attitudeInputs()` (ported.cpp) gives it the CombatTracker's state and "the hero's
   state is a melee state"; the ground machine's two `CombatStance()` return the attitude (GroundFrame::attitude); `Request` takes the alerted class and
   `idleEnter` runs HeroStateAlertedIdle's four overrides (`port/state/alerted_idle.cpp`; state_alerted_idle_oracle: 1,000,000 cases, 6,000,000 checks, 0
   mismatches; three mutants killed: 11,823 / 18,824 / 6,427 at 200,000 cases). The rule, MSM2's own (AttitudeSelect): alert while the tracker is in
   combat and 5 s after, and 5 s after the last frame of a melee state.
   ground_host's new fight scenario (30 fps; a move on frames 60 .. 75, combat until 150): plain Idle and the passive tag before; attitude 1 from frame 60;
   the Idle after the move is AlertedIdle (76) with the tag on alert; both until frame 301, 5.03 s after combat ended; the plain Idle after, through the
   Idle driver's own stance check.
   MSM2's reference for the 5 s: dev/peter_ground_flat_ref (Jump 3001, JumpLandIdle 3044, AlertedIdle 3072, Idle 3207): the plain Idle comes 5.13 s after
   the jump's first frame; the attitude itself is not hooked there. dev/hitfx-1 has 22 AlertedIdle enters and no plain Idle (it ends in the fight);
   dev/thin-1 has no state hook.
4. The spec has seven more hooks for the next take, none recorded: hfx_find, hfx_find_track, jf_start, jf_update, jf_tick, jf_failed, att_phase_b.

**Edits outside my own files**: wam.h / wam.cpp (the tracker; about 60 lines), ported.cpp (attitudeInputs: 2 inputs; groundFrameIn: the attitude),
ground.h / ground.cpp (mine this round), tests/host/ground_host.cpp (the fight scenario), port/melee and port/state CMake lists.

**Mistakes of mine on the way**: I first named the tracker's time test "since release" (the slot's +0x40 is the last consume: only a press that has not
started a move counts) and its message a "move ended" one (it is AttackFailedEvent; HeroCombatActionEvent has the same two offsets and would have closed
every melee move). Twice I converted a decimal constant of Hex-Rays to the wrong hex (the awareness key, the idle class).

**Not done, and why**
- The railing ender (item 2).
- The tracker against a take (no pad in dev/hitfx-1), and its place in MSM2's update order (the host runs it after the impact batch).
- The attitude's other inputs stay absent, named in ported.cpp: the combat action's timer, the stealth and rage components, the halo count that shortens
  the 5 s to 1.5 out of combat ([cache+0x2c8] +0x184, not identified), the weapon states' flags (0x115c770 / 0x115c720), the attitude's messages.
  The web strike counts as HeroStateWebLineFire for its whole length (a stand-in for its fire phase).
- AlertedIdle's flag on [cache+0xd0] (+0x744 |= 0x4000) has no component on the host, like the charged Idle's.
- **The shared graph data changed under the round**: at 02:03 data/anim/graph/*.tsag became TSAG0006 and this branch (like main) reads TSAG0005, so every
  test that loads the graph aborts on it since. ground_host (with the fight scenario), hit_effects_replay and the twelve tests around them passed before
  that, on TSAG0005; they are not rerun on the new data. just_frame_host, hit_effects_host, impact_sound_host and the oracles do not load it and pass now.
- Nothing of this round ran in a game.

## Lead review of round four, merged (2026-10-13 03:35)

On main e9c10eb64 already, whole tree built; 21 tests pass (ground_host with the fight scenario, just_frame_host,
just_frame_oracle, state_alerted_idle_oracle, the idle oracles and replays, the hit effects' tests, the host tests
round them). Mutants of mine: the just-frame window without its half and its age test made >=: 74,269 mismatches of
2,300,074 checks; the press compared against the move's start alone: 65,705; the alerted idle's mode range cut to
1 .. 2: 59,662 of 6,000,000.
Live (GTA booted 02:10, this build), no fatal: ai-kill-20261013-021438 (one X on a ped, ten seconds recorded after
it; combat_check has --tail now): idle_v97db1e9e before the fight, combo_ground_1_v32faf816 129 frames,
idle_v71a6c6bb 301 frames (5.0 s: the alerted idle), aggrostand_to_stand 121 frames, idle_v97db1e9e. On the frames:
the ready stance through second 6, upright from second 8. PENDING defect 12 is fixed on the host; it needs the
user's eye on a clip.
Not looked at live: the perfect-hit sweetener (it needs a press within a few frames of the impact: the next round
gives the harness a way to time one).

## Round five (2026-10-13): the take dev/hitfx-2, a timed press for the harness, the strikes

**Asked**: (1) from dev/hitfx-2: replay the just-frame tracker and Hero::Attitude, settle the tracker's place in the update order, the railing ender's
lookup and the AnimController's transforms; (2) combat_check presses X again N frames after the hero's impact; (3) the swing kick's and the air melee's
impacts strike vehicles and props.

**The take does not have what item 1 needs.** dev/hitfx-2 was started before the seven hooks of round four were in the spec file: its union.spec has 68
hooks, with `hfx_ctl` and without jf_start / jf_update / jf_tick / jf_failed, att_phase_b, hfx_find and hfx_find_track (session.json: recorded 02:18:14;
the spec's commit is 02:16:14). So there is no replay of the tracker or of the attitude, no answer on the update order and no lookup result for the
railing ender. It needs one more take with the spec as committed (24 hooks).

**Done**
1. **The AnimController's transforms: settled, and the sample's replay bar is met.** `hfx_ctl` (1597 calls) has the block. The first transform
   (+0x5b4 quaternion, +0x5c4 position) is the hero graph's root from the clip's start (pose::ControllerRoots::fromStart): near the identity on most
   samples, turned on 93, with the root's displacement on all. The second (+0x5d4 / +0x5e4) is the identity on all 1597. hit_effects_replay now replays
   0x9d43b0 on dev/hitfx-2: 3589 calls, 0 differ. The host's track takes `anim_.rootFromStart()` (hit_effects.h, one call in ported.cpp); the guessed
   `kControllerIdentity` and the dev/hitfx-1 sample section (5529 exact of 6006) are deleted. The controller's hold flag (+0x48 bit 12, set on 115
   samples) is still not read.
2. What else the take shows: 54 starts, **Combo_Ender_Railing_v1 once, again with +0xdc 0** (4 of 4 over two takes); 39 impacts, 13 perfect-hit
   sweeteners 2 to 6 frames after their impact (one in the x@0.45 step: impact 7716, sweetener 7718). In both 15 s waits living enemies keep hitting the
   hero (HitReact, AirHitReact, AlertedIdle at 7107, 7445, 7616, 8418, 8802, 9252): the alert stance never ends in it, so it has no 5 s to measure.
3. **combat_check --timed N**: after each X press it reads the status word `enemy_hero=attack/time/impact/..` (the `swing` ctl: the hero's synced
   attack, its clip time and its SyncedAnimImpactEvent's time), sleeps to impact + N / 60 s and presses X again (`pad buttons=X`, `pad off`). At the end
   it prints the presses made and the count of 8d071f4b (Play_FOL_Hero_Combat_PerfectHit_Swtnr) in the csv's `audio_posts`. The window is 0.1 s either
   side of the impact (JustFrameWindowTime 0.2 x 0.5). **--object MODEL / --object-dist**: a prop through the natives (REQUEST_MODEL, CREATE_OBJECT),
   its travel printed. Neither has run: no game here.
4. **The strikes (ours)**: `Output::strike` was set by HostMeleeSynced::struck alone. Now the frame's clip events also set it when the swing kick's or the
   air melee's clip crosses its SyncedAnimImpactEvent (ported.cpp: three small hunks marked OURS: `strikeEvent_` in deliverEvents, the Output, the
   member). crossgame.cpp is untouched: its strike already throws the vehicles whose box is within 1.5 m of the point 1 m ahead and the unattached objects
   within 2 m. MSM2's move, impact frame and camera are not touched. kick_host: the three kicks strike once (frame 31, the kick from frame 9 at 30 Hz), the
   kick that leaves for the wall dodge before its impact does not, and the new air_tap scenario (X tapped in a fall, no target) strikes once in melee_air
   (frame 12, entered at 2).

**Edits outside my own files**: ported.cpp (the track's argument; the strike: three hunks), tests/host/kick_host.cpp (the strike's count and air_tap),
gta/harness/combat_check.py (two options), PENDING.md (the strikes' row).

**Not done, and why**
- The tracker's and the attitude's replays, the update order, the railing ender's lookup: not in the take (above). Item 2 of round four stays open as
  "needs hfx_find in a take"; the motorpool fight gives a railing ender about once a minute (1 in this take's fight:60, 3 in dev/hitfx-1's 95 s).
- The halo count's 1.5 s: no att_phase_b, and no calm end in the take.
- `--timed` reads the synced attack's word, which needs a guest: with the one-hit rule and the unsynced death at a kill the word may stay 0; `--survive`
  keeps the ped alive and synced. If it prints "timed presses: 0", that is why.
- A swing kick has no start without a target on the host as far as kick_host shows (it comes out of the air melee with X held under a swing point), so
  "no ped target" is tested for the kick only as the whiff of the test world; live it needs a spot with a swing point overhead.
- Nothing of this round ran in a game.

## Lead review of round five, merged with claude-yankport fourteen (2026-10-13 04:40)

Picked onto main ad54fe001 with claude-yankport round fourteen; whole tree built; 23 tests pass (kick_host with the
strike checks, hit_effects_replay, ground_host, just_frame_host and the host tests round them).
The worker found dev/hitfx-2 recorded without round four's seven hooks (I read its spec from the worktree before its
commit was in the tree). Recorded again from main's spec at 04:15: 24 hooks, 59 fps, 11035 record frames, plan
fight:60, x@0.45*4, wait:3, x@0.55*4, wait:3, fight:90, wait:16; fight:60 ends at frame 6751 (video 63.79 s),
x@0.45*4 at 6928 (66.75), x@0.55*4 at 7365 (74.05), fight:90 ends at 12883 (171.76); union.spec has jf_update,
att_phase_b, hfx_find, hfx_find_track. hit_effects_replay passes on it.
Live (GTA of 02:10, the stacked build), no fatal:
- s5-timed (--timed 2 --survive): "timed presses: 1 of 1; perfect-hit sweetener posts (8d071f4b): 1".
- s5-prop (X at prop_bin_01a 1.2 m ahead, no ped): the bin moved 21.2 m.
- s5-aircar (A, then X in the air, a blista 3 m ahead): jump 31, melee_air 44; the car moved 48.7 m, engine health 0.
The swing kick's strike was not run live (it needs a swing point overhead).

## Round six (2026-10-13): the take's three replays, the railing ender found, the combat camera's recon

**Asked**: (1) from the re-recorded dev/hitfx-2: the just-frame tracker's replay and its place in the update order, Hero::Attitude's replay, the railing
ender's lookups; (2) MSM2's combat camera, planned as ports with oracles.

**Done**
1. **just_frame_replay** (new ctest): 0xfac120 113 of 113 starts, 0xfac310 **11034 of 11034 updates**, bit for bit (283 presses pushed, 74 windows opened,
   36 judged timed and 30 missed); 0xfac790: the 36 timed ticks are the same frame's judgements and the sweetener's post follows each by one frame (36 of
   36, no post without its tick). Searched because the take does not dump them: which buttons were pressed (8 ways), each button's last consume, whether
   the move is active; the real frame time is the recording's frame time on every update.
   **The order** (the records' order in the file; `Call::seq` counts per hook and is no order): the update runs after the frame's state enters, the move
   start and the attitude, and **before the impact manager's batch** (78 of 83 impacts' 0xaf6f70 come after it, 5 before); the tick runs after everything.
   So MSM2 opens the window the frame after the impact fires. The host had the update after the batch: moved before it (wam.cpp), the tick stays last;
   just_frame_host's "held from before the impact" case is timed on impact + 1 now.
2. **attitude_replay** (new ctest): each frame's words from the frame before's through the port's phase A and B: **11025 of 11033 exact, 8 frames a message
   changed (+0x7c set), 0 differ**. Searched: six inputs the take does not dump (the melee state, the rage and stealth components, the TM's flag 0x100, its
   vf258, the halo count); the others are read from the frame's own flags. 0xc10e6e8 and phase B's dt are the frame's, phase A's dt the frame before's on
   10929 frames (the host gives both the same dt: not changed).
   **The take has no 5 s and no 1.5 s**: the mode is 1 and the tracker in combat on every frame, the last wait included (+0x70 is 5.0 on the last frame).
   The melee state resets +0x68 on 3679 frames; it never passes 3.01 s.
3. **The railing ender: found.** Its clip has a MeleeCameraTrackJointEvent at 0 s (no payload), and 0x9d36c0 takes a track event before the impact event:
   docs/re/hit-effects.md 10.1. No railing ender is in this take, so the take does not show it; what it shows is the rule on Air_To_Ground_Attack (a track
   event found on 7 of 98 starts, the impact event on 91, all 91 equal the clip's first baked impact event: hit_effects_replay). The host's start read the
   track event already; the graph data did not carry it. `anim/graph_data.py`: 0x9EA2EC8C moved from ASKED_NOT_CARRIED into EVENT_TYPES (one entry).
   **The data needs a bake** (not mine to run); until then the host is unchanged and hit_effects_replay prints "7 of a clip whose track event the graph
   data does not carry". HostWam::hitFxStart gives a payload-less track event its defaults (ImpactLevel kImpact_Light).
4. hit_effects_replay on the new take: the sample 7000 calls, 0 differ.
5. **The combat camera: recon only** (docs/re/combat-camera.md). Nothing ported, nothing hosted. The take: the camera stands a median 7.36 m from the
   hero with an 80 degree lens. `nav_cam2` cannot tell the follow mover from the combat one (CombatCameraMover's vf14 jumps to FollowCameraMover's).
   The classes, the solve (vf23 0x990870, 349 lines, with 0x993100 and 0x996a50), the context blender (its blended context at +0x228), the configs and
   a port order are in the doc; five hooks for the next take are in the spec (ccm_solve, ccm_frame, ccm_ctx, ccm_enter, ccm_reset).

**Wrong before, corrected here**
- Round three: "Air_To_Ground_Attack plays scaled" (it has a track event at 0.433 s) and "the hero camera has no CombatCameraMover" (the phase-out factor
  1 does not show that).
- Round four's item 2 excluded the right things and missed the cause because the baked data had no track events and I did not look at the raw clip.

**Edits outside my own files**: anim/graph_data.py (one entry moved, with its comment), wam.cpp / wam.h (the tracker's update moved; the track event's
default level), tests/host/CMakeLists.txt.

**Not done, and why**
- The 5 s and the halo count's 1.5 s against MSM2: not in the take (combat never ends in it).
- The combat camera's ports: this round found what there is to port; the first oracle needs the next take's dumps to aim at.
- The graph data's bake, and so the host's railing ender and air-to-ground lens timing live.
- Nothing of this round ran in a game.

## Lead review of round six, merged (2026-10-13 06:05)

Rebased on main 29c167207, whole tree built. The graph data regenerated for the track event (peter 19163 events, 93
types carried; miles 24450; hunter unchanged) and installed at 06:00; builds from before read the new files (checked
with claude-yankport's). 20 tests pass: hit_effects_replay, just_frame_replay, attitude_replay (all on dev/hitfx-2),
the oracles, ground_host, kick_host and the host tests round them. No port changed.
Live (GTA booted 04:58, this build), no fatal: h6-timed: "timed presses: 1 of 1; perfect-hit sweetener posts
(8d071f4b): 1" with the tracker's update before the impact batch; h6-combo (four X, one_hit 0): 236 frames of
melee_synced; h6-kill: the alerted idle 301 frames, then aggrostand_to_stand.
The combat camera is recon only this round (docs/re/combat-camera.md): which mover frames MSM2's fights is not
shown by any take yet; the next take carries ccm_solve / ccm_frame / ccm_ctx.

## Round seven (2026-10-13): the camera take read; hand-over

**Asked**: from dev/hitfx-3 say which mover frames the fights and what activates it; confirm the track-event line; the attitude's end of combat; then port
the combat camera. The coordinator's note: stop at a committed point and hand over if the context is near its end. It is: this round reads the take and
hands over; **no part of the combat camera is ported**.

**Done**
- **Which mover**: `ccm_solve` fires from record frame 3410 to the end (20297 calls, two a frame, one object with vtable 0x5380020), `ccm_enter` once;
  before that only the follow mover's update. MSM2's fight camera is the CombatCameraMover on the camera manager's second camera actor. Its +0x568 is 5.0
  at first, then 7.0. docs/re/combat-camera.md 1b.
- **What activates it**: located, not known. The manager's update calls 0x1065590, which asks the camera system for the follow camera (0x105f0e0) or the
  combat camera (0x105eb60). Its conditions and the six predicates still to read are in the doc's 1c, with a hook for the next take (cm_select).
- **hit_effects_replay** on dev/hitfx-2 with the new graph data: "7 found a track joint event (7 equal the baked event, 0 of a clip whose track event the
  graph data does not carry), 91 found an impact event (91 equal the clip's first)". Confirmed.
- **attitude_replay** runs both takes now: dev/hitfx-3 10640 of 10658 frames exact, 18 a message's, 0 differ. The tracker is in combat on every frame of
  dev/hitfx-3 too, the last 22 s included: **no take has a fight's end**, so the 5 s, the halo count's 1.5 s and the last-enemy-kill context are still
  unseen in MSM2.

**Not done**: every port of item 2, and so items 2 and 3 whole. The hand-over is docs/re/combat-camera.md 2b (what is read, what is not, the first four
steps).

## Lead review of round seven, merged (2026-10-13 06:50)

One commit (the take's reading, attitude_replay on both takes, the hand-over; no port or host code): rebuilt on main
fcc7d05f7, the three replays and the two host tests pass. Merged as is. The finding that matters: MSM2 frames its
fights with the CombatCameraMover (ccm_solve fires from record frame 3410 of dev/hitfx-3 to the end, two calls a
frame, vtable 0x5380020, on the second camera actor), so the host's follow camera in a fight is not MSM2's. Nothing
of that mover is ported. The worker's context is spent: a fresh worker takes the branch with docs/re/combat-camera.md
1b, 1c, 2b; the lead records a take in which the fight ends, with cm_select.

## Round eight (2026-10-13): the combat mover's distance step, framing push and solve ported; the takes' ground work

**Asked**: take over the combat camera: ground work from the takes, then port function by function with exe oracles, replay each against the takes,
host only when the whole per-frame update replays. A new worker (the round seven context was spent).

**Done** (docs/re/combat-camera.md 1d, 1e, 2c, 4b, 5)
1. **Ground work.** The mover is 0x1130 bytes, so the takes' 0x800 dumps miss everything the solve reads above +0xfb0. Two solves a frame are FrameA's
   (dt 0.001, returns at once) and FrameB's. The blended context is a CombatCameraContext at the blender's +0x98, a second one is at +0x3b8 (the ccm_ctx dump is the first from its FOV on plus the second's start).
   The blender's update is 0x9d2360 (batch 0x9c4340). The switch at dev/hitfx-3's frame 3410 is no state's.
2. **0x996a50 + 0x996fc0** (the boom distance): port, oracle 0 mismatches, five mutants caught, **replayed in every solve of five takes** (49035
   solves, 0 differ; the whole 0x800 dump after each). The install's zoom speeds through LoadCombatCameraConfig, with the class defaults.
3. **0x993100 + 0x994f50 / 0x9945e0 / 0x9941f0** (the framing push): port, oracle 0 mismatches, eight mutants caught. No replay: the takes have
   neither its vectors nor the matrix +0x1018.
4. **0x990870, the solve whole**: port, oracle 0 mismatches (350237 cases, 254053 ran), nine mutants caught. Replayed only through its distance step.
   Then two small ones: **0x996910** (the zoom entry pick; two mutants caught; its words checked before every solve of the takes, the unnamed case
   only) and **vf20 0x990f30** (the stick's scale; four mutants caught; no replay).
5. **The takes' ends.** dev/hitfx-4, 5, 7: the combat camera to the last frame, no fight's end (7: Peter on a roof over the yard, the HUD still in
   combat). **dev/hitfx-6 has it**: the follow camera for good from frame 6023 (reasons 0x81), the tracker out of combat at 6700, the attitude's mode
   1 -> 0 at 7000: MSM2's 5 s, seen for the first time. attitude_replay runs it: 5887 of 5889 exact, 0 differ, after its search gave phase A a frame
   time of its own (the frame before's: phase A's countdown reads 0xc10e6e8 before the frame's update). **The port is unchanged**; the host's
   attitude gives both phases one frame time (a one-frame-time difference in when the 5 s end: not changed, the lead's call).

**Not done, and why**: the enter, the reset, vf13 and its three large callees, the blender's update, the selection and its predicates, the
configs beyond the zoom speeds and FrustumSize. The solve is one of several functions of the frame; vf13's callees (the zoom rules, the target and
pivot tracking, the auto rotation) and the blender are most of the code and were not opened. **Nothing is hosted and nothing in the plugin's
behaviour changes**: gta/plugin/src/msm2host/combat_camera.h is a config loader only the replay uses.

**Edits outside my own files**: tests/host/attitude_replay.cpp (a third take, phase A's frame time searched), tests/host/CMakeLists.txt and
tests/camera/CMakeLists.txt (two tests), port/camera/CMakeLists.txt (one source). The oracle includes tests/melee/common.h for the random source.

**Nothing of this round ran in a game.**

## Lead review of round eight, merged (2026-10-13 09:20)

Rebased on main 499ca88b9, whole tree built; combat_camera_oracle (1,000,000 cases, 3,511,473 checks, 0 mismatches),
combat_camera_replay on five takes, attitude_replay (with dev/hitfx-6's fight's end), hit_effects_replay,
just_frame_replay, hit_effects_host and ground_host pass. Mutants of mine in the port's code: the distance step's
gains swapped: the oracle and the replay both fail; the stick scale's two gains swapped: the oracle fails (the replay
has no input for vf20); the framing push's first plane test made strict (> 0): survives, and is equivalent (at a
distance of exactly 0 both sides leave the push at 0).
Nothing is hosted and nothing changes in the plugin: the follow camera still frames the host's fights.
What the takes settled: MSM2's fights are framed by the combat mover from the moment the manager wants the combat
camera; dev/hitfx-6 (fight, leave, wait) has the switch back and, for the first time, the attitude's 5 s in MSM2 (the
tracker leaves combat at frame 6700, the mode drops at 7000). The mover is 0x1130 bytes, so every take so far dumps
less than the solve reads.

## Round nine (2026-10-13): the next take's specs, the host's attitude frame time; hand-over

**Asked**: the spec for the next take first; then the blender's update, vf13's callees, the enter, the reset, the selection; the host's attitude to give
phase A the frame before's frame time with a host-side check; host the camera only when the whole update replays.

**Done**
1. **re/specs/enemyreact/combat_camera.spec** (ccm_solve / ccm_enter / ccm_reset / ccm_vf13 with the mover's whole 0x1130 bytes, ccm_frame's two
   vectors, ccm_planes, ccm_collide and ccm_dir behind `callers 990870-990ee3`, ccm_ctx, cm_select) and **combat_camera_blend.spec** (ccm_blend,
   73 KB a frame, on its own). The ccm_* hooks left hit_effects.spec (the same labels at another size do not merge). msm2.merge_specs takes the union
   with hit_effects, finisher_feel, hit_pause, health and data/scratch/claude/fight_min.spec: 83 hooks, 84 with the blender. **Not loaded in a game.**
2. **The host's Hero::Attitude**: HostAttitude gives phase A the frame time of the frame before (msm2::hero::AttitudeFrameTime, in the port's header so
   the replay runs the same rule). attitude_replay's new check on dev/hitfx-6: from the frame the tracker leaves combat (6700), both phases in a
   closed loop with the host's frame times: the mode and +0x70 equal MSM2's on **360 of 360 frames**, mode 0 after 300 frames as in MSM2. With the old
   rule (phase A reading the frame's own time) 62 of 360. ground_host and run_host pass unchanged. Phase A's scaled dt is still the frame's own in
   the host (MSM2's is the frame before's on most frames; it moves +0x84 and the mode's own time, not the 5 s): not changed.

**Not done**: every port of item 2 (the blender's update 0x9d2360, 0x997ea0, 0x9975b0, 0x996b40, the enter, the reset, the selection and its
predicates), Solve's whole replay (the take is the lead's to record), the host. The worker's context ended here; docs/re/combat-camera.md 2c has the
state and how the new take's dumps feed `Solve`.

**Edits outside my own files**: gta/plugin/src/msm2host/attitude.h (three lines), port/include/msm2/hero_attitude.h (AttitudeFrameTime),
re/specs/enemyreact/hit_effects.spec (the ccm_* block moved out). **Nothing of this round ran in a game**; the attitude change is live-untested.

## Lead review of round nine, merged (2026-10-13 10:00)

Two commits (the camera specs; Hero::Attitude's phase A on the frame before's frame time): rebuilt on main,
attitude_replay (with the closed-loop check on dev/hitfx-6: 360 of 360 frames), ground_host, the combat camera's
oracle and replay and the hit effects' tests pass. Read the host change: phaseA takes its input by value, so phaseB
still gets the frame's own time. Not seen live (the 5 s ends one frame time later than before).
Takes recorded with the new spec (from this branch's files, 60 fps with the hooks): dev/camera-1 (fight:40, walk:25,
wait:25: fight:40 ends at record frame 5601 / video 42.89 s, walk:25 at 7137 / 68.57 s with a target still 1.6 m
away: walking does not shake the hunters off), dev/camera-2 (with combat_camera_blend.spec: fight:25, walk:15,
wait:20) and dev/camera-3 (fight:30, leave:25, wait:25), the last two as this is written.
The worker's context is spent; a fresh worker takes the branch with docs/re/combat-camera.md 2c.

## Round ten (2026-10-13): the solve replays whole; the context blender's channels and ceiling mix ported

**Asked**: take over the combat camera: the solve's whole replay on the new takes, then the blender's update, vf13, the enter and reset, the selection; host only
when vf13 + the solve + the blender replay a take whole. A new worker.

**Done** (docs/re/combat-camera.md 1f, 2c, 4c, 6)
1. **The takes dev/camera-1 .. 3 read** (fight.log, the videos' ends as contact sheets, cm_select and the ccm_* hooks). None has a fight's end: the combat camera
   is wanted from the first activation to the last frame of each (camera-1: on from frame 4717; camera-2: from 4265, off and on four times during the walk onto a
   wall; camera-3: from 3988, off and on four times during the leave, the hunters follow into a garage). The first 18 .. 28 s of each are the perch, the approach
   and a stealth takedown under the follow camera.
2. **combat_camera_replay runs `Solve` whole** on the 0x1130 takes: 4060 + 1357 + 3222 solves, 0 differ (the mover's 0x1130 bytes, the collision's five arguments,
   the node's position after FrameB), and beside it 0x994f50's frustum, 0x9945e0's planes and 0x993100's pivot (8639 of 8639 each). The port needed no change. Two
   things the takes taught: the viewport's aspect moves an ulp either side of 16 / 9 from frame to frame (searched), and the install's FrustumSize is 0.8 / 0.8 / 0.8 /
   0.92 (LoadCombatCameraConfig reads it now; it had the class default 0.9). Three mutants in the port's code fail the replay.
3. **The context blender** (new: port/camera/combat_context_blender.cpp, msm2/combat_context_blender.h, tests/camera/combat_context_blender_oracle.cpp,
   tests/host/combat_context_blender_replay.cpp). The update 0x9d2360 and its five steps read; ported with oracle: the **channel blend** (the six parts' copies of one
   code: 0x9ce830 = 0x9d0150 = 0x9cfb00 byte for byte but the copy's address; 0x9cee80 and 0x9d07a0 with their own lerp, copy and two operand orders), the fade's
   spring 0x9d2410, the **ceiling mix** 0x9d18c0, and the **blend 0x9d1180 whole** round the channels (CollisionSource's channel, BoomMod's mix 0x9c8da0 and the
   ZoomToFit name's string are calls on msm2::combatcam::BlenderWorld). Oracle 1,000,000 cases, 3,700,280 checks, 0 mismatches; 24 mutants in the port's code, 23
   caught, one equivalent. LoadCombatCameraContextBlenderConfig builds the config's image from the install over the classes' vf10 defaults (the words the ported
   functions read). Replay on dev/camera-2: the five channels after every update that puts no context on; the ceiling weight (1357 of 1357) and its mix (1347 of
   1347); and 0x9d1180 with 0x9d18c0 together: **the blender's bytes from +0x90 on after 3492 of 3492 updates** (16 left out: a context is put on before the blend).
   The take exercises little of the fades (2c's table says what).

**Not done, and why**: the two holes of 0x9d1180 (CollisionSource's channel needs a joint of the hero and a string assign; BoomMod's mix 0x9c8da0 is 388 lines,
unread), 0x9c6c40 (it changed nothing from +0x90 on in the 3492 updates), the put 0x9cc9f0 and the two state steps, the rest of the blender's config (enums,
CollisionSource, BoomMod, the named contexts), everything of vf13, the enter, the reset, the selection. **Nothing is hosted and nothing in the plugin's behaviour changes**: the blender's port is linked into msm2port and called by tests only.

**Edits outside my own files**: tests/host/CMakeLists.txt and tests/camera/CMakeLists.txt (a test each, combat_camera_replay's three new sessions),
port/camera/CMakeLists.txt (one source). Scratch (data/scratch/claude-hitfx: contact sheets, the takes' scan scripts, disassembly listings) is deleted. **Nothing of this round ran in a game.**

## Lead review of round ten, merged (2026-10-13 12:40)

Rebased on main 209825dce, whole tree built; combat_camera_oracle (3,511,473 checks), combat_context_blender_oracle
(1,000,000 cases, 3,700,280 checks, 0 mismatches), combat_camera_replay (Solve whole on dev/camera-1 / 2 / 3: 4060 /
1357 / 3222 solves by the worker's count), combat_context_blender_replay, attitude_replay and hit_effects_replay
pass. Mutants of mine in the blender's port: the spring gain's floor at -12: the oracle fails; the fade's "held" test
made strict: the oracle fails; the replay notices neither, as the worker says of the take (the base layer at rest and
one spring layer on FOV).
Nothing hosted; the plugin's behaviour is unchanged. None of dev/camera-1 .. 3 has a fight's end (the worker's
reading of each), so the switch back with the mover whole is still unrecorded.

## Round eleven (2026-10-13): the next take's hooks; BoomMod's mix ported

**Asked**: first the hooks of 4c as loadable spec lines and the plans; then down the hand-over: the two holes of 0x9d1180, the config, the put and the state steps,
vf13's callees, the enter and reset, the selection; host only when the whole update replays.

**Done**
1. **The specs** (commits aff88c088, 7de12b3de): vf13's three callees in combat_camera.spec; the config's image, the clocks with the frame number, the put, the
   lookup, BoomMod's mix and the hero's flags in combat_camera_blend.spec; both merge with the usual set (86 / 91 hooks). The plans and the fight's-end question
   answered from the takes' hero positions (docs/re/combat-camera.md 4c): a step to the start perch rather than a longer leave.
2. **BoomMod's mix 0x9c8da0** read from the disassembly and ported (BoomMix; the scene its side's choice reads and the pitch framing's two calls are BlenderWorld's).
   Oracle: 100320 cases on its own and inside 0x9d1180, 0 mismatches of 1,000,000 cases (3,599,000 checks); nine mutants, eight caught, one not reachable (an
   eased offset of exactly 0.05). The replay runs it inside the update on dev/camera-2 (3492 of 3492, the BoomMod parts now checked); the take has only a spring's
   gain and no dynamic framing, so three of the mutants survive the replay.

3. **CollisionSource's channel 0x9cf4c0** (BasePivot's copy of the channel code, identical but for the offsets), with its lerp 0x9c7210 (the hero's joint: the
   global byte that gates it is 1 in the image and has no writer) and copy 0x1ed8e70: 0x9d1180 has no hole left. Oracle 1,000,000 cases, 5,000,571 checks, 0
   mismatches; six mutants caught. The replay runs the update from 0x9d1180 on through the port alone on dev/camera-2 (3492 of 3492), the strings' words and
   the joint's height excepted.
4. **dev/camera-5 read** (the lead's take of the go-to plan): the camera manager's wanted byte drops at frame 5001 and stays 0, the mover's last solve is at 4946:
   the first take of the series with the combat camera switched off for good; the combat tracker stays in combat (the snipers).

5. **dev/camera-4 and dev/camera-6** (the blender plan, the lead's takes with this round's hooks) join the replays: the solve whole on 7833 more solves with
   camera-5's, the blender's update from its blend on after 6141 + 5955 more updates, 0 differ. The puts of both takes are listed in combat-camera.md 1g.

**Not done, and why**: the put 0x9cc9f0 with the two state steps (349 lines; the takes for it exist now), the rest of the config image, vf13's callees, the enter,
the reset, the selection: the worker's context is spent here, at a committed, oracle-clean point. Scratch is deleted.
**Nothing is hosted and nothing in the plugin's behaviour changes. Nothing of this round ran in a game.**

## Lead review of round eleven (claude, 2026-10-13)

Stacked in data/worktrees/claude-phase1 on main 7bf3b82b0 with two other rounds; one build. Ports and replays only, nothing hosted.
- [run] combat_camera_oracle, combat_context_blender_oracle, combat_camera_replay, combat_context_blender_replay: 4 of 4 pass.
- Lead mutant: `CollisionSourceLerp`'s start `0 < before` for `0 <= before`: combat_context_blender_oracle fails; the replay passes with
  it (the takes never have a HeightOfJoint of exactly 0), as the worker's own table says of this channel's other edges.
- The takes dev/camera-4, -5, -6 are the lead's (fight.py with the worker's spec files); camera-5 is the one with the combat camera's
  switch-off (wanted byte 1 -> 0 at frame 5001), camera-6 the one with the 0x58 clock dump.
- Round twelve goes to a fresh worker from combat-camera.md 2c: the put 0x9cc9f0 first.

## Round twelve (2026-10-13): the context blender's update whole; its config from the install

**Asked**: the put 0x9cc9f0 with the two state steps, the lookup and 0x9c6c40, so that the blender's update replays whole; the rest of the config image from the
install; vf13's callees, the enter, the reset, the selection; host only when the mover's whole update and the selection replay. A new worker.

**Done** (docs/re/combat-camera.md 2c's table has every number; section 6 what the functions do)
1. **The update 0x9d2360 is ported whole** [run]: ContextPut (0x9cc9f0 with the fade 0x9c4840 / 0x9ce780 and the eight parts' puts, one code), PutsStart (0x9c6c40
   with the six parts' starts, one code, and 0x9c7090), FindContext (0x9c93b0), BaseContextStep (0x9d1e80), ExternalStateStep (0x9d1b30), BlenderUpdate. All read
   from the disassembly (Hex-Rays drops the put's fade, its early return and half the callees' arguments). Oracle: **2,000,000 cases, 8,566,306 checks, 0
   mismatches** (the test's default is 2,000,000 now; 28 s). 34 mutants in the port's code, each on 1,000,000 cases: 33 caught, one not reachable (a product's
   operand order, which shows only with two NaNs of different payloads).
2. **The replay runs the update whole on every update** [run]: dev/camera-2 3508 of 3508, dev/camera-4 6194 of 6194, dev/camera-6 6008 of 6008 (the blender's
   0x8ed8 bytes after), where round eleven left 16 / 53 / 53 out. Beside it the put on its own on every ccm_put call (59 of 59, 61 of 61) and the lookup on every
   ccm_find call (14 of 14, 18 of 18). Of 16 of the port's mutants run against the replay 9 fail it; put-hero-swap, part-priority-le, start-velocity-lost,
   start-snap-every-layer, base-air-and, base-half-edge and update-scale-edge survive it (the takes have no contest of priorities, no layer put on again under
   another, no enter with a layer above 0, no base context decided by the air count or at the 0.5 s edge, no time scale of 0): the oracle alone sees those.
3. **Two errors of earlier rounds found by the whole replay** [run]: (a) CollisionSource's lerp marks the joint name's bit; the mark is inside 0x1edcbb0, which
   the oracle stubbed, so oracle and port agreed on a wrong image. The oracle runs the real function now (its string assign is the stub), and without the mark
   the port fails it (24926 mismatches of 200,000 cases) and the replay (the first lerp of a layer: 3 checks). (b) Three of the six base contexts carried the
   wrong names since round ten (0xb085c380 is AirWithGroundBias, 0x7310f4c8 GroundWithAirBias, 0x96359132 Air), and the loader filled the config's contexts in
   the names' order of the old table instead of the class's. Nothing read the five base contexts until this round, so no earlier result changes.
4. **The config whole from the install** [run]: LoadCombatCameraContextBlenderConfig builds every field of a context over the classes' SetDefaults (read: the
   context's, the eight parts', the offset vector's) and the 97 named contexts. Against the takes: the six base contexts and the ceiling context by field (7 of
   7), CeilingContextBlending, the count; the 17 / 19 config contexts the takes' puts carry and the 4 / 2 named contexts their lookups return, by field. The
   replay uses the install's config alone. Wall-clock: the config loads with the test in under a second.

5. **vf13's last step 0x996b40 with the height limit 0x993460** [run]: CollisionSourceStep / LimitHeight (the collision source from the hero's matrix, the
   offset component, the blended CollisionSource with its way to HeightOfJoint as the boom comes within 2.5 m, the ceiling's limit from the config's
   PivotHeightLimiting). Oracle: 200,000 cases after the mover's 1,000,000, 3,911,473 checks, 0 mismatches; ten mutants, all caught. Replay: only that the call
   writes +0xfd4 .. +0xfdf alone (4627 / 1062 / 2142 calls of dev/camera-4 / 5 / 6); **its values are not replayed** (the hero's matrix, components and
   position are in no dump). combat_camera.spec has a hook and two dumps more for that (not loaded in a game; the files merge).

**Not done, and why**: vf13's 0x9975b0 (388 instructions, fourteen calls out) and 0x997ea0 (the zoom rules), 0x992d10, the enter, the reset, the selection
0x1065590 with its predicates, the blender's requests from outside (the put's nine other callers), the host. The worker's context is spent at this point; every
function above is committed with its oracle. **The combat camera is still not hosted**: the mover's update does not replay whole (vf13's two large callees are
unported), so by the lead's rule nothing went into gta/plugin/src/msm2host's frame.

**What the takes do not show** (the oracle's alone): the external state (no take uses it), a context of BlendType kTime or with a Duration put on by the update, a
priority contest, the hero's handle, layers 1 .. 3. dev/camera-2 has neither the clocks nor the hero's flags: its hero state is searched among four, its game
clock rebuilt from the base context's stamps and the frames' dt (on the takes that have the clock the rebuilt one equals it on 5395 of 6194 and 4370 of 6008
updates: not exact, used only where no dump exists).

**Edits outside my own files**: none (the loader's header gta/plugin/src/msm2host/combat_camera.h is this branch's; no plugin code calls the blender).
Scratch (data/scratch/claude-hitfx: disassembly listings, the mutant runner and its outputs, a config tree printer, three dumps of dev/camera-6) is deleted.
**Nothing is hosted and nothing in the plugin's behaviour changes. Nothing of this round ran in a game.**

## Lead review of round twelve (claude, 2026-10-13)

Cherry-picked on main c649be879 in data/worktrees/claude-phase1 with claude-audio-combat round two; whole tree built. Ports, a config
loader and replays only: nothing hosted.
- [run] combat_camera_oracle, combat_context_blender_oracle (2,000,000 cases), combat_camera_replay, combat_context_blender_replay: 4
  of 4 pass.
- Lead mutant: `PartPut`'s priority test against the asked put `<=` for `<`: combat_context_blender_oracle fails. Restored, passes.
- The two corrections of earlier rounds (the joint name's mask mark; the three base contexts' names and order) were found by the whole
  replay, which is what a replay is for; round ten's and eleven's reviews did not catch them because oracle and port shared the stub.
- Next (fresh worker, combat-camera.md 2c): vf13's 0x9975b0 / 0x997ea0 / 0x992d10, the mover's enter and reset, the selection against
  dev/camera-5, the put's nine other callers, then the host.

## Round thirteen (2026-10-13): vf13's two other steps and the frame points ported; the mover's frame is larger than the hand-over said

**Asked**: vf13's remaining callees 0x9975b0, 0x997ea0 ("the zoom rules"), 0x992d10, then the enter and reset; the selection against dev/camera-5; the put's nine
other callers; the host as soon as vf13 and the selection replay. A new worker.

**Done** (docs/re/combat-camera.md 2c has the table and the corrected picture of the mover's frame)
1. **0x9975b0 ported** [run] (TrackTargets): the main target's pick from three components and the kept one, the framing targets (+0x580, 36 bytes, up to 32) from
   the source list (+0xa04) with the distance filters and the pitch to each in the mover's basis. Read from the disassembly. Oracle: 200,000 cases in the default
   run, 1,000,000 in a 5,000,000-case run, 0 mismatches. Fifteen mutants in the port's code, all caught (119 .. 108,514 mismatches of 1,000,000 cases, 200,000 of
   them this function's). **Replay** [run]: the mover's 0x1130 bytes after every ccm_track call of dev/camera-4 / 5 / 6: 4620 of 4621, 1056 of 1058, 2140 of 2140;
   the other three calls agree but for the targets' pitches (the hero moved between the dumps). What the replay reads and what it takes from the image after or
   searches is in its header at the loop: the pick's inputs and the dropped sources' places are **not** seen (five of the fifteen mutants fail the replay).
   Found by it: the place the targets are measured from is the hero's node position after the hero's update (nav_hero's of the frame after on 5229 of 7816 calls).
2. **0x997ea0 ported, and it is not the zoom rules** [run] (PivotTrack with PivotBlend 0x9d5ea0): the pivot the boom hangs from (+0xfb0). Oracle 200,000 /
   1,000,000 cases, 0 mismatches; thirteen mutants, all caught (405 .. 138,107). Replay: its write set only (+0xfb0 .. +0xfd3 on 4627 / 1062 / 2142 calls); the
   values need a take with the new hooks.
3. **The frame points 0x997470 / 0x992d10 ported** [run] (FramePoints, FramePointsOf). Oracle 200,000 / 1,000,000 cases, 0 mismatches; six mutants, all caught
   (2,821 .. 67,225). No replay: its callers are not hooked on their own.
4. **The config's three distances from the install** [run]: Activation.CombatCameraAlreadyOn.PerEnemyMaxDist (CombatCameraConfig +0xbc), the zoom entry's
   MaxEnemyDistWorthFitting and MaxEnemyVerticalDist, over the classes' defaults (ActivationDists' vf10 0x1ec8a40: 15 / 30; ZoomToFitEnemies' 0x1ecaa60: 4, 35, 30,
   20, 3). The replay uses them. Activation's own SetDefaults is not read.
5. **The spec for the next take** (re/specs/enemyreact/combat_camera.spec, ten hooks more, not loaded in a game): section 4c.

**What the hand-over had wrong** [read: disassembly, callers]: 0x997ea0 was called "the zoom rules" from its place in vf13. The zoom rules are 0x998350 (267
instructions), reached from 0x9912d0, one of **three batch functions in the mover's ClassInfo** (0x991370 the frame points, 0x9914d0, 0x9912d0); the source list
0x9975b0 reads is filled by 0x9972e0 / 0x992490 from Camera2::CombatCamera; the main target's place is 0x9952d0 (428 instructions). So "vf13 whole" is ported
but for FollowCameraMover's own 0x9999c0, and the mover's update is not: the fit distance, the source list and the main target's place are still inputs.

**Not done, and why**: the enter and the reset (glue over the zoom rules, 0x9952d0 and components not read: 41 and 15 calls out), the zoom rules, 0x9952d0, the
source list's filler, 0x9914d0, the selection, the put's other callers, **the host**. By the lead's rule (host when steps 1 and 2 replay with 0 differences) nothing
went into gta/plugin/src/msm2host's frame: step 1 turned out to be about 1,200 instructions larger than planned and step 2 was not started. The worker's context
is spent at this point; everything above is committed with its oracle.

**Ours / inferred**: nothing of ours yet. Inferred: the names of the three components' roles ("lock", "framer", "attack") are guesses from their callers; the
port's words are their offsets.

**Edits outside my own files**: none in the plugin's code but the loader header gta/plugin/src/msm2host/combat_camera.h (this branch's; three numbers more).
Scratch (data/scratch/claude-hitfx: listings, the mutant runner and its outputs, two take readers) is deleted.
**Nothing is hosted and nothing in the plugin's behaviour changes. Nothing of this round ran in a game.**

## Lead review of round thirteen (claude, 2026-10-13)

Cherry-picked on main 9ce1836bb in data/worktrees/claude-phase1 with claude-rangedtarget round eighteen; whole tree built. Ports and
replays only: nothing hosted.
- [run] combat_camera_oracle, combat_context_blender_oracle, combat_camera_replay, combat_context_blender_replay: 4 of 4 pass.
- Lead mutant: `PivotBlend`'s fraction test `> 0` for `>= 0`: combat_camera_oracle fails. Restored, passes.
- The round's real result is the map: the mover's per-frame work is larger than rounds eleven and twelve wrote (vf13 = 0x9999c0, 0x996910,
  0x9975b0, 0x997ea0, 0x996b40; the zoom rules are 0x998350 behind a second batch function 0x9912d0; a third batch 0x9914d0; the
  source list's filler 0x9972e0 / 0x992490; the main target's place 0x9952d0). So the host is further off than "steps 1 and 2".
- 0x9975b0's replay is weak by the worker's own account (the pick searched among three paths; 10 of its 15 mutants seen by the oracle
  alone). The take it asks for (ten new hooks) is the lead's to record next.

## Round fourteen (2026-10-13): vf13's steps replay with their inputs read (dev/camera-7); the zoom-to-fit rules' frame ported

**Asked**: (1) with dev/camera-7 the values of 0x997ea0 and 0x996b40 and 0x9975b0 with its inputs read; (2) the rest of the mover's frame (the zoom rules
0x998350, 0x9952d0, the source list's filler, 0x9914d0, 0x9999c0); (3) the enter, the reset, the selection; (4) the puts; (5) the host. A new worker.

**Said early: steps 2 to 4 do not fit in one round, and the host is not started.** The zoom rules alone are 0x998350 (267 instructions) over a rule
system read from the config: 0x996760 (100) with the conditions' evaluator 0x995bf0 (424 lines of listing, 20 calls out: components, actors), the actions
0x993500 (344, 16 calls) and 0x993c20 (69). In the order the host needs them: (a) the actions 0x993500 for the three kinds the install's default and close
rules use (ScaleByEnemyCount, CloseMode, ClampMinimum / MaximumDistance) and the conditions BaseContext and CloseMode of 0x995bf0: with those a hosted mover
zooms as MSM2's does in a fight of plain enemies; the eleven AlwaysEnforcedRules conditions ask for MSM2's enemy classes (heavies, giants, fliers, symbiote
shades, rage mode, grabbed), which GTA has none of: **[ours]**, answered no; (b) the source list's filler 0x9972e0 / 0x992490 (which peds are sources and in
what order: in the host GTA's peds); (c) 0x9952d0 (the main target's place); (d) the enter and the reset; (e) the selection; (f) 0x9914d0, 0x9999c0, the puts.

**Done** (docs/re/combat-camera.md 2c has the table)
1. **vf13's three steps replay on dev/camera-7 with their inputs read** [run] (tests/host/combat_camera_replay.cpp; the take is in the test's list):
   - 0x997ea0 (PivotTrack): **2832 of 2832 calls, the mover's 0x1130 bytes** (2 snaps). Read: the hero's matrix, the camera actor's place, the blended
     BasePivot (the blender's image), the ground's height as ProfileStep got it, the offset component's y, the pivot component and its config, the lens the
     last solve set, 0x993460's answer. Searched: found-or-not when the ground's height is the base's own (1690 calls), the viewport's aspect (another than
     the last solve's on 33). 0x9d5ea0 on its own 2832 of 2832, but **the pivot blend is never on in the take** (its component's +0xb0 is 0 throughout).
   - 0x9975b0 (TrackTargets): **2830 of 2830**, 53776 targets built, 1036 main targets placed by 0x9952d0 (its answer and its writes in the mover are read
     from ccm_tmain), no source within the distances left out, no place missing. Read: the three components' words, every source's place, the clocks.
     Searched: 0x9d9300's answer (it may have been asked on 230 calls; "no" was needed on 6) and 0xf27050's target. **The round-thirteen replay with
     searched inputs fails 6 of these calls** (the lock not valid and the attack component naming the target is none of its three paths): it now runs only
     on the takes without the hooks (dev/camera-4 .. 6).
   - 0x996b40 (CollisionSourceStep): **2820 of 2832; 2 without a dump, 10 NOT replayed.** On 375 calls (frames 4451 .. 4869, a finisher) the source's x and z
     are not the actor's: 365 of them replay with an offset in x and z taken from the image after (so only their height is checked), 10 differ in the
     height by one or two ulps, all with a hero whose up is not exactly 1. Read in the disassembly: the node's vf11 (0x985f70) copies the node's own
     +0x78 .. +0xb8, and 0x378800 is the actor's matrix position; the take's `node` dump ends at +0x80, so whether the node's copy has another position
     than the actor's on those frames (which explains both) or the offset component 0xc22b320 is at work is **not seen**. The spec dumps the node to +0xc0
     now. The other 2455 calls replay with the actor's matrix (322 only as "free", 2133 either way: held or not is the same there).
   - 0x993460 (LimitHeight) is **not replayed**: its answer is read (ccm_limit) and it never changes the height in this take (no ceiling over the fight);
     the ground component's ceiling and floor are in no dump (the spec has `probe` on ccm_limit and `ground` on ccm_pstep for the next take).
   - Mutants in the port against this replay (33 made, each a build and a run on dev/camera-7): caught 14 (track-lock-valid-ignored 6 calls, track-last-edge
     112, track-hold-always 5, track-stamp-now 922, track-entry-distance and track-both-distances by the sources then built, track-max-half 2809,
     pivot-gain 1586, pivot-ground-eps 1, pivot-shift-sign 305, pivot-lens-whole 530, source-near-from 75, source-joint-far 687, source-joint-edge 399).
     Survive it (the oracle catches each: round thirteen's counts): track-framer-edge, track-lock-nan, track-attack-lockmode, track-vertical-unit, track-vertical-none,
     track-cap, track-pitch-most-swap, track-max-distance (the config's 50 m never drops what the entry's 35 m keeps), track-main-filtered, track-attack-max,
     pivot-reach-floor, pivot-floor-4, pivot-sum-order, pivot-sidehold-never, pivot-ground-unfound, pivot-clamp-unfound, pivot-no-limit, blend-fraction,
     source-no-along: the take has no main target beyond the distances, no 33rd target, no pivot blend, no ceiling, no side hold, a ground never 4 m below.
2. **0x998350 ported as far as the rules' own code goes, with 0x994b50** [run] (ZoomFit, PlaneFit; port/camera/combat_camera.cpp): the three rule lists'
   order (the first DefaultModeRules rule that applies, the first CloseModeRules rule, every AlwaysEnforcedRules rule), the close mode's byte and clocks
   (+0x1090 / +0x1098 / +0x10a0), +0x1088, the speed's choice (+0x548), DefaultDistance for a fit distance below 0, and the bonus for the targets off the
   screen (each framing target within EnemyOffScreenMaxIgnoreDist of the pivot, 1 m up, against the framing frustum's planes at the pivot; the nearest
   distance above the rules' is taken by at most MaxBonusDistIfNoOnScreenEnemies). **The conditions 0x996760 and the actions 0x993500 are the caller's
   (msm2::combatcam::FitWorld): not ported.** Oracle: the exe's 0x998350 with both as stubs that answer from the case and log their calls, and 0x994b50 on
   its own; 200,000 cases after the others in the default run (6,221,839 checks in all, 0 mismatches) and 1,000,000 in a 5,000,000-case run (31,101,041
   checks, 0 mismatches). 30 mutants in the port's code, each on the default run: 26 caught (39 .. 206,613 mismatches; section 2c has each), 4 at 0 and
   equivalent (the position row's w, which 0x9945e0 does not read; the min's operand order, since 0x994b50 never returns a NaN; a point exactly on a
   plane; the order of two products in the first plane's sum, which shows only between two NaNs of different payloads). One was at 0 for want of cases
   (a target at exactly EnemyOffScreenMaxIgnoreDist): the oracle has such cases now and catches it (3693). No replay: 0x998350 is hooked in no take.
   The install's numbers for it load at run time (LoadCombatCameraFitEntries, gta/plugin/src/msm2host/combat_camera.h: 1 + 2 + 11 rules, three with a
   speed of their own, DefaultDistance 5, EnemyOffScreenMaxIgnoreDist 20, the bonus the class default 3: checked by the replay test; under a second).
3. **The spec for the next take** (re/specs/enemyreact/combat_camera.spec, not loaded in a game): `node` / `target` to 0xc0, `probe` on ccm_limit, `ground`
   on ccm_pstep, and seven hooks: ccm_fit (0x998350, the mover whole and the entry), ccm_rule_on (0x996760), ccm_rule (0x993500 with the rule and the fit
   distance before and after), ccm_fill (0x9972e0), ccm_add (0x992490), ccm_batch1 (0x9914d0), ccm_batch0 (0x991370). ccm_tpos is dropped (its work is
   done, and 0x378800 is the likeliest cause of dev/camera-7's dips: 29 calls a frame through a detour every caller in the game pays).

**Read only, for the next round** [exe: disassembly, reflection]: `re/reflect.py 'ZoomToFitAction_|ZoomToFitCondition_'` prints every rule class with its
fields and offsets (ScaleByEnemyCount 0x58, CloseMode 0x18, ScaleByEnemyDistance 0x60, ClampMinimum / MaximumDistance, SetDistance; fourteen conditions).
The rule's +0x68 and a condition's +0xc are DebugState words (0 not asked, 1 yes, 2 no): the port returns them, nothing reads them. 0x996760 hands every
condition a list of the target indices 0 .. +0xcb8 (a condition may take targets out for the next ones: ExcludeEnemiesInShapeFromNextConditions).
0x9972e0(mover) does nothing while the mover's +0x1080 is 0, else stamps +0xa00 with the frame number, clears +0xc84 .. +0xc90 and walks a list at
+0xcd0 (0x36ac620) calling 0x992490(mover, handle) for each. The batch functions take (movers, count) and skip a mover whose byte +0x25 has bit 1 or lacks
bit 0. The install's camera_standard_combat.config has **no PivotHeightLimiting** (the class defaults apply: not read) and its zoom entry carries fields the
class no longer has (CamMinDistForGiantEnemy, GrabbedCamDist, MinEnemyVerticalDist, PrioritizedRules: ignored by the game).

**Not done**: everything of steps 2 to 5 beyond the above: the conditions and actions, 0x9952d0, the filler, 0x9914d0, 0x9999c0, the enter, the reset, the
selection, the puts, **the host**. Nothing is hosted; fights still use the follow camera.

**Ours / inferred**: nothing of ours. Inferred: that the 375 calls' x and z come from the node's own matrix rather than the offset component.
**Edits outside my own files**: none (the loader header gta/plugin/src/msm2host/combat_camera.h is this branch's and only the tests include it).
Scratch (data/scratch/claude-hitfx: listings, two take readers, a config printer, the mutant runner and its outputs) is deleted.
**Tests run on the final tree** [run]: combat_camera_oracle, combat_context_blender_oracle, combat_camera_replay (twelve takes), combat_context_blender_replay:
4 of 4 pass.
**Nothing is hosted and nothing in the plugin's behaviour changes. Nothing of this round ran in a game.**

## Lead review of round fourteen (claude, 2026-10-13)

Cherry-picked on main 186e342c0 in data/worktrees/claude-phase1; whole tree built. Ports, a config loader and replays only.
- [run] combat_camera_oracle, combat_context_blender_oracle, combat_camera_replay (twelve takes, camera-7 with the inputs read),
  combat_context_blender_replay: 4 of 4 pass.
- Lead mutant: `PlaneFit` counting the plane it skips (index 1): combat_camera_oracle fails. Restored.
- What the round shows about the earlier ones: with inputs read instead of searched, round thirteen's searched replay of 0x9975b0 fails
  6 calls of camera-7; the port itself was right. A replay that searches its inputs proves little, as said then.
- Where the host stands: the fit distance needs the rules' conditions and actions (0x996760 / 0x995bf0, 0x993500), then the filler,
  0x9952d0, enter and reset, the selection. The worker's order for a first host (combat-camera.md 2c) is taken: ScaleByEnemyCount,
  CloseMode, the two clamps and the BaseContext / CloseMode conditions first; the eleven enemy-class conditions answer no in GTA ([ours]).
- Take dev/camera-8 (the round's 30 hooks, ccm_tpos dropped) recorded by the lead for the next round.

## Round fifteen (2026-10-13): the zoom rules' frame replays on dev/camera-8; the rules' conditions and actions ported

**Asked**: (1) with dev/camera-8 the replay of 0x998350 with the rules' answers read, and 0x996b40's ten open calls; (2) the rules a GTA fight needs
(the actions ScaleByEnemyCount, CloseMode, ClampMinimum, ClampMaximum; the conditions BaseContext and CloseMode), the eleven enemy-class conditions
said or ported, the fit distance out of the port on every frame of the take; (3) the source list's filler; (4) the main target's place; (5) the batch
0x9914d0, 0x9999c0 and the mover's whole frame. A new worker.

**Said first: steps 3, 4 and 5 are not started, and step 2 is not whole.** The CloseMode condition is a function of its own (0x9962a0, about 250
instructions over a shape test that is itself about 2,700 bytes with a jump table): not ported. So the fit distance comes out of the port's ACTIONS on
every call of dev/camera-8, but of the rules' ANSWERS the port gives only those that need no shape and no component.

**Done** (docs/re/combat-camera.md 2c has the table, the rules' map and the next steps)
1. **0x998350 (ZoomFit) replays on dev/camera-8 with the rules' answers read** [run] (tests/host/combat_camera_replay.cpp; the take is in the test's
   list): the mover's 0x1130 bytes after on **5613 of 5613** calls with an entry, 276 of 276 without one. Read: the entry's bytes, 87086 calls of
   0x996760 / 0x993500 (in the port's order, 0 out of it), the frustum as 0x9945e0 got it inside the call. Taken from the image after: +0x10a8 .. +0x112f
   (the CloseMode condition's own words: changed on 40 calls). The bonus for targets off the screen raises the distance on 2685 calls. Not seen by the
   take: a close rule applying, a rule's speed, the close mode's clocks.
2. **0x996b40's ten open calls are closed** [run]: with the node's own matrix read (+0x78 of the 0xc0-byte dump) dev/camera-8 replays 3320 of 3321 calls
   (1 without a dump), 0 open; the node's matrix is not the actor's on 320 calls of a finisher. **Still searched**: on 80 calls of a launch the source's x
   is up to 0.45 m off the node's and eases back (the offset component 0xc22b320, in no dump: x and z from the image after). 0x997ea0: 3321 of 3321 with
   the node's matrix and the ground component's found byte read (the enter's snap failed with the actor's matrix). 0x993460: 6642 of 6642 with the
   probe read and the class's limits 0.5 / 0.5 (the height is never lowered in the take: the limits are not seen). 0x9975b0: 3320 of 3320 with the pick's
   inputs read and the places searched (the take has no ccm_tpos); round thirteen's replay with a searched pick fails 20 of these calls and now runs only
   on takes without ccm_tmain.
3. **The rules' conditions and actions ported** [run] (port/camera/combat_camera.cpp: RuleApplies, RuleAct, ConditionShape; msm2::combatcam::RuleFacts
   for what they read outside the mover; RuleWorld joins them to ZoomFit): 0x996760 with 0x995bf0 (the list of targets, the order, the DebugState
   words, eleven condition classes; the twelfth's body 0x9962a0 is RuleFacts::CloseMode) and 0x993500 with 0x994d50 (five actions; not
   ScaleByEnemyDistance). **Oracle** tests/camera/combat_camera_rules_oracle.cpp, a test of its own (the existing oracle patches these two functions
   away): the exe's 0x996760, 0x995bf0, 0x993500, 0x994d50, the array getters and 0x9876d0 on rule, condition and action objects built by the test;
   stubs for the shape test, the lookups and 0x9962a0, which log their calls (the port's calls of RuleFacts must come in the same order).
   **1,000,000 cases, 10,972,813 checks, 0 mismatches** (173,895 cases at a threshold). **Mutants** in the port's code, each a build and the
   1,000,000 cases: 45 made, **44 caught** (14 .. 2,377,844 mismatches; 2c has each), **1 at 0 and equivalent** (ClampMaximum's test of a NaN distance:
   vminss gives the rule's number for a NaN either way). Ten of them against the replay: five fail it, five survive it (share-eps-edge,
   clampmin-order, act-answer-zero, applies-count-32, base-nomatch-false).
4. **The rules on dev/camera-8 by the port** [run]: every action's distance and answer from RuleAct, **8504 of 8504** (ScaleByEnemyCount without a
   shape, ClampMinimum). RuleApplies answers the rule without conditions and the two close rules (BaseContext with the blender's base context read,
   the CloseMode condition's answer **derived** from the rule's own). **This is weak**: both close rules answer no on every call, so the take does not
   tell a right BaseContext from a wrong one. The always-enforced rules' 61743 answers are read.
5. **The install's rules whole at run time** [run]: LoadCombatCameraFitEntries (gta/plugin/src/msm2host/combat_camera.h) fills every rule's conditions
   and action with the classes' defaults (read from each class's vf10 in the exe) and the enums by name; checked by the replay test (the default rule,
   the two close rules' AllowNames 1 / 0, the kSlayer mask 8, the GrabbedByEnemy rule's ClampMaximum at the class default 6). Under a second.
6. **The spec for the next take** (re/specs/enemyreact/combat_camera.spec, not loaded in a game): ccm_cond (0x995bf0 with the condition, the list and
   the answer) and ccm_close (0x9962a0 with the mover whole).

**The eleven always-enforced conditions** [read: disassembly] are in 2c with what each tests. For a GTA fight **[ours, proposed]**: no to all eleven
(distance type kNone, no flying byte, no giant bit, bot type kThug, no shade, no aerial move, no ranged bias, no rage mode, never grabbed); the close
mode never begins until 0x9962a0 and the shape test are ported. With that a hosted mover's fit distance would be the default rule's 5 .. 7 m for 4 ..
10 targets plus the bonus for targets off the screen: MSM2's own for plain enemies. dev/camera-8 has rule six (a kSlayer within 10 m: at least 5 m)
applying on 2891 calls, but its 5 m is the default rule's own least, so it changes no distance there: answering no gives the same numbers on the take.

**Not done**: the CloseMode condition 0x9962a0; the shape test (0x993c20, 0x36b03d0, 0x2af2570); ScaleByEnemyDistance; the source list's filler
0x9972e0 / 0x992490 (dev/camera-8's ccm_fill / ccm_add were not looked at); the main target's place 0x9952d0; the batch 0x9914d0; 0x9999c0; the
mover's whole frame. PivotHeightLimiting's defaults are in the replay only, not in a loader. **Nothing is hosted.**

**Ours / inferred**: nothing of ours in code. Inferred: that the 80 calls' offset in x is the offset component 0xc22b320 (it eases to 0 over 40
frames of a launch); that the motor pool's enemies are kSlayer (rule six applies and its only condition is that mask).
**Edits outside my own files**: none.
**A take is asked for** (2c, section 4c): the usual spec set with combat_camera_blend.spec and the plan of dev/camera-6, for ccm_cond and ccm_close.
Scratch (data/scratch/claude-hitfx: listings, three take readers, a config printer, the two mutant runners and their outputs) is deleted.
**Tests run on the final tree** [run]: combat_camera_oracle, combat_camera_rules_oracle (new), combat_context_blender_oracle, combat_camera_replay
(thirteen takes), combat_context_blender_replay: 5 of 5 pass.
**Nothing is hosted and nothing in the plugin's behaviour changes. Nothing of this round ran in a game.**

## Lead review of round fifteen (claude, 2026-10-13)

Cherry-picked on main 660ddcd80 in data/worktrees/claude-phase1; whole tree built. Ports, the loader and replays only.
- [run] combat_camera_oracle, combat_camera_rules_oracle (new), combat_context_blender_oracle, combat_camera_replay (thirteen takes),
  combat_context_blender_replay: 5 of 5 pass.
- Lead mutant: ScaleByEnemyCount's result on the rule's maximum for its minimum: combat_camera_rules_oracle and combat_camera_replay
  both fail. Restored. (A second mutant of mine, the minimum clamp's operand order, did not apply: my edit missed the line; the
  worker's clampmin-order covers it.)
- Where the fit distance stands: its arithmetic is the port's on every call of camera-8; of the fourteen rules' yes / no, two are the
  port's from read facts, one is derived, eleven are read. For GTA the eleven enemy-class conditions answer no ([ours], each written
  out in combat-camera.md 2c); the close mode cannot begin until 0x9962a0 and the shape test are ported.
- Take dev/camera-9 (ccm_cond, ccm_close added) recorded by the lead for the next round.

## Round sixteen (2026-10-13): the CloseMode condition and the shape test ported; the fit distance by the port alone on dev/camera-9; the source list's filler ported

**Asked**: (1) with dev/camera-9 every condition's answer read and RuleApplies on all fourteen rules; the CloseMode condition 0x9962a0 and the shape
test ported, the fit distance out of the port alone; (2) the source list's filler 0x9972e0 / 0x992490; (3) the main target's place 0x9952d0; (4) the
batch 0x9914d0, 0x9999c0 and the mover's whole frame; (5) PivotHeightLimiting's defaults through the loader. A new worker.

**Said first: steps 3 and 4 are not started.** 0x9952d0 is 428 instructions over the target's StaticStateMachine and seven more callees (read by
its calls only: combat-camera.md 2c); it did not fit after steps 1, 2 and 5. So the mover's whole frame is not replayed as one; each ported piece
replays on dev/camera-9 on its own.

**Done** (docs/re/combat-camera.md 2c has the table with every mutant, the rules in words, what a host supplies, the next steps)
1. **The CloseMode condition 0x9962a0 ported** [run] (CloseModeHolds, port/camera/combat_camera.cpp): read whole in the disassembly (the frame 3 m
   behind the node, four sectors of type 4, the danger cylinder at the node on the engine's identity matrix 0xa019980, the stamps' 0.1 s, the close
   list and MaxCloseEnemies, the start count against the close mode's byte, RequireAttackToStart, the nearest distance). **The shape test ported**
   [run]: ShapeHolds (0x2af2560 / 0x2af2570: the sphere, the sector, the cylinder) and FitShapeAt (0x993c20 with 0x36b03d0; 0x311dec0 and 0x311dad0
   were ported: msm2::launch::BasisFromUpRef, msm2::BasisFromDirPos). ShapeFacts (msm2/combat_camera.h) is RuleFacts with both by the port.
   **Oracle**: combat_camera_rules_oracle runs, before its stubs go in, the exe's 0x2af2560 (1,000,000 cases: 200,301 exactly on a bound), 0x993c20
   (250,000) and 0x9962a0 (1,000,000: all 32 targets close in 31,366, the clock exactly 0.1 s past stamps in 100,312) **with their callees real**
   (only the node's vf10 and the handle lookup are the test's), then the 1,000,000 rule cases as before, whose shape stub now also checks that the
   test gets the matrix 0x993c20 filled: **17,672,846 checks, 0 mismatches**. **Mutants** in the port's code, each a build and the whole oracle: 73
   made, **67 caught** (66 by 37 .. 1,629,715 mismatches, one by a crash: the close count not cleared indexes past the mover), **6 at 0, each
   equivalent** (the place row's w that InverseAffine does not read; the w 0x311dec0 already leaves; a forward that is zero on the level, and the
   order of the two maxima under a NaN forward: both give a singular frame whose inverse is zero either way (inferred from the code, and 0
   mismatches over about 25,000 and 1,400 such cases); the inner start sector's angle, implied by the start sector's; the nearest distance's test
   against 0, which is never below it).
2. **dev/camera-9: the fit distance comes out of the port alone** [run] (tests/host/combat_camera_replay.cpp; the take is in the test's list):
   0x998350 with RuleApplies (ShapeFacts) and RuleAct on the mover, nothing taken from the image after: **the mover's 0x1130 bytes after on 5029 of
   5029 calls**; the take's 70406 rule answers and 70406 condition answers (ccm_cond), the close words after the CloseMode condition on 5029 of
   5029, 7745 actions. 0x9962a0 on its own from ccm_close: **5029 of 5029** (yes on 57). The close mode is on after 57 calls, its clocks written on
   2. **Read**: the mover before, the entry, the frustum, the base context name, the game clock, the node's place (vf10 0x985f50 returns the node's
   own matrix's position, which ccm_zoom dumps: the last vf13's before the call fits all 5029). **Derived**: the framing target components' stamps,
   from 0x9975b0's own writes (the main target, a source with the seen byte); the enemy-class facts (an actor is of a rule's class unless a no of
   that rule had it in the shape). **Read**: rage mode and grabbed (the answers themselves).
   **What this replay does not show** [run: mutants against it, 29 made]: 13 fail it (the sectors, the inner radii, the danger cylinder's being
   there and its radius, the cap, the stamps' being used, RequireAttackToStart, the nearest distance's origin); 16 survive it: **the sphere at any
   radius** (half, 1.1 times, no tolerance: the one rule with a shape that applies, the sixth, has its class fact derived through the shape test, so
   the two bend together), the shape's height and forward offsets, the sector's bounds by an ulp, the stamp's age at 0.001 / 0.05 / 0.2 s (a stamp is
   this frame's or old), the end sector counting as a start, the danger cylinder in the sectors' frame, the close height down's sign (the
   install's is negative already), the cylinder's middle (its heights are symmetric). The oracle catches each of them.
3. **The rest of dev/camera-9** [run]: the solve 3503 of 3503, 0x997ea0 3500 of 3500, 0x9975b0 3496 of 3496, 0x993460 7000 of 7000 **with the
   height lowered on 41 calls under the garage's ceiling (PivotHeightLimiting's 0.5 / 0.5 are seen by a take now)**, 0x996b40 3496 of 3500 (4 without
   a dump). Two things the take showed: (a) the offset 0x996b40 adds is the actor's **MoverStandard**'s (0xc22b320) and is not one rule: it stays
   **searched** in three steps: none (3051 calls); the offset the image after shows in x and z, given in the world's axes (423); and on the 22
   calls of a knock-down (frames 4608 .. 4629, the hero's up tilted, where the up's share moves x too) the node's place less the actor's, which is
   exact there and fits 27 of the take's calls in all, but not the others (dev/camera-8's 80 of a launch fit neither none nor that); (b) the CameraCollisionLine's limit (+0x2bc, the solve's byte
   +0x1079) is not one number: seven solves (frames 4603 .. 4609) have the byte set under a scale of 0.03. The replay's "one limit" check leaves
   those out and says so.
4. **The source list's filler ported** [run] (FillSources, AddSource; msm2::combatcam::SourceActor / FillIn): 0x9972e0 with 0x992490, read whole.
   **Oracle** tests/camera/combat_camera_sources_oracle.cpp (a test of its own): the exe's 0x9972e0 on a mover and actors built by the test, sixteen
   lookups as stubs: **1,000,000 cases, 2,000,000 checks, 0 mismatches** (32 sources after in 52,091 cases). **Mutants**: 17 made, 16 caught (27,869
   .. 899,266), 1 at 0 and equivalent (the lock's target added without asking whether it is an actor: one that is none is not valid; the field is
   removed). **Replay**: dev/camera-8 3319 of 3319 fills, dev/camera-9 3492 of 3492 (the filler's words +0xa00 .. +0xc93), with the handles and
   answers of ccm_add read. **Weak**: a listed actor's facts are taken from the image after, so the take checks the order, the counts and the frame
   number only; no actor in the air, no rider, no 33rd in the takes.
   What Camera2::CombatCamera gives it [read: disassembly]: the list is a deferred actor query's result (0x36ad460, asked by the filler itself for
   the next frame: at most 64 actors, a mask from the hero's actor; **inferred**: the actors hostile to him; in the takes all 28 enemies of the
   yard, dead ones included and refused by 0x34711b0), then the lock's target. The classes it reads are named in 2c (BotOnScreenTracker,
   RidableRider, WAMTarget, HeroRangedTargetBiasComponent, the hero's HeroRangedTargetCollider for the seen byte).
5. **PivotHeightLimiting through the loader** [run]: Config::groundLimit / ceilingLimit, LoadCombatCameraConfig reads PivotHeightLimiting.GroundLimit
   / CeilingLimit over the class defaults (the install gives neither); the replay's 0x993460 uses them.

**For the host** (the interface the second worker's HostCombatCamera calls; 2c has it in full): `FillSources(mover, FillIn)` once a frame with a
SourceActor for each enemy ped (valid, onScreen, seen, a FramingTarget handle; air, excluded, word, other are MSM2's classes: false / 0) and the
lock's target; `TrackTargets` with TrackWorld::Position for every source (the main target's is 0x9952d0, **not ported: [ours] the ped's place**);
`ZoomFit` with `RuleWorld(mover, entry, facts)`, facts a ShapeFacts with the hero node's place, the game clock, each target's stamp (the
FramingTarget TrackTargets wrote), the blender's base context name and no to the nine enemy-class facts ([ours], round fifteen).

**Not done**: 0x9952d0; the batch 0x9914d0; 0x9999c0 on the combat mover's image; the mover's whole frame as one replay; ScaleByEnemyDistance; the
shape types 1, 2, 3, 5, 7, 8; the next query's request 0x36ad460 (the host has its own list). **Nothing is hosted.**

**Ours / inferred**: nothing of ours in code. Inferred: what the actor query selects; the equivalence of two mutants (above).
**Edits outside my own files**: none. tests/host/CMakeLists.txt has dev/camera-9 on combat_camera_replay's line; tests/camera/CMakeLists.txt has
the new test appended.
**No take is asked for.** Why no hook for the two inputs still searched is in 2c's next steps (both sit behind Actor_FindComponent).
Scratch (data/scratch/claude-hitfx: listings, two take readers, the three mutant runners and their outputs) is deleted.
**Tests run on the final tree** [run]: combat_camera_oracle, combat_camera_rules_oracle, combat_camera_sources_oracle (new),
combat_context_blender_oracle, combat_camera_replay (fourteen takes), combat_context_blender_replay: 6 of 6 pass. The whole tree builds.
**Nothing is hosted and nothing in the plugin's behaviour changes. Nothing of this round ran in a game.**

## Lead review of round sixteen (claude, 2026-10-13)

Cherry-picked on main 28dec00af in data/worktrees/claude-phase1; one conflict in tests/camera/CMakeLists.txt (both camera workers
appended a test: both kept). Whole tree built. Ports, a loader and replays only.
- [run] combat_camera_oracle, combat_camera_rules_oracle, combat_camera_sources_oracle (new), combat_context_blender_oracle,
  combat_camera_replay (fourteen takes), combat_context_blender_replay, and the selection's two: 8 of 8 pass.
- Lead mutant: the close mode's stamp age `>= 0.1 s` for `> 0.1 s`: combat_camera_rules_oracle fails; the replay passes with it (a
  stamp is this frame's or old in the take: the worker's own survivor list has the like). Restored.
- The milestone: 0x998350's fit distance comes out of the port ALONE on 5029 of 5029 calls of dev/camera-9 (the mover's 0x1130 bytes,
  70,406 rule answers, the close mode on after 57 calls), with the enemy-class facts derived and rage / grabbed read.
- What a host must supply (FillSources' SourceActor per ped with `seen` = the host's line of sight, the main target's place until
  0x9952d0 is ported, ShapeFacts with "no" to the nine enemy-class facts) went to claude-camhost round two by message.
- Next (fresh worker): 0x9952d0, the batch 0x9914d0, 0x9999c0, the mover's whole frame as one replay.

## Round seventeen (2026-10-13): the main target's place and the frame batch ported; the frame as one replay

**Asked**: (1) the main target's place 0x9952d0 (port, oracle, replay on dev/camera-7 / 8 / 9); (2) the batch 0x9914d0, 0x9999c0 on the
combat mover's image, the query's request; (3) the whole frame as one replay with the table of the host's inputs and a batch of mutants
against it; (4) a weak spot closed if a take allows; (5) ScaleByEnemyDistance, the other shape types. A new worker.

**Said first: 0x9999c0 (FrameA) and vf14's 0x999a50 (FrameB) are NOT ported on the combat mover's image, and 0x9952d0 is not replayed by the
port on any take.** The takes' ccm_tmain has the mover and the answer but not the actor, his state or the predictor's casts: the hooks for a
take that has them are in the spec (not loaded in a game). So "the frame as one" chains the batch through FrameA and FrameB with their own
stretches taken from the take, and says exactly which bytes those are. Steps 4 and 5 are not started.

**Done** (docs/re/combat-camera.md 2c has the two rows with every mutant, "the frame as one" with the table of inputs, the next steps)
1. **0x9952d0 ported** [exe: disassembly, read whole; run: oracle] (TargetPlace, PlaceIn; port/camera/combat_camera.cpp). In plain words:
   the camera looks at the main target's place (his actor's node), except in three bot states, asked of his StaticStateMachine by class
   (0x3675a90: the state of layer 0 when it is of that class or derives from it):
   - **flung (BotStateFlung: knocked away and flying)**: it looks at where he will land. The mover carries a landing predictor of its own at
     +0xcd8 (the same 0x1455380 the hero's jump uses, ported before as msm2::predict): his arc from the level of his MoverStandard's body point
     (+0x190, along its up +0x104), with the state's velocity (+0xc0) under the state's gravity (+0xcc) for 1 s, swept with his radius
     (+0x78). With a landing the place is the landing point lowered by the body point's height over his place and taken back along the arc
     until that height along the landing normal is his radius (on a floor: the point on the floor; on a wall: the hit point lowered). The
     casts answer a frame late: on the first frame the place is his own, on later frames without a hit his place plus one second of his
     level velocity. **+0xf80** is the handle bits of the actor the predictor runs for (another actor's: the predictor is reset whole);
     **+0xf7c** is the predictor's own byte "a segment cast hit" (TrajectoryResult::hit).
   - **knocked up (BotStateKnockUp: launched into the air)**: it looks ahead to the top of his rise, at most 0.35 s on: his velocity
     (+0x13c, y with +0x138) times that time less gravity's (+0x160) fall; nothing once he falls; the offset is scaled so its part toward
     the hero never passes the hero.
   - **yanked (BotStateWebYank)**: the state's own place +0x314 (**inferred**: where the yank brings him; not read further).
   A knocked-down enemy on the ground is none of the three: his own place.
   **Oracle** tests/camera/combat_camera_target_oracle.cpp (a test of its own): the exe's 0x9952d0 with the landing predictor, its reset,
   the state lookup and class test, the states' getters and 0x55a600 real; stubs only for the three component lookups and the casts.
   **1,000,000 cases, 5,000,000 checks, 0 mismatches** (run once with 5,000,000 cases: 0); cases at every threshold (2c has the counts).
   **Mutants** in the port's code: 87 made, **73 caught** (8 .. 791,340 mismatches), **14 at 0**: thirteen equivalent by reading (five
   re-orderings that differ only between two NaNs or at an overflow, six in the back step's roots that cannot be told apart because both
   roots have one sign, one behind a time that is never a NaN, one guard of a division the min drops) and one **not shown equivalent**
   (the general root formula at a discriminant of exactly 0: the same number in all 9,352 cases built for it).
   **Found on the way** [run]: port/predict/landing.cpp gives a NaN of the other sign than the exe's for a hit place holding both an
   infinity and a NaN (23 of 20,000 cases before the oracle kept the predictor's world finite). Not this round's file: for the lead.
2. **The batch 0x9914d0 with LookCameraMover's 0x3344100 ported** [exe: disassembly; run: oracle, takes] (FrameBatch, FrameIn, FrameWorld):
   the filler's byte +0x1080 (the mover's camera is the active one), +0x106c turned by the node's rotation, the four BoomMod words from
   the blender, the frame gate +0x268, dt = frame time / time scale x vf28, vf13 and vf14 as the caller's FrameA / FrameB, the stick words
   cleared, the settle byte. The batch's own dt argument only reaches the three other components it updates after (the caller's).
   **Oracle** tests/camera/combat_camera_frame_oracle.cpp: **1,000,000 cases (2,000,765 movers), 3,000,000 checks, 0 mismatches**.
   **Mutants**: 26 made, 26 caught (one only after the oracle's frame times became doubles that are no float's).
3. **The frame as one** [run] (tests/host/combat_camera_replay.cpp, dev/camera-8 and dev/camera-9): from the batch's image before, FrameBatch's
   words give vf13's image before, FrameA / FrameB get the dt the take's vf13 and second solve got, and its clears after the last solve
   give the batch's image after: **3320 of 3320 and 3496 of 3496 frames**, 2569 / 1875 calls off the active camera too. The seams inside
   ported code are the same image on 13280 of 13280 and 13984 of 13984; the zoom rules' batch finds the image the batch left on every
   frame. Every byte the frame changes outside a replayed ported step is FrameA's or FrameB's own (the base mover below +0x3d8 and the
   frame matrix +0x1018 .. +0x1057: checked on every frame, the bytes listed in 2c) or the input's and a message handler's between frames.
   **Mutants against this replay** (dev/camera-9): of FrameBatch's 26, six fail it and twenty survive (the take's time scale and vf28 are
   1, the alternate clock and the settle byte never set, no turn, the active byte taken from the image after); of ten fresh ones in
   TrackTargets five fail it (hold-kept, stale-list, pitch-sign, plain-kept, word-kept) and five survive (framer-edge, entry-vertical,
   main-filtered, cap-31, air-kept: as round fourteen found). TargetPlace's 87 all survive it: the replay does not run it.
4. **The next take's hooks** (re/specs/enemyreact/combat_camera.spec: ccm_tmain's actor and node, ccm_tm_state, ccm_tm_pred;
   combat_camera_predict.spec: the predictor's callees, the test sets' landing.spec hooks). Not loaded in a game.

**What the order of a frame is** [take: the hooks' images by time]: frame points' batch, the filler (other threads), the batch (vf13 with
FrameA's solve, the targets, the pivot, the collision source; FrameB with its solve), the zoom rules' batch. Sorting the records by
sequence number gives another order: the replay's Timeline sorts by time.

**Not done**: FrameA 0x9999c0 and FrameB 0x999a50 on the combat mover's image (the stick, the frame matrix); a replay of TargetPlace
(needs the take); the frame points' batch on its own; the next query's request 0x36ad460; the weak spots (the sphere shape and
FitShapeAt by a take, the filler's actor facts); ScaleByEnemyDistance; the other shape types. **Nothing is hosted.**

**Ours / inferred**: nothing of ours in code. Inferred: what BotStateWebYank's +0x314 is; which pad move gives which state in the plan
asked for; the equivalence of thirteen mutants (by reading, each said in 2c).
**Edits outside my own files**: none. tests/camera/CMakeLists.txt has the two new tests appended (the other worker's entry kept); a new
spec file re/specs/enemyreact/combat_camera_predict.spec. **For the other camera worker**: TrackWorld::Position is unchanged; TargetPlace
(PlaceIn, a predict::PredictEnv) is what it should call for the main target, and FrameBatch (FrameIn, FrameWorld) is the frame's entry;
msm2/combat_camera.h now includes msm2/landing_predictor.h.
**A take is asked for** (2c's next steps: the plan and the spec list).
Scratch (data/scratch/claude-hitfx: listings, two take readers, the mutant runner, its lists and outputs) is deleted.
**Tests run on the final tree** [run]: combat_camera_oracle, combat_camera_rules_oracle, combat_camera_sources_oracle,
combat_camera_target_oracle (new), combat_camera_frame_oracle (new), combat_context_blender_oracle, combat_camera_replay (fourteen takes),
combat_context_blender_replay.
**Nothing is hosted and nothing in the plugin's behaviour changes. Nothing of this round ran in a game.**

## Lead review of round seventeen (claude, 2026-10-13)

Cherry-picked on main 01e0924b8 in data/worktrees/claude-phase1. Two seams with the other camera branch: tests/camera/CMakeLists.txt
(both appended: both kept) and `kTurned` (+0x106c) defined in msm2/combat_camera.h by this round and in msm2/combat_enter.h by
claude-camhost: the second removed (one commit of mine). Whole tree built.
- [run] 15 of 15 exact names: the camera's oracles (combat_camera_target_oracle and combat_camera_frame_oracle new), its replays
  (the frame as one on camera-8 / -9), the selection's and the enter's tests, combat_camera_host, webthrow_host, jump_to_air_host.
- Lead mutant: the knock up look-ahead's rising test `0 < uy` for `0 <= uy` (TargetPlace): combat_camera_target_oracle fails.
  Restored.
- What the camera looks at, in a player's words (0x9952d0): the main enemy's own place, except: a flung enemy: where he will land
  (the camera's own landing predictor); an enemy knocked up and still rising: the top of his rise, at most 0.35 s ahead; a yanked
  enemy: the state's own place. A host can have the first two now: BotStateKnockUp is hosted, the fly back is on GTA's ragdoll.
- Not ported: FollowCameraMover's FrameA 0x9999c0 / FrameB 0x999a50 on the combat mover's image (the stick's turn and the frame
  matrix: the host's `Turn` stand-in is exactly this gap). TargetPlace has no replay by the port (take dev/camera-10 with the round's
  hooks recorded by the lead).
- Found by the worker outside its files, to follow: port/predict/landing.cpp gives a NaN of the other sign than the exe's when a hit
  place holds both an infinity and a NaN (23 of 20,000 cases of its oracle's first version).
