// Oracle test of BotReactKnockUpNodeDef's executor 0x4b89b0 (msm2::bot::KnockUpNode, port/bot/knock_up_node.cpp): the original function from
// Spider-Man2.exe beside the port, on random nodes, slots, behaviors and callee answers.
//  - The exe's own run: the params constructor 0x847d70 and the continue test 0x4b1b70. The other callees are stubs answering from the case, the same
//    answers for both sides, logging their calls; the state change is taken at once (0x30838d0 answers yes: the deferred list is not run).
//  - Compared: the logs (BotStateKnockUp's params as the state change gets them among them) and the behavior's bytes. Of the params the bytes the
//    constructor leaves are not compared (+0x1d .. +0x20, +0x23, +0x89 bit 7, +0x8a, +0x8b: the exe has what its stack held).
// Needs the game files. Usage: bot_knockupnode_oracle <recordings> <test set> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/bot_react.h"
#include "msm2/wam_graph.h"
#include "oracle.h"

using namespace msm2;
#define MSABI __attribute__((ms_abi))

namespace {
template <class T> void put(uint8_t* at, const T& v) { std::memcpy(at, &v, sizeof v); }
template <class T> T get(const uint8_t* at) {
  T v;
  std::memcpy(&v, at, sizeof v);
  return v;
}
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
  float any(float lo, float hi) {
    static const float kSpecial[] = {0.0f, -0.0f, 1.0f, -1.0f, 4.0f, 0.5f, 2.0f};
    const uint64_t k = next() % 16;
    if (k == 0) return std::nanf("");
    if (k < 5) return kSpecial[next() % (sizeof kSpecial / sizeof kSpecial[0])];
    return range(lo, hi);
  }
};
enum Id : uint32_t {
  kXorshift = 1, kPacketFlag, kBaseDirection, kVelocity, kInterruptComp, kInterruptAnim, kInterruptMsg, kSetState, kVf31, kValue, kSlot, kHeld, kSettled,
  kEffect, kWall,
};
constexpr int32_t kLive = 0x1234;

struct Ctx {
  std::vector<uint8_t> log[2];
  alignas(16) uint8_t behavior[0x4c0] = {}, slot[0x2f0] = {}, node[0x150] = {}, cache[0x140] = {}, move[0x100] = {}, moveClass[0x30] = {}, synced[0x100] = {};
  alignas(16) uint8_t inst[0x410] = {}, obj8[0x40] = {}, hitReact[0x360] = {}, comp[0x40] = {}, mover[0x20] = {}, anim[0x80] = {}, config[0x20] = {};
  alignas(16) uint8_t botActor[0x90] = {}, damagerActor[0x90] = {}, vt[0x140] = {}, classInfo[0x20] = {};
  bool hasMove = true, inSynced = false, hasInst = true, packetFlag = false, hasBot = true, hasDamager = true, hasHitReact = true, isHitReact = true;
  bool hasImpact = false, configFlag = false, hasComp = false;
  uint32_t draw = 0;
  int32_t syncedInst = 0, playing = 0;
  uint64_t handle64 = 0, base0 = 0;
  float base[3] = {}, impact[3] = {}, vel[3] = {}, pos[3] = {}, dpos[3] = {};
} c;
uint32_t canon(float f) {
  uint32_t b;
  std::memcpy(&b, &f, 4);
  return (b & 0x7f800000u) == 0x7f800000u && (b & 0x7fffffu) ? 0x7fc00000u : b;
}
template <class T> void val(int who, T v) {
  auto* b = reinterpret_cast<const uint8_t*>(&v);
  c.log[who].insert(c.log[who].end(), b, b + sizeof v);
}
void b_id(int w, uint32_t id) { val(w, id); }
void b_u32(int w, uint32_t id, uint32_t v) { val(w, id), val(w, v); }
void b_baseDirection(int w, uint32_t type, bool damager, float* out) { val(w, uint32_t(kBaseDirection)), val(w, type), val(w, uint8_t(damager)), std::memcpy(out, c.base, 12); }
void b_interrupt(int w, uint32_t damager) {
  if (c.hasComp) b_id(w, kInterruptComp);
  if (get<const uint8_t*>(c.cache + 0x50)) b_id(w, kInterruptAnim);
  b_u32(w, kInterruptMsg, damager);
}
// The params as the state change gets them: every 4-byte slot with a NaN made the one NaN, the bytes the constructor leaves cleared.
void b_setState(int w, const uint8_t* p) {
  uint8_t q[bot::kKnockUpParamsSize];
  std::memcpy(q, p, sizeof q);
  for (size_t off : {0x1d, 0x1e, 0x1f, 0x20, 0x23, 0x8a, 0x8b}) q[off] = 0;
  q[0x89] &= 0x7f;
  for (size_t off = 0x40; off < 0x88; off += 4) put<uint32_t>(q + off, canon(get<float>(q + off)));
  val(w, uint32_t(kSetState));
  c.log[w].insert(c.log[w].end(), q, q + sizeof q);
}
void b_started(int w, uint32_t hit, uint8_t held) { b_id(w, kVf31), b_u32(w, kValue, 3), b_u32(w, kSlot, hit), b_u32(w, kHeld, held), b_id(w, kSettled); }
void b_effect(int w, uint32_t count, uint32_t damager, uint32_t type) { val(w, uint32_t(kEffect)), val(w, count), val(w, damager), val(w, type); }
void b_wall(int w, bool heavy, uint64_t node148) { val(w, uint32_t(kWall)), val(w, uint8_t(heavy)), val(w, node148); }

