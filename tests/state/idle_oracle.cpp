// Oracle test of the HeroStateIdle processor (port/state/idle.cpp) on random object bytes and callee answers:
// vf10 0x1360230, vf11 0x1360320, vf13 0x1360860, vf15 0x13606e0, vf20 0x1360910, vf21 0x1360a70, vf22 0x1360d40,
// vf23 0x1360da0, vf24 0x1360de0, vf25 0x1360fb0, vf26 0x1361050, vf27 0x1361070, vf28 0x13615e0, vf29 0x13618f0,
// vf31 0x1361950, 0x1361fd0, 0x13620d0, 0x13624b0, 0x1361df0. RandomRange 0x38b4f0, LinearStep 0x424bc0 and
// AngleBetween 0x31272c0 are real; every other callee and the processor's own virtuals are logging stubs. Compares the
// result, the call logs and the processor bytes.
// Needs the game files. Usage: state_idle_oracle <recordings dir> <test set file> [cases]
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/state_idle.h"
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
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 0.5f, 1e30f, -1e30f, INFINITY, -INFINITY, NAN, -NAN, 1e-41f};
  return k[r.next() % 12];
}
float val(Rng& r, float a, float b) { return r.chance(5) ? ext(r) : r.uni(a, b); }

enum Call : uint32_t {
  kInitProc, kProcFlags, kSubscribe, kBaseEnter, kBaseExit, kIsClass, kHook, kDataFacing, kFidgetClip, kRandom,
  kTravEvent, kCombatHandle, kLock60Set, kLock60Has, kMoverLimits, kMoverHold, kBusy, kGlobal, kCombatBusy, kCombo1,
  kCombo2, kCombo3, kCombatPlayed, kAltFidget, kCombat5a0, kCompFind, kTip, kFidgetIndex, kFidgetVariants,
  kSetPlaying, kTimesA, kTimesB, kOverride, kGraphTag, kGraphVar, kGraphInt, kGraphFloat, kRate, kTime, kRestart,
  kNearEnd, kVar158, kRequest, kInstFlag, kGraphClip, kClipValid, kClipAngle, kRange, kEvent, kEvCtor, kEvDecode,
  kRelease, kNoBlend, kIkOn, kIkOff, kIkSet, kPelvisOn, kPelvisOff, kRead, kMsgBase, kLookClamp,
  kVf22, kVf23, kVf24, kVf25, kVf26, kVf27, kVf28, kVf29, kVf30, kVf32, kCount
};

constexpr uint32_t kCurH = 0x6160, kClipH = 0x7170;
// The message fields the processor reads.
constexpr uint32_t kFields[] = {0xa0cce306, 0xc57bdcae, 0xcb86ef8f, 0xb37847ee,
                                0x7a248ff0, 0x3cb31d7d, 0x3ecc7218, 0xbed7d58d};
constexpr int kNumFields = sizeof kFields / sizeof kFields[0];
int fieldSlot(uint32_t h) {
  for (int i = 0; i < kNumFields; ++i)
    if (kFields[i] == h) return i;
  return -1;
}

struct Field {
  bool present, readable;
  uint8_t bytes[12];
};

struct Ctx {
  std::vector<uint8_t> log[2];
  int cnt[kCount] = {};
  const uint8_t* base;
  // Answers.
  bool fidgetClip, combatHandleOk, lock60Has, busy, global, combatBusy, combo3, altOk, combat5a0, override_, near,
      curOk, clipOk, clipValid, evOk, noBlend, ikOn, timesBOk, reqInstOk;
  uint32_t random[8], varied, combo2, altAnim, tagSpeed, tagStance, reqH, v25[5];
  int nRandom;
  int32_t fidgetIdx, var158, comp50, v27mode;
  int nVariants[2];
  uint8_t on[2][8], e138Ctor, e138Dec;
  float tip, range[3], v24, v26, times[2][6], clampOut[2];
  Vec3 facing;
  Field fields[kNumFields];
  uint8_t fieldIdx[kNumFields];
  const void* procVt[0x30] = {};
  const void* lockVt[0x10] = {};
  const void* flagsVt[0x10] = {};
  const void* combatVt[0x40] = {};
  const void* evVt[0x10] = {};
  alignas(16) uint8_t proc[0x170] = {}, data[0x40] = {}, actorObj[0x90] = {}, xform[0x40] = {}, cache[0x330] = {},
                      graph[0xd00] = {}, lock60[0x10] = {}, flags[0x10] = {}, combat[0x900] = {},
                      chandle[0x10] = {}, alt[0x50] = {}, alt48[0x220] = {}, comp[0x60] = {}, mover[0x780] = {},
                      ik[0x10] = {}, hook[0x10] = {}, cam[0x70] = {}, o2d8[0x250] = {}, o2b8[0x10] = {},
                      o1f0[0x10] = {}, owner[0x10] = {}, timesA[0x20] = {}, timesB[0x60] = {}, curInst[0x3e0] = {},
                      clipInst[0x10] = {}, reqInst[0x10] = {}, ev[0x10] = {}, msg[0x10] = {},
                      msgDef[0x20] = {}, enumMgr[0x28] = {};
  uint32_t tags[0x40];
} c;

void put_bytes(int who, const void* p, size_t n) {
  auto* b = static_cast<const uint8_t*>(p);
  c.log[who].insert(c.log[who].end(), b, b + n);
}
template <class T>
void val(int who, T v) {
  put_bytes(who, &v, sizeof v);
}
void call(int who, Call k) {
  val(who, uint32_t(k));
  if (who) c.cnt[k]++;
}
void need(bool ok) {
  if (!ok) std::abort();
}
template <class T>
void put(uint8_t* at, const T& v) {
  std::memcpy(at, &v, sizeof v);
}
template <class T>
T get(const uint8_t* at) {
  T v;
  std::memcpy(&v, at, sizeof v);
  return v;
}
void put64(uint8_t* at, const void* p) {
  const uint64_t v = (uint64_t)p;
  std::memcpy(at, &v, 8);
}
uint8_t* cacheAt(uint32_t off) { return get<uint8_t*>(c.cache + off); }
uint8_t* inst(uint32_t h) {
  if (h == kCurH) return c.curOk ? c.curInst : nullptr;
  if (h == kClipH) return c.clipOk ? c.clipInst : nullptr;
  if (h == c.reqH) return c.reqInstOk ? c.reqInst : nullptr;
  return nullptr;
}
uint32_t random(int who) {
  call(who, kRandom);
  return c.random[c.nRandom++ & 7];
}
bool readField(int who, uint32_t h, void* dst, uint32_t size) {
  const int i = fieldSlot(h);
  need(i >= 0);
  if (!c.fields[i].present) return false;
  call(who, kRead), val(who, h), val(who, size);
  if (!c.fields[i].readable) return false;
  std::memcpy(dst, c.fields[i].bytes, size);
  return true;
}

