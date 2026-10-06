// The attack queue port (msm2/threat.h) against Spider-Man2.exe: RegisterAttack 0x108fe30 / 0x108fb90 / 0x108fbf0,
// the drain 0x1089ba0 with AddAttack 0x10846b0, the activation 0x1084570, the clear 0x10859b0, the description
// default 0x108e640, finalize 0x108f160 (dodge time 0x108ed90, perfect window 0x1087420), 0x108f340 / 0x108f320.
// Random managers, queues, descriptions and engine answers; the manager bytes, descriptions, posted messages and the
// ordered engine call log must match.
#include "msm2/threat.h"
#include "oracle.h"
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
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
uint64_t rng = 0x5d3a1c77e2b9f041;
uint64_t next() {
  uint64_t z = (rng += 0x9e3779b97f4a7c15ull);
  z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
  z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
  return z ^ (z >> 31);
}
float value() {
  const uint32_t special[] = {0, 0x80000000, 1, 0x7fc01234, 0xffc12345, 0x7f800000, 0xff800000, 0x3f800000,
                              0xbf800000, 0x3e4ccccd, 0x3d086595};
  if (next() & 1) return std::bit_cast<float>(special[next() % std::size(special)]);
  if (next() & 1) return float(int32_t(next() % 4000) - 1000) / 1000.0f;
  return std::bit_cast<float>(uint32_t(next()));
}

ts::Oracle* O;
// Fake engine objects.
struct Actor {
  alignas(16) uint8_t b[0x90]{};
  uint32_t handle = 0;
  bool comp[8]{};  // presence of the component classes below
  uint8_t compObj[8][0x130]{};
};
constexpr uint32_t kClasses[] = {0xae8b270, 0xae888d0, 0xba9e3a0, 0xad6ec60, 0xb6c9cc0, 0xc247f40, 0xad790a0};
Actor actors[6];
uint32_t handles[8];  // handles used by records / queue (actors' and some without an actor)
alignas(16) uint8_t cache[0x200], settings[0x400], spiderSense[0x400], hero[0x200], heroObj1[0x100], heroObj2[0x100],
    heroSettings[0x10], heroConfig[0x100], damageFilter[0x10], handleObj[0x80], stateA[8], stateB[8];
struct Ctx {
  DodgeManager manager, original, expected;
  std::vector<uint8_t> log[2];
  std::vector<std::vector<uint8_t>> msgs[2];
  int side = 0;
  // answers
  uint32_t heroId;
  bool immune, inState[2], onScreen, nearEdge, hasHero, override_;
  uint32_t level;
  ts::Oracle* o;
  uint8_t lookupOut[0x18];
  uint64_t hitRef;
  uint32_t serial;
  std::map<uint64_t, uint32_t> assetIndex;  // ref -> table index
  uint64_t stats[16]{};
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
  for (auto& a : actors)
    if (a.handle == h && h != 0) return reinterpret_cast<uint64_t>(a.b);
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
  tag(3); append(m.hash); append(m.target); append(m.payload); append(m.count); append(m.b5); append(m.p6);
  append(m.w7); append(m.b8); append(std::bit_cast<uint32_t>(m.f9)); append(std::bit_cast<uint32_t>(m.f10));
  append(m.p11); append(m.p12); append(uint8_t(m.twelve));
  auto& pool = c.msgs[c.side];
  pool.emplace_back(0x200);
  uint64_t s = pool.size() * 0x9e3779b97f4a7c15ull;
  for (size_t i = 0; i < 0x200; i += 8) { s ^= s << 13; s ^= s >> 7; s ^= s << 17; std::memcpy(pool.back().data() + i, &s, 8); }
  return pool.back().data();
}
uint64_t assetObject(uint64_t ref);
uint32_t difficultyIndex() {
  tag(10);
  return c.override_ ? 0 : c.level;
}
const float* defaultWindows() {
  tag(11);
  return c.hasHero ? reinterpret_cast<const float*>(heroConfig + 0x30) : nullptr;
}
ThreatTimeEnv::Lookup difficulty(float base, uint32_t category, uint64_t attacker, uint32_t n, const int32_t* ids,
                                 uint32_t index, uint64_t asset) {
  tag(12); append(std::bit_cast<uint32_t>(base)); append(category); append(attacker); append(n);
  for (uint32_t i = 0; i < n; ++i) append(ids[i]);
  append(index); append(asset);
  return {get<float>(c.lookupOut), get<float>(c.lookupOut + 4), c.lookupOut[0xc] != 0};
}

