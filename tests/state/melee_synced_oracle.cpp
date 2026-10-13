// Oracle test of HeroStateMeleeSynced (port/state/melee_synced.cpp, msm2/state_melee_synced.h): vf10 0x1252b60, OnEnter
// vf11 0x1252bb0 (with every HeroStateMeleeBase / Synced virtual it reaches through the real vtable 0x54499f0), the
// batches A 0x1249490, B 0x12497f0, C 0x1249910, OnExit vf13 0x1252c50, the gravity events vf40 0x1253c50 / vf41
// 0x1253d40, vf43 0x1253bd0 and the finisher event 0x1254090, from Spider-Man2.exe next to the port on random states.
// The originals' callees outside the state (components, the anim graph, the mover, the SyncedAnimManager, the WAM
// move) are logging stubs answering from the same fake objects the port's engine reads; the math they call runs for
// real. Compares the state's bytes after each call, the fake objects the code writes, and the call logs.
// With "into" as the fourth argument the same harness runs HeroStateMeleeIntoCollision (0x4f8 bytes) through its real vtable 0x5449758:
// vf10 0x124c270, vf11 0x124c280, the batches 0x1249490 and 0x12497f0, the update 0x124d8e0 (with the base's batch 2 0x1248cd0 through the
// ClassInfo's parent), vf13 0x124c480, vf40 0x1248940, vf41 0x12489d0, vf42 0x124cfb0 and vf29 0x1248060, next to MeleeIntoCollisionOnBase
// (msm2/state_melee_into_collision.h): the base's own virtuals with this class's vf25 / vf30 / vf42 in their slots.
// Usage: state_melee_synced_oracle <recordings> <test set> [cases] [into]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string_view>
#include <vector>

#include "msm2/state_melee_into_collision.h"
#include "msm2/state_melee_synced.h"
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
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 1e-4f, 0.1f, 0.2f, 1e30f, -1e30f, INFINITY, -INFINITY, NAN};
  return k[r.next() % 12];
}
float pick(Rng& r, float lo, float hi) { return r.chance(4) ? ext(r) : r.uni(lo, hi); }
Vec3 vec(Rng& r, float m) { return {pick(r, -m, m), pick(r, -m, m), pick(r, -m, m)}; }

enum Call : uint32_t {
  kInit = 1, kOnEnter, kHandler, kMove, kActor, kLocJoint, kPrev, kIsA, kHstIsA, kDmgIsA, kMoverVel, kSetF5c8,
  kLockSynced, kLock, kActFlags, kActRange, kGraphRestart, kUserReq, kUserTarget, kRate, kAnimReq, kReqFail,
  kRateCap, kComp, kRemoveComp, kGuest, kResolve, kClock, kAddComp, kMgrAction, kUserComp, kMgrStart, kKind,
  kInst, kInstTag, kHandleGet, kRegistry, kCfgBegin, kFill, kCfgFloat, kMeleeStart, kDodgeStart, kLocPos,
  kActorPos, kCombat, kHold, kMoverRot, kMacro, kInterest, kTip, kAligned, kGuest4, kMotion, kRelease,
  kVertOff, kPos, kTurn, kGravMove, kAnimTime, kRootDelta, kTrav, kTravPost, kFaceLoc, kFaceNone, kPaused,
  kHeroMove, kWebHold, kWebAgain, kWebTime, kWebRelease, kTraj, kAnimRate, kHeadAdj, kBaseExit, kActClear,
  kUnlock1, kUnlockSynced, kUnlock, kUnlockAll, kMeleeCompEnd, kEffect, kDodgeCont, kMeleeEnd, kCombatEnd,
  kVertReset, kReleaseComp, kEvIgnore, kGuestFlags, kDetach, kUserState, kVertAcq, kFinisher, kAnchorEntry,
  kAnchorHandle, kAnchorAdd, kE4, kPlace, kThrash, kClipId, kIcClip, kSample,
};

bool g_into = false;  // HeroStateMeleeIntoCollision

