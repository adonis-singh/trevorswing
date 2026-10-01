// HeroStateWallRunIdleLocal: OnEnter 0x1417f90, CheckTransitions 0x14182d0, OnExit 0x14186a0, the batches
// 0x1418790 / 0x1418800, the motion 0x1419350 with the pull 0x14189e0 and the hover 0x1413e00, the frame
// 0x1418f80 / 0x1418cf0; HeroStateWallRunIdle: OnEnter 0x1417a10, the batches 0x1417c30 / 0x1417d00.
// Every product and sum is in the original's instruction order (operand order decides which NaN survives).
#include <cstring>

#include "msm2/wallrun.h"
#include "msm2/wallrun_base.h"
#include "msm2/wallrun_idle.h"

namespace msm2::wallrun {

namespace {

float F(uint32_t bits) { return __builtin_bit_cast(float, bits); }

const Mat4 kIdentity = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};

// The base wall frames 0x1413920 (processor vf20) and 0x14142d0 (driver vf19).
template <class S, class C>
void BaseFrame(S& s, C& c) {
  Mat4 x;
  Vec3 sc;
  const bool ok = c.WallTransform(s.wall_handle, &x, &sc);
  WallFrameOf(ok ? &x : nullptr, sc, &s.to_world, &s.to_local);
}

// One component of x r0 + y r1 + z r2 as the original orders it: (X + Y) + Z, or (Y + X) + Z with yx; each
// product has the vector component first, or the matrix entry first for the components in mf (bit 0 x, 1 y, 2 z).
struct Order {
  bool yx;
  unsigned mf;
};
constexpr Order kXY{false, 0}, kYX{true, 0}, kYXm{true, 1};
sf Comp(const Mat4& m, int j, const Vec3& v, Order o) {
  auto p = [&](int i) {
    const sf a = (&v.x)[i], b = (&m.r[i].x)[j];
    return o.mf >> i & 1 ? b * a : a * b;
  };
  const sf x = p(0), y = p(1), z = p(2);
  return (o.yx ? y + x : x + y) + z;
}
Vec3 Dir(const Mat4& m, const Vec3& v, Order ox, Order oy, Order oz) {
  return {float(Comp(m, 0, v, ox)), float(Comp(m, 1, v, oy)), float(Comp(m, 2, v, oz))};
}

// (x, z) scaled by the larger of |a| and |b| (0 first), then normalized; unchanged when both are 0.
struct XZn {
  sf x, z;
};
XZn FlatNormal(sf x, sf z) {
  const sf m = fmax_sse(fmax_sse(fabs_bits(z), sf(0.0f)), fabs_bits(x));
  if (!(m > sf(0.0f))) return {x, z};
  const sf s = sf(1.0f) / m;
  const sf a = s * z, b = s * x;
  const sf r = sf(1.0f) / sqrt_ss(a * a + b * b);
  return {r * b, r * a};
}

bool Nonzero(float v) { return sf(v) < sf(0.0f) || sf(v) > sf(0.0f); }

}  // namespace

void IdleFrame(WallRunIdleLocal& d, WallRunIdleLocalCalls& c) {
  const Mat4& m = d.to_world;
  d.feet = Dir(m, d.l_feet, kYXm, kXY, kXY);
  {
    const sf x = d.l_point.x, y = d.l_point.y, z = d.l_point.z;
    d.point = {float((z * sf(m.r[2].x) + x * sf(m.r[0].x)) + (y * sf(m.r[1].x) + sf(m.r[3].x))),
               float((z * sf(m.r[2].y) + x * sf(m.r[0].y)) + (y * sf(m.r[1].y) + sf(m.r[3].y))),
               float((x * sf(m.r[0].z) + z * sf(m.r[2].z)) + (y * sf(m.r[1].z) + sf(m.r[3].z)))};
  }
  d.normal = Dir(m, d.l_normal, kXY, kXY, kYX);
  d.vel_dir = Dir(m, d.l_vel_dir, kXY, kXY, kYX);
  c.WallInfo(d.normal, d.vel_dir);
}

