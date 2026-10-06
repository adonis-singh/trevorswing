// Oracle test of HTM +0x260 0x110c8a0 TransitionWebLineFire (port/state/web_line_fire_tm.cpp, msm2/web_line_fire.h):
// the original from Spider-Man2.exe next to the port on random TM words, button answers, collider targets, components
// and requests. The transition data constructors 0x1287f90 / 0x127f9f0 (with TransitionData_InitBase and 0x119e0f0),
// 0x34d2b30, Normalize 0x38a3d0 and 0x1288270 run for real; the button cache, the input table 0x381260, the picker
// 0xfc9430, the component lookups, the collider queries, 0x28a8970, 0xf14650, the WebStrikeTarget calls, the held-bot
// component, the DamagePacket and HitReactGame calls, 0xfb55c0 / 0xfb5510, 0x1460ac0, 0xfb9650, 0x10ddbd0,
// 0x34d2ae0 / 0x34d2ea0, ClassInfo_IsA, 0x378800, the TM virtuals and the state machine's request are logging stubs.
// Compares results, call logs (with the requests' data bytes), TM +0xb6c.
// Usage: state_web_line_fire_tm_oracle <recordings> <test set> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <stdexcept>
#include <vector>

#include "msm2/web_line_fire.h"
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
};
float ext(Rng& r) {
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 1e-4f, 0.1f, 1e30f, -1e30f, INFINITY, -INFINITY, NAN};
  return k[r.next() % 11];
}
float pick(Rng& r, float lo, float hi) { return r.chance(4) ? ext(r) : r.uni(lo, hi); }

enum Call : uint32_t {
  kPressed = 1, kHeld, kConsume, kAction8, kPicker, kComp, kSlotFlag, kSlotHandle, kCollTarget, kResolve, kChase,
  kVf120, kWstValid, kWstYank, kWstStrike, kHeldBot, kBotHandle, kRequest, kCanYank, kVf788, kPacket, kHitReact,
  kF80e0, kOnGround, kNearGround, kYankType, kVf268, kStance, kRecord, kTargetHandle, kIsA, kPos,
};
constexpr uint32_t kChaseCls = 0xb1f1500, kWstCls = 0xad99bb0, kPropCls = 0xae95e00, kTrackerCls = 0xb23f290,
                   kHitCls = 0xadf08f0, kLineFireCls = 0xb23f190, kGlideCls = 0xb25ffc0;
constexpr int kActors = 4;  // [0] the hero, then targets

struct Ctx {
  std::vector<uint8_t> log[2];
  alignas(16) uint8_t tm[0xc00] = {}, cache[0x300] = {}, buttons[0x10] = {}, picker[0x10] = {}, coll[0x100] = {},
                      proc[0x10] = {}, sm[0xf00] = {}, mover[0x780] = {}, comp1f0[0x10] = {}, throwComp[0x10] = {},
                      inputTable[0x10] = {}, gstate[0x10] = {}, actor[kActors][0x100] = {}, comps[kActors][8][0x200] = {};
  const void* smVt[0x20] = {};
  const void* tmVt[0x100] = {};
  // Answers (keyed, so the order of the calls does not matter for them).
  std::map<uint32_t, bool> pressed, held;
  uint32_t action8;
  bool picker4, slotFlag7;
  uint32_t slotHandle[0x20];
  std::map<uint32_t, int> resolve;   // handle -> actor index (-1 none)
  int collTarget[3];                 // per type -> actor index (-1 none)
  uint32_t chaseTarget;
  bool vf120, vf268, vf788, reqResult, requested, canYank, hitAccepts, f80e0, onGround, nearGround, isA;
  bool hasComp[kActors][8];
  bool wstValid, wstYank, wstStrike;
  int heldBot;
  uint64_t botHandle;
  uint32_t yankType, stance;
  float rec[6];
  float pos[kActors][4];
  uint64_t idHandle[kActors];
} c;

