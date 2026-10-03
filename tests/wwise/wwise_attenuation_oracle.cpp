// Original 0x4db67e0 vs ray gain port: full ray bytes and shared curve cursors. Only object lookup, context
// refresh and modulation parameter lookup are hosted; curve evaluation and all native gain math run unchanged.
#include <array>
#include <bit>
#include <cstdio>
#include <cstring>
#include <memory>
#include <random>
#include <vector>

#include "msm2/wwise_attenuation.h"
#include "oracle.h"

#define MSABI __attribute__((ms_abi))
using namespace msm2::wwise;

namespace {
template <class T> void Put(void* p, size_t at, T v) { std::memcpy(static_cast<uint8_t*>(p) + at, &v, sizeof v); }
template <class T> T Get(const void* p, size_t at) { T v; std::memcpy(&v, static_cast<const uint8_t*>(p) + at, sizeof v); return v; }
std::array<uint8_t, 0x220> nativeAttenuation;
bool useDefaults;
struct Query { unsigned channel; uint32_t input; bool operator==(const Query&) const = default; };
struct Env : RayAttenuationEnv {
  std::array<bool, 4> found{};
  std::array<float, 4> db{};
  std::vector<Query> queries;
  bool Modulation(unsigned channel, float input, float& out) override {
    queries.push_back({channel, std::bit_cast<uint32_t>(input)});
    out = db[channel];
    return found[channel];
  }
} env;
MSABI void* ResolveAttenuation(void*) { return nativeAttenuation.data(); }
MSABI bool Defaults(void*) { return useDefaults; }
MSABI void Refresh(void*) {}
MSABI bool Modulation(void*, uint32_t type, uint32_t id, uint32_t accum, float input, float* out) {
  if (type != 0 || id < 100 || id >= 104 || accum != 1) std::abort();
  return env.Modulation(id - 100, input, *out);
}
struct NativeCurve {
  std::array<uint8_t, 24> table{};
  std::vector<uint8_t> points;
};
}  // namespace

