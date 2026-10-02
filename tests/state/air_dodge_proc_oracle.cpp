// Oracle test of the HeroStateAirDodge processor overrides (port/state/air_dodge.cpp: OnEnter, OnExit, vf15, vf30,
// vf37, vf38, the WebFX event handler) and DodgeTypeOfJump 0xf3c9d0 on random processors, HeroDodgeAir entries,
// requests, target transforms and callee answers. The originals run from Spider-Man2.exe with the direction tag
// 0x119ed90 / 0x119e950, the dodge facing 0x12fb650 and 0x12fb230 (0x378800 a stub of the same reads), BasisFromDirection, EngineCos, vf30, vf39
// 0x12de120, 0xf3c9d0 and HeroStateJump's DodgeStart 0x12de090 and DodgeEnd
// 0x12de0f0 real; every other callee is a logging stub. The target's DodgeCounterTarget lookup in vf37 finds nothing
// (the port leaves it out: its result is unused). Compares call logs and the processor bytes after each call.
// Needs the game files.
// Usage: state_air_dodge_proc_oracle [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/state_air_dodge.h"
#include "msm2/state_direction.h"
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

// No denormals: the game runs with flush-to-zero, so the values it computes never are.
float ext(Rng& r) {
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 0.5f, 1e30f, -1e30f, INFINITY, -INFINITY, NAN};
  return k[r.next() % 10];
}
float val(Rng& r, float a, float b) { return r.chance(3) ? ext(r) : r.uni(a, b); }
Vec3 unit(Rng& r) {
  const float x = r.uni(-1, 1), y = r.uni(-1, 1), z = r.uni(-1, 1);
  const float l = std::sqrt(x * x + y * y + z * z);
  return l > 1e-3f ? Vec3{x / l, y / l, z / l} : Vec3{0.0f, 0.0f, 1.0f};
}

enum Call : uint32_t {
  kAnimTime, kAnimDur, kSpeed, kHandleId, kDataOf, kCounter, kEntity, kSetTag, kJumpOnEnter, kMacroSet,
  kProcFlags, kActorValue, kFxStart, kInvuln, kPin, kCollision, kIgnore, kIsLocal, kLock, kNotify, kTrack, kGroup,
  kGraphTag, kGroupSet, kGroupTransition, kSound, kJumpOnExit, kFxStop, kCollScale, kRelease, kReleaseComp,
  kMacroClear, kUnignore, kChannel, kGroupReset, kGroupLeave, kC228Exit, kJumpVf15, kJumpAction, kDodgeStart,
  kDodgeChain, kListen, kC228, kC300, kLockedTarget, kLockTime, kLockSet, kTrackEnd, kContinue, kFxFire, kCount
};

