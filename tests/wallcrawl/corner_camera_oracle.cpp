// Oracle test of port/wallcrawl/corner_camera.cpp: the original Corner camera callback 0x13e0010 -> 0x13e0020 from
// Spider-Man2.exe (Mat4_Mul, Normalize, SlerpDir real) against the port, on random drivers and Corner shared
// states, one to three calls per case. Patched: 0x119f3f0 (shared state), 0x105e840, 0x13dc6a0, 0x13dfdd0,
// 0x28cc750, 0x28cc330, 0x35139d0, 0x3533ae0, and the camera calls 0xf7df50, 0x1061090, 0xf7de20, 0x1060da0
// (logged with their arguments); the manager's vf 0x78 and vf 0xb0 are a fake vtable. Compares the driver, the
// manager bytes, the call log and the target matrix 0x13dfdd0 gets. Needs the game files.
// Usage: wallcrawl_corner_camera_oracle [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/wallcrawl_corner_camera.h"
#include "oracle.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::wallcrawl;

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
  float ext() {
    static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 1e-20f, 1e-40f, 1e30f, -1e30f, INFINITY, -INFINITY, NAN};
    return k[next() % 11];
  }
  float f(float a, float b) { return chance(3) ? ext() : uni(a, b); }
  Vec3 unit() {
    Vec3 v{uni(-1, 1), uni(-1, 1), uni(-1, 1)};
    const float l = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
    return l > 1e-3f ? Vec3{v.x / l, v.y / l, v.z / l} : Vec3{0, 1, 0};
  }
};

struct Call {
  int kind;  // 1 RoofMode, 2 CameraAt, 3 PivotUp, 4 Recenter
  Vec3 v;
};

struct Ctx {
  const void* camVt[0x40] = {};
  alignas(16) uint8_t drv[sizeof(CornerLocal)] = {}, cache[0x300] = {}, cm[0x400] = {}, shared[sizeof(CornerShared)] = {};
  alignas(16) uint8_t actor[0x10] = {}, graph[0x10] = {}, mover[0x10] = {}, rider[0x10] = {}, event[0x140] = {};
  bool current = false, volumeHit = false, riderMoves = false;
  Vec3 up0{}, volumeUp{}, riderShift{};
  float basis[9] = {}, stick = 0, time = 0, len = 0;
  std::vector<Call> calls;
  std::vector<Mat4> volumeTargets;
} c;

void need(bool ok) {
  if (!ok) std::abort();
}
template <class T> T& at(uint8_t* b, size_t o) { return *reinterpret_cast<T*>(b + o); }

Vec3 RiderDir(const Vec3& p, const Vec3& d) {
  if (!c.riderMoves) return d;
  return {d.x + c.riderShift.x * p.y, d.y + c.riderShift.y, d.z - c.riderShift.z * p.x};
}

MSABI void* s_shared(void* drv) {
  need(drv == c.drv);
  return c.shared;
}
MSABI bool s_current(void* cm) {
  need(cm == c.cm);
  return c.current;
}
MSABI Vec3* s_cameraUp(Vec3* out, void* actor) {
  need(actor == c.actor);
  *out = c.up0;
  return out;
}
MSABI void s_volumeUp(void* drv, const Mat4* target, Vec3* up) {
  need(drv == c.drv && up->x == 0.0f && up->y == 1.0f && up->z == 0.0f);
  c.volumeTargets.push_back(*target);
  if (c.volumeHit) *up = c.volumeUp;
}
MSABI float* s_basis3(void* cm, float* out) {
  need(cm == c.cm);
  std::memcpy(out, c.basis, sizeof c.basis);
  return out;
}
MSABI float s_stick(void* cm, float dz) {
  need(cm == c.cm && dz == 0.0f);
  return c.stick;
}
MSABI float s_time(void* graph, int layer) {
  need(graph == c.graph && layer == 0);
  return c.time;
}
MSABI float s_len(void* graph, int layer) {
  need(graph == c.graph && layer == 0);
  return c.len;
}
MSABI void* s_rider(void* mover) {
  need(mover == c.mover);
  return c.rider;
}
MSABI Vec3* s_riderDir(void* rider, Vec3* out, const Vec3* p, const Vec3* d) {
  need(rider == c.rider);
  *out = RiderDir(*p, *d);
  return out;
}
MSABI void s_forceMode(void* ctrl, int mode, int slot) {
  need(ctrl == c.cm + 0x3a8 && mode == 1 && slot == 1);
  c.calls.push_back({1, {}});
}
MSABI void s_at(void* cm, uint64_t slot, const float* p, uint32_t flags) {
  need(cm == c.cm && uint32_t(slot) == 0 && flags == 0);
  c.calls.push_back({2, {p[0], p[1], p[2]}});
}
MSABI void s_pivotUp(void* ctrl, const float* up, uint8_t b) {
  need(ctrl == c.cm + 0x3a8 && b == 0);
  c.calls.push_back({3, {up[0], up[1], up[2]}});
}
MSABI void s_recenter(void* cm, const float* d, uint8_t b) {
  need(cm == c.cm && b == 1);
  c.calls.push_back({4, {d[0], d[1], d[2]}});
}

