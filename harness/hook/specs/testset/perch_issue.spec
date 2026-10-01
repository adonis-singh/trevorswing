# HeroPerchTargeting sweep issue 0x10c0f70 and target change update 0x10c5520 (tests/launch/issue_test.cpp).
# Issue: targeting + view at entry, targeting at return; its world queries and collision requests by call site.
hook pi_issue 10c0f70
  pre  regs
  pre  t      rcx 0xfc0
  pre  origin rdx 12
  pre  view   [rcx+0xf28] 0x200
  pre  frame  img+0xc10e708 4
  post t      @rcx 0xfc0
# Sweeps from IssueDirectTestRadius 0x1457130, 0x1457590 and the aim sweep; ray from IssueSandTest 0x14578a0.
hook pi_sweep 2c00900
  callers 1457282-1457283 1457637-1457638 10c1d49-10c1d4a
  pre  ret    rsp 8
  pre  from   r9 12
  pre  to     [rsp+0x28] 12
  pre  rad    rsp+0x30 4
  post h      rax 4
hook pi_ray 2c006d0
  callers 1457920-1457921
  pre  ret    rsp 8
  pre  from   r9 12
  pre  to     [rsp+0x28] 12
  post h      rax 4
# Component lookups (CustomPointLaunch, LedgePathCylinderCrawl in the issue, BendableLine in 0x1457130); the
# record entity exists when one of them is called.
hook pb_comp 29bd860
  callers 10c10d2-10c10d3 10c111b-10c111c 145718c-145718d
  pre  ret    rsp 8
  post regs
  post comp   rax 0xb8
hook pb_comp2 29bea20
  callers 10c10dd-10c10de 10c112a-10c112b 1457197-1457198
  pre  ret    rsp 8
  post regs
  post comp   rax 0xb8
hook pi_cplign f981d0
  callers 10c10ed-10c10ee
  post regs
hook pi_ign 2bd6bc0
  callers 10c126a-10c126b
  pre  regs
hook pi_unign 2bd7300
  callers 10c1d71-10c1d72
  pre  regs
hook pi_cplact f98540
  callers 10c193a-10c193b
  post regs
hook pi_cplent f98190
  callers 10c194a-10c194b
  post regs
  post shape  [rax] 0x60
hook pi_cplpt f97c90
  callers 10c1a6a-10c1a6b
  pre  d      [rsp+0x28] 12
  post q      @r8 12
  post n      @r9 12
# Helpers, for locating mismatches.
hook pi_aim 10bf850
  callers 10c1291-10c1292 10c12b0-10c12b1
  pre  regs
  pre  o      rdx 12
  pre  p      r8 12
  post out    @rcx 12
hook pi_lift 10c1e40
  callers 10c14fe-10c14ff 10c1531-10c1532
  pre  o      rdx 12
  pre  p      r8 12
  pre  n      r9 12
  pre  v      [rsp+0x28] 12
  post out    @rcx 12
hook pi_closest 30d4560
  callers 10c1830-10c1831 10c1854-10c1855
  pre  a      rdx 12
  pre  b      r8 12
  pre  p      r9 12
  post out    @rcx 12
hook pi_origin 1457040
  callers 10be65f-10be660 10c599c-10c599d
  pre  regs
  pre  view   rdx 0x200
  post out    @rcx 12
# Target change update (dt in xmm1); messages 0x2a3eea0 by call site, payload (+0x138, 8 bytes) read right
# after it is written.
hook pi_change 10c5520
  pre  regs
  pre  t      rcx 0xfc0
  post t      @rcx 0xfc0
hook pi_msg 2a3eea0
  callers 10c5614-10c5615 10c56d9-10c56da 10c577f-10c5780 10c5839-10c583a
  pre  ret    rsp 8
  pre  regs
hook pi_pay1 10c563e
  pre  m      rax+0x138 8
hook pi_pay2 10c5703
  pre  m      rax+0x138 8
hook pi_pay3 10c578b
  pre  m      rax+0x138 8
hook pi_pay4 10c5868
  pre  m      rax+0x138 8
# Targeting setup 0x10c5a60 (dt in xmm1) and its queries. The lock entity exists when 0x10c5e28 is reached.
hook pi_setup 10c5a60
  pre  regs
  pre  t      rcx 0xfc0
  pre  view   [rcx+0xf28] 0x200
  post t      @rcx 0xfc0
hook pi_cfg 107e2d0
  callers 10c5a9a-10c5a9b
  post regs
