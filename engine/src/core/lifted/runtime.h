// Runtime of the engine/tools/lift.py translations (include before the .inc files, inside the namespace that
// holds them). Every memory access of translated code goes through P(). In the engine build P is the identity.
// With TSE_LIFT_REPLAY (replay tests) it maps GTA addresses to recorded copies of GTA memory and passes the
// translation's own stack and constants (liftHostRange) through unchanged. A file that includes it inside a
// namespace includes tse/simd.h and crt.h at file scope first.
#pragma once
#include "tse/simd.h"
#include "crt.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

// G(rva): address of GTA .data/.bss/.idata at rva (operands without a --global): in replay tests the game's own
// address (image base of the recording + rva, found in the recorded dumps), in the engine its copy of that state.
// liftCode(p): RVA of a GTA code pointer read from game memory (vtable slots), for virtual call dispatch.
#ifdef TSE_LIFT_REPLAY
uint64_t liftMap(uint64_t a, size_t n);
void liftHostRange(const void* p, size_t n);
inline uint64_t P(uint64_t a, size_t n = 4) { return liftMap(a, n); }
extern uint64_t liftImageBase;
inline uint64_t G(uint64_t rva) { return liftImageBase + rva; }
inline uint64_t liftCode(uint64_t p) { return p - liftImageBase; }
#else
inline uint64_t P(uint64_t a, size_t = 4) { return a; }
inline void liftHostRange(const void*, size_t) {}
uint64_t G(uint64_t rva);
uint64_t liftCode(uint64_t p);
#endif
// A translation's register file. lift.py --export/--extern pass it between trees, so those include this header at
// file scope.
struct LiftCpu {
    simd::f32x4 x[16];
    uint64_t g[16];
};

[[noreturn]] void liftBadTarget(uint64_t site, uint64_t target);
uint32_t liftTimeGetTime();  // the timeGetTime import (milliseconds), defined by the program
uint64_t liftRdtsc();  // the rdtsc instruction (time-stamp counter), defined by the program that translates one
void liftCpuid(uint64_t* g);  // the cpuid instruction on the register file (leaf eax, subleaf ecx), likewise
// xgetbv (XCR ecx into edx:eax) on the host processor, as the original executes it.
inline void liftXgetbv(uint64_t* g) {
    uint32_t lo, hi;
    asm volatile("xgetbv" : "=a"(lo), "=d"(hi) : "c"(static_cast<uint32_t>(g[1])));
    g[0] = lo;
    g[2] = hi;
}
[[noreturn]] void liftUnreached(uint64_t rva);  // lift.py --executed: an instruction no trace saw execute

template <class T>
T rd(uint64_t a) {
    T v;
    std::memcpy(&v, reinterpret_cast<const void*>(P(a, sizeof v)), sizeof v);
    return v;
}

template <class T>
void wr(uint64_t a, T v) {
    std::memcpy(reinterpret_cast<void*>(P(a, sizeof v)), &v, sizeof v);
}

inline simd::f32x4 ld128(uint64_t a) { return simd::loadu_ps(reinterpret_cast<const float*>(P(a, 16))); }
inline void st128(uint64_t a, simd::f32x4 v) { simd::storeu_ps(reinterpret_cast<float*>(P(a, 16)), v); }
#include "native_memory.h"

