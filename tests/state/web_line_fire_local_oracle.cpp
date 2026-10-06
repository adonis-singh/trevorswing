// Oracle test of HeroStateWebLineFireLocal (port/state/web_line_fire_local.cpp, msm2/state_web_line_fire_local.h): vf10
// 0x1289f50, OnEnter 0x1289fe0, CheckTransitions 0x128a460, OnExit 0x128aed0, batch A's 0x128bec0 and batch B
// 0x128b170, with the Local functions they reach (0x128c250, 0x128cde0, 0x128b310, 0x128c580, 0x128b720, 0x128bb20,
// 0x128b430, 0x1288770, 0x12887c0, 0x12885d0, 0x128b220, 0x12886f0, the window functions 0x1456b20 / a40 / ab0)
// running for real next to the port; every engine call is a logging stub. Compares the Local's bytes +0x140..+0x1e8
// and the call logs (messages with their fields).
// Usage: state_web_line_fire_local_oracle <recordings> <test set> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/state_web_line_fire_local.h"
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
  kInit = 1, kOnEnter, kOnExit, kHandlers, kDrvUpd, kResend, kTis, kTip, kDt, kClock, kProc, kIsA, kHandle, kMsg,
  kIdOf, kHandleOf, kResolve, kPos, kHeroPos, kAlive, kComp, kWamBusy, kChase, kWstOk, kWstYank, kWstFlag, kAttack,
  kCfg, kDownTime, kDownOnly, kHeld, kPressed, kConsume, kAction8, kQInit, kQuery, kFollow, kMove, kCollT, kRecord,
  kTValid, kTFlags, kCollEntry, kYankType, kYankAllowed, kYankDir, kYankConsume, kHeroMsg, kDilStart, kDilEnd,
  kDilRate, kC1a0, kC1a0Off, kC260, kHeroFlag, kInPush, kInPop, kInAllows, kCam, kCamReq, kPause, kRumble3553,
  kRumble58, kLock, kUnlock, kFaceLock, kTracker, kJustFrame, kCombat, kCombatEnd, kC110, kC110Off, kC110Mark,
  kRelease, kTm, kModeB, kClipDone, kGTime, kGDur, kWindow,
};

constexpr int kTargets = 3;
constexpr uint32_t kWamCls = 0xb2173d0, kForceCls = 0xb2609c0, kChaseCls = 0xb1f1500, kWstCls = 0xad99bb0,
                   kAttackCls = 0xad788c0, kLineFireCls = 0xb23f190, kFlagCls = 0xb1f2fe0, kJustCls = 0xb215ee0;
int compSlot(uint32_t cls) {
  switch (cls) {
    case kWamCls: return 0;
    case kForceCls: return 1;
    case kChaseCls: return 2;
    case kWstCls: return 3;
    case kAttackCls: return 4;
    case kLineFireCls: return 5;
    case kFlagCls: return 6;
    case kJustCls: return 7;
  }
  std::fprintf(stderr, "component %x\n", cls);
  std::abort();
}

