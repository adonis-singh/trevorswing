// HeroStateLedgeVault: the processor and HeroStateLedgeVaultLocal driver (docs/re/swing-state-machine.md LedgeVault).
#include "msm2/state_ledge_vault.h"

namespace msm2::state {

namespace {

// vucomiss + jne: NaN counts as equal.
bool Zero(float v) { return !(v < 0.0f || v > 0.0f); }

}  // namespace

void LedgeVaultOnEnter(LedgeVaultProc& p, const LedgeVaultData& d, LedgeVaultWorld& w) {
  w.LedgePathOnEnter(d);
  p.targetY = Zero(d.vault.x) && Zero(d.vault.y) && Zero(d.vault.z) ? p.ledge->point.y : d.vault.y;
  w.Request(sf(p.ledge->point.y) - p.targetY > sf(0.5f) ? 0x8c7f1aae : 0x49a6a98c);
  p.tExit = w.Event(0x3bff28c9);
  if (!(p.tExit >= 0.0f)) p.tExit = w.ClipLength();
  const float end = w.Event(0xafea2dde);
  p.tEnd = end >= 0.0f ? end : p.tExit;
  p.tStart = w.Event(0x3425fd39);
  w.Message(0x31c7a087);
}

void LedgeVaultOnExit(LedgeVaultWorld& w) {
  w.LedgePathOnExit();
  w.Message(0xcaf0496d);
}

void LedgeVaultUpdate(const LedgeVaultProc& p, float dt, LedgeVaultWorld& w) {
  w.BaseUpdate(dt);
  const sf actorY = w.ActorMatrix().r[3].y;
  const Vec3 facing = p.ledge->normal * -1.0f;
  const Mat3 b = BasisFromDir(facing, {0.0f, 1.0f, 0.0f});
  const Vec3 r = w.RootStep();
  const auto turn = [&](float Vec3::*c) {
    return float((sf(r.y) * b.r[1].*c + sf(r.x) * b.r[0].*c) + sf(r.z) * b.r[2].*c);
  };
  Vec3 step{turn(&Vec3::x), turn(&Vec3::y), turn(&Vec3::z)};
  const float t = w.LayerTime();
  const sf left = sf(t) - dt;
  if (!(t > p.tStart) || left >= sf(p.tEnd)) {
    w.MoverRelease();
  } else {
    const Vec3 rest = w.RootDelta(t, p.tEnd);
    const sf dy = sf(p.targetY) - actorY, s = sf(step.y) + rest.y;
    if (fabs_bits(s) > sf(0.001f))
      step.y = float(dy * (sf(step.y) / s));
    else
      step.y = float(dy * (sf(dt) / (sf(p.tEnd) - fmax_sse(left, sf(0.0f)))));
  }
  w.Move(step, facing);
}

void LedgeVaultDriverOnEnter(LedgeVaultDriver& d, LedgeVaultDriverWorld& w) {
  w.BaseOnEnter();
  w.CameraEnter();
  d.exit = 1e30f;
}

void LedgeVaultDriverUpdateA(LedgeVaultDriver& d, float dt, LedgeVaultDriverWorld& w) {
  w.BaseUpdateA(dt);
  if (d.exit < 1e30f || d.exit > 1e30f) return;  // vucomiss + jne: a NaN exit reads the event again
  const float e = w.ExitEvent();
  d.exit = e < 0.0f ? 10000.0f : e;
}

void LedgeVaultDriverUpdateB(float dt, LedgeVaultDriverWorld& w) { w.BaseUpdateB(dt); }

bool LedgeVaultCheckTransitions(const LedgeVaultDriver& d, LedgeVaultDriverWorld& w) {
  const float t = w.LayerTime();
  const bool done = w.LayerDone();
  if (!done && !(t >= d.exit)) return false;
  if (w.GroundJump() || w.Run()) return true;
  if (!done) return false;
  if (w.HasAttitude()) w.AttitudeTimer(3.0f);
  return w.Idle();
}

void LedgeVaultDriverOnExit(LedgeVaultDriverWorld& w) {
  w.BaseOnExit();
  if (w.HasCamera()) w.CameraExit();
}

}  // namespace msm2::state
