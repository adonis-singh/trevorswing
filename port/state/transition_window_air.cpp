// The air side of the hero's anim transition window, 0x119fb80 (msm2/transition_window_air.h).
#include "msm2/transition_window_air.h"

namespace msm2::state {

namespace {

constexpr float kTm170 = 0.2f;      // .rdata 0x53059a0
constexpr float kProjectMax = 4.0f; // .rdata 0x52f959c: |vel xz|^2 at or below which the fall keeps only the forward part

bool Bit(uint32_t v, int b) { return (v >> b) & 1; }

}  // namespace

bool AirTransition(const TransitionWindow& w, uint32_t allow, const AnimTransitionRequest* q, float defaultWindow,
                   AirTransitionEnv& env) {
  const uint8_t qf = q ? q->flags : 0;
  const float t = q && sf(q->time) >= sf(0.0f) ? q->time : env.TimeInPhase();
  const bool ended = !(qf & 2) && env.LayerEnded();
  // vcomiss t, lockFrom; jb / vcomiss t, lockTo; jae: inside [lockFrom, lockTo), NaN against lockTo counts as inside.
  const bool locked = sf(t) >= sf(w.lockFrom) && !(sf(t) >= sf(w.lockTo));
  if (env.Swim()) return true;
  if (locked) return false;
  const uint32_t open = TransitionWindowFlags(w, t, ended, env.ModeB());
  bool o0 = Bit(open, 0), o1 = Bit(open, 1), o2 = Bit(open, 2), o7 = Bit(open, 7);
  const float window = q && sf(q->window) > sf(0.0f) ? q->window : defaultWindow;
  const uint32_t f04 = q ? q->f04 : 0x3e;
  const bool parryArg = q && (q->flags & 0x80);

  if (Bit(allow, 13) && Bit(open, 13) && env.Tm1c0()) return true;
  if (Bit(allow, 12) && Bit(open, 12) && env.Parry(parryArg)) return true;
  bool combat = false;
  if (Bit(allow, 10) && env.CombatActive()) {
    combat = true;
    float start;
    if (env.CombatQuery(&start)) {
      env.AttackStart();
      if (sf(start) >= sf(0.0f)) o1 = sf(t) >= sf(start);
      if (o1) {
        if (Bit(allow, 9) && Bit(open, 9) && env.Roll(window, 0xb00)) return true;
        if (env.Melee()) return true;
      }
      const int32_t kind = env.CombatKind();
      if (kind == 4) o7 = false;
      if (kind == 5) o2 = false;
      o1 = false;
      o0 = false;
    }
  }
  if (Bit(allow, 11) && Bit(open, 11) && env.Tm1f8()) return true;
  if (Bit(allow, 5) && Bit(open, 5) && (env.Tm688() || env.Tm98())) return true;
  if (Bit(allow, 1) && o1) {
    env.TmStamp();
    if (!combat && env.Tm170(kTm170)) return true;
  }
  if (Bit(allow, 7) && o7 && (env.WebLineFire() || env.Tm4b0())) return true;
  if (Bit(allow, 3) && Bit(open, 3) && env.Tm140()) return true;
  if (Bit(allow, 4) && Bit(open, 4) && (env.WebYank() || env.WebZip(f04))) return true;
  if (Bit(allow, 2) && o2) {
    SwingJumpData d;
    d.f0c = f04;
    if (env.Jump(window, d)) return true;
  }
  if (o0) {
    if (env.Perch()) return true;
    SwingRequest r{};  // 0x1134ee0
    r.minAge = -1.0f;
    if (q) {
      r.hasDir = (q->flags >> 4) & 1;
      r.dir = q->vel;
    }
    if (env.Swing(r)) return true;
  }
  if (!(Bit(allow, 6) && Bit(open, 6))) return false;

  Vec3 vel;
  bool force;
  if (q && (q->flags & 0x10)) {
    vel = q->vel;
    force = q->flags & 0x40;
  } else {
    vel = env.MoverVelocity();
    force = q && (q->flags & 0x40);
  }
  const bool f20 = q && (q->flags & 0x20);
  if (!force && !f20) {
    env.AnimTag(0x3b8958d4);
    if (env.AnimTag(0x3b8958d4) != 0x28320e0e) force = true;
  }
  if (!(sf(vel.z) * sf(vel.z) + sf(vel.x) * sf(vel.x) > sf(kProjectMax))) {
    sf fx, fy, fz;
    Vec3 row2;
    float scale;
    if (!env.ActorForward(&row2, &scale)) {
      fx = sf(0.0f), fy = sf(0.0f), fz = sf(1.0f);
    } else {
      const sf inv = sf(scale) > sf(0.0f) ? sf(1.0f) / sf(scale) : sf(0.0f);
      fx = inv * sf(row2.x), fy = inv * sf(row2.y), fz = inv * sf(row2.z);
    }
    const sf d = fmax_sse(fy * sf(vel.y) + sf(vel.x) * fx + sf(vel.z) * fz, sf(0.0f));
    vel = {float(d * fx), vel.y, float(d * fz)};
  }
  FallRequest req = DefaultFallRequest();
  const uint32_t* key = q && (q->f25 & 1) ? env.AnimOverrideKey() : nullptr;
  if (key) req.anim = *key;
  if (env.Fall(vel, force, key ? &req : nullptr)) return true;
  if (sf(0.0f) >= sf(env.MoverF6dc())) return false;
  return env.Idle();
}

}  // namespace msm2::state
