# Swing: harness/hook/specs/swing.spec + re/specs/swing-physics-inputs.spec (docs/re/swing-physics.md).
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
# HeroStateSwingLocal::Physics(this, Vec3* outDisplacement, float dt /*xmm2*/): everything it reads.
hook swing_physics 1334640
  pre  regs
  pre  drv     rcx 0x730
  pre  time    img+0xc10e6e0 8
  pre  trk     [[rcx+0x128]+0x250]+0x370 0x3c8
  pre  swflag  img+0xb220200 1
  pre  swcfg0  [[[[rcx+0x128]+0x80]+0x48]+0x5f8] 0x10a0
  pre  swcfg1  [[[[rcx+0x128]+0x80]+0x48]+0x618] 0x10a0
  pre  mover   [[rcx+0x128]+0xf8] 0x460
  pre  plat    [rcx+0x128]+0x2f8 8
  post regs
  post disp    @rdx 12
  post drv     @rcx 0x730
  post vel     @rcx+0x598 12
# World queries made inside Physics (also called from elsewhere; match by frame and call order).
hook swing_floorpoint f0baa0
  pre  regs
  post regs
  post hit     @rdx 12
hook swing_groundheight 145eda0
  pre  regs
  post regs
# HeroCameraManager vf20 (+0xa0): camera value read by Swing_Steering 0x1331c40 (xmm0).
hook cam_vf20 10595b0
  post regs
