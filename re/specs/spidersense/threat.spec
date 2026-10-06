# MSM2's attack warnings (docs/re/spider-sense.md): the bots' calls into the HeroDodgeManager attack queue
# (RegisterAttack 0x108fe30 op 0, 0x108fb90 op 1, 0x108fbf0 op 3), the drain's AddAttack 0x10846b0, the attack window
# update 0x108b1f0 and the manager update 0x108dde0 (attack records +0x58..+0xa58, count +0xa58, summary flags
# +0x1cd0..+0x1da0), the dodge decision per attack 0x1088650, the dodge start, and HeroSpiderSenseManager (0x3b0
# bytes): its update 0x10f5a60, warning start 0x10f54a0 / stop 0x10f5700, imminent danger on 0x10f5110 / off 0x10f4c10,
# attacker count +1 0x10f50a0 / -1 0x10f4b90. Game time img+0xc10e6e0 (double), frame img+0xc10e6f4.
hook ss_reg 108fe30
  pre  regs
  pre  desc   r8 0x80
  pre  axf    [rcx] 0x40
  pre  actor  rcx 0x10
  pre  ret    rsp 8
hook ss_end 108fb90
  pre  regs
  pre  actor  rcx 0x10
  pre  ret    rsp 8
hook ss_hit 108fbf0
  pre  regs
  pre  actor  rcx 0x10
  pre  ret    rsp 8
hook ss_add 10846b0
  pre  regs
  pre  desc   r8 0x80
  pre  atk    rcx+0x58 0xa08
  post atk    @rcx+0x58 0xa08
hook ss_win 108b1f0
  max_calls_per_frame 4
  pre  regs
  pre  t      img+0xc10e6e0 8
  pre  fr     img+0xc10e6f4 4
  pre  atk    rcx+0x58 0xa08
  pre  sum    rcx+0x1cd0 0xd0
  pre  hxf    [[rcx+0x10]] 0x40
  post atk    @rcx+0x58 0xa08
  post sum    @rcx+0x1cd0 0xd0
hook ss_mgr 108dde0
  max_calls_per_frame 2
  pre  regs
  pre  t      img+0xc10e6e0 8
  pre  atk    rcx+0x58 0xa08
  pre  sum    rcx+0x1cd0 0xd0
  post atk    @rcx+0x58 0xa08
  post sum    @rcx+0x1cd0 0xd0
hook ss_react 1088650
  pre  regs
  pre  out    [rsp+0x28] 0x10
  post regs
  post atk    @rcx+0x58 0xa08
  post out    entry:[@rsp+0x28] 0x10
hook ss_start 1088d40
  pre  regs
  pre  dir    r9 0xc
  pre  ret    rsp 8
hook ss_sense 10f5a60
  max_calls_per_frame 2
  pre  regs
  pre  ss     rcx 0x3b0
  post ss     @rcx 0x3b0
hook ss_warn_on 10f54a0
  pre  regs
  pre  ret    rsp 8
hook ss_warn_off 10f5700
  pre  regs
  pre  ret    rsp 8
hook ss_imm_on 10f5110
  pre  regs
  pre  ret    rsp 8
hook ss_imm_off 10f4c10
  pre  regs
  pre  ret    rsp 8
hook ss_inc 10f50a0
  pre  regs
  pre  ret    rsp 8
hook ss_dec 10f4b90
  pre  regs
  pre  ret    rsp 8
hook nav_hero f02130
  max_calls_per_frame 1
  pre  xf  [[rcx+0x10]] 0x40
hook nav_cam2 999a50
  max_calls_per_frame 4
  post cam [[@rcx+0x10]] 0x80
hook wt_upd fde4b0
  max_calls_per_frame 64
  pre  c   rcx 0x150
  pre  xf  [[rcx+0x10]] 0x40
hook ss_dtime 108ed90
  pre  regs
  pre  desc   rcx 0x80
  post regs
hook ss_ptime 1087420
  pre  regs
  post regs
hook ss_diff beac40
  callers 108ed90-108f020 1087420-1087650 108f320-108f340
  pre  regs
  post out    entry:@rdx 0x18
hook ss_cfg 107db10
  callers 108b1f0-108c620
  max_calls_per_frame 1
  post cfg rax 0x1410
  post tsa [rax+0xe0] 0x68
  post tsp [rax+0xf0] 0x68
  post tsac [rax+0x100] 0x68
  post tspc [rax+0x110] 0x68
  post tsn [rax+0xe8] 0x20
  post pen [rax+0x12b0] 0x40
hook ss_set 107ddc0
  callers 10846b0-1084cf4
  post s rax 0x400
hook ss_tm 108ceb0
  max_calls_per_frame 1
  pre tm [[rcx+0x48]+0xb8]+0xb60 0x10
  pre glb img+0x99e7728 8
  pre glb2 img+0xb220420 0x20
