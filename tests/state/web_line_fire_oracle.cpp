// Oracle test of HeroStateWebLineFire's processor (port/state/web_line_fire.cpp, msm2/state_web_line_fire.h): vf10
// 0x1286630, OnEnter vf11 0x1286710, OnExit vf13 0x1286c20, the message handler vf15 0x1286e00 (TargetAction /
// YankReaction) and the per-instance update 0x12897d0, with every function of the state they reach (vf21 .. vf25,
// 0x1288610, 0x1288cd0, 0x1289d40, 0x1289350, 0x1288f40, 0x12888b0, 0x1289270, 0x1288350, 0x1287ff0, 0x1289db0)
// running for real from Spider-Man2.exe through the processor's real vtable 0x544e648, next to the port on random
// states. Normalize, SlerpDir and the data constructor's math run for real; every engine call is a logging stub
// answering from the fake objects the port's engine reads. Compares the processor's bytes +0x100..+0x1e0, the mover
// words the state writes, and the call logs.
// Usage: state_web_line_fire_oracle <recordings> <test set> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/state_web_line_fire.h"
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
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 1e-4f, 0.1f, 1e30f, -1e30f, INFINITY, -INFINITY, NAN};
  return k[r.next() % 11];
}
float pick(Rng& r, float lo, float hi) { return r.chance(3) ? ext(r) : r.uni(lo, hi); }
Vec3 vec(Rng& r, float m) { return {pick(r, -m, m), pick(r, -m, m), pick(r, -m, m)}; }

enum Call : uint32_t {
  kOnEnter = 1, kBaseExit, kInit, kBaseEvent, kAddHandler, kTis, kTip, kClock, kIdOf, kResolve, kHeroPos, kMoveGet,
  kMoveIsA, kMoveStart, kMoveEnd, kMeleeCfg, kAimA, kAimB, kVar, kVar2, kMoverVel, kF5c8, kMoverFace, kMoverMove,
  kFlag80, kFlag80Off, kFocus, kFocusOff, kC310, kC140, kC140Off, kC260, kComp, kAwareOn, kAwareOff, kStrikeOn,
  kStrikeOff, kIsA, kRelease, kHandle, kRestart, kTag, kRate, kRequest, kGTime, kGDur, kRoot, kClipEvent, kClassDur,
  kHandleGet, kRegistry, kTagA, kTagB, kStartTime, kReady, kHas, kSetTime, kRange, kMotion, kGFace, kStance,
  kStanceSet, kUser8, kFaceReset, kFaceRange, kFaceTo, kTValid, kCollEntry, kCollTouch, kMgrStop, kNear, kFar,
  kLocEnt, kLocAtt, kSide, kSetAtt, kSetEJ, kSetJ, kLocNew1, kLocNew2, kLocNew3, kWamActive, kQueryInit, kQuery,
  kFollow, kSub, kMgrDesc, kMgrAdd, kLocPt, kLocSetPt, kMgrLoc, kYankHit, kHeroHandle, kSweep, kFilter, kGetResult,
  kNormal, kMsgHero, kMsgTarget, kMsgCopy, kPktLine, kPktPlain, kPktTag, kPlatPt, kPlatDir, kGround, kCushion,
  kSlopeHold, kSlopeSet,
};

constexpr int kTargets = 3;  // actors: [0] the hero, [1..3] targets
constexpr uint32_t kAwareCls = 0xae7ecb0, kStrikeCls = 0xad997b0, kDataCls = 0xc24ffc0, kHitCls = 0xadf08f0,
                   kWamCls = 0xb2173d0, kTrackerCls = 0xb23f290, kCushionCls = 0xae90720;
int compSlot(uint32_t cls) {
  switch (cls) {
    case kAwareCls: return 0;
    case kStrikeCls: return 1;
    case kDataCls: return 2;
    case kHitCls: return 3;
    case kWamCls: return 4;
    case kTrackerCls: return 5;
    case kCushionCls: return 6;
  }
  std::fprintf(stderr, "component %x\n", cls);
  std::abort();
}

struct Ctx {
  std::vector<uint8_t> log[2];
  alignas(16) uint8_t proc[0x1e0], cache[0x400], mover[0x800], graph[0x100], coll[0x100], rproc[0x100], mgr[0x10],
      cfg[0x1000], cb8[0x10], c140[0x10], c1f0[0x10], c1f8[0x10], c260[0x10], c310[0x10], picker[0x10], plat[0x10],
      actor[kTargets + 1][0x100], comps[kTargets + 1][8][0x200], manager[0x168], variants[4][0x80], collEnt[0x100],
      msg[0x200], pkt[0x200], move[0x1c0], action[0x300], hst[0x40], sub[0x40], qbuf[0x100];
  Mat4 mat[kTargets + 1];
  const void* moverVt[0x20] = {};
  const void* hstVt[0x10] = {};
  // answers
  bool hasMat[kTargets + 1], hasComp[kTargets + 1][8], moveExists, moveLF, aimA, aimB, user8, tvalid, hasColl,
      hasEntry, mgrResolves, nearOk, farOk, locAtt, side[2], wamActive, queryOk, moveStrike, hasSub, yankHit, hitOk,
      hasPlat, slopeHold, reqHas, ready, entry, isA[8], hasPkt, msgTargetOk, sweepRes[2], sweepCount[2];
  uint32_t idOf, frame, stance, c260n, locEnt, queryMove, followMove, subLoc, mgrHandle, awareHandle, sweepNext;
  int resolve[8];  // id -> actor index (-1 none), ids 0..7
  float tis, tip, clock, gtime, gdur, clipEv[2], classDur, startTime, range, cushionScale;
  float root[5], motion[8];
  Vec3 heroPos, moverVel, platPt, platDir, ground, normal[2], farEnd;
  Vec3 nearV;
  // message under test
  bool msgYank, msgHas[4];
  uint64_t msgTarget;
  uint32_t msgF134, msgMode, msgYankHit, msgYankType;
} c;

void put_bytes(int who, const void* p, size_t n) {
  auto* b = static_cast<const uint8_t*>(p);
  c.log[who].insert(c.log[who].end(), b, b + n);
}
template <class T> void val(int who, T v) { put_bytes(who, &v, sizeof v); }
void need(bool ok, int line) {
  if (!ok) {
    std::fprintf(stderr, "need failed at line %d\n", line);
    std::abort();
  }
}
#define NEED(x) need(x, __LINE__)
template <class T> T ld(const uint8_t* p) {
  T v;
  std::memcpy(&v, p, sizeof v);
  return v;
}
template <class T> void put(uint8_t* at, const T& v) { std::memcpy(at, &v, sizeof v); }
void put64(uint8_t* at, const void* p) {
  const uint64_t v = (uint64_t)p;
  std::memcpy(at, &v, 8);
}
uint64_t img() { return ts::Oracle::get().exe.base; }
uint32_t rva(const void* p) { return uint32_t(uint64_t(p) - img()); }
uint32_t bits(float f) { return __builtin_bit_cast(uint32_t, f); }
void vec3(int who, const Vec3& v) { val(who, bits(v.x)), val(who, bits(v.y)), val(who, bits(v.z)); }
void vec3p(int who, const float* v) { val(who, bits(v[0])), val(who, bits(v[1])), val(who, bits(v[2])); }
int actorIndex(const void* a) {
  if (!a) return -1;
  for (int i = 0; i <= kTargets; i++)
    if (a == c.actor[i]) return i;
  NEED(false);
  return -2;
}
uint8_t* actorOf(int i) { return i < 0 ? nullptr : c.actor[i]; }
uint8_t* resolveId(uint32_t id) { return id < 8 ? actorOf(c.resolve[id]) : nullptr; }
uint8_t* procOf(void* drv) {
  NEED(drv == c.proc);
  return c.proc;
}
Vec3 heroPosV() { return c.heroPos; }
static float gHeroPos[4];

