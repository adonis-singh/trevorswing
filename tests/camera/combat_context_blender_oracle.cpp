// Oracle test of port/camera/combat_context_blender.cpp against Spider-Man2.exe (docs/re/combat-camera.md): the context blender's channel blend for the
// one-number parts, 0x9d0150 (FOV), 0x9ce830 (BaseCameraDistance) and 0x9cfb00 (DynamicPitch), for BasePivot 0x9cee80 and PitchLimits 0x9d07a0, and
// the fade's spring setup 0x9d2410. The originals run on random channel images (NaN, infinities and signed zeros included) with their callees as they
// are (SpringStep 0x3113210, 0x9d2410, the parts' lerps 0x9c7130 / 0x9c73d0 and copies 0x1ed9010 / 0x1ed89c0 / 0x1ed8f90 / 0x1ed8a40 / 0x1ed94e0). Compared: the channel, the two parts written, the result.
// Usage: combat_context_blender_oracle <recordings dir> <test set file> [cases]
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "../melee/common.h"
#include "msm2/combat_context_blender.h"
#include "oracle.h"
#include "recording.h"

using namespace msm2::combatcam;
using namespace melee_test;

#define MSABI __attribute__((ms_abi))

namespace {
constexpr size_t kMaxChannel = 0xc00, kMaxPart = 0x80;
alignas(16) uint8_t g_channel[2][kMaxChannel], g_result[2][kMaxPart], g_set[2][kMaxPart], g_blender[0x100];
MSABI uint64_t s_zero() { return 0; }
MSABI void s_void() {}
alignas(16) uint8_t g_threadData[0x2000];
MSABI void* s_tls(uint32_t) { return g_threadData; }  // the CRT's per-thread block: a domain error writes errno into it
Rng* g_rng;
float F(float scale) { return g_rng->f(scale); }
void RandomBytes(uint8_t* p, size_t n) {
  for (size_t i = 0; i < n; i++) p[i] = uint8_t(g_rng->next());
}
float Pick(std::initializer_list<float> values) { return values.begin()[g_rng->next() % values.size()]; }

// A channel as a fight leaves it: layers in use or free, fading in, held or fading out, by the clock or by the spring.
void RandomChannel(uint8_t* ch, const ContextPart& part, float dt) {
  Rng& r = *g_rng;
  const size_t v = part.size;
  RandomBytes(ch, ChannelSize(v));
  for (int layer = 0; layer < 5; layer++) {
    ch[ChannelAsked(v, layer) + part.modified] = uint8_t(r.chance(35) ? 0 : r.chance(85) ? 1 : r.next());
    uint8_t* f = ch + ChannelFade(v, layer);
    put<int32_t>(f, kFadeClock, r.chance(45) ? 0 : r.chance(80) ? 1 : int32_t(r.next()));
    for (size_t off : {kFadeIn, kFadeOut, kFadeOutTime}) put<float>(f, off, r.chance(10) ? Pick({0.0f, 0.00005f, 0.0001f, -0.0f, 0.00015f}) : r.chance(85) ? r.uni(0.0f, 0.8f) : F(1.0f));
    put<float>(f, kFadeGain, r.chance(20) ? Pick({0.0f, -0.0f, -1.6f, -15.0f, 3.0f}) : r.chance(85) ? r.uni(-20.0f, 5.0f) : F(10.0f));
    put<float>(f, kFadeHold, r.chance(40) ? 0.0f : r.chance(20) ? Pick({dt, -0.0f, -1.0f, 0.001f}) : r.chance(85) ? r.uni(0.0f, 0.1f) : F(1.0f));
    put<float>(f, kFadeTimer, r.chance(25) ? -1.0f : r.chance(20) ? Pick({0.0f, dt, -0.0f, 0.00005f}) : r.chance(85) ? r.uni(0.0f, 0.8f) : F(1.0f));
    put<float>(f, kFadeSpringGain, r.chance(85) ? r.uni(-15.0f, 0.0f) : F(10.0f));
    put<float>(f, kFadeSpringDamp, r.chance(85) ? r.uni(-150.0f, -15.0f) : F(100.0f));
    put<float>(f, kFadeSpringVel, r.chance(40) ? 0.0f : r.chance(85) ? r.uni(-3.0f, 3.0f) : F(3.0f));
    put<float>(f, kFadeSpringRate, r.chance(85) ? r.uni(0.0f, 30.0f) : F(30.0f));
    put<float>(f, kFadeTarget, r.chance(50) ? 1.0f : r.chance(80) ? 0.0f : r.chance(50) ? Pick({-0.0f, 0.5f, 2.0f, -1.0f}) : F(1.0f));
    put<float>(f, kFadeWeight, r.chance(25) ? Pick({0.0f, 1.0f, 0.01f, 0.99f, 0.005f, 0.995f}) : r.chance(88) ? r.uni(0.0f, 1.0f) : F(1.0f));
    put<float>(f, kFadePeak, r.chance(25) ? Pick({0.0f, 1.0f, 0.00005f, 0.0001f}) : r.chance(88) ? r.uni(0.0f, 1.0f) : F(1.0f));
    f[kFadeSpring] = uint8_t(r.chance(70) ? 0 : r.chance(85) ? 1 : r.next());
    put<float>(ch, ChannelWeight(v, layer), r.chance(30) ? Pick({0.0f, 1.0f}) : r.chance(88) ? r.uni(0.0f, 1.0f) : F(1.0f));
  }
}
}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ThreadSetup();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
  ts::Checker k{"combat_context_blender_oracle"};
  Rng r(71);
  g_rng = &r;
  // The CRT's error path (SpringStep's pow and exp on a NaN or an infinity) reaches kernel32 through Wine's debug channel: answered as
  // combat_camera_oracle does.
  for (uint8_t* q = o.ucrt.at(0); q + 8 < o.ucrt.at(o.ucrt.size); ++q)
    if (q[0] == 0xff && std::memcmp(q + 1, "msvcrt", 7) == 0) q[0] = 0;
  for (auto& [key, slot] : o.ucrt.iat) {
    const std::string name = key.substr(key.find('!') + 1);
    if (name == "IsBadStringPtrA" || name == "GetLastError" || name == "__wine_dbg_get_channel_flags") *reinterpret_cast<uint64_t*>(slot) = uint64_t(&s_zero);
    if (name == "SetLastError") *reinterpret_cast<uint64_t*>(slot) = uint64_t(&s_void);
    if (name == "TlsGetValue") *reinterpret_cast<uint64_t*>(slot) = uint64_t(&s_tls);
  }
  using Blend = MSABI uint8_t (*)(void*, void*, void*, void*, float, float);
  struct Channel {
    const char* name;
    Blend exe;
    const ContextPart* part;
  };
  const Channel channels[] = {{"0x9d0150 FOV", o.fn<Blend>(0x9d0150), &kNumberPart},
                              {"0x9ce830 BaseCameraDistance", o.fn<Blend>(0x9ce830), &kNumberPart},
                              {"0x9cfb00 DynamicPitch", o.fn<Blend>(0x9cfb00), &kNumberPart},
                              {"0x9cee80 BasePivot", o.fn<Blend>(0x9cee80), &kPivotPart},
                              {"0x9d07a0 PitchLimits", o.fn<Blend>(0x9d07a0), &kPitchLimitsPart}};
  const auto oSpring = o.fn<MSABI void (*)(void*, float)>(0x9d2410);
  const float dts[] = {0.0f, -0.0f, 0.0164f, 0.0167f, 0.0179f, 1.0f / 60, 0.001f, -0.01f, 0.1f};
  int counts[6] = {}, used = 0, layersUsed = 0, mixed = 0, sets = 0, freed = 0, springs = 0, holdsEnded = 0, tops[6] = {};
  for (int i = 0; i < n; ++i) {
    const bool special = r.chance(15);
    const float dt = r.chance(70) ? dts[r.next() % 9] : special ? F(0.05f) : r.uni(0.0f, 0.05f);
    const float unscaled = r.chance(60) ? dt : r.chance(70) ? dts[r.next() % 9] : special ? F(0.05f) : r.uni(0.0f, 0.05f);
    const int kind = int(r.next() % 20);
    if (kind == 0) {  // 0x9d2410
      counts[5]++;
      uint8_t fade[2][0x48];
      RandomBytes(fade[0], 0x48);
      std::memcpy(fade[1], fade[0], 0x48);
      const float gain = r.chance(20) ? Pick({0.0f, -0.0f, -1.6f, -15.0f, 15.0f, -1.5f, -16.0f}) : r.chance(85) ? r.uni(-20.0f, 20.0f) : F(20.0f);
      oSpring(fade[0], gain);
      FadeSpring(fade[1], gain);
      k.eq_bytes({fade[1], 0x48}, {fade[0], 0x48}, "0x9d2410", uint64_t(i));
      continue;
    }
    const Channel& c = channels[size_t(kind) % std::size(channels)];
    counts[size_t(kind) % std::size(channels)]++;
    const ContextPart& part = *c.part;
    const size_t size = ChannelSize(part.size);
    RandomChannel(g_channel[0], part, unscaled);
    RandomBytes(g_result[0], part.size), RandomBytes(g_set[0], part.size);
    std::memcpy(g_channel[1], g_channel[0], size), std::memcpy(g_result[1], g_result[0], part.size), std::memcpy(g_set[1], g_set[0], part.size);
    const uint8_t any = c.exe(g_channel[0], g_result[0], g_set[0], g_blender, unscaled, dt);
    int springsBefore = 0, heldBefore = 0;
    for (int layer = 0; layer < 5; layer++) {
      const uint8_t* ch = g_channel[1];
      const bool on = ch[ChannelAsked(part.size, layer) + part.modified] != 0;
      layersUsed += on, springsBefore += on && ch[ChannelFade(part.size, layer) + kFadeSpring];
      heldBefore += on && get<float>(ch, ChannelFade(part.size, layer) + kFadeHold) > 0;
    }
    const bool got = ChannelBlend(g_channel[1], g_result[1], g_set[1], unscaled, dt, part);
    used += got, mixed += g_result[1][part.modified] != 0, sets += g_set[1][part.modified] != 0, springs += springsBefore;
    for (int layer = 0; layer < 5; layer++) {
      const bool on = g_channel[1][ChannelAsked(part.size, layer) + part.modified] != 0;
      freed += !on && get<float>(g_channel[1], ChannelFade(part.size, layer) + kFadeTimer) == -1.0f && get<uint32_t>(g_channel[1], ChannelWeight(part.size, layer)) == 0;
      holdsEnded += on && get<uint32_t>(g_channel[1], ChannelFade(part.size, layer) + kFadeHold) == 0 && get<uint32_t>(g_channel[1], ChannelFade(part.size, layer) + kFadeTarget) == 0;
    }
    const int32_t top = get<int32_t>(g_channel[1], ChannelTop(part.size));
    tops[top < 0 || top > 4 ? 5 : top]++;
    k.eq_u32(got, any, c.name, uint64_t(i));
    k.eq_bytes({g_channel[1], size}, {g_channel[0], size}, c.name, uint64_t(i));
    k.eq_bytes({g_result[1], part.size}, {g_result[0], part.size}, c.name, uint64_t(i));
    k.eq_bytes({g_set[1], part.size}, {g_set[0], part.size}, c.name, uint64_t(i));
  }
  std::fprintf(stderr, "%d cases: %d FOV, %d BaseCameraDistance, %d DynamicPitch, %d BasePivot, %d PitchLimits, %d 0x9d2410; a layer in use in %d (%d layers, %d on the spring), the result mixed in %d, the set part taken in %d, "
                       "layers free after %d, hold times ended (or none) %d, the top layer 0..4 / none %d/%d/%d/%d/%d/%d\n",
               n, counts[0], counts[1], counts[2], counts[3], counts[4], counts[5], used, layersUsed, springs, mixed, sets, freed, holdsEnded, tops[0], tops[1], tops[2], tops[3], tops[4], tops[5]);
  return k.report();
}
