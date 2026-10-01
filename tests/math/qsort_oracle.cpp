// Oracle test of Qsort (port/math/qsort.cpp) against the engine's qsort 0x3080580 in Spider-Man2.exe: random
// arrays of 0..300 elements of 4, 6 and 0x58 bytes, keys with many ties (and NaN, which compares equal), each
// element tagged with its index so the final order of tied elements is compared.
// Needs the game files. Usage: math_qsort_oracle <recordings> <test set> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/qsort.h"
#include "oracle.h"
#include "recording.h"

#define MSABI __attribute__((ms_abi))

namespace {

// The free-run candidate comparator 0x10a30f0 on a float key at the element start.
int Cmp(const void* a, const void* b) {
  float x, y;
  std::memcpy(&x, a, 4), std::memcpy(&y, b, 4);
  if (x > y) return 1;
  return y <= x ? 0 : -1;
}
MSABI int64_t CmpMs(const void* a, const void* b) { return Cmp(a, b); }

}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) return 2;
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 100000;
  ts::Checker k{"qsort_oracle"};
  auto o_qsort = o.fn<MSABI void (*)(void*, int64_t, int64_t, const void* const*)>(0x3080580);
  const void* functor[2] = {o.fn<const void*>(0x6a0b20), (const void*)&CmpMs};

  uint64_t s = 1;
  auto next = [&s] {
    s = s * 6364136223846793005ull + 1442695040888963407ull;
    return uint32_t(s >> 33);
  };
  static const size_t kSizes[3] = {4, 6, 0x58};
  for (int i = 0; i < n; ++i) {
    const size_t es = kSizes[next() % 3];
    const size_t cnt = next() % 8 == 0 ? next() % 300 : next() % 60;
    const uint32_t keys = 1 + next() % (next() % 2 ? 4 : 1000);
    std::vector<uint8_t> a(cnt * es), b;
    for (size_t j = 0; j < cnt; ++j) {
      float key = float(next() % keys);
      if (next() % 50 == 0) key = NAN;
      uint8_t* e = &a[j * es];
      std::memcpy(e, &key, 4);
      for (size_t q = 4; q < es; ++q) e[q] = uint8_t(j >> (8 * ((q - 4) % 2)));
    }
    b = a;
    o_qsort(a.data(), int64_t(cnt), int64_t(es), functor);
    msm2::Qsort(b.data(), cnt, es, Cmp);
    k.eq_bytes(b, a, "sorted", i);
  }
  return k.report();
}
