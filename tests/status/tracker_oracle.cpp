// Oracle tests of the status trackers (port/status/status_tracker.cpp, msm2/status_tracker.h): StatusEffectTrackerBase vf10 0x16ae070 (the damage event handler), vf19 0x16ae560, vf11 0x16ae270,
// vf18 0x16ae4e0, the batch update 0x16ae690, and StatusEffectTrackerWebbed vf11 0x16e5d60 and vf18 0x16e6a80, on random trackers, events, actors and callee answers. The original runs from
// Spider-Man2.exe with the tracker's own small virtuals (+0x70 0x16ae480, +0xa0 0x16ae5c0, +0xb0 0x16ae620, vf19), the status type remap 0x34267d0 and the shot handle 0x29ba730 real; the component
// and actor lookups (0x28a8970, 0x29bd7b0, 0x29bd860, 0x29bea20, 0x29becd0, 0x2dbbde0, 0x2dbbe00), the status entries 0x39eefb0, the event record 0x34263f0, the bus post 0x2a3eea0, the
// positions 0x29ba760, the flags 0x29ba9f0 / 0x29ba130, the threshold query 0xbeac40, the shell calls (0x3098730, 0x3f0cc0, 0x16e7120, 0x16e8160, 0x16e8010, 0x16e7830, 0x16e79e0), the effect calls
// (0x16c6f90, 0x16e6f30), the random 0x307ec20 and the tracker's other virtuals (+0x58, +0x78, +0x80, +0x88, +0x90, +0xb8) are logging stubs. Compares the call logs (arguments by bits) and the bytes the
// original writes (the tracker, the posted events, the effect). Needs the game files. Usage: status_tracker_oracle <recordings> <test set> [cases]
#include <asm/prctl.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <bit>
#include <climits>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/status_tracker.h"
#include "oracle.h"

using namespace msm2;
using namespace msm2::status;
using shot::DamageEvent;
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
  bool chance(int pct) { return int(next() % 100) < pct; }
  float uni(float a, float b) { return a + (b - a) * (float)((next() >> 40) * 0x1p-24); }
};
float bits(uint32_t b) { return std::bit_cast<float>(b); }
// Floats on the gates (0, 1e-4, 0.5, 1), infinities, NaNs with different payloads, ordinary values.
float pick(Rng& r) {
  static const uint32_t k[] = {0x0,        0x80000000, 0x38d1b717, 0x38d1b716, 0x38d1b718, 0x3f000000, 0x3f800000, 0xbf800000, 0x7f800000, 0xff800000,
                               0x7fc00000, 0x7fc00001, 0xffc00002, 0x7f800001, 0x7f7fffff, 0x00000001, 0x41200000, 0x41f00000};
  switch (r.next() % 5) {
    case 0: return bits(k[r.next() % (sizeof k / sizeof *k)]);
    case 1: return r.uni(-1e-3f, 1e-3f);
    case 2: return r.uni(0.0f, 2.0f);
    case 3: return r.uni(0.0f, 40.0f);
    default: return r.uni(-100.0f, 100.0f);
  }
}
double pickd(Rng& r) {
  switch (r.next() % 4) {
    case 0: return 0.0;
    case 1: return r.uni(0.0f, 100.0f);
    case 2: return -double(r.uni(0.0f, 10.0f));
    default: return std::bit_cast<double>(r.next());
  }
}

enum Call : uint32_t {
  kSetFlag = 1, kClearFlag, kPost, kLookup, kResolve32, kFindTable, kFindList, kFindLoose, kParent, kRoot, kPosition, kRemap, kEntry, kCopyEvent, kAddStatus, kCreateEffect, kRefresh, kEnded,
  kDurationFactor, kNotFull, kThreshold, kShellName, kBotShell, kCreateShell, kShellDone, kShellUpdate, kShellFull, kShellReset, kSetDuration, kReWebbed, kRandom
};