int main() {
  ts::Oracle& o = ts::Oracle::get();
  o.exe.patch_jump(0x4d69ed0, (const void*)&ResolveAttenuation);
  o.exe.patch_jump(0x4d69170, (const void*)&Defaults);
  o.exe.patch_jump(0x4d6b1b0, (const void*)&Refresh);
  o.exe.patch_jump(0x4d77560, (const void*)&Modulation);
  const auto build = o.fn<MSABI void (*)(void*, const GraphPoint*, uint32_t, uint32_t)>(0x4cf39e0);
  const auto apply = o.fn<MSABI void (*)(void*, void*)>(0x4db67e0);
  std::array<uint8_t, 0x70> globalDefaults{};
  Put((void*)(o.exe.base + 0xc2e9c90), 0, globalDefaults.data());
  for (unsigned i = 0; i < 4; ++i) Put((void*)(o.exe.base + 0xc2ea1e0 + 4 * i), 0, 100u + i);
  Put((void*)(o.exe.base + 0xc2ea1f4), 0, 1u);
  std::mt19937_64 gen(3);
  const auto real = [&](float lo, float hi) { return std::uniform_real_distribution<float>(lo, hi)(gen); };
  size_t checks = 0, bad = 0;
  constexpr unsigned slots[] = {0, 1, 2, 7, 10, 13, 16};
  for (unsigned n = 0; n < 100000; ++n) {
    nativeAttenuation.fill(0);
    std::fill(nativeAttenuation.begin() + 0x1f8, nativeAttenuation.begin() + 0x20b, 0xff);
    globalDefaults.fill(0);
    std::array<uint8_t, 0x200> context{};
    std::array<NativeCurve, 10> native;
    std::array<std::unique_ptr<RayCurve>, 10> port;
    std::array<RayCurve*, 8> curvePtrs;
    for (unsigned j = 0; j < native.size(); ++j) {
      Curve c;
      c.scaling = gen() % 3 == 0 ? 4 : 0;
      float x = -1.0f;
      for (unsigned k = 0, end = 1 + gen() % 8; k < end; ++k) {
        c.points.push_back({x, c.scaling == 4 ? real(-80, 0) : real(0, 1), uint32_t(gen() % 10)});
        x += real(0.01f, 50);
      }
      port[j] = std::make_unique<RayCurve>(c);
      native[j].points.resize((c.points.size() + 2) * 20);
      Put(native[j].table.data(), 0, native[j].points.data());
      Put(native[j].table.data(), 8, uint32_t(c.points.size() + 2));
      build(native[j].table.data(), c.points.data(), uint32_t(c.points.size()), c.scaling);
      port[j]->segment = gen() % (c.points.size() + 1);
      Put(native[j].table.data(), 0x10, port[j]->segment);
      if (j < curvePtrs.size()) {
        curvePtrs[j] = port[j].get();
        std::memcpy(nativeAttenuation.data() + 0x30 + 24 * j, native[j].table.data(), 24);
      }
    }
    RayAttenuation c;
    c.configured = gen() & 1;
    c.obstructionEnabled = useDefaults = gen() & 1;
    c.curves = curvePtrs;
    c.coneEnabled = gen() & 1;
    c.coneInside = real(0, 1.5f);
    c.coneOutside = c.coneInside + real(0.01f, 1.5f);
    c.coneVolume = n % 10 == 0 ? 0 : real(-100, 10);
    Put(nativeAttenuation.data(), 0x18, c.coneInside);
    Put(nativeAttenuation.data(), 0x1c, c.coneOutside);
    nativeAttenuation[0x20b] = c.coneEnabled;
    context[0x18c] = c.configured ? 0x40 : 0;
    Put(context.data(), 0x180, c.coneVolume);
    Put(context.data(), 0x1c0, &env);
    for (unsigned role = 0; role < c.selectors.size(); ++role) {
      int index = int(gen() % 10) - 2;
      if (role < 3 && index == -2) index = -1;
      c.selectors[role] = int8_t(index);
      nativeAttenuation[0x1f8 + slots[role]] = uint8_t(index);
    }
    for (unsigned k = 0; k < 2; ++k) {
      bool present = gen() & 1;
      globalDefaults[k ? 3 : 0] = present;
      if (present) std::memcpy(globalDefaults.data() + (k ? 0x50 : 8), native[8 + k].table.data(), 24);
      if (k) c.defaultOcclusion = present ? port[9].get() : nullptr;
      else c.defaultObstruction = present ? port[8].get() : nullptr;
    }
    for (unsigned k = 0; k < 4; ++k) {
      c.modulated[k] = gen() & 1;
      context[0x1e8] |= uint8_t(c.modulated[k] << k);
      env.found[k] = gen() & 1;
      env.db[k] = n % 10 == 0 ? 0 : real(-100, 10);
    }
    std::vector<AttenuationRay> rays(1 + gen() % 8);
    for (AttenuationRay& r : rays) {
      for (uint8_t& v : r.geometry) v = uint8_t(gen());
      r.distance = real(0, 200);
      r.angle = n % 7 == 0 ? c.coneInside : n % 9 == 0 ? c.coneOutside : real(0, 3.2f);
      r.dry = real(0, 1); r.gameAux = real(0, 1); r.userAux = real(0, 1); r.cone = real(0, 1);
      r.occlusion = n % 10 == 0 ? 0 : real(0, 1);
      r.obstruction = n % 10 == 0 ? 0 : real(0, 1);
      r.occlusionAux = n % 10 == 0 ? 0 : real(0, 1);
      r.obstructionAux = n % 10 == 0 ? 0 : real(0, 1);
      r.gain = n % 10 == 0 ? 1 : real(0, 1);
    }
    auto expected = rays;
    std::array<uint8_t, 16> array{};
    Put(array.data(), 0, expected.data()); Put(array.data(), 8, uint32_t(expected.size()));
    env.queries.clear();
    apply(context.data(), array.data());
    const auto expectedQueries = env.queries;
    env.queries.clear();
    AttenuateRays(c, rays, env);
    bool same = std::memcmp(rays.data(), expected.data(), rays.size() * sizeof(AttenuationRay)) == 0;
    checks += rays.size() + 1;
    same &= expectedQueries == env.queries;
    for (unsigned k = 0; k < native.size(); ++k) {
      const uint8_t* table = k < 8 ? nativeAttenuation.data() + 0x30 + 24 * k
                                  : globalDefaults.data() + (k == 8 ? 8 : 0x50);
      if (Get<uint64_t>(table, 0)) { ++checks; same &= Get<uint32_t>(table, 0x10) == port[k]->segment; }
    }
    if (!same && ++bad <= 8) {
      std::printf("case %u config/default %d/%d: dry/aux port %a %a %a, exe %a %a %a; cone %a/%a\n", n,
                  c.configured, c.obstructionEnabled, rays[0].dry, rays[0].gameAux, rays[0].userAux,
                  expected[0].dry, expected[0].gameAux, expected[0].userAux, rays[0].cone, expected[0].cone);
      std::printf("  flags %x queries %zu/%zu inputs %g %g %g %g gain %g\n", context[0x1e8],
                  env.queries.size(), expectedQueries.size(), rays[0].occlusion, rays[0].occlusionAux,
                  rays[0].obstruction, rays[0].obstructionAux, rays[0].gain);
      for (unsigned k = 0; k < 4; ++k) std::printf("  modulation %u found %d db %g\n", k, env.found[k], env.db[k]);
    }
  }
  std::printf("wwise_attenuation_oracle: 100000 cases, %zu checks, %zu mismatches -> %s\n", checks, bad, bad ? "FAIL" : "PASS");
  return bad ? 1 : 0;
}
