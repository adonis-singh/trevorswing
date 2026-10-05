// Oracle test of HeroStateAimModeIdle (port/state/aim_mode_idle.cpp) and its request TM +0x298 0x110f3c0 on random
// objects and callee answers. The originals run from Spider-Man2.exe: TM +0x298 with the data constructor 0x13571d0
// (0x1361be0, 0x3674cd0) real; the processor vf11 0x1356ed0, vf13 0x1356f10, vf25 0x1356fd0, vf26 0x1357060 and the
// batch 0x13570e0; the driver vf11 0x13572f0, vf19 0x1357560, vf20 0x1357600, vf21 0x1357640 and vf24 0x1357340.
// The combat component writers 0x115ca20 / 0x115cbb0 / 0x115b440 and the frame value 0xc10e708 are real (the
// component's bytes are compared); every other callee is a logging stub: Idle's vf11 / vf13 / vf19 / vf20, the
// combat queries 0x115bac0 / 0x115c720 / 0x115e000 / 0x185aa00, ClassInfo_IsA 0x29ba530, 0x29bd7b0, the graph
// 0x28ce590 / Handle_Get 0x28d2480 / 0x28b6720 / 0x28daca0 / 0x28cd810, 0x3258070, 0xfc6450, 0x29ba030,
// State_TimeInState 0x3673d70, the message 0x3093b20 / 0x3505730, 0x28a8970, 0xf31e30 and the TM, driver, camera
// and request virtuals. Compares results, call logs and the objects written.
// Needs the game files. Usage: state_aim_mode_idle_oracle <recordings dir> <test set file> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/state_aim_mode_idle.h"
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
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 0.0001f, 0.1f, 1e30f, -1e30f, INFINITY, NAN, 1e-41f, 0.02f};
  return k[r.next() % 12];
}
float val01(Rng& r) { return r.chance(10) ? ext(r) : r.uni(-1.5f, 1.5f); }
Vec3 vec(Rng& r) { return {val01(r), val01(r), val01(r)}; }

enum Call : uint32_t {
  kCombatAction = 1, kBlocks, kIsA, kRequest, kIdleEnter, kIdleExit, kRate, kHandleGet, kLookup, kInstFlag, kFiring,
  kIsClip, kDrvEnter, kTarget, kMotion, kResolve, kAim, kVf24, kField, kSet, kReady, kIdleTrans, kRun, kTime, kHas,
  kIdle, kPhase, kCamFacing, kActor, kProbe,
};

struct Ctx {
  std::vector<uint8_t> log[2];
  bool hasCombat, hasAction, blocks, isA, reqOk, hasGraph, hasInst, firing, clipA, clipB, resolves, aims, ready,
      idleTrans, runOk, graphHas, idleOk, hasCamActor, camActorNull, hasActorM, probeHit;
  uint32_t layerHandle;
  float timeInState;
  int32_t fieldIdx;
  Vec3 vf24, camFacing, probeB;
  Mat4 camM, actorM;
  const void* tmVt[0x100] = {};
  const void* ssmVt[0x10] = {};
  const void* drvVt[0x20] = {};
  const void* camVt[0x20] = {};
  const void* actionVt[0x80] = {};
  alignas(16) uint8_t tm[0xc00] = {}, cache[0x340] = {}, ssm[0x10] = {}, aim[0x70] = {}, combat[2][0x900] = {},
                      action[0x400] = {}, graph[0x80] = {}, inst[0x10] = {}, proc[0x170] = {}, drv[0x188] = {},
                      actor[0x10] = {}, msg[0x20] = {}, msgInner[0x20] = {}, aimObj[0xc0] = {}, stance[0x60] = {},
                      cam[0x200] = {}, camOut[0x40] = {}, camActor[0x10] = {}, target[0x10] = {}, weapon[0x10] = {};
  uint8_t fieldByte;
} c;

