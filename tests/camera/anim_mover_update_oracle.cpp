// Oracle test of the mover's update (Update, port/camera/anim_mover.cpp, vf10 0x99b7a0) from Spider-Man2.exe beside the port on random mover images and random
// engine answers. Compared: the whole 0x600-byte mover image and the ordered log of engine calls with their arguments. Stubbed (logged): the four pose calls
// 0x99ffa0, 0x99f7c0, 0x3347b60, 0x9a02f0 (each also writes a pattern into the mover image, so their order is visible), the camera / anim / hero components, the
// synced manager and its members, the combat camera, the handle release and the actor destruction. The return value of the paths that end in a callee
// (the AL left by 0x9a02f0 / 0x29bd730, the tail call to 0x28a4cf0) is not compared.
// Usage: anim_mover_update_oracle [cases]
#include <array>
#include <cstdio>
#include <vector>

#include "mover_oracle.h"

using namespace msm2;
using namespace msm2::animcam;
using namespace moveroracle;

namespace {

struct World {
  bool camActive, animA, animB, sync, hero, comp3, node, member[4], memberComp[4];
  int noCam, syncCount;
  uint32_t newHandle[4], ownHandle;
} W;

struct Log {
  uint32_t id;
  std::array<uint32_t, 4> v;
  bool operator==(const Log& o) const { return id == o.id && v == o.v; }
};
std::vector<Log> g_exeLog, g_portLog;
std::vector<Log>* g_log = &g_exeLog;
enum : uint32_t { kAnchor, kOffset, kStep, kLook, kStop, kRelease, kCamRel, kCamRelNo, kDestroy, kDisable, kCreate };
void L(uint32_t id, uint32_t a = 0, uint32_t b = 0, uint32_t c = 0, uint32_t d = 0) { g_log->push_back({id, {a, b, c, d}}); }

uint64_t g_base;
alignas(16) uint8_t g_mover[0x600];
alignas(16) uint8_t g_actor[0x100], g_camComp[0x100], g_animComp[0x100], g_hero[0x100], g_cmComp[0x100], g_sync[0xb00], g_node[0x100], g_nodeActor[0x100], g_comp3[0x100],
    g_member[4][0x100], g_memberComp[0x100], g_newComp[4][0x100], g_vtable[0x100];
uint32_t g_membersIdx[4] = {0, 1, 2, 3};
uint8_t g_handleBuf[0x40];

MSABI void* s_comp(void* rcx, void* classInfo) {
  const uint64_t rva = uint64_t(reinterpret_cast<uintptr_t>(classInfo)) - g_base;
  const uint8_t* a = static_cast<const uint8_t*>(rcx);
  if (rva == 0xbae3190) return g_camComp;
  if (rva == 0xba9e3a0) return g_animComp;
  if (rva == 0xb21eef0) return g_cmComp;
  if (rva == 0xb21fd70) return W.comp3 ? g_comp3 : nullptr;
  if (rva == 0xae76ea0) {
    for (int i = 0; i < 4; i++)
      if (a == g_member[i] + 0x58 || a == g_member[i] + 0x80) return W.memberComp[i] ? g_memberComp : nullptr;
  }
  std::fprintf(stderr, "component %llx\n", (unsigned long long)rva);
  std::abort();
}
MSABI uint8_t s_active(void*, uint8_t) { return W.camActive; }
MSABI void* s_node(void*) { return W.node ? g_node : nullptr; }
MSABI void* s_sync(void*, uint32_t, uint32_t) { return W.sync ? g_sync : nullptr; }
MSABI void* s_member(void*, void*, int i) { return &g_membersIdx[i]; }
MSABI void* s_actor(const uint8_t* h) {
  if (h >= g_mover && h < g_mover + 0x600) {
    if (h - g_mover == 0x148) return W.hero ? g_hero : nullptr;
    std::abort();
  }
  const int i = int(*reinterpret_cast<const uint32_t*>(h));
  return W.member[i] ? g_member[i] : nullptr;
}
MSABI void s_disable(void*, int) { L(kDisable); }
MSABI void* s_create(void* actor, void*, uint32_t* stamp) {
  for (int i = 0; i < 4; i++)
    if (actor == g_member[i]) {
      L(kCreate, uint32_t(i), *stamp);
      put<uint32_t>(g_newComp[i], 0x1c, W.newHandle[i]);
      return g_newComp[i];
    }
  std::abort();
}
MSABI void s_anchor(uint8_t* m) {
  L(kAnchor);
  put<uint32_t>(m, 0x60, get<uint32_t>(m, 0x60) ^ 0x1111);
}
MSABI void s_offset(uint8_t* m, float dt) {
  L(kOffset, __builtin_bit_cast(uint32_t, dt));
  put<uint32_t>(m, 0x64, get<uint32_t>(m, 0x64) + 7);
  m[0x2b8] |= 0x2;
}
MSABI void s_step(uint8_t* m, float dt) {
  L(kStep, __builtin_bit_cast(uint32_t, dt));
  put<uint32_t>(m, 0x68, get<uint32_t>(m, 0x68) * 3 + 1);
}
MSABI uint8_t s_look(uint8_t* m, float dt) {
  L(kLook, __builtin_bit_cast(uint32_t, dt));
  put<uint32_t>(m, 0x6c, get<uint32_t>(m, 0x6c) ^ 0x5a5a);
  return 0;
}
MSABI void s_stop(void*, uint8_t a, uint8_t b, float c) { L(kStop, uint32_t(a), uint32_t(b), __builtin_bit_cast(uint32_t, c)); }
MSABI uint8_t s_release(uint32_t* h) {
  L(kRelease, uint32_t(reinterpret_cast<uint8_t*>(h) - g_mover), *h);
  *h = 0xffffffffu;
  return 0;
}
MSABI uint32_t* s_ownHandle(void*, void*) {
  put<uint32_t>(g_handleBuf, 0, W.ownHandle);
  return reinterpret_cast<uint32_t*>(g_handleBuf);
}
MSABI void s_camRel(void*, uint32_t h, float, uint32_t, uint8_t) { L(kCamRel, h, 0, 0, 0); }
MSABI void s_camRelNo(void*, uint32_t h, int a) { L(kCamRelNo, h, uint32_t(a)); }
MSABI void s_destroy(void*, void*) { L(kDestroy); }

struct PortEnv : UpdateEnv {
  bool CamActive() override { return W.camActive; }
  int NoCameraFlag() override { return W.noCam; }
  bool AnimFlagA() override { return g_animComp[0xa0] & 1; }
  bool AnimFlagB() override { return g_animComp[0xa8] & 1; }
  bool SyncMgr() override { return W.sync; }
  int SyncCount() override { return W.syncCount; }
  bool SyncMember(int i, uint32_t stamp, uint32_t* handle) override {
    if (!W.member[i]) return false;
    if (W.memberComp[i]) L(kDisable);
    L(kCreate, uint32_t(i), stamp);
    *handle = W.newHandle[i];
    return true;
  }
  void Anchor(Mover& m) override {
    L(kAnchor);
    put<uint32_t>(m.b, 0x60, get<uint32_t>(m.b, 0x60) ^ 0x1111);
  }
  void Offset(Mover& m, float dt) override {
    L(kOffset, __builtin_bit_cast(uint32_t, dt));
    put<uint32_t>(m.b, 0x64, get<uint32_t>(m.b, 0x64) + 7);
    m.b[0x2b8] |= 0x2;
  }
  void Step(Mover& m, float dt) override {
    L(kStep, __builtin_bit_cast(uint32_t, dt));
    put<uint32_t>(m.b, 0x68, get<uint32_t>(m.b, 0x68) * 3 + 1);
  }
  void Look(Mover& m, float dt) override {
    L(kLook, __builtin_bit_cast(uint32_t, dt));
    put<uint32_t>(m.b, 0x6c, get<uint32_t>(m.b, 0x6c) ^ 0x5a5a);
  }
  bool HeroExists() override { return W.hero; }
  void StopCombatCamera() override { L(kStop, 1, 0, __builtin_bit_cast(uint32_t, -1.0f)); }
  void ReleaseHandle(uint32_t* h) override {
    L(kRelease, uint32_t(reinterpret_cast<uint8_t*>(h) - pmBase), *h);
    *h = 0xffffffffu;
  }
  bool CamNodeComp() override { return W.node && W.comp3; }
  uint32_t OwnHandle() override { return W.ownHandle; }
  void ReleaseCamera(uint32_t h) override { L(kCamRel, h, 0, 0, 0); }
  void ReleaseCameraNoComp(uint32_t h) override { L(kCamRelNo, h, 0); }
  void DestroyActor() override { L(kDestroy); }
  uint8_t* pmBase = nullptr;
};

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 1 ? std::atoi(argv[1]) : 1000000;
  ts::Checker k{"anim_mover_update_oracle"};
  Rng r(5);
  const auto& e = o.exe;
  g_base = e.base;
  e.patch_jump(0x29bea20, reinterpret_cast<const void*>(&s_comp));
  e.patch_jump(0x29bd860, reinterpret_cast<const void*>(&s_comp));
  e.patch_jump(0x2983a60, reinterpret_cast<const void*>(&s_active));
  e.patch_jump(0x2983930, reinterpret_cast<const void*>(&s_node));
  e.patch_jump(0x99dad0, reinterpret_cast<const void*>(&s_sync));
  e.patch_jump(0x36a0940, reinterpret_cast<const void*>(&s_member));
  e.patch_jump(0x28a8970, reinterpret_cast<const void*>(&s_actor));
  e.patch_jump(0x29ba570, reinterpret_cast<const void*>(&s_disable));
  e.patch_jump(0x28a42c0, reinterpret_cast<const void*>(&s_create));
  e.patch_jump(0x99ffa0, reinterpret_cast<const void*>(&s_anchor));
  e.patch_jump(0x99f7c0, reinterpret_cast<const void*>(&s_offset));
  e.patch_jump(0x3347b60, reinterpret_cast<const void*>(&s_step));
  e.patch_jump(0x9a02f0, reinterpret_cast<const void*>(&s_look));
  e.patch_jump(0x103c310, reinterpret_cast<const void*>(&s_stop));
  e.patch_jump(0x29bd730, reinterpret_cast<const void*>(&s_release));
  e.patch_jump(0x29ba730, reinterpret_cast<const void*>(&s_ownHandle));
  e.patch_jump(0x105c6b0, reinterpret_cast<const void*>(&s_camRel));
  e.patch_jump(0x35de2d0, reinterpret_cast<const void*>(&s_camRelNo));
  e.patch_jump(0x28a4cf0, reinterpret_cast<const void*>(&s_destroy));
  e.patch_jump(0x2cef5f0, reinterpret_cast<const void*>(&s_destroy));
  put<uint64_t>(g_node, 0x10, reinterpret_cast<uint64_t>(g_nodeActor));
  int32_t& noCam = e.ref<int32_t>(0xa1967e4);

