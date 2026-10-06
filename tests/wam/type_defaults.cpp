// Default images of reflected config types for gta/plugin/tools/wam_graph.py: each type's object as MSM2 makes it
// before an asset's values are loaded into it, by running Spider-Man2.exe's own code: the constructor (the reflect
// descriptor's function 0x18 after its second-section 0xffffffff marker) and then vf11 (+0x58, the class's
// SetDefaults, e.g. WAMHeroStateType_Air 0x1961430: MaxAirSnapDistanceXZ 7, MaxAirSnapDistanceY 3.5,
// MaxInitialSpeedWithNoTarget -1). A type without members (not in data/re/reflect.tsv, descriptor "-") is found by
// its descriptor's first two words: the name string and its crc32; its size is the descriptor's +0x14. Needs the game files.
// Usage: wam_type_defaults <types file: "name descriptor_rva|- size|-" lines (hex)> <out>
// Out (little endian): "TSWDF001", u32 n, n x {u32 name length, name, u32 descriptor rva, u32 base type hash (descriptor +0x10), u32 size,
// size bytes}.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "oracle.h"

#define MSABI __attribute__((ms_abi))

namespace {

uint32_t Crc32Name(const std::string& s) {  // Insomniac's type/field name crc (msm2lib.core.crc32_name)
  uint32_t v = 0xEDB88320u;
  for (unsigned char c : s) {
    uint32_t x = (v ^ c) & 0xff;
    for (int k = 0; k < 8; ++k) x = (x & 1) ? (x >> 1) ^ 0xEDB88320u : x >> 1;
    v = (v >> 8) ^ x;
  }
  return v;
}

// rva of the descriptor whose +0 points at the string `name` and whose +8 is crc32(name).
MSABI void* Memset(void* p, int c, size_t n) { return std::memset(p, c, n); }
MSABI uint32_t ThreadId() { return 1; }
// 0x312bd60(allocator, size, name, align): the engine heap.
MSABI void* Alloc(void*, uint64_t size, const char*, uint64_t align) {
  return std::aligned_alloc(align < 16 ? 16 : align, (size + 15) & ~uint64_t(15));
}

uint64_t FindDescriptor(const ts::PeImage& e, const std::string& name) {
  const uint32_t crc = Crc32Name(name);
  const std::string needle = name + std::string(1, '\0');
  const uint8_t* img = e.at(0);
  for (uint64_t s = 0; s + needle.size() < e.size; ++s) {
    if (std::memcmp(img + s, needle.data(), needle.size()) != 0) continue;
    const uint64_t va = e.base + s;
    for (uint64_t d = 0; d + 16 < e.size; d += 8)
      if (std::memcmp(img + d, &va, 8) == 0 && std::memcmp(img + d + 8, &crc, 4) == 0) return d;
  }
  throw std::runtime_error("no descriptor for " + name);
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) {
    std::fprintf(stderr, "usage: wam_type_defaults <types> <out>\n");
    return 2;
  }
  ts::Oracle& o = ts::Oracle::get();
  const ts::PeImage& e = o.exe;
  std::ifstream in(argv[1]);
  std::ofstream out(argv[2], std::ios::binary);
  std::vector<std::string> lines;
  for (std::string l; std::getline(in, l);)
    if (!l.empty()) lines.push_back(l);
  out.write("TSWDF001", 8);
  const uint32_t n = uint32_t(lines.size());
  out.write(reinterpret_cast<const char*>(&n), 4);
  auto inImage = [&](uint64_t va) { return va >= e.base && va < e.base + e.size; };
  auto inText = [&](uint64_t va) { return va >= e.base + 0x1000 && va < e.base + 0x5298b1c; };  // .text (data/re/sections.txt)
  e.set_import("vcruntime140.dll!memset", reinterpret_cast<const void*>(&Memset));
  e.set_import("kernel32.dll!GetCurrentThreadId", reinterpret_cast<const void*>(&ThreadId));
  e.patch_jump(0x312bd60, reinterpret_cast<const void*>(&Alloc));
  for (const std::string& l : lines) {
    std::istringstream ss(l);
    std::string name, desc, sizeText;
    ss >> name >> desc >> sizeText;
    const uint64_t d = desc == "-" ? FindDescriptor(e, name) : std::stoull(desc, nullptr, 16);
    const uint32_t size = sizeText == "-" ? e.ref<uint32_t>(d + 0x14) : uint32_t(std::stoul(sizeText, nullptr, 16));
    uint64_t ctor = 0;
    for (uint64_t off = 0x40; off < 0x140 && !ctor; off += 8)
      if (e.ref<uint64_t>(d + off) == 0xffffffffull && inText(e.ref<uint64_t>(d + off + 0x18)))
        ctor = e.ref<uint64_t>(d + off + 0x18);
    if (!ctor) throw std::runtime_error("no constructor in the descriptor of " + name);
    std::vector<uint8_t> buf(size + 0x1000, 0);
    auto* obj = reinterpret_cast<uint8_t*>((reinterpret_cast<uintptr_t>(buf.data()) + 15) & ~uintptr_t(15));
    reinterpret_cast<MSABI void* (*)(void*)>(ctor)(obj);
    // A plain struct (WAMSelectorTagList: no vtable) has only its constructor.
    const uint64_t vt = *reinterpret_cast<uint64_t*>(obj);
    if (inImage(vt)) reinterpret_cast<MSABI void (*)(void*)>(*reinterpret_cast<uint64_t*>(vt + 0x58))(obj);
    const uint32_t len = uint32_t(name.size()), drva = uint32_t(d), base = e.ref<uint32_t>(d + 0x10);
    out.write(reinterpret_cast<const char*>(&len), 4);
    out.write(name.data(), len);
    out.write(reinterpret_cast<const char*>(&drva), 4);
    out.write(reinterpret_cast<const char*>(&base), 4);
    out.write(reinterpret_cast<const char*>(&size), 4);
    out.write(reinterpret_cast<const char*>(obj), size);
  }
  std::printf("%u types -> %s\n", n, argv[2]);
  return 0;
}
