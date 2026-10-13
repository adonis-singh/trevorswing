// Oracle test of ShotMotionWebShooter vf60 0x1666be0 (port/shot/aim_offset.cpp, msm2/shot_motion.h) on random motions, actors, matrices and callee answers.
// The original runs from Spider-Man2.exe with the 3x3 inverse 0x3b4cd0 real; the target lookup 0x28a8970, the animation object tests and joint matrices
// (0x2b16f20, 0x2b15dc0, 0x2b16f60, 0x2b15fe0), 0x36b0b70, the component lookups (0x29bd860, 0x29bea20) and 0x36a8830 are logging stubs. Compares the call
// logs and the motion's bytes. Needs the game files.
// Usage: shot_aim_offset_oracle <recordings> <test set> [cases]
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
  static const uint32_t k[] = {0x0, 0x80000000, 0x3f800000, 0xbf800000, 0x7f800000, 0xff800000, 0x7fc00000, 0x7fc00001, 0xffc00002, 0x7f7fffff, 0x00000001, 0x38d1b717};
  switch (r.next() % 4) {
    case 0: return bits(k[r.next() % (sizeof k / sizeof *k)]);
    default: return r.uni(-100.0f, 100.0f);
  }
}

enum Call : uint32_t { kTarget = 1, kSkinned, kJointS, kRigid, kJointR, kPoint, kFindA, kFindB, kId };
struct Ctx {
  std::vector<uint8_t> log[2];
  alignas(16) uint8_t motion[0x3f0] = {}, actor[0x100] = {}, obj[0x80] = {}, comp[0x40] = {};
  alignas(16) float jointMat[16];
  Vec3 point;
  uint32_t compId;
  bool hasActor, hasComp, skinned, rigid;
  uint8_t* exeBase;
} c;
template <class T> void val(int who, T v) {
  auto* b = reinterpret_cast<const uint8_t*>(&v);
  c.log[who].insert(c.log[who].end(), b, b + sizeof v);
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
MSABI bool s_skinned(void* o) {
  if (o != c.obj) std::abort();
  return val(1, kSkinned), c.skinned;
}
MSABI void s_jointS(void* o, float* out, uint32_t j) {
  if (o != c.obj) std::abort();
  val(1, kJointS), val(1, j);
  std::memcpy(out, c.jointMat, sizeof c.jointMat);
}
MSABI bool s_rigid(void* o) {
  if (o != c.obj) std::abort();
  return val(1, kRigid), c.rigid;
}
MSABI void s_jointR(void* o, float* out, uint32_t j) {
  if (o != c.obj) std::abort();
  val(1, kJointR), val(1, j);
  std::memcpy(out, c.jointMat, sizeof c.jointMat);
}
MSABI void s_point(float* out, void* actor, uint32_t hash) {
  if (actor != c.actor) std::abort();
  val(1, kPoint), val(1, hash);
  std::memcpy(out, &c.point, 12);
}
void* find(const uint8_t* p, uint32_t off, const void* cls, Call id) {
  if (p - off != c.actor || cls != c.exeBase + 0xc24ffc0) std::abort();
  val(1, id);
  return c.hasComp ? c.comp : nullptr;
}
MSABI void* s_findA(const uint8_t* p, const void* cls) { return find(p, 0x80, cls, kFindA); }
MSABI void* s_findB(const uint8_t* p, const void* cls) { return find(p, 0x58, cls, kFindB); }
MSABI uint32_t s_id(void* comp, uint32_t arg) {
  if (comp != c.comp) std::abort();
  return val(1, kId), val(1, arg), c.compId;
}

struct Port final : AimOffsetEnv {
  uint64_t LookupTarget() override { return val(0, kTarget), c.hasActor ? uint64_t(c.actor) : 0; }
  uint64_t ActorObject(uint64_t) override { return ld<uint64_t>(c.actor); }
  uint8_t ObjectFlag5f(uint64_t) override { return ld<uint8_t>(c.obj + 0x5f); }
  bool IsSkinned(uint64_t) override { return val(0, kSkinned), c.skinned; }
  Vec3 JointSkinned(uint64_t, uint32_t j) override { return val(0, kJointS), val(0, j), ld<Vec3>(reinterpret_cast<const uint8_t*>(c.jointMat) + 0x30); }
  bool IsRigid(uint64_t) override { return val(0, kRigid), c.rigid; }
  Vec3 JointRigid(uint64_t, uint32_t j) override { return val(0, kJointR), val(0, j), ld<Vec3>(reinterpret_cast<const uint8_t*>(c.jointMat) + 0x30); }
  Vec3 ActorPoint(uint64_t, uint32_t h) override { return val(0, kPoint), val(0, h), c.point; }
  uint64_t PointComponent(uint64_t) override {
    val(0, ld<uint16_t>(c.actor + 0x88) > 0 ? kFindA : kFindB);
    return c.hasComp ? uint64_t(c.comp) : 0;
  }
  uint32_t ComponentId(uint64_t, uint32_t arg) override { return val(0, kId), val(0, arg), c.compId; }
  const Mat4* ActorMatrix(uint64_t) override { return ld<uint64_t>(c.actor) ? reinterpret_cast<const Mat4*>(c.obj) : nullptr; }
};
}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
  ts::Checker k{"shot_aim_offset_oracle"};
  Rng r(91);
  c.exeBase = &o.exe.ref<uint8_t>(0);
  const std::pair<uint32_t, const void*> patches[] = {
      {0x28a8970, (const void*)&s_target}, {0x2b16f20, (const void*)&s_skinned}, {0x2b15dc0, (const void*)&s_jointS}, {0x2b16f60, (const void*)&s_rigid},
      {0x2b15fe0, (const void*)&s_jointR}, {0x36b0b70, (const void*)&s_point},   {0x29bd860, (const void*)&s_findA},  {0x29bea20, (const void*)&s_findB},
      {0x36a8830, (const void*)&s_id}};
  for (auto [a, fn] : patches) o.exe.patch_jump(a, fn);
  const Mat4 ident{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
  std::memcpy(&o.exe.ref<uint8_t>(0xa019980), &ident, sizeof ident);
  auto o_fn = o.fn<MSABI void (*)(void*)>(0x1666be0);
  static Port port;
  alignas(16) static uint8_t mp[0x3e1];
  long paths[5] = {};
  for (int i = 0; i < n; ++i) {
    for (auto& l : c.log) l.clear();
    for (uint32_t off = 0; off < sizeof c.motion; off += 8) put<uint64_t>(c.motion + off, r.next());
    for (uint32_t off = 0; off < sizeof c.actor; off += 8) put<uint64_t>(c.actor + off, r.next());
    for (uint32_t off = 0; off < sizeof c.obj; off += 8) put<uint64_t>(c.obj + off, r.next());
    c.hasActor = r.chance(90), c.hasComp = r.chance(70), c.skinned = r.chance(50), c.rigid = r.chance(50);
    put<uint64_t>(c.actor, r.chance(85) ? uint64_t(c.obj) : 0);
    put<uint16_t>(c.actor + 0x88, r.chance(50) ? 0 : uint16_t(1 + r.next() % 3));
    put<uint8_t>(c.obj + 0x5f, r.chance(75) ? 0 : uint8_t(r.next()));
    float* mat = reinterpret_cast<float*>(c.obj);
    // a rotation-like matrix most of the time (the inverse is zero for a singular one), specials now and then
    for (int j = 0; j < 16; j++) mat[j] = r.chance(4) ? pick(r) : r.uni(-2.0f, 2.0f);
    if (r.chance(10)) for (int j = 0; j < 12; j++) mat[j] = (j % 4 < 3 && j / 4 == j % 4) ? 1.0f : 0.0f;
    if (r.chance(5)) for (int j = 0; j < 3; j++) mat[4 + j] = mat[j];  // singular: two equal rows
    for (float& f : c.jointMat) f = r.chance(8) ? pick(r) : r.uni(-100.0f, 100.0f);
    c.point = r.chance(10) ? Vec3{pick(r), pick(r), pick(r)} : Vec3{r.uni(-100, 100), r.uni(-100, 100), r.uni(-100, 100)};
    auto* m = reinterpret_cast<AimOffsetMotion*>(c.motion);
    m->joint = r.chance(40) ? 0 : uint32_t(r.next());
    m->pointHash = uint32_t(r.next());
    c.compId = r.chance(35) ? m->pointHash : uint32_t(r.next());
    m->flags = r.chance(50) ? uint8_t(r.next() | 2) : uint8_t(r.next() & ~2u);
    m->pointYOffset = r.chance(10) ? pick(r) : r.uni(-3.0f, 3.0f);
    std::memcpy(mp, c.motion, sizeof mp);
    o_fn(c.motion);
    AimOffsetMotion pm;
    std::memcpy(&pm, mp, sizeof pm);
    UpdateAimOffset(pm, port);
    std::memcpy(mp, &pm, sizeof pm);
    k.eq_bytes(c.log[0], c.log[1], "0x1666be0 calls", i);
    k.eq_bytes({mp, sizeof mp}, {c.motion, sizeof mp}, "0x1666be0 motion", i);
    paths[0] += c.log[1].size() == 4;
    paths[1] += c.log[1].size() > 4 && ld<uint32_t>(&c.log[1][4]) == kSkinned;
    paths[2] += ld<uint32_t>(&c.log[1][c.log[1].size() >= 4 ? 0 : 0]) == kTarget && c.log[1].size() > 8;
  }
  std::fprintf(stderr, "%d cases (%ld without a target, %ld through the skinned test)\n", n, paths[0], paths[1]);
  return k.report();
}
