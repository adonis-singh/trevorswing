// Runtime of the engine/tools/lift.py translations (include before the .inc files, inside the namespace that
// holds them). Every memory access of translated code goes through P(). In the engine build P is the identity.
// With TSE_LIFT_REPLAY (replay tests) it maps GTA addresses to recorded copies of GTA memory and passes the
// translation's own stack and constants (liftHostRange) through unchanged. A file that includes it inside a
// namespace includes tse/simd.h and crt.h at file scope first.
#pragma once
#include "tse/simd.h"
#include "crt.h"

#include <cstddef>
#include <cstdint>
#include <cstring>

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