struct Env final : ThreatFinalizeEnv, ThreatEnv {
  uint64_t FindActor(uint32_t h) override { return findActor(h); }
  uint32_t ActorHandle(uint64_t actor) override {
    const uint8_t* b = reinterpret_cast<const uint8_t*>(actor);
    return (uint32_t(get<uint16_t>(b + 8)) & 0x7ff) << 20 | (get<uint32_t>(b + 0xc) & 0xfffff);
  }
  uint64_t FindComponent(uint64_t actor, uint32_t cls) override { return findComponent(actor, cls); }
  uint64_t FindComponentB(uint64_t actor, uint32_t cls) override { return findComponent(actor, cls); }
  uint32_t ComponentHandle(uint64_t comp) override { return get<uint32_t>(reinterpret_cast<uint8_t*>(comp) + 0x1c); }
  uint64_t HitReactReference(uint64_t comp) override { tag(4); append(comp); return c.hitRef; }
  uint64_t ShotReference(uint64_t comp) override { return get<uint64_t>(reinterpret_cast<uint8_t*>(comp) + 0x7c); }
  void CreateAudioFocusTracker(uint64_t actor) override { tag(5); append(actor); }
  bool InState(uint64_t sm, bool pounce) override { tag(6); append(sm); append(uint8_t(pounce)); return c.inState[pounce]; }
  float Settings358() override { tag(7); return get<float>(settings + 0x358); }
  uint32_t HeroId() override { tag(8); return c.heroId; }
  bool AttackImmune(uint32_t h, float dt, uint32_t id) override {
    tag(9); append(h); append(std::bit_cast<uint32_t>(dt)); append(id); return c.immune;
  }
  uint8_t* Post(const ThreatMessage& m) override { return post(m); }
  bool HasSpiderSense() override { return get<void*>(cache + 0x198) != nullptr; }
  void SpiderSenseRelease(uint32_t h) override { tag(13); append(h); }
  void ReleaseHandle(uint32_t h) override { tag(14); append(h); }
  void ClearTargetBits(uint64_t actor, uint32_t bits) override { tag(15); append(actor); append(bits); }
  void DropDamageFilter(uint32_t h) override { tag(16); append(h); }
  uint32_t NextSerial() override {
    uint32_t& g = *reinterpret_cast<uint32_t*>(O->exe.at(0x99e7734));
    return g++;
  }
  double Now() override { return get<double>(O->exe.at(0xc10e6e0)); }
  bool ImpactBlocked() override { return *O->exe.at(0xb220427) != 0; }
  // time env
  bool OnScreen(uint64_t a, uint64_t t) override { tag(17); append(a); append(t); return c.onScreen; }
  bool NearScreenEdge(uint64_t t, float x, float y) override {
    tag(18); append(t); append(std::bit_cast<uint32_t>(x)); append(std::bit_cast<uint32_t>(y)); return c.nearEdge;
  }
  uint64_t FindHandleObject(uint32_t h) override { tag(19); append(h); return (h & 3) ? reinterpret_cast<uint64_t>(handleObj) : 0; }
  int32_t HandleObject58(uint64_t o) override { return get<int32_t>(reinterpret_cast<uint8_t*>(o) + 0x58); }
  uint32_t DifficultyIndex() override { return difficultyIndex(); }
  uint64_t AssetObject(uint64_t ref) override { return assetObject(ref); }
  Lookup Difficulty(float base, uint32_t cat, uint64_t a, uint32_t n, const int32_t* ids, uint32_t idx, uint64_t asset) override {
    return difficulty(base, cat, a, n, ids, idx, asset);
  }
  const float* DefaultWindows() override { return defaultWindows(); }
  uint32_t Component120(uint64_t comp) override { return get<uint32_t>(reinterpret_cast<uint8_t*>(comp) + 0x120); }
} env;

