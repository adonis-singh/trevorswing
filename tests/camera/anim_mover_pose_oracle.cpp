// Oracle test of the anim camera mover's pose functions (port/camera/anim_mover.cpp): vf15 0x99bad0, vf16 0x99bc00, the base vf14 0x33486e0 and vf14
// 0x99d0a0 (with 0x99e7c0 and 0x99e150) from Spider-Man2.exe beside the port on random mover images and random engine answers. Compared: the whole 0x600-byte
// mover image, the returned value, and the ordered log of engine calls with their arguments (node matrix / position writes, lens, rays).
// Real in the original: the mover's own virtuals (vtable 0x53805a8 slots 15 and 16), 0x3967b0 (node matrix without scale), SlerpDir-free math (QuatFromTo,
// QuatToAxisAngle, QuatFromAxisAngle, RotateVector, Mat4_Mul, Mat4_InverseRigid, BasisFromDirectionPos, Normalize, LinearStep, SpringStep).
// Stubbed: the hero lookup 0x28a8970, the component lookups 0x29bea20 / 0x29bd860, 0x2983930 (the camera node), its vf[0x58], 0x3348970, the node writes 0x2cf6980 /
// 0x2cf6a30, the lens 0x2983b20, the ray 0x2c00950 with 0x2bf1a80 / 0x2bf1960 and the ray profile calls.
// Usage: anim_mover_pose_oracle [cases]
#include <asm/prctl.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <vector>

#include "mover_oracle.h"

using namespace msm2;
using namespace msm2::animcam;
using namespace moveroracle;

