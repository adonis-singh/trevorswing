# claude-pointlaunch: point launch never fired, wings model gone after a zip (2026-10-07)

Branch claude-pointlaunch. Scripts in data/scratch/claude-pointlaunch (ans.py / slot.py / ansframes.py: decode the
host's answers.bin; fit2.py: the prompt rule on MSM2 recordings; slotcmp.py: host vs MSM2 slot 14 split by target
selection; pl_check.py: the GTA session script; plugin_build.sh: the plugin from this branch at -j4).

## 1. Point launch (L2+R2) never fired

User's log data/gta/ctl/pl1.csv + pl1_answers.bin: 32 L2+R2 presses, none led to point_launch. play1 (2026-10-05)
had 17 point launches.

Cause: slot 14 of the input object was empty on every host frame. pl1: 25,359 TM_TransitionPointLaunch calls,
slot 14 flags 0 on all of them; play1: flags 0x0b on 62,945 of 69,824. TM_TransitionPointLaunch launches only when
slot 14's id is the target's id (or slot 4, flags bit 10, +0xba86), so nothing launched. The perch targeting did
select targets (pl1: 3,242 gather frames with Target.Selected 1, e.g. 1419 / 1381 / 10477 during the presses).

Why: claude-lint's change made the stand-in Ported::promptFrame write the slot only while Target.Selected. promptFrame
ran at the start of the frame; the targeting's issue at the end of the frame before (IssueSweeps, port/launch/issue.cpp)
clears Target.Selected, and the resolve that sets it again runs after the states. So promptFrame always saw 0. The
offline numbers in docs/log/claude-lint.md section 2 ("host 0, msm2 6") were this, not GTA geometry.

Fix (commit "Point launch: port the button prompt manager's slot 14"): the stand-in is gone; the point-launch part of
MSM2's button prompt manager update 0x104eaa0 is ported (port/launch/prompt.cpp, msm2/launch_prompt.h,
docs/re/pointlaunch.md section 6c) and runs on the host after the perch targeting's resolve, before its issue (both
frame paths in ported.cpp); the next frame's TM reads it, as in MSM2.
- Perch prompt in slot 0xe when TM +0xa28 == this frame (TM_TransitionPointLaunch stored it, or 0x1139bb0 stamped it)
  and the resolved target is selected and (+0x7c4 bit 0 clear, or kind 2 and bit 1 clear). Code 6 / 0x25 / 0x6d,
  priority 6 / 4, icon 0x24 / 0x20 / 0x41 from the path flags, position = record +0xd0, flags 0x0b when shown.
- Wall run top crest: TM +0xa44 == this frame and the wall probe's contour 1 result ok: slot 5 and +0xba86 = 1, and
  no perch prompt (this is claude-lint's "+0xba86 during WallRunMove"; the host never set it before).
- The other prompt sources that can take the perch prompt's place (tunnel, VentOffer, ZipToWallMarkup, drag,
  ZipToGround, chase targets, interaction focus, hidden UI) do not exist in LS.
- The TM +0xa28 test explains claude-lint's 33 unexplained SwingJump frames (selected target, slot empty):
  TM_TransitionPointLaunch returned before storing +0xa28 on the frame before.

