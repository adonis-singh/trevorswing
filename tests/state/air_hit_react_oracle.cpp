// Oracle test of HeroStateAirHitReact / HeroStateAirHitReactLocal (port/state/air_hit_react.cpp) on random driver
// and processor states, requests, transforms, graph records, configs and callee answers. From Spider-Man2.exe as they
// are: the driver's OnEnter 0x12c0fb0 (0x12c0f20 real, its 0x36fda20 the port's UnitVectorUnpack; Normalize real), vf12 0x12c1cf0 (its tail call of
// 0x12e8950 a stub), OnExit 0x12c13f0, vf25 0x12c18b0, vf27 0x12c18f0 (its vf25 the real 0x12c18b0), vf28 0x12c1990
// (0x1365e90 and 0x11cb0f0 real), vf57 0x12c14a0 (QuatFromTo 0x3124020, RotateVector 0x31297d0 real), vf58 0x12c1e40;
// the processor's OnEnter 0x12c0630, OnExit 0x12c09e0, vf22 0x12c0c00, vf24 0x12c0c30, vf32 0x12c0af0. Every other
// callee is a logging stub. Compares the call logs, the results and the driver / processor / targeting / event bytes.
// DUMP=1 prints the first differing pair of logs.
// Usage: state_air_hit_react_oracle <recordings dir> <test set file> [cases]
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <vector>

#include <asm/prctl.h>
#include <sys/syscall.h>
#include <unistd.h>

#include "msm2/assets.h"
#include "msm2/state_air_hit_react.h"
#include "oracle.h"

using namespace msm2;
using namespace msm2::state;
#define MSABI __attribute__((ms_abi))

namespace {

uint64_t rng = 0xa1b2c3d4e5ull;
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
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 0.5f, 3.0f, 1e30f, -1e30f, INFINITY, NAN};
  return chance(3) ? k[next() % 10] : uni(a, b);
}
Vec3 vec(float a, float b) { return {val(a, b), val(a, b), val(a, b)}; }
template <class T> void put(uint8_t* p, uint32_t off, T v) { std::memcpy(p + off, &v, sizeof v); }
template <class T> T get(const uint8_t* p, uint32_t off) { T v; std::memcpy(&v, p + off, sizeof v); return v; }

const uint8_t* base;
alignas(16) uint8_t drv[0x410], proc[0x4a0], cache[0x380], graph[0x600], mover[0x800], tmObj[0x80], cfgMgr[0x40],
    targeting[0x15100], macro[8], group[8], t2c8[8], f0obj[8], btn[8], req[0xe0], nextReq[0x50], reqObj[8],
    eventObj[0x160], msg[0x420], msgDef[0x40], clipObj[0x10], compObj[8], cfgObj[8], user1f0[8];
alignas(16) HeroReactConfig reactCfg;
alignas(16) Mat4 actorXf;
struct Actor { const Mat4* xf; uint8_t pad[0x80]; uint16_t count; uint8_t pad2[6]; } actor;
void *procVt[0x40], *drvVt[0x50], *tmVt[0x120], *macroVt[0x10], *reqVt[0x10];
const uint8_t msgSlot[2] = {0, 1};
uint32_t directionVar;

struct Case {
  bool base, pressed, b8, d0, flop, roll, dive, jvf27, req, landing, comp, group, t2c8, f0, clip, isRecover, landAnim;
  bool msgPresent[2], msgRead[2], cfgNull;
  float tis, phase, dur, msgVals[2];
  uint32_t clipId;
  GraphRootMotion g;
} k;
std::vector<uint32_t> calls[2];
int side;
void add(std::initializer_list<uint32_t> w) { calls[side].insert(calls[side].end(), w); }
void addVec(const Vec3& v) { add({fb(v.x), fb(v.y), fb(v.z)}); }
void addBytes(const void* p, uint32_t n) { const uint8_t* b = static_cast<const uint8_t*>(p); for (uint32_t i = 0; i < n; ++i) add({b[i]}); }
// A request's bytes with the ones its constructor leaves unwritten zeroed (TransitionData_InitBase's +0x1d..+0x20;
// JumpLandIdle's +0x3e..+0x3f (IdleData's) and +0x52..+0x53; ReactRecover's +0x23 and +0x41..+0x43).
void addRequest(const uint8_t* data, uint32_t size) {
  uint8_t b[0x60];
  std::memcpy(b, data, size);
  std::memset(b + 0x1d, 0, 4);
  if (size == 0x54) std::memset(b + 0x3e, 0, 2), std::memset(b + 0x52, 0, 2);
  else b[0x23] = 0, std::memset(b + 0x41, 0, 3);
  addBytes(b, size);
}
uint32_t handleOf(const uint8_t* h) { return get<uint32_t>(h, 0) * 2654435761u ^ get<uint32_t>(h, 4); }

