// Oracle test of the camera mode 0xb module 0xf798d0 (port/camera/controller.cpp ModeB_Update: the web strike camera)
// with its block read 0xf7b8b0 and aim context 0xf79c10 running for real. The exe runs on a FollowController buffer
// whose handles, actors, camera object, platform, config and aim context are stubs answering a random case; the
// module bytes, mode_blocks[3] and the aim calls must equal the port's. Needs the game files.
//
//   camera_modeb_oracle [cases]
#include <immintrin.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/camera.h"
#include "oracle.h"

using namespace msm2;
using namespace msm2::camera;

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
  float pick(float a, float b) {
    static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 1e-4f, INFINITY, NAN};
    return chance(3) ? k[next() % 7] : uni(a, b);
  }
  Vec3 vec(float m) { return {pick(-m, m), pick(-m, m), pick(-m, m)}; }
};

alignas(16) FollowController g_ctrl;
alignas(16) uint8_t g_target[0x90], g_entity[0x90], g_cm[0x300], g_cfgComp[0x10], g_camComp[0x120], g_camObj[0x10],
    g_plat[0x10], g_aim[0x10], g_aimCls[0x10];
alignas(16) Mat4 g_camMat, g_platMat;
alignas(16) CamBlockConfig g_cfg;
Vec3 g_targetPos, g_entityPos, g_heroPos;
void* g_camVt[0x20];
void* g_aimVt[0x20];
const void* g_clsFacing;
struct Case {
  bool target, platform, aimLive, aimIsA, createOk;
} g_a;
std::vector<uint8_t> g_log[2];
uint32_t g_newHandle;

void put(uint8_t* at, const void* p) { std::memcpy(at, &p, 8); }
template <class T> void val(int w, const T& v) {
  const uint8_t* b = reinterpret_cast<const uint8_t*>(&v);
  g_log[w].insert(g_log[w].end(), b, b + sizeof v);
}
uint8_t* mod() { return reinterpret_cast<uint8_t*>(&g_ctrl) + 0xbf8; }

MSABI const void* s_resolve(const uint32_t* h) {
  if (h == reinterpret_cast<const uint32_t*>(mod() + 0x30)) return g_a.target ? g_target : nullptr;
  if (h == reinterpret_cast<const uint32_t*>(mod() + 0xc)) return g_entity;
  std::abort();
}
MSABI const void* s_handle(const uint32_t* h) {
  if (h == reinterpret_cast<const uint32_t*>(mod() + 0x28)) return g_camComp;
  if (h == reinterpret_cast<const uint32_t*>(mod() + 0x10)) return g_cm;
  if (h == reinterpret_cast<const uint32_t*>(mod() + 0x14)) return g_cfgComp;
  if (h == reinterpret_cast<const uint32_t*>(mod() + 0x2c)) return g_a.aimLive ? g_aim : nullptr;
  std::abort();
}
MSABI const Mat4* s_camMat(const void* obj, Mat4* out) {
  if (obj != g_camObj) std::abort();
  *out = g_camMat;
  return out;
}
MSABI Mat4* s_plat(const void* p, Mat4* out, const Mat4* in) {
  if (p != g_plat) std::abort();
  *out = *in;
  out->r[3].x += g_platMat.r[3].x, out->r[3].z += g_platMat.r[3].z, out->r[0].y += g_platMat.r[0].y;
  return out;
}
MSABI const float* s_pos(const void* a) {
  if (a == g_target) return &g_targetPos.x;
  if (a == g_entity) return &g_entityPos.x;
  std::abort();
}
MSABI const float* s_heroPos(const void* c) {
  if (c != g_cm) std::abort();
  return &g_heroPos.x;
}
MSABI const void* s_cfg(const void* c) {
  if (c != g_cfgComp) std::abort();
  return &g_cfg;
}
MSABI const void* s_aimCls(const void* o) {
  if (o != g_aim) std::abort();
  return g_aimCls;
}
MSABI bool s_isA(const void* cls, const void* of) {
  if (cls != g_aimCls || of != g_clsFacing) std::abort();
  return g_a.aimIsA;
}
MSABI void s_aimDir(void* o, const float* d) {
  if (o != g_aim) std::abort();
  val(1, 1u), val(1, d[0]), val(1, d[1]), val(1, d[2]);
}
MSABI void s_aimVf80(void* o, float a, float b, float c) {
  if (o != g_aim) std::abort();
  val(1, 2u), val(1, a), val(1, b), val(1, c);
}
MSABI uint32_t* s_create(void* cm, uint32_t* out, uint32_t slot, const uint8_t* d) {
  if (cm != g_cm || slot != 0) std::abort();
  val(1, 3u);
  for (int i = 0; i < 0x38; i++) val(1, d[i]);
  val(1, *reinterpret_cast<const int32_t*>(d + 0x40));
  *out = g_a.createOk ? g_newHandle : 0;
  return out;
}

