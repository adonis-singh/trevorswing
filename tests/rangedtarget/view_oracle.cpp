// Oracle test of port/rangedtarget/view.cpp: stage 4 0x10e5140 (the camera view), the closest-approach function 0x30d4650 and the normalise-with-length 0x55a600 from
// Spider-Man2.exe next to the port. The whole stage runs for real in the original except the two name lookups under 0x348a6b0 (0x1429e1050 / 0x1429de7d0), which are logging
// stubs whose answers depend on the case seed and the name. The stage is also run twice in a quarter of the cases (the second time on the first one's output) so that
// the 0.001 dead zones of the smoothed view basis are reached. Compared: the whole processor image and the call logs; the two helpers on random vectors.
// Usage: rangedtarget_view_oracle [cases] [seed]
#include "scene.h"

using namespace rtest;
using namespace msm2;

namespace {
alignas(16) uint8_t g_camera[0x440], g_cache[0x300], g_holder[0x100], g_source[0x100];
uint64_t g_seed;
Log g_log[2];

uint64_t Mix(uint64_t x) {
  x += 0x9e3779b97f4a7c15ull;
  x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ull;
  x = (x ^ (x >> 27)) * 0x94d049bb133111ebull;
  return x ^ (x >> 31);
}
float ValueOf(uint32_t hash) {
  Rng r(Mix(g_seed ^ hash));
  return r.chance(15) ? 0.0f : r.f(-1, 1, 4);
}
bool Found(uint32_t hash) { return Mix(g_seed ^ hash ^ 0x55) % 5 != 0; }

MSABI const uint8_t* s_lookup(const uint8_t* source, const uint8_t* query) {
  const uint32_t hash = get<uint32_t>(query + 0x14);
  g_log[0].put(uint32_t(1)), g_log[0].put(hash), g_log[0].put(uint64_t(source == g_source));
  return Found(hash) ? reinterpret_cast<const uint8_t*>(uintptr_t(0x100000) + hash) : nullptr;
}
MSABI float s_value(const uint8_t* source, const uint8_t* entry) {
  const uint32_t hash = uint32_t(uintptr_t(entry) - 0x100000);
  g_log[0].put(uint32_t(2)), g_log[0].put(hash), g_log[0].put(uint64_t(source == g_source));
  return ValueOf(hash);
}

struct ViewEngine : rt::Engine {
  float NamedFloat(uint64_t holder, uint32_t hash) override {
    const uint8_t* source = reinterpret_cast<const uint8_t*>(get<uint64_t>(reinterpret_cast<const uint8_t*>(holder) + 0x50));
    if (!source) return 0.0f;
    g_log[1].put(uint32_t(1)), g_log[1].put(hash), g_log[1].put(uint64_t(source == g_source));
    if (!Found(hash)) return 0.0f;
    g_log[1].put(uint32_t(2)), g_log[1].put(hash), g_log[1].put(uint64_t(source == g_source));
    return ValueOf(hash);
  }
};

void RandomCamera(Rng& r) {
  for (size_t b = 0; b < sizeof g_camera; b += 8) put<uint64_t>(g_camera + b, r.next());
  if (r.chance(75)) {  // a believable perspective (as in the screen oracle) with a believable inverse block
    for (size_t o = 0x100; o < 0x140; o += 4) put<float>(g_camera, 0.0f), put<float>(g_camera + o, 0.0f);
    put<float>(g_camera + 0x100, r.f(0.3f, 1.2f)), put<float>(g_camera + 0x114, r.f(0.3f, 1.2f));
    put<float>(g_camera + 0x12c, r.f(0.5f, 1.5f)), put<float>(g_camera + 0x13c, r.f(0.5f, 6));
    put<float>(g_camera + 0x128, r.f(0.5f, 1.5f)), put<float>(g_camera + 0x138, r.f(-1, 1));
    for (size_t o : {0x210, 0x214, 0x218, 0x220, 0x224, 0x228, 0x230, 0x234, 0x238}) put<float>(g_camera + o, r.f(-2, 2));
  } else {
    for (size_t o = 0x100; o < 0x140; o += 4) put<float>(g_camera + o, r.f(-1, 1));
    for (size_t o = 0x210; o < 0x240; o += 4) put<float>(g_camera + o, r.f(-2, 2, 6));
  }
}
Vec3 Unit(Rng& r) {
  Vec3 v = {r.f(-1, 1), r.f(-1, 1), r.f(-1, 1)};
  const float l = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
  return l > 0.001f ? Vec3{v.x / l, v.y / l, v.z / l} : Vec3{0, 0, 1};
}
}  // namespace