struct Ctx {
  std::vector<uint8_t> log[2];
  alignas(32) uint8_t state[0x4f8], cache[0x400], actor[0x100], entity[0x80], graph[0x600], mover[0x780],
      macro[0x10], user[0x200], move[0x1c0], action[0x300], anim[0x40], hst[0xe0], dmg[0x10], tgtActor[0x100],
      tgtEntity[0x80], wamTarget[0x150], mgr[0xcb0], rateWin[0x160], obj98[0x80], web[0x10], vert[0x10],
      headComp[0x10], character[0x10], meleeMgr[0x10], dodgeMgr[0x10], combat[0x10], meleeComp[0x10],
      anchorComp[0x40], inst[0x40], clip[0x10], ev[0x140], mods[0x10], icClip[0x408], groundObj[0x10];
  alignas(32) float groundMat[16];
  bool hasGround, groundHasMat, hasIcClip;
  float travel;
  const void* hstVt[0x10] = {};
  const void* dmgVt[0x10] = {};
  const void* moverVt[0x20] = {};
  const void* macroVt[0x10] = {};
  // Answers.
  bool hasMove, hasTarget, hasEntity, hasTgtEntity, prev, prevIsA, isBase, isSynced, dmgSynced, hasMgrComp,
      hasRateWin, hasWamTarget, hasE4, mgrResolves, aligned, guest4[2], vertOff, interest[2], faceOff, paused,
      hasCharacter, hasInst, hasWeb, hasVert, hasAnchorEntry, hasAnchorActor, meleeStart, evIgnored;
  int32_t reqRes;
  uint32_t clock, kind, mgrHandle, anchorHandle, anchorType;
  float tip, animTime, animRate, vertDy;
  Vec3 moverVel, actorPos, tgtPos, locPos, motionDisp, motionFace, turnFace, gravOut, rootDelta, travDisp,
      travFace, travPost, headOut, entityScale;
  Quat moverRot;
  TransitionWindow window;
  float cfg[8];
  uint8_t probeFill[0x2a5];
  double tgtF140[2];
  uint8_t locJoint[0x28];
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
T ld(const uint8_t* p) {
  T v;
  std::memcpy(&v, p, sizeof v);
  return v;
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
uint32_t rva(const void* p) { return uint32_t(uint64_t(p) - img()); }
void vec3(int who, const Vec3& v) { val(who, v.x), val(who, v.y), val(who, v.z); }

constexpr uint32_t kCfgKeys[] = {0x5c8c0ec0, 0x949cd751, 0x581166e2, 0x85074850, 0x6552220d, 0xd6c41ca8};
float cfgOf(uint32_t key) {
  for (int i = 0; i < 6; ++i)
    if (kCfgKeys[i] == key) return c.cfg[i];
  std::abort();
}
uint8_t* targetActorOf(uint32_t h) {
  if (!c.hasTarget) return nullptr;
  return (h == ld<uint32_t>(c.state + 0x130) || h == ld<uint32_t>(c.state + 0x134)) ? c.tgtActor : nullptr;
}

// ---- the originals' callees
MSABI void s_init(void* s) { need(s == c.state), val(1, kInit); }
MSABI void s_onEnter(void* s, const void*) { need(s == c.state), val(1, kOnEnter); }
MSABI void s_handler(void* s, const uint8_t* d) {
  need(s == c.state);
  val(1, kHandler), val(1, rva(ld<void*>(d))), val(1, ld<uint64_t>(d + 0x18)), val(1, ld<uint32_t>(d + 0x28));
}
MSABI void* s_move(const uint32_t* h) {
  val(1, kMove), val(1, *h);
  return c.hasMove ? c.move : nullptr;
}
MSABI void* s_actor(const uint32_t* h) {
  val(1, kActor), val(1, *h);
  if (g_into && h == reinterpret_cast<const uint32_t*>(c.state + 0x460)) return c.hasGround ? c.groundObj : nullptr;
  return targetActorOf(*h);
}
MSABI void s_locJoint(uint8_t* l, const void*, uint32_t sub, uint64_t, const void*) {
  val(1, kLocJoint), val(1, sub);
  std::memcpy(l, c.locJoint, 0x28);
}
MSABI void* s_prev(const void*, uint32_t a) {
  need(a == 0);
  val(1, kPrev);
  return c.prev ? c.mods : nullptr;
}
MSABI bool s_isA(const void* o, const void* cls) {
  need(o == c.mods);
  val(1, kIsA), val(1, rva(cls));
  return c.prevIsA;
}
MSABI bool s_hstIsA(const void* o, uint32_t h) {
  need(o == c.hst);
  val(1, kHstIsA), val(1, h);
  return h == 0x86a46881 ? c.isBase : h == 0x4e24ef8e ? c.isSynced : false;
}
MSABI bool s_dmgIsA(const void* o, uint32_t h) {
  need(o == c.dmg && h == 0x65f62a4b);
  val(1, kDmgIsA);
  return c.dmgSynced;
}
MSABI Vec3* s_moverVel(const void* m, Vec3* out, uint8_t a) {
  need(m == c.mover && a == 1);
  val(1, kMoverVel);
  *out = c.moverVel;
  return out;
}
MSABI void s_setF5c8(void* m, float a, float b, float d) {
  need(m == c.mover);
  val(1, kSetF5c8), val(1, a), val(1, b), val(1, d);
}
MSABI void s_lockSynced(void* a, void* t) { need(a == c.actor), val(1, kLockSynced), val(1, t == c.tgtActor); }
MSABI void s_lock(void* a, void* t) { need(a == c.actor), val(1, kLock), val(1, t == c.tgtActor); }
MSABI void s_actFlags(void* a, uint32_t b) { need(a == c.actor), val(1, kActFlags), val(1, b); }
MSABI void s_actRange(void* a, float v) { need(a == c.actor), val(1, kActRange), val(1, v); }
MSABI void s_graphRestart(void* g, uint32_t a) { need(g == c.graph && a == 0), val(1, kGraphRestart), val(1, ld<uint32_t>(c.graph + 0x74)); }
MSABI void s_userReq(void* u, uint32_t h) { need(u == c.user), val(1, kUserReq), val(1, h); }
MSABI void s_userTarget(void* u, void* t, const Vec3* h, uint32_t move, uint8_t ns) {
  need(u == c.user);
  val(1, kUserTarget), val(1, t == c.tgtActor), vec3(1, *h), val(1, move), val(1, ns);
}
MSABI void s_rate(void* g, float r, uint32_t a) { need(g == c.graph && a == 0), val(1, kRate), val(1, r); }
MSABI void* s_animReq(void* g, int32_t* res, uint32_t cls, uint64_t z, float blend, uint64_t z2) {
  need(g == c.graph && z == 0 && z2 == 0);
  val(1, kAnimReq), val(1, cls), val(1, blend);
  *res = c.reqRes;
  return res;
}
MSABI const char* s_err(const int32_t* r) { return val(1, kReqFail), val(1, *r), "err"; }
MSABI void s_log(const void*, const void*, const void*, const void*, const void*) {}
MSABI void s_startTime(void* g, float v, uint32_t a) { need(g == c.graph && a == 0), val(1, kRateCap), val(1, v); }
void* compOf(const uint8_t* actor, const void* cls) {
  const uint32_t k = rva(cls);
  val(1, kComp), val(1, k), val(1, actor == c.tgtActor);
  if (actor == c.tgtActor) return k == 0xb2173d0 && c.hasWamTarget ? c.wamTarget : nullptr;
  if (k == 0xb87e080) return c.hasMgrComp ? c.mgr : nullptr;
  if (k == 0xad68900) return c.hasRateWin ? c.rateWin : nullptr;
  std::abort();
}
MSABI void* s_compB(const uint8_t* p, const void* cls) { return compOf(p - 0x80, cls); }
MSABI void* s_compA(const uint8_t* p, const void* cls) { return compOf(p - 0x58, cls); }
MSABI void s_removeComp(void* comp, uint32_t a) { need(comp == c.mgr && a == 0), val(1, kRemoveComp); }
MSABI void* s_priusCtor(uint8_t* p) {
  std::memset(p, 0, 0x50);
  return p;
}
MSABI bool s_priusInit(uint8_t* p) {
  std::memset(p + 8, 0xab, 0x48);
  put<uint32_t>(p + 0x48, 3);
  return true;
}
MSABI void s_priusNop(void*) {}
MSABI void s_guest(uint8_t*, uint32_t h, uint32_t anim, uint32_t sub) { val(1, kGuest), val(1, h), val(1, anim), val(1, sub); }
MSABI void* s_resolve(const uint32_t* h) {
  val(1, kResolve), val(1, *h);
  if (*h == c.mgrHandle && c.mgrResolves) return c.mgr;
  if (h == reinterpret_cast<const uint32_t*>(c.move + 0xe4)) return c.hasE4 ? c.mods : nullptr;
  return nullptr;
}
MSABI uint32_t* s_clock(const void* s, uint32_t* out) {
  need(s == c.state);
  val(1, kClock);
  *out = c.clock;
  return out;
}
MSABI uint8_t* s_addComp(const void* actor, const void* cls, const uint8_t* p) {
  need(actor == c.actor);
  const uint32_t k = rva(cls);
  val(1, kAddComp), val(1, k);
  if (k == 0xb87e080) {
    val(1, ld<uint32_t>(p + 8)), val(1, ld<uint32_t>(p + 0x20)), val(1, ld<uint32_t>(p + 0x24));
    val(1, ld<uint32_t>(p + 0x28)), val(1, ld<uint32_t>(p + 0x2c)), val(1, p[0x30]), val(1, p[0x38]);
    val(1, ld<uint32_t>(p + 0x48));
    return c.mgr;
  }
  return c.anchorComp;
}
MSABI void s_mgrAction(void* m, uint32_t v) { need(m == c.mgr), val(1, kMgrAction), val(1, v); }
MSABI void s_userComp(void* u, void* m, const void* mods, uint32_t n) {
  need(u == c.user && m == c.mgr);
  val(1, kUserComp), val(1, mods != nullptr), val(1, n);
}
MSABI void s_mgrStart(void* m, uint32_t clk) { need(m == c.mgr), val(1, kMgrStart), val(1, clk); }
MSABI void s_place(void* u, const uint8_t* place) { need(u == c.user), val(1, kPlace), put_bytes(1, place, 0x28); }
MSABI void s_thrash(void* st, void* cache) { need(st == c.state && cache == c.cache), val(1, kThrash); }
MSABI uint32_t* s_clipId(const void* g, uint32_t* out, uint32_t id, uint8_t one) {
  need(g == c.graph && one == 1);
  val(1, kClipId), val(1, id);
  *out = 0x5151;
  return out;
}
MSABI void s_sample(const uint8_t* clip, uint8_t* out, float from, float to, uint64_t z) {
  need(clip == c.icClip && z == 0);
  val(1, kSample), val(1, from), val(1, to);
  put(out + 0x3c, c.travel);
}
MSABI const uint8_t* s_relArray(const uint8_t* p) { return p == c.hst + 0xc8 ? c.mods : reinterpret_cast<const uint8_t*>("name"); }
MSABI void* s_anchorEntry(void* m, uint32_t clk, uint32_t z) {
  need(m == c.mgr && z == 0);
  val(1, kAnchorEntry), val(1, clk);
  return c.hasAnchorEntry ? c.inst : nullptr;
}
MSABI uint32_t* s_anchorHandle(void* m, uint32_t* out, uint32_t v) {
  need(m == c.mgr);
  val(1, kAnchorHandle), val(1, v);
  *out = 0x777;
  return out;
}
MSABI uint32_t s_kind(const void* ch) { need(ch == c.character), val(1, kKind); return c.kind; }
MSABI void* s_inst(const void* g, uint32_t cls) {
  need(g == c.graph);
  val(1, kInst), val(1, cls);
  return c.hasInst ? c.inst : nullptr;
}
MSABI void s_instTag(void* i, uint32_t h, uint8_t v) { need(i == c.inst), val(1, kInstTag), val(1, h), val(1, v); }
MSABI uint32_t* s_handleGet(const void* p, uint32_t* out, uint32_t) {
  need(p == c.graph + 0x70);
  val(1, kHandleGet);
  *out = 0x5150;
  return out;
}
MSABI void* s_registry(const void*, uint32_t h) {
  if (h == 0x5151) return val(1, kIcClip), c.hasIcClip ? c.icClip : nullptr;
  need(h == 0x5150), val(1, kRegistry);
  return c.clip;
}
MSABI void s_cfgBegin(void* cfg, const void* actor, const void* clip, float, float) {
  need(actor == c.actor && clip == c.clip);
  (void)cfg;
  val(1, kCfgBegin);
}
MSABI void s_fill(const void* actor, TransitionWindow* w, const void* clip, const void*) {
  need(actor == c.actor && clip == c.clip);
  val(1, kFill);
  *w = c.window;
}
MSABI float s_cfgFloat(const void*, uint32_t key) { return val(1, kCfgFloat), val(1, key), cfgOf(key); }
MSABI bool s_meleeStart(void* m, uint32_t move, uint32_t flags) {
  need(m == c.meleeMgr);
  val(1, kMeleeStart), val(1, move), val(1, flags);
  return c.meleeStart;
}
MSABI void s_dodgeStart(void* d, uint32_t k, uint32_t t, const Vec3* h, uint8_t one) {
  need(d == c.dodgeMgr && k == 0xd && one == 1);
  val(1, kDodgeStart), val(1, t), vec3(1, *h);
}
MSABI Vec3* s_locPos(const void* l, Vec3* out) {
  need(l == c.state + 0x160);
  val(1, kLocPos);
  *out = c.locPos;
  return out;
}
MSABI const Vec3* s_actorPos(const void* s) { need(s == c.state), val(1, kActorPos); return &c.actorPos; }
MSABI void s_combat(void* cm, void* t, uint32_t f, float a, float a5, uint32_t b) {
  need(cm == c.combat && t == c.tgtActor && f == 0x10000 && a == -1.0f && a5 == -1.0f && b == 4);
  val(1, kCombat);
}
MSABI void s_hold(void* a, void* t, float time, const void* loc) {
  need(a == c.actor && loc == c.state + 0x160);
  val(1, kHold), val(1, t == c.tgtActor), val(1, time);
}
MSABI const Quat* s_moverRot(const void* m) { need(m == c.mover), val(1, kMoverRot); return &c.moverRot; }
MSABI void s_macro(void* m, uint32_t bits) { need(m == c.macro), val(1, kMacro), val(1, bits); }
MSABI bool s_interest(const void* a, uint32_t one) {
  need(one == 1);
  val(1, kInterest);
  return a == c.tgtActor && c.interest[0];
}
MSABI float s_tip(const void* s, uint32_t z) { need(s == c.state && z == 0), val(1, kTip); return c.tip; }
MSABI bool s_aligned(const void* m, uint32_t clk) { need(m == c.mgr), val(1, kAligned), val(1, clk); return c.aligned; }
MSABI bool s_guest4(const void* m, uint32_t g, uint32_t four) {
  need(m == c.mgr && four == 4);
  val(1, kGuest4), val(1, g);
  return g == ld<uint32_t>(c.state + 0x130) ? c.guest4[0] : c.guest4[1];
}
MSABI void s_motion(void* m, uint32_t clk, Vec3* disp, Vec3* face, uint64_t z) {
  need(m == c.mgr && z == 0);
  val(1, kMotion), val(1, clk), vec3(1, *face);
  *disp = c.motionDisp;
  *face = c.motionFace;
}
MSABI void s_release(void* m, uint32_t g) { val(1, kRelease), val(1, m == c.mgr), val(1, g); }
MSABI bool s_vertOff(void* v, float* dy) {
  val(1, kVertOff), val(1, v == c.vert), val(1, *dy);
  *dy = c.vertDy;
  return c.vertOff;
}
MSABI const Vec3* s_pos(const void* a) {
  val(1, kPos), val(1, a == c.tgtActor);
  return a == c.tgtActor ? &c.tgtPos : a == c.actor ? &c.actorPos : nullptr;
}
MSABI void s_turn(void* g, Vec3* face, const uint8_t* req) {
  need(g == c.graph);
  val(1, kTurn), vec3(1, *face), put_bytes(1, req, 0x1b);
  *face = c.turnFace;
}
MSABI Vec3* s_gravMove(Vec3* out, const void* a, const Vec3* d, uint8_t one) {
  need(a == c.actor && one == 1);
  val(1, kGravMove), vec3(1, *d);
  *out = c.gravOut;
  return out;
}
MSABI float s_animTime(const void* g, uint32_t z) { need(g == c.graph && z == 0), val(1, kAnimTime); return c.animTime; }
MSABI void* s_rootDelta(const void* g, uint8_t* out, float t0, float t1) {
  need(g == c.graph);
  val(1, kRootDelta), val(1, t0), val(1, t1);
  std::memset(out, 0, 0x20);
  put(out + 0x14, c.rootDelta);
  return out;
}
MSABI void s_trav(const void* a, Vec3* disp, Vec3* face, uint64_t, uint64_t, uint64_t, uint8_t, float k, uint64_t) {
  need(a == c.actor && k == 0.7f);
  val(1, kTrav), vec3(1, *disp), vec3(1, *face);
  *disp = c.travDisp;
  *face = c.travFace;
}
MSABI void s_travPost(const void* a, Vec3* disp) {
  need(a == c.actor);
  val(1, kTravPost), vec3(1, *disp);
  *disp = c.travPost;
}
MSABI bool s_faceLoc(const void* a, const Vec3* p, const Vec3* d, float m1) {
  need(a == c.actor && m1 == -1.0f);
  val(1, kFaceLoc), vec3(1, *p), vec3(1, *d);
  return c.faceOff;
}
MSABI bool s_faceNone(const void* a, float m1, float m2) {
  need(a == c.actor && m1 == -1.0f && m2 == -1.0f);
  val(1, kFaceNone);
  return c.faceOff;
}
MSABI bool s_paused(const void* a) { need(a == c.actor), val(1, kPaused); return c.paused; }
MSABI void s_heroMove(void* s, const Vec3* d, const Vec3* f, uint8_t flag) {
  need(s == c.state);
  val(1, kHeroMove), vec3(1, *d), vec3(1, *f), val(1, flag);
}
MSABI void s_webHold(void* w, uint32_t two, float t) { need(w == c.web && two == 2), val(1, kWebHold), val(1, t); }
MSABI void s_webAgain(void* w) { need(w == c.web), val(1, kWebAgain); }
MSABI void s_webTime(void* w, float t) { need(w == c.web), val(1, kWebTime), val(1, t); }
MSABI void s_webRelease(void* w) { need(w == c.web), val(1, kWebRelease); }
MSABI void s_traj(const void* a, uint8_t* probe, const Vec3* from, const Vec3* vel, float g, float big, float step,
                  uint64_t z, float z2, uint32_t one) {
  need(a == c.actor && probe == c.state + 0x188 && big == 1e30f && step == 0.05f && z == 0 && z2 == 0.0f && one == 1);
  val(1, kTraj), vec3(1, *from), vec3(1, *vel), val(1, g);
  std::memcpy(probe, c.probeFill, 0x2a5);
}
MSABI float s_animRate(const void* g, uint32_t z) { need(g == c.graph && z == 0), val(1, kAnimRate); return c.animRate; }
MSABI Vec3* s_headAdj(const void* h, Vec3* out, const Vec3* pos, const Vec3* heading) {
  need(h == c.headComp && pos == &c.actorPos);
  val(1, kHeadAdj), vec3(1, *heading);
  *out = c.headOut;
  return out;
}
MSABI void s_baseExit(void* s) { need(s == c.state), val(1, kBaseExit); }
MSABI void s_actClear(void* a, uint32_t b) { need(a == c.actor), val(1, kActClear), val(1, b); }
MSABI void s_unlock1(void* a, void* t) { need(a == c.actor), val(1, kUnlock1), val(1, t == c.tgtActor); }
MSABI void s_unlockSynced(void* a, void* t) { need(a == c.actor), val(1, kUnlockSynced), val(1, t == c.tgtActor); }
MSABI void s_unlock(void* a, void* t) { need(a == c.actor), val(1, kUnlock), val(1, t == c.tgtActor); }
MSABI void s_unlockAll(void* a) { need(a == c.actor), val(1, kUnlockAll); }
MSABI void s_meleeCompEnd(void* m) { need(m == c.meleeComp), val(1, kMeleeCompEnd); }
MSABI void s_effect(const void*, uint32_t hash, uint32_t clk, const void*) { val(1, kEffect), val(1, hash), val(1, clk); }
MSABI void s_dodgeCont(void* d) { need(d == c.dodgeMgr), val(1, kDodgeCont); }
MSABI void s_meleeEnd(void* m) { need(m == c.meleeMgr), val(1, kMeleeEnd); }
MSABI void s_combatEnd(void* cm, uint32_t z) { need(cm == c.combat && z == 0), val(1, kCombatEnd); }
MSABI void s_vertReset(void* v) { need(v == c.vert), val(1, kVertReset); }
MSABI void s_releaseComp(uint32_t* h) {
  need(h == reinterpret_cast<uint32_t*>(c.state + 0x458) || h == reinterpret_cast<uint32_t*>(c.state + 0x45c));
  val(1, kReleaseComp), val(1, *h);
  *h = 0;
}
MSABI bool s_evIgnore(const void* ev) { need(ev == c.ev), val(1, kEvIgnore); return c.evIgnored; }
MSABI void s_guestFlags(void* m, uint8_t a, uint8_t b, uint8_t d) { need(m == c.mgr), val(1, kGuestFlags), val(1, a), val(1, b), val(1, d); }
MSABI void s_detach(void* m) { need(m == c.mgr), val(1, kDetach); }
MSABI bool s_userState(void* u, uint32_t b) { need(u == c.user), val(1, kUserState), val(1, b); return c.hasVert; }
MSABI void s_vertAcq(void* v, uint32_t move, uint32_t f, uint32_t self, uint8_t z) {
  need(z == 0);
  val(1, kVertAcq), val(1, v == c.vert), val(1, move), val(1, f), val(1, self);
}
MSABI void s_finisher(void* m, uint32_t clk) { need(m == c.mgr), val(1, kFinisher), val(1, clk); }

// ---- the port's engine over the same objects
struct Port final : MeleeSyncedEngine {
  void InitProcessor() override { val(0, kInit); }
  void StateOnEnter() override { val(0, kOnEnter); }
  bool Entity(Mat4* m, Vec3* scale) override {
    if (!c.hasEntity) return false;
    std::memcpy(m, c.entity, sizeof *m);
    *scale = {ld<float>(c.entity + 0x70), ld<float>(c.entity + 0x74), ld<float>(c.entity + 0x78)};
    return true;
  }
  uint32_t ClockId() override { return val(0, kClock), c.clock; }
  void AddEventHandler(uint32_t handler, uint32_t type, uint32_t flags) override {
    val(0, kHandler), val(0, handler), val(0, ts::Oracle::get().exe.ref<uint64_t>(type)), val(0, flags);
  }
  const WamMove& Move() override {
    val(0, kMove), val(0, ld<uint32_t>(c.state + 0x140));
    need(c.hasMove);
    return *reinterpret_cast<const WamMove*>(c.move);
  }
  const MeleeMoveAnim& Anim() override {
    static MeleeMoveAnim a;
    a.animClass = ld<uint32_t>(c.anim + 0x14);
    a.guestAnim = ld<uint32_t>(c.anim + 0x24);
    return a;
  }
  const MeleeMoveAction& Action() override {
    static MeleeMoveAction a;
    a.f34 = ld<uint32_t>(c.action + 0x34);
    a.synced = c.action[0x1f2];
    a.f2c5 = (c.move[0x1b8] & 4) ? c.move[0x195] : c.action[0x2c5];
    return a;
  }
  uint8_t MoveF1b8() override { return c.move[0x1b8]; }
  const MeleeStateTypeBase* StateTypeBase() override {
    val(0, kHstIsA), val(0, 0x86a46881u);
    if (!c.isBase) return nullptr;
    static MeleeStateTypeBase b;
    b.f28 = c.hst[0x28], b.f29 = c.hst[0x29], b.f2a = c.hst[0x2a], b.f2d = c.hst[0x2d], b.f2e = c.hst[0x2e];
    b.startTime = ld<float>(c.hst + 0x30);
    b.lockMode = ld<int32_t>(c.hst + 0x34);
    return &b;
  }
  const MeleeStateTypeSynced* StateTypeSynced() override {
    val(0, kHstIsA), val(0, 0x4e24ef8eu);
    if (!c.isSynced) return nullptr;
    static MeleeStateTypeSynced t;
    t.f28 = c.hst[0x28];
    t.fa0 = ld<uint32_t>(c.hst + 0xa0), t.fa4 = ld<uint32_t>(c.hst + 0xa4), t.fa8 = ld<uint32_t>(c.hst + 0xa8);
    t.fac = c.hst[0xac], t.fad = c.hst[0xad], t.fae = c.hst[0xae];
    return &t;
  }
  bool TargetEntity(uint32_t* id) override {
    if (!c.hasTgtEntity) return false;
    *id = ld<uint32_t>(c.tgtEntity + 0x64);
    return true;
  }
  bool HasTargetObject() override {
    const uint32_t h = ld<uint32_t>(c.state + 0x13c);
    val(0, kActor), val(0, h);
    return targetActorOf(h) != nullptr;
  }
  void LocationJoint(MeleeTargetLocation& l, uint32_t sub) override {
    val(0, kLocJoint), val(0, sub);
    std::memcpy(&l, c.locJoint, 0x28);
  }
  bool PrevStateIs() override {
    val(0, kPrev);
    if (!c.prev) return false;
    val(0, kPrev);
    val(0, kIsA), val(0, 0xb23f8f0u);
    return c.prevIsA;
  }
  float MoverF6e0() override { return ld<float>(c.mover + 0x6e0); }
  void MoverSetF5c8(float a, float b, float d) override { val(0, kSetF5c8), val(0, a), val(0, b), val(0, d); }
  Vec3 MoverVelocity() override { return val(0, kMoverVel), c.moverVel; }
  void SetMoverFlags(uint32_t bits) override { put<uint32_t>(c.mover + 0x77c, ld<uint32_t>(c.mover + 0x77c) | bits); }
  void ClearMoverFlags(uint32_t keep) override { put<uint32_t>(c.mover + 0x77c, ld<uint32_t>(c.mover + 0x77c) & keep); }
  uint32_t MoverFlags() override { return ld<uint32_t>(c.mover + 0x77c); }
  void SetMoverVyLimit(float vy) override { put(c.mover + 0x718, vy); }
  float MoverVyLimit() override { return ld<float>(c.mover + 0x718); }
  void TargetLock(uint32_t target, bool synced) override {
    val(0, kActor), val(0, target);
    val(0, synced ? kLockSynced : kLock), val(0, uint8_t(targetActorOf(target) != nullptr));
  }
  void ActorFlags(uint32_t bits) override { val(0, kActFlags), val(0, bits); }
  void ActorRange(float v) override { val(0, kActRange), val(0, v); }
  void AnimEnter() override {
    put<uint32_t>(c.graph + 0x74, (ld<uint32_t>(c.graph + 0x74) & ~0x100u) | 4u);
    val(0, kGraphRestart), val(0, ld<uint32_t>(c.graph + 0x74));
  }
  void UserRequest(uint32_t hash) override { val(0, kUserReq), val(0, hash); }
  void UserTarget(uint32_t h, const Vec3& heading, uint32_t move, bool noStance) override {
    val(0, kActor), val(0, h);
    val(0, kUserTarget), val(0, uint8_t(targetActorOf(h) != nullptr)), vec3(0, heading), val(0, move),
        val(0, uint8_t(noStance));
  }
  void SetAnimRate(float rate) override { val(0, kRate), val(0, rate); }
  int32_t AnimRequest(uint32_t cls, float blend) override { return val(0, kAnimReq), val(0, cls), val(0, blend), c.reqRes; }
  void AnimRequestFailed(int32_t res) override { val(0, kReqFail), val(0, res); }
  void AnimStartTime(float v) override { val(0, kRateCap), val(0, v); }
  bool DamageSynced() override { return val(0, kDmgIsA), c.dmgSynced; }
  double TargetF140(uint32_t target) override {
    val(0, kActor), val(0, target);
    if (!targetActorOf(target)) return 0.0;
    val(0, kComp), val(0, 0xb2173d0u), val(0, uint8_t(1));
    if (!c.hasWamTarget) return 0.0;
    return ld<double>(c.wamTarget + 0x140);
  }
  void RemoveManager() override {
    val(0, kComp), val(0, 0xb87e080u), val(0, uint8_t(0));
    if (c.hasMgrComp) val(0, kRemoveComp);
  }
  uint32_t AddManager(const ManagerDesc& d) override {
    for (int32_t i = 0; i < d.guestCount; ++i) val(0, kGuest), val(0, d.guests[i]), val(0, d.guestAnim), val(0, d.subLocation);
    val(0, kResolve), val(0, ld<uint32_t>(c.move + 0xe4));
    need(!c.hasE4);
    val(0, kAddComp), val(0, 0xb87e080u);
    val(0, d.animClass), val(0, d.f20), val(0, d.f24), val(0, d.f28), val(0, d.mode), val(0, d.f30);
    val(0, uint8_t(d.f38Clear ? 0 : 0xab)), val(0, d.f48);
    val(0, kMgrAction), val(0, d.actionF34);
    const bool syn = c.isSynced;
    val(0, kUserComp), val(0, uint8_t(syn)), val(0, syn ? ld<uint32_t>(c.hst + 0xd0) : 0u);
    val(0, kClock);
    val(0, kMgrStart), val(0, c.clock);
    return ld<uint32_t>(c.mgr + 0x1c);
  }
  uint32_t AnchorModifierType() override {
    if (!c.isSynced || !c.hst[0xaf] || !ld<uint64_t>(c.hst + 0xb8)) return 0;
    const uint32_t t = c.anchorType;
    return t == 0x7c955b43 || t == 0xdfd5e633 ? t : 0;
  }
  uint32_t AddAnchorModifier(uint32_t) override { std::abort(); }
  bool HasCharacter() override { return ld<uint64_t>(c.cache + 0x78) != 0; }
  bool CharacterKind4() override {
    if (!HasCharacter()) return false;
    val(0, kKind);
    return c.kind == 4;
  }
  void Kind4Tag() override {
    val(0, kInst), val(0, ld<uint32_t>(c.state + 0x150));
    if (c.hasInst) val(0, kInstTag), val(0, 0x6341694u), val(0, uint8_t(1));
  }
  void ConfigBegin() override { val(0, kHandleGet), val(0, kRegistry), val(0, kCfgBegin); }
  void FillWindow(TransitionWindow& w) override {
    val(0, kHandleGet), val(0, kRegistry), val(0, kFill);
    w = c.window;
  }
  float ConfigFloat(uint32_t key) override { return val(0, kCfgFloat), val(0, key), cfgOf(key); }
  bool MeleeStart(uint32_t move, uint32_t flags) override {
    return val(0, kMeleeStart), val(0, move), val(0, flags), c.meleeStart;
  }
  void DodgeStart(uint32_t target, const Vec3& heading) override { val(0, kDodgeStart), val(0, target), vec3(0, heading); }
  Vec3 LocationPos(const MeleeTargetLocation&) override { return val(0, kLocPos), c.locPos; }
  Vec3 ActorPosition() override { return val(0, kActorPos), c.actorPos; }
  void SetTargetDistance(float d) override { put(c.user + 0x108, d); }
  void CombatTarget() override { val(0, kCombat); }
  void TargetHold(float t) override {
    const uint32_t h = ld<uint32_t>(c.state + 0x13c);
    val(0, kActor), val(0, h);
    val(0, kHold), val(0, uint8_t(targetActorOf(h) != nullptr)), val(0, t);
  }
  Quat MoverRotation() override { return val(0, kMoverRot), c.moverRot; }
  void MacroSet(uint32_t bits) override { val(0, kMacro), val(0, bits); }
  bool TargetInterest(uint32_t target) override {
    val(0, kActor), val(0, target);
    if (!targetActorOf(target)) return false;
    val(0, kInterest);
    return c.interest[0];
  }
  float TimeInPhase() override { return val(0, kTip), c.tip; }
  bool Manager() override {
    val(0, kResolve), val(0, ld<uint32_t>(c.state + 0x458));
    return ld<uint32_t>(c.state + 0x458) == c.mgrHandle && c.mgrResolves;
  }
  void ManagerMotion(Vec3* disp, Vec3* face) override {
    val(0, kClock);
    val(0, kMotion), val(0, c.clock), vec3(0, *face);
    *disp = c.motionDisp;
    *face = c.motionFace;
  }
  bool ManagerAligned() override { return val(0, kClock), val(0, kAligned), val(0, c.clock), c.aligned; }
  bool ManagerGuest4(uint32_t g) override {
    val(0, kGuest4), val(0, g);
    return g == ld<uint32_t>(c.state + 0x130) ? c.guest4[0] : c.guest4[1];
  }
  void ManagerRelease(uint32_t g) override {
    val(0, kRelease), val(0, ld<uint32_t>(c.state + 0x458) == c.mgrHandle && c.mgrResolves), val(0, g);
  }
  void ManagerGuestFlags(bool b0, bool b1, bool b2) override {
    val(0, kGuestFlags), val(0, uint8_t(b0)), val(0, uint8_t(b1)), val(0, uint8_t(b2));
  }
  void ManagerDetach() override { val(0, kDetach); }
  bool VerticalOffset(float* dy) override {
    val(0, kVertOff), val(0, ld<uint64_t>(c.cache + 0x228) == uint64_t(c.vert)), val(0, *dy);
    *dy = c.vertDy;
    return c.vertOff;
  }
  void VerticalAcquire(uint32_t move, uint32_t f, uint32_t self) override {
    val(0, kVertAcq), val(0, ld<uint64_t>(c.cache + 0x228) == uint64_t(c.vert)), val(0, move), val(0, f), val(0, self);
  }
  void VerticalReset() override {
    if (ld<uint64_t>(c.cache + 0x228)) val(0, kVertReset);
  }
  bool UserState(uint32_t bits) override { return val(0, kUserState), val(0, bits), c.hasVert; }
  float MoverF6dc() override { return ld<float>(c.mover + 0x6dc); }
  // 0x378800 runs twice on the target (MSM2 drops the second answer).
  Vec3 TargetPos() override { return val(0, kPos), val(0, uint8_t(1)), val(0, kPos), val(0, uint8_t(1)), c.tgtPos; }
  void GraphRoot(Quat* rot, Vec3* mv) override {
    *rot = ld<Quat>(c.graph + 0x53c);
    *mv = ld<Vec3>(c.graph + 0x54c);
  }
  void AnimTurn(const Vec3& dir, bool ahead, Vec3* face) override {
    uint8_t req[0x1b] = {};
    put(req, dir);
    put<float>(req + 0xc, 100000.0f);
    put<float>(req + 0x10, 0.0f);
    put<float>(req + 0x14, 1e30f);
    req[0x18] = ahead, req[0x19] = 1, req[0x1a] = 1;
    val(0, kTurn), vec3(0, *face), put_bytes(0, req, 0x1b);
    *face = c.turnFace;
  }
  Vec3 GravityMove(const Vec3& d) override { return val(0, kGravMove), vec3(0, d), c.gravOut; }
  float AnimTime() override { return val(0, kAnimTime), c.animTime; }
  Vec3 AnimRootDelta(float t0, float t1) override { return val(0, kRootDelta), val(0, t0), val(0, t1), c.rootDelta; }
  void TraversalAdjust(Vec3* disp, Vec3* face) override {
    val(0, kTrav), vec3(0, *disp), vec3(0, *face);
    *disp = c.travDisp;
    *face = c.travFace;
  }
  void TraversalPost(Vec3* disp) override {
    val(0, kTravPost), vec3(0, *disp);
    *disp = c.travPost;
  }
  bool FaceTarget(const Vec3* p, Vec3* d) override {
    if (p) {
      val(0, kFaceLoc), vec3(0, *p), vec3(0, *d);
    } else {
      val(0, kFaceNone);
    }
    return c.faceOff;
  }
  bool Paused() override { return val(0, kPaused), c.paused; }
  void HeroMove(const Vec3& d, const Vec3& f, bool flag) override {
    val(0, kHeroMove), vec3(0, d), vec3(0, f), val(0, uint8_t(flag));
  }
  void BaseVf42() override { c.state[0x455] |= 0x80; }
  void MoverF6f4Zero() override { put<float>(c.mover + 0x6f4, 0.0f); }
  void ManagerFinisher() override { val(0, kClock), val(0, kFinisher), val(0, c.clock); }
  float RateWindowHold() override {
    val(0, kComp), val(0, 0xad68900u), val(0, uint8_t(0));
    if (!c.hasRateWin) return 1.0f;
    c.rateWin[0x158] = 1;
    return ld<float>(c.rateWin + 0x154);
  }
  void RateWindowRelease() override {
    val(0, kComp), val(0, 0xad68900u), val(0, uint8_t(0));
    if (c.hasRateWin) c.rateWin[0x158] = 0;
  }
  void Cache98F6c() override {
    if (ld<uint64_t>(c.cache + 0x98)) put<uint32_t>(c.obj98 + 0x6c, 0x63e3d5e8u);
  }
  bool WebComp() override { return c.hasWeb; }
  void WebHold(float t) override { val(0, kWebHold), val(0, t); }
  void WebHoldAgain() override { val(0, kWebAgain); }
  void WebHoldTime(float t) override { val(0, kWebTime), val(0, t); }
  void WebRelease() override { val(0, kWebRelease); }
  void Trajectory(MeleeBase& s) override {
    val(0, kPos), val(0, uint8_t(0));
    const Vec3 from{c.actorPos.x, float(sf(0.05f) + sf(c.actorPos.y)), c.actorPos.z};
    Vec3 v = (val(0, kMoverVel), c.moverVel);
    if (!(ld<uint32_t>(c.mover + 0x77c) & 0x20)) v.y = ld<float>(c.mover + 0x718);
    const float g = -std::fabs(ld<float>(c.mover + 0x61c));
    val(0, kTraj), vec3(0, from), vec3(0, v), val(0, g);
    std::memcpy(reinterpret_cast<uint8_t*>(&s) + 0x188, c.probeFill, 0x2a5);
  }
  float AnimRate() override { return val(0, kAnimRate), c.animRate; }
  Vec3 HeadingAdjust(const Vec3& h) override { return val(0, kActorPos), val(0, kHeadAdj), vec3(0, h), c.headOut; }
  void BaseExit() override { val(0, kBaseExit); }
  void ActorClear(uint32_t bits) override { val(0, kActClear), val(0, bits); }
  void TargetUnlock(uint32_t target, bool synced) override {
    val(0, kActor), val(0, target);
    val(0, kUnlock1), val(0, uint8_t(targetActorOf(target) != nullptr));
    val(0, kActor), val(0, target);
    val(0, synced ? kUnlockSynced : kUnlock), val(0, uint8_t(targetActorOf(target) != nullptr));
  }
  void ActorUnlockAll() override { val(0, kUnlockAll); }
  void MeleeCompEnd() override { val(0, kMeleeCompEnd); }
  void ExitEffect() override { val(0, kClock), val(0, kEffect), val(0, 0x791ccfa8u), val(0, c.clock); }
  void ExitAnim(bool rate1) override {
    put<uint32_t>(c.graph + 0x74, ld<uint32_t>(c.graph + 0x74) | 0x104u);
    val(0, kGraphRestart), val(0, ld<uint32_t>(c.graph + 0x74));
    if (rate1) val(0, kRate), val(0, 1.0f);
  }
  void DodgeContinue() override { val(0, kDodgeCont); }
  void MeleeEnd() override { val(0, kMeleeEnd); }
  void CombatTargetEnd() override { val(0, kCombatEnd); }
  void ReleaseComp(uint32_t* h) override {
    val(0, kReleaseComp), val(0, *h);
    *h = 0;
  }
};

// HeroStateMeleeIntoCollision over the same objects: the base's calls are Port's.
struct IntoPort final : MeleeIntoCollisionOnBase {
  Port& b;
  IntoPort(Port& base, const MeleeSyncedGlobals& g) : MeleeIntoCollisionOnBase(c.state, base, g), b(base) {}
  bool Entity(uint32_t handle, const uint8_t** t) override {
    val(0, kActor), val(0, handle);
    *t = c.groundHasMat ? reinterpret_cast<const uint8_t*>(c.groundMat) : nullptr;
    return c.hasGround;
  }
  void UserPlace(const uint8_t place[0x28]) override { val(0, kPlace), put_bytes(0, place, 0x28); }
  bool ExactClass() override { return true; }  // vf9 0x124c240 runs in the exe
  void WallThrashHelper() override { val(0, kThrash); }
  void RemoveManager() override { b.RemoveManager(), b.Move(); }  // vf25 takes the move (0xfbe2c0) right after
  uint64_t Target() override {
    const uint32_t h = ld<uint32_t>(c.state + 0x13c);
    val(0, kActor), val(0, h);
    return uint64_t(targetActorOf(h));
  }
  Vec3 TargetPosition(uint64_t) override { return val(0, kPos), val(0, uint8_t(1)), c.tgtPos; }
  Vec3 HeroPosition() override { return val(0, kActorPos), c.actorPos; }
  bool ClipTravel(float* v) override {
    val(0, kClipId), val(0, ld<uint32_t>(c.state + 0x150));
    val(0, kIcClip);
    if (!c.hasIcClip) return false;
    val(0, kSample), val(0, 0.0f), val(0, ld<float>(c.icClip + 0x400));
    *v = c.travel;
    return true;
  }
  bool DamageSynced() override { return b.DamageSynced(); }
  uint32_t AddManager(uint32_t mode, bool hasTarget, const Mat4& anchor) override {
    val(0, kGuest), val(0, ld<uint32_t>(c.state + 0x13c)), val(0, ld<uint32_t>(c.anim + 0x24)), val(0, ld<uint32_t>(c.state + 0x158));
    val(0, kAddComp), val(0, 0xb87e080u);
    val(0, ld<uint32_t>(c.anim + 0x14)), val(0, 1u), val(0, 4u), val(0, 0u), val(0, mode), val(0, uint8_t(hasTarget));
    val(0, uint8_t(0xab)), val(0, 3u);
    val(0, kMgrAction), val(0, ld<uint32_t>(c.action + 0x34));
    val(0, kUserComp), val(0, uint8_t(0)), val(0, 0u);
    put(c.mgr + 0xc08, anchor);
    val(0, kClock);
    val(0, kMgrStart), val(0, c.clock);
    return ld<uint32_t>(c.mgr + 0x1c);
  }
  uint8_t* ManagerAnchor() override { return b.Manager() ? c.mgr + 0xc08 : nullptr; }
  bool ManagerMotion(Vec3* disp, Vec3* face) override {
    if (!b.Manager()) return false;
    b.ManagerMotion(disp, face);
    return true;
  }
  const uint8_t* ActorTransform() override { return c.hasEntity ? c.entity : nullptr; }
  void GraphRoot(Quat* rot, Vec3* mv) override { b.GraphRoot(rot, mv); }
  void BaseVf20() override { std::abort(); }
  void ReleaseManager() override { b.ReleaseComp(reinterpret_cast<uint32_t*>(c.state + 0x458)); }
  void ManagerRelease(uint32_t target) override { val(0, kRelease), val(0, true), val(0, target); }
  bool Manager() override { return b.Manager(); }
};

constexpr uint32_t kVtableSynced = 0x54499f0, kVtableInto = 0x5449758;

// One random state and world.
void randomize(Rng& r) {
  for (size_t i = 0; i < sizeof c.state; i += 4) put<uint32_t>(c.state + i, uint32_t(r.next()));
  put64(c.state, (void*)(img() + (g_into ? kVtableInto : kVtableSynced)));
  put64(c.state + 0x10, c.actor);
  put64(c.state + 0x48, c.mods);
  put64(c.state + 0xf0, c.cache);
  const uint32_t targetA = uint32_t(r.next()) | 1, targetB = uint32_t(r.next()) | 1;
  put<uint32_t>(c.state + 0x130, targetA);
  put<uint32_t>(c.state + 0x134, targetB);
  put<int32_t>(c.state + 0x138, int32_t(r.next() % 3));
  put<uint32_t>(c.state + 0x13c, r.chance(80) ? targetA : 0);
  const bool sane = r.chance(85);
  if (sane) {
    for (size_t o = 0x430; o < 0x454; o += 4) put<float>(c.state + o, r.chance(30) ? -1.0f : pick(r, 0, 2));
    put(c.state + 0x144, vec(r, 1));
  }
  c.mgrHandle = r.chance(85) ? ld<uint32_t>(c.state + 0x458) : uint32_t(r.next());
  put<uint32_t>(c.mgr + 0x1c, c.mgrHandle);
  // The world.
  c.hasEntity = r.chance(95);
  for (size_t i = 0; i < 0x40; i += 4) put<float>(c.entity + i, pick(r, -1, 1));
  c.entityScale = {r.chance(90) ? 1.0f : pick(r, 0, 2), r.chance(90) ? 1.0f : pick(r, 0, 2), r.chance(90) ? 1.0f : pick(r, 0, 2)};
  put(c.entity + 0x70, c.entityScale);
  put64(c.actor, c.hasEntity ? c.entity : nullptr);
  put64(c.tgtActor, c.tgtEntity);
  c.hasTgtEntity = r.chance(90);
  put64(c.tgtActor, c.hasTgtEntity ? c.tgtEntity : nullptr);
  put<uint32_t>(c.tgtEntity + 0x64, uint32_t(r.next()));
  put<uint16_t>(c.actor + 0x88, r.chance(50) ? 0 : 3);
  put<uint16_t>(c.tgtActor + 0x88, r.chance(50) ? 0 : 3);
  c.hasMove = true;
  c.hasTarget = r.chance(85);
  for (size_t i = 0; i < sizeof c.move; i += 4) put<uint32_t>(c.move + i, uint32_t(r.next()));
  put64(c.move + 0x90, c.action);
  put64(c.move + 0x98, c.anim);
  put<int32_t>(c.move + 0x68, int32_t(r.next() % 4));
  put<uint32_t>(c.move + 0x60, targetA);
  put<uint32_t>(c.move + 0x64, targetB);
  put<int32_t>(c.move + 0xac, r.chance(20) ? 5 : int32_t(r.next() % 8));
  put<uint32_t>(c.move + 0xd0, r.chance(50) ? uint32_t(r.next()) : uint32_t(r.next()) & 0x200001);
  c.move[0x1b8] = r.chance(80) ? 0 : uint8_t(r.next());
  put64(c.move + 0x138 + 0x28, c.dmg);
  c.hasE4 = false;
  for (size_t i = 0; i < sizeof c.action; i += 4) put<uint32_t>(c.action + i, uint32_t(r.next()));
  c.action[0x1f2] = r.chance(50) ? 0 : 1;
  c.action[0x2c5] = r.chance(80) ? 0 : 1;
  put64(c.action + 0x258, c.hst);
  put64(c.action + 0x268 + 0x28, c.dmg);
  for (size_t i = 0; i < sizeof c.anim; i += 4) put<uint32_t>(c.anim + i, uint32_t(r.next()));
  for (size_t i = 0x10; i < sizeof c.hst; i += 4) put<uint32_t>(c.hst + i, uint32_t(r.next()));
  put64(c.hst, c.hstVt);
  for (int b : {0x28, 0x29, 0x2a, 0x2d, 0x2e, 0xac, 0xad, 0xae, 0xaf}) c.hst[b] = r.chance(50) ? 0 : 1;
  put<float>(c.hst + 0x30, pick(r, -1, 2));
  put<int32_t>(c.hst + 0x34, int32_t(r.next() % 5));
  put<uint32_t>(c.hst + 0xa0, r.chance(50) ? 0 : uint32_t(r.next()));
  put<uint32_t>(c.hst + 0xa8, r.chance(50) ? 0 : uint32_t(r.next() % 4));
  put64(c.hst + 0xb8, nullptr);  // no anchor modifier object (AddAnchorModifier has its own test)
  put<uint32_t>(c.hst + 0xd0, uint32_t(r.next() % 4));
  put64(c.dmg, c.dmgVt);
  c.isBase = r.chance(90), c.isSynced = r.chance(85), c.dmgSynced = r.chance(50);
  c.prev = r.chance(30), c.prevIsA = r.chance(50);
  c.hasMgrComp = r.chance(30), c.hasRateWin = r.chance(50), c.hasWamTarget = r.chance(80);
  c.mgrResolves = r.chance(90), c.aligned = r.chance(50), c.guest4[0] = r.chance(50), c.guest4[1] = r.chance(50);
  c.vertOff = r.chance(50), c.interest[0] = r.chance(10), c.faceOff = r.chance(30), c.paused = r.chance(5);
  c.hasCharacter = r.chance(50), c.hasInst = r.chance(80), c.hasWeb = r.chance(40), c.hasVert = r.chance(50);
  c.meleeStart = r.chance(80), c.evIgnored = r.chance(20);
  c.reqRes = r.chance(90) ? int32_t(r.next() % 100 + 1) : int32_t(r.next() % 3) - 2;
  c.clock = uint32_t(r.next());
  c.kind = uint32_t(r.next() % 6);
  c.tip = pick(r, 0, 2), c.animTime = pick(r, 0, 2), c.animRate = pick(r, 0, 2), c.vertDy = pick(r, -1, 1);
  c.moverVel = vec(r, 10), c.actorPos = vec(r, 100), c.tgtPos = vec(r, 100), c.locPos = vec(r, 100);
  c.motionDisp = vec(r, 0.3f), c.motionFace = vec(r, 1), c.turnFace = vec(r, 1), c.gravOut = vec(r, 0.3f);
  c.rootDelta = vec(r, 0.3f), c.travDisp = vec(r, 0.3f), c.travFace = vec(r, 1), c.travPost = vec(r, 0.3f);
  c.headOut = vec(r, 1);
  c.moverRot = {pick(r, -1, 1), pick(r, -1, 1), pick(r, -1, 1), pick(r, -1, 1)};
  for (auto& s : c.window.start) s = r.chance(20) ? -1.0f : pick(r, 0, 2);
  c.window.end = pick(r, 0, 2), c.window.lockFrom = pick(r, 0, 2), c.window.lockTo = pick(r, 0, 2);
  c.window.combo = pick(r, 0, 2), c.window.mask = uint32_t(r.next());
  for (auto& f : c.cfg) f = r.chance(40) ? -1.0f : pick(r, 0, 2);
  for (auto& b : c.probeFill) b = uint8_t(r.next());
  if (r.chance(80)) c.probeFill[0x2a4] = r.chance(50) ? 0 : 1;
  put<float>(c.probeFill + 0x29c, pick(r, 0, 2));
  put<double>(c.wamTarget + 0x140, r.chance(50) ? 0.0 : double(pick(r, -2, 10)));
  for (auto& b : c.locJoint) b = uint8_t(r.next());
  for (size_t i = 0; i < sizeof c.mover; i += 4) put<uint32_t>(c.mover + i, uint32_t(r.next()));
  put64(c.mover, c.moverVt);
  put<float>(c.mover + 0x6dc, pick(r, -2, 2));
  put<float>(c.mover + 0x6e0, pick(r, -1, 2));
  put<float>(c.mover + 0x718, pick(r, -10, 10));
  put<float>(c.mover + 0x61c, pick(r, -30, 30));
  for (size_t i = 0; i < sizeof c.graph; i += 4) put<uint32_t>(c.graph + i, uint32_t(r.next()));
  for (size_t o = 0x53c; o < 0x558; o += 4) put<float>(c.graph + o, pick(r, -1, 1));
  put<float>(c.rateWin + 0x154, pick(r, 0, 2));
  c.rateWin[0x158] = 0x55;
  std::memset(c.obj98, 0, sizeof c.obj98);
  put<float>(c.user + 0x108, -7.0f);
  c.ev[0x138] = r.chance(50) ? 0 : 1;
  put64(c.cache + 0x78, c.hasCharacter ? c.character : nullptr);
  put64(c.cache + 0x98, r.chance(80) ? c.obj98 : nullptr);
  put64(c.cache + 0x228, r.chance(80) ? c.vert : nullptr);
  put64(c.cache + 0x310, c.hasWeb ? c.web : nullptr);
  if (!g_into) return;
  // HeroStateMeleeIntoCollision's own words and objects.
  c.state[0x25] = 1;  // an active state: the base's batch 2 0x1248cd0 runs vf35
  put<float>(c.state + 0x18, r.chance(80) ? 1.0f : pick(r, 0, 2));
  for (size_t i = 0; i < sizeof c.mgr; i += 4) put<uint32_t>(c.mgr + i, uint32_t(r.next()));
  put<uint32_t>(c.mgr + 0x1c, c.mgrHandle);
  auto affine = [&](uint8_t* at) {
    for (int k = 0; k < 16; ++k) put<float>(at + 4 * k, k % 4 == 3 ? (k == 15 ? 1.0f : 0.0f) : k % 5 == 0 ? r.uni(0.5f, 1.5f) : k < 12 ? r.uni(-0.4f, 0.4f) : r.uni(-20, 20));
  };
  affine(c.mgr + 0xc08), affine(reinterpret_cast<uint8_t*>(c.groundMat));
  if (r.chance(50)) affine(c.state + 0x490);
  else
    for (int k = 0; k < 16; ++k) put<float>(c.state + 0x490 + 4 * k, k % 5 == 0 ? 1.0f : 0.0f);
  for (size_t o : {0x468, 0x46c, 0x470, 0x4d0, 0x4d4, 0x4d8}) put<float>(c.state + o, pick(r, -30, 30));
  for (size_t o = 0x474; o < 0x48c; o += 4) put<float>(c.state + o, pick(r, -1, 1));
  for (size_t o = 0x4dc; o < 0x4f4; o += 4) put<float>(c.state + o, pick(r, -1, 1));
  if (r.chance(90)) c.tgtPos = {c.actorPos.x + r.uni(-2.5f, 2.5f), c.actorPos.y + r.uni(-0.5f, 0.5f), c.actorPos.z + r.uni(-2.5f, 2.5f)};
  c.hasGround = r.chance(45), c.groundHasMat = r.chance(85), c.hasIcClip = r.chance(85);
  put64(c.groundObj, c.groundHasMat ? c.groundMat : nullptr);
  put<float>(c.icClip + 0x400, r.uni(0.1f, 3.0f));
  c.travel = r.chance(10) ? 0.0f : pick(r, -2, 2);
}

void setup() {
  ts::Oracle& o = ts::Oracle::get();
  const std::pair<uint32_t, const void*> patches[] = {
      {0x119deb0, (const void*)&s_init},       {0x3673ab0, (const void*)&s_onEnter},   {0x29b9ef0, (const void*)&s_handler},
      {0xfbe2c0, (const void*)&s_move},        {0x28a8970, (const void*)&s_actor},     {0x2afa600, (const void*)&s_locJoint},
      {0x3674330, (const void*)&s_prev},       {0x29ba530, (const void*)&s_isA},       {0x3514e50, (const void*)&s_setF5c8},
      {0x351fa10, (const void*)&s_lockSynced}, {0x351f9a0, (const void*)&s_lock},      {0x35206b0, (const void*)&s_actFlags},
      {0x3520520, (const void*)&s_actRange},   {0x28cb150, (const void*)&s_graphRestart}, {0xfbb0a0, (const void*)&s_userReq},
      {0xfbb590, (const void*)&s_userTarget},  {0x28ce590, (const void*)&s_rate},      {0x28c7080, (const void*)&s_animReq},
      {0x3098730, (const void*)&s_relArray},   {0x28b5460, (const void*)&s_err},       {0x3c6900, (const void*)&s_log},
      {0x28ce660, (const void*)&s_startTime},    {0x29bd860, (const void*)&s_compB},     {0x29bea20, (const void*)&s_compA},
      {0x29ba570, (const void*)&s_removeComp}, {0x1c6c910, (const void*)&s_priusCtor}, {0x1c6c9e0, (const void*)&s_priusInit},
      {0x1c6c9d0, (const void*)&s_priusNop},   {0x1c6c950, (const void*)&s_priusNop},  {0x369cf80, (const void*)&s_guest},
      {0x29bd7b0, (const void*)&s_resolve},    {0x29ba730, (const void*)&s_clock},     {0x28a42c0, (const void*)&s_addComp},
      {0x16ed1a0, (const void*)&s_mgrAction},  {0xfb9900, (const void*)&s_userComp},   {0x369cc80, (const void*)&s_mgrStart},
      {0x369f160, (const void*)&s_anchorEntry}, {0x36a0940, (const void*)&s_anchorHandle}, {0x1069280, (const void*)&s_kind},
      {0x28cc1a0, (const void*)&s_inst},       {0x28daca0, (const void*)&s_instTag},   {0x28d2480, (const void*)&s_handleGet},
      {0x28b6720, (const void*)&s_registry},   {0x3256630, (const void*)&s_cfgBegin},  {0x1456490, (const void*)&s_fill},
      {0x3256e90, (const void*)&s_cfgFloat},   {0x10b87a0, (const void*)&s_meleeStart}, {0x1088d40, (const void*)&s_dodgeStart},
      {0x2afa310, (const void*)&s_locPos},     {0x29ba760, (const void*)&s_actorPos},  {0xf272a0, (const void*)&s_combat},
      {0x1248fc0, (const void*)&s_hold},       {0x35137d0, (const void*)&s_moverRot},  {0xf19de0, (const void*)&s_interest},
      {0x3673d20, (const void*)&s_tip},        {0x36a1040, (const void*)&s_aligned},   {0x36a0db0, (const void*)&s_guest4},
      {0x369f210, (const void*)&s_motion},     {0x36a10e0, (const void*)&s_release},   {0x1053150, (const void*)&s_vertOff},
      {0x378800, (const void*)&s_pos},         {0x28c8f30, (const void*)&s_turn},      {0x145a970, (const void*)&s_gravMove},
      {0x28cc750, (const void*)&s_animTime},   {0x28cbd60, (const void*)&s_rootDelta}, {0xf31e30, (const void*)&s_trav},
      {0xf0cb50, (const void*)&s_travPost},    {0x1458a50, (const void*)&s_faceLoc},   {0x1458ce0, (const void*)&s_faceNone},
      {0x342a180, (const void*)&s_paused},     {0x119e880, (const void*)&s_heroMove},  {0xf194a0, (const void*)&s_webHold},
      {0xf19850, (const void*)&s_webAgain},    {0xf19870, (const void*)&s_webTime},    {0xf19960, (const void*)&s_webRelease},
      {0x1455380, (const void*)&s_traj},       {0x28cc700, (const void*)&s_animRate},  {0x3533ae0, (const void*)&s_headAdj},
      {0x3674a80, (const void*)&s_baseExit},   {0x351fc80, (const void*)&s_actClear},  {0x3520190, (const void*)&s_unlock1},
      {0x35200c0, (const void*)&s_unlockSynced}, {0x3520050, (const void*)&s_unlock}, {0x351fd90, (const void*)&s_unlockAll},
      {0x10ba7e0, (const void*)&s_meleeCompEnd}, {0x2a3eea0, (const void*)&s_effect}, {0x1089220, (const void*)&s_dodgeCont},
      {0x10b81f0, (const void*)&s_meleeEnd},   {0xf26f10, (const void*)&s_combatEnd},  {0x10537b0, (const void*)&s_vertReset},
      {0x29bd730, (const void*)&s_releaseComp}, {0x32582c0, (const void*)&s_evIgnore}, {0x16ed4f0, (const void*)&s_guestFlags},
      {0x16ed1b0, (const void*)&s_detach},     {0xfb94e0, (const void*)&s_userState},  {0x10533b0, (const void*)&s_vertAcq},
      {0x369e170, (const void*)&s_finisher},    {0xfbbbc0, (const void*)&s_place},      {0xfc2a60, (const void*)&s_thrash},
      {0x28ce180, (const void*)&s_clipId},     {0x28d79e0, (const void*)&s_sample},
  };
  for (auto [r, fn] : patches) o.exe.patch_jump(r, fn);
  o.exe.set_import("vcruntime140.dll!memset", reinterpret_cast<void*>(o.ucrt.export_va("memset")));
  c.hstVt[0x40 / 8] = (const void*)&s_hstIsA;
  c.dmgVt[0x40 / 8] = (const void*)&s_dmgIsA;
  c.moverVt[0x80 / 8] = (const void*)&s_moverVel;
  c.macroVt[0x50 / 8] = (const void*)&s_macro;
  put64(c.macro, c.macroVt);
  put64(c.cache + 0x50, c.graph);
  put64(c.cache + 0xa8, c.macro);
  put64(c.cache + 0xf0, c.meleeComp);
  put64(c.cache + 0xf8, c.mover);
  put64(c.cache + 0x100, c.headComp);
  put64(c.cache + 0x168, c.dodgeMgr);
  put64(c.cache + 0x178, c.meleeMgr);
  put64(c.cache + 0x1a8, c.combat);
  put64(c.cache + 0x1f0, c.user);
}

struct Snap {
  std::vector<uint8_t> state, mover, graph, user, rateWin, obj98, mgr;
  void take() {
    mgr.assign(c.mgr, c.mgr + sizeof c.mgr);
    state.assign(c.state, c.state + sizeof c.state);
    mover.assign(c.mover, c.mover + sizeof c.mover);
    graph.assign(c.graph, c.graph + sizeof c.graph);
    user.assign(c.user, c.user + sizeof c.user);
    rateWin.assign(c.rateWin, c.rateWin + sizeof c.rateWin);
    obj98.assign(c.obj98, c.obj98 + sizeof c.obj98);
  }
  void restore() const {
    std::memcpy(c.mgr, mgr.data(), mgr.size());
    std::memcpy(c.state, state.data(), state.size());
    std::memcpy(c.mover, mover.data(), mover.size());
    std::memcpy(c.graph, graph.data(), graph.size());
    std::memcpy(c.user, user.data(), user.size());
    std::memcpy(c.rateWin, rateWin.data(), rateWin.size());
    std::memcpy(c.obj98, obj98.data(), obj98.size());
  }
};

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 200000;
  g_into = argc > 4 && std::string_view(argv[4]) == "into";
  ts::Checker k{g_into ? "state_melee_synced_oracle (HeroStateMeleeIntoCollision)" : "state_melee_synced_oracle"};
  Rng r(11);
  setup();
  // .data 0xa019980 is the identity Mat4 at run time (a static initializer completes it; the file has row 0 only).
  {
    float* id = &o.exe.ref<float>(0xa019980);
    for (int i = 0; i < 16; ++i) id[i] = (i % 5 == 0) ? 1.0f : 0.0f;
  }
  MeleeSyncedGlobals g{};
  for (int i = 0; i < 3; ++i) g.moverF5c8[i] = o.exe.ref<float>(0x99e8000 + 4 * i);
  std::memcpy(&g.localFrame, &o.exe.ref<uint8_t>(0xa019980), sizeof g.localFrame);

  using Fn1 = MSABI void (*)(void*);
  using Fn2 = MSABI void (*)(void*, const void*);
  using FnF = MSABI void (*)(void*, float);
  using FnU = MSABI void (*)(void*, uint32_t);
  Port port;
  IntoPort into(port, g);
  if (g_into) {
    // The ClassInfos' words 0x29ba030 reads (the registration functions write them at start-up): IntoCollision's parent, the base's batch 2.
    o.exe.ref<uint64_t>(0xb23b2c0 + 0x80) = img() + 0xb23b0c0;
    o.exe.ref<uint64_t>(0xb23b0c0 + 0x10) = img() + 0x1248cd0;
  }
  uint8_t data[0x68];
  const char* intoNames[] = {"vf10 0x124c270", "vf11 0x124c280", "batch A 0x1249490", "batch B 0x12497f0", "update 0x124d8e0",
                             "vf13 0x124c480", "vf40 0x1248940", "vf41 0x12489d0", "vf42 0x124cfb0", "vf29 0x1248060"};
  const char* syncedNames[] = {"vf10 0x1252b60", "vf11 0x1252bb0", "batch A 0x1249490", "batch B 0x12497f0",
                         "batch C 0x1249910", "vf13 0x1252c50", "vf40 0x1253c50", "vf41 0x1253d40", "vf43 0x1253bd0",
                         "0x1254090"};
  const char* const* names = g_into ? intoNames : syncedNames;
  int counts[10] = {};
  for (int i = 0; i < n; ++i) {
    randomize(r);
    const int which = int(r.next() % 10);
    for (auto& b : data) b = uint8_t(r.next());
    if (r.chance(25)) std::memset(data + 0x3b, 0, 4);  // MeleeData stance 0: vf24 without 0xfbb0a0, noStance set
    const uint32_t f43 = uint32_t(r.next());
    float dt = pick(r, 0, 0.05f);
    Snap s0;
    s0.take();
    for (auto& l : c.log) l.clear();
    auto* st = c.state;
    if (g_into) switch (which) {
      case 0: o.fn<Fn1>(0x124c270)(st); break;
      case 1: o.fn<Fn2>(0x124c280)(st, data); break;
      case 2: o.fn<FnF>(0x1249490)(st, dt); break;
      case 3: o.fn<FnF>(0x12497f0)(st, dt); break;
      case 4: o.fn<FnF>(0x124d8e0)(st, dt); break;
      case 5: o.fn<Fn1>(0x124c480)(st); break;
      case 6: o.fn<Fn2>(0x1248940)(st, c.ev); break;
      case 7: o.fn<Fn2>(0x12489d0)(st, c.ev); break;
      case 8: o.fn<Fn1>(0x124cfb0)(st); break;
      case 9: o.fn<Fn1>(0x1248060)(st); break;
    }
    else switch (which) {
      case 0: o.fn<Fn1>(0x1252b60)(st); break;
      case 1: o.fn<Fn2>(0x1252bb0)(st, data); break;
      case 2: o.fn<FnF>(0x1249490)(st, dt); break;
      case 3: o.fn<FnF>(0x12497f0)(st, dt); break;
      case 4: o.fn<Fn1>(0x1249910)(st); break;
      case 5: o.fn<Fn1>(0x1252c50)(st); break;
      case 6: o.fn<Fn2>(0x1253c50)(st, c.ev); break;
      case 7: o.fn<Fn2>(0x1253d40)(st, c.ev); break;
      case 8: o.fn<FnU>(0x1253bd0)(st, f43); break;
      case 9: o.fn<Fn2>(0x1254090)(st, c.ev); break;
    }
    Snap want;
    want.take();
    s0.restore();
    MeleeSynced& ps = *reinterpret_cast<MeleeSynced*>(c.state);
    std::vector<uint8_t> origLog = c.log[1];
    c.log[0].clear();
    // The port's event entry points take the event answers as arguments (the host's event dispatch asks them).
    auto ignored = [&] { return val(0, kEvIgnore), c.evIgnored; };
    if (g_into) switch (which) {
      case 0: into.Reset(); break;
      case 1: into.Enter(*reinterpret_cast<const MeleeIntoCollisionData*>(data)); break;
      case 2: into.FrameA(); break;
      case 3: into.FrameB(); break;
      case 4: into.Update(dt); break;
      case 5: into.Exit(); break;
      case 6: into.GravityOff(ignored(), c.ev[0x138]); break;
      case 7: into.GravityOn(ignored()); break;
      case 8: MeleeIntoCollisionVf42(c.state, into); break;
      case 9: into.Vf29(); break;
    }
    else switch (which) {
      case 0: MeleeSyncedReset(ps, port); break;
      case 1: MeleeSyncedEnter(ps, *reinterpret_cast<const MeleeData*>(data), g, port); break;
      case 2: MeleeSyncedFrameA(ps, port); break;
      case 3: MeleeSyncedFrameB(ps, port); break;
      case 4: MeleeSyncedFrameC(ps, port); break;
      case 5: MeleeSyncedExit(ps, port); break;
      case 6: {
        const bool ig = ignored();
        if (!ig) ignored();  // the base vf40 asks 0x32582c0 again
        MeleeSyncedGravityOff(ps, ig, c.ev[0x138], port);
        break;
      }
      case 7: {
        const bool ig = ignored();
        if (!ig) ignored();
        MeleeSyncedGravityOn(ps, ig, port);
        break;
      }
      case 8: MeleeSyncedVertical(ps, f43, port); break;
      case 9: MeleeSyncedFinisherEvent(ps, port); break;
    }
    Snap got;
    got.take();
    counts[which]++;
    k.eq_bytes(got.state, want.state, names[which], i);
    k.eq_bytes(got.mover, want.mover, "mover", i);
    k.eq_bytes(got.graph, want.graph, "graph", i);
    k.eq_bytes(got.user, want.user, "user", i);
    k.eq_bytes(got.rateWin, want.rateWin, "AnimRateWindowController", i);
    k.eq_bytes(got.obj98, want.obj98, "[cache+0x98]", i);
    k.eq_bytes(got.mgr, want.mgr, "the manager", i);
    if (!k.eq_bytes(c.log[0], origLog, "calls", i) && k.failed <= 3) {
      std::fprintf(stderr, "  %s f454 %x f455 %x f456 %x f46c %x n %d obj %x mgr %d/%d al %d tgt %d syn %d ent %d\n  port:",
                   names[which], s0.state[0x454], s0.state[0x455], s0.state[0x456], s0.state[0x46c],
                   ld<int32_t>(s0.state.data() + 0x138), ld<uint32_t>(s0.state.data() + 0x13c),
                   ld<uint32_t>(s0.state.data() + 0x458) == c.mgrHandle, c.mgrResolves, c.aligned, c.hasTarget,
                   c.isSynced, c.hasEntity);
      for (size_t b = 0; b + 4 <= c.log[0].size(); b += 4) std::fprintf(stderr, " %x", ld<uint32_t>(&c.log[0][b]));
      std::fprintf(stderr, "\n  orig:");
      for (size_t b = 0; b + 4 <= origLog.size(); b += 4) std::fprintf(stderr, " %x", ld<uint32_t>(&origLog[b]));
      std::fprintf(stderr, "\n");
    }
  }
  for (int w = 0; w < 10; ++w) std::fprintf(stderr, "%s: %d cases\n", names[w], counts[w]);
  return k.report();
}
