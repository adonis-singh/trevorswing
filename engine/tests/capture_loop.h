// A recorded GTA step run on engine memory: the player's exe mapped by tse::mapGtaImage and an object graph loaded
// from a ped_image.py capture (tse::GtaCapture), with the rules of the dump replays' --loop: bytes some dump covers
// carry over between calls, the rest goes back to the capture before each call (block pages from their loaded
// bytes, image pages a call wrote from the copy taken at their first write); before each call its memory is
// compared with the call's pre dumps (4-byte words at the mapped addresses, recorded pointers mapped), then the
// dumps are applied. The image is read-only between writes: the SIGSEGV handler passes write faults on it to
// capture_image_write.
#pragma once
#include <sys/mman.h>

#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "../../tests/common/recording.h"
#include "tse/gta_capture.h"
#include "tse/gta_image.h"

namespace cl {

inline tse::GtaImageRange g_image;
inline std::vector<uint64_t> g_dirty;                         // image pages written since the last reset
inline std::map<uint64_t, std::vector<uint8_t>> g_image_base;  // each written image page before its first write

inline bool in_image(uint64_t a) { return a >= g_image.lo && a < g_image.hi; }

// From the SIGSEGV handler on a write fault in the image: the page writable and recorded. True when it was one.
inline bool capture_image_write(uint64_t a) {
  if (!in_image(a)) return false;
  uint64_t page = a & ~0xfffull;
  if (!g_image_base.count(page)) g_image_base[page].assign((uint8_t*)page, (uint8_t*)page + 0x1000);
  mprotect((void*)page, 0x1000, PROT_READ | PROT_WRITE);
  g_dirty.push_back(page);
  return true;
}

inline std::vector<const ts::Dump*> memory_dumps(const ts::CallRecord& r) {
  std::vector<const ts::Dump*> v;
  for (auto& d : r.dumps)
    if (d.ok && d.kind == 0) v.push_back(&d);
  return v;
}

inline std::string label_of(const ts::Call& c, uint16_t id) {
  for (auto& dd : c.hook->dumps)
    if (dd.id == id) return dd.label;
  return "?";
}

class CaptureLoop {
 public:
  // calls: every call whose pre dumps the loop applies (their bytes are inputs, not reset).
  CaptureLoop(tse::GtaCapture& cap, const std::vector<const ts::Call*>& calls) : cap_(cap) {
    for (auto* c : calls)
      for (auto* d : memory_dumps(*c->pre))
        for (size_t k = 0; k < d->data.size();) {
          uint64_t at = cap_.map(d->addr + k);
          size_t n = std::min<size_t>(0x1000 - ((d->addr + k) & 0xfff), d->data.size() - k);
          if (at) {
            auto& cv = covered_[at & ~0xfffull];
            if (cv.empty()) cv.assign(0x1000, 0);
            std::memset(cv.data() + (at & 0xfff), 1, n);
          }
          k += n;
        }
    for (auto [lo, hi] : cap_.blockRanges()) block_base_.push_back({lo, std::vector<uint8_t>((uint8_t*)lo, (uint8_t*)hi)});
  }

  void reset() {
    for (auto& [lo, bytes] : block_base_)
      for (size_t o = 0; o < bytes.size(); o += 0x1000) restore(lo + o, bytes.data() + o);
    for (auto& [page, bytes] : g_image_base) restore(page, bytes.data());
  }

  // Bytes [o, o + n) of a dump at their mapped addresses; 8-byte words that point into the capture mapped too.
  void put(const ts::Dump* d, uint32_t o, uint32_t n) {
    for (uint32_t k = o; k < o + n; k += 4) {
      uint64_t at = cap_.map(d->addr + k);
      if (!at) {
        unmapped++;
        continue;
      }
      std::memcpy((void*)at, d->data.data() + k, 4);
    }
    for (uint32_t k = (8 - d->addr % 8) % 8; k + 8 <= d->data.size(); k += 8) {
      if (k + 8 <= o || k >= o + n) continue;
      uint64_t v, at = cap_.map(d->addr + k);
      std::memcpy(&v, d->data.data() + k, 8);
      if (uint64_t m = cap_.map(v); m && at) std::memcpy((void*)at, &m, 8);
    }
  }
  void apply(const ts::Dump* d) { put(d, 0, d->data.size() & ~3u); }

  // Memory vs a pre dump, per 4-byte word: "<hook> <label> +<offset>" -> calls differing, calls compared, first.
  void compare(const ts::Call& c, const ts::Dump* d) {
    for (uint32_t o = 0; o + 4 <= d->data.size(); o += 4) {
      uint64_t at = cap_.map(d->addr + o);
      if (!at) continue;
      uint32_t want, got;
      std::memcpy(&want, d->data.data() + o, 4);
      uint64_t v8;
      if ((d->addr + o) % 8 == 0 && o + 8 <= d->data.size()) {
        std::memcpy(&v8, d->data.data() + o, 8);
        if (uint64_t m = cap_.map(v8)) want = (uint32_t)m;
      } else if ((d->addr + o) % 8 == 4 && o >= 4) {
        std::memcpy(&v8, d->data.data() + o - 4, 8);
        if (uint64_t m = cap_.map(v8)) want = (uint32_t)(m >> 32);
      }
      std::memcpy(&got, (void*)at, 4);
      char k[96];
      std::snprintf(k, sizeof k, "%s %s +0x%x", c.hook->name.c_str(), label_of(c, d->id).c_str(), o);
      Word& w = words[k];
      w.compared++;
      if (got != want && w.differ++ == 0) w.got = got, w.want = want, w.frame = c.frame;
    }
  }

  // The differing words, as --loop writes them; returns how many.
  uint64_t write(const char* path) const {
    FILE* f = std::fopen(path, "w");
    uint64_t differ = 0;
    for (auto& [k, w] : words) {
      if (!w.differ) continue;
      differ++;
      std::fprintf(f, "%s %lu/%lu frame %lu memory %08x recorded %08x\n", k.c_str(), (unsigned long)w.differ,
                   (unsigned long)w.compared, (unsigned long)w.frame, w.got, w.want);
    }
    std::fclose(f);
    return differ;
  }

  struct Word {
    uint64_t differ = 0, compared = 0, frame = 0;
    uint32_t got = 0, want = 0;
  };
  std::map<std::string, Word> words;
  uint64_t unmapped = 0;  // dumped words outside the capture

 private:
  void restore(uint64_t page, const uint8_t* base) {
    auto cv = covered_.find(page);
    if (cv == covered_.end()) return (void)std::memcpy((void*)page, base, 0x1000);
    for (uint32_t o = 0; o < 0x1000; o++)
      if (!cv->second[o]) ((uint8_t*)page)[o] = base[o];
  }
  tse::GtaCapture& cap_;
  std::map<uint64_t, std::vector<uint8_t>> covered_;
  std::vector<std::pair<uint64_t, std::vector<uint8_t>>> block_base_;
};

}  // namespace cl
