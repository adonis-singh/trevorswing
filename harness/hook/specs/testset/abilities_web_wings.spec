# Web wings (HeroStateWingsuitGlide): port/abilities/web_wings.cpp, docs/re/abilities/web-wings.md.
# Test: tests/abilities/web_wings_test.cpp (abilities_web_wings). Same hooks as re/specs/abilities/web_wings.spec.

# Web wings (docs/re/abilities/web-wings.md, port/abilities/web_wings.cpp, tests/abilities/web_wings_test.cpp).
# Glide driver HeroStateWingsuitGlideLocal (rcx, 0x838): H = HeroWingsuitConfig [rcx+0x508] (0x160),
# S = WingsuitSetupConfig [rcx+0x510] (0x2a0), both reloaded by 0x143f7d0 at the start of the update.
# Perk component windows: 16 slots of the actor's table [actor+0x80] from the ClassInfo's home slot
# (DiveBoost 0xb6b9ef0, Drag 0xb6b9ff0, Lift 0xb6ba1f0, Steer 0xb6ba2f0).
# Drive: pad harness/pads/testset/peter_zip_wings.pad, save peter_tower, hero peter.

# Per-frame update (dt in xmm1).
hook ww_update 143fbe0
  pre  regs
  pre  this   rcx 0x838
  pre  actor  [rcx+0x10] 0xb0
  pre  clock  img+0xc10e6e0 0x30
  pre  ncomp  [rcx+0x10]+0x88 2
  pre  pdive  [[rcx+0x10]+0x80]+0x1ef0 0x100
  pre  pdrag  [[rcx+0x10]+0x80]+0x1ff0 0x100
  pre  plift  [[rcx+0x10]+0x80]+0x21f0 0x100
  pre  psteer [[rcx+0x10]+0x80]+0x22f0 0x100
  pre  mover  [[rcx+0x128]+0xf8] 0x720
  pre  g50cf8 img+0xbb50cf8 4
  pre  aero   [[rcx+0x128]+0x250]+0x398 4
  post this   @rcx 0x838
  post H      [@rcx+0x508] 0x160
  post S      [@rcx+0x510] 0x2a0

# Config reload and aero drag scale (aero value [[[this+0x128]+0x250]+0x398], dumped as ww_update aero).
hook ww_cfg 143f7d0
  pre  regs
  pre  this   rcx 0x838
  post this   @rcx 0x838

# Pre-steps.
hook ww_coll 146d3b0
  pre  regs
  pre  coll   rcx 0x400
  post coll   @rcx 0x400
hook ww_input 1440cd0
  pre  regs
  pre  this   rcx 0x838
  pre  tm     [rcx+0x110]+0x760 0xa4
  pre  xform  [[rcx+0x10]] 0x40
  post this   @rcx 0x838
hook ww_updpush 1442b80
  pre  regs
  pre  this   rcx 0x838
  post this   @rcx 0x838
hook ww_impact 143a340
  pre  regs
  pre  this   rcx 0x838
  post this   @rcx 0x838
hook ww_view 1442590
  pre  regs
  pre  this   rcx 0x838
  post this   @rcx 0x838

# Sub-steps (4 per frame, h = dt/4 in xmm1).
hook ww_boost 143a690
  pre  regs
  pre  this   rcx 0x838
  post this   @rcx 0x838
hook ww_ddrag 1439110
  pre  regs
  pre  this   rcx 0x838
  post this   @rcx 0x838
hook ww_aero 14395e0
  pre  regs
  pre  this   rcx 0x838
  post this   @rcx 0x838
hook ww_updraft 143b1f0
  pre  regs
  pre  this   rcx 0x838
  post this   @rcx 0x838
hook ww_steer 1441c70
  pre  regs
  pre  this   rcx 0x838
  post this   @rcx 0x838
hook ww_pitch 143a9e0
  pre  regs
  pre  this   rcx 0x838
  post this   @rcx 0x838

# Post-steps.
hook ww_look 14387d0
  pre  regs
  pre  this   rcx 0x838
  post this   @rcx 0x838
hook ww_pose 143ed00
  pre  regs
  pre  this   rcx 0x838
  post this   @rcx 0x838
hook ww_strafe 1442920
  pre  regs
  pre  this   rcx 0x838
  post this   @rcx 0x838
hook ww_anim 143e620
  pre  regs
  pre  this   rcx 0x838
  pre  graph  [[rcx+0x128]+0x50]+0xa0 0x10
  pre  g2600c4 img+0xb2600c4 1
  post this   @rcx 0x838
