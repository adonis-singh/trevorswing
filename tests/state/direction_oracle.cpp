// Oracle test of the HeroState direction tag (port/state/direction_tag.cpp) from Spider-Man2.exe with the tag write
// 0x28ce990 patched to a stub, on random directions, flags, limits, actor transforms (or none: 0xa019980) and basis
// directions: 0x119ed90 with 0x119e950 swapped for a stub (the local direction and arguments it passes, against
// DirectionLocal), 0x119ed90 with BasisFromDirection 0x311d2f0 and 0x119e950 real (against DirectionLocal +
// DirectionTag), and 0x119e950 alone on random local directions (against DirectionTag). Needs the game files.
// Usage: state_direction_oracle <recordings> <test set> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>

#include "msm2/state_direction.h"
#include "oracle.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::state;

#define MSABI __attribute__((ms_abi))

namespace {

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
};

float val(Rng& r) {
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 1e-4f, -1e-4f, 1.0001e-4f, 1e-30f, 1e30f, INFINITY, -INFINITY, NAN};
  if (r.chance(15)) return k[r.next() % 12];
  return r.chance(10) ? r.uni(-2e-4f, 2e-4f) : r.uni(-2, 2);
}

struct Ctx {
  alignas(16) uint8_t proc[0x100] = {}, actor[0x10] = {}, cache[0x60] = {}, graph[0x10] = {};
  alignas(16) float xf[16] = {};
  uint32_t var = 0, tag = 0;
  int calls = 0;
  float local[3] = {}, limit = 0;
  uint8_t front = 0, back = 0;
} c;

MSABI void s_local(void* proc, const float* local, uint64_t front, uint64_t back, float limit) {
  if (proc != c.proc) std::abort();
  std::memcpy(c.local, local, 12);
  c.front = uint8_t(front), c.back = uint8_t(back), c.limit = limit;
}

MSABI void s_set_tag(void* graph, uint32_t var, uint32_t tag) {
  if (graph != c.graph) std::abort();
  c.var = var, c.tag = tag, c.calls++;
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
  ts::Checker k{"state_direction_oracle"};
  Rng r(1);

  o.exe.patch_jump(0x28ce990, (const void*)&s_set_tag);
  auto o_tag = o.fn<MSABI void (*)(void*, const float*, uint64_t, uint64_t, float, const float*)>(0x119ed90);
  auto o_tag_local = o.fn<MSABI void (*)(void*, const float*, uint64_t, uint64_t, float)>(0x119e950);
  uint8_t real950[12], stub950[12];
  std::memcpy(real950, o.exe.at(0x119e950), 12);
  o.exe.patch_jump(0x119e950, (const void*)&s_local);
  std::memcpy(stub950, o.exe.at(0x119e950), 12);
  const float* identity = &o.exe.ref<float>(0xa019980);
  const uint64_t actor = uint64_t(c.actor), cache = uint64_t(c.cache), graph = uint64_t(c.graph);
  std::memcpy(c.proc + 0x10, &actor, 8);
  std::memcpy(c.proc + 0xf0, &cache, 8);
  std::memcpy(c.cache + 0x50, &graph, 8);

  std::map<uint32_t, int> tags;
  int n_basis = 0, n_noxf = 0;
  for (int i = 0; i < n; ++i) {
    const float dir[3] = {val(r), val(r), val(r)};
    const bool front = r.chance(50), back = r.chance(50), basis = r.chance(25), hasXf = r.chance(90);
    const float limit = r.chance(70) ? FloatFromBits(0x3f34fdf4u) : r.chance(10) ? val(r) : r.uni(-1, 1);
    const float basisDir[3] = {val(r), val(r), val(r)};
    for (float& f : c.xf) f = r.uni(-1, 1);
    const uint64_t xf = hasXf ? uint64_t(c.xf) : 0;
    std::memcpy(c.actor, &xf, 8);

    std::memcpy(o.exe.at(0x119e950), stub950, 12);
    o_tag(c.proc, dir, front, back, limit, basis ? basisDir : nullptr);
    std::memcpy(o.exe.at(0x119e950), real950, 12);
    k.eq_u32(c.front, front, "0x119ed90 front diagonals", i);
    k.eq_u32(c.back, back, "0x119ed90 back diagonals", i);
    k.eq_u32(__builtin_bit_cast(uint32_t, c.limit), __builtin_bit_cast(uint32_t, limit), "0x119ed90 limit", i);

    c.calls = 0;
    o_tag(c.proc, dir, front, back, limit, basis ? basisDir : nullptr);
    k.eq_u32(c.calls, 1, "0x119ed90 tag writes", i);
    k.eq_u32(c.var, kDirection, "0x119ed90 variable", i);

    Mat3 rows;
    if (basis) {
      rows = BasisFromDir({basisDir[0], basisDir[1], basisDir[2]}, {0.0f, 1.0f, 0.0f});
    } else {
      const float* m = hasXf ? c.xf : identity;
      for (int j = 0; j < 3; ++j) rows.r[j] = {m[4 * j], m[4 * j + 1], m[4 * j + 2]};
    }
    const Vec3 local = DirectionLocal({dir[0], dir[1], dir[2]}, rows);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&local), 12}, {reinterpret_cast<const uint8_t*>(c.local), 12},
               "0x119ed90 local direction", i);
    k.eq_u32(DirectionTag(local, front, back, limit), c.tag, "0x119ed90 tag", i);
    tags[c.tag]++;

    const float loc[3] = {val(r), val(r), val(r)};
    c.calls = 0;
    o_tag_local(c.proc, loc, front, back, limit);
    k.eq_u32(c.calls, 1, "0x119e950 tag writes", i);
    k.eq_u32(DirectionTag({loc[0], loc[1], loc[2]}, front, back, limit), c.tag, "0x119e950 tag", i);
    n_basis += basis;
    n_noxf += !basis && !hasXf;
  }
  for (auto& [t, m] : tags) std::fprintf(stderr, "tag %#010x %d\n", t, m);
  std::fprintf(stderr, "%d with a basis direction, %d without a transform\n", n_basis, n_noxf);
  return k.report();
}