// ---- stubs (the original's callees)
#define S(name) MSABI
S() void s_onEnter(void* d) { procOf(d), val(1, kOnEnter); }
S() void s_baseExit(void* d, void*) { procOf(d), val(1, kBaseExit); }
S() void s_init(void* d) { procOf(d), val(1, kInit); }
S() void s_baseEvent(void* d, void*) { procOf(d), val(1, kBaseEvent); }
S() void s_addHandler(void* d, void*) { procOf(d), val(1, kAddHandler); }
S() float s_tis(void* d) { return procOf(d), val(1, kTis), c.tis; }
S() float s_tip(void* d, uint32_t z) { return procOf(d), NEED(z == 0), val(1, kTip), c.tip; }
S() void s_timed(uint8_t* tv, uint8_t v) {  // 0x3676910
  NEED(tv == c.proc + 0x100);
  val(1, kClock);
  if (tv[0] != v) tv[1] = tv[0];
  tv[2] |= 1;
  put<float>(tv + 4, c.clock);
  tv[0] = v;
}
S() uint32_t* s_idOf(const uint64_t* h, uint32_t* out) {
  val(1, kIdOf), val(1, *h);
  *out = c.idOf;
  return out;
}
S() void* s_resolve(const uint32_t* id) {
  val(1, kResolve), val(1, *id);
  return resolveId(*id);
}
S() float* s_heroPos(void* d) {
  procOf(d), val(1, kHeroPos);
  gHeroPos[0] = c.heroPos.x, gHeroPos[1] = c.heroPos.y, gHeroPos[2] = c.heroPos.z;
  return gHeroPos;
}
S() void* s_moveGet(const uint32_t* h) {
  val(1, kMoveGet), val(1, *h);
  return c.moveExists ? c.move : nullptr;
}
S() bool s_moveIsA(void* o, uint32_t h) { return NEED(o == c.hst), val(1, kMoveIsA), val(1, h), c.moveLF; }
S() void s_moveStart(void* m, uint32_t move, uint32_t five) {
  NEED(m == c.mgr && five == 5);
  val(1, kMoveStart), val(1, move);
}
S() void s_moveEnd(void* m) { NEED(m == c.mgr), val(1, kMoveEnd); }
S() void* s_meleeCfg(void* m) { return NEED(m == c.mgr), val(1, kMeleeCfg), c.cfg; }
S() bool s_aimA(void* o) { return NEED(o == c.cb8), val(1, kAimA), c.aimA; }
S() bool s_aimB(void* o) { return NEED(o == c.cb8), val(1, kAimB), c.aimB; }
uint8_t* variant(const uint8_t* rec, uint32_t i) {
  NEED((rec >= c.cfg && rec < c.cfg + sizeof c.cfg) || (rec >= &c.variants[0][0] && rec < &c.variants[0][0] + sizeof c.variants));
  return c.variants[i & 3];
}
S() void* s_var(const uint8_t* rec, uint32_t i) { return val(1, kVar), val(1, i), variant(rec, i); }
S() void* s_var2(const uint8_t* rec, uint32_t i) { return val(1, kVar2), val(1, i), variant(rec, i); }
S() float* s_moverVel(void* m, float* out, uint8_t one) {
  NEED(m == c.mover && one == 1);
  val(1, kMoverVel);
  out[0] = c.moverVel.x, out[1] = c.moverVel.y, out[2] = c.moverVel.z;
  return out;
}
S() void s_f5c8(void* m, float a, float b, float d) {
  NEED(m == c.mover);
  val(1, kF5c8), val(1, bits(a)), val(1, bits(b)), val(1, bits(d));
}
S() void s_moverFace(uint8_t* p, const float* v) { NEED(p == c.mover + 0x5f4), val(1, kMoverFace), vec3p(1, v); }
S() void s_moverMove(void* m, const float* d, const float* f, uint8_t root, uint8_t z) {
  NEED(m == c.mover && z == 0);
  val(1, kMoverMove), vec3p(1, d), vec3p(1, f), val(1, root);
}
S() void s_flag80(void* a, uint32_t v) { NEED(a == c.actor[0] && v == 0x80), val(1, kFlag80); }
S() void s_flag80Off(void* a, uint32_t v) { NEED(a == c.actor[0] && v == 0x80), val(1, kFlag80Off); }
S() void s_focus(void* a) { NEED(a == c.actor[0]), val(1, kFocus); }
S() void s_focusOff(void* a) { NEED(a == c.actor[0]), val(1, kFocusOff); }
S() void s_c310(void* o, uint32_t z, float m1) { NEED(o == c.c310 && z == 0 && m1 == -1.0f), val(1, kC310); }
S() void s_c140(void* o) { NEED(o == c.c140), val(1, kC140); }
S() void s_c140Off(void* o) { NEED(o == c.c140), val(1, kC140Off); }
S() uint32_t s_c260(void* o) { return NEED(o == c.c260), val(1, kC260), c.c260n; }
void* comp(int a, const void* cls) {
  const uint32_t k = rva(cls);
  const int s = compSlot(k);
  val(1, kComp), val(1, a), val(1, k);
  return c.hasComp[a][s] ? c.comps[a][s] : nullptr;
}
S() void* s_compA(uint8_t* p, const void* cls) { return comp(actorIndex(p - 0x58), cls); }
S() void* s_compB(uint8_t* p, const void* cls) { return comp(actorIndex(p - 0x80), cls); }
int compOwner(const void* o, int slot) {
  for (int a = 0; a <= kTargets; a++)
    if (o == c.comps[a][slot]) return a;
  NEED(false);
  return -1;
}
S() void s_aware(void* o, uint8_t on) { val(1, on ? kAwareOff : kAwareOn), val(1, compOwner(o, 0)); }
S() void s_strikeOn(void* o) { val(1, kStrikeOn), val(1, compOwner(o, 1)); }
S() void s_strikeOff(void* o) { val(1, kStrikeOff), val(1, compOwner(o, 1)); }
S() bool s_isA(const void* o, const void* cls) {
  const uint32_t k = rva(cls);
  int i = 0;
  switch (k) {
    case 0xb2404b0: i = 0; break;
    case 0xb241cf0: i = 1; break;
    case 0xb24c970: i = 2; break;
    case 0xb258580: i = 3; break;
    default: NEED(false);
  }
  NEED(o == c.qbuf);
  val(1, kIsA), val(1, k);
  return c.isA[i];
}
S() void s_release(uint32_t* h) { NEED(h == (uint32_t*)(c.proc + 0x124)), val(1, kRelease), val(1, *h); }
void* handleObj(uint32_t h) {
  if (h == c.awareHandle && h) return c.hasComp[1][0] || c.hasComp[2][0] || c.hasComp[3][0] ? (void*)c.comps[1][0] : nullptr;
  if (h == c.mgrHandle && h) return c.mgrResolves ? c.manager : nullptr;
  return nullptr;
}
S() void* s_handle(const uint32_t* h) { return val(1, kHandle), val(1, *h), handleObj(*h); }
S() void s_restart(void* g, uint32_t z) { NEED(g == c.graph && z == 0), val(1, kRestart); }
S() void s_tag(void* g, uint32_t t, uint32_t v) { NEED(g == c.graph), val(1, kTag), val(1, t), val(1, v); }
S() void s_rate(void* g, float r, uint32_t z) { NEED(g == c.graph && z == 0), val(1, kRate), val(1, bits(r)); }
S() void* s_request(void* g, uint32_t* out, uint32_t cls, uint32_t z, float blend, uint64_t z2) {
  NEED(g == c.graph && z == 0 && z2 == 0);
  val(1, kRequest), val(1, cls), val(1, bits(blend));
  *out = 1;
  return out;
}
S() float s_gtime(void* g, uint32_t z) { return NEED(g == c.graph && z == 0), val(1, kGTime), c.gtime; }
S() float s_gdur(void* g, uint32_t z) { return NEED(g == c.graph && z == 0), val(1, kGDur), c.gdur; }
S() void* s_root(void* g, float* out) {
  NEED(g == c.graph);
  val(1, kRoot);
  std::memcpy(out, c.root, sizeof c.root);
  return out;
}
S() float s_clipEvent(void* a, uint32_t key, uint32_t z) {
  NEED(a == c.actor[0] && z == 0);
  val(1, kClipEvent), val(1, key);
  return key == 0xc2b52c3b ? c.clipEv[0] : c.clipEv[1];
}
S() float s_classDur(void* g, uint32_t cls) { return NEED(g == c.graph), val(1, kClassDur), val(1, cls), c.classDur; }
S() void* s_handleGet(uint8_t* p, uint32_t* out, uint32_t z) {
  NEED(p == c.graph + 0x70 && z == 0);
  val(1, kHandleGet);
  *out = 0x77;
  return out;
}
S() void* s_registry(void* r, uint32_t h) {
  NEED(rva(r) == 0xba9da60 && h == 0x77);
  val(1, kRegistry);
  return c.entry ? c.qbuf + 0x80 : nullptr;
}
S() void s_tagA(void* e, uint32_t h, uint8_t one) { NEED(e == c.qbuf + 0x80 && one == 1), val(1, kTagA), val(1, h); }
S() void s_tagB(void* e, uint32_t h, uint8_t one) { NEED(e == c.qbuf + 0x80 && one == 1), val(1, kTagB), val(1, h); }
S() float s_startTime(void* g, uint32_t z, uint32_t cls) {
  NEED(g == c.graph && z == 0);
  return val(1, kStartTime), val(1, cls), c.startTime;
}
S() bool s_ready(void* g) { return NEED(g == c.graph), val(1, kReady), c.ready; }
S() void* s_has(void* g, uint32_t cls) { return NEED(g == c.graph), val(1, kHas), val(1, cls), c.reqHas ? c.qbuf : nullptr; }
S() void s_setTime(void* g, float t, uint32_t z) { NEED(g == c.graph && z == 0), val(1, kSetTime), val(1, bits(t)); }
S() float s_range(void* a, void* e, uint32_t key) {
  NEED(a == c.actor[0]);
  val(1, kRange), val(1, key), val(1, uint8_t(e != nullptr));
  return c.range;
}
S() void* s_motion(void* g, float* out) {
  NEED(g == c.graph);
  val(1, kMotion);
  std::memset(out, 0, 0x80);
  std::memcpy(out, c.motion, sizeof c.motion);
  return out;
}
S() void s_gface(void* g, float* dir, const uint8_t* req) {
  NEED(g == c.graph);
  val(1, kGFace), vec3p(1, dir), put_bytes(1, req, 0x1b);
  dir[0] = -dir[0];
}
S() uint32_t s_stance(void* o) { return NEED(o == c.c1f0), val(1, kStance), c.stance; }
S() void s_stanceSet(void* o, uint32_t s) { NEED(o == c.c1f0), val(1, kStanceSet), val(1, s); }
S() bool s_user8(void* o, uint32_t v) { return NEED(o == c.c1f0 && v == 8), val(1, kUser8), c.user8; }
S() void s_faceReset(void* o) { NEED(o == c.c1f8), val(1, kFaceReset); }
S() void s_faceRange(void* o, float a, float b) { NEED(o == c.c1f8 && a == -180.0f && b == 180.0f), val(1, kFaceRange); }
S() void s_faceTo(void* o, float dt, const float* p, uint32_t z) {
  NEED(o == c.c1f8 && z == 0);
  val(1, kFaceTo), val(1, bits(dt)), vec3p(1, p);
}
S() bool s_tvalid(void* o, uint32_t id) { return NEED(o == c.rproc), val(1, kTValid), val(1, id), c.tvalid; }
S() void* s_collEntry(void* o, uint32_t id, int32_t m1) {
  NEED(o == c.coll && m1 == -1);
  val(1, kCollEntry), val(1, id);
  return c.hasEntry ? c.collEnt : nullptr;
}
S() void s_collTouch(void* o, uint32_t id, float t) { NEED(o == c.coll), val(1, kCollTouch), val(1, id), val(1, bits(t)); }
S() void s_mgrStop(void* m) { NEED(m == c.manager), val(1, kMgrStop); }
S() bool s_near(void* m, float* out) {
  NEED(m == c.manager);
  val(1, kNear);
  out[0] = c.nearV.x, out[1] = c.nearV.y, out[2] = c.nearV.z;
  return c.nearOk;
}
S() bool s_far(void* m, float* out) {
  NEED(m == c.manager);
  val(1, kFar);
  out[0] = c.farEnd.x, out[1] = c.farEnd.y, out[2] = c.farEnd.z;
  return c.farOk;
}
S() uint32_t* s_locEnt(uint8_t* loc, uint32_t* out) {
  NEED(loc == c.manager + 0x58);
  val(1, kLocEnt);
  *out = c.locEnt;
  return out;
}
S() bool s_locAtt(uint8_t* loc) { return NEED(loc == c.manager + 0x58), val(1, kLocAtt), c.locAtt; }
S() bool s_side(void* m, uint32_t s) {
  s &= 0xff;
  return NEED(m == c.manager && s < 2), val(1, kSide), val(1, s), c.side[s];
}
S() void s_setAtt(uint8_t* loc, uint32_t z, uint32_t s) {
  NEED(loc == c.manager + 0x58 && (z & 0xff) == 0), val(1, kSetAtt), val(1, s & 0xff);
}
S() void s_setEJ(uint8_t* loc, uint32_t z) { NEED(loc == c.manager + 0x58 && z == 0), val(1, kSetEJ); }
S() void s_setJ(uint8_t* loc, uint32_t j, uint32_t z) { NEED(loc == c.manager + 0x58 && z == 0), val(1, kSetJ), val(1, j); }
S() void s_locNew1(void*) { val(1, kLocNew1); }
S() void s_locNew2(void*, uint32_t id) { val(1, kLocNew2), val(1, id); }
S() void s_locNew3(void*, uint32_t z) { NEED(z == 0), val(1, kLocNew3); }
S() int s_wamActive(void* o) { return val(1, kWamActive), val(1, compOwner(o, 4)), c.wamActive ? 1 : 0; }
S() void* s_queryInit(uint32_t* q) {
  val(1, kQueryInit);
  std::memset(q, 0, 0x90);
  return q;
}
S() bool s_query(void* p, uint32_t* q, uint32_t a, uint32_t b, void* t, uint32_t f, uint32_t z) {
  NEED(p == c.picker && a == 2 && b == 3 && f == 0x20 && z == 0);
  val(1, kQuery), val(1, actorIndex(t));
  q[0] = c.queryMove;
  return c.queryOk;
}
S() uint32_t* s_follow(void* p, uint32_t* out, uint32_t move) {
  NEED(p == c.picker);
  val(1, kFollow), val(1, move);
  *out = c.followMove;
  return out;
}
S() void* s_sub(void* wt, void* hero, uint32_t move) {
  NEED(hero == c.actor[0]);
  val(1, kSub), val(1, compOwner(wt, 4)), val(1, move);
  put<uint32_t>(c.sub + 0x1c, c.subLoc);
  return c.hasSub ? c.sub : nullptr;
}
S() void s_mgrDesc(void*) { val(1, kMgrDesc); }
S() void* s_mgrAdd(void* hero, const void* cls, void*) {
  NEED(hero == c.actor[0] && rva(cls) == 0xb21e980);
  val(1, kMgrAdd);
  put<uint32_t>(c.manager + 0x1c, c.mgrHandle);
  return c.manager;
}
S() float* s_locPt(uint8_t*, float* out, uint32_t z) {
  NEED(z == 0);
  val(1, kLocPt);
  out[0] = 1, out[1] = 2, out[2] = 3;
  return out;
}
S() void s_locSetPt(uint8_t*, const float* p, uint32_t s) { NEED(s == 2), val(1, kLocSetPt), vec3p(1, p); }
S() void s_mgrLoc(void* m, void*) { NEED(m == c.manager), val(1, kMgrLoc); }
S() bool s_yankHit(void* hr, uint32_t a, uint32_t b, uint32_t yh, uint32_t hh, uint32_t z) {
  NEED(a == 0 && b == 0 && z == 0 && hh == 0x1234);
  val(1, kYankHit), val(1, compOwner(hr, 3)), val(1, yh);
  return c.yankHit;
}
S() uint32_t* s_heroHandle(void* d, uint32_t* out) {
  procOf(d);
  *out = 0x1234;
  return out;
}
S() uint32_t* s_sweep(void* w, uint32_t* out, void* filter, const float* from, const float* to, float r, uint8_t two,
                      const char*) {
  NEED(rva(w) && r == 0.4f && two == 2 && filter);
  val(1, kSweep), vec3p(1, from), vec3p(1, to);
  *out = c.sweepNext++;
  return out;
}
S() void s_filter(void*, uint64_t) {}
S() void s_filterActor(void*, void* a) { val(1, kFilter), val(1, actorIndex(a)); }
S() void* s_getResult(const uint32_t* h) {
  val(1, kGetResult), val(1, *h);
  const uint32_t s0 = ld<uint32_t>(c.proc + 0x110), s1 = ld<uint32_t>(c.proc + 0x114);
  int i = *h == s0 ? 0 : *h == s1 ? 1 : -1;
  if (i < 0 || !c.sweepRes[i]) return nullptr;
  put<uint16_t>(c.qbuf + 0x40 + i * 0x20 + 0xa, c.sweepCount[i] ? 1 : 0);
  return c.qbuf + 0x40 + i * 0x20;
}
S() float* s_normal(uint8_t* r, uint32_t z) {
  NEED(z == 0);
  val(1, kNormal);
  static float n[3];
  const int i = r == c.qbuf + 0x40 ? 0 : 1;
  n[0] = c.normal[i].x, n[1] = c.normal[i].y, n[2] = c.normal[i].z;
  return n;
}
S() void* s_msgHero(void*, uint32_t h, uint32_t, uint32_t*, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, float,
                    float, uint64_t, uint64_t) {
  val(1, h == 0x7507304a ? kMsgHero : 0xdead), val(1, h);
  return c.msg;
}
S() void* s_msgTarget(void*, uint32_t h, uint32_t, uint32_t* id, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t,
                      float, float, uint64_t, uint64_t) {
  NEED(h == 0x1d48f03d);
  val(1, kMsgTarget), val(1, *id);
  return c.msgTargetOk ? c.msg : nullptr;
}
S() void s_msgCopy(uint8_t* at, const float* v) { NEED(at == c.msg + 0x138), val(1, kMsgCopy), vec3p(1, v); }
S() void* s_pktLine(uint32_t id, uint32_t kind, uint32_t hh, const float* far, const float* near, const float* neg) {
  NEED(hh == 0x1234);
  val(1, kPktLine), val(1, id), val(1, kind), vec3p(1, far), vec3p(1, near), vec3p(1, neg);
  return c.pkt;
}
S() void* s_pktPlain(uint32_t id, uint32_t kind, uint32_t hh) {
  NEED(hh == 0x1234);
  val(1, kPktPlain), val(1, id), val(1, kind);
  return c.pkt;
}
S() void s_pktTag(void* p, uint32_t h, const uint8_t* v, uint32_t one) {
  NEED(p == c.pkt && h == 0x216ac58e && *v == 1 && one == 1);
  val(1, kPktTag);
}
S() float* s_platPt(void* pl, float* out, const float* p) {
  NEED(pl == c.plat);
  val(1, kPlatPt), vec3p(1, p);
  out[0] = c.platPt.x, out[1] = c.platPt.y, out[2] = c.platPt.z;
  return out;
}
S() float* s_platDir(void* pl, float* out, const float* from, const float* d) {
  NEED(pl == c.plat);
  val(1, kPlatDir), vec3p(1, from), vec3p(1, d);
  out[0] = c.platDir.x, out[1] = c.platDir.y, out[2] = c.platDir.z;
  return out;
}
S() float* s_ground(const float* face, void* a, float* disp, uint8_t one) {
  NEED(a == c.actor[0] && one == 1);
  val(1, kGround), vec3p(1, face), vec3p(1, disp);
  static float o[3];
  o[0] = c.ground.x, o[1] = c.ground.y, o[2] = c.ground.z;
  return o;
}
S() float* s_cushion(void* o, const float* face, float dt, float* disp) {
  NEED(o == c.comps[0][6]);
  val(1, kCushion), vec3p(1, face), val(1, bits(dt)), vec3p(1, disp);
  static float r[3];
  r[0] = disp[0] * c.cushionScale, r[1] = disp[1], r[2] = disp[2] * c.cushionScale;
  return r;
}
S() bool s_slopeHold(void* a, float*, float*, float x, float y) {
  NEED(a == c.actor[0] && x == 0.75f && y == 0.75f);
  return val(1, kSlopeHold), c.slopeHold;
}
S() void s_slopeSet(void* a, const float* d) { NEED(a == c.actor[0]), val(1, kSlopeSet), vec3p(1, d); }
// message reading (vf15)
S() void* s_msgType(const char* name) {
  return std::strcmp(name, "HeroStateWebLineFireTargetAction") == 0 ? (void*)(c.qbuf + 0xc0) : (void*)(c.qbuf + 0xd0);
}
static uint8_t gField[8];
S() void* s_field(uint8_t* tbl, uint32_t hash) {
  const bool target = tbl == c.qbuf + 0xc0 + 0x10;
  int i = -1;
  if (target) i = hash == 0x98554e8c ? 0 : hash == 0x82665f99 ? 1 : hash == 0x95a9dad3 ? 2 : hash == 0x35ab6d5e ? 3 : -1;
  else i = hash == 0xbd757438 ? 4 : hash == 0xb7608200 ? 5 : -1;
  NEED(i >= 0);
  gField[i] = uint8_t(i);
  return &gField[i];
}
S() bool s_read(uint64_t* msg, uint8_t idx, void* out, uint32_t size) {
  const bool tgtMsg = msg[0] == (uint64_t)(c.qbuf + 0xc0);
  if (tgtMsg != !c.msgYank) return false;
  switch (idx) {
    case 0: if (!c.msgHas[0]) return false; NEED(size == 8); std::memcpy(out, &c.msgTarget, 8); return true;
    case 1: if (!c.msgHas[1]) return false; NEED(size == 4); std::memcpy(out, &c.msgF134, 4); return true;
    case 2: if (!c.msgHas[2]) return false; NEED(size == 1); *(uint8_t*)out = 1; return true;
    case 3: if (!c.msgHas[3]) return false; NEED(size == 4); std::memcpy(out, &c.msgMode, 4); return true;
    case 4: if (!c.msgHas[0]) return false; std::memcpy(out, &c.msgYankHit, 4); return true;
    case 5: if (!c.msgHas[1]) return false; std::memcpy(out, &c.msgYankType, 4); return true;
  }
  return false;
}