void IdleToLocal(WallRunIdleLocal& d) {
  const Mat4& q = d.to_local;
  const Mat4& w = d.to_world;
  d.l_feet = Dir(q, d.feet, kYXm, kXY, kXY);
  d.l_point = Dir(q, {float(sf(d.point.x) - sf(w.r[3].x)), float(sf(d.point.y) - sf(w.r[3].y)),
                      float(sf(d.point.z) - sf(w.r[3].z))},
                  kXY, kYX, kYX);
  d.l_normal = Dir(q, d.normal, kXY, kYX, kXY);
  d.l_vel_dir = Dir(q, d.vel_dir, kYX, kYX, kXY);
}

float IdleHover(const Vec3& point, const Vec3& normal, float k, WallRunIdleLocalCalls& c) {
  float rv;
  const sf r = c.HeroConfigB0(&rv) ? sf(rv) : sf(0.5f);
  sf lim = 0.0f;
  if (!(sf(0.0001f) >= sf(normal.y))) lim = sf(k) / sf(crt_tanf(AngleBetween({0.0f, 1.0f, 0.0f}, normal)));
  const WallRunProbe* W = c.ProbeComponent();
  const XZn n = FlatNormal(normal.x, normal.z);
  const sf ax = -n.x, az = -n.z;
  sf s = 0.0f;
  if (W) {
    const sf big = F(0x7149f2ca);
    sf m = big;
    if (W->f11fd) {
      const Vec3& p = W->slot[1];
      m = fmin_sse((sf(p.z) - sf(point.z)) * az + (sf(p.x) - sf(point.x)) * ax, big);
    }
    if (W->f11fe) {
      const Vec3& p = W->slot[2];
      m = fmin_sse((sf(p.z) - sf(point.z)) * az + (sf(p.x) - sf(point.x)) * ax, m);
    }
    if (m < big || m > big) s = fmax_sse(m, sf(0.0f));
  }
  return float(r - fmin_sse(fmin_sse(s, lim), r * sf(0.75f)));
}

Vec3 IdlePull(const WallRunIdleLocal& d, float dt, WallRunIdleLocalCalls& c) {
  const sf h = IdleHover(d.point, d.normal, 0.65f, c);
  const Mat4* A = c.ActorMatrix();
  const Vec3 P = {(A ? *A : kIdentity).r[3].x, (A ? *A : kIdentity).r[3].y, (A ? *A : kIdentity).r[3].z};
  const XZn n = FlatNormal(d.normal.x, d.normal.z);
  const sf dx = (n.x * h + sf(d.point.x)) - sf(P.x);
  const sf dy = sf(d.point.y) - sf(P.y);
  const sf dz = (n.z * h + sf(d.point.z)) - sf(P.z);
  const sf mx = fmax_sse(fmax_sse(fabs_bits(dz), fabs_bits(dy)), fabs_bits(dx));
  const sf inv = sf(1.0f) / mx;
  const sf ys = dy * inv, zs = dz * inv, xs = dx * inv;
  const sf len = sqrt_ss((ys * ys + xs * xs) + zs * zs) * mx;
  const sf L = fmin_sse(sf(0.0f) < mx ? len : sf(0.0f), sf(dt) + sf(dt));
  const sf l2 = (dy * dy + dx * dx) + dz * dz;
  const sf k = L / sqrt_ss(l2);
  if (l2 < sf(F(0x26901d7d))) return {float(L), 0.0f, 0.0f};
  return {float(k * dx), float(k * dy), float(k * dz)};
}

void IdleMotion(WallRunIdleLocal& d, float dt_, WallRunIdleLocalCalls& c) {
  const sf dt = dt_;
  IdleFrame(d, c);
  BaseInput(d, c);
  if (c.MoverOnGround() && sf(c.TimeInState()) > sf(0.05f)) d.leave = d.exit_event = 1;
  if (c.ContactCount() > 0) d.leave = d.exit_event = 1;
  if (const void* pl = c.Platform(c.MoverGroundEntity())) {
    if (!(fabs_bits(sf(c.MoverGroundDist())) >= sf(1.0f)) && sf(c.PlatformVelocity(pl).y) > sf(0.0f)) d.leave = 1;
  }
  const XZn n = FlatNormal(d.normal.x, d.normal.z);
  const sf clear = c.Clearance();
  const sf big = F(0x7149f2ca);
  const sf hv = d.hover;
  d.hover = hv < big || hv > big ? MoveTowards(float(hv), float(clear), 10.0f, float(dt)) : float(clear);
  const sf px = n.x * sf(d.hover), pz = n.z * sf(d.hover);
  sf w = 1.0f;
  if (Nonzero(d.feet.x) || Nonzero(d.feet.y) || Nonzero(d.feet.z))
    w = fmin_sse(fmax_sse(sf(c.TimeInState()) * sf(5.0f), sf(0.0f)), sf(1.0f));
  const sf fx = d.feet.x, fy = d.feet.y, fz = d.feet.z;
  c.Feet({float((px - fx) * w + fx), float(fy - fy * w), float((pz - fz) * w + fz)});
  WallRunIdleMessage msg;
  msg.disp = IdlePull(d, float(dt), c);
  msg.facing = sf(0.5f) >= sf(d.vel_dir.y) ? d.vel_dir : Vec3{-d.normal.x, -d.normal.y, -d.normal.z};
  c.SendAction(msg);
  d.stick_time = sf(0.05f) >= sf(d.base_stick_mag) ? 0.0f : float(dt + sf(d.stick_time));
  IdleToLocal(d);
}

