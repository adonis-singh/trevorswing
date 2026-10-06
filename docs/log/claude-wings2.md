# claude-wings2: "in MSM2 he can fly up after gaining a little speed, way harder in GTA"; the web wings model (2026-10-06)

User (feedback part 9, verbatim): "first of all, give him the web wings model, if possible. second dude I really feel like
in msm he can fly up after gaining a little speed from web wings and it's way harder to do that in gta."

## 1. The climb: cause found (host bug), fixed in debef4a33

- The glide's displacement was right, the ped's position was not. In play3 (the user's live log, 52 glides) the ped
  falls 30-37 m/s in the late glide while its velocity says climbing (glide 90487, t 4.25-4.76 s: vz +5..+16 m/s, z
  61.9 -> 45.1 m; also 21678, 47243, 103137). The host places the ped at the mover's position after the mover job.
- Cause: HeroStateWingsuitBase's state OnEnter 0x1436430 (called by the glide's vf11 0x14368f0) sets mover +0x77c |=
  0xa0 (0x119e1c0); its OnExit 0x1436490 clears it (0x119e210). With +0x77c 0x30 clear, MoverStandard vf22 0x350f230
  runs the mover's own fall (gravity +0x61c = -10 m/s^2 down to vyMin +0x620 = -60 m/s) on top of the state's move.
  The host ported the driver's OnEnter/OnExit but not this state-level pair, and the fall's OnExit clears 0xa0, so the
  host's glide ran with flags2 0x8000 and the mover's fall added -10 m/s per second up to -60 m/s.
- MSM2: on every glide frame of testset web_wings (ct_update mover dump, 763 frames) +0x77c = 0x80a0 and vyLimit +0x718
  = 0. Host before the fix (tse_game, debug print): fall frames 0x10008020, glide frames 0x00008000, vyLimit -4.2,
  -8.3, ... -60.
- Fix: msm2::abilities::WingsStateEnter / WingsStateExit (port/abilities/web_wings.cpp), called by the host's glide
  enter and exit. tse_game Maze Bank probe after the fix: dz/dt = vz on every glide frame.
- The difftests are unchanged by it (abilities_web_wings 34 sessions 407,919 checks 0 mismatches; abilities_wings_host
  34 sessions 210,574 checks 0 mismatches; tracker_frame 290,097,426 checks 0 mismatches): none of them runs the mover
  job after the glide.

## 2. Climb numbers

### GTA host, Maze Bank (tse_game, the plugin's traversal code, no GTA): before vs after, 60 and ~100 fps

Pad (gta5b-free, offline): in the air at (-75, -780, 326) beside the roof, RT enters, Y deploys 0.3 s later, stick
forward D s (dive), then full back 6 s. Pull speed = the glide speed when the stick goes back; climb = highest point
after the pull minus the lowest point between the pull and it (and minus the pull height). data/scratch/claude-wings2/sweep.

| dive s | pull speed m/s | before (main): gain after the pull | after: climb over the low, peak over the pull height (s after the pull) | after, play perks (save,WingsuitDrag) |
|---|---|---|---|---|
| 0.0 | 12.1 | 0 m | 0 m, 0 m | 0 m, 0 m |
| 0.5 | 19.0 | 0 m | 0 m, 0 m | 0 m, 0 m |
| 1.0 | 25.3 | 0 m | +8.4 m, +0.9 m (3.5 s) | +9.4 m, +2.0 m |
| 1.5 | 27.6 | 0 m, street (z 36) at 7.5 s | +12.4 m, +3.7 m (3.0 s) | +13.7 m, +5.1 m |
| 2.0 | 33.1 | 0 m, street at 7.5 s | +26.6 m, +8.8 m (3.4 s) | +28.9 m, +11.2 m |
| 2.5 | 39.7 | 0 m, street at 7.3 s | +38.0 m, +12.2 m (3.6 s) | +41.7 m, +15.8 m |
| 3.0 | 45.5 | 0 m, street at 7.2 s | +46.0 m, +19.0 m (3.6 s) | +50.8 m, +23.7 m |
| 4.0 | 54.7 | 0 m, street at 6.3 s | +60.8 m, +32.0 m (3.7 s) | +68.6 m, +39.4 m |

