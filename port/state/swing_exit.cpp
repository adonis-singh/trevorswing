// HeroStateSwingLocal::CheckTransitions 0x1330070: swing exit priorities (docs/re/swing-state-machine.md).
#include "msm2/state.h"

namespace msm2::state {
namespace {

float F(uint32_t bits) { return __builtin_bit_cast(float, bits); }
float Sqrt(float x) {
  float r;
  __asm__("vsqrtss %1, %1, %0" : "=x"(r) : "x"(x));
  return r;
}

// |v| with the max-component prescale used inline by the driver: 0 when every component is 0.
float ScaledLen3(Vec3 v) {
  float m = fmax_sse(fmax_sse(fabs_bits(v.z), fabs_bits(v.y)), fabs_bits(v.x));
  float i = 1.0f / m;
  float x = i * v.x, y = i * v.y, z = i * v.z;
  float l = Sqrt((y * y + x * x) + z * z) * m;
  return 0.0f < m ? l : 0.0f;
}

}  // namespace

uint32_t Xorshift128(uint32_t s[4]) {
  uint32_t w = s[3];
  uint32_t t = s[0] ^ (s[0] << 11);
  uint32_t r = ((((w >> 11) ^ t) >> 8) ^ w) ^ t;
  s[0] = s[1];
  s[1] = s[2];
  s[2] = w;
  s[3] = r;
  return r;
}

bool SwingCheckTransitions(SwingLocal& s, const TransitionManager& tm, SwingExitEnv& env) {
  // Trigger released (sil).
  float trig;
  bool held = env.SwingTrigger(&trig) && trig >= F(0x3db851ec);  // 0.09; jb: less or unordered
  bool released = held ? false : s.heldRelease == 0;
  if (env.AssistMode()) released = !((tm.f802 >> 5) & 1) && s.heldRelease == 0;
  // Line lost (r14b).
  bool lineLost = s.lineCut != 0 || (s.attachHandle != 0 && !env.HandleAlive(s.attachHandle));
  released = released || lineLost;
  bool forced = env.TimeInState() > 0.25f && s.forceAfter != 0;  // jbe: <= or unordered is false

  bool lineBroken;  // r13b
  int arc;
  if (env.ColliderLine() && !forced && F(0x3dcccccd) > s.attachSpeed) {  // 0.1
    lineBroken = true;
    arc = SwingAutoRelease(s, env);
  } else {
    arc = SwingAutoRelease(s, env);
    lineBroken = false;
  }
  bool jumpRelease = forced || arc == 1;  // r12b
  bool release = released || arc == 2;    // bl
  bool requested = arc == 2;
  bool allow = true;                      // r15b
  if (arc == 0 && release && !jumpRelease && !lineBroken && !lineLost) {
    int8_t c = s.releaseDelay;
    s.releaseDelay = (int8_t)(c - 1);
    if (c > 0) allow = false;
  }
  if (tm.f7c0 < 0) release = allow = true;
  if (s.forceExit) release = allow = true;

  // 1. Wall run.
  if (s.facingMode != 3) {
    float speed = ScaledLen3(s.vel);
    if (speed > 8.0f || !(F(0x3d4ccccd) >= s.stickMag))  // 0.05; jae
      if (env.WallRun()) return true;
  }
  // 2. Wall vault / zip to point launch.
  if (env.WallVault()) return true;
  // 3. Ledge crest.
  {
    float elev = NegElev(s.arcDir);
    float t = env.TimeInState();
    bool arg;
    if (!(t >= F(0x3ecccccd)))  // 0.4; jb
      arg = true;
    else if (s.mode != 0)
      arg = false;
    else
      arg = fabs_bits(elev * F(0x42652ee0)) > 15.0f;  // 57.29578
    if (env.LedgeCrest(arg)) return true;
  }
  // 4. Wall grasp.
  {
    float m = fmax_sse(fabs_bits(s.vel.x), fabs_bits(s.vel.z));
    float i = 1.0f / m;
    float x = i * s.vel.x, z = i * s.vel.z;
    uint8_t hit[0x40];
    if (env.WallHit(hit)) {
      float h = Sqrt(x * x + z * z) * m;
      if ((0.0f < m ? h : 0.0f) > 5.0f && env.WallGrasp(&s.vel, hit)) return true;
    }
  }
  // 5. Air dash.
  if (uint64_t target = env.DashTarget())
    if (env.DashButton() && env.AirDash(target)) return true;
  // 6.
  if (env.Pickup() || env.ZipToGround() || env.Tm438() || env.Tm448() || env.WebZip()) return true;
  // 7. Early web zip.
  if (!(env.TimeInState() >= F(0x3e19999a)) && env.WebZipEarly()) return true;  // 0.15
  // 8. Landing.
  {
    const MoverStandard& mv = env.Mover();
    if (!(F(0x3c23d70a) >= mv.landProbe) && F(0xbdcccccd) > s.vel.y) {  // 0.01, -0.1
      float groundY = mv.groundY;
      if (groundY > env.Position().y - F(0x3e4ccccd)) {  // 0.2
        if (env.LandingEnabled()) {
          float t = env.TimeInState();
          float k = fmin_sse(fmax_sse((t - F(0x3e99999a)) * F(0x3fb6db6e), 0.0f), 1.0f);  // 0.3, 1.4285715
          float lv = s.landVy;
          float vy = __builtin_bit_cast(float, __builtin_bit_cast(uint32_t, lv) ^ 0x80000000u) - (s.vel.y - lv) * k;
          float lead = env.LandingLead() * 0.5f + t;
          env.LandingPredict(lead, vy);
          if (env.LandingIdle(lead, vy)) {
            LandIdleData d{s.vel.y, 30.0f, 0x1fc77309, 0x1010011, 0x100, (uint8_t)((tm.f800 & 1) + 1)};
            if (env.RequestLandIdle(d)) return true;
          }
        }
        if (env.RequestLand(LandData{40.0f, -40.0f, 40.0f, 0x11, 1})) return true;
      }
    }
  }
  // 9. Swim.
  if (env.Swim()) return true;
  // 10. Release into SwingJump.
  if (env.TimeInState() > s.releaseMinTime && (release || jumpRelease || lineBroken) && allow) {
    uint8_t p2e1, p2e2;
    env.ProcessorFlags(&p2e1, &p2e2);
    ReleaseWorld w = env.ReleaseInputs();
    Release r = ComputeRelease(s, env.SwingConfig(), env.ReleaseParams(), w, jumpRelease, lineBroken, requested);
    s.releaseVel = r.vel;
    s.releaseGravity = r.gravity;
    uint32_t anim = SwingChooseReleaseAnim(s, jumpRelease, s.releaseVel, s.releaseGravity, env);
    s.releaseAuto = jumpRelease;
    s.releaseAlt = (uint8_t)(~(env.Random() >> 15) & 1);
    if (!p2e2) s.releaseAlt = p2e1;
    float jumpGravity;
    if ((uint8_t)(s.facingMode - 2) <= 1) {
      s.releaseVel = {F(0x80000000), F(0xbdcccccd), F(0x80000000)};
      anim = 0xaa782917;
      s.releaseGravity = env.HeroGravity();
      jumpGravity = s.releaseGravity;
    } else {
      jumpGravity = r.jumpGravity;
    }
    SwingJumpData d;
    d.anim = anim;
    d.gravity = s.releaseGravity;
    d.jumpGravity = jumpGravity;
    d.facingMode4 = s.facingMode == 4;
    if (env.SwingJump(&s.releaseVel, d, s.releaseAlt ? 0x2200u : 0x2000u)) return true;
  }
  // 11.
  {
    ReleaseWorld w = env.ReleaseInputs();
    Release r = ComputeRelease(s, env.SwingConfig(), env.ReleaseParams(), w, jumpRelease, lineBroken, requested);
    s.releaseVel = r.vel;
    if (env.ChaseZip(&s.releaseVel, r.gravity)) return true;
  }
  if (env.WebYank() || env.WebLineFire()) return true;
  // 12. Wingsuit.
  {
    uint32_t arg = (!(env.TimeInState() >= F(0x3e19999a)) && s.highBonus) ? 0x14 : 0x10;
    if (env.WingsuitGlide(arg)) {
      if (!(env.TimeInState() >= 0.75f)) s.releaseBlendOut = s.releaseBlendIn = F(0x3f4ccccd);  // 0.8
      return true;
    }
  }
  // 13. Swing corner.
  if (env.SwingCorner()) {
    s.releaseBlendOut = F(0x3f19999a);  // 0.6
    s.releaseBlendIn = 0.5f;
    return true;
  }
  // 14.
  if (env.Tm1c0() || env.Tm1f8()) return true;
  // 15. Point launch.
  {
    float p = env.ProcessorF210();
    uint32_t id = 0;
    if (!(p > 100.0f) && p >= 0.0f) id = p < 35.0f ? 0xd865fadcu : 0x6b0e4660u;
    if (env.PointLaunch(id)) return true;
  }
  // 16.
  if (env.Tm450() || env.Tm490()) return true;
  // 17. Jump.
  if (env.Jump()) {
    s.releaseBlendOut = F(0x3f19999a);
    s.releaseBlendIn = 0.5f;
    return true;
  }
  return false;
}

}  // namespace msm2::state
