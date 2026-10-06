# claude-swingkick-sbs

Side-by-side config for the swing kick (gta/harness/sbs/peter_swing_kick.json) and a baseline diagnostic render of main
before the kick's web line is ported. Scratch data/scratch/claude-swingkick-sbs (run_gta.sh, render.sh, out/).

## Reference: testset/swing_kick (testset.1005-0709, script_start_frame 3968)

Peter starts perched on the peter_tower spire (BeamIdle, pc_bil_check and the camera hooks are recorded), so the config
uses start_perch like the other Peter openings, not seed_takeoff. Hero states by script row:
- 34 Jump (perch jump), 56 Fall, 63-105 HeroStateMeleeAir (ComboAir1 windup), 105 Fall, 179 JumpLandIdle on a roof
  72.7 m below: the first X hold does NOT reach HeroStateMeleeTweakSync and shows no web line.
- 223 / 340: ground jumps into MeleeSynced on enemies (no kick).
- 482 Jump, 504 MeleeAir, 509-520 MeleeTweakSync (swing kick into WallGrasp 520), wall crawl 546-603, 606 Jump,
  617 MeleeAir, 622-668 MeleeTweakSync, 668 Fall, 703 JumpLandIdle on the street. 509 and 622 are the only kicks in
  rows 0-1534; both draw the web line from the right hand to a point above (video rows 512-518, 630-668).
- Window 0-715 covers the perch jump, the landing and both TweakSync kicks. The reference has 11 missing frames in it
  (0, 4, 30, 37, 58, 61, 73, 81, 94, 162, 338): only a diagnostic render is possible.

## Spot

sbs_spot.py had no check kind for MeleeAir / MeleeTweakSync / MeleeSynced (b06212007 adds them). Spot search ran over
rows 0-215 (the part the host can follow), then spot_follow on all 40: every perch leaves Peter at the same rows (velocity
62, state 71, 0.5 m at 76), so the perch is claude-sbs's rerank pick (2 m to 101, no camera compression).

## Baseline GTA run (sbs-20261006-015420, main d594b220a + config)

Host: melee_air 62, swing_kick 71-142 where Peter stays in MeleeAir (air.cpp checkWindup STAND-IN: kicks 0.2 s into the
windup while melee is held), lands 195, GTA's high-fall get-up 212-~330 eats the 223 jump; swing_kick 365, 510, 538,
dodge_to_wall 527 / 548, wall_crawl 614. Plugin log `line` is 0 on every row: no kick web line.
sbs_diff FAIL from class 57 / clip 58 / velocity 62 / state 71; feel FAIL (landing_falls 212-225, 470-501, 602-612,
camera step 2.3 at 513). Render data/gta/sessions/swingkick-sbs-20261006-015420/sbs_peter_swing_kick_diagnostic.mp4,
sheet data/scratch/claude-swingkick-sbs/out/sheet_swingkick-sbs-20261006-015420.jpg.

Re-run: `cd <worktree> && GTA_INSTANCE=gta5b python3 gta/harness/session.py --owner <owner> --name swingkick-sbs
gta/harness/sbs_host.py run gta/harness/sbs/peter_swing_kick.json` (boot builds the plugin from the worktree HEAD), then
`data/scratch/claude-swingkick-sbs/render.sh data/gta/sessions/<session>` (holds STOP files aside under a trap; runs
`sbs_host.py render <session> peter_swing_kick --diagnostic`).