// ---- the port's engine
struct Port final : WebLineFireEngine {
  int idx(uint64_t a) { return actorIndex(reinterpret_cast<void*>(a)); }
  bool comp(int a, uint32_t cls) {
    val(0, kComp), val(0, a), val(0, cls);
    return c.hasComp[a][compSlot(cls)];
  }
  void StateOnEnter() override { val(0, kOnEnter); }
  void ProcessorBaseOnExit() override { val(0, kBaseExit); }
  void InitProcessor() override { val(0, kInit); }
  void BaseEvent() override { val(0, kBaseEvent); }
  void AddEventHandler() override { val(0, kAddHandler); }
  float TimeInState() override { return val(0, kTis), c.tis; }
  float TimeInPhase() override { return val(0, kTip), c.tip; }
  float PhaseClock() override { return val(0, kClock), c.clock; }
  uint32_t Frame() override { return c.frame; }
  uint32_t IdOfHandle(uint64_t h) override { return val(0, kIdOf), val(0, h), c.idOf; }
  uint64_t Resolve(uint32_t id) override { return val(0, kResolve), val(0, id), uint64_t(resolveId(id)); }
  Vec3 ActorPosition(uint64_t a) override {
    const int i = idx(a);
    if (!c.hasMat[i]) return {-1048576.0f, -1048576.0f, -1048576.0f};
    return {c.mat[i].r[3].x, c.mat[i].r[3].y, c.mat[i].r[3].z};
  }
  Vec3 HeroPosition() override { return val(0, kHeroPos), heroPosV(); }
  Mat4 HeroMatrix() override {
    if (c.hasMat[0]) return c.mat[0];
    return ts::Oracle::get().exe.ref<Mat4>(0xa019980);
  }
  bool MoveExists(uint32_t m) override { return val(0, kMoveGet), val(0, m), c.moveExists; }
  uint32_t MoveVariety(uint32_t) override { return ld<uint32_t>(c.action + 0x200 + 0x14); }
  bool MoveLineFire(uint32_t, uint8_t* f2c) override {
    val(0, kMoveIsA), val(0, 0x741c8ae2u);
    if (!c.moveLF) return false;
    *f2c = c.hst[0x2c];
    return true;
  }
  void MeleeMoveStart(uint32_t m) override { val(0, kMoveStart), val(0, m); }
  bool MeleeManager() override { return ld<uint64_t>(c.cache + 0x178) != 0; }
  void MeleeMoveEnd() override { val(0, kMoveEnd); }
  const uint8_t* MeleeConfig() override { return val(0, kMeleeCfg), c.cfg; }
  bool AimVariant() override {
    if (!ld<uint64_t>(c.cache + 0xb8)) return false;
    val(0, kAimA);
    if (c.aimA) return true;
    val(0, kAimB);
    return c.aimB;
  }
  const uint8_t* MotionVariant(const uint8_t* rec, uint32_t i) override { return val(0, kVar), val(0, i), variant(rec, i); }
  const uint8_t* MotionVariant1941180(const uint8_t* rec, uint32_t i) override {
    return val(0, kVar2), val(0, i), variant(rec, i);
  }
  uint8_t* Mover() override { return ld<uint64_t>(c.cache + 0xf8) ? c.mover : nullptr; }
  Vec3 MoverVelocity() override { return val(0, kMoverVel), c.moverVel; }
  void MoverSetF5c8(float a, float b, float d) override { val(0, kF5c8), val(0, bits(a)), val(0, bits(b)), val(0, bits(d)); }
  void MoverFacing(const Vec3& v) override { val(0, kMoverFace), vec3(0, v); }
  void MoverMove(const Vec3& d, const Vec3& f, bool root) override {
    val(0, kMoverMove), vec3(0, d), vec3(0, f), val(0, uint8_t(root));
  }
  void ActorFlag80(bool set) override { val(0, set ? kFlag80 : kFlag80Off); }
  void ActorFocus(bool on) override { val(0, on ? kFocus : kFocusOff); }
  void Cache310() override {
    if (ld<uint64_t>(c.cache + 0x310)) val(0, kC310);
  }
  void Cache140(bool on) override { val(0, on ? kC140 : kC140Off); }
  bool Cache260() override { return ld<uint64_t>(c.cache + 0x260) != 0; }
  uint32_t Cache260Count() override { return val(0, kC260), c.c260n; }
  const uint8_t* LineFireTracker() override { return comp(0, kTrackerCls) ? c.comps[0][5] : nullptr; }
  bool AwarenessOn(uint64_t t, uint32_t* h) override {
    if (!comp(idx(t), kAwareCls)) return false;
    val(0, kAwareOn), val(0, idx(t));
    *h = ld<uint32_t>(c.comps[idx(t)][0] + 0x1c);
    return true;
  }
  void AwarenessOff(uint32_t h) override {
    val(0, kHandle), val(0, h);
    if (void* o = handleObj(h)) val(0, kAwareOff), val(0, compOwner(o, 0));
  }
  void StrikeTarget(uint64_t t, bool on) override {
    if (comp(idx(t), kStrikeCls)) val(0, on ? kStrikeOn : kStrikeOff), val(0, idx(t));
  }
  bool NextIs(uint64_t, uint32_t cls) override {
    val(0, kIsA), val(0, cls);
    return c.isA[cls == 0xb2404b0 ? 0 : cls == 0xb241cf0 ? 1 : cls == 0xb24c970 ? 2 : 3];
  }
  void ReleaseManager(uint32_t* h) override { val(0, kRelease), val(0, *h); }
  bool TargetDataFlag(uint64_t t) override { return comp(idx(t), kDataCls) && (c.comps[idx(t)][2][0x4c] & 0x80); }
  bool HasGraph() override { return ld<uint64_t>(c.cache + 0x50) != 0; }
  void GraphRestart() override { val(0, kRestart); }
  void GraphTag(uint32_t t, uint32_t v) override { val(0, kTag), val(0, t), val(0, v); }
  void GraphRate(float r) override { val(0, kRate), val(0, bits(r)); }
  void GraphRequest(uint32_t cls, float blend) override { val(0, kRequest), val(0, cls), val(0, bits(blend)); }
  float GraphTime() override { return val(0, kGTime), c.gtime; }
  float GraphDuration() override { return val(0, kGDur), c.gdur; }
  void GraphRootDelta(float out[5]) override {
    val(0, kRoot);
    std::memcpy(out, c.root, sizeof c.root);
  }
  float ClipEvent(uint32_t key) override {
    val(0, kClipEvent), val(0, key);
    return key == 0xc2b52c3b ? c.clipEv[0] : c.clipEv[1];
  }
  float ClassDuration(uint32_t cls) override { return val(0, kClassDur), val(0, cls), c.classDur; }
  void CurrentClipFlags() override {
    val(0, kHandleGet), val(0, kRegistry);
    if (c.entry) val(0, kTagA), val(0, 0xb9381d66u), val(0, kTagB), val(0, 0x5398d53bu);
  }
  bool CurrentClipEntry() override { return val(0, kHandleGet), val(0, kRegistry), c.entry; }
  float ClassStartTime(uint32_t cls) override { return val(0, kStartTime), val(0, cls), c.startTime; }
  bool GraphReady() override { return val(0, kReady), c.ready; }
  bool GraphHas(uint32_t cls) override { return val(0, kHas), val(0, cls), c.reqHas; }
  void GraphSetTime(float t) override { val(0, kSetTime), val(0, bits(t)); }
  float ClipRange(uint32_t key) override {
    val(0, kHandleGet), val(0, kRegistry), val(0, kRange), val(0, key), val(0, uint8_t(c.entry));
    return c.range;
  }
  void GraphMotion(float out[8]) override {
    val(0, kMotion);
    std::memcpy(out, c.motion, sizeof c.motion);
  }
  void GraphFace(Vec3* dir, const uint8_t req[0x1b]) override {
    val(0, kGFace), vec3(0, *dir), put_bytes(0, req, 0x1b);
    dir->x = -dir->x;
  }
  uint32_t Stance() override { return val(0, kStance), c.stance; }
  void StanceSet(uint32_t s) override { val(0, kStanceSet), val(0, s); }
  bool UserState8() override { return val(0, kUser8), c.user8; }
  void FaceReset() override { val(0, kFaceReset); }
  void FaceToward(float dt, const Vec3& p) override { val(0, kFaceRange), val(0, kFaceTo), val(0, bits(dt)), vec3(0, p); }
  bool TargetValid(uint32_t id) override { return val(0, kTValid), val(0, id), c.tvalid; }
  bool HasCollider() override { return ld<uint64_t>(c.cache + 0x130) != 0; }
  const uint8_t* CollEntry(uint32_t id) override { return val(0, kCollEntry), val(0, id), c.hasEntry ? c.collEnt : nullptr; }
  void CollTouch(uint32_t id, float t) override { val(0, kCollTouch), val(0, id), val(0, bits(t)); }
  const uint8_t* Manager(uint32_t h) override { return val(0, kHandle), val(0, h), (const uint8_t*)handleObj(h); }
  void ManagerStop(uint32_t) override { val(0, kMgrStop); }
  bool LineNear(uint32_t, Vec3* out) override { return val(0, kNear), *out = c.nearV, c.nearOk; }
  bool LineFar(uint32_t, Vec3* out) override { return val(0, kFar), *out = c.farEnd, c.farOk; }
  uint32_t LocEntity(uint32_t) override { return val(0, kLocEnt), c.locEnt; }
  bool LocAttached(uint32_t) override { return val(0, kLocAtt), c.locAtt; }
  bool ManagerSide(uint32_t, uint32_t s) override { return val(0, kSide), val(0, s), c.side[s]; }
  void LocSetAttached(uint32_t, uint32_t s) override { val(0, kSetAtt), val(0, s); }
  void LocSetEntityJoint(uint32_t) override { val(0, kSetEJ); }
  void LocSetJoint(uint32_t, uint32_t j) override { val(0, kSetJ), val(0, j); }
  void LocNew(uint32_t id) override { val(0, kLocNew1), val(0, kLocNew2), val(0, id), val(0, kLocNew3); }
  uint32_t ManagerAdd() override { return val(0, kMgrDesc), val(0, kMgrAdd), c.mgrHandle; }
  void LocCopyPoint() override {
    val(0, kLocPt), val(0, kLocSetPt);
    vec3(0, {1, 2, 3});
  }
  void ManagerSetLocation(uint32_t) override { val(0, kMgrLoc); }
  bool WamTargetActive(uint64_t t) override {
    if (!comp(idx(t), kWamCls)) return false;
    val(0, kWamActive), val(0, idx(t));
    return c.wamActive;
  }
  void WebStrikeQuery(uint64_t t, uint32_t* move) override {
    val(0, kQueryInit), val(0, kQuery), val(0, idx(t));
    if (c.queryOk) *move = c.queryMove;
  }
  bool MoveIsStrike(uint32_t m) override {
    val(0, kMoveGet), val(0, m);
    if (!c.moveExists) return false;
    val(0, kMoveIsA), val(0, 0xc6aa87cbu);
    return c.moveLF;
  }
  uint32_t FollowMove(uint32_t m) override { return val(0, kFollow), val(0, m), c.followMove; }
  bool SubLocation(uint64_t t, uint32_t m, uint32_t* sub) override {
    val(0, kSub), val(0, idx(t)), val(0, m);
    if (!c.hasSub) return false;
    *sub = c.subLoc;
    return true;
  }
  bool TargetYankHit(uint64_t t, uint32_t yh) override {
    if (!comp(idx(t), kHitCls)) return false;
    val(0, kYankHit), val(0, idx(t)), val(0, yh);
    return c.yankHit;
  }
  uint32_t Sweep(const Vec3& from, const Vec3& to, uint64_t t) override {
    if (!sweepFilter) {
      val(0, kFilter), val(0, 0), val(0, kFilter), val(0, idx(t));
      sweepFilter = true;
    }
    val(0, kSweep), vec3(0, from), vec3(0, to);
    return c.sweepNext++;
  }
  bool SweepNormal(uint32_t h, Vec3* n) override {
    val(0, kGetResult), val(0, h);
    const uint32_t s0 = ld<uint32_t>(c.proc + 0x110), s1 = ld<uint32_t>(c.proc + 0x114);
    const int i = h == s0 ? 0 : h == s1 ? 1 : -1;
    if (i < 0 || !c.sweepRes[i] || !c.sweepCount[i]) return false;
    val(0, kNormal);
    *n = c.normal[i];
    return true;
  }
  void HeroLineMessage() override { val(0, kMsgHero), val(0, 0x7507304au); }
  void TargetLineMessage(uint64_t, uint32_t, const Vec3* far) override {
    val(0, kMsgTarget), val(0, ld<uint32_t>(c.proc + 0x12c));
    if (c.msgTargetOk && far) val(0, kMsgCopy), vec3(0, *far);
  }
  bool TargetHitReact(uint64_t t) override { return comp(idx(t), kHitCls); }
  void TargetHitPacket(uint64_t t, uint32_t kind, const Vec3* far, const Vec3& near, bool tag) override {
    const uint8_t* a = reinterpret_cast<const uint8_t*>(t);
    const uint32_t id = (ld<uint16_t>(a + 8) & 0x7ffu) << 20 | (ld<uint32_t>(a + 0xc) & 0xfffff);
    if (far) {
      val(0, kPktLine), val(0, id), val(0, kind), vec3(0, *far), vec3(0, near);
      vec3(0, {-far->x, -far->y, -far->z});
    } else {
      val(0, kPktPlain), val(0, id), val(0, kind);
    }
    if (tag) val(0, kPktTag);
  }
  bool Platform() override { return ld<uint64_t>(c.cache + 0x100) != 0; }
  Vec3 PlatformPoint(const Vec3& p) override { return val(0, kPlatPt), vec3(0, p), c.platPt; }
  Vec3 PlatformDir(const Vec3& from, const Vec3& d) override { return val(0, kPlatDir), vec3(0, from), vec3(0, d), c.platDir; }
  Vec3 GroundAdjust(const Vec3& f, const Vec3& d) override { return val(0, kGround), vec3(0, f), vec3(0, d), c.ground; }
  void Cushion(const Vec3& f, float dt, Vec3* d) override {
    if (!comp(0, kCushionCls)) return;
    val(0, kCushion), vec3(0, f), val(0, bits(dt)), vec3(0, *d);
    d->x *= c.cushionScale;
    d->z *= c.cushionScale;
  }
  bool SlopeHold() override { return val(0, kSlopeHold), c.slopeHold; }
  void SlopeSet(const Vec3& d) override { val(0, kSlopeSet), vec3(0, d); }
  bool sweepFilter = false;
};

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 300000;
  ts::Checker k{"state_web_line_fire_oracle"};
  Rng r(17);
  const std::pair<uint32_t, const void*> patches[] = {
      {0x3673ab0, (const void*)&s_onEnter},   {0x3674a80, (const void*)&s_baseExit}, {0x119deb0, (const void*)&s_init},
      {0x119dfd0, (const void*)&s_baseEvent}, {0x29b9ef0, (const void*)&s_addHandler},
      {0x3673d70, (const void*)&s_tis},       {0x3673d20, (const void*)&s_tip},      {0x3676910, (const void*)&s_timed},
      {0x34d2e50, (const void*)&s_idOf},      {0x28a8970, (const void*)&s_resolve},  {0x29ba760, (const void*)&s_heroPos},
      {0xfbe2c0, (const void*)&s_moveGet},    {0x10b87a0, (const void*)&s_moveStart}, {0x10b81f0, (const void*)&s_moveEnd},
      {0x10b7370, (const void*)&s_meleeCfg},  {0x11389b0, (const void*)&s_aimA},     {0x11387d0, (const void*)&s_aimB},
      {0x19411e0, (const void*)&s_var},       {0x1941180, (const void*)&s_var2},     {0x3514e50, (const void*)&s_f5c8},
      {0x3509be0, (const void*)&s_moverFace}, {0x35145b0, (const void*)&s_moverMove}, {0x35206b0, (const void*)&s_flag80},
      {0x351fc80, (const void*)&s_flag80Off}, {0xafa480, (const void*)&s_focus},     {0xafa4a0, (const void*)&s_focusOff},
      {0xf194a0, (const void*)&s_c310},       {0xf2b350, (const void*)&s_c140},      {0xf2b220, (const void*)&s_c140Off},
      {0x1161fd0, (const void*)&s_c260},      {0x29bea20, (const void*)&s_compA},    {0x29bd860, (const void*)&s_compB},
      {0xa49560, (const void*)&s_aware},      {0x62a240, (const void*)&s_strikeOn},  {0x62a1a0, (const void*)&s_strikeOff},
      {0x29ba530, (const void*)&s_isA},       {0x29bd730, (const void*)&s_release},  {0x29bd7b0, (const void*)&s_handle},
      {0x28cb150, (const void*)&s_restart},   {0x28ce990, (const void*)&s_tag},      {0x28ce590, (const void*)&s_rate},
      {0x28c7080, (const void*)&s_request},   {0x28cc750, (const void*)&s_gtime},    {0x28cc330, (const void*)&s_gdur},
      {0x28ccad0, (const void*)&s_root},      {0x3256ed0, (const void*)&s_clipEvent}, {0x3256990, (const void*)&s_classDur},
      {0x28d2480, (const void*)&s_handleGet}, {0x28b6720, (const void*)&s_registry}, {0x28db0d0, (const void*)&s_tagA},
      {0x28daca0, (const void*)&s_tagB},      {0x28cc2b0, (const void*)&s_startTime}, {0x28cd810, (const void*)&s_ready},
      {0x28cc1a0, (const void*)&s_has},       {0x28ce660, (const void*)&s_setTime},  {0x3257000, (const void*)&s_range},
      {0x425ee0, (const void*)&s_motion},     {0x28c8f30, (const void*)&s_gface},    {0xfb9650, (const void*)&s_stance},
      {0xfbb0a0, (const void*)&s_stanceSet},  {0xfb94e0, (const void*)&s_user8},     {0x1160dc0, (const void*)&s_faceReset},
      {0x1160dd0, (const void*)&s_faceRange}, {0x11618b0, (const void*)&s_faceTo},   {0x10de410, (const void*)&s_tvalid},
      {0x10d2f20, (const void*)&s_collEntry}, {0x10d7780, (const void*)&s_collTouch}, {0x1032b30, (const void*)&s_mgrStop},
      {0x1032d80, (const void*)&s_near},      {0x1032d70, (const void*)&s_far},      {0x11602a0, (const void*)&s_locEnt},
      {0x1161370, (const void*)&s_locAtt},    {0x1032ed0, (const void*)&s_side},     {0x1161030, (const void*)&s_setAtt},
      {0x1160ea0, (const void*)&s_setEJ},     {0x1160f00, (const void*)&s_setJ},     {0x1160d50, (const void*)&s_locNew1},
      {0x11610d0, (const void*)&s_locNew2},   {0x1161130, (const void*)&s_locNew3},  {0xfdd920, (const void*)&s_wamActive},
      {0xfc5590, (const void*)&s_queryInit},  {0xfc7740, (const void*)&s_query},     {0xfc8c70, (const void*)&s_follow},
      {0xfddcd0, (const void*)&s_sub},        {0x1032080, (const void*)&s_mgrDesc},  {0x28a42c0, (const void*)&s_mgrAdd},
      {0x115fa80, (const void*)&s_locPt},     {0x1160f90, (const void*)&s_locSetPt}, {0x1032f00, (const void*)&s_mgrLoc},
      {0x69a440, (const void*)&s_yankHit},    {0x29ba730, (const void*)&s_heroHandle}, {0x2c00900, (const void*)&s_sweep},
      {0x2bcdee0, (const void*)&s_filter},    {0x2bd6cd0, (const void*)&s_filter},   {0x2bd6bc0, (const void*)&s_filterActor},
      {0x2bd6b90, (const void*)&s_filter},    {0x2beea10, (const void*)&s_getResult}, {0x2bf1960, (const void*)&s_normal},
      {0x2a3eea0, (const void*)&s_msgHero},   {0x2a3f080, (const void*)&s_msgTarget}, {0x2ffddb0, (const void*)&s_msgCopy},
      {0xbe0e90, (const void*)&s_pktLine},    {0xbe0df0, (const void*)&s_pktPlain},  {0x3425e70, (const void*)&s_pktTag},
      {0x3533c10, (const void*)&s_platPt},    {0x3533ae0, (const void*)&s_platDir},  {0x145a970, (const void*)&s_ground},
      {0xafa230, (const void*)&s_cushion},    {0xf0c660, (const void*)&s_slopeHold}, {0xf0cb50, (const void*)&s_slopeSet},
      {0x3505f00, (const void*)&s_msgType},   {0x3093b20, (const void*)&s_field},    {0x35051c0, (const void*)&s_read},
  };
  for (auto [a, fn] : patches) o.exe.patch_jump(a, fn);
  c.moverVt[0x80 / 8] = (const void*)&s_moverVel;
  c.hstVt[0x40 / 8] = (const void*)&s_moveIsA;
  put64(c.mover, c.moverVt);
  put64(c.hst, c.hstVt);
  put64(c.move + 0x90, c.action);
  put64(c.move + 0x98, c.action + 0x200);
  put64(c.action + 0x258, c.hst);

  WlfGlobals g{o.exe.ref<float>(0x99e8078), o.exe.ref<float>(0x99e807c), o.exe.ref<float>(0x99c190c)};
  uint32_t& frameG = o.exe.ref<uint32_t>(0xc10e6f4);
  using Fn1 = MSABI void (*)(void*);
  using Fn2 = MSABI void (*)(void*, const void*);
  using FnU = MSABI void (*)(void*, float);
  auto o_init = o.fn<Fn1>(0x1286630);
  auto o_enter = o.fn<Fn2>(0x1286710);
  auto o_exit = o.fn<Fn2>(0x1286c20);
  auto o_event = o.fn<Fn2>(0x1286e00);
  auto o_update = o.fn<FnU>(0x12897d0);
  const char* names[] = {"vf10", "OnEnter", "update", "OnExit", "TargetAction", "YankReaction"};
  int counts[6] = {};
  for (int i = 0; i < n; ++i) {
    // ---- a random state
    std::memset(c.proc, 0, sizeof c.proc);
    for (size_t w = 0x100; w < sizeof c.proc; w += 4) put<uint32_t>(c.proc + w, uint32_t(r.next()));
    auto pf = [&](size_t off, float lo, float hi) { put<float>(c.proc + off, pick(r, lo, hi)); };
    pf(0x104, 0, 10);
    c.proc[0x100] = r.chance(70) ? uint8_t(r.next() % 2) : uint8_t(r.next());
    put<uint32_t>(c.proc + 0x10c, uint32_t(r.next() % 3));
    for (size_t off : {0x118, 0x11c, 0x120, 0x154, 0x158, 0x15c, 0x180, 0x184, 0x188, 0x18c, 0x190, 0x194})
      pf(off, -1, 1);
    for (size_t off : {0x160, 0x164, 0x168}) put<float>(c.proc + off, r.chance(20) ? 0.0f : pick(r, -50, 50));
    for (size_t off : {0x198, 0x19c, 0x1a0, 0x1a4, 0x1a8, 0x1ac}) pf(off, -20, 20);
    for (size_t off : {0x178, 0x17c, 0x1b8, 0x1d0, 0x1d4}) pf(off, -0.5f, 2);
    for (size_t off : {0x1b0, 0x1b4, 0x1bc, 0x1c0, 0x1c4}) pf(off, -10, 10);
    put<uint32_t>(c.proc + 0x110, uint32_t(r.next() % 4)), put<uint32_t>(c.proc + 0x114, uint32_t(r.next() % 4));
    put<uint32_t>(c.proc + 0x124, r.chance(70) ? 5 : r.chance(50) ? 9 : 0);
    put<uint32_t>(c.proc + 0x128, r.chance(70) ? 6 : 0);
    put<uint32_t>(c.proc + 0x12c, uint32_t(r.next() % 8));
    put<uint32_t>(c.proc + 0x130, r.chance(30) ? 0 : uint32_t(r.next()));
    static const uint32_t kSt[] = {0x2500434, 0x28320e0e, 0xa037459e, 0xcebd9429, 0x1234, 0};
    put<uint32_t>(c.proc + 0x138, kSt[r.next() % 6]);
    put<uint32_t>(c.proc + 0x16c, uint32_t(r.next() % 4));
    put<uint32_t>(c.proc + 0x170, uint32_t(r.next() % 0x20)), put<uint32_t>(c.proc + 0x174, uint32_t(r.next()));
    put<uint32_t>(c.proc + 0x1cc, r.chance(50) ? 0 : uint32_t(r.next()));
    put<uint32_t>(c.proc + 0x150, r.chance(50) ? 0 : uint32_t(r.next()));
    put64(c.proc, (const void*)(img() + 0x544e648));
    put64(c.proc + 0x10, c.actor[0]);
    put64(c.proc + 0xf0, c.cache);
    // ---- the world
    std::memset(c.cache, 0, sizeof c.cache);
    put64(c.cache + 0x50, c.graph), put64(c.cache + 0xf8, c.mover), put64(c.cache + 0x130, r.chance(85) ? c.coll : nullptr);
    put64(c.cache + 0x138, c.rproc), put64(c.cache + 0x140, c.c140), put64(c.cache + 0x178, c.mgr);
    put64(c.cache + 0x1f0, c.c1f0), put64(c.cache + 0x1f8, c.c1f8), put64(c.cache + 0x208, c.picker);
    put64(c.cache + 0x260, r.chance(50) ? c.c260 : nullptr), put64(c.cache + 0x310, r.chance(50) ? c.c310 : nullptr);
    put64(c.cache + 0xb8, r.chance(40) ? c.cb8 : nullptr), put64(c.cache + 0x100, r.chance(20) ? c.plat : nullptr);
    for (size_t w = 0; w < sizeof c.cfg; w += 4) put<float>(c.cfg + w, pick(r, -1, 3));
    put<uint32_t>(c.cfg + 0x840 + 0xa0, uint32_t(r.next() % 3)), put<uint32_t>(c.cfg + 0x9a0 + 0xa0, uint32_t(r.next() % 3));
    put<uint32_t>(c.cfg + 0x840 + 0x20 + 0x60, uint32_t(r.next() % 3)), put<uint32_t>(c.cfg + 0x9a0 + 0x20 + 0x60, uint32_t(r.next() % 3));
    for (auto& v : c.variants) {
      for (size_t w = 0; w < sizeof v; w += 4) put<float>(v + w, pick(r, -1, 3));
      put<uint32_t>(v + 0x20, r.chance(50) ? 0 : 1);
      put<uint32_t>(v + 0x28 + 0x60, uint32_t(r.next() % 3));
    }
    for (size_t w = 0; w < 0x780; w += 4) put<float>(c.mover + w, pick(r, -5, 5));
    put64(c.mover, c.moverVt);
    c.mover[0x89] = r.chance(70) ? 0 : 1;
    for (int a = 0; a <= kTargets; a++) {
      c.hasMat[a] = a ? true : r.chance(90);
      for (int w = 0; w < 4; w++) c.mat[a].r[w] = {pick(r, -1, 1), pick(r, -1, 1), pick(r, -1, 1), 0};
      c.mat[a].r[3] = {pick(r, -50, 50), pick(r, -10, 10), pick(r, -50, 50), 1};
      put64(c.actor[a], c.hasMat[a] ? &c.mat[a] : nullptr);
      put<uint16_t>(c.actor[a] + 0x88, r.chance(50) ? 0 : 2);
      put<uint16_t>(c.actor[a] + 8, uint16_t(a + 1)), put<uint32_t>(c.actor[a] + 0xc, uint32_t(a * 0x1111 + 3));
      for (int s = 0; s < 8; s++) {
        c.hasComp[a][s] = r.chance(55);
        for (size_t w = 0; w < 0x80; w += 4) put<uint32_t>(c.comps[a][s] + w, uint32_t(r.next()));
      }
      put<uint32_t>(c.comps[a][0] + 0x1c, 6);
    }
    for (auto& id : c.resolve) id = r.chance(35) ? -1 : int(1 + r.next() % kTargets);
    c.idOf = uint32_t(r.next() % 8);
    c.awareHandle = 6, c.mgrHandle = r.chance(80) ? 5 : 9;
    c.moveExists = r.chance(60), c.moveLF = r.chance(50), c.aimA = r.chance(40), c.aimB = r.chance(40);
    c.user8 = r.chance(30), c.tvalid = r.chance(70), c.hasEntry = r.chance(70), c.mgrResolves = r.chance(80);
    c.nearOk = r.chance(70), c.farOk = r.chance(70), c.locAtt = r.chance(50), c.side[0] = r.chance(40);
    c.side[1] = r.chance(40), c.wamActive = r.chance(60), c.queryOk = r.chance(60), c.hasSub = r.chance(60);
    c.yankHit = r.chance(50), c.slopeHold = r.chance(50), c.reqHas = r.chance(40), c.ready = r.chance(70);
    c.entry = r.chance(70), c.msgTargetOk = r.chance(80);
    for (auto& b : c.isA) b = r.chance(25);
    for (int s = 0; s < 2; s++) c.sweepRes[s] = r.chance(60), c.sweepCount[s] = r.chance(70), c.normal[s] = vec(r, 1);
    c.frame = frameG = uint32_t(r.next() % 1000);
    put<uint32_t>(c.manager + 0xc0, r.chance(40) ? 0 : 1 + uint32_t(r.next() % 2));
    put<uint32_t>(c.manager + 0xc4, uint32_t(r.next() % 1000));
    for (size_t w = 0; w < 0x100; w += 4) c.collEnt[w] = r.chance(50) ? 1 : 0;
    c.hst[0x2c] = uint8_t(r.next());
    put<uint32_t>(c.action + 0x200 + 0x14, r.chance(50) ? 0 : uint32_t(r.next()));
    c.stance = kSt[r.next() % 6], c.c260n = uint32_t(r.next() % 4), c.locEnt = uint32_t(r.next() % 8);
    c.queryMove = uint32_t(r.next() % 5), c.followMove = uint32_t(r.next()), c.subLoc = uint32_t(r.next());
    c.sweepNext = 100 + uint32_t(r.next() % 50);
    c.tis = pick(r, -0.1f, 3), c.tip = pick(r, -0.1f, 3), c.clock = pick(r, 0, 100), c.gtime = pick(r, -0.1f, 2);
    c.gdur = pick(r, -0.1f, 3), c.clipEv[0] = pick(r, -1, 1), c.clipEv[1] = pick(r, -1, 1), c.classDur = pick(r, -1, 2);
    c.startTime = pick(r, -1, 2), c.range = pick(r, -1, 2), c.cushionScale = pick(r, 0, 1);
    for (auto& v : c.root) v = r.chance(50) ? 0.0f : pick(r, -0.01f, 0.01f);
    c.root[4] = r.chance(50) ? 1.0f : pick(r, 0.5f, 1.5f);
    for (auto& v : c.motion) v = pick(r, -0.2f, 0.2f);
    c.heroPos = vec(r, 50), c.moverVel = vec(r, 20), c.platPt = vec(r, 50), c.platDir = vec(r, 1);
    c.ground = vec(r, 1), c.farEnd = vec(r, 50);
    c.nearV = vec(r, 50);
    // equal values for the boundary compares
    if (r.chance(10)) c.gtime = ld<float>(c.proc + 0x178);
    if (r.chance(10)) put<float>(c.proc + 0x1c4, ld<float>(c.proc + (r.chance(50) ? 0x1bc : 0x1c0)));
    if (r.chance(5)) c.tis = ld<float>(c.proc + 0x1b8);
    if (r.chance(5)) c.tip = ld<float>(c.proc + 0x178);
    // ---- one entry
    const int which = int(r.next() % 6);
    counts[which]++;
    alignas(16) uint8_t data[0x70] = {};
    for (size_t w = 0; w < 0x69; w++) data[w] = uint8_t(r.next());
    WebLineFireData& d = *reinterpret_cast<WebLineFireData*>(data);
    d.target = r.next() % 8;
    d.vel = r.chance(40) ? Vec3{0, 0, 0} : vec(r, 15);
    d.f63 = pick(r, -1, 2);
    for (auto& a : d.anim) a = r.chance(50) ? 0 : uint32_t(r.next());
    d.stance = kSt[r.next() % 6];
    const float dt = r.chance(5) ? ext(r) : r.uni(0, 0.05f);
    const int nextSel = int(r.next() % 3);
    void* next = nextSel == 0 ? nullptr : c.qbuf;
    c.msgYank = which == 5;
    for (auto& h : c.msgHas) h = r.chance(60);
    c.msgTarget = r.next() % 8, c.msgF134 = uint32_t(r.next()), c.msgMode = uint32_t(r.next() % 3);
    c.msgYankHit = uint32_t(r.next()), c.msgYankType = uint32_t(r.next() % 0x20);
    alignas(16) uint8_t moverBefore[0x800];
    std::memcpy(moverBefore, c.mover, sizeof moverBefore);
    WebLineFireProc port;
    std::memcpy(&port, c.proc, sizeof port);
    for (auto& l : c.log) l.clear();
    const uint32_t sweepStart = c.sweepNext;
    uint64_t msg[2] = {(uint64_t)(c.qbuf + (c.msgYank ? 0xd0 : 0xc0)), 0};
    switch (which) {
      case 0: o_init(c.proc); break;
      case 1: o_enter(c.proc, data); break;
      case 2: o_update(c.proc, dt); break;
      case 3: o_exit(c.proc, next); break;
      default: o_event(c.proc, msg); break;
    }
    alignas(16) uint8_t moverWant[0x800];
    std::memcpy(moverWant, c.mover, sizeof moverWant);
    std::memcpy(c.mover, moverBefore, sizeof moverBefore);
    const uint32_t sweepEnd = c.sweepNext;
    c.sweepNext = sweepStart;
    // the original wrote the processor; give the port's engine the state it reads (+0x110 / +0x114 for the sweeps)
    alignas(16) uint8_t want[0x1e0];
    std::memcpy(want, c.proc, sizeof want);
    std::memcpy(c.proc + 0x110, &port.sweep, 8);
    Port e;
    switch (which) {
      case 0: WlfInitProcessor(port, e); break;
      case 1: WlfOnEnter(port, d, g, e); break;
      case 2: WlfUpdate(port, dt, g, e); break;
      case 3: WlfOnExit(port, uint64_t(next), e); break;
      case 4: {
        WlfTargetMsg m{};
        m.hasTarget = c.msgHas[0], m.target = c.msgTarget, m.hasF134 = c.msgHas[1], m.f134 = c.msgF134;
        m.hasAttach = c.msgHas[2], m.hasMode = c.msgHas[3], m.mode = c.msgMode;
        WlfTargetAction(port, m, e);
        break;
      }
      case 5: WlfYankReaction(port, c.msgHas[0] ? &c.msgYankHit : nullptr, c.msgHas[1] ? &c.msgYankType : nullptr, e); break;
    }
    (void)sweepEnd;
    std::memcpy(c.proc, want, sizeof want);
    const uint8_t* pb = reinterpret_cast<const uint8_t*>(&port);
    k.eq_bytes({pb + 0x100, 0xe0}, {want + 0x100, 0xe0}, names[which], i);
    k.eq_bytes(c.log[0], c.log[1], "calls", i);
    k.eq_bytes({c.mover + 0x77c, 4}, {moverWant + 0x77c, 4}, "mover +0x77c", i);
    k.eq_bytes({c.mover + 0x154, 4}, {moverWant + 0x154, 4}, "mover +0x154", i);
    if (getenv("DBG") && (c.log[0] != c.log[1] || std::memcmp(pb + 0x100, want + 0x100, 0xe0)) && k.failed < 6) {
      std::fprintf(stderr, "case %d %s\n", i, names[which]);
      for (int w = 0; w < 2; w++) {
        for (size_t q = 0; q < c.log[w].size(); q++) std::fprintf(stderr, "%02x", c.log[w][q]);
        std::fprintf(stderr, "\n");
      }
      for (int q = 0x100; q < 0x1e0; q += 4)
        if (std::memcmp(pb + q, want + q, 4))
          std::fprintf(stderr, "  +%03x got %08x want %08x\n", q, ld<uint32_t>(pb + q), ld<uint32_t>(want + q));
    }
  }
  for (int w = 0; w < 6; w++) std::fprintf(stderr, "%s: %d cases\n", names[w], counts[w]);
  return k.report();
}
