#include "msm2/image.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <vector>

namespace msm2 {

namespace {

[[noreturn]] void Fail(const std::string& what) {
  std::fprintf(stderr, "msm2 image: %s\n", what.c_str());
  std::abort();
}

template <class T>
T Get(const uint8_t* p) {
  T v;
  std::memcpy(&v, p, sizeof v);
  return v;
}

}  // namespace

uint64_t loadImage(const std::string& msm2Dir) {
  static uint64_t base = 0;
  if (base) return base;
  const std::string path = msm2Dir + "/Spider-Man2.exe";
  std::ifstream in(path, std::ios::binary);
  if (!in) Fail("cannot open " + path);
  std::vector<uint8_t> head(0x1000);
  in.read(reinterpret_cast<char*>(head.data()), head.size());
  const uint32_t pe = Get<uint32_t>(&head[0x3c]);
  if (Get<uint32_t>(&head[pe]) != 0x4550) Fail(path + ": not a PE file");
  if (Get<uint32_t>(&head[pe + 8]) != kExeTimestamp) Fail(path + ": not Spider-Man2.exe v1.131.0.0");
  const uint16_t count = Get<uint16_t>(&head[pe + 6]), optSize = Get<uint16_t>(&head[pe + 20]);
  const uint8_t* opt = &head[pe + 24];
  const uint64_t preferred = Get<uint64_t>(opt + 24);
  const uint32_t imageSize = Get<uint32_t>(opt + 56);
  // data directory 5: base relocations
  const uint32_t relocVa = Get<uint32_t>(opt + 112 + 5 * 8), relocSize = Get<uint32_t>(opt + 112 + 5 * 8 + 4);
  struct Section {
    uint32_t va, vsize, raw, rawSize, flags;
  };
  std::vector<Section> secs;
  uint32_t lo = 0;
  for (uint16_t i = 0; i < count; i++) {
    const uint8_t* s = &head[pe + 24 + optSize + i * 40];
    secs.push_back({Get<uint32_t>(s + 12), Get<uint32_t>(s + 8), Get<uint32_t>(s + 20), Get<uint32_t>(s + 16),
                    Get<uint32_t>(s + 36)});
    if (!std::strncmp(reinterpret_cast<const char*>(s), ".rdata", 8)) lo = secs.back().va;
  }
  if (!lo) Fail(path + ": no .rdata");
  // the sections from .rdata to the end of the image; the code before .rdata stays out
  uint8_t* mem = static_cast<uint8_t*>(std::calloc(imageSize - lo, 1));
  if (!mem) Fail("cannot allocate the image");
  const uint64_t b = uint64_t(mem) - lo;
  for (const Section& s : secs) {
    if (s.va < lo) continue;
    if (s.flags & 0x20000000) Fail(path + ": code section after .rdata");
    in.seekg(s.raw);
    in.read(reinterpret_cast<char*>(b + s.va), std::min(s.rawSize, s.vsize));
    if (!in) Fail(path + ": short read");
  }
  if (relocVa < lo) Fail(path + ": relocations outside the loaded range");
  const uint64_t delta = b - preferred;
  for (uint32_t at = relocVa; at < relocVa + relocSize;) {
    const uint8_t* block = reinterpret_cast<uint8_t*>(b + at);
    const uint32_t page = Get<uint32_t>(block), size = Get<uint32_t>(block + 4);
    for (uint32_t e = 8; e < size; e += 2) {
      const uint16_t entry = Get<uint16_t>(block + e);
      const uint32_t rva = page + (entry & 0xfff);
      if (entry >> 12 == 0) continue;  // block padding
      if (entry >> 12 != 10) Fail(path + ": relocation type other than DIR64");
      if (rva < lo) continue;
      uint8_t* p = reinterpret_cast<uint8_t*>(b + rva);
      const uint64_t v = Get<uint64_t>(p) + delta;
      std::memcpy(p, &v, 8);
    }
    at += size;
  }
  base = b;
  return base;
}

}  // namespace msm2
