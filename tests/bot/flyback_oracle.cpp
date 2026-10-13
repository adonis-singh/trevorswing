// Oracle test of BotReactFlyBackNodeDef's executor 0x4b30c0 (port/bot/fly_back.cpp, msm2::bot::FlyBack), BotStateFlung's params 0x832d70
// (FlungParamsInit) and the continue test 0x4b1b70 (FlyBackContinues, run inside the executor): the original functions from Spider-Man2.exe beside the ports.
//  - 0x832d70 on a buffer of random bytes (the handle initializers 0x34d2b30 / 0x34d2f80 and the base 0x3674cd0 are the exe's; BotStateFlung's class info
//    0x3f5600 is a stub whose +0xc is crc32_name("BotStateFlung"): the class crc itself is not checked against the exe).
//  - 0x4b30c0 on random behaviors, slots, nodes, moves, data of the four kinds and callee answers. Every engine callee is a stub answering from the case,
//    the same for both sides, and logs its call; the math (0x4c15d0, 0x3126af0, 0x3126910, 0x31235c0, 0x31297d0, 0x3128ae0, 0x38a3d0, 0x4c18f0), the draw
//    0x38b4f0 around a stubbed Xorshift128, expf (ucrtbase) and the accessors 0x4b1b70, 0x69ade0, 0x609a20, 0x609980, 0x18c2d20, 0x8333d0, 0x4abe30 are the
//    exe's own. Compared: the call log with the params handed to the state change, and the behavior's image after. The state change is taken at once
//    (0x30838d0 answers yes); the deferred list 0xc1e3d78 is not run. A NaN the function computed is compared as "a NaN", not by its sign and payload.
// Needs the game files. Usage: bot_flyback_oracle <recordings> <test set> [cases]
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
  // A float field: mostly in range, sometimes zero, an edge, or not a number.
  float f(float lo, float hi) {
    const int k = int(next() % 100);
    if (k < 3) return std::nanf("");
    if (k < 9) return 0.0f;
    if (k < 12) return lo;
    if (k < 15) return hi;
    return range(lo, hi);
  }
};
template <class T> void put(uint8_t* at, const T& v) { std::memcpy(at, &v, sizeof v); }
template <class T> T get(const uint8_t* at) {
  T v;
  std::memcpy(&v, at, sizeof v);
  return v;
}

enum Id : uint32_t { kState = 1, kDamager, kMove, kParams, kFind, kFlag, kBase, kHandleA, kTarget, kPoint, kAlong, kScale, kNote, kDraw, kCustom, kBias, kHandleB, kEntity,
                     kConfig, kParamsActor, kRail, kSetState, kStarted, kEffect, kWall, kPredict };
const uint32_t kKeys[] = {0xb2624b0, 0xae12cc0, 0xb6b33c0, 0xb1e7120};

struct Ctx {
  std::vector<uint8_t> log[2];
  alignas(16) uint8_t behavior[0x4c0] = {}, owner[0x100] = {}, mover[0x700] = {}, config[0x400] = {}, slot[0x2e8] = {}, node[0x180] = {}, data[0x50] = {}, dataType[0x10] = {};
  alignas(16) uint8_t entries[4 * 0x40] = {}, effects[0x40] = {}, bias[0x50] = {}, move[0x200] = {}, moveDef[0x300] = {}, moveCls[0x40] = {}, hrOwner[0x40] = {}, hr[0x400] = {};
  alignas(16) uint8_t hrData[0x100] = {}, impact[0x80] = {}, bot[0x100] = {}, damager[0x100] = {}, target[0x100] = {}, synced[0x100] = {}, flung[0x100] = {};
  alignas(16) uint8_t comp[4][0x100] = {}, ability[0x60] = {}, paramsInit[0xa0] = {}, paramsPos[12] = {};
  alignas(16) uint8_t vt[0x100] = {}, syncedCls[0x10] = {}, flungCls[0x10] = {};
  alignas(16) float posBot[4] = {}, posTarget[4] = {}, base[4] = {}, point[4] = {}, along[4] = {}, biasDir[4] = {}, rail[4] = {};
  bool hasDamager = true, hasMove = true, hasImpact = true, hasTarget = true, hasSynced = false, hasFlung = false, flag11 = false, biasOk = false, hasCustom = false;
  bool configFlag = false, hasConfig = true, botComp[4] = {}, damComp[4] = {};
  uint32_t draws[4] = {}, drawAt[2] = {}, custom = 0, nodeCls = 0;
  uint64_t handleA = 0, handleB = 0, entity = 0, base64 = 0;
} c;
template <class T> void val(int who, T v) {
  auto* b = reinterpret_cast<const uint8_t*>(&v);
  c.log[who].insert(c.log[who].end(), b, b + sizeof v);
}
void bytes(int who, const void* p, size_t n) { c.log[who].insert(c.log[who].end(), static_cast<const uint8_t*>(p), static_cast<const uint8_t*>(p) + n); }
// Floats the function computed: a NaN is logged as one value (which NaN an operation of two gives depends on the operand order the compiler chose).
void floats(int who, const float* v, size_t n) {
  for (size_t i = 0; i < n; ++i) val(who, std::isnan(v[i]) ? std::nanf("") : v[i]);
}
void params(int who, const uint8_t* p) {
  uint8_t q[bot::kFlungParamsSize];
  std::memcpy(q, p, sizeof q);
  for (size_t off : {0x38, 0x3c, 0x40, 0x48, 0x4c, 0x50, 0x54, 0x58, 0x5c, 0x64, 0x70})
    if (std::isnan(get<float>(q + off))) put<float>(q + off, std::nanf(""));
  bytes(who, q, sizeof q);
}
int keyOf(uint32_t rva) {
  for (int i = 0; i < 4; ++i)
    if (kKeys[i] == rva) return i;
  return -1;
}

