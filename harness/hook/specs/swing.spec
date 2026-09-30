# Hero frame and swing state (targets from docs/re/hooks-for-recorder.md). Load at runtime:
#   python3 harness/ctl.py load harness/hook/specs/swing.spec
# HeroLocal::UpdateA(this, float dt /*xmm1*/): one call per frame for the player.
hook hero_update f02130
  pre regs
  pre g_dt img+0xc10e6e8 8
  pre g_dt_raw img+0xc10e700 8
  pre xform [[rcx+0x10]] 64
# HeroStateSwingLocal::UpdateMotion(this, float dt /*xmm1*/): whole swing tick.
hook swing_motion 133b2b0
  pre  regs
  pre  pos    rcx+0x404 12
  pre  vel    rcx+0x598 12
  pre  pivot  rcx+0x51c 12
  pre  attach rcx+0x510 12
  pre  len    rcx+0x590 4
  pre  dir    rcx+0x5bc 12
  pre  xform  [[rcx+0x10]] 64
  post pos    @rcx+0x404 12
  post vel    @rcx+0x598 12
  post pivot  @rcx+0x51c 12
  post len    @rcx+0x590 4
  post dir    @rcx+0x5bc 12
# HeroStateSwingLocal::Physics(this, Vec3* outDisplacement, float dt /*xmm2*/)
hook swing_physics 1334640
  pre  regs
  post disp   @rdx 12
  post vel    @rcx+0x598 12
