// HeroStateJumpDismount: the processor and HeroStateJumpDismountLocal driver overrides (docs/re/swing-state-machine.md).
#include "msm2/state_jump_dismount.h"

#include <cstring>

namespace msm2::state {

namespace {

sf F(uint32_t bits) { return __builtin_bit_cast(float, bits); }

}  // namespace

float GraphStateRate(const GraphStateEntity& e, double frameValue) {
  const sf t = float(frameValue);
  if (!(t >= F(0x3c23d70a))) return 1.0f;
  const sf end = (sf(e.f400) * e.f3f4 + t * e.f404) - e.f400;
  return float(fmin_sse(fmax_sse(end, sf(0.0f)) / t, sf(1.0f)));
}

void JumpDismountProcOnEnter(const FallData& request, JumpDismountProcCalls& c) {
  sf r = -1.0f;
  if (const GraphStateEntity* e = c.Entity()) r = GraphStateRate(*e, c.FrameValue());
  float height, travel;
  std::memcpy(&height, &request.f9c, sizeof height);
  std::memcpy(&travel, &request.fa0, sizeof travel);
  c.SetVar(0x76830dab, travel);
  c.SetVar(0xf6e5e8c1, -height);
  c.JumpOnEnter();
  if (r >= 0.0f) c.SetRate(float(r));
  c.Cache1f0Enter();
}

void JumpDismountProcOnExit(JumpDismountProcCalls& c) {
  c.JumpOnExit();
  if (c.HasCache1f0()) c.Cache1f0Exit();
}

void JumpDismountOnEnter(JumpDismountTail& t, float& tm9c, float g, JumpDismountDriverCalls& c) {
  c.JumpOnEnter();
  c.MacroSet(0x1f, 2, 0.0f);
  c.MacroSet(0x1c, 2, 0.0f);
  t.macros = 1;
  t.f3a0 = 0.25f;
  tm9c = g;
}

void JumpDismountOnExit(JumpDismountTail& t, JumpDismountDriverCalls& c) {
  c.JumpOnExit();
  if (!t.macros) return;
  if (c.HasMacros()) {
    c.MacroClear(0x1f, 2);
    c.MacroClear(0x1c, 2);
  }
  t.macros = 0;
}

bool JumpDismountVf64(JumpDismountVf64Calls& c) {
  if (c.Cache178Busy()) return true;
  if (!(sf(c.TimeInState()) > F(0x3eb33333))) return false;
  return sf(c.ProcessorVf28()) > F(0x3dcccccd);
}

}  // namespace msm2::state
