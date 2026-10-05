// Oracle test of HeroStateDodgeToWall and HeroStateDodgeToWallLocal (port/state/dodge_to_wall_state.cpp) on random
// states, requests, entities and callee answers. From Spider-Man2.exe as they are: the processor's OnEnter 0x12cf4b0
// (with its local frame 0x12cfd10 and rate 0x12d0080), OnExit 0x12cfa80, the entity follow 0x12d02a0 and the motion
// 0x12d0700; the driver's OnEnter 0x12d0ce0, OnExit 0x12d0e20, batch step 0x12d1290 and CheckTransitions 0x12d0ed0.
// Mat4_Mul 0x31151c0 and Mat4_Inverse 0x3118560 run real; every other callee (the TM's, the macro's and the mover
// manager's virtuals included) is a logging stub. Compares the call logs, results and the processor / driver bytes
// and the cache objects they write. DUMP=1 prints the first differing pair of logs. Needs the game files.
// Usage: state_dodge_to_wall_state_oracle <recordings dir> <test set file> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/state_dodge_to_wall.h"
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
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 0.5f, 4.0f, 1e30f, -1e30f, INFINITY, -INFINITY, NAN};
  return k[r.next() % 11];
}
float val(Rng& r, float a, float b) { return r.chance(3) ? ext(r) : r.uni(a, b); }
Vec3 vec(Rng& r, float a, float b) { return {val(r, a, b), val(r, a, b), val(r, a, b)}; }

enum Call : uint32_t {
  kStateEnter = 1, kResolve, kHandleId, kMacroSet, kMacroClear, kLookup, kJoint, kActorPos, kDirTag, kStance,
  kRequest, kActorValue, kDuration, kMoverVel, kRootDelta, kSetTime, kFlagsSet, kLimits, kCooldown, kDodgeStart,
  kSizeCfg, kBodySize, kEffect, kEffectPos, kLayerTime, kRemaining, kSetRate, kBaseExit, kContinue, kTrkClear,
  kBodyClear, kFlagsClear, kZBias, kRelease, kWarp, kNear, kMove, kFeet1, kFeet2, kFeet3, kPush, kBaseEnter,
  kStickHold, kLook1, kLook2, kLookAway, kCollScale, kDBaseExit, kCollReset, kC288Exit, kC1e8Exit, kWallClear,
  kC110Exit, kProcObj, kTimeInPhase, kClock, kFindComp, kC288Normal, kC1e8Normal, kWallNormal, kTmLedge, kTmWallRun,
  kTm1c0, kTmParry, kTm1f8, kTmMelee, kTm260, kTm688, kTmRoll, kTmWallJump, kDodgeCfg, kTmFall, kMacroHas, kCount
};

struct EntityObj {
  alignas(16) Mat4 m;     // +0x00
  uint8_t pad40[0x1f];
  uint8_t dead;           // +0x5f
  uint8_t pad60[0x20];
  const void* skeleton;   // +0x80
  uint8_t pad88[0x50];
  const Mat4* bones;      // +0xd8
};
static_assert(offsetof(EntityObj, dead) == 0x5f && offsetof(EntityObj, skeleton) == 0x80 &&
              offsetof(EntityObj, bones) == 0xd8);

struct XformObj {
  alignas(16) Mat4 m;     // +0x00
  uint8_t pad40[0x1f];
  uint8_t dead;           // +0x5f
  uint8_t pad60[0x3c];
  uint16_t zbias;         // +0x9c
};
static_assert(offsetof(XformObj, zbias) == 0x9c);

