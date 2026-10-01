// Replays recorded calls of GTA's vehicle integrator job 0xf27cf0 (gta-re/hook/specs/vehicle.spec) twice: on the
// original code in the mapped GTA5_Enhanced dump, then on the engine's translation (tse::veh::integrateJob). Every
// pre dump is mapped back at its recorded address (bytes no dump covers are 0xcd) and pointers into the live image
// are rebased to the dump's preferred base; image globals go into the mapped image for the original and into the
// engine's tse::veh::gd* arrays for the port. Each pass's writes are compared with the post dumps. Before that, the
// engine's sub-handling type table is checked against the vtables' own getters and the vendored CRT functions
// against Wine's ucrtbase.
//   tse_vehicle_replay <recording dir> <GTA5_Enhanced.dump.exe>
#include <asm/prctl.h>
#include <bit>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <ucontext.h>
#include <unistd.h>
#include <vector>
#include <xmmintrin.h>

#include "../../tests/common/recording.h"
#include "../../tests/math/pe.h"
#include "msm2/math.h"
#include "tse/vehicle.h"

#define MSABI __attribute__((ms_abi))

namespace {

constexpr uint64_t kPreferred = 0x140000000;
pe::Image g_exe, g_ucrt;
uint64_t g_live = 0;

MSABI uint64_t stub_zero() { return 0; }
MSABI void stub_void() {}
uint8_t g_thread_data[4096];
MSABI void* stub_tlsget(uint32_t) { return g_thread_data; }

void load_images(const std::string& exe) {
  std::string home = getenv("HOME");
  g_ucrt = pe::map(home + "/Games/prefixes/gta5/pfx/drive_c/windows/system32/ucrtbase.dll");
  pe::bind_imports(g_ucrt, [](const std::string&, const std::string& n) -> uint64_t {
    if (n == "GetLastError" || n == "__wine_dbg_get_channel_flags" || n == "IsBadStringPtrA") return (uint64_t)&stub_zero;
    if (n == "SetLastError") return (uint64_t)&stub_void;
    if (n == "TlsGetValue") return (uint64_t)&stub_tlsget;
    return 0;
  });
  for (uint8_t* q = (uint8_t*)g_ucrt.base; q + 8 < (uint8_t*)(g_ucrt.base + g_ucrt.size); ++q)
    if (q[0] == 0xff && std::memcmp(q + 1, "msvcrt", 7) == 0) q[0] = 0;
  g_exe = pe::map(exe);
  pe::bind_imports(g_exe, [](const std::string& dll, const std::string& n) -> uint64_t {
    if (dll.rfind("api-ms-win-crt-", 0) == 0 || dll == "ucrtbase.dll") {
      auto it = g_ucrt.exports.find(n);
      return it == g_ucrt.exports.end() ? 0 : it->second;
    }
    return 0;
  });
}

// Game worker threads: FTZ|DAZ; a fake TEB whose TLS slots make every thread-safe static look initialised
// (MSVC's _Init_thread_header is entered only when the thread's epoch is below the guard).
alignas(16) uint8_t g_teb[0x2000];
alignas(16) uint64_t g_tls_slots[64];
alignas(16) uint8_t g_tls_block[0x4000];
void thread_setup() {
  _mm_setcsr(_mm_getcsr() | 0x8040);
  uint64_t self = (uint64_t)g_teb;
  std::memcpy(g_teb + 0x30, &self, 8);
  std::memset(g_tls_block, 0x7f, sizeof g_tls_block);
  for (auto& s : g_tls_slots) s = (uint64_t)g_tls_block;
  uint64_t slots = (uint64_t)g_tls_slots;
  std::memcpy(g_teb + 0x58, &slots, 8);
  if (syscall(SYS_arch_prctl, ARCH_SET_GS, self) != 0) {
    std::perror("arch_prctl");
    std::abort();
  }
}

void on_segv(int, siginfo_t* si, void* ctx) {
  uint64_t rip = ((ucontext_t*)ctx)->uc_mcontext.gregs[REG_RIP];
  char buf[160];
  int n = std::snprintf(buf, sizeof buf, "SIGSEGV at %p, rip %#lx (rva %#lx)\n", si->si_addr, (unsigned long)rip,
                        (unsigned long)(rip - g_exe.base));
  (void)!write(2, buf, n);
  _exit(2);
}

bool in_live(uint64_t v) { return v >= g_live && v < g_live + g_exe.size; }

// Pointers into the live image (8-byte aligned words) to the mapped image.
void rebase(uint8_t* p, size_t n, uint64_t addr) {
  for (size_t off = (8 - addr % 8) % 8; off + 8 <= n; off += 8) {
    uint64_t v;
    std::memcpy(&v, p + off, 8);
    if (in_live(v)) {
      v = v - g_live + kPreferred;
      std::memcpy(p + off, &v, 8);
    }
  }
}

// Pages mapped at recorded heap addresses for one call.
struct Heap {
  std::vector<std::pair<uint64_t, uint64_t>> runs;
  void map(const std::vector<const ts::Dump*>& dumps) {
    std::map<uint64_t, bool> pages;
    for (auto* d : dumps)
      for (uint64_t p = d->addr & ~0xfffull; p < d->addr + d->data.size(); p += 0x1000) pages[p] = true;
    for (auto it = pages.begin(); it != pages.end();) {
      uint64_t lo = it->first, hi = lo + 0x1000;
      for (++it; it != pages.end() && it->first == hi; ++it) hi += 0x1000;
      void* m = mmap((void*)lo, hi - lo, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
      if (m != (void*)lo) {
        std::fprintf(stderr, "cannot map recorded heap %#lx-%#lx\n", (unsigned long)lo, (unsigned long)hi);
        std::abort();
      }
      std::memset(m, 0xcd, hi - lo);
      runs.push_back({lo, hi});
    }
    for (auto* d : dumps) {
      std::memcpy((void*)d->addr, d->data.data(), d->data.size());
      rebase((uint8_t*)d->addr, d->data.size(), d->addr);
    }
  }
  void unmap() {
    for (auto [lo, hi] : runs) munmap((void*)lo, hi - lo);
    runs.clear();
  }
};

std::vector<const ts::Dump*> memory_dumps(const ts::CallRecord& r) {
  std::vector<const ts::Dump*> v;
  for (auto& d : r.dumps)
    if (d.ok && d.kind == 0) v.push_back(&d);
  return v;
}

std::string label_of(const ts::Call& c, uint16_t id) {
  for (auto& dd : c.hook->dumps)
    if (dd.id == id) return dd.label;
  return "?";
}

struct Global {
  uint64_t rva;
  uint8_t* port;
  size_t size;
};
const Global kGlobals[] = {
    {0x28cae00, tse::veh::gd28cae00, sizeof tse::veh::gd28cae00}, {0x2e97260, tse::veh::gd2e97260, sizeof tse::veh::gd2e97260},
    {0x2e97500, tse::veh::gd2e97500, sizeof tse::veh::gd2e97500}, {0x4356800, tse::veh::gd4356800, sizeof tse::veh::gd4356800},
    {0x43dfb20, tse::veh::gd43dfb20, sizeof tse::veh::gd43dfb20}, {0x44556b0, tse::veh::gd44556b0, sizeof tse::veh::gd44556b0},
    {0x4469700, tse::veh::gd4469700, sizeof tse::veh::gd4469700}, {0x4714900, tse::veh::gd4714900, sizeof tse::veh::gd4714900},
    {0x471d920, tse::veh::gd471d920, sizeof tse::veh::gd471d920}, {0x481dc00, tse::veh::gd481dc00, sizeof tse::veh::gd481dc00},
};

// The engine's .data copies from the mapped image (after the pre dumps were written into it).
void load_port_globals() {
  for (auto& g : kGlobals) std::memcpy(g.port, (const uint8_t*)(g_exe.base + g.rva), g.size);
}

int check_types() {
  ts::Checker chk{"subHandlingType vs vtable slot 2"};
  for (uint64_t vt : {0x2643ff0, 0x263dfc0, 0x263dfe0, 0x263e020, 0x263e000, 0x263e060, 0x263e080, 0x263e0a0, 0x263e040,
                      0x263e0c0}) {
    for (int32_t flying : {1, 2}) {
      alignas(16) uint8_t obj[0x100] = {};
      uint64_t v = kPreferred + vt;
      std::memcpy(obj, &v, 8);
      std::memcpy(obj + 0xc8, &flying, 4);
      uint64_t fn;
      std::memcpy(&fn, (const void*)(g_exe.base + vt + 0x10), 8);
      int32_t want = ((MSABI int32_t (*)(void*))fn)(obj);
      int32_t got = tse::veh::subHandlingType((uint64_t)obj);
      char what[48];
      std::snprintf(what, sizeof what, "vtable %#lx flying %d", (unsigned long)vt, flying);
      chk.eq_bytes({(const uint8_t*)&got, 4}, {(const uint8_t*)&want, (const uint8_t*)&want + 4}, what, 0);
    }
  }
  return chk.report();
}

// Every float pattern in steps of 997 plus the specials, both arguments for atan2f.
int check_crt() {
  ts::Checker chk{"vendored crt vs ucrtbase"};
  auto f1 = [&](const char* name, float (*mine)(float)) {
    auto ref = (MSABI float (*)(float))g_ucrt.exports.at(name);
    uint64_t bad = 0;
    for (uint64_t u = 0; u < (1ull << 32); u += 997) {
      uint32_t b = (uint32_t)u;
      float x;
      std::memcpy(&x, &b, 4);
      float w = ref(x), g = mine(x);
      if (std::memcmp(&w, &g, 4) != 0 && bad++ < 4)
        std::printf("  %s(%08x): ucrtbase %08x, port %08x\n", name, b, std::bit_cast<uint32_t>(w), std::bit_cast<uint32_t>(g));
    }
    std::printf("  %s: %lu mismatches\n", name, (unsigned long)bad);
    chk.eq_bytes({(const uint8_t*)&bad, 8}, std::vector<uint8_t>(8, 0), name, 0);
  };
  f1("sqrtf", msm2::crt_sqrtf);
  f1("acosf", msm2::crt_acosf);
  auto ref2 = (MSABI float (*)(float, float))g_ucrt.exports.at("atan2f");
  uint64_t bad = 0;
  for (uint64_t u = 0; u < (1ull << 32); u += 2097143)
    for (uint64_t v = 0; v < (1ull << 32); v += 2097169) {
      uint32_t by = (uint32_t)u, bx = (uint32_t)v;
      float y, x;
      std::memcpy(&y, &by, 4);
      std::memcpy(&x, &bx, 4);
      float w = ref2(y, x), g = msm2::crt_atan2f(y, x);
      if (std::memcmp(&w, &g, 4) != 0 && bad++ < 4)
        std::printf("  atan2f(%08x, %08x): ucrtbase %08x, port %08x\n", by, bx, std::bit_cast<uint32_t>(w), std::bit_cast<uint32_t>(g));
    }
  std::printf("  atan2f: %lu mismatches\n", (unsigned long)bad);
  chk.eq_bytes({(const uint8_t*)&bad, 8}, std::vector<uint8_t>(8, 0), "atan2f", 0);
  return chk.report();
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) {
    std::fprintf(stderr, "usage: %s <recording dir> <GTA5_Enhanced.dump.exe>\n", argv[0]);
    return 2;
  }
  setvbuf(stdout, nullptr, _IOLBF, 0);
  auto rec = ts::Recording::load(argv[1]);
  load_images(argv[2]);
  g_live = rec.image_base;
  struct sigaction sa = {};
  sa.sa_sigaction = on_segv;
  sa.sa_flags = SA_SIGINFO;
  sigaction(SIGSEGV, &sa, nullptr);
  sigaction(SIGBUS, &sa, nullptr);
  thread_setup();
  int fail = check_types() | check_crt();
  auto job = (MSABI uint64_t (*)(uint64_t))g_exe.va(0xf27cf0);

