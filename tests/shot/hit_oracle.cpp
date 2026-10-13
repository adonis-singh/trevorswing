// Oracle tests of ShotWebShooter vf48 0x1692700 (the hit) and of vf27 0x1691d40 (the message dispatcher, with BasicBullet::vf27 0x36076c0 real) (port/shot/shot_hit.cpp, msm2/shot_hit.h) on random shots, damage actions, messages, actors, components
// and callee answers. The original runs from Spider-Man2.exe with the damage tier pick 0x364b010, the handle init 0x34d2b30, the owner copy 0x3610530 and the
// shot handle 0x29ba730 real; the message reads (0x3093b20, 0x35051c0), the entity and component lookups (0x34d2d20, 0x29bd860, 0x29bea20, 0x28a8970, 0x29bd7b0),
// the component calls (0x6e82d0, 0x2afca60, 0x36a8880, 0x36a8730, 0x1069280, 0x33832e0, 0x3383690, 0x329f0b0, 0x159f8a0), the damage template write 0x3607a30,
// the shot position 0x29ba760 and the vtable calls (the weapon's +0x210, the actions' +0x10) are logging stubs. Compares the call logs (arguments by bits) and the
// bytes the original writes (shot, actions, the webbed-tracker component). For vf27 the kick / alert calls (0x62a030, 0x28a42c0, 0x2c0cbb0, 0x2a3eea0) and the shot's
// vtable (+0x78, +0xe8, +0x180) and SimpleShot::vf27 0x36152c0 are logging stubs too, and the kick component and the alert event are compared. Needs the game files.
// Usage: shot_hit_oracle <recordings> <test set> [cases]
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/shot_hit.h"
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
// Floats on the gates (1e-4, 0.65, 0), zeros, infinities, NaNs with different payloads, ordinary values.
float pick(Rng& r) {
  static const uint32_t k[] = {0x0,        0x80000000, 0x38d1b717, 0x38d1b716, 0x38d1b718, 0xb8d1b717, 0x3f266666, 0x3f266665, 0x3f266667, 0x3f800000,
                               0xbf800000, 0x7f800000, 0xff800000, 0x7fc00000, 0x7fc00001, 0xffc00002, 0x7f800001, 0x7f7fffff, 0x00000001};
  switch (r.next() % 6) {
    case 0: return bits(k[r.next() % (sizeof k / sizeof *k)]);
    case 1: return r.uni(-1e-3f, 1e-3f);
    case 2: return r.uni(0.0f, 2.0f);
    default: return r.uni(-100.0f, 100.0f);
  }
}

enum Call : uint32_t {
  kFindField = 1, kReadField, kResolveEntity, kFindTable, kFindList, kComponentFlag, kJointRecord, kZoneIndex, kZone, kTemplate, kResolve32, kShotLookup,
  kWeaponKind, kBlackboardGet, kBlackboardSet, kPassive, kWeaponType, kPosition, kRegisterHit, kApply,
  kNotify, kAddComponent, kImpulse, kPostEvent, kHit48, kLanded, kDestroy, kSimple
};
// Class RVAs by index (the test's component table) and the objects of one case.
constexpr uint32_t kClasses[] = {kClsInvestigateStimulus, kClsVenomBossBot, kClsTargetData, kClsHeroLocal, kClsWebbedTracker, kClsCooldown, kClsAwareness, kClsBot, kClsWebShooterSplashZonePerk,
                              kClsBreakable, kClsKickable};
constexpr int kNumClasses = sizeof kClasses / sizeof *kClasses;
constexpr uint32_t kHashes[] = {kFieldDistance, kFieldTarget, kFieldJointIndex, kFieldHitNormal, kFieldHitVelocity, kFieldHitPosition};
constexpr int kNumHashes = sizeof kHashes / sizeof *kHashes;

