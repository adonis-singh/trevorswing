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
hook pl_flight 13a4b10
  pre  regs
  pre  proc  rcx 0x540
  pre  xform [[rcx+0x10]] 64
  post proc  @rcx 0x540
hook hero_state_move 119e880
  pre  regs
  pre  disp  rdx 12
  pre  facing r8 12
hook tm_pointlaunch 111cb10
  pre  regs
  post regs
hook perch_target_get 10c0f10
  pre  regs
  post regs
  post rec   rax 0x140
