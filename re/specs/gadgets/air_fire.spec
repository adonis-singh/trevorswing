# HeroStateAirFire / HeroStateAirFireLocal (port/state/air_fire.cpp, msm2/state_air_fire.h): the RB web shot in the air. The processor is
# HeroStateJump's 0x498 bytes, the Local HeroStateJumpLocal's 0x3a0 plus a 0x40 tail. Record with harness/fight.py's step `jumprb*N`, together with
# gadgets/shot.spec (the shots), enemyreact/health.spec and testset/state.spec (the state entries).
hook af_tm688 112d0b0
  pre  regs
  pre  tm rcx 0xc00
  post regs
hook af_tm698 112d360
  pre  regs
  pre  tm rcx 0xc00
  post regs
hook af_enter 1221130
  pre  regs
  pre  self rcx 0x498
  pre  request rdx 0x100
  post self @rcx 0x498
hook af_exit 12211e0
  pre  regs
  pre  self rcx 0x498
  post self @rcx 0x498
hook afl_vf10 1221660
  post self @rcx 0x3e0
hook afl_enter 1221690
  pre  regs
  pre  self rcx 0x3e0
  pre  request rdx 0x100
  post self @rcx 0x3e0
hook afl_exit 1221800
  pre  regs
  pre  self rcx 0x3e0
  post self @rcx 0x3e0
hook afl_check 1221990
  pre  self rcx 0x3e0
  post regs
  post self @rcx 0x3e0
hook afl_vf25 1221c70
  pre  self rcx 0x3e0
  post regs
hook afl_vf60 1221a60
  pre  regs
  pre  self rcx 0x3e0
  pre  fin rdx 0xc
  post self @rcx 0x3e0
  post fin @rdx 0xc
hook afl_batch 1221dc0
  pre  regs
  pre  list rcx 0x20
  pre  first [rcx] 0x3e0
  post first [@rcx] 0x3e0
hook afl_step 1222630
  pre  regs
  pre  self rcx 0x3e0
  post self @rcx 0x3e0
hook afl_event 1222150
  pre  regs
  pre  self rcx 0x3e0
  post self @rcx 0x3e0
