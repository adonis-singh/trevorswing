// Input action queries answered from a dump of the HeroButtonCache input object (0x2840 bytes). Blocked actions
// at +0x27ec (count +0x27fc); the action -> slot hash map at +0x48 lives on the heap, but each slot record
// (+0xa18 + slot*0x78) holds its action hash at +0x58, which stands in for the map lookup. Slot record: doubles
// +0x00, +0x08, +0x10, +0x18, float +0x20, flags +0x28. Game time: double at image 0xc10e6f8.
#pragma once
#include <cstdint>
#include <optional>
#include <span>

#include "../state/tree.h"
#include "msm2/math.h"

namespace ab {

struct InputSlot {
  double a18, a20, a28, a30;
  float a38;
  uint32_t flags;
};

inline std::optional<InputSlot> input_slot(std::span<const uint8_t> in, uint32_t action) {
  if (!action) return std::nullopt;
  const uint32_t nBlocked = st::load<uint32_t>(in, 0x27fc);
  for (uint32_t i = 0; i < nBlocked; i++)
    if (st::load<uint32_t>(in, 0x27ec + 4 * i) == action) return std::nullopt;
  if (st::load<uint32_t>(in, 0x58) == 0) return std::nullopt;
  for (uint32_t s = 0; s < 64; s++) {
    const uint32_t r = 0xa18 + s * 0x78;
    if (st::load<uint32_t>(in, r + 0x58) == action)
      return InputSlot{st::load<double>(in, r), st::load<double>(in, r + 8), st::load<double>(in, r + 0x10),
                       st::load<double>(in, r + 0x18), st::load<float>(in, r + 0x20), st::load<uint32_t>(in, r + 0x28)};
  }
  return std::nullopt;
}

// 0x1056910(input, action, pressedOnly).
inline bool action_down(std::span<const uint8_t> in, uint32_t action, bool pressedOnly) {
  auto s = input_slot(in, action);
  return s && (s->flags & (pressedOnly ? 2u : 6u));
}

// 0x1056720(input, action, window, a4, a5).
inline bool action_pressed(std::span<const uint8_t> in, double now, uint32_t action, float window, bool a4, bool a5) {
  auto s = input_slot(in, action);
  if (!s || !(a4 || s->a18 < s->a20)) return false;
  using msm2::sd, msm2::sf;
  if (!a5) return 0.0 <= s->a28 && sd(now) - msm2::widen(sf(window)) <= sd(s->a28);
  sf w = sf(window);
  if (!a4) w = msm2::narrow(sd(now) - sd(s->a18)) - sf(0.0001f);
  w = msm2::fmin_sse(w, sf(window));
  return sd(now) - msm2::widen(w) <= sd(s->a20);
}

// 0x1056430(input, action, minHold, maxAge, a5, a6).
inline bool action_held(std::span<const uint8_t> in, double now, uint32_t action, float minHold, float maxAge, bool a5,
                        bool a6) {
  auto s = input_slot(in, action);
  if (!s || (!a5 && s->a20 <= s->a18)) return false;
  if (!a6 && s->a28 < 0.0) return false;
  const bool b1 = s->flags >> 1 & 1, b2 = a6 && (s->flags & 4);
  using msm2::sd, msm2::sf;
  const bool recent = sd(now) - sd(s->a30) <= msm2::widen(sf(maxAge));
  return (b1 || b2 || recent || now == s->a28) && minHold <= s->a38;
}

// 0x1056290(input, action).
inline float action_hold_time(std::span<const uint8_t> in, double now, uint32_t action) {
  auto s = input_slot(in, action);
  if (!s) return 0.0f;
  return float(msm2::narrow(msm2::sd(now) - msm2::sd(s->a18)));
}

}  // namespace ab
