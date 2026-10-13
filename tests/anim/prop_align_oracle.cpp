// Oracle test of ProceduralJointAlign (msm2/prop_align.h): the job's per-instance function 0x32664b0 with the handle lookup 0x28a8970, the model's
// joint lookup 0x2afca90 and the guest joint's matrix 0x2b15dc0 patched to stubs (the pose read 0x2b15e60, Mat4_Mul 0x31151c0, the affine inverse
// 0x3117860, 0x3123850, 0x31233f0, 0x311e5a0, the row lengths 0x40e0a0 and the basis fix 0x3265ac0 with 0x3128b70, 0x3127690 and 0x43ef00 run for real), the blend step vf11 0x3265520 (vf10 a stub, vf12 / vf13 the
// originals, the component's removal 0x29ba570 a stub), the blend out 0x3266290 and the pose write 0x2b12ce0, on random components: rigid, scaled and
// degenerate matrices, non-finite values, joints the model lacks, the auto weight with and without its two joints, every flag. Compares bit for bit.
// Needs the game files. Usage: prop_align_oracle [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "msm2/prop_align.h"
#include "oracle.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::propalign;

#define MSABI __attribute__((ms_abi))

namespace {

struct Rng {
  uint64_t s = 0x70726f70616c676eull;
  uint64_t next() {
    uint64_t z = (s += 0x9e3779b97f4a7c15ull);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
  }
  float uni(float a, float b) { return a + (b - a) * float((next() >> 40) * 0x1p-24); }
  bool chance(int pct) { return int(next() % 100) < pct; }
  float wild(float a) {
    static const float k[] = {NAN, INFINITY, -INFINITY, 0.0f, -0.0f, 1e-20f, 1e20f};
    return k[next() % 7] * (chance(50) ? 1.0f : a);
  }
};

template <class T> void Put(uint8_t* p, size_t off, T x) { std::memcpy(p + off, &x, sizeof x); }
template <class T> T Get(const uint8_t* p, size_t off) {
  T v;
  std::memcpy(&v, p + off, sizeof v);
  return v;
}

// A transform as the game has them (an orthonormal basis, a scale per row, a position), or broken ones: a zero or tiny row, wild components.
Mat4 RandomMat(Rng& r, int wildPct) {
  const Vec3 dir{r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)}, up{r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)};
  Mat4 m = BasisFromDirPos({r.uni(-30, 30), r.uni(-30, 30), r.uni(-30, 30)}, dir, up);
  if (r.chance(30)) {
    for (int i = 0; i < 3; ++i) {
      const float s = r.chance(10) ? r.uni(0.0f, 1e-7f) : r.uni(0.3f, 3.0f);
      m.r[i].x *= s, m.r[i].y *= s, m.r[i].z *= s;
    }
  }
  if (r.chance(wildPct)) {
    for (int n = int(r.next() % 3) + 1; n > 0; --n) (&m.r[r.next() % 4].x)[r.next() % 4] = r.wild(3.0f);
  }
  if (r.chance(wildPct)) {  // one zero row, sometimes two (the basis fix's zero cross)
    const int row = int(r.next() % 3);
    m.r[row] = {0, 0, 0, 0};
    if (r.chance(40)) m.r[(row + 1 + int(r.next() % 2)) % 3] = {0, 0, 0, 0};
  }
  return m;
}

constexpr int kModelJoints = 8, kEntries = 6;
constexpr uint32_t kJointHash = 0x1000;  // joint i is kJointHash + i; other hashes are not in the model
alignas(32) uint8_t g_comp[0x100], g_holder[0x20], g_prius[0x40], g_inst[0x100], g_model[0x140], g_skeleton[0x10], g_records[kModelJoints][16];
alignas(32) uint8_t g_object[2][0x60];
alignas(32) Mat4 g_pose[kModelJoints], g_guestJoint;
alignas(32) JointEntry g_entries[kEntries];
void* g_instRef = g_inst;
void* g_slot[2];
bool g_present[2];
uint32_t g_guestJointHash;
int g_removed;
uint64_t g_vtable[14];

