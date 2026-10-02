# Ground locomotion (docs/re/abilities/ground-locomotion.md): HeroStateRun processor (0xb248790, 0x188) and driver
# RunLocal (0xb2488c0, 0x358), HeroStateIdle processor (0xb2503d0, 0x170) and driver IdleLocal (0xb2507c0, 0x180).
# Every state function dumps its object before and after, the actor (matrix and the forward record at +0x78), the
# mover and the graph's root motion block (+0x540..+0x630: platform velocity +0x54c, root record +0x5b0..+0x624);
# the engine callees the motion reads (speed / steering configs, time in state, graph phase, speed approach, goto
# driver, obstacle push) are hooked with callers limited to Run code 0x12ff6f0-0x130a500 and Idle code
# 0x1360320-0x1365000.
hook run_dmotion 1308910
  pre  regs
  pre  drv    rcx 0x358
  pre  actor  [[rcx+0x10]] 0x80
  pre  mover  [[rcx+0x128]+0xf8] 0x780
  pre  groot  [[rcx+0x128]+0x50]+0x540 0xf0
  pre  ft     img+0xc10e6e8 8
  post regs
  post drv    @rcx 0x358
  post mover  [[@rcx+0x128]+0xf8] 0x780
hook run_dupdate 1307c20
  pre  regs
  pre  drv    rcx 0x358
  pre  actor  [[rcx+0x10]] 0x80
  pre  ft     img+0xc10e6e8 8
  post regs
  post drv    @rcx 0x358
hook run_speed 1307780
  pre  regs
  pre  drv    rcx 0x358
  pre  inp    r8 0x20
  post regs
  post drv    @rcx 0x358
hook run_facing 1303ab0
  pre  regs
  pre  drv    rcx 0x358
  pre  dir    r8 0xc
  pre  actor  [[rcx+0x10]] 0x80
  pre  mover  [[rcx+0x128]+0xf8] 0x780
  post regs
  post out    @rdx 0xc
  post drv    @rcx 0x358
hook run_motion 13030c0
  pre  regs
  pre  drv    rcx 0x358
  pre  dir    r8 0xc
  pre  args   rsp+0x28 0x20
  pre  actor  [[rcx+0x10]] 0x80
  pre  mover  [[rcx+0x128]+0xf8] 0x780
  pre  groot  [[rcx+0x128]+0x50]+0x540 0xf0
  post regs
  post out    @rdx 0xc
  post drv    @rcx 0x358
hook run_daction 1306c60
  pre  regs
  pre  drv    rcx 0x358
  pre  a      r8 0xc
  pre  b      r9 0xc
  post drv    @rcx 0x358
  post a      @r8 0xc
  post b      @r9 0xc
hook run_paction 12ff8e0
  pre  regs
  pre  proc   rcx 0x188
  pre  msg    rdx 0x420
  pre  actor  [[rcx+0x10]] 0x80
  pre  mover  [[rcx+0xf0]+0xf8] 0x780
  post regs
  post proc   @rcx 0x188
  post mover  [[@rcx+0xf0]+0xf8] 0x780
hook run_plean 12ffdb0
  pre  regs
  pre  proc   rcx 0x188
  pre  actor  [[rcx+0x10]] 0x80
  pre  mover  [[rcx+0xf0]+0xf8] 0x780
  post regs
  post proc   @rcx 0x188
hook run_penter 12ff7a0
  pre  regs
  pre  proc   rcx 0x188
  pre  data   rdx 0xa0
  pre  mover  [[rcx+0xf0]+0xf8] 0x780
  post proc   @rcx 0x188
hook run_pexit 12ff6f0
  pre  regs
  pre  proc   rcx 0x188
  post proc   @rcx 0x188
hook run_denter 13027c0
  pre  regs
  pre  drv    rcx 0x358
  pre  data   rdx 0xa0
  pre  mover  [[rcx+0x128]+0xf8] 0x780
  post drv    @rcx 0x358
hook run_dcheck 1302b90
  pre  regs
  pre  drv    rcx 0x358
  post regs
  post drv    @rcx 0x358
