// Oracle test of HeroStateHitReact and HeroStateHitReactLocal (port/state/hit_react_state.cpp) on random states,
// requests, transforms, root motion, clip answers and callee answers. From Spider-Man2.exe as they are: the
// processor's vf10 0x11c7a00, OnEnter 0x11c7a90 (with vf21 0x11c8050 and vf22 0x11c8080 through the vtable), OnExit
// 0x11c7e40, vf15 0x11c7db0 (with HeroStateBase vf15 0x119dfd0), vf20 0x11c7fe0, vf22 0x11c8080 and the batch
// 0x11c8780 (one processor); the driver's vf10 0x11c9600, OnEnter 0x11c9650, CheckTransitions 0x11c9910, OnExit
// 0x11c9890, vf19 0x11c9c20, vf20 0x11c9d10, the action batch 0x11ca560 (with vf19 / vf20 through the vtable) and the
// update batch 0x11ca5d0 (one driver each). Run real: 0x3676910 (over a stubbed entity clock), 0x11c8b40, 0x1456b20,
// 0x14563b0, 0x14568e0 (mode A), 0x1134ec0, 0x11cb0f0, 0x307b620, QuatFromTo, Rotate 0x31297d0, Normalize 0x38a3d0,
// QuatToAxisAngle, 0x3133b60; every other callee is a logging stub. Compares the call logs, the results and the
// processor / driver / mover / event bytes. DUMP=1 prints the first differing pair of logs.
// Usage: state_hit_react_state_oracle <recordings dir> <test set file> [cases]
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <vector>

#include "msm2/state_hit_react_state.h"
#include "oracle.h"

using namespace msm2;
using namespace msm2::state;
#define MSABI __attribute__((ms_abi))

namespace {

uint64_t rng = 0x417eac70b5ull;
uint64_t next() {
  uint64_t z = (rng += 0x9e3779b97f4a7c15ull);
  z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
  z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
  return z ^ (z >> 31);
}
bool chance(int pct) { return int(next() % 100) < pct; }
uint32_t fb(float f) { return std::bit_cast<uint32_t>(f); }
float uni(float a, float b) { return a + (b - a) * float((next() >> 40) * 0x1p-24); }
float val(float a, float b) {
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 0.5f, 1e30f, -1e30f, 0.0001f, 1.0001f, INFINITY, NAN};
  return chance(3) ? k[next() % 11] : uni(a, b);
}
Vec3 vec(float a, float b) { return {val(a, b), val(a, b), val(a, b)}; }
Vec3 unit() {
  const float x = uni(-1, 1), y = uni(-1, 1), z = uni(-1, 1);
  const float l = std::sqrt(x * x + y * y + z * z);
  return l > 1e-3f ? Vec3{x / l, y / l, z / l} : Vec3{0, 0, 1};
}
template <class T> void put(uint8_t* p, uint32_t off, T v) { std::memcpy(p + off, &v, sizeof v); }
template <class T> T get(const uint8_t* p, uint32_t off) { T v; std::memcpy(&v, p + off, sizeof v); return v; }

const uint8_t* base;
alignas(16) uint8_t proc[0x148], drv[0x1a0], cache[0x380], graph[0x600], mover[0x800], health[8], combat[0x800],
    lock60[8], combatD0[8], macro[8], buttons[8], dodge[8], group[8], aim[0x80], dropoff[0x4a0], cfgMgr[8],
    config[0x240], condition[8], reactTag[0x60], rider[8], enviro[8], tmObj[8], eventBuf[0x200], clipObj[0x410],
    attacker[0x90], msg[0x420], msgDef[0x40], elevTable[0x40], elevArr[0x40];
alignas(16) Mat4 actorXf;
struct Actor { const Mat4* xf; uint8_t pad[0x80]; uint16_t count; uint8_t pad2[6]; } actor;
void *procVt[0x20], *drvVt[0x20], *tmVt[0x100], *lockVt[0x10], *combatVt[0x20], *macroVt[0x10], *moverVt[0x20];
const uint8_t msgSlot[4] = {0, 1, 2, 3};  // cb86ef8f, b37847ee, 7a248ff0, 23218051

struct Case {
  bool condition, enviro, cfgPresent, reactTag, tagFlag, tagResolves, clipLive, death, swim, fall, tmB8, strafe, anim,
      recover, idle, dropEdge, group, rider, msgPresent[4], msgDirty[4], msgRead[4], isAction, mover150, health;
  uint32_t id, attackerId, curHandle, reqHandle, elev[4];
  float actorValues[4], times[6], tis[3], since, limit, msgVals[4][3];
  int timeAt, tisAt;
  double clock;
  GraphFacing facing;
  Vec3 moverVel, facingOut, trackDelta, riderOff;
} k;
std::vector<uint32_t> calls[2];
int side;
uint64_t counts[16];
void add(std::initializer_list<uint32_t> w) { calls[side].insert(calls[side].end(), w); }
void addVec(const Vec3& v) { add({fb(v.x), fb(v.y), fb(v.z)}); }
float actorValue(uint32_t h) {
  switch (h) {
    case 0xa2db0e32: return k.actorValues[0];
    case 0x8b8bf08f: return k.actorValues[1];
    case 0xaeb43c1f: return k.actorValues[2];
    default: return k.actorValues[3];
  }
}
float graphTime() { return k.times[k.timeAt++ % 6]; }
float timeInState() { return k.tis[k.tisAt++ % 3]; }
int slotOf(uint32_t h) { return h == 0xcb86ef8f ? 0 : h == 0xb37847ee ? 1 : h == 0x7a248ff0 ? 2 : h == 0x23218051 ? 3 : -1; }
Vec3 riderDir(const Vec3& v) { return {float(sf(v.x) + k.riderOff.x), v.y, float(sf(v.z) + k.riderOff.z)}; }
const void* component(const uint8_t* ci) {
  switch (uint32_t(ci - base)) {
    case 0xc21e5a0: return k.condition ? condition : nullptr;
    case 0xb220220: return cfgMgr;
    case 0xc21fec0: return k.reactTag ? reactTag : nullptr;
    case 0xc22cdf0: return rider;
    case 0xb231600: return proc;
    default: std::abort();
  }
}