struct Ctx {
  std::vector<uint8_t> log[2];
  int cnt[kCount] = {};
  float ans[kCount][2] = {};
  int ix[kCount] = {};
  uint32_t entBits, groupBits;
  int entIx, groupIx;
  bool counterOk, collOk, isLocal, releaseOk, jumpAction;
  uint32_t invHandle, graphTag, stateId, lockedTarget;
  float vyNew, lockTime;
  float farPoint;  // 0x378800 without a transform: (.rdata 0x52f5aac) x3
  int faced = 0;
  const void* procVt[0x40] = {};
  const void* fxVt[0x10] = {};
  const void* macroVt[0x10] = {};
  const void* c300Vt[0x10] = {};
  alignas(16) uint8_t cache[0x320] = {}, g[0x200] = {}, mgr[0x1d40] = {}, macro[8] = {}, rope[8] = {}, c228[8] = {},
                      lock[8] = {}, track[8] = {}, c300[8] = {}, c110[8] = {}, counterRec[0x90] = {}, invRec[0x20] = {},
                      entObj[0x100] = {}, groupObj[0x10] = {}, comp[8] = {}, inst[8] = {}, coll[8] = {},
                      lockRec[0x20] = {}, actorHolder[8] = {};
  alignas(16) Mat4 xf, targetXf;
  alignas(16) DodgeAirEntry entry;
  const void* jumpActionInfo = nullptr;  // 0x3505f00("HeroStateJumpAction")
  const uint8_t* base = nullptr;
  uint8_t* procP = nullptr;  // the port's processor while the port runs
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
float answer(Call k) { return c.ans[k][c.ix[k]++ & 1]; }
bool entBit() { return (c.entBits >> (c.entIx++ & 31)) & 1; }
bool groupBit() { return (c.groupBits >> (c.groupIx++ & 31)) & 1; }
template <class T>
void put(uint8_t* at, const T& v) {
  std::memcpy(at, &v, sizeof v);
}
void put64(uint8_t* at, const void* p) {
  const uint64_t v = (uint64_t)p;
  std::memcpy(at, &v, 8);
}
template <class T>
T get(const uint8_t* at) {
  T v;
  std::memcpy(&v, at, sizeof v);
  return v;
}
uint32_t entityId(const void* e) {
  auto* b = static_cast<const uint8_t*>(e);
  return uint32_t(get<uint16_t>(b + 8) & 0x7ff) << 20 | (get<uint32_t>(b + 0xc) & 0xfffff);
}
void logEntity(int who, uint32_t h) { call(who, kEntity), val(who, h); }
void logTrack(int who, uint32_t id) {
  call(who, kTrack), val(who, id), val(who, 0x37519912u);
  for (uint32_t off : {0x99e8164u, 0x99e8168u, 0x99e816cu}) val(who, get<float>(c.base + off));
}
void logListen(int who, uint64_t fn, uint64_t a, uint32_t b, uint64_t type, uint64_t d, uint32_t e) {
  call(who, kListen), val(who, fn), val(who, a), val(who, b), val(who, type), val(who, d), val(who, e);
}

// ---- stubs (the original's callees) ----
MSABI float s_animTime(void*, int) { return call(1, kAnimTime), answer(kAnimTime); }
MSABI float s_animDur(void*, int) { return call(1, kAnimDur), answer(kAnimDur); }
MSABI void s_speed(void*, float s, uint32_t layer) { call(1, kSpeed), val(1, s), val(1, layer); }
MSABI uint32_t* s_handleId(const uint64_t* h, uint32_t* out) {
  call(1, kHandleId), val(1, *h);
  return *out = uint32_t(*h ^ 0x5555), out;
}
MSABI void* s_dataOf(void*, uint32_t type) {
  call(1, kDataOf), val(1, type);
  return &c.entry;
}
MSABI void* s_counter(void*, uint32_t target) {
  call(1, kCounter), val(1, target);
  return c.counterOk ? c.counterRec : nullptr;
}
MSABI void* s_entity(const uint32_t* h) { return logEntity(1, *h), entBit() ? c.entObj : nullptr; }
// 0x378800 without its thread-safe static: [holder] + 0x30, else the far point.
MSABI const void* s_pos(const uint8_t* holder) {
  static Vec3 far;
  const uint8_t* m = get<const uint8_t*>(holder);
  if (m) return m + 0x30;
  far = {c.farPoint, c.farPoint, c.farPoint};
  return &far;
}
MSABI void s_setTag(void*, uint32_t var, uint32_t tag) { call(1, kSetTag), val(1, var), val(1, tag); }
MSABI void s_jumpOnEnter(uint8_t* proc, const void*) { call(1, kJumpOnEnter), put(proc + 0x3dc, c.vyNew); }
MSABI void s_macroSet(void*, uint32_t bits) { call(1, kMacroSet), val(1, bits); }
MSABI void s_macroClear(void*, uint32_t bits) { call(1, kMacroClear), val(1, bits); }
MSABI void s_procFlags(void*, uint32_t f) { call(1, kProcFlags), val(1, f); }
MSABI float s_actorValue(void*, uint32_t hash, int) { return call(1, kActorValue), val(1, hash), answer(kActorValue); }
MSABI void s_fxStart(void*) { call(1, kFxStart); }
MSABI void s_fxStop(void*) { call(1, kFxStop); }
MSABI void* s_invuln(void*, float a, float b, float t) {
  call(1, kInvuln), val(1, a), val(1, b), val(1, t);
  return c.invRec;
}
MSABI uint32_t* s_handleGet(void*, uint32_t* out, int) { return *out = 0x1234, out; }
MSABI void* s_lookup(void*, uint32_t) { return c.inst; }
MSABI void s_pin(void*, uint32_t var, uint8_t on) { call(1, kPin), val(1, var), val(1, on); }
MSABI void* s_collision(void*) { return call(1, kCollision), c.collOk ? c.coll : nullptr; }
MSABI void s_ignore(void*, uint32_t h) { call(1, kIgnore), val(1, h); }
MSABI void s_unignore(void*, uint32_t h) { call(1, kUnignore), val(1, h); }
MSABI bool s_isLocal(void*) { return call(1, kIsLocal), c.isLocal; }
MSABI void s_lock(void*, void* e, uint32_t flags, float a, float b, int one) {
  call(1, kLock), val(1, e), val(1, flags), val(1, a), val(1, b), val(1, one);
}
MSABI void s_notify(void*, uint32_t a, uint32_t hash, uint32_t id) {
  call(1, kNotify), val(1, a), val(1, hash), val(1, id);
}
MSABI void s_track(void*, uint32_t id, uint32_t hash, const float* a, const float* b, const float* d) {
  call(1, kTrack), val(1, id), val(1, hash), val(1, *a), val(1, *b), val(1, *d);
}
MSABI void* s_group(void*) { return call(1, kGroup), groupBit() ? c.groupObj : nullptr; }
MSABI uint32_t s_graphTag(void*, uint32_t var) { return call(1, kGraphTag), val(1, var), c.graphTag; }
MSABI void s_groupSet(void*, uint32_t v) { call(1, kGroupSet), val(1, v); }
MSABI void s_groupTransition(void*, uint32_t hash, const uint8_t* info) {
  call(1, kGroupTransition), val(1, hash), val(1, get<uint32_t>(info)), val(1, get<uint64_t>(info + 4)),
      val(1, info[0xc]);
}
MSABI const uint32_t* s_stateId(void*, uint32_t*) { return &c.stateId; }
MSABI void s_sound(void*, uint32_t hash, uint32_t id) { call(1, kSound), val(1, hash), val(1, id); }
MSABI void s_jumpOnExit(void*, void*) { call(1, kJumpOnExit); }
MSABI void s_collScale(void*) { call(1, kCollScale); }
MSABI void* s_resolve(const uint32_t* h) {
  call(1, kRelease), val(1, *h);
  return c.releaseOk ? c.comp : nullptr;
}
MSABI void s_release(void*, uint32_t a) { call(1, kReleaseComp), val(1, a); }
MSABI void s_channel(void*, uint32_t a, uint32_t b) { call(1, kChannel), val(1, a), val(1, b); }
MSABI void s_groupReset(void*) { call(1, kGroupReset); }
MSABI void s_groupLeave(void*, uint32_t hash, const uint8_t* info) {
  call(1, kGroupLeave), val(1, hash), val(1, get<uint32_t>(info)), val(1, get<uint64_t>(info + 4)),
      val(1, get<uint16_t>(info + 0xc));
}
MSABI void s_c228Exit(void*) { call(1, kC228Exit); }
MSABI void s_jumpVf15(void*, const void*) { call(1, kJumpVf15); }
MSABI const void* s_classByName(const char*) { return call(1, kJumpAction), c.jumpActionInfo; }
MSABI void* s_findComp(void*, const void*) { return nullptr; }
MSABI void s_dodgeStart(void*, uint32_t type, uint32_t target, const Vec3* dir, uint8_t one) {
  call(1, kDodgeStart), val(1, type), val(1, target), val(1, *dir), val(1, one);
}
MSABI void s_dodgeChain(void*) { call(1, kDodgeChain); }
MSABI void s_listen(void*, const uint8_t* info) {
  logListen(1, get<uint64_t>(info) - (uint64_t)c.base, get<uint64_t>(info + 8), get<uint32_t>(info + 0x10),
            get<uint64_t>(info + 0x18), get<uint64_t>(info + 0x20), get<uint32_t>(info + 0x28));
}
MSABI void s_c228(void*, uint32_t a, uint32_t b, uint32_t id, uint8_t z) {
  call(1, kC228), val(1, a), val(1, b), val(1, id), val(1, z);
}
MSABI void s_c300(void*, uint32_t a, float b) { call(1, kC300), val(1, a), val(1, b); }
MSABI const uint32_t* s_lockedTarget(void*, uint32_t*, uint8_t one) {
  call(1, kLockedTarget), val(1, one);
  return &c.lockedTarget;
}
MSABI void* s_lockTime(void*) { return call(1, kLockTime), c.lockRec; }
MSABI void s_lockSet(void*, float t) { call(1, kLockSet), val(1, t); }
MSABI void s_trackEnd(void*) { call(1, kTrackEnd); }
MSABI void s_continue(void*) { call(1, kContinue); }
MSABI void s_fxFire(void*) { call(1, kFxFire); }

// ---- the port's side ----
struct Port final : AirDodgeProcEnterCalls, AirDodgeProcExitCalls, AirDodgeVf15Calls, AirDodgeStartCalls,
                    AirDodgeEndCalls {
  float AnimTime() override { return call(0, kAnimTime), answer(kAnimTime); }
  float AnimDuration() override { return call(0, kAnimDur), answer(kAnimDur); }
  void SetGraphSpeed(float s) override { call(0, kSpeed), val(0, s), val(0, 0u); }
  uint32_t HandleId(const uint8_t* h) override {
    const uint64_t v = get<uint64_t>(h);
    call(0, kHandleId), val(0, v);
    return uint32_t(v ^ 0x5555);
  }
  const DodgeAirEntry* DataOf(uint32_t type) override { return call(0, kDataOf), val(0, type), &c.entry; }
  bool CounterRecord(uint32_t target) override {
    call(0, kCounter), val(0, target);
    return c.counterOk && (get<uint32_t>(c.counterRec + 0x88) >> 3 & 1);
  }
  uint64_t Entity(uint32_t h) override { return logEntity(0, h), entBit() ? (uint64_t)c.entObj : 0; }
  Vec3 Position() override {
    const Mat4* m = get<const Mat4*>(c.actorHolder);
    if (!m) return {c.farPoint, c.farPoint, c.farPoint};
    return {m->r[3].x, m->r[3].y, m->r[3].z};
  }
  Vec3 EntityPos(uint64_t e) override {
    c.faced++;
    const Mat4* m = get<const Mat4*>(reinterpret_cast<const uint8_t*>(e));
    return {m->r[3].x, m->r[3].y, m->r[3].z};
  }
  Mat3 ActorRows() override {
    const Mat4* m = get<const Mat4*>(c.actorHolder);
    if (!m) m = reinterpret_cast<const Mat4*>(c.base + 0xa019980);
    return {{{m->r[0].x, m->r[0].y, m->r[0].z}, {m->r[1].x, m->r[1].y, m->r[1].z}, {m->r[2].x, m->r[2].y, m->r[2].z}}};
  }
  void SetTag(uint32_t var, uint32_t tag) override { call(0, kSetTag), val(0, var), val(0, tag); }
  void JumpOnEnter() override { call(0, kJumpOnEnter), put(c.procP + 0x3dc, c.vyNew); }
  void MacroSet(uint32_t bits) override { call(0, kMacroSet), val(0, bits); }
  void ProcFlags(uint32_t f) override { call(0, kProcFlags), val(0, f); }
  float ActorValue(uint32_t hash) override { return call(0, kActorValue), val(0, hash), answer(kActorValue); }
  void FxStart() override { call(0, kFxStart); }
  uint32_t Invulnerability(float a, float b, float t) override {
    call(0, kInvuln), val(0, a), val(0, b), val(0, t);
    return c.invHandle;
  }
  bool HasGraph() override { return get<void*>(c.cache + 0x50) != nullptr; }
  void PinTag(uint32_t var) override { call(0, kPin), val(0, var), val(0, uint8_t(1)); }
  bool CollisionObject() override { return call(0, kCollision), c.collOk; }
  void Ignore(uint32_t h) override { call(0, kIgnore), val(0, h); }
  bool IsLocal() override { return call(0, kIsLocal), c.isLocal; }
  void Lock(uint64_t e) override {
    call(0, kLock), val(0, (const void*)e), val(0, 0x80000u), val(0, -1.0f), val(0, -1.0f), val(0, 1);
  }
  void Notify(uint64_t e) override {
    call(0, kNotify), val(0, 9u), val(0, 0x443d4d0du), val(0, entityId((const void*)e));
  }
  void Track(uint64_t e) override { logTrack(0, entityId((const void*)e)); }
  uint64_t Group() override { return call(0, kGroup), groupBit() ? (uint64_t)c.groupObj : 0; }
  uint32_t GraphTag(uint32_t var) override { return call(0, kGraphTag), val(0, var), c.graphTag; }
  void GroupSet(uint64_t, uint32_t v) override { call(0, kGroupSet), val(0, v); }
  void GroupTransition(uint64_t, uint32_t hash) override {
    call(0, kGroupTransition), val(0, hash), val(0, c.stateId), val(0, uint64_t(3)), val(0, uint8_t(1));
  }
  void Sound(uint32_t hash) override { call(0, kSound), val(0, hash), val(0, c.stateId); }
  void JumpOnExit() override { call(0, kJumpOnExit); }
  void FxStop() override { call(0, kFxStop); }
  void CollisionScaleReset() override { call(0, kCollScale); }
  void Release(uint32_t h) override {
    call(0, kRelease), val(0, h);
    if (c.releaseOk) call(0, kReleaseComp), val(0, 0u);
  }
  bool HasMacro() override { return get<void*>(c.cache + 0xa8) != nullptr; }
  void MacroClear(uint32_t bits) override { call(0, kMacroClear), val(0, bits); }
  void Unignore(uint32_t h) override { call(0, kUnignore), val(0, h); }
  bool HasRope() override { return get<void*>(c.cache + 0x2e8) != nullptr; }
  void ExitChannel(uint32_t a, uint32_t b) override { call(0, kChannel), val(0, a), val(0, b); }
  void GroupReset(uint64_t) override { call(0, kGroupReset); }
  void GroupLeave(uint64_t, uint32_t hash) override {
    call(0, kGroupLeave), val(0, hash), val(0, c.stateId), val(0, uint64_t(3)), val(0, uint16_t(0x101));
  }
  bool HasCache228() override { return get<void*>(c.cache + 0x228) != nullptr; }
  void Cache228Exit() override { call(0, kC228Exit); }
  void JumpVf15() override { call(0, kJumpVf15); }
  bool JumpAction() override { return call(0, kJumpAction), c.jumpAction; }
  uint32_t DodgeManagerActive() override { return get<uint32_t>(c.mgr + 0x1d30); }
  void DodgeStart(uint32_t type, uint32_t target, const Vec3& dir) override {
    call(0, kDodgeStart), val(0, type), val(0, target), val(0, dir), val(0, uint8_t(1));
  }
  void DodgeChain() override { call(0, kDodgeChain); }
  void ListenFx() override { logListen(0, 0x12bed60, 0, 0, get<uint64_t>(c.base + 0xba79ee8), 0, 0x10101); }
  void Cache228(uint32_t a, uint32_t b, uint32_t id) override {
    call(0, kC228), val(0, a), val(0, b), val(0, id), val(0, uint8_t(0));
  }
  void Cache300Vf11(uint32_t a, float b) override { call(0, kC300), val(0, a), val(0, b); }
  bool HasLock() override { return get<void*>(c.cache + 0x1a8) != nullptr; }
  uint32_t LockedTarget() override { return call(0, kLockedTarget), val(0, uint8_t(1)), c.lockedTarget; }
  float LockTime() override { return call(0, kLockTime), get<float>(c.lockRec + 0x1c); }
  void LockSet(float t) override { call(0, kLockSet), val(0, t); }
  bool HasTrack() override { return get<void*>(c.cache + 0x118) != nullptr; }
  void TrackEnd() override { call(0, kTrackEnd); }
  bool HasDodgeManager() override { return get<void*>(c.cache + 0x168) != nullptr; }
  void DodgeContinue() override { call(0, kContinue); }
};

void randomXf(Rng& r) {
  const Vec3 z = unit(r);
  Vec3 x{z.z, 0.0f, -z.x};
  const float l = std::sqrt(x.x * x.x + x.z * x.z);
  x = l > 1e-3f ? Vec3{x.x / l, 0.0f, x.z / l} : Vec3{1.0f, 0.0f, 0.0f};
  const Vec3 y{z.y * x.z - z.z * x.y, z.z * x.x - z.x * x.z, z.x * x.y - z.y * x.x};
  c.xf.r[0] = {x.x, x.y, x.z, 0.0f};
  c.xf.r[1] = {y.x, y.y, y.z, 0.0f};
  c.xf.r[2] = {z.x, z.y, z.z, 0.0f};
  c.xf.r[3] = {r.uni(-100, 100), r.uni(-10, 100), r.uni(-100, 100), 1.0f};
}

void randomWorld(Rng& r) {
  c.entry = {};
  c.entry.introDuration = r.chance(20) ? val(r, -0.2f, 0) : val(r, 0, 1);
  c.entry.timeToPeak = r.chance(20) ? val(r, -0.2f, 0) : val(r, 0, 1);
  c.entry.timeToFall = val(r, -0.2f, 1);
  c.entry.invulnerableTime = val(r, 0, 1);
  c.entry.knockbackImmuneTime = val(r, 0, 1);
  for (auto& a : c.ans)
    for (float& v : a) v = val(r, -0.5f, 2);
  c.entBits = uint32_t(r.next()), c.groupBits = uint32_t(r.next());
  c.counterOk = r.chance(50), c.collOk = r.chance(70), c.isLocal = r.chance(70), c.releaseOk = r.chance(60);
  c.jumpAction = r.chance(50);
  put(c.counterRec + 0x88, uint32_t(r.next()));
  c.invHandle = uint32_t(r.next()), c.stateId = uint32_t(r.next()), c.lockedTarget = uint32_t(r.next());
  put(c.invRec + 0x1c, c.invHandle);
  static const uint32_t tags[] = {0x13eb3383, 0xeef2044b, 0x3444af63, 0x0};
  c.graphTag = r.chance(80) ? tags[r.next() % 4] : uint32_t(r.next());
  c.vyNew = val(r, -10, 10), c.lockTime = val(r, -1, 2);
  put(c.lockRec + 0x1c, c.lockTime);
  for (uint32_t off = 0; off < sizeof c.entObj; off += 4) put(c.entObj + off, uint32_t(r.next()));
  randomXf(r);
  c.targetXf = {};
  c.targetXf.r[3] = {val(r, -100, 100), val(r, -10, 100), val(r, -100, 100), 1.0f};
  if (r.chance(10)) c.targetXf.r[3].x = c.xf.r[3].x, c.targetXf.r[3].z = c.xf.r[3].z;
  put64(c.entObj, &c.targetXf);
  put64(c.actorHolder, r.chance(10) ? nullptr : &c.xf);
  put64(c.cache + 0x50, r.chance(85) ? c.g : nullptr);
  put64(c.cache + 0xa8, c.macro);
  put64(c.cache + 0x2e8, r.chance(70) ? c.rope : nullptr);
  put64(c.cache + 0x228, r.chance(70) ? c.c228 : nullptr);
  put64(c.cache + 0x1a8, r.chance(80) ? c.lock : nullptr);
  put64(c.cache + 0x118, r.chance(80) ? c.track : nullptr);
  put64(c.cache + 0x168, c.mgr);
  put(c.mgr + 0x1d30, r.chance(50) ? 0u : uint32_t(r.next()));
}

// A processor with random fields and the fixed object pointers.
void randomProc(Rng& r, uint8_t* p) {
  for (uint32_t off = 0; off < sizeof(AirDodgeProc); off += 4) put(p + off, val(r, -3, 3));
  put64(p, c.procVt);
  put64(p + 0x10, c.actorHolder);
  put(p + 0x1c, uint32_t(r.next()));
  put64(p + 0xf0, c.cache);
  put(p + 0x3c0, val(r, -0.5f, 2));
  put(p + 0x3c8, r.chance(20) ? val(r, -1, 0) : val(r, 0, 2));
  put(p + 0x43c, uint32_t(r.next() % 0x40));
  put64(p + 0x498, &c.entry);
  put(p + 0x4a0, uint32_t(r.next()));
  put(p + 0x4a4, uint32_t(r.next()));
  put(p + 0x4a8, r.chance(30) ? 0u : uint32_t(r.next()));
  put64(p + 0x4b0, c.fxVt);
  put(p + 0x5f8, val(r, -0.5f, 2));
  put(p + 0x600, uint32_t(r.next()));
  p[0x604] = uint8_t(r.chance(50));
  p[0x605] = uint8_t(r.next());
  p[0x474] = uint8_t(r.next());
  // Clip times equal to the phase ends.
  if (r.chance(10)) c.ans[kAnimTime][0] = get<float>(p + 0x5f8);
  if (r.chance(10)) c.ans[kAnimTime][0] = get<float>(p + 0x3c0);
  if (r.chance(10)) c.ans[kAnimTime][0] = get<float>(p + 0x3c8);
}

void reset() {
  for (auto& l : c.log) l.clear();
  for (int& i : c.ix) i = 0;
  c.entIx = c.groupIx = 0;
}
void rewind() {
  for (int& i : c.ix) i = 0;
  c.entIx = c.groupIx = 0;
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 1 ? std::atoi(argv[1]) : 100000;
  ts::Checker k{"state_air_dodge_proc_oracle"};
  Rng r(1);
  c.base = &o.exe.ref<uint8_t>(0);
  c.farPoint = o.exe.ref<float>(0x52f5aac);
  c.jumpActionInfo = c.base + 0xb2464b0;

  auto o_type = o.fn<MSABI uint32_t (*)(uint32_t)>(0xf3c9d0);
  for (uint32_t t = 0; t < 0x200; ++t) k.eq_u32(DodgeTypeOfJump(t), o_type(t), "DodgeTypeOfJump 0xf3c9d0", int(t));
  for (int i = 0; i < 1000; ++i) {
    const uint32_t t = uint32_t(r.next());
    k.eq_u32(DodgeTypeOfJump(t), o_type(t), "DodgeTypeOfJump 0xf3c9d0", i);
  }

  const std::pair<uint32_t, const void*> patches[] = {
      {0x28cc750, (const void*)&s_animTime},    {0x28cc330, (const void*)&s_animDur},
      {0x28ce590, (const void*)&s_speed},       {0x34d2e50, (const void*)&s_handleId},
      {0x10862b0, (const void*)&s_dataOf},      {0x1087740, (const void*)&s_counter},
      {0x28a8970, (const void*)&s_entity},      {0x378800, (const void*)&s_pos},
      {0x28ce990, (const void*)&s_setTag},      {0x12db620, (const void*)&s_jumpOnEnter},
      {0x119e120, (const void*)&s_procFlags},   {0x3256ed0, (const void*)&s_actorValue},
      {0xbdd8d0, (const void*)&s_invuln},       {0x28d2480, (const void*)&s_handleGet},
      {0x28b6720, (const void*)&s_lookup},      {0x28daca0, (const void*)&s_pin},
      {0x2be4170, (const void*)&s_collision},   {0x2bd6dd0, (const void*)&s_ignore},
      {0x2bd7490, (const void*)&s_unignore},    {0xf272a0, (const void*)&s_lock},
      {0xaa1c30, (const void*)&s_notify},       {0xf698d0, (const void*)&s_track},
      {0x10395c0, (const void*)&s_group},       {0x28f3ac0, (const void*)&s_graphTag},
      {0x9ce460, (const void*)&s_groupSet},     {0x9cc870, (const void*)&s_groupTransition},
      {0x29ba730, (const void*)&s_stateId},     {0x2a3eea0, (const void*)&s_sound},
      {0x12dc930, (const void*)&s_jumpOnExit},  {0x351fd90, (const void*)&s_collScale},
      {0x29bd7b0, (const void*)&s_resolve},     {0x29ba570, (const void*)&s_release},
      {0xab2650, (const void*)&s_channel},      {0x9c83b0, (const void*)&s_groupReset},
      {0x9c82a0, (const void*)&s_groupLeave},   {0x10537b0, (const void*)&s_c228Exit},
      {0x12dc5e0, (const void*)&s_jumpVf15},    {0x3505f00, (const void*)&s_classByName},
      {0x29bd860, (const void*)&s_findComp},    {0x29bea20, (const void*)&s_findComp},
      {0x1088d40, (const void*)&s_dodgeStart},  {0x108ac10, (const void*)&s_dodgeChain},
      {0x29b9ef0, (const void*)&s_listen},      {0x1053810, (const void*)&s_c228},
      {0xf27050, (const void*)&s_lockedTarget}, {0xf27020, (const void*)&s_lockTime},
      {0xf271f0, (const void*)&s_lockSet},      {0xf677a0, (const void*)&s_trackEnd},
      {0x1089220, (const void*)&s_continue},    {0x2386840, (const void*)&s_fxFire},
  };
  for (auto [rva, fn] : patches) o.exe.patch_jump(rva, fn);
  c.procVt[6] = (const void*)&s_isLocal;
  c.procVt[30] = &o.exe.ref<uint8_t>(0x12be6f0);
  c.procVt[39] = &o.exe.ref<uint8_t>(0x12de120);
  c.fxVt[10] = (const void*)&s_fxStart;
  c.fxVt[12] = (const void*)&s_fxStop;
  c.macroVt[10] = (const void*)&s_macroSet;
  c.macroVt[11] = (const void*)&s_macroClear;
  put64(c.macro, c.macroVt);
  c.c300Vt[11] = (const void*)&s_c300;
  put64(c.c300, c.c300Vt);
  put64(c.cache + 0x300, c.c300);
  put64(c.cache + 0x110, c.c110);

  auto o_enter = o.fn<MSABI void (*)(void*, const void*)>(0x12bde20);
  auto o_exit = o.fn<MSABI void (*)(void*, const void*)>(0x12be350);
  auto o_vf15 = o.fn<MSABI void (*)(void*, const void*)>(0x12be530);
  auto o_vf30 = o.fn<MSABI void (*)(void*, float)>(0x12be6f0);
  auto o_vf37 = o.fn<MSABI void (*)(void*)>(0x12be590);
  auto o_vf38 = o.fn<MSABI void (*)(void*, const void*)>(0x12be850);
  auto o_fx = o.fn<MSABI void (*)(void*)>(0x12bed60);
  const void* dodgeToWall = c.base + 0xb244c70;
  const void* airDodge = c.base + 0xb2429f0;

  enum Fn { kEnter, kExit, kVf15, kVf30, kVf37, kVf38, kFx, kFns };
  static const char* names[kFns] = {"OnEnter 0x12bde20", "OnExit 0x12be350", "vf15 0x12be530", "vf30 0x12be6f0",
                                    "vf37 0x12be590",    "vf38 0x12be850",   "WebFX 0x12bed60"};
  alignas(16) static uint8_t pr[sizeof(AirDodgeProc)], prP[sizeof(AirDodgeProc)];
  static Port port;
  for (int i = 0; i < n; ++i) {
    for (int f = 0; f < kFns; ++f) {
      randomWorld(r);
      randomProc(r, pr);
      std::memcpy(prP, pr, sizeof pr);
      c.procP = prP;
      AirDodgeProc& p = *reinterpret_cast<AirDodgeProc*>(prP);
      reset();
      switch (f) {
        case kEnter: {
          uint8_t req[0xa8];
          for (uint32_t off = 0; off < sizeof req; off += 4) put(req + off, val(r, -3, 3));
          put(req + 0x34, r.chance(90) ? unit(r) : Vec3{val(r, -1, 1), val(r, -1, 1), val(r, -1, 1)});
          req[0x91] = uint8_t(r.chance(30) ? 0x25 + r.next() % 2 : r.next() % 0x40);
          put(req + 0x9c, r.next());
          req[0xa4] = uint8_t(r.next());
          o_enter(pr, req);
          rewind();
          AirDodgeProcOnEnter(p, req, port);
          break;
        }
        case kExit:
          if (r.chance(15)) put64(c.cache + 0xa8, nullptr);
          o_exit(pr, nullptr);
          rewind();
          AirDodgeProcOnExit(p, port);
          break;
        case kVf15: {
          const void* info = c.jumpAction ? c.jumpActionInfo : airDodge;
          o_vf15(pr, &info);
          rewind();
          AirDodgeProcVf15(p, port);
          break;
        }
        case kVf30:
          o_vf30(pr, 0.016f);
          rewind();
          AirDodgeProcRate(p, port);
          break;
        case kVf37:
          o_vf37(pr);
          rewind();
          AirDodgeProcStart(p, port);
          break;
        case kVf38: {
          const int pick = int(r.next() % 3);
          const void* next = pick == 0 ? nullptr : pick == 1 ? dodgeToWall : airDodge;
          if (r.chance(10)) put64(c.cache + 0x168, nullptr);
          if (r.chance(20)) c.lockedTarget = p.target;
          o_vf38(pr, next);
          rewind();
          AirDodgeProcEnd(p, next == dodgeToWall, port);
          break;
        }
        case kFx:
          o_fx(pr);
          AirDodgeProcFxEvent(p, [] { call(0, kFxFire); });
          break;
      }
      k.eq_bytes(c.log[0], c.log[1], names[f], i);
      k.eq_bytes({prP, sizeof prP}, {pr, sizeof pr}, names[f], i);
    }
  }
  std::fprintf(stderr,
               "calls: %d faced targets, %d tags, %d group transitions, %d rate sets, %d dodge starts, %d chains, "
               "%d listens, %d lock sets, %d continues, %d fx fires\n",
               c.faced, c.cnt[kSetTag], c.cnt[kGroupTransition], c.cnt[kSpeed], c.cnt[kDodgeStart],
               c.cnt[kDodgeChain], c.cnt[kListen], c.cnt[kLockSet], c.cnt[kContinue], c.cnt[kFxFire]);
  return k.report();
}
