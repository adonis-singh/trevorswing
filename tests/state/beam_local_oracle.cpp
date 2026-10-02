// Oracle test of the PerchEnter and BeamIdle Local lifecycles (port/state/beam.cpp): OnEnter 0x134e190 / 0x120a330
// (with the shared 0x12039b0 and Inputs 0x1203a40), the batches 0x134ea20 / 0x1204d00 / 0x120b370 (with the camera
// look 0x1204d70 and SpringStep) and OnExit 0x134e570 / 0x120afd0. The exe runs on a fake Local, cache, camera
// manager, aim generator, graph and layer instance; each engine call goes to a stub that answers and appends a record
// to a call log, and the port's env appends the same records. Per case: random Local bytes and request, then a run of
// steps (OnEnter or not, batches, OnExit or not), each with fresh answers. After every step the Local, the logs and
// the memory the exe writes directly (processor +0x1a8, aim +0x1b4, [cache+0x2d8] +0x240, the camera manager's jump
// blend) must match. Needs the game files.
//
//   state_beam_local_oracle [cases]
#include <immintrin.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/state_beam.h"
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

enum Id {
  kBase = 1, kSetRef, kRefHandle, kSides, kEnsure, kClear2d8, kRegister, kGetFloat, kSetFloat, kReset, kBatchA,
  kBatchB, kCombat, kDd50, kTurnX, kTurnY, kTime, kAimUpdate, kYaw, kPitch, kGetInt, kLayer, kInstFloat,
  kExit, kPos, kEvent, kPhaseTime, kAtTarget, kImpact
};
struct Call {
  int id;
  uint64_t a;
  uint32_t b;
  float f;
  Vec3 v;
  bool operator==(const Call& o) const {
    return id == o.id && a == o.a && b == o.b && std::memcmp(&f, &o.f, 4) == 0 && std::memcmp(&v, &o.v, 12) == 0;
  }
};
std::vector<Call> g_log;
void log(int id, uint64_t a = 0, uint32_t b = 0, float f = 0.0f, Vec3 v = {}) { g_log.push_back({id, a, b, f, v}); }

// The answers of one step.
struct Answers {
  uint32_t refHandle, c128f68, instClass;
  int32_t graphInt;
  float cfg[2], ahead, behind, graphFloat[2], turnX, turnY, time, yaw, pitch, phaseTime, events[2];
  bool combat, dd50, inst, atTarget, hasCam, hasC80, hasAim, has2d8, hasMatrix;
  Vec3 pos, camActorPos;
} g_a;

constexpr uint32_t kLayerHandle = 0x51a3;
constexpr uint64_t kInst = 7;  // the port's instance id
alignas(16) uint8_t g_loc[0x1e0];
alignas(16) uint8_t g_cache[0x300], g_graph[0x100], g_tm[0x800], g_proc[0x1b0], g_aim[0x200], g_cam[0x1300];
alignas(16) uint8_t g_c128[0x80], g_c2d8[0x250], g_c80[0x10], g_cfg80[0x1b8], g_o[0x10], g_actor[0x10];
alignas(16) uint8_t g_inst[0x10], g_camActor[0x10];
alignas(16) Mat4 g_matrix;
alignas(16) ledge::Entry g_ref;
alignas(16) uint8_t g_req[0x54];
void* g_locVt[0x20];
void* g_camVt[0x20];
void* g_aimVt[0x20];
const void* g_handler;
const void* g_beamCollision;
const void* g_msgId;
const void* g_impactName;

// 0x1203c30 as the test models it, on Local bytes.
void sides(uint8_t* loc) {
  std::memcpy(loc + 0x1b0, g_a.cfg, 8);
  std::memcpy(loc + 0x1b8, &g_a.ahead, 4);
  std::memcpy(loc + 0x1bc, &g_a.behind, 4);
  float fw[3];
  std::memcpy(fw, loc + 0x16c, 12);
  const Vec3 T = g_ref.tangent;
  loc[0x1c4] = 0.0f < (T.y * fw[1] + T.x * fw[0]) + T.z * fw[2];
}

void need(bool ok) {
  if (!ok) std::abort();
}

