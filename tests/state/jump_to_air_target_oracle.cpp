// Oracle test of HeroStateJumpToAirTarget (port/state/jump_to_air_target.cpp) against Spider-Man2.exe: the driver's
// target point 0x1242c70, arc 0x1242340, re-aim 0x1242b00, OnEnter 0x12418d0, CheckTransitions 0x1241d10, OnExit 0x1241cd0 and update 0x1242560, the
// processor's OnEnter 0x1241480, OnExit 0x1241580 and message 0x1241650, and TM +0x138 0x1107fd0. The engine's callees
// are logging stubs whose answers change with every call (a port that asks in another order or another number of
// times reads other values); 0x1456b20, 0x12417a0 with its base constructors, the sqrt and the arithmetic run in the
// exe. Compares the driver / processor bytes, the action message, the request and the order of the calls.
// Usage: state_jump_to_air_target_oracle [cases] [seed]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/state_jump_to_air_target.h"
#include "oracle.h"
#include "recording.h"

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

enum : uint32_t {
  kResolve = 1, kTargetPos, kFlag8, kFind, kPlatform, kPos, kTime, kField, kSend, kBaseEnter, kTag, kClip, kLookup, kRange,
  kWindow, kRelease, kCamId, kConfig, kFb8, kCam, kEvent, kD8, kLock, kWin, kFall, kLand, kBaseExit, kUnlock, kStateEnter,
  kRequest, kMacroSet, kMacroClear, kEnterEvent, kDeactivate, kIsA, kCommRelease, kMsgFind, kMsgRead, kRate, kCommAdd,
  kArrival, kBaseMsg, kPressed, kPicked, kPickedResolve, kStateRequest, kConsume, kOwner,
};

struct Ctx {
  alignas(16) uint8_t drv[0x1a8] = {}, proc[0x118] = {}, cache[0x300] = {}, actor[0x100] = {}, graph[0x600] = {},
                      mover[0x800] = {}, cam[0x100] = {}, c108[0x100] = {}, c178[0x40] = {}, lock[0x10] = {}, tag[0x40] = {},
                      tgt[0x100] = {}, comm[0x80] = {}, plat[0x10] = {}, clip[0x410] = {}, cfg[0x40] = {}, event[0x200] = {},
                      tm[0x800] = {}, tm50[0xe40] = {}, macro[0x10] = {}, msg[0x40] = {}, msgDef[0x40] = {}, rec[0x400] = {},
                      c658[0x200] = {};
  alignas(16) Mat4 xf{};
  alignas(16) float tgtXf[0x14] = {};
  const void* tmVt[0x40] = {};
  const void* tm50Vt[0x20] = {};
  const void* macroVt[0x20] = {};
  // the scenario
  bool resolves = true, flag8 = false, hasComm = false, hasPlat = false, hasClip = true, clipWindow = true, winTakes = false,
       fallTakes = false, landTakes = false, nextNull = false, nextMeleeAir = false, hasRate = true, readRate = true,
       hasTime = true, readTime = true, commAdds = true, pressed = false, picked = true, pickedResolves = true,
       stateTakes = true;
  Vec3 pos{}, tpos{}, platOut{};
  float gtime[2] = {}, range[2] = {}, rate = 0, time = 0;
  uint8_t windowFill = 0;
  uint32_t handle = 0;
  int nPos = 0, nTpos = 0, nTime = 0;
  std::vector<uint32_t> log;
  bool port = false;  // the port's env is running: the shared answer functions are used by both sides
  JumpToAirTargetAction sent{};
  JumpToAirTargetRequest request{};

  void reset() { nPos = nTpos = nTime = 0, log.clear(); }
  Vec3 position() { const float e = float(nPos++) * 0.03125f; return {pos.x + e, pos.y - e, pos.z + 2 * e}; }
  Vec3 targetPos() { const float e = float(nTpos++) * 0.0625f; return {tpos.x - e, tpos.y + e, tpos.z + e}; }
  float graphTime() { return gtime[nTime++ & 1]; }
} c;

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
uint32_t bits(float f) { return get<uint32_t>(reinterpret_cast<const uint8_t*>(&f)); }
void L(uint32_t a) { c.log.push_back(a); }
void LV(const Vec3& v) { L(bits(v.x)), L(bits(v.y)), L(bits(v.z)); }

alignas(16) Vec3 g_ret[8];
int g_retAt = 0;
Vec3* ret(const Vec3& v) {
  Vec3* p = &g_ret[g_retAt++ & 7];
  *p = v;
  return p;
}

