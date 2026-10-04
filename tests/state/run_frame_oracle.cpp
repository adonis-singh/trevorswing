// Oracle test of HeroStateRunLocal phase A 0x1308910, one Run frame (port/state/run.cpp RunFrame), and of the
// driver's refresh vf25 0x1304100, processor copy vf26 0x1304160, activation vf10 0x13022e0, OnEnter vf11 0x13027c0
// and OnExit vf13 0x1302bf0 (RunRefresh / RunSyncProc / RunActivate / RunEnter / RunExit), from Spider-Man2.exe.
// The lifecycle's callees (InitDriver, message types, subscriptions, base OnEnter / OnExit, timers, HTT blends,
// the mover manager, IsA, the OnEnter direction) are stubs; its memory writes (run active, graph +0x48, aim, the
// restart globals) are compared. The driver gets a vtable whose vf22 / vf23 are the exe's 0x13030c0 / 0x1303ab0 and whose other
// slots are stubs; every other callee that reads game objects is patched to a stub (component tick, actor matrix,
// LiftFeet, input, time in state / phase, Mary Jane check, goto, stick gate, avoid bump, wall component, wall contact end, vf24,
// obstacle push, message members and send, traversal config, timer callbacks, sprinting, effect, and vf22/vf23's
// own callees, 0x1309840's callees, the phase machine vf110's clip lookup / graph queries / HasCombat). RunSpeed,
// 0x1309840, 0x1306c60, 0x1306610, the math, vf22/vf23 and vf110 with vf160/vf170/vf190 run as exe code; a
// fake TEB marks the guarded statics as initialised. Compares the driver, the mover, the sent message
// and an ordered log of every stub call with its arguments.
// Needs the game files. Usage: state_run_frame_oracle <recordings> <test set> [cases]
#include <asm/prctl.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <vector>

#include "msm2/state_run.h"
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

float val(Rng& r, float a, float b) {
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 1e-4f, 0.001f, 0.01f, 0.2f, 1e30f, INFINITY, -INFINITY, NAN, -NAN};
  return r.chance(4) ? k[r.next() % std::size(k)] : r.uni(a, b);
}

Vec3 vec(Rng& r, float l) {
  if (r.chance(4)) return {val(r, -1, 1), val(r, -1, 1), val(r, -1, 1)};
  if (r.chance(4)) return {0, 0, 0};
  return {r.uni(-l, l), r.uni(-l, l), r.uni(-l, l)};
}

Vec3 unit(Rng& r) {
  Vec3 v{r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)};
  const float l = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
  return l > 1e-3f ? Vec3{v.x / l, v.y / l, v.z / l} : Vec3{0, 0, 1};
}

enum Ev : uint8_t {
  eTick = 1, eLift, eTimes, eEvTime, eGaitVar, eGaitIdx, eInput, eTis, eMj, eTip, eAge, eGoto, eGate, eEntity, eAngles, eFxBlocked,
  eBump, eWallComp, eWallOk, eWallPoint, eWallEnded, eDrift, ePush, eSend, eTrav, eForced, eTimers, eSprint, eWant, eEffect, eCam, eGraph, eReq, eVel,
  eComp, eStick, eMag, eHalf, eMod, eMode, e150, eBtn, eTracker, eTblOverride, eTblMgr, eFull, eCut, eEnd1, eEnd2,
  eAvail, eResolve, eReady, eRelease, eVar, eEnum, eCombat, eInitDrv, eMsgType, eDriftHandle, eSubscribe, eBaseEnter,
  eForcedOn, eTimersOn, eTimerTag, eBaseExit, eReleaseDrift, eHtt, eMmExit, eExitComp, eMotionClip
};

struct Log {
  std::vector<uint8_t> b;
  void add(Ev e, const void* p = nullptr, size_t n = 0) {
    b.push_back(e);
    const auto* q = static_cast<const uint8_t*>(p);
    b.insert(b.end(), q, q + n);
  }
  template <class T>
  void add(Ev e, const T& v) { add(e, &v, sizeof v); }
};

constexpr uint32_t kKeys[13] = {0xcb86ef8f, 0xb37847ee, 0x71e819a6, 0xc9a08f92, 0xc6d5613e, 0xbcb74ebf, 0x8011f4c8,
                                0x7a248ff0, 0x5263ab89, 0xf877c628, 0x955047ae, 0x31b78a49, 0xcb342342};
constexpr uint32_t kSizes[13] = {12, 12, 4, 4, 1, 4, 4, 1, 1, 1, 1, 4, 1};

constexpr uint32_t kEvHashes[4] = {0x3889fb34, 0x54638a5f, 0xdaec0b0d, 0xdaa19778};

struct Ctx {
  uint8_t* drv = nullptr;
  const void* graph = nullptr;
  Log log;
  Mat4 m{};
  alignas(16) RunSpeedTable tbl[3]{};
  bool tblOverride = false, tblMgr = false, full = false;
  float cut = 0;
  float tis = 0, tip = 0, age = 0, gtime = 0, lo = 0, hi = 0, stickMin = 0;
  uint32_t mjId = 0;
  bool gotoActive = false, gate = false, entity = false, push = false, want = false, camOk = false, reqOk = false;
  Vec3 cam{}, reqOut{}, vel{}, wallPoint{}, drift{}, pushFacing{}, pushTarget{}, pushOffset{};
  int32_t f190 = 0;
  uint8_t modStick = 0;
  bool fxBlocked = false;
  bool wallComp = false, wallOk = false;
  alignas(16) uint8_t speedCfg[3][0x40]{}, steerCfg[3][0x40]{};
  RunMomentumCfg mom{};
  uint8_t msg[13][12]{};
  bool msgSet[13]{};
  bool rawComp = false, half = false, vf150 = false, btn = false;
  Vec3 stick2[2]{}, modDir{};
  float mag = 0, modStickMag = 0, tracker = 0;
  int32_t mode = 0;
  int stickCalls = 0;
  uint32_t nTimes = 0;
  float times[4]{}, evTime[4]{};
  const uint8_t* avoid = nullptr;
  bool end1 = false, end2 = false, avail = false, inst = false, combat = false;
  int32_t ready = 0, crowdMode = 0;
  double clock = 0;
  uint32_t driftHandle = 0;
  float obj78 = 0;
  bool pinned = false, tag = false, exitComp = false;
  Vec3 enterDir{};
} c;

uint64_t g_base = 0;
uint8_t g_wallComp[0x40], g_wallEndObj[0x40];
alignas(16) uint8_t g_tm[0x800];  // [driver+0x110]: the effect vtable, TM flags +0x7d0
alignas(16) uint8_t g_rawComp[0x80], g_halfComp[0x80], g_tracker[0x400];
uint8_t g_halfRes[8];
alignas(16) uint8_t g_driftObj[0x40], g_tmB8[0x900];
alignas(16) uint8_t g_inst[0x400], g_instVars[0x40], g_enumMgr[0x40];
uint32_t g_enumTbl[32];
alignas(16) uint8_t g_exitComp[0x40], g_driftComp[0x40], g_runObj[0x880], g_hmm[0x1000], g_aim[0x200], g_forcedObj[0x80],
    g_tag[0x40], g_data[0x60], g_basis[0x40], g_runDerived[0x40];
uint8_t g_typeAction, g_typeUpdate;

void subscribeLog(Log& l, uint64_t handler, uint64_t key) {
  const uint64_t a[2] = {handler, key};
  l.add(eSubscribe, a);
}
void httLog(Log& l, uint32_t which, float a, float b) {
  const float v[3] = {float(which), a, b};
  l.add(eHtt, v);
}

void modify(Log& l, Vec3* dir, float* stick) {
  const float a[4] = {dir->x, dir->y, dir->z, *stick};
  l.add(eMod, a);
  if (c.modStick) *dir = c.modDir, *stick = c.modStickMag;
}

void sendLog(Log& l, const uint8_t (&slots)[13][12]) {
  uint8_t out[13 * 12];
  std::memcpy(out, slots, sizeof out);
  l.add(eSend, out, sizeof out);
}