inline float lane0(simd::f32x4 v) { return simd::cvtss_f32(v); }
// The low quadword of an xmm register, and an xmm register holding only a low quadword (upper zero).
inline uint64_t liftLow64(simd::f32x4 v) {
    alignas(16) uint8_t b[16];
    simd::storeu_ps(reinterpret_cast<float*>(b), v);
    uint64_t r;
    std::memcpy(&r, b, 8);
    return r;
}
inline simd::f32x4 liftFromLow64(uint64_t q) {
    alignas(16) uint8_t b[16] = {};
    std::memcpy(b, &q, 8);
    return simd::loadu_ps(reinterpret_cast<const float*>(b));
}
// psllw/d/q, psrlw/d/q, psraw/d by a register count (the count operand's low quadword): Bits-wide lanes; kind 'l'
// left, 'r' logical right, 'a' arithmetic right. A count past the lane width clears the lane (or fills it with the
// sign bit for 'a').
template <int Bits, char Kind>
inline simd::f32x4 liftShiftLanes(simd::f32x4 v, uint64_t count) {
    alignas(16) uint8_t b[16];
    simd::storeu_ps(reinterpret_cast<float*>(b), v);
    for (int k = 0; k < 16; k += Bits / 8) {
        uint64_t lane = 0;
        std::memcpy(&lane, b + k, Bits / 8);
        const uint64_t mask = Bits == 64 ? ~0ull : (1ull << Bits) - 1;
        const bool negative = (lane >> (Bits - 1)) & 1;
        if (Kind == 'l') lane = count >= Bits ? 0 : (lane << count) & mask;
        else if (Kind == 'r') lane = count >= Bits ? 0 : lane >> count;
        else {
            const uint64_t n = count >= Bits ? Bits - 1 : count;
            const uint64_t fill = negative ? (mask & ~(mask >> n)) : 0;
            lane = ((lane >> n) | fill) & mask;
        }
        std::memcpy(b + k, &lane, Bits / 8);
    }
    return simd::loadu_ps(reinterpret_cast<const float*>(b));
}
// VCMPPS/VCMPPD predicate p (0..31) per lane: all ones where true. The signalling/quiet variants differ only in the
// invalid-operation flag, which is not modelled.
inline bool liftCmpPredicate(double a, double b, int p) {
    const bool un = a != a || b != b, lt = !un && a < b, eq = !un && a == b, gt = !un && a > b;
    switch (p & 15) {
    case 0: return eq;          case 1: return lt;          case 2: return lt || eq;   case 3: return un;
    case 4: return !eq;         case 5: return !lt;         case 6: return !(lt || eq); case 7: return !un;
    case 8: return eq || un;    case 9: return !(gt || eq); case 10: return !gt;       case 11: return false;
    case 12: return !eq && !un; case 13: return gt || eq;   case 14: return gt;        default: return true;
    }
}
inline simd::f32x4 liftCmpPs(simd::f32x4 a, simd::f32x4 b, int p) {
    alignas(16) float fa[4], fb[4];
    alignas(16) uint32_t r[4];
    simd::storeu_ps(fa, a);
    simd::storeu_ps(fb, b);
    for (int k = 0; k < 4; ++k) r[k] = liftCmpPredicate(fa[k], fb[k], p) ? 0xffffffffu : 0;
    return simd::loadu_ps(reinterpret_cast<const float*>(r));
}
inline simd::f32x4 liftCmpPd(simd::f32x4 a, simd::f32x4 b, int p) {
    alignas(16) double da[2], db[2];
    alignas(16) uint64_t r[2];
    simd::storeu_ps(reinterpret_cast<float*>(da), a);
    simd::storeu_ps(reinterpret_cast<float*>(db), b);
    for (int k = 0; k < 2; ++k) r[k] = liftCmpPredicate(da[k], db[k], p) ? ~0ull : 0;
    return simd::loadu_ps(reinterpret_cast<const float*>(r));
}
// FMA on the host processor (fused, MXCSR's rounding and DAZ/FTZ). Op: the instruction's operation by its first
// letter and length — madd 'm'4, msub 'm'4 is not distinct, so msub is 's'... see liftFmaOp; Type 's' (single) or
// 'd' (double); Scalar: lane 0 computed, the other lanes from `dest`. Computes a*b (+/-) c per the operation.
enum LiftFmaOp { kFmadd, kFmsub, kFnmadd, kFnmsub, kFmaddsub, kFmsubadd };
template <LiftFmaOp Op, char Type, bool Scalar>
__attribute__((target("fma"))) inline simd::f32x4 liftFmaOp(simd::f32x4 dest, simd::f32x4 a, simd::f32x4 b, simd::f32x4 c) {
    alignas(16) float fa[4], fb[4], fc[4], fd[4], out[4];
    simd::storeu_ps(fa, a); simd::storeu_ps(fb, b); simd::storeu_ps(fc, c); simd::storeu_ps(fd, dest);
    if constexpr (Type == 's') {
        const __m128 x = _mm_loadu_ps(fa), y = _mm_loadu_ps(fb), z = _mm_loadu_ps(fc);
        __m128 r;
        if constexpr (Op == kFmadd) r = Scalar ? _mm_fmadd_ss(x, y, z) : _mm_fmadd_ps(x, y, z);
        if constexpr (Op == kFmsub) r = Scalar ? _mm_fmsub_ss(x, y, z) : _mm_fmsub_ps(x, y, z);
        if constexpr (Op == kFnmadd) r = Scalar ? _mm_fnmadd_ss(x, y, z) : _mm_fnmadd_ps(x, y, z);
        if constexpr (Op == kFnmsub) r = Scalar ? _mm_fnmsub_ss(x, y, z) : _mm_fnmsub_ps(x, y, z);
        if constexpr (Op == kFmaddsub) r = _mm_fmaddsub_ps(x, y, z);
        if constexpr (Op == kFmsubadd) r = _mm_fmsubadd_ps(x, y, z);
        _mm_storeu_ps(out, r);
        if constexpr (Scalar) { out[1] = fd[1]; out[2] = fd[2]; out[3] = fd[3]; }
    } else {
        const __m128d x = _mm_loadu_pd(reinterpret_cast<const double*>(fa)), y = _mm_loadu_pd(reinterpret_cast<const double*>(fb)),
                      z = _mm_loadu_pd(reinterpret_cast<const double*>(fc));
        __m128d r;
        if constexpr (Op == kFmadd) r = Scalar ? _mm_fmadd_sd(x, y, z) : _mm_fmadd_pd(x, y, z);
        if constexpr (Op == kFmsub) r = Scalar ? _mm_fmsub_sd(x, y, z) : _mm_fmsub_pd(x, y, z);
        if constexpr (Op == kFnmadd) r = Scalar ? _mm_fnmadd_sd(x, y, z) : _mm_fnmadd_pd(x, y, z);
        if constexpr (Op == kFnmsub) r = Scalar ? _mm_fnmsub_sd(x, y, z) : _mm_fnmsub_pd(x, y, z);
        if constexpr (Op == kFmaddsub) r = _mm_fmaddsub_pd(x, y, z);
        if constexpr (Op == kFmsubadd) r = _mm_fmsubadd_pd(x, y, z);
        _mm_storeu_pd(reinterpret_cast<double*>(out), r);
        if constexpr (Scalar) { out[2] = fd[2]; out[3] = fd[3]; }
    }
    return simd::loadu_ps(out);
}
// F16C on the host processor (the instruction the original executes): vcvtps2ph with its immediate (rounding
// control, bit 2 = MXCSR's), the four halves as a quadword; vcvtph2ps of a quadword's four halves.
#if defined(__x86_64__)
#include <immintrin.h>
__attribute__((target("f16c"))) inline uint64_t liftCvtPs2Ph(simd::f32x4 v, int imm) {
    alignas(16) float f[4];
    simd::storeu_ps(f, v);
    const __m128 m = _mm_loadu_ps(f);
    __m128i r;
    switch (imm & 7) {
    case 0: r = _mm_cvtps_ph(m, 0); break;
    case 1: r = _mm_cvtps_ph(m, 1); break;
    case 2: r = _mm_cvtps_ph(m, 2); break;
    case 3: r = _mm_cvtps_ph(m, 3); break;
    default: r = _mm_cvtps_ph(m, 4); break;
    }
    return static_cast<uint64_t>(_mm_cvtsi128_si64(r));
}
__attribute__((target("f16c"))) inline simd::f32x4 liftCvtPh2Ps(uint64_t halves) {
    alignas(16) float f[4];
    _mm_storeu_ps(f, _mm_cvtph_ps(_mm_cvtsi64_si128(static_cast<long long>(halves))));
    return simd::loadu_ps(f);
}
// crc32 (CRC-32C) on the host processor: the accumulator and a Bits-wide source.
__attribute__((target("sse4.2"))) inline uint32_t liftCrc32c(uint32_t crc, uint64_t v, int bits) {
    switch (bits) {
    case 8: return _mm_crc32_u8(crc, static_cast<uint8_t>(v));
    case 16: return _mm_crc32_u16(crc, static_cast<uint16_t>(v));
    case 32: return _mm_crc32_u32(crc, static_cast<uint32_t>(v));
    default: return static_cast<uint32_t>(_mm_crc32_u64(crc, v));
    }
}
// dpps on the host processor (its exact summation order and rounding).
__attribute__((target("sse4.1"))) inline simd::f32x4 liftDpps(simd::f32x4 a, simd::f32x4 b, int imm) {
    alignas(16) float fa[4], fb[4], fr[4];
    simd::storeu_ps(fa, a);
    simd::storeu_ps(fb, b);
    const __m128 x = _mm_loadu_ps(fa), y = _mm_loadu_ps(fb);
    __m128 r;
    switch (imm & 0xff) {
#define TSE_DPPS(N) case N: r = _mm_dp_ps(x, y, N); break;
#define TSE_DPPS16(H) TSE_DPPS(H + 0) TSE_DPPS(H + 1) TSE_DPPS(H + 2) TSE_DPPS(H + 3) TSE_DPPS(H + 4) TSE_DPPS(H + 5) \
    TSE_DPPS(H + 6) TSE_DPPS(H + 7) TSE_DPPS(H + 8) TSE_DPPS(H + 9) TSE_DPPS(H + 10) TSE_DPPS(H + 11) TSE_DPPS(H + 12) \
    TSE_DPPS(H + 13) TSE_DPPS(H + 14) TSE_DPPS(H + 15)
    TSE_DPPS16(0) TSE_DPPS16(16) TSE_DPPS16(32) TSE_DPPS16(48) TSE_DPPS16(64) TSE_DPPS16(80) TSE_DPPS16(96)
    TSE_DPPS16(112) TSE_DPPS16(128) TSE_DPPS16(144) TSE_DPPS16(160) TSE_DPPS16(176) TSE_DPPS16(192) TSE_DPPS16(208)
    TSE_DPPS16(224) TSE_DPPS16(240)
#undef TSE_DPPS16
#undef TSE_DPPS
    default: __builtin_unreachable();
    }
    _mm_storeu_ps(fr, r);
    return simd::loadu_ps(fr);
}
#endif
inline bool parity8(uint8_t v) { return !__builtin_parity(v); }