// ---- the original's stubs ----
MSABI uint64_t* s_handle64(uint64_t* out, void*) { return *out = c.handle64, out; }
MSABI const uint8_t* s_move(void*) { return c.hasMove ? c.move : nullptr; }
MSABI const uint8_t* s_classInfo() { return c.classInfo; }
MSABI const uint8_t* s_state(void*, void*, int) { return c.inSynced ? c.synced : nullptr; }
MSABI int32_t* s_stateInst(void*, int32_t* out) { return *out = c.syncedInst, out; }
MSABI const uint8_t* s_instance(void*, int32_t handle) { return c.hasInst && handle == kLive ? c.inst : nullptr; }
MSABI uint32_t s_xorshift() { return b_id(1, kXorshift), c.draw; }
MSABI const uint8_t* s_resolve(const uint8_t* h) {
  if (h == c.behavior + 0x48) return c.hasBot ? c.botActor : nullptr;
  return c.hasDamager ? c.damagerActor : nullptr;
}
MSABI void s_baseDirection(void*, float* out, uint32_t type, const uint8_t* damager, void*) { b_baseDirection(1, type, damager != nullptr, out); }
MSABI uint8_t* s_component(const uint8_t* h) {
  if (h == c.obj8 + 0x1c) return c.hasHitReact ? c.hitReact : nullptr;
  if (h == c.hitReact + 0x358) return c.hasImpact ? c.comp : nullptr;
  std::fprintf(stderr, "0x29bd7b0 of an unknown handle\n"), std::abort();
}
MSABI uint8_t s_isA(void*, void*) { return c.isHitReact; }
MSABI float* s_impactDirection(void*, float* out) { return std::memcpy(out, c.impact, 12), out; }
MSABI const float* s_position(const uint8_t* actor) { return actor == c.botActor ? c.pos : c.dpos; }
MSABI uint8_t s_configFlag(void*) { return c.configFlag; }
MSABI int32_t* s_playing(void*, int32_t* out, int) { return *out = c.playing, out; }
MSABI uint8_t* s_find(void*, void*) { return c.hasComp ? c.comp : nullptr; }
MSABI void s_interruptComp(void*) { b_id(1, kInterruptComp); }
MSABI void s_interruptAnim(void*, int) { b_id(1, kInterruptAnim); }
MSABI void* s_message(void*, uint32_t hash, uint32_t, const uint32_t* damager) { return b_u32(1, hash == 0xae5b1092 ? kInterruptMsg : 0u, *damager), nullptr; }
MSABI uint8_t s_immediate() { return 1; }
MSABI void s_setState(void*, void*, const uint8_t* p) { b_setState(1, p); }
MSABI void s_value(const uint8_t* v, uint8_t x) { b_u32(1, v == c.behavior + 0x34 ? kValue : 0u, x); }
MSABI void s_slot(void*, void*, uint32_t hit) { b_u32(1, kSlot, hit); }
MSABI void s_held(void*, uint8_t v) { b_u32(1, kHeld, v); }
MSABI void s_settled(void*, int) { b_id(1, kSettled); }
MSABI const uint8_t* s_array(const uint8_t*) { return c.comp; }
MSABI void s_effect(void*, void*, uint32_t count, uint32_t damager, uint32_t type) { b_effect(1, count, damager, type); }
MSABI const uint8_t* s_null(void*) { return nullptr; }
MSABI void* s_self(void* self) { return self; }
MSABI void s_wall(void*, void*, uint64_t node148, const uint8_t* obj, uint64_t, uint64_t, float) {
  const bool heavy = get<uint64_t>(obj) == c.base0 + 0x531eb30;
  // The light kind must be the one with its second member off: +0x2c 0, bit 1 of +8 and of +0x18.
  const bool ok = heavy || (get<uint64_t>(obj) == c.base0 + 0x531ebd0 && get<float>(obj + 0x2c) == 0.0f && (obj[8] & 2) && (obj[0x18] & 2));
  b_wall(1, heavy, ok ? node148 : ~node148);
}
MSABI uint8_t v_packetFlag(void*, uint32_t n) { return b_u32(1, kPacketFlag, n), c.packetFlag; }
MSABI float* v_velocity(void*, float* out, uint8_t) { return b_id(1, kVelocity), std::memcpy(out, c.vel, 12), out; }
MSABI void v_vf31(void*, int, int) { b_id(1, kVf31); }
MSABI const uint8_t* v_classInfo(void*) { return c.classInfo; }

