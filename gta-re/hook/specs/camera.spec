# GTA's gameplay camera (camera-port, Phase 2 engine camera). The gameplay director is [img+0x2e97778]
# (GET_GAMEPLAY_CAM_COORD reads +0x220, GET_GAMEPLAY_CAM_FOV +0x250, SET_GAMEPLAY_CAM_RELATIVE_HEADING 0x1bdbd60
# writes +0x688/+0x6c8); [img+0x2e9e728] is the camera 0x1bdbd60 checks against class id .data 0x286baa8.
watch cam_director [img+0x2e97778] 0x800
watch cam_active [img+0x2e9e728] 0x600
watch cam_director2 [img+0x2e97760] 0x400
