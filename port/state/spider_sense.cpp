// HeroSpiderSenseManager (spider_sense.h), call for call after the native bodies named there.
#include "msm2/spider_sense.h"
#include <cstring>
#include <stdexcept>

namespace msm2::state {
namespace {
template <class T> T get(const uint8_t* b, size_t off) {
  T v;
  std::memcpy(&v, b + off, sizeof v);
  return v;
}
template <class T> void put(uint8_t* b, size_t off, T v) { std::memcpy(b + off, &v, sizeof v); }
void OrBits(uint8_t* e, uint64_t bits) {
  put<uint64_t>(e, 8, get<uint64_t>(e, 8) | bits);
  put<uint64_t>(e, 0x18, get<uint64_t>(e, 0x18) | bits);
}
void SendEvent(SpiderSenseEnv::Event kind, SpiderSenseEnv& env) {
  uint8_t* e = env.NewEvent(kind);
  env.Send(e, env.HeroId());
  env.FreeEvent(e, kind);
}
}  // namespace

void SpiderSenseAdd(SpiderSense& s, uint32_t handle, SpiderSenseEnv& env) {
  put<int32_t>(s.b, 0x38c, get<int32_t>(s.b, 0x38c) + 1);
  if (handle != 0) env.PostAudio(0x45b76776, handle, handle);
}

void SpiderSenseRelease(SpiderSense& s, uint32_t handle, SpiderSenseEnv& env) {
  int32_t n = get<int32_t>(s.b, 0x38c) - 1;
  if (n < 0) n = 0;
  put<int32_t>(s.b, 0x38c, n);
  if (handle != 0) env.PostAudio(0xbe522ee, handle, handle);
}

void SpiderSenseImminentOn(SpiderSense& s, SpiderSenseEnv& env) {
  put<int32_t>(s.b, 0x390, get<int32_t>(s.b, 0x390) + 1);
  if (get<int32_t>(s.b, 0x390) != 1) return;
  if (const uint64_t fx = env.FindEffect(get<uint32_t>(s.b, 0x384))) env.EffectParam(fx, 0x9402b89e, 1.0f);
  SendEvent(SpiderSenseEnv::Event::ImminentStart, env);
}

void SpiderSenseImminentOff(SpiderSense& s, SpiderSenseEnv& env) {
  put<int32_t>(s.b, 0x390, get<int32_t>(s.b, 0x390) - 1);
  if (get<int32_t>(s.b, 0x390) != 0) return;
  if (const uint64_t fx = env.FindEffect(get<uint32_t>(s.b, 0x384))) env.EffectParam(fx, 0x9402b89e, 0.0f);
  SendEvent(SpiderSenseEnv::Event::ImminentStop, env);
}

void SpiderSenseStart(SpiderSense& s, SpiderSenseEnv& env) {
  s.b[0x3a0] = 1;
  put<double>(s.b, 0x398, env.Clock());
  uint8_t* e = env.NewEvent(SpiderSenseEnv::Event::WarningStart);
  e[0x139] = env.AlertSetting();
  OrBits(e, 0x400);
  if (const uint64_t obj = env.FindHandleObject(get<uint32_t>(s.b, 0x380))) env.ObjectCount(obj, 1);
  Vec3 cam;
  if (env.CameraPosition(&cam)) {
    const Vec3 h = env.HeadPosition();
    const sf dz = sf(h.z) - sf(cam.z), dy = sf(h.y) - sf(cam.y), dx = sf(h.x) - sf(cam.x);
    const float m = fmax_sse(fmax_sse(fabs_bits(float(dz)), fabs_bits(float(dy))), fabs_bits(float(dx)));
    const sf inv = sf(1.0f) / sf(m);
    const sf z = inv * dz, y = inv * dy, x = inv * dx;
    const sf len = sqrt_ss((x * x + y * y) + z * z) * sf(m);
    put<float>(e, 0x13c, 0.0f < m ? float(len) : 0.0f);
    OrBits(e, 0x800);
  }
  env.Send(e, env.HeroId());
  if (!env.AudioFocusOn() && env.AudioFocusEnabled()) {
    env.SetAudioFocusOn(true);
    env.AudioFocus();
  }
  env.FreeEvent(e, SpiderSenseEnv::Event::WarningStart);
}

void SpiderSenseStop(SpiderSense& s, SpiderSenseEnv& env) {
  s.b[0x3a0] = 0;
  if (const uint64_t obj = env.FindHandleObject(get<uint32_t>(s.b, 0x380))) env.ObjectCount(obj, -1);
  const uint32_t hero = env.HeroId();
  uint8_t* msg = env.Post(0x199f7629, hero, hero);
  msg[0x138] = s.b[0x3a2];
  OrBits(msg, 0x200);
  s.b[0x3a2] = 0;
  put<uint32_t>(s.b, 0x384, 0);
  env.Send(msg, env.HeroId());
  if (env.AudioFocusOn() && env.AudioFocusEnabled()) {
    env.SetAudioFocusOn(false);
    env.AudioFocus();
  }
}

void SpiderSenseUpdate(SpiderSense& s, SpiderSenseEnv& env) {
  const bool suppressed = env.Suppressed();
  const bool on = s.b[0x3a1] && (get<int32_t>(s.b, 0x38c) > 0 || get<int32_t>(s.b, 0x388) != 0) && !suppressed;
  if (!s.b[0x3a0]) {
    if (on) SpiderSenseStart(s, env);
  } else if (!on) {
    if (suppressed || double(sd(env.Clock()) - sd(get<double>(s.b, 0x398))) > 0.25 || s.b[0x3a2])
      SpiderSenseStop(s, env);
  }
  if (env.DebugDraw() != 0 && s.b[0x3a0])
    throw std::logic_error("HeroSpiderSenseManager: the debug draw of 0x10f5a60 (global 0xb22042c) is not ported");
}

}  // namespace msm2::state