(dt 0.0098 s shown; dt 1/60 differs by at most 0.6 m.)

Real GTA (gta5b, 60 fps, session wings2-after-20261006-114011 / wings2-before-20261006-114322, gta harness pad
mb_glide.py: the same pad with a 3 s dive, play perks): after: pull at 46.7 m/s (z 269.0), low 241.8, peak 293.7 2.7 s
later: +51.9 m over the low, +24.7 m over the pull height, still gliding at 235 m after 11 s. Before: pull at 3.0 s, no
gain, the ped falls 20-63 m/s while pulling and lands in the street (z 35.8) after 7.25 s.

- dt 1/60 vs 0.0098 s (the user's ~100 fps): within 0.6 m and 0.05 s everywhere (the physics was already
  frame-rate independent, claude-wingsfeel).
- Before the fix, no pull at any speed gained height, and every glide from 323 m reached the street (z 36) in 6-7.5 s.
- Pulls in the first ~0.7 s after the deploy do nothing in either game (the pitch authority ramps from 0 at 0.66 s
  to full at 1.5 s, S +0x148/+0x14c); a pull from 12-19 m/s within that window gains nothing.

### MSM2 (real game), the user's style: swing, release, deploy, dive, full pull

Takes (harness/present_reference.py, save peter_tower): the high_swings opening (perch, jump, first swing, swing
jump), Y deploys, stick forward D s, full back 4 s. data/recordings/dev/wings_climb_d000, _d150, _d225 (_d075 web-zipped
after the swing jump instead of deploying; MSM2's opening is not frame-exact between takes).

| take | deploy speed | pull | pull speed | climb over the low | peak over the pull height | updraft frames |
|---|---|---|---|---|---|---|
| d000 | 28.5 m/s (y 135) | at once | 27.3 m/s | +7.0 m | +4.1 m (4.1 s after) | 0 of 295 |
| d150 | 29.2 m/s (y 134) | 1.56 s | 26.1 m/s | +9.4 m | +0.9 m (2.9 s after) | 0 of 494 |
| d225 | 29.8 m/s (y 130) | 2.28 s | 34.8 m/s | +30.1 m | +8.8 m (3.5 s after) | 0 of 491 |

- Earlier recorded MSM2 glides (testset.1005-0709 web_wings, ww_update dumps): pulls from 48.5 m/s +33.8 m over the low
  in 2.3 s, from 45.0 m/s +38.1 m in 2.2 s; glides entered at 25-37 m/s without a dive gained 0-3 m.

### Comparison

- Same pad as MSM2 d150 in GTA (sbs config gta/harness/sbs/wings_climb_d150_perch.json, the high_swings_perch spot):
  after: pull at 26.6 m/s, +11.1 m over the low, +3.0 m over the pull height, still gliding at the window's end
  (MSM2: 26.1 m/s, +9.4 m, +0.9 m). Before: pull at 35.4 m/s (the mover's fall in it), no gain, the glide lands in
  the street (z 30.9) 3.1 s after the deploy.
- MSM2 d225 (34.8 m/s: +30.1 m over the low, +8.8 m over the pull height) vs GTA at 33.1 m/s: +26.6 / +8.8 m
  (play perks +28.9 / +11.2 m).
- Maze Bank, tse_game (same code, same speeds) and MSM2's recorded climbs agree in size: 45-48.5 m/s pulls climb
  +34..+38 m in MSM2 (testset web_wings), +46..+51 m in GTA at 45-46 m/s from a straight dive (play perks +4..+5 m).
- Answer: in GTA the pull-up never climbed (0 m at any speed); the cause was the host's glide running with the
  mover's own fall. With the fix it climbs as MSM2 does: a little from 25-28 m/s, +27..+69 m over the low from 33-55
  m/s.

## 3. Progression (perks): not a cause

- MSM2 has four wing upgrades, all perks (docs/re/abilities/skill-tree.md): WingsuitLift (lift x0.85 -> x1.0),
  WingsuitSteering (x1.05), WingsuitDiveBoost (boost when deploying from a dive) and WingsuitDrag (drag x1.15 -> x1.0).
  No other wing levels exist in the configs (data/re/traversal_perks.txt, skilltree.txt).
- The play build (gta/harness/play.sh) already runs `perks save,WingsuitDrag`: every wing perk MSM2 has. A save can
  only have fewer. Their effect on the climb (tse_game, `--perks`, new option): +4 to +8 m at 46-56 m/s pulls.
- The user's own save: none on this machine. Every MSM2 save here (prefixes msm2, msm2b, msm2-program; data/saves) is
  the savegameworld.com 100% save (author Di16_18) or the harness's copies of it (peter_tower 58aa10ee in all three
  prefixes); ~/Games/MSM2/unlock_psn_bonuses is the repack's PSN-bonus save from 2025-01-30. If the user plays MSM2 on
  a PS5 or another PC, his save is not here. ASK USER.
- abilities_wings_leveling fails on main for a different reason: "leveling" is the camera's TargetSettle 0.2 s after a
  fast deploy (0x143fbe0 -> 0x105fce0 slot 0, return 0x143fdcd), not upgrade levels. Only a fast entry requests it
  (carried vertical speed below -40 m/s, or -15 after a mode-2 swing, or TransitionData +0x41). testset.1005-0709 has no
  such deploy (web_wings 0, peter_zip_wings 0 requests; the older set had 3: web_wings 2, peter_zip_wings 1), so the
  test reads 0 requests and returns 1. No dev take has one either (web_wings_hfr_1006, web_wings_ref_1005c,
  peter_zip_wings_ref_1005c, wings_climb_*). The test set needs a glide deployed from a fast fall (msm2-harness owns
  the test-set specs; handed off on the board).

## 4. Updrafts, slipstreams, wind: not the cause

- LS has none of MSM2's placed lift content (docs/re/abilities/web-wings.md "Wind tunnels": 36 slipstream splines, 172
  box volumes, updraft volumes, wind generators, web tunnels).