void put_bytes(int who, const void* p, size_t n) {
  auto* b = static_cast<const uint8_t*>(p);
  c.log[who].insert(c.log[who].end(), b, b + n);
}
template <class T> void val(int who, T v) { put_bytes(who, &v, sizeof v); }
void need(bool ok) {
  if (!ok) std::abort();
}
template <class T> T ld(const uint8_t* p) {
  T v;
  std::memcpy(&v, p, sizeof v);
  return v;
}
template <class T> void put(uint8_t* at, const T& v) { std::memcpy(at, &v, sizeof v); }
void put64(uint8_t* at, const void* p) {
  const uint64_t v = (uint64_t)p;
  std::memcpy(at, &v, 8);
}
uint64_t img() { return ts::Oracle::get().exe.base; }
uint32_t rva(const void* p) { return uint32_t(uint64_t(p) - img()); }
int actorIndex(const void* a) {
  if (!a) return -1;
  for (int i = 0; i < kActors; i++)
    if (a == c.actor[i]) return i;
  std::abort();
}
uint8_t* actorPtr(int i) { return i < 0 ? nullptr : c.actor[i]; }
int compSlot(uint32_t cls) {
  switch (cls) {
    case kChaseCls: return 0;
    case kWstCls: return 1;
    case kPropCls: return 2;
    case kTrackerCls: return 3;
    case kHitCls: return 4;
    case kLineFireCls: return 5;
    case kGlideCls: return 6;
  }
  std::abort();
}
uint32_t bits(float f) {
  uint32_t u;
  std::memcpy(&u, &f, 4);
  return u;
}

// The requests' data bytes with the ones the constructors leave to the stack cleared.
void logRequest(int who, uint32_t cls, const uint8_t* d) {
  const size_t n = cls == 0xb23f190 ? 0x69 : 0x44;
  std::vector<uint8_t> b(d, d + n);
  for (size_t i = 0x1d; i < 0x21; i++) b[i] = 0;
  if (cls == 0xb23f190) {
    b[0x68] &= 0x7f;  // 0x1287f90 keeps the stack's bit 7
  } else {
    b[0x23] = 0;
    b[0x40] &= 3;
    b[0x41] = b[0x42] = b[0x43] = 0;
  }
  val(who, kRequest), val(who, cls), put_bytes(who, b.data(), b.size());
}

