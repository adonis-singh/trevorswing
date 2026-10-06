// Oracle test of HeroStateRoll and HeroStateRollLocal (port/state/roll.cpp) on random states, requests, entries,
// targets and callee answers. From Spider-Man2.exe as they are: the processor's vf10 0x12fa420, OnEnter 0x12fa4d0,
// OnExit 0x12fad30, vf15 0x12fac50, the recovery batch 0x12fafc0 (one processor), the motion 0x12fbdc0, the hit
// reaction 0x12fb420 and the WebFX handler 0x12fb9f0; the driver's OnEnter 0x12fcac0, CheckTransitions 0x12fcf70,
// OnExit 0x12fd3e0, the clip config 0x12fdb30, the window 0x12fd8f0, the motion 0x12fe000, the action batch 0x12fd610
// (one driver) and the update message 0x12fde60. Run real: the facing 0x12fb650 / 0x12fb230, the direction tag
// 0x119ed90 / 0x119e950, BasisFromDirection(Y), EngineCos, 0x35064d0, Rotate 0x31297d0, MoveTowards, the
// trajectory reset 0x1456130, the transition window 0x1456b20 / 0x1456a40 / 0x1456ab0 / 0x14568e0 / 0x14563b0 (mode B
// global 0xb220430 random), 0x1134ec0 and the empty vf20 / vf19; every other callee (the TM's, the macro's, the
// mover's and the aim's virtuals included) is a logging stub. Compares the call logs, the results, the processor /
// driver bytes and the cache objects they write. DUMP=1 prints the first differing pair of logs.
// Usage: state_roll_oracle <recordings dir> <test set file> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <vector>

#include "msm2/state_roll.h"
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
} r(11);

// No denormals: the game runs with flush-to-zero, so the values it computes never are.
float ext() {
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 0.5f, 4.0f, 1e30f, -1e30f, INFINITY, -INFINITY, NAN};
  return k[r.next() % 11];
}
float val(float a, float b) { return r.chance(3) ? ext() : r.uni(a, b); }
Vec3 vec(float a, float b) { return {val(a, b), val(a, b), val(a, b)}; }
Vec3 unit() {
  const float x = r.uni(-1, 1), y = r.chance(70) ? 0.0f : r.uni(-1, 1), z = r.uni(-1, 1);
  const float l = std::sqrt(x * x + y * y + z * z);
  return l > 1e-3f ? Vec3{x / l, y / l, z / l} : Vec3{0.0f, 0.0f, 1.0f};
}
uint32_t fb(float f) { return __builtin_bit_cast(uint32_t, f); }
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

enum Call : uint32_t {
  kInit = 1, kMacroSet, kProcFlags, kActorFlagSet, kFxStart, kStateEnter, kGround, kRestart, kSetVar, kHandleLive,
  kHandleId, kDirToWorld, kEvent, kPlace, kCacheB8, kEntity, kRequest, kActorValue, kSetRate, kLookup, kClipStarted,
  kSetTime, kGraphTag, kGroupSet, kGroupTransition, kCounter, kDodgeStart, kFind, kBlock, kLimits, kInvuln,
  kHandleGet, kWingsuit, kDecodeBegin, kDecode, kCacheD0, kListen, kBaseExit, kFxStop, kActorFlagClear, kMacroClear,
  kCollClear, kCollReset, kResolveHandle, kRemove, kContinue, kPelvis, kChainOff, kChainSet, kGroupReset, kGroupLeave,
  kMsgRead, kMsgBase, kHeroMsg, kNearEnd, kGraphTime, kMoverVel, kPredict, kGraphVar, kTimeInPhase, kCounterHit,
  kMeleeGet, kMeleeHit, kMeleeHand, kMeleeReact, kFxFire, kBaseEnter, kTag, kC1e8Enter, kC1e8Pos, kC208Enter, kLock,
  kTrack, kNotify, kHint, kGraphRate, kTm660, kTmVf15, kParry, kRoll, kJump, kGroundJump, kStrafe, kTimeInState,
  kPressed, kConsume, kMsgBegin, kUpdateDir, kSince, kMsgSet, kSendUpdate, kSendA, kQ1, kQ2, kQ3, kAnimTransition,
  kBaseLocalExit, kCamRelease, kC1e8Exit1, kC1e8Exit2, kC208Exit, kTrackEnd, kHintClear, kLockedTarget, kLockTime,
  kLockSet, kLockClear, kC300, kTmMinTime, kCfgBegin, kCfgFloat, kRootDelta, kRootTotal, kClipRange, kDebug,
  kMoverTurn, kTrackFacing, kFacingReq, kDropoff, kDropEdge, kAimUpdate, kAimYaw, kAimPitch, kTransLocked, kWeapon,
  kC348, kCount
};

// An entity: its transform pointer at +0, id bits at +8 / +0xc, component lists at +0x58 / +0x80 by +0x88.
struct Obj {
  const Mat4* xf;
  uint16_t idHi;
  uint8_t pad0a[2];
  uint32_t idLo;
  uint8_t pad10[0x48];
  uint8_t list58[0x28];
  uint8_t list80[8];
  uint16_t count;
  uint8_t pad8a[6];
};
static_assert(offsetof(Obj, list58) == 0x58 && offsetof(Obj, list80) == 0x80 && offsetof(Obj, count) == 0x88);

constexpr uint32_t kHashes[] = {0xcb86ef8f, 0xb37847ee, 0x7a248ff0, 0x3cb31d7d, 0x3ecc7218, 0xe3c752bb};

struct Ctx {
  std::vector<uint8_t> log[2];
  int cnt[kCount] = {};
  const uint8_t* base = nullptr;
  // objects
  alignas(16) uint8_t cache[0x360], graph[0x600], buttons[8], macro[8], cb8[8], cd0[8], cd8[8], interp[0x4a0],
      mm[0xf40], camera[0x90], c110[8], aim[8], c128[0x70], mgr[0x1d50], lock[8], c1e8[8], c208[8], c300[8], ik[8],
      c348[8], tm[8], clip[0x410], effect[8], blockComp[8], counterTarget[0x50], counterHitComp[8], stagger[0x110],
      counterRec[0x90], invRec[0x20], groupObj[8], meleeObj[8], fxEntry[8], fxPayload[8], state48[8], lockRec[0x20];
  alignas(16) mover::MoverStandard mover;
  alignas(16) Obj actor, target, owner;
  alignas(16) Mat4 actorXf, targetXf, ownerXf;
  alignas(16) DodgeGroundEntry entry;
  alignas(16) uint8_t proc[0x510], procP[0x510], drv[0x1e0], drvP[0x1e0];
  const void *macroVt[0x10] = {}, *cb8Vt[0x110] = {}, *c300Vt[0x10] = {}, *tmVt[0xe0] = {}, *moverVt[0x20] = {},
             *aimVt[0x10] = {}, *meleeVt[0x90] = {}, *fxVt[0x10] = {}, *tempVt[0x10] = {}, *procVt[0x18] = {},
             *drvVt[0x18] = {};
  // answers
  bool handleLive, targetLive, ownerLive, counterTargetFound, blockFound, counterHitFound, staggerFound, counterOk,
      fxFound, fxData, clipNull, releaseOk, group, msgMissing[6], msgRead[6], nearEnd, hit, meleeFound, meleeIsA, counterHit,
      tm660, tmAns[6], pressed, q[3], animAns, dropEdge, transLocked, weapon, trackChange, modeB;
  uint32_t handleId, stateId, graphTag, reqHandle, invHandle, stance, lockedTarget, fxDefault, fxDecoded;
  float far, actorValues[4], times[4], tis[4], since[4], ttl, rate, debug, range, cfg[4], yaw, pitch, tip, msgVals[4];
  int timeAt, tisAt, sinceAt, turnAt;
  Vec3 moverVel, rootA, rootB, actorPos, trackDir, trackFacing, faceOut;
  Quat turns[3];
  bool proc_;  // the processor's message test: msgMissing applies
} c;

void bytes(int who, const void* p, size_t n) {
  auto* b = static_cast<const uint8_t*>(p);
  c.log[who].insert(c.log[who].end(), b, b + n);
}
void L(int who, Call k, std::initializer_list<uint32_t> a = {}) {
  const uint32_t id = k;
  bytes(who, &id, 4);
  for (uint32_t v : a) bytes(who, &v, 4);
  if (who) c.cnt[k]++;
}
void need(bool b) {
  if (!b) std::abort();
}
uint32_t tag(const void* e) { return e == &c.actor ? 1 : e == &c.target ? 2 : e == &c.owner ? 3 : 0xbad; }
uint32_t idBits(const Obj& o) { return uint32_t(o.idHi & 0x7ff) << 20 | (o.idLo & 0xfffff); }
const Obj* entityOf(uint32_t id) {
  if (c.targetLive && id == idBits(c.target)) return &c.target;
  if (c.ownerLive && id == idBits(c.owner)) return &c.owner;
  return nullptr;
}
Vec3 farPoint() { return {c.far, c.far, c.far}; }
Vec3 rowOf(const Obj& o, int row) {
  const Mat4* m = o.xf ? o.xf : reinterpret_cast<const Mat4*>(c.base + 0xa019980);
  return {m->r[row].x, m->r[row].y, m->r[row].z};
}
Vec3 posOf(const Obj& o) { return o.xf ? rowOf(o, 3) : farPoint(); }
Vec3 toWorld(const Vec3& d, uint32_t id) { return {float(sf(d.z) + float(id & 7)), d.y, float(-sf(d.x))}; }
float actorValue(uint32_t h) {
  switch (h) {
    case 0xa2db0e32: return c.actorValues[0];
    case 0x85074850: return c.actorValues[1];
    case 0xa47f1d9e: return c.actorValues[2];
    default: return c.actorValues[3];
  }
}
float cfgValue(uint32_t key) {
  switch (key) {
    case 0x7452c742: return c.cfg[0];
    case 0x654cd1bc: return c.cfg[1];
    case 0x3425fd39: return c.cfg[2];
    default: return c.cfg[3];
  }
}
int slotOf(uint32_t hash) {
  for (int i = 0; i < 6; ++i)
    if (kHashes[i] == hash) return i;
  std::abort();
}
void vecLog(int who, Call k, const Vec3& v, std::initializer_list<uint32_t> more = {}) {
  L(who, k, {fb(v.x), fb(v.y), fb(v.z)});
  for (uint32_t m : more) bytes(who, &m, 4);
}
void listenLog(int who, uint64_t fn, uint64_t a, uint32_t b, uint64_t type, uint64_t d, uint32_t e) {
  L(who, kListen, {uint32_t(fn), uint32_t(a), uint32_t(a >> 32), b, uint32_t(type), uint32_t(type >> 32), uint32_t(d),
                   uint32_t(d >> 32), e});
}
void requestLog(int who, uint32_t anim, uint64_t a4, float blend, uint64_t a6) {
  L(who, kRequest, {anim, uint32_t(a4 & 0xff), fb(blend), uint32_t(a6 & 0xff)});
}
void msgSetLog(int who, uint32_t hash, const void* v, uint32_t size) {
  L(who, kMsgSet, {hash, size});
  bytes(who, v, size);
}
void trackLog(int who, uint32_t id) {
  L(who, kTrack, {id, 0x37519912u, get<uint32_t>(c.base + 0x99e8164), get<uint32_t>(c.base + 0x99e8168),
                  get<uint32_t>(c.base + 0x99e816c)});
}
void facingLog(int who, const wallrun::FacingRequest& q) {
  vecLog(who, kFacingReq, q.dir, {fb(q.max_rate), fb(q.f10), fb(q.f14), q.f18, q.f19, q.f1a});
}
void animTransitionLog(int who, const TransitionWindow& w, uint32_t allow, const uint8_t* q) {
  L(who, kAnimTransition, {allow});
  bytes(who, &w, sizeof w);
  bytes(who, q, 0x10);
  bytes(who, q + 0x14, 0x11);
  const uint8_t f25 = q[0x25] & 1;
  bytes(who, &f25, 1);
}

