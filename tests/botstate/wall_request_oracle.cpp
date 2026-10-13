// Oracle test of port/botstate/wall_request.cpp: the original 0x4bd5f0 (BehaviorBotReactGraph's wall stick request) from Spider-Man2.exe next to the port on one random
// behavior, feature, bot and wall entity. The original's own code runs for the parallel test 0x4c1640, Normalize, the matrix test 0x3119160, Mat4_Mul and
// Mat4_InverseAffine (against the port's and the ported math); the lookups 0x28a8970 / 0x29bd860 / 0x29bea20 / 0x29bd7b0, the tracker's 0x16e7b70, the request's base
// 0x3674cd0 (which fills the 0x7c bytes with the case's pattern, so every byte of the request is compared), the handle calls 0x34d2b30 / 0x34d2ea0 / 0x34d2c40, the
// moving surface 0x3535590 and its vf10 / vf11, the parameter 0x3426610, 0x606700, 0x9fa520, 0x30838d0, the queue 0x327c590, 0x3277e50 and 0x4b1ad0 are logging stubs
// over the same answers; the parallel update's queue (globals 0xc1e3d78 .. 0xc1e3da0) is the test's own arrays.
// Compared: the returned byte, the request's 0x7c bytes as queued, the queue's entry and the call logs (every argument).
// Usage: botstate_wall_request_oracle <recordings> <testset> [cases] [seed] (the two paths are unused)
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/wall_hit.h"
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
  float gate() {  // a scale around its gate: 0, -0, NaN, negative, positive
    switch (u(8)) {
      case 0: return 0.0f;
      case 1: return -0.0f;
      case 2: return __builtin_bit_cast(float, 0x7fc00000u);
      case 3: return -1.0f;
      default: return uni(0.5f, 2.0f);
    }
  }
  Vec3 vec(float k) { return {uni(-k, k), uni(-k, k), uni(-k, k)}; }
  Vec3 unit() {
    for (;;) {
      const Vec3 v = vec(1.0f);
      const float l = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
      if (l > 0.1f) return {v.x / l, v.y / l, v.z / l};
    }
  }
};
enum Call : uint32_t { kBot = 1, kEntity, kFind, kTracker, kBase, kHandleInit, kFromEntity, kHandleSet, kSurface, kCarryDir, kCarryPoint, kParameter, kHandle, kTest6c, kMark, kSerial, kDefer, kEntryInit, kRequest, kStarted };
constexpr uint32_t kClasses[2] = {0xb87d740, 0xb87a000};
constexpr int kSlots = 4;

std::vector<uint32_t> g_log[2];
alignas(32) uint8_t g_b[0x500], g_p8[0x100], g_f[0x80], g_bot[0x100], g_botObj[0x100], g_ent[0x100], g_entObj[0x100], g_joints[8 * 64], g_comp[2][0x440], g_c6c[0x200], g_c68[0x200], g_class[0x20],
    g_surface[0x20], g_queued[2][0x7c], g_queueReq[kSlots * 0x100], g_queueEntry[kSlots * 0x250];
uint64_t g_surfaceVt[16], g_queueClass[kSlots], g_queueBehavior[kSlots];
struct World {
  bool obj, entity, entObj, comp[2], handleSet[2], surface, param, c6c, c6cTest, c68, serial, deferOpen;
  uint8_t paramValue, fill[0x7c];
  uint64_t handleInit, handleBits;
  uint32_t counter, capacity;
  Vec3 carriedN, carriedP;
  int handleCalls[2];
} g;

void Put(int side, std::initializer_list<uint32_t> v) { g_log[side].insert(g_log[side].end(), v); }
uint32_t Bits(float f) { return __builtin_bit_cast(uint32_t, f); }
template <class T> void Set(uint8_t* b, size_t off, T v) { std::memcpy(b + off, &v, sizeof v); }
template <class T> T Get(const uint8_t* b, size_t off) {
  T v;
  std::memcpy(&v, b + off, sizeof v);
  return v;
}

