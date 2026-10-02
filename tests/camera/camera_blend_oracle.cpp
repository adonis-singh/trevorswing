// Oracle test of the camera system blend node update 0x2987f60 (port/camera/blend.cpp CameraBlend_Update) on
// random blend nodes: the node's camera object (vf 0x10) is null, the focus blend 0x2d40a60 and the node frees
// 0x2984f10 / 0x312b540 are no-ops. Compares the blend node (all but the focus block and the node links), the
// from node, the to node and whether the blend completed (the exe puts `to` in the system's layer slot or the
// parent's link). Needs the game files.
//
//   camera_blend_oracle [cases]
#include <immintrin.h>

#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "msm2/camera_blend.h"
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
  float f(float a, float b) {
    static const float k[] = {0.0f, -0.0f, 1.0f, 1e-20f, 1e30f, INFINITY, -INFINITY, NAN};
    return chance(2) ? k[next() % 8] : uni(a, b);
  }
};

MSABI void* s_object(void*) { return nullptr; }
MSABI void s_nop() {}

Mat4 Rotation(Rng& r, Vec3 pos) {
  Quat q{r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)};
  const float l = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
  q = l > 1e-3f ? Quat{q.x / l, q.y / l, q.z / l, q.w / l} : Quat{0, 0, 0, 1};
  Mat4 m = QuatToMat4(q);
  m.r[3] = {pos.x, pos.y, pos.z, 1.0f};
  return m;
}

Mat4 RandomMat(Rng& r) {
  Mat4 m = Rotation(r, {r.uni(-500, 500), r.uni(-50, 300), r.uni(-500, 500)});
  if (r.chance(3)) (&m.r[r.next() % 4].x)[r.next() % 4] = r.f(-2, 2);
  return m;
}

void RandomNode(Rng& r, CameraNode& n) {
  for (size_t i = 0; i < sizeof n; i++) reinterpret_cast<uint8_t*>(&n)[i] = uint8_t(r.next());
  n.m = RandomMat(r);
  n.pose = RandomMat(r);
  n.local = r.chance(80) ? Rotation(r, {r.uni(-3, 3), r.uni(-3, 3), r.uni(-3, 3)}) : RandomMat(r);
  for (float& v : n.lens) v = r.f(0, 2);
  n.vel = {r.f(-20, 20), r.f(-20, 20), r.f(-20, 20)};
  n.nearZ = r.f(0.05f, 0.2f);
  n.farZ = r.f(1000, 20000);
  n.fov = r.f(0.5f, 1.8f);
}

uint32_t bits(float f) {
  uint32_t u;
  std::memcpy(&u, &f, 4);
  return u;
}

bool same(const void* a, const void* b, size_t lo, size_t hi) {
  return !std::memcmp(static_cast<const uint8_t*>(a) + lo, static_cast<const uint8_t*>(b) + lo, hi - lo);
}

}  // namespace

