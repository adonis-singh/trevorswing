// Oracle test of BotStateWallFlop's start (port/bot/wall_flop.cpp, port/bot/wall_flop_node.cpp): the original functions from Spider-Man2.exe beside the ports.
//  - 0x891ec0 (the params constructor, WallFlopParamsInit) on buffers of garbage: every byte it defines is compared (its class crc is asked of the exe's own
//    0x307b620 with the name, the way 0x3f6500 forms it).
//  - 0x892850 (OnEnter, WallFlopEnter) and 0x893080 (WallFlopToLocal) on random states, params, actors, wall matrices and callee answers.
//  REAL (the exe's own code runs): 0x891ec0 with 0x3674cd0 and 0x34d2b30; 0x892850's own code; 0x893080 with 0x3117860 (Mat4 InverseAffine); 0x32e9030,
//  0x32e90c0, 0x32e90b0 (the cache's anim, mover, manager); 0x69acb0 (the hit react component's config value); 0x307b620 (the crc).
//  STUBS (engine services; the same answers for both sides, logging their arguments): 0x32e8060, 0x28a8970, 0x28ce180, 0x28b6720, 0x28f3b50, 0x28d7b40,
//  0x28cc150, 0x29bd7b0, 0x29ba530, 0x69cb80, 0x69cfd0, 0x69ac80, 0x29bd860, 0x29bea20, 0xfde140, 0x28ce990, 0xfdd360, 0x893ce0 (the start: not ported),
//  0x3f6500 (the class info), and the hit react component's vf9.
//  - Compared: the logs, and every byte of the state and of the mover; a NaN is compared as "a NaN".
//  - Not covered: a bot without the hit react component or with a null mover (the exe faults on them).
// Needs the game files. Usage: bot_wallflop_oracle <recordings> <test set> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/bot_react.h"
#include "msm2/wam_graph.h"
#include "oracle.h"

using namespace msm2;
#define MSABI __attribute__((ms_abi))

namespace {
template <class T> void put(uint8_t* at, const T& v) { std::memcpy(at, &v, sizeof v); }
template <class T> T get(const uint8_t* at) {
  T v;
  std::memcpy(&v, at, sizeof v);
  return v;
}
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
  float unit() { return float(next() >> 40) * (1.0f / 16777216.0f); }
  float range(float lo, float hi) { return lo + (hi - lo) * unit(); }
  // A float of every kind a comparison can meet: the function's own thresholds among them.
  float any(float lo, float hi) {
    static const float kSpecial[] = {0.0f, -0.0f, 1.0f, -1.0f, 1e-4f, -1e-4f, 0.5f, 2.0f, 1.0001e-4f, 0.99999e-4f, 1e-30f, -1e-30f};
    const uint64_t k = next() % 16;
    if (k == 0) return std::nanf("");
    if (k < 5) return kSpecial[next() % (sizeof kSpecial / sizeof kSpecial[0])];
    return range(lo, hi);
  }
};
enum Id : uint32_t {
  kNote = 1, kActor, kRequest, kInstance, kInstTag, kInstState, kApply, kHrSet, kHrNormal, kHrSlot, kFind, kTargetTags, kSetTag, kTargetFlag,
};
using W = bot::WallFlopEnv;
constexpr int32_t kLive = 0x1234;

