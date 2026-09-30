// HeroStateSwingLocal::OnEnter 0x132f260: swing driver initialisation (docs/re/swing-state-machine.md).
#include "msm2/state_enter.h"

namespace msm2::state {
namespace {

float F(uint32_t bits) { return __builtin_bit_cast(float, bits); }
float Sqrt(float x) {
  float r;
  __asm__("vsqrtss %1, %1, %0" : "=x"(r) : "x"(x));
  return r;
}

// Inline (x, 0, z) normalisation: m = max(max(|z|, 0), |x|); unchanged when m <= 0 or NaN.
Vec3 HorizDir(const Vec3& v) {
  float x = v.x, z = v.z;
  float m = fmax_sse(fmax_sse(fabs_bits(z), 0.0f), fabs_bits(x));
  if (m > 0.0f) {
    float i = 1.0f / m;
    x = i * x;
    z = i * z;
    float k = 1.0f / Sqrt(z * z + x * x);
    x = k * x;
    z = k * z;
  }
  return {x, 0.0f, z};
}

// Attach object space to world, in the order of the OnEnter site.
Vec3 World(const float* m, const Vec3& p) {
  return {(p.x * m[0] + p.y * m[4]) + (p.z * m[8] + m[12]),
          (p.z * m[9] + p.x * m[1]) + (p.y * m[5] + m[13]),
          (p.z * m[10] + p.x * m[2]) + (p.y * m[6] + m[14])};
}

}  // namespace

void SwingOnEnter(SwingLocal& s, const SwingEnterData& d, SwingEnterEnv& env) {
  // 0x3678b70 StateDriverBase::OnEnter -> 0x3673ab0 State::OnEnter.
  s.stateFlags |= 4;
  s.stateE9 = d.f21;
  s.driverF100 = d.f21;

  s.attachHandle = env.AttachHandle(d.target);
  static constexpr float kIdentM[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
  static constexpr float kIdentT[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
  for (int i = 0; i < 16; i++) s.attachM[i] = kIdentM[i];
  for (int i = 0; i < 9; i++) s.attachT[i] = kIdentT[i];
  env.AttachTransform();
  s.localA = d.localA;
  s.localP = d.localP;
  Vec3 wp = World(s.attachM, s.localP);
  s.worldB = World(s.attachM, s.localA);
  s.localB = s.localP;
  s.f510 = wp;
  s.releaseMinTime = d.start.f64;
  uint16_t fl = d.start.flags;
  s.highBonus = (fl >> 6) & 1;
  s.f674 = (fl >> 9) & 1;
  s.f72c = (fl >> 8) & 1;

  Vec3 pos = env.Position();
  float dx = wp.x - pos.x, dz = wp.z - pos.z, dy = wp.y - pos.y;
  float m = fmax_sse(fmax_sse(fabs_bits(dy), fabs_bits(dz)), fabs_bits(dx));
  float i = 1.0f / m;
  float x = dx * i, y = dy * i, z = i * dz;
  float r = Sqrt((y * y + x * x) + z * z) * m;
  s.lineLen = 0.0f < m ? r : 0.0f;
  s.floorDown = 0.0f;
  s.floorLiftVel = 0.0f;
  s.floorPush = 0.0f;
  s.enterDt = env.Dt();

  s.f5e0 = s.f5e4 = 0.0f;
  s.f634 = s.f638 = 0.0f;
  s.floorClearance = 2.0f;
  s.engageStart = -1.0f;
  s.engageEnd = 0.0f;
  s.engage = 1.0f;
  s.forceExit = 0;
  s.releaseDelay = 2;
  s.floorPoint = {0.0f, 0.0f, 0.0f};
  s.f65c = {0.0f, 0.0f, 0.0f};
  s.f668 = {0.0f, 0.0f, 0.0f};
  s.pivot = {0.0f, 0.0f, 0.0f};
  s.heldRelease = 0;
  s.forceAfter = 0;
  s.f72a = 0;
  s.floorValid = 0;
  s.f675 = 0;
  s.assistScale = 1.0f;
  s.f478 = 1.0f;
  s.f3c8 = 0;
  s.f540 = 0;
  s.stickDir = {0.0f, 0.0f, 0.0f};
  s.mode = 0;
  s.f69c = 0.0f;
  s.f55c = {0.0f, 0.0f, 0.0f};
  s.f5e8 = s.f5ec = 0.0f;
  s.f568 = 1.0f;
  s.stickMag = 0.0f;
  s.inputHold = 0.0f;
  s.inputStrength = -1.0f;
  s.inputFilter = -1.0f;
  s.f6a0 = 0.0f;
  s.floorHeight = F(0xf149f2ca);  // -1e30
  s.floorSink = 0.0f;
  s.releaseBlendOut = 1.0f;
  s.releaseBlendIn = F(0x3eb33333);  // 0.35
  s.f725[0] = 1;
  s.f725[1] = s.f725[2] = s.f725[3] = 0;
  s.f72f = 0xff;
  s.f5f0 = s.f5f4 = 0.0f;
  s.f5fc = 1.0f;
  s.f600 = 0.0f;
  s.f724 = 1;
  s.releaseAuto = 0;
  s.releaseHigh = 0;
  s.f729 = 0;
  const float big = F(0x7149f2ca);  // 1e30
  s.f63c = s.f640 = big;
  s.f64c = s.f650 = s.f654 = s.f658 = big;
  s.apexCap = big;
  s.f648 = 0.0f;
  s.f6bc = 0.0f;
  s.apexBonus = 0.0f;
  s.f720 = 1.0f;
  s.enterXform = env.Transform();
  env.SetStateValue(&s.facingMode, s.f674 ? 4 : 0);
  env.SetStateValue(&s.f6b0, 0);
  s.f57c = -1.0f;
  env.UpdateInputAndConfig();
  SwingInitVelocity(s, env);

  if (fl & kEnterVel) s.vel = d.start.dir;
  if (fl & kEnterBlend) s.f5f8 = __builtin_bit_cast(float, d.start.f78);
  s.f5a4 = s.vel;
  s.f5b0 = s.vel.x;
  s.landVy = s.vel.y;
  s.f5b8 = s.vel.z;
  if (!(0.0f >= s.vel.y) && (fl & kEnterUpswing)) s.mode = 1;  // jae: skip when 0 >= vy (ordered)
  if (s.f674) {
    Vec3 h = HorizDir(s.vel);
    s.f65c = h;
    s.f668 = h;
  }

  pos = env.Position();
  Vec3 tv = Norm(env.TangentVel(s.vel, pos));
  s.arcDir = tv;
  Vec3 p = Proj(s.vel, s.arcDir);
  if (!((p.x * s.arcDir.x + p.y * s.arcDir.y) + p.z * s.arcDir.z >= 0.0f)) p = -p;
  s.f5d4 = tv;
  s.f5c8 = p;
  s.msgUpdate = env.MessageType("HeroStateSwingUpdate");
  s.msgAction = env.MessageType("HeroStateSwingAction");
  env.ColliderInit();
  if (s.f729) env.TrackerSwingConfig();
  env.TrackerSwingEnter();

  const SwingMotionSpeedParams& sp = env.SpeedParams();
  float maxSpeed = env.DragItem().MaxSpeed;
  s.releaseHorzBonus = maxSpeed;
  float t = Ramp(s.vel.y, sp.TermVelFallSpeedMin, sp.TermVelFallSpeedMax);
  float cap = fmax_sse(Len(s.vel) + ((sp.TermVelFallBonusMax - sp.TermVelFallBonusMin) * t + sp.TermVelFallBonusMin),
                       maxSpeed);
  s.f608 = cap * 3.0f;
  s.releaseHorzBonus = cap;
  if (s.f729) s.releaseHorzBonus = cap * F(0x3f59999a);  // 0.85
  s.boostTarget = sp.SpeedBoostTarget;
  s.boostAccel = sp.SpeedBoostAccel;
  s.boostAccelCur = fmax_sse(sp.SpeedBoostAccel * F(0x3e19999a), 8.0f);  // 0.15
  s.boostAccelRate = sp.SpeedBoostAccelAccel;
  s.boostActive = 1;
  s.lineCut = 0;
  s.f678 = s.stickDir;
  s.f68c = 0.0f;

  float mag = env.StickPolar(&s.f684);
  s.f684 = mag >= F(0x3dcccccd) ? s.f684 : 0.0f;  // 0.1; jae keeps
  if (fl & kEnterStickAngle) s.f684 = __builtin_bit_cast(float, d.start.f68);
  if (fl & kEnterCurStick) s.f684 = s.stickAngle;
  s.f688 = AngleBetween(s.stickDir, HorizDir(s.vel)) * F(0x42652ee0);  // 57.29578
  s.f694 = F(0x3e99999a);  // 0.3
  s.f690 = 0.0f;
  env.MacroState();
  s.tmBit8 = (env.TmF7d0() >> 8) & 1;
  env.CacheD0Flag();
  env.CameraEnter();
  env.Cache2d8Mode();
  s.f70c = env.ComponentF1c();
  env.EnterEvent(env.ActorHandle());
  s.f704 = s.f708 = 0;
  s.f700 = 0;
  env.Subscribe(0);
  env.Subscribe(1);
  env.Subscribe(2);
}

}  // namespace msm2::state
