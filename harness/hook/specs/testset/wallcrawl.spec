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
# Corner: shared OnEnter (request 0x94 bytes; +0x274 clip, +0x290 roof; attitude = the Hero::Attitude level that 0x13dd8e0 reads),
# driver OnEnter and CheckTransitions.
hook wc_corner_on 13dd150
  pre  regs
  pre  td     rdx 0x94
  pre  actor  [[rcx+0x10]] 0x40
  post st     @rcx 0x298
  post attitude [[@rcx+0xf0]+0x2a8]+0x50 4
# Corner batch A 0x13dd4f0(states, count, dt): actor transform and graph +0x5b0 (clip root motion so far) as read.
hook wc_corner_a 13dd4f0
  pre  regs
  pre  st     [rcx] 0x298
  pre  actor  [[[rcx]+0x10]] 0x40
  pre  root   [[[rcx]+0xf0]+0x50]+0x5b0 0x20
  post st     [@rcx] 0x298
# Engine answers inside the Corner code (0x13dd150-0x13dfd10); clip instances and anim time are wrx_anim_inst
# and wrx_anim_ltime above.
hook wcc_getvar 28d2a10
  callers 13dd150-13dfd10
  pre  regs
  post v      @rdx 4
hook wcc_setvar 28cebc0
  callers 13dd150-13dfd10
  pre  regs
hook wcc_clipsel 28ce180
  callers 13dd150-13dfd10
  pre  regs
hook wcc_clipvar 28db050
  callers 13dd150-13dfd10
  pre  regs
hook wcc_event 3257000
  callers 13dd150-13dfd10
  pre  regs
  post regs
hook wcc_cliproot 28d79e0
  callers 13dd150-13dfd10
  pre  regs
  post out    @rdx 0x20
hook wcc_bone 28da300
  callers 13dd150-13dfd10
  pre  regs
  pre  stk    rsp 0x38
  post out    @rdx 64
hook wcc_release 28cc150
  callers 13dd150-13dfd10
  pre  regs
hook wcc_request 28c7080
  callers 13dd150-13dfd10
  pre  regs
hook wcc_alen 28cc330
  callers 13dd150-13dfd10
  post regs
hook wcc_mup 3509be0
  callers 13dd150-13dfd10
  pre  up     rdx 12
hook wcc_mmove 3514690
  callers 13dd150-13dfd10
  pre  d      rdx 12
  pre  rot    r8 0x24
hook wcc_mface 3514d60
  callers 13dd150-13dfd10
  pre  f      rdx 12
hook wcc_mstop 3514aa0
  callers 13dd150-13dfd10
  pre  regs
# Corner driver batch A 0x13dfba0(drivers, count, dt): the zip and jump presses (0x13dc7c0, 0x13dc7f0), the crawl
# speed config's full-stick magnitude (+0x20), the stick magnitude and the graph rate.
hook wc_cornerl_a 13dfba0
  pre  regs
  pre  drv    [rcx] 0x208
  post drv    [@rcx] 0x208
hook wccl_pressed 1056720
  callers 13dc7c0-13dc81e
  pre  regs
  post regs
hook wccl_cfg 107d010
  callers 13dfba0-13dfd10
  post full   rax+0x20 4
hook wccl_stick 1136cb0
  callers 13dfba0-13dfd10
  post regs
hook wccl_rate 28ce590
  callers 13dfba0-13dfd10
  pre  regs
hook wc_cornerl_on 13df780
  pre  drv    rcx 0x208
  post drv    @rcx 0x208
hook wc_cornerl_check 13df990
  pre  drv    rcx 0x208
  post regs

