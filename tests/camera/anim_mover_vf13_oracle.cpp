// Oracle test of the anim camera mover's pose step (port/camera/anim_mover.cpp): the base vf13 0x3347ed0 (with 0x3348c50 / 0x3348cf0 / 0x3348d90 / 0x3348e90)
// and vf13 0x99be40 from Spider-Man2.exe beside the port on random mover images and random engine answers, inside the port's documented domain (anim_mover.h).
// Compared: the whole 0x600-byte mover image and the ordered log of engine calls with their arguments. Real in the original: the math (QuatToMatrix4, Mat4_Mul),
// 0x3967b0 (node matrix without scale), 0x3119160, 0x29ba760 (the node position). Stubbed: handles and component lookups, the camera clip's pose 0x28cba80 and
// variables 0x28cbff0 / 0x28d2a10, the camera component's lens, active check and DOF, the node writes, the clip list reading.
// Usage: anim_mover_vf13_oracle [cases]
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
  bool hero, target, attached, hasDrift, hasNode, active, dofOk, clipFound, cfgFound, otherAnim, cfg2, hasCamNode;
  uint32_t animH, camH, animHcomp, camHcomp;
  float state[16], drift[3];
  bool varFound[5];
  float vars[5][4];
  bool gvFound[2];
  float gv[2];
  uint32_t listPat[4], someHandle;
} W;

struct Log {
  uint32_t id;
  std::array<uint32_t, 16> v;
  bool operator==(const Log& o) const { return id == o.id && v == o.v; }
};
std::vector<Log> g_exeLog, g_portLog;
std::vector<Log>* g_log = &g_exeLog;
enum : uint32_t { kLNodeWorld, kLNodePos, kLLens, kLDof, kLList };
void L(uint32_t id, const void* p, size_t nfloats) {
  Log l{id, {}};
  std::memcpy(l.v.data(), p, nfloats * 4);
  g_log->push_back(l);
}

uint64_t g_base;
constexpr uint32_t kVarIds[5] = {0x3ea1c1a6, 0xa0757aad, 0x60dfabf9, 0x8c958e11, 0x59b59c47};
alignas(16) uint8_t g_mover[0x600];
alignas(16) uint8_t g_actor[0x100], g_otherActor[0x100], g_node[0x100], g_hero[0x100], g_target[0x100], g_animComp[0x100], g_camComp[0x100], g_driftComp[0x100], g_dofComp[0x100],
    g_otherAnimComp[0x100], g_camNodeObj[0x100], g_clip[0x100], g_cfg[0x100], g_reader[0x100], g_readerVt[0x100];

MSABI void* s_handle(const uint32_t* h) {
  if (*h == W.animH) return g_animComp;
  if (*h == W.camH) return g_camComp;
  return nullptr;
}
MSABI void* s_comp(void* rcx, void* classInfo) {
  const uint64_t rva = uint64_t(reinterpret_cast<uintptr_t>(classInfo)) - g_base;
  const uint8_t* a = static_cast<const uint8_t*>(rcx);
  const bool other = a == g_otherActor + 0x58 || a == g_otherActor + 0x80;
  if (rva == 0xba9e3a0) return other ? (W.otherAnim ? g_otherAnimComp : nullptr) : g_animComp;
  if (rva == 0xbae3190) return g_camComp;
  if (rva == 0xb87e170) return W.hasDrift ? g_driftComp : nullptr;
  if (rva == 0xc2072a0) return W.dofOk ? g_dofComp : nullptr;
  std::fprintf(stderr, "component %llx\n", (unsigned long long)rva);
  std::abort();
}
MSABI void* s_actor(const uint8_t* h) {
  const ptrdiff_t off = h - g_mover;
  if (off == 0x148) return W.hero ? g_hero : nullptr;
  if (off == 0x150) return W.target ? g_target : nullptr;
  if (off == 0x50) return W.attached ? g_hero : nullptr;
  std::fprintf(stderr, "actor handle at %td\n", off);
  std::abort();
}
MSABI void s_state(void*, uint8_t* out) { std::memcpy(out, W.state, 64); }
MSABI uint8_t s_var(void*, float* out, uint32_t id) {
  for (int i = 0; i < 5; i++) {
    if (kVarIds[i] != id) continue;
    if (W.varFound[i]) std::memcpy(out, W.vars[i], 16);
    return W.varFound[i];
  }
  std::fprintf(stderr, "var %x\n", id);
  std::abort();
}
MSABI void s_lens(void*, float v) { L(kLLens, &v, 1); }
MSABI uint8_t s_active(void*, uint8_t) { return W.active; }
MSABI void* s_camNode(void*) { return W.hasCamNode ? g_camNodeObj : nullptr; }
MSABI void s_dof(void*, int one, float a, float b, float c, float d, float e) {
  const float v[6] = {a, b, c, d, e, float(one)};
  L(kLDof, v, 6);
}
MSABI void* s_clip(void*, uint32_t) { return W.clipFound ? g_clip : nullptr; }
MSABI void s_worldSet(void*, const float* m, void*) { L(kLNodeWorld, m, 16); }
MSABI void s_posSet(void*, const float* p) { L(kLNodePos, p, 3); }
MSABI void* s_cfg(void*, void*, uint32_t) { return W.cfgFound ? g_cfg : nullptr; }
MSABI void s_list(uint8_t* dest, void*) {
  std::memcpy(dest, W.listPat, 16);
  L(kLList, W.listPat, 4);
}
MSABI void s_handleGet(void*, uint32_t* out, int) { *out = W.someHandle; }
MSABI void s_readerInit(uint64_t* r) { r[0] = reinterpret_cast<uint64_t>(g_readerVt); }
MSABI void* s_zero() { return nullptr; }
MSABI void s_nop() {}
MSABI uint8_t s_graphVar(void* comp, float* out, uint32_t, uint8_t) {
  const int which = comp == g_otherAnimComp + 0x70 ? 0 : 1;
  if (W.gvFound[which]) *out = W.gv[which];
  return W.gvFound[which];
}

