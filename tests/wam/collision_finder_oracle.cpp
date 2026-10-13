// Oracle test of the WAMCollisionFinder's BehindTarget pass (port/wam/collision_finder.cpp) against Spider-Man2.exe:
// 0xfbfc60 (the issue of a record's 20 sweeps), 0xfbed60 (the read of their results), 0xfbeac0 (the frame's read of
// all records) and the batch update 0xfbe400 (the frame's issue), each next to the port on byte-identical finder
// images. The handle and component lookups (0x28a8970, 0x29bd860 / 0x29bea20, 0x35135e0, 0x10b7370), the positions
// (0x378800, 0x29ba760), the CollRequest calls (0x2bcdee0, 0x2be4170, 0x2bd6cd0, 0x2bd6bc0, 0x2bd6b90), Coll_IssueSweep
// 0x2c00900, Coll_GetResult 0x2beea10 and the hit accessors (0x2bf1a80, 0x2bf1a40, 0x2bf1960, 0x2bf1720, 0x2bf1920)
// are logging stubs over fake actors and results; in the two frame functions ClearSpaceAroundTarget's halves (0xfc0410,
// 0xfbf8a0: not ported) are logging stubs too. The engine's math (Normalize, BasisFromDirection, Atan2, FromYawNegPitch,
// 0x3129560, Cos, AngleBetweenUnnorm, Mat4_InverseAffine) runs in the exe. Compared: the images and the call logs.
// Usage: wam_collision_finder_oracle [cases] [seed]
#include <algorithm>

#include "../rangedtarget/rt_oracle.h"
#include "msm2/wam_collision_finder.h"

using namespace rtest;
using namespace msm2;