# Per frame. Move batch A instance 0x13ee5e0 = vf19 0x13eb1f0, vf28 0x13ec700, vf29 0x13ec820, then the
# processor message; base vf19 0x13dbf30 (Idle, Corner, Perch, ToZip, WallRunToWallCrawl); batch B step
# 0x13dca40 (vf23, vf24, message, vf20 0x13dc060).
hook wc_move_a 13ee5e0
  pre  regs
  pre  drv    rcx 0x2a8
  post drv    @rcx 0x2a8
  post objm   [@rcx+0x118]+0x80 8
hook wc_move_m 13eb1f0
  pre  regs
  pre  drv    rcx 0x2a8
  pre  mover  [[rcx+0x128]+0xf8] 0x620
  pre  xform  [[rcx+0x10]] 64
  pre  o118   [[rcx+0x118]] 8
  pre  mode   img+0xb25ad30 4
  pre  clock  img+0xc10e6a0 8
  pre  trkp   [rcx+0x128]+0x250 8
  pre  animf  [rcx+0x120]+0xa0 16
  pre  tm7c0  [rcx+0x110]+0x7c0 4
  pre  alt    img+0x99e8375 1
  pre  o118p  rcx+0x118 8
  pre  objm   [rcx+0x118]+0x80 8
  pre  spdn   [img+0x9e9ba70]+0xc 4
  pre  spdtbl [[img+0x9e9ba70]+0x20]-4 0x84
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
hook wc_up 13dc6a0
  callers 13da000-13f4000
  post out    @rcx 12
hook wc_stickat 144e4f0
  callers 13da000-13f4000
  pre  regs
  pre  up     [rsp+0x30] 12
  post out    @rcx 12
# The +0x118 object (vtable 0x5429498): vf+0xb0 hold, vf+0x80 transform, vf+0x120 matrix; 0x1061090 target.
hook wc_objhold 1059910
  callers 13da000-13f4000
  pre  regs
  post regs
hook wc_objx 1059030
  callers 13da000-13f4000
  post m      @rdx 64
hook wc_objpos 1059a40
  callers 13da000-13f4000
  post m      rax 64
hook wc_objtarget 1061090
  callers 13da000-13f4000
  pre  regs
  pre  p      r8 12
hook wc_setfacing 10bb390
  callers 13da000-13f4000
  pre  regs
  pre  v      rdx 12
hook wc_animlayer 28cc1a0
  callers 13da000-13f4000
  pre  regs
  post regs
hook wc_param 28d8c00
  callers 13da000-13f4000
  pre  regs
  pre  v      rdx 4
  post v      @rdx 4
hook wc_root 28cbdd0
  callers 13da000-13f4000
  pre  regs
  pre  t1     rsp+0x28 4
  pre  ent    rdx 0x470
  post out    @r8 0x20
hook wc_facemode 10bac40
  callers 13da000-13f4000
  post regs
hook wc_tmbit 1138aa0
  callers 13da000-13f4000
  post regs
hook wc_rootmotion 425ee0
  callers 13da000-13f4000
  post buf    @rdx 0x20
hook wc_trkquery f31e30
  callers 13da000-13f4000
  pre  regs
  pre  disp   rdx 12
  pre  dir    r8 12
  pre  stk    rsp 0x50
  pre  v2f8   [rsp+0x48] 12
  post regs
  post dir    @r8 12
  post tgt    [@rsp+0x28] 12
  post off    [@rsp+0x30] 12
# Speed config (driver vf30).
hook wc_cfg 13ed0b0
  callers 13da000-13f4000
  post cfg    rax 0x48
# Host tuning: air entry config (WallRunConfig GroundEngage.WallCrawlAir*, 0x112bed0), Move shared OnEnter's
# HeroTraversalConfig.WallClimbConfig and the actor override 0x1452f60 (0x13e8d60).
hook wc_aircfg 107dd60
  callers 112b700-112bf50
  post cfg    rax+0x1c0 0x18
  # The ground engage 0x112b6c0: vf201 (call 0x112b86e) +0x1a8..+0x1b0, vf202 (0x112bc1d) +0x1b4..+0x1bc.
  post ground rax+0x1a8 0x18
