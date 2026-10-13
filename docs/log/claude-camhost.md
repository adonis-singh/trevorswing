# claude-camhost: the outside of MSM2's combat camera (when it is the camera, how it starts and stops, the host)

Worktree data/worktrees/claude-camhost, branch claude-camhost (from main fb633d8e8). The findings are docs/re/combat-camera.md section 7; this is the
round's log. Tags: [run] a test or tool run here, [read] the exe's listing read and not checked by a test, [inferred].

## Round one (2026-10-13): the selection ported; the switch read; nothing hosted

**Asked**: (1) the selection 0x1065590 with its predicates and the manager's update as far as it decides; (2) the mover's enter 0x990180 and reset
0x9906a0 and the blend at a switch; (3) the puts a fight uses; (4) the host scaffolding behind a switch that is off, with an offline host test.

**Said plainly: only step 1 is done, with the reading of step 2's blend. Steps 2 to 4 are not started; there is no host object, no switch in the
plugin, no host test.** Why the host could not come first: a hosted mover needs its image built from nothing, and the words the constructor and the
enter write are in no port (every replay starts from a take's image). Section 7c has the order that follows from it.

**Done**
1. **The selection 0x1065590 (`Select`) and the manager's batch update 0x105ba80 (`ActivationWeigh`)** [run], with the predicates as functions of their
   own (`BlenderHoldsCamera` 0x9ca240, `BlenderLayerOn` 0x9ca220, `ManagerMode` 0x10395d0, `VolumeReason` 0x10cb0d0, `FarReason` 0x8b4a90). The rule in
   words is docs/re/combat-camera.md 7a. Found on the way [read, then run]: the distance to the enemies is not in the selection: the batch update
   0x105ba80 (the only writer of the wanted byte +0x142c besides the constructor) weighs the enemy list; the selection only reads the byte.
   - Oracle tests/camera/combat_selection_oracle.cpp: **2,000,000 cases (1,000,000 each), 6,000,000 checks, 0 mismatches** [run]. The exe's two
     functions run on a fake manager with the predicates' own code; stubs answer what they read of the world (the list is in the test's header). Half of
     the cases draw their numbers from the thresholds and their neighbours (0.0001 s and the frame time for the hold-off, 1 s of fall, the delay, the
     four distances, a zero range, -0.7, 1 m/s, the total on the threshold). 0 mismatches on the first run.
   - **61 mutants in the port's code** [run; each a build, the oracle and the replay on dev/camera-5 and 4]: **60 caught by the oracle** (40 ..
     875,198 mismatches; the table in 7a has each), **1 at 0 and equivalent** (overrule-script: with a script word the answer is the follow camera either
     way). Two more were at 0 on the first batch: keep-double (the elapsed time compared as a double: the cases had no double that rounds onto the delay
     as a float; the oracle has such cases now: 746) and herobyte-nofollow, a branch of the port that changed nothing (removed from the port).
   - Replay tests/host/combat_selection_replay.cpp [run]: **every cm_select call of eight takes, 42,822 calls, 0 differ**: dev/camera-5 4616 (3859 with
     the read inputs alone), camera-2 3506 (2500), camera-3 5109 (3876), camera-4 6190 (5195), camera-6 6009 (5036), camera-7 5611 (3451), camera-8 5889
     (5164), hitfx-6 5892 (4982). Checked per call: the reasons' mask, the stamp +0x12c8, the hold-off +0x12d0, the byte +0x12de, the chosen camera
     +0x1b8 (cam_cm), and a request for the combat camera on exactly the frames of the mover's enters (33 enters; dev/camera-5's five at frames 3823,
     4635, 4705, 4812, 4874). dev/camera-5's switch-off: the wanted byte 1 -> 0 at frame 5001 is read (0x105ba80's answer); from 4991 the mask is 0x80
     with the byte still 1 because the hero is in HeroStateWebZip with the follow camera active (read from state_enter: no searched input on those ten
     calls); the 134 calls with no reason, the byte 1 and the follow camera need bit 5 of the hero's byte +0x76f (searched).
     **Read / kept / searched** is in the test's header and in 7a. The search absorbs most mutants: against the replay only swingjump-flag (79 calls of
     dev/camera-5, 121 of camera-4), herobyte-bit (134, 311), stamp-combat-only (62 of camera-4) and wanted-ignored (62 of camera-4; in dev/camera-5 it
     replays with 1614 searched calls instead of 757) fail. The oracle is the check of the code; the replay shows the rule on real frames.
   - **0x105ba80 has no replay**: the enemies' places and the hero's speed are in no dump.
   - Activation loads from the install at run time (LoadCombatCameraActivation, gta/plugin/src/msm2host/combat_camera_host.h, over the class defaults
     read from the SetDefaults 0x1ec89d0 / 0x1ec8a40: 15 / 30 m twice, 0.6, 5 s): the install has 20 .. 30 m off, 30 .. 50 m on, 0.6, 4 s [run: the
     replay prints them]. Under a second.