// ---- exe side
MSABI void n_init(void* p) { if (p != proc) std::abort(); add({1}); }
MSABI void n_procFlags(void* p, uint32_t f) { if (p != proc) std::abort(); add({2, f}); }
MSABI const uint32_t* n_stateId(void*, uint32_t* out) { *out = k.id; return out; }
MSABI void n_stateEnter(void* p, const void*) { if (p != proc) std::abort(); add({3}); }
MSABI void n_restart(void* g, uint64_t a) { if (g != graph || (a & 0xff)) std::abort(); add({4}); }
MSABI void n_setVar(void* g, uint32_t n, uint32_t v) { if (g != graph) std::abort(); add({5, n, v}); }
MSABI void n_flag11(void* a, uint32_t f, float x, float y) {
  if (a != &actor || f != 0x11 || x != 1.0f || y != -1.0f) std::abort();
  add({6});
}
MSABI const void* n_comp58(void* list, const uint8_t* ci) { if (list != reinterpret_cast<uint8_t*>(&actor) + 0x58) std::abort(); return component(ci); }
MSABI const void* n_comp80(void* list, const uint8_t* ci) { if (list != reinterpret_cast<uint8_t*>(&actor) + 0x80) std::abort(); return component(ci); }
MSABI void n_condApply(void* c, int32_t i, uint64_t z, float t) {
  if (c != condition || (z & 0xff) || t != 1e6f) std::abort();
  add({7, uint32_t(i)});
}
MSABI void n_lock60(void* l, uint32_t a, uint32_t b) { if (l != lock60 || a != 1 || b != 3) std::abort(); add({8}); }
MSABI void n_combatKd(void* c) { if (c != combatD0) std::abort(); add({9}); }
MSABI const uint32_t* n_handleId(const uint64_t* h, uint32_t* out) { add({10, uint32_t(*h), uint32_t(*h >> 32)}); *out = k.attackerId; return out; }
MSABI const void* n_enviroComp(void* a) { if (a != &actor) std::abort(); return k.enviro ? enviro : nullptr; }
MSABI void n_enviroLock(void* e, uint32_t id) { if (e != enviro) std::abort(); add({11, id}); }
MSABI void n_enviroUnlock(void* e, uint32_t id) { if (e != enviro) std::abort(); add({12, id}); }
MSABI void n_macroSet(void* m, uint32_t b) { if (m != macro) std::abort(); add({13, b}); }
MSABI void n_macroClear(void* m, uint32_t b) { if (m != macro) std::abort(); add({14, b}); }
MSABI const uint32_t* n_handleGet(void* g, uint32_t* out, uint32_t z) {
  if (g != graph + 0x70 || z) std::abort();
  *out = k.curHandle; return out;
}
MSABI const void* n_lookup(void* reg, uint32_t h) {
  if (reg != base + 0xba9da60) std::abort();
  if (h == k.curHandle) return k.group ? clipObj : nullptr;
  return h == k.reqHandle && k.clipLive ? clipObj : nullptr;
}
MSABI const void* n_resolve(const uint64_t* h) {
  if (*h == 0xfeedface12345678ull) { add({15}); return k.tagResolves ? attacker : nullptr; }
  return *h ? attacker : nullptr;
}
MSABI void n_groupEnter(void* g, const void* e, uint32_t id, uint32_t clip, uint32_t a, uint32_t b, uint64_t c, uint64_t d) {
  if (g != group || a != 0 || b != 1 || (c & 0xff) || (d & 0xff)) std::abort();
  add({16, e == attacker, id, clip});
}
MSABI uint8_t* n_event(void*, uint32_t hash, uint32_t id, const void*, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t,
                       float, float, uint64_t, uint64_t) {
  add({17, hash, id}); return eventBuf;
}
MSABI void n_baseExit(void* p) { if (p != proc) std::abort(); add({18}); }
MSABI void n_condRemove(void* c, int32_t i) { if (c != condition) std::abort(); add({19, uint32_t(i)}); }
MSABI void n_flag11Clear(void* a) { if (a != &actor) std::abort(); add({20}); }
MSABI void n_347b610(void* a) { if (a != &actor) std::abort(); add({21}); }
MSABI void n_groupLeave(void* g, uint64_t a, uint64_t b, float c) {
  if (g != group || (a & 0xff) != 1 || (b & 0xff) || c != -1.0f) std::abort();
  add({22});
}
MSABI void n_release(void* g, uint32_t h, float r, uint64_t z) { if (g != graph || r != 1.0f || (z & 0xff)) std::abort(); add({23, h}); }
MSABI const void* n_tag(const char* name) {
  if (!std::strcmp(name, "HeroStateHitReactAction")) return msgDef + 8;
  std::abort();
}
bool fieldAlways;  // the action batch's message: every field is in its definition
MSABI const uint8_t* n_field(const uint8_t* def, uint32_t hash) {
  if (def != msgDef + 0x18 && def != msgDef + 0x28) std::abort();
  const int s = slotOf(hash);
  if (s < 0) std::abort();
  return fieldAlways || k.msgPresent[s] ? &msgSlot[s] : nullptr;
}
MSABI bool n_msgRead(void* m, uint32_t slot, void* dst, uint32_t size) {
  if (m != msg || slot > 3) std::abort();
  add({24, slot, size});
  if (!k.msgRead[slot]) return false;
  std::memcpy(dst, k.msgVals[slot], size);
  return true;
}
MSABI void n_msgBase(void* p, void* m, uint64_t turn) { if (p != proc || m != msg) std::abort(); add({25, uint32_t(turn & 0xff)}); }
MSABI const void* n_config(const void* mgr) { if (mgr != cfgMgr) std::abort(); return k.cfgPresent ? config : nullptr; }
MSABI float n_timeInState(void* s) { if (s != proc && s != drv) std::abort(); add({26}); return timeInState(); }
MSABI void n_setInt(void* g, uint32_t n, int32_t v) { if (g != graph) std::abort(); add({27, n, uint32_t(v)}); }
MSABI uint32_t* n_request(void* g, uint32_t* out, uint32_t anim, uint64_t a4, float blend, uint64_t a6) {
  if (g != graph || (a4 & 0xffffffff) || blend != -1.0f || a6) std::abort();
  add({28, anim}); *out = k.reqHandle; return out;
}
MSABI void n_setRate(void* g, float r, uint64_t z) { if (g != graph || (z & 0xff)) std::abort(); add({29, fb(r)}); }
MSABI float n_actorValue(void* a, uint32_t h, uint64_t z) { if (a != &actor || (z & 0xff)) std::abort(); add({30, h}); return actorValue(h); }
MSABI float n_graphTime(void* g, uint32_t layer) { if (g != graph || layer) std::abort(); add({31}); return graphTime(); }
MSABI void n_clock(void* s, const uint8_t* ci, uint32_t kind, float dt) { add({32, uint32_t(ci - base), kind, fb(dt)}); (void)s; }
MSABI void n_moverStop(void* m) { if (m != mover) std::abort(); add({33}); }
MSABI const void* n_entity(const uint32_t* h) { return *h == k.id ? attacker : nullptr; }
MSABI double n_entityClock(const void* e) { if (e != attacker) std::abort(); return k.clock; }
// driver
MSABI void n_initDriver(void* d) { if (d != drv) std::abort(); add({40}); }
MSABI void n_baseEnter(void* d, const void*) { if (d != drv) std::abort(); add({41}); }
MSABI void n_consume(void* b, uint32_t a, float w, uint64_t x, uint64_t y) {
  if (b != buttons || w != 0.0f || (x & 0xff) || (y & 0xff)) std::abort();
  add({42, a});
}
MSABI void n_dodgeReset(void* m) { if (m != dodge) std::abort(); add({43}); }
MSABI const void* n_proc(void* s) { (void)s; return proc; }
MSABI bool n_death(void* t, uint32_t a, uint64_t b) { if (t != tmObj || a != 0x85a6f299 || (b & 0xff)) std::abort(); add({44}); return k.death; }
MSABI bool n_swim(void* t, uint32_t a, uint64_t b, uint64_t c) { if (t != tmObj || a != 0x7855324c || (b & 0xff) || c) std::abort(); add({45}); return k.swim; }
MSABI Vec3* n_moverVel(void* m, Vec3* out, uint64_t a) { if (m != mover || (a & 0xff) != 1) std::abort(); add({46}); *out = k.moverVel; return out; }
MSABI bool n_fall(void* t, const Vec3* v, uint64_t f, const void* p) { if (t != tmObj || (f & 0xff) || p) std::abort(); add({47}); addVec(*v); return k.fall; }
MSABI bool n_tmB8(void* t) { if (t != tmObj) std::abort(); add({48}); return k.tmB8; }
MSABI bool n_strafe(void* t, const uint8_t* d) { if (t != tmObj) std::abort(); add({49, d[0x10]}); return k.strafe; }
MSABI bool n_animTransition(void* d, const TransitionWindow* w, uint32_t allow, const uint8_t* q) {
  if (d != drv) std::abort();
  add({50, allow});
  const uint32_t* ww = reinterpret_cast<const uint32_t*>(w);
  for (int i = 0; i < 12; ++i) add({ww[i]});
  for (int i = 0; i < 0x10; ++i) add({q[i]});
  for (int i = 0x14; i < 0x24; ++i) add({q[i]});
  add({uint32_t(q[0x24]), uint32_t(q[0x25] & 1)});
  return k.anim;
}
MSABI bool n_requestTransition(void* d, const uint8_t* cls, const uint8_t* data) {
  if (d != drv) std::abort();
  add({51, uint32_t(cls - base), get<uint32_t>(data, 0x24)}); return k.recover;
}
MSABI bool n_idle(void* t, uint64_t a1, uint64_t a2, uint64_t a3, uint64_t a4, int32_t a5, const void* a6, float a7, uint64_t a8,
                  uint64_t a9, uint64_t a10, uint64_t a11, float a12, uint64_t a13) {
  if (t != tmObj || (a1 & 0xff) != 1 || (a2 & 0xff) || (a3 & 0xff) || (a4 & 0xff) || a5 != -1 || a6 || a7 != 1.0f ||
      (a8 & 0xff) || (a9 & 0xff) || (a10 & 0xff) || (a11 & 0xff) || a12 != 0.0f || (a13 & 0xff))
    std::abort();
  add({52}); return k.idle;
}
MSABI void n_immunityOff(void* h, uint32_t b) { if (h != health) std::abort(); add({53, b}); }
MSABI void n_immunityOn(void* h, uint32_t b) { if (h != health) std::abort(); add({54, b}); }
MSABI void n_baseLocalExit(void* d, const void*, const void*) { if (d != drv) std::abort(); add({55}); }
MSABI void n_clipFacing(void* g, uint8_t* out) {
  if (g != graph) std::abort();
  add({56}); std::memcpy(out + 4, &k.facing.rot, 16); std::memcpy(out + 0x14, &k.facing.dir, 12);
}
MSABI void n_facingRequest(void* g, Vec3* out, const uint8_t* q) {
  if (g != graph) std::abort();
  add({57});
  for (int i = 0; i < 0x1b; ++i) add({q[i]});
  *out = k.facingOut;
}
MSABI void n_trackFacing(void* a, Vec3* v, Vec3* f, uint64_t, uint64_t, uint64_t, uint64_t, float x, uint64_t) {
  if (a != &actor || x != FloatFromBits(0x3f333333)) std::abort();
  add({58}); addVec(*v); addVec(*f);
  v->x = float(sf(v->x) + k.trackDelta.x);
}
MSABI void n_dropDir(void* a, const Vec3* v) { if (a != &actor) std::abort(); add({59}); addVec(*v); }
MSABI bool n_dropEdge(void* a, void*, void*, float m, float d) {
  if (a != &actor || m != 1.0f || d != 1.25f) std::abort();
  add({60}); return k.dropEdge;
}
MSABI const Vec3* n_actorPos(void*) { return reinterpret_cast<const Vec3*>(&actorXf.r[3]); }
MSABI Vec3* n_rider(void* r, Vec3* out, const Vec3*, const Vec3* v) { if (r != rider) std::abort(); add({61}); addVec(*v); *out = riderDir(*v); return out; }
MSABI void n_windowReset(void* a, void* w, uint64_t z) { if (a != &actor || w != drv + 0x140 || (z & 0xff)) std::abort(); add({62}); }
MSABI void n_msgSet(void* m, uint32_t slot, const uint8_t* v, uint32_t size) {
  (void)m; add({63, slot, size}); for (uint32_t i = 0; i < size; ++i) add({v[i]});
}
MSABI void n_sendA(void* d, void*) { if (d != drv) std::abort(); add({64}); }
MSABI float n_since(void* d) { if (d != drv) std::abort(); add({65}); return k.since; }
MSABI void n_updateDir(void*, void*, void*) { add({66}); }
MSABI void n_msgTime(void* d, void*, float t) { if (d != drv || t != FloatFromBits(0x3d4ccccd)) std::abort(); add({67}); }
MSABI void n_sendUpdate(void* d, void*) { if (d != drv) std::abort(); add({68}); }