MSABI void s_base(const void* loc, const void* req) {
  need(loc == g_loc && req == g_req);
  log(kBase);
}
MSABI void s_setRef(const void* ref, uint64_t handle, float t, uint8_t flag, const Vec3* extra) {
  need(ref == &g_ref);
  log(kSetRef, handle, flag, t, *extra);
}
MSABI uint32_t* s_refHandle(uint32_t* out, const void* ref, const void* actor) {
  need(ref == &g_ref && actor == g_actor);
  log(kRefHandle);
  *out = g_a.refHandle;
  return out;
}
MSABI void s_sides(uint8_t* loc) {
  need(loc == g_loc);
  log(kSides);
  sides(loc);
}
MSABI const void* s_ensure(const void* actor, const void* cls, uint64_t r8) {
  need(actor == g_actor && !r8 && cls == g_beamCollision);
  log(kEnsure);
  return nullptr;
}
MSABI bool s_register(const void* loc, const uint8_t* msg) {
  const void* handler;
  const void* id;
  uint32_t bits;
  std::memcpy(&handler, msg, 8);
  std::memcpy(&id, msg + 0x18, 8);
  std::memcpy(&bits, msg + 0x28, 4);
  need(loc == g_loc && handler == g_handler && id == g_msgId && bits == 0x10101);
  log(kRegister);
  return true;
}
MSABI void s_getVar(const void* at, void* v, uint32_t hash, uint8_t kind) {
  need(at == g_graph + 0x70 && kind <= 1);
  uint32_t zero;
  std::memcpy(&zero, v, 4);
  need(zero == 0);
  if (kind) {
    log(kGetFloat, 0, hash);
    std::memcpy(v, &g_a.graphFloat[hash == 0x18f48f09], 4);
  } else {
    log(kGetInt, 0, hash);
    std::memcpy(v, &g_a.graphInt, 4);
  }
}
MSABI void s_setFloat(const void* graph, uint32_t hash, float v) {
  need(graph == g_graph);
  log(kSetFloat, 0, hash, v);
}
MSABI void s_reset(const void* graph, uint64_t r) {
  need(graph == g_graph && !r);
  log(kReset);
}
MSABI void s_batchA(const void* loc, float dt) {
  need(loc == g_loc);
  log(kBatchA, 0, 0, dt);
}
MSABI void s_batchB(const void* loc, float dt) {
  need(loc == g_loc);
  log(kBatchB, 0, 0, dt);
}
MSABI bool s_combat(const void* o) {
  need(o == g_o);
  log(kCombat);
  return g_a.combat;
}
MSABI bool s_dd50(const void* o) {
  need(o == g_o);
  log(kDd50);
  return g_a.dd50;
}
MSABI const void* s_proc(const void* loc) {
  need(loc == g_loc);
  return g_proc;
}
MSABI float s_turnX(const void* cam) {
  need(cam == g_cam);
  log(kTurnX);
  return g_a.turnX;
}
MSABI float s_turnY(const void* cam) {
  need(cam == g_cam);
  log(kTurnY);
  return g_a.turnY;
}
MSABI float s_time(const void* loc) {
  need(loc == g_loc);
  log(kTime);
  return g_a.time;
}
MSABI void s_aimUpdate(const void* aim, uint64_t r) {
  need(aim == g_aim && !r);
  log(kAimUpdate);
}
MSABI float s_yaw(const void* aim) {
  need(aim == g_aim);
  log(kYaw);
  return g_a.yaw;
}
MSABI float s_pitch(const void* aim) {
  need(aim == g_aim);
  log(kPitch);
  return g_a.pitch;
}
MSABI uint32_t* s_handle(const void* at, uint32_t* out, uint64_t r8) {
  need(at == g_graph + 0x70 && !r8);
  *out = kLayerHandle;
  return out;
}
MSABI void* s_lookup(const void*, uint32_t h) {
  need(h == kLayerHandle);
  log(kLayer, g_a.inst);
  return g_a.inst ? g_inst : nullptr;
}
MSABI void s_instFloat(uint8_t* inst, float v, uint32_t hash) {
  uint32_t flags;
  std::memcpy(&flags, inst + 4, 4);
  need(inst == g_inst && !(flags & 0x2000000));
  log(kInstFloat, kInst, hash, v);
}
MSABI void s_exit(const void* loc) {
  need(loc == g_loc);
  log(kExit);
}
MSABI const Vec3* s_pos(const void* of) {
  if (of == g_loc) {
    log(kPos);
    return &g_a.pos;
  }
  need(of == g_camActor);
  return &g_a.camActorPos;
}
MSABI float s_event(const void* actor, uint32_t tag, uint64_t r8) {
  need(actor == g_actor && !r8);
  log(kEvent, 0, tag);
  return g_a.events[tag == 0xfaac5e2];
}
MSABI float s_phaseTime(const void* loc, uint64_t phase) {
  need(loc == g_loc && !phase);
  log(kPhaseTime);
  return g_a.phaseTime;
}
MSABI bool s_atTarget(const void* proc) {
  need(proc == g_proc);
  log(kAtTarget);
  return g_a.atTarget;
}
MSABI const void* s_cfg80(const void* c80) {
  need(c80 == g_c80);
  return g_cfg80;
}
MSABI void* s_impact(const void* cam, void* id, uint64_t res, const char* name, uint8_t a, uint8_t b) {
  uint64_t want;
  std::memcpy(&want, g_cfg80 + 0x1ac, 8);
  need(cam == g_cam && id && res == want && name == g_impactName && a == 1 && b == 1);
  log(kImpact);
  return id;
}

