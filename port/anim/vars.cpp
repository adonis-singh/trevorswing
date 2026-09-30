// Graph variable writes: 0x28cebc0 SetVar and the table write 0x28d4340.
#include <algorithm>
#include <bit>

#include "msm2/anim.h"

namespace msm2::anim {
namespace {

// 0x308def0 BinarySearch(base, stride, count, key): index of the entry whose first u32 equals key, or -1.
int Find(const VarEntry* e, uint32_t n, uint32_t key) {
  if (n == 0) return -1;
  uint32_t half = n >> 1;
  int64_t i = half;
  for (;;) {
    if (e[i].hash > key) {
      n = half;
      half >>= 1;
      i -= n - half;
      if (n == 0) return -1;
    } else if (e[i].hash == key) {
      return (int)i;
    } else {
      n = (n - 1) >> 1;
      half = n >> 1;
      i += half + 1;
      if (n == 0) return -1;
    }
  }
}

}  // namespace

bool VarWrite(VarTable& t, const uint32_t* value, uint32_t hash, uint8_t type) {
  int i = Find(t.entries, t.count, hash);
  if (i < 0) {
    if (t.cap <= t.count) return false;
    VarEntry& e = t.entries[t.count++];
    e.hash = hash;
    e.type = type;
    e.flags = 0;
    e.b6 = 1;
    if (type <= 1) {
      e.v[0] = value[0];
    } else if (type == 2) {
      e.v[0] = value[0];
      e.v[1] = value[1];
    }
    e.flags = 2;
    std::sort(t.entries, t.entries + t.count, [](const VarEntry& a, const VarEntry& b) { return a.hash < b.hash; });
    t.flags |= 4;
    return true;
  }
  VarEntry& e = t.entries[i];
  if (e.type != type) return false;
  bool changed = false;
  if (type <= 1) {
    changed = e.v[0] != value[0];
    e.v[0] = value[0];
  } else if (type == 2) {
    changed = e.v[0] != value[0];
    e.v[0] = value[0];
    if (e.v[1] != value[1]) changed = true;
    e.v[1] = value[1];
  }
  e.flags |= (uint8_t)changed | 2;
  if (changed) t.flags |= 4;
  return changed;
}

bool SetVar(GraphVars& g, SubGraphs& sub, uint32_t hash, float v) {
  if ((g.ctrlFlags >> 10) & 1) return false;
  uint32_t bits = std::bit_cast<uint32_t>(v);
  bool changed = VarWrite(g.table, &bits, hash, 1);
  if (changed) g.dirty = -1;
  for (uint32_t m = g.subMask; m != 0; m &= m - 1) sub.SetVar(std::countr_zero(m), hash, v);
  return changed;
}

}  // namespace msm2::anim
