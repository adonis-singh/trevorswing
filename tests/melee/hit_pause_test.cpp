// The HitPause words (port/melee/hit_pause.cpp, docs/re/hit-pause.md) on a fake actor: the frames a pause holds the animation at the take's frame time for
// the durations Peter's clips name (the anim is held on each frame whose tick leaves time on the pause: dev/hitpause-1, 0.068 s is 4 frames, 0.06 s is 3),
// in real time under a global slow motion, Apply's max rule, the deferred states, the pending list of 0xaf64e0 / 0xaf6010.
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
  bool Shake(const float[3]) override { shakes++; return true; }
  void ResetShake() override { resets++; }
  void Destroy() override { destroyed++; }
  void PostUpdate() override { posts++; }
  int posts = 0;
};
// Frames the animation is held for a pause of dur seconds at a real frame time dtReal and global scale: the ticks after which the pause still runs
// (the frame of the apply is not one: the anim ran before the impact fired).
int frames(float dur, double dtReal, double scale) {
  FakeEnv e;
  Component c;
  const float z[3] = {0, 0, 0};
  Apply(c, dur, z, false, e);
  int n = 0;
  for (int f = 0; f < 600 && c.alive; f++) {
    Tick(c, SystemDt(dtReal * scale, scale, true), e);
    n += IsPaused(c);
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
    check(a >= 1 && a <= 6, "a pause of 0.03 .. 0.1 s holds 1 to 6 frames at 60 fps");
  }
  check(frames(0.06f, 0.0167, 1.0) == 3 && frames(0.068f, 0.0167, 1.0) == 4, "the take: 0.06 s holds 3 frames, 0.068 s holds 4 (dt 0.0164 .. 0.0179)");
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
    check(e.posts == 2, "the event is posted by the apply and by each tick that continues");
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
  {  // the pending list: the hero's hit puts the target on it; its reaction takes the hero's remaining pause once
    FakeEnv he, te;
    Component hero, tgt;
    Pending p;
    ImpactInput in;
    const float dur = 0.068f;
    in.payload = &dur, in.hasTarget = true, in.targetHandle = 7, in.stamp = 100;
    check(ImpactPause(in, p, hero, he) && hero.remaining == 0.068f && p.count == 1, "the hero's hit applies the pause and lists the target");
    check(!TargetShare(p, 8, hero.remaining, nullptr, &tgt, te) && p.count == 1, "another handle takes nothing");
    check(TargetShare(p, 7, hero.remaining, nullptr, &tgt, te) && tgt.remaining == 0.068f && p.count == 0, "the listed target gets the hero's remaining time and leaves the list");
    const float mod = 0.02f;
    in.targetHandle = 9;
    ImpactPause(in, p, hero, he);
    check(TargetShare(p, 9, hero.remaining, &mod, &tgt, te) && tgt.remaining == 0.068f, "a modifier replaces the share");
    Component t2;
    ImpactPause(in, p, hero, he);
    TargetShare(p, 9, hero.remaining, &mod, &t2, te);
    check(t2.remaining == 0.02f, "the HeroTargetHitPauseModifier's value is the target's share");
    in.targetNoPending = true;
    ImpactPause(in, p, hero, he);
    check(p.count == 0, "a breakable target is not listed");
  }
  std::printf(fails ? "FAILED %d\n" : "hit_pause_test: ok\n", fails);
  return fails != 0;
}
