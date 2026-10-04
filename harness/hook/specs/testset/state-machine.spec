# Traversal state machine around swinging (port-state, docs/re/swing-state-machine.md, docs/re/swing-release.md).
# Swing exits HeroStateSwingLocal::CheckTransitions, ComputeRelease, TransitionSwing, TransitionSwingJump, the
# swing/jump/fall state entry and exit functions, and the direct callees whose results the ports take from
# the recording (tests/state/). Hot callees are not hooked: the swing trigger value is the pad RT byte / 255
# (checked on a dev session), the air-dash button is implied by the +0x120 call.
#
# HeroStateSwing processor: HeroPointerCache hash table [actor+0x80], slot (0x14b24b740 >> 4) & 1023 = 0x374.
hook HeroStateSwingLocal_CheckTransitions 1330070
  pre  regs
  pre  drv    rcx 0x730
  pre  actor  [rcx+0x10] 0xb0
  pre  xform  [[rcx+0x10]] 64
  pre  clock  img+0xc10e6e0 0x30
  pre  tm     [rcx+0x110] 0xbc0
  pre  mover  [[rcx+0x128]+0xf8] 0x6e0
  pre  rng    img+0xc149df8 16
  pre  lead   img+0xb24710c 4
  pre  pslot  [[rcx+0x10]+0x80]+0x3740 0x40
  pre  proc   [[[rcx+0x10]+0x80]+0x3748] 0x2f0
  pre  ab     [rcx+0x3b8] 0x28
  post regs
  post drv    @rcx 0x730
  post rng    img+0xc149df8 16
hook Swing_ComputeRelease 1338830
  pre  regs
  pre  drv    rcx 0x730
  pre  actor  [rcx+0x10] 0xb0
  pre  xform  [[rcx+0x10]] 64
  pre  clock  img+0xc10e6e0 0x30
  pre  mover  [[rcx+0x128]+0xf8] 0x460
  pre  trk    [[rcx+0x128]+0x250]+0x578 0x180
  pre  trkg   [[rcx+0x128]+0x250]+0x158 4
  pre  swflag img+0xb220200 1
  pre  redir  img+0x99e81e8 1
  pre  tun0   [[[[rcx+0x128]+0x80]+0x48]+0x5f8] 0xc00
  pre  tun1   [[[[rcx+0x128]+0x80]+0x48]+0x618] 0xc00
  pre  zs0    [[[[[rcx+0x128]+0x80]+0x48]+0x5f8]+0xbc0] 0x200
  pre  zf0    [[[[[rcx+0x128]+0x80]+0x48]+0x5f8]+0xbd0] 0x200
  pre  zs1    [[[[[rcx+0x128]+0x80]+0x48]+0x618]+0xbc0] 0x200
  pre  zf1    [[[[[rcx+0x128]+0x80]+0x48]+0x618]+0xbd0] 0x200
  post regs
  post drv    @rcx 0x730
  post vel    [@rsp+0x28] 12
  post grav   [@rsp+0x30] 4
  post jgrav  [@rsp+0x38] 4
hook TM_TransitionSwing 1119d70
  pre  regs
  pre  tm     rcx 0xbc0
  pre  p      rdx 0x38
  pre  clock  img+0xc10e6e0 0x30
  pre  mover  [[rcx+0x658]+0xf8] 0x460
  pre  f68    [[rcx+0x658]+0x128]+0x68 4
  pre  hunt   [[rcx+0x658]+0x280]+0xfbc8 8
  pre  g3c43  img+0xb223c43 1
  pre  kslot  [[rcx+0x10]+0x80]+0x3810 0x40
  pre  xform  [[rcx+0x10]] 64
  post regs
  post tm     @rcx 0xbc0
# Game setting 0x59 (swing assist) as TransitionSwing reads it: 0x3603cd0(settings 0xb6c9270, &key) at 0x1119e81.
hook TS_setting 3603cd0
  callers 1119d70-111a4ab
  pre  id     rdx 4
  post regs
hook TM_TransitionSwingJump 111a4b0
  pre  regs
  pre  tm     rcx 0xbc0
  pre  vel    rdx 12
  pre  data   r8 0x60
  pre  stk    rsp 0x30
  pre  mover  [[rcx+0x658]+0xf8] 0x6e0
  post regs
  post tm     @rcx 0xbc0
hook SSM_RequestState 3676d30
  pre  regs
  pre  data   r8 0x100
  post regs
hook HeroStateSwingLocal_Update 133bf70
  pre  regs
  pre  drv    rcx 0x730
  pre  actor  [rcx+0x10] 0xb0
  pre  clock  img+0xc10e6e0 0x30
  post drv    @rcx 0x730
# Update callees: arc angle output (6th argument), release windows (HeroSwingConfig +0xba8 list, 0x18-byte
# elements), collider update, attach transform, platform yaw, update message. `wp` on the collider hooks is
# collider +0x250..+0x257 (wall plant rays pending, driver +0x390), past the 0x250-byte `col` dumps.
hook Swing_ArcAngles 132a410
  pre  regs
  pre  a      rcx 12
  pre  b      rdx 12
  pre  c      r8 12
  post arc    [@rsp+0x30] 4
hook fn_1f945f0 1f945f0
  pre  regs
  post e      rax 0x18
hook fn_14686c0 14686c0
  pre  regs
  post col    @rcx 0x250
  post wp     @rcx+0x250 8
hook fn_1339720 1339720
  pre  regs
  post drv    @rcx 0x730
hook fn_3534300 3534300
  pre  regs
  post q      @rdx 16
hook fn_3678e20 3678e20
  pre  regs
  pre  drv    rcx 0x730
  post drv    @rcx 0x730
hook HeroStateSwingLocal_OnEnter 132f260
  pre  regs
  pre  drv    rcx 0x730
  # Native variable/tag bindings before entry writes; VarWrite 28d4340 and actor tag set graph+158.
  pre  seed_vhdr [[rcx+0x128]+0x50]+0x70 0x30
  pre  seed_vtab [[[rcx+0x128]+0x50]+0x90] 0x1000
  pre  seed_tags [[rcx+0x128]+0x50]+0x158 0x10c
  # Active animset stack: Graph+f8 header, +110 array of 0x30 refs; aset+58 classes, +60 count.
  pre  seed_stack [[rcx+0x128]+0x50]+0xf8 0x20
  pre  seed_refs [[[rcx+0x128]+0x50]+0x110] 0x240
  pre  seed_aset0 [[[[rcx+0x128]+0x50]+0x110]+0x8] 0x80
  pre  seed_classes0 [[[[[rcx+0x128]+0x50]+0x110]+0x8]+0x58] 0x100
  pre  seed_lookup0 [[[[[rcx+0x128]+0x50]+0x110]+0x8]+0x38] 0x90
  pre  seed_aset1 [[[[rcx+0x128]+0x50]+0x110]+0x38] 0x80
  pre  seed_classes1 [[[[[rcx+0x128]+0x50]+0x110]+0x38]+0x58] 0x100
  pre  seed_aset2 [[[[rcx+0x128]+0x50]+0x110]+0x68] 0x80
  pre  seed_classes2 [[[[[rcx+0x128]+0x50]+0x110]+0x68]+0x58] 0x100
  pre  seed_aset3 [[[[rcx+0x128]+0x50]+0x110]+0x98] 0x80
  pre  seed_classes3 [[[[[rcx+0x128]+0x50]+0x110]+0x98]+0x58] 0x100
  pre  seed_aset4 [[[[rcx+0x128]+0x50]+0x110]+0xc8] 0x80
  pre  seed_classes4 [[[[[rcx+0x128]+0x50]+0x110]+0xc8]+0x58] 0x100
  pre  seed_aset5 [[[[rcx+0x128]+0x50]+0x110]+0xf8] 0x80
  pre  seed_classes5 [[[[[rcx+0x128]+0x50]+0x110]+0xf8]+0x58] 0x100
  pre  seed_aset6 [[[[rcx+0x128]+0x50]+0x110]+0x128] 0x80
  pre  seed_classes6 [[[[[rcx+0x128]+0x50]+0x110]+0x128]+0x58] 0x100
  pre  seed_aset7 [[[[rcx+0x128]+0x50]+0x110]+0x158] 0x80
  pre  seed_classes7 [[[[[rcx+0x128]+0x50]+0x110]+0x158]+0x58] 0x100
  pre  seed_aset8 [[[[rcx+0x128]+0x50]+0x110]+0x188] 0x80
  pre  seed_classes8 [[[[[rcx+0x128]+0x50]+0x110]+0x188]+0x58] 0x100
  pre  seed_aset9 [[[[rcx+0x128]+0x50]+0x110]+0x1b8] 0x80
  pre  seed_classes9 [[[[[rcx+0x128]+0x50]+0x110]+0x1b8]+0x58] 0x100
  pre  seed_aset10 [[[[rcx+0x128]+0x50]+0x110]+0x1e8] 0x80
  pre  seed_classes10 [[[[[rcx+0x128]+0x50]+0x110]+0x1e8]+0x58] 0x100
  pre  seed_aset11 [[[[rcx+0x128]+0x50]+0x110]+0x218] 0x80
  pre  seed_classes11 [[[[[rcx+0x128]+0x50]+0x110]+0x218]+0x58] 0x100
  pre  actor  [rcx+0x10] 0xb0
  pre  xform  [[rcx+0x10]] 64
  pre  clock  img+0xc10e6e0 0x30
  pre  data   rdx 0x100
  pre  spd    [[rcx+0x128]+0x250]+0x480 0x28
  pre  drag   [[rcx+0x128]+0x250]+0x708 0x2c
  pre  tm7d0  [rcx+0x110]+0x7d0 4
  pre  cslot  [[rcx+0x10]+0x80]+0x21c0 0x40
  pre  comp   [[[rcx+0x10]+0x80]+0x21c8]+0x1c 4
  pre  vfa8   [[[rcx+0x128]+0xa8]]+0x50 8
  post drv    @rcx 0x730
hook HeroStateSwingLocal_OnExit 1330b80
  pre  regs
  pre  drv    rcx 0x730
  post drv    @rcx 0x730
hook HeroStateSwing_OnEnter 1328600
  pre  regs
  pre  proc   rcx 0x2f0
  pre  data   rdx 0x100
  post proc   @rcx 0x2f0
hook HeroStateSwing_OnExit 1328fd0
  pre  regs
  pre  proc   rcx 0x2f0
  post proc   @rcx 0x2f0
