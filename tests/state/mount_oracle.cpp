// Oracle test of the free-run mount 0x1113130, TransitionFreeRun 0x1112f90 and the free-run launch 0x1114e70
// (port/state/mount.cpp) against the original in Spider-Man2.exe, with Normalize, AngleBetween, Mat4_Mul, the
// markup getters and the request data constructors running for real and the engine calls (button cache, mode,
// entity and component lookups, ledge shape, sprint tag, option 0x59, anim check, HeroFreeRunTargeting queries,
// variant lists, Xorshift128, joint matrices, the drop edge 0xf0c660, the markup entity walks 0xf0f250 / 0xf0f0b0,
// RequestTransition) patched to logging stubs. The port runs on the same inputs with a MountWorld that logs the
// same way and builds the request bytes with the same constructors. Compares the result, the TM variant counts,
// TM +0xa98 and the ordered call logs with the request bytes (those the constructors and the callers write), on
// random states: a third each through 0x1113130, 0x1112f90 and 0x1114e70.
// Needs the game files. Usage: state_mount_oracle <recordings> <test set> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/state_mount.h"
#include "oracle.h"
#include "recording.h"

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
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 1e-4f, 1e30f, -1e30f, INFINITY, -INFINITY, NAN};
  return k[r.next() % 10];
}
float pick(Rng& r, float lo, float hi) { return r.chance(2) ? ext(r) : r.uni(lo, hi); }
float near(Rng& r, float at, float lo, float hi) {
  if (r.chance(15)) return at;
  if (r.chance(8)) return std::nextafter(at, r.chance(50) ? INFINITY : -INFINITY);
  return pick(r, lo, hi);
}
uint8_t flagbyte(Rng& r) { return r.chance(50) ? 0 : r.chance(80) ? 1 : uint8_t(r.next()); }

enum Call : uint32_t {
  kMode, kPressed, kConsume, kMarkup, kShape, kSprint, kOption, kAnim, kResult, kTarget, kNext, kVariants,
  kRandom, kRequest, kLaunch, kJoint, kEdge, kHas, kMarkupAnim
};

struct Ctx {
  std::vector<uint8_t> log[2];
  alignas(16) uint8_t tm[0xb20] = {}, cache[0x300] = {}, machine[0xe40] = {}, buttons[0x10] = {};
  alignas(16) uint8_t cfg[0x80] = {}, ent[0x100] = {}, comp[0x140] = {}, shapeRef[0x10] = {}, shape[0x80] = {};
  alignas(16) uint8_t hunter[0x10] = {}, graph[0x10] = {}, actor[0x60] = {}, sprintComp[0x10] = {};
  alignas(16) uint8_t modeObj[0x10] = {}, f1c0[0x10] = {}, dummy[0x40] = {};
  alignas(16) uint8_t tracker[0x60] = {}, ent2[0x100] = {}, comp2[0x140] = {}, ent3[0x100] = {}, comp3[0x140] = {};
  alignas(16) uint8_t amat[0x60] = {};
  alignas(16) MountTarget res{}, target{}, nextT{}, launchT{};
  Mat4 joints[2] = {};
  bool trackEntity = false, trackComp = false, ledgeComp = false, hasLaunch = false, edge = false, has = false;
  uint32_t markupAnim = 0;
  const void* tmVt[0x70] = {};
  const void* machineVt[0x10] = {};
  const void* cls[2] = {};
  int mode = 0;
  bool pressed = false, entity = false, component = false, sprintIt = false, sprintTag = false;
  bool option = false, anim = false, hasRes = false, hasTarget = false, hasNext = false, reqOk[2] = {};
  Vec3 shapeOut{};
  uint8_t var[2][0x14] = {};
  int nvar[2] = {};
  uint32_t rand = 0;
  int nReq[2] = {};
} c;

void put_bytes(int who, const void* p, size_t n) {
  auto* b = static_cast<const uint8_t*>(p);
  c.log[who].insert(c.log[who].end(), b, b + n);
}
template <class T>
void val(int who, T v) {
  put_bytes(who, &v, sizeof v);
}
int g_calls[32];
void call(int who, Call k) {
  val(who, uint32_t(k));
  g_calls[k] += who;
}
void need(bool ok) {
  if (!ok) std::abort();
}
template <class T>
void put(uint8_t* base, size_t off, T v) {
  std::memcpy(base + off, &v, sizeof v);
}
template <class T>
T get(const uint8_t* base, size_t off) {
  T v;
  std::memcpy(&v, base + off, sizeof v);
  return v;
}

