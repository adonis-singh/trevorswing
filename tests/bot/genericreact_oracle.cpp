// Oracle test of BehaviorBotReactGraph's generic hit reacts (port/bot/generic_react.cpp): the original functions from Spider-Man2.exe beside the ports.
//  - The params constructors 0x843850 (BotStateHitReactGame, on 0x32ff1d0) and 0x847d70 (BotStateKnockUp) on buffers of random bytes. The base 0x3674cd0
//    and the handle initializer 0x34d2b30 are the exe's; the class infos 0x3f58d0, 0x3f59c0, 0x3f5ba0 are stubs whose +0xc is the crc of the class's
//    name: the crcs themselves are not checked against the exe.
//  - 0x4b1060 (near the ground), 0x4b5c70 (the ground react) and 0x4b55e0 (the air react) on random behaviors, slots, moves and callee answers. Every
//    engine callee is a stub answering from the case, the same for both sides, and logs its call; the fill 0x33002b0, the parry fill 0x843f40 (around a
//    stubbed 0xbe0880), 0x401700, 0x2ffe480 and the math 0x38a3d0, 0x4c1790 are the exe's own. Compared: the call log with the params handed to the
//    state change, the result, and the behavior's image after. The state change is taken at once (0x30838d0 answers yes); the deferred list is not run.
//    A NaN the function computed is compared as "a NaN", not by its sign and payload.
// Needs the game files. Usage: bot_genericreact_oracle <recordings> <test set> [cases]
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
  float range(float lo, float hi) { return lo + (hi - lo) * (float(next() >> 40) * (1.0f / 16777216.0f)); }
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

enum Id : uint32_t { kInit = 1, kPacketDir, kCustom, kMove, kSynced, kClass, kParry, kHandle, kSetState, kPhase, kStarted, kRelease, kSettled, kWall, kDraw, kVelocity, kConfig, kNear };
const uint32_t kCustoms[] = {0x9af9d386, 0xa0fb18ac};

struct Ctx {
  std::vector<uint8_t> log[2];
  alignas(16) uint8_t behavior[0x4c0] = {}, owner[0x100] = {}, mover[0x700] = {}, config[0x400] = {}, slot[0x2e8] = {}, move[0x200] = {}, moveDef[0x300] = {}, moveCls[0x40] = {};
  alignas(16) uint8_t bot[0x100] = {}, damager[0x100] = {}, xf[0x80] = {}, target[0x120] = {}, targetObj[0x20] = {}, held[0x20] = {}, paramsInit[0x94] = {}, pktDir[12] = {};
  alignas(16) uint8_t vt[0x100] = {}, cls[3][0x10] = {};
  alignas(16) float posBot[4] = {}, posDamager[4] = {}, vel[4] = {};
  bool hasBot = true, hasDamager = true, hasMove = true, hasTarget = true, hasTargetObj = false, targetAnswer = false, hasHeld = false, hasMover = true, hasConfig = true;
  bool moveSynced = false, hasCls = true, parryFound = false, parryFlag = false, configFlag = false, hasCustom[2] = {};
  uint32_t custom[2] = {}, draw = 0;
  uint64_t handle = 0, base64 = 0;
} c;
template <class T> void val(int who, T v) {
  auto* b = reinterpret_cast<const uint8_t*>(&v);
  c.log[who].insert(c.log[who].end(), b, b + sizeof v);
}
float one(float v) { return std::isnan(v) ? std::nanf("") : v; }
void params(int who, bool knockUp, const uint8_t* p) {
  uint8_t q[bot::kHitReactParamsSize] = {};
  const size_t size = knockUp ? bot::kKnockUpParamsSize : bot::kHitReactParamsSize;
  std::memcpy(q, p, size);
  static const size_t kHit[] = {0x24, 0x28, 0x2c, 0x60, 0x68}, kUp[] = {0x40, 0x44, 0x48, 0x58, 0x5c, 0x60, 0x64, 0x68, 0x70};
  for (size_t off : knockUp ? std::vector<size_t>(kUp, kUp + 9) : std::vector<size_t>(kHit, kHit + 5)) put<float>(q + off, one(get<float>(q + off)));
  val(who, uint8_t(knockUp));
  c.log[who].insert(c.log[who].end(), q, q + size);
}

