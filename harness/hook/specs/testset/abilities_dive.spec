# Dives: port/abilities/dive.cpp, docs/re/abilities/dive.md. Test: tests/abilities/dive_test.cpp.

# HeroStateFallLocal / StrafeFallLocal vf45: dive input, auto dive (vf19 0x12d3290), fall caps.
# input: the HeroButtonCache the 0x1056720/0x1056430/0x1056290 queries read (= [TM+0x60]).
hook dv_fall 12d3750
  pre  regs
  pre  drv    rcx 0x3c0
  pre  actor  [rcx+0x10] 0xb0
  pre  clock  img+0xc10e6e0 0x30
  pre  tm7c0  [rcx+0x110]+0x7c0 4
  pre  trk    [[rcx+0x128]+0x250]+0x76d 1
  pre  height [[rcx+0x128]+0xf8]+0x6e0 4
  pre  minh   img+0x99c1880 4
  pre  inptr  [rcx+0x110]+0x60 8
  pre  input  [[rcx+0x110]+0x60] 0x2840
  post drv    @rcx 0x3c0

# Fall vf45 0x12d3750 inlines the same queries as DiveButton 0x12d4a10; native returns are in both ranges.
hook dv_held 1056430
  callers 12d383c-12d3868 12d4ab3-12d4ade
  pre regs
  pre stk rsp 0x38
  post regs
hook dv_holdtime 1056290
  callers 12d3878-12d3879 12d4aee-12d4aef
  pre regs
  post regs

# TransitionAirDive (HTM slot 126): swing-fail dive entry.
hook dv_tm_airdive 111c4e0
  pre  regs
  pre  tm     rcx 0xbc0
  pre  clock  img+0xc10e6e0 0x30
  pre  cfg    [[[[rcx+0x658]+0x80]+0x48]+0x40]+0x7b0 0x10
  pre  mover  [[rcx+0x658]+0xf8] 0x6e4
  pre  w0     img+0xb24286c 4
  post regs
  post ab0    @rcx+0xab0 1
hook fn_1138d30 1138d30
  pre  regs
  post regs
hook dv_volume 1453e60
  pre  regs
  post regs
hook dv_ready258 11491b0
  pre  regs
  post regs
hook SSM_RequestState 3676d30
  pre  regs
  pre  data   r8 0x100
  post regs

# HeroStateAirDiveLocal OnEnter / CheckTransitions.
hook dv_airdive_enter 12bd2e0
  pre  regs
  pre  td     rdx 0x40
  post drv    @rcx 0x168
hook dv_airdive_check 12bd530
  pre  regs
  pre  drv    rcx 0x168
  pre  actor  [rcx+0x10] 0xb0
  pre  clock  img+0xc10e6e0 0x30
  pre  h50    [[rcx+0x128]+0x50] 0xb0
  pre  posy   [[rcx+0x10]]+0x34 4
  post regs
hook anim_ltime 28cc750
  pre  ret    rsp 8
  pre  regs
  post regs
hook fn_f2fcf0 f2fcf0
  pre  regs
  post regs
hook TM_TransitionFall 1103dc0
  pre  regs
  pre  vel    rdx 12
  pre  data   r9 0xa0
  post regs
