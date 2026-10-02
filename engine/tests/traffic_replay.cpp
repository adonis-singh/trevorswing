// A hook's recorded calls of GTA's traffic and population code run on recorded state, as tse_vehphys_replay does
// for ProcessPhysics. Hooks (kEntries): veh_ai, the vehicle AI update 0xdd2140 (traffic_ai.spec: intelligence
// update 0xf68200 through vf 0x38); veh_population, the vehicle population process 0xf03890; ped_population, the ped
// population process 0xd6a9d0 (population.spec). Each call's memory is the snapshot the session fetched after the
// recording (snap.bin), the call's pre dumps over it, and the image's writable sections restored to the dump's
// values before every call. Outputs (post dumps) are compared with the recording right after the entry returns;
// words only the recording changed or only the replay wrote are counted apart (other threads write the vehicle).
// Then the deferred-work drain 0xf7a350 runs on the work that call queued, as 0xe12fa0 does for a new vehicle (the
// game drains once per frame, in the world control pass 0xc50bf0). The
// queues' counts are 0 before the call and their worker counts (+0x4968 of 0x443beb8, 0x4440828, 0x4437478,
// 0x4445198) are 0, so every queued callback runs on the calling thread in queue order; the job functions
// 0x141e70 / 0x141f70 are then never reached (a call that reaches one stops and is counted as a fault at rva 0).
// The bound import table is restored after each call's dumps. A call still running after 5 s (120 s with --trace)
// is stopped and counted as a fault at address ~0 (loops over stale snapshot data).
// --missing out: heap pages no dump or snapshot page covers and image .data pages no dump or snapshot page covers,
// as live addresses, for gta_traffic_session.py's snapshot fetch.
// --trace out: every call is single-stepped; the image instructions (RVAs, lift.py --executed) and the targets of
// indirect calls and jumps (site RVA, target) of the calls whose step ran to the end are written to out and
// out.icalls (engine/tools/traffic/icall_sites.py turns them into lift.py --site arguments).
// --twice: every call that ran to the end on covered memory runs a second time from the same memory, and the whole
// writable state (heap runs and image sections) must be equal after both.
// --lifted: the same for the hook's translation (veh_ai: tse::traffic::VehicleAIStep, engine/tools/traffic/
// lift_ai.sh) and DeferredDrain from the same memory: its whole writable state must equal the original's.
// --paths paths.tsc (with --lifted): the translation runs on the engine's path regions (tse::paths::PathFind, the
// player's ynds): each CPathFind map region slot (0x4426e10 +0x1640, 1024) on a covered page whose region and nodes are mapped
// points at the engine's region, its nodes' route-search distances (+0x18) copied from the game's; after the run the
// slots are restored and the distances copied back before the comparison.
// --touched out: per call (index in the recording, faulted or not), the heap pages it accessed that only the
// snapshot holds (later than the call): "call page first-instruction-RVA faulted" lines, for snap_paths.py.
// --last N: only the hook's last N calls (the population hooks: the snapshot is fetched with the last call held).
//   tse_traffic_replay <recording dir> <GTA5_Enhanced.dump.exe> <hook> [--calls N] [--last N] [--missing out] [--trace out]
//                      [--twice] [--lifted] [--paths paths.tsc] [--touched out]
#include <setjmp.h>
#include <signal.h>
#include <sys/time.h>
#include <ucontext.h>

#include <set>

#include "gta_dump.h"
#include "tse/paths.h"
#include "tse/traffic.h"
#include "../src/core/lifted/runtime.h"
#include "../src/core/lifted/teb.h"

// The translation's runtime: GTA globals and code in the mapped dump.
uint64_t G(uint64_t rva) { return gd::g_exe.base + rva; }
uint64_t liftCode(uint64_t p) { return p - gd::g_exe.base; }
void liftBadTarget(uint64_t site, uint64_t target) {
  std::fprintf(stderr, "traffic: call at %#llx reached unlifted %#llx\n", (unsigned long long)site,
               (unsigned long long)target);
  std::abort();
}
void liftUnreached(uint64_t rva) {
  std::fprintf(stderr, "traffic: reached 0x%llx, not executed in the trace the translation was made from\n",
               (unsigned long long)rva);
  std::abort();
}

