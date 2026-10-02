// Oracle test of the slingshot driver HeroStateSlingshotPlantLocal (OnEnter 0x1311330, update 0x1312880 with the
// aim steering 0x1312420, OnExit 0x1311690) and of TransitionSlingshot 0x111bd60 (port/abilities/slingshot.cpp).
// The exe runs on a fake driver, transition manager, pointer cache, input, targeting entry and ZipTarget; each
// engine call goes to a stub that answers and appends a record to a call log, and the port's env appends the same
// records. The charge 0x13129f0 (difftest abilities_slingshot) runs the port's SlingshotCharge on both sides.
// Per case: random driver bytes, request data and answers, then OnEnter, a few updates, OnExit; and a transition
// with a random entry (standard, zip-to-perch or zip point), flags, camera and answers. After each step the driver
// (or the TM byte +0x803, the ZipTarget and the request data) and the logs must match. Needs the game files.
//
//   abilities_slingshot_oracle [cases]
#include <immintrin.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/abilities_slingshot.h"
#include "msm2/abilities_swing_corner.h"
#include "msm2/state_air.h"
#include "msm2/tracker.h"
#include "oracle.h"

using namespace msm2;
using namespace msm2::abilities;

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
  Vec3 dir() {
    for (;;) {
      Vec3 v{uni(-1, 1), uni(-1, 1), uni(-1, 1)};
      const float l = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
      if (l > 0.1f && l <= 1.0f) return {v.x / l, v.y / l, v.z / l};
    }
  }
};

enum Id {
  kBaseEnter = 1, kPos, kRumble, kCamHold, kCamAsset, kSound, kAxis, kViewReq, kViewUpd, kBaseExit, kRumbleStop,
  kCamRelease, kBlendOut, kShake, kDown, kCombat, kTarget, kPerk, kResolve, kCurve, kEntity, kHeld, kAttach,
  kTracker, kRequest, kChargeDown, kChargePerk, kPBase, kPBaseExit, kHandleId, kMacroSet, kMacroClear, kMoverFlags,
  kRider, kRiderBeam, kRiderOff, kGraphReset, kClip, kRate, kLayer, kEventQ, kNear, kSetFloat, kIkReset, kIkLimits,
  kIk, kBeamComp, kBeamPt, kFacing, kMove, kAnchor, kLines, kLinesFire, kLineRelease
};
struct Call {
  int id;
  uint64_t a;
  uint32_t b;
  float f;
  bool operator==(const Call& o) const {
    return id == o.id && a == o.a && b == o.b && std::memcmp(&f, &o.f, 4) == 0;
  }
};
std::vector<Call> g_log;
void log(int id, uint64_t a = 0, uint32_t b = 0, float f = 0.0f) { g_log.push_back({id, a, b, f}); }
uint32_t bits(float f) {
  uint32_t u;
  std::memcpy(&u, &f, 4);
  return u;
}
uint64_t vbits(const Vec3& v) { return uint64_t(bits(v.x)) << 32 ^ uint64_t(bits(v.y)) << 16 ^ bits(v.z); }

struct Answers {
  Vec3 pos;
  bool axisMap, hasAxis[2];
  float axis[2];  // kMoveY, kMoveX
  bool viewObj, hasRumble, hasCam, shakeEnt, shakeComp;
  uint32_t viewHandle;
  bool down[3];  // kWebZip, kAimMode, kJump
  bool fastPerk;
  float perkValue;
  uint32_t perkOp;
  // transition
  bool combat, entry, perk, held, request, zpObj, zpEntity, zpFrame, attachSlot[2];
  uint64_t attachHandle[2];
  uint8_t zipComp;
  Vec3 zpLocal;
  // processor
  bool reqInst, layerInst, near, riderSlot, riderComp, riderBeamComp, beamSlot, beamComp, beamZp, anchorSlot[2],
      hasLines, hasHero;
  float clipLen, layerLen;
  uint32_t macroHandle, handleIds[3], anchorBone[2];
  Vec3 beamPt, anchorPt[2], facingOut;
  uint8_t facingRet;
} g_a;

alignas(16) uint8_t g_drv[0x190];
alignas(16) uint8_t g_cache[0x300], g_cam[0x400], g_input[0x60], g_rumble[0x10], g_classInfo[0x70];
alignas(16) uint8_t g_cfgSrc[0x10];
alignas(16) SlingshotConfig g_cfg;
alignas(16) uint8_t g_tm[0xb80], g_sm[0x10], g_tinput[0x10], g_combatObj[0x940], g_actor[0x90];
alignas(16) uint8_t g_tracker[0x100];
alignas(16) zip::ZipEntry g_entry;
alignas(16) uint8_t g_zt[0x64];
alignas(16) uint8_t g_zpObj[0x20], g_zpPoint[0xa0];
alignas(16) EntityTransform g_perchEnt;
const EntityTransform* g_perchSlot = &g_perchEnt;  // 0x28a8970 slot: the entity transform pointer
alignas(16) uint8_t g_attachSlot[2][0x10];
alignas(16) uint8_t g_shakeEnt[0x90], g_shakeComp[0x10];
std::vector<uint8_t> g_targeting(0x15100);
alignas(16) uint8_t g_proc[0x190], g_pcache[0x300], g_graph[0x100], g_macroObj[0x10], g_ik[0x10], g_lineSys[0x10];
alignas(16) uint8_t g_pactor[0x90], g_heroMat[0x40], g_riderComp[0x10], g_beamSlotObj[0x90], g_beamComp[0x400];
alignas(16) uint8_t g_beamRail[0x50], g_anchorSlot[2][0x10], g_reqInstObj[0x410], g_layerInstObj[0x410];
void* g_macroVt[0x20];
const void* g_riderCls;
const void* g_beamCls;
constexpr uint32_t kBeamId = 0x4b4b, kAnchorId[2] = {0x5c5c, 0x6d6d}, kReqH = 0x2e9, kLayerH = 0x1a7e;
void* g_rumbleVt[0x20];
void* g_smVt[0x20];
void* g_drvVt[0x20];
const void* g_perkCls;
const void* g_shakeCls;
uint8_t g_td[0x6c];
constexpr uint32_t kTdType = 0x51a6e;
constexpr uint64_t kZpHandle = 0x5a5a0001;
constexpr uint32_t kPerchId = 0x7171, kAttachId[2] = {0x1d1d, 0x2e2e}, kShakeId = 0x3c3c;

void put(uint8_t* at, const void* p) { std::memcpy(at, &p, 8); }

// ---- charge (both sides): the port's SlingshotCharge on the driver
struct ChargeEnv final : SlingshotChargeEnv {
  bool ActionDown(uint32_t action) override {
    log(kChargeDown, action);
    return action == kActionWebZip ? g_a.down[0] : g_a.down[1];
  }
  const PerkModifier* FastChargePerk() override {
    log(kChargePerk);
    static PerkModifier m;
    m.op = g_a.perkOp;
    m.value = g_a.perkValue;
    return g_a.fastPerk ? &m : nullptr;
  }
} g_chargeEnv;

MSABI void s_charge(void* d, float dt) {
  if (d != g_drv) std::abort();
  SlingshotCharge(*reinterpret_cast<SlingshotLocal*>(d), g_cfg, dt, g_chargeEnv);
}