// The original's requests: logged as they are; the port's: built twice (stack fill 0x00 / 0xff) and logged with
// the bytes that differ between the two cleared on both sides.
constexpr size_t kSprintSize = 0x8c, kVaultSize = 0xa0;
uint8_t g_mask[2][kVaultSize];
void log_request(int who, int kind, const uint8_t* data) {
  const size_t n = kind ? kVaultSize : kSprintSize;
  uint8_t b[kVaultSize];
  for (size_t i = 0; i < n; ++i) b[i] = g_mask[kind][i] ? data[i] : 0;
  call(who, kRequest), val(who, kind), put_bytes(who, b, n);
}
const MountTarget* query(int who, Call k, bool has, const MountTarget& t) {
  call(who, k), val(who, uint8_t(has));
  return has ? &t : nullptr;
}

ts::Oracle* g_o;
const void* g_vaultCls;
int g_vaults;

// The original's side.
MSABI int s_mode(void* obj) {
  need(obj == c.modeObj);
  call(1, kMode);
  return c.mode;
}
MSABI bool s_pressed(void* b, uint32_t hash, float t, uint64_t r9, uint64_t b20) {
  need(b == c.buttons && hash == 0xd69724b0 && t == 0.3f && (r9 & 0xff) == 0 && (b20 & 0xff) == 0);
  call(1, kPressed);
  return c.pressed;
}
MSABI void s_consume(void* b, uint32_t hash, float t, uint64_t r9, uint64_t b20) {
  need(b == c.buttons && hash == 0xd69724b0 && t == 0.0f && (r9 & 0xff) == 0 && (b20 & 0xff) == 0);
  call(1, kConsume);
}
MSABI void* s_cfg(void*) { return c.cfg; }
MSABI void* s_entity(const uint32_t* d) {
  call(1, kMarkup), val(1, *d);
  if (d == reinterpret_cast<const uint32_t*>(c.tracker + 0x50)) return c.trackEntity ? c.ent2 : nullptr;
  return c.entity ? c.ent : nullptr;
}
void* component(const uint8_t* list, int off, const void* cls) {
  need(cls == c.cls[1]);
  if (list == c.ent + off) return c.component ? c.comp : nullptr;
  if (list == c.ent2 + off) return c.trackComp ? c.comp2 : nullptr;
  need(list == c.ent3 + off);
  return c.ledgeComp ? c.comp3 : nullptr;
}
MSABI void* s_findcomp(void* list, const void* cls) { return component(static_cast<uint8_t*>(list), 0x80, cls); }
MSABI void* s_listcomp(void* list, const void* cls) { return component(static_cast<uint8_t*>(list), 0x58, cls); }
MSABI Vec3* s_shape(void* shape, Vec3* out, float t) {
  need(shape == c.shape);
  call(1, kShape), val(1, t);
  *out = c.shapeOut;
  return out;
}
MSABI void* s_sprintfind(void* comp, const uint8_t* key) {
  need(comp == c.sprintComp && get<void*>(key, 0) == c.sprintComp && get<uint64_t>(key, 8) == 0 &&
       get<uint32_t>(key, 0x10) == 0 && get<uint32_t>(key, 0x14) == 0x83646ce7);
  call(1, kSprint);
  return c.sprintIt ? c.dummy : nullptr;
}
MSABI bool s_sprinttag(void* comp, void* it, const float* p) {
  need(comp == c.sprintComp && it == c.dummy && p[0] == 0.0f && p[1] == 0.4f && p[2] == 0.0f && p[3] == 0.2f &&
       p[4] == 0.2f);
  return c.sprintTag;
}
MSABI bool s_option(void* opts, const uint32_t* id) {
  need((*id & 0xff) == 0x59);
  (void)opts;
  call(1, kOption);
  return c.option;
}
MSABI bool s_anim(void* obj, uint32_t anim) {
  need(obj == c.dummy);
  call(1, kAnim), val(1, anim);
  return c.anim;
}
MSABI const MountTarget* s_result(void* h) {
  need(h == get<void*>(c.cache, 0x240));
  return query(1, kResult, c.hasRes, c.res);
}
MSABI const MountTarget* s_target(void* h, uint64_t a, uint64_t b) {
  need(h == get<void*>(c.cache, 0x240) && (a & 0xff) <= 1 && (b & 0xff) == 1);
  val(1, uint8_t(a));
  return query(1, kTarget, c.hasTarget, c.target);
}
MSABI const MountTarget* s_launch(void* h) {
  need(h == get<void*>(c.cache, 0x240));
  return query(1, kLaunch, c.hasLaunch, c.launchT);
}
MSABI Mat4* s_joint(void* actor, Mat4* out, uint32_t hash) {
  need(actor == c.amat && (hash == 0x6c8e2082 || hash == 0x96811de1));
  call(1, kJoint), val(1, hash);
  *out = c.joints[hash == 0x96811de1];
  return out;
}
MSABI bool s_edge(void* actor, float* dist, float* h, float maxDist, float minHeight) {
  need(actor == c.graph && dist && h && maxDist == 1.0f && minHeight == 0.5f);
  call(1, kEdge);
  return c.edge;
}
MSABI bool s_has(void* comp, uint32_t entity) {
  need(comp == c.comp2);
  call(1, kHas), val(1, entity);
  return c.has;
}
MSABI uint32_t s_markupanim(void* comp, uint32_t entity) {
  need(comp == c.comp2);
  call(1, kMarkupAnim), val(1, entity);
  return c.markupAnim;
}
MSABI const MountTarget* s_next(void* h, uint64_t a) {
  need(h == get<void*>(c.cache, 0x240) && (a & 0xff) == 0);
  return query(1, kNext, c.hasNext, c.nextT);
}
MSABI int s_variants(void* g, uint32_t hash, uint8_t* out, int n) {
  need(g == c.graph && n == 0x14 && (hash == 0xb687045a || hash == 0x51afbda8));
  const int k = hash == 0x51afbda8;
  call(1, kVariants), val(1, hash);
  std::memcpy(out, c.var[k], 0x14);
  return c.nvar[k];
}
MSABI uint32_t s_random() {
  call(1, kRandom);
  return c.rand;
}
MSABI bool s_request(void* m, const void* cls, const uint8_t* data) {
  need(m == c.machine && (cls == c.cls[0] || cls == g_vaultCls));
  const int kind = cls == g_vaultCls;
  log_request(1, kind, data);
  g_vaults += kind;
  return c.reqOk[c.nReq[1]++];
}
MSABI uint64_t* s_handle(uint64_t* out, const uint32_t* id) {
  *out = (uint64_t(*id) << 8) | 0x5a;
  return out;
}
MSABI void* s_resolve(const uint64_t*) { return nullptr; }


