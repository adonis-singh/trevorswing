// Oracle test of the rope far end 0xaad4c0 (port/webline FarEnd): the original with 0x28a8970 (handle slot), 0x60df50
// (world matrix), 0x378800 (position), 0x2b16f60 / 0x2b16f20 (locator / skeleton joint lookups) and 0x2b15fe0 /
// 0x2b15dc0 (their matrices) patched to stubs and Mat4_Mul 0x31151c0 running for real, on random ropes (captured or
// not, acquire flags, far entities with and without an object, of kind 0 and 1, joints found as locators, skeleton
// joints or not at all, flags bit 6, non-finite points). Compares the far end bit for bit. Needs the game files.
// Usage: webline_far_end_oracle <recordings> <test set> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "msm2/webline.h"
#include "oracle.h"

using namespace msm2;
using namespace msm2::webline;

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
  float wild(float a) {
    static const float k[] = {NAN, INFINITY, -INFINITY, 0.0f, -0.0f};
    return chance(4) ? k[next() % 5] : uni(-a, a);
  }
  Vec3 vec(float a) { return {wild(a), wild(a), wild(a)}; }
};

// Handles 0x101..0x104: 0x101 a kind-0 entity, 0x102 a slot without an object, 0x103 a kind-1 entity, 0x104 a second
// kind-0 entity; others resolve to nothing. An object's stored matrix is its first 0x40 bytes (row 3 = +0x30, the
// position 0x378800 reads); the world matrix 0x60df50 returns is at +0x100.
alignas(16) uint8_t g_obj[3][0x140];
void* g_slot[4] = {g_obj[0], nullptr, g_obj[1], g_obj[2]};
const Vec3 kNoEntity{-1048576.0f, -1048576.0f, -1048576.0f};
uint32_t g_locJoint, g_skelJoint;  // the joint each lookup finds (0: none)
alignas(16) Mat4 g_locMat, g_skelMat;

const uint8_t* object_of(uint32_t h) { return h - 0x101 < 4 ? static_cast<uint8_t*>(g_slot[h - 0x101]) : nullptr; }
void need(bool ok) {
  if (!ok) std::abort();
}
bool ours(const void* o) { return o == g_obj[0] || o == g_obj[1] || o == g_obj[2]; }

MSABI void** s_slotOf(const uint32_t* h) { return *h - 0x101 < 4 ? &g_slot[*h - 0x101] : nullptr; }
MSABI void s_world(const uint8_t* ent, Mat4* out) {
  need(ours(ent));
  std::memcpy(out, ent + 0x100, sizeof *out);
}
MSABI const Vec3* s_pos(void** slot) {
  return *slot ? reinterpret_cast<const Vec3*>(static_cast<uint8_t*>(*slot) + 0x30) : &kNoEntity;
}
MSABI bool s_hasLocator(const uint8_t* obj, uint32_t joint) {
  need(ours(obj) && obj[0x5f] == 0);
  return joint == g_locJoint;
}
MSABI bool s_hasJoint(const uint8_t* obj, uint32_t joint) {
  need(ours(obj) && obj[0x5f] == 0);
  return joint == g_skelJoint;
}
MSABI Mat4* s_locator(const uint8_t* obj, Mat4* out, uint32_t joint) {
  need(ours(obj) && joint == g_locJoint);
  *out = g_locMat;
  return out;
}
MSABI Mat4* s_joint(const uint8_t* obj, Mat4* out, uint32_t joint) {
  need(ours(obj) && joint == g_skelJoint);
  *out = g_skelMat;
  return out;
}

