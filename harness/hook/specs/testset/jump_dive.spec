# HeroStateJumpLocal vf45 0x12ed170 (dive input 0x12d4a10, gravity boost, latch +0x374) and vf19 0x12e9910 (dive
# test; also called from the tracker frame update 0xf348e0). port/abilities/dive.cpp, test
# tests/abilities/jump_dive_test.cpp.
hook jd_vf45 12ed170
  pre  regs
  pre  drv    rcx 0x3a0
  pre  trk    [[rcx+0x128]+0x250]+0x76d 1
  pre  clock  img+0xc10e6e0 0x30
  pre  input  [[rcx+0x110]+0x60] 0x2840
  post drv    @rcx 0x3a0
hook jd_vf19 12e9910
  pre  regs
  pre  f29c   rcx+0x29c 4
  pre  tm7c0  [rcx+0x110]+0x7c0 4
  pre  height [[rcx+0x128]+0xf8]+0x6e0 4
  post regs
hook jd_tip 3673d20
  callers 12e997e-12e997f
  post regs
hook jd_tis 3673d70
  callers 12e99a5-12e99a6 12ed18b-12ed18c
  pre  ret    rsp 8
  post regs
hook jd_proc 119f3f0
  callers 12e998a-12e998b
  post regs
  post p3a4   rax+0x3a4 4
hook jd_input 12d4a10
  callers 12ed1a3-12ed1a4
  post regs
# TM_ClearDiveState, from the Fall dive's first entry 0x12d4e10 (and other callers).
hook jd_cleardive 1136110
  pre  tm     rcx 0xbc0
  post tm     @rcx 0xbc0