// The port's request bytes, as the host builds them: the constructors, then the fields the mount writes.
void build_sprint(const SprintMountRequest& r, uint8_t* d, uint8_t fill) {
  std::memset(d, fill, kVaultSize);
  g_o->fn<MSABI void (*)(void*)>(0x131a140)(d);
  uint64_t h;
  s_handle(&h, &r.entity);
  g_o->fn<MSABI void (*)(void*, uint64_t, float, uint64_t)>(0x12189f0)(d, h, r.t, r.flag);
  g_o->fn<MSABI void (*)(void*, const Vec3*)>(0x121d180)(d, &r.dir);
  g_o->fn<MSABI void (*)(void*, const Vec3*)>(0x121d260)(d, &r.offset);
  d[0x67] = 1;
  d[0x84] = r.markup, d[0x85] = r.animSet;
  put(d, 0x5c, r.cfg28);
  d[0x8a] = r.markup139;
  d[0x86] = r.a, d[0x87] = r.f49, d[0x88] = r.f4a;
  put(d, 0x54, r.anim);
  d[0x60] = 0, d[0x66] = 1;
  d[0x89] = r.b;
  put(d, 0x6c, r.next);
  d[0x64] = r.scaleRate;
  put(d, 0x78, r.lead), put(d, 0x7c, r.exit), put(d, 0x80, r.turn);
}
void build_vault(const VaultRequest& v, uint8_t* d, uint8_t fill) {
  uint8_t base[kVaultSize];
  build_sprint(v.base, base, fill);
  std::memset(d, fill, kVaultSize);
  g_o->fn<MSABI void (*)(void*)>(0x131dbb0)(d);
  g_o->fn<MSABI void (*)(void*, const void*)>(0x131dc80)(d, base);
  put(d, 0x8c, v.animA), put(d, 0x90, v.animB), put(d, 0x94, v.variant);
  if (v.markup) {
    d[0x8b] = v.b8b;
    d[0x9c] |= 1;
    put(d, 0x98, v.f98);
  }
}
template <class R, class B>
void port_request(int kind, const R& r, B build) {
  uint8_t a[kVaultSize];
  build(r, a, 0x00);
  log_request(0, kind, a);
}