// ---- exe side
// 0x36fda20 needs the UnitVector serializer registry (.data 0xc258ae0) the oracle has not built: the port's
// UnitVectorUnpack (math oracle) stands for it, not logged.
MSABI Vec3* n_unpack(Vec3* out, uint32_t word) { *out = UnitVectorUnpack(uint16_t(word)); return out; }
MSABI void n_jumpEnter(void* d, const void* r) { if (d != drv || r != req) std::abort(); add({1}); }
MSABI uint32_t* n_handleId(const uint8_t* h, uint32_t* out) { add({2}); *out = handleOf(h); return out; }
MSABI void n_group1f0(void* g) { if (g && g != group) std::abort(); add({3}); }
MSABI const void* n_reactCfg(void* m) { if (m != cfgObj && m != cfgMgr) std::abort(); add({4}); return &reactCfg; }
MSABI void n_dodgeReset(void* d) { if (d != btn) std::abort(); add({5}); }
MSABI void n_listen(void* s, const void*) { (void)s; add({6}); }
MSABI bool n_baseCheck(void* d) { if (d != drv) std::abort(); add({7}); return k.base; }
MSABI bool n_pressed(void* b, uint32_t a, float w, uint64_t r9, uint64_t s) {
  if (b != btn || (r9 & 0xff) || (s & 0xff)) std::abort();
  add({8, a, fb(w)}); return k.pressed;
}
MSABI bool n_b8(void* t) { if (t != tmObj) std::abort(); add({9}); return k.b8; }
MSABI bool n_d0(void* t) { if (t != tmObj) std::abort(); add({10}); return k.d0; }
MSABI bool n_flop(void* t, uint32_t h, float c6) { if (t != tmObj) std::abort(); add({11, h, fb(c6)}); return k.flop; }
MSABI bool n_roll(void* t, float w, uint64_t dir, uint32_t flags) { if (t != tmObj || dir) std::abort(); add({12, fb(w), flags}); return k.roll; }
MSABI const void* n_compLookup(const uint32_t* id) { add({13, *id}); return cfgObj; }
MSABI float n_tis(void* s) { (void)s; add({14}); return k.tis; }
MSABI void n_jumpExit(void* d, const void*) { if (d != drv) std::abort(); add({15}); }
MSABI void n_groupLeave1c0(void* g) { if (g != group) std::abort(); add({16}); }
MSABI void* n_procOf(void*) { return proc; }
MSABI bool n_dive(void* d) { if (d != drv) std::abort(); add({17}); return k.dive; }
MSABI bool n_jumpVf27(void* d) { if (d != drv) std::abort(); add({18}); return k.jvf27; }
MSABI bool n_request(void* o, const uint8_t* cls, const uint8_t* data) {
  if (o != reqObj) std::abort();
  const uint32_t c = uint32_t(cls - base);
  add({19, c});
  addRequest(data, c == 0xb231c00 ? 0x44 : 0x54);
  return k.req;
}
MSABI void n_landDamage(void* d, const Vec3* p, const Vec3* n) { if (d != drv) std::abort(); add({20}); addVec(*p); addVec(*n); }
MSABI bool n_landing(void* d) { if (d != drv) std::abort(); add({21}); return k.landing; }
MSABI uint8_t* n_clipFacing(void* g, uint8_t* out) {
  if (g != graph) std::abort();
  add({22});
  put(out, 4, k.g.rot);
  put(out, 0x14, k.g.move);
  return out;
}
// processor
MSABI void n_restart(void* g, uint32_t layer) { if (g != graph || layer) std::abort(); add({30}); }
MSABI void n_flag11(void* a, uint32_t f, float x, float y) { if (a != &actor || f != 0x11 || x != 1.0f || y != -1.0f) std::abort(); add({31}); }
MSABI const void* n_findComp(void*, const void* cls) { if (cls != base + 0xb1f1400) std::abort(); return k.comp ? compObj : nullptr; }
MSABI void n_kdComp(void* c, float a, float b, float d, float e, uint64_t z) {
  if ((c && c != compObj) || a != 1.0f || b != 3.5f || d != 0.5f || e != 2.0f || z) std::abort();
  add({32});
}
MSABI void n_setInt(void* g, uint32_t n, int32_t v) { if (g != graph) std::abort(); add({33, n, uint32_t(v)}); }
MSABI void n_setVar(void* g, uint32_t n, uint32_t v) { if (g != graph) std::abort(); add({34, n, v}); }
MSABI void n_location(void* u, uint32_t v) { if (u != user1f0) std::abort(); add({35, v}); }
MSABI void n_macroSet(void* m, uint32_t b) { if (m != macro) std::abort(); add({36, b}); }
MSABI void n_macroClear(void* m, uint32_t b) { if (m != macro) std::abort(); add({37, b}); }
MSABI void n_jumpProcEnter(void* p, const void* r) { if (p != proc || r != req) std::abort(); add({38}); }
MSABI const uint32_t* n_handleGet(void* g, uint32_t* out, uint32_t z) { if (g != graph + 0x70 || z) std::abort(); *out = 0x5555; return out; }
MSABI const void* n_lookup(void* reg, uint32_t h) { if (reg != base + 0xba9da60 || h != 0x5555) std::abort(); return k.clip ? clipObj : nullptr; }
MSABI const uint32_t* n_stateId(void*, uint32_t* out) { *out = 0x1234; return out; }
MSABI const void* n_entity(const uint32_t*) { return nullptr; }
MSABI void n_groupEnter(void* g, const void* e, uint32_t id, uint32_t clip, uint32_t a, uint32_t b, uint64_t c, uint64_t d) {
  if (g != group || e || id != 0x1234 || a != 0 || b != 1 || (c & 0xff) || (d & 0xff)) std::abort();
  add({39, clip});
}
MSABI void n_t2c8(void* t, uint64_t on) { if (t != t2c8) std::abort(); add({40, uint32_t(on & 0xff)}); }
MSABI uint8_t* n_event(void* reg, uint32_t hash, uint32_t id, uint64_t, uint32_t, uint64_t, uint64_t, uint32_t, uint64_t, float, float, uint64_t, uint64_t) {
  if (reg != base + 0xbb51c20 || hash != 0xe7481ee0 || id != 0x1234) std::abort();
  add({50});
  return eventObj;
}
MSABI const void* n_cfg7(void* m, uint32_t kind) { if (m != cfgMgr || kind != 7) std::abort(); return reqObj; }
MSABI void n_bodySize(void* f, const void* c) { if ((f && f != f0obj) || c != reqObj) std::abort(); add({41}); }
MSABI void n_jumpProcExit(void* p, const void*, const void*) { if (p != proc) std::abort(); add({42}); }
MSABI void n_flag11Clear(void* a) { if (a != &actor) std::abort(); add({43}); }
MSABI bool n_isA(const void* c, const uint8_t* b) { if (b != base + 0xb231c00) std::abort(); (void)c; return k.isRecover; }
MSABI void n_groupLeave(void* g, uint64_t a, uint64_t b, float c) { if (g != group || (a & 0xff) != 1 || (b & 0xff) || c != -1.0f) std::abort(); add({44}); }
MSABI void n_9d8840(void* a) { if (a != &actor) std::abort(); add({45}); }
MSABI void n_bodyClear(void* f) { if (f != f0obj) std::abort(); add({46}); }
MSABI float n_phase(void* g, uint32_t l) { if (g != graph || l) std::abort(); add({47}); return k.phase; }
MSABI float n_dur(void* g, uint32_t l) { if (g != graph || l) std::abort(); add({48}); return k.dur; }
MSABI const uint8_t* n_field(const uint8_t* def, uint32_t hash) {
  if (def != msgDef + 0x18) std::abort();
  const int s = hash == 0x3ecc7218 ? 0 : hash == 0x3cb31d7d ? 1 : -1;
  if (s < 0) std::abort();
  return k.msgPresent[s] ? &msgSlot[s] : nullptr;
}
MSABI bool n_msgRead(void* m, uint32_t slot, void* dst, uint32_t size) {
  if (m != msg || slot > 1 || size != 4) std::abort();
  add({51, slot});
  if (!k.msgRead[slot]) return false;
  std::memcpy(dst, &k.msgVals[slot], 4);
  return true;
}
MSABI void n_setFloat(void* g, uint32_t n, float v) { if (g != graph) std::abort(); add({49, n, fb(v)}); }