// ---- the original's callees ----
MSABI void s_init(void* p) { need(p == c.proc); L(1, kInit); }
MSABI void s_macroSet(void* m, uint32_t b) { need(m == c.macro); L(1, kMacroSet, {b}); }
MSABI void s_macroClear(void* m, uint32_t b) { need(m == c.macro); L(1, kMacroClear, {b}); }
MSABI void s_procFlags(void* p, uint32_t f) { need(p == c.proc); L(1, kProcFlags, {f}); }
MSABI void s_actorFlagSet(void* a, uint64_t v) { need(a == &c.actor); L(1, kActorFlagSet, {uint32_t(v & 0xff)}); }
MSABI void s_actorFlagClear(void* a, uint64_t v) { need(a == &c.actor); L(1, kActorFlagClear, {uint32_t(v & 0xff)}); }
MSABI void s_fxStart(void* f) { need(f == c.proc + 0x3b8); L(1, kFxStart); }
MSABI void s_fxStop(void* f) { need(f == c.proc + 0x3b8); L(1, kFxStop); }
MSABI void s_stateEnter(void* p, const void*) { need(p == c.proc); L(1, kStateEnter); }
MSABI const void* s_ground(void* m, int32_t type) { need(m == c.mgr); L(1, kGround, {uint32_t(type)}); return &c.entry; }
MSABI void s_restart(void* g, uint64_t a) { need(g == c.graph); L(1, kRestart, {uint32_t(a & 0xff)}); }
MSABI void s_setVar(void* g, uint32_t n, uint32_t v) { need(g == c.graph); L(1, kSetVar, {n, v}); }
MSABI bool s_handleLive(const uint8_t* h) {
  L(1, kHandleLive, {get<uint32_t>(h), get<uint32_t>(h + 4)});
  return c.handleLive;
}
MSABI uint32_t* s_handleId(const uint8_t* h, uint32_t* out) {
  L(1, kHandleId, {get<uint32_t>(h), get<uint32_t>(h + 4)});
  *out = c.handleId;
  return out;
}
MSABI Vec3* s_dirToWorld(Vec3* out, const Vec3* d, const uint32_t* id) {
  vecLog(1, kDirToWorld, *d, {*id});
  *out = toWorld(*d, *id);
  return out;
}
MSABI const uint32_t* s_stateId(void*, uint32_t*) { return &c.stateId; }
MSABI void* s_event(void* bus, uint32_t hash, uint32_t id) {
  need(bus == c.base + 0xbb51c20);
  L(1, kEvent, {hash, id});
  return c.effect;
}
MSABI void s_place(void* e, const Vec3* pos, const Mat3* b) {
  need(e == c.effect);
  vecLog(1, kPlace, *pos);
  bytes(1, b, sizeof *b);
}
MSABI void s_cacheB8(void* o) { need(o == c.cb8); L(1, kCacheB8); }
MSABI const void* s_entity(const uint32_t* id) {
  L(1, kEntity, {*id});
  return entityOf(*id);
}
MSABI const void* s_pos(const Obj* o) {
  static Vec3 far;
  if (o->xf) return &o->xf->r[3];
  far = farPoint();
  return &far;
}
MSABI uint32_t* s_request(void* g, uint32_t* out, uint32_t anim, uint64_t a4, float blend, uint64_t a6) {
  need(g == c.graph);
  requestLog(1, anim, a4, blend, a6);
  *out = c.reqHandle;
  return out;
}
MSABI float s_actorValue(void* a, uint32_t h, uint64_t z) {
  need(a == &c.actor && !(z & 0xff));
  L(1, kActorValue, {h});
  return actorValue(h);
}
MSABI void s_setRate(void* g, float v, uint32_t layer) { need(g == c.graph); L(1, kSetRate, {fb(v), layer}); }
MSABI const void* s_lookup(void* reg, uint32_t h) {
  need(reg == c.base + 0xba9da60);
  L(1, kLookup, {h});
  return c.clipNull ? nullptr : c.clip;
}
MSABI void s_clipStarted(void* a, const void* clip) { need(a == &c.actor && clip == c.clip); L(1, kClipStarted); }
MSABI void s_setTime(void* g, float t, uint32_t layer) { need(g == c.graph); L(1, kSetTime, {fb(t), layer}); }
MSABI void* s_group(void* o) { need(o == c.c110); return c.group ? c.groupObj : nullptr; }
MSABI uint32_t s_graphTag(void* g, uint32_t var) { need(g == c.graph + 0x158); L(1, kGraphTag, {var}); return c.graphTag; }
MSABI void s_groupSet(void* g, uint32_t v) { need(g == c.groupObj); L(1, kGroupSet, {v}); }
MSABI void s_groupTransition(void* g, uint32_t hash, const uint8_t* info) {
  need(g == c.groupObj);
  L(1, kGroupTransition, {hash, get<uint32_t>(info), get<uint32_t>(info + 4), get<uint32_t>(info + 8), info[0xc]});
}
MSABI const void* s_counter(void* m, uint32_t t) {
  need(m == c.mgr);
  L(1, kCounter, {t});
  return c.counterOk ? c.counterRec : nullptr;
}
MSABI void s_dodgeStart(void* m, int32_t type, uint32_t t, const Vec3* d, uint64_t one) {
  need(m == c.mgr);
  vecLog(1, kDodgeStart, *d, {uint32_t(type), t, uint32_t(one & 0xff)});
}
const void* findComp(const Obj* o, const uint8_t* cls) {
  const uint32_t rva = uint32_t(cls - c.base);
  if (rva == 0xb248220) return c.proc;  // the driver's processor lookup (unlogged: the port's Proc())
  L(1, kFind, {rva, tag(o)});
  if (rva == 0xb21c650) return c.blockFound ? c.blockComp : nullptr;
  if (rva == 0xae889d0) return c.counterTargetFound ? c.counterTarget : nullptr;
  if (rva == 0xb6b1be0) return c.counterHitFound ? c.counterHitComp : nullptr;
  if (rva == 0xb2173d0) return c.staggerFound ? c.stagger : nullptr;
  std::abort();
}
MSABI const void* s_find80(const uint8_t* list, const uint8_t* cls) {
  return findComp(reinterpret_cast<const Obj*>(list - 0x80), cls);
}
MSABI const void* s_find58(const uint8_t* list, const uint8_t* cls) {
  return findComp(reinterpret_cast<const Obj*>(list - 0x58), cls);
}
MSABI void s_block(void* comp) { need(comp == c.blockComp); L(1, kBlock); }
MSABI void s_limits(void* m, float a, float b, float d) { need(m == &c.mover); L(1, kLimits, {fb(a), fb(b), fb(d)}); }
MSABI const void* s_invuln(void* a, float x, float y, float z) {
  need(a == &c.actor);
  L(1, kInvuln, {fb(x), fb(y), fb(z)});
  return c.invRec;
}
MSABI uint32_t* s_handleGet(void* g, uint32_t* out, uint32_t z) {
  need(g == c.graph + 0x70 && z == 0);
  L(1, kHandleGet);
  *out = 0x1234;
  return out;
}
MSABI const void* s_wingsuit(void* a, const void* clip, uint32_t key) {
  need(a == &c.actor);
  L(1, kWingsuit, {key, clip == c.clip});
  return c.fxFound ? c.fxEntry : nullptr;
}
MSABI void s_tempVoid(void*) {}
MSABI uint64_t s_tempZero(void*) { return 0; }
MSABI void* s_tempCtor(uint8_t* t) {
  put(t, (const void*)c.tempVt);
  t[0x138] = uint8_t(c.fxDefault);
  return t;
}
MSABI void s_decodeBegin(void*, const void* data, uint64_t, uint64_t) { need(data == c.fxPayload + 8); L(1, kDecodeBegin); }
MSABI void s_decode(uint8_t* t, void*, uint64_t, uint64_t) {
  L(1, kDecode);
  t[0x138] = uint8_t(c.fxDecoded);
}
MSABI void s_cacheD0(void* o) { need(o == c.cd0); L(1, kCacheD0); }
MSABI void s_listen(void* p, const uint8_t* info) {
  need(p == c.proc);
  listenLog(1, get<uint64_t>(info) - (uint64_t)c.base, get<uint64_t>(info + 8), get<uint32_t>(info + 0x10),
            get<uint64_t>(info + 0x18), get<uint64_t>(info + 0x20), get<uint32_t>(info + 0x28));
}
MSABI void s_baseExit(void* p) { need(p == c.proc); L(1, kBaseExit); }
MSABI void s_collClear(void* a, uint64_t v) { need(a == &c.actor); L(1, kCollClear, {uint32_t(v & 0xff)}); }
MSABI void s_collReset(void* a) { need(a == &c.actor); L(1, kCollReset); }
MSABI const void* s_resolveHandle(const uint32_t* h) {
  L(1, kResolveHandle, {*h});
  return c.releaseOk ? c.blockComp : nullptr;
}
MSABI void s_remove(void* comp, uint64_t a) { need(comp == c.blockComp); L(1, kRemove, {uint32_t(a & 0xff)}); }
MSABI void s_continue(void* m) { need(m == c.mgr); L(1, kContinue); }
MSABI void s_pelvisOn(void* k) { need(k == c.ik); L(1, kPelvis, {1}); }
MSABI void s_pelvisOff(void* k) { need(k == c.ik); L(1, kPelvis, {0}); }
MSABI void s_chainOff(void* k, uint32_t chain, uint64_t z) { need(k == c.ik); L(1, kChainOff, {chain, uint32_t(z & 0xff)}); }
MSABI void s_chainSet(void* k, uint32_t chain, uint64_t a, uint64_t b, uint64_t d, float up, float down, uint32_t loc) {
  need(k == c.ik);
  L(1, kChainSet, {chain, uint32_t(a & 0xff), uint32_t(b & 0xff), uint32_t(d & 0xff), fb(up), fb(down), loc});
}
MSABI void s_groupReset(void* g) { need(g == c.groupObj); L(1, kGroupReset); }
MSABI void s_groupLeave(void* g, uint32_t hash, const uint8_t* info) {
  need(g == c.groupObj);
  L(1, kGroupLeave, {hash, get<uint32_t>(info), get<uint32_t>(info + 4), get<uint32_t>(info + 8), get<uint16_t>(info + 0xc)});
}
// Message fields: the slot's index byte; the processor's message may lack a field.
uint8_t slots[6] = {0, 1, 2, 3, 4, 5};
MSABI const uint8_t* s_field(const uint8_t*, uint32_t hash) {
  const int i = slotOf(hash);
  return c.proc_ && c.msgMissing[i] ? nullptr : &slots[i];
}
MSABI bool s_msgRead(void*, uint32_t slot, void* dst, uint32_t size) {
  need(slot < 6);
  L(1, kMsgRead, {kHashes[slot], size});
  if (!c.msgRead[slot]) return false;
  std::memcpy(dst, c.msgVals, size);
  return true;
}
MSABI void s_msgBase(void* p, void*, uint64_t turn) { need(p == c.proc); L(1, kMsgBase, {uint32_t(turn & 0xff)}); }
MSABI void s_heroMsg(void* p, void*) { need(p == c.proc); L(1, kHeroMsg); }
MSABI bool s_nearEnd(void* g, float w, uint32_t layer) { need(g == c.graph && layer == 0); L(1, kNearEnd, {fb(w)}); return c.nearEnd; }
MSABI float s_graphTime(void* g, uint32_t layer) {
  need(g == c.graph && layer == 0);
  L(1, kGraphTime);
  return c.times[c.timeAt++ & 3];
}
MSABI Vec3* s_moverVel(void* m, Vec3* out, uint64_t a) {
  need(m == &c.mover);
  L(1, kMoverVel, {uint32_t(a & 0xff)});
  *out = c.moverVel;
  return out;
}
MSABI bool s_predict(void* a, uint8_t* res, const Vec3* pos, const Vec3* vel, float accel, float maxTime, float radius,
                     const Vec3* up, float offset, uint32_t flags) {
  need(a == &c.actor && res == c.proc + 0x110);
  vecLog(1, kPredict, *pos, {fb(vel->x), fb(vel->y), fb(vel->z), fb(accel), fb(maxTime), fb(radius), up == nullptr,
                             fb(offset), flags});
  res[0x2a4] = c.hit;
  put(res + 0x29c, c.ttl);
  return c.hit;
}
MSABI uint32_t s_graphVar(void* g, uint32_t name) { need(g == c.graph); L(1, kGraphVar, {name}); return c.stance; }
MSABI float s_timeInPhase(void* p, uint32_t layer) { need(p == c.proc && layer == 0); L(1, kTimeInPhase); return c.tip; }
MSABI bool s_counterHit(void* comp, const void* e) { need(comp == c.counterHitComp); L(1, kCounterHit, {tag(e)}); return c.counterHit; }
MSABI void* s_meleeGet(void* o, uint64_t z) {
  need(o == c.cd8 && !(z & 0xff));
  L(1, kMeleeGet);
  return c.meleeFound ? c.meleeObj : nullptr;
}
MSABI const void* s_meleeClass(void*) { return c.base + 0x1234; }
MSABI bool s_isA(const void* ci, const void* cls) {
  need(ci == c.base + 0x1234 && cls == c.base + 0xba19e50);
  return c.meleeIsA;
}
MSABI void s_meleeHit(void* w, uint64_t a, const void* e, uint64_t b, uint32_t d) {
  need(w == c.meleeObj);
  L(1, kMeleeHit, {uint32_t(a & 0xff), tag(e), uint32_t(b), d});
}
MSABI void s_meleeHand(void* w, uint64_t b) { need(w == c.meleeObj); L(1, kMeleeHand, {uint32_t(b & 0xff)}); }
MSABI void s_meleeReact(void* w, uint64_t right, const void* e, uint32_t f4f4, uint32_t kind) {
  need(w == c.meleeObj);
  L(1, kMeleeReact, {uint32_t(right & 0xff), tag(e), f4f4, kind});
}
MSABI void s_fxFire(void* f, void*) { need(f == c.proc + 0x3b8); L(1, kFxFire); }
// driver
MSABI void s_baseEnter(void* d, const void*) { need(d == c.drv); L(1, kBaseEnter); }
uint64_t tagOf(const char* s) {
  uint64_t h = 0xcbf29ce484222325ull;
  for (; *s; ++s) h = (h ^ uint8_t(*s)) * 0x100000001b3ull;
  return h;
}
MSABI uint64_t s_tag(const char* s) {
  const uint64_t t = tagOf(s);
  L(1, kTag, {uint32_t(t), uint32_t(t >> 32)});
  return t;
}
MSABI void s_c1e8Enter(void* o) { need(o == c.c1e8); L(1, kC1e8Enter); }
MSABI const Vec3* s_actorPos(void* d) { need(d == c.drv); return &c.actorPos; }
MSABI void s_c1e8Pos(void* o, const Vec3* p) { need(o == c.c1e8); vecLog(1, kC1e8Pos, *p); }
MSABI void s_c208Enter(void* o, uint64_t a, uint64_t b, uint64_t d) {
  need(o == c.c208);
  L(1, kC208Enter, {uint32_t(a & 0xff), uint32_t(b & 0xff), uint32_t(d & 0xff)});
}
MSABI void s_lock(void* o, const void* e, uint32_t flags, float a, float b, int32_t n) {
  need(o == c.lock);
  L(1, kLock, {tag(e), flags, fb(a), fb(b), uint32_t(n)});
}
MSABI void s_track(void* o, uint32_t id, uint32_t hash, const float* a, const float* b, const float* d) {
  need(o == c.aim);
  L(1, kTrack, {id, hash, fb(*a), fb(*b), fb(*d)});
}
MSABI void s_notify(void* o, uint32_t a, uint32_t hash, uint32_t id) { need(o == c.c300); L(1, kNotify, {a, hash, id}); }
MSABI void s_hint(void* m, const Vec3* d) { need(m == c.mgr); vecLog(1, kHint, *d); }
MSABI float s_graphRate(void* g, uint32_t layer) { need(g == c.graph && layer == 0); L(1, kGraphRate); return c.rate; }
MSABI const void* s_state48(void* s) { need(s == c.state48); return c.proc; }
MSABI bool s_tm660(void* t) { need(t == c.tm); L(1, kTm660); return c.tm660; }
MSABI bool s_tmVf15(void* t) { need(t == c.tm); L(1, kTmVf15); return c.tmAns[0]; }
MSABI bool s_parry(void* t, uint64_t a) { need(t == c.tm); L(1, kParry, {uint32_t(a & 0xff)}); return c.tmAns[1]; }
MSABI bool s_roll(void* t, float w, const Vec3* d, uint32_t flags) {
  need(t == c.tm);
  L(1, kRoll, {fb(w), d == nullptr, flags});
  return c.tmAns[2];
}
MSABI bool s_jump(void* t, float w, const Vec3* d, uint64_t kind, uint32_t flags, const void* data, const void* ent,
                  float minT, int32_t type) {
  need(t == c.tm);
  vecLog(1, kJump, *d, {fb(w), uint32_t(kind & 0xff), flags, data == nullptr, ent == nullptr, fb(minT), uint32_t(type)});
  return c.tmAns[3];
}
MSABI bool s_groundJump(void* t, uint64_t a, uint32_t b, const void* d, const void* e, float w) {
  need(t == c.tm);
  L(1, kGroundJump, {uint32_t(a & 0xff), b, d == nullptr, e == nullptr, fb(w)});
  return c.tmAns[4];
}
MSABI bool s_strafe(void* t, const uint8_t* data) {
  need(t == c.tm);
  L(1, kStrafe);
  bytes(1, data, 2), bytes(1, data + 4, 6), bytes(1, data + 0xc, 0xa);  // 0x1134ec0 leaves +2, +3, +0xa, +0xb
  return c.tmAns[5];
}
MSABI float s_timeInState(void* d) { need(d == c.drv); L(1, kTimeInState); return c.tis[c.tisAt++ & 3]; }
MSABI bool s_pressed(void* b, uint32_t id, float w, uint64_t a, uint64_t d) {
  need(b == c.buttons);
  L(1, kPressed, {id, fb(w), uint32_t(a & 0xff), uint32_t(d & 0xff)});
  return c.pressed;
}
MSABI void s_consume(void* b, uint32_t id, float w, uint64_t a, uint64_t d) {
  need(b == c.buttons);
  L(1, kConsume, {id, fb(w), uint32_t(a & 0xff), uint32_t(d & 0xff)});
}
MSABI void s_msgBegin(uint8_t* buffer, uint32_t zero, uint32_t size) {
  need(zero == 0 && size == 0x20);
  const uint64_t t = get<uint64_t>(buffer - 0x410);
  L(1, kMsgBegin, {uint32_t(t), uint32_t(t >> 32)});
}
MSABI void s_updateDir(void*, void* a, void* d) { need(a == &c.actor && !d); L(1, kUpdateDir); }
MSABI float s_since(void* d) { need(d == c.drv); L(1, kSince); return c.since[c.sinceAt++ & 3]; }
MSABI void s_msgSet(void*, uint32_t slot, const void* v, uint32_t size) { need(slot < 6); msgSetLog(1, kHashes[slot], v, size); }
MSABI void s_sendUpdate(void* d, void*) { need(d == c.drv); L(1, kSendUpdate); }
MSABI void s_sendA(void* d, void*) { need(d == c.drv); L(1, kSendA); }
MSABI bool s_q1(void* o) { need(o == c.cd8); L(1, kQ1); return c.q[0]; }
MSABI bool s_q2(void* o) { need(o == c.cd8); L(1, kQ2); return c.q[1]; }
MSABI bool s_q3(void* o) { need(o == c.cd8); L(1, kQ3); return c.q[2]; }
MSABI bool s_animTransition(void* d, const TransitionWindow* w, uint32_t allow, const uint8_t* q) {
  need(d == c.drv);
  animTransitionLog(1, *w, allow, q);
  return c.animAns;
}
MSABI void s_baseLocalExit(void* d) { need(d == c.drv); L(1, kBaseLocalExit); }
MSABI void s_camRelease(void* o, uint64_t a, uint64_t b, uint64_t d) {
  need(o == c.camera);
  L(1, kCamRelease, {uint32_t(a & 0xff), uint32_t(b & 0xff), uint32_t(d & 0xff)});
}
MSABI void s_c1e8Exit1(void* o) { need(o == c.c1e8); L(1, kC1e8Exit1); }
MSABI void s_c1e8Exit2(void* o) { need(o == c.c1e8); L(1, kC1e8Exit2); }
MSABI void s_c208Exit(void* o) { need(o == c.c208); L(1, kC208Exit); }
MSABI void s_trackEnd(void* o) { need(o == c.aim); L(1, kTrackEnd); }
MSABI void s_hintClear(void* m) { need(m == c.mgr); L(1, kHintClear); }
MSABI const uint32_t* s_lockedTarget(void* o, uint32_t*, uint64_t one) {
  need(o == c.lock);
  L(1, kLockedTarget, {uint32_t(one & 0xff)});
  return &c.lockedTarget;
}
MSABI const void* s_lockTime(void* o) { need(o == c.lock); L(1, kLockTime); return c.lockRec; }
MSABI void s_lockSet(void* o, float t) { need(o == c.lock); L(1, kLockSet, {fb(t)}); }
MSABI void s_lockClear(void* o, uint32_t f) { need(o == c.lock); L(1, kLockClear, {f}); }
MSABI void s_c300(void* o, uint32_t a, float b) { need(o == c.c300); L(1, kC300, {a, fb(b)}); }
MSABI void s_tmMinTime(void* t, float v) { need(t == c.tm); L(1, kTmMinTime, {fb(v)}); }
MSABI void* s_cfgBegin(void* cfg, void* a, const void* clip, float start, float end) {
  need(a == &c.actor);
  L(1, kCfgBegin, {clip == c.clip, fb(start), fb(end)});
  return cfg;
}
MSABI float s_cfgFloat(void*, uint32_t key) { L(1, kCfgFloat, {key}); return cfgValue(key); }
MSABI uint8_t* s_rootDelta(void* g, uint8_t* out, float t0, float t1) {
  need(g == c.graph);
  L(1, kRootDelta, {fb(t0), fb(t1)});
  std::memset(out, 0x55, 0x20);
  put(out + 0x14, c.rootA);
  return out;
}
MSABI uint8_t* s_rootTotal(void* g, uint8_t* out) {
  need(g == c.graph);
  L(1, kRootTotal);
  std::memset(out, 0x66, 0x20);
  put(out + 0x14, c.rootB);
  return out;
}
MSABI float s_clipRange(void* a, const void* clip, uint32_t key) {
  need(a == &c.actor);
  L(1, kClipRange, {key, clip == c.clip});
  return c.range;
}
MSABI float s_debug(const void* t, uint32_t key) { need(t == c.base + 0x9f97420); L(1, kDebug, {key}); return c.debug; }
MSABI Quat* s_moverTurn(void* m, Quat* q) {
  need(m == &c.mover);
  L(1, kMoverTurn);
  *q = c.turns[c.turnAt++ % 3];
  return q;
}
MSABI void s_trackFacing(void* a, Vec3* d, Vec3* f, uint64_t x, uint64_t y, uint64_t z, uint64_t w, float k, uint64_t v) {
  need(a == &c.actor);
  vecLog(1, kTrackFacing, *d, {fb(f->x), fb(f->y), fb(f->z), uint32_t(x & 0xff), uint32_t(y), uint32_t(z),
                                uint32_t(w & 0xff), fb(k), uint32_t(v)});
  if (c.trackChange) *d = c.trackDir, *f = c.trackFacing;
}
MSABI bool s_facingReq(void* g, Vec3* out, const wallrun::FacingRequest* q) {
  need(g == c.graph);
  facingLog(1, *q);
  *out = c.faceOut;
  return true;
}
MSABI void s_dropoff(void* a, const Vec3* d) { need(a == &c.actor); vecLog(1, kDropoff, *d); }
MSABI bool s_dropEdge(void* a, float* dist, float* h, float x, float y) {
  need(a == &c.actor);
  L(1, kDropEdge, {fb(x), fb(y)});
  *dist = 3.0f, *h = 4.0f;
  return c.dropEdge;
}
MSABI void s_aimUpdate(void* o, uint64_t a) { need(o == c.aim); L(1, kAimUpdate, {uint32_t(a & 0xff)}); }
MSABI float s_aimYaw(void* o) { need(o == c.aim); L(1, kAimYaw); return c.yaw; }
MSABI float s_aimPitch(void* o) { need(o == c.aim); L(1, kAimPitch); return c.pitch; }
MSABI bool s_transLocked(void* o) { need(o == c.cb8); L(1, kTransLocked); return c.transLocked; }
MSABI bool s_weapon(void* o) { need(o == c.cd0); L(1, kWeapon); return c.weapon; }
MSABI void* s_c348Ctor(uint8_t* s) { std::memset(s, 0, 8); return s; }
MSABI void* s_memset(void* d, int v, size_t n) { return std::memset(d, v, n); }  // the import thunk 0x506fc05
MSABI void s_c348(void* o, const uint8_t* s) { need(o == c.c348); L(1, kC348, {s[4], s[5], s[6]}); }