void put_bytes(int who, const void* p, size_t n) {
  auto* b = static_cast<const uint8_t*>(p);
  c.log[who].insert(c.log[who].end(), b, b + n);
}
template <class T>
void val(int who, T v) {
  put_bytes(who, &v, sizeof v);
}
void need(bool ok) {
  if (!ok) std::abort();
}
template <class T>
void put(uint8_t* at, const T& v) {
  std::memcpy(at, &v, sizeof v);
}
void put64(uint8_t* at, const void* p) {
  const uint64_t v = (uint64_t)p;
  std::memcpy(at, &v, 8);
}
uint64_t img() { return ts::Oracle::get().exe.base; }

// The request data with the bytes the constructors leave unwritten cleared.
void logData(int who, uint32_t kind, const void* d) {
  uint8_t b[sizeof(IdleData)];
  std::memcpy(b, d, sizeof b);
  std::memset(b + 0x1d, 0, 4);
  b[0x3e] = b[0x3f] = 0;
  val(who, kind), put_bytes(who, b, sizeof b);
}

// ---- the original's callees ----
MSABI uint64_t s_combatAction(const void* cb, uint32_t i) {
  need(cb == c.combat[1] && i == 0);
  val(1, kCombatAction);
  return c.hasAction ? uint64_t(c.action) : 0;
}
MSABI bool s_blocks(const void* a) { return need(a == c.action), val(1, kBlocks), c.blocks; }
MSABI bool s_isA(const void* obj, const void* cls) {
  need(uint64_t(obj) == 0x51d0);
  val(1, kIsA), val(1, uint32_t(uint64_t(cls) - img()));
  return c.isA;
}
MSABI bool s_request(const void* ssm, const void* cls, const void* data) {
  need(ssm == c.ssm);
  val(1, uint32_t(uint64_t(cls) - img()));
  logData(1, kRequest, data);
  return c.reqOk;
}
MSABI void s_idleEnter(const void* p, const void* d) { need(p == c.proc), logData(1, kIdleEnter, d); }
MSABI void s_idleExit(const void* p) { need(p == c.proc), val(1, kIdleExit); }
MSABI void s_rate(const void* g, float rate, uint32_t a) { need(g == c.graph && a == 0), val(1, kRate), val(1, rate); }
MSABI uint32_t* s_handleGet(const void* h, uint32_t* out, uint64_t a) {
  need(h == c.graph + 0x70 && a == 0);
  val(1, kHandleGet);
  *out = c.layerHandle;
  return out;
}
MSABI uint64_t s_lookup(const void* reg, uint32_t h) {
  need(uint64_t(reg) == img() + 0xba9da60);
  val(1, kLookup), val(1, h);
  return c.hasInst ? uint64_t(c.inst) : 0;
}
MSABI void s_instFlag(const void* in, uint32_t hash, uint8_t on) {
  need(in == c.inst);
  val(1, kInstFlag), val(1, hash), val(1, on);
}
MSABI bool s_firing(const void* cb) { return need(cb == c.combat[1]), val(1, kFiring), c.firing; }
MSABI bool s_isClip(const void* actor, uint32_t anim, uint8_t a) {
  need(actor == c.actor && a == 1);
  val(1, kIsClip), val(1, anim);
  return anim == 0xa75c7bf0 ? c.clipA : c.clipB;
}
MSABI void s_drvEnter(const void* d, const void* data) { need(d == c.drv), logData(1, kDrvEnter, data); }
MSABI void s_target(const void* t, float a) { need(t == c.target), val(1, kTarget), val(1, a); }
MSABI void s_motion(const void* d, const void* msg) { need(d == c.drv && msg == c.msg), val(1, kMotion); }
MSABI uint64_t s_resolve(const uint32_t* h) {
  need(reinterpret_cast<const uint8_t*>(h) == c.drv + 0x180);
  val(1, kResolve), val(1, *h);
  return c.resolves ? uint64_t(c.combat[1]) : 0;
}
MSABI uint64_t s_aim(const void* a) {
  need(a == c.action);
  val(1, kAim);
  return c.aimObj[0xb8] == 0xee ? 0 : uint64_t(c.aimObj);
}
MSABI Vec3* s_vf24(const void* d, Vec3* out) {
  need(d == c.drv);
  val(1, kVf24);
  *out = c.vf24;
  return out;
}
MSABI uint8_t* s_field(const void* inner, uint32_t hash) {
  need(inner == c.msgInner + 0x10);
  val(1, kField), val(1, hash);
  return c.fieldIdx < 0 ? nullptr : &c.fieldByte;
}
MSABI void s_set(const void* msg, uint32_t idx, const void* src, uint32_t size) {
  need(msg == c.msg);
  val(1, kSet), val(1, idx), val(1, size), put_bytes(1, src, 12);
}
MSABI bool s_ready(const void* w) { return need(w == c.weapon), val(1, kReady), c.ready; }
MSABI bool s_idleTrans(const void* d) { return need(d == c.drv), val(1, kIdleTrans), c.idleTrans; }
MSABI bool s_run(const void* tm, int32_t mode, uint8_t a3, uint8_t a4, uint8_t a5, uint32_t h1, uint32_t h2,
                 uint32_t h3, float f, uint8_t b, uint32_t i, float g) {
  need(tm == c.tm);
  val(1, kRun), val(1, mode), val(1, a3), val(1, a4), val(1, a5), val(1, h1), val(1, h2), val(1, h3), val(1, f);
  val(1, b), val(1, i), val(1, g);
  return c.runOk;
}
MSABI float s_time(const void* d) { return need(d == c.drv), val(1, kTime), c.timeInState; }
MSABI bool s_has(const void* g, uint32_t anim) {
  need(g == (c.hasGraph ? (const void*)c.graph : nullptr));
  return val(1, kHas), val(1, anim), c.graphHas;
}
MSABI bool s_idle(const void* tm, uint8_t force, uint8_t a3, uint8_t a4, uint8_t animFlag, uint32_t anim,
                  const Vec3* dir, float speed, uint8_t a9, uint8_t a10, uint8_t a11, uint8_t a12, float ease,
                  uint8_t a14) {
  need(tm == c.tm);
  val(1, kIdle), val(1, force), val(1, a3), val(1, a4), val(1, animFlag), val(1, anim), val(1, uint8_t(dir != nullptr));
  val(1, speed), val(1, a9), val(1, a10), val(1, a11), val(1, a12), val(1, ease), val(1, a14);
  return c.idleOk;
}
MSABI void s_phase(const void* s, const void* cls, uint64_t a3, float dt) {
  val(1, kPhase), val(1, s == c.proc), val(1, uint32_t(uint64_t(cls) - img())), val(1, a3), val(1, dt);
}
MSABI uint8_t* s_camFacing(const void* cm, uint8_t* tmp) {
  need(cm == c.cam);
  val(1, kCamFacing);
  put(c.camOut + 0x18, c.camFacing);
  (void)tmp;
  return c.camOut;
}
MSABI uint64_t s_actor(const uint32_t* h) {
  val(1, kActor), val(1, *h);
  if (!c.hasCamActor) return 0;
  put64(c.camActor, c.camActorNull ? nullptr : &c.camM);
  return uint64_t(c.camActor);
}
MSABI bool s_probe(const void* actor, Vec3* a, Vec3* b, uint64_t z4, uint64_t z5, uint64_t z6, uint8_t z7, float w,
                   uint8_t z9) {
  need(actor == c.actor && z4 == 0 && z5 == 0 && z6 == 0 && z7 == 0 && w == 0.7f && z9 == 0);
  val(1, kProbe), val(1, *a), val(1, *b);
  if (c.probeHit) *b = c.probeB;
  return c.probeHit;
}

