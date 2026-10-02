// Oracle test of the wall probe's basis for WallRunSyncRelativeAnim and WallRunAnimEntry (wp::state_up and
// wp::set_wall): the wall state update 0xf56fe0 from Spider-Man2.exe with its engine calls patched to stubs, and the
// port, on random probes, actor matrices and component normals. Compares the probe's +0x50..+0x8c and the calls.
//   0x144db50 (the lane angle and +0x84 graph reads), HeroMacroState vf+0x60, Actor_FindComponent 0x29bd860 and
//   0x29bea20 (one component present: 0xb25f3c0, 0xb25d0a0 or none) and the component's vf20 stubbed
// Needs the game files. Usage: wallrun_basis_oracle <recordings dir> <test set file> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <span>
#include <vector>

#include "msm2/wallprobe.h"
#include "oracle.h"

using namespace msm2;
namespace wp = msm2::wallprobe;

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

float nan(Rng& r) { return FloatFromBits(0x7fc00000u | uint32_t(r.next() & 0x803fffffu)); }
float ext(Rng& r) {
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 1e-40f, 1e30f, -1e30f, INFINITY, -INFINITY};
  const uint64_t i = r.next() % 10;
  return i == 9 ? nan(r) : k[i];
}
Vec3 unit(Rng& r) { return Norm({r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)}); }
Vec3 ext3(Rng& r, Vec3 v) {
  if (r.chance(3)) return {ext(r), ext(r), ext(r)};
  if (r.chance(3)) (&v.x)[r.next() % 3] = ext(r);
  return v;
}

constexpr uint32_t kSyncRelative = 0xb25f3c0, kAnimEntry = 0xb25d0a0;
enum Call : uint32_t { kLane, kMacro, kVf20 };

struct Ctx {
  std::vector<uint32_t> log;
  const uint8_t* base = nullptr;
  alignas(16) uint8_t actor[0x90] = {}, cache[0xb0] = {}, macro[0x10] = {}, comp[0x300] = {};
  alignas(16) Mat4 m{};
  const void* macro_vt[0x20] = {};
  const void* comp_vt[0x20] = {};
  uint32_t cls = 0;
  bool active = false;
  float lane = 0.0f;
  uint32_t x84 = 0;
} c;

void need(bool ok) {
  if (!ok) std::abort();
}
template <class T>
void put(uint8_t* at, const T& v) {
  std::memcpy(at, &v, sizeof v);
}
void put_ptr(uint8_t* at, const void* p) { put(at, uint64_t(p)); }

MSABI void s_lane(const uint8_t* actor, uint32_t* x84, float* lane, uint32_t key, uint32_t key2) {
  need(actor == c.actor && key == 0x4453c00 && key2 == 0x73420c96);
  c.log.push_back(kLane);
  *x84 = c.x84;
  *lane = c.lane;
}
MSABI bool s_macro(const uint8_t* self, int bit) {
  need(self == c.macro && bit == 4);
  c.log.push_back(kMacro);
  return c.active;
}
void* s_comp(const uint8_t* cls) { return c.cls && cls == c.base + c.cls ? c.comp : nullptr; }
MSABI void* s_comp_860(const uint8_t* list, const uint8_t* cls) { return need(list == c.actor + 0x80), s_comp(cls); }
MSABI void* s_comp_a20(const uint8_t* list, const uint8_t* cls) { return need(list == c.actor + 0x58), s_comp(cls); }
MSABI void s_vf20(const uint8_t* self) {
  need(self == c.comp);
  c.log.push_back(kVf20);
}

