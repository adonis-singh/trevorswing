# Point launch: HeroStateZipToPointLaunch processor + driver (docs/re/pointlaunch.md).
# Driver HeroStateZipToPointLaunchLocal (0x3b0 bytes), processor HeroStateZipToPointLaunch (0x540 bytes).
hook pl_enter 13a5300
  pre  regs
  pre  drv   rcx 0x3b0
  pre  td    rdx 0x100
  post drv   @rcx 0x3b0
hook pl_motion 13ab400
  pre  regs
  pre  drv   rcx 0x3b0
  pre  xform [[rcx+0x10]] 64
  post drv   @rcx 0x3b0
hook pl_check 13a5ae0
  pre  drv   rcx 0x3b0
  pre  xform [[rcx+0x10]] 64
  post regs
  post drv   @rcx 0x3b0
# Obstacle adjust, called once per launch from CheckTransitions. At entry the caller's registers hold the
# launch inputs: rsi driver, rbx/rdi exit data lerp ends, r14 HeroPointLaunchConfig, rbp-0x6c momentum bumps.
hook pl_obstacle 13a9170
  pre  regs
  pre  drv   rcx 0x3b0
  pre  anim  rdx 4
  pre  vel   r8 12
  pre  g     r9 4
  pre  elo   rbx 0x58
  pre  ehi   rdi 0x58
  pre  plcfg r14 0xf8
  pre  bumps rbp-0x6c 12
  pre  flag  img+0x9e8329 1
  post anim  @rdx 4
  post vel   @r8 12
  post g     @r9 4
# Exit data set getters (only caller: CheckTransitions launch block). Post r12 = PointLaunchBoostPerk
# component (0 when absent).
hook pl_set_default 107c920
  post regs
  post set   rax 0x130
  post mom   [rax+0x118] 0x180
hook pl_set_3a5 107ddf0
  post regs
  post set   rax 0x130
  post mom   [rax+0x118] 0x180
hook pl_set_3a9 107d6a0
  post regs
  post set   rax 0x130
  post mom   [rax+0x118] 0x180
# Momentum = max(tracker+0x338, tracker+0x334).
hook pl_momentum f2f7b0
  pre  trk   rcx+0x334 8
  pre  ret   rsp 8
  post regs
# PointLaunchExitSpeedPerk data (+8 BaseSpeedBump, +0xc InputSpeedBump, +0x10 CapBump).
hook pl_speedperk 1585f90
  pre  ret   rsp 8
  post regs
  post perk  rax 0x18
hook hero_request_transition 119fac0
  pre  regs
  pre  data  r8 0x100
  pre  ret   rsp 8
  post regs
# Processor vf22 (shared by 4 classes): copies processor +0x1f4 (target transform) out.
hook pl_target 1398fd0
  pre  regs
  pre  proc  rcx 0x540
hook pl_window 13a0000
  pre  regs
  post regs
hook stick_world_dir 144e060
  pre  regs
  post dir   @rcx 12
  post mag   @r8 4
hook pl_speedsetup 139f910
  pre  regs
  pre  proc  rcx 0x540
  pre  xform [[rcx+0x10]] 64
  post proc  @rcx 0x540
# Intercept extra speed for a moving target (only caller: ZipSpeedSetup), xmm1 = speed.
hook pl_intercept 139e910
  pre  regs
  post regs
hook pl_flight 13a4b10
  pre  regs
  pre  proc  rcx 0x540
  pre  xform [[rcx+0x10]] 64
  post proc  @rcx 0x540
hook hero_state_move 119e880
  pre  regs
  pre  disp  rdx 12
  pre  facing r8 12
# TM_TransitionPointLaunch (HeroTransitionManager). tm: +0x6e0 hero matrix .. +0xa28 last frame; pt: perch
# targeting +0xf9c/+0xf9d/+0xfb0; inp: input slots (+0xba86, 0x34-byte slots from +0xba88); sm: state machine
# vtable (request at +0x50).
hook tm_pointlaunch 111cb10
  pre  regs
  pre  tm    rcx+0x6e0 0x350
  pre  trk   [[rcx+0x658]+0x250]+0x328 4
  pre  pt    [[rcx+0x658]+0x248]+0xf9c 0x18
  pre  inp   [[rcx+0x658]+0x128]+0xba80 0x320
  pre  o1c0  [rcx+0x658]+0x1c0 8
  pre  frame img+0xc10e708 4
  pre  smvt  [[rcx+0x50]] 0x60
  post regs
  post tm    @rcx+0x6e0 0x350
hook perch_target_get 10c0f10
  pre  regs
  post regs
  post rec   rax 0x140
hook perch_target_alt 1148210
  pre  ret   rsp 8
  post regs
  post rec   rax 0x140
# Called from TM after the entity lookup; TM rbp = rsp+0x108 here: [rbp] LedgePath component, [rbp+0x18] entity.
hook tm_gate 1139300
  pre  ret   rsp 8
  pre  ledge [rsp+0x108] 0x90
  pre  ent   [rsp+0x120] 0x10
  post regs
hook tm_btn 1048c50
  pre  ret   rsp 8
  pre  ledge [rsp+0x108] 0x90
  pre  ent   [rsp+0x120] 0x10
  post regs
# 0x1056720 (trigger, ~43 calls per frame) is only in the dev spec; the TM replay aborts if it needs it.
hook tm_perchdist 10c8d20
  pre  ret   rsp 8
  post regs
hook tm_sethandle2 13a0700
  pre  ret   rsp 8
  post h     @rcx+0x48 8
# ToLocal 0x3535fd0 is also hooked by anim.spec, so it uses that name.
hook anim_tolocal 3535fd0
  pre  ret    rsp 8
  pre  h      r8 8
  pre  pos    rdx 12
  post out    @rcx 12
hook ent_to_world 3536b80
  pre  ret   rsp 8
  pre  h     r8 8
  pre  loc   rdx 12
  post out   @rcx 12
hook cpl_anim f98130
  pre  ret   rsp 8
  post regs
hook cpl_f98530 f98530
  pre  ret   rsp 8
  post regs
hook cpl_f97f30 f97f30
  pre  ret   rsp 8
  post regs
  post h     @rdx 8
hook cpl_f98200 f98200
  pre  ret   rsp 8
  post regs
hook cpl_f98540 f98540
  pre  ret   rsp 8
  post regs
# PointLaunch transition data builders called from TM (TM rsp+0x48 = CustomPointLaunch component at rsp+0x50).
hook td_setpos 13a0dc0
  pre  ret   rsp 8
  pre  td    rcx 0x88
  post td    @rcx 0x88
hook td_anims 13a08d0
  pre  regs
  pre  cpl   rsp+0x50 8
  pre  td    rcx 0x88
  post td    @rcx 0x88
hook td_anim70 13a0740
  pre  regs
  pre  td    rcx 0x88
  post td    @rcx 0x88
