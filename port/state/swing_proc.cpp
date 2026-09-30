// HeroStateSwing processor OnEnter 0x1328600 and OnExit 0x1328fd0 (docs/re/swing-state-machine.md, "Swing
// state entry and exit").
#include <cstring>
#include <initializer_list>

#include "msm2/state_swing_proc.h"

namespace msm2::state {
namespace {

float F(uint32_t bits) { return __builtin_bit_cast(float, bits); }

uint8_t* B(SwingAnimProc& p) { return reinterpret_cast<uint8_t*>(&p); }
const float* M(const Mat4& m) { return reinterpret_cast<const float*>(&m); }
Vec3 Pos(const Mat4& m) { return {M(m)[12], M(m)[13], M(m)[14]}; }
void Or32(uint8_t* base, size_t off, uint32_t bits) {
  uint32_t v;
  std::memcpy(&v, base + off, 4);
  v |= bits;
  std::memcpy(base + off, &v, 4);
}
void And32(uint8_t* base, size_t off, uint32_t bits) {
  uint32_t v;
  std::memcpy(&v, base + off, 4);
  v &= bits;
  std::memcpy(base + off, &v, 4);
}

}  // namespace

Vec3 SwingProcTangent(const SwingAnimProc& p, const Vec3& v, bool fixDown) {
  const float* m = M(p.attachXf);
  const Vec3& h = p.handLocal;
  const Vec3 pos = Pos(p.xf);
  float nx = ((h.z * m[8] + h.x * m[0]) + (h.y * m[4] + m[12])) - pos.x;
  const float dy = ((h.z * m[9] + h.x * m[1]) + (h.y * m[5] + m[13])) - pos.y;
  float nz = ((h.z * m[10] + h.x * m[2]) + (h.y * m[6] + m[14])) - pos.z;
  float ny = dy;
  const float mx = fmax_sse(fmax_sse(fabs_bits(nz), fabs_bits(dy)), fabs_bits(nx));
  if (mx > 0.0f) {
    const float i = 1.0f / mx;
    const float y = dy * i, z = nz * i, x = nx * i;
    const float k = 1.0f / float(sqrt_ss((y * y + x * x) + z * z));
    nx = k * x;
    ny = k * y;
    nz = k * z;
  }
  const float n2 = (nx * nx + ny * ny) + nz * nz;
  const float t = ((nx * v.x + ny * v.y) + nz * v.z) / n2;
  const float s = F(0x2766bc7c) < fabs_bits(n2) ? t : 0.0f;  // 1e-15
  Vec3 out = {v.x - nx * s, v.y - ny * s, v.z - nz * s};
  if (!fixDown) return out;
  if (!(dy >= 0.0f)) return {0.0f, -Len(v), 0.0f};
  if (out.y > 0.0f) out = {-out.x, -out.y, -out.z};
  return out;
}

void SwingProcOnEnter(SwingAnimProc& p, const SwingEnterData& d, const SwingProcEnterObjects& o,
                      SwingProcEnterEnv& env) {
  uint8_t* b = B(p);
  b[0xe8] |= 4;  // 0x3673ab0 State::OnEnter
  b[0xe9] = d.f21;

  p.attach = env.AttachHandle(d.target);
  p.pointA = d.localP;
  p.pointB = d.localA;
  p.handLocal = p.pointA;
  const uint16_t fl = d.start.flags;
  b[0x2e4] = (fl >> 4) & 1;
  b[0x2ea] = (fl >> 6) & 1;
  b[0x255] = (fl >> 7) & 1;
  p.loop = (fl >> 9) & 1;
  env.AttachTransform();
  if (!o.g632) {
    std::memcpy(b + 0x1d4, reinterpret_cast<const uint8_t*>(&d) + 0x44, 0x20);
    b[0x1f4] = (fl >> 5) & 1;
    b[0x1f5] = (fl >> 10) & 1;
  }
  static constexpr float kIdent[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
  const Mat4& xf = o.actorXf ? *o.actorXf : *reinterpret_cast<const Mat4*>(kIdent);
  p.xf = xf;
  p.vel = env.MoverVelocity();
  if (fl & kEnterVel) p.vel = d.start.dir;
  std::memcpy(b + 0x1a0, &p.vel, 12);
  p.active = !(0.0f >= p.vel.y);
  p.arcVel = SwingProcTangent(p, p.vel, true);

  const float* m = M(p.attachXf);
  const Vec3& lp = p.pointA;
  const Vec3 wp = {(m[0] * lp.x + lp.y * m[4]) + (lp.z * m[8] + m[12]),
                   (lp.z * m[9] + lp.x * m[1]) + (lp.y * m[5] + m[13]),
                   (m[10] * lp.z + m[2] * lp.x) + (m[6] * lp.y + m[14])};
  const Vec3& la = p.pointB;
  const float wax = (la.z * m[8] + la.x * m[0]) + (la.y * m[4] + m[12]);
  const float waz = (la.z * m[10] + la.x * m[2]) + (la.y * m[6] + m[14]);
  float tilt;
  p.arc = env.ArcAngles(wp, Pos(p.xf), p.arcVel, &tilt);
  p.tilt = tilt;
  p.speedRef = o.trk730;
  const float* x = M(xf);
  uint8_t side = ((wax - x[12]) * x[0] + x[2] * (waz - x[14])) > 0.0f;
  if (o.g633) side ^= 1;
  p.handReset = side;
  p.webTimer = F(0x3eb33333);  // 0.35
  p.hand = side ^ 1u;
  p.twoHand = 0;

  b[0x2ec] = (env.MacroSet(0x1000) & 0x100) != 0;
  env.AnimRestart(0);
  env.AnimRestart(1);
  const int8_t a7e = int8_t(d.start.trk7e), a7f = int8_t(d.start.trk7f);
  if (a7e != -1) {
    env.TrackerSwingAnim(a7e, a7f, d.start.trk80 != 0);
    env.AnimSetVar(0x6db5aa73, o.animVars[a7f]);
  }
  for (int i : {0, 5, 6, 7, 8, 9}) o.counters[i] = o.counters[i] ? o.counters[i] - 1 : 0;
  env.AnimSwingVars();
  env.ProcInit();
  o.counters[10]++;
  Or32(o.mover, 0x77c, 0xa0);
  Or32(o.mover, 0x154, 0x10);
  const float lim[3] = {F(0xbfb5c28f), -44.0f, F(0x40860a92)};  // 0x3514e50: -1.42, -44, 4.18879
  std::memcpy(o.mover + 0x5c8, lim, 12);
  env.ActorF35206b0();
  if (env.AttachComponent()) env.PlatformAttach();
  else env.PlatformDetach();
  if (o.obj2b0) env.Obj2b0();
  env.EnterEvent(0xe2aee49e);
  if (p.loop) env.EnterEvent(0x4385de3d);
  if (env.AttachEntity()) env.AttachEvent();
}

void SwingProcOnExit(SwingAnimProc& p, uint8_t nextData94, const SwingProcExitObjects& o, SwingProcExitEnv& env) {
  if (o.component) {
    env.ChestOff();
    env.ChestReset();
  }
  float blend = -1.0f;
  bool audioBlend = false, jump = false;
  if (env.NextIsJump()) {
    audioBlend = (nextData94 >> 4) & 1;
    jump = true;
    const uint32_t clip = env.AnimClip();
    env.ClipBlend(clip, &blend);
    env.AnimClipRelease(clip);
  }
  if (o.mover) {
    And32(o.mover, 0x77c, 0xffffff5f);
    And32(o.mover, 0x154, 0xffffffef);
    env.ActorF351fc80();
    if (!jump) env.PlatformF3533ce0();
  }
  bool forceReturn = false;
  if (env.NextIsForceReturn()) {
    forceReturn = true;
    blend = 0.0f;
  }
  if (o.audio) {
    if (audioBlend && p.gripSwap && blend > 0.0f) {
      env.AudioF5170(p.webLine);
      env.AudioStop(p.webLine);
      env.AudioBlend(&p.webLine, blend);
    } else {
      env.AudioStop(p.webLine);
      if (blend > 0.0f) env.AudioBlend(&p.webLine, blend);
      else if (forceReturn) env.AudioFade(p.webLine);
      else env.AudioStart(&p.webLine);
    }
  }
  if (o.anim) {
    for (size_t off : {size_t(0x2c0), size_t(0x2b0), size_t(0x2cc)}) {
      uint32_t h;
      std::memcpy(&h, B(p) + off, 4);
      if (!h) continue;
      env.AnimRelease(h);
      std::memset(B(p) + off, 0, 4);
    }
  }
  if (o.macro) env.MacroClear(0x1000);
  if (env.AttachEntity()) env.AttachEvent();
}

}  // namespace msm2::state