// ---- the port's side ----
struct Port final : RollProcCalls, RollDriverCalls {
  // processor
  void InitProcessor() override { L(0, kInit); }
  void MacroSet(uint32_t b) override { L(0, kMacroSet, {b}); }
  void ProcFlags(uint32_t f) override { L(0, kProcFlags, {f}); }
  void ActorFlagSet() override { L(0, kActorFlagSet, {1}); }
  void MoverRollSet() override { c.mover.flags2 |= 0x80000; }
  void FxStart() override { L(0, kFxStart); }
  void StateOnEnter() override { L(0, kStateEnter); }
  const DodgeGroundEntry& GroundEntry(int32_t type) override { L(0, kGround, {uint32_t(type)}); return c.entry; }
  void GraphRestart() override { L(0, kRestart, {0}); }
  void SetGraphVar(uint32_t n, uint32_t v) override { L(0, kSetVar, {n, v}); }
  const mover::MoverStandard& Mover() override { return c.mover; }
  bool HandleLive(const uint8_t* h) override {
    L(0, kHandleLive, {get<uint32_t>(h), get<uint32_t>(h + 4)});
    return c.handleLive;
  }
  uint32_t HandleId(const uint8_t* h) override {
    L(0, kHandleId, {get<uint32_t>(h), get<uint32_t>(h + 4)});
    return c.handleId;
  }
  Vec3 DirToWorld(const Vec3& d, uint32_t id) override {
    vecLog(0, kDirToWorld, d, {id});
    return toWorld(d, id);
  }
  void RollEffect(const Mat3& b) override {
    L(0, kEvent, {0xaf820ebb, c.stateId});
    vecLog(0, kPlace, posOf(c.actor));
    bytes(0, &b, sizeof b);
  }
  bool HasCacheB8() override { return get<void*>(c.cache + 0xb8) != nullptr; }
  void CacheB8() override { L(0, kCacheB8); }
  const void* Entity(uint32_t id) override {
    L(0, kEntity, {id});
    return entityOf(id);
  }
  Vec3 Forward() override { return rowOf(c.actor, 2); }
  Vec3 Position() override { return posOf(c.actor); }
  Vec3 EntityPos(const void* e) override { return posOf(*static_cast<const Obj*>(e)); }
  uint32_t GraphRequest(uint32_t anim) override {
    requestLog(0, anim, 0, -1.0f, 0);
    return c.reqHandle;
  }
  float ActorValue(uint32_t h) override {
    L(0, kActorValue, {h});
    return actorValue(h);
  }
  void SetRate(float v) override { L(0, kSetRate, {fb(v), 0}); }
  void ClipStarted(uint32_t h) override {
    L(0, kLookup, {h});
    L(0, kClipStarted);
  }
  void SetClipTime(float t) override { L(0, kSetTime, {fb(t), 0}); }
  uint64_t Group() override { return c.group ? (uint64_t)c.groupObj : 0; }
  uint32_t GraphTag(uint32_t var) override { L(0, kGraphTag, {var}); return c.graphTag; }
  void GroupSet(uint64_t, uint32_t v) override { L(0, kGroupSet, {v}); }
  void GroupTransition(uint64_t, uint32_t hash) override { L(0, kGroupTransition, {hash, c.stateId, 4, 0, 1}); }
  bool CounterRecord(uint32_t t) override {
    L(0, kCounter, {t});
    return c.counterOk && (get<uint32_t>(c.counterRec + 0x88) >> 3 & 1);
  }
  void DodgeStart(int32_t type, uint32_t t, const Vec3& d) override { vecLog(0, kDodgeStart, d, {uint32_t(type), t, 1}); }
  void BlockComponent() override {
    L(0, kFind, {0xb21c650, 1});
    if (c.blockFound) L(0, kBlock);
  }
  void MoverLimits(float a, float b, float d) override { L(0, kLimits, {fb(a), fb(b), fb(d)}); }
  uint32_t Invulnerability(float x, float y, float z) override {
    L(0, kInvuln, {fb(x), fb(y), fb(z)});
    return get<uint32_t>(c.invRec + 0x1c);
  }
  bool ClipFx(uint8_t* right) override {
    L(0, kHandleGet);
    L(0, kLookup, {0x1234});
    L(0, kWingsuit, {0xfa7a879d, 1});
    if (!c.fxFound) return false;
    if (c.fxData) {
      L(0, kDecodeBegin);
      L(0, kDecode);
      *right = uint8_t(c.fxDecoded);
    } else {
      *right = uint8_t(c.fxDefault);
    }
    return true;
  }
  void MoverManagerF30() override { c.mm[0xf30] = 1; }
  bool HasCacheD0() override { return get<void*>(c.cache + 0xd0) != nullptr; }
  void CacheD0() override { L(0, kCacheD0); }
  void ListenFx() override { listenLog(0, 0x12fb9f0, 0, 0, get<uint64_t>(c.base + 0xba79ee8), 0, 0x10101); }
  void BaseOnExit() override { L(0, kBaseExit); }
  void FxStop() override { L(0, kFxStop); }
  bool HasGraph() override { return get<void*>(c.cache + 0x50) != nullptr; }
  void ActorFlagClear() override { L(0, kActorFlagClear, {1}); }
  bool HasMacro() override { return get<void*>(c.cache + 0xa8) != nullptr; }
  void MacroClear(uint32_t b) override { L(0, kMacroClear, {b}); }
  bool HasMover() override { return get<void*>(c.cache + 0xf8) != nullptr; }
  void MoverRollClear() override { c.mover.flags2 &= ~0x80000u; }
  void CollisionScaleClear() override { L(0, kCollClear, {1}); }
  void CollisionScaleReset() override { L(0, kCollReset); }
  void Release(uint32_t h) override {
    L(0, kResolveHandle, {h});
    if (c.releaseOk) L(0, kRemove, {0});
  }
  bool HasDodgeManager() override { return get<void*>(c.cache + 0x168) != nullptr; }
  void DodgeContinue() override { L(0, kContinue); }
  bool HasIk() override { return get<void*>(c.cache + 0x318) != nullptr; }
  void IkPelvis(bool on) override { L(0, kPelvis, {on}); }
  void IkChainOff(uint32_t chain) override { L(0, kChainOff, {chain, 0}); }
  void IkChainSet(uint32_t chain) override { L(0, kChainSet, {chain, 1, 1, 0, fb(0.45f), fb(0.45f), 0}); }
  void GroupReset(uint64_t) override { L(0, kGroupReset); }
  void GroupLeave(uint64_t, uint32_t hash) override { L(0, kGroupLeave, {hash, 0, 4, 0, 0x101}); }
  void Event(uint32_t hash) override { L(0, kEvent, {hash, c.stateId}); }
  bool MessageField(uint32_t hash, void* dst, uint32_t size) override {
    const int i = slotOf(hash);
    if (c.msgMissing[i]) return false;
    L(0, kMsgRead, {hash, size});
    if (!c.msgRead[i]) return false;
    std::memcpy(dst, c.msgVals, size);
    return true;
  }
  void MessageBase(bool turn) override { L(0, kMsgBase, {turn}); }
  void HeroMessage() override { L(0, kHeroMsg); }
  bool NearEnd(float w) override { L(0, kNearEnd, {fb(w)}); return c.nearEnd; }
  float GraphTime() override { L(0, kGraphTime); return c.times[c.timeAt++ & 3]; }
  Vec3 MoverVelocity() override { L(0, kMoverVel, {1}); return c.moverVel; }
  void Predict(predict::TrajectoryResult& res, const Vec3& pos, const Vec3& vel, float accel) override {
    vecLog(0, kPredict, pos, {fb(vel.x), fb(vel.y), fb(vel.z), fb(accel), fb(1e30f), fb(0.3f), 1, fb(0.0f), 1});
    res.hit = c.hit;
    res.timeToLand = c.ttl;
  }
  uint32_t GraphVar(uint32_t name) override { L(0, kGraphVar, {name}); return c.stance; }
  float TimeInPhase() override { L(0, kTimeInPhase); return c.tip; }
  const void* CounterOwner(const void* e) override {
    L(0, kFind, {0xae889d0, tag(e)});
    if (!c.counterTargetFound) return nullptr;
    return Entity(get<uint32_t>(c.counterTarget + 0x48));
  }
  bool CounterHit(const void* e) override {
    L(0, kFind, {0xb6b1be0, 1});
    if (!c.counterHitFound) return false;
    L(0, kCounterHit, {tag(e)});
    return c.counterHit;
  }
  bool Staggered(const void* e) override {
    L(0, kFind, {0xb2173d0, tag(e)});
    return c.staggerFound && ((get<uint32_t>(c.stagger + 0x108) | get<uint32_t>(c.stagger + 0x10c)) >> 14 & 1);
  }
  void* Melee() override {
    if (!get<void*>(c.cache + 0xd8)) return nullptr;
    L(0, kMeleeGet);
    return c.meleeFound && c.meleeIsA ? c.meleeObj : nullptr;
  }
  void MeleeHit(void*, const void* e, uint8_t right) override {
    L(0, kMeleeHit, {1, tag(e), 0, 0});
    L(0, kMeleeHand, {right});
  }
  void MeleeReact(void*, uint8_t right, const void* e, uint32_t f4f4, uint32_t kind) override {
    L(0, kMeleeReact, {right, tag(e), f4f4, kind});
  }
  // driver
  void BaseOnEnter() override { L(0, kBaseEnter); }
  bool ModeB() override { return c.modeB; }
  uint64_t Tag(const char* s) override {
    const uint64_t t = tagOf(s);
    L(0, kTag, {uint32_t(t), uint32_t(t >> 32)});
    return t;
  }
  void CameraModes() override {
    put<uint32_t>(c.camera + 0x80, 1);
    put<uint32_t>(c.camera + 0x84, 2);
  }
  bool HasInterpolator() override { return get<void*>(c.cache + 0xe8) != nullptr; }
  void InterpolatorDir(const Vec3& d) override {
    put(c.interp + 0x490, d);
    c.interp[0x49c] = 1;
  }
  void Cache1e8Enter() override { L(0, kC1e8Enter); }
  Vec3 ActorPosition() override { return c.actorPos; }
  void Cache1e8Position(const Vec3& p) override { vecLog(0, kC1e8Pos, p); }
  void Cache208Enter() override { L(0, kC208Enter, {1, 0, 0}); }
  void Lock(const void* e) override { L(0, kLock, {tag(e), 0x80000, fb(-1.0f), fb(-1.0f), 9}); }
  void Track(uint32_t id) override { trackLog(0, id); }
  void Notify(uint32_t id) override { L(0, kNotify, {9, 0x443d4d0d, id}); }
  void DodgeHint(const Vec3& d) override { vecLog(0, kHint, d); }
  bool GraphA0() override { return c.graph[0xa0] & 1; }
  bool GraphA8() override { return c.graph[0xa8] & 1; }
  const RollProc& Proc() override { return *reinterpret_cast<const RollProc*>(c.proc); }
  float GraphRate() override { L(0, kGraphRate); return c.rate; }
  bool Tm660() override { L(0, kTm660); return c.tm660; }
  bool TmVf15() override { L(0, kTmVf15); return c.tmAns[0]; }
  bool Parry() override { L(0, kParry, {0}); return c.tmAns[1]; }
  bool Roll(uint32_t flags) override { L(0, kRoll, {fb(0.2f), 1, flags}); return c.tmAns[2]; }
  float TimeInState() override { L(0, kTimeInState); return c.tis[c.tisAt++ & 3]; }
  bool JumpPressed(float w) override { L(0, kPressed, {0xd69724b0, fb(w), 0, 0}); return c.pressed; }
  bool Jump(const Vec3& d) override {
    vecLog(0, kJump, d, {fb(0.2f), 0, 1, 1, 1, fb(-1.0f), 0xffffffff});
    return c.tmAns[3];
  }
  void JumpConsume() override { L(0, kConsume, {0xd69724b0, fb(0.0f), 0, 0}); }
  bool GroundJump() override { L(0, kGroundJump, {0, 0x22, 1, 1, fb(0.2f)}); return c.tmAns[4]; }
  bool HasCombat() override { return get<void*>(c.cache + 0xd8) != nullptr; }
  bool Q115dfb0() override { L(0, kQ1); return c.q[0]; }
  bool Q115c720() override { L(0, kQ2); return c.q[1]; }
  bool Q115dd50() override { L(0, kQ3); return c.q[2]; }
  bool Alerted() override {
    const uint8_t* o = get<const uint8_t*>(c.cache + 0x128);
    return o && get<uint32_t>(o + 0x68) != 0;
  }
  bool StrafeStand(bool alerted) override {
    L(0, kStrafe);
    uint8_t data[0x16] = {};
    data[0x10] = alerted;
    bytes(0, data, 2), bytes(0, data + 4, 6), bytes(0, data + 0xc, 0xa);
    return c.tmAns[5];
  }
  bool AnimTransition(const TransitionWindow& w, uint32_t allow, const AnimTransitionRequest& q) override {
    animTransitionLog(0, w, allow, reinterpret_cast<const uint8_t*>(&q));
    return c.animAns;
  }
  void BaseLocalOnExit() override { L(0, kBaseLocalExit); }
  bool HasCamera() override { return get<void*>(c.cache + 0x108) != nullptr; }
  void CameraRelease() override { L(0, kCamRelease, {1, 0, 0}); }
  bool HasCache1e8() override { return get<void*>(c.cache + 0x1e8) != nullptr; }
  void Cache1e8Exit() override {
    L(0, kC1e8Exit1);
    L(0, kC1e8Exit2);
  }
  bool HasCache208() override { return get<void*>(c.cache + 0x208) != nullptr; }
  void Cache208Exit() override { L(0, kC208Exit); }
  bool HasTrack() override { return get<void*>(c.cache + 0x118) != nullptr; }
  void TrackEnd() override { L(0, kTrackEnd); }
  void DodgeHintClear() override { L(0, kHintClear); }
  bool HasLock() override { return get<void*>(c.cache + 0x1a8) != nullptr; }
  uint32_t LockedTarget() override { L(0, kLockedTarget, {1}); return c.lockedTarget; }
  float LockTime() override { L(0, kLockTime); return get<float>(c.lockRec + 0x1c); }
  void LockSet(float t) override { L(0, kLockSet, {fb(t)}); }
  void LockClear(uint32_t f) override { L(0, kLockClear, {f}); }
  void GraphStop() override { L(0, kSetRate, {fb(0.0f), 0}); }
  void Cache300(uint32_t a, float b) override { L(0, kC300, {a, fb(b)}); }
  void TmMinTime(float t) override { L(0, kTmMinTime, {fb(t)}); }
  uint32_t ClipHandle() override { L(0, kHandleGet); return 0x1234; }
  const uint8_t* Lookup(uint32_t h) override { L(0, kLookup, {h}); return c.clipNull ? nullptr : c.clip; }
  void ConfigBegin(const uint8_t* clip) override { L(0, kCfgBegin, {clip == c.clip, fb(0.0f), fb(1e30f)}); }
  float ConfigFloat(uint32_t key) override { L(0, kCfgFloat, {key}); return cfgValue(key); }
  Vec3 RootDelta(float t0, float t1) override { L(0, kRootDelta, {fb(t0), fb(t1)}); return c.rootA; }
  Vec3 RootTotal() override { L(0, kRootTotal); return c.rootB; }
  float ClipRange(const uint8_t* clip, uint32_t key) override { L(0, kClipRange, {key, clip == c.clip}); return c.range; }
  float DebugValue(uint32_t key) override { L(0, kDebug, {key}); return c.debug; }
  Quat MoverTurn() override { L(0, kMoverTurn); return c.turns[c.turnAt++ % 3]; }
  void TrackFacing(Vec3* d, Vec3* f) override {
    vecLog(0, kTrackFacing, *d, {fb(f->x), fb(f->y), fb(f->z), 1, 0, 0, 0, fb(0.7f), 0});
    if (c.trackChange) *d = c.trackDir, *f = c.trackFacing;
  }
  Vec3 FrameRootMove() override { return get<Vec3>(c.graph + 0x54c); }
  const Mat4* ActorMatrix() override { return c.actor.xf; }
  void RequestFacing(Vec3* out, const wallrun::FacingRequest& q) override {
    facingLog(0, q);
    *out = c.faceOut;
  }
  void DropoffDirection(const Vec3& d) override { vecLog(0, kDropoff, d); }
  bool DropEdge() override { L(0, kDropEdge, {fb(1.0f), fb(4.0f)}); return c.dropEdge; }
  void MessageBegin(uint64_t t) override { L(0, kMsgBegin, {uint32_t(t), uint32_t(t >> 32)}); }
  void MessageSet(uint32_t hash, const void* v, uint32_t size) override { msgSetLog(0, hash, v, size); }
  void SendMessageA() override { L(0, kSendA); }
  void UpdateDirection() override { L(0, kUpdateDir); }
  float TimeSinceMessage() override { L(0, kSince); return c.since[c.sinceAt++ & 3]; }
  void SendUpdate() override { L(0, kSendUpdate); }
  void AimUpdate() override { L(0, kAimUpdate, {0}); }
  float AimYaw() override { L(0, kAimYaw); return c.yaw; }
  float AimPitch() override { L(0, kAimPitch); return c.pitch; }
  bool HasCache348() override { return get<void*>(c.cache + 0x348) != nullptr; }
  bool TransitionLocked() override { L(0, kTransLocked); return c.transLocked; }
  bool WeaponActive() override { L(0, kWeapon); return c.weapon; }
  void Cache348(bool a, bool l, bool w) override { L(0, kC348, {a, l, w}); }
  bool AlertedUnchecked() override { return get<uint32_t>(get<const uint8_t*>(c.cache + 0x128) + 0x68) != 0; }
} port;

