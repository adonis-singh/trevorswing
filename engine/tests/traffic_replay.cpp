// A hook's recorded calls of GTA's traffic and population code run on recorded state, as tse_vehphys_replay does
// for ProcessPhysics. Hooks (kEntries): veh_ai, the vehicle AI update 0xdd2140 (traffic_ai.spec: intelligence
// update 0xf68200 through vf 0x38); veh_population, the vehicle population process 0xf03890; ped_population, the ped
// population process 0xd6a9d0 (population.spec). Each call's memory is a memory dump of the game at the entry of a
// held population call (<recording>/held/<hook>.<seq>.bin, the hook's hold with a path; gta_traffic_session.py): with
// --held each held call's own, else the newest; the call's pre dumps go over it:
// the image's writable sections start from the dump's values, restored before every call, and a heap page is read
// from the dump on the first access (a page the game had nothing readable at faults the call). Outputs (post dumps) are compared with the recording right after the entry returns;
// words only the recording changed or only the replay wrote are counted apart (other threads write the vehicle).
// Then the deferred-work drain 0xf7a350 runs on the work that call queued, as 0xe12fa0 does for a new vehicle (the
// game drains once per frame, in the world control pass 0xc50bf0). The
// queues' counts are 0 before the call and their worker counts (+0x4968 of 0x443beb8, 0x4440828, 0x4437478,
// 0x4445198) are 0, so every queued callback runs on the calling thread in queue order. The job enqueue 0x141f70
// runs the job on the calling thread, as the job worker 0x1427f0 does ([job+0x60](job)): the population job
// 0xf02a30, which the world control pass waits for later in the frame (0xf03510). The job create 0x141e70 is never
// reached (a call that reaches it stops and is counted as a fault at its return address, address 0).
// The bound import table is restored after each call's dumps. A call still running after 5 s (120 s with --trace)
// is stopped and counted as a fault at address ~0 (loops over memory later than the call).
// --trace out: every call is single-stepped; the image instructions (RVAs, lift.py --executed) and the targets of
// indirect calls and jumps (site RVA, target) of the calls whose step ran to the end are written to out and
// out.icalls (engine/tools/traffic/icall_sites.py turns them into lift.py --site arguments).
// --twice: every call that ran to the end runs a second time from the same memory, and the whole
// writable state (heap pages and image sections) must be equal after both.
// --lifted: the same for the hook's translation (veh_ai: tse::traffic::VehicleAIStep, engine/tools/traffic/
// lift_ai.sh) and DeferredDrain from the same memory: its whole writable state must equal the original's.
// --paths paths.tsc (with --lifted): the translation runs on the engine's path regions (tse::paths::PathFind, the
// player's ynds): each CPathFind map region slot (0x4426e10 +0x1640, 1024) whose region and nodes are in memory points
// at the engine's region, its nodes' route-search distances (+0x18) copied from the game's; after the run the
// slots are restored and the distances copied back before the comparison.
// --touched out: per call (index in the recording, faulted or not), the heap pages it read from the memory dump (no
// pre dump of the call covers them): "call page first-instruction faulted" lines, for traffic_capture.py.
// --last N: only the hook's last N calls.
// --held: only the held calls, each on its own dump: the calls whose memory is the game's at their entry, so the
// ones the original vs recording check is exact for.
//   tse_traffic_replay <recording dir> <GTA5_Enhanced.dump.exe> <hook> [--calls N] [--last N] [--held]
//                      [--trace out] [--twice] [--lifted] [--paths paths.tsc] [--touched out]
#include <fcntl.h>
#include <setjmp.h>
#include <signal.h>
#include <sys/time.h>
#include <ucontext.h>
#include <unistd.h>

#include <algorithm>
#include <filesystem>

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

