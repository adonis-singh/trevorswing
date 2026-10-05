// Oracle test: runs the original machine code (Spider-Man2.exe mapped at 0x140000000, Wine's builtin
// ucrtbase.dll from the msm2 prefix at 0x180000000) and the port on the same inputs and compares bits.
//
//   math_oracle [--full] [--threads N] [name ...]
// Without --full, exhaustive sweeps are sampled (every 61st input) and random sweeps are 1/16 size.
#include <asm/prctl.h>
#include <immintrin.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "msm2/math.h"
#include "pe.h"
#include "sincosf_tables.h"
#include "site.h"

using namespace msm2;

#define MSABI __attribute__((ms_abi))

namespace {

const char* EXE = "/Games/MSM2/Spider-Man2.exe";
const char* UCRT = "/Games/prefixes/msm2/pfx/drive_c/windows/system32/ucrtbase.dll";

// ---- stubs for the few Win32 imports Wine's math error path touches (errno via thread data) ------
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
  // Turn Wine debug channels off (struct __wine_debug_channel { unsigned char flags; char name[15]; },
  // flags start as 0xff) so math_error does not format TRACE output.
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
  // __isa_available, set by the CRT startup we do not run. The game computes 6 (AVX-512) on this machine;
  // the only dispatcher tested here (0x5067a60) checks >= 2.
  *(int*)RVA(0xaabb8b0) = 6;
}

// Per-thread setup: game MXCSR (FTZ|DAZ) and a fake TEB in GS (Wine code reads gs:[0x30] = TEB self
// pointer for GetLastError/SetLastError inlines).
alignas(16) thread_local uint8_t t_teb[0x2000];
void thread_setup() {
  _mm_setcsr(_mm_getcsr() | 0x8040);
  uint64_t self = (uint64_t)t_teb;
  std::memcpy(t_teb + 0x30, &self, 8);
  if (syscall(SYS_arch_prctl, ARCH_SET_GS, self) != 0) {
    std::perror("arch_prctl");
    std::abort();
  }
}

// ---- random inputs --------------------------------------------------------------------------------
struct Rng {
  uint64_t s;
  explicit Rng(uint64_t seed) : s(seed * 0x9e3779b97f4a7c15ull + 0x632be59bd9b4e019ull) {}
  uint64_t next() {
    uint64_t z = (s += 0x9e3779b97f4a7c15ull);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
  }
  uint32_t u32() { return (uint32_t)next(); }
  float uni(float a, float b) { return a + (b - a) * (float)((next() >> 40) * 0x1p-24); }
  float bits() { return __builtin_bit_cast(float, u32()); }
  float special() {
    static const uint32_t sp[] = {0x00000000, 0x80000000, 0x3f800000, 0xbf800000, 0x7f800000, 0xff800000,
                                  0x7fc00000, 0xffc00000, 0x00000001, 0x807fffff, 0x7f7fffff, 0xff7fffff,
                                  0x00800000, 0x38d1b717, 0xb8d1b717, 0x3f000000, 0x40490fdb, 0xc0490fdb,
                                  0x3fc90fdb, 0xbfc90fdb, 0x40c90fdb, 0x26901d7d, 0x3f7fffff, 0x3f800001,
                                  // NaNs with distinct sign, payload and quiet bit
                                  0x7f800001, 0xff812345, 0x7fd00abc, 0xffe55555};
    return __builtin_bit_cast(float, sp[next() % (sizeof sp / 4)]);
  }
  // Mixture: realistic ranges, raw bit patterns, special values.
  float f() {
    switch (next() % 8) {
      case 0: return bits();
      case 1: return special();
      case 2: return uni(-1.0f, 1.0f);
      case 3: return uni(-10.0f, 10.0f);
      case 4: return uni(-1000.0f, 1000.0f);
      case 5: return uni(-1e-3f, 1e-3f);
      case 6: return uni(-100.0f, 100.0f);
      default: return (float)(int)(next() % 21) - 10.0f;  // exact small integers, ties
    }
  }
  Vec3 v() {
    Vec3 r;
    switch (next() % 6) {
      case 0: r = {f(), f(), f()}; break;
      case 1: {  // unit vector
        r = {uni(-1, 1), uni(-1, 1), uni(-1, 1)};
        float l = std::sqrt(r.x * r.x + r.y * r.y + r.z * r.z);
        if (l > 0) r = {r.x / l, r.y / l, r.z / l};
        break;
      }
      case 2: r = {uni(-50, 50), uni(-50, 50), uni(-50, 50)}; break;
      case 3: r = {uni(-50, 50), 0.0f, uni(-50, 50)}; break;
      case 4: r = {special(), special(), special()}; break;
      default: r = {uni(-2, 2), f(), uni(-2, 2)}; break;
    }
    return r;
  }
  Quat q() {
    switch (next() % 4) {
      case 0: return {f(), f(), f(), f()};
      case 1: return {special(), special(), special(), special()};
      default: {  // unit quaternion
        Quat r = {uni(-1, 1), uni(-1, 1), uni(-1, 1), uni(-1, 1)};
        float l = std::sqrt(r.x * r.x + r.y * r.y + r.z * r.z + r.w * r.w);
        if (l > 0) r = {r.x / l, r.y / l, r.z / l, r.w / l};
        return r;
      }
    }
  }
  // Mostly rotation matrices, sometimes arbitrary rows.
  Mat3 m3() {
    if (next() % 4 == 0) return {{v(), v(), v()}};
    return QuatToMat(q());
  }
  Mat4 m4() {
    Mat4 m;
    if (next() % 4 == 0) {
      float* p = &m.r[0].x;
      for (int i = 0; i < 16; ++i) p[i] = f();
      return m;
    }
    Mat3 r = m3();
    Vec3 t = v();
    for (int i = 0; i < 3; ++i) m.r[i] = {r.r[i].x, r.r[i].y, r.r[i].z, 0.0f};
    m.r[3] = {t.x, t.y, t.z, 1.0f};
    return m;
  }
};

uint32_t B(float f) { return __builtin_bit_cast(uint32_t, f); }
uint64_t B(double f) { return __builtin_bit_cast(uint64_t, f); }
// Bit-exact, NaN sign and payload included. Mismatches where both results are NaN are also tallied in
// t_nan_payload so the report shows how many of the mismatches are NaN-only.
thread_local uint64_t t_nan_payload = 0;
bool same(float a, float b) {
  if (B(a) == B(b)) return true;
  if (a != a && b != b) ++t_nan_payload;
  return false;
}
bool same(double a, double b) {
  if (B(a) == B(b)) return true;
  if (a != a && b != b) ++t_nan_payload;
  return false;
}
bool same(const Vec3& a, const Vec3& b) { return same(a.x, b.x) & same(a.y, b.y) & same(a.z, b.z); }
bool same(const Quat& a, const Quat& b) { return same(a.x, b.x) & same(a.y, b.y) & same(a.z, b.z) & same(a.w, b.w); }
bool same(const Mat3& a, const Mat3& b) { return same(a.r[0], b.r[0]) & same(a.r[1], b.r[1]) & same(a.r[2], b.r[2]); }
bool same(const Mat4& a, const Mat4& b) {
  float x[16], y[16];
  std::memcpy(x, &a, sizeof x);
  std::memcpy(y, &b, sizeof y);
  bool ok = true;
  for (int i = 0; i < 16; ++i) ok &= same(x[i], y[i]);
  return ok;
}

std::string hx(float f) {
  char b[64];
  snprintf(b, sizeof b, "%08x(%.9g)", B(f), f);
  return b;
}
std::string hx(double f) {
  char b[64];
  snprintf(b, sizeof b, "%016llx(%.17g)", (unsigned long long)B(f), f);
  return b;
}
std::string hx(const Vec3& v) { return "(" + hx(v.x) + "," + hx(v.y) + "," + hx(v.z) + ")"; }
std::string hx(const Quat& v) { return "(" + hx(v.x) + "," + hx(v.y) + "," + hx(v.z) + "," + hx(v.w) + ")"; }
std::string hx(const Mat3& m) { return hx(m.r[0]) + hx(m.r[1]) + hx(m.r[2]); }
std::string hx(const Mat4& m) {
  std::string s;
  for (int i = 0; i < 4; ++i) s += hx(Quat{m.r[i].x, m.r[i].y, m.r[i].z, m.r[i].w});
  return s;
}

// ---- parallel sweep driver ------------------------------------------------------------------------
int g_threads = (int)std::thread::hardware_concurrency();
bool g_full = false;
int g_failed_tests = 0;

// body(i, rng, report) checks input i; report(msg) records a mismatch.
void sweep(const char* name, uint64_t n, const std::function<void(uint64_t, Rng&, std::function<void(std::string)>&)>& body,
           uint64_t stride = 1) {
  std::atomic<uint64_t> fails{0}, tested{0}, nanp{0};
  std::mutex mu;
  std::vector<std::string> ex;
  std::vector<std::thread> th;
  uint64_t per = (n + g_threads - 1) / g_threads;
  for (int t = 0; t < g_threads; ++t) {
    th.emplace_back([&, t] {
      thread_setup();
      Rng rng(0x1234 + t * 7919ull);
      uint64_t lo = per * t, hi = std::min(n, lo + per), local_f = 0, local_n = 0;
      std::function<void(std::string)> report = [&](std::string m) {
        ++local_f;
        std::lock_guard<std::mutex> g(mu);
        if (ex.size() < 8) ex.push_back(m);
      };
      for (uint64_t i = lo; i < hi; i += stride) {
        body(i, rng, report);
        ++local_n;
      }
      fails += local_f;
      tested += local_n;
      nanp += t_nan_payload;
      t_nan_payload = 0;
    });
  }
  for (auto& x : th) x.join();
  std::printf("%-22s inputs %12llu  mismatches %llu  (NaN-only components %llu)\n", name,
              (unsigned long long)tested.load(), (unsigned long long)fails.load(), (unsigned long long)nanp.load());
  for (auto& e : ex) std::printf("    %s\n", e.c_str());
  std::fflush(stdout);
  if (fails) ++g_failed_tests;
}