hook ww_wind 143c3a0
  pre  regs
  pre  this   rcx 0x838
  post this   @rcx 0x838
hook ww_slip 14414f0
  pre  regs
  pre  this   rcx 0x838
  post this   @rcx 0x838
hook ww_swexit 1441160
  pre  regs
  pre  this   rcx 0x838
  post this   @rcx 0x838
hook ww_1440a10 1440a10
  pre  regs
  pre  this   rcx 0x838
  post this   @rcx 0x838
hook ww_intens 1440430
  pre  regs
  pre  this   rcx 0x838
  post this   @rcx 0x838
hook ww_divemom 143f9c0
  pre  regs
  pre  this   rcx 0x838
  post this   @rcx 0x838

# Perk data getters (component -> data) called from the wingsuit code.
hook ww_perkdata 15a13e0
  callers 1436000-1447000
  post regs
  post pd     rax 0x40
hook ww_perkdata2 15a23e0
  callers 1436000-1447000
  post regs
  post pd     rax 0x40

# Updraft volume lookup (0 without a volume nearby).
# High-altitude flag read by the update (gravity -= 20*Sat((y-400)*0.01) when set).
hook ww_highalt 34c9f50
  callers 143fbe0-1440430
  post regs
# Camera forward read by steering 0x1441c70 after 0.33 s without stick.
hook cam_matrix 1059030
  callers 1441c70-1442589
  post m      @rdx 64
hook ww_updvol 1024da0
  pre  regs
  post regs

# Entry: input test 0x1138ee0 (TM in rcx), TransitionWingsuitGlide 0x1120960 (TM in rcx), OnEnter, exits.
hook ww_intest 1138ee0
  pre  regs
  pre  tm     rcx 0xc00
  pre  mover  [[rcx+0x658]+0xf8] 0x700
  pre  abil   [[rcx+0x658]+0x128]+0xbaa4 0x420
  pre  gmode  img+0xbae9018 4
  post regs
  max_calls_per_frame 4
hook ww_transition 1120960
  pre  regs
  pre  tm     rcx 0xc00
  pre  stk    rsp 0x30
  pre  vel    r8 12
  pre  arg    r9 4
  pre  mover  [[rcx+0x658]+0xf8] 0x700
  pre  trk    [[rcx+0x658]+0x250]+0x3f8 4
  post regs
  post tm     @rcx 0xc00
  max_calls_per_frame 4
hook ww_setting 3603cd0
  callers 1138ee0-1139289 1120960-1120c36 113d250-113df52
  pre  regs
  pre  id     rdx 4
  post regs
hook ww_btntap 10569d0
  callers 1138ee0-1139289
  pre  regs
  post regs
hook ww_btnheld 1056910
  callers 1138ee0-1139289 113d250-113df52
  pre  regs
  post regs
hook ww_findcomp 29bd860
  callers 1138ee0-1139289 f0c150-f0c31f
  pre  regs
  post regs
  post comp   rax 0x4a0
hook ww_findcomp2 29bea20
  callers 1138ee0-1139289 f0c150-f0c31f
  pre  regs
  post regs
  post comp   rax 0x4a0
hook ww_timein 3673d70
  callers 1138ee0-1139289
  pre  regs
  post regs
hook ww_nearground f0c150
  callers 1138ee0-1139289
  pre  regs
  pre  pos    [r8]+0x30 12
  post regs
hook ww_ssmreq 3676d30
  callers 1120960-1120c36
  pre  regs
  pre  data   r8 0x48
  post regs
hook ww_enter 14370c0
  pre  regs
  pre  td     rdx 0x100
  pre  this   rcx 0x838
  pre  xform  [[rcx+0x10]] 0x40
  pre  actor  [rcx+0x10] 0xb0
  pre  clock  img+0xc10e6e0 0x30
  pre  aero   [[rcx+0x128]+0x250]+0x398 4
  pre  pdive  [[rcx+0x10]+0x80]+0x1ef0 0x100
  pre  g838c  img+0x99e838c 1
  post this   @rcx 0x838
  post S      [@rcx+0x510] 0x2a0
  post tc     [[@rcx+0x128]+0x108]+0x80 8
  post tcdf   [[@rcx+0x128]+0x108]+0xcdf 1
