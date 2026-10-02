// Oracle test of port/ik/solve.cpp: the original cone limit 0x28e9ac0, relax 0x28e9500, setup 0x28e9c60, write-back
// 0x28eb360 and chain solve 0x28ea350 from Spider-Man2.exe (mapped at 0x140000000, CRT imports bound to Wine's
// ucrtbase.dll) and the port on the same random chains (2-6 joints, Peter's rig has 3; the chain solve from 3, see
// ik.h), bones, weights, posed matrices and targets. Compared bit for bit: the positions, the matrices, the return
// values and result codes. Needs the game files.
//
//   ik_solve_oracle [cases]
#include <asm/prctl.h>
#include <immintrin.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "../math/pe.h"
#include "msm2/ik.h"

using namespace msm2;
using namespace msm2::ik;

#define MSABI __attribute__((ms_abi))

namespace {

const char* EXE = "/Games/MSM2/Spider-Man2.exe";
const char* UCRT = "/Games/prefixes/msm2/pfx/drive_c/windows/system32/ucrtbase.dll";

pe::Image g_exe, g_ucrt;
uint64_t RVA(uint64_t rva) { return g_exe.base + rva; }

MSABI uint64_t stub_zero() { return 0; }
MSABI void stub_void() {}
thread_local uint8_t t_thread_data[4096];
MSABI void* stub_tlsget(uint32_t) { return t_thread_data; }
MSABI void* w_memset(void* d, int c, size_t n) { return std::memset(d, c, n); }
MSABI void* w_memmove(void* d, const void* s, size_t n) { return std::memmove(d, s, n); }

void load_images() {
  std::string home = getenv("HOME");
  g_ucrt = pe::map(home + UCRT);
  pe::bind_imports(g_ucrt, [](const std::string&, const std::string& n) -> uint64_t {
    if (n == "GetLastError" || n == "__wine_dbg_get_channel_flags" || n == "IsBadStringPtrA")
      return (uint64_t)&stub_zero;
    if (n == "SetLastError") return (uint64_t)&stub_void;
    if (n == "TlsGetValue") return (uint64_t)&stub_tlsget;
    return 0;
  });
  for (uint8_t* q = (uint8_t*)g_ucrt.base; q + 8 < (uint8_t*)(g_ucrt.base + g_ucrt.size); ++q)
    if (q[0] == 0xff && std::memcmp(q + 1, "msvcrt", 7) == 0) q[0] = 0;
  g_exe = pe::map(home + EXE);
  pe::bind_imports(g_exe, [](const std::string& dll, const std::string& n) -> uint64_t {
    if (dll == "vcruntime140.dll") {
      if (n == "memset") return (uint64_t)&w_memset;
      if (n == "memcpy" || n == "memmove") return (uint64_t)&w_memmove;
      return 0;
    }
    if (dll.rfind("api-ms-win-crt-", 0) == 0 || dll == "ucrtbase.dll") {
      auto it = g_ucrt.exports.find(n);
      return it == g_ucrt.exports.end() ? 0 : it->second;
    }
    return 0;
  });
}

// The frame allocator the solver takes its scratch from: scope open 0x2af35f0, alloc 0x2af4500(size, align, flags)
// and 0x2af4490(size, 0, 0), scope close 0x2af3660. Scopes nest (the write-back opens one inside the chain's).
alignas(64) uint8_t g_arena[1 << 16];
size_t g_arenaUsed;
MSABI void o_scope(size_t* s) { *s = g_arenaUsed; }
MSABI void o_close(size_t* s) { g_arenaUsed = *s; }
MSABI void* o_alloc(size_t n, size_t align, int) {
  if (align < 16) align = 16;
  g_arenaUsed = (g_arenaUsed + align - 1) & ~(align - 1);
  void* p = g_arena + g_arenaUsed;
  g_arenaUsed += n;
  if (g_arenaUsed > sizeof g_arena) std::abort();
  return p;
}

void patch_entry(uint64_t rva, void* target) {
  uint8_t* s = (uint8_t*)RVA(rva);
  s[0] = 0x48, s[1] = 0xb8;
  std::memcpy(s + 2, &target, 8);
  s[10] = 0xff, s[11] = 0xe0;
}

alignas(16) uint8_t g_teb[0x2000];
void thread_setup() {
  _mm_setcsr(_mm_getcsr() | 0x8040);
  uint64_t self = (uint64_t)g_teb;
  std::memcpy(g_teb + 0x30, &self, 8);
  if (syscall(SYS_arch_prctl, ARCH_SET_GS, self) != 0) {
    std::perror("arch_prctl");
    std::abort();
  }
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
  float uni(float a, float b) { return a + (b - a) * (float)((next() >> 40) * 0x1p-24); }
  float f(float s) { return uni(-s, s); }
  bool chance(int pct) { return int(next() % 100) < pct; }
  Vec3 v(float s) { return {f(s), f(s), f(s)}; }
  Vec3 unit() {
    for (;;) {
      Vec3 p = v(1.0f);
      float l = __builtin_sqrtf(p.x * p.x + p.y * p.y + p.z * p.z);
      if (l > 0.1f && l <= 1.0f) return {p.x / l, p.y / l, p.z / l};
    }
  }
};

// A rotation (from a random unit quaternion), scaled by s, translated by t.
Mat4 Pose(Rng& r, Vec3 t, float s) {
  Vec3 a = r.unit();
  float ang = r.f(3.14159f), sn = __builtin_sinf(ang * 0.5f), c = __builtin_cosf(ang * 0.5f);
  float x = a.x * sn, y = a.y * sn, z = a.z * sn, w = c;
  Mat4 m{};
  m.r[0] = {s * (1 - 2 * (y * y + z * z)), s * 2 * (x * y + z * w), s * 2 * (x * z - y * w), 0.0f};
  m.r[1] = {s * 2 * (x * y - z * w), s * (1 - 2 * (x * x + z * z)), s * 2 * (y * z + x * w), 0.0f};
  m.r[2] = {s * 2 * (x * z + y * w), s * 2 * (y * z - x * w), s * (1 - 2 * (x * x + y * y)), 0.0f};
  m.r[3] = {t.x, t.y, t.z, 1.0f};
  return m;
}

// One random chain over posed matrices: joints in a rough line from a root near `base`.
struct Case {
  IkChain chain{};
  IkJoint joints[8]{};
  IkBone bones[8]{};
  Mat4 mats[8]{};
  Mat4 target{};
  float weights[8][2]{}, rest[8]{};
  Vec3 pos[8]{};
};

void MakeCase(Rng& r, Case& c) {
  const int n = r.chance(60) ? 3 : 2 + int(r.next() % 5);
  c.chain.tolerance = r.chance(80) ? 0.005f : r.uni(0.0f, 0.1f);
  c.chain.hash = r.chance(30) ? 0x6c8e2082u : r.chance(30) ? 0x96811de1u : (uint32_t)r.next();
  c.chain.jointCount = (uint8_t)n;
  c.chain.boneCount = (uint8_t)(n - 1);
  c.chain.flags = (uint8_t)r.next();
  c.chain.axis = r.chance(10) ? r.v(1.0f) : r.unit();
  c.chain.pole = r.unit();
  c.chain.endDir = r.unit();
  Vec3 p = r.v(50.0f);
  Vec3 dir = r.unit();
  const float scale = r.chance(80) ? 1.0f : r.uni(0.5f, 2.0f);
  for (int i = 0; i < n; ++i) {
    c.joints[i].matrix = (uint8_t)i;
    c.joints[i].flags = (uint8_t)(r.chance(50) ? 1 : 0);
    c.joints[i].bendDir = r.chance(10) ? r.v(1.0f) : r.unit();
    c.joints[i].restDir = r.unit();
    c.mats[i] = Pose(r, p, scale);
    const float len = r.chance(5) ? 0.0f : r.uni(0.05f, 0.5f);
    Vec3 bend = r.v(0.3f);
    p = {p.x + (dir.x + bend.x) * len, p.y + (dir.y + bend.y) * len, p.z + (dir.z + bend.z) * len};
  }
  for (int i = 0; i + 1 < n; ++i) {
    c.bones[i].a = (uint8_t)i;
    c.bones[i].b = (uint8_t)(i + 1);
    c.bones[i].weightA = r.chance(50) ? 0.5f : r.uni(0.0f, 1.0f);
    c.bones[i].weightB = r.chance(50) ? 0.5f : r.uni(0.0f, 1.0f);
    c.weights[i][0] = r.chance(20) ? 0.0f : r.uni(0.0f, 1.0f);
    c.weights[i][1] = r.chance(20) ? 0.0f : r.uni(0.0f, 1.0f);
    c.rest[i] = r.uni(0.0f, 0.6f);
  }
  const Vec3 root{c.mats[0].r[3].x, c.mats[0].r[3].y, c.mats[0].r[3].z};
  c.target = Pose(r, {root.x + r.f(1.2f), root.y + r.f(1.2f), root.z + r.f(1.2f)}, 1.0f);
  if (r.chance(5)) c.target.r[3].w = r.uni(0.0f, 2.0f);
  for (int i = 0; i < n; ++i) c.pos[i] = r.chance(10) ? Vec3{0.0f, 0.0f, 0.0f} : Vec3{r.f(0.8f), r.f(0.8f), r.f(0.8f)};
}

// A random skeleton in depth-first order (model space), and a rig section of 1-6 chains of 3-5 joints along its
// branches, laid out like model section 0x9a434b29.
struct Actor {
  int n = 0;
  Mat4 pose[64]{};
  uint16_t desc[64]{};
  alignas(16) uint8_t rig[0x1000]{};
  Slot slots[8]{};
  uint32_t mask = 0;
  Mat4 world{};
};

void Grow(Rng& r, Actor& a, Vec3 p, int depth) {
  const int i = a.n++;
  a.pose[i] = Pose(r, p, r.chance(90) ? 1.0f : r.chance(70) ? r.uni(0.5f, 2.0f) : 1e-9f);
  const int children = depth >= 6 ? 0 : int(r.next() % 4);
  for (int c = 0; c < children && a.n < 60; ++c) {
    const Vec3 d = r.unit();
    const float len = r.uni(0.05f, 0.5f);
    Grow(r, a, {p.x + d.x * len, p.y + d.y * len, p.z + d.z * len}, depth + 1);
  }
  a.desc[i] = uint16_t(a.n - i - 1);
}

void MakeActor(Rng& r, Actor& a) {
  do {
    a.n = 0;
    Grow(r, a, r.v(2.0f), 0);
  } while (a.n < 12);
  a.world = Pose(r, r.v(100.0f), 1.0f);
  int starts[6], lens[6], cc = 0;
  for (int tries = 0; cc < 6 && tries < 40; ++tries) {
    const int s = int(r.next() % a.n), len = r.chance(70) ? 3 : 3 + int(r.next() % 3);
    int k = s, got = 1;
    while (got < len && a.desc[k] > 0) ++k, ++got;
    if (got == len) starts[cc] = s, lens[cc++] = len;
  }
  int jointCount = 0, boneCount = 0;
  for (int c = 0; c < cc; ++c) jointCount += lens[c], boneCount += lens[c] - 1;
  RigHeader& h = *reinterpret_cast<RigHeader*>(a.rig);
  h.chains = 0x20;
  h.joints = h.chains + cc * sizeof(IkChain);
  h.bones = h.joints + jointCount * sizeof(IkJoint);
  h.jointList = h.bones + boneCount * sizeof(IkBone);
  h.size = h.jointList + jointCount * 2;
  h.chainCount = uint8_t(cc);
  h.jointCount = uint8_t(jointCount);
  auto* chains = reinterpret_cast<IkChain*>(a.rig + h.chains);
  auto* joints = reinterpret_cast<IkJoint*>(a.rig + h.joints);
  auto* bones = reinterpret_cast<IkBone*>(a.rig + h.bones);
  auto* list = reinterpret_cast<uint16_t*>(a.rig + h.jointList);
  int j0 = 0, b0 = 0;
  for (int c = 0; c < cc; ++c) {
    IkChain& ch = chains[c];
    ch.tolerance = r.chance(80) ? 0.005f : r.uni(0.0f, 0.1f);
    ch.hash = r.chance(30) ? 0x6c8e2082u : r.chance(30) ? 0x96811de1u : (uint32_t)r.next();
    ch.joint0 = uint16_t(j0);
    ch.bone0 = uint16_t(b0);
    ch.flags = (uint8_t)r.next();
    ch.jointCount = uint8_t(lens[c]);
    ch.boneCount = uint8_t(lens[c] - 1);
    ch.endDir = r.unit();
    ch.axis = r.chance(10) ? r.v(1.0f) : r.unit();
    ch.pole = r.unit();
    for (int i = 0; i < lens[c]; ++i) {
      IkJoint& jt = joints[j0 + i];
      jt.restDir = r.unit();
      jt.bendDir = r.chance(10) ? r.v(1.0f) : r.unit();
      jt.matrix = uint8_t(j0 + i);
      jt.flags = uint8_t(r.chance(50) ? 1 : 0);
      list[j0 + i] = uint16_t(starts[c] + i);
    }
    for (int i = 0; i + 1 < lens[c]; ++i) {
      IkBone& b = bones[b0 + i];
      b.a = uint8_t(i);
      b.b = uint8_t(i + 1);
      b.weightA = r.chance(50) ? 0.5f : r.uni(0.0f, 1.0f);
      b.weightB = r.chance(50) ? 0.5f : r.uni(0.0f, 1.0f);
    }
    Slot& s = a.slots[c];
    s.weight = r.chance(30) ? 1.0f : r.uni(0.0f, 1.0f);
    s.flags = (uint8_t)r.next();
    s.result = (uint8_t)r.next();
    const Vec4 root = a.pose[starts[c]].r[3];
    s.target = Mul(Pose(r, {root.x + r.f(1.2f), root.y + r.f(1.2f), root.z + r.f(1.2f)}, 1.0f), a.world);
    j0 += lens[c];
    b0 += lens[c] - 1;
  }
  a.mask = r.chance(20) ? (uint32_t)r.next() : 0xffffffffu;
}

// The objects 0x28eada0 reads: per-actor block (+0 handle, +4 chain mask, +0x50 slots, +0x58 joint buffer), the pose
// object from the handle (0x2cf61a0; +0 world, +0x80 model, +0xd8 joint matrices), the model (+0x138 hierarchy with
// 16-byte entries at +8, descendants at entry +4; +0x180 rig).
alignas(16) uint8_t g_poseObj[0x100];
MSABI void* o_resolvePose(void*) { return g_poseObj; }

bool Same(const void* a, const void* b, size_t n) { return std::memcmp(a, b, n) == 0; }

// The stores 0x28e90f0 / 0x28e92d0: the locator's model matrix (0x2b15fe0), and the actor's block found through the
// service's handle map (0x2c049b0 none, 0x3093b20 index 0 into svc +0x50; 0x312b110 stubbed).
Mat4 g_locModel;
MSABI const Mat4* o_locator(void*, Mat4*, uint32_t) { return &g_locModel; }
const int16_t g_blockIndex = 0;
MSABI const int16_t* o_blockIndex(void*, uint32_t) { return &g_blockIndex; }
// The ground probe 0x325eba0: the query filter's type (0x2bcdee0; its other setters stubbed) and the queries
// 0x2c006d0(world, &handle, &filter, &from, &to, 0, 2, -) captured.
GroundRay g_rays[4];
int g_rayCount;
MSABI void* o_filterInit(uint32_t* q, uint32_t type) {
  *q = type;
  return q;
}
MSABI uint32_t* o_query(void*, uint32_t* handle, const uint32_t* q, const Vec3* from, const Vec3* to, uint8_t,
                        uint8_t, void*) {
  g_rays[g_rayCount & 3] = {*from, *to, *q};
  *handle = uint32_t(0x100 + g_rayCount++);
  return handle;
}

using GroundProbeFn = MSABI void (*)(void*, void*, const Mat4*, const Mat4*);
using StoreMatrixFn = MSABI uint8_t (*)(void*, uint32_t, uint32_t, const Mat4*, float, uint8_t);
using StorePointFn = MSABI uint8_t (*)(void*, uint32_t, uint32_t, const Vec3*, float, uint8_t);

// IKManager (mgr +0x10 owner, +0x50 entries, +0x58 count, +0x5d snap); vf11 finds the animation component through
// the owner (0x29bd860 / 0x29bea20, stubbed) and reads its outputs at +0x6a4.
alignas(16) uint8_t g_animComp[0x6a4 + sizeof(AnimOutputs)];
MSABI void* o_findComponent(void*, void*) { return g_animComp; }

const uint32_t kHashes[] = {0x1cd17317, 0xbb15a07f, 0x2b230901, 0xa8a6e397, 0x6c8e2082, 0x96811de1, 0x12345678};
uint32_t PickHash(Rng& r) { return r.chance(90) ? kHashes[r.next() % 7] : (uint32_t)r.next(); }
float PickFloat(Rng& r) {
  switch (r.next() % 8) {
    case 0: return 0.0f;
    case 1: return -0.0f;
    case 2: return 1.0f;
    case 3: return __builtin_nanf("");
    case 4: return r.uni(0.0f, 0.02f);
    default: return r.f(2.0f);
  }
}

// Checks Output 0x28cbff0, the setters 0x325e410 / 0x325e620 / 0x325e480 / 0x325e670 and UpdateWeights vf11
// 0x325da60 on one random manager; bad[0..2] count the mismatches.
void ManagerCase(Rng& r, uint64_t i, uint64_t* bad) {
  using OutputFn = MSABI uint8_t (*)(void*, Vec4*, uint32_t);
  using HashFn = MSABI void (*)(void*, uint32_t);
  using BlendToFn = MSABI void (*)(void*, uint32_t, float, float);
  using BlendOffFn = MSABI void (*)(void*, uint32_t, float);
  using WeightsFn = MSABI void (*)(void*, float);
  AnimOutputs& out = *reinterpret_cast<AnimOutputs*>(g_animComp + 0x6a4);
  out.count = r.chance(10) ? 129 : uint32_t(r.next() % 6);
  for (uint32_t k = 0; k < 129; ++k) {
    out.hash[k] = PickHash(r);
    out.value[k] = {PickFloat(r), r.f(1.0f), r.f(1.0f), r.f(1.0f)};
  }
  const uint32_t probe = PickHash(r);
  Vec4 vo{}, vp{};
  const uint8_t fo = ((OutputFn)RVA(0x28cbff0))(g_animComp, &vo, probe);
  const bool fp = Output(out, probe, vp);
  if ((fo != fp || !Same(&vo, &vp, sizeof vo)) && bad[0]++ < 5) std::printf("output %llu differs\n", (unsigned long long)i);

  Entry entries[8], exeEntries[8];
  const uint32_t count = uint32_t(r.next() % 9);
  for (Entry& e : entries) {
    for (size_t b = 0; b < sizeof e; ++b) reinterpret_cast<uint8_t*>(&e)[b] = (uint8_t)r.next();
    e.hash = PickHash(r);
    e.weight = PickFloat(r);
    e.targetWeight = PickFloat(r);
    e.rate = r.chance(80) ? r.uni(0.0f, 30.0f) : PickFloat(r);
    e.driven = r.chance(50) ? 0 : (uint8_t)r.next();
  }
  std::memcpy(exeEntries, entries, sizeof entries);
  alignas(16) uint8_t mgr[0x60] = {}, owner[0x100] = {};
  void* p = owner;
  std::memcpy(mgr + 0x10, &p, 8);
  p = exeEntries;
  std::memcpy(mgr + 0x50, &p, 8);
  std::memcpy(mgr + 0x58, &count, 4);
  const uint16_t ownerKind = r.chance(50) ? 0 : 1;
  std::memcpy(owner + 0x88, &ownerKind, 2);

  for (int step = 0; step < 4; ++step) {
    const uint32_t hash = PickHash(r);
    const float time = r.chance(70) ? r.uni(0.0f, 0.5f) : PickFloat(r), weight = PickFloat(r);
    switch (r.next() % 4) {
      case 0: ((HashFn)RVA(0x325e410))(mgr, hash); Drive(entries, count, hash); break;
      case 1: ((HashFn)RVA(0x325e620))(mgr, hash); DriveZero(entries, count, hash); break;
      case 2: ((BlendToFn)RVA(0x325e480))(mgr, hash, time, weight); BlendTo(entries, count, hash, time, weight); break;
      default: ((BlendOffFn)RVA(0x325e670))(mgr, hash, time); BlendOff(entries, count, hash, time); break;
    }
  }
  if (!Same(entries, exeEntries, sizeof entries) && bad[1]++ < 5)
    std::printf("setters %llu differ\n", (unsigned long long)i);
  std::memcpy(entries, exeEntries, sizeof entries);

  bool snap = r.chance(30);
  mgr[0x5d] = snap ? (uint8_t)(1 + r.next() % 255) : 0;
  const float dt = r.chance(80) ? 1.0f / 30.0f : r.uni(0.0f, 0.1f);
  ((WeightsFn)RVA(0x325da60))(mgr, dt);
  UpdateWeights(entries, count, snap, dt, out);
  if ((!Same(entries, exeEntries, sizeof entries) || mgr[0x5d] != snap) && bad[2]++ < 5)
    std::printf("weights %llu differ\n", (unsigned long long)i);
}

void GroundCase(Rng& r, uint64_t i, uint64_t* bad) {
  alignas(16) static uint8_t comp[sizeof(TargetComponent)], owner[16];
  static Mat4 actor;
  static TargetRecord rec;
  auto& c = *reinterpret_cast<TargetComponent*>(comp);
  std::memset(comp, 0, sizeof comp);
  actor = Pose(r, r.v(100.0f), 1.0f);
  const bool noPose = r.chance(5);
  const void* p = noPose ? nullptr : &actor;
  std::memcpy(owner, &p, 8);
  c.owner = owner;
  c.up = r.chance(80) ? Vec3{0.0f, 0.0f, 1.0f} : r.unit();
  if (r.chance(2)) c.up.x = __builtin_nanf("");
  c.mode = r.chance(50) ? 1 : int(r.next() % 3);
  c.state = int(r.next() % 7);
  c.filter = (uint32_t)r.next() % 8;
  std::memset(&rec, 0, sizeof rec);
  rec.probeUp = r.chance(70) ? 0.5f : PickFloat(r);
  rec.probeDown = r.chance(70) ? 1.0f : PickFloat(r);
  rec.below = uint8_t(r.chance(50));
  Mat4 target = Pose(r, {actor.r[3].x + r.f(1.5f), actor.r[3].y + r.f(1.5f), actor.r[3].z + r.f(1.5f)},
                     r.chance(80) ? 1.0f : r.uni(0.5f, 2.0f));
  if (r.chance(2)) target.r[3].y = __builtin_nanf("");
  const Mat4 reference =
      Pose(r, {actor.r[3].x + r.f(1.5f), actor.r[3].y + r.f(1.5f), actor.r[3].z + r.f(1.5f)}, 1.0f);
  TargetRecord exeRec = rec;
  g_rayCount = 0;
  ((GroundProbeFn)RVA(0x325eba0))(comp, &exeRec, &target, &reference);
  GroundRay rays[4];
  GroundProbe(c, rec, target, reference, noPose ? *(const Mat4*)RVA(0xa019980) : actor, rays);
  bool same = g_rayCount == 4 && exeRec.below == rec.below;
  for (int k = 0; k < 4; ++k) same = same && Same(&g_rays[k], &rays[k], sizeof(GroundRay));
  for (int k = 0; k < 4; ++k) same = same && exeRec.probe[k] == uint32_t(0x100 + k);
  if (!same && bad[0]++ < 5)
    std::printf("ground probe %llu differs (mode %d state %d)\n", (unsigned long long)i, c.mode, c.state);
}

}  // namespace