// ---- driver stubs
MSABI void s_baseEnter(const void* d, const void* td) {
  if (d != g_drv || td != g_td) std::abort();
  log(kBaseEnter);
}
MSABI const Vec3* s_pos(const void* d) {
  if (d != g_drv && d != g_proc) std::abort();
  log(kPos);
  return &g_a.pos;
}
MSABI uint32_t* s_actorId(const void* d, uint32_t* out) {
  if (d != g_drv && d != g_proc) std::abort();
  *out = 0x1234;
  return out;
}
MSABI void s_rumbleOn(const void* r, uint32_t a, uint32_t b, float f) {
  if (r != g_rumble) std::abort();
  log(kRumble, a, b, f);
}
MSABI void s_rumbleOff(const void* r, uint32_t a, uint32_t b) {
  if (r != g_rumble) std::abort();
  log(kRumbleStop, a, b);
}
MSABI void s_camHold(const void* c) {
  if (c != g_cam) std::abort();
  log(kCamHold);
}
MSABI const void* s_cfg(const void* src) {
  if (src != g_cfgSrc) std::abort();
  return &g_cfg;
}
MSABI const void* s_asset(const void*, uint64_t id) {
  log(kCamAsset);
  return nullptr;
}
MSABI void s_sound(const void*, uint32_t hash, uint32_t actor) {
  if (actor != 0x1234) std::abort();
  log(kSound, hash);
}
MSABI const void* s_axisFind(const void* map, const uint8_t* key) {
  uint32_t hash;
  std::memcpy(&hash, key + 0x14, 4);
  const int i = hash == 0x73420c96 ? 0 : hash == 0x04453c00 ? 1 : -1;
  if (i < 0) std::abort();
  log(kAxis, hash);
  return g_a.hasAxis[i] ? key : nullptr;
}
MSABI float s_axisValue(const void*, const uint8_t* key) {
  uint32_t hash;
  std::memcpy(&hash, key + 0x14, 4);
  return g_a.axis[hash == 0x73420c96 ? 0 : 1];
}
MSABI const void* s_drvClass(const void* d) {
  if (d != g_drv) std::abort();
  return g_classInfo;
}
MSABI uint32_t* s_viewReq(const void* cam, uint32_t* out, uint64_t r8, const float* params) {
  if (cam != g_cam || r8) std::abort();
  log(kViewReq, vbits({params[0], params[1], params[2]}));
  *out = g_a.viewHandle;
  return out;
}
MSABI const void* s_viewResolve(const uint32_t* h) {
  if (h != reinterpret_cast<const uint32_t*>(g_drv + 0x178)) std::abort();
  return g_a.viewObj ? g_classInfo : nullptr;
}
MSABI void s_viewUpd(const void* obj, const Vec3* aim) {
  if (obj != g_classInfo) std::abort();
  log(kViewUpd, vbits(*aim));
}
MSABI void s_baseExit(const void* d, const void* next) {
  if (d != g_drv) std::abort();
  log(kBaseExit, next != nullptr);
}
MSABI void s_camRelease(const void* c, uint64_t a, uint64_t b) {
  if (c != g_cam || a || b) std::abort();
  log(kCamRelease);
}
MSABI void s_blendOut(const void* at, float a, float b, float c, float d) {
  if (at != g_cam + 0x3a8 || d != 0.01f) std::abort();
  log(kBlendOut, bits(a), bits(b), c);
}
MSABI const void* s_slot(const uint32_t* id) {
  if (*id == kShakeId) return g_a.shakeEnt ? g_shakeEnt : nullptr;
  if (*id == kPerchId) return &g_perchSlot;
  if (*id == kBeamId) return g_a.beamSlot ? g_beamSlotObj : nullptr;
  for (int i = 0; i < 2; i++)
    if (*id == kAnchorId[i]) return g_a.anchorSlot[i] ? g_anchorSlot[i] : nullptr;
  if (*id == 0) return nullptr;
  for (int i = 0; i < 2; i++)
    if (*id == kAttachId[i]) return g_a.attachSlot[i] ? g_attachSlot[i] : nullptr;
  std::abort();
}
MSABI const void* s_compActor(const uint8_t* at, const void* cls) {
  if (at == g_shakeEnt + 0x80 && cls == g_shakeCls) return g_a.shakeComp ? g_shakeComp : nullptr;
  if (at == g_pactor + 0x80 && cls == g_riderCls) return g_a.riderComp ? g_riderComp : nullptr;
  if (at == g_beamSlotObj + 0x80 && cls == g_beamCls) return g_a.beamComp ? g_beamComp : nullptr;
  if (at == g_actor + 0x80 && cls == g_perkCls) {
    log(kPerk);
    return g_a.perk ? g_actor : nullptr;
  }
  std::abort();
}
MSABI const void* s_compList(const uint8_t* at, const void* cls) {
  if (at == g_shakeEnt + 0x58 && cls == g_shakeCls) return g_a.shakeComp ? g_shakeComp : nullptr;
  if (at == g_pactor + 0x58 && cls == g_riderCls) return g_a.riderComp ? g_riderComp : nullptr;
  if (at == g_beamSlotObj + 0x58 && cls == g_beamCls) return g_a.beamComp ? g_beamComp : nullptr;
  if (at == g_actor + 0x58 && cls == g_perkCls) {
    log(kPerk);
    return g_a.perk ? g_actor : nullptr;
  }
  std::abort();
}
MSABI void s_shakeA(const void* c, float a, float b) {
  if (c != g_shakeComp || a != 30.0f || b != 0.0f) std::abort();
  log(kShake, 1);
}
MSABI void s_shakeB(const void* c, float a) {
  if (c != g_shakeComp || a != 3.0f) std::abort();
  log(kShake, 2);
}

// ---- transition stubs
MSABI bool s_down(const void* in, uint32_t hash, uint8_t one) {
  if (in != g_tinput || one != 1) std::abort();
  log(kDown, hash);
  return hash == kActionAimMode ? g_a.down[1] : hash == kActionJump ? g_a.down[2] : (std::abort(), false);
}
MSABI bool s_held(const void* in, uint32_t hash, float minHold, float maxAge, uint8_t a, uint8_t b) {
  if (in != g_tinput || hash != kActionJump || minHold != 0.2f || maxAge != -1.0f || a || b) std::abort();
  log(kHeld);
  return g_a.held;
}
MSABI const void* s_target(const void* t, uint32_t* count) {
  if (t != g_targeting.data() || count) std::abort();
  log(kTarget);
  return g_a.entry ? &g_entry : nullptr;
}
MSABI const void* s_resolve(const uint64_t* h) {
  if (!*h) return nullptr;
  log(kResolve, *h);
  if (*h != kZpHandle) return nullptr;
  return g_a.zpObj ? g_zpObj : nullptr;
}
MSABI Vec3* s_curve(const void* at, Vec3* out, float t) {
  if (at != g_zpPoint + 0x80) std::abort();
  log(kCurve, 0, bits(t));
  *out = g_a.zpLocal;
  return out;
}
MSABI void s_attach(uint64_t* dst, const void* slot) {
  for (int i = 0; i < 2; i++)
    if (slot && slot == g_attachSlot[i]) {
      log(kAttach, g_a.attachHandle[i]);
      *dst = g_a.attachHandle[i];
      return;
    }
  if (slot) std::abort();
  log(kAttach, 0);
  *dst = 0;
}
MSABI bool s_request(const void* sm, const void* cls, const uint8_t* td) {
  if (sm != g_sm || cls != ts::Oracle::get().exe.at(0xb2492b0)) std::abort();
  log(kRequest);
  std::memcpy(g_td, td, sizeof g_td);
  return g_a.request;
}

