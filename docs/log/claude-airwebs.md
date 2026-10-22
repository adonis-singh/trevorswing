# claude-airwebs (2026-10-22): Kill_v13's web lines against MSM2; the air throw's web against the animation

Branch claude-airwebs on main adbb5a843. The user, on the clips of 2026-10-22 (docs/feedback/2026-10-22-clips.md): "webs are placed at the wrong time and place in 13" and "20s web and
animation don't match, the web doesn't go with the animation, it just goes through trevor and it looks janky."
Tags: [run] I ran it, [read] I read it in code, the install or an MSM2 take, [ours] our rule (MSM2 has no original).

## The MSM2 rope takes (new tool)
`re/specs/webs/rope_ends.spec`: the hero's rope manager per frame (the slot points the manager keeps: webStart, gunAttach, webAttach, webEnd of both hands; every rope after its update:
near end, far end, kind, slot, far entity and joint, f984), and the rope API calls (acquire, far end on a point / entity / joint, release). A trimmed copy of testset/webline.spec (40 KB a
rope a frame). Recorded with harness/fight.py (--video) over the finisher plan of finb-3: dev/airwebs-N. Reader scratch: data/scratch/claude-airwebs/{ropes,ropes_dump,ropes_show,moves_of}.py.

Takes kept (mine, data/recordings/dev/): airwebs-5 (Kill_v24: WebEndJoints line, left hand, 1.933 s), -6 (Kill_v16), -8 and -16 (Kill_v13, both with its three events), -15 (aggro_kill_hit_webslam02: a Locator line at
0.118 s, then WebEndJoints right 1.184 s and left 1.246 s). Moves are identified by their rope calls (data/scratch/claude-airwebs/has_v13.py: right then left hero-webEnd acquire within 3 frames
100 .. 110 frames after the MeleeSynced entry), not by the picker's variety hook, which is stale for most moves (take 15's "Kill_v13" at 8683 is webslam02).

## Task 1: Kill_v13's lines (the user: "webs are placed at the wrong time and place in 13")

What MSM2 does [run: airwebs-8 (entry 11778) and -16 (entry 4141), rope_ends.spec, every number the take's own]:
| | MSM2 | host before |
|---|---|---|
| the 0.100 s StartWebLineEvent (left hand, WebEndJoints) | **no rope**: no acquire and no call of the event handler's first test (0x3258280) in the first 0.2 s, in both takes | a line from frame 6 to 0.4 s, then dying until 1.9 s |
| the 1.762 s right hand | acquire kind 5, slot 1, f984 0, user 0x17, far end = the hero's own joint RT_webEnd (0xaf7a521c) at +106 frames (entry 11778 -> 11884; 4141 -> 4247) | rope 1 at +106 |
| the 1.800 s left hand | slot 0, LF_webEnd (0xf5e6fda9) at +108 frames (4249: +108) | rope 2 at +109 |
| the stops 2.315 / 2.333 s | releases at +139 / +140; the ropes die 90 frames (1.5 s) after, at +230 | rope ends +228 .. +230 |
The slots, joints, f984 / user words, the start frames and the lifetimes of the host's lines 2 and 3 already match MSM2's (the worker of 2026-10-22 hosted them from the same ported manager); the pose
they read is MSM2's own: the ported pose's igLoc_LF_webStart / webEnd of Kill_v24 at the clip's time 1.95 s are (0.00, 0.47, 0.54) and (-1.37, -2.49, 1.97) in the actor's frame, MSM2's manager slots
at its first rope frame are (0.00, 0.45, 0.55) and (-1.37, -2.50, 1.97) [run: a scratch trace of tests/host/melee_weblines_host's Posed rig against airwebs-5]. (The first FK of the clip I made, with
the pedreact worker's fk.py, gave other numbers for webEnd: it is not the engine's pose and is not used.)
So the one thing in the delivered clip that MSM2 does not show is the line at 0.1 .. 0.4 s (in MSM2's clip 13 the long strand up to the left at 0.0 .. 0.4 s is the arrival's zip rope, which
is there before the move's first frame; it is not the move's: finb-3's frames before the move show it).
Fix [ours, empirical]: `HostMeleeWebLines::deafBefore(0.11)` on the finishers' manager (ported.cpp meleeWeb_): the manager does not hear events of its first 0.11 s of clip time. Evidence for
the window: Kill_v13's 0.100 s event heard by nobody (two takes); the first acquires of other moves at +8 frames (0.118 .. 0.133 s of clip time: webslam02, Kill_Beast, ... 5 moves) and +9, +12, +14. Why
MSM2 does it is not read: the component is made at the move's start (ts_comp hook, finb-3 frame 5205: the same frame as wam_start) and registers its handlers in its init (0x1031e60), so
it is not the registration; the candidates are the clip instance's blend-in or the event queue (the handler's first test 0x3258280 is "the event's instance is alive and not blending out").
The window is between 0.100 s and 0.118 s; 0.11 s is the middle. The yank states' manager is not deaf (its events at time 0 are the state's).

