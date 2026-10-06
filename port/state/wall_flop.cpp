// HeroTransitionManager TransitionWallFlop 0x112cdc0 (msm2/state_wall_flop.h).
#include <cstring>

#include "msm2/state_air.h"
#include "msm2/state_wall_flop.h"

namespace msm2::state {

WallFlopRequest WallFlopRequestBase(uint32_t typeId) {
  WallFlopRequest r;
  std::memset(&r, 0, sizeof r);
  TransitionDataInitBase(reinterpret_cast<uint8_t*>(&r));
  r.typeId = typeId;
  r.size = 0x48;
  r.normal = {0.0f, 0.0f, 1.0f};
  r.c6 = -1.0f;
  return r;
}

bool TransitionWallFlop(const TransitionManager& tm, const mover::MoverStandard& m, uint32_t handle, float c6,
                        uint32_t typeId, WallFlopEnv& env) {
  if ((tm.f7d0 >> 8) & 1) return false;
  if (!m.f1a8) return false;
  const sf dt = m.moveTime;
  const sf k = dt > sf(0.0f) ? sf(1.0f) / dt : sf(0.0f);
  const sf vz = k * m.move.z, vx = sf(m.move.x) * k;
  const sf nx = m.contact16c.x, ny = m.contact16c.y, nz = m.contact16c.z;
  sf fx = nx, fz = nz;
  const sf mn = fmax_sse(fmax_sse(sf(0.0f), fabs_bits(nz)), fabs_bits(nx));
  if (mn > sf(0.0f)) {
    const sf r = sf(1.0f) / mn;
    const sf xx = r * nx, yy = r * sf(0.0f), zz = r * nz;
    const sf s = sf(1.0f) / sqrt_ss((yy * yy + xx * xx) + zz * zz);
    fx = xx * s, fz = zz * s;
  }
  if (fabs_bits(ny) > FloatFromBits(0x3e99999a)) return false;  // ja: unordered goes on
  sf dx = vx, dz = vz;
  const sf mv = fmax_sse(fmax_sse(fabs_bits(vz), sf(0.0f)), fabs_bits(vx));
  if (mv > sf(0.0f)) {
    const sf r = sf(1.0f) / mv;
    const sf zz = r * vz, xx = r * vx;
    const sf s = sf(1.0f) / sqrt_ss(zz * zz + xx * xx);
    dx = s * xx, dz = s * zz;
  }
  if (fx * dx + fz * dz > FloatFromBits(0xbf000000)) return false;  // ja: unordered goes on
  const sf ms = fmax_sse(fabs_bits(vx), fabs_bits(vz));
  const sf r = sf(1.0f) / ms;
  const sf zz = r * vz, xx = r * vx;
  const sf speed = sf(0.0f) < ms ? sqrt_ss(zz * zz + xx * xx) * ms : sf(0.0f);
  if (!(speed >= FloatFromBits(0x40a00000))) return false;  // jb: unordered too
  WallFlopRequest q = WallFlopRequestBase(typeId);
  q.pos = {m.contact160.x, TmGet<float>(tm, 0x714), m.contact160.z};
  q.normal = m.contact16c;
  const uint64_t h = env.Handle(handle);
  std::memcpy(q.handle, &h, 8);
  q.c6 = c6;
  return env.Request(q);
}

// ---- HeroStateWallFlop / HeroStateWallFlopLocal

namespace {
Vec3 RowOf(const Mat4& m, int i) { return {m.r[i].x, m.r[i].y, m.r[i].z}; }
// x, z of n over max(max(|z|, 0), |x|), normalised with y 0; false when that maximum is not above 0.
bool FlatNormal(const Vec3& n, Vec3* out) {
  const sf x = n.x, z = n.z;
  const sf m = fmax_sse(fmax_sse(fabs_bits(z), sf(0.0f)), fabs_bits(x));
  if (!(m > sf(0.0f))) return false;
  const sf k = sf(1.0f) / m;
  const sf xx = k * x, zz = k * z;
  const sf s = sf(1.0f) / sqrt_ss(zz * zz + xx * xx);
  *out = {float(s * xx), 0.0f, float(s * zz)};
  return true;
}
}  // namespace

void WallFlopProcOnEnter(WallFlopProcTail& p, const WallFlopRequest& r, WallFlopProcEnterCalls& c) {
  c.StateOnEnter();
  const Mat4 T = c.Transform();
  const Vec3 fwd = RowOf(T, 2), pos = RowOf(T, 3);
  p.pos = r.pos;
  Vec3 flat;
  if (!FlatNormal(r.normal, &flat)) flat = fwd;
  p.forward = fwd;
  p.normal = flat;
  p.c6 = r.c6;
  p.handle = c.HandleId(r.handle);
  p.push = FloatFromBits(0x40900000);  // 4.5
  const sf dot = (sf(flat.y) * fwd.y + sf(flat.x) * fwd.x) + sf(flat.z) * fwd.z;
  const bool into = !(dot >= sf(0.0f));  // setb: unordered faces into the wall
  p.facing = into ? Vec3{-flat.x, -flat.y, -flat.z} : flat;
  c.GraphRestart();
  c.SetGraphVar(0x4548da6, into ? 0x3444af63u : 0xa97bead5u);  // kDirection: kDirectionNorth / kDirectionSouth
  c.GraphRequest(0x23d87c8d);
  float t = c.ActorValue(0xa2db0e32);  // AnimScaleTranslationOffEvent
  p.flopTime = t;
  if (!(t >= 0.0f)) t = float(sf(c.LayerDuration()) * FloatFromBits(0x3f000000));
  p.flopTime = t;
  c.MoverFlags();
  c.MoverSetF5c8(FloatFromBits(0xc1000000), FloatFromBits(0xc1700000), FloatFromBits(0x41490fdb));  // -8, -15, 4 pi
  const Vec3 v = c.MoverVelocity();
  {
    const sf x = v.x, z = v.z;
    const sf m = fmax_sse(fabs_bits(x), fabs_bits(z));
    const sf k = sf(1.0f) / m;
    const sf zz = k * z, xx = k * x;
    const sf len = sqrt_ss(zz * zz + xx * xx) * m;
    const sf h = sf(0.0f) < m ? len : sf(0.0f);
    p.speed = float(fmax_sse(h, sf(FloatFromBits(0x41a00000))));  // 20
  }
  const sf fx = fwd.x, fy = fwd.y, fz = fwd.z;
  const sf ff = (fx * fx + fy * fy) + fz * fz;
  const sf num = ((sf(p.pos.y) - pos.y) * fy + (sf(p.pos.x) - pos.x) * fx) + (sf(p.pos.z) - pos.z) * fz;
  const sf q = num / ff;
  const sf tt = sf(FloatFromBits(0x26901d7d)) < fabs_bits(ff) ? q : sf(0.0f);  // 1e-15
  const Vec3 chest{float(fx * tt + pos.x), float(fy * tt + (sf(pos.y) + FloatFromBits(0x3fa00000))),  // + 1.25
                   float(fz * tt + pos.z)};
  c.ImpactEffect(BasisFromDirPos(chest, p.normal, {0.0f, 1.0f, 0.0f}));
  c.MacroSet(0x20000000);
  if (!(0.0f > p.c6))  // ja: an unordered c6 sends it
    c.SelfDamage(p.normal, p.pos, {-p.normal.x, -p.normal.y, -p.normal.z}, p.handle, p.c6);
}

void WallFlopProcOnExit(WallFlopProcExitCalls& c) {
  c.BaseOnExit();
  c.MoverFlagsClear();
  c.MacroClear(0x20000000);
}

void WallFlopBatch(WallFlopProcTail& p, float dt, WallFlopBatchCalls& c) {
  p.normal = c.PlatformDir(c.ActorPosition(), p.normal);
  p.facing = c.PlatformDir(c.ActorPosition(), p.facing);
  p.pos = c.PlatformPoint(p.pos);
  Vec3 disp;
  if (!(c.TimeInPhase() >= p.flopTime)) {  // jae: unordered moves onto the wall
    const sf k = FloatFromBits(0x3ecccccd);  // 0.4
    const Vec3 target{float(k * p.normal.x + p.pos.x), float(k * p.normal.y + p.pos.y),
                      float(k * p.normal.z + p.pos.z)};
    const Vec3 cur = RowOf(c.Transform(), 3);
    const Vec3 to = MoveTowardsV(cur, target, p.speed, dt);
    disp = {float(sf(to.x) - cur.x), float(sf(to.y) - cur.y), float(sf(to.z) - cur.z)};
  } else {
    const float v = p.push;
    const float v2 = MoveTowards(v, 0.0f, FloatFromBits(0x41a00000), dt);  // 20
    p.push = v2;
    const sf avg = (sf(v) + v2) * FloatFromBits(0x3f000000);
    disp = {float(avg * p.normal.x * dt), float(avg * p.normal.y * dt), float(avg * p.normal.z * dt)};
  }
  c.HeroMove(disp, p.facing);
  const sf l = FloatFromBits(0x3e4ccccd);  // 0.2
  c.WallFeet({float(l * p.normal.x), float(l * p.normal.y), float(l * p.normal.z)});
}

void WallFlopDriverOnEnter(WallFlopDriverTail& d, const WallFlopRequest& r, WallFlopDriverEnterCalls& c) {
  c.BaseOnEnter();
  d.pos = r.pos;
  Vec3 fallback{0.0f, 0.0f, 1.0f};
  if (const uint8_t* a = c.Actor()) {
    float s, x, y, z;
    std::memcpy(&s, a + 0x78, 4);
    std::memcpy(&x, a + 0x20, 4);
    std::memcpy(&y, a + 0x24, 4);
    std::memcpy(&z, a + 0x28, 4);
    const sf k = sf(s) > sf(0.0f) ? sf(1.0f) / s : sf(0.0f);  // jbe: unordered is 0
    fallback = {float(k * x), float(k * y), float(k * z)};
  }
  if (!FlatNormal(r.normal, &d.normal)) d.normal = fallback;
  c.CameraShake();
  c.HunterWanted({-d.normal.x, -d.normal.y, -d.normal.z});
}

bool WallFlopCheck(const WallFlopDriverTail& d, WallFlopCheckCalls& c) {
  if (!c.LayerDone()) return false;
  const Vec3 v = c.MoverVelocity();
  const sf nx = d.normal.x, ny = d.normal.y, nz = d.normal.z;
  const sf dot = (nx * v.x + ny * v.y) + nz * v.z;
  const sf cl = fmin_sse(fmax_sse(dot, sf(FloatFromBits(0x40000000))), sf(FloatFromBits(0x40400000)));  // 2..3
  const Vec3 out{float((sf(v.x) - nx * dot) + nx * cl), float((sf(v.y) - ny * dot) + ny * cl),
                 float((sf(v.z) - nz * dot) + nz * cl)};
  return c.Fall(out);
}

void WallFlopDriverOnExit(WallFlopDriverExitCalls& c) {
  c.BaseLocalOnExit();
  if (c.HasHunter()) c.HunterExit();
}

}  // namespace msm2::state
