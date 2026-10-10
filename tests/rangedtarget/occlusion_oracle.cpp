// Oracle test of port/rangedtarget/occlusion.cpp: the original HeroRangedTargetProcessor occlusion pass 0x10e5eb0 from
// Spider-Man2.exe next to the port, on random candidate lists, query points and occlusion configs. The handle lookups
// 0x28a8970 / 0x29bd7b0, the component flag test 0xf6cb90 and the actor position 0x378800 are logging stubs over fake
// actors and components; the port's Engine answers from the same objects. Compared: the whole 0x10040-byte image and the
// call logs. Usage: rangedtarget_occlusion_oracle [cases] [seed]
#include "rt_oracle.h"

using namespace rtest;
using namespace msm2;

namespace {

constexpr int kN = 8;
enum Call : uint32_t { kActor = 1, kComp, kFlags, kPos };

struct Fakes {
  alignas(16) uint8_t xf[kN][0x40];
  alignas(16) uint8_t actor[kN][0x10];
  alignas(16) uint8_t comp[kN][0xa0];
  int actorOf[16], compOf[16];
  Log log[2];
} g;
alignas(16) uint8_t g_cfg[0x8c8];

int actorIndex(const void* a) {
  for (int i = 0; i < kN; ++i)
    if (a == g.actor[i]) return i;
  std::abort();
}
int compIndex(const void* c) {
  for (int i = 0; i < kN; ++i)
    if (c == g.comp[i]) return i;
  std::abort();
}

MSABI void* s_actor(const uint32_t* h) {
  g.log[0].put(uint32_t(kActor)), g.log[0].put(*h);
  const int i = g.actorOf[*h & 15];
  return i ? g.actor[i - 1] : nullptr;
}
MSABI void* s_comp(const uint32_t* h) {
  g.log[0].put(uint32_t(kComp)), g.log[0].put(*h);
  const int i = g.compOf[*h & 15];
  return i ? g.comp[i - 1] : nullptr;
}
MSABI bool s_flags(void* c, uint32_t mask) {
  g.log[0].put(uint32_t(kFlags)), g.log[0].put(uint32_t(compIndex(c))), g.log[0].put(mask);
  return get<uint32_t>(static_cast<uint8_t*>(c) + 0x98) & mask;
}
MSABI float* s_pos(void* a) {
  g.log[0].put(uint32_t(kPos)), g.log[0].put(uint32_t(actorIndex(a)));
  return reinterpret_cast<float*>(g.xf[actorIndex(a)] + 0x30);
}

struct PortEngine : rt::Engine {
  uint64_t ActorFromHandle(uint32_t h) override {
    g.log[1].put(uint32_t(kActor)), g.log[1].put(h);
    const int i = g.actorOf[h & 15];
    return i ? uint64_t(g.actor[i - 1]) : 0;
  }
  uint64_t ComponentFromHandle(uint32_t h) override {
    g.log[1].put(uint32_t(kComp)), g.log[1].put(h);
    const int i = g.compOf[h & 15];
    return i ? uint64_t(g.comp[i - 1]) : 0;
  }
  bool ComponentFlags(uint64_t c, uint32_t mask) override {
    g.log[1].put(uint32_t(kFlags)), g.log[1].put(uint32_t(compIndex(reinterpret_cast<void*>(c)))), g.log[1].put(mask);
    return get<uint32_t>(reinterpret_cast<uint8_t*>(c) + 0x98) & mask;
  }
  Vec3 ActorPosition(uint64_t a) override {
    g.log[1].put(uint32_t(kPos)), g.log[1].put(uint32_t(actorIndex(reinterpret_cast<void*>(a))));
    return get<Vec3>(g.xf[actorIndex(reinterpret_cast<void*>(a))] + 0x30);
  }
  float ComponentRadius(uint64_t c) override { return get<float>(reinterpret_cast<uint8_t*>(c) + 0x78); }
};

uint16_t RandomMask(Rng& r) {
  switch (r.u(5)) {
    case 0: return uint16_t(r.next() & 0x1106);
    case 1: return uint16_t(r.next() & 0xc88);
    case 2: return uint16_t(r.next());
    case 3: return 0;
    default: return uint16_t(r.next() & 0x1106) | uint16_t(r.next() & 0xc88);
  }
}

bool g_axis;  // actors and queries on the hero's x axis: exact directions, so a lateral offset of exactly zero

void RandomWorld(Rng& r) {
  g_axis = r.chance(8);
  for (int i = 0; i < kN; ++i) {
    std::memset(g.xf[i], 0, sizeof g.xf[i]);
    put<float>(g.xf[i] + 0x30, r.f(-8, 8));
    put<float>(g.xf[i] + 0x34, r.f(-3, 3));
    put<float>(g.xf[i] + 0x38, r.f(-8, 8));
    if (g_axis) {
      static const float k[] = {2, 4, 8, -2, -4, -8, 1, 16};
      put<float>(g.xf[i] + 0x30, k[r.u(8)]);
      put<float>(g.xf[i] + 0x34, r.chance(70) ? 0.0f : r.chance(50) ? 2.0f : -4.0f);
      put<float>(g.xf[i] + 0x38, r.chance(85) ? 0.0f : 2.0f);
    }
    put64(g.actor[i], g.xf[i]);
    put<uint32_t>(g.comp[i] + 0x98, r.chance(50) ? 0 : uint32_t(r.next()));
    if (r.chance(40)) put<uint32_t>(g.comp[i] + 0x98, r.chance(50) ? 0x1000 : 0x8000);
    put<float>(g.comp[i] + 0x78, r.f(0.1f, 2.0f));
  }
  for (int h = 0; h < 16; ++h) {
    g.actorOf[h] = h == 0 ? 0 : (r.chance(80) ? 1 + int(r.u(kN)) : 0);
    g.compOf[h] = h == 0 ? 0 : (r.chance(60) ? 1 + int(r.u(kN)) : 0);
  }
}

void RandomConfig(Rng& r) {
  put<float>(g_cfg + 0x104, r.f(0.5f, 6));
  put<float>(g_cfg + 0x108, r.f(0, 3));
  put<float>(g_cfg + 0x560, r.f(0.3f, 1.5f));
  put<float>(g_cfg + 0x564, r.f(0.3f, 1.5f));
  put<float>(g_cfg + 0x568, r.f(0.1f, 1.2f));
  put<float>(g_cfg + 0x56c, r.f(0.1f, 1.2f));
  put<float>(g_cfg + 0x570, r.f(0, 3));
  const float near = r.f(1, 12);
  put<float>(g_cfg + 0x574, near);
  put<float>(g_cfg + 0x578, r.chance(10) ? near : r.chance(5) ? near + 0.0001f : r.f(1, 30));
  put<float>(g_cfg + 0x57c, r.f(0.5f, 4));
  put<float>(g_cfg + 0x580, r.chance(10) ? get<float>(g_cfg + 0x57c) : r.f(0.5f, 4));
  put<float>(g_cfg + 0x584, r.f(0.3f, 1.2f));
}

void RandomImage(Rng& r, uint8_t* p) {
  put64(p + rt::off::kSelection, g_cfg);
  const int shape = r.u(100);
  const uint8_t count = shape < 70 ? uint8_t(r.u(11)) : shape < 97 ? uint8_t(r.u(0x81)) : uint8_t(0x80 + r.u(0x80));
  p[rt::off::kCandidateCount] = count;
  const bool near = r.chance(50);
  for (int i = 0; i < 0x80; ++i) {
    uint8_t* c = p + rt::off::kCandidates + size_t(i) * rt::kCandidateStride;
    put<uint16_t>(c + 0x2a, RandomMask(r));
    put<uint32_t>(c + 0x30, r.chance(30) ? uint32_t(r.next()) | 0x20000000u : uint32_t(r.next()) & ~0x20000000u);
    put<uint32_t>(c + 0x18, r.u(16));
    put<uint32_t>(c + 0x1c, r.u(16));
    put<uint32_t>(c + 0x24, r.u(near ? 6 : 16));
  }
  put<float>(p + rt::off::kHeroPosition, r.f(-2, 2));
  put<float>(p + rt::off::kHeroPosition + 4, r.f(-1, 1));
  put<float>(p + rt::off::kHeroPosition + 8, r.f(-2, 2));
  if (g_axis) {
    put<float>(p + rt::off::kHeroPosition, 0.0f);
    put<float>(p + rt::off::kHeroPosition + 4, 0.0f);
    put<float>(p + rt::off::kHeroPosition + 8, 0.0f);
  }
  const uint8_t nq = r.chance(70) ? uint8_t(r.u(8)) : uint8_t(r.u(40));
  p[rt::off::kQueryCount] = nq;
  for (int j = 0; j < 0x100 && j < nq; ++j) {
    uint8_t* q = p + rt::off::kQueries + size_t(j) * rt::kQueryStride;
    q[1] = uint8_t(count && r.chance(90) ? r.u(count > 0x80 ? 0x80 : count) : r.u(0x80));
    if (g_axis) {
      static const float k[] = {1, 2, 4, 8, 16, 32, -2, -8};
      put<float>(q + 8, k[r.u(8)]);
      put<float>(q + 0xc, 0.0f);
      put<float>(q + 0x10, 0.0f);
    } else if (r.chance(70)) {  // a point on the far side of some actor, where its cone is
      const uint8_t* ap = g.xf[r.u(kN)] + 0x30;
      const float k = r.uni(0.5f, 3.0f);
      for (int c = 0; c < 3; ++c) {
        const float h = get<float>(p + rt::off::kHeroPosition + 4 * c);
        put<float>(q + 8 + 4 * c, r.f(-0.4f, 0.4f, 2) + h + (get<float>(ap + 4 * c) - h) * k);
      }
    } else {
      put<float>(q + 8, r.f(-10, 10));
      put<float>(q + 0xc, r.f(-4, 4));
      put<float>(q + 0x10, r.f(-10, 10));
    }
  }
}

}  // namespace

