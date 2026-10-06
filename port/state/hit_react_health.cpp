// HeroHealth's hit bookkeeping that the hit reactions read (msm2/state_hit_react.h).
#include <cstring>
#include <stdexcept>

#include "msm2/state_hit_react.h"

namespace msm2::state {

namespace {
template <class T> T Rd(const uint8_t* p, uint32_t off) {
  T v;
  std::memcpy(&v, p + off, sizeof v);
  return v;
}
}  // namespace

void HeroHealthImmunity(uint8_t* packet, uint64_t immunities) {
  const int32_t level = Rd<int32_t>(packet, kPktKnockback);
  if (level < 0) return;  // js
  if (level >= 64) throw std::logic_error("0xee4c00: KnockbackLevel past HeroHealth +0x220's qword");
  if (!((immunities >> level) & 1)) return;
  const uint64_t twitch = 1;  // KnockbackLevel 1, KnockbackAmount 0
  std::memcpy(packet + kPktKnockback, &twitch, 8);
}

void HeroHealthStagger(HeroHealthView& h, const uint8_t* packet, double previousApplied, double now,
                       float consecutiveHitTime) {
  const float since = float(now - previousApplied);
  const float amount = Rd<float>(packet, kPktKnockbackAmount);
  if (since > consecutiveHitTime) h.stagger = amount;  // ja: unordered adds
  else h.stagger = h.stagger + amount;
}

float HeroHealthTimeSinceHit(const HeroHealthView& h, double now, bool packetCustomFa935c55) {
  const float t = fmax_sse(float(now - h.appliedTime), 0.0f);
  if (!(float(now - h.reactedTime) > t)) return FloatFromBits(0x7149f2ca);  // jbe: unordered too
  if (h.packet && (((Rd<uint32_t>(h.packet, kPktResponseFlags) >> 2) & 1) || packetCustomFa935c55))
    return FloatFromBits(0x7149f2ca);
  return t;
}

}  // namespace msm2::state
