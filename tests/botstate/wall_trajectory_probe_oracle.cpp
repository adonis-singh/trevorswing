// Oracle test of the probe side of port/botstate/wall_trajectory.cpp: WallHitTrajectoryCheck's seeds 0x62d500 / 0x62d420 / 0x62d880, IssueCollision 0x62cb00, the
// per-frame call 0x62d9a0 and the result reader 0x62dbc0 (with 0x62da30) from Spider-Man2.exe next to the ports on one random component image. The component lookups,
// the joint matrix, the collision query description, Coll_IssueSweep, Coll_GetResult and the result accessors, Driver_ActorPosition and the default seed 0x62d5d0 are
// logging stubs over the same answers; 0x55a600 and Normalize are the original's own against the ported math; the look-ahead global 0x991f9c8 is set.
// Compared: the whole component image and the call logs (every sweep's start, end and radius by bits).
// Usage: botstate_wall_trajectory_probe_oracle <recordings> <testset> [cases] [seed] (the two paths are unused)
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/wall_trajectory.h"
#include "oracle.h"

#define MSABI __attribute__((ms_abi))
using namespace msm2;

namespace {

struct Rng {
  uint64_t s;
  uint64_t next() {
    uint64_t z = (s += 0x9e3779b97f4a7c15ull);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
  }
  uint32_t u(uint32_t n) { return uint32_t(next() % n); }
  bool chance(int pct) { return int(next() % 100) < pct; }
  float uni(float a, float b) { return a + (b - a) * float(next() >> 40) * 0x1p-24f; }
};
enum Call : uint32_t { kFind = 1, kJoint, kMul, kBegin, kGround, kEnd, kSweep, kPosition, kDefault, kResult, kFraction, kEntity, kNormal, kHit, k18c0, k1920 };
constexpr size_t kSize = 0x748;

std::vector<uint32_t> g_log[2];
alignas(32) uint8_t g_c[2][kSize + 0x18], g_owner[0x100], g_obj[0x80], g_mover[0x800];
alignas(16) float g_mat[16];
struct Hit {
  bool hit, entity;
  float fraction;
  Vec3 normal, position;
  uint32_t w18c0, w1920;
  alignas(8) uint8_t record[0x10];
} g_hits[32];
struct World {
  Vec3 joint, position;
  uint16_t group;
  uint32_t handle[2];
  bool seeds;
  Vec3 seedDisplacement, seedVelocity;
  float seedGravity;
} g;

void Put(int side, std::initializer_list<uint32_t> v) { g_log[side].insert(g_log[side].end(), v); }
uint32_t Bits(float f) { return __builtin_bit_cast(uint32_t, f); }
template <class T> void Set(uint8_t* b, size_t off, T v) { std::memcpy(b + off, &v, sizeof v); }
template <class T> T Get(const uint8_t* b, size_t off) {
  T v;
  std::memcpy(&v, b + off, sizeof v);
  return v;
}
uint16_t Group() { return uint16_t((g.group == 0xffff ? 0 : g.group) | 0x80); }

const uint8_t* Find(int side, const uint8_t* actor, uint32_t cls) {
  if (actor != g_owner || cls != 0xc22b320) std::abort();
  Put(side, {kFind});
  return g_mover;
}
MSABI const uint8_t* s_findFast(const uint8_t* p, const void* cls) { return Find(0, p - 0x80, uint32_t(uint64_t(cls) - ts::Oracle::get().exe.base)); }
MSABI const uint8_t* s_findSlow(const uint8_t* p, const void* cls) { return Find(0, p - 0x58, uint32_t(uint64_t(cls) - ts::Oracle::get().exe.base)); }
MSABI const float* s_joint(const uint8_t* obj, float*, uint32_t hash) {
  if (obj && obj != g_obj) std::abort();
  Put(0, {kJoint, obj != nullptr, hash});
  return g_mat;
}
MSABI float* s_mul(const float* a, float* out, const uint8_t* b) {
  if (a != g_mat || (b && b != g_obj)) std::abort();
  Put(0, {kMul});
  for (int i = 0; i < 16; ++i) out[i] = 0.5f * float(i) - 3.0f;
  out[12] = g.joint.x, out[13] = g.joint.y, out[14] = g.joint.z;
  return out;
}
MSABI uint8_t* s_descInit(uint8_t* desc, uint32_t one) {
  std::memset(desc, 0xff, 0x18);  // the description is at most 0x20 bytes of the caller's frame
  Set<uint16_t>(desc, 6, g.group);
  Put(0, {kBegin, one});
  return desc;
}
MSABI uint64_t s_ownerGroup(const uint8_t* owner) { return owner == g_owner ? 0x1234 : (std::abort(), 0); }
MSABI void s_descGroup(uint8_t* desc, uint64_t group) { Put(0, {kBegin, uint32_t(group), Get<uint16_t>(desc, 6)}); }
MSABI void s_descOwner(uint8_t*, const uint8_t* owner) {
  if (owner != g_owner) std::abort();
  Put(0, {kBegin, 2});
}
MSABI void s_descGround(uint8_t*, uint32_t six, uint32_t zero) { Put(0, {kGround, six, zero}); }
MSABI void s_descEnd(uint8_t*) { Put(0, {kEnd}); }
uint32_t Sweep(int side, const float* a, const float* b, float radius) {
  Put(side, {kSweep, Bits(a[0]), Bits(a[1]), Bits(a[2]), Bits(b[0]), Bits(b[1]), Bits(b[2]), Bits(radius)});
  return ++g.handle[side];
}
MSABI uint32_t* s_sweep(void*, uint32_t* out, uint8_t* desc, const float* start, const float* end, float radius, uint8_t mode, const char*) {
  if (mode != 2 || (desc[0x14] & 1)) std::abort();
  *out = Sweep(0, start, end, radius);
  return out;
}
MSABI const Vec3* s_position(const uint8_t* c) {
  if (c != g_c[0]) std::abort();
  Put(0, {kPosition});
  return &g.position;
}
void DefaultSeed(int side, uint8_t* c) {
  Put(side, {kDefault});
  if (!g.seeds) return;
  Set<Vec3>(c, 0x688, g.seedDisplacement), Set<Vec3>(c, 0x694, g.seedVelocity), Set<float>(c, 0x6a0, g.seedGravity);
  c[0x684] = 1;
}
MSABI void s_default(uint8_t* c) { DefaultSeed(0, c); }
Hit* Result(int side, const uint8_t* block) {
  const uint32_t handle = Get<uint32_t>(block, 0);
  Put(side, {kResult, handle});
  Hit* h = &g_hits[handle & 31];
  return h->hit ? h : nullptr;
}
MSABI Hit* s_result(const uint8_t* block) { return Result(0, block); }
MSABI float s_fraction(Hit* h, uint32_t) { return Put(0, {kFraction}), h->fraction; }
MSABI const uint8_t* s_entity(Hit* h, uint32_t) { return Put(0, {kEntity}), h->entity ? h->record : nullptr; }
MSABI const Vec3* s_normal(Hit* h, uint32_t) { return Put(0, {kNormal}), &h->normal; }
MSABI const Vec3* s_hit(Hit* h, uint32_t) { return Put(0, {kHit}), &h->position; }
MSABI uint32_t s_18c0(Hit* h, uint32_t) { return Put(0, {k18c0}), h->w18c0; }
MSABI uint32_t s_1920(Hit* h, uint32_t) { return Put(0, {k1920}), h->w1920; }

struct PortEnv final : botstate::TrajectoryProbeEnv {
  float look = 0.066f;
  void ActorRows(Vec4 rows[4]) override { std::memcpy(rows, g_obj, 0x40); }
  const uint8_t* Mover() override { return Find(1, g_owner, 0xc22b320); }
  Vec3 SideJoint() override {
    Put(1, {kJoint, g_obj[0x5f] == 0, 0x33e832a0u, kMul});
    return g.joint;
  }
  Vec3 ActorPosition() override { return Put(1, {kPosition}), g.position; }
  void QueryBegin() override { Put(1, {kBegin, 1, kBegin, 0x1234, Group(), kBegin, 2}); }
  void GroundQueryBegin() override { Put(1, {kGround, 6, 0}); }
  void QueryEnd() override { Put(1, {kEnd}); }
  uint32_t Sweep(const uint8_t* a, const uint8_t* b, float radius) override { return ::Sweep(1, reinterpret_cast<const float*>(a), reinterpret_cast<const float*>(b), radius); }
  float LookAhead() override { return look; }
  void DefaultSeed() override { ::DefaultSeed(1, g_c[1]); }
  uint64_t Result(const uint8_t* block) override { return uint64_t(::Result(1, block)); }
  float Fraction(uint64_t r) override { return Put(1, {kFraction}), reinterpret_cast<Hit*>(r)->fraction; }
  const uint8_t* Entity(uint64_t r) override { return Put(1, {kEntity}), reinterpret_cast<Hit*>(r)->entity ? reinterpret_cast<Hit*>(r)->record : nullptr; }
  Vec3 Normal(uint64_t r) override { return Put(1, {kNormal}), reinterpret_cast<Hit*>(r)->normal; }
  Vec3 Position(uint64_t r) override { return Put(1, {kHit}), reinterpret_cast<Hit*>(r)->position; }
  uint32_t Word18c0(uint64_t r) override { return Put(1, {k18c0}), reinterpret_cast<Hit*>(r)->w18c0; }
  uint32_t Word1920(uint64_t r) override { return Put(1, {k1920}), reinterpret_cast<Hit*>(r)->w1920; }
};

Vec3 Vec(Rng& r, float size) {
  const int kind = int(r.u(10));
  if (kind == 0) return {0.0f, 0.0f, 0.0f};
  if (kind == 1) return {r.uni(-2e-4f, 2e-4f), r.uni(-2e-4f, 2e-4f), r.uni(-2e-4f, 2e-4f)};
  if (kind == 2) return {r.uni(-0.3f, 0.3f) * size, r.uni(0.5f, 1.0f) * size, r.uni(-0.3f, 0.3f) * size};  // pointing up
  if (kind == 3) return {r.uni(-1.0f, 1.0f) * size, 0.0f, r.uni(-1.0f, 1.0f) * size};
  return {r.uni(-1.0f, 1.0f) * size, r.uni(-1.0f, 1.0f) * size, r.uni(-1.0f, 1.0f) * size};
}

}  // namespace