// The answers (side 0 the original's stubs, 1 the port's env).
const uint8_t* Find(int side, const uint8_t* actor, uint32_t cls) {
  if (actor != g_bot) std::abort();
  for (uint32_t i = 0; i < 2; ++i)
    if (kClasses[i] == cls) return Put(side, {kFind, i}), g.comp[i] ? g_comp[i] : nullptr;
  std::abort();
}
void Base(int side, uint8_t* req) { Put(side, {kBase}), std::memcpy(req, g.fill, sizeof g.fill); }
void HandleInit(int side, uint8_t* h) { Put(side, {kHandleInit}), std::memcpy(h, &g.handleInit, 8); }
void FromEntity(int side, uint8_t* h, const uint8_t* actor) {
  if (actor && actor != g_ent) std::abort();
  Put(side, {kFromEntity, actor != nullptr});
  std::memcpy(h, &g.handleBits, 8);
}
bool HandleSet(int side, const uint8_t* h) {
  if (Get<uint64_t>(h, 0) != g.handleBits) std::abort();
  Put(side, {kHandleSet});
  return g.handleSet[g.handleCalls[side]++ ? 1 : 0];
}
Vec3 CarryDir(int side, const uint8_t* s, const Vec3& p, const Vec3& d, uint32_t last) {
  if (s != g_surface) std::abort();
  Put(side, {kCarryDir, Bits(p.x), Bits(p.y), Bits(p.z), Bits(d.x), Bits(d.y), Bits(d.z), last});
  return g.carriedN;
}
Vec3 CarryPoint(int side, const uint8_t* s, const Vec3& p, uint32_t last) {
  if (s != g_surface) std::abort();
  Put(side, {kCarryPoint, Bits(p.x), Bits(p.y), Bits(p.z), last});
  return g.carriedP;
}
bool Parameter(int side, uint8_t* out, uint32_t size, const uint8_t* params, uint32_t name) {
  Put(side, {kParameter, size, uint32_t(params - g_b), name});
  if (g.param) *out = g.paramValue;
  return g.param;
}
const uint8_t* Handle(int side, const uint8_t* h) {
  Put(side, {kHandle, uint32_t(h - g_b)});
  if (h == g_b + 0x6c) return g.c6c ? g_c6c : nullptr;
  if (h == g_b + 0x68) return g.c68 ? g_c68 : nullptr;
  std::abort();
}
void Queue(int side, const uint8_t* cls, const uint8_t* req) {
  if (cls != g_class) std::abort();
  Put(side, {kRequest});
  std::memcpy(g_queued[side], req, 0x7c);
}

