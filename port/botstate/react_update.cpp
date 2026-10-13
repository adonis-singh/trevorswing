// The update of BehaviorBotReactGraph's reaction kinds 0 and 8: 0x4bfa40, the behavior's vf12 0x4a8e00 and 0x4bc740 with 0x4bc4b0 (msm2/wall_hit.h), from the
// disassembly.
#include "msm2/wall_hit.h"

#include <cstring>

namespace msm2::botstate {
namespace {
template <class T> T At(const uint8_t* b, size_t off) {
  T v;
  std::memcpy(&v, b + off, sizeof v);
  return v;
}
constexpr uint32_t kStampedClass = 0xb8792d0;
}  // namespace

bool ReactSteps(const uint8_t*, const ReactStepArgs& a, ReactUpdateEnv& e) {
  if (e.PendingReaction()) return true;
  if (e.WallCheck()) return true;
  if (e.PlummetRescue()) return true;
  if ((a.flags & 4) && e.Step4b2eb0(-1.0f)) return true;
  if (e.SecondResult()) return true;
  if (e.Step4b2750()) return true;
  if (!(a.flags & 1)) return false;
  const Vec3 direction = a.direction;
  return e.TimedStep(-1.0f, -1.0f, a.time, (a.flags & 2) ? &direction : nullptr);
}

bool ReactStamped(const uint8_t*, ReactUpdateEnv& e) {
  const uint8_t* component = e.HitReactComponent();
  const double since = e.Now() - At<double>(component, 0x3b0);
  if (since < 0.0 || since > 0.0) return false;  // vucomisd since, 0; jne: an unordered pair goes on
  return e.StampedReaction(0, e.ActorComponent(kStampedClass), 0.25f);
}

void ReactKindUpdate(const uint8_t* b, ReactUpdateEnv& e) {
  const uint8_t* state = e.HitReactState();
  ReactStepArgs args;
  const float time = At<float>(b, 0x3c8);
  if (time > 0.0f) args.flags |= 1, args.time = time;  // vcomiss time, 0; jbe
  if (ReactSteps(b, args, e)) return;
  if (ReactStamped(b, e)) return;
  bool done = false;
  if (state && e.HitReactDone(state)) {
    done = true;
    if (e.AfterHitReact()) return;
  }
  if (e.StateOver() || (b[0x498] & 2) || done) e.End((b[0x498] >> 1) & 1);
}

}  // namespace msm2::botstate