// ---- port side
struct EnterCalls final : AirHitReactEnterCalls {
  void JumpOnEnter() override { add({1}); }
  const Mat4& Transform() override { return actor.xf ? *actor.xf : ts::Oracle::get().exe.ref<Mat4>(0xa019980); }
  uint32_t ConfigId() override { return get<uint32_t>(cfgMgr, 0x1c); }
  uint32_t HandleId(const uint8_t* h) override { add({2}); return handleOf(h); }
  void TargetingArm(const uint8_t* b) override {
    std::memcpy(targeting + 0x14ec0, b, 0x20);
    targeting[0x1503e] = 1;
    const float m1 = -1.0f;
    std::memcpy(targeting + 0x14ee0, &m1, 4);
    std::memcpy(targeting + 0x14ee4, b + 0x24, 4);
  }
  void CameraGroup() override { add({3}); }
  const HeroReactConfig& ReactConfig() override { add({4}); return reactCfg; }
  void DodgeReset() override { add({5}); }
  void ListenDamage() override { add({6}); }
} enterCalls;

struct CheckCalls final : AirHitReactCheckCalls {
  bool TmB8() override { add({9}); return k.b8; }
  bool DodgePressed() override { add({8, 0x5f911068, 0}); return k.pressed; }
  bool TmVf26() override { add({10}); return k.d0; }
  float InputDt() override { return float(ts::Oracle::get().exe.ref<double>(0xc10e700)); }
  bool WallFlop(uint32_t h, float c6) override { add({11, h, fb(c6)}); return k.flop; }
  void ConfigLookup(uint32_t id) override { add({13, id}); add({4}); }
  float TimeInState() override { add({14}); return k.tis; }
  bool Roll(float w, uint32_t f) override { add({12, fb(w), f}); return k.roll; }
} checkCalls;

