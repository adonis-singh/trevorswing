# Everything HeroStateSwingLocal::Physics (0x1334640) reads, for differential tests of a port.
# Field meanings: docs/re/swing-physics.md, docs/re/config.md. Load after boot.spec:
#   python3 harness/ctl.py load re/specs/swing-physics-inputs.spec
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
