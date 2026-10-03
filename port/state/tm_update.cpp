// HeroTransitionManager batch update 0x113cf10.
#include <bit>

#include "msm2/math.h"
#include "msm2/state_air.h"
#include "msm2/tm_update.h"

namespace msm2::state {

namespace {

float F(const TransitionManager& tm, uint32_t off) { return TmGet<float>(tm, off); }
uint8_t B(const TransitionManager& tm, uint32_t off) { return TmGet<uint8_t>(tm, off); }

// The state part of 0x113cc30.
void HelpFlags(TransitionManager& tm) {
  TmSet<uint8_t>(tm, 0xa59, B(tm, 0xa58));
  TmSet<uint8_t>(tm, 0xa60, TmGet<uint32_t>(tm, 0xa5c) != 0);
  TmSet<uint32_t>(tm, 0xa5c, 0);
  TmSet<uint8_t>(tm, 0xa57, B(tm, 0xa56) != 0);
  TmSet<uint8_t>(tm, 0xa58, 0);
  TmSet<uint8_t>(tm, 0x803, B(tm, 0x803) & 0xf7);
}

// Running time while the flag is set, else 0; the flag is cleared.
void FlagTime(TransitionManager& tm, uint32_t time, uint32_t flag, float dt) {
  TmSet<float>(tm, time, B(tm, flag) ? dt + F(tm, time) : 0.0f);
  TmSet<uint8_t>(tm, flag, 0);
}

}  // namespace

void TmUpdate(TransitionManager& tm, float dt, float frameValue, uint8_t mover716, TmUpdateEnv& env) {
  const uint32_t frame = std::bit_cast<uint32_t>(frameValue);
  float b10 = F(tm, 0xb10) - dt;
  TmSet<float>(tm, 0xb10, b10 <= 0.0f ? -1.0f : b10);
  TmSet<float>(tm, 0xb58, fmax_sse(F(tm, 0xb58) - dt, 0.0f));
  TmSet<uint8_t>(tm, 0xb5c, 0);
  HelpFlags(tm);
  TmSet<float>(tm, 0xa98, fmax_sse(F(tm, 0xa98) - dt, 0.0f));
  TmSet<uint8_t>(tm, 0xb89, TmGet<uint32_t>(tm, 0xb78) == frame);
  TmSet<float>(tm, 0xb54, TmGet<uint32_t>(tm, 0xb7c) == frame ? dt + F(tm, 0xb54) : 0.0f);
  TmSet<uint8_t>(tm, 0xb8a, mover716 == 0);
  TmSet<float>(tm, 0xa8c, dt + F(tm, 0xa8c));
  FlagTime(tm, 0xaa4, 0xaa8, dt);
  FlagTime(tm, 0xaf0, 0xaf4, dt);

  const uint8_t ab0 = B(tm, 0xab0);
  if (ab0 == 0) return;
  const uint32_t cls = env.StateClass();
  if (ab0 == 2) {
    if (cls == kClass2550a0 || cls == kClassHeroStateAirDive) return;
    if (cls == 0) {
      TmSet<uint8_t>(tm, 0xab0, 0);
      return;
    }
    TmSet<uint8_t>(tm, 0xab0, 1);
  } else if (ab0 != 1) {
    return;
  }
  if (cls == 0 || !env.StateIsJump()) TmSet<uint8_t>(tm, 0xab0, 0);
}

void TmClearDiveState(TransitionManager& tm) {
  if (B(tm, 0xb00)) {
    TmSet<uint8_t>(tm, 0xb00, 0);
    TmSet<uint32_t>(tm, 0xaf8, 0);
  }
  TmSet<uint8_t>(tm, 0x803, B(tm, 0x803) & 0xfb);
  TmSet<uint8_t>(tm, 0xae6, 0);
  TmSet<uint32_t>(tm, 0xaec, 0);
  TmSet<uint64_t>(tm, 0xa0, 0);
}

void TmStateChange(TransitionManager& tm, bool nextIsJump) {
  const uint32_t ae0 = TmGet<uint32_t>(tm, 0xae0);
  if (ae0 == 3) TmSet<uint32_t>(tm, 0xae0, 2);
  else if (ae0 != 0) TmSet<uint32_t>(tm, 0xae0, nextIsJump ? ae0 - 1 : 0);
  TmSet<float>(tm, 0x9c, std::bit_cast<float>(0x3e4ccccdu));
  TmSet<uint16_t>(tm, 0xa54, 0);
  TmSet<uint8_t>(tm, 0xa56, 0);
  const uint32_t a88 = TmGet<uint32_t>(tm, 0xa88);
  TmSet<uint32_t>(tm, 0xa88, a88 == 0 ? 0 : a88 - 1);
  TmSet<int32_t>(tm, 0xa7c, 0);
}

}  // namespace msm2::state