## Task 2: the air throw (the user: "the web doesn't go with the animation, it just goes through trevor")

What the user's frame and session show [run: data/gta/sessions/agroof-20261022-175435, trial_01*.csv, combat_bones.csv, scratch roofnear.py / roofcross.py / roofyaw.py]:
- The near end of the drawn line IS on the hand: one rope, kind 5, slot 1 (right), 0.03 m from SKEL_R_Hand's bone through web_line_fire (frames 11375 .. 11400) and web_whip (11401 .. 11494); the cause
  is not the hand or the locator. The host faces him toward the ped (heading within 2 degrees of the ped's bearing through the pull and the throw).
- The ped's place is the cause: the carry (whipcarry.h) put it on a level ring about him (radius and height of the clip's web end at the pull's end) and turned it round him one turn
  (minTurn) while the throw clip turns HIM over (the clip is a somersault: the retargeted pose arches and curls). The line from his right hand to a ped on a level ring crossed his body: from the
  right hand to the ped's pelvis, its closest approach to his torso axis (pelvis - chest - head, past the first 0.25 m of the line) was under 0.2 m on 15 of 105 line frames
  (11444 .. 11476, the ped 2 .. 9 m from him), as close as 0.01 m. That is the user's frame (the hand low under him, the line up across his body to the man).
What MSM2 does [read: the install's air throw clips through the ported pose; run]: the clips author the web end of each hand (igLoc_RT_webEnd / igLoc_LF_webEnd): aggro_airattack_sling_toss_spiderman's
(1.433 s) RT end goes from (0.41, 0.29, 0.96) at 0 s behind him (z -2.0 at 0.25 s) and over his head (y 2.9 at 0.6 s) to (-0.25, 1.66, 0.92) at 0.8 s, the left end mirrored 1.3 m across; the line from each hand to its end is
0.8 .. 1.6 m all through the clip and never within 0.29 m of his torso (closest 0.29 m at 0.80 s, typically 0.5 m; checked over the 51 frames of the throw's first 0.84 s, scratch posecross.py on a trace
of the ported pose). MSM2's own rule for the ground whip is that the carried bot's pelvis is the pose's RT_webEnd (web-yank.md round twelve: within 2 cm in the takes), which the host does not follow on
the ground (whipcarry.h: the spin clip's end wanders, the user's notes of 2026-10-13); the air throw's end is a smooth loop.
Fix [ours, on MSM2's pose]: `WhipCarry::followEnd` (set for a person in the air throw): the pull ends on the LIVE web end (the ped is eased from where it was to the end's place of that frame, so there
is no step) and the carry holds the ped's pelvis on igLoc_RT_webEnd (pose times the actor) to the release, where it is thrown as before (webwhip.cpp carryStep). The pull takes at most 0.40 s (the state's
yank duration is 0.86 s from 25 m; the intro clip is 7 frames and the loop starts at +25 frames); the hero does not turn to the ped while he is on the end (webwhip.cpp faceTarget; the end is behind him
and over him).
Offline [run: ctest webstrike_host 1h, free fall at 20 m]: the ped is on the web end within 0.35 m (the pose is one step behind the carry's) 47 of the 90 web_whip frames, the longest run 47, the largest step
of the ped on it 0.50 m a frame; the hand's line against his torso: 47 frames judged, the closest 0.23 m. Mutants: followEnd off: 1 FAIL (on the end 0 frames); the pull cap off: 1 FAIL (24 frames on the end).
Files: whipcarry.h, webwhip.cpp, tests/host/{ped_world.h,webstrike_host.cpp}.

## Task 1, the second finding: the near end (the user: "... and the wrong place")
Measured live [run: aw-v13b, combat_webs.csv hand_* / ps_* / pp_* columns (new, diagnostic)]: through 0.7 s of the lines (+106 .. +130 frames) GTA's hand and MSM2's pose web start are 0.2 m apart; from the stop
events on (+139) they are 1.1 .. 1.8 m apart for the rest of the move, while GTA's pelvis is 0.06 .. 0.14 m from the pose's pelvis x the actor (so the placement is right). The cause is the CLIP: from 2.2 s on
igLoc_RT_webStart / igLoc_LF_webStart are not on the hands: at 2.7 s the ported pose has RT_wrist at (-0.22, 1.07, -0.05) and igLoc_RT_webStart at (-1.36, -0.05, -0.78), on the floor 1.4 m to the side
(the left one 1.55 m to the other side) [run: scratch trace of the ported pose, melee_weblines_host's Posed rig]. MSM2's rope manager takes the locator (its slot refresh 0xaab480 reads igLoc_*_webStart),
so MSM2's released strands hang from where the clip puts it (a strand 2.0 .. 2.2 m long from the floor point up to the near end, which falls with gravity). The host took GTA's hand bone for every rope's near end
(handLocators), so after the release the strands were about half as long (1.1 m: the hand was nearer to the far end) and stood beside the hand.
Fix [ours, on MSM2's own mechanism]: `Output::webNearOnPose` (ported.cpp: `meleeWeb_.onHeroJoints()`, host.cpp webFrame): while a line of the finishers' manager ends on the hero's own joints
(WebLineLocationWebEndJoints, so the clip authors both ends) the hands' web start is the pose's locator, as MSM2's slot refresh has it. Lines to a guest's joint (Kill_v25, v16) and every other rope
keep GTA's hand.
Before / after [run: fw-v13-20261022-165112 (before, plugin 97d63a221) and aw-v13e-20261022-195753 (after, e97d9c679+): the right hand's rope, frames 0 .. 118 from its first frame, against dev/airwebs-8's
rope of the same slot, each series from the rope's own frames; |difference| of near end - far end: vertical, horizontal, length]:
| right hand rope (slot 1) | vertical median / p95 | horizontal median / p95 | length median / p95 / max |
|---|---|---|---|
| before | 0.22 / 0.47 m | 1.07 / 1.13 m | 0.97 / 1.13 / 1.13 m |
| after | 0.04 / 0.28 m | 0.05 / 0.25 m | 0.03 / 0.15 / 0.27 m |
Left hand rope (slot 0), after: vertical 0.03 / 0.28, horizontal 0.02 / 0.15, length 0.01 / 0.15 / 0.24 m (before: the first rope of the slot was the 0.1 s line, not comparable). The first frames
of the ropes after the move's entry: MSM2 +106 / +108 (slot 1 / 0), host +106 / +109; the ropes die at +230 (MSM2) and +228 / +229 (host).
finisher_bar.py check against finb-3: bars 1 .. 9 PASS on aw-v13e (bar 9 expects 2 strands now: its install list leaves out line events before 0.11 s; the first run after a reload had the known extra
slow-motion window, bar 4 FAIL, aw-v13d: the same session run twice). Side by side with sound (MSM2 then host):
data/scratch/claude-airwebs/out/kill_v13_webs_after_sbs.mp4 (5.5 s twice), sheets sheet_v13_0.png / sheet_v13_1.png looked at: the host has no strand in the first half second (MSM2's strand there is the arrival's rope);
the two strands from his hands to the floor while he is upside down (both sides), and in the last third the strands hang from the floor points up to the side, rising 1 .. 2 m, as MSM2's do (right half
of sheet 2, first two rows). Not compared frame by frame at full size (640 px a side).

## Task 2 live
[run: awroof-20261022-195856, plugin 7934e90ba+ (the air throw's followEnd is in since 03354d5d9), grab_check.py roof --video --sound, a ped 14 m past a 74.7 m roof edge]: web_line_fire 26, web_whip 92 frames,
his height 66.6 m through the whole move (as before), one line (slot 1), on the ped (farthest 0.65 m through web_whip; before 0.87 m). The hand's line against his torso (data/scratch/claude-airwebs/torsocross.py,
the same metric over the same states): before (agroof-20261022-175435) 15 of 105 line frames within 0.2 m of the torso axis, closest 0.01 m; after 2 of 100, closest 0.18 m.
Clip: data/scratch/claude-airwebs/out/airthrow_after_roof.mp4 (8 s with the game's sound, from the roof run; not listened to), sheets airthrow_after_sheet1.png / sheet2.png (frames 5 apart, 1539 .. 1624 of
roof_ped.mkv, looked at): he curls and turns over, the ped comes up the line (1549 .. 1564), is carried over him on his own loop with the line from his hand across to the ped's side of him, not through his body
(1574 .. 1584), then flies off up the street and he falls (1589 ..); the thin line stays on his hand (1599 .. 1624 the line from his hand to the ped overhead). The two frames within 0.2 m of the torso are the
ped passing close over him (0.18 m).
Ours vs MSM2's: MSM2's [exact]: the air throw's clips, the pose's web ends, the ropes, the event times / hands / joints of Kill_v13, the near end's locator. Ours [empirical or by choice]: the 0.11 s window of
the manager's deafness (cause not read); holding the carried person on RT_webEnd in the air throw and the 0.4 s pull cap; which finishers' ropes use the pose near end (those on the hero's own joints).

## Not checked / unsure
- Why MSM2's manager does not hear an event at 0.100 s: two takes say it does not, one move's event at 0.118 s is heard; a window between them is a fit, not the rule. A take of Kill_v25 (0.133 s) or of a
  clip with an event at 0.11 s would narrow it; the hook wl_event_enabled (rope_ends.spec) is there for it.
- Kill_v24 (aw-v24-20261022-200046, the other WebEndJoints line): the first 24 frames match MSM2 (length within 0.15 m), later the host's strand is 0.5 m longer and its far end 0.8 .. 1.7 m from the pose's
  web end: the end cone is captured against the host's world there (MSM2's was captured 0.43 m short of the joint); not investigated. Kill_v13's far ends are within 0.3 m of the pose's web end.
- The air throw: the left hand's line (the strike's second line) was not drawn in this run (one rope); the pull of a ped from a far target is now 0.4 s whatever the distance; the throw's flight and the ped's
  landing are as before. Other targets (a vehicle in the air) were not run. The sound of the clips was not listened to.
- The camera of the roof clip is the host's (helicam's work); the user's "janky" may also be that.
- Only Kill_v13 and v24 were run live among the finishers; Kill_v16 / v25 (Locator lines) keep GTA's hand and were not run.

## Lead review (2026-10-22)

- Read: melee_weblines (deafBefore 0.11 s, a fit: not read why MSM2 drops the 0.100 s event; onHeroJoints), the pose web start as the near end of
  hero-to-hero ropes, whipcarry followEnd, webwhip faceTarget. Stacked on main 51cf4c365 (no conflicts).
- Bug found and fixed by the lead (84d961ec3): the cap line `if (person && followEnd) pullLength = ...; else pullLength = vehiclePull(...), sweep = ...`
  had taken the `else` of `if (person)`: every ground person's pull took the vehicle's duration (and a sweep the person branch does not use). Restored
  main's branches. No offline test tells them apart (both durations agree under 20 m; the rig's ped is at 4.5 m and its pull ends on the yank clip's
  phase); a pull-frame check was tried and dropped for that reason.
- ctest: weblineend, webwhip, webthrow, webstrike, melee_weblines, webropes, finisher_press, enemy, grabcam, vehiclepick: 10 of 10 pass.
- Looked at: kill_v13_webs_after_sbs (5 / s): no host strand in the first half second; in the last third both sides' strands hang from his hands to
  floor points. airthrow_after_roof (15 / s, full-resolution crops): the line now leaves his raised hands to the person (2.70 .. 3.0 s) and does not
  cross his torso; BUT the person's body goes into Trevor's as it is pulled up (their legs and torsos overlap, 2.77 .. 2.83 s).
- Tried by the lead and reverted (d5158185f / 603eada12): the person held 1 m from the hero's middle (actor + 0.9 m). Offline it changed nothing
  (pelvis to torso 0.75 m either way); live [run: leadroof2-20261022-201924] the person still met his body at 0.87 .. 0.93 s of the throw (the logged
  bones' closest 0.48 m; the ped's legs are not logged). Open: the air throw's person against the hero's body (next round). Clip 20 is held back.