struct Ctx {
  std::vector<uint8_t> log[2];
  alignas(16) uint8_t shot[0x200] = {}, action[0xf0] = {}, action2[0xf0] = {};
  alignas(16) uint8_t shotActor[0x100] = {}, shotBody[0x100] = {}, target[0x100] = {}, targetObj[0x100] = {}, skeleton[0x40] = {}, jointRec[0x40] = {};
  alignas(16) uint8_t owner[0x100] = {}, weapon[0x600] = {}, weaponVt[0x300] = {}, actionVt[0x40] = {}, schema[0x40] = {}, msg[0x40] = {}, zone[0x100] = {};
  alignas(16) uint8_t comps[kNumClasses][0x500] = {}, hand[0x100] = {}, state[0x40] = {};
  uint8_t slotByte[kNumHashes];
  bool present[kNumHashes], readOk;
  uint8_t fieldVal[32][16];
  alignas(16) uint8_t shotVt[0x200] = {}, kick[0x80] = {}, event[0x200] = {};
  bool hasTarget, hasOwner, hasWeapon, hasComp[2][kNumClasses], hasSkeleton, hasJointRec, hasZone;  // [0] target actor, [1] owner actor
  bool flagAnswer, passiveAnswer;
  uint8_t zoneIndex;
  uint32_t weaponKind, weaponTypeAnswer, stateKind;
  float blackboardValue;
  Vec3 position;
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

// Which object a pointer (+ an offset) names: the target actor, the owner actor, a component class, the shot, the actions, the weapon.
uint32_t idOf(const void* p) {
  const auto* q = static_cast<const uint8_t*>(p);
  if (q == c.target) return 1;
  if (q == c.owner) return 2;
  for (int i = 0; i < kNumClasses; ++i)
    if (q == c.comps[i]) return 0x100 + i;
  if (q == c.weapon) return 3;
  if (q == c.shot) return 4;
  if (q == c.action) return 5;
  if (q == c.action2) return 6;
  if (q == c.shotActor) return 7;
  if (q == c.state) return 8;
  if (q == c.skeleton) return 9;
  if (q == c.zone) return 10;
  if (q == c.jointRec) return 11;
  return 0xdead;
}
int classIndex(uint32_t rva) {
  for (int i = 0; i < kNumClasses; ++i)
    if (kClasses[i] == rva) return i;
  std::abort();
}
// The answers, shared by both sides.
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
void* aFind(int who, Call kind, const uint8_t* base, uint32_t off, uint32_t rva) {
  const uint8_t* actor = base - off;
  const int a = actor == c.target ? 0 : actor == c.owner ? 1 : -1;
  if (a < 0) std::abort();
  val(who, kind), val(who, uint32_t(a)), val(who, rva);
  const int i = classIndex(rva);
  return c.hasComp[a][i] ? c.comps[i] : nullptr;
}
bool aComponentFlag(int who, void* comp, uint32_t arg) {
  val(who, kComponentFlag), val(who, idOf(comp)), val(who, arg);
  return c.flagAnswer;
}
const uint8_t* aJointRecord(int who, const void* skel, int32_t joint) {
  val(who, kJointRecord), val(who, idOf(skel)), val(who, joint);
  return c.hasJointRec ? c.jointRec : nullptr;
}
uint8_t aZoneIndex(int who, void* comp, uint32_t id) {
  val(who, kZoneIndex), val(who, idOf(comp)), val(who, id);
  return c.zoneIndex;
}
const uint8_t* aZone(int who, void* comp, uint8_t idx, bool check) {
  val(who, kZone), val(who, idOf(comp)), val(who, idx), val(who, check);
  return c.hasZone ? c.zone : nullptr;
}
bool headshots;  // the original wrote the headshot template field this case
void aTemplate(int who, void* shot, uint32_t hash, const void* data, uint32_t size) {
  if (who == 1 && hash == kTemplateHeadshot) headshots = true;
  val(who, kTemplate), val(who, idOf(shot)), val(who, hash), val(who, size);
  raw(who, data, size < 16 ? size : 16);
}
const uint8_t* aResolve32(int who, const void* handle) {
  val(who, kResolve32), val(who, ld<uint32_t>(static_cast<const uint8_t*>(handle)));
  return c.hasOwner ? c.owner : nullptr;
}
const uint8_t* aShotLookup(int who, const void* handle) {
  val(who, kShotLookup), val(who, ld<uint32_t>(static_cast<const uint8_t*>(handle)));
  return c.hasWeapon ? c.weapon : nullptr;
}
uint32_t aWeaponKind(int who, const void* state) {
  val(who, kWeaponKind), val(who, idOf(state));
  return c.stateKind;
}
float aBlackboardGet(int who, void* comp, uint32_t hash) {
  val(who, kBlackboardGet), val(who, idOf(comp)), val(who, hash);
  return c.blackboardValue;
}
void aBlackboardSet(int who, void* comp, const char* name, uint32_t hash, float v) {
  val(who, kBlackboardSet), val(who, idOf(comp));
  raw(who, name, std::strlen(name) + 1);
  val(who, hash), val(who, std::bit_cast<uint32_t>(v));
}
uint32_t aPassive(int who, void* comp) {
  val(who, kPassive), val(who, idOf(comp));
  return c.passiveAnswer ? 0 : 1;
}
uint32_t aWeaponType(int who, const void* weapon) {
  val(who, kWeaponType), val(who, idOf(weapon));
  return c.weaponTypeAnswer;
}
const Vec3* aPosition(int who, void* shot) {
  val(who, kPosition), val(who, idOf(shot));
  return &c.position;
}
void aRegisterHit(int who, void* comp, uint32_t target, uint32_t shot, const float* pos, const float* dir, uint16_t slot) {
  val(who, kRegisterHit), val(who, idOf(comp)), val(who, target), val(who, shot);
  raw(who, pos, 12), raw(who, dir, 12);
  val(who, slot);
}
void aApply(int who, void* action, void* shot, void* msg) {
  val(who, kApply), val(who, idOf(action)), val(who, idOf(shot)), val(who, msg == c.msg);
}

constexpr uint64_t kWorld = 0x7000000000ull;  // the value the exe's global 0x9f57530 holds in this test
void aNotify(int who, const void* target, const void* shooter) { val(who, kNotify), val(who, idOf(target)), val(who, idOf(shooter)); }
uint8_t* aAddComponent(int who, const void* actor, uint32_t cls, uint32_t zero) {
  val(who, kAddComponent), val(who, idOf(actor)), val(who, cls), val(who, zero);
  return c.kick;
}
void aImpulse(int who, uint32_t body, const float* pos, const float* impulse, float one, uint32_t zero) {
  val(who, kImpulse), val(who, body);
  raw(who, pos, 12), raw(who, impulse, 12);
  val(who, std::bit_cast<uint32_t>(one)), val(who, zero);
}
uint8_t* aPostEvent(int who, uint32_t hash, uint32_t sender, uint32_t r9, uint32_t s20, uint8_t s28, uint64_t s30, uint32_t s38, uint8_t s40, float s48, float s50, uint64_t s58,
                    uint64_t s60) {
  val(who, kPostEvent), val(who, hash), val(who, sender), val(who, r9), val(who, s20), val(who, s28), val(who, s30), val(who, s38), val(who, s40);
  val(who, std::bit_cast<uint32_t>(s48)), val(who, std::bit_cast<uint32_t>(s50)), val(who, s58), val(who, s60);
  return c.event;
}
void aShotCall(int who, Call kind, const void* shot, const void* msg) { val(who, kind), val(who, idOf(shot)), val(who, msg == c.msg); }
void aSimple(int who, const void* shot, uint32_t hash, const void* msg) {
  val(who, kSimple), val(who, idOf(shot)), val(who, hash), val(who, msg == c.msg);
}

// The original's stubs.
MSABI uint8_t* s_findField(void* table, uint32_t hash) {
  if (table != c.schema + 0x10) std::abort();
  return const_cast<uint8_t*>(aFindField(1, hash));
}
MSABI bool s_readField(void* msg, int slot, void* out, uint32_t size) {
  if (msg != c.msg) std::abort();
  return aReadField(1, uint32_t(slot), out, size);
}
MSABI void* s_resolveEntity(void* handle) { return const_cast<uint8_t*>(aResolveEntity(1, handle)); }
MSABI void* s_findTable(void* actorPlus80, const void* cls) { return aFind(1, kFindTable, static_cast<uint8_t*>(actorPlus80), 0x80, uint32_t(static_cast<const uint8_t*>(cls) - c.exeBase)); }
MSABI void* s_findList(void* actorPlus58, const void* cls) { return aFind(1, kFindList, static_cast<uint8_t*>(actorPlus58), 0x58, uint32_t(static_cast<const uint8_t*>(cls) - c.exeBase)); }
MSABI bool s_componentFlag(void* comp, uint8_t arg) { return aComponentFlag(1, comp, arg); }
MSABI void* s_jointRecord(void* skel, int32_t joint) { return const_cast<uint8_t*>(aJointRecord(1, skel, joint)); }
MSABI uint8_t s_zoneIndex(void* comp, uint32_t id) { return aZoneIndex(1, comp, id); }
MSABI void* s_zone(void* comp, uint8_t idx, uint8_t check) { return const_cast<uint8_t*>(aZone(1, comp, idx, check)); }
MSABI void s_template(void* shot, uint32_t hash, const void* data, uint32_t size) { aTemplate(1, shot, hash, data, size); }
MSABI void* s_resolve32(void* handle) { return const_cast<uint8_t*>(aResolve32(1, handle)); }
MSABI void* s_shotLookup(void* handle) { return const_cast<uint8_t*>(aShotLookup(1, handle)); }
MSABI uint32_t s_weaponKind(void* state) { return aWeaponKind(1, state); }
MSABI float s_blackboardGet(void* comp, uint32_t hash) { return aBlackboardGet(1, comp, hash); }
MSABI void s_blackboardSet(void* comp, const uint8_t* entry) {
  const char* name = ld<const char*>(entry);
  aBlackboardSet(1, comp, name, ld<uint32_t>(entry + 8), ld<float>(entry + 12));
}
MSABI uint32_t s_passive(void* comp) { return aPassive(1, comp); }
MSABI uint32_t s_weaponType(void* weapon) { return aWeaponType(1, weapon); }
MSABI void* s_position(void* shot) { return const_cast<Vec3*>(aPosition(1, shot)); }
MSABI void s_registerHit(void* comp, uint32_t target, uint32_t shot, const float* pos, const float* dir, uint16_t slot) { aRegisterHit(1, comp, target, shot, pos, dir, slot); }
MSABI void s_apply(void* action, void* shot, void* msg) { aApply(1, action, shot, msg); }

MSABI void s_notify(void* target, void* shooter) { aNotify(1, target, shooter); }
MSABI void* s_addComponent(void* actor, const void* cls, uint32_t zero) { return aAddComponent(1, actor, uint32_t(static_cast<const uint8_t*>(cls) - c.exeBase), zero); }
MSABI void s_impulse(uint64_t world, uint32_t body, const float* pos, const float* impulse, float one, uint32_t zero) {
  if (world != kWorld + 0x1ead8) std::abort();
  aImpulse(1, body, pos, impulse, one, zero);
}
MSABI void* s_postEvent(const void* bus, uint32_t hash, uint32_t sender, uint32_t r9, uint32_t s20, uint8_t s28, uint64_t s30, uint32_t s38, uint8_t s40, float s48, float s50,
                        uint64_t s58, uint64_t s60) {
  if (bus != c.exeBase + 0xbb51c20) std::abort();
  return aPostEvent(1, hash, sender, r9, s20, s28, s30, s38, s40, s48, s50, s58, s60);
}
MSABI void s_destroy(void* shot) { aShotCall(1, kDestroy, shot, c.msg); }
MSABI void s_landed(void* shot, void* msg) { aShotCall(1, kLanded, shot, msg); }
MSABI void s_hit48(void* shot, void* msg) { aShotCall(1, kHit48, shot, msg); }
MSABI void s_simple(void* shot, uint32_t hash, void* msg) { aSimple(1, shot, hash, msg); }

// The port's environment: the same answers. Shared: the lookups both entry points make.
template <class B> struct Shared : B {
  const uint8_t* FindField(uint32_t hash) override { return aFindField(0, hash); }
  bool ReadField(uint8_t slot, void* out, uint32_t size) override { return aReadField(0, slot, out, size); }
  const uint8_t* ResolveEntity(const uint64_t* handle) override { return aResolveEntity(0, handle); }
  void* FindComponentTable(const uint8_t* a, uint32_t cls) override { return aFind(0, kFindTable, a, 0x80, cls); }
  void* FindComponentList(const uint8_t* a, uint32_t cls) override { return aFind(0, kFindList, a, 0x58, cls); }
  bool ComponentFlag(void* comp, uint8_t arg) override { return aComponentFlag(0, comp, arg); }
  const uint8_t* ResolveActor32(const uint32_t* handle) override { return aResolve32(0, handle); }
};
struct BulletPort final : Shared<BulletEnv> {
  void Hit(HitShot& shot, void* msg) override { aShotCall(0, kHit48, &shot, msg); }
  void Landed(HitShot& shot, void* msg) override { aShotCall(0, kLanded, &shot, msg); }
  void DestroyShot(HitShot& shot) override { aShotCall(0, kDestroy, &shot, c.msg); }
  void SimpleShotMessage(HitShot& shot, uint32_t hash, void* msg) override { aSimple(0, &shot, hash, msg); }
};
struct MessagePort final : Shared<MessageEnv> {
  BulletPort bullet;
  void NotifyShooter(const uint8_t* target, const uint8_t* shooter) override { aNotify(0, target, shooter); }
  uint8_t* AddComponent(const uint8_t* actor, uint32_t cls) override { return aAddComponent(0, actor, cls, 0); }
  void ApplyImpulse(uint32_t body, const Vec3* position, const Vec3* impulse) override { aImpulse(0, body, &position->x, &impulse->x, 1.0f, 0); }
  uint8_t* PostEvent(uint32_t hash, uint32_t sender) override { return aPostEvent(0, hash, sender, 0, 0, 0, 0, 0, 1, 0.0f, 0.0f, 0, 0); }
  void BasicBulletMessage(HitShot& shot, uint32_t hash, void* msg) override { shot::BasicBulletMessage(shot, hash, msg, bullet); }
  void DestroyShot(HitShot& shot) override { aShotCall(0, kDestroy, &shot, c.msg); }
};

// The port's environment of vf48 (the shared lookups through the same answers).
struct Port final : Shared<HitEnv> {
  const uint8_t* JointRecord(const uint8_t* skel, int32_t joint) override { return aJointRecord(0, skel, joint); }
  uint8_t HitZoneIndex(void* comp, uint32_t id) override { return aZoneIndex(0, comp, id); }
  const uint8_t* HitZone(void* comp, uint8_t idx, bool check) override { return aZone(0, comp, idx, check); }
  void SetTemplateField(HitShot& shot, uint32_t hash, const void* data, uint32_t size) override { aTemplate(0, &shot, hash, data, size); }
  const uint8_t* ShotLookup(const uint32_t* handle) override { return aShotLookup(0, handle); }
  uint32_t ShooterWeaponKind(const uint8_t* state) override { return aWeaponKind(0, state); }
  float BlackboardGet(void* comp, uint32_t hash) override { return aBlackboardGet(0, comp, hash); }
  void BlackboardSet(void* comp, const BlackboardFloat* e) override { aBlackboardSet(0, comp, e->name, e->hash, e->value); }
  uint32_t PassiveQuery(void* comp) override { return aPassive(0, comp); }
  uint32_t WeaponType(const uint8_t* weapon) override { return aWeaponType(0, weapon); }
  const Vec3* ShotPosition(HitShot& shot) override { return aPosition(0, &shot); }
  void RegisterHit(void* comp, uint32_t target, uint32_t shot, const Vec3* pos, const Vec3* dir, uint16_t slot) override {
    aRegisterHit(0, comp, target, shot, &pos->x, &dir->x, slot);
  }
  void Apply(DamageAction* action, HitShot& shot, void* msg) override { aApply(0, action, &shot, msg); }
};

void fillRandom(Rng& r, uint8_t* p, size_t n) {
  for (size_t off = 0; off + 8 <= n; off += 8) put<uint64_t>(p + off, r.next());
}
}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
  ts::Checker k{"shot_hit_oracle"};
  Rng r(77);
  c.exeBase = &o.exe.ref<uint8_t>(0);
  const std::pair<uint32_t, const void*> patches[] = {
      {0x3093b20, (const void*)&s_findField},    {0x35051c0, (const void*)&s_readField},   {0x34d2d20, (const void*)&s_resolveEntity},
      {0x29bd860, (const void*)&s_findTable},    {0x29bea20, (const void*)&s_findList},    {0x6e82d0, (const void*)&s_componentFlag},
      {0x2afca60, (const void*)&s_jointRecord},  {0x36a8880, (const void*)&s_zoneIndex},   {0x36a8730, (const void*)&s_zone},
      {0x3607a30, (const void*)&s_template},     {0x28a8970, (const void*)&s_resolve32},   {0x29bd7b0, (const void*)&s_shotLookup},
      {0x1069280, (const void*)&s_weaponKind},   {0x33832e0, (const void*)&s_blackboardGet}, {0x3383690, (const void*)&s_blackboardSet},
      {0x329f0b0, (const void*)&s_passive},      {0x29ba760, (const void*)&s_position},    {0x159f8a0, (const void*)&s_registerHit},
      {0x62a030, (const void*)&s_notify},        {0x28a42c0, (const void*)&s_addComponent}, {0x2c0cbb0, (const void*)&s_impulse},
      {0x2a3eea0, (const void*)&s_postEvent},    {0x36152c0, (const void*)&s_simple}};
  for (auto [a, fn] : patches) o.exe.patch_jump(a, fn);
  // Oracle::get stubs 0x29ba730 (the actor handle, zeroed) for the swing tests; this test wants the real one: the first 12 bytes it overwrote, from the exe.
  static const uint8_t actorHandle[12] = {0x48, 0x8b, 0x41, 0x10, 0x0f, 0xb7, 0x48, 0x08, 0x8b, 0x40, 0x0c, 0x81};
  std::memcpy(o.exe.at(0x29ba730), actorHandle, sizeof actorHandle);
  auto o_fn = o.fn<MSABI void (*)(void*, void*)>(0x1692700);
  auto o_fn27 = o.fn<MSABI void (*)(void*, uint32_t, void*)>(0x1691d40);
  static Port port;
  static MessagePort messagePort;
  o.exe.ref<uint64_t>(0x9f57530) = kWorld;
  put<void*>(c.shotVt + 0x78, (void*)&s_destroy);
  put<void*>(c.shotVt + 0xe8, (void*)&s_landed);
  put<void*>(c.shotVt + 0x180, (void*)&s_hit48);
  put<void*>(c.msg, c.schema);
  put<void*>(c.weapon, c.weaponVt);
  put<void*>(c.weaponVt + 0x210, (void*)&s_weaponType);
  put<void*>(c.action, c.actionVt);
  put<void*>(c.action2, c.actionVt);
  put<void*>(c.actionVt + 0x10, (void*)&s_apply);
  put<void*>(c.target, c.targetObj);
  put<void*>(c.shotActor, c.shotBody);
  put<void*>(c.hand + 0x78, c.state);
  long paths[12] = {};
  for (int i = 0; i < n; ++i) {
    for (auto& l : c.log) l.clear();
    headshots = false;
    // memory
    fillRandom(r, c.shot, sizeof c.shot);
    fillRandom(r, c.action, sizeof c.action);
    fillRandom(r, c.action2, sizeof c.action2);
    for (auto& cm : c.comps) fillRandom(r, cm, sizeof cm);
    fillRandom(r, c.zone, sizeof c.zone);
    c.zone[0xae] = r.chance(50) ? 1 : uint8_t(r.next());
    fillRandom(r, c.jointRec, sizeof c.jointRec);
    fillRandom(r, c.owner, sizeof c.owner);
    fillRandom(r, c.weapon + 0x500, 0x100);
    for (auto& v : c.fieldVal) fillRandom(r, v, sizeof v);
    fillRandom(r, c.shotActor, sizeof c.shotActor);
    fillRandom(r, c.targetObj, sizeof c.targetObj);
    fillRandom(r, c.kick, sizeof c.kick);
    fillRandom(r, c.event, sizeof c.event);
    // wire up
    put<void*>(c.shot, c.shotVt);
    put<void*>(c.action, c.actionVt);
    put<void*>(c.action2, c.actionVt);
    put<void*>(c.shot + 0x10, c.shotActor);
    put<void*>(c.shot + 0x170, c.action);
    put<void*>(c.shot + 0x180, r.chance(35) ? c.action2 : nullptr);
    put<float>(c.shot + 0x188, r.chance(30) ? pick(r) : r.uni(0.0f, 3.0f));
    c.shot[0x18c] = uint8_t(r.next());
    if (r.chance(60)) c.shot[0x18c] |= 2;
    if (r.chance(70)) c.shot[0x18c] &= ~0x20;
    put<uint16_t>(c.shotActor + 8, uint16_t(r.next()));
    put<uint32_t>(c.shotActor + 0xc, uint32_t(r.next()));
    put<void*>(c.shotActor, r.chance(90) ? c.shotBody : nullptr);
    for (uint32_t off : {0x20u, 0x24u, 0x28u, 0x78u}) put<float>(c.shotBody + off, r.chance(25) ? pick(r) : r.uni(-60.0f, 60.0f));
    auto* act = reinterpret_cast<DamageAction*>(c.action);
    act->tierCount = r.chance(10) ? 0 : uint32_t(1 + r.next() % 3);
    for (auto& t : act->tiers) {
      t.distance = r.chance(30) ? pick(r) : r.uni(0.0f, 100.0f);
      if (r.chance(15)) t.distance = 0.0f;
    }
    for (uint32_t off : {0x10u, 0x20u, 0x24u}) put<float>(c.action + off, r.chance(60) ? pick(r) : r.uni(0.0f, 10.0f));
    if (r.chance(35))  // the three values at or below the gate (the skip), one of them now and then just above it or unordered
      for (uint32_t off : {0x10u, 0x20u, 0x24u}) put<float>(c.action + off, r.chance(50) ? 0.0f : r.chance(70) ? bits(0x38d1b717) : r.uni(0.0f, 1e-4f));
    if (r.chance(10)) put<float>(c.action + (const uint32_t[]){0x10, 0x20, 0x24}[r.next() % 3], pick(r));
    c.readOk = r.chance(88);
    for (int j = 0; j < kNumHashes; ++j) {
      c.present[j] = r.chance(85);
      c.slotByte[j] = uint8_t(r.chance(80) ? 2 + j : r.next() % 40);
    }
    const float dist = r.chance(40) ? pick(r) : r.uni(0.0f, 120.0f);
    for (int j = 0; j < 32; ++j) put<float>(c.fieldVal[j], dist);
    for (int j = 0; j < kNumHashes; ++j) {
      if (c.slotByte[j] >= 32) continue;
      switch (j) {
        case 0: put<float>(c.fieldVal[c.slotByte[j]], dist); break;
        case 1: put<uint64_t>(c.fieldVal[c.slotByte[j]], r.next()); break;
        case 2: put<int32_t>(c.fieldVal[c.slotByte[j]], r.chance(15) ? -1 - int32_t(r.next() % 3) : int32_t(r.next() % 70)); break;
        case 3: case 4: case 5:
          for (int q = 0; q < 3; ++q) put<float>(c.fieldVal[c.slotByte[j]] + 4 * q, r.chance(15) ? pick(r) : r.uni(-1.0f, 1.0f));
          break;
      }
    }
    c.hasTarget = r.chance(90), c.hasOwner = r.chance(90), c.hasWeapon = r.chance(90);
    c.hasSkeleton = r.chance(80), c.hasJointRec = r.chance(80), c.hasZone = r.chance(75);
    for (auto& row : c.hasComp)
      for (bool& b : row) b = r.chance(70);
    c.flagAnswer = r.chance(40), c.passiveAnswer = r.chance(50);
    c.zoneIndex = uint8_t(r.next());
    c.weaponTypeAnswer = r.chance(75) ? 0xd3d7fd29 : uint32_t(r.next());
    c.stateKind = r.chance(70) ? 4 : uint32_t(r.next() % 8);
    c.blackboardValue = r.chance(30) ? pick(r) : r.uni(0.0f, 5.0f);
    c.position = {pick(r), pick(r), pick(r)};
    if (r.chance(70)) c.position = {r.uni(-50, 50), r.uni(-50, 50), r.uni(-50, 50)};
    put<uint16_t>(c.target + 0x88, r.chance(50) ? 0 : uint16_t(1 + r.next() % 3));
    put<uint16_t>(c.owner + 0x88, r.chance(50) ? 0 : uint16_t(1 + r.next() % 3));
    put<uint16_t>(c.target + 8, uint16_t(r.next()));
    put<uint32_t>(c.target + 0xc, uint32_t(r.next()));
    put<void*>(c.target, r.chance(88) ? c.targetObj : nullptr);
    c.targetObj[0x5f] = r.chance(85) ? 0 : uint8_t(r.next());
    put<void*>(c.targetObj + 0x80, c.hasSkeleton ? c.skeleton : nullptr);
    put<void*>(c.comps[classIndex(kClsHeroLocal)] + 0x108, r.chance(85) ? c.hand : nullptr);
    put<void*>(c.hand + 0x78, r.chance(85) ? c.state : nullptr);
    // the webbed tracker comp: a ratio around 0.65 now and then
    for (uint32_t off : {0x54u, 0x58u}) put<float>(c.comps[classIndex(kClsWebbedTracker)] + off, r.chance(30) ? pick(r) : r.uni(0.0f, 10.0f));
    if (r.chance(15)) {  // a ratio of 1 with the numerator on the 0.65 gate or a ulp either side
      put<float>(c.comps[classIndex(kClsWebbedTracker)] + 0x58, 1.0f);
      put<float>(c.comps[classIndex(kClsWebbedTracker)] + 0x54, bits(0x3f266666 + uint32_t(r.next() % 3) - 1));
    }
    put<uint16_t>(c.weapon + 0x5bc, uint16_t(r.next()));
    const auto has = [&](Call kind) {
      for (size_t q = 0; q + 4 <= c.log[1].size(); ++q)
        if (ld<uint32_t>(&c.log[1][q]) == kind) return true;
      return false;
    };
    // run the original on a snapshot, restore, run the port: vf48, then vf27 on the same state
    struct State {
      uint8_t shot[sizeof c.shot], action[sizeof c.action], action2[sizeof c.action2], ratio[sizeof c.comps[0]], kick[sizeof c.kick], event[sizeof c.event];
    };
    const auto save = [&](State& st) {
      std::memcpy(st.shot, c.shot, sizeof st.shot), std::memcpy(st.action, c.action, sizeof st.action), std::memcpy(st.action2, c.action2, sizeof st.action2);
      std::memcpy(st.ratio, c.comps[classIndex(kClsWebbedTracker)], sizeof st.ratio), std::memcpy(st.kick, c.kick, sizeof st.kick), std::memcpy(st.event, c.event, sizeof st.event);
    };
    const auto load = [&](const State& st) {
      std::memcpy(c.shot, st.shot, sizeof st.shot), std::memcpy(c.action, st.action, sizeof st.action), std::memcpy(c.action2, st.action2, sizeof st.action2);
      std::memcpy(c.comps[classIndex(kClsWebbedTracker)], st.ratio, sizeof st.ratio), std::memcpy(c.kick, st.kick, sizeof st.kick), std::memcpy(c.event, st.event, sizeof st.event);
    };
    const auto compare = [&](const char* what, const State& want) {
      State got;
      save(got);
      k.eq_bytes(c.log[0], c.log[1], what, i);
      k.eq_bytes(got.shot, want.shot, what, i);
      k.eq_bytes(got.action, want.action, what, i);
      k.eq_bytes(got.action2, want.action2, what, i);
      k.eq_bytes(got.ratio, want.ratio, what, i);
      k.eq_bytes(got.kick, want.kick, what, i);
      k.eq_bytes(got.event, want.event, what, i);
    };
    State pristine, afterOriginal;
    save(pristine);
    o_fn(c.shot, c.msg);
    save(afterOriginal);
    load(pristine);
    ShotWebShooterHit(*reinterpret_cast<HitShot*>(c.shot), c.msg, port);
    compare("0x1692700 (calls, shot, actions, ratio, kick, event)", afterOriginal);
    paths[0] += has(kApply);
    paths[1] += has(kRegisterHit);
    paths[2] += has(kTemplate);
    paths[3] += has(kBlackboardSet);
    paths[4] += has(kZone);
    paths[5] += has(kPassive);
    paths[6] += headshots;
    for (auto& l : c.log) l.clear();
    headshots = false;
    load(pristine);
    static const uint32_t messages[] = {kMsgCollision, kMsgCollision, kMsgLand, kMsgSurface, kMsgBounce};
    const uint32_t hash = r.chance(90) ? messages[r.next() % 5] : uint32_t(r.next());
    o_fn27(c.shot, hash, c.msg);
    save(afterOriginal);
    load(pristine);
    ShotWebShooterMessage(*reinterpret_cast<HitShot*>(c.shot), hash, c.msg, messagePort);
    compare("0x1691d40 (calls, shot, kick, event)", afterOriginal);
    paths[7] += has(kPostEvent);
    paths[8] += has(kImpulse);
    paths[9] += has(kDestroy);
    paths[10] += has(kNotify);
  }
  std::fprintf(stderr, "%d cases (%ld applied, %ld hit registered, %ld template writes, %ld blackboard sets, %ld zone lookups, %ld passive queries, %ld headshots); vf27: %ld alert events, %ld kicks, %ld destroys, %ld shooter notices\n", n, paths[0],
               paths[1], paths[2], paths[3], paths[4], paths[5], paths[6], paths[7], paths[8], paths[9], paths[10]);
  return k.report();
}
