// Oracle test of BeamIdle's hand-pose ray (port/state/beam.cpp BeamIdleHandPoses): the exe's update 0x1209580
// (Hero::HeroStateBeamIdle::UpdateHandPoses between the motion and vf23) on a fake processor, actor and cache. Its
// engine calls (the base update 0x1218f10, the motion 0x12099b0, HeroMacroState vf+0x60, the query helpers 0x2beead0 /
// Coll_GetResult 0x2beea10 / 0x2bcdee0 / 0x2bd6cd0 / 0x2bd6bc0 / 0x2bd6b90, Coll_IssueRay 0x2c006d0 and the tail call
// to vf23) go to stubs that answer and append to a call log; the port's env appends the same records for the calls
// between the motion and vf23. Per case: random flags, handle, actor (or none), macro / ready / hit answers; flags,
// handle, the log and the ray's end points must match bit for bit. Needs the game files.
//
//   state_beam_hand_oracle [cases]
#include <immintrin.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/state_beam.h"
#include "oracle.h"

using namespace msm2;
using namespace msm2::state;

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
  float pick(float lo, float hi) {
    const int k = int(next() % 40);
    if (k == 0) return std::nanf("");
    if (k == 1) return -0.0f;
    if (k == 2) return 1e30f;
    return uni(lo, hi);
  }
};

enum Id { kMacro = 1, kReady, kResult, kRay };
struct Call {
  int id;
  uint32_t a;
  float v[6];
  bool operator==(const Call& o) const { return id == o.id && a == o.a && std::memcmp(v, o.v, sizeof v) == 0; }
};

// proc +0 vtable (+0xb8 vf23), +0x10 actor (its +0 the transform object, matrix at +0), +0xf0 cache (+0xa8 the
// HeroMacroState, vtable +0x60), +0x168 query handle, +0x1a8 flags.
alignas(16) uint8_t g_proc[0x1b0];
alignas(16) uint8_t g_xobj[0x80];
const void* g_actor[1] = {g_xobj};
const void* g_noActor[1] = {nullptr};
alignas(16) uint8_t g_cache[0x100];
void* g_procVt[0x40];
void* g_macroVt[0x20];
const void* g_macro[1] = {g_macroVt};
uint8_t g_world[0x10];

struct Answers {
  bool macro, ready, hit;
  uint32_t handle;  // the new query's
} g_a;
std::vector<Call> g_log;
int g_base, g_motion, g_vf23, g_qinit, g_q0, g_qactor, g_qend;
float g_dt;

uint32_t& procHandle() { return *reinterpret_cast<uint32_t*>(g_proc + 0x168); }

MSABI void s_base(const void* proc, float dt) {
  if (proc != g_proc || std::memcmp(&dt, &g_dt, 4)) std::abort();
  g_base++;
}
MSABI void s_motion(const void* proc, float dt) {
  if (proc != g_proc || std::memcmp(&dt, &g_dt, 4) || g_base != 1) std::abort();
  g_motion++;
}
MSABI void s_vf23(const void* proc, float dt) {
  if (proc != g_proc || std::memcmp(&dt, &g_dt, 4)) std::abort();
  g_vf23++;
}
MSABI bool s_macro(const void* self, uint32_t bits) {
  if (self != g_macro || bits != 0x100) std::abort();
  g_log.push_back({kMacro, bits, {}});
  return g_a.macro;
}
MSABI bool s_ready(const uint32_t* h) {
  if (h != &procHandle()) std::abort();
  g_log.push_back({kReady, *h, {}});
  return g_a.ready;
}
MSABI uint64_t s_result(const uint32_t* h) {
  if (h != &procHandle()) std::abort();
  g_log.push_back({kResult, *h, {}});
  return g_a.hit ? 0x7000 : 0;
}
MSABI void* s_qinit(void* q, uint32_t preset) {
  if (preset != 3) std::abort();
  g_qinit++;
  return q;
}
MSABI void s_q0(void*, uint64_t obj) {
  if (obj || g_qinit != 1) std::abort();
  g_q0++;
}
MSABI void s_qactor(void*, const void* actor) {
  if (actor != *reinterpret_cast<void* const*>(g_proc + 0x10) || g_q0 != 1) std::abort();
  g_qactor++;
}
MSABI void s_qend(void*) { g_qend++; }
MSABI uint32_t* s_issue(const void* world, uint32_t* out, const uint8_t* q, const Vec3* from, const Vec3* to, uint8_t a6,
                        uint8_t a7, const char* name) {
  if (world != g_world || a6 != 0 || a7 != 2 || g_qactor != 1 || (q[0x14] & 1) || !name ||
      std::strcmp(name, "void __cdecl Hero::HeroStateBeamIdle::UpdateHandPoses(void)"))
    std::abort();
  g_log.push_back({kRay, 0, {from->x, from->y, from->z, to->x, to->y, to->z}});
  *out = g_a.handle;
  return out;
}

