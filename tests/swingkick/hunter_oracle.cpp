// Oracle test of port/abilities/swing_kick_hunter.cpp (MeleeSwingPointHunter) and swingkick::WebPoint: runs the
// original AimPoint 0xf3d860, AimTarget 0xf3d8f0, Reset 0xf3d7a0, HasResult 0xf3d9b0, Result 0xf3d960,
// IssueSwingKickAsync 0xf3de10, the results 0xf3ed70, the batches 0xf3d2d0 (B) and 0xf3d350 (A) on one instance and
// HeroStateMeleeTweakSync's web point 0x125af80 (with the hunter functions and the manager's SetPoint 0x10330e0 real)
// from Spider-Man2.exe on random states. Patched to recorders: the handle slots 0x28a8970, the batch flags 0x29ba9f0 /
// 0x29ba130, the query request 0x2bcdee0 / 0x2bd6cd0 / 0x2bd6bc0 / 0x2bd6b90 (checked: preset 10, no exclusion set,
// the hero left out, +0x14 bit 0 cleared, released), Coll_IssueRay 0x2c006d0 (checked: world, modes 0 / 2, query
// name), Coll_GetResult 0x2beea10 (consumes the handle as the original does), the component handles 0x29bd7b0, the
// hunter lookups 0x29bd860 / 0x29bea20, 0x29ba730, the root joint 0x36a0c00 and Driver_ActorPosition 0x29ba760.
// Compared bit for bit: the whole component (0x1a0), the ray log (from, to, handle), the batch flag log, return
// values, and for 0x125af80 the whole TweakSync (0x5c8), the manager (the port's SetPoint calls run the original
// 0x10330e0 on its copy) and the hunter. The IronWhiplash aims (bits 1/2)
// are checked to throw in the batch bodies. Needs the game files.
// Usage: swingkick_hunter_oracle [cases] [seed]
#include <asm/prctl.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

#include "msm2/abilities_swing_kick.h"
#include "msm2/melee_swing_hunter.h"
#include "oracle.h"

using namespace msm2;
namespace hn = msm2::hunter;
namespace sk = msm2::swingkick;

#define MSABI __attribute__((ms_abi))

