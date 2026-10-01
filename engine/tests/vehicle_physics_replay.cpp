// GTA's CAutomobile::ProcessPhysics 0xdb8a00 (vehicle.spec veh_physics, or any hook of vehicle.spec with --hook NAME
// --rva RVA; a pre dump 'arg5' is the fifth argument, on the stack) run on recorded state: each call's memory is
// the snapshot the session fetched after the drive (snap.bin, fetch_snapshot.py), the call's pre dumps over it, and
// the image's writable sections restored to the dump's values before every call. The integrator job submission
// 0x141f70 is a stub that records the job (the port runs the job itself). 0x701cb0 asks the object at .data 0x3e0c630,
// which lives in another module of the game process (vtable 0x6ffff695e700 in veh-drive-5), through vf +0x10; it
// returns false here (the CControl getter 0x4f0c30 then picks the player's CControl 0x3d7ec30). Outputs (post dumps) are compared with the
// recording. Words another thread writes during the call are named with --concurrent label:+off,... and counted apart
// when only one side changed them; any other difference fails.
// --missing out: heap pages no dump or snapshot page covers (mapped zeroed) and image .data pages a call touched that
// neither covers, as live addresses, for fetch_snapshot.py.
// --trace out: every call is single-stepped; the image instructions (RVAs, lift.py --executed) and the targets of
// indirect calls and memory-indirect jumps of the calls that ran to the end are written to out and out.icalls.
// --touched out: heap and .data pages the calls that ran to the end accessed: page (live address), calls, first
// instruction RVA, source (snapshot, snapshot-data, or the pre dump label). Pages from the snapshot are later than the
// call; the ones that change while driving belong in per-call dumps.
//   tse_vehphys_replay <recording dir> <GTA5_Enhanced.dump.exe> [--hook NAME --rva RVA] [--skip K] [--calls N] [--missing out]
//                      [--trace out]
//                      [--touched out]
//                      [--concurrent label:+off,...] [--port]
// --port: after the original, the call's memory is set up again and the translation (tse::veh) runs on it; every
// mapped heap page and the writable sections must then equal what the original left.
// Arguments: rcx, rdx, r8, r9 and xmm0-3 as recorded. A call still running after 0.3 s (120 s with --trace) is stopped
// and reported as a fault at address ~0 (loops over stale snapshot data).
#include <setjmp.h>
#include <sys/time.h>
#include <signal.h>
#include <ucontext.h>

#include <set>

#include "gta_dump.h"
#include "tse/vehicle.h"
#include "../src/vehicle/teb.h"

namespace {

bool g_port_running = false;
uint64_t g_port_unreached = 0;
sigjmp_buf g_port_jmp;

}  // namespace

uint64_t G(uint64_t rva) { return gd::g_exe.base + rva; }
uint64_t liftCode(uint64_t p) { return p - gd::g_exe.base; }
void liftBadTarget(uint64_t site, uint64_t target) {
  std::fprintf(stderr, "translation: call at %#lx to untranslated %#lx\n", (unsigned long)site, (unsigned long)target);
  std::abort();
}
void liftUnreached(uint64_t rva) {
  if (!g_port_running) std::abort();
  g_port_unreached = rva;
  siglongjmp(g_port_jmp, 1);
}

