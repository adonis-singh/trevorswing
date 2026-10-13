# What a web shot's hit does to its target (docs/re/web-shooter.md, round four): the damage action's event, the web
# status tracker, the hit react and the wall stick. Record with gadgets/shot.spec and enemyreact/fight.spec (every
# actor's state enters).
hook sad_vf2 364a600
  pre  regs
  pre  action rcx 0xf0
  pre  templates [rcx+0xa8] 0x100
  pre  shot rdx 0x300
  pre  msg r8 0x300
  post regs
  post action @rcx 0xf0
hook sad_vf1 364aa20
  pre  regs
  pre  action rcx 0xf0
  pre  shot rdx 0x300
  pre  target r8 0x100
  pre  pos r9 0xc
  pre  stack rsp 0x80
  post regs
hook sad_event 364b440
  pre  regs
  pre  event rdx 0x400
  post regs
  post event @rdx 0x400
hook sad_status 3426110
  pre  regs
  pre  event rcx 0x400
  post regs
  post event @rcx 0x400
hook webbed_add 16e5d60
  pre  regs
  pre  self rcx 0x500
  post regs
  post self @rcx 0x500
hook tracker_add 16ae270
  pre  regs
  pre  self rcx 0x500
  post regs
  post self @rcx 0x500
hook hitreact_event 69b780
  pre  regs
  pre  self rcx 0x500
  pre  event rdx 0x400
  post regs
  post self @rcx 0x500
hook wallstuck_enter 896610
  pre  regs
  pre  self rcx 0x300
  pre  request rdx 0x100
  post regs
  post self @rcx 0x300
hook dq_3409830 3409830
  max_calls_per_frame 16
  pre  regs
  post regs
  post out rax 0x400
hook dq_34098f0 34098f0
  max_calls_per_frame 16
  pre  regs
  post regs
  post out rax 0x400
hook dq_34097e0 34097e0
  max_calls_per_frame 16
  pre  regs
  post regs
  post out rax 0x400
hook splash_hit 159f8a0
  pre  regs
  pre  self rcx 0x200
  pre  stack rsp 0x60
  post regs
  post self @rcx 0x200
hook shot_post 2a3eea0
  callers 1691000-1693000 3607000-3608000 364a000-364c000 16e5000-16e7000 16ae000-16af000
  pre  regs
  pre  a_rdx rdx 0x40
  post regs