// ---- port envs
struct PortDrvEnv final : SlingshotEnterEnv, SlingshotStepEnv, SlingshotExitEnv {
  void BaseEnter() override { log(kBaseEnter); }
  Vec3 ActorPosition() override {
    log(kPos);
    return g_a.pos;
  }
  void Rumble() override { log(kRumble, 0x26, 2, 0.0f); }
  void CameraHold() override { log(kCamHold); }
  void CameraBlendIn(const SlingshotConfig&) override { log(kCamAsset); }
  void EnterSound() override { log(kSound, 0xc05fd6bc); }
  bool ActionDown(uint32_t action) override { return g_chargeEnv.ActionDown(action); }
  const PerkModifier* FastChargePerk() override { return g_chargeEnv.FastChargePerk(); }
  float Axis(uint32_t action) override {
    if (!g_a.axisMap) return 0.0f;
    log(kAxis, action);
    const int i = action == 0x73420c96 ? 0 : 1;
    return g_a.hasAxis[i] ? g_a.axis[i] : 0.0f;
  }
  uint32_t AimViewRequest(const Vec3& aim) override {
    log(kViewReq, vbits(aim));
    return g_a.viewHandle;
  }
  void AimViewUpdate(uint32_t, const Vec3& aim) override {
    if (g_a.viewObj) log(kViewUpd, vbits(aim));
  }
  void BaseExit() override { log(kBaseExit, next); }
  bool HasRumble() override { return g_a.hasRumble; }
  void RumbleStop() override { log(kRumbleStop, 0x26, 2); }
  void RumbleRelease() override { log(kRumble, 0x4d, 2, 1.0f); }
  bool HasCamera() override { return g_a.hasCam; }
  void CameraRelease() override { log(kCamRelease); }
  void CameraBlendOut(const SlingshotConfig& c) override {
    float a, b, d;
    std::memcpy(&a, reinterpret_cast<const uint8_t*>(&c) + 0x1ec, 4);
    std::memcpy(&b, reinterpret_cast<const uint8_t*>(&c) + 0x1f0, 4);
    std::memcpy(&d, reinterpret_cast<const uint8_t*>(&c) + 0x1f4, 4);
    log(kBlendOut, bits(a), bits(b), std::fabs(d) > 1e-10f ? 1.0f / d : 0.0f);
  }
  void CameraShake() override {
    if (g_a.shakeEnt && g_a.shakeComp) log(kShake, 1), log(kShake, 2);
  }
  void CancelSound() override { log(kSound, 0x6cf989ce); }
  bool next = false;
};

struct PortTransitionEnv final : SlingshotTransitionEnv {
  const zip::ZipEntry* Target() override {
    log(kTarget);
    return g_a.entry ? &g_entry : nullptr;
  }
  bool ZipPointEntity(const uint32_t h[2]) override {
    uint64_t v;
    std::memcpy(&v, h, 8);
    log(kResolve, v);
    return v == kZpHandle && g_a.zpObj && g_a.zpEntity;
  }
  bool ZipPointFrame(const uint32_t h[2], float t, Mat4& m, Vec3& local) override {
    uint64_t v;
    std::memcpy(&v, h, 8);
    log(kResolve, v);
    if (v != kZpHandle || !g_a.zpObj || !g_a.zpFrame) return false;
    std::memcpy(&m, g_zpPoint, sizeof m);
    if (g_zpPoint[0x5f] != 4) return false;
    log(kCurve, 0, bits(t));
    local = g_a.zpLocal;
    return true;
  }
  uint64_t AttachHandle(uint32_t id) override {
    const int i = id == kAttachId[0] ? 0 : 1;
    const uint64_t h = g_a.attachSlot[i] ? g_a.attachHandle[i] : 0;
    log(kAttach, h);
    return h;
  }
  EntityTransform AttachEntity(uint32_t) override { std::abort(); }
  uint32_t Random() override { std::abort(); }
  bool ActionDown(uint32_t action) override {
    log(kDown, action);
    return action == kActionAimMode ? g_a.down[1] : g_a.down[2];
  }
  bool CombatBlocked() override { return g_a.combat; }
  uint8_t TargetingZipComp() override { return g_a.zipComp; }
  bool Perk() override {
    log(kPerk);
    return g_a.perk;
  }
  Mat4 EntityWorld(uint32_t id) override {
    if (id != kPerchId) std::abort();
    return WorldMatrix(g_perchEnt);
  }
  bool JumpHeld() override {
    log(kHeld);
    return g_a.held;
  }
  void Rumble() override { log(kRumble, 0x26, 2, 0.05f); }
  void Tracker88(uint32_t h[2], float* param) override {
    std::memcpy(h, g_tracker + 0x88, 8);
    std::memcpy(param, g_tracker + 0x90, 4);
  }
  bool Request(const SlingshotTD& td) override {
    log(kRequest);
    std::memcpy(g_td, &td, sizeof g_td);
    return g_a.request;
  }
};

// ---- processor stubs
MSABI void s_pBase(const void* p, const void* td) {
  if (p != g_proc || td != g_td) std::abort();
  log(kPBase);
}
MSABI void s_pBaseExit(const void* p) {
  if (p != g_proc) std::abort();
  log(kPBaseExit);
}
MSABI uint32_t* s_handleId(const uint64_t* h, uint32_t* out) {
  const uint8_t* at = reinterpret_cast<const uint8_t*>(h);
  const int i = at == g_td + 0x38 ? 0 : at == g_td + 0x30 ? 1 : at == g_td + 0x24 ? 2 : -1;
  if (i < 0) std::abort();
  log(kHandleId, *h);
  *out = g_a.handleIds[i];
  return out;
}
MSABI uint32_t s_macroSet(const void* m, uint32_t bits) {
  if (m != g_macroObj) std::abort();
  log(kMacroSet, bits);
  return g_a.macroHandle;
}
MSABI void s_macroClear(const void* m, uint32_t h) {
  if (m != g_macroObj) std::abort();
  log(kMacroClear, h);
}
MSABI void s_moverFlags(const void* p, uint8_t a, uint8_t b, uint8_t c) {
  if (p != g_proc) std::abort();
  log(kMoverFlags, a, b, c);
}
MSABI void s_rider(const void* comp, uint32_t id, uint8_t one, uint64_t zero) {
  if (comp != g_riderComp || one != 1 || zero) std::abort();
  log(kRider, id);
}
MSABI void s_riderBeam(const void* comp, uint32_t actor) {
  if (comp != g_beamComp || actor != 0x1234) std::abort();
  log(kRiderBeam);
}
MSABI void s_riderOff(const void* comp, uint64_t zero) {
  if (comp != g_riderComp || zero) std::abort();
  log(kRiderOff);
}
MSABI void s_graphReset(const void* g, uint64_t r) {
  if (g != g_graph || r) std::abort();
  log(kGraphReset);
}
MSABI uint32_t* s_clip(const void* g, uint32_t* h, uint32_t anim, uint64_t r9, float rate, uint64_t a6) {
  if (g != g_graph || r9 || a6) std::abort();
  log(kClip, anim, 0, rate);
  *h = kReqH;
  return h;
}
MSABI void* s_inst(const void*, uint32_t h) {
  if (h == kReqH) return g_a.reqInst ? g_reqInstObj : nullptr;
  if (h == kLayerH) {
    log(kLayer);
    return g_a.layerInst ? g_layerInstObj : nullptr;
  }
  std::abort();
}
MSABI uint32_t* s_layerHandle(const void* at, uint32_t* out, uint64_t r8) {
  if (at != g_graph + 0x70 || r8) std::abort();
  *out = kLayerH;
  return out;
}
MSABI void s_rate(const void* g, float rate, uint64_t layer) {
  if (g != g_graph || layer) std::abort();
  log(kRate, 0, 0, rate);
}
MSABI const void* s_event(const void* actor, const void* inst, uint32_t tag) {
  if (actor != g_pactor || inst != g_layerInstObj || tag != 0xc2b52c3b) std::abort();
  log(kEventQ);
  return nullptr;
}
MSABI bool s_near(const void* g, float thr, uint64_t layer) {
  if (g != g_graph || layer) std::abort();
  log(kNear, 0, bits(thr));
  return g_a.near;
}
MSABI void s_setFloat(const void* g, uint32_t hash, float v) {
  if (g != g_graph) std::abort();
  log(kSetFloat, 0, hash, v);
}
MSABI void s_ikReset(const void* ik) {
  if (ik != g_ik) std::abort();
  log(kIkReset);
}
MSABI void s_ikLimits(const void* ik, float lo, float hi) {
  if (ik != g_ik) std::abort();
  log(kIkLimits, bits(lo), bits(hi));
}
MSABI void s_ik(const void* ik, float dt, const Vec3* t, uint8_t one) {
  if (ik != g_ik || one != 1) std::abort();
  log(kIk, vbits(*t), 0, dt);
}
MSABI void s_beamA(const void* comp, uint32_t actor, float t, float rail, float eps, uint8_t a, uint32_t b, uint8_t c,
                   uint8_t d) {
  if (comp != g_beamComp || actor != 0x1234) std::abort();
  float r48;
  std::memcpy(&r48, g_beamRail + 0x48, 4);
  if (rail != r48 || eps != 0.001f || a != 1 || b || c || d) std::abort();
  log(kBeamComp, 0, bits(t));
}
MSABI Vec3* s_beamPt(const void* comp, Vec3* out, float t, uint64_t r9) {
  if (comp != g_beamComp || r9) std::abort();
  log(kBeamPt, 0, bits(t));
  *out = g_a.beamPt;
  return out;
}
MSABI uint8_t s_facing(const void* g, Vec3* f, const wallrun::FacingRequest* r) {
  if (g != g_graph) std::abort();
  log(kFacing, vbits(r->dir), bits(r->max_rate) ^ bits(r->f10) ^ r->f18 << 8 ^ r->f19 << 16 ^ r->f1a << 24, r->f14);
  log(kFacing, vbits(*f));
  *f = g_a.facingOut;
  return g_a.facingRet;
}
MSABI void s_move(const void* p, const Vec3* d, const Vec3* f, uint8_t face) {
  if (p != g_proc) std::abort();
  log(kMove, vbits(*d), face);
  log(kMove, vbits(*f));
}
MSABI Vec3* s_anchor(Vec3* out, const void* slot, uint32_t* bone) {
  const int i = slot == g_anchorSlot[0] ? 0 : slot == g_anchorSlot[1] ? 1 : -1;
  if (i < 0) std::abort();
  log(kAnchor, i);
  *out = g_a.anchorPt[i];
  *bone = g_a.anchorBone[i];
  return out;
}
MSABI void s_lines(const void* p, uint8_t exiting) {
  if (p != g_proc) std::abort();
  log(kLines, exiting);
}
MSABI void s_linesFire(const void* p, float dt) {
  if (p != g_proc) std::abort();
  log(kLinesFire, 0, 0, dt);
}
MSABI void s_lineRelease(const void* sys, uint32_t* h, uint64_t a, uint64_t b) {
  if (sys != g_lineSys || a || b) std::abort();
  log(kLineRelease, *h);
  *h = 0;
}