MountMarkup& markup_of(const uint8_t* comp, MountMarkup& m) {
  m.facing = comp[0x132];
  void* ref = get<void*>(comp, 0x10);
  void* shape = ref ? get<void*>(static_cast<uint8_t*>(ref), 0) : nullptr;
  m.shape = comp[0x135] && shape && static_cast<uint8_t*>(shape)[0x5f] == 4;
  m.vault = comp[0x136];
  m.b138 = comp[0x138], m.b139 = comp[0x139];
  m.e8 = get<uint32_t>(comp, 0xe8);
  m.a108 = get<uint32_t>(comp, 0x108), m.a10c = get<uint32_t>(comp, 0x10c);
  m.a110 = get<uint32_t>(comp, 0x110), m.a114 = get<uint32_t>(comp, 0x114);
  m.fixedRate = comp[0x12d];
  m.blocks = comp[0x134];
  m.entity = get<uint32_t>(comp, 0x128);
  m.lead = get<uint32_t>(comp, 0x11c), m.exit = get<uint32_t>(comp, 0x120), m.turn = get<uint32_t>(comp, 0x124);
  return m;
}

struct Port final : MountWorld {
  bool LowMode() override {
    if (!get<void*>(c.cache, 0x78)) return false;
    call(0, kMode);
    return c.mode == 0 || c.mode == 1;
  }
  bool Pressed() override {
    call(0, kPressed);
    return c.pressed;
  }
  bool KeepButton() override { return c.machine[0xe38]; }
  void Consume() override { call(0, kConsume); }
  const MountMarkup* Markup(uint32_t entity) override {
    call(0, kMarkup), val(0, entity);
    if (!c.entity || !c.component) return nullptr;
    static MountMarkup m;
    return &markup_of(c.comp, m);
  }
  const MountMarkup* TrackerMarkup() override {
    call(0, kMarkup), val(0, get<uint32_t>(c.tracker, 0x50));
    if (!c.trackEntity || !c.trackComp) return nullptr;
    static MountMarkup m;
    return &markup_of(c.comp2, m);
  }
  bool MarkupHas(const MountMarkup&, uint32_t entity) override {
    call(0, kHas), val(0, entity);
    return c.has;
  }
  uint32_t MarkupAnim(const MountMarkup&, uint32_t entity) override {
    call(0, kMarkupAnim), val(0, entity);
    return c.markupAnim;
  }
  Mat4 ActorMatrix() override { return get<Mat4>(c.amat, 0); }
  Mat4 JointMatrix(uint32_t hash) override {
    call(0, kJoint), val(0, hash);
    return c.joints[hash == 0x96811de1];
  }
  bool DropEdge() override {
    call(0, kEdge);
    return c.edge;
  }
  const MountTarget* HunterLaunch() override { return query(0, kLaunch, c.hasLaunch, c.launchT); }
  Vec3 MarkupShape(float t) override {
    call(0, kShape), val(0, t);
    return c.shapeOut;
  }
  bool SprintTag() override {
    if (!get<void*>(c.actor, 0x50)) return false;
    call(0, kSprint);
    return c.sprintIt && c.sprintTag;
  }
  bool Option59() override {
    call(0, kOption);
    return c.option;
  }
  bool AnimAvailable(uint32_t anim) override {
    call(0, kAnim), val(0, anim);
    return c.anim;
  }
  const MountTarget* HunterResult() override { return query(0, kResult, c.hasRes, c.res); }
  const MountTarget* HunterTarget(bool withFlag42) override {
    val(0, uint8_t(withFlag42));
    return query(0, kTarget, c.hasTarget, c.target);
  }
  const MountTarget* HunterNext() override { return query(0, kNext, c.hasNext, c.nextT); }
  int Variants(uint32_t hash, uint8_t out[0x14]) override {
    const int k = hash == 0x51afbda8;
    call(0, kVariants), val(0, hash);
    std::memcpy(out, c.var[k], 0x14);
    return c.nvar[k];
  }
  uint32_t Random() override {
    call(0, kRandom);
    return c.rand;
  }
  bool RequestVault(const VaultRequest& r) override {
    port_request(1, r, build_vault);
    return c.reqOk[c.nReq[0]++];
  }
  bool RequestSprintMount(const SprintMountRequest& r) override {
    port_request(0, r, build_sprint);
    return c.reqOk[c.nReq[0]++];
  }
};

