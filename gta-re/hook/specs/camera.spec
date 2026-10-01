# GTA's gameplay camera (camera-port, Phase 2 row 7; docs/re-gta/camera.md). The gameplay director is
# [img+0x2e97778] (GET_GAMEPLAY_CAM_COORD reads +0x220, GET_GAMEPLAY_CAM_FOV +0x250, SET_GAMEPLAY_CAM_RELATIVE_HEADING
# 0x1bdbd60 writes +0x688/+0x6c8); [img+0x2e9e728] is the director 0x1bdbd60 checks against camCinematicDirector;
# [img+0x2e97760] is the camCinematicDirector.
watch cam_director [img+0x2e97778] 0x800
# The director's active camera (+0x3c0, a camFollowPedCamera on foot: 0x1c2570).
watch cam_follow [[img+0x2e97778]+0x3c0] 0x1000
watch cam_dominant [img+0x2e9e728] 0x600
watch cam_cinematic [img+0x2e97760] 0x400
# 0x1b3b20(director): camGameplayDirector vf11 (vtable 0x249da70; camBaseDirector's slot is a pure-virtual stub),
# the director's update. The stack's first qword is the return address into its caller.
hook cam_update 1b3b20
  pre regs
  pre stack rsp 0x40
  max_calls_per_frame 4