namespace {

struct World {
  bool hero, hasNode, hasCamNode, hasHeroMat, hit, cfg0, cfg1;
  float frac, normal[3], base[3], scale;
  double dt;
} W;

struct Log {
  uint32_t id;
  std::array<uint32_t, 16> v;
  bool operator==(const Log& o) const { return id == o.id && v == o.v; }
};
std::vector<Log> g_exeLog, g_portLog;
std::vector<Log>* g_log = &g_exeLog;
enum : uint32_t { kLNodeMat, kLNodePos, kLLens, kLRay };
void L(uint32_t id, const void* p, size_t nfloats) {
  Log l{id, {}};
  std::memcpy(l.v.data(), p, nfloats * 4);
  g_log->push_back(l);
}

uint64_t g_base;
alignas(16) uint8_t g_mover[0x600];
alignas(16) uint8_t g_actor[0x100], g_node[0x100], g_hero[0x100], g_heroMat[0x40], g_camComp[0x100], g_camNodeObj[0x100], g_camMat[0x80], g_vtable[0x20 * 8];
float g_normalBuf[4];
alignas(16) uint8_t g_hit[0x10];

MSABI void* s_actor(const uint32_t*) { return W.hero ? g_hero : nullptr; }
MSABI void* s_comp(void*, void* classInfo) {
  const uint64_t rva = uint64_t(reinterpret_cast<uintptr_t>(classInfo)) - g_base;
  if (rva == 0xbae3190) return g_camComp;
  if (rva == 0xc22b320) return g_camComp;
  std::fprintf(stderr, "component %llx\n", (unsigned long long)rva);
  std::abort();
}
MSABI void* s_camNode(void*) { return W.hasCamNode ? g_camNodeObj : nullptr; }
MSABI void* s_camMat(void*, void*) { return g_camMat; }
MSABI void* s_base(void*, float* out) {
  std::memcpy(out, W.base, 12);
  return out;
}
MSABI void s_setMat(void*, const float* m) { L(kLNodeMat, m, 16); }
MSABI void s_setPos(void*, const float* p) { L(kLNodePos, p, 3); }
MSABI void s_lens(void*, float v) { L(kLLens, &v, 1); }
MSABI void* s_ray(void*, void*, const float* from, const float* to, uint32_t radius, void*) {
  uint32_t a[7];
  std::memcpy(a, from, 12);
  std::memcpy(a + 3, to, 12);
  a[6] = radius;
  L(kLRay, a, 7);
  return W.hit ? g_hit : nullptr;
}
MSABI float s_frac(void*, int) { return W.frac; }
MSABI void* s_normal(void*, int) {
  std::memcpy(g_normalBuf, W.normal, 12);
  return g_normalBuf;
}
MSABI void s_nop() {}
MSABI void* s_ret0() { return nullptr; }

struct PortEnv : PoseEnv {
  const float* Node() override { return W.hasNode ? reinterpret_cast<const float*>(g_node) : nullptr; }
  void SetNodeMatrix(const Mat4& m) override { L(kLNodeMat, &m, 16); }
  void SetNodePosition(const Vec3& p) override { L(kLNodePos, &p, 3); }
  void SetLens(float v) override { L(kLLens, &v, 1); }
  const float* CameraNodeMatrix() override { return W.hasCamNode ? reinterpret_cast<const float*>(g_camMat) : nullptr; }
  Vec3 BaseDriverPosition() override { return {W.base[0], W.base[1], W.base[2]}; }
  bool HeroExists() override { return W.hero; }
  const float* HeroMatrix() override { return W.hasHeroMat ? reinterpret_cast<const float*>(g_heroMat) : nullptr; }
  bool Ray(const Vec3& from, const Vec3& to, float radius, float* frac, Vec3* normal) override {
    uint32_t a[7];
    std::memcpy(a, &from, 12);
    std::memcpy(a + 3, &to, 12);
    std::memcpy(a + 6, &radius, 4);
    L(kLRay, a, 7);
    if (!W.hit) return false;
    *frac = W.frac;
    *normal = {W.normal[0], W.normal[1], W.normal[2]};
    return true;
  }
  bool Cfg(int which) override { return which ? W.cfg1 : W.cfg0; }
  float GlobalScale() override { return W.scale; }
  double SimDt() override { return W.dt; }
};

void RandMat(Rng& r, uint8_t* b, bool rigid) {
  float m[16];
  if (rigid && r.chance(70)) {  // a rotation from random yaw / pitch, so the unit-axis code paths are the common ones
    const float y = r.uni(-3.14f, 3.14f), p = r.uni(-1.4f, 1.4f), cy = std::cos(y), sy = std::sin(y), cp = std::cos(p), sp = std::sin(p);
    const float rows[3][3] = {{cy, 0, -sy}, {sy * sp, cp, cy * sp}, {sy * cp, -sp, cy * cp}};
    for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) m[i * 4 + j] = rows[i][j];
    m[3] = m[7] = m[11] = 0.0f;
    m[12] = r.f(300.0f, {0.0f}, 1); m[13] = r.f(300.0f, {0.0f}, 1); m[14] = r.f(300.0f, {0.0f}, 1);
    m[15] = 1.0f;
  } else {
    for (float& v : m) v = r.f(5.0f, {0.0f, 1.0f}, 3);
  }
  std::memcpy(b, m, 64);
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 1 ? std::atoi(argv[1]) : 1000000;
  ts::Checker k{"anim_mover_pose_oracle"};
  Rng r(77);
  r.nonFinite = false;
  const auto& e = o.exe;
  g_base = e.base;
  e.patch_jump(0x28a8970, reinterpret_cast<const void*>(&s_actor));
  e.patch_jump(0x29bea20, reinterpret_cast<const void*>(&s_comp));
  e.patch_jump(0x29bd860, reinterpret_cast<const void*>(&s_comp));
  e.patch_jump(0x2983930, reinterpret_cast<const void*>(&s_camNode));
  e.patch_jump(0x3348970, reinterpret_cast<const void*>(&s_base));
  e.patch_jump(0x2cf6980, reinterpret_cast<const void*>(&s_setMat));
  e.patch_jump(0x2cf6a30, reinterpret_cast<const void*>(&s_setPos));
  e.patch_jump(0x2983b20, reinterpret_cast<const void*>(&s_lens));
  e.patch_jump(0x2c00950, reinterpret_cast<const void*>(&s_ray));
  e.patch_jump(0x2bf1a80, reinterpret_cast<const void*>(&s_frac));
  e.patch_jump(0x2bf1960, reinterpret_cast<const void*>(&s_normal));
  for (uint64_t rva : {0x2bcdee0ull, 0x2bd6cd0ull, 0x2bd6bc0ull, 0x2bd6b90ull}) e.patch_jump(rva, reinterpret_cast<const void*>(&s_nop));
  e.patch_jump(0x2be4170, reinterpret_cast<const void*>(&s_ret0));
  reinterpret_cast<uint64_t*>(g_camNodeObj)[0] = reinterpret_cast<uint64_t>(g_vtable);
  reinterpret_cast<uint64_t*>(g_vtable)[0x58 / 8] = reinterpret_cast<uint64_t>(&s_camMat);
  put<uint64_t>(g_hero, 0, reinterpret_cast<uint64_t>(g_heroMat));
  // The no-node path of the base vf14 reads a function-local static (the default node position, .data 0xac3cc60) behind MSVC's thread-safe init guard, which
  // reads the thread's epoch through gs:[0x58]. A fake TEB gives epoch == guard (initialised) and the static holds what the first call stores: -1048576.
  static uint64_t teb[0x100], tlsArr[0x100];
  static uint8_t tlsBlock[0x400];
  teb[0x58 / 8] = reinterpret_cast<uint64_t>(tlsArr);
  tlsArr[e.ref<uint32_t>(0xc349cf0)] = reinterpret_cast<uint64_t>(tlsBlock);
  put<int32_t>(tlsBlock, 0x160, INT32_MIN);
  e.ref<int32_t>(0xac3cc6c) = INT32_MIN;
  for (int j = 0; j < 3; j++) e.ref<float>(0xac3cc60 + 4 * j) = -1048576.0f;
  if (syscall(SYS_arch_prctl, ARCH_SET_GS, teb) != 0) {
    std::perror("arch_prctl");
    return 2;
  }
  // .data 0xa019980 is the engine's identity matrix, filled in at boot (the file image has only its first element)
  for (int j = 0; j < 16; j++) e.ref<float>(0xa019980 + 4 * j) = (j % 5 == 0) ? 1.0f : 0.0f;
  uint8_t& cfg0 = e.ref<uint8_t>(0x9937338);
  uint8_t& cfg1 = e.ref<uint8_t>(0x9937339);
  float& gscale = e.ref<float>(0x9f97430);
  double& simdt = e.ref<double>(0xc10e6e8);