struct PortEnv final : BeamLocalEnv {
  uint8_t* loc = nullptr;
  bool cleared = false, instDone = false, procSet = false, procOn = false, aimSet = false, aimOn = false, jumpBlend = false;
  void BaseEnter() override { log(kBase); }
  void SetRef(uint64_t handle, const Vec3& extra, float t, bool flag) override { log(kSetRef, handle, flag, t, extra); }
  uint32_t RefHandle() override {
    log(kRefHandle);
    return g_a.refHandle;
  }
  const Mat4* ActorMatrix() override { return g_a.hasMatrix ? &g_matrix : nullptr; }
  Vec3 StickDir() override {
    Vec3 v;
    std::memcpy(&v, g_tm + 0x760, 12);
    return v;
  }
  float StickMag() override {
    float m;
    std::memcpy(&m, g_tm + 0x7d4, 4);
    return m;
  }
  void RefreshSides() override {
    log(kSides);
    sides(loc);
  }
  void EnsureBeamCollision() override { log(kEnsure); }
  void ClearCache2d8() override { cleared = true; }
  void RegisterLookReset() override { log(kRegister); }
  float GraphFloat(uint32_t hash) override {
    log(kGetFloat, 0, hash);
    return g_a.graphFloat[hash == 0x18f48f09];
  }
  void SetGraphFloat(uint32_t hash, float v) override { log(kSetFloat, 0, hash, v); }
  void GraphReset() override { log(kReset); }
  void BaseBatchA(float dt) override { log(kBatchA, 0, 0, dt); }
  void BaseBatchB(float dt) override { log(kBatchB, 0, 0, dt); }
  bool HasCombat() override {
    log(kCombat);
    return g_a.combat;
  }
  bool Q115dd50() override {
    log(kDd50);
    return g_a.dd50;
  }
  uint32_t Cache128F68() override { return g_a.c128f68; }
  bool ProcPhase5() override { return g_proc[0x178] == 5; }
  void ProcHold(bool on) override { procSet = true, procOn = on; }
  float CameraTurnX() override {
    log(kTurnX);
    return g_a.turnX;
  }
  float CameraTurnY() override {
    log(kTurnY);
    return g_a.turnY;
  }
  void AimFlag(bool on) override { aimSet = true, aimOn = on; }
  float TimeInState() override {
    log(kTime);
    return g_a.time;
  }
  void AimUpdate() override { log(kAimUpdate); }
  float AimYaw() override {
    log(kYaw);
    return g_a.yaw;
  }
  float AimPitch() override {
    log(kPitch);
    return g_a.pitch;
  }
  int32_t GraphInt(uint32_t hash) override {
    log(kGetInt, 0, hash);
    return g_a.graphInt;
  }
  uint64_t LayerInstance() override {
    log(kLayer, g_a.inst);
    return g_a.inst ? kInst : 0;
  }
  uint32_t InstanceClass(uint64_t) override { return g_a.instClass; }
  void InstanceFloat(uint64_t inst, uint32_t hash, float v) override { log(kInstFloat, inst, hash, v); }
  void InstanceDone(uint64_t) override { instDone = true; }
  void BaseExit() override { log(kExit); }
  void CameraJumpBlend() override { jumpBlend = true; }
  Vec3 ActorPosition() override {
    log(kPos);
    return g_a.pos;
  }
  float EventTime(uint32_t tag) override {
    log(kEvent, 0, tag);
    return g_a.events[tag == 0xfaac5e2];
  }
  float TimeInPhase() override {
    log(kPhaseTime);
    return g_a.phaseTime;
  }
  bool AtTarget() override {
    log(kAtTarget);
    return g_a.atTarget;
  }
  bool PlayImpact() override {
    if (!g_a.hasCam || !g_a.hasC80) return false;
    log(kImpact);
    return true;
  }
};

