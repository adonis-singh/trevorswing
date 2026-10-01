// Oracle test of the StickWorldDirection helpers and the pad pipeline (XInput stick conversion, stick
// shaper): the original machine code (Spider-Man2.exe at 0x140000000,
// Wine's ucrtbase.dll at 0x180000000 for powf) and the port run on the same random inputs; outputs are
// compared bit for bit. Finite inputs only (the game feeds stick values, angles and unit vectors).
//
//   input_stick_oracle [count per function]
#include <asm/prctl.h>
#include <immintrin.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include <cmath>

#include "msm2/input.h"
#include "msm2/stick.h"
#include "pe.h"

using namespace msm2;
using namespace msm2::input;
using namespace msm2::stick;

#define MSABI __attribute__((ms_abi))

namespace {

const char* EXE = "/Games/MSM2/Spider-Man2.exe";
const char* UCRT = "/Games/prefixes/msm2/pfx/drive_c/windows/system32/ucrtbase.dll";

thread_local uint8_t t_thread_data[4096];
MSABI uint64_t stub_zero() { return 0; }
MSABI void stub_void() {}
MSABI void* stub_tlsget(uint32_t) { return t_thread_data; }

pe::Image g_exe, g_ucrt;
uint64_t RVA(uint64_t rva) { return g_exe.base + rva; }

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
    if (dll.rfind("api-ms-win-crt-", 0) == 0 || dll == "ucrtbase.dll") {
      auto it = g_ucrt.exports.find(n);
      return it == g_ucrt.exports.end() ? 0 : it->second;
    }
    return 0;
  });
  *(int*)RVA(0xaabb8b0) = 6;  // __isa_available (sincosf 0x5067a80 dispatch)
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
  uint32_t below(uint32_t n) { return uint32_t(next() % n); }
  template <class T, size_t N>
  T pick(const T (&v)[N]) { return v[below(N)]; }
  Vec3 unit() { return Norm({uni(-1, 1), uni(-1, 1), uni(-1, 1)}); }
  // Mostly unit vectors, sometimes axis-aligned or unnormalized.
  Vec3 vec() {
    switch (below(4)) {
      case 0: return {0.0f, below(2) ? 1.0f : -1.0f, 0.0f};
      case 1: return {uni(-2, 2), uni(-2, 2), uni(-2, 2)};
      default: return unit();
    }
  }
  // Rotation-like rows (forward, up-ish, side) with optional noise, or random rows.
  Mat3 basis() {
    if (below(5) == 0) return {{vec(), vec(), vec()}};
    Vec3 f = unit(), u = unit();
    Vec3 s = Norm({u.y * f.z - u.z * f.y, u.z * f.x - u.x * f.z, u.x * f.y - u.y * f.x});
    Vec3 up = {f.y * s.z - f.z * s.y, f.z * s.x - f.x * s.z, f.x * s.y - f.y * s.x};
    return {{s, up, f}};
  }
};

uint32_t B(float f) { return __builtin_bit_cast(uint32_t, f); }
bool same(float a, float b) { return B(a) == B(b); }
bool same(const Vec3& a, const Vec3& b) { return same(a.x, b.x) & same(a.y, b.y) & same(a.z, b.z); }
bool same(const Mat3& a, const Mat3& b) { return same(a.r[0], b.r[0]) & same(a.r[1], b.r[1]) & same(a.r[2], b.r[2]); }
std::string hx(float f) {
  char b[16];
  std::snprintf(b, sizeof b, "%08x", B(f));
  return b;
}
std::string hx(const Vec3& v) { return "(" + hx(v.x) + "," + hx(v.y) + "," + hx(v.z) + ")"; }
std::string hx(const Mat3& m) { return hx(m.r[0]) + hx(m.r[1]) + hx(m.r[2]); }

struct Count {
  const char* name;
  uint64_t n = 0, bad = 0;
  void check(bool ok, const std::string& what) {
    n++;
    if (ok) return;
    if (bad++ < 5) std::printf("  %s mismatch: %s\n", name, what.c_str());
  }
  int report() const {
    std::printf("%-22s %10llu inputs %8llu mismatches\n", name, (unsigned long long)n, (unsigned long long)bad);
    return bad ? 1 : 0;
  }
};

