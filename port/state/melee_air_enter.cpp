// HeroStateMeleeAir processor OnEnter 0x1242f30 and its post callback 0x1244140 (msm2/state_melee_air_enter.h).
#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>

#include "msm2/melee_manager.h"
#include "msm2/state_melee_air_enter.h"

namespace msm2::state {

namespace {

using melee::Rd;
template <class T> void Wr(uint8_t* p, size_t off, T v) { std::memcpy(p + off, &v, sizeof v); }
const uint8_t* Def(const uint8_t* m) { return Rd<const uint8_t*>(m, 0x90); }
const uint8_t* Variety(const uint8_t* m) { return Rd<const uint8_t*>(m, 0x98); }

// 0x4b0f80(move): the damage properties' application object is a 0x65f62a4b (and set).
bool Application65(const uint8_t* m, MeleeAirEnterEnv& e) {
  const melee::Move mv{m};
  if (!e.IsA(Rd<const void*>(mv.damage(), 0x28), 0x65f62a4b)) return false;
  return Rd<const void*>(mv.damage(), 0x28) != nullptr;
}

}  // namespace

void MeleeAirEnter(uint8_t* p, const uint8_t* q, MeleeAirEnterEnv& e) {
  Wr<uint32_t>(p, 0x4ac, Rd<uint32_t>(q, 0x9c));
  uint8_t b = p[0x4e4];
  b = uint8_t(((uint8_t(q[0xb5] << 3) ^ b) & 8) ^ b);
  p[0x4e4] = b;
  Wr<uint32_t>(p, 0x4d8, Rd<uint32_t>(q, 0xa4));
  p[0x475] |= 1;
  Wr<float>(p, 0x4e0, -1.0f);
  p[0x4e4] = b & 0x89;
  const uint8_t* m = e.MoveOf(Rd<uint32_t>(p, 0x4ac));
  if (!m) throw std::logic_error("MeleeAirEnter: the request's move does not resolve (0x1242f30 reads it untested)");
  Wr<int32_t>(p, 0x4a4, std::min(Rd<int32_t>(m, 0x68), 2));
  for (int32_t i = 0; i < Rd<int32_t>(p, 0x4a4); i++) Wr<uint32_t>(p, 0x49c + 4 * size_t(i), Rd<uint32_t>(m, 0x60 + 4 * size_t(i)));
  if (Rd<int32_t>(p, 0x4a4) < 1) {
    Wr<uint32_t>(p, 0x4a8, 0);
    Wr<uint32_t>(p, 0x4d8, 0);
  } else {
    Wr<uint32_t>(p, 0x4a8, Rd<uint32_t>(p, 0x49c));
    if (Rd<int32_t>(p, 0x4a4) != 1) {
      Wr<uint32_t>(p, 0x4d8, 0);
    } else if (const uint64_t a = e.Actor(Rd<uint32_t>(p, 0x49c))) {
      if (Rd<uint32_t>(p, 0x4d8) == 0)
        e.TargetSpace(p + 0x4b0, e.Transform(a));
      else
        e.TargetSpaceSub(p + 0x4b0, e.Transform(a), Rd<uint32_t>(p, 0x4d8));
    }
  }
  const uint64_t target = e.Actor(Rd<uint32_t>(p, 0x4a8));
  Wr<uint32_t>(p, 0x4dc, Rd<uint32_t>(Variety(m), 0x14));
  const bool app = Application65(m, e) && !q[0xb6];
  p[0x4e4] = uint8_t((p[0x4e4] & 0xfe) | (app ? 1 : 0));
  e.AnimReset(0);
  uint32_t& flags = e.AnimFlags();
  flags = (flags & ~0x100u) | 4;
  if (q[0xa0] & 1) e.AnimRate(0.0f, 0);
  wamuser::HeroWAMUser& u = e.User();
  if (Rd<uint32_t>(q, 0xb7)) e.UserStance(Rd<uint32_t>(q, 0xb7));
  const bool noStance = Rd<uint32_t>(q, 0xb7) == 0;
  e.UserAttack(e.Actor(Rd<uint32_t>(p, 0x4a8)), q + 0xa8, Rd<uint32_t>(p, 0x4ac), noStance);
  e.JumpOnEnter();
  p[0x474] &= 0xbf;
  e.AnimRate(1.0f, 0);
  if (!e.FromWebRush()) {
    float d = 0.0f;
    if (target) {
      const Vec3 h = e.HeroPosition();
      const uint8_t* t = e.Transform(target);
      const float tx = t ? Rd<float>(t, 0x30) : melee::kNoPosition, ty = t ? Rd<float>(t, 0x34) : melee::kNoPosition,
                  tz = t ? Rd<float>(t, 0x38) : melee::kNoPosition;
      // 0x1243234..0x1243293 in instruction order (NaN-exact: sf ops keep the operand order).
      const sf dz = sf(tz) - sf(h.z), dy = sf(ty) - sf(h.y), dx = sf(tx) - sf(h.x);
      const sf ax = sf(std::fabs(float(dx))), ay = sf(std::fabs(float(dy))), az = sf(std::fabs(float(dz)));
      const sf m1 = fmax_sse(az, ay);
      const sf mm = fmax_sse(ax, m1);
      const sf k = sf(1.0f) / mm;
      const sf z = k * dz, y = k * dy, x = k * dx;
      const sf s = (x * x + y * y) + z * z;
      const sf len = sqrt_ss(s) * mm;
      d = sf(0.0f) < mm ? float(len) : 0.0f;
    }
    u.targetDistance = d;
  }
  float clip;
  {
    e.ConfigBegin(e.AnimAsset(e.AnimHandle()));
    e.ConfigFloat(0x737a70ab);
    const float f1 = e.ConfigFloat(0x5c8c0ec0);
    float f2 = e.ConfigFloat(0x581166e2);
    if (!(f2 >= 0.0f)) f2 = e.ConfigFloat(0x2bb08463);
    clip = f2 < 0.0f ? f1 : f2;
    if (!(clip >= 0.0f)) clip = e.AnimLength();
  }
  if ((p[0x4e4] & 8) && e.RateScale(target, clip, p + 0x4b0)) Wr<float>(p, 0x4e0, clip);
  if (!(p[0x4e4] & 2)) {
    const uint8_t* m2 = e.MoveOf(Rd<uint32_t>(p, 0x4ac));
    e.MoveDataFlag(0x80);
    if (p[0x4e4] & 1) {
      e.CollisionScale(1.01f);
      const int32_t n = Rd<int32_t>(p, 0x4a4);
      if (n < 0) throw std::logic_error("MeleeAirEnter: negative target count (0x1242f30 loops to the end pointer)");
      for (int32_t i = 0; i < n; i++) {
        const uint32_t th = Rd<uint32_t>(p, 0x49c + 4 * size_t(i));
        if (m2 && Def(m2)[0x1f2]) {
          e.IgnoreTargetAll(e.Actor(th));
          p[0x4e4] |= 4;
        } else {
          e.IgnoreTarget(e.Actor(th));
        }
      }
    }
    p[0x4e4] |= 2;
  }
  if (target) e.TargetKnockUp(target);
  if (e.IsA(Rd<const void*>(Def(m), 0x258), 0xa8b625e1)) {
    if (const uint8_t* h = Rd<const uint8_t*>(Def(m), 0x258)) {
      if (h[0x31]) e.PostJumpToAir();
      if (h[0x40]) p[0x4e4] |= 0x20;
    }
  }
  e.Cache228Move(Rd<uint32_t>(p, 0x4ac), Rd<uint32_t>(p, 0x1c));
  if (Rd<uint32_t>(p, 0x4a8) == 0) e.Cache228NoTarget(Rd<uint32_t>(p, 0x1c), Def(m)[0x451] == 0);
  if (target) {
    SyncedAnimInit init;
    init.animClass = Rd<uint32_t>(Variety(m), 0x14);
    init.mode = Application65(m, e) ? 1 : 7;
    init.f30 = p[0x4e4] & 1;
    if (Rd<int32_t>(p, 0x4a4) == 1 && e.TargetWamFlag(target)) p[0x4e4] |= 0x10;
    init.clear28 = q[0xb6] != 0;
    for (int32_t i = 0; i < Rd<int32_t>(p, 0x4a4); i++)
      init.targets.push_back({Rd<uint32_t>(p, 0x49c + 4 * size_t(i)), Rd<uint32_t>(Variety(m), 0x24),
                              Rd<uint32_t>(p, 0x4d8)});
    if (!e.IsA(Rd<const void*>(Def(m), 0x258), 0xa8b625e1))
      throw std::logic_error("MeleeAirEnter: HeroStateType is not Air (0x1242f30 reads +0x4c of null)");
    const uint8_t* h = Rd<const uint8_t*>(Def(m), 0x258);
    const int32_t f4c = Rd<int32_t>(h, 0x4c);
    init.f48 = f4c != 0 ? f4c : (Def(m)[0x1f2] ? 1 : 2);
    init.f20 = Rd<uint32_t>(h, 0x44);
    init.f24 = Rd<uint32_t>(h, 0x48);
    Wr<uint32_t>(p, 0x498, e.SyncedAnimCreate(init));
    e.SyncedAnimUser(melee::SelfRel(h + 0x58), Rd<uint32_t>(h, 0x60));
    e.SyncedAnimHero(e.HeroHandle());
    e.SyncedAnimAction(Rd<uint32_t>(Def(m), 0x34));
    if ((m[0xd0] >> 2) & 1) e.SyncedAnimAirCombo(e.HeroHandle());
  }
  e.MeleeStart(Rd<uint32_t>(p, 0x4ac), 0);
  if (Rd<int32_t>(m, 0xac) == 5) {
    Vec3 dir;
    const float qx = Rd<float>(q, 0xa8), qy = Rd<float>(q, 0xac), qz = Rd<float>(q, 0xb0);
    if (std::fabs(qx) > 0.01f || std::fabs(qy) > 0.01f || std::fabs(qz) > 0.01f) {
      dir = {qx, qy, qz};
    } else if (const uint8_t* t = e.Transform(e.HeroActor())) {
      float inv = 0.0f;
      if (Rd<float>(t, 0x78) > 0.0f) inv = 1.0f / Rd<float>(t, 0x78);
      dir = {inv * Rd<float>(t, 0x20), inv * Rd<float>(t, 0x24), inv * Rd<float>(t, 0x28)};
    } else {
      dir = {0.0f, 0.0f, 1.0f};
    }
    e.DodgeStart(Rd<uint32_t>(p, 0x4a8), dir);
  }
  if (q[0xb6]) e.ImpactWindow();
  e.RegisterCallback();
}

void MeleeAirCallback(const uint8_t* p, MeleeAirEnterEnv& e) {
  const uint8_t* m = e.MoveOf(Rd<uint32_t>(p, 0x4ac));
  if (m && (m[0xd0] & 1)) e.SyncedAnimFinisher(Rd<uint32_t>(p, 0x498), e.HeroHandle());
}

}  // namespace msm2::state