struct Ctx {
  std::vector<uint8_t> log[2];
  alignas(16) uint8_t local[0x1e8], proc[0x1e0], tm[0x10], cache[0x400], cfg[0x1000], cam[0x1000], mgr[0x168],
      actor[kTargets + 1][0x100], comps[kTargets + 1][8][0x80], collEnt[0x100], move[0x80], c60[0x10], c300[0x10],
      c110[0x10], c1a8[0x10], msg[0x100], graph[0x100];
  Mat4 mat[kTargets + 1];
  const void* procVt[0x20] = {};
  const void* tmVt[0x200] = {};
  const void* c60Vt[0x20] = {};
  const void* c300Vt[0x20] = {};
  const void* camVt[0x40] = {};
  bool procIsWlf, hasComp[kTargets + 1][8], alive, wamBusy, chase9, wstOk, wstYank, wstFlag, attack, held, pressed,
      queryOk, moveOk, tvalid, collEntOk, inAllows, tmRes[16], modeB, clipDone, window, c110Find, gInput;
  int resolve[8];
  uint32_t idOfH, action8, followMove, tflags, yankType, yankAllowed, camReq, mgrHandle;
  int32_t yankDir[4];
  float tis, tip, dt, gtime, gdur, rec[6];
  double clock, downTime;
  Vec3 heroPos;
  uint8_t qFill[0x90];
  // the message being built (0x3505730 fields) and its type
  int msgType;
  std::vector<uint8_t> fields;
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
int actorIndex(const void* a) {
  if (!a) return -1;
  for (int i = 0; i <= kTargets; i++)
    if (a == c.actor[i]) return i;
  NEED(false);
  return -2;
}
uint8_t* actorOf(int i) { return i < 0 ? nullptr : c.actor[i]; }
uint8_t* resolveId(uint32_t id) { return id < 8 ? actorOf(c.resolve[id]) : nullptr; }
void drv(void* d) { NEED(d == c.local); }
uint32_t idOfActor(int i) {
  const uint8_t* a = c.actor[i];
  return (ld<uint16_t>(a + 8) & 0x7ffu) << 20 | (ld<uint32_t>(a + 0xc) & 0xfffff);
}

#define S() MSABI
S() void s_init(void* d) { drv(d), val(1, kInit); }
S() void s_onEnter(void* d) { drv(d), val(1, kOnEnter); }
S() void s_onExit(void* d) { drv(d), val(1, kOnExit); }
static int gHandlers;
S() void s_handler(void* d, void** desc) {
  drv(d);
  if (rva(desc[0]) == 0x128bad0) val(1, kHandlers);
}
S() void s_drvUpd(void* d, void* ci, uint32_t idx, float dt) {
  drv(d), NEED(rva(ci) == 0xb23f3a0);
  val(1, kDrvUpd), val(1, idx), val(1, bits(dt));
}
S() void s_resend(void* d) { drv(d), val(1, kResend); }
S() float s_tis(void* d) { return drv(d), val(1, kTis), c.tis; }
S() float s_tip(void* d, uint32_t z) { return drv(d), NEED(z == 0), val(1, kTip), c.tip; }
S() float s_dt(void* d) { return drv(d), val(1, kDt), c.dt; }
S() double s_clock(void* a) { return NEED(a == c.actor[0]), val(1, kClock), c.clock; }
S() void* s_proc(uint8_t* p, uint32_t z) { return NEED(p == c.cfg + 0xf80 && (z & 0xff) == 0), val(1, kProc), (void*)c.proc; }
S() void* s_procCi(void* p) { return NEED(p == c.proc), (void*)(c.cfg + 0xff0); }
S() bool s_isA(const void* ci, const void* cls) {
  NEED(ci == c.cfg + 0xff0 && rva(cls) == 0xb23f190);
  val(1, kIsA);
  return c.procIsWlf;
}
S() void* s_handle(const uint32_t* h) {
  val(1, kHandle), val(1, *h);
  return *h == c.mgrHandle && *h ? c.mgr : nullptr;
}
S() void* s_msgType(const char* name) {
  c.msgType = std::strcmp(name, "HeroStateWebLineFireTargetAction") == 0 ? 1 : 2;
  c.fields.clear();
  return (void*)(c.cfg + 0xf00 + c.msgType * 0x10);
}
static uint8_t gIdx[4];
S() void* s_field(uint8_t*, uint32_t hash) {
  gIdx[0] = 7;
  c.fields.insert(c.fields.end(), (uint8_t*)&hash, (uint8_t*)&hash + 4);
  return gIdx;
}
S() void s_setField(void*, uint8_t, const void* src, uint32_t size) {
  c.fields.insert(c.fields.end(), (uint8_t*)&size, (uint8_t*)&size + 4);
  c.fields.insert(c.fields.end(), (const uint8_t*)src, (const uint8_t*)src + size);
}
S() void s_send(void* d, void*) {
  drv(d);
  val(1, kMsg), val(1, c.msgType), put_bytes(1, c.fields.data(), c.fields.size());
}
S() uint32_t* s_idOf(const uint64_t* h, uint32_t* out) {
  val(1, kIdOf), val(1, *h);
  *out = c.idOfH;
  return out;
}
S() uint64_t* s_handleOf(uint64_t* out, const uint32_t* id) {
  val(1, kHandleOf), val(1, *id);
  *out = 0x1000 + *id;
  return out;
}
S() void* s_resolve(const uint32_t* id) {
  val(1, kResolve), val(1, *id);
  return resolveId(*id);
}
S() float* s_pos(void* a) {
  const int i = actorIndex(a);
  val(1, kPos), val(1, i);
  return &c.mat[i].r[3].x;
}
static float gHp[3];
S() float* s_heroPos(void* d) {
  drv(d), val(1, kHeroPos);
  gHp[0] = c.heroPos.x, gHp[1] = c.heroPos.y, gHp[2] = c.heroPos.z;
  return gHp;
}
S() bool s_alive(void* a) { return val(1, kAlive), val(1, actorIndex(a)), c.alive; }
void* comp(int a, const void* cls) {
  const uint32_t k = rva(cls);
  const int s = compSlot(k);
  val(1, kComp), val(1, a), val(1, k);
  if (s == 5) return c.hasComp[a][s] ? (void*)c.proc : nullptr;
  return c.hasComp[a][s] ? c.comps[a][s] : nullptr;
}
S() void* s_compA(uint8_t* p, const void* cls) { return comp(actorIndex(p - 0x58), cls); }
S() void* s_compB(uint8_t* p, const void* cls) { return comp(actorIndex(p - 0x80), cls); }
S() bool s_wamBusy(void*) { return val(1, kWamBusy), c.wamBusy; }
S() uint32_t s_chase(void*) { return val(1, kChase), c.chase9 ? 9u : 3u; }
S() bool s_wstOk(void*, float m, const float* rec) {
  val(1, kWstOk), val(1, bits(m)), val(1, bits(rec[0]));
  return c.wstOk;
}
S() uint8_t s_wstYank(void*) { return val(1, kWstYank), uint8_t(c.wstYank); }
S() uint8_t s_wstFlag(void*) { return val(1, kWstFlag), uint8_t(c.wstFlag); }
S() bool s_attack(void*) { return val(1, kAttack), c.attack; }
S() void* s_cfg(void*) { return val(1, kCfg), (void*)c.cfg; }
S() double s_downTime(void*, uint32_t h) { return val(1, kDownTime), val(1, h), c.downTime; }
S() bool s_downOnly(void*, uint32_t h, uint8_t one) { return NEED(one == 1), val(1, kDownOnly), val(1, h), c.held; }
S() bool s_held(void*, uint32_t h, float a, float b, uint8_t ev, uint8_t ih) {
  val(1, kHeld), val(1, h), val(1, bits(a)), val(1, bits(b)), val(1, ev), val(1, ih);
  return c.held;
}
S() bool s_pressed(void*, uint32_t h, float w, uint8_t a, uint8_t b) {
  NEED(a == 0 && b == 0);
  val(1, kPressed), val(1, h), val(1, bits(w));
  return c.pressed;
}
S() void s_consume(void*, uint32_t h, float w, uint32_t s, uint8_t sh) {
  NEED(w == 0.0f && s == 0 && sh == 0);
  val(1, kConsume), val(1, h);
}
S() uint32_t s_action8(void* t, uint32_t i) { return NEED(rva(t) == 0xac3d400 && i == 8), val(1, kAction8), c.action8; }
S() void* s_qInit(uint8_t* q) {
  val(1, kQInit);
  std::memset(q, 0, 0x90);
  return q;
}
S() bool s_query(void*, uint8_t* q, uint32_t a, uint32_t b, void* t, uint32_t f, uint32_t z) {
  NEED(a == 1 && b == 2 && f == 0x20 && z == 0);
  val(1, kQuery), val(1, actorIndex(t));
  std::memcpy(q, c.qFill, 0x90);
  return c.queryOk;
}
S() uint32_t* s_follow(void*, uint32_t* out, uint32_t m) {
  val(1, kFollow), val(1, m);
  *out = c.followMove;
  return out;
}
S() void* s_move(const uint32_t* h) { return val(1, kMove), val(1, *h), c.moveOk ? (void*)c.move : nullptr; }
S() void* s_collT(void*, uint32_t type, uint8_t one) {
  NEED(one == 1);
  val(1, kCollT), val(1, type);
  return resolveId(7);
}
S() float* s_record(void*, float* out, uint32_t one) {
  NEED(one == 1);
  val(1, kRecord);
  std::memcpy(out, c.rec, sizeof c.rec);
  return out;
}
S() bool s_tvalid(void*, uint32_t id) { return val(1, kTValid), val(1, id), c.tvalid; }
S() uint64_t s_tflags(void*, uint32_t id) { return val(1, kTFlags), val(1, id), uint64_t(c.tflags); }
S() void* s_collEntry(void*, uint32_t id, int32_t m1) {
  NEED(m1 == -1);
  val(1, kCollEntry), val(1, id);
  return c.collEntOk ? c.collEnt : nullptr;
}
S() uint32_t s_yankType(void* t, void* hero, uint32_t fl) {
  NEED(hero == c.actor[0]);
  val(1, kYankType), val(1, actorIndex(t)), val(1, fl & 0xff);
  return c.yankType;
}
S() uint32_t s_yankAllowed(void*, void* t, uint8_t one, uint32_t z) {
  NEED((one & 1) == 1 && z == 0);
  val(1, kYankAllowed), val(1, actorIndex(t));
  return c.yankAllowed;
}
S() void s_yankDir(int32_t* out, void*, float tis, uint32_t z, void* t) {
  NEED(z == 0);
  val(1, kYankDir), val(1, bits(tis)), val(1, actorIndex(t));
  std::memcpy(out, c.yankDir, sizeof c.yankDir);
}
S() void s_yankConsume(void*, uint32_t d) { val(1, kYankConsume), val(1, d); }
S() uint32_t* s_heroHandle(void* d, uint32_t* out) {
  drv(d);
  *out = 0x1234;
  return out;
}
S() void* s_heroMsg(void*, uint32_t h, uint32_t, uint32_t*, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, float,
                    float, uint64_t, uint64_t) {
  std::memset(c.msg, 0, sizeof c.msg);
  val(1, kHeroMsg), val(1, h);
  return c.msg;
}
S() uint32_t s_ciOf(void*, uint32_t id) { return id; }
S() void s_dilStart(void*, void*, uint64_t asset, uint32_t x, uint32_t hh) {
  NEED(hh == 0x1234);
  val(1, kDilStart), val(1, asset), val(1, x);
}
S() void s_dilEnd(void*, uint32_t z) { NEED(z == 0), val(1, kDilEnd); }
S() void s_dilRate(void*, uint32_t z, float rate, uint32_t, void*, uint32_t z2) {
  NEED(z == 0 && z2 == 0);
  val(1, kDilRate), val(1, bits(rate));
}
S() void s_c1a0(void* c1, void* t, uint8_t one) { NEED(one == 1), val(1, kC1a0), val(1, actorIndex(t)); }
S() void s_c1a0Off(void*) { val(1, kC1a0Off); }
S() void s_c260(void*) { val(1, kC260); }
S() void s_heroFlag(void*, float v) { val(1, kHeroFlag), val(1, bits(v)); }
S() void s_inPush(void* o, uint32_t a, uint32_t b) { NEED(o == c.c60 && (a & 0xff) == 0x26 && (b & 0xff) == 2), val(1, kInPush); }
S() void s_inPop(void* o, uint32_t a, uint32_t b) { NEED(o == c.c60 && (a & 0xff) == 0x26 && (b & 0xff) == 2), val(1, kInPop); }
S() bool s_inAllows(void* o, uint32_t id) { return NEED(o == c.c60), val(1, kInAllows), val(1, id), c.inAllows; }
S() void s_camA(uint8_t* p, uint32_t a, uint8_t b) { val(1, kCam), val(1, 1u), val(1, uint32_t(p - c.cam)), val(1, a), val(1, b); }
S() void s_camB(uint8_t* p, uint32_t a) { val(1, kCam), val(1, 2u), val(1, uint32_t(p - c.cam)), val(1, a); }
S() void s_camC(uint8_t* p) { val(1, kCam), val(1, 3u), val(1, uint32_t(p - c.cam)); }
S() void s_camD(void* p, uint32_t a, uint32_t b) { NEED(p == c.cam), val(1, kCam), val(1, 4u), val(1, a), val(1, b); }
S() void s_camE(uint8_t* p, uint8_t a) { val(1, kCam), val(1, 5u), val(1, uint32_t(p - c.cam)), val(1, a); }
S() void s_camReqA(void*) {}
S() uint32_t* s_camReqB(void*, uint32_t* out, uint32_t, void*) {
  val(1, kCamReq);
  *out = c.camReq;
  return out;
}
S() void s_pauseA(void*) {}
S() uint32_t s_camVf0(void*) { return 0; }
S() void* s_view(void*, uint32_t) { return nullptr; }
S() void s_pauseSend(void* a, const uint32_t* desc) { NEED(a == c.actor[0]), val(1, kPause), val(1, desc[1]); }
S() void s_rumble3553(void*, uint32_t a, uint32_t b, uint32_t t) {
  NEED(a == 0xb && b == 0x3553dfe7);
  val(1, kRumble3553), val(1, t);
}
S() void s_rumble58(void* o, uint32_t a, float b) { NEED(o == c.c300 && a == 0xb && b == -1.0f), val(1, kRumble58); }
S() void s_lock(void* o, void* t, uint32_t a, float b, float d, uint32_t e) {
  if (!(a == 0x10000 && b == -1.0f && d == -1.0f && (e & 0xff) == 4))
    std::fprintf(stderr, "lock %d %x %a %a %x\n", o == c.c1a8, a, b, d, e);
  val(1, kLock), val(1, actorIndex(t));
}
S() void s_unlock(void* o, uint32_t z) { NEED(o == c.c1a8 && z == 0), val(1, kUnlock); }
S() void s_faceLock(void*) { val(1, kFaceLock); }
S() void* s_tracker(void* hero, const void* cls, void*) {
  NEED(hero == c.actor[0] && rva(cls) == 0xb23f290);
  return c.comps[0][7] + 0x40;
}
S() void s_trackerSet(void* tr, void* t) { NEED(tr == c.comps[0][7] + 0x40), val(1, kTracker), val(1, actorIndex(t)); }
S() void* s_c110Find(void*) { return c.c110Find ? (void*)(c.c110 + 8) : nullptr; }
S() void s_c110Off(void* o, uint32_t z) { NEED(o == c.c110 + 8 && z == 0), val(1, kC110Off); }
S() void s_c110Mark(void* o, uint32_t t, float m1) { NEED(o == c.c110 + 8 && m1 == -1.0f), val(1, kC110Mark), val(1, t); }
S() void* s_combat(void*) { return val(1, kCombat), (void*)(c.c110 + 4); }
S() void s_combatMsg(void* o, uint32_t h, void*) { NEED(o == c.c110 + 4 && h == 0xd926da1a), val(1, kCombatEnd); }
S() void s_release(uint32_t* h) { val(1, kRelease), val(1, *h); }
template <int Slot> MSABI bool s_tm(void* tm, uint64_t a, uint64_t b, uint64_t d, uint64_t e, uint64_t f) {
  NEED(tm == c.tm);
  val(1, kTm), val(1, Slot);
  switch (Slot) {
    case 0x260: val(1, actorIndex((void*)a)), val(1, uint8_t(b)); break;
    case 0x4e0: case 0x4f0: case 0x4e8: val(1, actorIndex((void*)a)); break;
    case 0x268: val(1, actorIndex((void*)a)), val(1, uint32_t(b)), val(1, uint8_t(d)), val(1, uint8_t(e != 0)), val(1, uint32_t(f)); break;
    case 0x168: put_bytes(1, (void*)a, 0x90); break;
    case 0x2f8: val(1, uint32_t(a)), put_bytes(1, (void*)b, 12); break;
  }
  (void)f;
  return c.tmRes[(Slot >> 4) & 15];
}
S() bool s_tmC8(void* tm, float a, uint32_t b, uint32_t d) {
  NEED(tm == c.tm && a == 0.2f && b == 0 && d == 0x800);
  val(1, kTm), val(1, 0xc8);
  return c.tmRes[12];
}
S() bool s_tmF8(void* tm, uint32_t z) { NEED(tm == c.tm && z == 0), val(1, kTm), val(1, 0xf8); return c.tmRes[15]; }
S() bool s_modeB() { return val(1, kModeB), c.modeB; }
S() bool s_clipDone(void* g, float dt, uint32_t z) { NEED(g == c.graph && z == 0), val(1, kClipDone), val(1, bits(dt)); return c.clipDone; }
S() float s_gtime(void* g, uint32_t z) { return NEED(g == c.graph && z == 0), val(1, kGTime), c.gtime; }
S() float s_gdur(void* g, uint32_t z) { return NEED(g == c.graph && z == 0), val(1, kGDur), c.gdur; }
S() bool s_window(void* d, const uint8_t* w, int32_t allow, uint32_t z) {
  drv(d), NEED(w == c.local + 0x184 && allow == -1 && z == 0);
  val(1, kWindow), put_bytes(1, w, 0x30);
  return c.window;
}

// ---- the port's engine
struct Port final : WebLineFireLocalEngine {
  int idx(uint64_t a) { return actorIndex(reinterpret_cast<void*>(a)); }
  bool comp(int a, uint32_t cls) {
    val(0, kComp), val(0, a), val(0, cls);
    return c.hasComp[a][compSlot(cls)];
  }
  void InitDriver() override { val(0, kInit); }
  void LocalOnEnter() override { val(0, kOnEnter); }
  void LocalOnExit() override { val(0, kOnExit); }
  void AddEventHandlers() override { val(0, kHandlers); }
  void DriverUpdate(uint32_t i, float dt) override { val(0, kDrvUpd), val(0, i), val(0, bits(dt)); }
  void ResendMessages() override { val(0, kResend); }
  float TimeInState() override { return val(0, kTis), c.tis; }
  float TimeInPhase() override { return val(0, kTip), c.tip; }
  float StateDt() override { return val(0, kDt), c.dt; }
  double ActorClock() override { return val(0, kClock), c.clock; }
  WebLineFireProc* Processor() override {
    val(0, kProc), val(0, kIsA);
    return c.procIsWlf ? reinterpret_cast<WebLineFireProc*>(c.proc) : nullptr;
  }
  const WebLineFireProc* ProcessorComponent() override {
    return comp(0, kLineFireCls) ? reinterpret_cast<const WebLineFireProc*>(c.proc) : nullptr;
  }
  const uint8_t* Manager(uint32_t h) override { return val(0, kHandle), val(0, h), h == c.mgrHandle && h ? c.mgr : nullptr; }
  void msg(int type, const std::vector<uint8_t>& f) { val(0, kMsg), val(0, type), put_bytes(0, f.data(), f.size()); }
  template <class T> static void field(std::vector<uint8_t>& f, uint32_t h, T v) {
    const uint32_t n = sizeof v;
    f.insert(f.end(), (uint8_t*)&h, (uint8_t*)&h + 4);
    f.insert(f.end(), (const uint8_t*)&n, (const uint8_t*)&n + 4);
    f.insert(f.end(), (const uint8_t*)&v, (const uint8_t*)&v + n);
  }
  void SendTargetAction(const WlfTargetMsg& m) override {
    std::vector<uint8_t> f;
    if (m.hasTarget) field(f, 0x98554e8cu, m.target);
    if (m.hasF134) field(f, 0x82665f99u, m.f134);
    if (m.hasAttach) field(f, 0x95a9dad3u, uint8_t(1));
    if (m.hasMode) field(f, 0x35ab6d5eu, m.mode);
    msg(1, f);
  }
  void SendYankReaction(uint32_t kind, uint32_t type) override {
    std::vector<uint8_t> f;
    field(f, 0xbd757438u, kind);
    field(f, 0xb7608200u, type);
    msg(2, f);
  }
  uint32_t IdOfHandle(uint64_t h) override { return val(0, kIdOf), val(0, h), c.idOfH; }
  uint64_t HandleOfId(uint32_t id) override { return val(0, kHandleOf), val(0, id), 0x1000 + id; }
  uint32_t IdOf(uint64_t a) override { return idOfActor(idx(a)); }
  uint64_t Resolve(uint32_t id) override { return val(0, kResolve), val(0, id), uint64_t(resolveId(id)); }
  Vec3 ActorPosition(uint64_t a) override {
    val(0, kPos), val(0, idx(a));
    return {c.mat[idx(a)].r[3].x, c.mat[idx(a)].r[3].y, c.mat[idx(a)].r[3].z};
  }
  Vec3 HeroPosition() override { return val(0, kHeroPos), c.heroPos; }
  bool ActorAlive(uint64_t a) override { return val(0, kAlive), val(0, idx(a)), c.alive; }
  bool WamTargetBusy(uint64_t a, bool* b) override {
    if (!comp(idx(a), kWamCls)) return false;
    val(0, kWamBusy);
    *b = c.wamBusy;
    return true;
  }
  bool ForceZip(uint64_t a) override { return comp(idx(a), kForceCls); }
  bool ChaseZipComp() override { return comp(0, kChaseCls); }
  bool ChaseZip9() override { return val(0, kChase), c.chase9; }
  bool StrikeTargetReady(uint64_t a, float m, const float rec[6], bool* ok, bool* yank) override {
    if (!comp(idx(a), kWstCls)) return false;
    val(0, kWstOk), val(0, bits(m)), val(0, bits(rec[0]));
    *ok = c.wstOk;
    val(0, kWstYank);
    *yank = c.wstYank;
    return true;
  }
  bool StrikeTargetFlag(uint64_t a, bool* f) override {
    if (!comp(idx(a), kWstCls)) return false;
    val(0, kWstFlag);
    *f = c.wstFlag;
    return true;
  }
  bool AttackResponse(uint64_t a, bool* f) override {
    if (!comp(idx(a), kAttackCls)) return false;
    val(0, kAttack);
    *f = c.attack;
    return true;
  }
  const uint8_t* MeleeConfig() override { return val(0, kCfg), c.cfg; }
  double ButtonDownTime(uint32_t h) override { return val(0, kDownTime), val(0, h), c.downTime; }
  bool ButtonDownOnly(uint32_t h) override { return val(0, kDownOnly), val(0, h), c.held; }
  bool ButtonHeld(uint32_t h, float a, float b, bool ev, bool ih) override {
    val(0, kHeld), val(0, h), val(0, bits(a)), val(0, bits(b)), val(0, uint8_t(ev)), val(0, uint8_t(ih));
    return c.held;
  }
  bool ButtonPressed(uint32_t h, float w) override { return val(0, kPressed), val(0, h), val(0, bits(w)), c.pressed; }
  void ButtonConsume(uint32_t h) override { val(0, kConsume), val(0, h); }
  uint32_t InputAction8() override { return val(0, kAction8), c.action8; }
  void QueryInit(uint8_t q[0x90]) override {
    val(0, kQInit);
    std::memset(q, 0, 0x90);
  }
  bool WamQuery(uint64_t t, uint8_t q[0x90]) override {
    val(0, kQuery), val(0, idx(t));
    std::memcpy(q, c.qFill, 0x90);
    return c.queryOk;
  }
  uint32_t FollowMove(uint32_t m) override { return val(0, kFollow), val(0, m), c.followMove; }
  const uint8_t* Move(uint32_t m) override { return val(0, kMove), val(0, m), c.moveOk ? c.move : nullptr; }
  uint64_t CollTarget(uint32_t type) override { return val(0, kCollT), val(0, type), uint64_t(resolveId(7)); }
  void Record1(float out[6]) override {
    val(0, kRecord);
    std::memcpy(out, c.rec, sizeof c.rec);
  }
  bool TargetValid(uint32_t id) override { return val(0, kTValid), val(0, id), c.tvalid; }
  uint64_t TargetFlags(uint32_t id) override { return val(0, kTFlags), val(0, id), c.tflags; }
  const uint8_t* CollEntry(uint32_t id) override {
    if (!ld<uint64_t>(c.cache + 0x130)) return nullptr;
    val(0, kCollEntry), val(0, id);
    return c.collEntOk ? c.collEnt : nullptr;
  }
  void CollBusy(bool on) override {
    uint8_t& b = c.cfg[0xe00];
    b = on ? uint8_t(b | 2) : uint8_t(b & 0xfd);
  }
  uint32_t YankType(uint64_t t, uint32_t fl) override { return val(0, kYankType), val(0, idx(t)), val(0, fl), c.yankType; }
  uint32_t YankAllowed(uint64_t t) override { return val(0, kYankAllowed), val(0, idx(t)), c.yankAllowed; }
  void YankDirection(uint64_t t, float tis, int32_t out[4]) override {
    val(0, kYankDir), val(0, bits(tis)), val(0, idx(t));
    std::memcpy(out, c.yankDir, sizeof c.yankDir);
  }
  void YankConsume(uint32_t d) override { val(0, kYankConsume), val(0, d); }
  bool HasThrowComponent() override { return ld<uint64_t>(c.cache + 0x1c0) != 0; }
  void HeroMessage(uint32_t h, uint8_t) override { val(0, kHeroMsg), val(0, h); }
  void DilationStart(const uint8_t* cfg) override {
    const uint64_t asset = ld<uint64_t>(cfg + 0xbd8);
    const uint8_t* p = (const uint8_t*)ld<uint64_t>(cfg + 0xbe0);
    val(0, kDilStart), val(0, asset), val(0, p ? ld<uint32_t>(p + 0xc) : 0u);
  }
  void DilationEnd() override { val(0, kDilEnd); }
  void DilationRate(float r) override { val(0, kDilRate), val(0, bits(r)); }
  void Cache1a0(uint64_t t, bool) override { val(0, kC1a0), val(0, idx(t)); }
  void Cache260Lock() override { val(0, kC260); }
  void HeroFlag(float v) override {
    comp(0, kFlagCls);
    val(0, kHeroFlag), val(0, bits(v));
  }
  bool InputContextGlobal() override { return c.gInput; }
  void InputContext(bool push) override { val(0, push ? kInPush : kInPop); }
  bool InputContextAllows(uint32_t id) override { return val(0, kInAllows), val(0, id), c.inAllows; }
  void CameraEnter(bool strike, uint32_t t) override {
    if (strike) {
      val(0, kCam), val(0, 1u), val(0, 0x3a8u), val(0, 0xbu), val(0, uint8_t(1));
      val(0, kCam), val(0, 2u), val(0, 4000u), val(0, t);
    } else {
      val(0, kCam), val(0, 1u), val(0, 0x3a8u), val(0, ld<uint32_t>(c.cam + 0x788)), val(0, uint8_t(1));
    }
    put<uint32_t>(c.cam + 0x80, 1), put<uint32_t>(c.cam + 0x84, 2);
  }
  void CameraExit(bool toFlight, bool strike) override {
    put<uint32_t>(c.cam + 0x80, 1), put<uint32_t>(c.cam + 0x84, 2);
    if (toFlight) {
      val(0, kCam), val(0, 1u), val(0, 0x3a8u), val(0, 0xbu), val(0, uint8_t(1));
    } else {
      val(0, kCam), val(0, 3u), val(0, 4000u);
      val(0, kCam), val(0, 4u), val(0, 0u), val(0, 0u);
      val(0, kCam), val(0, 5u), val(0, 0x3a8u), val(0, uint8_t(1));
      if (strike) val(0, kC1a0Off);
    }
  }
  uint32_t StrikeCameraRequest(uint32_t) override { return val(0, kCamReq), c.camReq; }
  void StrikePause(uint32_t t) override {
    val(0, kCfg), val(0, kResolve), val(0, t), val(0, kTis), val(0, kPause), val(0, t);
  }
  void Rumble3553(uint32_t t) override { val(0, kRumble3553), val(0, t); }
  void Rumble58() override { val(0, kRumble58); }
  void HeroLock(uint64_t t) override { val(0, kLock), val(0, idx(t)); }
  void HeroUnlock() override {
    if (ld<uint64_t>(c.cache + 0x1a8)) val(0, kUnlock);
  }
  void FaceLock() override { val(0, kFaceLock); }
  void TrackerAttach(uint64_t t) override { val(0, kTracker), val(0, idx(t)); }
  void JustFrame() override {
    if (comp(0, kJustCls)) c.comps[0][7][0x54] = 1;
  }
  void CombatStart() override { val(0, kCombat), val(0, kCombatEnd); }
  void CombatEnd() override { val(0, kCombat); }
  bool Cache110Present() override { return ld<uint64_t>(c.cache + 0x110) != 0; }
  bool Cache110Find() override { return c.c110Find; }
  void Cache110Off() override { val(0, kC110Off); }
  void Cache110Mark(uint32_t t) override {
    if (c.c110Find) val(0, kC110Mark), val(0, t);
  }
  void ReleaseHandle(uint32_t* h) override { val(0, kRelease), val(0, *h); }
  bool tm(int slot) { return val(0, kTm), val(0, slot), c.tmRes[(slot >> 4) & 15]; }
  bool TmVf260(uint64_t t) override { return val(0, kTm), val(0, 0x260), val(0, idx(t)), val(0, uint8_t(1)), c.tmRes[6]; }
  bool TmVf4e0(uint64_t t) override { return val(0, kTm), val(0, 0x4e0), val(0, idx(t)), c.tmRes[14]; }
  bool TmVf4f0(uint64_t t) override { return val(0, kTm), val(0, 0x4f0), val(0, idx(t)), c.tmRes[15]; }
  bool TmVf268(uint64_t t, uint32_t k, uint8_t fl, bool loc, uint32_t d) override {
    val(0, kTm), val(0, 0x268), val(0, idx(t)), val(0, k), val(0, fl), val(0, uint8_t(loc)), val(0, d);
    return c.tmRes[6];
  }
  bool TmVf168(const uint8_t q[0x90]) override { return val(0, kTm), val(0, 0x168), put_bytes(0, q, 0x90), c.tmRes[6]; }
  bool TmVf1a0() override { return tm(0x1a0); }
  bool TmVf4e8(uint64_t t) override { return val(0, kTm), val(0, 0x4e8), val(0, idx(t)), c.tmRes[14]; }
  bool TmVf2f8(uint32_t t, const uint32_t p[3]) override {
    val(0, kTm), val(0, 0x2f8), val(0, t), put_bytes(0, p, 12);
    return c.tmRes[15];
  }
  bool TmVfC8() override { return val(0, kTm), val(0, 0xc8), c.tmRes[12]; }
  bool TmVfF8() override { return val(0, kTm), val(0, 0xf8), c.tmRes[15]; }
  bool ModeB() override { return val(0, kModeB), c.modeB; }
  bool GraphLayerEnded() override { return !(c.graph[0xa0] & 1) || (c.graph[0xa8] & 1); }
  bool GraphClipDone(float dt) override { return val(0, kClipDone), val(0, bits(dt)), c.clipDone; }
  float GraphTime() override { return val(0, kGTime), c.gtime; }
  float GraphDuration() override { return val(0, kGDur), c.gdur; }
  bool AnimTransition(const TransitionWindow& w) override { return val(0, kWindow), put_bytes(0, &w, 0x30), c.window; }
};

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 300000;
  ts::Checker k{"state_web_line_fire_local_oracle"};
  Rng r(23);
  const std::pair<uint32_t, const void*> patches[] = {
      {0x119f2a0, (const void*)&s_init},      {0x3678b70, (const void*)&s_onEnter},  {0x119f330, (const void*)&s_onExit},
      {0x29b9ef0, (const void*)&s_handler},   {0x29ba030, (const void*)&s_drvUpd},   {0x119fae0, (const void*)&s_resend},
      {0x3673d70, (const void*)&s_tis},       {0x3673d20, (const void*)&s_tip},      {0x29ba820, (const void*)&s_dt},
      {0x28a5370, (const void*)&s_clock},     {0x36743a0, (const void*)&s_proc},     {0x29ba530, (const void*)&s_isA},
      {0x29bd7b0, (const void*)&s_handle},    {0x3505f00, (const void*)&s_msgType},  {0x3093b20, (const void*)&s_field},
      {0x3505730, (const void*)&s_setField},  {0x3678bf0, (const void*)&s_send},     {0x34d2e50, (const void*)&s_idOf},
      {0x34d2ae0, (const void*)&s_handleOf},  {0x28a8970, (const void*)&s_resolve},  {0x378800, (const void*)&s_pos},
      {0x29ba760, (const void*)&s_heroPos},   {0x3471140, (const void*)&s_alive},    {0x29bea20, (const void*)&s_compA},
      {0x29bd860, (const void*)&s_compB},     {0xfdd420, (const void*)&s_wamBusy},   {0xf14620, (const void*)&s_chase},
      {0x62e4c0, (const void*)&s_wstOk},      {0x62e4b0, (const void*)&s_wstYank},   {0x62e1d0, (const void*)&s_wstFlag},
      {0x42f600, (const void*)&s_attack},     {0x10b7370, (const void*)&s_cfg},      {0x10563c0, (const void*)&s_downTime},
      {0x1056910, (const void*)&s_downOnly},  {0x1056430, (const void*)&s_held},     {0x1056720, (const void*)&s_pressed},
      {0x1056b90, (const void*)&s_consume},   {0x381260, (const void*)&s_action8},   {0xfc5590, (const void*)&s_qInit},
      {0xfc7740, (const void*)&s_query},      {0xfc8c70, (const void*)&s_follow},    {0xfbe2c0, (const void*)&s_move},
      {0x10481a0, (const void*)&s_collT},     {0x10ddbd0, (const void*)&s_record},   {0x10de410, (const void*)&s_tvalid},
      {0x10ddde0, (const void*)&s_tflags},    {0x10d2f20, (const void*)&s_collEntry}, {0x1460ac0, (const void*)&s_yankType},
      {0x1460360, (const void*)&s_yankAllowed}, {0x1460790, (const void*)&s_yankDir}, {0x1460d00, (const void*)&s_yankConsume},
      {0x29ba730, (const void*)&s_heroHandle}, {0x2a3eea0, (const void*)&s_heroMsg}, {0x29bfbe0, (const void*)&s_ciOf},
      {0x2daf1b0, (const void*)&s_dilStart},  {0x2daf240, (const void*)&s_dilEnd},   {0x2db0130, (const void*)&s_dilRate},
      {0x10f8ca0, (const void*)&s_c1a0},      {0x10f9020, (const void*)&s_c1a0Off},  {0x1162110, (const void*)&s_c260},
      {0xf271f0, (const void*)&s_heroFlag},   {0xf7df50, (const void*)&s_camA},      {0xf79810, (const void*)&s_camB},
      {0xf79850, (const void*)&s_camC},       {0x105c380, (const void*)&s_camD},     {0xf7bfc0, (const void*)&s_camE},
      {0x105aac0, (const void*)&s_camReqA},   {0x1060330, (const void*)&s_camReqB},  {0x9d7660, (const void*)&s_pauseA},
      {0x2c97530, (const void*)&s_view},      {0x9d9470, (const void*)&s_pauseSend}, {0xaa1c30, (const void*)&s_rumble3553},
      {0xf272a0, (const void*)&s_lock},       {0xf26f10, (const void*)&s_unlock},    {0x1160d90, (const void*)&s_faceLock},
      {0x28a42c0, (const void*)&s_tracker},   {0x1288ca0, (const void*)&s_trackerSet}, {0x1039690, (const void*)&s_c110Find},
      {0x9d6ce0, (const void*)&s_c110Off},    {0x9d6d70, (const void*)&s_c110Mark},  {0x10395c0, (const void*)&s_combat},
      {0x9cc870, (const void*)&s_combatMsg},  {0x29bd730, (const void*)&s_release},  {0x108ac00, (const void*)&s_modeB},
      {0x28cb900, (const void*)&s_clipDone},  {0x28cc750, (const void*)&s_gtime},    {0x28cc330, (const void*)&s_gdur},
      {0x11a0de0, (const void*)&s_window},
  };
  for (auto [a, fn] : patches) o.exe.patch_jump(a, fn);
  c.procVt[0x48 / 8] = (const void*)&s_procCi;
  c.tmVt[0x260 / 8] = (const void*)&s_tm<0x260>;
  c.tmVt[0x4e0 / 8] = (const void*)&s_tm<0x4e0>;
  c.tmVt[0x4f0 / 8] = (const void*)&s_tm<0x4f0>;
  c.tmVt[0x268 / 8] = (const void*)&s_tm<0x268>;
  c.tmVt[0x168 / 8] = (const void*)&s_tm<0x168>;
  c.tmVt[0x1a0 / 8] = (const void*)&s_tm<0x1a0>;
  c.tmVt[0x4e8 / 8] = (const void*)&s_tm<0x4e8>;
  c.tmVt[0x2f8 / 8] = (const void*)&s_tm<0x2f8>;
  c.tmVt[0xc8 / 8] = (const void*)&s_tmC8;
  c.tmVt[0xf8 / 8] = (const void*)&s_tmF8;
  c.c60Vt[0x50 / 8] = (const void*)&s_inPush;
  c.c60Vt[0x58 / 8] = (const void*)&s_inPop;
  c.c60Vt[0x70 / 8] = (const void*)&s_inAllows;
  c.c300Vt[0x58 / 8] = (const void*)&s_rumble58;
  c.camVt[0xf0 / 8] = (const void*)&s_camVf0;
  put64(c.tm, c.tmVt), put64(c.c60, c.c60Vt), put64(c.c300, c.c300Vt), put64(c.cam, c.camVt);

