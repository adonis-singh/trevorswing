// Oracle test of the camera settle requests: the OverLedge OnEnter's 0x12f4be0 (port/state/air_crest.cpp
// OverLedgeCameraSettle) and the landing's HeroCameraManager 0x1062590 (port/state/landing.cpp LandCameraSettle):
// the originals from Spider-Man2.exe with the HeroCameraManager vf16 (vtable +0x80) answering a random matrix and
// 0x105fce0 patched to a stub that keeps its arguments, against the port, on random camera matrices (finite rows,
// forwards with zero horizontal part, and special values). Compares the slot, the camera manager pointer and the
// description (+0x00..+0x38 and the mode +0x40); the debug name +0x38 must point at 'HeroStateZipJumpStartLocal'
// (0x12f4be0) or the name 0x1062590 was given ('HeroStateFallLocal').
// Needs the game files.
// Usage: state_air_crest_camera_oracle <recordings> <test set> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "msm2/state_air_crest.h"
#include "msm2/state_landing.h"
#include "oracle.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::state;

#define MSABI __attribute__((ms_abi))

namespace {

struct Rng {
  uint64_t s;
  explicit Rng(uint64_t seed) : s(seed) { s = next(); }
  uint64_t next() {
    uint64_t z = (s += 0x9e3779b97f4a7c15ull);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
  }
  float uni(float a, float b) { return a + (b - a) * (float)((next() >> 40) * 0x1p-24); }
  bool chance(int pct) { return int(next() % 100) < pct; }
};

float ext(Rng& r) {
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 1e-20f, 1e-40f, 1e30f, -1e30f, INFINITY, -INFINITY, NAN};
  return k[r.next() % 11];
}

struct Ctx {
  const void* camVtable[0x40] = {};
  alignas(16) uint8_t drv[0x200] = {}, cache[0x200] = {}, cam[0x10] = {};
  Mat4 m{};
  alignas(16) uint8_t desc[0x48] = {};
  const void* cm = nullptr;
  uint64_t slot = 0;
  int requests = 0;
} c;

void need(bool ok) {
  if (!ok) std::abort();
}

MSABI Mat4* s_vf16(void* cam, Mat4* out) {
  need(cam == c.cam);
  *out = c.m;
  return out;
}
MSABI uint8_t s_request(const void* cm, uint32_t* handle, uint64_t slot, const void* desc) {
  c.cm = cm;
  c.slot = slot;
  std::memcpy(c.desc, desc, sizeof c.desc);
  c.requests++;
  *handle = 1;
  return 1;
}

