# HeroStateSwingLocal::Physics (0x1334640) and the world queries it makes: everything the port's
# Swing_Physics test (tests/swing/) loads as pre state, replays as query results and compares as output.
# Field meanings: docs/re/swing-physics.md, docs/re/config.md.
#
# Physics(this, Vec3* outDisplacement, float dt /*xmm2*/)
hook swing_physics 1334640
  pre  regs
  pre  drv     rcx 0x730
  # g_now (f64). TimeInState = (float)(((g_now - actor+0x98) * (double)actor+0x90 + actor+0xa0) - drv+0xe0)
  pre  time    img+0xc10e6e0 8
  pre  actor   [rcx+0x10] 0xb0
  pre  actorxf [[rcx+0x10]] 64
  # HeroPointerCache: +0x80 player, +0xf8 MoverStandard, +0x108 HeroCameraManager, +0x250 tracker, +0x2f8 platforms
  pre  cache   [rcx+0x128] 0x300
  pre  trk     [[rcx+0x128]+0x250] 0x780
  # 0x107dd00: HeroSwingConfig = [[player+0x48] + (byte img+0xb220200 ? 0x618 : 0x5f8)]
  pre  swflag  img+0xb220200 1
  pre  swcfg0  [[[[rcx+0x128]+0x80]+0x48]+0x5f8] 0x10a0
  pre  swcfg1  [[[[rcx+0x128]+0x80]+0x48]+0x618] 0x10a0
  pre  mover   [[rcx+0x128]+0xf8] 0x460
  pre  plat    [rcx+0x128]+0x2f8 8
  # camera hint written after the loop (HeroCameraManager +0x14c..+0x158)
  pre  camhint [[rcx+0x128]+0x108]+0x14c 16
  post regs
  post disp    @rdx 12
  post drv     @rcx 0x730
  post camhint [[@rcx+0x128]+0x108]+0x14c 16
  post trk76c  [[@rcx+0x128]+0x250]+0x76c 4
# World queries made inside Physics (match to the enclosing Physics call by frame, thread and order).
# 0xf0baa0(&A, Vec3* hit, 1, actor) -> bool: floor point under the attach point
hook swing_floorpoint f0baa0
  pre  regs
  post regs
  post hit     @rdx 12
# 0x145eda0(&A) -> float: ground height (-1e30 none)
hook swing_groundheight 145eda0
  pre  regs
  pre  pos     rcx 12
  post regs
# 0x145d7f0(platforms, Vec3* out, &P0, &V): moving-platform velocity at P0
hook swing_platvel 145d7f0
  pre  regs
  post regs
  post out     @rcx 12
# 0x145e2e0(platforms, Vec3* out, &P0, &disp): platform-relative displacement
hook swing_platdisp 145e2e0
  pre  regs
  post regs
  post out     @rcx 12
# HeroCameraManager vf20 (+0xa0): camera value read by Swing_Steering 0x1331c40 (xmm0).
hook cam_vf20 10595b0
  post regs