struct Calls final : RopeCalls {
  bool Entity(uint32_t handle, EntityRef* e) override {
    if (handle - 0x101 >= 4) return false;
    const uint8_t* o = object_of(handle);
    e->present = o != nullptr;
    e->kind = o ? o[0x5f] : 0;
    if (o) {
      std::memcpy(&e->world, o + 0x100, sizeof e->world);
      std::memcpy(&e->pos, o + 0x30, sizeof e->pos);
    } else {
      e->world = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
      e->pos = kNoEntity;
    }
    return true;
  }
  bool EntityJoint(uint32_t handle, uint32_t joint, Mat4* model, Mat4* object) override {
    const uint8_t* o = object_of(handle);
    need(o && o[0x5f] == 0);
    if (joint == g_locJoint) *model = g_locMat;
    else if (joint == g_skelJoint) *model = g_skelMat;
    else return false;
    std::memcpy(object, o, sizeof *object);
    return true;
  }
  const RopeConfig& Config(uint64_t) override { std::abort(); }
  HeroRope& Record(const RopeManager&, uint16_t) override { std::abort(); }
  uint32_t FrameClock() override { std::abort(); }
  void RefreshSlots(RopeManager&) override { std::abort(); }
  uint8_t OwnerKind() override { std::abort(); }
  void Splat(RopeManager&, Rope&, float) override { std::abort(); }
  void EventRope(RopeManager&, Rope&) override { std::abort(); }
  bool Instance(uint32_t) override { std::abort(); }
  void PlaceEffect(Rope&) override { std::abort(); }
  bool Velocity(Vec3*) override { std::abort(); }
  Vec3 ActorPosition() override { std::abort(); }
  bool SwayOn() override { std::abort(); }
  const SwayBlock* SwayGlobal() override { std::abort(); }
  const SwayBlock& SwayDefault() override { std::abort(); }
  bool SwayAssetType(const RopeConfig&, uint32_t*) override { std::abort(); }
  const SwayBlock& SwayAsset(const RopeConfig&) override { std::abort(); }
  bool SuitFlag() override { std::abort(); }
  bool ForceStrands() override { std::abort(); }
  uint64_t KindConfig(int32_t) override { std::abort(); }
  uint32_t TubeInstance(const RopeManager&) override { std::abort(); }
  uint32_t CapInstance(const RopeManager&) override { std::abort(); }
  uint32_t SplatInstance(const RopeManager&, int64_t) override { std::abort(); }
  uint32_t SoundEntity(const RopeManager&) override { std::abort(); }
  uint32_t StrandInstance(const RopeManager&) override { std::abort(); }
  bool SplatJoint(uint32_t, Vec3*) override { std::abort(); }
  void Fade(uint32_t, float) override { std::abort(); }
  uint64_t DissolveSound(const RopeConfig&) override { std::abort(); }
  bool UpSource(Vec3*) override { std::abort(); }
  void Callback(RopeManager&, Rope&) override { std::abort(); }
  void Submit(RopeManager&) override { std::abort(); }
  void FreeInstances(Rope&, HeroRope&) override { std::abort(); }
  void Arrived(const Rope&) override { std::abort(); }
  void Effects(Rope&) override { std::abort(); }
};

Mat4 random_mat(Rng& r) {
  Mat4 m;
  for (auto& row : m.r) row = {r.wild(2), r.wild(2), r.wild(2), r.chance(80) ? 0.0f : r.uni(-1, 1)};
  m.r[3] = {r.wild(300), r.wild(300), r.wild(300), r.chance(80) ? 1.0f : r.uni(-1, 2)};
  return m;
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 200000;
  ts::Checker k{"webline_far_end_oracle"};
  Rng r(1);
  o.exe.patch_jump(0x28a8970, (const void*)&s_slotOf);
  o.exe.patch_jump(0x60df50, (const void*)&s_world);
  o.exe.patch_jump(0x378800, (const void*)&s_pos);
  o.exe.patch_jump(0x2b16f60, (const void*)&s_hasLocator);
  o.exe.patch_jump(0x2b16f20, (const void*)&s_hasJoint);
  o.exe.patch_jump(0x2b15fe0, (const void*)&s_locator);
  o.exe.patch_jump(0x2b15dc0, (const void*)&s_joint);
  // .data 0xa019980, the identity a slot without an object uses, is set by a dynamic initializer the oracle's image
  // does not run (its static bytes hold only the first 1).
  o.exe.ref<Mat4>(0xa019980) = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
  auto o_far = o.fn<MSABI Vec3* (*)(const Rope*, Vec3*)>(0xaad4c0);
  static const uint32_t kHandles[] = {0, 0x101, 0x102, 0x103, 0x104, 0x105};
  static const uint32_t kJoints[] = {0, 0xaf7a521c, 0xf5e6fda9, 0x12345678};

  int nLoc = 0, nSkel = 0, nNone = 0;
  static Rope R;
  Calls calls;
  for (int i = 0; i < n; ++i) {
    for (int e = 0; e < 3; e++) {
      const Mat4 m = random_mat(r), w = random_mat(r);
      std::memcpy(g_obj[e], &m, sizeof m);
      std::memcpy(g_obj[e] + 0x100, &w, sizeof w);
      g_obj[e][0x5f] = e == 1 ? 1 : 0;
    }
    g_locJoint = kJoints[r.next() % 4];
    g_skelJoint = kJoints[r.next() % 4];
    g_locMat = random_mat(r);
    g_skelMat = random_mat(r);
    R.captured = uint8_t(r.chance(30));
    R.user = uint32_t(r.next() & 0x33);
    R.far_entity = kHandles[r.next() % 6];
    R.far_joint = kJoints[r.next() % 4];
    R.flags = uint8_t(r.next());
    R.far_local = r.vec(50);
    R.far_world = r.vec(300);
    R.cap_world = r.vec(300);
    Vec3 want;
    o_far(&R, &want);
    const Vec3 got = FarEnd(R, calls);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&got), 12}, {reinterpret_cast<const uint8_t*>(&want), 12},
               "0xaad4c0 far end", i);
    const uint8_t* ob = object_of(R.far_entity);
    if (ob && ob[0x5f] == 0 && R.far_joint && !(R.captured && (R.user & 0x11) == 1)) {
      if (R.far_joint == g_locJoint) nLoc++;
      else if (R.far_joint == g_skelJoint) nSkel++;
      else nNone++;
    }
  }
  std::fprintf(stderr, "0xaad4c0: %d locator, %d skeleton joint, %d missing joint far ends\n", nLoc, nSkel, nNone);
  return k.report();
}
