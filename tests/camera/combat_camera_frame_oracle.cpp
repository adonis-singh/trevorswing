// Oracle for the combat mover's frame batch (port/camera/combat_camera.cpp: FrameBatch): the exe's 0x9914d0 with LookCameraMover's 0x3344100,
// RotateVector 0x31297d0 and the blender's getters 0x9c9730 / 0x9c9c40 real, on movers built here. Stubs: the mover's actor handle 0x29ba730 and
// the active-camera test 0x3361940, the camera node 0x3346a20 (a fake node whose vf20 gives the case's rotation), the handle lookup 0x29bd7b0
// (the camera component +0x48, the blender +0x1008, the three components +0xff8 / +0xff0 / +0xff4 the batch updates after) and those three's
// updates 0x9d7190 / 0x9a7540 / 0x9c2850, which log their dt; the mover's vf13, vf14 and vf28 are the test's (a fake vtable): the first two log
// their arguments and write the mover as FrameA and FrameB do (+0x268, the stick words), the port's FrameWorld the same.
//   combat_camera_frame_oracle [recordings dir] [test set] [cases]
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "../melee/common.h"
#include "msm2/combat_camera.h"
#include "oracle.h"
#include "recording.h"

using namespace msm2::combatcam;
using namespace melee_test;
using msm2::Quat;

#define MSABI __attribute__((ms_abi))