// ---- the callees' answers, shared by the original's stubs (who 1) and the port's env (who 0) ----
void b_init(int w, bool knockUp, uint8_t* p) { val(w, uint32_t(kInit)), val(w, uint8_t(knockUp)), std::memcpy(p, c.paramsInit, knockUp ? bot::kKnockUpParamsSize : bot::kHitReactParamsSize); }
void b_packetDir(int w, uint8_t* block) { val(w, uint32_t(kPacketDir)), std::memcpy(block, c.pktDir, 12); }
bool b_custom(int w, uint32_t hash, uint8_t* out) {
  val(w, uint32_t(kCustom)), val(w, hash);
  for (int i = 0; i < 2; ++i)
    if (kCustoms[i] == hash && c.hasCustom[i]) return std::memcpy(out, &c.custom[i], 4), true;
  return false;
}
const uint8_t* b_move(int w, uint32_t h) { return val(w, uint32_t(kMove)), val(w, h), c.hasMove ? c.move : nullptr; }
bool b_synced(int w) { return val(w, uint32_t(kSynced)), c.moveSynced; }
bool b_class(int w, uint32_t cls) { return val(w, uint32_t(kClass)), val(w, cls), c.hasCls; }
bool b_parry(int w, bool* flag) { return val(w, uint32_t(kParry)), *flag = c.parryFlag, c.parryFound; }
uint64_t b_handle(int w, uint32_t h) { return val(w, uint32_t(kHandle)), val(w, h), c.handle; }
void b_setState(int w, bool knockUp, const uint8_t* p) { val(w, uint32_t(kSetState)), params(w, knockUp, p); }
void b_phase(int w, uint32_t phase) { val(w, uint32_t(kPhase)), val(w, phase); }
void b_started(int w, uint32_t hit) { val(w, uint32_t(kStarted)), val(w, hit); }
void b_release(int w, uint32_t what) { val(w, uint32_t(kRelease)), val(w, what); }
void b_settled(int w) { val(w, uint32_t(kSettled)); }
void b_wall(int w, uint32_t kind) { val(w, uint32_t(kWall)), val(w, kind); }
uint32_t b_draw(int w) { return val(w, uint32_t(kDraw)), c.draw; }
void b_velocity(int w, float* out) { val(w, uint32_t(kVelocity)), std::memcpy(out, c.vel, 12); }
bool b_config(int w) { return val(w, uint32_t(kConfig)), c.configFlag; }
bool b_near(int w, float limit) { return val(w, uint32_t(kNear)), val(w, one(limit)), c.targetAnswer; }