  PortEnv env;
  Mover pm;
  env.pmBase = pm.b;
  size_t paths[4] = {};
  using F10 = MSABI uint8_t (*)(void*, float);
  for (int i = 0; i < n; i++) {
    W.camActive = r.chance(60);
    W.noCam = r.chance(50) ? 0 : int(r.next() % 3);
    noCam = W.noCam;
    W.sync = r.chance(60);
    W.hero = r.chance(80);
    W.comp3 = r.chance(50);
    W.node = r.chance(70);
    W.syncCount = int(r.next() % 5);
    for (int j = 0; j < 4; j++) {
      W.member[j] = r.chance(80);
      W.memberComp[j] = r.chance(50);
      W.newHandle[j] = uint32_t(r.next());
    }
    W.ownHandle = uint32_t(r.next());
    g_animComp[0xa0] = uint8_t(r.next());
    g_animComp[0xa8] = uint8_t(r.next());
    put<uint16_t>(g_actor, 0x88, r.chance(50) ? 0 : 1);
    put<uint16_t>(g_hero, 0x88, r.chance(50) ? 0 : 1);
    put<uint16_t>(g_nodeActor, 0x88, r.chance(50) ? 0 : 1);
    for (auto& m : g_member) put<uint16_t>(m, 0x88, r.chance(50) ? 0 : 1);
    put<int32_t>(g_sync, 0xa18, W.syncCount);

    std::memset(g_mover, 0, sizeof g_mover);
    for (size_t off = 0x10; off < 0x600; off += 4) put<uint32_t>(g_mover, off, uint32_t(r.next()));
    put<uint64_t>(g_mover, 0x10, reinterpret_cast<uint64_t>(g_actor));
    if (r.chance(50)) g_mover[0x2b8] &= ~0x30;
    put<uint32_t>(g_mover, 0x164, r.chance(50) ? uint32_t(10 + r.next() % 2) : uint32_t(r.next() % 14));
    std::memcpy(pm.b, g_mover, sizeof g_mover);
    g_exeLog.clear();
    g_portLog.clear();

    const float dt = r.chance(70) ? 1.0f / 60 : r.uni(0.0f, 0.1f);
    g_log = &g_exeLog;
    reinterpret_cast<F10>(e.base + 0x99b7a0)(g_mover, dt);
    g_log = &g_portLog;
    const bool ended = Update(pm, dt, env);
    paths[(W.camActive || W.noCam == 0) ? ((g_animComp[0xa0] & 1) && !(g_animComp[0xa8] & 1) ? 0 : 1) : 2]++;
    paths[3] += ended;
    k.eq_bytes({pm.b, sizeof pm.b}, {g_mover, sizeof g_mover}, "mover image", uint64_t(i));
    bool same = g_exeLog.size() == g_portLog.size();
    for (size_t j = 0; same && j < g_exeLog.size(); j++) same = g_exeLog[j] == g_portLog[j];
    k.eq_u32(same, 1, "engine calls in order", uint64_t(i));
    if (!same && k.failed < 4) {
      for (const Log& l : g_exeLog) std::fprintf(stderr, "  exe  %u %08x %08x %08x\n", l.id, l.v[0], l.v[1], l.v[2]);
      for (const Log& l : g_portLog) std::fprintf(stderr, "  port %u %08x %08x %08x\n", l.id, l.v[0], l.v[1], l.v[2]);
    }
  }
  std::fprintf(stderr, "%d cases: pose path %zu, idle path %zu, ending path %zu (ended %zu)\n", n, paths[0], paths[1], paths[2], paths[3]);
  return k.report();
}