// ---- the original's callees ----
MSABI void s_initProc(uint8_t* p) { need(p == c.proc), call(1, kInitProc), p[0x20] ^= 0x5a; }
MSABI void s_procFlags(uint8_t* p, uint32_t f) { need(p == c.proc), call(1, kProcFlags), val(1, f); }
MSABI void s_subscribe(uint8_t* p, const uint8_t* q) {
  need(p == c.proc && get<const void*>(q) == c.base + 0x1361df0 && get<uint64_t>(q + 8) == 0 &&
       get<uint64_t>(q + 0x20) == 0);
  call(1, kSubscribe), val(1, get<uint64_t>(q + 0x18)), val(1, get<uint32_t>(q + 0x28));
}
MSABI void s_baseEnter(uint8_t* p, const uint8_t* d) { need(p == c.proc && d == c.data), call(1, kBaseEnter); }
MSABI void s_baseExit(uint8_t* p) { need(p == c.proc), call(1, kBaseExit); }
MSABI bool s_isClass(uint8_t* p, const uint8_t* d, const void* cls) {
  need(p == c.proc && d == c.data && cls == c.base + 0xb2503d0);
  return call(1, kIsClass), false;
}
MSABI void s_hookEnter(void* h) { need(h == c.hook), call(1, kHook), val(1, uint8_t(1)); }
MSABI void s_hookExit(void* h) { need(h == c.hook), call(1, kHook), val(1, uint8_t(0)); }
MSABI Vec3* s_dataFacing(const uint8_t* d, Vec3* out) {
  need(d == c.data);
  call(1, kDataFacing);
  *out = c.facing;
  return out;
}
MSABI bool s_fidgetClip(void* a, uint32_t anim, uint8_t one) {
  need(a == c.actorObj && one == 1);
  return call(1, kFidgetClip), val(1, anim), c.fidgetClip;
}
MSABI uint32_t s_random() { return random(1); }
MSABI void s_travEvent(void* o, uint32_t h) { need(o == c.o1f0), call(1, kTravEvent), val(1, h); }
MSABI void* s_combatHandle(void* cm, uint64_t z) {
  need(cm == cacheAt(0xd0) && uint32_t(z) == 0);
  return call(1, kCombatHandle), c.combatHandleOk ? c.chandle : nullptr;
}
MSABI void s_lock60Set(void* l, uint32_t a, uint32_t b) { need(l == c.lock60), call(1, kLock60Set), val(1, a), val(1, b); }
MSABI bool s_lock60Has(void* l, uint32_t bit) { return need(l == c.lock60), call(1, kLock60Has), val(1, bit), c.lock60Has; }
MSABI void s_moverLimits(void* m, float a, float b, float d) {
  need(m == c.mover), call(1, kMoverLimits), val(1, a), val(1, b), val(1, d);
}
MSABI void s_moverHold(void* m) { need(m == c.mover), call(1, kMoverHold); }
MSABI bool s_busy(void* o) { return need(o == cacheAt(0x2b8)), call(1, kBusy), c.busy; }
MSABI bool s_global(const void* g) { return need(g == c.base + 0x9937b60), call(1, kGlobal), c.global; }
MSABI bool s_combatBusy(void* cm, uint64_t z) {
  need(cm == c.combat && uint32_t(z) == 0);
  return call(1, kCombatBusy), c.combatBusy;
}
MSABI uint32_t s_combo1(void* cm, uint64_t z) { return need(cm == c.combat && uint32_t(z) == 0), call(1, kCombo1), 0x77u; }
MSABI uint32_t s_combo2(void* cm, uint32_t h) { return need(cm == c.combat && h == 0x77), call(1, kCombo2), c.combo2; }
MSABI bool s_combo3(void* cm, uint32_t h) { return need(cm == c.combat && h == 0x77), call(1, kCombo3), c.combo3; }
MSABI void s_combatPlayed(void* cm) { need(cm == c.combat), call(1, kCombatPlayed); }
MSABI void* s_altFidget(void* cm, uint64_t z) {
  need(cm == c.combat && uint32_t(z) == 0);
  return call(1, kAltFidget), c.altOk ? c.alt : nullptr;
}
MSABI bool s_combat5a0(void* cm) { return need(cm == c.combat), call(1, kCombat5a0), c.combat5a0; }
MSABI void* s_compFind(uint8_t* at, const void* cls) {
  need(at == c.actorObj + 0x58 && cls == c.base + 0xb1f0610);
  return c.comp;
}
MSABI float s_tip(uint8_t* p, uint64_t z) { return need(p == c.proc && uint32_t(z) == 0), call(1, kTip), c.tip; }
MSABI int32_t s_fidgetIndex(void* a, uint32_t anim, int32_t cur, uint32_t four) {
  need(a == c.actorObj && four == 4);
  return call(1, kFidgetIndex), val(1, anim), val(1, cur), c.fidgetIdx;
}
MSABI int32_t s_fidgetVariants(void* a, uint32_t anim, uint8_t* on, uint32_t eight) {
  need(a == c.actorObj && eight == 8);
  call(1, kFidgetVariants), val(1, anim);
  const int k = anim == c.varied ? 0 : 1;
  std::memcpy(on, c.on[k], 8);
  return c.nVariants[k];
}
MSABI void s_setPlaying(uint8_t* p, uint32_t anim) { need(p == c.proc), call(1, kSetPlaying), val(1, anim); }
MSABI void* s_timesA() { return call(1, kTimesA), c.timesA; }
MSABI void* s_timesB(void* o) { return need(o == c.owner), call(1, kTimesB), c.timesBOk ? c.timesB : nullptr; }
MSABI bool s_override(void* f, uint32_t bit) { return need(f == c.flags), call(1, kOverride), val(1, bit), c.override_; }

