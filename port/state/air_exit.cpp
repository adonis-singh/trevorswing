// HeroStateJumpLocal::CheckTransitions 0x12e8950: airborne transition priorities (docs/re/swing-state-machine.md).
#include "msm2/state_air.h"

namespace msm2::state {
namespace {

float F(uint32_t bits) { return __builtin_bit_cast(float, bits); }

// 0x12e93bd..0x12e94c2: the TransitionSwing request.
SwingRequest BuildSwingRequest(const JumpLocal& d, const AirEntity* ent, const FrameClock& clk, const AirGlobals& g) {
  SwingRequest p{};  // 0x1134ee0
  p.minAge = -1.0f;
  const SwingSource* src = nullptr;
  bool global = false;
  if (ent) {
    if (!(ent->f400 * ent->f3f4 >= d.f2d8) && ent->id == d.f2dc && d.f2e1 && d.f2e0) {
      src = &d.swingReq;
    } else if (!(clk.now > g.swing.expiry)) {
      src = &g.swing.src;
      global = true;
    }
  }
  if (src) {
    p.w[2] = src->w[0];
    p.w[3] = src->w[1];
    p.w[0] = src->w[2];
    p.w[1] = src->w[3];
    for (int i = 4; i < 8; i++) p.w[i] = src->w[i];
    p.f31 = src->f20;
    p.f33 = src->f21;
    p.f35 = src->f22;
  }
  p.dive = d.type == 0xc;
  p.autoStart = d.swingAuto || global;
  return p;
}

uint32_t WingsuitFlags(const JumpLocal& d, const TransitionManager& tm) {
  uint32_t w = d.f2ac == 1 && TmGet<uint32_t>(tm, kTmAe0) != 0 ? 3 : 2;
  return d.type == 0xc ? w | 4 : w;
}

}  // namespace

bool AirCheckTransitions(JumpLocal& d, TransitionManager& tm, const FrameClock& clk, const AirGlobals& g, AirExitEnv& env) {
  Vec3 dir;
  float mag = 0.0f;
  env.StickDirection(&dir, &mag, g.stickDeadzone);
  if (!(mag >= F(0x38d1b717))) dir = env.Forward();  // 0.0001
  env.StickTrack(dir, mag);
  const JumpProcessor& proc = env.Processor();
  const AirEntity* ent = env.Entity();
  float entSpeed = ent ? ent->f400 * ent->f3f4 : 0.0f;
  TmSet(tm, kTmB68, __builtin_bit_cast(uint32_t, clk.frameValue));  // 0x113df90

  if (env.Pickup()) return true;
  if (!(F(0x38d1b717) > d.f284)) return false;
  if (!(0.0f > d.f274)) {
    const HeroObj50* h = env.Hero50();
    bool timed = h && !(0.0f > d.f270) && env.Hero50Time() >= d.f270;
    if (!h) return false;
    if ((h->fa0 & 1) && !(h->fa8 & 1) && !timed) return false;
    return env.Idle();
  }

  // Trigger held since before this state: cleared once released (or with a long drop).
  if (d.swingHeld) {
    float t = env.TimeInState();
    if (t > (float)clk.frameDt * d.dtScale * F(0x3f99999a)) {  // 1.2
      d.swingHeld = env.SwingHeld();
      d.swingHeld = env.AssistMode() ? (tm.f802 >> 5) & 1 : d.swingHeld;
      if (d.swingHeld && F(0xbdcccccd) > d.vy && !d.f36f) {  // -0.1
        float a = JumpProcessorVf28(proc);
        float startY = proc.start.y;
        float dy = env.Position().y - startY;
        if (a > F(0x3f28f5c3) && dy > 8.0f) d.swingHeld = 0;  // 0.66
      }
    }
  }

  bool dive = (uint32_t)(d.type - 0xb) <= 1;  // r12b
  bool falling = 0.0f > d.vy || (ent && (ent->flags & 4)) || dive || !(d.gravity < 0.0f || d.gravity > 0.0f);  // r15b
  bool nearApex = falling;  // sil
  if (d.f365) {
    const AirMover& m = env.Mover();
    nearApex = (m.b461 && g.f7a94 > m.f448) || falling;
  }
  float t = env.TimeInState();
  bool settled = t > env.StateMinTime(d.type);  // r13b
  float ratio = d.vy / d.gravity;
  if (!nearApex) nearApex = g.apexRatio > ratio;
  uint32_t anim = 0;
  if (!nearApex || dive) anim = env.Anim344((uint64_t)d.anim344[1] << 32 | d.anim344[0]);
  if (falling && env.Vf35()) return true;

  if (!env.Vf25()) {
    if (settled) {
      Vec3 fwd = env.Forward();
      bool apex = d.vy > F(0xc0000000);  // -2
      if (d.vy > 0.0f) apex = !(d.vy / d.gravity >= F(0x3e19999a));  // 0.15
      if (env.Tm308(fwd, apex)) return true;
      bool early = !(env.TimeInState() >= 0.5f) && ((uint32_t)(d.type - 0x11) <= 1 || d.type == 0x3b);
      if (env.WallVault(early)) return true;
      uint32_t a = env.Vf38();
      if (env.Tm2b0(a, anim)) return true;
    }
    if (d.type != 0x27) {
      SwingJumpData jd;
      jd.f0c = d.type;
      if (env.Jump(jd)) return true;
    }
    if (settled || (dive && 0.0f > d.vy)) {
      if (!((tm.f802 >> 6) & 1) && env.Tm6d0()) return true;  // 0x1138aa0
      if (env.Tm1c0()) return true;
      if (d.type != 0xc && d.type != 0x38 && env.TmF8()) return true;
      if (env.Tm1f8()) return true;
      if (env.Vf64() && env.Tm170()) return true;
      if (env.WebYank()) return true;
      if (env.Tm130()) return true;
      if (env.Vf66() && env.Tm688()) return true;
      if (env.Vf67() && env.Tm140()) return true;
      if (env.Vf68() && env.Vf36()) return true;
      if (env.Tm490()) return true;
      if (env.Tm128()) return true;
      if (d.type != 0x27 && env.WebLineFire()) return true;
      uint32_t wf = WingsuitFlags(d, tm);
      if (entSpeed >= d.f2a8 && env.WingsuitGlide(wf, nullptr, d.f2b0)) return true;
      if (env.SwingCorner()) return true;
      const AirMover& m = env.Mover();
      {
        float inv = 0.0f < m.dt ? 1.0f / m.dt : 0.0f;
        Vec3 v{inv * ((m.pos.x - m.prevPos.x) - m.platDisp.x), d.vy, inv * ((m.pos.z - m.prevPos.z) - m.platDisp.z)};
        if (env.ChaseZip(v, d.gravity)) return true;
      }
      uint32_t wr = ~((uint32_t)env.TrackerF76f() << 6) & 0x800;
      if (!d.noWallRun && env.WallRun(wr)) return true;
      if (d.type <= 3) {
        float inv = 0.0f < m.dt ? 1.0f / m.dt : 0.0f;
        Vec3 v{inv * ((m.pos.x - m.prevPos.x) - m.platDisp.x), inv * ((m.pos.y - m.prevPos.y) - m.platDisp.y),
               inv * ((m.pos.z - m.prevPos.z) - m.platDisp.z)};
        if (env.Tm658(v)) return true;
      }
      if (env.LedgeCrest()) return true;
      if (env.Slipstream()) return true;
      SwingRequest p = BuildSwingRequest(d, ent, clk, g);
      env.Vf31(p);
      if (!d.swingHeld && env.Swing(p)) return true;
      if (env.Vf34()) return true;
      if (entSpeed >= d.f2a4 && d.f376 && env.Vf32(false)) return true;
    }
    if (!(F(0x38d1b717) >= TmGet<float>(tm, kTmA98))) {  // 0x1135fb0
      Vec3 fwd = env.Forward();
      if (env.GroundJump(true, &fwd)) return true;
    }
    if (env.Tm98()) return true;
  }

  if (env.Vf33()) return true;
  if (!(0.5f >= d.f304) && env.GroundJump(false, nullptr)) return true;
  if (!(0.0f > d.f288) && !(0.0f >= d.f28c) && env.TimeInState() >= d.f288) {
    uint32_t wf = WingsuitFlags(d, tm);
    if (entSpeed >= d.f2a8 && env.WingsuitGlide(wf, &d.f28c, 0)) return true;
  }
  if (env.Vf26()) {
    if (env.Landing()) {
      if (d.landed) return true;
      env.LandedEvent();
      env.FallDistanceStat(d.startY - env.Position().y);
      d.landed = 1;
      return true;
    }
  } else if (env.Vf27()) {
    if (0.0f > d.f288 && !(0.0f >= d.f28c) && entSpeed >= d.f2a8)
      if (env.WingsuitGlide(WingsuitFlags(d, tm), &d.f28c, 0)) return true;
    if (env.Vf29()) return true;
  }
  if (d.type == 0x11 || d.type == 0x2c) {
    if (env.PointLaunch()) return true;
    return env.Tm448();
  }
  return false;
}

bool FallCheckTransitions(JumpLocal& d, TransitionManager& tm, const FrameClock& clk, const AirGlobals& g, AirExitEnv& env) {
  if (env.FallGate()) return true;
  return AirCheckTransitions(d, tm, clk, g, env);
}

bool DodgeVf26(DodgeExitCalls& c) { return c.AnimDone() && c.JumpVf26(); }

bool DodgeVf29(JumpLocal& d, DodgeExitCalls& c) {
  d.f250 = c.JumpGravity();
  d.f373 = 1;
  return c.JumpVf29();
}

}  // namespace msm2::state
