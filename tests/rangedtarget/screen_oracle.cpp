// Oracle test of port/rangedtarget/screen.cpp: stage 7 0x10e7760 (the query projection and the per-candidate visibility) from Spider-Man2.exe next to the port, on random
// scenes (scene.h) with a camera block (matrix at +0x100, aspect at +0x41c), candidates whose actors (cworld.h) have a transform block or none, and the handle / component /
// find stubs of cworld.h. Compared: the whole processor image and the call logs. Usage: rangedtarget_screen_oracle [cases] [seed]
#include "cworld.h"
#include "scene.h"

using namespace rtest;
using namespace msm2;
using namespace rtest::cw;

namespace {
alignas(16) uint8_t g_camera[0x440];

void RandomCamera(Rng& r) {
  for (size_t b = 0; b < sizeof g_camera; b += 8) put<uint64_t>(g_camera + b, r.next());
  if (r.chance(70)) {  // a believable perspective: depth in w, x / y scaled
    for (size_t o = 0x100; o < 0x140; o += 4) put<float>(g_camera + o, 0.0f);
    put<float>(g_camera + 0x100, r.f(0.05f, 0.4f)), put<float>(g_camera + 0x114, r.f(0.05f, 0.4f));
    put<float>(g_camera + 0x12c, r.f(0.05f, 0.2f)), put<float>(g_camera + 0x13c, r.f(2, 6));
    put<float>(g_camera + 0x128, r.f(0.02f, 0.1f)), put<float>(g_camera + 0x138, r.f(0, 1));
    if (r.chance(30))
      for (size_t o : {0x104, 0x108, 0x110, 0x118, 0x10c, 0x11c, 0x120, 0x124, 0x130, 0x134}) put<float>(g_camera + o, r.f(-0.1f, 0.1f));
  } else {
    for (size_t o = 0x100; o < 0x140; o += 4) put<float>(g_camera + o, r.f(-1, 1));
  }
  put<float>(g_camera + 0x41c, r.chance(80) ? r.f(0.5f, 2) : r.f(-1, 3));
}

alignas(16) uint8_t g_proc[2][rt::kProcessorSize];
}  // namespace