# Jump / Fall / SwingJump drivers (HeroStateJumpLocal family, 0x3a0..0x3c0 bytes).
hook HeroStateJumpLocal_CheckTransitions 12e8950
  pre  regs
  pre  drv    rcx 0x3c0
  pre  actor  [rcx+0x10] 0xb0
  pre  xform  [[rcx+0x10]] 64
  pre  clock  img+0xc10e6e0 0x30
  pre  tm     [rcx+0x110] 0xbc0
  pre  mover  [[rcx+0x128]+0xf8] 0x6e0
  pre  trk76f [[rcx+0x128]+0x250]+0x76f 1
  pre  h50    [[rcx+0x128]+0x50] 0xb0
  pre  g1824  img+0x99c1824 4
  pre  g7a94  img+0x99e7a94 4
  pre  g8150  img+0x99e8150 4
  pre  gthr   img+0x9f0c740 4
  pre  gswing img+0xb247110 0x30
  post regs
  post drv    @rcx 0x3c0
  post tmb68  [@rcx+0x110]+0xb68 4
hook HeroStateFallLocal_CheckTransitions 12d3260
  pre  regs
  pre  drv    rcx 0x3c0
  post regs
hook HeroStateJumpLocal_OnEnter 12e82d0
  pre  regs
  pre  drv    rcx 0x3c0
  pre  data   rdx 0x100
  post drv    @rcx 0x3c0
hook HeroStateFallLocal_OnEnter 12d2db0
  pre  regs
  pre  drv    rcx 0x3c0
  pre  data   rdx 0x100
  post drv    @rcx 0x3c0
hook HeroStateJumpLocal_OnExit 12e8050
  pre  regs
  pre  drv    rcx 0x3c0
  post drv    @rcx 0x3c0
  pre  cache  [rcx+0x128] 0x260
  pre  clock  img+0xc10e6e0 8
  pre  trk    [[rcx+0x128]+0x250] 0x780
  post trk    [[@rcx+0x128]+0x250] 0x780
  pre  cd0    [[rcx+0x128]+0xd0]+0x744 4
  post cd0    [[@rcx+0x128]+0xd0]+0x744 4
  pre  d8     [[rcx+0x128]+0xd8]+0x870 4
  post d8     [[@rcx+0x128]+0xd8]+0x870 4
  pre  g48    [[rcx+0x128]+0x50]+0x48 4
  post g48    [[@rcx+0x128]+0x50]+0x48 4
  pre  cam    [[rcx+0x128]+0x108]+0x1302 1
  post cam    [[@rcx+0x128]+0x108]+0x1302 1
  pre  tm     [rcx+0x110]+0xae0 8
  post tm     [@rcx+0x110]+0xae0 8
hook HeroStateFallLocal_OnExit 12d2f60
  pre  regs
  pre  drv    rcx 0x3c0
  post drv    @rcx 0x3c0
  pre  cache  [rcx+0x128] 0x260
  pre  clock  img+0xc10e6e0 8
  pre  trk    [[rcx+0x128]+0x250] 0x780
  post trk    [[@rcx+0x128]+0x250] 0x780
  pre  cd0    [[rcx+0x128]+0xd0]+0x744 4
  post cd0    [[@rcx+0x128]+0xd0]+0x744 4
  pre  d8     [[rcx+0x128]+0xd8]+0x870 4
  post d8     [[@rcx+0x128]+0xd8]+0x870 4
  pre  g48    [[rcx+0x128]+0x50]+0x48 4
  post g48    [[@rcx+0x128]+0x50]+0x48 4
  pre  cam    [[rcx+0x128]+0x108]+0x1302 1
  post cam    [[@rcx+0x128]+0x108]+0x1302 1
  pre  tm     [rcx+0x110]+0xae0 8
  post tm     [@rcx+0x110]+0xae0 8
  pre  dodge  [[rcx+0x128]+0x168]+0x1d30 4
  pre  ms     [[rcx+0x128]+0xf8]+0x2bc 0x1a4
  pre  xform  [[rcx+0x10]] 0x40
  pre  actor  [rcx+0x10] 0x10
  pre  swflag img+0xb220200 1
  pre  swc0   [[[[[[rcx+0x128]+0x250]+0x48]+0x80]+0x48]+0x5f8]+0x1028 0x34
  pre  swc1   [[[[[[rcx+0x128]+0x250]+0x48]+0x80]+0x48]+0x618]+0x1028 0x34
# Direct callees of the functions above.
hook fn_1138d30 1138d30
  pre  regs
  post regs
hook fn_1468470 1468470
  pre  regs
  post regs
  post col    @rcx 0x250
  post wp     @rcx+0x250 8
hook fn_1466b70 1466b70
  pre  regs
  post regs
  post hit    @rdx 0x40
  post col    @rcx 0x250
  post wp     @rcx+0x250 8
hook fn_1339930 1339930
  pre  regs
  post regs
  post drv    @rcx 0x730
# AutoRelease's volume height query (also zip.spec): rcx = driver +0x3c8.
hook zip_volh 1007ff0
  pre  regs
  post regs
hook fn_f30f70 f30f70
  pre  regs
  post regs
hook fn_f2f010 f2f010
  pre  regs
  post regs
hook fn_f37b80 f37b80
  pre  regs
  post regs
hook hero_request_transition 119fac0
  pre  regs
  pre  data  r8 0x100
  post regs
hook Swing_ChooseReleaseAnim 1338120
  pre  regs
  post regs
hook fn_f2fcf0 f2fcf0
  pre  regs
  post regs
hook fn_1596290 1596290
  pre  regs
  post regs
  post perk   rax+8 4
  post perkm  rax+0xc 4
hook fn_f47550 f47550
  pre  regs
  post regs
  post point  @rdx 16
  post normal @r8 16
  post extra  @r9 0xa0
  post handle [@rsp+0x28] 4
hook fn_29de5d0 29de5d0
  pre  regs
  post regs
hook GetGameSetting 3603c70
  pre  regs
  pre  key    rdx 4
  post regs
hook fn_f2fcd0 f2fcd0
  pre  regs
  post regs
hook fn_f2fcb0 f2fcb0
  pre  regs
  post regs
hook fn_f2fcc0 f2fcc0
  pre  regs
  post regs
hook fn_f310d0 f310d0
  pre  regs
  post regs
hook SPH_CommitHistory f4a070
  pre  regs
  post regs
# HeroTransitionManager slots called by the swing driver.
hook TM_TransitionWallRun 1127070
  pre  regs
  post regs
hook fn_1121400 1121400
  pre  regs
  post regs
hook fn_111d9d0 111d9d0
  pre  regs
  post regs
hook fn_112c7e0 112c7e0
  pre  regs
  post regs
hook fn_11074a0 11074a0
  pre  regs
  post regs
hook fn_1130c50 1130c50
  pre  regs
  post regs
hook fn_1120100 1120100
  pre  regs
  post regs
hook fn_111f540 111f540
  pre  regs
  post regs
hook fn_111f910 111f910
  pre  regs
  post regs
hook fn_111b2c0 111b2c0
  pre  regs
  post regs
hook zip_tm_webzip 111b670
  pre  regs
  post regs
hook fn_112ede0 112ede0
  pre  regs
  post regs
hook fn_110c510 110c510
  pre  regs
  post regs
hook fn_110dd50 110dd50
  pre  regs
  post regs
hook fn_110c8a0 110c8a0
  pre  regs
  post regs
hook fn_1120960 1120960
  pre  regs
  post regs
hook TM_TransitionSwingCorner 111a870
  pre  regs
  post regs
hook fn_110aa60 110aa60
  pre  regs
  post regs
hook fn_110af30 110af30
  pre  regs
  post regs
hook tm_pointlaunch 111cb10
  pre  regs
  post regs
hook fn_111fcb0 111fcb0
  pre  regs
  post regs
hook fn_11210b0 11210b0
  pre  regs
  post regs
hook TM_TransitionJump 1105420
  pre  regs
  post regs
# OnEnter callees (0x132f260). Driver effects of the port-swing input/config and initial velocity functions
# and of the collider init, the stick reader 0x348a6b0 (angle to its 5th argument = driver +0x684, magnitude
# to r9), TangentVel's output, and the tracker/camera notifications (order only). The StateValue setter is
# the camera.spec hook. OnEnter's own pre dumps cover the tracker params behind driver +0x3a0/+0x3a8, the
# TM +0x7d0 flags, the component (ClassInfo 0xb2621c0) home slot and the target of the [cache+0xa8] vf+0x50 call.
hook Swing_UpdateInputAndConfig 1333910
  pre  regs
  pre  drv    rcx 0x730
  post drv    @rcx 0x730
hook fn_13371b0 13371b0
  pre  regs
  pre  drv    rcx 0x730
  post drv    @rcx 0x730
hook Swing_TangentVel 13374e0
  pre  regs
  pre  v      r8 12
  pre  p      r9 12
  pre  stk    rsp+0x28 0x18
  post out    @rdx 12
hook fn_1466c90 1466c90
  pre  regs
  post drv    @rdx 0x730
hook fn_348a6b0 348a6b0
  pre  regs
  post regs
  post mag    @r9 4
  post ang    [@rsp+0x28] 4
hook fn_f2ed10 f2ed10
  pre  regs
  post regs
hook fn_f32690 f32690
  pre  regs
  post regs
hook fn_105ea30 105ea30
  pre  regs
  post regs
hook statevalue_set 3676910
  post sv @rcx 8
# Air CheckTransitions callees (HeroStateJumpLocal CheckTransitions 0x12e8950, tests/state/air_exit_test.cpp).
# fn_113df90 is the first callee after the entity lookup (0x28d2480/0x28b6720, hot) and the processor
# getter 0x119f3f0 (hot): the entity is in r14, the processor in rsi. Driver vfuncs dump the driver before
# and after (several write it). Stub vfuncs (+0xc8, +0xf8, +0x130, +0x200..+0x220) are not hooked.
hook stick_world_dir 144e060
  pre  regs
  pre  stk    rsp 0x40
  post dir    @rcx 12
  post mag    @r8 4
hook fn_f31670 f31670
  pre  regs
  pre  dir    rdx 12
  pre  mag    r8 4
  pre  stk    rsp 0x40
  post regs
hook fn_113df90 113df90
  pre  regs
  pre  ent    r14 0x404
  pre  proc   rsi 0x3b0
hook fn_113af90 113af90
  pre  regs
  post regs
