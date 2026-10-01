# Landing predictor (tests/predict/landing_test.cpp): PredictTrajectory 0x1455380 from HeroStateJump batch A (hook
# shared with state-machine.spec; its dumps are repeated here so this file records alone, plus the result block
# before the call and the flags argument) and its callees inside 0x1455380 and IssueTrajectory 0x1454d00: collision
# results and hit accessors, the synchronous ray, the probe permission 0x28a5b60 and the sweep/ray issue. Hook names
# are shared with launch*.spec and perch_issue.spec where the function is hooked there.
hook fn_1455380 1455380
  callers 12df410-12df966
  pre  ret    rsp 8
  pre  regs
  pre  stk    rsp+0x20 0x30
  pre  p      r8 12
  pre  v      r9 12
  pre  blk    rdx 0x2a8
  pre  flags  rsp+0x50 4
  post proc   @rdx-0x108 0x4e8
  post mover  [[@rdx-0x108+0xf0]+0xf8] 0x780
hook sel_result 2beea10
  callers 1455380-1456122
  pre  h      rcx 4
  post regs
hook sel_hitpos 2bf1a40
  callers 1455380-1456122
  pre  regs
  post pos    rax 12
hook lp_hitflags 2bf1880
  callers 1455380-1456122
  pre  regs
  post regs
hook pld_frac 2bf1a80
  callers 1455380-1456122
  pre  regs
  post regs
hook lp_hitnormal 2bf1960
  callers 1455380-1456122
  pre  regs
  post n      rax 12
hook sel_hit 2bf1720
  callers 1455380-1456122
  pre  regs
  post regs
  post info   rax 0x10
hook lp_raynow 2c00720
  callers 1455380-1456122
  pre  from   r8 12
  pre  to     r9 12
  post regs
hook lp_allowed 28a5b60
  callers 1454d00-1455377
  post regs
hook pi_sweep 2c00900
  callers 1454d00-1455377
  pre  ret    rsp 8
  pre  from   r9 12
  pre  to     [rsp+0x28] 12
  pre  rad    rsp+0x30 4
  post h      rax 4
hook pi_ray 2c006d0
  callers 1454d00-1455377
  pre  ret    rsp 8
  pre  from   r9 12
  pre  to     [rsp+0x28] 12
  post h      rax 4
