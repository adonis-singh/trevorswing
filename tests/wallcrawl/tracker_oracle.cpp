// Oracle test of port/wallcrawl/tracker.cpp: WallCrawlTracker's frame 0xf5cff0 and reset vf0 0xf5cf40 from
// Spider-Man2.exe against the port, on random tracker states and 1-8 frame runs of stick angles near and far from
// the held direction. Patched: StickWorldDirection 0x144e060 (arguments checked, writes the case's magnitude and
// angle) and Component::vf0 0x29b9e00. Compares the whole 0x60-byte component after every call. Needs the game
// files.
// Usage: wallcrawl_tracker_oracle [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "msm2/stick.h"
#include "msm2/wallcrawl_tracker.h"
#include "oracle.h"

using namespace msm2;
using namespace msm2::wallcrawl;

#define MSABI __attribute__((ms_abi))

namespace {

struct Rng {
  uint64_t s;
  explicit Rng(uint64_t seed) : s(seed) { s = next(); }
  uint64_t next() {
    uint64_t z = (s += 0x9e3779b97f4a7c15ull);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
  }
  float uni(float a, float b) { return a + (b - a) * (float)((next() >> 40) * 0x1p-24); }
  bool chance(int pct) { return int(next() % 100) < pct; }
  float ext() {
    static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 1e-20f, 1e-40f, 1e30f, -1e30f, INFINITY, -INFINITY, NAN};
    return k[next() % 11];
  }
  float f(float a, float b) { return chance(3) ? ext() : uni(a, b); }
};

struct Ctx {
  alignas(16) uint8_t comp[0x60] = {};
  uint8_t actor[0x10] = {};
  float mag = 0, ang = 0;
  int sticks = 0;
} c;

void need(bool ok) {
  if (!ok) std::abort();
}
template <class T> T& at(uint8_t* b, size_t o) { return *reinterpret_cast<T*>(b + o); }

MSABI Vec3* s_stick(Vec3* out, void* actor, float* mag, float* ang, uint8_t realign, float window, float dz,
                    const Vec3* up, uint32_t hx, uint32_t hy, uint8_t noOverride, uint8_t snap, uint32_t halve) {
  need(actor == c.actor && mag == &at<float>(c.comp, 0x4c) && ang == &at<float>(c.comp, 0x48));
  need(realign == 1 && window == 0.02f && dz == 0.0f && up == nullptr && hx == stick::kMoveX &&
       hy == stick::kMoveY && noOverride == 0 && snap == 1 && halve == 0);
  c.sticks++;
  *mag = c.mag;
  *ang = c.ang;
  *out = {0, 0, 0};
  return out;
}
MSABI void s_componentReset(void* comp) { need(comp == c.comp); }

CrawlTracker Read(uint8_t* b) {
  return {at<float>(b, 0x48), at<float>(b, 0x4c), at<float>(b, 0x50), at<float>(b, 0x54), at<uint8_t>(b, 0x58)};
}
void Write(uint8_t* b, const CrawlTracker& t) {
  at<float>(b, 0x48) = t.ang, at<float>(b, 0x4c) = t.mag, at<float>(b, 0x50) = t.held, at<float>(b, 0x54) = t.ref;
  at<uint8_t>(b, 0x58) = t.flags;
}

void RandomState(Rng& r) {
  for (size_t k = 0x18; k < 0x60; k++) c.comp[k] = uint8_t(r.next());
  at<uint64_t>(c.comp, 0x10) = uint64_t(c.actor);
  at<uint8_t>(c.comp, 0x58) &= r.chance(70) ? 0xfd : 0xff;
  at<float>(c.comp, 0x50) = r.chance(40) ? (r.chance(50) ? 0.0f : -0.0f) : r.f(0, 1);
  at<float>(c.comp, 0x54) = r.f(-3.2f, 3.2f);
  at<float>(c.comp, 0x48) = r.f(-3.2f, 3.2f);
  at<float>(c.comp, 0x4c) = r.f(0, 1);
}

void RandomStick(Rng& r, float ref) {
  if (r.chance(5)) {  // on the 10 deg edge (0x3e32b8c2 and one ulp either side) with ref 0
    at<float>(c.comp, 0x54) = 0.0f;
    c.ang = FloatFromBits(0x3e32b8c1u + uint32_t(r.next() % 3)) * (r.chance(50) ? 1.0f : -1.0f);
    c.mag = r.uni(0.25f, 1);
    return;
  }
  const int k = int(r.next() % 10);
  if (k < 6) c.ang = ref + r.uni(-0.25f, 0.25f) + (r.chance(20) ? (r.chance(50) ? 6.2831855f : -6.2831855f) : 0.0f);
  else if (k < 9) c.ang = r.uni(-3.2f, 3.2f);
  else c.ang = r.ext();
  c.mag = r.chance(5) ? 0.25f : r.chance(3) ? r.ext() : r.uni(0, 1);
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 1 ? std::atoi(argv[1]) : 1000000;
  ts::Checker k{"wallcrawl_tracker_oracle"};
  Rng r(1);

  o.exe.patch_jump(0x144e060, (const void*)&s_stick);
  o.exe.patch_jump(0x29b9e00, (const void*)&s_componentReset);
  auto frame = o.fn<MSABI void (*)(void*, float)>(0xf5cff0);
  auto reset = o.fn<MSABI void (*)(void*)>(0xf5cf40);

  uint64_t nFrames = 0, nHeld = 0, nBroken = 0;
  for (int i = 0; i < n; ++i) {
    RandomState(r);
    uint8_t want[sizeof c.comp];
    if (r.chance(5)) {
      std::memcpy(want, c.comp, sizeof want);
      reset(c.comp);
      CrawlTracker t = Read(want);
      TrackerReset(t);
      Write(want, t);
      k.eq_bytes({want, sizeof want}, {c.comp, sizeof c.comp}, "reset", i);
      at<uint8_t>(c.comp, 0x58) &= 0xfd;
    }
    const int frames = 1 + int(r.next() % 8);
    for (int j = 0; j < frames; ++j) {
      RandomStick(r, at<float>(c.comp, 0x54));
      const float dt = r.chance(3) ? r.ext() : r.uni(0, 0.05f);
      std::memcpy(want, c.comp, sizeof want);
      const float held0 = at<float>(c.comp, 0x50);
      c.sticks = 0;
      frame(c.comp, dt);
      k.eq_u32(1, uint32_t(c.sticks), "StickWorldDirection calls", i);
      CrawlTracker t = Read(want);
      t.mag = c.mag, t.ang = c.ang;
      TrackerFrame(t, dt);
      Write(want, t);
      k.eq_bytes({want, sizeof want}, {c.comp, sizeof c.comp}, "frame", i);
      nFrames++;
      nHeld += t.held > held0 && held0 > 0.0f;
      nBroken += t.held == 0.0f && held0 != 0.0f && !(t.flags & 2);
    }
  }
  std::fprintf(stderr, "0xf5cff0: %llu frames, %llu held on, %llu broken\n", (unsigned long long)nFrames,
               (unsigned long long)nHeld, (unsigned long long)nBroken);
  return k.report();
}