struct Mut {
  alignas(16) uint8_t st[bot::kWallFlopStateSize], mover[0x780];
};
struct Ctx {
  std::vector<uint8_t> log[2];
  Mut m;
  alignas(16) uint8_t actor[0x100] = {}, xf[0x90] = {}, wall[0x40] = {}, wallXf[0x40] = {}, cache[0x140] = {}, anim[0x100] = {}, manager[0xe00] = {};
  alignas(16) uint8_t inst[0x400] = {}, tagObj[0x40] = {}, hitReact[0x360] = {}, config[0x100] = {}, slotRec[0x2f0] = {}, target[0x20] = {};
  alignas(16) uint8_t obj8[0x40] = {}, vt[0x280] = {}, classInfo[0x20] = {}, params[0x90] = {};
  bool hasWall = true, hasInst = true, hasSlot = true, hasTarget = true;
  int32_t requestHandle = 0;
  uint32_t state[2] = {}, stateCalls[2] = {}, baseWord = 0;
  uint8_t baseByte = 0;
  uint64_t base0 = 0;
} c;
uint32_t canon(float f) {
  uint32_t b;
  std::memcpy(&b, &f, 4);
  return (b & 0x7f800000u) == 0x7f800000u && (b & 0x7fffffu) ? 0x7fc00000u : b;
}
template <class T> void val(int who, T v) {
  auto* b = reinterpret_cast<const uint8_t*>(&v);
  c.log[who].insert(c.log[who].end(), b, b + sizeof v);
}
void valf(int who, float v) { val(who, canon(v)); }
// Which of the case's objects a pointer is.
uint8_t ident(const uint8_t* p) {
  if (!p) return 0;
  if (p == c.hitReact) return 1;
  if (p == c.inst) return 2;
  if (p == c.inst + 0x58) return 3;
  if (p == c.tagObj) return 4;
  if (p == c.anim) return 5;
  if (p == c.actor) return 6;
  if (p == c.target) return 7;
  return 9;
}
// ---- the callees' answers, shared by the original's stubs (who 1) and the port's env (who 0) ----
// BotStateBase's OnEnter writes the base class's fields (+0x7a, +0x80 here: the entry changes them afterwards): the stubs set them to the case's values.
void b_note(int w, uint32_t what, uint32_t arg) {
  val(w, uint32_t(kNote)), val(w, what), val(w, arg);
  if (what == W::kBaseEnter) c.m.st[0x7a] = c.baseByte, put<uint32_t>(c.m.st + 0x80, c.baseWord);
}
const uint8_t* b_actor(int w, uint32_t handle) { return val(w, uint32_t(kActor)), val(w, handle), c.hasWall ? c.wall : nullptr; }
int32_t b_request(int w, bool anim, uint32_t cls, uint32_t z) { return val(w, uint32_t(kRequest)), val(w, uint8_t(anim)), val(w, cls), val(w, z), c.requestHandle; }
uint8_t* b_instance(int w, int32_t handle) { return val(w, uint32_t(kInstance)), val(w, handle), c.hasInst && handle == kLive ? c.inst : nullptr; }
void b_instTag(int w, const uint8_t* object, uint32_t group, uint32_t hash) { val(w, uint32_t(kInstTag)), val(w, ident(object)), val(w, group), val(w, hash); }
uint32_t b_instState(int w, const uint8_t* inst, uint32_t z) {
  val(w, uint32_t(kInstState)), val(w, ident(inst)), val(w, z);
  return c.state[c.stateCalls[w]++ & 1];
}
void b_apply(int w, bool anim, int32_t handle) { val(w, uint32_t(kApply)), val(w, uint8_t(anim)), val(w, handle); }
void b_hrSet(int w, const uint8_t* comp, uint32_t value, uint8_t one) { val(w, uint32_t(kHrSet)), val(w, ident(comp)), val(w, value), val(w, one); }
void b_hrNormal(int w, const uint8_t* comp, const float* v, uint32_t z) {
  val(w, uint32_t(kHrNormal)), val(w, ident(comp)), valf(w, v[0]), valf(w, v[1]), valf(w, v[2]), val(w, z);
}
const uint8_t* b_hrSlot(int w, const uint8_t* comp) { return val(w, uint32_t(kHrSlot)), val(w, ident(comp)), c.hasSlot ? c.slotRec : nullptr; }
uint8_t* b_find(int w, uint8_t kind, bool where, uint32_t key) { return val(w, uint32_t(kFind)), val(w, kind), val(w, uint8_t(where)), val(w, key), c.hasTarget ? c.target : nullptr; }
void b_targetTags(int w, const uint8_t* target, uint32_t z) { val(w, uint32_t(kTargetTags)), val(w, ident(target)), val(w, z); }
void b_setTag(int w, bool anim, uint32_t group, uint32_t value) { val(w, uint32_t(kSetTag)), val(w, uint8_t(anim)), val(w, group), val(w, value); }
void b_targetFlag(int w, bool actor, uint32_t flag) { val(w, uint32_t(kTargetFlag)), val(w, uint8_t(actor)), val(w, flag); }

