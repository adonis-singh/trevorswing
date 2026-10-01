// Oracle test of the HeroStateScaledAnimToLedge processor entry (port/state/scaled_ledge.cpp): the originals
// 0x121cd20 (target basis), 0x121cc80 (world target), 0x121c520 (clip setup) and 0x121bc90 (OnEnter) from
// Spider-Man2.exe with the real vtable (0x5446570, or HeroStateSprintMount's 0x5459d58 in a quarter of the cases)
// and the math running for real, and the LedgePath base OnEnter,
// entity/component lookups, clip and config reads, bone sampling, root motion, graph and event calls patched to
// logging stubs. The port runs on a copy of the same processor with a ScaledLedgeWorld that logs the same way.
// Compares the returned matrices, the whole 0x2d8-byte processor and the call logs, on random states.
// Needs the game files. Usage: state_scaled_ledge_enter_oracle <recordings> <test set> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/state_scaled_ledge.h"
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
float pick(Rng& r, float lo, float hi) { return r.chance(3) ? ext(r) : r.uni(lo, hi); }
float near(Rng& r, float at, float lo, float hi) {
  if (r.chance(10)) return at;
  if (r.chance(5)) return std::nextafter(at, r.chance(50) ? INFINITY : -INFINITY);
  return pick(r, lo, hi);
}

enum Call : uint32_t {
  kBase, kResolve, kAdjust, kClip, kConfig, kSample, kPos, kRoot, kDone, kActivate, kReset, kVar, kStart, kWarp,
  kRate, kFlags, kFlags2, kCb, kEvent
};

struct Ctx {
  std::vector<uint8_t> log[2];
  alignas(16) uint8_t cache[0x100] = {}, graph[0x40] = {}, ent[0x100] = {}, comp[0x40] = {}, clip[0x410] = {};
  alignas(16) uint8_t resw[0x10] = {};
  const void* compVt[0x10] = {};
  const void* evVt[0x10] = {};
  void* actor[1] = {};
  Mat4 actorMat{}, sample[2]{}, identity{};
  const void* cls = nullptr;
  bool resolve = false, hasComp = false, f9 = false, adj = false, hasClip = false, hasResw = false;
  Vec3 padd{}, pdir{}, apos{}, root{};
  uint32_t h = 0, fxType = 0, handle2 = 0;
  uint64_t fxId = 0, path = 0;
  float reswTime = 0, clipLen = 0;
  uint32_t cfgHash[5] = {0x430d2232, 0x4ca735f3, 0x3425fd39, 0x2bb08463, 0xafea2dde};
  float cfg[5] = {};
  int sampleN[2] = {};
} c;

void put_bytes(int who, const void* p, size_t n) {
  auto* b = static_cast<const uint8_t*>(p);
  c.log[who].insert(c.log[who].end(), b, b + n);
}
template <class T>
void val(int who, T v) {
  put_bytes(who, &v, sizeof v);
}
void call(int who, Call k) { val(who, uint32_t(k)); }
void need(bool ok) {
  if (!ok) std::abort();
}
float config(uint32_t hash) {
  for (int i = 0; i < 5; ++i)
    if (c.cfgHash[i] == hash) return c.cfg[i];
  std::abort();
}
void adjust(Vec3* point, Vec3* dir) {
  point->x += c.padd.x, point->y += c.padd.y, point->z += c.padd.z;
  *dir = c.pdir;
}