Vec3 flat_dir(Rng& r) {
  if (r.chance(3)) return {ext(r), ext(r), ext(r)};
  const float a = r.uni(-3.2f, 3.2f);
  return {std::cos(a), r.chance(80) ? 0.0f : r.uni(-0.3f, 0.3f), std::sin(a)};
}
void random_target(Rng& r, MountTarget& t, const Vec3& pos, uint32_t id) {
  for (size_t b = 0; b < sizeof t; ++b) reinterpret_cast<uint8_t*>(&t)[b] = uint8_t(r.next());
  t.entity = uint32_t(r.next());
  t.normal = flat_dir(r);
  static const float marks[] = {2.25f, 1.1f, 0.42f};
  float dy = r.uni(-1.0f, 3.5f);
  if (r.chance(40)) {
    dy = marks[r.next() % 3];
    if (r.chance(40)) dy = std::nextafter(dy, r.chance(50) ? 10.0f : -10.0f);
  }
  t.point = {pos.x + pick(r, -4, 4), pos.y + dy, pos.z + pick(r, -4, 4)};
  if (r.chance(5)) t.point.x = pos.x, t.point.z = pos.z;
  if (r.chance(2)) t.point = {ext(r), ext(r), ext(r)};
  t.t = pick(r, 0, 10);
  t.id = r.chance(60) ? id : uint32_t(r.next());
  t.flag = r.chance(50) ? 0 : 1;
  t.ready = flagbyte(r), t.needPress = r.chance(70) ? 0 : flagbyte(r), t.pressOrAlt = r.chance(70) ? 0 : flagbyte(r);
  t.noVault = flagbyte(r), t.f49 = flagbyte(r), t.f4a = flagbyte(r), t.vaultOk = flagbyte(r);
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  g_o = &o;
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
  ts::Checker k{"state_mount_oracle"};
  Rng r(1);

  const struct {
    uint64_t rva;
    const void* fn;
  } stubs[] = {
      {0x1069280, (const void*)&s_mode},     {0x1056720, (const void*)&s_pressed},
      {0x1056b90, (const void*)&s_consume},  {0x10a06c0, (const void*)&s_cfg},
      {0x28a8970, (const void*)&s_entity},   {0x29bd860, (const void*)&s_findcomp},
      {0x29bea20, (const void*)&s_listcomp}, {0x429df0, (const void*)&s_shape},
      {0x29e1050, (const void*)&s_sprintfind}, {0x29decf0, (const void*)&s_sprinttag},
      {0x3603cd0, (const void*)&s_option},   {0x28cd810, (const void*)&s_anim},
      {0x10a0730, (const void*)&s_result},   {0x10a0920, (const void*)&s_target},
      {0x10a1260, (const void*)&s_next},     {0x32574a0, (const void*)&s_variants},
      {0x307ec20, (const void*)&s_random},   {0x34d2ae0, (const void*)&s_handle},
      {0x34d2d20, (const void*)&s_resolve},  {0x10a11c0, (const void*)&s_launch},
      {0x2b15fe0, (const void*)&s_joint},    {0xf0c660, (const void*)&s_edge},
      {0xf0f250, (const void*)&s_has},       {0xf0f0b0, (const void*)&s_markupanim},
  };
  for (const auto& s : stubs) o.exe.patch_jump(s.rva, s.fn);
  c.cls[0] = &o.exe.ref<uint8_t>(0xb24a1f0);
  c.cls[1] = &o.exe.ref<uint8_t>(0xb1f0c00);
  g_vaultCls = &o.exe.ref<uint8_t>(0xb24a4e0);
  c.tmVt[0x300 / 8] = (const void*)(o.exe.base + 0x1113130);
  c.machineVt[0x50 / 8] = (const void*)&s_request;
  const void* p = c.machineVt;
  std::memcpy(c.machine, &p, 8);
  double& now = o.exe.ref<double>(0xc10e6e0);
  float& g181c = o.exe.ref<float>(0x99c181c);
  const float g181c0 = g181c;
  auto o_mount = o.fn<MSABI bool (*)(void*, const void*, uint64_t, uint64_t, uint64_t)>(0x1113130);
  auto o_freerun = o.fn<MSABI bool (*)(void*, uint64_t, const Vec3*, float, uint64_t, uint64_t)>(0x1112f90);
  auto o_launch = o.fn<MSABI bool (*)(void*, uint64_t, uint64_t, uint64_t, uint64_t, void*, uint64_t)>(0x1114e70);

  // Request masks: the bytes a request built over 0x00 and over 0xff agree on.
  {
    SprintMountRequest sr{};
    VaultRequest vr{};
    uint8_t a[kVaultSize], b[kVaultSize];
    build_sprint(sr, a, 0x00), build_sprint(sr, b, 0xff);
    for (size_t i = 0; i < kVaultSize; ++i) g_mask[0][i] = a[i] == b[i];
    build_vault(vr, a, 0x00), build_vault(vr, b, 0xff);
    for (size_t i = 0; i < kVaultSize; ++i) g_mask[1][i] = a[i] == b[i];
    int m0 = 0, m1 = 0;
    for (size_t i = 0; i < kSprintSize; ++i) m0 += g_mask[0][i];
    for (size_t i = 0; i < kVaultSize; ++i) m1 += g_mask[1][i];
    std::fprintf(stderr, "request bytes compared: sprint %d/%zu, vault %d/%zu\n", m0, kSprintSize, m1, kVaultSize);
  }

  int n_true = 0, n_markup = 0, n_freerun = 0, n_launch = 0, n_launchTrue = 0, n_launchMarkup = 0;
  for (int i = 0; i < n; ++i) {
    std::memset(c.tm, 0, sizeof c.tm);
    p = c.tmVt, put(c.tm, 0, p);
    p = c.graph, put(c.tm, 0x10, p);
    p = c.actor, put(c.tm, 0x48, p);
    p = c.machine, put(c.tm, 0x50, p);
    p = c.buttons, put(c.tm, 0x60, p);
    p = c.cache, put(c.tm, 0x658, p);
    p = c.amat, put(c.graph, 0, p);
    const Vec3 pos{r.uni(-50, 50), r.chance(30) ? 0.0f : r.uni(-5, 30), r.uni(-50, 50)};
    put(c.tm, 0x710, pos);
    put(c.tm, 0x7c0, r.chance(85) ? 0u : uint32_t(r.next()));
    put(c.tm, 0x7c4, r.chance(85) ? 0u : uint32_t(r.next()));
    g181c = r.chance(80) ? g181c0 : pick(r, 0, 0.1f);
    put(c.tm, 0x7d4, near(r, g181c, 0, 1));
    c.tm[0x802] = uint8_t(r.next());
    now = r.uni(0, 1000);
    put(c.tm, 0xa0, r.chance(20) ? now - 0.4 : now - double(pick(r, -1, 2)));
    const bool counted = r.chance(30);
    put(c.tm, 0xb14, counted ? int32_t(r.next() % 6) : -1);
    put(c.tm, 0xb18, counted ? int32_t(r.next() % 6) : -1);
    put(c.tm, 0x700, flat_dir(r));
    put(c.tm, 0x7e8, r.chance(30) ? 0.0f : pick(r, -1, 1));
    c.tm[0x7ff] = uint8_t(r.next());
    put(c.tm, 0xa98, r.chance(20) ? 0.1f : pick(r, -1, 1));
    for (size_t b = 0; b < sizeof c.amat; ++b) c.amat[b] = uint8_t(r.next());
    {
      const Vec3 f = flat_dir(r);
      const Mat4 m{{{f.z, 0, -f.x, 0}, {0, 1, 0, 0}, {f.x, 0, f.z, 0}, {pos.x, pos.y, pos.z, 1}}};
      if (r.chance(95)) std::memcpy(c.amat, &m, sizeof m);
      c.amat[0x5f] = 0;
    }
    for (Mat4& j : c.joints) {
      for (size_t b = 0; b < sizeof j; ++b) reinterpret_cast<uint8_t*>(&j)[b] = uint8_t(r.next());
      if (r.chance(95)) j.r[3] = {pick(r, -0.4f, 0.4f), pick(r, 0, 0.3f), pick(r, -0.4f, 0.4f), 1.0f};
    }
    if (r.chance(5)) c.joints[1].r[3] = c.joints[0].r[3];
    std::memset(c.cache, 0, sizeof c.cache);
    p = c.dummy, put(c.cache, 0x50, p);
    p = r.chance(50) ? (void*)c.modeObj : nullptr, put(c.cache, 0x78, p);
    p = r.chance(15) ? (void*)c.f1c0 : nullptr, put(c.cache, 0x1c0, p);
    p = r.chance(95) ? (void*)c.hunter : nullptr, put(c.cache, 0x240, p);
    p = c.tracker, put(c.cache, 0x250, p);
    put(c.tracker, 0x50, uint32_t(r.next()));
    p = r.chance(80) ? (void*)c.sprintComp : nullptr, put(c.actor, 0x50, p);
    put(c.cfg, 0x28, pick(r, 0, 5));
    c.mode = int(r.next() % 4);
    c.machine[0xe38] = r.chance(30) ? 1 : 0;

    // Target, hunter answers, entity and markup.
    const uint32_t id = uint32_t(r.next());
    MountTarget d;
    random_target(r, d, pos, id);
    random_target(r, c.res, pos, id), random_target(r, c.target, pos, id), random_target(r, c.nextT, pos, id);
    random_target(r, c.launchT, pos, id);
    c.hasRes = r.chance(70), c.hasTarget = r.chance(60), c.hasNext = r.chance(60), c.hasLaunch = r.chance(50);
    c.entity = r.chance(30), c.component = r.chance(70);
    c.trackEntity = r.chance(30), c.trackComp = r.chance(70), c.ledgeComp = r.chance(50);
    c.edge = r.chance(50), c.has = r.chance(80), c.markupAnim = r.chance(40) ? 0u : uint32_t(r.next());
    for (uint8_t* e : {c.ent, c.ent2, c.ent3}) put(e, 0x88, uint16_t(r.chance(50) ? 0 : 1 + r.next() % 3));
    for (uint8_t* comp : {c.comp, c.comp2, c.comp3}) {
      for (size_t b = 0; b < sizeof c.comp; ++b) comp[b] = uint8_t(r.next());
      for (int off : {0x12d, 0x132, 0x134, 0x135, 0x136, 0x138, 0x139}) comp[off] = flagbyte(r);
      for (int off : {0xe8, 0x108, 0x10c, 0x110, 0x114}) put(comp, off, r.chance(40) ? 0u : uint32_t(r.next()));
      if (r.chance(50)) put(comp, 0x128, c.target.entity);
      p = c.shapeRef, put(comp, 0x10, p);
    }
    p = r.chance(85) ? (void*)c.shape : nullptr, put(c.shapeRef, 0, p);
    c.shape[0x5f] = r.chance(70) ? 4 : uint8_t(r.next() % 6);
    c.shapeOut = r.chance(5) ? Vec3{0, pick(r, -1, 1), 0} : Vec3{pick(r, -3, 3), pick(r, -3, 3), pick(r, -3, 3)};

    c.pressed = r.chance(50), c.sprintIt = r.chance(70), c.sprintTag = r.chance(50), c.option = r.chance(20);
    c.anim = r.chance(85);
    for (int v = 0; v < 2; ++v) {
      c.nvar[v] = int(r.next() % 0x15);
      for (int b = 0; b < 0x14; ++b) c.var[v][b] = r.chance(85) ? uint8_t(1 + r.next() % 255) : 0;
    }
    c.rand = uint32_t(r.next());
    c.reqOk[0] = r.chance(70), c.reqOk[1] = r.chance(70);

    const bool a = r.chance(50), b = r.chance(30), alt = r.chance(30);
    const int via = int(r.next() % 3);
    const bool viaFreeRun = via == 1, viaLaunch = via == 2;
    const bool forced = r.chance(30), trackerForced = r.chance(30), needFlagB = r.chance(30), timed = r.chance(50);
    const bool withFlag42 = r.chance(30), withLedge = r.chance(50);
    const bool hasDir = r.chance(80);
    const Vec3 dir = flat_dir(r);
    float maxAngle = r.chance(80) ? 0.785398f : pick(r, 0, 3.2f);
    if (viaFreeRun) c.res = d;
    if (viaFreeRun && r.chance(10)) {
      // The angle limit exactly at the angle to the target.
      const XZ to = NormXZ_MaxZ0X(sf(d.point.x) - pos.x, sf(d.point.z) - pos.z);
      maxAngle = AngleBetween(dir, {float(to.x), 0.0f, float(to.z)});
    }

    for (int who = 0; who < 2; ++who) c.log[who].clear(), c.nReq[who] = 0;
    MountInput in{};
    in.pos = pos;
    in.f700 = get<Vec3>(c.tm, 0x700);
    in.f7e8 = get<float>(c.tm, 0x7e8);
    in.f7ff = c.tm[0x7ff];
    in.f7c0 = get<uint32_t>(c.tm, 0x7c0), in.f7c4 = get<uint32_t>(c.tm, 0x7c4);
    in.f7d4 = get<float>(c.tm, 0x7d4);
    in.f802 = c.tm[0x802];
    in.fa0 = get<double>(c.tm, 0xa0), in.now = now;
    in.g181c = g181c;
    in.cfg28 = get<float>(c.cfg, 0x28);
    in.hunter = get<void*>(c.cache, 0x240);
    in.f1c0 = get<void*>(c.cache, 0x1c0);
    MountState st{get<int32_t>(c.tm, 0xb14), get<int32_t>(c.tm, 0xb18)};

    bool re, rp;
    float a98 = get<float>(c.tm, 0xa98);
    Port port;
    if (viaLaunch) {
      re = o_launch(c.tm, forced, trackerForced, needFlagB, timed, withLedge ? c.ent3 : nullptr, withFlag42);
      MountMarkup lm;
      const MountMarkup* ledge = withLedge && c.ledgeComp ? &markup_of(c.comp3, lm) : nullptr;
      rp = FreeRunLaunch(forced, trackerForced, needFlagB, timed, ledge, withFlag42, in, a98, port);
      n_launch++;
      n_launchTrue += re;
      n_launchMarkup += c.trackEntity && c.trackComp;
    } else if (viaFreeRun) {
      re = o_freerun(c.tm, a, hasDir ? &dir : nullptr, maxAngle, b, alt);
      rp = TransitionFreeRun(a, hasDir ? &dir : nullptr, maxAngle, b, alt, in, st, port);
    } else {
      re = o_mount(c.tm, &d, a, b, alt);
      rp = Mount(d, a, b, alt, in, st, port);
    }

    k.eq_bytes({reinterpret_cast<const uint8_t*>(&rp), 1}, {reinterpret_cast<const uint8_t*>(&re), 1}, "result", i);
    const int32_t counts[2] = {st.sprintVariants, st.walkVariants};
    k.eq_bytes({reinterpret_cast<const uint8_t*>(counts), 8}, {c.tm + 0xb14, 8}, "variant counts", i);
    k.eq_bytes(c.log[0], c.log[1], "calls", i);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&a98), 4}, {c.tm + 0xa98, 4}, "TM +0xa98", i);
    n_true += re;
    n_markup += c.entity && c.component;
    n_freerun += viaFreeRun;
  }
  std::fprintf(stderr, "%d cases (%d through 0x1112f90, %d with a markup): %d true; original calls: requests %d "
               "(%d vault), randoms %d, variants %d, shapes %d, consumes %d\n", n, n_freerun, n_markup, n_true,
               g_calls[kRequest], g_vaults, g_calls[kRandom], g_calls[kVariants], g_calls[kShape],
               g_calls[kConsume]);
  std::fprintf(stderr, "0x1114e70: %d cases (%d with a tracker markup), %d true; original calls: joints %d, drop "
               "edges %d, launch targets %d, markup entities %d, markup anims %d\n", n_launch, n_launchMarkup,
               n_launchTrue, g_calls[kJoint], g_calls[kEdge], g_calls[kLaunch], g_calls[kHas],
               g_calls[kMarkupAnim]);
  return k.report();
}