struct Port final : bot::KnockUpNodeEnv {
  const ts::Oracle* o = nullptr;
  void ParamsInit(uint8_t* p) override { bot::KnockUpParamsInit(p); }
  uint64_t Handle(uint32_t) override { return c.handle64; }
  const uint8_t* Move(uint32_t) override { return c.hasMove ? c.move : nullptr; }
  const uint8_t* SyncedState() override { return c.inSynced ? c.synced : nullptr; }
  bool SyncedClass(uint32_t* cls) override { return c.hasInst && c.syncedInst == kLive ? (*cls = get<uint32_t>(c.inst), true) : false; }
  bool PacketFlag(const uint8_t*, uint32_t n) override { return b_u32(0, kPacketFlag, n), c.packetFlag; }
  uint32_t Xorshift() override { return b_id(0, kXorshift), c.draw; }
  const uint8_t* Damager(uint32_t) override { return c.hasDamager ? c.damagerActor : nullptr; }
  void BaseDirection(uint32_t type, const uint8_t* damager, const uint8_t*, float* out) override { b_baseDirection(0, type, damager != nullptr, out); }
  bool ImpactDirection(float* out) override {
    const bool has = get<const uint8_t*>(c.cache + 0xe8) && c.hasHitReact && c.isHitReact && c.hasImpact;
    if (has) std::memcpy(out, c.impact, 12);
    return has;
  }
  void MoverVelocity(float* out) override { b_id(0, kVelocity), std::memcpy(out, c.vel, 12); }
  void BotPosition(float* out) override {
    if (c.hasBot) std::memcpy(out, c.pos, 12);
    else out[0] = out[1] = out[2] = 0.0f;
  }
  void Position(const uint8_t*, float* out) override { std::memcpy(out, c.dpos, 12); }
  bool ConfigFlag() override { return get<const uint8_t*>(c.cache + 0x78) && c.configFlag; }
  const uint8_t* PlayingInstance() override { return get<const uint8_t*>(c.cache + 0x50) && c.hasInst && c.playing == kLive ? c.inst : nullptr; }
  void Interrupt(uint32_t damager) override { b_interrupt(0, damager); }
  void SetState(const uint8_t* p) override { b_setState(0, p); }
  void Started(const uint8_t*, uint32_t hit, uint8_t held) override { b_started(0, hit, held); }
  void Effect(const uint8_t* node, uint32_t damager, uint32_t type) override { b_effect(0, get<uint32_t>(node + 0x120), damager, type); }
  void WallReaction(const uint8_t*, bool heavy, uint64_t node148) override { b_wall(0, heavy, node148); }
  int32_t FlagIndex(uint32_t i) override { return get<int32_t>(o->fn<uint8_t*>(0x991f460) + 4 * i); }
};