// A camera matrix: orthonormal from random yaw / pitch / roll, or with forward straight up or down, or rows with
// special components.
Mat4 RandomCamera(Rng& r, int& kind) {
  Mat4 m{};
  const int pick = int(r.next() % 100);
  const float yaw = r.uni(-3.2f, 3.2f), pitch = r.uni(-1.6f, 1.6f), roll = r.uni(-0.5f, 0.5f);
  const float cy = std::cos(yaw), sy = std::sin(yaw), cp = std::cos(pitch), sp = std::sin(pitch);
  const float cr = std::cos(roll), sr = std::sin(roll);
  Vec3 f{sy * cp, sp, cy * cp};
  Vec3 rt{cy, 0.0f, -sy};
  Vec3 up{f.y * rt.z - f.z * rt.y, f.z * rt.x - f.x * rt.z, f.x * rt.y - f.y * rt.x};
  rt = {rt.x * cr + up.x * sr, rt.y * cr + up.y * sr, rt.z * cr + up.z * sr};
  kind = 0;
  if (pick < 10) {
    f = {r.chance(50) ? 0.0f : -0.0f, r.chance(50) ? 1.0f : -1.0f, r.chance(50) ? 0.0f : -0.0f};
    kind = 1;
  } else if (pick < 20) {
    f.x *= 1e-20f;
    f.z *= 1e-20f;
    kind = 2;
  }
  m.r[0] = {rt.x, rt.y, rt.z, 0.0f};
  m.r[1] = {up.x, up.y, up.z, 0.0f};
  m.r[2] = {f.x, f.y, f.z, 0.0f};
  m.r[3] = {r.uni(-1000, 1000), r.uni(-10, 300), r.uni(-1000, 1000), 1.0f};
  if (pick >= 20 && pick < 35) {
    float* w = &m.r[0].x;
    for (int i = 0; i < 12; i++)
      if (r.chance(25)) w[i] = ext(r);
    kind = 3;
  } else if (pick >= 35 && pick < 45) {
    float* w = &m.r[0].x;
    for (int i = 0; i < 12; i++) w[i] = r.uni(-3, 3);
    kind = 4;
  }
  return m;
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
  ts::Checker k{"state_air_crest_camera_oracle"};
  Rng r(1);

  o.exe.patch_jump(0x105fce0, (const void*)&s_request);
  c.camVtable[0x80 / 8] = (const void*)&s_vf16;
  const uint64_t vt = uint64_t(c.camVtable);
  std::memcpy(c.cam, &vt, 8);
  const uint64_t cache = uint64_t(c.cache), cam = uint64_t(c.cam);
  std::memcpy(c.drv + 0x128, &cache, 8);
  std::memcpy(c.cache + 0x108, &cam, 8);
  auto o_cam = o.fn<MSABI void (*)(void*)>(0x12f4be0);
  const char* name = &o.exe.ref<char>(0x5457a58);
  need(std::strcmp(name, "HeroStateZipJumpStartLocal") == 0);

  int kinds[5] = {};
  for (int i = 0; i < n; ++i) {
    int kind;
    c.m = RandomCamera(r, kind);
    kinds[kind]++;
    std::memset(c.desc, 0xcd, sizeof c.desc);
    const int before = c.requests;
    o_cam(c.drv);
    k.eq_u32(uint32_t(c.requests - before), 1, "0x105fce0 calls", i);
    k.eq_u32(uint32_t(c.cm == c.cam), 1, "0x105fce0 camera manager", i);
    k.eq_u32(uint32_t(c.slot), 0, "0x105fce0 slot", i);
    uint64_t gotName;
    std::memcpy(&gotName, c.desc + 0x38, 8);
    k.eq_u32(uint32_t(gotName == uint64_t(name)), 1, "desc debug name", i);
    const camera::CameraSettleDesc got = OverLedgeCameraSettle(c.m);
    const auto* g = reinterpret_cast<const uint8_t*>(&got);
    k.eq_bytes({g, 0x38}, {c.desc, 0x38}, "desc +0x00..+0x38", i);
    k.eq_bytes({g + 0x40, 4}, {c.desc + 0x40, 4}, "desc mode", i);
  }
  auto o_land = o.fn<MSABI void (*)(void*, const char*)>(0x1062590);
  const char* fallName = &o.exe.ref<char>(0x5455048);
  need(std::strcmp(fallName, "HeroStateFallLocal") == 0);
  for (int i = 0; i < n; ++i) {
    int kind;
    c.m = RandomCamera(r, kind);
    kinds[kind]++;
    std::memset(c.desc, 0xcd, sizeof c.desc);
    const int before = c.requests;
    o_land(c.cam, fallName);
    k.eq_u32(uint32_t(c.requests - before), 1, "0x1062590: 0x105fce0 calls", i);
    k.eq_u32(uint32_t(c.cm == c.cam), 1, "0x1062590: 0x105fce0 camera manager", i);
    k.eq_u32(uint32_t(c.slot), 0, "0x1062590: 0x105fce0 slot", i);
    uint64_t gotName;
    std::memcpy(&gotName, c.desc + 0x38, 8);
    k.eq_u32(uint32_t(gotName == uint64_t(fallName)), 1, "0x1062590: desc debug name", i);
    const camera::CameraSettleDesc got = LandCameraSettle(c.m);
    const auto* g = reinterpret_cast<const uint8_t*>(&got);
    k.eq_bytes({g, 0x38}, {c.desc, 0x38}, "0x1062590: desc +0x00..+0x38", i);
    k.eq_bytes({g + 0x40, 4}, {c.desc + 0x40, 4}, "0x1062590: desc mode", i);
  }
  std::fprintf(stderr, "0x12f4be0 and 0x1062590: %d orthonormal, %d forward straight up/down, %d tiny horizontal forward, %d special "
               "components, %d random rows\n", kinds[0], kinds[1], kinds[2], kinds[3], kinds[4]);
  return k.report();
}
