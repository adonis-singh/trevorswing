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

## 2026-10-06 Test debt on main (head 0334cad98 / 2463a8e85)

- wallrun_host (2 mismatches "frame 0 Idle falls", "the fall's velocity is twice the wall normal"): stale test.
  2f2591919 hosted HeroStateWallRunIdle's TransitionWallCrawl (vf21: RT released, the probe's ledge point 0xf509c0, TM
  +0x520 from 0.75 above the wall point); on the box face it is taken, so the release climbs onto the wall instead of
  falling. The test now checks the crawl (point 0.75 m above the wall point, the face's normal) and the fall with the crawl
  declined (fall velocity 2 x normal, 0.25 s lock). 133 checks, 0 mismatches.
- state_ground_jump_oracle (247 mismatches in "0x110f620 calls"): real port mismatch, not data. FallData +0x5c (hspeed)
  0x00001be0 against the exe's 0: maxSpeed (random, a denormal in 5% of cases) through fmin_sse, which was `a < b ? a : b`;
  clang compiled it in TransitionGroundJump to a compare and blend that returns the denormal unflushed, where vminss under
  the game's DAZ returns 0. fmin_sse / fmax_sse / dmin_sse / dmax_sse are now simd::min_ss .. max_sd (vminss / vmaxss /
  vminsd / vmaxsd inline asm; portable min32 / max32 with DAZ), simd_test has the four ops (2517 ops, 0 mismatches; native
  hashes added). state_ground_jump_oracle 2.2M checks, 0 mismatches; 453 port exe oracles (ctest -R oracle without the GTA
  engine ones) pass.
- zip_host (zip_host_aim web_wings 123 mismatches): test artifact. Every mismatch is byte 0x25 of the 40-byte AimState:
  +0x25..+0x27 is padding MSM2 never writes; testset/web_wings has heap bytes 31 69 21 there (aimpad.py: 02316921 /
  03316921 in all 128 aim updates). The test compares up to the flags byte. zip_host: all five parts PASS (aim 9,888
  checks).
- population_cycle_boot_oracle ("boot: external callback already bound"): the oracle binds its five call sites while
  BootWorldFrame binds 0xd8cd20 (PopulationTuning) itself since d98994454. The oracle releases the frame's binding first
  (the five calls are its controlled boundary on both sides; PopulationTuning is entity_update_oracle's). 1M checks, 0
  mismatches. (GTA engine lift route, parked.)
- cloth_take (0 checks): the test set has recorded no cl_fill since the 10-05 set (union.spec lacks the cloth spec), and
  the dev takes cloth-arachknight1/2 start after the cloth's creation (3,393 of 6,786 mismatches by design). New take
  dev/cloth_from_load (msm2b, save peter_tower_arachknight, high_swings pad, re/specs/cloth/arachknight.spec,
  --from-load): 4,720 hero fills. cloth_take now runs on it (one take argument; the test-set mode, dead, removed).
  Result: bit-exact for the first 1,130 fills (frames 2827-3957), then 3,589 of 9,438 checks mismatch, at most 1.2 m.
  The divergence starts at frame 3958, the first frame the hero's cloth record (0xa3a20ae0) gets no fill while the world
  steps 9 times (clsteps.py; also 4329 and 4701, the other record is filled every frame). Replaying 1 or 9 extra steps
  there does not make it exact. Real mismatch (the skipped-fill frame of the cloth system), not data; cloth owner.
- scaledledge_host (served-clip bone 0.19 m): known, real mismatch in the sync-bone sample (0x28da300 / 0x28db610), the
  same one anim-blend and attach-port found on 10-02. Two of 11 samples: hitches 6495 class 8cc14d2c asked at 0.2006 s,
  MSM2's pose equals the port's at 0.1716 s (0.0007 m), a 0.029 s offset; fall_rt100 4442 class 8753d1dc at 0.1667 s, no
  time on the clip matches (best 0.016 m at 0.1684 s). The sampled instance is the clip node's fresh one (lookup +0x3f0:
  clock 0, duration 0.3667 / 0.2667); the recording has nothing more of its state. Not fixed.
- abilities_wings_leveling (0 cases): see below.
- abilities_wings_leveling (0 cases; msm2-harness's board handoff 12:20 asked for a test-set glide deployed from a long
  fall, unanswered): the 10-05 test set has no fast-entry glide. New take dev/wings_fast_entry (msm2b, Miles, save
  midtown, A off the start roof, 2.5 s fall with the stick forward-right, Y; spec cm_ovr_ctx + state_enter): Fall 87 ->
  WingsuitGlide 172 -> WallRunMove 372; 1 leveling request (0x105fce0 from 0x143fdcd). The test runs on
  tests/abilities/wings_leveling_sessions.txt (that take): 3 checks, 0 mismatches, PASS. Four other pads from midtown and
  peter_tower landed on a roof or met a wall within 6 frames of the deploy (deleted).

## Gates at the end

- PASS: wallrun_host, state_ground_jump_oracle, zip_host, population_cycle_boot_oracle, abilities_wings_leveling,
  webline_oracle, webdraw_host, dodge_host, simd_test, 453 port exe oracles.
- FAIL, real mismatches, evidenced above: cloth_take (cloth system's skipped-fill frame, from frame 3958 of
  dev/cloth_from_load), scaledledge_host (sync-bone sample time / pose, 2 of 11 samples).