hook fn_f3c5c0 f3c5c0
  pre  regs
  post regs
hook JumpDismountLocal_vf64 12e03e0
  pre  regs
  post regs
hook JumpLocal_vf26 12e9dc0
  pre  regs
  pre  drv    rcx 0x3c0
  post regs
  post drv    @rcx 0x3c0
# Same vf26 call after processor lookup 119f3f0; native landing reads these exact inputs.
hook JumpLocal_vf26_inputs 12e9e0a
  pre regs
  pre processor_flags rax+0x474 1
  pre ent rbx 0x404
  pre drv rdi 0x3c0
  pre mover604 [[rdi+0x128]+0xf8]+0x604 4
  pre mover6dc [[rdi+0x128]+0xf8]+0x6dc 4
hook JumpLocal_vf27 12e9f30
  pre  regs
  pre  drv    rcx 0x3c0
  post regs
  post drv    @rcx 0x3c0
# After native119f3f0 lookup: RAX is the actual processor, RBX driver,
# RDI hero graph and RBP mover; captures TTL/flags before vf27 queries.
hook JumpLocal_vf27_inputs 12e9fa4
  within JumpLocal_vf27
  pre regs
  pre proc rax 0x4e8
  pre drv rbx 0x3c0
  pre graph rdi 0x470
  pre mover rbp 0x780
  pre clock img+0xc10e6e0 0x30
hook JumpLocal_vf28 12ea100
  pre  regs
  pre  drv    rcx 0x3c0
  post regs
  post drv    @rcx 0x3c0
hook FallLocal_vf28 12d3d70
  pre  regs
  pre  drv    rcx 0x3c0
  post regs
  post drv    @rcx 0x3c0
hook JumpLocal_vf29 12ea620
  pre  regs
  pre  drv    rcx 0x3c0
  post regs
  post drv    @rcx 0x3c0
hook JumpLocal_vf32 12ea7a0
  pre  regs
  pre  drv    rcx 0x3c0
  post regs
  post drv    @rcx 0x3c0
hook FallLocal_vf32 12d3cc0
  pre  regs
  pre  drv    rcx 0x3c0
  post regs
  post drv    @rcx 0x3c0
hook JumpLocal_vf33 12ea880
  pre  regs
  pre  drv    rcx 0x3c0
  post regs
  post drv    @rcx 0x3c0
hook JumpLocal_vf34 12ea910
  pre  regs
  pre  drv    rcx 0x3c0
  post regs
  post drv    @rcx 0x3c0
hook FallLocal_vf34 12d3d50
  pre  regs
  pre  drv    rcx 0x3c0
  post regs
  post drv    @rcx 0x3c0
hook JumpLocal_vf35 12ea990
  pre  regs
  pre  drv    rcx 0x3c0
  post regs
  post drv    @rcx 0x3c0
hook JumpLocal_vf36 12eab40
  pre  regs
  pre  drv    rcx 0x3c0
  post regs
  post drv    @rcx 0x3c0
hook JumpLocal_vf37 12eabc0
  pre  regs
  pre  drv    rcx 0x3c0
  post regs
  post drv    @rcx 0x3c0
hook FallLocal_vf37 12d45c0
  pre  regs
  pre  drv    rcx 0x3c0
  post regs
  post drv    @rcx 0x3c0
hook cj_tm_idle 1103080
  pre  regs
  pre  stk    rsp 0x70
  post regs
  max_calls_per_frame 4
hook cj_tm_groundjump 110f620
  pre  regs
  pre  tm     rcx+0x780 0x3a0
  pre  dir    r9 12
  pre  stk    rsp 0x38
  post regs
  max_calls_per_frame 4
hook fn_1112f90 1112f90
  pre  regs
  pre  dir    r8 12
  pre  stk    rsp 0x38
  post regs
hook fn_1110150 1110150
  pre  regs
  post regs
hook TM_TransitionJump 1105420
  pre  jd     [rsp+0x30] 0x58
  pre  stk    rsp 0x50
hook fn_112e110 112e110
  pre  regs
  post regs
hook fn_11064e0 11064e0
  pre  regs
  post regs
hook fn_1108b50 1108b50
  pre  regs
  post regs
hook fn_1107910 1107910
  pre  regs
  post regs
hook fn_112d0b0 112d0b0
  pre  regs
  post regs
hook fn_1108130 1108130
  pre  regs
  post regs
hook fn_11210b0 11210b0
  pre  stk    rsp 0x40
hook fn_11076e0 11076e0
  pre  regs
  post regs
hook fn_1120960 1120960
  pre  stk    rsp 0x30
hook fn_110c510 110c510
  pre  v      rdx 12
hook TM_TransitionWallRun 1127070
  pre  stk    rsp 0x30
hook fn_112bed0 112bed0
  pre  regs
  pre  v      rdx 12
  post regs
hook fn_1120f70 1120f70
  pre  regs
  post regs
hook fn_1103c90 1103c90
  pre  regs
  post regs
# Fall entry (tests/state/transition_fall_test.cpp, fall_enter_test.cpp). TransitionFall 0x1103dc0 (TM vf22;
# regs/vel/data shared with abilities_dive.spec) with its jump config getter 0xf3c610, and the callees of
# HeroStateJumpLocal OnEnter 0x12e82d0 / HeroStateFallLocal OnEnter 0x12d2db0. Leaf callees 0xfaa0a0,
# 0xfaac60, 0xf7dea0, 0x115cb90, 0xf81160 are ported inline and checked through the objects they write
# (camera manager, [cache+0xd0]/[cache+0xd8], the two actor components, globals 0xb247100).
# Component home slots in [actor+0x80]: ClassInfo 0xb215ce0 -> +0x1ce0, 0xb1f6f00 -> +0x2f00.
hook TM_TransitionFall 1103dc0
  pre  regs
  pre  vel    rdx 12
  pre  data   r9 0xa0
  pre  ret    rsp 8
  pre  tm     rcx 0xbc0
  pre  mover  [[rcx+0x658]+0xf8] 0x6e0
  pre  gfd    img+0xb244f1c 4
  pre  gjd    img+0xb245f0c 4
  post regs
  post tm     @rcx 0xbc0
hook fn_f3c610 f3c610
  callers 1103dc0-110438a
  pre  regs
  post regs
  post cfg    rax 0x20
hook HeroStateJumpLocal_OnEnter 12e82d0
  pre  actor  [rcx+0x10] 0xb0
  pre  xform  [[rcx+0x10]] 64
  pre  clock  img+0xc10e6e0 0x30
  pre  mover  [[rcx+0x128]+0xf8] 0x6e0
  pre  cam    [[rcx+0x128]+0x108]+0x80 8
  pre  cam1258 [[rcx+0x128]+0x108]+0x1258 0x10
  pre  wm744  [[rcx+0x128]+0xd0]+0x744 4
  pre  d8878  [[rcx+0x128]+0xd8]+0x878 0x10
  pre  g7100  img+0xb247100 0x10
  pre  g7134  img+0xb247134 4
  post cam    [[@rcx+0x128]+0x108]+0x80 8
  post cam1258 [[@rcx+0x128]+0x108]+0x1258 0x10
  post wm744  [[@rcx+0x128]+0xd0]+0x744 4
  post d8878  [[@rcx+0x128]+0xd8]+0x878 0x10
  post g7100  img+0xb247100 0x10
hook HeroStateFallLocal_OnEnter 12d2db0
  pre  actor  [rcx+0x10] 0xb0
  pre  mover  [[rcx+0x128]+0xf8] 0x6e0
  pre  cslot  [[rcx+0x10]+0x80]+0x1ce0 0x40
  pre  comp   [[[rcx+0x10]+0x80]+0x1ce8] 0xe8
  pre  comp1  [[[rcx+0x10]+0x80]+0x1cf8] 0xe8
  pre  dslot  [[rcx+0x10]+0x80]+0x2f00 0x40
  pre  dcomp  [[[rcx+0x10]+0x80]+0x2f08] 0x80
  post comp   [[[@rcx+0x10]+0x80]+0x1ce8] 0xe8
  post comp1  [[[@rcx+0x10]+0x80]+0x1cf8] 0xe8
  post dcomp  [[[@rcx+0x10]+0x80]+0x2f08] 0x80
hook fn_fa9d80 fa9d80
  callers 12e82d0-12e8944
  pre  regs
  post regs
  post obj    @rcx 0x90
hook HeroWeaponManager_vf25 115a910
  callers 12e82d0-12e8944
  pre  regs
  post regs
hook fn_f2fd50 f2fd50
  callers 12e82d0-12e8944
  pre  regs
  post regs
hook HeroCameraManager_vf36 1059a40
  callers 12e82d0-12e8944
  pre  regs
  post regs
  post out    @rdx 0x40
hook fn_1061090 1061090
  callers 12e82d0-12e8944
  pre  regs
  pre  v      r8 12
  post regs
  post c1258  @rcx+0x1258 0x10
  post cam    @rcx+0x80 8
hook fn_f3d150 f3d150
  callers 12e82d0-12e8944
  pre  regs
  post regs
hook fn_103b120 103b120
  callers 12e82d0-12e8944
  pre  regs
  post regs
hook fn_f26a90 f26a90
  callers 12e82d0-12e8944
  pre  regs
  post regs
hook fn_f33690 f33690
  callers 12e82d0-12e8944
  pre  regs
  post regs
hook fn_f33570 f33570
  callers 12e82d0-12e8944
  pre  regs
  post regs
hook fn_1136110 1136110
  callers 12d2db0-12d2f54
  pre  regs
  post regs
  post tm     @rcx 0xbc0
# Swing entry/exit (port-state-sexit): InitVelocity 0x13371b0 inputs, HeroStateSwingLocal::OnExit 0x1330b80,
# HeroStateSwing processor OnEnter 0x1328600 / OnExit 0x1328fd0 (tests/state/init_vel_test.cpp,
# onexit_test.cpp, swing_proc_test.cpp). InitVelocity reads the mover velocity and the SwingPointHunter
# velocity override (+0xfa78/+0xfa84) and camera-turn blend (+0xfb84). The OnExit dumps cover every
# object it writes: tracker, [cache+0x258]+0x254, [cache+0x248]+0xf98/+0xf9d, [cache+0xd0]+0x744, camera
# manager +0x14c..+0x158, TM +0xa28/+0xa90. `next` is the next state's ClassInfo (null when none).
hook fn_13371b0 13371b0
  pre  mover  [[rcx+0x128]+0xf8] 0x460
  pre  hunt   [[rcx+0x128]+0x280]+0xfa78 0x114