int main(int argc, char** argv) {
  const long n = argc > 1 ? std::atol(argv[1]) : 1000000;
  Rng r(argc > 2 ? std::strtoull(argv[2], nullptr, 0) : 1);
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  Install(o);
  const uint8_t* image = reinterpret_cast<const uint8_t*>(o.exe.base);
  const std::pair<uint32_t, uint32_t> constants[] = {{0x52f850c, 0x3c8efa35}, {0x52f8510, 0x3e800000}, {0x52f5aac, 0xc9800000}, {0x52f5cbc, 0xbf800000}, {0x52f5cb8, 0x3f800000},
                                                      {0x52f7dd4, 0x38d1b717}, {0x52f7df0, 0x3f000000}};
  for (auto [rva, bits] : constants)
    if (get<uint32_t>(image + rva) != bits) {
      std::fprintf(stderr, "constant at 0x%x is %08x, not %08x\n", rva, get<uint32_t>(image + rva), bits);
      return 2;
    }
  g_proc0 = g_proc[0];
  const auto original = o.fn<MSABI void (*)(uint8_t*, float)>(0x10e7760);
  PortEngine engine;
  engine.proc = g_proc[1];
  Scene& scene = *new Scene;
  Tally t{"stage 7 screen 0x10e7760"};
  long counted = 0, grown = 0, onScreen = 0, stamped = 0;
  for (long i = 0; i < n; ++i) {
    RandomWorld(r);
    scene.Randomize(r, r.chance(8) ? 0 : int(r.chance(80) ? 1 + r.u(10) : r.u(0xc1)));
    uint8_t* const p = scene.proc[0];
    RandomCamera(r);
    for (int a = 0; a < kActors; ++a)
      if (r.chance(70)) {
        for (size_t o2 = 0; o2 < 0x4c; o2 += 4) put<float>(w.xf[a] + o2, r.f(-1, 1));
        for (size_t o2 : {0x30, 0x34, 0x38}) put<float>(w.xf[a] + o2, r.f(-8, 8));
        put<float>(w.xf[a] + 0x3c, 1.0f);
        for (size_t o2 : {0x40, 0x44, 0x48}) put<float>(w.xf[a] + o2, r.f(-1, 1));
      }
    put64(p + 0x9eb8, r.chance(92) ? g_camera : nullptr);
    put<float>(p + 0x9f94, r.f(0, 1.2f));
    p[0x9fd9] = uint8_t(r.next());
    for (size_t o2 : {0x9f10, 0x9f14, 0x9f18}) put<float>(p + o2, r.f(-1, 1));
    put<double>(p + 0x9fb8, r.uni(0, 10));
    uint8_t* const sel = scene.cfg;
    put<float>(sel + 0x130, r.f(0, 90)), put<float>(sel + 0x134, r.chance(12) ? 0.0f : r.f(0, 90));
    put<float>(sel + 0x138, r.f(0, 1)), put<float>(sel + 0x13c, r.f(0, 1));
    for (size_t o2 : {0x140, 0x144, 0x148, 0x14c}) put<float>(sel + o2, r.chance(10) ? 4.0f : r.f(0, 12));
    put<float>(sel + 0x150, r.f(0, 3));
    for (int k = 0; k < 8; ++k) {
      uint8_t* c = p + rt::off::kCandidates + size_t(k) * rt::kCandidateStride;
      put<uint32_t>(c + 0x24, ActorHandleOf(w.actor[r.u(kActors)]));
      uint32_t flags = uint32_t(r.next());
      if (r.chance(30)) flags |= 0x20000000u;
      if (r.chance(45)) flags |= 2;
      put<uint32_t>(c + 0x30, flags);
      uint8_t* sd = p + 0x8ab0 + 0x20 * k;
      for (size_t o2 : {0, 4, 8, 0xc, 0x10}) put<float>(sd + o2, r.f(-6, 6));
      put<double>(sd + 0x18, r.chance(50) ? r.uni(0, 10) : get<double>(p + 0x9fb8) - r.uni(0, 3));
    }
    {  // queries come in runs of one candidate
      int run = 1 + int(r.u(4)), cand = int(r.u(8));
      for (int j = 0; j < 0xc0; ++j) {
        if (j % run == 0) cand = int(r.u(8)), run = 1 + int(r.u(4));
        p[rt::off::kQueries + size_t(j) * rt::kQueryStride + 1] = uint8_t(cand);
      }
    }
    const float dt = r.chance(10) ? r.f(-1, 1, 30) : r.f(0, 0.1f);
    std::memcpy(scene.proc[1], p, sizeof scene.proc[0]);
    w.log[0].clear(), w.log[1].clear();
    original(scene.proc[0], dt);
    rt::ScreenStage(scene.proc[1], dt, engine);
    ++t.cases, t.checks += 2;
    counted += get<uint32_t>(scene.proc[0] + 0xffc0) != 0;
    for (int k = 0; k < 8; ++k) {
      onScreen += (get<uint16_t>(scene.proc[0] + rt::off::kCandidates + k * rt::kCandidateStride + 0x2e) & 4) != 0;
      stamped += (get<uint16_t>(scene.proc[0] + rt::off::kCandidates + k * rt::kCandidateStride + 0x2e) & 0x800) != 0;
    }
    grown += get<uint32_t>(scene.proc[0] + 0x8ac0) != get<uint32_t>(g_proc[1] + 0x8ac0) ? 0 : 0;
    if (std::memcmp(scene.proc[0], scene.proc[1], rt::kProcessorSize) || w.log[0].v != w.log[1].v) {
      ++t.bad;
      if (t.shown++ < 4) {
        std::fprintf(stderr, "case %ld\n", i);
        int budget = 12;
        DiffReport("proc", scene.proc[0], scene.proc[1], rt::kProcessorSize, &budget);
        if (w.log[0].v != w.log[1].v) std::fprintf(stderr, "  call logs differ (%zu vs %zu bytes)\n", w.log[0].v.size(), w.log[1].v.size());
      }
    }
  }
  t.report();
  std::printf("  %ld cases counted a visible candidate; candidate on-screen flags set %ld times, 0x800 %ld times\n", counted, onScreen, stamped);
  (void)grown;
  return t.bad ? 1 : 0;
}
