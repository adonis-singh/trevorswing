// Oracle tests of the web shot's damage packet (port/shot/shot_damage.cpp, msm2/shot_damage.h): ShotActionDamage vf2 0x364a600 and vf1 0x364aa20, the event fill 0x364b440, the
// status entry 0x3426110 (each also on its own) on random shots, actions, messages, actors and callee answers. The original runs from Spider-Man2.exe with the damage tier pick
// 0x364b010, 0x364b0b0, the handle init 0x34d2b30, the action refresh 0x364b750 / 0x364b230, the shot field copies 0x3610520 .. 0x3610560, the shot handle 0x29ba730, the event
// fill and the status entry real; the message reads (0x3093b20, 0x35051c0), the entity and component lookups (0x34d2d20, 0x28a8970, 0x29bd860, 0x29bea20, 0x29bd7b0), the status array
// and template calls (0x39ed4b0, 0x39eef80, 0x39eef20, 0x3098730, 0x3425e70), the event queue (0x34098f0, 0x3409830, 0x34097e0), the weak spot lookup (0x342b650, 0x2afca60), the player test
// 0x28a5b60 and the vtable calls (the action's +8 and +0x18, the tuner's +0x50, the weak spot's +0x88, the weapon's +0x78, the motion's +0x78) are logging stubs. Compares the call logs
// (arguments by bits) and the bytes the original writes (action, event, status entries). The crc of "head" the exe computes into a static is checked against kHeadHash first.
// Needs the game files. Usage: shot_damage_oracle <recordings> <test set> [cases]
#include <asm/prctl.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <bit>
#include <climits>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/shot_damage.h"
#include "oracle.h"

using namespace msm2;
using namespace msm2::shot;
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
// Floats on the gates (1e-4, 0.01, 0), zeros, infinities, NaNs with different payloads, ordinary values.
float pick(Rng& r) {
  static const uint32_t k[] = {0x0,        0x80000000, 0x38d1b717, 0x38d1b716, 0x38d1b718, 0xb8d1b717, 0x3c23d70a, 0x3c23d709, 0x3c23d70b, 0x3f800000,
                               0xbf800000, 0x7f800000, 0xff800000, 0x7fc00000, 0x7fc00001, 0xffc00002, 0x7f800001, 0x7f7fffff, 0x00000001, 0x00000000};
  switch (r.next() % 6) {
    case 0: return bits(k[r.next() % (sizeof k / sizeof *k)]);
    case 1: return r.uni(-1e-3f, 1e-3f);
    case 2: return r.uni(0.0f, 2.0f);
    case 3: return r.uni(-0.05f, 0.05f);
    default: return r.uni(-100.0f, 100.0f);
  }
}

enum Call : uint32_t {
  kFindField = 1, kReadField, kResolveEntity, kResolve32, kFindTable, kFindList, kLookup, kMotionVelocity, kMacro, kPlayer, kTuner, kQueueJoint, kQueuePos, kQueueBare, kWeakspot,
  kJointRecord, kWeakspotHit, kPost, kNewStatus, kStatusEntry, kTemplateAt, kTemplateData, kSetTemplate, kBuild
};
constexpr uint32_t kClasses[] = {kClsShotBase, kClsWeaponBase, kClsDamageTuner};
constexpr int kNumClasses = 3;
constexpr uint32_t kHashes[] = {kFieldDistance, kFieldFalloff, kFieldScaledFlag, kFieldHitPosition, kFieldHitNormal, kFieldTarget, kFieldTargetActor32, kFieldJointIndex, kFieldHitVelocity};
constexpr int kNumHashes = sizeof kHashes / sizeof *kHashes;
constexpr uint32_t kHandleWeapon = 0x1002, kHandleOwner = 0x1003, kHandleTarget32 = 0x1004, kHandleMotion = 0x1005;

