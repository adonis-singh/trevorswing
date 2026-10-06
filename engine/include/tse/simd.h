// Every x86 SIMD operation the engine and the MSM2 port use, in one place (nothing outside engine/src/render/vk*
// may assume x86). Each function is one SSE..SSE4.1 or FMA3 intrinsic, named after it (add_ps = _mm_add_ps, same argument
// order; immediates are template arguments: shuffle_ps<0x44>(a, b)), and gives that instruction's result. Code
// calls them through the global alias simd:: (simd::add_ps). tools/simd_rename.py converts _mm_* code.
//
// x86-64: the intrinsic itself. Elsewhere (or with TSE_SIMD_PORTABLE): portable C++ that reproduces the x86 result
// bit for bit: NaN operand order (src1's NaN, quieted, before src2's; invalid operations give 0xffc00000), min/max
// returning src2 for NaN or two zeros, the integer indefinite 0x80000000 of out-of-range conversions, MXCSR DAZ and
// FTZ, and rcpps / rsqrtps as measured on the Ryzen 9 9950X3D the recordings were made on (simd_tables.inc).
// The portable MXCSR keeps DAZ, FTZ and the masks; only round-to-nearest is supported and exception flags are not
// raised. The portable path needs the host in round-to-nearest, compiled without FMA contraction
// (-ffp-contract=off); setcsr puts DAZ and FTZ into the host FPU as well.
//
// The arithmetic (add, sub, mul, div and hadd, packed and scalar, float and double) is single strict instructions:
// LLVM keeps no NaN payload through its own float operations, so the compiler must neither swap their operands
// (NaN order) nor fold or rewrite them. {vex3} also stops LLVM's assembler from swapping the operands of add and
// mul to reach the 2-byte VEX encoding.
//
// tests/simd runs both paths on x86 over random and special inputs in both MXCSR modes and requires equal bits.
#pragma once
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <mutex>
#include <optional>
#include <type_traits>
#include <utility>

#if defined(__x86_64__)
#include <immintrin.h>
#endif
#if defined(__x86_64__) && !defined(TSE_SIMD_PORTABLE)
#define TSE_SIMD_NATIVE 1
#else
#define TSE_SIMD_NATIVE 0
#endif

