# HeroTraversalTargeting perch and zip-point candidates (tests/zip/zip_perch_test.cpp). Inside the targeting
# issue 0x11512e0: the gather 0x1142750 over LedgePathHunter list 2 ([cache+0x270], 0xfa1840) with the builders
# 0x1150be0 (type 1 into list +0x13378) and 0x114f6c0 (type 2 into list +0x13328), then the perch sweep issue
# 0x1149db0. The selections 0x14582a0 run in the gather 0x114df80 and in 0x1148210 (HTM vf129's perch record).
# Lists: +0x13310 record count (records at +0x9b10, 0x130 each), +0x13328 type-2 pointers (4) / count +0x13348,
# +0x13378 type-1 pointers (2) / count +0x13388; selection outputs +0x13ec0 (1) / +0x14394 and +0x13410 /
# +0x14380; flags +0x15030 (type-2 issued), +0x15031, +0x1503c.
hook tp_gather 1142750
  pre  regs
  pre  ctx    rcx+0x40 0x228
  pre  lists  rcx+0x13310 0xf0
  pre  dbg    img+0xb223da9 2
  post lists  @rcx+0x13310 0xf0
hook tp_list fa1840
  callers 1142750-11429b5
  pre  regs
  post regs
  post n      @r8 4
  post ents   rax 0x4400
hook tp_stand f2f5b0
  callers 1142750-11429b5
  post regs
  post e      rax 0x44
# Names shared with launch_driver.spec / launch.spec / perch_issue.spec (same dumps; the merge joins callers).
hook pld_resolve 34d2d20
  callers 1142750-11429b5
  pre  ret    rsp 8
  pre  h      rcx 8
  post regs
hook pb_comp 29bd860
  callers 1142750-11429b5 1149db0-114a424 1457130-1457440
  pre  ret    rsp 8
  post regs
  post comp   rax 0xb8
hook pb_comp2 29bea20
  callers 1142750-11429b5 1149db0-114a424 1457130-1457440
  pre  ret    rsp 8
  post regs
  post comp   rax 0xb8
hook tp_b1 1150be0
  pre  regs
  pre  rec    rdx 0x130
  pre  ent    r8 0x44
  post regs
  post rec    @rdx 0x130
  post lists  @rcx+0x13310 0xf0
hook tp_b2 114f6c0
  pre  regs
  pre  rec    rdx 0x130
  pre  ent    r8 0x44
  pre  comp   r9 0x90
  pre  stk    rsp 0x30
  pre  ent5   [rsp+0x28] 0x10
  post regs
  post rec    @rdx 0x130
  post lists  @rcx+0x13310 0xf0
hook tp_bounds 39c130
  callers 114f6c0-114fef6
  pre  regs
  pre  x      [rcx] 0x80
  post out    @rdx 16
hook tp_accept fa1470
  callers 1150be0-1150f14 114f6c0-114fef6
  pre  regs
  pre  e      rcx 0x44
  pre  src    rdx 0x44
  pre  p      r8 12
  pre  dir    r9 12
  pre  stk    rsp 0x38
  post regs
  post e      @rcx 0x44
# 0xfa1530 from 0xfa1470 (all of 0xfa1470's callers; the test pairs it with tp_accept): out rcx, src rdx,
# LedgePath component r8, path transform r9 with its curve (85 points and samples; midtown has up to 81).
hook tp_ledgeat fa1530
  callers fa1514-fa1515
  max_calls_per_frame 80
  pre  regs
  pre  comp   r8 0x90
  pre  R      r9 0xc0
  pre  pts    [r9+0x80] 0x400
  pre  up     [r9+0x88] 0x400
  pre  spl    [r9+0x90] 0x30
  pre  coef   [[r9+0x90]] 0x1000
  pre  sup    [[r9+0x90]+8] 0x400
  pre  seg    [[r9+0x90]+0x10] 0x2a8
  pre  smp    [r9+0xa0] 0x154
  post regs
  post e      @rcx 0x44
hook tp_ref faa060
  callers 114f6c0-114fef6
  pre  e      rcx 0x44
  post e      @rcx 0x44
hook tp_swing 1152e20
  callers 114f6c0-114fef6
  pre  regs
  pre  p      rdx 12
  post regs
hook tp_score 1456b40
  callers 114f6c0-114fef6
  pre  regs
  pre  rec    rcx 0x130
  post regs
hook tp_issue 1149db0
  pre  regs
  pre  o      rdx 12
  pre  lists  rcx+0x13310 0xf0
  pre  flags  rcx+0x15030 0x10
  pre  r0     [rcx+0x13328] 0x130
  pre  r1     [rcx+0x13330] 0x130
  pre  r2     [rcx+0x13338] 0x130
  pre  r3     [rcx+0x13340] 0x130
  post flags  @rcx+0x15030 0x10
  post r0     [@rcx+0x13328] 0x130
  post r1     [@rcx+0x13330] 0x130
  post r2     [@rcx+0x13338] 0x130
  post r3     [@rcx+0x13340] 0x130
hook tp_direct 1457130
  callers 1149db0-114a424
  pre  regs
  pre  p      r8 12
  pre  stk    rsp 0x30
  post regs
hook tp_sweep 1457440
  callers 1149db0-114a424
  pre  regs
  pre  a      r8 12
  pre  b      r9 12
  pre  stk    rsp 0x40
  post regs
hook tp_cpl 28a8970
  callers 1149db0-114a424 1457130-1457440
  pre  ret    rsp 8
  pre  regs
  post regs
# Coll_IssueSweep from 0x1457130 / 0x1457440 (perch_issue.spec's hook, same dumps).
hook pi_sweep 2c00900
  callers 1457282-1457283 1457637-1457638
  pre  ret    rsp 8
  pre  from   r9 12
  pre  to     [rsp+0x28] 12
  pre  rad    rsp+0x30 4
  post h      rax 4
hook pi_cplign f981d0
  callers 1149db0-114a424
  post regs
hook pi_ign 2bd6bc0
  callers 1149db0-114a424
  pre  regs
hook pi_unign 2bd7300
  callers 1149db0-114a424
  pre  regs
hook tp_sel 14582a0
  callers 114df80-114e14d 1148210-1148286
  pre  regs
  pre  stk    rsp 0x30
  post regs
  post out    @r8 0x130
hook tp_perch 1148210
  pre  regs
  pre  flags  rcx+0x15030 0x10
  post regs
  post out    @rcx+0x13ec0 0x130
  post cnt    @rcx+0x14394 4
# Collision results inside 0x14582a0 (launch.spec's hooks, same callers).
hook sel_ready 2beead0
  callers 145832a-145832b
  pre  h      rcx 4
  post regs
hook sel_result 2beea10
  callers 1458337-1458338
  pre  h      rcx 4
  post regs
  post h      @rcx 4
hook sel_kind 2bf1920
  callers 1458358-1458359
  pre  regs
  post regs
hook sel_hit 2bf1720
  callers 145847b-145847c
  pre  regs
  post regs
  post info   rax 0x10
hook sel_hitpos 2bf1a40
  callers 14584de-14584df
  pre  regs
  post pos    rax 12