// ---- the original's stubs ----
MSABI const uint8_t* s_cls0() { return c.cls[0]; }
MSABI const uint8_t* s_cls1() { return c.cls[1]; }
MSABI const uint8_t* s_cls2() { return c.cls[2]; }
MSABI const uint8_t* s_resolve(const uint32_t* h) {  // 0x28a8970
  if (reinterpret_cast<const uint8_t*>(h) == c.behavior + 0x48) return c.hasBot ? c.bot : nullptr;
  return c.hasDamager ? c.damager : nullptr;
}
MSABI const uint8_t* s_component(const uint8_t* h) {  // 0x29bd7b0
  if (h == c.behavior + 0x70) return c.hasTarget ? c.target : nullptr;
  if (h == c.behavior + 0x7c) return c.hasHeld ? c.held : nullptr;
  return c.hasTargetObj ? c.targetObj : nullptr;  // the WAMTarget's +0x70, copied to the stack
}
MSABI uint8_t* s_hitInit(uint8_t* p) { return b_init(1, false, p), p; }
MSABI uint8_t* s_upInit(uint8_t* p) { return b_init(1, true, p), p; }
MSABI void s_packetDir(uint8_t* block, const void*, const void*) { b_packetDir(1, block); }
MSABI uint8_t s_custom(uint8_t* out, uint32_t, const void*, uint32_t hash) { return b_custom(1, hash, out); }
MSABI const uint8_t* s_moveOf(const uint32_t* h) { return b_move(1, *h); }
MSABI uint8_t s_synced(const void*) { return b_synced(1); }
MSABI const float* s_position(const uint8_t* actor) { return actor == c.bot ? c.posBot : c.posDamager; }
MSABI uint8_t s_hasClass(const void*, uint32_t cls, uint8_t) { return b_class(1, cls); }
MSABI uint8_t s_parry(uint8_t* obj, const void*) {
  bool flag;
  const bool found = b_parry(1, &flag);
  obj[0x28] = flag;
  return found;
}
MSABI uint64_t* s_handle(uint64_t* out, const uint32_t* h) { return *out = b_handle(1, *h), out; }
MSABI uint8_t s_immediate() { return 1; }
MSABI void s_setState(const void*, const uint8_t* cls, const uint8_t* p) { b_setState(1, cls == c.cls[2], p); }
uint32_t g_vf31 = 0;
MSABI void s_vf31(const void*, uint32_t a, uint32_t b) { g_vf31 = a << 16 | b; }
MSABI void s_phase(const void*, uint8_t phase) { b_phase(1, g_vf31 << 8 | phase); }
MSABI void s_started(const void*, const void*, uint32_t hit) { b_started(1, hit); }
MSABI void s_release(const void*, uint32_t) { b_release(1, 1); }
MSABI void s_stateOff(const void*, const void*) { b_release(1, 2); }
MSABI void s_settled(const void*, uint32_t) { b_settled(1); }
MSABI void s_nop(const void*) {}
MSABI void s_wall(const void*, const void*, const uint8_t* type, uint64_t, uint64_t, uint64_t, float) {
  const bool heavy = get<uint64_t>(type) == c.base64 + 0x531eb30;
  b_wall(1, heavy ? bot::GenericReactEnv::kWallHeavy : (get<uint64_t>(type + 8) & 2) ? bot::GenericReactEnv::kWallLightAir : bot::GenericReactEnv::kWallLight);
}
MSABI uint32_t s_xorshift() { return b_draw(1); }
MSABI float* s_velocity(const void*, float* out, uint8_t) { return b_velocity(1, out), out; }
MSABI uint8_t s_config(const void*) { return b_config(1); }
MSABI uint8_t s_near(const void*, float limit) { return b_near(1, limit); }

