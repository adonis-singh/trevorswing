# Camera2::CombatCameraContextBlender's update 0x9d2360(blender, dt xmm1) (docs/re/combat-camera.md 1d): once a frame from the class's batch update
# 0x9c4340, and from the mover's enter through 0x9cac70. The component whole (0x8ed8 bytes, ClassInfo 0xae767a0) before and after: 73 KB a frame, so
# record it with combat_camera.spec on a short take (about 60 s: fight:25,walk:15,wait:20), or leave it out.
hook ccm_blend 9d2360
  pre  regs
  pre  self   rcx 0x8ed8
  post self   @rcx 0x8ed8
