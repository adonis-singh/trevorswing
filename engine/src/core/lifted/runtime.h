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
inline bool parity8(uint8_t v) { return !__builtin_parity(v); }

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
