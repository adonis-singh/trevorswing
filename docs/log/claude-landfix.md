# claude-landfix: camera and slide during the hosted landing (peter_fall_landing NOT YET)

User feedback on phase1-fall-landing-20261005-032434 / -035414 (gta/harness/sbs/peter_fall_landing.json): after
the landing the camera stays where Trevor landed while he slides on; he slides in a crouched "superhero landing"
pose after the roll. Scratch: data/scratch/claude-landfix/.

## Camera: the Fall's camera target was never released

035414: host jump_land 4285..4372 (fastfall_land_roll), hero 7 m, GTA camera and the ported camera (hcam_*) 0.3 m,
distance 3.6 -> 8.9 m. The tse_game replay of the same argv (answers_peter_fall_landing/invocation.json, my build)
shows the same: the port's camera, not the GTA side.

Cause. The Fall's camera (HeroStateJumpLocal callback 0x12ec730, port/state/jump_camera.cpp) pins the hero camera
target: Fall OnEnter sets cm+0x80 mode 3, +0x84 release 2 (fall_enter.cpp) and every frame 0x1061090 puts point A at
its own target point. MSM2 releases it at the next hero state change: HTM 0x11396f0 calls HeroCameraManager vf34
0x1058d10 before the new state's OnEnter, which with release 2 sets flags &= 0x5f and mode 0 (1 while the mover's
+0x45c is set) (HostCamera::targetStateChange). Every hosted traversal entry calls it (camTarget_.stateChange()),
the ground states' entries did not: since claude-landstate the landing runs in HostGround (JumpLand / JumpLandIdle /
RollLand, then Idle / Run), so the target stayed in mode 3 at the Fall's last point and the follow camera followed
that point. Native: dev/peter_fall_answer_1004 camera distance (mover_frame_b eye to pitch_pivot, sbs msm2rec cam.csv)
2.52 m at JumpLand 610 -> 2.82 m at 620, the camera keeps following.