// The original's side.
MSABI void s_base(void*, const void*) { call(1, kBase); }
MSABI void* s_resolve(const uint64_t* h) {
  need(*h == c.path);
  call(1, kResolve);
  return c.resolve ? c.ent : nullptr;
}
MSABI void* s_comp(void* list, const void* cls) {
  need(cls == c.cls && (list == c.ent + 0x80 || list == c.ent + 0x58));
  return c.hasComp ? c.comp : nullptr;
}
MSABI bool s_f9b220(void* comp, int k) {
  need(comp == c.comp && k == 9);
  return c.f9;
}
MSABI bool s_vf58(void* comp) {
  need(comp == c.comp);
  return c.adj;
}
MSABI void s_vf60(void* comp, Vec3* point, Vec3* dir) {
  need(comp == c.comp);
  call(1, kAdjust);
  adjust(point, dir);
}
MSABI uint32_t* s_cliphandle(void* graph, uint32_t* out, uint32_t anim, uint64_t z) {
  need(graph == c.graph && z == 0);
  call(1, kClip), val(1, anim);
  *out = c.h;
  return out;
}
MSABI void* s_lookup(void*, uint32_t h) {
  need(h == c.h || h == c.handle2);
  return c.hasClip ? c.clip : nullptr;
}
MSABI void* s_cfgbegin(void* ctx, void*, void* clip) {
  need(clip == c.clip);
  return ctx;
}
MSABI void* s_reswing(void*, uint32_t hash) {
  need(hash == 0xc2b52c3b);
  return c.hasResw ? c.resw : nullptr;
}
MSABI void s_nop(void*) {}
MSABI void* s_evctor(uint8_t* ev) {
  const void* vt = c.evVt;
  std::memcpy(ev, &vt, 8);
  std::memcpy(ev + 0x138, &c.fxType, 4);
  std::memcpy(ev + 0x164, &c.fxId, 8);
  return ev;
}
MSABI void s_abort() { std::abort(); }
MSABI float s_config(void*, uint32_t hash) {
  call(1, kConfig), val(1, hash);
  return config(hash);
}
MSABI void* s_zero() { return nullptr; }
MSABI Mat4* s_sample(void* clip, Mat4* out, void*, float t, uint32_t bone, void*) {
  need(clip == c.clip && bone == 0xbc899af4);
  call(1, kSample), val(1, t);
  *out = c.sample[c.sampleN[1]++ & 1];
  return out;
}
MSABI const Vec3* s_pos(void*) {
  call(1, kPos);
  return &c.apos;
}
MSABI void s_root(void* graph, uint32_t h, uint8_t* out) {
  need(graph == c.graph && h == c.h);
  call(1, kRoot);
  std::memcpy(out + 0x14, &c.root, 12);
}
MSABI void s_done(void* graph, uint32_t h) {
  need(graph == c.graph && h == c.h);
  call(1, kDone);
}
MSABI void s_activate(void* x, void* ent) {
  need(x == c.graph + 8);
  call(1, kActivate), val(1, uint8_t(ent != nullptr));
}
MSABI void s_reset(void* graph, uint64_t z) {
  need(graph == c.graph && z == 0);
  call(1, kReset);
}
MSABI void s_var(void* graph, uint32_t hash, float v) {
  need(graph == c.graph);
  call(1, kVar), val(1, hash), val(1, v);
}
MSABI uint32_t* s_request(void* graph, uint32_t* out, uint32_t anim, uint64_t a, float b, uint64_t d) {
  need(graph == c.graph && a == 0 && b == -1.0f && d == 0);
  call(1, kStart), val(1, anim);
  *out = c.handle2;
  return out;
}
MSABI void s_warp(void*, void*, void* clip, uint64_t a, uint64_t b) {
  need(a == 0 && b == 0);
  call(1, kWarp), val(1, uint8_t(clip != nullptr));
}
MSABI void s_rate(void* graph, float rate, uint64_t z) {
  need(graph == c.graph && z == 0);
  call(1, kRate), val(1, rate);
}
MSABI void s_flags(void*, int k) {
  need(k == 1);
  call(1, kFlags);
}
MSABI void s_flags2(void*, int a, int b, int d) {
  need((a & 0xff) == 1 && (b & 0xff) == 1 && (d & 0xff) == 1);
  call(1, kFlags2);
}
MSABI void s_cb(void*, void*) { call(1, kCb); }
MSABI uint32_t* s_id(void*, uint32_t* out) {
  *out = 0x1234;
  return out;
}
MSABI void s_event() { call(1, kEvent); }

