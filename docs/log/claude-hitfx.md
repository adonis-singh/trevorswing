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
