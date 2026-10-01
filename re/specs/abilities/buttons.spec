# HeroButtonCache (docs/re/abilities/buttons.md): the per-frame slot update 0x10573b0 with the input state of
# each bound slot (0x29df650), and every query and write on the cache between updates: Pressed 0x1056720,
# Down 0x1056910, Consume 0x1056b90 (with its shared-input test 0x14777b0), Block 0x1057040, forced press
# 0x1056f40.
hook bc_update 10573b0
  pre  regs
  pre  cache  rcx 0x2808
  pre  clock  img+0xc10e6e0 0x30
  pre  g50cfa img+0xbb50cf8 4
  post cache  @rcx 0x2808
hook bc_state 29df650
  callers 10573b0-1057b9f
  pre  regs
  post out    @rdx 2
hook bc_pressed 1056720
  pre  regs
  pre  stk    rsp 0x30
  post regs
hook bc_down 1056910
  pre  regs
  post regs
hook bc_consume 1056b90
  pre  regs
  pre  stk    rsp 0x30
hook bc_share 14777b0
  callers 1056c30-1056f39
  pre  regs
  post regs
hook bc_block 1057040
  pre  regs
hook bc_force 1056f40
  pre  regs
