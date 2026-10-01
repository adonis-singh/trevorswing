// 0x307f6a0 (BSD qsort): insertion sort under 7 elements, median of 3 (of 3 medians over 40 elements), a
// three-way partition, and insertion sort when the partition swapped nothing.
#include "msm2/qsort.h"

#include <algorithm>
#include <cstdint>

namespace msm2 {
namespace {

void Swap(uint8_t* a, uint8_t* b, size_t n) {
  for (size_t i = 0; i < n; ++i) std::swap(a[i], b[i]);
}

uint8_t* Med3(uint8_t* a, uint8_t* b, uint8_t* c, QsortCmp cmp) {
  return cmp(a, b) < 0 ? (cmp(b, c) < 0 ? b : (cmp(a, c) < 0 ? c : a))
                       : (cmp(b, c) > 0 ? b : (cmp(a, c) < 0 ? a : c));
}

void InsertionSort(uint8_t* a, size_t n, size_t es, QsortCmp cmp) {
  for (uint8_t* pm = a + es; pm < a + n * es; pm += es)
    for (uint8_t* pl = pm; pl > a && cmp(pl - es, pl) > 0; pl -= es) Swap(pl, pl - es, es);
}

}  // namespace

void Qsort(void* base, size_t n, size_t es, QsortCmp cmp) {
  uint8_t* a = static_cast<uint8_t*>(base);
  for (;;) {
    if (n < 7) {
      InsertionSort(a, n, es, cmp);
      return;
    }
    uint8_t* pm = a + (n / 2) * es;
    if (n > 7) {
      uint8_t* pl = a;
      uint8_t* pn = a + (n - 1) * es;
      if (n > 40) {
        const size_t d = (n / 8) * es;
        pl = Med3(pl, pl + d, pl + 2 * d, cmp);
        pm = Med3(pm - d, pm, pm + d, cmp);
        pn = Med3(pn - 2 * d, pn - d, pn, cmp);
      }
      pm = Med3(pl, pm, pn, cmp);
    }
    Swap(a, pm, es);
    uint8_t *pa = a + es, *pb = pa;
    uint8_t *pc = a + (n - 1) * es, *pd = pc;
    bool swapped = false;
    for (;;) {
      int r;
      while (pb <= pc && (r = cmp(pb, a)) <= 0) {
        if (r == 0) {
          swapped = true;
          Swap(pa, pb, es);
          pa += es;
        }
        pb += es;
      }
      while (pb <= pc && (r = cmp(pc, a)) >= 0) {
        if (r == 0) {
          swapped = true;
          Swap(pc, pd, es);
          pd -= es;
        }
        pc -= es;
      }
      if (pb > pc) break;
      Swap(pb, pc, es);
      swapped = true;
      pb += es;
      pc -= es;
    }
    if (!swapped) {
      InsertionSort(a, n, es, cmp);
      return;
    }
    uint8_t* pn = a + n * es;
    ptrdiff_t r = std::min(pa - a, pb - pa);
    if (r > 0) Swap(a, pb - r, size_t(r));
    r = std::min(pd - pc, pn - pd - ptrdiff_t(es));
    if (r > 0) Swap(pb, pn - r, size_t(r));
    if ((r = pb - pa) > ptrdiff_t(es)) Qsort(a, size_t(r) / es, es, cmp);
    if ((r = pd - pc) <= ptrdiff_t(es)) return;
    a = pn - r;
    n = size_t(r) / es;
  }
}

}  // namespace msm2