int main(int argc, char** argv) {
  setvbuf(stdout, nullptr, _IONBF, 0);
  const uint64_t N = argc > 1 ? strtoull(argv[1], nullptr, 0) : 200000;
  load_images();
  thread_setup();

  using ConeFn = MSABI void (*)(Vec3*, const IkJoint*, const IkChain*);
  using RelaxFn = MSABI uint8_t (*)(Vec3*, float, uint8_t, const IkChain*, const IkBone*, const IkJoint*,
                                    const float (*)[2], const float*, int);
  using SetupFn = MSABI float (*)(const Mat4*, uint32_t, const IkChain*, const IkJoint*, const Mat4*, Vec3*);
  const auto cone = (ConeFn)RVA(0x28e9ac0);
  const auto relax = (RelaxFn)RVA(0x28e9500);
  const auto setup = (SetupFn)RVA(0x28e9c60);
  using WriteBackFn = MSABI void (*)(uint8_t, const Mat4*, const IkChain*, const IkJoint*, Mat4*, const Vec3*, float);
  const auto writeBack = (WriteBackFn)RVA(0x28eb360);
  patch_entry(0x2af35f0, (void*)&o_scope);
  patch_entry(0x2af4500, (void*)&o_alloc);
  patch_entry(0x2af4490, (void*)&o_alloc);
  patch_entry(0x2af3660, (void*)&o_close);
  using SolveChainFn =
      MSABI void (*)(Slot*, const Mat4*, const void*, const IkChain*, const IkJoint*, const IkBone*, Mat4*);
  const auto solveChain = (SolveChainFn)RVA(0x28ea350);
  using SolveActorFn = MSABI void (*)(void*);
  const auto solveActor = (SolveActorFn)RVA(0x28eada0);
  patch_entry(0x2cf61a0, (void*)&o_resolvePose);
  patch_entry(0x29bd860, (void*)&o_findComponent);
  patch_entry(0x29bea20, (void*)&o_findComponent);
  patch_entry(0x2b15fe0, (void*)&o_locator);
  patch_entry(0x2c049b0, (void*)&stub_zero);
  patch_entry(0x3093b20, (void*)&o_blockIndex);
  patch_entry(0x312b110, (void*)&stub_void);
  patch_entry(0x2bcdee0, (void*)&o_filterInit);
  for (uint64_t f : {0x2be4170, 0x2bd6cd0, 0x2bd6bc0, 0x2bce250, 0x2bd6b90}) patch_entry(f, (void*)&stub_zero);
  patch_entry(0x2c006d0, (void*)&o_query);
  *(uint32_t*)RVA(0xc1e2284) = 0xbb15a07f;
  *(uint32_t*)RVA(0xc1e2288) = 0x1cd17317;
  *(uint32_t*)RVA(0xc1e228c) = 0xa8a6e397;
  *(uint32_t*)RVA(0xc1e2560) = 0x2b230901;

  uint64_t bad[11] = {}, converged = 0, limited = 0, oriented = 0, results[4] = {}, actorChains = 0;
  Rng r(1);
  for (uint64_t i = 0; i < N; ++i) {
    ManagerCase(r, i, bad + 6);
    GroundCase(r, i, bad + 10);
    Case c;
    MakeCase(r, c);
    const int n = c.chain.jointCount;

    {
      Vec3 a = c.pos[1], b = c.pos[1];
      cone(&a, &c.joints[1], &c.chain);
      ConeLimit(b, c.joints[1], c.chain);
      if (!Same(&a, &b, sizeof a) && bad[0]++ < 5) std::printf("cone %llu differs\n", (unsigned long long)i);
    }
    {
      const Globals g{r.chance(80) ? 40 : int(r.next() % 6), r.chance(70)};
      *(int*)RVA(0x9efc5d8) = g.iterations;
      *(uint8_t*)RVA(0x9efc544) = g.limits;
      const bool limits = r.chance(70);
      const int passes = 1 + int(r.next() % 3);
      Vec3 a[8], b[8];
      std::memcpy(a, c.pos, sizeof a);
      std::memcpy(b, c.pos, sizeof b);
      const uint8_t ro =
          relax(a, c.chain.tolerance, limits, &c.chain, c.bones, c.joints, c.weights, c.rest, passes);
      const bool rp = Relax(b, c.chain.tolerance, limits, c.chain, c.bones, c.joints, c.weights, c.rest, passes, g);
      converged += ro;
      limited += g.limits && limits;
      if ((ro != rp || !Same(a, b, sizeof(Vec3) * n)) && bad[1]++ < 5)
        std::printf("relax %llu differs: %d %d\n", (unsigned long long)i, ro, rp);
    }
    {
      const uint32_t flags = (uint32_t)r.next();
      Vec3 a[8], b[8];
      std::memcpy(a, c.pos, sizeof a);
      std::memcpy(b, c.pos, sizeof b);
      const float so = setup(&c.target, flags, &c.chain, c.joints, c.mats, a);
      const float sp = Setup(c.target, flags, c.chain, c.joints, c.mats, b);
      if ((!Same(&so, &sp, 4) || !Same(a, b, sizeof(Vec3) * n)) && bad[2]++ < 5)
        std::printf("setup %llu differs: %g %g\n", (unsigned long long)i, so, sp);
    }
    {
      const bool orient = r.chance(50);
      const float weight = r.chance(30) ? 1.0f : r.chance(10) ? 0.0f : r.uni(0.0f, 1.0f);
      oriented += orient;
      Mat4 a[8], b[8];
      std::memcpy(a, c.mats, sizeof a);
      std::memcpy(b, c.mats, sizeof b);
      writeBack(orient, &c.target, &c.chain, c.joints, a, c.pos, weight);
      WriteBack(orient, c.target, c.chain, c.joints, b, c.pos, weight);
      if (!Same(a, b, sizeof(Mat4) * n) && bad[3]++ < 5)
        std::printf("writeback %llu differs (orient %d, n %d)\n", (unsigned long long)i, orient, n);
    }
    {
      const Globals g{r.chance(80) ? 40 : int(r.next() % 6), r.chance(70)};
      *(int*)RVA(0x9efc5d8) = g.iterations;
      *(uint8_t*)RVA(0x9efc544) = g.limits;
      Slot slot{};
      slot.weight = r.chance(30) ? 1.0f : r.uni(0.0f, 1.0f);
      slot.flags = (uint8_t)r.next();
      slot.result = (uint8_t)r.next();
      const Mat4 world = Pose(r, r.v(100.0f), 1.0f);
      slot.target = Mul(c.target, world);
      const Mat4 inv = InverseAffine(world);
      Slot so = slot, sp = slot;
      Mat4 a[8], b[8];
      std::memcpy(a, c.mats, sizeof a);
      std::memcpy(b, c.mats, sizeof b);
      solveChain(&so, &inv, nullptr, &c.chain, c.joints, c.bones, a);
      SolveChain(sp, inv, c.chain, c.joints, c.bones, b, g);
      results[so.result & 3]++;
      if (n >= 3 && (so.result != sp.result || !Same(a, b, sizeof(Mat4) * n)) && bad[4]++ < 5)
        std::printf("chain %llu differs: result %d %d, hash %x flags %x\n", (unsigned long long)i, so.result,
                    sp.result, c.chain.hash, c.chain.flags);
    }
    if (i % 4 == 0) {
      const Globals g{r.chance(80) ? 40 : int(r.next() % 6), r.chance(70)};
      *(int*)RVA(0x9efc5d8) = g.iterations;
      *(uint8_t*)RVA(0x9efc544) = g.limits;
      static Actor a;
      a = Actor{};
      MakeActor(r, a);
      const RigHeader& h = *reinterpret_cast<const RigHeader*>(a.rig);
      actorChains += h.chainCount;
      alignas(16) static uint8_t hier[64 * 16], hierObj[16], model[0x200], block[0x60];
      static Mat4 exePose[64], buf[256];
      static Slot exeSlots[8];
      for (int k = 0; k < a.n; ++k) std::memcpy(hier + k * 16 + 4, &a.desc[k], 2);
      const void* p = hier;
      std::memcpy(hierObj + 8, &p, 8);
      p = hierObj;
      std::memcpy(model + 0x138, &p, 8);
      p = a.rig;
      std::memcpy(model + 0x180, &p, 8);
      std::memcpy(exePose, a.pose, sizeof(Mat4) * a.n);
      std::memcpy(exeSlots, a.slots, sizeof exeSlots);
      std::memcpy(g_poseObj, &a.world, sizeof(Mat4));
      p = model;
      std::memcpy(g_poseObj + 0x80, &p, 8);
      p = exePose;
      std::memcpy(g_poseObj + 0xd8, &p, 8);
      std::memset(block, 0, sizeof block);
      std::memcpy(block + 4, &a.mask, 4);
      p = exeSlots;
      std::memcpy(block + 0x50, &p, 8);
      p = buf;
      std::memcpy(block + 0x58, &p, 8);
      solveActor(block);
      SolveActor(a.rig, a.mask, a.slots, a.world, a.pose, a.desc, g);
      bool same = Same(exePose, a.pose, sizeof(Mat4) * a.n);
      for (int c = 0; c < h.chainCount; ++c) same = same && exeSlots[c].result == a.slots[c].result;
      if (!same && bad[5]++ < 5)
        std::printf("actor %llu differs (%d joints, %d chains)\n", (unsigned long long)i, a.n, h.chainCount);
      if (h.chainCount == 0) continue;

      const auto* chains = reinterpret_cast<const IkChain*>(a.rig + h.chains);
      const auto* joints = reinterpret_cast<const IkJoint*>(a.rig + h.joints);
      const auto* list = reinterpret_cast<const uint16_t*>(a.rig + h.jointList);
      int ci = int(r.next() % h.chainCount);
      for (int k = 0; k < ci; ++k)
        if (chains[k].hash == chains[ci].hash) ci = k;
      const IkChain& ch = chains[ci];
      const bool point = r.chance(50);
      const float weight = PickFloat(r);
      const uint8_t flag = r.chance(80) ? uint8_t(r.chance(50)) : (uint8_t)r.next();
      g_locModel = Pose(r, r.v(1.0f), r.chance(80) ? 1.0f : r.uni(0.5f, 2.0f));
      Mat4 target = Pose(r, r.v(100.0f), r.chance(50) ? 1.0f : r.uni(0.01f, 3.0f));
      if (r.chance(5)) target.r[r.next() % 3] = {0.0f, 0.0f, 0.0f, 0.0f};
      const Vec3 at = r.v(100.0f);
      alignas(16) static uint8_t svc[0x60];
      void* blocks[1] = {block};
      p = blocks;
      std::memcpy(svc + 0x50, &p, 8);
      std::memset(block + 4, 0, 4);
      Slot sp = exeSlots[ci];
      if (point)
        ((StorePointFn)RVA(0x28e92d0))(svc, 0, ch.hash, &at, weight, flag);
      else
        ((StoreMatrixFn)RVA(0x28e90f0))(svc, 0, ch.hash, &target, weight, flag);
      const Mat4 endWorld = Mul(exePose[list[joints[ch.joint0 + ch.jointCount - 1].matrix]], a.world);
      const Mat4 locWorld = Mul(g_locModel, a.world);
      if (point)
        StorePoint(sp, endWorld, locWorld, at, weight, flag);
      else
        StoreMatrix(sp, endWorld, locWorld, target, weight, flag);
      uint32_t mask;
      std::memcpy(&mask, block + 4, 4);
      if ((!Same(&exeSlots[ci], &sp, sizeof sp) || mask != 1u << ci) && bad[9]++ < 5)
        std::printf("store %llu differs (point %d, chain %d)\n", (unsigned long long)i, point, ci);
    }
  }
  std::printf("ik_solve_oracle: %llu cases (relax converged %llu, limits on %llu, orient %llu, chain results 1/2/3 "
              "%llu/%llu/%llu, %llu actors with %llu chains); mismatches cone %llu, relax %llu, setup %llu, writeback "
              "%llu, chain %llu, actor %llu, output %llu, setters %llu, weights %llu, store %llu, ground probe %llu\n",
              (unsigned long long)N, (unsigned long long)converged, (unsigned long long)limited,
              (unsigned long long)oriented, (unsigned long long)results[1], (unsigned long long)results[2],
              (unsigned long long)results[3], (unsigned long long)((N + 3) / 4), (unsigned long long)actorChains,
              (unsigned long long)bad[0], (unsigned long long)bad[1], (unsigned long long)bad[2],
              (unsigned long long)bad[3], (unsigned long long)bad[4], (unsigned long long)bad[5],
              (unsigned long long)bad[6], (unsigned long long)bad[7], (unsigned long long)bad[8],
              (unsigned long long)bad[9], (unsigned long long)bad[10]);
  bool fail = false;
  for (uint64_t b : bad) fail = fail || b;
  return fail ? 1 : 0;
}
