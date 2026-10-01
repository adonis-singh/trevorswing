#include "msm2/launch_gate.h"

#include <stdexcept>

namespace msm2::launch {

bool Gate(GateQ& q, bool chord) {
  if (const uint32_t a = q.DebugAction(); a && q.Down(a)) return true;
  const bool busy = q.Bbc910();
  const bool obj = busy && q.Obj68();
  if (q.InputMode() == 1) throw std::logic_error("0x1139300 InputMode 1 (0x29decf0 path) not ported");
  bool aHeld = true, aPressed = true, aQuick = true;
  if (!(busy && obj)) {
    aHeld = q.Value(kGateA) > 0.01f;
    aPressed = q.Pressed(kGateA, 0.33f);
    aQuick = q.Pressed(kGateA, 0.15f);
  }
  const bool bHeld = q.Value(kGateB) > 0.01f;
  const bool bPressed = q.Pressed(kGateB, 0.33f);
  const bool bQuick = q.Pressed(kGateB, 0.15f);
  if (chord) return aHeld && bPressed;
  return (aHeld && bPressed) || (bHeld && aPressed) || (bQuick && aQuick);
}

}  // namespace msm2::launch