namespace {

uint32_t fb(float f) { return __builtin_bit_cast(uint32_t, f); }

struct Rng {
  uint64_t s;
  explicit Rng(uint64_t seed) : s(seed) { s = next(); }
  uint64_t next() {
    uint64_t z = (s += 0x9e3779b97f4a7c15ull);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
  }
  float uni(float a, float b) { return a + (b - a) * (float)((next() >> 40) * 0x1p-24); }
  bool chance(int pct) { return int(next() % 100) < pct; }
  float f(float scale) {
    switch (next() % 50) {
      case 0: return 0.0f;
      case 1: return -0.0f;
      case 2: return __builtin_bit_cast(float, (uint32_t)(next() & 0x807fffff));
      case 3: return (float)(int)(next() % 7) - 3.0f;
      case 4: return __builtin_bit_cast(float, 0x7fc00000u);
      case 5: return __builtin_bit_cast(float, uint32_t(0xffc00000u | (next() & 0x3fffff)));
      case 6: return chance(50) ? INFINITY : -INFINITY;
      default: return uni(-scale, scale);
    }
  }
  Vec3 v(float scale) { return {f(scale), f(scale), f(scale)}; }
};

// ---- fake game objects ---------------------------------------------------------------------------------------
alignas(16) uint8_t g_actor[0x100];  // [0] world matrix pointer, +0x58 / +0x80 component tables, +0x88 count
alignas(16) Mat4 g_heroMat;
alignas(16) uint8_t g_obj[0x40];     // the object of handle 0x101 (+0x30 its position)
void* g_slots[2] = {g_obj, nullptr}; // handles 0x101 (an object), 0x102 (a slot without one)
alignas(16) uint8_t g_oh[0x1a0];     // the original's hunter
alignas(16) uint8_t g_ts[0x5c8];     // the original's TweakSync
alignas(16) uint8_t g_cache[0x200];
alignas(16) uint8_t g_cacheObj[0x100];  // [cache+0x178]; the manager handle at +100
alignas(16) uint8_t g_mgr[0x160];    // WebLineEventManager
alignas(16) uint8_t g_root[0x40];    // root component
alignas(16) Mat4 g_joint;
alignas(16) Vec3 g_actorPos;
bool g_mgrPresent;
uint64_t g_world = 0x5eed000000ull;  // .data 0x9f57530 (only compared)
const Vec3 kNoEntity{-1048576.0f, -1048576.0f, -1048576.0f};
const Mat4 kIdentity{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};

// Ray results by handle: kind 0 none (Coll_GetResult null), 1 no hit (count 0), 2 a hit.
struct RayAnswer {
  uint32_t handle;
  int kind;
  Vec3 pos;
};
std::vector<RayAnswer> g_answers;
struct HitList {
  uint8_t* hits;
  uint16_t stored, count;
  uint32_t pad;
};
alignas(16) HitList g_lists[32];
alignas(16) uint8_t g_hits[32][0x40];
uint32_t g_nextHandle;  // handles IssueRay returns (both sides start from the same value)

const RayAnswer* answer(uint32_t h) {
  for (const RayAnswer& a : g_answers)
    if (a.handle == h) return &a;
  return nullptr;
}

struct Log {
  std::vector<uint32_t> v;
  void ray(const Vec3& from, const Vec3& to, uint32_t h) {
    for (float x : {from.x, from.y, from.z, to.x, to.y, to.z}) v.push_back(fb(x));
    v.push_back(h);
  }
  void flags(bool set, uint32_t bits) { v.push_back(0xf1a90000u | (set ? 0x100u : 0u) | (bits & 0xff)); }
};
Log g_olog;
int g_qstate, g_qerr;
const uint8_t* g_expectComp;

// ---- stubs -----------------------------------------------------------------------------------------------------
MSABI void** s_slotOf(const uint32_t* h) {
  if (*h == 0x101) return &g_slots[0];
  if (*h == 0x102) return &g_slots[1];
  return nullptr;
}
MSABI void s_setFlags(const uint8_t* c, uint32_t bits) {
  if (c != g_expectComp) g_qerr++;
  g_olog.flags(true, bits & 0xffff);
}
MSABI void s_clearFlags(const uint8_t* c, uint32_t bits) {
  if (c != g_expectComp) g_qerr++;
  g_olog.flags(false, bits & 0xffff);
}
MSABI uint8_t* s_preset(uint8_t* q, uint32_t preset) {
  if (g_qstate != 0 || preset != 10) g_qerr++;
  std::memset(q, 0x5b, 0x20);
  g_qstate = 1;
  return q;
}
MSABI void s_exclusion(uint8_t*, const int32_t* set) {
  if (g_qstate != 1 || set) g_qerr++;
  g_qstate = 2;
}
MSABI void s_ignore(uint8_t*, const void* actor) {
  if (g_qstate != 2 || actor != g_actor) g_qerr++;
  g_qstate = 3;
}
MSABI void s_release(uint8_t*) {
  if (g_qstate != 3) g_qerr++;
  g_qstate = 0;
}
MSABI uint32_t* s_issueRay(uint64_t world, uint32_t* out, const uint8_t* q, const Vec3* from, const Vec3* to,
                           uint8_t a, uint8_t b, const char* name) {
  if (g_qstate != 3 || q[0x14] != (0x5b & 0xfe) || q[0x13] != 0x5b || world != g_world || a != 0 || b != 2 ||
      name != (const char*)ts::Oracle::get().exe.at(0x541b460))
    g_qerr++;
  *out = g_nextHandle++;
  g_olog.ray(*from, *to, *out);
  return out;
}
MSABI HitList* s_getResult(uint16_t* h) {
  uint32_t v;
  std::memcpy(&v, h, 4);
  h[0] = 0xffff;
  h[1] = 0;
  const RayAnswer* a = answer(v);
  if (!a || a->kind == 0) return nullptr;
  const size_t i = a - g_answers.data();
  g_lists[i].hits = g_hits[i];
  g_lists[i].count = a->kind == 2 ? 1 : 0;
  std::memcpy(g_hits[i] + 0x18, &a->pos, 12);
  return &g_lists[i];
}
MSABI void* s_compOf(const uint32_t* h) {
  if ((const uint8_t*)h == g_cacheObj + 100) return g_mgrPresent ? g_mgr : nullptr;
  if ((const uint8_t*)h == g_ts + 0x458) return g_root;
  std::abort();
}
int g_lookup[2];
MSABI void* s_findComponent(const uint8_t* table, const void* cls) {
  if (table != g_actor + 0x80 || cls != ts::Oracle::get().exe.at(0xb1f40b0)) g_qerr++;
  g_lookup[0]++;
  return g_oh;
}
MSABI void* s_findComponentSlow(const uint8_t* table, const void* cls) {
  if (table != g_actor + 0x58 || cls != ts::Oracle::get().exe.at(0xb1f40b0)) g_qerr++;
  g_lookup[1]++;
  return g_oh;
}
MSABI uint32_t* s_jointId(const uint8_t* self, uint32_t* out) {
  if (self != g_ts) g_qerr++;
  *out = 0xabc;
  return out;
}
MSABI Mat4* s_rootJoint(const uint8_t* root, Mat4* out, uint32_t id, uint32_t z) {
  if (root != g_root || id != 0xabc || z != 0) g_qerr++;
  *out = g_joint;
  return out;
}
MSABI const Vec3* s_actorPos(const uint8_t* self) {
  if (self != g_ts) g_qerr++;
  return &g_actorPos;
}

// ---- port side -------------------------------------------------------------------------------------------------
struct PortHunterEngine final : hn::HunterEngine {
  Log log;
  Mat4 HeroMatrix() override {
    const void* m;
    std::memcpy(&m, g_actor, 8);
    return m ? g_heroMat : kIdentity;
  }
  bool EntityPos(uint32_t h, Vec3* p) override {
    if (h == 0x101) return std::memcpy(p, g_obj + 0x30, 12), true;
    if (h == 0x102) return *p = kNoEntity, true;
    return false;
  }
  uint32_t IssueRay(const Vec3& from, const Vec3& to) override {
    const uint32_t h = g_nextHandle++;
    log.ray(from, to, h);
    return h;
  }
  bool RayHit(uint32_t h, Vec3* p) override {
    const RayAnswer* a = answer(h);
    if (!a || a->kind != 2) return false;
    *p = a->pos;
    return true;
  }
  void SetBatchFlags(uint16_t bits) override { log.flags(true, bits); }
  void ClearBatchFlags(uint16_t bits) override { log.flags(false, bits); }
};

struct PortSkEngine final : sk::Engine {
  hn::Hunter& h;
  PortHunterEngine& he;
  uint8_t* mgr;
  uint32_t object;
  PortSkEngine(hn::Hunter& hunter, PortHunterEngine& e, uint8_t* m, uint32_t obj)
      : h(hunter), he(e), mgr(m), object(obj) {}
  bool WebLineManager() override { return g_mgrPresent; }
  // The manager's SetPoint is the original 0x10330e0 on the port's copy of the manager.
  void WebLineSetPoint(const Vec3& p, int32_t slot) override {
    ts::Oracle::get().fn<MSABI void (*)(uint8_t*, const Vec3*, int32_t)>(0x10330e0)(mgr, &p, slot);
  }
  Mat4 RootJoint() override { return g_joint; }
  Vec3 HeroPos() override { return g_actorPos; }
  bool HasTargetObject() override { return object == 0x101 || object == 0x102; }
  bool HuntResult(Vec3* p) override {
    if (!hn::HasResult(h, 0)) return false;
    *p = hn::Result(h, 0);
    return true;
  }
  void HuntPoint(const Vec3& p) override { hn::AimPoint(h, p, -1.0f, -1.0f, he); }
  void HuntReset() override { hn::Reset(h); }
  float AnimTime() override { std::abort(); }
  void SetAnimRate(float) override { std::abort(); }
  float PhaseElapsed() override { std::abort(); }
  void RootMotion(Vec3*, Vec3*) override { std::abort(); }
  bool WarpSample(const launch::MotionWarp&, launch::WarpSample*, float) override { std::abort(); }
  sk::MoverMotion Mover() override { std::abort(); }
  bool SweepHit(uint32_t, Vec3*) override { std::abort(); }
  uint32_t IssueSweep(const Vec3&, const Vec3&, float) override { std::abort(); }
  Vec3 AnimRootDelta(float, float) override { std::abort(); }
  Vec3 RootPoseT() override { std::abort(); }
  Mat4 RootLocator() override { std::abort(); }
  void Trajectory(sk::TweakSync&, const Vec3&, const Vec3&) override { std::abort(); }
  bool MoverTarget(Vec3*) override { std::abort(); }
  Vec3 HeroForward() override { std::abort(); }
  bool AnimTurn(const sk::TurnRequest&, Vec3*) override { std::abort(); }
  float AnimRate() override { std::abort(); }
  Vec3 TargetObjectPos() override { std::abort(); }
  bool RateWindowHeld() override { std::abort(); }
  void HoldRateWindow() override { std::abort(); }
  bool VerticalOffset(float*) override { std::abort(); }
  bool CeilingCushion(float, const Vec3&, Vec3*) override { std::abort(); }
  bool KickLocator(Vec3*) override { std::abort(); }
  bool TargetSpaceEntry() override { std::abort(); }
  bool TargetSpace(float, float, Vec3*) override { std::abort(); }
  void SetRootFrame(const Mat4&) override { std::abort(); }
  void InitWarp(launch::MotionWarp&) override { std::abort(); }
  bool MoveFlag11() override { std::abort(); }
  const sk::RateBand* RateBands(uint32_t*) override { std::abort(); }
  bool RateLocked() override { std::abort(); }
  Vec3 MoverVelocity() override { std::abort(); }
  void ReleaseRateWindow() override { std::abort(); }
  void DeliverDamage() override { std::abort(); }
  void SetPhase(sk::TweakSync&, uint8_t) override { std::abort(); }
  bool MeleeStart(uint32_t, uint32_t) override { std::abort(); }
  void DodgeStart(uint32_t, const Vec3&) override { std::abort(); }
  Vec3 LocationPos(const sk::TargetLocation&) override { std::abort(); }
  void SetTargetDistance(float) override { std::abort(); }
  void CombatTarget() override { std::abort(); }
  uint32_t AnimTag(uint32_t) override { std::abort(); }
  float WindupDamp() override { std::abort(); }
  void HuntTarget(uint32_t) override { std::abort(); }
  void MeleeEnd() override { std::abort(); }
  void MeleeFlagEnd() override { std::abort(); }
  void StateExit() override { std::abort(); }
  Vec3 MeleeVelocity(float) override { std::abort(); }
  void ClearMoverFlags(uint32_t) override { std::abort(); }
  void SetMoverVyLimit(float) override { std::abort(); }
  void ResetRootState(bool) override { std::abort(); }
  void VerticalRelease() override { std::abort(); }
  void AirClip() override { std::abort(); }
  void LandClip() override { std::abort(); }
  void BaseExit() override { std::abort(); }
  void ExitAnim() override { std::abort(); }
  void ReleaseCushion() override { std::abort(); }
  void ExitChannel(uint32_t, uint32_t) override { std::abort(); }
  void AttackEnd() override { std::abort(); }
  void ExitNotify(uint32_t) override { std::abort(); }
  void ClearTargetingFlag() override { std::abort(); }
  void VerticalReset() override { std::abort(); }
  void ReleaseRootComp(uint32_t) override { std::abort(); }
};

// ---- cases -----------------------------------------------------------------------------------------------------
void random_bytes(Rng& r, uint8_t* p, size_t n) {
  for (size_t i = 0; i < n; i += 8) {
    const uint64_t v = r.next();
    std::memcpy(p + i, &v, std::min<size_t>(8, n - i));
  }
}

const uint32_t kHandles[] = {0, 0x101, 0x102, 0x55, 0x10101};

// A random hunter in g_oh, the world it sees (hero matrix, object, ray answers).
void random_hunter(Rng& r, bool allowIw) {
  random_bytes(r, g_oh, sizeof g_oh);
  hn::Hunter& h = *reinterpret_cast<hn::Hunter*>(g_oh);
  h.owner = (uint64_t)g_actor;
  h.enable = r.chance(85) ? uint8_t((r.next() & 0xfc) | 1) : uint8_t(r.next());
  switch (r.next() % 6) {
    case 0: h.aim = 0; break;
    case 1: h.aim = r.next() & ~6ull; break;
    default: h.aim = 1; break;
  }
  if (allowIw && r.chance(4)) h.aim |= (r.next() % 3 + 1) << 1;
  h.found = r.chance(50) ? r.next() % 8 : r.next();
  h.timeScale = r.chance(80) ? r.uni(0.0f, 2.0f) : r.f(3.0f);
  const float step = h.timeScale * 0.0333f;
  for (float& t : h.timer) {
    switch (r.next() % 6) {
      case 0: t = step; break;
      case 1: t = step * r.uni(0.0f, 2.0f); break;
      case 2: t = -1.0f; break;
      default: t = r.f(3.0f); break;
    }
  }
  h.target = kHandles[r.next() % 5];
  h.point = r.v(300.0f);
  h.cone = r.chance(70) ? r.uni(-10.0f, 60.0f) : r.f(400.0f);
  h.rayCount = r.chance(15) ? 24 : uint32_t(r.next() % 25);
  g_answers.clear();
  const Vec3 tgt = h.point;
  for (uint32_t i = 0; i < 24; ++i) {
    h.rays[i] = uint32_t(r.next() & 0xffffff00u) | i;
    RayAnswer a{h.rays[i], 2, {}};
    const int k = int(r.next() % 10);
    if (k == 0) a.kind = 0;
    else if (k == 1) a.kind = 1;
    switch (r.next() % 8) {
      case 0: a.pos = tgt; break;  // zero delta
      case 1: a.pos = r.v(300.0f); break;
      case 2: a.pos = {tgt.x + r.f(5.0f), tgt.y + r.f(5.0f), tgt.z + r.f(5.0f)}; break;
      default: a.pos = {tgt.x + r.uni(-80, 80), tgt.y + r.uni(-20, 100), tgt.z + r.uni(-80, 80)}; break;
    }
    g_answers.push_back(a);
  }
  // Answers for handles the issue will hand out.
  g_nextHandle = uint32_t(r.next() & 0xffff0000u);
  for (uint32_t i = 0; i < 24; ++i) g_answers.push_back({g_nextHandle + i, int(r.next() % 3), r.v(300.0f)});
  Mat4 m;
  for (auto& row : m.r) row = {r.f(2), r.f(2), r.f(2), r.f(2)};
  m.r[3] = {tgt.x + r.uni(-60, 60), tgt.y + r.uni(-60, 20), tgt.z + r.uni(-60, 60), 1.0f};
  if (r.chance(5)) m.r[3] = {r.f(300), r.f(300), r.f(300), r.f(2)};
  g_heroMat = m;
  void* mp = r.chance(5) ? nullptr : (void*)&g_heroMat;
  std::memcpy(g_actor, &mp, 8);
  const Vec3 op = r.chance(80) ? Vec3{tgt.x + r.uni(-5, 5), tgt.y + r.uni(-5, 5), tgt.z + r.uni(-5, 5)} : r.v(300.0f);
  std::memcpy(g_obj + 0x30, &op, 12);
}

void random_tweaksync(Rng& r) {
  random_bytes(r, g_ts, sizeof g_ts);
  void* p = g_actor;
  std::memcpy(g_ts + 0x10, &p, 8);
  p = g_cache;
  std::memcpy(g_ts + 0xf0, &p, 8);
  sk::TweakSync& s = *reinterpret_cast<sk::TweakSync*>(g_ts);
  const int mode = int(r.next() % 10);
  s.hunter = mode < 4 ? 0 : mode < 8 ? 1 : mode == 8 ? 2 : int32_t(r.next());
  s.object = kHandles[r.next() % 5];
  s.target = r.v(300.0f);
  s.heading = r.chance(10) ? Vec3{0, 0, 0} : r.v(1.5f);
  s.start = r.v(300.0f);
  g_actorPos = r.chance(10) ? s.target : Vec3{s.target.x + r.f(20), s.target.y + r.f(20), s.target.z + r.f(20)};
  for (auto& row : g_joint.r) row = {r.f(3), r.f(3), r.f(3), r.f(3)};
  if (r.chance(10)) g_joint.r[3].x = g_joint.r[3].z = 0.0f;
  g_mgrPresent = r.chance(90);
  random_bytes(r, g_mgr, sizeof g_mgr);
  const uint16_t count = r.chance(50) ? 0 : uint16_t(r.next());
  std::memcpy(g_actor + 0x88, &count, 2);
  hn::Hunter& h = *reinterpret_cast<hn::Hunter*>(g_oh);
  if (r.chance(50)) {
    h.aim |= 1;
    h.found |= 1;
  }
}

enum Fn { kAimPoint, kAimTarget, kReset, kHasResult, kResult, kIssue, kResults, kBatchB, kBatchA, kWebPoint, kFns };
const char* kFnNames[] = {"AimPoint 0xf3d860", "AimTarget 0xf3d8f0", "Reset 0xf3d7a0", "HasResult 0xf3d9b0",
                          "Result 0xf3d960", "IssueSwingKickAsync 0xf3de10", "results 0xf3ed70",
                          "batch B 0xf3d2d0", "batch A 0xf3d350", "WebPoint 0x125af80"};

void install(ts::Oracle& o) {
  auto& e = o.exe;
  e.patch_jump(0x28a8970, (const void*)&s_slotOf);
  e.patch_jump(0x29ba9f0, (const void*)&s_setFlags);
  e.patch_jump(0x29ba130, (const void*)&s_clearFlags);
  e.patch_jump(0x2bcdee0, (const void*)&s_preset);
  e.patch_jump(0x2bd6cd0, (const void*)&s_exclusion);
  e.patch_jump(0x2bd6bc0, (const void*)&s_ignore);
  e.patch_jump(0x2bd6b90, (const void*)&s_release);
  e.patch_jump(0x2c006d0, (const void*)&s_issueRay);
  e.patch_jump(0x2beea10, (const void*)&s_getResult);
  e.patch_jump(0x29bd7b0, (const void*)&s_compOf);
  e.patch_jump(0x29bd860, (const void*)&s_findComponent);
  e.patch_jump(0x29bea20, (const void*)&s_findComponentSlow);
  e.patch_jump(0x29ba730, (const void*)&s_jointId);
  e.patch_jump(0x36a0c00, (const void*)&s_rootJoint);
  e.patch_jump(0x29ba760, (const void*)&s_actorPos);
  // Set by dynamic initializers the image does not run: the identity (0xa019980), the object-less slot position
  // (0xac3cc60, its guard's thread epoch below), the collision world pointer.
  e.ref<Mat4>(0xa019980) = kIdentity;
  e.ref<Vec3>(0xac3cc60) = kNoEntity;
  e.ref<uint64_t>(0x9f57530) = g_world;
  void* p = g_cacheObj;
  std::memcpy(g_cache + 0x178, &p, 8);
}

// gs: the TEB whose TLS slot +0x160 (thread epoch of the static guards) is past every guard.
alignas(16) uint8_t g_teb[0x2000];
alignas(16) uint8_t g_tls[0x200];
void* g_tlsvec[4];
void thread_setup() {
  const uint64_t self = (uint64_t)g_teb;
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

void dump(const char* what, const uint8_t* a, const uint8_t* b, size_t n) {
  for (size_t k = 0; k < n; k += 4)
    if (std::memcmp(a + k, b + k, 4))
      std::fprintf(stderr, "  %s +0x%03zx orig %08x port %08x\n", what, k, *(const uint32_t*)(a + k),
                   *(const uint32_t*)(b + k));
}

}  // namespace

int main(int argc, char** argv) {
  const long n = argc > 1 ? std::atol(argv[1]) : 3000000;
  Rng r(argc > 2 ? std::strtoull(argv[2], nullptr, 0) : 1);
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  thread_setup();
  install(o);
  using HunterFn = MSABI void (*)(void*);
  const auto oAimPoint = o.fn<MSABI void (*)(void*, const Vec3*, float, float)>(0xf3d860);
  const auto oAimTarget = o.fn<MSABI void (*)(void*, uint32_t, float, float)>(0xf3d8f0);
  const auto oReset = o.fn<HunterFn>(0xf3d7a0);
  const auto oHasResult = o.fn<MSABI uint8_t (*)(void*, int32_t)>(0xf3d9b0);
  const auto oResult = o.fn<MSABI Vec3* (*)(void*, Vec3*, int32_t)>(0xf3d960);
  const auto oIssue = o.fn<HunterFn>(0xf3de10);
  const auto oResults = o.fn<HunterFn>(0xf3ed70);
  const auto oBatchB = o.fn<MSABI void (*)(void**, uint32_t)>(0xf3d2d0);
  const auto oBatchA = o.fn<MSABI void (*)(void**, uint32_t, float)>(0xf3d350);
  const auto oWebPoint = o.fn<HunterFn>(0x125af80);

  long cases[kFns] = {}, bad[kFns] = {}, thrown = 0, iwCases = 0, picks = 0, noPick = 0, rays = 0, cleared = 0,
       timersOut = 0, webModes[3] = {}, webSet = 0, webHunted = 0, webAimed = 0;
  long totalBad = 0;
  alignas(16) static uint8_t ph[0x1a0], pts[0x5c8], pmgr[0x160];
  for (long i = 0; i < n; ++i) {
    const Fn fn = Fn(r.next() % kFns);
    random_hunter(r, fn == kBatchA || fn == kBatchB);
    if (fn == kWebPoint) random_tweaksync(r);
    std::memcpy(ph, g_oh, sizeof ph);
    std::memcpy(pts, g_ts, sizeof pts);
    std::memcpy(pmgr, g_mgr, sizeof pmgr);
    hn::Hunter& h = *reinterpret_cast<hn::Hunter*>(ph);
    const hn::Hunter h0 = *reinterpret_cast<const hn::Hunter*>(g_oh);
    const uint32_t handleStart = g_nextHandle;
    g_olog.v.clear();
    g_qstate = g_qerr = 0;
    g_expectComp = g_oh;
    PortHunterEngine pe;
    std::string why;
    const Vec3 p = r.v(300.0f);
    const float cone = r.chance(70) ? r.uni(-10.0f, 60.0f) : r.f(100.0f), time = r.f(5.0f);
    const uint32_t handle = kHandles[r.next() % 5];
    const int32_t idx = fn == kHasResult ? int32_t(r.next() % 70) - 4 : int32_t(r.next() % 3);
    const float dt = r.chance(80) ? 0.0333f : r.f(1.0f);
    const bool iw = (h0.aim & 6) && (h0.enable & 3) == 1 && (fn == kBatchA || fn == kBatchB);
    if (iw) {
      iwCases++;
      try {
        if (fn == kBatchA) hn::BatchUpdate(h, dt, pe);
        else hn::BatchIssue(h, pe);
      } catch (const std::logic_error&) {
        thrown++;
        continue;
      }
      why += " no-throw";
    } else {
      switch (fn) {
        case kAimPoint:
          oAimPoint(g_oh, &p, cone, time);
          hn::AimPoint(h, p, cone, time, pe);
          break;
        case kAimTarget:
          oAimTarget(g_oh, handle, cone, time);
          hn::AimTarget(h, handle, cone, time, pe);
          break;
        case kReset:
          oReset(g_oh);
          hn::Reset(h);
          break;
        case kHasResult:
          if (idx >= 64) {
            try {
              hn::HasResult(h, idx);
              why += " no-throw";
            } catch (const std::logic_error&) {
            }
            break;
          }
          if ((oHasResult(g_oh, idx) != 0) != hn::HasResult(h, idx)) why += " return";
          break;
        case kResult: {
          Vec3 a{};
          oResult(g_oh, &a, idx);
          const Vec3 b = hn::Result(h, idx);
          if (std::memcmp(&a, &b, 12)) why += " return";
          break;
        }
        case kIssue:
          oIssue(g_oh);
          g_nextHandle = handleStart;
          hn::IssueSwingKickRays(h, pe);
          break;
        case kResults:
          oResults(g_oh);
          hn::ReadSwingKickResults(h, pe);
          break;
        case kBatchB: {
          void* arr[2] = {g_oh, g_oh};
          oBatchB(arr, 1);
          g_nextHandle = handleStart;
          hn::BatchIssue(h, pe);
          break;
        }
        case kBatchA: {
          void* arr[2] = {g_oh, g_oh};
          oBatchA(arr, 1, dt);
          hn::BatchUpdate(h, dt, pe);
          break;
        }
        case kWebPoint: {
          const sk::TweakSync s0 = *reinterpret_cast<const sk::TweakSync*>(pts);
          const bool hunted = hn::HasResult(h, 0);
          oWebPoint(g_ts);
          sk::TweakSync& s = *reinterpret_cast<sk::TweakSync*>(pts);
          PortSkEngine se(h, pe, pmgr, s0.object);
          const uint64_t mask0 = *reinterpret_cast<const uint64_t*>(pmgr + 0xc8);
          sk::WebPoint(s, se);
          if (g_mgrPresent && s0.hunter >= 0 && s0.hunter <= 2) webModes[s0.hunter]++;
          webSet += std::memcmp(pmgr + 0xc8, &mask0, 8) != 0 || *reinterpret_cast<uint64_t*>(pmgr + 0xc8) == 0x7ff;
          webHunted += g_mgrPresent && s0.hunter == 1 && hunted;
          webAimed += g_mgrPresent && s0.hunter == 1 && !hunted && !se.HasTargetObject();
          if (std::memcmp(g_ts, pts, sizeof pts)) why += " tweaksync";
          if (std::memcmp(g_mgr, pmgr, sizeof pmgr)) why += " manager";
          break;
        }
        default: std::abort();
      }
    }
    cases[fn]++;
    if (std::memcmp(g_oh, ph, sizeof ph)) why += " hunter";
    if (g_olog.v != pe.log.v) why += " log";
    if (g_qerr) why += " calls";
    if (fn == kResults || fn == kBatchA) {
      const bool ran = fn == kResults || (h0.enable & 3) == 1;
      const bool pick = ran && (h.found & 1) && (fn == kBatchA || !(h0.found & 1)) && (h0.aim & 1);
      picks += pick;
      noPick += ran && (h0.aim & 1) && !pick;
    }
    if (fn == kIssue || fn == kBatchB) rays += h.rayCount;
    if (fn == kBatchA) {
      for (const uint32_t v : pe.log.v) cleared += v == 0xf1a90001u;
      for (int k = 0; k < 3; ++k) timersOut += h0.timer[k] > 0.0f && h.timer[k] == 0.0f;
    }
    if (!why.empty()) {
      bad[fn]++;
      if (++totalBad <= 8) {
        std::fprintf(stderr, "case %ld %s:%s\n", i, kFnNames[fn], why.c_str());
        dump("hunter", g_oh, ph, sizeof ph);
        if (fn == kWebPoint) {
          dump("tweaksync", g_ts, pts, sizeof pts);
          dump("manager", g_mgr, pmgr, sizeof pmgr);
        }
        for (size_t k = 0; k < std::max(g_olog.v.size(), pe.log.v.size()); ++k) {
          const uint32_t a = k < g_olog.v.size() ? g_olog.v[k] : 0, b = k < pe.log.v.size() ? pe.log.v[k] : 0;
          if (a != b) std::fprintf(stderr, "  log[%zu] orig %08x port %08x\n", k, a, b);
        }
      }
    }
  }
  for (int f = 0; f < kFns; ++f)
    std::printf("  %-30s %8ld cases %ld mismatches\n", kFnNames[f], cases[f], bad[f]);
  std::printf("swingkick_hunter_oracle: %ld cases, %ld mismatches; %ld rays issued, results: %ld picks, %ld aimed "
              "without a pick; batch A: %ld flag clears, %ld timers run out; IronWhiplash aims: %ld, %ld thrown; web "
              "point with the manager: modes 0/1/2 %ld %ld %ld, %ld set every point, %ld hunter results, %ld hunter "
              "aims; lookups %d fast %d slow\n",
              n, totalBad, rays, picks, noPick, cleared, timersOut, iwCases, thrown, webModes[0], webModes[1],
              webModes[2], webSet, webHunted, webAimed, g_lookup[0], g_lookup[1]);
  return totalBad ? 1 : 0;
}
