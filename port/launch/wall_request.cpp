// HeroTransitionManager vf131 0x111e330: the ZipToWall request onto the targeting's wall target. docs/re/pointlaunch.md
// section 6b.
#include <cstdio>
#include <cstdlib>

#include "msm2/launch_wall.h"

namespace msm2::launch {

namespace {

uint8_t Bit(uint32_t v, int b) { return (v >> b) & 1; }

}  // namespace

ZipToWallTD WallTdInit() {
  ZipToWallTD td{};
  td.Base = TdInit();
  td.Base.Size = 0xb4;
  return td;
}

bool TransitionZipToWall(const TmFields& tm, uint32_t flags, WallTmQueries& q) {
  if (Bit(tm.F7c0, 28) || Bit(tm.F7c4, 10)) return false;
  const WallTargetEntry* e = q.WallTarget();
  if (!e) return false;
  if (!e->NoInput && !q.Ability13()) return false;
  const uint32_t action = q.Binding();
  const bool down = action && q.ActionDown(action);
  const bool press = e->Pressed ? q.Trigger(0x775e96e1) : q.Gate();
  if (!press && !down && !e->NoInput) return false;

  Vec3 ref = {0.0f, 0.0f, 0.0f};
  EntHandle line{};
  uint8_t lineAlways = 0;
  WallEntity we;
  if (q.TargetEntity(e->Handle, &we) && we.Comp) {
    if (we.UseForward) {
      const Vec3 f = {we.World.r[2].x, we.World.r[2].y, we.World.r[2].z};
      const Vec3& n = e->Normal;
      const float d = (f.x * n.x + f.y * n.y) + f.z * n.z;
      if (!(fabs_bits(d) >= 0.95f)) ref = Norm({f.x - d * n.x, f.y - d * n.y, f.z - d * n.z});
    }
    if (we.LineLive)
      line = we.Line;
    else
      lineAlways = we.LineAlways;
    if (we.Curve) {
      std::fprintf(stderr, "TransitionZipToWall: LedgePath curve target (vf132 0x111ea60) not ported\n");
      std::abort();
    }
  }

  const uint32_t id = q.HandleId(e->Handle);
  const uint32_t cur = q.ZipTargetId();
  if (cur == id) q.ZipTargetClear();
  const bool ceiling = -0.7f > e->Normal.y;
  ZipToWallTD td = WallTdInit();
  PointLaunchTD& b = td.Base;
  b.Entity = q.EntityOf(q.HandleId(e->Handle));
  b.Local = q.ToLocal(b.Entity, e->Pos);
  td.Normal = q.DirToLocal(b.Entity, e->Normal);
  td.Ref = q.DirToLocal(b.Entity, ref);
  uint8_t bits = Bit(flags, 12);
  bits = uint8_t(bits << 1) | Bit(flags, 11);
  bits = uint8_t(bits << 1) | Bit(flags, 1);
  bits = uint8_t(bits << 1) | Bit(tm.F7d0, 11);
  bits = uint8_t(bits << 1) | Bit(tm.F7d0, 19);
  bits = uint8_t(bits << 1) | Bit(tm.F7d0, 20);
  b.F80 = 0;
  b.F82 = uint8_t(bits << 1) | (b.F82 & 0x81);
  b.F83 = (b.F83 & 0xfe) | Bit(flags, 13);
  TdAnims(b, tm.Hero, false, true, q);
  TdAnim70(b, tm.Hero, true, q.Ledge(b.Entity), q);
  if (ceiling) b.Anim70 = 0x3255674c;
  b.Anim74 = ceiling ? 0x45f0577d : 0xba600e21;
  td.Line = line;
  td.LineAlways = lineAlways;
  const bool same = cur == id;
  b.F85 = (b.F85 & 0xfe) | uint8_t((b.F85 & 1) || same || e->Reuse);
  b.F85 = (b.F85 & 0xfd) | uint8_t((b.F85 & 2) || same ? 2 : 0);
  if (b.F82 & 0x60) {
    const Vec3 d = Norm({e->Pos.x - tm.Hero[3][0], e->Pos.y - tm.Hero[3][1], e->Pos.z - tm.Hero[3][2]});
    if (Atan2(d.y, Len2(d)) * FloatFromBits(0xc2652ee0) > 35.0f) b.F80 = 2;
  }
  if (!q.RequestWall(td)) return false;
  q.Consume(action ? action : 0x775e96e1);
  return true;
}

ZipToGroundTD GroundTdInit() {
  ZipToGroundTD td{};
  td.Base = TdInit();
  td.Base.Size = 0x8c;
  return td;
}

bool TransitionZipToFloor(const TmFields& tm, uint32_t flags, WallTmQueries& q) {
  if (Bit(tm.F7c0, 28) || Bit(tm.F7c4, 10)) return false;
  const PerchRecord* e = q.FloorTarget();
  const bool blocked = q.FloorBlocked();
  if (!e || blocked) return false;
  const float c = e->Normal.y;
  const bool floor = c > (e->F125 ? (Bit(flags, 11) ? 0.9f : 0.85f) : 0.71f);
  const bool ceiling = c < -0.8f;
  if (!floor && !e->F125) {
    q.SetZipSurface(0);
    return false;
  }
  if (!q.HeroInState()) q.SetZipSurface(ceiling ? 0x28 : floor ? 0x29 : 0x27);
  if (Bit(flags, 20)) return false;
  if (!(flags & 1) && !q.Gate()) return false;
  const bool w = floor && (q.FloorRegion(e->Target) || !e->F126);

  if (!floor || w) {
    ZipToWallTD td = WallTdInit();
    PointLaunchTD& b = td.Base;
    b.Entity = q.EntityOf(e->Id);
    b.Local = q.ToLocal(b.Entity, e->Target);
    td.Normal = q.DirToLocal(b.Entity, e->Normal);
    uint8_t bits = Bit(flags, 12);
    bits = uint8_t(bits << 1) | Bit(flags, 11);
    bits = uint8_t(bits << 1) | Bit(flags, 1);
    bits = uint8_t(bits << 1) | Bit(tm.F7d0, 11);
    bits = uint8_t(bits << 1) | (Bit(tm.F7d0, 19) | Bit(flags, 6));
    bits = uint8_t(bits << 1) | Bit(tm.F7d0, 20);
    b.F80 = 0;
    b.F82 = uint8_t(bits << 1) | (b.F82 & 0x81);
    b.F83 = (b.F83 & 0xfe) | Bit(flags, 13);
    TdAnims(b, tm.Hero, false, true, q);
    TdAnim70(b, tm.Hero, true, q.Ledge(b.Entity), q);
    if (ceiling) b.Anim70 = 0x3255674c;
    b.Anim74 = w ? 0xff52b934 : ceiling ? 0x45f0577d : 0xba600e21;
    if (q.RequestWall(td)) return true;
  }

  const bool alt = q.Character() == 0x3634a525;
  q.Sound(0xd69724b0);
  ZipToGroundTD td = GroundTdInit();
  PointLaunchTD& b = td.Base;
  b.Entity = q.EntityOf(e->Id);
  b.Local = q.ToLocal(b.Entity, e->Target);
  uint8_t bits = Bit(flags, 12);
  bits = uint8_t(bits << 1) | Bit(flags, 11);
  bits = uint8_t(bits << 1) | Bit(flags, 1);
  bits = uint8_t(bits << 1) | Bit(tm.F7d0, 11);
  bits = uint8_t(bits << 1) | Bit(tm.F7d0, 19);
  bits = uint8_t(bits << 1) | Bit(tm.F7d0, 20);
  b.F82 = uint8_t(bits << 1) | (b.F82 & 0x81);
  b.F83 = (b.F83 & 0xfe) | Bit(flags, 13);
  b.F84 = (b.F84 & 0x3f) | (alt ? 0x40 : 0x80);
  TdAnims(b, tm.Hero, false, true, q);
  TdAnim70(b, tm.Hero, true, q.Ledge(b.Entity), q);
  b.F80 = 0;
  td.Anim88 = alt ? 0xa3d840c8 : 0x8720d319;
  if (b.F82 & 0x60) {
    const Vec3 d = Norm({e->Target.x - tm.Hero[3][0], e->Target.y - tm.Hero[3][1], e->Target.z - tm.Hero[3][2]});
    if (NegElev(d) * FloatFromBits(0x42652ee0) > 35.0f) b.F80 = 2;
  }
  return q.RequestGround(td);
}

}  // namespace msm2::launch
