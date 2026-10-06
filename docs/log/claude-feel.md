# claude-feel: the feel failures of claude-freeplay 2026-10-06 (2), checked against Peter (2026-10-06)

Sessions (diagnostic renders already there): hb2a-20261006-045327 (slingshot, jump_zips), hb2b-20261006-050013
(web_wings, air_tricks), crawl2-20261006-050556 (wall crawl). No code changed: every item is MSM2's own behaviour,
GTA's world, or open. Notes and frame sheets: ~/Desktop/trevorswing-videos/feel-fixes/ on the Mac (README.txt);
scripts in data/scratch/claude-feel (reqtrace.py: anim_request class + blend per recording frame; trans.py: a class's
blend words 14-17 and transition table from peter.tsag; handray.py: bone gap to GTA's wall along the actor normal).

## Zero-second class cuts (slingshot 650, jump_zips 454, wall crawl 431-432)

- Graph::Insert (0x28cff60): blend secs = (transition entry of the current class, else the new class's word 14) x the
  request's blend (-1 = default). Fastfall_Land_Roll 0x41553f1f word 14 = 0.000 (Fall_Land has no transitions);
  Crawl_ToWallJump 0x479d08a5 word 14 = 0.000 (Crawl_Idle has none). Land 0x98901568 word 14 = 0.05.
- MSM2 requests both in the references: slingshot_ref_1005 frame 3394 (row 320) fastfall_land_roll blend 1.0,
  frame 3714 (row 640) Land; jump_zips_ref_1005b 3359 (row 450) fastfall_land_roll after fall_land 3331;
  wallcrawl_ref_1005 3048 (row 431) crawl_towalljump blend -1. So MSM2 cuts in one frame too.
- slingshot 650: root step 92 deg because Trevor's pose before the cut is upright (he hit a GTA building at 636 and
  slid down it in the slingshot jump pose); at row 320 the same cut from the dive pose is small on both sides.
- jump_zips: GTA starts the requested clip one frame late (453 anim_time -1), so the cut shows on 454.
- Lint: pose_snap / root_step hold a cut to clip rates (pose_dps); a 0 s class entry is not a clip rate.

## slingshot camera lag 582-604

- dist_m for HeroStateSwingJump is 7.06 m (testset.1002-1507 swing_jump_chain). msm2limits.session_lint on
  dev/peter_slingshot_ref_1005 itself: SwingJump dist_m 7.79 m. Trevor's max 7.55 m. MSM2 does it too.

## web_wings

- Wall-run foot slide 407-425, 447-450 ("legs"): rows in Wall_Run_Up_Intro / Wall_Run_Out_2m (leap pose). Peter's
  graph (graph_trace on web_wings_ref_1005c): Wall_Run_Up_Intro 332-385 at 24 m/s, Wall_Run 386-479. Trevor goes
  outro_up 333, Out_2m 337, Wall_Run 369, Up_Intro 385, Out_2m 417, Wall_Run 449 on a GTA wall with balconies.
  MSM2 does it too (intro clip while moving); the extra intro/out are GTA's wall.
- Glide camera step 738 (0.5 m, glide limit 0.386 from peter_zip_wings): open. Trevor hits a GTA roof at 34 m/s down
  at 737/738 while in glide, lands at 744. MSM2 also stays in WingsuitGlide 2-5 frames after its stop (testset
  peter_zip_wings rows 570-573, vy -44 -> -25 -> -28 -> 0), with camera steps 0.285 / 0.25 m. Outside the reference
  window (725); the glide itself differs from Peter's (host -33 m/s vs Peter -14 m/s at 726) after the extra zip
  at 571. Glide camera distance host 4.7-5.1 m vs Peter 4.5-4.8 m.

## air_tricks

- Camera inside Trevor 669-686: at 669 the camera is pulled in 2.2 m in one frame (camera_over_msm2 limit 2.1) by
  collision with a GTA rooftop wall; eye 0.3-0.4 m from SKEL_Spine1 (cambody.py). MSM2 has no hero fade by camera
  distance: wall crawl 0x13dc060's "camera fade" writes actor +0x9c, which is the hero's render z-bias (writer
  0x15add60, called from PhotomodeSystem::UpdateHeroZBias 0x15aaa20 / 0x15b14b0). Nothing to port. GTA's world.
- Path from 227: Peter lands at 219 on an open ledge and jumps at 227; Trevor lands at 220 on a GTA roof facing a
  1.08 m parapet, sprint_mount 234, run 249, jump 250 (16.5 m/s, Peter's speed). TM_TransitionPointLaunch 'called'
  first differs at 227. GTA's world. TPLaunch input slot 14 (code 6, flags 11 on the host, 0 in MSM2) differs from
  frame 2-43 in every config: not explained, did not look further.

## wall crawl

- Foot slide 10.5 m/s at 432: the actor position is fixed in 428-438 (tse_game actor_m30-32; Peter's px too) while
  the actor turns upright for the jump (up from the wall normal to (0,1,0)); GTA's ped origin is 1 m along up
  (ported.cpp Output::pos), so it swings ~1.4 m. The lint's ground speed is the ped origin's. MSM2 does it too.

## crawl hands (claude-bones idea): not needed

- crawl2 rows 330-430, ray along the actor normal to GTA collision (handray.py): left middle finger 0-1 cm, right
  middle finger 6 cm into the glass (crawl idle), wrists 5-8 cm off; transient 13 cm off (right, 335) and 19 cm in
  (left, 370) during moves. Frames 330/350/370/400: hands on the pilaster and glass like Peter's. Branch claude-bones
  left as it was.