hook pi_pos 29ba760
  callers 10c5ae6-10c5ae7
  post p      rax 12
hook pi_range 107d590
  callers 10c5b49-10c5b4a
  pre  regs
  pre  pos    rdx 12
  post d      rax 0x24
  pre  dp     [rcx+0x48]+0x510 8
  pre  dl     [[rcx+0x48]+0x510] 0x600
  pre  da     [[[rcx+0x48]+0x510]+0x30] 0x190
  pre  op     [rcx+0x48]+0x530 8
  pre  ol     [[rcx+0x48]+0x530] 0x600
  pre  oa     [[[rcx+0x48]+0x530]+0x30] 0x190
hook pi_angle 107d480
  callers 10c5b5c-10c5b5d
  pre  regs
  pre  pos    rdx 12
  post d      rax 0x48
  pre  dp     [rcx+0x48]+0x510 8
  pre  dl     [[rcx+0x48]+0x510] 0x600
  pre  da     [[[rcx+0x48]+0x510]+0x40] 0x2d0
  pre  op     [rcx+0x48]+0x530 8
  pre  ol     [[rcx+0x48]+0x530] 0x600
  pre  oa     [[[rcx+0x48]+0x530]+0x40] 0x2d0
hook pi_flag22 fa5000
  callers 10c5c8c-10c5c8d
  post regs
hook pi_vel 10c5cb6
  pre  v      rax 12
hook pi_lockent 10c5e28
  pre  regs
hook pi_hunter fa2420
  callers 10c5e9a-10c5e9b
  pre  regs
# Perch targeting frame (tests/launch/frame_test.cpp): the HeroPerchTargeting batch updates (ClassInfo +0x00
# update, +0x10 setup, +0x20 issue) with the first targeting of the list before and after.
hook ptf_update 10be6c0
  max_calls_per_frame 4
  pre  regs
  pre  tp     rcx 8
  pre  t      [rcx] 0xfc0
  pre  frame  img+0xc10e708 4
  pre  dbg    img+0xb223da3 1
  post t      [@rcx] 0xfc0
hook ptf_setup 10be790
  max_calls_per_frame 4
  pre  regs
  pre  tp     rcx 8
  pre  t      [rcx] 0xfc0
  pre  view   [[rcx]+0xf28] 0x200
  pre  glob   img+0xb2159f0 4
  post t      [@rcx] 0xfc0
hook ptf_issue 10be550
  max_calls_per_frame 4
  pre  regs
  pre  tp     rcx 8
  pre  t      [rcx] 0xfc0
  pre  view   [[rcx]+0xf28] 0x200
  pre  frame  img+0xc10e708 4
  post t      [@rcx] 0xfc0
# Markup candidates 0x10c00d0: ZipToPerchMarkup list, each component with its owner and position, entity
# lookups, LedgePath lookups (pb_comp / pb_comp2), LedgeRef set, owner world matrix (in 0xbbafc0), inserts.
hook pm_list 2cf8190
  callers 10c0188-10c0189
  post list   @rdx 16
hook pm_comp 29bd7b0
  callers 10c01d0-10c01d1
  max_calls_per_frame 64
  post comp   rax 0x78
  post owner  [rax+0x10] 0x20
  post pos    [[rax+0x10]]+0x30 12
  post def    img+0xa0199b0 12
hook pm_ent 28a8970
  callers 10c0426-10c0427
  max_calls_per_frame 64
  pre  id     rcx 4
  post regs
  post idw    rax+8 8
hook pb_comp 29bd860
  callers 10c0454-10c0455
  pre  ret    rsp 8
  post regs
  post comp   rax 0xb8
hook pb_comp2 29bea20
  callers 10c045f-10c0460
  pre  ret    rsp 8
  post regs
  post comp   rax 0xb8
hook pm_set faa0a0
  callers 10c049a-10c049b
  max_calls_per_frame 16
  pre  h      rdx 8
  pre  regs
  post e      @rcx 0x44
hook pm_world 3967b0
  callers bbafe4-bbafe5
  max_calls_per_frame 16
  pre  ret    rsp 8
  post m      @rdx 64
hook pm_ins 10becc0
  callers 10c0589-10c058a
  max_calls_per_frame 16
  pre  cand   rdx 0x130
# LedgePathHunter Update 0xfa24f0, for the frame order of the hunter against the perch updates.
hook pi_lpupd fa24f0
  max_calls_per_frame 4
  pre  h      rcx 8
