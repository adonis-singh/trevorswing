// HeroStateAirHitReact and HeroStateAirHitReactLocal (msm2/state_air_hit_react.h).
#include <cstring>

#include "msm2/state_air_hit_react.h"

namespace msm2::state {

namespace {

template <class T> T Rd(const uint8_t* p, uint32_t off) {
  T v;
  std::memcpy(&v, p + off, sizeof v);
  return v;
}
// vucomiss / jne: an unordered component counts as zero.
bool Zero(float x) { return !(x < 0.0f || x > 0.0f); }
Vec3 Row(const Mat4& m, int i) { return {m.r[i].x, m.r[i].y, m.r[i].z}; }

// x, z of v over max(max(|z|, 0), |x|), normalised; `fallback` when that is not above 0.
Vec3 FlatOr(sf x, sf z, const Vec3& fallback) {
  const sf m = fmax_sse(fmax_sse(fabs_bits(z), sf(0.0f)), fabs_bits(x));
  if (!(m > sf(0.0f))) return fallback;
  const sf k = sf(1.0f) / m;
  const sf xx = k * x, zz = k * z;
  const sf r = sf(1.0f) / sqrt_ss(zz * zz + xx * xx);
  return {float(r * xx), 0.0f, float(r * zz)};
}

}  // namespace

// ---- driver -----------------------------------------------------------------------------------------------

void AirHitReactOnEnter(AirMotionDriver& d, AirHitReactTail& t, const uint8_t* request, AirHitReactEnterCalls& c) {
  c.JumpOnEnter();
  t.hitDir = UnitVectorUnpack(Rd<uint16_t>(request, kAhrDir));
  const Mat4& xf = c.Transform();
  t.flat = FlatOr(t.hitDir.x, t.hitDir.z, Row(xf, 2));
  t.facing = Rd<Vec3>(request, kAhrFacing);
  if (Zero(t.facing.x) && Zero(t.facing.y) && Zero(t.facing.z)) t.facing = t.flat;
  t.recover = Rd<uint32_t>(request, kAhrRecover);
  const uint8_t f = request[kAhrFlags];
  t.knockdown = (f >> 1) & 1;
  t.knockback = (f >> 4) & 1;
  t.keepFacing = (f >> 2) & 1;
  t.config = c.ConfigId();
  t.c6 = Rd<float>(request, kAhrC6);
  t.handle = c.HandleId(request + kAhrHandle);
  t.dodgeTimer = -1.0f;
  t.f3f0 = request[kAhrFlags + 1] & 1;
  t.level = int8_t(request[kAhrLevel]);
  t.f3dc = Rd<Vec3>(request, kAhrA8);
  t.useF3dc = (f >> 7) & 1;
  t.dir = t.flat;
  if ((f >> 6) & 1) t.dir = Norm(d.stickDir);
  uint8_t arm[0x28] = {};
  const float block[8] = {0.0f, 0.0f, 0.0f, -1.0f, 0.5f, 80.0f, -1.0f, -1.0f};
  std::memcpy(arm, block, sizeof block);
  c.TargetingArm(arm);
  c.CameraGroup();
  const HeroReactConfig& cfg = c.ReactConfig();
  const HeroAirReactData* data;
  switch (t.level) {
    case 5: data = &cfg.airKnockdown; break;
    case 6: data = &cfg.flyback; break;
    case 8: data = &cfg.airborne; break;
    case 9: data = &cfg.popUp; break;
    case 10: data = &cfg.superFlyback; break;
    default: data = &cfg.airKnockback; break;  // levels 3, 4, 7 and outside 3..10
  }
  t.breakout = data->defaultAirReactBreakoutTime;
  const float counter = data->defaultAirReactCounterBreakoutTime;
  t.counter = 0.0f <= counter ? counter : t.breakout;  // vcmpless: unordered takes the breakout time
  c.DodgeReset();
  if ((Rd<uint16_t>(request, kAhrFlags) >> 9) & 1) c.ListenDamage();
}

bool AirHitReactCheck(AirHitReactTail& t, AirHitReactCheckCalls& c) {
  if (c.TmB8()) return true;
  if (0.0f > t.dodgeTimer && c.DodgePressed()) t.dodgeTimer = FloatFromBits(0x3dcccccd);
  if (!(0.0f >= t.dodgeTimer)) {  // jae: an unordered timer counts down
    if (c.TmVf26()) return true;
    const float dt = c.InputDt();
    if (t.dodgeTimer > dt || dt < 0.0f) t.dodgeTimer = float(sf(t.dodgeTimer) - dt);
    else t.dodgeTimer = 0.0f;
  }
  if (c.WallFlop(t.handle, t.c6)) return true;
  c.ConfigLookup(t.config);
  if (c.TimeInState() > t.counter && c.Roll(FloatFromBits(0x3e4ccccd), 0x200)) return true;
  return false;
}

void AirHitReactOnExit(AirHitReactExitCalls& c) {
  c.JumpOnExit();
  c.TargetingClear();
  c.CameraGroupLeave();
}

bool AirHitReactVf25(const AirHitReactTail& t, float timeInState) { return !(timeInState > t.breakout); }

bool AirHitReactVf27(JumpLocal& d, const AirHitReactTail& t, AirHitReactVf27Calls& c) {
  if (!c.LandingAnim() || t.recover == 0) return c.JumpVf27();
  if (t.knockdown) return false;
  if (!t.knockback) return c.JumpVf27();
  if (c.Vf25()) return false;
  const HeroObj50& g = c.Graph();
  if ((g.fa0 & 1) && !(g.fa8 & 1)) return false;
  if (uint32_t(t.level) >= 5 && c.Dive()) d.f374 = 1;
  return true;
}

bool AirHitReactVf28(const JumpLocal& d, const AirHitReactTail& t, AirHitReactVf28Calls& c) {
  if (t.recover == 0) return c.JumpLanding();
  if (!t.knockdown && !t.knockback) {
    const Mat4* xf = c.Transform();
    const float posY = xf ? xf->r[3].y : FloatFromBits(0xc9800000);  // .data 0xac3cc64: -1048576 (its initializer)
    const float fall = float(sf(d.startY) - posY);
    JumpLandIdleData data = MakeJumpLandIdleData(c.JumpLandIdleTypeId());
    data.type = uint8_t(d.type);
    data.vy = d.vy;
    data.anim = t.recover;
    data.fallDist = fall;
    data.f4d = 0;
    data.f4e = 1;
    return c.RequestJumpLandIdle(data);
  }
  const MoverStandard& m = c.Mover();
  const sf dt = m.dt;
  const sf k = sf(0.0f) < dt ? sf(1.0f) / dt : sf(0.0f);
  const sf vx = k * ((sf(m.pos.x) - m.prevPos.x) - m.platDisp.x);
  const sf vy = ((sf(m.pos.y) - m.prevPos.y) - m.platDisp.y) * k;
  const sf vz = ((sf(m.pos.z) - m.prevPos.z) - m.platDisp.z) * k;
  const sf nx = m.normal.x, ny = m.normal.y, nz = m.normal.z;
  const sf dot = (nx * vx + ny * vy) + nz * vz;
  const Vec3 vel{float(vx - nx * dot), float(vy - ny * dot), float(vz - nz * dot)};
  ReactRecoverRequest r = ReactRecoverRequestBase(c.ReactRecoverTypeId());
  r.anim = t.recover;
  if (t.keepFacing) {
    r.facing = t.facing;
    r.vel = vel;
  }
  if (t.useF3dc) r.facing = t.f3dc;
  if (!(0.0f >= d.f278)) r.flags |= 1;  // jae: an unordered +0x278 sets it
  if (t.f3f0) {
    const uint8_t* mb = reinterpret_cast<const uint8_t*>(&m);
    c.LandingDamage(Rd<Vec3>(mb, 0x160), Rd<Vec3>(mb, 0x16c));
  }
  return c.RequestReactRecover(r);
}

Vec3 AirHitReactVf57(AirHitReactTail& t, AirHitReactVf57Calls& c) {
  if (Zero(c.TimeInState())) {  // jne: an unordered time takes this branch too
    const GraphRootMotion g = c.ClipFacing();
    const Mat4& T = c.Transform();
    const sf x = g.move.x, y = g.move.y, z = g.move.z;
    const sf wx = (y * T.r[1].x + x * T.r[0].x) + z * T.r[2].x;
    const sf wy = (y * T.r[1].y + x * T.r[0].y) + z * T.r[2].y;
    const sf wz = (y * T.r[1].z + x * T.r[0].z) + z * T.r[2].z;
    const sf e = FloatFromBits(0x38d1b717);  // 0.0001
    if (fabs_bits(wx) > e || fabs_bits(wy) > e || fabs_bits(wz) > e) {
      const Vec3 v = FlatOr(wx, wz, t.flat);
      const Vec3 f = Rotate(Row(T, 2), QuatFromTo(v, t.flat));
      t.facing = FlatOr(f.x, f.z, {f.x, 0.0f, f.z});
    }
  }
  t.facing = Rotate(t.facing, c.FrameRoot());
  return t.facing;
}

bool AirHitReactVf58(const AirMotionDriver& d) {
  const sf e = FloatFromBits(0x38d1b717);
  return fabs_bits(sf(d.f198.x)) > e || fabs_bits(sf(d.f198.y)) > e || fabs_bits(sf(d.f198.z)) > e;
}

// ---- processor --------------------------------------------------------------------------------------------

void AirHitReactProcOnEnter(AirHitReactProcTail& p, const uint8_t* request, uint32_t directionVar,
                            AirHitReactProcEnterCalls& c) {
  c.GraphRestart();
  p.level = int8_t(request[kAhrLevel]);
  const uint8_t f = request[kAhrFlags];
  p.knockdown = (f >> 1) & 1;
  p.knockback = (f >> 4) & 1;
  if ((f >> 3) & 1) {
    c.ActorFlag11();
    if ((f >> 5) & 1) c.KnockdownComponent();
  }
  c.SetGraphInt(directionVar, int8_t(request[kAhrDirection]));
  c.SetGraphVar(0x4548da6, Rd<uint32_t>(request, kAhrDirTag));
  const uint32_t location = Rd<uint32_t>(request, kAhrBc);
  if (location) c.CombatLocation(location);
  c.MacroSet(0x20000000);
  c.JumpOnEnter();
  c.CameraGroupEnter(request + kAhrHandle);
  c.Targeting2c8(false);
  p.f49e = 0;
  c.StartedEvent(p.level);
  c.BodySize();
  c.Listen();
}

void AirHitReactProcOnExit(const uint8_t* nextRequest, AirHitReactProcExitCalls& c) {
  c.JumpOnExit();
  c.ActorFlag11Clear();
  uint32_t clip;
  const bool keepGroup = c.NextIsRecover() && c.CurrentClip(&clip) && Rd<uint32_t>(nextRequest, 0x24) == clip;
  if (!keepGroup) c.CameraGroupLeave();
  c.Targeting2c8(true);
  c.Actor9d8840();
  c.MacroClear(0x20000000);
  c.BodySizeClear();
}

float AirHitReactProcVf22(const AirHitReactProcTail& p) {
  return p.level > 3 ? FloatFromBits(0x3eaa7efa) : FloatFromBits(0x3f4ccccd);
}

float AirHitReactProcVf24(const AirHitReactProcTail& p, AirHitReactProcVf24Calls& c) {
  if (p.knockback) {
    const float t = c.TimeInState();
    const sf left = sf(1.0f) - c.GraphPhase();
    const sf end = sf(c.GraphDuration()) * left + t;
    if (end >= sf(1.0f)) return 1.0f;  // jb: unordered falls through to the level's
  }
  return p.level > 3 ? FloatFromBits(0x3d4ccccd) : FloatFromBits(0x3ecccccd);
}

void AirHitReactProcVf32(AirHitReactProcVf32Calls& c) {
  float yaw, pitch;
  if (!c.MessageField(0x3ecc7218, &yaw)) return;
  if (!c.MessageField(0x3cb31d7d, &pitch)) return;
  const sf a = fmin_sse(fmax_sse((sf(yaw) - FloatFromBits(0xbfc90fdb)) * FloatFromBits(0x3ea2f983), sf(0.0f)), sf(1.0f));
  const sf b = fmin_sse(fmax_sse((sf(pitch) - FloatFromBits(0xc0490fdb)) * FloatFromBits(0x3e22f983), sf(0.0f)), sf(1.0f));
  c.SetGraphFloat(0xb9381d66, float(b));
  c.SetGraphFloat(0x9de5bef1, float(a));
}

}  // namespace msm2::state