struct PortProcEnv final : SlingshotProcEnv {
  const SlingshotTD* td = nullptr;
  void BaseEnter() override { log(kPBase); }
  void BaseExit() override { log(kPBaseExit); }
  uint32_t HandleId(const uint32_t h[2]) override {
    uint64_t v;
    std::memcpy(&v, h, 8);
    log(kHandleId, v);
    return g_a.handleIds[h == td->leftHandle ? 0 : h == td->rightHandle ? 1 : 2];
  }
  uint32_t MacroSet(uint32_t b) override {
    log(kMacroSet, b);
    return g_a.macroHandle;
  }
  void MacroClear(uint32_t h) override { log(kMacroClear, h); }
  void MoverFlags(bool a, bool b, bool c) override { log(kMoverFlags, a, b, c); }
  void RiderAttach(uint32_t id) override {
    if (id != kBeamId || !g_a.beamSlot) return;
    if (g_a.riderComp) log(kRider, id);
    if (g_a.beamComp) log(kRiderBeam);
  }
  void RiderDetach() override {
    if (g_a.riderComp) log(kRiderOff);
  }
  void GraphReset() override { log(kGraphReset); }
  uint64_t RequestClip(uint32_t anim, float rate) override {
    log(kClip, anim, 0, rate);
    return kReqH;
  }
  float ClipLength(uint64_t) override { return g_a.reqInst ? g_a.clipLen : 1.0f; }
  void SetRate(float r) override { log(kRate, 0, 0, r); }
  bool LineEvent(float*, uint64_t*) override {
    log(kLayer);
    if (g_a.layerInst) log(kEventQ);
    return false;
  }
  bool NearEnd(float thr) override {
    log(kNear, 0, bits(thr));
    return g_a.near;
  }
  float LayerLength() override {
    log(kLayer);
    return g_a.layerInst ? g_a.layerLen : 0.0f;
  }
  void SetGraphFloat(uint32_t h, float v) override { log(kSetFloat, 0, h, v); }
  void LookAtReset() override { log(kIkReset); }
  void LookAtLimits(float lo, float hi) override { log(kIkLimits, bits(lo), bits(hi)); }
  void LookAt(float dt, const Vec3& t) override { log(kIk, vbits(t), 0, dt); }
  Vec3 ActorPosition() override {
    log(kPos);
    return g_a.pos;
  }
  Mat4 HeroMatrix() override {
    Mat4 m;
    std::memcpy(&m, g_a.hasHero ? g_heroMat : ts::Oracle::get().exe.at(0xa019980), sizeof m);
    return m;
  }
  bool BeamComponentPoint(uint32_t id, float t, Vec3* p) override {
    if (id != kBeamId || !g_a.beamSlot || !g_a.beamComp) return false;
    log(kBeamComp, 0, bits(t));
    log(kBeamPt, 0, bits(t));
    *p = g_a.beamPt;
    return true;
  }
  bool BeamZipPointFrame(uint32_t id, float t, Mat4& m, Vec3& local) override {
    if (id != kBeamId || !g_a.beamSlot || !g_a.beamZp || g_zpPoint[0x5f] != 4) return false;
    std::memcpy(&m, g_zpPoint, sizeof m);
    log(kCurve, 0, bits(t));
    local = g_a.zpLocal;
    return true;
  }
  uint8_t Facing(Vec3* f, const wallrun::FacingRequest& r) override {
    log(kFacing, vbits(r.dir), bits(r.max_rate) ^ bits(r.f10) ^ r.f18 << 8 ^ r.f19 << 16 ^ r.f1a << 24, r.f14);
    log(kFacing, vbits(*f));
    *f = g_a.facingOut;
    return g_a.facingRet;
  }
  void HeroMove(const Vec3& d, const Vec3& f, bool face) override {
    log(kMove, vbits(d), face);
    log(kMove, vbits(f));
  }
  bool AnchorFollow(uint32_t id, Vec3* p, uint32_t* bone) override {
    const int i = id == kAnchorId[0] ? 0 : id == kAnchorId[1] ? 1 : -1;
    if (i < 0 || !g_a.anchorSlot[i]) return false;
    log(kAnchor, i);
    *p = g_a.anchorPt[i];
    *bone = g_a.anchorBone[i];
    return true;
  }
  void WebLines(bool exiting) override { log(kLines, exiting); }
  void WebLinesFire(float dt) override { log(kLinesFire, 0, 0, dt); }
  bool HasLineSystem() override { return g_a.hasLines; }
  void LineRelease(uint32_t* h) override {
    log(kLineRelease, *h);
    *h = 0;
  }
};

