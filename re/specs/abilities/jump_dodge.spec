# HeroStateJumpDodge / HeroStateJumpDodgeLocal at a normal frame rate (with testset/state.spec only): the processor's
# clip rate (vf30 0x12e0da0 around HeroStateJump vf30 0x12dd030), time to land (vf28 0x12e0c50), the driver's exits
# (vf12 0x12e2300 DodgeToWall, vf25-vf28, vf64/67/68, HeroStateJumpLocal vf29 0x12ea620) and the graph calls they make.
# Used to compare the host's JumpDodge 0x23 (off the wall grasp) with MSM2's (docs/log/claude-dodges.md).
hook jd_proc_enter 12e0820
  pre  regs
  pre  req    rdx 0xc4
  post proc   @rcx 0x4b8
hook jd_proc_vf30 12e0da0
  pre  regs
  pre  proc   rcx 0x4b8
  post proc   @rcx 0x4b8
hook jd_proc_vf28 12e0c50
  pre  regs
  post regs
hook jd_vf12 12e2300
  pre  regs
  pre  drv    rcx 0x3e0
  post regs
hook jd_vf25 12e3410
  pre  regs
  post regs
hook jd_vf26 12e36f0
  pre  regs
  post regs
hook jd_vf27 12e3690
  pre  regs
  post regs
hook jd_vf28 12e34a0
  pre  regs
  post regs
hook jd_vf64 12e3730
  pre  regs
  post regs
hook jd_vf67 12e3780
  pre  regs
  post regs
hook jd_vf68 12e37e0
  pre  regs
  post regs
hook jl_vf29 12ea620
  pre  regs
  pre  drv    rcx 0x3e0
  post regs
hook jd_rate 28ce590
  callers 12dd030-12dd330 12e0800-12e3900
  pre  regs
hook jd_ltime 28cc750
  callers 12dd030-12dd330 12e0800-12e3900
  post regs
hook jd_ldur 28cc330
  callers 12dd030-12dd330 12e0800-12e3900
  post regs
hook jd_lrate 28cc700
  callers 12dd030-12dd330 12e0800-12e3900
  post regs
hook jd_actval 3256ed0
  callers 12dd030-12dd330 12e0800-12e3900
  pre  regs
  post regs