// ---- the callees' answers, shared by the original's stubs (who 1) and the port's env (who 0) ----
const uint8_t* b_state(int w, bool flung) { return val(w, uint32_t(kState)), val(w, uint8_t(flung)), flung ? (c.hasFlung ? c.flung : nullptr) : (c.hasSynced ? c.synced : nullptr); }
const uint8_t* b_damager(int w) { return val(w, uint32_t(kDamager)), c.hasDamager ? c.damager : nullptr; }
const uint8_t* b_move(int w, uint32_t h) { return val(w, uint32_t(kMove)), val(w, h), c.hasMove ? c.move : nullptr; }
void b_params(int w, uint8_t* p) { val(w, uint32_t(kParams)), std::memcpy(p, c.paramsInit, bot::kFlungParamsSize); }
const uint8_t* b_find(int w, bool ofBot, uint32_t rva) {
  val(w, uint32_t(kFind)), val(w, uint8_t(ofBot)), val(w, rva);
  const int k = keyOf(rva);
  if (k < 0) return nullptr;
  return (ofBot ? c.botComp[k] : c.damComp[k]) ? c.comp[k] : nullptr;
}
bool b_flag(int w, uint32_t n) { return val(w, uint32_t(kFlag)), val(w, n), c.flag11; }
void b_base(int w, uint32_t type, bool damager, float* out) { val(w, uint32_t(kBase)), val(w, type), val(w, uint8_t(damager)), std::memcpy(out, c.base, 12); }
uint64_t b_handleA(int w) { return val(w, uint32_t(kHandleA)), c.handleA; }
const uint8_t* b_target(int w) { return val(w, uint32_t(kTarget)), c.hasTarget ? c.target : nullptr; }
void b_point(int w, bool impact, float* out) { val(w, uint32_t(kPoint)), val(w, uint8_t(impact)), std::memcpy(out, c.point, 12); }
void b_along(int w, float* out) { val(w, uint32_t(kAlong)), std::memcpy(out, c.along, 12); }
const uint8_t* b_scale(int w) { return val(w, uint32_t(kScale)), c.ability; }
void b_note(int w, uint32_t what) { val(w, uint32_t(kNote)), val(w, what); }
uint32_t b_draw(int w) { return val(w, uint32_t(kDraw)), c.draws[c.drawAt[w]++ & 3]; }
uint32_t b_custom(int w, uint32_t hash) { return val(w, uint32_t(kCustom)), val(w, hash), c.hasCustom ? c.custom : 0u; }
bool b_bias(int w, float* dir, bool damager, const float* base, bool bias, bool inAir, float distance) {
  val(w, uint32_t(kBias)), floats(w, dir, 3), val(w, uint8_t(damager)), floats(w, base, 3), val(w, uint8_t(bias)), val(w, uint8_t(inAir)), floats(w, &distance, 1);
  std::memcpy(dir, c.biasDir, 12);
  return c.biasOk;
}
uint64_t b_handleB(int w, uint32_t h) { return val(w, uint32_t(kHandleB)), val(w, h), c.handleB; }
uint64_t b_entity(int w, bool damager) { return val(w, uint32_t(kEntity)), val(w, uint8_t(damager)), c.entity; }
bool b_config(int w) { return val(w, uint32_t(kConfig)), c.configFlag; }
void b_paramsActor(int w, uint8_t* p) { val(w, uint32_t(kParamsActor)), std::memcpy(p + 5, c.paramsPos, 12); }
void b_rail(int w, float* out) { val(w, uint32_t(kRail)), std::memcpy(out, c.rail, 12); }
void b_setState(int w, const uint8_t* p) { val(w, uint32_t(kSetState)), params(w, p); }
void b_effect(int w, bool elems, uint32_t count, uint32_t damager, uint32_t type) { val(w, uint32_t(kEffect)), val(w, uint8_t(elems)), val(w, count), val(w, damager), val(w, type); }
void b_wall(int w, const float* v, float g) { val(w, uint32_t(kWall)), floats(w, v, 3), floats(w, &g, 1); }
void b_predict(int w, const uint8_t* p, float h) { val(w, uint32_t(kPredict)), params(w, p), floats(w, &h, 1); }