// ---- port side
struct ProcEnv final : HitReactProcEnv {
  void InitProcessor() override { add({1}); }
  void ProcFlags(uint32_t f) override { add({2, f}); }
  uint32_t StateId() override { return k.id; }
  void StateOnEnter() override { add({3}); }
  void GraphRestart() override { add({4}); }
  uint32_t ElevationValue(int8_t i) override { return get<uint32_t>(elevArr, uint32_t(int32_t(i) * 4)); }
  void SetGraphVar(uint32_t n, uint32_t v) override { add({5, n, v}); }
  void ActorFlag11() override { add({6}); }
  bool HasCondition() override { return k.condition; }
  void ConditionApply(int8_t i) override { add({7, uint32_t(int32_t(i))}); }
  void Lock60Hold() override { add({8}); }
  void CombatKnockdown() override { add({9}); }
  uint32_t HandleId(const uint8_t* h) override { add({10, get<uint32_t>(h, 0), get<uint32_t>(h, 4)}); return k.attackerId; }
  bool EnviroLock(uint32_t id) override { if (!k.enviro) return false; add({11, id}); return true; }
  void MoverFlag20() override { put<uint32_t>(mover, 0x77c, get<uint32_t>(mover, 0x77c) | 0x20); }
  void MacroSet(uint32_t b) override { add({13, b}); }
  void CameraGroupEnter(const uint8_t* h) override {
    if (!k.group) return;
    add({16, get<uint64_t>(h, 0) != 0, k.id, get<uint32_t>(clipObj, 0)});
  }
  void StartedEvent(int32_t level) override {
    add({17, 0xe7481ee0, k.id});
    put<int32_t>(eventBuf, 0x138, level);
    put<uint64_t>(eventBuf, 8, get<uint64_t>(eventBuf, 8) | 0x200);
    put<uint64_t>(eventBuf, 0x18, get<uint64_t>(eventBuf, 0x18) | 0x200);
  }
  void BaseOnExit() override { add({18}); }
  void ConditionRemove(int8_t i) override { if (k.condition) add({19, uint32_t(int32_t(i))}); }
  void EnviroUnlock(uint32_t id) override { if (k.enviro) add({12, id}); }
  void ActorFlag11Clear() override { add({20}); }
  void Actor347b610() override { add({21}); }
  void MacroClear(uint32_t b) override { add({14, b}); }
  void CameraGroupLeave() override { if (k.group) add({22}); }
  void ReleaseClip(uint32_t h) override { add({23, h}); }
  void ReleaseHeadClip(uint32_t) override { std::abort(); }
  bool MessageIsAction() override { return k.isAction; }
  bool MessageField(uint32_t hash, void* dst, uint32_t size) override {
    const int s = slotOf(hash);
    if (!k.msgPresent[s]) return false;
    add({24, uint32_t(s), size});
    if (!k.msgRead[s]) return false;
    std::memcpy(dst, k.msgVals[s], size);
    return true;
  }
  bool MessageDirty(uint32_t hash) override { const int s = slotOf(hash); return k.msgPresent[s] && msg[0x410 + s]; }
  void MessageBase(uint8_t turn) override { add({25, turn}); }
  void HeroMessage() override { std::abort(); }
  const HeroReactConfig* ReactConfig() override {
    return k.cfgPresent ? reinterpret_cast<const HeroReactConfig*>(config) : nullptr;
  }
  bool ReactTagWaits() override {
    if (!k.reactTag || reactTag[0x5d]) return false;
    add({26});
    if (timeInState() > 0.5f) return false;
    add({15});
    return k.tagResolves;
  }
  float TimeInState() override { add({26}); return timeInState(); }
  float StateClockNow() override { return float(k.clock); }
  uint32_t DirectionVar() override { return ts::Oracle::get().fn<uint32_t (MSABI *)(const char*, uint32_t)>(0x307b620)("Direction", 0xedb88320); }
  void SetGraphInt(uint32_t n, int32_t v) override { add({27, n, uint32_t(v)}); }
  uint32_t GraphRequest(uint32_t anim) override { add({28, anim}); return k.reqHandle; }
  bool ClipLive(uint32_t h) override { return h == k.reqHandle && k.clipLive; }
  void SetGraphRate(float r) override { add({29, fb(r)}); }
  float ActorValue(uint32_t h) override { add({30, h}); return actorValue(h); }
  float GraphTime() override { add({31}); return graphTime(); }
  void Clock(float dt) override { add({32, 0xb231600, 0, fb(float(sf(dt) * get<float>(proc, 0x18)))}); }
  bool MoverF150() override { return mover[0x150]; }
  void MoverStop() override { add({33}); }
} procEnv;

