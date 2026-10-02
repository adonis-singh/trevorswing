// HeroStateWallRunCornerSling: TransitionWallRunCornerSling 0x1128820 with the request fill 0x1342840 / 0x13427f0,
// the request ctor 0x1341f30, OnEnter 0x1341a70 with the setup 0x1342010, OnExit 0x1341db0, the frames 0x13423b0 /
// 0x1342550, the motion 0x1342a50 with the web line and arm 0x1342ea0, the batches 0x1341e40 / 0x1341eb0;
// HeroStateWallRunCornerSlingLocal: OnEnter 0x13431b0 (frames 0x13439b0 / 0x1343b50), CheckTransitions 0x1343370,
// OnExit 0x1343610, the camera batch 0x13436e0. Every product and sum is in the original's instruction order.
#include <cstring>

#include "msm2/abilities_swing_corner.h"
#include "msm2/state_ground_jump.h"
#include "msm2/wallrun.h"
#include "msm2/wallrun_base.h"
#include "msm2/wallrun_cornersling.h"

namespace msm2::wallrun {

namespace {

float F(uint32_t bits) { return __builtin_bit_cast(float, bits); }

const Mat4 kIdentity = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
constexpr MulOrder kYXmmm{true, 7};

bool Run(uint8_t batch_flags) { return !(batch_flags & 2) && (batch_flags & 1); }

// ucomiss against 0 with jne only: a NaN component counts as zero.
bool Zero(const Vec3& v) { return !(v.x < 0 || v.x > 0) && !(v.y < 0 || v.y > 0) && !(v.z < 0 || v.z > 0); }

Vec3 Negated(const Vec3& v) { return {-v.x, -v.y, -v.z}; }

// The horizontal length scaled by max(|x|, |z|); 0 unless that is above 0.
sf HorizontalLength(const Vec3& v) {
  const sf x = v.x, z = v.z;
  const sf m = fmax_sse(fabs_bits(x), fabs_bits(z));
  const sf s = sf(1.0f) / m;
  const sf zs = s * z, xs = s * x;
  const sf h = sqrt_ss(zs * zs + xs * xs) * m;
  return sf(0.0f) < m ? h : sf(0.0f);
}

}  // namespace

WallRunCornerSlingData NewCornerSlingData(uint32_t type_id) {
  WallRunCornerSlingData q;
  std::memset(&q, 0, sizeof q);
  q.type = type_id;
  q.size = 0x50;
  return q;
}

bool TransitionCornerSling(const Vec3& vel_dir, const Vec3& dir, const Vec3& w3bc, bool force, uint32_t type_id,
                           WallRunCornerSlingTransitionCalls& c) {
  if (c.Blocked()) return false;
  const Vec3 d = Zero(w3bc) ? Negated(dir) : w3bc;
  const Vec3 s = c.Stick();
  const sf stick = (sf(s.y) * dir.y + sf(dir.x) * s.x) + sf(s.z) * dir.z;
  const bool back = !(stick >= F(0xbf19999a));
  const bool jump = c.JumpAnalog() || c.JumpPressed();
  if (!back && !jump && !force) return false;
  const uint32_t handle = c.WallHandle();

  WallRunCornerSlingData q = NewCornerSlingData(type_id);
  q.wall_ref = c.WallRef(handle);
  sf bx = dir.x, by = dir.y, bz = dir.z;
  const sf vx = vel_dir.x, vy = vel_dir.y, vz = vel_dir.z;
  if ((by * vy + vx * bx) + vz * bz >= F(0x3e4ccccd)) {
    const XZn h = FlatNormal(vx, vz);
    const sf k = h.x * bx + bz * h.z;
    bz = bz - k * h.z;
    bx = bx - h.x * k;
    const sf m = fmax_sse(fmax_sse(fabs_bits(bz), fabs_bits(by)), fabs_bits(bx));
    if (m > sf(0.0f)) {
      const sf r = sf(1.0f) / m;
      const sf ys = by * r, zs = bz * r, xs = bx * r;
      const sf n = sf(1.0f) / sqrt_ss((ys * ys + xs * xs) + zs * zs);
      bx = n * xs, by = n * ys, bz = n * zs;
    }
  }
  q.dir = c.ToEntity({float(bx), float(by), float(bz)}, handle);
  q.vel_dir = c.ToEntity(vel_dir, handle);
  q.sling = c.ToEntityRef(d, q.wall_ref);
  if (!c.Request(q)) return false;
  if (!c.TmE38()) c.ConsumeJump();
  return true;
}

void CornerSlingToWorld(WallRunCornerSling& p) {
  const Mat4& m = p.to_world;
  p.vel_dir = MulDir(m, p.l_vel_dir, kYXm, kXY, kXY);
  p.dir = MulDir(m, p.l_dir, kXY, kXY, kXY);
  p.sling = MulDir(m, p.l_sling, kYX, kYX, kYX);
  const sf x = p.l_point.x, y = p.l_point.y, z = p.l_point.z;
  p.point = {float((z * sf(m.r[2].x) + x * sf(m.r[0].x)) + (y * sf(m.r[1].x) + sf(m.r[3].x))),
             float((z * sf(m.r[2].y) + x * sf(m.r[0].y)) + (y * sf(m.r[1].y) + sf(m.r[3].y))),
             float((z * sf(m.r[2].z) + x * sf(m.r[0].z)) + (y * sf(m.r[1].z) + sf(m.r[3].z)))};
}

void CornerSlingFrames(WallRunCornerSling& p, WallRunCornerSlingCalls& c) {
  BaseFrame(p, c);
  CornerSlingToWorld(p);
}

void CornerSlingSetup(WallRunCornerSling& p, WallRunCornerSlingCalls& c) {
  const void* clip = c.PlayingClip();
  sf r = c.ConfigRange(clip, 0xc2b52c3bu);
  p.line_from = float(r >= sf(0.0f) ? r : sf(c.ClipLength(clip)) * F(0x3e4ccccd));
  r = c.ConfigRange(clip, 0x430d2232u);
  p.line_to = float(r >= sf(0.0f) ? r : sf(c.ClipLength(clip)) * F(0x3f4ccccd));
  r = c.ConfigRange(clip, 0x3bff28c9u);
  p.anim_end = r < sf(0.0f) ? F(0x7149f2ca) : float(r);

  const Vec3 t = c.ClipRoot();
  const Mat3 b = BasisFromDir(p.vel_dir, {0.0f, 1.0f, 0.0f});
  auto root = [&](int j) {
    return (sf(t.y) * (&b.r[1].x)[j] + sf(t.x) * (&b.r[0].x)[j]) + sf(t.z) * (&b.r[2].x)[j];
  };
  const sf wx = root(0), wy = root(1), wz = root(2);
  const Vec3& v = p.vel_dir;
  const Vec3& d = p.dir;
  const sf dv = fabs_bits((wy * v.y + wx * v.x) + wz * v.z);
  const sf dd = fabs_bits((wy * d.y + sf(d.x) * wx) + wz * d.z);
  const sf five = F(0x40a00000);
  p.gain_dir = float(fmin_sse(five / dd, five));
  p.gain_vel = float(fmin_sse(five / dv, five));

  const Vec3 pos = c.ActorPosition();
  const sf half = F(0x3f000000);
  p.point.y = float(((sf(pos.y) + F(0x40200000)) - d.y) - half * v.y);
  p.point.z = float((sf(pos.z) - d.z) - half * v.z);
  p.point.x = float((sf(pos.x) - d.x) - half * v.x);
  const Vec4& o = p.to_world.r[3];
  const Vec3 rel = {float(sf(p.point.x) - o.x), float(sf(p.point.y) - o.y), float(sf(p.point.z) - o.z)};
  p.l_point = MulDir(p.to_local, rel, kYX, kYX, kYX);
}

void CornerSlingOnEnter(WallRunCornerSling& p, const WallRunCornerSlingData& q, WallRunCornerSlingCalls& c) {
  p.state_flags |= 4;
  p.state_e9 = q.f21;
  p.wall_handle = c.ResolveHandle(q.wall_ref);
  p.l_dir = q.dir;
  p.l_vel_dir = q.vel_dir;
  p.l_sling = Zero(q.sling) ? Negated(p.l_dir) : q.sling;
  p.line = 0;
  CornerSlingFrames(p, c);
  c.MoverWallAttach(p.wall_handle);
  c.ArmAngle(0.5f);
  c.AnimRequest(0xc492023u);
  const sf h = HorizontalLength(c.MoverVelocity());
  const sf k = fmin_sse(fmax_sse((h - F(0x41c80000)) * F(0x3d4ccccd), sf(0.0f)), sf(1.0f));
  c.AnimRate(float(k * F(0x3e800000) + sf(1.0f)));
  c.A8Enter();
  c.MoverFlagsSet();
  CornerSlingSetup(p, c);
  const float fov = c.CameraFov();
  if (c.HasCamera180()) c.CameraCorner(-fov);
  c.SoundEvent(0x533f85e1u);
}

void CornerSlingOnExit(WallRunCornerSling& p, WallRunCornerSlingCalls& c) {
  c.BaseExit();
  c.A8Exit();
  c.MoverFlagsClear();
  CornerSlingArm(p, true, c);
  c.MoverWallDetach();
}

void CornerSlingArm(WallRunCornerSling& p, bool release, WallRunCornerSlingCalls& c) {
  if (!c.HasGraph()) return;
  const sf t = c.LayerTime();
  if (release || !(t >= sf(p.line_from)) || t > sf(p.line_to)) {
    if (p.line != 0 && c.HasWebLines()) {
      c.LineRelease(&p.line);
      p.line = 0;
    }
  } else if (p.line == 0 && c.HasWebLines() && c.HasCache80()) {
    const bool right = !((sf(p.dir.z) * p.vel_dir.x - sf(p.vel_dir.z) * p.dir.x) > sf(0.0f));
    c.LineStart(&p.line, right);
    c.LineTarget(p.line, p.wall_handle, p.point);
  }
  const Vec3 pos = c.ActorPosition();
  sf dx = sf(p.point.x) - pos.x;
  sf dy = sf(p.point.y) - (sf(pos.y) + F(0x3fd9999a));
  sf dz = sf(p.point.z) - pos.z;
  const sf m = fmax_sse(fmax_sse(fabs_bits(dz), fabs_bits(dy)), fabs_bits(dx));
  if (m > sf(0.0f)) {
    const sf s = sf(1.0f) / m;
    const sf ys = s * dy, zs = s * dz, xs = s * dx;
    const sf r = sf(1.0f) / sqrt_ss((ys * ys + xs * xs) + zs * zs);
    dx = r * xs, dy = r * ys, dz = r * zs;
  }
  const sf m2 = fmax_sse(fabs_bits(dz), fabs_bits(dx));
  const sf s2 = sf(1.0f) / m2;
  const sf zs = dz * s2, xs = dx * s2;
  const sf h = sf(0.0f) < m2 ? sqrt_ss(zs * zs + xs * xs) * m2 : sf(0.0f);
  const sf a = Atan2(float(dy), float(h));
  c.ArmAngle(float(fmin_sse(fmax_sse(a * F(0xbf22f983) - F(0xbf000000), sf(0.0f)), sf(1.0f))));
}

void CornerSlingMotion(WallRunCornerSling& p, WallRunCornerSlingCalls& c) {
  const Mat4* am = c.ActorMatrix();
  const Mat4& m = am ? *am : kIdentity;
  const Vec3 w3 = MulDir(m, c.GraphVelocity(), kYXmmm, kYXmmm, kYXmmm);
  const sf wx = w3.x, wy = w3.y, wz = w3.z;
  const sf tiny = F(0x26901d7d);

  const sf dx = p.dir.x, dy = p.dir.y, dz = p.dir.z;
  const sf dd = (dx * dx + dy * dy) + dz * dz;
  const sf kd = tiny < fabs_bits(dd) ? ((dy * wy + dx * wx) + dz * wz) / dd : sf(0.0f);
  const sf g = p.gain_dir;
  const sf ax = (dx * kd) * g, ay = (dy * kd) * g, az = (dz * kd) * g;
  const sf am3 = fmax_sse(fmax_sse(fabs_bits(az), fabs_bits(ay)), fabs_bits(ax));
  const sf s = sf(1.0f) / am3;
  const sf ays = s * ay, axs = s * ax, azs = s * az;
  const sf len = sf(0.0f) < am3 ? sqrt_ss((ays * ays + axs * axs) + azs * azs) * am3 : sf(0.0f);
  const sf sd = len * ((dy * ay + dx * ax) + dz * az >= sf(0.0f) ? sf(-1.0f) : sf(1.0f));

  const sf sx = p.sling.x, sy = p.sling.y, sz = p.sling.z;
  const sf ss = (sx * sx + sy * sy) + sz * sz;
  const sf q = sd / sqrt_ss(ss);
  const sf vx = p.vel_dir.x, vy = p.vel_dir.y, vz = p.vel_dir.z;
  const sf vv = (vx * vx + vy * vy) + vz * vz;
  const sf kv = tiny < fabs_bits(vv) ? ((vy * wy + vx * wx) + vz * wz) / vv : sf(0.0f);
  const sf gv = p.gain_vel;
  const bool small = ss < tiny;
  const Vec3 out = {float((small ? sd : sx * q) + (vx * kv) * gv), float((small ? sf(0.0f) : sy * q) + (vy * kv) * gv),
                    float((small ? sf(0.0f) : sz * q) + (vz * kv) * gv)};
  Vec3 facing = p.sling;
  const uint8_t turned = c.Facing(&facing, {p.sling, 100000.0f, 0.0f, F(0x7149f2ca), 1, 1, 1});
  c.Move(out, facing, turned);
  CornerSlingArm(p, false, c);
}

void CornerSlingUpdate(WallRunCornerSling& p, WallRunCornerSlingCalls& c) {
  if (Run(p.batch_flags)) CornerSlingMotion(p, c);
}

void CornerSlingRefresh(WallRunCornerSling& p, WallRunCornerSlingCalls& c) {
  if (Run(p.batch_flags)) CornerSlingFrames(p, c);
}

bool CornerSlingClipDone(WallRunCornerSlingCalls& c) { return c.AnimNearEnd(F(0x3cb60b61)); }

bool CornerSlingTimeUp(const WallRunCornerSling& p, WallRunCornerSlingCalls& c) {
  return sf(c.TimeInPhase()) >= sf(p.anim_end);
}

void CornerSlingLocalOnEnter(WallRunCornerSlingLocal& d, const WallRunCornerSlingData& q,
                             WallRunCornerSlingLocalCalls& c) {
  d.state_flags |= 4;
  d.state_e9 = q.f21;
  d.drv_100 = q.f21;
  d.wall_handle = c.ResolveHandle(q.wall_ref);
  d.l_dir = q.dir;
  d.l_vel_dir = q.vel_dir;
  d.l_sling = Zero(q.sling) ? Negated(d.l_dir) : q.sling;
  BaseFrame(d, c);
  const Mat4& m = d.to_world;
  d.vel_dir = MulDir(m, d.l_vel_dir, kYX, kXY, kXY);
  d.dir = MulDir(m, d.l_dir, kYX, kXY, kYX);
  d.sling = MulDir(m, d.l_sling, kXY, kXY, kXY);
  c.CameraCorner(true);
  d.speed = float(HorizontalLength(c.MoverVelocity()));
}

bool CornerSlingCheckTransitions(const WallRunCornerSlingLocal& d, const WallRunCornerSling& p, uint32_t jump_type_id,
                                 WallRunCornerSlingCalls& pc, WallRunCornerSlingLocalCalls& c) {
  const bool done = CornerSlingClipDone(pc);
  if (!done && !CornerSlingTimeUp(p, pc)) return false;
  if (c.TryWallRun()) return true;
  if (!done) return false;
  const XZn n = FlatNormal(d.sling.x, d.sling.z);
  const Vec3 hd = {float(n.x), 0.0f, float(n.z)};
  const WallRunCornerSlingJump j = c.CornerJump();
  const sf speed = d.speed;
  sf hs = fmax_sse(fmin_sse(fmax_sse(speed - j.out_boost_cap, sf(0.0f)), sf(j.out_boost)) + speed,
                   sf(j.out_floor));
  const sf inv = sf(1.0f) / sf(j.time_to_peak);
  const sf vy = (sf(j.jump_height) + sf(j.jump_height)) * inv;
  const float grav = c.HeroGravity();
  Vec3 carry{0.0f, 0.0f, 0.0f};
  Vec3 pv;
  if (c.PlatformVelocity(&pv)) {
    const sf dot = (sf(pv.y) * hd.y + sf(pv.x) * hd.x) + sf(pv.z) * hd.z;
    hs = fmax_sse(dot + hs, hs * F(0x3e800000));
    const sf dot2 = (sf(pv.x) * hd.x + sf(pv.y) * hd.y) + sf(pv.z) * hd.z;
    carry = {float(sf(pv.x) - dot2 * hd.x), float(sf(pv.y) - dot2 * hd.y), float(sf(pv.z) - dot2 * hd.z)};
  }
  state::FallData jd = state::JumpDataBase(jump_type_id);
  jd.dir = abilities::JumpDataDirection(hd, {0.0f, 1.0f, 0.0f});
  jd.type = 0x14;  // 0x12df2d0
  jd.hspeed = float(hs);
  jd.f40 = carry;
  jd.anim = 0x33c1afddu;
  jd.f74 = 1.0f;
  jd.vy = float(vy);
  jd.gravity = float(inv * vy);
  jd.jumpGravity = grav;
  return c.RequestJump(jd);
}

void CornerSlingLocalOnExit(WallRunCornerSlingLocalCalls& c) {
  c.BaseLocalExit();
  c.CameraCorner(false);
  c.SoundEvent(0x9b03dc44u);
}

void CornerSlingCamera(WallRunCornerSlingLocal& d, WallRunCornerSlingLocalCalls& c) {
  if (!Run(d.batch_flags) || !(sf(c.TimeInState()) > sf(F(0x3d4ccccd)))) return;
  const sf phase = c.LayerPhase();
  WallRunCornerCameraHint h{};
  h.dir = d.sling;
  h.f0c = float(phase * sf(2000.0f));
  h.f10 = float(phase * sf(450.0f));
  h.f14 = float(phase * sf(1200.0f));
  h.f18 = 3.0f;
  h.f20[2] = h.f20[3] = -1.0f;
  h.f30 = -1.0f;
  h.f34 = 0x4c;
  c.CameraHint(h);
  c.Unschedule();
}

}  // namespace msm2::wallrun
