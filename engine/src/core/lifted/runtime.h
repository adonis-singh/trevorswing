// Runtime of the engine/tools/lift.py translations (include before the .inc files, inside the namespace that
// holds them). Every memory access of translated code goes through P(). In the engine build P is the identity.
// With TSE_LIFT_REPLAY (replay tests) it maps GTA addresses to recorded copies of GTA memory and passes the
// translation's own stack and constants (liftHostRange) through unchanged.
#pragma once
#include <immintrin.h>

#include <cstddef>
#include <cstdint>
#include <cstring>

#ifdef TSE_LIFT_REPLAY
uint64_t liftMap(uint64_t a, size_t n);
void liftHostRange(const void* p, size_t n);
inline uint64_t P(uint64_t a, size_t n = 4) { return liftMap(a, n); }
#else
inline uint64_t P(uint64_t a, size_t = 4) { return a; }
inline void liftHostRange(const void*, size_t) {}
#endif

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

inline __m128 ld128(uint64_t a) { return _mm_loadu_ps(reinterpret_cast<const float*>(P(a, 16))); }
inline void st128(uint64_t a, __m128 v) { _mm_storeu_ps(reinterpret_cast<float*>(P(a, 16)), v); }
inline float lane0(__m128 v) { return _mm_cvtss_f32(v); }
inline bool parity8(uint8_t v) { return !__builtin_parity(v); }
