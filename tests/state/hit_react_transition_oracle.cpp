// HeroTransitionManager vf109 0x1115bc0 (TransitionHitReact) from the exe against the port (msm2/state_hit_react.h):
// random TM fields and macro flags, HeroHealth records and stagger, damage packets (types, categories, knockback
// levels, request / response flags, hit directions), attackers, current states, the custom data the host can answer,
// cooldowns and request answers. Run real: 0x3470e20, the math (Normalize 0x38a3d0, 0x4c1790, QuatFromTo, QuatToAxisAngle,
// RotateAxisAngle), 0x2ffe480, 0x11c8970 / 0x3128d80, the request constructors 0x11c8890 / 0x119e0f0 / 0x3674cd0 /
// 0x12c0e30 / 0x12dec80 / 0xf3b840, JumpData_SetDirection / SetFlag2 / SetType and 0x34d2b30 / 0x34d2f80; 0x36fd9c0
// is UnitVectorPack (tests/math). Every other callee is a logging stub. Compares the result, the ordered call log (with
// the requests' written bytes) and the TM / HeroHealth bytes.
// Usage: state_hit_react_transition_oracle <recordings dir> <test set file> [cases]
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/state_hit_react.h"
#include "oracle.h"

using namespace msm2;
using namespace msm2::state;
#define MSABI __attribute__((ms_abi))

namespace {
uint64_t rng = 0x417eac7ull;
uint64_t next() {
  uint64_t z = (rng += 0x9e3779b97f4a7c15ull);
  z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
  z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
  return z ^ (z >> 31);
}
bool chance(int pct) { return int(next() % 100) < pct; }
uint32_t fb(float f) { return std::bit_cast<uint32_t>(f); }
float uni(float a, float b) { return a + (b - a) * float((next() >> 40) * 0x1p-24); }
float val(float a, float b) {
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 0.5f, 0.1f, 0.7f, -0.1f, 1e30f, -1e30f, INFINITY, -INFINITY, NAN};
  return chance(3) ? k[next() % 13] : uni(a, b);
}
Vec3 vec(float a, float b) { return {val(a, b), val(a, b), val(a, b)}; }
Vec3 unit() {
  const float x = uni(-1, 1), y = chance(60) ? uni(0.8f, 1.0f) : uni(-1, 1), z = uni(-1, 1);
  const float l = std::sqrt(x * x + y * y + z * z);
  return l > 1e-3f ? Vec3{x / l, y / l, z / l} : Vec3{0, 1, 0};
}
template <class T> void put(uint8_t* p, uint32_t off, T v) { std::memcpy(p + off, &v, sizeof v); }
template <class T> T get(const uint8_t* p, uint32_t off) { T v; std::memcpy(&v, p + off, sizeof v); return v; }

alignas(16) uint8_t tmb[0xc00], cache[0x300], health[0x240], packet[0x2a0], mover[0x700], config[0x240], macro[8],
    tracker[0x200], webObj[8], envObj[8], attacker[0x90];
void *tmvt[0x100], *hvt[0x20];
struct Sm { void** vt; uint8_t pad[0xe40]; } sm;
void* smvt[0x20];
const uint8_t* base;
uint32_t actorId = 0x123456;

struct Case {
  bool dead, invuln, haveAttacker, enviro, autoDodge, macroOn, coop, request, wallReq, release, envPresent;
  bool cust9af, custAe3, custCf9, overrideFound;
  uint32_t cls, cust9afVal, webVal;
  float sinceHit, custCf9Val;
  Vec3 normalVel, attackerPos, custAe3Val, trackerUp;
  CustomOverrideHeroReact ov;
  int8_t elevation;
  uint64_t handle;
  bool isA[4];
} k;
std::vector<uint32_t> calls[2];
int side;
uint64_t ground, airs, walls, releases, dodges, taken;
void add(std::initializer_list<uint32_t> w) { calls[side].insert(calls[side].end(), w); }
void addVec(const Vec3& v) { add({fb(v.x), fb(v.y), fb(v.z)}); }
uint32_t tag(const void* e) { return e == attacker ? 1 : e ? 0xbad : 0; }
bool isAAnswer(uint32_t baseCls) {
  switch (baseCls) {
    case 0xb24d390: return k.isA[0];
    default: return false;  // the crawl's spline states: not hosted, never answered
  }
}
void addHitReact(const uint8_t* r) {
  add({100});
  for (int i = 0; i < 0x4f; ++i)
    if (!(i >= 0x1d && i <= 0x20)) add({r[i]});
}
void addAirHitReact(const uint8_t* r) {
  add({101});
  for (int i = 0; i < kAhrSize; ++i) {
    if ((i >= 0x1d && i <= 0x20) || i == 0x23 || i == 0x93 || i == 0x9b || i == 0xc4) continue;
    add({i == 0x9a ? uint32_t(r[i] & 3) : r[i]});
  }
}