hook run_dexit 1302bf0
  pre  regs
  pre  drv    rcx 0x358
  post drv    @rcx 0x358
hook idle_dupdate 13649f0
  pre  regs
  pre  drv    rcx 0x180
  pre  actor  [[rcx+0x10]] 0x80
  pre  mover  [[rcx+0x128]+0xf8] 0x780
  pre  ft     img+0xc10e6e8 8
  post regs
  post drv    @rcx 0x180
  post mover  [[@rcx+0x128]+0xf8] 0x780
hook idle_denter 1363450
  pre  regs
  pre  drv    rcx 0x180
  pre  data   rdx 0xa0
  post drv    @rcx 0x180
hook idle_dcheck 1363590
  pre  regs
  pre  drv    rcx 0x180
  post regs
  post drv    @rcx 0x180
hook idle_dexit 13635d0
  pre  regs
  pre  drv    rcx 0x180
  post drv    @rcx 0x180
hook idle_dvf19 13636a0
  pre  regs
  pre  drv    rcx 0x180
  post regs
  post drv    @rcx 0x180
hook idle_dground 1363bf0
  pre  regs
  pre  drv    rcx 0x180
  post regs
  post drv    @rcx 0x180
hook idle_dmove 1363f40
  pre  regs
  pre  drv    rcx 0x180
  post regs
  post drv    @rcx 0x180
hook idle_didle 1364060
  pre  regs
  pre  drv    rcx 0x180
  post regs
  post drv    @rcx 0x180
hook idle_penter 1360320
  pre  regs
  pre  proc   rcx 0x170
  pre  data   rdx 0xa0
  pre  mover  [[rcx+0xf0]+0xf8] 0x780
  post proc   @rcx 0x170
hook idle_pexit 1360860
  pre  regs
  pre  proc   rcx 0x170
  post proc   @rcx 0x170
hook idle_pvf27 1361070
  pre  regs
  pre  proc   rcx 0x170
  pre  actor  [[rcx+0x10]] 0x80
  pre  mover  [[rcx+0xf0]+0xf8] 0x780
  post regs
  post proc   @rcx 0x170
hook idle_pvf28 13615e0
  pre  regs
  pre  proc   rcx 0x170
  post regs
  post proc   @rcx 0x170
hook gm_speedcfg 107c810
  callers 12ff6f0-130a500 1360320-1365000
  post regs
  post cfg    rax 0x40
hook gm_walkcfg 107cfb0
  callers 12ff6f0-130a500 1360320-1365000
  post regs
  post cfg    rax 0x40
hook gm_sprintcfg 107ccb0
  callers 12ff6f0-130a500 1360320-1365000
  post regs
  post cfg    rax 0x40
hook gm_steercfg 107c820
  callers 12ff6f0-130a500 1360320-1365000
  post regs
  post cfg    rax 0x50
hook gm_steerwalk 107cfe0
  callers 12ff6f0-130a500 1360320-1365000
  post regs
  post cfg    rax 0x50
hook gm_steersprint 107ccc0
  callers 12ff6f0-130a500 1360320-1365000
  post regs
  post cfg    rax 0x50
hook gm_timestate 3673d70
  callers 12ff6f0-130a500 1360320-1365000
  pre  regs
  post regs
hook gm_timephase 3673d20
  callers 12ff6f0-130a500 1360320-1365000
  pre  regs
  post regs
hook gm_graphphase 28cc750
  callers 12ff6f0-130a500 1360320-1365000
  pre  regs
  post regs
hook gm_approach 3113e30
  callers 12ff6f0-130a500 1360320-1365000
  pre  regs
  pre  args   rsp+0x28 8
  post regs
hook gm_goto 10981d0
  callers 12ff6f0-130a500 1360320-1365000
  post regs
hook gm_push f31e30
  callers 12ff6f0-130a500 1360320-1365000
  pre  regs
  pre  a      rdx 0xc
  pre  b      r8 0xc
  pre  args   rsp+0x28 0x28
  post regs
  post a      @rdx 0xc
  post b      @r8 0xc
  post o1     [@rsp+0x28] 0xc
  post o2     [@rsp+0x30] 0xc
