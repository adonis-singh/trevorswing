// Oracle test of WebBlanket's setup 0x16cdc90 (msm2/web_blanket.h): the original with the handle lookup 0x28a8970, the victim's point 0x39c130, the model's
// joint / locator tests and matrices (0x2b16f20, 0x2b16f60, 0x2b15dc0, 0x2b15fe0), the Prius' hint accessor 0x1c6b8d0 and the actor's transform setter
// 0x2cf66b0 patched to stubs; Mat4_Mul, the inverse 0x3118560, Normalize 0x38a3d0, BasisFromUpRef 0x311dec0, 0x16cda80 and the CRT's powf run for real.
// Random components: spawn points on and off the centre, directions of any length, none, and along the shot, with and without a victim, an object, a
// centre joint or locator, a surface entity and joint, 0 .. 20 hints, non-finite surface matrices and tuning values. Compares every field the setup writes
// bit for bit.
// Needs the game files. Usage: webline_blanket_oracle <recordings> <test set> [cases] [mutant]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "msm2/web_blanket.h"
#include "oracle.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::blanket;

#define MSABI __attribute__((ms_abi))

namespace {

struct Rng {
  uint64_t s = 0x626c616e6b657431ull;
  uint64_t next() {
    uint64_t z = (s += 0x9e3779b97f4a7c15ull);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
  }
  float uni(float a, float b) { return a + (b - a) * float((next() >> 40) * 0x1p-24); }
  bool chance(int pct) { return int(next() % 100) < pct; }
  float wild() {
    static const float k[] = {NAN, INFINITY, -INFINITY, 0.0f, -0.0f, 1e-20f, 1e20f};
    return k[next() % 7];
  }
  Vec3 vec(float a) { return {uni(-a, a), uni(-a, a), uni(-a, a)}; }
  Mat4 mat(int wildPct) {
    Mat4 m = BasisFromDirPos(vec(20), vec(1), vec(1));
    if (chance(wildPct)) (&m.r[next() % 4].x)[next() % 4] = wild();
    return m;
  }
};

template <class T> void Put(uint8_t* p, size_t off, T x) { std::memcpy(p + off, &x, sizeof x); }
template <class T> T Get(const uint8_t* p, size_t off) {
  T v;
  std::memcpy(&v, p + off, sizeof v);
  return v;
}

constexpr uint32_t kCentreName = 0x1111, kSurfaceName = 0x2222;
alignas(32) uint8_t g_comp[0x3108], g_holder[0x20], g_prius[0x60], g_own[0x80], g_victim[0x80], g_surface[0x80];
alignas(16) uint8_t g_priusHints[20][0x20];
void *g_ownSlot = g_own, *g_victimSlot = g_victim, *g_surfaceSlot = g_surface;
bool g_victimThere, g_surfaceThere;
Vec3 g_point;
int g_centreKind, g_surfaceKind;  // 0 neither, 1 a joint, 2 a locator
bool g_hintJoint[20], g_hintLocator[20];
Mat4 g_centreMatrix, g_surfaceMatrix;

void need(bool ok) {
  if (!ok) std::abort();
}
int HintOf(uint32_t name) { return name >= 0x3000 && name < 0x3000 + 20 ? int(name - 0x3000) : -1; }

MSABI void** s_slotOf(const uint32_t* h) {
  if (*h == 0x101) return g_victimThere ? &g_victimSlot : nullptr;
  if (*h == 0x102) return g_surfaceThere ? &g_surfaceSlot : nullptr;
  std::abort();
}
MSABI const Vec3* s_point(void** slot, Vec3* out) {
  need(slot == &g_victimSlot || slot == &g_ownSlot);
  *out = g_point;
  return out;
}
MSABI bool s_hasJoint(const uint8_t* obj, uint32_t name) {
  if (obj == g_surface) return name == kSurfaceName && g_surfaceKind == 1;
  need(obj == g_victim || obj == g_own);
  if (name == kCentreName) return g_centreKind == 1;
  return HintOf(name) >= 0 && g_hintJoint[HintOf(name)];
}
MSABI bool s_hasLocator(const uint8_t* obj, uint32_t name) {
  if (obj == g_surface) return name == kSurfaceName && g_surfaceKind == 2;
  need(obj == g_victim || obj == g_own);
  if (name == kCentreName) return g_centreKind == 2;
  return HintOf(name) >= 0 && g_hintLocator[HintOf(name)];
}
MSABI Mat4* s_matrix(const uint8_t* obj, Mat4* out, uint32_t name) {
  need((obj == g_surface && name == kSurfaceName) || ((obj == g_victim || obj == g_own) && name == kCentreName));
  *out = obj == g_surface ? g_surfaceMatrix : g_centreMatrix;
  return out;
}
MSABI uint8_t* s_priusHint(const uint8_t* prius, uint32_t i) {
  need(prius == g_prius && i < 20);
  return g_priusHints[i];
}
MSABI void s_setTransform(uint8_t*, const Mat4*, const uint8_t*) {}

std::span<const uint8_t> Bytes(const auto& v) { return {reinterpret_cast<const uint8_t*>(&v), sizeof v}; }

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
  const int mutant = argc > 4 ? std::atoi(argv[4]) : 0;  // a hand mutant of the port (1 .. 3), which the run must catch
  ts::Checker k{"webline_blanket_oracle"};
  Rng r;
  o.exe.patch_jump(0x28a8970, (const void*)&s_slotOf);
  o.exe.patch_jump(0x39c130, (const void*)&s_point);
  o.exe.patch_jump(0x2b16f20, (const void*)&s_hasJoint);
  o.exe.patch_jump(0x2b16f60, (const void*)&s_hasLocator);
  o.exe.patch_jump(0x2b15dc0, (const void*)&s_matrix);
  o.exe.patch_jump(0x2b15fe0, (const void*)&s_matrix);
  o.exe.patch_jump(0x1c6b8d0, (const void*)&s_priusHint);
  o.exe.patch_jump(0x2cf66b0, (const void*)&s_setTransform);
  // .data 0xa019980, the identity matrix, is set by a dynamic initializer the oracle's image does not run.
  o.exe.ref<Mat4>(0xa019980) = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
  auto o_setup = o.fn<MSABI void (*)(uint8_t*)>(0x16cdc90);
  Put(g_holder, 0x10, static_cast<void*>(g_prius));