// ---- the original's stubs ----
MSABI void s_baseEnter(void*, void*) { b_note(1, W::kBaseEnter, 0); }
MSABI void s_start(void*) { b_note(1, W::kStart, 0); }
MSABI const uint8_t* s_actor(const uint32_t* h) { return b_actor(1, *h); }
MSABI int32_t* s_request(const uint8_t* anim, int32_t* out, uint32_t cls, uint32_t z) { return *out = b_request(1, anim == c.anim, cls, z), out; }
MSABI uint8_t* s_instance(void*, int32_t handle) { return b_instance(1, handle); }
MSABI void s_instTag(const uint8_t* object, uint32_t group, uint32_t hash) { b_instTag(1, object, group, hash); }
MSABI uint32_t s_instState(const uint8_t* inst, uint32_t z) { return b_instState(1, inst, z); }
MSABI void s_apply(const uint8_t* anim, int32_t handle) { b_apply(1, anim == c.anim, handle); }
MSABI uint8_t* s_component(const uint8_t* h) {
  if (h != c.obj8 + 0x1c) std::fprintf(stderr, "0x29bd7b0 of an unknown handle\n"), std::abort();
  return c.hitReact;
}
MSABI uint8_t s_isA(void*, void*) { return 1; }
MSABI void s_hrSet(const uint8_t* comp, uint32_t value, uint8_t one) { b_hrSet(1, comp, value, one); }
MSABI void s_hrNormal(const uint8_t* comp, const float* v, uint32_t z) { b_hrNormal(1, comp, v, z); }
MSABI const uint8_t* s_hrSlot(const uint8_t* comp) { return b_hrSlot(1, comp); }
MSABI uint8_t* s_findWide(const uint8_t* where, const uint8_t* key) { return b_find(1, 1, where == c.actor + 0x80, uint32_t(reinterpret_cast<uint64_t>(key) - c.base0)); }
MSABI uint8_t* s_findNarrow(const uint8_t* where, const uint8_t* key) { return b_find(1, 2, where == c.actor + 0x58, uint32_t(reinterpret_cast<uint64_t>(key) - c.base0)); }
MSABI void s_targetTags(const uint8_t* target, uint32_t z) { b_targetTags(1, target, z); }
MSABI void s_setTag(const uint8_t* anim, uint32_t group, uint32_t value) { b_setTag(1, anim == c.anim, group, value); }
MSABI void s_targetFlag(const uint8_t* actor, uint32_t flag) { b_targetFlag(1, actor == c.actor, flag); }
MSABI const uint8_t* s_classInfo() { return c.classInfo; }
MSABI const uint8_t* v_classInfo(void*) { return c.classInfo; }

struct Port final : bot::WallFlopEnv {
  const ts::Oracle* o = nullptr;
  void Note(uint32_t what, uint32_t arg) override { b_note(0, what, arg); }
  const uint8_t* Actor(uint32_t handle) override { return b_actor(0, handle); }
  const uint8_t* DefaultMatrix() override { return o->fn<const uint8_t*>(0xa019980); }
  int32_t Request(uint32_t cls) override { return b_request(0, true, cls, 0); }
  uint8_t* Instance(int32_t handle) override { return b_instance(0, handle); }
  void InstanceTag(const uint8_t* object, uint32_t group, uint32_t hash) override { b_instTag(0, object, group, hash); }
  uint32_t InstanceState(const uint8_t* inst) override { return b_instState(0, inst, 0); }
  void AnimApply(int32_t handle) override { b_apply(0, true, handle); }
  const uint8_t* HitReact() override { return get<const uint8_t*>(c.cache + 0xe8) ? c.hitReact : nullptr; }
  void HitReactSet(const uint8_t* comp, uint32_t value) override { b_hrSet(0, comp, value, 1); }
  void HitReactNormal(const uint8_t* comp, const float* normal) override { b_hrNormal(0, comp, normal, 0); }
  const uint8_t* HitReactSlot(const uint8_t* comp) override { return b_hrSlot(0, comp); }
  uint8_t* Target(bool wide) override { return b_find(0, wide ? 1 : 2, true, 0xb2173d0); }
  void TargetTags(const uint8_t* target) override { b_targetTags(0, target, 0); }
  void SetTag(uint32_t group, uint32_t value) override { b_setTag(0, true, group, value); }
  void TargetFlag(uint32_t flag) override { b_targetFlag(0, true, flag); }
};