- The user's style in MSM2 (my takes; tracker +0x771 bit 3 is the glide's updraft flag): d000 0 of 295 glide frames, d150
  0 of 494, d225 0 of 491; no HeroStateSlipstream entry in any. The earlier
  recorded climbs (web_wings 45-48.5 m/s) had no updraft either; 1 of 10 recorded glides resolved an updraft handle
  for 4 frames without a push (claude-wingsfeel). MSM2's climbs come from the pull-up.

## 5. Stick path (post-fix)

- No play log is from after the dead-zone fix (ac409e03e 02:56; play1-3 end 23:13-23:53 on 10-05), so there is no
  post-fix PS5 value distribution yet. In play3's glides (14,218 frames) the pitch stick is: full pull (ly <= -0.99)
  34.4 %, partial pull 11.6 %, zero 9.2 % (includes the |v| < 0.25 the old path dropped), full dive 23.9 %, partial dive
  20.9 %. His climbs use the full pull, which the old dead zone never touched: the stick was not the climb problem.
  With the fix the host reads the 8-bit ioValue before any dead zone (claude-wingsfeel section 3).

## 6. The web wings model (b3: 1b6b2e031)

How MSM2 draws them:
- Not part of the suit model. HeroWingsuitManager (shipped path: .data 0x99c9701 = 0x99c9702 = 1) spawns the actor
  characters/hero/hero_spiderman_webwings/hero_spiderman_webwings.actor (0x1162ec0, entity name "HeroWingsuit"), skinned
  to the hero's skeleton (167 joints, its own RT/LF_wingsuit joints on the chest); the suit's WingsuitLook picks the
  look (e.g. spiderman_blacksuit; Miles miles_webwing). Show 0x1162e80, hide 0x1162e40. (The other branch, debug byte 0:
  SkinManager mesh parts named "wings" on every suit model, 0x2b1e4b0.)
- Peter's default look: mesh with material hero_spiderman_webwings_advanced: 338 vertices, 528 triangles, a
  triangular sheet per side from the forearm (bind x +-0.51) to the armpit and down to the waist with a scalloped
  trailing edge. Texture hero_spiderman_webwings_advanced_c (BC7, 2048^2): light grey with a web of strands; its
  alpha: strands 255, the cells 161-250 (translucent).