int main(int argc, char** argv) {
  const long n = argc > 3 ? std::atol(argv[3]) : 1000000;
  Rng r{argc > 4 ? std::strtoull(argv[4], nullptr, 0) : 1};
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  o.exe.patch_jump(0x29bd860, (const void*)&s_findFast);
  o.exe.patch_jump(0x29bea20, (const void*)&s_findSlow);
  o.exe.patch_jump(0x2b15fe0, (const void*)&s_joint);
  o.exe.patch_jump(0x31151c0, (const void*)&s_mul);
  o.exe.patch_jump(0x2bcdee0, (const void*)&s_descInit);
  o.exe.patch_jump(0x2be4170, (const void*)&s_ownerGroup);
  o.exe.patch_jump(0x2bd6cd0, (const void*)&s_descGroup);
  o.exe.patch_jump(0x2bd6bc0, (const void*)&s_descOwner);
  o.exe.patch_jump(0x2bce260, (const void*)&s_descGround);
  o.exe.patch_jump(0x2bd6b90, (const void*)&s_descEnd);
  o.exe.patch_jump(0x2c00900, (const void*)&s_sweep);
  o.exe.patch_jump(0x29ba760, (const void*)&s_position);
  o.exe.patch_jump(0x62d5d0, (const void*)&s_default);
  o.exe.patch_jump(0x2beea10, (const void*)&s_result);
  o.exe.patch_jump(0x2bf1a80, (const void*)&s_fraction);
  o.exe.patch_jump(0x2bf1720, (const void*)&s_entity);
  o.exe.patch_jump(0x2bf1960, (const void*)&s_normal);
  o.exe.patch_jump(0x2bf1a40, (const void*)&s_hit);
  o.exe.patch_jump(0x2bf18c0, (const void*)&s_18c0);
  o.exe.patch_jump(0x2bf1920, (const void*)&s_1920);
  float* const look = reinterpret_cast<float*>(o.exe.base + 0x991f9c8);
  const auto seed = o.fn<MSABI void (*)(uint8_t*, const Vec3*, const Vec3*, float)>(0x62d500);
  const auto seedDistance = o.fn<MSABI void (*)(uint8_t*, const Vec3*)>(0x62d420);
  const auto seedVelocity = o.fn<MSABI void (*)(uint8_t*, const Vec3*, float)>(0x62d880);
  const auto issue = o.fn<MSABI void (*)(uint8_t*, const Vec3*, const Vec3*, float)>(0x62cb00);
  const auto update = o.fn<MSABI void (*)(uint8_t*)>(0x62d9a0);
  const auto results = o.fn<MSABI void (*)(uint8_t*, float)>(0x62dbc0);
  PortEnv env;
  long bad = 0, shown = 0, calls[6] = {}, sweeps = 0, upward = 0, read = 0, hits = 0;
  for (long i = 0; i < n; ++i) {
    uint8_t* c = g_c[0];
    for (size_t k = 0; k < kSize; ++k) c[k] = uint8_t(r.next());
    for (auto& b : g_owner) b = uint8_t(r.next());
    for (auto& b : g_mover) b = uint8_t(r.next());
    Set<uint64_t>(c, 0x10, uint64_t(g_owner));
    Set<uint64_t>(g_owner, 0, uint64_t(g_obj));
    Set<uint16_t>(g_owner, 0x88, r.chance(50) ? 0 : uint16_t(1 + r.u(3)));
    for (int k = 0; k < 16; ++k) Set<float>(g_obj, size_t(k) * 4, k < 12 ? r.uni(-1.0f, 1.0f) : r.uni(-50.0f, 50.0f));
    for (size_t k = 0x40; k < sizeof g_obj; ++k) g_obj[k] = uint8_t(r.next());
    g_obj[0x5f] = r.chance(85) ? 0 : uint8_t(1 + r.u(255));
    Set<Vec3>(g_mover, 0x4c, Vec3{r.uni(-0.3f, 0.3f), r.chance(25) ? r.uni(1.0f, 3.0f) : r.uni(-0.3f, 0.3f), r.uni(-0.3f, 0.3f)});  // an offset above block C's height too
    Set<float>(g_mover, 0x78, r.uni(0.2f, 0.7f)), Set<float>(g_mover, 0xa4, r.chance(30) ? r.uni(0.0f, 0.1f) : r.uni(0.1f, 0.8f));
    g_mover[0x89] = r.chance(50) ? 0 : uint8_t(1 + r.u(255)), g_mover[0x716] = r.chance(50) ? 0 : uint8_t(1 + r.u(255));
    Set<float>(g_mover, 0x61c, r.uni(-30.0f, 0.0f));
    c[0x684] = r.chance(50), c[0x6a4] = r.chance(40), c[0x6c8] = r.chance(50), c[0x6c9] = r.chance(50);
    Set<float>(c, 0x6cc, r.chance(15) ? (r.chance(50) ? 0.0f : -0.066f) : r.uni(0.01f, 0.2f));
    Set<Vec3>(c, 0x688, Vec(r, 3.0f)), Set<Vec3>(c, 0x694, Vec(r, 30.0f)), Set<float>(c, 0x6a0, r.uni(-30.0f, 30.0f));
    Set<uint32_t>(c, 0x6c4, r.u(17));
    for (size_t at : {0x48, 0x94, 0xe0, 0x12c, 0x178}) {
      Set<uint32_t>(c, at, uint32_t(r.next()));
      for (size_t k = 4; k < 0x28; k += 4) Set<float>(c, at + k, r.uni(-20.0f, 20.0f));
    }
    for (uint32_t k = 0; k < 16; ++k)
      for (size_t f = 4; f < 0x28; f += 4) Set<float>(c, 0x1c4 + k * 0x4c + f, r.uni(-20.0f, 20.0f));
    for (Hit& h : g_hits) {
      h.hit = r.chance(65), h.entity = r.chance(60), h.fraction = r.uni(0.0f, 1.0f);
      h.normal = {r.uni(-1.0f, 1.0f), r.uni(-1.0f, 1.0f), r.uni(-1.0f, 1.0f)}, h.position = r.chance(4) ? Vec3{0, 0, 0} : Vec3{r.uni(-20.0f, 20.0f), r.uni(-20.0f, 20.0f), r.uni(-20.0f, 20.0f)};
      h.w18c0 = uint32_t(r.next()), h.w1920 = uint32_t(r.next());
      for (auto& b : h.record) b = uint8_t(r.next());
    }
    g.joint = {r.uni(-50.0f, 50.0f), r.uni(-5.0f, 5.0f), r.uni(-50.0f, 50.0f)}, g.position = {r.uni(-50.0f, 50.0f), r.uni(-5.0f, 5.0f), r.uni(-50.0f, 50.0f)};
    g.group = r.chance(30) ? 0xffff : uint16_t(r.next());
    g.handle[0] = g.handle[1] = uint32_t(r.next());
    g.seeds = r.chance(60), g.seedDisplacement = Vec(r, 3.0f), g.seedVelocity = Vec(r, 30.0f), g.seedGravity = r.uni(-30.0f, 0.0f);
    *look = env.look = r.chance(80) ? 0.066f : r.uni(0.0f, 0.2f);
    std::memcpy(g_c[1], g_c[0], kSize);
    const int which = r.chance(45) ? 3 : int(r.u(6));
    const Vec3 a = Vec(r, 3.0f), b = Vec(r, 30.0f);
    const float gravity = r.chance(10) ? 0.0f : r.uni(-30.0f, 30.0f);
    g_log[0].clear(), g_log[1].clear();
    ++calls[which];
    switch (which) {
      case 0:
        seed(g_c[0], &a, &b, gravity);
        botstate::TrajectorySeed(g_c[1], a, b, gravity);
        break;
      case 1:
        seedDistance(g_c[0], &a);
        botstate::TrajectorySeedDistance(g_c[1], a, env);
        break;
      case 2:
        seedVelocity(g_c[0], &b, gravity);
        botstate::TrajectorySeedVelocity(g_c[1], b, gravity);
        break;
      case 3: {
        Vec3 velocity = b;  // the original takes it by pointer to the caller's copy
        issue(g_c[0], &a, &velocity, gravity);
        botstate::TrajectoryIssue(g_c[1], a, b, gravity, env);
        upward += g_c[0][0x6a5] != 0;
        break;
      }
      case 4:
        update(g_c[0]);
        botstate::TrajectoryUpdate(g_c[1], env);
        break;
      default:
        results(g_c[0], 0.016f);
        botstate::TrajectoryReadResults(g_c[1], env);
        read += g_c[0][0x6c8] != 0;
        break;
    }
    for (uint32_t v : g_log[0]) sweeps += v == kSweep, hits += v == kFraction;
    if (std::memcmp(g_c[0], g_c[1], kSize) || g_log[0] != g_log[1]) {
      ++bad;
      if (shown++ < 6) {
        std::fprintf(stderr, "case %ld (function %d): displacement %g %g %g\n", i, which, double(a.x), double(a.y), double(a.z));
        for (size_t k = 0; k < kSize; k += 4)
          if (std::memcmp(g_c[0] + k, g_c[1] + k, 4)) std::fprintf(stderr, "  +%#zx: orig %08x port %08x\n", k, Get<uint32_t>(g_c[0], k), Get<uint32_t>(g_c[1], k));
        for (int side = 0; side < 2; ++side) {
          std::fprintf(stderr, "  %s (%zu):", side ? "port" : "orig", g_log[side].size());
          for (size_t k = 0; k < g_log[side].size() && k < 60; ++k) std::fprintf(stderr, " %x", g_log[side][k]);
          std::fprintf(stderr, "\n");
        }
      }
    }
  }
  std::printf("wall trajectory probes 0x62cb00 / 0x62d9a0 / 0x62dbc0 / 0x62d500 / 0x62d420 / 0x62d880: %ld cases, %ld mismatches\n", n, bad);
  std::printf("  calls: seed %ld, by distance %ld, by velocity %ld, issue %ld (%ld with block E), update %ld, results %ld (%ld read); %ld sweeps issued, %ld hits read\n", calls[0], calls[1], calls[2],
              calls[3], upward, calls[4], calls[5], read, sweeps, hits);
  return bad ? 1 : 0;
}