// Exhaustive over all 2^32 float bit patterns (sampled without --full).
void sweep_f32(const char* name, const std::function<void(float, std::function<void(std::string)>&)>& body) {
  sweep(name, 1ull << 32, [&](uint64_t i, Rng&, std::function<void(std::string)>& rep) {
    body(__builtin_bit_cast(float, (uint32_t)i), rep);
  }, g_full ? 1 : 61);
}

uint64_t rnd(uint64_t full) { return g_full ? full : full / 16; }

// ---- original function pointer types --------------------------------------------------------------
using F_f = MSABI float (*)(float);
using F_ff = MSABI float (*)(float, float);
using F_fff = MSABI float (*)(float, float, float);
using F_ffff = MSABI float (*)(float, float, float, float);
using D_d = MSABI double (*)(double);
using D_dd = MSABI double (*)(double, double);
using F_v = MSABI float (*)(const Vec3*);
using F_vv = MSABI float (*)(const Vec3*, const Vec3*);
using I_v = MSABI int (*)(const Vec3*);
using V_v = MSABI void* (*)(Vec3*, const Vec3*);
using V_vvff = MSABI void* (*)(Vec3*, const Vec3*, const Vec3*, float, float);
using V_vvf = MSABI void* (*)(Vec3*, const Vec3*, const Vec3*, float);
using V_fff = MSABI void* (*)(Vec3*, float, float, float);
using Spring = MSABI float (*)(float, float, float*, float, float, float, float);
using ApproachL = MSABI float (*)(float*, float, float, float, float);
using RotTo = MSABI void* (*)(Vec3*, const Vec3*, const Vec3*, float*, float, float, float, float);
using AxAng = MSABI void* (*)(Quat*, const Vec3*, float);
using Rot = MSABI void* (*)(Vec3*, const Vec3*, const Quat*);
using Q2M = MSABI void* (*)(Mat3*, const Quat*);
using Basis = MSABI void* (*)(Mat3*, const Vec3*, const Vec3*);
using SC = MSABI void (*)(float*, float*, float);
using BasisPos = MSABI void* (*)(Mat4*, const Vec3*, const Vec3*, const Vec3*);
using AA2M = MSABI void* (*)(Mat3*, const Vec3*, float);
using Q2M4 = MSABI void* (*)(Mat4*, const Quat*);
using M2Q = MSABI void* (*)(Quat*, const Vec3*, const Vec3*, const Vec3*);
using QSlerp = MSABI void* (*)(Quat*, const Quat*, const Quat*, float);
using MSlerp = MSABI void* (*)(Mat3*, const Mat3*, const Mat3*, float);
using QNorm = MSABI void* (*)(Quat*, const Quat*);
using QFromTo = MSABI void* (*)(Quat*, const Vec3*, const Vec3*);
using Q2AA = MSABI void (*)(const Quat*, Vec3*, float*);
using M4Mul = MSABI void* (*)(const Mat4*, Mat4*, const Mat4*);
using M4Un = MSABI void* (*)(Mat4*, const Mat4*);
using M3Un = MSABI void* (*)(Mat3*, const Mat3*);
using YawEnc = MSABI void* (*)(uint8_t*, const Vec3*);
using YawDec = MSABI void* (*)(Vec3*, const uint8_t*);
using UvCtor = MSABI void* (*)(void*);
using UvPack = MSABI void (*)(const void*, uint16_t*, const Vec3*);
using UvUnpack = MSABI void (*)(const void*, Vec3*, const uint16_t*);

// Calls fn with all four lanes of xmm0 set (ms_abi: 32-byte shadow space, 16-byte aligned rsp) and
// returns xmm0. Skips the SysV red zone first.
__m128 call_xmm0(uint64_t f, __m128 in) {
  __m128 out;
  asm volatile(
      "sub $128, %%rsp\n\t"
      "mov %%rsp, %%rbx\n\t"
      "and $-16, %%rsp\n\t"
      "sub $32, %%rsp\n\t"
      "movaps %1, %%xmm0\n\t"
      "call *%2\n\t"
      "mov %%rbx, %%rsp\n\t"
      "add $128, %%rsp\n\t"
      "movaps %%xmm0, %0\n\t"
      : "=x"(out)
      : "x"(in), "r"(f)
      : "rax", "rbx", "rcx", "rdx", "r8", "r9", "r10", "r11", "xmm0", "xmm1", "xmm2", "xmm3", "xmm4", "xmm5",
        "memory", "cc");
  return out;
}

template <class T>
T fn(uint64_t rva) {
  return (T)RVA(rva);
}
template <class T>
T crt(const char* name) {
  return (T)g_ucrt.export_va(name);
}

constexpr uint32_t ABS_MASK = 0x7fffffff, SIGN_MASK = 0x80000000;
void fill(site::Ctx& c, int reg, uint32_t bits) {
  for (float& l : c.xmm[reg]) l = FloatFromBits(bits);
}

// ---- tests ----------------------------------------------------------------------------------------
struct Test {
  const char* name;
  std::function<void()> run;
};

