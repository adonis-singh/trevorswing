// TryTopMount 0x11295d0; HeroStateWallRunTopMount: the request ctor 0x1434e90, OnEnter 0x1434970, OnExit 0x1434c40,
// the root on the basis 0x1435140, the motion 0x14352b0, the batches 0x1434cc0 / 0x1434d30;
// HeroStateWallRunTopMountLocal: OnEnter 0x1435dd0, CheckTransitions 0x1435ea0, OnExit 0x1436000. Every product
// and sum is in the original's instruction order.
#include <cstring>

#include "msm2/wallrun_topmount.h"

namespace msm2::wallrun {

namespace {

const Vec3 kUp = {0.0f, 1.0f, 0.0f};
const Mat4 kIdentity = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};

sf Neg(sf v) { return __builtin_bit_cast(float, __builtin_bit_cast(uint32_t, v.v) ^ 0x80000000u); }

bool Run(uint8_t batch_flags) { return !(batch_flags & 2) && (batch_flags & 1); }

Vec3 Row(const Vec4& r) { return {r.x, r.y, r.z}; }

}  // namespace

bool TryTopMount(const Vec3& vel_dir, float speed, bool low, uint32_t type_id, WallRunTopMountTryCalls& c) {
  const wallprobe::ContourResult& k = c.ProbeLedge();
  if (!k.ok) return false;
  const sf s = sf(speed) * sf(vel_dir.y);
  const bool block = sf(FloatFromBits(0x3e19999a)) > sf(c.TrackerF128()) || (c.Tm7ff() & 4) || low;
  const bool pressed = c.RollAnalog() || c.RollPressed();
  const float t = __builtin_bit_cast(float, k.x4);
  if (s > sf(12.0f) && !(block || pressed)) return c.JumpOverLedge(float(s), k.id, t, k.x8, 0x7a76da3bu);
  if (sf(FloatFromBits(0x3f19999a)) > sf(k.height)) {
    WallRunTopMountData d = NewTopMountData(type_id);
    c.LedgeHandle(d, k);
    d.t = t;
    d.flag = k.x8 != 0;
    if (!c.RequestTopMount(d)) return false;
    c.SetTmA80(double(sd(c.Now()) + sd(1.0)));
    return true;
  }
  const WallRunMountData m{k.id, k.dir, k.pos, t, uint8_t(k.x8 != 0)};
  if (!c.Mount(m)) return false;
  if (!c.TmE38()) c.ConsumeGrab();
  return true;
}

WallRunTopMountData NewTopMountData(uint32_t type_id) {
  WallRunTopMountData d;
  std::memset(&d, 0, sizeof d);
  d.type = type_id;
  d.size = 0x3c;
  return d;
}

void TopMountBasis(WallRunTopMount& p) {
  const state::LedgeRef& l = *p.ledge;
  const Vec3 dir = {float(Neg(l.normal.x)), float(Neg(l.normal.y)), float(Neg(l.normal.z))};
  p.basis = BasisFromDirPos(l.point, dir, kUp);
}

void TopMountOnEnter(WallRunTopMount& p, const WallRunTopMountData& d, WallRunTopMountCalls& c) {
  c.LedgePathOnEnter(p, d);
  c.A8Enter();
  p.proc_flags |= 1;
  TopMountBasis(p);
  p.t_start = FloatFromBits(0x3e19999a);
  p.t_end = FloatFromBits(0x3eb33333);
  if (const void* clip = c.ClipFind(0x37f21edfu)) {
    const float r = c.ConfigRange(clip, 0x2bb08463u);
    p.t_start = sf(r) < sf(0.0f) ? FloatFromBits(0x3e19999a) : r;
    float e = c.ConfigRange(clip, 0xafea2ddeu);
    if (!(sf(e) >= sf(0.0f))) e = c.ClipLength(clip);
    p.t_end = e;
    p.bone_inv = InverseRigid(c.SampleBone(clip, p.t_start));
  }
  c.ClipDone();
  c.GraphReset();
  c.GraphTag();
  c.AnimRequest(0x37f21edfu);
  p.sweep = 0xffff;
  p.ground = {0.0f, 0.0f, 0.0f};
  p.ground_done = 0;
  p.ground_hit = 0;
}

void TopMountOnExit(WallRunTopMount&, WallRunTopMountCalls& c) {
  c.LedgePathOnExit();
  c.A8Exit();
}

Mat4 TopMountRootAt(const WallRunTopMount& p, float t, WallRunTopMountCalls& c) {
  const Mat4 w = Mul(p.bone_inv, p.basis);
  const launch::RootDelta r = c.Root(p.t_start, t);
  const sf tx = r.t.x, ty = r.t.y, tz = r.t.z;
  const Vec3 pos = {float(((sf(w.r[1].x) * ty + tx * sf(w.r[0].x)) + tz * sf(w.r[2].x)) + sf(w.r[3].x)),
                    float(((sf(w.r[1].y) * ty + tx * sf(w.r[0].y)) + tz * sf(w.r[2].y)) + sf(w.r[3].y)),
                    float(((sf(w.r[1].z) * ty + tx * sf(w.r[0].z)) + tz * sf(w.r[2].z)) + sf(w.r[3].z))};
  return BasisFromDirPos(pos, Rotate(Row(w.r[2]), r.q), kUp);
}