// ---- exe side
MSABI bool n_dead(void* h) { if (h != health) std::abort(); add({1}); return k.dead; }
MSABI Vec3* n_normalVel(void* m, Vec3* out, uint64_t a, uint64_t b) {
  if (m != mover + 0x2bc || (a & 0xff) || (b & 0xff) != 1) std::abort();
  add({2}); *out = k.normalVel; return out;
}
MSABI uint32_t n_trackerMode(void*) { return 0; }
MSABI const void* n_cls(void* s, uint64_t a) {
  if (s != &sm || (a & 0xff)) std::abort();
  add({3}); return k.cls ? base + k.cls : nullptr;
}
MSABI bool n_isA(const uint8_t* c, const uint8_t* b) {
  add({4, uint32_t(c - base), uint32_t(b - base)}); return isAAnswer(uint32_t(b - base));
}
MSABI const uint32_t* n_actorId(void* t, uint32_t* out) { if (t != tmb) std::abort(); *out = actorId; return out; }
MSABI void* n_synced(uint32_t id, void* out, uint32_t n, int32_t m) {
  if (id != actorId || n != 0x14 || m != -1) std::abort();
  add({5}); return nullptr;
}
MSABI float n_since(void* h) { if (h != health) std::abort(); add({6}); return k.sinceHit; }
MSABI bool n_invuln(void* h, const void* p) { if (h != health || p != packet) std::abort(); add({7}); return k.invuln; }
MSABI const void* n_entity(const uint32_t* h) { add({8, *h}); return k.haveAttacker ? attacker : nullptr; }
MSABI const Vec3* n_entityPos(const void* e) { if (e != attacker) std::abort(); add({9}); return &k.attackerPos; }
MSABI const void* n_comp58(void* list, const uint8_t* ci) {
  if (list != attacker + 0x58) std::abort();
  add({10, uint32_t(ci - base)});
  return uint32_t(ci - base) == 0xaeadbc0 && k.enviro ? webObj : nullptr;
}
MSABI const void* n_comp80(void* list, const uint8_t* ci) {
  if (list != attacker + 0x80) std::abort();
  add({10, uint32_t(ci - base)});
  return uint32_t(ci - base) == 0xaeadbc0 && k.enviro ? webObj : nullptr;
}
MSABI void* n_fa5480(void* o) { return o; }
MSABI bool n_custom(void* out, uint32_t size, const void* p, uint32_t hash) {
  if (p != packet) std::abort();
  add({11, hash, size});
  if (hash == 0x9af9d386 && k.cust9af) { std::memcpy(out, &k.cust9afVal, 4); return true; }
  if (hash == 0xae3c4f31 && k.custAe3) { std::memcpy(out, &k.custAe3Val, 12); return true; }
  if (hash == 0xcf9b0169 && k.custCf9) { std::memcpy(out, &k.custCf9Val, 4); return true; }
  return false;
}
MSABI bool n_customObj(uint8_t* obj, const void* p) {
  if (p != packet) std::abort();
  const uint32_t vt = uint32_t(get<uint64_t>(obj, 0) - uint64_t(base));
  add({12, vt});
  if (vt == 0x542fba0 && k.overrideFound) {
    put(obj, 0x28, k.ov.airReactInAirAnimHash);
    put(obj, 0x2c, k.ov.airReactLandAnimHash);
    put(obj, 0x30, k.ov.groundReactAnimHash);
    return true;
  }
  return false;
}
MSABI void* n_noop(void* o) { return o; }
MSABI bool n_autoDodge(void* t, const void* e, const Vec3* d, int32_t lv) {
  if (t != tmb) std::abort();
  add({13, tag(e)}); addVec(*d); add({uint32_t(lv)}); return k.autoDodge;
}
MSABI bool n_macro(void* m, int32_t a) { if (m != macro || a != -1) std::abort(); add({14}); return k.macroOn; }
MSABI uint32_t n_graphVar(void*, uint32_t name) { if (name != 0x6341694) std::abort(); return 0x77; }
MSABI int32_t n_index(void*, uint32_t v) { if (v != 0x77) std::abort(); add({15}); return k.elevation; }
MSABI bool n_coop() { add({16}); return k.coop; }
MSABI uint64_t* n_handle(uint64_t* out, const void* e) { add({17, tag(e)}); *out = e ? k.handle : 0; return out; }
MSABI uint32_t n_web(void* w) { if (w != webObj) std::abort(); add({18}); return k.webVal; }
MSABI uint16_t n_pack(const Vec3* d) { return UnitVectorPack(*d); }
MSABI bool n_request(void* s, const uint8_t* cls, const uint8_t* r) {
  if (s != &sm) std::abort();
  const uint32_t c = uint32_t(cls - base);
  if (c == 0xb231600) { ++ground; addHitReact(r); return k.request; }
  if (c == 0xb242c00) { ++airs; addAirHitReact(r); return k.request; }
  if (c == 0xb25a7d0) { ++walls; add({102, r[0x54]}); return k.wallReq; }
  std::abort();
}
MSABI void* n_vent(void* e, const void*) { if (e != envObj) std::abort(); add({20}); return nullptr; }
MSABI bool n_release(void* t, uint64_t a, uint64_t b, uint64_t c) {
  if (t != tmb || (a & 0xff) != 1 || (b & 0xff) || (c & 0xff)) std::abort();
  ++releases; add({21}); return k.release;
}
MSABI void n_reacted(void* h) { if (h != health) std::abort(); add({22}); }
MSABI const void* n_config(void*) { return config; }

