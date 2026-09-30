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
  post regs
  post drv    @rcx 0x730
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
# elements), collider update, attach transform, platform yaw, update message.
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
  post regs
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
hook HeroStateFallLocal_OnExit 12d2f60
  pre  regs
  pre  drv    rcx 0x3c0
  post drv    @rcx 0x3c0
# Direct callees of the functions above.
hook fn_1138d30 1138d30
  pre  regs
  post regs
hook fn_1468470 1468470
  pre  regs
  post regs
  post col    @rcx 0x250
hook fn_1466b70 1466b70
  pre  regs
  post regs
  post hit    @rdx 0x40
  post col    @rcx 0x250
hook fn_1339930 1339930
  pre  regs
  post regs
  post drv    @rcx 0x730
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
