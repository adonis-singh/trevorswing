# The landing predictor's callees inside 0x1455380 and its issue 0x1454d00, for the replay of the combat mover's main target's place (0x9952d0 runs
# the predictor for a flung target: combat_camera.spec's ccm_tm_pred). The same hooks, names and dumps as harness/hook/specs/testset/landing.spec
# (recorded in the test sets with the hero's jump); the hero's own jumps are recorded here too. Round seventeen, NOT yet loaded in a fight take:
# Coll_GetResult and the hit getters are engine functions every asynchronous cast goes through, so load this file last and drop it if the frame
# rate falls (the replay then takes the predictor's block from ccm_tmain's image after and checks 0x9952d0's own arithmetic).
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
