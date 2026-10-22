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