struct Ctx {
  std::vector<uint8_t> log[2];
  alignas(16) uint8_t t[0x500] = {}, vt[0x100] = {}, actor[0x100] = {}, obj[0x100] = {}, srcComp[0x100] = {}, srcActor[0x100] = {}, srcObj[0x100] = {}, effect[0x100] = {}, created[0x100] = {};
  alignas(16) uint8_t damage[0x4d0] = {}, entries[4][0x40] = {}, post[0x4d0] = {}, post2[0x4d0] = {}, botComp[0x100] = {}, botCfg[0x100] = {}, root[0x100] = {};
  alignas(16) uint8_t chain[3][0x100] = {}, chainComp[3][2][0x40] = {}, looseComp[0x40] = {}, trackerList[3][0x500] = {};
  Vec3 posSelf, posSrc;
  int chainLen;
  bool hasComp[3][2], hasLoose[3], hasEffect, hasEffectFull, hasCreated, hasBot, hasCfg, hasChainActor, blocked;
  uint32_t remapXor, rand32, nextEntryAnswer;
  float durationFactor, threshold;
  double now;
  const uint8_t* exeBase;
} c;
template <class T> void val(int who, T v) {
  auto* b = reinterpret_cast<const uint8_t*>(&v);
  c.log[who].insert(c.log[who].end(), b, b + sizeof v);
}
void raw(int who, const void* p, size_t n) { c.log[who].insert(c.log[who].end(), static_cast<const uint8_t*>(p), static_cast<const uint8_t*>(p) + n); }
template <class T> T ld(const uint8_t* p) {
  T v;
  std::memcpy(&v, p, sizeof v);
  return v;
}
template <class T> void put(uint8_t* at, const T& v) { std::memcpy(at, &v, sizeof v); }
void fillRandom(Rng& r, uint8_t* p, size_t n) {
  for (size_t off = 0; off + 8 <= n; off += 8) put<uint64_t>(p + off, r.next());
}

// A pointer as (object, offset) for the logs.
void loc(int who, const void* p) {
  const auto* q = static_cast<const uint8_t*>(p);
  const auto in = [&](const uint8_t* base, size_t n, uint32_t id) {
    if (q >= base && q < base + n) return val(who, id), val(who, uint32_t(q - base)), true;
    return false;
  };
  if (!q) return val(who, uint32_t(0)), val(who, uint32_t(0));
  if (in(c.t, sizeof c.t, 1) || in(c.actor, sizeof c.actor, 2) || in(c.srcComp, sizeof c.srcComp, 3) || in(c.srcActor, sizeof c.srcActor, 4) || in(c.effect, sizeof c.effect, 5) ||
      in(c.created, sizeof c.created, 6) || in(c.botComp, sizeof c.botComp, 7) || in(c.botCfg, sizeof c.botCfg, 8) || in(c.root, sizeof c.root, 9) || in(c.looseComp, sizeof c.looseComp, 10) ||
      in(c.damage, sizeof c.damage, 11) || in(c.post, sizeof c.post, 12) || in(c.post2, sizeof c.post2, 13) || in(c.srcObj, sizeof c.srcObj, 14) || in(c.obj, sizeof c.obj, 15))
    return;
  for (int i = 0; i < 3; ++i) {
    if (in(c.chain[i], 0x100, 0x20 + i)) return;
    for (int j = 0; j < 2; ++j)
      if (in(c.chainComp[i][j], 0x40, 0x30 + 2 * i + j)) return;
  }
  for (int i = 0; i < 4; ++i)
    if (in(c.entries[i], 0x40, 0x40 + i)) return;
  val(who, uint32_t(0xdead)), val(who, uint32_t(0));
}

