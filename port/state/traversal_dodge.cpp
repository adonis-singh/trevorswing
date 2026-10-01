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

Vec3 DodgeVf50(const Vec3& jumpVelocity, const DodgeTail& t) {
  return {jumpVelocity.x - 0.5f * t.vel.x, jumpVelocity.y - 0.5f * t.vel.y, jumpVelocity.z - 0.5f * t.vel.z};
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

void DodgeProcOnEnter(uint32_t& f458, DodgeProcTail& t, const uint8_t* request, DodgeProcCalls& c) {
  std::memcpy(&t.dir, request + 0xa4, sizeof t.dir);
  c.SetTag(kDirection, DirectionTag(DirectionLocal(t.dir, c.ActorRows()), false, false, FloatFromBits(0x3f34fdf4u)));
  c.JumpOnEnter();
  t.data = c.DodgeDataOf(request[0x91]);
  c.MacroSet(0x400);
  c.ProcFlags(1);
  const DodgeData& d = *reinterpret_cast<const DodgeData*>(t.data);
  t.modifier = c.DamageModifier(d.modA, d.modB, -1.0f);
  t.entity = c.HandleId(request + 0x9c);
  if (c.EntityExists(t.entity) && c.CollisionObject()) c.Ignore(t.entity);
  if (c.HasGraph()) c.PinTag(kDirection);
  f458 = 0;
  c.Sound(0xb92f03ed);
}

void DodgeProcOnExit(const DodgeProcTail& t, DodgeProcExitCalls& c) {
  c.JumpOnExit();
  c.Release(t.modifier);
  if (c.HasDodgeManager()) c.DodgeContinue();
  if (c.HasMacro()) c.MacroClear(0x400);
  const bool collision = c.CollisionObject();
  if (c.EntityExists(t.entity) && collision) c.Unignore(t.entity);
  if (c.HasRope()) {
    c.ExitChannel(7, 0);
    c.ExitChannel(7, 1);
  }
  c.Sound(0xfefa7741);
}

void DodgeProcStart(const DodgeProcTail& t, DodgeStartCalls& c) {
  if (c.DodgeManagerActive() == 0) c.DodgeStart(kDodgeType, t.dir);
}

void DodgeProcRate(DodgeRateCalls& c) { c.SetGraphSpeed(1.0f); }

}  // namespace msm2::state