MSABI uint32_t s_graphTag(void* g, uint32_t h) {
  need(g == c.graph);
  call(1, kGraphTag), val(1, h);
  return h == 0x6341694 ? c.tagSpeed : c.tagStance;
}
MSABI void s_graphVar(void* g, uint32_t h, uint32_t v) { need(g == c.graph), call(1, kGraphVar), val(1, h), val(1, v); }
MSABI void s_graphInt(void* g, uint32_t h, uint32_t v) { need(g == c.graph), call(1, kGraphInt), val(1, h), val(1, v); }
MSABI void s_graphFloat(void* g, uint32_t h, float v) { need(g == c.graph), call(1, kGraphFloat), val(1, h), val(1, v); }
MSABI void s_rate(void* g, float v, uint32_t z) { need(g == c.graph && z == 0), call(1, kRate), val(1, v); }
MSABI void s_time(void* g, float v, uint32_t z) { need(g == c.graph && z == 0), call(1, kTime), val(1, v); }
MSABI void s_restart(void* g, uint32_t z) { need(g == c.graph && z == 0), call(1, kRestart); }
MSABI bool s_near(void* g, float t, uint32_t z) {
  need(g == c.graph && z == 0);
  return call(1, kNearEnd), val(1, t), c.near;
}
MSABI int32_t s_var158(uint8_t* at, uint32_t h) {
  need(at == c.graph + 0x158);
  return call(1, kVar158), val(1, h), c.var158;
}
MSABI void* s_handleGet(uint8_t* at, uint32_t* h, uint64_t) {
  need(at == c.graph + 0x70);
  *h = kCurH;
  return h;
}
MSABI void* s_registry(const void* reg, uint32_t h) { return need(reg == c.base + 0xba9da60), inst(h); }
MSABI void s_request(void* g, uint32_t* out, uint32_t anim, uint64_t r9, float f, uint64_t q) {
  need(g == c.graph && uint32_t(r9) == 0 && uint32_t(q) == 0);
  call(1, kRequest), val(1, anim), val(1, f);
  *out = c.reqH;
}
MSABI void s_instFlag(uint8_t* in, uint32_t h, uint8_t one) {
  need(in == c.reqInst && one == 1);
  call(1, kInstFlag), val(1, h);
}
MSABI void s_graphClip(void* g, uint32_t* out, uint32_t anim, uint64_t z) {
  need(g == c.graph && uint32_t(z) == 0);
  call(1, kGraphClip), val(1, anim);
  *out = kClipH;
}
MSABI uint32_t s_clipValid(uint8_t* in, uint64_t z) {
  need(in == c.clipInst && uint32_t(z) == 0);
  return call(1, kClipValid), c.clipValid ? 3u : 0u;
}
MSABI void s_clipAngle(uint8_t* in, float deg, uint32_t h) {
  need(in == c.clipInst && h == 0xb26c1350);
  call(1, kClipAngle), val(1, deg);
}
MSABI float s_range(void* a, uint8_t* in, uint32_t key) {
  need(a == c.actorObj && in == c.clipInst);
  call(1, kRange), val(1, key);
  return key == 0x3bff28c9 ? c.range[0] : key == 0x372bbe14 ? c.range[1] : c.range[2];
}
MSABI uint8_t* s_event(void* a, uint8_t* in, uint32_t key) {
  need(a == c.actorObj && in == c.clipInst);
  call(1, kEvent), val(1, key);
  return c.evOk ? c.ev : nullptr;
}
MSABI void s_evCtor(uint8_t* e) {
  call(1, kEvCtor);
  put64(e, c.evVt);
  e[0x138] = c.e138Ctor;
}
MSABI uint64_t s_zero() { return 0; }
MSABI void s_nop() {}
MSABI void s_evDecode(uint8_t* e, void*, uint64_t, uint64_t) { call(1, kEvDecode), e[0x138] = c.e138Dec; }
MSABI void s_release(void* g, uint32_t h) { need(g == c.graph), call(1, kRelease), val(1, h); }
MSABI bool s_noBlend(const void* o) { return need(o == c.base + 0xb26b150), call(1, kNoBlend), c.noBlend; }
MSABI bool s_ikOn(void* ik, uint32_t chain) { return need(ik == c.ik), call(1, kIkOn), val(1, chain), c.ikOn; }
MSABI void s_ikOff(void* ik, uint32_t chain, uint8_t z) { need(ik == c.ik && z == 0), call(1, kIkOff), val(1, chain); }
MSABI void s_ikSet(void* ik, uint32_t chain, uint8_t a, uint8_t b, uint8_t z, float f1, float f2, uint32_t loc) {
  need(ik == c.ik && a == 1 && b == 1 && z == 0 && f1 == 0.45f && f2 == 0.45f);
  call(1, kIkSet), val(1, chain), val(1, loc);
}
MSABI void s_pelvisOn(void* ik) { need(ik == c.ik), call(1, kPelvisOn); }
MSABI void s_pelvisOff(void* ik) { need(ik == c.ik), call(1, kPelvisOff); }
MSABI const uint8_t* s_fieldIndex(const uint8_t* def, uint32_t h) {
  need(def == c.msgDef + 0x10);
  const int i = fieldSlot(h);
  need(i >= 0);
  return c.fields[i].present ? &c.fieldIdx[i] : nullptr;
}
MSABI bool s_fieldRead(const uint8_t* m, uint8_t idx, void* dst, uint32_t size) {
  need(m == c.msg && idx < kNumFields && c.fields[idx].present);
  call(1, kRead), val(1, kFields[idx]), val(1, size);
  if (!c.fields[idx].readable) return false;
  std::memcpy(dst, c.fields[idx].bytes, size);
  return true;
}
MSABI void s_msgBase(uint8_t* p, const uint8_t* m, uint8_t snap) {
  need(p == c.proc && m == c.msg);
  call(1, kMsgBase), val(1, snap);
}
MSABI void s_lookClamp(void* a, float yaw, float pitch, float yawMax, float pitchMax, float* o1, float* o2) {
  need(a == c.actorObj && *o1 == 0.0f && *o2 == 0.0f);
  call(1, kLookClamp), val(1, yaw), val(1, pitch), val(1, yawMax), val(1, pitchMax);
  *o1 = c.clampOut[0], *o2 = c.clampOut[1];
}

// The processor's own virtuals: the same stubs for the original and the port.
void vf22(int who, float dt) { call(who, kVf22), val(who, dt); }
void vf23(int who, const Vec3& d) { call(who, kVf23), put_bytes(who, &d, 12); }
float vf24(int who, const Vec3& d) { return call(who, kVf24), put_bytes(who, &d, 12), c.v24; }
uint32_t vf25(int who, int32_t mode) { return call(who, kVf25), val(who, mode), c.v25[uint32_t(mode) < 4 ? mode : 4]; }
float vf26(int who, int32_t mode) { return call(who, kVf26), val(who, mode), c.v26; }
void vf27(int who, float start) {
  call(who, kVf27), val(who, start);
  if (c.v27mode != -9) put(c.proc + 0x110, c.v27mode);
}
void vf28(int who) { call(who, kVf28); }
void vf29(int who, float* a, float* b, float* cc, float* d) {
  call(who, kVf29), val(who, uint8_t((a != nullptr) | (b != nullptr) << 1 | (cc != nullptr) << 2 | (d != nullptr) << 3));
  const float* t = c.times[0];
  if (a) *a = t[0];
  if (b) *b = t[1];
  if (cc) *cc = t[2];
  if (d) *d = t[3];
}
MSABI void s_vf22(uint8_t* p, float dt) { need(p == c.proc), vf22(1, dt); }
MSABI void s_vf23(uint8_t* p, const Vec3* d) { need(p == c.proc), vf23(1, *d); }
MSABI float s_vf24(uint8_t* p, const Vec3* d) { return need(p == c.proc), vf24(1, *d); }
MSABI uint32_t s_vf25(uint8_t* p, int32_t mode) { return need(p == c.proc), vf25(1, mode); }
MSABI float s_vf26(uint8_t* p, int32_t mode) { return need(p == c.proc), vf26(1, mode); }
MSABI void s_vf27(uint8_t* p, float start) { need(p == c.proc), vf27(1, start); }
MSABI void s_vf28(uint8_t* p, const uint8_t* m) { need(p == c.proc && m == c.msg), vf28(1); }
MSABI void s_vf29(uint8_t* p, float* a, float* b, float* cc, float* d) { need(p == c.proc), vf29(1, a, b, cc, d); }
MSABI void s_vf30(uint8_t* p) { need(p == c.proc), call(1, kVf30); }
MSABI void s_vf32(uint8_t* p) { need(p == c.proc), call(1, kVf32); }

