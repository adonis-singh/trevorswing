// tests/simd: the harness shared by simd_test's parts (inputs, the native/portable comparison, op hashes).
#pragma once
#include <array>
#include <cstdio>
#include <fstream>
#include <map>
#include <random>
#include <string>
#include <thread>
#include <tuple>
#include <vector>

#include "tse/simd.h"

#if TSE_SIMD_NATIVE
namespace N = tse::simd::native;
#else
namespace N = tse::simd::portable;
#endif
namespace P = tse::simd::portable;

namespace simdtest {

using Reg = std::array<uint8_t, 16>;
struct In {
  Reg r[4];
};
constexpr uint32_t kModes[] = {0x1f80, 0x9f80, 0x1fc0, 0x9fc0};

struct Portable {
  template <class T>
  static T of(T);
  static P::f32x4 of(N::f32x4);
  static P::f64x2 of(N::f64x2);
  static P::i32x4 of(N::i32x4);
};
template <class T>
using ToP = decltype(Portable::of(std::declval<T>()));

template <class T>
T arg(const Reg& r) {
  T t;
  std::memcpy(&t, r.data(), sizeof t);
  return t;
}
template <class R>
Reg out(const R& v) {
  Reg o{};
  std::memcpy(o.data(), &v, sizeof v);
  return o;
}

// ---- inputs ----
const uint32_t kSpecial32[] = {
    0x00000000, 0x80000000, 0x3f800000, 0xbf800000, 0x3f000000, 0xbf000000, 0x3fc00000, 0xbfc00000, 0x40200000,
    0x40000000, 0x00000001, 0x80000001, 0x007fffff, 0x807fffff, 0x00400000, 0x80400000, 0x00800000, 0x80800000,
    0x00800001, 0x3f7fffff, 0x3f7ffffe, 0x3f800001, 0x7f7fffff, 0xff7fffff, 0x7f800000, 0xff800000, 0x7fc00000,
    0xffc00000, 0x7f800001, 0xff800001, 0x7fa00000, 0x7fc12345, 0xff812345, 0x7fffffff, 0xffffffff, 0x4f000000,
    0xcf000000, 0x4effffff, 0xceffffff, 0x5f000000, 0xdf000000, 0x5effffff, 0x4b000000, 0x4b000001, 0x4affffff,
    0x4b7fffff, 0x3effffff, 0x1f800000, 0x1f000000, 0x20000000, 0x00000005, 0x7fffffff, 0x00007fff, 0x00008000,
    0x0000ffff, 0x000000ff, 0x00000080, 0x0000007f, 0xffff8000, 0xffff7fff, 0x80000000, 0x7ffffffe, 0x00010000};
const uint64_t kSpecial64[] = {0x0000000000000000, 0x8000000000000000, 0x3ff0000000000000, 0xbff0000000000000,
                               0x0000000000000001, 0x800fffffffffffff, 0x0010000000000000, 0x8010000000000000,
                               0x0010000000000001, 0x3fefffffffffffff, 0x7fefffffffffffff, 0x7ff0000000000000,
                               0xfff0000000000000, 0x7ff8000000000000, 0xfff8000000000000, 0x7ff0000000000001,
                               0x7ff4000012345678, 0xfff0000012345678, 0x380fffffffffffff, 0x3810000000000000,
                               0x380fffffe0000000, 0x380ffffff0000000, 0x36a0000000000000, 0x47efffffe0000000,
                               0x47efffffefffffff, 0x47effffff0000000, 0x7fffffffffffffff, 0x3fe0000000000000};

struct Gen {
  std::mt19937_64 rng{12345};
  uint64_t u64() { return rng(); }
  uint32_t u32() { return uint32_t(rng()); }
  bool chance(int pct) { return int(rng() % 100) < pct; }
  uint32_t f32() {
    const uint32_t k = u32() % 8;
    if (k < 3) return kSpecial32[u32() % std::size(kSpecial32)];
    if (k < 4) return u32();
    // random sign and mantissa, exponent near 1.0, near the denormal range or anywhere
    const uint32_t e = k < 6 ? 112 + u32() % 32 : k < 7 ? u32() % 32 : u32() % 255;
    const uint32_t sign = u32() & 0x80000000u;
    return sign | e << 23 | (u32() & 0x7fffffu);
  }
  uint64_t f64() {
    const uint32_t k = u32() % 8;
    if (k < 3) return kSpecial64[u32() % std::size(kSpecial64)];
    if (k < 4) return u64();
    // near 1.0, near float's denormal range (for cvtsd_ss), near double's denormal range, anywhere
    const uint64_t e = k < 5 ? 1008 + u64() % 32 : k < 6 ? 874 + u64() % 32 : k < 7 ? u64() % 32 : u64() % 2047;
    const uint64_t sign = u64() & 0x8000000000000000ull;
    return sign | e << 52 | (u64() & 0xfffffffffffffull);
  }
  // b chosen so that a*b or a/b lands within a few ulps of the smallest normal
  uint32_t near_min32(uint32_t a, bool div) {
    const double x = P::bits<float>(a), t = 0x1p-126 * (1 + std::ldexp(double(int(u32() % 65) - 32), -24));
    const uint32_t b = P::bits<uint32_t>(float(div ? x / t : t / x));
    return b + (u32() % 5) - 2;
  }
  uint64_t near_min64(uint64_t a, bool div) {
    const double x = P::bits<double>(a), t = 0x1p-1022 * (1 + std::ldexp(double(int(u32() % 65) - 32), -53));
    const uint64_t b = P::bits<uint64_t>(div ? x / t : t / x);
    return b + (u64() % 5) - 2;
  }
  In make() {
    In in;
    for (Reg& r : in.r) {
      if (chance(25)) {
        const uint64_t d[2] = {f64(), f64()};
        std::memcpy(r.data(), d, 16);
      } else if (chance(10)) {
        for (int i = 0; i < 16; ++i) r[i] = uint8_t(chance(30) ? (chance(50) ? 0x80 : 0x7f) : u32());
      } else {
        const uint32_t f[4] = {f32(), f32(), f32(), f32()};
        std::memcpy(r.data(), f, 16);
      }
    }
    if (chance(20)) {
      for (int i = 0; i < 4; ++i) {
        uint32_t a;
        std::memcpy(&a, in.r[0].data() + 4 * i, 4);
        const uint32_t b = near_min32(a, chance(50));
        std::memcpy(in.r[1].data() + 4 * i, &b, 4);
      }
    }
    if (chance(10)) {
      for (int i = 0; i < 2; ++i) {
        uint64_t a;
        std::memcpy(&a, in.r[0].data() + 8 * i, 8);
        const uint64_t b = near_min64(a, chance(50));
        std::memcpy(in.r[1].data() + 8 * i, &b, 8);
      }
    }
    return in;
  }
};

// ---- comparison ----
inline long g_checks = 0, g_fail = 0;
inline int g_ops = 0;
inline std::map<std::string, uint64_t> g_hash;  // op -> FNV-1a of its native outputs in all modes

inline uint64_t fnv(uint64_t h, const uint8_t* p, int n) {
  for (int i = 0; i < n; ++i) h = (h ^ p[i]) * 0x100000001b3ull;
  return h;
}

inline std::string hex(const Reg& r, int n) {
  std::string s;
  char b[12];
  for (int i = n / 4 - 1; i >= 0; --i) {
    uint32_t v;
    std::memcpy(&v, r.data() + 4 * i, 4);
    std::snprintf(b, sizeof b, "%08x", v);
    s += b;
    if (i) s += '_';
  }
  return s;
}

// One op on one input: the result's bytes.
using Lane = Reg (*)(const In&);
// fn / fp map an input to the result's bytes; the first `size` bytes are compared (simd_test.cpp).
void compare(const std::string& name, const std::vector<In>& ins, int size, int nargs, Lane fn, Lane fp);

// run<R, A...>: native fn(A...) -> R against portable fp(ToP<A>...).
template <class R, class... A, class FN, class FP>
void run(const std::string& name, const std::vector<In>& ins, FN, FP) {
  compare(
      name, ins, int(sizeof(R)), int(sizeof...(A)),
      [](const In& in) {
        return [&]<size_t... I>(std::index_sequence<I...>) { return out(FN{}(arg<A>(in.r[I])...)); }(
                   std::index_sequence_for<A...>{});
      },
      [](const In& in) {
        return [&]<size_t... I>(std::index_sequence<I...>) {
          return out(FP{}(arg<ToP<A>>(in.r[I])...));
        }(std::index_sequence_for<A...>{});
      });
}

template <int lo, int hi, class F>
void imms(F f) {
  [&]<int... I>(std::integer_sequence<int, I...>) {
    (f(std::integral_constant<int, lo + I>{}), ...);
  }(std::make_integer_sequence<int, hi - lo + 1>{});
}

#define OP(R, name, ...) \
  run<R, ##__VA_ARGS__>(#name, ins, [](auto... a) { return N::name(a...); }, [](auto... a) { return P::name(a...); })
#define OPI(lo, hi, R, name, ...)                                                                       \
  imms<lo, hi>([&](auto c) {                                                                            \
    constexpr int imm = decltype(c)::value;                                                             \
    run<R, __VA_ARGS__>(#name "<" + std::to_string(imm) + ">", few, [](auto... a) { return N::name<imm>(a...); }, \
                        [](auto... a) { return P::name<imm>(a...); });                                  \
  })


// The op lists, one translation unit each so they compile in parallel.
void ops_load_arith(const std::vector<In>& ins, const std::vector<In>& few);
void ops_cmp_cvt_logic(const std::vector<In>& ins, const std::vector<In>& few);
void ops_shuffle_ps(const std::vector<In>& ins, const std::vector<In>& few);
void ops_shuffle_epi(const std::vector<In>& ins, const std::vector<In>& few);
void ops_blend_insert(const std::vector<In>& ins, const std::vector<In>& few);
void ops_int(const std::vector<In>& ins, const std::vector<In>& few);
void ops_scalar(const std::vector<In>& ins, const std::vector<In>& few);
void high_registers(const std::vector<In>& ins);
void plain_float(const std::vector<In>& ins);

}  // namespace simdtest
