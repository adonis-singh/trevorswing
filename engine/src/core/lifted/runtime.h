// Runtime of the engine/tools/lift.py translations (include before the .inc files, inside the namespace that
// holds them). Every memory access of translated code goes through P(). In the engine build P is the identity.
// With TSE_LIFT_REPLAY (replay tests) it maps GTA addresses to recorded copies of GTA memory and passes the
// translation's own stack and constants (liftHostRange) through unchanged. A file that includes it inside a
// namespace includes tse/simd.h at file scope first.
#pragma once
#include "tse/simd.h"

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
[[noreturn]] void liftBadTarget(uint64_t site, uint64_t target);
[[noreturn]] void liftUnreached(uint64_t rva);  // lift.py --executed: an instruction no trace saw execute

// Wine builtin ucrtbase math (GE-Proton 11-3), the CRT the reference game runs with: port/math and port/camera.
float crtSinf(float x);
float crtCosf(float x);
float crtTanf(float x);
float crtAtanf(float x);
float crtAcosf(float x);
float crtAsinf(float x);
float crtExpf(float x);
float crtAtan2f(float y, float x);
float crtPowf(float x, float y);
float crtSqrtf(float x);
// rand (msvcrt misc.c) on one seed; ucrtbase keeps one per thread, and the translations run on one.
extern uint32_t crtRandSeed;
uint64_t crtRand();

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
