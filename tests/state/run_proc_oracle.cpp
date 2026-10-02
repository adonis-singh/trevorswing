// Oracle test of the Run processor's message handler (port/state/run_proc.cpp): RunProcMessage vf15 0x12ff8e0 with
// vf22 0x13002b0, vf24 0x1300e70, vf28 0x1301570, and RunProcIdleAnim vf21 0x1300280, from Spider-Man2.exe. The message
// members (0x3093b20 / 0x35051c0), vf23, 0x28a5b60, the steering configs (0x107ccc0 / 0x107cfe0 / 0x107c820),
// MoverStandard_Move 0x35145b0, the graph floats 0x28cebc0, the head look 0x1459690, the foot effect (0x325e780,
// 0x325e720, 0x32607e0, 0x32607f0), the sound 0x2a3eea0 and its actor id 0x29ba730 are stubs; Mover_SetF5c8 0x3514e50
// runs as it is. Compares the processor, the mover's facing rates, the effect's +0x78 and the stub calls.
// Needs the game files. Usage: state_run_proc_oracle <recordings> <test set> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <vector>

#include "msm2/state_run.h"
#include "oracle.h"

using namespace msm2;
using namespace msm2::state;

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
};

float val(Rng& r, float a, float b) {
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 0.5f, 1e30f, INFINITY, -INFINITY, NAN, -NAN};
  return r.chance(6) ? k[r.next() % std::size(k)] : r.uni(a, b);
}

enum Ev : uint8_t { eField = 1, eSize, eGraphVars, eLocal, eSteer, eMove, eGraph, eHead, eFxParam, eFxOff, eFxBegin,
                    eFxEnd, eSound };

constexpr uint32_t kKeys[] = {0xcb86ef8f, 0xb37847ee, 0x5becae87, 0x71e819a6, 0xc9a08f92, 0xc6d5613e,
                              0xbcb74ebf, 0x8011f4c8, 0xf877c628, 0x955047ae, 0xcb342342, 0x7a248ff0,
                              0xbeda8e97, 0x5263ab89, 0x31b78a49, 0x3ecc7218, 0x3cb31d7d};
constexpr uint32_t kSizes[] = {12, 12, 4, 4, 4, 1, 4, 4, 1, 1, 1, 1, 1, 1, 4, 4, 4};
constexpr int kN = int(std::size(kKeys));

struct Ctx {
  std::vector<uint8_t> log;
  bool present[kN]{}, fail[kN]{};
  uint8_t value[kN][12]{};
  bool local = false, fxKeep = false;
  float headYaw = 0, headPitch = 0;
  alignas(16) uint8_t steer[3][0x30]{};
  void add(Ev e, uint32_t v = 0) {
    log.push_back(e);
    const auto* q = reinterpret_cast<const uint8_t*>(&v);
    log.insert(log.end(), q, q + 4);
  }
  void addf(Ev e, float f) {
    uint32_t v;
    std::memcpy(&v, &f, 4);
    add(e, v);
  }
  int index(uint32_t key) const {
    for (int i = 0; i < kN; ++i)
      if (kKeys[i] == key) return i;
    std::abort();
  }
} c;

alignas(16) uint8_t g_actor[0x40], g_cache[0x400], g_graph[0x40], g_mover[0x800], g_fx[0x100], g_cfgObj[0x40],
    g_msgObj[0x40];
uint8_t g_keyIdx[kN];
void* g_msg[2] = {g_msgObj, nullptr};
uint8_t* g_proc = nullptr;

