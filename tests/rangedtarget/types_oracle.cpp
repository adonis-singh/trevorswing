// Oracle test of port/rangedtarget/types.cpp: the original candidate type mask 0x10dd420 from Spider-Man2.exe next to the port,
// on random TargetData bits, processor flag bytes, candidate records (component handles) and actors with the components it asks
// for. The handle lookup 0x29bd7b0 and the two component lookups 0x29bea20 / 0x29bd860 are logging stubs; the gate tests 0x6e82d0
// and 0x69a2d0 and the modifier pointer chain read the fake components' memory in both. Compared: the returned mask and the logs.
// Usage: rangedtarget_types_oracle [cases] [seed]
#include "rt_oracle.h"

using namespace rtest;
using namespace msm2;

namespace {

constexpr int kN = 4, kClasses = 3;
constexpr uint32_t kClassRva[kClasses] = {0xadf8f90, 0xae9aca0, 0xadf08f0};
enum Call : uint32_t { kHandle = 1, kFind };

struct Fakes {
  alignas(16) uint8_t actor[kN][0x100];
  alignas(16) uint8_t comp[kN][kClasses][0x340];
  alignas(16) uint8_t chain1[kN][0x40], chain2[kN][0x40], react[kN][0x100];
  bool has[kN][kClasses];
  int handleComp[8];  // handle -> actor * kClasses + class + 1, 0 none
  Log log[2];
} g;
alignas(16) uint8_t g_proc[2][rt::kProcessorSize];
alignas(16) uint8_t g_cand[2][0x40];

int ClassIndex(const void* cls) {
  const uint32_t rva = uint32_t(uint64_t(cls) - ts::Oracle::get().exe.base);
  for (int i = 0; i < kClasses; ++i)
    if (kClassRva[i] == rva) return i;
  std::abort();
}
int ActorIndex(const uint8_t* a) {
  for (int i = 0; i < kN; ++i)
    if (a == g.actor[i]) return i;
  std::abort();
}
uint8_t* Comp(int actor, int cls) { return g.has[actor][cls] ? g.comp[actor][cls] : nullptr; }

MSABI void* s_handle(const uint32_t* h) {
  g.log[0].put(uint32_t(kHandle)), g.log[0].put(*h);
  const int v = g.handleComp[*h & 7];
  return v ? g.comp[(v - 1) / kClasses][(v - 1) % kClasses] : nullptr;
}
void* Find(const uint8_t* actor, const void* cls) {
  const int a = ActorIndex(actor), c = ClassIndex(cls);
  g.log[0].put(uint32_t(kFind)), g.log[0].put(uint32_t(a)), g.log[0].put(uint32_t(c));
  return Comp(a, c);
}
MSABI void* s_findSlow(uint8_t* p, const void* cls) { return Find(p - 0x58, cls); }
MSABI void* s_findFast(uint8_t* p, const void* cls) { return Find(p - 0x80, cls); }

struct PortEngine : rt::Engine {
  uint64_t ComponentFromHandle(uint32_t h) override {
    g.log[1].put(uint32_t(kHandle)), g.log[1].put(h);
    const int v = g.handleComp[h & 7];
    return v ? uint64_t(g.comp[(v - 1) / kClasses][(v - 1) % kClasses]) : 0;
  }
  uint64_t FindComponent(uint64_t actor, uint32_t cls) override {
    int c = -1;
    for (int i = 0; i < kClasses; ++i)
      if (kClassRva[i] == cls) c = i;
    const int a = ActorIndex(reinterpret_cast<const uint8_t*>(actor));
    g.log[1].put(uint32_t(kFind)), g.log[1].put(uint32_t(a)), g.log[1].put(uint32_t(c));
    return uint64_t(Comp(a, c));
  }
  bool InvestigateGate(uint64_t c) override { return get<uint32_t>(reinterpret_cast<uint8_t*>(c) + 0x68) & 1; }
  bool RangedModifierEnabled(uint64_t c) override {
    const uint8_t* comp = reinterpret_cast<uint8_t*>(c);
    const uint64_t p = get<uint64_t>(comp + 8) & ~uint64_t(1);
    return get<uint8_t>(reinterpret_cast<const uint8_t*>(get<uint64_t>(reinterpret_cast<const uint8_t*>(p) + 0x10)) + 0x18) != 0;
  }
  bool HitReactAccepts(uint64_t c) override {
    const uint8_t* react = reinterpret_cast<const uint8_t*>(get<uint64_t>(reinterpret_cast<uint8_t*>(c) + 0x310));
    return react && react[0x95];
  }
};

void RandomWorld(Rng& r) {
  for (int a = 0; a < kN; ++a) {
    std::memset(g.actor[a], 0, sizeof g.actor[a]);
    put<uint16_t>(g.actor[a] + 0x88, r.chance(50) ? 0 : uint16_t(1 + r.u(3)));
    for (int c = 0; c < kClasses; ++c) {
      g.has[a][c] = r.chance(70);
      uint8_t* comp = g.comp[a][c];
      for (int b = 0; b < 0x340; ++b) comp[b] = uint8_t(r.next());
      put<uint32_t>(comp + 0x68, r.chance(50) ? uint32_t(r.next()) & ~1u : uint32_t(r.next()) | 1u);
      for (int b = 0; b < 0x40; ++b) g.chain1[a][b] = g.chain2[a][b] = uint8_t(r.next());
      g.chain2[a][0x18] = r.chance(50);
      put64(g.chain1[a] + 0x10, g.chain2[a]);
      put<uint64_t>(comp + 8, uint64_t(g.chain1[a]) | (r.chance(50) ? 1 : 0));
      for (int b = 0; b < 0x100; ++b) g.react[a][b] = uint8_t(r.next());
      g.react[a][0x95] = r.chance(50);
      put<uint64_t>(comp + 0x310, r.chance(80) ? uint64_t(g.react[a]) : 0);
    }
  }
  for (int h = 0; h < 8; ++h) g.handleComp[h] = r.chance(70) ? 1 + int(r.u(kN * kClasses)) : 0;
}

}  // namespace

