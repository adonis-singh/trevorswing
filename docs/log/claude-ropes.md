# claude-ropes

Owner: claude-ropes (Claude), worktree data/worktrees/claude-ropes, scratch data/scratch/claude-ropes.
Workstream: (1) the hero rope manager's clip rope events (HeroRopeAttachEvent / HeroRopeReleaseEvent) from every hosted
state, with the HeroRopeConfig assets the host did not support; (2) the host test debt on main.

## 2026-10-06 Rope events: which clips, which settings (data/scratch/claude-ropes/rope_clips.py, rope_clips.txt)

- Peter's graph (the install's animsets): 62 classes, 71 clips carry HeroRopeAttachEvent 0xe6c77d1f / HeroRopeReleaseEvent
  0x9fe82ed8. 24 attach events name a HeroRopeConfig asset (field 0x0de76c9f, the .config path's crc32), three configs:
  - configs/hero/hero_meleerope.config (7 events): WAM_KnockBack (aggro_melee_webdropkick_miss, 2), PileOn_Fail
    (aggro_groupattack_grabfail_slam, 2), Vehicle_Car_Driver_Takedown (3);
  - configs/other/RopeConfig_FastTaut.config (3): Wall_Run_Up_WebTunnel (2), Dodge_Electro (1);
  - configs/other/RopeConfig_HeliAttach.config (14): the heli_* web clips (helicopter fights).
  Miles' graph has the same three (miles.tsag: 7 / 3 / 14).
- Events without an asset (the kind's config, Hero vf+0x80 0x10e99f0 by HeroMacroState): Dodge_Air (5), the twelve
  Trick_* classes (air tricks), Wall_Run_Corner_ToWallRun_4m (2), Sandman_Air_Dodge_Shot, Change_Into_Peter_Intro_01,
  Webzip_Outro_To_HeroSwap, the car / truck / helicopter takedowns and knock-off recoveries, Giant_BigKill, PileOn_Heavy_Escape;
  release-only events on WAM_WebEjection(02), WAM_Kill_AtG_Miles_1, Veh_*_WebEjection.
- What MSM2 does with them: 0xaae010 releases the hand's kind-7 rope and creates a new one (slot = AttachHand, delay =
  AutoReleaseTime); with +0x144 set it resolves the asset through 0x3093c20 (the loaded-asset table 0x9f0c528, entry kind 4,
  +0x30 a HeroRopeConfig by type id or IsA), the same lookup StateLineCalls::RopeAsset ports. The rope then runs the rope
  update 0xaafef0 / tracking 0xaaea70 on that config (radius, knots, extend / coil / taut timings, sine waves, release),
  already ported and oracled over random configs (webline_oracle fills the whole RopeConfig).
  The configs' values: hero_meleerope thin (InnerRadius 0.004, knots every 0.03-0.05 m, sine amplitude 0.04, extend speed
  50), FastTaut fast (extend 150-300 m/s within 0.1-0.2 s, taut 0.1-0.2 s, 64 points), HeliAttach slow and long (extend 40,
  up to 0.4 s, taut 0.233-0.333 s, 96 points, amplitude 0.17).
- Recorded in the 10-05 test set (rope_births.py over all 34 sessions, births_testset.txt): kind-7 ropes only in the
  AirDodge / TraversalDodge (air_dodge), HeroStateAirTrick2 (air_tricks 4526/4527/4645/5918/6748, peter_air_tricks 4542)
  and HeroStateWallRunAnimToWallRun (swing_walls 5106/5109); none with an asset config. The only WebLineEventManager lines
  (acquire from 0x1034476) are the swing kick's.

## Ported / hosted

- Ported::deliverEvents routes both events whatever the state (was: only while a dodge ran). Ported::ropeEvent resolves
  the asset (HeroRopeConfigOf, swing_anim_graph.cpp: crc32 -> crc64_path id) through WebRopes::asset;
  WebRopes::ropeAttach takes the config.
- webline.tswl2 (gta/plugin/tools/webline_tuning.py) builds the three configs from their .config like the three
  StartWebLineEvent ones (reflected HeroRopeConfig fields over the recorded defaults; none sets RopePhysics, so the
  default sway). The first three are byte-identical to the old file. The tool compared recorded HeroSwingConfig ropes with
  the .tst byte for byte, pointers included, so it no longer ran on a current test set; it now compares the reflected fields
  (point_launch's ropes differ only in the +0x158 / +0x188 pointers). Run: webline_tuning.py data/gta/tuning/webline.tswl2
  data/gta/tuning/high_swings.tst dev/webline-3 testset/point_launch (wallruncrest recorded there: equal in all 76 fields).
- graph_data.py: AutoReleaseTime is a float member; aggro_groupattack_grabfail_slam stores integer 2, which the tsag kept as
  the bits 0x00000002 (MSM2's deserializer converts it to 2.0). peter / miles.tsag reinstalled (only those two fields).
- Exe oracle: webline_oracle "rope events" now passes HeroRopeConfig asset refs (none, the table's ref, another ref; entry
  kind and type id random): 23,778 attach / release pairs releasing a rope, 15,265 attaches with an asset, 0 mismatches.
  Mutation (port passes 0 for the asset): 4 mismatches.
- Host TM input: InAirTrick (0x36743d0) answers the AirDriver's trick state (was false: "the host has no air tricks").

## GTA check (gta5b, ropes1-20261006-143912, renders --diagnostic)

- Six configs: peter_air_dodge_perch, peter_wall_dodge_perch, peter_air_tricks_perch, peter_fall_landing_perch,
  web_wings_perch, corners_turns_perch. Kind-7 ropes in the per-line log (sbs_<cfg>_webs.csv): air dodge 4171-4290 (host
  air_dodge) and 4306-4422 (traversal_dodge); wall dodge 5783-5935 (traversal_dodge). No other config has a kind-7 rope.
- Looked at: air dodge rows 143 (web from the left hand to the roof on the right) and 282-289 (web down to the roof); wall
  dodge rows 272-296 (splat on the wall by his hand through the jump dodge), as Peter's. Air tricks rows 720-729: Peter's
  AirTrick2 web; the host takes melee_air -> swing_kick -> dodge_to_wall on that X, so no trick and no trick web.
- Which hosted moves lack webs vs Peter in the side-by-sides: the zips, swing lines, slingshot, swing kick and dodges have
  them on both sides (jump_zips and air dodge sheets checked). The air trick web is missing because the host does not do
  the trick: X gives melee_air in every jump / fall tried (tse_game at the air dodge perch, data/scratch/claude-ropes/trick:
  X 5-80 frames after a perch jump or drop: melee_air every time). AirTrick2's clip events are routed now; the trick vs melee
  choice is the WAM / trick-mode arbitration (TM +0xb01 / +0xb02), not this workstream. The wall run corner clip
  (Wall_Run_Corner_ToWallRun_4m, MSM2 swing_walls) is in no side-by-side config. Perch takeoffs: no web on either side.
- Mac: ~/Desktop/trevorswing-videos/ropes/{air_dodge,wall_jump_dodge,air_tricks}_DIAGNOSTIC.{mp4,txt}, _sheet.png.