hook HeroStateSwingLocal_OnExit 1330b80
  pre  actor  [rcx+0x10] 0xb0
  pre  clock  img+0xc10e6e0 0x30
  pre  cache  [rcx+0x128] 0x300
  pre  next   rdx 0xf0
  pre  trk    [[rcx+0x128]+0x250] 0x780
  post trk    [[@rcx+0x128]+0x250] 0x780
  pre  o258   [[rcx+0x128]+0x258]+0x254 4
  post o258   [[@rcx+0x128]+0x258]+0x254 4
  pre  o248   [[rcx+0x128]+0x248]+0xf98 8
  post o248   [[@rcx+0x128]+0x248]+0xf98 8
  pre  cd0    [[rcx+0x128]+0xd0]+0x744 4
  post cd0    [[@rcx+0x128]+0xd0]+0x744 4
  pre  cam    [[rcx+0x128]+0x108]+0x14c 16
  post cam    [[@rcx+0x128]+0x108]+0x14c 16
  pre  tmw    [rcx+0x110]+0xa28 0x70
  post tmw    [@rcx+0x110]+0xa28 0x70
  pre  e38    [[rcx+0x110]+0x50]+0xe38 1
  pre  htcp   [[[rcx+0x128]+0x80]+0x48]+0x40 8
  pre  htc0   [[[[rcx+0x128]+0x80]+0x48]+0x40]+0x1f90 8
  pre  htc1   [[[rcx+0x128]+0x80]+0x48]+0x4a80 8
  pre  swflag img+0xb220200 1
  pre  swc0   [[[[[[rcx+0x128]+0x250]+0x48]+0x80]+0x48]+0x5f8]+0x1028 0x34
  pre  swc1   [[[[[[rcx+0x128]+0x250]+0x48]+0x80]+0x48]+0x618]+0x1028 0x34
# Swing_ReleaseMomentum 0x1338550: HeroSwingConfig +0xda8 and its manual / auto stage arrays (0x40 bytes each).
  pre  smc0   [[[[rcx+0x128]+0x80]+0x48]+0x5f8]+0xda8 0x38
  pre  smc1   [[[[rcx+0x128]+0x80]+0x48]+0x618]+0xda8 0x38
  pre  sms0   [[[[[rcx+0x128]+0x80]+0x48]+0x5f8]+0xdc0] 0x200
  pre  sma0   [[[[[rcx+0x128]+0x80]+0x48]+0x5f8]+0xdd0] 0x200
hook fn_1338550 1338550
  callers 1330b80-13310a5
  pre  regs
  post regs
  post o1     @r8 4
  post o2     @r9 4
  post o3     [@rsp+0x28] 4
  post o4     [@rsp+0x30] 4
hook fn_f33650 f33650
  callers 1330b80-13310a5
  pre  regs
  pre  stk    rsp+0x28 4
  pre  trk    rcx 0x780
  post trk    @rcx 0x780
hook fn_10f1ed0 10f1ed0
  callers 1330b80-13310a5
  pre  regs
hook fn_10ece70 10ece70
  callers 1330b80-13310a5
  pre  regs
hook fn_f74360 f74360
  callers 1330b80-13310a5
  pre  regs
hook swing_camturn 1060cd0
  pre  regs
hook fn_2a3eea0 2a3eea0
  callers 1330b80-13310a5 1328600-1328ec0 1338120-1338546
  pre  regs
  pre  stk    rsp+0x20 0x48
# Swing_ChooseReleaseAnim 0x1338120: default release event and the anim override entity lookup.
hook fn_13311d0 13311d0
  callers 1338120-1338546
  pre  regs
hook anim_instance 28b6720
  callers 1338120-1338546
  pre  ret    rsp 8
  post inst   rax 0x20
# Processor OnEnter. Mover +0x5c8..+0x5d4 (0x3514e50), +0x154, +0x77c; the swing counters at 0xb24b63c..0xb24b664;
# the anim variable table [[0x9e9ba70]+0x20]+0x88 indexed by TransitionData +0x7f.
hook HeroStateSwing_OnEnter 1328600
  pre  actor  [rcx+0x10] 0xb0
  pre  xform  [[rcx+0x10]] 64
  pre  cache  [rcx+0xf0] 0x300
  pre  mover  [[rcx+0xf0]+0xf8] 0x780
  post mover  [[@rcx+0xf0]+0xf8] 0x780
  pre  trk730 [[rcx+0xf0]+0x250]+0x730 4
  pre  g632   img+0xb24b632 2
  pre  gcnt   img+0xb24b63c 0x2c
  post gcnt   img+0xb24b63c 0x2c
  pre  vtbl   [[img+0x9e9ba70]+0x20]+0x88 0x100
hook fn_34d2e50 34d2e50
  callers 1328600-1328ec0
  pre  regs
  post h      @rdx 4
hook fn_132c020 132c020
  callers 1328600-1328ec0
  pre  regs
  pre  proc   rcx 0x2f0
  post m      @rcx+0x160 0x40
hook Swing_ArcAngles 132a410
  post a5     [@rsp+0x28] 4
hook macro_set f1b350
  callers 1328600-1328ec0 132f260-1330070
  pre  regs
  post f4c    @rcx+0x4c 4
hook fn_132b040 132b040
  callers 1328600-1328ec0
  pre  regs
  pre  proc   rcx 0x2f0
  post proc   @rcx 0x2f0
hook fn_35206b0 35206b0
  callers 1328600-1328ec0
  pre  regs
hook fn_3534390 3534390
  callers 1328600-1328ec0
  pre  regs
hook fn_3533c80 3533c80
  callers 1328600-1328ec0
  pre  regs
hook fn_3533cd0 3533cd0
  callers 1328600-1328ec0
  pre  regs
hook fn_418b20 418b20
  callers 1328600-1328ec0
  pre  regs
hook fn_29ba890 29ba890
  callers 1328600-1328ec0 1328fd0-1329307
  pre  regs
# Processor OnExit. Component ClassInfo 0xb262790 home slot +0x2790 (table of 1024); `ndata` is the next
# state's TransitionData (+0x2c, +0x94).
hook HeroStateSwing_OnExit 1328fd0
  pre  actor  [rcx+0x10] 0xb0
  pre  cache  [rcx+0xf0] 0x300
  pre  cslot  [[rcx+0x10]+0x80]+0x2790 0x40
  pre  next   rdx 0xf0
  pre  ndata  r8 0xa0
  pre  mover  [[rcx+0xf0]+0xf8] 0x780
  post mover  [[@rcx+0xf0]+0xf8] 0x780
hook fn_1461890 1461890
  callers 1328fd0-1329307
  pre  regs
hook fn_28ce180 28ce180
  callers 1328fd0-1329307
  pre  regs
  post out    @rdx 4
hook fn_3257000 3257000
  callers 1328fd0-1329307
  pre  regs
  post regs
hook fn_28cc150 28cc150
  callers 1328fd0-1329307
  pre  regs
hook fn_351fc80 351fc80
  callers 1328fd0-1329307
  pre  regs
hook fn_3533ce0 3533ce0
  callers 1328fd0-1329307
  pre  regs
hook fn_ab5170 ab5170
  callers 1328fd0-1329307
  pre  regs
hook fn_10ebd00 10ebd00
  callers 1328fd0-1329307
  pre  regs
hook fn_ab2710 ab2710
  callers 1328fd0-1329307
  pre  regs
  post id     @rdx 4
hook fn_10ebbc0 10ebbc0
  callers 1328fd0-1329307
  pre  regs
hook fn_ab25e0 ab25e0
  callers 1328fd0-1329307
  pre  regs
  post id     @rdx 4
hook fn_28cae60 28cae60
  callers 1328fd0-1329307
  pre  regs
hook macro_clear f1b620
  callers 1328fd0-1329307
  pre  regs
# Processor anim callees (the anim.spec / Fall hooks on these RVAs are limited to other callers).
hook anim_swing_vars 132c290
  callers 1328600-1328ec0
  pre  regs
  pre  proc   rcx 0x2f0
  post proc   @rcx 0x2f0
hook anim_restart 28cb150
  callers 1328600-1328ec0
  pre  ret    rsp 8
  pre  regs
  post regs
hook anim_setvari 28ce990
  callers 1328600-1328ec0
  pre  ret    rsp 8
  pre  regs
  post regs
hook zip_trk_329f0 f329f0
  callers 1328600-1328ec0
  pre  ret    rsp 8
  pre  regs
  post regs
hook anim_chestoff 1461840
  callers 1328fd0-1329307
  pre  regs
  pre  m      rdx 64
# Fall driver per-frame (tests/state/fall_update_test.cpp): HeroStateFallLocal batch A 0x12d4640 (per-instance
# body inlined; the list has the hero only), HeroStateJumpLocal_Motion 0x12f0380 and _Update 0x12f08d0 (shared
# by every HeroStateJumpLocal child), and the callees of those three plus vf39 0x12eac20, Fall vf71 0x12d39a0
# and 0x12d50a0, which are ported inline. Caller ranges: batch A 12d4640-12d489e, Motion 12f0380-12f0742,
# vf39 12eac20-12eb0dd, vf71 12d39a0-12d3cbe, 0x12d50a0 12d50a0-12d5395, Update 12f08d0-12f0ef1.
# vf41/vf42 post dumps: actor transform (+0x5f flag) and the mover fields Motion reads after vf41.
# AimAngleGeneratorLocal ([cache+0x118]) vf11/vf10 return +0x17c/+0x180.
hook FallLocal_BatchA 12d4640
  pre  regs
  pre  list   rcx 0x10
  pre  drv    [rcx] 0x3c0
  pre  actor  [[rcx]+0x10] 0xb0
  pre  clock  img+0xc10e6e0 0x30
  pre  glead  img+0xb24710c 4
  pre  cam    [[[rcx]+0x128]+0x108]+0x1260 4
  pre  dodge  [[[rcx]+0x128]+0x168]+0x1d30 4
  pre  h50    [[rcx]+0x128]+0x50 8
  pre  mgr    [[rcx]+0x128]+0x180 0x10
  post drv    [@rcx] 0x3c0
  post cam    [[[@rcx]+0x128]+0x108]+0x1260 4
