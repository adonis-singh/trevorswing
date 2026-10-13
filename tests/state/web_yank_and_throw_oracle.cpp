// Oracle test of HeroStateWebYankAndThrow's vf10 0x1298260, vf21 0x1298c00, vf22 0x1298e20, vf13 0x12987a0 and the Local's vf10 0x12a27e0 and
// CheckTransitions 0x12a2a90 (port/state/web_yank_and_throw.cpp, msm2/state_web_yank_and_throw.h): the originals from Spider-Man2.exe next to the
// port on random instance bytes, caches, perk answers and config records. Every engine call is a logging stub (the base functions 0x12a4ef0,
// 0x12a5990, 0x12a57c0, 0x12a79b0, the perk 0x15a08f0 / 0x15a08b0 / 0x15a0890 / 0x15a0910, 0x10b7370, 0x28ce990, 0x2a3eea0, 0x12a76f0, 0x12a6fe0,
// 0x129aa50, 0x29bd730, 0x1595d30, 0x10537b0, 0x2be4170, 0x2bd7490, 0x103c0f0, 0xfb95f0, 0xfbb010, 0x3676910, 0x3505f00, 0x108ac00, 0x11a0de0, the
// component lookups, the entity lookup and the objects' virtuals); the hero's id 0x29ba730 is replaced by the same code. Compares the instance
// bytes, the graph / message / mover bytes the functions write and the call logs.
// Usage: state_web_yank_and_throw_oracle <recordings> <test set> [cases]
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/state_web_yank_and_throw.h"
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
  bool chance(int pct) { return int(next() % 100) < pct; }
};

enum Call : uint32_t {
  kEntity = 1, kFind, kBaseInit, kBaseVf21, kPerkYank, kPerkThrow, kPerkRate, kPerkSpeed, kConfig, kTag, kPost, k12a76f0, k12a6fe0, kV110, kV118, k129aa50,
  kBaseExit, kPose, kRelease, kSturdyOff, k10537b0, k2be4170, k2bd7490, kVf6, kCamOff, kStanceClear1, kStanceClear2, kLocalBase, kInit420, kMsgClass,
  kObj700, kObjC8, k108ac00, kObjF8, kSelf88, kSelf80, kObj2a8, kObjB0, kTrans,
};

struct Ctx {
  std::vector<uint8_t> log[2];
  alignas(16) uint8_t proc[0x3a0] = {}, local[0x438] = {}, cache[0x300] = {}, actor[0x100] = {}, graph[0x100] = {}, poseObj[0x20] = {}, perk[0x40] = {},
                      sturdy[0x40] = {}, comp1[0x40] = {}, melee[0x200] = {}, cfg[0x1000] = {}, msg[0x200] = {}, entity[0x100] = {}, mover[0x800] = {},
                      stance[0x20] = {}, obj[0x20] = {}, c228[0x20] = {}, x2be[0x20] = {}, cam[0x20] = {};
  const void* selfVt[0x80] = {};
  const void* poseVt[0x20] = {};
  const void* objVt[0x100] = {};
  bool hasPerk, hasSturdy, hasComp1, hasMelee, hasEntity, has2be, v6, r700, rC8, r108, rF8, r2a8, rB0, rTrans;
  uint32_t y1, y2, t1, t2;
  float rate, speed;
} c;
int who = 0;

void put_bytes(const void* p, size_t n) {
  auto* b = static_cast<const uint8_t*>(p);
  c.log[who].insert(c.log[who].end(), b, b + n);
}
template <class T> void val(T v) { put_bytes(&v, sizeof v); }
void need(bool ok) {
  if (!ok) std::abort();
}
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
uint32_t idOf(const uint8_t* a) { return uint32_t(ld<uint16_t>(a + 8) & 0x7ff) << 20 | (ld<uint32_t>(a + 0xc) & 0xfffff); }
uint64_t strId(const char* s) {
  uint64_t h = 1469598103934665603ull;
  for (; *s; ++s) h = (h ^ uint8_t(*s)) * 1099511628211ull;
  return h;
}

