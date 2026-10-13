// Oracle test of the death animation's start 0x4b4fa0 (port/bot/death_anim.cpp, msm2::bot::DeathAnim) and the hit direction tag 0x32cf830
// (msm2::bot::HitDirection): the original functions from Spider-Man2.exe beside the ports.
//  - 0x4b4fa0 on random slots, packets, params, target flags and callee answers. Every callee is a stub answering from the case, the same answers for both
//    sides, and logs its call; compared are the logs, the result and the BotStateDeathAnimGame params handed to the state change. The params' constructor
//    0x823380 and the packet's fill 0x32f1da0 are stubs that write the block from the case (the fill only what the real one writes: the direction block +0x24 .. +0x44 and +0x48 .. +0x58); the
//    direction's normalizer 0x4c1850 is the exe's own. A case without a valid slot always has the HitReactGame's last packet (the exe reads it unchecked).
//  - 0x32cf830 on random directions and facings: zero and tiny vectors, and pairs laid at the 0.707 and 0 thresholds.
// Needs the game files. Usage: bot_deathanim_oracle <recordings> <test set> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/bot_react.h"
#include "oracle.h"

using namespace msm2;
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
  bool chance(int pct) { return int(next() % 100) < pct; }
  float unit() { return float(next() >> 40) * (1.0f / 16777216.0f); }
  float range(float lo, float hi) { return lo + (hi - lo) * unit(); }
};
template <class T> void put(uint8_t* at, const T& v) { std::memcpy(at, &v, sizeof v); }

enum Id : uint32_t { kDead = 1, kParams, kHasClass, kValid, kPacket, kTarget, kDamager, kNode, kFlag, kActor, kHas, kHandle, kSetState, kPhase };
const uint32_t kClasses[] = {0x05b47e80, 0x8ee0a6de, 0x5eb70501, 0x23a898f8, 0x756eae73, 0x41b07f54, 0xfe1419ef};

struct Ctx {
  std::vector<uint8_t> log[2];
  alignas(16) uint8_t behavior[0x200] = {}, owner[0x100] = {}, slot[0x2e8] = {}, node[0x100] = {}, health[0x110] = {}, hitReact[0x40] = {}, last[0x300] = {};
  alignas(16) uint8_t lock[0x2a0] = {}, target[0x110] = {}, bot[0x100] = {}, damA[0x100] = {}, damB[0x100] = {}, paramsInit[0x88] = {}, fill[0x40] = {};
  alignas(16) uint8_t vt[0x100] = {};
  alignas(16) float posBot[4] = {}, posA[4] = {};
  bool hasLock = false, hasHealth = true, dead = true, valid = true, hasA = true, hasB = true, isKnockback = false, flag11 = false, flag22 = false, hasCls = false;
  bool has[7] = {}, comp[4] = {};
  uint64_t handle = 0, base = 0;
} c;
template <class T> void val(int who, T v) {
  auto* b = reinterpret_cast<const uint8_t*>(&v);
  c.log[who].insert(c.log[who].end(), b, b + sizeof v);
}
void bytes(int who, const void* p, size_t n) { c.log[who].insert(c.log[who].end(), static_cast<const uint8_t*>(p), static_cast<const uint8_t*>(p) + n); }
const uint8_t* lastPacket() { return c.last + 0x70; }

// ---- the callees' answers, shared by the original's stubs (who 1) and the port's env (who 0) ----
bool b_dead(int w) { return val(w, uint32_t(kDead)), c.dead; }
void b_params(int w, uint8_t* p) { val(w, uint32_t(kParams)), std::memcpy(p, c.paramsInit, bot::kDeathParamsSize); }
bool b_hasClass(int w, uint32_t cls) {
  val(w, uint32_t(kHasClass)), val(w, cls);
  for (size_t i = 0; i < 7; ++i)
    if (cls == kClasses[i]) return c.has[i];
  return c.hasCls;
}
bool b_valid(int w) { return val(w, uint32_t(kValid)), c.valid; }
void b_packet(int w, uint8_t* p, const uint8_t* packet) { val(w, uint32_t(kPacket)), val(w, uint8_t(packet == c.slot)), std::memcpy(p + 0x24, c.fill, 0x20), std::memcpy(p + 0x48, c.fill + 0x20, 0x10); }
uint32_t b_target(int w) { return val(w, uint32_t(kTarget)), uint32_t(0); }
const uint8_t* b_damager(int w) { return val(w, uint32_t(kDamager)), c.hasA ? c.damA : nullptr; }
bool b_node(int w, uint32_t hash) { return val(w, uint32_t(kNode)), val(w, hash), c.isKnockback; }
bool b_flag(int w, const uint8_t* packet, uint32_t n) { return val(w, uint32_t(kFlag)), val(w, uint8_t(packet == c.slot)), val(w, n), n == 0x11 ? c.flag11 : c.flag22; }
const uint8_t* b_actor(int w, uint32_t handle) { return val(w, uint32_t(kActor)), val(w, handle), c.hasB ? c.damB : nullptr; }
bool b_has(int w, bool ofBot, uint32_t rva) {
  val(w, uint32_t(kHas)), val(w, uint8_t(ofBot)), val(w, rva);
  return c.comp[rva == 0xaeadbc0 ? 0 : rva == 0xb8792d0 ? 1 : rva == 0xb87a210 ? 2 : 3];
}
uint64_t b_handle(int w, uint32_t handle) { return val(w, uint32_t(kHandle)), val(w, handle), c.handle; }
void b_setState(int w, const uint8_t* params) { val(w, uint32_t(kSetState)), bytes(w, params, bot::kDeathParamsSize); }
void b_phase(int w, uint32_t a, uint8_t b, uint32_t d) { val(w, uint32_t(kPhase)), val(w, a), val(w, b), val(w, d); }

