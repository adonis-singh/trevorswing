// Oracle test of the collider's resolver (port/rangedtarget/collider.cpp ResolveColliderSlots, ResolveJointGroup): the original 0x10d26e0 from Spider-Man2.exe, with its
// callees 0x10d6a70 and 0x10d6bd0 as the exe has them, next to the port on two 0x2bbf0-byte collider images kept identical. Per case up to six used slots (the allocator's
// bitmap) get random bytes: every pending bit but +0x520's (0x10d7000, not ported), job handles, joint groups of up to eight entries; the target-agnostic checks are random
// too. Coll_GetResult 0x2beea10, the hits' count 0x2bf18b0, actor 0x2bf1720 and position 0x2bf1a40, the handle lookups 0x28a8970 / 0x29bd7b0, the component lookups
// 0x29bd860 / 0x29bea20, the actor position 0x378800, the joint test 0x36a8c30, the camera object 0x2c97530 and the visibility count 0x2c847c0 are logging stubs over fake
// actors, results and joints; the frame counter is the global 0xc10e6f4. Compared: both images and the call logs.
// Usage: rangedtarget_collider_resolve_oracle [cases] [seed]
#include "rt_oracle.h"

using namespace rtest;
using namespace msm2;

namespace {

constexpr int kActors = 4, kResults = 4;
constexpr uint32_t kOwnerRva = 0xad6ec60;
enum Call : uint32_t { kResult = 1, kHitCount, kHitActor, kHitPos, kActor, kPos, kComponent, kFind, kJoint, kCamera, kVisible };

alignas(32) uint8_t g_c[2][0x2bbf0];
uint64_t g_used[2];
alignas(16) uint8_t g_camera[0x2000];
alignas(16) uint8_t g_targetData[2][0x40];
Log g_log[2];
struct World {
  alignas(32) uint8_t actor[kActors][0x100];
  alignas(32) uint8_t transform[kActors][0x80];
  bool hasTransform[kActors], owner[kActors];
  alignas(16) float pos[kActors][4];
  uint32_t visible[kActors], total[kActors];
  bool visibleOk[kActors];
  int actorOf[16];        // actor handle -> actor index + 1
  int resultOf[16];       // job handle -> result index + 1
  alignas(16) uint8_t result[kResults][0x40];
  int hits[kResults];
  int hitActor[kResults][3];  // -1 none
  alignas(16) float hitPos[kResults][3][4];
  int targetDataOf[8];    // TargetData handle -> index + 1
  bool jointLive[2][8];
} g;

int ActorIndex(const void* a) {
  for (int i = 0; i < kActors; ++i)
    if (a == g.actor[i]) return i;
  std::abort();
}
int ResultIndex(const void* r) {
  for (int i = 0; i < kResults; ++i)
    if (r == g.result[i]) return i;
  std::abort();
}
int TransformIndex(const void* t) {
  for (int i = 0; i < kActors; ++i)
    if (t == g.transform[i]) return i;
  std::abort();
}
void Put(int side, uint32_t call, uint32_t a, uint32_t b = 0) { g_log[side].put(call), g_log[side].put(a), g_log[side].put(b); }

// The answers both sides give (side: 0 the original's stubs, 1 the port's engine).
const uint8_t* Result(int side, const uint8_t* at) {
  const uint32_t h = get<uint32_t>(at);
  Put(side, kResult, uint32_t(at - g_c[side]), h);
  const int i = g.resultOf[h & 15];
  return i ? g.result[i - 1] : nullptr;
}
int32_t HitCount(int side, const void* r) {
  Put(side, kHitCount, uint32_t(ResultIndex(r)));
  return g.hits[ResultIndex(r)];
}
const uint8_t* HitActor(int side, const void* r, uint32_t hit) {
  Put(side, kHitActor, uint32_t(ResultIndex(r)), hit);
  const int a = hit < 3 ? g.hitActor[ResultIndex(r)][hit] : -1;
  return a < 0 ? nullptr : g.actor[a];
}
const float* HitPos(int side, const void* r, uint32_t hit) {
  Put(side, kHitPos, uint32_t(ResultIndex(r)), hit);
  return g.hitPos[ResultIndex(r)][hit < 3 ? hit : 0];
}
const uint8_t* Actor(int side, uint32_t handle) {
  Put(side, kActor, handle);
  const int i = g.actorOf[handle & 15];
  return i ? g.actor[i - 1] : nullptr;
}
const uint8_t* Component(int side, uint32_t handle) {
  Put(side, kComponent, handle);
  const int i = g.targetDataOf[handle & 7];
  return i ? g_targetData[i - 1] : nullptr;
}
bool Find(int side, const void* actor, uint32_t cls) {
  if (cls != kOwnerRva) std::abort();
  Put(side, kFind, uint32_t(ActorIndex(actor)));
  return g.owner[ActorIndex(actor)];
}
bool Joint(int side, const void* td, uint32_t joint) {
  const int i = td == g_targetData[0] ? 0 : td == g_targetData[1] ? 1 : (std::abort(), 0);
  Put(side, kJoint, uint32_t(i), joint);
  return g.jointLive[i][joint & 7];
}
bool Visible(int side, const uint8_t* view, const void* xf, uint32_t* visible, uint32_t* total) {
  if (view != g_camera + 0x1c78) std::abort();
  const int i = TransformIndex(xf);
  Put(side, kVisible, uint32_t(i));
  *visible = g.visible[i], *total = g.total[i];
  return g.visibleOk[i];
}

MSABI const uint8_t* s_result(const uint8_t* at) { return Result(0, at); }
MSABI int32_t s_hitCount(const uint8_t* r) { return HitCount(0, r); }
MSABI const uint8_t* s_hitActor(const uint8_t* r, uint32_t hit) { return HitActor(0, r, hit); }
MSABI const float* s_hitPos(const uint8_t* r, uint32_t hit) { return HitPos(0, r, hit); }
MSABI const uint8_t* s_actor(const uint32_t* handle) { return Actor(0, *handle); }
MSABI const uint8_t* s_component(const uint32_t* handle) { return Component(0, *handle); }
MSABI const float* s_pos(const uint8_t* actor) {
  Put(0, kPos, uint32_t(ActorIndex(actor)));
  return g.pos[ActorIndex(actor)];
}
MSABI const uint8_t* s_findFast(const uint8_t* p, const void* cls) {
  return Find(0, p - 0x80, uint32_t(uint64_t(cls) - ts::Oracle::get().exe.base)) ? g_camera : nullptr;
}
MSABI const uint8_t* s_findSlow(const uint8_t* p, const void* cls) {
  return Find(0, p - 0x58, uint32_t(uint64_t(cls) - ts::Oracle::get().exe.base)) ? g_camera : nullptr;
}
MSABI uint8_t s_joint(const uint8_t* td, uint32_t joint) { return Joint(0, td, joint); }
MSABI const uint8_t* s_camera(const void*, uint32_t id) {
  Put(0, kCamera, id);
  return g_camera;
}
MSABI uint8_t s_visible(const uint8_t* view, uint8_t* out, const uint8_t* xf, uint32_t zero) {
  if (zero) std::abort();
  uint32_t visible, total;
  const bool ok = Visible(0, view, xf, &visible, &total);
  put<uint32_t>(out + 0x10, visible), put<uint32_t>(out + 0x14, total);
  return ok;
}

struct PortEngine : rt::Engine {
  uint32_t FrameCounter() override { return ts::Oracle::get().exe.ref<uint32_t>(0xc10e6f4); }
  uint64_t CollResult(const uint8_t* at) override { return uint64_t(Result(1, at)); }
  int32_t CollHitCount(uint64_t r) override { return HitCount(1, reinterpret_cast<const void*>(r)); }
  uint64_t CollHitActor(uint64_t r, uint32_t hit) override { return uint64_t(HitActor(1, reinterpret_cast<const void*>(r), hit)); }
  Vec3 CollHitPosition(uint64_t r, uint32_t hit) override {
    const float* p = HitPos(1, reinterpret_cast<const void*>(r), hit);
    return {p[0], p[1], p[2]};
  }
  uint64_t ActorFromHandle(uint32_t handle) override { return uint64_t(Actor(1, handle)); }
  uint64_t ComponentFromHandle(uint32_t handle) override { return uint64_t(Component(1, handle)); }
  Vec3 ActorPosition(uint64_t actor) override {
    const int i = ActorIndex(reinterpret_cast<const void*>(actor));
    Put(1, kPos, uint32_t(i));
    return {g.pos[i][0], g.pos[i][1], g.pos[i][2]};
  }
  uint64_t FindComponent(uint64_t actor, uint32_t cls) override { return Find(1, reinterpret_cast<const void*>(actor), cls) ? 1 : 0; }
  uint32_t ActorHandle(uint64_t actor) override {
    const uint8_t* a = reinterpret_cast<const uint8_t*>(actor);
    return (get<uint16_t>(a + 8) & 0x7ffu) << 20 | (get<uint32_t>(a + 0xc) & 0xfffffu);
  }
  bool JointLive(uint64_t td, uint32_t joint) override { return Joint(1, reinterpret_cast<const void*>(td), joint); }
  const uint8_t* CameraObject(uint32_t id) override {
    Put(1, kCamera, id);
    return g_camera;
  }
  const uint8_t* ActorTransform(uint64_t actor) override { return get<const uint8_t*>(reinterpret_cast<const uint8_t*>(actor)); }
  bool VisibleSamples(const uint8_t* view, const uint8_t* xf, uint32_t* visible, uint32_t* total) override { return Visible(1, view, xf, visible, total); }
};

template <class T> void Both(size_t off, T v) {
  put<T>(g_c[0] + off, v);
  put<T>(g_c[1] + off, v);
}

void RandomWorld(Rng& r) {
  for (int a = 0; a < kActors; ++a) {
    for (int b = 0; b < 0x100; b += 8) put<uint64_t>(g.actor[a] + b, r.next());
    for (int b = 0; b < 0x80; b += 8) put<uint64_t>(g.transform[a] + b, r.next());
    g.hasTransform[a] = r.chance(85);
    put64(g.actor[a], g.hasTransform[a] ? g.transform[a] : nullptr);
    g.transform[a][0x5f] = r.chance(80) ? 0 : uint8_t(r.next());
    put<uint16_t>(g.actor[a] + 0x88, r.chance(50) ? 0 : uint16_t(1 + r.u(3)));
    g.owner[a] = r.chance(50);
    for (int k = 0; k < 3; ++k) g.pos[a][k] = r.f(-50.0f, 50.0f);
    g.visibleOk[a] = r.chance(80);
    g.total[a] = r.chance(15) ? 0 : r.chance(10) ? uint32_t(r.next()) : 1 + r.u(400);
    g.visible[a] = r.chance(10) ? uint32_t(r.next()) : r.u(g.total[a] + 1);
  }
  for (int& a : g.actorOf) a = r.chance(15) ? 0 : 1 + int(r.u(kActors));
  for (int& x : g.resultOf) x = r.chance(40) ? 0 : 1 + int(r.u(kResults));
  for (int i = 0; i < kResults; ++i) {
    g.hits[i] = r.chance(10) ? 0 : 1 + int(r.u(3));
    for (int h = 0; h < 3; ++h) {
      g.hitActor[i][h] = r.chance(30) ? -1 : int(r.u(kActors));
      for (int k = 0; k < 3; ++k) g.hitPos[i][h][k] = r.f(-50.0f, 50.0f);
    }
  }
  for (int& t : g.targetDataOf) t = r.chance(20) ? 0 : 1 + int(r.u(2));
  for (auto& td : g.jointLive)
    for (bool& j : td) j = r.chance(75);
}

}  // namespace