struct Calls final : SwingCamCalls {
  bool aimLive(uint32_t) override { return g_a.aimLive && g_a.aimIsA; }
  void aimUpdate(uint32_t, const Vec3& d, float a, float b, float c) override {
    val(0, 1u), val(0, d.x), val(0, d.y), val(0, d.z), val(0, 2u), val(0, a), val(0, b), val(0, c);
  }
  uint32_t aimCreate(const CameraSettleDesc& d) override {
    val(0, 3u);
    const uint8_t* b = reinterpret_cast<const uint8_t*>(&d);
    for (int i = 0; i < 0x38; i++) val(0, b[i]);
    val(0, d.mode);
    return g_a.createOk ? g_newHandle : 0;
  }
  void aimRelease(uint32_t) override { std::abort(); }
  void inputNow() override { std::abort(); }
  bool followActive() override { std::abort(); }
  bool resolves(uint32_t) override { std::abort(); }
};

Mat4 randMat(Rng& r) {
  Mat4 m;
  for (auto& row : m.r) row = {r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)};
  m.r[3] = {r.uni(-50, 50), r.uni(-5, 30), r.uni(-50, 50), 1.0f};
  return m;
}

}  // namespace

int main(int argc, char** argv) {
  const long cases = argc > 1 ? std::atol(argv[1]) : 1000000;
  _mm_setcsr(_mm_getcsr() | 0x8040);
  ts::Oracle& o = ts::Oracle::get();
  o.exe.patch_jump(0x28a8970, (const void*)&s_resolve);
  o.exe.patch_jump(0x29bd7b0, (const void*)&s_handle);
  o.exe.patch_jump(0x3533b60, (const void*)&s_plat);
  o.exe.patch_jump(0x378800, (const void*)&s_pos);
  o.exe.patch_jump(0x29ba760, (const void*)&s_heroPos);
  o.exe.patch_jump(0x107d1d0, (const void*)&s_cfg);
  o.exe.patch_jump(0x29ba530, (const void*)&s_isA);
  o.exe.patch_jump(0x9ad7c0, (const void*)&s_aimDir);
  o.exe.patch_jump(0x105fce0, (const void*)&s_create);
  g_clsFacing = o.exe.at(0xae74670);
  g_camVt[0x80 / 8] = (void*)&s_camMat;
  put(g_camObj, g_camVt);
  g_aimVt[0x48 / 8] = (void*)&s_aimCls;
  g_aimVt[0x80 / 8] = (void*)&s_aimVf80;
  put(g_aim, g_aimVt);
  put(g_camComp + 0x108, g_camObj);
  const auto update = o.fn<MSABI void (*)(void*, float, uint8_t)>(0xf798d0);
  Calls calls;

  long failed = 0, fresh = 0, timed = 0, created = 0, retarget = 0;
  for (long n = 0; n < cases; n++) {
    Rng r(n);
    g_a = {r.chance(90), r.chance(20), r.chance(50), r.chance(80), r.chance(80)};
    for (size_t i = 0; i < sizeof g_ctrl; i++) reinterpret_cast<uint8_t*>(&g_ctrl)[i] = uint8_t(r.next());
    FollowController& c = g_ctrl;
    for (auto& b : reinterpret_cast<uint8_t(&)[sizeof(CamBlockConfig)]>(g_cfg)) b = uint8_t(r.next());
    g_cfg.fov = r.pick(30, 90), g_cfg.height = r.pick(0, 2), g_cfg.side = r.pick(-1, 1), g_cfg.v3 = r.pick(-3, 3);
    for (int i = 0; i < 3; i++)
      g_cfg.off_level[i] = r.pick(-5, 5), g_cfg.off_neg[i] = r.pick(-5, 5), g_cfg.off_pos[i] = r.pick(-5, 5);
    const uint64_t blk = uint64_t(&c.mode_blocks[3]);
    std::memcpy(mod() + 0x20, &blk, 8);
    c.mb_fresh = r.chance(40) ? uint8_t(1 + r.next() % 255) : 0;
    c.mb_timed = r.chance(40) ? uint8_t(1 + r.next() % 255) : 0;
    c.mb_time = r.pick(0, 1), c.mb_dur = r.pick(-0.1f, 1), c.mb_sign = r.chance(50) ? 1.0f : -1.0f;
    c.mb_aim = uint32_t(r.next());
    g_newHandle = uint32_t(r.next());
    put(g_camComp + 0x100, g_a.platform ? g_plat : nullptr);
    g_camMat = randMat(r), g_platMat = randMat(r);
    g_heroPos = r.vec(30), g_targetPos = r.vec(30), g_entityPos = r.vec(30);
    if (r.chance(5)) g_entityPos = g_targetPos;
    if (r.chance(5)) g_heroPos = {g_camMat.r[3].x, g_heroPos.y, g_camMat.r[3].z};
    const float dt = r.pick(0, 0.05f);

    FollowController port = c;
    ModeBGame g;
    g.target = g_a.target;
    g.target_pos = g_targetPos, g.hero_pos = g_heroPos, g.entity_pos = g_entityPos;
    g.cam = g_camMat;
    if (g_a.platform) {
      g.cam.r[3].x += g_platMat.r[3].x, g.cam.r[3].z += g_platMat.r[3].z, g.cam.r[0].y += g_platMat.r[0].y;
    }
    g.cfg = &g_cfg;
    g.calls = &calls;
    for (auto& l : g_log) l.clear();
    update(mod(), dt, 1);
    {
      // the port's block pointer is its own buffer's
      const uint64_t pb = uint64_t(&port.mode_blocks[3]);
      std::memcpy(reinterpret_cast<uint8_t*>(&port) + 0xbf8 + 0x20, &pb, 8);
    }
    ModeB_Update(port, dt, true, g);
    std::memcpy(reinterpret_cast<uint8_t*>(&port) + 0xbf8 + 0x20, &blk, 8);
    const bool ok = !std::memcmp(reinterpret_cast<uint8_t*>(&port) + 0xbf8, mod(), 0x88) &&
                    !std::memcmp(&port.mode_blocks[3], &c.mode_blocks[3], sizeof(CamBlock)) && g_log[0] == g_log[1];
    fresh += g_a.target && port.mb_fresh == 0 && c.mb_fresh == 0;
    timed += port.mb_timed != 0;
    created += g_a.target && !(g_a.aimLive && g_a.aimIsA);
    retarget += g_a.target && g_a.aimLive && g_a.aimIsA;
    if (!ok && failed++ < 10) {
      std::printf("case %ld: target %d plat %d aim %d/%d\n", n, g_a.target, g_a.platform, g_a.aimLive, g_a.aimIsA);
      for (int i = 0; i < 0x88; i += 4)
        if (std::memcmp(reinterpret_cast<uint8_t*>(&port) + 0xbf8 + i, mod() + i, 4))
          std::printf("  module +%02x port %08x exe %08x\n", i, *reinterpret_cast<uint32_t*>(reinterpret_cast<uint8_t*>(&port) + 0xbf8 + i),
                      *reinterpret_cast<uint32_t*>(mod() + i));
      for (int i = 0; i < 13; i++)
        if (std::memcmp(&port.mode_blocks[3].v[i], &c.mode_blocks[3].v[i], 4))
          std::printf("  block v[%d] port %a exe %a\n", i, port.mode_blocks[3].v[i], c.mode_blocks[3].v[i]);
      if (g_log[0] != g_log[1]) {
        std::printf("  calls differ (%zu / %zu bytes)\n", g_log[0].size(), g_log[1].size());
        for (size_t q = 0; q < g_log[0].size() && q < g_log[1].size(); q += 4)
          if (std::memcmp(&g_log[0][q], &g_log[1][q], 4))
            std::printf("    +%zu port %08x exe %08x\n", q, *reinterpret_cast<uint32_t*>(&g_log[0][q]), *reinterpret_cast<uint32_t*>(&g_log[1][q]));
        std::printf("    entity %a %a %a target %a %a %a\n", g_entityPos.x, g_entityPos.y, g_entityPos.z, g_targetPos.x, g_targetPos.y, g_targetPos.z);
      }
    }
  }
  std::printf("camera_modeb_oracle: %ld cases, %ld failed; %ld timed, %ld aim created, %ld retargeted\n", cases, failed,
              timed, created, retarget);
  return failed ? 1 : 0;
}
