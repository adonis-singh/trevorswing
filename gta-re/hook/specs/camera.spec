# GTA's gameplay camera (camera-port, Phase 2 row 7; docs/re-gta/camera.md). The gameplay director is
# [img+0x2e97778] (GET_GAMEPLAY_CAM_COORD reads +0x220, GET_GAMEPLAY_CAM_FOV +0x250, SET_GAMEPLAY_CAM_RELATIVE_HEADING
# 0x1bdbd60 writes +0x688/+0x6c8); [img+0x2e9e728] is the director 0x1bdbd60 checks against camCinematicDirector;
# [img+0x2e97760] is the camCinematicDirector.
watch cam_director [img+0x2e97778] 0x800
# The director's active camera (+0x3c0, a camFollowPedCamera on foot: 0x1c2570).
watch cam_follow [[img+0x2e97778]+0x3c0] 0x1000
watch cam_dominant [img+0x2e9e728] 0x600
watch cam_cinematic [img+0x2e97760] 0x400
# 0x1b01c0(director, frame out) from the camera manager 0x2716d0's loop over the directors [img+0x2e977d0]:
# camBaseDirector's update (vf11 0x1b3b20 the cameras' update, vf12 0x1bc780 the director's frame, vf13, the frame
# +0x1e0 copied out, vf14), here only the gameplay director's.
hook cam_director 1b01c0
  callers 2719a7-2719a8
  when rcx == [img+0x2e97778]
  pre regs
  pre tls_block [teb+0x58]+8*w[img+0x2e97518] 8
# 0x701cb0: asks the object of another module at [img+0x3e0c630] (its vf2), else the input flags 0x12f3b0 reads; the
# held director update calls it (tse_camera_replay answers it with the recorded al).
hook cam_input_query 701cb0
  post regs
  max_calls_per_frame 16
