// Runs recorded calls of any hooked GTA5_Enhanced function on the original code in the mapped dump, to find what a
// recording is missing and what code a call executes. Arguments come from the call's entry registers (rcx, rdx,
// r8, r9, xmm0-3). A read or write of an unrecorded heap page maps that page (zeroed), logs it and continues;
// the image's .data is protected during the call and each page's first access is logged ("data <rva>"), since
// pages no pre dump covers hold the dump's values; other faults stop the run. With --trace, every instruction executed inside the image is single-stepped and its
// RVA written out, and every indirect call site with the targets it reached.
//   tse_dump_replay <recording dir> <GTA5_Enhanced.dump.exe> <hook> <rva> [--calls N] [--trace out.txt]
// Output: per call the return value, then "missing <page> rip <rva>" for every page that had to be mapped.
#include <csignal>
#include <set>
#include <ucontext.h>

#include "gta_dump.h"

namespace {

using namespace gd;

struct Missing {
  uint64_t page, rip;
};
Missing g_missing[4096], g_data[4096];
int g_nmissing = 0, g_ndata = 0;
constexpr uint64_t kDataLo = 0x286a000, kDataHi = 0x4fac000;
std::vector<std::pair<uint64_t, uint64_t>> g_extra;  // pages mapped for faults, unmapped after each call
uint8_t* g_trace = nullptr;                            // one bit per image byte

void on_segv(int, siginfo_t* si, void* ctx) {
  auto* uc = (ucontext_t*)ctx;
  uint64_t rip = uc->uc_mcontext.gregs[REG_RIP];
  uint64_t a = (uint64_t)si->si_addr;
  uint64_t page = a & ~0xfffull;
  if (a >= g_exe.base + kDataLo && a < g_exe.base + kDataHi && g_ndata < 4096) {
    mprotect((void*)page, 0x1000, PROT_READ | PROT_WRITE);
    g_data[g_ndata++] = {page - g_exe.base, rip - g_exe.base};
    return;
  }
  bool heap = a >= 0x10000 && a < 0x800000000000ull && !(a >= g_exe.base && a < g_exe.base + g_exe.size);
  if (si->si_code == SEGV_MAPERR && heap && g_nmissing < 4096 &&
      mmap((void*)page, 0x1000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0) ==
          (void*)page) {
    g_missing[g_nmissing++] = {page, rip - g_exe.base};
    g_extra.push_back({page, page + 0x1000});
    return;
  }
  char buf[200];
  int n = std::snprintf(buf, sizeof buf, "fatal SIGSEGV at %p (code %d), rip %#lx (rva %#lx)\n", si->si_addr,
                        si->si_code, (unsigned long)rip, (unsigned long)(rip - g_exe.base));
  (void)!write(2, buf, n);
  _exit(2);
}

// Indirect calls (FF /2, optional REX) seen while tracing: site RVA -> target address.
struct ICall {
  uint64_t site, target;
};
ICall g_icalls[1 << 16];
int g_nicalls = 0;
uint64_t g_prev = 0;

bool indirect_call(uint64_t at) {
  const uint8_t* p = (const uint8_t*)at;
  if ((p[0] & 0xf0) == 0x40) p++;
  return p[0] == 0xff && ((p[1] >> 3) & 7) == 2;
}

void on_trap(int, siginfo_t*, void* ctx) {
  uint64_t rip = ((ucontext_t*)ctx)->uc_mcontext.gregs[REG_RIP];
  bool in = rip >= g_exe.base && rip < g_exe.base + g_exe.size;
  if (in) {
    uint64_t r = rip - g_exe.base;
    g_trace[r >> 3] |= 1 << (r & 7);
  }
  if (g_prev && indirect_call(g_prev)) {
    uint64_t site = g_prev - g_exe.base;
    bool seen = false;
    for (int i = 0; i < g_nicalls && !seen; i++) seen = g_icalls[i].site == site && g_icalls[i].target == rip;
    if (!seen && g_nicalls < (1 << 16)) g_icalls[g_nicalls++] = {site, rip};
  }
  g_prev = in ? rip : 0;
}

struct Args {
  uint64_t rcx, rdx, r8, r9;
  uint8_t xmm[4][16];
  uint64_t fn, trace, ret;
};

// ms_abi call with the recorded argument registers; with a->trace, EFLAGS.TF is set across the call.
__attribute__((noinline)) void invoke(Args* a) {
  asm volatile(
      "push %%rbx\n"
      "mov %0, %%rbx\n"
      "movdqu 0x20(%%rbx), %%xmm0\n"
      "movdqu 0x30(%%rbx), %%xmm1\n"
      "movdqu 0x40(%%rbx), %%xmm2\n"
      "movdqu 0x50(%%rbx), %%xmm3\n"
      "mov 0x00(%%rbx), %%rcx\n"
      "mov 0x08(%%rbx), %%rdx\n"
      "mov 0x10(%%rbx), %%r8\n"
      "mov 0x18(%%rbx), %%r9\n"
      "mov %%rsp, %%r12\n"
      "and $-16, %%rsp\n"
      "sub $0x40, %%rsp\n"
      "cmpq $0, 0x68(%%rbx)\n"
      "je 1f\n"
      "pushfq\n"
      "orq $0x100, (%%rsp)\n"
      "popfq\n"
      "1:\n"
      "call *0x60(%%rbx)\n"
      "pushfq\n"
      "andq $-0x101, (%%rsp)\n"
      "popfq\n"
      "mov %%r12, %%rsp\n"
      "mov %%rax, 0x70(%%rbx)\n"
      "pop %%rbx\n"
      :
      : "r"(a)
      : "rax", "rcx", "rdx", "rsi", "rdi", "r8", "r9", "r10", "r11", "r12", "r13", "r14", "r15", "xmm0", "xmm1",
        "xmm2", "xmm3", "xmm4", "xmm5", "xmm6", "xmm7", "xmm8", "xmm9", "xmm10", "xmm11", "xmm12", "xmm13", "xmm14",
        "xmm15", "memory", "cc");
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 5) {
    std::fprintf(stderr, "usage: %s <recording dir> <GTA5_Enhanced.dump.exe> <hook> <rva> [--calls N] [--trace out]\n",
                 argv[0]);
    return 2;
  }
  setvbuf(stdout, nullptr, _IOLBF, 0);
  size_t max_calls = SIZE_MAX;
  const char* trace_out = nullptr;
  for (int i = 5; i + 1 < argc; i += 2) {
    if (!std::strcmp(argv[i], "--calls")) max_calls = std::strtoull(argv[i + 1], nullptr, 0);
    else if (!std::strcmp(argv[i], "--trace")) trace_out = argv[i + 1];
    else {
      std::fprintf(stderr, "unknown option %s\n", argv[i]);
      return 2;
    }
  }
  auto rec = ts::Recording::load(argv[1]);
  load_images(argv[2]);
  g_live = rec.image_base;
  uint64_t rva = std::strtoull(argv[4], nullptr, 16);