struct ExitCalls final : AirHitReactExitCalls {
  void JumpOnExit() override { add({15}); }
  void TargetingClear() override { targeting[0x1503e] = 0; }
  void CameraGroupLeave() override { if (k.group) add({16}); }
} exitCalls;

struct Vf27Calls final : AirHitReactVf27Calls {
  const AirHitReactTail& t;
  explicit Vf27Calls(const AirHitReactTail& tt) : t(tt) {}
  bool LandingAnim() override { return proc[0x474] & 0x40; }
  bool Vf25() override { add({13, t.config}); add({4}); add({14}); return AirHitReactVf25(t, k.tis); }
  const HeroObj50& Graph() override { return *reinterpret_cast<const HeroObj50*>(graph); }
  bool Dive() override { add({17}); return k.dive; }
  bool JumpVf27() override { add({18}); return k.jvf27; }
};

struct Vf28Calls final : AirHitReactVf28Calls {
  const msm2::state::MoverStandard& Mover() override { return *reinterpret_cast<const msm2::state::MoverStandard*>(mover); }
  const Mat4* Transform() override { return actor.xf; }
  uint32_t JumpLandIdleTypeId() override { return ts::Oracle::get().exe.ref<uint32_t>(0xb250c3c); }
  bool RequestJumpLandIdle(const JumpLandIdleData& d) override { add({19, 0xb250bc0}); addRequest(reinterpret_cast<const uint8_t*>(&d), 0x54); return k.req; }
  uint32_t ReactRecoverTypeId() override { return ts::Oracle::get().exe.ref<uint32_t>(0xb231c7c); }
  bool RequestReactRecover(const ReactRecoverRequest& r) override { add({19, 0xb231c00}); addRequest(reinterpret_cast<const uint8_t*>(&r), 0x44); return k.req; }
  void LandingDamage(const Vec3& p, const Vec3& n) override { add({20}); addVec(p); addVec(n); }
  bool JumpLanding() override { add({21}); return k.landing; }
} vf28Calls;

struct Vf57Calls final : AirHitReactVf57Calls {
  float TimeInState() override { add({14}); return k.tis; }
  GraphRootMotion ClipFacing() override { add({22}); return k.g; }
  const Mat4& Transform() override { return actor.xf ? *actor.xf : ts::Oracle::get().exe.ref<Mat4>(0xa019980); }
  Quat FrameRoot() override { return get<Quat>(graph, 0x53c); }
} vf57Calls;

struct ProcEnterCalls final : AirHitReactProcEnterCalls {
  void GraphRestart() override { add({30}); }
  void ActorFlag11() override { add({31}); }
  void KnockdownComponent() override { add({32}); }
  void SetGraphInt(uint32_t n, int32_t v) override { add({33, n, uint32_t(v)}); }
  void SetGraphVar(uint32_t n, uint32_t v) override { add({34, n, v}); }
  void CombatLocation(uint32_t v) override { add({35, v}); }
  void MacroSet(uint32_t b) override { add({36, b}); }
  void JumpOnEnter() override { add({38}); }
  void CameraGroupEnter(const uint8_t*) override {
    if (k.group && k.clip) add({2}), add({39, get<uint32_t>(clipObj, 0)});
  }
  void Targeting2c8(bool on) override { if (k.t2c8) add({40, on}); }
  void StartedEvent(int32_t level) override {
    add({50});
    put<int32_t>(eventObj, 0x138, level);
    put<uint64_t>(eventObj, 8, get<uint64_t>(eventObj, 8) | 0x200);
    put<uint64_t>(eventObj, 0x18, get<uint64_t>(eventObj, 0x18) | 0x200);
  }
  void BodySize() override { add({41}); }
  void Listen() override { add({6}); }
} procEnterCalls;

struct ProcExitCalls final : AirHitReactProcExitCalls {
  void JumpOnExit() override { add({42}); }
  void ActorFlag11Clear() override { add({43}); }
  bool NextIsRecover() override { return k.isRecover; }
  bool CurrentClip(uint32_t* id) override { if (!k.clip) return false; *id = get<uint32_t>(clipObj, 0); return true; }
  void CameraGroupLeave() override { if (k.group) add({44}); }
  void Targeting2c8(bool on) override { if (k.t2c8) add({40, on}); }
  void Actor9d8840() override { add({45}); }
  void MacroClear(uint32_t b) override { add({37, b}); }
  void BodySizeClear() override { if (k.f0) add({46}); }
} procExitCalls;

struct Vf24Calls final : AirHitReactProcVf24Calls {
  float TimeInState() override { add({14}); return k.tis; }
  float GraphPhase() override { add({47}); return k.phase; }
  float GraphDuration() override { add({48}); return k.dur; }
} vf24Calls;

