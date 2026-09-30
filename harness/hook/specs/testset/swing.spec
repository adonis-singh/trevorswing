# Swing: hero update and swing UpdateMotion. Physics and its world queries: swing-physics.spec.
# HeroLocal::UpdateA(this, float dt /*xmm1*/): one call per frame for the player.
hook hero_update f02130
  pre regs
  pre g_dt img+0xc10e6e8 8
  pre g_dt_raw img+0xc10e700 8
  pre xform [[rcx+0x10]] 64
# HeroStateSwingLocal::UpdateMotion(this, float dt /*xmm1*/): whole swing tick. The UpdateMotion oracle
# (tests/swing/motion_case.cpp) loads drv/xform/hchar/flag here, tracker, configs, mover, cache and actor from
# the nested swing_physics record, and replays the hooks below that are called inside this call.
hook swing_motion 133b2b0
  pre  regs
  pre  pos    rcx+0x404 12
  pre  vel    rcx+0x598 12
  pre  pivot  rcx+0x51c 12
  pre  attach rcx+0x510 12
  pre  len    rcx+0x590 4
  pre  dir    rcx+0x5bc 12
  pre  xform  [[rcx+0x10]] 64
  pre  drv    rcx 0x730
  # HeroCharacter (cache+0x50): +0xa0/+0xa8 input bits read by 0x133a500, +0x538.. read by Facing mode 2
  pre  hc_a0  [[rcx+0x128]+0x50]+0xa0 16
  pre  hc_538 [[rcx+0x128]+0x50]+0x538 0x78
  pre  g279a63 img+0xc279a63 1
  post pos    @rcx+0x404 12
  post vel    @rcx+0x598 12
  post pivot  @rcx+0x51c 12
  post len    @rcx+0x590 4
  post dir    @rcx+0x5bc 12
  post drv    @rcx 0x730
  post xform  [[@rcx+0x10]] 64
  post f110   [@rcx+0x110]+0xa54 1
# HeroStateSwing_RefreshAttach(processor, out): the processor before UpdateMotion changes it.
hook swing_refresh_attach 132a8c0
  pre  proc   rcx 0x2f0
# SwingCollider_Update(drv+0x140, dt): world probes; the oracle replays the collider bytes it leaves.
hook swing_collider 14684c0
  post col    @rcx 0x258
# 0x1007ee0(pos) -> volume object stored at drv+0x3c8 (address of the dump = rax).
hook swing_volume 1007ee0
  post ret    rax 1
# 0x1468b90(actor, &drv+0x71c, &drv+0x720): volume query.
hook swing_gravscale 1468b90
  post v71c   @rdx 4
# HeroCameraManager vf16: camera matrix (shared with zip.spec).
hook cam_matrix 1059030
  post m      @rdx 64
# StickWorldDirection(out, actor, float* mag, float* angle, ...) (shared with launch.spec and zip.spec).
hook stick_world_dir 144e060
  pre  regs
  post dir   @rcx 12
  post mag   @r8 4
  post ang   @r9 4
# Stick direction adjustments in 0x1333910 (results at rax / rdx).
hook swing_stickturn 1457950
  post ret    rax 12
hook swing_stickplat 145d140
  post ret    rax 12
hook swing_stickovr 145e9d0
  post ret    rax 1
  post dir    @rdx 12
hook swing_stickclamp 145f1f0
  post dir    @rdx 12
# GetGameSetting(settings, &id) -> xmm0 (shared with state-machine.spec).
hook GetGameSetting 3603c70
  pre  regs
  pre  key    rdx 4
  post regs
# Facing mode 1: HeroCharacter target-facing request 0x28c8f30(hchar, dir, params) -> al.
hook swing_facereq 28c8f30
  post ret    rax 1
  post dir    @rdx 12
# Camera turn input 0x1060cd0(camMgr, xmm1, xmm2) from 0x133b020 (stubbed; hooked so nested records are known).
hook swing_camturn 1060cd0
  post h      @rcx+0x1a8 4
# HeroStateSwing processor message handler (vf15), reached from UpdateMotion's HeroStateSwingAction post:
# the processor after UpdateMotion's changes and the message (field slots at +0x10 + 32*i, set flags at +0x410).
# The post record closes the call so the oracle skips records made inside the handler.
hook swing_msg 1328ec0
  pre  proc   rcx 0x2f0
  pre  msgf   rdx+0x10 0x400
  pre  msgm   rdx+0x410 0x28
  post ret    rax 1
# HeroStateSwingAction message descriptor (driver +0xf8), read once per swing: field hash table (keys at
# [+0x10], count +0x24, values [+0x18], stride +0x2c) and per-field bytes at +0x180/+0x1a0.
hook HeroStateSwingLocal_OnEnter 132f260
  pre  msgdesc [rcx+0xf8] 0x1c0
  pre  msgkeys [[rcx+0xf8]+0x10] 0x200
  pre  msgvals [[rcx+0xf8]+0x18] 0x800