int main(int argc, char** argv) {
  const long n = argc > 1 ? std::atol(argv[1]) : 1000000;
  Rng r(argc > 2 ? std::strtoull(argv[2], nullptr, 0) : 1);
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  o.exe.patch_jump(0x2beea10, (const void*)&s_result);
  o.exe.patch_jump(0x2bf18b0, (const void*)&s_hitCount);
  o.exe.patch_jump(0x2bf1720, (const void*)&s_hitActor);
  o.exe.patch_jump(0x2bf1a40, (const void*)&s_hitPos);
  o.exe.patch_jump(0x28a8970, (const void*)&s_actor);
  o.exe.patch_jump(0x29bd7b0, (const void*)&s_component);
  o.exe.patch_jump(0x378800, (const void*)&s_pos);
  o.exe.patch_jump(0x29bd860, (const void*)&s_findFast);
  o.exe.patch_jump(0x29bea20, (const void*)&s_findSlow);
  o.exe.patch_jump(0x36a8c30, (const void*)&s_joint);
  o.exe.patch_jump(0x2c97530, (const void*)&s_camera);
  o.exe.patch_jump(0x2c847c0, (const void*)&s_visible);
  const auto resolve = o.fn<MSABI void (*)(uint8_t*)>(0x10d26e0);
  PortEngine engine;
  Tally t{"resolver 0x10d26e0 (with 0x10d6a70, 0x10d6bd0)"};
  for (size_t b = 0; b < sizeof g_c[0]; b += 8) Both<uint64_t>(b, r.next());
  for (auto& b : g_camera) b = uint8_t(r.next());
  Both<uint64_t>(0x2bad0, uint64_t(g_used));
  long slots = 0, alive = 0, fractions = 0, masks = 0, clear = 0;
  for (long i = 0; i < n; ++i) {
    RandomWorld(r);
    o.exe.ref<uint32_t>(0xc10e6f4) = uint32_t(r.next());
    for (size_t off = 0x2b53c; off < 0x2b588; off += 4) Both<uint32_t>(off, r.chance(50) ? r.u(16) : uint32_t(r.next()));
    g_used[0] = g_used[1] = 0;
    Both<int32_t>(0x2bae0, r.chance(80) ? 0x7f : r.chance(50) ? int32_t(r.u(0x80)) : -1);
    const int count = int(r.u(7));
    for (int j = 0; j < count; ++j) {
      const uint32_t k = r.chance(50) ? r.u(8) : r.u(0x80);
      g_used[k >> 6] |= 0x8000000000000000ull >> (k & 63);
      const size_t S = 0x58 + size_t(k) * 0x568;
      for (size_t b = 0; b < 0x568; b += 8) Both<uint64_t>(S + b, r.next());
      Both<uint32_t>(S + 0xc, r.u(16));
      Both<uint32_t>(S + 0x10, r.u(8));
      for (size_t group : {0x138, 0x248}) {
        Both<uint8_t>(S + group + 1, uint8_t(r.u(9)));
        for (int e = 0; e < 8; ++e) Both<uint32_t>(S + group + 0x10 + 8 * size_t(e), r.chance(80) ? r.u(64) : uint32_t(r.next()));
      }
      Both<uint8_t>(S + 0x520, uint8_t(get<uint8_t>(g_c[0] + S + 0x520) & 0xfe));  // 0x10d7000 is not ported
    }
    slots += count;
    g_log[0].clear(), g_log[1].clear();
    resolve(g_c[0]);
    rt::ResolveColliderSlots(g_c[1], engine);
    ++t.cases, t.checks += 2;
    for (uint32_t k = 0; k < 0x80; ++k) {
      if (!(g_used[k >> 6] & (0x8000000000000000ull >> (k & 63))) || int32_t(k) > get<int32_t>(g_c[0] + 0x2bae0)) continue;
      const uint8_t* S = g_c[0] + 0x58 + size_t(k) * 0x568;
      alive += g.actorOf[get<uint32_t>(S + 0xc) & 15] != 0;
      fractions += get<float>(S + 0x55c) > 0.0f;
      masks += get<uint64_t>(S + 0x140) != 0;
      clear += S[0x95] + S[0xb5] + S[0xd5] + S[0x75];
    }
    const bool bad = std::memcmp(g_c[0], g_c[1], sizeof g_c[0]) != 0 || g_log[0].v != g_log[1].v;
    if (bad) {
      ++t.bad;
      if (t.shown++ < 4) {
        std::fprintf(stderr, "%s case %ld: logs %zu / %zu bytes\n", t.name, i, g_log[0].v.size(), g_log[1].v.size());
        int budget = 8;
        DiffReport("collider", g_c[0], g_c[1], sizeof g_c[0], &budget);
        for (int side = 0; side < 2 && g_log[0].v != g_log[1].v; ++side) {
          std::fprintf(stderr, "   %s:", side ? "port" : "orig");
          for (size_t k = 0; k + 12 <= g_log[side].v.size() && k < 12 * 40; k += 12)
            std::fprintf(stderr, " %u(%x,%x)", get<uint32_t>(g_log[side].v.data() + k), get<uint32_t>(g_log[side].v.data() + k + 4), get<uint32_t>(g_log[side].v.data() + k + 8));
          std::fprintf(stderr, "\n");
        }
      }
      std::memcpy(g_c[1], g_c[0], sizeof g_c[0]);
    }
  }
  t.report();
  std::printf("  %ld used slots, %ld with a live target, %ld visible fractions above 0, %ld joint masks set, %ld clear line / path bytes\n", slots, alive, fractions, masks, clear);
  return t.bad ? 1 : 0;
}