// ---- port side
struct Env final : HitReactEnv {
  bool HealthDead() override { add({1}); return k.dead; }
  float TimeSinceHit() override { add({6}); return k.sinceHit; }
  bool Invulnerable(const uint8_t* p) override { if (p != packet) std::abort(); add({7}); return k.invuln; }
  void Reacted() override { add({22}); }
  void ClearStagger() override { put<float>(health, 0x1f8, 0.0f); }
  Vec3 NormalVelocity() override { add({2}); return k.normalVel; }
  uint32_t StateClass() override { add({3}); return k.cls; }
  bool StateIsA(uint32_t c, uint32_t b) override { add({4, c, b}); return isAAnswer(b); }
  bool SyncedAttacker() override { add({5}); return false; }
  const void* Entity(uint32_t h) override { add({8, h}); return k.haveAttacker ? attacker : nullptr; }
  Vec3 EntityPos(const void* e) override { if (e != attacker) std::abort(); add({9}); return k.attackerPos; }
  bool EntityEnviroInteract(const void* e) override { if (e != attacker) std::abort(); add({10, 0xaeadbc0}); return k.enviro; }
  bool EntityTrainCar(const void*) override { std::abort(); }
  Vec3 TrackerUp() override { return get<Vec3>(tracker, 0x64); }
  bool CustomData(uint32_t hash, void* out, uint32_t size) override {
    add({11, hash, size});
    if (hash == 0x9af9d386 && k.cust9af) { std::memcpy(out, &k.cust9afVal, 4); return true; }
    if (hash == 0xae3c4f31 && k.custAe3) { std::memcpy(out, &k.custAe3Val, 12); return true; }
    if (hash == 0xcf9b0169 && k.custCf9) { std::memcpy(out, &k.custCf9Val, 4); return true; }
    return false;
  }
  bool CustomOverride(CustomOverrideHeroReact* out) override {
    add({12, 0x542fba0});
    if (!k.overrideFound) return false;
    *out = k.ov;
    return true;
  }
  bool CustomAirHang(CustomDamagedAirHang*) override { add({12, 0x5363b78}); return false; }
  bool CustomStuckToAttacker() override { add({12, 0x542fb00}); return false; }
  bool CustomThrowTarget() override { add({12, 0x532d328}); return false; }
  bool CustomKnockdownTarget() override { add({12, 0x5347658}); return false; }
  bool AutoDodge(const void* e, const Vec3& d, int32_t lv) override {
    add({13, tag(e)}); addVec(d); add({uint32_t(lv)}); return k.autoDodge;
  }
  bool MacroActive() override { add({14}); return k.macroOn; }
  int8_t ElevationIndex() override { add({15}); return k.elevation; }
  bool Coop() override { add({16}); return k.coop; }
  uint64_t Handle(const void* e) override { add({17, tag(e)}); return e ? k.handle : 0; }
  uint32_t WebF1f0() override { add({18}); return k.webVal; }
  bool RequestHitReact(const HitReactRequest& r) override {
    addHitReact(reinterpret_cast<const uint8_t*>(&r)); return k.request;
  }
  bool RequestAirHitReact(const AirHitReactBytes& r) override { addAirHitReact(r); return k.request; }
  bool EnvironmentVentVolume() override { if (k.envPresent) add({20}); return false; }
  bool RequestWallCrawlHitReact(int8_t lv) override { add({102, uint32_t(uint8_t(lv))}); return k.wallReq; }
  bool WallRelease() override { add({21}); return k.release; }
} env;

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  auto& o = ts::Oracle::get();
  base = &o.exe.ref<uint8_t>(0);
  const uint32_t n = argc > 3 ? uint32_t(std::atoi(argv[3])) : 1000000;
  const std::pair<uint32_t, const void*> patches[] = {
      {0x1137ac0, (const void*)n_normalVel}, {0xf30360, (const void*)n_trackerMode}, {0x36743d0, (const void*)n_cls},
      {0x29ba530, (const void*)n_isA},       {0x29ba730, (const void*)n_actorId},    {0x16ed3a0, (const void*)n_synced},
      {0xee6260, (const void*)n_since},      {0xee5bd0, (const void*)n_invuln},      {0x28a8970, (const void*)n_entity},
      {0x378800, (const void*)n_entityPos},  {0x29bea20, (const void*)n_comp58},     {0x29bd860, (const void*)n_comp80},
      {0xfa5480, (const void*)n_fa5480},     {0x3426610, (const void*)n_custom},     {0x3426570, (const void*)n_customObj},
      {0xf1bb20, (const void*)n_macro},      {0x28cc260, (const void*)n_graphVar},   {0x30bcfd0, (const void*)n_index},
      {0x344f670, (const void*)n_coop},      {0x34d2b10, (const void*)n_handle},     {0xfb9650, (const void*)n_web},
      {0x36fd9c0, (const void*)n_pack},      {0x33ddbe0, (const void*)n_vent},       {0xee6a10, (const void*)n_reacted},
      {0x107df20, (const void*)n_config},    {0x13e61a0, (const void*)n_noop},
      // the DDL custom data objects' constructors and destructors
      {0x18ee7f0, (const void*)n_noop}, {0x18efb60, (const void*)n_noop}, {0x18efb20, (const void*)n_noop},
      {0x18ee820, (const void*)n_noop}, {0x18ec560, (const void*)n_noop}, {0x18ec5b0, (const void*)n_noop},
      {0x18ec250, (const void*)n_noop}, {0x18ec2e0, (const void*)n_noop}, {0x18eb920, (const void*)n_noop},
      {0x18eb9d0, (const void*)n_noop}, {0x18ebb40, (const void*)n_noop}, {0x18ebbc0, (const void*)n_noop},
      {0x1eefe10, (const void*)n_noop}, {0x1ef1590, (const void*)n_noop}, {0x11b2990, (const void*)n_noop},
      {0x12d5d30, (const void*)n_noop}, {0x12d8540, (const void*)n_noop}, {0x12f83c0, (const void*)n_noop},
      {0x1322b50, (const void*)n_noop},
  };
  for (auto [rva, fn] : patches) o.exe.patch_jump(rva, fn);
  tmvt[0x160 / 8] = (void*)n_autoDodge;
  tmvt[0x5a0 / 8] = (void*)n_release;
  hvt[0x50 / 8] = (void*)n_dead;
  smvt[0x50 / 8] = (void*)n_request;
  sm.vt = smvt;
  using Fn = bool (MSABI *)(void*);
  uint64_t checks = 0, fails = 0;
  for (uint32_t test = 0; test < n; ++test) {
    for (size_t i = 0; i < sizeof tmb; i += 8) put<uint64_t>(tmb, uint32_t(i), next());
    for (size_t i = 0; i < sizeof health; i += 8) put<uint64_t>(health, uint32_t(i), next());
    for (size_t i = 0; i < sizeof packet; i += 8) put<uint64_t>(packet, uint32_t(i), next());
    for (size_t i = 0; i < sizeof config; i += 4) put<float>(config, uint32_t(i), val(-2, 12));
    for (size_t i = 0; i < sizeof tracker; i += 4) put<float>(tracker, uint32_t(i), val(-1, 1));
    put(tracker, 0x64, chance(97) ? unit() : vec(-1, 1));  // a unit normal
    put(tmb, 0, (void*)tmvt);
    put(tmb, 0x50, (void*)&sm);
    put(tmb, 0x658, (void*)cache);
    put(health, 0, (void*)hvt);
    put(health, 0x60, (const void*)packet);
    put(health, 0x68, (const void*)packet);
    health[0x100] = chance(5) ? 2 : uint8_t(next() & ~2u);
    put<float>(health, 0x1f8, val(0, 60));
    put<float>(health, 0x1fc, chance(40) ? 0.0f : val(-5, 60));
    put(cache, 0x80, (void*)cache);
    put(cache, 0x90, (void*)health);
    put(cache, 0xa8, (void*)macro);
    put(cache, 0xf8, (void*)mover);
    put(cache, 0x1c0, chance(30) ? (void*)macro : nullptr);
    put(cache, 0x1f0, (void*)webObj);
    put(cache, 0x250, (void*)tracker);
    k.envPresent = chance(50);
    put(cache, 0x2f8, k.envPresent ? (void*)envObj : nullptr);
    put<uint16_t>(attacker, 0x88, uint16_t(chance(50) ? 0 : 3));
    // TM: macro flags, state bits, the hero frame, cooldowns
    uint32_t f7d0 = chance(60) ? uint32_t(next()) & 0x101a1720 : uint32_t(next());
    if (chance(60)) f7d0 &= ~0x800800u;
    if (chance(70)) f7d0 &= ~0x14000u;
    put(tmb, 0x7d0, f7d0);
    put<uint32_t>(tmb, 0x7c0, chance(80) ? uint32_t(next()) & ~2u : uint32_t(next()));
    const Vec3 up = unit();
    put(tmb, 0x6f0, up);
    put(tmb, 0x700, unit());
    put(tmb, 0x710, vec(-30, 30));
    put(tmb, 0x7b4, vec(-12, 12));
    const double now = 1000.0 + uni(0, 100);
    put<double>(tmb, 0xa00, now + (chance(50) ? -1.0 : uni(-2, 2)));
    put<double>(tmb, 0xa08, now + (chance(50) ? -1.0 : uni(-2, 2)));
    put<int8_t>(tmb, 0xa10, int8_t(int(next() % 13) - 1));
    put<int32_t>(tmb, 0xa14, chance(80) ? 0 : int32_t(next() % 11));
    // mover
    put(mover, 0x60c, unit());
    put<float>(mover, 0x6dc, val(-1, 1));
    put<float>(mover, 0x6e0, val(-0.5f, 1.5f));
    std::memcpy(o.exe.at(0xc10e6e0), &now, 8);
    o.exe.ref<uint8_t>(0x99e7af8) = uint8_t(chance(50) ? 1 : 0);
    o.exe.ref<uint32_t>(0xb23167c) = uint32_t(next());
    o.exe.ref<uint32_t>(0xb242c7c) = uint32_t(next());
    // the packet
    k.haveAttacker = chance(75);
    put<uint32_t>(packet, kPktDamager, uint32_t(next()));
    const int32_t types[] = {1, 2, 3, 4, 7, 0x18, 32};
    put<int32_t>(packet, kPktType, chance(85) ? types[next() % 7] : int32_t(next() % 40));
    const int32_t cats[] = {1, 2, 7, 36, 0, 3, 4};
    put<int32_t>(packet, kPktCategory, chance(85) ? cats[next() % 7] : int32_t(next()));
    put<int32_t>(packet, kPktKnockback, chance(90) ? int32_t(next() % 11) : int32_t(next() % 16) - 2);
    put<float>(packet, kPktKnockbackAmount, val(-1, 30));
    uint32_t req = uint32_t(next()) & (chance(70) ? 0x20004u : 0xffffffffu);
    if (k.haveAttacker) req &= ~0x200000u;
    put(packet, kPktRequestFlags, req);
    put<uint32_t>(packet, kPktResponseFlags, chance(80) ? 1u : uint32_t(next()));
    put(packet, kPktHitDirection, chance(40) ? Vec3{0, 0, 0} : vec(-1, 1));
    // answers
    k.dead = chance(3); k.invuln = chance(4); k.enviro = chance(30); k.autoDodge = chance(5); k.macroOn = chance(30);
    k.coop = chance(15); k.request = chance(80); k.wallReq = chance(60); k.release = chance(60);
    k.cls = chance(30) ? 0 : chance(50) ? 0xb248220 : uint32_t(0xb230000 + (next() % 0x30000) * 8);
    if (k.cls == 0xb231f60) k.cls = 0;
    for (bool& b : k.isA) b = chance(30);
    k.sinceHit = chance(85) ? uni(0, 0.1f) : chance(50) ? 1e30f : val(-1, 1);
    k.normalVel = vec(-15, 15);
    k.attackerPos = vec(-30, 30);
    if (chance(5)) k.attackerPos = get<Vec3>(tmb, 0x710);
    k.cust9af = chance(8); k.cust9afVal = chance(30) ? 0 : uint32_t(next());
    k.custAe3 = chance(8); k.custAe3Val = vec(-3, 3);
    k.custCf9 = chance(8); k.custCf9Val = val(-3, 3);
    k.overrideFound = chance(10);
    k.ov = {chance(40) ? 0 : uint32_t(next()), chance(40) ? 0 : uint32_t(next()), chance(40) ? 0 : uint32_t(next())};
    k.elevation = int8_t(int(next() % 6) - 1);
    k.handle = next();
    k.webVal = uint32_t(next());

    alignas(16) static uint8_t tm0[sizeof tmb], h0[sizeof health], tmP[sizeof tmb], hP[sizeof health];
    std::memcpy(tm0, tmb, sizeof tmb);
    std::memcpy(h0, health, sizeof health);
    calls[0].clear(); calls[1].clear();
    side = 0;
    HitReactWorld w{reinterpret_cast<const HeroHealthView*>(health), reinterpret_cast<const HitReactMover*>(mover),
                    reinterpret_cast<const HeroReactConfig*>(config), now, get<void*>(cache, 0x1c0) != nullptr,
                    o.exe.ref<uint8_t>(0x99e7af8) == 0, o.exe.ref<uint32_t>(0xb23167c), o.exe.ref<uint32_t>(0xb242c7c)};
    const bool pr = TransitionHitReact(*reinterpret_cast<TransitionManager*>(tmb), w, env);
    std::memcpy(tmP, tmb, sizeof tmb);
    std::memcpy(hP, health, sizeof health);
    std::memcpy(tmb, tm0, sizeof tmb);
    std::memcpy(health, h0, sizeof health);
    side = 1;
    const bool nr = o.fn<Fn>(0x1115bc0)(tmb);
    checks += 4;
    if (pr != nr && fails++ < 8) std::printf("FAIL result case%u port %d exe %d\n", test, pr, nr);
    if (calls[0] != calls[1] && fails++ < 8) {
      std::printf("FAIL calls case%u lv %d f7d0 %x\n", test, get<int32_t>(packet, kPktKnockback), f7d0);
      for (int s = 0; s < 2; ++s) { for (uint32_t x : calls[s]) std::printf(" %x", x); std::printf("\n"); }
    }
    if (std::memcmp(tmP, tmb, sizeof tmb) && fails++ < 8) {
      std::printf("FAIL tm case%u\n", test);
      for (size_t i = 0; i < sizeof tmb; ++i) if (tmP[i] != tmb[i]) std::printf("  +%zx port %02x exe %02x\n", i, tmP[i], tmb[i]);
    }
    if (std::memcmp(hP, health, sizeof health) && fails++ < 8) std::printf("FAIL health case%u\n", test);
    taken += nr;
  }
  std::printf("hit_react_transition_oracle: %llu checks, %llu mismatches; %llu taken: %llu HitReact, %llu AirHitReact, "
              "%llu WallCrawlHitReact, %llu releases requested\n",
              (unsigned long long)checks, (unsigned long long)fails, (unsigned long long)taken,
              (unsigned long long)ground, (unsigned long long)airs, (unsigned long long)walls,
              (unsigned long long)releases);
  return fails ? 1 : 0;
}