void TopMountMotion(WallRunTopMount& p, float dt_, WallRunTopMountCalls& c) {
  c.Advance(dt_);
  const sf dt = dt_, one = 1.0f, zero = 0.0f;
  if (!p.ground_done) {
    const Mat4 b = p.basis;
    if (c.SweepReady(p.sweep)) {
      if (const uint64_t res = c.SweepResult(&p.sweep)) {
        const Vec3 h = c.SweepHitPosition(res);
        const sf dx = sf(h.x) - sf(b.r[3].x), dy = sf(h.y) - sf(b.r[3].y), dz = sf(h.z) - sf(b.r[3].z);
        p.ground.y = float((dy * sf(b.r[1].y) + dx * sf(b.r[1].x)) + dz * sf(b.r[1].z));
        p.ground.z = float((dy * sf(b.r[2].y) + dx * sf(b.r[2].x)) + dz * sf(b.r[2].z));
        p.ground.x = float((dy * sf(b.r[0].y) + dx * sf(b.r[0].x)) + dz * sf(b.r[0].z));
        p.ground_hit = 1;
      } else {
        p.ground_hit = 0;
      }
      p.ground_done = 1;
    } else {
      const Vec3 from = {float(sf(b.r[3].x) + sf(b.r[2].x)), float(sf(b.r[2].y) + (sf(b.r[3].y) + one)),
                         float(sf(b.r[3].z) + sf(b.r[2].z))};
      const Vec3 to = {from.x, float(sf(from.y) - sf(10.0f)), from.z};
      p.sweep = c.Sweep(from, to);
    }
  }
  const sf lt = c.LayerTime();
  const Mat4 b = p.basis;
  const Mat4 m = Mul(p.bone_inv, b);
  const Mat4* am = c.ActorMatrix();
  const Vec4 a3 = (am ? *am : kIdentity).r[3];
  Vec3 step, facing;
  if (lt >= sf(p.t_start)) {
    const Mat4 s1 = TopMountRootAt(p, float(lt), c);
    const Mat4 s2 = TopMountRootAt(p, p.t_end, c);
    facing = Row(s1.r[2]);
    const Vec3 a = c.ActorPosition();
    step = {float(sf(s1.r[3].x) - sf(a.x)), float(sf(s1.r[3].y) - sf(a.y)), float(sf(s1.r[3].z) - sf(a.z))};
    if (lt > sf(p.t_end)) {
      c.MoverRelease();
      step.y = 0.0f;
    } else if (p.ground_hit) {
      const sf rs = c.RootStep().y;
      const sf span = (sf(s2.r[3].y) - sf(s1.r[3].y)) + rs;
      const sf gy = ((sf(b.r[1].y) * sf(p.ground.y) + sf(b.r[0].y) * sf(p.ground.x)) + sf(b.r[2].y) * sf(p.ground.z)) +
                    sf(b.r[3].y);
      const sf rise = gy - sf(a3.y);
      const sf k = fabs_bits(span) > sf(FloatFromBits(0x3a83126f))
                       ? rs / span
                       : dt / (sf(p.t_end) - fmax_sse(lt - dt, zero));
      step.y = float(k * rise);
    }
  } else {
    const sf dx = sf(m.r[3].x) - sf(a3.x), dy = sf(m.r[3].y) - sf(a3.y), dz = sf(m.r[3].z) - sf(a3.z);
    const sf hd = LenXZ_MaxZX(dx, dz);
    const Vec3 rs = c.RootStep();
    const sf ta = fmax_sse(lt - dt, zero);
    const launch::RootDelta d = c.Root(float(ta), p.t_start);
    const sf frac = dt / (sf(p.t_start) - ta);
    const sf rh = LenXZ_MaxXZ(rs.x, rs.z);
    const sf dh = LenXZ_MaxXZ(d.t.x, d.t.z);
    const sf eps = FloatFromBits(0x3a83126f);
    const sf fh = dh >= eps ? Sat(rh / dh) : frac;
    const sf fy = fabs_bits(sf(d.t.y)) >= eps ? Sat(fabs_bits(sf(rs.y)) / fabs_bits(sf(d.t.y))) : frac;
    const sf hs = fh * hd;
    const sf q = dx * dx + dz * dz;
    const sf k = hs / sqrt_ss(q);
    const bool tiny = q < sf(FloatFromBits(0x26901d7d));
    step = {float(tiny ? hs : dx * k), float(fy * dy), float(tiny ? zero : dz * k)};
    facing = Row(m.r[2]);
  }
  c.Move(step, facing);
}

void TopMountUpdate(WallRunTopMount& p, float dt, WallRunTopMountCalls& c) {
  if (Run(p.batch_flags)) TopMountMotion(p, float(sf(dt) * sf(p.time_scale)), c);
}

void TopMountBasisUpdate(WallRunTopMount& p) {
  if (Run(p.batch_flags)) TopMountBasis(p);
}

void TopMountLocalOnEnter(WallRunTopMountLocal& d, const WallRunTopMountData& q, WallRunTopMountLocalCalls& c) {
  c.LedgePathOnEnter(q);
  c.CameraEnter();
  d.anim_end = FloatFromBits(0x7149f2ca);
  if (const void* clip = c.ClipFind(0x37f21edfu)) {
    const float r = c.ConfigRange(clip, 0x3bff28c9u);
    d.anim_end = sf(r) < sf(0.0f) ? FloatFromBits(0x7149f2ca) : r;
  }
  c.ClipDone();
}

bool TopMountCheckTransitions(const WallRunTopMountLocal& d, WallRunTopMountLocalCalls& c) {
  const sf lt = c.LayerTime();
  if (c.LayerPlaying() && !(lt >= sf(d.anim_end))) return false;
  return c.GroundJump() || c.Run() || c.Idle();
}

void TopMountLocalOnExit(WallRunTopMountLocal&, WallRunTopMountLocalCalls& c) {
  c.LedgePathOnExit();
  c.CameraExit();
}

}  // namespace msm2::wallrun