WallRunIdleRequest NewIdleRequest(uint32_t typeId) {
  WallRunIdleRequest q;
  std::memset(&q, 0, sizeof q);
  q.type = typeId;
  q.size = 0x50;
  q.normal.z = 1.0f;
  q.vel_dir.y = 1.0f;
  return q;
}

void IdleOnEnter(WallRunIdleLocal& d, const WallRunIdleRequest& q, WallRunIdleLocalCalls& c) {
  BaseOnEnter(d, q.f21, q.wall_ref, q.point, q.normal, c, [&] { BaseFrame(d, c); });
  d.l_point = q.point;
  d.l_normal = q.normal;
  d.l_vel_dir = q.vel_dir;
  d.lock_time = 0.25f;
  d.leave = d.exit_event = 0;
  d.l_feet = d.feet = {0.0f, 0.0f, 0.0f};
  d.hover = F(0x7149f2ca);
  Vec3 f;
  if (c.ManagerFeet(&f)) {
    d.feet = f;
    d.l_feet = Dir(d.to_local, f, kYX, kXY, kXY);
  }
  IdleFrame(d, c);
  if (sf(0.7f) > sf(d.vel_dir.y)) {
    const XZn n = FlatNormal(-sf(d.normal.z), d.normal.x);
    const sf tx = n.x, tz = n.z;
    if (tx * sf(d.vel_dir.x) + tz * sf(d.vel_dir.z) > sf(0.0f))
      d.vel_dir = {float(tx), 0.0f, float(tz)};
    else
      d.vel_dir = {float(-tx), -0.0f, float(-tz)};
  } else {
    d.vel_dir = {0.0f, 1.0f, 0.0f};
  }
  d.l_vel_dir = Dir(d.to_local, d.vel_dir, kYX, kXY, kXY);
  d.msgdesc = c.MessageDesc("HeroStateWallRunIdleAction");
  d.update_desc = c.MessageDesc("HeroStateWallRunIdleUpdate");
}

bool IdleCheckTransitions(WallRunIdleLocal& d, const WallRunProbe& W, const WallRunReentryTm& tm,
                          WallRunIdleLocalCalls& c) {
  const bool locked = c.AssistLocked();
  const bool bit8 = (c.Tm7d0() >> 8) & 1;
  const bool jump = c.JumpButton();
  const bool held = d.base_held;
  const bool released = !bit8 && !jump && !held;
  const bool off = bit8 ? jump : (jump || !held);
  const bool strong = held && (!(sf(0.95f) >= sf(d.base_stick_mag)) || !(sf(0.12f) >= sf(d.stick_time)));
  if (c.TryFallReact(d.point, d.normal)) return true;
  if (!locked) {
    if (c.TryJump({0.0f, 1.0f, 0.0f}, d.normal, false, false)) return true;
    if (c.Try7a0(d.normal)) return true;
  }
  if (released) {
    const Vec3 up = {d.point.x, float(sf(d.point.y) + sf(0.75f)), d.point.z};
    Vec3 ledge;
    if (c.LedgePoint(&ledge) && c.TransitionWallCrawl(up, d.normal, d.wall_handle, d.vel_dir)) return true;
  }
  if ((off && !locked) || d.leave) {
    const sf nx = d.normal.x, ny = d.normal.y, nz = d.normal.z;
    if (c.Fall({float(nx + nx), float(ny + ny), float(nz + nz)})) {
      if (jump) c.JumpButtonConsume();
      if (d.leave || jump) d.lock_time = 1.0f;
      return true;
    }
  }
  if (!locked && c.TryPointLaunch()) return true;
  if (c.TryYankCollectible()) return true;
  if (strong) {
    WallRunReentryOptions o;
    o.speed = float(sf(d.base_stick_mag) * sf(3.0f) + sf(1.0f));
    std::memcpy(&o.f0c, &d.vel_dir.x, 4);
    o.f10 = d.vel_dir.y;
    o.f14 = d.vel_dir.z;
    o.alt_anim = 1;
    if (ReEnter(d.point, d.normal, d.wall_handle, d.base_stick_dir, &o, W, tm, c)) {
      d.lock_time = 0.0f;
      return true;
    }
  }
  if (c.JumpPressed(0.25f) && c.TryJump(d.vel_dir, d.normal, true, false)) {
    d.lock_time = 1.0f;
    return true;
  }
  return false;
}

