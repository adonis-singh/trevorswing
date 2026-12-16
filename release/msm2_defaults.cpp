// Standalone Linux tool: runs Spider-Man2.exe's own constructors and SetDefaults() on Linux to extract
// bit-exact default object images directly from the player's Marvel's Spider-Man 2 installation.
// Zero Wine, zero recordings, zero hardcoded paths.
//
// Usage:
//   msm2_defaults <msm2_dir> <spec_file> <out_file>
//
// Spec lines (blank lines and '#' comments ignored):
//   <TypeName> <descriptor_rva_hex|-> <size_hex|->     (reflected type: descriptor ctor + vf11 SetDefaults if vtable in image)
//   @ctor <Name> <ctor_rva_hex> <size_hex>             (raw constructor RVA on zeroed buffer)
//   @mem  <Name> <rva_hex> <size_hex>                  (raw bytes from Spider-Man2.exe image at RVA)
//
// Output (little endian), compatible with TSWDF001 (gta/plugin/tools/wam_graph.py):
//   "TSWDF001", u32 count,
//   count x { u32 name_len, name, u32 descriptor_rva, u32 base_type_hash, u32 size, bytes[size] }
#include <asm/prctl.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "pe.h"

#define MSABI __attribute__((ms_abi))

namespace {

uint32_t Crc32Name(const std::string& s) {
  uint32_t v = 0xEDB88320u;
  for (unsigned char c : s) {
    uint32_t x = (v ^ c) & 0xff;
    for (int k = 0; k < 8; ++k) x = (x & 1) ? (x >> 1) ^ 0xEDB88320u : x >> 1;
    v = (v >> 8) ^ x;
  }
  return v;
}

MSABI void* StubMemset(void* p, int c, size_t n) { return std::memset(p, c, n); }
MSABI void* StubMemcpy(void* d, const void* s, size_t n) { return std::memcpy(d, s, n); }
MSABI void* StubMemmove(void* d, const void* s, size_t n) { return std::memmove(d, s, n); }
MSABI int StubMemcmp(const void* a, const void* b, size_t n) { return std::memcmp(a, b, n); }
MSABI size_t StubStrlen(const char* s) { return std::strlen(s); }
MSABI uint32_t StubThreadId() { return 1; }
MSABI void StubNop() {}
MSABI void StubInitThreadHeader(int32_t* p) { *p = -1; }
MSABI void StubInitThreadFooter(int32_t* p) { *p = 1; }

// Engine allocator 0x312bd60(allocator, size, name, align) and free 0x312c190 / similar.
MSABI void* StubAlloc(void*, uint64_t size, const char*, uint64_t align) {
  const size_t a = align < 16 ? 16 : size_t(align);
  const size_t sz = (size_t(size) + a - 1) & ~(a - 1);
  return std::aligned_alloc(a, sz ? sz : a);
}

// Common CRT math imports that some constructors call (sinf/cosf/tanf/sqrtf/etc.).
MSABI float StubSinf(float x) { return std::sin(x); }
MSABI float StubCosf(float x) { return std::cos(x); }
MSABI float StubTanf(float x) { return std::tan(x); }
MSABI float StubAsinf(float x) { return std::asin(x); }
MSABI float StubAcosf(float x) { return std::acos(x); }
MSABI float StubAtan2f(float y, float x) { return std::atan2(y, x); }
MSABI float StubPowf(float a, float b) { return std::pow(a, b); }
MSABI double StubSin(double x) { return std::sin(x); }
MSABI double StubCos(double x) { return std::cos(x); }
MSABI double StubTan(double x) { return std::tan(x); }
MSABI double StubPow(double a, double b) { return std::pow(a, b); }

void TrySetImport(const ts::PeImage& e, const std::string& key, const void* fn) {
  auto it = e.iat.find(key);
  if (it != e.iat.end()) *reinterpret_cast<const void**>(it->second) = fn;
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
  if (argc != 4) {
    std::fprintf(stderr, "usage: msm2_defaults <msm2_dir> <spec_file> <out_file>\n");
    return 2;
  }
  const std::string msm2Dir = argv[1];
  const ts::PeImage e = ts::PeImage::load(msm2Dir + "/Spider-Man2.exe");

  // Fake Windows TEB on %gs so MSVC magic statics (gs:[0x58], _Init_thread_epoch) work natively on Linux.
  alignas(64) static uint8_t teb[0x2000] = {};
  alignas(64) static uint8_t tlsBlock[0x2000] = {};
  alignas(64) static uint64_t tlsArray[64] = {};
  for (auto& p : tlsArray) p = reinterpret_cast<uint64_t>(tlsBlock);
  *reinterpret_cast<uint64_t*>(teb + 0x58) = reinterpret_cast<uint64_t>(tlsArray);
  *reinterpret_cast<int32_t*>(tlsBlock + 0x160) = 0;  // _Init_thread_epoch: run magic statics once
  syscall(SYS_arch_prctl, ARCH_SET_GS, teb);
  e.patch_jump(0x50673c8, reinterpret_cast<const void*>(&StubInitThreadHeader));
  e.patch_jump(0x506735c, reinterpret_cast<const void*>(&StubInitThreadFooter));

  // Wire CRT & OS imports needed by constructors.
  TrySetImport(e, "vcruntime140.dll!memset", reinterpret_cast<const void*>(&StubMemset));
  TrySetImport(e, "vcruntime140.dll!memcpy", reinterpret_cast<const void*>(&StubMemcpy));
  TrySetImport(e, "vcruntime140.dll!memmove", reinterpret_cast<const void*>(&StubMemmove));
  TrySetImport(e, "vcruntime140.dll!memcmp", reinterpret_cast<const void*>(&StubMemcmp));
  TrySetImport(e, "api-ms-win-crt-string-l1-1-0.dll!strlen", reinterpret_cast<const void*>(&StubStrlen));
  TrySetImport(e, "kernel32.dll!GetCurrentThreadId", reinterpret_cast<const void*>(&StubThreadId));
  TrySetImport(e, "kernel32.dll!EnterCriticalSection", reinterpret_cast<const void*>(&StubNop));
  TrySetImport(e, "kernel32.dll!LeaveCriticalSection", reinterpret_cast<const void*>(&StubNop));
  TrySetImport(e, "api-ms-win-crt-math-l1-1-0.dll!sinf", reinterpret_cast<const void*>(&StubSinf));
  TrySetImport(e, "api-ms-win-crt-math-l1-1-0.dll!cosf", reinterpret_cast<const void*>(&StubCosf));
  TrySetImport(e, "api-ms-win-crt-math-l1-1-0.dll!tanf", reinterpret_cast<const void*>(&StubTanf));
  TrySetImport(e, "api-ms-win-crt-math-l1-1-0.dll!asinf", reinterpret_cast<const void*>(&StubAsinf));
  TrySetImport(e, "api-ms-win-crt-math-l1-1-0.dll!acosf", reinterpret_cast<const void*>(&StubAcosf));
  TrySetImport(e, "api-ms-win-crt-math-l1-1-0.dll!atan2f", reinterpret_cast<const void*>(&StubAtan2f));
  TrySetImport(e, "api-ms-win-crt-math-l1-1-0.dll!powf", reinterpret_cast<const void*>(&StubPowf));
  TrySetImport(e, "api-ms-win-crt-math-l1-1-0.dll!sin", reinterpret_cast<const void*>(&StubSin));
  TrySetImport(e, "api-ms-win-crt-math-l1-1-0.dll!cos", reinterpret_cast<const void*>(&StubCos));
  TrySetImport(e, "api-ms-win-crt-math-l1-1-0.dll!tan", reinterpret_cast<const void*>(&StubTan));
  TrySetImport(e, "api-ms-win-crt-math-l1-1-0.dll!pow", reinterpret_cast<const void*>(&StubPow));

  // Patch engine heap allocator used by reflected constructors.
  e.patch_jump(0x312bd60, reinterpret_cast<const void*>(&StubAlloc));

  std::ifstream in(argv[2]);
  if (!in) {
    std::fprintf(stderr, "cannot open spec file %s\n", argv[2]);
    return 1;
  }
  std::vector<std::string> lines;
  for (std::string l; std::getline(in, l);) {
    if (!l.empty() && l.back() == '\r') l.pop_back();
    if (l.empty() || l[0] == '#') continue;
    lines.push_back(l);
  }

  std::ofstream out(argv[3], std::ios::binary);
  if (!out) {
    std::fprintf(stderr, "cannot open output file %s\n", argv[3]);
    return 1;
  }
  out.write("TSWDF001", 8);
  const uint32_t n = uint32_t(lines.size());
  out.write(reinterpret_cast<const char*>(&n), 4);

  auto inImage = [&](uint64_t va) { return va >= e.base && va < e.base + e.size; };
  auto inText = [&](uint64_t va) { return va >= e.base + 0x1000 && va < e.base + 0x5298b1c; };

  for (const std::string& l : lines) {
    std::istringstream ss(l);
    std::string tok;
    ss >> tok;
    if (tok == "@ctor") {
      std::string name, rvaText, sizeText;
      ss >> name >> rvaText >> sizeText;
      const uint64_t rva = std::stoull(rvaText, nullptr, 16);
      const uint32_t size = uint32_t(std::stoul(sizeText, nullptr, 16));
      std::vector<uint8_t> buf(size + 0x1000, 0);
      auto* obj = reinterpret_cast<uint8_t*>((reinterpret_cast<uintptr_t>(buf.data()) + 15) & ~uintptr_t(15));
      reinterpret_cast<MSABI void* (*)(void*)>(e.base + rva)(obj);
      const uint32_t len = uint32_t(name.size()), drva = uint32_t(rva), base = 0;
      out.write(reinterpret_cast<const char*>(&len), 4);
      out.write(name.data(), len);
      out.write(reinterpret_cast<const char*>(&drva), 4);
      out.write(reinterpret_cast<const char*>(&base), 4);
      out.write(reinterpret_cast<const char*>(&size), 4);
      out.write(reinterpret_cast<const char*>(obj), size);
    } else if (tok == "@mem") {
      std::string name, rvaText, sizeText;
      ss >> name >> rvaText >> sizeText;
      const uint64_t rva = std::stoull(rvaText, nullptr, 16);
      const uint32_t size = uint32_t(std::stoul(sizeText, nullptr, 16));
      const uint32_t len = uint32_t(name.size()), drva = uint32_t(rva), base = 0;
      out.write(reinterpret_cast<const char*>(&len), 4);
      out.write(name.data(), len);
      out.write(reinterpret_cast<const char*>(&drva), 4);
      out.write(reinterpret_cast<const char*>(&base), 4);
      out.write(reinterpret_cast<const char*>(&size), 4);
      out.write(reinterpret_cast<const char*>(e.at(rva)), size);
    } else {
      std::string name = tok, desc, sizeText;
      ss >> desc >> sizeText;
      const uint64_t d = desc == "-" ? FindDescriptor(e, name) : std::stoull(desc, nullptr, 16);
      const uint32_t size = sizeText == "-" ? e.ref<uint32_t>(d + 0x14) : uint32_t(std::stoul(sizeText, nullptr, 16));
      uint64_t ctor = 0;
      for (uint64_t off = 0x40; off < 0x140 && !ctor; off += 8)
        if (e.ref<uint64_t>(d + off) == 0xffffffffull && inText(e.ref<uint64_t>(d + off + 0x18)))
          ctor = e.ref<uint64_t>(d + off + 0x18);
      std::vector<uint8_t> buf(size + 0x1000, 0);
      auto* obj = reinterpret_cast<uint8_t*>((reinterpret_cast<uintptr_t>(buf.data()) + 15) & ~uintptr_t(15));
      if (ctor) {
        reinterpret_cast<MSABI void* (*)(void*)>(ctor)(obj);
        const uint64_t vt = *reinterpret_cast<uint64_t*>(obj);
        if (inImage(vt)) {
          const uint64_t vf11 = *reinterpret_cast<uint64_t*>(vt + 0x58);
          if (inText(vf11)) reinterpret_cast<MSABI void (*)(void*)>(vf11)(obj);
        }
      }
      const uint32_t len = uint32_t(name.size()), drva = uint32_t(d), base = e.ref<uint32_t>(d + 0x10);
      out.write(reinterpret_cast<const char*>(&len), 4);
      out.write(name.data(), len);
      out.write(reinterpret_cast<const char*>(&drva), 4);
      out.write(reinterpret_cast<const char*>(&base), 4);
      out.write(reinterpret_cast<const char*>(&size), 4);
      out.write(reinterpret_cast<const char*>(obj), size);
    }
  }
  std::printf("%u entries -> %s\n", n, argv[3]);
  return 0;
}