MSABI uint32_t* s_heroId(uint8_t* self, uint32_t* out) { return *out = idOf(ld<const uint8_t*>(self + 0x10)), out; }
MSABI void* s_entity(const uint32_t* id) { return val(kEntity), val(*id), *id & 1 && c.hasEntity ? static_cast<void*>(c.entity) : nullptr; }
void* find(uint32_t path, const void* cls) {
  val(kFind), val(path), val(rva(cls));
  switch (rva(cls)) {
    case 0xb6b9bf0: return c.hasPerk ? c.perk : nullptr;
    case 0xb6b7610: return c.hasSturdy ? c.sturdy : nullptr;
    case 0xad6ec60: return c.hasComp1 ? c.comp1 : nullptr;
    case 0xae90a30: return c.hasMelee ? c.melee : nullptr;
  }
  need(false);
  return nullptr;
}
MSABI void* s_find1(void*, const void* cls) { return find(1, cls); }
MSABI void* s_find2(void*, const void* cls) { return find(2, cls); }
MSABI void s_baseInit(void*) { val(kBaseInit); }
MSABI void s_baseVf21(void*) { val(kBaseVf21); }
MSABI void s_baseExit(void*, uint64_t next) { val(kBaseExit), val(next); }
MSABI uint32_t s_perkYank(void* p, uint32_t air) { return need(p == c.perk), val(kPerkYank), val(uint8_t(air)), c.y1 + (c.y2 & air); }
MSABI uint32_t s_perkThrow(void* p, uint32_t air) { return need(p == c.perk), val(kPerkThrow), val(uint8_t(air)), c.t1 + (c.t2 & air); }
MSABI float s_perkRate(void* p) { return need(p == c.perk), val(kPerkRate), c.rate; }
MSABI float s_perkSpeed(void* p) { return need(p == c.perk), val(kPerkSpeed), c.speed; }
MSABI void* s_config(void*) { return val(kConfig), c.cfg; }
MSABI void s_tag(void* g, uint32_t hash, uint32_t v) { need(g == c.graph), val(kTag), val(hash), val(v); }
MSABI void* s_post(void*, uint32_t key, uint32_t hero, uint32_t r9, uint32_t a, uint8_t b, uint64_t d, uint32_t e, uint8_t f, float g, float h, uint64_t i, uint64_t j) {
  val(kPost), val(key), val(hero), val(r9), val(a), val(b), val(d), val(e), val(f), val(g), val(h), val(i), val(j);
  return c.msg;
}
MSABI void s_12a76f0(void*) { val(k12a76f0); }
MSABI void s_12a6fe0(void*) { val(k12a6fe0); }
MSABI void s_v110(void*) { val(kV110); }
MSABI void s_v118(void*) { val(kV118); }
MSABI void s_129aa50(void*) { val(k129aa50); }
MSABI void s_pose58(void* o, uint32_t a, uint32_t b) { need(o == c.poseObj), val(kPose), val(a), val(b); }
MSABI void s_release(void* h) { val(kRelease), val(uint32_t(reinterpret_cast<uint8_t*>(h) - c.proc)); }
MSABI void s_sturdyOff(void* p) { need(p == c.sturdy), val(kSturdyOff); }
MSABI void s_10537b0(void* o) { need(o == c.c228), val(k10537b0); }
MSABI void* s_2be4170(void*) { return val(k2be4170), c.has2be ? static_cast<void*>(c.x2be) : nullptr; }
MSABI void s_2bd7490(void* x, uint32_t t) { need(x == c.x2be), val(k2bd7490), val(t); }
MSABI bool s_vf6(void*) { return val(kVf6), c.v6; }
MSABI void s_camOff(void* o) { need(o == c.cam), val(kCamOff); }
MSABI void s_stance1(void* o) { need(o == c.stance), val(kStanceClear1); }
MSABI void s_stance2(void* o, uint32_t m) { need(o == c.stance), val(kStanceClear2), val(m); }
MSABI void s_localBase(void*) { val(kLocalBase); }
MSABI void s_init420(uint8_t* o, uint32_t z) {
  val(kInit420), val(z);
  for (int i = 0; i < 0x18; i++) o[i] = uint8_t(0xa0 + i);
}
MSABI uint64_t s_msgClass(const char* n) { return val(kMsgClass), put_bytes(n, std::strlen(n) + 1), strId(n); }
MSABI bool s_obj700(void* o, uint32_t a, uint32_t b, uint32_t d) { return need(o == c.obj), val(kObj700), val(a), val(b), val(d), c.r700; }
MSABI bool s_objC8(void* o, float w, uint32_t a, uint32_t b) { return need(o == c.obj), val(kObjC8), val(w), val(a), val(b), c.rC8; }
MSABI bool s_108(void) { return val(k108ac00), c.r108; }
MSABI bool s_objF8(void* o, uint32_t a) { return need(o == c.obj), val(kObjF8), val(a), c.rF8; }
MSABI uint32_t s_self88(void*) { return val(kSelf88), 0x1234u + c.y1; }
MSABI uint32_t s_self80(void*) { return val(kSelf80), 0x55u + c.t1; }
MSABI bool s_obj2a8(void* o, uint32_t a, uint32_t b, uint32_t z, uint64_t zz, float w) {
  need(o == c.obj);
  val(kObj2a8), val(uint8_t(a)), val(b), val(uint32_t(z)), val(zz), val(w);
  return c.r2a8;
}
MSABI bool s_objB0(void* o, const float* v, uint32_t a, uint32_t b) {
  need(o == c.obj);
  val(kObjB0), put_bytes(v, 12), val(a), val(b);
  return c.rB0;
}
MSABI bool s_trans(void* self, void* p, int32_t m1, uint32_t z) { return need(self == c.local), val(kTrans), val(uint32_t(reinterpret_cast<uint8_t*>(p) - c.local)), val(m1), val(z), c.rTrans; }

