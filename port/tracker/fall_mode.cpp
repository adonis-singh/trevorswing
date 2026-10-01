// HeroTraversalTracker fall mode 0xf329f0 and release blend 0xf33110.
#include "msm2/tracker.h"

namespace msm2::tracker {

namespace {
uint32_t FallModeHash(int32_t mode) {
  switch (mode) {
    case 1: return 0x0e53ce1du;
    case 2: return 0x46a67755u;
    case 3: return 0x2236b6d6u;
    case 4: return 0xcc0ac10du;
    case 5: return 0xc09e8794u;
    default: return 0xc2b934e1u;
  }
}
}  // namespace

void SetFallMode(Tracker& t, TrackerHost& h, int32_t mode, int32_t arg, bool flip) {
  if ((t.flags76c & 0x40) && mode != 3) return;
  if (t.fallMode != mode) h.FallModeTag(FallModeHash(mode));
  const bool f = t.flip139 ? !flip : flip;
  const bool g = t.flip13a ? !f : f;
  t.fallMode = mode;
  t.fall3e8 = FloatFromBits(0x3dcccccd);
  t.fallArg = arg;
  t.flip139 = t.flip13a = 0;
  t.fallFlip = (t.flags76c & 0x80) && g;
}

void SetReleaseBlend(Tracker& t, TrackerHost& h, float a, float b) {
  t.flags770 &= 0xfe;
  t.blendMax = fmax_sse(a, b);
  t.blendMin = fmin_sse(a, b);
  t.blend3bc = 0.0f;
  if (t.flags76e & 0x40) return;
  h.ReleaseEvent();
  t.flags76e |= 0x40;
}

}  // namespace msm2::tracker