hook HeroStateJumpLocal_Motion 12f0380
  pre  regs
  pre  drv    rcx 0x3c0
  pre  actor  [rcx+0x10] 0xb0
  pre  clock  img+0xc10e6e0 0x30
  pre  glead  img+0xb24710c 4
  pre  tm7c0  [rcx+0x110]+0x7c0 8
  pre  tma28  [rcx+0x110]+0xa28 0x18
  pre  e38    [[rcx+0x110]+0x50]+0xe38 1
  pre  trk    [rcx+0x128]+0x250 8
  pre  h50    [rcx+0x128]+0x50 8
  post drv    @rcx 0x3c0
  post glead  img+0xb24710c 4
  post tma28  [@rcx+0x110]+0xa28 0x18
hook HeroStateJumpLocal_Update 12f08d0
  pre  regs
  pre  drv    rcx 0x3c0
  pre  actor  [rcx+0x10] 0xb0
  pre  clock  img+0xc10e6e0 0x30
  pre  aimvt  [[rcx+0x128]+0x118] 8
  pre  aim    [[rcx+0x128]+0x118]+0x17c 8
  post drv    @rcx 0x3c0
hook JumpLocal_vf41 12eb300
  pre  regs
  pre  drv    rcx 0x3c0
  post regs
  post drv    @rcx 0x3c0
  post fdxf   [[@rcx+0x10]] 0x60
  post fdmov  [[@rcx+0x128]+0xf8]+0x70 0x10
  post fdm448 [[@rcx+0x128]+0xf8]+0x448 4
  post glead  img+0xb24710c 4
hook JumpLocal_vf42 12ec610
  pre  regs
  pre  drv    rcx 0x3c0
  post regs
  post drv    @rcx 0x3c0
  post fdxf   [[@rcx+0x10]] 0x60
  post aim    [[@rcx+0x128]+0x118]+0x17c 8
hook JumpLocal_vf45 12ed170
  pre  regs
  pre  drv    rcx 0x3c0
  post regs
  post drv    @rcx 0x3c0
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
hook fd_proc 119f3f0
  callers 12d4640-12d489e 12f0380-12f0742 12d39a0-12d3cbe
  pre  ret    rsp 8
  post proc   rax 0x4e8
hook fd_procvf28 12dce10
  callers 12d4640-12d489e
  pre  regs
  pre  p4d0   rcx+0x4d0 0x10
  post regs
hook anim_instance 28b6720
  callers 12d4640-12d489e 12f0380-12f0742 12eac20-12eb0dd
  pre  ret    rsp 8
  post inst   rax 0x20
  post ent3f4 rax+0x3f4 0x14
hook anim_q28cb8c0 28cb8c0
  callers 12eac20-12eb0dd
  pre  ret    rsp 8
  pre  regs
  post regs
hook anim_joint_b 2b15fe0
  callers 12f0380-12f0742
  pre  ret    rsp 8
  pre  regs
  post m      @rdx 64
hook State_TimeInPhase 3673d20
  callers 12f0380-12f0742
  pre  regs
  post regs
hook fn_f26a90 f26a90
  callers 12f0380-12f0742
  pre  regs
  post regs
hook fn_f26ad0 f26ad0
  callers 12f0380-12f0742
  pre  regs
  post regs
hook fd_350d190 350d190
  callers 12f0380-12f0742
  pre  regs
  pre  v      rdx 12
  pre  stk    rsp 0x38
  post regs
hook fd_f308e0 f308e0
  callers 12f0380-12f0742
  pre  regs
  post regs
hook fd_3257000 3257000
  callers 12f0380-12f0742
  pre  regs
  post regs
hook fd_cfgctx 3256630
  callers 12eac20-12eb0dd
  pre  regs
  pre  stk    rsp 0x28
  post regs
hook fd_cfgf 3256e90
  callers 12eac20-12eb0dd
  pre  regs
  post regs
hook fd_cfgreswing 3256da0
  callers 12eac20-12eb0dd
  pre  regs
  post regs
  post r      rax 0x10
hook fd_cfgwing 3256dd0
  callers 12eac20-12eb0dd
  pre  regs
  post regs
  post r      rax 0x10
hook fd_reswing 23aef30
  callers 12eac20-12eb0dd
  pre  ev     rcx+0x140 0x80
  post regs
hook fd_wingev 23dc930
  callers 12eac20-12eb0dd
  pre  ev     rcx+0x130 0x20
  post regs
hook fd_abilitylock 33cf2b0
  callers 12d39a0-12d3cbe
  pre  regs
  post regs
hook fd_1089220 1089220
  callers 12d39a0-12d3cbe
  pre  regs
  post regs
hook fd_1056720 1056720
  callers 12d39a0-12d3cbe
  pre  regs
  post regs
hook fd_1056b90 1056b90
  callers 12d39a0-12d3cbe
  pre  regs
  post regs
hook fd_348aad0 348aad0
  callers 12d39a0-12d3cbe
  pre  regs
  post regs
hook fd_cam15 1058fd0
  callers 12d39a0-12d3cbe
  post m      @rdx 0x30
hook fd_1088d40 1088d40
  callers 12d39a0-12d3cbe
  pre  regs
  pre  dir    r9 12
  post regs
hook fd_3678bf0 3678bf0
  callers 12d39a0-12d3cbe
  pre  regs
  post regs
hook fd_msgset 3505730
  callers 12d39a0-12d3cbe 12f08d0-12f0ef1
  pre  regs
  pre  val    r8 16
  post regs
hook GetHeroSwingConfig 107dd00
  callers 12d50a0-12d5395
  post cfg    rax+0xf40 0x48
hook GetHeroTraversalConfig 107e070
  callers 12d50a0-12d5395
  post cfg    rax+0x1f78 0x10
hook trk_momentum f2d8d0
  callers 12d50a0-12d5395
  pre  regs
  post regs
hook fd_focus 10f1ed0
  callers 12d50a0-12d5395
  pre  regs
  post regs
hook fd_slotted 10ece70
  callers 12d50a0-12d5395
  pre  regs
  post regs
hook fd_campitch 10616d0
  callers 12d4640-12d489e
  pre  regs
  pre  blk    rdx 0x38
  post regs
hook fd_3533c10 3533c10
  callers 12f08d0-12f0ef1
  pre  p      r8 12
  post out    @rdx 12
# HeroStateFall processor (port-state-fproc; tests/state/fall_proc_test.cpp): per-frame 0x12df410 (Jump/Fall
# batch A) and 0x12df970 (Fall batch B), the processor virtuals they call, OnEnter 0x12d1540 (with
# HeroStateJump_OnEnter 0x12db620) and OnExit 0x12d1740 (with 0x12dc930). Processor 0x4e8 bytes, mover
# [cache+0xf8] up to +0x77c. `ret` keeps only calls made directly by the ported functions (callers
# 12d1540-12d2d80 and 12db620-12dfcb0). Component home slots in [actor+0x80] (1024 slots of 16 bytes):
# ClassInfo 0xb215ce0 -> +0x1ce0, 0xb1f3cd0 -> +0xcd0, 0xc0db720 (sound source) -> +0x3720; OnEnter/OnExit
# dump the whole table. Globals 0xb245df8 (f32), 0xb245dfc/0xb245dfd (bytes) are read and written by vf31.
# vf30 0x12d2280, 0x12d28f0 and HeroStateJump_OnExit 0x12dc930 end in tail jumps to hooked callees; hooking
# them would make those callees return into the hook stub, outside the `callers` ranges.
hook HeroStateJump_UpdateA 12df410
  pre  regs
  pre  proc   rcx 0x4e8
  pre  actor  [rcx+0x10] 0xb0
  pre  xform  [[rcx+0x10]] 0x80
  pre  clock  img+0xc10e6e0 0x30
  pre  mover  [[rcx+0xf0]+0xf8] 0x780
  pre  trkp   [rcx+0xf0]+0x250 8
  pre  trk76c [[rcx+0xf0]+0x250]+0x76c 4
  pre  g5df8  img+0xb245df8 8
  pre  c320   [rcx+0xf0]+0x320 8
  pre  sslot  [[rcx+0x10]+0x80]+0x3720 0x40
  pre  g3a5ec img+0x993a5ec 4
  pre  c478   [rcx+0x478]+0x30 8
  pre  g5f80  img+0xb245f80 0x20
  post proc   @rcx 0x4e8
  post mover  [[@rcx+0xf0]+0xf8] 0x780
  post g5df8  img+0xb245df8 8
# Native vf30 tail-jumps SetRate28ce590. PRE only retains that caller and
# reads the actual processor/predictor before its rate decision in batch A.
hook HeroStateJump_vf30_inputs 12dd030
  within HeroStateJump_UpdateA
  pre regs
  pre proc rcx 0x4e8
  pre graph [[rcx+0xf0]+0x50] 0x470
  pre clock img+0xc10e6e0 0x30
hook HeroStateFall_UpdateB 12df970
  pre  regs
  pre  proc   rcx 0x4e8
  pre  xform  [[rcx+0x10]] 0x80
  pre  moverp [rcx+0xf0]+0xf8 8
  post proc   @rcx 0x4e8
hook HeroStateFall_vf29 12d18a0
  pre  regs
  pre  proc   rcx 0x4e8
  post proc   @rcx 0x4e8
hook HeroStateJump_vf31 12dd330
  pre  regs
  pre  proc   rcx 0x4e8
  post proc   @rcx 0x4e8
hook HeroStateJump_vf33 12dda00
  pre  regs
  pre  proc   rcx 0x4e8
  post proc   @rcx 0x4e8
hook HeroStateJump_vf34 12ddc80
  pre  regs
  pre  proc   rcx 0x4e8
  post proc   @rcx 0x4e8
hook HeroStateJump_vf35 12dddb0
  pre  regs
  pre  proc   rcx 0x4e8
  post proc   @rcx 0x4e8
hook HeroStateJumpBase_vf21 12dfbc0
  pre  regs
  pre  proc   rcx 0x4e8
  post proc   @rcx 0x4e8
hook HeroStateJump_vf47 12de780
  pre  regs
  pre  proc   rcx 0x4e8
  post proc   @rcx 0x4e8
hook FallProc_AnimSelect 12d2a70
  pre  regs
  pre  proc   rcx 0x4e8
  post proc   @rcx 0x4e8
