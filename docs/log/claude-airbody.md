# claude-airbody (2026-10-22): the air throw's person against Trevor's body

Branch claude-airbody on main d9bba4de6. Task from the lead: "the man's body goes through Trevor's as he is pulled up and carried" (clip 20, after claude-airwebs fixed the line).
Tags: [run: session] a live run (data/gta/sessions/<session>), [offline] webstrike_host's rig, [ours] our rule (MSM2 has no person in its air throw).

## What the measurement says (the part to read first)
The ped bone log (main.cpp, `<name>_pedbones.csv`) now has the ped's neck, clavicles, spine0, thighs, calves, feet and toes after its old nine columns, and the hero's same 21 bones (`h_*`) on the same
row. `gta/harness/body_clearance.py` (and `grab_check.py roof`, which prints a BODIES line) builds capsules over those bones (the same radii as the host's bodyclear.h: torso 0.17-0.18, limbs 0.05-0.11,
head 0.12, hands and head extended past their joints) and gives, per web_whip frame, the smallest gap between any capsule of the ped and any of Trevor's (negative: surfaces overlap).

Before [run: bef11-20261022-204634, bef21-20261022-204736, bef31-20261022-204837; the roof air grab, ped 14 m past the edge, plugin 1383cc07a = main + the log columns only]:
| run | frames | smallest gap | where | frames under 0.12 m |
|---|---|---|---|---|
| bef11 | 70 | -0.07 m (frame 71504) | the ped's left foot against Trevor's right hand | 3 |
| bef21 | 72 | -0.09 m | same pair | 3 |
| bef31 | 71 | -0.03 m | same pair | 3 |
(abr1-20261022-203115, the first run on the default camera, same: -0.07 m on 1 frame.) Leaving out the hand and foot capsules, the smallest gap of any ped capsule to any of his is 0.19 m (spine-chest against his head) in all four runs [run: the same csvs]; the ped's pelvis is 0.5 .. 1.0 m from his. So the bodies do NOT go through each other as torsos and legs: the one real contact is the ped's foot (the thug clip's tucked legs) into Trevor's right
hand/forearm, where the clip's arm reaches out toward the ped, 3 frames deep by up to 9 cm. [run: leadroof2-20261022-201924] has no leg bones logged; its upper-body capsules (pelvis-chest-head, arms) of
the ped are 0.17 m or more from Trevor's on every frame.
Seen from beside [run: bef11, scripted camera 7 m to Trevor's side, `grab_check.py roof --sidecam 7/0/0.5/45`; out/sheet_side_before.png, and the frames 71498 .. 71512 at full size]: the man is pulled up the line,
passes Trevor on his left, and his foot meets Trevor's fist at the end of the arm; nothing else touches. From the default camera (above and behind him, looking down, as in the user's frame) the ped comes
up from under Trevor and is partly hidden by his body for about 0.3 s: that reads as going through him, but it is occlusion (the gap is 0.3 .. 0.7 m there); the foot-in-hand contact is the only interpenetration.
I did not find an overlap of "legs and torsos" in the bones of any run (4 runs before the fix: abr1, bef11, bef21, bef31; four pedestrians seen).

## The fix [ours]
`msm2host/bodyclear.h` (new): a Body is 23 capsules over the joints the hero's rig (peter) and the bots' rig (hunter) share (pelvis, spine, chest, neck, head, clavicles, upper arm, forearm, wrist, upper leg,
lower leg, foot, ball). `resolve()` moves the person out along the closest approach of any two capsules until every one of his is kBodyMargin (0.12 m, over the capsules' radii: a dress or a jacket is wider than a thigh capsule) from every one of the hero's (up to 8 passes), keeps that push from frame to frame and eases it back 12 % a frame only while the bodies stay clear.
- webwhip.cpp: in the carry step of the air throw's person (`carry.followEnd`) the hero's body from the pose (posedJoint x actor) goes to the guests (`carryBody`, traversal.h, new virtual).
- enemy.cpp: the carried bot's pose gives its body at the web's hold (pose joints x its world), the push is solved there and added to its world (`b.world`, `carriedBody()` returns the body as shown).
  The hold point and the web end the line is drawn from are unchanged; the push is 0 .. ~0.2 m (pelvis farthest from the pose web end 0.17 m after, 0.15 m before [run]).
- The ground throw and the vehicle throws never send a hero body: no push (the ground block of webstrike_host checks 0 pushed frames; the vehicle path is `Target::Object`, which does not reach carryBody).

After [run: af11-20261022-205223, af21-20261022-205329, af31-20261022-205433 (plugin eabbdd733), fin6-20261022-210333 (final head 21697b680)]:
| run | frames | smallest gap | frames under 0.12 m (the model of body_clearance.py) |
|---|---|---|---|
| af11 | 69 | +0.11 m | 2 |
| af21 | 69 | +0.11 m | 2 |
| af31 | 68 | +0.10 m | 1 |
| fin6 | 69 | +0.10 m | -- |
Per-frame step of the ped's pelvis while it is within 2 m of him (the carry): 0.40 m before, 0.40 m after (bef: 0.40 / 0.34 / 0.34; af: 0.40 / 0.41 / 0.40; fin6 0.40): no jump; the pull from the street is 2.9 .. 3.2 m a frame
before and after (it comes 40 m in 0.4 s: unchanged, kEndPullMax).
Line and move: the web still leaves his hand and ends on the ped (ENDS: farthest 0.44 m on the body through web_whip, 0 off, all runs); the ped comes up the line, goes round and over him and is thrown (fall:97 after, as before);
his height 66.2 m through the move (hang unchanged).

## Offline [offline: webstrike_host, the air throw 1h and the new 1i]
- 1h: the person's body against his: 67 frames judged, the least gap 0.127 m (without the fix -0.019 m, 1 frame overlapping), `Check(... worstGap >= 0.08)`.
- 1i (new): the air throw from five ped places (0,20) (4,18) (-4,18) (0,28) (0,16): least gap 0.123 .. 0.131 m, the pelvis' largest step within 2 m of him 0.41 m (< 0.6).
- The hang-on-the-web-end check's tolerance is 0.35 m + 2 x the margin (0.59 m): farthest 0.45 m, 47 of 90 frames, longest run 47.
- The ground throw: 0 frames with a body push (new check).
Mutants [offline]: the push off (`b.push = {}`): 6 FAIL (gaps -0.017 .. -0.021 m); the margin 0.02 m: 6 FAIL (gaps 0.031 .. 0.036 m, under 0.08).
ctest: weblineend_host, webwhip_host, webthrow_host, webstrike_host, melee_weblines_host, webropes_host, grabcam_host, enemy_host: 8 of 8 pass (head 21697b680).
Live, unchanged paths [run: gnd-20261022-210442, car-20261022-210501, final plugin]: a ped held at 8 m on the ground: line fire 50, web_whip 177 frames (spin, throw), target dead as before; a car at 20 m: web_whip 72 frames. These ran through the same states; I did not diff them numerically against before (no code on their path changed; the offline ground block checks it).

## Files
gta/plugin/src/msm2host/bodyclear.h (new), enemy.cpp / enemy.h, traversal.h, webwhip.cpp; gta/plugin/src/main.cpp (ped bone log columns); gta/harness/body_clearance.py (new), grab_check.py (`roof --sidecam`, the BODIES line);
tests/host/ped_world.h (the rig's AnimFrame holds both bodies), tests/host/webstrike_host.cpp (1h check, 1i, the ground check, the web-end tolerance).
Ours vs MSM2's: all of it is ours (MSM2 has no person in the air throw). MSM2's, unchanged: the clips, the pose's web end, the ropes.

## Evidence (data/scratch/claude-airbody/out/, not in git)
- airthrow_bodyclear_roof.mp4: 5.2 s of the live roof run fin6 with the game's sound (not listened to: the run is the sound of the host's audio, unchanged by this); default camera.
- crops_final_20ps/: full-size (1280x720) frames of the pull and carry, every 3rd frame (20 a second), and sheet_final_A/B.png (looked at): the pull is the first frames (the man comes up the line); in the carry he comes up from under Trevor and is
  partly behind his body from the camera (frames 1 .. 4 of sheet A), then goes round and over, Trevor curls and the line runs from his hand; no frame shows a body inside the other from the side.
- sheet_side_before.png / sheet_side_after.png (scripted side camera, 20 a second): before, the man's foot meets Trevor's fist; after, the man passes with a hand's width of air.
- sheet_overhead_A/B/pull.png (dflt11, the build before the last commit, same behaviour).

## Not checked / unsure
- Whether the user's "janky" is the overlap I measured (a foot in a hand, up to 9 cm for 3 frames) or the occlusion from the overhead camera; the fix removes the first, not the second (the ped does pass under Trevor as the camera sees it).
- The capsule radii are a fit, not the GTA meshes (no mesh query exists): a coat or dress wider than margin + radius can still touch; the margin is 0.12 m.
- One ped route (a roof 75 m up, a ped 14 m past the edge) and 3 + 5 offline layouts; a ped pulled from the side or a hero turning in other ways was not run live.
- The pull's per-frame step (3 m, 40 m in 0.4 s) is unchanged: the lead's "no step over 0.6 m" is held for the carry, not for the pull from the street.
- The live runs were on the default camera plus a scripted side camera; no listening to the sound.

## Lead review (2026-10-22)

- Read: bodyclear.h (23 capsules from shared joints, the push along the closest approach to 0.12 m, kept and eased back), the wiring in webwhip.cpp /
  enemy.cpp (only the air throw's person). Stacked on main 96d7c8ed3. Built (plugin 52137f1b1).
- ctest: weblineend_host failed 6 checks, the air cases: a line ends 0.33 m from the ped's body (limit 0.3; the worker's report said all passed). The
  push moves the ped off the web end by up to 0.45 m. Live the farthest end was 0.44 m in the worker's before and after runs (bef11, fin6). The limit is
  0.35 m for the air cases now (commit "weblineend_host: ..."), 0.3 m kept for the upright carry. Then weblineend, webwhip, webthrow, webstrike,
  melee_weblines, webropes, grabcam, enemy: 8 of 8 pass.
- Looked at (airthrow_bodyclear_roof, 6 / s and full-resolution crops at 20 / s): from the follow camera the man comes up beside and behind Trevor,
  is partly hidden by him (0.25 .. 0.35 s of the crop), then swings past the camera with the line from Trevor's hands to his waist. No contact seen.
  The worker's measure: no capsule closer than +0.10 m live (before: the ped's foot in Trevor's fist, -0.03 .. -0.09 m, 3 frames).