  PortEnv env;
  Mover pm;
  size_t cnt[4] = {}, hits = 0, blocks = 0, nodeWrites = 0;
  using F15 = MSABI void* (*)(void*, float*);
  using F16 = MSABI float (*)(void*, const float*, const float*);
  using F14 = MSABI void (*)(void*);
  for (int i = 0; i < n; i++) {
    const int which = int(r.next() % 4);
    W.hero = !r.chance(8);
    W.hasNode = !r.chance(10);
    W.hasCamNode = !r.chance(30);
    W.hasHeroMat = !r.chance(20);
    W.hit = r.chance(55);
    W.cfg0 = !r.chance(20);
    W.cfg1 = !r.chance(30);
    W.frac = r.chance(10) ? r.f(1.5f, {0.0f, 1.0f}) : r.uni(0.0f, 1.0f);
    r.dir(W.normal);
    for (float& v : W.base) v = r.f(100.0f, {0.0f}, 2);
    W.scale = r.chance(60) ? 1.0f : r.f(1.5f, {0.0f, 0.2f, 1.0f}, 4);
    if (W.scale > 0.0f && W.scale < 0.01f) W.scale = 0.01f;  // the spring's expf must not overflow: ucrtbase's error path calls a kernel32 function the loader lacks
    W.dt = r.chance(70) ? 1.0 / 60 : r.d(0.1);
    cfg0 = W.cfg0;
    cfg1 = W.cfg1;
    gscale = W.scale;
    simdt = W.dt;

    // the node: a matrix (usually rigid) and its three axis lengths
    RandMat(r, g_node, true);
    for (size_t off : {0x70, 0x74, 0x78}) put<float>(g_node, off, r.chance(85) ? 1.0f : r.f(2.0f, {0.0f, 1.0f}, 3));
    RandMat(r, g_heroMat, true);
    put<uint64_t>(g_hero, 0, W.hasHeroMat ? reinterpret_cast<uint64_t>(g_heroMat) : 0);
    RandMat(r, g_camMat, true);
    put<uint64_t>(g_actor, 0, W.hasNode ? reinterpret_cast<uint64_t>(g_node) : 0);
    put<uint16_t>(g_actor, 0x88, r.chance(50) ? 0 : 1);

    std::memset(g_mover, 0, sizeof g_mover);
    for (size_t off = 0x10; off < 0x400; off += 4) put<uint32_t>(g_mover, off, uint32_t(r.next()));
    put<uint64_t>(g_mover, 0, e.base + 0x53805a8);
    put<uint64_t>(g_mover, 0x10, reinterpret_cast<uint64_t>(g_actor));
    put<float>(g_mover, 0xac, r.chance(40) ? r.uni(0.0f, 1.0f) : (r.chance(40) ? 1.0f : r.f(1.5f, {0.0f, 1.0f, 0.9f, 0.8f}, 4)));
    put<float>(g_mover, 0xb0, r.chance(15) ? r.uni(-3000.0f, 3000.0f) : r.f(5.0f, {0.0f}, 3));
    put<float>(g_mover, 0xbc, r.f(1.0f, {0.0f}, 3));
    put<float>(g_mover, 0x294, r.chance(70) ? r.uni(1.0f, 1.8f) : r.f(2.0f, {1.7453293f, 0.0f}, 4));
    put<uint8_t>(g_mover, 0x2b8, uint8_t(r.next()));
    if (r.chance(60)) put<uint8_t>(g_mover, 0x2b8, (get<uint8_t>(g_mover, 0x2b8) | 4) & ~0x40);
    for (size_t off : {0x2a8, 0x2ac, 0x2b0}) put<float>(g_mover, off, r.f(3.0f, {0.0f}, 2));
    // the matrices the block reads: +0x168 (rigid), +0x1e8, +0x228 and the vectors in the +0x1a8 matrix's rows
    RandMat(r, g_mover + 0x168, true);
    RandMat(r, g_mover + 0x1e8, true);
    RandMat(r, g_mover + 0x228, true);
    if (r.chance(70)) {  // the camera's own state: +0x188 forward, +0x198 position, +0x1c8, +0x1d8 are what the previous frame stored
      float f[3];
      r.dir(f);
      for (int j = 0; j < 3; j++) put<float>(g_mover, 0x188 + 4 * j, f[j]);
      r.dir(f);
      for (int j = 0; j < 3; j++) put<float>(g_mover, 0x1b8 + 4 * j, f[j]);
      r.dir(f);
      for (int j = 0; j < 3; j++) put<float>(g_mover, 0x1c8 + 4 * j, f[j]);
      for (int j = 0; j < 3; j++) put<float>(g_mover, 0x198 + 4 * j, r.f(200.0f, {0.0f}, 1));
      for (int j = 0; j < 3; j++) put<float>(g_mover, 0x1d8 + 4 * j, r.f(200.0f, {0.0f}, 1));
    }
    std::memcpy(pm.b, g_mover, sizeof g_mover);
    g_exeLog.clear();
    g_portLog.clear();

    if (std::getenv("TRACE")) std::fprintf(stderr, "case %d which %d hero %d node %d camnode %d hit %d cfg %d%d w %g\n", i, which, W.hero, W.hasNode, W.hasCamNode, W.hit, W.cfg0, W.cfg1, get<float>(g_mover, 0xac));
    uint32_t exeRet = 0, portRet = 0;
    g_log = &g_exeLog;
    float from[3], to[3];
    for (int j = 0; j < 3; j++) {
      from[j] = r.f(100.0f, {0.0f}, 2);
      to[j] = r.chance(10) ? from[j] : r.f(100.0f, {0.0f}, 2);
    }
    switch (which) {
      case 0: {  // vf15
        float ov[4] = {};
        reinterpret_cast<F15>(e.base + 0x99bad0)(g_mover, ov);
        std::memcpy(&exeRet, ov, 4);
        g_log = &g_portLog;
        const Vec3 v = DriverPosition(pm, env);
        k.eq_f32(v.x, ov[0], "vf15 x", uint64_t(i));
        k.eq_f32(v.y, ov[1], "vf15 y", uint64_t(i));
        k.eq_f32(v.z, ov[2], "vf15 z", uint64_t(i));
        break;
      }
      case 1: {  // vf16
        const float ret = reinterpret_cast<F16>(e.base + 0x99bc00)(g_mover, from, to);
        g_log = &g_portLog;
        const float pr = RayDistance(pm, {from[0], from[1], from[2]}, {to[0], to[1], to[2]}, env);
        k.eq_f32(pr, ret, "vf16 distance", uint64_t(i));
        hits += W.hit && W.hero;
        break;
      }
      case 2:
        reinterpret_cast<F14>(e.base + 0x33486e0)(g_mover);
        g_log = &g_portLog;
        BaseVf14(pm, env);
        break;
      default:
        reinterpret_cast<F14>(e.base + 0x99d0a0)(g_mover);
        g_log = &g_portLog;
        Vf14(pm, env);
        blocks += std::any_of(g_exeLog.begin(), g_exeLog.end(), [](const Log& l) { return l.id == kLNodeMat; }) && W.cfg0;
        break;
    }
    cnt[which]++;
    (void)exeRet, (void)portRet;
    nodeWrites += g_exeLog.size();
    if (std::getenv("DBG") && std::memcmp(pm.b, g_mover, sizeof pm.b)) {
      size_t d = 0;
      while (pm.b[d] == g_mover[d]) d++;
      std::fprintf(stderr, "case %d which %d diff at %zx: port %08x exe %08x; node scale %g %g %g hasNode %d flags %02x w %g\n", i, which, d, get<uint32_t>(pm.b, d & ~3ull), get<uint32_t>(g_mover, d & ~3ull),
                   get<float>(g_node, 0x70), get<float>(g_node, 0x74), get<float>(g_node, 0x78), W.hasNode, g_mover[0x2b8], get<float>(g_mover, 0xac));
    }
    k.eq_bytes({pm.b, sizeof pm.b}, {g_mover, sizeof g_mover}, "mover image", uint64_t(i));
    bool same = g_exeLog.size() == g_portLog.size();
    for (size_t j = 0; same && j < g_exeLog.size(); j++) same = g_exeLog[j] == g_portLog[j];
    k.eq_u32(same, 1, "engine calls in order", uint64_t(i));
    if (!same && k.failed < 4) {
      for (const Log& l : g_exeLog) std::fprintf(stderr, "  exe  %u %08x %08x %08x %08x\n", l.id, l.v[0], l.v[1], l.v[2], l.v[3]);
      for (const Log& l : g_portLog) std::fprintf(stderr, "  port %u %08x %08x %08x %08x\n", l.id, l.v[0], l.v[1], l.v[2], l.v[3]);
    }
    if ((i & 0xfffff) == 0xfffff) std::fprintf(stderr, "%d cases\n", i + 1);
  }
  std::fprintf(stderr, "%d cases: vf15 %zu, vf16 %zu (ray hits %zu), base vf14 %zu, vf14 %zu (node matrix writes %zu), engine calls logged %zu\n", n, cnt[0], cnt[1], hits, cnt[2], cnt[3],
               blocks, nodeWrites);
  return k.report();
}