namespace tse::simd {

// Physical RDTSC boundary for GTA's protected startup (54fac after self-decode).
// TSE_SIMD_PORTABLE changes arithmetic, not the host's physical counter. Other
// architectures expose unavailable until a checked counter contract exists.
inline std::optional<uint64_t> hardwareTimestampCounter() {
#if defined(__x86_64__)
  return __rdtsc();
#else
  return {};
#endif
}

// The streamer's full memory barrier (GTA 0x127987f); C++ keeps it portable across host architectures.
inline void mfence() { std::atomic_thread_fence(std::memory_order_seq_cst); }
// LOCK-prefixed read-modify-writes (XADD, CMPXCHG, XCHG with memory, ADD/SUB/AND/OR/XOR, BTS/BTR/BTC, INC/DEC; GTA
// a91950, MSM2's job counters 2c72c0c): atomic for every thread of the translated program. f(before) is the value
// written; the result is the value before. A naturally aligned operand is updated with the host's compare-exchange;
// a misaligned one (packed storage, a split lock) under one mutex shared by the misaligned updates of every width.
inline std::mutex& lockedScalarMutex() { static std::mutex mutex;return mutex; }
template<class T,class F>
inline T lockedUpdate(void* memory,F f) {
  static_assert(std::is_unsigned_v<T>);
  if(reinterpret_cast<uintptr_t>(memory)%sizeof(T)) {
    std::lock_guard lock(lockedScalarMutex());
    std::atomic_thread_fence(std::memory_order_seq_cst);
    T before;std::memcpy(&before,memory,sizeof before);
    const T after=T(f(before));std::memcpy(memory,&after,sizeof after);
    std::atomic_thread_fence(std::memory_order_seq_cst);
    return before;
  }
  T* p=static_cast<T*>(memory);
  T before=__atomic_load_n(p,__ATOMIC_SEQ_CST);
  while(!__atomic_compare_exchange_n(p,&before,T(f(before)),false,__ATOMIC_SEQ_CST,__ATOMIC_SEQ_CST)) {}
  return before;
}
template<class T>
inline T lockedAdd(void* memory,T delta) {return lockedUpdate<T>(memory,[delta](T a){return T(a+delta);});}
template<class T>
inline T lockedXchg(void* memory,T value) {return lockedUpdate<T>(memory,[value](T){return value;});}
// CMPXCHG: desired is written when the memory holds expected (otherwise its own value, as the locked instruction);
// the result is the value before, equal to expected when desired was written.
template<class T>
inline T lockedCmpxchg(void* memory,T expected,T desired) {
  return lockedUpdate<T>(memory,[expected,desired](T a){return a==expected?desired:a;});
}
// GTA 0x1279890 flushes completed read buffers before their callback; portable hosts use coherent RAM.
inline void clflush(const void* p) {
#if TSE_SIMD_NATIVE
  _mm_clflush(p);
#else
  (void)p;
  std::atomic_thread_fence(std::memory_order_seq_cst);
#endif
}

// Rounding immediates of round_ps / round_ss / round_sd.
inline constexpr int kRoundNearest = 0, kRoundFloor = 1, kRoundCeil = 2, kRoundTrunc = 3, kRoundCurrent = 4;

// The flags comiss / ucomiss / comisd / ucomisd set (they differ only in exceptions): unordered ZF PF CF, less CF,
// equal ZF, greater none.
struct Flags {
  bool zf, pf, cf;
};

namespace portable {

// CMPXCHG16B (GTA allocator1e9f0b3). LOCK CMPXCHG16B is the host's 16-byte compare-exchange (atomic for every thread
// of the translated program, as the scalar locked forms above); without LOCK the plain read-modify-write.
template <bool Locked = false>
inline bool cmpxchg16b(void* memory, uint64_t& low, uint64_t& high, uint64_t nextLow, uint64_t nextHigh) {
  if (reinterpret_cast<uintptr_t>(memory) & 15) std::abort();
  if constexpr (Locked) {
    bool equal;
    asm volatile("lock cmpxchg16b %1"
                 : "=@ccz"(equal), "+m"(*static_cast<unsigned __int128*>(memory)), "+a"(low), "+d"(high)
                 : "b"(nextLow), "c"(nextHigh)
                 : "memory");
    return equal;
  }
  uint64_t current[2];
  std::memcpy(current, memory, sizeof current);
  if (current[0] == low && current[1] == high) {
    const uint64_t next[2] = {nextLow, nextHigh};
    std::memcpy(memory, next, sizeof next);
    return true;
  }
  low = current[0];
  high = current[1];
  return false;
}

#include "tse/simd_tables.inc"

struct alignas(16) f32x4 {
  uint32_t u[4];
};
struct alignas(16) f64x2 {
  uint64_t u[2];
};
struct alignas(16) i32x4 {
  uint32_t u[4];
};

template <class To, class From>
inline To bits(From f) {
  static_assert(sizeof(To) == sizeof(From));
  To t;
  std::memcpy(&t, &f, sizeof t);
  return t;
}
template <class T, class V>
inline T lane(const V& v, int i) {
  T t;
  std::memcpy(&t, reinterpret_cast<const uint8_t*>(&v) + i * sizeof(T), sizeof t);
  return t;
}
template <class T, class V>
inline void setlane(V& v, int i, T t) {
  std::memcpy(reinterpret_cast<uint8_t*>(&v) + i * sizeof(T), &t, sizeof t);
}

inline thread_local uint32_t mxcsr = 0x1f80;
inline uint32_t getcsr() { return mxcsr; }
// setcsr also puts DAZ and FTZ into the host FPU, so plain float code flushes as it does on x86. On aarch64 that is
// FPCR FIZ (DAZ) and FZ (FTZ) with AH, which makes them flush after rounding like x86 and needs FEAT_AFP (Armv8.7,
// probed by reading AH back). The portable ops give the same bits with or without the host flushing.
inline void setcsr(uint32_t v) {
  if (v & 0x6000) std::abort();  // rounding control other than nearest
  mxcsr = v;
#if defined(__x86_64__)
  __builtin_ia32_ldmxcsr(v);
#elif defined(__aarch64__)
  const uint64_t ah = 1ull << 1, fiz = 1ull << 0, fz = 1ull << 24;
  uint64_t fpcr;
  __asm__ volatile("mrs %0, fpcr" : "=r"(fpcr));
  fpcr = (fpcr & ~(ah | fiz | fz)) | ah | (v & 0x40 ? fiz : 0) | (v & 0x8000 ? fz : 0);
  __asm__ volatile("msr fpcr, %0" ::"r"(fpcr));
  __asm__ volatile("mrs %0, fpcr" : "=r"(fpcr));
  if (!(fpcr & ah)) std::abort();  // no FEAT_AFP
#else
  if (v & 0x8040) std::abort();  // no host flush control
#endif
}

constexpr uint32_t kIndef32 = 0xffc00000u;
constexpr uint64_t kIndef64 = 0xfff8000000000000ull;
inline bool nan32(uint32_t x) { return (x & 0x7fffffffu) > 0x7f800000u; }
inline bool nan64(uint64_t x) { return (x & 0x7fffffffffffffffull) > 0x7ff0000000000000ull; }
inline uint32_t daz32(uint32_t x) { return (mxcsr & 0x40) && !(x & 0x7f800000u) ? x & 0x80000000u : x; }
inline uint64_t daz64(uint64_t x) {
  return (mxcsr & 0x40) && !(x & 0x7ff0000000000000ull) ? x & 0x8000000000000000ull : x;
}
// FTZ flushes a result that is tiny after rounding to the format's precision with an unbounded exponent (measured
// on the 9950X3D): every denormal result, and +-MIN when the exact value rounds below MIN. Only for +-MIN is
// below(), the operation recomputed 2^64 (float) or 2^512 (double) higher, consulted. Sums and differences are exact
// near MIN, so for them +-MIN is never tiny.
template <class Below>
inline uint32_t ftz32(uint32_t r, Below below) {
  const uint32_t m = r & 0x7fffffffu;
  if (!(mxcsr & 0x8000) || m == 0 || m > 0x00800000u) return r;
  return m < 0x00800000u || below() ? r & 0x80000000u : r;
}
template <class Below>
inline uint64_t ftz64(uint64_t r, Below below) {
  const uint64_t m = r & 0x7fffffffffffffffull;
  if (!(mxcsr & 0x8000) || m == 0 || m > 0x0010000000000000ull) return r;
  return m < 0x0010000000000000ull || below() ? r & 0x8000000000000000ull : r;
}
template <class T>
inline bool below_mul(T x, T y, T k, T min) {
  if (std::fabs(x) > std::fabs(y)) std::swap(x, y);
  return std::fabs(x * k * y) < min * k;
}
template <class T>
inline bool below_div(T x, T y, T k, T min) {
  return std::fabs(std::fabs(x) <= 1 ? x * k / y : x / (y / k)) < min * k;
}

enum Op { kAdd, kSub, kMul, kDiv };
inline uint32_t arith32(uint32_t a, uint32_t b, Op op) {
  a = daz32(a);
  b = daz32(b);
  if (nan32(a)) return a | 0x00400000u;
  if (nan32(b)) return b | 0x00400000u;
  const float x = bits<float>(a), y = bits<float>(b);
  const float f = op == kAdd ? x + y : op == kSub ? x - y : op == kMul ? x * y : x / y;
  const uint32_t r = bits<uint32_t>(f);
  if (nan32(r)) return kIndef32;
  return ftz32(r, [&] {
    return op == kMul ? below_mul(x, y, 0x1p64f, 0x1p-126f) : op == kDiv && below_div(x, y, 0x1p64f, 0x1p-126f);
  });
}
inline uint64_t arith64(uint64_t a, uint64_t b, Op op) {
  a = daz64(a);
  b = daz64(b);
  if (nan64(a)) return a | 0x0008000000000000ull;
  if (nan64(b)) return b | 0x0008000000000000ull;
  const double x = bits<double>(a), y = bits<double>(b);
  const double f = op == kAdd ? x + y : op == kSub ? x - y : op == kMul ? x * y : x / y;
  const uint64_t r = bits<uint64_t>(f);
  if (nan64(r)) return kIndef64;
  return ftz64(r, [&] {
    return op == kMul ? below_mul(x, y, 0x1p512, 0x1p-1022) : op == kDiv && below_div(x, y, 0x1p512, 0x1p-1022);
  });
}
inline uint32_t add32(uint32_t a, uint32_t b) { return arith32(a, b, kAdd); }
inline uint32_t sub32(uint32_t a, uint32_t b) { return arith32(a, b, kSub); }
inline uint32_t mul32(uint32_t a, uint32_t b) { return arith32(a, b, kMul); }
inline uint32_t div32(uint32_t a, uint32_t b) { return arith32(a, b, kDiv); }
// vfmadd231ps c, a, b: c + a*b with one rounding. NaN order: a, b, c.
inline uint32_t fma32(uint32_t a, uint32_t b, uint32_t c) {
  a = daz32(a);
  b = daz32(b);
  c = daz32(c);
  if (nan32(a)) return a | 0x00400000u;
  if (nan32(b)) return b | 0x00400000u;
  if (nan32(c)) return c | 0x00400000u;
  const float x = bits<float>(a), y = bits<float>(b), z = bits<float>(c);
  const uint32_t r = bits<uint32_t>(std::fma(x, y, z));
  if (nan32(r)) return kIndef32;
  return ftz32(r, [&] { return std::fabs(std::fma(x, y * 0x1p64f, z * 0x1p64f)) < 0x1p-62f; });
}
inline uint32_t min32(uint32_t a, uint32_t b) {
  a = daz32(a);
  b = daz32(b);
  return bits<float>(a) < bits<float>(b) ? a : b;
}
inline uint32_t max32(uint32_t a, uint32_t b) {
  a = daz32(a);
  b = daz32(b);
  return bits<float>(a) > bits<float>(b) ? a : b;
}
inline uint64_t min64(uint64_t a, uint64_t b) {
  a = daz64(a);
  b = daz64(b);
  return bits<double>(a) < bits<double>(b) ? a : b;
}
inline uint64_t max64(uint64_t a, uint64_t b) {
  a = daz64(a);
  b = daz64(b);
  return bits<double>(a) > bits<double>(b) ? a : b;
}
inline uint32_t sqrt32(uint32_t a) {
  a = daz32(a);
  if (nan32(a)) return a | 0x00400000u;
  if ((a & 0x80000000u) && (a & 0x7fffffffu)) return kIndef32;
  return bits<uint32_t>(std::sqrt(bits<float>(a)));
}
inline uint64_t sqrt64(uint64_t a) {
  a = daz64(a);
  if (nan64(a)) return a | 0x0008000000000000ull;
  if ((a & 0x8000000000000000ull) && (a & 0x7fffffffffffffffull)) return kIndef64;
  return bits<uint64_t>(std::sqrt(bits<double>(a)));
}
inline uint32_t rcp32(uint32_t x) {
  x = daz32(x);
  const uint32_t s = x & 0x80000000u, e = x >> 23 & 0xff, m = x & 0x7fffffu;
  if (e == 0xff) return m ? x | 0x00400000u : s;
  if (e == 0) return s | 0x7f800000u;
  const uint32_t t = kRcpTable[m >> 11];
  const int re = int(t >> 23 & 0xff) + 127 - int(e);
  return re <= 0 ? s : s | uint32_t(re) << 23 | (t & 0x7fffffu);
}
inline uint32_t rsqrt32(uint32_t x) {
  x = daz32(x);
  const uint32_t e = x >> 23 & 0xff, m = x & 0x7fffffu;
  if (nan32(x)) return x | 0x00400000u;
  if (!(x & 0x7fffffffu) || e == 0) return (x & 0x80000000u) | 0x7f800000u;
  if (x & 0x80000000u) return kIndef32;
  if (e == 0xff) return 0;
  const uint32_t t = kRsqrtTable[(e & 1) << 12 | m >> 11];
  const int k = (int(e) - (e & 1 ? 127 : 128)) / 2;
  return uint32_t(int(t >> 23 & 0xff) - k) << 23 | (t & 0x7fffffu);
}
template <class T>
inline T roundmode(T f, int imm) {
  switch ((imm & 4) ? 0 : imm & 3) {
    case 0: return std::nearbyint(f);
    case 1: return std::floor(f);
    case 2: return std::ceil(f);
    default: return std::trunc(f);
  }
}
inline uint32_t round32(uint32_t a, int imm) {
  a = daz32(a);
  return nan32(a) ? a | 0x00400000u : bits<uint32_t>(roundmode(bits<float>(a), imm));
}
inline uint64_t round64(uint64_t a, int imm) {
  a = daz64(a);
  return nan64(a) ? a | 0x0008000000000000ull : bits<uint64_t>(roundmode(bits<double>(a), imm));
}
inline uint64_t widen32(uint32_t a) {
  a = daz32(a);
  if (nan32(a)) return uint64_t(a & 0x80000000u) << 32 | 0x7ff8000000000000ull | uint64_t(a & 0x3fffffu) << 29;
  return bits<uint64_t>(double(bits<float>(a)));
}
inline uint32_t narrow64(uint64_t a) {
  a = daz64(a);
  if (nan64(a)) return uint32_t(a >> 32 & 0x80000000u) | 0x7fc00000u | uint32_t(a >> 29 & 0x3fffffu);
  const double x = bits<double>(a);
  return ftz32(bits<uint32_t>(float(x)), [&] { return std::fabs(float(x * 0x1p64)) < 0x1p-62f; });
}
template <class I>
inline I cvtt(uint32_t a) {
  const float f = bits<float>(daz32(a));
  constexpr float lim = -float(std::numeric_limits<I>::min());
  return f >= -lim && f < lim ? I(f) : std::numeric_limits<I>::min();
}
template <class I>
inline I cvtt64(uint64_t a) {
  const double f = bits<double>(daz64(a));
  constexpr double lim = -double(std::numeric_limits<I>::min());
  return f >= -lim && f < lim ? I(f) : std::numeric_limits<I>::min();
}
template <class I>
inline I cvtn(uint32_t a) {
  return cvtt<I>(bits<uint32_t>(std::nearbyint(bits<float>(daz32(a)))));
}
enum Cmp { kEq, kLt, kLe, kUnord, kNeq, kNlt, kNle, kOrd };
inline uint32_t cmp32(uint32_t a, uint32_t b, Cmp c) {
  a = daz32(a);
  b = daz32(b);
  const float x = bits<float>(a), y = bits<float>(b);
  const bool un = nan32(a) || nan32(b);
  bool r = false;
  switch (c) {
    case kEq: r = x == y; break;
    case kLt: r = x < y; break;
    case kLe: r = x <= y; break;
    case kUnord: r = un; break;
    case kNeq: r = !(x == y); break;
    case kNlt: r = !(x < y); break;
    case kNle: r = !(x <= y); break;
    case kOrd: r = !un; break;
  }
  return r ? 0xffffffffu : 0;
}
inline uint64_t cmp64(uint64_t a, uint64_t b, Cmp c) {
  a = daz64(a);
  b = daz64(b);
  const double x = bits<double>(a), y = bits<double>(b);
  const bool un = nan64(a) || nan64(b);
  bool r = false;
  switch (c) {
    case kEq: r = x == y; break;
    case kLt: r = x < y; break;
    case kLe: r = x <= y; break;
    case kUnord: r = un; break;
    case kNeq: r = !(x == y); break;
    case kNlt: r = !(x < y); break;
    case kNle: r = !(x <= y); break;
    case kOrd: r = !un; break;
  }
  return r ? ~0ull : 0;
}

template <class F>
inline f32x4 map_ps(f32x4 a, f32x4 b, F f) {
  return {{f(a.u[0], b.u[0]), f(a.u[1], b.u[1]), f(a.u[2], b.u[2]), f(a.u[3], b.u[3])}};
}
template <class F>
inline f32x4 map_ss(f32x4 a, f32x4 b, F f) {
  return {{f(a.u[0], b.u[0]), a.u[1], a.u[2], a.u[3]}};
}
template <class F>
inline f32x4 map1_ps(f32x4 a, F f) {
  return {{f(a.u[0]), f(a.u[1]), f(a.u[2]), f(a.u[3])}};
}

// ---- casts, loads, stores, sets ----
inline f32x4 castsi128_ps(i32x4 a) { return {{a.u[0], a.u[1], a.u[2], a.u[3]}}; }
inline i32x4 castps_si128(f32x4 a) { return {{a.u[0], a.u[1], a.u[2], a.u[3]}}; }
inline f64x2 castps_pd(f32x4 a) { return bits<f64x2>(a); }
inline f32x4 castpd_ps(f64x2 a) { return bits<f32x4>(a); }
inline float cvtss_f32(f32x4 a) { return bits<float>(a.u[0]); }
inline double cvtsd_f64(f64x2 a) { return bits<double>(a.u[0]); }
inline f32x4 load_ss(const float* p) { return {{lane<uint32_t>(*p, 0), 0, 0, 0}}; }
inline f64x2 load_sd(const double* p) { return {{lane<uint64_t>(*p, 0), 0}}; }
inline f64x2 loaddup_pd(const double* p) { return {{lane<uint64_t>(*p, 0), lane<uint64_t>(*p, 0)}}; }
inline f32x4 loadu_ps(const float* p) {
  f32x4 r;
  std::memcpy(&r, p, 16);
  return r;
}
inline f32x4 load_ps(const float* p) { return loadu_ps(p); }
inline i32x4 loadl_epi64(const void* p) {
  i32x4 r{};
  std::memcpy(&r, p, 8);
  return r;
}
inline f32x4 loadl_pi(f32x4 a, const void* p) {
  std::memcpy(&a.u[0], p, 8);
  return a;
}
inline f32x4 loadh_pi(f32x4 a, const void* p) {
  std::memcpy(&a.u[2], p, 8);
  return a;
}
inline void store_ss(float* p, f32x4 a) { std::memcpy(p, &a.u[0], 4); }
inline void store_sd(double* p, f64x2 a) { std::memcpy(p, &a.u[0], 8); }
inline void store_ps(float* p, f32x4 a) { std::memcpy(p, &a, 16); }
inline void storeu_ps(float* p, f32x4 a) { std::memcpy(p, &a, 16); }
inline void storel_pi(void* p, f32x4 a) { std::memcpy(p, &a.u[0], 8); }
inline void storeh_pi(void* p, f32x4 a) { std::memcpy(p, &a.u[2], 8); }
inline f32x4 set_ss(float a) { return {{bits<uint32_t>(a), 0, 0, 0}}; }
inline f32x4 set1_ps(float a) { return {{bits<uint32_t>(a), bits<uint32_t>(a), bits<uint32_t>(a), bits<uint32_t>(a)}}; }
inline f32x4 set_ps(float e3, float e2, float e1, float e0) {
  return {{bits<uint32_t>(e0), bits<uint32_t>(e1), bits<uint32_t>(e2), bits<uint32_t>(e3)}};
}
inline f32x4 setr_ps(float e0, float e1, float e2, float e3) { return set_ps(e3, e2, e1, e0); }
inline f32x4 setzero_ps() { return {}; }
inline f64x2 set_sd(double a) { return {{bits<uint64_t>(a), 0}}; }
inline f64x2 setzero_pd() { return {}; }
inline i32x4 setzero_si128() { return {}; }
inline i32x4 set1_epi32(int a) { return {{uint32_t(a), uint32_t(a), uint32_t(a), uint32_t(a)}}; }
inline i32x4 set_epi32(int e3, int e2, int e1, int e0) { return {{uint32_t(e0), uint32_t(e1), uint32_t(e2), uint32_t(e3)}}; }
inline i32x4 cvtsi32_si128(int a) { return {{uint32_t(a), 0, 0, 0}}; }
inline i32x4 cvtsi64_si128(int64_t a) { return {{uint32_t(a), uint32_t(uint64_t(a) >> 32), 0, 0}}; }
inline int cvtsi128_si32(i32x4 a) { return int(a.u[0]); }
inline int64_t cvtsi128_si64(i32x4 a) { return int64_t(uint64_t(a.u[1]) << 32 | a.u[0]); }

// ---- float arithmetic ----
inline f32x4 add_ps(f32x4 a, f32x4 b) { return map_ps(a, b, add32); }
inline f32x4 sub_ps(f32x4 a, f32x4 b) { return map_ps(a, b, sub32); }
inline f32x4 addsub_ps(f32x4 a, f32x4 b) {
  return {{sub32(a.u[0], b.u[0]), add32(a.u[1], b.u[1]), sub32(a.u[2], b.u[2]), add32(a.u[3], b.u[3])}};
}
inline f32x4 mul_ps(f32x4 a, f32x4 b) { return map_ps(a, b, mul32); }
inline f32x4 div_ps(f32x4 a, f32x4 b) { return map_ps(a, b, div32); }
inline f32x4 min_ps(f32x4 a, f32x4 b) { return map_ps(a, b, min32); }
inline f32x4 max_ps(f32x4 a, f32x4 b) { return map_ps(a, b, max32); }
inline f32x4 add_ss(f32x4 a, f32x4 b) { return map_ss(a, b, add32); }
inline f32x4 sub_ss(f32x4 a, f32x4 b) { return map_ss(a, b, sub32); }
inline f32x4 mul_ss(f32x4 a, f32x4 b) { return map_ss(a, b, mul32); }
inline f32x4 div_ss(f32x4 a, f32x4 b) { return map_ss(a, b, div32); }
inline f32x4 min_ss(f32x4 a, f32x4 b) { return map_ss(a, b, min32); }
inline f32x4 max_ss(f32x4 a, f32x4 b) { return map_ss(a, b, max32); }
inline f32x4 fmadd_ps(f32x4 a, f32x4 b, f32x4 c) {
  return {{fma32(a.u[0], b.u[0], c.u[0]), fma32(a.u[1], b.u[1], c.u[1]), fma32(a.u[2], b.u[2], c.u[2]),
           fma32(a.u[3], b.u[3], c.u[3])}};
}
inline f32x4 hadd_ps(f32x4 a, f32x4 b) {
  return {{add32(a.u[0], a.u[1]), add32(a.u[2], a.u[3]), add32(b.u[0], b.u[1]), add32(b.u[2], b.u[3])}};
}
inline f32x4 sqrt_ps(f32x4 a) { return map1_ps(a, sqrt32); }
inline f32x4 rcp_ps(f32x4 a) { return map1_ps(a, rcp32); }
inline f32x4 rsqrt_ps(f32x4 a) { return map1_ps(a, rsqrt32); }
inline f32x4 sqrt_ss(f32x4 a) { return {{sqrt32(a.u[0]), a.u[1], a.u[2], a.u[3]}}; }
inline f32x4 rcp_ss(f32x4 a) { return {{rcp32(a.u[0]), a.u[1], a.u[2], a.u[3]}}; }
inline f32x4 rsqrt_ss(f32x4 a) { return {{rsqrt32(a.u[0]), a.u[1], a.u[2], a.u[3]}}; }
inline f64x2 sqrt_sd(f64x2 a, f64x2 b) { return {{sqrt64(b.u[0]), a.u[1]}}; }
inline f64x2 sqrt_pd(f64x2 a) { return {{sqrt64(a.u[0]), sqrt64(a.u[1])}}; }
inline f64x2 sub_pd(f64x2 a, f64x2 b) { return {{arith64(a.u[0], b.u[0], kSub), arith64(a.u[1], b.u[1], kSub)}}; }
inline f64x2 add_pd(f64x2 a, f64x2 b) { return {{arith64(a.u[0], b.u[0], kAdd), arith64(a.u[1], b.u[1], kAdd)}}; }
inline f64x2 mul_pd(f64x2 a, f64x2 b) { return {{arith64(a.u[0], b.u[0], kMul), arith64(a.u[1], b.u[1], kMul)}}; }
inline f64x2 add_sd(f64x2 a, f64x2 b) { return {{arith64(a.u[0], b.u[0], kAdd), a.u[1]}}; }
inline f64x2 sub_sd(f64x2 a, f64x2 b) { return {{arith64(a.u[0], b.u[0], kSub), a.u[1]}}; }
inline f64x2 mul_sd(f64x2 a, f64x2 b) { return {{arith64(a.u[0], b.u[0], kMul), a.u[1]}}; }
inline f64x2 div_sd(f64x2 a, f64x2 b) { return {{arith64(a.u[0], b.u[0], kDiv), a.u[1]}}; }
inline f64x2 min_sd(f64x2 a, f64x2 b) { return {{min64(a.u[0], b.u[0]), a.u[1]}}; }
inline f64x2 max_sd(f64x2 a, f64x2 b) { return {{max64(a.u[0], b.u[0]), a.u[1]}}; }
template <int imm>
inline f32x4 round_ps(f32x4 a) {
  return map1_ps(a, [](uint32_t x) { return round32(x, imm); });
}
template <int imm>
inline f32x4 round_ss(f32x4 a, f32x4 b) {
  return {{round32(b.u[0], imm), a.u[1], a.u[2], a.u[3]}};
}
template <int imm>
inline f64x2 round_sd(f64x2 a, f64x2 b) {
  return {{round64(b.u[0], imm), a.u[1]}};
}

// ---- float compares ----
#define TSE_SIMD_CMP(name, c)                                                                                  \
  inline f32x4 cmp##name##_ps(f32x4 a, f32x4 b) {                                                              \
    return map_ps(a, b, [](uint32_t x, uint32_t y) { return cmp32(x, y, c); });                                \
  }                                                                                                            \
  inline f32x4 cmp##name##_ss(f32x4 a, f32x4 b) {                                                              \
    return map_ss(a, b, [](uint32_t x, uint32_t y) { return cmp32(x, y, c); });                                \
  }                                                                                                            \
  inline f64x2 cmp##name##_sd(f64x2 a, f64x2 b) { return {{cmp64(a.u[0], b.u[0], c), a.u[1]}}; }
