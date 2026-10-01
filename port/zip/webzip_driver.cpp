// HeroStateWebZipLocal (driver) OnEnter 0x1394260 (docs/re/webzip.md section 4).
#include <cstring>

#include "msm2/zip.h"
#include "msm2/zip_crest.h"

namespace msm2::zip {
namespace {

template <class T>
T rd(const uint8_t* p, size_t off) {
  T v;
  std::memcpy(&v, p + off, sizeof v);
  return v;
}
uint8_t bit(uint32_t f, int n) { return (f >> n) & 1; }

}  // namespace

void DriverConstruct(WebZipDrv& d) {
  d.h140 = d.h144 = 0xffff;
  for (uint32_t& h : d.vert_h) h = 0xffff;
  for (uint32_t& h : d.fan_h) h = 0xffff;
  d.u28c = 0;
}

void DriverPlatformMoved(WebZipDrv& d, ZipPlatform& w) {
  const Quat q = w.PlatformYaw();
  d.target = w.PlatformPoint(d.target);
  d.td_67 = Rotate(d.td_67, q);
  d.dir = Rotate(d.dir, q);
  d.dir0 = Rotate(d.dir0, q);
  d.vin = Rotate(d.vin, q);
}

void DriverEnter(WebZipDrv& d, const uint8_t* td, const Vec3& hero_pos, const Vec3& mover_vel, uint8_t mover_744) {
  const uint8_t* t = td + 0x23;
  uint32_t f = rd<uint32_t>(t, 0x60);
  d.aimed = bit(f, 1);
  d.f300 = bit(f, 2);
  d.f2fc = bit(f, 0);
  d.f2fd = bit(f, 25);
  d.f2fe = bit(f, 21);
  d.f30b = bit(f, 18);
  d.ground_cfg = bit(f, 23);
  d.f301 = bit(f, 3);
  d.f304 = bit(f, 5);
  d.f305 = bit(f, 6);
  d.f306 = bit(f, 10);
  d.f307 = t[0x63] & 1;
  d.f308 = bit(f, 11);
  d.target = rd<Vec3>(t, 0x38);
  d.td_67 = rd<Vec3>(t, 0x44);
  d.td_hdl = rd<uint64_t>(t, 0);
  d.td_2b = rd<uint32_t>(t, 8);
  d.td_2f = rd<uint32_t>(t, 0xc);
  d.td_7f = rd<float>(t, 0x5c);
  d.f316 = bit(f, 13);
  d.f315 = bit(f, 12);
  d.td_93 = rd<uint32_t>(td, 0x93);
  d.td_8b = rd<uint32_t>(td, 0x8b);
  d.td_8f = rd<uint32_t>(td, 0x8f);
  d.td_a3 = rd<uint32_t>(td, 0xa3);
  d.u2e0 = -1e30f;
  d.full_dir = bit(rd<uint32_t>(td, 0xa8), 2);
  d.probe_170 = 1e30f;
  d.ceiling = 1e30f;
  d.h140 = 0xffff;
  d.probe_low = 1e30f;
  d.wall_dist = 1e30f;
  d.h144 = 0xffff;
  d.f303 = 0;
  d.f302 = (t[0x60] & 0x30) != 0;
  Vec3 dv{d.target.x - hero_pos.x, d.target.y - hero_pos.y, d.target.z - hero_pos.z};
  if (!d.full_dir) dv.y = 0.0f;
  d.dir = Norm(dv);
  d.dir0 = d.dir;
  d.ratio = 1.0f;
  d.exited = 0;
  d.f30c = 0;
  d.f310 = 0;
  d.f311 = 0;
  d.f312 = 1;
  d.f313 = 0;
  d.f314 = 0;
  d.rezip_count = rd<uint32_t>(td, 0x9b);
  d.vin = mover_vel;
  d.f309 = bit(f, 15) && d.td_2b != 0;
  d.f30a = mover_744;
  d.u28c = 0;
  d.fan_checked = 0;
  d.fan_on = 0;
  std::memset(d.fan_h, 0, sizeof d.fan_h);
}

float ExitAirTime(float vy, float rise_gravity, float fall_gravity) {
  float x = vy / rise_gravity;
  float k = rise_gravity / fall_gravity;
  return k * x + x;
}

uint32_t SetupConfigGetter(uint32_t targets, bool holder_58, bool actor_14543b0, bool ground_cfg) {
  if (targets != 0 && !holder_58) return 0x107d340;
  if (actor_14543b0) return 0x107d3e0;
  if (ground_cfg) return 0x107d390;
  return 0x107d430;
}

uint32_t JumpAnimId(uint32_t type, uint32_t st, bool a, bool b) {
  if (type == 1) return b ? 0x6ae60865 : (a ? 0xdb5a5c1d : 0x0f1b63c2);
  if (type == 4) return a ? 0x64fd8436 : 0xb0bcbbe9;
  if (type == 5) return 0x6fbdbda4;
  if (type - 2u <= 1u) return 0x58c617f3;
  if (st == 0 || st == 3) return b ? 0xa8e8484c : (a ? 0x19541c34 : 0xe51aa00c);
  if (st == 1) return b ? 0xbabac065 : (a ? 0x0b06941d : 0x29f05af0);
  if (st - 4u <= 1u) return b ? 0x26998993 : (a ? 0x9725ddeb : 0x4364e234);
  return b ? 0x39042227 : (a ? 0x88b8765f : 0x5cf94980);
}

void ForceReturnTD(const WebZipDrv& d, uint32_t type_id, uint8_t (&td)[0x33]) {
  std::memset(td, 0, sizeof td);
  std::memcpy(td, &type_id, 4);
  td[4] = 0x33;
  std::memcpy(td + 0x23, &d.target, 12);
}

bool CheckTransitions(WebZipDrv& d, float time_in_state, float T, CheckWorld& w) {
  if (!d.f307 && !d.f306 && !d.f308 && w.TransitionSwim()) return true;
  if (!ExitGate(time_in_state, T)) return false;
  if (d.f2fc) return w.EntityExit();
  if (d.f2fd) {
    uint8_t td[0x33];
    ForceReturnTD(d, w.ForceReturnTypeId(), td);
    return w.RequestForceReturn(td);
  }
  ExitParams p{};
  p.target = d.target;
  p.dir = &d.dir;
  p.vin = d.vin;
  p.wall_dist = d.wall_dist;
  p.ceiling = d.ceiling;
  p.rezip_count = d.rezip_count;
  p.aimed = d.aimed;
  p.b31 = d.f301;
  p.ground_cfg = d.ground_cfg;
  ExitResult r = d.full_dir ? w.LaunchVelocity(p) : w.ExitVelocity(p);
  if (!r.lockout_set) __builtin_trap();  // the original then reads uninitialised stack
  uint32_t id = 0x84afbe9;
  if (d.td_8b != 0)
    id = d.td_8b;
  else if (!d.f301)
    id = JumpAnimId(d.td_93, w.TrackerJumpState(), d.f315 != 0, d.f315 && d.f316);
  if (d.td_93 != 4) w.TrackerF329f0();
  w.MomentumReward(d.vin, r.vel);
  const uint32_t flags = d.f301 && !d.f2fc ? 0x2008 : 0x2000;
  d.ratio = ExitAirTime(r.vel.y, r.rise_gravity, r.fall_gravity);
  d.exited = 1;
  w.SetZipLockout(r.lockout);
  if (d.td_93 == 4) w.ZipLockoutF1162120();
  state::SwingJumpData td;
  td.anim = id;
  td.gravity = r.rise_gravity;
  td.jumpGravity = r.fall_gravity;
  if (d.full_dir) {
    td.f20 = r.ttp;
    td.f30 = Ramp(NegElev(d.dir), -FloatFromBits(0x3fc90fdbu), FloatFromBits(0x3fc90fdbu));
  }
  if (!w.SwingJump(r.vel, td, flags)) return false;
  const float h = d.ratio * 0.5f;
  w.ReleaseBlend(h, d.ratio);
  w.ReleaseBlend(h, d.ratio);
  return true;
}

ExitResult SlingExitVelocity(const WebZipDrv& d, const Vec3& p) {
  const sf dz = sf(d.target.z) - p.z, dx = sf(d.target.x) - p.x;
  const sf hd = LenXZ_MaxZX(dx, dz);
  const sf dirx = d.dir.x, diry = d.dir.y, dirz = d.dir.z;
  const sf along = (diry * d.vin.y + dirx * d.vin.x) + sf(d.vin.z) * dirz;
  const sf S = fmax_sse(fmax_sse(fmin_sse(sf(20.0f) - along, sf(2.0f)), sf(0.0f)) + along, sf(14.0f));
  const sf H = (sf(d.target.y) - p.y) + 5.0f;
  const sf k = Sat((hd - 1.0f) * FloatFromBits(0x3e124925u));
  const sf T = fmin_sse((((sf(5.0f) - k * 5.0f) + hd) + 3.0f) / S, sf(0.75f));
  const sf it = sf(1.0f) / T;
  const sf vy = (H + H) * it;
  ExitResult r{};
  r.vel.y = float(vy);
  r.rise_gravity = float(vy * it);
  r.fall_gravity = 24.0f;
  r.ttp = float((sf(1.0f) - k) * FloatFromBits(0x3e4cccceu) + 0.1f);
  const sf q = dirz * dirz + dirx * dirx;
  const bool small = q < sf(FloatFromBits(0x26901d7du));
  const sf f = S / SqrtSS(q);
  r.vel.x = float(small ? S : f * dirx);
  r.vel.z = small ? 0.0f : float(f * dirz);
  r.lockout_set = true;
  return r;
}

void LedgeCrestTD(const AutoLaunchSlingDrv& s, uint64_t handle, uint8_t (&td)[0x54]) {
  const WebZipDrv& d = s.z;
  std::memset(td, 0, sizeof td);
  const uint32_t type_id = kTdTypeLedgeCrest;
  std::memcpy(td, &type_id, 4);
  td[4] = 0x54;
  std::memcpy(td + 0x24, &handle, 8);
  std::memcpy(td + 0x2c, &d.td_7f, 4);
  td[0x30] = d.f30b;
  const uint32_t anim = 0xbbf6fd08u;
  std::memcpy(td + 0x34, &anim, 4);
  std::memcpy(td + 0x38, &d.dir, 12);
  const float tail[4] = {4.0f, FloatFromBits(0x3ee66666u), s.f318, 1.5f};
  std::memcpy(td + 0x44, tail, 16);
}

bool SlingCheckTransitions(AutoLaunchSlingDrv& s, float time_in_state, float T, const Vec3& hero_pos,
                           SlingCheckWorld& w) {
  WebZipDrv& d = s.z;
  if (!ExitGate(time_in_state, T)) return false;
  if (s.ledge_crest) {
    uint8_t td[0x54];
    LedgeCrestTD(s, w.TargetEntityHandle(d.td_hdl), td);
    return w.RequestLedgeCrest(td);
  }
  ExitResult r = SlingExitVelocity(d, hero_pos);
  const bool both = d.f315 && d.f316;
  uint32_t id = JumpAnimId(d.td_93, w.TrackerJumpState(), d.f315 != 0, both);
  if (!both) id = 0xc3e028a;
  w.TrackerF329f0();
  w.MomentumReward(d.vin, r.vel);
  d.exited = 1;
  d.ratio = ExitAirTime(r.vel.y, r.rise_gravity, r.fall_gravity);
  state::SwingJumpData td;
  td.anim = id;
  td.gravity = r.rise_gravity;
  td.jumpGravity = r.fall_gravity;
  td.blend = r.ttp;
  if (!w.SwingJump(r.vel, td, 0)) return false;
  w.ReleaseBlend(d.ratio * 0.5f, d.ratio);
  return true;
}

void EntryEffects(WebZipDrv& d, EffectsWorld& w) {
  w.CameraForcedMode();
  if (d.f304) w.CameraHold();
  if (!d.f313) {
    const uint32_t d4 = w.CameraModeD4();
    const uint32_t mode = w.CameraMode();
    if (d4 == 3 || mode == 3) {
      w.CameraZipMode();
      d.f314 = 1;
    }
    d.f313 = 1;
  }
  if (d.f305 && !(d.u2e0 < -1e30f || d.u2e0 > -1e30f)) {
    d.u2e0 = FloatFromBits(0x3e19999au);
    return;
  }
  d.u2e0 = -1.0f;
  if (d.f309) {
    d.u28c = w.EntityModifier(d);
    return;
  }
  if (!w.CameraActive() || d.full_dir) return;
  const EffectsWorld::Reaim r = w.CameraReaim(d);
  d.f310 = r.f310;
  if (r.called) d.u28c = r.handle;
}

void ZipCameraExit(const WebZipDrv& d, bool full, CameraExitWorld& w) {
  if (!w.CameraPresent()) return;
  w.ClearForcedMode();
  if (d.f309) w.ReleaseTarget();
  if (!w.CameraActive() || w.HtmF7ffBit2()) return;
  if (!full && !(d.f312 && !d.f2fc && !d.f2fd && !d.f301 && !d.f309 && !d.f30a && w.FollowMode() == 8)) return;
  w.SwingCamZOverride();
  w.ExitShake();
}

void DriverExit(WebZipDrv& d, ExitWorld& w) {
  w.BaseExit();
  ZipCameraExit(d, false, w);
  if (d.f311 && w.Component88Off()) d.f311 = 0;
  if (d.f30c && w.Component1b0Off()) d.f30c = 0;
  if (!d.exited) return;
  w.ExitEvent();
  if (d.f310) w.StickClamp(d.dir);
}

void SlingExit(WebZipDrv& d, ExitWorld& w) {
  DriverExit(d, w);
  w.SwingCamExit();
}

}  // namespace msm2::zip
