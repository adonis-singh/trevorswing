#include "simd_test.h"

namespace simdtest {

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

// The same pairs through a function pointer: the portable ops are compiled once, not inlined 32 times.
template <class V>
[[gnu::noinline]] void pairs16(const In* in, size_t groups, Reg* outs, V (*f)(V, V)) {
  for (size_t g = 0; g < groups; ++g, in += 4, outs += 32)
    for (int k = 0; k < 16; ++k) {
      const V a = arg<V>(in[k / 4].r[k % 4]), b = arg<V>(in[(k + 7) % 16 / 4].r[(k + 7) % 16 % 4]);
      outs[k] = out(f(a, b));
      outs[16 + k] = out(f(b, a));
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
    pairs16<ToP<V>>(ins.data(), groups, op.data(), +fp);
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
  high<V>(#name, ins, [](auto a, auto b) { return N::name(a, b); }, \
          [](ToP<V> a, ToP<V> b) { return P::name(a, b); })
  HIGH(N::f32x4, add_ps);
  HIGH(N::f32x4, sub_ps);
  HIGH(N::f32x4, addsub_ps);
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

}  // namespace simdtest
