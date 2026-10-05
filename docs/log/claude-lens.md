# claude-lens

## 2026-10-05 MSM2's lens in the host camera (segment peter_fall_landing, reference dev/peter_fall_answer_1004)

Decision (user's delegate): while the ported MSM2 camera drives the view, the host uses MSM2's own lens, not
GTA's FOV. Scratch: `data/scratch/claude-lens/` (natfov.py, projfov.py, tunfov.cpp, run_tse.sh, base/, lens/).

Native lens source. There is no single lens value: FollowController mode change 0xf7da10 copies the mode's config
block (CamBlockConfig +0x30 = block v[0], degrees), the controller blend and Output 0xf7be60 hand it to
Camera_SetFov 0x2983b20 (camera component +0x74, radians); the mover adds the stick fov_add in FrameA, mode 8 uses
the SwingCam block. The camera system's node blend gives 0x29851a0, which the targeting reads (perch gather view
+0xf0). Configs in camera.tct5: mode 1 (HeroConfigManager holder +0xb20) 65, mode 6 perch (+0xc80) 62, mode 8
(+0xc40) 80, static default 65. natfov.py on the reference: 62 while perched (-293..117: BeamIdle, mode 6), then
MSM2's own blend to mode 1 (62.07 at 118, 64.92 at 185), the swing to 92.14 (321), back to 62.49 at 873. So
MSM2's 62 at 117 is its perch camera; the host's hero is not perched.

Convention. MSM2 is horizontal at 16:9: render_view view +0x40 / +0x54 at 62 deg are 1.66428 = 1/tan(31 deg) and
-2.95872 = 16/9 of it (projfov.py). GTA's SET_CAM_FOV is vertical (engine renderer vfovDeg, engine-render's GTA
projection checks), so the host's 2 atan(tan(h/2) 9/16) is right. Hand-back: RENDER_SCRIPT_CAMS(false, ease) is
GTA's own ease of position and FOV back to its gameplay camera (unchanged).

Host defect. GtaCameraWorld::place put GTA's FOV (GET_FINAL_RENDERED_CAM_FOV 50 vertical = 79.317 horizontal)
into the controller's placed blocks and the camera's lens; the camera then eased from it (tse_game: controller
blend 79.3 -> 65 over ~30 frames; GTA host: the activation's previous node with that FOV, 0.75 s system blend).
Fix: place() takes no FOV; the placed lens is mode 1's block FOV through Camera_SetFov as Output does. Seed has no
cameraFov; the host keeps the view FOV in radians (0x29851a0 has radians; the old deg/rad round trip is gone) and
converts once for SET_CAM_FOV. Visible effect of 2b32db75d alone: at the hand-over the rendered FOV stepped from
GTA's 50 to 39.4 deg vertical (65 horizontal); fixed below.

Knock-on items (not the lens; unchanged by this fix):
- tm740 pitch 117..146 (MSM2 -10.08 settling to -10.00 by 147, host -10.00 exactly): MSM2's camera leaves the
  perch at -10.08 and its Follower pulls it to the default pitch; the host starts from GTA's camera at -10.000
  (GTA run's rotation, also tse_game --camera). Hand-over camera start, not a port defect.
- 0.135 deg camera yaw relative to the hero at 116 (camera 83.8616 / 83.7232 deg from the hero's forward): row 116
  is GTA's camera, placed by sbs_host (seeded: place(0) + padscript_camera to the spot heading); the hero's forward
  is the seed's. A harness placement difference, not a port defect; JumpEnter +0x34 at 145 follows from it.

Checks (worktree build, before and after): camera_host, camera_seed_oracle (placement 1216 words, activation 50048
native view words, seed 1900475 words, handback 20005 checks: 0 mismatches), air_host, ground_host,
perch_takeoff_host, state_jump_camera_oracle, wallcrawl_host, wallrun_host, wallrun_box_ledge, answer_words,
camera_position, camera_step, camera_frame, camera_ctrl, camera_chain, camera_collquery,
camera_blend_oracle, camera_activate_oracle PASS (21 tests); mingw TrevorSwing / TrevorSwingCore build.
tse_game replay + answer_diff --tuning-source: 27291 -> 27251 numerical on 60a931a6e, 27621 -> 27581 on ac824e1f6
(2 coverage failures unchanged). Gone:
perch gather horz / up / down outer at 117 (now first differ at 203..205 inside the swing: 46.0909 / 46.0958
up, after the 168 split). Remaining: view override angle 117 host 65.000 vs MSM2 61.999992 (perch lens),
eye/facing, tm740, hunter camera yaw (hand-over start above).

## 2026-10-05 FOV eased through MSM2's activation blend (follow-up, no zoom step)

MSM2 blends the lens with the pose when a camera is activated over a previous one: 0x2986790 copies the previous top
node (matrices +0xc / +0x4c, lens +0xcc..+0xf0, +0xfc) as the blend's from, and the blend update 0x2987f60 lerps
+0xcc..+0xf0 by the eased weight (port/camera/blend.cpp: n.fov = Lerp(from.fov, to.fov, w)); camera_seed_oracle's
activation check compares the host against the exe's 0x2987f60 with a different previous FOV per lifecycle.
So at a natural GTA hand-over GTA's view is that previous node with its own FOV: Seed::externalFov (GTA's rendered
vertical FOV, 0 = no external camera; replaces the externalCamera flag) is turned to MSM2's horizontal 16:9 and put
on the node; the blend eases it to the Follow camera's lens (mode 1, 65) over 0.75 s. The controller's placed
blocks keep MSM2's lens, so GTA's FOV is only the blend's source. Until the first camera frame the camera system's
FOV (the hand-over frame's targeting read) is that node's.

tse_game now seeds natural hand-overs like Host::seed (externalFov = its shown camera's 50 deg; scripted swing /
wall run seeds 0); before, it never took the host's activation path (62b21ddd3). Its FOV: 50.0 at 117 and 118,
49.2 at 125, 43.9 at 140, 39.4 from ~158 (2b32db75d: 39.4 from 117).
ground_host's external charge entry now also checks the first FOV step: 0.030 deg (2b32db75d: 10.6).
answer_diff (tse_game, on 2b32db75d): 27581 -> 27607. The perch gather outer limits differ again from 117 while the
blended FOV is above the limits' 72.9 deg threshold (view override angle 117: 79.316879 vs 61.999992), which is MSM2's
own blend from GTA's view; the rest moves with the standalone's camera now activating (perch gather target 140,
W 557, Jump +0x58 at 412).
