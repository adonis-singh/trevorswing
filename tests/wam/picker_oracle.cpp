// Oracle tests of the WAM attack picker port (port/wam/picker.cpp, moves.cpp; msm2/wam_picker.h): the original
// functions run from Spider-Man2.exe (mapped at 0x140000000) on the same picker, hero objects and move pool as the port.
// Every engine call (WamPickerEngine) of the original is a stub answering from the same scripted engine as the port's
// calls: per call kind a stream of random answers, reset before each side runs; the calls each side makes (kind and
// arguments) are logged and compared. The move pool is the exe's global WAMGraphSystem 0x1499c9ba0, converted from and
// to the port's WamSystem around each original run. The hero's HeroButtonCache is a real one (its hash map built from
// its slots), so the original's button queries run natively. Graph runs (modes candidates / pick / query) go through the
// port's graph runtime (msm2/wam_graph.h, Peter's snapshot) on both sides: the original's instance lookup 0xfcd320, run
// 0xfccf40 / 0xfccb10 / 0xfccb80 and the NodeGraph signal calls are stubs into it.
// Needs the game files. Usage: wam_picker_oracle <mode> [cases] [graph .twam]
#include <asm/prctl.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include "../common/recording.h"
#include "msm2/wam_picker.h"
#include "oracle.h"

using namespace msm2;
using namespace msm2::wam;
using msm2::state::WamPicker;

#define MSABI __attribute__((ms_abi))

namespace {

template <class T> T Get(const uint8_t* p, size_t off) {
  T v;
  std::memcpy(&v, p + off, sizeof v);
  return v;
}
template <class T> void Put(uint8_t* p, size_t off, T v) { std::memcpy(p + off, &v, sizeof v); }

struct Rng {
  uint64_t s;
  explicit Rng(uint64_t seed) : s(seed * 0x9e3779b97f4a7c15ull + 0x632be59bd9b4e019ull) {}
  uint64_t next() {
    uint64_t z = (s += 0x9e3779b97f4a7c15ull);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
  }
  uint32_t u32() { return uint32_t(next()); }
  double uni(double a, double b) { return a + (b - a) * double(next() >> 11) * 0x1p-53; }
  bool chance(int pct) { return int(next() % 100) < pct; }
  // A float around the given values: one of them, near them, special values.
  float pick(std::initializer_list<float> v) {
    const uint64_t r = next() % 100;
    const float* a = v.begin();
    const float x = a[next() % v.size()];
    if (r < 50) return x;
    if (r < 75) return x + float(uni(-0.05, 0.05));
    if (r < 80) return NAN;
    if (r < 85) return -x;
    return float(uni(-2, 2));
  }
};

// ---- Thread setup: the static guards (gs:[0x58] TLS) count as done -----------------------------------------------

alignas(16) uint8_t g_teb[0x2000];
alignas(16) uint8_t g_tls[0x200];
void* g_tlsvec[4];
void ThreadSetup() {
  uint64_t self = uint64_t(g_teb);
  std::memcpy(g_teb + 0x30, &self, 8);
  *reinterpret_cast<int32_t*>(g_tls + 0x160) = 0x7fffffff;
  for (auto& v : g_tlsvec) v = g_tls;
  void* tv = g_tlsvec;
  std::memcpy(g_teb + 0x58, &tv, 8);
  if (syscall(SYS_arch_prctl, ARCH_SET_GS, self) != 0) {
    std::perror("arch_prctl");
    std::abort();
  }
}

// ---- The arena: the hero's objects at fixed addresses ------------------------------------------------------------

constexpr uint64_t kArena = 0x310000000ull, kArenaSize = 0x40000;
uint8_t* A(uint64_t off) { return reinterpret_cast<uint8_t*>(kArena + off); }
constexpr uint64_t kPicker = 0x0000, kCache = 0x1000, kButtons = 0x2000, kBtnKeys = 0x5000, kBtnVals = 0x5200,
                   kActor = 0x6000, kMatrix = 0x6100, kLockObj = 0x6200, kLockVt = 0x6300, kC148 = 0x6400,
                   kLockC = 0x6500, kTp = 0x7000, kHunter = 0x8000, kUser = 0x8400, kComp60 = 0x8800,
                   kStatic = 0x9000, kQuery = 0x9800, kCtx = 0xa000, kOut = 0xb000, kWho = 0xc000, kTargetActor = 0xc100,
                   kTargetMatrix = 0xc200, kWamTarget = 0xc300, kMover = 0xd000, kAe905 = 0xe000, kMoverEnd = 0x13000,
                   kBlock = 0x14000, kMapKeys = 0x15000, kMapVals = 0x16000, kSpare = 0x18000;
constexpr size_t kAe905Size = 0x1200;

WamPicker& P() { return *reinterpret_cast<WamPicker*>(A(kPicker)); }
input::ButtonCache& Btn() { return *reinterpret_cast<input::ButtonCache*>(A(kButtons)); }
hunter::Hunter& Hun() { return *reinterpret_cast<hunter::Hunter*>(A(kHunter)); }

// ---- The scripted engine -----------------------------------------------------------------------------------------

enum Kind : uint32_t {
  kTpUpdate, kTpPost, kLockUpd, kStickAmt, kStickDir, kStickAdj, kInWin, kAnimT, kInMap, kAbility, kU430, kU480,
  kTPick, kHeroPos, kBatchSet, kBatchClr, kTMode, kUserState, kZip, kMotion, kActorOf, kActorPos, kHandleOf, kMove,
  kCacheHandle, kClock, kComboReset, kRandom, kSph, kTCtx, kUCtx, kTList1, kTList2, kTList3, kTGraph, kTRec190,
  kReach, kCallback, kUGraph, kKB, kTagAdd, kTagRem, kTTagAdd, kTTagRem, kGMgr, kGInst, kC60Has, kC60Graph, kDriver,
  kSetting, kWeb1, kWeb3, kWeb2, kEf1, kEf2, kCurAnim, kAcqAnim, kRelAnim, kAsset, kAnimLen, kCfgBegin, kCfgFloat,
  kCfgRange, kAnimReq, kAnimPlay, kHasRec, kKindCount
};

// What a run asked: the kind and the arguments, in order.
using Log = std::vector<uint64_t>;

struct Script {
  uint64_t seed = 0;
  uint32_t n[kKindCount] = {};
  Log log;
  void reset(uint64_t s) {
    seed = s;
    std::memset(n, 0, sizeof n);
    log.clear();
  }
  // The i-th answer of a kind: a fixed function of (seed, kind, i).
  Rng draw(Kind k) { return Rng(seed ^ (uint64_t(k) << 40) ^ (uint64_t(n[k]++) << 20)); }
  void note(Kind k, std::initializer_list<uint64_t> args) {
    log.push_back(0xa000 + k);
    for (uint64_t a : args) log.push_back(a);
  }
};

uint64_t Bits(float f) {
  uint32_t u;
  std::memcpy(&u, &f, 4);
  return u;
}
uint64_t Bits(double d) {
  uint64_t u;
  std::memcpy(&u, &d, 8);
  return u;
}

// Per-case settings of what the scripted answers look like.
struct Odds {
  int lockC = 60, lockState2 = 30, tpickHit = 30, aimMode1 = 50, zip = 10, motion = 50, hasAe905 = 50,
      comp60 = 50, graphFound = 90, driver = 50, mover = 50, hasRec = 80, rec190 = 70, asset = 85, actorFound = 50;
};

struct OracleWorld;
OracleWorld* g_w = nullptr;

struct OracleEngine final : WamPickerEngine {
  Script sc;
  Odds odds;
  WamSystem sys;
  Instance* inst = nullptr;
  uint8_t* lockC = nullptr;
  hunter::HunterEngine* hunterEngine = nullptr;
  Vec3 heroPos{};
  uint64_t heroActor = 0, targetActor = 0;
  uint32_t heroHandle = 0, targetHandle = 0;