namespace {

using namespace gd;

std::vector<uint64_t> g_port_jobs;  // integrator jobs the translation submitted

using Port = void (*)(const ts::Regs& r, uint64_t arg5);
const std::map<uint64_t, Port> kPorts = {
    {0xddd700,
     [](const ts::Regs& r, uint64_t arg5) {
       float dt5;
       std::memcpy(&dt5, &arg5, 4);
       tse::veh::probeConsume(r.rcx, r.rdx, r.r8, r.r9, dt5);
     }},
    {0xddd050, [](const ts::Regs& r, uint64_t) { tse::veh::probePrep(r.rcx, r.rdx); }},
    {0xdb8a00,
     [](const ts::Regs& r, uint64_t) {
       float dt;
       std::memcpy(&dt, r.xmm[1], 4);
       tse::veh::processPhysics(r.rcx, dt, r.r8, r.r9, g_port_jobs);
     }},
    {0xea58a0, [](const ts::Regs& r, uint64_t) { tse::veh::wheelContact(r.rcx, r.rdx, r.r8, r.r9); }},
};

// Wine ucrtbase's rand seed in its per-thread data (msvcrt.h struct __thread_data: tid, handle, errno, doserrno,
// unk1, random_seed), which the original's TlsGetValue gets as g_thread_data. A call's 'crt' dump (recorder term crt,
// the game thread's thread data) sets it before the call; its post dump is compared with it.
uint32_t& wine_rand_seed() { return *(uint32_t*)(g_thread_data + 28); }

constexpr uint64_t kEnqueue = 0x141f70, kExternalQuery = 0x701cb0;

struct SnapPage {
  uint64_t addr;
  std::vector<uint8_t> data;
};

std::vector<SnapPage> load_snap(const std::string& path) {
  std::vector<SnapPage> v;
  FILE* f = std::fopen(path.c_str(), "rb");
  if (!f) {
    std::fprintf(stderr, "cannot open %s\n", path.c_str());
    std::exit(2);
  }
  uint64_t hdr[2];
  while (std::fread(hdr, 8, 2, f) == 2) {
    SnapPage p{hdr[0], std::vector<uint8_t>(0x1000)};
    if (std::fread(p.data.data(), 1, 0x1000, f) != 0x1000) std::exit(2);
    if (!hdr[1]) v.push_back(std::move(p));
  }
  std::fclose(f);
  return v;
}

struct Writable {
  uint64_t lo, hi;
  std::vector<uint8_t> pristine;
};
std::vector<Writable> g_writable;
bool in_writable(uint64_t a) {
  for (auto& w : g_writable)
    if (a >= w.lo && a < w.hi) return true;
  return false;
}

std::vector<std::pair<uint64_t, uint64_t>> g_extra;
std::set<uint64_t> g_missing_call, g_data_call;  // heap pages (live = mapped address), .data pages (mapped address)
bool g_touch = false;
std::vector<std::pair<uint64_t, uint64_t>>* g_runs = nullptr;  // the current call's mapped heap
std::map<uint64_t, uint64_t> g_touched_call;                    // page -> first rip RVA
sigjmp_buf g_call_jmp;
bool g_in_call = false;
uint64_t g_fault_rip = 0, g_fault_addr = 0;
void on_segv(int, siginfo_t* si, void* ctx) {
  uint64_t rip = ((ucontext_t*)ctx)->uc_mcontext.gregs[REG_RIP];
  uint64_t a = (uint64_t)si->si_addr, page = a & ~0xfffull;
  if (si->si_code == SEGV_ACCERR && in_writable(a)) {
    mprotect((void*)page, 0x1000, PROT_READ | PROT_WRITE);
    g_data_call.insert(page);
    return;
  }
  if (si->si_code == SEGV_ACCERR && g_touch && g_runs)
    for (auto [lo, hi] : *g_runs)
      if (a >= lo && a < hi) {
        mprotect((void*)page, 0x1000, PROT_READ | PROT_WRITE);
        g_touched_call.emplace(page, rip - g_exe.base);
        return;
      }
  if (si->si_code == SEGV_MAPERR && a >= 0x10000 && a < 0x800000000000ull && g_extra.size() < 65536 &&
      mmap((void*)page, 0x1000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0) ==
          (void*)page) {
    g_extra.push_back({page, page + 0x1000});
    g_missing_call.insert(page);
    return;
  }
  if (g_in_call) {
    g_fault_rip = rip;
    g_fault_addr = a;
    if (rip < g_exe.base || rip >= g_exe.base + g_exe.size)  // a call to a bad target: where it was called from
      g_fault_rip = *(uint64_t*)((ucontext_t*)ctx)->uc_mcontext.gregs[REG_RSP] - 5 + (1ull << 63);
    siglongjmp(g_call_jmp, 1);
  }
  char buf[160];
  int n = std::snprintf(buf, sizeof buf, "SIGSEGV at %p, rip %#lx (rva %#lx)\n", si->si_addr, (unsigned long)rip,
                        (unsigned long)(rip - g_exe.base));
  (void)!write(2, buf, n);
  _exit(2);
}

void on_alarm(int, siginfo_t*, void* ctx) {
  if (!g_in_call) return;
  g_fault_rip = ((ucontext_t*)ctx)->uc_mcontext.gregs[REG_RIP];
  g_fault_addr = ~0ull;
  siglongjmp(g_call_jmp, 1);
}

std::vector<uint64_t> g_steps;                      // image RVAs single-stepped in this call
std::set<std::pair<uint64_t, uint64_t>> g_icalls_call;  // (site RVA, target address) in this call
uint64_t g_prev = 0;

// call through a register or memory, or jmp through memory (virtual tail calls)
bool indirect_call(uint64_t at) {
  const uint8_t* p = (const uint8_t*)at;
  if ((p[0] & 0xf0) == 0x40) p++;
  return p[0] == 0xff && (((p[1] >> 3) & 7) == 2 || (((p[1] >> 3) & 7) == 4 && p[1] >> 6 != 3));
}

void on_trap(int, siginfo_t*, void* ctx) {
  uint64_t rip = ((ucontext_t*)ctx)->uc_mcontext.gregs[REG_RIP];
  bool in = rip >= g_exe.base && rip < g_exe.base + g_exe.size;
  if (in) g_steps.push_back(rip - g_exe.base);
  if (g_prev && indirect_call(g_prev)) g_icalls_call.insert({g_prev - g_exe.base, rip});
  g_prev = in ? rip : 0;
}

struct Args {
  uint64_t rcx, rdx, r8, r9;
  uint8_t xmm[4][16];
  uint64_t fn, trace, arg5;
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
      "mov 0x70(%%rbx), %%rax\n"
      "mov %%rax, 0x20(%%rsp)\n"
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
      "pop %%rbx\n"
      :
      : "r"(a)
      : "rax", "rcx", "rdx", "rsi", "rdi", "r8", "r9", "r10", "r11", "r12", "r13", "r14", "r15", "xmm0", "xmm1",
        "xmm2", "xmm3", "xmm4", "xmm5", "xmm6", "xmm7", "xmm8", "xmm9", "xmm10", "xmm11", "xmm12", "xmm13", "xmm14",
        "xmm15", "memory", "cc");
}