namespace {

constexpr int kActors = 3, kResults = 6;
enum Call : uint32_t { kActor = 1, kMover, kShape, kGround, kPos, kHeroPos, kPreset, kExclusion, kExclude, kRequest, kRelease, kSweep, kResult, kFraction,
                       kHitPos, kNormal, kBody, kMaterial, kConfig, kClearIssue, kClearRead };

alignas(32) uint8_t g_f[2][wam::kFinderSize];
Log g_log[2];
struct World {
  alignas(32) uint8_t actor[kActors][0x100];
  alignas(32) uint8_t transform[kActors][0x80];
  alignas(16) uint8_t mover[kActors][0x6e0];
  alignas(16) uint8_t shapeComp[kActors][0x50];
  alignas(16) uint8_t shape[kActors][0x80];
  alignas(16) uint8_t ground[kActors][0x10];
  alignas(32) float groundMat[kActors][16];
  bool hasMover[kActors], hasShape[kActors], hasGround[kActors];
  alignas(16) float pos[kActors][4];
  alignas(16) float heroPos[4];
  int actorOf[8];    // handle & 7 -> actor index + 1
  int resultOf[16];  // sweep handle & 15 -> result index + 1
  alignas(16) uint8_t result[kResults][0x10];
  float fraction[kResults];
  alignas(16) float hitPos[kResults][4], normal[kResults][4];
  int body[kResults];  // -1 none
  uint32_t material[kResults];
  alignas(16) uint8_t cache[0x180], config[0x700];
  bool hasConfig;
  uint16_t presetMask;
  uint8_t presetFlags;
  uint32_t sweeps[2];
} g;

int ActorIndex(const void* a) {
  for (int i = 0; i < kActors; ++i)
    if (a == g.actor[i]) return i;
  std::abort();
}
int ResultIndex(uint64_t r) {
  for (int i = 0; i < kResults; ++i)
    if (reinterpret_cast<const uint8_t*>(r) == g.result[i]) return i;
  std::abort();
}
int MoverIndex(const void* m) {
  for (int i = 0; i < kActors; ++i)
    if (m == g.mover[i]) return i;
  std::abort();
}
void Put(int side, uint32_t call, uint32_t a = 0, uint32_t b = 0) { g_log[side].put(call), g_log[side].put(a), g_log[side].put(b); }

const uint8_t* Actor(int side, uint32_t handle) {
  Put(side, kActor, handle);
  const int i = g.actorOf[handle & 7];
  return i ? g.actor[i - 1] : nullptr;
}
const uint8_t* Component(int side, const void* actor, uint32_t cls) {
  const int i = ActorIndex(actor);
  if (cls == wam::kClassMover) {
    Put(side, kMover, uint32_t(i));
    return g.hasMover[i] ? g.mover[i] : nullptr;
  }
  if (cls != wam::kClassBodyShape) std::abort();
  Put(side, kShape, uint32_t(i));
  return g.hasShape[i] ? g.shapeComp[i] : nullptr;
}
const uint8_t* Ground(int side, const void* mover) {
  const int i = MoverIndex(mover);
  Put(side, kGround, uint32_t(i));
  return g.hasGround[i] ? g.ground[i] : nullptr;
}
const float* Pos(int side, const void* actor) {
  Put(side, kPos, uint32_t(ActorIndex(actor)));
  return g.pos[ActorIndex(actor)];
}
uint32_t Sweep(int side, uint16_t mask, uint8_t flags, const float* from, const float* to, float radius, uint8_t kind) {
  Put(side, kSweep, mask, uint32_t(flags) << 8 | kind);
  g_log[side].bytes(from, 12), g_log[side].bytes(to, 12), g_log[side].put(radius);
  return 0x5a00 + 7 * g.sweeps[side]++;
}
const uint8_t* Result(int side, uint8_t* at) {
  const uint32_t h = get<uint32_t>(at);
  Put(side, kResult, h);
  put<uint32_t>(at, 0xffff);  // the result is taken
  const int i = g.resultOf[h & 15];
  return i ? g.result[i - 1] : nullptr;
}

MSABI const uint8_t* s_actor(const uint32_t* handle) { return Actor(0, *handle); }
MSABI const uint8_t* s_findFast(const uint8_t* p, const void* cls) { return Component(0, p - 0x80, uint32_t(uint64_t(cls) - ts::Oracle::get().exe.base)); }
MSABI const uint8_t* s_findSlow(const uint8_t* p, const void* cls) { return Component(0, p - 0x58, uint32_t(uint64_t(cls) - ts::Oracle::get().exe.base)); }
MSABI const uint8_t* s_ground(const uint8_t* mover) { return Ground(0, mover); }
MSABI const float* s_pos(const uint8_t* actor) { return Pos(0, actor); }
MSABI const float* s_heroPos(const uint8_t* finder) {
  if (finder != g_f[0]) std::abort();
  Put(0, kHeroPos);
  return g.heroPos;
}
MSABI void s_preset(uint8_t* req, uint32_t preset) {
  Put(0, kPreset, preset);
  std::memset(req, 0, 0x20);
  put<uint16_t>(req + 6, g.presetMask);
  req[0x14] = g.presetFlags;
}
MSABI uint64_t s_exclusion(const uint8_t* actor) {
  Put(0, kExclusion, uint32_t(ActorIndex(actor)));
  return 0x77 + uint64_t(ActorIndex(actor));
}
MSABI void s_exclude(uint8_t*, uint64_t id) { Put(0, kExclude, uint32_t(id)); }
MSABI void s_request(uint8_t*, const uint8_t* actor) { Put(0, kRequest, uint32_t(ActorIndex(actor))); }
MSABI void s_release(uint8_t*) { Put(0, kRelease); }
MSABI uint32_t* s_sweep(void*, uint32_t* out, const uint8_t* req, const float* from, const float* to, float radius, uint8_t kind, const char*) {
  *out = Sweep(0, get<uint16_t>(req + 6), req[0x14], from, to, radius, kind);
  return out;
}
MSABI const uint8_t* s_result(uint8_t* at) { return Result(0, at); }
MSABI float s_fraction(const uint8_t* r, uint32_t hit) {
  Put(0, kFraction, uint32_t(ResultIndex(uint64_t(r))), hit);
  return g.fraction[ResultIndex(uint64_t(r))];
}
MSABI const float* s_hitPos(const uint8_t* r, uint32_t hit) {
  Put(0, kHitPos, uint32_t(ResultIndex(uint64_t(r))), hit);
  return g.hitPos[ResultIndex(uint64_t(r))];
}
MSABI const float* s_normal(const uint8_t* r, uint32_t hit) {
  Put(0, kNormal, uint32_t(ResultIndex(uint64_t(r))), hit);
  return g.normal[ResultIndex(uint64_t(r))];
}
MSABI const uint8_t* s_body(const uint8_t* r, uint32_t hit) {
  Put(0, kBody, uint32_t(ResultIndex(uint64_t(r))), hit);
  const int b = g.body[ResultIndex(uint64_t(r))];
  return b < 0 ? nullptr : g.actor[b];
}
MSABI uint32_t s_material(const uint8_t* r, uint32_t hit) {
  Put(0, kMaterial, uint32_t(ResultIndex(uint64_t(r))), hit);
  return g.material[ResultIndex(uint64_t(r))];
}
MSABI const uint8_t* s_config(const void*) {
  Put(0, kConfig);
  return g.hasConfig ? g.config : nullptr;
}
MSABI void s_clearIssue(const uint8_t* f, const uint8_t* rec) { Put(0, kClearIssue, uint32_t(rec - f)); }
MSABI void s_clearRead(const uint8_t* f, const uint8_t* rec) { Put(0, kClearRead, uint32_t(rec - f)); }

struct PortEngine : wam::CollisionFinderEngine {
  uint64_t Actor(uint32_t handle) override { return uint64_t(::Actor(1, handle)); }
  uint64_t HeroActor() override { return uint64_t(g.actor[0]); }
  Vec3 HeroPosition() override {
    Put(1, kHeroPos);
    return {g.heroPos[0], g.heroPos[1], g.heroPos[2]};
  }
  const uint8_t* ActorTransform(uint64_t actor) override { return get<const uint8_t*>(reinterpret_cast<const uint8_t*>(actor)); }
  Vec3 ActorPosition(uint64_t actor) override {
    const float* p = Pos(1, reinterpret_cast<const void*>(actor));
    return {p[0], p[1], p[2]};
  }
  const uint8_t* Mover(uint64_t actor) override { return Component(1, reinterpret_cast<const void*>(actor), wam::kClassMover); }
  bool BodyRadius(uint64_t actor, float* radius) override {
    const uint8_t* c = Component(1, reinterpret_cast<const void*>(actor), wam::kClassBodyShape);
    if (!c || !get<const uint8_t*>(c + 0x48)) return false;
    *radius = get<float>(get<const uint8_t*>(c + 0x48) + 0x70);
    return true;
  }
  const uint8_t* MoverGround(const uint8_t* mover) override { return Ground(1, mover); }
  uint64_t Request(uint64_t actor) override {
    const int i = ActorIndex(reinterpret_cast<const void*>(actor));
    Put(1, kPreset, 1), Put(1, kExclusion, uint32_t(i)), Put(1, kExclude, 0x77 + uint32_t(i)), Put(1, kRequest, uint32_t(i));
    return 1;
  }
  void ReleaseRequest(uint64_t) override { Put(1, kRelease); }
  uint32_t IssueSweep(uint64_t, const Vec3& from, const Vec3& to, float radius) override {
    const uint16_t mask = uint16_t((g.presetMask == 0xffff ? 0 : g.presetMask) | 0x80);
    return Sweep(1, mask, g.presetFlags & 0xfe, &from.x, &to.x, radius, 2);
  }
  uint64_t CollResult(uint8_t* at) override { return uint64_t(Result(1, at)); }
  uint16_t CollHitCount(uint64_t r) override { return get<uint16_t>(reinterpret_cast<const uint8_t*>(r) + 0xa); }
  float CollHitFraction(uint64_t r) override {
    Put(1, kFraction, uint32_t(ResultIndex(r)), 0);
    return g.fraction[ResultIndex(r)];
  }
  Vec3 CollHitPosition(uint64_t r) override {
    Put(1, kHitPos, uint32_t(ResultIndex(r)), 0);
    const float* p = g.hitPos[ResultIndex(r)];
    return {p[0], p[1], p[2]};
  }
  Vec3 CollHitNormal(uint64_t r) override {
    Put(1, kNormal, uint32_t(ResultIndex(r)), 0);
    const float* p = g.normal[ResultIndex(r)];
    return {p[0], p[1], p[2]};
  }
  const uint8_t* CollHitBody(uint64_t r) override {
    Put(1, kBody, uint32_t(ResultIndex(r)), 0);
    return g.body[ResultIndex(r)] < 0 ? nullptr : g.actor[g.body[ResultIndex(r)]];
  }
  uint32_t CollHitMaterial(uint64_t r) override {
    Put(1, kMaterial, uint32_t(ResultIndex(r)), 0);
    return g.material[ResultIndex(r)];
  }
  const uint8_t* MeleeConfig() override {
    if (!get<const uint8_t*>(g.cache + 0x178)) return nullptr;  // no melee manager: 0x10b7370 is not asked
    Put(1, kConfig);
    return g.hasConfig ? g.config : nullptr;
  }
  void ClearSpaceIssue(uint8_t* rec) override { Put(1, kClearIssue, uint32_t(rec - g_f[1])); }
  void ClearSpaceRead(uint8_t* rec) override { Put(1, kClearRead, uint32_t(rec - g_f[1])); }
};

template <class T> void Both(size_t off, T v) {
  put<T>(g_f[0] + off, v);
  put<T>(g_f[1] + off, v);
}
void Unit(Rng& r, float* v, float flat) {
  const float yaw = r.uni(-3.2f, 3.2f), y = r.chance(int(flat)) ? 0.0f : r.uni(-0.6f, 0.6f);
  v[0] = std::sin(yaw), v[1] = y, v[2] = std::cos(yaw);
}

// One record's inputs and a world around it: the target mostly stands some metres from the hero, the five directions
// fan round a centre, and the results are mostly hits near where their sweeps end with normals facing back.
void RandomCase(Rng& r) {
  for (int a = 0; a < kActors; ++a) {
    for (int b = 0; b < 0x100; b += 8) put<uint64_t>(g.actor[a] + b, r.next());
    for (int b = 0; b < 0x80; b += 4) put<float>(g.transform[a] + b, r.f(-2.0f, 2.0f));
    put<float>(g.transform[a] + 0x78, r.chance(80) ? 1.0f : r.f(-1.0f, 3.0f, 20));
    put64(g.actor[a], r.chance(90) ? g.transform[a] : nullptr);
    put<uint16_t>(g.actor[a] + 0x88, r.chance(50) ? 0 : uint16_t(1 + r.u(3)));
    for (int b = 0; b < 0x6e0; b += 4) put<float>(g.mover[a] + b, r.f(-1.0f, 1.0f));
    put<float>(g.mover[a] + 0x6dc, r.f(-1.0f, 1.0f, 15));
    if (r.chance(70)) put<float>(g.mover[a] + 0x1d0, r.chance(50) ? 1.0f : r.f(0.5f, 1.0f));
    g.hasMover[a] = r.chance(80), g.hasShape[a] = r.chance(70), g.hasGround[a] = r.chance(40);
    put64(g.shapeComp[a] + 0x48, r.chance(85) ? g.shape[a] : nullptr);
    put<float>(g.shape[a] + 0x70, r.f(0.0f, 0.6f));
    for (int k = 0; k < 16; ++k) g.groundMat[a][k] = k % 5 == 0 ? r.f(0.5f, 1.5f, 2) : k < 12 ? r.f(-0.3f, 0.3f, 2) : r.f(-20.0f, 20.0f, 2);
    g.groundMat[a][3] = g.groundMat[a][7] = g.groundMat[a][11] = 0.0f, g.groundMat[a][15] = 1.0f;
    put64(g.ground[a], r.chance(85) ? g.groundMat[a] : nullptr);
    put<uint64_t>(g.ground[a] + 8, r.next());
    for (int k = 0; k < 3; ++k) g.pos[a][k] = r.f(-30.0f, 30.0f, 2);
  }
  for (int k = 0; k < 3; ++k) g.heroPos[k] = r.chance(80) ? g.pos[1][k] + r.uni(-3.0f, 3.0f) : r.f(-30.0f, 30.0f);
  for (int& a : g.actorOf) a = r.chance(10) ? 0 : r.chance(12) ? 1 : 2 + int(r.u(kActors - 1));
  g.hasConfig = r.chance(90);
  for (int b = 0x6dc; b < 0x6e8; b += 4) put<float>(g.config + b, b == 0x6dc ? r.f(0.2f, 5.0f) : r.f(0.0f, 120.0f));
  g.presetMask = r.chance(40) ? 0xffff : uint16_t(r.next());
  g.presetFlags = uint8_t(r.next());
}
// A record's fields in both images; `actor` the index its handle resolves to (or -1).
void RandomRecord(Rng& r, size_t R) {
  for (size_t b = 0; b < wam::kFinderRecord; b += 8) Both<uint64_t>(R + b, r.next());
  const uint32_t handle = r.u(8);
  Both<uint32_t>(R, handle);
  const int a = g.actorOf[handle] - 1;
  Both<uint8_t>(R + 0x1ac, uint8_t(r.chance(55) ? 0 : r.next() & 15));
  float centre[3];
  Unit(r, centre, 70);
  Both<float>(R + 0x198, centre[0]), Both<float>(R + 0x19c, centre[1]), Both<float>(R + 0x1a0, centre[2]);
  const float range = r.chance(8) ? 0.5f : r.chance(4) ? 0.50005f : r.f(0.2f, 5.0f);
  Both<float>(R + 0x1a4, range), Both<float>(R + 0x9c, range);
  const float spread = r.chance(6) ? 0.0f : r.chance(4) ? 0.004f : r.f(5.0f, 90.0f);
  Both<float>(R + 0x1a8, spread);
  float dirs[5][3];
  for (int i = 0; i < 5; ++i) {
    if (r.chance(85)) {
      const float t = (float(i) - 2.0f) * 0.5f * spread * 0.017453292f, s = std::sin(t), c = std::cos(t);
      dirs[i][0] = centre[0] * c + centre[2] * s, dirs[i][1] = centre[1], dirs[i][2] = centre[2] * c - centre[0] * s;
    } else {
      Unit(r, dirs[i], 50);
    }
    for (int k = 0; k < 3; ++k) Both<float>(R + 0x60 + 0xc * size_t(i) + 4 * size_t(k), r.chance(98) ? dirs[i][k] : r.f(-1.0f, 1.0f, 50));
  }
  for (int i = 0; i < 20; ++i) Both<uint32_t>(R + 0x10 + 4 * size_t(i), r.u(16));
  // the results the 20 handles resolve to: per result a hit near the end of one direction
  const float* p = g.pos[a < 0 ? 0 : a];
  for (int& x : g.resultOf) x = r.chance(45) ? 0 : 1 + int(r.u(kResults));
  for (int i = 0; i < kResults; ++i) {
    for (int b = 0; b < 0x10; b += 8) put<uint64_t>(g.result[i] + b, r.next());
    put<uint16_t>(g.result[i] + 0xa, r.chance(12) ? 0 : uint16_t(1 + r.u(3)));
    g.fraction[i] = r.chance(25) ? 0.0f : r.f(0.0f, 1.0f, 6);
    const float* d = dirs[r.u(5)];
    const float dist = r.chance(10) ? 0.5f : r.uni(0.0f, range * 1.2f);
    g.hitPos[i][0] = r.f(-0.3f, 0.3f, 2) + p[0] + d[0] * dist;
    g.hitPos[i][1] = p[1] + (r.chance(10) ? 0.8f : r.f(0.0f, 2.0f, 2));
    g.hitPos[i][2] = r.f(-0.3f, 0.3f, 2) + p[2] + d[2] * dist;
    for (int k = 0; k < 3; ++k) g.normal[i][k] = r.chance(80) ? -d[k] + r.uni(-0.4f, 0.4f) : r.f(-1.0f, 1.0f, 20);
    g.body[i] = r.chance(30) ? -1 : int(r.u(kActors));
    g.material[i] = uint32_t(r.next());
  }
}

}  // namespace