// ---- the original's stubs ----
MSABI const uint8_t* s_syncedCls() { return c.syncedCls; }
MSABI const uint8_t* s_flungCls() { return c.flungCls; }
MSABI const uint8_t* s_stateOf(const void*, const uint8_t* cls, uint8_t) { return b_state(1, cls == c.flungCls); }  // 0x327c1c0
MSABI const uint8_t* s_resolve(const uint32_t* h) {  // 0x28a8970
  if (reinterpret_cast<const uint8_t*>(h) == c.behavior + 0x48) return c.bot;
  if (*h == get<uint32_t>(c.slot + 0x298)) return b_damager(1);
  return b_target(1);
}
MSABI const uint8_t* s_moveOf(const uint32_t* h) { return b_move(1, *h); }  // 0xfbe2c0
MSABI uint8_t* s_paramsCtor(uint8_t* p) { return b_params(1, p), p; }
MSABI const uint8_t* s_component(const uint8_t* h) {  // 0x29bd7b0
  if (h == c.hrOwner + 0x1c) return c.hr;
  return c.hasImpact ? c.impact : nullptr;  // the hit react component's +0x358
}
MSABI const void* s_classInfo(const void*) { return nullptr; }
MSABI uint8_t s_isA(const void*, const void*) { return 1; }
MSABI const uint8_t* s_find(const uint8_t* list, const uint8_t* key) {
  const bool ofBot = list == c.bot + 0x80 || list == c.bot + 0x58;
  return b_find(1, ofBot, uint32_t(reinterpret_cast<uint64_t>(key) - c.base64));
}
MSABI uint8_t s_flag(const void*, uint32_t n) { return b_flag(1, n); }
MSABI float* s_base(const void*, float* out, uint32_t type, const uint8_t* damager, const void*) { return b_base(1, type, damager != nullptr, out), out; }
MSABI uint64_t* s_handleA(uint64_t* out, const void*) { return *out = b_handleA(1), out; }
MSABI const float* s_position(const uint8_t* actor) { return actor == c.bot ? c.posBot : c.posTarget; }
MSABI float* s_point(const uint8_t* impact, float* out) { return b_point(1, impact != nullptr, out), out; }
MSABI float* s_along(const uint8_t*, float* out) { return b_along(1, out), out; }
MSABI const uint8_t* s_scale(const void*) { return b_scale(1); }
MSABI void s_abilityUsed(const void*) { b_note(1, bot::FlyBackEnv::kAbilityUsed); }
MSABI uint32_t s_xorshift() { return b_draw(1); }
MSABI const uint8_t* s_array(const uint8_t* field) { return field == c.data + 0x28 ? c.entries : c.effects; }
MSABI uint8_t s_custom(uint32_t* out, uint32_t, const void*, uint32_t hash) {
  const uint32_t v = b_custom(1, hash);
  if (c.hasCustom) *out = v;
  return c.hasCustom;
}
MSABI uint8_t s_bias(const void*, float* dir, const uint8_t* damager, const float* base, const uint8_t* bias, uint8_t inAir, float distance) {
  return b_bias(1, dir, damager != nullptr, base, bias != nullptr, inAir != 0, distance);
}
MSABI uint64_t* s_handleB(uint64_t* out, const uint32_t* h) { return *out = b_handleB(1, *h), out; }
MSABI uint64_t* s_entity(uint64_t* out, const uint8_t* actor) { return *out = b_entity(1, actor != nullptr), out; }
MSABI uint8_t s_config(const void*) { return b_config(1); }
MSABI void s_attacker(const void*, const void*) { b_note(1, bot::FlyBackEnv::kAttacker); }
MSABI void s_paramsActor(uint8_t* p, const void*) { b_paramsActor(1, p); }
MSABI uint32_t s_nodeCls(const void*) { return c.nodeCls; }
MSABI const float* s_rail(const void*, float* out) { return b_rail(1, out), out; }
MSABI uint8_t s_immediate() { return 1; }
MSABI void s_setState(const void*, const void*, const uint8_t* p) { b_setState(1, p); }
struct Started {
  uint32_t hit = 0, phase = 0, got = 0;
} started;
MSABI void s_vf31(const void*, uint32_t zero, uint32_t phase) { started.got |= zero == 0 ? 1u : 0x100u, started.phase = phase; }
MSABI void s_phase(const uint8_t* at, uint8_t phase) { started.got |= at == c.behavior + 0x34 && phase == uint8_t(started.phase) ? 2u : 0x200u; }
MSABI void s_started(const void*, const uint8_t* slot, uint32_t hit) { started.got |= slot == c.slot ? 4u : 0x400u, started.hit = hit; }
MSABI void s_4b25a0(const void*, uint8_t one) { started.got |= one == 1 ? 8u : 0x800u; }
MSABI void s_4b1350(const void*, uint8_t zero) {
  started.got |= zero == 0 ? 16u : 0x1000u;
  val(1, uint32_t(kStarted)), val(1, started.got), val(1, started.hit), val(1, started.phase);
}
MSABI void s_effect(const void*, const uint8_t* elems, uint32_t count, uint32_t damager, uint32_t type) { b_effect(1, elems == c.effects, count, damager, type); }
MSABI void s_nop(void*) {}
MSABI void s_wall(const void*, const void*, const void*, uint64_t, const float* v, const float*, float g) { b_wall(1, v, g); }
MSABI void s_predict(const uint8_t* p, float h, void*) { b_predict(1, p, h); }