namespace {

constexpr int kMovers = 4;
alignas(16) uint8_t g_mover[kMovers][kMoverSize], g_port[kMovers][kMoverSize], g_node[0x20], g_blender[0x600], g_camera[0x10], g_comp[3][0x10];
uint64_t g_moverVtable[40], g_nodeVtable[40];
int g_err, g_errLine;
#define ERR (g_err++, g_errLine = __LINE__)
struct Case {
  uint8_t active[kMovers], node[kMovers], camera[kMovers], comp[kMovers][3], writesFrame[kMovers];
  Quat turn;
  float scale;
} Z;
std::vector<uint32_t> g_log, g_portLog;
int MoverOf(const uint8_t* at) {
  const ptrdiff_t i = (at - g_mover[0]) / ptrdiff_t(kMoverSize);
  return at >= g_mover[0] && i < kMovers ? int(i) : -1;
}
uint32_t Bits(float f) { return __builtin_bit_cast(uint32_t, f); }
MSABI const uint32_t* s_actor(const uint8_t* mover, uint32_t* out) {  // 0x29ba730: the mover's actor handle
  const int i = MoverOf(mover);
  if (i < 0 || mover != g_mover[i]) ERR;
  *out = 0x5000u + uint32_t(i);
  return out;
}
MSABI uint8_t s_active(uint32_t handle, uint8_t one) {  // 0x3361940
  if (handle < 0x5000 || handle >= 0x5000 + kMovers || one != 1) return ERR, 0;
  return Z.active[handle - 0x5000];
}
MSABI uint8_t* s_node(const uint8_t* mover) {  // 0x3346a20
  const int i = MoverOf(mover);
  return i >= 0 && Z.node[i] ? g_node : nullptr;
}
MSABI Quat* s_turn(const uint8_t* node, Quat* out) {  // the node's vf20
  if (node != g_node) ERR;
  *out = Z.turn;
  return out;
}
MSABI uint8_t* s_resolve(const uint8_t* handle) {  // 0x29bd7b0
  const int i = MoverOf(handle);
  if (i < 0) return ERR, nullptr;
  switch (handle - g_mover[i]) {
    case 0x48: return Z.camera[i] ? g_camera : nullptr;
    case 0x1008: return g_blender;
    case 0xff8: return Z.comp[i][0] ? g_comp[0] : nullptr;
    case 0xff0: return Z.comp[i][1] ? g_comp[1] : nullptr;
    case 0xff4: return Z.comp[i][2] ? g_comp[2] : nullptr;
    default: return ERR, nullptr;
  }
}
MSABI void s_update0(const uint8_t* c, float dt) { g_log.push_back(0x100 + uint32_t(c - g_comp[0])), g_log.push_back(Bits(dt)); }  // 0x9d7190
MSABI void s_update1(const uint8_t* c) { g_log.push_back(0x200 + uint32_t(c - g_comp[0])); }                                       // 0x9a7540
MSABI void s_update2(const uint8_t* c, float dt) { g_log.push_back(0x300 + uint32_t(c - g_comp[0])), g_log.push_back(Bits(dt)); }  // 0x9c2850
// What FrameA and FrameB leave in the base mover's words 0x3344100 then reads or clears.
void FrameWrites(uint8_t* m, int i, uint32_t frame, int which) {
  if (which == 13 && Z.writesFrame[i]) put<uint32_t>(m, kFrameNumber, frame);
  put<uint32_t>(m, 0x37c + 4 * size_t(which - 13), 0x1234u + uint32_t(which));
  m[0x2fd] = 1;
}
uint32_t g_frame, g_frameAlt;
MSABI void s_frameA(uint8_t* mover, float dt) {  // vf13
  const int i = MoverOf(mover);
  g_log.push_back(13), g_log.push_back(uint32_t(i)), g_log.push_back(Bits(dt));
  FrameWrites(mover, i, mover[kAltClock] ? g_frameAlt : g_frame, 13);
}
MSABI void s_frameB(uint8_t* mover, float dt, uint8_t one) {  // vf14
  const int i = MoverOf(mover);
  g_log.push_back(14), g_log.push_back(uint32_t(i)), g_log.push_back(Bits(dt)), g_log.push_back(one);
  FrameWrites(mover, i, 0, 14);
}
MSABI float s_scale(const uint8_t*) { return Z.scale; }  // vf28
MSABI uint64_t s_zero() { return 0; }

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ThreadSetup();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
  ts::Checker k{"combat_camera_frame_oracle"};
  Rng r(17);
  const auto& e = o.exe;
  e.patch_jump(0x29ba730, (const void*)&s_actor);
  e.patch_jump(0x3361940, (const void*)&s_active);
  e.patch_jump(0x3346a20, (const void*)&s_node);
  e.patch_jump(0x29bd7b0, (const void*)&s_resolve);
  e.patch_jump(0x9d7190, (const void*)&s_update0);
  e.patch_jump(0x9a7540, (const void*)&s_update1);
  e.patch_jump(0x9c2850, (const void*)&s_update2);
  for (auto& slot : g_moverVtable) slot = reinterpret_cast<uint64_t>(&s_zero);
  for (auto& slot : g_nodeVtable) slot = reinterpret_cast<uint64_t>(&s_zero);
  g_moverVtable[13] = reinterpret_cast<uint64_t>(&s_frameA), g_moverVtable[14] = reinterpret_cast<uint64_t>(&s_frameB), g_moverVtable[28] = reinterpret_cast<uint64_t>(&s_scale);
  g_nodeVtable[20] = reinterpret_cast<uint64_t>(&s_turn);
  put<uint64_t>(g_node, 0, reinterpret_cast<uint64_t>(g_nodeVtable));
  const auto oBatch = o.fn<MSABI void (*)(uint8_t**, int32_t, float)>(0x9914d0);
  uint32_t& frame = e.ref<uint32_t>(0xc10e6f4);
  uint32_t& frameAlt = e.ref<uint32_t>(0xc10e708);
  double& frameTime = e.ref<double>(0xc10e6e8);
  double& timeScale = e.ref<double>(0xc10e6a0);
  double& frameTimeAlt = e.ref<double>(0xc10e700);
  int movers = 0, ran = 0, frames = 0, off = 0, skipped = 0, edges = 0, cleared = 0;
  for (int i = 0; i < n; ++i) {
    for (size_t at = 0; at < sizeof Z; at++) reinterpret_cast<uint8_t*>(&Z)[at] = uint8_t(r.chance(15) ? 0 : 1);
    Z.turn = {r.f(1), r.f(1), r.f(1), r.f(1)}, Z.scale = r.chance(60) ? 1.0f : r.f(2);
    for (size_t at = 0; at < sizeof g_blender; at += 8) put<uint64_t>(g_blender, at, r.next());
    frame = uint32_t(r.next() % 4), frameAlt = uint32_t(r.next() % 4);
    frameTime = r.chance(10) ? double(r.f(1)) : double(r.uni(0.001f, 0.05f));
    timeScale = r.chance(25) ? double(r.f(2)) : r.chance(50) ? 1.0 : double(r.uni(0.05f, 1.0f));
    frameTimeAlt = r.chance(10) ? double(r.f(1)) : double(r.uni(0.001f, 0.05f));
    if (r.chance(70)) frameTime *= 1.0 + 1e-9 * double(r.next() % 1000), timeScale *= 1.0 + 1e-9 * double(r.next() % 1000), frameTimeAlt *= 1.0 + 1e-9 * double(r.next() % 1000);  // doubles that are no float's
    g_frame = frame, g_frameAlt = frameAlt;
    const int count = int(r.next() % (kMovers + 1));
    const float dt = r.f(0.05f);
    uint8_t* list[kMovers];
    for (int q = 0; q < kMovers; q++) {
      uint8_t* m = g_mover[q];
      for (size_t at = 0; at < kMoverSize; at += 8) put<uint64_t>(m, at, r.next());
      put<uint64_t>(m, 0, reinterpret_cast<uint64_t>(g_moverVtable));
      m[0x25] = uint8_t(r.chance(80) ? 1 : r.next());
      put<uint32_t>(m, kFrameNumber, uint32_t(r.next() % 4));
      m[kAltClock] = uint8_t(r.chance(75) ? 0 : r.next()), m[0x2fc] = uint8_t(r.chance(40) ? 0 : r.next());
      put<float>(m, 0x18, r.chance(50) ? 1.0f : r.f(2));
      const int edge = int(r.next() % 8);  // the settle test's thresholds: +0x298 against 0.0001, the larger of |+0x2d4|, |+0x2d8| against 0.001
      put<float>(m, 0x298, edge == 0 ? 0.0001f : edge == 1 ? std::nextafter(0.0001f, 0.0f) : r.chance(60) ? r.uni(0, 0.0002f) : r.f(1));
      put<float>(m, 0x2d4, edge == 2 ? 0.001f : edge == 3 ? std::nextafter(0.001f, 0.0f) : edge == 4 ? -0.001f : r.chance(60) ? r.uni(-0.002f, 0.002f) : r.f(1));
      put<float>(m, 0x2d8, edge >= 2 && edge <= 4 ? r.uni(-0.0005f, 0.0005f) : r.chance(60) ? r.uni(-0.002f, 0.002f) : r.f(1));
      edges += q < count && edge <= 4;
      list[q] = m;
    }
    std::memcpy(g_port, g_mover, sizeof g_mover);
    g_log.clear();
    oBatch(list, count, dt);
    const std::vector<uint32_t> want = g_log;
    g_log.clear();
    for (int q = 0; q < count; q++) {
      uint8_t* m = g_port[q];
      FrameIn in;
      in.active = Z.active[q], in.node = Z.node[q], in.turn = Z.turn, in.camera = Z.camera[q], in.scale = Z.scale;
      in.boomOffset = get<float>(g_blender, 0x1c8 + 0x28), in.sideOffset = get<float>(g_blender, 0x1c8 + 0x44);
      in.boomExtra = get<float>(g_blender, 0x4e8 + 0x28), in.sideHold = get<float>(g_blender, 0x4e8 + 0x44);
      in.frame = frame, in.frameAlt = frameAlt, in.frameTime = frameTime, in.timeScale = timeScale, in.frameTimeAlt = frameTimeAlt;
      struct World final : FrameWorld {
        uint8_t* m;
        int q;
        void FrameA(float d) override { g_log.push_back(13), g_log.push_back(uint32_t(q)), g_log.push_back(Bits(d)), FrameWrites(m, q, m[kAltClock] ? g_frameAlt : g_frame, 13); }
        void FrameB(float d) override { g_log.push_back(14), g_log.push_back(uint32_t(q)), g_log.push_back(Bits(d)), g_log.push_back(1), FrameWrites(m, q, 0, 14); }
      } world;
      world.m = m, world.q = q;
      const bool runs = (m[0x25] & 2) == 0 && (m[0x25] & 1) != 0;
      const uint8_t settle = m[0x2fc];
      const size_t before = g_log.size();
      FrameBatch(m, in, world);
      ++movers, skipped += !runs, off += runs && !(in.camera && in.active), ran += runs && in.camera && in.active, frames += g_log.size() != before, cleared += runs && settle && !m[0x2fc];
      // The three components' updates after, while the byte +0x1080 is set: the caller's, with dt x the mover's +0x18.
      if (runs && m[kSourcesOn]) {
        const float scaled = dt * get<float>(m, 0x18);
        if (Z.comp[q][0]) g_log.push_back(0x100), g_log.push_back(Bits(scaled));
        if (Z.comp[q][1]) g_log.push_back(0x210);
        if (Z.comp[q][2]) g_log.push_back(0x320), g_log.push_back(Bits(scaled));
      }
    }
    k.eq_bytes({g_port[0], sizeof g_port}, {g_mover[0], sizeof g_mover}, "0x9914d0 movers", uint64_t(i));
    k.eq_u32(g_log == want, 1, "0x9914d0's calls (vf13, vf14, the three updates) and their dt", uint64_t(i));
    if (g_err) std::fprintf(stderr, "case %d: stub check at line %d\n", i, g_errLine);
    k.eq_u32(uint32_t(g_err), 0, "stub argument checks", uint64_t(i));
    g_err = 0;
  }
  std::fprintf(stderr, "0x9914d0: %d cases, %d movers: %d skipped by the byte +0x25, %d without a camera or off the active camera, %d whole (FrameA and FrameB called for %d; the settle byte cleared for %d); %d at a threshold of the settle test\n",
               n, movers, skipped, off, ran, frames, cleared, edges);
  return k.report();
}
