// The DamagePacket the hero builds for a target: 0xfb8d00, the damage modifier 0xf104c0, the kill check 0xfbcc30 and
// the packet's status / custom data helpers (docs/re/melee-start.md).
#include <algorithm>
#include <cmath>

#include "msm2/melee_manager.h"

namespace msm2::melee {

namespace {

// 0x3426110 / 0x3426200's test: amount above 0.0001 and a type other than -1 / 0, where -1 / 0 take the packet's Type.
bool StatusType(const DamagePacket& p, float amount, int32_t* type) {
  if (!(0.0001f < amount)) return false;
  if (!(1u < uint32_t(*type) + 1u)) {
    *type = p.type;
    if (*type == -1) return false;
  }
  return *type != 0;
}

void PushStatus(DamagePacket& p, int32_t type, float amount, uint32_t duration, float actionCount) {
  // 0x39ed4b0 appends (member StatusData set), 0x39ef810 inits; then the four writes.
  p.set |= kPkStatusData;
  DamageStatus s;
  s.type = type;
  s.amount = amount;
  s.duration = duration;
  s.set = 1 | 2 | 4;
  if (0.0f <= actionCount) {
    s.actionCount = actionCount;
    s.set |= 8;
  }
  p.status.push_back(s);
}

}  // namespace

void DamagePacket::AddStatus(float a, int32_t type, uint32_t duration, float actionCount) {
  if (!StatusType(*this, a, &type)) return;
  PushStatus(*this, type, a, duration, actionCount);
}

void DamagePacket::AddStatusList(const uint8_t* list, uint32_t count) {
  for (uint32_t i = 0; i < count; i++) {
    const uint8_t* s = list + 0x38 * size_t(i);
    const float a = Rd<float>(s, 0x2c);
    const float ac = Rd<float>(s, 0x34);
    const uint32_t duration = Rd<uint32_t>(s, 0x30);
    int32_t type = Rd<int32_t>(s, 0x28);
    if (StatusType(*this, a, &type)) PushStatus(*this, type, a, duration, ac);
  }
}

DamageCustom* DamagePacket::Find(uint32_t hash) {
  for (DamageCustom& c : custom)
    if (c.hash == hash) return &c;
  return nullptr;
}
const DamageCustom* DamagePacket::Find(uint32_t hash) const {
  for (const DamageCustom& c : custom)
    if (c.hash == hash) return &c;
  return nullptr;
}

void DamagePacket::SetCustom(uint32_t hash, const void* data, uint32_t size) {
  DamageCustom* c = Find(hash);
  if (!c) {
    custom.push_back({hash, {}});
    c = &custom.back();
  }
  c->data.resize(size);
  if (data && size) std::memcpy(c->data.data(), data, size);
}

bool DamagePacket::ReadCustom(uint32_t hash, void* out, uint32_t size) const {
  const DamageCustom* c = Find(hash);
  if (!c) return false;
  const uint32_t n = std::min(size, uint32_t(c->data.size()));
  if (out && n) std::memcpy(out, c->data.data(), n);
  return true;
}

bool DamagePacket::HasName(uint32_t name) const {
  if (name == 0) return false;
  const DamageCustom* c = Find(kCdNames);
  if (!c) return false;
  const uint32_t n = uint32_t(c->data.size()) >> 2;
  for (uint32_t i = 0; i < n; i++)
    if (Rd<uint32_t>(c->data.data(), 4 * size_t(i)) == name) return true;
  return false;
}

void DamagePacket::AddName(uint32_t name) {
  if (name == 0) return;
  if (HasName(name)) return;
  DamageCustom* c = Find(kCdNames);
  if (!c) {
    custom.push_back({kCdNames, {}});
    c = &custom.back();
  }
  const size_t n = c->data.size() >> 2;
  c->data.resize(n * 4 + 4);
  std::memcpy(c->data.data() + n * 4, &name, 4);
}

bool SpecialActionName(uint32_t name) {
  static constexpr uint32_t kNames[] = {
      0x03e1d280, 0x06912c72, 0x0fcf3285, 0x122e3af3, 0x15fcdc60, 0x1a4b2413, 0x1a5d189d, 0x219cda52, 0x2802109f,
      0x376efb81, 0x3e904f29, 0x48596fdd, 0x4aac6774, 0x5a6daad2, 0x61293e48, 0x696d4efc, 0x75daf173, 0x82f5c141,
      0x84c77dd9, 0x86156daf, 0x89a16912, 0x8b526cc9, 0x92d5657b, 0x9cfb431e, 0xa99eabaa, 0xc019433e, 0xc0919817,
      0xc33f58ec, 0xc45cc65c, 0xcc905f0e, 0xd1bac5cf, 0xd691a91f, 0xf2ba6e84, 0xf6645cab, 0xf7119425, 0xff7c7ed8,
  };
  return std::binary_search(std::begin(kNames), std::end(kNames), name);
}

void ApplyDamageModifier(const uint8_t* c, DamagePacket& p, MeleeEnv& e) {
  const uint32_t name = e.DamageModifierName();
  if (p.HasName(name)) return;
  p.AddName(name);
  if (Rd<int32_t>(c, 0x60) != 0) p.requestFlags |= kModifier28, p.set |= kPkRequestFlags;
  if (Rd<int32_t>(c, 0x64) != 0) p.requestFlags |= kModifier27, p.set |= kPkRequestFlags;
  if (Rd<int32_t>(c, 0x68) != 0) p.requestFlags |= kModifier29, p.set |= kPkRequestFlags;
  const float scale = Rd<float>(c, 0x6c);
  if (!(scale < 1.0f || scale > 1.0f)) return;  // ucomiss je: equal or unordered
  if (p.type != 1 && !SpecialActionName(p.damageHash) && p.damageHash != 0xdf1fd09fu && p.damageHash != 0x0a29f879u &&
      p.damageHash != 0x7cee68a6u)
    return;
  float f = scale;
  uint32_t mh = 0;
  p.ReadCustom(kCdMove, &mh, 4);
  if (const uint8_t* mp = e.MoveOf(mh); mp && (Rd<uint8_t>(mp, 0xd0) & 1) && !((p.requestFlags >> 8) & 1)) {
    const Move m{mp};
    const uint64_t a = e.Actor(m.targetCount() > 0 ? m.target(0) : 0);
    if (!(a && e.FinisherReady(a))) f = 1.0f;
  }
  p.amount = f * p.amount;
  p.set |= kPkAmount;
}

void BuildDamagePacket(const wamuser::HeroWAMUser& user, uint32_t mh, int32_t kind, DamagePacket& p, bool flag,
                       MeleeEnv& e) {
  const uint8_t* mp = e.MoveOf(mh);
  if (!mp) return;
  const Move m{mp};
  const uint8_t* dp = m.damage();
  p.damager = e.HeroHandle();
  p.set |= kPkDamager;
  p.type = Rd<int32_t>(dp, kDpType);
  p.set |= kPkType;
  p.amount = Rd<float>(dp, kDpAmount);
  p.set |= kPkAmount;
  const float boss = Rd<float>(dp, kDpBossAmount);
  if (boss >= 0.0f) {
    const uint64_t a = e.Actor(m.targetCount() < 1 ? 0 : m.target(0));
    if (a && e.TargetIsBoss(a)) {
      p.amount = boss;
      p.set |= kPkAmount;
    }
  }
  p.knockback = Rd<int32_t>(dp, kDpKnockback);
  p.set |= kPkKnockback;
  p.knockbackAmount = Rd<float>(dp, kDpKnockbackAmount);
  p.set |= kPkKnockbackAmount;
  p.AddStatusList(SelfRel(dp + kDpStatus), Rd<uint32_t>(dp, kDpStatus + 8));
  p.requestId = mh;
  p.set |= kPkRequestId;
  p.SetCustom(kCdInstance, &mh, 4);  // 0xbe0110: CustomDamageInstanceID { InstanceID = move }
  p.SetCustom(kCdMove, &mh, 4);
  p.SetCustom(kCdKind, &kind, 4);
  p.damageHash = m.actionName();
  p.set |= kPkDamageHash;
  p.AddName(m.actionName());
  if ((m.selector() >> 10) & 1) {
    const uint8_t one = 1;
    p.SetCustom(kCdStealth, &one, 1);
    const void* hst = Rd<const void*>(m.def(), 0x258);
    if (e.IsA(hst, 0x30ae4bd3) && Rd<const void*>(m.def(), 0x258)) {
      // { u32 0x100, 4 unwritten bytes, u64 0, f64 [0x837c640] = 0, u32 [0x837c648] = 0, u8 0, 3 unwritten bytes }
      uint8_t b[0x20] = {};
      b[1] = 1;
      p.SetCustom(kCdPerchSync, b, 0x20);
    }
  }
  if ((mp[0xd0] & 1) && !flag) p.requestFlags |= kForceReact, p.set |= kPkRequestFlags;
  if (kind >= 1 && dp[kDpNoIgnore] && !flag) p.requestFlags |= kForceReact, p.set |= kPkRequestFlags;
  if (dp[kDpKillsTarget]) p.requestFlags = (p.requestFlags & ~kPreventKill) | kKill, p.set |= kPkRequestFlags;
  if ((mp[0xd0] & 1) && !dp[kDpKillsTarget] && m.fa0() == 0) {
    p.requestFlags |= kPreventKill;
    p.set |= kPkRequestFlags;
    const uint64_t a = e.Actor(m.targetCount() > 0 ? m.target(0) : 0);
    float amount;
    if (a && e.FinisherDamage(a, &amount)) {
      p.amount = amount;
      p.set |= kPkAmount;
    }
  }
  if (m.targetCount() > 0 && m.target(0) != 0 && e.CombatCameraOn(m.target(0)))
    p.requestFlags = (p.requestFlags & ~kPreventKill) | kKill | kForceReact, p.set |= kPkRequestFlags;
  const uint8_t* u = reinterpret_cast<const uint8_t*>(&user);
  if (Rd<int32_t>(u, 0x68) != 0) p.SetCustom(kCdUser68, u + 0x68, 0x28);
  if (kind == 2) {
    if ((m.selector() >> 23) & 1) {
      p.weaponNameHash = 0x36acc1b2;
      p.set |= kPkWeaponNameHash;
    }
    if (((m.selector() >> 14) & 1) && e.HasWeb78() && e.Web1069900()) p.AddStatus(100.0f, 0x23, 0, -1.0f);
  }
  if (dp[kDpIsAirTargeter]) {
    const uint64_t s = m.selector();
    if (!((s >> 15) & 1) && !(s & 1) && !((s >> 26) & 1)) {
      if (const float* v = e.AirDamagePerk()) {
        p.amount = p.amount * *v;
        p.set |= kPkAmount;
      }
    }
  }
  if ((p.requestFlags & 0x160) != 0x160 && dp[kDpPreventDeath]) p.requestFlags |= kPreventKill, p.set |= kPkRequestFlags;
  if (m.actionName() == 0x376efb81) {
    uint32_t v;
    if (e.StormBringer(&v)) p.AddStatus(100.0f, 0x2a, v, -1.0f);  // 0xff1b50
  }
  if (((mp[0xd0] >> 3) & 1) && ((mp[0xd0] >> 4) & 1)) {
    if (const float* v = e.EfficientPerk()) {
      p.amount = p.amount + *v;
      p.set |= kPkAmount;
    }
  }
  if (const uint8_t* c = e.DamageModifier(user.damageModifier)) ApplyDamageModifier(c, p, e);
  if (kind < 2) {
    p.requestFlags &= ~kKill;
    p.type = 0;
    p.amount = 0;
    p.knockback = 0;
    p.knockbackAmount = 0;
    p.set |= kPkType | kPkAmount | kPkKnockback | kPkKnockbackAmount | kPkRequestFlags;
  }
}

bool WouldKill(const wamuser::HeroWAMUser& user, uint32_t mh, uint64_t target, MeleeEnv& e) {
  if (!target) return false;
  float ax, ay, az, px, py, pz;
  if (const uint8_t* h = e.Transform(e.HeroActor())) {
    const float s = Rd<float>(h, 0x74);
    const float inv = s > 0.0f ? 1.0f / s : 0.0f;
    az = inv * Rd<float>(h, 0x18);
    ay = inv * Rd<float>(h, 0x14);
    ax = inv * Rd<float>(h, 0x10);
    px = Rd<float>(h, 0x30), py = Rd<float>(h, 0x34), pz = Rd<float>(h, 0x38);
  } else {  // the identity at 0xa019980: row 1 and row 3
    ax = 0.0f, ay = 1.0f, az = 0.0f;
    px = 0.0f, py = 0.0f, pz = 0.0f;
  }
  const uint8_t* t = e.Transform(target);
  const float tx = t ? Rd<float>(t, 0x30) : kNoPosition, ty = t ? Rd<float>(t, 0x34) : kNoPosition,
              tz = t ? Rd<float>(t, 0x38) : kNoPosition;
  const float dz = pz - tz, dy = py - ty, dx = px - tx;
  const float f = (dx * ax + dy * ay) + dz * az;
  float rz = dz - az * f, ry = dy - ay * f, rx = dx - ax * f;
  const float mz = std::fabs(rz), my = std::fabs(ry), mx = std::fabs(rx);
  const float myz = mz > my ? mz : my;
  const float mm = mx > myz ? mx : myz;
  if (mm > 0.0f) {
    const float k = 1.0f / mm;
    const float z = rz * k, y = ry * k, x = rx * k;
    const float s = 1.0f / std::sqrt((x * x + y * y) + z * z);
    rz = z * s, ry = y * s, rx = x * s;
  }
  Vec3 pos;
  if (t) {
    const float lx = Rd<float>(t, 0x40), ly = Rd<float>(t, 0x44), lz = Rd<float>(t, 0x48);
    pos.x = (lx * Rd<float>(t, 0x00) + ly * Rd<float>(t, 0x10)) + (lz * Rd<float>(t, 0x20) + Rd<float>(t, 0x30));
    pos.y = (ly * Rd<float>(t, 0x14) + lx * Rd<float>(t, 0x04)) + (lz * Rd<float>(t, 0x24) + Rd<float>(t, 0x34));
    pos.z = (ly * Rd<float>(t, 0x18) + lx * Rd<float>(t, 0x08)) + (lz * Rd<float>(t, 0x28) + Rd<float>(t, 0x38));
  } else {
    pos = {0.0f, kNoPosition, 0.0f};
  }
  DamagePacket p;
  BuildDamagePacket(user, mh, 2, p, false, e);
  p.target = e.ActorHandle(target);
  p.requestFlags = kSpeculative26;
  p.set |= kPkRequestFlags | kPkTarget;
  p.hitPosition = pos;
  p.hitDirection = {rx, ry, rz};
  p.hitNormal = {-rx, -ry, -rz};
  const uint8_t ctx = e.Hero36a5f00();
  e.DamageOutgoing(p, ctx, target);
  e.DamageIncoming(p, target);
  uint32_t r = 0xffffffffu;
  p.ReadCustom(kCdSpeculative, &r, 4);
  return ((r & 0xfffffffcu) != 0 || r == 1) && (p.responseFlags & 0xf0) == 0 && ((p.responseFlags >> 1) & 1);
}

}  // namespace msm2::melee