// ---- the exe's callees
MSABI void* s_resolve(const uint8_t* h) {
  need(h == c.drv + 0x144 || h == c.proc + 0x108);
  L(kResolve);
  return c.resolves ? c.tgt : nullptr;
}
MSABI Vec3* s_targetPos(void* t) {
  need(t == c.tgt);
  L(kTargetPos);
  return ret(c.targetPos());
}
MSABI bool s_flag8(void* t, uint32_t b) {
  need(t == c.tgt && b == 8);
  L(kFlag8);
  return c.flag8;
}
void* component(uint64_t ci) {
  L(kFind), L(uint32_t(ci));
  if (ci == 0xae3caf0) return c.hasComm ? c.comm : nullptr;
  if (ci == 0xc22cdf0) return c.hasPlat ? c.plat : nullptr;
  std::abort();
}
uint64_t g_base = 0;
MSABI void* s_findA(void* list, uint64_t ci) {  // 0x29bd860(actor +0x80, class)
  need(list == c.tgt + 0x80 && get<uint16_t>(c.tgt + 0x88) > 0);
  return component(ci - g_base);
}
MSABI void* s_findB(void* list, uint64_t ci) {  // 0x29bea20(actor +0x58, class)
  need(list == c.tgt + 0x58 && get<uint16_t>(c.tgt + 0x88) == 0);
  return component(ci - g_base);
}
MSABI Vec3* s_platform(void* comp, const Vec3* pos, const Vec3* point) {
  need(comp == c.plat);
  L(kPlatform), LV(*pos), LV(*point);
  return ret(c.platOut);
}
MSABI Vec3* s_position(void* drv) {
  need(drv == c.drv);
  L(kPos);
  return ret(c.position());
}
MSABI float s_graphTime(void* g, uint32_t z) {
  need(g == c.graph && z == 0);
  L(kTime);
  return c.graphTime();
}
uint8_t g_fieldIdx[4] = {7, 9, 11, 13};
int fieldOf(uint32_t hash) { return hash == 0xcb86ef8f ? 0 : hash == 0xb37847ee ? 1 : hash == 0xef7cff89 ? 2 : hash == 0x5f0458f5 ? 3 : -1; }
MSABI uint8_t* s_fieldFind(void* def, uint32_t hash) {  // 0x3093b20(tag +0x10, hash)
  const int f = fieldOf(hash);
  need(f >= 0);
  if (def == c.tag + 0x10) return &g_fieldIdx[f];
  need(def == c.msgDef + 0x10);  // the processor's message
  L(kMsgFind), L(hash);
  if (f == 2) return c.hasRate ? &g_fieldIdx[2] : nullptr;
  need(f == 3);
  return c.hasTime ? &g_fieldIdx[3] : nullptr;
}
MSABI void s_fieldSet(void** msg, uint32_t idx, const void* src, uint32_t size) {  // 0x3505730
  need(*msg == c.tag);
  L(kField), L(idx);
  uint8_t* s = reinterpret_cast<uint8_t*>(&c.sent);
  if (idx == 7) need(size == 12), std::memcpy(s, src, 12);
  else if (idx == 9) need(size == 12), std::memcpy(s + 12, src, 12);
  else if (idx == 11) need(size == 4), std::memcpy(s + 24, src, 4);
  else if (idx == 13) need(size == 4), std::memcpy(s + 28, src, 4);
  else std::abort();
}
MSABI void s_send(void* drv, void** msg) {
  need(drv == c.drv && *msg == c.tag);
  L(kSend);
}
MSABI void s_baseEnter(void* drv, void*) { need(drv == c.drv), L(kBaseEnter); }
MSABI void* s_tag(const char* name) {
  need(!std::strcmp(name, "HeroStateJumpToAirTargetAction"));
  L(kTag);
  return c.tag;
}
MSABI void s_clip(void* g, uint32_t* out, uint32_t anim, uint32_t z) {  // 0x28ce180
  need((g == c.graph) && z == 0);
  L(kClip), L(anim);
  *out = c.handle;
}
MSABI void* s_lookup(void*, uint32_t h) {
  need(h == c.handle);
  L(kLookup);
  return c.hasClip ? c.clip : nullptr;
}
MSABI float s_range(void* actor, void* clip, uint32_t key) {
  need(actor == c.actor && clip == c.clip);
  L(kRange), L(key);
  return c.range[key == kJumpToAirArrive];
}
void fillWindow(TransitionWindow& w) { std::memset(&w, c.windowFill, sizeof w); }
MSABI bool s_window(void* actor, TransitionWindow* w, void* clip) {
  need(actor == c.actor && clip == c.clip && reinterpret_cast<uint8_t*>(w) == c.drv + 0x158);
  L(kWindow);
  if (c.clipWindow) fillWindow(*w);
  return c.clipWindow;
}
MSABI void s_release(void* g, uint32_t h) { need(g == c.graph && h == c.handle), L(kRelease); }
MSABI uint32_t* s_entityId(const uint8_t* h, uint32_t* out) {
  need(h == c.drv + 0x144);
  *out = get<uint32_t>(h) ^ 0x5a5a;
  return out;
}
MSABI void s_camId(void* cam, uint32_t id) { need(cam == c.cam && id == (get<uint32_t>(c.drv + 0x144) ^ 0x5a5a)), L(kCamId); }
MSABI void* s_config(void* actor, uint32_t type) {
  need(actor == c.actor && type == 3);
  L(kConfig);
  return c.cfg;
}
MSABI void s_fb8(void* actor, uint32_t v) { need(actor == c.actor && v == 4), L(kFb8); }
MSABI void s_cam(void* cam, void* target) { need(cam == c.cam && target == (c.resolves ? c.tgt : nullptr)), L(kCam); }
MSABI uint32_t* s_owner(void* self, uint32_t* out) {
  need(self == c.drv || self == c.proc);
  L(kOwner);
  *out = 0x77;
  return out;
}
MSABI void* s_event(void*, uint32_t name, uint32_t owner, const uint32_t* r9, uint32_t s20, uint8_t s28, uint64_t s30, uint32_t s38,
                    uint8_t s40, float s48, float s50, uint64_t s58, uint64_t s60) {
  need(owner == 0x77 && s28 == 0 && s30 == 0 && s38 == 0 && s48 == 0.0f && s50 == 0.0f && s58 == 0 && s60 == 0);
  if (name == 0x6bfa3f0c) need(r9 && *r9 == 0x77 && s20 == 1 && s40 == 0), L(kEvent);
  else need(name == 0xdefc3ae9 && !r9 && s20 == 0 && s40 == 1), L(kEnterEvent);
  std::memset(c.event, 0, sizeof c.event);
  return c.event;
}
MSABI void s_d8(void* d8, uint32_t v) { need(d8 == c.cam && v == 3), L(kD8); }
MSABI void s_lock(void* lock, void* target, uint32_t f, float a, float b, uint32_t n) {
  need(uint64_t(lock) == get<uint64_t>(c.cache + 0x1a8) && target == c.tgt && f == 0x10000 && a == -1.0f && b == -1.0f && n == 4);
  L(kLock);
}
MSABI bool s_win(void* drv, const TransitionWindow* w, uint32_t mask, uint64_t z) {
  need(drv == c.drv && reinterpret_cast<const uint8_t*>(w) == c.drv + 0x158 && mask == 0xffffffbf && z == 0);
  L(kWin);
  return c.winTakes;
}
MSABI bool s_fall(void* tm, const Vec3* vel, uint64_t a, uint64_t b) {
  need(tm == c.tm && a == 0 && b == 0);
  L(kFall), LV(*vel);
  return c.fallTakes;
}
MSABI uint8_t s_land(void* tm, uint32_t a, uint32_t b, uint8_t d, uint8_t s20, uint32_t s28, uint64_t s30, float s38, uint8_t s40,
                     uint8_t s48, uint8_t s50, uint8_t s58, float s60, uint8_t s68) {
  need(tm == c.tm && a == 1 && b == 0 && d == 1 && s20 == 0 && s28 == 0xffffffff && s30 == 0 && s38 == 1.0f && !s40 && !s48 && !s50 &&
       !s58 && s60 == 0.0f && !s68);
  L(kLand);
  return c.landTakes ? 0x40 : 0;  // the caller's setne: any non-zero byte
}
MSABI void s_baseExit(void* drv) { need(drv == c.drv), L(kBaseExit); }
MSABI void s_unlock(void* lock, uint32_t z) { need(lock == c.lock && z == 0), L(kUnlock); }
// the processor's
MSABI void s_stateEnter(void* p, void*) { need(p == c.proc), L(kStateEnter); }
MSABI void s_request(void* g, uint32_t* out, uint32_t anim, uint32_t z, float blend, uint64_t s28) {
  need(g == c.graph && z == 0 && blend == -1.0f && s28 == 0);
  L(kRequest), L(anim);
  *out = 1;
}
MSABI void s_macroSet(void* m, uint32_t b) { need(m == c.macro), L(kMacroSet), L(b); }
MSABI void s_macroClear(void* m, uint32_t b) { need(m == c.macro), L(kMacroClear), L(b); }
MSABI void s_deactivate(void* p) { need(p == c.proc), L(kDeactivate); }
uint8_t g_nextClass[8], g_otherClass[8];
MSABI bool s_isA(void* ci, uint64_t want) {
  need(want - g_base == 0xb23ada0 && (ci == g_nextClass || ci == g_otherClass));
  L(kIsA);
  return ci == g_nextClass;
}
MSABI void s_commRelease(void* comm) { need(comm == c.comm), L(kCommRelease); }
MSABI bool s_fieldRead(void** msg, uint32_t idx, void* dst, uint32_t size) {  // 0x35051c0
  need(msg == reinterpret_cast<void**>(c.msg) && size == 4 && (idx == 11 || idx == 13));
  L(kMsgRead), L(idx);
  const bool ok = idx == 11 ? c.readRate : c.readTime;
  if (ok) std::memcpy(dst, idx == 11 ? &c.rate : &c.time, 4);
  return ok;
}
MSABI void s_rate(void* g, float rate, uint32_t z) { need(g == c.graph && z == 0), L(kRate), L(bits(rate)); }
MSABI void* s_commAdd(void* target, uint64_t ci, uint64_t z) {  // 0x28a42c0
  need(target == c.tgt && ci - g_base == 0xae3caf0 && z == 0);
  L(kCommAdd);
  return c.commAdds ? c.comm : nullptr;
}
MSABI void s_arrival(void* comm, uint32_t hero, float time) { need(comm == c.comm && hero == 0x77), L(kArrival), L(bits(time)); }
MSABI void s_baseMsg(void* p, void* msg) { need(p == c.proc && msg == c.msg), L(kBaseMsg); }
// TM +0x138's
MSABI bool s_pressed(void* cache, uint32_t hash, float window, uint64_t z, uint8_t s20) {
  need(cache == c.cam && hash == 0xd69724b0 && z == 0 && s20 == 0);
  L(kPressed), L(bits(window));
  return c.pressed;
}
MSABI uint32_t* s_picked(void* picker, const Vec3* dir) {  // 0xfaf800
  need(picker == c.c108 && dir->x == 0 && dir->y == 0 && dir->z == 0);
  L(kPicked);
  return c.picked ? reinterpret_cast<uint32_t*>(c.rec) : nullptr;
}
MSABI void* s_pickedResolve(const uint8_t* entry) {  // 0x28a8970
  const uint32_t i = get<uint32_t>(c.rec);
  need(entry == (i < 0x20 ? c.rec + 0xc + size_t(i) * 24 : nullptr));
  L(kPickedResolve);
  return c.pickedResolves ? c.tgt : nullptr;
}
constexpr uint64_t kHandleOf = 0x0001000000001234ull;
MSABI void s_fromEntity(uint8_t* h, void* e) {
  need(e == c.tgt || e == c.plat);  // plat stands for the target argument
  put<uint64_t>(h, e == c.tgt ? kHandleOf : kHandleOf + 1);
}
MSABI bool s_stateRequest(void* sm, uint64_t ci, const JumpToAirTargetRequest* r) {
  need(sm == c.tm50 && ci - g_base == 0xb23ab90);
  L(kStateRequest);
  c.request = *r;
  return c.stateTakes;
}
MSABI void s_consume(void* cache, uint32_t hash, float t, uint64_t z, uint8_t s20) {
  need(cache == c.cam && hash == 0xd69724b0 && t == 0.0f && z == 0 && s20 == 0);
  L(kConsume);
}

