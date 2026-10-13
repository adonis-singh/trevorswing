// WAM::WAMFinisherStateTracker (msm2/finisher.h), from the disassembly: 0xfc4500, 0xfc4580, 0xfc4320, 0xfc4440, 0xfc4570,
// 0xfc4cc0 / 0xfc4cd0, 0xfc3a10, 0xfc3a80, 0xfc3c10 and 0xfc4a40, and the two graph nodes' decisions 0xfd7700 / 0xfd7770.
#include "msm2/finisher.h"

#include <cstring>

namespace msm2::finisher {

namespace {
constexpr float kOne = FloatFromBits(0x3f800000);        // .rdata 0x52f5cb8
constexpr float kLockDelay = FloatFromBits(0x3e19999a);  // .rdata 0x52f9958: 0.15 s before the prompt shows

// WAMTarget flags (enum 0xab516b88, +0x108 | +0x10c).
constexpr uint32_t kImmune = 0x20000, kVulnerable = 0x40000;

bool Bit(uint32_t lo, uint32_t hi, int n) { return (((lo >> n) | (hi >> n)) & 1) != 0; }
bool Flag(Obj wt, TrackerEnv& e, int n) { return Bit(e.TargetFlagsLow(wt), e.TargetFlagsHigh(wt), n); }
Actor UserActor(const wamuser::HeroWAMUser& u) {
  Actor a;
  std::memcpy(&a, reinterpret_cast<const uint8_t*>(&u) + 0x10, sizeof a);  // the component's actor
  return a;
}
}  // namespace

uint32_t Level(const Tracker& t, TrackerEnv& e) {
  const Obj h = e.Resolve(t.health());
  if (h && e.IsHealth(h) && e.HealthLocked(h) != 0) return 0;
  if (t.at<uint8_t>(Tracker::kState) & 8) return 0;
  return t.at<uint32_t>(Tracker::kLevel);
}

bool CanFinish(const Tracker& t, uint32_t bars, TrackerEnv& e) {
  if (!(t.at<uint8_t>(Tracker::kState) & 1)) return false;
  if (bars < Level(t, e)) return false;
  if (const Obj wt = e.Resolve(t.target())) {
    const uint32_t lo = e.TargetFlagsLow(wt), hi = e.TargetFlagsHigh(wt);
    const uint32_t flags = hi | lo;
    if (flags & kImmune) return false;
    if (!(flags & kVulnerable)) return false;
  }
  if (e.BlockingBehavior(t.actor(), true)) return false;
  uint8_t allow;
  if (e.AllowActiveFinishers(t.actor(), &allow)) return allow != 0;
  return true;
}

bool CanKill(const Tracker& t, TrackerEnv& e) {
  if (!e.Globals().b99c9b74) return true;
  const float damage = t.at<float>(Tracker::kDamage), percent = t.at<float>(Tracker::kPercent);
  if (0.0f > damage) {                       // vcomiss 0, [+0x68]; ja: a percent of the health
    if (percent < 0.0f || !(percent == percent)) return true;
    if (percent >= kOne) return true;
    const Obj h = e.Resolve(t.health());
    if (!h) return true;
    if (!(e.HealthFraction(h) > percent)) return true;
  } else {                                   // a flat damage
    const Obj h = e.Resolve(t.health());
    if (!h) return true;
    if (!(e.HealthNow(h) > damage)) return true;
  }
  const Obj wt = e.Resolve(t.target());
  if (!wt) return false;
  return Flag(wt, e, 20);                    // kForceLethal (0x100000)
}

float DamageScale(const Tracker& t, TrackerEnv& e) {
  const float damage = t.at<float>(Tracker::kDamage);
  if (damage >= 0.0f) return damage;
  const float p = t.at<float>(Tracker::kPercent);
  const sf x7 = p < 0.0f ? sf(kOne) : sf(p);  // vcmpltss, vblendvps with 1.0
  const Obj h = e.Resolve(t.health());
  sf x6 = kOne;
  if (h) x6 = x7 * sf(e.HealthMax(h));        // vmulss xmm6, xmm7, [h+0xa0]
  if (!(t.at<uint8_t>(Tracker::kFlags) & 0x20)) return float(x6);
  // The original reads the handle at h + 0x1c here: a health component is always present when bit 5 is set.
  const Obj own = h ? e.ResolveSelf(h) : nullptr;
  if (!own || !e.IsHealth(own)) return float(x6);
  return float(sf(e.HealthPhase(own)) * x7);
}

bool FlatDamage(const Tracker& t) { return !(t.at<float>(Tracker::kDamage) < 0.0f); }

bool FinisherLocked(const Tracker& t, TrackerEnv& e) {
  if (t.at<uint8_t>(Tracker::kState) & 2) return false;
  const Obj wt = e.Resolve(t.target());
  if (!wt) return false;
  if (!(t.at<uint8_t>(Tracker::kState) & 4)) return false;
  if (kLockDelay >= t.at<float>(Tracker::kTimer)) return true;
  return Flag(wt, e, 7);
}

void Configure(Tracker& t, const TrackerSetup& c) {
  t.at<uint8_t>(Tracker::kState) &= 0xf0;
  uint8_t flags = t.at<uint8_t>(Tracker::kFlags);
  flags = uint8_t((flags & 0xe9) | 9);
  t.at<uint8_t>(Tracker::kFlags) = flags;
  t.at<uint64_t>(Tracker::kLevel) = 1;  // level 1 and the timer 0 (one qword store)
  t.at<float>(Tracker::kThreshold) = c.threshold;
  t.at<uint8_t>(Tracker::kAlways) = c.always;
  t.at<float>(Tracker::kDamage) = c.damage;
  t.at<float>(Tracker::kPercentConfig) = c.percent;
  t.at<float>(Tracker::kPercent) = c.percent;
  t.at<uint8_t>(Tracker::kFlags) = uint8_t(((uint8_t(c.ofPhase << 5) ^ flags) & 0x20) ^ flags);
}

void Activate(Tracker& t, ActivateEnv& e) {
  const Actor a = t.actor();
  t.at<uint32_t>(Tracker::kTarget) = e.HandleOf(a, 0xb2173d0);
  t.at<uint32_t>(Tracker::kHealth) = e.HandleOf(a, 0xc21e6b0);
  t.at<uint32_t>(Tracker::kBot) = e.HandleOf(a, 0xad6ec60);
  uint32_t level;
  if (e.HitReactLevel(a, &level)) t.at<uint32_t>(Tracker::kLevel) = level;
}

void UpdateState(Tracker& t, const wamuser::HeroWAMUser* user, float dt, TrackerEnv& e) {
  uint8_t& state = t.at<uint8_t>(Tracker::kState);
  uint8_t& flags = t.at<uint8_t>(Tracker::kFlags);
  state &= 0xfa;
  if (!user) return;
  const Obj wt = e.Resolve(t.target());
  if (!wt) return;
  if (flags & 1) {
    if (!e.Hostile(t.actor(), UserActor(*user))) {
      flags |= 2;
      return;
    }
    flags &= 0xfe;
  }
  const Obj h = e.Resolve(t.health());
  if (h) {
    if (e.HealthDead(h)) return;
    if ((e.HealthByte100(h) >> 1) & 1) return;
  }
  const Switches& g = e.Globals();
  if (!g.b216a20) {
    state |= 1;
    return;
  }
  bool vulnerable = t.at<uint8_t>(Tracker::kAlways) != 0;
  if (!vulnerable) {
    const uint32_t lo = e.TargetFlagsLow(wt), hi = e.TargetFlagsHigh(wt);
    if (g.b99c9b76 && ((lo | hi) & 0x40000001u)) {
      vulnerable = true;
    } else if (g.b99c9b77 && Bit(lo, hi, 10)) {
      vulnerable = true;
    } else if (g.b99c9b78 && Bit(lo, hi, 27)) {
      vulnerable = true;
    } else if (g.b99c9b7b && Bit(lo, hi, 28)) {
      vulnerable = true;
    } else if (g.b99c9b79 && wamuser::HasFlags(*user, 4) && e.NearGroundActor(t.actor()) &&
               [&] {
                 const Obj c = e.Comp5ea5b0(t.actor());
                 return c && e.Test4b1010(c);
               }()) {
      vulnerable = true;
    } else if (const Obj part = e.Resolve(e.TargetPartHandle(wt))) {
      if (g.b99c9b7a && e.PartHas(part, 5)) vulnerable = true;
      else if (e.PartHas(part, 8)) vulnerable = true;
    }
  }
  if (g.b99c9b75 && h) {
    float threshold = t.at<float>(Tracker::kThreshold);
    if (!(threshold >= 0.0f)) threshold = e.UserThreshold(*user);
    const uint8_t keep = state & 0xfb;
    if (threshold < e.HealthNow(h) || !(threshold == threshold) || !(e.HealthNow(h) == e.HealthNow(h))) {
      t.at<float>(Tracker::kTimer) = 0.0f;
      state = keep;
      if (vulnerable) state |= 1;
    } else {
      t.at<float>(Tracker::kTimer) = float(sf(dt) + sf(t.at<float>(Tracker::kTimer)));
      state = uint8_t((vulnerable ? 0 : 4) | keep);
      state |= 1;
    }
  } else if (vulnerable) {
    state |= 1;
  }
}

void Update(Tracker* const* list, int count, float dt, const wamuser::HeroWAMUser* user,
            const FinisherDamagePercents* melee, TrackerEnv& e) {
  for (int i = 0; i < count; ++i) {
    Tracker& t = *list[i];
    uint8_t& flags = t.at<uint8_t>(Tracker::kFlags);
    if (!(flags & 4) && (flags & 8) && melee) {
      sf p = t.at<float>(Tracker::kPercentConfig);
      bool fixed = false;
      if (const Obj bot = e.Resolve(t.bot())) {
        if (const Obj wa = e.BotWeaponActor(bot)) {
          if (const Obj wc = e.FindWeaponComponent(wa)) {
            if (const Obj w = e.Weapon760810(wc)) {
              const float v = e.WeaponPercent(w);
              if (v >= 0.0f) {
                p = v;
                fixed = true;
              }
            }
          }
        }
      }
      if (!fixed && !(p >= sf(0.0f))) {
        if (const Obj bot = e.Resolve(t.bot())) {
          const int kind = e.BotKind(bot);
          if (kind == 3) {
            p = melee->heavyBot;
          } else if (kind != 0xa) {
            if (e.BotIsType(bot, 8)) p = melee->meleeWeaponBot;
            else if (e.BotIsType(bot, 0xa)) p = melee->shieldBot;
          }
        }
      }
      flags &= 0xf7;
      t.at<float>(Tracker::kPercent) = p < sf(0.0f) ? kOne : float(p);
    }
    UpdateState(t, user, dt, e);
    flags = uint8_t((flags & 0xef) | (Level(t, e) == 0 ? 0x10 : 0));
  }
}

bool CanDoFinisherOnTarget(const Tracker* tracker, uint32_t bars, TrackerEnv& e) {
  return tracker && CanFinish(*tracker, bars, e);
}

bool CanFinisherKillTarget(const Tracker* tracker, TrackerEnv& e) { return tracker && CanKill(*tracker, e); }

namespace {
// [WAMTarget +0x6c]: the handle of the target's tracker (0xfd7700 / 0xfd7770).
const Tracker* TrackerOfTarget(const uint8_t* wamTarget, TrackerEnv& e) {
  if (!wamTarget) return nullptr;
  uint32_t handle;
  std::memcpy(&handle, wamTarget + 0x6c, sizeof handle);
  return static_cast<const Tracker*>(e.Resolve(handle));
}
}  // namespace

bool NodeCanDo(const uint8_t* wamTarget, uint32_t bars, TrackerEnv& e) {
  return CanDoFinisherOnTarget(TrackerOfTarget(wamTarget, e), bars, e);
}

bool NodeCanKill(const uint8_t* wamTarget, TrackerEnv& e) { return CanFinisherKillTarget(TrackerOfTarget(wamTarget, e), e); }

}  // namespace msm2::finisher