std::vector<uint64_t> g_jobs;
MSABI uint64_t stub_enqueue(uint64_t job) {
  g_jobs.push_back(job);
  return 0;
}

void patch_jump(uint64_t rva, const void* to) {
  uint8_t* p = (uint8_t*)(g_exe.base + rva);
  mprotect((void*)((uint64_t)p & ~0xfffull), 0x2000, PROT_READ | PROT_WRITE | PROT_EXEC);
  p[0] = 0x48;
  p[1] = 0xb8;
  std::memcpy(p + 2, &to, 8);
  p[10] = 0xff;
  p[11] = 0xe0;
}

// Heap pages of the snapshot and of the dumps, mapped once per call: snapshot bytes first, the dumps over them.
struct Memory {
  std::vector<std::pair<uint64_t, uint64_t>> runs;
  void map(const std::vector<SnapPage>& snap, const std::vector<const ts::Dump*>& dumps) {
    std::set<uint64_t> pages;
    for (auto& s : snap)
      if (!in_live(s.addr)) pages.insert(s.addr);
    for (auto* d : dumps)
      for (uint64_t p = d->addr & ~0xfffull; p < d->addr + d->data.size(); p += 0x1000) pages.insert(p);
    for (auto it = pages.begin(); it != pages.end();) {
      uint64_t lo = *it, hi = lo + 0x1000;
      for (++it; it != pages.end() && *it == hi; ++it) hi += 0x1000;
      void* m = mmap((void*)lo, hi - lo, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
      if (m != (void*)lo) {
        std::fprintf(stderr, "cannot map recorded heap %#lx-%#lx\n", (unsigned long)lo, (unsigned long)hi);
        std::exit(2);
      }
      std::memset(m, 0xcd, hi - lo);
      runs.push_back({lo, hi});
    }
    for (auto& s : snap)
      if (!in_live(s.addr)) {
        std::memcpy((void*)s.addr, s.data.data(), 0x1000);
        rebase((uint8_t*)s.addr, 0x1000, s.addr);
      }
    for (auto* d : dumps) {
      std::memcpy((void*)d->addr, d->data.data(), d->data.size());
      rebase((uint8_t*)d->addr, d->data.size(), d->addr);
    }
    if (g_touch)
      for (auto [lo, hi] : runs) mprotect((void*)lo, hi - lo, PROT_NONE);
  }
  void unmap() {
    for (auto [lo, hi] : runs) munmap((void*)lo, hi - lo);
    runs.clear();
  }
};

std::vector<uint8_t> pe_header(const std::string& exe) {
  FILE* f = std::fopen(exe.c_str(), "rb");
  std::vector<uint8_t> h(0x1000);
  if (!f || std::fread(h.data(), 1, h.size(), f) != h.size()) std::exit(2);
  std::fclose(f);
  return h;
}

// The import address table (data directory 12) as bound by load_images; the live game's values (dumps, snapshot
// pages of .data) point into the game process's DLLs.
std::pair<uint64_t, std::vector<uint8_t>> bound_iat(const std::string& exe) {
  auto h = pe_header(exe);
  uint32_t lfanew, rva, size;
  std::memcpy(&lfanew, &h[0x3c], 4);
  std::memcpy(&rva, &h[lfanew + 24 + 0x70 + 12 * 8], 4);
  std::memcpy(&size, &h[lfanew + 24 + 0x70 + 12 * 8 + 4], 4);
  const uint8_t* p = (const uint8_t*)(g_exe.base + rva);
  return {g_exe.base + rva, std::vector<uint8_t>(p, p + size)};
}

// Writable sections (.data/.bss) from the exe's section table.
std::vector<Writable> writable_sections(const std::string& exe) {
  auto h = pe_header(exe);
  uint32_t lfanew, rva, vsize, flags;
  uint16_t nsec, opt;
  std::memcpy(&lfanew, &h[0x3c], 4);
  std::memcpy(&nsec, &h[lfanew + 6], 2);
  std::memcpy(&opt, &h[lfanew + 20], 2);
  std::vector<Writable> v;
  for (uint16_t i = 0; i < nsec; i++) {
    const uint8_t* sh = &h[lfanew + 24 + opt + 40 * i];
    std::memcpy(&vsize, sh + 8, 4);
    std::memcpy(&rva, sh + 12, 4);
    std::memcpy(&flags, sh + 36, 4);
    if (flags & 0x80000000u) v.push_back({g_exe.base + rva, g_exe.base + rva + vsize, {}});
  }
  return v;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) {
    std::fprintf(stderr, "usage: %s <recording dir> <GTA5_Enhanced.dump.exe> [--calls N]\n", argv[0]);
    return 2;
  }
  setvbuf(stdout, nullptr, _IOLBF, 0);
  size_t max_calls = SIZE_MAX, skip = 0;
  const char* missing_out = nullptr;
  std::string hook = "veh_physics";
  std::set<std::pair<std::string, uint32_t>> concurrent_words;
  uint64_t rva = 0xdb8a00;
  const char* trace_out = nullptr;
  const char* touched_out = nullptr;
  bool port = false;
  for (int i = 3; i < argc; i += 2) {
    if (i + 1 == argc && std::strcmp(argv[i], "--port")) {
      std::fprintf(stderr, "option %s needs a value\n", argv[i]);
      return 2;
    }
    if (!std::strcmp(argv[i], "--hook")) hook = argv[i + 1];
    else if (!std::strcmp(argv[i], "--concurrent")) {
      std::string list = argv[i + 1];
      for (size_t at = 0; at < list.size();) {
        size_t comma = list.find(',', at), colon = list.find(":+", at);
        if (comma == std::string::npos) comma = list.size();
        if (colon == std::string::npos || colon > comma) {
          std::fprintf(stderr, "bad --concurrent entry %s\n", list.substr(at, comma - at).c_str());
          return 2;
        }
        concurrent_words.insert({list.substr(at, colon - at),
                                 (uint32_t)std::strtoul(list.substr(colon + 2, comma - colon - 2).c_str(), nullptr, 16)});
        at = comma + 1;
      }
    } else if (!std::strcmp(argv[i], "--rva")) rva = std::strtoull(argv[i + 1], nullptr, 16);
    else if (!std::strcmp(argv[i], "--skip")) skip = std::strtoull(argv[i + 1], nullptr, 0);
    else if (!std::strcmp(argv[i], "--calls")) max_calls = std::strtoull(argv[i + 1], nullptr, 0);
    else if (!std::strcmp(argv[i], "--missing")) missing_out = argv[i + 1];
    else if (!std::strcmp(argv[i], "--trace")) trace_out = argv[i + 1];
    else if (!std::strcmp(argv[i], "--touched")) touched_out = argv[i + 1];
    else if (!std::strcmp(argv[i], "--port")) {
      port = true;
      i--;
    } else {
      std::fprintf(stderr, "unknown option %s\n", argv[i]);
      return 2;
    }
  }
  auto rec = ts::Recording::load(argv[1]);
  load_images(argv[2]);
  g_live = rec.image_base;
  auto snap = load_snap(std::string(argv[1]) + "/snap.bin");
  patch_jump(kEnqueue, (const void*)&stub_enqueue);
  patch_jump(kExternalQuery, (const void*)&stub_zero);
  auto [iat, iat_bound] = bound_iat(argv[2]);