struct Vf32Calls final : AirHitReactProcVf32Calls {
  bool MessageField(uint32_t hash, float* dst) override {
    const int s = hash == 0x3ecc7218 ? 0 : 1;
    if (!k.msgPresent[s]) return false;
    add({51, uint32_t(s)});
    if (!k.msgRead[s]) return false;
    *dst = k.msgVals[s];
    return true;
  }
  void SetGraphFloat(uint32_t n, float v) override { add({49, n, fb(v)}); }
} vf32Calls;

void randomState(uint8_t* p, size_t n) { for (size_t i = 0; i < n; i += 8) { const uint64_t v = next(); std::memcpy(p + i, &v, std::min<size_t>(8, n - i)); } }

void randomCase() {
  k.base = chance(50); k.pressed = chance(30); k.b8 = chance(10); k.d0 = chance(20); k.flop = chance(15);
  k.roll = chance(40); k.dive = chance(50); k.jvf27 = chance(50); k.req = chance(80); k.landing = chance(50);
  k.comp = chance(50); k.group = chance(60); k.t2c8 = chance(60); k.f0 = chance(80); k.clip = chance(70);
  k.isRecover = chance(50); k.clipId = uint32_t(next());
  put<uint32_t>(clipObj, 0, chance(40) ? 0x77cee457u : k.clipId);
  for (int i = 0; i < 2; ++i) { k.msgPresent[i] = chance(85); k.msgRead[i] = chance(80); k.msgVals[i] = val(-4, 4); }
  k.tis = chance(20) ? 0.0f : chance(3) ? NAN : uni(0, 2);
  k.phase = uni(0, 1); k.dur = uni(0, 2);
  k.g.rot = Quat{val(-0.2f, 0.2f), val(-0.5f, 0.5f), val(-0.2f, 0.2f), val(0.8f, 1)};
  k.g.move = chance(10) ? Vec3{0, 0, 0} : vec(-0.4f, 0.4f);
  const float a = uni(-3.14f, 3.14f);
  actorXf = Mat4{{{std::cos(a), 0, -std::sin(a), 0}, {0, 1, 0, 0}, {std::sin(a), 0, std::cos(a), 0}, {uni(-50, 50), uni(0, 30), uni(-50, 50), 1}}};
  actor.xf = chance(97) ? &actorXf : nullptr;
  randomState(reinterpret_cast<uint8_t*>(&reactCfg), sizeof reactCfg);
  HeroAirReactData* ds[] = {&reactCfg.airKnockback, &reactCfg.airKnockbackTraversal, &reactCfg.airKnockdown, &reactCfg.flyback,
                            &reactCfg.popUp, &reactCfg.airborne, &reactCfg.superFlyback};
  for (HeroAirReactData* d : ds) {
    d->defaultAirReactBreakoutTime = val(0, 1);
    d->defaultAirReactCounterBreakoutTime = chance(30) ? -1.0f : val(0, 1);
  }
  // mover
  for (uint32_t o = 0x2d4; o < 0x3d0; o += 4) put(mover, o, val(-30, 30));
  put(mover, 0x44c, chance(5) ? 0.0f : uni(0, 0.05f));
  put(mover, 0x2e0, Vec3{uni(-0.3f, 0.3f), uni(0.8f, 1), uni(-0.3f, 0.3f)});
  put(mover, 0x160, vec(-30, 30)); put(mover, 0x16c, vec(-1, 1));
  // graph
  graph[0xa0] = uint8_t(next()); graph[0xa8] = uint8_t(next());
  put(graph, 0x53c, Quat{val(-0.1f, 0.1f), val(-0.3f, 0.3f), val(-0.1f, 0.1f), val(0.9f, 1)});
  put(graph, 0x54c, vec(-0.3f, 0.3f));
  ts::Oracle::get().exe.ref<double>(0xc10e700) = chance(5) ? -0.01 : double(uni(0, 0.05f));
  put<uint32_t>(cfgMgr, 0x1c, uint32_t(next()));
}

void randomRequest() {
  randomState(req, sizeof req);
  put(req, kAhrFacing, chance(40) ? Vec3{0, 0, 0} : vec(-1, 1));
  const uint32_t recov[] = {0, 0x77cee457, 0x3db9b0e3, 0x191b2679};
  put(req, kAhrRecover, recov[next() % 4]);
  req[kAhrLevel] = uint8_t(chance(90) ? 2 + next() % 10 : next());
  put<uint16_t>(req, kAhrFlags, uint16_t(next() & (chance(80) ? 0x1ff : 0xffff)));
  put(req, kAhrBc, chance(50) ? 0u : uint32_t(next()));
  put(req, kAhrC6, chance(60) ? 0.0f : val(-5, 5));
  randomState(nextReq, sizeof nextReq);
  if (chance(40)) put<uint32_t>(nextReq, 0x24, get<uint32_t>(clipObj, 0));
}

