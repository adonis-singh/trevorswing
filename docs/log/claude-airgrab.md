# claude-airgrab (2026-10-22): the grab's web lines on the target, the pull of a far vehicle, the air throw

Branch claude-airgrab on main 43e15e601. The user's notes (docs/feedback/2026-10-13-play-session.md, 2026-10-15 and 2026-10-22), verbatim:
"the webs attached to the ground, not to the subject. this also happens when I'm very close to the target, it attaches web to the ground next to them, not on them but it still
does the whole swing and looks weird"; "he also looks like he's standing midair. see if theres a more appropriate msm animation to use here thats more like throwing someone midair?
ik he can do this with fire hydrants and boxes and stuff in places"; "for heli, it coming closer is way too boring and same-y. you put a web on it and it just moves in a straight line
towards trevor at like 10 meters per second or whaetever, it feels bad."
Tags: [run] ran in a test or the game, [read] read in code or the install, [ours] our rule (MSM2 has no original). No port/ file changed (no oracle needed).

## Task 3: the webs end on the grabbed thing (cherry-picked from claude-weblineend, which stopped half way)

Cherry-picked onto this branch, in order (not merged): d41e713a6 (the pedrig rig with the web drawer's assets), 7fbe877bb (grab_check: where each line ends), 011249144 (the fix), f7cae55e3 +
8fd5fbdcd (the rig's cases), cf4ca24e6 / 194b4a76e (grab_check options). Skipped: 8acd590e4 "TEMP: before behaviour for an A/B" and its revert a2c787e42 (net zero). The branch had no log; what
its commits say [read]:
- Cause: a rope to an entity (a web line fire's, the throw's, a melee move's: flag f984 1) asks MSM2's collision for hits on that entity alone (the query's entity list, flag1,
  port/webline/cone.cpp EndConeQuery), but the host's World has the map and the vehicle boxes and no geometry of a ped, and its sweep ran through the ped's centre and 2 m past it. A line
  pointing steeply down (a ped within about 2 m, or the hero above it: the grab from the air) met the ground; the end was captured there with no entity and stayed on the ground while the
  ped was swung round.
- Fix (webropes.cpp onTarget, ported.cpp grabbedVehicle) [ours]: such a query answers the vehicle the throw holds (GtaWorld boxes), else MSM2's miss ("keep the target point", the end cone's
  state 3), which leaves the end on the line's own point on the entity: a ped's bounds centre (right hand's line) or its neck (left hand's), a vehicle's origin, following it.
- A line blocked by a wall: there is none to block. MSM2's own ranged pick (rangedtarget.cpp IssueSweep / IssueRay) offers no ped behind a wall, so no grab and no line starts; the lines
  themselves cannot be stopped by a wall (their end queries are entity-only). weblineend_host's last case is that.
Offline [run] (tests/host/weblineend_host.cpp, ped_world rig with the web drawer's assets so the ropes cast their end queries as in GTA): Y held at an unarmed ped 1.0 / 1.5 / 2 / 3 / 5 / 10 m
ahead; a wall 0.4 m behind it at 0.8 / 1.5 / 4 m; free fall ~4 / 10 / 25 m up (ped 1 .. 1.6 times that far ahead); a tap (the strike) 1 / 2 / 5 m, aware and unaware: every line, held or let go, ends
within the body (0.3 m), the held ones on the bounds centre and the neck within 0.2 m, none on the floor away from the body, none lost, two lines at once and one a hand. 
Mutant (the entity-only answer off: `onTarget` returns the world's hit): 20 FAIL (lines end 3.5 .. 49 m from the ped). All 7 web rigs pass on the branch.

## Task 2: the pull of a far vehicle (whipcarry.h; ours)

Before [read, run in tests/host/webthrow_host on claude-grab's build]: one straight line from where the thing was to the circle, a smoothstep over the state's yank duration plus 1/120 s a metre past
20 m (at most +0.9 s): helicopter 30 up / 30 ahead 0.65 s, 60 / 60 1.02 s, 100 / 120 1.47 s; the largest step 1.08 / 1.66 / 2.33 m a frame (65 / 100 / 140 m/s), speed 6u(1-u) times the mean: one
hump, peak in the middle; the distance to him only shrinks; no reaction of the thing at all (the world gave it a velocity and a turn about up). The play-session note: a straight line at a steady
pace.
Design now (whipcarry.h vehiclePull / hermite / react / strain; webwhip.cpp carryStep; world: carryLean; the camera: HostWebWhipHooks::shake):
- Time: gap = its distance to its circle; at most 20 m the state's yank duration as before, else 0.40 s + gap / 200 m/s, between 0.45 and 1.1 s: 40 m 0.60, 80 m 0.80, 120 m 1.0 s.
- Path: in the hero's frame (distance r, height y, bearing a), over u = 0 .. 1: the height drops with a cubic Hermite whose slope at the start is 2.5 mean speeds (the jerk), the reel-in r with
  slope 1.5, so the thing falls faster than it is reeled in and bows below the chord; and it sweeps round him through 0.011 rad a metre of gap (at most 0.9 rad) in the circle's sense, arriving where
  the circle goes on (the carry begins at the bearing the pull ends on). The speed is highest at the jerk and falls to nothing at the circle: no constant segment, no straight line. A person's pull is unchanged.
- Reaction [ours]: its top leans toward him as a damped oscillation (0.5 rad a helicopter, 0.8 a car, 2.2 Hz, e^-3t), a helicopter's tail swings (4 rad/s at the jerk, same damping), a car also tumbles
  1.25 turns end over end during the pull; before the jerk the line strains it: a 7 Hz tremor growing from 0.02 to 0.10 rad (0.05 a car) over 1.2 s of the hold (the state's own line and prepare
  phases, 1.4 s from the press). CrossGame::carryLean adds an angular velocity about up x toward to carryMove's turn. Camera: camerashake_meleeimpact heavy (the existing MSM2 config, HostShakes) at the jerk, medium at the catch on the circle.
- A near car (10 m) keeps the state's duration (0.35 s from the jerk, 30 m/s at most); a car 50 m away: 0.57 s, at most 148 m/s (before about 0.7 s).
Rig [run] (webthrow_host test 7; per frame speed and place with `webthrow_host ... trace`):
| case (3-D distance) | jerk to arrival | fastest | off the chord | flattest 0.25 s (top over lowest speed) |
|---|---|---|---|---|
| helicopter 30 up / 30 ahead (42 m) | 0.52 s | 128 m/s (2.1 m a frame) | 2.7 m | 1.83 |
| 60 / 60 (85 m) | 0.73 s | 204 m/s (3.4 m a frame) | 7.0 m | 1.40 |
| 60 / 80 (100 m) | 0.82 s | 206 m/s | 9.6 m | 1.23 |
| 100 / 120 (156 m) | 1.07 s | 265 m/s (4.4 m a frame) | 15.8 m | 1.19 |
| car 50 m | 0.60 s | 109 m/s | 3.5 m | 1.16 |
| car 10 m | 0.32 s | 22 m/s | 0.6 m | 1.23 |
The speed per frame of the 60 / 80 case: 206 202 198 194 190 187 183 181 178 176 173 171 169 167 165 163 159 157 154 152 149 145 141 136 132 127 122 117 112 107 101 96 91 86 80 75 70 65 60 55 51 46 41 36 32 27 22 17 13 8
(a jerk at the start, then it slows into the circle). Checks: under a second for 60 .. 100 m, under 1.2 s from 156 m, no flat 0.25 s (ratio above 1.15), 15 % of the distance off the chord is not
required but 5 % is, the distance only shrinks, the lean tips toward him first, the strain grows before the jerk, the tail swings and the helicopter ends upright (< 0.3 rad), the car tumbles 1.25 turns.
Mutants [run]: pull as a person's: 3 FAIL (time); path as the old smoothstep line: 6 FAIL (flat, no bow); linear constant speed: 3 FAIL; no lean: 4 FAIL; no strain: 6 FAIL; no tumble: 2 FAIL.
Not offline: the real helicopter's flight model against the lean and the angular velocity each frame, the look of it (live below).

## Task 1: the air throw (webwhip.cpp kAir*; ours on MSM2's clips)

What MSM2 does [read]: HTM +0x270 (0x110dd50) requests a throwable in the air as HeroStateWebYankAndThrowDown (0xb240150; docs/re/web-yank.md "One state, three kinds of target"; not ported). Its processor's
setup 0x129c6e0 [IDA decompile] stores the class words +0x2d0 = WebYank_Intro_2H (0x47a89bf8, the line), +0x2d4 = WebSling_ThrowDown_Intro (0x367f6001) and +0x32c = WebSling_ThrowDown (0xee1c4784), the
fire of its bot side WebSling_ThrowDown_Fire (0xf48fd357). The install's clips behind them [run, anim/animset_nodes.py over the hero's animsets]: ThrowDown_Fire = aggro_airattack_sling_spiderman (12
frames at 30 fps, StartWebLineEvent kBothHands at 0.2 s), _Intro = aggro_airattack_sling_toss_intro_spiderman (7 frames, root 1.09 m forward), ThrowDown = aggro_airattack_sling_toss_spiderman (44 frames,
1.43 s, root 3.35 m forward and 0.46 m down; YankAndThrowAttachEvent 0.2 s, HeroEarlyThrowMarkerEvent 0.667 s, WebThrowEvent 0.833 s, AllowHeroTransition kFall 1.2 s). The bot's counterparts are in
the hunter's animset (aggro_airattack_sling_toss_thug, _intro_thug). The whip's own in-air classes (WebSling_Air_Spin_Yank_Whip / _Throw_Whip, aggro_inair_sling_*) belong to the weapon whip (kind 0x13,
the perk's InAirYankOverride) and release at 0.23 s: not used. The retargeted pose [run, Blender stick render, data/scratch/claude-airgrab/stage/sheet_throwdown_side.png]: the intro curls the body, the
throw clip arches it out long (body near horizontal, legs trailing, arms forward) and brings it back upright, ending crouched: legs tucked and swinging, not the ground whip's planted stance.
Before [read, run live in claude-grab]: the ground classes (WebSling_Spin_Yank / _Spin / _Throw: legs planted apart, upright) in the air, his height held by the hang.
Now [ours]: a web throw requested with the hero off the ground (WebWhipFrame::air = mover contactTime < 0, the whipHang_ test) and the bake holding both classes:
- HostWebWhip::request(cls) swaps the ground's yank (WebSling_Spin_Yank) and throw (WebSling_Spin_Throw) for ThrowDown_Intro and ThrowDown, and the vehicle's line (WebSling) for ThrowDown_Fire (when the
  bake has it); the state's other words are the ported state's.
- No spin phase: the request's data +0x7d bit 2, which the whip's request sets (the pull goes straight to the throw; the TM sets it for kind 0x13 only), set here for the air throw. The carry goes round him at
  least one turn (whipcarry.h minTurn) before the release at the throw clip's 0.83 s; the whip's flag brings the perk's rate scale into the clip's rate (+0x37c), put back to 1.
- The hang drops the clip's vertical root motion (ported.cpp hook move: 0.46 m down in the toss): the hero's height still holds through the move (8.554 .. 8.554 m).
- The carried ped plays its own counterparts (bake_classes.py ENEMY_CLASSES + WebSling_ThrowDown, _Intro) through enemy.cpp carryClass (MatchSourceAnim); without them in the bake it keeps React_Carry_Idle.
- Without the classes in the bake nothing changes: request() asks the SwingAnim (hasBakedClass) first.
Staged bake [run, 1.3 s each, anim/bake_classes.py bake_dicts over a staging dir: data/scratch/claude-airgrab/stage/anim]: trevorswing@airtoss0.ycd (37 KB: websling_throwdown_fire, _intro, websling_throwdown; rows
in stage/anim/graph/airtoss_clips.tsv) and trevorswing@airtossenemy0.ycd (16 KB; airtossenemy_clips.tsv); the rig's graph dir with them appended: data/scratch/claude-airgrab/stage/graph.
What the lead must do: nothing is needed for the shared bake to keep working (the code falls back). To get the air throw: run anim/bake_classes.py (peter) and `--actor hunter` (the two classes
are in the ported code's constants, so the ordinary bake picks them up; the enemy list names them), install the new trevorswing@class*, @enemy* dictionaries with anim/pack.py with GTA stopped, restart GTA.
Rig [run] (webstrike_host 1h, webthrow_host 6, against the staged graph dir; against data/anim/graph the same tests print SKIP and check the fallback): ground grab: classes 0x39908058 / 0x74e2cb33 /
0x5f20b9f2 as before (3 + 53 + 139 frames), none of the air's; air grab at 20 m: pull 10 frames, throw 65, none of the ground's, no spin, web_whip 90 frames (ground 208), the ped goes round him 1.37 turns, his
height holds; a vehicle from 30 / 60 m: line fire, pull and throw classes of the air's. Mutants [run]: air off: 1 FAIL; spin phase kept: 1 FAIL; clip's vertical motion kept: 3 FAIL (1.6 m of change);
no minimum turn: 1 FAIL (0.71 turns).

## Live [run] (one boot of this branch's plugin at HEAD 794500226 / the main build 2ae9fd275 for "before"; gta/harness/grab_check.py; sessions data/gta/sessions/before_* / after_*)

Lines (Task 3): ends_report now follows the ped the grab took (the bone csv names it; Legion Square is full of peds and the grab does not always take the one spawned).
- Roof, a ped 14 m past the edge (grab_check roof): before (main): web_line_fire 26 frames and ONE line; its far end during the line fire ended 24 .. 37 m from every ped (on the ground); only the
  rope that followed the ped later was on it. After: the lines are on the grabbed ped through web_line_fire, web_whip and the fall after the throw (0.31 / 0.77 / 0.67 m from the ped's body); in the
  first run two lines (rope 0 median 0.39 m, max 0.49 from the ped's origin, rope 1 median 0.88 m = its neck), in two later runs one line drawn (web_line_fire 26 frames as before). Seen in the 10 per second sheet
  (data/scratch/claude-airgrab/out/sheet_roof_grab_10fps.jpg): the thin web from his hand runs to the ped (a blue-shirted one) in the street, which comes up the line, goes round him and is thrown; the line
  follows it all the way. Not fixed / unexplained: the line fire of that scene is 26 frames in some runs and 50 in others, and then draws one line, not two (before: the same split).
- Close range on flat ground, 1 / 1.5 / 3 m [run, before and after]: no difference in the metric (lines within 0.7 .. 0.8 m of the body segment through the swing, before and after): the user's
  "attaches web to the ground next to them" at close range was NOT reproduced on flat ground with the main build, so the live before / after cannot show the fix there; the rig (weblineend_host) reproduces it
  (lines 3.5 .. 49 m off without the fix). Seen in data/scratch/claude-airgrab/out/sheet_close_8fps.jpg: both lines run to the ped's body while he is swung round at 1 m. What I could not find is the case
  the user had (a step or a kerb under the target, a ped lying, a slope): not tried.
Helicopter pull (Task 2), a Maverick hovering 60 up / 80 ahead (it sagged to 64 m), camera pitched up by the right stick, Y held 3 s:
- Before (main): the pull moves the helicopter at a steady 145 .. 157 m/s for 26 frames, then slows (80 .. 4 m/s over 15 frames): 0.62 s from 67 m out / 36 m up to the circle (the part before the first
  logged frame is missing). Cause found: GTA's physics does not move an entity faster than about 150 m/s whatever velocity it is given: a plateau at exactly that speed.
- After, first plugin (velocity only): the same 145 .. 156 m/s plateau (the new path's 200 .. 260 m/s peak was lost to the cap). Fix: CrossGame::carryMove places the entity on its place beyond 100 m/s, the
  capped velocity along: the log then alternates 98 m/s (physics) and 220 .. 264 m/s (placed) frame by frame (the host steps every other game frame), about 170 m/s on average at the jerk and slowing to 60 m/s over the
  last 12 frames; 0.62 s from 66 m out / 37 m up; frames at 20 per second (sheet_heli_pull_20fps.jpg, 0.05 s a tile): the helicopter hangs high with its nose pitching (the strain; 5 tiles), drops in an arc
  toward his head over about 5 tiles (0.25 s), swings past him at head height and round (tail swinging, rotor blurred), the web following it from his hands; the pull is brief: about 0.5 s of motion. Seen at
  full speed in helicopter_yanked_down_new_pull.mp4 [frames only: I looked at the sheets, not played the video; its sound was not listened to]. Trevor's health 500 throughout.
- Car (a frozen Sultan), Y held 3 s: 50 m: it comes in at 100 .. 120 m/s for about 12 frames and slows to nothing at 5 m: about 0.65 s (before about 0.7 s); the log does not show the tumble; 10 m: the pull is under one
  metre a frame (69 m/s at most), the jerk was not caught by the 1 m a frame detector. A parked car that is frozen cannot be strained or tumbled before the carry takes it (carryTake at the hit test unfreezes it).
Air throw (Task 1): NOT live: the clips are not in the installed pack (only the lead installs it); the roof clip above plays the ground classes in the air. The retargeted pose is in sheet_throwdown_side.png.

## Files changed (all [ours]; nothing under port/)
gta/plugin/src/msm2host: webropes.cpp / .h, ported.cpp (grabbedVehicle, shake hook, hang drops vertical root motion, WebWhipFrame::air), ported.h (hasBakedClass), swing_anim_graph.h, whipcarry.h (yanked pull, reaction, strain,
minTurn), webwhip.cpp / .h (air classes, lean, shakes), traversal.h / world.h / world.cpp (carryLean, Carryable::aircraft), crossgame.h / .cpp (carryLean, carryMove placing beyond 100 m/s);
anim/bake_classes.py (ENEMY_CLASSES + the air throw's two classes); gta/harness/grab_check.py (reach --lift/--video, ends_report, pull_report); tests/host: weblineend_host.cpp (new), ped_world.h, webthrow_host.cpp
(test 7 rewritten, test 6 air classes), webstrike_host.cpp (1h).

## Not done / unsure
- The air throw was never seen on Trevor (pack not installed). The throw clip carries 3.35 m of forward root motion: with the hang only the vertical is dropped, so he travels forward during the move (the rig does not
  measure his horizontal travel); the pose is a big arch and a crouch: whether the user finds it more "midair" than the ground whip is his to say. The person's pull in the air keeps the ground's ease.
- A vehicle grabbed in the air keeps the ground's prepare clip (WebSling_Spin_Prepare) for its hold.
- The camera shakes (heavy at the jerk, medium at the catch) are not checked offline; not looked for in the clip.
- The lean/tumble on a real car and the strain on a helicopter: the clip shows the helicopter pitching during the hold, but GTA's own hover control also moves it; I did not separate the two.
- The close-range failure the user saw is not reproduced live (above); the fix is verified in the rig and on the roof.

## Lead review (2026-10-22)

- Read: webropes.cpp onTarget (an entity line's end query answers only its entity), webwhip.cpp (air classes, strain, shakes), crossgame.cpp carryMove /
  carryLean, whipcarry.h, ported.cpp (hang drops vertical root motion), world.cpp (aircraft). Stacked on main 6d5b17566 (no conflicts).
- Bake and install [run]: anim/bake_classes.py (peter) 17:33 -> 17:42, `--actor hunter` 17:42 -> 17:44 (one nice-10 core; wall-clock about 11 min); class0..4 +
  enemy0 with websling_throwdown(_intro, _fire) for the hero and the hunter; anim/pack.py install of all 16 dictionaries with GTA stopped.
- ctest with the new bake: 12 web rigs; weblineend_host failed 6 checks, all the air cases: the bounds-centre line 0.354 m off the test's point. The carried ped's
  matrix stays upright (printed), the air throw's counterpart pose raises its bounds centre; the line is on the body (worst 0.16 m). The test now checks the
  point on the upright (ground) carry and the body in the air (commit "weblineend_host: the bounds-centre point is checked on the upright (ground) carry"). Pass. Own mutant: onTarget
  removed: 16 checks fail.
- Live [run: agroof-20261022-175435, plugin de8efdbfe]: roof, ped 14 m past the edge: web_line_fire 26, web_whip 93 (websling_throwdown_intro 20 frames,
  websling_throwdown 73), Trevor's height 66.17 m through the whole web_whip, one line on the ped (farthest 0.87 m). Sheet at 6 / s looked at: he curls, arches,
  the ped comes up the line and past him, he hangs, falls, lands. The harness's run-up met a roof AC unit for about 3 s first (route, not the mod).
- Live [run: agheli-20261022-*, same plugin]: the helicopter's step per frame alternated 1.6 / 3.6 .. 4.1 m for 0.4 s (frames 14676 .. 14697): carryMove placed it on
  `to` and GTA's physics then carried it 1.67 m (100 m/s) past, so the next frame's pull fell under the cap. Fixed by the lead (303e90b00): placed short of `to` by the
  capped step. After [run: agheli2-*]: 188 174 182 151 169 167 176 173 171 167 171 177 140 ... 37 m/s, 0.63 s from 67.5 m out and 37 m up (before 0.61 s).
- Seen and not addressed (the user's "think about how it looks when i'm on the ground"): with the camera tilted up at the helicopter the follow camera sits close
  behind his back looking at the sky; the helicopter is out of the picture for most of the pull and the spin (agheli2 sheet, 12.5 .. 19.5 s).