TSE_SIMD_CMP(eq, kEq)
TSE_SIMD_CMP(lt, kLt)
TSE_SIMD_CMP(le, kLe)
TSE_SIMD_CMP(unord, kUnord)
TSE_SIMD_CMP(neq, kNeq)
TSE_SIMD_CMP(nlt, kNlt)
TSE_SIMD_CMP(nle, kNle)
TSE_SIMD_CMP(ord, kOrd)
#undef TSE_SIMD_CMP

// ---- conversions ----
inline f32x4 cvtsi32_ss(f32x4 a, int b) {
  a.u[0] = bits<uint32_t>(float(b));
  return a;
}
inline f32x4 cvtsi64_ss(f32x4 a, int64_t b) {
  a.u[0] = bits<uint32_t>(float(b));
  return a;
}
inline f64x2 cvtss_sd(f64x2 a, f32x4 b) { return {{widen32(b.u[0]), a.u[1]}}; }
inline f32x4 cvtpd_ps(f64x2 a) { return {{narrow64(a.u[0]), narrow64(a.u[1]), 0, 0}}; }
inline f64x2 cvtsi32_sd(f64x2 a, int b) { return {{bits<uint64_t>(double(b)), a.u[1]}}; }
inline f64x2 cvtsi64_sd(f64x2 a, int64_t b) { return {{bits<uint64_t>(double(b)), a.u[1]}}; }
inline f32x4 cvtsd_ss(f32x4 a, f64x2 b) { return {{narrow64(b.u[0]), a.u[1], a.u[2], a.u[3]}}; }
inline f64x2 cvtps_pd(f32x4 a) { return {{widen32(a.u[0]), widen32(a.u[1])}}; }
inline f64x2 cvtepi32_pd(i32x4 a) {
  return {{bits<uint64_t>(double(int32_t(a.u[0]))), bits<uint64_t>(double(int32_t(a.u[1])))}};
}
inline int cvttss_si32(f32x4 a) { return cvtt<int32_t>(a.u[0]); }
inline int64_t cvttss_si64(f32x4 a) { return cvtt<int64_t>(a.u[0]); }
inline int cvttsd_si32(f64x2 a) { return cvtt64<int32_t>(a.u[0]); }
inline int64_t cvttsd_si64(f64x2 a) { return cvtt64<int64_t>(a.u[0]); }
inline int cvtss_si32(f32x4 a) { return cvtn<int32_t>(a.u[0]); }
inline int64_t cvtss_si64(f32x4 a) { return cvtn<int64_t>(a.u[0]); }
inline i32x4 cvttpd_epi32(f64x2 a) {
  return {{uint32_t(cvtt64<int32_t>(a.u[0])), uint32_t(cvtt64<int32_t>(a.u[1])), 0, 0}};
}
inline i32x4 cvttps_epi32(f32x4 a) {
  return {{uint32_t(cvtt<int32_t>(a.u[0])), uint32_t(cvtt<int32_t>(a.u[1])), uint32_t(cvtt<int32_t>(a.u[2])),
           uint32_t(cvtt<int32_t>(a.u[3]))}};
}
inline i32x4 cvtps_epi32(f32x4 a) {
  return {{uint32_t(cvtn<int32_t>(a.u[0])), uint32_t(cvtn<int32_t>(a.u[1])), uint32_t(cvtn<int32_t>(a.u[2])),
           uint32_t(cvtn<int32_t>(a.u[3]))}};
}
inline f32x4 cvtepi32_ps(i32x4 a) {
  return map1_ps(bits<f32x4>(a), [](uint32_t x) { return bits<uint32_t>(float(int32_t(x))); });
}

