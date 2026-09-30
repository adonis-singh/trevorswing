# Charged jump build-up: HeroTraversalTracker charge update 0xf34cb0 (this = tracker, dt xmm1) and IsChargeReady
# 0xf30f00 (port/abilities/charge_jump.cpp, tests/abilities/charge_jump_test.cpp). cache = [tracker+0x48],
# TM = [cache+0xb8]; HeroTraversalConfig = [[[cache+0x80]+0x48]+0x40] (getter 0x107e070), ChargeJumpStandard
# +0x1ce8, ChargeJumpIndoors +0x1d88.
hook cj_charge f34cb0
  pre  regs
  pre  timers rcx+0x2fc 0xc
  pre  flags  rcx+0x76d 2
  pre  tm     [[rcx+0x48]+0xb8]+0x7c0 0x44
  pre  a0     [rcx+0x48]+0xa0 8
  pre  input  [[rcx+0x48]+0x288]+0x254e 1
  pre  cjstd  [[[[rcx+0x48]+0x80]+0x48]+0x40]+0x1ce8 0x10
  pre  cjin   [[[[rcx+0x48]+0x80]+0x48]+0x40]+0x1d88 0x10
  post timers @rcx+0x2fc 0xc
  post flags  @rcx+0x76d 2
  post input  [[@rcx+0x48]+0x288]+0x254e 1
# 0x1138590(TM, bool* down): rebound charge button.
hook cj_alt 1138590
  post down   @rdx 1
# Current hero state's ClassInfo (IsA 0x29ba530 reads the ancestor list +0x80, count +0xe6).
hook cj_state 11377b0
  post regs
  post ci     rax 0xe8
hook perk_mod 1585840
  pre  regs
  pre  data   rdx 0x28
  post regs
# Ground probe when the charge input is disabled.
hook cj_probe f5f4a0
  post regs
hook cj_ready f30f00
  pre  timers rcx+0x2fc 4
  pre  tm     [[rcx+0x48]+0xb8]+0x7c0 0x44
  pre  cjstd  [[[[rcx+0x48]+0x80]+0x48]+0x40]+0x1ce8 0x10
  pre  cjin   [[[[rcx+0x48]+0x80]+0x48]+0x40]+0x1d88 0x10
  post regs