hook HeroStateFall_OnEnter 12d1540
  pre  regs
  pre  proc   rcx 0x4e8
  pre  data   rdx 0x100
  pre  actor  [rcx+0x10] 0xb0
  pre  xform  [[rcx+0x10]] 0x80
  pre  clock  img+0xc10e6e0 0x30
  pre  mover  [[rcx+0xf0]+0xf8] 0x780
  pre  trkp   [rcx+0xf0]+0x250 8
  pre  trk1c  [[rcx+0xf0]+0x250]+0x1c 4
  pre  ctab   [[rcx+0x10]+0x80] 0x4000
  pre  comp1c [[[rcx+0x10]+0x80]+0x1ce8]+0x1c 4
  pre  comp1c1 [[[rcx+0x10]+0x80]+0x1cf8]+0x1c 4
  pre  vtbl   [[img+0x9e9ba70]+0x20]+0x88 0x100
  pre  g5df8  img+0xb245df8 8
  pre  g74    [[rcx+0xf0]+0x50]+0x74 4
  pre  c2d8   [[rcx+0xf0]+0x2d8]+0x240 4
  pre  c1d8   [rcx+0xf0]+0x1d8 8
  pre  gc520  img+0x9f0c520 0x50
  pre  cache  [rcx+0xf0] 0x330
  pre  g3a5ec img+0x993a5ec 4
  post proc   @rcx 0x4e8
  post mover  [[@rcx+0xf0]+0xf8] 0x780
  post g74    [[@rcx+0xf0]+0x50]+0x74 4
  post c2d8   [[@rcx+0xf0]+0x2d8]+0x240 4
hook HeroStateJump_OnEnter 12db620
  pre  regs
  pre  proc   rcx 0x4e8
  post proc   @rcx 0x4e8
hook HeroStateFall_OnExit 12d1740
  pre  regs
  pre  proc   rcx 0x4e8
  pre  next   rdx 0xf0
  pre  ndata  r8 0xa0
  pre  actor  [rcx+0x10] 0xb0
  pre  clock  img+0xc10e6e0 0x30
  pre  mover  [[rcx+0xf0]+0xf8] 0x780
  pre  ctab   [[rcx+0x10]+0x80] 0x4000
  pre  g74    [[rcx+0xf0]+0x50]+0x74 4
  pre  g3a5ec img+0x993a5ec 4
  pre  cache  [rcx+0xf0] 0x330
  pre  g5f80  img+0xb245f80 4
  post proc   @rcx 0x4e8
  post mover  [[@rcx+0xf0]+0xf8] 0x780
  post g74    [[@rcx+0xf0]+0x50]+0x74 4
# Engine callees of the functions above.
hook fn_1455380 1455380
  callers 12df410-12df966
  pre  ret    rsp 8
  pre  regs
  pre  stk    rsp+0x20 0x30
  pre  p      r8 12
  pre  v      r9 12
  post proc   @rdx-0x108 0x4e8
  post mover  [[@rdx-0x108+0xf0]+0xf8] 0x780
hook fn_1456130 1456130
  callers 12db620-12dc5df
  pre  ret    rsp 8
  pre  regs
  post proc   @rcx-0x108 0x4e8
hook anim_instance 28b6720
  callers 12d1540-12d2d80 12db620-12dfcb0
  pre  ret    rsp 8
  post inst   rax 0x20
  # Jump vf30 directly reads this resolved instance's phase/duration/rate.
  post clock rax+0x3f4 0x14
hook anim_request 28c7080
  callers 12d1540-12d2d80 12db620-12dfcb0
  pre  ret    rsp 8
  pre  regs
  pre  stk    rsp+0x28 16
  post out    @rdx 4
  pre  g74    rcx+0x74 4
  post g74    @rcx+0x74 4
hook anim_ltime 28cc750
  callers 12d1540-12d2d80 12db620-12dfcb0
  callers 12e9fb1-12e9fb2
  pre  ret    rsp 8
  pre  regs
  post regs
hook anim_ldur 28cc330
  callers 12d1540-12d2d80 12db620-12dfcb0
  callers 12ea031-12ea032
  pre  ret    rsp 8
  pre  regs
  post regs
hook anim_nearend 28cb900
  callers 12d1540-12d2d80 12db620-12dfcb0
  callers 12ea0c7-12ea0c8
  pre  ret    rsp 8
  pre  regs
  post regs
hook anim_setvar 28cebc0
  callers 12d1540-12d2d80 12db620-12dfcb0
  pre  ret    rsp 8
  pre  regs
  post regs
  pre  g74    rcx+0x74 4
  post g74    @rcx+0x74 4
hook anim_getvar 28d2a10
  callers 12d1540-12d2d80 12db620-12dfcb0
  pre  ret    rsp 8
  pre  regs
  post val    @rdx 8
hook anim_setvari 28ce990
  callers 12d1540-12d2d80 12db620-12dfcb0
  pre  ret    rsp 8
  pre  regs
  post regs
  pre  g74    rcx+0x74 4
  post g74    @rcx+0x74 4
hook anim_setrate 28ce590
  callers 12d1540-12d2d80 12db620-12dfcb0
  pre  ret    rsp 8
  pre  regs
  post regs
hook anim_restart 28cb150
  callers 12d1540-12d2d80 12db620-12dfcb0
  pre  ret    rsp 8
  pre  regs
  post regs
  pre  g74    rcx+0x74 4
  post g74    @rcx+0x74 4
hook anim_iflag 28db0d0
  callers 12d1540-12d2d80 12db620-12dfcb0
  pre  ret    rsp 8
  pre  regs
  post regs
hook anim_iflag2 28daca0
  callers 12d1540-12d2d80 12db620-12dfcb0
  pre  ret    rsp 8
  pre  regs
  post regs
hook anim_webline 0aac7a0
  callers 12d1540-12d2d80 12db620-12dfcb0
  pre  ret    rsp 8
  pre  regs
  post regs
  post line   @rdx 4
hook fn_28ce660 28ce660
  callers 12d1540-12d2d80
  pre  ret    rsp 8
  pre  regs
  post regs
hook fn_28ce180 28ce180
  callers 12d1540-12d2d80 12db620-12dfcb0
  pre  ret    rsp 8
  pre  regs
  post out    @rdx 4
hook fn_28cc150 28cc150
  callers 12d1540-12d2d80 12db620-12dfcb0
  pre  ret    rsp 8
  pre  regs
  post regs
hook fn_28ceaf0 28ceaf0
  callers 12db620-12dfcb0
  pre  ret    rsp 8
  pre  regs
  post regs
  pre  g74    rcx+0x74 4
  post g74    @rcx+0x74 4
hook fn_28f3b50 28f3b50
  callers 12d1540-12d2d80
  pre  ret    rsp 8
  pre  regs
  post regs
hook fn_28d7b40 28d7b40
  callers 12d1540-12d2d80
  pre  ret    rsp 8
  pre  regs
  post regs
hook fn_28cc1a0 28cc1a0
  callers 12db620-12dfcb0
  pre  ret    rsp 8
  pre  regs
  post regs
  post e      rax 0x20
hook fn_28cae60 28cae60
  callers 12db620-12dfcb0
  pre  ret    rsp 8
  pre  regs
  post regs
  pre  g74    rcx+0x74 4
  post g74    @rcx+0x74 4
hook fn_3257000 3257000
  callers 12d1540-12d2d80 12db620-12dfcb0
  pre  ret    rsp 8
  pre  regs
  pre  ent    rdx 0x404
  post regs
hook fn_3256bd0 3256bd0
  callers 12d1540-12d2d80
  pre  ret    rsp 8
  pre  regs
  post regs
  post out    @r9 12
hook fn_3256ed0 3256ed0
  callers 12d1540-12d2d80 12db620-12dfcb0
  pre  ret    rsp 8
  pre  regs
  post regs
hook fd_cfgctx 3256630
  callers 12db620-12dfcb0
  pre  ret    rsp 8
  pre  regs
  pre  stk    rsp 0x28
  pre  ent    r8 0x404
  post regs
  post regs
hook fd_cfgf 3256e90
  callers 12db620-12dfcb0
  pre  ret    rsp 8
  pre  regs
  post regs
hook fd_cfgreswing 3256da0
  callers 12db620-12dfcb0
  pre  ret    rsp 8
  pre  regs
  post regs
  post r      rax 0x10
hook fn_20ed710 20ed710
  callers 12db620-12dfcb0
  pre  ret    rsp 8
  pre  ev     rcx 0x170
  post regs
hook fn_39a2bd0 39a2bd0
  callers 12db620-12dfcb0
  pre  ret    rsp 8
  pre  ev     rcx 0x170
  post regs
hook fn_20ed2f0 20ed2f0
  callers 12db620-12dfcb0
  pre  ret    rsp 8
  pre  ev     rcx 0x170
  post regs
hook fn_2a3eea0 2a3eea0
  callers 12d1540-12d2d80 12db620-12dfcb0
  pre  ret    rsp 8
  pre  regs
  pre  stk    rsp+0x20 0x48
  post regs
hook fn_1454230 1454230
  callers 12d1540-12d2d80
  pre  ret    rsp 8
  pre  regs
  post regs
hook fn_1135ff0 1135ff0
  callers 12d1540-12d2d80
  pre  ret    rsp 8
  pre  regs
  post regs
hook fn_faa920 faa920
  callers 12d1540-12d2d80
  pre  ret    rsp 8
  pre  regs
  post regs
hook fn_f2fcd0 f2fcd0
  pre  ret    rsp 8
  post regs
hook fn_f2fcb0 f2fcb0
  pre  ret    rsp 8
  post regs
hook fn_f2fcc0 f2fcc0
  pre  ret    rsp 8
  post regs
hook fn_f30f70 f30f70
  pre  ret    rsp 8
  post regs
hook fn_f37b80 f37b80
  pre  ret    rsp 8
  post regs
hook zip_trk_329f0 f329f0
  callers 12d1540-12d2d80
  pre  ret    rsp 8
  pre  regs
  post regs
hook fn_f2fda0 f2fda0
  callers 12d1540-12d2d80
  pre  ret    rsp 8
  pre  regs
  post regs
hook fn_2d38870 2d38870
  callers 12db620-12dfcb0
  pre  ret    rsp 8
  pre  regs
  pre  stk    rsp+0x20 0x18
  post regs
hook fn_2d38590 2d38590
  callers 12db620-12dfcb0
  pre  ret    rsp 8
  pre  regs
  pre  stk    rsp+0x20 0x10
  post regs
hook fn_b9ff30 b9ff30
  callers 12db620-12dfcb0
  pre  ret    rsp 8
  pre  regs
  post regs
