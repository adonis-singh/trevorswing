# Air tricks: port/abilities/air_tricks.cpp, docs/re/abilities/air-tricks.md. Test: tests/abilities/air_tricks_test.cpp.

# HTM input update: trick flags +0xaf8 held, +0xafc released, +0xb00 toggle, +0xb01, +0xb02 requested.
hook at_input 113d250
  post trick  @rcx+0xaf8 0x10

# TransitionAirTrick 0x1133780 (HTM slot 257): (tm, SwingJumpData* rdx, float xmm2, bool force r9b, byte [rsp+0x28]).
hook at_tm 1133780
  pre  regs
  pre  stk    rsp 0x30
  pre  desc   rdx 0x58
  pre  f700   rcx+0x700 0xc
  pre  vel    rcx+0x7a8 0xc
  pre  f7c0   rcx+0x7c0 8
  pre  f7d4   rcx+0x7d4 4
  pre  fb02   rcx+0xb02 1
  pre  tid    img+0xb242f8c 4
  post regs
hook at_grav f2fcf0
  callers 1133780-1133b68
  post regs
hook at_req 3676d30
  callers 1133780-1133b68
  pre  regs
  pre  data   r8 0xa4
  post regs

# HeroStateAirTrick2 processor: OnEnter, trick direction 0x12c3750 (dt xmm1), chain/animation 0x12c3350, chain trick
# 0x12c30d0.
hook at_penter 12c2680
  pre  regs
  pre  td     rdx 0xa4
  pre  this   rcx 0x4e8
  post this   @rcx 0x4e8
hook at_dir 12c3750
  pre  regs
  pre  this   rcx 0x4e8
  post this   @rcx 0x4e8
hook at_trickon 1138620
  callers 12c3750-12c39eb
  post regs
hook at_stickmag 1136cb0
  callers 12c3750-12c39eb
  post regs
hook at_stick 1136c70
  callers 12c3750-12c39eb
  post out    @rdx 12
hook at_cam 1136c40
  callers 12c3750-12c39eb
  post out    @rdx 12
hook at_jstate f2fcd0
  callers 12c3750-12c39eb
  post regs
hook at_chain 12c3350
  pre  regs
  pre  this   rcx 0x4e8
  pre  cfg    [rcx+0x4c0] 0x4b0
  pre  clock  img+0xc10e6e0 0x30
  pre  gptr   [rcx+0xf0]+0x50 8
  post this   @rcx 0x4e8
hook at_ctrick 12c30d0
  pre  regs
  pre  this   rcx 0x4e8
  pre  cfg    [rcx+0x4c0] 0x4b0
  pre  clock  img+0xc10e6e0 0x30
  pre  gptr   [rcx+0xf0]+0x50 8
  post this   @rcx 0x4e8
hook at_override 12c2d80
  pre  regs
  post regs
hook at_animok 28cd810
  callers 12c30d0-12c367e
  pre  regs
  post regs
hook at_comp 29bd7b0
  callers 12c30d0-12c367e
  post regs
hook at_anim 28c7080
  callers 12c30d0-12c367e
  pre  regs
  pre  stk    rsp 0x30
  post regs
  post out    @rdx 8
hook at_ent 28b6720
  callers 12c30d0-12c367e
  pre  regs
  post regs
hook at_range 3257000
  callers 12c30d0-12c367e
  pre  regs
  post regs
hook at_done 3673dc0
  callers 12c3350-12c367e
  pre  regs
  post regs
hook at_phase 3676910
  callers 12c30d0-12c367e
  pre  regs
hook at_reward 1163d30
  callers 12c30d0-12c367e
  pre  regs
hook at_animvar 28ce990
  callers 12c30d0-12c367e
  pre  regs

# HeroStateAirTrick2Local driver: OnEnter, CheckTransitions.
hook at_denter 12c3ba0
  pre  regs
  pre  td     rdx 0xa4
  pre  drv    rcx 0x3c0
  post drv    @rcx 0x3c0
hook at_check 12c3cf0
  pre  regs
  pre  drv    rcx 0x3c0
  post regs
  post drv    @rcx 0x3c0