struct Port final : ScaledLedgeWorld {
  Mat4 ActorMatrix() override { return c.actor[0] ? c.actorMat : c.identity; }
  Vec3 ActorPosition() override {
    call(0, kPos);
    return c.apos;
  }
  bool PathAdjust(Vec3& point, Vec3& dir) override {
    call(0, kResolve);
    if (!c.resolve || !c.hasComp) return false;
    call(0, kAdjust);
    adjust(&point, &dir);
    return true;
  }
  void PathFlags(bool* flag9, bool* adjust) override {
    call(0, kResolve);
    const bool on = c.resolve && c.hasComp;
    *flag9 = on && c.f9;
    *adjust = on && c.adj;
  }
  void LedgePathOnEnter(const ScaledLedgeData&) override { call(0, kBase); }
  bool Clip(uint32_t anim) override {
    call(0, kClip), val(0, anim);
    return c.hasClip;
  }
  float ClipLength() override { return c.clipLen; }
  bool Reswing(float* time, uint32_t* fxType, uint64_t* fxId) override {
    if (!c.hasResw) return false;
    *time = c.reswTime, *fxType = c.fxType, *fxId = c.fxId;
    return true;
  }
  float Config(uint32_t hash) override {
    call(0, kConfig), val(0, hash);
    return config(hash);
  }
  Mat4 SampleBone(float t) override {
    call(0, kSample), val(0, t);
    return c.sample[c.sampleN[0]++ & 1];
  }
  Vec3 RootMotion() override {
    call(0, kRoot);
    return c.root;
  }
  void ClipDone() override { call(0, kDone); }
  void Activate() override { call(0, kActivate), val(0, uint8_t(c.resolve)); }
  void GraphReset() override { call(0, kReset); }
  void GraphVar(uint32_t hash, float v) override { call(0, kVar), val(0, hash), val(0, v); }
  void StartClip(uint32_t anim, float rate) override {
    call(0, kStart), val(0, anim);
    call(0, kWarp), val(0, uint8_t(c.hasClip));
    call(0, kRate), val(0, rate);
  }
  void Enter() override { call(0, kFlags), call(0, kFlags2); }
  void Callbacks() override { call(0, kCb), call(0, kEvent); }
};