int main(int argc, char** argv) {
  const long n = argc > 1 ? std::atol(argv[1]) : 1000000;
  Rng r(argc > 2 ? std::strtoull(argv[2], nullptr, 0) : 1);
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const std::pair<uint32_t, uint32_t> constants[] = {{0x52fcc00, 0x3a83126f}, {0x52f82c8, 0x42c80000}, {0x531efac, 0x3eb33333}, {0x542e1c0, 0x3f8557c8}, {0x542e1b8, 0x3f22e8ba},
                                                      {0x837ad4c, 0x24e69595}, {0x52f7de8, 0x3dcccccd}, {0x52f5cb8, 0x3f800000}};
  const uint8_t* image = reinterpret_cast<const uint8_t*>(o.exe.base);
  for (auto [rva, bits] : constants)
    if (get<uint32_t>(image + rva) != bits) {
      std::fprintf(stderr, "constant at 0x%x is %08x, not %08x\n", rva, get<uint32_t>(image + rva), bits);
      return 2;
    }
  o.exe.patch_jump(0x29e1050, (const void*)&s_lookup);
  o.exe.patch_jump(0x29de7d0, (const void*)&s_value);
  const auto original = o.fn<MSABI void (*)(uint8_t*)>(0x10e5140);
  const auto closest = o.fn<MSABI float (*)(Vec3*, const Vec3*, const Vec3*, const Vec3*, const Vec3*)>(0x30d4650);
  const auto normLen = o.fn<MSABI Vec3* (*)(Vec3*, const Vec3*, float*)>(0x55a600);
  ViewEngine engine;
  Scene& scene = *new Scene;
  Tally t{"stage 4 view 0x10e5140"};
  Tally helpers{"helpers 0x30d4650 / 0x55a600"};
  long heavy = 0, nullCamera = 0, steady = 0;
  for (long i = 0; i < n; ++i) {
    scene.Randomize(r, 4);
    uint8_t* p = scene.proc[0];
    g_seed = r.next();
    RandomCamera(r);
    put64(p + 0x9eb8, r.chance(92) ? g_camera : nullptr);
    nullCamera += get<uint64_t>(p + 0x9eb8) == 0;
    for (size_t b = 0; b < sizeof g_cache; b += 8) put<uint64_t>(g_cache + b, r.next());
    put64(g_cache + 0x70, g_holder);
    put64(g_holder + 0x50, r.chance(85) ? g_source : nullptr);
    put64(p + 0x48, g_cache);
    uint8_t* sel = scene.cfg;
    put<float>(sel + 0xcc, r.chance(10) ? 0.0f : r.f(0, 0.8f, 6)), put<float>(sel + 0xd0, r.chance(15) ? 0.0f : r.f(0, 1.5f, 6));
    const Vec3 fwd = Unit(r), cam = {r.f(-10, 10), r.f(-5, 5), r.f(-10, 10)};
    put<Vec3>(p + 0x9f20, fwd), put<Vec3>(p + 0x9f30, cam);
    if (r.chance(10)) put<Vec3>(p + 0x9f20, {r.f(-1, 1, 20), r.f(-1, 1, 20), r.f(-1, 1, 20)});
    const Vec3 xz = Unit(r);
    put<Vec3>(p + 0x9f54, {xz.x, 0.0f, xz.z});
    put<Quat>(p + 0x9f40, {r.f(-1, 1), r.f(-1, 1), r.f(-1, 1), r.f(-1, 1)});
    // the points ahead of the camera / hero (stage 1's +0x9f70, +0x9f7c) a few metres along the forward
    const float ahead = r.f(0.5f, 8);
    put<Vec3>(p + 0x9f70, {cam.x + fwd.x * ahead + r.f(-1, 1), cam.y + fwd.y * ahead + r.f(-1, 1), cam.z + fwd.z * ahead + r.f(-1, 1)});
    put<Vec3>(p + 0x9f7c, {cam.x + fwd.x * ahead + r.f(-1, 1), cam.y + fwd.y * ahead + r.f(-1, 1), cam.z + fwd.z * ahead + r.f(-1, 1)});
    put<Vec3>(p + 0x9ed0, Unit(r));
    p[0x9fd8] = uint8_t(r.chance(20) ? r.next() : r.next() & ~1);
    put<float>(p + 0xa0b4, r.chance(30) ? 0.0f : r.f(0, 1.5f));
    if (r.chance(25)) {  // steady state: run once so that the smoothing fields hold this frame's values
      std::memcpy(scene.proc[1], p, rt::kProcessorSize);
      g_log[0].clear();
      original(p);
      ++steady;
    }
    std::memcpy(scene.proc[1], p, rt::kProcessorSize);
    g_log[0].clear(), g_log[1].clear();
    original(scene.proc[0]);
    rt::ViewStage(scene.proc[1], engine);
    ++t.cases, t.checks += 2;
    heavy += std::memcmp(scene.proc[0] + 0xa0c4, scene.proc[0] + 0x9f20, 12) != 0;
    if (std::memcmp(scene.proc[0], scene.proc[1], rt::kProcessorSize) || g_log[0].v != g_log[1].v) {
      ++t.bad;
      if (t.shown++ < 4) {
        std::fprintf(stderr, "case %ld\n", i);
        int budget = 12;
        DiffReport("proc", scene.proc[0], scene.proc[1], rt::kProcessorSize, &budget);
        if (g_log[0].v != g_log[1].v) std::fprintf(stderr, "  call logs differ (%zu vs %zu bytes)\n", g_log[0].v.size(), g_log[1].v.size());
      }
    }
    // the helpers, one random call each
    {
      Vec3 p0 = {r.f(-8, 8, 6), r.f(-8, 8, 6), r.f(-8, 8, 6)}, p1 = {r.f(-8, 8, 6), r.f(-8, 8, 6), r.f(-8, 8, 6)}, q = {r.f(-8, 8, 6), r.f(-8, 8, 6), r.f(-8, 8, 6)};
      const Vec3 d = r.chance(10) ? Vec3{r.f(-1, 1, 20), r.f(-1, 1, 20), r.f(-1, 1, 20)} : Unit(r);
      if (r.chance(10)) p1 = p0;
      Vec3 wantPoint = {-7, -7, -7}, gotPoint = {-7, -7, -7};
      const float wantT = closest(&wantPoint, &p0, &p1, &q, &d), gotT = rt::ClosestOnSegment(&gotPoint, p0, p1, q, d);
      Vec3 v = {r.f(-4, 4, 15), r.f(-4, 4, 15), r.f(-4, 4, 15)};
      Vec3 wantUnit = {-7, -7, -7};
      float wantLen = -7, gotLen = -7;
      normLen(&wantUnit, &v, &wantLen);
      const Vec3 gotUnit = rt::NormalizeLength(v, &gotLen);
      ++helpers.cases, helpers.checks += 4;
      if (std::memcmp(&wantPoint, &gotPoint, 12) || std::memcmp(&wantT, &gotT, 4) || std::memcmp(&wantUnit, &gotUnit, 12) || std::memcmp(&wantLen, &gotLen, 4)) {
        ++helpers.bad;
        if (helpers.shown++ < 4) std::fprintf(stderr, "helper case %ld: closest t %g vs %g, norm len %g vs %g\n", i, wantT, gotT, wantLen, gotLen);
      }
    }
  }
  t.report();
  helpers.report();
  std::printf("  %ld cases with a look-through direction that differs from the forward, %ld null cameras, %ld steady-state reruns\n", heavy, nullCamera, steady);
  return t.bad + helpers.bad ? 1 : 0;
}
