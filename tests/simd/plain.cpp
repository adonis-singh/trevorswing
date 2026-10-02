#include "simd_test.h"

namespace simdtest {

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

void plain_float(const std::vector<In>& ins) {
  plain<float>("plain float", ins);
  plain<double>("plain double", ins);
}

}  // namespace simdtest