// PCMPISTRI (Intel SDM: PCMPxSTRx with implicit lengths): a and b are the two operands, imm the control byte; the
// index into ecx and CF (IntRes2 != 0), ZF (b has a null element), SF (a has one), OF (IntRes2 bit 0); AF = PF = 0.
inline uint32_t liftPcmpistri(simd::f32x4 av, simd::f32x4 bv, uint8_t imm, bool& cf, bool& zf, bool& sf, bool& of, bool& pf) {
  uint8_t a[16], b[16];
  simd::storeu_ps(reinterpret_cast<float*>(a), av);
  simd::storeu_ps(reinterpret_cast<float*>(b), bv);
  const bool words = imm & 1, signed_ = imm & 2;
  const int n = words ? 8 : 16;
  auto element = [&](const uint8_t* v, int k) -> int32_t {
    if (words) {
      const uint16_t u = uint16_t(v[2 * k] | v[2 * k + 1] << 8);
      return signed_ ? int32_t(int16_t(u)) : int32_t(u);
    }
    return signed_ ? int32_t(int8_t(v[k])) : int32_t(v[k]);
  };
  int la = n, lb = n;
  for (int k = 0; k < n; ++k) if (element(a, k) == 0) { la = k; break; }
  for (int k = 0; k < n; ++k) if (element(b, k) == 0) { lb = k; break; }
  bool bool_res[16][16];  // [i over a][j over b]
  const int aggregation = (imm >> 2) & 3;
  for (int i = 0; i < n; ++i)
    for (int j = 0; j < n; ++j) {
      const bool ai = i < la, bj = j < lb;
      const int32_t x = element(a, i), y = element(b, j);
      bool r;
      switch (aggregation) {
        case 0:  // equal any
        case 3:  // equal ordered
          r = ai && bj ? x == y : (aggregation == 3 ? (!ai) : false);
          break;
        case 1:  // ranges: a holds (low, high) pairs
          r = ai && bj ? ((i & 1) ? y <= x : y >= x) : false;
          break;
        default:  // equal each
          r = ai && bj ? x == y : (!ai && !bj);
          break;
      }
      bool_res[i][j] = r;
    }
  uint32_t res1 = 0;
  for (int j = 0; j < n; ++j) {
    bool r = false;
    switch (aggregation) {
      case 0:
        for (int i = 0; i < n; ++i) r = r || bool_res[i][j];
        break;
      case 1:
        for (int i = 0; i + 1 < n; i += 2) r = r || (bool_res[i][j] && bool_res[i + 1][j]);
        break;
      case 2:
        r = bool_res[j][j];
        break;
      default: {
        r = true;
        for (int i = 0, k = j; i < n - j; ++i, ++k) r = r && bool_res[i][k];
        break;
      }
    }
    if (r) res1 |= 1u << j;
  }
  uint32_t res2 = res1;
  switch ((imm >> 4) & 3) {
    case 1: res2 = ~res1 & ((1u << n) - 1); break;
    case 3: res2 = res1 ^ (((1u << lb) - 1)); break;
    default: break;
  }
  cf = res2 != 0;
  zf = lb < n;
  sf = la < n;
  of = res2 & 1;
  pf = false;
  if (!res2) return uint32_t(n);
  return (imm & 0x40) ? uint32_t(31 - __builtin_clz(res2)) : uint32_t(__builtin_ctz(res2));
}

