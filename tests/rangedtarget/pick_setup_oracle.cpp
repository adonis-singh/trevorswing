// Oracle test of the pick-by-setup switch 0x10d8bf0 (port/rangedtarget/pick.cpp PickBySetup) from Spider-Man2.exe next to the port, on random
// scenes (scene.h): the setups 0x10e2110 / 0x10e24e0 / 0x10e2f40, the best-entry search 0x10e1020 and the score callbacks 0x10e0190 run for real in
// the original; the handle lookup 0x28a8970 and the actor position 0x378800 are logging stubs over fake actors. Compared: the pick
// record, the three out words, the return value, the whole processor image and the call logs. Usage: rangedtarget_pick_setup_oracle [cases] [seed]
#include "scene.h"

using namespace rtest;
using namespace msm2;

namespace {
Scene g_scene;
Log g_log[2];
enum Call : uint32_t { kLookup = 1, kPosition };

int ActorIndex(const uint8_t* a) {
  for (int i = 0; i < Scene::kActors; ++i)
    if (a == g_scene.actor[i]) return i;
  std::abort();
}
MSABI uint8_t* s_lookup(const uint32_t* handle) {
  g_log[0].put(uint32_t(kLookup)), g_log[0].put(*handle);
  const int i = g_scene.actorOf[*handle & 0x3f];
  return i ? g_scene.actor[i - 1] : nullptr;
}
MSABI const float* s_position(const uint8_t* actor) {
  g_log[0].put(uint32_t(kPosition)), g_log[0].put(uint32_t(ActorIndex(actor)));
  return reinterpret_cast<const float*>(actor + 0x80);
}
struct PortEngine : rt::Engine {
  rt::PickGlobals globals;
  const rt::PickGlobals& Globals() override { return globals; }
  uint64_t ActorFromHandle(uint32_t handle) override {
    g_log[1].put(uint32_t(kLookup)), g_log[1].put(handle);
    const int i = g_scene.actorOf[handle & 0x3f];
    return i ? uint64_t(g_scene.actor[i - 1]) : 0;
  }
  Vec3 ActorPosition(uint64_t actor) override {
    const uint8_t* a = reinterpret_cast<const uint8_t*>(actor);
    g_log[1].put(uint32_t(kPosition)), g_log[1].put(uint32_t(ActorIndex(a)));
    return get<Vec3>(a + 0x80);
  }
  uint32_t ActorHandle(uint64_t actor) override {
    const uint8_t* a = reinterpret_cast<const uint8_t*>(actor);
    return (get<uint16_t>(a + 8) & 0x7ffu) << 20 | (get<uint32_t>(a + 0xc) & 0xfffffu);
  }
};
}  // namespace

int main(int argc, char** argv) {
  const long n = argc > 1 ? std::atol(argv[1]) : 1000000;
  Rng r(argc > 2 ? std::strtoull(argv[2], nullptr, 0) : 1);
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  o.exe.set_import("vcruntime140.dll!memset", reinterpret_cast<void*>(o.ucrt.export_va("memset")));
  o.exe.patch_jump(0x28a8970, (const void*)&s_lookup);
  o.exe.patch_jump(0x378800, (const void*)&s_position);
  const auto original =
      o.fn<MSABI uint64_t (*)(uint8_t**, uint16_t, uint32_t, const Vec3*, uint8_t*, uint8_t, uint8_t*)>(0x10d8bf0);
  PortEngine engine;
  Tally t{"pick by setup 0x10d8bf0"};
  long byKind[9] = {}, returned[9] = {}, picked = 0;
  alignas(16) static uint8_t rec[2][0x100];
  for (long i = 0; i < n; ++i) {
    g_scene.Randomize(r, r.chance(10) ? 0 : int(r.chance(80) ? 1 + r.u(8) : r.u(0xc1)));
    for (int b = 0; b < 0x100; ++b) rec[0][b] = rec[1][b] = uint8_t(r.next());
    rec[0][0x7b] = rec[1][0x7b] = uint8_t(r.chance(80) ? r.u(2) : r.u(5));  // an index past the instance-type array reads garbage exponents
    put<uint32_t>(rec[0] + 8, r.chance(80) ? 0 : r.u(6)), put<uint32_t>(rec[1] + 8, get<uint32_t>(rec[0] + 8));
    put<int32_t>(rec[0] + 0xc, r.chance(30) ? -1 : int32_t(r.u(3))), put<int32_t>(rec[1] + 0xc, get<int32_t>(rec[0] + 0xc));
    const uint32_t kind = r.chance(95) ? r.u(9) : r.u(0x100);
    const uint16_t type = uint16_t(r.u(13));
    const Vec3 direction = Scene::DirectionOf(r);
    const uint8_t flagByte = r.chance(95) ? uint8_t(r.u(2)) : uint8_t(r.next());
    alignas(16) uint8_t out[2][12];
    for (int b = 0; b < 12; ++b) out[0][b] = out[1][b] = uint8_t(r.chance(30) ? 0 : r.next());
    uint8_t initialOut[12];
    std::memcpy(initialOut, out[0], 12);
    uint8_t* proc0 = g_scene.proc[0];
    if (getenv("RT_DEBUG")) std::fprintf(stderr, "case %ld kind %u type %u nq %u\n", i, kind, type, proc0[rt::off::kQueryCount]);
    g_log[0].clear(), g_log[1].clear();
    const uint64_t want = original(&proc0, type, kind, &direction, rec[0], flagByte, out[0]) & 0xff;
    const uint64_t got = rt::PickBySetup(g_scene.proc[1], type, kind, &direction, rec[1], flagByte, out[1], engine);
    ++t.cases, t.checks += 4;
    if (kind < 9) ++byKind[kind], returned[kind] += want;
    picked += std::memcmp(out[0], initialOut, 12) != 0;
    const bool bad = want != got || std::memcmp(rec[0], rec[1], 0x100) || std::memcmp(out[0], out[1], 12) ||
                     std::memcmp(g_scene.proc[0], g_scene.proc[1], rt::kProcessorSize) || g_log[0].v != g_log[1].v;
    if (bad) {
      ++t.bad;
      if (t.shown++ < 4) {
        std::fprintf(stderr, "case %ld kind %u type %u: ret orig %llu port %llu\n", i, kind, type, (unsigned long long)want, (unsigned long long)got);
        int budget = 6;
        DiffReport("rec", rec[0], rec[1], 0x100, &budget);
        DiffReport("out", out[0], out[1], 12, &budget);
        DiffReport("proc", g_scene.proc[0], g_scene.proc[1], rt::kProcessorSize, &budget);
        if (g_log[0].v != g_log[1].v) std::fprintf(stderr, "  call logs differ (%zu vs %zu bytes)\n", g_log[0].v.size(), g_log[1].v.size());
      }
    }
  }
  t.report();
  std::printf("  by kind 0..8:");
  for (int k = 0; k < 9; ++k) std::printf(" %ld(%ld)", byKind[k], returned[k]);
  std::printf("; %ld cases where a pick was written\n", picked);
  return t.bad ? 1 : 0;
}