struct DrvEnv final : HitReactDriverEnv {
  void InitDriver() override { add({40}); }
  void BaseOnEnter() override { add({41}); }
  const Mat4& Transform() override { return actor.xf ? *actor.xf : ts::Oracle::get().exe.ref<Mat4>(0xa019980); }
  float MoverGroundGap() override { return get<float>(mover, 0x6dc); }
  void Combat744() override { put<uint32_t>(combat, 0x744, get<uint32_t>(combat, 0x744) | 0x44); }
  void Consume(uint32_t a) override { add({42, a}); }
  void DodgeReset() override { add({43}); }
  const HitReactProc& Proc() override { return *reinterpret_cast<const HitReactProc*>(proc); }
  bool GraphA0() override { return graph[0xa0] & 1; }
  bool GraphA8() override { return graph[0xa8] & 1; }
  bool Death() override { add({44}); return k.death; }
  bool Swim() override { add({45}); return k.swim; }
  Vec3 MoverVelocity() override { add({46}); return k.moverVel; }
  bool Fall(const Vec3& v) override { add({47}); addVec(v); return k.fall; }
  bool TmB8() override { add({48}); return k.tmB8; }
  float DefaultWindow() override { return ts::Oracle::get().exe.ref<float>(0x99e7ab4); }
  float GraphTime() override { add({31}); return graphTime(); }
  bool Alerted() override { return get<int32_t>(aim, 0x68) != 0; }
  bool StrafeStand(bool a) override { add({49, a}); return k.strafe; }
  bool AnimTransition(const TransitionWindow& w, uint32_t allow, const AnimTransitionRequest& q) override {
    add({50, allow});
    const uint32_t* ww = reinterpret_cast<const uint32_t*>(&w);
    for (int i = 0; i < 12; ++i) add({ww[i]});
    const uint8_t* qq = reinterpret_cast<const uint8_t*>(&q);
    for (int i = 0; i < 0x10; ++i) add({qq[i]});
    for (int i = 0x14; i < 0x24; ++i) add({qq[i]});
    add({uint32_t(qq[0x24]), uint32_t(qq[0x25] & 1)});
    return k.anim;
  }
  const HeroReactLevelData* ProcLevelData() override {
    return HitReactProcLevelData(*reinterpret_cast<const HitReactProc*>(proc), procEnv);
  }
  bool RequestRecover(uint32_t anim) override { add({51, 0xb231c00, anim}); return k.recover; }
  bool Idle() override { add({52}); return k.idle; }
  bool HasHealth() override { return k.health; }
  void Immunity(uint32_t b, bool on) override { add({on ? 54u : 53u, b}); }
  void BaseLocalOnExit() override { add({55}); }
  float ActorValue(uint32_t h) override { add({30, h}); return actorValue(h); }
  GraphRootMotion RootMotion() override { return get<GraphRootMotion>(graph, 0x53c); }
  GraphFacing ClipFacing() override { add({56}); return k.facing; }
  float FacingTurnLimit() override { return ts::Oracle::get().exe.ref<float>(0x99e7e08); }
  Vec3 FacingRequest(const GraphFacingRequest& q) override {
    add({57});
    uint8_t b[0x1b];
    std::memcpy(b, &q.dir, 12);
    std::memcpy(b + 12, &q.rate, 4);
    std::memcpy(b + 16, &q.f10, 4);
    std::memcpy(b + 20, &q.f14, 4);
    std::memcpy(b + 24, &q.f18, 2);
    b[26] = q.f1a;
    for (int i = 0; i < 0x1b; ++i) add({b[i]});
    return k.facingOut;
  }
  void TrackFacing(Vec3* v, Vec3* f) override { add({58}); addVec(*v); addVec(*f); v->x = float(sf(v->x) + k.trackDelta.x); }
  void DropoffDirection(const Vec3& v) override { add({59}); addVec(v); }
  bool DropEdge() override { add({60}); return k.dropEdge; }
  void Clock(int32_t kind, float dt) override { add({32, 0xb231a00, uint32_t(kind), fb(dt)}); }
  Vec3 RiderDir(const Vec3& v) override { add({61}); addVec(v); return riderDir(v); }
  void DropoffOverride(const Vec3& d) override { put(dropoff, 0x490, d); dropoff[0x49c] = 1; }
  void WindowReset() override { add({62}); }
  void SendAction(const Vec3& vel, const Vec3& facing, uint8_t turn) override {
    add({63, 0, 12}); for (int i = 0; i < 12; ++i) add({reinterpret_cast<const uint8_t*>(&vel)[i]});
    add({63, 1, 12}); for (int i = 0; i < 12; ++i) add({reinterpret_cast<const uint8_t*>(&facing)[i]});
    add({63, 2, 1, turn});
    add({64});
  }
  void Combat348() override {}
  float TimeInState() override { add({26}); return timeInState(); }
  float TimeSinceMessage() override { add({65}); return k.since; }
  void SendUpdate() override { add({66}); add({67}); add({68}); }
} drvEnv;