struct Port final : bot::FlyBackEnv {
  void Note(uint32_t what) override { b_note(0, what); }
  void Started(const uint8_t* slot, uint32_t hit, uint32_t phase) override {
    val(0, uint32_t(kStarted)), val(0, uint32_t(slot == c.slot ? 31u : 0x400u)), val(0, hit), val(0, phase);
  }
  const uint8_t* SyncedState() override { return b_state(0, false); }
  const uint8_t* Damager(const uint8_t*) override { return b_damager(0); }
  const uint8_t* Mover() override { return c.mover; }
  const uint8_t* Move(uint32_t h) override { return b_move(0, h); }
  void ParamsInit(uint8_t* p) override { b_params(0, p); }
  const uint8_t* HitReactData() override { return c.hrData; }
  const uint8_t* Component(uint32_t rva) override { return b_find(0, true, rva); }
  const uint8_t* DamagerComponent(const uint8_t*, uint32_t rva) override { return b_find(0, false, rva); }
  bool PacketFlag(const uint8_t*, uint32_t n) override { return b_flag(0, n); }
  void BaseDirection(uint32_t type, const uint8_t* damager, const uint8_t*, float out[3]) override { b_base(0, type, damager != nullptr, out); }
  uint64_t DamagerHandle(const uint8_t*) override { return b_handleA(0); }
  const uint8_t* Impact() override { return c.hasImpact ? c.impact : nullptr; }
  const uint8_t* ImpactTarget(const uint8_t*) override { return b_target(0); }
  void Position(const uint8_t*, float out[3]) override { std::memcpy(out, c.posTarget, 12); }
  void ImpactPoint(const uint8_t* impact, float out[3]) override { b_point(0, impact != nullptr, out); }
  void ImpactDirection(const uint8_t*, float out[3]) override { b_along(0, out); }
  void BotPosition(float out[3]) override { std::memcpy(out, c.posBot, 12); }
  const uint8_t* DamagerAbility(const uint8_t*) override { return b_find(0, false, 0xb6b33c0); }
  float AbilityScale(const uint8_t*) override { return get<float>(b_scale(0) + 0x58); }
  uint32_t Xorshift() override { return b_draw(0); }
  const uint8_t* Array(const uint8_t* field) override { return field == c.data + 0x28 ? c.entries : c.effects; }
  bool FlungVelocity(float out[3]) override {
    const uint8_t* st = b_state(0, true);
    if (st) std::memcpy(out, st + 0xc0, 12);
    return st != nullptr;
  }
  uint32_t Custom(const uint8_t*, uint32_t hash) override { return b_custom(0, hash); }
  bool TargetBias(float dir[3], const uint8_t* damager, const float base[3], const uint8_t* bias, bool inAir, float distance) override {
    return b_bias(0, dir, damager != nullptr, base, bias != nullptr, inAir, distance);
  }
  uint64_t Handle(uint32_t h) override { return b_handleB(0, h); }
  uint64_t Entity(const uint8_t* damager) override { return b_entity(0, damager != nullptr); }
  bool ConfigFlag() override { return c.hasConfig && b_config(0); }
  void ParamsActor(uint8_t* p) override { b_paramsActor(0, p); }
  void RailingPoint(float out[3]) override { b_rail(0, out); }
  void SetState(const uint8_t* p) override { b_setState(0, p); }
  void Effect(const uint8_t* elems, uint32_t count, uint32_t damager, uint32_t type) override { b_effect(0, elems == c.effects, count, damager, type); }
  void WallReaction(const uint8_t*, const float v[3], float g) override { b_wall(0, v, g); }
  void Predict(const uint8_t* p, float h) override { b_predict(0, p, h); }
  int32_t FlagIndex(uint32_t i) override { return get<int32_t>(reinterpret_cast<const uint8_t*>(c.base64) + 0x991f460 + 4 * i); }
};
}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) return std::fprintf(stderr, "usage: bot_flyback_oracle <recordings> <test set> [cases]\n"), 2;
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
  ts::Checker k{"bot_flyback_oracle"};
  Rng r(47);
  c.base64 = reinterpret_cast<uint64_t>(o.exe.base);
  auto patch = [&](uint64_t rva, const void* stub) { o.exe.patch_jump(rva, stub); };
  patch(0x3f5600, (const void*)&s_flungCls), patch(0x3f6410, (const void*)&s_syncedCls);
  put<uint32_t>(c.flungCls + 0xc, wam::Crc32Name("BotStateFlung"));

  // 0x832d70.
  auto o_params = o.fn<MSABI uint8_t* (*)(uint8_t*)>(0x832d70);
  for (int i = 0; i < 1000; ++i) {
    alignas(16) uint8_t a[bot::kFlungParamsSize], b[bot::kFlungParamsSize];
    for (size_t off = 0; off < sizeof a; off += 8) put<uint64_t>(a + off, r.next());
    std::memcpy(b, a, sizeof a);
    o_params(a);
    bot::FlungParamsInit(b);
    k.eq_bytes({b, sizeof b}, {a, sizeof a}, "0x832d70", i);
  }

  const struct {
    uint64_t rva;
    const void* stub;
  } patches[] = {{0x327c1c0, (const void*)&s_stateOf},   {0x28a8970, (const void*)&s_resolve},   {0xfbe2c0, (const void*)&s_moveOf},     {0x832d70, (const void*)&s_paramsCtor},
                 {0x29bd7b0, (const void*)&s_component}, {0x29ba530, (const void*)&s_isA},       {0x29bd860, (const void*)&s_find},      {0x29bea20, (const void*)&s_find},
                 {0x4afdd0, (const void*)&s_base},       {0x34d2b10, (const void*)&s_handleA},   {0x378800, (const void*)&s_position},   {0x609940, (const void*)&s_point},
                 {0x6097f0, (const void*)&s_along},      {0x157ff60, (const void*)&s_scale},     {0x4ac730, (const void*)&s_abilityUsed}, {0x307ec20, (const void*)&s_xorshift},
                 {0x3098730, (const void*)&s_array},     {0x3426610, (const void*)&s_custom},    {0x4af390, (const void*)&s_bias},       {0x34d2ae0, (const void*)&s_handleB},
                 {0x34d2ea0, (const void*)&s_entity},    {0x3eeea0, (const void*)&s_config},     {0xa27300, (const void*)&s_attacker},   {0x833490, (const void*)&s_paramsActor},
                 {0xfb9f20, (const void*)&s_rail},       {0x30838d0, (const void*)&s_immediate}, {0x327c590, (const void*)&s_setState},  {0x3676910, (const void*)&s_phase},
                 {0x4b1810, (const void*)&s_started},    {0x4b25a0, (const void*)&s_4b25a0},     {0x4b1350, (const void*)&s_4b1350},     {0x4aeac0, (const void*)&s_effect},
                 {0x18b1790, (const void*)&s_nop},       {0x18b1890, (const void*)&s_nop},       {0x4aecf0, (const void*)&s_wall},       {0x832ff0, (const void*)&s_predict}};
  for (const auto& p : patches) o.exe.patch_jump(p.rva, p.stub);
  auto o_fly = o.fn<MSABI uint8_t (*)(void*, const void*, uint32_t, const void*, uint32_t)>(0x4b30c0);
  static Port port;
  // One vtable for every object the function calls through: the node's vf1, the hit react component's vf9, the slot's vf15, the behavior's vf31.
  put<const void*>(c.vt + 1 * 8, (const void*)&s_nodeCls);
  put<const void*>(c.vt + 9 * 8, (const void*)&s_classInfo);
  put<const void*>(c.vt + 15 * 8, (const void*)&s_flag);
  put<const void*>(c.vt + 31 * 8, (const void*)&s_vf31);
  const uint32_t kinds[] = {bot::kFlybackSpeedBased, bot::kFlybackDistanceBased, bot::kFlybackSpeedFromPitch, bot::kFlybackImpactBiased};
  int kindCount[6] = {};
  for (int i = 0; i < n; ++i) {
    auto fill = [&](uint8_t* p, size_t size) {
      for (size_t off = 0; off + 8 <= size; off += 8) put<uint64_t>(p + off, r.next());
    };
    fill(c.behavior, sizeof c.behavior), fill(c.slot, sizeof c.slot), fill(c.node, sizeof c.node), fill(c.data, sizeof c.data), fill(c.entries, sizeof c.entries);
    fill(c.move, sizeof c.move), fill(c.moveDef, sizeof c.moveDef), fill(c.moveCls, sizeof c.moveCls), fill(c.impact, sizeof c.impact), fill(c.paramsInit, sizeof c.paramsInit);
    fill(c.paramsPos, 8), fill(c.hrData, sizeof c.hrData), fill(c.target, sizeof c.target), fill(c.synced, sizeof c.synced);
    for (uint8_t* obj : {c.behavior, c.slot, c.node, c.hr}) put<const void*>(obj, c.vt);
    put<const void*>(c.behavior + 8, c.owner);
    put<const void*>(c.owner + 0xe8, c.hrOwner), put<const void*>(c.owner + 0xf8, c.mover);
    c.hasConfig = r.chance(90);
    put<const void*>(c.owner + 0x78, c.hasConfig ? c.config : nullptr);
    put<const void*>(c.hr + 0x310, c.hrData);
    c.hrData[0xa2] = uint8_t(r.chance(50) ? 0 : r.next());
    put<float>(c.mover + 0x6dc, r.chance(50) ? r.range(0.0f, 0.2f) : r.f(-1.0f, 5.0f));
    put<float>(c.mover + 0x6b0, r.f(-20.0f, 20.0f));
    // The slot.
    put<uint32_t>(c.slot + 0x298, 0x10000000u | uint32_t(r.next() & 0xffffff));
    put<float>(c.slot + 0x158, r.f(-0.5f, 2.0f));
    put<int32_t>(c.slot + 0x13c, r.chance(40) ? 0x2e : int32_t(r.next()));
    put<int32_t>(c.slot + 0x2a0, r.chance(30) ? (r.chance(50) ? 0x26 : 0x1d) : int32_t(r.next() % 64));
    const uint64_t plug = r.next();
    put<uint64_t>(c.node + 0x88, plug);
    put<uint64_t>(c.slot + 0x2d0, r.chance(60) ? plug : r.next());
    c.slot[0x2dc] = uint8_t(r.chance(50) ? 0 : r.next());
    c.synced[0xed] = uint8_t(r.chance(40) ? 6 : r.next());
    put<uint32_t>(c.behavior + 0x3d0, r.chance(50) ? get<uint32_t>(c.slot + 0x1cc) : (r.chance(30) ? 0u : uint32_t(r.next())));
    put<uint32_t>(c.behavior + 0x3cc, uint32_t(r.next() % 6));
    put<int32_t>(c.behavior + 0x388, r.chance(60) ? 3 : int32_t(r.next() % 5));
    put<float>(c.behavior + 0x3bc, r.f(-1.0f, 3.0f));
    // The node.
    put<uint32_t>(c.node + 0xc4, uint32_t(r.next() % 4));
    const int kind = int(r.next() % 6);  // 4: no data, 5: data of an unknown kind
    ++kindCount[kind];
    put<const void*>(c.node + 0xd0, c.data);
    put<const void*>(c.node + 0xd8, kind == 4 ? nullptr : c.dataType);
    put<uint32_t>(c.dataType + 8, kind < 4 ? kinds[kind] : uint32_t(r.next()));
    put<const void*>(c.node + 0xe0, r.chance(70) ? c.bias : nullptr);
    put<float>(c.bias + 0x28, r.chance(25) ? r.range(180.0f, 200.0f) : r.f(0.0f, 180.0f));
    put<float>(c.node + 0xc8, r.f(-1.0f, 3.0f));
    c.node[0xf0] = uint8_t(r.chance(50) ? 0 : r.next());
    put<uint32_t>(c.node + 0x100, uint32_t(r.next() % 5)), put<uint32_t>(c.node + 0x104, uint32_t(r.next() % 8));
    put<float>(c.node + 0x108, r.f(0.0f, 1.0f)), put<float>(c.node + 0x10c, r.f(0.0f, 1.0f));
    put<float>(c.node + 0x128, r.f(-1.0f, 3.0f)), put<float>(c.node + 0x12c, r.f(-1.0f, 1.0f));
    put<float>(c.node + 0x160, r.f(-1.0f, 2.0f));
    put<uint32_t>(c.node + 0xac, r.chance(50) ? 0u : uint32_t(r.next()));
    c.node[0x171] = uint8_t(r.chance(50) ? 0 : r.next());
    c.nodeCls = r.chance(40) ? bot::kFlyBackOverRailing : 0x8a175c3du;
    // The data, by kind.
    put<float>(c.data + 0x28, r.f(0.0f, 30.0f)), put<float>(c.data + 0x2c, r.f(-5.0f, 40.0f));
    if (kind == 0) {
      put<float>(c.data + 0x30, r.f(-90.0f, 90.0f)), put<float>(c.data + 0x34, r.f(-20.0f, 20.0f)), put<float>(c.data + 0x38, r.f(-2.0f, 2.0f));
    } else if (kind == 1) {
      put<float>(c.data + 0x30, r.f(-2.0f, 8.0f)), put<float>(c.data + 0x34, r.f(-2.0f, 2.0f)), put<float>(c.data + 0x38, r.f(-0.5f, 3.0f));
      put<float>(c.data + 0x3c, r.f(0.0f, 1.5f)), put<float>(c.data + 0x40, r.f(0.0f, 1.5f)), put<float>(c.data + 0x44, r.f(-0.5f, 1.5f)), put<float>(c.data + 0x48, r.f(-0.5f, 1.5f));
    } else if (kind == 2) {
      put<uint32_t>(c.data + 0x30, uint32_t(r.next() % 5));
      c.data[0x38] = uint8_t(r.chance(50) ? 0 : r.next());
      for (int e = 0; e < 4; ++e) {
        uint8_t* at = c.entries + e * 0x40;
        put<float>(at + 0x28, r.chance(30) ? float(int(r.next() % 7) - 3) * 30.0f : r.f(-90.0f, 90.0f));
        put<float>(at + 0x2c, r.f(0.0f, 30.0f)), put<float>(at + 0x30, r.f(-45.0f, 45.0f)), put<float>(at + 0x34, r.f(-20.0f, 5.0f)), put<float>(at + 0x38, r.f(-2.0f, 1.0f));
      }
    } else if (kind == 3) {
      put<float>(c.data + 0x30, r.f(-100.0f, 100.0f)), put<float>(c.data + 0x34, r.f(-90.0f, 30.0f)), put<float>(c.data + 0x38, r.f(-30.0f, 90.0f));
      put<float>(c.data + 0x3c, r.f(-20.0f, 20.0f)), put<float>(c.data + 0x40, r.f(-2.0f, 2.0f));
    }
    // The move.
    put<const void*>(c.move + 0x90, c.moveDef), put<const void*>(c.move + 0x98, c.moveCls);
    c.moveDef[0x2c9] = uint8_t(r.chance(60) ? 1 : 0), c.move[0x199] = uint8_t(r.chance(60) ? 1 : 0);
    put<uint32_t>(c.moveCls + 0x24, r.chance(40) ? 0u : uint32_t(r.next()));
    // The impact record, the vectors.
    put<uint32_t>(c.impact + 0x48, r.chance(40) ? 0u : 0x20000000u | uint32_t(r.next() & 0xffffff));
    c.impact[0x74] = uint8_t(r.chance(25) ? 0 : r.next());
    auto vec = [&](float* v, int zeroPct, float lo, float hi) {
      const bool zero = r.chance(zeroPct);
      for (int j = 0; j < 3; ++j) v[j] = zero ? 0.0f : r.f(lo, hi);
    };
    vec(c.base, 5, -1.0f, 1.0f), vec(c.point, 60, -30.0f, 30.0f), vec(c.along, 60, -1.0f, 1.0f), vec(c.biasDir, 20, -1.0f, 1.0f);
    vec(c.posBot, 2, -30.0f, 30.0f), vec(c.posTarget, 20, -30.0f, 30.0f), vec(c.rail, 0, -30.0f, 30.0f);
    if (r.chance(15)) std::memcpy(c.point, c.posBot, 12);
    if (r.chance(30)) c.rail[1] = c.posBot[1] + r.range(-0.5f, 2.0f);
    for (int j = 0; j < 4; ++j) fill(c.comp[j], sizeof c.comp[j]);
    put<float>(c.comp[0] + 0x48, r.f(-0.5f, 2.0f)), put<float>(c.comp[0] + 0x4c, r.f(0.0f, 2.0f)), put<float>(c.comp[1] + 0xf8, r.f(0.0f, 2.0f));
    put<float>(c.ability + 0x58, r.f(0.0f, 3.0f));
    put<float>(c.flung + 0xc0, r.f(-20.0f, 20.0f)), put<float>(c.flung + 0xc4, r.f(-20.0f, 20.0f)), put<float>(c.flung + 0xc8, r.f(-20.0f, 20.0f));
    put<uint16_t>(c.bot + 0x88, uint16_t(r.next() % 2)), put<uint16_t>(c.damager + 0x88, uint16_t(r.next() % 2));
    c.hasDamager = r.chance(85), c.hasMove = r.chance(80), c.hasImpact = r.chance(70), c.hasTarget = r.chance(70), c.hasSynced = r.chance(60), c.hasFlung = r.chance(60);
    c.flag11 = r.chance(50), c.biasOk = r.chance(50), c.hasCustom = r.chance(30), c.configFlag = r.chance(50);
    for (bool& h : c.botComp) h = r.chance(50);
    for (bool& h : c.damComp) h = r.chance(50);
    for (uint32_t& d : c.draws) d = uint32_t(r.next());
    c.drawAt[0] = c.drawAt[1] = 0;
    c.custom = uint32_t(r.next()), c.handleA = r.next(), c.handleB = r.next(), c.entity = r.next();
    const uint32_t hit = uint32_t(r.next()), phase = uint32_t(r.next() % 32);
    alignas(16) static uint8_t behaviorP[sizeof c.behavior];
    std::memcpy(behaviorP, c.behavior, sizeof c.behavior);
    c.log[0].clear(), c.log[1].clear();
    started = {};
    o_fly(c.behavior, c.slot, hit, c.node, phase);
    bot::FlyBack(behaviorP, c.slot, hit, c.node, c.nodeCls, phase, port);
    k.eq_bytes({c.log[0].data(), c.log[0].size()}, {c.log[1].data(), c.log[1].size()}, "0x4b30c0 calls and params", i);
    k.eq_bytes({behaviorP, sizeof behaviorP}, {c.behavior, sizeof c.behavior}, "0x4b30c0 behavior", i);
  }
  std::fprintf(stderr, "%d cases (kinds: speed %d, distance %d, pitch entries %d, impact biased %d, no data %d, unknown %d)\n", n, kindCount[0], kindCount[1], kindCount[2],
               kindCount[3], kindCount[4], kindCount[5]);
  return k.report();
}