  static char altstack[1 << 16];
  stack_t ss = {altstack, 0, sizeof altstack};
  sigaltstack(&ss, nullptr);
  struct sigaction sa = {};
  sa.sa_sigaction = on_segv;
  sa.sa_flags = SA_SIGINFO | SA_ONSTACK | SA_NODEFER;
  sigaction(SIGSEGV, &sa, nullptr);
  sigaction(SIGBUS, &sa, nullptr);
  struct sigaction st = {};
  st.sa_sigaction = on_trap;
  st.sa_flags = SA_SIGINFO | SA_ONSTACK;
  sigaction(SIGTRAP, &st, nullptr);
  if (trace_out) g_trace = (uint8_t*)calloc(g_exe.size / 8 + 1, 1);
  thread_setup();

  auto calls = rec.calls(argv[3]);
  std::set<uint64_t> all_pages, data_pages;
  size_t n = 0;
  for (auto& c : calls) {
    if (n++ == max_calls) break;
    Heap h;
    h.map(place_pre(c));
    auto& r = c.pre_regs();
    Args a = {r.rcx, r.rdx, r.r8, r.r9, {}, g_exe.base + rva, trace_out != nullptr, 0};
    for (int i = 0; i < 4; i++) std::memcpy(a.xmm[i], r.xmm[i], 16);
    g_nmissing = g_ndata = 0;
    mprotect((void*)(g_exe.base + kDataLo), kDataHi - kDataLo, PROT_NONE);
    invoke(&a);
    mprotect((void*)(g_exe.base + kDataLo), kDataHi - kDataLo, PROT_READ | PROT_WRITE | PROT_EXEC);
    std::printf("call %zu frame %lu: returned %#lx, %d missing pages, %d data pages\n", n - 1,
                (unsigned long)c.frame, (unsigned long)a.ret, g_nmissing, g_ndata);
    for (int i = 0; i < g_ndata; i++)
      if (data_pages.insert(g_data[i].page).second)
        std::printf("data %#lx rip %#lx\n", (unsigned long)g_data[i].page, (unsigned long)g_data[i].rip);
    for (int i = 0; i < g_nmissing; i++) {
      if (all_pages.insert(g_missing[i].page).second)
        std::printf("missing %#lx rip %#lx\n", (unsigned long)g_missing[i].page, (unsigned long)g_missing[i].rip);
    }
    for (auto [lo, hi] : g_extra) munmap((void*)lo, hi - lo);
    g_extra.clear();
    h.unmap();
  }
  if (trace_out) {
    FILE* f = std::fopen(trace_out, "w");
    uint64_t count = 0;
    for (uint64_t r = 0; r < g_exe.size; r++)
      if (g_trace[r >> 3] & (1 << (r & 7))) {
        std::fprintf(f, "%lx\n", (unsigned long)r);
        count++;
      }
    std::fclose(f);
    std::printf("trace: %lu distinct instructions -> %s\n", (unsigned long)count, trace_out);
    for (int i = 0; i < g_nicalls; i++) {
      uint64_t t = g_icalls[i].target;
      bool img = t >= g_exe.base && t < g_exe.base + g_exe.size;
      std::printf("icall %#lx -> %s%#lx\n", (unsigned long)g_icalls[i].site, img ? "rva " : "",
                  (unsigned long)(img ? t - g_exe.base : t));
    }
  }
  return 0;
}
