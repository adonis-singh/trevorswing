// HeroStateWallRunCornerHook: the request ctor 0x1415c90, OnEnter 0x14158e0 with the setup 0x1415d70, OnExit
// 0x1415b40, the motion 0x14160a0 with the web line 0x1416310, the batch 0x1415c20, the end tests 0x1416060 /
// 0x1415ce0; HeroStateWallRunCornerHookLocal: OnEnter 0x1416550, CheckTransitions 0x14165b0, OnExit 0x14167f0,
// the camera batch 0x1416860. Every product and sum is in the original's instruction order.
#include <cstring>

#include "msm2/abilities_swing_corner.h"
#include "msm2/state_ground_jump.h"
#include "msm2/wallrun_base.h"
#include "msm2/wallrun_cornerhook.h"

namespace msm2::wallrun {

namespace {

const Vec3 kAxisZ = {0.0f, 0.0f, 1.0f};

sf Neg(sf v) { return __builtin_bit_cast(float, __builtin_bit_cast(uint32_t, v.v) ^ 0x80000000u); }

bool Run(uint8_t batch_flags) { return !(batch_flags & 2) && (batch_flags & 1); }

// (t - start) / len clamped to [0, 1]; for |len| <= 1e-4 a step: 0 before start, 0.5 at it, 1 after.
sf Ramp(sf t, sf start, sf len) {
  const sf one = 1.0f, zero = 0.0f;
  if (fabs_bits(len) > sf(FloatFromBits(0x38d1b717))) return fmin_sse(fmax_sse((t - start) / len, zero), one);
  if (!(t >= start)) return zero;
  return start < t ? one : sf(0.5f);
}

// The ramp from 0, t / len: the same step, with the NaN time at 0.
sf Ramp0(sf t, sf len) {
  const sf one = 1.0f, zero = 0.0f;
  if (fabs_bits(len) > sf(FloatFromBits(0x38d1b717))) return fmin_sse(fmax_sse(t / len, zero), one);
  if (!(t >= zero)) return zero;
  return zero < t ? one : sf(0.5f);
}

Vec3 Flat(const Vec3& v) {
  const XZn n = FlatNormal(v.x, v.z);
  return {float(n.x), 0.0f, float(n.z)};
}

float ClipRange(WallRunCornerHookCalls& c, const void* clip, uint32_t hash) {
  const float r = c.ConfigRange(clip, hash);
  return sf(r) < sf(0.0f) ? FloatFromBits(0x7149f2ca) : r;
}

}  // namespace

WallRunCornerHookData NewCornerHookData(uint32_t type_id) {
  WallRunCornerHookData q;
  std::memset(&q, 0, sizeof q);
  q.type = type_id;
  q.size = 0x58;
  q.vel_dir.x = 1.0f;
  q.cam_dir = kAxisZ;
  q.speed = 10.0f;
  return q;
}

void CornerHookSetup(WallRunCornerHook& p) {
  p.lead = FloatFromBits(0x3cf5c28f);
  p.tail = FloatFromBits(0x3e19999a);
  p.speed_from = 15.0f;
  p.from_dir = Flat(p.from_dir);
  p.to_dir = Flat(p.to_dir);
  const sf k = 15.0f;
  p.vel = {float(k * sf(p.from_dir.x)), float(k * sf(p.from_dir.y)), float(k * sf(p.from_dir.z))};
  const sf a = AngleBetween(p.from_dir, p.to_dir);
  const sf s = fmin_sse(fmax_sse(a * sf(FloatFromBits(0x3ff47645)) - sf(1.0f), sf(0.0f)), sf(1.0f));
  p.turn = float(s * sf(FloatFromBits(0x3dccccce)) + sf(FloatFromBits(0x3e051eb8)));
}

void CornerHookOnEnter(WallRunCornerHook& p, const WallRunCornerHookData& q, WallRunCornerHookCalls& c) {
  // State::OnEnter 0x3673ab0.
  p.state_flags |= 4;
  p.state_e9 = q.f21;
  p.from_dir = q.vel_dir;
  p.to_dir = q.cam_dir;
  p.speed_from = q.speed;
  p.speed_to = q.speed;
  p.point = q.point;
  p.normal = q.normal;
  const Mat4* m = c.ActorMatrix();
  p.facing = m ? Vec3{m->r[2].x, m->r[2].y, m->r[2].z} : kAxisZ;
  p.line = 0;
  p.line_from = p.line_to = FloatFromBits(0x7149f2ca);
  CornerHookSetup(p);
  p.rate = 1.0f;
  p.anim_end = FloatFromBits(0x7149f2ca);
  if (const void* clip = c.ClipFind(0xa46429beu)) {
    p.anim_end = ClipRange(c, clip, 0x3bff28c9u);
    p.line_from = ClipRange(c, clip, 0xc2b52c3bu);
    p.line_to = ClipRange(c, clip, 0x430d2232u);
    p.rate = float(sf(c.ClipLength(clip)) / ((sf(p.turn) + sf(p.lead)) + sf(p.tail)));
  }
  c.AnimRequest(0xa46429beu);
  c.AnimRate(p.rate);
  c.A8Enter();
  c.MoverFlagsSet();
}

void CornerHookOnExit(WallRunCornerHook& p, WallRunCornerHookCalls& c) {
  c.BaseExit();
  c.A8Exit();
  c.MoverFlagsClear();
  if (!c.HasGraph()) return;
  c.LayerTime();
  if (p.line) {
    if (c.HasWebLines()) c.LineRelease(&p.line);
    p.line = 0;
  }
}

void CornerHookLine(WallRunCornerHook& p, bool release, WallRunCornerHookCalls& c) {
  if (!c.HasGraph()) return;
  const sf t = c.LayerTime();
  if (release || !(t >= sf(p.line_from)) || t > sf(p.line_to)) {
    if (p.line) {
      if (c.HasWebLines()) c.LineRelease(&p.line);
      p.line = 0;
    }
    return;
  }
  if (p.line || !c.HasCache80() || !c.HasWebLines()) return;
  const sf half = 0.5f;
  const Vec3 &P = p.point, &N = p.normal, &F = p.from_dir;
  const Vec3 at = {float((sf(P.x) - sf(N.x)) - sf(F.x) * half),
                   float(((sf(P.y) + sf(1.25f)) - sf(N.y)) - half * sf(F.y)),
                   float((sf(P.z) - sf(N.z)) - sf(F.z) * half)};
  const bool right = !(sf(N.z) * sf(F.x) - sf(N.x) * sf(F.z) > sf(0.0f));
  c.LineStart(&p.line, right);
  c.LineTarget(p.line, at);
}

void CornerHookMotion(WallRunCornerHook& p, float dt, WallRunCornerHookCalls& c) {
  const sf t = c.TimeInState();
  const sf lead = p.lead, end = lead + sf(p.turn);
  const sf u = Ramp(t, lead, end - lead);
  const sf w = Ramp0(t, end + sf(p.tail));
  const Vec3 dir = SlerpDir(p.from_dir, p.to_dir, float(u));
  const sf speed = (sf(p.speed_to) - sf(p.speed_from)) * w + sf(p.speed_from);
  const sf half = 0.5f, h = dt;
  const sf vx = speed * sf(dir.x), vy = speed * sf(dir.y), vz = speed * sf(dir.z);
  const Vec3 disp = {float((vx + sf(p.vel.x)) * half * h), float((vy + sf(p.vel.y)) * half * h),
                     float((vz + sf(p.vel.z)) * half * h)};
  p.vel = {float(vx), float(vy), float(vz)};
  const sf settle = fmin_sse((sf(p.tail) + sf(p.lead)) * half, sf(FloatFromBits(0x3e99999a)));
  const Vec3 facing = SlerpDir(p.facing, dir, float(Ramp0(t, settle)));
  c.Move(disp, facing);
  CornerHookLine(p, false, c);
}

void CornerHookUpdate(WallRunCornerHook& p, float dt, WallRunCornerHookCalls& c) {
  if (Run(p.batch_flags)) CornerHookMotion(p, float(sf(dt) * sf(p.time_scale)), c);
}

bool CornerHookTimeUp(const WallRunCornerHook& p, WallRunCornerHookCalls& c) {
  const sf total = (sf(p.turn) + sf(p.lead)) + sf(p.tail);
  return sf(c.TimeInState()) >= total;
}

bool CornerHookAnimDone(const WallRunCornerHook& p, WallRunCornerHookCalls& c) {
  const sf lt = c.LayerTime();
  const sf total = (sf(p.turn) + sf(p.lead)) + sf(p.tail);
  return sf(c.TimeInState()) >= total || lt > sf(p.anim_end);
}

void CornerHookLocalOnEnter(WallRunCornerHookLocal& d, const WallRunCornerHookData& q, WallRunCornerHookLocalCalls& c) {
  // StateDriverBase::OnEnter 0x3678b70: State::OnEnter, then +0x100.
  d.state_flags |= 4;
  d.state_e9 = q.f21;
  d.drv_100 = q.f21;
  d.cam_dir = q.cam_dir;
  d.speed = q.speed;
  c.CameraCorner(true);
  d.hinted = 0;
}

bool CornerHookCheckTransitions(const WallRunCornerHookLocal& d, const WallRunCornerHook& p, uint32_t jump_type_id,
                                WallRunCornerHookCalls& pc, WallRunCornerHookLocalCalls& c) {
  const bool up = CornerHookTimeUp(p, pc);
  if (!up && !CornerHookAnimDone(p, pc)) return false;
  if (c.TryWallRun()) return true;
  if (!up) return false;
  const XZn n = FlatNormal(d.cam_dir.x, d.cam_dir.z);
  const WallRunCornerData j = c.CornerJump();
  const sf inv = sf(1.0f) / sf(j.time_to_peak);
  const sf vy = (sf(j.jump_height) + sf(j.jump_height)) * inv;
  const float grav = c.HeroGravity();
  state::FallData jd = state::JumpDataBase(jump_type_id);
  jd.dir = abilities::JumpDataDirection({float(n.x), 0.0f, float(n.z)}, {0.0f, 1.0f, 0.0f});
  jd.type = 0x17;  // 0x12df2d0
  jd.anim = 0xcf0bc855u;
  jd.hspeed = d.speed;
  jd.gravity = float(inv * vy);
  jd.f74 = 1.0f;
  jd.vy = float(vy);
  jd.jumpGravity = grav;
  return c.RequestJump(jd);
}

void CornerHookLocalOnExit(WallRunCornerHookLocal&, WallRunCornerHookLocalCalls& c) {
  c.BaseLocalExit();
  c.CameraCorner(false);
}

void CornerHookCamera(WallRunCornerHookLocal& d, WallRunCornerHookLocalCalls& c) {
  if (!Run(d.batch_flags) || !(sf(c.TimeInState()) > sf(FloatFromBits(0x3ca3d70a)))) return;
  const Mat4 m = c.CameraMatrix();
  const sf x = m.r[2].x, z = m.r[2].z;
  const sf big = fmax_sse(fabs_bits(x), fabs_bits(z));
  const sf s = sf(1.0f) / big;
  const sf zs = s * z, xs = s * x;
  const sf r = sqrt_ss(zs * zs + xs * xs) * big;
  const sf horiz = sf(0.0f) < big ? r : sf(0.0f);
  const sf pitch = Neg(Atan2(m.r[2].y, float(horiz)));
  const float yaw = Atan2(d.cam_dir.x, d.cam_dir.z);
  WallRunCornerCameraHint h{};
  h.dir = FromYawNegPitch(yaw, float(pitch), 1.0f);
  h.f0c = 180.0f, h.f10 = 90.0f, h.f14 = 120.0f, h.f18 = 3.0f;
  h.f20[2] = h.f20[3] = -1.0f;
  h.f30 = -1.0f;
  h.f34 = 0xc;
  c.CameraHint(h);
  c.Unschedule();
  d.hinted = 1;
}

}  // namespace msm2::wallrun