  uint64_t upDefault = 0, parallel = 0, hintsFull = 0, surfaces = 0;
  static Blanket mine;
  for (int i = 0; i < n; ++i) {
    const int wildPct = r.chance(10) ? 20 : 0;
    const auto f = [&](float a, float b) { return r.chance(wildPct) ? r.wild() : r.uni(a, b); };
    for (size_t at = 0; at < sizeof g_comp; at += 8) Put<uint64_t>(g_comp, at, r.next());
    Put(g_comp, 8, reinterpret_cast<uint64_t>(g_holder) | (r.next() & 1));
    Put(g_comp, 0x10, static_cast<void*>(&g_ownSlot));
    g_victimThere = !r.chance(10);
    g_surfaceThere = r.chance(40);
    Put<uint32_t>(g_comp, 0x58, 0x101);
    Put<uint32_t>(g_comp, 0x5c, r.chance(50) ? 0x102 : 0);
    // The objects: always there (an actor without one takes a thread-local path the oracle cannot run), of kind 0 or not.
    std::memset(g_own, 0, sizeof g_own), std::memset(g_victim, 0, sizeof g_victim), std::memset(g_surface, 0, sizeof g_surface);
    const uint8_t kind = r.chance(10) ? 1 : 0;
    g_own[0x5f] = g_victim[0x5f] = kind;
    g_surface[0x5f] = r.chance(15) ? 1 : 0;
    const Mat4 objectMatrix = r.mat(0), surfaceObject = r.mat(wildPct);
    Put(g_own, 0, objectMatrix), Put(g_victim, 0, objectMatrix), Put(g_surface, 0, surfaceObject);
    g_surfaceSlot = r.chance(8) ? nullptr : g_surface;
    g_point = r.vec(20);
    g_centreKind = int(r.next() % 3);
    g_surfaceKind = int(r.next() % 3);
    g_centreMatrix = r.mat(0), g_surfaceMatrix = r.mat(wildPct);
    Put<uint32_t>(g_comp, 0x194, r.chance(70) ? kCentreName : 0);
    Put<uint32_t>(g_comp, 0x198, r.chance(70) ? kSurfaceName : 0);
    const uint32_t hints = uint32_t(r.next() % 21);
    Put<uint32_t>(g_prius, 0x50, hints);
    std::vector<PriusHint> list;
    for (uint32_t h = 0; h < 20; ++h) {
      g_hintJoint[h] = r.chance(45), g_hintLocator[h] = r.chance(45);
      Put<uint32_t>(g_priusHints[h], 0x14, 0x3000 + h);
      Put<float>(g_priusHints[h], 0x18, f(-0.2f, 0.2f));
      if (h < hints) list.push_back({0x3000 + h, Get<float>(g_priusHints[h], 0x18), g_hintJoint[h], g_hintLocator[h]});
    }
    const int32_t count = r.chance(70) ? 0 : int32_t(r.next() % 17);
    Put<int32_t>(g_comp, 0x3100, count);
    Vec3 spawn = r.vec(20);
    // The centre the setup will find, to put some spawn points on it and some directions along the shot.
    Vec3 centre = g_point;
    const bool object = kind == 0, centreNamed = object && Get<uint32_t>(g_comp, 0x194) != 0 && g_centreKind != 0;
    if (centreNamed) {
      const Mat4 m = Mul(g_centreMatrix, objectMatrix);
      centre = {m.r[3].x, m.r[3].y, m.r[3].z};
    }
    if (r.chance(8)) spawn = centre;
    // The centre, the spawn point and the direction are finite: they go into 0x311dec0, whose port (launch wall) does not keep the sign of a NaN born of a
    // non-finite argument (every one of 231 setups in a million that differed with non-finite points was the exe's 0x311dec0 against that port on the same
    // arguments, NaN signs only), and no blanket has one.
    Vec3 direction{r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)};
    if (r.chance(10)) direction = {0.0f, r.chance(50) ? 0.0f : -0.0f, 0.0f};
    else if (r.chance(12)) {
      const float s = r.uni(-3, 3);
      direction = {(centre.x - spawn.x) * s, (centre.y - spawn.y) * s, (centre.z - spawn.z) * s};
    } else if (r.chance(10)) direction = {r.uni(-0.3f, 0.3f), r.uni(-2, 2), r.uni(-0.3f, 0.3f)};
    Put(g_comp, 0x14c, spawn);
    Put(g_comp, 0x164, direction);
    Put(g_comp, 0x1a4, f(0.3f, 3.0f));
    Put(g_comp, 0x1a8, r.chance(10) ? 1.0f : r.uni(0.3f, 2.5f));  // finite: the CRT's powf reports a non-finite power through kernel32, which the oracle lacks
    Put(g_comp, 0x1ac, f(0.0f, 0.2f));
    Put(g_comp, 0x1b0, f(0.0f, 0.2f));
    Put(g_comp, 0x1c0, f(0.5f, 6.0f));
    Put(g_comp, 0x1c4, f(0.2f, 3.0f));
    Put(g_comp, 0x1c8, f(0.2f, 4.0f));
    g_comp[0x2cc4] |= 1;