int main(int argc, char** argv) {
  const long n = argc > 1 ? std::atol(argv[1]) : 1000000;
  Rng r(argc > 2 ? std::strtoull(argv[2], nullptr, 0) : 1);
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  o.exe.set_import("vcruntime140.dll!memset", reinterpret_cast<void*>(o.ucrt.export_va("memset")));
  o.exe.patch_jump(0x28a8970, (const void*)&s_actor);
  o.exe.patch_jump(0x29bd7b0, (const void*)&s_comp);
  o.exe.patch_jump(0xf6cb90, (const void*)&s_flags);
  o.exe.patch_jump(0x378800, (const void*)&s_pos);
  const auto original = o.fn<MSABI void (*)(void*)>(0x10e5eb0);
  PortEngine engine;
  alignas(16) static uint8_t base[rt::kProcessorSize], a[rt::kProcessorSize], b[rt::kProcessorSize];
  for (size_t i = 0; i < sizeof base; i += 8) put<uint64_t>(base + i, r.next());
  Tally t{"rangedtarget_occlusion_oracle"};
  long withOccluders = 0, withAmounts = 0;
  for (long i = 0; i < n; ++i) {
    RandomWorld(r);
    RandomConfig(r);
    std::memcpy(a, base, sizeof a);
    RandomImage(r, a);
    std::memcpy(b, a, sizeof b);
    g.log[0].clear(), g.log[1].clear();
    original(a);
    rt::Occlusion(b, engine);
    ++t.cases;
    t.checks += 2;
    const bool imageBad = std::memcmp(a, b, sizeof a) != 0, logBad = g.log[0].v != g.log[1].v;
    withOccluders += a[rt::off::kOccluderCount] > 0;
    for (int k = 0; k < 0x80 * 2; ++k)
      if (get<float>(a + rt::off::kOcclusionAmounts + 4 * k) != 0.0f) {
        ++withAmounts;
        break;
      }
    if (imageBad || logBad) {
      ++t.bad;
      if (t.shown++ < 6) {
        std::fprintf(stderr, "case %ld:%s%s\n", i, imageBad ? " image" : "", logBad ? " log" : "");
        int budget = 6;
        DiffReport("image", a, b, sizeof a, &budget);
        if (logBad) std::fprintf(stderr, "  log sizes orig %zu port %zu\n", g.log[0].v.size(), g.log[1].v.size());
      }
    }
  }
  t.report();
  std::printf("  %ld cases with occluders, %ld with a nonzero occlusion amount\n", withOccluders, withAmounts);
  return t.bad ? 1 : 0;
}