// ---- the port's env: the same answers and the same log
struct DriverEnv final : JumpToAirTargetDriverEnv {
  bool Target() override { return L(kResolve), c.resolves; }
  Vec3 TargetPosition() override { return L(kTargetPos), c.targetPos(); }
  bool TargetFlag8() override { return L(kFlag8), c.flag8; }
  bool Communicator(uint8_t* active, Vec3* point) override {
    L(kFind), L(0xae3caf0);
    if (!c.hasComm) return false;
    *active = c.comm[0x5c];
    *point = get<Vec3>(c.comm + 0x6c);
    return true;
  }
  const float* TargetTransform() override { return get<uint64_t>(c.tgt) ? c.tgtXf : nullptr; }
  bool TargetPlatform(const Vec3& pos, const Vec3& point, Vec3* out) override {
    L(kFind), L(0xc22cdf0);
    if (!c.hasPlat) return false;
    L(kPlatform), LV(pos), LV(point);
    *out = c.platOut;
    return true;
  }
  Vec3 Position() override { return L(kPos), c.position(); }
  const Mat4& Transform() override {
    static const Mat4 identity{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
    return get<uint64_t>(c.actor) ? c.xf : identity;
  }
  float GraphTime() override { return L(kTime), c.graphTime(); }
  Vec3 GraphRoot() override { return get<Vec3>(c.graph + 0x54c); }
  void SendAction(const JumpToAirTargetAction& a) override {
    for (uint32_t i : {7u, 9u, 11u, 13u}) L(kField), L(i);
    L(kSend);
    c.sent = a;
  }
  void BaseOnEnter() override { L(kBaseEnter); }
  uint64_t ActionTag() override { return L(kTag), uint64_t(c.tag); }
  uint32_t Cache178F1c() override { return get<uint32_t>(c.c178 + 0x1c); }
  uint32_t anim = 0;
  bool Clip(uint32_t a) override { return L(kClip), L(a), L(kLookup), c.hasClip; }
  float ClipRange(uint32_t key) override { return L(kRange), L(key), c.range[key == kJumpToAirArrive]; }
  float ClipLength() override { return get<float>(c.clip + 0x400); }
  bool ClipWindow(TransitionWindow& w) override {
    L(kWindow);
    if (c.clipWindow) fillWindow(w);
    return c.clipWindow;
  }
  void ClipRelease() override { L(kRelease); }
  bool c108 = false;
  void Cache108() override { c108 = true; }
  void CameraTargetId() override { L(kCamId); }
  JumpMotionConfig MotionConfig() override {
    L(kConfig);
    return {get<float>(c.cfg + 0x20), get<float>(c.cfg + 0x24), get<float>(c.cfg + 0x28)};
  }
  void ActorFb8ca0() override { L(kFb8); }
  void CameraTarget() override { L(kResolve), L(kCam); }
  void JumpEvent() override { L(kOwner), L(kEvent); }
  void CombatD8() override { L(kD8); }
  void TargetLock() override { L(kLock); }
  bool GraphA0() override { return c.graph[0xa0] & 1; }
  bool GraphA8() override { return c.graph[0xa8] & 1; }
  const uint8_t* Mover() override { return c.mover; }
  bool Window(const TransitionWindow& w, uint32_t mask) override {
    need(reinterpret_cast<const uint8_t*>(&w) == c.drv + 0x158 && mask == 0xffffffbf);
    return L(kWin), c.winTakes;
  }
  bool Fall(const Vec3& vel) override { return L(kFall), LV(vel), c.fallTakes; }
  bool Land() override { return L(kLand), c.landTakes; }
  void BaseOnExit() override { L(kBaseExit); }
  void TargetUnlock() override {
    if (get<uint64_t>(c.cache + 0x1a8)) L(kUnlock);
  }
};

struct ProcEnv final : JumpToAirTargetProcEnv {
  void StateOnEnter() override { L(kStateEnter); }
  void GraphRequest(uint32_t anim) override { L(kRequest), L(anim); }
  void MacroSet(uint32_t b) override { L(kMacroSet), L(b); }
  uint8_t* ProcMover() override { return get<uint64_t>(c.cache + 0xf8) ? c.mover : nullptr; }
  void EnterEvent() override { L(kOwner), L(kEnterEvent); }
  void JumpBaseDeactivate() override { L(kDeactivate); }
  void MacroClear(uint32_t b) override {
    if (get<uint64_t>(c.cache + 0xa8)) L(kMacroClear), L(b);
  }
  bool NextIsMeleeAir() override {
    if (c.nextNull) return false;
    return L(kIsA), c.nextMeleeAir;
  }
  bool CommunicatorRelease() override {
    L(kResolve);
    if (!c.resolves) return false;
    L(kFind), L(0xae3caf0);
    if (!c.hasComm) return false;
    return L(kCommRelease), true;
  }
  bool MessageFloat(uint32_t hash, float* v) override {
    const bool rate = hash == 0xef7cff89;
    L(kMsgFind), L(hash);
    if (!(rate ? c.hasRate : c.hasTime)) return false;
    L(kMsgRead), L(rate ? 11 : 13);
    if (!(rate ? c.readRate : c.readTime)) return false;
    *v = rate ? c.rate : c.time;
    return true;
  }
  void SetGraphRate(float rate) override { L(kRate), L(bits(rate)); }
  void CommunicatorArrival(float time) override {
    L(kResolve);
    if (!c.resolves) return;
    L(kCommAdd);
    if (!c.commAdds) return;
    L(kOwner), L(kArrival), L(bits(time));
  }
  void BaseMessage() override { L(kBaseMsg); }
};

struct TmEnv final : TmJumpToAirTargetEnv {
  bool JumpPressed(float window) override { return L(kPressed), L(bits(window)), c.pressed; }
  uint64_t PickedTarget() override {
    L(kPicked);
    if (!c.picked) return 0;
    L(kPickedResolve);
    return c.pickedResolves ? kHandleOf : 0;
  }
  JumpToAirTargetRequest request{};
  bool Request(const JumpToAirTargetRequest& r) override { return L(kStateRequest), request = r, c.stateTakes; }
  bool F50E38() override { return c.tm50[0xe38] != 0; }
  void JumpConsume() override { L(kConsume); }
};

// Two floats whose squares add up to exactly 1e-15 (.rdata 0x52f8500, bits 0x26901d7d), 0x1242c70's direction test.
float g_tinyX = 0x1p-25f, g_tinyZ = 0;
void findTiny() {
  const float want = __builtin_bit_cast(float, 0x26901d7du);
  volatile float xx = g_tinyX * g_tinyX;
  for (float z = 1.0e-8f; z < 1.2e-8f; z = std::nextafter(z, 1.0f)) {
    volatile float zz = z * z;
    volatile float sum = zz + xx;
    if (sum == want) {
      g_tinyZ = z;
      return;
    }
  }
  std::abort();
}

float pick(Rng& r, float at, float lo, float hi) {  // a value, often exactly at a threshold, sometimes not a number
  const int k = int(r.next() % 20);
  if (k < 5) return at;
  if (k == 5) return NAN;
  if (k == 6) return std::nextafter(at, 1e30f);
  if (k == 7) return std::nextafter(at, -1e30f);
  return r.uni(lo, hi);
}
Vec3 vec(Rng& r, float s) { return {r.uni(-s, s), r.uni(-s, s), r.uni(-s, s)}; }

}  // namespace