void randomState(uint8_t* p, size_t n) { for (size_t i = 0; i < n; i += 8) { const uint64_t v = next(); std::memcpy(p + i, &v, std::min<size_t>(8, n - i)); } }

HitReactRequest randomRequest() {
  HitReactRequest r;
  randomState(reinterpret_cast<uint8_t*>(&r), sizeof r);
  const uint64_t h = chance(30) ? 0 : next();
  std::memcpy(r.attacker, &h, 8);
  const Vec3 m = chance(60) ? Vec3{0, 0, 0} : vec(-2, 2);
  std::memcpy(r.motion, &m, 12);
  const uint32_t anims[] = {0x30812e58, 0x41b07f54, 0x3032e00f, 0x0c29eda0};
  const uint32_t a = anims[next() % 4];
  std::memcpy(r.anim, &a, 4);
  const uint32_t tags[] = {0x3444af63, 0xa97bead5, 0xeef2044b, 0x13eb3383};
  std::memcpy(r.dirTag, &tags[next() % 4], 4);
  const Vec3 d = chance(10) ? Vec3{0, 0, 0} : chance(90) ? unit() : vec(-2, 2);
  std::memcpy(r.dir, &d, 12);
  r.f4b = chance(50) ? 0xff : uint8_t(next() % 8);
  r.elevation = int8_t(chance(30) ? -1 : int(next() % 4));
  r.level = int8_t(2 + next() % 6);
  return r;
}

