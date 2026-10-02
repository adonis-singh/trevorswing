// HeroStateWallRunRangedEntry: TransitionWallRunLedge 0x112a1f0 with the request ctor 0x1346db0 and fill 0x1347960,
// OnEnter 0x1346820 with the setup 0x1346fb0, OnExit 0x1346b90, the frames 0x1347230 / 0x1347690 / 0x13473d0, the
// motion 0x1347ac0, the web lines 0x1347f40 and their events 0x1347190 / 0x13471c0, the batches 0x1346c10 /
// 0x1346d30, done 0x13471e0; HeroStateWallRunRangedEntryLocal: OnEnter 0x1348100, CheckTransitions 0x13481a0,
// OnExit 0x1348260, the batch 0x1348300. Every product and sum is in the original's instruction order.
#include <cstring>

#include "msm2/wallrun.h"
#include "msm2/wallrun_base.h"
#include "msm2/wallrun_rangedentry.h"

namespace msm2::wallrun {

namespace {

float F(uint32_t bits) { return __builtin_bit_cast(float, bits); }

bool Run(uint8_t batch_flags) { return !(batch_flags & 2) && (batch_flags & 1); }

Vec3 Negated(const Vec3& v) { return {float(-sf(v.x)), float(-sf(v.y)), float(-sf(v.z))}; }

// sqrt((y^2 + x^2) + z^2) of v / m times m, m its largest |component|; 0 unless m > 0.
sf Length(const Vec3& v) {
  const sf x = v.x, y = v.y, z = v.z;
  const sf m = fmax_sse(fmax_sse(fabs_bits(z), fabs_bits(y)), fabs_bits(x));
  const sf inv = sf(1.0f) / m;
  const sf a = inv * x, b = inv * y, c = inv * z;
  const sf l = sqrt_ss((b * b + a * a) + c * c) * m;
  return sf(0.0f) < m ? l : sf(0.0f);
}

// One component of the point l through m: (z r2 + x r0) + (y r1 + t), or (x r0 + y r1) + (z r2 + t) with xy.
sf PointComp(const Mat4& m, int j, const Vec3& l, bool xy) {
  const sf x = sf(l.x) * (&m.r[0].x)[j], y = sf(l.y) * (&m.r[1].x)[j], z = sf(l.z) * (&m.r[2].x)[j];
  const sf t = (&m.r[3].x)[j];
  return xy ? (x + y) + (z + t) : (z + x) + (y + t);
}

// One component of (w - t) through the rows of m: kXY-style sums of the differences.
Vec3 FromWorld(const Mat4& to_world, const Mat4& to_local, const Vec3& w, MulOrder ox, MulOrder oy, MulOrder oz) {
  const Vec3 d = {float(sf(w.x) - to_world.r[3].x), float(sf(w.y) - to_world.r[3].y),
                  float(sf(w.z) - to_world.r[3].z)};
  return MulDir(to_local, d, ox, oy, oz);
}

}  // namespace

WallRunRangedEntryData NewRangedEntryData(uint32_t type_id) {
  WallRunRangedEntryData q;
  std::memset(&q, 0, sizeof q);
  q.type = type_id;
  q.size = 0x50;
  return q;
}

bool TransitionWallRunLedge(const ledge::Entry& e, float radius, float height, bool b4, uint32_t type_id,
                            WallRunLedgeTransitionCalls& c) {
  if (c.Blocked()) return false;
  const Vec3 H = c.Hero();
  const Vec3& p = e.point;
  const Vec3& n = e.side;
  const sf r = radius;
  const sf ex = sf(n.x) * r + p.x, ey = sf(p.y) + sf(n.y) * r, ez = sf(p.z) + sf(n.z) * r;
  const sf dx = ex - H.x, dy = ey - H.y, dz = ez - H.z;
  const sf dot = (dx * n.x + sf(n.y) * dy) + sf(n.z) * dz;
  const bool above = dot > sf(0.0f);
  const sf cr = r * F(0x3f4ccccd);
  Vec3 from = {H.x, float(sf(H.y) + height), H.z};
  if (above) {
    const Vec3 to = {float(ex), from.y, float(ez)};
    if (c.Sweep(from, to, float(cr))) return false;
    from = to;
  }
  const sf k = r + F(0x3dcccccd);
  const Vec3 q1 = {float(sf(n.x) * k + p.x), float((sf(p.y) + F(0x3fa00000)) + sf(n.y) * k),
                   float(sf(p.z) + sf(n.z) * k)};
  if (c.Sweep(from, q1, float(cr))) return false;
  from = q1;
  Vec3 q2 = {float(sf(q1.x) + sf(n.x) * F(0xc0000000)), float(sf(q1.y) - F(0x40000000) * sf(n.y)),
             float(sf(q1.z) - F(0x40000000) * sf(n.z))};
  int hit = c.Sweep(from, q2, float(cr));
  if (!hit || !(c.HitFlags(hit) & 0x80)) return false;
  from.y = float(sf(1.0f) + from.y);
  q2.y = float(sf(1.0f) + q2.y);
  hit = c.Sweep(from, q2, float(cr));
  if (!hit || !(c.HitFlags(hit) & 0x80)) return false;

  const uint32_t handle = c.LedgeHandle(e.handle);
  const Vec3 point = {p.x, float(sf(p.y) + sf(1.0f)), p.z};
  WallRunRangedEntryData q = NewRangedEntryData(type_id);
  q.wall_ref = c.WallRef(handle);
  q.point = c.ToEntityPoint(point, handle);
  q.normal = c.ToEntity(n, handle);
  q.b4 = b4;
  bool high = false;
  if (!(dy >= sf(3.5f))) {
    if (!(dot >= sf(0.25f))) {
      WallRunReentry w{};
      w.point = point;
      w.normal = n;
      w.handle = handle;
      w.vel_dir = {0.0f, 1.0f, 0.0f};
      w.speed = w.min_speed = -1.0f;
      w.anim_start = 1;
      w.f2f0 = c.TmF7d0Bit12();
      w.reverse = b4;
      if (c.RequestWallRun(w)) {
        c.WallRunTaken();
        return true;
      }
    }
  } else {
    high = dy > sf(4.5f);
  }
  if (high) {
    q.anim1 = above ? 0x9da1dc90u : 0xdb5548c5u;
    q.anim2 = above ? 0x61e406e3u : 0x99bf0666u;
  } else {
    q.anim1 = above ? 0xd541d2f4u : 0x93b546a1u;
    q.anim2 = above ? 0x31299750u : 0xc97297d5u;
  }
  return c.Request(q);
}

void RangedEntryToWorld(WallRunRangedEntry& p) {
  const Mat4& m = p.to_world;
  p.launch = {float(PointComp(m, 0, p.l_launch, false)), float(PointComp(m, 1, p.l_launch, false)),
              float(PointComp(m, 2, p.l_launch, false))};
  const Vec3& t = p.l_target;
  const sf ty = (sf(t.x) * m.r[0].y + sf(t.z) * m.r[2].y) + (sf(t.y) * m.r[1].y + m.r[3].y);
  p.target = {float(PointComp(m, 0, t, true)), float(ty), float(PointComp(m, 2, t, false))};
  p.normal = MulDir(m, p.l_normal, kXY, kXY, kYX);
  p.line_target = {float(PointComp(m, 0, p.l_line_target, true)), float(PointComp(m, 1, p.l_line_target, false)),
                   float(PointComp(m, 2, p.l_line_target, false))};
}

void RangedEntryToLocal(WallRunRangedEntry& p) {
  p.l_launch = FromWorld(p.to_world, p.to_local, p.launch, kYXm, kYX, kYX);
  p.l_target = FromWorld(p.to_world, p.to_local, p.target, kXY, kXY, kXY);
  p.l_normal = MulDir(p.to_local, p.normal, kYX, kYX, kXY);
  p.l_line_target = FromWorld(p.to_world, p.to_local, p.line_target, kXY, kXY, kXY);
}

void RangedEntrySetup(WallRunRangedEntry& p, WallRunRangedEntryCalls& c) {
  const Vec3& n = p.normal;
  p.target = {float(sf(0.5f) * n.x + p.target.x), float(sf(0.5f) * n.y + p.target.y),
              float(sf(0.5f) * n.z + p.target.z)};
  const Vec3 A = c.ActorPosition();
  const sf dx = sf(p.target.x) - A.x, dz = sf(p.target.z) - A.z, dy = sf(p.target.y) - A.y;
  const sf dot = (sf(n.x) * dx + dy * n.y) + dz * n.z;
  p.side = dot > sf(0.0f);
  if (p.side)
    p.launch = {float((dx + A.x) + n.x), float(sf(A.y) + n.y), float((dz + A.z) + n.z)};
  else
    p.launch = {float(dx * F(0x3e19999a) + A.x), A.y, float(dz * F(0x3e19999a) + A.z)};
  p.launch.y = float(fmin_sse(dy * sf(0.25f), sf(2.0f)) + p.launch.y);
  p.rate = float(sf(2.0f) - fmin_sse(fmax_sse((dy - sf(2.5f)) * F(0x3ecccccd), sf(0.0f)), sf(1.0f)));
}

void RangedEntryOnEnter(WallRunRangedEntry& p, const WallRunRangedEntryData& q, WallRunRangedEntryCalls& c) {
  p.state_flags |= 4;
  p.state_e9 = q.f21;
  c.MoverFlagsSet();
  p.wall_handle = c.ResolveHandle(q.wall_ref);
  p.l_target = q.point;
  p.l_normal = q.normal;
  p.anim1 = q.anim1;
  p.anim2 = q.anim2;
  p.rate = 1.0f;
  BaseFrame(p, c);
  RangedEntryToWorld(p);
  c.MoverWallAttach(p.wall_handle);
  p.line[0] = p.line[1] = 0;
  p.line_target = {p.target.x, float(sf(p.target.y) + sf(1.0f)), p.target.z};
  p.event[0] = p.event[1] = 0;
  p.end_time = 5.0f;
  p.anim1_length = p.anim2_length = 0.0f;
  float len;
  if (c.ClipLength(p.anim2, &len)) {
    p.anim2_length = len;
    const float r = c.ConfigRange(p.anim2, 0x3bff28c9u);
    p.end_time = r >= 0.0f ? r : p.anim2_length;
  }
  if (c.ClipLength(p.anim1, &len)) p.anim1_length = len;
  RangedEntrySetup(p, c);
  c.AnimRequest(p.anim1);
  c.AnimRate(p.rate);
  p.playing = p.anim1;
  RangedEntryToLocal(p);
  c.RegisterEvents();
}

void RangedEntryOnExit(WallRunRangedEntry& p, WallRunRangedEntryCalls& c) {
  c.BaseExit();
  c.MoverFlagsClear();
  c.MoverWallDetach();
  RangedEntryLines(p, true, c);
}

void RangedEntryMotion(WallRunRangedEntry& p, WallRunRangedEntryCalls& c) {
  const float t = c.LayerTime();
  const bool first = p.playing == p.anim1;
  const Vec3 dest = first ? p.launch : p.target;
  const Vec3 back = Negated(p.normal);
  Vec3 disp, facing = back;
  bool warped = false;
  if (first) {
    const float unset = F(0x7149f2ca);
    anim::WarpRequest r{};
    r.pos = dest;
    r.dir = back;
    r.from = {unset, unset, unset};
    r.forward = {unset, unset, unset};
    r.hRate = 1.0f;
    r.vRate = 1.0f;
    r.maxSpeed = 100000.0f;
    r.maxTurn = 100000.0f;
    r.t0 = 0.0f;
    r.t1 = unset;
    r.keepDir = 1;
    r.afterWindow = 1;
    r.scaled = 1;
    Vec3 f;
    warped = c.Warp(r, &disp, &f);
    if (warped) facing = f;
  } else if (!(t >= p.end_time)) {
    const Vec3 R = c.LayerRoot(0.0f, p.end_time);
    const Vec3 G = c.LayerRootPosition();
    const sf k = Length(G) / Length(R);
    const Vec3 A = c.ActorPosition();
    const Vec3& L = p.launch;
    disp = {float(((sf(dest.x) - L.x) * k + L.x) - A.x), float(((sf(dest.y) - L.y) * k + L.y) - A.y),
            float(((sf(dest.z) - L.z) * k + L.z) - A.z)};
  } else {
    disp = {0.0f, c.FrameRootTranslation().y, 0.0f};
  }
  c.Move(disp, facing, warped);
}

void RangedEntryLines(WallRunRangedEntry& p, bool clear, WallRunRangedEntryCalls& c) {
  if (!c.WebLines()) return;
  if (clear) p.event[0] = p.event[1] = 0;
  for (int i = 0; i < 2; ++i) {
    const bool on = p.event[1 - i] != 0;
    if (on) {
      if (p.line[i] == 0) {
        c.StartLine(&p.line[i], 1 - i);
        c.AimLine(p.line[i], p.wall_handle, p.line_target);
      }
    } else if (p.line[i] != 0) {
      c.ReleaseLine(&p.line[i]);
    }
  }
}

void RangedEntryLineEvent(WallRunRangedEntry& p, int value) {
  if (value != 2) p.event[1] = 1;
  if (value != 1) p.event[0] = 1;
}

void RangedEntryLineEventEnd(WallRunRangedEntry& p) { p.event[0] = p.event[1] = 0; }

void RangedEntryUpdate(WallRunRangedEntry& p, WallRunRangedEntryCalls& c) {
  if (!Run(p.batch_flags)) return;
  if (p.playing == p.anim1 && (!c.GraphA0Bit() || c.GraphA8Bit())) {
    c.AnimRequest(p.anim2);
    p.playing = p.anim2;
  }
  RangedEntryMotion(p, c);
  RangedEntryLines(p, false, c);
}

void RangedEntryRefresh(WallRunRangedEntry& p, WallRunRangedEntryCalls& c) {
  if (!Run(p.batch_flags)) return;
  BaseFrame(p, c);
  RangedEntryToWorld(p);
}

bool RangedEntryDone(const WallRunRangedEntry& p, WallRunRangedEntryCalls& c) {
  const float t = c.LayerTime();
  return p.playing == p.anim2 && t >= p.end_time;
}

void RangedEntryLocalOnEnter(WallRunRangedEntryLocal& d, const WallRunRangedEntryData& q,
                             WallRunRangedEntryLocalCalls& c) {
  d.state_flags |= 4;
  d.state_e9 = q.f21;
  d.drv_100 = q.f21;
  d.wall_handle = c.ResolveHandle(q.wall_ref);
  d.l_point = q.point;
  d.l_normal = q.normal;
  d.b4 = q.b4;
  d.f15c = 0;
  c.CameraEnter();
}

bool RangedEntryCheckTransitions(const WallRunRangedEntryLocal& d, const WallRunRangedEntry& p,
                                 WallRunRangedEntryCalls& pc, WallRunRangedEntryLocalCalls& c) {
  if (!RangedEntryDone(p, pc)) return false;
  if (c.TryWallRun(d.b4 ? 0x8013u : 0x13u)) return true;
  return c.TryFall();
}

void RangedEntryLocalOnExit(WallRunRangedEntryLocalCalls& c) {
  c.BaseLocalExit();
  c.CameraExit();
  c.HunterExit();
}

void RangedEntryDriverFrame(const WallRunRangedEntryLocal& d, WallRunRangedEntryLocalCalls& c) {
  if (!Run(d.batch_flags)) return;
  Mat4 x, to_world, to_local;
  Vec3 s;
  const bool ok = c.WallTransform(d.wall_handle, &x, &s);
  WallFrameOf(ok ? &x : nullptr, s, &to_world, &to_local);
  const Vec3 n = MulDir(to_world, d.l_normal, kXY, kXY, kXY);
  c.WallInfo(n, {0.0f, 1.0f, 0.0f});
  c.HunterNormal(Negated(n));
}

}  // namespace msm2::wallrun