// ---- the answers, shared by both sides
void aSetFlag(int who, void* t, uint32_t f) { val(who, kSetFlag), loc(who, t), val(who, f); }
void aClearFlag(int who, void* t, uint32_t f) { val(who, kClearFlag), loc(who, t), val(who, f); }
uint8_t* aPost(int who, uint32_t hash, uint32_t sender, uint8_t* buffer) {
  val(who, kPost), val(who, hash), val(who, sender);
  return buffer;
}
const uint8_t* aLookup(int who, const void* handle) {
  bool effect = handle == c.t + Tracker::kEffect;
  for (auto& tr : c.trackerList) effect |= handle == tr + Tracker::kEffect;
  val(who, kLookup), val(who, uint32_t(effect)), val(who, ld<uint32_t>(static_cast<const uint8_t*>(handle)));
  return effect ? (c.hasEffect ? c.effect : nullptr) : c.srcComp;
}
const uint8_t* aResolve32(int who, const void* handle) {
  val(who, kResolve32), val(who, ld<uint32_t>(static_cast<const uint8_t*>(handle)));
  return c.hasChainActor ? c.chain[0] : nullptr;
}
void* aFind(int who, Call kind, const uint8_t* base, uint32_t off, uint32_t rva) {
  const uint8_t* actor = base - off;
  val(who, kind), loc(who, actor), val(who, rva);
  if (actor == c.actor) return rva == kClsBot && c.hasBot ? c.botComp : nullptr;
  for (int i = 0; i < 3; ++i)
    if (actor == c.chain[i]) {
      if (kind == kFindLoose) return c.hasLoose[i] ? c.looseComp : nullptr;
      const int j = rva == kClsBot ? 0 : 1;
      return c.hasComp[i][j] ? c.chainComp[i][j] : nullptr;
    }
  std::abort();
}
const uint8_t* aParent(int who, const uint8_t* actor) {
  val(who, kParent), loc(who, actor);
  for (int i = 0; i < c.chainLen; ++i)
    if (actor == c.chain[i]) return i + 1 < c.chainLen ? c.chain[i + 1] : nullptr;
  std::abort();
}
const uint8_t* aRoot(int who, const uint8_t* actor) {
  val(who, kRoot), loc(who, actor);
  return c.root;
}
const Vec3* aPosition(int who, const void* obj) {
  val(who, kPosition), loc(who, obj);
  return obj == c.t ? &c.posSelf : &c.posSrc;
}
const uint8_t* aEntry(int who, const void* event, uint32_t index) {
  val(who, kEntry), loc(who, event), val(who, index);
  return c.entries[index & 3];
}
void aCopyEvent(int who, void* record, const void* event) {
  val(who, kCopyEvent), loc(who, record), loc(who, event);
  put<uint64_t>(static_cast<uint8_t*>(record) + Tracker::kEventCopy, ld<uint64_t>(static_cast<const uint8_t*>(event) + 0x138));  // the record gets something of the event
}
void aAddStatus(int who, void* t, float amount, uint32_t source) {
  val(who, kAddStatus), loc(who, t), val(who, std::bit_cast<uint32_t>(amount)), val(who, source);
}
const uint8_t* aCreateEffect(int who, void* t, uint32_t source) {
  val(who, kCreateEffect), loc(who, t), val(who, source);
  return c.hasCreated ? c.created : nullptr;
}
void aTrackerCall(int who, Call kind, void* t) { val(who, kind), loc(who, t); }
float aDurationFactor(int who, void* t) {
  val(who, kDurationFactor), loc(who, t);
  return c.durationFactor;
}
float aThreshold(int who, float threshold, const void* actor) {
  val(who, kThreshold), val(who, std::bit_cast<uint32_t>(threshold)), loc(who, actor);
  return c.threshold;
}
const void* aShellName(int who, const void* p) {
  val(who, kShellName), loc(who, p);
  return static_cast<const uint8_t*>(p) + 0x10;
}
const uint8_t* aBotShell(int who, const void* bot) {
  val(who, kBotShell), loc(who, bot);
  return c.hasCfg ? c.botCfg : nullptr;
}
void aCreateShell(int who, void* t, const char* tag, uint64_t key, const void* name) {
  val(who, kCreateShell), loc(who, t);
  raw(who, tag, std::strlen(tag) + 1);
  val(who, key), loc(who, name);
}
void aSetDuration(int who, const void* effect, float d) { val(who, kSetDuration), loc(who, effect), val(who, std::bit_cast<uint32_t>(d)); }
uint8_t* aReWebbed(int who, void* t) {
  val(who, kReWebbed), loc(who, t);
  return c.post2;
}
uint32_t aRandom(int who) {
  val(who, kRandom);
  return c.rand32;
}

