// Oracle test of port/rangedtarget/pick.cpp: the originals 0x10e3380 (view projection), 0x10d2f20 (collider slot), 0x10e11a0
// (per-action config entry) and 0x10e1020 (best entry of the query list) from Spider-Man2.exe next to the port. The handle map
// lookup 0x3093b20 and the pick's score callback are logging stubs; the config arrays are native-layout memory the original's
// own accessors (0x1f6bb50 / 0x3098730) walk. Compared: the image, the pick record, the out words, the returned values and
// the call logs. Usage: rangedtarget_pick_oracle [cases per function] [seed]
#include "rt_oracle.h"

using namespace rtest;
using namespace msm2;

namespace {

alignas(16) uint8_t g_proc[2][rt::kProcessorSize];
alignas(16) uint8_t g_rec[2][0x100];
alignas(16) uint8_t g_cam[0x140];
alignas(16) uint8_t g_cfg[0x8c8];
alignas(16) uint8_t g_entries[16][0x20];
alignas(16) static uint8_t g_colliderBuf[0x4000 + 0x2bbf0];
uint8_t* const g_collider = g_colliderBuf + 0x4000;  // room below it for negative slot indices
Log g_log[2];
struct ScoreAnswer {
  float score;
  bool flag;
} g_score[0x100];
uint8_t g_mapValue[8];
bool g_mapHas[0x40];

enum Call : uint32_t { kMap = 1, kScore };

MSABI const uint8_t* s_mapFind(const uint8_t* map, uint32_t key) {
  if (map != g_collider + 0x2b590) std::abort();
  g_log[0].put(uint32_t(kMap)), g_log[0].put(key);
  return g_mapHas[key & 0x3f] ? &g_mapValue[key & 7] : nullptr;
}
MSABI void s_score(uint8_t* proc, float* out, const uint8_t* q, const uint8_t* rec) {
  if (proc != g_proc[0] || rec != g_rec[0]) std::abort();
  const uint32_t j = uint32_t((q - (proc + rt::off::kQueries)) / rt::kQueryStride);
  g_log[0].put(uint32_t(kScore)), g_log[0].put(j);
  out[0] = g_score[j].score;
  reinterpret_cast<uint8_t*>(out + 1)[0] = g_score[j].flag ? 1 : 0;
}

struct PortEngine : rt::Engine {
  const uint8_t* HandleMapFind(const uint8_t* map, uint32_t key) override {
    if (map != g_collider + 0x2b590) std::abort();
    g_log[1].put(uint32_t(kMap)), g_log[1].put(key);
    return g_mapHas[key & 0x3f] ? &g_mapValue[key & 7] : nullptr;
  }
  void Score(uint64_t, uint8_t* proc, rt::ScoreOut* out, const uint8_t* q, const uint8_t* rec) override {
    if (proc != g_proc[1] || rec != g_rec[1]) std::abort();
    const uint32_t j = uint32_t((q - (proc + rt::off::kQueries)) / rt::kQueryStride);
    g_log[1].put(uint32_t(kScore)), g_log[1].put(j);
    out->score = g_score[j].score;
    out->flags = g_score[j].flag ? 1 : 0;
  }
};

Tally g_t[4] = {{"project 0x10e3380"}, {"collider slot 0x10d2f20"}, {"per-action entry 0x10e11a0"}, {"best pick 0x10e1020"}};

void Fail(Tally& t, long i, const char* what) {
  ++t.bad;
  if (t.shown++ < 5) std::fprintf(stderr, "%s case %ld: %s\n", t.name, i, what);
}

int16_t SubLocation(Rng& r) {
  static const int16_t k[] = {-1, -2, 0, 1, 2, -32768, 32767, -3};
  return r.chance(85) ? k[r.u(8)] : int16_t(r.next());
}

float Special(Rng& r, float a, float b) { return r.f(a, b, 6); }

void RunProject(Rng& r, long n) {
  const auto original = ts::Oracle::get().fn<MSABI float* (*)(const uint8_t*, float*, const float*)>(0x10e3380);
  Tally& t = g_t[0];
  for (long i = 0; i < n; ++i) {
    for (size_t o = 0x100; o < 0x140; o += 4) put<float>(g_cam + o, r.chance(15) ? r.f(-1, 1) : r.f(-4, 4));
    float point[3] = {Special(r, -50, 50), Special(r, -50, 50), Special(r, -50, 50)};
    float want[4] = {-1, -1, -1, -1};
    original(g_cam, want, point);
    const Vec4 got = rt::Project(g_cam, {point[0], point[1], point[2]});
    ++t.cases, t.checks += 4;
    if (std::memcmp(want, &got, 16)) Fail(t, i, "result");
  }
}

void RunSlot(Rng& r, long n) {
  const auto original = ts::Oracle::get().fn<MSABI const uint8_t* (*)(const uint8_t*, uint32_t, int32_t)>(0x10d2f20);
  Tally& t = g_t[1];
  PortEngine engine;
  for (long i = 0; i < n; ++i) {
    for (int k = -4; k < 0x80; ++k) put<uint32_t>(g_collider + 0x64 + ptrdiff_t(k) * 0x568, r.u(6));
    for (int k = 0; k < 8; ++k) g_mapValue[k] = uint8_t(r.chance(90) ? r.u(0x80) : 0x80 + r.u(0x80));
    for (int k = 0; k < 0x40; ++k) g_mapHas[k] = r.chance(70);
    const uint32_t handle = r.u(6);
    const int32_t index = r.chance(50) ? -1 : r.chance(10) ? -2 - int32_t(r.u(3)) : int32_t(r.u(0x80));
    g_log[0].clear(), g_log[1].clear();
    const uint8_t* want = original(g_collider, handle, index);
    const uint8_t* got = rt::ColliderSlot(g_collider, handle, index, engine);
    ++t.cases, t.checks += 2;
    if (want != got) Fail(t, i, "slot");
    if (g_log[0].v != g_log[1].v) Fail(t, i, "log");
  }
}

void RunPerAction(Rng& r, long n) {
  const auto original = ts::Oracle::get().fn<MSABI void (*)(uint8_t*, uint8_t*, uint8_t)>(0x10e11a0);
  Tally& t = g_t[2];
  for (long i = 0; i < n; ++i) {
    const uint32_t count = r.chance(10) ? 0 : r.u(8);
    put<uint32_t>(g_cfg + 0x4d0, count);
    put<uint32_t>(g_cfg + 0x4c0, r.u(6));
    for (int k = 0; k < 16; ++k) {
      for (int b = 0; b < 0x20; ++b) g_entries[k][b] = uint8_t(r.next());
      put<uint32_t>(g_entries[k] + 8, r.chance(40) ? 0 : uint32_t(1) << r.u(13));
      if (r.chance(50)) put<uint32_t>(g_entries[k] + 8, get<uint32_t>(g_entries[k] + 8) | uint32_t(r.next()));
      g_entries[k][0xd] = r.chance(60);
      g_entries[k][0x14] = r.chance(60);
      put<uint32_t>(g_entries[k] + 0x10, r.u(7));
      put<uint32_t>(g_entries[k] + 0x18, r.u(7));
    }
    if (r.chance(50)) {
      put<uint64_t>(g_cfg + 0x4c8, uint64_t(g_entries));
    } else {
      put<uint64_t>(g_cfg + 0x4c8, 0x8000000000000000ull | uint32_t(int32_t(uint64_t(g_entries) - uint64_t(g_cfg + 0x4c8))));
    }
    put64(g_proc[0] + rt::off::kSelection, g_cfg);
    put64(g_proc[1] + rt::off::kSelection, g_cfg);
    for (auto& rec : g_rec) {
      for (int b = 0; b < 0x100; ++b) rec[b] = uint8_t(i * 7 + b);
    }
    for (int b = 0; b < 0x100; ++b) g_rec[0][b] = g_rec[1][b] = uint8_t(r.next());
    g_rec[0][rt::rec::kType] = g_rec[1][rt::rec::kType] = uint8_t(r.chance(95) ? r.u(13) : r.u(256));
    g_rec[0][rt::rec::kInstanceType] = g_rec[1][rt::rec::kInstanceType] = uint8_t(r.chance(70) ? r.u(2) : r.u(5));
    const bool flag = r.chance(60);
    original(g_proc[0], g_rec[0], flag);
    rt::FindPerAction(g_proc[1], g_rec[1], flag);
    ++t.cases, ++t.checks;
    if (std::memcmp(g_rec[0], g_rec[1], 0x100)) Fail(t, i, "record");
  }
}

void RunBestPick(Rng& r, long n) {
  const auto original = ts::Oracle::get().fn<MSABI void (*)(uint8_t*, const uint8_t*, uint8_t*)>(0x10e1020);
  Tally& t = g_t[3];
  PortEngine engine;
  alignas(16) static uint8_t base[rt::kProcessorSize];
  for (size_t b = 0; b < sizeof base; b += 8) put<uint64_t>(base + b, r.next());
  long withBest = 0, withFlag = 0;
  for (long i = 0; i < n; ++i) {
    std::memcpy(g_proc[0], base, sizeof base);
    const uint8_t nq = r.chance(10) ? 0 : uint8_t(r.chance(80) ? r.u(8) : r.u(0xc0));
    g_proc[0][rt::off::kQueryCount] = nq;
    put<uint32_t>(g_proc[0] + rt::off::kTargetMask, r.chance(20) ? 0 : uint32_t(r.next()));
    for (int c = 0; c < 8; ++c) {
      uint8_t* cr = g_proc[0] + rt::off::kCandidates + size_t(c) * rt::kCandidateStride;
      put<uint32_t>(cr + 0x24, r.u(5));
      put<uint32_t>(cr + 0x30, r.chance(25) ? 0 : uint32_t(r.next()));
    }
    for (int j = 0; j < 0xc0; ++j) {
      uint8_t* q = g_proc[0] + rt::off::kQueries + size_t(j) * rt::kQueryStride;
      q[1] = uint8_t(r.u(8));
      put<int16_t>(q + 2, SubLocation(r));
      put<uint16_t>(q + 4, uint16_t(r.chance(30) ? r.next() : 1u << r.u(13)));
      put<uint16_t>(q + 6, uint16_t(r.next()));
      static const float sc[] = {0.0f, -0.0f, 1.0f, 5.0f, 1e30f, -1.0f, 1e29f, 3.0f};
      g_score[j].score = r.chance(35) ? sc[r.u(8)] : r.f(-2, 10, 6);
      g_score[j].flag = r.chance(20);
    }
    std::memcpy(g_proc[1], g_proc[0], sizeof base);
    for (auto& rec : g_rec) std::memset(rec, 0, sizeof rec);
    uint8_t* rec0 = g_rec[0];
    put64(rec0 + rt::rec::kCallback, reinterpret_cast<const void*>(&s_score));
    put<uint32_t>(rec0 + rt::rec::kOwnHandle, r.u(5));
    put<int32_t>(rec0 + rt::rec::kOwnSub, r.chance(30) ? -1 : int32_t(SubLocation(r)));
    rec0[rt::rec::kType] = uint8_t(r.chance(95) ? r.u(13) : r.u(256));
    std::memcpy(g_rec[1], g_rec[0], 0x100);
    alignas(16) uint8_t out0[12], out1[12];
    for (int b = 0; b < 12; ++b) out0[b] = out1[b] = uint8_t(r.next());
    g_log[0].clear(), g_log[1].clear();
    original(g_proc[0], g_rec[0], out0);
    rt::BestPick(g_proc[1], g_rec[1], out1, engine);
    ++t.cases, t.checks += 3;
    withBest += std::memcmp(out0, out1, 12) == 0 && (get<uint32_t>(out0) != 0);
    withFlag += g_proc[0][rt::off::kQueryCount] > 0;
    if (std::memcmp(g_proc[0], g_proc[1], sizeof base)) Fail(t, i, "image");
    if (std::memcmp(out0, out1, 12)) Fail(t, i, "out");
    if (g_log[0].v != g_log[1].v) Fail(t, i, "log");
  }
  std::printf("  best pick: %ld cases with a handle out, %ld with queries\n", withBest, withFlag);
}

}  // namespace

int main(int argc, char** argv) {
  const long n = argc > 1 ? std::atol(argv[1]) : 1000000;
  Rng r(argc > 2 ? std::strtoull(argv[2], nullptr, 0) : 1);
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  o.exe.set_import("vcruntime140.dll!memset", reinterpret_cast<void*>(o.ucrt.export_va("memset")));
  o.exe.patch_jump(0x3093b20, (const void*)&s_mapFind);
  RunProject(r, n);
  RunSlot(r, n);
  RunPerAction(r, n);
  RunBestPick(r, n);
  long bad = 0;
  for (auto& t : g_t) {
    t.report();
    bad += t.bad;
  }
  return bad ? 1 : 0;
}