// ---- the port's envs ----
struct TmPort final : TmAimIdleEnv {
  bool CombatBlocks() override {
    if (!c.hasCombat) return false;
    val(0, kCombatAction);
    if (!c.hasAction) return false;
    return val(0, kBlocks), c.blocks;
  }
  bool InAimModeIdle() override {
    if (!ts::Oracle::get().exe.ref<uint64_t>(0xb223c48)) return false;
    return val(0, kIsA), val(0, kAimModeIdleClass), c.isA;
  }
  bool Request(const IdleData& d) override {
    val(0, kAimModeIdleClass);
    logData(0, kRequest, &d);
    return c.reqOk;
  }
};

struct ProcPort final : AimModeIdleProcEnv {
  void IdleOnEnter(const IdleData& d) override { logData(0, kIdleEnter, &d); }
  void IdleOnExit() override { val(0, kIdleExit); }
  void CombatSet888(uint8_t v) override { c.combat[0][0x888] = v; }
  void CombatAim(int32_t v) override {
    put(c.combat[0] + 0x87c, v);
    put(c.combat[0] + 0x884, ts::Oracle::get().exe.ref<uint32_t>(0xc10e708));
  }
  bool HasGraph() override { return c.hasGraph; }
  void SetGraphRate(float rate) override { val(0, kRate), val(0, rate); }
  bool Layer0Instance() override {
    val(0, kHandleGet), val(0, kLookup), val(0, c.layerHandle);
    return c.hasInst;
  }
  void InstFlag(uint32_t hash) override { val(0, kInstFlag), val(0, hash), val(0, uint8_t(1)); }
  bool HasCombat() override { return c.hasCombat; }
  void CombatAimEnd() override {
    put(c.combat[0] + 0x87c, 0);
    put(c.combat[0] + 0x880, ts::Oracle::get().exe.ref<uint32_t>(0xc10e708));
  }
  bool WeaponFiring() override { return val(0, kFiring), c.firing; }
  bool IsClip(uint32_t anim) override { return val(0, kIsClip), val(0, anim), anim == 0xa75c7bf0 ? c.clipA : c.clipB; }
};

