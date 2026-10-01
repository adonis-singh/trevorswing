// Swing_ChooseReleaseAnim 0x1338120 (docs/re/swing-release.md).
#include "msm2/state.h"

namespace msm2::state {
namespace {

float F(uint32_t bits) { return __builtin_bit_cast(float, bits); }

}  // namespace

uint32_t SwingChooseReleaseAnim(const SwingLocal& s, bool autoRelease, const Vec3& vel, float gravity,
                                SwingExitEnv& env) {
  const HeroSwingConfig& c = env.SwingConfig();
  float rise = vel.y > 0.001f ? vel.y / gravity : 0.0f;  // time to the apex
  float angle = NegElev(s.arcDir) * F(0xc2652ee0);       // -57.295776
  uint32_t id;
  if (!(angle >= c.ReleaseAngleLowStart)) {
    if (autoRelease)
      id = 0x34910153;
    else
      id = !(fabs_bits(env.Mover().groundDist) >= 8.0f) ? 0xcfb6e26f : 0x97909e70;
    env.DefaultReleaseEvent();
  } else if (!(angle >= c.ReleaseAngleLowFinal)) {
    if (autoRelease) {
      id = 0x34910153;
      env.ReleaseEvent(0x3f77347e, 1, 0);
    } else {
      id = 0x97909e70;
      env.DefaultReleaseEvent();
    }
  } else if (angle > c.ReleaseAngleHighStart) {
    if (autoRelease) {
      id = 0x70128191;
      env.ReleaseEvent(0xbfd0639a, 1, 2);
    } else {
      id = 0xd2d6f17c;
      env.ReleaseEvent(0xe386aee5, 0, 2);
    }
  } else {
    bool high = rise > 1.0f && !s.tmBit8;
    if (autoRelease) {
      id = high ? 0xaa6e378f : 0x6b092d6d;
      env.ReleaseEvent(0xe5b5a000, 1, 1);
    } else {
      id = high ? 0x4dc416b4 : 0x6466fa89;
      env.ReleaseEvent(0xa8c72762, 0, 1);
    }
  }
  if (s.facingMode == 4) {
    float x = env.ProcessorF2dc();
    if (x > 0.7f && x < 0.85f) {
      uint8_t e1, e2;
      env.ProcessorFlags(&e1, &e2);
      id = e1 ? 0xad6c7fb4 : 0x047df88e;
    }
  }
  const uint32_t* key = env.AnimOverrideKey();
  if (key && *key == s.f708) {
    if (autoRelease) {
      if (s.f704) return s.f704;
    } else if (s.f700) {
      id = s.f700;
    }
  }
  return id;
}

}  // namespace msm2::state
