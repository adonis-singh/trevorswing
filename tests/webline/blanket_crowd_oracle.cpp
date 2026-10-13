// Oracle test of the web blankets' own limit 0x16cc990 (msm2::blanket::Crowd): the original on a list of 0 .. 8 handles (.data 0xb87ad88, count 0xb87ad90)
// with the handle lookup 0x29bd7b0 patched to a stub. Random blankets: handles that name nothing, with and without an object, whole and dissolving,
// with and without a request, every Coverage, bounds' centres in clusters a few centimetres to a few metres across (so that pairs within 0.5 m and
// crowds within 1.5 and 2.5 m come up, and distances on the three limits), equal and different times, directions steep, level and on the limit 0.9,
// stuck lists empty to full and past full. Compares every blanket's request, stuck list and stuck count.
// Needs the game files. Usage: webline_blanket_crowd_oracle <recordings> <test set> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/web_blanket.h"
#include "oracle.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::blanket;

#define MSABI __attribute__((ms_abi))

namespace {

struct Rng {
  uint64_t s = 0x63726f7764303031ull;
  uint64_t next() {
    uint64_t z = (s += 0x9e3779b97f4a7c15ull);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
  }
  float uni(float a, float b) { return a + (b - a) * float((next() >> 40) * 0x1p-24); }
  bool chance(int pct) { return int(next() % 100) < pct; }
  Vec3 vec(float a) { return {uni(-a, a), uni(-a, a), uni(-a, a)}; }
};

template <class T> void Put(uint8_t* p, size_t off, T x) { std::memcpy(p + off, &x, sizeof x); }
template <class T> T Get(const uint8_t* p, size_t off) {
  T v;
  std::memcpy(&v, p + off, sizeof v);
  return v;
}

constexpr int kMost = 8;
alignas(32) uint8_t g_comp[kMost][0x3108], g_object[kMost][0x50];
void* g_slot[kMost];
uint32_t g_handle[kMost];
bool g_there[kMost];

MSABI uint8_t* s_blanket(const uint32_t* handle) {
  const long i = handle - g_handle;
  if (i < 0 || i >= kMost) std::abort();
  return g_there[i] ? g_comp[i] : nullptr;
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
  ts::Checker k{"webline_blanket_crowd_oracle"};
  Rng r;
  o.exe.patch_jump(0x29bd7b0, (const void*)&s_blanket);
  o.exe.ref<uint32_t*>(0xb87ad88) = g_handle;
  auto o_crowd = o.fn<MSABI void (*)()>(0x16cc990);

  uint64_t merged = 0, unstuck = 0, quiet = 0;
  static Blanket mine[kMost];
  for (int i = 0; i < n; ++i) {
    const uint32_t count = uint32_t(r.next() % (kMost + 1));
    o.exe.ref<uint32_t>(0xb87ad90) = count;
    const Vec3 middle = r.vec(50);
    const float spread = r.chance(25) ? 0.3f : r.chance(40) ? 1.2f : r.chance(50) ? 2.5f : 6.0f;
    Mat4 object[kMost];
    Vec3 bound[kMost];
    Lying list[kMost];
    for (uint32_t b = 0; b < count; ++b) {
      uint8_t* c = g_comp[b];
      for (size_t at = 0; at < sizeof g_comp[b]; at += 8) Put<uint64_t>(c, at, r.next());
      g_handle[b] = 0x700 + b;
      g_there[b] = !r.chance(6);
      g_slot[b] = r.chance(8) ? nullptr : g_object[b];
      Put(c, 0x10, static_cast<void*>(&g_slot[b]));
      object[b] = BasisFromDirPos(Vec3{}, r.vec(1), r.vec(1));
      bound[b] = r.vec(0.2f);
      // The centre about the middle; some exactly a limit's distance from the first blanket's (object 0 without a turn).
      Vec3 at{middle.x + r.uni(-spread, spread), middle.y + r.uni(-0.3f, 0.3f), middle.z + r.uni(-spread, spread)};
      if (b > 0 && r.chance(6)) {
        const float limits[] = {0.5f, 1.5f, 2.5f};
        at = {object[0].r[3].x + limits[r.next() % 3], object[0].r[3].y, object[0].r[3].z};
        bound[b] = bound[0];
        object[b] = object[0];
      }
      object[b].r[3] = {at.x, at.y, at.z, 1.0f};
      Put(g_object[b], 0, object[b]), Put(g_object[b], 0x40, bound[b]);
      Put<uint32_t>(c, 0x58, 0x900 + b);
      Put<uint32_t>(c, 0x1a0, r.chance(85) ? 0 : uint32_t(1 + r.next() % 2));
      Put<float>(c, 0x1d4, r.chance(85) ? -1.0f : r.chance(50) ? 0.0f : r.uni(0, 0.5f));
      Put<double>(c, 0x1e0, r.chance(15) ? 3.0 : double(r.uni(0, 100)));
      const float ys[] = {1.0f, -1.0f, 0.0f, 0.9f, -0.9f, 0.89999f, r.uni(-1, 1)};
      Put(c, 0x164, Vec3{r.uni(-1, 1), ys[r.next() % 7], r.uni(-1, 1)});
      Put<uint32_t>(c, 0x2cc0, r.chance(60) ? 0 : uint32_t(r.next() % 7));
      Put<uint32_t>(c, 0x2cc8, r.chance(70) ? 0 : uint32_t(r.next() % 6));

      Blanket& m = mine[b];
      m.victim = Get<uint32_t>(c, 0x58), m.request = Get<uint32_t>(c, 0x1a0), m.dissolve = Get<float>(c, 0x1d4), m.time = Get<double>(c, 0x1e0);
      m.direction = Get<Vec3>(c, 0x164), m.stuckCount = Get<uint32_t>(c, 0x2cc0), m.coverage = Get<uint32_t>(c, 0x2cc8);
      std::memcpy(m.stuck, c + 0x2cac, sizeof m.stuck);
      list[b] = {g_there[b] ? &m : nullptr, g_slot[b] ? &object[b] : nullptr, bound[b]};
    }
    uint32_t before[kMost], held[kMost];
    for (uint32_t b = 0; b < count; ++b) before[b] = mine[b].request, held[b] = mine[b].stuckCount;
    Crowd(std::span<const Lying>(list, count));
    o_crowd();
    bool took = false, one = false, two = false;
    for (uint32_t b = 0; b < count; ++b) {
      const uint8_t* c = g_comp[b];
      k.eq_u32(mine[b].request, Get<uint32_t>(c, 0x1a0), "0x16cc990 request", uint64_t(i));
      k.eq_u32(mine[b].stuckCount, Get<uint32_t>(c, 0x2cc0), "0x16cc990 stuck count", uint64_t(i));
      k.eq_bytes({reinterpret_cast<const uint8_t*>(mine[b].stuck), sizeof mine[b].stuck}, {c + 0x2cac, sizeof mine[b].stuck}, "0x16cc990 stuck list", uint64_t(i));
      took = took || Get<uint32_t>(c, 0x2cc0) != held[b];
      one = one || (before[b] == 0 && Get<uint32_t>(c, 0x1a0) == 1);
      two = two || (before[b] == 0 && Get<uint32_t>(c, 0x1a0) == 2);
    }
    merged += took && one, unstuck += two, quiet += !one && !two;
  }
  std::fprintf(stderr, "0x16cc990: %d lists, %llu with two blankets made one, %llu with a blanket asked to dissolve and unstick (a full list or a crowd), %llu left alone\n", n,
               (unsigned long long)merged, (unsigned long long)unstuck, (unsigned long long)quiet);
  return k.report();
}