void setup() {
  put(cache, 0x50, (void*)graph);
  put(cache, 0x80, (void*)cfgMgr);
  put(cache, 0xa8, (void*)macro);
  put(cache, 0xf0, k.f0 ? (void*)f0obj : nullptr);
  put(cache, 0xf8, (void*)mover);
  put(cache, 0x110, k.group ? (void*)group : nullptr);
  put(cache, 0x168, (void*)btn);
  put(cache, 0x1f0, (void*)user1f0);
  put(cache, 0x258, (void*)targeting);
  put(cache, 0x2c8, k.t2c8 ? (void*)t2c8 : nullptr);
  put(proc, 0, (void*)procVt); put(proc, 0x10, (void*)&actor); put(proc, 0xf0, (void*)cache);
  put(drv, 0, (void*)drvVt); put(drv, 0x10, (void*)&actor); put(drv, 0x48, (void*)reqObj);
  put(drv, 0x110, (void*)tmObj); put(drv, 0x128, (void*)cache);
  put(tmObj, 0, (void*)tmVt); put(tmObj, 0x60, (void*)btn);
  put(macro, 0, (void*)macroVt); put(reqObj, 0, (void*)reqVt);
  put(msg, 0, (void*)(msgDef + 8));
  put(user1f0, 0, uint64_t(0)); put(user1f0 + 0, 0, (void*)nullptr);
}

// The thread block the exe's thread-safe statics read (gs:[0x58] -> TLS +0x160, tests/melee/common.h's ThreadSetup):
// an init epoch above every static's, so they count as initialized.
alignas(16) uint8_t teb[0x2000], tls[0x200];
void* tlsvec[4];
void threadSetup() {
  const uint64_t self = reinterpret_cast<uint64_t>(teb);
  std::memcpy(teb + 0x30, &self, 8);
  put<int32_t>(tls, 0x160, 0x7fffffff);
  for (auto& v : tlsvec) v = tls;
  void* tv = tlsvec;
  std::memcpy(teb + 0x58, &tv, 8);
  if (syscall(SYS_arch_prctl, ARCH_SET_GS, self) != 0) std::abort();
}