hook ww_check 14378d0
  pre  regs
  pre  this   rcx 0x838
  pre  actor  [rcx+0x10] 0xb0
  pre  clock  img+0xc10e6e0 0x30
  pre  mover  [[rcx+0x128]+0xf8] 0x720
  pre  tm     [rcx+0x110]+0x7c0 0x48
  post regs
  post this   @rcx 0x838
hook ww_exit 1437f10
  pre  regs
  pre  this   rcx 0x838
  post this   @rcx 0x838

# Input step 0x1440cd0 callees.
hook ww_axis 348aad0
  callers 1440cd0-1441148
  pre  regs
  post regs
hook ww_floor f0baa0
  callers 1440cd0-1441148
  pre  regs
  post regs
  post hit    @rdx 12
hook ww_rolllock 33cf2b0
  callers 1440cd0-1441148
  post regs
hook ww_rollin 12d4a10
  callers 1440cd0-1441148
  post regs
hook ww_invy 162d580
  callers 1440cd0-1441148
  post regs
hook ww_invx 162d5c0
  callers 1440cd0-1441148
  post regs
hook ww_phase 3673d20
  callers 1440cd0-1441148 143e620-143ecf8 14378d0-1437f0d
  post regs

# Placed volumes looked up by view basis (0x102a250), updraft push (0x102c150); slipstream sampling 0x102c870.
hook ww_viewvol 102a250
  callers 1442590-1442920
  post regs
hook ww_pushvol 102c150
  callers 1442b80-1442da6 1138ee0-1139289
  post regs
hook ww_slipsample 102c870
  callers 14414f0-1441a2d
  pre  regs
  pre  pos    rdx 12
  pre  v      r8 12
  post out    @rcx 12
# Move message 0x119f930(driver, &displacement, &facing).
hook ww_move 119f930
  callers 14414f0-1441a2d
  pre  disp   rdx 12
  pre  facing r8 12
# Events (0x2a3eea0) posted by the wings steps.
hook ww_event 2a3eea0
  callers 1442b80-1442da6 143d240-143d29f 1440430-1440a03 1438320-14383a1 14383b0-1438431 143e020-143e36d
  pre  regs

# Animation step 0x143e620: anim request helper 0x143d2a0 and engine callees.
hook ww_animreq 143d2a0
  pre  regs
  pre  this   rcx 0x838
  post regs
  post this   @rcx 0x838
  post res    rax+0x3f4 0x10
hook ww_dodge 1089220
  callers 143e620-143ecf8 1437f10-14380fd
  pre  regs
  post regs
hook ww_dodgestart 1088d40
  callers 143e020-143e36d
  pre  regs
  pre  dir    r9 12
  post regs
hook ww_button 1056720
  callers 143e020-143e36d 1138ee0-1139289 113d250-113df52
  pre  regs
  post regs
hook ww_range 3257000
  callers 143e620-143ecf8 143e550-143e619
  pre  regs
  post regs
hook ww_stclock 3676910
  callers 143e620-143ecf8 143e500-143e54b 14370c0-14378c1
  pre  regs
  post regs
  post clk    @rcx 8
hook ww_1438780 1438780
  callers 143e020-143e36d 14378d0-1437f0d
  pre  regs
  post regs
hook ww_graphq 28cc750
  callers 143e620-143ecf8 143ed00-143f275
  pre  regs
  post regs
hook ww_graph2 28cb900
  callers 143e620-143ecf8
  pre  regs
  post regs
hook ww_graph3 28ce590
  callers 143e620-143ecf8 143e020-143e36d 1437f10-14380fd
  pre  regs
  post regs
hook ww_tm1139290 1139290
  callers 143e020-143e36d 14378d0-1437f0d
  pre  regs
  post regs

# 0x1440a10 rewards: HeroTraversalConfig ActionRewardData.WingsuitData (+0x1fc0..+0x1fdc) and the two calls.
hook ww_travcfg 107e070
  callers 1440a10-1440c02
  post regs
  post wr     rax+0x1fc0 0x20
hook ww_reward1 10f1ed0
  callers 1440a10-1440c02
  pre  regs
hook ww_reward2 10ece70
  callers 1440a10-1440c02
  pre  regs

# Swing exit 0x1441160: HeroSwingConfig +0xed8..+0xf2c and the tracker momentum calls.
hook ww_swingcfg 107dd00
  callers 1441160-14414ef
  post regs
  post sc     rax+0xed8 0x54
hook ww_fallmom f2d8d0
  callers 1441160-14414ef
  pre  regs