int main(int argc, char** argv) {
  const long n = argc > 1 ? std::atol(argv[1]) : 1000000;
  Rng r(argc > 2 ? std::strtoull(argv[2], nullptr, 0) : 1);
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  o.exe.patch_jump(0x29bd7b0, (const void*)&s_handle);
  o.exe.patch_jump(0x29bea20, (const void*)&s_findSlow);
  o.exe.patch_jump(0x29bd860, (const void*)&s_findFast);
  const auto original = o.fn<MSABI uint32_t (*)(const uint8_t*, const uint8_t*, uint32_t, const uint8_t*)>(0x10dd420);
  PortEngine engine;
  Tally t{"rangedtarget_types_oracle"};
  long nonzero = 0, withCandidate = 0;
  for (long i = 0; i < n; ++i) {
    RandomWorld(r);
    uint8_t* proc = g_proc[0];
    proc[0x9fda] = uint8_t(r.next());
    std::memcpy(g_proc[1], g_proc[0], sizeof g_proc[0]);
    const bool useCand = r.chance(50);
    for (int b = 0; b < 0x40; ++b) g_cand[0][b] = g_cand[1][b] = uint8_t(r.next());
    for (size_t off : {4, 0x14}) put<uint32_t>(g_cand[0] + off, r.u(8)), put<uint32_t>(g_cand[1] + off, get<uint32_t>(g_cand[0] + off));
    uint32_t flags = uint32_t(r.next());
    if (r.chance(50)) flags &= uint32_t(r.next()) & uint32_t(r.next());
    const uint8_t* actor = g.actor[r.u(kN)];
    g.log[0].clear(), g.log[1].clear();
    const uint32_t want = original(g_proc[0], useCand ? g_cand[0] : nullptr, flags, actor);
    const uint32_t got = rt::CandidateTypes(g_proc[1], useCand ? g_cand[1] : nullptr, flags, uint64_t(actor), engine);
    ++t.cases, t.checks += 2;
    nonzero += want != 0, withCandidate += useCand;
    if (want != got || g.log[0].v != g.log[1].v) {
      ++t.bad;
      if (t.shown++ < 6) std::fprintf(stderr, "case %ld flags %08x: orig %x port %x%s\n", i, flags, want, got, g.log[0].v != g.log[1].v ? " (log)" : "");
    }
  }
  t.report();
  std::printf("  %ld nonzero masks, %ld with a candidate record\n", nonzero, withCandidate);
  return t.bad ? 1 : 0;
}