void Fill(Rng& r, uint8_t* p, size_t n) {
  for (size_t off = 0; off + 8 <= n; off += 8) put<uint64_t>(p + off, r.next());
}
uint8_t Flag(Rng& r) { return uint8_t(r.chance(50) ? 0 : r.chance(80) ? 1 : r.next()); }
}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) return std::fprintf(stderr, "usage: bot_knockupnode_oracle <recordings> <test set> [cases]\n"), 2;
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
  ts::Checker k{"bot_knockupnode_oracle"};
  Rng r(59);
  c.base0 = reinterpret_cast<uint64_t>(o.exe.base);
  const struct {
    uint64_t rva;
    const void* stub;
  } patches[] = {
      {0x34d2ae0, (const void*)&s_handle64},     {0xfbe2c0, (const void*)&s_move},            {0x3f6410, (const void*)&s_classInfo},
      {0x327c1c0, (const void*)&s_state},        {0x32e9060, (const void*)&s_stateInst},      {0x28b6720, (const void*)&s_instance},
      {0x307ec20, (const void*)&s_xorshift},     {0x28a8970, (const void*)&s_resolve},        {0x4afdd0, (const void*)&s_baseDirection},
      {0x29bd7b0, (const void*)&s_component},    {0x29ba530, (const void*)&s_isA},            {0x6097f0, (const void*)&s_impactDirection},
      {0x378800, (const void*)&s_position},      {0x3eeea0, (const void*)&s_configFlag},      {0x28d2480, (const void*)&s_playing},
      {0x29bd860, (const void*)&s_find},         {0x29bea20, (const void*)&s_find},           {0x2991bd0, (const void*)&s_interruptComp},
      {0x28caf40, (const void*)&s_interruptAnim}, {0x2a3f080, (const void*)&s_message},       {0x30838d0, (const void*)&s_immediate},
      {0x3f5ba0, (const void*)&s_classInfo},     {0x327c590, (const void*)&s_setState},       {0x3676910, (const void*)&s_value},
      {0x4b1810, (const void*)&s_slot},          {0x4b25a0, (const void*)&s_held},            {0x4b1350, (const void*)&s_settled},
      {0x3098730, (const void*)&s_array},        {0x4aeac0, (const void*)&s_effect},          {0x69ade0, (const void*)&s_null},
      {0x18b1620, (const void*)&s_self},         {0x18b1790, (const void*)&s_self},           {0x18b16e0, (const void*)&s_self},
      {0x18b1890, (const void*)&s_self},         {0x4aecf0, (const void*)&s_wall}};
  for (const auto& p : patches) o.exe.patch_jump(p.rva, p.stub);
  auto o_node = o.fn<MSABI uint8_t (*)(uint8_t*, const uint8_t*, uint32_t, const uint8_t*)>(0x4b89b0);
  static Port port;
  port.o = &o;
  const std::pair<int, const void*> slots[] = {{9, (const void*)&v_classInfo}, {15, (const void*)&v_packetFlag}, {16, (const void*)&v_velocity}, {31, (const void*)&v_vf31}};
  for (const auto& [slot, fn] : slots) put<const void*>(c.vt + slot * 8, fn);
  put<const void*>(c.mover, c.vt), put<const void*>(c.hitReact, c.vt);
  put<const void*>(c.move + 0x98, c.moveClass);
  put<uint32_t>(c.classInfo + 0xc, wam::Crc32Name("BotStateKnockUp"));  // the class info the constructor reads its crc from (0x3f5ba0, a stub)
  alignas(16) static uint8_t b0[sizeof c.behavior], bO[sizeof c.behavior];
  for (int i = 0; i < n; ++i) {
    Fill(r, c.behavior, sizeof c.behavior), Fill(r, c.slot, sizeof c.slot), Fill(r, c.node, sizeof c.node), Fill(r, c.synced, sizeof c.synced);
    Fill(r, c.inst, sizeof c.inst), Fill(r, c.moveClass, sizeof c.moveClass);
    put<const void*>(c.behavior, c.vt), put<const void*>(c.behavior + 8, c.cache), put<const void*>(c.slot, c.vt);
    c.move[0xd0] = uint8_t(r.next());
    put<uint32_t>(c.moveClass + 0x24, r.chance(30) ? 0 : uint32_t(r.next()));
    for (size_t off : {0xc8, 0xc9, 0xca, 0xcb, 0xcc, 0xf0, 0xf1, 0x100, 0x110, 0x111, 0x112, 0x113, 0x114, 0x115, 0x140}) c.node[off] = Flag(r);
    put<uint32_t>(c.node + 0xb4, r.chance(40) ? 0 : uint32_t(r.next()));
    for (size_t off = 0xd0; off < 0x110; off += 4) put<float>(c.node + off, r.any(-2.0f, 4.0f));
    put<float>(c.node + 0xf4, r.chance(25) ? -1.0f : r.any(0.0f, 6.0f)), put<float>(c.node + 0xf8, r.any(0.0f, 8.0f));
    if (r.chance(15)) put<float>(c.node + 0xf8, get<float>(c.node + 0xf4));
    if (r.chance(15)) put<float>(c.node + 0xf4, 4.0f);
    put<float>(c.slot + 0x158, r.any(-0.5f, 1.5f));
    put<uint32_t>(c.slot + 0x2a0, r.chance(25) ? 0x4e : uint32_t(r.next() % 0x80));
    // The continue test's inputs: the plug the node was reached through, the synced state's bits.
    c.slot[0x2dc] = Flag(r);
    if (r.chance(50)) put<uint64_t>(c.slot + 0x2d0, get<uint64_t>(c.node + 0x88));
    c.synced[0xed] = uint8_t(r.chance(40) ? 6 : r.next());
    put<float>(c.synced + 0xdc, r.any(0.0f, 2.0f));
    c.hasMove = r.chance(85), c.inSynced = r.chance(60), c.hasInst = r.chance(85), c.packetFlag = r.chance(60), c.hasDamager = r.chance(85);
    c.hasHitReact = r.chance(85), c.isHitReact = r.chance(90), c.hasImpact = r.chance(60), c.configFlag = r.chance(40), c.hasComp = r.chance(50);
    c.hasBot = c.node[0x110] || r.chance(85);
    c.draw = uint32_t(r.next()), c.handle64 = r.next();
    c.syncedInst = r.chance(80) ? kLive : int32_t(r.next()), c.playing = r.chance(80) ? kLive : int32_t(r.next());
    put<float>(c.inst + 0x400, r.any(0.1f, 3.0f)), put<float>(c.inst + 0x3f4, r.any(0.0f, 1.0f));
    put<const void*>(c.cache + 0xe8, r.chance(85) ? c.obj8 : nullptr), put<const void*>(c.cache + 0xf8, c.mover);
    put<const void*>(c.cache + 0x78, r.chance(80) ? c.config : nullptr), put<const void*>(c.cache + 0x50, r.chance(85) ? c.anim : nullptr);
    put<uint16_t>(c.botActor + 0x88, uint16_t(r.next() % 2));
    for (float* v : {c.base, c.impact, c.vel, c.pos, c.dpos}) v[0] = r.any(-5.0f, 5.0f), v[1] = r.any(-5.0f, 5.0f), v[2] = r.any(-5.0f, 5.0f);
    if (r.chance(35)) c.impact[0] = c.impact[2] = 0.0f, c.impact[1] = r.chance(80) ? 0.0f : std::nanf("");
    if (r.chance(35)) c.base[0] = c.base[2] = 0.0f, c.base[1] = r.chance(80) ? 0.0f : std::nanf("");
    if (r.chance(15)) std::memcpy(c.pos, c.dpos, 12);
    const uint32_t hit = uint32_t(r.next());
    std::memcpy(b0, c.behavior, sizeof b0);
    c.log[0].clear(), c.log[1].clear();
    const uint8_t rO = o_node(c.behavior, c.slot, hit, c.node);
    std::memcpy(bO, c.behavior, sizeof bO), std::memcpy(c.behavior, b0, sizeof b0);
    const bool rP = bot::KnockUpNode(c.behavior, c.slot, hit, c.node, port);
    k.eq_u32(rP, rO, "0x4b89b0 result", i);
    k.eq_bytes({c.behavior, sizeof c.behavior}, {bO, sizeof bO}, "0x4b89b0 behavior", i);
    k.eq_bytes({c.log[0].data(), c.log[0].size()}, {c.log[1].data(), c.log[1].size()}, "0x4b89b0 calls and params", i);
  }
  std::fprintf(stderr, "%d cases\n", n);
  return k.report();
}