// ---- bitwise, moves, shuffles ----
inline f32x4 and_ps(f32x4 a, f32x4 b) { return map_ps(a, b, [](uint32_t x, uint32_t y) { return x & y; }); }
inline f32x4 or_ps(f32x4 a, f32x4 b) { return map_ps(a, b, [](uint32_t x, uint32_t y) { return x | y; }); }
inline f32x4 xor_ps(f32x4 a, f32x4 b) { return map_ps(a, b, [](uint32_t x, uint32_t y) { return x ^ y; }); }
inline f32x4 andnot_ps(f32x4 a, f32x4 b) { return map_ps(a, b, [](uint32_t x, uint32_t y) { return ~x & y; }); }
inline i32x4 and_si128(i32x4 a, i32x4 b) { return castps_si128(and_ps(castsi128_ps(a), castsi128_ps(b))); }
inline i32x4 or_si128(i32x4 a, i32x4 b) { return castps_si128(or_ps(castsi128_ps(a), castsi128_ps(b))); }
inline i32x4 andnot_si128(i32x4 a, i32x4 b) { return castps_si128(andnot_ps(castsi128_ps(a), castsi128_ps(b))); }
inline f32x4 move_ss(f32x4 a, f32x4 b) { return {{b.u[0], a.u[1], a.u[2], a.u[3]}}; }
inline f64x2 move_sd(f64x2 a, f64x2 b) { return {{b.u[0], a.u[1]}}; }
inline i32x4 move_epi64(i32x4 a) { return {{a.u[0], a.u[1], 0, 0}}; }
inline f32x4 movehl_ps(f32x4 a, f32x4 b) { return {{b.u[2], b.u[3], a.u[2], a.u[3]}}; }
inline f32x4 movelh_ps(f32x4 a, f32x4 b) { return {{a.u[0], a.u[1], b.u[0], b.u[1]}}; }
inline f32x4 moveldup_ps(f32x4 a) { return {{a.u[0], a.u[0], a.u[2], a.u[2]}}; }
inline f32x4 movehdup_ps(f32x4 a) { return {{a.u[1], a.u[1], a.u[3], a.u[3]}}; }
inline f64x2 movedup_pd(f64x2 a) { return {{a.u[0], a.u[0]}}; }
inline f32x4 unpacklo_ps(f32x4 a, f32x4 b) { return {{a.u[0], b.u[0], a.u[1], b.u[1]}}; }
inline f32x4 unpackhi_ps(f32x4 a, f32x4 b) { return {{a.u[2], b.u[2], a.u[3], b.u[3]}}; }
inline f64x2 unpackhi_pd(f64x2 a, f64x2 b) { return {{a.u[1], b.u[1]}}; }
inline f64x2 unpacklo_pd(f64x2 a, f64x2 b) { return {{a.u[0], b.u[0]}}; }
template <int imm>
inline f64x2 shuffle_pd(f64x2 a, f64x2 b) {
  return {{a.u[imm & 1], b.u[imm >> 1 & 1]}};
}
inline i32x4 unpacklo_epi32(i32x4 a, i32x4 b) { return {{a.u[0], b.u[0], a.u[1], b.u[1]}}; }
inline i32x4 unpackhi_epi32(i32x4 a, i32x4 b) { return {{a.u[2], b.u[2], a.u[3], b.u[3]}}; }
inline i32x4 unpacklo_epi64(i32x4 a, i32x4 b) { return {{a.u[0], a.u[1], b.u[0], b.u[1]}}; }
inline i32x4 unpackhi_epi64(i32x4 a, i32x4 b) { return {{a.u[2], a.u[3], b.u[2], b.u[3]}}; }
template <class T>
inline i32x4 unpack_epi(i32x4 a, i32x4 b, int from) {
  i32x4 r;
  for (int i = 0; i < int(8 / sizeof(T)); ++i) {
    setlane<T>(r, 2 * i, lane<T>(a, from + i));
    setlane<T>(r, 2 * i + 1, lane<T>(b, from + i));
  }
  return r;
}
inline i32x4 unpacklo_epi8(i32x4 a, i32x4 b) { return unpack_epi<uint8_t>(a, b, 0); }
inline i32x4 unpackhi_epi8(i32x4 a, i32x4 b) { return unpack_epi<uint8_t>(a, b, 8); }
inline i32x4 unpacklo_epi16(i32x4 a, i32x4 b) { return unpack_epi<uint16_t>(a, b, 0); }
inline i32x4 unpackhi_epi16(i32x4 a, i32x4 b) { return unpack_epi<uint16_t>(a, b, 4); }
template <int imm>
inline f32x4 shuffle_ps(f32x4 a, f32x4 b) {
  return {{a.u[imm & 3], a.u[imm >> 2 & 3], b.u[imm >> 4 & 3], b.u[imm >> 6 & 3]}};
}
template <int imm>
inline i32x4 shuffle_epi32(i32x4 a) {
  return {{a.u[imm & 3], a.u[imm >> 2 & 3], a.u[imm >> 4 & 3], a.u[imm >> 6 & 3]}};
}
template <int imm>
inline i32x4 shufflelo_epi16(i32x4 a) {
  i32x4 r = a;
  for (int i = 0; i < 4; ++i) setlane<uint16_t>(r, i, lane<uint16_t>(a, imm >> (2 * i) & 3));
  return r;
}
template <int imm>
inline i32x4 shufflehi_epi16(i32x4 a) {
  i32x4 r = a;
  for (int i = 0; i < 4; ++i) setlane<uint16_t>(r, 4 + i, lane<uint16_t>(a, 4 + (imm >> (2 * i) & 3)));
  return r;
}
template <int imm>
inline f32x4 blend_ps(f32x4 a, f32x4 b) {
  return {{imm & 1 ? b.u[0] : a.u[0], imm & 2 ? b.u[1] : a.u[1], imm & 4 ? b.u[2] : a.u[2], imm & 8 ? b.u[3] : a.u[3]}};
}
template <int imm>
inline i32x4 blend_epi16(i32x4 a, i32x4 b) {
  i32x4 r;
  for (int i = 0; i < 8; ++i) setlane<uint16_t>(r, i, lane<uint16_t>(imm >> i & 1 ? b : a, i));
  return r;
}
inline f32x4 blendv_ps(f32x4 a, f32x4 b, f32x4 m) {
  return {{m.u[0] >> 31 ? b.u[0] : a.u[0], m.u[1] >> 31 ? b.u[1] : a.u[1], m.u[2] >> 31 ? b.u[2] : a.u[2],
           m.u[3] >> 31 ? b.u[3] : a.u[3]}};
}
inline f64x2 blendv_pd(f64x2 a, f64x2 b, f64x2 m) {
  return {{m.u[0] >> 63 ? b.u[0] : a.u[0], m.u[1] >> 63 ? b.u[1] : a.u[1]}};
}
inline i32x4 blendv_epi8(i32x4 a, i32x4 b, i32x4 m) {
  i32x4 r;
  for (int i = 0; i < 16; ++i) setlane<uint8_t>(r, i, lane<uint8_t>(lane<uint8_t>(m, i) >> 7 ? b : a, i));
  return r;
}
inline i32x4 shuffle_epi8(i32x4 a, i32x4 m) {
  i32x4 r;
  for (int i = 0; i < 16; ++i) {
    uint8_t k = lane<uint8_t>(m, i);
    setlane<uint8_t>(r, i, k >> 7 ? 0 : lane<uint8_t>(a, k & 15));
  }
  return r;
}
template <int imm>
inline f32x4 insert_ps(f32x4 a, f32x4 b) {
  f32x4 r = a;
  r.u[imm >> 4 & 3] = b.u[imm >> 6 & 3];
  for (int i = 0; i < 4; ++i)
    if (imm >> i & 1) r.u[i] = 0;
  return r;
}
template <int imm>
inline int extract_ps(f32x4 a) {
  return int(a.u[imm & 3]);
}
template <int imm>
inline i32x4 insert_epi8(i32x4 a, int v) {
  setlane<uint8_t>(a, imm & 15, uint8_t(v));
  return a;
}
template <int imm>
inline i32x4 insert_epi16(i32x4 a, int v) {
  setlane<uint16_t>(a, imm & 7, uint16_t(v));
  return a;
}
template <int imm>
inline i32x4 insert_epi32(i32x4 a, int v) {
  a.u[imm & 3] = uint32_t(v);
  return a;
}
template <int imm>
inline int extract_epi8(i32x4 a) {
  return lane<uint8_t>(a, imm & 15);
}
template <int imm>
inline int extract_epi16(i32x4 a) {
  return lane<uint16_t>(a, imm & 7);
}
template <int imm>
inline int extract_epi32(i32x4 a) {
  return int(a.u[imm & 3]);
}
template <int imm>
inline i32x4 alignr_epi8(i32x4 a, i32x4 b) {
  uint8_t c[32];
  std::memcpy(c, &b, 16);
  std::memcpy(c + 16, &a, 16);
  i32x4 r{};
  for (int i = 0; i < 16; ++i)
    if (imm + i < 32) setlane<uint8_t>(r, i, c[imm + i]);
  return r;
}
inline int movemask_ps(f32x4 a) { return int(a.u[0] >> 31 | (a.u[1] >> 31) << 1 | (a.u[2] >> 31) << 2 | (a.u[3] >> 31) << 3); }
inline int movemask_pd(f64x2 a) { return int(a.u[0] >> 63 | (a.u[1] >> 63) << 1); }
inline int movemask_epi8(i32x4 a) {
  int r = 0;
  for (int i = 0; i < 16; ++i) r |= (lane<uint8_t>(a, i) >> 7) << i;
  return r;
}
inline int testz_si128(i32x4 a, i32x4 b) { return !((a.u[0] & b.u[0]) | (a.u[1] & b.u[1]) | (a.u[2] & b.u[2]) | (a.u[3] & b.u[3])); }
inline int testc_si128(i32x4 a, i32x4 b) {
  return !((~a.u[0] & b.u[0]) | (~a.u[1] & b.u[1]) | (~a.u[2] & b.u[2]) | (~a.u[3] & b.u[3]));
}

