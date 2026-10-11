// Hero::HeroSpiderAssaultManager's focus bars (msm2/finisher.h), from the disassembly: AddFocus / SpendFocus 0x10f1ed0, the bar
// counts 0x10f28f0 / 0x10f2910 and the resets 0x10f2d50 / 0x10f3130. FocusAvailable 0x10f2b60 is wamuser::FocusAvailable.
#include "msm2/finisher.h"

namespace msm2::finisher {

namespace {
constexpr float kOne = FloatFromBits(0x3f800000);  // .rdata 0x52f5cb8
const sf kZero = 0.0f;
bool Unordered(float x) { return !(x == x); }

// 0x10f1f40 .. 0x10f20d9: the amount scaled by the segment's focus multiplier, the rage mode, the perks and the hero's own factors.
sf Gain(const Focus& m, float amount, uint32_t flags, const FocusConfig& cfg, FocusEnv& e) {
  const sf x10 = kOne;
  sf x8 = kZero, x6 = kOne;
  if (amount > 0.0f) {
    if (!(flags & 2)) {
      const uint32_t open = m.at<uint32_t>(Focus::kOpen);
      if (open < cfg.segmentCount) x6 = cfg.segments[open].focusMultiplier;
      if (e.RageActive()) x8 = sf(cfg.rageModeMultiplier) - x10;
      float v;
      if (e.PerkBonus(&v)) {
        const sf x1 = sf(v) + x8;
        x8 = x1 - x10;
      }
      if (e.PerkScale(&v)) x6 = sf(v) * x6;
      x8 = fmax_sse(x8, kZero);
    }
    const float scale = m.at<float>(Focus::kScale);
    if (!(scale == kOne) && !Unordered(scale)) x6 = x6 * sf(scale);  // vucomiss: equal or unordered skips
    if (!(flags & 8)) x6 = x6 * sf(e.FocusScale());
  }
  return sf(amount) * ((x8 + x10) * x6);
}

// 0x10f20dd .. 0x10f219d: a gain posts its event; false when nothing can change (the last bar is full, or nothing is left to spend).
bool CanChange(const Focus& m, sf gain, FocusEnv& e) {
  bool check = true;  // the open-bar test at 0x10f2154 (a loss skips it)
  if (gain > kZero) {
    FocusEvent& ev = e.Post(kEventGain);
    ev.f138 = float(gain);
    ev.flags8 |= 0x200;
    ev.flags18 |= 0x200;
  } else if (gain < kZero || Unordered(float(gain))) {
    check = false;
  }
  if (check) {
    const uint32_t open = m.at<uint32_t>(Focus::kOpen);
    if (!(open < BarsAvailable(m) - 1)) {
      if (!(m.max(open) > m.fill(open))) return false;
    }
    if (gain > kZero) return true;
  }
  if (m.at<uint32_t>(Focus::kOpen) != 0) return true;
  const float fill0 = m.fill(0);
  return !(fill0 == 0.0f || Unordered(fill0));
}

// 0x10f219d .. 0x10f23cc: fill the bars up, or empty them from the open one down.
void MoveBars(Focus& m, sf gain, uint32_t avail, uint32_t flags, FocusEnv& e) {
  uint32_t* open = &m.at<uint32_t>(Focus::kOpen);
  if (gain > kZero) {
    sf rest = gain;
    for (;;) {
      if (*open >= avail) break;
      if (!(rest > kZero)) break;
      const sf fill = m.fill(*open), room = sf(m.max(*open)) - fill;
      const sf take = room < rest ? room : rest;  // vminss: the second operand when either is NaN
      m.fill(*open) = float(fill + take);
      rest = rest - take;
      if (!(m.max(*open) > m.fill(*open))) {
        if (*open >= avail - 1) break;
        *open += 1;
      }
      if (!(rest > kZero)) break;
    }
    uint32_t next = 0;
    if (avail != 0) {
      next = avail - 1;
      if (int64_t(int32_t(*open)) < int64_t(next)) next = *open;
    }
    *open = next;
    if (flags & 0x20) {
      FocusEvent& ev = e.Post(kEventBarStep);
      ev.bytes138[1] = 1;
      ev.flags8 |= 0x400;
      ev.flags18 |= 0x400;
    }
    return;
  }
  if (gain < kZero || Unordered(float(gain))) {
    sf rest = gain;
    for (;;) {
      const sf fill = m.fill(*open), spend = -rest;
      const sf took = fill < spend ? fill : spend;
      m.fill(*open) = float(fill - took);
      rest = rest + took;
      if (!(sf(m.fill(*open)) <= kZero)) {  // vcomiss 0, fill; jb: also taken for a NaN
        if (rest < kZero || Unordered(float(rest))) continue;
        break;
      }
      if (*open == 0) break;
      if (rest >= kZero) break;
      *open -= 1;
    }
  }
  if (*open == 0) {
    const float fill0 = m.fill(0);
    if (fill0 == 0.0f || Unordered(fill0)) e.Post(kEventEmpty);
  }
}
}  // namespace

uint32_t BarCount(const Focus& m) {
  return (m.at<uint8_t>(Focus::kFlags) & 0x20) ? m.at<uint32_t>(Focus::kCountAlt) : m.at<uint32_t>(Focus::kCount);
}

uint32_t BarsAvailable(const Focus& m) {
  const uint32_t count = BarCount(m), used = m.at<uint32_t>(Focus::kUsed);
  return used >= count ? 0 : count - used;
}

void AddFocus(Focus& m, float amount, uint32_t flags, FocusEnv& e) {
  m.at<double>(Focus::kStamp) = e.Clock();
  const uint8_t d9 = m.at<uint8_t>(Focus::kFlags);
  if (!(d9 & 0x10)) return;
  if (amount == 0.0f || Unordered(amount)) return;  // vucomiss: equal or unordered
  if ((d9 & 2) && amount < 0.0f) return;
  if (!(d9 & 8) && amount > 0.0f) return;
  const FocusConfig& cfg = e.Config();
  const sf gain = Gain(m, amount, flags, cfg, e);
  if (!CanChange(m, gain, e)) return;
  const uint32_t before = m.at<uint32_t>(Focus::kFull);
  const uint32_t avail = BarsAvailable(m);
  MoveBars(m, gain, avail, flags, e);
  // The full-bar count follows the open bar (the last open bar counts once it is full).
  const uint32_t open = m.at<uint32_t>(Focus::kOpen);
  uint32_t full = open;
  m.at<uint32_t>(Focus::kFull) = full;
  if (open == avail - 1 && !(m.max(open) > m.fill(open))) {
    full = open + 1;
    m.at<uint32_t>(Focus::kFull) = full;
  }
  if (before == full) return;
  // The segment's damage multiplier on the DamageModMultOutgoing component (created on first use), the rage meter and cooldown factors.
  const sf damage = full == 0 ? sf(kOne) : sf(cfg.segments[full - 1].damageMultiplierWhenFull);
  Obj dm = e.ResolveDamageMod(m.at<uint32_t>(Focus::kDamageMod));
  bool set = true;
  if (!dm) {
    if (damage == sf(kOne) || Unordered(float(damage))) {
      set = false;
    } else {
      uint32_t handle;
      dm = e.CreateDamageMod(&handle);
      m.at<uint32_t>(Focus::kDamageMod) = handle;
    }
  }
  if (set) e.SetDamageMod(dm, float(damage));
  const uint32_t now = m.at<uint32_t>(Focus::kFull);
  e.SetRageMeterMultiplier(now == 0 ? kOne : cfg.segments[now - 1].rageMeterMultiplier);
  e.SetCooldownRate(now == 0 ? kOne : cfg.segments[now - 1].abilityCooldownRate);
  if (gain > kZero) {
    FocusEvent& ev = e.Post(kEventFullChanged);
    ev.u138 = m.at<uint32_t>(Focus::kFull);
    ev.flags8 |= 0x200;
    ev.flags18 |= 0x200;
    e.Post(kEventFullGain);
    if (m.at<uint32_t>(Focus::kFull) == BarCount(m)) e.ActorEvent(0xaa);
  } else if (gain >= kZero) {
    // gain == 0: no event (0x10f2618 jae)
  } else {
    FocusEvent& ev = e.Post(kEventFullLoss);
    ev.u138 = m.at<uint32_t>(Focus::kFull);
    ev.flags8 |= 0x200;
    ev.flags18 |= 0x200;
    if (m.at<uint32_t>(Focus::kFull) == 0) m.at<uint32_t>(Focus::kClear) = 0;
  }
  // Bars filled during an engaged fight: one event per bar with the time since the last (at most the time since the first).
  const uint32_t full2 = m.at<uint32_t>(Focus::kFull);
  if (full2 <= before) return;
  const sd since = m.at<double>(Focus::kBonusSince);
  if (!(since > sd(0.0))) return;
  if (!e.Engaged()) return;
  const sd x8 = e.Clock2(), x9 = x8 - since;
  uint32_t i = before;
  do {
    const sd x6 = x8 - sd(m.at<double>(Focus::kBonusStamp));
    FocusEvent& ev = e.Post(kEventBonus);
    ev.f148 = float(narrow(sd(dmin_sse(x6.v, x9.v))));
    ev.flags8 |= 0x400;
    ev.flags18 |= 0x400;
    m.at<double>(Focus::kBonusStamp) = x8.v;
    ++i;
  } while (i < full2);
}

void ResetFocusSaved(Focus& m, FocusEnv& e) {
  if (!(m.at<uint8_t>(Focus::kFlags) & 8)) {
    m.at<float>(Focus::kSaved) = 0.0f;
    return;
  }
  const float saved = m.at<float>(Focus::kSaved);
  m.at<uint32_t>(Focus::kFull) = 0;
  m.at<uint32_t>(Focus::kOpen) = 0;
  for (uint32_t i = 0; i < BarCount(m); ++i) m.fill(i) = 0.0f;
  AddFocus(m, saved, 2, e);
  m.at<uint32_t>(Focus::kSaved) = 0;
}

void ResetFocus(Focus& m, float amount, FocusEnv& e) {
  m.at<uint32_t>(Focus::kFull) = 0;
  m.at<uint32_t>(Focus::kOpen) = 0;
  for (uint32_t i = 0; i < BarCount(m); ++i) m.fill(i) = 0.0f;
  AddFocus(m, amount, 2, e);
}

}  // namespace msm2::finisher