void procAnswers(Rng& r) {
  g_a.pos = {r.uni(-20, 20), r.uni(-5, 5), r.uni(-20, 20)};
  g_a.reqInst = r.chance(80);
  g_a.layerInst = r.chance(80);
  g_a.near = r.chance(40);
  g_a.clipLen = r.uni(0.1f, 2);
  g_a.layerLen = r.uni(0.1f, 2);
  g_a.riderComp = r.chance(60);
  g_a.beamComp = r.chance(40);
  g_a.beamZp = r.chance(60);
  g_a.hasHero = r.chance(90);
  g_a.beamPt = {r.uni(-20, 20), r.uni(-5, 5), r.uni(-20, 20)};
  for (int i = 0; i < 2; i++) {
    g_a.anchorPt[i] = {r.uni(-20, 20), r.uni(-5, 5), r.uni(-20, 20)};
    g_a.anchorBone[i] = uint32_t(r.next() % 100);
  }
  g_a.facingOut = r.dir();
  g_a.facingRet = uint8_t(r.next() & 1);
  g_a.zpLocal = {r.uni(-3, 3), r.uni(-3, 3), r.uni(-3, 3)};
  g_a.hasLines = r.chance(80);
}

// ---- tracker rewards of the launch: boost 0xf37bf0, aero 0xf2d830
struct BonusHost final : tracker::TrackerHost {
  float bonus = 0.0f;
  void FallModeTag(uint32_t) override {}
  void ReleaseEvent() override {}
  float BonusSum(uint32_t off) override { return off == 8 ? bonus : bonus * 0.5f; }
} g_bonus;
tracker::MomentumConfig g_mcfg;
alignas(16) uint8_t g_trkPlayer[0x100], g_swingCfg[0x1100];
MSABI void s_fallMomentum(tracker::Tracker* t, float rate, float limit, float min) {
  tracker::FallMomentum(*t, g_bonus, g_mcfg, rate, limit, min);
}
MSABI const uint8_t* s_swingCfg(const void* at) {
  if (at != *reinterpret_cast<void* const*>(g_trkPlayer + 0x80)) std::abort();
  return g_swingCfg;
}

bool sameLogs(const std::vector<Call>& a, const std::vector<Call>& b) { return a == b; }

void dumpLog(const char* tag, const std::vector<Call>& l) {
  std::printf("  %s:", tag);
  for (const Call& c : l) std::printf(" %d(%llx,%x,%a)", c.id, (unsigned long long)c.a, c.b, c.f);
  std::printf("\n");
}

void randomAnswers(Rng& r) {
  g_a.pos = {r.uni(-20, 20), r.uni(-5, 5), r.uni(-20, 20)};
  for (int i = 0; i < 2; i++) {
    g_a.hasAxis[i] = r.chance(85);
    g_a.axis[i] = r.chance(20) ? 0.0f : r.chance(10) ? (r.chance(50) ? 1.0f : -1.0f) : r.uni(-1, 1);
  }
  g_a.viewObj = r.chance(70);
  g_a.viewHandle = uint32_t(r.next());
  g_a.hasRumble = r.chance(80);
  g_a.hasCam = r.chance(80);
  g_a.shakeEnt = r.chance(70);
  g_a.shakeComp = r.chance(70);
  for (bool& d : g_a.down) d = r.chance(70);
  g_a.fastPerk = r.chance(30);
  g_a.perkOp = uint32_t(r.next() % 4);
  g_a.perkValue = r.uni(0.5f, 2);
}

}  // namespace

