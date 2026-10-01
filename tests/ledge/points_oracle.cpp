// Oracle test of Curve::SetFromPoints on a curve transform (port/ledge/build.cpp InitFromPoints) against the
// original 0x29e86d0 in Spider-Man2.exe, the camera curve ScaledAnimToLedge's vf19 builds: 3 and 4 points in
// vf19's shapes (start, a point past the ledge at the start height, the same point raised, the target) and
// random ones with repeats, zeros and extremes. The allocator 0x312bd60 / 0x312c2f0 is stubbed with an arena.
// Compares the transform header, the curve's scalars, its points, the spline header, coefficients, segment
// lengths and arc-length samples byte for byte.
// Needs the game files. Usage: ledge_points_oracle <recordings> <test set> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/ledge.h"
#include "oracle.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::ledge;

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
float ext(Rng& r) {
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 1e-4f, 1e30f, -1e30f, INFINITY, -INFINITY, NAN};
  return k[r.next() % 10];
}
float pick(Rng& r, float lo, float hi) { return r.chance(1) ? ext(r) : r.uni(lo, hi); }

alignas(16) uint8_t g_arena[1 << 16];
size_t g_used;
MSABI void* s_alloc(void*, uint64_t size, const char*, int) {
  void* p = g_arena + g_used;
  g_used = (g_used + size + 15) & ~size_t(15);
  if (g_used > sizeof g_arena) __builtin_trap();
  std::memset(p, 0xcd, size);
  return p;
}
MSABI void s_free(void*, void*) {}

template <class T>
std::span<const uint8_t> bytes(const T* p, size_t n) {
  return {reinterpret_cast<const uint8_t*>(p), sizeof(T) * n};
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) return 2;
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int cases = argc > 3 ? std::atoi(argv[3]) : 200000;
  ts::Checker k{"ledge_points_oracle"};
  Rng r(1);

  o.exe.patch_jump(0x312bd60, (const void*)&s_alloc);
  o.exe.patch_jump(0x312c2f0, (const void*)&s_free);
  float& clock = o.exe.ref<float>(0xc10e6f4);
  auto o_build = o.fn<MSABI void (*)(void*, const Vec3*, int, int, const char*)>(0x29e86d0);
  const char* name = "void __cdecl Hero::HeroStateScaledAnimToLedgeLocal::UpdateCameraMotion(float)";

  int n4 = 0, nshape = 0;
  for (int i = 0; i < cases; ++i) {
    const int n = r.chance(50) ? 4 : 3;
    n4 += n == 4;
    Vec3 p[4];
    if (r.chance(60)) {
      // vf19: s, (x, s.y, z), (x, y, z), target (the three-point curve drops the second point).
      nshape++;
      const Vec3 s{pick(r, -3000, 3000), pick(r, -50, 300), pick(r, -3000, 3000)};
      const Vec3 e{s.x + pick(r, -3, 3), s.y + pick(r, 0, 6), s.z + pick(r, -3, 3)};
      const Vec3 t{e.x + pick(r, -1, 1), r.chance(10) ? e.y : e.y + pick(r, 0, 2), e.z + pick(r, -1, 1)};
      const Vec3 four[4] = {s, {e.x, s.y, e.z}, e, t};
      const Vec3 three[3] = {s, e, t};
      std::memcpy(p, n == 4 ? four : three, n * sizeof(Vec3));
    } else {
      for (int j = 0; j < n; ++j) {
        p[j] = r.chance(15) && j ? p[r.next() % j] : Vec3{pick(r, -50, 50), pick(r, -50, 50), pick(r, -50, 50)};
      }
    }
    clock = pick(r, 0, 1e4);

    alignas(16) CurveXform ox;
    std::memset(&ox, 0, sizeof ox);
    g_used = 0;
    o_build(&ox, p, n, 0, name);

    CurveObject po;
    po.x.curve.f28 = ox.curve.f28;
    po.x.curve.length = ox.curve.length;
    InitFromPoints(po, p, n, clock);
    const CurveXform& px = po.x;

    k.eq_bytes(bytes(reinterpret_cast<const uint8_t*>(&px), 0x80), bytes(reinterpret_cast<const uint8_t*>(&ox), 0x80),
               "header", i);
    const Curve &pc = px.curve, &oc = ox.curve;
    k.eq_bytes(bytes(reinterpret_cast<const uint8_t*>(&pc) + 0x28, 0x18),
               bytes(reinterpret_cast<const uint8_t*>(&oc) + 0x28, 0x18), "curve scalars", i);
    k.eq_bytes(bytes(pc.pts, n), bytes(oc.pts, n), "points", i);
    k.eq_u32(pc.up != nullptr, oc.up != nullptr, "up", i);
    const Spline &ps = *pc.spline, &os = *oc.spline;
    k.eq_bytes(bytes(reinterpret_cast<const uint8_t*>(&ps) + 0x20, 8),
               bytes(reinterpret_cast<const uint8_t*>(&os) + 0x20, 8), "spline header", i);
    k.eq_u32(ps.up != nullptr, os.up != nullptr, "spline up", i);
    k.eq_bytes(bytes(ps.coef, 4 * n), bytes(os.coef, 4 * n), "coefficients", i);
    k.eq_bytes(bytes(ps.seg, 2 * n), bytes(os.seg, 2 * n), "segment lengths", i);
    if (pc.nsamples == oc.nsamples) k.eq_bytes(bytes(pc.samples, pc.nsamples), bytes(oc.samples, oc.nsamples), "samples", i);
  }
  std::fprintf(stderr, "%d cases: %d with 4 points, %d in vf19's shapes\n", cases, n4, nshape);
  return k.report();
}