// ---- the original's stubs ----
MSABI const uint8_t* s_component(const uint8_t* h) {  // 0x29bd7b0
  if (h == c.behavior + 0x80) return c.hasLock ? c.lock : nullptr;
  if (h == c.behavior + 0x70) return b_target(1), c.target;
  return c.last;  // the HitReactGame's +0x1c
}
MSABI const uint8_t* s_resolve(const uint32_t* h) {  // 0x28a8970
  if (reinterpret_cast<const uint8_t*>(h) == c.behavior + 0x48) return c.bot;
  if (reinterpret_cast<const uint8_t*>(h) == c.slot + 0x298) return b_damager(1);
  return b_actor(1, *h);
}
MSABI uint8_t s_dead(const void*) { return b_dead(1); }
MSABI const void* s_classInfo(const void*) { return nullptr; }
MSABI uint8_t s_isA(const void*, const void*) { return 1; }
MSABI uint8_t* s_paramsCtor(uint8_t* p) { return b_params(1, p), p; }
MSABI uint8_t s_hasClass(const void*, uint32_t cls, uint8_t) { return b_hasClass(1, cls); }
MSABI uint8_t s_valid(const void*) { return b_valid(1); }
MSABI void s_paramsPacket(uint8_t* p, const void*, const uint8_t* packet) { b_packet(1, p, packet); }
MSABI const float* s_position(const uint8_t* actor) { return actor == c.bot ? c.posBot : c.posA; }
MSABI uint8_t s_isKnockback(const void*, uint32_t hash) { return b_node(1, hash); }
MSABI uint8_t s_flag(const uint8_t* packet, uint32_t n) { return b_flag(1, packet, n); }
MSABI const uint8_t* s_find(const uint8_t* list, const uint8_t* key) {
  const bool ofBot = list == c.bot + 0x80 || list == c.bot + 0x58;
  return b_has(1, ofBot, uint32_t(reinterpret_cast<uint64_t>(key) - c.base)) ? c.vt : nullptr;
}
MSABI uint64_t* s_handle(uint64_t* out, const uint32_t* h) { return *out = b_handle(1, *h), out; }
MSABI void s_setState(const void*, const uint8_t* params) { b_setState(1, params); }
MSABI void s_phase(const void*, uint32_t a, uint8_t b, uint32_t d) { b_phase(1, a, b, d); }
MSABI void s_dtor(void*) {}

struct Port final : bot::DeathAnimEnv {
  const uint8_t* Lock() override { return c.hasLock ? c.lock : nullptr; }
  const uint8_t* Health() override { return c.hasHealth ? c.health : nullptr; }
  bool Dead(const uint8_t*) override { return b_dead(0); }
  void ParamsInit(uint8_t* p) override { b_params(0, p); }
  bool HasClass(uint32_t cls) override { return b_hasClass(0, cls); }
  const uint8_t* LastPacket() override { return lastPacket(); }
  bool Valid(const uint8_t*) override { return b_valid(0); }
  void ParamsPacket(uint8_t* p, const uint8_t* packet) override { b_packet(0, p, packet); }
  uint32_t TargetFlags() override {
    b_target(0);
    uint32_t a, b;
    std::memcpy(&a, c.target + 0x108, 4), std::memcpy(&b, c.target + 0x10c, 4);
    return a | b;
  }
  const uint8_t* Damager(const uint8_t*) override { return b_damager(0); }
  void BotPosition(float out[3]) override { std::memcpy(out, c.posBot, 12); }
  void Position(const uint8_t*, float out[3]) override { std::memcpy(out, c.posA, 12); }
  bool IsKnockback(const uint8_t*) override { return b_node(0, 0x1e0ba6c3); }
  bool PacketFlag(const uint8_t* packet, uint32_t n) override { return b_flag(0, packet, n); }
  const uint8_t* Actor(uint32_t handle) override { return b_actor(0, handle); }
  bool ActorHas(const uint8_t* actor, uint32_t rva) override { return b_has(0, actor == nullptr, rva); }
  uint64_t Handle(uint32_t handle) override { return b_handle(0, handle); }
  void SetState(const uint8_t* params) override { b_setState(0, params); }
  void Phase() override { b_phase(0, 9, 1, 6); }
};