Mat4 randomMat() {
  Mat4 m;
  for (int i = 0; i < 3; ++i) m.r[i] = {val(-1, 1), val(-1, 1), val(-1, 1), 0.0f};
  if (r.chance(80)) {
    const float a = r.uni(-3.1f, 3.1f), s = std::sin(a), co = std::cos(a);
    m.r[0] = {co, 0, -s, 0}, m.r[1] = {0, 1, 0, 0}, m.r[2] = {s, 0, co, 0};
  }
  m.r[3] = {val(-100, 100), val(-20, 60), val(-100, 100), 1.0f};
  return m;
}

void randomObj(Obj& o, Mat4& xf, bool near) {
  xf = randomMat();
  if (near) {
    xf.r[3].x = c.actorXf.r[3].x + r.uni(-6, 6);
    xf.r[3].y = c.actorXf.r[3].y + r.uni(-1, 1);
    xf.r[3].z = c.actorXf.r[3].z + r.uni(-6, 6);
  }
  o.xf = r.chance(5) ? nullptr : &xf;
  o.idHi = uint16_t(r.next());
  o.idLo = uint32_t(r.next());
  o.count = r.chance(50) ? 0 : 1;
}

template <size_t N>
void fillRandom(uint8_t (&b)[N]) {
  for (size_t i = 0; i + 4 <= N; i += 4) put(b + i, val(-3, 30));
}