// ---- integer lanes ----
template <class T, class F>
inline i32x4 map_epi(i32x4 a, i32x4 b, F f) {
  i32x4 r;
  for (int i = 0; i < int(16 / sizeof(T)); ++i) setlane<T>(r, i, T(f(lane<T>(a, i), lane<T>(b, i))));
  return r;
}
inline i32x4 add_epi8(i32x4 a, i32x4 b) { return map_epi<uint8_t>(a, b, [](uint8_t x, uint8_t y) { return x + y; }); }
inline i32x4 sub_epi8(i32x4 a, i32x4 b) { return map_epi<uint8_t>(a, b, [](uint8_t x, uint8_t y) { return x - y; }); }
inline i32x4 add_epi16(i32x4 a, i32x4 b) { return map_epi<uint16_t>(a, b, [](uint16_t x, uint16_t y) { return x + y; }); }
inline i32x4 add_epi32(i32x4 a, i32x4 b) { return map_epi<uint32_t>(a, b, [](uint32_t x, uint32_t y) { return x + y; }); }
inline i32x4 add_epi64(i32x4 a, i32x4 b) { return map_epi<uint64_t>(a, b, [](uint64_t x, uint64_t y) { return x + y; }); }
inline i32x4 sub_epi16(i32x4 a, i32x4 b) { return map_epi<uint16_t>(a, b, [](uint16_t x, uint16_t y) { return x - y; }); }
inline i32x4 sub_epi32(i32x4 a, i32x4 b) { return map_epi<uint32_t>(a, b, [](uint32_t x, uint32_t y) { return x - y; }); }
inline i32x4 sub_epi64(i32x4 a, i32x4 b) { return map_epi<uint64_t>(a, b, [](uint64_t x, uint64_t y) { return x - y; }); }
inline i32x4 mullo_epi32(i32x4 a, i32x4 b) { return map_epi<uint32_t>(a, b, [](uint32_t x, uint32_t y) { return x * y; }); }
inline i32x4 mul_epu32(i32x4 a, i32x4 b) {
  uint64_t r[2] = {uint64_t(a.u[0]) * b.u[0], uint64_t(a.u[2]) * b.u[2]};
  i32x4 o;
  std::memcpy(o.u, r, 16);
  return o;
}
template <class T>
inline i32x4 cmpeq_epi(i32x4 a, i32x4 b) {
  return map_epi<T>(a, b, [](T x, T y) { return x == y ? T(~T(0)) : T(0); });
}
template <class T>
inline i32x4 cmpgt_epi(i32x4 a, i32x4 b) {
  return map_epi<T>(a, b, [](T x, T y) { return x > y ? T(-1) : T(0); });
}
inline i32x4 cmpeq_epi8(i32x4 a, i32x4 b) { return cmpeq_epi<uint8_t>(a, b); }
inline i32x4 cmpeq_epi16(i32x4 a, i32x4 b) { return cmpeq_epi<uint16_t>(a, b); }
inline i32x4 cmpeq_epi32(i32x4 a, i32x4 b) { return cmpeq_epi<uint32_t>(a, b); }
inline i32x4 cmpeq_epi64(i32x4 a, i32x4 b) { return cmpeq_epi<uint64_t>(a, b); }
inline i32x4 cmpgt_epi8(i32x4 a, i32x4 b) { return cmpgt_epi<int8_t>(a, b); }
inline i32x4 cmpgt_epi16(i32x4 a, i32x4 b) { return cmpgt_epi<int16_t>(a, b); }
inline i32x4 cmpgt_epi32(i32x4 a, i32x4 b) { return cmpgt_epi<int32_t>(a, b); }
template <class T>
inline i32x4 min_epi(i32x4 a, i32x4 b) {
  return map_epi<T>(a, b, [](T x, T y) { return x < y ? x : y; });
}
template <class T>
inline i32x4 max_epi(i32x4 a, i32x4 b) {
  return map_epi<T>(a, b, [](T x, T y) { return x > y ? x : y; });
}
inline i32x4 min_epi16(i32x4 a, i32x4 b) { return min_epi<int16_t>(a, b); }
inline i32x4 max_epi16(i32x4 a, i32x4 b) { return max_epi<int16_t>(a, b); }
inline i32x4 min_epu16(i32x4 a, i32x4 b) { return min_epi<uint16_t>(a, b); }
inline i32x4 max_epu16(i32x4 a, i32x4 b) { return max_epi<uint16_t>(a, b); }
inline i32x4 max_epu8(i32x4 a, i32x4 b) { return max_epi<uint8_t>(a, b); }
inline i32x4 min_epi32(i32x4 a, i32x4 b) { return min_epi<int32_t>(a, b); }
inline i32x4 max_epi32(i32x4 a, i32x4 b) { return max_epi<int32_t>(a, b); }
inline i32x4 min_epu32(i32x4 a, i32x4 b) { return min_epi<uint32_t>(a, b); }
inline i32x4 max_epu32(i32x4 a, i32x4 b) { return max_epi<uint32_t>(a, b); }
template <class T, int n>
inline i32x4 shift_epi(i32x4 a, bool left) {
  i32x4 r{};
  if constexpr (n < int(sizeof(T) * 8))
    for (int i = 0; i < int(16 / sizeof(T)); ++i) setlane<T>(r, i, T(left ? T(lane<T>(a, i) << n) : T(lane<T>(a, i) >> n)));
  return r;
}
template <int n>
inline i32x4 slli_epi16(i32x4 a) {
  return shift_epi<uint16_t, n>(a, true);
}
template <int n>
inline i32x4 slli_epi32(i32x4 a) {
  return shift_epi<uint32_t, n>(a, true);
}
template <int n>
inline i32x4 slli_epi64(i32x4 a) {
  return shift_epi<uint64_t, n>(a, true);
}
template <int n>
inline i32x4 srli_epi16(i32x4 a) {
  return shift_epi<uint16_t, n>(a, false);
}
template <int n>
inline i32x4 srli_epi32(i32x4 a) {
  return shift_epi<uint32_t, n>(a, false);
}
template <int n>
inline i32x4 srli_epi64(i32x4 a) {
  return shift_epi<uint64_t, n>(a, false);
}
template <int n>
inline i32x4 slli_si128(i32x4 a) {
  i32x4 r{};
  for (int i = n; i < 16; ++i) setlane<uint8_t>(r, i, lane<uint8_t>(a, i - n));
  return r;
}
template <int n>
inline i32x4 srli_si128(i32x4 a) {
  i32x4 r{};
  for (int i = 0; i + n < 16; ++i) setlane<uint8_t>(r, i, lane<uint8_t>(a, i + n));
  return r;
}
template <int n>
inline i32x4 srai_epi16(i32x4 a) {
  i32x4 r;
  for (int i = 0; i < 8; ++i) setlane<int16_t>(r, i, int16_t(lane<int16_t>(a, i) >> (n > 15 ? 15 : n)));
  return r;
}
template <int n>
inline i32x4 srai_epi32(i32x4 a) {
  i32x4 r;
  for (int i = 0; i < 4; ++i) r.u[i] = uint32_t(int32_t(a.u[i]) >> (n > 31 ? 31 : n));
  return r;
}
template <class S, class D>
inline D sat(S x) {
  constexpr S lo = S(std::numeric_limits<D>::min()), hi = S(std::numeric_limits<D>::max());
  return D(x < lo ? lo : x > hi ? hi : x);
}
template <class S, class D>
inline i32x4 pack(i32x4 a, i32x4 b) {
  i32x4 r;
  constexpr int n = 16 / sizeof(S);
  for (int i = 0; i < n; ++i) {
    setlane<D>(r, i, sat<S, D>(lane<S>(a, i)));
    setlane<D>(r, n + i, sat<S, D>(lane<S>(b, i)));
  }
  return r;
}
inline i32x4 packs_epi16(i32x4 a, i32x4 b) { return pack<int16_t, int8_t>(a, b); }
inline i32x4 packs_epi32(i32x4 a, i32x4 b) { return pack<int32_t, int16_t>(a, b); }
inline i32x4 packus_epi16(i32x4 a, i32x4 b) { return pack<int16_t, uint8_t>(a, b); }
inline i32x4 packus_epi32(i32x4 a, i32x4 b) { return pack<int32_t, uint16_t>(a, b); }
template <class S, class D>
inline i32x4 widen_epi(i32x4 a) {
  i32x4 r;
  for (int i = 0; i < int(16 / sizeof(D)); ++i) setlane<D>(r, i, D(lane<S>(a, i)));
  return r;
}
inline i32x4 cvtepi8_epi32(i32x4 a) { return widen_epi<int8_t, int32_t>(a); }
inline i32x4 cvtepi16_epi32(i32x4 a) { return widen_epi<int16_t, int32_t>(a); }
inline i32x4 cvtepi32_epi64(i32x4 a) { return widen_epi<int32_t, int64_t>(a); }
inline i32x4 cvtepu8_epi32(i32x4 a) { return widen_epi<uint8_t, int32_t>(a); }
inline i32x4 cvtepu16_epi32(i32x4 a) { return widen_epi<uint16_t, int32_t>(a); }
inline i32x4 cvtepu8_epi64(i32x4 a) { return widen_epi<uint8_t, int64_t>(a); }
constexpr uint8_t gfMul(uint8_t a, uint8_t b) {
  uint8_t r = 0;
  for (; b; b >>= 1, a = uint8_t(a << 1 ^ (a & 0x80 ? 0x1b : 0)))
    if (b & 1) r ^= a;
  return r;
}
// AES S-box: the inverse in GF(2^8) (x^254), then the affine map
constexpr std::array<uint8_t, 256> aesSbox() {
  std::array<uint8_t, 256> s{};
  for (int x = 0; x < 256; ++x) {
    uint8_t inv = 1, p = uint8_t(x);
    for (int e = 254; e; e >>= 1, p = gfMul(p, p))
      if (e & 1) inv = gfMul(inv, p);
    if (x == 0) inv = 0;
    uint8_t r = 0x63;
    for (int k = 0; k < 5; ++k) r ^= uint8_t(inv << k | inv >> (8 - k));
    s[x] = r;
  }
  return s;
}
inline constexpr std::array<uint8_t, 256> kAesSbox = aesSbox();
// ShiftRows and SubBytes of the AES state a (byte r + 4c = row r, column c)
inline void aesShiftSub(i32x4 a, uint8_t* s) {
  for (int r = 0; r < 4; ++r)
    for (int c = 0; c < 4; ++c) s[r + 4 * c] = kAesSbox[lane<uint8_t>(a, r + 4 * ((c + r) & 3))];
}
// the last AES encryption round: ShiftRows, SubBytes, then the round key k
inline i32x4 aesenclast_si128(i32x4 a, i32x4 k) {
  uint8_t s[16];
  aesShiftSub(a, s);
  i32x4 out;
  for (int i = 0; i < 16; ++i) setlane<uint8_t>(out, i, uint8_t(s[i] ^ lane<uint8_t>(k, i)));
  return out;
}
// one AES encryption round: ShiftRows, SubBytes, MixColumns, then the round key k
inline i32x4 aesenc_si128(i32x4 a, i32x4 k) {
  uint8_t s[16];
  aesShiftSub(a, s);
  i32x4 out;
  for (int c = 0; c < 4; ++c) {
    const uint8_t* v = s + 4 * c;
    for (int r = 0; r < 4; ++r) {
      const uint8_t m = uint8_t(gfMul(v[r], 2) ^ gfMul(v[(r + 1) & 3], 3) ^ v[(r + 2) & 3] ^ v[(r + 3) & 3]);
      setlane<uint8_t>(out, r + 4 * c, uint8_t(m ^ lane<uint8_t>(k, r + 4 * c)));
    }
  }
  return out;
}
constexpr std::array<uint8_t, 256> aesInvSbox() {
  std::array<uint8_t, 256> s{};
  for (int x = 0; x < 256; ++x) s[kAesSbox[x]] = uint8_t(x);
  return s;
}
inline constexpr std::array<uint8_t, 256> kAesInvSbox = aesInvSbox();
// InvShiftRows and InvSubBytes of the AES state a
inline void aesInvShiftSub(i32x4 a, uint8_t* s) {
  for (int r = 0; r < 4; ++r)
    for (int c = 0; c < 4; ++c) s[r + 4 * c] = kAesInvSbox[lane<uint8_t>(a, r + 4 * ((c - r) & 3))];
}
// InvMixColumns of the state s into out, each byte xor k's
inline i32x4 aesInvMix(const uint8_t* s, i32x4 k) {
  i32x4 out;
  for (int c = 0; c < 4; ++c) {
    const uint8_t* v = s + 4 * c;
    for (int r = 0; r < 4; ++r) {
      const uint8_t m = uint8_t(gfMul(v[r], 14) ^ gfMul(v[(r + 1) & 3], 11) ^ gfMul(v[(r + 2) & 3], 13) ^
                                gfMul(v[(r + 3) & 3], 9));
      setlane<uint8_t>(out, r + 4 * c, uint8_t(m ^ lane<uint8_t>(k, r + 4 * c)));
    }
  }
  return out;
}
// one AES decryption round: InvShiftRows, InvSubBytes, InvMixColumns, then the round key k
inline i32x4 aesdec_si128(i32x4 a, i32x4 k) {
  uint8_t s[16];
  aesInvShiftSub(a, s);
  return aesInvMix(s, k);
}
// the last AES decryption round: InvShiftRows, InvSubBytes, then the round key k
inline i32x4 aesdeclast_si128(i32x4 a, i32x4 k) {
  uint8_t s[16];
  aesInvShiftSub(a, s);
  i32x4 out;
  for (int i = 0; i < 16; ++i) setlane<uint8_t>(out, i, uint8_t(s[i] ^ lane<uint8_t>(k, i)));
  return out;
}
// InvMixColumns of a (the decryption round keys from the encryption ones)
inline i32x4 aesimc_si128(i32x4 a) {
  uint8_t s[16];
  for (int i = 0; i < 16; ++i) s[i] = lane<uint8_t>(a, i);
  return aesInvMix(s, i32x4{});
}
// the key expansion step: SubWord of dwords 1 and 3, and each also rotated right by 8 and xor the round constant imm
template <int imm>
inline i32x4 aeskeygenassist_si128(i32x4 a) {
  auto sub = [](uint32_t w) {
    uint32_t r = 0;
    for (int b = 0; b < 4; ++b) r |= uint32_t(kAesSbox[(w >> 8 * b) & 0xff]) << 8 * b;
    return r;
  };
  const uint32_t x1 = sub(lane<uint32_t>(a, 1)), x3 = sub(lane<uint32_t>(a, 3)), rcon = uint32_t(imm & 0xff);
  return {{x1, (x1 >> 8 | x1 << 24) ^ rcon, x3, (x3 >> 8 | x3 << 24) ^ rcon}};
}
// carry-less product of the 64-bit lane imm & 1 of a and the lane imm >> 4 & 1 of b
template <int imm>
inline i32x4 clmulepi64_si128(i32x4 a, i32x4 b) {
  const uint64_t x = lane<uint64_t>(a, imm & 1), y = lane<uint64_t>(b, imm >> 4 & 1);
  uint64_t lo = 0, hi = 0;
  for (int k = 0; k < 64; ++k)
    if (y >> k & 1) {
      lo ^= x << k;
      if (k) hi ^= x >> (64 - k);
    }
  i32x4 r;
  setlane<uint64_t>(r, 0, lo);
  setlane<uint64_t>(r, 1, hi);
  return r;
}
inline i32x4 madd_epi16(i32x4 a, i32x4 b) {
  i32x4 r;
  for (int i = 0; i < 4; ++i)
    r.u[i] = uint32_t(int32_t(lane<int16_t>(a, 2 * i)) * lane<int16_t>(b, 2 * i)) +
             uint32_t(int32_t(lane<int16_t>(a, 2 * i + 1)) * lane<int16_t>(b, 2 * i + 1));
  return r;
}
inline i32x4 sad_epu8(i32x4 a, i32x4 b) {
  i32x4 r{};
  for (int h = 0; h < 2; ++h) {
    uint64_t s = 0;
    for (int i = 8 * h; i < 8 * h + 8; ++i) {
      int d = int(lane<uint8_t>(a, i)) - int(lane<uint8_t>(b, i));
      s += uint64_t(d < 0 ? -d : d);
    }
    setlane<uint64_t>(r, h, s);
  }
  return r;
}

