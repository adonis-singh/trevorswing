# Traversal dodge driver overrides and the callees they reach (docs/re/abilities/traversal-dodge.md;
# names used by tests/state/air_motion_test.cpp).
hook DodgeLocal_vf46 1388960
  callers 12eb300-12ec605 12ee9f0-12eea5c 12ed990-12ee4d3
  pre  regs
  post regs
hook DodgeLocal_vf49 13885d0
  callers 12eb300-12ec605
  pre  regs
  pre  drv    rcx 0x3d0
  post drv    @rcx 0x3d0
  post out    @rdx 12
hook DodgeLocal_vf56 1388670
  callers 12eb300-12ec605
  pre  regs
  pre  drv    rcx 0x3d0
  post drv    @rcx 0x3d0
  post out    @rdx 12
hook DodgeLocal_vf60 13888e0
  callers 12ed990-12ee4d3
  pre  regs
  pre  drv    rcx 0x3d0
  pre  fin    rdx 12
  post drv    @rcx 0x3d0
  post fin    @rdx 12
hook JumpLocal_vf49 12ed340
  callers 13885d0-1388669
hook JumpLocal_vf56 12ed990
  callers 1388670-13888df
hook JumpLocal_vf60 12eea60
  callers 13888e0-1388958
hook dodge_push f4a6a0
  callers 1388670-13888df
  pre  regs
  pre  p      rdx 12
hook dodge_floorclamp 145a970
  callers 13888e0-1388958
  pre  regs
  pre  r      r8 12
  post out    @rcx 12