// ---- the original's callees
MSABI bool s_pressed(void* cache, uint32_t hash, float window, uint8_t ev, uint8_t since) {
  need(cache == c.buttons && ev == 0 && since == 0);
  val(1, kPressed), val(1, hash), val(1, bits(window));
  return c.pressed[hash];
}
MSABI bool s_held(void* cache, uint32_t hash, float minHold, float maxAge, uint8_t ev, uint8_t ih) {
  need(cache == c.buttons);
  val(1, kHeld), val(1, hash), val(1, bits(minHold)), val(1, bits(maxAge)), val(1, ev), val(1, ih);
  return c.held[hash];
}
MSABI void s_consume(void* cache, uint32_t hash, float window, uint32_t skip, uint8_t shared) {
  need(cache == c.buttons && window == 0.0f && skip == 0 && shared == 0);
  val(1, kConsume), val(1, hash);
}
MSABI uint32_t s_action8(void* t, uint32_t i) {
  need(rva(t) == 0xac3d400 && i == 8);
  val(1, kAction8);
  return c.action8;
}
MSABI bool s_picker4(void* p, uint32_t k) {
  need(p == c.picker && k == 4);
  val(1, kPicker);
  return c.picker4;
}
void* comp(int a, const void* cls) {
  const uint32_t k = rva(cls);
  const int s = compSlot(k);
  val(1, kComp), val(1, a), val(1, k);
  return c.hasComp[a][s] ? c.comps[a][s] : nullptr;
}
MSABI void* s_compA(uint8_t* p, const void* cls) { return comp(actorIndex(p - 0x58), cls); }
MSABI void* s_compB(uint8_t* p, const void* cls) { return comp(actorIndex(p - 0x80), cls); }
MSABI bool s_slotFlag(void* coll, uint32_t slot) {
  need(coll == c.coll);
  val(1, kSlotFlag), val(1, slot);
  return slot == 7 ? c.slotFlag7 : false;
}
MSABI uint32_t* s_slotHandle(void* coll, uint32_t* out, uint32_t slot, uint8_t f) {
  need(coll == c.coll && f == 0);
  val(1, kSlotHandle), val(1, slot);
  *out = c.slotHandle[slot];
  return out;
}
MSABI void* s_collTarget(void* coll, uint32_t type, uint8_t check) {
  need(coll == c.coll && check == 1 && type >= 1 && type <= 2);
  val(1, kCollTarget), val(1, type);
  return actorPtr(c.collTarget[type]);
}
MSABI void* s_resolve(const uint32_t* h) {
  val(1, kResolve), val(1, *h);
  auto it = c.resolve.find(*h);
  return it == c.resolve.end() ? nullptr : actorPtr(it->second);
}
MSABI uint32_t* s_chase(void* comp, uint32_t* out) {
  need(comp == c.comps[0][0]);
  val(1, kChase);
  *out = c.chaseTarget;
  return out;
}
MSABI bool s_vf120(void* tm, void* a) {
  need(tm == c.tm);
  val(1, kVf120), val(1, actorIndex(a));
  return c.vf120;
}
MSABI bool s_vf268(void* tm, void* a, uint32_t type, uint64_t z0, uint64_t z1, uint32_t z2) {
  need(tm == c.tm && z0 == 0 && z1 == 0 && z2 == 0);
  val(1, kVf268), val(1, actorIndex(a)), val(1, type);
  return c.vf268;
}
MSABI bool s_vf788(void* tm, void* a) {
  need(tm == c.tm);
  val(1, kVf788), val(1, actorIndex(a));
  return c.vf788;
}
bool wstComp(const void* p) {
  for (int a = 1; a < kActors; a++)
    if (p == c.comps[a][1]) return true;
  return false;
}
MSABI bool s_wstValid(void* comp, float amount, const float* stick) {
  need(wstComp(comp) && stick == reinterpret_cast<const float*>(c.tm + 0x760));
  val(1, kWstValid), val(1, bits(amount));
  return c.wstValid;
}
MSABI uint8_t s_wstYank(void* comp) { return need(wstComp(comp)), val(1, kWstYank), uint8_t(c.wstYank); }
MSABI uint8_t s_wstStrike(void* comp) { return need(wstComp(comp)), val(1, kWstStrike), uint8_t(c.wstStrike); }
MSABI void* s_heldBot(void* t) {
  need(t == c.throwComp);
  val(1, kHeldBot);
  return actorPtr(c.heldBot);
}
MSABI uint64_t* s_botHandle(uint64_t* out, void* e) {
  val(1, kBotHandle), val(1, actorIndex(e));
  *out = c.botHandle;
  return out;
}
MSABI bool s_request(void* sm, const void* cls, const uint8_t* d) {
  need(sm == c.sm);
  logRequest(1, rva(cls), d);
  c.sm[0xe38] = c.requested;
  return c.reqResult;
}
MSABI bool s_canYank(void* t, void* a) {
  need(t == c.throwComp);
  val(1, kCanYank), val(1, actorIndex(a));
  return c.canYank;
}
MSABI void s_pktCtor(void*) { val(1, kPacket); }
MSABI void s_pktNop(void*) {}
MSABI void s_pktSet(void*, uint32_t v) { need(v == 0x87); }
MSABI uint32_t* s_heroHandle(void* drv, uint32_t* out) {
  need(drv == c.tm);
  *out = 0x1234;
  return out;
}
MSABI bool s_hitReact(void* comp, uint32_t a, uint32_t b, void*, uint32_t d) {
  need(a == 0 && b == 0 && d == 0);
  bool ok = false;
  for (int i = 1; i < kActors; i++) ok |= comp == c.comps[i][4];
  need(ok);
  val(1, kHitReact);
  return c.hitAccepts;
}
MSABI bool s_f80e0(void* t) { return need(t == c.throwComp), val(1, kF80e0), c.f80e0; }
MSABI bool s_onGround(void* a) { return val(1, kOnGround), val(1, actorIndex(a)), c.onGround; }
MSABI bool s_nearGround(void* a, float h) {
  need(h == -1.0f);
  return val(1, kNearGround), val(1, actorIndex(a)), c.nearGround;
}
MSABI uint32_t s_yankType(void* a, void* hero, uint32_t z) {
  need(hero == c.actor[0] && z == 0);
  val(1, kYankType), val(1, actorIndex(a));
  return c.yankType;
}
MSABI uint32_t s_stance(void* comp) { return need(comp == c.comp1f0), val(1, kStance), c.stance; }
MSABI float* s_record(void* p, float* out, uint32_t t) {
  need(p == c.proc && t == 1);
  val(1, kRecord);
  std::memcpy(out, c.rec, sizeof c.rec);
  return out;
}
MSABI uint64_t* s_targetHandle(uint64_t* out, const uint32_t* id) {
  int a = -1;
  for (int i = 1; i < kActors; i++)
    if (*id == ((ld<uint16_t>(c.actor[i] + 8) & 0x7ffu) << 20 | (ld<uint32_t>(c.actor[i] + 0xc) & 0xfffff))) a = i;
  need(a > 0);
  val(1, kTargetHandle), val(1, a);
  *out = c.idHandle[a];
  return out;
}
MSABI bool s_isA(const void* ci, const void* cls) {
  need(ci == c.gstate);
  val(1, kIsA), val(1, rva(cls));
  return c.isA;
}
MSABI float* s_pos(void* a) {
  const int i = actorIndex(a);
  val(1, kPos), val(1, i);
  return c.pos[i];
}