float Component(Rng& r) {
  switch (r.next() % 6) {
    case 0: return 0.0f;
    case 1: return r.range(-0.0002f, 0.0002f);
    case 2: return r.chance(50) ? 0.0001f : -0.0001f;
    default: return r.range(-3.0f, 3.0f);
  }
}
}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) return std::fprintf(stderr, "usage: bot_deathanim_oracle <recordings> <test set> [cases]\n"), 2;
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
  ts::Checker k{"bot_deathanim_oracle"};
  Rng r(31);
  c.base = reinterpret_cast<uint64_t>(o.exe.base);
  const struct {
    uint64_t rva;
    const void* stub;
  } patches[] = {{0x29bd7b0, (const void*)&s_component}, {0x28a8970, (const void*)&s_resolve},      {0x29ba530, (const void*)&s_isA},      {0x823380, (const void*)&s_paramsCtor},
                 {0x3258070, (const void*)&s_hasClass},  {0x696ea0, (const void*)&s_valid},         {0x32f1da0, (const void*)&s_paramsPacket}, {0x378800, (const void*)&s_position},
                 {0x29bd860, (const void*)&s_find},      {0x29bea20, (const void*)&s_find},         {0x34d2ae0, (const void*)&s_handle},   {0x4ac790, (const void*)&s_setState},
                 {0x4b1ad0, (const void*)&s_phase},      {0x32f0f30, (const void*)&s_dtor}};
  for (const auto& p : patches) o.exe.patch_jump(p.rva, p.stub);
  auto o_death = o.fn<MSABI uint8_t (*)(void*, const void*, uint32_t, uint32_t, uint8_t, uint8_t)>(0x4b4fa0);
  auto o_dir = o.fn<MSABI uint32_t (*)(const float*, const float*, uint8_t, uint8_t, uint8_t)>(0x32cf830);
  static Port port;
  // One vtable for every object the function calls through: the Health's vf10, the component's vf9, the node's vf8, a packet's vf15.
  put<const void*>(c.vt + 10 * 8, (const void*)&s_dead);
  put<const void*>(c.vt + 9 * 8, (const void*)&s_classInfo);
  put<const void*>(c.vt + 8 * 8, (const void*)&s_isKnockback);
  put<const void*>(c.vt + 15 * 8, (const void*)&s_flag);
  put<const void*>(c.behavior + 8, c.owner);
  put<const void*>(c.owner + 0xe8, c.hitReact);
  for (int i = 0; i < n; ++i) {
    for (size_t off = 0; off + 8 <= sizeof c.slot; off += 8) put<uint64_t>(c.slot + off, r.next());
    for (size_t off = 0; off + 8 <= sizeof c.last; off += 8) put<uint64_t>(c.last + off, r.next());
    for (size_t off = 0; off + 8 <= sizeof c.node; off += 8) put<uint64_t>(c.node + off, r.next());
    for (size_t off = 0; off + 8 <= sizeof c.paramsInit; off += 8) put<uint64_t>(c.paramsInit + off, r.next());
    for (size_t off = 0; off + 8 <= sizeof c.fill; off += 8) put<uint64_t>(c.fill + off, r.next());
    for (uint8_t* obj : {c.slot, c.last, c.last + 0x70, c.node, c.health}) put<const void*>(obj, c.vt);
    for (uint8_t* packet : {c.slot, c.last + 0x70}) {
      put<int32_t>(packet + 0x150, r.chance(90) ? int32_t(r.next() % 8) : int32_t(r.next()));
      put<int32_t>(packet + 0x13c, r.chance(90) ? int32_t(r.next() % 6) : int32_t(r.next()));
      put<float>(packet + 0x158, r.chance(80) ? r.range(-0.5f, 1.5f) : std::nanf(""));
    }
    put<uint32_t>(c.slot + 0x29c, r.chance(30) ? 0 : uint32_t(r.next()));
    c.isKnockback = r.chance(50);
    put<const void*>(c.slot + 0x2c8, r.chance(75) ? c.node : nullptr);
    put<float>(c.node + 0xb4, r.chance(85) ? r.range(-0.2f, 1.0f) : std::nanf(""));
    put<float>(c.node + 0xb8, r.chance(85) ? r.range(-0.2f, 2.0f) : std::nanf(""));
    // The params' direction: zero half the time (then it comes from the two positions), a component of each kind otherwise.
    float dir[3] = {};
    if (r.chance(50))
      for (float& v : dir) v = r.chance(8) ? std::nanf("") : Component(r);
    std::memcpy(c.fill, dir, 12);
    for (int j = 0; j < 3; ++j) c.posBot[j] = r.range(-50.0f, 50.0f), c.posA[j] = r.chance(10) ? c.posBot[j] : c.posBot[j] + Component(r);
    put<uint32_t>(c.target + 0x108, r.chance(50) ? (r.chance(70) ? 0x1000u : 0u) | (r.chance(20) ? 4u : 0u) : uint32_t(r.next()));
    put<uint32_t>(c.target + 0x10c, r.chance(70) ? 0u : uint32_t(r.next()) & 0x1004u);
    c.lock[0x29a] = uint8_t(r.chance(90) ? 0 : r.next());
    c.health[0x100] = uint8_t(r.next());
    put<uint16_t>(c.bot + 0x88, uint16_t(r.next() % 2));
    put<uint16_t>(c.damB + 0x88, uint16_t(r.next() % 2));
    c.hasLock = r.chance(60), c.hasHealth = r.chance(90), c.dead = r.chance(70), c.valid = r.chance(80), c.hasA = r.chance(85), c.hasB = r.chance(85);
    c.flag11 = r.chance(50), c.flag22 = r.chance(50), c.hasCls = r.chance(50);
    for (bool& h : c.has) h = r.chance(45);
    for (bool& h : c.comp) h = r.chance(25);
    c.handle = r.next();
    put<const void*>(c.owner + 0xd8, c.hasHealth ? c.health : nullptr);
    c.behavior[0x34] = uint8_t(r.chance(40) ? 2 : r.next());
    const uint32_t hit = uint32_t(r.next()), cls = r.chance(60) ? 0 : uint32_t(r.next());
    const uint8_t forced = uint8_t(r.chance(50) ? 0 : r.next()), wait = uint8_t(r.next());
    c.log[0].clear(), c.log[1].clear();
    const uint8_t retO = o_death(c.behavior, c.slot, hit, cls, forced, wait);
    const bool retP = bot::DeathAnim(c.slot, cls, forced != 0, wait, c.behavior[0x34], port);
    k.eq_u32(retP, retO, "0x4b4fa0 result", i);
    k.eq_bytes({c.log[0].data(), c.log[0].size()}, {c.log[1].data(), c.log[1].size()}, "0x4b4fa0 calls and params", i);

    // 0x32cf830.
    alignas(16) float d[4] = {}, f[4] = {};
    if (r.chance(60)) {
      // A pair at a chosen angle, laid near the thresholds a third of the time.
      const float af = r.range(-3.1415927f, 3.1415927f);
      const float edges[] = {0.0f, 0.7853982f, 1.5707964f, 2.3561945f, 3.1415927f, -0.7853982f, -1.5707964f, -2.3561945f};
      const float ad = af + (r.chance(35) ? edges[r.next() % 8] + r.range(-1e-3f, 1e-3f) : r.range(-3.1415927f, 3.1415927f));
      const float lf = r.range(0.01f, 5.0f), ld = r.range(0.0005f, 5.0f);
      f[0] = std::cos(af) * lf, f[2] = std::sin(af) * lf, d[0] = std::cos(ad) * ld, d[2] = std::sin(ad) * ld;
      f[1] = r.range(-1.0f, 1.0f), d[1] = r.range(-1.0f, 1.0f);
    } else {
      for (int j = 0; j < 3; ++j) d[j] = r.chance(4) ? std::nanf("") : Component(r), f[j] = r.chance(4) ? std::nanf("") : Component(r);
    }
    const bool two = r.chance(40), sides = r.chance(25), mirror = r.chance(40);
    k.eq_u32(bot::HitDirection(d, f, two, sides, mirror), o_dir(d, f, two, sides, mirror), "0x32cf830", i);
  }
  std::fprintf(stderr, "%d cases\n", n);
  return k.report();
}