// ---- the port's env: the same calls and answers ----
struct Port final : IdleProcEnv {
  void InitProcessor() override { call(0, kInitProc), c.proc[0x20] ^= 0x5a; }
  void SetProcFlags(uint32_t f) override { call(0, kProcFlags), val(0, f); }
  void SubscribeEvent() override {
    call(0, kSubscribe), val(0, get<uint64_t>(c.base + 0xba46078)), val(0, 0x10101u);
  }
  void BaseOnEnter() override { call(0, kBaseEnter); }
  void BaseOnExit() override { call(0, kBaseExit); }
  void IsClass() override { call(0, kIsClass); }
  void Hook320(bool enter) override {
    if (cacheAt(0x320)) call(0, kHook), val(0, uint8_t(enter));
  }
  Vec3 DataFacing(const IdleData&) override { return call(0, kDataFacing), c.facing; }
  bool IsFidgetClip(uint32_t anim) override { return call(0, kFidgetClip), val(0, anim), c.fidgetClip; }
  uint32_t Random() override { return random(0); }
  uint32_t GlobalTag(int32_t i) override { return c.tags[i]; }
  void TraversalEvent(uint32_t h) override { call(0, kTravEvent), val(0, h); }
  uint32_t CombatHandle() override {
    call(0, kCombatHandle);
    if (!c.combatHandleOk) return 0;
    return uint32_t(get<uint16_t>(c.chandle + 8) & 0x7ff) << 20 | (get<uint32_t>(c.chandle + 0xc) & 0xfffff);
  }
  void Lock60Set() override {
    if (cacheAt(0x60)) call(0, kLock60Set), val(0, 1u), val(0, 3u);
  }
  bool Lock60Has(uint32_t bit) override {
    if (!cacheAt(0x60)) return false;
    return call(0, kLock60Has), val(0, bit), c.lock60Has;
  }
  void CameraTag(uint32_t h) override {
    if (uint8_t* o = cacheAt(0x98)) put(o + 0x6c, h);
  }
  void Clear2d8() override {
    if (uint8_t* o = cacheAt(0x2d8)) put(o + 0x240, -1);
  }
  void MoverLimits(float a, float b, float d) override { call(0, kMoverLimits), val(0, a), val(0, b), val(0, d); }
  void MoverFlags(bool set) override {
    uint8_t* m = cacheAt(0xf8);
    if (set)
      put(m + 0x77c, get<uint32_t>(m + 0x77c) | 0xa0);
    else if (m)
      put(m + 0x77c, get<uint32_t>(m + 0x77c) & ~0xa0u);
  }
  void MoverHold() override {
    uint8_t* m = cacheAt(0xf8);
    if (m && !m[0x150]) call(0, kMoverHold);
  }
  bool Busy2b8() override { return call(0, kBusy), c.busy; }
  bool Global9937b60() override { return call(0, kGlobal), c.global; }
  bool CombatBusy() override { return call(0, kCombatBusy), c.combatBusy; }
  bool CombatCombo() override {
    call(0, kCombo1), call(0, kCombo2);
    if (c.combo2 != 0x50bca16a) return false;
    return call(0, kCombo3), !c.combo3;
  }
  void CombatPlayed() override { call(0, kCombatPlayed); }
  bool CombatAltFidget(uint32_t* anim) override {
    if (!cacheAt(0xd0)) return false;
    call(0, kAltFidget);
    if (!c.altOk) return false;
    *anim = get<uint32_t>(c.alt48 + 0x21c);
    return true;
  }
  bool Combat115b5a0() override { return call(0, kCombat5a0), c.combat5a0; }
  int32_t TraversalF50() override { return get<int32_t>(c.comp + 0x50); }
  void CombatMode(int32_t mode) override {
    put(c.combat + 0x878, mode);
    put(c.combat + 0x880, get<uint32_t>(c.base + 0xc10e708));
  }
  float TimeInPhase() override { return call(0, kTip), c.tip; }
  int32_t FidgetIndex(uint32_t anim, int32_t cur) override {
    return call(0, kFidgetIndex), val(0, anim), val(0, cur), c.fidgetIdx;
  }
  int32_t FidgetVariants(uint32_t anim, uint8_t* on) override {
    call(0, kFidgetVariants), val(0, anim);
    const int k = anim == c.varied ? 0 : 1;
    std::memcpy(on, c.on[k], 8);
    return c.nVariants[k];
  }
  void SetPlaying(uint32_t anim) override { call(0, kSetPlaying), val(0, anim); }
  bool AnimOverride() override {
    if (!cacheAt(0xa8)) return false;
    return call(0, kOverride), val(0, 0x80000000u), c.override_;
  }
  const uint8_t* IdleTimesBlock() override {
    call(0, kTimesA), call(0, kTimesB);
    return c.timesBOk && c.timesB[0x38] ? c.timesB + 0x40 : c.timesA + 8;
  }

