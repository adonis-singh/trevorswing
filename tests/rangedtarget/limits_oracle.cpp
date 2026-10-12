// Oracle test of port/rangedtarget/limits.cpp: stage 1b 0x10e80e0 (the pick types' range limits and timers) from Spider-Man2.exe next to the port on random processors, configs
// (floats with zeros, negatives, NaN) and timers, with the debug switch (+0xa1e0) both ways, the aim modes, and the two image globals the function reads (the object at
// 0x14c241380 whose vf 0xa8 is a logging stub, and the dword at 0x14ae9ac90). Compared: the whole processor image and the call logs.
// Usage: rangedtarget_limits_oracle [cases] [seed]
#include "scene.h"

using namespace rtest;
using namespace msm2;

namespace {
alignas(16) uint8_t g_manager[0x100], g_aim[0x100], g_cache[0x200];
uint64_t g_vtable[0x40];
Log g_log[2];
bool g_answer;
uint64_t g_base;
bool g_global;

MSABI uint8_t v_manager(const uint8_t* self) {
  if (self != g_manager) std::abort();
  g_log[0].put(uint32_t(1));
  return g_answer;
}

struct LimitEngine : rt::Engine {
  rt::PickGlobals globals;
  bool GameManagerFlag() override {
    if (!g_global) return false;
    g_log[1].put(uint32_t(1));
    return g_answer;
  }
  uint32_t ComponentWord(uint64_t c, uint32_t off) override { return get<uint32_t>(reinterpret_cast<const uint8_t*>(c) + off); }
  const rt::PickGlobals& Globals() override { return globals; }
};

float Limit(Rng& r) { return r.chance(15) ? 0.0f : r.f(-2, 40, 10); }
}  // namespace

int main(int argc, char** argv) {
  const long n = argc > 1 ? std::atol(argv[1]) : 1000000;
  Rng r(argc > 2 ? std::strtoull(argv[2], nullptr, 0) : 1);
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  g_base = o.exe.base;
  g_vtable[0xa8 / 8] = uint64_t(&v_manager);
  put<uint64_t>(g_manager, uint64_t(g_vtable));
  const uint8_t* image = reinterpret_cast<const uint8_t*>(o.exe.base);
  if (get<uint32_t>(image + 0x52f7dd4) != 0x38d1b717) {
    std::fprintf(stderr, "constant 0x52f7dd4 changed\n");
    return 2;
  }
  const auto original = o.fn<MSABI void (*)(uint8_t*, float)>(0x10e80e0);
  uint64_t& manager = o.exe.ref<uint64_t>(0xc241380);
  uint32_t& gate = o.exe.ref<uint32_t>(0xae9ac90);
  LimitEngine engine;
  Scene& scene = *new Scene;
  Tally t{"stage 1b limits 0x10e80e0"};
  long debug = 0, aim = 0, decrements = 0, gm = 0;
  for (long i = 0; i < n; ++i) {
    scene.Randomize(r, 4);
    uint8_t* p = scene.proc[0];
    uint8_t* cfg = scene.cfg;
    for (size_t o2 = 0x10; o2 <= 0xc4; o2 += 4) put<float>(cfg + o2, Limit(r));
    for (size_t o2 = 0xa1a8; o2 <= 0xa1d8; o2 += 4) put<float>(p + o2, Limit(r));
    p[0xa1e0] = r.chance(25);
    put<uint32_t>(g_aim + 0x68, r.u(4));
    put64(g_cache + 0x128, g_aim);
    put64(p + 0x48, g_cache);
    p[0x9fd8] = uint8_t(r.next()), p[0x9fd9] = uint8_t(r.next()), p[0x9fda] = uint8_t(r.next());
    p[0x1000c] = uint8_t(r.next());
    for (size_t o2 : {0xfff8, 0xfffc, 0x10000, 0x10004, 0x10008}) put<float>(p + o2, r.chance(30) ? 0.0f : r.f(0, 0.3f, 8));
    put<float>(p + 0x9fec, r.chance(8) ? __builtin_bit_cast(float, 0x38d1b717u) : r.chance(50) ? r.f(0, 0.0003f) : r.f(0, 1, 8));  // the tie with the 0.0001 threshold too
    g_global = r.chance(80);
    manager = g_global ? uint64_t(g_manager) : 0;
    gate = r.chance(50) ? 0 : r.u(3);
    engine.globals.holdGate = gate;
    g_answer = r.chance(50);
    const float dt = r.chance(10) ? r.f(-0.1f, 0.1f, 40) : r.f(0, 0.1f);
    std::memcpy(scene.proc[1], p, rt::kProcessorSize);
    g_log[0].clear(), g_log[1].clear();
    original(scene.proc[0], dt);
    rt::LimitStage(scene.proc[1], dt, engine);
    ++t.cases, t.checks += 2;
    debug += p[0xa1e0] != 0;
    aim += scene.proc[0][0x9fda] & 1;
    decrements += (get<uint16_t>(scene.proc[0] + 0xa194) & 0x1480) != 0;
    gm += !g_log[0].v.empty();
    if (std::memcmp(scene.proc[0], scene.proc[1], rt::kProcessorSize) || g_log[0].v != g_log[1].v) {
      ++t.bad;
      if (t.shown++ < 4) {
        std::fprintf(stderr, "case %ld dt %g\n", i, dt);
        int budget = 12;
        DiffReport("proc", scene.proc[0], scene.proc[1], rt::kProcessorSize, &budget);
        if (g_log[0].v != g_log[1].v) std::fprintf(stderr, "  call logs differ (%zu vs %zu bytes)\n", g_log[0].v.size(), g_log[1].v.size());
      }
    }
  }
  t.report();
  std::printf("  %ld debug-switch cases, %ld aim-mode cases, %ld with a running timer bit, %ld that called the manager\n", debug, aim, decrements, gm);
  return t.bad ? 1 : 0;
}