Vec3 rand_dir(Rng& r) {
  if (r.chance(3)) return {ext(r), ext(r), ext(r)};
  if (r.chance(3)) return {0.0f, r.chance(50) ? 0.0f : r.uni(-1, 1), 0.0f};
  const float a = r.uni(-3.2f, 3.2f);
  return {std::cos(a), pick(r, -0.3f, 0.3f), std::sin(a)};
}
Vec3 rand_vec(Rng& r, float lo, float hi) { return {pick(r, lo, hi), pick(r, lo, hi), pick(r, lo, hi)}; }
Mat4 rand_pose(Rng& r, float span) {
  const float yaw = r.uni(-3.2f, 3.2f), pitch = r.chance(50) ? 0.0f : r.uni(-0.5f, 0.5f);
  const float cy = std::cos(yaw), sy = std::sin(yaw), cp = std::cos(pitch), sp = std::sin(pitch);
  Mat4 m{{{cy, 0, -sy, 0}, {sy * sp, cp, cy * sp, 0}, {sy * cp, -sp, cy * cp, 0}, {0, 0, 0, 1}}};
  m.r[3] = {r.uni(-span, span), r.uni(-span, span), r.uni(-span, span), 1};
  if (r.chance(5)) m.r[r.next() % 4].x = ext(r);
  if (r.chance(3)) m.r[r.next() % 3] = {0, 0, 0, 0};
  return m;
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 100000;
  ts::Checker k{"state_scaled_ledge_enter_oracle"};
  Rng r(1);

  const struct {
    uint64_t rva;
    const void* fn;
  } stubs[] = {
      {0x12182b0, (const void*)&s_base},     {0x34d2d20, (const void*)&s_resolve},
      {0x29bd860, (const void*)&s_comp},     {0x29bea20, (const void*)&s_comp},
      {0xf9b220, (const void*)&s_f9b220},    {0x28ce180, (const void*)&s_cliphandle},
      {0x28b6720, (const void*)&s_lookup},   {0x3256630, (const void*)&s_cfgbegin},
      {0x3256da0, (const void*)&s_reswing},  {0x20defa0, (const void*)&s_evctor},
      {0x309fe10, (const void*)&s_abort},    {0x30a38f0, (const void*)&s_abort},
      {0x20ed710, (const void*)&s_nop},      {0x20dfc10, (const void*)&s_nop},
      {0x3256e90, (const void*)&s_config},   {0x2af4760, (const void*)&s_zero},
      {0x28da300, (const void*)&s_sample},   {0x29ba760, (const void*)&s_pos},
      {0x28cbd40, (const void*)&s_root},     {0x28cc150, (const void*)&s_done},
      {0xf1be40, (const void*)&s_activate},  {0x28cb150, (const void*)&s_reset},
      {0x28cebc0, (const void*)&s_var},      {0x28c7080, (const void*)&s_request},
      {0x32d1340, (const void*)&s_warp},     {0x28ce590, (const void*)&s_rate},
      {0x119e120, (const void*)&s_flags},    {0x119e8f0, (const void*)&s_flags2},
      {0x29b9ef0, (const void*)&s_cb},       {0x29ba730, (const void*)&s_id},
      {0x2a3eea0, (const void*)&s_event},
  };
  for (const auto& s : stubs) o.exe.patch_jump(s.rva, s.fn);
  c.identity = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
  o.exe.ref<Mat4>(0xa019980) = c.identity;
  c.cls = &o.exe.ref<uint8_t>(0xb1f8b70);
  c.compVt[0x58 / 8] = (const void*)&s_vf58;
  c.compVt[0x60 / 8] = (const void*)&s_vf60;
  const void* cv = c.compVt;
  std::memcpy(c.comp, &cv, 8);
  c.evVt[0x50 / 8] = (const void*)&s_nop;
  c.evVt[0x48 / 8] = (const void*)&s_abort;
  c.evVt[0x38 / 8] = (const void*)&s_abort;
  const uint8_t* const vtables[2] = {&o.exe.ref<uint8_t>(0x5446570), &o.exe.ref<uint8_t>(0x5459d58)};
  const ScaledLedgeClass* const classes[2] = {&kScaledAnimToLedgeClass, &kSprintMountClass};
  int n_sprint = 0;
  void* graph = c.graph;
  std::memcpy(c.cache + 0x50, &graph, 8);
  void* g8 = c.graph + 8;
  std::memcpy(c.cache + 0xa8, &g8, 8);

  auto o_basis = o.fn<MSABI Mat4* (*)(void*, Mat4*)>(0x121cd20);
  auto o_world = o.fn<MSABI Mat4* (*)(void*, Mat4*)>(0x121cc80);
  auto o_clip = o.fn<MSABI void (*)(void*)>(0x121c520);
  auto o_enter = o.fn<MSABI void (*)(void*, const void*)>(0x121bc90);

  static ScaledLedgeProc s0, pe, pp;
  static LedgeRef ledge;
  ScaledLedgeData d;
  int n_away = 0, n_short = 0, n_adjust = 0, n_local = 0, n_clip = 0, n_sample = 0, n_start = 0, n_scale = 0;
  int n_b05 = 0, n_b1e4 = 0;
  for (int i = 0; i < n; ++i) {
    // Ledge, actor and the lookups.
    std::memset(&ledge, 0, sizeof ledge);
    ledge.point = {r.uni(-100, 100), r.uni(-10, 60), r.uni(-100, 100)};
    if (r.chance(2)) ledge.point.x = ext(r);
    ledge.normal = rand_dir(r);
    c.path = r.next();
    std::memcpy(ledge.handle, &c.path, 8);
    c.actorMat = rand_pose(r, 1);
    const float dist = r.chance(10) ? r.uni(0, 0.06f) : r.uni(0, 6);
    const float da = r.uni(-3.2f, 3.2f);
    c.actorMat.r[3] = {ledge.point.x + dist * std::cos(da), ledge.point.y - pick(r, -1, 3),
                       ledge.point.z + dist * std::sin(da), 1};
    if (r.chance(3)) c.actorMat.r[3].x = ledge.point.x, c.actorMat.r[3].z = ledge.point.z;
    c.actor[0] = r.chance(10) ? nullptr : &c.actorMat;
    c.apos = r.chance(80) ? Vec3{c.actorMat.r[3].x, c.actorMat.r[3].y, c.actorMat.r[3].z} : rand_vec(r, -100, 100);
    c.resolve = r.chance(80);
    c.hasComp = r.chance(80);
    c.f9 = r.chance(50);
    c.adj = r.chance(50);
    uint16_t w88 = r.chance(50) ? 0 : uint16_t(1 + r.next() % 4);
    std::memcpy(c.ent + 0x88, &w88, 2);
    c.padd = rand_vec(r, -1, 1);
    c.pdir = rand_dir(r);
    // Clip and config.
    c.h = uint32_t(r.next()), c.handle2 = uint32_t(r.next());
    c.hasClip = r.chance(95);
    c.clipLen = pick(r, 0, 3);
    std::memcpy(c.clip + 0x400, &c.clipLen, 4);
    c.hasResw = r.chance(50);
    c.reswTime = pick(r, -0.5f, 2);
    std::memcpy(c.resw + 8, &c.reswTime, 4);
    c.fxType = uint32_t(r.next()), c.fxId = r.next();
    for (float& f : c.cfg) f = r.chance(20) ? -1.0f : pick(r, 0, 2.5f);
    if (r.chance(20)) c.cfg[3] = near(r, 1e-4f, -1, 1);
    c.sample[0] = rand_pose(r, 2), c.sample[1] = rand_pose(r, 2);
    c.root = r.chance(5) ? Vec3{0, 0, 0} : rand_vec(r, -4, 4);

    // The processor.
    for (size_t b = 0x100; b < sizeof s0; ++b) reinterpret_cast<uint8_t*>(&s0)[b] = uint8_t(r.next());
    std::memset(s0.base, 0, sizeof s0.base);
    const int cls = r.chance(25) ? 1 : 0;
    n_sprint += cls;
    std::memcpy(s0.base, &vtables[cls], 8);
    void* actorp = c.actor;
    std::memcpy(s0.base + 0x10, &actorp, 8);
    void* cachep = c.cache;
    std::memcpy(s0.base + 0xf0, &cachep, 8);
    s0.ledge = &ledge;
    s0.pathAdjust = r.chance(60) ? 0 : uint8_t(r.next());
    s0.localTarget = r.chance(50) ? 0 : uint8_t(r.next());
    s0.sampleStart = r.chance(50) ? 0 : uint8_t(r.next());
    s0.scaleRate = r.chance(50) ? 0 : uint8_t(r.next());
    s0.localPos = rand_vec(r, -1, 1);
    s0.localDir = r.chance(30) ? Vec3{-0.0f, -0.0f, -1.0f} : rand_dir(r);
    s0.awayDir = r.chance(60) ? Vec3{r.chance(20) ? -0.0f : 0.0f, 0.0f, r.chance(5) ? NAN : 0.0f} : rand_dir(r);
    s0.boneOff = rand_vec(r, -1, 1);
    s0.grab = rand_vec(r, -0.5f, 0.5f);
    s0.boneInv = rand_pose(r, 2);
    s0.rootLen = pick(r, 0, 5);
    s0.rateScale = pick(r, 0, 2);
    s0.anim = uint32_t(r.next());
    for (size_t b = 0; b < sizeof d; ++b) reinterpret_cast<uint8_t*>(&d)[b] = uint8_t(r.next());
    for (uint8_t* f : {&d.ledgeBasis, &d.activate, &d.scaleRate, &d.f65, &d.f67, &d.f68, &d.grab, &d.f6a})
      *f = r.chance(50) ? 0 : r.chance(50) ? 1 : uint8_t(r.next());
    d.localPos = rand_vec(r, -1, 1);
    d.localDir = r.chance(30) ? Vec3{-0.0f, -0.0f, -1.0f} : rand_dir(r);
    d.rate = pick(r, 0, 2);

    // Exact boundaries: the away-direction length at 0.05, the target distance at 1e-4.
    const int bnd = int(r.next() % 50);
    const float step = r.chance(34) ? -INFINITY : r.chance(50) ? INFINITY : 0.0f;
    if (bnd == 0) {
      s0.pathAdjust = 0, s0.localTarget = 0, s0.awayDir = {0, 0, 0};
      float e = __builtin_bit_cast(float, 0x3d4ccccdu);
      if (step != 0.0f) e = std::nextafter(e, step);
      ledge.point.x = r.chance(50) ? e : -e;
      c.actorMat.r[3].x = 0.0f, c.actorMat.r[3].z = ledge.point.z;
      c.actor[0] = &c.actorMat;
      n_b05++;
    }
    if (bnd == 1) {
      ledge.point = {0, 0, 0};
      const float a = r.uni(-3.2f, 3.2f);
      ledge.normal = {std::cos(a), 0.0f, std::sin(a)};
      s0.localTarget = 1, s0.pathAdjust = 0, s0.localPos = {0, 0, 0}, s0.sampleStart = 0, s0.scaleRate = 1;
      s0.boneOff = {0, 0, 0}, s0.grab = {0, 0, 0};
      c.sample[0].r[3] = c.sample[1].r[3] = {0, 0, 0, 1};
      c.hasClip = true;
      float ax = 1e-4f;
      for (int j = 0; j < 64; ++j) {
        const float dd = Dist({0, 0, 0}, {ax, 0, 0});
        if (dd == 1e-4f) break;
        ax = std::nextafter(ax, dd < 1e-4f ? INFINITY : -INFINITY);
      }
      n_b1e4 += Dist({0, 0, 0}, {ax, 0, 0}) == 1e-4f;
      if (step != 0.0f) ax = std::nextafter(ax, step);
      c.actorMat.r[3] = {ax, 0, 0, 1};
      c.actor[0] = &c.actorMat;
    }

    n_away += !s0.pathAdjust && !s0.localTarget;
    n_adjust += s0.pathAdjust && c.resolve && c.hasComp;
    n_local += s0.localTarget != 0;
    n_short += dist < 0.05f;
    n_clip += c.hasClip;
    n_sample += c.hasClip && c.cfg[3] > 1e-4f;
    n_scale += c.hasClip && s0.scaleRate;

    for (int step = 0; step < 4; ++step) {
      pe = s0, pp = s0;
      for (int who = 0; who < 2; ++who) c.log[who].clear(), c.sampleN[who] = 0;
      Port port;
      Mat4 me{}, mp{};
      if (step == 0) o_basis(&pe, &me), mp = ScaledLedgeTargetBasis(pp, port);
      if (step == 1) o_world(&pe, &me), mp = ScaledLedgeTargetWorld(pp, port);
      if (step == 2) o_clip(&pe), ScaledLedgeClipSetup(pp, *classes[cls], port);
      if (step == 3) {
        o_enter(&pe, &d), ScaledLedgeOnEnter(pp, *classes[cls], d, port);
        n_start++;
      }
      static const char* names[] = {"0x121cd20", "0x121cc80", "0x121c520", "0x121bc90"};
      char what[64];
      std::snprintf(what, sizeof what, "%s matrix", names[step]);
      k.eq_bytes({reinterpret_cast<const uint8_t*>(&mp), sizeof mp}, {reinterpret_cast<const uint8_t*>(&me), sizeof me},
                 what, i);
      std::snprintf(what, sizeof what, "%s processor", names[step]);
      if (std::memcmp(&pp, &pe, sizeof pe))
        for (size_t b = 0; b < sizeof pe; ++b)
          if (reinterpret_cast<uint8_t*>(&pp)[b] != reinterpret_cast<uint8_t*>(&pe)[b]) {
            std::fprintf(stderr, "  case %d: %s first differs at +%#zx\n", i, what, b);
            break;
          }
      k.eq_bytes({reinterpret_cast<const uint8_t*>(&pp), sizeof pp}, {reinterpret_cast<const uint8_t*>(&pe), sizeof pe},
                 what, i);
      std::snprintf(what, sizeof what, "%s calls", names[step]);
      k.eq_bytes(c.log[0], c.log[1], what, i);
    }
  }
  std::fprintf(stderr, "%d cases: %d away-direction targets (%d within 0.05), %d path adjusts, %d local targets, "
               "%d with a clip, %d bone samples, %d rate scales, %d OnEnters, %d as HeroStateSprintMount; boundaries: "
               "%d at 0.05, %d at 1e-4\n",
               n, n_away, n_short, n_adjust, n_local, n_clip, n_sample, n_scale, n_start, n_sprint, n_b05, n_b1e4);
  return k.report();
}