void randomWorld() {
  c.handleLive = r.chance(30), c.handleId = uint32_t(r.next());
  c.stateId = uint32_t(r.next());
  c.graphTag = r.chance(75) ? std::array<uint32_t, 4>{0x13eb3383, 0xeef2044b, 0x3444af63, 0xa97bead5}[r.next() % 4]
                            : uint32_t(r.next());
  c.reqHandle = uint32_t(r.next());
  c.far = val(-1e6, 1e6);
  for (float& v : c.actorValues) v = r.chance(30) ? -1.0f : val(-0.5f, 2.0f);
  for (float& v : c.times) v = val(-0.5f, 3.0f);
  for (float& v : c.tis) v = r.chance(20) ? r.uni(0, 0.0002f) : val(-0.5f, 3.0f);
  for (float& v : c.since) v = r.chance(10) ? r.uni(99, 101) : val(-0.5f, 1.0f);
  c.timeAt = c.tisAt = c.sinceAt = c.turnAt = 0;
  c.ttl = val(0, 2), c.rate = val(-0.5f, 2), c.debug = val(-1, 2), c.range = val(-1, 2);
  for (float& v : c.cfg) v = r.chance(25) ? -1.0f : val(-0.5f, 2.0f);
  c.yaw = val(-3, 3), c.pitch = val(-3, 3), c.tip = val(-0.5f, 3);
  for (float& v : c.msgVals) v = val(-1, 1);
  c.msgVals[0] = r.chance(50) ? 0.0f : c.msgVals[0];
  for (bool& b : c.msgMissing) b = r.chance(30);
  for (bool& b : c.msgRead) b = r.chance(70);
  c.targetLive = r.chance(60), c.ownerLive = r.chance(50);
  c.counterTargetFound = r.chance(40), c.blockFound = r.chance(50), c.counterHitFound = r.chance(50);
  c.staggerFound = r.chance(50), c.counterOk = r.chance(50), c.fxFound = r.chance(50), c.fxData = r.chance(50);
  c.releaseOk = r.chance(50), c.group = r.chance(60), c.nearEnd = r.chance(50), c.hit = r.chance(60);
  c.meleeFound = r.chance(70), c.meleeIsA = r.chance(70), c.counterHit = r.chance(50), c.tm660 = r.chance(15);
  for (bool& b : c.tmAns) b = r.chance(35);
  c.pressed = r.chance(50);
  for (bool& b : c.q) b = r.chance(30);
  c.animAns = r.chance(50), c.dropEdge = r.chance(30), c.transLocked = r.chance(50), c.weapon = r.chance(50);
  c.trackChange = r.chance(50), c.modeB = r.chance(30);
  c.lockedTarget = uint32_t(r.next());
  c.fxDefault = uint32_t(r.next()), c.fxDecoded = uint32_t(r.next());
  c.stance = r.chance(30) ? 0xdbbbceaf : uint32_t(r.next());
  c.moverVel = vec(-10, 10), c.rootA = vec(-3, 3), c.rootB = vec(-3, 3), c.actorPos = vec(-100, 100);
  c.trackDir = unit(), c.trackFacing = unit(), c.faceOut = unit();
  for (Quat& q : c.turns) {
    const float a = r.chance(50) ? 0.0f : r.uni(-0.2f, 0.2f);
    q = r.chance(5) ? Quat{val(-1, 1), val(-1, 1), val(-1, 1), val(-1, 1)} : Quat{0.0f, std::sin(a), 0.0f, std::cos(a)};
  }
  ts::Oracle::get().exe.ref<uint32_t>(0xb220430) = c.modeB ? 3 : uint32_t(r.next() % 3);
  // the entry
  auto* e = reinterpret_cast<uint8_t*>(&c.entry);
  for (size_t i = 0; i < sizeof c.entry; i += 4) put(e + i, val(-0.5f, 2.0f));
  c.entry.waitForDodgeRecovery = r.chance(50) ? 0 : uint8_t(r.next());
  c.entry.canCrouchDodge = r.chance(50) ? 0 : uint8_t(r.next());
  put<uint32_t>(c.entry.animName + 12, r.chance(30) ? 0 : uint32_t(r.next()));
  put<uint32_t>(c.entry.recoveryAnimName + 12, r.chance(30) ? 0 : uint32_t(r.next()));
  c.entry.translationDistance = r.chance(30) ? -1.0f : val(-1, 6);
  // the actor and the entities
  c.actorXf = randomMat();
  c.actor.xf = r.chance(10) ? nullptr : &c.actorXf;
  c.actor.count = r.chance(50) ? 0 : 1;
  randomObj(c.target, c.targetXf, r.chance(80));
  randomObj(c.owner, c.ownerXf, r.chance(80));
  put(c.counterTarget + 0x48, r.chance(80) ? idBits(c.owner) : uint32_t(r.next()));
  put(c.stagger + 0x108, uint32_t(r.next())), put(c.stagger + 0x10c, uint32_t(r.next()));
  put(c.counterRec + 0x88, uint32_t(r.next()));
  put(c.invRec + 0x1c, uint32_t(r.next()));
  put(c.lockRec + 0x1c, val(-1, 3));
  put(c.fxEntry, uint64_t(c.fxData ? (uint64_t)c.fxPayload | 1 : 0x10));
  put(c.clip + 0x400, val(0, 3));
  // the mover
  auto* m = reinterpret_cast<uint8_t*>(&c.mover);
  for (size_t i = 8; i + 4 <= sizeof c.mover; i += 4) put(m + i, val(-3, 3));
  c.mover.pubNormal = unit();
  c.mover.publishedUp = unit();
  c.mover.pubMode = r.chance(60) ? 1 : int8_t(r.next() % 3);
  c.mover.contactTime = r.chance(10) ? 0.0f : val(-1, 1);
  c.mover.heightAbove = r.chance(20) ? r.uni(0, 0.02f) : val(-1, 3);
  c.mover.flags2 = uint32_t(r.next());
  put(m, (const void*)c.moverVt);
  for (size_t i = 0; i < sizeof c.graph; i += 4) put(c.graph + i, val(-3, 3));
  c.graph[0xa0] = uint8_t(r.next()), c.graph[0xa8] = uint8_t(r.next());
  put(c.c128 + 0x68, r.chance(50) ? 0u : uint32_t(r.next()));
  fillRandom(c.mm), fillRandom(c.camera), fillRandom(c.interp);
  // the cache
  put(c.cache + 0x50, r.chance(95) ? (void*)c.graph : nullptr);
  put(c.cache + 0x68, (void*)c.buttons);
  put(c.cache + 0xa8, r.chance(90) ? (void*)c.macro : nullptr);
  put(c.cache + 0xb8, r.chance(90) ? (void*)c.cb8 : nullptr);
  put(c.cache + 0xd0, r.chance(90) ? (void*)c.cd0 : nullptr);
  put(c.cache + 0xd8, r.chance(80) ? (void*)c.cd8 : nullptr);
  put(c.cache + 0xe8, r.chance(90) ? (void*)c.interp : nullptr);
  put(c.cache + 0xf0, (void*)c.mm);
  put(c.cache + 0xf8, r.chance(95) ? (void*)&c.mover : nullptr);
  put(c.cache + 0x108, r.chance(90) ? (void*)c.camera : nullptr);
  put(c.cache + 0x110, (void*)c.c110);
  put(c.cache + 0x118, r.chance(90) ? (void*)c.aim : nullptr);
  put(c.cache + 0x128, r.chance(80) ? (void*)c.c128 : nullptr);
  put(c.cache + 0x168, r.chance(90) ? (void*)c.mgr : nullptr);
  put(c.cache + 0x1a8, r.chance(90) ? (void*)c.lock : nullptr);
  put(c.cache + 0x1e8, r.chance(90) ? (void*)c.c1e8 : nullptr);
  put(c.cache + 0x208, r.chance(90) ? (void*)c.c208 : nullptr);
  put(c.cache + 0x300, (void*)c.c300);
  put(c.cache + 0x318, r.chance(80) ? (void*)c.ik : nullptr);
  put(c.cache + 0x348, r.chance(80) ? (void*)c.c348 : nullptr);
}

