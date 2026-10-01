#include <cstring>

#include "msm2/ability_lock.h"

namespace msm2::abilitylock {

namespace {

// vf19 0x33cf4c0: only set 2 counts holders; the other sets hold or not.
bool Counts(int32_t set) { return set == 2; }

// vf20 0x33cf4d0.
bool Counted(const Lock& l, uint32_t index) {
  for (int s = 0; s < 4; s++)
    if (l.count[s][index] > 0) return true;
  return false;
}

}  // namespace

void Add(Lock& l, uint32_t index, int32_t set, float time, double now) {
  if (index >= 0x80) return;
  if (time == 0.0f) {
    if (set >= 4) return;
    uint8_t& c = l.count[set][index];
    if (c == 0xff) return;
    c = Counts(set) ? uint8_t(c + 1) : 1;
    return;
  }
  if (!(time >= 1e-4f)) return;
  const float nowf = float(now);
  const float end = nowf + time;
  const uint32_t word = index >> 5, bit = 1u << (index & 31);
  int free = -1;
  for (int k = 0; k < 16; k++) {
    TimedEntry& e = l.timed[k];
    if (e.set == uint32_t(set)) {
      if (end == e.end) {
        e.mask[word] |= bit;
        return;
      }
      bool single = true;
      for (uint32_t w = 0; w < 4; w++)
        if (e.mask[w] != (w == word ? bit : 0u)) single = false;
      if (single) {
        e.end = e.end > end ? e.end : end;
        return;
      }
    }
    if (free == -1 && nowf > e.end) free = k;
  }
  if (free == -1) return;
  TimedEntry& e = l.timed[free];
  std::memset(e.mask, 0, sizeof e.mask);
  e.mask[word] |= bit;
  e.end = end;
  e.set = uint8_t(set);
}

void Release(Lock& l, uint32_t index, int32_t set) {
  if (index >= 0x80 || set >= 4) return;
  uint8_t& c = l.count[set][index];
  if (c == 0) return;
  c = Counts(set) ? uint8_t(c - 1) : 0;
}

void Mask(const Lock& l, uint32_t* out, uint32_t words, double now) {
  std::memset(out, 0, size_t(words) * 4);
  const uint32_t n = words < 4 ? words : 4;
  for (const TimedEntry& e : l.timed)
    if (double(e.end) > now)
      for (uint32_t w = 0; w < n; w++) out[w] |= e.mask[w];
  for (uint32_t b = 0; b < 0x80; b++)
    if (Counted(l, b) && b < n * 32) out[b >> 5] |= 1u << (b & 31);
}

float Remaining(const Lock& l, uint32_t index, double now) {
  if (index >= 0x80) return 0.0f;
  const float nowf = float(now);
  float r = 0.0f;
  for (const TimedEntry& e : l.timed)
    if (e.end > nowf && (e.mask[index >> 5] >> (index & 31) & 1)) {
      const float left = e.end - nowf;
      r = left > r ? left : r;
    }
  return r;
}

bool Locked(const Lock& l, uint32_t index, double now) {
  return Remaining(l, index, now) > 1e-4f || Counted(l, index);
}

uint8_t Count(const Lock& l, uint32_t index, int32_t set) {
  if (index >= 0x80 || set >= 4) return 0;
  return l.count[set][index];
}

}  // namespace msm2::abilitylock