void need(bool ok) {
  if (!ok) std::abort();
}

MSABI void** s_slotOf(const uint32_t* h) {
  need(*h == 0x101 || *h == 0x102);
  return g_present[*h - 0x101] ? &g_slot[*h - 0x101] : nullptr;
}
MSABI uint8_t* s_jointOf(const uint8_t* model, uint32_t hash) {
  need(model == g_model);
  return hash - kJointHash < uint32_t(kModelJoints) ? g_records[hash - kJointHash] : nullptr;
}
MSABI Mat4* s_guestJoint(const uint8_t* obj, Mat4* out, uint32_t hash) {
  need(obj == g_object[1] && hash == g_guestJointHash);
  *out = g_guestJoint;
  return out;
}
MSABI void s_noop(uint8_t*) {}
MSABI void s_remove(uint8_t* comp, int) {
  need(comp == g_comp);
  ++g_removed;
}

Align ReadAlign() {
  Align c;
  c.target = Get<Mat4>(g_comp, 0x48);
  c.guestOffset = Get<Vec3>(g_comp, 0x94);
  c.blend = Get<float>(g_comp, 0xc4);
  c.blendTime = Get<float>(g_comp, 0xc8);
  c.rate = Get<float>(g_comp, 0xcc);
  c.blendTarget = Get<float>(g_comp, 0xd0);
  c.flags = g_comp[0xd4];
  return c;
}
void WriteAlign(const Align& c) {
  Put(g_comp, 0x48, c.target);
  Put(g_comp, 0x94, c.guestOffset);
  Put(g_comp, 0xc4, c.blend);
  Put(g_comp, 0xc8, c.blendTime);
  Put(g_comp, 0xcc, c.rate);
  Put(g_comp, 0xd0, c.blendTarget);
  g_comp[0xd4] = c.flags;
}
std::span<const uint8_t> Bytes(const auto& v) { return {reinterpret_cast<const uint8_t*>(&v), sizeof v}; }

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 1 ? std::atoi(argv[1]) : 1000000;
  // mutant: a hand mutant of the port (1 .. 3), which the run must catch.
  const int mutant = argc > 2 ? std::atoi(argv[2]) : 0;
  ts::Checker k{"prop_align_oracle"};
  Rng r;
  o.exe.patch_jump(0x28a8970, (const void*)&s_slotOf);
  o.exe.patch_jump(0x2afca90, (const void*)&s_jointOf);
  o.exe.patch_jump(0x2b15dc0, (const void*)&s_guestJoint);
  o.exe.patch_jump(0x29ba570, (const void*)&s_remove);
  // .data 0xa019980 (the identity matrix of an actor without an object) and 0xa0199c0 (the identity quaternion) are set by dynamic initializers
  // the oracle's image does not run.
  const Mat4 identity{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
  o.exe.ref<Mat4>(0xa019980) = identity;
  o.exe.ref<Quat>(0xa0199c0) = {0, 0, 0, 1};
  auto o_process = o.fn<MSABI void (*)(uint8_t*)>(0x32664b0);
  auto o_blend = o.fn<MSABI void (*)(uint8_t*, float)>(0x3265520);
  auto o_blendOut = o.fn<MSABI void (*)(uint8_t*, float, char)>(0x3266290);
  auto o_apply = o.fn<MSABI void (*)(uint8_t*, const int16_t*, int, const Mat4*)>(0x2b12ce0);

  // The fixed pointers: component +8 -> holder +0x10 -> Prius; +0x10 -> the actor's reference -> the model instance (+0x5f kind 0, +0x80 the model whose
  // +0x138 skeleton has the 16-byte joint records at +8, +0xd8 the model matrices); +0xb0 the entries.
  for (int i = 0; i < 14; ++i) g_vtable[i] = reinterpret_cast<uint64_t>(&s_noop);
  g_vtable[12] = o.exe.base + 0x3265620;
  g_vtable[13] = o.exe.base + 0x3265630;
  Put(g_holder, 0x10, static_cast<void*>(g_prius));
  Put(g_inst, 0x80, static_cast<void*>(g_model));
  Put(g_inst, 0xd8, static_cast<void*>(g_pose));
  Put(g_model, 0x138, static_cast<void*>(g_skeleton));
  Put(g_skeleton, 8, static_cast<void*>(g_records));
  g_slot[0] = g_object[0], g_slot[1] = g_object[1];

  uint64_t autoCases = 0, cached = 0, missing = 0, fromGuest = 0;
  for (int i = 0; i < n; ++i) {
    const int wildPct = r.chance(15) ? 25 : 0;
    std::memset(g_comp, 0, sizeof g_comp);
    Put(g_comp, 0, static_cast<void*>(g_vtable));
    Put(g_comp, 8, reinterpret_cast<uint64_t>(g_holder) | (r.next() & 1));
    Put(g_comp, 0x10, static_cast<void*>(&g_instRef));
    Put<uint32_t>(g_comp, 0xa0, 0x101);
    Put<uint32_t>(g_comp, 0xa4, 0x102);
    Put(g_comp, 0xb0, static_cast<void*>(g_entries));
    const uint32_t count = uint32_t(r.next() % (kEntries + 1));
    Put<uint32_t>(g_comp, 0xb8, count);
    const auto pick = [&] { return r.chance(8) ? 0x2000u : kJointHash + uint32_t(r.next() % kModelJoints); };
    const uint32_t start = r.chance(10) ? 0 : pick(), end = r.chance(10) ? 0 : (r.chance(5) ? start : pick());
    Put(g_prius, 0x1c, start);
    Put(g_prius, 0x2c, end);
    for (Mat4& m : g_pose) m = RandomMat(r, wildPct);
    for (int e = 0; e < 2; ++e) {
      Put(g_object[e], 0, RandomMat(r, wildPct));
      g_object[e][0x5f] = 0;
      g_present[e] = true;
      g_slot[e] = g_object[e];
    }
    Align c{};
    c.target = RandomMat(r, wildPct);
    c.guestOffset = {r.uni(-3, 3), r.uni(-3, 3), r.uni(-3, 3)};
    c.blend = r.chance(50) ? 1.0f : r.chance(10) ? r.wild(1.0f) : r.uni(0.0f, 1.0f);
    c.blendTime = r.uni(0.0f, 2.0f);
    c.rate = r.chance(40) ? 1e30f : r.chance(5) ? r.wild(1.0f) : r.uni(0.0f, 20.0f);
    c.blendTarget = r.chance(45) ? 1.0f : r.chance(80) ? 0.0f : r.uni(0.0f, 1.0f);
    c.flags = uint8_t(r.next()) & uint8_t(r.chance(60) ? 0x4f : 0x5f);
    WriteAlign(c);
    g_guestJointHash = r.chance(10) ? 0x3000 : 0;
    Put(g_comp, 0xc0, g_guestJointHash);
    g_guestJoint = RandomMat(r, wildPct);
    // An actor without an object reads as the identity; the guest joint's path needs the object.
    const bool hostObject = !r.chance(5), guestObject = g_guestJointHash != 0 || !r.chance(5);
    if (!hostObject) g_slot[0] = nullptr;
    if (!guestObject) g_slot[1] = nullptr;
    for (uint32_t e = 0; e < kEntries; ++e) {
      JointEntry& j = g_entries[e];
      j.joint = pick();
      j.weight = r.chance(40) ? -1.0f : r.chance(5) ? r.wild(1.0f) : r.uni(-0.2f, 1.2f);
      j.delta = RandomMat(r, 0);
      j.pose = RandomMat(r, wildPct);
      j.applied = {r.uni(-30, 30), r.uni(-30, 30), r.uni(-30, 30)};
      if (j.joint - kJointHash < uint32_t(kModelJoints) && r.chance(20)) {  // the pose the last apply left
        const Vec4& t = g_pose[j.joint - kJointHash].r[3];
        j.applied = {t.x, t.y, t.z};
        if (e < count) ++cached;
      }
      if (e < count && j.joint == 0x2000) ++missing;
    }
    JointEntry mine[kEntries];
    std::memcpy(mine, g_entries, sizeof mine);
    const Mat4 host = hostObject ? Get<Mat4>(g_object[0], 0) : identity;
    Mat4 guest = guestObject ? Get<Mat4>(g_object[1], 0) : identity;
    if (g_guestJointHash != 0) guest = Mul(g_guestJoint, guest);  // 3266776..3266785: 0x2b15dc0's matrix times the object's
    const JointFn joint = [](uint32_t hash) -> const Mat4* { return hash - kJointHash < uint32_t(kModelJoints) ? &g_pose[hash - kJointHash] : nullptr; };
    Align mc = c;
    if (mutant == 1) mc.flags ^= kFromGuest;                  // the other side's weights
    if (mutant == 2) std::swap(mc.target.r[3].x, mc.target.r[3].z);  // a target with two coordinates exchanged
    Process(mc, start, mutant == 3 ? 0 : end, host, guest, {mine, count}, joint);  // 3: no auto weight
    o_process(g_comp);
    k.eq_bytes(Bytes(mine), Bytes(g_entries), "0x32664b0 entries", uint64_t(i));
    if (start - kJointHash < uint32_t(kModelJoints) && end - kJointHash < uint32_t(kModelJoints)) ++autoCases;
    fromGuest += (c.flags & kFromGuest) != 0;
    if (mutant) continue;

    // 0x2b12ce0 on one joint of the pose with one of the deltas.
    {
      const int16_t index = int16_t(r.next() % kModelJoints);
      const Mat4 delta = r.chance(70) && count ? g_entries[r.next() % count].delta : RandomMat(r, 25);
      const Mat4 got = Apply(g_pose[index], delta);
      o_apply(g_inst, &index, 1, &delta);
      k.eq_bytes(Bytes(got), Bytes(g_pose[index]), "0x2b12ce0 model matrix", uint64_t(i));
    }
    // vf11 0x3265520.
    {
      g_removed = 0;
      g_present[0] = true;
      const float dt = r.chance(10) ? 0.0f : r.chance(3) ? r.wild(1.0f) : r.uni(0.0f, 0.1f);
      Align mine2 = c;
      const bool kept = BlendStep(mine2, dt);
      o_blend(g_comp, dt);
      const Align theirs = ReadAlign();
      k.eq_u32(uint32_t(!kept), uint32_t(g_removed), "0x3265520 removal", uint64_t(i));
      k.eq_bytes(Bytes(mine2.blend), Bytes(theirs.blend), "0x3265520 blend", uint64_t(i));
      k.eq_u32(mine2.flags, theirs.flags, "0x3265520 flags", uint64_t(i));
    }
    // 0x3266290.
    {
      WriteAlign(c);
      const float time = r.chance(20) ? r.uni(0.0f, 2e-4f) : r.chance(3) ? r.wild(1.0f) : r.uni(0.0f, 2.0f);
      const bool remove = r.chance(50);
      Align mine3 = c;
      BlendOut(mine3, time, remove);
      o_blendOut(g_comp, time, char(remove));
      const Align theirs = ReadAlign();
      k.eq_bytes(Bytes(mine3.blendTime), Bytes(theirs.blendTime), "0x3266290 time", uint64_t(i));
      k.eq_bytes(Bytes(mine3.rate), Bytes(theirs.rate), "0x3266290 rate", uint64_t(i));
      k.eq_bytes(Bytes(mine3.blendTarget), Bytes(theirs.blendTarget), "0x3266290 target", uint64_t(i));
      k.eq_u32(mine3.flags, theirs.flags, "0x3266290 flags", uint64_t(i));
    }
  }
  std::fprintf(stderr, "0x32664b0: %d components, %llu with both auto weight joints, %llu from the guest's side, %llu entries on a kept pose, %llu on a missing joint\n",
               n, (unsigned long long)autoCases, (unsigned long long)fromGuest, (unsigned long long)cached, (unsigned long long)missing);
  return k.report();
}