int main(int argc, char** argv) {
  const long n = argc > 1 ? std::atol(argv[1]) : 1000000;
  Rng r(argc > 2 ? std::strtoull(argv[2], nullptr, 0) : 1);
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  ts::Checker k{"state_jump_to_air_target_oracle"};
  g_base = uint64_t(o.exe.base);
  o.exe.ref<Mat4>(0xa019980) = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};  // the identity a static initializer writes
  const std::pair<uint32_t, const void*> stubs[] = {
      {0x34d2d20, (const void*)&s_resolve},   {0x378800, (const void*)&s_targetPos},  {0xfdd430, (const void*)&s_flag8},
      {0x29bd860, (const void*)&s_findA},     {0x29bea20, (const void*)&s_findB},     {0x3533c10, (const void*)&s_platform},
      {0x29ba760, (const void*)&s_position},  {0x28cc750, (const void*)&s_graphTime}, {0x3093b20, (const void*)&s_fieldFind},
      {0x3505730, (const void*)&s_fieldSet},  {0x3678bf0, (const void*)&s_send},      {0x3678b70, (const void*)&s_baseEnter},
      {0x3505f00, (const void*)&s_tag},       {0x28ce180, (const void*)&s_clip},      {0x28b6720, (const void*)&s_lookup},
      {0x3257000, (const void*)&s_range},     {0x14563e0, (const void*)&s_window},    {0x28cc150, (const void*)&s_release},
      {0x34d2e50, (const void*)&s_entityId},  {0x103b120, (const void*)&s_camId},     {0xf3c0d0, (const void*)&s_config},
      {0xfb8ca0, (const void*)&s_fb8},        {0x103b1a0, (const void*)&s_cam},       {0x29ba730, (const void*)&s_owner},
      {0x2a3eea0, (const void*)&s_event},     {0x115cb90, (const void*)&s_d8},        {0xf272a0, (const void*)&s_lock},
      {0x119fb80, (const void*)&s_win},       {0x119f330, (const void*)&s_baseExit},  {0xf26f10, (const void*)&s_unlock},
      {0x3673ab0, (const void*)&s_stateEnter}, {0x28c7080, (const void*)&s_request},  {0x12dfb20, (const void*)&s_deactivate},
      {0x29ba530, (const void*)&s_isA},       {0x848ef0, (const void*)&s_commRelease}, {0x35051c0, (const void*)&s_fieldRead},
      {0x28ce590, (const void*)&s_rate},      {0x28a42c0, (const void*)&s_commAdd},   {0x848f50, (const void*)&s_arrival},
      {0x119dfd0, (const void*)&s_baseMsg},   {0x1056720, (const void*)&s_pressed},   {0xfaf800, (const void*)&s_picked},
      {0x28a8970, (const void*)&s_pickedResolve}, {0x34d2ea0, (const void*)&s_fromEntity}, {0x1056b90, (const void*)&s_consume},
  };
  for (const auto& [rva, fn] : stubs) o.exe.patch_jump(rva, fn);
  findTiny();
  c.tmVt[0xb0 / 8] = (const void*)&s_fall;
  c.tmVt[0x68 / 8] = (const void*)&s_land;
  c.tm50Vt[0x50 / 8] = (const void*)&s_stateRequest;
  c.macroVt[0x50 / 8] = (const void*)&s_macroSet;
  c.macroVt[0x58 / 8] = (const void*)&s_macroClear;
  put<uint64_t>(c.tm, uint64_t(c.tmVt));
  put<uint64_t>(c.tm50, uint64_t(c.tm50Vt));
  put<uint64_t>(c.macro, uint64_t(c.macroVt));
  put<uint64_t>(c.tm + 0x50, uint64_t(c.tm50));
  put<uint64_t>(c.tm + 0x60, uint64_t(c.cam));
  put<uint64_t>(c.tm + 0x658, uint64_t(c.c658));
  put<uint64_t>(c.c658 + 0x1e8, uint64_t(c.c108));
  put<uint64_t>(c.msg, uint64_t(c.msgDef));
  auto o_point = o.fn<MSABI void (*)(void*)>(0x1242c70);
  auto o_arc = o.fn<MSABI void (*)(void*)>(0x1242340);
  auto o_reaim = o.fn<MSABI void (*)(void*)>(0x1242b00);
  auto o_enter = o.fn<MSABI void (*)(void*, const void*)>(0x12418d0);
  auto o_check = o.fn<MSABI bool (*)(void*)>(0x1241d10);
  auto o_exit = o.fn<MSABI void (*)(void*)>(0x1241cd0);
  auto o_update = o.fn<MSABI void (*)(void*, float)>(0x1242560);
  auto o_procEnter = o.fn<MSABI void (*)(void*, const void*)>(0x1241480);
  auto o_procExit = o.fn<MSABI void (*)(void*, void*)>(0x1241580);
  auto o_procMsg = o.fn<MSABI void (*)(void*, void*)>(0x1241650);
  auto o_tm = o.fn<MSABI bool (*)(void*, void*, uint8_t, uint32_t)>(0x1107fd0);
  float& f7a94 = o.exe.ref<float>(0x99e7a94);
  const float f7a94Image = f7a94;
  need(bits(f7a94Image) == 0x400ccccd);
  uint32_t& typeId = o.exe.ref<uint32_t>(0xb23ac0c);

  long nKnock = 0, nFirst = 0, nPlat = 0, nTiny = 0, nNoClip = 0, nArriveLen = 0, nRetime = 0, nRoot = 0, nRate0 = 0, nRate1 = 0,
       nRateCap = 0, nTimeEnd = 0, nWin = 0, nRising = 0, nFall = 0, nLand = 0, nRelease = 0, nArrival = 0, nTm = 0, nPicked = 0,
       nAtStart = 0, nZeroLeft = 0, nNoXf = 0, nExact = 0;
  alignas(16) uint8_t start[0x1a8], want[0x1a8];
  std::vector<uint32_t> wantLog;
  DriverEnv env;
  ProcEnv penv;
  auto scene = [&] {
    for (uint8_t& b : c.drv) b = uint8_t(r.next());
    put<uint64_t>(c.drv + 0x10, uint64_t(c.actor));
    put<uint64_t>(c.drv + 0x110, uint64_t(c.tm));
    put<uint64_t>(c.drv + 0x128, uint64_t(c.cache));
    put<uint64_t>(c.drv + 0xf8, uint64_t(c.tag));
    put<uint64_t>(c.cache + 0x50, uint64_t(c.graph));
    put<uint64_t>(c.cache + 0xf8, uint64_t(c.mover));
    put<uint64_t>(c.cache + 0x110, uint64_t(c.cam));
    put<uint64_t>(c.cache + 0xd8, uint64_t(c.cam));
    put<uint64_t>(c.cache + 0x108, uint64_t(c.c108));
    put<uint64_t>(c.cache + 0x178, uint64_t(c.c178));
    put<uint64_t>(c.cache + 0x1a8, r.chance(90) ? uint64_t(c.lock) : 0);
    put<uint64_t>(c.cache + 0xa8, uint64_t(c.macro));
    put<uint32_t>(c.c178 + 0x1c, uint32_t(r.next()));
    put<uint64_t>(c.actor, r.chance(92) ? uint64_t(&c.xf) : 0);
    for (int q = 0; q < 4; q++) c.xf.r[q] = {r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1), 0};
    for (float& f : c.tgtXf) f = r.uni(-3, 3);
    put<uint64_t>(c.tgt, uint64_t(c.tgtXf));
    put<uint16_t>(c.tgt + 0x88, r.chance(50) ? 0 : uint16_t(1 + r.next() % 5));
    c.resolves = r.chance(90), c.flag8 = r.chance(70), c.hasComm = r.chance(85), c.hasPlat = r.chance(50);
    c.comm[0x5c] = r.chance(80) ? uint8_t(1 + r.next() % 255) : 0;
    c.pos = vec(r, 8), c.platOut = vec(r, 8);
    c.tpos = r.chance(10) ? c.pos : vec(r, 8);
    Vec3 kp = vec(r, 8);
    if (r.chance(15)) kp.x = c.pos.x, kp.z = c.pos.z;  // the hero under the point: no direction
    else if (r.chance(5)) kp.x = c.pos.x + 2e-8f, kp.z = c.pos.z;
    if (r.chance(2)) c.pos.x = c.pos.z = 0.0f, kp.x = g_tinyX, kp.z = g_tinyZ;  // the flat distance squared exactly 1e-15
    put<Vec3>(c.comm + 0x6c, kp);
    put<Vec3>(c.graph + 0x54c, vec(r, 0.3f));
    c.graph[0xa0] = uint8_t(r.next() & 3), c.graph[0xa8] = uint8_t(r.next() & 3);
    c.mover[0x461] = r.chance(60) ? uint8_t(r.next()) : 0;
    put<float>(c.mover + 0x448, pick(r, 2.2f, 0.0f, 5.0f));
    put<uint32_t>(c.mover + 0x77c, uint32_t(r.next())), put<uint32_t>(c.mover + 0x154, uint32_t(r.next()));
    f7a94 = r.chance(80) ? f7a94Image : get<float>(c.mover + 0x448);
    put<float>(c.cfg + 0x20, r.chance(3) ? 0.0f : r.uni(0.5f, 3.0f));
    put<float>(c.cfg + 0x24, r.uni(0.1f, 0.6f)), put<float>(c.cfg + 0x28, r.uni(0.1f, 0.6f));
    c.hasClip = r.chance(85), c.clipWindow = r.chance(80), c.windowFill = uint8_t(r.next()), c.handle = uint32_t(r.next());
    c.range[0] = pick(r, 0.0f, -1.0f, 0.3f), c.range[1] = pick(r, 0.0f, -1.0f, 1.0f);
    put<float>(c.clip + 0x400, r.uni(0.3f, 1.5f));
    c.winTakes = r.chance(10), c.fallTakes = r.chance(40), c.landTakes = r.chance(50);
    // the driver's own words
    JumpToAirTargetDriver& d = *reinterpret_cast<JumpToAirTargetDriver*>(c.drv);
    d.point = r.chance(25) ? Vec3{0, 0, 0} : r.chance(4) ? Vec3{0, c.pos.y + 1, 0} : vec(r, 8);
    if (r.chance(6)) d.point.x = c.pos.x, d.point.z = c.pos.z;
    d.start = pick(r, 0.0f, 0.0f, 0.3f);
    d.arrive = r.uni(0.2f, 1.0f);
    d.accel = r.uni(-40, -10), d.vel = {r.uni(-3, 3), pick(r, 0.0f, -8.0f, 14.0f), r.uni(-3, 3)};
    d.time = pick(r, 0.0f, -0.05f, 0.6f);
    c.gtime[0] = pick(r, d.start, 0.0f, 0.8f);
    c.gtime[1] = r.chance(40) ? c.gtime[0] : pick(r, d.start, 0.0f, 0.8f);
    if (r.chance(8)) c.gtime[1] = d.arrive;
  };
  auto cmpLog = [&](const char* what, long i) {
    k.eq_bytes({reinterpret_cast<const uint8_t*>(c.log.data()), c.log.size() * 4},
               {reinterpret_cast<const uint8_t*>(wantLog.data()), wantLog.size() * 4}, what, uint64_t(i));
  };
  auto cmpDrv = [&](const char* what, long i) { k.eq_bytes({c.drv + 0xf8, 0xb0}, {want + 0xf8, 0xb0}, what, uint64_t(i)); };
  for (long i = 0; i < n; ++i) {
    scene();
    JumpToAirTargetDriver& d = *reinterpret_cast<JumpToAirTargetDriver*>(c.drv);
    std::memcpy(start, c.drv, sizeof start);
    // ---- 0x1242c70 (sometimes on a target without a transform: the update's fallback for one is a guarded static
    // behind the thread block, which this process does not have, so the update below always has the transform)
    const bool noXf = r.chance(8);
    if (noXf) put<uint64_t>(c.tgt, uint64_t(0));
    c.reset(), o_point(c.drv);
    std::memcpy(want, c.drv, sizeof want), wantLog = c.log;
    std::memcpy(c.drv, start, sizeof start);
    c.reset(), JumpToAirTargetPoint(d, env);
    cmpDrv("0x1242c70 driver", i), cmpLog("0x1242c70 calls", i);
    {
      const bool knock = c.resolves && c.flag8 && c.hasComm && c.comm[0x5c];
      const Vec3 p0 = get<Vec3>(start + 0x14c);
      const bool unset = p0.x == 0 && p0.y == 0 && p0.z == 0;
      nKnock += knock, nFirst += c.resolves && !knock && unset, nPlat += c.resolves && !knock && !unset && c.hasPlat;
      const Vec3 kp = get<Vec3>(c.comm + 0x6c);
      nNoXf += c.resolves && (knock || unset) && noXf;
      nTiny += knock && kp.z == c.pos.z && std::fabs(kp.x - c.pos.x) < 1e-7f;
      nExact += knock && kp.x == g_tinyX && kp.z == g_tinyZ && c.pos.x == 0.0f && c.pos.z == 0.0f;
    }
    put<uint64_t>(c.tgt, uint64_t(c.tgtXf));
    // ---- 0x1242340 and 0x1242b00, the out-of-line copies of the arc and its re-aim
    std::memcpy(c.drv, start, sizeof start);
    c.reset(), o_arc(c.drv);
    std::memcpy(want, c.drv, sizeof want), wantLog = c.log;
    std::memcpy(c.drv, start, sizeof start);
    c.reset(), JumpToAirTargetTrajectory(d, env);
    cmpDrv("0x1242340 driver", i), cmpLog("0x1242340 calls", i);
    std::memcpy(c.drv, start, sizeof start);
    c.reset(), o_reaim(c.drv);
    std::memcpy(want, c.drv, sizeof want), wantLog = c.log;
    std::memcpy(c.drv, start, sizeof start);
    c.reset(), JumpToAirTargetRetarget(d, env);
    cmpDrv("0x1242b00 driver", i), cmpLog("0x1242b00 calls", i);
    // ---- 0x1242560
    const float dt = pick(r, d.time, 0.001f, 0.05f);
    std::memcpy(c.drv, start, sizeof start);
    c.reset(), std::memset(&c.sent, 0xee, sizeof c.sent), o_update(c.drv, dt);
    std::memcpy(want, c.drv, sizeof want), wantLog = c.log;
    const JumpToAirTargetAction wantSent = c.sent;
    std::memcpy(c.drv, start, sizeof start);
    c.reset(), std::memset(&c.sent, 0xdd, sizeof c.sent), JumpToAirTargetUpdate(d, dt, env);
    cmpDrv("0x1242560 driver", i), cmpLog("0x1242560 calls", i);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&c.sent), sizeof c.sent}, {reinterpret_cast<const uint8_t*>(&wantSent), sizeof wantSent},
               "0x1242560 action", uint64_t(i));
    {
      const float T = get<float>(start + 0x1a0), st = get<float>(start + 0x188);
      nRetime += T > 0, nRoot += st - c.gtime[0] > 0, nAtStart += st == c.gtime[0] || st == c.gtime[1];
      nRate0 += wantSent.rate == 0.0f, nRate1 += bits(wantSent.rate) == 0x3f800000, nRateCap += wantSent.rate == 2.0f;
      nTimeEnd += d.time == 0.0f, nZeroLeft += T == 0.0f || T == dt;
    }
    // ---- 0x12418d0
    JumpToAirTargetRequest q;
    for (size_t b = 0; b < sizeof q; b++) reinterpret_cast<uint8_t*>(&q)[b] = uint8_t(r.next());
    std::memcpy(c.drv, start, sizeof start);
    std::memset(c.c108, 0, sizeof c.c108);
    if (noXf) put<uint64_t>(c.tgt, uint64_t(0));
    c.reset(), o_enter(c.drv, &q);
    need(get<uint32_t>(c.c108 + 0x80) == 1 && get<uint32_t>(c.c108 + 0x84) == 2);
    need(get<uint32_t>(c.event + 0x138) == (uint32_t(q.target) ^ 0x5a5a) && get<uint64_t>(c.event + 8) == 0x200 &&
         get<uint64_t>(c.event + 0x18) == 0x200);
    std::memcpy(want, c.drv, sizeof want), wantLog = c.log;
    std::memcpy(c.drv, start, sizeof start);
    c.reset(), env.c108 = false, JumpToAirTargetDriverOnEnter(d, q, env);
    need(env.c108);
    cmpDrv("0x12418d0 driver", i), cmpLog("0x12418d0 calls", i);
    nNoClip += !c.hasClip, nArriveLen += c.hasClip && !(c.range[1] >= 0);
    put<uint64_t>(c.tgt, uint64_t(c.tgtXf));
    // ---- 0x1241d10
    std::memcpy(c.drv, start, sizeof start);
    c.reset();
    const bool wantCheck = o_check(c.drv);
    std::memcpy(want, c.drv, sizeof want), wantLog = c.log;
    c.reset();
    const bool gotCheck = JumpToAirTargetCheckTransitions(d, f7a94, env);
    k.eq_u32(gotCheck, wantCheck, "0x1241d10 result", uint64_t(i));
    cmpDrv("0x1241d10 driver", i), cmpLog("0x1241d10 calls", i);
    nWin += c.winTakes, nRising += !(0.0f >= d.vel.y);
    nFall += !wantLog.empty() && wantLog.size() > 1 && wantLog[1] == kFall && wantCheck, nLand += wantLog.back() == kLand;
    // ---- 0x1241cd0
    c.reset(), o_exit(c.drv), wantLog = c.log;
    c.reset(), JumpToAirTargetDriverOnExit(env);
    cmpLog("0x1241cd0 calls", i);
    // ---- the processor
    alignas(16) uint8_t pstart[0x118], pwant[0x118], mstart[0x800];
    for (uint8_t& b : c.proc) b = uint8_t(r.next());
    put<uint64_t>(c.proc + 0x10, uint64_t(c.actor)), put<uint64_t>(c.proc + 0xf0, uint64_t(c.cache));
    std::memcpy(pstart, c.proc, sizeof pstart), std::memcpy(mstart, c.mover, sizeof mstart);
    JumpToAirTargetProc& p = *reinterpret_cast<JumpToAirTargetProc*>(c.proc);
    c.reset(), o_procEnter(c.proc, &q);
    std::memcpy(pwant, c.proc, sizeof pwant), wantLog = c.log;
    const uint32_t m77c = get<uint32_t>(c.mover + 0x77c), m154 = get<uint32_t>(c.mover + 0x154);
    std::memcpy(c.proc, pstart, sizeof pstart), std::memcpy(c.mover, mstart, sizeof mstart);
    c.reset(), JumpToAirTargetProcOnEnter(p, q, penv);
    k.eq_bytes({c.proc, 0x118}, {pwant, 0x118}, "0x1241480 processor", uint64_t(i)), cmpLog("0x1241480 calls", i);
    k.eq_u32(get<uint32_t>(c.mover + 0x77c), m77c, "0x1241480 mover +0x77c", uint64_t(i));
    k.eq_u32(get<uint32_t>(c.mover + 0x154), m154, "0x1241480 mover +0x154", uint64_t(i));
    // OnExit: sometimes without the mover or the macro object, with no next class, with the air melee next
    c.nextNull = r.chance(15), c.nextMeleeAir = r.chance(50);
    if (r.chance(10)) put<uint64_t>(c.cache + 0xf8, uint64_t(0));
    if (r.chance(10)) put<uint64_t>(c.cache + 0xa8, uint64_t(0));
    std::memcpy(mstart, c.mover, sizeof mstart);
    c.reset(), o_procExit(c.proc, c.nextNull ? nullptr : c.nextMeleeAir ? g_nextClass : g_otherClass);
    wantLog = c.log;
    const uint32_t x77c = get<uint32_t>(c.mover + 0x77c), x154 = get<uint32_t>(c.mover + 0x154);
    std::memcpy(c.mover, mstart, sizeof mstart);
    c.reset(), JumpToAirTargetProcOnExit(penv);
    cmpLog("0x1241580 calls", i);
    k.eq_u32(get<uint32_t>(c.mover + 0x77c), x77c, "0x1241580 mover +0x77c", uint64_t(i));
    k.eq_u32(get<uint32_t>(c.mover + 0x154), x154, "0x1241580 mover +0x154", uint64_t(i));
    nRelease += wantLog.back() == kCommRelease;
    // the message
    c.hasRate = r.chance(85), c.readRate = r.chance(90), c.hasTime = r.chance(85), c.readTime = r.chance(90), c.commAdds = r.chance(90);
    c.rate = r.uni(0, 2), c.time = pick(r, 0.0f, -0.1f, 0.6f);
    c.reset(), o_procMsg(c.proc, c.msg), wantLog = c.log;
    c.reset(), JumpToAirTargetProcMessage(penv);
    cmpLog("0x1241650 calls", i);
    nArrival += c.hasTime && c.readTime && c.resolves && c.commAdds;
    // ---- TM +0x138
    const uint32_t tm7c0 = r.chance(80) ? uint32_t(r.next()) & ~0x28u : uint32_t(r.next());
    put<uint32_t>(c.tm + 0x7c0, tm7c0);
    const bool force = r.chance(50), arg = r.chance(50);
    const uint32_t anim = r.chance(60) ? 0 : uint32_t(r.next());
    c.pressed = r.chance(60), c.picked = r.chance(80), c.pickedResolves = r.chance(80), c.stateTakes = r.chance(80);
    c.tm50[0xe38] = r.chance(30) ? uint8_t(r.next()) : 0;
    put<uint32_t>(c.rec, r.chance(85) ? uint32_t(r.next() % 0x20) : uint32_t(r.next()));
    typeId = uint32_t(r.next());
    TmEnv tenv;
    std::memset(&c.request, 0, sizeof c.request), std::memset(&tenv.request, 0, sizeof tenv.request);
    c.reset();
    const bool wantTm = o_tm(c.tm, arg ? c.plat : nullptr, force ? uint8_t(r.next() | 1) : 0, anim);
    wantLog = c.log;
    c.reset();
    const bool gotTm = TmJumpToAirTarget(tm7c0, arg ? kHandleOf + 1 : 0, force, anim, typeId, tenv);
    k.eq_u32(gotTm, wantTm, "0x1107fd0 result", uint64_t(i)), cmpLog("0x1107fd0 calls", i);
    // the request without the base's unwritten +0x1d..+0x20
    std::memset(reinterpret_cast<uint8_t*>(&c.request) + 0x1d, 0, 4), std::memset(reinterpret_cast<uint8_t*>(&tenv.request) + 0x1d, 0, 4);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&tenv.request), 0x2f}, {reinterpret_cast<const uint8_t*>(&c.request), 0x2f},
               "0x1107fd0 request", uint64_t(i));
    nTm += wantTm, nPicked += wantTm && !arg;
  }
  f7a94 = f7a94Image;
  std::fprintf(stderr,
               "0x1242c70: %ld at the knock-up point (%ld with no direction, %ld at a flat distance squared of exactly 1e-15), %ld first at the target, %ld on a platform, %ld without a transform; 0x1242560: %ld "
               "re-aimed, %ld by the clip's root, %ld with the clip's time at the start time, %ld rate 0, %ld rate 1, %ld rate 2, %ld "
               "with the time left 0 or dt, %ld ending; 0x12418d0: %ld without a clip, %ld arriving at the clip's length; 0x1241d10: %ld "
               "window exits, %ld rising, %ld falls taken, %ld land asked; 0x1241580: %ld releases; 0x1241650: %ld arrivals; "
               "0x1107fd0: %ld taken (%ld on the picked target)\n",
               nKnock, nTiny, nExact, nFirst, nPlat, nNoXf, nRetime, nRoot, nAtStart, nRate0, nRate1, nRateCap, nZeroLeft, nTimeEnd, nNoClip, nArriveLen,
               nWin, nRising, nFall, nLand, nRelease, nArrival, nTm, nPicked);
  return k.report();
}
