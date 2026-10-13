// Oracle test of HomingShotMotion vf53 0x3624b50 (port/shot/homing_step.cpp, msm2/shot_motion.h) on random motions, targets, matrices, shots and callee
// answers. The original runs from Spider-Man2.exe with LinearStep 0x424bc0, Normalize 0x38a3d0, AngleBetween 0x31272c0 and SlerpDir 0x3129880 real; the
// handle lookups (0x28a8970, 0x29bd7b0), 0x28a6300, the component lookups (0x29bd860, 0x29bea20), 0x39c130, 0x2c6e280, 0x362aa10, 0x29ba730, 0x28a4a50 and
// the vtable calls (+0x168, +0x1f0) are logging stubs. Compares the call logs (arguments by bits) and the motion's bytes. Needs the game files.
// Usage: shot_homing_oracle <recordings> <test set> [cases]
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
float pick(Rng& r) {
  static const uint32_t k[] = {0x0,        0x80000000, 0x38d1b717, 0x38d1b716, 0x38d1b718, 0xb8d1b717, 0x3f800000, 0xbf800000, 0x7f800000, 0xff800000,
                               0x7fc00000, 0x7fc00001, 0xffc00002, 0x7f7fffff, 0x00000001, 0x26901d7d, 0x3a83126f, 0x43b40000, 0x42dc0000, 0x41200000, 0x40800000};
  switch (r.next() % 6) {
    case 0: return bits(k[r.next() % (sizeof k / sizeof *k)]);
    case 1: return r.uni(-1e-3f, 1e-3f);
    default: return r.uni(-100.0f, 100.0f);
  }
}
Vec3 mostly(Rng& r, float range) {
  Vec3 v = {r.uni(-range, range), r.uni(-range, range), r.uni(-range, range)};
  if (r.chance(8)) v.x = pick(r);
  if (r.chance(8)) v.y = pick(r);
  if (r.chance(8)) v.z = pick(r);
  return v;
}