struct DrvPort final : AimModeIdleDriverEnv {
  void IdleOnEnter(const IdleData& d) override { logData(0, kDrvEnter, &d); }
  uint32_t CombatHandle() override {
    uint32_t h;
    std::memcpy(&h, c.combat[0] + 0x1c, 4);
    return h;
  }
  void TargetTick() override { val(0, kTarget), val(0, 0.0f); }
  void IdleMotion(float) override { val(0, kMotion); }
  bool CombatResolve(uint32_t h) override { return val(0, kResolve), val(0, h), c.resolves; }
  bool CombatAction() override { return val(0, kCombatAction), c.hasAction; }
  bool ActionAims() override { return val(0, kAim), c.aimObj[0xb8] != 0xee && c.aimObj[0xb8] != 0; }
  Vec3 Vf24() override { return val(0, kVf24), c.vf24; }
  void MessageSet(uint32_t hash, const void* v, uint32_t size) override {
    val(0, kField), val(0, hash);
    val(0, kSet), val(0, c.fieldIdx < 0 ? 0xffffffffu : uint32_t(c.fieldByte)), val(0, size), put_bytes(0, v, 12);
  }
  bool WeaponReady() override { return val(0, kReady), c.ready; }
  bool IdleTransitions() override { return val(0, kIdleTrans), c.idleTrans; }
  bool TmRun() override {
    val(0, kRun), val(0, 2), val(0, uint8_t(0)), val(0, uint8_t(0)), val(0, uint8_t(0)), val(0, 0xccf0abb4u);
    val(0, 0xbc424c14u), val(0, 0x6c5e4010u), val(0, 0.0f), val(0, uint8_t(0)), val(0, 0u), val(0, 0.0f);
    return c.runOk;
  }
  int32_t AimType() override {
    int32_t v;
    std::memcpy(&v, c.aim + 0x68, 4);
    return v;
  }
  float TimeInState() override { return val(0, kTime), c.timeInState; }
  int32_t CombatStance() override {
    int32_t v;
    std::memcpy(&v, c.stance + 0x50, 4);
    return v;
  }
  bool GraphHas(uint32_t anim) override { return val(0, kHas), val(0, anim), c.graphHas; }
  bool TmIdle(uint32_t anim) override {
    val(0, kIdle), val(0, uint8_t(1)), val(0, uint8_t(0)), val(0, uint8_t(0)), val(0, uint8_t(anim != 0)), val(0, anim);
    val(0, uint8_t(0)), val(0, 1.0f), val(0, uint8_t(0)), val(0, uint8_t(0)), val(0, uint8_t(0)), val(0, uint8_t(0));
    val(0, 0.0f), val(0, uint8_t(0));
    return c.idleOk;
  }
};