hook ww_mom2 f2d830
  callers 1441160-14414ef
  pre  regs

# Wind 0x143c3a0: wind source from the environment manager (0x1148a40); active when non-null with +0x5d set.
hook ww_windsrc 1148a40
  callers 143c3a0-143c957
  post regs
  post w      rax+0x5c 4

# Pose 0x143ed00: anim graph float params (0x28cebc0(graph, hash, value)).
hook ww_graphset 28cebc0
  callers 143ed00-143f275
  pre  regs

# Look-ahead probes. Issue: WingsuitCollider::IssueLookAheadTests 0x146ca60 (collider = driver+0x140), run by
# the glide batch job 0x1438200 outside the state update; read: collider update 0x146d050 (ww_coll).
hook ww_issue 146ca60
  pre  regs
  pre  coll   rcx 0x3c8
  pre  drv    [rcx+0x78]+0x518 0x40
  pre  xform  [[[rcx+0x78]+0x10]] 0x40
  post coll   @rcx 0x3c8
hook ww_sweep 2c00900
  callers 146ca60-146d045
  pre  from   r9 12
  pre  to     [rsp+0x28] 12
  pre  rad    rsp+0x30 4
  post h      rax 4
hook ww_getres 2beea10
  callers 146d050-146d3af
  pre  h      rcx 4
  post regs

# OnEnter 0x14370c0 callees (names shared with state-machine.spec / anim.spec where the hook exists there).
hook GetGameSetting 3603c70
  callers 14370c0-14378c1
  pre  regs
  pre  key    rdx 4
  post regs
hook fn_f2fcd0 f2fcd0
  callers 14370c0-14378c1
  pre  regs
  post regs
hook anim_instance 28b6720
  callers 14370c0-14378c1
  pre  ret    rsp 8
  post inst   rax 0x20
hook anim_restart 28cb150
  callers 14370c0-14378c1
  pre  ret    rsp 8
  pre  regs
  post regs
hook anim_iflag2 28daca0
  callers 14370c0-14378c1
  pre  ret    rsp 8
  pre  regs
  post regs
hook anim_getvar 28d2a10
  callers 14370c0-14378c1
  pre  ret    rsp 8
  pre  regs
  post val    @rdx 8
hook ww_swcarry f30120
  callers 14370c0-14378c1
  post a      @rdx 4
  post b      @r8 4
  post c      @r9 4
hook ww_shake 143dec0
  callers 14370c0-14378c1
  pre  regs
hook ww_fastfx 33341a0
  callers 14370c0-14378c1
  pre  regs

# OnExit 0x1437f10 callees.
hook cmapi_1062330 1062330
  pre  regs
  post regs
  max_calls_per_frame 4
  callers 1437f10-14380fd
hook fd_1056b90 1056b90
  callers 1437f10-14380fd 1120960-1120c36 113d250-113df52
  pre  regs
  post regs
hook ww_swhand f33500
  callers 1437f10-14380fd
  pre  regs

# CheckTransitions 0x14378d0 callees and transition slots; landing 0x143d9d0 callees.
hook ww_assist 11392d0
  callers 14378d0-1437f0d
  post regs
hook ww_stsince 3676890
  callers 14378d0-1437f0d
  post regs
hook fn_f2fcf0 f2fcf0
  callers 14378d0-1437f0d
  pre  regs
  post regs
hook ww_tm7a0 11319b0
  callers 14378d0-1437f0d
  pre  regs
  post regs
hook TM_TransitionSwing 1119d70
  callers 14378d0-1437f0d
  pre  regs
  post regs
hook ww_tmstop 1120c40
  callers 14378d0-1437f0d
  pre  regs
  post regs
hook zip_tm_webzip 111b670
  callers 14378d0-1437f0d
  pre  regs
  post regs
hook fn_110c8a0 110c8a0
  callers 14378d0-1437f0d
  pre  regs
  post regs
hook TM_TransitionSwingCorner 111a870
  callers 14378d0-1437f0d
  pre  regs
  post regs
hook ww_airtrick 1133780
  callers 14378d0-1437f0d
  pre  regs
  pre  data   rdx 0x58
  post regs
hook TM_TransitionJump 1105420
  callers 14378d0-1437f0d
  pre  regs
  pre  stk    rsp 0x50
  post regs
hook fn_11210b0 11210b0
  callers 14378d0-1437f0d
  pre  regs
  pre  stk    rsp 0x40
  post regs