enum Fn { kDEnter, kDCheck, kDExit, kVf25, kVf27, kVf28, kVf57, kVf58, kPEnter, kPExit, kPVf22, kPVf24, kPVf32, kFns };

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  threadSetup();
  const int n = argc > 3 ? std::atoi(argv[3]) : 100000;
  const int first = getenv("FIRST") ? std::atoi(getenv("FIRST")) : 0;
  base = &o.exe.ref<uint8_t>(0);
  ts::Oracle::get().exe.ref<Mat4>(0xa019980) = Mat4{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
  directionVar = msm2::assets::NameHash("Direction");
  o.exe.ref<uint32_t>(0xb242cf4) = directionVar;
  o.exe.ref<int32_t>(0xb242cf8) = 0;
  o.exe.ref<float>(0xac3cc64) = -1048576.0f;
  o.exe.ref<int32_t>(0xac3cc6c) = 0;
  o.exe.ref<uint32_t>(0xc349cf0) = 0;
  const std::pair<uint32_t, const void*> patches[] = {
      {0x36fda20, (const void*)n_unpack},    {0x12e82d0, (const void*)n_jumpEnter}, {0x34d2e50, (const void*)n_handleId}, {0x10391f0, (const void*)n_group1f0},
      {0x107df20, (const void*)n_reactCfg},  {0x108a5f0, (const void*)n_dodgeReset}, {0x29b9ef0, (const void*)n_listen},
      {0x12e8950, (const void*)n_baseCheck}, {0x1056720, (const void*)n_pressed},  {0x29bd7b0, (const void*)n_compLookup},
      {0x3673d70, (const void*)n_tis},       {0x12e8050, (const void*)n_jumpExit},  {0x10391c0, (const void*)n_groupLeave1c0},
      {0x119f3f0, (const void*)n_procOf},    {0x12e9f30, (const void*)n_jumpVf27},  {0x12c2020, (const void*)n_landDamage},
      {0x12ea100, (const void*)n_landing},   {0x28ccad0, (const void*)n_clipFacing}, {0x28cb150, (const void*)n_restart},
      {0xf12750, (const void*)n_flag11},     {0x29bd860, (const void*)n_findComp},  {0x29bea20, (const void*)n_findComp},
      {0xf13f40, (const void*)n_kdComp},     {0x28ceaf0, (const void*)n_setInt},    {0x28ce990, (const void*)n_setVar},
      {0xfbb0a0, (const void*)n_location},   {0x12db620, (const void*)n_jumpProcEnter}, {0x28d2480, (const void*)n_handleGet},
      {0x28b6720, (const void*)n_lookup},    {0x29ba730, (const void*)n_stateId},   {0x28a8970, (const void*)n_entity},
      {0x103bb90, (const void*)n_groupEnter}, {0x1098330, (const void*)n_t2c8},     {0x2a3eea0, (const void*)n_event},
      {0x107c610, (const void*)n_cfg7},      {0x10bb290, (const void*)n_bodySize},  {0x12dc930, (const void*)n_jumpProcExit},
      {0xf12870, (const void*)n_flag11Clear}, {0x29ba530, (const void*)n_isA},      {0x103c310, (const void*)n_groupLeave},
      {0x9d8840, (const void*)n_9d8840},     {0x10ba890, (const void*)n_bodyClear}, {0x28cc7a0, (const void*)n_phase},
      {0x28cc330, (const void*)n_dur},       {0x3093b20, (const void*)n_field},     {0x35051c0, (const void*)n_msgRead},
      {0x28cebc0, (const void*)n_setFloat},
  };
  for (auto [rva, fn] : patches) o.exe.patch_jump(rva, fn);
  tmVt[0xb8 / 8] = (void*)n_b8; tmVt[0xd0 / 8] = (void*)n_d0; tmVt[0x680 / 8] = (void*)n_flop; tmVt[0xc8 / 8] = (void*)n_roll;
  macroVt[0x50 / 8] = (void*)n_macroSet; macroVt[0x58 / 8] = (void*)n_macroClear;
  reqVt[0x50 / 8] = (void*)n_request;
  drvVt[0x98 / 8] = (void*)n_dive;
  drvVt[0xc8 / 8] = (void*)(base + 0x12c18b0);
  put(cfgMgr, 0, uint64_t(0));

  auto oDEnter = o.fn<MSABI void (*)(void*, const void*)>(0x12c0fb0);
  auto oDCheck = o.fn<MSABI bool (*)(void*)>(0x12c1cf0);
  auto oDExit = o.fn<MSABI void (*)(void*, const void*)>(0x12c13f0);
  auto oVf25 = o.fn<MSABI bool (*)(void*)>(0x12c18b0);
  auto oVf27 = o.fn<MSABI bool (*)(void*)>(0x12c18f0);
  auto oVf28 = o.fn<MSABI bool (*)(void*)>(0x12c1990);
  auto oVf57 = o.fn<MSABI Vec3* (*)(void*, Vec3*)>(0x12c14a0);
  auto oVf58 = o.fn<MSABI bool (*)(void*)>(0x12c1e40);
  auto oPEnter = o.fn<MSABI void (*)(void*, const void*)>(0x12c0630);
  auto oPExit = o.fn<MSABI void (*)(void*, const void*, const void*)>(0x12c09e0);
  auto oPVf22 = o.fn<MSABI float (*)(void*)>(0x12c0c00);
  auto oPVf24 = o.fn<MSABI float (*)(void*)>(0x12c0c30);
  auto oPVf32 = o.fn<MSABI void (*)(void*, const void*)>(0x12c0af0);
  static const char* names[kFns] = {"drv OnEnter", "drv vf12", "drv OnExit", "vf25", "vf27", "vf28", "vf57", "vf58",
                                    "proc OnEnter", "proc OnExit", "proc vf22", "proc vf24", "proc vf32"};
  alignas(16) static uint8_t drvE[sizeof drv], procE[sizeof proc], drvP[sizeof drv], procP[sizeof proc],
      tgtP[0x200], tgtE[0x200], evP[sizeof eventObj], evE[sizeof eventObj];
  uint64_t checks = 0, fails = 0, trues = 0;
  for (int i = 0; i < n; ++i) {
    for (int f = 0; f < kFns; ++f) {
      randomCase();
      randomState(drv, sizeof drv);
      randomState(proc, sizeof proc);
      randomRequest();
      setup();
      put<int32_t>(drv, 0x3f8, int32_t(int8_t(req[kAhrLevel])));
      if (chance(30)) put<float>(drv, 0x3f4, chance(50) ? -1.0f : 0.0f);
      if (chance(30)) put<uint32_t>(drv, 0x3e8, 0);
      if (chance(30)) put(drv, 0x198, Vec3{0, 0, 0});
      std::memset(targeting + 0x14ec0, 0, 0x200);
      randomState(targeting + 0x14ec0, 0x180);
      randomState(eventObj, sizeof eventObj);
      std::memcpy(drvP, drv, sizeof drv); std::memcpy(procP, proc, sizeof proc);
      std::memcpy(tgtP, targeting + 0x14ec0, sizeof tgtP); std::memcpy(evP, eventObj, sizeof eventObj);
      calls[0].clear(); calls[1].clear();
      const Case k0 = k;
      side = 1;
      uint32_t eret = 0;
      Vec3 ev{};
      switch (f) {
        case kDEnter: oDEnter(drv, req); break;
        case kDCheck: eret = oDCheck(drv); break;
        case kDExit: oDExit(drv, nullptr); break;
        case kVf25: eret = oVf25(drv); break;
        case kVf27: eret = oVf27(drv); break;
        case kVf28: eret = oVf28(drv); break;
        case kVf57: oVf57(drv, &ev); eret = fb(ev.x) ^ fb(ev.y) * 3 ^ fb(ev.z) * 7; break;
        case kVf58: eret = oVf58(drv); break;
        case kPEnter: oPEnter(proc, req); break;
        case kPExit: oPExit(proc, k.isRecover ? (const void*)(base + 0xb231c00) : nullptr, nextReq); break;
        case kPVf22: eret = fb(oPVf22(proc)); break;
        case kPVf24: eret = fb(oPVf24(proc)); break;
        case kPVf32: oPVf32(proc, msg); break;
      }
      std::memcpy(drvE, drv, sizeof drv); std::memcpy(procE, proc, sizeof proc);
      std::memcpy(tgtE, targeting + 0x14ec0, sizeof tgtE); std::memcpy(evE, eventObj, sizeof eventObj);
      std::memcpy(drv, drvP, sizeof drv); std::memcpy(proc, procP, sizeof proc);
      std::memcpy(targeting + 0x14ec0, tgtP, sizeof tgtP); std::memcpy(eventObj, evP, sizeof eventObj);
      k = k0;
      if (f == kPExit && !k.isRecover) k.isRecover = false;
      side = 0;
      auto& D = *reinterpret_cast<AirMotionDriver*>(drv);
      auto& J = *reinterpret_cast<JumpLocal*>(drv);
      auto& T = *reinterpret_cast<AirHitReactTail*>(drv + 0x3a0);
      auto& PT = *reinterpret_cast<AirHitReactProcTail*>(proc + 0x498);
      uint32_t pret = 0;
      switch (f) {
        case kDEnter: AirHitReactOnEnter(D, T, req, enterCalls); break;
        case kDCheck: pret = AirHitReactCheck(T, checkCalls); if (!pret) { add({7}); pret = k.base; } break;
        case kDExit: AirHitReactOnExit(exitCalls); break;
        case kVf25: add({13, T.config}); add({4}); add({14}); pret = AirHitReactVf25(T, k.tis); break;
        case kVf27: { Vf27Calls c(T); pret = AirHitReactVf27(J, T, c); break; }
        case kVf28: pret = AirHitReactVf28(J, T, vf28Calls); break;
        case kVf57: { const Vec3 v = AirHitReactVf57(T, vf57Calls); pret = fb(v.x) ^ fb(v.y) * 3 ^ fb(v.z) * 7; break; }
        case kVf58: pret = AirHitReactVf58(D); break;
        case kPEnter: AirHitReactProcOnEnter(PT, req, directionVar, procEnterCalls); break;
        case kPExit: AirHitReactProcOnExit(nextReq, procExitCalls); break;
        case kPVf22: pret = fb(AirHitReactProcVf22(PT)); break;
        case kPVf24: pret = fb(AirHitReactProcVf24(PT, vf24Calls)); break;
        case kPVf32: AirHitReactProcVf32(vf32Calls); break;
      }
      std::memset(targeting + 0x14ee5, 0, 3);  // stack bytes 0x12c0fb0 never wrote (+0x14ee4's qword copy)
      std::memset(tgtE + 0x25, 0, 3);
      checks += 5;
      const bool bad = calls[0] != calls[1] || pret != eret || std::memcmp(drv, drvE, sizeof drv) ||
                       std::memcmp(proc, procE, sizeof proc) || std::memcmp(targeting + 0x14ec0, tgtE, sizeof tgtE) ||
                       std::memcmp(eventObj, evE, sizeof eventObj);
      if (bad && fails++ < 8 && i >= first) {
        std::printf("FAIL %s case %d (ret %x/%x)\n", names[f], i, pret, eret);
        if (getenv("DUMP")) {
          for (int s = 0; s < 2; ++s) { std::printf(s ? " exe:" : "port:"); for (uint32_t x : calls[s]) std::printf(" %x", x); std::printf("\n"); }
          for (size_t b = 0; b < sizeof drv; ++b) if (drv[b] != drvE[b]) std::printf("  drv +%zx port %02x exe %02x\n", b, drv[b], drvE[b]);
          for (size_t b = 0; b < sizeof proc; ++b) if (proc[b] != procE[b]) std::printf("  proc +%zx port %02x exe %02x\n", b, proc[b], procE[b]);
          for (size_t b = 0; b < sizeof tgtE; ++b) if (targeting[0x14ec0 + b] != tgtE[b]) std::printf("  tgt +%zx port %02x exe %02x\n", b + 0x14ec0, targeting[0x14ec0 + b], tgtE[b]);
          for (size_t b = 0; b < sizeof evE; ++b) if (eventObj[b] != evE[b]) std::printf("  ev +%zx port %02x exe %02x\n", b, eventObj[b], evE[b]);
        }
      }
      trues += eret != 0;
    }
  }
  std::printf("air_hit_react_oracle: %llu checks, %llu mismatches\n", (unsigned long long)checks, (unsigned long long)fails);
  return fails ? 1 : 0;
}