struct World final : CornerCameraWorld {
  uint8_t cm[sizeof c.cm];
  std::vector<Call> calls;
  std::vector<Mat4> volumeTargets;
  World() { std::memcpy(cm, c.cm, sizeof cm); }
  bool CameraCurrent() override { return c.current; }
  Vec3 CameraUp() override { return c.up0; }
  void VolumeUp(const Mat4& target, Vec3* up) override {
    volumeTargets.push_back(target);
    if (c.volumeHit) *up = c.volumeUp;
  }
  Vec3 CameraForward() override { return {c.basis[6], c.basis[7], c.basis[8]}; }
  float CameraStick() override { return c.stick; }
  float AnimTime() override { return c.time; }
  float AnimLength() override { return c.len; }
  Vec3 RiderDir(const Vec3& p, const Vec3& d) override { return ::RiderDir(p, d); }
  void InsideMode() override {
    at<float>(cm, 0xcc) = 0.05f;
    at<int32_t>(cm, 0x80) = 3;
    at<int32_t>(cm, 0x84) = 2;
  }
  void RoofMode() override { calls.push_back({1, {}}); }
  void CameraAt(const Vec3& p) override { calls.push_back({2, p}); }
  void PivotUp(const Vec3& up) override { calls.push_back({3, up}); }
  void Recenter(const Vec3& d) override { calls.push_back({4, d}); }
};

// A rotation with a random up; with `wall` its up is sideways (the hero on a wall).
Mat4 RandomPose(Rng& r, bool wall, const Vec3& near) {
  Vec3 u = r.unit();
  if (wall) u = {u.x, u.y * 0.2f, u.z};
  const float l = std::sqrt(u.x * u.x + u.y * u.y + u.z * u.z);
  u = {u.x / l, u.y / l, u.z / l};
  Vec3 f = r.unit();
  const float k = f.x * u.x + f.y * u.y + f.z * u.z;
  f = {f.x - u.x * k, f.y - u.y * k, f.z - u.z * k};
  const float lf = std::sqrt(f.x * f.x + f.y * f.y + f.z * f.z);
  f = lf > 1e-3f ? Vec3{f.x / lf, f.y / lf, f.z / lf} : Vec3{1, 0, 0};
  const Vec3 x{u.y * f.z - u.z * f.y, u.z * f.x - u.x * f.z, u.x * f.y - u.y * f.x};
  Mat4 m{};
  m.r[0] = {x.x, x.y, x.z, 0};
  m.r[1] = {u.x, u.y, u.z, 0};
  m.r[2] = {f.x, f.y, f.z, 0};
  m.r[3] = {near.x + r.uni(-2, 2), near.y + r.uni(-2, 2), near.z + r.uni(-2, 2), 1};
  if (r.chance(3)) {
    float* w = &m.r[0].x;
    for (int i = 0; i < 16; i++)
      if (r.chance(20)) w[i] = r.ext();
  }
  return m;
}

void RandomCase(Rng& r) {
  CornerShared& s = at<CornerShared>(c.shared, 0);
  const Vec3 near{r.uni(-500, 500), r.uni(0, 200), r.uni(-500, 500)};
  s.base.ent = r.chance(40) ? Mat4{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}} : RandomPose(r, false, {});
  s.startLocal = RandomPose(r, r.chance(70), near);
  s.targetLocal = r.chance(30) ? RandomPose(r, false, near) : RandomPose(r, r.chance(50), near);
  s.end = r.chance(40) ? 1e30f : r.f(-0.1f, 2);
  s.roof = r.chance(70) ? 0 : uint8_t(r.next() | 1);

  CornerLocal& d = at<CornerLocal>(c.drv, 0);
  d.flags = uint8_t(r.next());
  if (r.chance(60)) d.flags &= ~2;
  d.camUp = r.unit();
  d.camFwd = r.unit();
  for (size_t k = 0x80; k < 0x100; k += 4) at<float>(c.cm, k) = r.uni(-5, 5);
  at<float>(c.cm, 0xcc) = r.uni(0, 1);

  const Mat4 S = Mul(s.startLocal, s.base.ent);
  c.up0 = r.chance(40) ? Vec3{0, 1, 0} : r.chance(60) ? Vec3{S.r[1].x, S.r[1].y, S.r[1].z} : r.unit();
  c.volumeHit = r.chance(20);
  c.volumeUp = r.unit();
  c.current = r.chance(70);
  c.riderMoves = r.chance(20);
  c.riderShift = {r.uni(-0.1f, 0.1f), r.uni(-0.1f, 0.1f), r.uni(-0.1f, 0.1f)};
  const Vec3 f = r.unit();
  for (int i = 0; i < 9; i++) c.basis[i] = r.uni(-1, 1);
  c.basis[6] = f.x, c.basis[7] = f.y, c.basis[8] = f.z;
}

