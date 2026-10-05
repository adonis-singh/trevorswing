// Oracle test of port/mover/history.cpp: runs HeroMoverManager's history push 0x350e240 (with Normalize
// 0x38a3d0 and the max-speed query vf27 it ends with) and the speed query vf26 0x350bac0 (vf27 0x350b910, vf23
// 0x350b700, vf29 0x350bb20 through the real vtable 0x542c658) and the velocity query vf22 0x350b810 from
// Spider-Man2.exe on random histories, and the port on the same. Patched: the mover handle lookup 0x29bd7b0 and
// Driver_ActorPosition 0x29ba760. Compared: the entries, head and last index after a push (not +0xd14), the speed
// and the velocity, and vf27's direction and speed without its flattening (with and without an actor). Needs the
// game files.
#include <immintrin.h>
#include <sys/mman.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "../math/pe.h"
#include "msm2/mover_history.h"

using namespace msm2;
using namespace msm2::mover;

#define MSABI __attribute__((ms_abi))

namespace {

pe::Image g_exe;
uint64_t RVA(uint64_t rva) { return g_exe.base + rva; }

void patch_call(uint64_t site, void* target) {
  static uint8_t* page = nullptr;
  static int used = 0;
  if (!page) {
    page = (uint8_t*)mmap((void*)(g_exe.base - 0x10000), 0x1000, PROT_READ | PROT_WRITE | PROT_EXEC,
                          MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    if (page != (uint8_t*)(g_exe.base - 0x10000)) {
      std::perror("trampoline mmap");
      std::abort();
    }
  }
  uint8_t* t = page + used;
  used += 16;
  t[0] = 0x48, t[1] = 0xb8;
  std::memcpy(t + 2, &target, 8);
  t[10] = 0xff, t[11] = 0xe0;
  uint8_t* s = (uint8_t*)RVA(site);
  if (s[0] != 0xe8) {
    std::fprintf(stderr, "no call at %llx\n", (unsigned long long)site);
    std::abort();
  }
  const int32_t rel = int32_t((uint64_t)t - (uint64_t)(s + 5));
  std::memcpy(s + 1, &rel, 4);
}

struct Rng {
  uint64_t s;
  explicit Rng(uint64_t seed) : s(seed * 0x9e3779b97f4a7c15ull + 0x632be59bd9b4e019ull) {}
  uint64_t next() {
    uint64_t z = (s += 0x9e3779b97f4a7c15ull);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
  }
  float uni(float a, float b) { return a + (b - a) * (float)((next() >> 40) * 0x1p-24); }
  bool chance(int pct) { return int(next() % 100) < pct; }
  // Mostly ordinary values, with zeros, signed zeros, exact small integers, denormals and NaN mixed in.
  float f(float scale) {
    switch (next() % 50) {
      case 0: return 0.0f;
      case 1: return -0.0f;
      case 2: return __builtin_bit_cast(float, (uint32_t)(next() & 0x807fffff));
      case 3: return (float)(int)(next() % 7) - 3.0f;
      case 4: return __builtin_nanf("");
      default: return uni(-scale, scale);
    }
  }
  Vec3 v(float scale) { return {f(scale), f(scale), f(scale)}; }
};

// HeroMoverManager as the functions read it: vtable, +0x10 (the mover pointer vf23 falls back to), the inline
// storage +0xd0, +0xd00 storage pointer, +0xd08 capacity, +0xd0c head, +0xd10 last, +0xd14 max speed.
alignas(16) uint8_t g_mgr[0xe00];
alignas(16) uint8_t g_mover[0x400];
void* g_noMover;
Vec3 g_actor;
MSABI void* o_mover(void*) { return g_mover; }
MSABI const Vec3* o_actor(void*) { return &g_actor; }

void setHistory(const History& h) {
  std::memcpy(g_mgr + 0xd0, h.Entries, sizeof h.Entries);
  const uint32_t cap = History::kCapacity;
  std::memcpy(g_mgr + 0xd08, &cap, 4);
  std::memcpy(g_mgr + 0xd0c, &h.Head, 4), std::memcpy(g_mgr + 0xd10, &h.Last, 4);
}

void randomHistory(Rng& r, History& h) {
  for (HistoryEntry& e : h.Entries) {
    e.Position = r.v(500.0f), e.Direction = r.v(1.0f);
    const Vec3 d{r.uni(-1.5f, 1.5f), r.uni(-1.5f, 1.5f), r.uni(-1.5f, 1.5f)};
    e.Delta = r.chance(10) ? Vec3{0, 0, 0} : r.chance(1) ? r.v(1.5f) : d;
    e.DeltaOffPlatform = r.chance(70) ? e.Delta : r.chance(1) ? r.v(1.5f) : Vec3{d.x * 0.5f, d.y, d.z * 0.5f};
    e.Dt = r.chance(80) ? r.uni(0.014f, 0.04f) : r.chance(90) ? r.uni(0.0f, 0.2f) : r.chance(50) ? r.f(0.2f) : 0.0f;
  }
  if (r.chance(5)) {
    h.Head = h.Last = -1;
  } else {
    h.Head = (int32_t)(r.next() % History::kCapacity);
    h.Last = r.chance(60) ? History::kCapacity - 1 : h.Head + (int32_t)(r.next() % (History::kCapacity - h.Head));
  }
}

uint64_t report(uint64_t& bad, const char* name, uint64_t i, const void* got, const void* want, size_t n) {
  if (std::memcmp(got, want, n) == 0) return 0;
  if (bad++ < 8)
    for (size_t o = 0; o < n; o += 4) {
      uint32_t a, b;
      std::memcpy(&a, (const uint8_t*)got + o, 4), std::memcpy(&b, (const uint8_t*)want + o, 4);
      if (a != b)
        std::printf("%s case %llu +0x%zx: got %08x (%g) want %08x (%g)\n", name, (unsigned long long)i, o, a,
                    __builtin_bit_cast(float, a), b, __builtin_bit_cast(float, b));
    }
  return 1;
}

}  // namespace

int main(int argc, char** argv) {
  setvbuf(stdout, nullptr, _IONBF, 0);
  const uint64_t N = argc > 1 ? strtoull(argv[1], nullptr, 0) : 1000000;
  g_exe = pe::map(std::string(getenv("HOME")) + "/Games/MSM2/Spider-Man2.exe");
  _mm_setcsr(_mm_getcsr() | 0x8040);
  for (uint64_t site : {0x350e28a, 0x350b966}) patch_call(site, (void*)&o_mover);
  patch_call(0x350e3ba, (void*)&o_actor);
  const uint64_t vtable = RVA(0x542c658);
  std::memcpy(g_mgr, &vtable, 8);
  void* noMover = &g_noMover;
  std::memcpy(g_mgr + 0x10, &noMover, 8);
  void* storage = g_mgr + 0xd0;
  std::memcpy(g_mgr + 0xd00, &storage, 8);
  auto speed = (MSABI float (*)(void*, float, uint8_t, uint8_t))RVA(0x350bac0);
  auto push = (MSABI void (*)(void*, float))RVA(0x350e240);
  uint64_t fails = 0;

  {
    Rng r(1);
    uint64_t bad = 0, nWindowed = 0, nZero = 0;
    for (uint64_t i = 0; i < N; i++) {
      History h;
      randomHistory(r, h);
      setHistory(h);
      const uint8_t window = r.chance(70) ? 1 : (uint8_t)(r.next() % 4);
      const bool offPlatform = r.chance(30);
      const float want = speed(g_mgr, r.f(5.0f), window, offPlatform);
      const float got = AverageSpeed(h, window, offPlatform);
      fails += report(bad, "vf26 0x350bac0", i, &got, &want, 4);
      nZero += want == 0.0f;
      float t = 0.0f;
      for (int k = 0, j = h.Head; k <= std::min(h.Last, History::kCapacity - 1); k++, j--)
        t += h.Entries[j < 0 ? j + History::kCapacity : j].Dt;
      nWindowed += t > window;
    }
    std::printf("history_oracle speed vf26 0x350bac0: %llu cases (%llu longer than the window, %llu zero), %llu "
                "mismatches -> %s\n",
                (unsigned long long)N, (unsigned long long)nWindowed, (unsigned long long)nZero,
                (unsigned long long)bad, bad ? "FAIL" : "PASS");
  }

  {
    auto velocity = (MSABI Vec3 * (*)(void*, Vec3*, float, uint8_t))RVA(0x350b810);
    Rng r(3);
    uint64_t bad = 0, nZero = 0;
    for (uint64_t i = 0; i < N; i++) {
      History h;
      randomHistory(r, h);
      setHistory(h);
      const float window = r.chance(60) ? 0.1f : r.chance(80) ? r.uni(0.0f, 2.0f) : r.f(2.0f);
      const bool offPlatform = r.chance(50);
      Vec3 want;
      velocity(g_mgr, &want, window, offPlatform);
      const Vec3 got = AverageVelocity(h, window, offPlatform);
      fails += report(bad, "vf22 0x350b810", i, &got, &want, 12);
      nZero += want.x == 0.0f && want.y == 0.0f && want.z == 0.0f;
    }
    std::printf("history_oracle velocity vf22 0x350b810: %llu cases (%llu zero), %llu mismatches -> %s\n",
                (unsigned long long)N, (unsigned long long)nZero, (unsigned long long)bad, bad ? "FAIL" : "PASS");
  }

  {
    // vf27 0x350b910(mgr, &dir, window, offPlatform, 0): its vf23 0x350b700 falls back to the actor's forward
    // (+0x10 -> transform object +0x20, scale +0x78) when the velocity is exactly 0.
    auto direction = (MSABI float (*)(void*, Vec3*, float, uint8_t, uint8_t))RVA(0x350b910);
    alignas(16) static uint8_t xform[0x80];
    void* xformPtr = xform;
    Rng r(4);
    uint64_t bad = 0, nZero = 0;
    for (uint64_t i = 0; i < N; i++) {
      History h;
      randomHistory(r, h);
      if (r.chance(20))
        for (HistoryEntry& e : h.Entries) e.Delta = e.DeltaOffPlatform = {0, 0, 0};
      setHistory(h);
      const bool actor = r.chance(70);
      const Vec3 fwd = r.v(1.0f);
      const float scale = r.chance(70) ? 1.0f : r.f(2.0f);
      std::memcpy(xform + 0x20, &fwd, 12), std::memcpy(xform + 0x78, &scale, 4);
      void* holder = actor ? (void*)&xformPtr : (void*)&g_noMover;
      std::memcpy(g_mgr + 0x10, &holder, 8);
      const float window = r.chance(60) ? 0.2f : r.chance(80) ? r.uni(0.0f, 2.0f) : r.f(2.0f);
      const bool offPlatform = r.chance(50);
      Vec3 wantDir{}, gotDir{};
      const float want = direction(g_mgr, &wantDir, window, offPlatform, 0);
      const float got = AverageDirection(h, window, offPlatform, actor ? &fwd : nullptr, scale, &gotDir);
      uint64_t f = report(bad, "vf27 0x350b910 speed", i, &got, &want, 4);
      f |= report(bad, "vf27 0x350b910 dir", i, &gotDir, &wantDir, 12);
      fails += f;
      nZero += want == 0.0f;
    }
    std::memcpy(g_mgr + 0x10, &noMover, 8);
    std::printf("history_oracle direction vf27 0x350b910: %llu cases (%llu zero), %llu mismatches -> %s\n",
                (unsigned long long)N, (unsigned long long)nZero, (unsigned long long)bad, bad ? "FAIL" : "PASS");
  }

  {
    Rng r(2);
    uint64_t bad = 0, nWrap = 0;
    for (uint64_t i = 0; i < N / 4; i++) {
      History h;
      randomHistory(r, h);
      setHistory(h);
      const bool moving = r.chance(85);
      const Vec3 displacement = r.v(500.0f), contact = r.chance(10) ? displacement : r.v(500.0f);
      const Vec3 platform = r.chance(70) ? Vec3{0, 0, 0} : r.v(2.0f);
      g_mover[0x2b8] = moving;
      std::memcpy(g_mover + 0x2d4, &displacement, 12), std::memcpy(g_mover + 0x3c4, &contact, 12);
      std::memcpy(g_mover + 0x304, &platform, 12);
      const Vec3 up = r.chance(80) ? Vec3{0, 1, 0} : r.v(1.0f);
      std::memcpy(g_mover + 0x2ec, &up, 12);
      g_actor = r.v(500.0f);
      const float dt = r.chance(90) ? r.uni(0.014f, 0.04f) : r.f(0.2f);
      nWrap += h.Head == History::kCapacity - 1;
      push(g_mgr, dt);
      Push(h, g_actor, moving, displacement, contact, platform, dt);
      uint64_t f = report(bad, "0x350e240 entries", i, h.Entries, g_mgr + 0xd0, sizeof h.Entries);
      f |= report(bad, "0x350e240 head/last", i, &h.Head, g_mgr + 0xd0c, 8);
      fails += f;
    }
    std::printf("history_oracle push 0x350e240: %llu cases (%llu wraps), %llu mismatches -> %s\n",
                (unsigned long long)(N / 4), (unsigned long long)nWrap, (unsigned long long)bad, bad ? "FAIL" : "PASS");
  }
  return fails ? 1 : 0;
}