// The non-null-checked cache objects a function uses unconditionally.
enum Fn { kPReset, kPEnter, kPExit, kPMessage, kPRecovery, kPMotion, kPReaction, kPFx, kDEnter, kDCheck, kDExit,
          kDClip, kDWindow, kDMotion, kDAction, kDUpdate, kFns };
void cacheForce(int f) {
  auto set = [](uint32_t off, void* p) { put(c.cache + off, p); };
  switch (f) {
    case kPReset: set(0xa8, c.macro), set(0xf8, &c.mover); break;
    case kPEnter: set(0x50, c.graph), set(0xf8, &c.mover), set(0x168, c.mgr), set(0xa8, c.macro); break;
    case kPRecovery: case kPMotion: set(0x50, c.graph), set(0xf8, &c.mover), set(0x168, c.mgr); break;
    case kPReaction: break;
    case kDEnter: set(0x108, c.camera), set(0x1e8, c.c1e8), set(0x208, c.c208), set(0x168, c.mgr), set(0x1a8, c.lock);
      set(0x118, c.aim); break;
    case kDCheck: set(0x50, c.graph), set(0xf8, &c.mover); break;
    case kDExit: break;
    case kDClip: case kDWindow: set(0x50, c.graph), set(0x168, c.mgr); break;
    case kDMotion: set(0x50, c.graph), set(0xf8, &c.mover), set(0x168, c.mgr), set(0xe8, c.interp);
      set(0x118, c.aim); break;
    case kDAction: set(0x118, c.aim), set(0x128, c.c128), set(0xb8, c.cb8), set(0xd0, c.cd0); break;
    default: break;
  }
}

RollRequest randomRequest() {
  RollRequest q;
  auto* b = reinterpret_cast<uint8_t*>(&q);
  for (size_t i = 0; i < sizeof q; ++i) b[i] = uint8_t(r.next());
  const uint32_t pick = uint32_t(r.next() % 4);
  q.target = pick == 0 ? 0 : pick == 1 ? idBits(c.target) : pick == 2 ? idBits(c.owner) : uint32_t(r.next());
  static const int32_t types[] = {1, 2, 3, 4, 5, 6, 7, 0x16};
  q.type = types[r.next() % 8];
  return q;
}

