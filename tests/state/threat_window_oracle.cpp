// The attack window update 0x108b1f0 (ThreatWindows) and the spider sense pass 0x108ceb0 (ThreatSense) against
// Spider-Man2.exe: random managers (records with flags, kinds, impact times around now, windows), configs, globals
// and engine answers; the manager bytes, the spider sense bytes, posted messages and the ordered call log must match.
#include "msm2/threat.h"
#include "oracle.h"
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

using namespace msm2;
using namespace msm2::state;
#define MSABI __attribute__((ms_abi))
namespace {
void need(bool ok) {
  if (!ok) std::abort();
}
template <class T> void put(void* p, const T& v) { std::memcpy(p, &v, sizeof v); }
template <class T> T get(const void* p) {
  T v;
  std::memcpy(&v, p, sizeof v);
  return v;
}
uint64_t rng = 0x2f6b1c97e2a9d041;
uint64_t next() {
  uint64_t z = (rng += 0x9e3779b97f4a7c15ull);
  z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
  z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
  return z ^ (z >> 31);
}
float value() {
  const uint32_t special[] = {0, 0x80000000, 1, 0x7fc01234, 0xffc12345, 0x7f800000, 0xff800000, 0x3f800000,
                              0xbf800000, 0x3e4ccccd, 0x3e0f5c29, 0x7149f2ca};
  if (next() & 1) return std::bit_cast<float>(special[next() % std::size(special)]);
  if (next() & 1) return float(int32_t(next() % 4000) - 1000) / 1000.0f;
  return std::bit_cast<float>(uint32_t(next()));
}
ts::Oracle* O;
constexpr uint32_t kClasses[] = {0xae8b270, 0xae888d0, 0xba9e3a0, 0xad6ec60, 0xb6c9cc0, 0xc247f40, 0xad790a0,
                                 0xc1e0740, 0xb8786c0, 0xb1f3850, 0xadf08f0, 0xae905c0};
struct Actor {
  alignas(16) uint8_t b[0x90]{};
  uint32_t handle = 0;
  bool comp[12]{};
  alignas(16) uint8_t compObj[12][0x1200]{};
  alignas(16) float xf[0x20]{};
  float pos[3];
};
Actor actors[7];  // [6] = the hero
uint32_t handles[8];
alignas(16) uint8_t cache[0x200], settings[0x10], config[0x1410], sense[0x3b0], tracker[0x10], camera[0x10],
    webObj[0xc00], webIface[0x10], damageFilter[0x10], handleObj[3][0x100], entity[0x10], penalty[0x40],
    rangedObj[0x100], rangedInfo[0x100], rangedComp[0x40];
void* webVt[16];
alignas(16) uint8_t meleeMgr[0x200], wamUser[0x10], moveObj[0x100], heroAnim[0x10];
uint8_t eventBuf[0x178];
struct Ctx {
  DodgeManager manager, original, expected;
  uint8_t senseExp[0x3b0], senseOrig[0x3b0];
  std::vector<uint8_t> log[2];
  std::vector<std::vector<uint8_t>> msgs[2];
  int side = 0;
  uint32_t heroId, level;
  bool override_, inState[2], immune, heroLocal, webBusy, vis[16], rangedHasObj, rangedUsesWeapon;
  float ts, actorValue, layerTime;
  uint32_t got;
  float pos[3];
  bool allows, interrupts, moveObjNull;
  float moveTime, moveFrac;
  uint32_t meleeTarget;
  uint64_t stats[16]{};
  int visIdx = 0;
} c;
template <class T> void append(const T& v) {
  const auto* p = reinterpret_cast<const uint8_t*>(&v);
  c.log[c.side].insert(c.log[c.side].end(), p, p + sizeof v);
}
void tag(uint32_t k) { append(k); }
Actor* actorOf(uint64_t token) {
  for (auto& a : actors)
    if (reinterpret_cast<uint64_t>(a.b) == token) return &a;
  return nullptr;
}
uint64_t findActor(uint32_t h) {
  tag(1); append(h);
  for (int i = 0; i < 6; ++i)
    if (actors[i].handle == h && h != 0) return reinterpret_cast<uint64_t>(actors[i].b);
  return 0;
}
uint64_t findComponent(uint64_t actor, uint32_t cls) {
  tag(2); append(actor); append(cls);
  Actor* a = actorOf(actor);
  need(a != nullptr);
  for (size_t i = 0; i < std::size(kClasses); ++i)
    if (kClasses[i] == cls) return a->comp[i] ? reinterpret_cast<uint64_t>(a->compObj[i]) : 0;
  std::abort();
}
uint8_t* post(const ThreatMessage& m) {
  tag(3); append(m.hash); append(m.target); append(m.nullPayload ? 0xdeadbeefu : m.payload); append(m.count);
  append(m.b5); append(m.p6); append(m.w7); append(m.b8); append(std::bit_cast<uint32_t>(m.f9));
  append(std::bit_cast<uint32_t>(m.f10)); append(m.p11); append(m.p12); append(uint8_t(m.twelve));
  auto& pool = c.msgs[c.side];
  pool.emplace_back(0x200);
  uint64_t s = pool.size() * 0x9e3779b97f4a7c15ull;
  for (size_t i = 0; i < 0x200; i += 8) { s ^= s << 13; s ^= s >> 7; s ^= s << 17; std::memcpy(pool.back().data() + i, &s, 8); }
  return pool.back().data();
}
uint64_t handleObject(uint32_t h) {
  tag(19); append(h);
  return (h % 4) ? reinterpret_cast<uint64_t>(handleObj[h % 3]) : 0;
}
uint32_t rangedWarning(uint64_t attacker, uint32_t weapon, float lead, float perfect, uint32_t id) {
  uint64_t obj = handleObject(weapon);
  uint64_t who = attacker;
  if (!obj) { tag(40); append(attacker); obj = c.rangedHasObj ? reinterpret_cast<uint64_t>(rangedObj) : 0; }
  if (obj) {
    tag(41); append(obj);
    if (rangedInfo[0x82]) who = get<uint64_t>(reinterpret_cast<uint8_t*>(obj) + 0x10);
  }
  tag(42); append(who); append(reinterpret_cast<uint64_t>(actors[6].b)); append(obj); append(std::bit_cast<uint32_t>(lead));
  append(std::bit_cast<uint32_t>(perfect)); append(id);
  tag(43); append(who);
  return get<uint32_t>(rangedComp + 0x1c);
}

struct Env final : ThreatSenseEnv {
  uint64_t FindActor(uint32_t h) override { return findActor(h); }
  uint32_t ActorHandle(uint64_t actor) override {
    const uint8_t* b = reinterpret_cast<const uint8_t*>(actor);
    return (uint32_t(get<uint16_t>(b + 8)) & 0x7ff) << 20 | (get<uint32_t>(b + 0xc) & 0xfffff);
  }
  uint64_t FindComponent(uint64_t actor, uint32_t cls) override { return findComponent(actor, cls); }
  uint64_t FindComponentB(uint64_t actor, uint32_t cls) override { return findComponent(actor, cls); }
  uint32_t ComponentHandle(uint64_t comp) override { return get<uint32_t>(reinterpret_cast<uint8_t*>(comp) + 0x1c); }
  uint64_t HitReactReference(uint64_t) override { std::abort(); }
  uint64_t ShotReference(uint64_t) override { std::abort(); }
  void CreateAudioFocusTracker(uint64_t) override { std::abort(); }
  bool InState(uint64_t, bool) override { std::abort(); }
  float Settings358() override { std::abort(); }
  uint32_t HeroId() override { tag(8); return c.heroId; }
  bool AttackImmune(uint32_t, float, uint32_t) override { std::abort(); }
  uint8_t* Post(const ThreatMessage& m) override { return post(m); }
  bool HasSpiderSense() override { return get<void*>(cache + 0x198) != nullptr; }
  void SpiderSenseRelease(uint32_t h) override { SenseRelease(SpiderSense(), h); }
  void ReleaseHandle(uint32_t h) override { tag(14); append(h); }
  void ClearTargetBits(uint64_t actor, uint32_t bits) override { tag(15); append(actor); append(bits); }
  void DropDamageFilter(uint32_t h) override { tag(16); append(h); }
  uint32_t NextSerial() override { std::abort(); }
  double Now() override { return get<double>(O->exe.at(0xc10e6e0)); }
  bool ImpactBlocked() override { return *O->exe.at(0xb220427) != 0; }
  uint32_t Frame() override { return get<uint32_t>(O->exe.at(0xc10e6f4)); }
  uint64_t Tracker() override { return get<uint64_t>(cache + 0x138); }
  const uint8_t* Config() override { tag(20); return config; }
  Vec3 HeroPosition() override { tag(21); return {c.pos[0], c.pos[1], c.pos[2]}; }
  float ActorTimeStep() override { tag(22); return c.ts; }
  uint32_t DifficultyIndex() override { tag(10); return c.override_ ? 0 : c.level; }
  void PickReaction(uint32_t i) override { tag(23); append(i); }
  uint64_t FindHandleObject(uint32_t h) override { return handleObject(h); }
  uint32_t HandleGet(uint64_t obj) override { tag(24); append(obj); return c.got; }
  uint64_t EntityLookup(uint32_t h) override { tag(25); append(h); return (h & 1) ? reinterpret_cast<uint64_t>(entity) : 0; }
  float ActorValue(uint64_t a, uint64_t e, uint32_t hash) override { tag(26); append(a); append(e); append(hash); return c.actorValue; }
  float LayerTime(uint64_t obj) override { tag(27); append(obj); return c.layerTime; }
  Vec3 AttackerPosition(uint64_t actor) override {
    tag(28); append(actor);
    const Actor* a = actorOf(actor);
    return {a->pos[0], a->pos[1], a->pos[2]};
  }
  int32_t DebugMode() override { return get<int32_t>(O->exe.at(0xb220430)); }
  bool DebugNoPenalty() override { return *O->exe.at(0xb220423) != 0; }
  float ParryPenalty(const uint8_t* cfg, uint32_t n) override { need(cfg == config); tag(29); append(n); return get<float>(penalty + 8); }
  void SlowMoHint(size_t rec) override { tag(30); append(uint64_t(rec)); }
  void SetTargetBits(uint64_t actor, uint32_t bits) override { tag(31); append(actor); append(bits); }
  void TrackAttacker(uint64_t t, uint64_t actor) override { tag(32); append(t); append(actor); }
  uint64_t SpiderSense() override { return get<uint64_t>(cache + 0x198); }
  void ImminentOn(uint64_t s) override { tag(33); append(s); }
  void ImminentOff(uint64_t s) override { tag(34); append(s); }
  void SenseWindow(uint64_t s, uint8_t in, float lead) override {
    uint8_t* p = reinterpret_cast<uint8_t*>(s);
    put(p + 0x3a8, lead);
    p[0x3ac] = in;
  }
  bool HeroIsLocal() override { tag(35); return c.heroLocal; }
  uint64_t Camera() override { tag(36); return reinterpret_cast<uint64_t>(camera); }
  bool HeroHasComponent() override { return findComponent(reinterpret_cast<uint64_t>(actors[6].b), 0xb8786c0) != 0; }
  bool WebStateBusy() override { tag(37); return c.webBusy; }
  uint32_t ZipFrame() override { return get<uint32_t>(webObj + 0xb64); }
  uint32_t Frame708() override { return get<uint32_t>(O->exe.at(0xc10e708)); }
  const float* ActorTransform(uint64_t actor) override { return get<const float*>(reinterpret_cast<uint8_t*>(actor)); }
  bool SphereVisible(uint64_t cam, const float* s, float margin) override {
    tag(38); append(cam); for (int i = 0; i < 4; ++i) append(std::bit_cast<uint32_t>(s[i])); append(std::bit_cast<uint32_t>(margin));
    return c.vis[c.visIdx++ & 15];
  }
  bool RangedWarnings() override { return *O->exe.at(0x99e772a) != 0; }
  bool SenseNeedsUnparryable() override { return *O->exe.at(0x99e7728) != 0; }
  bool SenseDisabled() override { return *O->exe.at(0xb220421) != 0; }
  void SenseAdd(uint64_t s, uint32_t h) override { tag(44); append(s); append(h); }
  void SenseRelease(uint64_t s, uint32_t h) override { tag(45); append(s); append(h); }
  uint32_t CreateRangedWarning(uint64_t a, uint32_t w, float lead, float perfect, uint32_t id) override {
    return rangedWarning(a, w, lead, perfect, id);
  }
  void HitReactNotify(uint64_t comp) override { tag(46); append(comp); }
  void AttackerReact(size_t rec) override { tag(47); append(uint64_t(rec)); }
  void TimeScaleClear() override { tag(48); }
  void TimeScaleSet(float s, float t) override { tag(49); append(std::bit_cast<uint32_t>(s)); append(std::bit_cast<uint32_t>(t)); }
} env;


struct DodgeEnvO final : ThreatDodgeEnv {
  void AddFilter(uint32_t h) override { tag(60); append(h); }
  void DropFilter(uint32_t h) override { tag(16); append(h); }
  void FilterObject() override {}
  uint64_t FindActor(uint32_t h) override { return findActor(h); }
  uint64_t FindHandleObject(uint32_t h) override { return handleObject(h); }
  bool ModifierAllows(uint64_t o, uint32_t t) override { tag(61); append(o); append(t); return c.allows; }
  const float* ActorMatrix(uint64_t a) override { return get<const float*>(reinterpret_cast<uint8_t*>(a)); }
  bool HeroHasThreatSensor() override { return findComponent(reinterpret_cast<uint64_t>(actors[6].b), 0xb1f3850) != 0; }
  uint32_t DifficultyIndex() override { tag(10); return c.override_ ? 0 : c.level; }
  uint32_t HeroId() override { tag(8); return c.heroId; }
  uint8_t* Post(const ThreatMessage& m) override { return post(m); }
  void SendTo(DodgeReactionEvent& e, uint32_t h) override { tag(62); append(h); c.log[c.side].insert(c.log[c.side].end(), e.b, e.b + sizeof e.b); }
  bool BeatToThePunch(uint32_t& target, int32_t& move) override {
    move = get<int32_t>(meleeMgr + 0x118);
    tag(63); target = c.meleeTarget;
    if (move == 0 || get<int32_t>(meleeMgr + 0x6c) != -1) return false;
    const uint64_t comp = findComponent(reinterpret_cast<uint64_t>(actors[6].b), 0xae905c0);
    if (!comp) return false;
    const uint8_t* cp = reinterpret_cast<const uint8_t*>(comp);
    const float th = get<uint32_t>(cp + 0x1150) != 0 ? get<float>(cp + 0x1078) : get<float>(cp + 0x1178);
    tag(27); append(reinterpret_cast<uint64_t>(heroAnim));
    if (c.layerTime > th) return false;
    tag(64);
    tag(65); append(std::bit_cast<uint32_t>(c.layerTime)); append(std::bit_cast<uint32_t>(th));
    if (c.moveObjNull) return false;
    if (!(c.moveFrac >= 0.0f)) return false;  // jb: unordered skips
    return !(c.moveFrac > get<float>(moveObj + 0x64));  // cmovbe: unordered counts
  }
  uint64_t FindComponent(uint64_t a, uint32_t cls) override { return findComponent(a, cls); }
  void PacketBegin(int32_t move) override { tag(66); tag(67); append(move); }
  bool Interrupts(uint64_t comp) override { tag(68); append(comp); return c.interrupts; }
  void PacketScope(int stage) override { tag(70 + stage); }
} denv;

// Native stubs.
MSABI void* sFindActor(const uint32_t* h) { return reinterpret_cast<void*>(findActor(*h)); }
MSABI void* sFindIndexed(uint8_t* list, uint8_t* cls) { return reinterpret_cast<void*>(findComponent(uint64_t(list - 0x80), uint32_t(cls - O->exe.at(0)))); }
MSABI void* sFindList(uint8_t* list, uint8_t* cls) { return reinterpret_cast<void*>(findComponent(uint64_t(list - 0x58), uint32_t(cls - O->exe.at(0)))); }
MSABI uint32_t* sHeroId(void* mgr, uint32_t* out) { need(mgr == &c.manager); *out = env.HeroId(); return out; }
MSABI uint8_t* sPost13(void* bus, uint32_t hash, uint32_t target, const uint32_t* payload, uint32_t count, uint8_t b5,
                       void* p6, uint32_t w7, uint8_t b8, float f9, float f10, void* p11, void* p12) {
  need(bus == O->exe.at(0xbb51c20));
  ThreatMessage m{hash, target, payload ? *payload : 0, count, b5, uint64_t(p6), w7, b8, f9, f10, uint64_t(p11), uint64_t(p12), false};
  m.nullPayload = payload == nullptr;
  return post(m);
}
MSABI uint8_t* sPost12(void* bus, uint32_t hash, uint32_t target, const uint32_t* payload, uint32_t count, uint8_t b5,
                       void* p6, uint32_t w7, uint8_t b8, float f9, void* p11, void* p12) {
  need(bus == O->exe.at(0xbb51c20));
  ThreatMessage m{hash, target, payload ? *payload : 0, count, b5, uint64_t(p6), w7, b8, f9, 0.0f, uint64_t(p11), uint64_t(p12), true};
  m.nullPayload = payload == nullptr;
  return post(m);
}
MSABI void sSenseRelease(void* ss, uint32_t h) { env.SenseRelease(uint64_t(ss), h); }
MSABI void sSenseAdd(void* ss, uint32_t h) { env.SenseAdd(uint64_t(ss), h); }
MSABI void sRelease(const uint32_t* h) { env.ReleaseHandle(*h); }
MSABI void sClearBits(void* actor, uint32_t bits) { env.ClearTargetBits(uint64_t(actor), bits); }
MSABI void sSetBits(void* actor, uint32_t bits) { env.SetTargetBits(uint64_t(actor), bits); }
MSABI void* sHandleObj(const uint32_t* p) {
  if (reinterpret_cast<const uint8_t*>(p) == c.manager.b + 0x50) return damageFilter;
  return reinterpret_cast<void*>(handleObject(*p));
}
MSABI void sDrop(void* obj, uint32_t h) { need(obj == damageFilter); env.DropDamageFilter(h); }
MSABI void* sConfig(void* s) { need(s == settings); return const_cast<uint8_t*>(env.Config()); }
MSABI float* sPos(void* mgr) { need(mgr == &c.manager); env.HeroPosition(); return c.pos; }
MSABI float sTimeStep(void* actor) { need(actor == actors[6].b); return env.ActorTimeStep(); }
MSABI bool sOverride(void* obj, const uint32_t* id) { need(obj == O->exe.at(0xb6c9270) && *id == 0x69); tag(10); return c.override_; }
MSABI uint32_t sLevel(void* obj) { need(obj == O->exe.at(0x99bd190)); return c.level; }
MSABI void sPick(void* mgr, uint32_t i) { need(mgr == &c.manager); env.PickReaction(i); }
MSABI uint32_t* sHandleGet(void* p, uint32_t* out, uint32_t z) { need(z == 0); *out = env.HandleGet(uint64_t(reinterpret_cast<uint8_t*>(p) - 0x70)); return out; }
MSABI void* sEntity(void* reg, uint32_t h) { need(reg == O->exe.at(0xba9da60)); return reinterpret_cast<void*>(env.EntityLookup(h)); }
MSABI float sActorValue(void* a, void* e, uint32_t hash) { return env.ActorValue(uint64_t(a), uint64_t(e), hash); }
MSABI float sLayerTime(void* o, uint32_t z) { need(z == 0); return env.LayerTime(uint64_t(o)); }
MSABI float* sAttackerPos(void* actor) { env.AttackerPosition(uint64_t(actor)); return actorOf(uint64_t(actor))->pos; }
MSABI uint8_t* sPenalty(uint8_t* p, uint32_t n) { need(p == config + 0x11a0); tag(29); append(n); return penalty; }
MSABI void sHint(void* mgr, uint8_t* rec) { need(mgr == &c.manager); env.SlowMoHint(size_t(rec - c.manager.b)); }
MSABI void sTrack(void* t, void* a) { env.TrackAttacker(uint64_t(t), uint64_t(a)); }
MSABI void sImmOn(void* s) { env.ImminentOn(uint64_t(s)); }
MSABI void sImmOff(void* s) { env.ImminentOff(uint64_t(s)); }
MSABI bool sLocal(void* actor) { need(actor == actors[6].b); return env.HeroIsLocal(); }
MSABI void* sCamera(int32_t k) { need(k == -2); return reinterpret_cast<void*>(env.Camera()); }
MSABI void* sWeb(void* o) { need(o == webObj); return webIface; }
MSABI bool sWebVf(void* o, uint32_t k) { need(o == webIface && k == 10); return env.WebStateBusy(); }
MSABI bool sVisible(void* cam, const float* s, float margin) { return env.SphereVisible(uint64_t(cam), s, margin); }
MSABI void* sRangedFind(void* actor, uint32_t z) { need(z == 0); tag(40); append(uint64_t(actor)); return c.rangedHasObj ? rangedObj : nullptr; }
MSABI void* sRangedInfo(void* obj) { tag(41); append(uint64_t(obj)); return rangedInfo; }
MSABI void* sRangedPrius(uint8_t* buf, void* who, void* hero, void* obj, float lead, float perfect, uint32_t id) {
  tag(42); append(uint64_t(who)); append(uint64_t(hero)); append(uint64_t(obj)); append(std::bit_cast<uint32_t>(lead));
  append(std::bit_cast<uint32_t>(perfect)); append(id);
  return buf;
}
MSABI void* sCreate(void* actor, uint8_t* cls, void*) { need(cls == O->exe.at(0xae8b670)); tag(43); append(uint64_t(actor)); return rangedComp; }
MSABI void sNotify(void* comp) { env.HitReactNotify(uint64_t(comp)); }
MSABI void sReact(void* mgr, uint8_t* rec) { need(mgr == &c.manager); env.AttackerReact(size_t(rec - c.manager.b)); }
MSABI void sTsClear(void* o, uint32_t k, uint8_t f) {
  need(o == O->exe.at(0x9f97420) && (k == 3 || k == 10));
  if (k == 10) { need(f == 1); tag(80); return; }
  if (f == 0) env.TimeScaleClear(); else { tag(50); }
}
MSABI void sTsSet(void* o, uint32_t k, float s, float t, void* p, uint32_t z) {
  need(o == O->exe.at(0x9f97420) && k == 3 && p == nullptr && z == 0);
  // 0x2db0240(.., 3, 1) logged tag 50 first; the port's TimeScaleSet logs 49 for both.
  c.log[c.side].resize(c.log[c.side].size() - 4);
  env.TimeScaleSet(s, t);
}

MSABI void sAddFilter(void* obj, uint32_t h) { need(obj == damageFilter); denv.AddFilter(h); }
MSABI bool sAllows(void* o, uint32_t t) { return denv.ModifierAllows(uint64_t(o), t); }
MSABI uint32_t sDiffIdx() { return denv.DifficultyIndex(); }
MSABI void sSendTo(void* mgr, uint8_t* e, uint32_t h) { need(mgr == &c.manager); denv.SendTo(*reinterpret_cast<DodgeReactionEvent*>(e), h); }
MSABI uint32_t* sMeleeTarget(void* mm, uint32_t* out) { need(mm == meleeMgr); tag(63); *out = c.meleeTarget; return out; }
MSABI void* sMoveObj(void* w) { need(w == wamUser); tag(64); return c.moveObjNull ? nullptr : moveObj; }
MSABI float sMoveFrac(void* a, float t, float th) { need(a == actors[6].b); tag(65); append(std::bit_cast<uint32_t>(t)); append(std::bit_cast<uint32_t>(th)); return c.moveFrac; }
MSABI void* sPacketCtor(void* p) { tag(70); return p; }
MSABI void sPacketVf10(void*) { tag(66); }
MSABI void sPacketFill(void* w, int32_t move, uint32_t k, void*, uint8_t z) { need(w == wamUser && k == 2 && z == 0); tag(67); append(move); }
MSABI bool sInterrupts(void* comp, uint64_t a, uint64_t b, void*, uint8_t z) { need(a == 0 && b == 0 && z == 0); return denv.Interrupts(uint64_t(comp)); }
MSABI void sPacketEnd(void*) { tag(71); }
MSABI void sPacketDtor(void*) { tag(72); }

alignas(16) uint8_t priusObj[4][0x80], nameObj[4][0x10];
struct TsEnv final : ThreatTimeScaleEnv {
  void Enable() override { tag(80); }
  const uint8_t* Config() override { tag(20); return config; }
  const uint8_t* Prius(size_t off) override { return get<const uint8_t*>(config + off); }
  uint32_t NameHash(size_t off) override { const uint8_t* n = get<const uint8_t*>(config + off + 8); return n ? get<uint32_t>(n + 0xc) : 0; }
  void Apply(const uint8_t* p, uint32_t name) override { tag(81); append(name); tag(8); tag(82); append(uint64_t(p)); append(name); append(c.heroId); }
} tsenv;
MSABI void* sNameObj(void* tbl, uint32_t name) { need(tbl == O->exe.at(0xbae4948)); tag(81); append(name); return reinterpret_cast<void*>(uint64_t(name) | 0x100000000ull); }
MSABI void sTsApply(void* o, void* out, const uint8_t* p, void* nobj, uint32_t hero) {
  need(o == O->exe.at(0x9f97420) && out != nullptr);
  tag(82); append(uint64_t(p)); append(uint32_t(uint64_t(nobj))); append(hero);
}

void randomWorld() {
  for (int i = 0; i < 7; ++i) {
    Actor& a = actors[i];
    for (size_t k = 0; k < sizeof a.b; k += 8) put(a.b + k, next());
    put(a.b + 0x88, uint16_t(next() & 1));
    a.handle = (uint32_t(get<uint16_t>(a.b + 8)) & 0x7ff) << 20 | (get<uint32_t>(a.b + 0xc) & 0xfffff);
    for (auto& f : a.xf) f = value();
    put(a.b, (next() & 3) ? static_cast<void*>(a.xf) : nullptr);
    for (size_t k = 0; k < std::size(kClasses); ++k) {
      a.comp[k] = next() & 1;
      for (size_t j = 0; j < sizeof a.compObj[k]; j += 8) put(a.compObj[k] + j, next());
    }
    for (auto& p : a.pos) p = (next() & 1) ? value() : float(int32_t(next() % 200) - 100) / 10.0f;
  }
  for (int i = 0; i < 6; ++i) handles[i] = actors[i].handle;
  handles[6] = uint32_t(next());
  handles[7] = 0;
  for (auto& h : handleObj) for (size_t k = 0; k < sizeof h; k += 8) put(h + k, next());
  for (size_t k = 0; k < sizeof rangedObj; k += 8) put(rangedObj + k, next());
  put(rangedObj + 0x10, reinterpret_cast<uint64_t>(actors[next() % 6].b));
  for (size_t k = 0; k < sizeof rangedInfo; k += 8) put(rangedInfo + k, next());
  rangedInfo[0x82] = next() & 1;
  put(rangedComp + 0x1c, uint32_t(next()));
  c.rangedHasObj = next() & 1;
  for (size_t k = 0; k < sizeof config; k += 4) put(config + k, value());
  put(config + 0x12b8, uint32_t(next() % 4));
  put(penalty + 8, value());
  c.heroId = uint32_t(next());
  c.override_ = next() & 1;
  c.level = uint32_t(next() % 5);
  c.ts = (next() & 1) ? value() : 0.0166f;
  c.actorValue = value();
  c.layerTime = value();
  c.got = uint32_t(next());
  for (auto& p : c.pos) p = (next() & 1) ? value() : float(int32_t(next() % 200) - 100) / 10.0f;
  c.heroLocal = (next() % 8) != 0;
  c.allows = next() & 1; c.interrupts = next() & 1; c.moveObjNull = (next() % 4) == 0;
  c.moveFrac = value(); c.meleeTarget = handles[next() % 8];
  put(meleeMgr + 0x118, (next() & 1) ? 0 : int32_t(next()));
  put(meleeMgr + 0x6c, (next() % 4) ? -1 : int32_t(next()));
  for (size_t k = 0; k < sizeof moveObj; k += 4) put(moveObj + k, value());
  c.webBusy = (next() % 4) == 0;
  for (auto& v : c.vis) v = next() & 1;
  c.visIdx = 0;
  put(cache + 0x138, (next() & 1) ? static_cast<void*>(tracker) : nullptr);
  put(cache + 0x198, (next() & 3) ? static_cast<void*>(sense) : nullptr);
  for (size_t k = 0; k < sizeof c.senseOrig; k += 8) put(c.senseOrig + k, next());
  put(webObj + 0xb64, uint32_t(next() % 64));
  const double now = (next() & 7) ? double(int64_t(next() % 100000)) / 64.0 : std::bit_cast<double>(next());
  put(O->exe.at(0xc10e6e0), now);
  put(O->exe.at(0xc10e6f4), uint32_t(next() % 4));
  put(O->exe.at(0xc10e708), uint32_t(next() % 64));
  *O->exe.at(0xb220427) = (next() % 8) == 0;
  put(O->exe.at(0xb220430), (next() % 6) == 0 ? 3 : int32_t(next() % 3));
  *O->exe.at(0xb220423) = (next() % 4) == 0;
  *O->exe.at(0x99e772a) = next() & 1;
  *O->exe.at(0x99e7728) = (next() % 4) == 0;
  *O->exe.at(0xb220421) = (next() % 6) == 0;
}
void randomManager(DodgeManager& m) {
  for (size_t i = 0; i < sizeof m.b; i += 8) put(m.b + i, next());
  put(m.b + 0x48, static_cast<void*>(cache));
  put(m.b + 0x10, static_cast<void*>(actors[6].b));
  put(m.b + 0xa58, uint32_t(next() % 17));
  put(m.b + 0x1ce4, uint32_t(next() % 4));
  put(m.b + 0x1d30, (next() & 1) ? 0u : uint32_t(next() % 30));
  const double now = get<double>(O->exe.at(0xc10e6e0));
  const auto near = [&](void) -> double {
    switch (next() % 6) {
      case 0: return -1.0;
      case 1: return std::bit_cast<double>(next());
      default: return now + double(int32_t(next() % 4000) - 2000) / 1000.0;
    }
  };
  for (uint32_t r = 0; r < 16; ++r) {
    uint8_t* rec = m.b + 0x58 + r * 0xa0;
    put(rec + 8, handles[next() % 8]);
    put(rec + 4, int32_t(next() % 4) - 1);
    put(rec + 0xc, handles[next() % 8]);
    put(rec + 0x24, uint32_t(next() % 8));
    put(rec + 0x1c, uint32_t(next() % 8));
    rec[0x38] = uint8_t(next() % 4);
    put(rec + 0x40, near()); put(rec + 0x48, near()); put(rec + 0x50, near());
    for (size_t off : {0x60u, 0x64u, 0x68u, 0x6cu, 0x70u, 0x74u, 0x78u, 0x7cu, 0x80u}) put(rec + off, value());
    if (next() & 1) put(rec + 0x70, float(next() % 50) / 100.0f);
    put(rec + 0x94, uint32_t(next() % 5));
    put(rec + 0x3c, uint32_t(next() % 5));
    rec[0x9c] = uint8_t(next() % 5);
  }
  put(m.b + 0x1ce0, uint32_t(next() % 33));
  put(m.b + 0x1d78, (next() & 1) ? -1.0 : now - double(next() % 3000) / 1000.0);
  m.b[0x1d96] = uint8_t(next());
  m.b[0x1d97] = uint8_t(next());
  m.b[0x1d98] = uint8_t(next());
  m.b[0x1d99] = uint8_t(next());
}
bool compare(const char* what, uint32_t test, uint64_t& checked, uint64_t& failed) {
  const bool same[] = {std::memcmp(c.expected.b, c.manager.b, sizeof c.manager.b) == 0, c.log[0] == c.log[1],
                       c.msgs[0] == c.msgs[1], std::memcmp(c.senseExp, sense, sizeof sense) == 0};
  bool ok = true;
  for (size_t f = 0; f < std::size(same); ++f) {
    ++checked;
    if (!same[f]) {
      ok = false;
      if (failed++ < 12) {
        std::printf("FAIL %s case%u comparison%zu\n", what, test, f);
        if (f == 0)
          for (size_t off = 0; off < sizeof c.manager.b; ++off)
            if (c.expected.b[off] != c.manager.b[off]) {
              std::printf("  first byte +%zx port %02x native %02x\n", off, c.expected.b[off], c.manager.b[off]);
              break;
            }
        if (f == 1) {
          size_t i = 0;
          while (i < c.log[0].size() && i < c.log[1].size() && c.log[0][i] == c.log[1][i]) ++i;
          if (getenv("DUMPLOG")) std::printf("  frac %08x obj64 %08x null %d target %08x\n", std::bit_cast<uint32_t>(c.moveFrac), get<uint32_t>(moveObj + 0x64), c.moveObjNull, c.meleeTarget);
          if (getenv("DUMPLOG")) for (int sd = 0; sd < 2; ++sd) { std::printf("  side%d:", sd); for (size_t k = 0; k + 4 <= c.log[sd].size(); k += 4) std::printf(" %08x", get<uint32_t>(&c.log[sd][k])); std::printf("\n"); }
          std::printf("  logs %zu / %zu bytes, first difference at %zu (port tag %u native tag %u)\n", c.log[0].size(),
                      c.log[1].size(), i, i + 4 <= c.log[0].size() ? get<uint32_t>(&c.log[0][i & ~3ull]) : 0,
                      i + 4 <= c.log[1].size() ? get<uint32_t>(&c.log[1][i & ~3ull]) : 0);
        }
      }
    }
  }
  return ok;
}
void begin(int side) {
  c.side = side;
  c.log[side].clear();
  c.msgs[side].clear();
  c.visIdx = 0;
  std::memcpy(sense, c.senseOrig, sizeof sense);
}
}  // namespace

