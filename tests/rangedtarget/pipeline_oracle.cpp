// Oracle test of port/rangedtarget/pipeline.cpp: the driver 0x10e5a40 from Spider-Man2.exe next to the port, with the ten stage functions it calls (0x10d99a0, 0x10e80e0,
// 0x10e72b0, 0x10e3bd0, 0x10e5140, 0x10e6730, 0x10e38c0, 0x10e7760, 0x10e43e0, 0x10e4e90) replaced on both sides by the same logging stubs (they log their number, the
// processor and dt, and change the processor deterministically; stage 1's stub decides whether the pipeline runs and stage 9's changes the held target). What is
// checked is the driver itself: the call order and arguments, the disabled path (clears, the result slide, the release of the suggested target), the hand-off of +0x78
// through the aim manager's slot. Each stage has its own oracle; this is NOT an end-to-end run of the real stages together (their fake worlds are separate).
// Compared: the whole processor image and the call logs. Usage: rangedtarget_pipeline_oracle [cases] [seed]
#include "scene.h"

using namespace rtest;
using namespace msm2;

namespace {
constexpr int kActors = 5;
alignas(16) uint8_t g_actor[kActors][0x100], g_cache[0x300], g_aim[0x100];
uint64_t g_seed;
uint32_t g_slotValue;
Log g_log[2];
uint8_t* g_proc[2];

uint64_t Mix(uint64_t x) {
  x += 0x9e3779b97f4a7c15ull;
  x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ull;
  x = (x ^ (x >> 27)) * 0x94d049bb133111ebull;
  return x ^ (x >> 31);
}
uint32_t HandleOf(const uint8_t* a) { return (get<uint16_t>(a + 8) & 0x7ffu) << 20 | (get<uint32_t>(a + 0xc) & 0xfffffu); }
int ActorIndex(const uint8_t* a) {
  if (!a) return -1;
  return int((a - g_actor[0]) / 0x100);
}
// what a stage does to the processor: a deterministic function of its number, the case seed and the processor's bytes
void Stage(int s, int n, uint8_t* p, float dt) {
  g_log[s].put(uint32_t(n)), g_log[s].put(__builtin_bit_cast(uint32_t, dt));
  const uint64_t h = Mix(g_seed ^ uint64_t(n));
  put<uint64_t>(p + 0x400 + 8 * n, h ^ get<uint64_t>(p + 0x400 + 8 * n));
  if (n == 0) p[0x9fda] = uint8_t((p[0x9fda] & ~8) | (((h >> 20) % 5 != 0) << 3));  // the pipeline runs in 4 of 5 frames
  if (n == 9) {
    put<uint32_t>(p + 0xe434, HandleOf(g_actor[(h >> 8) % kActors]) * ((h >> 30) % 4 != 0));
    put<uint32_t>(p + 0x78, (h >> 12) % 3 == 0 ? 0 : HandleOf(g_actor[(h >> 16) % kActors]));
  }
}
template <int N> MSABI void s_stage(uint8_t* p, float dt) { Stage(0, N, p, dt); }
template <int N> void port_stage(uint8_t* p, float dt, rt::Engine&) { Stage(1, N, p, dt); }

MSABI uint8_t* s_actorOf(const uint32_t* handle) {
  g_log[0].put(uint32_t(100)), g_log[0].put(*handle);
  for (auto& a : g_actor)
    if (HandleOf(a) == *handle && *handle) return a;
  return nullptr;
}
MSABI const uint32_t* s_slot(const uint8_t* aim, uint32_t*, uint64_t slot, uint64_t) {
  if (aim != g_aim) std::abort();
  g_log[0].put(uint32_t(101)), g_log[0].put(uint32_t(slot));
  return &g_slotValue;
}
MSABI void s_release(const uint8_t* actor, uint64_t kind) {
  g_log[0].put(uint32_t(102)), g_log[0].put(uint32_t(ActorIndex(actor))), g_log[0].put(uint32_t(kind));
}

struct DriverEngine : rt::Engine {
  uint64_t ActorFromHandle(uint32_t h) override {
    g_log[1].put(uint32_t(100)), g_log[1].put(h);
    for (auto& a : g_actor)
      if (HandleOf(a) == h && h) return uint64_t(a);
    return 0;
  }
  uint32_t ActorHandle(uint64_t a) override { return HandleOf(reinterpret_cast<const uint8_t*>(a)); }
  uint32_t AimSlotHandle(uint64_t aim, int32_t slot) override {
    if (aim != uint64_t(g_aim)) std::abort();
    g_log[1].put(uint32_t(101)), g_log[1].put(uint32_t(slot));
    return g_slotValue;
  }
  void ReleaseTarget(uint64_t actor) override {
    g_log[1].put(uint32_t(102)), g_log[1].put(uint32_t(ActorIndex(reinterpret_cast<const uint8_t*>(actor)))), g_log[1].put(uint32_t(6));
  }
};
}  // namespace