int main(int argc, char** argv) {
  const long cases = argc > 1 ? std::atol(argv[1]) : 1000000;
  _mm_setcsr(_mm_getcsr() | 0x8040);
  ts::Oracle& o = ts::Oracle::get();
  o.exe.patch_jump(0x2d40a60, (const void*)&s_nop);
  o.exe.patch_jump(0x2984f10, (const void*)&s_nop);
  o.exe.patch_jump(0x312b540, (const void*)&s_nop);
  const auto update = o.fn<MSABI void (*)(void*, CameraNode*, void*, CameraNode*)>(0x2987f60);

  static void* vt[8];
  vt[2] = (void*)&s_object;
  alignas(16) static CameraNode n, from, to, parent;
  static void* layerNodes[4];
  alignas(16) static uint8_t system[0x60], layer[0x10];

  long failed = 0, done = 0, flipped = 0, local = 0, measured = 0;
  for (long c = 0; c < cases; c++) {
    Rng r(c);
    RandomNode(r, n);
    RandomNode(r, from);
    RandomNode(r, to);
    if (r.chance(15)) {
      const Mat3 turn = AxisAngleToMat({from.m.r[2].x, from.m.r[2].y, from.m.r[2].z}, r.uni(3.0f, 3.1416f));
      Mat4 t4{};
      for (int i = 0; i < 3; i++) t4.r[i] = {turn.r[i].x, turn.r[i].y, turn.r[i].z, 0.0f};
      t4.r[3] = {0, 0, 0, 1};
      to.m = Mul(t4, from.m);
      to.m.r[3] = {r.uni(-500, 500), r.uni(-50, 300), r.uni(-500, 500), 1.0f};
    }
    n.vtable = vt;
    n.kind = 2;
    n.from = &from;
    n.to = &to;
    n.dt = r.chance(15) ? (r.chance(50) ? 0.0f : r.uni(-0.01f, 1e-4f)) : r.f(0.001f, 0.05f);
    n.elapsed = r.f(0, 1);
    n.duration = r.chance(10) ? 0.0f : r.f(0.05f, 1.5f);
    n.type = r.chance(60) ? 1 : int(r.next() % 3);
    static const uint32_t kFlags[] = {1, 4, 0x20, 0x40, 0x80, 0x100, 0x2000, 0x8000, 0x10000};
    n.flags = 0;
    for (uint32_t f : kFlags)
      if (r.chance(35)) n.flags |= f;
    n.easeIn = r.chance(30) ? 0.2f : r.f(0, 5);
    n.easeOut = r.chance(30) ? 1.0f : r.f(0, 5);
    const bool hasParent = r.chance(30);
    if (hasParent) {
      RandomNode(r, parent);
      (r.chance(50) ? parent.from : parent.to) = &n;
    }
    layerNodes[0] = &n;
    std::memset(system, 0, sizeof system);
    void* arr = layerNodes;
    std::memcpy(system, &arr, 8);
    std::memset(layer, 0, sizeof layer);

    CameraNode pn = n, pf = from, pt = to;
    pn.from = &pf;
    pn.to = &pt;
    const bool portDone = CameraBlend_Update(pn);
    const uint32_t preFlags = n.flags;
    update(system, &n, layer, hasParent ? &parent : nullptr);

    const bool exeDone = hasParent ? parent.from == &to || parent.to == &to : layerNodes[0] == &to;
    const bool ok = same(&n, &pn, 0, offsetof(CameraNode, focus)) &&
                    same(&n, &pn, offsetof(CameraNode, elapsed), sizeof n) && same(&from, &pf, 0, sizeof from) &&
                    same(&to, &pt, 0, sizeof to) && exeDone == portDone;
    done += portDone;
    local += n.type == 1 && !(preFlags & 0x8000);
    measured += n.type == 1 && (preFlags & 0x8000) && !(pn.flags & 0x8000);
    flipped += AngleBetween({pf.m.r[1].x, pf.m.r[1].y, pf.m.r[1].z}, {pt.m.r[1].x, pt.m.r[1].y, pt.m.r[1].z}) >=
               3.04159284f;
    if (!ok && failed++ < 10) {
      std::printf("case %ld: type %d flags %x dt %08x el %08x du %08x done exe %d port %d\n", c, n.type, preFlags,
                  bits(pn.dt), bits(pn.elapsed), bits(pn.duration), exeDone, portDone);
      for (size_t i = 0; i < sizeof n; i += 4) {
        if (i >= offsetof(CameraNode, focus) && i < offsetof(CameraNode, elapsed)) continue;
        uint32_t a, b;
        std::memcpy(&a, reinterpret_cast<uint8_t*>(&n) + i, 4);
        std::memcpy(&b, reinterpret_cast<uint8_t*>(&pn) + i, 4);
        if (a != b) std::printf("  node +%zx exe %08x port %08x\n", i, a, b);
      }
      for (size_t i = 0; i < sizeof from; i += 4) {
        uint32_t a, b;
        std::memcpy(&a, reinterpret_cast<uint8_t*>(&from) + i, 4);
        std::memcpy(&b, reinterpret_cast<uint8_t*>(&pf) + i, 4);
        if (a != b) std::printf("  from +%zx exe %08x port %08x\n", i, a, b);
      }
    }
  }
  std::printf("%ld cases, %ld failed; %ld completed, %ld type 1 following, %ld type 1 measuring, %ld near-flip\n",
              cases, failed, done, local, measured, flipped);
  return failed ? 1 : 0;
}
