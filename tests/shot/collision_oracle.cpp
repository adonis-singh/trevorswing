// Oracle test of BasicShotMotion::IssueCollision 0x361a0a0 (port/shot/shot_collision.cpp, msm2/shot_motion.h) on random motions, shots, travel vectors,
// radii and callee answers. The original runs from Spider-Man2.exe; the shot lookup 0x29bd7b0, the request calls (0x2bcdf60, 0x2bd6ef0, 0x2bd7510,
// 0x2bd6b90), Coll_IssueRay 0x2c006d0, Coll_IssueSweep 0x2c00900, 0x362a770 and the vtable calls (motion +0x168 / +0xe0 / +0x140 / +0x1c0 / +0x1c8, shot
// +0xc8) are logging stubs. Compares the call logs (arguments by bits), the motion's bytes. Needs the game files.
// Usage: shot_collision_oracle <recordings> <test set> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/shot_motion.h"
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
// Interesting floats: zeros, the 1e-4 gate and its neighbours, ordinary, huge, infinities, NaNs with different payloads and signs.
float pick(Rng& r) {
  static const uint32_t k[] = {0x0,        0x80000000, 0x38d1b717, 0x38d1b716, 0x38d1b718, 0xb8d1b717, 0x3f800000, 0xbf800000, 0x7f800000,
                               0xff800000, 0x7fc00000, 0x7fc00001, 0xffc00002, 0x7f7fffff, 0x00000001, 0x34000000, 0x3727c5ac, 0x7e967699};
  switch (r.next() % 8) {
    case 0: return bits(k[r.next() % (sizeof k / sizeof *k)]);
    case 1: return r.uni(-1e-3f, 1e-3f);
    case 2: return r.uni(-1e-4f, 1e-4f);
    default: return r.uni(-100.0f, 100.0f);
  }
}
Vec3 pickv(Rng& r) { return {pick(r), pick(r), pick(r)}; }
// A vector whose components are mostly ordinary but sometimes special (so most cases reach the later branches).
Vec3 mostly(Rng& r) {
  Vec3 v = {r.uni(-50, 50), r.uni(-50, 50), r.uni(-50, 50)};
  if (r.chance(30)) v.x = pick(r);
  if (r.chance(30)) v.y = pick(r);
  if (r.chance(30)) v.z = pick(r);
  return v;
}

// Travel vectors on the 1e-4 gate of the squared length: where the two sum orders disagree on the gate, and where it is equal to the gate.
void boundaryPool(Rng& r, std::vector<Vec3>& differ, std::vector<Vec3>& equal) {
  const sf eps = FloatFromBits(0x38d1b717);
  for (int t = 0; t < 4000000 && (differ.size() < 300 || equal.size() < 300); ++t) {
    double d[3] = {r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)};
    const double n = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (n < 0.1) continue;
    for (int k = -8; k <= 8; ++k) {
      const double sc = 0.01 * (1.0 + k * 3e-8) / n;
      const Vec3 v = {float(d[0] * sc), float(d[1] * sc), float(d[2] * sc)};
      const sf a = sf(v.x) * sf(v.x), b = sf(v.y) * sf(v.y), e = sf(v.z) * sf(v.z);
      const sf q1 = (a + b) + e, q2 = a + (b + e);
      if (q1 == eps) equal.push_back(v);
      else if ((q1 > eps) != (q2 > eps)) differ.push_back(v);
    }
  }
}

// Aim vectors whose robust length is on the 1e-4 gate where two sum orders of the squares disagree.
void aimPool(Rng& r, std::vector<Vec3>& out) {
  const sf eps = FloatFromBits(0x38d1b717);
  for (int t = 0; t < 4000000 && out.size() < 300; ++t) {
    double d[3] = {r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)};
    const double n = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (n < 0.1) continue;
    for (int k = -8; k <= 8; ++k) {
      const double sc = 1e-4 * (1.0 + k * 3e-8) / n;
      const Vec3 v = {float(d[0] * sc), float(d[1] * sc), float(d[2] * sc)};
      const sf m = fmax_sse(fabs_bits(sf(v.x)), fmax_sse(fabs_bits(sf(v.z)), fabs_bits(sf(v.y))));
      const sf s = sf(1.0f) / m;
      const sf xs = sf(v.x) * s, ys = sf(v.y) * s, zs = sf(v.z) * s;
      const sf l1 = sqrt_ss((xs * xs + ys * ys) + zs * zs) * m, l2 = sqrt_ss(xs * xs + (ys * ys + zs * zs)) * m;
      const sf l3 = sqrt_ss((zs * zs + ys * ys) + xs * xs) * m;
      if ((l1 > eps) != (l2 > eps) || (l1 > eps) != (l3 > eps)) out.push_back(v);
    }
  }
}