  g_writable = writable_sections(argv[2]);
  auto& writable = g_writable;
  std::set<uint64_t> snap_data;  // .data pages the snapshot holds (mapped addresses)
  for (auto& w : writable) w.pristine.assign((const uint8_t*)w.lo, (const uint8_t*)w.hi);
  for (auto& s : snap)
    if (in_live(s.addr)) {
      uint8_t* dst = (uint8_t*)(g_exe.base + (s.addr - g_live));
      for (auto& w : writable)
        if ((uint64_t)dst >= w.lo && (uint64_t)dst < w.hi) {
          std::memcpy(dst, s.data.data(), 0x1000);
          rebase(dst, 0x1000, s.addr);
          std::memcpy(w.pristine.data() + ((uint64_t)dst - w.lo), dst, std::min<uint64_t>(0x1000, w.hi - (uint64_t)dst));
          snap_data.insert((uint64_t)dst);
        }
    }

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
  struct sigaction sal = {};
  sal.sa_sigaction = on_alarm;
  sal.sa_flags = SA_SIGINFO | SA_ONSTACK;
  sigaction(SIGALRM, &sal, nullptr);
  const itimerval watchdog = {{0, 0}, {trace_out ? 120 : 0, trace_out ? 0 : 300000}}, off = {};
  thread_setup();
  g_touch = touched_out != nullptr;
  struct Touched {
    uint64_t calls = 0, rip = 0;
    std::string source;
  };
  std::map<uint64_t, Touched> touched;
  std::set<uint64_t> executed;
  std::set<std::pair<uint64_t, uint64_t>> icalls;

