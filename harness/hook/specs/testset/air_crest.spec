# HeroStateJumpOverLedgeLocal (0x5457808, 0x498 bytes) and HeroStateWallRunTopCrestLocal (0x546db90, 0x4f8 bytes):
# their air motion overrides vf56 0x12f3ab0 / vf57 0x12f4030, CheckTransitions 0x12f3970, OnExit 0x12f39d0 and
# the OnEnters 0x12f35c0 / 0x1434000. Used with state-machine.spec (vf41 and its callees). Reader:
# tests/state/air_motion_test.cpp (crest classes), tests/state/air_crest_test.cpp.
# The driver tail +0x3a0..+0x4f8 beside state-machine.spec's 0x3c0 driver dumps.
hook JumpLocal_vf41 12eb300
  pre  crest  rcx+0x3a0 0x158
  post crest  @rcx+0x3a0 0x158
  pre  cam14c [[rcx+0x128]+0x108]+0x14c 16
  post cam14c [[@rcx+0x128]+0x108]+0x14c 16
  post glead2 img+0xb24710c 4
hook OverLedgeLocal_vf56 12f3ab0
  callers 12eb300-12ec605
  pre  regs
  pre  drv    rcx 0x4f8
  pre  stk    rsp 0x48
  pre  dir    r8 12
  pre  disp   [rsp+0x28] 12
  pre  mover  [[rcx+0x128]+0xf8] 0x690
  pre  xform  [[rcx+0x10]] 0x40
  pre  cam14c [[rcx+0x128]+0x108]+0x14c 16
  post drv    @rcx 0x4f8
  post out    @rdx 12
  post cam14c [[@rcx+0x128]+0x108]+0x14c 16
  post glead  img+0xb24710c 4
hook OverLedgeLocal_vf57 12f4030
  callers 12eb300-12ec605
  pre  regs
  pre  drv    rcx 0x4f8
  post drv    @rcx 0x4f8
  post out    @rdx 12
# Callees reached through the overrides.
hook JumpLocal_vf56 12ed990
  callers 12f3ab0-12f4025
hook JumpLocal_vf57 12ee4e0
  callers 12f4030-12f4097
hook JumpLocal_vf20 12e99e0
  callers 12f3ab0-12f4025
hook fd_proc 119f3f0
  callers 12f3ab0-12f4025
hook crest_actorpos 29ba760
  callers 12f3ab0-12f4025
  post pos    rax 12
# CheckTransitions (TM vf 0x758 with dl = 1, then 0x12e8950) and OnExit.
hook OverLedgeLocal_CheckTransitions 12f3970
  pre  regs
  pre  drv    rcx 0x4f8
  post regs
hook OverLedgeLocal_OnExit 12f39d0
  pre  regs
  pre  drv    rcx 0x4f8
  pre  cam14c [[rcx+0x128]+0x108]+0x14c 16
  post drv    @rcx 0x4f8
  post cam14c [[@rcx+0x128]+0x108]+0x14c 16
# OnEnters: transition data rdx (+0x2c type hash, +0x9c ledge handle/+0xa4 t, +0xa8..+0xaa flags, +0xac height).
hook OverLedgeLocal_OnEnter 12f35c0
  pre  regs
  pre  drv    rcx 0x4f8
  pre  data   rdx 0xb0
  pre  cam14c [[rcx+0x128]+0x108]+0x14c 16
  pre  cam1c0 [[rcx+0x128]+0x108]+0x1c0 0x40
  post drv    @rcx 0x4f8
  post cam14c [[@rcx+0x128]+0x108]+0x14c 16
hook TopCrestLocal_OnEnter 1434000
  pre  regs
  pre  drv    rcx 0x4f8
  post drv    @rcx 0x4f8
hook crest_ledgeref 0fa5300
  callers 12f35c0-12f3966
  pre  regs
  post out    @rcx 0x40
hook crest_handle 34d2e50
  callers 12f35c0-12f3966
  post out    @rdx 4
hook crest_platform 28a8970
  callers 12f35c0-12f3966
  post regs
hook crest_cam1061090 1061090
  callers 12f35c0-12f3966
  pre  regs
  pre  m      r8 0x40
hook crest_cam12f4be0 12f4be0
  callers 12f35c0-12f3966
  pre  regs