  bool HasGraph() override { return cacheAt(0x50); }
  uint32_t GraphTag(uint32_t h) override {
    call(0, kGraphTag), val(0, h);
    return h == 0x6341694 ? c.tagSpeed : c.tagStance;
  }
  void SetGraphVar(uint32_t h, uint32_t v) override { call(0, kGraphVar), val(0, h), val(0, v); }
  void SetGraphInt(uint32_t h, uint32_t v) override { call(0, kGraphInt), val(0, h), val(0, v); }
  void SetGraphFloat(uint32_t h, float v) override { call(0, kGraphFloat), val(0, h), val(0, v); }
  void SetGraphRate(float v) override { call(0, kRate), val(0, v); }
  void SetGraphTime(float v) override { call(0, kTime), val(0, v); }
  void GraphRestart() override { call(0, kRestart); }
  bool GraphA0() override { return c.graph[0xa0] & 1; }
  bool GraphA8() override { return c.graph[0xa8] & 1; }
  bool GraphNearEnd() override {
    if (!cacheAt(0x50)) return false;
    return call(0, kNearEnd), val(0, 0.1f), c.near;
  }
  int32_t GraphVar158(uint32_t h) override { return call(0, kVar158), val(0, h), c.var158; }
  void Graph74(uint32_t keep, uint32_t set) override { put(c.graph + 0x74, (get<uint32_t>(c.graph + 0x74) & keep) | set); }
  uint32_t Layer0Class() override { return c.curOk ? get<uint32_t>(c.curInst) : 0; }
  bool Layer0Range(float r[4]) override {
    if (!c.curOk) return false;
    std::memcpy(r, c.curInst + 0x3d0, 16);
    return true;
  }
  uint32_t Request(uint32_t anim, float blend) override { return call(0, kRequest), val(0, anim), val(0, blend), c.reqH; }
  bool Instance(uint32_t h) override { return inst(h); }
  void InstFlag(uint32_t, uint32_t h) override { call(0, kInstFlag), val(0, h); }
  uint32_t GraphClip(uint32_t anim) override { return call(0, kGraphClip), val(0, anim), kClipH; }
  bool ClipValid(uint32_t h) override {
    if (!inst(h)) return false;
    return call(0, kClipValid), c.clipValid;
  }
  void ClipAngle(uint32_t, float deg) override { call(0, kClipAngle), val(0, deg); }
  float ClipRange(uint32_t, uint32_t key) override {
    call(0, kRange), val(0, key);
    return key == 0x3bff28c9 ? c.range[0] : key == 0x372bbe14 ? c.range[1] : c.range[2];
  }
  bool ClipEvent(uint32_t, uint32_t key, uint32_t* start, uint8_t* e138) override {
    call(0, kEvent), val(0, key);
    if (!c.evOk) return false;
    call(0, kEvCtor);
    *e138 = c.e138Ctor;
    if (c.ev[0] & 1) call(0, kEvDecode), *e138 = c.e138Dec;
    *start = get<uint32_t>(c.ev + 8);
    return true;
  }
  void ReleaseClip(uint32_t h) override { call(0, kRelease), val(0, h); }
  bool NoBlend() override { return call(0, kNoBlend), c.noBlend; }

  bool HasIk() override { return cacheAt(0x318); }
  bool IkChainOn(uint32_t chain) override { return call(0, kIkOn), val(0, chain), c.ikOn; }
  void IkChainOff(uint32_t chain) override { call(0, kIkOff), val(0, chain); }
  void IkChainSet(uint32_t chain, uint32_t loc) override { call(0, kIkSet), val(0, chain), val(0, loc); }
  void IkPelvis(bool on) override { call(0, on ? kPelvisOn : kPelvisOff); }
  const state::MoverStandard& Mover() override { return *reinterpret_cast<const state::MoverStandard*>(c.mover); }

  bool MessageField(uint32_t h, void* dst, uint32_t size) override { return readField(0, h, dst, size); }
  void MessageBase(uint8_t snap) override { call(0, kMsgBase), val(0, snap); }
  void LookClamp(float yaw, float pitch, float yawMax, float pitchMax, float* o1, float* o2) override {
    need(*o1 == 0.0f && *o2 == 0.0f);
    call(0, kLookClamp), val(0, yaw), val(0, pitch), val(0, yawMax), val(0, pitchMax);
    *o1 = c.clampOut[0], *o2 = c.clampOut[1];
  }
  const Mat4* ActorMatrix() override { return get<const Mat4*>(c.actorObj); }

  float Vf24(const Vec3& d) override { return vf24(0, d); }
  uint32_t Vf25(int32_t mode) override { return vf25(0, mode); }
  float Vf26(int32_t mode) override { return vf26(0, mode); }
  void Vf27(float start) override { vf27(0, start); }
  void Vf28() override { vf28(0); }
  void Vf29(float* a, float* b, float* cc, float* d) override { vf29(0, a, b, cc, d); }
  void Vf30() override { call(0, kVf30); }
  void Vf32() override { call(0, kVf32); }
  void Vf22(float dt) override { vf22(0, dt); }
  void Vf23(const Vec3& d) override { vf23(0, d); }
};