hook fn_1110150 1110150
  callers 14378d0-1437f0d
  pre  regs
  post regs
hook TM_TransitionWallRun 1127070
  callers 14378d0-1437f0d
  pre  regs
  pre  stk    rsp 0x30
  post regs
hook fn_112ede0 112ede0
  callers 14378d0-1437f0d
  pre  regs
  pre  ret    rsp 8
  post regs
hook fn_1130c50 1130c50
  callers 14378d0-1437f0d
  pre  regs
  post regs
hook fn_110dd50 110dd50
  callers 14378d0-1437f0d
  pre  regs
  post regs
hook ww_tm668 112c300
  callers 14378d0-1437f0d
  pre  regs
  post regs
hook fn_1107910 1107910
  callers 14378d0-1437f0d
  pre  regs
  post regs
hook fn_11076e0 11076e0
  callers 14378d0-1437f0d
  pre  regs
  post regs
hook TM_TransitionFall 1103dc0
  callers 14378d0-1437f0d
  pre  regs
  pre  vel    rdx 12
  pre  data   r9 0xa0
  post regs
hook fn_f30f70 f30f70
  callers 143d9d0-143dc7c
  pre  regs
  post regs
hook fn_f37b80 f37b80
  callers 143d9d0-143dc7c
  pre  regs
  post regs
hook fn_f2f010 f2f010
  callers 143d9d0-143dc7c
  pre  regs
  post regs
hook hero_request_transition 119fac0
  callers 143d9d0-143dc7c
  pre  regs
  pre  data  r8 0x100
  post regs

# HTM input update 0x113d250 (port/state/tm_input.cpp, tests/abilities/tm_input_test.cpp): the TM before and
# after, what it reads outside the TM, and its callees (callers 0x113d250-0x113df52). up = [[tm+0x658]+0xf8]
# +0x2f8; macro = HeroMacroState [[tm+0x658]+0xa8] (+0x4c flags, +0x82); cache = HeroPointerCache [tm+0x658]
# (+0xa0 HeroLocal, +0x1c0); inen = 0x34c9f30(.data 0xb26b150) byte; smcls = 0x36743d0([tm+0x50], 0).
# Also under it: ww_btnheld, ww_button, ww_setting, fd_1056b90 (caller range 113d250-113df52), ww_intest.
hook ti_update 113d250
  pre  regs
  pre  tm     rcx 0xbc0
  pre  clock  img+0xc10e6e0 0x30
  pre  up     [[rcx+0x658]+0xf8]+0x2f8 0xc
  pre  macro  [[rcx+0x658]+0xa8] 0x90
  pre  cache  [rcx+0x658] 0x1c8
  pre  local  [[rcx+0x658]+0xa0]+0x130 8
  pre  inen   img+0xb69b7b5 1
  pre  smcls  [rcx+0x50]+0x70 8
  pre  g99c1  img+0x99c1818 0x10
  pre  g99e7a img+0x99e7a00 8
  pre  g99e7b img+0x99e7ab8 4
  post tm     @rcx 0xbc0
hook ti_iq 144da50
  callers 113d250-113df52
  pre  regs
  post regs
hook ti_swd 144e060
  callers 113d250-113df52
  pre  regs
  pre  stk    rsp 0x70
  pre  up     [rsp+0x40] 0xc
  post out    @rcx 0xc
  post mag    @r8 4
  post ang    @r9 4
hook ti_track f31190
  callers 113d250-113df52
  pre  regs
  pre  stk    rsp 0x48
  pre  dir    r8 0xc
  pre  mag    r9 4
  pre  f7e0   [rsp+0x40] 4
  post dir    @r8 0xc
  post mag    @r9 4
  post f7e0   [@rsp+0x40] 4
hook ti_lock 33cf900
  callers 113d250-113df52
  pre  regs
  post flags  @rdx 0x10
hook ti_cam 1059910
  callers 113d250-113df52
  pre  regs
  post regs
hook ti_gate 1139300
  callers 113d250-113df52
  pre  regs
  post regs
hook ti_busy 1048c50
  callers 113d250-113df52
  pre  regs
  post regs
hook ti_mode 10bac40
  callers 113d250-113df52
  pre  regs
  post regs
hook ti_f27cc0 f27cc0
  callers 113d250-113df52
  pre  regs
hook ti_enable 1057040
  callers 113d250-113df52
  pre  regs