// ---- exe-side stubs -------------------------------------------------------------------------------
MSABI void s_tick(void*, const void*, uint32_t z, float dt) {
  if (z != 0) std::abort();
  c.log.add(eTick, dt);
}
MSABI Mat4* s_xform(const void*, Mat4* out) { return *out = c.m, out; }
MSABI void s_lift(void*, const Vec3* v, uint64_t z, float two, uint8_t one, uint8_t zero) {
  if (z != 0 || two != 2.0f || one != 1 || zero != 0) std::abort();
  c.log.add(eLift, *v);
}
MSABI uint32_t s_times(const void*, uint32_t hash, float* out, uint32_t max, uint32_t zero) {
  if (hash != 0x3bff28c9 || max != 4 || zero != 0) std::abort();
  c.log.add(eTimes);
  std::memcpy(out, c.times, sizeof c.times);
  return c.nTimes;
}
MSABI float s_evTime(const void*, uint32_t hash, uint32_t zero) {
  if (zero != 0) std::abort();
  for (int i = 0; i < 4; ++i)
    if (hash == kEvHashes[i]) return c.log.add(eEvTime, hash), c.evTime[i];
  std::abort();
}
MSABI uint32_t s_graphVar(const void* g, uint32_t hash) {
  if (hash != 0x6341694 || g != c.graph) std::abort();
  return c.log.add(eGaitVar), 0x248b72be;
}
MSABI int32_t s_gaitIdx(const void*, uint32_t v) {
  if (v != 0x248b72be) std::abort();
  return c.log.add(eGaitIdx), c.f190;
}
MSABI const void* s_inputTbl(const void*) { return c.log.add(eInput), &c.tbl[2]; }
MSABI const void* s_tblOverride(const void*) { return c.log.add(eTblOverride), c.tblOverride ? &c.tbl[0] : nullptr; }
MSABI const void* s_tblMgr(const void*) { return c.log.add(eTblMgr), c.tblMgr ? &c.tbl[1] : nullptr; }
MSABI bool s_full(const void*) { return c.log.add(eFull), c.full; }
MSABI float s_cut(const void*) { return c.log.add(eCut), c.cut; }
MSABI float s_tis(const void*) { return c.log.add(eTis), c.tis; }
MSABI uint32_t s_mj(const void*, uint32_t) { return c.log.add(eMj), c.mjId; }
MSABI float s_tip(const void*, uint32_t idx) {
  if (idx != 0) std::abort();
  return c.log.add(eTip), c.tip;
}
MSABI float s_age(const void*) { return c.log.add(eAge), c.age; }
MSABI void* s_findComp(void*, const void* cls) {
  if (uint64_t(cls) == g_base + 0xb1f8110) return c.log.add(eComp), c.rawComp ? (void*)g_rawComp : nullptr;
  if (uint64_t(cls) == g_base + 0xb1eff90) return g_halfComp;
  if (uint64_t(cls) == g_base + 0xc22b880) return c.log.add(eWallComp), c.wallComp ? (void*)g_wallComp : nullptr;
  if (uint64_t(cls) == g_base + 0xb223640) return c.log.add(eExitComp), c.exitComp ? (void*)g_exitComp : nullptr;
  std::abort();
}
MSABI bool s_wallOk(void*) { return c.log.add(eWallOk), c.wallOk; }
MSABI Vec3* s_wallPoint(void*, Vec3* out) { return c.log.add(eWallPoint), *out = c.wallPoint, out; }
MSABI void s_wallEnded(void*, uint8_t side) { c.log.add(eWallEnded, side); }
MSABI void* s_halfLookup(uint64_t, uint64_t*) { return g_halfRes; }
MSABI bool s_halfTest(uint64_t, void*, uint32_t) { return c.log.add(eHalf), c.half; }
MSABI Vec3* vtStick(void*, Vec3* out, float t) {
  c.log.add(eStick, t);
  *out = c.stick2[c.stickCalls++ & 1];
  return out;
}
MSABI float s_mag(const void*) { return c.log.add(eMag), c.mag; }
MSABI void s_mod(const void*, Vec3* dir, float* stick, uint64_t, float, uint64_t, uint64_t) {
  modify(c.log, dir, stick);
}
MSABI int32_t s_mode(const void*) { return c.log.add(eMode), c.mode; }
MSABI bool vt150(void*) { return c.log.add(e150), c.vf150; }
MSABI bool s_btn(const void*) { return c.log.add(eBtn), c.btn; }
MSABI void s_tracker(uint8_t* t) {
  c.log.add(eTracker);
  std::memcpy(t + 0x2fc, &c.tracker, 4);
}
MSABI bool s_goto(const void*) { return c.log.add(eGoto), c.gotoActive; }
MSABI bool s_gate(const void*, const Vec3* dir) { return c.log.add(eGate, *dir), c.gate; }
MSABI uint32_t* s_gotoHandle(const void*, uint32_t* h) { return *h = 0x55, h; }
alignas(16) float g_entXf[0x20];
void* g_entObj[1];
constexpr uint32_t kClockHandle = 0x3ec00000;  // the bits of g_bumpValue, which 0x29ba730 returns
MSABI void* s_entity(const uint32_t* h) {
  c.log.add(eEntity);
  if (*h == kClockHandle) return nullptr;
  if (*h != 0x55) std::abort();
  return c.entity ? (void*)g_entObj : nullptr;
}
MSABI float s_amin(const void*) { return c.log.add(eAngles), c.lo; }
MSABI float s_amax(const void*) { return c.log.add(eAngles), c.hi; }
MSABI bool s_fxBlocked(const void*, uint32_t one) {
  if (one != 1) std::abort();
  return c.log.add(eFxBlocked), c.fxBlocked;
}
uint8_t g_bumpObj[0x40];
float g_bumpValue = 0.375f;
MSABI void s_bump(void*, uint32_t, uint32_t) { c.log.add(eBump); }
MSABI const float* s_bumpValue(const void*, void*) { return &g_bumpValue; }
MSABI void s_sound(const void*, uint32_t, uint32_t) {}