// ---- strict scalars ----
inline float add_ss(float a, float b) { return bits<float>(add32(bits<uint32_t>(a), bits<uint32_t>(b))); }
inline float sub_ss(float a, float b) { return bits<float>(sub32(bits<uint32_t>(a), bits<uint32_t>(b))); }
inline float mul_ss(float a, float b) { return bits<float>(mul32(bits<uint32_t>(a), bits<uint32_t>(b))); }
inline float div_ss(float a, float b) { return bits<float>(div32(bits<uint32_t>(a), bits<uint32_t>(b))); }
inline float sqrt_ss(float a) { return bits<float>(sqrt32(bits<uint32_t>(a))); }
inline double add_sd(double a, double b) { return bits<double>(arith64(bits<uint64_t>(a), bits<uint64_t>(b), kAdd)); }
inline double sub_sd(double a, double b) { return bits<double>(arith64(bits<uint64_t>(a), bits<uint64_t>(b), kSub)); }
inline double mul_sd(double a, double b) { return bits<double>(arith64(bits<uint64_t>(a), bits<uint64_t>(b), kMul)); }
inline double div_sd(double a, double b) { return bits<double>(arith64(bits<uint64_t>(a), bits<uint64_t>(b), kDiv)); }
inline double sqrt_sd(double a) { return bits<double>(sqrt64(bits<uint64_t>(a))); }
inline float min_ss(float a, float b) { return bits<float>(min32(bits<uint32_t>(a), bits<uint32_t>(b))); }
inline float max_ss(float a, float b) { return bits<float>(max32(bits<uint32_t>(a), bits<uint32_t>(b))); }
inline double min_sd(double a, double b) { return bits<double>(min64(bits<uint64_t>(a), bits<uint64_t>(b))); }
inline double max_sd(double a, double b) { return bits<double>(max64(bits<uint64_t>(a), bits<uint64_t>(b))); }
inline double cvtss_sd(float a) { return bits<double>(widen32(bits<uint32_t>(a))); }
inline float cvtsd_ss(double a) { return bits<float>(narrow64(bits<uint64_t>(a))); }

inline Flags comi_ss(f32x4 a, f32x4 b) {
  const uint32_t x = daz32(a.u[0]), y = daz32(b.u[0]);
  const bool un = nan32(x) || nan32(y);
  return {un || bits<float>(x) == bits<float>(y), un, un || bits<float>(x) < bits<float>(y)};
}
inline Flags comi_sd(f64x2 a, f64x2 b) {
  const uint64_t x = daz64(a.u[0]), y = daz64(b.u[0]);
  const bool un = nan64(x) || nan64(y);
  return {un || bits<double>(x) == bits<double>(y), un, un || bits<double>(x) < bits<double>(y)};
}

}  // namespace portable