MSABI const uint8_t* s_member(const void* t, uint32_t key) {
  if (t != g_msgObj + 0x10) std::abort();
  c.add(eField, key);
  const int i = c.index(key);
  return c.present[i] ? &g_keyIdx[i] : nullptr;
}
MSABI bool s_read(void* msg, uint64_t idx, void* dst, uint64_t size) {
  if (msg != g_msg || idx >= uint64_t(kN) || size != kSizes[idx]) std::abort();
  c.add(eSize, uint32_t(size));
  if (c.fail[idx]) return false;
  std::memcpy(dst, c.value[idx], size);
  return true;
}
MSABI void s_graphVars(void* p, uint8_t on) {
  if (p != g_proc) std::abort();
  c.add(eGraphVars, on != 0);
}
MSABI bool s_local(void* a) {
  if (a != g_actor) std::abort();
  return c.add(eLocal), c.local;
}
MSABI const void* s_steerSprint(void* o) { return o == g_cfgObj ? (c.add(eSteer, 2), c.steer[2]) : (std::abort(), nullptr); }
MSABI const void* s_steerWalk(void* o) { return o == g_cfgObj ? (c.add(eSteer, 1), c.steer[1]) : (std::abort(), nullptr); }
MSABI const void* s_steerRun(void* o) { return o == g_cfgObj ? (c.add(eSteer, 0), c.steer[0]) : (std::abort(), nullptr); }
void moveLog(const Vec3& d, const Vec3& f, bool turn) {
  for (float v : {d.x, d.y, d.z, f.x, f.y, f.z}) c.addf(eMove, v);
  c.add(eMove, turn);
}
MSABI void s_move(void* m, const Vec3* d, const Vec3* f, uint8_t turn, uint8_t snap) {
  if (m != g_mover || snap != 1) std::abort();
  moveLog(*d, *f, turn != 0);
}
MSABI void s_graphFloat(void* g, uint32_t var, float v) {
  if (g != g_graph) std::abort();
  c.add(eGraph, var), c.addf(eGraph, v);
}
void headLog(float yaw, float pitch, float ym, float pm) {
  for (float v : {yaw, pitch, ym, pm}) c.addf(eHead, v);
}
MSABI void s_head(void* a, float yaw, float pitch, float ym, float pm, float* yo, float* po) {
  if (a != g_actor || *yo != 0.0f || *po != 0.0f) std::abort();
  headLog(yaw, pitch, ym, pm);
  *yo = c.headYaw, *po = c.headPitch;
}
MSABI void s_fxParam(void* fx, uint32_t param, uint8_t one, uint64_t z, uint8_t b, float a1, float a2, uint32_t v) {
  if (fx != g_fx || one != 1 || z != 0 || b != 0 || a1 != 0x1.cccccc0p-2f || a2 != 0x1.cccccc0p-2f) std::abort();
  c.add(eFxParam, param), c.add(eFxParam, v);
}
MSABI void s_fxOff(void* fx, uint32_t param, uint64_t z) {
  if (fx != g_fx || z != 0) std::abort();
  c.add(eFxOff, param);
}
MSABI void s_fxBegin(void* fx, uint32_t six) {
  float k;
  std::memcpy(&k, g_fx + 0x78, 4);
  if (fx != g_fx || six != 6 || k != 0.5f) std::abort();
  c.add(eFxBegin);
}
MSABI void s_fxEnd(void* fx) {
  if (fx != g_fx) std::abort();
  c.add(eFxEnd);
}
uint32_t g_actorId = 0;
MSABI uint32_t* s_actorId(void* p, uint32_t* out) {
  if (p != g_proc) std::abort();
  return *out = g_actorId, out;
}
MSABI void s_sound(void* cls, uint32_t event, uint32_t id, uint64_t z0, uint32_t z1, uint8_t z2, uint64_t z3,
                   uint32_t z4, uint8_t one, float a, float b, uint64_t z5, uint64_t z6) {
  if (cls != reinterpret_cast<void*>(ts::Oracle::get().exe.base + 0xbb51c20) || id != g_actorId || z0 || z1 || z2 ||
      z3 || z4 || one != 1 || z5 || z6)
    std::abort();
  c.add(eSound, event), c.addf(eSound, a), c.addf(eSound, b);
}

