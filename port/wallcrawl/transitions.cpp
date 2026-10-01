// Wall crawl HTM transitions: Idle 0x1123360, Move 0x1123510, ToJump 0x1125ff0, ToFall 0x1126250, ToStand
// 0x11266f0, Corner 0x1124820, from the wall run 0x1123280.
#include "msm2/wallcrawl_transitions.h"

#include "util.h"

namespace msm2::wallcrawl {

using util::Abs;
using util::D;
using util::F;
using util::V;

namespace {

constexpr uint32_t kJump = 0xd69724b0, kZip = 0x5f911068;
const Vec3 kUp = {0.0f, 1.0f, 0.0f};

// The window HeroButtonCache_Pressed looks back over: time since TM +0xac8 while inside [+0xac8, +0xad0].
float ButtonWindow(const TransInput& in) {
  if (in.now >= in.fac8 && !(in.now > in.fad0)) return float(narrow(sd(in.now) - sd(in.fac8)));
  return F(0x3e4ccccd);
}

// f50 of the requests: the perch velocity along the actor's unscaled up (row 1 / +0x74; (0,1,0) without a
// transform). xy is the order of the first sum: true for (x + y), false for (y + x).
void PerchF50(float* f50, bool xy, TransCalls& c) {
  Vec3 v;
  if (!c.PerchVelocity(&v)) return;
  sf x = 0.0f, y = 1.0f, z = 0.0f;
  Mat4 m;
  Vec3 s;
  if (c.ActorXform(&m, &s)) {
    sf inv = 0.0f;
    if (s.y > 0.0f) inv = sf(1.0f) / s.y;
    y = inv * m.r[1].y, z = inv * m.r[1].z, x = inv * m.r[1].x;
  }
  *f50 = xy ? D(float(x), v.x, float(y), v.y, float(z), v.z) : D(float(y), v.y, float(x), v.x, float(z), v.z);
}

// D(d.x, r0, d.y, r1, d.z, r2) over the rows of m's 3x3.
Vec3 Rot(const Vec3& d, const Mat4& m) {
  const Vec3 r0 = V(m.r[0]), r1 = V(m.r[1]), r2 = V(m.r[2]);
  return {D(d.x, r0.x, d.y, r1.x, d.z, r2.x), D(d.x, r0.y, d.y, r1.y, d.z, r2.y), D(d.x, r0.z, d.y, r1.z, d.z, r2.z)};
}

// 0x13db530(&q, &pos, &dir, entity): position and direction in the entity's space.
void Fill(CrawlRequest& b, const Vec3& pos, const Vec3& dir, uint32_t ent, TransCalls& c) {
  Mat4 W;
  if (!c.EntityMatrix(ent, &W)) {
    b.point = pos;
    b.dir = dir;
    return;
  }
  const Mat4 I = InverseAffine(W);
  const Vec3 r0 = V(I.r[0]), r1 = V(I.r[1]), r2 = V(I.r[2]);
  const float dx = float(sf(pos.x) - W.r[3].x), dz = float(sf(pos.z) - W.r[3].z), dy = float(sf(pos.y) - W.r[3].y);
  b.point = {D(dy, r1.x, dx, r0.x, dz, r2.x), D(dy, r1.y, dx, r0.y, dz, r2.y), D(dy, r1.z, dx, r0.z, dz, r2.z)};
  b.dir = Rot(dir, I);
  b.entity = c.ResolveHandle(ent);
}

}  // namespace

bool Opposed(const Vec3& a, const Vec3& b) {
  float d = D(a.y, b.y, a.x, b.x, a.z, b.z);
  return d < 0.0f && Abs(d) >= F(0x3f59999a);
}

bool Across(const Vec3& a, const Vec3& b) {
  float d = D(a.y, b.y, a.x, b.x, a.z, b.z);
  float thr = 0.0f <= d ? F(0x3f400000) : F(0x3f59999a);
  return thr > Abs(d);
}

bool TransitionIdle(const TransInput& in, float rate, uint32_t entity, const Mat4* pose, uint32_t clip, bool any,
                    bool constrain, TransCalls& c) {
  if (!(F(0x3ca3d70a) > in.f7d4) && !pose && !any) return false;
  IdleTransRequest q{};
  q.r.pose = Mat4{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
  q.r.flags = uint8_t(constrain) << 2;
  q.r.clip = clip;
  q.r.rate = rate;
  q.entity = c.EntityHandle(entity);
  if (pose) {
    q.r.pose = *pose;
    q.r.flags |= 1;
  }
  PerchF50(&q.r.f50, true, c);
  return c.RequestIdle(q);
}

bool TransitionMove(const TransInput& in, bool force, TransCalls& c) {
  if (!force && F(0x3d23d70a) >= in.f7d8) return false;
  MoveRequest q{};
  q.flags = force ? 0x10 : 0;

  Fill(q.b, in.pos, in.f6f0, c.CrawlEntity(), c);

  float t50;
  if (!c.Tracker(&t50) || F(0x3e4ccccd) > t50) {
    const Vec3 P = c.PlatformUp();
    Mat4 A = Mat4{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
    Vec3 sc;
    c.ActorXform(&A, &sc);
    const Vec3 U = c.MoverUp();
    const float d = D(P.y, U.y, P.x, U.x, P.z, U.z);
    Vec3 ref;
    if (Abs(d) >= F(0x3f733333)) {
      ref = V(A.r[0]);
    } else {
      ref = {float(sf(U.y) * P.z - sf(U.z) * P.y), float(sf(U.z) * P.x - sf(U.x) * P.z),
             float(sf(U.x) * P.y - sf(U.y) * P.x)};
    }
    const Vec3 s = {float(sf(ref.y) * U.z - sf(U.y) * ref.z), float(sf(U.x) * ref.z - sf(U.z) * ref.x),
                    float(sf(U.y) * ref.x - sf(ref.y) * U.x)};
    Vec3 side = s;
    const sf m = fmax_sse(fmax_sse(sf(Abs(s.z)), sf(Abs(s.y))), sf(Abs(s.x)));
    if (m > 0.0f) {
      const sf inv = sf(1.0f) / m;
      const sf a = inv * s.y, b = inv * s.z, cx = inv * s.x;
      const sf il = sf(1.0f) / SqrtSS((a * a + cx * cx) + b * b);
      side = {float(il * cx), float(il * a), float(il * b)};
    }
    const Mat3 B = BasisFromDirY(U, side);

    const float thr = 0.0f <= d ? F(0x3e800000) : F(0x3f59999a);
    Vec3 dir;
    if (Abs(d) >= thr) {
      Vec3 c2;
      if (!c.CameraRow2(&c2)) c2 = {0.0f, 0.0f, 1.0f};
      bool flip = false;
      if (D(c2.x, P.x, c2.y, P.y, c2.z, P.z) > 0.0f)
        flip = !(D(B.r[1].y, c2.y, B.r[1].x, c2.x, B.r[1].z, c2.z) >= F(0xbf000000));
      Vec3 up = 0.0f <= d ? B.r[1] : Vec3{-B.r[1].x, -B.r[1].y, -B.r[1].z};
      if (flip) up = B.r[1];
      dir = c.Stick(up);
    } else {
      dir = c.CameraSteer(B, in.f7e0);
    }

    if (c.TrackerReady()) {
      float mag = in.f7d8, ang = in.f7e0;
      Vec3 t = dir;
      if (c.TrackerSteer(in.pos, &t, &mag, c.Mover2f8(), &ang)) {
        if (!(mag > F(0x3d23d70a))) return false;
        dir = t;
      }
    }

    if (!force) {
      const float c50 = Cos(F(0x3f5f66f3)), c135 = Cos(F(0x4016cbe4));
      const Mat4 M = c.ActorMatrix();
      const float f = D(dir.x, M.r[2].x, dir.y, M.r[2].y, dir.z, M.r[2].z);
      const float sd0 = D(dir.x, M.r[0].x, dir.y, M.r[0].y, dir.z, M.r[0].z);
      if (!(f >= c135))
        q.flags |= sd0 >= 0.0f ? 1 : 2;
      else if (!(f >= c50))
        q.flags |= sd0 >= 0.0f ? 4 : 8;
    }
  }

  PerchF50(&q.b.f50, false, c);
  return c.RequestMove(q);
}

bool TransitionToJump(const TransInput& in, bool force, bool jump, TransCalls& c) {
  const float win = ButtonWindow(in);
  const bool j = jump || c.Pressed(kJump, win);
  const bool z = (in.f802 & 1) && c.Pressed(kZip, win);
  if (!force) {
    float f160;
    if (c.BodyProc(&f160) && !(0.0f >= f160)) return false;
    if (Opposed(in.f6f0, kUp)) return false;
    if (in.f7c0 & 0x20) return false;
    if (!z && !j) return false;
    if (!Across(in.f6f0, kUp)) return false;
  }
  if (!c.RequestToJump(c.EntityHandle(c.CrawlEntity()))) return false;
  if (j && !c.SsmE38()) c.Consume(kJump);
  if (z && !c.SsmE38()) c.Consume(kZip);
  return true;
}

bool TransitionToFall(const TransInput& in, bool force, bool noGate, bool any, TransCalls& c) {
  const bool swing = (in.f7d0 >> 18) & 1;
  const bool perch = in.f7d0 & 0x50000;
  bool go = force || (F(0xbd8f5c29) > c.MoverF6dc() && !perch);
  const float win = ButtonWindow(in);
  if (c.GroundProc()) go |= c.NoCrawlVolume(in.pos, c.MoverNormal());
  float f160;
  const bool body = c.BodyProc(&f160);
  if (!noGate) {
    if (!go && body && !(0.0f >= f160)) return false;
    go |= any;
    if (swing || Opposed(in.f6f0, kUp) || !(in.f802 & 1)) go |= c.Pressed(kZip, win);
    const bool jumped = !perch && Opposed(in.f6f0, kUp) && c.Pressed(kJump, win);
    if (!jumped && !go) return false;
  } else if (!go) {
    return false;
  }

  if (swing) {
    if (!c.SwingJump(c.HeroGravity())) return false;
    c.Consume(kZip);
    c.Consume(kJump);
    return true;
  }
  if (perch) {
    CrawlEnterRequest q{};
    q.f58 = -1.0f;
    Vec3 N = in.f700;
    c.PerchNormal(&N);
    q.point = c.EntityPoint(0, in.pos);
    q.normal = c.EntityDir(0, N);
    q.type = 3;
    q.zip = 1;
    if (!c.RequestEnter(q)) return false;
    if (!c.SsmE38()) c.Consume(kZip);
    return true;
  }
  if (!c.RequestToFall(c.EntityHandle(c.CrawlEntity()))) return false;
  if (!c.SsmE38()) c.Consume(kZip);
  if (!c.SsmE38()) c.Consume(kJump);
  return true;
}

bool TransitionToStand(const TransInput& in, const Vec3& dir, TransCalls& c) {
  if (in.f7ff & 0x40) return false;
  const float e = F(0x38d1b717);
  const Vec3 d = Abs(dir.x) > e || Abs(dir.y) > e || Abs(dir.z) > e ? dir : in.f700;
  uint32_t sel = 0xffffffffu;
  float best = -1.0f;
  for (uint32_t id : {0u, 1u, 7u}) {
    const CornerRecord& r = c.Corner(id);
    if (!r.sameSide || F(0x3f400000) > r.clearance[0]) continue;
    const float s = D(r.dir.x, d.x, r.dir.y, d.y, r.dir.z, d.z);
    if (!(r.normal.y > 0.0f) || Across(r.normal, kUp) || !(s > best)) continue;
    sel = id;
    best = s;
  }
  if (sel == 0xffffffffu) return false;
  const CornerRecord& r = c.Corner(sel);
  if (!(float(sf(F(0x3f400000)) + F(0x3ecccccd)) >= r.dist)) return false;
  if (float(sf(c.CornerMaxDeg()) * F(0x3c8efa35)) >= r.angle) return false;
  if (!((r.flags >> 2) & 1)) return false;
  const Vec3 n = r.sameSide ? Vec3{-r.normal.x, -r.normal.y, -r.normal.z} : r.normal;
  const Vec3 h = c.CornerUp();
  const sf k = D(n.x, h.x, n.y, h.y, h.z, n.z);
  const sf py = sf(n.y) - k * h.y, px = sf(n.x) - sf(h.x) * k, pz = sf(n.z) - sf(h.z) * k;
  Vec3 p = {float(px), float(py), float(pz)};
  const sf m = fmax_sse(fmax_sse(sf(Abs(p.z)), sf(Abs(p.y))), sf(Abs(p.x)));
  if (m > 0.0f) {
    const sf inv = sf(1.0f) / m;
    const sf y = py * inv, z = pz * inv, x = px * inv;
    const sf il = sf(1.0f) / SqrtSS((y * y + x * x) + z * z);
    p = {float(il * x), float(il * y), float(il * z)};
  }
  if (AngleBetween(d, p) > F(0x3f490fdb)) return false;
  const Vec3 pt = c.EntityPoint(r.entity, r.point);
  return c.RequestToStand(c.EntityHandle(r.entity), pt);
}

bool TransitionCorner(const TransInput& in, const Vec3& dir, TransCalls& c) {
  if (c.Tm568()) return true;
  const float e = F(0x38d1b717);
  const Vec3 d = Abs(dir.x) > e || Abs(dir.y) > e || Abs(dir.z) > e ? dir : in.f700;
  uint32_t sel = 0xffffffffu;
  bool across = false;
  float best = -1.0f;
  for (uint32_t id : {0u, 1u, 7u}) {
    const CornerRecord& r = c.Corner(id);
    if (!r.valid) continue;
    bool top = false;
    if (!r.sameSide && !Across(r.normal2, kUp) && r.normal2.y > 0.0f && !c.CornerVolume(r.point))
      top = true;
    else if (!((r.flags >> 9) & 1))
      continue;
    if (!r.roomToStand && (!top || 0.0f >= r.clearance[0])) continue;
    const float s = D(r.dir.x, d.x, r.dir.y, d.y, r.dir.z, d.z);
    if (!(s > best)) continue;
    sel = id;
    across = top;
    best = s;
  }
  if (sel == 0xffffffffu) return false;
  const CornerRecord& r = c.Corner(sel);
  if (!(float(sf(F(0x3f400000)) + F(0x3ecccccd)) >= r.dist)) return false;
  if (float(sf(c.CornerMaxDeg()) * F(0x3c8efa35)) >= r.angle) return false;
  const Vec3 n = r.sameSide ? Vec3{-r.normal.x, -r.normal.y, -r.normal.z} : r.normal;
  const Vec3 h = c.CornerUp();
  const sf k = D(n.x, h.x, n.y, h.y, h.z, n.z);
  const sf py = sf(n.y) - k * h.y, px = sf(n.x) - sf(h.x) * k, pz = sf(n.z) - sf(h.z) * k;
  Vec3 p = {float(px), float(py), float(pz)};
  const sf m = fmax_sse(fmax_sse(sf(Abs(p.z)), sf(Abs(p.y))), sf(Abs(p.x)));
  if (m > 0.0f) {
    const sf inv = sf(1.0f) / m;
    const sf y = inv * py, z = inv * pz, x = inv * px;
    const sf il = sf(1.0f) / SqrtSS((y * y + x * x) + z * z);
    p = {float(il * x), float(il * y), float(il * z)};
  }
  if (AngleBetween(d, p) > F(0x3f490fdb)) return false;
  Vec3 N0 = r.normal, N1 = r.walkNormal;
  if (across) {
    N0 = N1 = r.normal2;
    if (c.PromptBusy()) return false;
  }
  Vec3 P0 = r.point, P1 = r.walkPoint, P2 = r.last[0];
  bool moving = false;
  const uint32_t ent = c.EdgeEntity(r.entity, &moving);
  if (moving) {
    N0 = c.MovingDir(P0, N0);
    P0 = c.MovingPoint(P0);
    N1 = c.MovingDir(P1, N1);
    P1 = c.MovingPoint(P1);
    P2 = c.MovingPoint(P2);
  }
  CrawlRequest b{};
  Fill(b, in.pos, in.f6f0, ent, c);
  CornerData q{};
  q.entity = b.entity;
  q.dir = b.dir;
  q.pos = b.point;
  q.point = c.EntityPoint(b.entity, P0);
  q.normal = c.EntityDir(b.entity, N0);
  q.walkPoint = c.EntityPoint(b.entity, P1);
  q.walkNormal = c.EntityDir(b.entity, N1);
  q.last = c.EntityPoint(b.entity, P2);
  q.inside = r.sameSide != 0;
  q.turn = !(in.f7ff & 0x40);
  return c.RequestCorner(q);
}

bool TransitionFromWallRun(const TransInput& in, const Vec3& point, const Vec3& normal, uint32_t entity,
                           const Vec3& dir, TransCalls& c) {
  if ((in.f7c0 >> 30) & 1) return false;
  if (c.NoCrawlVolumeAt(point)) return false;
  if (c.ShaftLane(in.pos)) return false;
  CrawlRequest b{};
  Fill(b, point, normal, entity, c);
  FromWallRunData q{b.entity, b.dir, b.point, dir};
  Mat4 W;
  if (c.HandleMatrix(b.entity, &W)) q.dir = Rot(dir, InverseAffine(W));
  return c.RequestFromWallRun(q);
}

}  // namespace msm2::wallcrawl