struct Port final : AndThrowEnv {
  uint32_t HeroId() override { return idOf(c.actor); }
  const uint8_t* Entity(uint32_t id) override { return val(kEntity), val(id), id & 1 && c.hasEntity ? c.entity : nullptr; }
  const uint8_t* FindComp(const uint8_t* a, uint32_t cls) override {
    val(kFind), val(uint32_t(ld<uint16_t>(a + 0x88) > 0 ? 1 : 2)), val(cls);
    switch (cls) {
      case 0xb6b9bf0: return c.hasPerk ? c.perk : nullptr;
      case 0xb6b7610: return c.hasSturdy ? c.sturdy : nullptr;
      case 0xad6ec60: return c.hasComp1 ? c.comp1 : nullptr;
      default: return c.hasMelee ? c.melee : nullptr;
    }
  }
  void BaseInit() override { val(kBaseInit); }
  void BaseVf21() override { val(kBaseVf21); }
  uint32_t PerkYank(const uint8_t*, bool air) override { return val(kPerkYank), val(uint8_t(air)), c.y1 + (c.y2 & uint32_t(air)); }
  uint32_t PerkThrow(const uint8_t*, bool air) override { return val(kPerkThrow), val(uint8_t(air)), c.t1 + (c.t2 & uint32_t(air)); }
  float PerkRate(const uint8_t*) override { return val(kPerkRate), c.rate; }
  float PerkSpeed(const uint8_t*) override { return val(kPerkSpeed), c.speed; }
  const uint8_t* HeroConfig() override { return val(kConfig), c.cfg; }
  uint8_t* Graph() override { return c.graph; }
  void GraphTag(uint32_t hash, uint32_t v) override { val(kTag), val(hash), val(v); }
  uint8_t* PostMessage(uint32_t key, uint32_t hero) override {
    val(kPost), val(key), val(hero), val(uint32_t(0)), val(uint32_t(0)), val(uint8_t(0)), val(uint64_t(0)), val(uint32_t(0)), val(uint8_t(1)), val(0.0f),
        val(0.0f), val(uint64_t(0)), val(uint64_t(0));
    return c.msg;
  }
  void Call12a76f0() override { val(k12a76f0); }
  void Call12a6fe0() override { val(k12a6fe0); }
  void TailVf110() override { val(kV110); }
  void TailVf118() override { val(kV118); }
  void Tail129aa50() override { val(k129aa50); }
  void BaseExit(uint64_t next) override { val(kBaseExit), val(next); }
  bool HasPose() override { return true; }
  void PoseCall(uint32_t a, uint32_t b) override { val(kPose), val(a), val(b); }
  void ReleaseHandle(size_t off) override { val(kRelease), val(uint32_t(off)); }
  void SturdyOff(const uint8_t*) override { val(kSturdyOff); }
  const uint8_t* Cache228() override { return ld<uint64_t>(c.cache + 0x228) ? c.c228 : nullptr; }
  void Call10537b0() override { val(k10537b0); }
  const uint8_t* Call2be4170() override { return val(k2be4170), c.has2be ? c.x2be : nullptr; }
  void Call2bd7490(const uint8_t*, uint32_t t) override { val(k2bd7490), val(t); }
  bool Vf6() override { return val(kVf6), c.v6; }
  void CombatCameraOff() override { val(kCamOff); }
  bool HasStance() override { return ld<uint64_t>(c.cache + 0x1f0) != 0; }
  void StanceClear() override { val(kStanceClear1), val(kStanceClear2), val(uint32_t(0x200000)); }
  bool HasMover() override { return ld<uint64_t>(c.cache + 0xf8) != 0; }
  void MoverClearBits(uint32_t keep) override { put<uint32_t>(c.mover + 0x77c, ld<uint32_t>(c.mover + 0x77c) & keep); }
  void LocalBaseInit() override { val(kLocalBase); }
  void Init420(uint8_t* o) override {
    val(kInit420), val(uint32_t(0));
    for (int i = 0; i < 0x18; i++) o[i] = uint8_t(0xa0 + i);
  }
  uint64_t MessageClass(const char* n) override { return val(kMsgClass), put_bytes(n, std::strlen(n) + 1), strId(n); }
  bool ObjVf700() override { return val(kObj700), val(uint32_t(0)), val(uint32_t(0)), val(uint32_t(0)), c.r700; }
  bool ObjVfC8(float w) override { return val(kObjC8), val(w), val(uint32_t(0)), val(uint32_t(0)), c.rC8; }
  bool Call108ac00() override { return val(k108ac00), c.r108; }
  bool ObjVfF8() override { return val(kObjF8), val(uint32_t(0)), c.rF8; }
  uint32_t SelfVf88() override { return val(kSelf88), 0x1234u + c.y1; }
  uint8_t SelfVf80() override { return val(kSelf80), uint8_t(0x55u + c.t1); }
  bool ObjVf2a8(uint8_t a, uint32_t b, float w) override {
    val(kObj2a8), val(a), val(b), val(uint32_t(0)), val(uint64_t(0)), val(w);
    return c.r2a8;
  }
  bool ObjVfB0() override {
    val(kObjB0);
    const float z[3] = {0, 0, 0};
    put_bytes(z, 12), val(uint32_t(0)), val(uint32_t(0));
    return c.rB0;
  }
  bool Transitions() override { return val(kTrans), val(uint32_t(0x344)), val(int32_t(-1)), val(uint32_t(0)), c.rTrans; }
};

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
  ts::Checker k{"state_web_yank_and_throw_oracle"};
  Rng r(77);
  const std::pair<uint32_t, const void*> patches[] = {
      {0x29ba730, (const void*)&s_heroId},   {0x28a8970, (const void*)&s_entity},   {0x29bd860, (const void*)&s_find1},    {0x29bea20, (const void*)&s_find2},
      {0x12a4ef0, (const void*)&s_baseInit}, {0x12a5990, (const void*)&s_baseVf21}, {0x12a57c0, (const void*)&s_baseExit}, {0x15a08f0, (const void*)&s_perkYank},
      {0x15a08b0, (const void*)&s_perkThrow}, {0x15a0890, (const void*)&s_perkRate}, {0x15a0910, (const void*)&s_perkSpeed}, {0x10b7370, (const void*)&s_config},
      {0x28ce990, (const void*)&s_tag},      {0x2a3eea0, (const void*)&s_post},     {0x12a76f0, (const void*)&s_12a76f0}, {0x12a6fe0, (const void*)&s_12a6fe0},
      {0x129aa50, (const void*)&s_129aa50},  {0x29bd730, (const void*)&s_release},  {0x1595d30, (const void*)&s_sturdyOff}, {0x10537b0, (const void*)&s_10537b0},
      {0x2be4170, (const void*)&s_2be4170},  {0x2bd7490, (const void*)&s_2bd7490},  {0x103c0f0, (const void*)&s_camOff},   {0xfb95f0, (const void*)&s_stance1},
      {0xfbb010, (const void*)&s_stance2},   {0x12a79b0, (const void*)&s_localBase}, {0x3676910, (const void*)&s_init420}, {0x3505f00, (const void*)&s_msgClass},
      {0x108ac00, (const void*)&s_108},      {0x11a0de0, (const void*)&s_trans},
  };
  for (auto [a, fn] : patches) o.exe.patch_jump(a, fn);
  c.selfVt[0x30 / 8] = (const void*)&s_vf6, c.selfVt[0x80 / 8] = (const void*)&s_self80, c.selfVt[0x88 / 8] = (const void*)&s_self88;
  c.selfVt[0x110 / 8] = (const void*)&s_v110, c.selfVt[0x118 / 8] = (const void*)&s_v118;
  c.poseVt[0x58 / 8] = (const void*)&s_pose58;
  c.objVt[0x700 / 8] = (const void*)&s_obj700, c.objVt[0xc8 / 8] = (const void*)&s_objC8, c.objVt[0xf8 / 8] = (const void*)&s_objF8;
  c.objVt[0x2a8 / 8] = (const void*)&s_obj2a8, c.objVt[0xb0 / 8] = (const void*)&s_objB0;
  put64(c.obj, c.objVt);
  put64(c.poseObj, c.poseVt);
  AtGlobals g{};
  g.checkWindow = o.exe.ref<float>(0x53059a0);
  auto o_init = o.fn<MSABI void (*)(void*)>(0x1298260);
  auto o_perk = o.fn<MSABI void (*)(void*)>(0x1298c00);
  auto o_tail = o.fn<MSABI void (*)(void*)>(0x1298e20);
  auto o_exit = o.fn<MSABI void (*)(void*, uint64_t)>(0x12987a0);
  auto o_linit = o.fn<MSABI void (*)(void*)>(0x12a27e0);
  auto o_lcheck = o.fn<MSABI bool (*)(void*)>(0x12a2a90);
  Port port;
  AndThrowProc p;
  AndThrowLocal l;
  for (int i = 0; i < n; ++i) {
    for (int w = 0; w < 0x3a0; w += 8) put<uint64_t>(c.proc + w, r.next());
    for (int w = 0; w < 0x438; w += 8) put<uint64_t>(c.local + w, r.next());
    put64(c.proc, c.selfVt), put64(c.proc + 0x10, c.actor), put64(c.proc + 0xf0, c.cache);
    put64(c.local, c.selfVt), put64(c.local + 0x10, c.actor), put64(c.local + 0x110, c.obj);
    put64(c.cache + 0x50, c.graph), put64(c.cache + 0x60, c.poseObj), put64(c.cache + 0x110, c.cam), put64(c.cache + 0x1f0, r.chance(60) ? c.stance : nullptr);
    put64(c.cache + 0xf8, r.chance(60) ? c.mover : nullptr), put64(c.cache + 0x228, r.chance(60) ? c.c228 : nullptr), put64(c.cache + 0x178, c.cfg);
    for (int w = 0; w < 0x100; w += 8) put<uint64_t>(c.actor + w, r.next()), put<uint64_t>(c.graph + w, r.next());
    put<uint16_t>(c.actor + 0x88, r.chance(50) ? 0 : 1);
    for (int w = 0; w < 0x1000; w += 8) put<uint64_t>(c.cfg + w, r.next());
    for (int w = 0; w < 0x200; w += 8) put<uint64_t>(c.msg + w, r.next()), put<uint64_t>(c.melee + w, r.next());
    for (int w = 0; w < 0x100; w += 8) put<uint64_t>(c.entity + w, r.next());
    put<uint16_t>(c.entity + 0x88, r.chance(50) ? 0 : 1);
    for (int w = 0; w < 0x800; w += 8) put<uint64_t>(c.mover + w, r.next());
    // the bytes the flag tests read
    if (r.chance(60)) c.proc[0x398] = 0, put<uint32_t>(c.proc + 0x398, 0x13);
    if (r.chance(30)) put<uint32_t>(c.local + 0x3ec, uint32_t(r.next()) & ~1u), c.local[0x410] = uint8_t(r.next() % 3 ? 4 + r.next() % 2 : r.next());
    c.hasPerk = r.chance(70), c.hasSturdy = r.chance(60), c.hasComp1 = r.chance(50), c.hasMelee = r.chance(60), c.hasEntity = r.chance(75), c.has2be = r.chance(50);
    c.v6 = r.chance(50), c.r700 = r.chance(10), c.rC8 = r.chance(10), c.r108 = r.chance(50), c.rF8 = r.chance(10), c.r2a8 = r.chance(10), c.rB0 = r.chance(30), c.rTrans = r.chance(50);
    c.y1 = r.chance(50) ? 0 : uint32_t(r.next() | 1), c.y2 = uint32_t(r.next()) & 1, c.t1 = r.chance(50) ? 0 : uint32_t(r.next() | 1), c.t2 = uint32_t(r.next()) & 1;
    if (r.chance(50)) c.y1 = c.y2 = 0;
    c.rate = float(int(r.next() % 100)) * 0.25f, c.speed = float(int(r.next() % 100)) * 0.5f;
    put<uint32_t>(c.entity + 0x10, uint32_t(r.next()));
    if (r.chance(30)) c.melee[0x18a] = 0;
    for (auto& l2 : c.log) l2.clear();
    const int fn = i % 6;
    const uint64_t next = r.next();
    uint8_t startP[0x3a0], startL[0x438], startG[0x100], startM[0x200], startMover[0x800];
    std::memcpy(startP, c.proc, sizeof startP), std::memcpy(startL, c.local, sizeof startL), std::memcpy(startG, c.graph, sizeof startG);
    std::memcpy(startM, c.msg, sizeof startM), std::memcpy(startMover, c.mover, sizeof startMover);
    who = 0;
    bool wantRet = false;
    if (fn == 0) o_init(c.proc);
    if (fn == 1) o_perk(c.proc);
    if (fn == 2) o_tail(c.proc);
    if (fn == 3) o_exit(c.proc, next);
    if (fn == 4) o_linit(c.local);
    if (fn == 5) wantRet = o_lcheck(c.local);
    uint8_t wantP[0x3a0], wantL[0x438], wantG[0x100], wantM[0x200], wantMover[0x800];
    std::memcpy(wantP, c.proc, sizeof wantP), std::memcpy(wantL, c.local, sizeof wantL), std::memcpy(wantG, c.graph, sizeof wantG);
    std::memcpy(wantM, c.msg, sizeof wantM), std::memcpy(wantMover, c.mover, sizeof wantMover);
    std::memcpy(c.proc, startP, sizeof startP), std::memcpy(c.local, startL, sizeof startL), std::memcpy(c.graph, startG, sizeof startG);
    std::memcpy(c.msg, startM, sizeof startM), std::memcpy(c.mover, startMover, sizeof startMover);
    who = 1;
    std::memcpy(p.b, c.proc, sizeof p.b), std::memcpy(l.b, c.local, sizeof l.b);
    bool gotRet = false;
    if (fn == 0) AtInit(p, port);
    if (fn == 1) AtPerkClips(p, port);
    if (fn == 2) AtEntryTail(p, port);
    if (fn == 3) AtOnExit(p, next, port);
    if (fn == 4) AtlInit(l, port);
    if (fn == 5) gotRet = AtlCheckTransitions(l, g, port);
    std::memcpy(c.proc, p.b, sizeof p.b), std::memcpy(c.local, l.b, sizeof l.b);
    static const char* names[] = {"vf10 0x1298260", "vf21 0x1298c00", "vf22 0x1298e20", "vf13 0x12987a0", "Local vf10 0x12a27e0", "Local CheckTransitions 0x12a2a90"};
    k.eq_bytes({c.proc, sizeof wantP}, wantP, names[fn], i);
    k.eq_bytes({c.local, sizeof wantL}, wantL, "Local bytes", i);
    k.eq_bytes({c.graph, sizeof wantG}, wantG, "graph bytes", i);
    k.eq_bytes({c.msg, sizeof wantM}, wantM, "message bytes", i);
    k.eq_bytes({c.mover, sizeof wantMover}, wantMover, "mover bytes", i);
    k.eq_bytes(c.log[1], c.log[0], "engine calls", i);
    if (fn == 5) k.eq_u32(gotRet, wantRet, "CheckTransitions result", i);
  }
  return k.report();
}
