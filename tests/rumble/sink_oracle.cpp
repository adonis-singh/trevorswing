// Oracle test of port/rumble (msm2/rumble_sink.h): runs the original NxInputRumbleSink base methods Consume 0x4cf47b0
// and OnFrameEnd 0x4cf4990 (through the real vtable 0x812be78, whose slot 8 is the publish 0x2d2b370 into .data
// 0x9f6ac18), NxInputImpl vf72 0x31c12f0 and GamepadXInput vf3 0x3222230 (XInputSetState pointer .data 0xc1dd688
// replaced by a capture) from Spider-Man2.exe mapped at 0x140000000, and the port on the same random sinks, buffers,
// volume ramps and values. Compared: the peaks and idle count after every call, the published words, the pad's
// motor value and the XInput speeds. Needs the game files.
#include <sys/mman.h>
#include <xmmintrin.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "../math/pe.h"
#include "msm2/rumble_sink.h"

#define MSABI __attribute__((ms_abi))

namespace {

pe::Image g_exe;
uint64_t RVA(uint64_t rva) { return g_exe.base + rva; }

struct NativeSink {  // the sink object as 0x4cf47b0 / 0x4cf4990 / 0x2d2b370 read it
  uint64_t vtable;
  uint32_t idle, channels;
  float* peaks;
};
struct NativeBuffer {  // AkAudioBuffer: data +0, channel config +8 (byte 0: count), maxFrames +0x10, validFrames +0x12
  const float* data;
  uint32_t config, state;
  uint16_t maxFrames, validFrames;
  uint32_t pad;
};

uint32_t g_user;
uint16_t g_left, g_right;
int g_calls;
MSABI uint32_t capture(uint32_t user, const uint16_t* vib) {
  g_user = user, g_left = vib[0], g_right = vib[1], ++g_calls;
  return 0;
}

struct Rng {
  uint64_t s;
  explicit Rng(uint64_t seed) : s(seed * 0x9e3779b97f4a7c15ull + 1) {}
  uint64_t next() {
    uint64_t z = (s += 0x9e3779b97f4a7c15ull);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
  }
  float uni(float a, float b) { return a + (b - a) * (float)((next() >> 40) * 0x1p-24); }
  float f(float scale) {
    switch (next() % 40) {
      case 0: return 0.0f;
      case 1: return -0.0f;
      case 2: return __builtin_bit_cast(float, (uint32_t)(next() & 0x807fffff));
      case 3: return __builtin_nanf("");
      case 4: return __builtin_bit_cast(float, 0xff800000u ^ (uint32_t)(next() & 0x80000000u));
      default: return uni(-scale, scale);
    }
  }
};

uint64_t g_bad, g_checks;
void check(const char* what, uint64_t i, const void* a, const void* b, size_t n) {
  ++g_checks;
  if (std::memcmp(a, b, n) == 0) return;
  if (g_bad++ < 10) std::printf("MISMATCH %s case %llu\n", what, (unsigned long long)i);
}

}  // namespace

int main() {
  _mm_setcsr(_mm_getcsr() | 0x8040);  // the game's FTZ | DAZ
  g_exe = pe::map(std::string(getenv("HOME")) + "/Games/MSM2/Spider-Man2.exe");
  using ConsumeFn = MSABI void (*)(NativeSink*, const NativeBuffer*, uint64_t);
  using EndFn = MSABI void (*)(NativeSink*);
  using MotorFn = MSABI void (*)(void*, int32_t, int32_t, float);
  using SendFn = MSABI void (*)(void*, float, float);
  auto consume = (ConsumeFn)RVA(0x4cf47b0);
  auto frameEnd = (EndFn)RVA(0x4cf4990);
  auto motor = (MotorFn)RVA(0x31c12f0);
  auto send = (SendFn)RVA(0x3222230);
  *(uint8_t*)RVA(0xc1dd670) = 1, *(uint8_t*)RVA(0xa027a39) = 1;
  *(uint64_t*)RVA(0xc1dd688) = (uint64_t)&capture;
  float* published = (float*)RVA(0x9f6ac18);

  Rng r(7);
  const int kSinks = 20000;
  for (int i = 0; i < kSinks; ++i) {
    const uint32_t channels = uint32_t(r.next() % 5);  // the device's: 2; 0..4 exercise min / max
    std::vector<float> np(4, 0.0f);
    NativeSink ns{RVA(0x812be78), uint32_t(r.next() % 4), channels, np.data()};
    msm2::rumble::Sink ps;
    ps.idle = ns.idle, ps.channels = channels;
    for (int f = 0; f < 12; ++f) {
      if (r.next() % 3) {  // an audio frame with motion output
        const uint32_t bch = uint32_t(1 + r.next() % 4);
        const uint16_t frames = uint16_t(r.next() % 5 == 0 ? 1 + r.next() % 16 : 512);
        std::vector<float> data(size_t(bch) * frames);
        const float scale = r.next() % 2 ? 1.0f : 4.0f;
        for (float& x : data) x = r.f(scale);
        const float v0 = r.next() % 4 ? 0.999039f : r.f(1.5f), v1 = r.next() % 4 ? v0 : r.f(1.5f);
        NativeBuffer nb{data.data(), bch | 0x3100u, 0, frames, frames, 0};
        uint64_t ramp;
        std::memcpy(&ramp, &v0, 4), std::memcpy((char*)&ramp + 4, &v1, 4);
        consume(&ns, &nb, ramp);
        msm2::rumble::Consume(ps, {data.data(), bch, frames}, v0, v1);
        check("consume peaks", i, ps.peak, np.data(), 16);
        check("consume idle", i, &ps.idle, &ns.idle, 4);
      }
      float before[4];
      std::memcpy(before, published, 16);
      float got[4];
      std::memcpy(got, before, 16);
      frameEnd(&ns);
      msm2::rumble::FrameEnd(ps, got);
      check("frame end peaks", i, ps.peak, np.data(), 16);
      check("frame end idle", i, &ps.idle, &ns.idle, 4);
      check("published", i, got, published, 16);
    }
  }
  // The pad motor clamp and the XInput speed.
  struct Device {
    uint8_t pad[0xec];
    float motor[4];
    uint8_t dirty;
    uint8_t rest[0x40];
  } dev{};
  struct Impl {
    uint8_t pad[0x590];
    Device* devices[20];
  } impl{};
  impl.devices[3] = &dev;
  struct XPad {
    uint8_t pad[0x11c];
    uint32_t user;
  } xp{};
  xp.user = 2;
  for (int i = 0; i < 2000000; ++i) {
    const float v = i % 7 == 0 ? r.f(4.0f) : r.uni(-0.25f, 1.25f);
    motor(&impl, 3, int32_t(i & 1), v);
    const float pm = msm2::rumble::PadMotor(v);
    check("pad motor", i, &pm, &dev.motor[i & 1], 4);
    const float a = pm, b = msm2::rumble::PadMotor(r.uni(0.0f, 1.0f));
    send(&xp, a, b);
    const uint16_t sa = msm2::rumble::XInputSpeed(a), sb = msm2::rumble::XInputSpeed(b);
    check("xinput left", i, &sa, &g_left, 2);
    check("xinput right", i, &sb, &g_right, 2);
  }
  std::printf("rumble_sink_oracle: %d sinks x 12 audio frames, 2000000 pad values, %d XInputSetState calls, %llu checks, "
              "%llu mismatches\n", kSinks, g_calls, (unsigned long long)g_checks, (unsigned long long)g_bad);
  return g_bad ? 1 : 0;
}
