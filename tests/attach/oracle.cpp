#include "oracle.h"

#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace oracle {
namespace {

#define MSABI __attribute__((ms_abi))

F2 g_powf = ::powf;
F1 g_cosf = ::cosf, g_tanf = ::tanf, g_sinf = ::sinf, g_expf = ::expf;

MSABI void* w_memset(void* d, int c, size_t n) { return std::memset(d, c, n); }
MSABI void* w_memmove(void* d, const void* s, size_t n) { return std::memmove(d, s, n); }
MSABI float w_powf(float x, float y) { return g_powf(x, y); }
MSABI float w_cosf(float x) { return g_cosf(x); }
MSABI float w_tanf(float x) { return g_tanf(x); }
MSABI float w_sinf(float x) { return g_sinf(x); }
MSABI float w_expf(float x) { return g_expf(x); }
MSABI void w_trap() {
  std::fprintf(stderr, "oracle: unexpected import call\n");
  std::abort();
}

template <class T>
T rd(const std::string& f, uint64_t off) {
  T v;
  std::memcpy(&v, f.data() + off, sizeof v);
  return v;
}

void set_slot(uint32_t rva, const void* p) { std::memcpy(reinterpret_cast<void*>(kBase + rva), &p, 8); }

}  // namespace

void set_crt(F2 powf_, F1 cosf_, F1 tanf_, F1 sinf_, F1 expf_) {
  g_powf = powf_, g_cosf = cosf_, g_tanf = tanf_, g_sinf = sinf_, g_expf = expf_;
}

void load() {
  static bool done = false;
  if (done) return;
  done = true;
  std::string path = std::string(getenv("HOME")) + "/Games/MSM2/Spider-Man2.exe";
  int fd = open(path.c_str(), O_RDONLY);
  if (fd < 0) { std::perror(path.c_str()); std::abort(); }
  off_t size = lseek(fd, 0, SEEK_END);
  std::string f(size, '\0');
  if (pread(fd, f.data(), size, 0) != size) std::abort();
  close(fd);
  uint32_t pe = rd<uint32_t>(f, 0x3c);
  uint16_t nsec = rd<uint16_t>(f, pe + 6), optsz = rd<uint16_t>(f, pe + 20);
  uint64_t opt = pe + 24;
  if (rd<uint64_t>(f, opt + 24) != kBase) std::abort();
  uint32_t image_size = rd<uint32_t>(f, opt + 56), hdr_size = rd<uint32_t>(f, opt + 60);
  void* m = mmap(reinterpret_cast<void*>(kBase), image_size, PROT_READ | PROT_WRITE | PROT_EXEC,
                 MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
  if (m != reinterpret_cast<void*>(kBase)) { std::perror("oracle mmap"); std::abort(); }
  std::memcpy(m, f.data(), hdr_size);
  uint64_t sec = opt + optsz;
  for (int i = 0; i < nsec; i++, sec += 40) {
    uint32_t vs = rd<uint32_t>(f, sec + 8), va = rd<uint32_t>(f, sec + 12);
    uint32_t rs = rd<uint32_t>(f, sec + 16), ro = rd<uint32_t>(f, sec + 20);
    std::memcpy(reinterpret_cast<char*>(kBase + va), f.data() + ro, rs < vs ? rs : vs);
  }
  // Import directory: every IAT slot traps unless listed below.
  uint32_t imp = rd<uint32_t>(f, opt + 112 + 8);
  for (uint64_t d = kBase + imp;; d += 20) {
    uint32_t iat;
    std::memcpy(&iat, reinterpret_cast<void*>(d + 16), 4);
    if (!iat) break;
    for (uint64_t s = kBase + iat; *reinterpret_cast<uint64_t*>(s); s += 8) set_slot(s - kBase, (void*)w_trap);
  }
  set_slot(0x529b360, (void*)w_memset);
  set_slot(0x529b368, (void*)w_memmove);
  set_slot(0x529b370, (void*)w_memmove);
  set_slot(0x529b810, (void*)w_powf);
  set_slot(0x529b840, (void*)w_sinf);
  set_slot(0x529b850, (void*)w_cosf);
  set_slot(0x529b860, (void*)w_expf);
  set_slot(0x529b890, (void*)w_tanf);
}

}  // namespace oracle