using F_deadzone = MSABI void (*)(float*, float*, float, float, float);
using F_snap = MSABI float (*)(float, float, uint32_t, float);
using F_dir = MSABI Vec3* (*)(Vec3*, const Mat3*, const Vec3*, float);
using F_ortho = MSABI Mat3* (*)(Mat3*, const Mat3*);
using F_basis = MSABI Mat3* (*)(Mat3*, const void*, uint8_t, const Vec3*);
using F_xpad = MSABI bool (*)(void*, int32_t, int16_t, int16_t);
using F_shape = MSABI void (*)(int32_t, float*, float*, int32_t);

}  // namespace

int main(int argc, char** argv) {
  uint64_t N = argc > 1 ? std::strtoull(argv[1], nullptr, 0) : 2000000;
  load_images();
  thread_setup();
  int rc = 0;
  Rng rng(1);
  uint8_t* radialFlag = (uint8_t*)RVA(0xbb50cf9);
  const float dzs[] = {0.0f, 0.02f, 0.08f, 0.12f, 0.14f, 0.16f};

  {
    auto f = (F_deadzone)RVA(0x348ad30);
    Count c{"DeadZone 0x348ad30"};
    for (uint64_t i = 0; i < N; i++) {
      const float edge[] = {0.0f, -0.0f, 0.99f, -0.99f, 1.0f, -1.0f, 0.01f, 0.12f, 0.98999995f};
      float x = rng.below(8) ? rng.uni(-1.2f, 1.2f) : rng.pick(edge);
      float y = rng.below(8) ? rng.uni(-1.2f, 1.2f) : rng.pick(edge);
      float inner = rng.below(2) ? 0.01f : rng.uni(0, 0.3f);
      float outer = rng.below(4) ? 0.99f : rng.uni(0, 1.0f);
      float dz = rng.below(2) ? rng.pick(dzs) : rng.uni(0, 1.0f);
      if (rng.below(8) == 0) {  // |outer - dead zone| <= 1e-4: the 0 / 0.5 / 1 step branch
        dz = outer + rng.uni(-1e-4f, 1e-4f);
        if (rng.below(2)) x = rng.below(2) ? dz : -dz;
        if (rng.below(2)) y = rng.below(2) ? dz : -dz;
      }
      bool radial = rng.below(2);
      *radialFlag = radial;
      float ox = x, oy = y, px = x, py = y;
      f(&ox, &oy, inner, outer, dz);
      DeadZone(&px, &py, inner, outer, dz, radial);
      c.check(same(ox, px) && same(oy, py), hx(x) + " " + hx(y) + " in " + hx(inner) + " out " + hx(outer) +
                                                 " dz " + hx(dz) + " r " + std::to_string(radial) + ": " + hx(ox) +
                                                 " " + hx(oy) + " vs " + hx(px) + " " + hx(py));
    }
    rc |= c.report();
  }
  {
    auto f = (F_snap)RVA(0x3489b70);
    Count c{"SnapAngle 0x3489b70"};
    for (uint64_t i = 0; i < N; i++) {
      float a = rng.below(4) ? rng.uni(-3.5f, 3.5f) : rng.uni(-100, 100);
      float p = rng.below(2) ? 1.05f : rng.uni(0.1f, 4.0f);
      uint32_t n = rng.below(2) ? 4 : 1 + rng.below(12);
      float off = rng.below(2) ? 0.0f : rng.uni(-4, 4);
      float o = f(a, p, n, off), q = SnapAngle(a, p, n, off);
      c.check(same(o, q), hx(a) + " " + hx(p) + " " + std::to_string(n) + " " + hx(off) + ": " + hx(o) + " vs " + hx(q));
    }
    rc |= c.report();
  }
  {
    auto f = (F_dir)RVA(0x348b030);
    Count c{"StickDirection 0x348b030"};
    for (uint64_t i = 0; i < N; i++) {
      Mat3 b = rng.basis();
      Vec3 up = rng.vec();
      float a = rng.below(4) ? rng.uni(-3.5f, 3.5f) : rng.uni(-50, 50);
      Vec3 o;
      f(&o, &b, &up, a);
      Vec3 q = StickDirection(b, up, a);
      c.check(same(o, q), hx(b) + " up " + hx(up) + " a " + hx(a) + ": " + hx(o) + " vs " + hx(q));
    }
    rc |= c.report();
  }
  {
    auto f = (F_ortho)RVA(0xdec1d0);
    Count c{"Orthonormalize 0xdec1d0"};
    for (uint64_t i = 0; i < N; i++) {
      Mat3 m = rng.basis();
      if (rng.below(2))
        for (auto& r : m.r) r = {r.x + rng.uni(-0.1f, 0.1f), r.y + rng.uni(-0.1f, 0.1f), r.z + rng.uni(-0.1f, 0.1f)};
      Mat3 o;
      f(&o, &m);
      Mat3 q = Orthonormalize(m);
      c.check(same(o, q), hx(m) + ": " + hx(o) + " vs " + hx(q));
    }
    rc |= c.report();
  }
  {
    // 0x144d500 reads the camera through 0x144d370; a zeroed actor has no camera component, so 0x144d370
    // returns the rows of the actor transform [actor] divided by its scale (+0x70, set to 1).
    auto f = (F_basis)RVA(0x144d500);
    Count c{"CameraBasis 0x144d500"};
    alignas(16) uint8_t actor[0x100] = {};
    alignas(16) float xf[32] = {};
    float* xfp = xf;
    std::memcpy(actor, &xfp, 8);
    xf[28] = xf[29] = xf[30] = 1.0f;
    for (uint64_t i = 0; i < N; i++) {
      Mat3 cam = rng.basis();
      Vec3 up = rng.vec();
      if (rng.below(4) == 0) {  // camera looking along +-up (|fwd . up| near or above 0.98)
        float s = rng.below(2) ? 1.0f : -1.0f;
        cam.r[2] = Norm({up.x * s + rng.uni(-0.3f, 0.3f), up.y * s + rng.uni(-0.3f, 0.3f), up.z * s + rng.uni(-0.3f, 0.3f)});
      }
      bool realign = rng.below(2);
      for (int r = 0; r < 3; r++) {
        xf[r * 4 + 0] = cam.r[r].x;
        xf[r * 4 + 1] = cam.r[r].y;
        xf[r * 4 + 2] = cam.r[r].z;
      }
      Mat3 o;
      f(&o, actor, realign, &up);
      Mat3 q = CameraBasis(cam, up, realign);
      c.check(same(o, q), hx(cam) + " up " + hx(up) + " r " + std::to_string(realign) + ": " + hx(o) + " vs " + hx(q));
    }
    rc |= c.report();
  }
  {
    auto f = (F_xpad)RVA(0x3221970);
    Count c{"XInputStick 0x3221970"};
    alignas(16) uint8_t dev[0x200] = {};
    const int16_t edge[] = {0, 1, -1, 32767, -32768, -32767, 7849, -7849, 7850, 8689, 8690, 5550, 5551, 6144};
    for (uint64_t i = 0; i < N; i++) {
      Stick s = rng.below(2) ? Stick::Left : Stick::Right;
      int16_t x = rng.below(4) ? int16_t(rng.next()) : rng.pick(edge);
      int16_t y = rng.below(4) ? int16_t(rng.next()) : rng.pick(edge);
      if (rng.below(4) == 0) {  // near the dead zone circle
        float a = rng.uni(-3.2f, 3.2f), r = rng.uni(7000, 9500);
        x = int16_t(r * std::cos(a));
        y = int16_t(r * std::sin(a));
      }
      bool dz = rng.below(4), rescale = rng.below(4);
      int32_t radius = rng.below(2) ? (s == Stick::Left ? 7849 : 8689) : int32_t(rng.below(40000));
      int side = s == Stick::Left ? 0 : 1;
      dev[0xda + side] = dz;
      dev[0xde + side] = rescale;
      std::memcpy(dev + 0xe4 + 4 * side, &radius, 4);
      bool o = f(dev, s == Stick::Left ? 2 : 3, x, y);
      float ox, oy;
      std::memcpy(&ox, dev + 0xc0 + 8 * side, 4);
      std::memcpy(&oy, dev + 0xc4 + 8 * side, 4);
      float px, py;
      bool p = XInputStick(s, x, y, dz, rescale, radius, &px, &py);
      c.check(o == p && same(ox, px) && same(oy, py),
              std::to_string(side) + " " + std::to_string(x) + " " + std::to_string(y) + " dz " + std::to_string(dz) +
                  " rs " + std::to_string(rescale) + " r " + std::to_string(radius) + ": " + hx(ox) + " " + hx(oy) +
                  " vs " + hx(px) + " " + hx(py));
    }
    rc |= c.report();
  }
  {
    auto f = (F_xpad)RVA(0x3221970);
    Count c{"XInputTrigger 0x3221970"};
    alignas(16) uint8_t dev[0x200] = {};
    for (uint64_t i = 0; i < N; i++) {
      int side = int(rng.below(2));
      int16_t raw = rng.below(8) ? int16_t(rng.below(256)) : int16_t(rng.next());
      bool dz = rng.below(4), rescale = rng.below(4);
      int32_t thr = rng.below(2) ? 30 : int32_t(rng.below(300)) - 20;
      dev[0xd8 + side] = dz;
      dev[0xdc + side] = rescale;
      std::memcpy(dev + 0xe0, &thr, 4);
      bool o = f(dev, side, raw, 0);
      float ov;
      std::memcpy(&ov, dev + 0xb8 + 4 * side, 4);
      float pv;
      bool p = XInputTrigger(raw, dz, rescale, thr, &pv);
      c.check(o == p && same(ov, pv), std::to_string(side) + " " + std::to_string(raw) + " dz " + std::to_string(dz) +
                                          " rs " + std::to_string(rescale) + " t " + std::to_string(thr) + ": " +
                                          hx(ov) + " vs " + hx(pv));
    }
    rc |= c.report();
  }
  {
    // 0x2a25780(player, &x, &y, side) reads the side's mode byte and x/y from player 0's settings
    // ([0x14bb50cf0] + 0x10, side block at +0x2f0 + side*0x28, x/y at +0x1c/+0x20). The mode byte only
    // selects between getters that return the same constants, so it is random here.
    auto f = (F_shape)RVA(0x2a25780);
    Count c{"ShapeStick 0x2a25780"};
    alignas(16) static uint8_t settings[0x10 + 0x398];
    uint8_t* sp = settings;
    std::memcpy((void*)RVA(0xbb50cf0), &sp, 8);
    *(int32_t*)(settings + 0xc) = 1;
    const float edge[] = {0.0f, -0.0f, 0.99f, -0.99f, 1.0f, -1.0f, 0.98999995f, 1e-4f, -1e-4f, 7e-5f, 0.5f};
    for (uint64_t i = 0; i < N; i++) {
      float x = rng.below(6) ? rng.uni(-1.2f, 1.2f) : rng.pick(edge);
      float y = rng.below(6) ? rng.uni(-1.2f, 1.2f) : rng.pick(edge);
      if (rng.below(8) == 0) {
        x = rng.uni(-2e-4f, 2e-4f);
        y = rng.uni(-2e-4f, 2e-4f);
      }
      int side = int(rng.below(4));
      uint8_t* blk = settings + 0x10 + 0x2f0 + side * 0x28;
      blk[0x24] = uint8_t(rng.next());
      std::memcpy(blk + 0x1c, &x, 4);
      std::memcpy(blk + 0x20, &y, 4);
      float ox = 7.0f, oy = 7.0f;
      f(0, &ox, &oy, side);
      float px = x, py = y;
      ShapeStick(&px, &py);
      c.check(same(ox, px) && same(oy, py),
              hx(x) + " " + hx(y) + ": " + hx(ox) + " " + hx(oy) + " vs " + hx(px) + " " + hx(py));
    }
    rc |= c.report();
  }
  return rc;
}
