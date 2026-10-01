// HeroStateWallCrawlToWallRun (shared: OnEnter 0x140b630, OnExit 0x140bbf0, batches 0x140bde0 / 0x140be80 with the
// world vectors 0x140cae0, the motion 0x140d560, the probe step 0x140cfc0, the probe offset 0x140c060 and the clip
// 0x140c1e0) and HeroStateWallCrawlToWallRunLocal (OnEnter 0x140dc10, CheckTransitions 0x140dca0, batches
// 0x140df10 / 0x140e000 with 0x140e0c0 / 0x140e2c0).
// Every product and sum is in the original's instruction order (operand order decides which NaN survives).
#include "msm2/wallcrawl_towallrun.h"

#include "msm2/wallrun.h"
#include "msm2/wallrun_base.h"
#include "util.h"

namespace msm2::wallcrawl {

using namespace util;

namespace {

const float kUnset = F(0x7149f2ca);  // 1e30
const Vec3 kUp = {0.0f, 1.0f, 0.0f};

bool Runs(uint8_t batch_flags) { return !(batch_flags & 2) && (batch_flags & 1); }

// (x, z) scaled by the larger of |x| and |z| (0 first), then normalized; unchanged when both are 0.
void Flat(sf& x, sf& z) {
  const sf m = fmax_sse(fmax_sse(fabs_bits(z), sf(0.0f)), fabs_bits(x));
  if (!(m > sf(0.0f))) return;
  const sf s = sf(1.0f) / m;
  const sf a = s * z, b = s * x;
  const sf r = sf(1.0f) / sqrt_ss(a * a + b * b);
  x = r * b, z = r * a;
}

Mat3 Rot3(const Mat4& m) { return {{V(m.r[0]), V(m.r[1]), V(m.r[2])}}; }

// The base wall frames 0x1413920 (processor vf20) and 0x14142d0 (driver vf19).
template <class S>
void BaseFrame(S& s, ToWallRunCalls& c) {
  Mat4 x;
  Vec3 sc;
  const bool ok = c.WallTransform(s.wall_handle, &x, &sc);
  wallrun::WallFrameOf(ok ? &x : nullptr, sc, &s.to_world, &s.to_local);
}

// 0x140cae0: the world vectors from the local ones, the flat normal again, then WallInfo(normal, up).
void ToWorld(ToWallRunShared& s, ToWallRunCalls& c) {
  const Mat4& m = s.to_world;
  const sf r0x = m.r[0].x, r0y = m.r[0].y, r0z = m.r[0].z, r1x = m.r[1].x, r1y = m.r[1].y, r1z = m.r[1].z;
  const sf r2x = m.r[2].x, r2y = m.r[2].y, r2z = m.r[2].z;
  {
    const sf x = s.l_feet.x, y = s.l_feet.y, z = s.l_feet.z;
    s.feet = {float((y * r1x + x * r0x) + z * r2x), float((x * r0y + y * r1y) + z * r2y),
              float((x * r0z + y * r1z) + z * r2z)};
  }
  {
    const sf x = s.l_up.x, y = s.l_up.y, z = s.l_up.z;
    s.up = {float((y * r1x + x * r0x) + z * r2x), float((x * r0y + y * r1y) + z * r2y),
            float((y * r1z + x * r0z) + z * r2z)};
  }
  {
    const sf x = s.l_point.x, y = s.l_point.y, z = s.l_point.z;
    s.point = {float((z * r2x + r0x * x) + (y * r1x + sf(m.r[3].x))),
               float((z * r2y + x * r0y) + (y * r1y + sf(m.r[3].y))),
               float((x * r0z + z * r2z) + (y * r1z + sf(m.r[3].z)))};
  }
  {
    const sf x = s.l_normal.x, y = s.l_normal.y, z = s.l_normal.z;
    s.normal = {float((y * r1x + r0x * x) + z * r2x), float((y * r1y + x * r0y) + z * r2y),
                float((x * r0z + y * r1z) + z * r2z)};
  }
  {
    const sf x = s.l_flat.x, y = s.l_flat.y, z = s.l_flat.z;
    s.flat = {float((y * r1x + r0x * x) + z * r2x), float((y * r1y + x * r0y) + z * r2y),
              float((x * r0z + y * r1z) + z * r2z)};
  }
  s.rot = MulMat3(s.l_rot, Rot3(m));
  sf fx = s.flat.x, fz = s.flat.z;
  Flat(fx, fz);
  s.flat = {float(fx), 0.0f, float(fz)};
  c.WallInfo(s.normal, s.up);
}

}  // namespace

Vec3 ToWallRunOffset(const ToWallRunShared& s, ToWallRunCalls& c) {
  const sf fx = s.flat.x, fy = s.flat.y, fz = s.flat.z, k = s.side;
  const Vec3 P = c.ActorPosition();
  const sf n2 = (fx * fx + fy * fy) + fz * fz;
  const sf d = ((sf(P.y) - sf(s.point.y)) * fy + (sf(P.x) - sf(s.point.x)) * fx) + (sf(P.z) - sf(s.point.z)) * fz;
  const sf t = sf(F(0x26901d7d)) < fabs_bits(n2) ? d / n2 : sf(0.0f);
  const sf h = 0.5f;
  return {float(fx * t - (h * fx) * k), float(fy * t - (h * fy) * k), float(fz * t - (h * fz) * k)};
}

namespace {

// 0x140cfc0: the probe's wall normal; when the step moves into the wall past 0.01, the hero is put back out by
// the step's part along the offset (at most the offset) and the step loses it; the feet from the probe's
// clearance, their height fading from `lift` over the last 70% of the turn; side = 2 hover.
void ProbeStep(ToWallRunShared& s, Vec3& disp, ToWallRunCalls& c) {
  const WallRunProbe& W = *c.ProbeComponent();
  if (W.valid) {
    s.normal = W.normal;
    sf x = s.normal.x, z = s.normal.z;
    Flat(x, z);
    s.flat = {float(x), 0.0f, float(z)};
  }
  const sf clearance = W.clearance;
  Vec3 o = ToWallRunOffset(s, c);
  const sf lo = Len(o);
  if (lo > sf(F(0x3c23d70a)) && !(((sf(o.x) * sf(disp.x) + sf(o.y) * sf(disp.y)) + sf(o.z) * sf(disp.z)) >= sf(0.0f))) {
    const Vec3 n = Norm(o);
    const sf nx = n.x, ny = n.y, nz = n.z;
    const sf nn = (ny * ny + nx * nx) + nz * nz;
    const sf dot = (ny * sf(disp.y) + nx * sf(disp.x)) + nz * sf(disp.z);
    const sf t = sf(F(0x26901d7d)) < fabs_bits(nn) ? dot / nn : sf(0.0f);
    const Vec3 p = {float(t * nx), float(t * ny), float(t * nz)};
    const sf len = fmin_sse(sf(Len(p)), lo);
    const sf px = p.x, py = p.y, pz = p.z;
    const sf q = (py * py + px * px) + pz * pz;
    const sf f = len / sqrt_ss(q);
    const bool tiny = q < sf(F(0x26901d7d));
    const sf cx = tiny ? len : f * px, cy = tiny ? sf(0.0f) : f * py, cz = tiny ? sf(0.0f) : f * pz;
    const Vec3 P = c.ActorPosition();
    const Vec3 to = {float(cx + sf(P.x)), float(cy + sf(P.y)), float(cz + sf(P.z))};
    disp = {float(sf(disp.x) - cx), float(sf(disp.y) - cy), float(sf(disp.z) - cz)};
    c.SetActorPosition(to);
    o = ToWallRunOffset(s, c);
  }
  if (!(s.lift < kUnset || s.lift > kUnset)) {
    Mat4 A;
    Vec3 sc;
    const sf ay = c.ActorTransform(&A, &sc) ? sf(A.r[1].y) : sf(1.0f);
    s.lift = float(-((sf(1.0f) - Sat(ay - sf(-1.0f))) + sf(0.5f)));
  }
  const sf tp = c.TimeInPhase();
  const sf b = s.blend, b3 = b * sf(F(0x3e99999a)), den = b - b3;
  sf w;
  if (fabs_bits(den) > sf(F(0x38d1b717)))
    w = Sat((tp - b3) / den);
  else if (!(tp >= b3))
    w = 0.0f;
  else
    w = b3 < tp ? sf(1.0f) : sf(0.5f);
  const sf fx = s.flat.x, fy = s.flat.y, fz = s.flat.z;
  const sf dd = clearance - ((sf(o.x) * fx + sf(o.y) * fy) + sf(o.z) * fz);
  s.feet = {float(fx * dd), float(fy * dd), float(fz * dd)};
  s.feet.y = float((sf(1.0f) - w) * sf(s.lift));
  c.Feet(s.feet);
  const sf h = wallrun::Hover(s.point, s.normal, F(0x3f400000), c);
  s.side = float(h + h);
}

// 0x140d560: until the blend point the rotation slerps from the root-motion-predicted pose to facing
// TurnAway(up, flat) and the step is the graph's root velocity in the actor's frame (across the wall times `side`)
// after the probe step; from the blend point HeroState_Move along up at the root speed.
void Motion(ToWallRunShared& s, ToWallRunCalls& c) {
  Mat4 A;
  Vec3 sc;
  if (!c.ActorTransform(&A, &sc)) A = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
  const Vec3 face = wallrun::TurnAway(s.up, s.flat);
  const uint64_t clip = c.CurrentClip();
  const sf now = c.AnimTime();
  const sf t0 = sf(c.ClipDuration(clip)) * sf(c.ClipPhase(clip));
  const Vec3 gv = c.GraphVelocity();
  const Quat gq = c.GraphRotation();
  const launch::RootDelta rd = c.ClipRootDelta();
  c.Root(clip, float(t0), s.blend);  // the original discards the result
  if (now >= sf(s.blend)) {
    const sf v = Len(gv);
    c.HeroMove({float(v * sf(s.up.x)), float(v * sf(s.up.y)), float(v * sf(s.up.z))}, face);
    return;
  }
  const sf k = s.side, gx = gv.x, gy = gv.y, gz = gv.z;
  Vec3 disp = {float(((sf(A.r[1].x) * gy + sf(A.r[0].x) * gx) + sf(A.r[2].x) * gz) * k),
               float((sf(A.r[1].y) * gy + sf(A.r[0].y) * gx) + sf(A.r[2].y) * gz),
               float(((sf(A.r[1].z) * gy + sf(A.r[0].z) * gx) + sf(A.r[2].z) * gz) * k)};
  const Mat3 target = BasisFromDir(face, kUp);
  const Mat3 fromRoot = MulMat3(Inverse(MulMat3(QuatToMat(rd.q), s.rot)), target);
  const Mat3 now_rot = MulMat3(QuatToMat(gq), s.rot);
  const sf bl = s.blend;
  sf w;
  if (fabs_bits(bl) > sf(F(0x38d1b717)))
    w = Sat(now / bl);
  else if (!(now >= sf(0.0f)))
    w = 0.0f;
  else
    w = sf(0.0f) < now ? sf(1.0f) : sf(0.5f);
  const Mat3 R = MulMat3(now_rot, MatSlerp(kI3, fromRoot, float(w)));
  ProbeStep(s, disp, c);
  c.MoverF104(kUp);
  c.MoverUp(kUp);
  c.MoverMode(4);
  c.MoverPose(disp, R);
  s.lift = float(sf(s.lift) - fmin_sse(sf(disp.y), sf(0.0f)));
}

// 0x140e2c0.
void ToWorld(ToWallRunLocal& d) {
  const Mat4& m = d.to_world;
  const sf r0x = m.r[0].x, r0y = m.r[0].y, r0z = m.r[0].z, r1x = m.r[1].x, r1y = m.r[1].y, r1z = m.r[1].z;
  const sf r2x = m.r[2].x, r2y = m.r[2].y, r2z = m.r[2].z;
  {
    const sf x = d.l_up.x, y = d.l_up.y, z = d.l_up.z;
    d.up = {float((y * r1x + x * r0x) + z * r2x), float((x * r0y + y * r1y) + z * r2y),
            float((x * r0z + y * r1z) + z * r2z)};
  }
  {
    const sf x = d.l_normal.x, y = d.l_normal.y, z = d.l_normal.z;
    d.normal = {float((y * r1x + x * r0x) + z * r2x), float((y * r1y + x * r0y) + z * r2y),
                float((x * r0z + y * r1z) + z * r2z)};
  }
  {
    const sf x = d.l_point.x, y = d.l_point.y, z = d.l_point.z;
    d.point = {float((x * r0x + z * r2x) + (y * r1x + sf(m.r[3].x))),
               float((x * r0y + z * r2y) + (y * r1y + sf(m.r[3].y))),
               float((z * r2z + x * r0z) + (y * r1z + sf(m.r[3].z)))};
  }
}

// 0x140e0c0.
void ToLocal(ToWallRunLocal& d) {
  const Mat4& q = d.to_local;
  const sf q0x = q.r[0].x, q0y = q.r[0].y, q0z = q.r[0].z, q1x = q.r[1].x, q1y = q.r[1].y, q1z = q.r[1].z;
  const sf q2x = q.r[2].x, q2y = q.r[2].y, q2z = q.r[2].z;
  {
    const sf x = d.up.x, y = d.up.y, z = d.up.z;
    d.l_up = {float((y * q1x + x * q0x) + z * q2x), float((x * q0y + y * q1y) + z * q2y),
              float((x * q0z + y * q1z) + z * q2z)};
  }
  {
    const sf x = d.normal.x, y = d.normal.y, z = d.normal.z;
    d.l_normal = {float((x * q0x + y * q1x) + z * q2x), float((y * q1y + x * q0y) + z * q2y),
                  float((x * q0z + y * q1z) + z * q2z)};
  }
  {
    const Vec4& t = d.to_world.r[3];
    const sf x = sf(d.point.x) - sf(t.x), y = sf(d.point.y) - sf(t.y), z = sf(d.point.z) - sf(t.z);
    d.l_point = {float((x * q0x + y * q1x) + z * q2x), float((x * q0y + y * q1y) + z * q2y),
                 float((y * q1z + x * q0z) + z * q2z)};
  }
}

}  // namespace

void ToWallRunVf20(ToWallRunShared& s, ToWallRunCalls& c) {
  BaseFrame(s, c);
  ToWorld(s, c);
}

void ToWallRunLocalVf19(ToWallRunLocal& d, ToWallRunCalls& c) {
  BaseFrame(d, c);
  ToWorld(d);
}


uint32_t ToWallRunClip(const ToWallRunShared& s, ToWallRunCalls& c) {
  Mat4 A;
  Vec3 sc;
  const Vec3 fwd = c.ActorTransform(&A, &sc) ? V(A.r[2]) : Vec3{0.0f, 0.0f, 1.0f};
  const sf deg = F(0x42652ee0), k25 = 25.0f, k45 = 45.0f, k65 = 65.0f;
  if (!(sf(AngleBetween(fwd, s.up)) * deg >= k25)) return 0x6354a0c0;
  const sf fx = s.flat.x, fy = s.flat.y, fz = s.flat.z;
  sf sx = -fz, sz = fx;
  Flat(sx, sz);
  const sf ux = s.up.x, uy = s.up.y, uz = s.up.z;
  const sf du = (fx * ux + fy * uy) + fz * uz;
  const Vec3 p = Norm({float(ux - fx * du), float(uy - fy * du), float(uz - fz * du)});
  const bool upSide = (sf(p.z) * sz + sf(p.x) * sx) > sf(0.0f);
  const sf a1 = sf(AngleBetween(kUp, p)) * deg;
  const sf gx = fwd.x, gy = fwd.y, gz = fwd.z;
  const sf dg = (fy * gy + fx * gx) + fz * gz;
  const Vec3 q = Norm({float(gx - fx * dg), float(gy - fy * dg), float(gz - fz * dg)});
  const bool fwdSide = (sf(q.z) * sz + sf(q.x) * sx) > sf(0.0f);
  const sf a2 = sf(AngleBetween(kUp, q)) * deg;
  if (!(sf(q.y) >= sf(F(0xbf4ccccd)))) {
    if (!(a1 >= k45)) return 0xb6c4cd39;
    return upSide ? 0x9e87adb0 : 0x2e418d1c;
  }
  if (!(a2 >= k25)) {
    if (upSide) return a1 > k65 ? 0xc8d537bb : 0x0d11bd79;
    return a1 > k65 ? 0x78131717 : 0xbdd79dd5;
  }
  if (fwdSide) {
    if (a2 > k65) {
      if (!(a1 >= k25)) return 0x4ad82131;
      if (upSide) return 0x3a26ff35;
      return a1 < k65 ? 0x8ae0df99 : 0x4f24555b;
    }
    if (!(a1 >= k25)) return 0x32753d50;
    return upSide ? 0x97050bf3 : 0xe207a19d;
  }
  if (a2 > k65) {
    if (!(a1 >= k25)) return 0x1cad40da;
    if (!upSide) return 0x0ddff205;
    return a1 < k65 ? 0xbd19d2a9 : 0x78dd586b;
  }
  if (!(a1 >= k25)) return 0x64005cbb;
  return upSide ? 0xd5feacad : 0xa0fc06c3;
}

void ToWallRunOnEnter(ToWallRunShared& s, const ToWallRunRequest& q, ToWallRunCalls& c) {
  // Base 0x1413870; State::OnEnter 0x3673ab0.
  s.state_flags |= 4;
  s.state_e9 = q.f21;
  s.wall_handle = c.ResolveHandle(q.wall_ref);
  ToWallRunVf20(s, c);
  c.MoverWallAttach(s.wall_handle);
  c.MoverFlagsSet();

  s.l_up = q.up;
  s.l_normal = q.normal;
  s.l_point = q.point;
  s.f254 = 0.0f;
  s.side = 1.0f;
  {
    const Mat4& m = s.to_world;
    const sf x = s.l_normal.x, y = s.l_normal.y, z = s.l_normal.z;
    sf fx = (y * sf(m.r[1].x) + x * sf(m.r[0].x)) + z * sf(m.r[2].x);
    sf fz = (x * sf(m.r[0].z) + y * sf(m.r[1].z)) + z * sf(m.r[2].z);
    Flat(fx, fz);
    s.flat = {float(fx), 0.0f, float(fz)};
  }
  {
    const Mat4& m = s.to_local;
    const sf x = s.flat.x, y = s.flat.y, z = s.flat.z;
    s.l_flat = {float((x * sf(m.r[0].x) + y * sf(m.r[1].x)) + z * sf(m.r[2].x)),
                float((y * sf(m.r[1].y) + x * sf(m.r[0].y)) + z * sf(m.r[2].y)),
                float((y * sf(m.r[1].z) + x * sf(m.r[0].z)) + z * sf(m.r[2].z))};
  }
  Mat4 X;
  Vec3 sc;
  if (c.ActorTransform(&X, &sc)) {
    const sf iz = sf(sc.z) > sf(0.0f) ? sf(1.0f) / sf(sc.z) : sf(0.0f);
    const sf iy = sf(sc.y) > sf(0.0f) ? sf(1.0f) / sf(sc.y) : sf(0.0f);
    const sf ix = sf(sc.x) > sf(0.0f) ? sf(1.0f) / sf(sc.x) : sf(0.0f);
    s.rot = {{{float(ix * sf(X.r[0].x)), float(ix * sf(X.r[0].y)), float(ix * sf(X.r[0].z))},
              {float(iy * sf(X.r[1].x)), float(iy * sf(X.r[1].y)), float(iy * sf(X.r[1].z))},
              {float(iz * sf(X.r[2].x)), float(iz * sf(X.r[2].y)), float(iz * sf(X.r[2].z))}}};
  } else {
    s.rot = kI3;
  }
  s.l_rot = MulMat3(s.rot, Rot3(s.to_local));
  ToWorld(s, c);
  const uint32_t anim = ToWallRunClip(s, c);
  c.GraphRestart();
  c.AnimRequest(anim);
  const sf yaw = Yaw(s.up, s.normal);
  c.GraphVar(0x4c4ff823, float(Sat((yaw - sf(F(0xc2b40000))) * sf(F(0x3bb60b61)))));
  c.HmmCrawlExit();
  if (c.ProbeComponent()) c.ProbeSetWallTimed(s.point, s.normal, ToWallRunOffset(s, c));
  s.feet = s.l_feet = {0.0f, 0.0f, 0.0f};
  s.lift = kUnset;
  c.AbilityLock();
  const uint64_t clip = c.CurrentClip();
  const float blend = c.ClipRange(clip, 0xafea2dde);
  s.blend = blend >= 0.0f ? blend : float(sf(c.ClipDuration(clip)) * sf(0.5f));
  const float window = c.ClipRange(clip, 0x3bff28c9);
  s.window = window < 0.0f ? kUnset : window;
}

void ToWallRunOnExit(ToWallRunShared& s, ToWallRunCalls& c) {
  // Base 0x14138d0.
  c.ExitA8();
  c.MoverWallDetach();
  c.MoverFlagsClear();
  if (c.HasMover()) {
    c.MoverF104(kUp);
    c.MoverUp(kUp);
    c.MoverMode(2);
  }
  if (c.HasHmm()) c.HmmSpeed(float(sf(Len(s.feet)) * sf(5.0f)));
  c.AbilityUnlock();
}

void ToWallRunFrame(ToWallRunShared& s, ToWallRunCalls& c) {
  if (!Runs(s.batch_flags)) return;
  ToWorld(s, c);
  Motion(s, c);
}

void ToWallRunFrameB(ToWallRunShared& s, ToWallRunCalls& c) {
  if (!Runs(s.batch_flags)) return;
  ToWallRunVf20(s, c);
}

void ToWallRunLocalOnEnter(ToWallRunLocal& d, const ToWallRunRequest& q, ToWallRunCalls& c) {
  wallrun::BaseOnEnter(d, q.f21, q.wall_ref, q.point, q.normal, c, [&] { ToWallRunLocalVf19(d, c); });
  d.l_up = q.up;
  d.l_normal = q.normal;
  d.l_point = q.point;
  ToWorld(d);
  c.CameraFromCrawl();
}

bool ToWallRunLocalCheckTransitions(ToWallRunLocal& d, ToWallRunCalls& c) {
  const ToWallRunShared& p = c.Remote();
  const bool done = sf(c.TimeInPhase()) > sf(p.blend);
  if (sf(c.TimeInPhase()) >= sf(p.window)) {
    if (c.Try7a0(d.normal)) return true;
    if (c.TryTopMount(d.normal, d.up, 8.0f, false)) return true;
    if (c.TryToLedge(d.normal, d.up)) return true;
    if (c.TryAnimToWallRun(d.normal, d.up, d.wall_handle, 8.0f, 5.0f)) return true;
  }
  if (!done) return false;
  wallrun::WallRunReentryOptions o;
  o.dir = d.up;
  o.keep_clip = 1;
  o.f25 = 1;
  o.use_dir = 1;
  if (wallrun::ReEnter(d.point, d.normal, d.wall_handle, kUp, &o, *c.ProbeComponent(), c.ReentryTm(), c)) return true;
  return c.Fall();
}

void ToWallRunLocalOnExit(ToWallRunCalls& c) {
  c.BaseExit();
  c.AbilityUnlock();
  c.Cache2d8Exit();
}

void ToWallRunLocalFrame(ToWallRunLocal& d, ToWallRunCalls& c) {
  if (!Runs(d.batch_flags)) return;
  if (sf(c.TimeInState()) >= sf(F(0x38d1b717))) {
    const WallRunProbe& W = *c.ProbeComponent();
    if (W.valid) {
      d.point = W.point;
      d.normal = W.normal;
    }
  }
  ToLocal(d);
}

void ToWallRunLocalFrameB(ToWallRunLocal& d, ToWallRunCalls& c) {
  if (!Runs(d.batch_flags)) return;
  ToWallRunLocalVf19(d, c);
}

}  // namespace msm2::wallcrawl