struct HandEnv final : BeamIdleHandEnv {
  const Mat4* actor;
  std::vector<Call> log;
  bool Macro100() override {
    log.push_back({kMacro, 0x100, {}});
    return g_a.macro;
  }
  Mat4 Actor() override { return *actor; }
  bool Ready(uint32_t h) override {
    log.push_back({kReady, h, {}});
    return g_a.ready;
  }
  bool Hit(uint32_t h) override {
    log.push_back({kResult, h, {}});
    return g_a.hit;
  }
  uint32_t Ray(const Vec3& from, const Vec3& to) override {
    log.push_back({kRay, 0, {from.x, from.y, from.z, to.x, to.y, to.z}});
    return g_a.handle;
  }
};

}  // namespace

int main(int argc, char** argv) {
  const long cases = argc > 1 ? std::atol(argv[1]) : 1000000;
  _mm_setcsr(_mm_getcsr() | 0x8040);
  ts::Oracle& o = ts::Oracle::get();
  o.exe.patch_jump(0x1218f10, (const void*)&s_base);
  o.exe.patch_jump(0x12099b0, (const void*)&s_motion);
  o.exe.patch_jump(0x2beead0, (const void*)&s_ready);
  o.exe.patch_jump(0x2beea10, (const void*)&s_result);
  o.exe.patch_jump(0x2bcdee0, (const void*)&s_qinit);
  o.exe.patch_jump(0x2bd6cd0, (const void*)&s_q0);
  o.exe.patch_jump(0x2bd6bc0, (const void*)&s_qactor);
  o.exe.patch_jump(0x2c006d0, (const void*)&s_issue);
  o.exe.patch_jump(0x2bd6b90, (const void*)&s_qend);
  Mat4 identity{};
  for (int i = 0; i < 4; i++) (&identity.r[i].x)[i] = 1.0f;
  o.exe.ref<Mat4>(0xa019980) = identity;  // filled by a static initializer in the game
  o.exe.ref<const void*>(0x9f57530) = g_world;
  g_procVt[0xb8 / 8] = (void*)&s_vf23;
  g_macroVt[0x60 / 8] = (void*)&s_macro;
  const void* vt = g_procVt;
  const uint64_t cache = (uint64_t)g_cache, macro = (uint64_t)g_macro;
  std::memcpy(g_proc, &vt, 8);
  std::memcpy(g_proc + 0xf0, &cache, 8);
  std::memcpy(g_cache + 0xa8, &macro, 8);
  const auto update = o.fn<MSABI void (*)(void*, float)>(0x1209580);
  Rng r(0x5eed);
  long mismatches = 0, rays = 0, cleared = 0, skipped = 0;
  for (long c = 0; c < cases; c++) {
    // Flags: mostly the ray's gate (bits 3 and 5 set, bit 7 clear), else any byte.
    uint8_t flags = uint8_t(r.next());
    if (r.chance(70)) flags = uint8_t((flags | 0x28) & 0x7f);
    const uint32_t handle = r.chance(10) ? 0xffff : uint32_t(r.next());
    Mat4 m{};
    for (int i = 0; i < 4; i++)
      m.r[i] = {r.pick(-1.5f, 1.5f), r.pick(-1.5f, 1.5f), r.pick(-1.5f, 1.5f), r.pick(-1.5f, 1.5f)};
    m.r[3] = {r.pick(-3000.0f, 3000.0f), r.pick(-50.0f, 400.0f), r.pick(-3000.0f, 3000.0f), 1.0f};
    const bool hasActor = !r.chance(5);
    g_a = {r.chance(10), r.chance(70), r.chance(50), uint32_t(r.next())};
    g_dt = r.pick(0.0f, 0.05f);
    std::memcpy(g_xobj, &m, sizeof m);
    const uint64_t actor = hasActor ? (uint64_t)g_actor : (uint64_t)g_noActor;
    std::memcpy(g_proc + 0x10, &actor, 8);
    g_proc[0x1a8] = flags;
    procHandle() = handle;
    g_log.clear();
    g_base = g_motion = g_vf23 = g_qinit = g_q0 = g_qactor = g_qend = 0;
    update(g_proc, g_dt);
    if (g_base != 1 || g_motion != 1 || g_vf23 != 1 || g_qinit != g_qend) std::abort();

    BeamIdleProc p{};
    p.flags = flags;
    p.f168 = handle;
    HandEnv env;
    env.actor = hasActor ? &m : &identity;
    BeamIdleHandPoses(p, env);

    const bool ok = p.flags == g_proc[0x1a8] && p.f168 == procHandle() && env.log == g_log;
    if (!ok && ++mismatches <= 10)
      std::printf("case %ld: flags %02x -> exe %02x port %02x, handle %08x -> exe %08x port %08x, log %zu / %zu\n", c,
                  flags, g_proc[0x1a8], p.flags, handle, procHandle(), p.f168, g_log.size(), env.log.size());
    for (const Call& k : g_log) rays += k.id == kRay;
    cleared += (flags & 0x20) && !(g_proc[0x1a8] & 0x20);
    skipped += g_log.empty();
  }
  std::printf("beam idle hand poses: %ld cases (%ld rays, %ld bit-5 clears, %ld skipped), %ld mismatches\n", cases, rays,
              cleared, skipped, mismatches);
  return mismatches ? 1 : 0;
}