void randomProc(uint8_t* p) {
  for (uint32_t off = 0; off < 0x510; off += 4) put(p + off, val(-3, 30));
  put(p, (const void*)c.procVt);
  put(p + 0x10, (void*)&c.actor);
  put(p + 0xf0, (void*)c.cache);
  put(p + 0x3b8, (const void*)c.fxVt);
  RollProc& t = *reinterpret_cast<RollProc*>(p);
  t.target = r.chance(30) ? 0 : r.chance(50) ? idBits(c.target) : uint32_t(r.next());
  t.type = std::array<int32_t, 8>{1, 2, 3, 4, 5, 6, 7, 0x16}[r.next() % 8];
  t.flags = uint8_t(r.next());
  t.travelEnd = val(-0.5f, 2), t.stopEnd = val(-0.5f, 2);
  if (r.chance(20)) (r.chance(50) ? t.travelEnd : t.stopEnd) = c.times[0];
  p[0x3b8 + 0x138] = uint8_t(r.next());
  p[0x25] = 1;  // Component flags: active (the batches skip the others)
}

void randomDriver(uint8_t* d) {
  for (uint32_t off = 0; off < 0x1e0; off += 4) put(d + off, val(-3, 30));
  put(d, (const void*)c.drvVt);
  put(d + 0x10, (void*)&c.actor);
  put(d + 0x48, (void*)c.state48);
  put(d + 0x110, (void*)c.tm);
  put(d + 0x128, (void*)c.cache);
  put(d + 0xf0, uint64_t(r.next())), put(d + 0xf8, uint64_t(r.next()));
  RollDriver& t = *reinterpret_cast<RollDriver*>(d);
  t.target = r.chance(30) ? 0 : idBits(c.target);
  t.targetId = r.chance(30) ? 0 : r.chance(50) ? c.lockedTarget : uint32_t(r.next());
  t.type = std::array<int32_t, 8>{1, 2, 3, 4, 5, 6, 7, 0x16}[r.next() % 8];
  t.kind = r.chance(50) ? 1 : uint8_t(r.next() % 4);
  t.dir = unit(), t.facing = unit(), t.basis = unit();
  t.flags = uint8_t(r.next()), t.flags2 = uint8_t(r.next());
  t.faceEnd = r.chance(30) ? 1e30f : val(-0.5f, 3);
  t.stopTime = r.chance(30) ? -1.0f : val(-0.5f, 3);
  t.window.start[1] = r.chance(30) ? 1e30f : val(-0.5f, 3);
  t.window.lockFrom = r.chance(70) ? 1e30f : val(-0.5f, 3);
  t.window.lockTo = val(-0.5f, 3);
  // The thresholds at the graph time exactly (the first 0x28cc750 answer) now and then.
  if (r.chance(30)) {
    t.clipTime = 0.0f;
    float* at[] = {&t.waitEnd, &t.fallFrom, &t.end, &t.faceEnd, &t.scaleFrom, &t.scaleTo, &t.stopTime,
                   &t.window.start[1]};
    *at[r.next() % std::size(at)] = c.times[0];
  }
  d[0x25] = 1;
}