alignas(16) uint8_t g_teb[0x2000];
alignas(16) uint8_t g_tls[0x200];
void* g_tlsvec[4];
// Static guards read gs:[0x58][tls index] +0x160; 0x7fffffff marks every guarded static as initialised.
void thread_setup() {
  uint64_t self = (uint64_t)g_teb;
  std::memcpy(g_teb + 0x30, &self, 8);
  *(int32_t*)(g_tls + 0x160) = 0x7fffffff;
  for (auto& v : g_tlsvec) v = g_tls;
  void* tv = g_tlsvec;
  std::memcpy(g_teb + 0x58, &tv, 8);
  if (syscall(SYS_arch_prctl, ARCH_SET_GS, self) != 0) {
    std::perror("arch_prctl");
    std::abort();
  }
}
MSABI const void* s_resolve(const void* h) {
  if (h != c.drv + 0x140) std::abort();
  return g_driftObj;
}
MSABI Vec3* s_drift(const void* obj, Vec3* out, float k) {
  if (obj != g_driftObj || k != 6.0f) std::abort();
  return c.log.add(eDrift), *out = c.drift, out;
}
void pushLog(Log& l, const Vec3* m, const Vec3* f) {
  const float a[6] = {m->x, m->y, m->z, f->x, f->y, f->z};
  l.add(ePush, a);
}
MSABI bool s_push(const void*, Vec3* m, Vec3* f, uint64_t z, Vec3* t, Vec3* o, uint8_t one, float k, uint64_t z2) {
  if (z != 0 || one != 1 || k != 0.7f || z2 != 0) std::abort();
  for (const Vec3* v : {t, o})
    if (v->x != 0 || v->y != 0 || v->z != 0) std::abort();
  pushLog(c.log, m, f);
  if (c.push) *f = c.pushFacing, *t = c.pushTarget, *o = c.pushOffset;
  return c.push;
}
uint8_t g_keyIdx[13];
MSABI const uint8_t* s_member(const void*, uint32_t key) {
  for (int i = 0; i < 13; ++i)
    if (kKeys[i] == key) return &g_keyIdx[i];
  std::abort();
}
MSABI void s_write(void*, uint64_t idx, const void* src, uint32_t size) {
  if (idx >= 13 || size != kSizes[idx] || c.msgSet[idx]) std::abort();
  std::memcpy(c.msg[idx], src, size);
  c.msgSet[idx] = true;
}
MSABI bool s_read(void*, uint64_t idx, void* dst, uint64_t size) {
  if (idx >= 13 || size != kSizes[idx] || !c.msgSet[idx]) std::abort();
  std::memcpy(dst, c.msg[idx], size);
  return true;
}
RunProc* g_proc = nullptr;
MSABI RunProc* s_proc(void* drv) { return drv == c.drv ? g_proc : (std::abort(), nullptr); }
MSABI void s_send(void*, void*) {
  for (bool b : c.msgSet)
    if (!b) std::abort();
  sendLog(c.log, c.msg);
}
alignas(16) uint8_t g_trav[0x1d00];
MSABI const void* s_trav(const void*) { return c.log.add(eTrav), g_trav; }
MSABI void s_forced(void*, uint32_t flag) {
  if (flag != 0x2000000) std::abort();
  c.log.add(eForced);
}
MSABI void s_timers(void*) { c.log.add(eTimers); }
MSABI void s_sprint(void*, uint8_t on) { c.log.add(eSprint, on); }
MSABI bool s_want(void*) { return c.log.add(eWant), c.want; }
MSABI void s_effOn(void*, uint32_t one) {
  if (one != 1) std::abort();
  c.log.add(eEffect, uint8_t(1));
}
MSABI void s_effOff(void*, uint32_t one) {
  if (one != 1) std::abort();
  c.log.add(eEffect, uint8_t(0));
}
MSABI void s_noop(void*) {}
// vf22 / vf23 callees
MSABI bool s_camera(const void*, Vec3* out) { return c.log.add(eCam), *out = c.cam, c.camOk; }
MSABI float s_gtime(const void*, uint32_t idx) {
  if (idx != 0) std::abort();
  return c.log.add(eGraph), c.gtime;
}
Vec3 facingOut(const wallrun::FacingRequest& q) {
  return c.reqOk ? Vec3{q.dir.x + 0.0005f, q.dir.y, q.dir.z} : c.reqOut;
}
MSABI bool s_request(const void*, Vec3* facing, const wallrun::FacingRequest* q) {
  c.log.add(eReq, q, 0x1b);
  *facing = facingOut(*q);
  return c.reqOk;
}
MSABI uint32_t* s_handle(const void*, uint32_t* out, uint64_t) { return *out = 0x1234, out; }
MSABI void* s_lookup(const void*, uint32_t h) {
  if(reinterpret_cast<uintptr_t>(__builtin_return_address(0))==g_base+0x13031f2)c.log.add(eMotionClip);
  return h == 0x77 && c.inst ? (void*)g_inst : nullptr;
}
// vf110's callees
MSABI bool s_end1(const void* g, float t, uint32_t z) {
  if (g != c.graph || t != 0.05f || z != 0) std::abort();
  return c.log.add(eEnd1), c.end1;
}
MSABI bool s_end2(const void* g, uint32_t z) {
  if (g != c.graph || z != 0) std::abort();
  return c.log.add(eEnd2), c.end2;
}
MSABI bool s_avail(const void*, uint32_t hash, uint8_t one) {
  if (one != 1) std::abort();
  return c.log.add(eAvail, hash), c.avail;
}
MSABI uint32_t* s_clipResolve(const void* g, uint32_t* out, uint32_t hash, uint32_t z) {
  if (g != c.graph || z != 0) std::abort();
  c.log.add(eResolve, hash);
  return *out = 0x77, out;
}
MSABI int32_t s_ready(void* inst, uint32_t z) {
  if (inst != g_inst || z != 0) std::abort();
  return c.log.add(eReady), c.ready;
}
MSABI void s_release(const void* g, uint32_t h) {
  if (g != c.graph || h != 0x77) std::abort();
  c.log.add(eRelease);
}
MSABI void s_var(void* b, uint32_t var, uint32_t v) {
  void* p;
  std::memcpy(&p, g_inst + 0x50, 8);
  if (b != (!(g_inst[7] & 2) && !g_inst[0x36c] ? p : (void*)(g_inst + 0x58))) std::abort();
  const uint32_t a[2] = {var, v};
  c.log.add(eVar, a);
}
MSABI void s_enum(void* inst, int32_t v, uint32_t var) {
  if (inst != g_inst) std::abort();
  const uint32_t a[2] = {var, uint32_t(v)};
  c.log.add(eEnum, a);
}
MSABI bool s_combat(const void*) { return c.log.add(eCombat), c.combat; }
MSABI const void* s_root(const void*) { return nullptr; }
template <int K>
MSABI const void* s_speedCfg(const void*) { return c.speedCfg[K]; }
template <int K>
MSABI const void* s_steerCfg(const void*) { return c.steerCfg[K]; }
MSABI Vec3* s_vel(const void*, Vec3* out, uint8_t) { return c.log.add(eVel), *out = c.vel, out; }
// lifecycle callees
MSABI void s_initDrv(void*) { c.log.add(eInitDrv); }
const void* msgType(Log& l, const char* name) {
  l.add(eMsgType, name, std::strlen(name));
  if (!std::strcmp(name, "HeroStateRunAction")) return &g_typeAction;
  if (!std::strcmp(name, "HeroStateRunUpdate")) return &g_typeUpdate;
  std::abort();
}
MSABI const void* s_msgType(const char* name) { return msgType(c.log, name); }
MSABI const void* s_driftHandle(const void*, const void* cls, uint64_t z) {
  if (uint64_t(cls) != g_base + 0xb1f2010 || z != 0) std::abort();
  return c.log.add(eDriftHandle), g_driftComp;
}
MSABI void s_subscribe(void* drv, const uint64_t* s) {
  if (drv != c.drv || s[1] != 0 || uint32_t(s[2]) != 0 || s[4] != 0 || uint32_t(s[5]) != 0x10101) std::abort();
  subscribeLog(c.log, s[0] - g_base, s[3]);
}
MSABI void s_baseEnter(void* drv, const void* data) {
  if (drv != c.drv || data != g_data) std::abort();
  c.log.add(eBaseEnter);
}
MSABI void s_forcedOn(void*, uint32_t flag) {
  if (flag != 0x2000000) std::abort();
  c.log.add(eForcedOn);
}
MSABI void s_timersOn1(void*) { c.log.add(eTimersOn, uint8_t(1)); }
MSABI void s_timersOn2(void*) { c.log.add(eTimersOn, uint8_t(2)); }
MSABI void s_timerTag(void* t) {
  if (t != g_tag) std::abort();
  c.log.add(eTimerTag);
}
MSABI void s_baseExit(void* drv, const void*) {
  if (drv != c.drv) std::abort();
  c.log.add(eBaseExit);
}
MSABI void s_releaseDrift(const void* h) {
  if (h != c.drv + 0x140) std::abort();
  c.log.add(eReleaseDrift);
}
MSABI void s_htt1(void*, float a, float b) { httLog(c.log, 1, a, b); }
MSABI void s_htt2(void*, float a, float b) { httLog(c.log, 2, a, b); }
MSABI void s_htt3(void*, float a) { httLog(c.log, 3, a, 0); }
MSABI void s_htt4(void*, float a) { httLog(c.log, 4, a, 0); }
MSABI void s_mmExit(void* mm, float v) {
  if (mm != g_hmm) std::abort();
  c.log.add(eMmExit, v);
}
MSABI bool s_isA(const void* cls, const void* base) {
  if (uint64_t(base) != g_base + 0xb2488c0) std::abort();
  return uint64_t(cls) == g_base + 0xb2488c0 || cls == g_runDerived;
}
MSABI bool s_hasRef(const void*) { return false; }
MSABI const void* s_enterBasis(const void* data, void*) { return data == g_data ? g_basis : (std::abort(), nullptr); }
MSABI Vec3* s_enterDir(Vec3* out, const void* basis, const uint32_t* v) {
  uint32_t w;
  std::memcpy(&w, g_data + 0x19, 4);
  if (basis != g_basis || *v != w) std::abort();
  return *out = c.enterDir, out;
}

