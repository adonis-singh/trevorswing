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
  post xf     [rax] 0x7c
hook crest_cam1061090 1061090
  callers 12f35c0-12f3966
  pre  regs
  pre  m      r8 0x40
hook crest_cam12f4be0 12f4be0
  callers 12f35c0-12f3966
  pre  regs

# TransitionWallRunTopCrest 0x1129d30 (HTM +0x608): the ledge reference rdx, speed xmm2, force r9b, the hero
# height tm +0x714 and SSM +0xe38; its callees: button, config (+0xf0 block), table rows, tracker momentum, the
# HeroStateWallRunTopCrest request (SSM vf+0x50 0x3676d30, data r8) and the tracker setters.
hook crestx 1129d30
  pre  regs
  pre  ref    rdx 0x44
  pre  heroy  rcx+0x714 4
  pre  e38    [rcx+0x50]+0xe38 1
  post regs
hook crestx_pressed 1056720
  callers 1129d30-112a1e1
  pre  regs
  post regs
hook crestx_cfg 107dd60
  callers 1129d30-112a1e1
  post cfg    rax+0xf0 0x3c
hook crestx_row 1fd18d0
  callers 1129d30-112a1e1
  pre  regs
  post row    rax 0x18
  post tab    rax 0x60
hook crestx_mom f2f7b0
  callers 1129d30-112a1e1
  post regs
hook crestx_req 3676d30
  callers 1129d30-112a1e1
  pre  regs
  pre  data   r8 0xb0
  post regs
hook crestx_release f33110
  callers 1129d30-112a1e1
  pre  regs
hook crestx_consume 1056b90
  callers 1129d30-112a1e1
  pre  regs

# TransitionJumpOverLedge 0x1129910 (HTM +0x600): speed xmm1, ledge handle r8d, t xmm3, flag [rsp+0x28] and anim
# [rsp+0x30] on entry, the hero height tm +0x714; its callees: the ledge entity (object [rax], kind +0x5f), entity
# handles, ledge point and direction, hero +0x158, the HeroStateJumpOverLedge request and the tracker blend.
hook overx 1129910
  pre  regs
  pre  args   rsp+0x28 0x10
  pre  heroy  rcx+0x714 4
  post regs
hook overx_entity 28a8970
  callers 1129910-1129d28
  post regs
  post obj    [rax] 0x60
hook overx_handle 34d2ea0
  callers 1129910-1129d28
  post out    @rcx 8
hook overx_point 394bc0
  callers 1129910-1129d28
  pre  regs
  post out    @rdx 12
hook overx_dir 310f410
  callers 1129910-1129d28
  pre  regs
  post out    @rdx 12
hook overx_f158 f2fcf0
  callers 1129910-1129d28
  post regs
hook overx_req 3676d30
  callers 1129910-1129d28
  pre  regs
  pre  data   r8 0xb0
  post regs
hook overx_release f33110
  callers 1129910-1129d28
  pre  regs
