// HeroStateWallRunAnimToWallRun: TransitionAnimToWallRun 0x112b2b0 with the request 0x1412ae0; the processor's
// OnEnter 0x14125e0 / 0x142aa10, the frames 0x14127b0 / 0x142ad80 / 0x142bc30 / 0x142b910, the rate 0x142b2f0,
// the clip setup 0x142b630, the motion 0x142c910 with 0x142bfe0 / 0x142c2a0, the step 0x142c730, the rays
// 0x1412c50, the batches 0x14129e0 / 0x1412a70, OnExit 0x1412750 and the event callback 0x142b8a0. The driver's
// OnEnter 0x1412fc0 / 0x142d010, frames 0x142d490 / 0x142e400, camera curve 0x142d640, CheckTransitions 0x1413030
// with the re-entry 0x14133a0, OnExit 0x142d3b0 and batch B 0x14132c0.
// Every product and sum is in the original's instruction order (operand order decides which NaN survives).
#include <cstring>

#include "../wallcrawl/util.h"
#include "msm2/zip_perch.h"
#include "msm2/wallrun.h"
#include "msm2/wallrun_animto.h"
#include "msm2/wallrun_base.h"

namespace msm2::wallrun {

namespace {

constexpr float F(uint32_t b) { return FloatFromBits(b); }

const Mat4 kIdentity = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
const Vec3 kUp = {0.0f, 1.0f, 0.0f};

Vec3 V(const Vec4& v) { return {v.x, v.y, v.z}; }
sf Clamp01(sf v) { return fmin_sse(fmax_sse(v, sf(0.0f)), sf(1.0f)); }
const Mat4& Actor(WallRunAnimToCalls& c) {
  const Mat4* a = c.ActorMatrix();
  return a ? *a : kIdentity;
}

// 0x142bfe0: the move toward M's translation, each axis at the share of the root motion left until key that this
// frame's delta (graph +0x54c) covers.
bool DirectMove(const Mat4& M, float key_, Vec3* disp, Vec3* facing, float dt_, WallRunAnimToCalls& c) {
  const sf key = key_, dt = dt_, zero = 0.0f;
  const sf now = c.AnimTime();
  const Vec3 D = c.FrameDelta();
  const WallRunAnimToRoot R = c.RootMotion(float(now), key_);
  const Vec3 P = c.ActorPosition();
  const sf ex = sf(M.r[3].x) - sf(P.x), ey = sf(M.r[3].y) - sf(P.y), ez = sf(M.r[3].z) - sf(P.z);
  const sf back = now - dt;
  auto rest = [&] { return dt / (key - fmax_sse(back, zero)); };
  const sf ry = fabs_bits(sf(D.y) + sf(R.t.y));
  const sf ky = !(ry >= sf(F(0x3a83126f))) ? rest() : fabs_bits(sf(D.y)) / ry;
  const sf dy = Clamp01(ky) * ey;
  const sf Dx = D.x, Dz = D.z;
  const sf m1 = fmax_sse(fabs_bits(Dx), fabs_bits(Dz));
  const sf i1 = sf(1.0f) / m1;
  const sf ux = Dx * i1, uz = Dz * i1;
  const sf hx = Dx + sf(R.t.x), hz = Dz + sf(R.t.z);
  const sf m2 = fmax_sse(fabs_bits(hz), fabs_bits(hx));
  const sf i2 = sf(1.0f) / m2;
  const sf a = i2 * hz, b = i2 * hx;
  const sf left = zero < m2 ? sqrt_ss(a * a + b * b) * m2 : zero;
  sf kh;
  if (!(left >= sf(F(0x3a83126f)))) {
    kh = rest();
  } else {
    const sf done = zero < m1 ? sqrt_ss(uz * uz + ux * ux) * m1 : zero;
    kh = done / left;
  }
  const sf ch = Clamp01(kh);
  *disp = {float(ch * ex), float(dy), float(ch * ez)};
  return c.Facing(facing, V(M.r[2]));
}

// 0x142c2a0: the same split along fwd (the basis at pos), its side and up, from the root motion since the
// previous frame against the motion left until key.
bool SideStepMove(const WallRunAnimTo& p, const Mat4& M, float key_, Vec3* disp, Vec3* facing, float dt_,
                  WallRunAnimToCalls& c) {
  const sf key = key_, dt = dt_, zero = 0.0f;
  const sf now = c.AnimTime();
  const sf speed = c.AnimSpeed();
  const sf prev = fmax_sse(now - speed * dt, zero);
  const Mat4 B = BasisFromDirPos(p.pos, p.fwd, kUp);
  const WallRunAnimToRoot Rf = c.RootMotion(float(prev), float(now));
  const WallRunAnimToRoot Rr = c.RootMotion(float(prev), key_);
  const Vec3 P = c.ActorPosition();
  const sf ex = sf(M.r[3].x) - sf(P.x), ez = sf(M.r[3].z) - sf(P.z), ey = sf(M.r[3].y) - sf(P.y);
  const sf tiny = F(0x26901d7d);
  sf dd[3], ds[3];
  {
    const sf vx = B.r[2].x, vy = B.r[2].y, vz = B.r[2].z;
    const sf l2 = (vx * vx + vy * vy) + vz * vz;
    const sf dot = (ey * vy + ex * vx) + ez * vz;
    const sf k = tiny < fabs_bits(l2) ? dot / l2 : zero;
    dd[0] = vx * k, dd[1] = vy * k, dd[2] = vz * k;
  }
  {
    const sf vx = B.r[0].x, vy = B.r[0].y, vz = B.r[0].z;
    const sf l2 = (vx * vx + vy * vy) + vz * vz;
    const sf dot = (vy * ey + ex * vx) + ez * vz;
    const sf k = tiny < fabs_bits(l2) ? dot / l2 : zero;
    ds[0] = vx * k, ds[1] = vy * k, ds[2] = vz * k;
  }
  auto share = [&](float f, float r) {
    const sf ar = fabs_bits(sf(r));
    return Clamp01(!(ar >= sf(F(0x3a83126f))) ? dt / (key - prev) : fabs_bits(sf(f)) / ar);
  };
  const sf ty = share(Rf.t.y, Rr.t.y) * ey;
  const sf cz = share(Rf.t.z, Rr.t.z);
  const sf zx = cz * dd[0], zy = cz * dd[1], zz = cz * dd[2];
  const sf cx = share(Rf.t.x, Rr.t.x);
  *disp = {float(cx * ds[0] + zx), float(cx * ds[1] + (zy + ty)), float(cx * ds[2] + zz)};
  return c.Facing(facing, V(M.r[2]));
}

}  // namespace

WallRunAnimToRequest NewAnimToRequest(uint32_t type_id) {
  WallRunAnimToRequest q;
  std::memset(&q, 0, sizeof q);
  q.type = type_id;
  q.size = 0x98;
  q.normal.z = 1.0f;
  q.l_dir.z = 1.0f;
  q.camera = 1;
  q.l_ray_n.z = 1.0f;
  q.l_ray_vel.y = 1.0f;
  return q;
}

bool TransitionAnimToWallRun(const Vec3& tm_pos, const Vec3& normal, const Vec3& vel_dir, uint32_t handle,
                             float speed, uint32_t type_id, WallRunAnimToTransitionCalls& c) {
  const wallprobe::JumpHunt& h = c.Hunt();
  if (!h.ok) return false;
  const sf one = 1.0f, zero = 0.0f, f = h.maxDist;
  const bool far = f > sf(F(0x402a3d71));
  const sf s = fmin_sse(fmax_sse((sf(speed) - sf(14.0f)) * sf(F(0x3dcccccd)), zero), one);
  const sf g = fmin_sse(fmax_sse((f - one) * sf(F(0x3f2aaaab)), zero), one);
  const sf lim =
      far ? sf(2.0f) : (fabs_bits(sf(vel_dir.y)) * sf(1.5f) + (g + g) * (one - s)) + ((s + sf(3.0f)) + s);
  if (!(lim >= sf(h.range))) return false;

  const Vec3& n = far ? h.lastNormal : h.normal2;
  const Vec3& at = far ? h.lastPoint : h.point2;
  const uint32_t key = far ? h.lastEntity : h.entity;
  const sf half = 0.5f;
  const Vec3 pt = {float(half * sf(n.x) + sf(at.x)), float(half * sf(n.y) + sf(at.y)),
                   float(sf(n.z) * half + sf(at.z))};
  const Vec3 dir = TurnAway(vel_dir, n);
  const sf rate_max = (s + one) * sf(10.0f);

  WallRunAnimToRequest q = NewAnimToRequest(type_id);
  q.wall_ref = c.EntityRef(handle);
  q.point = c.PointToEntity(tm_pos, handle);
  q.normal = c.DirToEntity(normal, handle);
  q.l_vel = c.DirToRef(vel_dir, q.wall_ref);
  q.target_ref = c.EntityRef(key);
  q.l_target = c.PointToRef(pt, q.target_ref);
  q.l_dir = c.DirToRef(dir, q.target_ref);
  q.l_ray_n = c.DirToRef(n, q.wall_ref);
  q.l_ray_vel = c.DirToRef(vel_dir, q.wall_ref);
  q.speed = float(fmin_sse(fmax_sse(sf(speed), sf(10.0f)), rate_max));
  q.rate_by_speed = q.camera = !far;
  q.fwd_from_rays = 1;
  q.anim = q.anim2 = far ? 0x8c9a5be7u : 0x8f3b38a1u;
  return c.Request(q);
}

Mat4 AnimToBasis(const WallRunAnimTo& p) { return BasisFromDirPos(p.target, p.dir, kUp); }

void AnimToWorld(WallRunAnimTo& p, WallRunAnimToCalls& c) {
  const Mat4& T = p.target_m;
  {
    const sf x = p.l_target.x, y = p.l_target.y, z = p.l_target.z;
    auto at = [&](int j) {
      return float((z * sf((&T.r[2].x)[j]) + x * sf((&T.r[0].x)[j])) + (y * sf((&T.r[1].x)[j]) + sf((&T.r[3].x)[j])));
    };
    p.target = {at(0), at(1), at(2)};
  }
  p.dir = MulDir(T, p.l_dir, kYX, kXY, kXY);
  const Mat4& m = p.to_world;
  p.pos = MulDir(m, p.l_pos, kYX, kXY, kXY);
  p.normal = MulDir(m, p.l_normal, kXmY, kXY, kXY);
  p.fwd = MulDir(m, p.l_fwd, kXmY, kYX, kXY);
  c.WallInfo(p.normal, MulDir(m, p.l_vel, kYXm, kYX, kXY));
}

void AnimToLocal(WallRunAnimTo& p) {
  const Mat4& T = p.target_m;
  const Vec3 d = {float(sf(p.target.x) - sf(T.r[3].x)), float(sf(p.target.y) - sf(T.r[3].y)),
                  float(sf(p.target.z) - sf(T.r[3].z))};
  p.l_target = MulDir(p.target_inv, d, kYXm, kYX, kYX);
  p.l_dir = MulDir(p.target_inv, p.dir, kYX, kXY, kXY);
  const Mat4& q = p.to_local;
  p.l_pos = MulDir(q, p.pos, kYXm, kXY, kXY);
  p.l_normal = MulDir(q, p.normal, kXmY, kYX, kXY);
  p.l_fwd = MulDir(q, p.fwd, kXmY, kYX, kYX);
}

void AnimToFrames(WallRunAnimTo& p, WallRunAnimToCalls& c) {
  BaseFrame(p, c);
  Mat4 x;
  Vec3 sc;
  const bool ok = c.RefTransform(p.target_ref, &x, &sc);
  WallFrameOf(ok ? &x : nullptr, sc, &p.target_m, &p.target_inv);
  AnimToWorld(p, c);
  p.ray_vel = MulDir(p.to_world, p.l_ray_vel, kYX, kXY, kXY);
  p.ray_n = MulDir(p.to_world, p.l_ray_n, kYX, kXY, kXY);
}

float AnimToRate(const WallRunAnimTo& p, uint32_t anim, float speed, WallRunAnimToCalls& c) {
  const sf zero = 0.0f;
  const Mat4& a = Actor(c);
  const Mat4 B = AnimToBasis(p);
  const sf dx = sf(a.r[3].x) - sf(B.r[3].x), dz = sf(a.r[3].z) - sf(B.r[3].z), dy = sf(a.r[3].y) - sf(B.r[3].y);
  const sf m = fmax_sse(fmax_sse(fabs_bits(dz), fabs_bits(dy)), fabs_bits(dx));
  const sf inv = sf(1.0f) / m;
  const sf ys = dy * inv, zs = dz * inv, xs = dx * inv;
  const sf dist = zero < m ? sqrt_ss((ys * ys + xs * xs) + zs * zs) * m : zero;
  sf rate = 1.0f;
  if (const void* clip = c.ClipFind(anim)) {
    const sf len = c.ClipLength(clip);
    const sf r = c.ConfigRange(clip, 0xafea2dde);
    const sf end = r < zero ? len : r;
    const Vec3 t = c.ClipTranslation(clip, float(end));
    const sf m2 = fmax_sse(fmax_sse(fabs_bits(sf(t.z)), fabs_bits(sf(t.y))), fabs_bits(sf(t.x)));
    const sf i2 = sf(1.0f) / m2;
    const sf x2 = i2 * sf(t.x), y2 = i2 * sf(t.y), z2 = i2 * sf(t.z);
    const sf travel = zero < m2 ? sqrt_ss((y2 * y2 + x2 * x2) + z2 * z2) * m2 : zero;
    if (sf(speed) > sf(F(0x38d1b717))) {
      rate = fmin_sse(fmax_sse(end * sf(speed) / dist, sf(F(0x3ea8f5c3))), sf(1.25f));
    } else {
      const sf q = fmin_sse(travel, dist) >= sf(F(0x3a83126f)) ? travel / dist : sf(1.0f);
      rate = fmin_sse(fmax_sse((q - sf(1.0f)) * sf(F(0x3f19999a)) + sf(1.0f), sf(0.5f)), sf(1.0f));
    }
  }
  c.ClipRelease();
  return float(rate);
}

void AnimToClip(WallRunAnimTo& p, WallRunAnimToCalls& c) {
  p.start = c.ActorEvent(0x2bb08463);
  sf e = c.ActorEvent(0xafea2dde);
  p.end = float(e);
  if (!(e >= sf(0.0f))) e = c.AnimLength();
  p.end = float(fmax_sse(sf(p.start), e));
  p.bone_inv = kIdentity;
  if (!(sf(F(0x38d1b717)) >= sf(p.start))) {
    if (const void* clip = c.PlayingClip())
      p.bone_inv = Inverse(c.BoneMatrix(clip, p.start));
    else
      p.start = -1.0f;
  }
  p.lines[0] = p.lines[1] = 0;
  if (const void* lines = c.LineCache()) {
    p.line_comp = c.LineComponentId(lines);
    c.LinePrepare(lines);
  } else {
    p.line_comp = 0;
  }
}

void AnimToGraphVar(const WallRunAnimTo& p, WallRunAnimToCalls& c) {
  const sf yaw = wallcrawl::util::Yaw(p.ray_vel, p.ray_n);
  c.GraphVar(0x4c4ff823, float(Clamp01((yaw - sf(-90.0f)) * sf(F(0x3bb60b61)))));
}

void AnimToOnEnter(WallRunAnimTo& p, const WallRunAnimToRequest& q, WallRunAnimToCalls& c) {
  p.l_ray_vel = q.l_ray_vel;
  p.l_ray_n = q.l_ray_n;
  p.rays_done = 0;
  p.ray[0] = 0xffff;

  // 0x142aa10; its base 0x1413870 runs State::OnEnter 0x3673ab0 and the frames before the request's target.
  p.state_flags |= 4;
  p.state_e9 = q.f21;
  p.wall_handle = c.ResolveHandle(q.wall_ref);
  AnimToFrames(p, c);
  c.MoverWallAttach(p.wall_handle);
  c.MoverFlagsSet();
  p.target_ref = q.target_ref;
  p.l_target = q.l_target;
  p.l_dir = q.l_dir;
  p.pos = c.ActorPosition();
  const Vec4& t = p.to_world.r[3];
  p.l_pos = MulDir(p.to_local,
                   {float(sf(p.pos.x) - sf(t.x)), float(sf(p.pos.y) - sf(t.y)), float(sf(p.pos.z) - sf(t.z))}, kYX,
                   kYX, kYX);
  p.l_normal = q.normal;
  p.l_fwd = V(Actor(c).r[2]);
  p.l_vel = q.l_vel;
  p.grab = p.release = 0xff;
  p.done = p.side_step = 0;
  AnimToFrames(p, c);
  AnimToGraphVar(p, c);
  const float rate = q.rate_by_speed ? AnimToRate(p, q.anim, q.speed, c) : 1.0f;
  c.AnimRequest(q.anim);
  c.AnimRate(rate);
  AnimToClip(p, c);
  c.MoverAnimDriven(true);
  c.RegisterEvents();

  if (q.fwd_from_rays) {
    p.fwd = TurnAway(p.ray_vel, p.ray_n);
    p.l_fwd = MulDir(p.to_local, p.fwd, kYX, kXY, kXY);
  }
  p.side_step = sf(F(0x3f666666)) > sf(p.ray_vel.y);
}

void AnimToMotion(WallRunAnimTo& p, float dt, WallRunAnimToCalls& c) {
  const Mat4 Bm = AnimToBasis(p);
  const sf t = c.AnimTime();
  p.done = t >= sf(p.end);
  Vec3 disp = {0.0f, 0.0f, 0.0f};
  Vec3 facing = V(Bm.r[2]);
  bool flag = false;
  if (!p.done) {
    const sf start = p.start;
    const float key = t < start ? p.start : p.end;
    const Mat4 M = t >= start ? Bm : Mul(p.bone_inv, AnimToBasis(p));
    flag = p.side_step ? SideStepMove(p, M, key, &disp, &facing, dt, c) : DirectMove(M, key, &disp, &facing, dt, c);
  } else {
    c.MoverAnimDriven(false);
    const WallRunAnimToRoot R = c.RootMotion(p.end, float(t));
    const Mat4 B = BasisFromDirPos(V(Bm.r[3]), V(Bm.r[2]), kUp);
    const Mat4& a = Actor(c);
    const sf tx = R.t.x, ty = R.t.y, tz = R.t.z;
    auto along = [&](int j) {
      return ((ty * sf((&B.r[1].x)[j]) + tx * sf((&B.r[0].x)[j])) + tz * sf((&B.r[2].x)[j]) +
              sf((&Bm.r[3].x)[j])) -
             sf((&a.r[3].x)[j]);
    };
    sf dx = along(0), dy = along(1), dz = along(2);
    facing = Rotate(V(Bm.r[2]), R.q);
    const sf eps = F(0x38d1b717);
    flag = fabs_bits(sf(R.q.x) - sf(0.0f)) > eps || fabs_bits(sf(R.q.y) - sf(0.0f)) > eps ||
           fabs_bits(sf(R.q.z) - sf(0.0f)) > eps || fabs_bits(sf(R.q.w) - sf(1.0f)) > eps;
    const WallRunProbe& W = c.Probe();
    if (W.valid) {
      const sf nx = W.normal.x, ny = W.normal.y, nz = W.normal.z;
      const sf d = (nx * dx + ny * dy) + nz * dz;
      dy = dy - ny * d;
      dx = dx - nx * d;
      dz = dz - nz * d;
      const XZn n = FlatNormal(W.normal.x, W.normal.z);
      const sf px = dx + sf(a.r[3].x), pz = dz + sf(a.r[3].z);
      const sf dist = (pz - sf(W.point.z)) * n.z + (px - sf(W.point.x)) * n.x;
      const sf lim = F(0x3ecccccd);
      if (!(dist >= lim)) {
        const sf k = lim - dist;
        dx = k * n.x + dx;
        dz = k * n.z + dz;
      }
    }
    disp = {float(dx), float(dy), float(dz)};
  }
  c.Move(disp, facing, flag);
}

void AnimToStep(WallRunAnimTo& p, float dt, WallRunAnimToCalls& c) {
  AnimToWorld(p, c);
  AnimToMotion(p, dt, c);
  const void* lines = c.LineById(p.line_comp);
  if (p.release != 0xff) {
    c.LineRelease(lines, &p.lines[0]);
    c.LineRelease(lines, &p.lines[1]);
    p.release = 0xff;
  }
  if (p.grab != 0xff) {
    const Vec3 at = p.hit;
    const sf a = c.JointHeight(0xa8a6e397), b = c.JointHeight(0xbb15a07f);
    const bool hand = a > b;
    c.LineStart(lines, &p.lines[hand], hand);
    c.LineTarget(lines, p.lines[hand], at);
    p.grab = 0xff;
  }
  AnimToLocal(p);
}

void AnimToRays(WallRunAnimTo& p, WallRunAnimToCalls& c) {
  if (p.rays_done) return;
  const Mat4 B = AnimToBasis(p);
  const sf tx = B.r[3].x, ty = B.r[3].y, tz = B.r[3].z;
  const sf vx = p.ray_vel.x, vy = p.ray_vel.y, vz = p.ray_vel.z;
  const sf half = 0.5f;
  p.hit = {float(tx + vx), float((ty + vy) + half), float(tz + vz)};
  if (c.RaysDone(p.ray)) {
    for (int i = 0; i < 3; ++i) {
      if (const void* r = c.RayResult(&p.ray[i])) {
        p.hit = c.RayHit(r);
        break;
      }
    }
    p.rays_done = 1;
  }
  if (p.rays_done) return;
  const sf nx = p.ray_n.x, ny = p.ray_n.y, nz = p.ray_n.z;
  const sf up = ty + sf(F(0x3fd47ae1));
  const Vec3 from = {float(nx * half + tx), float(up + ny * half), float(nz * half + tz)};
  const sf bx = tx - nx, by = up - ny, bz = tz - nz;
  auto ahead = [&](sf k) { return Vec3{float(k * vx + bx), float(k * vy + by), float(k * vz + bz)}; };
  const sf k3 = 1.5f;
  const Vec3 to[3] = {ahead(5.0f), ahead(3.0f), {float(k3 * vx + bx), float(by + k3 * vy), float(bz + k3 * vz)}};
  c.IssueRays(from, to, p.ray);
}

void AnimToUpdate(WallRunAnimTo& p, float dt, WallRunAnimToCalls& c) {
  if ((p.batch_flags & 2) || !(p.batch_flags & 1)) return;
  AnimToStep(p, float(sf(dt) * sf(p.time_scale)), c);
  AnimToRays(p, c);
}

void AnimToRefresh(WallRunAnimTo& p, WallRunAnimToCalls& c) {
  if ((p.batch_flags & 2) || !(p.batch_flags & 1)) return;
  AnimToFrames(p, c);
}

void AnimToOnExit(WallRunAnimTo& p, WallRunAnimToCalls& c) {
  c.BaseExit();
  c.ExitA8();
  c.MoverWallDetach();
  c.MoverFlagsClear();
  c.MoverAnimDriven(false);
  if (const void* lines = c.LineCache()) {
    c.LineRelease(lines, &p.lines[0]);
    c.LineRelease(lines, &p.lines[1]);
  }
}

void AnimToEvent(WallRunAnimTo& p, uint32_t hash, uint8_t value) {
  if (hash == 0xc2b52c3b)
    p.grab = value;
  else if (hash == 0x430d2232)
    p.release = value;
}

namespace {

constexpr MulOrder kYmXZm{true, 6}, kXYmZm{false, 6}, kXmYZm{false, 5}, kXmYmZm{false, 7};

Vec3 Sub(const Vec3& a, const Vec4& b) {
  return {float(sf(a.x) - sf(b.x)), float(sf(a.y) - sf(b.y)), float(sf(a.z) - sf(b.z))};
}

// 0x142e400.
void DriverWorld(WallRunAnimToLocal& d) {
  const Mat4& T = d.target_m;
  const sf x = d.l_target.x, y = d.l_target.y, z = d.l_target.z;
  d.target = {float((z * sf(T.r[2].x) + sf(T.r[0].x) * x) + (y * sf(T.r[1].x) + sf(T.r[3].x))),
              float((z * sf(T.r[2].y) + x * sf(T.r[0].y)) + (y * sf(T.r[1].y) + sf(T.r[3].y))),
              float((z * sf(T.r[2].z) + x * sf(T.r[0].z)) + (y * sf(T.r[1].z) + sf(T.r[3].z)))};
  d.dir = MulDir(T, d.l_dir, kYX, kYX, kYX);
  d.normal = MulDir(d.to_world, d.l_normal, kYX, kXY, kXY);
  d.cam = MulDir(T, d.l_cam, kYX, kYX, kXY);
}

// 0x14133a0: the hero's position projected onto the plane through the processor's basis along the ray normal,
// 0.5 out, into the wall run along the ray velocity.
bool DriverReEnter(WallRunAnimToLocal& d, const WallRunProbe& W, const WallRunReentryTm& tm,
                   WallRunAnimToLocalCalls& c) {
  const Mat4 B = AnimToBasis(c.ProcessorById(d.proc_id));  // vf26 0x142d460
  const Vec3 n = MulDir(d.to_world, d.l_ray_n, kXY, kXY, kXY);
  const Vec3 P = c.Position();
  const sf nx = n.x, ny = n.y, nz = n.z, half = 0.5f;
  const sf tx = B.r[3].x, ty = B.r[3].y, tz = B.r[3].z;
  const sf dx = sf(P.x) - tx, dy = sf(P.y) - ty, dz = sf(P.z) - tz;
  const sf dot = (dy * ny + dx * nx) + dz * nz;
  const Vec3 point = {float((dx - nx * dot) + (tx - nx * half)), float((dy - ny * dot) + (ty - ny * half)),
                      float((dz - nz * dot) + (tz - nz * half))};
  WallRunReentryOptions o;
  o.anim = d.anim2;
  o.speed = sf(0.0f) < sf(d.speed) ? d.speed : -1.0f;
  o.dir = MulDir(d.to_world, d.l_ray_vel, kXmY, kXY, kXY);
  o.keep_clip = d.anim2 == d.anim;
  o.use_dir = 1;
  o.flatten = 1;
  return ReEnter(point, n, d.wall_handle, {-n.x, -n.y, -n.z}, &o, W, tm, c);
}

}  // namespace

void AnimToDriverFrames(WallRunAnimToLocal& d, WallRunAnimToLocalCalls& c) {
  BaseFrame(d, c);
  Mat4 x;
  Vec3 sc;
  const bool ok = c.RefTransform(d.target_ref, &x, &sc);
  WallFrameOf(ok ? &x : nullptr, sc, &d.target_m, &d.target_inv);
  DriverWorld(d);
}

void AnimToDriverOnEnter(WallRunAnimToLocal& d, const WallRunAnimToRequest& q, WallRunAnimToLocalCalls& c) {
  BaseOnEnter(d, q.f21, q.wall_ref, q.point, q.normal, c, [&] { AnimToDriverFrames(d, c); });
  d.target_ref = q.target_ref;
  d.l_target = q.l_target;
  d.l_dir = q.l_dir;
  d.l_normal = q.normal;
  d.anim = q.anim;
  d.keep_height = 0;
  d.camera = q.camera != 0;
  AnimToDriverFrames(d, c);
  d.enter_inv = d.target_inv;
  d.proc_id = c.ProcessorId();
  c.CameraEnter();
  d.curve = 0;
  if (d.camera) {
    const Vec3 p = c.CameraPosition(), v = c.CameraPivot();
    d.cam = {float(sf(p.x) - sf(v.x)), float(sf(p.y) - sf(v.y)), float(sf(p.z) - sf(v.z))};
    d.l_cam = MulDir(d.target_inv, d.cam, kYX, kXY, kXY);
    c.CameraFollow(d.cam);
    c.RegisterEvent();
  } else {
    c.CameraHold();
  }
  const sf back = 0.3f;  // vf28 0x142e070; OnEnter skips the push at or below 1e-4
  c.CameraBack({float(back * sf(d.normal.x)), float(back * sf(d.normal.y)), float(back * sf(d.normal.z))});
  d.anim2 = q.anim2;
  d.l_ray_n = q.l_ray_n;
  d.l_ray_vel = q.l_ray_vel;
  d.speed = q.speed;
}

void AnimToDriverOnExit(WallRunAnimToLocalCalls& c) {
  c.BaseExit();
  c.AbilityUnlock();
  c.Cache2d8Exit();
  c.CameraExit();
}

void AnimToDriverCamera(WallRunAnimToLocal& d, WallRunAnimToLocalCalls& c) {
  const WallRunAnimTo& p = c.Remote();
  const Mat4 B = AnimToBasis(p);
  const sf bx = B.r[3].x, by = B.r[3].y, bz = B.r[3].z;
  const sf ox = d.cam.x, oy = d.cam.y, oz = d.cam.z;
  const sf top = d.keep_height ? by : fmax_sse(by, oy);
  if (!((d.curve >> 24) && c.CameraCurveLive(d.curve))) {
    const sf mid = fmin_sse(fmax_sse(by, oy), top);
    const sf nx = d.normal.x, ny = d.normal.y, nz = d.normal.z;
    const sf dx = bx - ox, dy = mid - oy, dz = bz - oz;
    const sf dot = (dx * nx + dy * ny) + dz * nz;
    const sf ax = nx * dot, ay = ny * dot, az = nz * dot;
    const sf lim = 0.1f;
    const Mat4& I = d.target_inv;
    const Vec4& t = d.target_m.r[3];
    auto local = [&](const Vec3& q, MulOrder mx, MulOrder my, MulOrder mz) { return MulDir(I, Sub(q, t), mx, my, mz); };
    const Vec3 at = {float(bx), float(mid), float(bz)}, up = {float(bx), float(top), float(bz)};
    // comiss / ja: NaN products take the three-point curve.
    if ((fabs_bits(ax) > lim || fabs_bits(ay) > lim || fabs_bits(az) > lim) &&
        (ay * ny + nx * ax) + nz * az > sf(0.2f)) {
      const sf ex = dx - ax, ey = dy - ay, ez = dz - az, zero = 0.0f;
      const sf m = fmax_sse(fmax_sse(fabs_bits(ey), fabs_bits(ez)), fabs_bits(ex));
      const sf inv = sf(1.0f) / m;
      const sf a = ex * inv, b = ey * inv, e = ez * inv;
      const sf len = zero < m ? sqrt_ss((b * b + a * a) + e * e) * m : zero;
      const sf r = fmax_sse(len - sf(1.5f), zero);
      const sf l2 = (ey * ey + ex * ex) + ez * ez;
      const sf k = r / sqrt_ss(l2);
      const bool tiny = l2 < sf(1e-15f);
      const Vec3 off = {float((tiny ? r : k * ex) + (ox + ax)), float((tiny ? zero : k * ey) + (oy + ay)),
                        float((tiny ? zero : k * ez) + (az + oz))};
      const Vec3 pts[4] = {local(d.cam, kXY, kXY, kXY), local(off, kXY, kYX, kXY), local(at, kYmXZm, kXYmZm, kXY),
                           local(up, kYmXZm, kXmYZm, kXmY)};
      d.curve = c.CameraCurveNew(pts, 4);
    } else {
      const Vec3 pts[3] = {local(d.cam, kYmXZm, kYmXZm, kYX), local(at, kYmXZm, kYmXZm, kYX),
                           local(up, kYmXZm, kYmXZm, kXY)};
      d.curve = c.CameraCurveNew(pts, 3);
    }
  }
  float length, phase;
  if (!c.ClipLayer(d.anim, &length, &phase)) return;
  const ledge::CurveXform* curve = c.CameraCurve(d.curve);
  const sf end = p.end, t = sf(length) * sf(phase), zero = 0.0f;
  sf u = 0.0f;
  bool there;
  if (fabs_bits(end) > sf(0.0001f)) {
    u = fmin_sse(fmax_sse(t / end, zero), sf(1.0f));
    there = u.v == 1.0f;
  } else if (!(t >= zero)) {
    there = false;
  } else {
    there = t > zero;
    u = 0.5f;
  }
  Vec3 pos;
  if (there) {
    pos = c.Position();
  } else if (curve) {
    const ledge::Curve& cv = curve->curve;
    const sf length_c = cv.samples ? cv.samples[cv.nsamples - 1] : 0.0f;  // 0x310ec80
    const Vec3 q = ledge::Eval(cv, zip::CurveAdvance(cv, 0.0f, float(u * length_c), false, nullptr));
    const Mat4& m = curve->m;
    const sf qx = q.x, qy = q.y, qz = q.z;
    const sf cx = (qy * m.r[1].x + qx * m.r[0].x) + (qz * m.r[2].x + m.r[3].x);
    const sf cy = (qy * m.r[1].y + qx * m.r[0].y) + (qz * m.r[2].y + m.r[3].y);
    const sf cz = (qy * m.r[1].z + qx * m.r[0].z) + (qz * m.r[2].z + m.r[3].z);
    const Mat4& T = d.target_m;
    pos = {float((cz * T.r[2].x + cx * T.r[0].x) + (cy * T.r[1].x + T.r[3].x)),
           float((cz * T.r[2].y + cx * T.r[0].y) + (cy * T.r[1].y + T.r[3].y)),
           float((cz * T.r[2].z + cx * T.r[0].z) + (cy * T.r[1].z + T.r[3].z))};
  } else {
    pos = {float((bx - ox) * u + ox), float((top - oy) * u + oy), float((bz - oz) * u + oz)};
  }
  c.CameraMove(pos);
}

bool AnimToDriverCheckTransitions(WallRunAnimToLocal& d, const WallRunProbe& W, const WallRunReentryTm& tm,
                                  WallRunAnimToLocalCalls& c) {
  const bool near = c.AnimNearEnd(0.025f);
  const bool done = (d.anim2 == d.anim || d.anim2 == 0) && c.Remote().done;
  if (!near && !done) return false;
  if (DriverReEnter(d, W, tm, c)) return true;
  const Vec3 n = MulDir(d.to_world, d.l_ray_n, kXY, kXY, kXY);
  const Vec3 v = MulDir(d.to_world, d.l_ray_vel, kXY, kXmYmZm, kXmYmZm);
  return c.TryJump(v, n, true, true);
}

void AnimToDriverUpdate(WallRunAnimToLocal& d, WallRunAnimToLocalCalls& c) {
  if ((d.batch_flags & 2) || !(d.batch_flags & 1)) return;
  AnimToDriverFrames(d, c);
}

}  // namespace msm2::wallrun