std::vector<Test> tests() {
  std::vector<Test> t;
  // engine trig, exhaustive
  t.push_back({"Sin", [] {
    auto o = fn<F_f>(0x3127090);
    sweep_f32("Sin", [&](float x, auto& rep) {
      float a = o(x), b = Sin(x);
      if (!same(a, b)) rep("x=" + hx(x) + " orig " + hx(a) + " port " + hx(b));
    });
  }});
  t.push_back({"Cos", [] {
    auto o = fn<F_f>(0x3126af0);
    sweep_f32("Cos", [&](float x, auto& rep) {
      float a = o(x), b = Cos(x);
      if (!same(a, b)) rep("x=" + hx(x) + " orig " + hx(a) + " port " + hx(b));
    });
  }});
  t.push_back({"SinCos", [] {
    auto o = fn<SC>(0x3126ed0);
    sweep_f32("SinCos", [&](float x, auto& rep) {
      float s0, c0, s1, c1;
      o(&s0, &c0, x);
      SinCos(&s1, &c1, x);
      if (!same(s0, s1) || !same(c0, c1))
        rep("x=" + hx(x) + " orig " + hx(s0) + "," + hx(c0) + " port " + hx(s1) + "," + hx(c1));
    });
  }});
  // 0x5067a80 over every float with |x| + pi/2 <= 10000 (the ported range); caller lane 1 = 0 or small.
  t.push_back({"SinCosF", [] {
    sweep_f32("SinCosF", [&](float x, auto& rep) {
      float lane1 = (B(x) & 3) == 0 ? 0.0f : (float)(int)(B(x) % 20001) - 10000.0f;
      __m128 o = call_xmm0(RVA(0x5067a80), _mm_setr_ps(x, lane1, 0.0f, 0.0f));
      float s0 = _mm_cvtss_f32(o), c0 = _mm_cvtss_f32(_mm_shuffle_ps(o, o, 1)), s1, c1;
      SinCosF(&s1, &c1, x);
      if (!same(s0, s1) || !same(c0, c1))
        rep("x=" + hx(x) + " orig " + hx(s0) + "," + hx(c0) + " port " + hx(s1) + "," + hx(c1));
    });
  }});
  // Same with a caller lane 1 of 1e6, which sends the original down its large-argument path.
  t.push_back({"SinCosF_lane1_1e6", [] {
    sweep("SinCosF_lane1_1e6", rnd(1ull << 28), [&](uint64_t, Rng& r, auto& rep) {
      float x = r.next() % 2 ? r.uni(-7, 7) : r.uni(-9998, 9998);
      __m128 o = call_xmm0(RVA(0x5067a80), _mm_setr_ps(x, 1e6f, 0.0f, 0.0f));
      float s0 = _mm_cvtss_f32(o), c0 = _mm_cvtss_f32(_mm_shuffle_ps(o, o, 1)), s1, c1;
      SinCosF(&s1, &c1, x);
      if (!same(s0, s1) || !same(c0, c1))
        rep("x=" + hx(x) + " orig " + hx(s0) + "," + hx(c0) + " port " + hx(s1) + "," + hx(c1));
    });
  }});
  // Large-argument path: arguments around the 10000 switch, huge and special values, arbitrary other
  // lanes (their own path choice must not change lanes 0 and 1).
  t.push_back({"SinCosF_large", [] {
    sweep("SinCosF_large", rnd(1ull << 28), [&](uint64_t, Rng& r, auto& rep) {
      float x;
      switch (r.next() % 4) {
        case 0: x = r.uni(9990.0f, 10010.0f); break;
        case 1: x = r.uni(1e4f, 1e6f); break;
        case 2: x = FloatFromBits((r.u32() & 0x7fffffu) | (uint32_t)(140 + r.next() % 115) << 23); break;
        default: x = r.next() % 2 ? r.special() : r.bits(); break;
      }
      if (r.next() % 2) x = float(FlipSign(x));
      __m128 o = call_xmm0(RVA(0x5067a80), _mm_setr_ps(x, r.f(), 0.0f, 0.0f));
      float s0 = _mm_cvtss_f32(o), c0 = _mm_cvtss_f32(_mm_shuffle_ps(o, o, 1)), s1, c1;
      SinCosF(&s1, &c1, x);
      if (!same(s0, s1) || !same(c0, c1))
        rep("x=" + hx(x) + " orig " + hx(s0) + "," + hx(c0) + " port " + hx(s1) + "," + hx(c1));
    });
  }});
  // Generated tables vs the binary's 0xc95e300 (reduction words) and 0xc95ef00 (sin/cos entries).
  t.push_back({"SinCosF_tables", [] {
    sweep("SinCosF_tables", 256, [&](uint64_t e, Rng&, auto& rep) {
      uint32_t w[3];
      std::memcpy(w, (const void*)RVA(0xc95e300 + 12 * e), sizeof w);
      for (int k = 0; k < 3; ++k)
        if (w[k] != detail::sincosf_red_word((uint32_t)e, k))
          rep("red e=" + std::to_string(e) + " k=" + std::to_string(k));
      float t[4];
      std::memcpy(t, (const void*)RVA(0xc95ef00 + 16 * e), sizeof t);
      const detail::SinCosEntry& E = detail::sincosf_entry((uint32_t)e);
      float p[4] = {E.cos_rest, E.sin_hi, E.sin_lo, E.cos_int};
      for (int k = 0; k < 4; ++k)
        if (B(t[k]) != B(p[k]))
          rep("entry j=" + std::to_string(e) + " k=" + std::to_string(k) + " orig " + hx(t[k]) + " port " + hx(p[k]));
    }, 1);
  }});
  t.push_back({"Acos", [] {
    auto o = fn<F_f>(0x3126590);
    sweep_f32("Acos", [&](float x, auto& rep) {
      float a = o(x), b = Acos(x);
      if (!same(a, b)) rep("x=" + hx(x) + " orig " + hx(a) + " port " + hx(b));
    });
  }});
  t.push_back({"Atan2", [] {
    auto o = fn<F_ff>(0x3126910);
    sweep("Atan2", rnd(1ull << 30), [&](uint64_t, Rng& r, auto& rep) {
      float y = r.f(), x = r.f();
      if (r.next() % 4 == 0) x = r.bits();
      float a = o(y, x), b = Atan2(y, x);
      if (!same(a, b)) rep("y=" + hx(y) + " x=" + hx(x) + " orig " + hx(a) + " port " + hx(b));
    });
  }});
  // CRT, exhaustive for 1-arg float
  t.push_back({"crt_expf", [] {
    auto o = crt<F_f>("expf");
    sweep_f32("crt_expf", [&](float x, auto& rep) {
      float a = o(x), b = crt_expf(x);
      if (!same(a, b)) rep("x=" + hx(x) + " orig " + hx(a) + " port " + hx(b));
    });
  }});
  t.push_back({"crt_cosf", [] {
    auto o = crt<F_f>("cosf");
    sweep_f32("crt_cosf", [&](float x, auto& rep) {
      float a = o(x), b = crt_cosf(x);
      if (!same(a, b)) rep("x=" + hx(x) + " orig " + hx(a) + " port " + hx(b));
    });
  }});
  t.push_back({"crt_sinf", [] {
    auto o = crt<F_f>("sinf");
    sweep_f32("crt_sinf", [&](float x, auto& rep) {
      float a = o(x), b = crt_sinf(x);
      if (!same(a, b)) rep("x=" + hx(x) + " orig " + hx(a) + " port " + hx(b));
    });
  }});
  t.push_back({"crt_tanf", [] {
    auto o = crt<F_f>("tanf");
    sweep_f32("crt_tanf", [&](float x, auto& rep) {
      float a = o(x), b = crt_tanf(x);
      if (!same(a, b)) rep("x=" + hx(x) + " orig " + hx(a) + " port " + hx(b));
    });
  }});
  t.push_back({"crt_tanhf", [] {
    auto o = crt<F_f>("tanhf");
    sweep_f32("crt_tanhf", [&](float x, auto& rep) {
      float a = o(x), b = crt_tanhf(x);
      if (!same(a, b)) rep("x=" + hx(x) + " orig " + hx(a) + " port " + hx(b));
    });
  }});
  t.push_back({"crt_sinhf", [] {
    auto o = crt<F_f>("sinhf");
    sweep_f32("crt_sinhf", [&](float x, auto& rep) {
      float a = o(x), b = crt_sinhf(x);
      if (!same(a, b)) rep("x=" + hx(x) + " orig " + hx(a) + " port " + hx(b));
    });
  }});
  t.push_back({"crt_coshf", [] {
    auto o = crt<F_f>("coshf");
    sweep_f32("crt_coshf", [&](float x, auto& rep) {
      float a = o(x), b = crt_coshf(x);
      if (!same(a, b)) rep("x=" + hx(x) + " orig " + hx(a) + " port " + hx(b));
    });
  }});
  t.push_back({"crt_logf", [] {
    auto o = crt<F_f>("logf");
    sweep_f32("crt_logf", [&](float x, auto& rep) {
      float a = o(x), b = crt_logf(x);
      if (!same(a, b)) rep("x=" + hx(x) + " orig " + hx(a) + " port " + hx(b));
    });
  }});
  t.push_back({"crt_atanf", [] {
    auto o = crt<F_f>("atanf");
    sweep_f32("crt_atanf", [&](float x, auto& rep) {
      float a = o(x), b = crt_atanf(x);
      if (!same(a, b)) rep("x=" + hx(x) + " orig " + hx(a) + " port " + hx(b));
    });
  }});
  t.push_back({"crt_powf", [] {
    auto o = crt<F_ff>("powf");
    sweep("crt_powf", rnd(1ull << 31), [&](uint64_t, Rng& r, auto& rep) {
      float x, y;
      switch (r.next() % 4) {
        case 0: x = r.bits(); y = r.bits(); break;
        case 1: x = r.uni(0, 2); y = r.uni(-10, 10); break;
        case 2: x = r.f(); y = (float)(int)(r.next() % 41) - 20.0f; break;
        default: x = r.f(); y = r.f(); break;
      }
      float a = o(x, y), b = crt_powf(x, y);
      if (!same(a, b)) rep("x=" + hx(x) + " y=" + hx(y) + " orig " + hx(a) + " port " + hx(b));
    });
  }});
  t.push_back({"crt_exp", [] {
    auto o = crt<D_d>("exp");
    sweep("crt_exp", rnd(1ull << 30), [&](uint64_t, Rng& r, auto& rep) {
      double x;
      switch (r.next() % 3) {
        case 0: x = __builtin_bit_cast(double, r.next()); break;
        case 1: x = (double)r.f(); break;
        default: x = (double)r.f() * 0.033333333; break;
      }
      double a = o(x), b = crt_exp(x);
      if (!same(a, b)) rep("x=" + hx(x) + " orig " + hx(a) + " port " + hx(b));
    });
  }});
  t.push_back({"crt_pow", [] {
    auto o = crt<D_dd>("pow");
    sweep("crt_pow", rnd(1ull << 30), [&](uint64_t, Rng& r, auto& rep) {
      double x, y;
      switch (r.next() % 3) {
        case 0: x = __builtin_bit_cast(double, r.next()); y = __builtin_bit_cast(double, r.next()); break;
        case 1: x = (double)r.uni(0, 1.2f); y = (double)r.uni(0, 0.1f); break;
        default: x = (double)r.f(); y = (double)r.f(); break;
      }
      double a = o(x, y), b = crt_pow(x, y);
      if (!same(a, b)) rep("x=" + hx(x) + " y=" + hx(y) + " orig " + hx(a) + " port " + hx(b));
    });
  }});
  // vector helpers
  t.push_back({"Len", [] {
    auto o = fn<F_v>(0x4c1700);
    sweep("Len", rnd(1ull << 28), [&](uint64_t, Rng& r, auto& rep) {
      Vec3 v = r.v();
      float a = o(&v), b = Len(v);
      if (!same(a, b)) rep("v=" + hx(v) + " orig " + hx(a) + " port " + hx(b));
    });
  }});
  t.push_back({"Dist", [] {
    auto o = fn<F_vv>(0x42a120);
    sweep("Dist", rnd(1ull << 28), [&](uint64_t, Rng& r, auto& rep) {
      Vec3 u = r.v(), v = r.v();
      float a = o(&u, &v), b = Dist(u, v);
      if (!same(a, b)) rep("u=" + hx(u) + " v=" + hx(v) + " orig " + hx(a) + " port " + hx(b));
    });
  }});
  t.push_back({"Norm", [] {
    auto o = fn<V_v>(0x38a3d0);
    sweep("Norm", rnd(1ull << 28), [&](uint64_t, Rng& r, auto& rep) {
      Vec3 v = r.v(), a;
      o(&a, &v);
      Vec3 b = Norm(v);
      if (!same(a, b)) rep("v=" + hx(v) + " orig " + hx(a) + " port " + hx(b));
    });
  }});
  t.push_back({"NegElev", [] {
    auto o = fn<F_v>(0x4c15d0);
    sweep("NegElev", rnd(1ull << 28), [&](uint64_t, Rng& r, auto& rep) {
      Vec3 v = r.v();
      float a = o(&v), b = NegElev(v);
      if (!same(a, b)) rep("v=" + hx(v) + " orig " + hx(a) + " port " + hx(b));
    });
  }});
  t.push_back({"AngleBetween", [] {
    auto o = fn<F_vv>(0x31272c0);
    sweep("AngleBetween", rnd(1ull << 28), [&](uint64_t, Rng& r, auto& rep) {
      Vec3 u = r.v(), v = r.v();
      float a = o(&u, &v), b = AngleBetween(u, v);
      if (!same(a, b)) rep("u=" + hx(u) + " v=" + hx(v) + " orig " + hx(a) + " port " + hx(b));
    });
  }});
  t.push_back({"AngleBetweenXZ", [] {
    auto o = fn<F_vv>(0x3127540);
    sweep("AngleBetweenXZ", rnd(1ull << 28), [&](uint64_t, Rng& r, auto& rep) {
      Vec3 u = r.v(), v = r.v();
      if (r.next() % 8 == 0) u.x = u.z = r.uni(-1e-8f, 1e-8f);
      float a = o(&u, &v), b = AngleBetweenXZ(u, v);
      if (!same(a, b)) rep("u=" + hx(u) + " v=" + hx(v) + " orig " + hx(a) + " port " + hx(b));
    });
  }});
  t.push_back({"SmallestAxis", [] {
    auto o = fn<I_v>(0x3128bc0);
    sweep("SmallestAxis", rnd(1ull << 28), [&](uint64_t, Rng& r, auto& rep) {
      Vec3 v = r.v();
      if (r.next() % 4 == 0) v.y = v.x;
      int a = o(&v), b = SmallestAxis(v);
      if (a != b) rep("v=" + hx(v) + " orig " + std::to_string(a) + " port " + std::to_string(b));
    });
  }});
  t.push_back({"Ramp", [] {
    auto o = fn<F_fff>(0x424bc0);
    sweep("Ramp", rnd(1ull << 30), [&](uint64_t, Rng& r, auto& rep) {
      float x = r.f(), a0 = r.f(), b0 = r.f();
      if (r.next() % 4 == 0) b0 = a0 + r.uni(-2e-4f, 2e-4f);
      if (r.next() % 8 == 0) x = a0;
      float a = o(x, a0, b0), b = Ramp(x, a0, b0);
      if (!same(a, b)) rep("x=" + hx(x) + " a=" + hx(a0) + " b=" + hx(b0) + " orig " + hx(a) + " port " + hx(b));
    });
  }});
  // Easing: t mostly in [0,1] around 0.5, shapes mostly in [-1,6] with exact integer boundaries.
  auto ease_t = [](Rng& r) {
    switch (r.next() % 4) {
      case 0: return r.f();
      case 1: return 0.5f + r.uni(-1e-6f, 1e-6f);
      default: return r.uni(-0.1f, 1.1f);
    }
  };
  auto ease_s = [](Rng& r) {
    switch (r.next() % 4) {
      case 0: return r.f();
      case 1: return (float)(int)(r.next() % 7) + (r.next() % 2 ? 0.0f : r.uni(-1e-6f, 1e-6f));
      default: return r.uni(-1.0f, 6.0f);
    }
  };
  t.push_back({"EaseOut", [=] {
    auto o = fn<F_ff>(0x3114cf0);
    sweep("EaseOut", rnd(1ull << 30), [&](uint64_t, Rng& r, auto& rep) {
      float x = ease_t(r), s = ease_s(r);
      float a = o(x, s), b = EaseOut(x, s);
      if (!same(a, b)) rep("t=" + hx(x) + " s=" + hx(s) + " orig " + hx(a) + " port " + hx(b));
    });
  }});
  t.push_back({"EaseInOut", [=] {
    auto o = fn<F_ff>(0x3114710);
    sweep("EaseInOut", rnd(1ull << 30), [&](uint64_t, Rng& r, auto& rep) {
      float x = ease_t(r), s = ease_s(r);
      float a = o(x, s), b = EaseInOut(x, s);
      if (!same(a, b)) rep("t=" + hx(x) + " s=" + hx(s) + " orig " + hx(a) + " port " + hx(b));
    });
  }});
  t.push_back({"Ease", [=] {
    auto o = fn<F_fff>(0x3114970);
    sweep("Ease", rnd(1ull << 30), [&](uint64_t, Rng& r, auto& rep) {
      float x = ease_t(r), a0 = ease_s(r), b0 = r.next() % 8 == 0 ? a0 : ease_s(r);
      float a = o(x, a0, b0), b = Ease(x, a0, b0);
      if (!same(a, b)) rep("t=" + hx(x) + " a=" + hx(a0) + " b=" + hx(b0) + " orig " + hx(a) + " port " + hx(b));
    });
  }});
  t.push_back({"ProfileStep", [] {
    using Prof = MSABI float (*)(float, float, float*, float, float, float, float, float, float*);
    auto o = fn<Prof>(0x31126d0);
    sweep("ProfileStep", rnd(1ull << 28), [&](uint64_t, Rng& r, auto& rep) {
      auto pick = [&](float lo, float hi) { return r.next() % 8 == 0 ? r.f() : r.uni(lo, hi); };
      float x0 = pick(-10, 10), x1 = r.next() % 8 == 0 ? x0 + r.uni(-1e-4f, 1e-4f) : pick(-10, 10);
      float v = r.next() % 8 == 0 ? r.uni(-1e-4f, 1e-4f) : pick(-8, 8);
      float acc = pick(0, 20), dec = pick(0, 20), vmax = pick(0, 10), dt = pick(0, 0.2f);
      float ve = r.next() % 4 == 0 ? 0.0f : pick(-8, 8);
      bool wantT = r.next() % 4 != 0;
      float va = v, vb = v, Ta = -1, Tb = -1;
      float a = o(x0, x1, &va, acc, dec, vmax, dt, ve, wantT ? &Ta : nullptr);
      float b = ProfileStep(x0, x1, &vb, acc, dec, vmax, dt, ve, wantT ? &Tb : nullptr);
      if (!same(a, b) || !same(va, vb) || !same(Ta, Tb))
        rep("x0=" + hx(x0) + " x1=" + hx(x1) + " v=" + hx(v) + " acc=" + hx(acc) + " dec=" + hx(dec) +
            " vmax=" + hx(vmax) + " dt=" + hx(dt) + " ve=" + hx(ve) + " orig " + hx(a) + "/" + hx(va) + "/" +
            hx(Ta) + " port " + hx(b) + "/" + hx(vb) + "/" + hx(Tb));
    });
  }});
  t.push_back({"AngleProfileStep", [] {
    using Prof = MSABI float (*)(float, float, float*, float, float, float, float, float, float*);
    auto o = fn<Prof>(0x3112b60);
    sweep("AngleProfileStep", rnd(1ull << 28), [&](uint64_t, Rng& r, auto& rep) {
      auto pick = [&](float lo, float hi) { return r.next() % 8 == 0 ? r.f() : r.uni(lo, hi); };
      float x0 = pick(-20, 20), x1 = r.next() % 8 == 0 ? x0 + r.uni(-1e-4f, 1e-4f) : pick(-20, 20);
      float v = r.next() % 8 == 0 ? r.uni(-1e-4f, 1e-4f) : pick(-8, 8);
      float acc = pick(0, 20), dec = pick(0, 20), vmax = pick(0, 10), dt = pick(0, 0.2f);
      float ve = r.next() % 4 == 0 ? 0.0f : pick(-8, 8);
      bool wantT = r.next() % 4 != 0;
      float va = v, vb = v, Ta = -1, Tb = -1;
      float a = o(x0, x1, &va, acc, dec, vmax, dt, ve, wantT ? &Ta : nullptr);
      float b = AngleProfileStep(x0, x1, &vb, acc, dec, vmax, dt, ve, wantT ? &Tb : nullptr);
      if (!same(a, b) || !same(va, vb) || !same(Ta, Tb))
        rep("x0=" + hx(x0) + " x1=" + hx(x1) + " v=" + hx(v) + " acc=" + hx(acc) + " dec=" + hx(dec) +
            " vmax=" + hx(vmax) + " dt=" + hx(dt) + " ve=" + hx(ve) + " orig " + hx(a) + "/" + hx(va) + "/" +
            hx(Ta) + " port " + hx(b) + "/" + hx(vb) + "/" + hx(Tb));
    });
  }});
  t.push_back({"MoveTowards", [] {
    auto o = fn<F_ffff>(0x3113c10);
    sweep("MoveTowards", rnd(1ull << 30), [&](uint64_t, Rng& r, auto& rep) {
      float a0 = r.f(), b0 = r.f(), rt = r.f(), dt = r.next() % 2 ? r.uni(0, 0.05f) : r.f();
      float a = o(a0, b0, rt, dt), b = MoveTowards(a0, b0, rt, dt);
      if (!same(a, b))
        rep("a=" + hx(a0) + " b=" + hx(b0) + " r=" + hx(rt) + " dt=" + hx(dt) + " orig " + hx(a) + " port " + hx(b));
    });
  }});
  t.push_back({"ApproachLinear", [] {
    auto o = fn<ApproachL>(0x3112d20);
    sweep("ApproachLinear", rnd(1ull << 30), [&](uint64_t, Rng& r, auto& rep) {
      auto pick = [&](float lo, float hi) { return r.next() % 8 == 0 ? r.f() : r.uni(lo, hi); };
      float x = pick(0, 60), tgt = r.next() % 8 == 0 ? x + r.uni(-2e-4f, 2e-4f) : pick(0, 60);
      float up = pick(0, 60), down = pick(0, 60), dt = r.next() % 2 ? r.uni(0, 0.05f) : pick(0, 1);
      float va = x, vb = x;
      float a = o(&va, up, down, tgt, dt), b = ApproachLinear(&vb, up, down, tgt, dt);
      if (!same(a, b) || !same(va, vb))
        rep("x=" + hx(x) + " up=" + hx(up) + " down=" + hx(down) + " tgt=" + hx(tgt) + " dt=" + hx(dt) + " orig " +
            hx(a) + "/" + hx(va) + " port " + hx(b) + "/" + hx(vb));
    });
  }});
  t.push_back({"MoveTowardsV", [] {
    auto o = fn<V_vvff>(0x3113f10);
    sweep("MoveTowardsV", rnd(1ull << 28), [&](uint64_t, Rng& r, auto& rep) {
      Vec3 a0 = r.v(), b0 = r.next() % 8 ? r.v() : a0, a;
      float rt = r.f(), dt = r.next() % 2 ? r.uni(0, 0.05f) : r.f();
      o(&a, &a0, &b0, rt, dt);
      Vec3 b = MoveTowardsV(a0, b0, rt, dt);
      if (!same(a, b))
        rep("a=" + hx(a0) + " b=" + hx(b0) + " r=" + hx(rt) + " dt=" + hx(dt) + " orig " + hx(a) + " port " + hx(b));
    });
  }});
  t.push_back({"ExpDecay", [] {
    auto o = fn<F_ffff>(0x3113120);
    sweep("ExpDecay", rnd(1ull << 28), [&](uint64_t, Rng& r, auto& rep) {
      float c0 = r.f(), t0 = r.f(), c = r.next() % 2 ? r.uni(-30, 0) : r.f(), dt = r.next() % 2 ? r.uni(0, 0.05f) : r.f();
      float a = o(c0, t0, c, dt), b = ExpDecay(c0, t0, c, dt);
      if (!same(a, b))
        rep("cur=" + hx(c0) + " tgt=" + hx(t0) + " c=" + hx(c) + " dt=" + hx(dt) + " orig " + hx(a) + " port " + hx(b));
    });
  }});
  t.push_back({"SpringStep", [] {
    auto o = fn<Spring>(0x3113210);
    sweep("SpringStep", rnd(1ull << 27), [&](uint64_t, Rng& r, auto& rep) {
      bool real = r.next() % 4 != 0;
      float cur = r.f(), tgt = r.next() % 8 ? r.f() : cur, vel = r.next() % 8 ? r.f() : 0.0f;
      float c1 = real ? r.uni(-20, 0) : r.f(), c2 = real ? r.uni(-20, 0) : r.f();
      float mr = r.next() % 3 ? r.uni(0, 20) : r.f(), dt = real ? r.uni(0, 0.05f) : r.f();
      float va = vel, vb = vel;
      float a = o(cur, tgt, &va, c1, c2, mr, dt), b = SpringStep(cur, tgt, &vb, c1, c2, mr, dt);
      if (!same(a, b) || !same(va, vb))
        rep("cur=" + hx(cur) + " tgt=" + hx(tgt) + " vel=" + hx(vel) + " c1=" + hx(c1) + " c2=" + hx(c2) +
            " mr=" + hx(mr) + " dt=" + hx(dt) + " orig " + hx(a) + "/" + hx(va) + " port " + hx(b) + "/" + hx(vb));
    });
  }});
  t.push_back({"AngleSpringStep", [] {
    auto o = fn<Spring>(0x3113380);
    sweep("AngleSpringStep", rnd(1ull << 27), [&](uint64_t, Rng& r, auto& rep) {
      bool real = r.next() % 4 != 0;
      float cur = real ? r.uni(-20, 20) : r.f(), tgt = r.next() % 8 ? (real ? r.uni(-20, 20) : r.f()) : cur;
      float vel = r.next() % 8 ? r.f() : 0.0f;
      float c1 = real ? r.uni(-20, 0) : r.f(), c2 = real ? r.uni(-20, 0) : r.f();
      float mr = r.next() % 3 ? r.uni(0, 20) : r.f(), dt = real ? r.uni(0, 0.05f) : r.f();
      float va = vel, vb = vel;
      float a = o(cur, tgt, &va, c1, c2, mr, dt), b = AngleSpringStep(cur, tgt, &vb, c1, c2, mr, dt);
      if (!same(a, b) || !same(va, vb))
        rep("cur=" + hx(cur) + " tgt=" + hx(tgt) + " vel=" + hx(vel) + " c1=" + hx(c1) + " c2=" + hx(c2) +
            " mr=" + hx(mr) + " dt=" + hx(dt) + " orig " + hx(a) + "/" + hx(va) + " port " + hx(b) + "/" + hx(vb));
    });
  }});
  t.push_back({"QuatToMat", [] {
    auto o = fn<Q2M>(0x311e450);
    sweep("QuatToMat", rnd(1ull << 28), [&](uint64_t, Rng& r, auto& rep) {
      Quat q = {r.f(), r.f(), r.f(), r.f()};
      Mat3 a, b = QuatToMat(q);
      o(&a, &q);
      if (!same(a, b)) rep("q=" + hx(q) + " orig " + hx(a) + " port " + hx(b));
    });
  }});
  t.push_back({"AxisAngle", [] {
    auto o = fn<AxAng>(0x31235c0);
    sweep("AxisAngle", rnd(1ull << 28), [&](uint64_t, Rng& r, auto& rep) {
      Vec3 ax = r.v();
      float an = r.f();
      Quat a, b = AxisAngle(ax, an);
      o(&a, &ax, an);
      if (!same(a, b)) rep("ax=" + hx(ax) + " ang=" + hx(an) + " orig " + hx(a) + " port " + hx(b));
    });
  }});
  t.push_back({"Rotate", [] {
    auto o = fn<Rot>(0x31297d0);
    sweep("Rotate", rnd(1ull << 28), [&](uint64_t, Rng& r, auto& rep) {
      Vec3 v = r.v(), a;
      Quat q = r.next() % 2 ? AxisAngle(r.v(), r.uni(-7, 7)) : Quat{r.f(), r.f(), r.f(), r.f()};
      o(&a, &v, &q);
      Vec3 b = Rotate(v, q);
      if (!same(a, b)) rep("v=" + hx(v) + " q=" + hx(q) + " orig " + hx(a) + " port " + hx(b));
    });
  }});
  t.push_back({"YawToByte", [] {
    auto o = fn<YawEnc>(0x3505fa0);
    sweep("YawToByte", rnd(1ull << 28), [&](uint64_t, Rng& r, auto& rep) {
      const Vec3 v = r.v();
      uint8_t a = 0xcc;
      o(&a, &v);
      const uint8_t b = YawToByte(v);
      if (a != b) rep("v=" + hx(v) + " orig " + std::to_string(a) + " port " + std::to_string(b));
    });
  }});
  t.push_back({"ByteToYawDir", [] {
    auto o = fn<YawDec>(0x35064d0);
    sweep("ByteToYawDir", 256, [&](uint64_t i, Rng&, auto& rep) {
      const uint8_t b = uint8_t(i);
      Vec3 a;
      o(&a, &b);
      const Vec3 p = ByteToYawDir(b);
      if (!same(a, p)) rep("b=" + std::to_string(b) + " orig " + hx(a) + " port " + hx(p));
    });
  }});
  // UnitVectorSerializer on an object built by its constructor 0x314e5f0 (vtable, then the 0x2000 scales).
  t.push_back({"UnitVectorPack", [] {
    alignas(16) static uint8_t uv[8 + 0x2000 * 4];
    fn<UvCtor>(0x314e5f0)(uv);
    auto o = fn<UvPack>(0x314e8c0);
    sweep("UnitVectorPack", rnd(1ull << 28), [&](uint64_t i, Rng& r, auto& rep) {
      Vec3 v = r.v();
      if (i % 4 == 0) v = {v.x * 1e-4f, v.y * 1e-4f, v.z * 1e-4f};  // around the 1e-4 sum limit
      uint16_t a = 0xcccc;
      o(uv, &a, &v);
      const uint16_t b = UnitVectorPack(v);
      if (a != b) rep("v=" + hx(v) + " orig " + std::to_string(a) + " port " + std::to_string(b));
    });
  }});
  t.push_back({"UnitVectorUnpack", [] {
    alignas(16) static uint8_t uv[8 + 0x2000 * 4];
    fn<UvCtor>(0x314e5f0)(uv);
    auto o = fn<UvUnpack>(0x314e6f0);
    sweep("UnitVectorUnpack", 0x10000, [&](uint64_t i, Rng&, auto& rep) {
      const uint16_t w = uint16_t(i);
      Vec3 a;
      o(uv, &a, &w);
      const Vec3 p = UnitVectorUnpack(w);
      if (!same(a, p)) rep("w=" + std::to_string(w) + " orig " + hx(a) + " port " + hx(p));
    });
  }});
  t.push_back({"RotateInverse", [] {
    auto o = fn<Rot>(0x3129720);
    sweep("RotateInverse", rnd(1ull << 28), [&](uint64_t, Rng& r, auto& rep) {
      Vec3 v = r.v(), a;
      Quat q = r.next() % 2 ? AxisAngle(r.v(), r.uni(-7, 7)) : Quat{r.f(), r.f(), r.f(), r.f()};
      o(&a, &v, &q);
      Vec3 b = RotateInverse(v, q);
      if (!same(a, b)) rep("v=" + hx(v) + " q=" + hx(q) + " orig " + hx(a) + " port " + hx(b));
    });
  }});
  t.push_back({"RotToward", [] {
    auto o = fn<RotTo>(0x3113520);
    sweep("RotToward", rnd(1ull << 26), [&](uint64_t, Rng& r, auto& rep) {
      bool real = r.next() % 4 != 0;
      Vec3 f = real ? Norm(r.v()) : r.v(), to = real ? Norm(r.v()) : r.v(), a;
      float av = r.next() % 4 ? r.uni(-10, 10) : r.f();
      float c1 = real ? r.uni(-20, 0) : r.f(), c2 = real ? r.uni(-20, 0) : r.f();
      float mr = r.next() % 3 ? r.uni(0, 20) : r.f(), dt = real ? r.uni(0, 0.05f) : r.f();
      float va = av, vb = av;
      o(&a, &f, &to, &va, c1, c2, mr, dt);
      Vec3 b = RotToward(f, to, &vb, c1, c2, mr, dt);
      if (!same(a, b) || !same(va, vb))
        rep("from=" + hx(f) + " to=" + hx(to) + " av=" + hx(av) + " c1=" + hx(c1) + " c2=" + hx(c2) + " mr=" + hx(mr) +
            " dt=" + hx(dt) + " orig " + hx(a) + "/" + hx(va) + " port " + hx(b) + "/" + hx(vb));
    });
  }});
  t.push_back({"Slerp", [] {
    auto o = fn<V_vvf>(0x3129a20);
    sweep("Slerp", rnd(1ull << 27), [&](uint64_t, Rng& r, auto& rep) {
      Vec3 u = r.v(), v = r.v(), a;
      float tt = r.next() % 2 ? r.uni(0, 1) : r.f();
      o(&a, &u, &v, tt);
      Vec3 b = Slerp(u, v, tt);
      if (!same(a, b)) rep("a=" + hx(u) + " b=" + hx(v) + " t=" + hx(tt) + " orig " + hx(a) + " port " + hx(b));
    });
  }});
  t.push_back({"SlerpDir", [] {
    auto o = fn<V_vvf>(0x3129880);
    sweep("SlerpDir", rnd(1ull << 27), [&](uint64_t, Rng& r, auto& rep) {
      bool real = r.next() % 4 != 0;
      Vec3 u = real ? Norm(r.v()) : r.v(), v = real ? Norm(r.v()) : r.v(), a;
      float tt = r.next() % 2 ? r.uni(0, 1) : r.f();
      o(&a, &u, &v, tt);
      Vec3 b = SlerpDir(u, v, tt);
      if (!same(a, b)) rep("a=" + hx(u) + " b=" + hx(v) + " t=" + hx(tt) + " orig " + hx(a) + " port " + hx(b));
    });
  }});
  t.push_back({"FromYawPitch", [] {
    auto o = fn<V_fff>(0x3128980);
    sweep("FromYawPitch", rnd(1ull << 28), [&](uint64_t, Rng& r, auto& rep) {
      float y = r.f(), p = r.f(), L = r.f();
      Vec3 a, b = FromYawPitch(y, p, L);
      o(&a, y, p, L);
      if (!same(a, b)) rep("yaw=" + hx(y) + " pitch=" + hx(p) + " L=" + hx(L) + " orig " + hx(a) + " port " + hx(b));
    });
  }});
  t.push_back({"FromLenYawPitch", [] {
    auto o = fn<V_fff>(0x3128d00);
    sweep("FromLenYawPitch", rnd(1ull << 28), [&](uint64_t, Rng& r, auto& rep) {
      float y = r.f(), p = r.f(), L = r.f();
      Vec3 a, b = FromLenYawPitch(L, y, p);
      o(&a, L, y, p);
      if (!same(a, b)) rep("L=" + hx(L) + " yaw=" + hx(y) + " pitch=" + hx(p) + " orig " + hx(a) + " port " + hx(b));
    });
  }});
  t.push_back({"BasisFromDir", [] {
    auto o = fn<Basis>(0x311d2f0);
    sweep("BasisFromDir", rnd(1ull << 27), [&](uint64_t, Rng& r, auto& rep) {
      Vec3 d = r.v(), u = r.next() % 2 ? Vec3{0, 1, 0} : r.v();
      Mat3 a, b = BasisFromDir(d, u);
      o(&a, &d, &u);
      if (!same(a, b)) rep("dir=" + hx(d) + " up=" + hx(u) + " orig " + hx(a) + " port " + hx(b));
    });
  }});
  t.push_back({"BasisFromDirPos", [] {
    auto o = fn<BasisPos>(0x311dad0);
    sweep("BasisFromDirPos", rnd(1ull << 27), [&](uint64_t, Rng& r, auto& rep) {
      Vec3 p = r.v(), d = r.v(), u = r.next() % 2 ? Vec3{0, 1, 0} : r.v();
      Mat4 a, b = BasisFromDirPos(p, d, u);
      o(&a, &p, &d, &u);
      if (!same(a, b)) rep("pos=" + hx(p) + " dir=" + hx(d) + " up=" + hx(u) + " orig " + hx(a) + " port " + hx(b));
    });
  }});
  t.push_back({"BasisFromDirY", [] {
    auto o = fn<Basis>(0x311e700);
    sweep("BasisFromDirY", rnd(1ull << 27), [&](uint64_t, Rng& r, auto& rep) {
      Vec3 d = r.v(), u = r.next() % 2 ? Vec3{0, 1, 0} : r.v();
      Mat3 a, b = BasisFromDirY(d, u);
      o(&a, &d, &u);
      if (!same(a, b)) rep("dir=" + hx(d) + " up=" + hx(u) + " orig " + hx(a) + " port " + hx(b));
    });
  }});
  t.push_back({"FromYawNegPitch", [] {
    auto o = fn<V_fff>(0x3128ae0);
    sweep("FromYawNegPitch", rnd(1ull << 28), [&](uint64_t, Rng& r, auto& rep) {
      float y = r.f(), p = r.f(), L = r.f();
      Vec3 a, b = FromYawNegPitch(y, p, L);
      o(&a, y, p, L);
      if (!same(a, b)) rep("yaw=" + hx(y) + " pitch=" + hx(p) + " L=" + hx(L) + " orig " + hx(a) + " port " + hx(b));
    });
  }});
  t.push_back({"RotateAxisAngle", [] {
    auto o = fn<V_vvf>(0x3129160);
    sweep("RotateAxisAngle", rnd(1ull << 28), [&](uint64_t, Rng& r, auto& rep) {
      Vec3 v = r.v(), ax = r.v(), a;
      float an = r.f();
      o(&a, &v, &ax, an);
      Vec3 b = RotateAxisAngle(v, ax, an);
      if (!same(a, b)) rep("v=" + hx(v) + " ax=" + hx(ax) + " ang=" + hx(an) + " orig " + hx(a) + " port " + hx(b));
    });
  }});
  t.push_back({"AxisAngleToMat", [] {
    auto o = fn<AA2M>(0x311c020);
    sweep("AxisAngleToMat", rnd(1ull << 28), [&](uint64_t, Rng& r, auto& rep) {
      Vec3 ax = r.v();
      float an = r.f();
      Mat3 a, b = AxisAngleToMat(ax, an);
      o(&a, &ax, an);
      if (!same(a, b)) rep("ax=" + hx(ax) + " ang=" + hx(an) + " orig " + hx(a) + " port " + hx(b));
    });
  }});
  t.push_back({"ExpLerpV", [] {
    auto o = fn<V_vvff>(0x3113b60);
    sweep("ExpLerpV", rnd(1ull << 28), [&](uint64_t, Rng& r, auto& rep) {
      Vec3 a0 = r.v(), b0 = r.v(), a;
      float c = r.next() % 2 ? r.uni(-30, 0) : r.f(), dt = r.next() % 2 ? r.uni(0, 0.05f) : r.f();
      o(&a, &a0, &b0, c, dt);
      Vec3 b = ExpLerpV(a0, b0, c, dt);
      if (!same(a, b))
        rep("a=" + hx(a0) + " b=" + hx(b0) + " c=" + hx(c) + " dt=" + hx(dt) + " orig " + hx(a) + " port " + hx(b));
    });
  }});
  t.push_back({"AngleBetweenUnnorm", [] {
    auto o = fn<F_vv>(0x3127300);
    sweep("AngleBetweenUnnorm", rnd(1ull << 28), [&](uint64_t, Rng& r, auto& rep) {
      Vec3 u = r.v(), v = r.v();
      float a = o(&u, &v), b = AngleBetweenUnnorm(u, v);
      if (!same(a, b)) rep("u=" + hx(u) + " v=" + hx(v) + " orig " + hx(a) + " port " + hx(b));
    });
  }});
  t.push_back({"Asin", [] {
    auto o = fn<F_f>(0x3126740);
    sweep_f32("Asin", [&](float x, auto& rep) {
      float a = o(x), b = Asin(x);
      if (!same(a, b)) rep("x=" + hx(x) + " orig " + hx(a) + " port " + hx(b));
    });
  }});
  t.push_back({"QuatToMat_3114f10", [] {
    auto o = fn<Q2M>(0x3114f10);
    sweep("QuatToMat_3114f10", rnd(1ull << 28), [&](uint64_t, Rng& r, auto& rep) {
      Quat q = r.q();
      Mat3 a, b = QuatToMat(q);
      o(&a, &q);
      if (!same(a, b)) rep("q=" + hx(q) + " orig " + hx(a) + " port " + hx(b));
    });
  }});
  t.push_back({"QuatToMat4", [] {
    auto o = fn<Q2M4>(0x311e5a0);
    sweep("QuatToMat4", rnd(1ull << 28), [&](uint64_t, Rng& r, auto& rep) {
      Quat q = r.q();
      Mat4 a, b = QuatToMat4(q);
      o(&a, &q);
      if (!same(a, b)) rep("q=" + hx(q) + " orig " + hx(a) + " port " + hx(b));
    });
  }});
  t.push_back({"MatToQuat", [] {
    auto o = fn<M2Q>(0x3123850);
    sweep("MatToQuat", rnd(1ull << 28), [&](uint64_t, Rng& r, auto& rep) {
      Mat3 m = r.m3();
      Quat a, b = MatToQuat(m.r[0], m.r[1], m.r[2]);
      o(&a, &m.r[0], &m.r[1], &m.r[2]);
      if (!same(a, b)) rep("m=" + hx(m) + " orig " + hx(a) + " port " + hx(b));
    });
  }});
  t.push_back({"QuatSlerp", [] {
    auto o = fn<QSlerp>(0x31233f0);
    sweep("QuatSlerp", rnd(1ull << 27), [&](uint64_t, Rng& r, auto& rep) {
      Quat p = r.q(), q = r.next() % 8 ? r.q() : p;
      float tt = r.next() % 2 ? r.uni(0, 1) : r.f();
      Quat a, b = QuatSlerp(p, q, tt);
      o(&a, &p, &q, tt);
      if (!same(a, b)) rep("a=" + hx(p) + " b=" + hx(q) + " t=" + hx(tt) + " orig " + hx(a) + " port " + hx(b));
    });
  }});
  t.push_back({"MatSlerp", [] {
    auto o = fn<MSlerp>(0x311b490);
    sweep("MatSlerp", rnd(1ull << 26), [&](uint64_t, Rng& r, auto& rep) {
      Mat3 p = r.m3(), q = r.m3();
      float tt = r.next() % 2 ? r.uni(0, 1) : r.f();
      Mat3 a, b = MatSlerp(p, q, tt);
      o(&a, &p, &q, tt);
      if (!same(a, b)) rep("a=" + hx(p) + " b=" + hx(q) + " t=" + hx(tt) + " orig " + hx(a) + " port " + hx(b));
    });
  }});
  t.push_back({"QuatNormalize", [] {
    auto o = fn<QNorm>(0x28c35d0);
    sweep("QuatNormalize", rnd(1ull << 28), [&](uint64_t, Rng& r, auto& rep) {
      Quat q = r.q();
      Quat a, b = QuatNormalize(q);
      o(&a, &q);
      if (!same(a, b)) rep("q=" + hx(q) + " orig " + hx(a) + " port " + hx(b));
    });
  }});
  t.push_back({"QuatFromTo", [] {
    auto o = fn<QFromTo>(0x3124020);
    sweep("QuatFromTo", rnd(1ull << 28), [&](uint64_t, Rng& r, auto& rep) {
      bool real = r.next() % 4 != 0;
      Vec3 u = real ? Norm(r.v()) : r.v(), v = real ? Norm(r.v()) : r.v();
      if (r.next() % 8 == 0) v = -u;
      Quat a, b = QuatFromTo(u, v);
      o(&a, &u, &v);
      if (!same(a, b)) rep("a=" + hx(u) + " b=" + hx(v) + " orig " + hx(a) + " port " + hx(b));
    });
  }});
  t.push_back({"QuatToAxisAngle", [] {
    auto o = fn<Q2AA>(0x3122820);
    sweep("QuatToAxisAngle", rnd(1ull << 28), [&](uint64_t, Rng& r, auto& rep) {
      Quat q = r.q();
      Vec3 aa, ba;
      float an, bn;
      o(&q, &aa, &an);
      QuatToAxisAngle(q, &ba, &bn);
      if (!same(aa, ba) || !same(an, bn))
        rep("q=" + hx(q) + " orig " + hx(aa) + "/" + hx(an) + " port " + hx(ba) + "/" + hx(bn));
    });
  }});
  t.push_back({"Mul", [] {
    auto o = fn<M4Mul>(0x31151c0);
    sweep("Mul", rnd(1ull << 27), [&](uint64_t, Rng& r, auto& rep) {
      Mat4 p = r.m4(), q = r.m4();
      Mat4 a, b = Mul(p, q);
      o(&p, &a, &q);
      if (!same(a, b)) rep("a=" + hx(p) + " b=" + hx(q) + " orig " + hx(a) + " port " + hx(b));
    });
  }});
  t.push_back({"Inverse4", [] {
    auto o = fn<M4Un>(0x3118560);
    sweep("Inverse4", rnd(1ull << 27), [&](uint64_t, Rng& r, auto& rep) {
      Mat4 m = r.m4();
      Mat4 a, b = Inverse(m);
      o(&a, &m);
      if (!same(a, b)) rep("m=" + hx(m) + " orig " + hx(a) + " port " + hx(b));
    });
  }});
  t.push_back({"Inverse3", [] {
    auto o = fn<M3Un>(0x3b4cd0);
    sweep("Inverse3", rnd(1ull << 27), [&](uint64_t, Rng& r, auto& rep) {
      Mat3 m = r.m3();
      Mat3 a, b = Inverse(m);
      o(&a, &m);
      if (!same(a, b)) rep("m=" + hx(m) + " orig " + hx(a) + " port " + hx(b));
    });
  }});
  t.push_back({"InverseAffine", [] {
    auto o = fn<M4Un>(0x3117860);
    sweep("InverseAffine", rnd(1ull << 27), [&](uint64_t, Rng& r, auto& rep) {
      Mat4 m = r.m4();
      Mat4 a, b = InverseAffine(m);
      o(&a, &m);
      if (!same(a, b)) rep("m=" + hx(m) + " orig " + hx(a) + " port " + hx(b));
    });
  }});
  t.push_back({"InverseRigid", [] {
    auto o = fn<M4Un>(0x3118e10);
    sweep("InverseRigid", rnd(1ull << 27), [&](uint64_t, Rng& r, auto& rep) {
      Mat4 m = r.m4();
      Mat4 a, b = InverseRigid(m);
      o(&a, &m);
      if (!same(a, b)) rep("m=" + hx(m) + " orig " + hx(a) + " port " + hx(b));
    });
  }});

  // Inline idioms: the site's own instructions run in place (site.h) with the inputs in the registers or
  // memory slots the site reads; register constants the site expects (abs mask, 1, 0) are set as the
  // enclosing function sets them.
  t.push_back({"idiom_FloatFromBits", [] {
    sweep_f32("idiom_FloatFromBits", [&](float x, auto& rep) {
      float b = FloatFromBits(B(x));
      if (B(b) != B(x)) rep("bits " + hx(x) + " port " + hx(b));
    });
  }});
  t.push_back({"idiom_SqrtSS", [] {
    site::Patch p(RVA(0x13a65ce));
    sweep_f32("idiom_SqrtSS", [&](float x, auto& rep) {
      site::Ctx c = site::fresh(), o;
      c.xmm[1][0] = x;
      site::run(RVA(0x13a65ca), c, o);
      float b = float(SqrtSS(x));
      if (!same(o.xmm[2][0], b)) rep("x=" + hx(x) + " orig " + hx(o.xmm[2][0]) + " port " + hx(b));
    });
  }});
  t.push_back({"idiom_FlipSign", [] {
    site::Patch p(RVA(0x3113c65));
    sweep_f32("idiom_FlipSign", [&](float x, auto& rep) {
      site::Ctx c = site::fresh(), o;
      c.xmm[3][0] = x;
      site::run(RVA(0x3113c5d), c, o);
      float b = float(FlipSign(x));
      if (!same(o.xmm[2][0], b)) rep("x=" + hx(x) + " orig " + hx(o.xmm[2][0]) + " port " + hx(b));
    });
  }});
  t.push_back({"idiom_Len_MaxYZX", [] {
    site::Patch p(RVA(0x1333371));
    sweep("idiom_Len_MaxYZX", rnd(1ull << 28), [&](uint64_t, Rng& r, auto& rep) {
      Vec3 v = r.v();
      site::Ctx c = site::fresh(), o;
      c.xmm[1][0] = v.y, c.xmm[7][0] = v.x, c.xmm[8][0] = v.z;
      c.gpr[site::RAX] = (uint64_t)site::scratch(8);  // vmovaps [rax-0x78], [rax-0x88]: rax = 8 mod 16
      site::run(RVA(0x13332f9), c, o);
      float b = float(Len_MaxYZX(v));
      if (!same(o.xmm[1][0], b)) rep("v=" + hx(v) + " orig " + hx(o.xmm[1][0]) + " port " + hx(b));
    });
  }});
  t.push_back({"idiom_LenDiv_MaxYZX", [] {
    site::Patch p(RVA(0x1331489));
    sweep("idiom_LenDiv_MaxYZX", rnd(1ull << 28), [&](uint64_t, Rng& r, auto& rep) {
      Vec3 v = r.v();
      site::Ctx c = site::fresh(), o;
      fill(c, 3, ABS_MASK);
      c.xmm[4][0] = v.y, c.xmm[11][0] = v.z, c.xmm[13][0] = v.x;
      site::run(RVA(0x133142e), c, o);
      float b = float(LenDiv_MaxYZX(v));
      if (!same(o.xmm[0][0], b)) rep("v=" + hx(v) + " orig " + hx(o.xmm[0][0]) + " port " + hx(b));
    });
  }});
  t.push_back({"idiom_Norm_MaxYZX", [] {
    site::Patch p(RVA(0x1334f37));
    sweep("idiom_Norm_MaxYZX", rnd(1ull << 28), [&](uint64_t, Rng& r, auto& rep) {
      Vec3 v = r.v();
      site::Ctx c = site::fresh(), o;
      c.xmm[6][0] = v.x, c.xmm[7][0] = v.z;
      std::memcpy(site::scratch(-0x24), &v.y, 4);
      fill(c, 10, ABS_MASK);
      c.xmm[11][0] = 1.0f;
      site::run(RVA(0x1334edb), c, o);
      Vec3 a = {o.xmm[6][0], o.xmm[8][0], o.xmm[7][0]}, b = Norm_MaxYZX(v);
      if (!same(a, b)) rep("v=" + hx(v) + " orig " + hx(a) + " port " + hx(b));
    });
  }});
  t.push_back({"idiom_NormVK_MaxZYX", [] {
    site::Patch p(RVA(0x1363869));
    sweep("idiom_NormVK_MaxZYX", rnd(1ull << 28), [&](uint64_t, Rng& r, auto& rep) {
      Vec3 v = r.v();
      site::Ctx c = site::fresh(), o;
      std::memcpy(site::scratch(0x680), &v, 12);  // rcx: the mover's +0x680
      fill(c, 7, ABS_MASK);
      c.xmm[10][0] = 1.0f;
      site::run(RVA(0x13637cf), c, o);
      Vec3 a, b = NormVK_MaxZYX(v);
      std::memcpy(&a, site::scratch(0x30), 12);
      if (!same(a, b)) rep("v=" + hx(v) + " orig " + hx(a) + " port " + hx(b));
    });
  }});
  t.push_back({"idiom_Len_MaxZYX", [] {
    site::Patch p(RVA(0x13a083a));
    sweep("idiom_Len_MaxZYX", rnd(1ull << 28), [&](uint64_t, Rng& r, auto& rep) {
      Vec3 v = r.v();
      site::Ctx c = site::fresh(), o;
      fill(c, 3, ABS_MASK);
      c.xmm[4][0] = v.z, c.xmm[5][0] = v.y, c.xmm[6][0] = v.x;
      site::run(RVA(0x13a07e3), c, o);
      float b = Len(v);
      if (!same(o.xmm[2][0], b)) rep("v=" + hx(v) + " orig " + hx(o.xmm[2][0]) + " port " + hx(b));
    });
  }});
  t.push_back({"idiom_LenXZ_MaxZX", [] {
    site::Patch p(RVA(0x13a6b14));
    sweep("idiom_LenXZ_MaxZX", rnd(1ull << 28), [&](uint64_t, Rng& r, auto& rep) {
      Vec3 v = r.v();
      site::Ctx c = site::fresh(), o;
      c.xmm[6][0] = v.z, c.xmm[7][0] = v.x;
      fill(c, 13, ABS_MASK);
      c.xmm[12][0] = 1.0f;
      site::run(RVA(0x13a6adb), c, o);
      float b = float(LenXZ_MaxZX(v.x, v.z));
      if (!same(o.xmm[0][0], b)) rep("v=" + hx(v) + " orig " + hx(o.xmm[0][0]) + " port " + hx(b));
    });
  }});
  t.push_back({"idiom_LenXZ_MaxZ0X", [] {
    site::Patch p(RVA(0x13a65dd));
    sweep("idiom_LenXZ_MaxZ0X", rnd(1ull << 28), [&](uint64_t, Rng& r, auto& rep) {
      Vec3 v = r.v();
      site::Ctx c = site::fresh(), o;
      std::memcpy(site::scratch(0x2f4), &v.x, 4);
      std::memcpy(site::scratch(0x2fc), &v.z, 4);
      c.xmm[12][0] = 1.0f;
      fill(c, 13, ABS_MASK);
      site::run(RVA(0x13a6589), c, o);
      float b = float(LenXZ_MaxZ0X(v.x, v.z));
      if (!same(o.xmm[9][0], b)) rep("v=" + hx(v) + " orig " + hx(o.xmm[9][0]) + " port " + hx(b));
    });
  }});
  t.push_back({"idiom_LenXZ_MaxXZ", [] {
    site::Patch p(RVA(0x13a925f));
    sweep("idiom_LenXZ_MaxXZ", rnd(1ull << 28), [&](uint64_t, Rng& r, auto& rep) {
      Vec3 v = r.v();
      site::Ctx c = site::fresh(), o;
      std::memcpy(site::scratch(0x100), &v, 12);
      c.gpr[site::RBX] = (uint64_t)site::scratch(0x100);
      c.xmm[9][0] = 1.0f;
      site::run(RVA(0x13a920c), c, o);
      float b = float(LenXZ_MaxXZ(v.x, v.z)), l2 = Len2(v);
      if (!same(o.xmm[1][0], b) || !same(b, l2))
        rep("v=" + hx(v) + " orig " + hx(o.xmm[1][0]) + " port " + hx(b) + " Len2 " + hx(l2));
    });
  }});
  t.push_back({"idiom_LenXZ_MaxXZ_SumXZ", [] {
    site::Patch p(RVA(0x11148db));
    sweep("idiom_LenXZ_MaxXZ_SumXZ", rnd(1ull << 28), [&](uint64_t, Rng& r, auto& rep) {
      Vec3 v = r.v();
      site::Ctx c = site::fresh(), o;
      std::memcpy(site::scratch(-0x58), &v.x, 4);
      std::memcpy(site::scratch(-0x50), &v.z, 4);
      c.xmm[11][0] = 1.0f;
      site::run(RVA(0x1114892), c, o);
      float b = float(LenXZ_MaxXZ_SumXZ(v.x, v.z));
      if (!same(o.xmm[5][0], b)) rep("v=" + hx(v) + " orig " + hx(o.xmm[5][0]) + " port " + hx(b));
    });
  }});
  t.push_back({"idiom_NormXZ_MaxZX", [] {
    site::Patch p(RVA(0x311d5c7));
    sweep("idiom_NormXZ_MaxZX", rnd(1ull << 28), [&](uint64_t, Rng& r, auto& rep) {
      Vec3 v = r.v();
      site::Ctx c = site::fresh(), o;
      c.xmm[5][0] = v.z, c.xmm[4][0] = v.x;
      c.xmm[6][0] = 1.0f;
      fill(c, 7, ABS_MASK);
      site::run(RVA(0x311d552), c, o);
      float ax, az;
      std::memcpy(&ax, site::scratch(0xf0), 4);
      std::memcpy(&az, site::scratch(0xf4), 4);
      XZ b = NormXZ_MaxZX(v.x, v.z);
      if (!same(ax, float(b.x)) | !same(az, float(b.z)))
        rep("v=" + hx(v) + " orig " + hx(ax) + "," + hx(az) + " port " + hx(float(b.x)) + "," + hx(float(b.z)));
    });
  }});
  t.push_back({"idiom_NormXZ_MaxZ0X", [] {
    site::Patch p(RVA(0x13316cb));
    sweep("idiom_NormXZ_MaxZ0X", rnd(1ull << 28), [&](uint64_t, Rng& r, auto& rep) {
      Vec3 v = r.v();
      site::Ctx c = site::fresh(), o;
      // The site's z is -(xmm13) (vxorps with the sign mask in xmm6) and |x| was stored to [rbp+0x48].
      c.xmm[13][0] = float(FlipSign(v.z));
      fill(c, 6, SIGN_MASK);
      float ax = fabs_bits(v.x);
      std::memcpy(site::scratch(0x48), &ax, 4);
      c.xmm[11][0] = v.x;
      c.xmm[10][0] = 1.0f;
      site::run(RVA(0x1331681), c, o);
      XZ b = NormXZ_MaxZ0X(v.x, v.z);
      if (!same(o.xmm[11][0], float(b.x)) | !same(o.xmm[2][0], float(b.z)))
        rep("v=" + hx(v) + " orig " + hx(o.xmm[11][0]) + "," + hx(o.xmm[2][0]) + " port " + hx(float(b.x)) + "," +
            hx(float(b.z)));
    });
  }});
  return t;
}

}  // namespace

int main(int argc, char** argv) {
  std::vector<std::string> only;
  for (int i = 1; i < argc; ++i) {
    std::string a = argv[i];
    if (a == "--full") g_full = true;
    else if (a == "--threads") g_threads = std::atoi(argv[++i]);
    else only.push_back(a);
  }
  load_images();
  thread_setup();
  for (auto& t : tests()) {
    if (!only.empty() && std::find(only.begin(), only.end(), t.name) == only.end()) continue;
    t.run();
  }
  std::printf("%s: %d test(s) with mismatches\n", g_full ? "full" : "sampled", g_failed_tests);
  return g_failed_tests ? 1 : 0;
}
