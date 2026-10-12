// The HitPause words (port/melee/hit_pause.cpp, docs/re/hit-pause.md) on a fake actor: the frames a pause lasts at the takes' frame time for the durations
// Peter's clips name, in real time under a global slow motion, Apply's max rule, the deferred states, and the duration / target rules of 0xaf64e0.
// The takes' stand-stills of the hero (docs/re/hit-pause.md section 4) are 3 to 5 frames at 16.7 ms.
#include <cstdio>
#include <initializer_list>

#include "msm2/hit_pause.h"

using namespace msm2::hitpause;

namespace {
int fails = 0;
void check(bool ok, const char* what) {
  if (!ok) { std::printf("FAIL %s\n", what); fails++; }
}
struct FakeEnv : Env {
  bool disabled = false, now = true, active = true;
  int flagged = 0, shakes = 0, destroyed = 0, resets = 0, deact = 0, act = 0;
  bool Disabled() override { return disabled; }
  bool ApplyNow() override { return now; }
  void ActorActivate() override { active = true; act++; }
  void ActorDeactivate() override { active = false; deact++; }
  bool ActorActive() override { return active; }
  void FlagAnimController() override { flagged++; }
  void Shake(const float[3]) override { shakes++; }
  void ResetShake() override { resets++; }
  void Destroy() override { destroyed++; }
};
// Frames the anim controller is flagged for a pause of dur seconds at a real frame time dtReal and global scale.
int frames(float dur, double dtReal, double scale) {
  FakeEnv e;
  Component c;
  const float z[3] = {0, 0, 0};
  Apply(c, dur, z, false, e);
  int n = 0;
  for (int f = 0; f < 600 && c.alive; f++) {
    Tick(c, SystemDt(dtReal * scale, scale, true), e);
    n = e.flagged;
  }
  return n;
}
}  // namespace

int main() {
  const double dt = 1.0 / 60.0;
  // Peter's clip values: 0.03 .. 0.1 s.
  for (float d : {0.03f, 0.033f, 0.04f, 0.05f, 0.067f, 0.09f, 0.1f}) {
    const int a = frames(d, dt, 1.0), b = frames(d, dt, 0.2), c = frames(d, dt, 0.05);
    std::printf("pause %.3f s: %d frames at scale 1, %d at 0.2, %d at 0.05\n", d, a, b, c);
    check(a == b && a == c, "the pause counts real time: the global scale does not change it");
    check(a >= 2 && a <= 7, "a pause of 0.03 .. 0.1 s is 2 to 7 frames at 60 fps (the apply frame counts)");
  }
  check(frames(0.05f, dt, 1.0) == 3 && frames(0.04f, dt, 1.0) == 3 && frames(0.067f, dt, 1.0) == 5, "0.04 / 0.05 s are 3 frames, 0.067 s is 5 (the takes' 3 to 5 frame stand-stills)");
  {  // Apply: max of the remaining and the total, no apply for dur <= 0, nothing when disabled.
    FakeEnv e;
    Component c;
    const float v[3] = {1, 0, 0};
    check(!Apply(c, 0.0f, v, false, e) && !c.alive, "dur 0 applies nothing");
    check(!Apply(c, -1.0f, v, false, e), "dur -1 applies nothing");
    Apply(c, 0.05f, v, false, e);
    Apply(c, 0.03f, v, false, e);
    check(c.remaining == 0.05f && c.total == 0.05f, "a shorter second pause does not shorten the first");
    Apply(c, 0.09f, v, false, e);
    check(c.remaining == 0.09f && IsPaused(c), "a longer one extends it");
    e.disabled = true;
    Component d;
    Apply(d, 0.05f, v, false, e);
    check(d.remaining == 0.0f, "DisableHitPause: the component is added but nothing is set");
  }
  {  // The deferred states: apply during the game's update (0xa17e880 clear), end deferred likewise.
    FakeEnv e;
    e.now = false;
    Component c;
    const float z[3] = {0, 0, 0};
    Apply(c, 0.02f, z, true, e);
    check(c.state == 1 && e.deact == 0, "apply is deferred while the byte is clear");
    Tick(c, float(dt), e);
    check(c.state == 0 && e.deact == 1, "the first tick does the freeze (flag 0x2000 cleared)");
    Tick(c, float(dt), e);  // 0.02 -> 0.0033 -> over (tick 2 ends it)
    check(c.state == 2 && e.act == 0, "the end is deferred: state 2");
    Tick(c, float(dt), e);
    check(!c.alive && e.act == 1 && e.destroyed == 1, "the next tick reactivates the actor and removes the component");
  }
  {  // the shake: alternating sign, scaled by min(2 * remaining / total, 1)
    FakeEnv e;
    Component c;
    const float v[3] = {0.1f, 0, 0};
    Apply(c, 0.1f, v, false, e);
    Tick(c, float(dt), e);
    check(e.shakes == 1 && c.vec[0] == -0.1f, "the shake direction is negated each frame");
  }
  check(SystemDt(0.01, 0.0, true) == 0.0f && SystemDt(0.01, 1.0, false) == 0.0f, "the system's dt is 0 for scale 0 or the system off");
  // 0xaf64e0
  const float neg = -1.0f, pos = 0.05f, zero = 0.0f;
  check(ImpactDuration(&pos, 0.2f) == 0.05f, "payload value wins");
  check(ImpactDuration(&neg, 0.2f) == 0.2f && ImpactDuration(nullptr, 0.2f) == 0.2f, "-1 or no payload takes the manager's");
  check(ImpactDuration(&zero, 0.2f) == 0.0f, "an explicit 0 is no pause");
  check(!TargetAllowed(true, false, false, true) && !TargetAllowed(false, true, true, false) && TargetAllowed(true, true, true, true) &&
            TargetAllowed(false, false, false, false),
        "the Skip flags");
  std::printf(fails ? "FAILED %d\n" : "hit_pause_test: ok\n", fails);
  return fails != 0;
}