  ts::Checker orig{"veh_integrate original vs recording"}, port{"veh_integrate port vs recording"};
  std::map<std::string, uint64_t> bad_orig, bad_port;
  auto calls = rec.calls("veh_integrate");
  auto compare = [&](const ts::Call& c, ts::Checker& chk, std::map<std::string, uint64_t>& bad) {
    for (auto* d : memory_dumps(*c.post)) {
      std::vector<uint8_t> want = d->data;
      rebase(want.data(), want.size(), d->addr);
      std::string label = label_of(c, d->id);
      if (!chk.eq_bytes({(const uint8_t*)d->addr, want.size()}, want, label.c_str(), c.frame)) bad[label]++;
    }
  };
  for (auto& c : calls) {
    std::vector<const ts::Dump*> heap;
    for (auto* d : memory_dumps(*c.pre)) {
      if (in_live(d->addr)) {
        uint8_t* dst = (uint8_t*)(g_exe.base + (d->addr - g_live));
        std::memcpy(dst, d->data.data(), d->data.size());
        rebase(dst, d->data.size(), d->addr);
      } else {
        heap.push_back(d);
      }
    }
    load_port_globals();
    Heap h;
    h.map(heap);
    job(c.pre_regs().rcx);
    compare(c, orig, bad_orig);
    h.unmap();
    h.map(heap);
    tse::veh::integrateJob(c.pre_regs().rcx);
    compare(c, port, bad_port);
    h.unmap();
  }
  std::printf("%zu calls\n", calls.size());
  for (auto& [l, n] : bad_orig) std::printf("  original %s: %lu calls differ\n", l.c_str(), (unsigned long)n);
  for (auto& [l, n] : bad_port) std::printf("  port %s: %lu calls differ\n", l.c_str(), (unsigned long)n);
  return fail | orig.report() | port.report();
}
