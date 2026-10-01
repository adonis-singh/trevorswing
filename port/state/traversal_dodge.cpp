// HeroStateTraversalDodgeLocal driver overrides outside the air motion (docs/re/abilities/traversal-dodge.md).
#include <cstring>

#include "msm2/state_dodge.h"

namespace msm2::state {

bool DodgeVf26(DodgeExitCalls& c) { return c.AnimDone() && c.JumpVf26(); }

bool DodgeVf29(JumpLocal& d, DodgeExitCalls& c) {
  d.f250 = c.JumpGravity();
  d.f373 = 1;
  return c.JumpVf29();
}

void DodgeOnEnter(uint8_t& f362, DodgeTail& t, const uint8_t* request, DodgeEnterCalls& c) {
  c.JumpOnEnter();
  std::memcpy(&t, request + 0xa4, 0x20);
  t.moved = 0;
  f362 = 1;
  t.twoStage = 1;
  t.vel = {};
  c.TrackerFallMode0();
  zip::ManagerDodge(c.ZipManager());
}

void DodgeOnExit(DodgeLeaveCalls& c) {
  c.JumpOnExit();
  c.CameraHintClear();
  c.HunterVelocityOverride();
}

}  // namespace msm2::state
