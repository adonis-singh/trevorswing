# claude-airhands (2026-10-22): the air throw's hands and pull (clip 20 v3)

Branch claude-airhands on main 7752d58f1. The user on clip 20 v3: "still his hands dont match where the web is, one hand is too far off. rest is good but also the guy comes close too uniformly
and too fast imo, slow it down just a tiny bit". Tags: [run: session] live (data/gta/sessions/<session>), [offline] the rig, [install] read in the install's clips, [ours] our rule.

## 1. The hands: what MSM2 draws, the cause, the fix
What MSM2 shows [install; anim/clip events of the hero's animclips, data/scratch/claude-airhands/dump_events.py over assets/clip_events.py's reader]:
- WebSling_ThrowDown_Fire (aggro_airattack_sling_spiderman, the line fire of the two-handed air throw of a throwable): StartWebLineEvent HandType kBothHands at 0.200 s. The manager's Start (0x1032d90,
  port/webline/events.cpp StartWebLine) spawns a line on slot 1 (right) AND slot 0 (left) for hand 3: two lines, one per hand, both to the target.
- WebYank_Intro_2H (0x47a89bf8 = air_webyank_civ_intro_spiderman, 0.167 s): StartWebLineEvent HandType kLeftHand at 0.138 s. It plays in the line fire state in the rig (class 47a89bf8 after the strike clip,
  frames 26 .. 50 of web_line_fire, two ropes: slot 1 from the strike clip's event, slot 0 from this one).
- The air strike clips (aggro_airwebstrike_sling_*, websling_strike): StartWebLineEvent with no payload (default hand = right) at 0.2 s: the right hand's line only.
- ThrowDown_Intro / ThrowDown (the classes the host plays): no line event at all, no Stop.
So MSM2's two-handed air throw has a line from each hand to the thing, not one line. I did not record an MSM2 take of it (no existing take has an air throw of a thing; one would need a throwable in the air).
Cause [run: fin6-20261022-210333, the user's clip]: live the line fire leaves for the throw after the strike clip (web_line_fire 26 frames, the 0.43 s strike) and never plays WebYank_Intro_2H, so the left hand's event
never fires: one rope (slot 1, right), whose near end is on the right hand (0.032 m, the locator offset). The left hand: the nearest line's near end 0.389 m median, 1.325 m worst (the hands are 0.2 .. 0.5 m apart in the raised
pose, 1.2 m apart in the first frames of the pull) [run: hands.py / grab_check.py's HANDS line].
Fix [ours, on MSM2's own mechanism]: when the air throw of a person is entered with the strike's manager kept, Ported::webWhipEnter fires a StartWebLineEvent kLeftHand on that manager
(HostWebStrike::startLine -> wl::StartWebLine, as a clip would: slot 0, to the same ped; HostWebWhip::airPerson). If the left hand's line exists already (the 50-frame case: the 2H intro's event) the manager's `single`
rule skips it. Timing is ours: the left line leaves as the throw's intro starts (MSM2's 2H intro event is 0.138 s into the intro); with the intro slowed (below) its event time would have put the line at the end of the pull.

Before / after [run]: nearest line's near end to each hand's bone (the pedbones csv h_*_hand, combat_webs.csv near_*), every frame of the carry log:
| run | right hand median / worst | left hand median / worst |
|---|---|---|
| fin6-20261022-210333 (before, main 7752d58f1) | 0.032 / 0.032 m | 0.389 / 1.325 m |
| ah2-20261022-220240 (after, plugin 6a64168b7) | 0.032 / 0.032 m | 0.032 / 0.032 m |
| ah5-20261022-220501 (after, sidecam run) | 0.032 / 0.032 m | 0.032 / 0.032 m |
Both ropes: slot 1 and slot 0 live through the carry (79 frames each in ah2); the left one flies out from the hand over about 20 frames (points 3 .. 80, flags 0x09 -> 0x01) as the right one does.
Seen [run: ah2, full-size frames of roof_ped.mkv every 3rd frame (20 a second), data/scratch/claude-airhands/crops/f_001 .. f_041 and out/sheetA_*.png, looked at]: f_026 (he is upside down, arms hanging):
a thin line from each fist, down and out to the man; f_033 (arms raised over his head, the man upside down beside him: the user's second screenshot): a line from each fist (zoom out/zoom033.png: the near ends
are at the knuckles of the two hands), the two lines converging on the man's waist. In the 4 frames where the man comes up behind Trevor (sheetB.png) the camera hides the lines behind his body.
Offline: webstrike_host 1h: through the throw clip a line live from each slot, ends on the person (both on 36 frames). The rig's line fire is always the 50-frame variant (with the 2H intro's own left line), so the rig does NOT
reproduce the live one-line case and no offline mutant fails without startLine (mutant "no startLine": 0 FAIL). The live pin is grab_check.py roof's new HANDS line (FAIL when a hand's nearest line is over 0.15 m median): it
prints FAIL on fin6 and passes on ah2 / ah5.