    // The port's component: the same bytes.
    mine.spawn = spawn, mine.direction = direction;
    mine.idealLength = Get<float>(g_comp, 0x1a4), mine.jointSkew = Get<float>(g_comp, 0x1a8);
    mine.centerNudge = Get<float>(g_comp, 0x1ac), mine.outerNudge = Get<float>(g_comp, 0x1b0);
    mine.maxLineCheck = Get<float>(g_comp, 0x1c0), mine.maxInitial = Get<float>(g_comp, 0x1c4), mine.maxStretch = Get<float>(g_comp, 0x1c8);
    std::memcpy(mine.queries, g_comp + 0x1e8, sizeof mine.queries);
    std::memcpy(mine.joints, g_comp + 0xe48, sizeof mine.joints);
    std::memcpy(mine.hints, g_comp + 0x2f00, sizeof mine.hints);
    mine.hintCount = count;
    mine.flags = g_comp[0x2cc4];
    mine.surfaceFrame = Get<Mat4>(g_comp, 0x64);
    SetupIn in;
    in.point = g_point;
    in.object = object;
    in.centre = centreNamed ? &g_centreMatrix : nullptr;
    in.objectMatrix = objectMatrix;
    in.hints = list;
    // 0x16cda80's surface: the entity's object matrix (the identity without an object), its joint's or locator's times it when the object is of kind 0.
    Mat4 surface{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
    const bool surfaceEntity = Get<uint32_t>(g_comp, 0x5c) != 0 && g_surfaceThere;
    if (surfaceEntity && g_surfaceSlot) {
      surface = surfaceObject;
      if (g_surface[0x5f] == 0 && Get<uint32_t>(g_comp, 0x198) != 0 && g_surfaceKind != 0) surface = Mul(g_surfaceMatrix, surfaceObject);
    }
    in.surface = surfaceEntity ? &surface : nullptr;
    if (mutant == 1) mine.centerNudge = Get<float>(g_comp, 0x1b0), mine.outerNudge = Get<float>(g_comp, 0x1ac);  // the two nudges exchanged
    if (mutant == 2) mine.direction = {-direction.x, -direction.y, -direction.z};                              // the eye on the other side
    if (mutant == 3) mine.jointSkew = 1.0f;                                                                    // no skew
    Setup(mine, in);
    if (!g_victimThere) Put(g_comp, 0x58, uint32_t(0x101));  // the victim's handle resolves to nothing: the component's own actor answers
    o_setup(g_comp);

    k.eq_bytes(Bytes(mine.surfaceFrame), {g_comp + 0x64, 64}, "0x16cdc90 surface frame +0x64", uint64_t(i));
    k.eq_bytes(Bytes(mine.frame), {g_comp + 0xa4, 64}, "0x16cdc90 frame +0xa4", uint64_t(i));
    k.eq_bytes(Bytes(mine.frame), {g_comp + 0xe4, 64}, "0x16cdc90 frame +0xe4", uint64_t(i));
    k.eq_bytes(Bytes(mine.shot), {g_comp + 0x158, 12}, "0x16cdc90 shot", uint64_t(i));
    k.eq_bytes(Bytes(mine.direction), {g_comp + 0x164, 12}, "0x16cdc90 direction", uint64_t(i));
    k.eq_bytes(Bytes(mine.localDirection), {g_comp + 0x170, 12}, "0x16cdc90 local direction", uint64_t(i));
    k.eq_bytes(Bytes(mine.centre), {g_comp + 0x188, 12}, "0x16cdc90 centre", uint64_t(i));
    k.eq_bytes(Bytes(mine.queries), {g_comp + 0x1e8, sizeof mine.queries}, "0x16cdc90 queries", uint64_t(i));
    k.eq_bytes(Bytes(mine.joints), {g_comp + 0xe48, sizeof mine.joints}, "0x16cdc90 joints", uint64_t(i));
    k.eq_bytes(Bytes(mine.hints), {g_comp + 0x2f00, sizeof mine.hints}, "0x16cdc90 hints", uint64_t(i));
    k.eq_u32(uint32_t(mine.hintCount), Get<uint32_t>(g_comp, 0x3100), "0x16cdc90 hint count", uint64_t(i));
    k.eq_u32(mine.flags, g_comp[0x2cc4], "0x16cdc90 flags", uint64_t(i));
    upDefault += direction.x == 0.0f && direction.y == 0.0f && direction.z == 0.0f;
    parallel += Get<float>(g_comp, 0xa4 + 0x00) == 1.0f || Get<float>(g_comp, 0xa4 + 0x00) == -1.0f;
    hintsFull += Get<uint32_t>(g_comp, 0x3100) == 16;
    surfaces += surfaceEntity;
  }
  std::fprintf(stderr, "0x16cdc90: %d setups, %llu without a direction, %llu with an axis-aligned side, %llu with a full hint table, %llu with a surface entity\n", n,
               (unsigned long long)upDefault, (unsigned long long)parallel, (unsigned long long)hintsFull, (unsigned long long)surfaces);
  return k.report();
}