// CRT memory functions on GTA addresses, byte by byte through P() (memmove semantics for overlaps).
inline uint64_t liftMemmove(uint64_t d, uint64_t s, uint64_t n) {
    if (d < s)
        for (uint64_t k = 0; k < n; ++k) wr<uint8_t>(d + k, rd<uint8_t>(s + k));
    else
        for (uint64_t k = n; k-- > 0;) wr<uint8_t>(d + k, rd<uint8_t>(s + k));
    return d;
}
inline uint64_t liftMemset(uint64_t d, uint64_t c, uint64_t n) {
    for (uint64_t k = 0; k < n; ++k) wr<uint8_t>(d + k, static_cast<uint8_t>(c));
    return d;
}
inline uint64_t liftStrcpy(uint64_t d, uint64_t s) {
    uint64_t k = 0;
    for (uint8_t c; (c = rd<uint8_t>(s + k)) != 0; ++k) wr<uint8_t>(d + k, c);
    wr<uint8_t>(d + k, 0);
    return d;
}
inline uint64_t liftStrncpy(uint64_t d, uint64_t s, uint64_t n) {
    uint64_t k = 0;
    for (uint8_t c; k < n && (c = rd<uint8_t>(s + k)) != 0; ++k) wr<uint8_t>(d + k, c);
    for (; k < n; ++k) wr<uint8_t>(d + k, 0);
    return d;
}
inline uint64_t liftStrlen(uint64_t s) {
    uint64_t n = 0;
    while (rd<uint8_t>(s + n)) ++n;
    return n;
}
// Wine msvcrt tolower in the initial "C" locale (the exe imports no setlocale): ASCII only.
inline uint64_t liftTolower(uint64_t c) {
    int32_t v = static_cast<int32_t>(c);
    return static_cast<uint32_t>(v >= 'A' && v <= 'Z' ? v - 'A' + 'a' : v);
}
// Wine msvcrt _stricmp in the "C" locale: signed chars, ASCII letters folded, the first difference.
inline uint64_t liftStricmp(uint64_t a, uint64_t b) {
    int32_t c1, c2;
    do {
        c1 = static_cast<int8_t>(rd<uint8_t>(a++));
        c2 = static_cast<int8_t>(rd<uint8_t>(b++));
        if (c1 >= 'A' && c1 <= 'Z') c1 += 'a' - 'A';
        if (c2 >= 'A' && c2 <= 'Z') c2 += 'a' - 'A';
    } while (c1 && c1 == c2);
    return static_cast<uint32_t>(c1 - c2);
}
// Wine ucrtbase strcmp: unsigned chars, -1, 0 or 1.
inline uint64_t liftStrcmp(uint64_t a, uint64_t b) {
    while (rd<uint8_t>(a) && rd<uint8_t>(a) == rd<uint8_t>(b)) a++, b++;
    const uint8_t c1 = rd<uint8_t>(a), c2 = rd<uint8_t>(b);
    return static_cast<uint32_t>(c1 > c2 ? 1 : c1 < c2 ? -1 : 0);
}
// strstr (vcruntime140): the address of needle's first occurrence in haystack, haystack for an empty needle, else 0.
inline uint64_t liftStrstr(uint64_t haystack, uint64_t needle) {
    for (;; haystack++) {
        uint64_t i = 0;
        while (rd<uint8_t>(needle + i) && rd<uint8_t>(haystack + i) == rd<uint8_t>(needle + i)) i++;
        if (!rd<uint8_t>(needle + i)) return haystack;
        if (!rd<uint8_t>(haystack)) return 0;
    }
}
// Wine ucrtbase modff (musl's): the integer part truncated toward zero to *ip, the fraction x - trunc(x), which is
// exact; a signed zero for integers and infinities, NaN in both for NaN.
inline float liftModff(float x, uint64_t ip) {
    const float i = std::trunc(x);
    wr<float>(ip, i);
    if (std::isinf(x)) return std::copysign(0.0f, x);
    const float f = x - i;
    return f == 0.0f ? std::copysign(0.0f, x) : f;
}
// ucrtbase __stdio_common_vsprintf(options, buf, count, fmt, locale, va) on a Windows va_list (8-byte slots): %c %s
// %d %i %u %x %X %o with flags, width and precision and the h, l, ll, I64 sizes, each formatted by snprintf, which
// prints those as Wine does. Any other conversion aborts, and so does output that does not fit in count (count -1 for
// sprintf; Wine's truncation depends on the options). The count of characters written.
inline uint64_t liftVsprintf(uint64_t buf, uint64_t count, uint64_t fmt, uint64_t va) {
    std::string out;
    char tmp[512];
    for (uint64_t p = fmt;;) {
        char ch = rd<char>(p++);
        if (!ch) break;
        if (ch != '%') {
            out += ch;
            continue;
        }
        std::string spec = "%";
        while (std::strchr("-+ #0", ch = rd<char>(p)) && ch) spec += ch, p++;
        while ((ch = rd<char>(p)) >= '0' && ch <= '9') spec += ch, p++;
        if (rd<char>(p) == '.')
            for (spec += '.', p++; (ch = rd<char>(p)) >= '0' && ch <= '9'; p++) spec += ch;
        int bits = 32;
        if (rd<char>(p) == 'h') bits = 16, p++;
        else if (rd<char>(p) == 'l' && rd<char>(p + 1) == 'l') bits = 64, p += 2;
        else if (rd<char>(p) == 'l') p++;
        else if (rd<char>(p) == 'I' && rd<char>(p + 1) == '6' && rd<char>(p + 2) == '4') bits = 64, p += 3;
        const char conv = rd<char>(p++);
        const uint64_t arg = conv == '%' ? 0 : rd<uint64_t>(va);
        if (conv != '%') va += 8;
        int n;
        switch (conv) {
        case '%': n = std::snprintf(tmp, sizeof tmp, "%%"); break;
        case 'c': n = std::snprintf(tmp, sizeof tmp, (spec + 'c').c_str(), static_cast<int>(static_cast<uint8_t>(arg))); break;
        case 's': {
            std::string s;
            if (!arg) s = "(null)";
            for (uint64_t q = arg; arg && rd<char>(q); q++) s += rd<char>(q);
            n = std::snprintf(tmp, sizeof tmp, (spec + 's').c_str(), s.c_str());
            break;
        }
        case 'd': case 'i': {
            const long long v = bits == 64 ? static_cast<int64_t>(arg) : bits == 16 ? static_cast<int16_t>(arg)
                                                                                    : static_cast<int32_t>(arg);
            n = std::snprintf(tmp, sizeof tmp, (spec + "lld").c_str(), v);
            break;
        }
        case 'u': case 'x': case 'X': case 'o': {
            const unsigned long long v = bits == 64 ? arg : bits == 16 ? static_cast<uint16_t>(arg)
                                                                       : static_cast<uint32_t>(arg);
            n = std::snprintf(tmp, sizeof tmp, (spec + "ll" + conv).c_str(), v);
            break;
        }
        default:
            std::fprintf(stderr, "liftVsprintf: conversion %%%c\n", conv);
            std::abort();
        }
        if (n < 0 || n >= static_cast<int>(sizeof tmp)) {
            std::fprintf(stderr, "liftVsprintf: %%%c is %d characters\n", conv, n);
            std::abort();
        }
        out.append(tmp, n);
    }
    if (out.size() >= count) {
        std::fprintf(stderr, "liftVsprintf: %zu characters in count %#lx\n", out.size(), (unsigned long)count);
        std::abort();
    }
    for (size_t k = 0; k < out.size(); k++) wr<char>(buf + k, out[k]);
    wr<char>(buf + out.size(), 0);
    return static_cast<uint32_t>(out.size());
}

