# Wall crawl (port/wallcrawl, tests/wallcrawl, docs/re/abilities/wall-crawl.md). Drivers are the
# HeroStateWallCrawl*Local states: Base 0x1e8 bytes, Enter 0x160, Idle 0x1f0, Move 0x2a8, Perch 0x220,
# ToJump 0x150; WallRunToWallCrawlLocal 0x1e8. Engine hooks shared with wallrun.spec merge by name; the crawl
# code range is 13da000-13f4000.

hook wc_tm 1122ad0
  max_calls_per_frame 4
  pre  regs
  post regs

# State entry and exit.
hook wc_enter_on 13e2960
  pre  regs
  pre  drv    rcx 0x160
  pre  td     rdx 0x100
  post drv    @rcx 0x160
hook wc_enter_check 13e2ac0
  pre  drv    rcx 0x160
  post regs
hook wc_idle_on 13e7eb0
  pre  regs
  pre  drv    rcx 0x1f0
  post drv    @rcx 0x1f0
hook wc_idle_check 13e7f10
  pre  drv    rcx 0x1f0
  post regs
  post drv    @rcx 0x1f0
hook wc_move_on 13e9ff0
  pre  regs
  pre  drv    rcx 0x2a8
  pre  td     rdx 0x100
  post drv    @rcx 0x2a8
hook wc_move_check 13ea460
  pre  drv    rcx 0x2a8
  post regs
  post drv    @rcx 0x2a8
hook wc_move_off 13eadf0
  pre  regs
  pre  drv    rcx 0x2a8
  post drv    @rcx 0x2a8

# Per frame. Move batch A instance 0x13ee5e0 = vf19 0x13eb1f0, vf28 0x13ec700, vf29 0x13ec820, then the
# processor message; base vf19 0x13dbf30 (Idle, Corner, Perch, ToZip, WallRunToWallCrawl); batch B step
# 0x13dca40 (vf23, vf24, message, vf20 0x13dc060).
hook wc_move_a 13ee5e0
  pre  regs
  pre  drv    rcx 0x2a8
  post drv    @rcx 0x2a8
hook wc_move_m 13eb1f0
  pre  regs
  pre  drv    rcx 0x2a8
  pre  mover  [[rcx+0x128]+0xf8] 0x620
  pre  xform  [[rcx+0x10]] 64
  pre  o118   [[rcx+0x118]] 8
  pre  mode   img+0xb25ad30 4
  post drv    @rcx 0x2a8
hook wc_move_28 13ec700
  pre  regs
  pre  drv    rcx 0x2a8
  post drv    @rcx 0x2a8
hook wc_move_29 13ec820
  pre  regs
  pre  drv    rcx 0x2a8
  post drv    @rcx 0x2a8
hook wc_base_m 13dbf30
  pre  regs
  pre  drv    rcx 0x1f0
  pre  xform  [[rcx+0x10]] 64
  post drv    @rcx 0x1f0
hook wc_phaseb 13dca40
  pre  regs
  pre  drv    rcx 0x2a8
  post drv    @rcx 0x2a8
hook wc_base_20 13dc060
  pre  regs
  pre  drv    rcx 0x2a8
  post drv    @rcx 0x2a8
hook wc_idle_b 13e8960
  pre  regs
  pre  dp     rcx 8
  pre  drv    [rcx] 0x1f0
  post drv    [@rcx] 0x1f0

# Engine answers inside the crawl code.
hook wrx_stick 144e060
  callers 13da000-13f4000
hook wrx_anim_ltime 28cc750
  callers 13da000-13f4000
hook wrx_facereq 28c8f30
  callers 13da000-13f4000
hook wrx_comp_860 29bd860
  callers 13da000-13f4000
hook wrx_comp_a20 29bea20
  callers 13da000-13f4000
hook fn_f31670 f31670
  pre  regs
  pre  dir    rdx 12
  pre  mag    r8 4
  pre  stk    rsp 0x40
  post regs
  post dir    @rdx 12
  post mag    @r8 4
hook wc_f310a0 f310a0
  callers 13da000-13f4000
  pre  ret    rsp 8
  pre  regs
  post regs
hook wc_rng 307ec20
  callers 13ec37d-13ec382
  post regs