hook fn_35139d0 35139d0
  callers 12db620-12dfcb0
  pre  ret    rsp 8
  pre  regs
  post regs
hook fn_3533ce0 3533ce0
  callers 12db620-12dfcb0
  pre  ret    rsp 8
  pre  regs
  post regs
hook fn_3533ae0 3533ae0
  callers 12db620-12dfcb0
  pre  ret    rsp 8
  pre  regs
  pre  p      r8 12
  pre  d      r9 12
  post out    @rdx 12
hook fn_10ebbc0 10ebbc0
  callers 12db620-12dfcb0
  pre  ret    rsp 8
  pre  regs
  post regs
hook fn_10ebec0 10ebec0
  callers 12db620-12dfcb0
  pre  ret    rsp 8
  pre  regs
  post regs
hook fn_ab5290 ab5290
  callers 12db620-12dfcb0
  pre  ret    rsp 8
  pre  regs
  post regs
hook fn_f3c960 f3c960
  callers 12db620-12dfcb0
  pre  ret    rsp 8
  pre  regs
  post regs
hook fn_f3c920 f3c920
  callers 12db620-12dfcb0
  pre  ret    rsp 8
  pre  regs
  post regs
hook fn_10b5220 10b5220
  callers 12db620-12dfcb0
  pre  ret    rsp 8
  pre  regs
  post regs
hook fn_1133f70 1133f70
  callers 12db620-12dfcb0
  pre  ret    rsp 8
  pre  regs
  post regs
hook fn_1133b70 1133b70
  callers 12db620-12dfcb0
  pre  ret    rsp 8
  pre  regs
  post regs
hook fn_29b9ef0 29b9ef0
  callers 12db620-12dfcb0
  pre  ret    rsp 8
  pre  regs
  pre  desc   rdx 0x30
  post proc   @rcx 0x4e8
hook fn_28a42c0 28a42c0
  callers 12db620-12dfcb0
  pre  ret    rsp 8
  pre  regs
  post regs
hook fn_12deef0 12deef0
  callers 12db620-12dfcb0
  pre  ret    rsp 8
  pre  regs
  post proc   @rcx 0x4e8
hook fn_12de090 12de090
  callers 12db620-12dfcb0
  pre  ret    rsp 8
  pre  regs
  post proc   @rcx 0x4e8
hook fn_12de550 12de550
  callers 12db620-12dfcb0
  pre  ret    rsp 8
  pre  regs
  post proc   @rcx 0x4e8
hook GetHeroTraversalConfig 107e070
  callers 12db620-12dfcb0
  pre  ret    rsp 8
  pre  regs
  post regs
  post c1e28  rax+0x1e28 0x10
hook fn_3093c20 3093c20
  callers 12db620-12dfcb0
  pre  ret    rsp 8
  pre  regs
  post regs
hook fn_29d8a00 29d8a00
  callers 12db620-12dfcb0
  pre  ret    rsp 8
  pre  regs
  post regs
hook fn_29d8ab0 29d8ab0
  callers 12db620-12dfcb0
  pre  ret    rsp 8
  pre  regs
  post regs
hook fn_29ba530 29ba530
  callers 12db620-12dfcb0
  pre  ret    rsp 8
  pre  regs
  post regs
hook fn_29ba570 29ba570
  callers 12db620-12dfcb0
  pre  ret    rsp 8
  pre  regs
  post regs
hook fn_10b4640 10b4640
  callers 12db620-12dfcb0
  pre  ret    rsp 8
  pre  regs
  post regs
hook fn_105c6b0 105c6b0
  callers 12db620-12dfcb0
  pre  ret    rsp 8
  pre  regs
  post regs
# Air motion vf41 0x12eb300 (tests/state/air_motion_test.cpp, port/state/air_motion.cpp). vf41 and the
# driver virtuals it calls (ported; driver dumped before and after each), and the engine calls inside them,
# filtered by return address to the ported functions: vf41 12eb300-12ec605, vf49 12ed340-12ed3b0,
# Fall vf49 12d36b0-12d370d, vf22 12e9b10-12e9c16, vf24 12e9c30-12e9dba, vf46 12ed210-12ed24f,
# vf53 12ed550-12ed97f, vf56 12ed990-12ee4d3, Fall vf56 12d3330-12d3494, vf57 12ee4e0-12ee9ed,
# vf58 12ee9f0-12eea5c, vf60 12eea60-12eee66, Fall vf60 12d34a0-12d3549, vf61 12eee70-12ef2f5,
# vf62 12ef300-12ef770, Fall vf70 12d3550-12d36ad, 0x12efda0 12efda0-12efe5f.
# Globals: 0xb24710c air time, 0xb247134 facing blend (vf57), 0x99c181c/0x99c1824 stick thresholds,
# 0x99e81d0 ceiling margin, 0xb24b630 debug flag. cam15c is HeroCameraManager +0x15c (vf41 copies +0x180).
hook JumpLocal_vf41 12eb300
  pre  actor  [rcx+0x10] 0xb0
  pre  xform  [[rcx+0x10]] 0x40
  pre  clock  img+0xc10e6e0 0x30
  pre  glead  img+0xb24710c 4
  pre  gair   img+0xb247134 4
  pre  gk     img+0x99c181c 0xc
  pre  g81d0  img+0x99e81d0 4
  pre  gdbg   img+0xb24b630 1
  pre  tm7c0  [rcx+0x110]+0x7c0 4
  pre  mover  [[rcx+0x128]+0xf8] 0x690
  post cam15c [[@rcx+0x128]+0x108]+0x15c 12
  post gair   img+0xb247134 4
hook JumpLocal_vf49 12ed340
  callers 12eb300-12ec605 12d36b0-12d370d
  pre  regs
  pre  drv    rcx 0x3c0
  post drv    @rcx 0x3c0
  post out    @rdx 12
hook FallLocal_vf49 12d36b0
  callers 12eb300-12ec605
  pre  regs
  pre  drv    rcx 0x3c0
  post drv    @rcx 0x3c0
  post out    @rdx 12
hook JumpLocal_vf40 12eb0e0
  callers 12eb300-12ec605
  pre  regs
  pre  drv    rcx 0x3c0
  post drv    @rcx 0x3c0
hook JumpLocal_vf24 12e9c30
  callers 12eb300-12ec605
  pre  regs
  pre  drv    rcx 0x3c0
  post drv    @rcx 0x3c0
hook JumpLocal_vf22 12e9b10
  callers 12eb300-12ec605
  pre  regs
  pre  drv    rcx 0x3c0
  pre  stk    rsp 0x38
  post drv    @rcx 0x3c0
  post a      @rdx 4
  post b      @r8 4
  post c      @r9 4
  post d      [@rsp+0x28] 4
hook JumpLocal_vf46 12ed210
  callers 12eb300-12ec605 12ee9f0-12eea5c 12ed990-12ee4d3
  pre  regs
  post regs
hook JumpLocal_vf52 12ed4c0
  callers 12eb300-12ec605
  pre  regs
  pre  stk    rsp 0x40
  post regs
hook JumpLocal_vf53 12ed550
  callers 12eb300-12ec605
  pre  regs
  pre  drv    rcx 0x3c0
  pre  stk    rsp 0x40
  pre  dir    rdx 12
  pre  disp   [rsp+0x28] 12
  post drv    @rcx 0x3c0
  post regs
  post out    [@rsp+0x38] 4
hook JumpLocal_vf56 12ed990
  callers 12eb300-12ec605 12d3330-12d3494
  pre  regs
  pre  drv    rcx 0x3c0
  pre  stk    rsp 0x48
  pre  dir    r8 12
  pre  disp   [rsp+0x28] 12
  pre  mover  [[rcx+0x128]+0xf8] 0x690
  post drv    @rcx 0x3c0
  post out    @rdx 12
hook FallLocal_vf56 12d3330
  callers 12eb300-12ec605
  pre  regs
  pre  drv    rcx 0x3c0
  pre  stk    rsp 0x48
  post drv    @rcx 0x3c0
  post out    @rdx 12
hook FallLocal_vf70 12d3550
  callers 12d3330-12d3494
  pre  regs
  pre  drv    rcx 0x3c0
  pre  res    rdx 12
  post drv    @rcx 0x3c0
  post res    @rdx 12
hook OverLedgeLocal_vf56 12f3ab0
  callers 12eb300-12ec605
  pre  regs
hook OverLedgeLocal_vf57 12f4030
  callers 12eb300-12ec605
  pre  regs
hook JumpLocal_vf57 12ee4e0
  callers 12eb300-12ec605
  pre  regs
  pre  drv    rcx 0x3c0
  pre  stk    rsp 0x38
  post drv    @rcx 0x3c0
  post out    @rdx 12
  post flag   @r8 1
hook JumpLocal_vf58 12ee9f0
  callers 12eb300-12ec605
  pre  regs
  post regs
hook JumpLocal_vf48 12ed250
  callers 12eb300-12ec605
  pre  regs
  pre  drv    rcx 0x3c0
  pre  fac    rdx 12
  post drv    @rcx 0x3c0
  post fac    @rdx 12
  post flag   @r8 1
hook JumpLocal_vf60 12eea60
  callers 12ed990-12ee4d3 12d34a0-12d3549
  pre  regs
  pre  drv    rcx 0x3c0
  pre  fin    rdx 12
  post drv    @rcx 0x3c0
  post fin    @rdx 12
hook FallLocal_vf60 12d34a0
  callers 12ed990-12ee4d3
  pre  regs
  pre  drv    rcx 0x3c0
  pre  fin    rdx 12
  post drv    @rcx 0x3c0
  post fin    @rdx 12
hook JumpLocal_vf61 12eee70
  callers 12ed990-12ee4d3
  pre  regs
  pre  drv    rcx 0x3c0
  pre  stk    rsp 0x38
  pre  base   rdx 12
  pre  v      r8 12
  post drv    @rcx 0x3c0
  post base   @rdx 12
hook JumpLocal_vf62 12ef300
  callers 12ed990-12ee4d3
  pre  regs
  pre  drv    rcx 0x3c0
  pre  stk    rsp 0x48
  pre  base   rdx 12
  pre  dir    r8 12
  pre  disp   r9 12
  post drv    @rcx 0x3c0
  post base   @rdx 12
hook fn_12efda0 12efda0
  callers 12ed990-12ee4d3 12ee4e0-12ee9ed
  pre  regs
  post regs
