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
  pre  waguser [[rcx+0x128]+0x1f0]+0x118 0x10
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
  pre  worldscale img+0xc10e6a0 8
  pre  simdt img+0xc10e6e8 8
  pre  actorscale [rcx+0x10]+0x90 4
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
  pre  waguser [[rcx+0x128]+0x1f0]+0x118 0x10
  post self @rcx 0x3e0
hook afl_event 1222150
  pre  regs
  pre  self rcx 0x3e0
  post self @rcx 0x3e0
# Round eight (the host of the air shot): the answers the replay (tests/state/air_fire_replay.cpp) had to take from the recorded results.
# The weapon manager's firing-over test and the owner flag, from the Local's own functions only (callers).
hook afl_mgr_over 115e000
  callers 1221c70-1221cc0
  pre  regs
  pre  mgr rcx 0x940
  post regs
hook afl_owner_flag 115c720
  callers 1221dc0-1222060
  post regs
# The time in state vf25 reads (xmm0), the time-scale channel test vf60 reads (al) and the hero gravity vf29 / vf60 read (xmm0).
hook afl_time_in_state 3673d70
  callers 1221c70-1221cc0
  pre  regs
  post regs
hook afl_timescale 1100990
  callers 1221a60-1221c40
  pre  regs
  post regs
hook afl_jumpgravity f2fcf0
  callers 1221a60-1221c40 1221d50-1221dc0
  post regs
hook afl_vf26 1221d10
  pre  self rcx 0x3e0
  post regs
hook afl_vf27 1221cc0
  pre  self rcx 0x3e0
  post regs
hook afl_vf29 1221d50
  pre  self rcx 0x3e0
  post regs
  post self @rcx 0x3e0
