// HeroStateSwingLocal::Update 0x133bf70: buffered-jump window, attach/platform bookkeeping
// (docs/re/swing-state-machine.md).
#include "msm2/state.h"

namespace msm2::state {

void SwingUpdate(SwingLocal& s, double now, float dt, SwingUpdateEnv& env) {
  s.forceAfter = env.JumpEvent();
  const float* m = s.attachM;
  float x = s.localA.x, y = s.localA.y, z = s.localA.z;
  Vec3 worldA{(x * m[0] + y * m[4]) + (z * m[8] + m[12]),
              (z * m[9] + x * m[1]) + (y * m[5] + m[13]),
              (z * m[10] + x * m[2]) + (y * m[6] + m[14])};
  float arc = env.ArcAngle(worldA, s.f404, s.arcDir);
  if (s.heldRelease) {
    float t = s.windowTime - dt;
    s.windowTime = t;
    s.forceAfter = !(t > 0.0f && !(arc >= s.windowEnd));
  } else if (s.forceAfter) {
    uint32_t n = env.WindowCount();
    for (uint32_t i = 0; i < n; i++) {
      const SwingJumpWindow& w = env.Window(i);
      if (!(arc >= w.lo) || arc > w.hi) continue;
      s.windowEnd = w.hi;
      s.heldRelease = 1;
      s.forceAfter = 0;
      s.windowTime = w.time;
    }
  }
  env.ColliderUpdate(dt);
  env.AttachTransform();
  Quat q = env.PlatformYaw();
  s.f678 = Rotate(s.f678, q);
  s.vel = Rotate(s.vel, q);
  s.f5a4 = Rotate(s.f5a4, q);
  s.f55c = Rotate(s.f55c, q);
  s.arcDir = Rotate(s.arcDir, q);
  s.f5c8 = Rotate(s.f5c8, q);
  s.f5d4 = Rotate(s.f5d4, q);
  x = s.localB.x, y = s.localB.y, z = s.localB.z;
  s.worldB = {(x * m[0] + z * m[8]) + (y * m[4] + m[12]),
              (z * m[9] + x * m[1]) + (y * m[5] + m[13]),
              (z * m[10] + x * m[2]) + (y * m[6] + m[14])};
  // 0x3678de0 StateDriver time since the last message.
  float since = s.messageTime == -1.0f ? 1e6f : (float)(now - (double)s.messageTime);
  if (since > 0.1f) {
    env.SendUpdate();
  } else {
    float t = env.TimeInState();
    if (!(t == t && t != 0.0f)) env.SendUpdate();  // jne on ucomiss: unordered sends
  }
  s.f724 = 0;
}

}  // namespace msm2::state
