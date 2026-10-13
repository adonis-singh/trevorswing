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

## Round two (2026-10-13): the mover's start ported; a first host behind a switch that is off

**Asked**: (1) 0x105ba80's replay on dev/selection-1 and the selection's searched inputs read; (2) the mover's constructor defaults, its enter 0x990180
and the reset 0x9906a0, with oracle, mutants and replay; (3) the two request functions as ports; (4) the host object behind a switch, with an offline
host test and a ctl command. If not all fit: 2, then 4 with the request's times as read constants, then 3, then 1.

**Said plainly: 2 and 4 are done, 3 and 1 are not started.** The host exists and passes its offline test; **nothing of it ran in a game**. The enter's
replay does not run the enter from the image before to the image after (no take has its inputs); what it checks is listed below.

**Done** (the findings with every number: docs/re/combat-camera.md 7d, 7e, 7f)
1. **The mover's start** [run]: port/camera/combat_enter.cpp, msm2/combat_enter.h: `Construct` (0x991a30), `Init` (vf0 0x98f8c0's plain words), `Enter`
   (vf12 0x990180 up to its jump into FollowCameraMover's vf12, which is FollowCameraMover_Activate, ported before), `FrameStart` (vf10 0x9906a0), and
   the components' small enters (`BlenderEnter` 0x9cac70, `FramerEnter` 0x9d7160, `PreRotateEnter` 0x9d8e70).
   - Read from the listing, and different from the notes before [read, then run]: the constructor is 0x991a30 (taken for a message handler); the
     defaults are the init vf0's; **vf10 0x9906a0 is not a reset but the frame start of every frame, and it is what copies the blended BoomMod's
     offsets into +0x1058 .. +0x1064**; the enter has no stack flag: its gate is the camera's weight in the camera system (a camera that still has a
     weight is entered without a snap); it calls 0x9a7530 on +0xff0 too (a `ret`); its pitch clamp holds only while the stick has been idle longer than
     PostStickInput.NoTurnUnlessHighPriorityResponse; the snapped solve of an enter's frame is FollowCameraMover's activation calling the mover's vf22
     and vf23, not the enter's own code.
   - Oracle tests/camera/combat_enter_oracle.cpp: **1,000,000 cases (62,500 the constructor, 62,500 the init, 125,000 the frame start, 750,000 the
     enter), 5,000,000 checks, 0 mismatches** [run]. One mismatch class on the first 1,000,000 (ten cases: a NaN boom offset and a NaN distance of
     different payloads; the sum's operand order): fixed in the port. What runs as the exe's code and what is a stub is in the test's header and in 7d;
     **the steps that are ports of their own are stubs there** (logged with a sum of the mover and the blender at the call): the oracle checks the
     enter's own words, its order and its arguments, not those steps again.
   - **76 mutants in the port's code** [run; each a build and the oracle at 1,000,000]: **75 caught, 1 at 0** (enter-max-edge: equal numbers, the same
     pitch but for a zero's sign). Seven were at 0 on their first run: that one, one equivalent form (replaced by one that is not), and five the oracle
     could not see (the snap byte set before a stub that clears it, two writes moved across a stubbed call, the stick scale's upper word on a
     constructed image, the pre-rotate's state value with no other flag bit); the oracle got the sums, a randomized init image and random flag bits
     for them, and they are caught now. The table is in 7d.
   - Replay tests/host/combat_enter_replay.cpp [run]: **36 enters of nine takes, 0 mismatches of its checks**: the built mover (Construct + Init, with
     the pointers, handles, frame matrix and place read from the take's image) against the image before each take's first enter: 2246 of 2246 bytes on
     three takes, 2235 on six (the last target and its clock are already set there); the words the enter leaves; the frame matrix as the angles'
     rotation within 2e-6 (bit for bit on 10: the exe reads it back from the actor's transform); no byte outside the write set.
2. **The host object** [run offline]: gta/plugin/src/msm2host/combat_camera_host.h (`HostCombatCamera`, `CombatMoverInputs`), the switch
   `msm2host::g_combatCamera` (off) and the ctl command `combat_camera [0|1]`. What it does each frame, every STAND-IN and every **[ours]** answer: 7e.
   After the lead's note it runs on round sixteen's ports (`FillSources`, the rules with `ShapeFacts`: the shape test and the close mode by the port,
   PivotHeightLimiting from the loader).
   - **Different from the brief, with the reason**: (a) the switch is a global like g_focusFull, not `Traversal::setCombatCamera`: Host::restart makes
     a new traversal, so a per-traversal switch needs a method on Host (host.h is not on my list) and the ctl's own pattern is a global; (b) the host is
     header only (a new .cpp would have to be listed in engine/CMakeLists.txt and three test lists); (c) host.cpp is not touched.
   - Host test tests/host/combat_camera_host.cpp [run]: 11 checks pass (7e has the numbers). **Host mutants** [run; each a build of the traversal and
     the test]: 16: 9 caught, **7 not seen by the test** (the blender frozen after the enter, the enter's snap left out, the blend's type, a fall ignored, and three that empty the source list: with two peds the default rule gives 5 m with or without them). 7e says what a script would need to see them.
   - A first run showed the combat camera frozen behind the hero: the mover's config pointer was 0 and the solve returns at once without one. It is
     the address of the host's config now (the mover's functions only test it).
   - The plugin: ported.cpp passes the mingw compiler's syntax check with the last headcheck's flags [run]; the plugin itself is not built here.

**Edits outside my own files** (all named in the brief): gta/plugin/src/msm2host/traversal.h (g_combatCamera, Output::combatCamera: 4 lines),
gta/plugin/src/main.cpp (the ctl command: 5 lines after `focus_full`), gta/plugin/src/msm2host/ported.cpp (the include; the constructor's
make_unique; `combatCam_->reset()` at the traversal's enter; in cameraFrame the two angles before the follow camera's frame, four lines round
`camera_.systemUpdate` and `lensFov` in the two lines that read the view's lens; the new method combatCameraFrame with the stand-ins; three members;
Output::combatCamera's line: nothing in step's melee or impact lines), port/camera/CMakeLists.txt, tests/camera/CMakeLists.txt,
tests/host/CMakeLists.txt (appended; combat_selection_replay's include path got volumes/runtime because combat_camera_host.h now includes traversal.h).

**Not done**: 0x105ba80's replay on dev/selection-1 and the selection's searched inputs read (step 1: not started; the take is untouched); the two
request functions as ports (step 3: their blend times are constants in the host, read in the listing, no oracle); an enter replayed whole; the
blender's constructor; FollowCameraMover's init and frame on the combat mover; the camera actor's five components; the main target's place 0x9952d0;
the puts from moves (no move's own camera context in the host); nothing live.

**Ours / inferred**: every [ours] of 7e. Inferred: the node's vf20 is its rotation (FrameStart turns +0x106c by it; its reader is not read); the
blend node's ease words as HostCamera::push has them; that a zeroed blender with +0x7c set starts as the exe's (the host's blended context after the
enter is the install's Ground context: lens 50.5 deg vertical, 5 m: plausible, not compared with a take).

**Take asked for** (not blocking): for an enter replayed whole, ccm_enter needs the request and the camera left: I did not add hooks this round (7f
names the dumps); dev/selection-1 is still unused.

**Tests run on the final tree** [run]: combat_enter_oracle, combat_enter_replay, combat_camera_host, combat_selection_oracle, combat_selection_replay, and round sixteen's and the follow camera's that the host leans on: combat_camera_oracle, combat_camera_rules_oracle, combat_camera_sources_oracle, combat_camera_replay, combat_context_blender_replay, camera_activate_oracle, camera_blend_oracle; and two host tests through ported.cpp with the switch off: webthrow_host, webwhip_host: 14 of 14 pass.
Scratch (data/scratch/claude-camhost) is deleted.


## Lead review of round two (claude, 2026-10-13)

Cherry-picked on main 0aca38e73 (on top of claude-audio-combat's rounds six and seven) in data/worktrees/claude-phase1; no conflict;
whole tree built; the plugin's cross build passes.
- [run] combat_enter_oracle, combat_enter_replay, combat_camera_host, the selection's two, the camera's five, camera_activate_oracle,
  camera_blend_oracle, webthrow_host, webwhip_host and six neighbours: 20 of 20 pass.
- Lead mutant: the init's distance gain -2 for -3 (port/camera/combat_enter.cpp): combat_enter_oracle fails; combat_enter_replay and
  combat_camera_host pass with it. Restored.
- With the switch OFF (the default) nothing changes live: the whole of a7-* (the other round's live lines) ran on this stack, and
  cam-off-20261013 has the follow camera 4.56 m from the hero, 1.97 m above his root, lens 34 to 39 deg.
- **With the switch ON the picture is wrong: NOT ready, the switch stays off.** `gtactl.py combat_camera 1`, then cam-two-20261013-091731
  (`--peds 2 --presses 4 --gap 0.6 --dist 2 --tail 7`): no fatal line, the fight itself as always (dead at 0.92 and 1.67 s), but the
  rendered camera sits at ground level about 1 m from Trevor looking at his foot for the whole run, with a grey band over the lower
  third of the picture (contact sheet looked at). combat.csv: GTA's camera (cam_x..z) = (195.33, -932.42, 29.98) with the hero at
  (195.00, -933.00, 30.68): 0.97 m away, 0.70 m BELOW his root, from row 1 to the end; lens 39.4 -> 34.3 -> 39.4 (never the 50.5 the
  rig has); the largest step 0.255 m (row 190). The host's own camera columns (hcam_x..z) in the same rows read (197.16, -929.24,
  32.09): 4.5 m away and 1.4 m above, a sensible place. So what the host computes and what is given to GTA part ways when the combat
  camera is shown: the rig checks Output::camera, the plugin applies something else (or the same through another convention).
- The enemy list's rule (every living ped within 50 m, fighting or not, so the camera would come on in any street): to be changed to
  the fighters (the user: "in combat should only begin once fight begins") in the next round, before anything is shown.
- Next (fresh worker): find the plugin's path from Output::camera to GTA's camera natives and why the combat camera's goes wrong there
  (the numbers above), weigh only fighting peds, then the two request functions, the selection's replay on dev/selection-1.

## Round three (2026-10-13): why the first live look was wrong; the fix; (the rest of the round is added below as it is done)

**Asked**: (1) find offline why the shown combat camera sat at Trevor's feet, write the check that fails on main, fix; (2) only fighters count;
(3) the first seconds on the rig; (4) the two request functions, then 0x105ba80's replay.

### Item 1: the cause, the check, the fix

**The cause [run on the rig, with the session's numbers beside it]**: the plugin applies Output::camera as it should; **the host's own combat camera was
wrong, because the context blender never got a base context**. The blender's base context step (0x9d1e80, ported) puts Ground on when the hero's
WAMUserStateFlags have kOnGround (it asks 0xfb94e0 with 2, 8, 0x400, 0x200: docs/re/wam-user.md has the enum; HeroPointerCache +0x1f0 is the
HeroWAMUser). Round two answered flag 2 with ported.cpp's `grounded_`, which is the traversal-only mode's "settled, hand back to GTA" (Output::grounded):
never set in Phase 1 and never in the rig. So the base context stayed None and the mover read an empty blended context: no BasePivot offset (the pivot at
the hero's feet), no CollisionSourceHeight (the boom starts on the ground), no FOV (the lens stays the follow camera's), distance 5 m by the default rule.
In the game the collision stand-in's 0.2 m sphere then starts in the ground and GtaWorld's sphere cast stops it at once: the scale's floor 0.05 x 5 m =
0.25 m. Three things hid it offline: the rig's floor let a sphere that starts in it through (so the boom kept its 5 m); the test looked at nothing
relative to the hero in height; and round two's numbers in 7e ("5 m behind at 1.3 m, lens 50.5") were of the test's first version, where the peds were
there at frame 0 and the base context step's other branch (the hero off the ground within 0.2 s of the mover's zero clock) put **Air** on; with the peds
at frame 20 nothing was put on and the numbers were not looked at again.
- **Two readings of the live review that were not so**: `hcam_*` is Output::cameraFollow (the follow camera before the effects: it kept running
  underneath), not the combat camera; and the csv's column `combat` is Output::combatState (the CombatTracker's +0x48: 1 out of combat, 2 in), not
  Output::combatCamera, which no column had. What the plugin gave GTA is in `host_cam_x .. host_cam_fov` (columns 87 .. 93), and `cam_*` is that one
  frame later. The csv has a last column `combat_camera` (131) now.

| | camera to the hero's root | camera against his root | boom | lens (vertical) |
|---|---|---|---|---|
| the session cam-two-20261013-091731 (rows 24 .. 624) | 0.97 m | 0.94 m below (0.06 m above his feet) | 0.25 m | 39.43, the follow camera's |
| the rig on main's code with the solid floor [run] | 1.03 m | 1.00 m below (at his feet) | 0.25 m | 39.43, the follow camera's |
| the rig after the fix [run] | 5.00 m | 0.12 m above (1.30 m over the floor; the rig's camera is level, the session's 13 deg down) | 5.00 m | 50.53 (ContextGround's FOV 80) |

**The fix**
- ported.cpp `combatCameraFrame`: the blender's four flags are the hosted HeroWAMUser's kOnGround and kNearGround (`msm2::wamuser::HasFlags` on
  `wam_->user()`; its location pass runs every frame in step) and the macro bits 19 and 20 for kPerch and kBeam (HeroMacroState's vf10 0xf1b350 gives
  the user those; the host's user is not handed them); the velocity's y is the mover's GetVelocity as the user's location pass asks it (vf16's argument
  at this caller is not read: [inferred]). `CombatCameraIn::grounded` is gone (onGround, nearGround, perch, beam, moverVelocityY).
- **[ours]** the built blender names Ground as its base context with the "again" byte set (was: a zeroed image with only the byte): the first update puts
  Ground on whatever the flags say. The exe's constructor 0x9c4d20 [read: Hex-Rays] writes none of +0x70 .. +0x90, and the only writers of +0x70 found by
  the Ground hash's places in the image are 0x9d1e80 itself: MSM2's blender starts with None too and gets Ground from its first update on the ground. Here
  the hand-over's first frames have the hero off the ground (the rig: no kOnGround for the first frames; step runs none of the hero's components on a
  ground hand-over's own frame), and a blender entered then stayed None until Ground cut in half a second later (a 1.34 m step in one frame on the rig).
- **[ours]** the clock the combat camera is given is the traversal's plus ten minutes: a built mover's and blender's clocks are 0 and MSM2's code takes
  that as long ago (0.5 s for the base context, 0.2 s for the main target's stamp); the traversal's clock starts at 0 with every hand-over.
- **The seam**: `gtaCamera(camera, fov)` in coords.h (`GtaCamera`: SET_CAM_COORD's place, SET_CAM_ROT's angles, SET_CAM_FOV's lens). Host::step sets the
  script camera from it, the log's host_cam_* columns print it and the host test checks it. No change of behaviour.

**The check that fails on main** (tests/host/combat_camera_host.cpp, through `gtaCamera`; the rig's floor stops a sphere that starts in it:
`PedWorld::solidFloor`, off for every other test): GTA's camera is 4 to 8 m from the hero's root on every frame, above his root and at least 0.5 m over
the floor, the hero ahead of it along the view GTA builds from the angles it is handed, and the lens while the combat camera is the view is
ContextGround's 80 degrees across (50.53 vertical). The run with the switch on is made twice: the peds there from frame 20 (the session's case: they came
after the hand-over) and from the hand-over's own frame. On main's behaviour (the old wiring, the old image, the clock from zero) [run]: **6 of 20 checks
fail** (0.96 m at the nearest; 1.00 m below his root, 0.18 m over the floor; 0.08 m ahead; lens 39.43; the hero out of the frustum on 461 of 461 frames; a
step above the limit at the blend back), all in the run with the peds from frame 20: with the peds there at frame 0 main's code passes, by the accident
above (Air put on in the first 0.2 s). After the fix: 20 of 20 pass.

**Host mutants** [run; each a build and the test], 9: **6 caught**: base-not-preset (2 checks, the run with the peds from frame 0: Ground cuts in at
frame 30, a 1.34 m step), base-not-again (11: the live picture in both runs), perch-always (2: the camera at his root's height), lens-across (the lens
handed over in MSM2's horizontal degrees: 2), place-not-turned (toGta left out: 6), angles-swapped (2). **3 not seen**: ground-flag-handback
(`grounded_` again) and clock-from-zero: since the built blender names Ground, the flags and the clock only show when the base context changes, and the
script has no fight in the air (kInAir with a main target puts Air on; a jump alone keeps Ground: tried, the lens stays 50.53); floor-lets-through (the
rig's floor as before: it only shows with a pivot on the ground, which is main's behaviour above).

**Lines touched outside my own files** (item 1): gta/plugin/src/msm2host/coords.h (GtaCamera and gtaCamera, 11 lines at the end);
gta/plugin/src/msm2host/host.cpp (Host::step's four camera natives take gtaCamera's answer: 5 lines for 5); gta/plugin/src/main.cpp (logTick's cameraRow
from gtaCamera: 3 lines for 5; the csv's header, format and argument: the last column `combat_camera`); tests/host/ped_world.h (`solidFloor`, 2 lines).
ported.cpp: only inside combatCameraFrame (the clock, the four flags, the velocity). The mingw compiler's syntax check with the last headcheck's flags
passes on ported.cpp, host.cpp and main.cpp [run]; the plugin is not built here.

### Round three, stopped early (the lead's stop: the workers were cut; item 1 is done and committed, item 2 is half done and NOT committed, items 3 and 4 are not started)

**The wrong live picture: what is known** (all of it in "Item 1" above; in short)
- The path [read, and run on the rig]: HostCombatCamera::frame -> CombatCameraOut::view / fov -> ported.cpp cameraFrame (`cam_`, then the hit effects and the
  shakes, `viewFov_`) -> Output::camera / Output::cameraFov (verticalFov) -> Host::step: toGta of the matrix's rows, camRotation, SET_CAM_COORD /
  SET_CAM_ROT (order 2) / SET_CAM_FOV. The csv: `host_cam_*` (87 .. 93) is that same Output::camera, `cam_*` (38 .. 44) is GTA's rendered camera one frame
  later, `hcam_*` (70 .. 74) is Output::cameraFollow.
- Ruled out [run]: the apply code (the session's host_cam_* equals cam_* a row later; the rig's check through the same function passes), the axes, the
  lens conversion, a look-at or an offset field, the blend node's weight. `hcam_*` was not the combat camera, and column 110 `combat` is not its flag.
- The cause [run: main's behaviour on the rig gives the session's numbers, 1.03 m / 1.00 m below / 0.25 m boom / lens 39.43 against 0.97 / 0.94 / 0.25 /
  39.43]: the blender had no base context, because its flag 2 was `grounded_`. **Not confirmed live**: the fix has only run on the rig. What confirms it:
  the live lines below, with host_cam about 5 m behind and 1.2 .. 1.5 m above his root and host_cam_fov 50.53.

**Committed** (on main 0bcdf744c after the rebase the lead asked for; the tree builds; `kTurned` is combat_camera.h's): 2913462eb (the fix, the seam, the
check, the csv column) and 4b38d6763 (the log). Tests run on that tree after the rebase [run]: combat_camera_host, combat_enter_oracle,
combat_enter_replay, combat_selection_oracle, combat_selection_replay, combat_context_blender_replay, camera_activate_oracle, camera_blend_oracle,
webthrow_host, webwhip_host: 10 of 10. Before the rebase, on the same code: those and combat_camera_oracle, combat_camera_rules_oracle,
combat_camera_sources_oracle, combat_camera_replay, jump_to_air_host, hit_audio_host, enemy_host, into_collision_host, finisher_press_host,
takedown_press_host, airfire_host: 21 of 21. **Not rerun after the rebase**: those eleven. camera_host was not run (the follow camera's path is not
touched). The plugin is not cross-built here (the mingw syntax check passes on ported.cpp, host.cpp, main.cpp).

**Half done, uncommitted in the worktree data/worktrees/claude-camhost (`git diff`: four files)**: item 2, only fighters count.
- gta/plugin/src/msm2host/ported.cpp, combatCameraFrame: **[ours]** the manager's enemy list is `fight`: World::enemies' peds with
  `WorldEnemy::fighting`, and the peds of the melee move the hero is in (`synced_.guests()` while the synced move runs, else `air_.meleeGuests()`). The
  weigh (`in.enemies`), the sources, MainTarget and Place read that list only. combat_camera_host.h: one comment.
- What `fighting` is on the host [read: GtaWorld::enemies, world.cpp]: a ped enters with GTA's combat AI on the player (IS_PED_IN_COMBAT), or from the
  frame the hero's hit lands on it (hitPed -> struck_) while it is listed and not fleeing, or as a cop / swat / army ped while the wanted level is above 0.
  It leaves at GTA's death (a ped his hit killed: when its MSM2 reaction hands it back and GTA's death comes), out of 50 m, when it flees, when GTA's
  combat on him ends, when the wanted level is gone. The rig had no such thing (PedWorld::enemies gave fighting = false for all).
- tests/host/ped_world.h: `Ped::fighting` (a test sets it) and `PedWorld::struckFight` (off: a struck ped fights, as GtaWorld). tests/host/
  combat_camera_host.cpp: the peds of the runs fight (Run's fourth argument) and one new check, "peds that are not in the fight: no combat camera".
- **Its state [run once]: builds; the new check passes (0 frames shown); 20 of 21 pass and ONE FAILS**: "no step of the camera's position above the
  follow camera's own (0.0942 m at frame 732, limit 0.0942)": the largest step moved from frame 731 to 732 and is a hair above the follow run's. With the
  peds fighting the CombatTracker is in combat in both runs and the hero's run differs by a frame between them; not looked into. **Not written**: the
  test "from his first hit it comes on" (a ped at 1.6 m, X at frame 60 as combat_events_host does, `struckFight` on: the camera asked for between the
  move's start and the hit's frame, kept until 4 s after the ped's reaction ends).

**The exact next step**: (1) the lead's live look at item 1 (below); (2) item 2: find why the step at frame 732 is above the follow run's (print both
runs' steps at 729 .. 734; if it is the combat state's run and not the camera, compare within a tolerance of 1e-4 m or take the limit from a run with the
same combat state), write the first-hit test, host mutants (the rule left out; guests left out), commit; (3) the lead's note of this round: `TargetPlace`
(0x9952d0, on main) in place of the `Place` stand-in: it needs the bot's knock up velocity, rise and gravity from HostEnemies (no accessor on MeleeGuests
yet: one is needed in enemy.h / enemy.cpp, another worker's files) and a predict::PredictEnv (a flung ped is GTA's ragdoll here: its own place);
`FrameBatch` (0x9914d0) for the frame's entry; `Turn` stays the stand-in for FrameA / FrameB; (4) item 3 (the first seconds: the enter's continuity, a
wall, an enemy behind): not started. One thing seen for it: the collision stand-in `Free` drops the boom at once to the hit (floor 0.05), so a wall
inside the boom is a cut of the camera's place; (5) item 4: not started.

**Live lines for item 1** (the enemy rule on the committed tree is still every living ped in range):
`gtactl.py combat_camera 1`, then `combat_check.py --peds 2 --presses 4 --gap 0.6 --dist 2 --tail 7`. Expected: from the frame the peds are there
`combat_camera` (the csv's last column, 131) is 1 for about 120 rows (2.0 s) while the camera eases from the follow camera to about 5 m behind Trevor,
then 2; while 2 and standing host_cam_fov is 50.53 (the hit effects pull it down during hits), host_cam_z - z is 0.3 + 5 sin(the camera's pitch down)
(+1.45 at 13 deg, +1.17 at 10), the flat distance 5 cos(pitch) (4.9 m); it turns only with the stick. With no living ped within about 24 m:
`combat_camera` 0 four seconds later and host_cam back on hcam in 0.75 s (45 rows), the lens back to 39.4.
Scratch (data/scratch/claude-camhost) is deleted.

## Lead review of round three, item 1 (claude, 2026-10-13)

The round was stopped early on the user's word (workers cut to two, both Sonnet 5.5). Its three commits cherry-picked on main
0bcdf744c in data/worktrees/claude-phase1; whole tree built; the plugin's cross build passes (gta.sh reload).
- [run] combat_camera_host (20 checks), the enter's and the selection's tests, combat_camera_replay, camera_activate_oracle,
  camera_blend_oracle, webthrow_host, webwhip_host, jump_to_air_host, hit_audio_host, enemy_host, into_collision_host, the press
  tests, airfire_host: 17 of 17 pass.
- **Live, the fix holds** (`gtactl.py combat_camera 1`; cam3-two-20261013-095110, `--peds 2 --presses 4 --gap 0.6 --dist 2 --tail
  7`): `combat_camera` reads 2 on all 613 rows (the peds are there before the recording starts, and the 4 s after the last ped's
  reaction did not run out within the tail); host_cam is 4.75 to 4.93 m from the hero on the flat and +1.87 m above his root early,
  +1.18 m from row 226; host_cam_fov 50.5 at rest, 46.7 to 49.7 through the hits; the largest one-row step 0.308 m (row 195), on rows
  where the hero himself moves 0.41 to 0.55 m a row (the second attack's lunge). Contact sheet: the fight seen from behind and above,
  both fighters in the picture, no ground-level view, no grey band. My reading of hcam_* and of column 110 in the round two review was
  wrong, as the worker says (hcam is the follow camera underneath; `combat` is the combat tracker's state).
- The switch stays off: the list is still every living ped in range. The worker's fighters-only rule is written and NOT committed
  (four dirty files in data/worktrees/claude-camhost: ported.cpp, combat_camera_host.h, tests/host/ped_world.h,
  tests/host/combat_camera_host.cpp; one of its 21 checks fails by a hair: the largest step 0.0942 m against a limit of 0.0942).
- Shown to the user as work in progress: ~/Desktop/trevorswing-feedback/wip/fight_camera_first_version__gta_only.mp4.

## Round four (Sonnet): the fighters-only rule

**Done**: item 2 of round three, finished from the previous worker's uncommitted diff (rebased on main 3578fe922 without a conflict). Commits de290c2ae (the
rule and the rig) and 39755b1b8 (the test).

**The rule [ours]** (the user, 2026-10-06: "in combat should only begin once fight begins"; ported.cpp `combatCameraFrame`, `fight`). The camera manager's
enemy list (+0x1320) is no longer every living human ped within 50 m (`World::enemies`) but:
- **who enters**: a ped of `World::enemies` with `WorldEnemy::fighting` (GtaWorld::enemies, world.cpp: GTA's combat AI is on the hero; or the frame the hero's hit
  lands on it while it is listed and does not flee; or a cop / swat / army ped while the wanted level is above 0), and the guests of the melee move the hero
  is in (`synced_.guests()` while the synced move runs, else `air_.meleeGuests()`): so the list has them **from the swing's first frame**, 0.37 s before its hit lands.
- **who leaves**: when `fighting` ends (GTA's death, out of 50 m, flees, GTA's combat on him ends, the wanted level is gone) and, for a guest, when the move ends.
  A ped he knocked out stays until its MSM2 reaction ends and GTA's death takes it off the list.
- The weigh (`in.enemies`), the sources, `MainTarget` and `Place` read that list only.

**Frame 732 (the failing check) [run]**: the previous worker's guess (the hero's run shifts by a frame between the two runs because of the combat state) was
**wrong**. The hero's motion is identical in the switch-off and switch-on runs on every frame (same position, same step 0.094167076 m up to frame 732 and
0.094166890 m from 733, state `run`, combat state 2 in both). The camera steps (m) of the two runs, equal to 9 digits but at one frame:

| frame | follow camera (off) | combat camera (on) |
|---|---|---|
| 730 | 0.094177015 | 0.094177015 |
| 731 | 0.094178870 | 0.094178870 |
| 732 | 0.094180532 | 0.094181620 |
| 733 | 0.094175965 | 0.094175965 |
| 734 | 0.094173506 | 0.094173506 |

At frame 732 the combat camera's step is 1.09e-6 m larger (a thousandth of a millimetre), and 732 is the follow camera's own peak. The lead's call: two cameras
at different places, a step is the difference of two positions each the end of a chain of float operations (one float step at 3 m is 2.4e-7 m), so a few float steps of
difference are expected. **The comparison now allows `kStepSlackMove` = 1e-5 m and `kStepSlackTurn` = 1e-4 deg** (three checks: the run with the peds from frame 20, the
aim and the run with the peds from frame 0), and each check's line prints how much of it is used (here 1.09e-06 m of 1e-05). I did not prove that the 1.09e-6 is pure
rounding (it is more than one ulp of the camera's z); it is the lead's judgement.

**The new test "from his first hit it comes on"**: two peds (ids 7 and 8: id 1 is the hero's in the melee manager, and a ped of id 1 threw "a synced move's target
that is no ped") not in a fight, the near one 1.6 m ahead, the one-hit rule off, `PedWorld::struckFight` on; X at frame 90. Checks: no combat camera before the swing
(the swing, state melee_synced, starts at frame 93); the camera is asked for on the swing's first frame (93) and before the hit lands (frame 115); it blends in over 119
frames and is never off afterwards. **This differs from the brief's wording** ("no combat camera before the hit lands"): the code the previous worker wrote, which I kept,
asks for it at the swing's start, because the melee move's guests count. The user's sentence is about the fight beginning; the swing at a ped is the hit's start, 0.37 s
earlier. If the lead wants it on only from the hit's frame, drop `synced_.guests()` / `air_.meleeGuests()` from the list (and the new test then expects frame 116).

**Mutants** [run; each a build and the test]:
- (a) every ped counts again (`fight.push_back(e)` unconditionally): **caught, 3 checks fail** ("peds standing by ...: 93 frames before his swing", "asked for at frame
  0", "peds that are not in the fight: 819 frames shown").
- (b) the melee move's guests left out (`if (e.fighting)`): **caught, 1 check fails** ("asked for at frame 116, the swing starts at 93 and the hit lands at 115").
- (c) a 2 cm jump of the combat camera's x for one frame (frame 419, hero standing): **not caught** (passes). The checks cannot see it: the step limit is the follow
  camera's largest step in the script (9.4 cm, while the hero runs), a jump out and back is two equal steps, so the "no cut" check (3 times the larger neighbour) passes
  too. The same 2 cm at frame 719 (while the camera moves 9.3 cm per frame): caught (0.0983 m against the limit 0.0942). And the tolerance is tight: 0.5 mm added to z at frame 732
  (the peak): caught (0.0947, 4.96e-04 m over of the 1e-05 allowed). **A small jump while the hero stands is a hole of the test**, old and not new; a check on the
  second difference of the position would close it (not done: outside the brief).

**The hole closed (a later step of the round)**: a check on the change of the camera's step, the second difference of its position as vectors (`Jerk`; the aim the same on
the forward axis, in degrees). Largest values [run]: the follow run 0.012014 m at frame 29 (the hero starts to run) and 0.1347776 deg at frame 150 (the stick); the combat run
0.011762 m at frame 210 (the stick stops) and 0.1347776 deg at frame 150: the combat run is below the follow run on position everywhere, the blends included (0.0108 m at
frame 21, the blend's second frame), so nothing is left out and the position has no slack; the aim is equal in both runs to 7 digits (the same stick turn), so it takes
kStepSlackTurn (1e-4 deg, about 7 times the 4 ulp of a second difference). Mutant (c) again, 2 cm on x at frame 419 with the hero standing: **caught** (0.040000 m at frame 420,
limit 0.012014). 5 mm: **not caught** (its out and back is 0.01 m, under the follow run's 0.012 m from the start of the run); to see that a check would have to compare against
the standing frames' own value, not done.

**Tests run on the final tree** [run]: combat_camera_host, combat_enter_oracle, combat_enter_replay, combat_selection_oracle, combat_selection_replay,
combat_camera_replay, camera_activate_oracle, camera_blend_oracle, webthrow_host, webwhip_host, jump_to_air_host, hit_audio_host, enemy_host, into_collision_host,
finisher_press_host, takedown_press_host, airfire_host: 17 of 17 pass. combat_camera_host: 26 checks, all ok (21 before, +3 of the first-hit scenario, +2 of the step's change).

**Not sure of / not done**: whether the guests rule (on from the swing) is what the user means; the 1.09e-6 is called rounding, not proven; the live behaviour (the list in
a real street, the cops rule, the flee rule) was not run (no game); items 3 and 4 of round three are not started.
Scratch (data/scratch/claude-camhost) is deleted.

## Lead review of round four (claude, 2026-10-13)

The first Sonnet 5.5 round (the user's rule since today: two workers, both Sonnet). Five commits cherry-picked on main 3578fe922 in
data/worktrees/claude-phase1; whole tree built; the plugin's cross build passes (gta.sh reload).
- The worker stopped twice where the brief said to and asked: (1) the hair-over step check: the hero's motion identical in both runs,
  the cameras' steps equal to 9 digits on every frame but 732 (1.09e-6 m apart): my call, a named slack of 1e-5 m / 1e-4 deg with the
  numbers in the comment; (2) the camera on from the swing's first frame (22 frames before the hit lands) where my brief had said
  "from the hit": accepted, a swing at a ped is the fight beginning.
- [run] combat_camera_host (26 checks) and sixteen neighbours: 17 of 17 pass. Diff read whole: ported.cpp's list of the fight
  (`WorldEnemy::fighting` or a guest of the hero's melee move), the header's comment, the rig's `struckFight`, the test.
- Lead mutant: the ground move's guests not counted (only the air melee's): "his first hit brings it on: asked for at frame 116, the
  swing starts at 93 and the hit lands at 115" fails. Restored. The worker's own: every ped counting again fails three checks; a 2 cm
  one-frame jump while the hero stands now fails the new second-difference check (0.040 m against the follow run's 0.012 m); a 5 mm
  one does not (its out and back is 0.010 m, under the follow run's own largest, which is the start of a run): a known hole.
- **Live** (`gtactl.py combat_camera 1`), no fatal line:
  - cam4-stand-20261013-101205 (`--peds 2 --presses 0 --dist 2 --tail 4`): two peds 2 m away, nobody fighting: `combat_camera` never 1
    or 2 on 268 rows.
  - cam4-fight-20261013-101218 (`--peds 2 --presses 2 --gap 0.8 --dist 2 --tail 9`): off for the 28 idle rows, 1 from row 29 (the
    swing's first) for 119 rows, 2 for 230 rows, off again from row 378 (the peds dead at 1.10 and 1.94 s; their reactions' end plus
    4 s), back on the follow camera's place by row 430. Flat distance 4.43 -> 4.94 -> 4.42 m, lens 39.4 -> 50.5 -> 39.4, height over
    his root +1.06 to +1.10 m throughout. The largest one-row step of the camera 0.059 m (row 51, the hero stepping 0.095 m); the
    steps at the three switches 0.005, 0.000, 0.000 m.
- The switch stays OFF by default: the camera does not yet turn by itself to frame enemies (FollowCameraMover's FrameA / FrameB on
  the combat mover are not ported: the `Turn` stand-in), a wall inside the boom pulls it in at once (the collision stand-in), and the
  user has not seen it beyond the work-in-progress clip.
