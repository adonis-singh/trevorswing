// HeroTransitionManager input update 0x113d250 and its helper 0x113dfa0.
#include <cmath>
#include <cstring>

#include "msm2/tm_input.h"

namespace msm2::state {
namespace {

struct Tm {
  uint8_t* b;
  template <class T>
  T get(uint32_t o) const {
    T v;
    std::memcpy(&v, b + o, sizeof v);
    return v;
  }
  template <class T>
  void set(uint32_t o, T v) const {
    std::memcpy(b + o, &v, sizeof v);
  }
  uint8_t u8(uint32_t o) const { return b[o]; }
  float f(uint32_t o) const { return get<float>(o); }
  float* fp(uint32_t o) const { return reinterpret_cast<float*>(b + o); }
  Vec3* vp(uint32_t o) const { return reinterpret_cast<Vec3*>(b + o); }
};

// 0x113dfa0(tm, dt): ends the +0xae7 window after 1 s, when the stick is released, or when the stick no longer
// points against the camera's horizontal forward (+0x740, +0x748).
void StickReverseWindow(const Tm& t, float dt) {
  if (!t.u8(0xae7)) return;
  const float e = dt + t.f(0xae8);
  t.set(0xae8, e);
  bool end;
  if (0.01f > t.f(0x7d4) || e > 1.0f) {
    end = true;
  } else {
    float z = t.f(0x748), x = t.f(0x740);
    const float m = fmax_sse(fmax_sse(std::fabs(z), 0.0f), std::fabs(x));
    if (m > 0.0f) {
      const float r = 1.0f / m;
      const float zs = r * z, xs = r * x;
      const float il = 1.0f / std::sqrt(zs * zs + xs * xs);
      x = il * xs;
      z = il * zs;
    }
    end = z * t.f(0x780) + x * t.f(0x778) > -0.5f;
  }
  if (end) t.set<uint8_t>(0xae7, 0);
}

constexpr uint32_t kSwing = 0xcd07a28, kAim = 0x514d1888, kJump = 0xd69724b0, kWingsuit = 0xa8f5e0e4;
constexpr uint32_t kSprint = 0x83646ce7, kWallRun = 0x74465ea1, kTrickMode = 0xf73d4998, kMelee = 0x2221b6d3;
constexpr uint32_t kRoll = 0x5f911068;

}  // namespace

void TmUpdateInput(TransitionManager& tm, const FrameClock& clk, double time, TmInputEnv& env) {
  const Tm t{reinterpret_cast<uint8_t*>(&tm)};
  const float dt = static_cast<float>(clk.inputDt);
  const Vec3 up = env.Up();

  // Stick: magnitude, world direction on the ground plane (+0x76c, +0x760) and the horizontal plane (+0x778).
  t.set(0x7dc, t.f(0x7d8));
  t.set(0x7d8, env.StickMagnitude());
  const Vec3 d = env.StickWorldDir(up, t.fp(0x7d4), t.fp(0x7e0));
  t.set(0x76c, d);
  t.set(0x760, d);
  t.set(0x778, d);
  if (!env.InputEnabled()) {
    t.set(0x7dc, 0.0f);
    t.set(0x7d8, 0.0f);
    t.set(0x76c, Vec3{0, 0, 0});
    t.set(0x760, Vec3{0, 0, 0});
    t.set(0x778, Vec3{0, 0, 0});
  }
  const Vec3 s = t.get<Vec3>(0x76c);
  if (!(std::fabs(s.x) > 1e-4f) && !(std::fabs(s.y) > 1e-4f) && !(std::fabs(s.z) > 1e-4f)) {
    t.set(0x7d8, 0.0f);
    t.set(0x7d4, 0.0f);
  }
  if (!(up.y >= 0.99f)) t.set(0x778, env.StickWorldDir(Vec3{0, 1, 0}, nullptr, nullptr));
  env.Track(*t.vp(0x710), t.vp(0x760), t.fp(0x7d4), up, t.fp(0x7e0));
  env.Track(*t.vp(0x710), t.vp(0x760), t.fp(0x7d8), up, t.fp(0x7e0));

  const float mag = t.f(0x7d4);
  t.set(0x74, mag > 0.04f ? dt + t.f(0x74) : 0.0f);
  t.set(0x78, 0.95f >= t.f(0x7d8) ? 0.0f : dt + t.f(0x78));
  const bool stick = mag >= 0.02f;
  t.set(0x790, t.get<Vec3>(stick ? 0x760 : 0x700));
  t.set(0x79c, t.get<Vec3>(stick ? 0x760 : 0x740));
  t.set(0x784, t.get<Vec3>(stick ? 0x778 : 0x700));
  t.set(0x7d0, env.MacroFlags());
  env.LockMask(reinterpret_cast<uint32_t*>(t.b + 0x7c0));

  const float cam = env.CameraStick();
  if (cam > 0.01f) {
    t.set(0x7c, dt + t.f(0x7c));
    t.set(0x80, 0.0f);
  } else {
    t.set(0x7c, 0.0f);
    t.set(0x80, cam >= 0.01f ? 0.0f : dt + t.f(0x80));
  }
  const bool f18 = (t.get<uint32_t>(0x7d0) & 0x180000) != 0;
  if (f18 && !t.u8(0xa9c)) {
    t.set<uint8_t>(0xa9d, 1);
    t.set(0xaa0, 0.0f);
  } else if (t.u8(0xa9c)) {
    if (t.u8(0x802) & 0x40) {
      t.set(0xaa0, dt + t.f(0xaa0));
    } else {
      t.set(0xaa0, 0.0f);
      t.set<uint8_t>(0xa9d, 0);
    }
  }
  t.set<uint8_t>(0xa9c, f18);

  // Stick history: 60 entries {direction +0x76c, magnitude +0x7d4, time} at +0xb0, index +0x650.
  const int32_t i = (t.get<int32_t>(0x650) + 1) % 60;
  t.set(0x650, i);
  const uint32_t e = 0xb0 + 24 * i;
  t.set(e, t.get<Vec3>(0x76c));
  t.set(e + 0xc, t.f(0x7d4));
  t.set(e + 0x10, time);

  t.set<uint8_t>(0x802, (t.u8(0x802) & 0xdf) | (env.Down(kSwing, false) << 5));
  t.set<uint8_t>(0x802, (t.u8(0x802) & 0x7f) | (env.Down(kWallRun, false) << 7));
  t.set<uint8_t>(0x802, (t.u8(0x802) & 0xbf) | (env.Down(kSprint, false) << 6));
  t.set<uint8_t>(0x803, (t.u8(0x803) & 0xfe) | env.Down(kAim, false));
  t.set<uint8_t>(0x803, (t.u8(0x803) & 0xfd) | (env.Down(kJump, false) << 1));

  bool swing;
  if (t.u8(0xae4) && (t.u8(0x802) & 0x20)) {
    t.set<uint8_t>(0xae4, 1);
    swing = false;
  } else {
    t.set<uint8_t>(0xae4, 0);
    swing = t.u8(0x802) & 0x20;
  }
  const bool reset = env.GameSetting(0x5a) == 1 ? swing || env.Pressed(kWingsuit, 0.2f, false) : swing;
  if (reset) {
    t.set<uint8_t>(0xae4, 0);
    t.set<uint32_t>(0xae0, 0);
  }

  // Sprint toggle (game setting 0x59): +0x803 bit 2 flips on each kSprint press (+0xa0 = time it turned on),
  // mirrored into +0x802 bits 5..7.
  if (env.GameSetting(0x59) != 1) {
    t.set<uint8_t>(0x803, t.u8(0x803) & 0xfb);
    t.set<uint64_t>(0xa0, 0);
  } else {
    if (env.LocalF134Clear()) t.set<uint8_t>(0x803, t.u8(0x803) & 0xfb);
    const bool held = (t.u8(0x803) & 4) && t.u8(0xae6);
    const bool gate = env.Gate();
    if (!gate && !held) {
      const uint8_t old = t.u8(0x803);
      const bool p = env.Pressed(kSprint, 0.0f, true);
      const uint8_t c = t.u8(0x803);
      uint8_t a = p ? static_cast<uint8_t>(~(c >> 2)) : static_cast<uint8_t>(c >> 2);
      a = static_cast<uint8_t>(a << 2);
      a = static_cast<uint8_t>(((a ^ c) & 4) ^ c);
      t.set<uint8_t>(0x803, a);
      if (!(old & 4) && (a & 4)) t.set(0xa0, clk.now);
    }
    const uint8_t c = t.u8(0x803);
    const uint8_t dl = (c & 4) && !(t.u8(0x801) & 2) ? 4 : 0;
    t.set<uint8_t>(0x802, t.u8(0x802) & 0x1f);
    uint8_t cl = (c & 0xfb) | dl;
    t.set<uint8_t>(0x803, cl);
    cl &= 0xfc;
    const uint8_t lo = (static_cast<uint8_t>(dl << 4) | t.u8(0x802)) & 0x7f;
    cl = static_cast<uint8_t>((static_cast<uint8_t>(cl << 2) | (dl & 7)) << 3) | lo;
    t.set<uint8_t>(0x802, cl);
  }

  if (t.u8(0xb1d) && !env.WingsuitInputTest()) t.set<uint8_t>(0xb1d, 0);
  StickReverseWindow(t, dt);

  if (t.u8(0xae6)) {
    const bool local = env.LocalF134Clear();
    const bool wings = env.Pressed(kWingsuit, 0.0f, true);
    const bool b28 = (t.get<uint32_t>(0x7d0) >> 28) & 1;
    const bool b30 = (t.get<uint32_t>(0x7c4) >> 30) & 1;
    const uint8_t assist = env.GameSetting(0x5a);
    const bool k13 = env.AbilityBusy(0x13);
    const bool ke = env.AbilityBusy(0xe);
    const bool k6 = env.AbilityBusy(6);
    const bool k4 = env.AbilityBusy(4);
    const bool k7 = env.AbilityBusy(7);
    if (k13 || ke || k6 || k4 || k7) t.set(0xaec, fmax_sse(t.f(0xaec), 0.25f));
    const float left = fmax_sse(t.f(0xaec) - dt, 0.0f);
    t.set(0xaec, left);
    if ((wings && left == 0.0f) || !b28 || assist != 1 || local || b30) {
      env.AddLock(0x3e, 2, 0.4f);
      t.set<uint8_t>(0xae6, 0);
      t.set(0xaec, 0.0f);
    }
  }

  if (env.MoverMode() == 5) t.set<uint8_t>(0x802, t.u8(0x802) | 0x40);
  const uint8_t f802 = t.u8(0x802);
  if (f802 & 0x20) {
    t.set(0x7f0, dt + t.f(0x7f0));
    t.set(0x7f4, 0.0f);
  } else {
    const float v = dt + t.f(0x7f4);
    t.set(0x7f0, 0.0f);
    t.set(0x7f4, v);
  }
  t.set(0x7f8, (f802 & 0x80) ? dt + t.f(0x7f8) : 0.0f);
  env.F27cc0();

  const float m8 = t.f(0x7d8);
  if (m8 >= t.f(0x7dc)) {
    if (m8 > 1e-4f) t.set(0x68, t.get<Vec3>(0x76c));
    t.set<uint8_t>(0x84, t.u8(0x84) & 0xfc);
  } else if (!(0.35f >= t.f(0x74)) || m8 > 0.95f) {
    t.set<uint8_t>(0x84, t.u8(0x84) & 0xfc);
  } else {
    uint8_t c = t.u8(0x84);
    if ((c & 1) && !(m8 >= 0.02f)) {
      c |= 2;
      t.set<uint8_t>(0x84, c);
    }
    t.set<uint8_t>(0x84, (c & 0xfe) | !(1e-4f >= t.f(0x7d4)));
  }

  // kTrickMode replaces kMelee (same button) while +0x802 bit 3 (airborne) is set.
  bool on = (t.u8(0x802) & 8) && !((t.get<uint32_t>(0x7d0) >> 14) & 1) && !env.MacroF82();
  if (on && env.CacheF1c0()) on = false;
  if (on) {
    if (!t.u8(0xb01)) {
      env.Block(kTrickMode, false);
      env.Block(kMelee, true);
      t.set<uint8_t>(0xb01, 1);
    }
  } else if (t.u8(0xb01)) {
    env.Block(kMelee, false);
    env.Block(kTrickMode, true);
    t.set<uint8_t>(0xb01, 0);
  }

  const bool pressed = env.Pressed(kTrickMode, 0.2f, false);
  const bool down = env.Down(kTrickMode, true);
  uint8_t b02;
  if (env.GameSetting(0x5e)) {
    if (pressed) {
      t.set<uint8_t>(0xb00, t.u8(0xb00) == 0);
      env.Consume(kTrickMode);
    }
    if (t.u8(0xb00)) {
      t.set(0xaf8, dt + t.f(0xaf8));
      t.set(0xafc, 0.0f);
      b02 = t.u8(0xb00);
    } else {
      t.set(0xafc, dt + t.f(0xafc));
      t.set(0xaf8, 0.0f);
      b02 = 0;
    }
  } else {
    float released = 0.0f;
    bool hold = false;
    if (down) {
      const float v = dt + t.f(0xaf8);
      t.set(0xaf8, v);
      t.set(0xafc, 0.0f);
      hold = v > 0.07f;
    } else {
      released = dt + t.f(0xafc);
      t.set(0xafc, released);
      t.set(0xaf8, 0.0f);
    }
    b02 = hold || (t.u8(0xb02) && !(released >= 0.2f));
  }
  t.set<uint8_t>(0xb02, b02);
  const bool trick = env.InAirTrick();
  if (!t.u8(0xb01) || trick) t.set(0xafc, 100.0f);

  if (t.u8(0xb1c)) {
    const bool roll = env.Down(kRoll, true);
    const bool hold = env.RollHoldAlways() || ((t.u8(0x802) >> 5) & 1);
    if (!roll || !hold) t.set<uint8_t>(0xb1c, 0);
  }
}

}  // namespace msm2::state