int main() {
  ts::set_game_mxcsr();
  auto& oracle = ts::Oracle::get();
  O = &oracle;
  const std::pair<uint32_t, const void*> patches[] = {
      {0x28a8970, (const void*)sFindActor}, {0x29bd860, (const void*)sFindIndexed}, {0x29bea20, (const void*)sFindList},
      {0x29becd0, (const void*)sFindList}, {0x29ba730, (const void*)sHeroId}, {0x2a3eea0, (const void*)sPost13},
      {0x2a3eba0, (const void*)sPost12}, {0x10f4b90, (const void*)sSenseRelease}, {0x10f50a0, (const void*)sSenseAdd},
      {0x29bd730, (const void*)sRelease}, {0xf6c7e0, (const void*)sClearBits}, {0xf6c690, (const void*)sSetBits},
      {0x29bd7b0, (const void*)sHandleObj}, {0x341f150, (const void*)sDrop}, {0x107db10, (const void*)sConfig},
      {0x29ba760, (const void*)sPos}, {0x28a5370, (const void*)sTimeStep}, {0x3603cd0, (const void*)sOverride},
      {0xbea9f0, (const void*)sLevel}, {0x108c9c0, (const void*)sPick}, {0x28d2480, (const void*)sHandleGet},
      {0x28b6720, (const void*)sEntity}, {0x3257870, (const void*)sActorValue}, {0x28cc750, (const void*)sLayerTime},
      {0x378800, (const void*)sAttackerPos}, {0x1f1d300, (const void*)sPenalty}, {0x108ac60, (const void*)sHint},
      {0x10e1450, (const void*)sTrack}, {0x10f5110, (const void*)sImmOn}, {0x10f4c10, (const void*)sImmOff},
      {0x28a5b60, (const void*)sLocal}, {0x2c9faa0, (const void*)sCamera}, {0x1137b90, (const void*)sWeb},
      {0x2c6e280, (const void*)sVisible}, {0xa24a30, (const void*)sRangedFind}, {0xa24b30, (const void*)sRangedInfo},
      {0xab9c90, (const void*)sRangedPrius}, {0x28a42c0, (const void*)sCreate}, {0x3efba0, (const void*)sNotify},
      {0x1085010, (const void*)sReact}, {0x2db0240, (const void*)sTsClear}, {0x2db0190, (const void*)sTsSet},
      {0x341efb0, (const void*)sAddFilter}, {0xa91100, (const void*)sAllows}, {0x1086c20, (const void*)sDiffIdx},
      {0x29ba890, (const void*)sSendTo}, {0x10b71f0, (const void*)sMeleeTarget}, {0xfb9dc0, (const void*)sMoveObj},
      {0x3b68e0, (const void*)sMoveFrac}, {0x39ec800, (const void*)sPacketCtor}, {0x39ef460, (const void*)sPacketVf10},
      {0xfb8d00, (const void*)sPacketFill}, {0x69a3d0, (const void*)sInterrupts}, {0x39eed40, (const void*)sPacketEnd},
      {0x39ec9b0, (const void*)sPacketDtor}, {0x29bfbe0, (const void*)sNameObj}, {0x2daf1b0, (const void*)sTsApply}};
  for (const auto& [rva, fn] : patches) oracle.exe.patch_jump(rva, fn);
  put(cache + 0x80, static_cast<void*>(settings));
  put(cache + 0xb8, static_cast<void*>(webObj));
  put(cache + 0x178, static_cast<void*>(meleeMgr));
  put(cache + 0x1f0, static_cast<void*>(wamUser));
  put(cache + 0x50, static_cast<void*>(heroAnim));
  webVt[14] = reinterpret_cast<void*>(sWebVf);
  put(webIface, static_cast<void*>(webVt));
  using Win = void (MSABI*)(void*, bool);
  using Sense = void (MSABI*)(void*);
  uint64_t checked = 0, failed = 0;
  for (uint32_t test = 0; test < 400000; ++test) {
    randomWorld();
    randomManager(c.original);
    const bool sensePass = test & 1;
    const bool force = next() & 1;
    begin(0); c.manager = c.original;
    if (sensePass) ThreatSense(c.manager, env); else ThreatWindows(c.manager, force, env);
    c.expected = c.manager;
    std::memcpy(c.senseExp, sense, sizeof sense);
    begin(1); c.manager = c.original;
    if (sensePass) oracle.fn<Sense>(0x108ceb0)(&c.manager); else oracle.fn<Win>(0x108b1f0)(&c.manager, force);
    if (compare(sensePass ? "sense" : "windows", test, checked, failed)) {
      ++c.stats[sensePass];
      if (!c.msgs[1].empty()) ++c.stats[2 + sensePass];
    }
  }

  using React = uint32_t (MSABI*)(void*, const void*, void*, int32_t, void*);
  using Imm = void (MSABI*)(void*, void*, uint32_t);
  using TImm = void (MSABI*)(void*, void*, uint32_t, float, int32_t, uint8_t);
  using Tick = void (MSABI*)(void*, float);
  using Beat = void (MSABI*)(void*);
  using DImm = void (MSABI*)(void*, uint32_t, uint32_t, float);
  using RecOf = uint8_t* (MSABI*)(void*, uint32_t);
  using Rec = void (MSABI*)(void*, uint8_t);
  for (uint32_t test = 0; test < 500000; ++test) {
    randomWorld();
    for (auto& a : actors) put(a.b, static_cast<void*>(a.xf));  // 0x10883f0 reads the attacker's matrix unchecked
    randomManager(c.original);
    const int kind = int(test % 9);
    const uint32_t idx = uint32_t(next() % 16);
    const size_t rec = 0x58 + size_t(idx) * 0xa0;
    put(c.original.b + 0x1d30, uint32_t(next() % 26));
    c.original.b[0x1d95] = next() & 1;
    put(c.original.b + 0x1d48, Vec3{value(), value(), value()});
    put(c.original.b + 0x1ce0, uint32_t(next() % 33));
    for (uint32_t k = 0; k < 32; ++k) {
      if (next() & 1) put(c.original.b + 0x1ae0 + k * 0x10, get<uint32_t>(c.original.b + 0x58 + (next() % 16) * 0xa0));
      if (next() & 1) put(c.original.b + 0x1ae0 + k * 0x10, 0u);
      put(c.original.b + 0x1ae4 + k * 0x10, handles[next() % 8]);
      put(c.original.b + 0x1aec + k * 0x10, value());
    }
    if (kind == 0 && (next() & 3)) {  // a live, active, undodged attack the dodge can match
      uint8_t* r = c.original.b + rec;
      put(r + 8, actors[next() % 6].handle);
      put(r + 4, int32_t(next() % 2));
      put(r + 0x8c, (get<uint32_t>(r + 0x8c) & ~0x200083u) | 8u);
      put(r + 0x88, get<uint32_t>(r + 0x88) | 0xc01u);
      put(c.original.b + 0x1d30, uint32_t(1 + next() % 23));
      if (next() & 1) put(r + 0x7c, -1.0f);
    }
    if (kind == 8) {
      for (size_t off : {0xe0u, 0xf0u, 0x100u, 0x110u, 0x138u + 0x68, 0x1c0u + 0x68, 0x248u + 0x68, 0x2d0u + 0x68,
                         0x358u + 0x68, 0x3e0u + 0x68, 0x468u + 0x68, 0x4f0u + 0x68}) {
        put(config + off, (next() & 3) ? static_cast<void*>(priusObj[next() % 4]) : nullptr);
        put(config + off + 8, (next() & 1) ? static_cast<void*>(nameObj[next() % 4]) : nullptr);
      }
      for (size_t e : {0x138u, 0x1c0u, 0x248u, 0x2d0u, 0x358u, 0x3e0u, 0x468u, 0x4f0u}) config[e + 0x60] = next() & 1;
      for (auto& p : priusObj) put(p + 0x40, value());
      for (auto& n : nameObj) put(n + 0xc, uint32_t(next()));
      c.original.b[0x1d98] = uint8_t(next());
      put(c.original.b + 0x1d34, uint32_t(next() % 5));
    }
    if (kind == 5) for (uint32_t r = 0; r < 16; ++r) c.original.b[0x58 + r * 0xa0 + 0x9e] = uint8_t(next());
    const uint32_t bits = (next() & 1) ? 0x8000u : uint32_t(next());
    const float t = value();
    const int32_t mode = int32_t(next() % 3);
    const bool detach = next() & 1;
    DodgeStartDecision outP{}, outN{};
    for (auto& f : outP.flags) f = uint8_t(next() & 1);
    outN = outP;
    const bool withOut = next() & 1;
    for (size_t k = 0; k < sizeof eventBuf; k += 8) put(eventBuf + k, next());
    DodgeReactionEvent evP, evN;
    std::memcpy(evP.b, eventBuf, sizeof evP.b);
    std::memcpy(evN.b, eventBuf, sizeof evN.b);
    uint32_t rp = 0, rn = 0;
    begin(0); c.manager = c.original;
    switch (kind) {
      case 0: rp = ThreatReact(c.manager, config, evP, idx, withOut ? &outP : nullptr, denv); break;
      case 1: ThreatImmune(c.manager, rec, bits, denv); break;
      case 2: ThreatTimedImmune(c.manager, rec, bits, t, mode, detach, denv); break;
      case 3: ThreatImmunityTick(c.manager, t, denv); break;
      case 4: ThreatBeatPass(c.manager, denv); break;
      case 5: ThreatDamageImmunity(c.manager, handles[idx % 8], bits, t, denv); break;
      case 6: ThreatHitReset(c.manager); break;
      case 7: rp = uint32_t(ThreatRecordOf(c.manager, handles[idx % 8])); break;
      default: ThreatRecoveryTimeScale(c.manager, detach, tsenv); break;
    }
    c.expected = c.manager;
    std::memcpy(c.senseExp, sense, sizeof sense);
    begin(1); c.manager = c.original;
    switch (kind) {
      case 0: rn = oracle.fn<React>(0x1088650)(&c.manager, config, evN.b, int32_t(idx), withOut ? &outN : nullptr); break;
      case 1: oracle.fn<Imm>(0x1085220)(&c.manager, c.manager.b + rec, bits); break;
      case 2: oracle.fn<TImm>(0x108a2b0)(&c.manager, c.manager.b + rec, bits, t, mode, detach); break;
      case 3: oracle.fn<Tick>(0x108cb90)(&c.manager, t); break;
      case 4: oracle.fn<Beat>(0x108c620)(&c.manager); break;
      case 5: oracle.fn<DImm>(0x108a410)(&c.manager, handles[idx % 8], bits, t); break;
      case 6: oracle.fn<Beat>(0x108a5f0)(&c.manager); break;
      case 7: { uint8_t* p = oracle.fn<RecOf>(0x1087740)(&c.manager, handles[idx % 8]); rn = p ? uint32_t(p - c.manager.b) : 0; break; }
      default: oracle.fn<Rec>(0x108a940)(&c.manager, detach); break;
    }
    const char* names[] = {"react", "immune", "timed", "tick", "beat", "dimmune", "hitreset", "recordof", "timescale"};
    bool ok = compare(names[kind], test, checked, failed);
    ++checked;
    if ((kind == 0 || kind == 7) && (rp != rn || std::memcmp(evP.b, evN.b, sizeof evP.b) != 0 || std::memcmp(&outP, &outN, 10) != 0)) {
      ok = false;
      if (failed++ < 12) std::printf("FAIL react result case%u port %u native %u\n", test, rp, rn);
    }
    if (ok) { ++c.stats[4 + kind]; if (kind == 0 && rn >= 2) ++c.stats[9]; }
  }
  std::printf("dodge part: react %llu (accurate/perfect %llu), immune %llu, timed %llu, tick %llu, beat %llu (and 4 more kinds)\n",
              (unsigned long long)c.stats[4], (unsigned long long)c.stats[9], (unsigned long long)c.stats[5],
              (unsigned long long)c.stats[6], (unsigned long long)c.stats[7], (unsigned long long)c.stats[8]);
  std::printf("threat_window_oracle: %llu checks / %llu mismatches; windows %llu (with messages %llu), sense %llu (with messages %llu)\n",
              (unsigned long long)checked, (unsigned long long)failed, (unsigned long long)c.stats[0],
              (unsigned long long)c.stats[2], (unsigned long long)c.stats[1], (unsigned long long)c.stats[3]);
  return failed ? 1 : 0;
}