void randomWorld() {
  k.condition = chance(70); k.enviro = chance(30); k.cfgPresent = chance(90); k.reactTag = chance(20);
  reactTag[0x5d] = uint8_t(chance(50)); k.tagResolves = chance(50); k.clipLive = chance(85); k.death = chance(5);
  k.swim = chance(5); k.fall = chance(20); k.tmB8 = chance(5); k.strafe = chance(30); k.anim = chance(30);
  k.recover = chance(70); k.idle = chance(60); k.dropEdge = chance(20); k.group = chance(50); k.isAction = chance(50);
  k.health = chance(90);
  for (int i = 0; i < 4; ++i) {
    k.msgPresent[i] = chance(80); k.msgRead[i] = chance(70); msg[0x410 + i] = uint8_t(chance(60));
    for (int j = 0; j < 3; ++j) k.msgVals[i][j] = val(-3, 3);
  }
  std::memcpy(&k.msgVals[3][0], (const uint8_t[4]){uint8_t(next() % 4), 0, 0, 0}, 4);
  k.id = uint32_t(next()); k.attackerId = uint32_t(next()); k.curHandle = 0x5555; k.reqHandle = 0x7777;
  k.actorValues[0] = chance(20) ? -1.0f : uni(0, 1.5f); k.actorValues[1] = uni(-1, 2);
  k.actorValues[2] = chance(30) ? -1.0f : uni(0, 1.5f); k.actorValues[3] = val(-1, 2);
  for (float& t : k.times) t = uni(0, 2);
  for (float& t : k.tis) t = chance(10) ? 0.5f : uni(0, 1);
  k.timeAt = k.tisAt = 0;
  k.since = uni(0, 0.5f);
  k.clock = 100.0 + uni(0, 50);
  k.facing = {{val(-0.1f, 0.1f), val(-0.5f, 0.5f), val(-0.1f, 0.1f), val(0.8f, 1.0f)}, chance(10) ? Vec3{0, 0, 0} : vec(-1, 1)};
  if (chance(30)) k.facing.rot = {0, 0, 0, 1};
  k.moverVel = vec(-10, 10);
  k.facingOut = unit();
  k.trackDelta = {chance(80) ? 0.0f : uni(-1, 1), 0, 0};
  k.riderOff = chance(80) ? Vec3{0, 0, 0} : Vec3{uni(-0.1f, 0.1f), 0, uni(-0.1f, 0.1f)};
  // actor transform: a rotation about Y, sometimes tilted
  const float a = uni(-3.14f, 3.14f);
  actorXf = Mat4{{{std::cos(a), 0, -std::sin(a), 0}, {0, 1, 0, 0}, {std::sin(a), 0, std::cos(a), 0}, {uni(-50, 50), uni(0, 30), uni(-50, 50), 1}}};
  if (chance(10)) actorXf.r[1] = {uni(-0.2f, 0.2f), 1, uni(-0.2f, 0.2f), 0};
  actor.xf = chance(97) ? &actorXf : nullptr;
  actor.count = uint16_t(chance(50) ? 0 : 2);
  put<float>(mover, 0x6dc, val(-0.5f, 0.5f));
  mover[0x150] = uint8_t(chance(50));
  graph[0xa0] = uint8_t(next()); graph[0xa8] = uint8_t(next());
  put(graph, 0x53c, Quat{val(-0.1f, 0.1f), val(-0.3f, 0.3f), val(-0.1f, 0.1f), val(0.9f, 1)});
  put(graph, 0x54c, chance(10) ? Vec3{0, 0, 0} : vec(-0.3f, 0.3f));
  put<int32_t>(aim, 0x68, chance(50) ? 0 : 1);
  for (int i = 0; i < 16; ++i) put<uint32_t>(elevArr, uint32_t(4 * i), uint32_t(next()));
  for (size_t i = 8; i < sizeof config; i += 4) put<float>(config, uint32_t(i), val(0, 2));
}

void cacheSet() {
  put(cache, 0x50, (void*)graph);
  put(cache, 0x60, (void*)lock60);
  put(cache, 0x68, (void*)buttons);
  put(cache, 0x90, k.health ? (void*)health : nullptr);
  put(cache, 0xa8, (void*)macro);
  put(cache, 0xb8, (void*)tmObj);
  put(cache, 0xd0, (void*)combatD0);
  put(cache, 0xd8, (void*)combat);
  put(cache, 0xe8, (void*)dropoff);
  put(cache, 0xf8, (void*)mover);
  put(cache, 0x110, k.group ? (void*)group : nullptr);
  put(cache, 0x128, (void*)aim);
  put(cache, 0x168, (void*)dodge);
  put(cache, 0x348, (void*)nullptr);
  put(proc, 0, (void*)procVt);
  put(proc, 0x10, (void*)&actor);
  put(proc, 0xf0, (void*)cache);
  put(drv, 0, (void*)drvVt);
  put(drv, 0x10, (void*)&actor);
  put(drv, 0x48, (void*)proc);
  put(drv, 0x110, (void*)tmObj);
  put(drv, 0x128, (void*)cache);
  put(drv, 0xf8, (void*)(msgDef + 8));
  proc[0x25] = 1;  // the batches' gate: active, not paused
  drv[0x25] = 1;
  // processor state as after vf10: the phase's time source is the actor clock (bit 3), its handle the state id
  proc[0x102] = uint8_t((proc[0x102] & 0xf1) | 8);
  put<uint32_t>(proc, 0x108, k.id);
  put<float>(proc, 0x18, uni(0.5f, 1.5f));
  if (chance(50)) put<uint32_t>(proc, 0x138, 0x80000001);
  put<uint32_t>(proc, 0x13c, chance(50) ? 0x80000001 : 0);
  proc[0x100] = uint8_t(chance(80) ? 1 : chance(50) ? 0 : 3);
  proc[0x141] &= uint8_t(chance(90) ? 0xfb : 0xff);
}