// Asset table: 0x3093c20(0x9f0c528, ref) -> index pointer; entry = index * [0x9f0c568] + [0x9f0c560]; type 4 entries
// carry +0x30 an object with vf1 (id) and vf8 (accepts).
alignas(16) uint8_t assetEntries[4][0x40];
uint32_t assetIdx[4] = {0, 1, 2, 3};
alignas(16) uint8_t assetObjs[4][0x10];
void* assetVt[4][9];
uint32_t assetIds[4];
bool assetAccepts[4];
alignas(16) uint8_t globalIdObj[0x10];
MSABI int32_t assetVf1(void* obj) {
  for (int i = 0; i < 4; ++i) if (obj == assetObjs[i]) { tag(20); append(i); return int32_t(assetIds[i]); }
  std::abort();
}
MSABI bool assetVf8(void* obj) {
  for (int i = 0; i < 4; ++i) if (obj == assetObjs[i]) { tag(21); append(i); return assetAccepts[i]; }
  std::abort();
}
const uint32_t* assetFind(uint64_t ref) {
  tag(22); append(ref);
  auto it = c.assetIndex.find(ref);
  return it == c.assetIndex.end() ? nullptr : &assetIdx[it->second];
}
uint64_t assetObject(uint64_t ref) {
  const uint32_t* idx = assetFind(ref);
  if (!idx) return 0;
  uint8_t* e = assetEntries[*idx];
  if (e[0] != 4) return 0;
  void* obj = get<void*>(e + 0x30);
  const int32_t id = obj ? assetVf1(obj) : -1;
  if (id == int32_t(get<uint32_t>(globalIdObj + 8)) || assetVf8(obj)) return reinterpret_cast<uint64_t>(obj);
  return 0;
}

// Native stubs.
MSABI void* sFindActor(const uint32_t* h) { return reinterpret_cast<void*>(findActor(*h)); }
MSABI void* sFindIndexed(uint8_t* list, uint8_t* cls) { return reinterpret_cast<void*>(findComponent(uint64_t(list - 0x80), uint32_t(cls - O->exe.at(0)))); }
MSABI void* sFindList(uint8_t* list, uint8_t* cls) { return reinterpret_cast<void*>(findComponent(uint64_t(list - 0x58), uint32_t(cls - O->exe.at(0)))); }
MSABI uint64_t* sHitRef(void* comp, uint64_t* out) { tag(4); append(uint64_t(comp)); *out = c.hitRef; return out; }
MSABI void* sCreate(void* actor, uint8_t* cls, uint8_t* prius) {
  need(cls == O->exe.at(0xae8b270) && get<void*>(prius) == O->exe.at(0x5304ef0));
  tag(5); append(uint64_t(actor)); return nullptr;
}
MSABI void* sPounce() { return stateA; }
MSABI void* sOther() { return stateB; }
MSABI void* sInState(void* sm, void* cls, uint32_t z) {
  need(z == 0 && (cls == stateA || cls == stateB));
  tag(6); append(uint64_t(sm)); append(uint8_t(cls == stateA));
  return c.inState[cls == stateA] ? sm : nullptr;
}
MSABI void* sSettings(void* s) { need(s == settings); tag(7); return settings; }
MSABI uint32_t* sHeroId(void* mgr, uint32_t* out) { need(mgr == &c.manager); tag(8); *out = c.heroId; return out; }
MSABI bool sImmune(uint32_t h, float dt, uint32_t id) { tag(9); append(h); append(std::bit_cast<uint32_t>(dt)); append(id); return c.immune; }
MSABI uint8_t* sPost13(void* bus, uint32_t hash, uint32_t target, const uint32_t* payload, uint32_t count, uint8_t b5,
                       void* p6, uint32_t w7, uint8_t b8, float f9, float f10, void* p11, void* p12) {
  need(bus == O->exe.at(0xbb51c20));
  return post({hash, target, *payload, count, b5, uint64_t(p6), w7, b8, f9, f10, uint64_t(p11), uint64_t(p12), false});
}
MSABI uint8_t* sPost12(void* bus, uint32_t hash, uint32_t target, const uint32_t* payload, uint32_t count, uint8_t b5,
                       void* p6, uint32_t w7, uint8_t b8, float f9, void* p11, void* p12) {
  need(bus == O->exe.at(0xbb51c20));
  return post({hash, target, *payload, count, b5, uint64_t(p6), w7, b8, f9, 0.0f, uint64_t(p11), uint64_t(p12), true});
}
MSABI void sSenseRelease(void* ss, uint32_t h) { need(ss == spiderSense); tag(13); append(h); }
MSABI void sRelease(const uint32_t* h) { tag(14); append(*h); }
MSABI void sClearBits(void* actor, uint32_t bits) { tag(15); append(uint64_t(actor)); append(bits); }
MSABI void* sHandleObj(const uint32_t* p) {
  if (reinterpret_cast<const uint8_t*>(p) == c.manager.b + 0x50) return damageFilter;
  tag(19); append(*p);
  return (*p & 3) ? handleObj : nullptr;
}
MSABI void sDrop(void* obj, uint32_t h) { need(obj == damageFilter); tag(16); append(h); }
MSABI bool sOnScreen(void* a, void* t) { tag(17); append(uint64_t(a)); append(uint64_t(t)); return c.onScreen; }
MSABI bool sNearEdge(void* t, float x, float y) {
  tag(18); append(uint64_t(t)); append(std::bit_cast<uint32_t>(x)); append(std::bit_cast<uint32_t>(y)); return c.nearEdge;
}
MSABI uint32_t sDiffIndex() { return difficultyIndex(); }
MSABI bool sOverride(void* obj, const uint32_t* id) { need(obj == O->exe.at(0xb6c9270) && *id == 0x69); tag(10); return c.override_; }
MSABI uint32_t sLevel(void* obj) { need(obj == O->exe.at(0x99bd190)); return c.level; }
MSABI const uint32_t* sAssetFind(void* table, uint64_t ref) { need(table == O->exe.at(0x9f0c528)); return assetFind(ref); }
MSABI void sDifficulty(void* mgr, uint8_t* out, float base, uint32_t category, void* attacker, const uint8_t* ctx) {
  need(mgr == O->exe.at(0x99bd190));
  const uint32_t n = get<uint32_t>(ctx + 0x10);
  difficulty(base, category, uint64_t(attacker), n, reinterpret_cast<const int32_t*>(ctx), get<uint32_t>(ctx + 0x14),
             get<uint64_t>(ctx + 0x18));
  std::memcpy(out, c.lookupOut, sizeof c.lookupOut);
}
MSABI void* sWindows() { return const_cast<float*>(defaultWindows()); }
MSABI void* sHero(void* obj) { need(obj == O->exe.at(0x99c9160)); tag(11); return c.hasHero ? hero : nullptr; }
MSABI void* sHeroConfig(void* s) { need(s == heroSettings); return heroConfig; }

