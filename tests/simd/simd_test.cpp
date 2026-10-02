// engine/include/tse/simd.h: the portable path against the x86 instructions, bit for bit. Every op runs on random
// and special inputs (NaN payloads, signalling NaNs, denormals, +-0, inf, results near the smallest normal,
// out-of-range integers) in the four MXCSR modes default 0x1f80, FTZ 0x9f80, DAZ 0x1fc0 and the game's FTZ|DAZ
// 0x9fc0; the unary float ops also run on every one of the 2^32 inputs. On x86 the arithmetic also runs with 16
// vectors live (live16), where the compiler and assembler would swap commutative operands if they could.
// Each op's outputs are hashed. On x86, --write FILE stores the native hashes (tests/simd/native_hashes.txt); built
// without the native path (another architecture, or -DTSE_SIMD_PORTABLE), the test checks the portable hashes against
// that file with --check FILE. The inputs come from a fixed-seed generator, the same on every platform.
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

namespace {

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
long g_checks = 0, g_fail = 0;
int g_ops = 0;
std::map<std::string, uint64_t> g_hash;  // op -> FNV-1a of its native outputs in all modes

uint64_t fnv(uint64_t h, const uint8_t* p, int n) {
  for (int i = 0; i < n; ++i) h = (h ^ p[i]) * 0x100000001b3ull;
  return h;
}

std::string hex(const Reg& r, int n) {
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

template <class F>
[[gnu::noinline]] void batch(const std::vector<In>& ins, std::vector<Reg>& outs, F f) {
  for (size_t i = 0; i < ins.size(); ++i) outs[i] = f(ins[i]);
}

// fn / fp map an input to the result's bytes; the first `size` bytes are compared.
template <class FN, class FP>
void compare(const std::string& name, const std::vector<In>& ins, int size, int nargs, FN fn, FP fp) {
  ++g_ops;
  std::vector<Reg> on(ins.size()), op(ins.size());
  long fails = 0;
  uint64_t h = 0xcbf29ce484222325ull;
  for (uint32_t mode : kModes) {
    N::setcsr(mode);
    batch(ins, on, fn);
    for (const Reg& r : on) h = fnv(h, r.data(), size);
    N::setcsr(0x1f80);
    P::setcsr(mode);
    batch(ins, op, fp);
    P::setcsr(0x1f80);
    for (size_t i = 0; i < ins.size(); ++i) {
      ++g_checks;
      if (std::memcmp(on[i].data(), op[i].data(), size) == 0) continue;
      if (fails++ < 3) {
        std::printf("  %s mxcsr %04x:", name.c_str(), mode);
        for (int k = 0; k < nargs; ++k) std::printf(" %s", hex(ins[i].r[k], 16).c_str());
        std::printf(" -> native %s portable %s\n", hex(on[i], size < 4 ? 4 : size).c_str(),
                    hex(op[i], size < 4 ? 4 : size).c_str());
      }
    }
  }
  if (fails) std::printf("%s: %ld mismatches\n", name.c_str(), fails);
  g_fail += fails;
  g_hash[name] = h;
}

// run<R, A...>: native fn(A...) -> R against portable fp(ToP<A>...).
template <class R, class... A, class FN, class FP>
void run(const std::string& name, const std::vector<In>& ins, FN fn, FP fp) {
  compare(
      name, ins, int(sizeof(R)), int(sizeof...(A)),
      [fn](const In& in) {
        return [&]<size_t... I>(std::index_sequence<I...>) { return out(fn(arg<A>(in.r[I])...)); }(
                   std::index_sequence_for<A...>{});
      },
      [fp](const In& in) {
        return [&]<size_t... I>(std::index_sequence<I...>) {
          return out(fp(arg<ToP<A>>(in.r[I])...));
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

void ops(const std::vector<In>& ins, const std::vector<In>& few) {
  using F = N::f32x4;
  using D = N::f64x2;
  using I = N::i32x4;

  OP(F, castsi128_ps, I);
  OP(I, castps_si128, F);
  OP(D, castps_pd, F);
  OP(F, castpd_ps, D);
  OP(float, cvtss_f32, F);
  OP(double, cvtsd_f64, D);
  // loads read the first input's bytes, stores write over the second's
#define LOAD(name, T)                                                                                       \
  compare(#name, ins, 16, 1, [](const In& in) { return out(N::name(reinterpret_cast<const T*>(in.r[0].data()))); }, \
          [](const In& in) { return out(P::name(reinterpret_cast<const T*>(in.r[0].data()))); })
  LOAD(load_ss, float);
  LOAD(load_sd, double);
  LOAD(loaddup_pd, double);
  LOAD(load_ps, float);
  LOAD(loadu_ps, float);
  LOAD(loadl_epi64, void);
#undef LOAD
#define LOADV(name)                                                                                             \
  compare(#name, ins, 16, 2, [](const In& in) { return out(N::name(arg<F>(in.r[1]), in.r[0].data())); },     \
          [](const In& in) { return out(P::name(arg<P::f32x4>(in.r[1]), in.r[0].data())); })
  LOADV(loadl_pi);
  LOADV(loadh_pi);
#undef LOADV
#define STORE(name, T, V, PV)                                                         \
  compare(#name, ins, 16, 2,                                                          \
          [](const In& in) {                                                          \
            Reg m = in.r[1];                                                          \
            N::name(reinterpret_cast<T*>(m.data()), arg<V>(in.r[0]));                 \
            return m;                                                                 \
          },                                                                          \
          [](const In& in) {                                                          \
            Reg m = in.r[1];                                                          \
            P::name(reinterpret_cast<T*>(m.data()), arg<P::PV>(in.r[0]));             \
            return m;                                                                 \
          })
  STORE(store_ss, float, F, f32x4);
  STORE(store_sd, double, D, f64x2);
  STORE(store_ps, float, F, f32x4);
  STORE(storeu_ps, float, F, f32x4);
  STORE(storel_pi, void, F, f32x4);
  STORE(storeh_pi, void, F, f32x4);
#undef STORE
  OP(F, set_ss, float);
  OP(F, set1_ps, float);
  OP(F, set_ps, float, float, float, float);
  OP(F, setr_ps, float, float, float, float);
  OP(F, setzero_ps);
  OP(D, set_sd, double);
  OP(D, setzero_pd);
  OP(I, setzero_si128);
  OP(I, set1_epi32, int);
  OP(I, set_epi32, int, int, int, int);
  OP(I, cvtsi32_si128, int);
  OP(I, cvtsi64_si128, int64_t);
  OP(int, cvtsi128_si32, I);
  OP(int64_t, cvtsi128_si64, I);

  OP(F, add_ps, F, F);
  OP(F, sub_ps, F, F);
  OP(F, mul_ps, F, F);
  OP(F, div_ps, F, F);
  OP(F, min_ps, F, F);
  OP(F, max_ps, F, F);
  OP(F, add_ss, F, F);
  OP(F, sub_ss, F, F);
  OP(F, mul_ss, F, F);
  OP(F, div_ss, F, F);
  OP(F, min_ss, F, F);
  OP(F, max_ss, F, F);
  OP(F, hadd_ps, F, F);
  OP(F, sqrt_ps, F);
  OP(F, rcp_ps, F);
  OP(F, rsqrt_ps, F);
  OP(F, sqrt_ss, F);
  OP(F, rcp_ss, F);
  OP(F, rsqrt_ss, F);
  OP(D, sqrt_sd, D, D);
  OP(D, sub_pd, D, D);
  OP(D, add_pd, D, D);
  OP(D, mul_pd, D, D);
  OP(D, add_sd, D, D);
  OP(D, sub_sd, D, D);
  OP(D, mul_sd, D, D);
  OP(D, div_sd, D, D);
  OPI(0, 15, F, round_ps, F);
  OPI(0, 15, F, round_ss, F, F);
  OPI(0, 15, D, round_sd, D, D);

  OP(F, cmpeq_ps, F, F);
  OP(F, cmplt_ps, F, F);
  OP(F, cmple_ps, F, F);
  OP(F, cmpunord_ps, F, F);
  OP(F, cmpneq_ps, F, F);
  OP(F, cmpnlt_ps, F, F);
  OP(F, cmpnle_ps, F, F);
  OP(F, cmpord_ps, F, F);
  OP(F, cmpeq_ss, F, F);
  OP(F, cmplt_ss, F, F);
  OP(F, cmple_ss, F, F);
  OP(F, cmpunord_ss, F, F);
  OP(F, cmpneq_ss, F, F);
  OP(F, cmpnlt_ss, F, F);
  OP(F, cmpnle_ss, F, F);
  OP(F, cmpord_ss, F, F);

  OP(F, cvtsi32_ss, F, int);
  OP(F, cvtsi64_ss, F, int64_t);
  OP(D, cvtss_sd, D, F);
  OP(F, cvtpd_ps, D);
  OP(D, cvtsi32_sd, D, int);
  OP(D, cvtsi64_sd, D, int64_t);
  OP(F, cvtsd_ss, F, D);
  OP(D, cvtps_pd, F);
  OP(D, cvtepi32_pd, I);
  OP(int, cvttss_si32, F);
  OP(int64_t, cvttss_si64, F);
  OP(int, cvtss_si32, F);
  OP(int64_t, cvtss_si64, F);
  OP(I, cvttps_epi32, F);
  OP(F, cvtepi32_ps, I);

  OP(F, and_ps, F, F);
  OP(F, or_ps, F, F);
  OP(F, xor_ps, F, F);
  OP(F, andnot_ps, F, F);
  OP(I, and_si128, I, I);
  OP(I, or_si128, I, I);
  OP(I, andnot_si128, I, I);
  OP(F, move_ss, F, F);
  OP(D, move_sd, D, D);
  OP(I, move_epi64, I);
  OP(F, movehl_ps, F, F);
  OP(F, movelh_ps, F, F);
  OP(F, moveldup_ps, F);
  OP(F, movehdup_ps, F);
  OP(D, movedup_pd, D);
  OP(F, unpacklo_ps, F, F);
  OP(F, unpackhi_ps, F, F);
  OP(D, unpackhi_pd, D, D);
  OP(D, unpacklo_pd, D, D);
  OPI(0, 3, D, shuffle_pd, D, D);
  OP(I, unpacklo_epi32, I, I);
  OP(I, unpackhi_epi32, I, I);
  OP(I, unpacklo_epi64, I, I);
  OP(I, unpacklo_epi8, I, I);
  OP(I, unpackhi_epi8, I, I);
  OP(I, unpacklo_epi16, I, I);
  OP(I, unpackhi_epi16, I, I);
  OP(I, unpackhi_epi64, I, I);
  OPI(0, 255, F, shuffle_ps, F, F);
  OPI(0, 255, I, shuffle_epi32, I);
  OPI(0, 255, I, shufflelo_epi16, I);
  OPI(0, 255, I, shufflehi_epi16, I);
  OPI(0, 15, F, blend_ps, F, F);
  OPI(0, 255, I, blend_epi16, I, I);
  OP(F, blendv_ps, F, F, F);
  OP(I, blendv_epi8, I, I, I);
  OP(I, shuffle_epi8, I, I);
  OPI(0, 255, F, insert_ps, F, F);
  OPI(0, 3, int, extract_ps, F);
  OPI(0, 15, I, insert_epi8, I, int);
  OPI(0, 7, I, insert_epi16, I, int);
  OPI(0, 3, I, insert_epi32, I, int);
  OPI(0, 15, int, extract_epi8, I);
  OPI(0, 7, int, extract_epi16, I);
  OPI(0, 3, int, extract_epi32, I);
  OPI(0, 33, I, alignr_epi8, I, I);
  OP(int, movemask_ps, F);
  OP(int, movemask_pd, D);
  OP(int, movemask_epi8, I);
  OP(int, testz_si128, I, I);
  OP(int, testc_si128, I, I);

  OP(I, add_epi16, I, I);
  OP(I, add_epi32, I, I);
  OP(I, add_epi64, I, I);
  OP(I, sub_epi16, I, I);
  OP(I, sub_epi32, I, I);
  OP(I, sub_epi64, I, I);
  OP(I, mullo_epi32, I, I);
  OP(I, mul_epu32, I, I);
  OP(I, cmpeq_epi8, I, I);
  OP(I, cmpeq_epi16, I, I);
  OP(I, cmpeq_epi32, I, I);
  OP(I, cmpeq_epi64, I, I);
  OP(I, cmpgt_epi8, I, I);
  OP(I, cmpgt_epi16, I, I);
  OP(I, cmpgt_epi32, I, I);
  OP(I, min_epi16, I, I);
  OP(I, max_epi16, I, I);
  OP(I, min_epu16, I, I);
  OP(I, max_epu16, I, I);
  OP(I, min_epi32, I, I);
  OP(I, max_epi32, I, I);
  OP(I, min_epu32, I, I);
  OP(I, max_epu32, I, I);
  OPI(0, 65, I, slli_epi16, I);
  OPI(0, 65, I, slli_epi32, I);
  OPI(0, 65, I, slli_epi64, I);
  OPI(0, 65, I, srli_epi16, I);
  OPI(0, 65, I, srli_epi32, I);
  OPI(0, 65, I, srli_epi64, I);
  OPI(0, 65, I, srai_epi32, I);
  OP(I, packs_epi16, I, I);
  OP(I, packs_epi32, I, I);
  OP(I, packus_epi16, I, I);
  OP(I, packus_epi32, I, I);
  OP(I, cvtepi8_epi32, I);
  OP(I, cvtepi16_epi32, I);
  OP(I, cvtepi32_epi64, I);
  OP(I, cvtepu8_epi32, I);
  OP(I, cvtepu16_epi32, I);
  OP(I, madd_epi16, I, I);
  OP(I, sad_epu8, I, I);
  OP(tse::simd::Flags, comi_ss, F, F);
  OP(tse::simd::Flags, comi_sd, D, D);

  // the strict scalar overloads
  run<float, float, float>("add_ss(float)", ins, [](float a, float b) { return N::add_ss(a, b); },
                           [](float a, float b) { return P::add_ss(a, b); });
  run<float, float, float>("sub_ss(float)", ins, [](float a, float b) { return N::sub_ss(a, b); },
                           [](float a, float b) { return P::sub_ss(a, b); });
  run<float, float, float>("mul_ss(float)", ins, [](float a, float b) { return N::mul_ss(a, b); },
                           [](float a, float b) { return P::mul_ss(a, b); });
  run<float, float, float>("div_ss(float)", ins, [](float a, float b) { return N::div_ss(a, b); },
                           [](float a, float b) { return P::div_ss(a, b); });
  run<float, float>("sqrt_ss(float)", ins, [](float a) { return N::sqrt_ss(a); }, [](float a) { return P::sqrt_ss(a); });
  run<double, double, double>("add_sd(double)", ins, [](double a, double b) { return N::add_sd(a, b); },
                              [](double a, double b) { return P::add_sd(a, b); });
  run<double, double, double>("sub_sd(double)", ins, [](double a, double b) { return N::sub_sd(a, b); },
                              [](double a, double b) { return P::sub_sd(a, b); });
  run<double, double, double>("mul_sd(double)", ins, [](double a, double b) { return N::mul_sd(a, b); },
                              [](double a, double b) { return P::mul_sd(a, b); });
  run<double, double, double>("div_sd(double)", ins, [](double a, double b) { return N::div_sd(a, b); },
                              [](double a, double b) { return P::div_sd(a, b); });
  run<double, double>("sqrt_sd(double)", ins, [](double a) { return N::sqrt_sd(a); },
                      [](double a) { return P::sqrt_sd(a); });
  run<double, float>("cvtss_sd(float)", ins, [](float a) { return N::cvtss_sd(a); },
                     [](float a) { return P::cvtss_sd(a); });
  run<float, double>("cvtsd_ss(double)", ins, [](double a) { return N::cvtsd_ss(a); },
                     [](double a) { return P::cvtsd_ss(a); });
}

// ---- operands in xmm8-15 and in memory ----
// In real code the compiler and the assembler may swap a commutative op's operands (clang's assembler does it to
// reach the 2-byte VEX prefix when src2 is xmm8-15), which changes which NaN comes out. Each kernel keeps 16
// vectors live and combines them pairwise both ways round, so operands land in the high registers and in memory.
template <class V, class F>
[[gnu::noinline]] void live16(const In* in, size_t groups, Reg* outs, F f) {
  for (size_t g = 0; g < groups; ++g, in += 4, outs += 32) {
    V v[16];
    for (int k = 0; k < 16; ++k) v[k] = arg<V>(in[k / 4].r[k % 4]);
    V r[32];
    for (int k = 0; k < 16; ++k) {
      r[k] = f(v[k], v[(k + 7) % 16]);
      r[16 + k] = f(v[(k + 7) % 16], v[k]);
    }
    for (int k = 0; k < 32; ++k) outs[k] = out(r[k]);
  }
}

template <class V, class FN, class FP>
void high(const char* name, const std::vector<In>& ins, FN fn, FP fp) {
  const size_t groups = ins.size() / 4;
  std::vector<Reg> on(groups * 32), op(groups * 32);
  long fails = 0;
  for (uint32_t mode : kModes) {
    N::setcsr(mode);
    live16<V>(ins.data(), groups, on.data(), fn);
    N::setcsr(0x1f80);
    P::setcsr(mode);
    live16<ToP<V>>(ins.data(), groups, op.data(), fp);
    P::setcsr(0x1f80);
    for (size_t i = 0; i < on.size(); ++i) {
      ++g_checks;
      if (on[i] == op[i]) continue;
      if (fails++ < 3)
        std::printf("  %s (live16) mxcsr %04x: native %s portable %s\n", name, mode, hex(on[i], 16).c_str(),
                    hex(op[i], 16).c_str());
    }
  }
  if (fails) std::printf("%s (live16): %ld mismatches\n", name, fails);
  g_fail += fails;
}

void high_registers(const std::vector<In>& ins) {
#define HIGH(V, name) \
  high<V>(#name, ins, [](auto a, auto b) { return N::name(a, b); }, [](auto a, auto b) { return P::name(a, b); })
  HIGH(N::f32x4, add_ps);
  HIGH(N::f32x4, sub_ps);
  HIGH(N::f32x4, mul_ps);
  HIGH(N::f32x4, div_ps);
  HIGH(N::f32x4, min_ps);
  HIGH(N::f32x4, max_ps);
  HIGH(N::f32x4, add_ss);
  HIGH(N::f32x4, sub_ss);
  HIGH(N::f32x4, mul_ss);
  HIGH(N::f32x4, div_ss);
  HIGH(N::f32x4, min_ss);
  HIGH(N::f32x4, max_ss);
  HIGH(N::f32x4, hadd_ps);
  HIGH(N::f32x4, and_ps);
  HIGH(N::f32x4, or_ps);
  HIGH(N::f32x4, xor_ps);
  HIGH(N::f32x4, andnot_ps);
  HIGH(N::f64x2, add_pd);
  HIGH(N::f64x2, sub_pd);
  HIGH(N::f64x2, mul_pd);
  HIGH(N::f64x2, add_sd);
  HIGH(N::f64x2, sub_sd);
  HIGH(N::f64x2, mul_sd);
  HIGH(N::f64x2, div_sd);
#undef HIGH
#define HIGHS(T, name) \
  high<T>(#name "(" #T ")", ins, [](T a, T b) { return N::name(a, b); }, [](T a, T b) { return P::name(a, b); })
  HIGHS(float, add_ss);
  HIGHS(float, sub_ss);
  HIGHS(float, mul_ss);
  HIGHS(float, div_ss);
  HIGHS(double, add_sd);
  HIGHS(double, sub_sd);
  HIGHS(double, mul_sd);
  HIGHS(double, div_sd);
#undef HIGHS
}

// ---- plain float code under setcsr ----
// Ordinary C++ float arithmetic follows the host FPU, which setcsr puts in DAZ / FTZ: it has to give the portable
// ops' bits (the x86 results). Inputs with a NaN are left out: plain code does not fix the operand order.
using Plain = std::array<uint64_t, 6>;  // add, sub, mul, div, sqrt, conversion to the other width

template <class T>
[[gnu::noinline]] void plain_host(const std::vector<In>& ins, std::vector<Plain>& outs) {
  using W = std::conditional_t<sizeof(T) == 4, double, float>;
  using B = std::conditional_t<sizeof(T) == 4, uint32_t, uint64_t>;
  using BW = std::conditional_t<sizeof(T) == 4, uint64_t, uint32_t>;
  for (size_t i = 0; i < ins.size(); ++i) {
    const T x = arg<T>(ins[i].r[0]), y = arg<T>(ins[i].r[1]);
    outs[i] = {P::bits<B>(T(x + y)), P::bits<B>(T(x - y)), P::bits<B>(T(x * y)), P::bits<B>(T(x / y)),
               P::bits<B>(T(std::sqrt(x))), P::bits<BW>(W(x))};
  }
}

[[gnu::noinline]] void plain_portable32(const std::vector<In>& ins, std::vector<Plain>& outs) {
  for (size_t i = 0; i < ins.size(); ++i) {
    const uint32_t x = arg<uint32_t>(ins[i].r[0]), y = arg<uint32_t>(ins[i].r[1]);
    outs[i] = {P::add32(x, y), P::sub32(x, y), P::mul32(x, y), P::div32(x, y), P::sqrt32(x), P::widen32(x)};
  }
}

[[gnu::noinline]] void plain_portable64(const std::vector<In>& ins, std::vector<Plain>& outs) {
  for (size_t i = 0; i < ins.size(); ++i) {
    const uint64_t x = arg<uint64_t>(ins[i].r[0]), y = arg<uint64_t>(ins[i].r[1]);
    outs[i] = {P::arith64(x, y, P::kAdd), P::arith64(x, y, P::kSub), P::arith64(x, y, P::kMul),
               P::arith64(x, y, P::kDiv), P::sqrt64(x), P::narrow64(x)};
  }
}

template <class T>
void plain(const char* name, const std::vector<In>& ins) {
  std::vector<In> fin;
  for (const In& in : ins) {
    if constexpr (sizeof(T) == 4) {
      if (!P::nan32(arg<uint32_t>(in.r[0])) && !P::nan32(arg<uint32_t>(in.r[1]))) fin.push_back(in);
    } else if (!P::nan64(arg<uint64_t>(in.r[0])) && !P::nan64(arg<uint64_t>(in.r[1]))) {
      fin.push_back(in);
    }
  }
  std::vector<Plain> h(fin.size()), p(fin.size());
  long fails = 0;
  for (uint32_t mode : kModes) {
    P::setcsr(mode);
    plain_host<T>(fin, h);
    if constexpr (sizeof(T) == 4) plain_portable32(fin, p);
    else plain_portable64(fin, p);
    P::setcsr(0x1f80);
    for (size_t i = 0; i < fin.size(); ++i)
      for (int k = 0; k < 6; ++k) {
        ++g_checks;
        if (h[i][k] == p[i][k]) continue;
        if (fails++ < 3)
          std::printf("  %s op %d mxcsr %04x: %s %s -> plain %llx portable %llx\n", name, k, mode,
                      hex(fin[i].r[0], 16).c_str(), hex(fin[i].r[1], 16).c_str(), (unsigned long long)h[i][k],
                      (unsigned long long)p[i][k]);
      }
  }
  if (fails) std::printf("%s: %ld mismatches\n", name, fails);
  g_fail += fails;
}

// ---- every float input for the unary ops ----
// The compiler may move SSE operations across an inlined setcsr, so each side runs in its own non-inlined call.
template <class T, class F>
[[gnu::noinline]] void chunk(uint64_t begin, Reg* outs, F f) {
  for (int k = 0; k < 4096; ++k) {
    const uint64_t x = begin + 4 * k;
    const uint32_t v[4] = {uint32_t(x), uint32_t(x + 1), uint32_t(x + 2), uint32_t(x + 3)};
    outs[k] = out(f(arg<T>(out(v))));
  }
}

template <class FN, class FP>
long sweep(uint32_t mode, uint64_t begin, uint64_t end, FN fn, FP fp, uint32_t* first, uint64_t* hash) {
  long fails = 0;
  std::vector<Reg> on(4096), op(4096);
  for (uint64_t x = begin; x < end; x += 4 * 4096) {
    N::setcsr(mode);
    chunk<N::f32x4>(x, on.data(), fn);
    for (const Reg& r : on) *hash = fnv(*hash, r.data(), 16);
    N::setcsr(0x1f80);
    P::setcsr(mode);
    chunk<P::f32x4>(x, op.data(), fp);
    P::setcsr(0x1f80);
    for (int k = 0; k < 4096; ++k)
      if (on[k] != op[k] && fails++ == 0) *first = uint32_t(x + 4 * k);
  }
  return fails;
}

template <class FN, class FP>
void exhaustive(const char* name, FN fn, FP fp) {
  const unsigned nt = 16;
  uint64_t h = 0xcbf29ce484222325ull;
  for (uint32_t mode : kModes) {
    std::vector<long> fails(nt);
    std::vector<uint32_t> first(nt);
    std::vector<uint64_t> hash(nt, 0xcbf29ce484222325ull);
    std::vector<std::thread> th;
    for (unsigned t = 0; t < nt; ++t)
      th.emplace_back([&, t] {
        const uint64_t span = (1ull << 32) / nt;
        fails[t] = sweep(mode, t * span, (t + 1) * span, fn, fp, &first[t], &hash[t]);
      });
    for (auto& t : th) t.join();
    long total = 0;
    for (unsigned t = 0; t < nt; ++t) {
      h = fnv(h, reinterpret_cast<const uint8_t*>(&hash[t]), 8);
      if (fails[t] && !total) std::printf("  %s mxcsr %04x: first mismatch at %08x\n", name, mode, first[t]);
      total += fails[t];
    }
    g_checks += 1ll << 30;
    if (total) std::printf("%s (all inputs) mxcsr %04x: %ld mismatching groups of 4\n", name, mode, total);
    g_fail += total;
  }
  ++g_ops;
  g_hash[std::string(name) + " (all inputs)"] = h;
}

}  // namespace

int main(int argc, char** argv) {
  const std::string flag = argc == 3 ? argv[1] : "", file = argc == 3 ? argv[2] : "";
  if (!(argc == 1 || (argc == 3 && (flag == "--write" || flag == "--check")))) {
    std::fprintf(stderr, "usage: simd_test [--write FILE | --check FILE]\n");
    return 2;
  }
  if (!TSE_SIMD_NATIVE && flag != "--check") {
    std::fprintf(stderr, "simd_test: without the native path only --check FILE tests anything\n");
    return 2;
  }
  Gen gen;
  std::vector<In> ins(1 << 16), few(1 << 10);
  for (In& in : ins) in = gen.make();
  for (In& in : few) in = gen.make();
  ops(ins, few);
  if (TSE_SIMD_NATIVE) high_registers(ins);
  plain<float>("plain float", ins);
  plain<double>("plain double", ins);

#define ALL(name)                                                                     \
  exhaustive(#name, [](N::f32x4 a) { return N::name(a); }, [](P::f32x4 a) { return P::name(a); })
#define ALLI(name, imm)                                                                \
  exhaustive(#name "<" #imm ">", [](N::f32x4 a) { return N::name<imm>(a); }, [](P::f32x4 a) { return P::name<imm>(a); })
  ALL(rcp_ps);
  ALL(rsqrt_ps);
  ALL(sqrt_ps);
  ALL(cvttps_epi32);
  ALLI(round_ps, 0);
  ALLI(round_ps, 1);
  ALLI(round_ps, 2);
  ALLI(round_ps, 3);
  exhaustive(
      "cvtepi32_ps", [](N::f32x4 a) { return N::cvtepi32_ps(N::castps_si128(a)); },
      [](P::f32x4 a) { return P::cvtepi32_ps(P::castps_si128(a)); });
  exhaustive(
      "cvtss_sd", [](N::f32x4 a) { return N::cvtss_sd(N::setzero_pd(), a); },
      [](P::f32x4 a) { return P::cvtss_sd(P::setzero_pd(), a); });
  exhaustive(
      "cvtss_si32", [](N::f32x4 a) { return N::set1_epi32(N::cvtss_si32(a)); },
      [](P::f32x4 a) { return P::set1_epi32(P::cvtss_si32(a)); });

  if (flag == "--write") {
    std::ofstream f(file);
    for (const auto& [name, h] : g_hash) f << std::hex << h << ' ' << name << '\n';
  }
  if (flag == "--check") {
    std::ifstream f(file);
    std::map<std::string, uint64_t> want;
    uint64_t h;
    std::string name;
    while (f >> std::hex >> h && std::getline(f >> std::ws, name)) want[name] = h;
    if (want.size() != g_hash.size()) {
      std::printf("%s has %zu ops, the test %zu\n", file.c_str(), want.size(), g_hash.size());
      ++g_fail;
    }
    for (const auto& [op, hash] : g_hash)
      if (want.count(op) == 0 || want[op] != hash) {
        std::printf("%s: outputs differ from %s\n", op.c_str(), file.c_str());
        ++g_fail;
      }
  }
  std::printf("simd: %d ops, %ld checks, %ld mismatches -> %s\n", g_ops, g_checks, g_fail, g_fail ? "FAIL" : "PASS");
  return g_fail ? 1 : 0;
}