Checks:
- fit2.py on 16 MSM2 references (dev/*_ref*): slot 14 equals the rule on every frame (13,000+ frames; list in
  pointlaunch.md 6c).
- New difftest launch_prompt (tests/launch/prompt_test.cpp) on tests/testset.txt (testset.1005-0709): 34 sessions
  PASS, 0 mismatches (flags, id, +4, position, priority, code, icon, +0x24, +0x28 of slot 0xe and +0xba86).
- Offline tse_game answers (claude-lint's offans.py, same pads; data/scratch/claude-pointlaunch/ans_new):
  air_tricks, slingshot, wallcrawl, web_wings, jump_zips. The host's slot 14 follows the host's own rule on every
  frame (638 / 600 / 383 / 503 / 545). Against MSM2, by frame: where the frame before's target selection agrees,
  slot 14 agrees on 306 / 570 / 328 / 221 / 443 frames and differs on 15 (air_tricks only: frames where the TM is
  called on one side only); every other difference is a frame where the host's LS targeting selects and MSM2's does
  not (or the reverse): 248 / 29 / 40 / 262 / 102. answer_diff "input slot 14" now differs on 263 / 29 / 40 / 262 /
  102 frames (before: 150 / 58 / 10 / - / -, when the host's slot was always empty, matching MSM2's empty frames).

GTA, gta5b, plugin 6218bed7e (sessions data/gta/sessions/pl-check2-20261007-115546, pl-check3-20261007-120007;
L2+R2 tapped 6 frames every 20 at the spots where pl1 had a selected target):
- air_a (falling at 144, -876, 92; pl1 44985's target): point_launch at frame 3219, landed perched (beam_idle) at
  133.0, -851.9, 73.8, the target.
- air_b (138, -904, 108): point_launch 3593 -> beam_idle 3692 -> point_launch 3694 -> beam_idle 3784.
- air_c (-188, -994, 68): point_launch 4093 -> beam_idle 4199 -> point_launch 4213 -> beam_idle 4287.
- pl-check1 (L2+R2 held from before a target was selected): slot 14 set (flags 0x0b, id 1741) from the frame after
  the selection, no launch: the chord gate wants a press inside its window, as in MSM2.
- Ground: ground_c (idle at -33.8, -1091.7, 34.1, pl1 56693's spot): point_launch from idle at frame 4100 ->
  beam_idle 4187. ground_a / ground_b / ground_a_run: the perch targeting found no candidate (perch_count 0), so no
  prompt and no launch.

MSM2 does point launch from the ground: HeroStateIdle vf20 0x1363bf0 and Run 0x1304320 call TM_TransitionWebZip
(2 / 0x102), which runs TM_TransitionPointLaunch +0x400 every frame, and HeroStateAimModeIdle vf20 0x1357600
runs Idle's vf20 (docs/re/webzip.md, abilities/slingshot.md). The host already did this (groundLaunchCheck,
08fccc1af); the ground presses in pl1 failed because nothing was selected (perch_found 0) and because the slot was
empty anyway. MSM2's own ground references select perches while standing (peter_ground_flat_ref: HeroStateIdle with a
selected target on 316 gather frames).

## 2. Web wings model gone after a web zip

pl1 49300-50300: glide (wings 8) -> zip 49361 -> swing_jump 49394 -> glide 49451 with wings_drawable 0 until the next
zip at 49460, then glide 49529-50227 with 0 again.

Cause: HTM 0x11396f0 (the state change, which runs the tracker callbacks a glide's exit into a web zip registers,
0x1436ff0 / 0x1436f70) runs before the new state's OnEnter (docs/re/swing-camera.md: the change callback 0x36746af
before OnEnter 0x36746db). Ported::glideEnter ran stateChange after WingsStateEnter. On glide -> zip -> (swing jump) ->
glide the callback's hide (WingsSwingJumpHide / WingsZipHide: 0xf33320(tracker, 0, delay)) came after the glide's
0.3 s show request on the same tracker timer (+0x30c, +0x76e bit 1) and replaced it, so the show never happened. A
fresh deploy (no callback pending) showed the wings normally. glideEnter is the only path into the glide, and the
glide's OnEnter is the only OnEnter that requests the wings mesh.

Fix (commit "Web wings: the glide's state change runs before its OnEnter"): glideEnter runs stateChange first, then
the glide's OnEnter (wings_.enter, WingsStateEnter), as MSM2 orders them. The tracker timing is then MSM2's: the last
request wins, the wings show 0.3 s after the glide entry.

GTA (script pl_check.py wings_a at pl1 49250's glide; same script on both builds):
- Before (gta5, main's plugin a2eab67c5, data/gta/sessions/pl-wings-before-20261007-120315): glide 3526, wings 8 at
  3543 (+284 ms), zip 3577, swing_jump 3592, hidden 3606, glide 3636 with wings 0 until the next zip at 3767.
- After (gta5b, plugin 6218bed7e, data/gta/sessions/pl-wings-after-20261007-120842): glide 3410, wings 8 at 3427
  (+284 ms), zip 3460 (A held: zip kind 4, hide 0.25 s), hidden 3474, swing_jump 3475, glide 3519, wings 8 at 3536
  (+283 ms), shown until the next zip at 3651.
- First deploy and the glide's exit into a fall (pl-check2 wings): shown 300 ms after the glide entry, hidden 233 ms
  (14 frames, the 0.25 s HeroStateJump delay) after the fall entry.

## Handoff

- Merge queue: the two fix commits, the launch_prompt test fix and this log.
- Not done: the ground spots ground_a / ground_b / ground_a_run had no perch candidate at all on the host
  (perch_count 0) where pl1 had one while running in from GTA; the perch targeting's ground inputs (TargetingView
  from the zip targeting context on Idle / Run frames) were not checked against MSM2 here.
- No game lock held, no unit left running.