int main(int argc, char** argv) {
  const long n = argc > 1 ? std::atol(argv[1]) : 1000000;
  Rng r(argc > 2 ? std::strtoull(argv[2], nullptr, 0) : 1);
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  o.exe.set_import("vcruntime140.dll!memset", reinterpret_cast<void*>(o.ucrt.export_va("memset")));
  const uint32_t addr[10] = {0x10d99a0, 0x10e80e0, 0x10e72b0, 0x10e3bd0, 0x10e5140, 0x10e6730, 0x10e38c0, 0x10e7760, 0x10e43e0, 0x10e4e90};
  const void* stubs[10] = {(const void*)&s_stage<0>, (const void*)&s_stage<1>, (const void*)&s_stage<2>, (const void*)&s_stage<3>, (const void*)&s_stage<4>,
                           (const void*)&s_stage<5>, (const void*)&s_stage<6>, (const void*)&s_stage<7>, (const void*)&s_stage<8>, (const void*)&s_stage<9>};
  for (int k = 0; k < 10; ++k) o.exe.patch_jump(addr[k], stubs[k]);
  o.exe.patch_jump(0x28a8970, (const void*)&s_actorOf);
  o.exe.patch_jump(0x1048510, (const void*)&s_slot);
  o.exe.patch_jump(0xa96b90, (const void*)&s_release);
  const auto original = o.fn<MSABI void (*)(uint8_t*, float)>(0x10e5a40);
  const rt::PipelineStages stubbed = {port_stage<0>, port_stage<1>, port_stage<2>, port_stage<3>, port_stage<4>, port_stage<5>, port_stage<6>, port_stage<7>, port_stage<8>, port_stage<9>};
  DriverEngine engine;
  Scene& scene = *new Scene;
  Tally t{"pipeline driver 0x10e5a40"};
  long ran = 0, handed = 0, released = 0;
  for (long i = 0; i < n; ++i) {
    scene.Randomize(r, 4);
    g_seed = r.next();
    for (int a = 0; a < kActors; ++a) {
      for (size_t b = 0; b < 0x100; b += 8) put<uint64_t>(g_actor[a] + b, r.next());
      put<uint16_t>(g_actor[a] + 8, uint16_t((r.next() & ~0x7ffu) | (a + 1)));
      put<uint32_t>(g_actor[a] + 0xc, uint32_t((r.next() & ~0xfffffu) | (300 + a)));
    }
    g_proc[0] = scene.proc[0], g_proc[1] = scene.proc[1];
    put64(g_cache + 0x128, r.chance(80) ? g_aim : nullptr);
    put64(scene.proc[0] + 0x48, g_cache);
    put<uint32_t>(scene.proc[0] + 0x78, r.chance(25) ? 0 : HandleOf(g_actor[r.u(kActors)]));
    put<uint32_t>(scene.proc[0] + 0xe434, r.chance(25) ? 0 : HandleOf(g_actor[r.u(kActors)]));
    scene.proc[0][0x7c] = uint8_t(r.chance(20) ? r.u(0x81) : 8);
    for (size_t b = 0x5b0; b < 0x5b0 + 0x80 * 0x38; b += 2) put<uint16_t>(scene.proc[0] + b, uint16_t(r.next()));
    for (size_t b = 0xffc0; b < 0xfff8; b += 4) put<uint32_t>(scene.proc[0] + b, uint32_t(r.next()));
    g_slotValue = r.chance(60) ? HandleOf(g_actor[r.u(kActors)]) : uint32_t(r.next());
    const float dt = r.chance(10) ? r.f(-1, 1, 40) : r.f(0, 0.1f);
    std::memcpy(scene.proc[1], scene.proc[0], rt::kProcessorSize);
    g_log[0].clear(), g_log[1].clear();
    original(scene.proc[0], dt);
    rt::RunPipeline(scene.proc[1], dt, engine, stubbed);
    ++t.cases, t.checks += 2;
    ran += (scene.proc[0][0x9fda] & 8) != 0;
    handed += get<uint32_t>(scene.proc[0] + 0x78) != 0;
    released += g_log[0].v.size() > 0 && !(scene.proc[0][0x9fda] & 8) && get<uint32_t>(scene.proc[0] + 0x78) == 0;
    if (std::memcmp(scene.proc[0], scene.proc[1], rt::kProcessorSize) || g_log[0].v != g_log[1].v) {
      ++t.bad;
      if (t.shown++ < 4) {
        std::fprintf(stderr, "case %ld\n", i);
        int budget = 12;
        DiffReport("proc", scene.proc[0], scene.proc[1], rt::kProcessorSize, &budget);
        if (g_log[0].v != g_log[1].v) std::fprintf(stderr, "  call logs differ (%zu vs %zu bytes)\n", g_log[0].v.size(), g_log[1].v.size());
      }
    }
  }
  t.report();
  std::printf("  %ld frames ran the stages, %ld ended with a suggested target, %ld disabled frames\n", ran, handed, released);
  return t.bad ? 1 : 0;
}