2. **The switch between the cameras** [read; 7b]: the selection asks 0x105eb60 / 0x105f0e0 with a time of -1; the request functions make it 2.0 s into
   the combat camera (0.5 s with a full timed context, 0.25 s with the pre-rotate), 0.75 s back to the follow camera (0.4 s with a script's camera; 0, a
   cut, when the combat mover's +0x1079 is set), and copy the camera's component 0xc1fe940 from the camera left to the camera entered. The camera
   system's node blend does the rest (ported before: port/camera/blend.cpp). Not ported, no oracle.
3. **The spec for a take** (re/specs/enemyreact/combat_selection.spec; not loaded in a game): cm_weigh (0x105ba80 with the manager's words, the hero's
   transform, the speed object's vtable so that vf27 can be identified), more dumps on cm_select (the macro flags, the hero's bytes, the script word, the
   CombatCameraManager, the owner, the clock), cm_ask_combat / cm_ask_follow (the requests with their times). The enemies' places come from kill.spec's
   wt_upd. The syntax follows the forms the other specs use; it is not checked by a parser here.

**Read only, for the next round** [read: Hex-Rays of 0x990180, its first two thirds; the listing was not gone through]: the enter (mover, from camera
rdx, r8 a request whose byte +0x70 has the bits it tests, a flag on the stack) resolves on the hero's actor the components of ClassInfo 0xc2208d0,
0xb222370, 0xb1f2fe0, 0xb1eff90 and 0xc22b320 into the handles +0xcd4, +0xffc, +0x1000, +0x1004 and +0xfec (0 each without a hero); sets +0x57c (the
distance's snap) and +0x1080 (the source list's filler runs); calls the blender's enter update 0x9cac70 (handle +0x1008), the distance step 0x996a50 with
dt 0 and the zoom entry pick 0x996910 (both ported); clears +0x548 and +0x578; calls the enters of the components at +0xff4 (0x9c2dc0), +0xff8
(0x9d7160) and +0x1010 (0x9d8e70, the pre-rotate); then, unless the stack flag is set, the collision source step 0x996b40 and the pivot 0x997ea0 with
snap (both ported), takes a matrix (the from camera's actor's, the hero's vf11 with the request's bit 2, else its own actor's), the yaw and pitch of
it (0x3126910, 0x4c15d0), clamps the pitch by the blended pitch limits (0x9c9770), and builds the boom's direction 0x3128ae0 with +0x564 + +0x1058;
the rest (about a third: the frame points 0x997470, the frame matrix +0x1018, the snapped solve) was not read. It is glue over ported steps with about
ten small callees not read; dev/camera-5 (five), camera-8 (two) and the other takes have ccm_enter with the mover's image before and after.

**Corrections of earlier notes** (docs/re/combat-camera.md 1c, 1e, 1f): reason 8 is the hold-off time +0x12d0, not a hero state's; reason bit 7 means "a
reason against it, a script's camera, or no reason for it", not 0x8b4a90 alone (the handle +0x1314 it asks is 0 in every take); +0x12c8 is stamped while a
reason for the combat camera holds with either camera active.

**Not done**: the enter 0x990180, the reset 0x9906a0, the two request functions as ports, Camera2::CombatCamera, the Hero::CombatCameraManager, the nine
puts, **the host object, the switch `Traversal::setCombatCamera`, the host test**. Not read: who fills the component at +0x25c (the enemy list's source),
what sets the hero's bit 5 of +0x76f and the hold-off before a fight, vf27 of [cache+0xf0].

**Ours / inferred**: nothing of ours in the code. Inferred: that a "Local" hero state class counts as its base for ClassInfo_IsA (the replay's mapping;
0 calls differ with it), that the camera system's active camera is the manager's owned one in the takes (the replay's model; never contradicted).

**Edits outside my own files**: port/camera/CMakeLists.txt, tests/camera/CMakeLists.txt, tests/host/CMakeLists.txt (one entry each, appended);
docs/re/combat-camera.md (section 7 appended, one pointer line in 2c). No plugin source is touched: gta/plugin/src/msm2host/combat_camera_host.h is new
and only the replay includes it.
Scratch (data/scratch/claude-camhost: listings, the take reader, the mutant runner and its outputs) is deleted.
**Tests run on the final tree** [run]: combat_selection_oracle, combat_selection_replay (eight takes): 2 of 2 pass.
**Nothing is hosted and nothing in the plugin's behaviour changes. Nothing of this round ran in a game.**

**Take asked for** (when the lead has a slot; not blocking): the usual camera set (combat_camera.spec, hit_effects.spec, finisher_feel.spec,
hit_pause.spec, health.spec, data/scratch/claude/fight_min.spec) plus re/specs/enemyreact/combat_selection.spec and a scratch spec with kill.spec's wt_upd
alone; plan `fight:25,goto:-689.1/33.5/-2444.0,wait:35` (dev/camera-5's). It gives 0x105ba80's replay (the enemies' places, the hero's, the speed
object) and turns the selection's searched inputs into read ones.

## Lead review of round one (claude, 2026-10-13)

Cherry-picked on main e659317c4 in data/worktrees/claude-phase1; whole tree built. A port, a loader and a replay; no host.
- [run] combat_selection_oracle, combat_selection_replay, and the camera's other four (combat_camera_oracle, _rules_oracle, _replay,
  combat_context_blender_replay): 6 of 6 pass.
- Lead mutants in port/camera/combat_selection.cpp, each failing combat_selection_oracle: the wanted byte from `total > threshold`
  for `>=`; the behind-the-hero test `along >= -0.7` for `>`. The first passes the replay (no take's total sits on the threshold), as
  the worker says of its replay: the oracle checks the code, the replay shows the rule on real frames. Restored.
- The rule in a player's words, for the host's check: one enemy within about 24 m turns the combat camera on (2 s blend), it stays
  while one is within about 38 m and for 4 s after, and a swing jump, a fall of more than a second, a wall crawl or a zip puts the
  follow camera back (0.75 s blend). A knocked-out GTA ped leaving the enemy list is ours to define when the host exists.
- Take dev/selection-1 (camera-5's plan with combat_selection.spec) recorded by the lead for 0x105ba80's replay.
- Next (fresh worker): the mover's constructor defaults and the enter 0x990180 (ccm_enter has the image before and after in every
  take), the two request functions (0x105eb60 / 0x105f0e0: the blend times), then the host object behind a switch.