void put(uint8_t* at, const void* p) { std::memcpy(at, &p, 8); }

float any(Rng& r, float a, float b) {
  return r.chance(3) ? __builtin_nanf("") : r.chance(5) ? 0.0f : r.chance(3) ? -0.0f : r.uni(a, b);
}

void answers(Rng& r, bool batchB) {
  g_a.refHandle = uint32_t(r.next());
  g_a.c128f68 = r.chance(70) ? 0 : uint32_t(r.next());
  static const uint32_t kClasses[] = {0xf0d04aa7, 0xc8a42f82, 0x6ef065cd, 0x90f34330};
  g_a.instClass = r.chance(80) ? kClasses[r.next() % 4] : uint32_t(r.next());
  g_a.graphInt = r.chance(50) ? 0 : int32_t(r.next());
  for (float& c : g_a.cfg) c = r.chance(30) ? 0.5f : r.uni(0, 1);
  g_a.ahead = r.uni(0, 5), g_a.behind = r.uni(0, 5);
  for (float& g : g_a.graphFloat) g = any(r, 0, 1);
  const bool turning = r.chance(40);
  g_a.turnX = turning ? any(r, -1, 1) : r.uni(-0.06f, 0.06f);
  g_a.turnY = turning ? any(r, -1, 1) : r.uni(-0.06f, 0.06f);
  g_a.time = r.chance(10) ? 1.5f : r.uni(0, 3);
  g_a.yaw = r.chance(5) ? 3.5f : any(r, -3.2f, 3.2f);
  g_a.pitch = r.chance(5) ? -1.6f : any(r, -1.6f, 1.6f);
  g_a.phaseTime = r.uni(0, 1.5f);
  for (float& e : g_a.events) e = r.chance(20) ? -1.0f : r.chance(5) ? 0.0f : r.uni(0, 1.5f);
  g_a.combat = r.chance(15), g_a.dd50 = r.chance(15), g_a.inst = r.chance(80), g_a.atTarget = r.chance(40);
  g_a.hasCam = batchB || r.chance(80), g_a.hasC80 = r.chance(80), g_a.hasAim = batchB || r.chance(80);
  g_a.has2d8 = r.chance(70), g_a.hasMatrix = r.chance(85);
  g_a.pos = {r.uni(-5, 5), r.uni(-5, 5), r.uni(-5, 5)};
  if (r.chance(3)) g_a.pos = g_ref.point;
  g_a.camActorPos = {r.uni(-50, 50), r.uni(-50, 50), r.uni(-50, 50)};
  for (float& m : reinterpret_cast<float(&)[16]>(g_matrix)) m = r.uni(-1, 1);
  for (int i = 0x760; i < 0x76c; i += 4) {
    const float v = r.uni(-1, 1);
    std::memcpy(g_tm + i, &v, 4);
  }
  const float mag = r.chance(20) ? 0.0f : r.uni(0, 1);
  std::memcpy(g_tm + 0x7d4, &mag, 4);
  g_proc[0x178] = r.chance(40) ? 5 : uint8_t(r.next() % 6);
  std::memcpy(g_c128 + 0x68, &g_a.c128f68, 4);
  std::memcpy(g_inst, &g_a.instClass, 4);
  const uint32_t instFlags = uint32_t(r.next());
  std::memcpy(g_inst + 4, &instFlags, 4);
  put(g_actor, g_a.hasMatrix ? &g_matrix : nullptr);
  put(g_cache + 0x80, g_a.hasC80 ? g_c80 : nullptr);
  put(g_cache + 0x108, g_a.hasCam ? g_cam : nullptr);
  put(g_cache + 0x118, g_a.hasAim ? g_aim : nullptr);
  put(g_cache + 0x2d8, g_a.has2d8 ? g_c2d8 : nullptr);
}