std::span<const uint8_t> probe_bytes(const wp::WallContourProbe& p) {
  return {reinterpret_cast<const uint8_t*>(&p) + 0x50, 0x3c};
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 500000;
  ts::Checker k{"wallrun_basis_oracle"};
  Rng r(1);
  c.base = reinterpret_cast<const uint8_t*>(o.exe.base);

  const std::pair<uint32_t, const void*> patches[] = {
      {0x144db50, (const void*)&s_lane},
      {0x29bd860, (const void*)&s_comp_860},
      {0x29bea20, (const void*)&s_comp_a20},
  };
  for (auto [rva, fn] : patches) o.exe.patch_jump(rva, fn);
  const Mat4 ident = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
  // The identity 0x14a019980 is filled at game start.
  std::memcpy(&o.exe.ref<float>(0xa019980), &ident, sizeof ident);
  c.macro_vt[0x60 / 8] = (const void*)&s_macro;
  put_ptr(c.macro, c.macro_vt);
  put_ptr(c.cache + 0xa8, c.macro);
  c.comp_vt[0xa0 / 8] = (const void*)&s_vf20;
  put_ptr(c.comp, c.comp_vt);
  auto o_update = o.fn<MSABI void (*)(void*, float)>(0xf56fe0);

  int n_comp = 0, n_flat = 0, n_upright = 0;
  for (int i = 0; i < n; ++i) {
    static wp::WallContourProbe a, b;
    for (auto& v : reinterpret_cast<uint8_t(&)[sizeof a]>(a)) v = uint8_t(r.next());
    put_ptr(reinterpret_cast<uint8_t*>(&a) + 0x10, c.actor);
    a.cache = uint64_t(c.cache);
    // A probe as the last frame left it: the kept normal is the flat of the kept raw normal.
    {
      wp::WallBasis w{};
      w.active = true;
      w.up = ext3(r, unit(r));
      w.rawNormal = ext3(r, unit(r));
      wp::set_wall(a, w, 0.0333f);
    }
    b = a;

    c.active = r.chance(90);
    c.lane = r.chance(5) ? ext(r) : r.uni(-3.2f, 3.2f);
    c.x84 = uint32_t(r.next());
    c.cls = r.chance(45) ? kAnimEntry : r.chance(80) ? kSyncRelative : 0;
    put(c.actor + 0x88, uint16_t(r.chance(50) ? r.next() % 4 + 1 : 0));

    const Vec3 normal = ext3(r, r.chance(10) ? Vec3{r.uni(-1, 1), 0.0f, r.uni(-1, 1)} : unit(r));
    Vec3 fwd = ext3(r, unit(r));
    if (r.chance(15)) {
      // Forward along the wall normal, or one ulp off it: the projection left over is rounding.
      const Vec3 f = Norm(Vec3{normal.x, 0.0f, normal.z});
      const float s = r.chance(50) ? 1.0f : -1.0f;
      fwd = {s * f.x, 0.0f, s * f.z};
      if (r.chance(50)) {
        float& v = (&fwd.x)[r.next() % 3];
        v = std::nextafter(v, 2.0f);
      }
      ++n_flat;
    }
    if (r.chance(10)) {
      fwd = {0.0f, 1.0f, 0.0f};
      ++n_upright;
    }
    const bool has_m = r.chance(90);
    for (auto& row : c.m.r) row = {r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)};
    c.m.r[2] = {fwd.x, fwd.y, fwd.z, 0.0f};
    put_ptr(c.actor, has_m ? &c.m : nullptr);
    std::memset(c.comp + 8, 0, sizeof c.comp - 8);
    std::memcpy(c.comp + (c.cls == kAnimEntry ? 0x1bc : 0x230), &normal, sizeof normal);

    c.log.clear();
    o_update(&a, 0.0333f);
    const std::vector<uint32_t> want = c.log;

    // The port: what HostWallRun's probeFrame gives set_wall, and the calls 0xf56fe0 makes.
    std::vector<uint32_t> got = {kLane, kMacro};
    wp::WallBasis w{};
    w.active = c.active;
    w.laneAngle = c.lane;
    w.x84 = c.x84;
    w.up = {0.0f, 1.0f, 0.0f};
    w.rawNormal = b.rawNormal;
    if (c.active && c.cls) {
      got.push_back(kVf20);
      w.rawNormal = normal;
      w.up = wp::state_up(has_m ? fwd : Vec3{0.0f, 0.0f, 1.0f}, normal);
      ++n_comp;
    }
    wp::set_wall(b, w, 0.0333f);

    k.eq_bytes(probe_bytes(b), probe_bytes(a), "0xf56fe0 probe +0x50..+0x8c", i);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(got.data()), got.size() * 4},
               {reinterpret_cast<const uint8_t*>(want.data()), want.size() * 4}, "0xf56fe0 calls", i);
  }
  std::fprintf(stderr, "%d cases: %d with a component, %d forward along the normal, %d upright forward\n", n, n_comp,
               n_flat, n_upright);
  return k.report();
}