MSABI const uint8_t* s_actor(const uint8_t* p) {
  if (p == g_b + 0x48) return Put(0, {kBot}), g_bot;
  if (p == g_f + 0x24) return Put(0, {kEntity}), g.entity ? g_ent : nullptr;
  std::abort();
}
MSABI const uint8_t* s_findFast(const uint8_t* p, const void* cls) {
  if (!Get<uint16_t>(p - 0x80, 0x88)) std::abort();
  return Find(0, p - 0x80, uint32_t(uint64_t(cls) - ts::Oracle::get().exe.base));
}
MSABI const uint8_t* s_findSlow(const uint8_t* p, const void* cls) {
  if (Get<uint16_t>(p - 0x58, 0x88)) std::abort();
  return Find(0, p - 0x58, uint32_t(uint64_t(cls) - ts::Oracle::get().exe.base));
}
MSABI void s_tracker(const uint8_t* t) { t == g_comp[0] ? Put(0, {kTracker}) : std::abort(); }
MSABI void s_base(uint8_t* req) { Base(0, req); }
MSABI void s_handleInit(uint8_t* h) { HandleInit(0, h); }
MSABI const uint8_t* s_class() { return g_class; }
MSABI void s_fromEntity(uint8_t* h, const uint8_t* actor) { FromEntity(0, h, actor); }
MSABI uint8_t s_handleSet(const uint8_t* h) { return HandleSet(0, h); }
MSABI const uint8_t* s_surface(const uint8_t* actor) {
  if (actor != g_ent) std::abort();
  Put(0, {kSurface});
  return g.surface ? g_surface : nullptr;
}
MSABI const Vec3* s_carryDir(const uint8_t* s, Vec3* out, const Vec3* p, const Vec3* d, uint32_t last) { return *out = CarryDir(0, s, *p, *d, last), out; }
MSABI const Vec3* s_carryPoint(const uint8_t* s, Vec3* out, const Vec3* p, uint32_t last) { return *out = CarryPoint(0, s, *p, last), out; }
MSABI uint8_t s_parameter(uint8_t* out, uint32_t size, const uint8_t* params, uint32_t name) { return Parameter(0, out, size, params, name); }
MSABI const uint8_t* s_handle(const uint8_t* h) { return Handle(0, h); }
MSABI uint8_t s_test6c(const uint8_t* c) { return c == g_c6c ? (Put(0, {kTest6c}), g.c6cTest) : (std::abort(), 0); }
MSABI void s_mark(const uint8_t* actor, uint32_t a, uint32_t b) { actor == g_bot ? Put(0, {kMark, a, b}) : std::abort(); }
MSABI uint8_t s_serial() { return Put(0, {kSerial}), g.serial; }
MSABI void* s_memcpy(void* to, const void* from, size_t size) {
  Put(0, {kDefer, uint32_t(size)});
  return std::memcpy(to, from, size);
}
MSABI void s_entryInit(const uint8_t* entry) { Put(0, {kEntryInit, uint32_t((entry - g_queueEntry) / 0x250), uint32_t((entry - g_queueEntry) % 0x250)}); }
MSABI void s_queue(const uint8_t* b, const uint8_t* cls, const uint8_t* req) { b == g_b ? Queue(0, cls, req) : std::abort(); }
MSABI void s_started(const uint8_t* b, uint32_t x, uint32_t y, uint32_t z) { b == g_b ? Put(0, {kStarted, x, y, z}) : std::abort(); }

struct PortEnv final : botstate::WallStickEnv {
  const uint8_t* BotActor() override { return Put(1, {kBot}), g_bot; }
  const uint8_t* FindComponent(const uint8_t* actor, uint32_t cls) override { return Find(1, actor, cls); }
  void TrackerEffectStuck(const uint8_t* t) override { t == g_comp[0] ? Put(1, {kTracker}) : std::abort(); }
  void InitBase(uint8_t* req) override { Base(1, req); }
  void HandleInit(uint8_t* h) override { ::HandleInit(1, h); }
  const uint8_t* StateClass() override { return g_class; }
  const uint8_t* EntityActor(const uint8_t* h) override {
    if (h != g_f + 0x24) std::abort();
    return Put(1, {kEntity}), g.entity ? g_ent : nullptr;
  }
  void HandleFromEntity(uint8_t* h, const uint8_t* actor) override { FromEntity(1, h, actor); }
  bool HandleSet(const uint8_t* h) override { return ::HandleSet(1, h); }
  const uint8_t* MovingSurface(const uint8_t* actor) override {
    if (actor != g_ent) std::abort();
    Put(1, {kSurface});
    return g.surface ? g_surface : nullptr;
  }
  Vec3 CarryDir(const uint8_t* s, const Vec3& p, const Vec3& d) override { return ::CarryDir(1, s, p, d, 0xffffffffu); }
  Vec3 CarryPoint(const uint8_t* s, const Vec3& p) override { return ::CarryPoint(1, s, p, 0xffffffffu); }
  bool Parameter(uint8_t* out, const uint8_t* params) override { return ::Parameter(1, out, 1, params, 0x73874e82); }
  const uint8_t* ComponentFromHandle(const uint8_t* h) override { return Handle(1, h); }
  bool Component6cTest(const uint8_t* c) override { return c == g_c6c ? (Put(1, {kTest6c}), g.c6cTest) : (std::abort(), false); }
  void MarkActor(const uint8_t* actor, uint32_t a, uint32_t b) override { actor == g_bot ? Put(1, {kMark, a, b}) : std::abort(); }
  bool SerialUpdate() override { return Put(1, {kSerial}), g.serial; }
  bool DeferOpen() override { return g.deferOpen; }
  void DeferState(const uint8_t* req, uint32_t size) override {  // the queue's own steps, as the original's code takes them
    if (g.counter >= g.capacity) return;
    Put(1, {kDefer, size, kEntryInit, g.counter, 0});
    std::memcpy(g_queued[1], req, size);
  }
  void RequestState(const uint8_t* cls, const uint8_t* req) override { Queue(1, cls, req); }
  void ReactionStarted(uint32_t x, uint32_t y, uint32_t z) override { Put(1, {kStarted, x, y, z}); }
};