// ---- the port's env
struct Port final : WebLineFireTmEnv {
  int idx(uint64_t a) { return actorIndex(reinterpret_cast<void*>(a)); }
  bool comp(int a, uint32_t cls) {
    val(0, kComp), val(0, a), val(0, cls);
    return c.hasComp[a][compSlot(cls)];
  }
  bool Pressed(uint32_t hash, float window) override {
    val(0, kPressed), val(0, hash), val(0, bits(window));
    return c.pressed[hash];
  }
  bool Held(uint32_t hash, float minHold, float maxAge, bool ev, bool ih) override {
    val(0, kHeld), val(0, hash), val(0, bits(minHold)), val(0, bits(maxAge)), val(0, uint8_t(ev)), val(0, uint8_t(ih));
    return c.held[hash];
  }
  void Consume(uint32_t hash) override { val(0, kConsume), val(0, hash); }
  uint32_t InputAction8() override { return val(0, kAction8), c.action8; }
  bool PickerBuffered4() override { return val(0, kPicker), c.picker4; }
  bool CollSlotFlag(uint32_t slot) override {
    val(0, kSlotFlag), val(0, slot);
    return slot == 7 ? c.slotFlag7 : false;
  }
  uint32_t CollSlotHandle(uint32_t slot) override { return val(0, kSlotHandle), val(0, slot), c.slotHandle[slot]; }
  uint64_t CollTarget(uint32_t type) override {
    val(0, kCollTarget), val(0, type);
    return uint64_t(actorPtr(c.collTarget[type]));
  }
  uint32_t CollF68() override { return ld<uint32_t>(c.coll + 0x68); }
  void ProcessorRecord1(float out[6]) override {
    val(0, kRecord);
    std::memcpy(out, c.rec, sizeof c.rec);
  }
  uint64_t Resolve(uint32_t h) override {
    val(0, kResolve), val(0, h);
    auto it = c.resolve.find(h);
    return it == c.resolve.end() ? 0 : uint64_t(actorPtr(it->second));
  }
  bool ChaseZip() override { return comp(0, kChaseCls); }
  uint32_t ChaseZipTarget() override { return val(0, kChase), c.chaseTarget; }
  bool TmVf120(uint64_t a) override { return val(0, kVf120), val(0, idx(a)), c.vf120; }
  bool WebStrikeTarget(uint64_t a, float amount, const Vec3&, bool* valid, bool* yank, bool* strike) override {
    if (!comp(idx(a), kWstCls)) return false;
    val(0, kWstValid), val(0, bits(amount));
    *valid = c.wstValid;
    val(0, kWstYank);
    *yank = c.wstYank;
    val(0, kWstStrike);
    *strike = c.wstStrike;
    return true;
  }
  bool PropCarryable(uint64_t a, bool* f182) override {
    if (!comp(idx(a), kPropCls)) return false;
    *f182 = c.comps[idx(a)][2][0x182] & 1;
    return true;
  }
  bool LineFireTracker(float* f50) override {
    if (!comp(0, kTrackerCls)) return false;
    *f50 = ld<float>(c.comps[0][3] + 0x50);
    return true;
  }
  bool HasThrowComponent() override { return ld<uint64_t>(c.cache + 0x1c0) != 0; }
  uint64_t HeldBot() override { return val(0, kHeldBot), uint64_t(actorPtr(c.heldBot)); }
  uint64_t BotHandle(uint64_t bot) override { return val(0, kBotHandle), val(0, idx(bot)), c.botHandle; }
  float MoverF6dc() override { return ld<float>(c.mover + 0x6dc); }
  bool RequestThrowHeldBot(const WebThrowHeldBotData& d) override {
    logRequest(0, 0xb23ea10, reinterpret_cast<const uint8_t*>(&d));
    c.sm[0xe38] = c.requested;
    return c.reqResult;
  }
  bool StateRequested() override { return c.sm[0xe38] != 0; }
  bool ThrowCanYank(uint64_t a) override { return val(0, kCanYank), val(0, idx(a)), c.canYank; }
  bool TmVf788(uint64_t a) override { return val(0, kVf788), val(0, idx(a)), c.vf788; }
  bool HitReactAccepts(uint64_t target, bool* accepts) override {
    val(0, kPacket);
    if (!target || !comp(idx(target), kHitCls)) return false;
    val(0, kHitReact);
    *accepts = c.hitAccepts;
    return true;
  }
  bool ThrowF80e0() override { return val(0, kF80e0), c.f80e0; }
  bool WamTargetPicker() override { return ld<uint64_t>(c.cache + 0x1e8) != 0; }
  bool TargetOnGround(uint64_t a) override { return val(0, kOnGround), val(0, idx(a)), c.onGround; }
  bool TargetNearGround(uint64_t a) override { return val(0, kNearGround), val(0, idx(a)), c.nearGround; }
  uint32_t YankType(uint64_t a) override { return val(0, kYankType), val(0, idx(a)), c.yankType; }
  bool TmVf268(uint64_t a, uint32_t type) override { return val(0, kVf268), val(0, idx(a)), val(0, type), c.vf268; }
  uint32_t Stance() override { return val(0, kStance), c.stance; }
  uint64_t TargetHandle(uint64_t a) override { return val(0, kTargetHandle), val(0, idx(a)), c.idHandle[idx(a)]; }
  bool StateIs(uint32_t cls) override {
    if (!ld<uint64_t>(c.tm + 0xbf8)) return false;  // the oracle keeps the 0xb223c48 choice here
    val(0, kIsA), val(0, cls);
    return c.isA;
  }
  bool LineFireComponent(uint8_t* f) override {
    if (!comp(0, kLineFireCls)) return false;
    *f = c.comps[0][5][0x1d9];
    return true;
  }
  bool GlideComponent(uint8_t* f) override {
    if (!comp(0, kGlideCls)) return false;
    *f = c.comps[0][6][0x104];
    return true;
  }
  Vec3 TargetPosition(uint64_t a) override {
    val(0, kPos), val(0, idx(a));
    return {c.pos[idx(a)][0], c.pos[idx(a)][1], c.pos[idx(a)][2]};
  }
  Vec3 MoverF60c() override { return ld<Vec3>(c.mover + 0x60c); }
  bool RequestWebLineFire(const WebLineFireData& d) override {
    logRequest(0, 0xb23f190, reinterpret_cast<const uint8_t*>(&d));
    c.sm[0xe38] = c.requested;
    return c.reqResult;
  }
};

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
  ts::Checker k{"state_web_line_fire_tm_oracle"};
  Rng r(11);

  const std::pair<uint32_t, const void*> patches[] = {
      {0x1056720, (const void*)&s_pressed},     {0x1056430, (const void*)&s_held},
      {0x1056b90, (const void*)&s_consume},     {0x381260, (const void*)&s_action8},
      {0xfc9430, (const void*)&s_picker4},      {0x29bea20, (const void*)&s_compA},
      {0x29bd860, (const void*)&s_compB},       {0x1048c30, (const void*)&s_slotFlag},
      {0x1048510, (const void*)&s_slotHandle},  {0x10481a0, (const void*)&s_collTarget},
      {0x28a8970, (const void*)&s_resolve},     {0xf14650, (const void*)&s_chase},
      {0x62e4c0, (const void*)&s_wstValid},     {0x62e4b0, (const void*)&s_wstYank},
      {0x62e4a0, (const void*)&s_wstStrike},    {0x10c8cf0, (const void*)&s_heldBot},
      {0x34d2ea0, (const void*)&s_botHandle},   {0x10c7fc0, (const void*)&s_canYank},
      {0x39ec800, (const void*)&s_pktCtor},     {0x39ef460, (const void*)&s_pktNop},
      {0x39eed40, (const void*)&s_pktNop},      {0x39ec9b0, (const void*)&s_pktNop},
      {0xbe01e0, (const void*)&s_pktSet},       {0x29ba730, (const void*)&s_heroHandle},
      {0x69a3d0, (const void*)&s_hitReact},     {0x10c80e0, (const void*)&s_f80e0},
      {0xfb55c0, (const void*)&s_onGround},     {0xfb5510, (const void*)&s_nearGround},
      {0x1460ac0, (const void*)&s_yankType},    {0xfb9650, (const void*)&s_stance},
      {0x10ddbd0, (const void*)&s_record},      {0x34d2ae0, (const void*)&s_targetHandle},
      {0x29ba530, (const void*)&s_isA},         {0x378800, (const void*)&s_pos},
  };
  for (auto [a, fn] : patches) o.exe.patch_jump(a, fn);
  c.smVt[0x50 / 8] = (const void*)&s_request;
  c.tmVt[0x120 / 8] = (const void*)&s_vf120;
  c.tmVt[0x268 / 8] = (const void*)&s_vf268;
  c.tmVt[0x788 / 8] = (const void*)&s_vf788;
  put64(c.tm, c.tmVt);
  put64(c.sm, c.smVt);
  put64(c.tm + 0x10, c.actor[0]);
  put64(c.tm + 0x50, c.sm);
  put64(c.tm + 0x60, c.buttons);
  put64(c.tm + 0x658, c.cache);
  put64(c.cache + 0x128, c.coll);
  put64(c.cache + 0x138, c.proc);
  put64(c.cache + 0xf8, c.mover);
  put64(c.cache + 0x1f0, c.comp1f0);
  put64(c.cache + 0x208, c.picker);

  WebLineFireGlobals g;
  g.lineFireId = o.exe.ref<uint32_t>(0xb23f20c) = uint32_t(r.next());
  g.throwId = o.exe.ref<uint32_t>(0xb23ea8c) = uint32_t(r.next());
  uint32_t& frame = o.exe.ref<uint32_t>(0xc10e708);
  uint8_t& alt0 = o.exe.ref<uint8_t>(0x99e7880);
  uint8_t& alt1 = o.exe.ref<uint8_t>(0x99e7881);
  uint64_t& gstate = o.exe.ref<uint64_t>(0xb223c48);
  g.windowRecent = o.exe.ref<float>(0x99e7ab0);
  g.windowMin = o.exe.ref<float>(0x99e7aac);
  g.yankHold = o.exe.ref<float>(0x99c9b84);
  const uint32_t kHashes[] = {0x775e96e1, 0xb513d2d6, 0x9207eef4, 0x13572468};
  auto o_fn = o.fn<MSABI bool (*)(void*, void*, uint32_t)>(0x110c8a0);
  int reqLine = 0, reqThrow = 0, trues = 0, withTarget = 0;
  for (int i = 0; i < n; ++i) {
    // TM words
    c.tm[0x7d3] = r.chance(90) ? 0 : uint8_t(r.next());
    put<uint32_t>(c.tm + 0x7c4, r.chance(60) ? 0 : uint32_t(r.next()) & (r.chance(50) ? 0x28000u : ~0u));
    put<uint32_t>(c.tm + 0x7d0, r.chance(70) ? 0 : uint32_t(r.next()));
    frame = uint32_t(r.chance(5) ? r.next() % 3 : r.next());
    const uint32_t f60 = r.chance(30) ? frame - uint32_t(r.next() % 4) : uint32_t(r.next());
    put<uint32_t>(c.tm + 0xb60, f60);
    put<uint32_t>(c.tm + 0xb6c, r.chance(40) ? 0 : r.chance(50) ? frame - uint32_t(r.next() % 4) : uint32_t(r.next()));
    put<float>(c.tm + 0x9c, pick(r, 0, 0.6f));
    for (int w = 0; w < 3; w++) {
      put<float>(c.tm + 0x700 + 4 * w, pick(r, -1, 1));
      put<float>(c.tm + 0x710 + 4 * w, pick(r, -50, 50));
      put<float>(c.tm + 0x760 + 4 * w, pick(r, -1, 1));
      put<uint32_t>(c.tm + 0x784 + 4 * w, uint32_t(r.next()));
      put<float>(c.mover + 0x60c + 4 * w, pick(r, -10, 10));
    }
    put<float>(c.tm + 0x7d4, pick(r, 0, 1));
    put<float>(c.mover + 0x6dc, pick(r, -1, 1));
    // globals
    alt0 = r.chance(80) ? 0 : 1;
    alt1 = r.chance(80) ? 0 : 1;
    const bool hasState = r.chance(60);
    gstate = hasState ? uint64_t(c.gstate) : 0;
    put<uint64_t>(c.tm + 0xbf8, gstate);
    // answers
    for (uint32_t h : kHashes) c.pressed[h] = r.chance(60), c.held[h] = r.chance(40);
    c.action8 = r.chance(85) ? 0 : kHashes[3];
    c.picker4 = r.chance(20);
    c.slotFlag7 = r.chance(5);
    for (auto& h : c.slotHandle) h = uint32_t(r.next() % 8);
    c.resolve.clear();
    for (uint32_t h = 0; h < 8; h++) c.resolve[h] = r.chance(60) ? -1 : int(1 + r.next() % 3);
    for (int t = 1; t <= 2; t++) c.collTarget[t] = r.chance(35) ? -1 : int(1 + r.next() % 3);
    c.chaseTarget = uint32_t(r.next() % 8);
    c.vf120 = r.chance(30), c.vf268 = r.chance(50), c.vf788 = r.chance(50), c.reqResult = r.chance(85);
    c.requested = r.chance(20), c.canYank = r.chance(50), c.hitAccepts = r.chance(60), c.f80e0 = r.chance(50);
    c.onGround = r.chance(50), c.nearGround = r.chance(50), c.isA = r.chance(50);
    for (int a = 0; a < kActors; a++)
      for (int s = 0; s < 8; s++) c.hasComp[a][s] = r.chance(s == 1 || s == 2 ? 20 : 35);
    c.wstValid = true, c.wstYank = r.chance(30), c.wstStrike = r.chance(30);
    for (int a = 1; a < kActors; a++) c.comps[a][2][0x182] = uint8_t(r.next());
    put<float>(c.comps[0][3] + 0x50, pick(r, -1, 1));
    c.comps[0][5][0x1d9] = uint8_t(r.next());
    c.comps[0][6][0x104] = uint8_t(r.next());
    put64(c.cache + 0x1c0, r.chance(25) ? c.throwComp : nullptr);
    put64(c.cache + 0x1e8, r.chance(70) ? c.picker : nullptr);
    put<uint32_t>(c.coll + 0x68, r.chance(70) ? 0 : 1);
    c.heldBot = r.chance(50) ? -1 : int(1 + r.next() % 3);
    c.botHandle = r.next();
    static const uint32_t kTypes[] = {9, 0x5b, 8, 10, 3};
    c.yankType = kTypes[r.next() % 5];
    static const uint32_t kStances[] = {0x2500434, 0xa037459e, 0xcebd9429, 0x12345678, 0};
    c.stance = kStances[r.next() % 5];
    for (int w = 0; w < 6; w++) c.rec[w] = r.chance(20) ? 0.0f : pick(r, -3, 3);
    for (int a = 0; a < kActors; a++) {
      put<uint16_t>(c.actor[a] + 0x88, r.chance(50) ? 0 : 2);
      put<uint16_t>(c.actor[a] + 8, uint16_t(a * 0x101 + 1));
      put<uint32_t>(c.actor[a] + 0xc, uint32_t(a * 0x10001 + 7));
      for (int w = 0; w < 3; w++) c.pos[a][w] = pick(r, -50, 50);
      c.idHandle[a] = r.next();
    }
    const int prevIdx = r.chance(70) ? -1 : int(1 + r.next() % 3);
    const uint32_t flags = uint32_t(r.next() % 4);

    const uint32_t b6c = ld<uint32_t>(c.tm + 0xb6c);
    for (auto& l : c.log) l.clear();
    c.sm[0xe38] = 0;
    const bool want = o_fn(c.tm, actorPtr(prevIdx), flags);
    const uint32_t wantB6c = ld<uint32_t>(c.tm + 0xb6c);

    WebLineFireTm tm{};
    tm.f7d3 = c.tm[0x7d3];
    tm.f7c4 = ld<uint32_t>(c.tm + 0x7c4);
    tm.f7d0 = ld<uint32_t>(c.tm + 0x7d0);
    tm.fb60 = f60;
    tm.fb6c = b6c;
    tm.f9c = ld<float>(c.tm + 0x9c);
    tm.facing = ld<Vec3>(c.tm + 0x700);
    tm.pos = ld<Vec3>(c.tm + 0x710);
    tm.stick = ld<Vec3>(c.tm + 0x760);
    tm.stickAmount = ld<float>(c.tm + 0x7d4);
    std::memcpy(tm.f784, c.tm + 0x784, 12);
    g.frame = frame;
    g.altYank = alt0;
    g.altYank2 = alt1;
    c.sm[0xe38] = 0;
    Port env;
    bool got;
    try {
      got = TransitionWebLineFire(tm, uint64_t(actorPtr(prevIdx)), flags, g, env);
    } catch (const std::logic_error&) {
      std::fprintf(stderr, "case %d: the port threw (the original returned)\n", i);
      got = !want;
    }
    k.eq_u32(got, want, "0x110c8a0 result", i);
    k.eq_bytes(c.log[0], c.log[1], "0x110c8a0 calls", i);
    k.eq_u32(tm.fb6c, wantB6c, "0x110c8a0 TM +0xb6c", i);
    if (getenv("DBG") && c.log[0] != c.log[1] && (k.failed < 4 || (getenv("DBGCASE") && atoi(getenv("DBGCASE")) == i))) {
      for (int w = 0; w < 2; w++) {
        for (size_t q = 0; q < c.log[w].size(); q++) std::fprintf(stderr, "%02x", c.log[w][q]);
        std::fprintf(stderr, "\n");
      }
    }
    trues += want;
    for (size_t q = 0; q + 8 <= c.log[1].size(); q++) {
      if (ld<uint32_t>(&c.log[1][q]) == kRequest) {
        const uint32_t cls = ld<uint32_t>(&c.log[1][q + 4]);
        reqLine += cls == 0xb23f190, reqThrow += cls == 0xb23ea10;
        break;
      }
    }
    withTarget += c.collTarget[1] >= 0 || c.collTarget[2] >= 0;
  }
  std::fprintf(stderr, "0x110c8a0: %d cases, %d true, %d HeroStateWebLineFire requests, %d HeroStateThrowHeldBot requests, %d with a collider target\n", n, trues, reqLine, reqThrow, withTarget);
  return k.report();
}