int main(int argc, char** argv) {
  const long cases = argc > 1 ? std::atol(argv[1]) : 200000;
  _mm_setcsr(_mm_getcsr() | 0x8040);
  ts::Oracle& o = ts::Oracle::get();
  o.exe.patch_jump(0x13129f0, (const void*)&s_charge);
  o.exe.patch_jump(0x3678b70, (const void*)&s_baseEnter);
  o.exe.patch_jump(0x29ba760, (const void*)&s_pos);
  o.exe.patch_jump(0x29ba730, (const void*)&s_actorId);
  o.exe.patch_jump(0x105c230, (const void*)&s_camHold);
  o.exe.patch_jump(0x107dc30, (const void*)&s_cfg);
  o.exe.patch_jump(0x3093c20, (const void*)&s_asset);
  o.exe.patch_jump(0x2a3eea0, (const void*)&s_sound);
  o.exe.patch_jump(0x29e1050, (const void*)&s_axisFind);
  o.exe.patch_jump(0x29de7d0, (const void*)&s_axisValue);
  o.exe.patch_jump(0x105fce0, (const void*)&s_viewReq);
  o.exe.patch_jump(0x29bd7b0, (const void*)&s_viewResolve);
  o.exe.patch_jump(0x9ad7c0, (const void*)&s_viewUpd);
  o.exe.patch_jump(0x119f330, (const void*)&s_baseExit);
  o.exe.patch_jump(0x105c380, (const void*)&s_camRelease);
  o.exe.patch_jump(0xf7bf50, (const void*)&s_blendOut);
  o.exe.patch_jump(0x28a8970, (const void*)&s_slot);
  o.exe.patch_jump(0x29bd860, (const void*)&s_compActor);
  o.exe.patch_jump(0x29bea20, (const void*)&s_compList);
  o.exe.patch_jump(0x3333f10, (const void*)&s_shakeA);
  o.exe.patch_jump(0x3333eb0, (const void*)&s_shakeB);
  o.exe.patch_jump(0x1056910, (const void*)&s_down);
  o.exe.patch_jump(0x1056430, (const void*)&s_held);
  o.exe.patch_jump(0x1148ac0, (const void*)&s_target);
  o.exe.patch_jump(0x34d2d20, (const void*)&s_resolve);
  o.exe.patch_jump(0x310f440, (const void*)&s_curve);
  o.exe.patch_jump(0x34d2ea0, (const void*)&s_attach);
  o.exe.ref<uint8_t>(0xb223c42) = 0;
  o.exe.ref<uint32_t>(0xb24932c) = kTdType;
  g_perkCls = o.exe.at(0xb6b6720);
  g_shakeCls = o.exe.at(0xc1fe940);
  g_rumbleVt[0x50 / 8] = (void*)&s_rumbleOn;
  g_rumbleVt[0x58 / 8] = (void*)&s_rumbleOff;
  put(g_rumble, g_rumbleVt);
  g_drvVt[0x48 / 8] = (void*)&s_drvClass;
  put(g_drv, g_drvVt);
  g_smVt[0x50 / 8] = (void*)&s_request;
  put(g_sm, g_smVt);
  put(g_cfgSrc, nullptr);
  std::memcpy(g_cam + 0x1a8, &kShakeId, 4);
  o.exe.patch_jump(0x3673ab0, (const void*)&s_pBase);
  o.exe.patch_jump(0x3674a80, (const void*)&s_pBaseExit);
  o.exe.patch_jump(0x34d2e50, (const void*)&s_handleId);
  o.exe.patch_jump(0x119e8f0, (const void*)&s_moverFlags);
  o.exe.patch_jump(0x3534390, (const void*)&s_rider);
  o.exe.patch_jump(0xba4e20, (const void*)&s_riderBeam);
  o.exe.patch_jump(0x3533ce0, (const void*)&s_riderOff);
  o.exe.patch_jump(0x28cb150, (const void*)&s_graphReset);
  o.exe.patch_jump(0x28c7080, (const void*)&s_clip);
  o.exe.patch_jump(0x28b6720, (const void*)&s_inst);
  o.exe.patch_jump(0x28d2480, (const void*)&s_layerHandle);
  o.exe.patch_jump(0x28ce590, (const void*)&s_rate);
  o.exe.patch_jump(0x3256dd0, (const void*)&s_event);
  o.exe.patch_jump(0x28cb900, (const void*)&s_near);
  o.exe.patch_jump(0x28cebc0, (const void*)&s_setFloat);
  o.exe.patch_jump(0x1160dc0, (const void*)&s_ikReset);
  o.exe.patch_jump(0x1160dd0, (const void*)&s_ikLimits);
  o.exe.patch_jump(0x11618b0, (const void*)&s_ik);
  o.exe.patch_jump(0xba40e0, (const void*)&s_beamA);
  o.exe.patch_jump(0xba4b40, (const void*)&s_beamPt);
  o.exe.patch_jump(0x28c8f30, (const void*)&s_facing);
  o.exe.patch_jump(0x119e880, (const void*)&s_move);
  o.exe.patch_jump(0x13106b0, (const void*)&s_anchor);
  o.exe.patch_jump(0x13111f0, (const void*)&s_lines);
  o.exe.patch_jump(0x1310fa0, (const void*)&s_linesFire);
  o.exe.patch_jump(0xab25e0, (const void*)&s_lineRelease);
  g_riderCls = o.exe.at(0xc22cdf0);
  g_beamCls = o.exe.at(0xae9d900);
  g_macroVt[0x50 / 8] = (void*)&s_macroSet;
  g_macroVt[0x58 / 8] = (void*)&s_macroClear;
  put(g_macroObj, g_macroVt);
  put(g_proc + 0x10, g_pactor);
  put(g_proc + 0xf0, g_pcache);
  put(g_pcache + 0x50, g_graph);
  put(g_pcache + 0xa8, g_macroObj);
  put(g_pcache + 0x1f8, g_ik);
  put(g_beamComp + 0x390, g_beamRail);
  o.exe.patch_jump(0xf2d8d0, (const void*)&s_fallMomentum);
  o.exe.patch_jump(0x107dd00, (const void*)&s_swingCfg);
  put(g_trkPlayer + 0x80, g_trkPlayer + 0x40);
  const auto boostFn = o.fn<MSABI void (*)(void*, float, float, float, float)>(0xf37bf0);
  const auto aeroFn = o.fn<MSABI void (*)(void*, float, float, float)>(0xf2d830);
  long boosts = 0, rewardCases = 0;
  const auto pEnter = o.fn<MSABI void (*)(void*, const void*)>(0x130fab0);
  const auto pUpdate = o.fn<MSABI void (*)(void*, float)>(0x1310b20);
  const auto pExit = o.fn<MSABI void (*)(void*, const void*)>(0x130ff80);
  const auto onEnter = o.fn<MSABI void (*)(void*, const void*)>(0x1311330);
  const auto step = o.fn<MSABI void (*)(void*, float)>(0x1312880);
  const auto onExit = o.fn<MSABI void (*)(void*, const void*)>(0x1311690);
  const auto transition = o.fn<MSABI bool (*)(void*, uint32_t, uint64_t, void*)>(0x111bd60);

  Rng r(1);
  long failed = 0, steps = 0, letGo = 0, flattened = 0, requests = 0, supers = 0, zipPoints = 0, rumbles = 0;
  PortDrvEnv pe;
  PortTransitionEnv pt;
  PortProcEnv pp;
  long pUpdates = 0, perchAnims = 0, pulls = 0, chargeIdles = 0, beamMoves = 0;
  for (long n = 0; n < cases && failed < 10; n++) {
    // ---- driver
    for (uint8_t& b : g_drv) b = uint8_t(r.next());
    put(g_drv, g_drvVt);
    put(g_drv + 0x128, g_cache);
    put(g_drv + 0x130, g_input);
    for (size_t i = 0; i < sizeof g_cfg; i++) reinterpret_cast<uint8_t*>(&g_cfg)[i] = uint8_t(r.next());
    for (SlingshotSetup* s : {&g_cfg.Standard, &g_cfg.Super}) {
      s->ChargeTimeZero = r.uni(0, 0.3f);
      s->ChargeTimeFull = s->ChargeTimeZero + r.uni(0, 1);
    }
    uint64_t asset = r.chance(30) ? 0 : r.chance(50) ? r.next() & 0xffffffff : r.next();
    std::memcpy(reinterpret_cast<uint8_t*>(&g_cfg) + 0x1d4, &asset, 8);
    float f1f4 = r.chance(10) ? 0.0f : r.uni(0.1f, 3);
    std::memcpy(reinterpret_cast<uint8_t*>(&g_cfg) + 0x1f4, &f1f4, 4);
    randomAnswers(r);
    put(g_cache + 0x60, g_rumble);  // OnEnter and the update use both without a check
    put(g_cache + 0x108, g_cam);
    put(g_cache + 0x80, g_cfgSrc);
    const bool axisMap = r.chance(90);
    put(g_input + 0x50, axisMap ? g_input : nullptr);
    SlingshotTD td;
    for (size_t i = 0; i < sizeof td; i++) reinterpret_cast<uint8_t*>(&td)[i] = uint8_t(r.next());
    td.dir = r.chance(5) ? Vec3{0, r.chance(50) ? -1.0f : 0.0f, 0} : r.dir();
    td.beam = r.chance(20), td.perch = r.chance(20), td.super = r.chance(30);
    td.beamParam = r.uni(0, 1);
    std::memcpy(g_td, &td, sizeof td);
    alignas(16) uint8_t port[0x190];
    std::memcpy(port, g_drv, sizeof port);
    g_log.clear();
    onEnter(g_drv, g_td);
    std::vector<Call> exeLog = g_log;
    g_log.clear();
    SlingshotLocal& pd = *reinterpret_cast<SlingshotLocal*>(port);
    SlingshotOnEnter(pd, td, g_cfg, pe);
    auto check = [&](const char* what) {
      if (std::memcmp(g_drv, port, sizeof port) == 0 && sameLogs(exeLog, g_log)) return true;
      if (++failed <= 10) {
        std::printf("case %ld %s mismatch\n", n, what);
        for (size_t i = 0; i < sizeof port; i++)
          if (g_drv[i] != port[i]) std::printf("  +%zx exe %02x port %02x\n", i, g_drv[i], port[i]);
        dumpLog("exe", exeLog);
        dumpLog("port", g_log);
      }
      return false;
    };
    if (!check("OnEnter")) continue;
    flattened += NegElev(td.dir) > 0.0f;
    const int nsteps = 1 + int(r.next() % 5);
    bool ok = true;
    for (int k = 0; k < nsteps && ok; k++) {
      randomAnswers(r);
      g_a.axisMap = axisMap;
      const float reach = r.chance(70) ? 3.0f : 12.0f;
      g_a.pos = {pd.startPos.x + r.uni(-reach, reach), pd.startPos.y + r.uni(-reach, reach),
                 pd.startPos.z + r.uni(-reach, reach)};
      if (r.chance(30)) pd.yaw = r.uni(-12, 12), std::memcpy(g_drv + 0x17c, &pd.yaw, 4);
      const float dt = r.chance(5) ? 0.0f : r.uni(0, 0.05f);
      g_log.clear();
      step(g_drv, dt);
      exeLog = g_log;
      g_log.clear();
      SlingshotStep(pd, g_cfg, dt, pe);
      ok = check("Step");
      steps++;
    }
    if (!ok) continue;
    letGo += pd.aimLetGo;
    randomAnswers(r);
    put(g_cache + 0x60, g_a.hasRumble ? g_rumble : nullptr);
    put(g_cache + 0x108, g_a.hasCam ? g_cam : nullptr);
    if (r.chance(50)) pd.launched = g_drv[0x177] = uint8_t(r.chance(50));
    pe.next = r.chance(80);
    g_log.clear();
    onExit(g_drv, pe.next ? g_classInfo : nullptr);
    exeLog = g_log;
    g_log.clear();
    SlingshotOnExit(pd, pe.next, g_cfg, pe);
    if (!check("OnExit")) continue;

    // ---- tracker rewards
    {
      alignas(16) tracker::Tracker te, tp;
      auto* tb = reinterpret_cast<uint8_t*>(&te);
      for (size_t i = 0; i < sizeof te; i += 4) {
        const float v = r.chance(10) ? -r.uni(0, 2) : r.uni(0, 3);
        std::memcpy(tb + i, &v, 4);
      }
      put(tb + 0x48, g_trkPlayer);
      if (r.chance(40)) te.boostWait = r.chance(50) ? 0.0f : r.chance(30) ? 0.0001f : r.uni(0, 0.0002f);
      if (r.chance(30)) te.momentumWait = 0.0f;
      auto* cb = reinterpret_cast<uint8_t*>(&g_mcfg);
      for (size_t i = 0; i < sizeof g_mcfg; i += 4) {
        const float v = r.uni(0.1f, 3);
        std::memcpy(cb + i, &v, 4);
      }
      g_bonus.bonus = r.uni(-0.5f, 1.5f);
      const float meterMax = r.uni(0, 3);
      std::memcpy(g_swingCfg + 0x1028, &meterMax, 4);
      std::memcpy(&tp, &te, sizeof te);
      const float boost = r.chance(15) ? -r.uni(0, 1) : r.chance(5) ? 0.0f : r.uni(0, 2);
      const float cap = r.uni(0, 4), decay = r.uni(0, 2), retrigger = r.uni(0, 2);
      const float add = r.uni(0, 2), mx = r.uni(-1, 4), delay = r.uni(0, 3);
      boostFn(&te, boost, cap, decay, retrigger);
      tracker::MomentumBoost(tp, g_bonus, g_mcfg, boost, cap, decay, retrigger);
      boosts += te.boostWait == retrigger;
      aeroFn(&te, add, mx, delay);
      tracker::AeroReward(tp, meterMax, add, mx, delay);
      ++rewardCases;
      if (std::memcmp(&te, &tp, sizeof te) != 0) {
        if (++failed <= 10) {
          std::printf("case %ld tracker rewards mismatch\n", n);
          for (size_t i = 0; i < sizeof te; i++)
            if (tb[i] != reinterpret_cast<uint8_t*>(&tp)[i])
              std::printf("  +%zx exe %02x port %02x\n", i, tb[i], reinterpret_cast<uint8_t*>(&tp)[i]);
        }
        continue;
      }
    }

    // ---- processor
    {
      for (size_t i = 0x100; i < sizeof g_proc; i++) g_proc[i] = uint8_t(r.next());
      procAnswers(r);
      SlingshotTD td;
      for (size_t i = 0; i < sizeof td; i++) reinterpret_cast<uint8_t*>(&td)[i] = uint8_t(r.next());
      td.dir = r.chance(5) ? Vec3{0, r.chance(50) ? -1.0f : 0.0f, 0} : r.dir();
      td.left = {r.uni(-20, 20), r.uni(-5, 5), r.uni(-20, 20)};
      td.right = {r.uni(-20, 20), r.uni(-5, 5), r.uni(-20, 20)};
      td.beam = r.chance(20), td.perch = r.chance(20);
      td.beamParam = r.uni(0, 1);
      std::memcpy(g_td, &td, sizeof td);
      g_a.beamSlot = r.chance(30);
      g_a.handleIds[2] = g_a.beamSlot || r.chance(50) ? kBeamId : 0;
      for (int i = 0; i < 2; i++) {
        g_a.anchorSlot[i] = r.chance(40);
        g_a.handleIds[i] = g_a.anchorSlot[i] || r.chance(50) ? kAnchorId[i] : 0;
      }
      g_a.macroHandle = r.chance(10) ? 0 : uint32_t(r.next());
      if (g_a.beamSlot) g_a.riderComp = true;  // OnEnter calls the actor's rider component without a check
      std::memset(g_pactor, 0, sizeof g_pactor);
      put(g_pactor, g_a.hasHero ? g_heroMat : nullptr);
      const uint16_t w88 = uint16_t(r.chance(50) ? 1 : 0);
      std::memcpy(g_pactor + 0x88, &w88, 2);
      for (int i = 0; i < 16; i++) {
        const float v = r.uni(-1, 1);
        std::memcpy(g_heroMat + 4 * i, &v, 4);
      }
      std::memset(g_beamSlotObj, 0, sizeof g_beamSlotObj);
      put(g_beamSlotObj, g_a.beamZp ? g_zpPoint : nullptr);
      std::memcpy(g_beamSlotObj + 0x88, &w88, 2);
      for (int i = 0; i < 16; i++) {
        const float v = r.uni(-2, 2);
        std::memcpy(g_zpPoint + 4 * i, &v, 4);
      }
      g_zpPoint[0x5f] = uint8_t(r.chance(80) ? 4 : r.next() % 8);
      const float rail = r.uni(0, 5);
      std::memcpy(g_beamRail + 0x48, &rail, 4);
      std::memcpy(g_reqInstObj + 0x400, &g_a.clipLen, 4);
      put(g_pcache + 0x2e8, g_a.hasLines ? g_lineSys : nullptr);
      alignas(16) uint8_t port[0x190];
      std::memcpy(port, g_proc, sizeof port);
      SlingshotProc& pp2 = *reinterpret_cast<SlingshotProc*>(port);
      auto pcheck = [&](const char* what, const std::vector<Call>& el) {
        if (std::memcmp(g_proc, port, sizeof port) == 0 && sameLogs(el, g_log)) return true;
        if (++failed <= 10) {
          std::printf("case %ld processor %s mismatch\n", n, what);
          for (size_t i = 0; i < sizeof port; i++)
            if (g_proc[i] != port[i]) std::printf("  +%zx exe %02x port %02x\n", i, g_proc[i], port[i]);
          dumpLog("exe", el);
          dumpLog("port", g_log);
        }
        return false;
      };
      g_log.clear();
      pEnter(g_proc, g_td);
      std::vector<Call> el = g_log;
      g_log.clear();
      pp.td = &td;
      SlingshotProcOnEnter(pp2, td, pp);
      if (!pcheck("OnEnter", el)) continue;
      perchAnims += td.beam || td.perch;
      const int nsteps = 1 + int(r.next() % 6);
      bool ok = true;
      for (int k = 0; k < nsteps && ok; k++) {
        const bool beamSlot = g_a.beamSlot, riderComp = g_a.riderComp;
        procAnswers(r);
        g_a.beamSlot = beamSlot, g_a.riderComp = riderComp;
        put(g_beamSlotObj, g_a.beamZp ? g_zpPoint : nullptr);
        std::memcpy(g_layerInstObj + 0x400, &g_a.layerLen, 4);
        put(g_pactor, g_a.hasHero ? g_heroMat : nullptr);
        if (r.chance(20)) pp2.faceOn = g_proc[0x164] = uint8_t(r.chance(50));
        float dt = r.chance(5) ? 0.0f : r.uni(0, 0.05f);
        if (r.chance(5)) {
          dt = 0.03125f;
          pp2.pullTime = 0.46875f;
          std::memcpy(g_proc + 0x15c, &pp2.pullTime, 4);
        }
        g_log.clear();
        pUpdate(g_proc, dt);
        el = g_log;
        g_log.clear();
        SlingshotProcUpdate(pp2, dt, pp);
        ok = pcheck("Update", el);
        pUpdates++;
        for (const Call& c : el) pulls += c.id == kSetFloat, beamMoves += c.id == kBeamComp || c.id == kCurve;
      }
      if (!ok) continue;
      chargeIdles += pp2.anim == pp2.animChargeIdle;
      procAnswers(r);
      put(g_pcache + 0x2e8, g_a.hasLines ? g_lineSys : nullptr);
      g_log.clear();
      pExit(g_proc, g_classInfo);
      el = g_log;
      g_log.clear();
      SlingshotProcOnExit(pp2, pp);
      if (!pcheck("OnExit", el)) continue;
    }

    // ---- transition
    for (uint8_t& b : g_tm) b = uint8_t(r.next());
    put(g_tm + 0x10, g_actor);
    put(g_tm + 0x50, g_sm);
    put(g_tm + 0x60, g_tinput);
    put(g_tm + 0x658, g_cache);
    put(g_cache + 0xd8, g_combatObj);
    put(g_cache + 0x258, g_targeting.data());
    put(g_cache + 0x250, g_tracker);
    put(g_cache + 0x60, g_rumble);
    uint32_t c8 = r.chance(10) ? 0x2000 : 0, c0 = r.chance(10) ? 0x20 : 0;
    std::memcpy(g_tm + 0x7c8, &c8, 4);
    std::memcpy(g_tm + 0x7c0, &c0, 4);
    uint32_t d0 = uint32_t(r.next()) & ~0x180000u;
    if (r.chance(20)) d0 |= 0x80000;
    if (r.chance(20)) d0 |= 0x100000;
    std::memcpy(g_tm + 0x7d0, &d0, 4);
    const Vec3 hp{r.uni(-50, 50), r.uni(-5, 30), r.uni(-50, 50)};
    std::memcpy(g_tm + 0x710, &hp, 12);
    const Vec3 cam = r.chance(3) ? Vec3{0, r.chance(50) ? 1.0f : -1.0f, 0} : r.dir();
    std::memcpy(g_tm + 0x740, &cam, 12);
    g_a.combat = r.chance(5);
    g_combatObj[0x934] = uint8_t(g_a.combat ? 0x10 | r.next() : r.next() & ~0x10);
    g_a.zipComp = uint8_t(r.next());
    g_targeting[0x15041] = g_a.zipComp;
    for (uint8_t& b : g_tracker) b = uint8_t(r.next());
    g_a.entry = r.chance(90);
    for (size_t i = 0; i < sizeof g_entry; i++) reinterpret_cast<uint8_t*>(&g_entry)[i] = uint8_t(r.next());
    g_entry.type = r.chance(35) ? 0x12 : uint32_t(r.next() % 0x12);
    const bool zp = r.chance(25);
    const uint64_t zph = zp ? kZpHandle : r.chance(50) ? 0 : 0x77770000 | (r.next() & 0xffff);
    std::memcpy(g_entry.zp_h, &zph, 8);
    g_entry.zp_t = r.uni(0, 1);
    g_entry.u9c = kPerchId;
    g_entry.id_l = kAttachId[0];
    g_entry.id_r = kAttachId[1];
    g_entry.left = {hp.x + r.uni(-10, 10), hp.y + r.uni(-3, 10), hp.z + r.uni(-10, 10)};
    g_entry.right = {hp.x + r.uni(-10, 10), hp.y + r.uni(-3, 10), hp.z + r.uni(-10, 10)};
    g_entry.has_l = r.chance(60), g_entry.has_r = r.chance(60);
    g_a.zpObj = r.chance(80);
    g_a.zpEntity = r.chance(70);
    g_a.zpFrame = r.chance(70);
    std::memset(g_zpObj, 0, sizeof g_zpObj);
    put(g_zpObj, g_a.zpFrame ? g_zpPoint : nullptr);
    g_zpObj[0x10] = uint8_t(g_a.zpEntity ? 1 | (r.next() & 0xfe) : r.next() & 0xfe);
    for (int i = 0; i < 16; i++) {
      const float v = r.uni(-2, 2);
      std::memcpy(g_zpPoint + 4 * i, &v, 4);
    }
    g_zpPoint[0x5f] = uint8_t(r.chance(80) ? 4 : r.next() % 8);
    g_a.zpLocal = {r.uni(-3, 3), r.uni(-3, 3), r.uni(-3, 3)};
    {
      const Vec3 f = r.dir(), up{0, 1, 0};
      const Mat3 b = BasisFromDir({f.x, 0.0f, f.z}, up);
      std::memset(&g_perchEnt, 0, sizeof g_perchEnt);
      for (int i = 0; i < 3; i++) g_perchEnt.m.r[i] = {b.r[i].x, b.r[i].y, b.r[i].z, 0.0f};
      g_perchEnt.m.r[3] = {g_entry.left.x, g_entry.left.y, g_entry.left.z, 1.0f};
      g_perchEnt.scale = {1.0f, 1.0f, 1.0f};
    }
    g_a.perk = r.chance(80);
    std::memset(g_actor, 0, sizeof g_actor);
    const uint16_t w88 = uint16_t(r.chance(50) ? 1 + r.next() % 4 : 0);
    std::memcpy(g_actor + 0x88, &w88, 2);
    g_a.held = r.chance(80);
    g_a.request = r.chance(80);
    for (int i = 0; i < 2; i++) {
      g_a.attachSlot[i] = r.chance(60);
      g_a.attachHandle[i] = r.chance(20) ? 0 : r.next();
    }
    zip::ZipTDInputs in{};
    in.flags = r.chance(70) ? 2 : uint32_t(r.next() & 0x1fd);
    in.tm_7d0 = d0;
    in.tm_801 = uint8_t(r.next());
    in.cache_d24 = {r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)};
    zip::ZipTargetBuild(in, g_zt);
    for (int off : {0x18, 0x2c}) {  // attach points the builders leave unwritten: the caller's values
      const Vec3 v{r.uni(-9, 9), r.uni(-9, 9), r.uni(-9, 9)};
      std::memcpy(g_zt + off, &v, 12);
    }
    alignas(16) uint8_t ztPort[0x64], tmPort[0xb80];
    std::memcpy(ztPort, g_zt, sizeof ztPort);
    std::memcpy(tmPort, g_tm, sizeof tmPort);
    std::memset(g_td, 0xcd, sizeof g_td);
    g_log.clear();
    const bool exeOk = transition(g_tm, 0, 0, g_zt);
    exeLog = g_log;
    uint8_t exeTd[0x6c];
    std::memcpy(exeTd, g_td, sizeof exeTd);
    std::memset(g_td, 0xcd, sizeof g_td);
    g_log.clear();
    const bool portOk = TransitionSlingshot(*reinterpret_cast<state::TransitionManager*>(tmPort), ztPort, kTdType, pt);
    bool same = exeOk == portOk && sameLogs(exeLog, g_log) && std::memcmp(g_zt, ztPort, sizeof ztPort) == 0 &&
                std::memcmp(g_tm, tmPort, sizeof tmPort) == 0;
    if (same && exeOk) {
      for (int i = 0; i < 0x6c; i++)
        if (!((i >= 0x1d && i <= 0x20) || i == 0x23 || i >= 0x69) && exeTd[i] != g_td[i]) same = false;
    }
    if (!same) {
      if (++failed <= 10) {
        std::printf("case %ld transition mismatch exe %d port %d (type %x zp %d)\n", n, exeOk, portOk, g_entry.type, zp);
        for (int i = 0; i < 0x64; i++)
          if (g_zt[i] != ztPort[i]) std::printf("  zt +%x exe %02x port %02x\n", i, g_zt[i], ztPort[i]);
        for (int i = 0; i < 0x6c; i++)
          if (exeTd[i] != g_td[i]) std::printf("  td +%x exe %02x port %02x\n", i, exeTd[i], g_td[i]);
        dumpLog("exe", exeLog);
        dumpLog("port", g_log);
      }
      continue;
    }
    requests += exeOk;
    supers += exeOk && g_entry.type == 0x12;
    zipPoints += exeOk && zp && g_a.zpObj && g_a.zpEntity;
    for (const Call& c : exeLog) rumbles += c.id == kRumble;
  }
  std::printf("%ld cases, %ld failed; driver: %ld updates, %ld let go, %ld flattened; processor: %ld updates, %ld perch "
              "anims, %ld Pull_Time, %ld at the charge idle, %ld beam points; transition: %ld requests (%ld zip-to-perch, "
              "%ld zip point), %ld rumbles; tracker: %ld boosts taken of %ld\n",
              cases, failed, steps, letGo, flattened, pUpdates, perchAnims, pulls, chargeIdles, beamMoves, requests, supers,
              zipPoints, rumbles, boosts, rewardCases);
  return failed ? 1 : 0;
}
