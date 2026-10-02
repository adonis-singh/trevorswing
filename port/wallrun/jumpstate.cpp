// HeroStateWallRunJumpLocal: OnEnter 0x141afb0, OnExit 0x141b5a0, batches 0x141b790 / 0x141b990, motion 0x141ba30,
// CheckTransitions 0x141b0d0 with 0x141bf00, vf19 0x141b5f0.
// Every product and sum is in the original's instruction order (operand order decides which NaN survives).
#include "msm2/wallrun.h"
#include "msm2/wallrun_base.h"
#include "msm2/wallrun_jumpstate.h"

namespace msm2::wallrun {

namespace {

float F(uint32_t bits) { return __builtin_bit_cast(float, bits); }

// Rows of the wall frame applied to a direction, as 0x141b5f0 does.
Vec3 FrameDir(const Mat4& m, const Vec3& v) {
  const sf x = v.x, y = v.y, z = v.z;
  return {float((y * sf(m.r[1].x) + x * sf(m.r[0].x)) + z * sf(m.r[2].x)),
          float((x * sf(m.r[0].y) + y * sf(m.r[1].y)) + z * sf(m.r[2].y)),
          float((x * sf(m.r[0].z) + y * sf(m.r[1].z)) + z * sf(m.r[2].z))};
}

// 0x141bf00: moving along grav_dir and the remote's landing time under 0.03 or the actor within 0.2 of its
// landing plane (NaN counts as within).
bool Landed(const WallRunJumpLocal& d, WallRunJumpLocalCalls& c) {
  const WallRunJumpRemote& r = c.RemoteComponent();
  const sf nx = d.grav_dir.x, ny = d.grav_dir.y, nz = d.grav_dir.z;
  const sf mx = -nx, my = -ny, mz = -nz;
  const sf plane = ((my * sf(r.pred.land.y)) + (mx * sf(r.pred.land.x))) + mz * sf(r.pred.land.z);
  const Vec3 P = c.Position();
  if (!(((sf(d.vel.y) * ny) + (sf(d.vel.x) * nx)) + sf(d.vel.z) * nz > sf(0.0f))) return false;
  if (sf(0.03f) > sf(r.pred.timeToLand)) return true;
  const sf e = (((my * sf(P.y)) + (mx * sf(P.x))) + mz * sf(P.z)) - plane;
  return !(e >= sf(0.2f));
}

}  // namespace

bool JumpCheckTransitions(WallRunJumpLocal& d, const WallRunProbe& W, const WallRunReentryTm& tm,
                          WallRunJumpLocalCalls& c) {
  if (Landed(d, c)) {
    if (!W.valid) return c.Fall();
    const sf nx = W.normal.x, ny = W.normal.y, nz = W.normal.z;
    static const Mat4 kIdentity = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
    const Mat4* A = c.ActorMatrix();
    const Mat4& M = A ? *A : kIdentity;
    const sf ox = M.r[3].x, oy = M.r[3].y, oz = M.r[3].z;
    const sf n2 = ((nx * nx) + (ny * ny)) + nz * nz;
    const sf num = (((sf(W.point.x) - ox) * nx) + ((sf(W.point.y) - oy) * ny)) + ((sf(W.point.z) - oz) * nz);
    const sf q = num / n2;
    const sf s = sf(F(0x26901d7d)) < fabs_bits(n2) ? q : sf(0.0f);
    sf px = nx * s + ox, py = ny * s + oy, pz = nz * s + oz;
    // The mover velocity along the wall, scaled to its horizontal speed (at least 8).
    const Vec3 V = c.MoverVelocity();
    sf vx = V.x, vy = V.y, vz = V.z;
    const sf hm = fmax_sse(fabs_bits(vx), fabs_bits(vz));
    const sf inv = sf(1.0f) / hm;
    const sf xs = vx * inv, zs = vz * inv;
    const sf dp = ((vx * nx) + (vy * ny)) + (vz * nz);
    vx = vx - dp * nx;
    vz = vz - dp * nz;
    vy = vy - dp * ny;
    const sf hl = sf(0.0f) < hm ? sqrt_ss((zs * zs) + (xs * xs)) * hm : sf(0.0f);
    const sf sp = fmax_sse(hl, sf(8.0f));
    const sf l2 = ((vy * vy) + (vx * vx)) + vz * vz;
    const sf k = sp / sqrt_ss(l2);
    const bool tiny = l2 < sf(F(0x26901d7d));
    const sf wx = tiny ? sp : k * vx, wy = tiny ? sf(0.0f) : k * vy, wz = tiny ? sf(0.0f) : k * vz;
    const sf it = sf(1.0f) / sf(c.FrameRate());
    px = (it * wx) + px;
    py = (it * wy) + py;
    pz = (it * wz) + pz;
    const sf m = fmax_sse(fmax_sse(fabs_bits(wy), fabs_bits(wz)), fabs_bits(wx));
    WallRunReentryOptions o;
    o.dir = {float(wx), float(wy), float(wz)};
    if (m > sf(0.0f)) {
      const sf r = sf(1.0f) / m;
      const sf ay = wy * r, az = wz * r, ax = wx * r;
      const sf rr = sf(1.0f) / sqrt_ss(((ay * ay) + (ax * ax)) + az * az);
      o.dir = {float(ax * rr), float(ay * rr), float(az * rr)};
    }
    o.anim = d.f1d8;
    o.use_dir = 1;
    o.flatten = 1;
    const Vec3 fwd = {M.r[2].x, M.r[2].y, M.r[2].z};
    if (ReEnter({float(px), float(py), float(pz)}, W.normal, W.wall_handle, fwd, &o, W, tm, c)) return true;
  }
  if (Landed(d, c)) return false;
  if (!c.InPhase()) return false;
  if (sf(0.12f) >= sf(d.fall_time)) return false;
  return c.Fall();
}

Vec3 JumpMotion(WallRunJumpLocal& d, float dt_, WallRunJumpLocalCalls& c) {
  const sf dt = dt_;
  const sf nx = d.grav_dir.x, ny = d.grav_dir.y, nz = d.grav_dir.z;
  {
    const sf vx = d.vel.x, vy = d.vel.y, vz = d.vel.z;
    if (((vx * nx) + (vy * ny)) + nz * vz > sf(-0.0f)) d.grav = d.grav_down;
  }
  const sf g = d.grav;
  const sf ox = d.vel.x, oy = d.vel.y, oz = d.vel.z;
  const sf vx = (nx * g) * dt + ox, vy = (g * ny) * dt + oy, vz = (g * nz) * dt + oz;
  d.vel = {float(vx), float(vy), float(vz)};
  Vec3 out = {float(((vx + ox) * sf(0.5f)) * dt), float(((oy + vy) * sf(0.5f)) * dt),
              float(((oz + vz) * sf(0.5f)) * dt)};
  if (((vy * ny) + (vx * nx)) + vz * nz > sf(0.0f)) {
    const WallRunJumpRemote& r = c.Remote();
    if (r.pred.hit) {
      const sf mx = -nx, my = -ny, mz = -nz;
      const sf plane = ((my * sf(r.pred.land.y)) + (mx * sf(r.pred.land.x))) + mz * sf(r.pred.land.z);
      const Vec3 P = c.Position();
      const sf dist = (((my * sf(P.y)) + (mx * sf(P.x))) + mz * sf(P.z)) - plane;
      const sf px = out.x, py = out.y, pz = out.z;
      const sf proj = ((px * nx) + (py * ny)) + nz * pz;
      if (proj > dist) {
        const sf n2 = ((nx * nx) + (ny * ny)) + nz * nz;
        const sf q = proj / n2;
        const sf s = sf(F(0x26901d7d)) < fabs_bits(n2) ? q : sf(0.0f);
        const sf ax = s * nx, ay = s * ny, az = s * nz;
        const sf a2 = ((ay * ay) + (ax * ax)) + az * az;
        const sf k = dist / sqrt_ss(a2);
        const bool tiny = a2 < sf(F(0x26901d7d));
        out.x = float((tiny ? dist : k * ax) + (px - proj * nx));
        out.y = float((py - proj * ny) + (tiny ? sf(0.0f) : k * ay));
        out.z = float((pz - proj * nz) + (tiny ? sf(0.0f) : k * az));
      }
    }
  }
  const Mat4& q = d.to_local;
  d.l_vel = {float((vy * sf(q.r[1].x) + vx * sf(q.r[0].x)) + vz * sf(q.r[2].x)),
             float((vx * sf(q.r[0].y) + vy * sf(q.r[1].y)) + vz * sf(q.r[2].y)),
             float((vx * sf(q.r[0].z) + vy * sf(q.r[1].z)) + vz * sf(q.r[2].z))};
  return out;
}

void JumpFrame(WallRunJumpLocal& d, WallRunJumpLocalCalls& c) {
  Mat4 x;
  Vec3 s;
  const bool ok = c.WallTransform(d.wall_handle, &x, &s);
  WallFrameOf(ok ? &x : nullptr, s, &d.to_world, &d.to_local);
  d.grav_dir = FrameDir(d.to_world, d.l_grav_dir);
  d.vel = FrameDir(d.to_world, d.l_vel);
}

void JumpOnEnter(WallRunJumpLocal& d, const WallRunJumpEnterRequest& q, WallRunJumpLocalCalls& c) {
  BaseOnEnter(d, q.f21, q.wall_ref, q.point, q.normal, c, [&] { JumpFrame(d, c); });
  d.l_vel = q.vel;
  d.l_grav_dir = {-q.normal.x, -q.normal.y, -q.normal.z};
  d.grav = q.grav;
  d.grav_down = q.grav_down;
  d.f1d8 = q.f48;
  d.fall_time = 0.0f;
  JumpFrame(d, c);
  c.CameraJumpEnter();
  d.msgdesc = c.MessageDesc("HeroStateWallRunJumpAction");
  d.update_desc = c.MessageDesc("HeroStateWallRunJumpUpdate");
}

void JumpOnExit(WallRunJumpLocalCalls& c) {
  c.BaseExit();
  c.AbilityUnlock();
  c.Cache2d8Exit();
  c.CameraJumpExit();
}

void JumpUpdate(WallRunJumpLocal& d, float dt, WallRunJumpLocalCalls& c) {
  if ((d.batch_flags & 2) || !(d.batch_flags & 1)) return;
  const sf t = sf(dt) * sf(d.time_scale);
  const Vec3 disp = JumpMotion(d, float(t), c);
  const Mat4* m = c.ActorMatrix();
  c.SendJumpAction(disp, m ? Vec3{m->r[2].x, m->r[2].y, m->r[2].z} : Vec3{0.0f, 0.0f, 1.0f}, d.grav);
  d.fall_time = c.InPhase() ? float(t + sf(d.fall_time)) : 0.0f;
}

void JumpRefresh(WallRunJumpLocal& d, WallRunJumpLocalCalls& c) {
  if ((d.batch_flags & 2) || !(d.batch_flags & 1)) return;
  JumpFrame(d, c);
}

}  // namespace msm2::wallrun