enum Call : uint32_t { kShot = 1, kTravel, kInit, kOwner, kFilter, kPredict, kVf56, kVf57, kRay, kSweep, kCommit, kExclRel, kReqRel, kExtra };
struct Ctx {
  std::vector<uint8_t> log[2];
  alignas(16) uint8_t motion[0x240] = {}, shot[0x100] = {}, request[0x20] = {}, shotVt[0x40 * 8] = {}, motionVt[0x40 * 8] = {};
  Vec3 travel, predict, scrib56a, scrib56b, scrib57a, scrib57b, extra;
  bool scrib56, scrib57;
  uint64_t owner;
  uint32_t handles[8];
  int hi[2];
  const uint8_t* exeBase;
} c;
template <class T> void val(int who, T v) {
  auto* b = reinterpret_cast<const uint8_t*>(&v);
  c.log[who].insert(c.log[who].end(), b, b + sizeof v);
}
void vec(int who, const void* p) {
  float f[3];
  std::memcpy(f, p, 12);
  for (float x : f) val(who, std::bit_cast<uint32_t>(x));
}
template <class T> T ld(const uint8_t* p) {
  T v;
  std::memcpy(&v, p, sizeof v);
  return v;
}
template <class T> void put(uint8_t* at, const T& v) { std::memcpy(at, &v, sizeof v); }

MSABI void* s_shot(void* p) {
  if (p != c.motion + 0x4c) std::abort();
  return val(1, kShot), c.shot;
}
MSABI void* s_init(void* r) {
  if (r == nullptr) std::abort();
  return val(1, kInit), r;
}
MSABI void s_commit(void*) { val(1, kCommit); }
MSABI void s_exclRel(void*) { val(1, kExclRel); }
MSABI void s_reqRel(void*) { val(1, kReqRel); }
MSABI float* s_travel(void* self, float* tmp) {
  if (self != c.motion) std::abort();
  val(1, kTravel);
  std::memcpy(tmp, &c.travel, 12);
  return tmp;
}
MSABI uint64_t s_owner(void* shot) {
  if (shot != c.shot) std::abort();
  return val(1, kOwner), c.owner;
}
MSABI void s_filter(void* self, void*, uint64_t owner) {
  if (self != c.motion) std::abort();
  val(1, kFilter), val(1, owner);
}
MSABI void s_predict(void* self, const float* from, float* out, float dt) {
  if (self != c.motion) std::abort();
  val(1, kPredict), vec(1, from), val(1, std::bit_cast<uint32_t>(dt));
  std::memcpy(out, &c.predict, 12);
}
MSABI void s_vf56(void*, float* from, float* end) {
  val(1, kVf56), vec(1, from), vec(1, end);
  if (c.scrib56) std::memcpy(from, &c.scrib56a, 12), std::memcpy(end, &c.scrib56b, 12);
}
MSABI void s_vf57(void*, float* p) {
  val(1, kVf57), vec(1, p);
  if (c.scrib57) std::memcpy(p, c.hi[1] % 2 ? &c.scrib57a : &c.scrib57b, 12);
}
MSABI uint32_t* s_ray(void* world, uint32_t* out, void* req, const float* from, const float* to, uint64_t a6, uint64_t kind, const char* name) {
  (void)world, (void)req;
  if (std::strcmp(name, "void __cdecl BasicShotMotion::IssueCollision(float)") != 0) std::abort();
  val(1, kRay), vec(1, from), vec(1, to), val(1, uint8_t(a6)), val(1, uint8_t(kind));
  *out = c.handles[c.hi[1]++ & 7];
  return out;
}
MSABI uint32_t* s_sweep(void* world, uint32_t* out, void* req, const float* from, const float* to, uint64_t radius, uint64_t kind, const char* name) {
  (void)world, (void)req;
  if (std::strcmp(name, "void __cdecl BasicShotMotion::IssueCollision(float)") != 0) std::abort();
  val(1, kSweep), vec(1, from), vec(1, to), val(1, uint32_t(radius)), val(1, uint8_t(kind));
  *out = c.handles[c.hi[1]++ & 7];
  return out;
}
MSABI void s_extra(void* self, float* out, float len, void* shot, uint8_t flag) {
  if (self != c.motion || shot != c.shot) std::abort();
  val(1, kExtra), val(1, std::bit_cast<uint32_t>(len)), val(1, flag);
  std::memcpy(out, &c.extra, 12);
}