hook JumpLocal_vf20 12e99e0
  callers 12e9c30-12e9dba 12ed210-12ed24f 12ed550-12ed97f 12ee4e0-12ee9ed 12eee70-12ef2f5 12ef300-12ef770
  pre  regs
  post regs
  post cfg    rax 0x70
hook JumpLocal_vf21 12e9a80
  callers 12e9b10-12e9c16
  pre  regs
  post regs
  post cfg    rax 0x28
hook fn_1137960 1137960
  callers 12ed340-12ed3b0
  pre  regs
  post out    @rdx 12
hook fn_35135e0 35135e0
  callers 12eb300-12ec605
  pre  regs
  post regs
hook fn_28a8970 28a8970
  callers 12eb300-12ec605
  pre  regs
  post regs
hook fn_3535590 3535590
  callers 12eb300-12ec605
  pre  regs
  post regs
hook fn_3512df0 3512df0
  callers 12eb300-12ec605
  pre  regs
  post mover  @rcx 0x690
hook fn_352f6f0 352f6f0
  callers 12eb300-12ec605
  pre  regs
  post out    @rdx 12
hook InputQueryByHash 144da50
  callers 12eb300-12ec605
  pre  regs
  post regs
hook anim_ltime 28cc750
  callers 12eb300-12ec605
  pre  ret    rsp 8
  pre  regs
  post regs
hook anim_ldur 28cc330
  callers 12eb300-12ec605
  pre  ret    rsp 8
  pre  regs
  post regs
hook fn_28cbd60 28cbd60
  callers 12eb300-12ec605
  pre  regs
  post out    @rdx 0x14
hook cam_matrix 1059030
  callers 12eb300-12ec605
  post m      @rdx 64
hook swing_stickturn 1457950
  callers 12eb300-12ec605
  pre  regs
  pre  dir    rdx 12
  post ret    rax 12
hook swing_stickovr 145e9d0
  callers 12eb300-12ec605
  pre  regs
  pre  dir    rdx 12
  post ret    rax 1
  post dir    @rdx 12
hook fn_f31190 f31190
  callers 12eb300-12ec605
  pre  regs
  pre  stk    rsp 0x40
  pre  pos    rdx 12
  pre  dir    r8 12
  pre  mag    r9 4
  post dir    @r8 12
  post mag    @r9 4
hook fn_425ee0 425ee0
  callers 12eb300-12ec605 12ed990-12ee4d3
  pre  regs
  post out    @rdx 0x20
hook fn_107ddd0 107ddd0
  callers 12ed990-12ee4d3
  pre  regs
hook fn_f3caa0 f3caa0
  callers 12ed990-12ee4d3
  pre  regs
  post regs
hook swing_platvel 145d7f0
  callers 12ed990-12ee4d3
  pre  regs
  pre  pos    r8 12
  pre  v      r9 12
  post regs
  post out    @rcx 12
hook swing_platdisp 145e2e0
  callers 12ed990-12ee4d3
  pre  regs
  pre  pos    r8 12
  pre  d      r9 12
  post regs
  post out    @rcx 12
hook MoverStandard_vf18 350ec00
  callers 12d3330-12d3494
  pre  regs
  post regs
hook fn_29bd7b0 29bd7b0
  callers 12eb300-12ec605 12d34a0-12d3549
  pre  regs
  pre  h      rcx 4
  post regs
hook fn_f14c70 f14c70
  callers 12eb300-12ec605
  pre  regs
  pre  res    rdx 12
  post res    @rdx 12
hook fn_faa7b0 faa7b0
  callers 12d34a0-12d3549
  pre  regs
  pre  stk    rsp 0x30
  post regs
  post h      @rdx 4
hook fn_f30e90 f30e90
  callers 12ee4e0-12ee9ed
  pre  regs
  post regs
hook fn_f30380 f30380
  callers 12ee4e0-12ee9ed
  pre  regs
  post out    @rdx 12
hook fn_1138880 1138880
  callers 12eea60-12eee66
  pre  regs
  post regs
hook fn_f2fd50 f2fd50
  callers 12eea60-12eee66
  pre  regs
  post regs
hook fn_1136980 1136980
  callers 12ef300-12ef770
  pre  regs
  post regs
hook fn_f30e80 f30e80
  callers 12eb300-12ec605
  pre  regs
  post regs
hook fn_f2fce0 f2fce0
  callers 12eb300-12ec605
  pre  regs
  post regs
hook fn_f31080 f31080
  callers 12eb300-12ec605
  pre  regs
  post regs
hook fn_f31e30 f31e30
  callers 12eb300-12ec605
  pre  regs
  pre  stk    rsp 0x48
  pre  res    rdx 12
  pre  fac    r8 12
  post fac    @r8 12
hook fn_f3c540 f3c540
  callers 12ed550-12ed97f
  pre  regs
  post regs
  post cfg    rax 0x60
hook fn_f2f5e0 f2f5e0
  callers 12ed550-12ed97f
  pre  regs
  post regs
hook fn_1161fd0 1161fd0
  callers 12ed550-12ed97f
  pre  regs
  post regs
hook fn_1138620 1138620
  callers 12ed550-12ed97f 12efda0-12efe5f
  pre  regs
  post regs
hook fn_29e1050 29e1050
  callers 12e9c30-12e9dba
  pre  regs
  post regs
hook Input_AnalogAbove 29df9b0
  callers 12e9c30-12e9dba
  pre  regs
  post regs
hook fd_proc 119f3f0
  callers 12d3550-12d36ad
  pre  ret    rsp 8
  post proc   rax 0x4e8
hook GetHeroTraversalConfig 107e070
  callers 12d3550-12d36ad
  post regs
  post c1fe0  rax+0x1fe0 4
hook anim_instance 28b6720
  callers 12d3550-12d36ad 12efda0-12efe5f
  pre  ret    rsp 8
  post regs
  post inst   rax 0x20
  post ent3f4 rax+0x3f4 0x14
hook fd_msgset 3505730
  callers 12eb300-12ec605
  pre  regs
  pre  val    r8 16
hook fd_3678bf0 3678bf0
  callers 12eb300-12ec605
  pre  regs
hook fn_29bd7b0 29bd7b0
  callers 12d18a0-12d2d80
  pre  ret    rsp 8
  pre  regs
  post regs
hook fd_abilitylock 33cf2b0
  callers 12d18a0-12d2273
  pre  ret    rsp 8
  pre  regs
  post regs
hook State_TimeInPhase 3673d20
  callers 12df410-12df966 12dddb0-12ddf90
  pre  ret    rsp 8
  pre  regs
  post regs
hook macro_clear f1b620
  callers 12dc930-12dcd5a
  pre  ret    rsp 8
  pre  regs
hook HeroWeaponManager_vf25 115a910
  callers 12db620-12dc5df
  pre  ret    rsp 8
  pre  regs
  post regs
hook fn_115a8f0 115a8f0
  callers 12db620-12dc5df
  pre  ret    rsp 8
  pre  regs
  post regs
hook fn_29618e0 29618e0
  callers 12db620-12dc5df
  pre  ret    rsp 8
  pre  regs
hook fd_1089220 1089220
  callers 12d1740-12d17c8
  pre  ret    rsp 8
  pre  regs
  post regs
# HeroStateFall processor activation: HeroStateJump vf10 0x12dc8b0 with HeroStateJumpBase vf10 0x12dfad0 and
# HeroState_InitProcessor 0x119deb0 (port-state-fproc).
hook HeroStateJump_vf10 12dc8b0
  pre  regs
  pre  proc   rcx 0x4e8
  post proc   @rcx 0x4e8
  post mover  [[@rcx+0xf0]+0xf8] 0x780
hook GetHeroPointerCache f230a0
  callers 119deb0-119df3b
  pre  ret    rsp 8
  pre  regs
  post regs
  post mover  [rax+0xf8] 0x780
hook fn_29b9ef0 29b9ef0
  callers 119deb0-119df3b
  pre  ret    rsp 8
  pre  regs
  pre  desc   rdx 0x30
hook macro_set f1b350
  callers 12dfad0-12dfb12
  pre  ret    rsp 8
  pre  regs
# HeroStateJumpLocal::OnExit 0x12e8050 and HeroStateFallLocal::OnExit 0x12d2f60: direct callees.
hook fn_29ba530 29ba530
  callers 12e8050-12e82c8 12d2f60-12d3260
  pre ret rsp 8
  pre regs
  post regs
hook pb_comp 29bd860
  callers 12e8050-12e82c8 12d2f60-12d3260
  pre ret rsp 8
  post regs
hook pb_comp2 29bea20
  callers 12e8050-12e82c8 12d2f60-12d3260
  pre ret rsp 8
  post regs
hook fn_29ba570 29ba570
  callers 12e8050-12e82c8 12d2f60-12d3260
  pre ret rsp 8
  pre regs
  post regs
hook fn_29bd7b0 29bd7b0
  callers 12e8050-12e82c8
  pre regs
  pre h rcx 4
  post regs
  pre ret rsp 8
hook fn_3533ce0 3533ce0
  callers 12e8050-12e82c8
  pre regs
  pre ret rsp 8
hook fn_1164280 1164280
  callers 12e8050-12e82c8
  pre ret rsp 8
  pre regs
hook fn_1156bc0 1156bc0
  callers 12e8050-12e82c8
  pre ret rsp 8
  pre regs
hook fn_350c8e0 350c8e0
  callers 12e8050-12e82c8
  pre ret rsp 8
  pre regs
hook fn_1162e40 1162e40
  callers 12e8050-12e82c8
  pre ret rsp 8
  pre regs
hook fd_campitch 10616d0
  callers 12d2f60-12d3260
  pre ret rsp 8
  pre regs
  pre blk rdx 0x38
hook fd_abilitylock 33cf2b0
  callers 12d2f60-12d3260
  pre ret rsp 8
  pre regs
  post regs
hook fd_1089220 1089220
  callers 12d2f60-12d3260
  pre regs
  post regs
  pre ret rsp 8
hook fn_2a3eea0 2a3eea0
  callers 12d2f60-12d3260
  pre regs
  pre stk rsp+0x20 0x48
  pre ret rsp 8
  post regs
hook fn_2ffd240 2ffd240
  callers 12d2f60-12d3260
  pre regs
  pre m rdx 0x40
hook fn_2ffddb0 2ffddb0
  callers 12d2f60-12d3260
  pre regs
  pre v rdx 12