AttackDesc randomDesc() {
  AttackDesc d;
  for (size_t i = 0; i + 8 <= sizeof d.b; i += 8) put(d.b + i, next());
  put(d.b + 0x78, uint32_t(next()));
  put(d.b + 4, handles[next() % 8]);
  put(d.b + 8, uint32_t(next() % 6));
  put(d.b + 0xc, handles[next() % 8]);
  for (size_t off : {0x34u, 0x54u, 0x5cu, 0x60u, 0x64u, 0x68u, 0x6cu, 0x70u, 0x74u}) put(d.b + off, value());
  put(d.b + 0x20, int32_t(next() % 4) - 1);
  put(d.b + 0x24, next() & 1 ? 0u : uint32_t(next()));
  put(d.b + 0x48, next() & 1 ? 0u : handles[next() % 8]);
  d.b[0x58] = (next() & 3) == 0;
  const uint64_t refs[] = {0, 0x8000000000000001ull, 0x8000000000000002ull, 0x8000000000000003ull,
                           0x8000000000000004ull, 0x8000000000000005ull, 0x0000000100000000ull};
  put(d.b + 0x4c, next() & 1 ? refs[next() % std::size(refs)] : next());
  return d;
}
void randomWorld() {
  for (auto& a : actors) {
    for (size_t i = 0; i < sizeof a.b; i += 8) put(a.b + i, next());
    put(a.b + 0x88, uint16_t(next() & 1));
    a.handle = (uint32_t(get<uint16_t>(a.b + 8)) & 0x7ff) << 20 | (get<uint32_t>(a.b + 0xc) & 0xfffff);
    for (size_t i = 0; i < std::size(kClasses); ++i) {
      a.comp[i] = next() & 1;
      for (size_t k = 0; k < sizeof a.compObj[i]; k += 8) put(a.compObj[i] + k, next());
    }
  }
  for (size_t i = 0; i < 6; ++i) handles[i] = actors[i].handle;
  handles[6] = uint32_t(next());
  handles[7] = 0;
  for (size_t i = 0; i < sizeof handleObj; i += 8) put(handleObj + i, next());
  put(settings + 0x358, value());
  for (int i = 0; i < 0x40; i += 4) put(heroConfig + 0x30 + i, value());
  c.heroId = uint32_t(next());
  c.immune = next() & 1;
  c.inState[0] = next() & 1; c.inState[1] = next() & 1;
  c.onScreen = next() & 1; c.nearEdge = next() & 1; c.hasHero = next() & 1; c.override_ = next() & 1;
  c.level = uint32_t(next() % 5);
  for (size_t i = 0; i < sizeof c.lookupOut; i += 4) put(c.lookupOut + i, value());
  c.lookupOut[0xc] = next() & 1;
  c.hitRef = next();
  put(cache + 0x198, next() & 1 ? static_cast<void*>(spiderSense) : nullptr);
  c.assetIndex.clear();
  for (uint32_t i = 0; i < 4; ++i) {
    if (next() & 1) c.assetIndex[0x8000000000000001ull + i] = i;
    for (size_t k = 0; k < 0x40; k += 8) put(assetEntries[i] + k, next());
    assetEntries[i][0] = next() & 1 ? 4 : uint8_t(next() % 8);
    put(assetEntries[i] + 0x30, static_cast<void*>(assetObjs[i]));
    assetIds[i] = next() & 1 ? 77 : uint32_t(next());
    assetAccepts[i] = next() & 1;
  }
  put(O->exe.at(0x99e7734), uint32_t(next()));
  put(O->exe.at(0xc10e6e0), next() & 3 ? double(int64_t(next() % 100000)) / 64.0 : std::bit_cast<double>(next()));
  *O->exe.at(0xb220427) = (next() % 8) == 0;
}
void randomManager(DodgeManager& m) {
  for (size_t i = 0; i < sizeof m.b; i += 8) put(m.b + i, next());
  put(m.b + 0x48, static_cast<void*>(cache));
  put(m.b + 0xa58, uint32_t(next() % 17));
  for (uint32_t r = 0; r < 16; ++r) {
    const size_t rec = 0x58 + r * 0xa0;
    put(m.b + rec + 8, handles[next() % 8]);
    put(m.b + rec + 4, int32_t(next() % 4) - 1);
    put(m.b + rec + 0xc, handles[next() % 8]);
    for (size_t off : {0x40u, 0x48u, 0x50u}) put(m.b + rec + off, next() & 1 ? double(value()) : std::bit_cast<double>(next()));
  }
  put(m.b + 0x1ce0, uint32_t(next() & 1 ? next() % 33 : next() % 4));
  for (uint32_t i = 0; i < 32; ++i) {
    if (next() & 1) put(m.b + 0x1ae0 + i * 0x10, 0u);
    if (next() & 1) put(m.b + 0x1ae4 + i * 0x10, handles[next() % 8]);
  }
  const int32_t q = int32_t(next() % 36) - 2;
  put(m.b + 0x1adc, q);
  for (int32_t i = 0; i < 32; ++i) {
    const size_t s = 0xa5c + size_t(i) * 0x84;
    put(m.b + s, uint32_t(next() % 6));
    put(m.b + s + 4, handles[next() % 8]);
    const AttackDesc d = randomDesc();
    std::memcpy(m.b + s + 8, d.b, sizeof d.b);
  }
}