hook wc_travcfg 107e070
  callers 13e8d88-13e8d92
  post cfg    rax+0x90 0x2c
hook wc_cfgovr 1452f60
  callers 13e8d90-13e8da0
  post regs
hook wrx_pos 29ba760
  callers 13da000-13f4000
hook wrx_msgidx 3093b20
  callers 13da000-13f4000
hook wrx_msgset 3505730
  callers 13da000-13f4000
hook wrx_send 3678bf0
  callers 13da000-13f4000
hook wrx_camxf 2985240
  callers 13da000-13f4000
hook wrx_anim_d2480 28d2480
  callers 13da000-13f4000
hook wrx_anim_inst 28b6720
  callers 13da000-13f4000

# Perch (port/wallcrawl/perch.cpp; swing_hang reaches it after 8 s of crawl Idle): shared state 0x238 (vtable
# 0x54693f0), driver 0x220 (vtable 0x5469540), request 0x58 (0x13efea0). Shared OnEnter 0x13ef880, frame
# 0x13f10c0 (batch A 0x13efd50 per state), HeroPreUpdateEvent 0x13f0f30, done 0x13f0030, OnExit 0x13efbc0.
hook wc_perch_on 13ef880
  pre  regs
  pre  st     rcx 0x238
  pre  td     rdx 0x58
  pre  actor  [[rcx+0x10]] 0x80
  post st     @rcx 0x238
hook wc_perch_a 13f10c0
  pre  regs
  pre  st     rcx 0x238
  pre  actor  [[rcx+0x10]] 0x40
  pre  root   [[rcx+0xf0]+0x50]+0x5b0 0x20
  post st     @rcx 0x238
hook wc_perch_pre 13f0f30
  pre  st     rcx 0x238
  post regs
hook wc_perch_done 13f0030
  pre  regs
  pre  st     rcx 0x238
  post regs
hook wc_perch_off 13efbc0
  pre  regs
  pre  st     rcx 0x238
  post st     @rcx 0x238
# Driver: OnEnter 0x13f19f0, CheckTransitions 0x13f2080, batch A 0x13f27d0 (drivers, count, dt; aim 0x13f2de0),
# batch B 0x13f28c0, OnExit 0x13f2670.
hook wc_perchl_on 13f19f0
  pre  regs
  pre  drv    rcx 0x220
  pre  td     rdx 0x58
  post drv    @rcx 0x220
hook wc_perchl_check 13f2080
  pre  regs
  pre  drv    rcx 0x220
  post regs
  post drv    @rcx 0x220
hook wc_perchl_a 13f27d0
  pre  regs
  pre  drv    [rcx] 0x220
  post drv    [@rcx] 0x220
hook wc_perchl_b 13f28c0
  pre  regs
  pre  drv    [rcx] 0x220
  post drv    [@rcx] 0x220
hook wc_perchl_off 13f2670
  pre  regs
  pre  drv    rcx 0x220
  post drv    @rcx 0x220
# HeroTransitionManager perch slots +0x570 0x11257f0 / +0x590 0x1125d20, the perch jumps +0x2d8 0x1112620 /
# +0x2e0 0x1112830 (jump type 0x19; rdx the transition record) and WallCrawlPerchClearanceChecker UpdateFirst
# 0x13f1700.
hook wc_perch_tm570 11257f0
  pre  regs
  post regs
hook wc_perch_tm590 1125d20
  pre  regs
  post regs
hook wc_perch_jump 1112620
  pre  regs
  pre  tm7c0  rcx+0x7c0 4
  post regs
  post out    @rdx 0x80
hook wc_perch_jump2 1112830
  pre  regs
  pre  tm7c0  rcx+0x7c0 4
  post regs
  post out    @rdx 0x80
hook wc_perch_clear 13f1700
  pre  regs
  pre  k      rcx 0x50
  post k      @rcx 0x50