  WebLineFireLocalGlobals g{};
  uint8_t& gDir = o.exe.ref<uint8_t>(0x99e8081);
  uint8_t& gCam = o.exe.ref<uint8_t>(0x99e8080);
  float& gPull = o.exe.ref<float>(0x99e8084);
  g.yankHold = o.exe.ref<float>(0x99c9b84);
  uint32_t& gFrame = o.exe.ref<uint32_t>(0xc10e6f4);
  using F1 = MSABI void (*)(void*);
  using F2 = MSABI void (*)(void*, const void*);
  using FB = MSABI bool (*)(void*);
  using FA = MSABI void (*)(void*, float);
  using FL = MSABI void (*)(void**, int, float);
  auto o_init = o.fn<F1>(0x1289f50);
  auto o_enter = o.fn<F2>(0x1289fe0);
  auto o_check = o.fn<FB>(0x128a460);
  auto o_exit = o.fn<F2>(0x128aed0);
  auto o_a = o.fn<FA>(0x128bec0);
  auto o_b = o.fn<FL>(0x128b170);
  const char* names[] = {"vf10", "OnEnter", "CheckTransitions", "OnExit", "batch A", "batch B"};
  int counts[6] = {}, trues = 0;
  static const uint32_t kSt[] = {0x2500434, 0x28320e0e, 0xa037459e, 0xcebd9429, 0x1234, 0};
  for (int i = 0; i < n; ++i) {
    // the Local
    for (size_t w = 0x140; w < sizeof c.local; w += 4) put<uint32_t>(c.local + w, uint32_t(r.next()));
    auto lf = [&](size_t off, float lo, float hi) { put<float>(c.local + off, pick(r, lo, hi)); };
    put<uint32_t>(c.local + 0x140, uint32_t(r.next() % 4));
    put<uint32_t>(c.local + 0x144, uint32_t(r.next() % 8));
    put<uint32_t>(c.local + 0x148, r.chance(60) ? 0 : uint32_t(r.next() % 8));
    put<uint32_t>(c.local + 0x15c, uint32_t(r.next() % 8));
    static const uint32_t kTypes[] = {9, 0x5b, 0x11, 0xd, 0x12, 0x87, 0x26, 0x5c, 0x5d, 10, 0x13, 3, 0};
    put<uint32_t>(c.local + 0x168, kTypes[r.next() % 13]);
    put<uint32_t>(c.local + 0x16c, kTypes[r.next() % 13]);
    put<uint32_t>(c.local + 0x170, uint32_t(r.next() % 5));
    put<uint32_t>(c.local + 0x174, r.chance(50) ? 0 : uint32_t(r.next() % 8));
    for (size_t off = 0x184; off < 0x1b0; off += 4) lf(off, -0.5f, 2);
    put<uint32_t>(c.local + 0x1b0, uint32_t(r.next()));
    lf(0x1c0, -0.5f, 2), lf(0x1c4, -1, 2), lf(0x1c8, -400, 400), lf(0x1cc, -1, 2);
    put<uint32_t>(c.local + 0x1d0, uint32_t(r.next() % 8));
    put64(c.local + 0x10, c.actor[0]);
    put64(c.local + 0x48, c.cfg + 0xf80);
    put64(c.local + 0x110, c.tm);
    put64(c.local + 0x128, c.cache);
    put<float>(c.local + 0x18, 1.0f);
    c.local[0x25] = 1;
    // the processor
    for (size_t w = 0x100; w < sizeof c.proc; w += 4) put<uint32_t>(c.proc + w, uint32_t(r.next()));
    put64(c.proc, c.procVt);
    put64(c.proc + 0xf0, c.cache);
    if (r.chance(80)) c.proc[0x100] = uint8_t(r.next() % 3);  // phase: 0 firing, 1 attached
    c.proc[0x100] = uint8_t(r.next() % 3);
    for (size_t off : {0x178, 0x17c, 0x1b8, 0x1d4}) put<float>(c.proc + off, pick(r, -0.5f, 2));
    put<uint32_t>(c.proc + 0x124, r.chance(80) ? 5 : 9);
    put<uint32_t>(c.proc + 0x140, r.chance(30) ? 0x1d2e1462 : 0xb9161f1f);
    put<uint32_t>(c.proc + 0x13c, uint32_t(r.next() % 8));
    // the world
    std::memset(c.cache, 0, sizeof c.cache);
    put64(c.cache + 0x50, c.graph), put64(c.cache + 0x60, c.c60), put64(c.cache + 0x108, c.cam);
    put64(c.cache + 0x110, r.chance(70) ? c.c110 : nullptr), put64(c.cache + 0x130, c.cfg + 0xe00 - 0x2bbe8);
    put64(c.cache + 0x1a8, r.chance(80) ? c.c1a8 : nullptr), put64(c.cache + 0x1c0, r.chance(20) ? c.cfg : nullptr);
    put64(c.cache + 0x300, c.c300), put64(c.cache + 0x260, c.cfg + 0x10), put64(c.cache + 0x1f8, c.cfg + 0x20);
    put64(c.cache + 0x68, c.cfg + 0x30), put64(c.cache + 0x178, c.cfg + 0x40), put64(c.cache + 0x208, c.cfg + 0x50);
    put64(c.cache + 0x128, c.cfg + 0x60), put64(c.cache + 0x138, c.cfg + 0x70), put64(c.cache + 0x1a0, c.cfg + 0x80);
    for (size_t w = 0x400; w < 0xc00; w += 4) put<float>(c.cfg + w, pick(r, -1, 3));
    put64(c.cfg + 0xbe0, r.chance(50) ? c.cfg + 0x90 : nullptr);
    for (int a = 0; a <= kTargets; a++) {
      c.mat[a].r[3] = {pick(r, -50, 50), pick(r, -10, 10), pick(r, -50, 50), 1};
      put64(c.actor[a], &c.mat[a]);
      put<uint16_t>(c.actor[a] + 0x88, r.chance(50) ? 0 : 2);
      put<uint16_t>(c.actor[a] + 8, uint16_t(a + 1)), put<uint32_t>(c.actor[a] + 0xc, uint32_t(a * 0x1111 + 3));
      for (int s = 0; s < 8; s++) c.hasComp[a][s] = r.chance(45);
    }
    for (auto& id : c.resolve) id = r.chance(30) ? -1 : int(1 + r.next() % kTargets);
    c.procIsWlf = r.chance(90);
    c.alive = r.chance(80), c.wamBusy = r.chance(50), c.chase9 = r.chance(30), c.wstOk = r.chance(70);
    c.wstYank = r.chance(30), c.wstFlag = r.chance(40), c.attack = r.chance(40), c.held = r.chance(50);
    c.pressed = r.chance(30), c.queryOk = r.chance(50), c.moveOk = r.chance(60), c.tvalid = r.chance(70);
    c.collEntOk = r.chance(70), c.inAllows = r.chance(50), c.modeB = r.chance(30), c.clipDone = r.chance(40);
    c.window = r.chance(50), c.c110Find = r.chance(50), c.gInput = gDir = r.chance(40);
    gCam = r.chance(50), gPull = r.chance(50) ? -1.0f : pick(r, 0, 1);
    for (auto& b : c.tmRes) b = r.chance(25);
    for (auto& b : c.collEnt) b = r.chance(70) ? 0 : 1;
    for (auto& b : c.qFill) b = uint8_t(r.next());
    for (size_t w = 0; w < sizeof c.move; w += 4) put<uint32_t>(c.move + w, uint32_t(r.next()));
    put<int32_t>(c.move + 0x68, int32_t(r.next() % 4) - 1);
    put<uint32_t>(c.mgr + 0xc0, uint32_t(r.next() % 3));
    c.graph[0xa0] = uint8_t(r.next()), c.graph[0xa8] = uint8_t(r.next());
    c.idOfH = uint32_t(r.next() % 8), c.action8 = r.chance(70) ? 0 : 0x1357, c.followMove = uint32_t(r.next() % 8);
    c.tflags = uint32_t(r.next() % 4), c.yankType = kTypes[r.next() % 13], c.yankAllowed = uint32_t(r.next() % 3);
    c.camReq = uint32_t(r.next()), c.mgrHandle = 5;
    c.yankDir[0] = int32_t(r.next() % 6), c.yankDir[1] = int32_t(r.next() % 0x90), c.yankDir[2] = 0x10, c.yankDir[3] = 0;
    c.tis = pick(r, -0.1f, 3), c.tip = pick(r, -0.1f, 3), c.dt = pick(r, 0, 0.05f), c.gtime = pick(r, -0.1f, 2);
    c.gdur = pick(r, -0.1f, 3), c.clock = r.uni(0, 100), c.downTime = r.uni(0, 100);
    for (auto& v : c.rec) v = pick(r, -2, 2);
    c.heroPos = vec(r, 50);
    g.dirYank = gDir, g.camera = gCam, g.pullTime = gPull, g.frame = gFrame = uint32_t(r.next() % 100);
    if (r.chance(10)) c.gtime = ld<float>(c.proc + 0x178);
    if (r.chance(10)) c.tip = ld<float>(c.proc + 0x178);
    if (r.chance(5)) c.tis = ld<float>(c.local + 0x1c0);
    // boundary-equal sampling: values the port's compares meet exactly
    if (r.chance(5)) c.rec[3] = r.chance(50) ? 0.8f : ld<float>(c.local + 0x1c4);
    if (r.chance(8)) {
      const float at = ld<float>(c.proc + 0x17c);
      c.gtime = (at >= 0.0f ? at : ld<float>(c.proc + 0x178)) + 0.0334f;
      if (r.chance(50))  // CheckTransitions' strike mode 5 at that time
        put<uint32_t>(c.local + 0x1d0, 5), put<uint32_t>(c.local + 0x140, 1), c.proc[0x100] = 1;
    }
    if (r.chance(8))
      for (int a = 0; a <= kTargets; a++) c.mat[a].r[3].y = c.heroPos.y - ld<float>(c.cfg + 0x6d8);
    if (r.chance(10)) {  // the hero at the origin, actors on the x axis or 1.4 off it (Retarget's 1.4 m and the end)
      c.heroPos = {0, 0, 0};
      for (int a = 0; a <= kTargets; a++)
        c.mat[a].r[3] = {float(1 + r.next() % 4), r.chance(50) ? 0.0f : 1.4f, 0, 1};
    }
    // one entry
    int which = int(r.next() % 6);
    if (which == 2 || which == 4) c.procIsWlf = true;
    counts[which]++;
    alignas(16) uint8_t data[0x70] = {};
    for (size_t w = 0; w < 0x69; w++) data[w] = uint8_t(r.next());
    WebLineFireData& d = *reinterpret_cast<WebLineFireData*>(data);
    d.target = r.next() % 8;
    d.stance = kSt[r.next() % 6];
    d.f2f = r.chance(50) ? 0 : uint32_t(r.next());
    const uint32_t nextCls = r.chance(40) ? 0xb258680 : 0xb23ea10;
    const float dt = r.chance(5) ? ext(r) : r.uni(0, 0.05f);
    WebLineFireLocal port;
    std::memcpy(&port, c.local, sizeof port);
    alignas(16) uint8_t procBefore[0x1e0], cfgBefore[0x1000], camBefore[0x1000], comps0[8][0x80];
    std::memcpy(procBefore, c.proc, sizeof procBefore);
    std::memcpy(cfgBefore, c.cfg, sizeof cfgBefore);
    std::memcpy(camBefore, c.cam, sizeof camBefore);
    std::memcpy(comps0, c.comps[0], sizeof comps0);
    for (auto& l : c.log) l.clear();
    gHandlers = 0;
    bool want = false;
    void* list[1] = {c.local};
    switch (which) {
      case 0: o_init(c.local); break;
      case 1: o_enter(c.local, data); break;
      case 2: want = o_check(c.local); break;
      case 3: o_exit(c.local, (const void*)(img() + nextCls)); break;
      case 4: o_a(c.local, dt); break;
      case 5: o_b(list, 1, dt); break;
    }
    alignas(16) uint8_t wantLocal[0x1e8], cfgWant[0x1000], camWant[0x1000];
    std::memcpy(wantLocal, c.local, sizeof wantLocal);
    std::memcpy(cfgWant, c.cfg, sizeof cfgWant);
    std::memcpy(camWant, c.cam, sizeof camWant);
    std::memcpy(c.proc, procBefore, sizeof procBefore);
    std::memcpy(c.cfg, cfgBefore, sizeof cfgBefore);
    std::memcpy(c.cam, camBefore, sizeof camBefore);
    std::memcpy(c.comps[0], comps0, sizeof comps0);
    Port e;
    bool got = false;
    switch (which) {
      case 0: WlflInitDriver(port, e); break;
      case 1: WlflOnEnter(port, d, e); break;
      case 2: got = WlflCheckTransitions(port, g, e); break;
      case 3: WlflOnExit(port, nextCls, e); break;
      case 4: WlflBatchA(port, dt, g, e); break;
      case 5: WlflBatchB(port, dt * 1.0f, g, e); break;
    }
    const uint8_t* pb = reinterpret_cast<const uint8_t*>(&port);
    k.eq_bytes({pb + 0x140, 0xa8}, {wantLocal + 0x140, 0xa8}, names[which], i);
    k.eq_bytes(c.log[0], c.log[1], "calls", i);
    k.eq_u32(got, want, "result", i);
    k.eq_bytes({c.cfg + 0xe00, 1}, {cfgWant + 0xe00, 1}, "collider busy bit", i);
    k.eq_bytes({c.cam + 0x80, 8}, {camWant + 0x80, 8}, "camera +0x80", i);
    trues += want;
    if (getenv("DBG") && (c.log[0] != c.log[1] || std::memcmp(pb + 0x140, wantLocal + 0x140, 0xa8)) && k.failed < 8) {
      std::fprintf(stderr, "case %d %s\n", i, names[which]);
      for (int w = 0; w < 2; w++) {
        for (size_t q = 0; q < c.log[w].size(); q++) std::fprintf(stderr, "%02x", c.log[w][q]);
        std::fprintf(stderr, "\n");
      }
      for (int q = 0x140; q < 0x1e8; q += 4)
        if (std::memcmp(pb + q, wantLocal + q, 4))
          std::fprintf(stderr, "  +%03x got %08x want %08x\n", q, ld<uint32_t>(pb + q), ld<uint32_t>(wantLocal + q));
    }
  }
  for (int w = 0; w < 6; w++) std::fprintf(stderr, "%s: %d cases\n", names[w], counts[w]);
  std::fprintf(stderr, "CheckTransitions true: %d\n", trues);
  return k.report();
}