// ---- the original's stubs
MSABI void s_setFlag(void* t, uint16_t f) { aSetFlag(1, t, f); }
MSABI void s_clearFlag(void* t, uint16_t f) { aClearFlag(1, t, f); }
MSABI void* s_post(const void* bus, uint32_t hash, uint32_t sender, uint32_t*, uint32_t, uint8_t, uint64_t, uint32_t, uint8_t, float, float, uint64_t, uint64_t) {
  if (bus != c.exeBase + 0xbb51c20) std::abort();
  return aPost(1, hash, sender, c.post);
}
MSABI void* s_lookup(void* handle) { return const_cast<uint8_t*>(aLookup(1, handle)); }
MSABI void* s_resolve32(void* handle) { return const_cast<uint8_t*>(aResolve32(1, handle)); }
MSABI void* s_findTable(void* a, const void* cls) { return aFind(1, kFindTable, static_cast<uint8_t*>(a), 0x80, uint32_t(static_cast<const uint8_t*>(cls) - c.exeBase)); }
MSABI void* s_findList(void* a, const void* cls) { return aFind(1, kFindList, static_cast<uint8_t*>(a), 0x58, uint32_t(static_cast<const uint8_t*>(cls) - c.exeBase)); }
MSABI void* s_findLoose(void* a, const void* cls) { return aFind(1, kFindLoose, static_cast<uint8_t*>(a), 0x58, uint32_t(static_cast<const uint8_t*>(cls) - c.exeBase)); }
MSABI void* s_parent(void* actor) { return const_cast<uint8_t*>(aParent(1, static_cast<uint8_t*>(actor))); }
MSABI void* s_root(void* actor) { return const_cast<uint8_t*>(aRoot(1, static_cast<uint8_t*>(actor))); }
MSABI void* s_position(void* obj) { return const_cast<Vec3*>(aPosition(1, obj)); }
MSABI uint32_t s_remap(uint32_t type) {
  val(1, kRemap), val(1, type);
  return type ^ c.remapXor;
}
MSABI void* s_entry(void* event, uint32_t index) { return const_cast<uint8_t*>(aEntry(1, event, index)); }
MSABI void s_copyEvent(void* record, void* event, uint8_t zero) {
  if (zero != 0) std::abort();
  aCopyEvent(1, static_cast<uint8_t*>(record) - Tracker::kEventCopy, event);
}
MSABI void s_addStatus(void* t, float amount, uint32_t source) { aAddStatus(1, t, amount, source); }
MSABI void* s_createEffect(void* t, uint32_t source) { return const_cast<uint8_t*>(aCreateEffect(1, t, source)); }
MSABI void s_refresh(void* t) { aTrackerCall(1, kRefresh, t); }
MSABI void s_ended(void* t) { aTrackerCall(1, kEnded, t); }
MSABI float s_durationFactor(void* t) { return aDurationFactor(1, t); }
MSABI void s_notFull(void* t) { aTrackerCall(1, kNotFull, t); }
MSABI void s_threshold(const void* table, void* out, float threshold, uint32_t eight, void* actor, void* inout) {
  if (table != c.exeBase + 0x99bd190 || eight != 8 || !inout) std::abort();
  const float answer = aThreshold(1, threshold, actor);
  put<float>(static_cast<uint8_t*>(out) + 8, answer);
}
MSABI void* s_shellName(void* p) { return const_cast<void*>(aShellName(1, p)); }
MSABI void* s_botShell(void* bot) { return const_cast<uint8_t*>(aBotShell(1, bot)); }
MSABI void s_createShell(void* t, const char* tag, uint64_t key, void* name) { aCreateShell(1, t, tag, key, name); }
MSABI void s_shellDone(void* t) { aTrackerCall(1, kShellDone, t); }
MSABI void s_shellUpdate(void* t) { aTrackerCall(1, kShellUpdate, t); }
MSABI void s_shellFull(void* t) { aTrackerCall(1, kShellFull, t); }
MSABI void s_shellReset(void* t) { aTrackerCall(1, kShellReset, t); }
MSABI void s_setDuration(void* effect, float d) { aSetDuration(1, effect, d); }
MSABI void* s_reWebbed(void* t, float, float) { return aReWebbed(1, t); }
MSABI uint32_t s_random() { return aRandom(1); }