Fix: GroundHost::stateChange() (the vf34 target part), called by HostGround at every state change it makes (entry
from another state's request, Idle <-> Run, landing -> Idle / Run), before the new state's OnEnter; Ported answers it
with camTarget_.stateChange(). Replay (replay_cam/): camera distance 3.0 m through jump_land 558..645 (0.9..1.7 m
where the hero runs into the wall at 624 and the camera collision pulls in), then hand-back to GTA's camera.

## Sliding: the GTA ped played the wrong clip of the class's clip group

Fastfall_Land_Roll (0x41553f1f) is one clip node on Fastfall_Land_Roll_Group (cb81a180), keyed by kSpeed
(e2e03384): Idle fastfall_roll_tocrouch (1.30 s, ends crouched: the "superhero landing"), Walk
fastfall_roll_fwd_towalk (3.0 s), Jog fastfall_roll_fwd_tojog (1.70 s, 0x3bff28c9 end range 1.466 s), Run
fastfall_roll_fwd_tosprint (2.33 s). The ported graph resolved Jog (the landing Run's gait tag): its 1.70 s clip and
end range are why JumpLand left at graph time 1.47 s (host 4285..4372, 87 frames, phase 0.865). anim/bake_classes.py
resolved every clip group with fixed actor tags (kFallMode AirPose, kIndex One; groups keyed by kFallMode baked per
fall mode): without kSpeed it took the group's first entry, so the ped played fastfall_roll_tocrouch at the jog
clip's phase: the roll over in the first quarter, then the crouch held while the mover ran on at the state's
speed. The same held for every other tag (Land / Jump_Land_Group by kSpeed, kRange, kAwareness; Beam_*, Move*,
Sprint_*, Wingsuit_To_Land by kSpeed; Dodge_* by kDirection ...).

Motion: JumpLand is HeroStateRun with overrides; it moves by RunMotion (locomotion speed, the graph root only in
the start phases 2..3 with +0x34c bit 3, which JumpLand does not set), not by the clip. The host's profile is
MSM2's: native JumpLand rows of the test set (scan_jumpland.py over testset.1005-0709 and the reference) decelerate
from 8-9 m/s to ~4.6 m/s in 4-8 frames, then rise slowly to ~5.2 m/s until Run (peter_zip_wings 6664: 8.38 -> 4.66 ->
5.23, Run after 1.533 s; peter_swing_jump_chain 7053: 8.37 -> 4.63 -> 4.82; host 9.1 -> 4.6 -> 5.1, 1.47 s). The
reference itself leaves JumpLand into Fall after 11 rows (rolled off its roof; speeds equal to 0.01 m/s for 3 rows,
then the host's roof rises under the hero, 68.28 -> 68.33 at host 562, its decel step 0.53 there). No root motion
is missing from the bake: the clips stay in place by design (docs/anim.md 5).

Fix (bake + adapter): anim/bake_classes.py bakes one clip set per clip variant the class's groups can resolve to:
for every combination of the groups' tag values (each unset or one of its values) each group takes the entry
port/animgraph ResolveClip (0x28f7245) takes (first highest-scoring full match, the last all-kAny entry while none
scored, else the default entry), and each of the entry's variants (data/anim/graph/peter.tsag). 794 classes, 3814
clips (claude-bake's 794 / 3303), trevorswing@class.ycd 133 MB; installed in data/anim with clips.tsc re-imported. Clip names <class>_v<crc32 of the picks>[_x][_l]; peter_clips.tsv
column 9 lists the variants with their picks (group key = clip key). GraphSwingAnim::current() picks the variant
whose picks equal the clips the instance's group nodes resolved (clipOf, the port's own ResolveClip on the
instance's tags), and throws when none does; ClipPlay::variant replaces fallMode (a change under one handle still
crossfades). Variants needing clips assets/extract_anims.py does not export are skipped with a message (none since claude-bake
exports the combat, swim and vehicle sets).
A clip node the TSAG holds as a nested class (kind 2: Fall_ToDive_Slow's own key) resolves no clip in the port, so it
chooses no variant; its picks come from its animset entries (variant 0).
anim/ycdxml.lookup: CodeWalker's round trip names the hash 0x8FC24F3A (move_vf5f0fe27_l100_anim) "ActionFlags" from
its own name table; the lookup takes the one key that is neither ours nor hash_*.

## Tests

ground_host gta_fall_landing (extended): the camera moves at least half the hero's distance during the landing state,
every landing frame's displacement is the state's motion (no slip), the landing class plays its resolved variant.
Stick forward: jump_land at 51, Land variant land_v15ef386b (jump_land_tojog / kSpeed Jog, not stand_jump_land),
hand-back 96 in run at 5.03 m/s, hero 7.88 m, camera 5.85 m; released: jump_land_idle, land_v540b8596, camera 0.34 m.
Without the camera fix: "follow camera left behind during the landing state" at 96.
With the staged bake (data/scratch/claude-landfix/graph): ground_host, groundexit_host (7/7; clips now
move_v..., idle_v..., wingsuit_to_land_v...; wings_land hand-back 4.68 m/s, was 4.71: the camera, which the stick
direction is read against, now follows the landing), melee_land_host, aim_host, perch_takeoff_host, dodge_binding,
clip_events_test, run_host, air_host, airdive_host, airtrick_host, overledge_host, beam_host, wallcrawl_host,
wallrun_host (128/0), launch_host, sprint_mount_host, crest_host, freerun_host, camera_seed_oracle PASS. zip_host
fails on zip_host_aim 123 mismatches, the same on main's head build (899a18c75).

## GTA (main 91b399b0f)

landfix-fall-landing-20261005-092422 (peter_fall_landing): jump_land 557..644 plays fastfall_land_roll_v38f9713e
(fastfall_roll_fwd_tojog), the ported camera 3.0-3.4 m behind through the roll and the jog (collision pulls it to
1.6 m where he runs into the hedge wall at ~620), hand-back 645. sbs_host checks pass (anim_playing 516/528, no landing
falls, camera steps within MSM2's); sbs_diff diagnostic channels PASS, answer checks FAIL as before (split 168).
landfix-fall-landing-perch-20261005-092014: jump_land 561 (land_v15ef386b, jump_land_tojog), fall 576, jump_land 592
(land_v66856506), hand-back 644, camera 3.6-4.0 m; checks pass. (landfix-fall-landing-20261005-091634: same, capture
dropped frames under load, not rendered.) Videos and note: data/scratch/claude-landfix/out/.