void RandomFrame(Rng& r) {
  c.stick = r.chance(50) ? 0.0f : r.f(0, 1);
  c.len = r.chance(10) ? r.f(-1e-4f, 1e-4f) : r.f(0, 2);
  c.time = r.chance(10) ? 0.0f : r.f(-0.2f, 2.2f);
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 1 ? std::atoi(argv[1]) : 1000000;
  ts::Checker k{"wallcrawl_corner_camera_oracle"};
  Rng r(1);

  o.exe.patch_jump(0x119f3f0, (const void*)&s_shared);
  o.exe.patch_jump(0x105e840, (const void*)&s_current);
  o.exe.patch_jump(0x13dc6a0, (const void*)&s_cameraUp);
  o.exe.patch_jump(0x13dfdd0, (const void*)&s_volumeUp);
  o.exe.patch_jump(0x28cc750, (const void*)&s_time);
  o.exe.patch_jump(0x28cc330, (const void*)&s_len);
  o.exe.patch_jump(0x35139d0, (const void*)&s_rider);
  o.exe.patch_jump(0x3533ae0, (const void*)&s_riderDir);
  o.exe.patch_jump(0xf7df50, (const void*)&s_forceMode);
  o.exe.patch_jump(0x1061090, (const void*)&s_at);
  o.exe.patch_jump(0xf7de20, (const void*)&s_pivotUp);
  o.exe.patch_jump(0x1060da0, (const void*)&s_recenter);
  c.camVt[0x78 / 8] = (const void*)&s_basis3;
  c.camVt[0xb0 / 8] = (const void*)&s_stick;
  at<uint64_t>(c.cm, 0) = uint64_t(c.camVt);
  auto cb = o.fn<MSABI void (*)(void*, void*)>(0x13e0010);

  uint64_t nFirst = 0, nAt = 0, nRecenter = 0, nCalls = 0;
  for (int i = 0; i < n; ++i) {
    RandomCase(r);
    at<uint64_t>(c.drv, 0x10) = uint64_t(c.actor);
    at<uint64_t>(c.drv, 0x128) = uint64_t(c.cache);
    at<uint64_t>(c.cache, 0x108) = uint64_t(c.cm);
    at<uint64_t>(c.cache, 0x50) = uint64_t(c.graph);
    at<uint64_t>(c.cache, 0xf8) = uint64_t(c.mover);
    CornerLocal d;
    std::memcpy(&d, c.drv, sizeof d);
    const CornerShared& s = at<CornerShared>(c.shared, 0);
    const int frames = 1 + int(r.next() % 3);
    for (int j = 0; j < frames; ++j) {
      RandomFrame(r);
      at<float>(c.event, 0x138) = r.uni(0, 0.05f);
      World w;
      nFirst += !(d.flags & 2);
      c.calls.clear();
      c.volumeTargets.clear();
      cb(c.drv, c.event);
      CornerCamera(d, s, w);
      nCalls++;
      k.eq_bytes({reinterpret_cast<const uint8_t*>(&d), sizeof d}, {c.drv, sizeof c.drv}, "driver", i);
      k.eq_bytes({w.cm, sizeof w.cm}, {c.cm, sizeof c.cm}, "manager", i);
      k.eq_u32(uint32_t(c.volumeTargets.size()), uint32_t(w.volumeTargets.size()), "0x13dfdd0 calls", i);
      for (size_t q = 0; q < c.volumeTargets.size() && q < w.volumeTargets.size(); q++)
        k.eq_bytes({reinterpret_cast<const uint8_t*>(&w.volumeTargets[q]), sizeof(Mat4)},
                   {reinterpret_cast<const uint8_t*>(&c.volumeTargets[q]), sizeof(Mat4)}, "0x13dfdd0 target", i);
      k.eq_u32(uint32_t(c.calls.size()), uint32_t(w.calls.size()), "camera calls", i);
      for (size_t q = 0; q < c.calls.size() && q < w.calls.size(); q++) {
        k.eq_u32(uint32_t(w.calls[q].kind), uint32_t(c.calls[q].kind), "camera call kind", i);
        k.eq_bytes({reinterpret_cast<const uint8_t*>(&w.calls[q].v), 12},
                   {reinterpret_cast<const uint8_t*>(&c.calls[q].v), 12}, "camera call vector", i);
        nAt += c.calls[q].kind == 2;
        nRecenter += c.calls[q].kind == 4;
      }
    }
  }
  std::fprintf(stderr, "0x13e0020: %llu calls, %llu first, %llu CameraAt, %llu Recenter\n",
               (unsigned long long)nCalls, (unsigned long long)nFirst, (unsigned long long)nAt,
               (unsigned long long)nRecenter);
  return k.report();
}
