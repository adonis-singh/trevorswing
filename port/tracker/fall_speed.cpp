// HeroTraversalTracker fall speed update 0xf34660.
#include "msm2/math.h"
#include "msm2/tracker_fall.h"

namespace msm2::tracker {

namespace {
// vucomiss + je: unordered counts as equal.
bool Set(float x) { return !(x == kFallUnset || x != x); }
}  // namespace

void FallSpeedUpdate(FallSpeed& t, const FallSpeedConfig& c, float vy, float dt) {
  float gravity = c.gravity, terminal = c.terminal, terminalMax = c.terminalMax;
  float slowRate2 = -1.0f;
  uint8_t flags = t.flags & ~4;
  if (Set(t.gravityOverride2)) {
    flags |= 4;
    gravity = t.gravityOverride2;
  }
  if (Set(t.terminalOverride2)) {
    slowRate2 = t.slowRate2;
    terminal = t.terminalOverride2;
    terminalMax = -1.0f;
  }
  if (t.gravityOverride > 1e-4f)
    flags |= 4;
  t.gravity = t.gravityOverride > 1e-4f ? t.gravityOverride : gravity;
  t.flags = flags;
  bool override = 1e-4f < t.terminalOverride;
  float base = override ? t.terminalOverride : terminal;
  float max = override ? -1.0f : terminalMax;

  float next;
  if (max > 0.0f && !(vy >= -1.0f)) {
    float cur = t.terminal;
    next = fmin_sse(fmax_sse(cur, base), max);
    if (0.01f - cur > vy) next = MoveTowards(cur, max, c.accel, dt);
  } else {
    next = base;
  }
  if (!(-next >= vy)) {
    t.terminal = next;
    return;
  }
  float speed = fabs_bits(vy);
  if ((t.flags & 1) && !(vy >= -1.0f) && !(next >= speed)) {
    t.terminal = fmin_sse(speed, max);
    return;
  }
  float rate = 1e-4f < t.slowRate ? t.slowRate : 30.0f;
  if (1e-4f < slowRate2) rate = slowRate2;
  t.terminal = fmin_sse(speed, t.terminal);
  t.terminal = MoveTowards(t.terminal, next, rate, dt);
}

}  // namespace msm2::tracker