struct Port final : bot::GenericReactEnv {
  void HitReactInit(uint8_t* p) override { b_init(0, false, p); }
  void KnockUpInit(uint8_t* p) override { b_init(0, true, p); }
  void PacketDirection(uint8_t* block, const uint8_t*) override { b_packetDir(0, block); }
  void Custom(const uint8_t*, uint32_t hash, uint8_t* out) override { b_custom(0, hash, out); }
  const uint8_t* Move(uint32_t h) override { return b_move(0, h); }
  bool MoveSynced(const uint8_t*) override { return b_synced(0); }
  const uint8_t* Damager(uint32_t) override { return c.hasDamager ? c.damager : nullptr; }
  void Position(const uint8_t* actor, float out[3]) override { std::memcpy(out, actor == c.bot ? c.posBot : c.posDamager, 12); }
  void BotPosition(float out[3]) override {
    if (c.hasBot) std::memcpy(out, c.posBot, 12);
    else out[0] = out[1] = out[2] = 0.0f;
  }
  const uint8_t* Transform(const uint8_t* actor) override { return get<const uint8_t*>(actor); }
  const uint8_t* Target() override { return c.hasTarget ? c.target : nullptr; }
  bool TargetNearGround(const uint8_t*, float limit, bool* answer) override {
    if (!c.hasTargetObj) return false;
    return *answer = b_near(0, limit), true;
  }
  bool HasClass(uint32_t cls) override { return b_class(0, cls); }
  bool Parry(const uint8_t*, bool* flag) override { return b_parry(0, flag); }
  uint64_t Handle(uint32_t h) override { return b_handle(0, h); }
  const uint8_t* Mover() override { return c.hasMover ? c.mover : nullptr; }
  void MoverVelocity(float out[3]) override { b_velocity(0, out); }
  float ActorRate() override { return get<float>(c.bot + 0x90); }
  double FrameTime() override { return get<double>(reinterpret_cast<const uint8_t*>(c.base64) + 0xc10e6e8); }
  uint32_t Xorshift() override { return b_draw(0); }
  bool ConfigFlag() override { return c.hasConfig && b_config(0); }
  void SetState(bool knockUp, const uint8_t* p) override { b_setState(0, knockUp, p); }
  void Started(const uint8_t*, uint32_t hit, uint32_t phase) override { b_phase(0, phase << 8 | phase), b_started(0, hit); }
  bool ReleaseHeld() override {
    if (!c.hasHeld) return false;
    return b_release(0, 1), b_release(0, 2), true;
  }
  void Settled() override { b_settled(0); }
  void WallReaction(const uint8_t*, Wall type) override { b_wall(0, type); }
  int32_t FlagIndex(uint32_t i) override { return get<int32_t>(reinterpret_cast<const uint8_t*>(c.base64) + 0x991f460 + 4 * i); }
};
}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) return std::fprintf(stderr, "usage: bot_genericreact_oracle <recordings> <test set> [cases]\n"), 2;
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 3000000;  // a third to each of the three functions
  ts::Checker k{"bot_genericreact_oracle"};
  Rng r(53);
  c.base64 = reinterpret_cast<uint64_t>(o.exe.base);
  auto patch = [&](uint64_t rva, const void* stub) { o.exe.patch_jump(rva, stub); };
  patch(0x3f58d0, (const void*)&s_cls0), patch(0x3f59c0, (const void*)&s_cls1), patch(0x3f5ba0, (const void*)&s_cls2);
  put<uint32_t>(c.cls[0] + 0xc, wam::Crc32Name("BotStateHitReact"));
  put<uint32_t>(c.cls[1] + 0xc, wam::Crc32Name("BotStateHitReactGame"));
  put<uint32_t>(c.cls[2] + 0xc, wam::Crc32Name("BotStateKnockUp"));

  // The constructors.
  auto o_hitInit = o.fn<MSABI uint8_t* (*)(uint8_t*)>(0x843850);
  auto o_upInit = o.fn<MSABI uint8_t* (*)(uint8_t*)>(0x847d70);
  for (int i = 0; i < 2000; ++i) {
    alignas(16) uint8_t a[0x98], b[0x98];
    for (size_t off = 0; off < sizeof a; off += 8) put<uint64_t>(a + off, r.next());
    std::memcpy(b, a, sizeof a);
    if (i & 1) o_upInit(a), bot::KnockUpParamsInit(b);
    else o_hitInit(a), bot::HitReactParamsInit(b);
    k.eq_bytes({b, sizeof b}, {a, sizeof a}, i & 1 ? "0x847d70" : "0x843850", i);
  }

  const struct {
    uint64_t rva;
    const void* stub;
  } patches[] = {{0x28a8970, (const void*)&s_resolve},  {0x29bd7b0, (const void*)&s_component}, {0x843850, (const void*)&s_hitInit},   {0x847d70, (const void*)&s_upInit},
                 {0x32cf5c0, (const void*)&s_packetDir}, {0x3426610, (const void*)&s_custom},   {0xfbe2c0, (const void*)&s_moveOf},    {0x4b0f80, (const void*)&s_synced},
                 {0x378800, (const void*)&s_position},  {0x3258070, (const void*)&s_hasClass},  {0xbe0880, (const void*)&s_parry},     {0x18ebe90, (const void*)&s_nop},
                 {0x18ebed0, (const void*)&s_nop},      {0x34d2ae0, (const void*)&s_handle},    {0x30838d0, (const void*)&s_immediate}, {0x327c590, (const void*)&s_setState},
                 {0x3676910, (const void*)&s_phase},    {0x4b1810, (const void*)&s_started},    {0x29ba570, (const void*)&s_release},  {0x327c470, (const void*)&s_stateOff},
                 {0x4b1350, (const void*)&s_settled},   {0x18b1790, (const void*)&s_nop},       {0x18b1890, (const void*)&s_nop},      {0x18b1620, (const void*)&s_nop},
                 {0x18b16e0, (const void*)&s_nop},      {0x4aecf0, (const void*)&s_wall},       {0x307ec20, (const void*)&s_xorshift}, {0x3eeea0, (const void*)&s_config}};
  for (const auto& p : patches) o.exe.patch_jump(p.rva, p.stub);
  auto o_near = o.fn<MSABI uint8_t (*)(void*, float, uint8_t)>(0x4b1060);
  auto o_hit = o.fn<MSABI uint8_t (*)(void*, const void*, uint32_t)>(0x4b5c70);
  auto o_air = o.fn<MSABI uint8_t (*)(void*, const void*, uint32_t)>(0x4b55e0);
  static Port port;
  // One vtable for every object the functions call through: the WAMTarget's object's vf11, the mover's vf16, the behavior's vf31.
  put<const void*>(c.vt + 11 * 8, (const void*)&s_near);
  put<const void*>(c.vt + 16 * 8, (const void*)&s_velocity);
  put<const void*>(c.vt + 31 * 8, (const void*)&s_vf31);
  int counts[3] = {}, yes[3] = {};
  for (int i = 0; i < n; ++i) {
    auto fill = [&](uint8_t* p, size_t size) {
      for (size_t off = 0; off + 8 <= size; off += 8) put<uint64_t>(p + off, r.next());
    };
    fill(c.behavior, sizeof c.behavior), fill(c.slot, sizeof c.slot), fill(c.move, sizeof c.move), fill(c.moveDef, sizeof c.moveDef), fill(c.moveCls, sizeof c.moveCls);
    fill(c.paramsInit, 0x90), fill(c.pktDir, 8), fill(c.target, sizeof c.target), fill(c.xf, sizeof c.xf), fill(c.bot, sizeof c.bot), fill(c.damager, sizeof c.damager);
    const int which = i % 3;  // 0x4b1060, 0x4b5c70, 0x4b55e0
    ++counts[which];
    for (uint8_t* obj : {c.behavior, c.mover, c.targetObj}) put<const void*>(obj, c.vt);
    put<const void*>(c.behavior + 8, c.owner);
    c.hasMover = which == 2 || r.chance(85);
    c.hasConfig = r.chance(85);
    put<const void*>(c.owner + 0xf8, c.hasMover ? c.mover : nullptr), put<const void*>(c.owner + 0x78, c.hasConfig ? c.config : nullptr);
    put<float>(c.mover + 0x6dc, r.chance(50) ? r.range(0.0f, 0.2f) : r.f(-1.0f, 5.0f));
    put<float>(c.mover + 0x6e0, r.chance(50) ? r.range(0.0f, 1.5f) : r.f(-1.0f, 5.0f));
    c.behavior[0x498] = uint8_t(r.chance(50) ? r.next() | 0x20 : r.next() & ~0x20ull);
    // The slot and its move.
    put<uint32_t>(c.slot + 0x298, 0x10000000u | uint32_t(r.next() & 0xffffff));
    put<int32_t>(c.slot + 0x2a4, r.chance(10) ? int32_t(r.next()) : int32_t(r.next() % 11) - 1);
    put<int32_t>(c.slot + 0x2a0, r.chance(35) ? 0x78 : int32_t(r.next() % 256));
    put<int32_t>(c.slot + 0x13c, r.chance(30) ? 1 : int32_t(r.next() % 6));
    put<int32_t>(c.slot + 0x140, int32_t(r.next() % 6));
    const bool zeroDir = r.chance(35);
    for (size_t off : {0x208, 0x20c, 0x210}) put<float>(c.slot + off, zeroDir ? 0.0f : r.f(-1.0f, 1.0f));
    put<const void*>(c.move + 0x90, c.moveDef), put<const void*>(c.move + 0x98, c.moveCls);
    c.moveDef[0x1f2] = uint8_t(r.chance(65) ? 0 : r.next());
    put<uint32_t>(c.moveCls + 0x24, r.chance(25) ? 0u : uint32_t(r.next()));
    // The actors.
    put<const void*>(c.damager, r.chance(80) ? c.xf : nullptr);
    put<float>(c.xf + 0x78, r.f(-1.0f, 2.0f));
    for (size_t off : {0x20, 0x24, 0x28}) put<float>(c.xf + off, r.f(-1.0f, 1.0f));
    put<float>(c.bot + 0x90, r.f(0.0f, 2.0f));
    for (int j = 0; j < 3; ++j) c.posBot[j] = r.f(-30.0f, 30.0f), c.posDamager[j] = r.f(-30.0f, 30.0f), c.vel[j] = r.f(-20.0f, 20.0f);
    if (r.chance(15)) std::memcpy(c.posDamager, c.posBot, 12);
    if (r.chance(10)) c.posDamager[0] = c.posBot[0];
    for (size_t off : {0x108, 0x10c}) put<uint32_t>(c.target + off, r.chance(60) ? uint32_t(r.next()) & ~4u : uint32_t(r.next()));
    const float limit = r.chance(40) ? 1.0f : r.f(-1.0f, 3.0f);
    const bool withVelocity = r.chance(60);
    c.hasBot = (which == 0 && withVelocity) || r.chance(90);
    c.hasTarget = which == 1 || (which == 0 && !(limit >= 0.0f)) || r.chance(60);
    c.hasTargetObj = r.chance(30), c.targetAnswer = r.chance(50), c.hasHeld = r.chance(60);
    c.hasDamager = r.chance(85), c.hasMove = r.chance(80), c.moveSynced = r.chance(50), c.hasCls = r.chance(which == 2 ? 90 : 60), c.parryFound = r.chance(70), c.parryFlag = r.chance(70);
    c.configFlag = r.chance(50);
    for (int j = 0; j < 2; ++j) c.hasCustom[j] = r.chance(50), put<float>(reinterpret_cast<uint8_t*>(&c.custom[j]), j ? r.f(-0.1f, 0.3f) : r.range(1.0f, 2.0f));
    c.draw = uint32_t(r.next()), c.handle = r.next();
    put<double>(reinterpret_cast<uint8_t*>(c.base64) + 0xc10e6e8, r.chance(5) ? 0.0 : double(r.range(0.001f, 0.1f)));
    const uint32_t hit = uint32_t(r.next());
    alignas(16) static uint8_t behaviorP[sizeof c.behavior];
    std::memcpy(behaviorP, c.behavior, sizeof c.behavior);
    c.log[0].clear(), c.log[1].clear();
    uint8_t a, b;
    static const char* const kNames[] = {"0x4b1060", "0x4b5c70", "0x4b55e0"};
    if (which == 0) {
      a = o_near(c.behavior, limit, withVelocity);
      b = bot::GenericReactNearGround(limit, withVelocity, port);
    } else if (which == 1) {
      a = o_hit(c.behavior, c.slot, hit);
      b = bot::GenericHitReact(behaviorP, c.slot, hit, port);
    } else {
      a = o_air(c.behavior, c.slot, hit);
      b = bot::GenericAirReact(behaviorP, c.slot, hit, port);
    }
    yes[which] += a != 0;
    k.eq_bytes({&b, 1}, {&a, 1}, kNames[which], i);
    k.eq_bytes({c.log[0].data(), c.log[0].size()}, {c.log[1].data(), c.log[1].size()}, "the calls and params", i);
    k.eq_bytes({behaviorP, sizeof behaviorP}, {c.behavior, sizeof c.behavior}, "the behavior", i);
  }
  std::fprintf(stderr, "%d cases: 0x4b1060 %d (yes %d), 0x4b5c70 %d (yes %d), 0x4b55e0 %d (yes %d)\n", n, counts[0], yes[0], counts[1], yes[1], counts[2], yes[2]);
  return k.report();
}
