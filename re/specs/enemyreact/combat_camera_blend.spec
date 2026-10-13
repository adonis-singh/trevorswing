# Camera2::CombatCameraContextBlender (0x8ed8 bytes, ClassInfo 0xae767a0; docs/re/combat-camera.md 6), for tests/host/combat_context_blender_replay.cpp.
# Record it with combat_camera.spec on a short take (about 70 s): ccm_blend is 79 KB a frame, ccm_boom 9 KB, the puts 147 KB each but rare.
# Calls a frame: ccm_blend 1, ccm_boom 1, ccm_put / ccm_find a few at a context's change and 0 else, ccm_flag 4 while the combat camera is the active
# one. If the frame rate does not hold, drop ccm_flag first: 0xfb94e0 is a small helper the whole game calls, and its `callers` range still costs a
# detour on each call.
# First instructions: 0x9cc9f0 begins `cmp r9d, 5` / `jge rel32` (a conditional branch to move, as ccm_solve's); 0xfb94e0 is a ten-byte leaf (`test
# [rcx+0xec], edx` / `setne al` / `ret`). The ceiling mix's Ramp 0x424bc0 is not hooked: its second instruction is rip-relative, and the replay finds
# the hero's ceiling distance by search (1357 of 1357 updates of dev/camera-2).

# The update 0x9d2360(blender, dt xmm1): once a frame from the class's batch update 0x9c4340, and from the mover's enter through 0x9cac70. The component
# whole before and after; the config's image ([blender +0x50], CombatCameraContextBlenderConfig); the clocks 0xc10e6a0 .. 0xc10e6f8 (the time scale
# +0, the game clock +0x40, the frame time +0x48, the frame number +0x54: the unscaled time is the frame time over the time scale).
hook ccm_blend 9d2360
  pre  regs
  pre  self   rcx 0x8ed8
  pre  cfg    [rcx+0x50] 0x1638
  pre  clock  img+0xc10e6a0 0x58
  post self   @rcx 0x8ed8
# The put 0x9cc9f0(blender, context rdx, name hash r8d, layer r9d, operation [rsp+0x28], requestor [rsp+0x30], four flags [rsp+0x38 .. 0x50], [rsp+0x58],
# the owner's name [rsp+0x60]): a context put on a layer or taken off, by the update's two state steps (0x9d1e80 "Internal", 0x9d1b30 "External State")
# and by whoever asks from outside (the moves' named contexts). The blender whole before and after.
hook ccm_put 9cc9f0
  pre  regs
  pre  self   rcx 0x8ed8
  pre  ctx    rdx 0x320
  pre  stk    rsp+0x28 0x40
  pre  owner  [rsp+0x60] 0x18
  post self   @rcx 0x8ed8
# The lookup 0x9c93b0(blender, name hash edx, r8b, out r9): the context of a name (rax; null without one) and the word it leaves in *out.
hook ccm_find 9c93b0
  pre  regs
  post regs
  post out    [@r9] 8
  post ctx    rax 0x320
# BoomMod's mix 0x9c8da0(blender, the blended OffsetDist xmm1 and DynamicFramingOffset xmm2 and the second context's DynamicFramingOffset xmm3 from
# before the update's pick, unscaled dt [rsp+0x28]), once an update inside 0x9d1180: the two contexts (blender +0 .. +0x6e0) and BoomMod's channel
# (+0x7670 .. +0x7b30) before and after.
hook ccm_boom 9c8da0
  pre  regs
  pre  stk    rsp+0x28 8
  pre  head   rcx 0x6e0
  pre  boom   rcx+0x7670 0x4c0
  post head   @rcx 0x6e0
  post boom   @rcx+0x7670 0x4c0
# The hero's four state flags 0x9d1e80 asks for (0xfb94e0(object rcx, flag edx): bits 2, 8, 0x400, 0x200 of the object's +0xec; the answer in al).
hook ccm_flag fb94e0
  callers 9d1e80-9d235f
  pre  regs
  post regs