// Host functions the game's code calls (bound host imports, host services) run on a stack of their own: a thunk
// per function loads it into rax and enters tr_host_call. The replay stack then holds only what the game's code
// writes there, as for a translation, whose host calls run on the host's stack. One level: no host function calls
// back into the game.
extern "C" {
__attribute__((visibility("hidden"))) uint64_t tr_game_rsp = 0, tr_host_rsp = 0;
void tr_host_call();
}
asm(".text\n"
    "tr_host_call:\n"
    "  mov %rsp, tr_game_rsp(%rip)\n"
    "  mov tr_host_rsp(%rip), %rsp\n"
    "  call *%rax\n"
    "  mov tr_game_rsp(%rip), %rsp\n"
    "  ret\n");

namespace {

using namespace gd;

uint64_t host_thunk(uint64_t fn) {
  static std::map<uint64_t, uint64_t> made;
  static uint8_t* code = (uint8_t*)mmap(nullptr, 0x10000, PROT_READ | PROT_WRITE | PROT_EXEC,
                                        MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
  static size_t used = 0;
  auto [it, fresh] = made.emplace(fn, 0);
  if (!fresh) return it->second;
  uint8_t* p = code + used;
  used += 32;
  const uint64_t call = (uint64_t)&tr_host_call;
  p[0] = 0x48, p[1] = 0xb8;  // movabs rax, fn
  std::memcpy(p + 2, &fn, 8);
  p[10] = 0x49, p[11] = 0xbb;  // movabs r11, tr_host_call
  std::memcpy(p + 12, &call, 8);
  p[20] = 0x41, p[21] = 0xff, p[22] = 0xe3;  // jmp r11
  return it->second = (uint64_t)p;
}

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
void lifted_veh_population(uint64_t, uint64_t, uint64_t) { tse::traffic::VehiclePopulation(entry_rsp()); }
void lifted_ped_population(uint64_t, uint64_t, uint64_t) { tse::traffic::PedPopulation(entry_rsp()); }

// Hook name, entry RVA, translation (null: not translated yet).
struct Entry {
  const char* hook;
  uint64_t rva;
  void (*lifted)(uint64_t rcx, uint64_t rdx, uint64_t xmm2);
};
constexpr Entry kEntries[] = {
    {"veh_ai", 0xdd2140, lifted_veh_ai}, {"veh_population", 0xf03890, lifted_veh_population},
    {"ped_population", 0xd6a9d0, lifted_ped_population}};

// veh_population_results 0xf03640 (population.spec): the pages of the population job's results once it has finished,
// later in the frame. veh_population's posts of those pages are compared with them: in GTA the job is still on a
// worker when veh_population returns, here it runs inline. Recordings before traffic_14 have no such hook.
constexpr const char* kResultsHook = "veh_population_results";
std::map<uint64_t, ts::Call> finished_results(const ts::Recording& rec, const std::string& hook) {
  std::map<uint64_t, ts::Call> by_frame;
  if (hook == "veh_population" && rec.hook_by_name(kResultsHook))
    for (auto& c : rec.calls(kResultsHook)) by_frame.emplace(c.frame, c);
  return by_frame;
}

constexpr uint64_t kPathRegions = 0x4426e10 + 0x1640;  // CPathFind's region slots (tse/paths.h)
constexpr uint64_t kDrain = 0xf7a350, kJobCreate = 0x141e70, kJobEnqueue = 0x141f70;
constexpr uint64_t kQueues[] = {0x443beb8, 0x4440828, 0x4437478, 0x4445198};
constexpr uint64_t kQueueCount = 0x3008, kQueueWorkers = 0x4968;

// A memory dump: "TSMEM001", u64 image base, u64 image size, then {u64 address, u64 size, bytes} chunks,
// page-aligned, in address order (the hook's dump_memory).
struct GameMemory {
  int fd = -1;
  uint64_t image_base = 0;
  std::vector<uint64_t> starts, ends, offsets;
  void open(const std::string& path) {
    if (fd >= 0) ::close(fd);
    starts.clear(), ends.clear(), offsets.clear();
    fd = ::open(path.c_str(), O_RDONLY);
    char magic[8];
    uint64_t hdr[2];
    if (fd < 0 || pread(fd, magic, 8, 0) != 8 || std::memcmp(magic, "TSMEM001", 8) || pread(fd, hdr, 16, 8) != 16) {
      std::fprintf(stderr, "%s: not a TSMEM001 memory dump\n", path.c_str());
      std::exit(2);
    }
    image_base = hdr[0];
    for (uint64_t o = 24; pread(fd, hdr, 16, o) == 16; o += 16 + hdr[1]) {
      starts.push_back(hdr[0]);
      ends.push_back(hdr[0] + hdr[1]);
      offsets.push_back(o + 16);
    }
  }
  bool has(uint64_t page) const {
    auto i = std::upper_bound(starts.begin(), starts.end(), page) - starts.begin() - 1;
    return i >= 0 && page + 0x1000 <= ends[i];
  }
  // The page at live address page, rebased, into dst (async-signal-safe).
  void read(uint64_t page, uint8_t* dst) const {
    auto i = std::upper_bound(starts.begin(), starts.end(), page) - starts.begin() - 1;
    if (pread(fd, dst, 0x1000, offsets[i] + page - starts[i]) != 0x1000) _exit(2);
    rebase(dst, 0x1000, page);
  }
};
GameMemory g_mem;

struct Writable {
  uint64_t lo, hi;
  std::vector<uint8_t> pristine;
};

std::vector<uint64_t> g_loaded;               // heap pages read from the memory dump in this call (reserved, kMaxLoaded)
constexpr size_t kMaxLoaded = 1 << 16;
// --touched: such page -> the first instruction to access it (an RVA in the image, else its address: ucrtbase's memcpy)
std::map<uint64_t, uint64_t> g_touched_call;
bool g_touch = false;
sigjmp_buf g_call_jmp;
bool g_in_call = false;
uint64_t g_fault_rip = 0, g_fault_addr = 0;
void on_segv(int, siginfo_t* si, void* ctx) {
  uint64_t rip = ((ucontext_t*)ctx)->uc_mcontext.gregs[REG_RIP];
  uint64_t a = (uint64_t)si->si_addr, page = a & ~0xfffull;
  // the live image's pages are in the dump too, but the replay's image is at g_exe.base: a live image address faults
  if (si->si_code == SEGV_MAPERR && a >= 0x10000 && a < 0x800000000000ull && g_loaded.size() < kMaxLoaded &&
      !in_live(page) && g_mem.has(page) &&
      mmap((void*)page, 0x1000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0) ==
          (void*)page) {
    g_mem.read(page, (uint8_t*)page);
    g_loaded.push_back(page);
    if (g_touch) g_touched_call.emplace(page, rip >= g_exe.base && rip < g_exe.base + g_exe.size ? rip - g_exe.base : rip);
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
// A division fault or an invalid instruction (memory later than the call as divisor or jump target) stops the call, counted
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

// A host function (through host_thunk) stops the call: a fault at the game's call to it (the return address at the
// game rsp the thunk saved).
[[noreturn]] void stop_call(uint64_t addr) {
  g_fault_rip = *(const uint64_t*)tr_game_rsp;
  g_fault_addr = addr;
  siglongjmp(g_call_jmp, 1);
}
const char* g_unresolved = nullptr;  // the unbound import the faulted call reached
// pe's stub for an unbound import: inside a call, a fault of that call, address ~2.
void on_unresolved(const char* import) {
  if (!g_in_call) return;
  g_unresolved = import;
  stop_call(~2ull);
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

uint64_t g_host_rsp = 0, g_call_target = 0;

// ms_abi call with the recorded argument registers (xmm2: its low float) on the replay stack and every other
// register zero, as a translation's entry starts (Cpu c{}); with a->trace, EFLAGS.TF is set across the call.
__attribute__((noinline)) void invoke(Args* a) {
  g_call_target = a->fn;
  asm volatile(
      "push %%rbx\n"
      "push %%rbp\n"
      "mov %%rsp, %1\n"
      "mov %0, %%rbx\n"
      "vzeroall\n"
      "mov 0x00(%%rbx), %%rcx\n"
      "mov 0x08(%%rbx), %%rdx\n"
      "mov 0x10(%%rbx), %%r8\n"
      "mov 0x18(%%rbx), %%r9\n"
      "movd 0x30(%%rbx), %%xmm2\n"
      "mov 0x38(%%rbx), %%rsp\n"
      "cmpq $0, 0x28(%%rbx)\n"
      "je 1f\n"
      "pushfq\n"
      "orq $0x100, (%%rsp)\n"
      "popfq\n"
      "1:\n"
      "xor %%eax, %%eax\n"
      "xor %%ebx, %%ebx\n"
      "xor %%esi, %%esi\n"
      "xor %%edi, %%edi\n"
      "xor %%ebp, %%ebp\n"
      "xor %%r10d, %%r10d\n"
      "xor %%r11d, %%r11d\n"
      "xor %%r12d, %%r12d\n"
      "xor %%r13d, %%r13d\n"
      "xor %%r14d, %%r14d\n"
      "xor %%r15d, %%r15d\n"
      "call *%2\n"
      "pushfq\n"
      "andq $-0x101, (%%rsp)\n"
      "popfq\n"
      "mov %1, %%rsp\n"
      "pop %%rbp\n"
      "pop %%rbx\n"
      :
      : "r"(a), "m"(g_host_rsp), "m"(g_call_target)
      : "rax", "rcx", "rdx", "rsi", "rdi", "r8", "r9", "r10", "r11", "r12", "r13", "r14", "r15", "xmm0", "xmm1",
        "xmm2", "xmm3", "xmm4", "xmm5", "xmm6", "xmm7", "xmm8", "xmm9", "xmm10", "xmm11", "xmm12", "xmm13", "xmm14",
        "xmm15", "memory", "cc");
}

// 0x141e70 reached: the call stops and is counted as a fault at its return address, address 0.
MSABI void stub_job() {
  g_fault_rip = (uint64_t)__builtin_return_address(0);
  g_fault_addr = 0;
  siglongjmp(g_call_jmp, 1);
}

// 0x141f70(job): a tail jump to the job, so it starts on the enqueue's entry rsp, as tse::traffic's runJob does.
extern "C" void exe_enqueue();
asm(".text\nexe_enqueue:\n  jmp *0x60(%rcx)\n");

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
// RAGE's mutex lock 0x138250 (WaitForSingleObject INFINITE on the handle in rcx) and unlock 0x1382a0 (ReleaseMutex):
// true for a handle, as on one thread.
constexpr uint64_t kMutexLock = 0x138250, kMutexUnlock = 0x1382a0;
MSABI uint64_t exe_mutex(uint64_t handle) { return handle != 0; }
// QueryPerformanceCounter (slot 0x512162c; the timer start 0x12d3c0 reads it): 0, as in the translation.
constexpr uint64_t kQpcSlot = 0x512162c;
MSABI uint64_t exe_qpc(uint64_t* counter) {
  *counter = 0;
  return 1;
}
// _stricmp (slot 0x51227f4): the translation's liftStricmp. ucrtbase's own faults on the replay's thread (its locale
// lookup), and the exe imports no setlocale.
constexpr uint64_t kStricmpSlot = 0x51227f4;
MSABI uint64_t exe_stricmp(uint64_t a, uint64_t b) { return liftStricmp(a, b); }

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

// The heap pages of a call's pre dumps, mapped once per call: the memory dump's bytes (0xcd where the game had nothing),
// the dumps over them.
struct Memory {
  std::vector<std::pair<uint64_t, uint64_t>> runs;
  void map(const std::vector<const ts::Dump*>& dumps) {
    std::set<uint64_t> pages;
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
      for (uint64_t p = lo; p < hi; p += 0x1000)
        if (g_mem.has(p)) g_mem.read(p, (uint8_t*)p);
        else std::memset((void*)p, 0xcd, 0x1000);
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

std::vector<uint8_t> pe_header(const std::string& exe) {
  FILE* f = std::fopen(exe.c_str(), "rb");
  std::vector<uint8_t> h(0x1000);
  if (!f || std::fread(h.data(), 1, h.size(), f) != h.size()) std::exit(2);
  std::fclose(f);
  return h;
}

// The import address table (data directory 12) as bound by load_images; the live game's values (dumps, memory.bin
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
                 "usage: %s <recording dir> <GTA5_Enhanced.dump.exe> <hook> [--calls N] [--last N] [--held] "
                 "[--trace out] [--twice] [--lifted] [--paths paths.tsc] [--touched out]\n",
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
  const char* trace_out = nullptr;
  const char* touched_out = nullptr;
  const char* paths_tsc = nullptr;
  bool twice = false, lifted = false, held = false;
  for (int i = 4; i < argc; i += 2) {
    if (!std::strcmp(argv[i], "--twice") || !std::strcmp(argv[i], "--lifted") || !std::strcmp(argv[i], "--held")) {
      (argv[i][2] == 't' ? twice : argv[i][2] == 'l' ? lifted : held) = true;
      i--;
      continue;
    }
    if (i + 1 >= argc) {
      std::fprintf(stderr, "%s needs a value\n", argv[i]);
      return 2;
    }
    if (!std::strcmp(argv[i], "--calls")) max_calls = std::strtoull(argv[i + 1], nullptr, 0);
    else if (!std::strcmp(argv[i], "--last")) last_calls = std::strtoull(argv[i + 1], nullptr, 0);
    else if (!std::strcmp(argv[i], "--trace")) trace_out = argv[i + 1];
    else if (!std::strcmp(argv[i], "--touched")) touched_out = argv[i + 1];
    else if (!std::strcmp(argv[i], "--paths")) paths_tsc = argv[i + 1];
    else {
      std::fprintf(stderr, "unknown option %s\n", argv[i]);
      return 2;
    }
  }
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
  std::map<std::pair<std::string, uint64_t>, std::filesystem::path> held_dumps;  // (hook, seq) -> dump
  std::filesystem::path newest;
  std::pair<std::string, uint64_t> newest_call;
  for (auto& f : std::filesystem::directory_iterator(std::string(argv[1]) + "/held")) {
    const std::string stem = f.path().stem();
    const size_t dot = stem.rfind('.');
    const std::pair<std::string, uint64_t> k{stem.substr(0, dot), std::stoull(stem.substr(dot + 1))};
    held_dumps[k] = f.path();
    if (newest.empty() || f.last_write_time() > std::filesystem::last_write_time(newest)) newest = f.path(), newest_call = k;
  }
  if (newest.empty()) {
    std::fprintf(stderr, "%s/held has no memory dumps\n", argv[1]);
    return 2;
  }
  auto rec = ts::Recording::load(argv[1], {entry->hook, kResultsHook, newest_call.first});
  // The held call's TLS block: the main thread's, which every hook here runs on.
  auto tls_of = [&](const std::string& h, uint64_t seq) {
    for (auto& c : rec.calls(h))
      if (c.seq == seq) {
        const auto t = c.pre_dump("tls_block");
        if (t.size() != 8) {
          std::fprintf(stderr, "%s call %lu has no 8-byte tls_block dump\n", h.c_str(), (unsigned long)seq);
          std::exit(2);
        }
        uint64_t v;
        std::memcpy(&v, t.data(), 8);
        return v;
      }
    std::fprintf(stderr, "the recording has no complete %s call %lu\n", h.c_str(), (unsigned long)seq);
    std::exit(2);
  };
  const uint64_t newest_tls = tls_of(newest_call.first, newest_call.second);
  g_live = rec.image_base;
  g_loaded.reserve(kMaxLoaded);
  g_touch = touched_out != nullptr;
  patch_jump(kJobCreate, (const void*)&stub_job);
  patch_jump(kJobEnqueue, (const void*)&exe_enqueue);
  for (auto& h : kHostServices) patch_jump(h.rva, (const void*)host_thunk((uint64_t)h.fn));
  patch_jump(0x701cb0, (const void*)host_thunk((uint64_t)&exe_external_query));
  patch_jump(kMutexLock, (const void*)host_thunk((uint64_t)&exe_mutex));
  patch_jump(kMutexUnlock, (const void*)host_thunk((uint64_t)&exe_mutex));
  reset_arena();
  g_stack = (uint64_t)mmap(nullptr, kStackSize, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
  tr_host_rsp = (uint64_t)mmap(nullptr, kStackSize, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0) +
                kStackSize - 0x20;
  tse::traffic::gAlloc = &arena_alloc;
  const uint64_t rand_fn = (uint64_t)&exe_rand;
  std::memcpy((void*)g_exe.va(kRandSlot), &rand_fn, 8);
  const uint64_t qpc_fn = (uint64_t)&exe_qpc;
  std::memcpy((void*)g_exe.va(kQpcSlot), &qpc_fn, 8);
  const uint64_t stricmp_fn = (uint64_t)&exe_stricmp;
  std::memcpy((void*)g_exe.va(kStricmpSlot), &stricmp_fn, 8);
  {
    auto [at, bound] = bound_iat(argv[2]);
    for (uint64_t slot = at; slot + 8 <= at + bound.size(); slot += 8) {
      uint64_t& fn = *(uint64_t*)slot;
      const bool game = (fn >= g_exe.base && fn < g_exe.base + g_exe.size) || (fn >= g_ucrt.base && fn < g_ucrt.base + g_ucrt.size);
      if (fn && !game) fn = host_thunk(fn);
    }
  }
  auto [iat, iat_bound] = bound_iat(argv[2]);

  auto writable = writable_sections(argv[2]);
  std::filesystem::path memory;
  // The dump's image sections become the calls' starting .data.
  auto use_memory = [&](const std::filesystem::path& path) {
    if (path == memory) return;
    memory = path;
    g_mem.open(path);
    if (g_mem.image_base != g_live) {
      std::fprintf(stderr, "%s: image base %#lx, the recording's %#lx\n", path.c_str(), (unsigned long)g_mem.image_base,
                   (unsigned long)g_live);
      std::exit(2);
    }
    for (auto& w : writable) {
      for (uint64_t p = w.lo; p < w.hi; p += 0x1000) {
        uint8_t page[0x1000];
        g_mem.read(p - g_exe.base + g_live, page);
        std::memcpy((void*)p, page, std::min<uint64_t>(0x1000, w.hi - p));
      }
      w.pristine.assign((const uint8_t*)w.lo, (const uint8_t*)w.hi);
    }
  };
  use_memory(newest);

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
  pe::on_unresolved = on_unresolved;
  const itimerval watchdog = {{0, 0}, {trace_out ? 120 : 5, 0}}, off = {};
  thread_setup();
  std::set<uint64_t> executed;
  std::set<std::pair<uint64_t, uint64_t>> icalls;

  const std::string hook = entry->hook;
  ts::Checker vs_rec{hook + " original vs recording"}, vs_self{hook + " original vs original (--twice)"},
      vs_lifted{hook + " translation vs original (--lifted)"};
  std::map<std::string, std::map<uint32_t, uint64_t>> bad_words, one_sided;
  std::set<uint64_t> loaded;
  uint64_t complete = 0, drain_faults = 0;
  std::map<std::pair<uint64_t, uint64_t>, uint64_t> faults;  // (rip rva, address) -> calls
  std::map<uint64_t, std::string> unresolved_at;               // return rva of a fault at address ~2 -> the import
  auto calls = rec.calls(hook);
  const auto results = finished_results(rec, hook);
  std::map<uint64_t, uint64_t> by_rdx;  // veh_ai: 0xdd2140's edx, full intelligence update (0xf68200 bl) or not
  size_t n = 0, skip = last_calls && last_calls < calls.size() ? calls.size() - last_calls : 0;
  if (held)
    for (auto& [k, path] : held_dumps)
      if (k.first == hook && std::none_of(calls.begin(), calls.end(), [&](auto& c) { return c.seq == k.second; })) {
        std::fprintf(stderr, "--held: the recording has no complete %s call %lu\n", hook.c_str(), k.second);
        std::exit(2);
      }
  for (auto& c : calls) {
    if (skip) {
      skip--;
      continue;
    }
    uint64_t tls = newest_tls;  // the TLS block of the held call whose dump is the memory (its pages are the dump's)
    if (held) {
      auto d = held_dumps.find({hook, c.seq});
      if (d == held_dumps.end()) continue;
      use_memory(d->second);
      tls = tls_of(hook, c.seq);
    }
    if (n == max_calls) break;
    n++;
    Memory m;
    // The call's starting memory: a fresh TEB whose TLS slots point at the game thread's block, .data restored, the pre dumps, the bound IAT, empty
    // serial queues, the pre dumps' heap pages, and the pages read from the memory dump so far reread.
    auto prepare = [&] {
      thread_setup();
      for (auto& s : g_tls_slots) s = tls;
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
      m.map(heap);
      for (uint64_t p : g_loaded) g_mem.read(p, (uint8_t*)p);
    };
    prepare();
    std::vector<std::pair<uint64_t*, const tse::paths::Region*>> swapped;  // (slot, the game's region)
    auto in_memory = [&](uint64_t lo, uint64_t hi) {
      for (uint64_t p = lo & ~0xfffull; p < hi; p += 0x1000)
        if (!g_mem.has(p) && std::none_of(m.runs.begin(), m.runs.end(), [&](auto r) { return p >= r.first && p < r.second; }))
          return false;
      return true;
    };
    auto paths_in = [&] {
      auto* slots = (uint64_t*)(g_exe.base + kPathRegions);
      for (uint32_t i = 0; i < 1024; i++) {  // the map half; the island slots hold unreadable values in story mode
        if (!slots[i]) continue;
        const auto* game = (const tse::paths::Region*)slots[i];
        if (!in_memory(slots[i], slots[i] + sizeof(tse::paths::Region)) ||
            !in_memory((uint64_t)game->nodes, (uint64_t)game->nodes + game->nodeCount * 0x28ull))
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
    g_touched_call.clear();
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
      for (size_t i = 0; i < posts.size(); i++) {
        const uint64_t at = in_live(posts[i]->addr) ? g_exe.base + (posts[i]->addr - g_live) : posts[i]->addr;
        gots[i].assign((const uint8_t*)at, (const uint8_t*)at + posts[i]->data.size());
      }
      stepped = true;
      Args d = {0, 0, 0, 0, g_exe.va(kDrain), trace_out != nullptr, 0};
      invoke(&d);
    }
    setitimer(ITIMER_REAL, &off, nullptr);
    g_in_call = false;
    for (auto [page, rip] : g_touched_call)
      std::fprintf(touched_file, "%zu %lx %lx %d\n", n - 1, (unsigned long)page, (unsigned long)rip, (int)faulted);
    loaded.insert(g_loaded.begin(), g_loaded.end());
    if (faulted) {
      faults[{g_fault_rip - g_exe.base, g_fault_addr}]++;
      if (g_unresolved) unresolved_at[g_fault_rip - g_exe.base] = g_unresolved;
      g_unresolved = nullptr;
      thread_setup();
    }
    if (faulted && !stepped) {
      for (uint64_t p : g_loaded) munmap((void*)p, 0x1000);
      g_loaded.clear();
      m.unmap();
      continue;
    }
    complete += !faulted;
    drain_faults += faulted;
    executed.insert(g_steps.begin(), g_steps.end());
    icalls.insert(g_icalls_call.begin(), g_icalls_call.end());
    size_t one_sided_shown = 0;
    for (size_t i = 0; i < posts.size(); i++) {
      auto* post = posts[i];
      std::string label = label_of(c, post->id);
      const std::vector<uint8_t>& got = gots[i];
      const ts::Dump* expect = post;
      if (auto r = results.find(c.frame); r != results.end())
        for (auto* d : memory_dumps(*r->second.pre))
          if (d->addr == post->addr && d->data.size() == post->data.size()) expect = d;
      std::vector<uint8_t> want(expect->data.begin(), expect->data.end());
      rebase(want.data(), want.size(), post->addr);
      const ts::Dump* pre = nullptr;
      for (auto* d : memory_dumps(*c.pre))
        if (d->addr == post->addr && d->data.size() == want.size()) pre = d;
      std::vector<uint8_t> in = pre ? std::vector<uint8_t>(pre->data.begin(), pre->data.end()) : std::vector<uint8_t>(want.size());
      rebase(in.data(), in.size(), post->addr);
      for (size_t o = 0; pre && o + 4 <= want.size(); o += 4) {
        bool call_wrote = std::memcmp(&got[o], &in[o], 4) != 0, rec_changed = std::memcmp(&want[o], &in[o], 4) != 0;
        if (std::memcmp(&want[o], &got[o], 4) == 0 || call_wrote == rec_changed) continue;
        if (one_sided_shown++ < 12)
          std::printf("    frame %lu %s +%#zx changed on one side: recorded input %08x, recorded output %08x, replay %08x\n",
                      (unsigned long)c.frame, label.c_str(), o, *(uint32_t*)&in[o], *(uint32_t*)&want[o],
                      *(uint32_t*)&got[o]);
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
    // A call that ran to the end runs again from the same memory, the original (--twice) or the translation
    // (--lifted); every byte of the heap pages and of the writable sections must come out the same.
    if ((twice || lifted) && !faulted) {
      std::vector<std::pair<uint64_t, std::vector<uint8_t>>> first;
      for (auto [lo, hi] : m.runs) first.push_back({lo, {(const uint8_t*)lo, (const uint8_t*)hi}});
      for (uint64_t p : g_loaded) first.push_back({p, {(const uint8_t*)p, (const uint8_t*)p + 0x1000}});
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
          for (size_t o = 0; !faulted2 && o + 8 <= bytes.size(); o += 8) {
            uint64_t was, now;
            std::memcpy(&was, &bytes[o], 8);
            std::memcpy(&now, (const uint8_t*)lo + o, 8);
            if (was != now && diff++ < 4)
              std::printf("    frame %lu %s: %#lx original %016lx %s %016lx\n", (unsigned long)c.frame,
                          translation ? "translation" : "twice", (unsigned long)(lo + o), (unsigned long)was,
                          translation ? "translation" : "second", (unsigned long)now);
          }
        (translation ? vs_lifted : vs_self)
            .eq_u32(!faulted2 && diff == 0, 1, "whole state", c.frame);
      }
    }
    for (uint64_t p : g_loaded) munmap((void*)p, 0x1000);
    g_loaded.clear();
    m.unmap();
  }
  std::printf("%zu calls, %lu ran to the end (step and drain), %lu faulted in the drain, %zu heap pages read from "
              "the memory dumps\n",
              n, (unsigned long)complete, (unsigned long)drain_faults, loaded.size());
  std::printf("  calls by rdx:");
  for (auto [v, k] : by_rdx) std::printf(" %#lx:%lu", (unsigned long)v, (unsigned long)k);
  std::printf("\n");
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
    if (key.second == ~2ull)
      std::printf("  call to unresolved import %s returning to rva %#lx in %lu calls\n", unresolved_at[key.first].c_str(),
                  (unsigned long)key.first, (unsigned long)k);
    else
      std::printf("  fault at rva %#lx address %#lx in %lu calls\n", (unsigned long)key.first,
                  (unsigned long)key.second, (unsigned long)k);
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