#if TSE_SIMD_NATIVE
namespace native {

template <bool Locked = false>
inline bool cmpxchg16b(void* memory, uint64_t& low, uint64_t& high, uint64_t nextLow, uint64_t nextHigh) {
  struct alignas(16) Words { uint64_t low, high; };
  bool equal;
  if constexpr (Locked)
    __asm__ volatile("lock cmpxchg16b %1" : "=@ccz"(equal), "+m"(*reinterpret_cast<Words*>(memory)),
                     "+a"(low), "+d"(high) : "b"(nextLow), "c"(nextHigh) : "memory");
  else
    __asm__ volatile("cmpxchg16b %1" : "=@ccz"(equal), "+m"(*reinterpret_cast<Words*>(memory)),
                     "+a"(low), "+d"(high) : "b"(nextLow), "c"(nextHigh) : "memory");
  return equal;
}

using f32x4 = __m128;
using f64x2 = __m128d;
using i32x4 = __m128i;
#define TSE_SIMD_INLINE [[gnu::always_inline]] inline

TSE_SIMD_INLINE uint32_t getcsr() { return _mm_getcsr(); }
TSE_SIMD_INLINE void setcsr(uint32_t v) { _mm_setcsr(v); }

// One-to-one wrappers: name(args) = _mm_name(args).
#define TSE_SIMD_0(R, name) \
  TSE_SIMD_INLINE R name() { return _mm_##name(); }
#define TSE_SIMD_1(R, name, A) \
  TSE_SIMD_INLINE R name(A a) { return _mm_##name(a); }
#define TSE_SIMD_2(R, name, A, B) \
  TSE_SIMD_INLINE R name(A a, B b) { return _mm_##name(a, b); }
#define TSE_SIMD_3(R, name, A, B, C) \
  TSE_SIMD_INLINE R name(A a, B b, C c) { return _mm_##name(a, b, c); }
#define TSE_SIMD_4(R, name, A, B, C, D) \
  TSE_SIMD_INLINE R name(A a, B b, C c, D d) { return _mm_##name(a, b, c, d); }
#define TSE_SIMD_I1(R, name, A) \
  template <int imm>            \
  TSE_SIMD_INLINE R name(A a) { \
    return _mm_##name(a, imm);  \
  }
#define TSE_SIMD_I2(R, name, A, B)   \
  template <int imm>                 \
  TSE_SIMD_INLINE R name(A a, B b) { \
    return _mm_##name(a, b, imm);    \
  }

TSE_SIMD_1(f32x4, castsi128_ps, i32x4)
TSE_SIMD_1(i32x4, castps_si128, f32x4)
TSE_SIMD_1(f64x2, castps_pd, f32x4)
TSE_SIMD_1(f32x4, castpd_ps, f64x2)
TSE_SIMD_1(float, cvtss_f32, f32x4)
TSE_SIMD_1(double, cvtsd_f64, f64x2)
TSE_SIMD_1(f32x4, load_ss, const float*)
TSE_SIMD_1(f64x2, load_sd, const double*)
TSE_SIMD_1(f64x2, loaddup_pd, const double*)
TSE_SIMD_1(f32x4, load_ps, const float*)
TSE_SIMD_1(f32x4, loadu_ps, const float*)
TSE_SIMD_INLINE i32x4 loadl_epi64(const void* p) { return _mm_loadl_epi64(static_cast<const __m128i*>(p)); }
TSE_SIMD_INLINE f32x4 loadl_pi(f32x4 a, const void* p) { return _mm_loadl_pi(a, static_cast<const __m64*>(p)); }
TSE_SIMD_INLINE f32x4 loadh_pi(f32x4 a, const void* p) { return _mm_loadh_pi(a, static_cast<const __m64*>(p)); }
TSE_SIMD_2(void, store_ss, float*, f32x4)
TSE_SIMD_2(void, store_sd, double*, f64x2)
TSE_SIMD_2(void, store_ps, float*, f32x4)
TSE_SIMD_2(void, storeu_ps, float*, f32x4)
TSE_SIMD_INLINE void storel_pi(void* p, f32x4 a) { _mm_storel_pi(static_cast<__m64*>(p), a); }
TSE_SIMD_INLINE void storeh_pi(void* p, f32x4 a) { _mm_storeh_pi(static_cast<__m64*>(p), a); }
TSE_SIMD_1(f32x4, set_ss, float)
TSE_SIMD_1(f32x4, set1_ps, float)
TSE_SIMD_4(f32x4, set_ps, float, float, float, float)
TSE_SIMD_4(f32x4, setr_ps, float, float, float, float)
TSE_SIMD_0(f32x4, setzero_ps)
TSE_SIMD_1(f64x2, set_sd, double)
TSE_SIMD_0(f64x2, setzero_pd)
TSE_SIMD_0(i32x4, setzero_si128)
TSE_SIMD_1(i32x4, set1_epi32, int)
TSE_SIMD_4(i32x4, set_epi32, int, int, int, int)
TSE_SIMD_1(i32x4, cvtsi32_si128, int)
TSE_SIMD_1(i32x4, cvtsi64_si128, int64_t)
TSE_SIMD_1(int, cvtsi128_si32, i32x4)
TSE_SIMD_1(int64_t, cvtsi128_si64, i32x4)

TSE_SIMD_2(f32x4, min_ps, f32x4, f32x4)
TSE_SIMD_2(f32x4, max_ps, f32x4, f32x4)
TSE_SIMD_2(f32x4, min_ss, f32x4, f32x4)
TSE_SIMD_2(f32x4, max_ss, f32x4, f32x4)
TSE_SIMD_2(f64x2, min_sd, f64x2, f64x2)
TSE_SIMD_2(f64x2, max_sd, f64x2, f64x2)
TSE_SIMD_1(f32x4, sqrt_ps, f32x4)
TSE_SIMD_1(f32x4, rcp_ps, f32x4)
TSE_SIMD_1(f32x4, rsqrt_ps, f32x4)
TSE_SIMD_1(f32x4, sqrt_ss, f32x4)
TSE_SIMD_1(f32x4, rcp_ss, f32x4)
TSE_SIMD_1(f32x4, rsqrt_ss, f32x4)
TSE_SIMD_2(f64x2, sqrt_sd, f64x2, f64x2)
TSE_SIMD_1(f64x2, sqrt_pd, f64x2)
TSE_SIMD_I1(f32x4, round_ps, f32x4)
TSE_SIMD_I2(f32x4, round_ss, f32x4, f32x4)
TSE_SIMD_I2(f64x2, round_sd, f64x2, f64x2)

#define TSE_SIMD_CMP(name)                    \
  TSE_SIMD_2(f32x4, cmp##name##_ps, f32x4, f32x4) \
  TSE_SIMD_2(f32x4, cmp##name##_ss, f32x4, f32x4) \
  TSE_SIMD_2(f64x2, cmp##name##_sd, f64x2, f64x2)
TSE_SIMD_CMP(eq)
TSE_SIMD_CMP(lt)
TSE_SIMD_CMP(le)
TSE_SIMD_CMP(unord)
TSE_SIMD_CMP(neq)
TSE_SIMD_CMP(nlt)
TSE_SIMD_CMP(nle)
TSE_SIMD_CMP(ord)
#undef TSE_SIMD_CMP

TSE_SIMD_2(f32x4, cvtsi32_ss, f32x4, int)
TSE_SIMD_2(f32x4, cvtsi64_ss, f32x4, int64_t)
TSE_SIMD_2(f64x2, cvtss_sd, f64x2, f32x4)
TSE_SIMD_1(f32x4, cvtpd_ps, f64x2)
TSE_SIMD_2(f64x2, cvtsi32_sd, f64x2, int)
TSE_SIMD_2(f64x2, cvtsi64_sd, f64x2, int64_t)
TSE_SIMD_2(f32x4, cvtsd_ss, f32x4, f64x2)
TSE_SIMD_1(f64x2, cvtps_pd, f32x4)
TSE_SIMD_1(f64x2, cvtepi32_pd, i32x4)
TSE_SIMD_1(int, cvttss_si32, f32x4)
TSE_SIMD_1(int64_t, cvttss_si64, f32x4)
TSE_SIMD_1(int, cvttsd_si32, f64x2)
TSE_SIMD_1(int64_t, cvttsd_si64, f64x2)
TSE_SIMD_1(int, cvtss_si32, f32x4)
TSE_SIMD_1(int64_t, cvtss_si64, f32x4)
TSE_SIMD_1(i32x4, cvttpd_epi32, f64x2)
TSE_SIMD_1(i32x4, cvttps_epi32, f32x4)
TSE_SIMD_1(i32x4, cvtps_epi32, f32x4)
TSE_SIMD_1(f32x4, cvtepi32_ps, i32x4)

TSE_SIMD_2(f32x4, and_ps, f32x4, f32x4)
TSE_SIMD_2(f32x4, or_ps, f32x4, f32x4)
TSE_SIMD_2(f32x4, xor_ps, f32x4, f32x4)
TSE_SIMD_2(f32x4, andnot_ps, f32x4, f32x4)
TSE_SIMD_2(i32x4, and_si128, i32x4, i32x4)
TSE_SIMD_2(i32x4, or_si128, i32x4, i32x4)
TSE_SIMD_2(i32x4, andnot_si128, i32x4, i32x4)
TSE_SIMD_2(f32x4, move_ss, f32x4, f32x4)
TSE_SIMD_2(f64x2, move_sd, f64x2, f64x2)
TSE_SIMD_1(i32x4, move_epi64, i32x4)
TSE_SIMD_2(f32x4, movehl_ps, f32x4, f32x4)
TSE_SIMD_2(f32x4, movelh_ps, f32x4, f32x4)
TSE_SIMD_1(f32x4, moveldup_ps, f32x4)
TSE_SIMD_1(f32x4, movehdup_ps, f32x4)
TSE_SIMD_1(f64x2, movedup_pd, f64x2)
TSE_SIMD_2(f32x4, unpacklo_ps, f32x4, f32x4)
TSE_SIMD_2(f32x4, unpackhi_ps, f32x4, f32x4)
TSE_SIMD_2(f64x2, unpackhi_pd, f64x2, f64x2)
TSE_SIMD_2(f64x2, unpacklo_pd, f64x2, f64x2)
TSE_SIMD_I2(f64x2, shuffle_pd, f64x2, f64x2)
TSE_SIMD_2(i32x4, unpacklo_epi32, i32x4, i32x4)
TSE_SIMD_2(i32x4, unpackhi_epi32, i32x4, i32x4)
TSE_SIMD_2(i32x4, unpacklo_epi64, i32x4, i32x4)
TSE_SIMD_2(i32x4, unpacklo_epi8, i32x4, i32x4)
TSE_SIMD_2(i32x4, unpackhi_epi8, i32x4, i32x4)
TSE_SIMD_2(i32x4, unpacklo_epi16, i32x4, i32x4)
TSE_SIMD_2(i32x4, unpackhi_epi16, i32x4, i32x4)
TSE_SIMD_2(i32x4, unpackhi_epi64, i32x4, i32x4)
TSE_SIMD_I2(f32x4, shuffle_ps, f32x4, f32x4)
TSE_SIMD_I1(i32x4, shuffle_epi32, i32x4)
TSE_SIMD_I1(i32x4, shufflelo_epi16, i32x4)
TSE_SIMD_I1(i32x4, shufflehi_epi16, i32x4)
TSE_SIMD_I2(f32x4, blend_ps, f32x4, f32x4)
TSE_SIMD_I2(i32x4, blend_epi16, i32x4, i32x4)
TSE_SIMD_3(f32x4, blendv_ps, f32x4, f32x4, f32x4)
TSE_SIMD_3(f64x2, blendv_pd, f64x2, f64x2, f64x2)
TSE_SIMD_3(i32x4, blendv_epi8, i32x4, i32x4, i32x4)
TSE_SIMD_2(i32x4, shuffle_epi8, i32x4, i32x4)
TSE_SIMD_I2(f32x4, insert_ps, f32x4, f32x4)
TSE_SIMD_I1(int, extract_ps, f32x4)
TSE_SIMD_I2(i32x4, insert_epi8, i32x4, int)
TSE_SIMD_I2(i32x4, insert_epi16, i32x4, int)
TSE_SIMD_I2(i32x4, insert_epi32, i32x4, int)
TSE_SIMD_I1(int, extract_epi8, i32x4)
TSE_SIMD_I1(int, extract_epi16, i32x4)
TSE_SIMD_I1(int, extract_epi32, i32x4)
TSE_SIMD_I2(i32x4, alignr_epi8, i32x4, i32x4)
TSE_SIMD_1(int, movemask_ps, f32x4)
TSE_SIMD_1(int, movemask_pd, f64x2)
TSE_SIMD_1(int, movemask_epi8, i32x4)
TSE_SIMD_2(int, testz_si128, i32x4, i32x4)
TSE_SIMD_2(int, testc_si128, i32x4, i32x4)

TSE_SIMD_2(i32x4, add_epi8, i32x4, i32x4)
TSE_SIMD_2(i32x4, sub_epi8, i32x4, i32x4)
TSE_SIMD_2(i32x4, add_epi16, i32x4, i32x4)
TSE_SIMD_2(i32x4, add_epi32, i32x4, i32x4)
TSE_SIMD_2(i32x4, add_epi64, i32x4, i32x4)
TSE_SIMD_2(i32x4, sub_epi16, i32x4, i32x4)
TSE_SIMD_2(i32x4, sub_epi32, i32x4, i32x4)
TSE_SIMD_2(i32x4, sub_epi64, i32x4, i32x4)
TSE_SIMD_2(i32x4, mullo_epi32, i32x4, i32x4)
TSE_SIMD_2(i32x4, mul_epu32, i32x4, i32x4)
TSE_SIMD_2(i32x4, cmpeq_epi8, i32x4, i32x4)
TSE_SIMD_2(i32x4, cmpeq_epi16, i32x4, i32x4)
TSE_SIMD_2(i32x4, cmpeq_epi32, i32x4, i32x4)
TSE_SIMD_2(i32x4, cmpeq_epi64, i32x4, i32x4)
TSE_SIMD_2(i32x4, cmpgt_epi8, i32x4, i32x4)
TSE_SIMD_2(i32x4, cmpgt_epi16, i32x4, i32x4)
TSE_SIMD_2(i32x4, cmpgt_epi32, i32x4, i32x4)
TSE_SIMD_2(i32x4, min_epi16, i32x4, i32x4)
TSE_SIMD_2(i32x4, max_epi16, i32x4, i32x4)
TSE_SIMD_2(i32x4, min_epu16, i32x4, i32x4)
TSE_SIMD_2(i32x4, max_epu16, i32x4, i32x4)
TSE_SIMD_2(i32x4, max_epu8, i32x4, i32x4)
TSE_SIMD_2(i32x4, min_epi32, i32x4, i32x4)
TSE_SIMD_2(i32x4, max_epi32, i32x4, i32x4)
TSE_SIMD_2(i32x4, min_epu32, i32x4, i32x4)
TSE_SIMD_2(i32x4, max_epu32, i32x4, i32x4)
TSE_SIMD_I1(i32x4, slli_epi16, i32x4)
TSE_SIMD_I1(i32x4, slli_epi32, i32x4)
TSE_SIMD_I1(i32x4, slli_epi64, i32x4)
TSE_SIMD_I1(i32x4, srli_epi16, i32x4)
TSE_SIMD_I1(i32x4, srli_epi32, i32x4)
TSE_SIMD_I1(i32x4, srli_epi64, i32x4)
TSE_SIMD_I1(i32x4, srai_epi16, i32x4)
TSE_SIMD_I1(i32x4, srai_epi32, i32x4)
TSE_SIMD_I1(i32x4, slli_si128, i32x4)
TSE_SIMD_I1(i32x4, srli_si128, i32x4)
TSE_SIMD_2(i32x4, packs_epi16, i32x4, i32x4)
TSE_SIMD_2(i32x4, packs_epi32, i32x4, i32x4)
TSE_SIMD_2(i32x4, packus_epi16, i32x4, i32x4)
TSE_SIMD_2(i32x4, packus_epi32, i32x4, i32x4)
TSE_SIMD_1(i32x4, cvtepi8_epi32, i32x4)
TSE_SIMD_1(i32x4, cvtepi16_epi32, i32x4)
TSE_SIMD_1(i32x4, cvtepi32_epi64, i32x4)
TSE_SIMD_1(i32x4, cvtepu8_epi32, i32x4)
TSE_SIMD_1(i32x4, cvtepu16_epi32, i32x4)
TSE_SIMD_1(i32x4, cvtepu8_epi64, i32x4)
TSE_SIMD_2(i32x4, madd_epi16, i32x4, i32x4)
TSE_SIMD_2(i32x4, sad_epu8, i32x4, i32x4)

// AES-NI is not in the baseline the engine compiles for, so this one is a call, not inlined
[[gnu::target("aes")]] inline i32x4 aesenc_si128(i32x4 a, i32x4 k) { return _mm_aesenc_si128(a, k); }
[[gnu::target("aes")]] inline i32x4 aesenclast_si128(i32x4 a, i32x4 k) { return _mm_aesenclast_si128(a, k); }
[[gnu::target("aes")]] inline i32x4 aesdec_si128(i32x4 a, i32x4 k) { return _mm_aesdec_si128(a, k); }
[[gnu::target("aes")]] inline i32x4 aesdeclast_si128(i32x4 a, i32x4 k) { return _mm_aesdeclast_si128(a, k); }
[[gnu::target("aes")]] inline i32x4 aesimc_si128(i32x4 a) { return _mm_aesimc_si128(a); }
template <int imm>
[[gnu::target("aes")]] inline i32x4 aeskeygenassist_si128(i32x4 a) { return _mm_aeskeygenassist_si128(a, imm); }
template <int imm>
[[gnu::target("pclmul")]] inline i32x4 clmulepi64_si128(i32x4 a, i32x4 b) { return _mm_clmulepi64_si128(a, b, imm); }

#undef TSE_SIMD_0
#undef TSE_SIMD_1
#undef TSE_SIMD_2
#undef TSE_SIMD_3
#undef TSE_SIMD_4
#undef TSE_SIMD_I1
#undef TSE_SIMD_I2

#define TSE_SIMD_STRICT(T, name, ins)                         \
  TSE_SIMD_INLINE T name(T a, T b) {                          \
    T r;                                                      \
    __asm__("%{vex3%} " ins " %2, %1, %0" : "=x"(r) : "x"(a), "x"(b)); \
    return r;                                                 \
  }
TSE_SIMD_STRICT(float, add_ss, "vaddss")
TSE_SIMD_STRICT(float, sub_ss, "vsubss")
TSE_SIMD_STRICT(float, mul_ss, "vmulss")
TSE_SIMD_STRICT(float, div_ss, "vdivss")
TSE_SIMD_STRICT(double, add_sd, "vaddsd")
TSE_SIMD_STRICT(double, sub_sd, "vsubsd")
TSE_SIMD_STRICT(double, mul_sd, "vmulsd")
TSE_SIMD_STRICT(double, div_sd, "vdivsd")
TSE_SIMD_STRICT(f32x4, add_ps, "vaddps")
TSE_SIMD_STRICT(f32x4, mul_ps, "vmulps")
TSE_SIMD_STRICT(f32x4, add_ss, "vaddss")
TSE_SIMD_STRICT(f32x4, mul_ss, "vmulss")
TSE_SIMD_STRICT(f64x2, add_pd, "vaddpd")
TSE_SIMD_STRICT(f64x2, mul_pd, "vmulpd")
TSE_SIMD_STRICT(f64x2, add_sd, "vaddsd")
TSE_SIMD_STRICT(f64x2, mul_sd, "vmulsd")
TSE_SIMD_STRICT(f32x4, sub_ps, "vsubps")
TSE_SIMD_STRICT(f32x4, addsub_ps, "vaddsubps")
TSE_SIMD_STRICT(f32x4, div_ps, "vdivps")
TSE_SIMD_STRICT(f32x4, sub_ss, "vsubss")
TSE_SIMD_STRICT(f32x4, div_ss, "vdivss")
TSE_SIMD_STRICT(f32x4, hadd_ps, "vhaddps")
TSE_SIMD_STRICT(f64x2, sub_pd, "vsubpd")
TSE_SIMD_STRICT(f64x2, sub_sd, "vsubsd")
TSE_SIMD_STRICT(f64x2, div_sd, "vdivsd")
#undef TSE_SIMD_STRICT
TSE_SIMD_INLINE f32x4 fmadd_ps(f32x4 a, f32x4 b, f32x4 c) {
  __asm__("vfmadd231ps %2, %1, %0" : "+x"(c) : "x"(a), "x"(b));
  return c;
}
TSE_SIMD_INLINE float sqrt_ss(float a) {
  float r;
  __asm__("vsqrtss %1, %1, %0" : "=x"(r) : "x"(a));
  return r;
}
TSE_SIMD_INLINE double sqrt_sd(double a) {
  double r;
  __asm__("vsqrtsd %1, %1, %0" : "=x"(r) : "x"(a));
  return r;
}
// vminss / vmaxss / vminsd / vmaxsd: src2 for NaN or two zeros, DAZ applied (a plain a < b ? a : b may compile to a
// compare and blend that returns a denormal unflushed).
TSE_SIMD_INLINE float min_ss(float a, float b) {
  float r;
  __asm__("vminss %2, %1, %0" : "=x"(r) : "x"(a), "x"(b));
  return r;
}
TSE_SIMD_INLINE float max_ss(float a, float b) {
  float r;
  __asm__("vmaxss %2, %1, %0" : "=x"(r) : "x"(a), "x"(b));
  return r;
}
TSE_SIMD_INLINE double min_sd(double a, double b) {
  double r;
  __asm__("vminsd %2, %1, %0" : "=x"(r) : "x"(a), "x"(b));
  return r;
}
TSE_SIMD_INLINE double max_sd(double a, double b) {
  double r;
  __asm__("vmaxsd %2, %1, %0" : "=x"(r) : "x"(a), "x"(b));
  return r;
}
TSE_SIMD_INLINE double cvtss_sd(float a) {
  double r;
  __asm__("vcvtss2sd %1, %1, %0" : "=x"(r) : "x"(a));
  return r;
}
TSE_SIMD_INLINE float cvtsd_ss(double a) {
  float r;
  __asm__("vcvtsd2ss %1, %1, %0" : "=x"(r) : "x"(a));
  return r;
}
TSE_SIMD_INLINE Flags comi_ss(f32x4 a, f32x4 b) {
  Flags f;
  __asm__("vucomiss %4, %3\n\tsetz %0\n\tsetp %1\n\tsetc %2" : "=q"(f.zf), "=q"(f.pf), "=q"(f.cf) : "x"(a), "x"(b) : "cc");
  return f;
}
TSE_SIMD_INLINE Flags comi_sd(f64x2 a, f64x2 b) {
  Flags f;
  __asm__("vucomisd %4, %3\n\tsetz %0\n\tsetp %1\n\tsetc %2" : "=q"(f.zf), "=q"(f.pf), "=q"(f.cf) : "x"(a), "x"(b) : "cc");
  return f;
}
#undef TSE_SIMD_INLINE

}  // namespace native
using namespace native;
#else
using namespace portable;
#endif

}  // namespace tse::simd

namespace simd = tse::simd;