struct Env : RunProcEnv {
  bool MessageField(uint32_t key, void* dst, uint32_t size) override {
    c.add(eField, key);
    const int i = c.index(key);
    if (!c.present[i]) return false;
    if (size != kSizes[i]) std::abort();
    c.add(eSize, size);
    if (c.fail[i]) return false;
    std::memcpy(dst, c.value[i], size);
    return true;
  }
  void MoverMove(const Vec3& d, const Vec3& f, bool turn) override { moveLog(d, f, turn); }
  bool LocalActor() override { return c.add(eLocal), c.local; }
  const RunSteerCfg& SteerCfg(int32_t gait) override {
    const int k = gait == kGaitSprint ? 2 : gait == kGaitWalk ? 1 : 0;
    c.add(eSteer, uint32_t(k));
    return *reinterpret_cast<const RunSteerCfg*>(c.steer[k]);
  }
  void GraphVars(bool force) override { c.add(eGraphVars, force); }
  void GraphFloat(uint32_t var, float v) override { c.add(eGraph, var), c.addf(eGraph, v); }
  void HeadLook(float yaw, float pitch, float ym, float pm, float* yo, float* po) override {
    headLog(yaw, pitch, ym, pm);
    *yo = c.headYaw, *po = c.headPitch;
  }
  bool HasFootFx() override {
    void* p;
    std::memcpy(&p, g_cache + 0x318, 8);
    return p != nullptr;
  }
  void FootFxParam(uint32_t param, uint32_t v) override { c.add(eFxParam, param), c.add(eFxParam, v); }
  void FootFxParamOff(uint32_t param) override { c.add(eFxOff, param); }
  void FootFxBegin() override {
    const float k = 0.5f;
    std::memcpy(g_fx + 0x78, &k, 4);
    c.add(eFxBegin);
  }
  void FootFxEnd() override { c.add(eFxEnd); }
  bool FootFxKeep() override { return c.fxKeep; }
  void Sound(uint32_t event, float a, float b) override { c.add(eSound, event), c.addf(eSound, a), c.addf(eSound, b); }
};

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
  ts::Checker k{"state_run_proc_oracle"};
  Rng r(1);

  o.exe.patch_jump(0x3093b20, (const void*)&s_member);
  o.exe.patch_jump(0x35051c0, (const void*)&s_read);
  o.exe.patch_jump(0x28a5b60, (const void*)&s_local);
  o.exe.patch_jump(0x107ccc0, (const void*)&s_steerSprint);
  o.exe.patch_jump(0x107cfe0, (const void*)&s_steerWalk);
  o.exe.patch_jump(0x107c820, (const void*)&s_steerRun);
  o.exe.patch_jump(0x35145b0, (const void*)&s_move);
  o.exe.patch_jump(0x28cebc0, (const void*)&s_graphFloat);
  o.exe.patch_jump(0x1459690, (const void*)&s_head);
  o.exe.patch_jump(0x325e780, (const void*)&s_fxParam);
  o.exe.patch_jump(0x325e720, (const void*)&s_fxOff);
  o.exe.patch_jump(0x32607e0, (const void*)&s_fxBegin);
  o.exe.patch_jump(0x32607f0, (const void*)&s_fxEnd);
  o.exe.patch_jump(0x2a3eea0, (const void*)&s_sound);
  o.exe.patch_jump(0x29ba730, (const void*)&s_actorId);
  uint8_t& fxKeep = o.exe.ref<uint8_t>(0xb1f1a20);
  auto o_message = o.fn<MSABI void (*)(void*, void*)>(0x12ff8e0);
  auto o_idle = o.fn<MSABI uint32_t (*)(void*)>(0x1300280);

  static void* procVt[0x40];
  for (auto& p : procVt) p = (void*)&std::abort;
  procVt[0xb0 / 8] = (void*)(o.exe.base + 0x13002b0);
  procVt[0xb8 / 8] = (void*)&s_graphVars;
  procVt[0xc0 / 8] = (void*)(o.exe.base + 0x1300e70);
  procVt[0xe0 / 8] = (void*)(o.exe.base + 0x1301570);
  auto put = [](uint8_t* b, size_t off, const void* p) { std::memcpy(b + off, &p, 8); };
  put(g_cache, 0x50, g_graph);
  put(g_cache, 0x80, g_cfgObj);
  put(g_cache, 0xf8, g_mover);
  alignas(16) uint8_t avoid[0x180]{};
  put(g_cache, 0x2c0, avoid);
  for (int i = 0; i < kN; ++i) g_keyIdx[i] = uint8_t(i);

  int sounds = 0, moves = 0;
  for (int i = 0; i < n; ++i) {
    alignas(16) RunProc p;
    for (size_t j = 0; j < sizeof p; ++j) reinterpret_cast<uint8_t*>(&p)[j] = uint8_t(r.next());
    auto* pb = reinterpret_cast<uint8_t*>(&p);
    put(pb, 0, procVt);
    put(pb, 0x10, g_actor);
    put(pb, 0xf0, g_cache);
    g_actorId = uint32_t(r.next());
    p.gait = r.chance(90) ? int32_t(0x17 + r.next() % 3) : int32_t(r.next());
    p.sprinting = r.chance(50) ? 0 : uint8_t(r.next());
    p.prevSprinting = r.chance(50) ? 0 : uint8_t(r.next());
    p.footFxAllowed = r.chance(30) ? 0 : uint8_t(r.next());
    p.footFx = r.chance(50) ? 0 : uint8_t(r.next());
    p.idleAnim = r.chance(50) ? 0 : uint32_t(r.next());
    for (float* f : {&p.pitchRange, &p.yawRange, &p.headPitchMax, &p.headYawMax}) *f = val(r, 0.1f, 3.2f);

    for (int j = 0; j < kN; ++j) {
      c.present[j] = r.chance(j == 0 ? 85 : 75), c.fail[j] = r.chance(5);
      for (auto& b : c.value[j]) b = uint8_t(r.next());
      if (kSizes[j] == 1 && r.chance(50)) c.value[j][0] = 0;
    }
    for (int j : {0, 1})
      for (int e = 0; e < 3; ++e) {
        const float v = val(r, -2, 2);
        std::memcpy(c.value[j] + 4 * e, &v, 4);
      }
    for (int j : {2, 3, 14, 15, 16}) {
      const float v = val(r, -4, 4);
      std::memcpy(c.value[j], &v, 4);
    }
    if (r.chance(80)) {
      const int32_t g = int32_t(0x17 + r.next() % 3);
      std::memcpy(c.value[7], &g, 4);
    }
    c.local = r.chance(70), c.fxKeep = r.chance(50);
    fxKeep = c.fxKeep;
    c.headYaw = val(r, -2, 2), c.headPitch = val(r, -1, 1);
    for (auto& cfg : c.steer)
      for (int e = 0; e < 12; ++e) {
        const float v = val(r, -100, 100);
        std::memcpy(cfg + 4 * e, &v, 4);
      }
    put(g_cache, 0x318, r.chance(20) ? nullptr : g_fx);
    const Vec3 facing{val(r, -1, 1), val(r, -1, 1), val(r, -1, 1)};
    std::memcpy(g_mover + 0x680, &facing, 12);
    for (int j = 0; j < 12; ++j) g_mover[0x5c8 + j] = uint8_t(r.next());
    for (int j = 0; j < 4; ++j) g_fx[0x78 + j] = uint8_t(r.next());
    const uint32_t avoidFlags = uint32_t(r.next());
    std::memcpy(avoid + 0x174, &avoidFlags, 4);
    uint8_t mover0[12], fx0[4];
    std::memcpy(mover0, g_mover + 0x5c8, 12), std::memcpy(fx0, g_fx + 0x78, 4);

    alignas(16) RunProc ex = p;
    g_proc = reinterpret_cast<uint8_t*>(&ex);
    c.log.clear();
    o_message(&ex, g_msg);
    const uint32_t exeIdle = o_idle(&ex);
    const std::vector<uint8_t> exeLog = c.log;
    uint8_t exeMover[12], exeFx[4];
    std::memcpy(exeMover, g_mover + 0x5c8, 12), std::memcpy(exeFx, g_fx + 0x78, 4);
    std::memcpy(g_mover + 0x5c8, mover0, 12), std::memcpy(g_fx + 0x78, fx0, 4);

    c.log.clear();
    g_proc = reinterpret_cast<uint8_t*>(&p);
    Env env;
    RunProcMessage(p, *reinterpret_cast<mover::MoverStandard*>(g_mover), env);
    const uint32_t portIdle = RunProcIdleAnim(p, avoidFlags);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&p), sizeof p}, {reinterpret_cast<const uint8_t*>(&ex), sizeof ex},
               "processor", i);
    k.eq_bytes({g_mover + 0x5c8, 12}, {exeMover, 12}, "mover facing rates", i);
    k.eq_bytes({g_fx + 0x78, 4}, {exeFx, 4}, "foot fx +0x78", i);
    k.eq_bytes({c.log.data(), c.log.size()}, {exeLog.data(), exeLog.size()}, "call log", i);
    k.eq_u32(portIdle, exeIdle, "idle anim", i);
    for (size_t j = 0; j < exeLog.size(); j += 5) sounds += exeLog[j] == eSound, moves += exeLog[j] == eMove;
  }
  std::fprintf(stderr, "sound entries %d, move entries %d\n", sounds, moves);
  return k.report();
}