void IdleOnExit(const WallRunIdleLocal& d, WallRunIdleLocalCalls& c) {
  c.BaseExit();
  c.AbilityUnlock();
  c.Cache2d8Exit();
  if (sf(d.lock_time) > sf(0.0001f)) c.TimedLock(d.lock_time);
  if (d.exit_event) c.ExitSound();
}

void IdleUpdate(WallRunIdleLocal& d, float dt, WallRunIdleLocalCalls& c) {
  if ((d.batch_flags & 2) || !(d.batch_flags & 1)) return;
  IdleMotion(d, float(sf(dt) * sf(d.time_scale)), c);
}

void IdleRefresh(WallRunIdleLocal& d, WallRunIdleLocalCalls& c) {
  if ((d.batch_flags & 2) || !(d.batch_flags & 1)) return;
  BaseFrame(d, c);
  IdleFrame(d, c);
  if (!(sf(c.TimeInState()) > sf(0.005f))) return;
  const double now = c.Now();
  const float since = d.msg_time == -1.0f ? 1e6f : float(now - double(d.msg_time));
  if (!(sf(since) > sf(0.25f))) return;
  c.SendUpdate(sf(100.0f) < sf(since) ? 0.05f : since);
  d.msg_time = float(now);
}

void IdleProcEnter(WallRunIdleRemote& p, const WallRunIdleRequest& q, WallRunIdleRemoteCalls& c) {
  // Base 0x1413870; State::OnEnter 0x3673ab0.
  p.state_flags |= 4;
  p.state_e9 = q.f21;
  p.wall_handle = c.ResolveHandle(q.wall_ref);
  BaseFrame(p, c);
  c.MoverWallAttach(p.wall_handle);
  c.MoverFlagsSet();

  const Mat4& m = p.to_world;
  const Vec3 v = Dir(m, q.vel_dir, kXY, kXY, {false, 7});
  p.next_anim = sf(v.y) > sf(0.7f) ? 0xbdac1ab7u : 0x43f683au;
  p.anim = 0x2f0e6f14u;
  if (!(sf(v.y) >= sf(0.7f))) {
    const Vec3 n = Dir(m, q.normal, {false, 1}, kXY, {false, 1});
    const sf side = sf(v.z) * sf(n.x) - sf(v.x) * sf(n.z);
    p.anim = side > sf(0.0f) ? 0x8675ac51u : 0x36b38cfdu;
  }
  c.AnimRequest(p.anim);
}

void IdleProcExit(WallRunIdleRemoteCalls& c) {
  c.ExitA8();
  c.MoverWallDetach();
  c.MoverFlagsClear();
}

void IdleProcReceive(const WallRunIdleMessage& m, WallRunIdleRemoteCalls& c) { c.Move(m.disp, m.facing); }

void IdleProcAnim(WallRunIdleRemote& p, WallRunIdleRemoteCalls& c) {
  if ((p.batch_flags & 2) || !(p.batch_flags & 1)) return;
  if (p.anim == p.next_anim || !c.AnimNearEnd(0.05f)) return;
  c.AnimRequest(p.next_anim);
  p.anim = p.next_anim;
}

void IdleProcFrame(WallRunIdleRemote& p, WallRunIdleRemoteCalls& c) {
  if ((p.batch_flags & 2) || !(p.batch_flags & 1)) return;
  BaseFrame(p, c);
}

}  // namespace msm2::wallrun