struct FacingPort final : AimModeIdleFacingEnv {
  Vec3 CameraFacing() override { return val(0, kCamFacing), c.camFacing; }
  const Mat4* CameraActorMatrix(bool* found) override {
    uint32_t h;
    std::memcpy(&h, c.cam + 0x1a8, 4);
    val(0, kActor), val(0, h);
    *found = c.hasCamActor;
    return c.camActorNull ? nullptr : &c.camM;
  }
  const Mat4* ActorMatrix() override { return c.hasActorM ? &c.actorM : nullptr; }
  bool Probe(const Vec3& dir, Vec3* b) override {
    val(0, kProbe), val(0, dir), val(0, *b);
    if (c.probeHit) *b = c.probeB;
    return c.probeHit;
  }
};

Mat4 mat(Rng& r) {
  Mat4 m;
  for (auto& row : m.r) row = {val01(r), val01(r), val01(r), val01(r)};
  return m;
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 200000;
  ts::Checker k{"state_aim_mode_idle_oracle"};
  Rng r(1);

  const std::pair<uint32_t, const void*> patches[] = {
      {0x115bac0, (const void*)&s_combatAction}, {0x29ba530, (const void*)&s_isA},
      {0x1360320, (const void*)&s_idleEnter},    {0x1360860, (const void*)&s_idleExit},
      {0x28ce590, (const void*)&s_rate},         {0x28d2480, (const void*)&s_handleGet},
      {0x28b6720, (const void*)&s_lookup},       {0x28daca0, (const void*)&s_instFlag},
      {0x115c720, (const void*)&s_firing},       {0x3258070, (const void*)&s_isClip},
      {0x1363450, (const void*)&s_drvEnter},     {0xfc6450, (const void*)&s_target},
      {0x13636a0, (const void*)&s_motion},       {0x29bd7b0, (const void*)&s_resolve},
      {0x185aa00, (const void*)&s_aim},          {0x3093b20, (const void*)&s_field},
      {0x3505730, (const void*)&s_set},          {0x115e000, (const void*)&s_ready},
      {0x1363bf0, (const void*)&s_idleTrans},    {0x3673d70, (const void*)&s_time},
      {0x28cd810, (const void*)&s_has},          {0x29ba030, (const void*)&s_phase},
      {0x28a8970, (const void*)&s_actor},        {0xf31e30, (const void*)&s_probe},
  };
  for (auto [rva, fn] : patches) o.exe.patch_jump(rva, fn);
  o.exe.ref<Mat4>(0xa019980) = Mat4{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};  // set at run time
  c.tmVt[0x68 / 8] = (const void*)&s_idle;
  c.tmVt[0x70 / 8] = (const void*)&s_run;
  c.ssmVt[0x50 / 8] = (const void*)&s_request;
  c.drvVt[0xc0 / 8] = (const void*)&s_vf24;
  c.camVt[0x78 / 8] = (const void*)&s_camFacing;
  c.actionVt[0x3d8 / 8] = (const void*)&s_blocks;
  put64(c.ssm, c.ssmVt);
  put64(c.action, c.actionVt);
  put64(c.cam, c.camVt);

  using TmFn = MSABI bool (*)(void*, uint32_t, uint8_t);
  using VoidFn = MSABI void (*)(void*);
  using DataFn = MSABI void (*)(void*, const void*);
  using AnimFn = MSABI uint32_t (*)(void*, int32_t);
  using BlendFn = MSABI float (*)(void*, uint32_t);
  using BatchFn = MSABI void (*)(void* const*, int32_t, float);
  using MotionFn = MSABI void (*)(void*, void*);
  using BoolFn = MSABI bool (*)(void*);
  using FacingFn = MSABI Vec3* (*)(void*, Vec3*);
  auto tm298 = o.fn<TmFn>(0x110f3c0);
  auto pEnter = o.fn<DataFn>(0x1356ed0);
  auto pExit = o.fn<VoidFn>(0x1356f10);
  auto pAnim = o.fn<AnimFn>(0x1356fd0);
  auto pBlend = o.fn<BlendFn>(0x1357060);
  auto pBatch = o.fn<BatchFn>(0x13570e0);
  auto dEnter = o.fn<DataFn>(0x13572f0);
  auto dMotion = o.fn<MotionFn>(0x1357560);
  auto dTrans = o.fn<BoolFn>(0x1357600);
  auto dExit = o.fn<BoolFn>(0x1357640);
  auto dFacing = o.fn<FacingFn>(0x1357340);
  TmPort tmp;
  ProcPort pp;
  DrvPort dp;
  FacingPort fp;
  int requests = 0, runs = 0, idles = 0, probes = 0;
  const float stickMin = o.exe.ref<float>(0x99c1820);

  for (int i = 0; i < n; ++i) {
    for (auto& b : c.tm) b = uint8_t(r.next());
    for (auto& cb : c.combat[1]) cb = uint8_t(r.next());
    std::memcpy(c.combat[0], c.combat[1], sizeof c.combat[0]);
    put64(c.tm, c.tmVt);
    put64(c.tm + 0x50, c.ssm);
    put64(c.tm + 0x658, c.cache);
    if (r.chance(70)) c.tm[0x801] &= ~0x10;
    if (r.chance(70)) c.tm[0x7c4] &= ~0x40;
    if (r.chance(70)) c.tm[0x84] &= ~4;
    if (r.chance(70)) c.tm[0x800] &= ~2;
    put<float>(c.tm + 0x7d4, r.chance(10) ? ext(r) : r.uni(0.0f, 0.05f));
    put<int32_t>(c.aim + 0x68, r.chance(30) ? 0 : int32_t(r.next() % 3));
    c.hasCombat = r.chance(70), c.hasAction = r.chance(40), c.blocks = r.chance(30), c.isA = r.chance(30);
    c.reqOk = r.chance(80), c.hasGraph = r.chance(80), c.hasInst = r.chance(70), c.firing = r.chance(20);
    c.clipA = r.chance(30), c.clipB = r.chance(50), c.resolves = r.chance(60), c.ready = r.chance(70);
    c.idleTrans = r.chance(30), c.runOk = r.chance(30), c.graphHas = r.chance(50), c.idleOk = r.chance(60);
    c.hasCamActor = r.chance(60), c.camActorNull = r.chance(20), c.hasActorM = r.chance(90);
    c.probeHit = r.chance(40);
    c.aimObj[0xb8] = r.chance(30) ? 0xee : uint8_t(r.chance(50) ? 0 : 1);
    c.layerHandle = uint32_t(r.next());
    c.timeInState = r.chance(10) ? ext(r) : r.uni(0.0f, 2.0f);
    c.fieldIdx = r.chance(20) ? -1 : int32_t(r.next() % 8);
    c.fieldByte = uint8_t(c.fieldIdx);
    c.vf24 = vec(r), c.camFacing = vec(r), c.probeB = vec(r);
    c.camM = mat(r), c.actorM = mat(r);
    put<int32_t>(c.stance + 0x50, r.chance(50) ? 0 : int32_t(r.next() % 3));
    put64(c.cache + 0x50, c.hasGraph ? c.graph : nullptr);
    put64(c.cache + 0x108, c.cam);
    put64(c.cache + 0x128, c.aim);
    put64(c.cache + 0xd0, c.hasCombat ? c.combat[1] : nullptr);
    put64(c.cache + 0xd8, c.weapon);
    put64(c.cache + 0x208, c.target);
    put64(c.cache + 0x2a8, c.stance);
    put<uint32_t>(c.cam + 0x1a8, uint32_t(r.next()));
    o.exe.ref<uint64_t>(0xb223c48) = r.chance(50) ? 0x51d0 : 0;
    const uint32_t typeId = uint32_t(r.next());
    o.exe.ref<uint32_t>(0xb24edbc) = typeId;
    o.exe.ref<uint32_t>(0xb25044c) = uint32_t(r.next());
    o.exe.ref<uint32_t>(0xc10e708) = uint32_t(r.next());
    const float timeScale = r.chance(20) ? ext(r) : r.uni(-0.5f, 1.5f);
    o.exe.ref<float>(0x9f97430) = timeScale;

    // TM +0x298
    for (auto& l : c.log) l.clear();
    const uint32_t anim = r.chance(40) ? 0 : uint32_t(r.next());
    const bool force = r.chance(30);
    const auto& tmv = *reinterpret_cast<const TransitionManager*>(c.tm);
    int32_t aimType;
    std::memcpy(&aimType, c.aim + 0x68, 4);
    const bool want = tm298(c.tm, anim, force);
    const bool got = TransitionAimModeIdle(tmv, aimType, anim, force, stickMin, typeId, tmp);
    k.eq_u32(got, want, "0x110f3c0 result", i);
    k.eq_bytes(c.log[0], c.log[1], "0x110f3c0 calls", i);
    requests += want;

    // processor
    put64(c.proc + 0x10, c.actor);
    put64(c.proc + 0xf0, c.cache);
    put<uint32_t>(c.proc + 0x144, r.chance(50) ? 0 : uint32_t(r.next()));
    IdleData data{};
    auto* db = reinterpret_cast<uint8_t*>(&data);
    for (size_t b = 0; b < sizeof data; b++) db[b] = uint8_t(r.next());
    std::memset(db + 0x1d, 0, 4);
    db[0x3e] = db[0x3f] = 0;
    if (c.hasCombat) {  // vf11 writes the component unchecked
      for (auto& l : c.log) l.clear();
      pEnter(c.proc, &data);
      AimModeIdleProcOnEnter(data, pp);
      k.eq_bytes(c.log[0], c.log[1], "0x1356ed0 calls", i);
      k.eq_bytes({c.combat[0], sizeof c.combat[0]}, {c.combat[1], sizeof c.combat[1]}, "0x1356ed0 combat", i);
    }
    std::memcpy(c.combat[0], c.combat[1], sizeof c.combat[0]);
    for (auto& l : c.log) l.clear();
    put64(c.graph + 0x70, nullptr);
    pExit(c.proc);
    AimModeIdleProcOnExit(pp);
    k.eq_bytes(c.log[0], c.log[1], "0x1356f10 calls", i);
    k.eq_bytes({c.combat[0], sizeof c.combat[0]}, {c.combat[1], sizeof c.combat[1]}, "0x1356f10 combat", i);
    if (c.hasCombat) {
      for (auto& l : c.log) l.clear();
      const int32_t mode = int32_t(r.next() % 5);
      const uint32_t w = pAnim(c.proc, mode);
      const uint32_t g = AimModeIdleProcAnim(*reinterpret_cast<const IdleProc*>(c.proc), mode, pp);
      k.eq_u32(g, w, "0x1356fd0 result", i);
      k.eq_bytes(c.log[0], c.log[1], "0x1356fd0 calls", i);
    }
    const uint32_t bmode = r.chance(50) ? 3 : uint32_t(r.next() % 5);
    k.eq_f32(AimModeIdleProcBlend(int32_t(bmode), timeScale), pBlend(c.proc, bmode), "0x1357060", i);
    if (c.hasGraph) {
      const float stateScale = r.chance(10) ? ext(r) : r.uni(0.0f, 2.0f);
      put<float>(c.proc + 0x18, stateScale);
      c.proc[0x25] = uint8_t(r.chance(80) ? 1 : r.next());
      const float dt = r.uni(0.0f, 0.05f);
      void* const list[2] = {c.proc, c.proc};
      for (auto& l : c.log) l.clear();
      pBatch(list, 1, dt);
      if ((c.proc[0x25] & 3) == 1) {
        val(0, kPhase), val(0, true), val(0, kAimModeIdleClass), val(0, uint64_t(0));
        val(0, float(sf(dt) * sf(stateScale)));
        val(0, kRate), val(0, AimModeIdleProcRate(timeScale, stateScale));
      }
      k.eq_bytes(c.log[0], c.log[1], "0x13570e0 calls", i);
    }

    // driver
    put64(c.drv, c.drvVt);
    put64(c.drv + 0x110, c.tm);
    put64(c.drv + 0x128, c.cache);
    put64(c.drv + 0x10, c.actor);
    for (int b = 0x180; b < 0x188; b++) c.drv[b] = uint8_t(r.next());
    AimModeIdleDriver port{};
    std::memcpy(&port, c.drv, sizeof port);
    if (c.hasCombat) {
      for (auto& l : c.log) l.clear();
      dEnter(c.drv, &data);
      AimModeIdleDriverOnEnter(port, data, dp);
      k.eq_bytes(c.log[0], c.log[1], "0x13572f0 calls", i);
      k.eq_bytes({reinterpret_cast<const uint8_t*>(&port), sizeof port}, {c.drv, sizeof port}, "0x13572f0 driver", i);
    }
    put64(c.msg, c.msgInner);
    std::memcpy(&port, c.drv, sizeof port);
    for (auto& l : c.log) l.clear();
    dMotion(c.drv, c.msg);
    AimModeIdleDriverMotion(port, 0.0f, dp);
    k.eq_bytes(c.log[0], c.log[1], "0x1357560 calls", i);
    for (auto& l : c.log) l.clear();
    k.eq_u32(AimModeIdleDriverTransitions(dp), dTrans(c.drv), "0x1357600 result", i);
    k.eq_bytes(c.log[0], c.log[1], "0x1357600 calls", i);
    for (auto& l : c.log) l.clear();
    const bool wx = dExit(c.drv);
    const bool gx = AimModeIdleDriverExit(dp);
    k.eq_u32(gx, wx, "0x1357640 result", i);
    k.eq_bytes(c.log[0], c.log[1], "0x1357640 calls", i);
    runs += c.ready && c.runOk;
    idles += wx && !(c.ready && c.runOk);

    // vf24
    put64(c.actor, c.hasActorM ? &c.actorM : nullptr);
    for (auto& l : c.log) l.clear();
    Vec3 wf{};
    dFacing(c.drv, &wf);
    const Vec3 gf = AimModeIdleDriverFacing(fp);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&gf), 12}, {reinterpret_cast<const uint8_t*>(&wf), 12},
               "0x1357340 result", i);
    k.eq_bytes(c.log[0], c.log[1], "0x1357340 calls", i);
    probes += c.probeHit;
  }
  std::fprintf(stderr, "%d cases: %d AimModeIdle requests, %d runs, %d idles, %d probe hits\n", n, requests, runs,
               idles, probes);
  return k.report();
}