struct Port final : CollisionEnv {
  const ShotLook& Shot() override { return val(0, kShot), *reinterpret_cast<const ShotLook*>(c.shot); }
  Vec3 Travel() override { return val(0, kTravel), c.travel; }
  void RequestInit() override { val(0, kInit); }
  uint64_t ShotOwner() override { return val(0, kOwner), c.owner; }
  void RequestFilter(uint64_t owner) override { val(0, kFilter), val(0, owner); }
  Vec3 PredictEnd(const Vec3& from, float dt) override {
    val(0, kPredict), vec(0, &from), val(0, std::bit_cast<uint32_t>(dt));
    return c.predict;
  }
  void Vf56(Vec3* from, Vec3* end) override {
    val(0, kVf56), vec(0, from), vec(0, end);
    if (c.scrib56) *from = c.scrib56a, *end = c.scrib56b;
  }
  void Vf57(Vec3* p) override {
    val(0, kVf57), vec(0, p);
    if (c.scrib57) *p = c.hi[0] % 2 ? c.scrib57a : c.scrib57b;
  }
  uint32_t IssueRay(const Vec3& from, const Vec3& to) override {
    val(0, kRay), vec(0, &from), vec(0, &to), val(0, uint8_t(0)), val(0, uint8_t(2));
    return c.handles[c.hi[0]++ & 7];
  }
  uint32_t IssueSweep(const Vec3& from, const Vec3& to, float radius) override {
    val(0, kSweep), vec(0, &from), vec(0, &to), val(0, std::bit_cast<uint32_t>(radius)), val(0, uint8_t(2));
    return c.handles[c.hi[0]++ & 7];
  }
  void RequestCommit() override { val(0, kCommit); }
  void ExclusionRelease() override { val(0, kExclRel); }
  void RequestRelease() override { val(0, kReqRel); }
  Vec3 ExtraOffset(float length) override {
    val(0, kExtra), val(0, std::bit_cast<uint32_t>(length)), val(0, uint8_t(1));
    return c.extra;
  }
};
}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
  ts::Checker k{"shot_collision_oracle"};
  Rng r(71);
  c.exeBase = &o.exe.ref<uint8_t>(0);
  const std::pair<uint32_t, const void*> patches[] = {
      {0x29bd7b0, (const void*)&s_shot},     {0x2bcdf60, (const void*)&s_init},    {0x2bd6ef0, (const void*)&s_commit},
      {0x2bd7510, (const void*)&s_exclRel},  {0x2bd6b90, (const void*)&s_reqRel}, {0x2c006d0, (const void*)&s_ray},
      {0x2c00900, (const void*)&s_sweep},    {0x362a770, (const void*)&s_extra}};
  for (auto [a, fn] : patches) o.exe.patch_jump(a, fn);
  auto setv = [](uint8_t* vt, int slot, const void* fn) { put<uint64_t>(vt + slot * 8, uint64_t(fn)); };
  setv(c.motionVt, 0x168 / 8, (const void*)&s_travel);
  setv(c.motionVt, 0xe0 / 8, (const void*)&s_filter);
  setv(c.motionVt, 0x140 / 8, (const void*)&s_predict);
  setv(c.motionVt, 0x1c0 / 8, (const void*)&s_vf56);
  setv(c.motionVt, 0x1c8 / 8, (const void*)&s_vf57);
  setv(c.shotVt, 0xc8 / 8, (const void*)&s_owner);
  auto o_fn = o.fn<MSABI void (*)(void*, float)>(0x361a0a0);
  static Port port;
  std::vector<Vec3> differ, equal;
  boundaryPool(r, differ, equal);
  std::fprintf(stderr, "boundary pool: %zu vectors where the sum orders disagree, %zu on the gate\n", differ.size(), equal.size());
  std::vector<Vec3> aims;
  aimPool(r, aims);
  std::fprintf(stderr, "aim pool: %zu vectors on the extra-length gate where sum orders disagree\n", aims.size());
  alignas(16) static uint8_t mp[sizeof c.motion];
  long raysMain = 0, sweepsMain = 0, extras = 0, early = 0, scribbled = 0;
  for (int i = 0; i < n; ++i) {
    for (auto& l : c.log) l.clear();
    c.hi[0] = c.hi[1] = 0;
    for (auto& h : c.handles) h = uint32_t(r.next());
    c.owner = r.next();
    c.travel = r.chance(30) ? Vec3{0, 0, 0} : r.chance(50) ? mostly(r) : pickv(r);
    if (r.chance(15)) c.travel = {pick(r) * 1e-3f, pick(r) * 1e-3f, pick(r) * 1e-3f};
    if (r.chance(12) && !differ.empty()) c.travel = differ[r.next() % differ.size()];
    if (r.chance(12) && !equal.empty()) c.travel = equal[r.next() % equal.size()];
    c.predict = r.chance(20) ? pickv(r) : mostly(r);
    c.scrib56 = r.chance(30), c.scrib57 = r.chance(30);
    c.scrib56a = mostly(r), c.scrib56b = mostly(r), c.scrib57a = mostly(r), c.scrib57b = mostly(r);
    c.extra = r.chance(20) ? pickv(r) : mostly(r);
    for (uint32_t off = 0; off < sizeof c.motion; off += 8) put<uint64_t>(c.motion + off, r.next());
    for (uint32_t off = 0; off < sizeof c.shot; off += 8) put<uint64_t>(c.shot + off, r.next());
    put<uint64_t>(c.motion, uint64_t(c.motionVt));
    put<uint64_t>(c.shot, uint64_t(c.shotVt));
    auto* m = reinterpret_cast<CollisionMotion*>(c.motion);
    m->flags = r.chance(40) ? uint8_t(r.next() | 1) : uint8_t(r.next() & ~1u);
    m->useExtra = r.chance(60) ? uint8_t(r.next() | 1) : 0;
    m->velocity = r.chance(50) ? Vec3{pick(r) * 1e-4f, pick(r) * 1e-4f, pick(r) * 1e-4f} : r.chance(50) ? mostly(r) : pickv(r);
    if (r.chance(30)) m->velocity = {0, 0, 0};
    m->radius = r.chance(20) ? 0.0f : r.chance(20) ? pick(r) : r.uni(0.0f, 2.0f);
    m->radiusImpact = r.chance(25) ? m->radius : r.chance(20) ? pick(r) : r.uni(0.0f, 3.0f);
    m->extraScale = r.chance(15) ? pick(r) : r.uni(-2.0f, 2.0f);
    auto* sh = reinterpret_cast<ShotLook*>(c.shot);
    sh->position = r.chance(15) ? pickv(r) : mostly(r);
    sh->aim = r.chance(20) ? pickv(r) : r.chance(20) ? Vec3{pick(r) * 1e-4f, pick(r) * 1e-4f, pick(r) * 1e-4f} : mostly(r);
    if (r.chance(10)) sh->aim = {0, 0, 0};
    if (r.chance(15) && !aims.empty()) sh->aim = aims[r.next() % aims.size()];
    std::memcpy(mp, c.motion, sizeof mp);
    const float dt = r.chance(10) ? pick(r) : r.uni(0.0f, 0.05f);
    o_fn(c.motion, dt);
    CollisionMotion pm;
    std::memcpy(&pm, mp, sizeof pm);
    IssueCollision(pm, dt, port);
    std::memcpy(mp, &pm, sizeof pm);
    k.eq_bytes(c.log[0], c.log[1], "0x361a0a0 calls", i);
    k.eq_bytes({mp, sizeof mp}, {c.motion, sizeof c.motion}, "0x361a0a0 motion", i);
    const auto& lg = c.log[1];
    early += lg.size() == 4 && ld<uint32_t>(&lg[0]) == kTravel;
    for (size_t p = 0; p < lg.size();) {
      const uint32_t id = ld<uint32_t>(&lg[p]);
      p += 4;
      switch (id) {
        case kShot: case kInit: case kCommit: case kExclRel: case kReqRel: break;
        case kTravel: break;
        case kOwner: break;
        case kFilter: p += 8; break;
        case kPredict: p += 16; break;
        case kVf56: p += 24; scribbled += c.scrib56; break;
        case kVf57: p += 12; break;
        case kRay: p += 24 + 2; ++raysMain; break;
        case kSweep: p += 24 + 4 + 1; ++sweepsMain; break;
        case kExtra: p += 5; ++extras; break;
        default: std::fprintf(stderr, "bad log id %u at %zu of %zu (case %d)\n", id, p, lg.size(), i); std::abort();
      }
    }
  }
  std::fprintf(stderr, "%d cases: %ld early outs, %ld rays, %ld sweeps (all queries), %ld extra offsets, %ld scribbled\n", n, early, raysMain, sweepsMain,
               extras, scribbled);
  return k.report();
}