int main(int argc, char** argv) {
  const long n = argc > 1 ? std::atol(argv[1]) : 1000000;
  Rng r(argc > 2 ? std::strtoull(argv[2], nullptr, 0) : 1);
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  o.exe.patch_jump(0x28a8970, (const void*)&s_actor);
  o.exe.patch_jump(0x29bd860, (const void*)&s_findFast);
  o.exe.patch_jump(0x29bea20, (const void*)&s_findSlow);
  o.exe.patch_jump(0x35135e0, (const void*)&s_ground);
  o.exe.patch_jump(0x378800, (const void*)&s_pos);
  o.exe.patch_jump(0x29ba760, (const void*)&s_heroPos);
  o.exe.patch_jump(0x2bcdee0, (const void*)&s_preset);
  o.exe.patch_jump(0x2be4170, (const void*)&s_exclusion);
  o.exe.patch_jump(0x2bd6cd0, (const void*)&s_exclude);
  o.exe.patch_jump(0x2bd6bc0, (const void*)&s_request);
  o.exe.patch_jump(0x2bd6b90, (const void*)&s_release);
  o.exe.patch_jump(0x2c00900, (const void*)&s_sweep);
  o.exe.patch_jump(0x2beea10, (const void*)&s_result);
  o.exe.patch_jump(0x2bf1a80, (const void*)&s_fraction);
  o.exe.patch_jump(0x2bf1a40, (const void*)&s_hitPos);
  o.exe.patch_jump(0x2bf1960, (const void*)&s_normal);
  o.exe.patch_jump(0x2bf1720, (const void*)&s_body);
  o.exe.patch_jump(0x2bf1920, (const void*)&s_material);
  o.exe.patch_jump(0x10b7370, (const void*)&s_config);
  o.exe.patch_jump(0xfc0410, (const void*)&s_clearIssue);
  o.exe.patch_jump(0xfbf8a0, (const void*)&s_clearRead);
  o.exe.ref<Mat4>(0xa019980) = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};  // the identity a static initializer writes
  const auto issue = o.fn<MSABI void (*)(uint8_t*, uint8_t*)>(0xfbfc60);
  const auto read = o.fn<MSABI void (*)(uint8_t*, uint8_t*)>(0xfbed60);
  const auto frameRead = o.fn<MSABI void (*)(uint8_t*)>(0xfbeac0);
  const auto frameIssue = o.fn<MSABI void (*)(uint8_t**, int32_t, float)>(0xfbe400);
  PortEngine engine;
  Tally t{"WAMCollisionFinder 0xfbfc60 / 0xfbed60 / 0xfbeac0 / 0xfbe400"};
  long types[4] = {}, grounded = 0, heroRecords = 0, gone = 0, framesRead = 0, framesIssued = 0, freed = 0;
  auto compare = [&](const char* what, long i) {
    ++t.checks;
    if (!std::memcmp(g_f[0], g_f[1], sizeof g_f[0]) && g_log[0].v == g_log[1].v) return;
    ++t.bad;
    if (t.shown++ < 6) {
      std::fprintf(stderr, "%s case %ld: logs %zu / %zu bytes\n", what, i, g_log[0].v.size(), g_log[1].v.size());
      int budget = 8;
      DiffReport("finder", g_f[0], g_f[1], sizeof g_f[0], &budget);
      for (size_t k = 0; k + 4 <= g_log[0].v.size() && k + 4 <= g_log[1].v.size(); k += 4)
        if (get<uint32_t>(g_log[0].v.data() + k) != get<uint32_t>(g_log[1].v.data() + k)) {
          std::fprintf(stderr, "  log word %zu: orig %08x port %08x\n", k / 4, get<uint32_t>(g_log[0].v.data() + k), get<uint32_t>(g_log[1].v.data() + k));
          break;
        }
    }
    std::memcpy(g_f[1], g_f[0], sizeof g_f[0]);
  };
  auto begin = [&] {
    g_log[0].clear(), g_log[1].clear();
    g.sweeps[0] = g.sweeps[1] = 0;
  };
  for (size_t b = 0; b < sizeof g_f[0]; b += 8) Both<uint64_t>(b, r.next());
  put64(g_f[0] + 0x10, g.actor[0]), put64(g_f[1] + 0x10, g.actor[0]);
  put64(g_f[0] + 0x48, g.cache), put64(g_f[1] + 0x48, g.cache);
  const size_t R = wam::kFinderRecords;
  for (long i = 0; i < n; ++i) {
    RandomCase(r);
    put64(g.cache + 0x178, r.chance(90) ? g.cache : nullptr);
    for (size_t off = 0xdd0; off < 0xddc; off += 4) Both<float>(off, off == 0xdd0 ? r.f(0.2f, 5.0f) : r.f(0.0f, 120.0f));
    // the issue of one record (a live target: the batch tests it before the call)
    RandomRecord(r, R);
    if (!g.actorOf[get<uint32_t>(g_f[0] + R)]) Both<uint32_t>(R, uint32_t(std::find_if(g.actorOf, g.actorOf + 8, [](int a) { return a != 0; }) - g.actorOf) & 7);
    if (g.actorOf[get<uint32_t>(g_f[0] + R)]) {
      heroRecords += g.actorOf[get<uint32_t>(g_f[0] + R)] == 1;
      begin();
      issue(g_f[0], g_f[0] + R);
      wam::BehindTargetIssue(g_f[1], g_f[1] + R, engine);
      compare("issue", i);
    }
    // the read of one record
    RandomRecord(r, R);
    begin();
    read(g_f[0], g_f[0] + R);
    wam::BehindTargetRead(g_f[1], g_f[1] + R, engine);
    const int a = g.actorOf[get<uint32_t>(g_f[0] + R)] - 1;
    if (a < 0) ++gone;
    else {
      const uint32_t type = get<uint32_t>(g_f[0] + R + 0xa0);
      if (type < 4) ++types[type];
      grounded += g.hasMover[a] && g.hasGround[a];
    }
    compare("read", i);
    // the frame's read and issue over all eight records
    for (uint32_t k = 0; k < wam::kFinderRecordCount; ++k) {
      RandomRecord(r, R + wam::kFinderRecord * k);
      for (size_t off : {4, 8, 0xc}) Both<uint32_t>(R + wam::kFinderRecord * k + off, r.chance(35) ? 0 : r.chance(90) ? r.u(4) : uint32_t(r.next()));
    }
    Both<uint8_t>(0x25, uint8_t(r.chance(85) ? 1 : r.next()));
    begin();
    frameRead(g_f[0]);
    wam::CollisionFinderRead(g_f[1], engine);
    for (uint32_t k = 0; k < wam::kFinderRecordCount; ++k) {
      freed += get<uint32_t>(g_f[0] + R + wam::kFinderRecord * k) == 0;
      framesRead += get<uint32_t>(g_f[0] + R + wam::kFinderRecord * k + 0xc) & 1;
    }
    compare("frame read", i);
    begin();
    uint8_t* list[2] = {g_f[0], g_f[0]};
    frameIssue(list, 1, 0.016f);
    wam::CollisionFinderIssue(g_f[1], engine);
    framesIssued += g.sweeps[0] / 20;
    compare("frame issue", i);
    ++t.cases;
  }
  t.report();
  std::printf("  read: type 0 %ld, 1 (wall) %ld, 2 (drop) %ld, 3 (low) %ld, target gone %ld, standing on an object %ld; issue: %ld for the hero's own record;\n"
              "  frames: %ld records read, %ld issued, %ld freed\n",
              types[0], types[1], types[2], types[3], gone, grounded, heroRecords, framesRead, framesIssued, freed);
  return t.bad ? 1 : 0;
}
