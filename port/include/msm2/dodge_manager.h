// HeroDodgeManager size1da0 from ClassInfo initializer11d571; Continue1089220 and direction1087220/1085810.
#pragma once
#include <cstdint>
#include <span>
#include "msm2/math.h"

namespace msm2::state {
struct DodgeManager {
  alignas(16) uint8_t b[0x1da0];
};
struct DodgeManagerEnv {
  virtual ~DodgeManagerEnv() = default;
  virtual void ClearDebugValue() = 0;  // 2db0240(9f97420,10,0)
  virtual float RecoveryCap() = 0;  // 107db10(settings)+b4
  virtual bool HasFx() = 0;  // cache+340
  virtual void StopFx(uint32_t hash) = 0;  // 3294980(component,hash)
  virtual uint32_t ActorId() = 0;  // 29ba730(manager)->first word
  virtual void SendEndEvent(uint32_t actor) = 0;  // 2a3eea0(bb51c20,23727292,actor,&actor,1,others0)
  virtual Vec3 TargetDirection(std::span<const uint8_t> target, const Vec3& dir, float scale) = 0;  // 1085330
};
void DodgeManagerContinue(DodgeManager& manager, double now, DodgeManagerEnv& env);
Vec3 DodgeManagerDirectionHint(const DodgeManager& manager);
Vec3 DodgeManagerDirection(const DodgeManager& manager, const Vec3& dir, DodgeManagerEnv& env);
}  // namespace msm2::state
