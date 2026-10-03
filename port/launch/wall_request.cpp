// HeroTransitionManager vf131 0x111e330: the ZipToWall request onto the targeting's wall target. docs/re/pointlaunch.md
// section 6b.
#include "msm2/launch_wall.h"

namespace msm2::launch {

namespace {

uint8_t Bit(uint32_t v, int b) { return (v >> b) & 1; }
Vec3 CrawlWorldTangent(const ledge::CurveXform& path, float t);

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
      float t = 0.0f;
      ledge::ClosestSplineWorld(*we.CurvePath, e->Pos, &t, nullptr, 8);
      return q.CurveCrawl(tm, flags, *e, we, CrawlWorldTangent(*we.CurvePath, t));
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

// Shape membership 0x2df8f30. Scale the inverse rows before applying the point, as the exe does.
bool CrawlRegionContains(const CrawlRegion& r, const Vec3& point, float height) {
  const Mat4 inv = InverseRigid(r.World);
  const Vec3 s = {1.0f / r.Half.x, 1.0f / r.Half.y, 1.0f / r.Half.z};
  const auto local = [&](int k, float scale) {
    const float* m = reinterpret_cast<const float*>(&inv);
    return (scale * m[12 + k] + point.z * (scale * m[8 + k])) +
           (point.x * (scale * m[k]) + point.y * (scale * m[4 + k]));
  };
  const Vec3 p = {local(0, s.x), local(1, s.y), local(2, s.z)};
  switch (r.Shape) {
    case 1: {
      const auto fits = [](float x) {
        const float clamp = fmin_sse(fmax_sse(x, -1.0f), 1.0f);
        // vucomiss/jne treats unordered as equal in the original box branch.
        return !(clamp < x || clamp > x);
      };
      return fits(p.x) && fits(p.y) && fits(p.z);
    }
    case 2: return !((p.y * p.y + p.x * p.x) + p.z * p.z >= 1.0f);  // setb: unordered passes
    case 3:
      return !(p.z * p.z + p.x * p.x > 1.0f) && p.y >= -1.0f && !(p.y > 1.0f);
    case 4: {
      const float y = (p.y - fmin_sse(fmax_sse(float(FlipSign(height)), p.y), height)) / (1.0f - height);
      return !((p.x * p.x + y * y) + p.z * p.z > 1.0f);
    }
    default: return false;
  }
}

bool CrawlSplineUp(const CrawlSplineTarget& target, const Vec3& point, Vec3* up, SplineCrawlQueries& q) {
  const Vec3 p = target.Path ? ledge::ClosestSplineWorld(*target.Path, point, nullptr, nullptr, 8) : point;
  const CrawlRegion* region = q.CrawlUpRegion(target.Region);
  if (!region || !CrawlRegionContains(*region, p, 0.5f)) return false;
  *up = {region->World.r[1].x, region->World.r[1].y, region->World.r[1].z};
  return true;
}

namespace {

Vec3 CrawlPlaneDirection(const Vec3& v, const Vec3& axis) {
  const float dot = (v.x * axis.x + v.y * axis.y) + v.z * axis.z;
  return Norm({v.x - dot * axis.x, v.y - dot * axis.y, v.z - dot * axis.z});
}

Vec3 CrawlWorldTangent(const ledge::CurveXform& path, float t) {
  const Vec3 d = ledge::Tangent(path.curve, t);
  const Mat4& m = path.m;
  return {(d.y * m.r[1].x + d.x * m.r[0].x) + d.z * m.r[2].x,
          (d.y * m.r[1].y + d.x * m.r[0].y) + d.z * m.r[2].y,
          (d.y * m.r[1].z + d.x * m.r[0].z) + d.z * m.r[2].z};
}

struct CrawlRayLifetime {
  SplineCrawlQueries& q;
  explicit CrawlRayLifetime(SplineCrawlQueries& queries) : q(queries) { q.CrawlRayBegin(); }
  ~CrawlRayLifetime() { q.CrawlRayEnd(); }
};

}  // namespace

bool TransitionZipToSplineCrawl(const TmFields& tm, uint32_t flags, const EntHandle& actor,
                                const Vec3& point, const Vec3& axis, bool nearCurve,
                                const WallEntity* markup, SplineCrawlQueries& q) {
  const CrawlSplineTarget* target = q.CrawlSpline(actor);
  if (!target) return false;
  CrawlRayLifetime ray(q);
  Vec3 up = {0.0f, 1.0f, 0.0f}, hit;
  Vec3 direction;
  if (CrawlSplineUp(*target, point, &up, q)) {
    direction = CrawlPlaneDirection(up, axis);
    if (!q.CrawlRay(point + direction * 0.5f, point - direction * target->Radius, &hit)) return false;
  } else if (nearCurve) {
    if (!target->Path) return false;
    const Vec3 p = ledge::ClosestSplineWorld(*target->Path, point, nullptr, nullptr, 8);
    const Vec3 radial = target->Invert ? point - p : p - point;
    const Vec3 d = CrawlPlaneDirection(radial, axis);
    if (!q.CrawlRay(point - d * 0.5f, point + d * 0.5f, &hit)) return false;
    direction = -d;
  } else {
    direction = CrawlPlaneDirection(tm.Eye - point, axis);
    if (!q.CrawlRay(point + direction * 0.5f, point - direction * target->Radius, &hit)) return false;
  }

  const bool ceiling = !(direction.y >= -0.8f);  // setb includes unordered
  const bool floor = direction.y > 0.71f;
  ZipToWallTD td = WallTdInit();
  PointLaunchTD& b = td.Base;
  b.Entity = q.EntityOf(target->Id);
  b.Local = q.ToLocal(b.Entity, hit);
  td.Normal = q.DirToLocal(b.Entity, direction);
  uint8_t bits = Bit(flags, 12);
  bits = uint8_t(bits << 1) | Bit(flags, 11);
  bits = uint8_t(bits << 1) | Bit(flags, 1);
  bits = uint8_t(bits << 1) | Bit(tm.F7d0, 11);
  bits = uint8_t(bits << 1) | Bit(tm.F7d0, 19);
  bits = uint8_t(bits << 1) | Bit(tm.F7d0, 20);
  b.F82 = uint8_t(bits << 1) | (b.F82 & 0x81);
  b.F83 = (b.F83 & 0xfe) | Bit(flags, 13);
  b.F80 = 2;
  TdAnims(b, tm.Hero, false, true, q);
  TdAnim70(b, tm.Hero, true, q.Ledge(b.Entity), q);
  if (b.F82 & 0x20) {
    if (!(tm.Hero[1][1] >= -0.7f)) {
      b.Anim6c = 0xa164811e;
      b.Anim68 = 0xe07f6bab;
      b.Anim60 = 0;
    } else if (!(tm.Hero[1][1] >= 0.7f)) {
      const float dot = (direction.y * tm.Hero[1][1] + direction.x * tm.Hero[1][0]) +
                        direction.z * tm.Hero[1][2];
      if (dot > 0.85f) {
        b.Anim6c = 0x7288f63b;
        b.Anim68 = 0xe07f6bab;
        b.Anim60 = 0;
      }
    }
  }
  if (ceiling) b.Anim70 = 0x3255674c;
  b.Anim74 = floor ? 0xff52b934 : ceiling ? 0x45f0577d : 0xba600e21;
  td.Surface = target->Surface;
  uint32_t reference = target->Reference;
  if (markup) {
    td.Line = q.CrawlLine(*markup);
    td.LineAlways = markup->LineAlways;
    if (markup->UseForward) {
      const Vec4& f = markup->World.r[2];
      const float dot = (f.y * axis.y + f.x * axis.x) + f.z * axis.z;
      if (dot > 0.5f) reference = 1;
      else if (!(dot >= -0.5f)) reference = 2;
    }
    if (q.ZipTargetId() == markup->Id) {
      b.F85 |= 3;
      q.ZipTargetClear();
    }
  }
  if (reference == 1) td.Ref = q.DirToLocal(b.Entity, axis);
  else if (reference == 2) td.Ref = q.DirToLocal(b.Entity, -axis);
  else if (reference == 3 && target->Path) {
    float t = 0.0f;
    ledge::ClosestSplineWorld(*target->Path, point, &t, nullptr, 8);
    Vec3 tangent = CrawlWorldTangent(*target->Path, t);
    if (t >= 0.5f) tangent = -tangent;
    td.Ref = q.DirToLocal(b.Entity, tangent);
  }
  return q.RequestWall(td);
}

}  // namespace msm2::launch