// f: the function under test; the pointers it reads unchecked always exist.
void randomize(Rng& r, int f) {
  for (auto& b : c.proc) b = uint8_t(r.next());
  put64(c.proc, c.procVt);
  put64(c.proc + 0x10, c.actorObj);
  put64(c.proc + 0xf0, c.cache);
  put<int32_t>(c.proc + 0x110, r.chance(80) ? int32_t(r.next() % 4) : int32_t(r.next() % 7) - 1);
  put(c.proc + 0x114, val(r, -0.1f, 1.0f));
  put(c.proc + 0x118, val(r, -0.1f, 1.0f));
  put(c.proc + 0x120, val(r, -1.0f, 2.0f));
  for (int o = 0x12c; o < 0x144; o += 4) put(c.proc + o, val(r, -3.0f, 3.0f));
  put<int32_t>(c.proc + 0x148, r.chance(40) ? -1 : int32_t(r.next() % 8));
  if (r.chance(30)) put<int32_t>(c.proc + 0x14c, -1);
  for (int o = 0x150; o < 0x16d; ++o)
    if (o < 0x151 || o >= 0x160) c.proc[o] = r.chance(50) ? 0 : r.chance(80) ? 1 : uint8_t(r.next());
  const uint32_t tagPool[] = {0xdbbbceaf, 0x248b72be, uint32_t(r.next()), uint32_t(r.next())};
  put(c.proc + 0x154, tagPool[r.next() % 4]);
  put(c.proc + 0x158, r.chance(40) ? get<uint32_t>(c.proc + 0x154) : tagPool[r.next() % 4]);
  const uint32_t anims[] = {0xcfaf971b, 0x1912c2ca, 0xecb475a5, 0x155b3cff, uint32_t(r.next())};
  put(c.proc + 0x144, anims[r.next() % 5]);
  put(c.proc + 0x15c, r.chance(40) ? get<uint32_t>(c.proc + 0x144) : anims[r.next() % 5]);
  for (int i = 0; i < 4; ++i) c.v25[i] = r.chance(30) ? get<uint32_t>(c.proc + 0x144) : anims[r.next() % 5];
  c.v25[4] = anims[r.next() % 5];
  if (r.chance(10)) c.v25[r.next() % 5] = 0;
  if (r.chance(30)) c.v25[r.next() % 4] = get<uint32_t>(c.proc + 0x15c);

  for (auto& b : c.data) b = uint8_t(r.next());
  c.data[0x33] = r.chance(40) ? 0xff : uint8_t(r.next() % 0x20);
  put(c.data + 0x2f, anims[r.next() % 5]);
  for (int i = 0; i < 3; ++i) put(c.data + 0x23 + 4 * i, val(r, -1, 1));
  c.facing = {val(r, -1, 1), val(r, -1, 1), val(r, -1, 1)};

  put64(c.cache + 0x50, (f != 2 && f != 7 && f != 16) || r.chance(80) ? c.graph : nullptr);
  put64(c.cache + 0x60, r.chance(80) ? c.lock60 : nullptr);
  put64(c.cache + 0x80, c.owner);
  put64(c.cache + 0x98, r.chance(80) ? c.cam : nullptr);
  put64(c.cache + 0xa8, r.chance(80) ? c.flags : nullptr);
  put64(c.cache + 0xd0, f != 16 || r.chance(80) ? c.combat : nullptr);
  put64(c.cache + 0xf8, (f != 2 && f != 4 && f != 6 && f != 17) || r.chance(80) ? c.mover : nullptr);
  put64(c.cache + 0x1f0, c.o1f0);
  put64(c.cache + 0x2b8, c.o2b8);
  put64(c.cache + 0x2d8, r.chance(70) ? c.o2d8 : nullptr);
  put64(c.cache + 0x318, r.chance(85) ? c.ik : nullptr);
  put64(c.cache + 0x320, r.chance(50) ? c.hook : nullptr);
  for (auto& b : c.graph) b = uint8_t(r.next());
  for (auto& b : c.combat) b = uint8_t(r.next());
  put64(c.combat, c.combatVt);
  for (auto& b : c.chandle) b = uint8_t(r.next());
  put64(c.alt + 0x48, c.alt48);
  put(c.alt48 + 0x21c, r.chance(30) ? c.v25[2] : anims[r.next() % 5]);
  put<int32_t>(c.comp + 0x50, r.chance(50) ? 0 : 1);
  for (auto& b : c.mover) b = uint8_t(r.next());
  c.mover[0x150] = r.chance(70) ? 0 : 1;
  for (int o : {0x2d4, 0x2e0, 0x304, 0x3c4}) {
    const float s = r.chance(50) ? 0.001f : 1.0f;
    for (int i = 0; i < 3; ++i) put(c.mover + o + 4 * i, r.chance(5) ? ext(r) : r.uni(-s, s));
  }
  put(c.mover + 0x44c, r.chance(10) ? ext(r) : r.uni(0.0f, 0.05f));
  for (auto& b : c.curInst) b = uint8_t(r.next());
  put(c.curInst, r.chance(40) ? c.v25[0] : anims[r.next() % 5]);
  for (int i = 0; i < 4; ++i) put(c.curInst + 0x3d0 + 4 * i, val(r, -1, 1));
  for (int i = 0; i < 16; ++i) put(c.xform + 4 * i, r.chance(15) ? ext(r) : r.uni(-1, 1));
  put64(c.actorObj, r.chance(90) ? c.xform : nullptr);
  put<uint16_t>(c.actorObj + 0x88, 0);
  for (auto& t : c.tags) t = uint32_t(r.next());
  for (auto& b : c.timesA) b = uint8_t(r.next());
  for (auto& b : c.timesB) b = uint8_t(r.next());
  c.timesB[0x38] = r.chance(50) ? 0 : 1;
  for (int k = 0; k < 2; ++k)
    for (int i = 0; i < 4; ++i) c.times[k][i] = val(r, 0, 5);
  std::memcpy(c.timesA + 0x10, c.times[0], 16);
  std::memcpy(c.timesB + 0x48, c.times[1], 16);
  c.timesBOk = r.chance(60);
  c.ev[0] = r.chance(50) ? 1 : 0;
  put<uint32_t>(c.ev + 8, uint32_t(r.next()));

  for (int i = 0; i < kNumFields; ++i) {
    Field& f = c.fields[i];
    f.present = r.chance(60), f.readable = r.chance(85);
    for (auto& b : f.bytes) b = uint8_t(r.next());
    c.fieldIdx[i] = uint8_t(i);
  }
  c.fields[0].bytes[0] = r.chance(70) ? 1 : uint8_t(r.next());
  for (int i : {1, 2, 3})
    for (int k = 0; k < 3; ++k) put(c.fields[i].bytes + 4 * k, val(r, -1, 1));
  put(c.fields[5].bytes, val(r, -4, 4));
  put(c.fields[6].bytes, val(r, -4, 4));
  put(c.fields[7].bytes, r.chance(30) ? get<uint32_t>(c.proc + 0x154) : tagPool[r.next() % 4]);

  for (auto& x : c.random) x = uint32_t(r.next());
  c.nRandom = 0;
  c.fidgetClip = r.chance(60), c.combatHandleOk = r.chance(70), c.lock60Has = r.chance(20), c.busy = r.chance(20);
  c.global = r.chance(15), c.combatBusy = r.chance(30), c.combo2 = r.chance(50) ? 0x50bca16a : uint32_t(r.next());
  c.combo3 = r.chance(40), c.altOk = r.chance(60), c.combat5a0 = r.chance(30), c.override_ = r.chance(10);
  c.near = r.chance(30), c.curOk = r.chance(85), c.clipOk = r.chance(85), c.clipValid = r.chance(85);
  c.evOk = r.chance(50), c.noBlend = r.chance(20), c.ikOn = r.chance(50);
  c.reqInstOk = r.chance(80);
  c.reqH = r.chance(20) ? 0 : r.chance(20) ? uint32_t(-int32_t(r.next() % 1000) - 1) : uint32_t(r.next() % 50000) + 1;
  if (c.reqH == kCurH || c.reqH == kClipH) c.reqH = 1;
  c.varied = c.v25[2];
  c.altAnim = get<uint32_t>(c.alt48 + 0x21c);
  c.tagSpeed = tagPool[r.next() % 4];
  c.tagStance = r.chance(30) ? 0x56cd1468 : uint32_t(r.next());
  c.fidgetIdx = r.chance(30) ? -1 : int32_t(r.next() % 8);
  c.var158 = r.chance(50) ? 0x93ecf2a : int32_t(r.next());
  c.v27mode = r.chance(50) ? -9 : int32_t(r.next() % 4);
  for (int k = 0; k < 2; ++k) {
    int n = 0;
    for (auto& b : c.on[k]) n += (b = r.chance(50) ? 0 : r.chance(80) ? 1 : uint8_t(r.next())) != 0;
    c.nVariants[k] = r.chance(80) ? n : int32_t(r.next() % 10) - 1;
  }
  c.e138Ctor = r.chance(50) ? 0 : uint8_t(r.next()), c.e138Dec = r.chance(50) ? 0 : uint8_t(r.next());
  c.tip = val(r, -1, 2), c.v24 = val(r, -180, 180), c.v26 = r.chance(50) ? 0.0f : val(r, -1, 2);
  for (int i = 0; i < 3; ++i) c.range[i] = r.chance(30) ? -1.0f : val(r, -1, 2);
  c.clampOut[0] = val(r, -2, 2), c.clampOut[1] = val(r, -2, 2);
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 100000;
  ts::Checker k{"state_idle_oracle"};
  Rng r(1);
  c.base = reinterpret_cast<const uint8_t*>(o.exe.base);

  const std::pair<uint32_t, const void*> patches[] = {
      {0x119deb0, (const void*)&s_initProc},     {0x119e120, (const void*)&s_procFlags},
      {0x29b9ef0, (const void*)&s_subscribe},    {0x3673ab0, (const void*)&s_baseEnter},
      {0x3674a80, (const void*)&s_baseExit},     {0x3673f60, (const void*)&s_isClass},
      {0xb9fd60, (const void*)&s_hookEnter},     {0xb9fd10, (const void*)&s_hookExit},
      {0x3674d60, (const void*)&s_dataFacing},   {0x3258070, (const void*)&s_fidgetClip},
      {0x307ec20, (const void*)&s_random},       {0xfbb0a0, (const void*)&s_travEvent},
      {0x3747230, (const void*)&s_combatHandle}, {0x3514e50, (const void*)&s_moverLimits},
      {0x3514aa0, (const void*)&s_moverHold},    {0x1091290, (const void*)&s_busy},
      {0xa8e4d0, (const void*)&s_global},        {0x3747310, (const void*)&s_combo1},
      {0x115bfa0, (const void*)&s_combo2},       {0x37473e0, (const void*)&s_combo3},
      {0x115c120, (const void*)&s_altFidget},    {0x115b5a0, (const void*)&s_combat5a0},
      {0x29bea20, (const void*)&s_compFind},     {0x3673d20, (const void*)&s_tip},
      {0x3257a40, (const void*)&s_fidgetIndex},  {0x32574a0, (const void*)&s_fidgetVariants},
      {0x119e380, (const void*)&s_setPlaying},   {0x107db20, (const void*)&s_timesA},
      {0x107d9d0, (const void*)&s_timesB},       {0x28cc260, (const void*)&s_graphTag},
      {0x28ce990, (const void*)&s_graphVar},     {0x28ceaf0, (const void*)&s_graphInt},
      {0x28cebc0, (const void*)&s_graphFloat},   {0x28ce590, (const void*)&s_rate},
      {0x28ce770, (const void*)&s_time},         {0x28cb150, (const void*)&s_restart},
      {0x28cb900, (const void*)&s_near},         {0x28f3ac0, (const void*)&s_var158},
      {0x28d2480, (const void*)&s_handleGet},    {0x28b6720, (const void*)&s_registry},
      {0x28c7080, (const void*)&s_request},      {0x28daca0, (const void*)&s_instFlag},
      {0x28ce180, (const void*)&s_graphClip},    {0x28d7b40, (const void*)&s_clipValid},
      {0x28db050, (const void*)&s_clipAngle},    {0x3257000, (const void*)&s_range},
      {0x3256dd0, (const void*)&s_event},        {0x20dd4e0, (const void*)&s_evCtor},
      {0x309fe10, (const void*)&s_nop},          {0x30a38f0, (const void*)&s_evDecode},
      {0x20eccf0, (const void*)&s_nop},          {0x20df470, (const void*)&s_nop},
      {0x28cc150, (const void*)&s_release},      {0x14cea00, (const void*)&s_noBlend},
      {0x325eb20, (const void*)&s_ikOn},         {0x325e720, (const void*)&s_ikOff},
      {0x325e780, (const void*)&s_ikSet},        {0x3260850, (const void*)&s_pelvisOn},
      {0x32607f0, (const void*)&s_pelvisOff},    {0x3093b20, (const void*)&s_fieldIndex},
      {0x35051c0, (const void*)&s_fieldRead},    {0x3674ba0, (const void*)&s_msgBase},
      {0x1459690, (const void*)&s_lookClamp},
  };
  for (auto [rva, fn] : patches) o.exe.patch_jump(rva, fn);
  const std::pair<uint32_t, const void*> self[] = {
      {0xb0, (const void*)&s_vf22}, {0xb8, (const void*)&s_vf23}, {0xc0, (const void*)&s_vf24},
      {0xc8, (const void*)&s_vf25}, {0xd0, (const void*)&s_vf26}, {0xd8, (const void*)&s_vf27},
      {0xe0, (const void*)&s_vf28}, {0xe8, (const void*)&s_vf29}, {0xf0, (const void*)&s_vf30},
      {0x100, (const void*)&s_vf32},
  };
  for (auto [off, fn] : self) c.procVt[off / 8] = fn;
  c.lockVt[0x58 / 8] = (const void*)&s_lock60Set;
  c.lockVt[0x70 / 8] = (const void*)&s_lock60Has;
  c.flagsVt[0x60 / 8] = (const void*)&s_override;
  c.combatVt[0x1b0 / 8] = (const void*)&s_combatBusy;
  c.combatVt[0xc8 / 8] = (const void*)&s_combatPlayed;
  c.evVt[0x50 / 8] = (const void*)&s_nop;
  c.evVt[0x48 / 8] = (const void*)&s_zero;
  c.evVt[0x38 / 8] = (const void*)&s_zero;
  put64(c.lock60, c.lockVt);
  put64(c.flags, c.flagsVt);
  put64(c.msg, c.msgDef);
  put64(c.enumMgr + 0x20, c.tags);
  o.exe.ref<void*>(0x9e9ba70) = c.enumMgr;
  // The startup initialiser completing the identity at 0xa019980.
  o.exe.ref<Mat4>(0xa019980) = Mat4{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
  const IdleGlobals g{o.exe.ref<float>(0x99c191c), o.exe.ref<float>(0x99c1918)};

  using P = uint8_t*;
  auto o_reset = o.fn<MSABI void (*)(P)>(0x1360230);
  auto o_enter = o.fn<MSABI void (*)(P, P)>(0x1360320);
  auto o_exit = o.fn<MSABI void (*)(P)>(0x1360860);
  auto o_msg = o.fn<MSABI void (*)(P, P)>(0x13606e0);
  auto o_update = o.fn<MSABI void (*)(P, float)>(0x1360910);
  auto o_legik = o.fn<MSABI void (*)(P)>(0x1360a70);
  auto o_vf22 = o.fn<MSABI void (*)(P, float)>(0x1360d40);
  auto o_vf23 = o.fn<MSABI void (*)(P, const Vec3*)>(0x1360da0);
  auto o_vf24 = o.fn<MSABI float (*)(P, const Vec3*)>(0x1360de0);
  auto o_vf25 = o.fn<MSABI uint32_t (*)(P, int32_t)>(0x1360fb0);
  auto o_vf26 = o.fn<MSABI float (*)(P, int32_t)>(0x1361050);
  auto o_play = o.fn<MSABI void (*)(P, float)>(0x1361070);
  auto o_look = o.fn<MSABI void (*)(P, P)>(0x13615e0);
  auto o_times = o.fn<MSABI void (*)(P, float*, float*, float*, float*)>(0x13618f0);
  auto o_cmode = o.fn<MSABI void (*)(P)>(0x1361950);
  auto o_turn = o.fn<MSABI bool (*)(P, const Vec3*)>(0x1361fd0);
  auto o_pick = o.fn<MSABI bool (*)(P)>(0x13620d0);
  auto o_tick = o.fn<MSABI void (*)(P, float)>(0x13624b0);
  auto o_event = o.fn<MSABI void (*)(P, P)>(0x1361df0);
  static Port port;
  const char* names[] = {"vf10", "vf11", "vf13", "vf15", "vf20", "vf21", "vf22", "vf23", "vf24", "vf25",
                         "vf26", "vf27", "vf28", "vf29", "vf31", "turn", "pick", "tick", "event"};
  constexpr int kFns = sizeof names / sizeof names[0];
  int n_mode2 = 0, n_turn = 0;
  for (int i = 0; i < n; ++i) {
    for (int f = 0; f < kFns; ++f) {
      randomize(r, f);
      const float dt = r.chance(10) ? ext(r) : r.uni(0.0f, 0.1f);
      const Vec3 dir{val(r, -1, 1), val(r, -1, 1), val(r, -1, 1)};
      const int32_t mode = r.chance(90) ? int32_t(r.next() % 4) : int32_t(r.next());
      const uint8_t mask = uint8_t(r.next() & 15);
      float tw[4] = {}, tg[4] = {};
      auto ptr = [&](float* t, int b) { return mask >> b & 1 ? t + b : nullptr; };
      uint8_t ev[0x140];
      ev[0x138] = r.chance(50) ? 0 : uint8_t(r.next());
      alignas(16) uint8_t p0[sizeof c.proc], cb0[sizeof c.combat], g0[sizeof c.graph], m0[sizeof c.mover];
      std::memcpy(p0, c.proc, sizeof p0);
      std::memcpy(cb0, c.combat, sizeof cb0);
      std::memcpy(g0, c.graph, sizeof g0);
      std::memcpy(m0, c.mover, sizeof m0);
      for (auto& l : c.log) l.clear();
      c.nRandom = 0;
      uint32_t want = 0, got = 0;
      switch (f) {
        case 0: o_reset(c.proc); break;
        case 1: o_enter(c.proc, c.data); break;
        case 2: o_exit(c.proc); break;
        case 3: o_msg(c.proc, c.msg); break;
        case 4: o_update(c.proc, dt); break;
        case 5: o_legik(c.proc); break;
        case 6: o_vf22(c.proc, dt); break;
        case 7: o_vf23(c.proc, &dir); break;
        case 8: want = std::bit_cast<uint32_t>(o_vf24(c.proc, &dir)); break;
        case 9: want = o_vf25(c.proc, mode); break;
        case 10: want = std::bit_cast<uint32_t>(o_vf26(c.proc, mode)); break;
        case 11: o_play(c.proc, dt * 10.0f - 0.2f); break;
        case 12: o_look(c.proc, c.msg); break;
        case 13: o_times(c.proc, ptr(tw, 0), ptr(tw, 1), ptr(tw, 2), ptr(tw, 3)); break;
        case 14: o_cmode(c.proc); break;
        case 15: want = o_turn(c.proc, &dir); break;
        case 16: want = o_pick(c.proc); break;
        case 17: o_tick(c.proc, dt); break;
        case 18: o_event(c.proc, ev); break;
      }
      alignas(16) uint8_t pW[sizeof c.proc], cbW[sizeof c.combat], gW[sizeof c.graph], mW[sizeof c.mover];
      std::memcpy(pW, c.proc, sizeof pW);
      std::memcpy(cbW, c.combat, sizeof cbW);
      std::memcpy(gW, c.graph, sizeof gW);
      std::memcpy(mW, c.mover, sizeof mW);
      std::memcpy(c.proc, p0, sizeof p0);
      std::memcpy(c.combat, cb0, sizeof cb0);
      std::memcpy(c.graph, g0, sizeof g0);
      std::memcpy(c.mover, m0, sizeof m0);
      c.nRandom = 0;
      auto& p = *reinterpret_cast<IdleProc*>(c.proc);
      const auto& data = *reinterpret_cast<const IdleData*>(c.data);
      switch (f) {
        case 0: IdleProcReset(p, g, port); break;
        case 1: IdleProcOnEnter(p, data, port); break;
        case 2: IdleProcOnExit(port); break;
        case 3: IdleProcMessage(p, port); break;
        case 4: IdleProcUpdate(p, dt, port); break;
        case 5: IdleProcLegIk(p, port); break;
        case 6: IdleProcVf22(p, dt, port); break;
        case 7: IdleProcVf23(dir, port); break;
        case 8: got = std::bit_cast<uint32_t>(IdleProcFacingAngle(dir, port)); break;
        case 9: got = IdleProcAnim(p, mode, port); break;
        case 10: got = std::bit_cast<uint32_t>(IdleProcBlend(p)); break;
        case 11: IdleProcPlay(p, dt * 10.0f - 0.2f, port); break;
        case 12: IdleProcLook(p, port); break;
        case 13: IdleProcTimes(ptr(tg, 0), ptr(tg, 1), ptr(tg, 2), ptr(tg, 3), port); break;
        case 14: IdleProcCombatMode(p, port); break;
        case 15: got = IdleProcTurn(p, dir, port); break;
        case 16: got = IdleProcPickFidget(p, port); break;
        case 17: IdleProcTick(p, dt, port); break;
        case 18: IdleEvent(p, ev[0x138]); break;
      }
      char what[64];
      std::snprintf(what, sizeof what, "%s result", names[f]);
      k.eq_u32(got, want, what, i);
      std::snprintf(what, sizeof what, "%s calls", names[f]);
      k.eq_bytes(c.log[0], c.log[1], what, i);
      std::snprintf(what, sizeof what, "%s processor", names[f]);
      k.eq_bytes({c.proc, sizeof c.proc}, {pW, sizeof pW}, what, i);
      std::snprintf(what, sizeof what, "%s combat", names[f]);
      k.eq_bytes({c.combat, sizeof c.combat}, {cbW, sizeof cbW}, what, i);
      std::snprintf(what, sizeof what, "%s graph", names[f]);
      k.eq_bytes({c.graph, sizeof c.graph}, {gW, sizeof gW}, what, i);
      std::snprintf(what, sizeof what, "%s mover", names[f]);
      k.eq_bytes({c.mover, sizeof c.mover}, {mW, sizeof mW}, what, i);
      std::snprintf(what, sizeof what, "%s times", names[f]);
      k.eq_bytes({reinterpret_cast<uint8_t*>(tg), sizeof tg}, {reinterpret_cast<uint8_t*>(tw), sizeof tw}, what, i);
      if (f == 17) n_mode2 += get<int32_t>(pW + 0x110) == 2;
      if (f == 15) n_turn += want;
    }
  }
  std::fprintf(stderr,
               "%d cases, tick to fidget %d, turns %d; original's calls: %d requests, %d fidget variants, %d clip "
               "events, %d decodes, %d IK sets, %d pelvis on, %d look clamps, %d message bases\n",
               n, n_mode2, n_turn, c.cnt[kRequest], c.cnt[kFidgetVariants], c.cnt[kEvent], c.cnt[kEvDecode],
               c.cnt[kIkSet], c.cnt[kPelvisOn], c.cnt[kLookClamp], c.cnt[kMsgBase]);
  return k.report();
}