enum Call : uint32_t { kTarget = 1, kStamp, kSetStamp, kFindA, kFindB, kBounds, kFrustum, kShot, kOwner, kShotPos, kTravel, kRelease, kAdjust, kOwnerStamp };
struct Ctx {
  std::vector<uint8_t> log[2];
  alignas(16) uint8_t motion[0x3d0] = {}, self[0x40] = {}, actor[0x100] = {}, comp[0x80] = {}, camObj[0x40] = {}, bounds[0x20] = {}, shot[0x10] = {}, owner[0x10] = {},
                      motionVt[0x40 * 8] = {};
  alignas(16) Mat4 matrix;
  uint32_t stamps[8];
  int si[2];
  Vec3 shotPos, travel, scribble;
  bool hasActor, hasComp, hasOwner, inFrustum, scribbleOn, hasMatrix;
  uint64_t frustum[4];
  uint8_t* exeBase;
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

MSABI void* s_target(void* p) {
  if (p != c.motion + 0x328) std::abort();
  return val(1, kTarget), c.hasActor ? c.actor : nullptr;
}
MSABI void s_setStamp(void* self, const uint32_t* p) {
  if (self != c.self) std::abort();
  val(1, kSetStamp), val(1, *p);
}
void* find(const uint8_t* p, uint32_t off, const void* cls, Call id) {
  if (p - off != c.actor || cls != c.exeBase + 0xc2211e0) std::abort();
  val(1, id);
  return c.hasComp ? c.comp : nullptr;
}
MSABI void* s_findA(const uint8_t* p, const void* cls) { return find(p, 0x80, cls, kFindA); }
MSABI void* s_findB(const uint8_t* p, const void* cls) { return find(p, 0x58, cls, kFindB); }
MSABI void* s_bounds(void* self, void* out) {
  (void)out;
  if (self != c.self) std::abort();
  return val(1, kBounds), c.bounds;
}
MSABI bool s_frustum(void* fr, void* b, float radius) {
  if (b != c.bounds) std::abort();
  val(1, kFrustum), val(1, uint64_t(fr)), val(1, std::bit_cast<uint32_t>(radius));
  return c.inFrustum;
}
MSABI void* s_lookup(void* p) {
  if (p == c.motion + 0x4c) return val(1, kShot), c.shot;
  if (p == c.motion + 0x50) return val(1, kOwner), c.hasOwner ? c.owner : nullptr;
  std::abort();
}
MSABI void s_shotPos(void* self, float* out, void* shot) {
  if (self != c.motion || shot != c.shot) std::abort();
  val(1, kShotPos);
  std::memcpy(out, &c.shotPos, 12);
}
MSABI uint32_t* s_ownerStamp(void* owner, void*) {
  if (owner != c.owner) std::abort();
  val(1, kOwnerStamp);
  return &c.stamps[c.si[1]++ & 7];
}
MSABI void s_release(void* self) {
  if (self != c.self) std::abort();
  val(1, kRelease);
}
MSABI float* s_travel(void* self, float* out) {
  if (self != c.motion) std::abort();
  val(1, kTravel);
  std::memcpy(out, &c.travel, 12);
  return out;
}
MSABI void s_adjust(void* self, float* pos, void* actor) {
  if (self != c.motion || actor != c.actor) std::abort();
  val(1, kAdjust), vec(1, pos);
  if (c.scribbleOn) std::memcpy(pos, &c.scribble, 12);
}

struct Port final : HomingEnv {
  uint64_t LookupTarget() override { return val(0, kTarget), c.hasActor ? uint64_t(c.actor) : 0; }
  uint16_t ActorOrder(uint64_t) override { return ld<uint16_t>(c.actor + 0x18); }
  uint16_t SelfOrder() override { return ld<uint16_t>(c.self + 0x18); }
  uint32_t ActorStamp(uint64_t) override { return ld<uint32_t>(c.actor + 0x14); }
  void SetSelfStamp(uint32_t s) override { val(0, kSetStamp), val(0, s); }
  const Mat4* ActorMatrix(uint64_t) override { return ld<uint64_t>(c.actor) ? &c.matrix : nullptr; }
  void AdjustTarget(Vec3* p, uint64_t) override {
    val(0, kAdjust), vec(0, p);
    if (c.scribbleOn) *p = c.scribble;
  }
  uint64_t CameraComponent(uint64_t) override {
    val(0, ld<uint16_t>(c.actor + 0x88) > 0 ? kFindA : kFindB);
    return c.hasComp ? uint64_t(c.comp) : 0;
  }
  uint64_t CameraFrustum(uint64_t) override {
    const uint64_t p = ld<uint64_t>(c.comp + 0x48);
    if (!p) return 0;
    const int8_t idx = ld<int8_t>(reinterpret_cast<const uint8_t*>(p) + 0x25);
    return ld<uint64_t>(c.exeBase + 0xa1967f0 + int64_t(idx) * 8);
  }
  bool InFrustum(uint64_t fr) override {
    val(0, kBounds), val(0, kFrustum), val(0, fr), val(0, ld<uint32_t>(c.bounds + 0xc));
    return c.inFrustum;
  }
  uint64_t LookupShot() override { return val(0, kShot), uint64_t(c.shot); }
  Vec3 ShotPosition(uint64_t) override { return val(0, kShotPos), c.shotPos; }
  Vec3 Travel() override { return val(0, kTravel), c.travel; }
  void SelfRelease() override { val(0, kRelease); }
  uint64_t LookupOwner() override { return val(0, kOwner), c.hasOwner ? uint64_t(c.owner) : 0; }
  uint32_t OwnerStamp(uint64_t) override { return val(0, kOwnerStamp), c.stamps[c.si[0]++ & 7]; }
  uint32_t SelfStamp() override { return ld<uint32_t>(c.self + 0x14); }
};

// The a - b the original computes for the gate, to place a shot on the 1e-4 / speed * dt boundaries.
float ulpStep(float v, int n) {
  for (; n > 0; --n) v = std::nextafter(v, INFINITY);
  for (; n < 0; ++n) v = std::nextafter(v, -INFINITY);
  return v;
}
}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
  ts::Checker k{"shot_homing_oracle"};
  Rng r(81);
  c.exeBase = &o.exe.ref<uint8_t>(0);
  const std::pair<uint32_t, const void*> patches[] = {
      {0x28a8970, (const void*)&s_target}, {0x28a6300, (const void*)&s_setStamp}, {0x29bd860, (const void*)&s_findA}, {0x29bea20, (const void*)&s_findB},
      {0x39c130, (const void*)&s_bounds},  {0x2c6e280, (const void*)&s_frustum},  {0x29bd7b0, (const void*)&s_lookup}, {0x362aa10, (const void*)&s_shotPos},
      {0x29ba730, (const void*)&s_ownerStamp}, {0x28a4a50, (const void*)&s_release}};
  for (auto [a, fn] : patches) o.exe.patch_jump(a, fn);
  const Mat4 ident{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};  // 0xa019980 is filled at startup in the game
  std::memcpy(&o.exe.ref<uint8_t>(0xa019980), &ident, sizeof ident);
  put<uint64_t>(c.motionVt + 0x168 / 8 * 8, uint64_t((const void*)&s_travel));
  put<uint64_t>(c.motionVt + 0x1f0 / 8 * 8, uint64_t((const void*)&s_adjust));
  put<uint64_t>(c.motion, uint64_t(c.motionVt));
  put<uint64_t>(c.motion + 0x10, uint64_t(c.self));
  put<uint64_t>(c.comp + 0x48, uint64_t(c.camObj));
  for (int i = 0; i < 4; i++) c.frustum[i] = uint64_t(c.exeBase) + 0x100 + i * 0x40;
  auto o_fn = o.fn<MSABI void (*)(void*, float)>(0x3624b50);
  static Port port;
  alignas(16) static uint8_t mp[sizeof c.motion];
  long paths[8] = {};
  for (int i = 0; i < n; ++i) {
    for (auto& l : c.log) l.clear();
    c.si[0] = c.si[1] = 0;
    for (auto& s : c.stamps) s = uint32_t(r.next());
    c.hasActor = r.chance(88), c.hasComp = r.chance(80), c.hasOwner = r.chance(60), c.inFrustum = r.chance(50), c.scribbleOn = r.chance(15);
    c.scribble = mostly(r, 100.0f);
    c.travel = r.chance(10) ? Vec3{pick(r), pick(r), pick(r)} : mostly(r, 20.0f);
    // the motion: random bytes, then the fields the step reads
    uint8_t vt[8], selfPtr[8];
    std::memcpy(vt, c.motion, 8), std::memcpy(selfPtr, c.motion + 0x10, 8);
    for (uint32_t off = 0; off < sizeof c.motion; off += 8) put<uint64_t>(c.motion + off, r.next());
    std::memcpy(c.motion, vt, 8), std::memcpy(c.motion + 0x10, selfPtr, 8);
    for (uint32_t off = 0; off < sizeof c.actor; off += 8) put<uint64_t>(c.actor + off, r.next());
    put<uint32_t>(c.self + 0x14, r.chance(30) ? ld<uint32_t>(c.actor + 0x14) : uint32_t(r.next()));
    put<uint16_t>(c.self + 0x18, r.chance(20) ? ld<uint16_t>(c.actor + 0x18) : uint16_t(r.next()));
    if (r.chance(15)) put<uint32_t>(c.owner, c.stamps[0]);
    put<uint16_t>(c.actor + 0x88, r.chance(50) ? 0 : uint16_t(1 + r.next() % 3));
    const bool hasMatrix = r.chance(70);
    put<uint64_t>(c.actor, hasMatrix ? uint64_t(&c.matrix) : 0);
    for (int row = 0; row < 4; row++) {
      Vec4 v = {r.uni(-3, 3), r.uni(-3, 3), r.uni(-3, 3), r.uni(-3, 3)};
      if (r.chance(5)) v.x = pick(r);
      if (r.chance(5)) v.y = pick(r);
      if (r.chance(5)) v.z = pick(r);
      c.matrix.r[row] = v;
    }
    // the frustum table slot of the component
    const int8_t idx = int8_t(r.chance(80) ? r.next() % 100 : r.next());
    put<uint8_t>(c.camObj + 0x25, uint8_t(idx));
    put<uint64_t>(c.exeBase + 0xa1967f0 + int64_t(idx) * 8, r.chance(75) ? c.frustum[r.next() % 4] : 0);
    put<uint64_t>(c.comp + 0x48, r.chance(85) ? uint64_t(c.camObj) : 0);
    put<float>(c.bounds + 0xc, r.uni(0.0f, 5.0f));
    auto* m = reinterpret_cast<HomingMotion*>(c.motion);
    m->initial = r.chance(20) ? uint8_t(1 + r.next() % 3) : 0;
    m->f152 = r.chance(50) ? 0 : uint8_t(r.next());
    m->mustHit = r.chance(50) ? uint8_t(1 + r.next() % 3) : 0;
    m->snapped = r.chance(30) ? uint8_t(1 + r.next() % 3) : 0;
    m->scaleRange = r.chance(50) ? uint8_t(1 + r.next() % 3) : 0;
    m->counterGravity = r.chance(40) ? uint8_t(1 + r.next() % 3) : 0;
    m->cubic = r.chance(40) ? uint8_t(1 + r.next() % 3) : 0;
    m->brokenOff = r.chance(15) ? uint8_t(1 + r.next() % 3) : 0;
    m->autoHit = uint8_t(r.next());
    m->velocity = r.chance(8) ? Vec3{pick(r), pick(r), pick(r)} : r.chance(20) ? Vec3{r.uni(-100, 100), 0, 0} : mostly(r, 80.0f);
    m->initialTarget = mostly(r, 100.0f);
    m->localOffset = r.chance(30) ? Vec3{pick(r), pick(r), pick(r)} : mostly(r, 5.0f);
    m->flightTime = r.chance(10) ? pick(r) : r.uni(0.0f, 1.0f);
    m->speedScale = r.chance(10) ? pick(r) : r.uni(0.0f, 8.0f);
    m->timeStart = r.chance(10) ? pick(r) : r.uni(0.0f, 0.5f);
    m->timeFull = r.chance(20) ? pick(r) : r.uni(0.0f, 1.0f);
    m->distStart = r.chance(10) ? pick(r) : r.uni(0.0f, 30.0f);
    m->distFull = r.chance(25) ? pick(r) : r.uni(0.0f, 20.0f);
    m->breakoffAngle = r.chance(10) ? pick(r) : r.uni(0.0f, 400.0f);
    m->turnRate = r.chance(10) ? pick(r) : r.uni(0.0f, 200.0f);
    m->offCameraLimit = r.chance(15) ? pick(r) : r.chance(30) ? -1.0f : r.uni(0.0f, 3.0f);
    m->offCameraTime = r.chance(15) ? pick(r) : r.chance(30) ? -1.0f : r.uni(0.0f, 3.0f);
    const float dt = r.chance(5) ? pick(r) : r.uni(0.0f, 0.05f);
    // the shot's position relative to the aim point: near it (the snap and the 1e-4 gates), else anywhere
    const Vec3 aim = m->initial ? m->initialTarget : m->localOffset;
    const bool identityFrame = m->initial || !hasMatrix;
    const int placing = int(r.next() % 10);
    if (identityFrame && placing < 4) {
      c.shotPos = {aim.x + r.uni(-1.5f, 1.5f), aim.y + r.uni(-1.5f, 1.5f), aim.z + r.uni(-1.5f, 1.5f)};
    } else if (identityFrame && placing < 6) {
      // on the x axis through the aim point, at the distance speed * dt or 1e-4 (and one or two ulps either side)
      const float reach = placing == 4 ? float(sf(fabs_bits(m->velocity.x)) * sf(dt)) : bits(0x38d1b717);
      c.shotPos = aim;
      c.shotPos.y = aim.y, c.shotPos.z = aim.z;
      c.shotPos.x = ulpStep(aim.x - reach, int(r.next() % 5) - 2);
      m->velocity = {m->velocity.x, 0, 0};
    } else {
      c.shotPos = r.chance(10) ? Vec3{pick(r), pick(r), pick(r)} : mostly(r, 100.0f);
    }
    // a NaN storm: NaNs of different payloads and signs in some inputs, for the operand-order (payload) differences
    float dtStorm = dt;
    if (r.chance(6)) {
      auto nan = [&]() { return bits(uint32_t(0x7fc00000u | (r.next() & 0x3fffffu) | (r.chance(50) ? 0x80000000u : 0u))); };
      auto maybe = [&](float& f) { if (r.chance(40)) f = nan(); };
      maybe(dtStorm);
      for (float* f : {&c.travel.x, &c.travel.y, &c.travel.z, &m->velocity.x, &m->velocity.y, &m->velocity.z, &m->flightTime, &m->speedScale, &m->breakoffAngle,
                       &m->turnRate, &m->offCameraTime, &c.shotPos.x, &c.shotPos.y, &c.shotPos.z})
        maybe(*f);
      if (r.chance(50)) for (float* f : {&c.matrix.r[0].x, &c.matrix.r[1].y, &c.matrix.r[2].z, &c.matrix.r[3].x}) maybe(*f);
    }
    std::memcpy(mp, c.motion, sizeof mp);
    const Vec3 vel0 = m->velocity;
    const uint8_t hit0 = m->autoHit;
    o_fn(c.motion, dtStorm);
    HomingMotion pm;
    std::memcpy(&pm, mp, sizeof pm);
    HomingStep(pm, dtStorm, port);
    std::memcpy(mp, &pm, sizeof pm);
    k.eq_bytes(c.log[0], c.log[1], "0x3624b50 calls", i);
    k.eq_bytes({mp, sizeof mp}, {c.motion, sizeof c.motion}, "0x3624b50 motion", i);
    const auto* after = reinterpret_cast<const HomingMotion*>(c.motion);
    paths[0] += c.log[1].size() <= 8 && ld<uint32_t>(c.log[1].data()) == kTarget;
    paths[1] += after->autoHit == 1 && hit0 != 1;
    paths[2] += after->brokenOff != 0;
    paths[3] += after->snapped != 0;
    paths[4] += std::memcmp(&after->velocity, &vel0, 12) != 0;
  }
  std::fprintf(stderr, "%d cases: %ld short logs (target gone / release), %ld auto hits, %ld broken off, %ld snapped, %ld velocity changes\n", n, paths[0],
               paths[1], paths[2], paths[3], paths[4]);
  return k.report();
}