enum Step { kPerchEnter, kPerchBatch, kPerchExit, kIdleEnter, kIdleA, kIdleB, kIdleExit, kSteps };
const char* const kStepNames[] = {"perch OnEnter", "perch batch", "perch OnExit", "idle OnEnter",
                                  "idle batch A",  "idle batch B", "idle OnExit"};

}  // namespace

int main(int argc, char** argv) {
  const long cases = argc > 1 ? std::atol(argv[1]) : 1000000;
  _mm_setcsr(_mm_getcsr() | 0x8040);
  ts::Oracle& o = ts::Oracle::get();
  o.exe.patch_jump(0x3678b70, (const void*)&s_base);
  o.exe.patch_jump(0xfaa0a0, (const void*)&s_setRef);
  o.exe.patch_jump(0xf952b0, (const void*)&s_refHandle);
  o.exe.patch_jump(0x1203c30, (const void*)&s_sides);
  o.exe.patch_jump(0x28a42c0, (const void*)&s_ensure);
  o.exe.patch_jump(0x29b9ef0, (const void*)&s_register);
  o.exe.patch_jump(0x28d2a10, (const void*)&s_getVar);
  o.exe.patch_jump(0x28cebc0, (const void*)&s_setFloat);
  o.exe.patch_jump(0x28cb150, (const void*)&s_reset);
  o.exe.patch_jump(0x1219370, (const void*)&s_batchA);
  o.exe.patch_jump(0x12193c0, (const void*)&s_batchB);
  o.exe.patch_jump(0x115c720, (const void*)&s_combat);
  o.exe.patch_jump(0x115dd50, (const void*)&s_dd50);
  o.exe.patch_jump(0x119f3f0, (const void*)&s_proc);
  o.exe.patch_jump(0x3673d70, (const void*)&s_time);
  o.exe.patch_jump(0xf68eb0, (const void*)&s_aimUpdate);
  o.exe.patch_jump(0x28d2480, (const void*)&s_handle);
  o.exe.patch_jump(0x28b6720, (const void*)&s_lookup);
  o.exe.patch_jump(0x28db050, (const void*)&s_instFloat);
  o.exe.patch_jump(0x1219040, (const void*)&s_exit);
  o.exe.patch_jump(0x29ba760, (const void*)&s_pos);
  o.exe.patch_jump(0x3256ed0, (const void*)&s_event);
  o.exe.patch_jump(0x3673d20, (const void*)&s_phaseTime);
  o.exe.patch_jump(0x134d5d0, (const void*)&s_atTarget);
  o.exe.patch_jump(0x107dad0, (const void*)&s_cfg80);
  const Mat4 identity{{{1.0f, 0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f, 0.0f},
                       {0.0f, 0.0f, 0.0f, 1.0f}}};
  std::memcpy(o.exe.at(0xa019980), &identity, sizeof identity);  // filled by a static initializer in the game
  g_handler = o.exe.at(0x120b180);
  g_beamCollision = o.exe.at(0xb1f12f0);
  std::memcpy(&g_msgId, o.exe.at(0xba45e18), 8);
  g_impactName = o.exe.at(0x545c8f8);
  g_locVt[0x98 / 8] = o.exe.at(0x1203a40);
  g_camVt[0x90 / 8] = (void*)&s_turnX;
  g_camVt[0x98 / 8] = (void*)&s_turnY;
  g_camVt[0xc0 / 8] = (void*)&s_impact;
  g_aimVt[0x58 / 8] = (void*)&s_yaw;
  g_aimVt[0x50 / 8] = (void*)&s_pitch;
  using Enter = MSABI void (*)(void*, const void*);
  using Batch = MSABI void (*)(void*, float);
  using Exit = MSABI void (*)(void*);
  const auto perchEnter = o.fn<Enter>(0x134e190), idleEnter = o.fn<Enter>(0x120a330);
  const auto perchBatch = o.fn<Exit>(0x134ea20), perchExit = o.fn<Exit>(0x134e570), idleExit = o.fn<Exit>(0x120afd0);
  const auto idleA = o.fn<Batch>(0x1204d00), idleB = o.fn<Batch>(0x120b370);

  put(g_cache + 0x50, g_graph);
  put(g_cache + 0xd8, g_o);
  put(g_cache + 0x128, g_c128);
  put(g_cam, g_camVt);
  put(g_cam + 0x3a8, g_camActor);
  put(g_aim, g_aimVt);

  Rng r(1);
  long failed = 0, steps[kSteps] = {}, looks = 0, springs = 0, impacts = 0, blends = 0;
  for (long n = 0; n < cases && failed < 10; n++) {
    const bool perch = r.chance(50);
    for (uint8_t& b : g_loc) b = uint8_t(r.next());
    for (uint8_t& b : g_proc) b = uint8_t(r.next());
    for (uint8_t& b : g_aim) b = uint8_t(r.next());
    for (uint8_t& b : g_cam) b = uint8_t(r.next());
    for (uint8_t& b : g_c2d8) b = uint8_t(r.next());
    for (uint8_t& b : g_cfg80) b = uint8_t(r.next());
    put(g_cam, g_camVt);
    put(g_cam + 0x3a8, g_camActor);
    put(g_aim, g_aimVt);
    put(g_loc, g_locVt);
    put(g_loc + 0x10, g_actor);
    put(g_loc + 0x110, g_tm);
    put(g_loc + 0x128, g_cache);
    put(g_loc + 0x140, &g_ref);
    if (r.chance(30)) g_loc[0x1ac] = 0;
    if (r.chance(30)) g_loc[0x1d4] = r.chance(50);
    if (r.chance(30)) g_loc[0x1dd] = 0;
    if (r.chance(40)) {
      const float t = r.chance(50) ? -1.0f : r.uni(0, 1.5f);
      std::memcpy(g_loc + (perch ? 0x1d4 : 0x1cc), &t, 4);
    }
    g_ref.point = {r.uni(-5, 5), r.uni(-5, 5), r.uni(-5, 5)};
    g_ref.tangent = {r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)};
    for (uint8_t& b : g_req) b = uint8_t(r.next());
    const uint32_t anim = r.chance(50) ? 0 : uint32_t(r.next());
    std::memcpy(g_req + (perch ? 0x48 : 0x3c), &anim, 4);
    for (int at : {0x3b, 0x44, 0x4b, 0x4c, 0x4d, 0x50}) g_req[at] = r.chance(50) ? 0 : uint8_t(1 + r.next() % 255);

    PerchEnterLocal pl;
    BeamIdleLocal il;
    uint8_t* port = perch ? reinterpret_cast<uint8_t*>(&pl) : reinterpret_cast<uint8_t*>(&il);
    const size_t size = perch ? sizeof pl : sizeof il;
    std::memcpy(port, g_loc, size);

    std::vector<Step> run;
    if (r.chance(70)) run.push_back(perch ? kPerchEnter : kIdleEnter);
    const int batches = int(r.next() % 6);
    for (int i = 0; i < batches; i++)
      run.push_back(perch ? kPerchBatch : r.chance(50) ? kIdleA : kIdleB);
    if (r.chance(50)) run.push_back(perch ? kPerchExit : kIdleExit);

    for (Step s : run) {
      answers(r, s == kIdleB);
      const float dt = r.chance(5) ? 0.0f : r.uni(0.005f, 0.05f);
      uint8_t proc1a8 = g_proc[0x1a8], aim1b4 = g_aim[0x1b4];
      uint8_t c2d8[4], cam[0x20];
      std::memcpy(c2d8, g_c2d8 + 0x240, 4);
      std::memcpy(cam, g_cam + 0x1210, sizeof cam);
      const uint32_t cam788 = *reinterpret_cast<const uint32_t*>(g_cam + 0x788);
      uint32_t inst4;
      std::memcpy(&inst4, g_inst + 4, 4);

      g_log.clear();
      switch (s) {
        case kPerchEnter: perchEnter(g_loc, g_req); break;
        case kPerchBatch: perchBatch(g_loc); break;
        case kPerchExit: perchExit(g_loc); break;
        case kIdleEnter: idleEnter(g_loc, g_req); break;
        case kIdleA: idleA(g_loc, dt); break;
        case kIdleB: idleB(g_loc, dt); break;
        case kIdleExit: idleExit(g_loc); break;
        case kSteps: break;
      }
      const std::vector<Call> exeLog = g_log;
      g_log.clear();
      PortEnv env;
      env.loc = port;
      switch (s) {
        case kPerchEnter:
          PerchEnterLocalOnEnter(pl, *reinterpret_cast<const PerchEnterRequest*>(g_req), g_ref, env);
          break;
        case kPerchBatch: PerchEnterLocalBatch(pl, env); break;
        case kPerchExit: PerchEnterLocalOnExit(pl, env); break;
        case kIdleEnter: BeamIdleLocalOnEnter(il, *reinterpret_cast<const BeamIdleRequest*>(g_req), env); break;
        case kIdleA: BeamBaseLocalBatchA(il.b, dt, env); break;
        case kIdleB: BeamIdleLocalBatchB(il, dt, env); break;
        case kIdleExit: BeamIdleLocalOnExit(il, env); break;
        case kSteps: break;
      }
      if (env.procSet) proc1a8 = uint8_t((proc1a8 & ~2) | (env.procOn ? 2 : 0));
      if (env.aimSet && g_a.hasAim) aim1b4 = uint8_t((aim1b4 & ~0x20) | (env.aimOn ? 0x20 : 0));
      if (env.instDone) inst4 |= 0x2000000;
      if (env.cleared && g_a.has2d8) std::memset(c2d8, 0xff, 4);
      if (env.jumpBlend && g_a.hasCam) {
        const float w = 0.05f, d = 1.5f;
        std::memcpy(cam + 4, &g_a.camActorPos, 12);
        std::memcpy(cam + 0x10, &w, 4);
        std::memcpy(cam + 0x14, &d, 4);
        std::memcpy(cam + 0x18, &cam788, 4);
        cam[0x1c] = cam[0x1d] = 1;
        blends++;
      }
      const bool ok = std::memcmp(g_loc, port, size) == 0 && exeLog == g_log && g_proc[0x1a8] == proc1a8 &&
                      g_aim[0x1b4] == aim1b4 && std::memcmp(g_c2d8 + 0x240, c2d8, 4) == 0 &&
                      std::memcmp(g_cam + 0x1210, cam, sizeof cam) == 0 && std::memcmp(g_inst + 4, &inst4, 4) == 0;
      steps[s]++;
      bool look = false, impact = false;
      for (const Call& c : g_log) look |= c.id == kAimUpdate, impact |= c.id == kImpact;
      looks += look, impacts += impact, springs += look && !g_a.combat && !g_a.dd50;
      if (!ok) {
        failed++;
        size_t at = 0;
        while (at < exeLog.size() && at < g_log.size() && exeLog[at] == g_log[at]) at++;
        std::fprintf(stderr, "case %ld %s: logs %zu/%zu first diff at %zu (exe id %d port id %d), proc %02x/%02x, aim "
                     "%02x/%02x\n", n, kStepNames[s], exeLog.size(), g_log.size(), at,
                     at < exeLog.size() ? exeLog[at].id : -1, at < g_log.size() ? g_log[at].id : -1, g_proc[0x1a8],
                     proc1a8, g_aim[0x1b4], aim1b4);
        for (size_t i = 0; i < size; i++)
          if (g_loc[i] != port[i]) {
            std::fprintf(stderr, "  Local +0x%zx exe %02x port %02x\n", i, g_loc[i], port[i]);
            break;
          }
        break;
      }
    }
  }
  std::printf("beam Local lifecycle: %ld cases (", cases);
  for (int s = 0; s < kSteps; s++) std::printf("%s%ld %s", s ? ", " : "", steps[s], kStepNames[s]);
  std::printf("; %ld camera looks, %ld with the springs, %ld impacts, %ld jump blends), %ld mismatches\n", looks,
              springs, impacts, blends, failed);
  return failed != 0;
}