// ---- port-side env --------------------------------------------------------------------------------
struct Env : RunLifeEnv {
  RunDriver& d;
  Log log;
  uint8_t msg[13][12]{};
  mover::MoverStandard& pm;
  bool jumpLand;
  Env(RunDriver& drv, mover::MoverStandard& m, bool landing = false) : d(drv), pm(m), jumpLand(landing) {}
  void PhaseEvents(RunDriver& drv) override {
    RunPhaseEvents(drv, *this);
    if (jumpLand) RunAllowIdleTransitions(drv, *this);
  }
  void SprintEffects(RunDriver& drv, const RunFrameIn& in) override {
    if (jumpLand) drv.f34f |= 4;
    else RunFrameEnv::SprintEffects(drv, in);
  }
  float TimeInPhase() override { return log.add(eTip), c.tip; }
  float PhaseTimerAge() override { return log.add(eAge), c.age; }
  bool CameraFacing(Vec3* dir) override { return log.add(eCam), *dir = c.cam, c.camOk; }
  float GraphTime() override { return log.add(eGraph), c.gtime; }
  void MotionClipLookup() override { log.add(eMotionClip); }
  bool RequestFacing(Vec3* facing, const wallrun::FacingRequest& q) override {
    log.add(eReq, &q, 0x1b);
    *facing = facingOut(q);
    return c.reqOk;
  }
  Vec3 MoverVelocity() override { return log.add(eVel), c.vel; }
  float TimeInState() override { return log.add(eTis), c.tis; }
  const RunSpeedCfg& SpeedCfg(int32_t gait) override {
    const int k = gait == kGaitWalk ? 1 : gait == kGaitSprint ? 2 : 0;
    return *reinterpret_cast<const RunSpeedCfg*>(c.speedCfg[k]);
  }
  const RunSteerCfg& SteerCfg(int32_t gait, bool sprint) override {
    const int k = sprint ? 2 : gait == kGaitWalk ? 1 : 0;
    return *reinterpret_cast<const RunSteerCfg*>(c.steerCfg[k]);
  }
  Mat4 ActorXform() override { return c.m; }
  void ComponentTick(float dt) override { log.add(eTick, dt); }
  void LiftFeet(const Vec3& lift) override { log.add(eLift, lift); }
  uint32_t EventTimes(uint32_t hash, float* out, uint32_t max) override {
    if (hash != 0x3bff28c9 || max != 4) std::abort();
    log.add(eTimes);
    std::memcpy(out, c.times, sizeof c.times);
    return c.nTimes;
  }
  float EventTime(uint32_t hash) override {
    for (int i = 0; i < 4; ++i)
      if (hash == kEvHashes[i]) return log.add(eEvTime, hash), c.evTime[i];
    std::abort();
  }
  RunIdleEvents AllowIdleEvents() override { return {}; }
  int32_t GaitIndex() override { return log.add(eGaitVar), log.add(eGaitIdx), c.f190; }
  const RunSpeedTable& SpeedTable() override {
    log.add(eInput), log.add(eTblOverride), log.add(eTblMgr);
    return c.tblOverride ? c.tbl[0] : c.tblMgr ? c.tbl[1] : c.tbl[2];
  }
  bool WalkStickFull() override { return log.add(eFull), c.full; }
  float TrackerSprintBonus() override {
    float f;
    std::memcpy(&f, g_tracker + 0x32c, 4);
    return f;
  }
  float RunSpeedCut() override { return log.add(eCut), c.cut; }
  bool IsMaryJane() override {
    log.add(eMj);
    return c.mjId == 0x77;
  }
  bool HasRawStickComponent() override { return log.add(eComp), c.rawComp; }
  Vec3 StickDir(float t) override { return log.add(eStick, t), c.stick2[stickCalls++ & 1]; }
  float StickMagnitude() override { return log.add(eMag), c.mag; }
  bool HalfStickZone() override { return log.add(eHalf), c.half; }
  void StickModify(Vec3* dir, float* stick) override { modify(log, dir, stick); }
  int32_t InputMode() override { return log.add(eMode), c.mode; }
  bool Vf150() override { return log.add(e150), c.vf150; }
  bool RunButton() override { return log.add(eBtn), c.btn; }
  float TrackerStep() override { return log.add(eTracker), c.tracker; }
  int stickCalls = 0;
  float PhaseClock() override {
    if (d.phaseFlags & 8) log.add(eEntity);
    return float(c.clock);
  }
  bool GraphNearEnd() override { return log.add(eEnd1), c.end1; }
  bool LayerLooping() override { return log.add(eEnd2), c.end2; }
  bool GraphRunning() override {
    const auto* g = static_cast<const uint8_t*>(c.graph);
    return (g[0xa0] & 1) && !(g[0xa8] & 1);
  }
  bool AvoidHoldsGait() override { return c.avoid[0x174] & 2; }
  bool HasCombat() override { return log.add(eCombat), c.combat; }
  int32_t CrowdMode() override { return c.crowdMode; }
  void ClearMoverFacingSpeed() override { pm.facingSpeed = 0.0f; }
  bool ClipAvailable(uint32_t hash) override { return log.add(eAvail, hash), c.avail; }
  int32_t CurrentClipId() override { std::abort(); }
  bool ClipAcquire(uint32_t hash) override { return log.add(eResolve, hash), c.inst; }
  void ClipVar(uint32_t var, int32_t index) override {
    const uint32_t a[2] = {var, g_enumTbl[index]};
    log.add(eVar, a);
  }
  void ClipEnum(uint32_t var, int32_t value) override {
    const uint32_t a[2] = {var, uint32_t(value)};
    log.add(eEnum, a);
  }
  bool ClipReady() override { return log.add(eReady), c.ready != 0; }
  void ClipRelease() override { log.add(eRelease); }
  bool GotoActive() override { return log.add(eGoto), c.gotoActive; }
  bool StickGate(const Vec3& dir) override { return log.add(eGate, dir), c.gate; }
  bool GotoEntity(const float** xf) override {
    log.add(eEntity);
    *xf = static_cast<const float*>(g_entObj[0]);
    return c.entity;
  }
  float GotoAngleMin() override { return log.add(eAngles), c.lo; }
  float GotoAngleMax() override { return log.add(eAngles), c.hi; }
  bool SprintFxBlocked() override { return log.add(eFxBlocked), c.fxBlocked; }
  void AvoidBump() override { log.add(eBump); }
  bool WallComponent(Vec3* p) override {
    log.add(eWallComp);
    if (!c.wallComp) return false;
    log.add(eWallOk);
    if (!c.wallOk) return false;
    log.add(eWallPoint);
    *p = c.wallPoint;
    return true;
  }
  void WallContactEnded(uint8_t side) override {
    uint32_t f;
    std::memcpy(&f, g_tm + 0x7d0, 4);
    if (!(f >> 8 & 1)) log.add(eWallEnded, side);
  }
  Vec3 Drift() override { return log.add(eDrift), c.drift; }
  bool ObstaclePush(Vec3* m, Vec3* f, Vec3* t, Vec3* o) override {
    pushLog(log, m, f);
    if (c.push) *f = c.pushFacing, *t = c.pushTarget, *o = c.pushOffset;
    return c.push;
  }
  void SendAction(const RunAction& a) override {
    const void* src[13] = {&a.motion, &a.facing, &a.stick, &a.f1e8, &a.animRateScale, &a.direction, &a.gait,
                           &a.snapFacing, &a.f154, &a.sprinting, &a.f34fBit2, &a.twist, &a.cb342342};
    for (int i = 0; i < 13; ++i) std::memcpy(msg[i], src[i], kSizes[i]);
    sendLog(log, msg);
  }
  const RunMomentumCfg& MomentumCfg() override { return log.add(eTrav), c.mom; }
  void ForcedGaitEnded() override { log.add(eForced); }
  void TimersEnded() override { log.add(eTimers); }
  void SetSprinting(uint8_t on) override { log.add(eSprint, on); }
  bool HasEffect() override { return effect; }
  bool EffectWanted() override { return log.add(eWant), c.want; }
  void Effect(bool on) override { log.add(eEffect, uint8_t(on)); }
  bool effect = false;
  uint32_t runActive = 0, graph48 = 0;
  uint8_t aim[sizeof g_aim]{};
  void sub(uint64_t handler, uint64_t keyRva) { subscribeLog(log, handler, *reinterpret_cast<const uint64_t*>(g_base + keyRva)); }
  void InitDriver() override { log.add(eInitDrv); }
  const void* MessageType(const char* name) override { return msgType(log, name); }
  uint32_t ClockHandle() override { return kClockHandle; }
  void SetRunActive(uint32_t on) override { runActive = on; }
  uint32_t DriftHandle() override { return log.add(eDriftHandle), c.driftHandle; }
  float ForcedObj78() override { return c.obj78; }
  void GraphJumpFlag(bool on) override { graph48 = on ? graph48 | 2 : graph48 & ~2u; }
  bool MoverPinned() override { return c.pinned; }
  void SubscribeUpdate() override { sub(0x1307b90, 0xba46060); }
  void BaseEnter() override { log.add(eBaseEnter); }
  void ForcedGaitStarted() override { log.add(eForcedOn); }
  void TimersStarted() override { log.add(eTimersOn, uint8_t(1)), log.add(eTimersOn, uint8_t(2)); }
  void TimerTag() override {
    if (c.tag) log.add(eTimerTag);
  }
  void AimEnter(bool sprint) override {
    const float v = 20.0f;
    std::memcpy(aim + 0x194, &v, 4);
    aim[0x1b4] = uint8_t((aim[0x1b4] & 0x7f) | (sprint ? 0 : 0x80));
  }
  void SubscribeEnter() override {
    sub(0x13065e8, 0xc2750c8), sub(0x13065f4, 0xc267758), sub(0x1306600, 0xc267760);
  }
  void BaseExit() override { log.add(eBaseExit); }
  void ReleaseDrift() override { log.add(eReleaseDrift); }
  void AimExit() override {
    aim[0x1b4] &= 0x7f;
    std::memset(aim + 0x194, 0, 4);
  }
  void SprintToJump() override {
    httLog(log, 1, 0.5f, 0.6f), httLog(log, 2, 0.0f, 0.4f), httLog(log, 3, 0.5f, 0), httLog(log, 4, 0.5f, 0);
  }
  void SprintEnded() override { log.add(eTracker); }
  void MoverManagerExit() override { log.add(eMmExit, 0.0f); }
  void ExitEffect() override {
    log.add(eExitComp);
    if (c.exitComp) log.add(eEffect, uint8_t(0));
  }
};

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  thread_setup();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
  ts::Checker k{"state_run_frame_oracle"};
  Rng r(1);
  for (int i = 0; i < 13; ++i) g_keyIdx[i] = uint8_t(i);

  o.exe.patch_jump(0x29ba030, (const void*)&s_tick);
  o.exe.patch_jump(0x3967b0, (const void*)&s_xform);
  o.exe.patch_jump(0x350d190, (const void*)&s_lift);
  o.exe.patch_jump(0x3673d70, (const void*)&s_tis);
  o.exe.patch_jump(0x1069310, (const void*)&s_mj);
  o.exe.patch_jump(0x3673d20, (const void*)&s_tip);
  o.exe.patch_jump(0x3676890, (const void*)&s_age);
  o.exe.patch_jump(0x29bea20, (const void*)&s_findComp);
  o.exe.patch_jump(0x29e1050, (const void*)&s_halfLookup);
  o.exe.patch_jump(0x29de910, (const void*)&s_halfTest);
  o.exe.patch_jump(0x1136cb0, (const void*)&s_mag);
  o.exe.patch_jump(0xf31670, (const void*)&s_mod);
  o.exe.patch_jump(0x10bac40, (const void*)&s_mode);
  o.exe.patch_jump(0x1138aa0, (const void*)&s_btn);
  o.exe.patch_jump(0xf33050, (const void*)&s_tracker);
  o.exe.patch_jump(0x10981d0, (const void*)&s_goto);
  o.exe.patch_jump(0x144ec00, (const void*)&s_gate);
  o.exe.patch_jump(0x1097fe0, (const void*)&s_gotoHandle);
  o.exe.patch_jump(0x28a8970, (const void*)&s_entity);
  o.exe.patch_jump(0x1097fd0, (const void*)&s_amin);
  o.exe.patch_jump(0x1097fc0, (const void*)&s_amax);
  o.exe.patch_jump(0x418b20, (const void*)&s_bump);
  o.exe.patch_jump(0x29ba730, (const void*)&s_bumpValue);
  o.exe.patch_jump(0x2a3eea0, (const void*)&s_sound);
  float* origin = &o.exe.ref<float>(0xac3cc60);
  for (int i = 0; i < 3; ++i) origin[i] = -0x1p20f;
  const RunAvoidTuning tuning = o.exe.ref<RunAvoidTuning>(0x99e8178);
  const float* slow = &o.exe.ref<float>(0x99fd418);
  alignas(16) static AvoidPoint points[6];
  alignas(16) static uint8_t avoidList[0x200];
  {
    void* pp = points;
    std::memcpy(avoidList + 0x178, &pp, 8);
  }
  o.exe.patch_jump(0x351f0e0, (const void*)&s_wallOk);
  o.exe.patch_jump(0x351f080, (const void*)&s_wallPoint);
  o.exe.patch_jump(0x10917e0, (const void*)&s_wallEnded);
  o.exe.patch_jump(0xf31e30, (const void*)&s_push);
  o.exe.patch_jump(0x3093b20, (const void*)&s_member);
  o.exe.patch_jump(0x3505730, (const void*)&s_write);
  o.exe.patch_jump(0x3678bf0, (const void*)&s_send);
  o.exe.patch_jump(0x107e070, (const void*)&s_trav);
  o.exe.patch_jump(0x11a12d0, (const void*)&s_timers);
  o.exe.patch_jump(0x11a12a0, (const void*)&s_noop);
  o.exe.patch_jump(0x1060780, (const void*)&s_sprint);
  o.exe.patch_jump(0x10f8140, (const void*)&s_effOn);
  o.exe.patch_jump(0x10f7600, (const void*)&s_effOff);
  o.exe.patch_jump(0x144d8a0, (const void*)&s_camera);
  o.exe.patch_jump(0x28cc750, (const void*)&s_gtime);
  o.exe.patch_jump(0x28c8f30, (const void*)&s_request);
  o.exe.patch_jump(0x3256a00, (const void*)&s_times);
  o.exe.patch_jump(0x3256ed0, (const void*)&s_evTime);
  o.exe.patch_jump(0x28d2480, (const void*)&s_handle);
  o.exe.patch_jump(0x28b6720, (const void*)&s_lookup);
  o.exe.patch_jump(0x107ddd0, (const void*)&s_root);
  o.exe.patch_jump(0x107ca30, (const void*)&s_inputTbl);
  o.exe.patch_jump(0x28cc260, (const void*)&s_graphVar);
  o.exe.patch_jump(0x30bcfd0, (const void*)&s_gaitIdx);
  o.exe.patch_jump(0x109c240, (const void*)&s_fxBlocked);
  o.exe.patch_jump(0x29bd7b0, (const void*)&s_resolve);
  o.exe.patch_jump(0xf1d0f0, (const void*)&s_drift);
  o.exe.patch_jump(0x1452450, (const void*)&s_tblOverride);
  o.exe.patch_jump(0x10bac20, (const void*)&s_tblMgr);
  o.exe.patch_jump(0x10badb0, (const void*)&s_full);
  o.exe.patch_jump(0x10a7a00, (const void*)&s_cut);
  o.exe.patch_jump(0x28cb900, (const void*)&s_end1);
  o.exe.patch_jump(0x28cb8c0, (const void*)&s_end2);
  o.exe.patch_jump(0x32580f0, (const void*)&s_avail);
  o.exe.patch_jump(0x28ce180, (const void*)&s_clipResolve);
  o.exe.patch_jump(0x28d7b40, (const void*)&s_ready);
  o.exe.patch_jump(0x28cc150, (const void*)&s_release);
  o.exe.patch_jump(0x28f3b50, (const void*)&s_var);
  o.exe.patch_jump(0x28dafe0, (const void*)&s_enum);
  o.exe.patch_jump(0x115c720, (const void*)&s_combat);
  o.exe.ref<void*>(0x9e9ba70) = g_enumMgr;
  std::memcpy(g_enumMgr + 0x20, &(void* const&)(void*)g_enumTbl, 8);
  {
    void* vars = g_instVars;
    std::memcpy(g_inst + 0x50, &vars, 8);
  }
  int32_t& crowdModeGlobal = o.exe.ref<int32_t>(0xb2488a4);
  double& clockGlobal = o.exe.ref<double>(0xc10e6e0);
  o.exe.patch_jump(0x107c810, (const void*)&s_speedCfg<0>);
  o.exe.patch_jump(0x107cfb0, (const void*)&s_speedCfg<1>);
  o.exe.patch_jump(0x107ccb0, (const void*)&s_speedCfg<2>);
  o.exe.patch_jump(0x107c820, (const void*)&s_steerCfg<0>);
  o.exe.patch_jump(0x107cfe0, (const void*)&s_steerCfg<1>);
  o.exe.patch_jump(0x107ccc0, (const void*)&s_steerCfg<2>);
  auto o_frame = o.fn<MSABI void (*)(void*, float)>(0x1308910);
  auto o_refresh = o.fn<MSABI void (*)(void*)>(0x1304100);
  auto o_sync = o.fn<MSABI void (*)(void*)>(0x1304160);
  o.exe.patch_jump(0x35051c0, (const void*)&s_read);
  o.exe.patch_jump(0x119f3f0, (const void*)&s_proc);
  auto o_activate = o.fn<MSABI void (*)(void*)>(0x13022e0);
  auto o_enter = o.fn<MSABI void (*)(void*, const void*)>(0x13027c0);
  auto o_exit = o.fn<MSABI void (*)(void*, const void*)>(0x1302bf0);
  o.exe.patch_jump(0x119f2a0, (const void*)&s_initDrv);
  o.exe.patch_jump(0x3505f00, (const void*)&s_msgType);
  o.exe.patch_jump(0x28a42c0, (const void*)&s_driftHandle);
  o.exe.patch_jump(0x29b9ef0, (const void*)&s_subscribe);
  o.exe.patch_jump(0x3678b70, (const void*)&s_baseEnter);
  o.exe.patch_jump(0x119f570, (const void*)&s_timersOn1);
  o.exe.patch_jump(0x119f540, (const void*)&s_timersOn2);
  o.exe.patch_jump(0xf1ec90, (const void*)&s_timerTag);
  o.exe.patch_jump(0x119f330, (const void*)&s_baseExit);
  o.exe.patch_jump(0x29bd730, (const void*)&s_releaseDrift);
  o.exe.patch_jump(0xf33110, (const void*)&s_htt1);
  o.exe.patch_jump(0xf33280, (const void*)&s_htt2);
  o.exe.patch_jump(0xf332d0, (const void*)&s_htt3);
  o.exe.patch_jump(0xf32890, (const void*)&s_htt4);
  o.exe.patch_jump(0x350c8e0, (const void*)&s_mmExit);
  o.exe.patch_jump(0x29ba530, (const void*)&s_isA);
  o.exe.patch_jump(0x34d2c40, (const void*)&s_hasRef);
  o.exe.patch_jump(0x1301e00, (const void*)&s_enterBasis);
  o.exe.patch_jump(0x35365e0, (const void*)&s_enterDir);
  uint8_t& restartFlag = o.exe.ref<uint8_t>(0xb248891);
  uint8_t* restartMomentum = &o.exe.ref<uint8_t>(0xb248898);
  float& stickMinGlobal = o.exe.ref<float>(0x99c1820);
  float& walkBandGlobal = o.exe.ref<float>(0x99e8174);
  double& frameDtGlobal = o.exe.ref<double>(0xc10e6e8);
  g_base = o.exe.base;
  const uint64_t halfHandle = 0x99;
  std::memcpy(g_halfComp + 0x50, &halfHandle, 8);

  auto put = [](uint8_t* b, size_t off, const void* p) { std::memcpy(b + off, &p, 8); };
  static void* drvVt[0x60];
  for (auto& p : drvVt) p = (void*)&std::abort;
  drvVt[0x98 / 8] = (void*)(o.exe.base + 0x1302e50);
  drvVt[0xa0 / 8] = (void*)(o.exe.base + 0x1302df0);
  drvVt[0xa8 / 8] = (void*)&s_noop;
  drvVt[0xb0 / 8] = (void*)(o.exe.base + 0x13030c0);
  drvVt[0xb8 / 8] = (void*)(o.exe.base + 0x1303ab0);
  drvVt[0xc0 / 8] = (void*)(o.exe.base + 0x1304050);
  drvVt[0xc8 / 8] = (void*)(o.exe.base + 0x1304100);
  drvVt[0xd0 / 8] = (void*)(o.exe.base + 0x1304160);
  drvVt[0xe8 / 8] = (void*)(o.exe.base + 0x1250270);
  drvVt[0x100 / 8] = (void*)&s_noop;
  drvVt[0x110 / 8] = (void*)(o.exe.base + 0x1304ca0);
  drvVt[0x158 / 8] = (void*)(o.exe.base + 0x12502a0);
  drvVt[0x160 / 8] = (void*)(o.exe.base + 0x1305850);
  drvVt[0x170 / 8] = (void*)(o.exe.base + 0x1305c20);
  drvVt[0x190 / 8] = (void*)(o.exe.base + 0x13062d0);
  drvVt[0x140 / 8] = (void*)(o.exe.base + 0x13055c0);
  drvVt[0x148 / 8] = (void*)(o.exe.base + 0x13057d0);
  drvVt[0x198 / 8] = (void*)(o.exe.base + 0x13063d0);
  drvVt[0x120 / 8] = (void*)&vtStick;
  drvVt[0x150 / 8] = (void*)&vt150;
  static void* moverVt[0x20];
  moverVt[0x80 / 8] = (void*)&s_vel;
  static void* forcedVt[0x10];
  forcedVt[0x50 / 8] = (void*)&s_forcedOn;
  forcedVt[0x58 / 8] = (void*)&s_forced;
  static void* wantVt[0x100];
  wantVt[0x6a8 / 8] = (void*)&s_want;

  alignas(16) static uint8_t graph[0x700], actorComp[0x100], cache[0x300], moverE[0x780], moverP[0x780], misc[0x100];
  alignas(16) static float xf[0x20];
  put(g_forcedObj, 0, forcedVt);
  c.graph = graph;
  {
    void* wv = wantVt;
    std::memcpy(g_tm, &wv, 8);
  }
  void* moverVtp = moverVt;
  static const uint8_t phases[] = {0, 1, 2, 3, 5, 6, 9};
  static const int32_t gaits[] = {kGaitWalk, kGaitRun, kGaitSprint, -1};
  int sent = 0, gotos = 0, pushes = 0, moms = 0;
  for (int i = 0; i < n; ++i) {
    alignas(16) RunDriver d;
    for (size_t j = 0; j < sizeof d; ++j) reinterpret_cast<uint8_t*>(&d)[j] = uint8_t(r.next());
    for (auto& b : graph) b = uint8_t(r.next());
    for (auto& b : moverE) b = uint8_t(r.next());
    for (auto* cf : {c.speedCfg, c.steerCfg})
      for (int g = 0; g < 3; ++g)
        for (int j = 0; j < 0x40; j += 4) {
          const float f = j == 0x30 ? val(r, 0, 3) : j == 0x28 ? val(r, -0.2f, 0.5f) : val(r, 0, 12);
          std::memcpy(cf[g] + j, &f, 4);
        }
    for (float& f : xf) f = val(r, -2, 2);
    xf[0x1e] = r.chance(85) ? 1.0f : val(r, -1, 3);
    for (float& f : g_entXf) f = val(r, -2, 2);
    g_entXf[0x1e] = 1.0f;
    g_entObj[0] = r.chance(90) ? (void*)g_entXf : nullptr;
    const bool hasXf = r.chance(95);
    put(actorComp, 0, hasXf ? (void*)xf : nullptr);

    // mover
    std::memcpy(moverE, &moverVtp, 8);
    auto& me = *reinterpret_cast<mover::MoverStandard*>(moverE);
    me.actorDelta = vec(r, 1), me.pub178 = vec(r, 0.2f), me.velocity = vec(r, 0.2f);
    me.pubMoveTime = r.chance(85) ? 1.0f / 60 : val(r, -0.01f, 0.1f);
    me.moveNormal = r.chance(80) ? Vec3{0, 1, 0} : unit(r);
    me.slopeScale = r.chance(70) ? 1.0f : val(r, 0, 1.5f);
    me.pubSurfaceNormal = r.chance(80) ? Vec3{0, 1, 0} : unit(r);
    me.facing = unit(r);
    me.f1a8 = r.chance(50) ? 0 : 1;
    me.publishedUp = r.chance(80) ? Vec3{0, 1, 0} : unit(r);
    me.contact16c = unit(r);
    me.contact160 = {xf[12] + r.uni(-2, 2), xf[13], xf[14] + r.uni(-2, 2)};
    me.pubMode = r.chance(80) ? 0 : int8_t(r.next() % 3);

    // driver
    d.phase = r.chance(95) ? phases[r.next() % 7] : uint8_t(r.next());
    d.flags150 = r.chance(70) ? uint32_t(r.next() & 0x3f) : uint32_t(r.next());
    d.f34c = r.chance(70) ? uint8_t(r.next() & 9) : uint8_t(r.next());
    d.f34d = r.chance(80) ? uint8_t(r.next() & 2) : uint8_t(r.next());
    d.f34f = uint8_t(r.next());
    d.sprint = r.chance(50) ? 0 : uint8_t(r.next());
    d.gait = r.chance(95) ? gaits[r.next() % 4] : int32_t(r.next());
    d.inputMode = int32_t(r.next() % 6);
    d.liftFeet = val(r, 0, 0.2f);
    d.startDone = r.chance(50) ? 0 : uint8_t(r.next());
    d.f204 = r.chance(30) ? -1.0f : val(r, -0.2f, 1);
    d.quickStart = r.chance(20) ? 1 : 0;
    for (float* f : {&d.phaseEventTime, &d.f21c}) *f = r.chance(30) ? -1.0f : val(r, -0.2f, 1);
    c.nTimes = uint32_t(r.next() % 5);
    for (float& f : c.times) f = val(r, -0.2f, 1.5f);
    for (float& f : c.evTime) f = val(r, -0.2f, 1.5f);
    d.startRootEnd = val(r, -0.5f, 1.5f);
    d.startTurnEnd = val(r, -0.5f, 1.5f);
    d.phase5Hold = r.chance(30) ? -1.0f : val(r, -0.2f, 1.5f);
    d.startDir = unit(r), d.stopDir = unit(r), d.startStick = unit(r);
    d.f21a = r.chance(70) ? 0 : 1;
    d.wallTime = r.chance(70) ? 0.0f : val(r, 0, 1);
    d.turnMode = int32_t(r.next() % 4);
    d.turnTime = val(r, 0, 0.002f);
    d.momentum = r.chance(30) ? Vec3{0, 0, 0} : vec(r, 1);
    d.timer28c = r.chance(50) ? 0.0f : val(r, -0.05f, 0.1f);
    d.forcedTime = r.chance(50) ? 0.0f : val(r, -0.05f, 0.1f);
    d.reverseTime = r.chance(70) ? 0.0f : val(r, 0, 0.5f);
    d.f1e8 = r.chance(50) ? 0 : int32_t(r.next());
    std::memcpy(d.rootRec + 0x14, graph + 0x5c4, 12);

    const bool hasEffect = r.chance(50);
    put(cache, 0x50, graph);
    put(cache, 0x78, misc);
    put(cache, 0x80, misc);
    put(cache, 0x98, misc);
    put(cache, 0xa8, g_forcedObj);
    put(cache, 0xf0, g_hmm);
    put(cache, 0x118, g_aim);
    c.tag = r.chance(50);
    put(cache, 0x2d8, c.tag ? (void*)g_tag : nullptr);
    put(cache, 0xf8, moverE);
    put(cache, 0x108, misc);
    put(cache, 0x1a0, hasEffect ? (void*)misc : nullptr);
    const bool c1c0 = r.chance(50);
    put(cache, 0x1c0, c1c0 ? (void*)misc : nullptr);
    put(cache, 0x2c8, misc);
    put(cache, 0x250, g_tracker);
    put(cache, 0x2c0, avoidList);
    put(cache, 0xd8, g_runObj);
    put(cache, 0x2b0, g_bumpObj);
    put(cache, 0x2b8, g_wallEndObj);
    auto* db = reinterpret_cast<uint8_t*>(&d);
    put(db, 0, drvVt);
    put(db, 0x10, actorComp);
    put(db, 0xf8, misc);
    put(db, 0x110, g_tm);
    put(db, 0x128, cache);

    // case data
    for (int j = 0; j < 4; ++j) c.m.r[j] = {val(r, -1, 1), val(r, -1, 1), val(r, -1, 1), val(r, -1, 1)};
    c.m.r[2] = r.chance(50) ? Vec4{0, 0, 1, 0} : c.m.r[2];
    for (auto& t : c.tbl) {
      t.walkStick = r.chance(80) ? 0.5f : val(r, 0, 1);
      t.walkMin = val(r, 0, 2), t.walkMax = val(r, 1, 3), t.runMin = val(r, 2, 4);
      t.runMax[0] = val(r, 3, 6), t.runMax[1] = val(r, 3, 6);
      t.sprintMin[0] = val(r, 5, 7), t.sprintMin[1] = val(r, 5, 7);
      t.sprintMax[0] = val(r, 6, 9), t.sprintMax[1] = val(r, 6, 9);
    }
    c.tblOverride = r.chance(10), c.tblMgr = r.chance(10), c.full = r.chance(10);
    c.cut = r.chance(70) ? 0.0f : val(r, 0, 2);
    const float sprintBonus = r.chance(70) ? 0.0f : val(r, 0, 1);
    std::memcpy(g_tracker + 0x32c, &sprintBonus, 4);
    d.straightBlend = val(r, 0, 1), d.straightRate = r.uni(0.25f, 0.38f);
    c.tis = val(r, -0.2f, 2), c.tip = val(r, -0.2f, 2), c.age = val(r, -0.1f, 0.5f), c.gtime = val(r, -0.5f, 1.5f);
    c.stickMin = r.chance(90) ? 0.02f : val(r, 0, 0.5f);
    c.mjId = r.chance(20) ? 0x77 : 0x78;
    std::memcpy(misc + 0x98, &(const uint32_t&)uint32_t(0x77), 4);
    c.gotoActive = r.chance(30), c.gate = r.chance(70), c.entity = r.chance(70);
    c.lo = val(r, 0, 1), c.hi = val(r, 0.5f, 3.2f);
    c.push = r.chance(30), c.want = r.chance(50), c.camOk = r.chance(20), c.reqOk = r.chance(50);
    c.stick2[0] = r.chance(80) ? unit(r) : vec(r, 1);
    c.stick2[1] = r.chance(70) ? c.stick2[0] : unit(r);
    c.mag = r.chance(20) ? 0.0f : val(r, 0, 1);
    c.rawComp = r.chance(20), c.half = r.chance(15), c.vf150 = r.chance(50), c.btn = r.chance(50);
    c.modDir = unit(r), c.modStickMag = val(r, 0, 1), c.mode = int32_t(r.next() % 6);
    c.tracker = r.chance(50) ? 0.0f : val(r, -0.001f, 0.01f);
    d.prevDir = r.chance(10) ? Vec3{0, 0, 0} : unit(r);
    d.forcedDir = unit(r);
    d.f34c |= r.chance(50) ? 0x10 : 0;
    d.sprintArmed = r.chance(30) ? 0 : 1;
    d.sprintCooldown = r.chance(60) ? 0.0f : val(r, -0.01f, 0.6f);
    d.sprintHold = r.chance(50) ? 0.0f : val(r, -0.01f, 0.3f);
    c.cam = unit(r), c.reqOut = unit(r), c.vel = vec(r, 6);
    c.modStick = r.chance(20);
    c.drift = r.chance(40) ? Vec3{0, 0, 0} : r.chance(10) ? Vec3{val(r, -1, 1), val(r, -1, 1), val(r, -1, 1)} : vec(r, 2);
    bool infDrift = false;
    switch (r.next() % 50) {
      case 0: c.drift = {0.005f, 0.0f, 0.008f}; break;
      case 1: c.drift = {0.01f, 0.0f, 0.0f}; break;
      case 2: c.drift = {0x1.295de6p-8f, 0x1.e44b2ep-8f, 0x1.46636cp-8f}; break;
      case 3: c.drift = {r.chance(50) ? INFINITY : -INFINITY, 0.0f, 1.0f}, infDrift = true; break;
      default: break;
    }
    c.fxBlocked = r.chance(30);
    const bool hasTm = r.chance(85);
    put(cache, 0xb8, hasTm ? (void*)g_tmB8 : nullptr);
    g_tmB8[0x800] = r.chance(60) ? uint8_t(0xf | r.next()) : uint8_t(r.next());
    c.wallComp = r.chance(30), c.wallOk = r.chance(60), c.wallPoint = unit(r);
    std::memcpy(g_tm + 0x7d0, &(const uint32_t&)uint32_t(r.chance(80) ? 0 : r.next()), 4);
    const int32_t avoidCount = r.chance(50) ? 0 : int32_t(r.next() % 7);
    for (int j = 0; j < avoidCount; ++j) {
      AvoidPoint& p = points[j];
      for (size_t b = 0; b < sizeof p; ++b) reinterpret_cast<uint8_t*>(&p)[b] = uint8_t(r.next());
      p.pos = {xf[12] + r.uni(-2, 2), xf[13] + r.uni(-0.3f, 0.3f), xf[14] + r.uni(-2, 2)};
      p.radius = r.uni(0.1f, 2.4f);
      p.bump = r.chance(80) ? 0 : 1;
    }
    std::memcpy(avoidList + 0x184, &avoidCount, 4);
    d.avoidPush = r.chance(30) ? Vec3{0, 0, 0} : vec(r, 3);
    d.twist = val(r, 0, 1);
    c.pushFacing = unit(r), c.pushTarget = vec(r, 2), c.pushOffset = vec(r, 0.5f);
    c.f190 = int32_t(r.next() % 4);
    c.mom = {val(r, 0, 3), val(r, 0, 3), val(r, 0, 200), val(r, 100, 800)};
    std::memcpy(g_trav + 0x1cc0, &c.mom, sizeof c.mom);
    if (r.chance(5)) c.tip = d.f204;
    if (r.chance(30)) c.stick2[0].y = c.stick2[1].y = 0.0f;
    if (r.chance(10)) c.m.r[0] = {0, 1, 0, 0};
    const float walkBand = r.chance(80) ? 0.05f : val(r, 0, 0.2f);
    const double frameDt = r.chance(80) ? 1.0 / 60 : double(val(r, -0.01f, 0.1f));
    const float dt = infDrift && r.chance(50) ? 0.0f : r.chance(85) ? 1.0f / 60 : val(r, -0.01f, 0.1f);
    if (r.chance(20)) {
      const Vec3 u = unit(r);
      const float l = r.uni(100, 4000);
      c.drift = {u.x * l, u.y * l, u.z * l}, c.push = false;
      const float m = l * 0.15f * dt * r.uni(0.9f, 1.1f);
      d.momentum = {u.x * m, u.y * m, u.z * m};
      c.mom.turnLo = r.uni(-0.002f, 0.0f), c.mom.turnHi = r.uni(0.5f, 2.0f);
      std::memcpy(g_trav + 0x1cc0, &c.mom, sizeof c.mom);
    }
    if (r.chance(10) && g_entObj[0]) {
      alignas(16) RunDriver t = d;
      Env te(t, me);
      RunSpeeds sp;
      RunInput(t, sp, dt, me, te);
      RunStick(t, dt, sp, {hasXf ? xf : nullptr, c.stickMin, walkBand, frameDt}, te);
      c.hi = AngleBetweenUnnorm(t.dir, ActorForward(g_entXf));
    }
    d.phaseFlags &= ~0xe;
    if (d.phase == 0 && (d.f34c & 2)) d.f34d &= ~4;  // vf170 then reads the graph's current clip, not stubbed here
    d.f243 = r.chance(50) ? 0 : 1;
    d.f20c = r.chance(30) ? -1.0f : val(r, -0.2f, 1.5f);
    d.slowStop = r.chance(50) ? 0 : 1;
    d.startGaitIndex = int32_t(r.next() % 3);
    d.f190 = int32_t(r.next() % 3), d.prevF190 = int32_t(r.next() % 3);
    for (auto& v : g_enumTbl) v = uint32_t(r.next());
    g_inst[7] = uint8_t(r.next()), g_inst[0x36c] = r.chance(70) ? 0 : uint8_t(r.next());
    std::memcpy(avoidList + 0x174, &(const uint32_t&)uint32_t(r.chance(70) ? r.next() & ~2u : r.next()), 4);
    c.avoid = avoidList;
    c.end1 = r.chance(40), c.end2 = r.chance(40), c.avail = r.chance(60), c.combat = r.chance(50);
    c.inst = r.chance(70) && uint32_t(d.gait) < std::size(g_enumTbl);
    c.ready = r.chance(40) ? 0 : int32_t(r.next());
    c.crowdMode = int32_t(r.next() % 3), crowdModeGlobal = c.crowdMode;
    c.clock = double(val(r, 0, 100)) + 1e-9 * double(r.next() % 1000), clockGlobal = c.clock;
    if (r.chance(30)) c.age = r.chance(50) ? 3.0f : val(r, 0, 6);
    std::memset(c.msg, 0, sizeof c.msg);
    std::memset(c.msgSet, 0, sizeof c.msgSet);
    c.log.b.clear();
    c.stickCalls = 0;
    walkBandGlobal = walkBand, frameDtGlobal = frameDt;
    std::memcpy(moverP, moverE, sizeof moverP);

    enum Mode { kFrame, kRefresh, kSync, kActivate, kEnter, kExit } mode;
    const int m20 = int(r.next() % 20);
    mode = m20 < 11 ? kFrame : m20 < 13 ? kRefresh : m20 < 14 ? kSync : m20 < 16 ? kActivate : m20 < 18 ? kEnter : kExit;
    const bool jumpLand = mode == kFrame && r.chance(30);
    drvVt[0x140 / 8] = (void*)(o.exe.base + (jumpLand ? 0x12e68f0 : 0x13055c0));
    drvVt[0x198 / 8] = (void*)(o.exe.base + (jumpLand ? 0x12e6a70 : 0x13063d0));
    alignas(16) RunProc procE, procP;
    for (size_t j = 0; j < sizeof procE; ++j) reinterpret_cast<uint8_t*>(&procE)[j] = uint8_t(r.next());
    procP = procE;
    for (auto* b : {&g_runObj[0x870], &g_hmm[0xf3d], &g_aim[0x194], &g_aim[0x1b4], &g_driftComp[0x1c]})
      for (int j = 0; j < 4; ++j) b[j] = uint8_t(r.next());
    c.driftHandle = *reinterpret_cast<const uint32_t*>(g_driftComp + 0x1c);
    c.pinned = g_hmm[0xf3d] != 0;
    c.obj78 = r.chance(30) ? 0.1f : val(r, -0.5f, 0.5f);
    std::memcpy(g_forcedObj + 0x78, &c.obj78, 4);
    c.exitComp = r.chance(50);
    c.enterDir = unit(r);
    for (auto& b : g_data) b = uint8_t(r.next());
    for (size_t off : {0x33, 0x3f}) {
      const float f = r.chance(40) ? 0.0f : val(r, -0.1f, 0.5f);
      std::memcpy(g_data + off, &f, 4);
    }
    if (r.chance(30)) g_data[0x37] = kGaitSprint;
    if (mode == kEnter && d.phase == 0 && (d.f34c & 2)) g_data[0x46] &= 0x7f;  // as above, f34d bit 2 from data bit 7
    if (mode == kActivate) d.phaseFlags = uint8_t(r.next());  // activation clears bits 1 and 2 before SetPhase
    RunEnterData data{};
    std::memcpy(&data.startClip, g_data + 0x23, 4);
    std::memcpy(&data.clip2a8, g_data + 0x27, 4);
    std::memcpy(&data.turnClip, g_data + 0x2b, 4);
    std::memcpy(&data.idleAnim, g_data + 0x2f, 4);
    std::memcpy(&data.forcedTime, g_data + 0x33, 4);
    data.forcedGait = int8_t(g_data[0x37]);
    std::memcpy(&data.forcedSprint, g_data + 0x3b, 4);
    std::memcpy(&data.timer, g_data + 0x3f, 4);
    data.gaitIndex = int8_t(g_data[0x45]);
    std::memcpy(&data.flags, g_data + 0x46, 2);
    data.dir = c.enterDir;
    const RunNext next = RunNext(r.next() % 4);
    const void* nextCls = next == RunNext::kNone   ? nullptr
                          : next == RunNext::kJump ? (const void*)(o.exe.base + 0xb247140)
                          : next == RunNext::kRun  ? (r.chance(50) ? (const void*)(o.exe.base + 0xb2488c0) : g_runDerived)
                                                   : (const void*)(o.exe.base + 0xb244fa0);
    RunRestart restart{r.chance(50), vec(r, 1)};
    restartFlag = restart.pending;
    std::memcpy(restartMomentum, &restart.momentum, 12);
    uint8_t aimP[sizeof g_aim];
    std::memcpy(aimP, g_aim, sizeof g_aim);
    const uint32_t runActiveP = *reinterpret_cast<const uint32_t*>(g_runObj + 0x870);
    const uint32_t graph48P = *reinterpret_cast<const uint32_t*>(graph + 0x48);

    alignas(16) RunDriver e = d;
    c.drv = reinterpret_cast<uint8_t*>(&e);
    g_proc = &procE;
    stickMinGlobal = c.stickMin;
    switch (mode) {
      case kFrame: o_frame(&e, dt); break;
      case kRefresh: o_refresh(&e); break;
      case kSync: o_sync(&e); break;
      case kActivate: o_activate(&e); break;
      case kEnter: o_enter(&e, g_data); break;
      case kExit: o_exit(&e, nextCls); break;
    }

    Env env(d, *reinterpret_cast<mover::MoverStandard*>(moverP), jumpLand);
    env.effect = hasEffect;
    env.runActive = runActiveP, env.graph48 = graph48P;
    std::memcpy(env.aim, aimP, sizeof aimP);
    const RunFrameIn in{hasXf ? xf : nullptr, c1c0, graph + 0x5b0, *reinterpret_cast<const float*>(graph + 0x54c),
                        c.stickMin, walkBand, frameDt, {points, avoidCount, tuning, {slow[0], slow[1]}},
                        hasTm ? g_tmB8 + 0x800 : nullptr};
    auto& mover = *reinterpret_cast<mover::MoverStandard*>(moverP);
    switch (mode) {
      case kFrame: RunFrame(d, dt, mover, in, env); break;
      case kRefresh: RunRefresh(d, mover, in, env); break;
      case kSync: RunSyncProc(d, procP); break;
      case kActivate: RunActivate(d, restart, mover, env); break;
      case kEnter: RunEnter(d, procP, mover, data, in, env); break;
      case kExit: RunExit(d, next, restart, env); break;
    }
    k.eq_u32(restart.pending, restartFlag, "restart flag", i);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&restart.momentum), 12}, {restartMomentum, 12}, "restart momentum", i);
    k.eq_u32(env.runActive, *reinterpret_cast<const uint32_t*>(g_runObj + 0x870), "run active", i);
    k.eq_u32(env.graph48, *reinterpret_cast<const uint32_t*>(graph + 0x48), "graph +0x48", i);
    k.eq_bytes({env.aim, sizeof env.aim}, {g_aim, sizeof g_aim}, "aim", i);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&procP), sizeof procP},
               {reinterpret_cast<const uint8_t*>(&procE), sizeof procE}, "processor", i);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&d), sizeof d}, {reinterpret_cast<const uint8_t*>(&e), sizeof e},
               "driver", i);
    k.eq_bytes({moverP, sizeof moverP}, {moverE, sizeof moverE}, "mover", i);
    k.eq_bytes({env.log.b.data(), env.log.b.size()}, {c.log.b.data(), c.log.b.size()}, "call log", i);
    sent += c.msgSet[0], gotos += c.gotoActive, pushes += c.push, moms += d.sprint && d.phase != 3;
  }
  std::fprintf(stderr, "sent %d, goto %d, push %d, momentum frames %d\n", sent, gotos, pushes, moms);
  return k.report();
}
