#include "pe.h"

#include <sys/mman.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <vector>

namespace {

std::vector<std::string> g_trap_names;

[[noreturn]] void fail(const char* what, const std::string& arg) {
  std::fprintf(stderr, "pe: %s %s\n", what, arg.c_str());
  std::abort();
}

}  // namespace

extern "C" [[noreturn]] void ts_pe_trap_c(uint32_t index) {
  std::fprintf(stderr, "pe: unresolved import called: %s\n",
               index < g_trap_names.size() ? g_trap_names[index].c_str() : "?");
  std::abort();
}

// Import trap: r10d = import index (set by the per-import stub).
asm(R"(
  .text
  .globl ts_pe_trap
ts_pe_trap:
  mov %r10d, %edi
  and $-16, %rsp
  call ts_pe_trap_c
  ud2
)");
extern "C" void ts_pe_trap();

namespace ts {

static uint32_t u32(const std::vector<uint8_t>& f, size_t o) { uint32_t v; std::memcpy(&v, &f[o], 4); return v; }
static uint16_t u16(const std::vector<uint8_t>& f, size_t o) { uint16_t v; std::memcpy(&v, &f[o], 2); return v; }
static uint64_t u64(const std::vector<uint8_t>& f, size_t o) { uint64_t v; std::memcpy(&v, &f[o], 8); return v; }

PeImage PeImage::load(const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) fail("cannot open", path);
  std::vector<uint8_t> f((std::istreambuf_iterator<char>(in)), {});
  uint32_t pe = u32(f, 0x3c);
  if (u32(f, pe) != 0x4550) fail("not a PE file", path);
  uint16_t nsec = u16(f, pe + 6), opt_size = u16(f, pe + 20);
  size_t opt = pe + 24;
  if (u16(f, opt) != 0x20b) fail("not PE32+", path);
  PeImage img;
  img.path = path;
  img.base = u64(f, opt + 24);
  img.size = u32(f, opt + 56);
  uint32_t hdr_size = u32(f, opt + 60);
  void* want = reinterpret_cast<void*>(img.base);
  void* got = mmap(want, img.size, PROT_READ | PROT_WRITE | PROT_EXEC,
                   MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
  if (got != want) fail("cannot map at preferred base", path);
  std::memcpy(img.at(0), f.data(), hdr_size);
  size_t sec = opt + opt_size;
  for (int i = 0; i < nsec; ++i, sec += 40) {
    uint32_t vsize = u32(f, sec + 8), va = u32(f, sec + 12), rawsize = u32(f, sec + 16), raw = u32(f, sec + 20);
    uint32_t n = rawsize < vsize ? rawsize : vsize;
    if (n) std::memcpy(img.at(va), &f[raw], n);
  }
  // Exports.
  auto dir = [&](int i) { return img.ref<uint32_t>(opt + 112 + i * 8); };
  if (uint32_t e = dir(0)) {
    uint32_t nnames = img.ref<uint32_t>(e + 24);
    uint32_t funcs = img.ref<uint32_t>(e + 28), names = img.ref<uint32_t>(e + 32), ords = img.ref<uint32_t>(e + 36);
    for (uint32_t k = 0; k < nnames; ++k) {
      const char* name = reinterpret_cast<const char*>(img.at(img.ref<uint32_t>(names + 4 * k)));
      uint16_t ord = img.ref<uint16_t>(ords + 2 * k);
      img.exports[name] = img.base + img.ref<uint32_t>(funcs + 4 * ord);
    }
  }
  // Imports: every slot gets its own trap stub.
  if (uint32_t d = dir(1)) {
    std::vector<uint8_t*> stubs;
    for (;; d += 20) {
      uint32_t ilt = img.ref<uint32_t>(d), name_rva = img.ref<uint32_t>(d + 12), iat = img.ref<uint32_t>(d + 16);
      if (!name_rva) break;
      std::string dll = reinterpret_cast<const char*>(img.at(name_rva));
      for (auto& c : dll) c = (char)std::tolower((unsigned char)c);
      if (!ilt) ilt = iat;
      for (uint32_t k = 0;; ++k) {
        uint64_t ent = img.ref<uint64_t>(ilt + 8 * k);
        if (!ent) break;
        std::string name = (ent >> 63) ? "#" + std::to_string(ent & 0xffff)
                                       : reinterpret_cast<const char*>(img.at((uint32_t)ent + 2));
        std::string key = dll + "!" + name;
        uint32_t index = (uint32_t)g_trap_names.size();
        g_trap_names.push_back(img.path + ": " + key);
        auto* s = static_cast<uint8_t*>(mmap(nullptr, 32, PROT_READ | PROT_WRITE | PROT_EXEC,
                                             MAP_PRIVATE | MAP_ANONYMOUS, -1, 0));
        // mov r10d, index ; movabs r11, ts_pe_trap ; jmp r11
        uint64_t trap = reinterpret_cast<uint64_t>(&ts_pe_trap);
        uint8_t code[] = {0x41, 0xba, 0, 0, 0, 0, 0x49, 0xbb, 0, 0, 0, 0, 0, 0, 0, 0, 0x41, 0xff, 0xe3};
        std::memcpy(code + 2, &index, 4);
        std::memcpy(code + 8, &trap, 8);
        std::memcpy(s, code, sizeof code);
        img.ref<uint64_t>(iat + 8 * k) = reinterpret_cast<uint64_t>(s);
        img.iat[key] = img.base + iat + 8 * k;
      }
    }
  }
  return img;
}

void PeImage::patch_jump(uint64_t rva, const void* fn) const {
  uint8_t code[12] = {0x48, 0xb8, 0, 0, 0, 0, 0, 0, 0, 0, 0xff, 0xe0};
  uint64_t a = reinterpret_cast<uint64_t>(fn);
  std::memcpy(code + 2, &a, 8);
  std::memcpy(at(rva), code, sizeof code);
}

void PeImage::set_import(const std::string& dll_name, const void* fn) const {
  auto it = iat.find(dll_name);
  if (it == iat.end()) fail("no import", dll_name);
  *reinterpret_cast<const void**>(it->second) = fn;
}

uint64_t PeImage::export_va(const std::string& name) const {
  auto it = exports.find(name);
  if (it == exports.end()) fail("no export", name);
  return it->second;
}

}  // namespace ts
