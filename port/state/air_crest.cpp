// HeroStateWallRunTopCrest entry and exit: TransitionWallRunTopCrest 0x1129d30, the OnEnters 0x12f35c0 / 0x1434000,
// CheckTransitions 0x12f3970 and OnExit 0x12f39d0 (docs/re/swing-state-machine.md, "Jump over ledge and wall run top
// crest").
#include "msm2/state_air_crest.h"

#include <cstring>

#include "msm2/abilities_swing_corner.h"

namespace msm2::state {
namespace {

float F(uint32_t bits) { return __builtin_bit_cast(float, bits); }

// Inlined ramp: (x - lo) / (hi - lo) saturated; with |hi - lo| <= 1e-4, 0 below lo, 0.5 at lo, 1 above.
sf Ramp(sf x, sf lo, sf hi) {
  const sf d = hi - lo;
  if (fabs_bits(d) > F(0x38d1b717)) return fmin_sse(fmax_sse((x - lo) / d, sf(0.0f)), sf(1.0f));
  if (!(x.v >= lo.v)) return 0.0f;
  return lo.v < x.v ? 1.0f : 0.5f;
}

sf Lerp(sf lo, sf hi, sf k) { return (hi - lo) * k + lo; }

}  // namespace

OverLedgeData NewOverLedgeData(uint32_t typeId) {
  OverLedgeData d;
  std::memset(&d, 0, sizeof d);
  d.typeId = typeId;
  d.size = 0xb0;
  d.jumpGravity = F(0x7149f2ca);
  d.minStartY = F(0xf149f2ca);
  d.f7c = -1.0f;
  d.f80 = -1.0f;
  d.f84 = F(0x7149f2ca);
  d.f88 = -1.0f;
  d.f92 = 0x3e;
  d.trk97 = 0xff;
  d.launch = 1;
  return d;
}

namespace {

// 0x12f4610: f424, inward, ledge and normal in platform space (row vector times platInv; points relative to the
// platform translation). The term order differs per component.
void PlatformLocal(OverLedgeTail& t) {
  const Vec4* I = t.platInv.r;
  const Vec4& P = t.plat.r[3];
  {
    const sf dx = sf(t.f424.x) - P.x, dy = sf(t.f424.y) - P.y, dz = sf(t.f424.z) - P.z;
    t.f430 = {float((dy * I[1].x + sf(I[0].x) * dx) + dz * I[2].x), float((dy * I[1].y + dx * I[0].y) + dz * I[2].y),
              float((dy * I[1].z + dx * I[0].z) + dz * I[2].z)};
  }
  {
    const sf nx = t.inward.x, ny = t.inward.y, nz = t.inward.z;
    t.f448 = {float((nx * I[0].x + ny * I[1].x) + nz * I[2].x), float((nx * I[0].y + ny * I[1].y) + nz * I[2].y),
              float((nx * I[0].z + ny * I[1].z) + nz * I[2].z)};
  }
  {
    const sf dx = sf(t.ledge.x) - P.x, dy = sf(t.ledge.y) - P.y, dz = sf(t.ledge.z) - P.z;
    t.f460 = {float((dx * I[0].x + dy * I[1].x) + dz * I[2].x), float((dx * I[0].y + dy * I[1].y) + dz * I[2].y),
              float((dx * I[0].z + dy * I[1].z) + dz * I[2].z)};
  }
  {
    const sf nx = t.normal.x, ny = t.normal.y, nz = t.normal.z;
    t.f478 = {float((ny * I[1].x + nx * I[0].x) + nz * I[2].x), float((ny * I[1].y + nx * I[0].y) + nz * I[2].y),
              float((nx * I[0].z + ny * I[1].z) + nz * I[2].z)};
  }
}

// The entity transform with the scale divided out of rows 0..2 (1 / scale when > 0, else 0); identity without one.
Mat4 PlatformMatrix(const EntityTransform* e) {
  if (!e) return {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
  const sf one = 1.0f;
  const sf iz = e->scale.z > 0.0f ? one / e->scale.z : sf(0.0f);
  const sf iy = e->scale.y > 0.0f ? one / e->scale.y : sf(0.0f);
  const sf ix = e->scale.x > 0.0f ? one / e->scale.x : sf(0.0f);
  const Vec4* r = e->m.r;
  return {{{float(ix * r[0].x), float(ix * r[0].y), float(ix * r[0].z), r[0].w},
           {float(iy * r[1].x), float(iy * r[1].y), float(iy * r[1].z), r[1].w},
           {float(iz * r[2].x), float(iz * r[2].y), float(iz * r[2].z), r[2].w},
           r[3]}};
}

}  // namespace

bool TransitionWallRunTopCrest(float heroY, const LedgeRef& ref, float speed, bool force, uint32_t typeId,
                               TopCrestCalls& c) {
  if (!c.Pressed() && !force) return false;
  const TopCrestConfig& cfg = c.Config();
  const sf rise = fmax_sse(sf(ref.point.y) - heroY, sf(0.0f));
  sf hspeed = fmax_sse(sf(speed) + 3.0f, sf(20.0f));
  if (cfg.rows) {
    const TopCrestRow* lo = &c.Row(0);
    const TopCrestRow* hi = &c.Row(0);
    const float m = c.TrackerMomentum();
    for (uint32_t i = 1; i < cfg.rows; ++i) {
      hi = &c.Row(i);
      if (!(m >= hi->momentum)) break;
      lo = hi;
    }
    const sf k = Ramp(m, lo->momentum, hi->momentum);
    const sf target = Lerp(lo->target, hi->target, k);
    const sf maxGain = Lerp(lo->maxGain, hi->maxGain, k);
    const sf minSpeed = Lerp(lo->minSpeed, hi->minSpeed, k);
    hspeed = fmax_sse(fmin_sse(fmax_sse(target - speed, sf(0.0f)), maxGain) + speed, minSpeed);
  }
  const sf k = Ramp(hspeed, cfg.speedLo, cfg.speedHi);
  const sf time = Lerp(cfg.timeLo, cfg.timeHi, k);
  const sf riseStep = (sf(cfg.riseHi) - cfg.riseLo) * k;
  const sf up = ((rise + rise) + cfg.riseLo) + ((sf(cfg.riseLo) + riseStep) + riseStep);
  const sf invTime = sf(1.0f) / time;
  const sf vy = up * invTime;

  OverLedgeData d = NewOverLedgeData(typeId);
  d.dir = abilities::JumpDataDirection(-ref.normal, {0.0f, 1.0f, 0.0f});
  d.hspeed = float(hspeed);
  d.type = 7;  // 0x12df2d0
  d.gravity = float(invTime * vy);
  d.vy = float(vy);
  d.anim = 0xbbf6fd08;
  d.jumpGravity = cfg.jumpGravity;
  std::memcpy(d.handle, ref.handle, 8);  // 0x12f3530
  d.t = ref.t;
  d.flag = ref.flag != 0;
  std::memcpy(d.handle24, ref.handle, 8);  // 0x12df2f0
  d.t68 = ref.t;
  d.flag96 = ref.flag != 0;
  d.f78 = cfg.f38;
  d.height = cfg.height;
  d.launch = 0;
  d.faa = 1;
  if (!c.Request(d)) return false;

  const float blend = float(time * 1.25f);
  c.ReleaseBlend(blend, blend);
  c.SetF3d0(blend);
  c.SetF3d4(blend);
  c.SetF3d8(blend);
  c.JumpBlend(0.15f, 0.15f);
  if (!c.HeroE38()) c.ConsumeJump();
  return true;
}

bool TransitionJumpOverLedge(float heroY, float speed, uint32_t handle, float t, bool flag, uint32_t anim,
                             uint32_t typeId, JumpOverLedgeCalls& c) {
  const OverLedgeObject* o = c.Ledge(handle);
  if (!o || o->kind != 4) return false;
  const Vec3 p = c.LedgePoint(t);
  const Vec3 v = c.LedgeDir(t);
  const Vec4* r = o->r;
  const sf vx = v.x, vy = v.y, vz = v.z;
  sf wx = (vy * r[1].x + vx * r[0].x) + vz * r[2].x;
  sf wz = (vy * r[1].z + vx * r[0].z) + vz * r[2].z;
  if (flag) {
    wx = -wx;
    wz = -wz;
  }
  // Inlined (x, z) normalize of (-wx, wz).
  sf a = -wx, b = wz;
  const sf m = fmax_sse(fmax_sse(fabs_bits(a), sf(0.0f)), fabs_bits(b));
  if (m > 0.0f) {
    const sf inv = sf(1.0f) / m;
    const sf sa = inv * a, sb = inv * b;
    const sf k = sf(1.0f) / sqrt_ss(sa * sa + sb * sb);
    b = k * sb;
    a = k * sa;
  }
  const sf ramp = fmin_sse(fmax_sse((sf(speed) - 15.0f) * F(0x3d638e39), sf(0.0f)), sf(1.0f));
  const sf e = sqrt_ss(ramp) * ramp;
  const sf time = e * F(0x3ecccccc) + F(0x3f19999a);
  const sf h = (fmax_sse(sf(p.y) - heroY, sf(0.0f)) + e * 7.0f) + 3.0f;
  const sf invTime = sf(1.0f) / time;
  const sf up = (h + h) * invTime;

  OverLedgeData d = NewOverLedgeData(typeId);
  d.dir = abilities::JumpDataDirection({float(-b), float(-sf(0.0f)), float(-a)}, {0.0f, 1.0f, 0.0f});
  d.type = 7;  // 0x12df2d0
  d.hspeed = 6.0f;
  d.gravity = float(invTime * up);
  d.vy = float(up);
  d.jumpGravity = c.HeroF158();
  d.anim = anim;
  const std::array<uint8_t, 8> h9c = c.EntityHandle(handle);
  std::memcpy(d.handle, h9c.data(), 8);
  d.t = t;
  d.flag = flag;
  const std::array<uint8_t, 8> h24 = c.EntityHandle(handle);
  std::memcpy(d.handle24, h24.data(), 8);
  const sf half = time * 0.5f;
  d.f78 = float(fmin_sse(half, sf(F(0x3ea8f5c3))));
  d.t68 = t;
  d.height = 1.0f;
  d.flag96 = flag;
  d.launch = 0;
  d.faa = 1;
  if (!c.Request(d)) return false;

  c.ReleaseBlend(float(time * F(0x3e99999a)), float(time * F(0x3ecccccd)));
  const float blend = float(fmax_sse(half, sf(0.5f)));
  c.SetF3d0(blend);
  c.SetF3d8(blend);
  c.JumpBlend(F(0x3e19999a), F(0x3e19999a));
  return true;
}

void OverLedgeEnterTail(const FallDriver& s, OverLedgeTail& t, const OverLedgeData& d, OverLedgeEnterCalls& c) {
  const LedgeRef r = c.BuildLedgeRef(d.handle, d.t, d.flag != 0);
  const sf two = 2.0f;
  t.f424 = {float(sf(r.point.x) - two * r.normal.x), float(sf(r.point.y) - two * r.normal.y),
            float(sf(r.point.z) - two * r.normal.z)};
  t.inward = -r.normal;
  t.ledge = r.point;
  t.above = 0;
  t.normal = r.normal;
  t.height = d.height;
  t.kind = d.anim == 0xbbf6fd08 ? 2 : 1;
  t.launch = d.launch != 0;
  t.platform = c.ResolveHandle(d.handle);
  t.plat = PlatformMatrix(c.PlatformTransform(t.platform));
  t.platInv = Inverse(t.plat);
  PlatformLocal(t);
  c.CameraHold();
  if (d.faa) c.CameraTopCrest();
  if (!t.camHint) {
    const sf v = s.hspeed;
    c.CameraHintSet({float(v * t.inward.x), float(v * t.inward.y), float(v * t.inward.z)});
    t.camHint = 1;
  }
}

OverLedgeLine OverLedgeLineEnter(const LedgeRef& r, uint32_t entity, const EntityTransform* plat) {
  const Mat4 m = PlatformMatrix(plat);
  const sf dx = sf(r.point.x) - m.r[3].x, dy = sf(r.point.y) - m.r[3].y, dz = sf(r.point.z) - m.r[3].z;
  const Mat4 inv = Inverse(m);
  const Vec4* I = inv.r;
  return {entity,
          {float((dx * I[0].x + dy * I[1].x) + dz * I[2].x), float((dx * I[0].y + dy * I[1].y) + dz * I[2].y),
           float((dx * I[0].z + dy * I[1].z) + dz * I[2].z)}};
}

Vec3 OverLedgeFarEndPoint(const OverLedgeLine& l, const EntityTransform* plat) {
  const Mat4 m = PlatformMatrix(plat);
  const Vec4* r = m.r;
  const sf x = l.local.x, y = l.local.y, z = l.local.z;
  return {float(((x * r[0].x + y * r[1].x) + z * r[2].x) + r[3].x),
          float(((x * r[0].y + y * r[1].y) + z * r[2].y) + r[3].y),
          float(((x * r[0].z + y * r[1].z) + z * r[2].z) + r[3].z)};
}

camera::CameraSettleDesc OverLedgeCameraSettle(const Mat4& camera) {
  const sf zero = 0.0f, one = 1.0f;
  const sf fx = camera.r[2].x, fy = camera.r[2].y, fz = camera.r[2].z;
  // Inlined (x, z) normalize; the raw components when both are 0.
  sf x = fx, z = fz;
  const sf m = fmax_sse(fmax_sse(fabs_bits(fz), zero), fabs_bits(fx));
  if (m > 0.0f) {
    const sf inv = one / m;
    const sf zs = inv * fz, xs = inv * fx;
    const sf k = one / sqrt_ss(zs * zs + xs * xs);
    x = k * xs;
    z = k * zs;
  }
  const Quat q = AxisAngle({camera.r[0].x, camera.r[0].y, camera.r[0].z}, F(0x3e0efa35));
  const Vec3 dir = Rotate({float(x), 0.0f, float(z)}, q);
  // Inlined horizontal length of the forward, 0 when both components are 0.
  const sf hm = fmax_sse(fabs_bits(fz), fabs_bits(fx));
  const sf hinv = one / hm;
  const sf hx = hinv * fx, hz = hinv * fz;
  const sf h = hm > 0.0f ? sqrt_ss(hz * hz + hx * hx) * hm : zero;
  const sf s = fmax_sse(fabs_bits(sf(Atan2(float(fy), float(h)))) * F(0x3fa2f983), sf(F(0x3d4ccccd)));

  camera::CameraSettleDesc d{};
  d.dir = dir;
  d.acc = float(s * 1080.0f);
  d.dec = float(s * 240.0f);
  d.vmax = float(s * 800.0f);
  d.tolerance = 0.5f;
  d.yaw_off_max = d.pitch_off_max = d.off_rate = 0.0f;
  d.min_active = d.delay = d.timer = -1.0f;
  d.flags = 0xc;
  d.mode = 0;
  return d;
}

void TopCrestEnterTail(OverLedgeTail& t, TopCrestTail& tc) {
  t.margin = F(0x3f19999a);
  std::memset(tc.f498, 0, sizeof tc.f498);
  tc.f4f4 = 0;
}

bool OverLedgeCheckTransitions(float vy, const OverLedgeTail& t, OverLedgeCheckCalls& c) {
  if (c.Pickup()) return true;
  if (!t.above && !(0.0f >= vy)) return false;
  return c.JumpChecks();
}

void OverLedgeOnExit(OverLedgeTail& t, OverLedgeExitCalls& c) {
  c.JumpOnExit();
  c.LedgeEvent(t.kind);
  if (t.camHint) {
    c.CameraHintClear();
    t.camHint = 0;
  }
}

}  // namespace msm2::state
