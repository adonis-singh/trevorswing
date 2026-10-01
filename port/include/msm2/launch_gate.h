// HeroTransitionManager 0x1139300(tm, chord): the LT + RT chord test, the gate of TM_TransitionPointLaunch
// (0x111cb10 step 6) when no prompt slot button is held. docs/re/pointlaunch.md section 6b.
// Ported: the InputMode != 1 path; InputMode 1 (0x29decf0 queries) throws.
#pragma once
#include <cstdint>

namespace msm2::launch {

inline constexpr uint32_t kGateA = 0xffaf3f23;  // LT action
inline constexpr uint32_t kGateB = 0x66a66e99;  // RT action

class GateQ {
 public:
  virtual ~GateQ() = default;
  virtual uint32_t DebugAction() = 0;      // 0x381260(0xac3d400, 0xc): the bound debug action, 0 when unbound
  virtual bool Down(uint32_t action) = 0;  // Input_ActionDown 0x1056910([tm+0x60], action, 1)
  virtual bool Bbc910() = 0;               // game setting 0x53 == 1 or InputMode == 1
  virtual bool Obj68() = 0;                // [[tm+0x658]+0x128] present and its +0x68 == 1
  virtual int InputMode() = 0;             // .data 0xbae9018
  virtual float Value(uint32_t action) = 0;  // 0x29de7d0 on the binding of [[tm+0x48]+0x50]; 0 without one
  virtual bool Pressed(uint32_t action, float window) = 0;  // 0x1056720([tm+0x60], action, window, 0, 0)
};

bool Gate(GateQ& q, bool chord);

}  // namespace msm2::launch