- When: the tracker's 0xf33370 shows/hides it. The glide's OnEnter calls 0xf33320(tracker, 1, 0.3): shown 0.3 s after
  the deploy. Its OnExit 0x1436940: hidden 0.25 s after the exit into a HeroStateJump (fall, dodge jump) or a web zip of
  kind 4 (the zip button held), 0.01 s into combat choreo, else at once (swing, point launch, landing, plain zip);
  every web zip registers two state-change callbacks (0x1436ff0 -> 0x1436f70): into a swing jump it hides 0.25 s
  later. Ported (port/tracker/frame.cpp WingsMeshRequest, port/abilities/web_wings.cpp WingsStateEnter/Exit and the
  zip callbacks in Ported::stateChange). tse_game Maze Bank: deploy frame 27, shown frame 44 (0.283 s at 60 fps).

On Trevor:
- Approach: MSM2's own mesh, skinned per frame on Trevor's bones and drawn with DRAW_POLY. Chosen over a GTA drawable
  because a skinned drawable needs a custom ped component (a .ydd with Trevor's skeleton, installed into the game
  files, and component swaps to show/hide it), while the web drawer's path needs nothing installed, follows the
  host's show/hide timing exactly, and draws MSM2's actual geometry and web pattern. The cost: unlit (as the web lines).
- gta/plugin/tools/webwings.py (reads the player's MSM2 install) -> data/gta/tuning/webwings.tww: each vertex's skin
  influences expressed in 10 bone-segment frames (origin -> end joint along x in units of its length, y toward a
  reference joint, MSM2 joints and Trevor's bones by anim/bonemap.tsv); each triangle split where the texture's
  strands cross (to depth 3): 2700 pieces (958 strand), each with the texture's mean colour (scaled so the brightest
  piece draws white: DRAW_POLY is unlit and MSM2 shows the sheet lit near white) and alpha (178-255).
- msm2host/wingsdraw.{h,cpp} WingsDrawer: per frame GET_PED_BONE_COORDS of 13 bones, the 10 frames, the 338 skinned
  vertices, 2700 DRAW_POLY facing the eye; drawn while Output::wings, before the web lines, which get kWebTriBudget
  less the wings' triangles. Checked offline on Trevor's rest skeleton (anim/retarget.py FK): the sheet spans forearm
  to armpit to waist on both sides.

## 7. Side-by-sides and GTA runs

- In GTA the wings draw where they should (session log wings / wings_tris / wings_x..z: 2700 triangles a frame, centred
  on Trevor; a magenta both-sides debug build, wings2-dbg2-20261006-115726, showed them on his sides, and only the
  eye-facing winding draws). They read small: in Trevor's glide pose the arms are raised forward, not spread, so the
  forearm-to-waist sheet is narrow, and in grey they blended into his skin (hence the white scale).
- Observed, not fixed (pose, not wings): at the same script frames of wingsuit_intro_fromair Peter is level and
  belly-down, Trevor is pitched head-down with his feet up (sbs after, script ~431).
- Sessions: wings2-before-20261006-114322 (main 47f7dcf71, detached worktree claude-wings2-before),
  wings2-after2-20261006-120148 (89c060826); each: mb_glide.py (Maze Bank, 3 s dive) and sbs_host.py run
  wings_climb_d150_perch. Renders: <session>/sbs_wings_climb_d150_perch_diagnostic.mp4 (--to 688, the take's last
  script row). Copies with notes: Mac ~/Desktop/trevorswing-videos/wings-2/ (sbs_dive_pullup_BEFORE/AFTER,
  mazebank_BEFORE_vs_AFTER, mazebank_AFTER_fullres).

## Handoff / not done

- ASK USER: which MSM2 save he plays (none of his is on this machine).
- msm2-harness: a test-set glide deployed from a fast fall (abilities_wings_leveling has no case in testset.1005-0709).
- The wings are unlit (DRAW_POLY); the RT/LF_wingsuit joints follow Trevor's chest (MSM2's glide clips may move them).
- Not ported: the effect 0x1436490 spawns on the glide exit (hash 0x9e4ff0a), audio (claude-wingsfeel).