struct Ctx {
  std::vector<uint8_t> log[2];
  alignas(16) uint8_t shot[0x200] = {}, action[0xf0] = {}, actionVt[0x40] = {}, shotActor[0x100] = {}, shotObj[0x100] = {}, target[0x100] = {}, targetObj[0x100] = {};
  alignas(16) uint8_t skeleton[0x40] = {}, jointRec[0x40] = {}, weaponActor[0x100] = {}, owner[0x100] = {}, other[0x100] = {}, weaponComp[0x600] = {}, weaponVt[0x100] = {};
  alignas(16) uint8_t tuner[0x40] = {}, tunerVt[0x100] = {}, weakspot[0x40] = {}, weakspotVt[0x100] = {}, motion[0x40] = {}, motionVt[0x100] = {};
  alignas(16) uint8_t event[0x4d0] = {}, entries[8][0x40] = {}, tmpl[8][0x40] = {}, tmplData[8][0x40] = {}, schema[0x40] = {}, msg[0x40] = {};
  alignas(16) float posBuf[3], normalBuf[3], dirBuf[3], velocity[3];
  uint8_t slotByte[kNumHashes];
  bool present[kNumHashes], readOk;
  uint8_t fieldVal[32][16];
  bool hasTarget, hasTarget32, hasOwner, hasWeaponActor, hasOther, hasMotion, hasWeaponComp, hasShotComp, hasTunerComp, hasWeakspot, hasRecord, weakspotAnswer, player;
  bool hasComp[3];
  float tunerOut[3];
  uint32_t nextEntry;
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

uint32_t idOf(const void* p) {
  const auto* q = static_cast<const uint8_t*>(p);
  if (!q) return 0;
  if (q == c.target) return 1;
  if (q == c.shot) return 2;
  if (q == c.action) return 3;
  if (q == c.shotActor) return 4;
  if (q == c.weaponActor) return 5;
  if (q == c.owner) return 6;
  if (q == c.other) return 7;
  if (q == c.weaponComp) return 8;
  if (q == c.tuner) return 9;
  if (q == c.weakspot) return 10;
  if (q == c.motion) return 11;
  if (q == c.skeleton) return 12;
  if (q == c.jointRec) return 13;
  if (q == c.event) return 14;
  if (q == c.shotObj) return 15;
  for (int i = 0; i < 8; ++i) {
    if (q == c.entries[i]) return 0x20 + i;
    if (q == c.tmpl[i]) return 0x30 + i;
    if (q == c.tmplData[i]) return 0x40 + i;
  }
  return 0xdead;
}
int classIndex(uint32_t rva) {
  for (int i = 0; i < kNumClasses; ++i)
    if (kClasses[i] == rva) return i;
  std::abort();
}
void vec(int who, const void* p) {
  if (!p) return val(who, uint32_t(0));
  val(who, uint32_t(1)), raw(who, p, 12);
}
void markBoth(uint8_t* e, unsigned bit) {
  put<uint64_t>(e + 8, ld<uint64_t>(e + 8) | (uint64_t(1) << bit));
  put<uint64_t>(e + 0x18, ld<uint64_t>(e + 0x18) | (uint64_t(1) << bit));
}

// ---- the answers, shared by both sides
const uint8_t* aFindField(int who, uint32_t hash) {
  val(who, kFindField), val(who, hash);
  for (int i = 0; i < kNumHashes; ++i)
    if (kHashes[i] == hash) return c.present[i] ? &c.slotByte[i] : nullptr;
  std::abort();
}
bool aReadField(int who, uint32_t slot, void* out, uint32_t size) {
  val(who, kReadField), val(who, slot), val(who, size);
  if (c.readOk && slot < 32) std::memcpy(out, c.fieldVal[slot], size);
  return c.readOk;
}
const uint8_t* aResolveEntity(int who, const void* handle) {
  val(who, kResolveEntity), val(who, ld<uint64_t>(static_cast<const uint8_t*>(handle)));
  return c.hasTarget ? c.target : nullptr;
}
const uint8_t* aResolve32(int who, const void* handle) {
  const uint32_t h = ld<uint32_t>(static_cast<const uint8_t*>(handle));
  const uint8_t* r = nullptr;
  switch (h) {
    case kHandleWeapon: r = c.hasWeaponActor ? c.weaponActor : nullptr; break;
    case kHandleOwner: r = c.hasOwner ? c.owner : nullptr; break;
    case kHandleTarget32: r = c.hasTarget32 ? c.target : nullptr; break;
    default: r = c.hasOther ? c.other : nullptr; break;
  }
  val(who, kResolve32), val(who, h), val(who, idOf(r));
  return r;
}
void* aFind(int who, Call kind, const uint8_t* base, uint32_t off, uint32_t rva) {
  const uint8_t* actor = base - off;
  val(who, kind), val(who, idOf(actor)), val(who, rva);
  switch (classIndex(rva)) {
    case 0: return c.hasShotComp ? c.shot : nullptr;
    case 1: return c.hasWeaponComp ? c.weaponComp : nullptr;
    default: return c.hasTunerComp ? c.tuner : nullptr;
  }
}
const uint8_t* aLookup(int who, const void* handle) {
  val(who, kLookup), val(who, ld<uint32_t>(static_cast<const uint8_t*>(handle)));
  return c.hasMotion ? c.motion : nullptr;
}
const Vec3* aMotionVelocity(int who, const void* comp) {
  val(who, kMotionVelocity), val(who, idOf(comp));
  return reinterpret_cast<const Vec3*>(c.velocity);
}
uint8_t aMacro(int who, const void* comp) {
  val(who, kMacro), val(who, idOf(comp));
  return uint8_t(c.event[0x4c0]);  // any fixed byte of the test state: the same on both sides
}
bool aPlayer(int who, const void* actor) {
  val(who, kPlayer), val(who, idOf(actor));
  return c.player;
}
float aTuner(int who, const void* tuner, const void* target, float amount, uint32_t isDamage) {
  val(who, kTuner), val(who, idOf(tuner)), val(who, idOf(target)), val(who, std::bit_cast<uint32_t>(amount)), val(who, isDamage);
  return c.tunerOut[isDamage ? 0 : (std::bit_cast<uint32_t>(amount) & 1) + 1];
}
DamageEvent* aQueueJoint(int who, const void* handle, const void* dir, const void* pos, const void* normal, int32_t joint) {
  val(who, kQueueJoint), val(who, ld<uint32_t>(static_cast<const uint8_t*>(handle)));
  vec(who, dir), vec(who, pos), vec(who, normal);
  val(who, joint);
  return reinterpret_cast<DamageEvent*>(c.event);
}
DamageEvent* aQueuePos(int who, const void* handle, const void* dir, const void* pos, const void* normal) {
  val(who, kQueuePos), val(who, ld<uint32_t>(static_cast<const uint8_t*>(handle)));
  vec(who, dir), vec(who, pos), vec(who, normal);
  return reinterpret_cast<DamageEvent*>(c.event);
}
DamageEvent* aQueueBare(int who, const void* handle) {
  val(who, kQueueBare), val(who, ld<uint32_t>(static_cast<const uint8_t*>(handle)));
  return reinterpret_cast<DamageEvent*>(c.event);
}
void* aWeakspot(int who, const void* event, const void* handle, uint32_t hash) {
  val(who, kWeakspot), val(who, idOf(event)), val(who, ld<uint32_t>(static_cast<const uint8_t*>(handle))), val(who, hash);
  return c.hasWeakspot ? c.weakspot : nullptr;
}
const uint8_t* aJointRecord(int who, const void* skel, int32_t joint) {
  val(who, kJointRecord), val(who, idOf(skel)), val(who, joint);
  return c.hasRecord ? c.jointRec : nullptr;
}
bool aWeakspotHit(int who, const void* weakspot, const void* pos, uint32_t joint) {
  val(who, kWeakspotHit), val(who, idOf(weakspot));
  vec(who, pos);
  val(who, joint);
  return c.weakspotAnswer;
}
void aPost(int who, const void* a, const void* shot, const void* target, const void* pos, float damage, float status) {
  val(who, kPost), val(who, idOf(a)), val(who, idOf(shot)), val(who, idOf(target));
  vec(who, pos);
  val(who, std::bit_cast<uint32_t>(damage)), val(who, std::bit_cast<uint32_t>(status));
}
uint32_t aNewStatus(int who, void* event) {
  val(who, kNewStatus), val(who, idOf(event));
  markBoth(static_cast<uint8_t*>(event), 22);  // the real call marks the array field
  return c.nextEntry++;
}
uint8_t* aStatusEntry(int who, void* event, uint32_t index) {
  val(who, kStatusEntry), val(who, idOf(event)), val(who, index);
  return c.entries[index & 7];
}
const uint8_t* aTemplateAt(int who, const void* list, uint32_t index) {
  val(who, kTemplateAt), val(who, list == c.action + 0xa8), val(who, index);
  return c.tmpl[index & 7];
}
const void* aTemplateData(int who, const uint8_t* entryPlus30) {
  val(who, kTemplateData), val(who, idOf(entryPlus30 - 0x30));
  return entryPlus30;
}
void aSetTemplate(int who, void* event, uint32_t hash, const void* data, uint32_t size) {
  val(who, kSetTemplate), val(who, idOf(event)), val(who, hash), val(who, size);
  raw(who, data, size < 16 ? size : 16);
  markBoth(static_cast<uint8_t*>(event), 30);
}

// ---- the original's stubs
MSABI uint8_t* s_findField(void* table, uint32_t hash) {
  if (table != c.schema + 0x10) std::abort();
  return const_cast<uint8_t*>(aFindField(1, hash));
}
MSABI bool s_readField(void* msg, int slot, void* out, uint32_t size) {
  if (msg != c.msg) std::abort();
  return aReadField(1, uint32_t(slot), out, size);
}
MSABI void* s_resolveEntity(void* handle) { return const_cast<uint8_t*>(aResolveEntity(1, handle)); }
MSABI void* s_resolve32(void* handle) { return const_cast<uint8_t*>(aResolve32(1, handle)); }
MSABI void* s_findTable(void* actorPlus80, const void* cls) { return aFind(1, kFindTable, static_cast<uint8_t*>(actorPlus80), 0x80, uint32_t(static_cast<const uint8_t*>(cls) - c.exeBase)); }
MSABI void* s_findList(void* actorPlus58, const void* cls) { return aFind(1, kFindList, static_cast<uint8_t*>(actorPlus58), 0x58, uint32_t(static_cast<const uint8_t*>(cls) - c.exeBase)); }
MSABI void* s_lookup(void* handle) { return const_cast<uint8_t*>(aLookup(1, handle)); }
MSABI void* s_motionVelocity(void* comp, void*) { return const_cast<Vec3*>(aMotionVelocity(1, comp)); }
MSABI uint8_t s_macro(void* comp) { return aMacro(1, comp); }
MSABI bool s_player(void* actor) { return aPlayer(1, actor); }
MSABI float s_tuner(void* tuner, void* target, float amount, uint8_t isDamage) { return aTuner(1, tuner, target, amount, isDamage); }
MSABI void* s_queueJoint(const void* queue, void* handle, void* dir, void* pos, void* normal, int32_t joint) {
  if (queue != c.exeBase + 0xa053210) std::abort();
  return aQueueJoint(1, handle, dir, pos, normal, joint);
}
MSABI void* s_queuePos(const void* queue, void* handle, void* dir, void* pos, void* normal) {
  if (queue != c.exeBase + 0xa053210) std::abort();
  return aQueuePos(1, handle, dir, pos, normal);
}
MSABI void* s_queueBare(const void* queue, void* handle) {
  if (queue != c.exeBase + 0xa053210) std::abort();
  return aQueueBare(1, handle);
}
MSABI void* s_weakspot(void* event, void* handle, const void* cls, uint32_t hash, uint8_t one) {
  if (cls != c.exeBase + 0xc219d70 || one != 1) std::abort();
  return aWeakspot(1, event, handle, hash);
}
MSABI void* s_jointRecord(void* skel, int32_t joint) { return const_cast<uint8_t*>(aJointRecord(1, skel, joint)); }
MSABI bool s_weakspotHit(void* weakspot, void* pos, uint32_t joint) { return aWeakspotHit(1, weakspot, pos, joint); }
MSABI void s_post(void* a, void* shot, void* target, void* pos, float damage, float status) { aPost(1, a, shot, target, pos, damage, status); }
MSABI uint32_t s_newStatus(void* event) { return aNewStatus(1, event); }
MSABI void* s_statusEntry(void* event, uint32_t index) { return aStatusEntry(1, event, index); }
MSABI void* s_templateAt(void* list, uint32_t index) { return const_cast<uint8_t*>(aTemplateAt(1, list, index)); }
MSABI void* s_templateData(void* entryPlus30) { return const_cast<void*>(aTemplateData(1, static_cast<uint8_t*>(entryPlus30))); }
MSABI void s_setTemplate(void* event, uint32_t hash, void* data, uint32_t size) { aSetTemplate(1, event, hash, data, size); }
MSABI void s_build(void* a, void* shot, void* target, void* pos, void* normal, void* dir, int32_t joint, float falloff, uint8_t flag) {
  val(1, kBuild), val(1, idOf(a)), val(1, idOf(shot)), val(1, idOf(target));
  vec(1, pos), vec(1, normal), vec(1, dir);
  val(1, joint), val(1, std::bit_cast<uint32_t>(falloff)), val(1, uint32_t(flag));
}

// ---- the port's environments: the same answers
template <class B> struct Shared : B {
  const uint8_t* FindField(uint32_t hash) override { return aFindField(0, hash); }
  bool ReadField(uint8_t slot, void* out, uint32_t size) override { return aReadField(0, slot, out, size); }
  const uint8_t* ResolveEntity(const uint64_t* handle) override { return aResolveEntity(0, handle); }
  void* FindComponentTable(const uint8_t* a, uint32_t cls) override { return aFind(0, kFindTable, a, 0x80, cls); }
  void* FindComponentList(const uint8_t* a, uint32_t cls) override { return aFind(0, kFindList, a, 0x58, cls); }
  bool ComponentFlag(void*, uint8_t) override { std::abort(); }
  const uint8_t* ResolveActor32(const uint32_t* handle) override { return aResolve32(0, handle); }
};
struct ApplyPort final : Shared<ApplyEnv> {
  void Build(DamageAction& a, HitShot& shot, const uint8_t* target, const Vec3* pos, const Vec3* normal, const Vec3* dir, int32_t joint, float falloff, bool scaled) override {
    val(0, kBuild), val(0, idOf(&a)), val(0, idOf(&shot)), val(0, idOf(target));
    vec(0, pos), vec(0, normal), vec(0, dir);
    val(0, joint), val(0, std::bit_cast<uint32_t>(falloff)), val(0, uint32_t(scaled));
  }
};
struct EventOnly final : EventEnv {
  uint32_t NewStatus(DamageEvent& e) override { return aNewStatus(0, &e); }
  uint8_t* StatusEntry(DamageEvent& e, uint32_t index) override { return aStatusEntry(0, &e, index); }
  const uint8_t* TemplateAt(const DamageAction& a, uint32_t index) override { return aTemplateAt(0, a.templates, index); }
  const void* TemplateData(const uint8_t* entry) override { return aTemplateData(0, entry); }
  void SetTemplate(DamageEvent& e, uint32_t hash, const void* data, uint32_t size) override { aSetTemplate(0, &e, hash, data, size); }
};
struct BuildPort final : Shared<BuildEnv> {
  uint32_t NewStatus(DamageEvent& e) override { return aNewStatus(0, &e); }
  uint8_t* StatusEntry(DamageEvent& e, uint32_t index) override { return aStatusEntry(0, &e, index); }
  const uint8_t* TemplateAt(const DamageAction& a, uint32_t index) override { return aTemplateAt(0, a.templates, index); }
  const void* TemplateData(const uint8_t* entry) override { return aTemplateData(0, entry); }
  void SetTemplate(DamageEvent& e, uint32_t hash, const void* data, uint32_t size) override { aSetTemplate(0, &e, hash, data, size); }
  const uint8_t* LookupComponent(const uint32_t* handle) override { return aLookup(0, handle); }
  const Vec3* ComponentVelocity(const uint8_t* comp) override { return aMotionVelocity(0, comp); }
  uint8_t WeaponMacroType(const uint8_t* weapon) override { return aMacro(0, weapon); }
  bool DamagerIsPlayer(const uint8_t* damager) override { return aPlayer(0, damager); }
  float TunerModify(void* tuner, const uint8_t* target, float amount, bool isDamage) override { return aTuner(0, tuner, target, amount, isDamage); }
  DamageEvent* QueueWithJoint(uint32_t target, const Vec3* dir, const Vec3* pos, const Vec3* normal, int32_t joint) override { return aQueueJoint(0, &target, dir, pos, normal, joint); }
  DamageEvent* QueueWithPosition(uint32_t target, const Vec3* dir, const Vec3* pos, const Vec3* normal) override { return aQueuePos(0, &target, dir, pos, normal); }
  DamageEvent* QueueBare(uint32_t target) override { return aQueueBare(0, &target); }
  void* FindWeakspot(DamageEvent& e, uint32_t target, uint32_t hash) override { return aWeakspot(0, &e, &target, hash); }
  const uint8_t* JointRecord(const uint8_t* skel, int32_t joint) override { return aJointRecord(0, skel, joint); }
  bool WeakspotHit(void* weakspot, const Vec3* pos, uint32_t joint) override { return aWeakspotHit(0, weakspot, pos, joint); }
  void Post(DamageAction& a, HitShot& shot, const uint8_t* target, const Vec3* pos, float damage, float status) override { aPost(0, &a, &shot, target, pos, damage, status); }
};

alignas(16) uint8_t teb[0x2000], tls[0x200];
void* tlsvec[4];
// The thread block the exe's thread-safe statics read (gs:[0x58] -> TLS +0x160): an init epoch above every static's (the "head" hash is initialised once).
void threadSetup() {
  const uint64_t self = reinterpret_cast<uint64_t>(teb);
  std::memcpy(teb + 0x30, &self, 8);
  put<int32_t>(tls + 0x160, 0x7fffffff);
  for (auto& v : tlsvec) v = tls;
  void* tv = tlsvec;
  std::memcpy(teb + 0x58, &tv, 8);
  if (syscall(SYS_arch_prctl, ARCH_SET_GS, self) != 0) std::abort();
}

struct State {
  uint8_t shot[sizeof c.shot], action[sizeof c.action], event[sizeof c.event], entries[sizeof c.entries];
};
void save(State& st) {
  std::memcpy(st.shot, c.shot, sizeof st.shot), std::memcpy(st.action, c.action, sizeof st.action);
  std::memcpy(st.event, c.event, sizeof st.event), std::memcpy(st.entries, c.entries, sizeof st.entries);
}
void load(const State& st) {
  std::memcpy(c.shot, st.shot, sizeof st.shot), std::memcpy(c.action, st.action, sizeof st.action);
  std::memcpy(c.event, st.event, sizeof st.event), std::memcpy(c.entries, st.entries, sizeof st.entries);
  c.nextEntry = 0;
}
}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
  ts::Checker k{"shot_damage_oracle"};
  Rng r(91);
  c.exeBase = &o.exe.ref<uint8_t>(0);
  threadSetup();
  // The crc of "head" the exe computes into its static: the constant of the port.
  {
    static const char head[] = "head";
    auto crc = o.fn<MSABI uint32_t (*)(const char*, uint32_t)>(0x307b620);
    const uint32_t h = crc(head, 0xedb88320u);
    if (h != kHeadHash) {
      std::fprintf(stderr, "crc of \"head\" is %08x, the port has %08x\n", h, kHeadHash);
      return 1;
    }
    o.exe.ref<uint32_t>(0xc245f28) = kHeadHash;
    o.exe.ref<uint32_t>(0xc245f2c) = 0;
    o.exe.ref<uint32_t>(0xc349cf0) = 0;
  }
  const float identity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
  std::memcpy(&o.exe.ref<uint8_t>(0xa019980), identity, sizeof identity);
  const std::pair<uint32_t, const void*> patches[] = {
      {0x3093b20, (const void*)&s_findField},   {0x35051c0, (const void*)&s_readField},  {0x34d2d20, (const void*)&s_resolveEntity}, {0x28a8970, (const void*)&s_resolve32},
      {0x29bd860, (const void*)&s_findTable},   {0x29bea20, (const void*)&s_findList},   {0x29bd7b0, (const void*)&s_lookup},        {0x28a5b60, (const void*)&s_player},
      {0x34098f0, (const void*)&s_queueJoint},  {0x3409830, (const void*)&s_queuePos},   {0x34097e0, (const void*)&s_queueBare},     {0x342b650, (const void*)&s_weakspot},
      {0x2afca60, (const void*)&s_jointRecord}, {0x39ed4b0, (const void*)&s_newStatus},  {0x39eef80, (const void*)&s_statusEntry},   {0x39eef20, (const void*)&s_templateAt},
      {0x3098730, (const void*)&s_templateData}, {0x3425e70, (const void*)&s_setTemplate}};
  for (auto [a, fn] : patches) o.exe.patch_jump(a, fn);
  // Oracle::get stubs 0x29ba730 (the actor handle, zeroed) for the swing tests; this test wants the real one: the first 12 bytes it overwrote, from the exe.
  static const uint8_t actorHandle[12] = {0x48, 0x8b, 0x41, 0x10, 0x0f, 0xb7, 0x48, 0x08, 0x8b, 0x40, 0x0c, 0x81};
  std::memcpy(o.exe.at(0x29ba730), actorHandle, sizeof actorHandle);
  auto o_vf2 = o.fn<MSABI void (*)(void*, void*, void*)>(0x364a600);
  auto o_vf1 = o.fn<MSABI void (*)(void*, void*, void*, void*, void*, void*, int32_t, float, uint8_t)>(0x364aa20);
  auto o_build = o.fn<MSABI void (*)(void*, void*, float, float)>(0x364b440);
  auto o_status = o.fn<MSABI void (*)(void*, float, uint32_t, float, float)>(0x3426110);
  static ApplyPort applyPort;
  static BuildPort buildPort;
  static EventOnly eventPort;

  put<void*>(c.msg, c.schema);
  put<void*>(c.shot, nullptr);
  put<void*>(c.actionVt + 0x8, (void*)&s_build);
  put<void*>(c.actionVt + 0x18, (void*)&s_post);
  put<void*>(c.tuner, c.tunerVt);
  put<void*>(c.tunerVt + 0x50, (void*)&s_tuner);
  put<void*>(c.weakspot, c.weakspotVt);
  put<void*>(c.weakspotVt + 0x88, (void*)&s_weakspotHit);
  put<void*>(c.weaponComp, c.weaponVt);
  put<void*>(c.weaponVt + 0x78, (void*)&s_macro);
  put<void*>(c.motion, c.motionVt);
  put<void*>(c.motionVt + 0x78, (void*)&s_motionVelocity);
  put<void*>(c.target, c.targetObj);
  put<void*>(c.shotActor, c.shotObj);
  long paths[10] = {};
  for (int i = 0; i < n; ++i) {
    for (auto& l : c.log) l.clear();
    // memory
    fillRandom(r, c.shot, sizeof c.shot);
    fillRandom(r, c.action, sizeof c.action);
    fillRandom(r, c.event, sizeof c.event);
    fillRandom(r, c.entries[0], sizeof c.entries);
    fillRandom(r, c.tmpl[0], sizeof c.tmpl);
    fillRandom(r, c.tmplData[0], sizeof c.tmplData);
    fillRandom(r, c.shotObj, sizeof c.shotObj);
    fillRandom(r, c.targetObj, sizeof c.targetObj);
    fillRandom(r, c.weaponComp + 0x500, 0x100);
    fillRandom(r, c.jointRec, sizeof c.jointRec);
    for (auto& v : c.fieldVal) fillRandom(r, v, sizeof v);
    for (uint8_t* actor : {c.target, c.weaponActor, c.owner, c.other, c.shotActor}) {
      put<uint16_t>(actor + 8, uint16_t(r.next()));
      put<uint32_t>(actor + 0xc, uint32_t(r.next()));
      put<uint16_t>(actor + 0x88, r.chance(50) ? 0 : uint16_t(1 + r.next() % 3));
    }
    // wire up
    put<void*>(c.shot + 0x10, c.shotActor);
    put<void*>(c.shot + 0x170, c.action);
    put<uint32_t>(c.shot + 0x50, kHandleMotion);
    put<uint32_t>(c.shot + 0x60, kHandleOwner);
    put<uint32_t>(c.shot + 0x6c, kHandleWeapon);
    put<void*>(c.action, c.actionVt);
    put<void*>(c.shotActor, r.chance(88) ? c.shotObj : nullptr);
    put<void*>(c.target, r.chance(90) ? c.targetObj : nullptr);
    c.targetObj[0x5f] = r.chance(85) ? 0 : uint8_t(r.next());
    put<void*>(c.targetObj + 0x80, r.chance(80) ? c.skeleton : nullptr);
    for (uint32_t off : {0x20u, 0x24u, 0x28u, 0x30u, 0x34u, 0x38u, 0x78u}) put<float>(c.shotObj + off, r.chance(30) ? pick(r) : r.uni(-60.0f, 60.0f));
    if (r.chance(15))  // a small velocity: the direction falls back to the shot's own
      for (uint32_t off : {0x20u, 0x24u, 0x28u}) put<float>(c.shotObj + off, r.uni(-0.02f, 0.02f));
    for (float& v : c.velocity) v = r.chance(25) ? pick(r) : r.uni(-80.0f, 80.0f);
    for (float* buf : {c.posBuf, c.normalBuf, c.dirBuf})
      for (int j = 0; j < 3; ++j) buf[j] = r.chance(15) ? pick(r) : r.uni(-50.0f, 50.0f);
    auto* act = reinterpret_cast<DamageAction*>(c.action);
    act->templateCount = r.chance(45) ? 0 : uint32_t(1 + r.next() % 5);
    act->tierCount = r.chance(15) ? 0 : uint32_t(1 + r.next() % 3);
    for (auto& t : act->tiers) t.distance = r.chance(30) ? pick(r) : r.uni(0.0f, 100.0f);
    for (uint32_t off : {0x10u, 0x20u, 0x24u, 0x28u, 0x2cu, 0x30u, 0x34u, 0x38u, 0x40u, 0x44u, 0x48u, 0xe8u}) put<float>(c.action + off, r.chance(55) ? pick(r) : r.uni(0.0f, 10.0f));
    if (r.chance(30))
      for (uint32_t off : {0x10u, 0x20u, 0x24u}) put<float>(c.action + off, r.chance(50) ? 0.0f : r.chance(70) ? bits(0x38d1b717) : r.uni(0.0f, 1e-4f));
    put<uint32_t>(c.action + 0x14, r.chance(80) ? 22 : uint32_t(r.next()));
    put<uint32_t>(c.action + 0x18, r.chance(40) ? 0x15 : r.chance(30) ? 0xffffffffu : r.chance(30) ? 0u : uint32_t(r.next()));
    put<uint32_t>(c.action + 0x1c, r.chance(50) ? 1 : uint32_t(r.next() % 11));
    put<uint32_t>(c.action + 0x0c, r.chance(50) ? uint32_t(r.next() % 4) : uint32_t(r.next()));
    put<uint32_t>(c.action + 0x08, r.chance(60) ? uint32_t(r.next() & 0x80) : uint32_t(r.next()));
    put<uint32_t>(c.action + 0x5c, r.chance(50) ? 0 : uint32_t(r.next()));
    put<uint32_t>(c.action + 0x58, r.chance(50) ? 0 : uint32_t(r.next()));
    put<uint32_t>(c.shot + 0x10c, r.chance(40) ? 0 : uint32_t(r.next()));
    put<uint32_t>(c.shot + 0x68, r.chance(40) ? 0 : uint32_t(r.next()));
    put<uint32_t>(c.action + 0x50, r.chance(30) ? kHandleOwner : uint32_t(r.next() % 8 + 0x1000));
    // the destination fields the event compares against (equal values skip the write)
    if (r.chance(35)) put<uint32_t>(c.event + 0x168, ld<uint32_t>(c.action + 0x0c));
    if (r.chance(35)) put<uint32_t>(c.event + 0x150, ld<uint32_t>(c.action + 0x1c));
    if (r.chance(35)) put<float>(c.event + 0x154, ld<float>(c.action + 0x20));
    if (r.chance(35)) put<uint32_t>(c.event + 0x160, ld<uint32_t>(c.action + 0x08));
    if (r.chance(35)) put<float>(c.event + 0x1c0, ld<float>(c.action + 0x40));
    if (r.chance(35)) put<float>(c.event + 0x1c4, ld<float>(c.action + 0x54));
    if (r.chance(50)) put<uint32_t>(c.event + 0x13c, r.chance(40) ? 0xffffffffu : r.chance(40) ? 0u : uint32_t(r.next()));
    // messages and answers
    c.readOk = r.chance(90);
    for (int j = 0; j < kNumHashes; ++j) {
      c.present[j] = r.chance(85);
      c.slotByte[j] = uint8_t(r.chance(80) ? 2 + j : r.next() % 40);
    }
    const float dist = r.chance(40) ? pick(r) : r.uni(0.0f, 120.0f);
    for (int j = 0; j < 32; ++j) put<float>(c.fieldVal[j], dist);
    for (int j = 0; j < kNumHashes; ++j) {
      if (c.slotByte[j] >= 32) continue;
      uint8_t* f = c.fieldVal[c.slotByte[j]];
      switch (j) {
        case 0: case 1: put<float>(f, r.chance(30) ? pick(r) : j == 1 ? r.uni(0.0f, 1.5f) : dist); break;
        case 2: f[0] = uint8_t(r.chance(50) ? 1 : r.next()); break;
        case 3: case 4: case 8:
          for (int q = 0; q < 3; ++q) put<float>(f + 4 * q, r.chance(20) ? pick(r) : r.uni(-1.0f, 1.0f) * (r.chance(30) ? 0.005f : 1.0f));
          break;
        case 5: put<uint64_t>(f, r.next()); break;
        case 6: put<uint32_t>(f, kHandleTarget32); break;
        case 7: put<int32_t>(f, r.chance(20) ? -1 : r.chance(8) ? -2 : int32_t(r.next() % 70)); break;
      }
    }
    c.hasTarget = r.chance(80), c.hasTarget32 = r.chance(70), c.hasOwner = r.chance(85), c.hasWeaponActor = r.chance(85), c.hasOther = r.chance(60);
    c.hasMotion = r.chance(80), c.hasWeaponComp = r.chance(85), c.hasShotComp = r.chance(90), c.hasTunerComp = r.chance(75), c.hasWeakspot = r.chance(60);
    c.hasRecord = r.chance(80), c.weakspotAnswer = r.chance(50), c.player = r.chance(75);
    for (float& t : c.tunerOut) t = r.chance(50) ? pick(r) : r.chance(30) ? 0.0f : r.uni(0.0f, 20.0f);
    uint8_t* pos = r.chance(88) ? reinterpret_cast<uint8_t*>(c.posBuf) : nullptr;
    uint8_t* normal = r.chance(90) ? reinterpret_cast<uint8_t*>(c.normalBuf) : nullptr;
    uint8_t* dir = r.chance(90) ? reinterpret_cast<uint8_t*>(c.dirBuf) : nullptr;
    const uint8_t* target = r.chance(85) ? c.target : nullptr;
    const int32_t joint = r.chance(20) ? -1 : r.chance(8) ? -2 - int32_t(r.next() % 3) : r.chance(3) ? INT32_MIN : int32_t(r.next() % 70);
    const float falloff = r.chance(30) ? pick(r) : r.uni(0.0f, 1.5f);
    const bool scaled = r.chance(50);
    const float damage = r.chance(30) ? pick(r) : r.uni(0.0f, 50.0f), status = r.chance(30) ? pick(r) : r.uni(0.0f, 50.0f);
    const float duration = r.chance(30) ? pick(r) : r.uni(0.0f, 5.0f), count = r.chance(30) ? pick(r) : r.uni(-1.0f, 5.0f);
    const int32_t statusType = r.chance(40) ? 0x15 : r.chance(30) ? -1 : r.chance(30) ? 0 : int32_t(r.next());
    c.event[0x4c0] = uint8_t(r.next());
    const auto has = [&](Call kind) {
      for (size_t q = 0; q + 4 <= c.log[1].size(); ++q)
        if (ld<uint32_t>(&c.log[1][q]) == kind) return true;
      return false;
    };
    State pristine, afterOriginal;
    const auto compare = [&](const char* what, bool entries) {
      State got;
      save(got);
      k.eq_bytes(c.log[0], c.log[1], what, i);
      k.eq_bytes(got.shot, afterOriginal.shot, what, i);
      k.eq_bytes(got.action, afterOriginal.action, what, i);
      k.eq_bytes(got.event, afterOriginal.event, what, i);
      if (entries) k.eq_bytes(got.entries, afterOriginal.entries, what, i);
    };
    const auto run = [&](const char* what, auto&& original, auto&& port) {
      load(pristine);
      for (auto& l : c.log) l.clear();
      original();
      save(afterOriginal);
      load(pristine);
      port();
      compare(what, true);
    };
    save(pristine);
    // 0x3426110 on its own
    run("0x3426110 (calls, event, entries)", [&] { o_status(c.event, status, uint32_t(statusType), duration, count); },
        [&] { AddStatusEntry(*reinterpret_cast<DamageEvent*>(c.event), statusType, status, duration, count, eventPort); });
    paths[0] += has(kNewStatus);
    // 0x364b440 on its own
    run("0x364b440 (calls, action, event, entries)", [&] { o_build(c.action, c.event, damage, status); },
        [&] { BuildEvent(*act, *reinterpret_cast<DamageEvent*>(c.event), damage, status, eventPort); });
    paths[1] += has(kSetTemplate);
    // vf2
    run("0x364a600 (calls, action)", [&] { o_vf2(c.action, c.shot, c.msg); }, [&] { ShotActionApply(*act, *reinterpret_cast<HitShot*>(c.shot), applyPort); });
    paths[2] += has(kBuild);
    // vf1
    run("0x364aa20 (calls, action, event, entries)",
        [&] { o_vf1(c.action, c.shot, const_cast<uint8_t*>(target), pos, normal, dir, joint, falloff, scaled); },
        [&] {
          ShotActionBuild(*act, *reinterpret_cast<HitShot*>(c.shot), target, reinterpret_cast<const Vec3*>(pos), reinterpret_cast<const Vec3*>(normal),
                          reinterpret_cast<const Vec3*>(dir), joint, falloff, scaled, buildPort);
        });
    paths[3] += has(kQueueJoint) || has(kQueuePos) || has(kQueueBare);
    paths[4] += has(kWeakspotHit);
    paths[5] += has(kPost);
    paths[6] += has(kTuner);
    paths[7] += has(kSetTemplate);
    paths[8] += has(kLookup);
  }
  std::fprintf(stderr, "%d cases (status entries %ld; vf2 built %ld; vf1: queued events %ld, weak spot tests %ld, post calls %ld, tuner calls %ld, template writes %ld, motion lookups %ld)\n", n, paths[0],
               paths[2], paths[3], paths[4], paths[5], paths[6], paths[7], paths[8]);
  return k.report();
}
