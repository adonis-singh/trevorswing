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
  callers 1133780-1133b68 12c4040-12c43cf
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
  callers 12c30d0-12c367e 12c3ba0-12c3cee
  pre  regs
  post regs
  post ent    rax 4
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
  pre  htm    [[rcx+0x128]+0x250]+0x76e 1
  pre  camcd8 [[rcx+0x128]+0x108]+0xcd8 1
  post drv    @rcx 0x3c0
  post htm    [[@rcx+0x128]+0x250]+0x76e 1
  post camcd8 [[@rcx+0x128]+0x108]+0xcd8 1
# Driver after HeroStateJumpLocal_OnEnter returns inside 0x12c3ba0.
hook at_denterj 12c3bc0
  pre  drv    rdi 0x3c0
hook at_lead 3333f10
  callers 12c3ba0-12c3cee
  pre  regs
  pre  b      rcx 0x130
  post b      @rcx 0x130
# HeroStateAirTrick2Local OnExit 0x12c3ee0; at_dexitj: after HeroStateJumpLocal OnExit returns (rdi = driver).
hook at_dexit 12c3ee0
  pre  regs
  pre  drv    rcx 0x3c0
  post trk    [[@rcx+0x128]+0x250]+0x76e 1
  post trk310 [[@rcx+0x128]+0x250]+0x310 0xc
  post camcd8 [[@rcx+0x128]+0x108]+0xcd8 1
  post tm     [@rcx+0x110]+0xaf8 0xc
hook at_dexitj 12c3ef2
  pre  trk    [[rdi+0x128]+0x250]+0x76e 1
  pre  trk310 [[rdi+0x128]+0x250]+0x310 0xc
  pre  camcd8 [[rdi+0x128]+0x108]+0xcd8 1
  pre  tm     [rdi+0x110]+0xaf8 0xc
hook at_xcfg 107dd00
  callers f330b0-f3310d
  post regs
  post cfg    rax+0x1098 4
hook at_xlead 3333eb0
  callers 12c3ee0-12c3fa9
  pre  regs
  pre  b      rcx 0x130
  post b      @rcx 0x130
hook at_xset 3603cd0
  callers 1136170-11361c6
  post regs
hook at_check 12c3cf0
  pre  regs
  pre  drv    rcx 0x3c0
  pre  mv     [rcx+0x128]+0xf8 8
  pre  h      [[rcx+0x128]+0xf8]+0x6e0 4
  post regs
  post drv    @rcx 0x3c0
hook at_vf35 12ea990
  callers 12c3cf0-12c3ed8
  post regs
hook at_gate 12c2ae0
  post regs
hook at_jcheck 12e8950
  callers 12c3cf0-12c3ed8
  post regs
hook at_webzip 111b670
  callers 12c3cf0-12c3ed8
  pre  regs
  post regs
hook at_tm130 1107910
  callers 12c3cf0-12c3ed8
  post regs
hook at_tm128 11076e0
  callers 12c3cf0-12c3ed8
  post regs
hook at_tm3c8 111a870
  callers 12c3cf0-12c3ed8
  pre  regs
  post regs
hook at_tm400 111cb10
  callers 12c3cf0-12c3ed8
  pre  regs
  post regs
hook at_pvf28 12dce10
  callers 12c3cf0-12c3ed8
  post regs
hook at_gnd 35139b0
  callers 12c3cf0-12c3ed8
  post regs
hook at_vf29 12c4040
  callers 12c3cf0-12c3ed8
  pre  regs
  pre  drv    rcx 0x3c0
  pre  xf     [[rcx+0x10]] 0x80
  post regs

# vf29 0x12c4040: processor fields (mid hook after 0x119f3f0 returns it in rax), the [cache+0xf0] vf 0xb0 result
# (mid hook after the call), TransitionFall request, 0x12efcd0.
hook at_vf29p 12c406b
  pre  pd     rax+0x4a8 4
  pre  p4d8   rax+0x4d8 4
hook at_vf29n 12c41dc
  pre  n      rsp+0x70 12
hook at_fall 1103dc0
  callers 12c4040-12c43cf
  pre  regs
  pre  vel    rdx 12
  pre  req    r9 0xa0
  post regs
hook at_vf29e 12efcd0
  callers 12c4040-12c43cf
  pre  regs

# Trick clip anim events, handlers the processor's Activate 0x12c23f0 subscribes: AirTrickTransitionOnEvent 0x12c3060,
# AirTrickTransitionOffEvent 0x12c3020 (phase age 0x3676890 > 0.1 unless 0x32582c0 suppresses the event),
# AirTrickSetToFallDriverEvent 0x12c2ff0 (leaf; event may be null). Event: +0x144 fall anim, +0x148 flag.
hook at_evon 12c3060
  pre  regs
  pre  this   rcx 0x4e8
  pre  ev     rdx 0x150
  pre  clock  img+0xc10e6e0 0x30
  post this   @rcx 0x4e8
hook at_evoff 12c3020
  pre  regs
  pre  this   rcx 0x4e8
  pre  ev     rdx 0x150
  pre  clock  img+0xc10e6e0 0x30
  post this   @rcx 0x4e8
hook at_evfall 12c2ff0
  pre  regs
  pre  this   rcx 0x4e8
  pre  ev     rdx 0x150
  post this   @rcx 0x4e8
hook at_evsupp 32582c0
  callers 12c3020-12c30ce
  post regs