  WamSystem& System() override { return sys; }
  input::ButtonCache& Buttons() override { return Btn(); }
  float StickAmount() override {
    Rng r = sc.draw(kStickAmt);
    sc.note(kStickAmt, {});
    return r.pick({0.0f, 0.5f, 1.0f});
  }
  Vec3 StickDirection() override {
    Rng r = sc.draw(kStickDir);
    sc.note(kStickDir, {});
    return Vec3{r.pick({0.0f, 1.0f}), r.pick({0.0f}), r.pick({0.0f, 1.0f})};
  }
  void StickAdjust(Vec3* d, float* a) override {
    Rng r = sc.draw(kStickAdj);
    sc.note(kStickAdj, {Bits(d->x), Bits(d->y), Bits(d->z), Bits(*a)});
    if (r.chance(50)) {
      d->x = r.pick({0.0f, 0.7f});
      *a = r.pick({0.0f, 1.0f});
    }
  }
  float InputWindow() override {
    Rng r = sc.draw(kInWin);
    sc.note(kInWin, {});
    return r.pick({0.2f, 0.4f, 0.6f, 1.0f});
  }
  float AnimTime() override {
    Rng r = sc.draw(kAnimT);
    sc.note(kAnimT, {});
    return r.pick({0.0f, 0.3f, 0.6f, 1.0f});
  }
  uint32_t InputAction(uint32_t input) override {
    sc.note(kInMap, {input});
    return input == 0 ? 0 : input * 0x9e3779b1u | 1;
  }
  bool AbilityLocked(uint32_t lock) override {
    Rng r = sc.draw(kAbility);
    sc.note(kAbility, {lock});
    return r.chance(30);
  }
  const uint8_t* HeroMatrix() override { return Get<const uint8_t*>(A(kActor), 0); }
  uint32_t HeroHandle() override { return heroHandle; }
  Vec3 HeroPosition() override {
    sc.note(kHeroPos, {});
    return heroPos;
  }
  uint8_t TraversalMode() override { return A(kC148)[0x48]; }
  const Vec3* HeroMotion() override {
    Rng r = sc.draw(kMotion);
    sc.note(kMotion, {});
    if (!r.chance(odds.motion)) return nullptr;
    static Vec3 v;
    v = Vec3{r.chance(50) ? 0.0f : r.pick({1.0f}), r.chance(70) ? 0.0f : r.pick({1.0f}), r.chance(70) ? 0.0f : NAN};
    return &v;
  }
  bool HeroZipLaunching() override {
    Rng r = sc.draw(kZip);
    sc.note(kZip, {});
    return r.chance(odds.zip);
  }
  uint32_t HeroCacheHandle() override {
    sc.note(kCacheHandle, {});
    return 0x1234567;
  }
  const uint8_t* HeroComponentAe905c0() override {
    return A(kAe905)[kAe905Size - 1] ? A(kAe905) : nullptr;
  }
  double ActorClock() override {
    Rng r = sc.draw(kClock);
    sc.note(kClock, {});
    return r.uni(0, 3);
  }
  float ComboResetTime() override {
    Rng r = sc.draw(kComboReset);
    sc.note(kComboReset, {});
    return r.pick({0.5f, 1.0f});
  }
  uint32_t Random() override {
    Rng r = sc.draw(kRandom);
    sc.note(kRandom, {});
    return r.u32();
  }
  uint8_t* LockComponent() override { return lockC; }
  void LockComponentUpdate(uint8_t* c) override {
    Rng r = sc.draw(kLockUpd);
    sc.note(kLockUpd, {uint64_t(c)});
    if (r.chance(40)) Put<int32_t>(c, 0x4c, int32_t(r.next() % 4));
  }
  hunter::Hunter* SwingHunter() override { return &Hun(); }
  hunter::HunterEngine& HunterEngine() override { return *hunterEngine; }
  bool SwingAttachPoint(const Vec3& from) override {
    Rng r = sc.draw(kSph);
    sc.note(kSph, {Bits(from.x), Bits(from.y), Bits(from.z)});
    return r.chance(50);
  }
  void TargetPickerUpdate() override { sc.note(kTpUpdate, {}); }
  void TargetPickerPost() override { sc.note(kTpPost, {}); }
  uint8_t* TargetPickerComponent() override { return A(kTp); }
  uint32_t* TargetPick(WamPicker* p, uint32_t* out, const uint8_t* dir, uint32_t* o4, uint8_t* o5, uint8_t* o6,
                       uint64_t* o7, uint64_t a8) override {
    Rng r = sc.draw(kTPick);
    sc.note(kTPick, {uint64_t(p), Get<uint64_t>(dir, 0), Get<uint64_t>(dir, 8), Get<uint64_t>(dir, 0x10), uint64_t(o4 != 0),
                     uint64_t(o5 != 0), uint64_t(o7 != 0), a8, Get<uint64_t>(o6, 0), Get<uint64_t>(o6, 0x18),
                     Get<uint64_t>(o6, 0x20), o6[0x28], Get<uint32_t>(o6, 0x2c), Get<uint64_t>(o6, 0x30),
                     Get<uint32_t>(o6, 0x38)});
    *out = r.chance(odds.tpickHit) ? targetHandle : 0;
    if (o4) *o4 = r.chance(50) ? r.u32() : 0;
    if (o5) *o5 = uint8_t(r.next() % 3);
    if (o7) *o7 = r.chance(50) ? r.next() : 0;
    return out;
  }
  void TargetContext(WamPicker* p, uint8_t* tctx, const uint8_t* block) override;
  void TargetList1(uint8_t* l, uint32_t t) override { TargetList(kTList1, l, t); }
  void TargetList2(uint8_t* l, uint32_t t) override { TargetList(kTList2, l, t); }
  void TargetList3(uint8_t* l, uint32_t t) override { TargetList(kTList3, l, t); }
  void TargetList(Kind k, uint8_t* l, uint32_t t) {
    Rng r = sc.draw(k);
    sc.note(k, {t});
    const int32_t n = int32_t(r.next() % 3);
    Put<int32_t>(l, 8, n);
    for (int32_t i = 0; i < n; ++i) Put<uint32_t>(l, 4 * size_t(i), r.chance(50) ? targetHandle : 0x7000001u + uint32_t(i));
  }
  uint64_t TargetGraph(const uint8_t* c) override {
    Rng r = sc.draw(kTGraph);
    sc.note(kTGraph, {uint64_t(c)});
    return r.chance(50) ? 0 : r.next();
  }
  bool HasTargetRecords() override {
    Rng r = sc.draw(kHasRec);
    sc.note(kHasRec, {});
    return r.chance(odds.hasRec);
  }
  const float* TargetRecord190(uint32_t t) override {
    Rng r = sc.draw(kTRec190);
    sc.note(kTRec190, {t});
    static float rec[2];
    rec[0] = r.pick({-1.0f, 1.0f, 3.0f});
    rec[1] = r.pick({-1.0f, 1.0f, 3.0f});
    return r.chance(odds.rec190) ? rec : nullptr;
  }
  bool TargetReachable(uint32_t m, uint64_t a) override {
    Rng r = sc.draw(kReach);
    sc.note(kReach, {m, a});
    return r.chance(50);
  }
  bool MoveTargetCallback(const WamMove& m, uint8_t* block) override {
    Rng r = sc.draw(kCallback);
    sc.note(kCallback, {m.handle, Get<uint64_t>(block, 0)});
    return r.chance(50);
  }
  void UserContext(WamPicker* p, uint8_t* ctx, const uint8_t* block) override;
  bool UserState(uint32_t mask) override {
    sc.note(kUserState, {mask});
    return (Get<uint32_t>(A(kUser), 0xec) & mask) != 0;
  }
  bool UserFba430() override {
    Rng r = sc.draw(kU430);
    sc.note(kU430, {});
    return r.chance(50);
  }
  bool UserFba480() override {
    Rng r = sc.draw(kU480);
    sc.note(kU480, {});
    return r.chance(50);
  }
  uint64_t UserGraph() override {
    Rng r = sc.draw(kUGraph);
    sc.note(kUGraph, {});
    return r.chance(70) ? 0 : r.next();
  }
  bool UserKillingBlow(uint32_t m, uint64_t t) override {
    Rng r = sc.draw(kKB);
    sc.note(kKB, {m, t});
    return r.chance(50);
  }
  void ComboTagsAdd(const uint64_t* t) override { sc.note(kTagAdd, {*t}); }
  void ComboTagsRemove(const uint64_t* t) override { sc.note(kTagRem, {*t}); }
  void TargetComboTagsAdd(uint64_t a, const uint64_t* t) override { sc.note(kTTagAdd, {a, *t}); }
  void TargetComboTagsRemove(uint64_t a, const uint64_t* t) override { sc.note(kTTagRem, {a, *t}); }
  uint64_t GraphManager() override { return 0x5150515; }
  Instance* GraphInstance(uint64_t id) override {
    Rng r = sc.draw(kGInst);
    sc.note(kGInst, {});
    (void)id;
    return r.chance(odds.graphFound) ? inst : nullptr;
  }
  bool Comp60HasGraph(uint32_t t) override {
    Rng r = sc.draw(kC60Has);
    sc.note(kC60Has, {t});
    return r.chance(odds.comp60);
  }
  uint64_t Comp60Graph() override {
    Rng r = sc.draw(kC60Graph);
    sc.note(kC60Graph, {});
    return r.chance(50) ? 0 : r.next();
  }
  const uint8_t* WamTargetOf(uint64_t a) override { return a == targetActor ? A(kWamTarget) : nullptr; }
  const uint8_t* MoverOf(uint64_t a) override { return a == targetActor && A(kMover)[0x7ff] ? A(kMover) : nullptr; }
  const uint8_t* MatrixOf(uint64_t a) override { return a ? Get<const uint8_t*>(reinterpret_cast<const uint8_t*>(a), 0) : nullptr; }
  bool DriverCheck(uint64_t a, uint32_t h) override {
    Rng r = sc.draw(kDriver);
    sc.note(kDriver, {a, h});
    return r.chance(odds.driver);
  }
  bool Setting6c2978() override {
    Rng r = sc.draw(kSetting);
    sc.note(kSetting, {});
    return r.chance(50);
  }
  int32_t Web1069210() override {
    Rng r = sc.draw(kWeb1);
    sc.note(kWeb1, {});
    return int32_t(r.next() % 3);
  }
  bool Web10699a0() override {
    Rng r = sc.draw(kWeb3);
    sc.note(kWeb3, {});
    return r.chance(30);
  }
  bool HasWeb78() override { return Get<uint64_t>(A(kCache), 0x78) != 0; }
  bool Web10ede10(uint32_t mask) override {
    if (Get<uint64_t>(A(kCache), 0x180) == 0) return false;
    Rng r = sc.draw(kWeb2);
    sc.note(kWeb2, {mask});
    return r.chance(30);
  }
  bool HasEf70() override { return Get<uint64_t>(A(kCache), 0x70) != 0; }
  bool Ef6830() override {
    Rng r = sc.draw(kEf1);
    sc.note(kEf1, {});
    return r.chance(50);
  }
  bool Ef6860() override {
    Rng r = sc.draw(kEf2);
    sc.note(kEf2, {});
    return r.chance(50);
  }
  uint32_t CurrentAnim() override {
    sc.note(kCurAnim, {});
    return 0x700;
  }
  uint32_t AcquireAnim(uint32_t a) override {
    sc.note(kAcqAnim, {a});
    return 0x800 + (a & 0xff);
  }
  void ReleaseAnim(uint32_t h) override { sc.note(kRelAnim, {h}); }
  uint64_t AnimAsset(uint32_t h) override {
    Rng r = sc.draw(kAsset);
    sc.note(kAsset, {h});
    return r.chance(odds.asset) ? uint64_t(A(kSpare)) : 0;
  }
  float AnimLength(uint64_t asset) override {
    sc.note(kAnimLen, {asset});
    return Get<float>(reinterpret_cast<const uint8_t*>(asset), 0x400);
  }
  void AnimConfigBegin(uint64_t asset) override { sc.note(kCfgBegin, {asset}); }
  float AnimConfigFloat(uint32_t h) override {
    Rng r = sc.draw(kCfgFloat);
    sc.note(kCfgFloat, {h});
    return r.chance(30) ? -1.0f : r.pick({0.0f, 0.2f, 0.5f, 1.0f});
  }
  float AnimConfigRange(uint64_t asset, uint32_t h) override {
    Rng r = sc.draw(kCfgRange);
    sc.note(kCfgRange, {asset, h});
    return r.chance(30) ? -1.0f : r.pick({0.0f, 0.2f, 0.5f});
  }
  void AnimRequest(const uint8_t* req) override {
    Log v;
    for (size_t i = 0; i < 0x108; i += 8) v.push_back(Get<uint64_t>(req, i));
    sc.log.push_back(0xa000 + kAnimReq);
    sc.log.insert(sc.log.end(), v.begin(), v.end());
  }
  void AnimPlay(uint32_t a) override { sc.note(kAnimPlay, {a}); }
  // World
  uint64_t ActorOf(uint32_t h) override {
    sc.note(kActorOf, {h});
    if (h != 0 && h == heroHandle) return heroActor;
    if (h != 0 && h == targetHandle) return targetActor;
    return 0;
  }
  uint32_t HandleOf(uint64_t a) override {
    if (a == heroActor) return heroHandle;
    if (a == targetActor) return targetHandle;
    if (a == 0) return 0;
    return (Get<uint16_t>(reinterpret_cast<const uint8_t*>(a), 8) & 0x7ffu) << 20 | (Get<uint32_t>(reinterpret_cast<const uint8_t*>(a), 0xc) & 0xfffffu);
  }
  bool ActorPosition(uint64_t a, float out[3]) override {
    sc.note(kActorPos, {a});
    const uint8_t* m = MatrixOf(a);
    out[0] = m ? Get<float>(m, 0x30) : -1048576.0f;
    out[1] = m ? Get<float>(m, 0x34) : -1048576.0f;
    out[2] = m ? Get<float>(m, 0x38) : -1048576.0f;
    return true;
  }
  const uint8_t* Move(uint32_t h) override { return reinterpret_cast<const uint8_t*>(MoveOf(sys, h)); }
};

OracleEngine* g_e = nullptr;

struct ScriptHunterEngine final : hunter::HunterEngine {
  Mat4 HeroMatrix() override { throw std::logic_error("hunter: HeroMatrix"); }
  bool EntityPos(uint32_t, Vec3*) override { throw std::logic_error("hunter: EntityPos"); }
  uint32_t IssueRay(const Vec3&, const Vec3&) override { throw std::logic_error("hunter: IssueRay"); }
  bool RayHit(uint32_t, Vec3*) override { throw std::logic_error("hunter: RayHit"); }
  void SetBatchFlags(uint16_t bits) override { g_e->sc.note(kBatchSet, {bits}); }
  void ClearBatchFlags(uint16_t bits) override { g_e->sc.note(kBatchClr, {bits}); }
};

// Context parts the other agents build: scripted from the block.
void OracleEngine::UserContext(WamPicker* p, uint8_t* ctx, const uint8_t* block) {
  Rng r = sc.draw(kUCtx);
  sc.note(kUCtx, {uint64_t(p), Get<uint64_t>(block, 0x10), Get<uint64_t>(block, 0x18), Get<uint64_t>(block, 0x20)});
  Put<uint64_t>(ctx, 0, heroActor);
  Put<uint64_t>(ctx, 8, uint64_t(A(kCache)));
  Put<uint64_t>(ctx, 0x10, uint64_t(A(kUser)));
  Put<uint64_t>(ctx, 0x18, uint64_t(A(kSpare + 0x1000)));
  Put<int32_t>(ctx, 0x24, Get<int32_t>(block, 0x14));
  Put<uint32_t>(ctx, 0x30, Get<uint32_t>(block, 0x2c) | (r.chance(20) ? 0x100 : 0));
  Put<int32_t>(ctx, 0x34, Get<int32_t>(block, 0x18));
  Put<int32_t>(ctx, 0x38, Get<int32_t>(block, 0x20));
  Put<uint64_t>(ctx, 0x28, r.next() & 0xff);
  Put<uint32_t>(ctx, 0x3c, block[0x48] ? P().lastMove : 0);
  Put<uint64_t>(ctx, 0x40, r.chance(50) ? uint64_t(A(kComp60)) : 0);
  ctx[0x6c] = uint8_t(r.next() % 4);
}

void OracleEngine::TargetContext(WamPicker* p, uint8_t* t, const uint8_t* block) {
  Rng r = sc.draw(kTCtx);
  sc.note(kTCtx, {uint64_t(p), Get<uint64_t>(block, 0)});
  const uint32_t h = Get<uint32_t>(block, 0);
  Put<uint32_t>(t, 0, h);
  Put<uint64_t>(t, 8, h == targetHandle ? targetActor : 0);
  Put<uint64_t>(t, 0x10, h == targetHandle ? uint64_t(A(kWamTarget)) : 0);
  Put<uint32_t>(t, 0x1c, r.chance(50) ? targetHandle : 0);
  Put<uint64_t>(t, 0x20, r.next() & 0xf0);
  Put<uint32_t>(t, 0x4c, r.chance(10) ? 0x200000 : 0);
}

// ---- The exe side ----------------------------------------------------------------------------------------------

ts::Oracle* g_o = nullptr;
uint8_t* Img(uint64_t rva) { return g_o->exe.at(rva); }
constexpr uint64_t kSys = 0x99c9ba0;

// The port's pool into the exe's WAMGraphSystem (MSM2 layout) and back.
void SystemToExe(const WamSystem& s) {
  uint8_t* g = Img(kSys);
  for (uint32_t i = 0; i < 256; ++i) {
    uint8_t* e = g + 0x10 + 0x10 * i;
    Put<uint64_t>(e, 0, uint64_t(g + 0x1010 + 0x1c0 * i));
    Put<uint32_t>(e, 8, s.entry[i].generation);
    Put<uint16_t>(e, 0xc, s.entry[i].index);
    e[0xe] = s.entry[i].live;
    e[0xf] = 0;
    if (s.entry[i].move != &s.moves[i]) throw std::logic_error("oracle: a pool entry off its move");
    std::memcpy(g + 0x1010 + 0x1c0 * i, &s.moves[i], 0x1c0);
  }
  Put<uint32_t>(g, 0x1d010, s.cursor);
  Put<uint32_t>(g, 0x1d060, s.random[0]);
  Put<uint32_t>(g, 0x1d064, s.random[1]);
  uint8_t* map = g + 0x1d068;
  Put<uint64_t>(map, 0, uint64_t(A(kMapKeys)));
  Put<uint64_t>(map, 8, uint64_t(A(kMapVals)));
  Put<int32_t>(map, 0x10, s.cooldownCount);
  Put<int32_t>(map, 0x14, 512);
  Put<uint32_t>(map, 0x18, 0);
  Put<uint32_t>(map, 0x1c, 8);
  Put<uint64_t>(map, 0x20, 0);
  Put<uint64_t>(map, 0x28, 0);
  for (uint32_t i = 0; i < 512; ++i) {
    Put<uint32_t>(A(kMapKeys), 4 * i, s.cooldown[i].key);
    Put<double>(A(kMapVals), 8 * i, s.cooldown[i].time);
  }
  std::memcpy(g + 0x1d098, s.category, sizeof s.category);
}

void SystemFromExe(WamSystem& s) {
  const uint8_t* g = Img(kSys);
  for (uint32_t i = 0; i < 256; ++i) {
    const uint8_t* e = g + 0x10 + 0x10 * i;
    if (Get<uint64_t>(e, 0) != uint64_t(g + 0x1010 + 0x1c0 * i)) throw std::logic_error("oracle: exe pool entry moved");
    s.entry[i] = WamSystem::Entry{&s.moves[i], Get<uint32_t>(e, 8), Get<uint16_t>(e, 0xc), e[0xe], 0};
    std::memcpy(&s.moves[i], g + 0x1010 + 0x1c0 * i, 0x1c0);
  }
  s.cursor = Get<uint32_t>(g, 0x1d010);
  s.random[0] = Get<uint32_t>(g, 0x1d060);
  s.random[1] = Get<uint32_t>(g, 0x1d064);
  s.cooldownCount = Get<int32_t>(g, 0x1d068 + 0x10);
  for (uint32_t i = 0; i < 512; ++i) {
    s.cooldown[i].key = Get<uint32_t>(A(kMapKeys), 4 * i);
    s.cooldown[i].time = Get<double>(A(kMapVals), 8 * i);
  }
  std::memcpy(s.category, g + 0x1d098, sizeof s.category);
}

// The engine globals into the exe.
void GlobalsToExe(const OracleEngine& e) {
  Put<double>(Img(0xc10e6f8), 0, e.now);
  Put<double>(Img(0xc10e6e0), 0, e.gameTime);
  Put<double>(Img(0xc10e6a0), 0, e.rate);
  Put<double>(Img(0xc10e6e8), 0, e.dt);
  Put<float>(Img(0x99c9b84), 0, e.holdLimit);
  Put<float>(Img(0x99c9b90), 0, e.facingLimit);
  Put<int32_t>(Img(0xba9ba1c), 0, e.forcedVariety);
  Img(0xb216100)[0] = e.noAttackTiming;
  Put<int32_t>(Img(0x9efc0e4), 0, e.gameMode);
  Img(0xba9d9b0)[0] = e.recordsOff;
}

// Stubs: the original's engine calls into the scripted engine.
MSABI void s_tpupdate(void*) { g_e->TargetPickerUpdate(); }
MSABI void s_tppost(void*) { g_e->TargetPickerPost(); }
MSABI void* s_resolve(const uint32_t* h) {
  const uint8_t* p = A(kPicker);
  const uint8_t* q = reinterpret_cast<const uint8_t*>(h);
  if (q == p + 0x5c) return g_e->LockComponent();
  if (q == p + 0x50) return g_e->TargetPickerComponent();
  if (q == p + 0x54) return g_e->SwingHunter();
  if (q == p + 0x58) return reinterpret_cast<void*>(g_e->GraphManager());
  if (q == p + 0x60) return A(kComp60);
  throw std::logic_error("oracle: 0x29bd7b0 of an unknown handle");
}
MSABI float s_stickamt(void*) { return g_e->StickAmount(); }
MSABI float* s_stickdir(void*, float* out) {
  const Vec3 v = g_e->StickDirection();
  out[0] = v.x;
  out[1] = v.y;
  out[2] = v.z;
  return out;
}
MSABI bool s_stickadj(void* actor, Vec3* d, float* a, uint8_t one, float f, uint64_t z0, uint64_t z1) {
  if (uint32_t(uint64_t(actor)) != uint32_t(P().actor) || one != 1 || f != 0.7f || z0 || z1)
    throw std::logic_error("oracle: 0xf31670 arguments");
  g_e->StickAdjust(d, a);
  return true;
}
MSABI float s_inwin(void*, uint32_t z, float m1) {
  if (z != 0 || m1 != -1.0f) throw std::logic_error("oracle: 0x1137d30 arguments");
  return g_e->InputWindow();
}
MSABI float s_animt(void*, uint32_t) { return g_e->AnimTime(); }
MSABI uint32_t s_inmap(void*, uint32_t id) { return g_e->InputAction(id); }
MSABI bool s_ability(void*, uint32_t n) { return g_e->AbilityLocked(n); }
MSABI bool s_u430(void*) { return g_e->UserFba430(); }
MSABI bool s_u480(void*) { return g_e->UserFba480(); }
MSABI uint32_t* s_tpick(WamPicker* p, uint32_t* out, const uint8_t* dir, uint32_t* o4, uint8_t* o5, uint8_t* o6,
                        uint64_t* o7, uint64_t a8) {
  return g_e->TargetPick(p, out, dir, o4, o5, o6, o7, a8);
}
MSABI void s_lockupd(uint8_t* c) { g_e->LockComponentUpdate(c); }
alignas(16) float g_posOut[4];
MSABI float* s_heropos(void*) {
  const Vec3 v = g_e->HeroPosition();
  g_posOut[0] = v.x;
  g_posOut[1] = v.y;
  g_posOut[2] = v.z;
  return g_posOut;
}
MSABI void s_batchset(void*, uint16_t bits) { g_e->HunterEngine().SetBatchFlags(bits); }
MSABI bool s_userstate(void*, uint32_t mask) { return g_e->UserState(mask); }
MSABI uint32_t s_random() { return g_e->Random(); }
MSABI uint32_t* s_herohandle(void*, uint32_t* out) {
  *out = g_e->HeroHandle();
  return out;
}

void PatchUpdate() {
  auto& x = g_o->exe;
  x.patch_jump(0xfb7c80, (const void*)&s_tpupdate);
  x.patch_jump(0xfada70, (const void*)&s_tppost);
  x.patch_jump(0x29bd7b0, (const void*)&s_resolve);
  x.patch_jump(0x1136cb0, (const void*)&s_stickamt);
  x.patch_jump(0x1136c70, (const void*)&s_stickdir);
  x.patch_jump(0xf31670, (const void*)&s_stickadj);
  x.patch_jump(0x1137d30, (const void*)&s_inwin);
  x.patch_jump(0x28cc750, (const void*)&s_animt);
  x.patch_jump(0x381260, (const void*)&s_inmap);
  x.patch_jump(0xfba430, (const void*)&s_u430);
  x.patch_jump(0xfba480, (const void*)&s_u480);
  x.patch_jump(0xfc8320, (const void*)&s_tpick);
  x.patch_jump(0xfab2f0, (const void*)&s_lockupd);
  x.patch_jump(0x29ba760, (const void*)&s_heropos);
  x.patch_jump(0x29ba9f0, (const void*)&s_batchset);
  x.patch_jump(0x29ba730, (const void*)&s_herohandle);
  x.patch_jump(0xfb94e0, (const void*)&s_userstate);
  x.patch_jump(0x307ec20, (const void*)&s_random);
  // The ability lock's vf14 (+0x70).
  Put<uint64_t>(A(kLockObj), 0, uint64_t(A(kLockVt)));
  for (int i = 0; i < 32; ++i) Put<uint64_t>(A(kLockVt), 8 * size_t(i), 0);
  Put<uint64_t>(A(kLockVt), 0x70, uint64_t(&s_ability));
}

// ---- Random states ----------------------------------------------------------------------------------------------

const uint32_t kActions[] = {0x11, 0x22, 0x33, 0x44};
uint32_t ActionOf(uint32_t input) { return input * 0x9e3779b1u | 1; }

// The hero's button cache: up to 8 slots for the actions of the picker's inputs and the fixed hashes the update asks
// (0x9d43c80f, 0x2221b6d3, 0x83646ce7); the hash map +0x48 built from them.
void RandomButtons(Rng& r, double now) {
  input::ButtonCache& c = Btn();
  std::memset(c.b, 0, sizeof c.b);
  std::vector<uint32_t> hashes = {0x9d43c80f, 0x2221b6d3, 0x83646ce7};
  for (uint32_t a : kActions) hashes.push_back(ActionOf(a));
  const uint32_t n = uint32_t(hashes.size());
  c.set<uint32_t>(0x27e8, n);
  for (uint32_t j = 0; j < n; ++j) {
    const uint32_t s = 0x9d8 + 0x78 * j;
    c.set<uint32_t>(s, r.chance(97) ? j : 0x40);
    c.set<uint32_t>(s + 0x20, hashes[j]);
    const double down = now - r.uni(0, 2);
    c.set<double>(s + 0x48, r.chance(30) ? now : down);
    c.set<double>(s + 0x40, r.chance(70) ? down - r.uni(0, 5) : r.chance(50) ? down : down + r.uni(0, 1));
    const double presses[] = {-1.0, -2.0, 0.0, NAN, now};
    c.set<double>(s + 0x50, r.chance(50) ? down : presses[r.next() % 5]);
    c.set<float>(s + 0x60, r.chance(3) ? NAN : float(r.uni(0, 0.6)));
    c.set<uint32_t>(s + 0x68, uint32_t(r.next() % 8));
    c.set<double>(s + 0x58, r.chance(3) ? NAN : r.chance(30) ? 1e30 : now - r.uni(0, 0.5));
  }
  // The map: keys / values (a pointer to the slot) by MSM2's hash (0x3093b20), capacity 64.
  const uint32_t cap = 64;
  std::memset(A(kBtnKeys), 0, 4 * cap);
  std::memset(A(kBtnVals), 0, 8 * cap);
  for (uint32_t j = 0; j < n; ++j) {
    const uint32_t h = hashes[j];
    const uint64_t m = uint64_t(h) * 0x9e3779b1ull;
    uint32_t i = (uint32_t(m >> 32) ^ uint32_t(m)) % cap;
    while (Get<uint32_t>(A(kBtnKeys), 4 * i) != 0 && Get<uint32_t>(A(kBtnKeys), 4 * i) != h) i = (i + 1) % cap;
    if (Get<uint32_t>(A(kBtnKeys), 4 * i) == h) continue;
    Put<uint32_t>(A(kBtnKeys), 4 * i, h);
    Put<uint64_t>(A(kBtnVals), 8 * i, uint64_t(c.b + 0x9d8 + 0x78 * j));
  }
  c.set<uint64_t>(0x48, uint64_t(A(kBtnKeys)));
  c.set<uint64_t>(0x50, uint64_t(A(kBtnVals)));
  c.set<uint32_t>(0x58, r.chance(97) ? n : 0);
  c.set<uint32_t>(0x5c, cap);
  c.set<uint32_t>(0x64, 8);
  c.set<uint32_t>(0x27fc, r.chance(10) ? 1 : 0);
  c.set<uint32_t>(0x27ec, hashes[r.next() % n]);
}

// The picker: slots, the buffered action, the lock-on entry, flags; the moves it holds.
void RandomPicker(Rng& r, OracleEngine& e) {
  WamPicker& p = P();
  uint8_t* b = reinterpret_cast<uint8_t*>(&p);
  for (size_t i = 0; i < sizeof p; ++i) b[i] = uint8_t(r.next());
  p.actor = uint64_t(A(kActor));
  p.cache = uint64_t(A(kCache));
  const double now = e.now;
  for (int i = 0; i < 9; ++i) {
    state::WamSlot& s = p.slot[i];
    const uint32_t in = r.chance(70) ? kActions[r.next() % 4] : 0;
    s.input = r.chance(80) ? in : 0;
    s.action = s.input ? ActionOf(s.input) : r.chance(50) ? 0 : ActionOf(kActions[r.next() % 4]);
    s.flags = uint8_t(r.next() & 7);
    s.taken = r.chance(50) ? now - r.uni(0, 3) : now + r.uni(-0.1, 0.1);
    s.down = r.chance(50) ? now - r.uni(0, 3) : now;
    s.held = r.chance(5) ? NAN : r.uni(0, 1);
    s.linked = int32_t(r.next() % 9);
  }
  p.buffered = r.chance(5) ? -1 : int32_t(r.next() % 9);
  p.kind = r.chance(5) ? -1 : int32_t(r.next() % 9);
  p.bufferedAt = now - r.uni(-0.1, 1.5);
  p.isBuffered = r.chance(60);
  p.lockWindow = r.chance(30);
  p.forced = r.chance(30);
  p.lock.move = r.chance(60) ? r.u32() | 1 : 0;
  p.lock.from = r.pick({0.0f, 0.3f});
  p.lock.to = r.pick({0.5f, 1.0f});
  p.lock.time = r.pick({0.2f, 0.6f});
  p.lock.follow = r.chance(50);
  p.flags = uint8_t(r.next());
  p.aimF4 = r.pick({-1.0f, 0.5f});
  p.aimF8 = r.pick({-1.0f, 0.5f});
  p.stickAmount = r.pick({0.0f, 1.0f});
  p.window.start[0] = r.pick({-1.0f, 0.3f});
  p.window.start[1] = r.pick({-1.0f, 0.4f});
  p.window.end = r.pick({-1.0f, 0.8f});
  p.comboTime = r.chance(50) ? 0.0 : e.gameTime - r.uni(0, 2);
  p.filterCount = r.chance(60) ? 0 : r.u32() % 9;
  p.lastKind = int32_t(r.next() % 9);
}

// A pool with a few live moves (some held), the picker's handles pointing into it.
void RandomSystem(Rng& r, OracleEngine& e, const std::vector<uint8_t*>& actionNodes) {
  WamSystem& s = e.sys;
  s.Init(r.u32(), r.u32());
  s.cursor = r.u32() & 0xff;
  for (uint32_t i = 0; i < 256; ++i) {
    s.entry[i].generation = r.chance(50) ? 1 : (r.u32() & 0xffffff) | 1;
    s.entry[i].live = r.chance(50);
    WamMove& m = s.moves[i];
    uint8_t* mb = reinterpret_cast<uint8_t*>(&m);
    for (size_t k = 0; k < sizeof m; ++k) mb[k] = uint8_t(r.next());
    m.refs = r.chance(70) ? 0 : 1 + r.u32() % 3;
    m.flags &= 0xfb;  // no live anim request (0xfbe120 is not ported)
    m.kind = int32_t(r.next() % 9) - 1;
    m.targetCount = int32_t(r.next() % 3);
    if (!actionNodes.empty()) {
      m.node = actionNodes[r.next() % actionNodes.size()];
      m.def = Get<const uint8_t*>(m.node, 0x18);
      m.variety = r.chance(80) ? m.def + 0x110 : nullptr;
    } else {
      m.node = nullptr;
      m.def = A(kSpare + 0x2000);
      m.variety = A(kSpare + 0x2000) + 0x110;
    }
  }
  if (r.chance(30)) s.cursor = 0;
  // Cooldowns and categories.
  for (int i = 0; i < 6; ++i)
    if (double* t = s.InsertCooldown(r.chance(50) ? 0x1000u + uint32_t(r.next() % 4) : r.u32())) *t = e.gameTime - r.uni(0, 400);
  for (auto& c : s.category)
    for (uint32_t& id : c.recent) id = r.chance(50) ? 0 : 0x1000u + uint32_t(r.next() % 4);
  s.category[1].next = int32_t(r.next() % 3);
  auto handle = [&](int pct) -> uint32_t {
    if (!r.chance(pct)) return r.chance(20) ? r.u32() : 0;
    const uint32_t i = r.u32() & 0xff;
    return s.entry[i].generation << 8 | i;
  };
  WamPicker& p = P();
  p.move = handle(70);
  p.lastMove = handle(70);
  p.prevMove = handle(50);
  p.tagMove = handle(50);
}

void RandomWorld(Rng& r, OracleEngine& e) {
  e.now = r.uni(10, 1000);
  e.gameTime = r.uni(10, 1000);
  e.rate = r.chance(10) ? 0.0 : r.uni(0.5, 1.5);
  e.dt = r.uni(0.01, 0.05);
  e.holdLimit = r.pick({0.26667f});
  e.facingLimit = r.pick({-0.707f});
  e.forcedVariety = r.chance(10) ? int32_t(0x1000 + r.next() % 4) : 0;
  e.noAttackTiming = r.chance(10);
  e.gameMode = int32_t(r.next() % 6);
  e.recordsOff = r.chance(50);
  // Hero objects.
  std::memset(A(kCache), 0, 0x300);
  Put<uint64_t>(A(kCache), 0x50, 0x5005005);
  Put<uint64_t>(A(kCache), 0x60, uint64_t(A(kLockObj)));
  Put<uint64_t>(A(kCache), 0x68, uint64_t(A(kButtons)));
  Put<uint64_t>(A(kCache), 0x70, r.chance(80) ? 0x7007007 : 0);
  Put<uint64_t>(A(kCache), 0x78, r.chance(80) ? 0x7807807 : 0);
  Put<uint64_t>(A(kCache), 0xb8, 0xb80b80b8);
  Put<uint64_t>(A(kCache), 0x148, uint64_t(A(kC148)));
  Put<uint64_t>(A(kCache), 0x178, 0x1781781);
  Put<uint64_t>(A(kCache), 0x180, r.chance(80) ? 0x1801801 : 0);
  Put<uint64_t>(A(kCache), 0x1e8, 0x1e81e81e8);
  Put<uint64_t>(A(kCache), 0x1f0, uint64_t(A(kUser)));
  Put<uint64_t>(A(kCache), 0x200, 0x2002002);
  Put<uint64_t>(A(kCache), 0x210, r.chance(80) ? 0x2102102 : 0);
  Put<uint64_t>(A(kCache), 0x240, 0x2402402);
  Put<uint64_t>(A(kCache), 0x280, 0x2802802);
  A(kC148)[0x48] = uint8_t(r.next() % 4);
  // Hero and target actors (+0 matrix, +8 / +0xc handle parts, +0x88 0: components through 0x29bea20).
  std::memset(A(kActor), 0, 0x100);
  Put<uint64_t>(A(kActor), 0, r.chance(80) ? uint64_t(A(kMatrix)) : 0);
  Put<uint16_t>(A(kActor), 8, 0x123);
  Put<uint32_t>(A(kActor), 0xc, 0x45678);
  for (int i = 0; i < 32; ++i) Put<float>(A(kMatrix), 4 * size_t(i), r.pick({0.0f, 1.0f, 2.0f}));
  std::memset(A(kTargetActor), 0, 0x100);
  Put<uint64_t>(A(kTargetActor), 0, r.chance(80) ? uint64_t(A(kTargetMatrix)) : 0);
  Put<uint16_t>(A(kTargetActor), 8, 0x321);
  Put<uint32_t>(A(kTargetActor), 0xc, 0x98765);
  for (int i = 0; i < 32; ++i) Put<float>(A(kTargetMatrix), 4 * size_t(i), r.pick({0.0f, 1.0f, 3.0f}));
  e.heroActor = uint64_t(A(kActor));
  e.targetActor = uint64_t(A(kTargetActor));
  e.heroHandle = (0x123u & 0x7ff) << 20 | 0x45678;
  e.targetHandle = (0x321u & 0x7ff) << 20 | 0x98765;
  e.heroPos = Vec3{r.pick({0.0f, 1.0f}), r.pick({0.0f, 5.0f}), r.pick({0.0f, -1.0f})};
  // Components.
  for (size_t i = 0; i < 0x80; ++i) A(kLockC)[i] = uint8_t(r.next());
  Put<int32_t>(A(kLockC), 0x4c, int32_t(r.next() % 4));
  e.lockC = r.chance(e.odds.lockC) ? A(kLockC) : nullptr;
  for (size_t i = 0; i < 0xdd0; ++i) A(kTp)[i] = uint8_t(r.next());
  for (uint32_t i = 0; i < 8; ++i) {
    const uint32_t pick = uint32_t(r.next() % 4);
    Put<uint32_t>(A(kTp), 0x50 + 0x1b0 * i, pick == 0 ? 0 : pick == 1 ? e.targetHandle : pick == 2 ? e.heroHandle : r.u32());
  }
  for (size_t i = 0; i < sizeof(hunter::Hunter); ++i) A(kHunter)[i] = uint8_t(r.next());
  for (size_t i = 0; i < 0x200; ++i) A(kUser)[i] = uint8_t(r.next());
  for (size_t i = 0; i < kAe905Size; ++i) A(kAe905)[i] = uint8_t(r.next());
  Put<int32_t>(A(kAe905), 0x1150, r.chance(50) ? 0 : 1);
  Put<int32_t>(A(kAe905), 0x1164, int32_t(r.next() % 3));
  Put<float>(A(kAe905), 0x1178, r.pick({-1.0f, 0.5f}));
  Put<float>(A(kAe905), 0x1078, r.pick({-1.0f, 0.5f}));
  A(kAe905)[kAe905Size - 1] = r.chance(e.odds.hasAe905);
  for (size_t i = 0; i < 0x800; ++i) A(kMover)[i] = uint8_t(r.next());
  for (size_t i = 0; i < 0x200; ++i) A(kWamTarget)[i] = uint8_t(r.next());
  Put<float>(A(kSpare), 0x400, r.pick({0.5f, 1.0f}));
}

// ---- Comparison ---------------------------------------------------------------------------------------------------

struct Snapshot {
  std::vector<uint8_t> arena;
  std::unique_ptr<WamSystem> sys = std::make_unique<WamSystem>();
};
void Save(Snapshot& s, const OracleEngine& e) {
  s.arena.assign(A(0), A(0) + kArenaSize);
  *s.sys = e.sys;
}
void Load(const Snapshot& s, OracleEngine& e) {
  std::memcpy(A(0), s.arena.data(), kArenaSize);
  e.sys = *s.sys;
}

// Runs the port and the original from the same state; compares the arena, the pool and the engine logs.
void Compare(ts::Checker& k, OracleEngine& e, uint64_t seed, int i, const char* what, const std::function<void()>& port,
             const std::function<void()>& orig) {
  Snapshot before, after;
  SystemToExe(e.sys);
  Save(before, e);
  e.sc.reset(seed);
  port();
  SystemToExe(e.sys);
  Save(after, e);
  const Log portLog = e.sc.log;
  Load(before, e);
  e.sc.reset(seed);
  GlobalsToExe(e);
  SystemToExe(e.sys);
  orig();
  SystemFromExe(e.sys);
  // The target records' aim words +0x1ac bits 4..7 and +0x1ad..+0x1af: the original's stack leftovers (0xfbe850 clears
  // the low nibble only).
  for (uint32_t r = 0; r < 8; ++r) {
    const size_t o = kTp + 0x50 + 0x1b0 * r + 0x1ac;
    after.arena[o] = uint8_t((after.arena[o] & 0x0f) | (A(0)[o] & 0xf0));
    for (size_t j = 1; j < 4; ++j) after.arena[o + j] = A(0)[o + j];
  }
  std::string w = std::string(what);
  if (std::getenv("WAM_ORACLE_DEBUG")) {
    for (size_t j = 0; j < kArenaSize; ++j)
      if (A(0)[j] != after.arena[j]) std::fprintf(stderr, "  %s case %d arena +0x%zx: orig %02x port %02x\n", what, i, j, A(0)[j], after.arena[j]);
    const size_t m = std::max(e.sc.log.size(), portLog.size());
    bool diff = e.sc.log != portLog;
    for (size_t j = 0; diff && j < m; ++j)
      std::fprintf(stderr, "  %s case %d call[%zu]: orig %llx port %llx%s\n", what, i, j,
                   (unsigned long long)(j < e.sc.log.size() ? e.sc.log[j] : 0), (unsigned long long)(j < portLog.size() ? portLog[j] : 0),
                   (j < e.sc.log.size() && j < portLog.size() && e.sc.log[j] == portLog[j]) ? "" : "  <--");
  }
  k.eq_bytes({A(0), kArenaSize}, after.arena, (w + " arena").c_str(), uint64_t(i));
  k.eq_bytes({reinterpret_cast<uint8_t*>(&e.sys), sizeof(WamSystem)},
             {reinterpret_cast<uint8_t*>(after.sys.get()), sizeof(WamSystem)}, (w + " pool").c_str(), uint64_t(i));
  k.eq_bytes({reinterpret_cast<const uint8_t*>(e.sc.log.data()), e.sc.log.size() * 8},
             {reinterpret_cast<const uint8_t*>(portLog.data()), portLog.size() * 8}, (w + " calls").c_str(), uint64_t(i));
}

// ---- Modes --------------------------------------------------------------------------------------------------------

int Update(int n) {
  ts::Checker k{"wam_picker_oracle update 0xfcb280"};
  auto orig = g_o->fn<MSABI void (*)(WamPicker*)>(0xfcb280);
  OracleEngine& e = *g_e;
  for (int i = 0; i < n; ++i) {
    Rng r(uint64_t(i) + 1);
    RandomWorld(r, e);
    RandomPicker(r, e);
    RandomSystem(r, e, {});
    RandomButtons(r, e.now);
    Compare(k, e, r.next(), i, "0xfcb280", [&] { PickerUpdate(P(), e); }, [&] { orig(&P()); });
  }
  return k.report();
}

int Small(int n) {
  ts::Checker k{"wam_picker_oracle small"};
  OracleEngine& e = *g_e;
  auto oClosed = g_o->fn<MSABI bool (*)(const WamPicker*, float)>(0xfc9d30);
  auto oInLock = g_o->fn<MSABI bool (*)(const WamPicker*, int32_t, float)>(0xfc9d50);
  auto oClear = g_o->fn<MSABI void (*)(WamPicker*, float)>(0xfc6450);
  auto oKind = g_o->fn<MSABI uint8_t (*)(WamPicker*, int32_t)>(0xfca4b0);
  auto oBuffer = g_o->fn<MSABI void (*)(WamPicker*, int32_t)>(0xfc67c0);
  auto oRecord = g_o->fn<MSABI void (*)(uint8_t*, uint32_t, uint32_t, const uint8_t*)>(0xfbec00);
  auto oFilter = g_o->fn<MSABI bool (*)(const WamMove*, const state::WamMoveFilter*, const uint64_t*)>(0xfbd980);
  auto oLockStart = g_o->fn<MSABI void (*)(uint8_t*, uint32_t)>(0xfab200);
  auto oMoveOf = g_o->fn<MSABI WamMove* (*)(const uint32_t*)>(0xfbe2c0);
  auto oRelease = g_o->fn<MSABI void (*)(const uint32_t*)>(0xfbe260);
  auto oAddRef = g_o->fn<MSABI void (*)(const uint32_t*)>(0xfbe290);
  auto oAlloc = g_o->fn<MSABI uint32_t* (*)(void*, uint32_t*)>(0xfda130);
  auto oStarted = g_o->fn<MSABI void (*)(const WamMove*)>(0xfbe010);
  for (int i = 0; i < n; ++i) {
    Rng r(uint64_t(i) + 0x51);
    RandomWorld(r, e);
    RandomPicker(r, e);
    RandomSystem(r, e, {});
    WamPicker& p = P();
    const float t = r.pick({0.0f, 0.3f, 0.5f, 1.0f});
    const int32_t kind = int32_t(r.next() % 10) - 1;
    bool a = false, b = false;
    Compare(k, e, r.next(), i, "0xfc9d30", [&] { a = LockOnClosed(p, t); }, [&] { b = oClosed(&p, t); });
    k.eq_u32(a, b, "0xfc9d30 result", uint64_t(i));
    Compare(k, e, r.next(), i, "0xfc9d50", [&] { a = InLockOn(p, kind, t); }, [&] { b = oInLock(&p, kind, t); });
    k.eq_u32(a, b, "0xfc9d50 result", uint64_t(i));
    const float w = r.chance(30) ? 0.0f : r.pick({0.0f, 0.5f});
    Compare(k, e, r.next(), i, "0xfc6450", [&] { ClearBuffered(p, w, e.now); }, [&] { oClear(&p, w); });
    uint8_t ka = 0, kb = 0;
    Compare(k, e, r.next(), i, "0xfca4b0", [&] { ka = ButtonKind(p, kind, e); }, [&] { kb = oKind(&p, kind); });
    k.eq_u32(ka, kb, "0xfca4b0 result", uint64_t(i));
    Compare(k, e, r.next(), i, "0xfc67c0", [&] { BufferAction(p, kind, e); }, [&] { oBuffer(&p, kind); });
    const uint32_t tgt = r.chance(10) ? 0 : r.chance(50) ? e.targetHandle : r.u32();
    const uint32_t fl = r.u32() & 7;
    uint8_t aim[0x18];
    for (auto& x : aim) x = uint8_t(r.next());
    const bool withAim = r.chance(50);
    Compare(k, e, r.next(), i, "0xfbec00",
            [&] { TargetRecord(A(kTp), tgt, fl, withAim ? aim : nullptr, e.gameMode, e.recordsOff); },
            [&] { oRecord(A(kTp), tgt, fl, withAim ? aim : nullptr); });
    WamMove& m = e.sys.moves[r.u32() & 0xff];
    m.def = A(kSpare + 0x2000);
    Put<uint32_t>(A(kSpare + 0x2000), 0x34, r.chance(50) ? 0x55 : r.u32());
    m.selector = r.next() & r.next();
    state::WamMoveFilter& f = p.filter[r.next() % 8];
    f.name = r.chance(30) ? 0 : r.chance(50) ? 0x55 : r.u32();
    f.tagCount = r.chance(20) ? 0 : 1;
    f.mode = int32_t(r.next() % 5);
    f.tags = r.chance(50) ? m.selector & r.next() : r.next();
    Compare(k, e, r.next(), i, "0xfbd980", [&] { a = MoveFilterMatch(m, f, &f.tags); }, [&] { b = oFilter(&m, &f, &f.tags); });
    k.eq_u32(a, b, "0xfbd980 result", uint64_t(i));
    const uint32_t h = r.chance(70) ? (e.sys.entry[r.u32() & 0xff].generation << 8 | (r.u32() & 0xff)) : r.u32();
    Compare(k, e, r.next(), i, "0xfab200", [&] { LockComponentStart(A(kLockC), h, e.sys); }, [&] { oLockStart(A(kLockC), h); });
    const uint64_t pm = uint64_t(MoveOf(e.sys, h)), om = uint64_t(oMoveOf(&h));
    k.eq_u32(pm ? uint32_t((pm - uint64_t(e.sys.moves)) / 0x1c0) + 1 : 0,
             om ? uint32_t((om - uint64_t(Img(kSys + 0x1010))) / 0x1c0) + 1 : 0, "0xfbe2c0 result", uint64_t(i));
    Compare(k, e, r.next(), i, "0xfbe260", [&] { MoveRelease(e.sys, h); }, [&] { oRelease(&h); });
    Compare(k, e, r.next(), i, "0xfbe290", [&] { MoveAddRef(e.sys, h); }, [&] { oAddRef(&h); });
    uint32_t ha = 0, hb = 0;
    Compare(k, e, r.next(), i, "0xfda130", [&] { ha = MoveAlloc(e.sys, e); }, [&] { oAlloc(Img(kSys), &hb); });
    k.eq_u32(ha, hb, "0xfda130 result", uint64_t(i));
    WamMove& sm = e.sys.moves[r.u32() & 0xff];
    uint8_t* v = A(kSpare + 0x3000);
    for (int j = 0; j < 0x60; ++j) v[j] = uint8_t(r.next());
    Put<uint32_t>(v, 0x14, r.chance(10) ? 0 : 0x1000u + uint32_t(r.next() % 6));
    Put<int32_t>(v, 0x28, r.chance(10) ? -1 : int32_t(r.next() % 2));
    sm.variety = r.chance(10) ? nullptr : v;
    // 0xfbe010 reads the move's +0x98 (the original's move is the exe pool's copy of the same index).
    const size_t si = size_t(&sm - e.sys.moves);
    Compare(k, e, r.next(), i, "0xfbe010", [&] { VarietyStarted(e.sys, sm.variety, e); },
            [&] { oStarted(reinterpret_cast<const WamMove*>(Img(kSys + 0x1010 + 0x1c0 * si))); });
  }
  return k.report();
}

// MSM2's qsort 0x307f6a0 (through 0x3080580) on 0x20-byte candidate entries by priority, with ties.
std::vector<uint32_t> g_prio;
MSABI int64_t s_cmp(void*, const uint8_t* a, const uint8_t* b) {
  const uint32_t pa = Get<uint32_t>(a, 0), pb = Get<uint32_t>(b, 0);
  if (pa < pb) return 1;
  return pb < pa ? -1 : 0;
}
int64_t p_cmp(const uint8_t* a, const uint8_t* b) { return s_cmp(nullptr, a, b); }

int QsortMode(int n) {
  ts::Checker k{"wam_picker_oracle qsort 0x307f6a0"};
  auto orig = g_o->fn<MSABI void (*)(uint8_t*, int64_t, int64_t, void*)>(0x3080580);
  for (int i = 0; i < n; ++i) {
    Rng r(uint64_t(i) + 7);
    const size_t count = size_t(r.next() % (r.chance(80) ? 17 : 120));
    const size_t es = r.chance(70) ? 0x20 : 4 * (1 + r.next() % 6) + (r.chance(30) ? 1 : 0);
    std::vector<uint8_t> a(count * es + 1), b;
    for (size_t j = 0; j < count; ++j) {
      for (size_t x = 0; x < es; ++x) a[j * es + x] = uint8_t(r.next());
      if (es >= 4) Put<uint32_t>(a.data(), j * es, uint32_t(r.next() % (r.chance(50) ? 3 : 1000)));
    }
    b = a;
    if (es < 4) continue;
    Qsort(a.data(), count, es, p_cmp);
    struct {
      void* fn;
      void* ctx;
    } cmp{(void*)&s_cmp, nullptr};
    orig(b.data(), int64_t(count), int64_t(es), &cmp);
    k.eq_bytes(a, b, "0x307f6a0 order", uint64_t(i));
  }
  return k.report();
}

std::vector<uint8_t> ReadFile(const std::string& p) {
  std::ifstream f(p, std::ios::binary);
  if (!f) throw std::runtime_error("cannot read " + p);
  return std::vector<uint8_t>(std::istreambuf_iterator<char>(f), {});
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  if (argc < 2) {
    std::fprintf(stderr, "usage: wam_picker_oracle <update|small|qsort> [cases]\n");
    return 2;
  }
  const std::string mode = argv[1];
  const int n = argc > 2 ? std::atoi(argv[2]) : 20000;
  g_o = &ts::Oracle::get();
  ThreadSetup();
  void* a = mmap(reinterpret_cast<void*>(kArena), kArenaSize, PROT_READ | PROT_WRITE,
                 MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
  if (a != reinterpret_cast<void*>(kArena)) {
    std::fprintf(stderr, "arena mmap failed\n");
    return 1;
  }
  static OracleEngine e;
  static ScriptHunterEngine he;
  e.hunterEngine = &he;
  g_e = &e;
  PatchUpdate();
  if (mode == "update") return Update(n);
  if (mode == "small") return Small(n);
  if (mode == "qsort") return QsortMode(n);
  std::fprintf(stderr, "unknown mode %s\n", mode.c_str());
  return 2;
}
