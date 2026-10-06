// The hero's anim transition window (docs/re/abilities/landing.md).
#include "msm2/transition_window.h"

namespace msm2::state {

namespace {

constexpr float kUnread = 1e30f;   // 0x7149f2ca
constexpr float kStartFloor = 0.05f;
constexpr float kTm170 = 0.2f;     // .rdata 0x53059a0

// comiss jb: below or unordered.
bool Below(float a, float b) { return !(sf(a) >= sf(b)); }
bool Locked(const TransitionWindow& w, float t) { return !Below(t, w.lockFrom) && Below(t, w.lockTo); }

}  // namespace

void TransitionWindowInit(TransitionWindow& w, float v) {
  for (float& s : w.start) s = v;
  w.end = v;
  w.combo = v;
  w.mask = 0;
}

void TransitionWindowDefensive(TransitionWindow& w, float v, float gate, bool modeB) {
  if (!(sf(gate) > sf(w.start[0]))) w.start[0] = v;
  if (!modeB && !(sf(gate) > sf(w.start[6]))) w.start[6] = v;
}

void TransitionWindowOffensive(TransitionWindow& w, float v, float gate, bool modeB) {
  for (int i : {1, 4, 5})
    if (!(sf(gate) > sf(w.start[i]))) w.start[i] = v;
  if (modeB && !(sf(gate) > sf(w.start[6]))) w.start[6] = v;
}

bool TransitionWindowFill(TransitionWindow& w, const TransitionWindowClip* clip, bool modeB) {
  if (!clip) {
    for (float& s : w.start) s = kUnread;
    w.end = kUnread;
    w.combo = kUnread;
    w.mask = 0;
    return false;
  }
  w.end = clip->end;
  w.lockFrom = clip->lock;
  w.lockTo = clip->unlock;
  w.combo = clip->combo;
  if (sf(w.lockTo) <= sf(0.0f)) {
    if (sf(w.lockFrom) < sf(0.0f)) w.lockFrom = w.lockTo = kUnread;
  } else if (sf(w.lockFrom) < sf(0.0f)) {
    w.lockFrom = 0.0f;
  }
  const bool suppliedEnd = sf(0.0f) <= sf(w.end);
  if (!suppliedEnd) w.end = clip->length;
  for (float& s : w.start) s = w.end;
  uint32_t all = 0;
  for (const TransitionWindowClip::Event& e : clip->events) all |= e.mask;
  if (!clip->events.empty()) {
    for (int bit = 0; bit < 7; ++bit) {
      if (!(all >> bit & 1)) continue;
      for (const TransitionWindowClip::Event& e : clip->events)
        if (e.mask >> bit & 1) {
          w.start[bit] = e.time;
          break;
        }
    }
    if (sf(w.start[0]) <= sf(kStartFloor)) w.start[0] = 0.0f;
    if (!(all & 0x10)) w.start[4] = w.start[1];
    if (!(all & 0x20)) w.start[5] = w.start[1];
    if (!(all & 0x40)) w.start[6] = modeB ? w.start[1] : w.start[0];
    w.mask = all;
  }
  if (sf(w.combo) < sf(0.0f)) w.combo = w.start[1];
  return suppliedEnd || !clip->events.empty();
}

uint32_t TransitionWindowFlags(const TransitionWindow& w, float t, bool all, bool modeB) {
  if (Locked(w, t)) return 0;
  bool open[7];
  for (int i = 0; i < 7; ++i) open[i] = all || sf(t) >= sf(w.start[i]);
  uint32_t f = open[1] ? 0xb2u : 0u;
  if (open[0]) f |= 0x220c;
  if (modeB ? open[1] : open[6]) f |= 0x1000;
  if (open[2]) f |= 0x1;
  if (open[3]) f |= 0x40;
  if (open[4]) f |= 0x100;
  if (open[5]) f |= 0x800;
  return f;
}

bool AnimTransition(const TransitionWindow& w, uint32_t allow, const AnimTransitionRequest* q, float defaultWindow,
                    uint32_t tm7c4, AnimTransitionEnv& env) {
  const uint8_t qf = q ? q->flags : 0;
  const float t = q && sf(q->time) >= sf(0.0f) ? q->time : env.TimeInPhase();
  const bool ended = !(qf & 2) && env.LayerEnded();
  if (Locked(w, t)) return false;
  uint32_t open = TransitionWindowFlags(w, t, ended, env.ModeB());
  const auto both = [&](uint32_t bit) { return (allow & bit) && (open & bit); };
  const float window = q && sf(q->window) > sf(0.0f) ? q->window : defaultWindow;

  if (env.Death() || env.Swim()) return true;
  if (both(0x40)) {
    const Vec3 vel = qf & 0x10 ? q->vel : env.MoverVelocity();
    if (env.Fall(vel, qf & 0x40)) return true;
  }
  if (both(0x1000) && env.Parry(qf & 0x80)) return true;
  if (both(0x2000) && env.Tm1c0()) return true;
  if (both(0x20) && env.Tm688()) return true;
  bool combat = false;
  if (allow & 0x400) {
    bool hit;
    float start;
    int32_t kind;
    if (env.Combat208(&hit, &start, &kind)) {
      combat = true;
      if (hit) {
        if (sf(start) >= sf(0.0f)) open = sf(t) >= sf(start) ? open | 0x2 : open & ~0x2u;
        if (open & 0x2) {
          if (both(0x200) && env.Roll(window, 0xb00)) return true;
          if (env.Melee()) return true;
        }
        open &= ~0x3u;
        if (kind == 4) open &= ~0x80u;
        if (kind == 5) open &= ~0x4u;
      }
    }
  }
  if (both(0x800) && env.Tm1f8()) return true;
  if (both(0x2)) {
    env.TmStamp();
    if (!combat && env.Tm170(kTm170)) return true;
  }
  if (both(0x80) && (env.Tm260() || env.Tm4b0())) return true;
  if (both(0x8)) {
    if (!(tm7c4 >> 14 & 1)) {
      const bool a = env.ActionHeld(0x83646ce7);
      const bool b = env.ActionHeld(0xd69724b0);
      if (a && b && env.Idle(env.IsMelee())) return true;
    }
    const uint32_t flags = env.JumpFlags() | (q ? q->jumpFlags : 0) | 0x400;
    if (env.GroundJump(env.JumpType(), flags, window)) return true;
  }
  if (both(0x10) && (env.WebYank() || env.WebZip())) return true;
  const bool roll = both(0x4), rollB = both(0x200);
  if (roll || rollB) {
    uint32_t flags = roll ? 0x800 : 0x808;
    if (!rollB) flags |= 0x10;
    if (env.Roll(window, flags)) return true;
  }
  const uint32_t anim = q ? q->anim : 0;
  bool perch = both(0x40);
  if (both(0x1)) {
    if (env.AimPreFire(anim)) return true;
    perch = true;
  }
  if (perch && env.Perch()) return true;
  if (both(0x1)) {
    if (env.AimIdle(anim) || env.Strafe()) return true;
    const bool a4 = qf & 4;
    if (env.Run(a4 ? 1 : 2, a4)) return true;
  }
  if (!(qf & 8) && (!ended || (qf & 1))) return false;
  if (env.StrafeStand(env.Alerted())) return true;
  return env.Idle(env.IsMelee());
}

}  // namespace msm2::state