  ts::Checker vs_rec{(hook + " original vs recording").c_str()};
  ts::Checker vs_port{(hook + " translation vs original").c_str()};
  if (port && g_touch) {
    std::fprintf(stderr, "--port and --touched exclude each other (--touched protects the heap runs)\n");
    return 2;
  }
  if (port && !kPorts.count(rva)) {
    std::fprintf(stderr, "no translation of %#lx\n", (unsigned long)rva);
    return 2;
  }
  for (auto& slot : tse::veh::gTebStore.slots) slot = (uint64_t)g_tls_block;  // the original's thread-locals
  std::map<uint64_t, uint64_t> port_unreached;
  size_t calls_faulted = 0;
  uint64_t port_calls = 0;
  std::map<std::string, std::map<uint32_t, uint64_t>> bad_words, concurrent;
  std::map<uint64_t, uint64_t> missing_pages;
  std::set<uint64_t> missing_data;
  uint64_t calls_missing = 0, jobs = 0;
  std::map<std::pair<uint64_t, uint64_t>, uint64_t> faults;  // (rip rva, address) -> calls
  auto calls = rec.calls(hook);
  size_t n = 0, seen = 0;
  for (auto& c : calls) {
    if (seen++ < skip) continue;
    if (n == max_calls) break;
    n++;
    for (auto& w : writable) std::memcpy((void*)w.lo, w.pristine.data(), w.hi - w.lo);
    auto heap = place_pre(c);
    std::memcpy((void*)iat, iat_bound.data(), iat_bound.size());
    Memory m;
    m.map(snap, heap);
    g_runs = &m.runs;
    g_touched_call.clear();
    g_jobs.clear();
    g_missing_call.clear();
    for (auto* d : memory_dumps(*c.pre))
      if (label_of(c, d->id) == "crt") std::memcpy(&wine_rand_seed(), d->data.data() + 0x1c, 4);
    uint32_t seed_before = wine_rand_seed();
    std::vector<uint8_t> tls_before(g_tls_block, g_tls_block + sizeof g_tls_block);
    g_data_call.clear();
    std::set<uint64_t> covered = g_touch ? std::set<uint64_t>{} : snap_data;
    for (auto* d : memory_dumps(*c.pre))
      if (in_live(d->addr))
        for (uint64_t p = d->addr & ~0xfffull; p < d->addr + d->data.size(); p += 0x1000)
          covered.insert(p - g_live + g_exe.base);
    for (auto& w : writable)
      for (uint64_t p = w.lo & ~0xfffull; p < w.hi; p += 0x1000)
        if (!covered.count(p)) mprotect((void*)p, 0x1000, PROT_NONE);
    auto& r = c.pre_regs();
    g_in_call = true;
    bool faulted = sigsetjmp(g_call_jmp, 1) != 0;
    g_steps.clear();
    g_icalls_call.clear();
    g_prev = 0;
    Args a = {r.rcx, r.rdx, r.r8, r.r9, {}, g_exe.va(rva), trace_out != nullptr, 0};
    for (int i = 0; i < 4; i++) std::memcpy(a.xmm[i], r.xmm[i], 16);
    for (auto* d : memory_dumps(*c.pre))
      if (label_of(c, d->id) == "arg5") std::memcpy(&a.arg5, d->data.data(), 8);
    if (!faulted) {
      setitimer(ITIMER_REAL, &watchdog, nullptr);
      invoke(&a);
    }
    setitimer(ITIMER_REAL, &off, nullptr);
    g_in_call = false;
    g_runs = nullptr;
    for (auto [lo, hi] : m.runs) mprotect((void*)lo, hi - lo, PROT_READ | PROT_WRITE);
    for (auto& w : writable) mprotect((void*)(w.lo & ~0xfffull), w.hi - (w.lo & ~0xfffull), PROT_READ | PROT_WRITE);
    for (uint64_t p : g_missing_call) missing_pages[p]++;
    std::vector<uint64_t> snap_data_call;
    for (uint64_t p : g_data_call)
      if (snap_data.count(p)) snap_data_call.push_back(p - g_exe.base + g_live);
      else missing_data.insert(p - g_exe.base + g_live);
    calls_missing += !g_missing_call.empty();
    if (faulted) {
      if (faults.empty() || calls_faulted < 3)
        std::printf("    call %zu (frame %lu) faulted at %#lx\n", n - 1, (unsigned long)c.frame,
                    (unsigned long)(g_fault_rip >> 63 ? g_fault_rip : g_fault_rip - g_exe.base));
      calls_faulted++;
      faults[{g_fault_rip >> 63 ? g_fault_rip : g_fault_rip - g_exe.base, g_fault_addr}]++;
      for (auto [lo, hi] : g_extra) munmap((void*)lo, hi - lo);
      g_extra.clear();
      m.unmap();
      thread_setup();
      continue;
    }
    jobs += g_jobs.size();
    executed.insert(g_steps.begin(), g_steps.end());
    for (uint64_t p : snap_data_call) {
      auto& t = touched[p];
      if (!t.calls++) t.source = "snapshot-data";
    }
    for (auto [page, rip] : g_touched_call) {
      auto& t = touched[page];
      if (!t.calls++) {
        t.rip = rip;
        t.source = "snapshot";
        for (auto* d : heap)
          if (page < d->addr + d->data.size() && d->addr < page + 0x1000) t.source = label_of(c, d->id);
      }
    }
    icalls.insert(g_icalls_call.begin(), g_icalls_call.end());
    for (auto* post : memory_dumps(*c.post)) {
      std::string label = label_of(c, post->id);
      std::vector<uint8_t> got((const uint8_t*)post->addr, (const uint8_t*)post->addr + post->data.size());
      if (label == "crt") std::memcpy(&got[0x1c], &wine_rand_seed(), 4);
      std::vector<uint8_t> want = post->data;
      rebase(want.data(), want.size(), post->addr);
      const ts::Dump* pre = nullptr;
      for (auto* d : memory_dumps(*c.pre))
        if (d->addr == post->addr && d->data.size() == want.size()) pre = d;
      std::vector<uint8_t> in = pre ? pre->data : std::vector<uint8_t>(want.size());
      rebase(in.data(), in.size(), post->addr);
      for (size_t o = 0; pre && o + 4 <= want.size(); o += 4) {
        bool call_wrote = std::memcmp(&got[o], &in[o], 4) != 0, rec_changed = std::memcmp(&want[o], &in[o], 4) != 0;
        if (std::memcmp(&want[o], &got[o], 4) == 0 || call_wrote == rec_changed ||
            !concurrent_words.count({label, (uint32_t)o}))
          continue;
        if (concurrent[label][(uint32_t)o]++ < 2)
          std::printf("    frame %lu %s +%#zx only one side wrote: recorded input %08x, recorded output %08x, replay %08x\n",
                      (unsigned long)c.frame, label.c_str(), o, *(uint32_t*)&in[o], *(uint32_t*)&want[o],
                      *(uint32_t*)&got[o]);
        std::memcpy(&want[o], &got[o], 4);
      }
      if (!pre) std::printf("    frame %lu %s: no pre dump\n", (unsigned long)c.frame, label.c_str());
      if (!vs_rec.eq_bytes({got.data(), got.size()}, want, label.c_str(), c.frame))
        for (size_t o = 0; o + 4 <= want.size(); o += 4)
          if (std::memcmp(&want[o], &got[o], 4) && bad_words[label][(uint32_t)o]++ < 2)
            std::printf("    frame %lu %s +%#zx: recorded input %08x, recorded output %08x, replay %08x\n",
                        (unsigned long)c.frame, label.c_str(), o, *(uint32_t*)&in[o], *(uint32_t*)&want[o],
                        *(uint32_t*)&got[o]);
    }
    if (port) {
      // What the original left: every mapped heap run, the pages it faulted in, the writable sections.
      std::vector<std::pair<uint64_t, std::vector<uint8_t>>> after;
      auto keep = [&](uint64_t lo, uint64_t hi) { after.push_back({lo, {(const uint8_t*)lo, (const uint8_t*)hi}}); };
      for (auto [lo, hi] : m.runs) keep(lo, hi);
      for (auto [lo, hi] : g_extra) keep(lo, hi);
      for (auto& w : writable) keep(w.lo, w.hi);
      keep((uint64_t)g_tls_block, (uint64_t)g_tls_block + sizeof g_tls_block);
      auto faulted_in = g_extra;
      for (auto [lo, hi] : g_extra) munmap((void*)lo, hi - lo);
      g_extra.clear();
      m.unmap();
      for (auto& w : writable) std::memcpy((void*)w.lo, w.pristine.data(), w.hi - w.lo);
      place_pre(c);
      std::memcpy((void*)iat, iat_bound.data(), iat_bound.size());
      m.map(snap, heap);
      for (auto [lo, hi] : faulted_in) {  // zeroed again, as the original found them
        mmap((void*)lo, hi - lo, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
        g_extra.push_back({lo, hi});
      }
      g_port_jobs.clear();
      tse::veh::gRandSeed = seed_before;
      std::memcpy(g_tls_block, tls_before.data(), tls_before.size());
      g_port_running = true;
      g_in_call = true;
      volatile bool unreached = sigsetjmp(g_port_jmp, 1) != 0;
      volatile bool port_faulted = !unreached && sigsetjmp(g_call_jmp, 1) != 0;
      if (!unreached && !port_faulted) kPorts.at(rva)(r, a.arg5);
      g_in_call = false;
      g_port_running = false;
      port_calls++;
      if (unreached) port_unreached[g_port_unreached]++;
      if (port_faulted) port_unreached[~0ull]++;
      bool same = !unreached && !port_faulted;
      for (auto& [lo, bytes] : after)
        if (same && std::memcmp((const void*)lo, bytes.data(), bytes.size())) {
          size_t o = 0;
          while (((const uint8_t*)lo)[o] == bytes[o]) o++;
          std::printf("    frame %lu translation differs at %#lx (%#zx into %#lx)\n", (unsigned long)c.frame,
                      (unsigned long)(lo + o), o, (unsigned long)lo);
          same = false;
        }
      vs_port.eq_u32(same, 1, "memory", c.frame);
      if (!unreached && !port_faulted) {
        vs_port.eq_u32(g_port_jobs == g_jobs, 1, "jobs", c.frame);
        vs_port.eq_u32(tse::veh::gRandSeed, wine_rand_seed(), "rand seed", c.frame);
      }
    }
    for (auto [lo, hi] : g_extra) munmap((void*)lo, hi - lo);
    g_extra.clear();
    m.unmap();
  }
  if (port) {
    std::printf("translation ran on %lu calls\n", (unsigned long)port_calls);
    for (auto [rva_, k] : port_unreached)
      if (rva_ == ~0ull)
        std::printf("  translation faulted in %lu calls\n", (unsigned long)k);
      else
        std::printf("  translation reached untranslated %#lx in %lu calls\n", (unsigned long)rva_, (unsigned long)k);
  }
  std::printf("%zu calls, %lu integrator jobs submitted, %lu calls touched %zu unrecorded heap pages, %zu .data pages "
              "not covered, %zu snapshot pages\n",
              n, (unsigned long)jobs, (unsigned long)calls_missing, missing_pages.size(),
              missing_data.size(), snap.size());
  if (missing_out) {
    FILE* f = std::fopen(missing_out, "w");
    for (auto& [p, k] : missing_pages) std::fprintf(f, "%lx\n", (unsigned long)p);
    for (uint64_t p : missing_data) std::fprintf(f, "%lx\n", (unsigned long)p);
    std::fclose(f);
  }
  if (touched_out) {
    FILE* f = std::fopen(touched_out, "w");
    for (auto& [page, t] : touched)
      std::fprintf(f, "%lx %lu %lx %s\n", (unsigned long)page, (unsigned long)t.calls, (unsigned long)t.rip,
                   t.source.c_str());
    std::fclose(f);
    std::printf("touched: %zu heap pages -> %s\n", touched.size(), touched_out);
  }
  if (trace_out) {
    FILE* f = std::fopen(trace_out, "w");
    for (uint64_t r : executed) std::fprintf(f, "%lx\n", (unsigned long)r);
    std::fclose(f);
    f = std::fopen((std::string(trace_out) + ".icalls").c_str(), "w");
    for (auto [site, t] : icalls) {
      bool img = t >= g_exe.base && t < g_exe.base + g_exe.size;
      std::fprintf(f, "%lx %s%lx\n", (unsigned long)site, img ? "rva " : "", (unsigned long)(img ? t - g_exe.base : t));
    }
    std::fclose(f);
    std::printf("trace: %zu distinct instructions, %zu indirect-call targets -> %s\n", executed.size(), icalls.size(),
                trace_out);
  }
  for (auto& [key, k] : faults)
    if (key.first >> 63)
      std::printf("  call to %#lx (live address) from about rva %#lx in %lu calls\n", (unsigned long)key.second,
                  (unsigned long)((key.first & ~(1ull << 63)) - g_exe.base), (unsigned long)k);
    else
      std::printf("  fault at rva %#lx address %#lx in %lu calls\n", (unsigned long)key.first,
                  (unsigned long)key.second, (unsigned long)k);
  for (auto& [l, ws] : bad_words) {
    std::printf("  original vs recording %s words:", l.c_str());
    for (auto& [o, k] : ws) std::printf(" +%#x:%lu", o, (unsigned long)k);
    std::printf("\n");
  }
  for (auto& [l, ws] : concurrent) {
    std::printf("  written by another thread during the call, %s words:", l.c_str());
    for (auto& [o, k] : ws) std::printf(" +%#x:%lu", o, (unsigned long)k);
    std::printf("\n");
  }
  int bad = vs_rec.report();
  if (port) bad |= vs_port.report();
  return bad;
}
