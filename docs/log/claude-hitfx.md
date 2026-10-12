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