bool compare(const char* what, uint32_t test, uint64_t& checked, uint64_t& failed) {
  const bool same[] = {std::memcmp(c.expected.b, c.manager.b, sizeof c.manager.b) == 0, c.log[0] == c.log[1],
                       c.msgs[0] == c.msgs[1], get<uint32_t>(O->exe.at(0x99e7734)) == c.serial};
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
          std::printf("  logs %zu / %zu bytes, first difference at %zu\n", c.log[0].size(), c.log[1].size(), i);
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
}
}  // namespace

int main() {
  ts::set_game_mxcsr();
  auto& oracle = ts::Oracle::get();
  O = &oracle;
  c.o = &oracle;
  oracle.exe.patch_jump(0x28a8970, reinterpret_cast<const void*>(sFindActor));
  oracle.exe.patch_jump(0x29bd860, reinterpret_cast<const void*>(sFindIndexed));
  oracle.exe.patch_jump(0x29bea20, reinterpret_cast<const void*>(sFindList));
  oracle.exe.patch_jump(0x29becd0, reinterpret_cast<const void*>(sFindList));
  oracle.exe.patch_jump(0x3ef070, reinterpret_cast<const void*>(sHitRef));
  oracle.exe.patch_jump(0x28a42c0, reinterpret_cast<const void*>(sCreate));
  oracle.exe.patch_jump(0x487c50, reinterpret_cast<const void*>(sPounce));
  oracle.exe.patch_jump(0x48c420, reinterpret_cast<const void*>(sOther));
  oracle.exe.patch_jump(0x3675a90, reinterpret_cast<const void*>(sInState));
  oracle.exe.patch_jump(0x107ddc0, reinterpret_cast<const void*>(sSettings));
  oracle.exe.patch_jump(0x29ba730, reinterpret_cast<const void*>(sHeroId));
  oracle.exe.patch_jump(0x69d960, reinterpret_cast<const void*>(sImmune));
  oracle.exe.patch_jump(0x2a3eea0, reinterpret_cast<const void*>(sPost13));
  oracle.exe.patch_jump(0x2a3eba0, reinterpret_cast<const void*>(sPost12));
  oracle.exe.patch_jump(0x10f4b90, reinterpret_cast<const void*>(sSenseRelease));
  oracle.exe.patch_jump(0x29bd730, reinterpret_cast<const void*>(sRelease));
  oracle.exe.patch_jump(0xf6c7e0, reinterpret_cast<const void*>(sClearBits));
  oracle.exe.patch_jump(0x29bd7b0, reinterpret_cast<const void*>(sHandleObj));
  oracle.exe.patch_jump(0x341f150, reinterpret_cast<const void*>(sDrop));
  oracle.exe.patch_jump(0x3f9890, reinterpret_cast<const void*>(sOnScreen));
  oracle.exe.patch_jump(0x3f9e90, reinterpret_cast<const void*>(sNearEdge));
  oracle.exe.patch_jump(0x1086c20, reinterpret_cast<const void*>(sDiffIndex));
  oracle.exe.patch_jump(0x3603cd0, reinterpret_cast<const void*>(sOverride));
  oracle.exe.patch_jump(0xbea9f0, reinterpret_cast<const void*>(sLevel));
  oracle.exe.patch_jump(0x3093c20, reinterpret_cast<const void*>(sAssetFind));
  oracle.exe.patch_jump(0xbeac40, reinterpret_cast<const void*>(sDifficulty));
  oracle.exe.patch_jump(0x1086b00, reinterpret_cast<const void*>(sWindows));
  oracle.exe.patch_jump(0xf06f50, reinterpret_cast<const void*>(sHero));
  oracle.exe.patch_jump(0x107db10, reinterpret_cast<const void*>(sHeroConfig));
  put(cache + 0x80, static_cast<void*>(settings));
  put(hero + 0x168, static_cast<void*>(heroObj1));
  put(heroObj1 + 0x48, static_cast<void*>(heroObj2));
  put(heroObj2 + 0x80, static_cast<void*>(heroSettings));
  put(oracle.exe.at(0x9f0c560), reinterpret_cast<uint64_t>(assetEntries));
  put(oracle.exe.at(0x9f0c568), uint64_t(0x40));
  put(oracle.exe.at(0x9bfcfd0), static_cast<void*>(globalIdObj));
  put(globalIdObj + 8, 77u);
  for (int i = 0; i < 4; ++i) {
    assetVt[i][1] = reinterpret_cast<void*>(assetVf1);
    assetVt[i][8] = reinterpret_cast<void*>(assetVf8);
    put(assetObjs[i], static_cast<void*>(assetVt[i]));
  }

  uint64_t checked = 0, failed = 0;
  // 0x108e640, 0x108f160, 0x108f340, 0x108f320 on random descriptions.
  using DescFn = void* (MSABI*)(void*);
  using PerfFn = float (MSABI*)(const void*, bool, float*);
  using DodgeFn = float (MSABI*)(const void*, bool);
  for (uint32_t test = 0; test < 200000; ++test) {
    randomWorld();
    AttackDesc base = randomDesc(), port = base, native = base;
    AttackDescDefault(port);
    need(oracle.fn<DescFn>(0x108e640)(native.b) == native.b);
    ++checked;
    if (std::memcmp(port.b, native.b, sizeof port.b) != 0 && failed++ < 12) std::printf("FAIL default case%u\n", test);
    if (test & 1) base = port;
    begin(0); port = base; AttackDescFinalize(port, env);
    begin(1); native = base; oracle.fn<DescFn>(0x108f160)(native.b);
    ++checked;
    if ((std::memcmp(port.b, native.b, sizeof port.b) != 0 || c.log[0] != c.log[1]) && failed++ < 12)
      std::printf("FAIL finalize case%u desc%d log%d\n", test, std::memcmp(port.b, native.b, sizeof port.b) != 0, c.log[0] != c.log[1]);
    const bool recompute = next() & 1, withScale = next() & 1;
    float sp = -7, sn = -7;
    begin(0); const float pp = AttackDescPerfect(port, recompute, withScale ? &sp : nullptr, env);
    begin(1); const float pn = oracle.fn<PerfFn>(0x108f340)(native.b, recompute, withScale ? &sn : nullptr);
    ++checked;
    if ((std::bit_cast<uint32_t>(pp) != std::bit_cast<uint32_t>(pn) || std::bit_cast<uint32_t>(sp) != std::bit_cast<uint32_t>(sn) ||
         c.log[0] != c.log[1]) && failed++ < 12)
      std::printf("FAIL perfect case%u\n", test);
    begin(0); const float dp = AttackDescDodge(port, recompute, env);
    begin(1); const float dn = oracle.fn<DodgeFn>(0x108f320)(native.b, recompute);
    ++checked;
    if ((std::bit_cast<uint32_t>(dp) != std::bit_cast<uint32_t>(dn) || c.log[0] != c.log[1]) && failed++ < 12)
      std::printf("FAIL dodge case%u\n", test);
  }
  // Queue ops and the drain (AddAttack, activation, clear).
  using Reg = bool (MSABI*)(void*, void*, const void*, void*);
  using Op = void (MSABI*)(void*, void*, void*);
  using Drain = void (MSABI*)(void*);
  for (uint32_t test = 0; test < 300000; ++test) {
    randomWorld();
    randomManager(c.original);
    const uint32_t start = get<uint32_t>(oracle.exe.at(0x99e7734));
    const int kind = int(next() % 4);
    Actor& a = actors[next() % 6];
    if (kind < 3) {
      const AttackDesc d = randomDesc();
      begin(0); c.manager = c.original;
      if (kind == 0) ThreatQueueAdd(c.manager, a.handle, d);
      else ThreatQueueOp(c.manager, a.handle, kind == 1 ? 1 : 3);
      c.expected = c.manager;
      begin(1); c.manager = c.original;
      if (kind == 0) oracle.fn<Reg>(0x108fe30)(a.b, hero, d.b, &c.manager);
      else oracle.fn<Op>(kind == 1 ? 0x108fb90 : 0x108fbf0)(a.b, hero, &c.manager);
      c.serial = start;
      compare(kind == 0 ? "register" : kind == 1 ? "op1" : "op3", test, checked, failed);
      continue;
    }
    put(oracle.exe.at(0x99e7734), start);
    begin(0); c.manager = c.original;
    ThreatDrain(c.manager, env, env);
    c.expected = c.manager;
    const uint32_t portSerial = get<uint32_t>(oracle.exe.at(0x99e7734));
    put(oracle.exe.at(0x99e7734), start);
    begin(1); c.manager = c.original;
    oracle.fn<Drain>(0x1089ba0)(&c.manager);
    c.serial = portSerial;
    if (compare("drain", test, checked, failed)) {
      ++c.stats[0];
      if (portSerial != start) ++c.stats[1];
      if (!c.msgs[1].empty()) ++c.stats[2];
    }
  }
  std::printf("threat_queue_oracle: %llu checks / %llu mismatches; drains %llu (with adds %llu, with messages %llu)\n",
              (unsigned long long)checked, (unsigned long long)failed, (unsigned long long)c.stats[0],
              (unsigned long long)c.stats[1], (unsigned long long)c.stats[2]);
  return failed ? 1 : 0;
}