namespace {

using namespace gd;

// The stack both sides run on, zeroed before every run: the entry rsp (return address slot) is the same for the
// original (invoke) and the translation, since GTA's code stores stack addresses into heap objects.
constexpr uint64_t kStackSize = 1 << 20;
uint64_t g_stack = 0;
uint64_t entry_rsp() { return g_stack + kStackSize - 0x1000 - 8; }

void lifted_veh_ai(uint64_t rcx, uint64_t rdx, uint64_t xmm2) {
  float dt;
  std::memcpy(&dt, &xmm2, 4);
  tse::traffic::VehicleAIStep(entry_rsp(), rcx, rdx, dt);
}

// Hook name, entry RVA, translation (null: not translated yet).
struct Entry {
  const char* hook;
  uint64_t rva;
  void (*lifted)(uint64_t rcx, uint64_t rdx, uint64_t xmm2);
};
constexpr Entry kEntries[] = {
    {"veh_ai", 0xdd2140, lifted_veh_ai}, {"veh_population", 0xf03890, nullptr}, {"ped_population", 0xd6a9d0, nullptr}};

constexpr uint64_t kPathRegions = 0x4426e10 + 0x1640;  // CPathFind's region slots (tse/paths.h)
constexpr uint64_t kDrain = 0xf7a350, kJobCreate = 0x141e70, kJobEnqueue = 0x141f70;
constexpr uint64_t kQueues[] = {0x443beb8, 0x4440828, 0x4437478, 0x4445198};
constexpr uint64_t kQueueCount = 0x3008, kQueueWorkers = 0x4968;

struct SnapPage {
  uint64_t addr;
  std::vector<uint8_t> data;
};

std::vector<SnapPage> load_snap(const std::string& path) {
  std::vector<SnapPage> v;
  FILE* f = std::fopen(path.c_str(), "rb");
  if (!f) return v;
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
std::set<uint64_t> g_snap_only;                  // --touched: heap pages only the snapshot holds, protected
std::map<uint64_t, uint64_t> g_touched_call;     // such page -> RVA of the first image instruction to access it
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
  if (si->si_code == SEGV_ACCERR && g_snap_only.erase(page)) {
    mprotect((void*)page, 0x1000, PROT_READ | PROT_WRITE);
    if (rip >= g_exe.base && rip < g_exe.base + g_exe.size) g_touched_call.emplace(page, rip - g_exe.base);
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
    // A call to an address below 0x10000 (a null pointer or a small integer) is counted at its return address, with
    // address ~1.
    const uint64_t rsp = ((ucontext_t*)ctx)->uc_mcontext.gregs[REG_RSP];
    const bool bad_call = rip < 0x10000;
    g_fault_rip = bad_call ? *(const uint64_t*)rsp : rip;
    g_fault_addr = bad_call ? ~1ull : a;
    siglongjmp(g_call_jmp, 1);
  }
  char buf[160];
  int n = std::snprintf(buf, sizeof buf, "SIGSEGV at %p, rip %#lx (rva %#lx)\n", si->si_addr, (unsigned long)rip,
                        (unsigned long)(rip - g_exe.base));
  (void)!write(2, buf, n);
  _exit(2);
}
// A division fault or an invalid instruction (stale snapshot data as divisor or jump target) stops the call, counted
// at its instruction with address ~signal (~8 SIGFPE, ~4 SIGILL).
void on_insn_fault(int sig, siginfo_t*, void* ctx) {
  uint64_t rip = ((ucontext_t*)ctx)->uc_mcontext.gregs[REG_RIP];
  if (!g_in_call) {
    char buf[96];
    int n = std::snprintf(buf, sizeof buf, "signal %d at rip %#lx (rva %#lx)\n", sig, (unsigned long)rip,
                          (unsigned long)(rip - g_exe.base));
    (void)!write(2, buf, n);
    _exit(2);
  }
  g_fault_rip = rip;
  g_fault_addr = ~(uint64_t)sig;
  siglongjmp(g_call_jmp, 1);
}

std::vector<uint64_t> g_steps;                          // image RVAs single-stepped in this call
std::set<std::pair<uint64_t, uint64_t>> g_icalls_call;  // (site RVA, target address) in this call
std::set<uint64_t> g_patched_jumps;                     // RVAs of the jmp rax that patch_jump writes
uint64_t g_prev = 0;

// Indirect call (ff /2) or jump (ff /4: jump tables and virtual tail calls).
bool indirect_call(uint64_t at) {
  const uint8_t* p = (const uint8_t*)at;
  if ((p[0] & 0xf0) == 0x40) p++;
  return p[0] == 0xff && (((p[1] >> 3) & 7) == 2 || ((p[1] >> 3) & 7) == 4);
}

void on_alarm(int, siginfo_t*, void* ctx) {
  if (!g_in_call) return;
  g_fault_rip = ((ucontext_t*)ctx)->uc_mcontext.gregs[REG_RIP];
  g_fault_addr = ~0ull;
  siglongjmp(g_call_jmp, 1);
}

void on_trap(int, siginfo_t*, void* ctx) {
  uint64_t rip = ((ucontext_t*)ctx)->uc_mcontext.gregs[REG_RIP];
  bool in = rip >= g_exe.base && rip < g_exe.base + g_exe.size;
  if (in) g_steps.push_back(rip - g_exe.base);
  if (g_prev && indirect_call(g_prev) && !g_patched_jumps.count(g_prev - g_exe.base))
    g_icalls_call.insert({g_prev - g_exe.base, rip});
  g_prev = in ? rip : 0;
}

struct Args {
  uint64_t rcx, rdx, r8, r9;
  uint64_t fn, trace, xmm2;
  uint64_t rsp = entry_rsp() + 8;  // rsp before the call
};

// ms_abi call with the recorded argument registers on the replay stack; with a->trace, EFLAGS.TF is set across the
// call.
__attribute__((noinline)) void invoke(Args* a) {
  asm volatile(
      "push %%rbx\n"
      "mov %0, %%rbx\n"
      "mov 0x00(%%rbx), %%rcx\n"
      "mov 0x08(%%rbx), %%rdx\n"
      "mov 0x10(%%rbx), %%r8\n"
      "mov 0x18(%%rbx), %%r9\n"
      "movq 0x30(%%rbx), %%xmm2\n"
      "mov %%rsp, %%r12\n"
      "mov 0x38(%%rbx), %%rsp\n"
      "cmpq $0, 0x28(%%rbx)\n"
      "je 1f\n"
      "pushfq\n"
      "orq $0x100, (%%rsp)\n"
      "popfq\n"
      "1:\n"
      "call *0x20(%%rbx)\n"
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

// A job function reached although the worker counts are 0: the call stops and is counted as a fault at rva 0.
MSABI void stub_job() {
  g_fault_rip = g_exe.base;
  g_fault_addr = 0;
  siglongjmp(g_call_jmp, 1);
}

// 0x701cb0 asks vf +0x10 of the object at .data 0x3e0c630, which lives in another module of the game process (its
// vtable is outside the image); false, as in engine-vehicle's recordings (docs/re-gta/vehicles.md).
MSABI uint64_t exe_external_query() { return 0; }
// rand (import slot 0x512292c): ucrtbase's LCG on the seed the translation uses too (crtRandSeed), set at
// the start of every call to the game thread's seed (the crt dump: Wine's __thread_data, random_seed at +0x1c).
constexpr uint64_t kRandSlot = 0x512292c;
MSABI uint64_t exe_rand() {
  uint32_t& s = crtRandSeed;
  s = s * 214013u + 2531011u;
  return s >> 16 & 0x7fff;
}

void patch_jump(uint64_t rva, const void* to) {
  g_patched_jumps.insert(rva + 10);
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
  if (argc < 4) {
    std::fprintf(stderr,
                 "usage: %s <recording dir> <GTA5_Enhanced.dump.exe> <hook> [--calls N] [--missing out] [--trace out] "
                 "[--last N] [--twice] [--lifted] [--paths paths.tsc] [--touched out]\n",
                 argv[0]);
    return 2;
  }
  setvbuf(stdout, nullptr, _IOLBF, 0);
  const Entry* entry = nullptr;
  for (auto& e : kEntries)
    if (!std::strcmp(e.hook, argv[3])) entry = &e;
  if (!entry) {
    std::fprintf(stderr, "no entry for hook %s\n", argv[3]);
    return 2;
  }
  size_t max_calls = SIZE_MAX, last_calls = 0;
  const char* missing_out = nullptr;
  const char* trace_out = nullptr;
  const char* touched_out = nullptr;
  const char* paths_tsc = nullptr;
  bool twice = false, lifted = false;
  for (int i = 4; i < argc; i += 2) {
    if (!std::strcmp(argv[i], "--twice") || !std::strcmp(argv[i], "--lifted")) {
      (argv[i][2] == 't' ? twice : lifted) = true;
      i--;
      continue;
    }
    if (i + 1 >= argc) {
      std::fprintf(stderr, "%s needs a value\n", argv[i]);
      return 2;
    }
    if (!std::strcmp(argv[i], "--calls")) max_calls = std::strtoull(argv[i + 1], nullptr, 0);
    else if (!std::strcmp(argv[i], "--last")) last_calls = std::strtoull(argv[i + 1], nullptr, 0);
    else if (!std::strcmp(argv[i], "--missing")) missing_out = argv[i + 1];
    else if (!std::strcmp(argv[i], "--trace")) trace_out = argv[i + 1];
    else if (!std::strcmp(argv[i], "--touched")) touched_out = argv[i + 1];
    else if (!std::strcmp(argv[i], "--paths")) paths_tsc = argv[i + 1];
    else {
      std::fprintf(stderr, "unknown option %s\n", argv[i]);
      return 2;
    }
  }
  auto rec = ts::Recording::load(argv[1], {entry->hook});
  FILE* touched_file = touched_out ? std::fopen(touched_out, "w") : nullptr;
  load_images(argv[2]);
  if (lifted && !entry->lifted) {
    std::fprintf(stderr, "%s has no translation\n", entry->hook);
    return 2;
  }
  if (lifted && g_exe.base != kPreferred) {
    std::fprintf(stderr, "the dump is mapped at %#lx; the translation reads GTA globals at 0x140000000\n",
                 (unsigned long)g_exe.base);
    return 2;
  }
  if (paths_tsc && !lifted) {
    std::fprintf(stderr, "--paths needs --lifted\n");
    return 2;
  }
  std::unique_ptr<tse::paths::PathFind> paths;
  if (paths_tsc) paths = std::make_unique<tse::paths::PathFind>(paths_tsc);
  uint64_t paths_swapped = 0, paths_runs = 0;
  g_live = rec.image_base;
  auto snap = load_snap(std::string(argv[1]) + "/snap.bin");
  patch_jump(kJobCreate, (const void*)&stub_job);
  patch_jump(kJobEnqueue, (const void*)&stub_job);
  for (auto& h : kHostServices) patch_jump(h.rva, h.fn);
  patch_jump(0x701cb0, (const void*)&exe_external_query);
  reset_arena();
  g_stack = (uint64_t)mmap(nullptr, kStackSize, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
  tse::traffic::gAlloc = &arena_alloc;
  const uint64_t rand_fn = (uint64_t)&exe_rand;
  std::memcpy((void*)g_exe.va(kRandSlot), &rand_fn, 8);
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
  struct sigaction sf = {};
  sf.sa_sigaction = on_insn_fault;
  sf.sa_flags = SA_SIGINFO | SA_ONSTACK | SA_NODEFER;
  sigaction(SIGFPE, &sf, nullptr);
  sigaction(SIGILL, &sf, nullptr);
  struct sigaction st = {};
  st.sa_sigaction = on_trap;
  st.sa_flags = SA_SIGINFO | SA_ONSTACK;
  sigaction(SIGTRAP, &st, nullptr);
  struct sigaction sal = {};
  sal.sa_sigaction = on_alarm;
  sal.sa_flags = SA_SIGINFO | SA_ONSTACK;
  sigaction(SIGALRM, &sal, nullptr);
  const itimerval watchdog = {{0, 0}, {trace_out ? 120 : 5, 0}}, off = {};
  thread_setup();
  std::set<uint64_t> executed;
  std::set<std::pair<uint64_t, uint64_t>> icalls;

  const std::string hook = entry->hook;
  ts::Checker vs_rec{hook + " original vs recording"}, vs_self{hook + " original vs original (--twice)"},
      vs_lifted{hook + " translation vs original (--lifted)"};
  std::map<std::string, std::map<uint32_t, uint64_t>> bad_words, one_sided;
  std::map<uint64_t, uint64_t> missing_pages;
  std::set<uint64_t> missing_data;
  uint64_t calls_missing = 0, complete = 0, drain_faults = 0;
  std::map<std::pair<uint64_t, uint64_t>, uint64_t> faults;  // (rip rva, address) -> calls
  auto calls = rec.calls(hook);
  std::map<uint64_t, uint64_t> by_rdx;  // veh_ai: 0xdd2140's edx, full intelligence update (0xf68200 bl) or not
  size_t n = 0, skip = last_calls && last_calls < calls.size() ? calls.size() - last_calls : 0;
  for (auto& c : calls) {
    if (skip) {
      skip--;
      continue;
    }
    if (n == max_calls) break;
    n++;
    Memory m;
    std::set<uint64_t> covered;
    // The call's starting memory: a fresh TEB and TLS block, .data restored, the pre dumps, the bound IAT, empty serial queues, the heap of
    // the snapshot and dumps; .data pages nothing covers are inaccessible (a read is a missing page).
    auto prepare = [&] {
      thread_setup();
      reset_arena();
      std::memset((void*)g_stack, 0, kStackSize);
      std::memcpy(&crtRandSeed, c.pre_dump("crt").data() + 0x1c, 4);
      for (auto& w : writable) std::memcpy((void*)w.lo, w.pristine.data(), w.hi - w.lo);
      auto heap = place_pre(c);
      std::memcpy((void*)iat, iat_bound.data(), iat_bound.size());
      for (uint64_t q : kQueues) {
        std::memset((void*)(g_exe.base + q + kQueueCount), 0, 4);
        std::memset((void*)(g_exe.base + q + kQueueWorkers), 0, 4);
      }
      m.map(snap, heap);
      g_missing_call.clear();
      g_data_call.clear();
      // A .data page is covered by the snapshot or by a dump spanning all of it; the rest of a partly dumped page
      // holds the dump exe's values (other process, other keys), so reading it is a missing page.
      covered = snap_data;
      for (auto* d : memory_dumps(*c.pre))
        if (in_live(d->addr))
          for (uint64_t p = (d->addr + 0xfff) & ~0xfffull; p + 0x1000 <= d->addr + d->data.size(); p += 0x1000)
            covered.insert(p - g_live + g_exe.base);
      for (uint64_t q : kQueues) {
        covered.insert((g_exe.base + q + kQueueCount) & ~0xfffull);
        covered.insert((g_exe.base + q + kQueueWorkers) & ~0xfffull);
      }
      for (auto& w : writable)
        for (uint64_t p = w.lo & ~0xfffull; p < w.hi; p += 0x1000)
          if (!covered.count(p)) mprotect((void*)p, 0x1000, PROT_NONE);
    };
    prepare();
    std::vector<std::pair<uint64_t*, const tse::paths::Region*>> swapped;  // (slot, the game's region)
    auto mapped = [&](uint64_t lo, uint64_t hi) {
      for (auto [a, b] : m.runs)
        if (lo >= a && hi <= b) return true;
      return false;
    };
    auto paths_in = [&] {
      auto* slots = (uint64_t*)(g_exe.base + kPathRegions);
      for (uint32_t i = 0; i < 1024; i++) {  // the map half; the island slots hold unreadable values in story mode
        if (!covered.count((uint64_t)&slots[i] & ~0xfffull) || !slots[i]) continue;
        const auto* game = (const tse::paths::Region*)slots[i];
        if (!mapped(slots[i], slots[i] + sizeof(tse::paths::Region)) ||
            !mapped((uint64_t)game->nodes, (uint64_t)game->nodes + game->nodeCount * 0x28ull))
          continue;
        const tse::paths::Region* own = paths->regions[i];
        if (!own || own->nodeCount != game->nodeCount) {
          std::fprintf(stderr, "paths.tsc slot %u: %u nodes, the game's region %u\n", i, own ? own->nodeCount : 0,
                       game->nodeCount);
          std::exit(2);
        }
        for (uint32_t k = 0; k < own->nodeCount; k++) std::memcpy(own->nodes + k * 0x28 + 0x18, game->nodes + k * 0x28 + 0x18, 2);
        swapped.push_back({&slots[i], game});
        slots[i] = (uint64_t)own;
      }
      paths_swapped += swapped.size();
      paths_runs++;
    };
    auto paths_out = [&] {
      for (auto [slot, game] : swapped) {
        const auto* own = (const tse::paths::Region*)*slot;
        for (uint32_t k = 0; k < own->nodeCount; k++) std::memcpy(game->nodes + k * 0x28 + 0x18, own->nodes + k * 0x28 + 0x18, 2);
        *slot = (uint64_t)game;
      }
      swapped.clear();
    };
    // --touched: the heap pages no dump of this call overlaps start inaccessible; the first access records the page.
    g_touched_call.clear();
    if (touched_out) {
      std::set<uint64_t> dumped;
      for (auto* d : memory_dumps(*c.pre))
        if (!in_live(d->addr))
          for (uint64_t p = d->addr & ~0xfffull; p < d->addr + d->data.size(); p += 0x1000) dumped.insert(p);
      for (auto [lo, hi] : m.runs)
        for (uint64_t p = lo; p < hi; p += 0x1000)
          if (!dumped.count(p)) {
            g_snap_only.insert(p);
            mprotect((void*)p, 0x1000, PROT_NONE);
          }
    }
    auto& r = c.pre_regs();
    by_rdx[r.rdx]++;
    auto posts = c.post ? memory_dumps(*c.post) : std::vector<const ts::Dump*>{};  // the population hooks have none
    std::vector<std::vector<uint8_t>> gots(posts.size());
    volatile bool stepped = false;
    g_steps.clear();
    g_icalls_call.clear();
    g_prev = 0;
    g_in_call = true;
    bool faulted = sigsetjmp(g_call_jmp, 1) != 0;
    if (!faulted) {
      setitimer(ITIMER_REAL, &watchdog, nullptr);
      Args a = {r.rcx, r.rdx, r.r8, r.r9, g_exe.va(entry->rva), trace_out != nullptr, r.xmm_u(2)};
      invoke(&a);
      for (size_t i = 0; i < posts.size(); i++)
        gots[i].assign((const uint8_t*)posts[i]->addr, (const uint8_t*)posts[i]->addr + posts[i]->data.size());
      stepped = true;
      Args d = {0, 0, 0, 0, g_exe.va(kDrain), trace_out != nullptr, 0};
      invoke(&d);
    }
    setitimer(ITIMER_REAL, &off, nullptr);
    g_in_call = false;
    for (auto& w : writable) mprotect((void*)(w.lo & ~0xfffull), w.hi - (w.lo & ~0xfffull), PROT_READ | PROT_WRITE);
    for (uint64_t p : g_snap_only) mprotect((void*)p, 0x1000, PROT_READ | PROT_WRITE);
    g_snap_only.clear();
    for (auto [page, rip] : g_touched_call)
      std::fprintf(touched_file, "%zu %lx %lx %d\n", n - 1, (unsigned long)page, (unsigned long)rip, (int)faulted);
    for (uint64_t p : g_missing_call) missing_pages[p]++;
    for (uint64_t p : g_data_call) missing_data.insert(p - g_exe.base + g_live);
    calls_missing += !g_missing_call.empty();
    if (faulted) {
      faults[{g_fault_rip - g_exe.base, g_fault_addr}]++;
      thread_setup();
    }
    if (faulted && !stepped) {
      for (auto [lo, hi] : g_extra) munmap((void*)lo, hi - lo);
      g_extra.clear();
      m.unmap();
      continue;
    }
    complete += !faulted;
    drain_faults += faulted;
    executed.insert(g_steps.begin(), g_steps.end());
    icalls.insert(g_icalls_call.begin(), g_icalls_call.end());
    for (size_t i = 0; i < posts.size(); i++) {
      auto* post = posts[i];
      std::string label = label_of(c, post->id);
      const std::vector<uint8_t>& got = gots[i];
      std::vector<uint8_t> want(post->data.begin(), post->data.end());
      rebase(want.data(), want.size(), post->addr);
      const ts::Dump* pre = nullptr;
      for (auto* d : memory_dumps(*c.pre))
        if (d->addr == post->addr && d->data.size() == want.size()) pre = d;
      std::vector<uint8_t> in = pre ? std::vector<uint8_t>(pre->data.begin(), pre->data.end()) : std::vector<uint8_t>(want.size());
      rebase(in.data(), in.size(), post->addr);
      for (size_t o = 0; pre && o + 4 <= want.size(); o += 4) {
        bool call_wrote = std::memcmp(&got[o], &in[o], 4) != 0, rec_changed = std::memcmp(&want[o], &in[o], 4) != 0;
        if (std::memcmp(&want[o], &got[o], 4) == 0 || call_wrote == rec_changed) continue;
        one_sided[label][(uint32_t)o]++;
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
    // A call that ran to the end without unrecorded heap pages (they stay mapped across the runs) runs again from
    // the same memory, the original (--twice) or the translation (--lifted); every byte of the heap runs and of the
    // writable sections must come out the same. Uncovered .data pages hold the dump's values on both sides.
    if ((twice || lifted) && !faulted && g_missing_call.empty()) {
      std::vector<std::pair<uint64_t, std::vector<uint8_t>>> first;
      for (auto [lo, hi] : m.runs) first.push_back({lo, {(const uint8_t*)lo, (const uint8_t*)hi}});
      for (auto& w : writable) first.push_back({w.lo, {(const uint8_t*)w.lo, (const uint8_t*)w.hi}});
      first.push_back({g_arena, {(const uint8_t*)g_arena, (const uint8_t*)g_arena_top}});
      const uint64_t first_top = g_arena_top;
      for (bool translation : {false, true}) {
        if (!(translation ? lifted : twice)) continue;
        m.unmap();
        prepare();
        g_in_call = true;
        bool faulted2 = sigsetjmp(g_call_jmp, 1) != 0;
        if (!faulted2) {
          setitimer(ITIMER_REAL, &watchdog, nullptr);
          if (translation) {
            std::memcpy(gTeb, g_teb, sizeof gTeb);
            if (paths) paths_in();
            entry->lifted(r.rcx, r.rdx, r.xmm_u(2));
            tse::traffic::DeferredDrain(entry_rsp());
          } else {
            Args a = {r.rcx, r.rdx, r.r8, r.r9, g_exe.va(entry->rva), 0, r.xmm_u(2)};
            invoke(&a);
            Args d = {0, 0, 0, 0, g_exe.va(kDrain), 0, 0};
            invoke(&d);
          }
        }
        setitimer(ITIMER_REAL, &off, nullptr);
        g_in_call = false;
        for (auto& w : writable)
          mprotect((void*)(w.lo & ~0xfffull), w.hi - (w.lo & ~0xfffull), PROT_READ | PROT_WRITE);
        paths_out();
        if (faulted2) {
          std::printf("    frame %lu %s: fault at %#lx address %#lx\n", (unsigned long)c.frame,
                      translation ? "translation" : "twice", (unsigned long)g_fault_rip, (unsigned long)g_fault_addr);
          thread_setup();
        }
        uint64_t diff = g_arena_top != first_top;
        if (diff)
          std::printf("    frame %lu %s: arena %#lx bytes, original %#lx\n", (unsigned long)c.frame,
                      translation ? "translation" : "twice", (unsigned long)(g_arena_top - g_arena),
                      (unsigned long)(first_top - g_arena));
        for (auto& [lo, bytes] : first)
          for (size_t o = 0; !faulted2 && o < bytes.size(); o++)
            if (((const uint8_t*)lo)[o] != bytes[o] && diff++ < 4)
              std::printf("    frame %lu %s: %#lx original %02x %s %02x\n", (unsigned long)c.frame,
                          translation ? "translation" : "twice", (unsigned long)(lo + o), bytes[o],
                          translation ? "translation" : "second", ((const uint8_t*)lo)[o]);
        (translation ? vs_lifted : vs_self)
            .eq_u32(!faulted2 && g_missing_call.empty() && diff == 0, 1, "whole state", c.frame);
      }
    }
    for (auto [lo, hi] : g_extra) munmap((void*)lo, hi - lo);
    g_extra.clear();
    m.unmap();
  }
  std::printf("%zu calls, %lu ran to the end (step and drain), %lu faulted in the drain, %lu touched %zu unrecorded "
              "heap pages, %zu .data pages not covered, %zu snapshot pages\n",
              n, (unsigned long)complete, (unsigned long)drain_faults,
              (unsigned long)calls_missing, missing_pages.size(), missing_data.size(), snap.size());
  std::printf("  calls by rdx:");
  for (auto [v, k] : by_rdx) std::printf(" %#lx:%lu", (unsigned long)v, (unsigned long)k);
  std::printf("\n");
  if (missing_out) {
    FILE* f = std::fopen(missing_out, "w");
    for (auto& [p, k] : missing_pages) std::fprintf(f, "%lx\n", (unsigned long)p);
    for (uint64_t p : missing_data) std::fprintf(f, "%lx\n", (unsigned long)p);
    std::fclose(f);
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
    std::printf("  fault at rva %#lx address %#lx in %lu calls\n", (unsigned long)key.first, (unsigned long)key.second,
                (unsigned long)k);
  for (auto& [l, ws] : bad_words) {
    std::printf("  original vs recording %s words:", l.c_str());
    for (auto& [o, k] : ws) std::printf(" +%#x:%lu", o, (unsigned long)k);
    std::printf("\n");
  }
  for (auto& [l, ws] : one_sided) {
    std::printf("  changed on one side only (workers / other threads), %s words:", l.c_str());
    for (auto& [o, k] : ws) std::printf(" +%#x:%lu", o, (unsigned long)k);
    std::printf("\n");
  }
  if (touched_file) std::fclose(touched_file);
  int rc = vs_rec.checked ? vs_rec.report() : 0;  // the population hooks record no outputs
  if (twice) rc |= vs_self.report();
  if (paths)
    std::printf("--paths: %lu translation runs, %.1f region slots on the engine's regions per run\n",
                (unsigned long)paths_runs, paths_runs ? (double)paths_swapped / paths_runs : 0.0);
  if (lifted) rc |= vs_lifted.report();
  return rc;
}