// A rotation with a translation, made off by the case: exact, slightly off unit, scaled, sheared, with a fourth element, or with an element that is not finite.
void Matrix(Rng& r, uint8_t* out, bool mayBeInfinite) {
  const Vec3 axis = r.unit();
  const float a = r.uni(-3.1f, 3.1f), c = std::cos(a), s = std::sin(a), t = 1.0f - c;
  float m[16] = {t * axis.x * axis.x + c,          t * axis.x * axis.y + s * axis.z, t * axis.x * axis.z - s * axis.y, 0.0f,
                 t * axis.x * axis.y - s * axis.z, t * axis.y * axis.y + c,          t * axis.y * axis.z + s * axis.x, 0.0f,
                 t * axis.x * axis.z + s * axis.y, t * axis.y * axis.z - s * axis.x, t * axis.z * axis.z + c,          0.0f,
                 r.uni(-50.0f, 50.0f),             r.uni(-50.0f, 50.0f),             r.uni(-50.0f, 50.0f),             1.0f};
  switch (r.u(12)) {
    case 0: m[r.u(12) / 4 * 4 + r.u(3)] += r.uni(-0.03f, 0.03f); break;                  // one element off, around the 0.01 gate
    case 1: { const int row = int(r.u(3)); const float k = 1.0f + r.uni(-0.012f, 0.012f); for (int i = 0; i < 3; ++i) m[row * 4 + i] *= k; } break;
    case 2: { const float k = r.uni(0.5f, 2.0f); for (int i = 0; i < 12; ++i) m[i] *= k; } break;
    case 3: { const int a0 = int(r.u(3)), b0 = (a0 + 1 + int(r.u(2))) % 3; const float k = r.uni(-0.02f, 0.02f); for (int i = 0; i < 3; ++i) m[a0 * 4 + i] += k * m[b0 * 4 + i]; } break;
    case 4: m[r.u(3) * 4 + 3] = r.chance(50) ? r.uni(-1.0f, 1.0f) : -0.0f; break;
    case 5: if (mayBeInfinite) m[r.u(16)] = r.chance(50) ? INFINITY : __builtin_bit_cast(float, 0x7fc00000u); break;
    case 6: m[15] = r.uni(-2.0f, 2.0f); break;
    default: break;
  }
  std::memcpy(out, m, sizeof m);
}

}  // namespace