// ---- the port's environment: the same answers
struct Port final : TrackerEnv {
  double GameTime() override { return c.now; }
  void SetFlag(Tracker& t, uint32_t f) override { aSetFlag(0, &t, f); }
  void ClearFlag(Tracker& t, uint32_t f) override { aClearFlag(0, &t, f); }
  uint8_t* PostEvent(uint32_t hash, uint32_t sender) override { return aPost(0, hash, sender, c.post); }
  const uint8_t* LookupComponent(const uint32_t* handle) override { return aLookup(0, handle); }
  const uint8_t* ResolveActor32(const uint32_t* handle) override { return aResolve32(0, handle); }
  void* FindComponentTable(const uint8_t* a, uint32_t cls) override { return aFind(0, kFindTable, a, 0x80, cls); }
  void* FindComponentList(const uint8_t* a, uint32_t cls) override { return aFind(0, kFindList, a, 0x58, cls); }
  void* FindComponentLoose(const uint8_t* a, uint32_t cls) override { return aFind(0, kFindLoose, a, 0x58, cls); }
  const uint8_t* ParentActor(const uint8_t* actor) override { return aParent(0, actor); }
  const uint8_t* RootOfActor(const uint8_t* actor) override { return aRoot(0, actor); }
  const Vec3* ActorPosition(const void* obj) override { return aPosition(0, obj); }
  bool IsBlocked(Tracker& t) override { return !(c.now >= t.at<double>(Tracker::kDisabledUntil)); }  // vcomisd; setb: below or unordered
  uint32_t RemapType(uint32_t type) override { return val(0, kRemap), val(0, type), type ^ c.remapXor; }
  const uint8_t* StatusEntryAt(const DamageEvent& e, uint32_t index) override { return aEntry(0, &e, index); }
  void CopyEvent(Tracker& t, const DamageEvent& e) override { aCopyEvent(0, &t, &e); }
  void AddStatus(Tracker& t, float amount, uint32_t source) override { aAddStatus(0, &t, amount, source); }
  const uint8_t* CreateEffect(Tracker& t, uint32_t source) override { return aCreateEffect(0, &t, source); }
  void RefreshEffect(Tracker& t) override { aTrackerCall(0, kRefresh, &t); }
  void EffectEnded(Tracker& t) override { aTrackerCall(0, kEnded, &t); }
  float DurationFactor(Tracker& t) override { return aDurationFactor(0, &t); }
  void NotFull(Tracker& t) override { aTrackerCall(0, kNotFull, &t); }
  float ResolveThreshold(float threshold, const uint8_t* actor) override { return aThreshold(0, threshold, actor); }
  const void* ShellName(const void* p) override { return aShellName(0, p); }
  const uint8_t* BotShellConfig(void* bot) override { return aBotShell(0, bot); }
  void CreateShell(Tracker& t, const char* tag, uint64_t key, const void* name) override { aCreateShell(0, &t, tag, key, name); }
  void ShellDone(Tracker& t) override { aTrackerCall(0, kShellDone, &t); }
  void ShellUpdate(Tracker& t) override { aTrackerCall(0, kShellUpdate, &t); }
  void ShellFull(Tracker& t) override { aTrackerCall(0, kShellFull, &t); }
  void ShellReset(Tracker& t) override { aTrackerCall(0, kShellReset, &t); }
  void SetEffectDuration(const uint8_t* effect, float d) override { aSetDuration(0, effect, d); }
  uint8_t* PostReWebbed(Tracker& t) override { return aReWebbed(0, &t); }
  uint32_t Random24() override { return aRandom(0) >> 8; }
};

alignas(16) uint8_t teb[0x2000];
void threadSetup() {
  const uint64_t self = reinterpret_cast<uint64_t>(teb);
  std::memcpy(teb + 0x30, &self, 8);
  if (syscall(SYS_arch_prctl, ARCH_SET_GS, self) != 0) std::abort();
}