void Fill(Rng& r, uint8_t* p, size_t n) {
  for (size_t off = 0; off + 8 <= n; off += 8) put<uint64_t>(p + off, r.next());
}
void Canon(uint8_t* p, size_t n) {
  for (size_t off = 0; off + 4 <= n; off += 4) put<uint32_t>(p + off, canon(get<float>(p + off)));
}
// A transform matrix: mostly a rotation-like 3x3 with a translation, now and then singular, scaled very small or with a NaN.
void Matrix(Rng& r, uint8_t* m) {
  float* f = reinterpret_cast<float*>(m);
  for (int i = 0; i < 16; ++i) f[i] = r.range(-2.0f, 2.0f);
  for (int i : {3, 7, 11}) f[i] = 0.0f;
  f[15] = 1.0f;
  if (r.chance(10)) std::memcpy(f + 4, f, 12);
  if (r.chance(8)) for (int i = 0; i < 12; ++i) f[i] *= 1e-3f;
  if (r.chance(3)) f[r.next() % 16] = std::nanf("");
  if (r.chance(15)) std::memset(f, 0, 48), f[0] = f[5] = f[10] = 1.0f;
}
}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) return std::fprintf(stderr, "usage: bot_wallflop_oracle <recordings> <test set> [cases]\n"), 2;
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
  ts::Checker k{"bot_wallflop_oracle"};
  Rng r(67);
  c.base0 = reinterpret_cast<uint64_t>(o.exe.base);
  const struct {
    uint64_t rva;
    const void* stub;
  } patches[] = {
      {0x32e8060, (const void*)&s_baseEnter}, {0x893ce0, (const void*)&s_start},    {0x28a8970, (const void*)&s_actor},     {0x28ce180, (const void*)&s_request},
      {0x28b6720, (const void*)&s_instance},  {0x28f3b50, (const void*)&s_instTag}, {0x28d7b40, (const void*)&s_instState}, {0x28cc150, (const void*)&s_apply},
      {0x29bd7b0, (const void*)&s_component}, {0x29ba530, (const void*)&s_isA},     {0x69cb80, (const void*)&s_hrSet},      {0x69cfd0, (const void*)&s_hrNormal},
      {0x69ac80, (const void*)&s_hrSlot},     {0x29bd860, (const void*)&s_findWide}, {0x29bea20, (const void*)&s_findNarrow}, {0xfde140, (const void*)&s_targetTags},
      {0x28ce990, (const void*)&s_setTag},    {0xfdd360, (const void*)&s_targetFlag}, {0x3f6500, (const void*)&s_classInfo}};
  for (const auto& p : patches) o.exe.patch_jump(p.rva, p.stub);
  auto o_ctor = o.fn<MSABI void (*)(uint8_t*)>(0x891ec0);
  auto o_enter = o.fn<MSABI void (*)(uint8_t*, const uint8_t*)>(0x892850);
  auto o_local = o.fn<MSABI void (*)(uint8_t*, uint8_t)>(0x893080);
  auto o_crc = o.fn<MSABI uint32_t (*)(const char*, uint32_t)>(0x307b620);
  static Port port;
  port.o = &o;
  put<const void*>(c.vt + 9 * 8, (const void*)&v_classInfo);
  put<const void*>(c.hitReact, c.vt);
  put<const void*>(c.hitReact + 0x310, c.config);
  put<uint32_t>(c.classInfo + 0xc, o_crc("BotStateWallFlop", 0xedb88320u));
  k.eq_u32(wam::Crc32Name("BotStateWallFlop"), get<uint32_t>(c.classInfo + 0xc), "the class crc", 0);
  put<const void*>(c.cache + 0x50, c.anim), put<const void*>(c.cache + 0x98, c.manager), put<const void*>(c.cache + 0xf8, c.m.mover);
  static Mut m0, mO;
  uint64_t stillCases = 0, tagsDiffer = 0, wallCases = 0, defaultCases = 0, slotCases = 0, mode1 = 0, mode2 = 0, noTransform = 0, normalFlat = 0, dotZero = 0;

  // ---- 0x891ec0: the params constructor, on garbage (>= 100,000 cases) ----
  const int nCtor = n < 100000 ? n : 100000;
  for (int i = 0; i < nCtor; ++i) {
    alignas(16) uint8_t a[bot::kWallFlopParamsSize], b[bot::kWallFlopParamsSize];
    Fill(r, a, sizeof a);
    std::memcpy(b, a, sizeof a);
    o_ctor(a);
    bot::WallFlopParamsInit(b);
    // The bytes the constructor leaves: +0x1d .. +0x20, +0x23, +0x8c bits 2 .. 7, +0x8d .. +0x8f.
    for (size_t off : {0x1d, 0x1e, 0x1f, 0x20, 0x23, 0x8d, 0x8e, 0x8f}) a[off] = b[off] = 0;
    a[0x8c] &= 3, b[0x8c] &= 3;
    k.eq_bytes({a, sizeof a}, {b, sizeof b}, "0x891ec0 params constructor", i);
  }

  const auto reset = [&] { c.log[0].clear(), c.log[1].clear(), c.stateCalls[0] = c.stateCalls[1] = 0; };
  const auto same = [&](const char* what, int i) {
    Mut a = c.m, b = mO;
    Canon(reinterpret_cast<uint8_t*>(&a), sizeof a), Canon(reinterpret_cast<uint8_t*>(&b), sizeof b);
    k.eq_bytes({a.st, sizeof a.st}, {b.st, sizeof b.st}, what, i);
    k.eq_bytes({a.mover, sizeof a.mover}, {b.mover, sizeof b.mover}, what, i);
    k.eq_bytes({c.log[0].data(), c.log[0].size()}, {c.log[1].data(), c.log[1].size()}, what, i);
  };
  const auto run = [&](const char* what, int i, auto&& original, auto&& ported) {
    reset();
    original();
    mO = c.m, c.m = m0;
    ported();
    same(what, i);
  };
  for (int i = 0; i < n; ++i) {
    // ---- the case's world ----
    Fill(r, c.actor, sizeof c.actor), Fill(r, c.xf, sizeof c.xf), Fill(r, c.inst, sizeof c.inst), Fill(r, c.config, sizeof c.config);
    Fill(r, c.slotRec, sizeof c.slotRec), Fill(r, c.manager, 0x40), Fill(r, c.m.mover, sizeof c.m.mover), Fill(r, c.m.st, sizeof c.m.st);
    for (size_t off : {0x20, 0x24, 0x28}) put<float>(c.xf + off, r.any(-2.0f, 2.0f));
    put<float>(c.xf + 0x78, r.chance(50) ? r.any(0.2f, 3.0f) : r.any(-1.0f, 1.0f));
    put<const void*>(c.actor, r.chance(88) ? c.xf : nullptr);
    put<uint16_t>(c.actor + 0x88, uint16_t(r.chance(40) ? 0 : r.chance(50) ? 1 : r.next()));
    c.hasWall = r.chance(75), c.hasInst = r.chance(88), c.hasSlot = r.chance(60), c.hasTarget = r.chance(85);
    put<const void*>(c.wall, r.chance(80) ? c.wallXf : nullptr);
    Matrix(r, c.wallXf);
    Matrix(r, o.fn<uint8_t*>(0xa019980));
    put<const void*>(c.hitReact + 0x310, r.chance(80) ? c.config : nullptr);
    put<const void*>(c.cache + 0xe8, c.obj8);
    put<float>(c.manager + 0xd98, r.any(-2.0f, 2.0f));
    put<uint32_t>(c.inst + 4, r.chance(35) ? 0x2000000u : uint32_t(r.next()));
    put<const void*>(c.inst + 0x50, c.tagObj);
    c.inst[0x36c] = uint8_t(r.chance(50) ? 0 : r.chance(50) ? 1 : r.next());
    c.requestHandle = r.chance(85) ? kLive : r.chance(50) ? 0 : int32_t(r.next());
    c.baseByte = uint8_t(r.next()), c.baseWord = uint32_t(r.next());
    c.state[0] = uint32_t(r.next()), c.state[1] = r.chance(40) ? c.state[0] : uint32_t(r.next());

    // ---- 0x892850: OnEnter ----
    uint8_t* p = c.params;
    Fill(r, p, sizeof c.params);
    for (size_t off = 0x24; off < 0x84; off += 4) put<float>(p + off, r.any(-5.0f, 5.0f));
    put<uint32_t>(p + 0x24, r.chance(20) ? 0 : uint32_t(r.next()));
    put<uint32_t>(p + 0x88, r.chance(25) ? 1 : r.chance(25) ? 2 : r.chance(20) ? 0 : r.chance(50) ? 3 : uint32_t(r.next()));
    p[0x8c] = uint8_t(r.next());
    float* normal = reinterpret_cast<float*>(p + bot::kWfNormal);
    if (r.chance(20)) normal[0] = normal[2] = 0.0f;                             // a flat wall: the horizontal normal is 0
    else if (r.chance(15)) normal[2] = r.chance(50) ? normal[0] : -normal[0];     // the two components of equal magnitude
    float* vel = reinterpret_cast<float*>(p + bot::kWfVelocity);
    if (r.chance(35)) for (int j = 0; j < 3; ++j) vel[j] = r.chance(30) ? 0.0f : r.any(-2e-4f, 2e-4f);  // a velocity at the 1e-4 threshold
    if (r.chance(15)) {  // exactly on the threshold and the floats next to it on both sides
      const float t = 1e-4f, edge[3] = {t, std::nextafter(t, 1.0f), std::nextafter(t, 0.0f)};
      const float v = edge[r.next() % 3];
      vel[r.next() % 3] = r.chance(50) ? v : -v;
    }
    put<float>(p + 0x60, r.any(-12.0f, 12.0f));
    uint8_t* s = c.m.st;
    put<const void*>(s + bot::kWsActor, c.actor), put<const void*>(s + bot::kWsCache, c.cache);
    put<uint16_t>(c.actor + 8, uint16_t(r.next())), put<uint32_t>(c.actor + 0xc, uint32_t(r.next()));
    m0 = c.m;
    run("0x892850 OnEnter", i, [&] { o_enter(c.m.st, p); }, [&] { bot::WallFlopEnter(c.m.st, p, port); });
    {
      const uint8_t fl = mO.st[bot::kWsFlags];
      stillCases += fl & 1, dotZero += (fl & 4) != 0, tagsDiffer += c.hasInst && c.state[0] != c.state[1], wallCases += c.hasWall;
      defaultCases += c.hasWall && !get<const uint8_t*>(c.wall), slotCases += c.hasSlot, mode1 += get<uint32_t>(p + 0x88) == 1, mode2 += get<uint32_t>(p + 0x88) == 2;
      noTransform += !get<const uint8_t*>(c.actor), normalFlat += normal[0] == 0.0f && normal[2] == 0.0f;
    }

    // ---- 0x893080 on a state of its own (the velocity only, and all) ----
    Fill(r, c.m.st, sizeof c.m.st);
    Matrix(r, c.m.st + bot::kWsMatrix);
    for (size_t off = 0x138; off < 0x1c8; off += 4) put<float>(c.m.st + off, r.any(-5.0f, 5.0f));
    m0 = c.m;
    const uint8_t all = uint8_t(r.chance(70));
    run("0x893080 to local", i, [&] { o_local(c.m.st, all); }, [&] { bot::WallFlopToLocal(c.m.st, all != 0); });
  }
  std::fprintf(stderr, "%d cases of OnEnter (%d of the constructor); in them: velocity still %llu, forward against the normal %llu, tags differ %llu, wall actor %llu "
               "(default matrix %llu), slot %llu, mode 1 %llu, mode 2 %llu, no transform %llu, flat normal %llu\n",
               n, nCtor, (unsigned long long)stillCases, (unsigned long long)dotZero, (unsigned long long)tagsDiffer, (unsigned long long)wallCases,
               (unsigned long long)defaultCases, (unsigned long long)slotCases, (unsigned long long)mode1, (unsigned long long)mode2, (unsigned long long)noTransform,
               (unsigned long long)normalFlat);
  return k.report();
}