struct PortEnv : Vf13Env {
  const float* Node() override { return W.hasNode ? reinterpret_cast<const float*>(g_node) : nullptr; }
  void SetNodeMatrix(const Mat4&) override { std::abort(); }
  void SetNodePosition(const Vec3& p) override { L(kLNodePos, &p, 3); }
  void SetLens(float) override { std::abort(); }
  const float* CameraNodeMatrix() override { return nullptr; }
  Vec3 BaseDriverPosition() override { return {}; }
  bool HeroExists() override { return W.hero; }
  const float* HeroMatrix() override { return nullptr; }
  bool Ray(const Vec3&, const Vec3&, float, float*, Vec3*) override { return false; }
  bool Cfg(int) override { return false; }
  float GlobalScale() override { return 1.0f; }
  double SimDt() override { return 1.0 / 60; }
  bool HandleValid(uint32_t h) override { return h == W.animH || h == W.camH; }
  uint32_t AnimCompHandle() override { return W.animHcomp; }
  uint32_t CamCompHandle() override { return W.camHcomp; }
  bool HeroAttached() override { return W.attached; }
  void AnimState(float s[16]) override { std::memcpy(s, W.state, 64); }
  bool AnimVar(uint32_t id, float out[4]) override {
    for (int i = 0; i < 5; i++) {
      if (kVarIds[i] != id) continue;
      if (W.varFound[i]) std::memcpy(out, W.vars[i], 16);
      return W.varFound[i];
    }
    std::abort();
  }
  void SetCamLens(float v) override { L(kLLens, &v, 1); }
  bool CamActive() override { return W.active; }
  bool SetDof(float a, float b, float c, float d) override {
    if (!W.hasCamNode || !W.dofOk) return false;
    const float v[6] = {a, b, c, d, -1.0f, 1.0f};
    L(kLDof, v, 6);
    return true;
  }
  bool ClipFound(uint32_t) override { return W.clipFound; }
  void SetNodeWorld(const Mat4& m) override { L(kLNodeWorld, &m, 16); }
  bool TargetExists() override { return W.target; }
  bool ClipListConfig() override { return W.cfgFound; }
  void ReadClipList(uint8_t* dest) override {
    std::memcpy(dest, W.listPat, 16);
    L(kLList, W.listPat, 4);
  }
  bool HeroDrift(Vec3* v) override {
    if (!W.hasDrift) return false;
    *v = {W.drift[0], W.drift[1], W.drift[2]};
    return true;
  }
  bool GraphVar(int which, float* v) override {
    if (W.gvFound[which]) *v = W.gv[which];
    return W.gvFound[which];
  }
  bool OtherAnimComp() override { return W.hasCamNode && W.otherAnim; }
  bool Cfg2() override { return W.cfg2; }
  bool DebugCfg() override { return false; }
  void Unsupported(const char* what) override {
    std::fprintf(stderr, "port reached an unsupported branch: %s\n", what);
    std::abort();
  }
};

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 1 ? std::atoi(argv[1]) : 1000000;
  ts::Checker k{"anim_mover_vf13_oracle"};
  Rng r(91);
  r.nonFinite = false;
  const auto& e = o.exe;
  g_base = e.base;
  e.patch_jump(0x29bd7b0, reinterpret_cast<const void*>(&s_handle));
  e.patch_jump(0x29bea20, reinterpret_cast<const void*>(&s_comp));
  e.patch_jump(0x29bd860, reinterpret_cast<const void*>(&s_comp));
  e.patch_jump(0x28a8970, reinterpret_cast<const void*>(&s_actor));
  e.patch_jump(0x28cba80, reinterpret_cast<const void*>(&s_state));
  e.patch_jump(0x28cbff0, reinterpret_cast<const void*>(&s_var));
  e.patch_jump(0x2983b20, reinterpret_cast<const void*>(&s_lens));
  e.patch_jump(0x2983a60, reinterpret_cast<const void*>(&s_active));
  e.patch_jump(0x2983930, reinterpret_cast<const void*>(&s_camNode));
  e.patch_jump(0x3392e40, reinterpret_cast<const void*>(&s_dof));
  e.patch_jump(0x28b6720, reinterpret_cast<const void*>(&s_clip));
  e.patch_jump(0x2cf66b0, reinterpret_cast<const void*>(&s_worldSet));
  e.patch_jump(0x2cf6a30, reinterpret_cast<const void*>(&s_posSet));
  e.patch_jump(0x3256dd0, reinterpret_cast<const void*>(&s_cfg));
  e.patch_jump(0x1ec1fe0, reinterpret_cast<const void*>(&s_list));
  e.patch_jump(0x28d2480, reinterpret_cast<const void*>(&s_handleGet));
  e.patch_jump(0x21ee5c0, reinterpret_cast<const void*>(&s_readerInit));
  e.patch_jump(0x28d2a10, reinterpret_cast<const void*>(&s_graphVar));
  for (uint64_t rva : {0x309fe10ull, 0x30a38f0ull, 0x21eebf0ull, 0x21ee680ull}) e.patch_jump(rva, reinterpret_cast<const void*>(&s_nop));
  for (int slot : {0x50, 0x48, 0x38}) reinterpret_cast<uint64_t*>(g_readerVt)[slot / 8] = reinterpret_cast<uint64_t>(&s_zero);
  put<uint64_t>(g_camNodeObj, 0x10, reinterpret_cast<uint64_t>(g_otherActor));
  put<uint64_t>(g_actor, 0, 0);

  // the fake TEB of the no-node path (as in anim_mover_pose_oracle.cpp) and the engine identity matrix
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
  for (int j = 0; j < 16; j++) e.ref<float>(0xa019980 + 4 * j) = (j % 5 == 0) ? 1.0f : 0.0f;
  uint8_t& cfg2 = e.ref<uint8_t>(0x993733b);
  uint8_t& debugCfg = e.ref<uint8_t>(0xae73865);
  debugCfg = 0;

  PortEnv env;
  Mover pm;
  size_t cnt[2] = {}, lensSets = 0, dofs = 0, inits = 0, drifts = 0, tweaks = 0;
  using F13 = MSABI void (*)(void*, float);
  for (int i = 0; i < n; i++) {
    const int which = int(r.next() % 2);
    W.hero = !r.chance(10);
    W.target = !r.chance(20);
    W.attached = false;
    W.hasDrift = r.chance(40);
    W.hasNode = !r.chance(10);
    W.active = r.chance(60);
    W.dofOk = !r.chance(15);
    W.clipFound = r.chance(30);
    W.cfgFound = r.chance(50);
    W.otherAnim = !r.chance(20);
    W.cfg2 = r.chance(50);
    W.hasCamNode = !r.chance(20);
    W.camH = uint32_t(r.next()) | 1;
    W.animH = uint32_t(r.next()) | 1;
    W.animHcomp = r.chance(60) ? W.animH : uint32_t(r.next());
    W.camHcomp = r.chance(60) ? W.camH : uint32_t(r.next());
    for (float& v : W.state) v = r.f(3.0f, {0.0f, 1.0f}, 1);
    for (int j = 0; j < 4; j++) {  // the two quaternions are rotations, mostly
      if (r.chance(80)) {
        float q[4] = {r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)};
        const float l = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
        for (int c = 0; c < 4; c++) W.state[(j & 1 ? 9 : 1) + c] = l > 0 ? q[c] / l : (c == 3);
        break;
      }
    }
    for (int j = 0; j < 5; j++) {
      W.varFound[j] = !r.chance(j == 0 ? 15 : 8);
      for (float& v : W.vars[j]) v = r.f(2.0f, {0.0f, 1.0f, 1.3963f}, 3);
    }
    if (r.chance(50)) W.vars[0][0] = r.uni(0.8f, 1.8f);
    for (int j = 0; j < 2; j++) {
      W.gvFound[j] = !r.chance(20);
      W.gv[j] = r.f(1.0f, {0.0f, 1.0f}, 3);
    }
    for (float& v : W.drift) v = r.f(5.0f, {0.0f}, 3);
    for (uint32_t& v : W.listPat) v = uint32_t(r.next());
    W.someHandle = uint32_t(r.next());
    cfg2 = W.cfg2;

    for (float& v : W.state) (void)v;
    put<float>(g_node, 0, 0.0f);
    RandMat(r, g_node, true);
    for (size_t off : {0x70, 0x74, 0x78}) put<float>(g_node, off, r.chance(85) ? 1.0f : r.f(2.0f, {0.0f, 1.0f}, 3));
    put<uint64_t>(g_actor, 0, W.hasNode ? reinterpret_cast<uint64_t>(g_node) : 0);
    put<uint16_t>(g_actor, 0x88, r.chance(50) ? 0 : 1);
    put<uint16_t>(g_otherActor, 0x88, r.chance(50) ? 0 : 1);
    put<uint32_t>(g_animComp, 0x1c, W.animHcomp);
    put<uint32_t>(g_camComp, 0x1c, W.camHcomp);
    for (int j = 0; j < 3; j++) put<float>(g_driftComp, 0x5c + 4 * j, W.drift[j]);
    put<uint64_t>(g_cfg, 0, r.next());

    std::memset(g_mover, 0, sizeof g_mover);
    for (size_t off = 0x10; off < 0x400; off += 4) put<uint32_t>(g_mover, off, uint32_t(r.next()));
    put<uint64_t>(g_mover, 0x10, reinterpret_cast<uint64_t>(g_actor));
    put<uint32_t>(g_mover, 0x48, r.chance(50) ? W.animH : uint32_t(r.next()));
    put<uint32_t>(g_mover, 0x4c, r.chance(50) ? W.camH : uint32_t(r.next()));
    for (size_t off : {0xc3, 0xc4, 0xb8, 0x110, 0x124, 0x2f0, 0x300, 0x3a0, 0xa9, 0xaa}) g_mover[off] = 0;
    g_mover[0xc4] = r.chance(40);
    g_mover[0x110] = g_mover[0xc4] ? 0 : r.chance(60);
    g_mover[0xa8] = r.chance(70);
    g_mover[0x2b9] = r.chance(50);
    g_mover[0x2f0] = !W.hero && r.chance(30);
    g_mover[0x300] = !(W.hero && W.target) && r.chance(30);
    g_mover[0x3a0] = !W.cfg2 && r.chance(40);
    if (W.clipFound) put<float>(g_mover, 0x120, -r.uni(0.0f, 1.0f));
    else put<float>(g_mover, 0x120, r.chance(40) ? 0.0f : r.uni(-1.0f, 1.0f));
    for (size_t off : {0x94, 0x98, 0x9c}) put<float>(g_mover, off, r.chance(50) ? 0.0f : r.f(5.0f, {0.0f}, 2));
    RandMat(r, g_mover + 0x54, true);
    put<float>(g_mover, 0x294, r.uni(0.5f, 2.0f));
    put<float>(g_mover, 0x298, r.chance(50) ? r.uni(0.5f, 2.0f) : r.f(2.0f, {0.0f, 1.3963f}, 3));
    std::memcpy(pm.b, g_mover, sizeof g_mover);
    g_exeLog.clear();
    g_portLog.clear();

    const float dt = r.chance(70) ? 1.0f / 60 : r.f(0.1f, {0.0f}, 3);
    g_log = &g_exeLog;
    reinterpret_cast<F13>(e.base + (which ? 0x99be40 : 0x3347ed0))(g_mover, dt);
    g_log = &g_portLog;
    if (which) Vf13(pm, dt, env);
    else BaseVf13(pm, dt, env);
    cnt[which]++;
    for (const Log& l : g_exeLog) {
      lensSets += l.id == kLLens;
      dofs += l.id == kLDof;
      drifts += l.id == kLNodePos;
      tweaks += l.id == kLList;
    }
    inits += which && !get<uint8_t>(pm.b, 0x2b9) == 0;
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
  std::fprintf(stderr, "%d cases: base vf13 %zu, vf13 %zu (lens writes %zu, dof sets %zu, node position writes %zu, clip lists %zu)\n", n, cnt[0], cnt[1], lensSets, dofs, drifts, tweaks);
  return k.report();
}
