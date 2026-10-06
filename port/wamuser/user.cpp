// HeroWAMUser (0xfb8380..0xfbcb8f), WAMComboTagTracker tags (0xfc2f60, 0xfc36d0, 0xfc33d0), the SpiderAssault focus
// 0x10f2b60 and ParryPowerSetType 0x10872c0. docs/re/wam-user.md.
#include <cstring>

#include "msm2/wallrun.h"
#include "msm2/wam_user.h"

namespace msm2::wamuser {

namespace {

// The flags writes: and/or, then kNone when nothing is left (cmove 1).
uint32_t OrNone(uint32_t f) { return f == 0 ? kNone : f; }

}  // namespace

void SetFlags(HeroWAMUser& u, uint32_t bits) { u.flags = OrNone((bits | u.flags) & ~kNone); }
void ClearFlags(HeroWAMUser& u, uint32_t bits) { u.flags = OrNone(~bits & u.flags & ~kNone); }
bool HasFlags(const HeroWAMUser& u, uint32_t bits) { return (u.flags & bits) != 0; }

void SpiderAssaultOn(HeroWAMUser& u) { u.flags = (u.flags & ~kNone) | kSpiderAssault; }
void SpiderAssaultOff(HeroWAMUser& u) { u.flags = OrNone(u.flags & 0xffffff7eu); }

void ParkourOn(HeroWAMUser& u) {
  u.parkourTime = 0.0f;
  u.flags = (u.flags & ~kNone) | kParkour;
}

void ParkourOff(HeroWAMUser& u, const WAMUserConfig& cfg) {
  if (!(u.flags & kParkour)) return;
  if (sf(cfg.parkourPersist) > sf(0.0f)) {
    u.parkourTime = cfg.parkourPersist;
    return;
  }
  u.flags = OrNone(u.flags & 0xfffff7feu);
}

void MacroSet(HeroWAMUser& u, uint32_t setBits) {
  if (setBits >> 19 & 1) SetFlags(u, kPerch);
  if (setBits >> 20 & 1) SetFlags(u, kBeam);
  if (setBits >> 17 & 1) SetFlags(u, kWall);
}

void MacroCleared(HeroWAMUser& u, uint32_t clearedBits) {
  if (clearedBits >> 19 & 1) ClearFlags(u, kPerch);
  if (clearedBits >> 20 & 1) ClearFlags(u, kBeam);
  if (clearedBits >> 17 & 1) ClearFlags(u, kWall);
}

void ApplyConfig(HeroWAMUser& u, ComboTagTracker* tags, const WAMUserConfig* cfg) {
  u.cfgC0 = 0;
  u.cfgC8 = 0;
  u.flags = OrNone(u.flags & 0xfffdfffeu);
  if (tags) RemoveTag(*tags, u.characterTag);
  if (cfg) {
    if (tags) {
      u.characterTag = cfg->characterComboTag;
      AddTag(*tags, u.characterTag);
    }
    std::memcpy(&u.cfgC0, cfg->f3c, 8);
    std::memcpy(&u.cfgC8, cfg->f3c, 8);
  }
  if (u.characterTag == 0x15) u.flags = (u.flags & ~kNone) | kIsVenom;
}

void PreUpdate(HeroWAMUser& u, WamUserHost& h, float dt) {
  const sf zero(0.0f), t(u.f100), d(dt);
  if (t > zero) {
    if (t > d || d < zero || d != d) {
      u.f100 = float(t - d);
    } else {
      u.f100 = 0.0f;
      u.ff0 = 1;
    }
  }
  u.volume = h.WamVolume();
  Vec3 to;
  if (h.HasTransform()) {
    const sf scale(h.TransformScale());
    const sf inv = scale > zero ? sf(1.0f) / scale : zero;
    const Vec3 f = h.TransformForward();
    to = {float(inv * sf(f.x)), float(inv * sf(f.y)), float(inv * sf(f.z))};
  } else {
    to = {0.0f, 0.0f, 1.0f};
  }
  to = Norm(to);
  u.facing = Norm(wallrun::BlendDir(u.facing, to, -6.0f, dt));
  u.flags = OrNone(u.flags & 0xffffbffeu);
  u.fdc = 0;
  if (u.comboCount != 0 && !(u.f16c & 0x40) && h.CombatState() == 1) u.comboCount = 0;
}

void LocationUpdate(HeroWAMUser& u, WamUserHost& h, float dt) {
  const sf zero(0.0f), height(h.MoverHeight()), contact(h.MoverContactTime()), d(dt);
  const Vec3 vel = h.MoverVelocity();
  const sf vy(vel.y);
  sf ratio = zero, airLimit(0.5f);
  if (!(vy >= sf(-0.0001f)) && height > sf(0.0001f)) {
    ratio = sf(__builtin_bit_cast(float, __builtin_bit_cast(uint32_t, float(height / vy)) & 0x7fffffffu));
    airLimit = sf(1.5f);
  }
  uint32_t f = u.flags;
  const bool wall = (f >> 12) & 1, perch = (f & 0x600) != 0;
  if (!(vy > sf(0.5f)) && height > sf(0.0001f) && !(height > sf(1.5f)))
    f = (f | kNearGround) & ~kNone;
  else
    f = OrNone(f & 0xfffffff6u);
  bool groundCheck;
  if (!perch && !wall && (height > airLimit || (height > sf(0.5f) && ratio > sf(0.3f)))) {
    f = (f | kInAir) & ~kNone;
    u.descentHeight = float(height);
    groundCheck = true;
  } else {
    f = OrNone(f & 0xfffffffau);
    u.descentHeight = 0.0f;
    groundCheck = !wall && !perch;
  }
  if (groundCheck && contact >= zero)
    f = (f | kOnGround) & ~kNone;
  else
    f = OrNone(f & 0xfffffffcu);
  u.flags = f;
  if (height > zero) {
    const sf t(u.f120);
    if (t > d || d < zero || d != d) {
      u.f120 = float(t - d);
    } else {
      u.f120 = 0.0f;
      u.f11c = 0;
    }
  } else {
    u.f11c = 0;
  }
  const sf p(u.parkourTime);
  if (p > zero) {
    if (p > d || d < zero || d != d) {
      u.parkourTime = float(p - d);
    } else {
      f = OrNone(f & 0xfffff7feu);
      u.parkourTime = 0.0f;
      u.flags = f;
    }
  }
  if (h.TrackerSprint()) {
    u.flags = (f | kSprinting) & ~kNone;
  } else if (f & kSprinting) {
    const sf mdt(h.MoverDt());
    const sf inv = mdt > zero ? sf(1.0f) / mdt : zero;
    const Vec3 mv = h.MoverMove(), up = h.MoverUp();
    const sf z = inv * sf(mv.z), x = sf(mv.x) * inv;
    const sf dot = (inv * sf(mv.y) * sf(up.y) + sf(up.x) * x) + sf(up.z) * z;
    const sf pz = z - sf(up.z) * dot, px = x - sf(up.x) * dot;
    if (height > zero || !(pz * pz + px * px >= sf(64.0f))) u.flags = OrNone(f & 0xffffffbeu);
  }
  if (h.HasHealth() && (h.HealthVf0() || sf(h.HealthEe6050()) > zero))
    u.flags = (u.flags | kInvulnerable) & ~kNone;
  else
    u.flags = OrNone(u.flags & 0xfff7fffeu);
}

uint32_t ComboCount(const HeroWAMUser& u, WamUserHost& h) {
  const uint32_t mode = h.ComboMode();
  if (mode == 0) return u.comboCount;
  if (mode == 1) return h.Assault().comboCount;
  return 0xff;
}

bool InCombo(const HeroWAMUser& u, WamUserHost& h) {
  const uint32_t mode = h.ComboMode();
  if (mode > 1) return true;
  return !(ComboCount(u, h) == 0 && u.comboDepth == 0 && !(u.f16c & 0x80));
}

int ComboCap(WamUserHost& h) {
  const uint32_t mode = h.ComboMode();
  if (mode == 0) return h.FinisherStorageBase() + (h.HasExtraFinisherStoragePerk() ? 1 : 0);
  if (mode == 1) {
    const SpiderAssault& s = h.Assault();
    return int(s.fd9 & 0x20 ? s.barCountAlt : s.barCount);
  }
  return mode == 2 ? 0xff : 1;
}

void AddCombo(HeroWAMUser& u, WamUserHost& h) {
  if (h.ComboMode() != 0) return;
  const uint32_t cap = uint32_t(ComboCap(h));
  const uint32_t c = u.comboCount + 1;
  u.comboCount = int64_t(int32_t(c)) < int64_t(uint64_t(cap)) ? c : cap;
}

void AddTag(ComboTagTracker& t, uint32_t tag) {
  if (tag + 1 <= 1) return;
  auto* b = reinterpret_cast<uint8_t*>(&t);
  const uint64_t word = uint64_t(tag) >> 6;
  if (int32_t(tag) >= 0) {
    uint64_t blocked;
    std::memcpy(&blocked, b + 0x58 + word * 8, 8);
    if (blocked >> (tag & 0x3f) & 1) return;
    uint64_t v;
    std::memcpy(&v, b + 0x48 + word * 8, 8);
    v |= 1ull << (tag & 0x3f);
    std::memcpy(b + 0x48 + word * 8, &v, 8);
  }
  const uint64_t zero = 0;
  std::memcpy(b + 0x60 + int64_t(int32_t(tag)) * 8, &zero, 8);
}

void RemoveTag(ComboTagTracker& t, uint32_t tag) {
  if (int32_t(tag) < 0) return;
  t.tags[tag >> 6] &= ~(1ull << (tag & 0x3f));
}

uint64_t Tags(const ComboTagTracker& t) { return t.tags[0] | t.tags[1]; }

float FocusAvailable(const SpiderAssault& s) {
  const bool alt = s.fd9 & 0x20;
  const uint32_t limit = alt ? s.barCountAlt : s.barCount;
  const uint32_t n = s.used < limit ? limit - s.used : 0;
  sf sum(0.0f);
  for (uint32_t i = 0; i < n; i++) sum = sum + (i < limit ? sf(s.bars[i].fill) : sf(0.0f));
  const sf r = sum - sf(s.reserved);
  return float(r > sf(0.0f) ? r : sf(0.0f));
}

int ParryPowerSetType(WamUserHost& h) {
  const int type = h.CharacterType();
  if (type == 2) return ((h.CharacterFlags15d() & 0x10) | 0x20) >> 4;
  if (type == 3) return 5;
  const int mode = h.GameMode();
  if (mode == 1) return h.SuitPowerBit() ? 1 : 0;
  if (mode == 2) return 0;
  if (mode == 3) return 1;
  if (!(h.CharacterFlags15d() & 8)) return 0;
  return h.CharacterCheck10688b0() ? 0 : 1;
}

UserContext ReadUserContext(const HeroWAMUser& u, const ComboTagTracker& tags, WamUserHost& h) {
  UserContext c;
  c.flags = u.flags;
  c.focus = FocusAvailable(h.Assault());
  const uint32_t count = ComboCount(u, h);
  c.comboDepth = u.comboDepth < count ? count : u.comboDepth;
  c.height = h.MoverHeight();
  const int combat = h.CombatState();
  c.combatBits = uint8_t((combat == 3 ? 1 : 0) | (combat == 2 ? 2 : 0));
  c.tags = Tags(tags);
  return c;
}

}  // namespace msm2::wamuser