## 2. The pull
Before [run: fin6]: the ped's pelvis against his, 53 m at the first frame (the roof 74.7 m, the ped in the street): 22 frames (0.37 s) to within 2 m, a smoothstep (peak 3.1 m a frame = 187 m/s at frames 8 .. 11 of 22, the middle of
the move), pullLength = min(state's duration + far extra, 0.40 s) whatever the distance (a ped at 8 m also 0.40 s).
Now [ours]: WhipCarry::endPullEase, position 6u^2 - 8u^3 + 3u^4 (speed 12u(1-u)^2: rest at the start, peak 1.78 times the mean a third of the way, a long glide to rest on the web end); duration kEndPullBase 0.30 s + 7.5 ms a metre of the
gap, between 0.35 and 0.60 s (8 m: 0.37 s, 25 m: 0.50 s, 40 m and over: 0.60 s). I chose 0.60 s for a far ped: the lead asked 0.5 .. 0.6, the user "a tiny bit": +50 % on the 0.40 s; a smoothstep's middle is ~1.5 times the mean,
this one's peak is 1.8 times it early and then 2/3 of the time slowing, so the main motion (90 % of the way) is at 0.3 s of 0.6 against 0.28 s of 0.40 before, and the last tenth of the way takes 0.2 s (the glide).
Clip timing: the state's own yank duration (+0x344, +0x370 the clip's offset, speed word +0x378) is multiplied by kAirYankSlow 1.5 (HostWebWhip::enter, the air throw of a person only), so the intro clip (WebSling_ThrowDown_Intro,
on top 18 frames, was 10) and the throw phase follow the pull: he is on the web end (within 0.59 m) 0.08 .. 0.15 s before the throw clip is on top, as before (0.11 s): no late arrival, no hold or jump. The throw clip attaches
the bot 0.2 s into itself (YankAndThrowAttachEvent). The intro clip is slower (rate about 0.55 against 1): the arms come up over 0.3 s.
Live [run: ah2-20261022-220240, ah5-20261022-220501; the ped's pelvis (pedbones csv) against his, frames of the carry log, m a frame]:
| | frames to within 2 m | peak step | last three steps |
|---|---|---|---|
| before fin6 | 22 (0.37 s) | 3.12 at frame 10 | 1.38 1.02 0.63 |
| after ah2 | 31 (0.52 s) | 2.49 at frame 10 | 0.52 0.35 0.20 |
| after ah5 | 32 | 2.50 at frame 9 | 0.5 0.3 0.2 |
(speeds: peak 187 -> 150 m/s, mean 143 -> 100 m/s from 53 m). ah2's profile by frame: 0.7 1.1 1.4 1.7 1.9 2.1 2.3 2.4 2.4 2.5 2.5 2.4 2.4 2.3 2.2 2.2 2.1 2.0 1.8 1.7 1.6 1.4 1.3 1.1 1.0 .8 .7 .6 .5 .4 .2 .1.
Body clearance and the line on the hand kept: BODIES worst +0.10 m, 0 frames under 0 (ah2, ah5); ENDS: farthest 0.45 m (ah2) / 0.69 m (ah5, the first frames of the left line in flight are in that count), 0 off; his height
67.0 m through the move. webstrike_host: the least gap 0.124 .. 0.131 m (1h, 1i), the largest step within 2 m of him 0.41 .. 0.42 m.

## Checks
- webthrow_host (new block): the pull from 8 / 25 / 40 / 80 m: 0.37 / 0.50 / 0.60 / 0.60 s, the peak 1.8 .. 2.1 times the mean at about 32 % of the time, the last tenth of the time at 3 .. 5 % of the peak; with the web end drifting
  the largest step stays under the ease's peak plus the end's.
- webstrike_host 1h: the pull 0.35 .. 0.60 s, picks up (peak > 1.4 times the mean, before 45 % of the way) and glides (last 4 frames under 0.4 of the peak), the intro class on top for 14 frames or more, on the end within
  0.2 s before .. 0.1 s after the throw clip is on top, a line from each hand through the throw clip.
- Mutants [offline]: smoothstep ease: 2 + 8 FAIL; the pull fixed at 0.40 s: 4 + 2 FAIL; kAirYankSlow 1.0: 1 FAIL (intro on top 10 frames); no left line: 0 FAIL (the rig cannot show it, see 1; live: HANDS FAIL on fin6).
- ctest "weblineend_host|webwhip_host|webthrow_host|webstrike_host|melee_weblines_host|webropes_host|grabcam_host|enemy_host": 8 of 8 pass on head 4c655d5d3 (the plugin of the live runs is 6a64168b7: the later commit only
  changes tests and grab_check.py).

## Files
gta/plugin/src/msm2host: whipcarry.h (endPullEase, kEndPull*), webwhip.cpp / .h (kAirYankSlow, airPerson), webstrike.cpp / .h (startLine), ported.cpp (webWhipEnter fires the left hand); tests/host/webstrike_host.cpp, webthrow_host.cpp;
gta/harness/grab_check.py (HANDS line). Ours vs MSM2's: MSM2's: the clips, the line events and their hands (kBothHands / kLeftHand), the manager's Start rule; ours: that the person's air throw fires the left hand's line at the throw's
entry, the pull's duration and ease, the lengthened yank phase.

## Not checked / unsure
- No MSM2 take of an air throw: "two lines, one per hand" is from the clips' events and the ported manager (and the rig's WebYank_Intro_2H), not seen in MSM2's video.
- The lines are thin from the follow camera: where the man is behind Trevor's body they are hidden; the near ends were measured against the bones (0.032 m), looked at in 3 frames only (f_026, f_033 and the zoom).
- The 50-frame live variant (the 2H intro played in the line fire) was not run live this round (all four roof runs: 26 frames); the manager's rule skips the duplicate, which the rig shows.
- The left line is fired at the throw's entry, about 0.2 s after the right one's event, and flies out for ~0.3 s while the ped is already coming in; it is not MSM2's timing (0.138 s into the 2H intro).
- Pull: "a tiny bit" is the user's to judge: 0.37 -> 0.52 s (to 2 m), peak speed -20 %, mean -30 %; the intro clip plays at about half speed. Only far (50 m) pulls were run live; near ones in the rig.
- Sound: the clip has the game's sound; not listened to. A second web-fire sound for the left line was not checked (HeroWebFireEvent is sent per line).

## Lead review (2026-10-22)

- Read: ported.cpp (the left hand's StartWebLineEvent on the kept strike manager when the web whip enters with an air person), webstrike startLine,
  webwhip kAirYankSlow (the speed word +0x378 x 1.5 for the air person), whipcarry endPullEase / kEndPullBase..Max. Stacked on main (no conflicts).
- Built (plugin 491847f63). ctest weblineend, webwhip, webthrow, webstrike, melee_weblines, webropes, grabcam, enemy: 8 of 8 pass (run by the lead on
  the stacked head).
- Looked at: airthrow_hands_roof_v1 (5 / s), full-resolution frames at 2.8 and 4.6 s, the worker's zoom033 (the user's second screenshot's moment): a
  line from each fist to the man; after the release the lines fade from his hands toward the thrown man; the dark diagonal by his feet after the landing
  is a crack in the pavement (full-resolution crop), not a line.
- Not pinned offline: the left line in the 26-frame line fire (the rig plays the 50-frame fire, which has its own left line); live only (grab_check HANDS).