int main(int argc, char** argv) {
  const long n = argc > 3 ? std::atol(argv[3]) : 1000000;
  Rng r{argc > 4 ? std::strtoull(argv[4], nullptr, 0) : 1};
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  o.exe.patch_jump(0x28a8970, (const void*)&s_actor);
  o.exe.patch_jump(0x29bd860, (const void*)&s_findFast);
  o.exe.patch_jump(0x29bea20, (const void*)&s_findSlow);
  o.exe.patch_jump(0x16e7b70, (const void*)&s_tracker);
  o.exe.patch_jump(0x3674cd0, (const void*)&s_base);
  o.exe.patch_jump(0x34d2b30, (const void*)&s_handleInit);
  o.exe.patch_jump(0x3f65f0, (const void*)&s_class);
  o.exe.patch_jump(0x34d2ea0, (const void*)&s_fromEntity);
  o.exe.patch_jump(0x34d2c40, (const void*)&s_handleSet);
  o.exe.patch_jump(0x3535590, (const void*)&s_surface);
  o.exe.patch_jump(0x3426610, (const void*)&s_parameter);
  o.exe.patch_jump(0x29bd7b0, (const void*)&s_handle);
  o.exe.patch_jump(0x606700, (const void*)&s_test6c);
  o.exe.patch_jump(0x9fa520, (const void*)&s_mark);
  o.exe.patch_jump(0x30838d0, (const void*)&s_serial);
  o.exe.patch_jump(0x3277e50, (const void*)&s_entryInit);
  o.exe.patch_jump(0x327c590, (const void*)&s_queue);
  o.exe.patch_jump(0x4b1ad0, (const void*)&s_started);
  *reinterpret_cast<uint64_t*>(o.exe.base + 0x529b370) = uint64_t(&s_memcpy);  // the import slot the thunk 0x506fbf9 jumps through; only the queue's copy uses it here
  *reinterpret_cast<uint64_t*>(o.exe.base + 0xc1e3d88) = uint64_t(g_queueReq);
  *reinterpret_cast<uint64_t*>(o.exe.base + 0xc1e3d80) = uint64_t(g_queueEntry);
  *reinterpret_cast<uint64_t*>(o.exe.base + 0xc1e3d90) = uint64_t(g_queueClass);
  *reinterpret_cast<uint64_t*>(o.exe.base + 0xc1e3d78) = uint64_t(g_queueBehavior);
  const float identity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};  // the static 0xa019980 is filled at run time in the game
  std::memcpy(reinterpret_cast<void*>(o.exe.base + 0xa019980), identity, sizeof identity);
  uint8_t* const deferOpen = reinterpret_cast<uint8_t*>(o.exe.base + 0xc1e3da0);
  uint32_t* const counter = reinterpret_cast<uint32_t*>(o.exe.base + 0xc1e3d98);
  uint32_t* const capacity = reinterpret_cast<uint32_t*>(o.exe.base + 0xc1e3d9c);
  g_surfaceVt[0x58 / 8] = uint64_t(&s_carryDir), g_surfaceVt[0x50 / 8] = uint64_t(&s_carryPoint);
  Set<uint64_t>(g_surface, 0, uint64_t(g_surfaceVt));
  const auto build = o.fn<MSABI uint8_t (*)(uint8_t*, uint8_t*)>(0x4bd5f0);
  PortEnv env;
  long bad = 0, shown = 0, parallel = 0, edge = 0, inJoint = 0, jointKept = 0, jointDropped = 0, carried = 0, deferred = 0, mode[3] = {}, second[3] = {}, flag8 = 0;
  for (long i = 0; i < n; ++i) {
    for (auto& x : g_b) x = uint8_t(r.next());
    for (auto& x : g_f) x = uint8_t(r.next());
    for (auto& x : g_class) x = uint8_t(r.next());
    for (auto& c : g_comp)
      for (size_t k = 0; k < sizeof c; k += 8) Set<uint64_t>(c, k, r.next());
    for (size_t k = 0; k < sizeof g_c68; k += 8) Set<uint64_t>(g_c68, k, r.next());
    if (r.chance(30)) Set<uint32_t>(g_comp[0], 0x48, 0);  // the tracker without an effect
    if (r.chance(50)) g_comp[0][0x43a] = 0;
    g = {};
    g.obj = r.chance(90), g.entity = r.chance(55), g.entObj = r.chance(88);
    g.comp[0] = r.chance(75), g.comp[1] = r.chance(45);
    g.handleSet[0] = g.entity && r.chance(50), g.handleSet[1] = g.entity && (r.chance(20) ? r.chance(50) : g.handleSet[0]);
    g.surface = r.chance(40), g.param = r.chance(25), g.c6c = r.chance(70), g.c6cTest = r.chance(60), g.c68 = r.chance(70), g.serial = r.chance(40), g.deferOpen = r.chance(70);
    g.paramValue = r.chance(40) ? 0 : uint8_t(r.next());
    for (auto& x : g.fill) x = uint8_t(r.next());
    g.handleInit = r.next(), g.handleBits = r.next();
    g.capacity = r.u(kSlots + 1), g.counter = r.u(kSlots + 2);
    g.carriedN = r.unit(), g.carriedP = r.vec(60.0f);
    *deferOpen = g.deferOpen, *counter = g.counter, *capacity = g.capacity;
    Set<uint64_t>(g_b, 8, uint64_t(g_p8));
    Set<uint64_t>(g_p8, 0x78, r.chance(80) ? r.next() | 1 : 0);
    g_b[0x34] = r.chance(50) ? 0xe : uint8_t(r.next());
    Set<uint64_t>(g_bot, 0, g.obj ? uint64_t(g_botObj) : 0);
    Set<uint16_t>(g_bot, 0x88, r.chance(50) ? 0 : uint16_t(1 + r.u(3)));
    const Vec3 up = r.chance(60) ? Vec3{0.0f, 1.0f, 0.0f} : r.chance(10) ? Vec3{0.0f, 0.0f, 0.0f} : r.unit(), forward = r.chance(10) ? Vec3{0.0f, 0.0f, 0.0f} : r.unit();
    Set<Vec3>(g_botObj, 0x10, up), Set<Vec3>(g_botObj, 0x20, forward);
    Set<float>(g_botObj, 0x74, r.chance(75) ? (r.chance(60) ? 1.0f : r.uni(0.5f, 2.0f)) : r.gate()), Set<float>(g_botObj, 0x78, r.chance(75) ? (r.chance(60) ? 1.0f : r.uni(0.5f, 2.0f)) : r.gate());
    // the feature: its kind, a normal that is now and then along the bot's up or forward (around the parallel test's 1e-4), its joint
    const uint32_t kind = r.chance(92) ? 5 + r.u(5) : uint32_t(r.next());
    Set<uint32_t>(g_f, 0x34, kind);
    Vec3 normal = r.unit();
    if (r.chance(30)) {
      const Vec3 along = r.chance(50) ? up : forward, off = r.unit();
      const float k = r.chance(50) ? 0.0f : std::pow(10.0f, r.uni(-5.5f, -2.5f)), sign = r.chance(50) ? 1.0f : -1.0f;
      normal = {sign * along.x + k * off.x, sign * along.y + k * off.y, sign * along.z + k * off.z};
    } else if (r.chance(4)) {
      normal = {0.0f, 0.0f, 0.0f};
    }
    Set<Vec3>(g_f, 0, r.vec(60.0f)), Set<Vec3>(g_f, 0xc, normal);
    if (r.chance(15)) Set<uint32_t>(g_f, 0x24, 0);
    const int16_t joint = r.chance(45) ? int16_t(r.u(8)) : r.chance(70) ? int16_t(-1) : int16_t(-1 - int(r.u(30000)));
    Set<int16_t>(g_f, 0x30, joint);
    // the wall's entity: an object (always a rigid one when the feature names a joint: the original reads through it) and its joint matrices
    const bool object = g.entObj || joint >= 0;
    Set<uint64_t>(g_ent, 0, object ? uint64_t(g_entObj) : 0);
    Matrix(r, g_entObj, false);
    g_entObj[0x5f] = joint >= 0 ? 0 : uint8_t(r.u(2));
    Set<uint64_t>(g_entObj, 0xd8, uint64_t(g_joints));
    for (int k = 0; k < 8; ++k) Matrix(r, g_joints + 64 * k, true);
    g_log[0].clear(), g_log[1].clear();
    std::memset(g_queued, 0xee, sizeof g_queued);
    std::memset(g_queueReq, 0xee, sizeof g_queueReq);
    std::memset(g_queueClass, 0, sizeof g_queueClass), std::memset(g_queueBehavior, 0, sizeof g_queueBehavior);
    const uint8_t want = build(g_b, g_f);
    const uint8_t got = botstate::WallStickRequest(g_b, g_f, env);
    bool queueOk = true;
    const bool wasDeferred = *counter != g.counter;
    if (wasDeferred) {
      queueOk = *counter == g.counter + 1;
      if (g.counter < g.capacity) {
        std::memcpy(g_queued[0], g_queueReq + 0x100 * g.counter, 0x7c);
        queueOk = queueOk && g_queueClass[g.counter] == uint64_t(g_class) && g_queueBehavior[g.counter] == uint64_t(g_b);
      }
    }
    const uint8_t* q = g_queued[0];
    const bool kept = q[4] == 0x7c;
    if (kept) {
      deferred += wasDeferred, edge += kind - 7 <= 1;
      parallel += Get<uint32_t>(q, 0x50) == 0 && Get<uint32_t>(q, 0x54) == 0x3f800000u && Get<uint32_t>(q, 0x58) == 0;
      ++mode[Get<uint32_t>(q, 0x74) == 1 ? 1 : Get<uint32_t>(q, 0x74) == 2 ? 2 : 0], ++second[Get<uint32_t>(q, 0x60) % 3], flag8 += (q[0x78] & 8) != 0;
    }
    for (size_t k = 0; k < g_log[0].size(); ++k) {
      inJoint += g_log[0][k] == kSurface, carried += g_log[0][k] == kCarryPoint;
    }
    if (kept && std::find(g_log[0].begin(), g_log[0].end(), uint32_t(kSurface)) != g_log[0].end()) (Get<int16_t>(q, 0x5c) >= 0 ? jointKept : jointDropped)++;
    if (want != got || !queueOk || std::memcmp(g_queued[0], g_queued[1], 0x7c) || g_log[0] != g_log[1]) {
      ++bad;
      if (shown++ < 5) {
        std::fprintf(stderr, "case %ld: ret orig %u port %u, queue %d, kind %u joint %d\n", i, want, got, int(queueOk), kind, joint);
        for (size_t k = 0; k < 0x7c; k += 4)
          if (std::memcmp(g_queued[0] + k, g_queued[1] + k, 4)) std::fprintf(stderr, "  request +%#zx: orig %08x port %08x\n", k, Get<uint32_t>(g_queued[0], k), Get<uint32_t>(g_queued[1], k));
        for (int side = 0; side < 2; ++side) {
          std::fprintf(stderr, "  %s:", side ? "port" : "orig");
          for (uint32_t v : g_log[side]) std::fprintf(stderr, " %x", v);
          std::fprintf(stderr, "\n");
        }
      }
    }
  }
  std::printf("wall stick request 0x4bd5f0: %ld cases, %ld mismatches\n", n, bad);
  std::printf("  requests on kinds 7 / 8: %ld; up left (0, 1, 0): %ld; with a wall entity's space: %ld (joint kept %ld, dropped or none %ld), carried by a surface %ld; deferred %ld\n", edge, parallel, inJoint,
              jointKept, jointDropped, carried, deferred);
  std::printf("  attach mode 0 / 1 / 2: %ld / %ld / %ld; second joint 0 / 1 / 2: %ld / %ld / %ld; flag 8: %ld\n", mode[0], mode[1], mode[2], second[0], second[1], second[2], flag8);
  return bad ? 1 : 0;
}