// qsort as Wine msvcrt misc.c quick_sort / small_sort (ucrtbase qsort -> qsort_s): the same comparisons in the same
// order, so elements a comparator does not order consistently (0x10a7db0 never returns 0) end where the game's do.
// cmp(a, b) is the comparator's int on the two element addresses.
template <class Cmp>
void liftQsort(uint64_t base, uint64_t nmemb, uint64_t size, Cmp cmp) {
    auto swap = [&](uint64_t l, uint64_t r) {
        for (uint64_t k = 0; k < size; ++k) {
            uint8_t t = rd<uint8_t>(l + k);
            wr<uint8_t>(l + k, rd<uint8_t>(r + k));
            wr<uint8_t>(r + k, t);
        }
    };
    auto X = [&](uint64_t i) { return base + size * i; };
    if (nmemb < 2) return;
    uint64_t stackLo[64], stackHi[64];
    int pos = 0;
    stackLo[0] = 0;
    stackHi[0] = nmemb - 1;
    while (pos >= 0) {
        uint64_t beg = stackLo[pos], end = stackHi[pos--];
        if (end - beg < 8) {
            uint64_t b = X(beg), p = b;
            for (uint64_t e = end - beg + 1; e > 1; e--) {
                uint64_t max = b;
                for (uint64_t i = 1; i < e; i++) {
                    p = b + i * size;
                    if (cmp(p, max) > 0) max = p;
                }
                if (p != max) swap(p, max);
            }
            continue;
        }
        uint64_t lo = beg, hi = end, med = lo + (hi - lo + 1) / 2;
        if (cmp(X(lo), X(med)) > 0) swap(X(lo), X(med));
        if (cmp(X(lo), X(hi)) > 0) swap(X(lo), X(hi));
        if (cmp(X(med), X(hi)) > 0) swap(X(med), X(hi));
        lo++;
        hi--;
        while (true) {
            while (lo <= hi) {
                if (lo != med && cmp(X(lo), X(med)) > 0) break;
                lo++;
            }
            while (med != hi) {
                if (cmp(X(hi), X(med)) <= 0) break;
                hi--;
            }
            if (hi < lo) break;
            swap(X(lo), X(hi));
            if (hi == med) med = lo;
            lo++;
            hi--;
        }
        while (hi > beg) {
            if (hi != med && cmp(X(hi), X(med)) != 0) break;
            hi--;
        }
        if (hi - beg >= end - lo) {
            stackLo[++pos] = beg;
            stackHi[pos] = hi;
            stackLo[++pos] = lo;
            stackHi[pos] = end;
        } else {
            stackLo[++pos] = lo;
            stackHi[pos] = end;
            stackLo[++pos] = beg;
            stackHi[pos] = hi;
        }
    }
}