struct State {
  uint8_t t[sizeof c.t], post[sizeof c.post], post2[sizeof c.post2], effect[sizeof c.effect], damage[sizeof c.damage], extra[3][sizeof c.t];
};
void save(State& st) {
  std::memcpy(st.t, c.t, sizeof st.t), std::memcpy(st.post, c.post, sizeof st.post), std::memcpy(st.post2, c.post2, sizeof st.post2);
  std::memcpy(st.effect, c.effect, sizeof st.effect), std::memcpy(st.damage, c.damage, sizeof st.damage), std::memcpy(st.extra, c.trackerList, sizeof st.extra);
}
void load(const State& st) {
  std::memcpy(c.t, st.t, sizeof st.t), std::memcpy(c.post, st.post, sizeof st.post), std::memcpy(c.post2, st.post2, sizeof st.post2);
  std::memcpy(c.effect, st.effect, sizeof st.effect), std::memcpy(c.damage, st.damage, sizeof st.damage), std::memcpy(c.trackerList, st.extra, sizeof st.extra);
}
}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
  ts::Checker k{"status_tracker_oracle"};
  Rng r(2026);
  c.exeBase = &o.exe.ref<uint8_t>(0);
  threadSetup();
  const std::pair<uint32_t, const void*> patches[] = {
      {0x29ba9f0, (const void*)&s_setFlag},    {0x29ba130, (const void*)&s_clearFlag},   {0x2a3eea0, (const void*)&s_post},         {0x29bd7b0, (const void*)&s_lookup},
      {0x28a8970, (const void*)&s_resolve32},  {0x29bd860, (const void*)&s_findTable},   {0x29bea20, (const void*)&s_findList},     {0x29becd0, (const void*)&s_findLoose},
      {0x2dbbde0, (const void*)&s_parent},     {0x2dbbe00, (const void*)&s_root},        {0x29ba760, (const void*)&s_position},    {0x39eefb0, (const void*)&s_entry},
      {0x34263f0, (const void*)&s_copyEvent},  {0xbeac40, (const void*)&s_threshold},    {0x3098730, (const void*)&s_shellName},   {0x3f0cc0, (const void*)&s_botShell},
      {0x16e7120, (const void*)&s_createShell}, {0x16e8160, (const void*)&s_shellDone},  {0x16e8010, (const void*)&s_shellUpdate},  {0x16e7830, (const void*)&s_shellFull},
      {0x16e79e0, (const void*)&s_shellReset}, {0x16c6f90, (const void*)&s_setDuration}, {0x16e6f30, (const void*)&s_reWebbed},     {0x307ec20, (const void*)&s_random}};
  for (auto [a, fn] : patches) o.exe.patch_jump(a, fn);
  // Oracle::get stubs 0x29ba730 (the actor handle, zeroed); this test wants the real one.
  static const uint8_t actorHandle[12] = {0x48, 0x8b, 0x41, 0x10, 0x0f, 0xb7, 0x48, 0x08, 0x8b, 0x40, 0x0c, 0x81};
  std::memcpy(o.exe.at(0x29ba730), actorHandle, sizeof actorHandle);
  const float identity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
  std::memcpy(&o.exe.ref<uint8_t>(0xa019980), identity, sizeof identity);
  o.exe.ref<uint64_t>(0xc2194f8) = reinterpret_cast<uint64_t>(&s_remap);  // the status type remap hook
  auto o_handle = o.fn<MSABI void (*)(void*, void*)>(0x16ae070);
  auto o_identity = o.fn<MSABI void (*)(void*, void*)>(0x16ae560);
  auto o_addBase = o.fn<MSABI void (*)(void*, float, uint32_t)>(0x16ae270);
  auto o_addWebbed = o.fn<MSABI void (*)(void*, float, uint32_t)>(0x16e5d60);
  auto o_batch = o.fn<MSABI void (*)(void**, int32_t, float)>(0x16ae690);
  auto o_blockout = o.fn<MSABI void (*)(void*)>(0x16ae4e0);
  auto o_ended = o.fn<MSABI void (*)(void*)>(0x16e6a80);
  static Port port;

  put<void*>(c.t, c.vt);
  put<void*>(c.vt + 0x58, (void*)&s_addStatus);
  put<void*>(c.vt + 0x70, (void*)(&o.exe.ref<uint8_t>(0x16ae480)));
  put<void*>(c.vt + 0x78, (void*)&s_durationFactor);
  put<void*>(c.vt + 0x80, (void*)&s_createEffect);
  put<void*>(c.vt + 0x88, (void*)&s_refresh);
  put<void*>(c.vt + 0x90, (void*)&s_ended);
  put<void*>(c.vt + 0x98, (void*)(&o.exe.ref<uint8_t>(0x16ae560)));
  put<void*>(c.vt + 0xa0, (void*)(&o.exe.ref<uint8_t>(0x16ae5c0)));
  put<void*>(c.vt + 0xb0, (void*)(&o.exe.ref<uint8_t>(0x16ae620)));
  put<void*>(c.vt + 0xb8, (void*)&s_notFull);
  put<void*>(c.actor, c.obj);
  put<void*>(c.srcComp + 0x10, c.srcActor);
  put<void*>(c.srcActor, c.srcObj);
  long paths[10] = {};
  for (int i = 0; i < n; ++i) {
    for (auto& l : c.log) l.clear();
    fillRandom(r, c.t, sizeof c.t);
    fillRandom(r, c.damage, sizeof c.damage);
    fillRandom(r, c.entries[0], sizeof c.entries);
    fillRandom(r, c.post, sizeof c.post);
    fillRandom(r, c.post2, sizeof c.post2);
    fillRandom(r, c.effect, sizeof c.effect);
    fillRandom(r, c.created, sizeof c.created);
    fillRandom(r, c.botCfg, sizeof c.botCfg);
    fillRandom(r, c.obj, sizeof c.obj);
    fillRandom(r, c.srcObj, sizeof c.srcObj);
    fillRandom(r, c.trackerList[0], sizeof c.trackerList);
    fillRandom(r, c.chainComp[0][0], sizeof c.chainComp);
    fillRandom(r, c.looseComp, sizeof c.looseComp);
    for (uint8_t* a : {c.actor, c.srcActor, c.root, c.chain[0], c.chain[1], c.chain[2]}) {
      put<uint16_t>(a + 8, uint16_t(r.next()));
      put<uint32_t>(a + 0xc, uint32_t(r.next()));
      put<uint16_t>(a + 0x88, r.chance(50) ? 0 : uint16_t(1 + r.next() % 3));
    }
    // wire up the trackers: the one under test and three for the batch
    const auto wire = [&](uint8_t* t) {
      put<void*>(t, c.vt);
      put<void*>(t + Tracker::kActor, c.actor);
      put<uint8_t>(t + Tracker::kFlags, r.chance(70) ? 1 : uint8_t(r.next()));
      for (uint32_t off : {0x18u, 0x54u, 0x58u, 0x5cu, 0x60u, 0x64u, 0x68u, 0x6cu, 0x74u, 0x78u, 0x7cu, 0x80u, 0x84u, 0x350u, 0x3b8u, 0x3bcu, 0x40cu, 0x410u, 0x440u, 0x444u})
        put<float>(t + off, r.chance(55) ? pick(r) : r.uni(0.0f, 30.0f));
      put<float>(t + Tracker::kTimeScale, r.chance(70) ? 1.0f : pick(r));
      put<uint32_t>(t + Tracker::kEffect, r.chance(40) ? 0 : uint32_t(1 + r.next() % 5));
      put<uint32_t>(t + Tracker::kSource, r.chance(50) ? ld<uint32_t>(c.effect + 0x48) : uint32_t(r.next() % 4));
      put<uint32_t>(t + Tracker::kRefreshMode, r.chance(40) ? 1 : uint32_t(r.next() % 3));
      put<uint32_t>(t + Tracker::kType, r.chance(70) ? 0x15 : uint32_t(r.next() % 50));
      put<double>(t + Tracker::kDisabledUntil, r.chance(50) ? 0.0 : pickd(r));
      put<double>(t + Tracker::kLastWebbed, pickd(r));
      put<uint8_t>(t + Tracker::kShellFullOnly, r.chance(50) ? 0 : uint8_t(r.next()));
      for (uint32_t off : {0x37cu, 0x380u, 0x394u, 0x398u}) put<uint32_t>(t + off, r.chance(50) ? uint32_t(r.next()) | 0x80000000u : r.chance(25) ? 0u : uint32_t(r.next()) & 0x7fffffffu);
    };
    wire(c.t);
    for (auto& tr : c.trackerList) wire(tr);
    put<uint32_t>(c.effect + 0x48, r.chance(50) ? ld<uint32_t>(c.t + Tracker::kSource) : uint32_t(r.next() % 4));
    c.effect[0x8b] = r.chance(70) ? 0 : uint8_t(r.next());
    put<float>(c.effect + 0x54, r.chance(60) ? pick(r) : r.uni(0.0f, 5.0f));
    put<float>(c.effect + 0x50, r.chance(60) ? pick(r) : r.uni(0.0f, 5.0f));
    put<uint32_t>(c.created + 0x1c, uint32_t(r.next()));
    c.now = r.chance(50) ? pickd(r) : double(r.uni(0.0f, 200.0f));
    o.exe.ref<double>(0xc10e6e0) = c.now;
    c.chainLen = 1 + int(r.next() % 3);
    c.hasChainActor = r.chance(85);
    for (auto& row : c.hasComp)
      for (bool& b : row) b = r.chance(45);
    for (bool& b : c.hasLoose) b = r.chance(50);
    for (auto& row : c.chainComp)
      for (auto& comp : row) put<uint32_t>(comp + 0x1c, uint32_t(r.next()));
    put<uint32_t>(c.looseComp + 0x1c, uint32_t(r.next()));
    for (uint32_t off : {0x18u, 0x30u}) put<uint32_t>(c.botCfg + off, r.chance(50) ? uint32_t(r.next()) | 0x80000000u : r.chance(25) ? 0u : uint32_t(r.next()) & 0x7fffffffu);
    c.hasEffect = r.chance(70), c.hasCreated = r.chance(85), c.hasBot = r.chance(70), c.hasCfg = r.chance(70);
    put<void*>(c.botComp, nullptr);
    c.remapXor = r.chance(50) ? 0 : uint32_t(r.next() % 8);
    c.rand32 = uint32_t(r.next());
    c.durationFactor = r.chance(40) ? pick(r) : r.uni(0.0f, 2.0f);
    c.threshold = r.chance(30) ? pick(r) : r.uni(0.0f, 60.0f);
    c.posSelf = {r.uni(-50, 50), r.uni(-50, 50), r.uni(-50, 50)};
    c.posSrc = {r.uni(-50, 50), r.uni(-50, 50), r.uni(-50, 50)};
    if (r.chance(10)) c.posSrc = c.posSelf;
    if (r.chance(10)) c.posSrc.x = pick(r);
    for (uint32_t off : {0x20u, 0x24u, 0x28u}) put<float>(c.obj + off, r.chance(25) ? pick(r) : r.uni(-1.0f, 1.0f));
    put<void*>(c.actor, r.chance(88) ? c.obj : nullptr);
    // the damage event
    put<uint32_t>(c.damage + 0x288, r.chance(80) ? 0 : uint32_t(r.next()));
    put<uint32_t>(c.damage + 0x178, uint32_t(r.next() % 5));
    put<uint32_t>(c.damage + 0x138, uint32_t(r.next()));
    for (auto& e : c.entries) {
      put<uint32_t>(e + 0x28, r.chance(60) ? ld<uint32_t>(c.t + Tracker::kType) : uint32_t(r.next() % 50) ^ c.remapXor);
      for (uint32_t off : {0x2cu, 0x30u, 0x34u}) put<float>(e + off, r.chance(50) ? pick(r) : r.uni(0.0f, 10.0f));
    }
    const float amount = r.chance(40) ? pick(r) : r.uni(0.0f, 40.0f);
    const uint32_t source = r.chance(30) ? ld<uint32_t>(c.effect + 0x48) : uint32_t(r.next());
    const float dt = r.chance(30) ? pick(r) : r.uni(0.0f, 0.1f);
    const auto has = [&](Call kind) {
      for (size_t q = 0; q + 4 <= c.log[1].size(); ++q)
        if (ld<uint32_t>(&c.log[1][q]) == kind) return true;
      return false;
    };
    State pristine, afterOriginal;
    const auto run = [&](const char* what, auto&& original, auto&& portCall) {
      load(pristine);
      for (auto& l : c.log) l.clear();
      original();
      save(afterOriginal);
      load(pristine);
      portCall();
      State got;
      save(got);
      k.eq_bytes(c.log[0], c.log[1], what, i);
      k.eq_bytes(got.t, afterOriginal.t, what, i);
      k.eq_bytes(got.post, afterOriginal.post, what, i);
      k.eq_bytes(got.post2, afterOriginal.post2, what, i);
      k.eq_bytes(got.damage, afterOriginal.damage, what, i);
      k.eq_bytes({got.extra[0], sizeof got.extra}, {afterOriginal.extra[0], sizeof afterOriginal.extra}, what, i);
    };
    save(pristine);
    auto* t = reinterpret_cast<Tracker*>(c.t);
    auto* ev = reinterpret_cast<DamageEvent*>(c.damage);
    run("0x16ae560 (vf19: calls, tracker)", [&] { o_identity(c.t, c.damage); }, [&] { CopyEventIdentity(*t, *ev, port); });
    run("0x16ae070 (vf10: calls, tracker)", [&] { o_handle(c.t, c.damage); }, [&] { HandleDamageEvent(*t, *ev, port); });
    paths[0] += has(kAddStatus);
    run("0x16ae270 (base vf11: calls, tracker, event)", [&] { o_addBase(c.t, amount, source); }, [&] { AddStatusBase(*t, amount, source, port); });
    paths[1] += has(kPost);
    paths[2] += has(kCreateEffect);
    paths[3] += has(kRefresh);
    c.hasCreated = true;  // the Webbed add dereferences the new effect without a test
    run("0x16e5d60 (Webbed vf11: calls, tracker, events)", [&] { o_addWebbed(c.t, amount, source); }, [&] { AddStatusWebbed(*t, amount, source, port); });
    paths[4] += has(kCreateShell);
    paths[5] += has(kSetDuration);
    paths[6] += has(kReWebbed);
    paths[7] += has(kNotFull);
    {
      void* list[4] = {c.trackerList[0], c.trackerList[1], c.trackerList[2], nullptr};
      Tracker* ptrs[3] = {reinterpret_cast<Tracker*>(c.trackerList[0]), reinterpret_cast<Tracker*>(c.trackerList[1]), reinterpret_cast<Tracker*>(c.trackerList[2])};
      const int32_t count = int32_t(r.next() % 4);
      run("0x16ae690 (batch: calls, trackers)", [&] { o_batch(list, count, dt); }, [&] { UpdateBatch(ptrs, uint32_t(count), dt, port); });
      paths[8] += has(kEnded);
    }
    run("0x16ae4e0 (vf18: tracker)", [&] { o_blockout(c.t); }, [&] { StartBlockout(*t, port); });
    run("0x16e6a80 (Webbed vf18: calls, tracker)", [&] { o_ended(c.t); }, [&] { WebbedEffectEnded(*t, port); });
    paths[9] += has(kShellReset);
  }
  std::fprintf(stderr, "%d cases (handler adds %ld; base: posts %ld, effects %ld, refreshes %ld; Webbed: shells %ld, durations %ld, re-webbed %ld, not full %ld; batch ends %ld; ended %ld)\n", n, paths[0], paths[1],
               paths[2], paths[3], paths[4], paths[5], paths[6], paths[7], paths[8], paths[9]);
  return k.report();
}