bool logs(ts::Checker& k, const char* what, int i) {
  if (k.eq_bytes(c.log[0], c.log[1], what, i) || !getenv("DUMP")) return true;
  for (int who = 0; who < 2; ++who) {
    std::fprintf(stderr, who ? "exe : " : "port: ");
    for (size_t j = 0; j < c.log[who].size(); j += 4) std::fprintf(stderr, "%08x ", get<uint32_t>(&c.log[who][j]));
    std::fprintf(stderr, "\n");
  }
  std::exit(1);
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 200000;
  ts::Checker k{"state_roll_oracle"};
  c.base = &o.exe.ref<uint8_t>(0);
  // .data 0xa019980 is the identity the game's static initializer writes (the image maps it zeroed).
  o.exe.ref<Mat4>(0xa019980) = Mat4{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
  k.eq_u32(o.exe.ref<uint32_t>(0x99e815c), 0x3e19999a, ".data 0x99e815c (the roll's message time)", 0);
  k.eq_u32(o.exe.ref<uint32_t>(0x99e7ab4), 0x3ecccccd, ".data 0x99e7ab4 (the roll's stick hold)", 0);

  const std::pair<uint32_t, const void*> patches[] = {
      {0x119deb0, (const void*)&s_init},        {0x119e120, (const void*)&s_procFlags},
      {0xf19fa0, (const void*)&s_actorFlagSet}, {0xf19ea0, (const void*)&s_actorFlagClear},
      {0x3673ab0, (const void*)&s_stateEnter},  {0x1086f00, (const void*)&s_ground},
      {0x28cb150, (const void*)&s_restart},     {0x28ce990, (const void*)&s_setVar},
      {0x34d2c40, (const void*)&s_handleLive},  {0x34d2e50, (const void*)&s_handleId},
      {0x35365e0, (const void*)&s_dirToWorld},  {0x29ba730, (const void*)&s_stateId},
      {0x2a3eea0, (const void*)&s_event},       {0x36ea610, (const void*)&s_place},
      {0x28a8970, (const void*)&s_entity},      {0x378800, (const void*)&s_pos},
      {0x28c7080, (const void*)&s_request},     {0x3256ed0, (const void*)&s_actorValue},
      {0x28ce590, (const void*)&s_setRate},     {0x28b6720, (const void*)&s_lookup},
      {0x3b5fd0, (const void*)&s_clipStarted},  {0x28ce660, (const void*)&s_setTime},
      {0x10395c0, (const void*)&s_group},       {0x28f3ac0, (const void*)&s_graphTag},
      {0x9ce460, (const void*)&s_groupSet},     {0x9cc870, (const void*)&s_groupTransition},
      {0x1087740, (const void*)&s_counter},     {0x1088d40, (const void*)&s_dodgeStart},
      {0x29bd860, (const void*)&s_find80},      {0x29bea20, (const void*)&s_find58},
      {0x1013280, (const void*)&s_block},       {0x3514e50, (const void*)&s_limits},
      {0xbdd8d0, (const void*)&s_invuln},       {0x28d2480, (const void*)&s_handleGet},
      {0x3256dd0, (const void*)&s_wingsuit},    {0x2378240, (const void*)&s_tempCtor},
      {0x309fe10, (const void*)&s_decodeBegin}, {0x30a38f0, (const void*)&s_decode},
      {0x2388430, (const void*)&s_tempVoid},    {0x237a560, (const void*)&s_tempVoid},
      {0x115b370, (const void*)&s_cacheD0},     {0x29b9ef0, (const void*)&s_listen},
      {0x3674a80, (const void*)&s_baseExit},    {0x351fc80, (const void*)&s_collClear},
      {0x351fd90, (const void*)&s_collReset},   {0x29bd7b0, (const void*)&s_resolveHandle},
      {0x29ba570, (const void*)&s_remove},      {0x1089220, (const void*)&s_continue},
      {0x3260850, (const void*)&s_pelvisOn},    {0x32607f0, (const void*)&s_pelvisOff},
      {0x325e720, (const void*)&s_chainOff},    {0x325e780, (const void*)&s_chainSet},
      {0x9c83b0, (const void*)&s_groupReset},   {0x9c82a0, (const void*)&s_groupLeave},
      {0x3093b20, (const void*)&s_field},       {0x35051c0, (const void*)&s_msgRead},
      {0x3674ba0, (const void*)&s_msgBase},     {0x119e3d0, (const void*)&s_heroMsg},
      {0x28cb900, (const void*)&s_nearEnd},     {0x28cc750, (const void*)&s_graphTime},
      {0x1455380, (const void*)&s_predict},     {0x28cc260, (const void*)&s_graphVar},
      {0x3673d20, (const void*)&s_timeInPhase}, {0x1578500, (const void*)&s_counterHit},
      {0x115c120, (const void*)&s_meleeGet},    {0x29ba530, (const void*)&s_isA},
      {0x18877a0, (const void*)&s_meleeReact},  {0x2386840, (const void*)&s_fxFire},
      {0x3678b70, (const void*)&s_baseEnter},   {0x3505f00, (const void*)&s_tag},
      {0xfb7150, (const void*)&s_c1e8Enter},    {0x29ba760, (const void*)&s_actorPos},
      {0xfb71a0, (const void*)&s_c1e8Pos},      {0xfc6630, (const void*)&s_c208Enter},
      {0xf272a0, (const void*)&s_lock},         {0xf698d0, (const void*)&s_track},
      {0xaa1c30, (const void*)&s_notify},       {0x108a800, (const void*)&s_hint},
      {0x28cc700, (const void*)&s_graphRate},   {0x3674340, (const void*)&s_state48},
      {0x1138830, (const void*)&s_tm660},       {0x3673d70, (const void*)&s_timeInState},
      {0x1056720, (const void*)&s_pressed},     {0x1056b90, (const void*)&s_consume},
      {0x3133b60, (const void*)&s_msgBegin},    {0x3536d00, (const void*)&s_updateDir},
      {0x3678de0, (const void*)&s_since},       {0x3505730, (const void*)&s_msgSet},
      {0x3678e20, (const void*)&s_sendUpdate},  {0x3678bf0, (const void*)&s_sendA},
      {0x115dfb0, (const void*)&s_q1},          {0x115c720, (const void*)&s_q2},
      {0x115dd50, (const void*)&s_q3},          {0x11a0de0, (const void*)&s_animTransition},
      {0x119f330, (const void*)&s_baseLocalExit}, {0x1060870, (const void*)&s_camRelease},
      {0xfb6360, (const void*)&s_c1e8Exit1},    {0xfb6380, (const void*)&s_c1e8Exit2},
      {0xfc5da0, (const void*)&s_c208Exit},     {0xf677a0, (const void*)&s_trackEnd},
      {0x1085cb0, (const void*)&s_hintClear},   {0xf27050, (const void*)&s_lockedTarget},
      {0xf27020, (const void*)&s_lockTime},     {0xf271f0, (const void*)&s_lockSet},
      {0xf26f00, (const void*)&s_lockClear},    {0x113a470, (const void*)&s_tmMinTime},
      {0x3256630, (const void*)&s_cfgBegin},    {0x3256e90, (const void*)&s_cfgFloat},
      {0x28cbd60, (const void*)&s_rootDelta},   {0x28cbcf0, (const void*)&s_rootTotal},
      {0x3257000, (const void*)&s_clipRange},   {0x2daf300, (const void*)&s_debug},
      {0x35137d0, (const void*)&s_moverTurn},   {0xf31e30, (const void*)&s_trackFacing},
      {0x28c8f30, (const void*)&s_facingReq},   {0xf0cb50, (const void*)&s_dropoff},
      {0xf0c660, (const void*)&s_dropEdge},     {0xf68eb0, (const void*)&s_aimUpdate},
      {0x1138750, (const void*)&s_transLocked}, {0x115c6e0, (const void*)&s_weapon},
      {0xf8cfb0, (const void*)&s_c348Ctor},     {0xf8ddb0, (const void*)&s_c348},
      {0x506fc05, (const void*)&s_memset},
  };
  for (auto [rva, fn] : patches) o.exe.patch_jump(rva, fn);
  c.macroVt[0x50 / 8] = (const void*)&s_macroSet;
  c.macroVt[0x58 / 8] = (const void*)&s_macroClear;
  put(c.macro, (const void*)c.macroVt);
  c.cb8Vt[0x828 / 8] = (const void*)&s_cacheB8;
  put(c.cb8, (const void*)c.cb8Vt);
  c.c300Vt[0x58 / 8] = (const void*)&s_c300;
  put(c.c300, (const void*)c.c300Vt);
  c.tmVt[0x78 / 8] = (const void*)&s_tmVf15;
  c.tmVt[0xf8 / 8] = (const void*)&s_parry;
  c.tmVt[0xc8 / 8] = (const void*)&s_roll;
  c.tmVt[0xe0 / 8] = (const void*)&s_jump;
  c.tmVt[0x2a8 / 8] = (const void*)&s_groundJump;
  c.tmVt[0x6f0 / 8] = (const void*)&s_strafe;
  put(c.tm, (const void*)c.tmVt);
  c.moverVt[0x80 / 8] = (const void*)&s_moverVel;
  c.aimVt[0x58 / 8] = (const void*)&s_aimYaw;
  c.aimVt[0x50 / 8] = (const void*)&s_aimPitch;
  put(c.aim, (const void*)c.aimVt);
  c.meleeVt[0x48 / 8] = (const void*)&s_meleeClass;
  c.meleeVt[0x410 / 8] = (const void*)&s_meleeHit;
  c.meleeVt[0xc0 / 8] = (const void*)&s_meleeHand;
  put(c.meleeObj, (const void*)c.meleeVt);
  c.fxVt[0x50 / 8] = (const void*)&s_fxStart;
  c.fxVt[0x60 / 8] = (const void*)&s_fxStop;
  c.tempVt[0x50 / 8] = (const void*)&s_tempVoid;
  c.tempVt[0x48 / 8] = (const void*)&s_tempZero;
  c.tempVt[0x38 / 8] = (const void*)&s_tempZero;
  c.procVt[20] = o.exe.at(0x12faf10);  // vf20: empty
  c.drvVt[19] = o.exe.at(0x12fd550);   // vf19: empty

  auto o_pReset = o.fn<MSABI void (*)(void*)>(0x12fa420);
  auto o_pEnter = o.fn<MSABI void (*)(void*, const void*)>(0x12fa4d0);
  auto o_pExit = o.fn<MSABI void (*)(void*, const void*)>(0x12fad30);
  auto o_pMessage = o.fn<MSABI void (*)(void*, const void*)>(0x12fac50);
  auto o_pRecovery = o.fn<MSABI void (*)(void* const*, int32_t, float, float)>(0x12fafc0);
  auto o_pMotion = o.fn<MSABI void (*)(void*, float)>(0x12fbdc0);
  auto o_pReaction = o.fn<MSABI void (*)(void*)>(0x12fb420);
  auto o_pFx = o.fn<MSABI void (*)(void*, const void*)>(0x12fb9f0);
  auto o_dEnter = o.fn<MSABI void (*)(void*, const void*)>(0x12fcac0);
  auto o_dCheck = o.fn<MSABI bool (*)(void*)>(0x12fcf70);
  auto o_dExit = o.fn<MSABI void (*)(void*, const void*)>(0x12fd3e0);
  auto o_dClip = o.fn<MSABI void (*)(void*)>(0x12fdb30);
  auto o_dWindow = o.fn<MSABI void (*)(void*)>(0x12fd8f0);
  auto o_dMotion = o.fn<MSABI void (*)(void*, float)>(0x12fe000);
  auto o_dAction = o.fn<MSABI void (*)(void* const*, int32_t, float, float)>(0x12fd610);
  auto o_dUpdate = o.fn<MSABI void (*)(void*)>(0x12fde60);

  static const char* names[kFns] = {
      "proc vf10 0x12fa420",   "proc OnEnter 0x12fa4d0",    "proc OnExit 0x12fad30",   "proc vf15 0x12fac50",
      "recovery 0x12fafc0",    "proc motion 0x12fbdc0",     "hit reaction 0x12fb420",  "WebFX event 0x12fb9f0",
      "OnEnter 0x12fcac0",     "CheckTransitions 0x12fcf70", "OnExit 0x12fd3e0",       "clip config 0x12fdb30",
      "window 0x12fd8f0",      "motion 0x12fe000",          "action 0x12fd610",        "update message 0x12fde60"};
  alignas(16) static uint8_t mm0[sizeof c.mm], cam0[sizeof c.camera], int0[sizeof c.interp], mmW[sizeof c.mm],
      camW[sizeof c.camera], intW[sizeof c.interp];
  static mover::MoverStandard mov0, movW;
  int results[2] = {}, motions = 0;
  for (int i = 0; i < n; ++i) {
    for (int f = 0; f < kFns; ++f) {
      randomWorld();
      const bool proc = f <= kPFx;
      c.clipNull = !proc && r.chance(10);
      randomProc(c.proc);
      if (!proc) randomDriver(c.drv);
      cacheForce(f);
      c.proc_ = f == kPMessage;
      for (auto& l : c.log) l.clear();
      const RollRequest req = randomRequest();
      std::memcpy(c.procP, c.proc, sizeof c.proc);
      std::memcpy(c.drvP, c.drv, sizeof c.drv);
      std::memcpy(mm0, c.mm, sizeof mm0), std::memcpy(cam0, c.camera, sizeof cam0);
      std::memcpy(int0, c.interp, sizeof int0), mov0 = c.mover;
      const float dt = r.uni(0, 0.1f);
      const bool toFall = r.chance(30);
      const void* next = toFall ? (const void*)(c.base + 0xb244ea0) : (const void*)(c.base + 0xb248520);
      uint8_t msg[0x10] = {};
      put(msg, (const void*)c.mgr);  // the message's definition: [msg] (its fields are the stub's)
      // Run the original, then rewind the shared objects for the port.
      void* const one[2] = {c.proc, c.proc};
      void* const oneD[2] = {c.drv, c.drv};
      bool ret = false;
      switch (f) {
        case kPReset: o_pReset(c.proc); break;
        case kPEnter: o_pEnter(c.proc, &req); break;
        case kPExit: o_pExit(c.proc, next); break;
        case kPMessage: o_pMessage(c.proc, msg); break;
        case kPRecovery: o_pRecovery(one, 1, 0.0f, dt); break;
        case kPMotion: o_pMotion(c.proc, dt); break;
        case kPReaction: o_pReaction(c.proc); break;
        case kPFx: o_pFx(c.proc, msg); break;
        case kDEnter: o_dEnter(c.drv, &req); break;
        case kDCheck: ret = o_dCheck(c.drv); break;
        case kDExit: o_dExit(c.drv, next); break;
        case kDClip: o_dClip(c.drv); break;
        case kDWindow: o_dWindow(c.drv); break;
        case kDMotion: o_dMotion(c.drv, dt); break;
        case kDAction: o_dAction(oneD, 1, 0.0f, dt); break;
        case kDUpdate: o_dUpdate(c.drv); break;
      }
      std::memcpy(mmW, c.mm, sizeof mmW), std::memcpy(c.mm, mm0, sizeof mm0);
      std::memcpy(camW, c.camera, sizeof camW), std::memcpy(c.camera, cam0, sizeof cam0);
      std::memcpy(intW, c.interp, sizeof intW), std::memcpy(c.interp, int0, sizeof int0);
      movW = c.mover, c.mover = mov0;
      c.timeAt = c.tisAt = c.sinceAt = c.turnAt = 0;
      // The port runs on the copies; the processor the driver reads is the original's untouched copy.
      std::swap_ranges(c.proc, c.proc + sizeof c.proc, c.procP);
      auto& P = *reinterpret_cast<RollProc*>(c.proc);
      auto& D = *reinterpret_cast<RollDriver*>(c.drvP);
      bool pret = false;
      switch (f) {
        case kPReset: RollProcReset(P, port); break;
        case kPEnter: RollProcOnEnter(P, req, port); break;
        case kPExit: RollProcOnExit(P, port); break;
        case kPMessage: RollProcMessage(port); break;
        case kPRecovery: RollProcRecovery(P, port); break;
        case kPMotion: RollProcMotion(P, port); break;
        case kPReaction: RollProcTargetReaction(P, port); break;
        case kPFx: RollProcFxEvent(P, [] { L(0, kFxFire); }); break;
        case kDEnter: RollOnEnter(D, req, port); break;
        case kDCheck: pret = RollCheckTransitions(D, port); break;
        case kDExit: RollOnExit(D, toFall, port); break;
        case kDClip: RollClipConfig(D, port); break;
        case kDWindow: RollWindow(D, port); break;
        case kDMotion: RollMotion(D, dt, port); break;
        case kDAction: RollAction(D, port); break;
        case kDUpdate: RollUpdateMessage(D, port); break;
      }
      std::swap_ranges(c.proc, c.proc + sizeof c.proc, c.procP);  // c.proc: the original's, c.procP: the port's
      if (f == kDCheck) {
        k.eq_u32(pret, ret, names[f], i);
        results[ret]++;
      }
      motions += f == kDMotion && c.cnt[kSendA];
      logs(k, names[f], i);
      if (proc) {
        if (!k.eq_bytes({c.procP + 0x100, 0x410}, {c.proc + 0x100, 0x410}, names[f], i) && getenv("DUMP")) {
          for (size_t b = 0x100; b < 0x510; b += 4)
            if (get<uint32_t>(c.procP + b) != get<uint32_t>(c.proc + b))
              std::fprintf(stderr, "+%zx port %08x exe %08x\n", b, get<uint32_t>(c.procP + b), get<uint32_t>(c.proc + b));
          std::exit(1);
        }
      } else if (!k.eq_bytes({c.drvP + 0xf0, 0xf0}, {c.drv + 0xf0, 0xf0}, names[f], i) && getenv("DUMP")) {
        for (size_t b = 0xf0; b < 0x1e0; b += 4)
          if (get<uint32_t>(c.drvP + b) != get<uint32_t>(c.drv + b))
            std::fprintf(stderr, "+%zx port %08x exe %08x\n", b, get<uint32_t>(c.drvP + b), get<uint32_t>(c.drv + b));
        std::exit(1);
      }
      k.eq_bytes({c.mm, sizeof mmW}, {mmW, sizeof mmW}, names[f], i);
      k.eq_bytes({c.camera, sizeof camW}, {camW, sizeof camW}, names[f], i);
      k.eq_bytes({c.interp, sizeof intW}, {intW, sizeof intW}, names[f], i);
      k.eq_bytes({reinterpret_cast<uint8_t*>(&c.mover), sizeof movW}, {reinterpret_cast<uint8_t*>(&movW), sizeof movW},
                 names[f], i);
    }
  }
  std::fprintf(stderr,
               "%d cases x %d functions: CheckTransitions %d true / %d false; %d requests, %d predictions, %d facing "
               "requests, %d hit reactions (%d hits, %d reacts), %d dodge starts, %d IK sets, %d window flags, %d anim "
               "transitions, %d rolls, %d jumps, %d ground jumps\n",
               n, int(kFns), results[1], results[0], c.cnt[kRequest], c.cnt[kPredict], c.cnt[kFacingReq],
               c.cnt[kMeleeGet], c.cnt[kMeleeHit], c.cnt[kMeleeReact], c.cnt[kDodgeStart], c.cnt[kChainSet],
               c.cnt[kClipRange], c.cnt[kAnimTransition], c.cnt[kRoll], c.cnt[kJump], c.cnt[kGroundJump]);
  (void)motions;
  return k.report();
}