enum Fn { kPReset, kPEnter, kPExit, kPMessage, kPLevel, kPPhase, kPBatch, kDReset, kDEnter, kDCheck, kDExit, kDVf19,
          kDMotion, kDAction, kDUpdate, kFns };

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 200000;
  base = &o.exe.ref<uint8_t>(0);
  o.exe.ref<Mat4>(0xa019980) = Mat4{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
  o.exe.ref<uint32_t>(0xb220430) = 0;  // mode A
  put(elevTable, 0x20, (void*)elevArr);
  o.exe.ref<void*>(0x9e9ba70) = elevTable;
  put(msg, 0, (void*)(msgDef + 8));
  put(msgDef + 8, 0, (void*)nullptr);
  const std::pair<uint32_t, const void*> patches[] = {
      {0x119deb0, (const void*)n_init},        {0x119e120, (const void*)n_procFlags},   {0x29ba730, (const void*)n_stateId},
      {0x3673ab0, (const void*)n_stateEnter},  {0x28cb150, (const void*)n_restart},     {0x28ce990, (const void*)n_setVar},
      {0xf12750, (const void*)n_flag11},       {0x29bea20, (const void*)n_comp58},      {0x29bd860, (const void*)n_comp80},
      {0x346f500, (const void*)n_condApply},   {0x34d2e50, (const void*)n_handleId},    {0x2be4170, (const void*)n_enviroComp},
      {0x2bd6dd0, (const void*)n_enviroLock},  {0x2bd7490, (const void*)n_enviroUnlock}, {0x28d2480, (const void*)n_handleGet},
      {0x28b6720, (const void*)n_lookup},      {0x34d2d20, (const void*)n_resolve},     {0x103bb90, (const void*)n_groupEnter},
      {0x2a3eea0, (const void*)n_event},       {0x3674a80, (const void*)n_baseExit},    {0x346f230, (const void*)n_condRemove},
      {0xf12870, (const void*)n_flag11Clear},  {0x347b610, (const void*)n_347b610},     {0x103c310, (const void*)n_groupLeave},
      {0x28cadb0, (const void*)n_release},     {0x3505f00, (const void*)n_tag},         {0x3093b20, (const void*)n_field},
      {0x35051c0, (const void*)n_msgRead},     {0x3674ba0, (const void*)n_msgBase},     {0x107df20, (const void*)n_config},
      {0x3673d70, (const void*)n_timeInState}, {0x28ceaf0, (const void*)n_setInt},      {0x28c7080, (const void*)n_request},
      {0x28ce590, (const void*)n_setRate},     {0x3256ed0, (const void*)n_actorValue},  {0x28cc750, (const void*)n_graphTime},
      {0x29ba030, (const void*)n_clock},       {0x3514aa0, (const void*)n_moverStop},   {0x28a8970, (const void*)n_entity},
      {0x28a5340, (const void*)n_entityClock}, {0x119f2a0, (const void*)n_initDriver},  {0x3678b70, (const void*)n_baseEnter},
      {0x1056b90, (const void*)n_consume},     {0x108a5f0, (const void*)n_dodgeReset},  {0x3674340, (const void*)n_proc},
      {0x11a0420, (const void*)n_animTransition}, {0x119fac0, (const void*)n_requestTransition},
      {0xee5d60, (const void*)n_immunityOff},  {0xee6940, (const void*)n_immunityOn},   {0x119f330, (const void*)n_baseLocalExit},
      {0x28ccad0, (const void*)n_clipFacing},  {0x28c8f30, (const void*)n_facingRequest}, {0xf31e30, (const void*)n_trackFacing},
      {0xf0cb50, (const void*)n_dropDir},      {0xf0c660, (const void*)n_dropEdge},     {0x29ba760, (const void*)n_actorPos},
      {0x3533ae0, (const void*)n_rider},       {0x14563e0, (const void*)n_windowReset}, {0x3505730, (const void*)n_msgSet},
      {0x3678bf0, (const void*)n_sendA},       {0x3678de0, (const void*)n_since},       {0x3536d00, (const void*)n_updateDir},
      {0x3678d40, (const void*)n_msgTime},     {0x3678e20, (const void*)n_sendUpdate},
  };
  for (auto [rva, fn] : patches) o.exe.patch_jump(rva, fn);
  procVt[0xa0 / 8] = o.exe.at(0x11c7fe0);
  procVt[0xa8 / 8] = o.exe.at(0x11c8050);
  procVt[0xb0 / 8] = o.exe.at(0x11c8080);
  drvVt[0x98 / 8] = o.exe.at(0x11c9c20);
  drvVt[0xa0 / 8] = o.exe.at(0x11c9d10);
  tmVt[0x6f8 / 8] = (void*)n_death;
  tmVt[0x700 / 8] = (void*)n_swim;
  tmVt[0xb0 / 8] = (void*)n_fall;
  tmVt[0xb8 / 8] = (void*)n_tmB8;
  tmVt[0x6f0 / 8] = (void*)n_strafe;
  tmVt[0x68 / 8] = (void*)n_idle;
  put(tmObj, 0, (void*)tmVt);
  lockVt[0x58 / 8] = (void*)n_lock60;
  put(lock60, 0, (void*)lockVt);
  combatVt[0xc8 / 8] = (void*)n_combatKd;
  put(combatD0, 0, (void*)combatVt);
  macroVt[0x50 / 8] = (void*)n_macroSet;
  macroVt[0x58 / 8] = (void*)n_macroClear;
  put(macro, 0, (void*)macroVt);
  moverVt[0x80 / 8] = (void*)n_moverVel;
  put(mover, 0, (void*)moverVt);

  auto o_pReset = o.fn<MSABI void (*)(void*)>(0x11c7a00);
  auto o_pEnter = o.fn<MSABI void (*)(void*, const void*)>(0x11c7a90);
  auto o_pExit = o.fn<MSABI void (*)(void*, const void*)>(0x11c7e40);
  auto o_pMessage = o.fn<MSABI void (*)(void*, const void*)>(0x11c7db0);
  auto o_pLevel = o.fn<MSABI const void* (*)(void*)>(0x11c7fe0);
  auto o_pPhase = o.fn<MSABI void (*)(void*)>(0x11c8080);
  auto o_pBatch = o.fn<MSABI void (*)(void* const*, int32_t, float, float)>(0x11c8780);
  auto o_dReset = o.fn<MSABI void (*)(void*)>(0x11c9600);
  auto o_dEnter = o.fn<MSABI void (*)(void*, const void*)>(0x11c9650);
  auto o_dCheck = o.fn<MSABI bool (*)(void*)>(0x11c9910);
  auto o_dExit = o.fn<MSABI void (*)(void*, const void*, const void*)>(0x11c9890);
  auto o_dVf19 = o.fn<MSABI void (*)(void*)>(0x11c9c20);
  auto o_dMotion = o.fn<MSABI void (*)(void*, float, Vec3*, Vec3*, uint8_t*)>(0x11c9d10);
  auto o_dAction = o.fn<MSABI void (*)(void* const*, int32_t, float, float)>(0x11ca560);
  auto o_dUpdate = o.fn<MSABI void (*)(void* const*, int32_t, float, float)>(0x11ca5d0);
  static const char* names[kFns] = {"proc vf10", "proc OnEnter", "proc OnExit", "proc vf15", "proc vf20", "proc vf22",
                                    "proc batch", "drv vf10", "drv OnEnter", "drv CheckTransitions", "drv OnExit",
                                    "drv vf19", "drv vf20 motion", "drv action batch", "drv update batch"};
  alignas(16) static uint8_t procE[sizeof proc], drvE[sizeof drv], procP[sizeof proc], drvP[sizeof drv], moverP[sizeof mover],
      moverE[sizeof mover], mover0[sizeof mover], combat0[sizeof combat], combatE[sizeof combat], ev0[sizeof eventBuf],
      evE[sizeof eventBuf], drop0[sizeof dropoff], dropE[sizeof dropoff];
  uint64_t checks = 0, fails = 0, trues = 0;
  for (int i = 0; i < n; ++i) {
    for (int f = 0; f < kFns; ++f) {
      randomWorld();
      randomState(proc, sizeof proc);
      randomState(drv, sizeof drv);
      cacheSet();
      const HitReactRequest req = randomRequest();
      const float dt = uni(0, 0.05f);
      if (f == kPEnter) k.condition = true;
      if (f != kDExit) { k.health = true; put(cache, 0x90, (void*)health); }
      fieldAlways = f == kDAction;
      put(msg, 0, (void*)(k.isAction ? msgDef + 8 : msgDef + 0x18));
      put<uint64_t>(reactTag, 0x48, 0xfeedface12345678ull);
      if (chance(50)) put<float>(drv, 0x15c, FloatFromBits(0x7149f2ca));
      const float dtP = float(sf(dt) * get<float>(f == kPBatch ? proc : drv, 0x18));
      std::memcpy(procP, proc, sizeof proc); std::memcpy(drvP, drv, sizeof drv);
      std::memcpy(mover0, mover, sizeof mover); std::memcpy(combat0, combat, sizeof combat);
      std::memcpy(ev0, eventBuf, sizeof eventBuf); std::memcpy(drop0, dropoff, sizeof dropoff);
      calls[0].clear(); calls[1].clear();
      const Case k0 = k;
      // the exe
      side = 1;
      bool eret = false;
      const void* elevel = nullptr;
      Vec3 evel{}, efacing = {1, 2, 3};
      uint8_t eturn = 0xcc;
      void* const one[1] = {proc};
      void* const oneD[1] = {drv};
      switch (f) {
        case kPReset: o_pReset(proc); break;
        case kPEnter: o_pEnter(proc, &req); break;
        case kPExit: o_pExit(proc, nullptr); break;
        case kPMessage: o_pMessage(proc, msg); break;
        case kPLevel: elevel = o_pLevel(proc); break;
        case kPPhase: o_pPhase(proc); break;
        case kPBatch: o_pBatch(one, 1, dt, 0.0f); break;
        case kDReset: o_dReset(drv); break;
        case kDEnter: o_dEnter(drv, &req); break;
        case kDCheck: eret = o_dCheck(drv); break;
        case kDExit: o_dExit(drv, nullptr, nullptr); break;
        case kDVf19: o_dVf19(drv); break;
        case kDMotion: o_dMotion(drv, dt, &evel, &efacing, &eturn); break;
        case kDAction: o_dAction(oneD, 1, dt, 0.0f); break;
        case kDUpdate: o_dUpdate(oneD, 1, dt, 0.0f); break;
      }
      std::memcpy(procE, proc, sizeof proc); std::memcpy(drvE, drv, sizeof drv);
      std::memcpy(moverE, mover, sizeof mover); std::memcpy(combatE, combat, sizeof combat);
      std::memcpy(evE, eventBuf, sizeof eventBuf); std::memcpy(dropE, dropoff, sizeof dropoff);
      // the port on the same start
      std::memcpy(proc, procP, sizeof proc); std::memcpy(drv, drvP, sizeof drv);
      std::memcpy(mover, mover0, sizeof mover); std::memcpy(combat, combat0, sizeof combat);
      std::memcpy(eventBuf, ev0, sizeof eventBuf); std::memcpy(dropoff, drop0, sizeof dropoff);
      k = k0;
      side = 0;
      auto& P = *reinterpret_cast<HitReactProc*>(proc);
      auto& D = *reinterpret_cast<HitReactDriver*>(drv);
      bool pret = false;
      const void* plevel = nullptr;
      Vec3 pvel{}, pfacing = {1, 2, 3};
      uint8_t pturn = 0xcc;
      try {
        switch (f) {
          case kPReset: HitReactProcReset(P, procEnv); break;
          case kPEnter: HitReactProcOnEnter(P, req, procEnv); break;
          case kPExit: HitReactProcOnExit(P, procEnv); break;
          case kPMessage: HitReactProcMessage(P, procEnv); break;
          case kPLevel: plevel = HitReactProcLevelData(P, procEnv); break;
          case kPPhase: HitReactProcPhase(P, procEnv); break;
          case kPBatch: HitReactProcBatch(P, dt, procEnv); break;
          case kDReset: HitReactDriverReset(D, drvEnv); break;
          case kDEnter: HitReactDriverOnEnter(D, req, drvEnv); break;
          case kDCheck: pret = HitReactCheckTransitions(D, drvEnv); break;
          case kDExit: HitReactDriverOnExit(D, drvEnv); break;
          case kDVf19: HitReactDriverImmunity(D, drvEnv); break;
          case kDMotion: HitReactMotion(D, &pvel, &pfacing, &pturn, drvEnv); break;
          case kDAction: HitReactDriverAction(D, dtP, drvEnv); break;
          case kDUpdate: HitReactDriverUpdate(D, dtP, drvEnv); break;
        }
      } catch (const std::logic_error&) {
        continue;  // the death ragdoll phase: thrown by the port, not compared
      }
      checks += 6;
      bool bad = false;
      if (calls[0] != calls[1]) bad = true;
      if (pret != eret || plevel != elevel) bad = true;
      if (std::memcmp(proc, procE, sizeof proc) || std::memcmp(drv, drvE, sizeof drv)) bad = true;
      if (std::memcmp(mover, moverE, sizeof mover) || std::memcmp(combat, combatE, sizeof combat)) bad = true;
      if (std::memcmp(eventBuf, evE, sizeof eventBuf) || std::memcmp(dropoff, dropE, sizeof dropoff)) bad = true;
      if (f == kDMotion && (std::memcmp(&pvel, &evel, 12) || std::memcmp(&pfacing, &efacing, 12) || pturn != eturn)) bad = true;
      if (bad && fails++ < 6) {
        std::printf("FAIL %s case %d (ret %d/%d)\n", names[f], i, pret, eret);
        if (getenv("DUMP")) {
          for (int s = 0; s < 2; ++s) { std::printf(s ? " exe:" : "port:"); for (uint32_t x : calls[s]) std::printf(" %x", x); std::printf("\n"); }
          for (size_t b = 0; b < sizeof proc; ++b) if (proc[b] != procE[b]) std::printf("  proc +%zx port %02x exe %02x\n", b, proc[b], procE[b]);
          for (size_t b = 0; b < sizeof drv; ++b) if (drv[b] != drvE[b]) std::printf("  drv +%zx port %02x exe %02x\n", b, drv[b], drvE[b]);
          if (f == kDMotion) std::printf("  vel port %08x %08x %08x exe %08x %08x %08x facing port %08x %08x %08x exe %08x %08x %08x turn %d %d\n",
                                        fb(pvel.x), fb(pvel.y), fb(pvel.z), fb(evel.x), fb(evel.y), fb(evel.z), fb(pfacing.x),
                                        fb(pfacing.y), fb(pfacing.z), fb(efacing.x), fb(efacing.y), fb(efacing.z), pturn, eturn);
        }
      }
      trues += eret;
      counts[f]++;
    }
  }
  std::printf("hit_react_state_oracle: %llu checks, %llu mismatches; %llu CheckTransitions true\n",
              (unsigned long long)checks, (unsigned long long)fails, (unsigned long long)trues);
  return fails ? 1 : 0;
}
