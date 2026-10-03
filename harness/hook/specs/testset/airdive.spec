# HeroStateAirDiveLocal motion batch 0x12bd6e0(drivers, count, dt) (port/airdive/motion.cpp, tests/airdive) and
# the move message 0x119f930(drv, &disp, &forward) it sends per driver. Its anim time read 0x28cc750 is
# abilities_dive.spec's anim_ltime (ret in 0x12bd6e0..0x12bd910).
hook ad_batch 12bd6e0
  pre  regs
hook ad_move 119f930
  callers 12bd6e0-12bd911
  pre  regs
  pre  drv    rcx 0x168
  pre  disp   rdx 12
  pre  fwd    r8 12

# HTM batch update 0x113cf10(tm, dt): the swing-fail timer +0xb54 (+= dt while +0xb7c, written by
# TransitionSwing, is this frame's value 0xc10e708, else 0) and the once-per-airtime byte +0xab0, whose
# reset tests the current state's class with ClassInfo_IsA.
hook tm_upd 113cf10
  pre  regs
  pre  tm     rcx 0xbc0
  pre  clock  img+0xc10e6e0 0x30
  pre  m716   [[rcx+0x658]+0xf8]+0x716 1
  post tm     @rcx 0xbc0
hook tm_upd_isa 29ba530
  callers 113d1c5-113d22c
  pre  regs
  post regs

# HTM state change 0x11396f0(tm, ...) (state_tm_change replays it) and the IsA tests it makes.
hook tm_state_change 11396f0
  pre  regs
  pre  tm     rcx 0xbc0
  post tm     @rcx 0xbc0
hook tm_sc_isa 29ba530
  callers 1139ad1-1139ad2
  pre  regs
  post regs