struct Ctx {
  std::vector<uint8_t> log[2];
  int cnt[kCount] = {};
  // answers
  bool handleLive, found, jointOk, warpRet, warpWrite, tm[11];
  uint32_t handleId, effect, reqHandle;
  float actorValue[3], duration, moverLen, maxOnWall, tip;
  Vec3 moverDir, root, warpDisp, warpFacing, procNormal;
  float times[4];
  bool beamIdle, wallGrasp;
  alignas(16) uint8_t beamComp[0x1b0];
  const void* macroHas[3];
  bool macroBits[3];
  int timeAt;
  double clock;
  uint8_t procFlags;
  alignas(16) float actorPos[4];
  // objects
  alignas(16) uint8_t actor[0x100], cache[0x300], graph[0x100], tmObj[8], macro[8], mm[8], cfg80[8], size[8],
      mover[0x700], cam108[0x90], o110[8], o138[0xa1f0], o140[8], dm[0x1d50], o1e8[8], o1f0[0x60], o288[8], s48[8],
      look[8], effectObj[0x20], dodgeCfg[0x1150], procComp[0x158];
  alignas(16) XformObj xo;
  alignas(16) EntityObj ent;
  alignas(16) Mat4 bones[4];
  const void* rec;  // the entity record: its transform object
  const void* tmVt[0x100] = {}, *macroVt[0x10] = {}, *mmVt[0x20] = {};
  const uint8_t* base = nullptr;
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
uint8_t is(const void* a, const void* b) { return a == b; }
float actorValue(uint32_t h) {
  return h == 0x3425fd39 ? c.actorValue[0] : h == 0xa2db0e32 ? c.actorValue[1] : h == 0x3bff28c9 ? c.actorValue[2] : -7.0f;
}
float nextTime() { return c.times[c.timeAt++ & 3]; }

// ---- the original's callees ----
MSABI void s_stateEnter(void*, const void*) { call(1, kStateEnter); }
MSABI const void* s_resolve(const uint64_t* h) { return call(1, kResolve), val(1, *h), c.handleLive ? c.actor : nullptr; }
MSABI const uint32_t* s_handleId(const uint64_t* h, uint32_t* tmp) {
  call(1, kHandleId), val(1, *h);
  *tmp = c.handleId;
  return tmp;
}
MSABI void s_macroSet(void* o, uint32_t m) { call(1, kMacroSet), val(1, is(o, c.macro)), val(1, m); }
MSABI void s_macroClear(void* o, uint32_t m) { call(1, kMacroClear), val(1, is(o, c.macro)), val(1, m); }
MSABI const void* s_lookup(const uint32_t* id) {
  call(1, kLookup), val(1, *id);
  return c.found ? &c.rec : nullptr;
}
MSABI const void* s_joint(const void* skel, int32_t joint) {
  call(1, kJoint), val(1, is(skel, c.ent.skeleton)), val(1, joint);
  return c.jointOk ? c.bones : nullptr;
}
MSABI const float* s_actorPos(void*) { return call(1, kActorPos), c.actorPos; }
MSABI void s_dirTag(void* p, const Vec3* d, uint8_t fd, uint8_t bd, float cosLimit, const void* basis) {
  call(1, kDirTag), val(1, *d), val(1, fd), val(1, bd), val(1, cosLimit), val(1, uint8_t(basis == nullptr));
  (void)p;
}
MSABI void s_stance(void* o, uint32_t s) { call(1, kStance), val(1, is(o, c.o1f0)), val(1, s); }
MSABI uint32_t* s_request(void* g, uint32_t* out, uint32_t clip, uint64_t a4, float blend, uint64_t a6) {
  call(1, kRequest), val(1, is(g, c.graph)), val(1, clip), val(1, a4), val(1, blend), val(1, a6);
  *out = c.reqHandle;
  return out;
}
MSABI float s_actorValue(void* a, uint32_t h, uint64_t z) {
  return call(1, kActorValue), val(1, is(a, c.actor)), val(1, h), val(1, z), actorValue(h);
}
MSABI float s_duration(void* g, uint32_t z) { return call(1, kDuration), val(1, is(g, c.graph)), val(1, z), c.duration; }
MSABI float s_moverVel(void* m, Vec3* out, float a, uint8_t b, uint8_t d) {
  call(1, kMoverVel), val(1, is(m, c.mm)), val(1, a), val(1, b), val(1, d);
  *out = c.moverDir;
  return c.moverLen;
}
MSABI void* s_rootDelta(void* g, uint8_t* out, float t0, float t1) {
  call(1, kRootDelta), val(1, is(g, c.graph)), val(1, t0), val(1, t1);
  std::memset(out, 0x55, 0x20);
  put(out + 0x14, c.root);
  return out;
}
MSABI void s_setTime(void* g, float t, uint32_t z) { call(1, kSetTime), val(1, is(g, c.graph)), val(1, t), val(1, z); }
MSABI void s_flagsSet(void* a) { call(1, kFlagsSet), val(1, is(a, c.actor)); }
MSABI void s_limits(void* m, float a, float b, float d) {
  call(1, kLimits), val(1, is(m, c.mover)), val(1, a), val(1, b), val(1, d);
}
MSABI void s_cooldown(void* m) { call(1, kCooldown), val(1, is(m, c.dm)); }
MSABI void s_dodgeStart(void* m, uint32_t type, uint64_t z, const Vec3* dir, uint8_t one) {
  call(1, kDodgeStart), val(1, is(m, c.dm)), val(1, type), val(1, z), val(1, *dir), val(1, one);
}
MSABI const void* s_sizeCfg(void* o, uint32_t mode) { return call(1, kSizeCfg), val(1, is(o, c.cfg80)), val(1, mode), c.size; }
MSABI void s_bodySize(void* m, const void* s) { call(1, kBodySize), val(1, is(m, c.mm)), val(1, is(s, c.size)); }
MSABI void s_effectInit(void*) {}
MSABI void* s_effect(void* a, const void* cls, const void*) {
  call(1, kEffect), val(1, is(a, c.actor)), val(1, is(cls, c.base + 0xb21e980));
  put(c.effectObj + 0x1c, c.effect);
  return c.effectObj;
}
MSABI void s_effectPos(void* e, const Vec3* p, int32_t m) { call(1, kEffectPos), val(1, is(e, c.effectObj)), val(1, *p), val(1, m); }
MSABI float s_layerTime(void* g, uint32_t z) { return call(1, kLayerTime), val(1, is(g, c.graph)), val(1, z), nextTime(); }
MSABI void* s_remaining(void* g, void* out, float t) {
  call(1, kRemaining), val(1, is(g, c.graph)), val(1, t);
  return out;
}
MSABI void s_setRate(void* g, float r, uint32_t z) { call(1, kSetRate), val(1, is(g, c.graph)), val(1, r), val(1, z); }
MSABI void s_baseExit(void*) { call(1, kBaseExit); }
MSABI void s_continue(void* m) { call(1, kContinue), val(1, is(m, c.dm)); }
MSABI void s_trkClear(void* o) { call(1, kTrkClear), val(1, is(o, c.o140)); }
MSABI void s_bodyClear(void* m) { call(1, kBodyClear), val(1, is(m, c.mm)); }
MSABI void s_flagsClear(void* a) { call(1, kFlagsClear), val(1, is(a, c.actor)); }
MSABI void s_zbias(void* o, int32_t m) { call(1, kZBias), val(1, is(o, &c.xo)), val(1, m); }
MSABI void s_release(uint32_t* h) {
  call(1, kRelease), val(1, *h);
  *h = 0;
}
MSABI bool s_warp(void* g, Vec3* disp, Vec3* facing, float* ratio, const anim::WarpRequest* q) {
  call(1, kWarp), val(1, is(g, c.graph)), val(1, *disp), val(1, *facing), val(1, uint8_t(ratio == nullptr));
  put_bytes(1, q, sizeof *q);
  if (c.warpWrite) *disp = c.warpDisp, *facing = c.warpFacing;
  return c.warpRet;
}
MSABI void s_near(void* a) { call(1, kNear), val(1, is(a, c.actor)); }
MSABI void s_move(void*, const Vec3* d, const Vec3* f, uint8_t turn) { call(1, kMove), val(1, *d), val(1, *f), val(1, turn); }
MSABI void s_feet1(void* m, const Vec3* v, uint8_t w, float rate, uint8_t b1, uint8_t ceil) {
  call(1, kFeet1), val(1, is(m, c.mm)), val(1, *v), val(1, w), val(1, rate), val(1, b1), val(1, ceil);
}
MSABI void s_feet2(void* m, const Vec3* v, uint8_t w, float rate, uint8_t b1) {
  call(1, kFeet2), val(1, is(m, c.mm)), val(1, *v), val(1, w), val(1, rate), val(1, b1);
}
MSABI void s_feet3(void* m, const Vec3* v, uint8_t w, float rate, uint8_t b1) {
  call(1, kFeet3), val(1, is(m, c.mm)), val(1, *v), val(1, w), val(1, rate), val(1, b1);
}
MSABI void s_push(void* o, const Vec3* v) { call(1, kPush), val(1, is(o, c.o140)), val(1, *v); }
// driver
MSABI void s_baseEnter(void*, const void*) { call(1, kBaseEnter); }
MSABI void s_stickHold(void* tm, float t) { call(1, kStickHold), val(1, is(tm, c.tmObj)), val(1, t); }
MSABI void* s_look1(void* a) { return call(1, kLook1), val(1, is(a, c.actor)), c.look; }
MSABI void s_look2(void* l) { call(1, kLook2), val(1, is(l, c.look)); }
MSABI void s_lookAway(void* o, const Vec3* v) { call(1, kLookAway), val(1, is(o, c.o110)), val(1, *v); }
MSABI void s_collScale(void* a, float s) { call(1, kCollScale), val(1, is(a, c.actor)), val(1, s); }
MSABI void s_dBaseExit(void*) { call(1, kDBaseExit); }
MSABI void s_collReset(void* a) { call(1, kCollReset), val(1, is(a, c.actor)); }
MSABI void s_c288Exit(void* o) { call(1, kC288Exit), val(1, is(o, c.o288)); }
MSABI void s_c1e8Exit(void* o) { call(1, kC1e8Exit), val(1, is(o, c.o1e8)); }
MSABI void s_wallClear(void* m) { call(1, kWallClear), val(1, is(m, c.dm)); }
MSABI void s_c110Exit(void* o) { call(1, kC110Exit), val(1, is(o, c.o110)); }
MSABI void* s_procObj(void* p) { return call(1, kProcObj), val(1, is(p, c.s48)), c.procComp; }
MSABI float s_timeInPhase(void*, uint32_t z) { return call(1, kTimeInPhase), val(1, z), c.tip; }
MSABI double s_clock(void*) { return call(1, kClock), c.clock; }
void* component(const void* cls) {
  const uint64_t rva = uint64_t(static_cast<const uint8_t*>(cls) - c.base);
  val(1, uint32_t(rva));
  if (rva == 0xb244c70) return c.procComp;
  if (rva == 0xb237840) return c.beamIdle ? c.beamComp : nullptr;
  if (rva == 0xb24be40) return c.wallGrasp ? c.beamComp : nullptr;
  std::abort();
}
MSABI void* s_find80(uint8_t* p, const void* cls) { return call(1, kFindComp), val(1, is(p, c.actor + 0x80)), component(cls); }
MSABI void* s_find58(uint8_t* p, const void* cls) { return call(1, kFindComp), val(1, is(p, c.actor + 0x58)), component(cls); }
uint8_t macroBit(uint32_t m) { return m == 0x100000 ? c.macroBits[0] : m == 0x1c000 ? c.macroBits[1] : m == 0x80000 ? c.macroBits[2] : 2; }
MSABI bool s_macroHas(void* o, uint32_t m) { return call(1, kMacroHas), val(1, is(o, c.macro)), val(1, m), macroBit(m) == 1; }
MSABI void s_c288Normal(void* o, const Vec3* v) { call(1, kC288Normal), val(1, is(o, c.o288)), val(1, *v); }
MSABI void s_c1e8Normal(void* o, const Vec3* v) { call(1, kC1e8Normal), val(1, is(o, c.o1e8)), val(1, *v); }
MSABI void s_wallNormal(void* m, const Vec3* v) { call(1, kWallNormal), val(1, is(m, c.dm)), val(1, *v); }
MSABI const void* s_dodgeCfg(void* m) { return call(1, kDodgeCfg), val(1, is(m, c.dm)), c.dodgeCfg; }
// TM virtuals
MSABI bool s_tmLedge(void*, uint32_t a, uint32_t b) { return call(1, kTmLedge), val(1, a), val(1, b), c.tm[0]; }
MSABI bool s_tmWallRun(void*, uint32_t a, uint64_t b, uint64_t d, float e) {
  return call(1, kTmWallRun), val(1, a), val(1, b), val(1, d), val(1, e), c.tm[1];
}
MSABI bool s_tm1c0(void*) { return call(1, kTm1c0), c.tm[2]; }
MSABI bool s_tmParry(void*, uint32_t a) { return call(1, kTmParry), val(1, a), c.tm[3]; }
MSABI bool s_tm1f8(void*) { return call(1, kTm1f8), c.tm[4]; }
MSABI bool s_tmMelee(void*, float w) { return call(1, kTmMelee), val(1, w), c.tm[5]; }
MSABI bool s_tm260(void*, uint32_t a, uint32_t b) { return call(1, kTm260), val(1, a), val(1, b), c.tm[6]; }
MSABI bool s_tm688(void*, uint32_t a, uint32_t b, uint32_t d) {
  return call(1, kTm688), val(1, a), val(1, b), val(1, d), c.tm[7];
}
MSABI bool s_tmRoll(void*, float a, uint32_t b, uint32_t d) { return call(1, kTmRoll), val(1, a), val(1, b), val(1, d), c.tm[8]; }
MSABI bool s_tmWallJump(void*, const Vec3* n, uint32_t type, float t, uint8_t z) {
  return call(1, kTmWallJump), val(1, *n), val(1, type), val(1, t), val(1, z), c.tm[9];
}
MSABI bool s_tmFall(void*, const Vec3* v, uint8_t force, const void* req) {
  return call(1, kTmFall), val(1, *v), val(1, force), val(1, uint8_t(req == nullptr)), c.tm[10];
}

// ---- the port's side ----
const Mat4& identity() { return *reinterpret_cast<const Mat4*>(c.base + 0xa019980); }

struct Port final : DodgeToWallProcCalls, DodgeToWallDriverCalls, CombatLocationCalls {
  // combat location
  bool Macro(uint32_t m) override { return call(0, kMacroHas), val(0, uint8_t(1)), val(0, m), macroBit(m) == 1; }
  const uint8_t* BeamIdle() override {
    call(0, kFindComp), val(0, uint8_t(1)), val(0, 0xb237840u);
    return c.beamIdle ? c.beamComp : nullptr;
  }
  bool WallGrasp() override { return call(0, kFindComp), val(0, uint8_t(1)), val(0, 0xb24be40u), c.wallGrasp; }
  float MoverF6dc() override { return get<float>(c.mover + 0x6dc); }
  // processor
  void StateOnEnter() override { call(0, kStateEnter); }
  bool HandleLive(uint64_t h) override { return call(0, kResolve), val(0, h), c.handleLive; }
  uint32_t HandleId(uint64_t h) override { return call(0, kHandleId), val(0, h), c.handleId; }
  void MacroSet(uint32_t m) override { call(0, kMacroSet), val(0, uint8_t(1)), val(0, m); }
  bool EntityFound(uint32_t id) override { return call(0, kLookup), val(0, id), c.found; }
  const Mat4* EntityXform() override { return c.rec ? static_cast<const Mat4*>(c.rec) : nullptr; }
  bool EntityLive() override {
    return c.rec && c.rec == &c.ent && !c.ent.dead && c.ent.skeleton;
  }
  bool EntityJoint(int32_t joint) override {
    call(0, kJoint), val(0, uint8_t(1)), val(0, joint);
    return c.jointOk;
  }
  Mat4 EntityBone(int32_t joint) override { return c.ent.bones[joint]; }
  Vec3 ActorPosition() override { return call(0, kActorPos), Vec3{c.actorPos[0], c.actorPos[1], c.actorPos[2]}; }
  void DirectionTag(const Vec3& d) override {
    call(0, kDirTag), val(0, d), val(0, uint8_t(0)), val(0, uint8_t(1)), val(0, 0.707f), val(0, uint8_t(1));
  }
  void Stance(uint32_t s) override { call(0, kStance), val(0, uint8_t(1)), val(0, s); }
  void RequestClip(uint32_t clip) override {
    call(0, kRequest), val(0, uint8_t(1)), val(0, clip), val(0, uint64_t(0)), val(0, -1.0f), val(0, uint64_t(0));
  }
  float ActorValue(uint32_t h) override {
    return call(0, kActorValue), val(0, uint8_t(1)), val(0, h), val(0, uint64_t(0)), actorValue(h);
  }
  float ClipDuration() override { return call(0, kDuration), val(0, uint8_t(1)), val(0, 0u), c.duration; }
  float MoverVelocity(Vec3* dir) override {
    call(0, kMoverVel), val(0, uint8_t(1)), val(0, 0.2f), val(0, uint8_t(1)), val(0, uint8_t(0));
    *dir = c.moverDir;
    return c.moverLen;
  }
  launch::RootDelta RootDelta(float t0, float t1) override {
    call(0, kRootDelta), val(0, uint8_t(1)), val(0, t0), val(0, t1);
    return {{0, 0, 0, 1}, c.root};
  }
  void SetClipTime(float t) override { call(0, kSetTime), val(0, uint8_t(1)), val(0, t), val(0, 0u); }
  void MoverFlagsSet() override { call(0, kFlagsSet), val(0, uint8_t(1)); }
  void MoverLimits(float a, float b, float d) override { call(0, kLimits), val(0, uint8_t(1)), val(0, a), val(0, b), val(0, d); }
  void DodgeClearCooldown() override { call(0, kCooldown), val(0, uint8_t(1)); }
  void DodgeStart(uint32_t type, const Vec3& dir) override {
    call(0, kDodgeStart), val(0, uint8_t(1)), val(0, type), val(0, uint64_t(0)), val(0, dir), val(0, uint8_t(1));
  }
  void BodySize() override {
    call(0, kSizeCfg), val(0, uint8_t(1)), val(0, 8u);
    call(0, kBodySize), val(0, uint8_t(1)), val(0, uint8_t(1));
  }
  uint32_t WebLine(const Vec3& pos) override {
    call(0, kEffect), val(0, uint8_t(1)), val(0, uint8_t(1));
    call(0, kEffectPos), val(0, uint8_t(1)), val(0, pos), val(0, -1);
    return c.effect;
  }
  float LayerTime() override { return call(0, kLayerTime), val(0, uint8_t(1)), val(0, 0u), nextTime(); }
  void RemainingRoot() override { call(0, kRemaining), val(0, uint8_t(1)), val(0, -1.0f); }
  void SetRate(float r) override { call(0, kSetRate), val(0, uint8_t(1)), val(0, r), val(0, 0u); }
  void BaseOnExit() override {
    if (driver) {
      call(0, kDBaseExit);
      return;
    }
    call(0, kBaseExit);
  }
  bool HasMacro() override { return get<void*>(c.cache + 0xa8) != nullptr; }
  void MacroClear(uint32_t m) override { call(0, kMacroClear), val(0, uint8_t(1)), val(0, m); }
  bool HasDodgeManager() override { return get<void*>(c.cache + 0x168) != nullptr; }
  void DodgeContinue() override { call(0, kContinue), val(0, uint8_t(1)); }
  bool HasTargetTracker() override { return get<void*>(c.cache + 0x140) != nullptr; }
  void TargetTrackerClear() override { call(0, kTrkClear), val(0, uint8_t(1)); }
  void BodySizeClear() override { call(0, kBodyClear), val(0, uint8_t(1)); }
  void MoverFlagsClear() override { call(0, kFlagsClear), val(0, uint8_t(1)); }
  uint16_t ZBias() override { return c.xo.zbias; }
  void ZBiasClear() override {
    c.xo.zbias = 0;
    call(0, kZBias), val(0, uint8_t(1)), val(0, -1);
  }
  void Near() override { call(0, kNear), val(0, uint8_t(1)); }
  void Release(uint32_t e) override { call(0, kRelease), val(0, e); }
  Mat4 ActorXform() override { return get<const Mat4*>(c.actor) ? c.xo.m : identity(); }
  bool Warp(const anim::WarpRequest& q, Vec3* disp, Vec3* facing) override {
    call(0, kWarp), val(0, uint8_t(1)), val(0, *disp), val(0, *facing), val(0, uint8_t(1));
    put_bytes(0, &q, sizeof q);
    if (c.warpWrite) *disp = c.warpDisp, *facing = c.warpFacing;
    return c.warpRet;
  }
  bool ClipPlaying() override { return (c.graph[0xa0] & 1) && !(c.graph[0xa8] & 1); }
  void Move(const Vec3& d, const Vec3& f, bool turn) override { call(0, kMove), val(0, d), val(0, f), val(0, uint8_t(turn)); }
  void Feet(const Vec3& v) override {
    call(0, kFeet1), val(0, uint8_t(1)), val(0, v), val(0, uint8_t(1)), val(0, 0.0f), val(0, uint8_t(1)), val(0, uint8_t(0));
    call(0, kFeet2), val(0, uint8_t(1)), val(0, v), val(0, uint8_t(1)), val(0, 0.0f), val(0, uint8_t(1));
    call(0, kFeet3), val(0, uint8_t(1)), val(0, v), val(0, uint8_t(1)), val(0, 0.0f), val(0, uint8_t(1));
  }
  void Push(const Vec3& v) override { call(0, kPush), val(0, uint8_t(1)), val(0, v); }
  // driver
  bool driver = false;
  void BaseOnEnter() override { call(0, kBaseEnter); }
  void TmMinTime(float t) override { call(0, kStickHold), val(0, uint8_t(1)), val(0, t); }
  void CameraModes() override { put(c.cam108 + 0x80, 1u), put(c.cam108 + 0x84, 2u); }
  void CameraReset() override { call(0, kLook1), val(0, uint8_t(1)), call(0, kLook2), val(0, uint8_t(1)); }
  void LookAway(const Vec3& v) override { call(0, kLookAway), val(0, uint8_t(1)), val(0, v); }
  void CollisionScale(float s) override { call(0, kCollScale), val(0, uint8_t(1)), val(0, s); }
  void CollisionScaleReset() override { call(0, kCollReset), val(0, uint8_t(1)); }
  bool HasCache288() override { return get<void*>(c.cache + 0x288) != nullptr; }
  void Cache288Exit() override { call(0, kC288Exit), val(0, uint8_t(1)); }
  bool HasCache138() override { return get<void*>(c.cache + 0x138) != nullptr; }
  void Cache138Normal(const Vec3& n) override { put(c.o138 + 0xa1e4, n); }
  bool HasCache1e8() override { return get<void*>(c.cache + 0x1e8) != nullptr; }
  void Cache1e8Exit() override { call(0, kC1e8Exit), val(0, uint8_t(1)); }
  void DodgeWallNormalClear() override { call(0, kWallClear), val(0, uint8_t(1)); }
  bool HasCache110() override { return get<void*>(c.cache + 0x110) != nullptr; }
  void Cache110Exit() override { call(0, kC110Exit), val(0, uint8_t(1)); }
  uint8_t ProcFlags() override { return call(0, kProcObj), val(0, uint8_t(1)), c.procComp[0x154]; }
  float TimeInPhase() override { return call(0, kTimeInPhase), val(0, 0u), c.tip; }
  double Clock() override { return call(0, kClock), c.clock; }
  Vec3 ProcNormal() override {
    call(0, kFindComp), val(0, uint8_t(1)), val(0, 0xb244c70u);
    return get<Vec3>(c.procComp + 0x114);
  }
  Vec3 ActorForward() override {
    const Mat4& m = get<const Mat4*>(c.actor) ? c.xo.m : identity();
    return {m.r[2].x, m.r[2].y, m.r[2].z};
  }
  void Cache288Normal(const Vec3& v) override { call(0, kC288Normal), val(0, uint8_t(1)), val(0, v); }
  void Cache1e8Normal(const Vec3& v) override { call(0, kC1e8Normal), val(0, uint8_t(1)), val(0, v); }
  void DodgeWallNormal(const Vec3& v) override { call(0, kWallNormal), val(0, uint8_t(1)), val(0, v); }
  bool LedgeGrab() override { return call(0, kTmLedge), val(0, 0u), val(0, 0u), c.tm[0]; }
  bool WallRun() override {
    return call(0, kTmWallRun), val(0, 0x80u), val(0, uint64_t(0)), val(0, uint64_t(0)), val(0, 0.0f), c.tm[1];
  }
  bool Tm1c0() override { return call(0, kTm1c0), c.tm[2]; }
  bool Parry() override { return call(0, kTmParry), val(0, 0u), c.tm[3]; }
  bool Tm1f8() override { return call(0, kTm1f8), c.tm[4]; }
  bool Melee(float w) override { return call(0, kTmMelee), val(0, w), c.tm[5]; }
  bool Tm260() override { return call(0, kTm260), val(0, 0u), val(0, 1u), c.tm[6]; }
  float MoverHeight() override { return get<float>(c.mover + 0x6e0); }
  bool Tm688(uint32_t mode) override { return call(0, kTm688), val(0, mode), val(0, 0u), val(0, 0u), c.tm[7]; }
  bool Roll() override { return call(0, kTmRoll), val(0, 0.0f), val(0, 0u), val(0, 0x82u), c.tm[8]; }
  bool WallJump(const Vec3& n) override {
    return call(0, kTmWallJump), val(0, n), val(0, 0x21u), val(0, 0.2f), val(0, uint8_t(0)), c.tm[9];
  }
  float MaxTimeOnWall() override { return call(0, kDodgeCfg), val(0, uint8_t(1)), get<float>(c.dodgeCfg + 0x1140); }
  bool Fall(const Vec3& v) override { return call(0, kTmFall), val(0, v), val(0, uint8_t(1)), val(0, uint8_t(1)), c.tm[10]; }
};

Mat4 randomMat(Rng& r) {
  Mat4 m;
  for (int i = 0; i < 4; ++i) m.r[i] = {val(r, -1, 1), val(r, -1, 1), val(r, -1, 1), r.chance(80) ? 0.0f : val(r, -1, 1)};
  if (r.chance(70)) {
    // a rotation-like frame with a translation
    const float a = r.uni(-3.1f, 3.1f), s = std::sin(a), co = std::cos(a);
    m.r[0] = {co, 0, -s, 0}, m.r[1] = {0, 1, 0, 0}, m.r[2] = {s, 0, co, 0};
  }
  m.r[3] = {val(r, -100, 100), val(r, -20, 60), val(r, -100, 100), 1.0f};
  return m;
}

void randomWorld(Rng& r, ts::Oracle& o) {
  c.handleLive = r.chance(30), c.found = r.chance(40), c.jointOk = r.chance(70);
  c.warpRet = r.chance(50), c.warpWrite = r.chance(70);
  for (bool& b : c.tm) b = r.chance(12);
  c.handleId = uint32_t(r.next()), c.effect = uint32_t(r.next()), c.reqHandle = uint32_t(r.next());
  for (float& v : c.actorValue) v = r.chance(25) ? -1.0f : val(r, -0.5f, 2.0f);
  c.duration = val(r, 0, 3), c.moverLen = val(r, 0, 20), c.maxOnWall = val(r, 0, 2), c.tip = val(r, -0.5f, 3);
  c.moverDir = vec(r, -1, 1), c.root = r.chance(10) ? Vec3{0, 0, 0} : vec(r, -5, 5);
  c.warpDisp = vec(r, -1, 1), c.warpFacing = vec(r, -1, 1), c.procNormal = vec(r, -1, 1);
  for (float& t : c.times) t = val(r, -0.5f, 3);
  c.timeAt = 0;
  c.clock = r.chance(5) ? double(ext(r)) : double(r.uni(0, 1000));
  for (int i = 0; i < 4; ++i) c.actorPos[i] = val(r, -100, 100);
  put(c.dodgeCfg + 0x1140, c.maxOnWall);
  put(c.mover + 0x6e0, val(r, -1, 3));
  c.graph[0xa0] = uint8_t(r.next()), c.graph[0xa8] = uint8_t(r.next());
  c.procComp[0x154] = uint8_t(r.next());
  c.beamIdle = r.chance(50), c.wallGrasp = r.chance(20);
  c.beamComp[0x1a8] = uint8_t(r.next());
  for (bool& b : c.macroBits) b = r.chance(25);
  put(c.mover + 0x6dc, r.chance(10) ? 0.0f : val(r, -1, 1));
  put(c.o1f0 + 0x10, (void*)c.actor);
  put(c.o1f0 + 0x58, (void*)c.cache);
  put(c.procComp + 0x114, c.procNormal);
  // the actor's transform object and the entity
  c.xo.m = randomMat(r);
  c.xo.dead = r.chance(10) ? 1 : 0;
  c.xo.zbias = r.chance(50) ? 0 : uint16_t(r.next());
  put(c.actor, r.chance(10) ? nullptr : (void*)&c.xo);
  put<uint16_t>(c.actor + 0x88, r.chance(50) ? 0 : 1);
  c.ent.m = randomMat(r);
  c.ent.dead = r.chance(10) ? 1 : 0;
  c.ent.skeleton = r.chance(10) ? nullptr : (const void*)c.size;
  for (Mat4& b : c.bones) b = randomMat(r);
  c.ent.bones = c.bones;
  c.rec = r.chance(10) ? nullptr : (const void*)&c.ent;
  for (uint32_t off = 0; off < sizeof c.cam108; off += 4) put(c.cam108 + off, uint32_t(r.next()));
  for (uint32_t off = 0xa1e0; off < 0xa1f0; off += 4) put(c.o138 + off, uint32_t(r.next()));
  // the cache
  put(c.cache + 0x50, (void*)c.graph);
  put(c.cache + 0x80, (void*)c.cfg80);
  put(c.cache + 0xa8, r.chance(85) ? (void*)c.macro : nullptr);
  put(c.cache + 0xf0, (void*)c.mm);
  put(c.cache + 0xf8, (void*)c.mover);
  put(c.cache + 0x108, (void*)c.cam108);
  put(c.cache + 0x110, r.chance(90) ? (void*)c.o110 : nullptr);
  put(c.cache + 0x138, r.chance(90) ? (void*)c.o138 : nullptr);
  put(c.cache + 0x140, r.chance(90) ? (void*)c.o140 : nullptr);
  put(c.cache + 0x168, r.chance(90) ? (void*)c.dm : nullptr);
  put(c.cache + 0x1e8, r.chance(90) ? (void*)c.o1e8 : nullptr);
  put(c.cache + 0x1f0, (void*)c.o1f0);
  put(c.cache + 0x288, r.chance(90) ? (void*)c.o288 : nullptr);
  (void)o;
}

// The non-null-checked cache objects some functions use unconditionally.
void cacheForce(bool proc, int f) {
  if (proc) {
    put(c.cache + 0xa8, (void*)c.macro);
    put(c.cache + 0x168, (void*)c.dm);
    if (f == 3) put(c.cache + 0x140, (void*)c.o140);  // motion's push
    if (f == 1) {  // OnExit reads the actor transform object's z bias without a null test
      put(c.actor, (void*)&c.xo);
      c.xo.dead = 0;
    }
  } else {
    put(c.cache + 0x110, (void*)c.o110);
    put(c.cache + 0x138, (void*)c.o138);
    put(c.cache + 0x168, (void*)c.dm);
    put(c.cache + 0x1e8, (void*)c.o1e8);
    put(c.cache + 0x288, (void*)c.o288);
  }
}

DodgeToWallData randomRequest(Rng& r) {
  DodgeToWallData q;
  auto* b = reinterpret_cast<uint8_t*>(&q);
  for (size_t i = 0; i < sizeof q; ++i) b[i] = uint8_t(r.next());
  q.pos = vec(r, -100, 100);
  q.normal = r.chance(80) ? Vec3{r.uni(-1, 1), 0.0f, r.uni(-1, 1)} : vec(r, -1, 1);
  q.handle = r.next();
  q.id = r.chance(30) ? 0 : uint32_t(r.next());
  q.material = r.chance(40) ? -1 : r.chance(80) ? int32_t(r.next() % 4) : -int32_t(r.next() % 1000);
  q.f50 = r.chance(50) ? 1 : uint8_t(r.next());
  return q;
}

void randomProc(Rng& r, uint8_t* p) {
  for (uint32_t off = 0; off < 0x158; off += 4) put(p + off, val(r, -3, 30));
  put(p + 0x10, (void*)c.actor);
  put(p + 0xf0, (void*)c.cache);
  DodgeToWallProc& t = *reinterpret_cast<DodgeToWallProc*>(p + 0x100);
  t.entity = r.chance(30) ? 0 : uint32_t(r.next());
  t.pos = vec(r, -100, 100), t.normal = vec(r, -1, 1), t.localPos = vec(r, -10, 10), t.localNormal = vec(r, -1, 1);
  t.target = vec(r, -100, 100);
  t.joint = r.chance(40) ? -1 : r.chance(80) ? int32_t(r.next() % 4) : -int32_t(r.next() % 100);
  if (t.joint >= 4) t.joint = 3;
  t.t0 = val(r, -0.5f, 1), t.t1 = val(r, -0.5f, 2), t.speed = val(r, -5, 20);
  t.flags = uint8_t(r.next());
  if (r.chance(30)) t.flags &= 0xfc;
  std::memcpy(c.actorPos, &t.target, sizeof t.target);
  if (r.chance(50)) {
    // near the target, as the motion gets
    for (int i = 0; i < 3; ++i) c.actorPos[i] += r.uni(-0.6f, 0.6f);
    c.xo.m.r[3] = {c.actorPos[0], c.actorPos[1], c.actorPos[2], 1.0f};
  }
}

void randomDriver(Rng& r, uint8_t* d) {
  for (uint32_t off = 0; off < 0x160; off += 4) put(d + off, val(r, -3, 30));
  put(d + 0x10, (void*)c.actor);
  put(d + 0x48, (void*)c.s48);
  put(d + 0x110, (void*)c.tmObj);
  put(d + 0x128, (void*)c.cache);
  DodgeToWallDriver& t = *reinterpret_cast<DodgeToWallDriver*>(d + 0x140);
  t.entity = r.chance(40) ? 0 : uint32_t(r.next());
  t.normal = vec(r, -1, 1);
  t.start = r.chance(40) ? -1.0 : r.chance(5) ? double(ext(r)) : c.clock - double(r.uni(-0.5f, 2));
  t.holdEvent = r.chance(30) ? 1e30f : val(r, -1, 2);
  t.holdRead = uint8_t(r.chance(50));
}

bool logs(ts::Checker& k, const char* what, int i) {
  if (k.eq_bytes(c.log[0], c.log[1], what, i) || !getenv("DUMP")) return true;
  for (int who = 0; who < 2; ++who) {
    std::fprintf(stderr, who ? "exe : " : "port: ");
    for (uint8_t b : c.log[who]) std::fprintf(stderr, "%02x", b);
    std::fprintf(stderr, "\n");
  }
  std::exit(1);
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 100000;
  ts::Checker k{"state_dodge_to_wall_state_oracle"};
  Rng r(7);
  c.base = &o.exe.ref<uint8_t>(0);
  // .data 0xa019980 is the identity the game's static initializer writes (the image maps it zeroed).
  o.exe.ref<Mat4>(0xa019980) = Mat4{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};

  const std::pair<uint32_t, const void*> patches[] = {
      {0x3673ab0, (const void*)&s_stateEnter}, {0x34d2d20, (const void*)&s_resolve},
      {0x34d2e50, (const void*)&s_handleId},   {0x28a8970, (const void*)&s_lookup},
      {0x2afca60, (const void*)&s_joint},      {0x29ba760, (const void*)&s_actorPos},
      {0x119ed90, (const void*)&s_dirTag},     {0xfbb0a0, (const void*)&s_stance},
      {0x28c7080, (const void*)&s_request},    {0x3256ed0, (const void*)&s_actorValue},
      {0x28cc330, (const void*)&s_duration},   {0x28cbd60, (const void*)&s_rootDelta},
      {0x28ce660, (const void*)&s_setTime},    {0x119e1c0, (const void*)&s_flagsSet},
      {0x3514e50, (const void*)&s_limits},     {0x108a5a0, (const void*)&s_cooldown},
      {0x1088d40, (const void*)&s_dodgeStart}, {0x107c610, (const void*)&s_sizeCfg},
      {0x10bb290, (const void*)&s_bodySize},   {0x1032080, (const void*)&s_effectInit},
      {0x28a42c0, (const void*)&s_effect},     {0x10330e0, (const void*)&s_effectPos},
      {0x28cc750, (const void*)&s_layerTime},  {0x28cbf10, (const void*)&s_remaining},
      {0x28ce590, (const void*)&s_setRate},    {0x3674a80, (const void*)&s_baseExit},
      {0x1089220, (const void*)&s_continue},   {0xf2b220, (const void*)&s_trkClear},
      {0x10ba890, (const void*)&s_bodyClear},  {0x119e210, (const void*)&s_flagsClear},
      {0x2cf6400, (const void*)&s_zbias},      {0x29bd730, (const void*)&s_release},
      {0x28c7f70, (const void*)&s_warp},       {0x13daca0, (const void*)&s_near},
      {0x119e880, (const void*)&s_move},       {0x350d190, (const void*)&s_feet1},
      {0x350d2f0, (const void*)&s_feet2},      {0x350d030, (const void*)&s_feet3},
      {0xf2b370, (const void*)&s_push},        {0x3678b70, (const void*)&s_baseEnter},
      {0x113a470, (const void*)&s_stickHold},  {0x9d89b0, (const void*)&s_look1},
      {0x9d87f0, (const void*)&s_look2},       {0x10391f0, (const void*)&s_lookAway},
      {0x3520520, (const void*)&s_collScale},  {0x119f330, (const void*)&s_dBaseExit},
      {0x351fd90, (const void*)&s_collReset},  {0xf5dfe0, (const void*)&s_c288Exit},
      {0xfb6360, (const void*)&s_c1e8Exit},    {0x1085cb0, (const void*)&s_wallClear},
      {0x10391c0, (const void*)&s_c110Exit},   {0x3674340, (const void*)&s_procObj},
      {0x3673d20, (const void*)&s_timeInPhase}, {0x29ba810, (const void*)&s_clock},
      {0x29bd860, (const void*)&s_find80},     {0x29bea20, (const void*)&s_find58},
      {0xf640c0, (const void*)&s_c288Normal},  {0xfb7110, (const void*)&s_c1e8Normal},
      {0x108a800, (const void*)&s_wallNormal}, {0x1086c10, (const void*)&s_dodgeCfg},
  };
  for (auto [rva, fn] : patches) o.exe.patch_jump(rva, fn);
  c.macroVt[0x50 / 8] = (const void*)&s_macroSet;
  c.macroVt[0x58 / 8] = (const void*)&s_macroClear;
  c.macroVt[0x60 / 8] = (const void*)&s_macroHas;
  put(c.macro, (const void*)c.macroVt);
  c.mmVt[0xd8 / 8] = (const void*)&s_moverVel;
  put(c.mm, (const void*)c.mmVt);
  c.tmVt[0x2b0 / 8] = (const void*)&s_tmLedge;
  c.tmVt[0x5c8 / 8] = (const void*)&s_tmWallRun;
  c.tmVt[0x1c0 / 8] = (const void*)&s_tm1c0;
  c.tmVt[0xf8 / 8] = (const void*)&s_tmParry;
  c.tmVt[0x1f8 / 8] = (const void*)&s_tm1f8;
  c.tmVt[0x170 / 8] = (const void*)&s_tmMelee;
  c.tmVt[0x260 / 8] = (const void*)&s_tm260;
  c.tmVt[0x688 / 8] = (const void*)&s_tm688;
  c.tmVt[0xc8 / 8] = (const void*)&s_tmRoll;
  c.tmVt[0x158 / 8] = (const void*)&s_tmWallJump;
  c.tmVt[0xb0 / 8] = (const void*)&s_tmFall;
  put(c.tmObj, (const void*)c.tmVt);
  k.eq_u32(o.exe.ref<uint32_t>(0x99e7ab4), 0x3ecccccd, ".data 0x99e7ab4 (the driver's stick hold)", 0);

  auto o_pEnter = o.fn<MSABI void (*)(void*, const void*)>(0x12cf4b0);
  auto o_pExit = o.fn<MSABI bool (*)(void*)>(0x12cfa80);
  auto o_follow = o.fn<MSABI void (*)(void*)>(0x12d02a0);
  auto o_motion = o.fn<MSABI void (*)(void*, float)>(0x12d0700);
  auto o_dEnter = o.fn<MSABI void (*)(void*, const void*)>(0x12d0ce0);
  auto o_dExit = o.fn<MSABI void (*)(void*)>(0x12d0e20);
  auto o_update = o.fn<MSABI void (*)(void*, float)>(0x12d1290);
  auto o_check = o.fn<MSABI bool (*)(void*)>(0x12d0ed0);
  auto o_location = o.fn<MSABI uint32_t (*)(void*)>(0xfb9650);

  enum Fn { kPEnter, kPExit, kFollow, kMotion, kDEnter, kDExit, kUpdate, kCheck, kLocation, kFns };
  static const char* names[kFns] = {"proc OnEnter 0x12cf4b0", "proc OnExit 0x12cfa80", "follow 0x12d02a0",
                                    "motion 0x12d0700",       "OnEnter 0x12d0ce0",     "OnExit 0x12d0e20",
                                    "update 0x12d1290",       "CheckTransitions 0x12d0ed0",
                                    "combat location 0xfb9650"};
  alignas(16) static uint8_t st[0x160], stP[0x160];
  alignas(16) static uint8_t cam0[sizeof c.cam108], camW[sizeof c.cam108], o1380[0x10], o138W[0x10];
  static XformObj xo0, xoW;
  static Port port;
  int warps = 0, nears = 0, falls = 0, starts = 0, entities = 0;
  for (int i = 0; i < n; ++i) {
    for (int f = 0; f < kFns; ++f) {
      randomWorld(r, o);
      const bool proc = f <= kMotion;
      const size_t sz = proc ? 0x158 : 0x160;
      if (proc) randomProc(r, st);
      else randomDriver(r, st);
      cacheForce(proc, f);
      std::memcpy(stP, st, sz);
      std::memcpy(cam0, c.cam108, sizeof cam0);
      std::memcpy(o1380, c.o138 + 0xa1e0, sizeof o1380);
      xo0 = c.xo;
      for (auto& l : c.log) l.clear();
      const DodgeToWallData req = randomRequest(r);
      const int timeAt = c.timeAt;
      auto rewind = [&] {
        std::memcpy(camW, c.cam108, sizeof camW), std::memcpy(c.cam108, cam0, sizeof cam0);
        std::memcpy(o138W, c.o138 + 0xa1e0, sizeof o138W), std::memcpy(c.o138 + 0xa1e0, o1380, sizeof o1380);
        xoW = c.xo, c.xo = xo0;
        c.timeAt = timeAt;
      };
      auto& P = *reinterpret_cast<DodgeToWallProc*>(stP + 0x100);
      auto& D = *reinterpret_cast<DodgeToWallDriver*>(stP + 0x140);
      port.driver = !proc;
      const int fallsBefore = c.cnt[kTmFall], startsBefore = c.cnt[kClock];
      switch (f) {
        case kPEnter:
          o_pEnter(st, &req);
          rewind();
          DodgeToWallProcOnEnter(P, req, port);
          break;
        case kPExit:
          o_pExit(st);
          rewind();
          DodgeToWallProcOnExit(P, port);
          break;
        case kFollow:
          o_follow(st);
          rewind();
          DodgeToWallProcFollow(P, port);
          break;
        case kMotion:
          o_motion(st, r.uni(0, 0.1f));
          rewind();
          DodgeToWallProcMotion(P, port);
          break;
        case kDEnter:
          o_dEnter(st, &req);
          rewind();
          DodgeToWallOnEnter(D, req, port);
          break;
        case kDExit:
          o_dExit(st);
          rewind();
          DodgeToWallOnExit(port);
          break;
        case kUpdate:
          o_update(st, r.uni(0, 0.1f));
          rewind();
          DodgeToWallUpdate(D, port);
          break;
        case kCheck:
          val(1, uint8_t(o_check(st)));
          rewind();
          val(0, uint8_t(DodgeToWallCheck(D, port)));
          break;
        case kLocation:
          put(c.cache + 0xa8, (void*)c.macro);
          val(1, o_location(c.o1f0));
          rewind();
          val(0, CombatLocation(port));
          break;
      }
      falls += c.cnt[kTmFall] - fallsBefore;
      starts += f == kUpdate && c.cnt[kClock] != startsBefore;
      logs(k, names[f], i);
      if (!k.eq_bytes({stP + 0x100, sz - 0x100}, {st + 0x100, sz - 0x100}, names[f], i) && getenv("DUMP")) {
        for (size_t b = 0x100; b < sz; b += 4)
          std::fprintf(stderr, "+%zx port %08x %g exe %08x %g\n", b, get<uint32_t>(stP + b), get<float>(stP + b),
                       get<uint32_t>(st + b), get<float>(st + b));
        std::exit(1);
      }
      k.eq_bytes({c.cam108, sizeof camW}, {camW, sizeof camW}, names[f], i);
      k.eq_bytes({c.o138 + 0xa1e0, sizeof o138W}, {o138W, sizeof o138W}, names[f], i);
      k.eq_bytes({reinterpret_cast<uint8_t*>(&c.xo), sizeof xoW}, {reinterpret_cast<uint8_t*>(&xoW), sizeof xoW},
                 names[f], i);
    }
    warps = c.cnt[kWarp], nears = c.cnt[kNear], entities = c.cnt[kJoint];
  }
  std::fprintf(stderr, "%d cases x %d functions: %d warps, %d near, %d joint queries, %d hold starts, %d falls\n", n,
               int(kFns), warps, nears, entities, starts, falls);
  return k.report();
}
