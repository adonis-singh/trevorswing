#include "pe.h"

#include <sys/mman.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <vector>

namespace pe {

[[noreturn]] static void die(const std::string& m) {
  std::fprintf(stderr, "pe: %s\n", m.c_str());
  std::abort();
}

template <class T>
static T rd(const uint8_t* p) {
  T v;
  std::memcpy(&v, p, sizeof v);
  return v;
}

uint64_t Image::export_va(const std::string& name) const {
  auto it = exports.find(name);
  if (it == exports.end()) die(path + ": no export " + name);
  return it->second;
}

Image map(const std::string& path, uint64_t base) {
  std::ifstream f(path, std::ios::binary);
  if (!f) die("cannot open " + path);
  std::vector<uint8_t> raw((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  const uint8_t* p = raw.data();
  uint32_t nt = rd<uint32_t>(p + 0x3c);
  if (rd<uint32_t>(p + nt) != 0x4550) die(path + ": not PE");
  const uint8_t* fh = p + nt + 4;
  uint16_t nsec = rd<uint16_t>(fh + 2), optsz = rd<uint16_t>(fh + 16);
  const uint8_t* oh = fh + 20;
  if (rd<uint16_t>(oh) != 0x20b) die(path + ": not PE32+");
  Image img;
  img.path = path;
  uint64_t preferred = rd<uint64_t>(oh + 24);
  img.base = base ? base : preferred;
  img.size = rd<uint32_t>(oh + 56);
  uint32_t hdrsz = rd<uint32_t>(oh + 60);
  void* m = mmap((void*)img.base, img.size, PROT_READ | PROT_WRITE | PROT_EXEC,
                 MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
  if (m != (void*)img.base) die(path + ": cannot map at its base");
  uint8_t* mem = (uint8_t*)m;
  std::memcpy(mem, p, hdrsz);
  const uint8_t* sh = oh + optsz;
  for (int i = 0; i < nsec; ++i, sh += 40) {
    uint32_t vsz = rd<uint32_t>(sh + 8), va = rd<uint32_t>(sh + 12), rsz = rd<uint32_t>(sh + 16),
             rptr = rd<uint32_t>(sh + 20);
    uint32_t n = std::min(vsz ? vsz : rsz, rsz);
    if (n) std::memcpy(mem + va, p + rptr, n);
  }
  // base relocations (IMAGE_REL_BASED_DIR64 blocks of data directory 5)
  uint32_t rrva = rd<uint32_t>(oh + 152), rsz = rd<uint32_t>(oh + 156);
  for (uint32_t o = 0; img.base != preferred && o < rsz;) {
    uint32_t page = rd<uint32_t>(mem + rrva + o), bsz = rd<uint32_t>(mem + rrva + o + 4);
    for (uint32_t k = 8; k < bsz; k += 2) {
      uint16_t e = rd<uint16_t>(mem + rrva + o + k);
      if (e >> 12 == 10) {
        uint64_t v = rd<uint64_t>(mem + page + (e & 0xfff)) - preferred + img.base;
        std::memcpy(mem + page + (e & 0xfff), &v, 8);
      } else if (e >> 12) {
        die(path + ": unsupported relocation type");
      }
    }
    o += bsz;
  }
  // exports
  uint32_t erva = rd<uint32_t>(oh + 112), esz = rd<uint32_t>(oh + 116);
  if (erva) {
    const uint8_t* e = mem + erva;
    uint32_t nnames = rd<uint32_t>(e + 24), funcs = rd<uint32_t>(e + 28), names = rd<uint32_t>(e + 32),
             ords = rd<uint32_t>(e + 36);
    for (uint32_t i = 0; i < nnames; ++i) {
      const char* nm = (const char*)mem + rd<uint32_t>(mem + names + 4 * i);
      uint16_t ord = rd<uint16_t>(mem + ords + 2 * i);
      uint32_t frva = rd<uint32_t>(mem + funcs + 4 * ord);
      if (frva >= erva && frva < erva + esz) continue;  // forwarder
      img.exports[nm] = img.base + frva;
    }
  }
  return img;
}

void (*on_unresolved)(const char* import) = nullptr;

namespace {
std::vector<std::string>* g_stub_names;

extern "C" [[noreturn]] void pe_unresolved(uint64_t idx) {
  if (pe::on_unresolved) pe::on_unresolved((*g_stub_names)[idx].c_str());
  std::fprintf(stderr, "pe: call to unresolved import %s\n", (*g_stub_names)[idx].c_str());
  std::abort();
}

uint64_t make_stub(uint64_t idx) {
  static uint8_t* page = nullptr;
  static size_t used = 0;
  const size_t cap = 1 << 20;
  if (!page) {
    page = (uint8_t*)mmap(nullptr, cap, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (page == MAP_FAILED) die("stub page");
  }
  if (used + 32 > cap) die("too many stubs");
  uint8_t* s = page + used;
  used += 32;
  uint8_t code[] = {0x48, 0x83, 0xec, 0x08,        // sub rsp, 8
                    0x48, 0xbf, 0, 0, 0, 0, 0, 0, 0, 0,  // movabs rdi, idx
                    0x48, 0xb8, 0, 0, 0, 0, 0, 0, 0, 0,  // movabs rax, pe_unresolved
                    0xff, 0xd0};                     // call rax
  uint64_t fn = (uint64_t)&pe_unresolved;
  std::memcpy(code + 6, &idx, 8);
  std::memcpy(code + 16, &fn, 8);
  std::memcpy(s, code, sizeof code);
  return (uint64_t)s;
}
}  // namespace

void bind_imports(Image& img, const std::function<uint64_t(const std::string&, const std::string&)>& resolve) {
  if (!g_stub_names) g_stub_names = new std::vector<std::string>;
  uint8_t* mem = (uint8_t*)img.base;
  uint32_t nt = rd<uint32_t>(mem + 0x3c);
  const uint8_t* oh = mem + nt + 24;
  uint32_t irva = rd<uint32_t>(oh + 120);
  if (!irva) return;
  for (const uint8_t* d = mem + irva; rd<uint32_t>(d + 12); d += 20) {
    std::string dll = (const char*)mem + rd<uint32_t>(d + 12);
    std::transform(dll.begin(), dll.end(), dll.begin(), ::tolower);
    uint32_t oft = rd<uint32_t>(d), ft = rd<uint32_t>(d + 16);
    uint8_t* lookup = mem + (oft ? oft : ft);
    uint8_t* iat = mem + ft;
    for (int i = 0;; ++i) {
      uint64_t t = rd<uint64_t>(lookup + 8 * i);
      if (!t) break;
      std::string name = (t >> 63) ? "#" + std::to_string(t & 0xffff) : std::string((const char*)mem + (t & 0x7fffffff) + 2);
      uint64_t addr = resolve(dll, name);
      if (!addr) {
        g_stub_names->push_back(dll + "!" + name);
        addr = make_stub(g_stub_names->size() - 1);
      }
      std::memcpy(iat + 8 * i, &addr, 8);
    }
  }
}

}  // namespace pe
