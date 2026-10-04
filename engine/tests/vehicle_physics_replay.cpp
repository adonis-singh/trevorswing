// GTA's CAutomobile::ProcessPhysics 0xdb8a00 (vehicle.spec veh_physics, or any hook of vehicle.spec with --hook NAME
// --rva RVA; a pre dump 'arg5' is the fifth argument, on the stack) run on recorded state: each call's memory is
// the snapshot the session fetched after the drive (snap.bin, fetch_snapshot.py), the call's pre dumps over it, and
// the image's writable sections restored to the dump's values before every call. The integrator job submission
// 0x141f70 is a stub that records the job; every submitted job runs after the call, on both sides (prepare_jobs).
// 0x701cb0 asks the object at .data 0x3e0c630,
// which lives in another module of the game process (vtable 0x6ffff695e700 in veh-drive-5), through vf +0x10; it
// returns false here (the CControl getter 0x4f0c30 then picks the player's CControl 0x3d7ec30). Pool allocation and regd
// references are gta_dump.h's host services (kHostServices). Outputs (post dumps) are compared with the
// recording. Words another thread writes during the call are named with --concurrent label:+off,... and counted apart
// when only one side changed them; any other difference fails.
// --missing out: heap pages no dump or snapshot page covers (mapped zeroed) and image .data pages a call touched that
// neither covers, as live addresses, for fetch_snapshot.py. With --memory FILE (the drive's memory.bin, the hook's
// dump_memory) every heap and .data page the snapshot lacks holds FILE's bytes under the dumps, and the ones a call
// used are listed, so a snapshot of what one run lists gives the same run.
// --trace out: every call (with --loop: every event of --hook) is single-stepped; the image instructions (RVAs,
// lift.py --executed) and the targets of indirect calls and jumps of the calls that ran to the end are
// written to out and out.icalls.
// --touched out: heap and .data pages the calls that ran to the end accessed: page (live address), calls, first
// instruction RVA, source (snapshot, snapshot-data, or the pre dump label). Pages from the snapshot are later than the
// call; the ones that change while driving belong in per-call dumps.
//   tse_vehphys_replay <recording dir> <GTA5_Enhanced.dump.exe> [--hook NAME --rva RVA] [--skip K] [--calls N] [--missing out
//                      [--memory FILE]]
//                      [--trace out]
//                      [--touched out]
//                      [--concurrent label:+off,...] [--port] [--loop out [--lifted] [--watch "hook label +off"]
//                      [--access out]]
//                      [--bindings]
// --task-boot: vehicle/task/control replay through actual BootVehicleBindings/full-register boot dispatch.
// --nested-control-inputs: exit-decision input memory from its same-thread nested query pre records;
// rejects unreadable or changing inputs. Does not use query returns or task post state.
// --port: after the original, the call's memory is set up again and the translation (tse::veh) runs on it; every
// mapped heap page and the writable sections must then equal what the original left.
// Arguments: rcx, rdx, r8, r9 and xmm0-3 as recorded. A call still running after 0.3 s (120 s with --trace) is stopped
// and reported as a fault at address ~0 (loops over stale snapshot data).
#include <fcntl.h>
#include <setjmp.h>
#include <sys/time.h>
#include <signal.h>
#include <ucontext.h>

#include <algorithm>
#include <bit>
#include <optional>
#include <set>

#include "gta_access.h"
#include "gta_dump.h"
#include "msm2/math.h"
#include "tse/traffic.h"
#include "vehicle_fixture.h"
#include "tse/vehicle.h"
#include "tse/vehicle_driving.h"
#include "tse/vehicle_tasks.h"
#include "tse/vehicle_boot.h"
#include "../src/boot/boot.h"
#include "../src/core/lifted/runtime.h"
#include "../src/core/lifted/teb.h"

namespace {

bool g_port_running = false;
bool g_port_boot_call = false;
struct PortableBranchStop {};
uint64_t g_port_unreached = 0;
std::optional<uint64_t> g_port_bad_target;  // with g_port_unreached the site: an indirect call to an untranslated target
sigjmp_buf g_port_jmp;

}  // namespace

uint64_t G(uint64_t rva) { return gd::g_exe.base + rva; }
uint64_t liftCode(uint64_t p) { return p - gd::g_exe.base; }
uint32_t liftTimeGetTime() { return 0; }
void liftBadTarget(uint64_t site, uint64_t target) {
  if (!g_port_running) {
    std::fprintf(stderr, "translation: call at %#lx to untranslated %#lx\n", (unsigned long)site, (unsigned long)target);
    std::abort();
  }
  g_port_unreached = site;
  g_port_bad_target = target;
  if (g_port_boot_call) throw PortableBranchStop{};
  siglongjmp(g_port_jmp, 1);
}
void liftUnreached(uint64_t rva) {
  if (!g_port_running) std::abort();
  g_port_unreached = rva;
  g_port_bad_target.reset();
  if (g_port_boot_call) throw PortableBranchStop{};
  siglongjmp(g_port_jmp, 1);
}

namespace {

using namespace gd;
using namespace gd::run;

std::vector<uint64_t> g_port_jobs;  // integrator jobs the translation submitted
std::optional<uint64_t> g_port_result;
// Native integrator returns RAX; signal vf118 is AL; task post/pre/frame callbacks write EAX.
const std::map<uint64_t, uint64_t> kReturnMasks={{0xf27cf0,~0ull},{0x16d7130,0xffffffff},{0x16df820,0xffffffff},{0x16d5bf0,0xffffffff},{0x16d43c0,0xffffffff},{0x16e0140,0xff},{0x16d5c20,0xff},{0x16df240,0xffffffff},{0x16d5ba0,0xffffffff},
    {0x165d590,0xffffffff},{0x166e2f0,0xffffffff},{0x1670b10,0xffffffff},{0x1670bd0,0xffffffff},
    {0x168e950,0xffffffff},{0x16952f0,0xffffffff},{0x1695d20,0xffffffff},{0x164fa10,0xffffffff},{0x6d6340,0xff}};

using Port = void (*)(uint64_t rsp, const ts::Regs& r, uint64_t arg5);
const std::map<uint64_t, Port> kPorts = {
    {0x6d58b0, [](uint64_t rsp, const ts::Regs& r, uint64_t) { tse::veh::updateControlHistory(rsp, r.rcx, uint8_t(r.rdx), uint32_t(r.r8)); }},
    {0x6d6340, [](uint64_t rsp, const ts::Regs& r, uint64_t) {
        float threshold; std::memcpy(&threshold, r.xmm[2], 4);
        g_port_result=tse::veh::heldControl(rsp, r.rcx, uint32_t(r.rdx), threshold,
                                           *reinterpret_cast<const tse::veh::ControlQueryOptions*>(r.r9));
    }},
    {0x164fa10, [](uint64_t rsp, const ts::Regs& r, uint64_t) { g_port_result=tse::veh::exitDecision(rsp, r.rcx, r.rdx); }},
    {0x165d590, [](uint64_t rsp, const ts::Regs& r, uint64_t) { g_port_result=tse::veh::enterPre(rsp, r.rcx); }},
    {0x166e2f0, [](uint64_t rsp, const ts::Regs& r, uint64_t) { g_port_result=tse::veh::enterPost(rsp, r.rcx); }},
    {0x1670b10, [](uint64_t rsp, const ts::Regs& r, uint64_t) { g_port_result=tse::veh::enterFrame(rsp, r.rcx); }},
    {0x1670bd0, [](uint64_t rsp, const ts::Regs& r, uint64_t) { g_port_result=tse::veh::enterSignals(rsp, r.rcx); }},
    {0x168e950, [](uint64_t rsp, const ts::Regs& r, uint64_t) { g_port_result=tse::veh::exitPre(rsp, r.rcx); }},
    {0x16952f0, [](uint64_t rsp, const ts::Regs& r, uint64_t) { g_port_result=tse::veh::exitPost(rsp, r.rcx); }},
    {0x1695d20, [](uint64_t rsp, const ts::Regs& r, uint64_t) { g_port_result=tse::veh::exitSignals(rsp, r.rcx); }},
    {0x16d7130, [](uint64_t rsp, const ts::Regs& r, uint64_t) { g_port_result=tse::veh::drivingAAPre(rsp, r.rcx); }},
    {0x16df820, [](uint64_t rsp, const ts::Regs& r, uint64_t) { g_port_result=tse::veh::drivingAAFrame(rsp, r.rcx); }},
    {0x16d5bf0, [](uint64_t rsp, const ts::Regs& r, uint64_t) { g_port_result=tse::veh::drivingADFrame(rsp, r.rcx); }},
    {0x16d43c0, [](uint64_t rsp, const ts::Regs& r, uint64_t) { g_port_result=tse::veh::drivingADPre(rsp, r.rcx); }},
    {0x16e0140, [](uint64_t rsp, const ts::Regs& r, uint64_t) { g_port_result=tse::veh::drivingAASignals(rsp, r.rcx); }},
    {0x16d5c20, [](uint64_t rsp, const ts::Regs& r, uint64_t) { g_port_result=tse::veh::drivingADSignals(rsp, r.rcx); }},
    {0x16df240, [](uint64_t rsp, const ts::Regs& r, uint64_t) { g_port_result=tse::veh::drivingAAPost(rsp, r.rcx); }},
    {0x16d5ba0, [](uint64_t rsp, const ts::Regs& r, uint64_t) { g_port_result=tse::veh::drivingADPost(rsp, r.rcx); }},
    {0xddd700,
     [](uint64_t rsp, const ts::Regs& r, uint64_t arg5) {
       float dt5;
       std::memcpy(&dt5, &arg5, 4);
       tse::veh::probeConsume(rsp, r.rcx, r.rdx, r.r8, r.r9, dt5);
     }},
    {0xddd050, [](uint64_t rsp, const ts::Regs& r, uint64_t) { tse::veh::probePrep(rsp, r.rcx, r.rdx); }},
    {0xdb8a00,
     [](uint64_t rsp, const ts::Regs& r, uint64_t) {
       float dt;
       std::memcpy(&dt, r.xmm[1], 4);
       tse::veh::processPhysics(rsp, r.rcx, dt, r.r8, r.r9);
     }},
    {0xea58a0, [](uint64_t rsp, const ts::Regs& r, uint64_t) { tse::veh::wheelContact(rsp, r.rcx, r.rdx, r.r8, r.r9); }},
    {0xdbbf90,
     [](uint64_t rsp, const ts::Regs& r, uint64_t) {
       float dt;
       std::memcpy(&dt, r.xmm[2], 4);
       tse::veh::processControl(rsp, r.rcx, r.rdx, dt);
     }},
    {0xe0ad80, [](uint64_t rsp, const ts::Regs& r, uint64_t) { tse::veh::writeBackMatrix(rsp, r.rcx, r.rdx, r.r8, r.r9); }},
    {0xdf1920, [](uint64_t rsp, const ts::Regs& r, uint64_t) { tse::veh::automobileVf378(rsp, r.rcx, r.rdx, r.r8, r.r9); }},
    {0x10768f0, [](uint64_t rsp, const ts::Regs& r, uint64_t) { tse::veh::colliderVelocity(rsp, r.rcx, r.rdx); }},
    {0x10767e0, [](uint64_t rsp, const ts::Regs& r, uint64_t) { tse::veh::colliderLastMatrix(rsp, r.rcx, r.rdx); }},
    {0x1077ec0, [](uint64_t rsp, const ts::Regs& r, uint64_t) { tse::veh::colliderJob(rsp, r.rcx); }},
    {0xf27cf0, [](uint64_t rsp, const ts::Regs& r, uint64_t) { g_port_result=tse::veh::integrateJob(rsp, r.rcx); }},
};

// The stack both the original and the translation run on: the call's recorded stack ('stk' pre dump, below and
// just above the recorded rsp) at the recorded rsp, else g_stack, zeroed before each run, entry rsp 0x1000 below
// its top. A PROT_NONE page below g_stack makes a call that overflows it fault instead of writing over the host's
// .bss.
constexpr size_t kStackSize = 0x20000;
uint8_t* const g_stack = [] {
  auto* p = (uint8_t*)mmap(nullptr, kStackSize + 0x1000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
  if (p == MAP_FAILED || mprotect(p, 0x1000, PROT_NONE)) std::exit(2);
  return p + 0x1000;
}();
uint64_t call_stack(const ts::Call& c) {
  for (auto* d : memory_dumps(*c.pre))
    if (label_of(c, d->id) == "stk") return c.pre_regs().rsp;
  std::memset(g_stack, 0, kStackSize);
  return (uint64_t)g_stack + kStackSize - 0x1000 + 8;
}

// The fifth argument the call trampoline stores at [rsp+0x28]: the 'arg5' pre dump, else the slot as placed (the
// recorded caller's value on a recorded stack, which the store must keep).
uint64_t call_arg5(const ts::Call& c, uint64_t rsp) {
  for (auto* d : memory_dumps(*c.pre))
    if (label_of(c, d->id) == "arg5") return *(const uint64_t*)d->data.data();
  return *(const uint64_t*)(rsp + 0x28);
}

// The thread-locals both the original and the translation see: the call's recorded TLS block ('tls' pre dump,
// vehicle.spec from veh-drive-13), else g_tls_block.
void point_tls(const ts::Call& c) {
  uint64_t block = (uint64_t)g_tls_block;
  for (auto* d : memory_dumps(*c.pre))
    if (label_of(c, d->id) == "tls") block = d->addr;
  for (auto& slot : g_tls_slots) slot = block;
  useTls(block);
}

// The outer exit-decision hook predates its controller dumps. Its nested query pre records
// capture read-only controller/history/options inputs inside the same thread and call interval.
// Never use a nested return or task post state, and reject inputs that change during the call.
std::vector<const ts::Dump*> nestedControlInputs(const ts::Recording& rec, const ts::Call& outer,
                                               const ts::Dump*& tls) {
  std::vector<const ts::Dump*> inputs;
  for (const auto& r : rec.records) {
    if (r.phase || r.tid != outer.pre->tid || r.frame != outer.frame ||
        r.qpc <= outer.pre->qpc || r.qpc >= outer.post->qpc) continue;
    const auto& h = rec.hooks.at(r.hook);
    if (h.name != "drv_y_held" && h.name != "drv_y_edge" && h.name != "drv_y_timed_edge") continue;
    for (const auto& definition : h.dumps) {
      size_t expected = definition.label == "io" ? 0x48 :
                        definition.label == "history" ? 0x500 :
                        definition.label == "options" ? 8 : 0;
      if (!expected || definition.phase) continue;
      auto found = std::find_if(r.dumps.begin(), r.dumps.end(), [&](const auto& d) { return d.id == definition.id; });
      if (found == r.dumps.end() || !found->ok || found->kind || !found->addr || found->data.size() != expected) {
        std::fprintf(stderr, "frame %lu: unreadable/incomplete nested %s input\n",
                     (unsigned long)outer.frame, definition.label.c_str());
        std::exit(2);
      }
      auto prior = std::find_if(inputs.begin(), inputs.end(), [&](const auto* d) {
        return d->addr == found->addr && d->data.size() == found->data.size();
      });
      if (prior == inputs.end()) inputs.push_back(&*found);
      else if (std::memcmp((*prior)->data.data(), found->data.data(), expected)) {
        std::fprintf(stderr, "frame %lu: nested controller input changed at %#lx\n",
                     (unsigned long)outer.frame, (unsigned long)found->addr);
        std::exit(2);
      }
    }
  }
  if (inputs.empty()) {
    std::fprintf(stderr, "frame %lu: no captured nested controller inputs\n", (unsigned long)outer.frame);
    std::exit(2);
  }
  // A directly captured outer PRE is authoritative; never borrow its POST or a later TLS value.
  for (const auto& definition : outer.hook->dumps) {
    if (definition.label != "tls" || definition.phase) continue;
    auto found = std::find_if(outer.pre->dumps.begin(), outer.pre->dumps.end(),
                             [&](const auto& d) { return d.id == definition.id; });
    if (found == outer.pre->dumps.end() || !found->ok || found->kind ||
        !found->addr || found->data.size() != 0x640) {
      std::fprintf(stderr, "frame %lu: unreadable/incomplete exit PRE TLS input\n",
                   (unsigned long)outer.frame);
      std::exit(2);
    }
    tls = &*found;
    inputs.push_back(tls);
    return inputs;
  }
  // Older ExitDecision captures have no TLS dump. Accept same-frame/thread snapshots only when
  // they bracket the complete call and the entire recorded TLS block stayed byte-identical.
  const ts::Dump *before = nullptr, *after = nullptr;
  uint64_t beforeTime = 0, afterTime = UINT64_MAX;
  for (const auto& r : rec.records) {
    if (r.tid != outer.pre->tid || r.frame != outer.frame) continue;
    const auto& h = rec.hooks.at(r.hook);
    for (const auto& definition : h.dumps) {
      if (definition.label != "tls" || definition.phase != r.phase) continue;
      auto d = std::find_if(r.dumps.begin(), r.dumps.end(), [&](const auto& v) { return v.id == definition.id; });
      if (d == r.dumps.end() || !d->ok || d->kind || d->data.size() != 0x640) continue;
      if (r.qpc < outer.pre->qpc && r.qpc > beforeTime) { before = &*d; beforeTime = r.qpc; }
      if (r.qpc > outer.post->qpc && r.qpc < afterTime) { after = &*d; afterTime = r.qpc; }
    }
  }
  if (!before || !after || before->addr != after->addr ||
      std::memcmp(before->data.data(), after->data.data(), before->data.size())) {
    std::fprintf(stderr, "frame %lu: missing or changing bracketing native TLS input\n", (unsigned long)outer.frame);
    std::exit(2);
  }
  tls = before;
  inputs.push_back(before);
  return inputs;
}
void placeNestedControl(const std::vector<const ts::Dump*>& inputs, std::vector<const ts::Dump*>& heap) {
  for (const auto* d : inputs) {
    if (in_live(d->addr)) {
      auto* dst = reinterpret_cast<uint8_t*>(g_exe.base + d->addr - g_live);
      std::memcpy(dst, d->data.data(), d->data.size());
      rebase(dst, d->data.size(), d->addr);
    } else heap.push_back(d);
  }
}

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

GameMemory g_memory;  // --memory

// The live page `live` from the memory dump into the mapped page `page`; false when the game had none there.
bool fill_from_memory(uint64_t page, uint64_t live) {
  if (g_memory.fd < 0 || !g_memory.has(live)) return false;
  g_memory.read(live, (uint8_t*)page);
  return true;
}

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
const char* g_unresolved = nullptr;  // the unbound import the faulted call reached
// pe's stub for an unbound import: inside a call, a fault of that call.
void on_unresolved(const char* import) {
  if (!g_in_call) return;
  g_unresolved = import;
  siglongjmp(g_call_jmp, 1);
}
// SIGSEGV, SIGBUS, and SIGFPE/SIGILL (stale snapshot data can divide by zero): inside a call, a fault of that call.
void on_fault(int sig, siginfo_t* si, void* ctx) {
  uint64_t rip = ((ucontext_t*)ctx)->uc_mcontext.gregs[REG_RIP];
  uint64_t a = (uint64_t)si->si_addr, page = a & ~0xfffull;
  bool segv = sig == SIGSEGV || sig == SIGBUS;
  if (segv && si->si_code == SEGV_ACCERR && access_fault(a, (ucontext_t*)ctx)) return;
  if (segv && si->si_code == SEGV_ACCERR && in_writable(a)) {
    mprotect((void*)page, 0x1000, PROT_READ | PROT_WRITE);
    g_data_call.insert(page);
    return;
  }
  if (segv && si->si_code == SEGV_ACCERR && g_touch && g_runs)
    for (auto [lo, hi] : *g_runs)
      if (a >= lo && a < hi) {
        mprotect((void*)page, 0x1000, PROT_READ | PROT_WRITE);
        g_touched_call.emplace(page, rip - g_exe.base);
        return;
      }
  if (segv && si->si_code == SEGV_MAPERR && a >= 0x10000 && a < 0x800000000000ull && g_extra.size() < 65536 &&
      mmap((void*)page, 0x1000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0) ==
          (void*)page) {
    g_extra.push_back({page, page + 0x1000});
    g_missing_call.insert(page);
    fill_from_memory(page, page);
    access_track(page);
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
  int n = std::snprintf(buf, sizeof buf, "signal %d at %p, rip %#lx (rva %#lx)\n", sig, si->si_addr, (unsigned long)rip,
                        (unsigned long)(rip - g_exe.base));
  (void)!write(2, buf, n);
  _exit(2);
}

bool g_tracing = false;  // the current call is single-stepped for --trace

void on_trap(int, siginfo_t*, void* ctx) {
  auto& gr = ((ucontext_t*)ctx)->uc_mcontext.gregs;
  if (access_stepped() && !g_tracing) {
    gr[REG_EFL] &= ~0x100ll;
    return;
  }
  trace_step(gr[REG_RIP]);
}

std::vector<uint64_t> g_jobs;
MSABI uint64_t stub_enqueue(uint64_t job) {
  g_jobs.push_back(job);
  return 0;
}

// The integrator job 0xf27cf0(job) the call submits (function at job +0x60, set at 0xddbcda) runs on a game worker,
// which may have finished it (the lock dec of the pending count at job +0xa0, veh +0x1560), be partway through it, or
// not have started it when the call returns and the post dumps are taken. Both sides run every submitted job after the
// call, kJobStack below its entry rsp (dead stack in the compare, so the call's argument slots stay as it left them).
// A recorded word then equals its value after the jobs or, while the recording shows a job still pending, before them.
constexpr uint64_t kJobStack = 0x1000;
bool g_job_pending;
std::vector<std::vector<uint8_t>> g_before_jobs;  // each post dump's range before the jobs ran
uint8_t* mapped_dump(uint64_t address) {
  return reinterpret_cast<uint8_t*>(in_live(address) ? g_exe.base + address - g_live : address);
}
void prepare_jobs(const ts::Call& c) {
  g_job_pending = false;
  g_before_jobs.clear();
  if (g_jobs.empty()) return;
  for (uint64_t j : g_jobs) {
    if (*(const uint64_t*)(j + 0x60) != g_exe.va(0xf27cf0)) {
      std::fprintf(stderr, "frame %lu: job %#lx is not the integrator\n", (unsigned long)c.frame, (unsigned long)j);
      _exit(2);
    }
    const ts::Dump* count = nullptr;
    for (auto* post : memory_dumps(*c.post))
      if (j + 0xa0 >= post->addr && j + 0xa4 <= post->addr + post->data.size()) count = post;
    if (!count) {
      std::fprintf(stderr, "frame %lu: no post dump holds job %#lx's pending count\n", (unsigned long)c.frame,
                   (unsigned long)j);
      _exit(2);
    }
    uint32_t recorded;
    std::memcpy(&recorded, count->data.data() + (j + 0xa0 - count->addr), 4);
    g_job_pending |= *(const uint32_t*)(j + 0xa0) != recorded + 1;
  }
  for (auto* post : memory_dumps(*c.post))
    g_before_jobs.emplace_back(mapped_dump(post->addr), mapped_dump(post->addr) + post->data.size());
}

// Heap pages of the snapshot and of the dumps, mapped once per call: snapshot bytes first (with --memory, memory.bin's
// for the pages the dumps cover in part and the snapshot lacks, which are then missing), the dumps over them.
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
        pages.erase(s.addr);
      }
    std::map<uint64_t, uint64_t> dumped;  // page -> bytes the dumps cover
    for (auto* d : dumps)
      for (uint64_t p = d->addr & ~0xfffull; p < d->addr + d->data.size(); p += 0x1000)
        dumped[p] += std::min(p + 0x1000, d->addr + d->data.size()) - std::max(p, d->addr);
    for (uint64_t p : pages)
      if (dumped[p] < 0x1000 && fill_from_memory(p, p)) g_missing_call.insert(p);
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

// --loop out: the vehicle's physics step on persistent memory, in recorded order: ProcessControl 0xdbbf90 (with its AI
// step), ProcessPhysics, the integrator job,
// probe prepare and consume, the collider integration of the vehicle's collider (0x1077ec0 modes 0 and 1 on a
// one-collider copy of the job the recorded veh_vel ran in, compared with the job's post dumps after it), the wheel
// contacts, the simulator's matrix copy 0x10767e0 and write-back SetMatrix 0xc435e0, and the post-simulation calls
// 0xe0ad80 / 0xdf1920. Memory is the snapshot and every heap dump, with the first ProcessPhysics call's graph as the
// start state. Before each call its pre dumps are compared word by word with memory (graph and stack dumps are not),
// then applied; a word that
// differs was written outside these functions between the calls: an input the engine's host must produce. With
// --lifted the translations run where there is one. out lists per word: hook label +offset, calls differing, calls
// compared, the first difference (frame, memory, recorded). Dumps on the calling thread's stack (within 64 KB of
// rsp) are not compared. --watch "hook label +off" prints, for every event whose dumps cover that word, memory
// before and after the call and the recorded pre and post values.
// --trace: the executed image RVAs to out, the indirect-call targets to out.icalls.
// --access out (original code only): every call's first accesses to the heap and .data (gta_access.h), roots the
// vehicle (the first ProcessPhysics rcx), its wheels [veh+0xc30], collider [veh+0x14c0], fragInst [veh+0x30], its
// archetype and bound, the driver [veh+0xca8] and the vehicle thread's TLS block; for engine/tools/ped_image.py
// --emit.
void writeTrace(const char* out, const std::set<uint64_t>& executed, const std::set<std::pair<uint64_t, uint64_t>>& icalls) {
  FILE* f = std::fopen(out, "w");
  for (uint64_t r : executed) std::fprintf(f, "%lx\n", (unsigned long)r);
  std::fclose(f);
  f = std::fopen((std::string(out) + ".icalls").c_str(), "w");
  for (auto [site, t] : icalls) {
    bool img = t >= g_exe.base && t < g_exe.base + g_exe.size;
    std::fprintf(f, "%lx %s%lx\n", (unsigned long)site, img ? "rva " : "", (unsigned long)(img ? t - g_exe.base : t));
  }
  std::fclose(f);
  std::printf("trace: %zu distinct instructions, %zu indirect-call targets -> %s\n", executed.size(), icalls.size(), out);
}

typedef MSABI int (*Compare)(const void*, const void*);
MSABI int keyThreeWay(const void* a, const void* b) {
  uint16_t x, y;
  std::memcpy(&x, (const uint8_t*)a + 8, 2), std::memcpy(&y, (const uint8_t*)b + 8, 2);
  return (x > y) - (x < y);
}

// --bindings: what the translations call instead of the exe: subHandlingType vs each sub-handling vtable's slot 2,
// and the lifted runtime's CRT functions vs ucrtbase (every float pattern in steps of 997; a 2048x2048 grid for two
// arguments; liftQsort on 12,040 random arrays per comparator).
int checkBindings() {
  ts::Checker types{"subHandlingType vs vtable slot 2"};
  for (uint64_t vt : {0x2643ff0, 0x263dfc0, 0x263dfe0, 0x263e020, 0x263e000, 0x263e060, 0x263e080, 0x263e0a0, 0x263e040,
                      0x263e0c0})
    for (int32_t flying : {1, 2}) {
      alignas(16) uint8_t obj[0x100] = {};
      uint64_t v = kPreferred + vt;
      std::memcpy(obj, &v, 8);
      std::memcpy(obj + 0xc8, &flying, 4);
      uint64_t fn;
      std::memcpy(&fn, (const void*)(g_exe.base + vt + 0x10), 8);
      int32_t want = ((MSABI int32_t (*)(void*))fn)(obj), got = tse::veh::subHandlingType((uint64_t)obj);
      char what[48];
      std::snprintf(what, sizeof what, "vtable %#lx flying %d", (unsigned long)vt, flying);
      types.eq_bytes({(const uint8_t*)&got, 4}, {(const uint8_t*)&want, (const uint8_t*)&want + 4}, what, 0);
    }
  ts::Checker crt{"lifted CRT vs ucrtbase"};
  auto f1 = [&](const char* name, float (*mine)(float)) {
    auto ref = (MSABI float (*)(float))g_ucrt.exports.at(name);
    uint64_t bad = 0;
    for (uint64_t u = 0; u < (1ull << 32); u += 997) {
      float x = std::bit_cast<float>((uint32_t)u), w = ref(x), g = mine(x);
      if (std::memcmp(&w, &g, 4) && bad++ < 4)
        std::printf("  %s(%08x): ucrtbase %08x, port %08x\n", name, (uint32_t)u, std::bit_cast<uint32_t>(w),
                    std::bit_cast<uint32_t>(g));
    }
    crt.eq_bytes({(const uint8_t*)&bad, 8}, std::vector<uint8_t>(8, 0), name, 0);
  };
  auto f2 = [&](const char* name, float (*mine)(float, float)) {
    auto ref = (MSABI float (*)(float, float))g_ucrt.exports.at(name);
    uint64_t bad = 0;
    for (uint64_t u = 0; u < (1ull << 32); u += 2097143)
      for (uint64_t v = 0; v < (1ull << 32); v += 2097169) {
        float a = std::bit_cast<float>((uint32_t)u), b = std::bit_cast<float>((uint32_t)v), w = ref(a, b), g = mine(a, b);
        if (std::memcmp(&w, &g, 4) && bad++ < 4)
          std::printf("  %s(%08x, %08x): ucrtbase %08x, port %08x\n", name, (uint32_t)u, (uint32_t)v,
                      std::bit_cast<uint32_t>(w), std::bit_cast<uint32_t>(g));
      }
    crt.eq_bytes({(const uint8_t*)&bad, 8}, std::vector<uint8_t>(8, 0), name, 0);
  };
  f1("sqrtf", crtSqrtf);
  f1("cosf", crtCosf);
  f1("sinf", crtSinf);
  f1("acosf", crtAcosf);
  f1("asinf", crtAsinf);
  f1("expf", crtExpf);
  f2("atan2f", crtAtan2f);
  f2("powf", crtPowf);
  // qsort: liftQsort vs ucrtbase on 16-byte elements (u16 key at +8, index at +0) with the game's 0x10a7db0, which
  // never returns 0, and with a three-way compare of the key (Wine's equal-element skip).
  auto ucrtQsort = (MSABI void (*)(void*, size_t, size_t, Compare))g_ucrt.exports.at("qsort");
  uint32_t seed = 1;
  auto next = [&] { return seed = seed * 1664525 + 1013904223; };
  for (Compare cmp : {(Compare)(g_exe.base + 0x10a7db0), &keyThreeWay}) {
    uint64_t bad = 0, cases = 0;
    for (uint32_t keys : {1u, 2u, 3u, 8u, 1000u})
      for (uint64_t n = 0; n <= 300; ++n)
        for (int rep = 0; rep < 8; ++rep, ++cases) {
          std::vector<uint8_t> want(n * 16), got;
          for (uint64_t i = 0; i < n; ++i) {
            uint16_t k = next() >> 16 & 0xffff;
            k %= keys;
            std::memcpy(&want[i * 16], &i, 8);
            std::memcpy(&want[i * 16 + 8], &k, 2);
          }
          got = want;
          ucrtQsort(want.data(), n, 16, cmp);
          liftQsort((uint64_t)got.data(), n, 16, [&](uint64_t a, uint64_t b) { return cmp((void*)a, (void*)b); });
          bad += want != got;
        }
    char what[64];
    std::snprintf(what, sizeof what, "qsort %s, %lu arrays", cmp == &keyThreeWay ? "three-way" : "0x10a7db0",
                  (unsigned long)cases);
    crt.eq_bytes({(const uint8_t*)&bad, 8}, std::vector<uint8_t>(8, 0), what, 0);
  }
  return types.report() | crt.report();
}

int runLoop(const ts::Recording& rec, const std::vector<SnapPage>& snap, uint64_t iat,
            const std::vector<uint8_t>& iat_bound, const char* out, bool lifted, const char* watch,
            const char* trace_out, const std::string& trace_hook, FILE* access_out) {
  auto idx = [&](const ts::CallRecord* r) { return (size_t)(r - rec.records.data()); };
  static const std::map<std::string, uint64_t> kHooks = {
      {"veh_control", 0xdbbf90}, {"veh_physics", 0xdb8a00}, {"veh_integrate", 0xf27cf0}, {"veh_probe_prep", 0xddd050}, {"veh_probe", 0xddd700},
      {"veh_contact", 0xea58a0}, {"veh_vel", 0x1077ec0},      {"veh_post", 0xe0ad80},        {"veh_post2", 0xdf1920},
      {"veh_lastmat", 0x10767e0}, {"veh_setmat", 0xc435e0}};
  std::vector<ts::Call> events, jobs = rec.calls("veh_coljob");
  for (auto& [h, rva_] : kHooks)
    for (auto& c : rec.hook_by_name(h) ? rec.calls(h) : std::vector<ts::Call>{})  // veh_lastmat, veh_setmat from veh-drive-13
      if (c.pre && c.post) events.push_back(c);
  std::sort(events.begin(), events.end(), [&](auto& a, auto& b) { return idx(a.pre) < idx(b.pre); });
  // the vehicle's graph (ProcessPhysics) is state, the start state only; other hooks' graphs (the contact's
  // collision bounds) are world inputs, applied like dumps
  auto is_graph = [](const ts::Call& c, const ts::Dump* d) {
    for (auto& dd : c.hook->dumps)
      if (dd.id == d->id) return dd.kind == 2 && c.hook->name == "veh_physics";
    return false;
  };
  auto any_graph = [](const ts::Call& c, const ts::Dump* d) {
    for (auto& dd : c.hook->dumps)
      if (dd.id == d->id) return dd.kind == 2;
    return false;
  };
  // events made inside another event on the same thread (0xdf1920 from ProcessPhysics) run as part of it
  std::map<size_t, std::string> nested_in;
  for (auto& c : events)
    for (auto& p : events)
      if (&p != &c && p.pre->tid == c.pre->tid && idx(p.pre) < idx(c.pre) && idx(c.post) < idx(p.post))
        nested_in[idx(c.pre)] = p.hook->name;
  // the enclosing collider job of each veh_vel call
  std::map<size_t, const ts::Call*> job_of;
  for (auto& c : events)
    if (c.hook->name == "veh_vel")
      for (auto& j : jobs)
        if (j.pre && j.post && j.pre->tid == c.pre->tid && idx(j.pre) < idx(c.pre) && idx(c.post) < idx(j.post))
          job_of[idx(c.pre)] = &j;
  // the first graph, then the call dumps over it
  std::vector<const ts::Dump*> heap, calls_heap;
  for (auto& c : events) {
    bool graph_here = false;
    for (auto* d : memory_dumps(*c.pre)) {
      if (in_live(d->addr)) continue;
      if (!is_graph(c, d)) calls_heap.push_back(d);
      else if (heap.empty() || graph_here) heap.push_back(d), graph_here = true;
    }
  }
  for (auto& [k, j] : job_of)
    for (auto* d : memory_dumps(*j->pre))
      if (!in_live(d->addr)) calls_heap.push_back(d);
  heap.insert(heap.end(), calls_heap.begin(), calls_heap.end());
  Memory m;
  m.map(snap, heap);
  auto dst = mapped_dump;
  auto apply = [&](const ts::Dump* d) {
    std::memcpy(dst(d->addr), d->data.data(), d->data.size());
    rebase(dst(d->addr), d->data.size(), d->addr);
  };
  struct Word {
    uint64_t differ = 0, compared = 0, frame = 0;
    uint32_t got = 0, want = 0;
  };
  std::map<std::string, Word> words;
  auto compare = [&](const ts::Call& c, const ts::Dump* d) {
    std::vector<uint8_t> want(d->data.begin(), d->data.end());
    rebase(want.data(), want.size(), d->addr);
    const uint8_t* got = dst(d->addr);
    std::string label = label_of(c, d->id);
    for (uint32_t o = 0; o + 4 <= want.size(); o += 4) {
      if ((uint64_t)got + o >= iat && (uint64_t)got + o < iat + iat_bound.size()) continue;  // bound to this process
      char k[96];
      std::snprintf(k, sizeof k, "%s %s +0x%x", c.hook->name.c_str(), label.c_str(), o);
      Word& w = words[k];
      w.compared++;
      if (std::memcmp(got + o, want.data() + o, 4) && w.differ++ == 0) {
        std::memcpy(&w.got, got + o, 4);
        std::memcpy(&w.want, want.data() + o, 4);
        w.frame = c.frame;
      }
    }
  };
  uint64_t watch_addr = 0;
  if (watch) {
    char wh[64], wl[64];
    unsigned long wo;
    if (std::sscanf(watch, "%63s %63s +%lx", wh, wl, &wo) != 3) {
      std::fprintf(stderr, "--watch: \"hook label +off\"\n");
      std::exit(2);
    }
    for (auto& c : events)
      for (auto* d : memory_dumps(*c.pre))
        if (!watch_addr && c.hook->name == wh && label_of(c, d->id) == wl) watch_addr = d->addr + wo;
    if (!watch_addr) {
      std::fprintf(stderr, "--watch: no dump %s of %s\n", wl, wh);
      std::exit(2);
    }
  }
  auto recorded_at = [&](const ts::CallRecord& r, uint32_t& v) {
    for (auto& d : r.dumps)
      if (d.ok && d.kind == 0 && watch_addr >= d.addr && watch_addr + 4 <= d.addr + d.data.size()) {
        std::memcpy(&v, d.data.data() + (watch_addr - d.addr), 4);
        return true;
      }
    return false;
  };
  uint64_t veh = 0;
  for (auto& c : events)
    if (!veh && c.hook->name == "veh_physics") veh = c.pre_regs().rcx;
  auto mapped = [&](uint64_t a) {
    for (auto& rs : {m.runs, g_extra})
      for (auto [lo, hi] : rs)
        if (a >= lo && a + 8 <= hi) return true;
    return false;
  };
  auto q = [&](uint64_t a) { return a && mapped(a) ? *(uint64_t*)a : 0; };
  // the recorded TLS block of the vehicle's thread (ProcessPhysics, vf +0x370/+0x378); worker-thread jobs have their
  // own
  uint32_t veh_tid = 0;
  for (auto& c : events)
    if (!veh_tid && c.hook->name == "veh_physics") veh_tid = c.pre->tid;
  auto roots = [&](uint32_t tid) {
    uint64_t wheels = q(veh + 0xc30), inst = q(veh + 0x30), arch = q(inst + 0x10);
    return std::vector<AccessRoot>{{"veh", veh, 0x2000},          {"w0", q(wheels), 0x300},
                                   {"w1", q(wheels + 8), 0x300},  {"w2", q(wheels + 0x10), 0x300},
                                   {"w3", q(wheels + 0x18), 0x300}, {"col", q(veh + 0x14c0), 0x400},
                                   {"inst", inst, 0x200},         {"arch", arch, 0x100},
                                   {"bound", q(arch + 0x20), 0x100}, {"ped", q(veh + 0xca8), 0x1a00},
                                   {"tls", tid == veh_tid && g_tls_slots[0] != (uint64_t)g_tls_block ? g_tls_slots[0] : 0,
                                    sizeof g_tls_block}};
  };
  size_t accessed = 0;
  alignas(16) static uint8_t job_copy[0x110];
  static uint32_t counter;
  static uint16_t index;
  static uint64_t array;
  static uint8_t out_flag;
  std::map<std::string, uint64_t> ran, stops, stop_frame;  // stop_frame: a stop's first frame
  const itimerval watchdog = {{0, 0}, {trace_out || access_out ? 120 : 0, trace_out || access_out ? 0 : 300000}},
                  off = {};
  std::set<uint64_t> executed;
  std::set<std::pair<uint64_t, uint64_t>> icalls;
  for (auto& c : events) {
    const std::string& h = c.hook->name;
    auto& r = c.pre_regs();
    const ts::Call* job = nullptr;
    if (auto it = nested_in.find(idx(c.pre)); it != nested_in.end()) {
      stops[h + " inside " + it->second]++;
      continue;
    }
    if (h == "veh_vel") {
      auto it = job_of.find(idx(c.pre));
      if (it == job_of.end()) {
        stops["veh_vel outside a recorded job"]++;
        continue;
      }
      job = it->second;
      for (auto* d : memory_dumps(*job->pre)) apply(d);
    }
    uint32_t watch_before = 0;
    if (watch_addr) std::memcpy(&watch_before, dst(watch_addr), 4);
    for (auto* d : memory_dumps(*c.pre)) {
      if (job) break;  // taken inside the job, which runs from its start
      bool on_stack = d->addr + 0x10000 > r.rsp && d->addr < r.rsp + 0x10000;
      if (!any_graph(c, d) && !on_stack) compare(c, d);
      if (!is_graph(c, d)) apply(d);
    }
    std::memcpy((void*)iat, iat_bound.data(), iat_bound.size());
    for (auto* d : memory_dumps(*c.pre))
      if (label_of(c, d->id) == "crt") std::memcpy(&wine_rand_seed(), d->data.data() + 0x1c, 4);
    point_tls(job ? *job : c);
    uint64_t rva = kHooks.at(h), rsp = call_stack(c);
    bool traced = trace_out && h == trace_hook;
    Args a = {r.rcx, r.rdx, r.r8, r.r9, {}, g_exe.va(rva), traced, 0, rsp};
    for (int i = 0; i < 4; i++) std::memcpy(a.xmm[i], r.xmm[i], 16);
    a.arg5 = call_arg5(c, a.rsp);
    if (h == "veh_vel") {
      counter = 0, index = 0, array = r.rcx, out_flag = 0;
      auto jb = job->pre_dump("job");
      std::memcpy(job_copy, jb.data(), sizeof job_copy);
      auto put = [](size_t o, uint64_t v, size_t n) { std::memcpy(job_copy + o, &v, n); };
      put(0x90, (uint64_t)&counter, 8), put(0x98, 1, 4), put(0xa0, (uint64_t)&index, 8);
      put(0xa8, (uint64_t)&array, 8), put(0xe0, (uint64_t)&out_flag, 8);
      a.rcx = (uint64_t)job_copy;
    }
    g_jobs.clear();
    g_port_jobs.clear();
    reset_arena();
    crtRandSeed = wine_rand_seed();
    bool port = lifted && kPorts.count(rva);
    bool logged = access_out && !port;
    if (logged) {
      std::vector<std::pair<uint64_t, uint64_t>> ranges = m.runs;
      ranges.insert(ranges.end(), g_extra.begin(), g_extra.end());
      ranges.push_back({g_writable[0].lo, g_writable[0].hi});  // .data; .tls, .xbld and .idata are not GTA state
      access_begin(ranges);
    }
    g_tracing = traced;
    g_in_call = true;
    g_port_running = port;
    volatile bool unreached = port && sigsetjmp(g_port_jmp, 1) != 0;
    volatile bool faulted = !unreached && sigsetjmp(g_call_jmp, 1) != 0;
    if (!unreached && !faulted) {
      g_steps.clear();
      g_icalls_call.clear();
      g_prev = 0;
      setitimer(ITIMER_REAL, &watchdog, nullptr);
      ts::Regs pr = r;
      pr.rcx = a.rcx;
      if (port) kPorts.at(rva)(rsp, pr, a.arg5);
      else invoke(&a);
    }
    setitimer(ITIMER_REAL, &off, nullptr);
    g_in_call = false;
    g_port_running = false;
    if (logged) {
      access_stop();
      access_write(access_out, accessed++, c, memory_dumps(*c.pre), roots(c.pre->tid));
    }
    if (port) wine_rand_seed() = crtRandSeed;
    if (traced && !faulted) {
      executed.insert(g_steps.begin(), g_steps.end());
      icalls.insert(g_icalls_call.begin(), g_icalls_call.end());
    }
    char k[128];
    if (unreached && g_port_bad_target)
      std::snprintf(k, sizeof k, "%s: translation call at %#lx to untranslated %#lx", h.c_str(),
                    (unsigned long)g_port_unreached, (unsigned long)*g_port_bad_target);
    else if (unreached) std::snprintf(k, sizeof k, "%s: translation reached %#lx", h.c_str(), (unsigned long)g_port_unreached);
    else if (faulted && g_unresolved) std::snprintf(k, sizeof k, "%s: call to unresolved import %s", h.c_str(), g_unresolved);
    else if (faulted)
      std::snprintf(k, sizeof k, "%s: fault at %#lx address %#lx", h.c_str(),
                    (unsigned long)(g_fault_rip >> 63 ? g_fault_rip : g_fault_rip - g_exe.base),
                    (unsigned long)g_fault_addr);
    if (unreached || faulted) stops[k]++, stop_frame.emplace(k, c.frame);
    else ran[h + (port ? " (translation)" : " (original)")]++;
    g_unresolved = nullptr;
    if (job && !unreached && !faulted)
      for (auto* d : memory_dumps(*job->post)) compare(*job, d);
    uint32_t v, after;
    char pre_s[16] = "-", post_s[16] = "-";
    if (watch_addr && recorded_at(*c.pre, v)) std::snprintf(pre_s, sizeof pre_s, "%08x", v);
    if (watch_addr && recorded_at(*c.post, v)) std::snprintf(post_s, sizeof post_s, "%08x", v);
    if (pre_s[0] != '-' || post_s[0] != '-') {
      std::memcpy(&after, dst(watch_addr), 4);
      std::printf("watch %-15s frame %lu tid %u: memory %08x -> %08x, recorded %s -> %s\n", h.c_str(),
                  (unsigned long)c.frame, (unsigned)c.pre->tid, watch_before, after, pre_s, post_s);
    }
  }
  for (auto& [h, n] : ran) std::printf("ran %s: %lu calls\n", h.c_str(), (unsigned long)n);
  for (auto& [h, n] : stops) {
    auto f = stop_frame.find(h);
    if (f == stop_frame.end()) std::printf("stopped %s: %lu calls\n", h.c_str(), (unsigned long)n);
    else std::printf("stopped %s: %lu calls, first frame %lu\n", h.c_str(), (unsigned long)n, (unsigned long)f->second);
  }
  std::vector<std::pair<std::string, Word>> diff;
  uint64_t compared = 0, differ = 0;
  for (auto& [k, w] : words) {
    compared += w.compared, differ += w.differ;
    if (w.differ) diff.push_back({k, w});
  }
  std::sort(diff.begin(), diff.end(), [](auto& a, auto& b) { return a.second.differ > b.second.differ; });
  FILE* f = std::fopen(out, "w");
  for (auto& [k, w] : diff)
    std::fprintf(f, "%s %lu/%lu frame %lu memory %08x recorded %08x\n", k.c_str(), (unsigned long)w.differ,
                 (unsigned long)w.compared, (unsigned long)w.frame, w.got, w.want);
  std::fclose(f);
  if (trace_out) writeTrace(trace_out, executed, icalls);
  if (access_out) std::fclose(access_out);
  std::printf("loop: %zu events, %lu word compares, %lu differ, %zu words differ at least once -> %s\n", events.size(),
              (unsigned long)compared, (unsigned long)differ, diff.size(), out);
  return 0;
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
  const char* memory_in = nullptr;
  std::string hook = "veh_physics";
  std::set<std::pair<std::string, uint32_t>> concurrent_words;
  uint64_t rva = 0xdb8a00;
  const char* trace_out = nullptr;
  const char* touched_out = nullptr;
  const char* loop_out = nullptr;
  const char* access_out = nullptr;
  const char* watch = nullptr;
  bool port = false, lifted = false, bindings = false, taskBoot = false, nestedControl = false;
  for (int i = 3; i < argc; i += 2) {
    if (i + 1 == argc && std::strcmp(argv[i], "--port") && std::strcmp(argv[i], "--lifted") &&
        std::strcmp(argv[i], "--bindings") && std::strcmp(argv[i], "--task-boot") &&
        std::strcmp(argv[i], "--nested-control-inputs")) {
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
    else if (!std::strcmp(argv[i], "--memory")) memory_in = argv[i + 1];
    else if (!std::strcmp(argv[i], "--trace")) trace_out = argv[i + 1];
    else if (!std::strcmp(argv[i], "--touched")) touched_out = argv[i + 1];
    else if (!std::strcmp(argv[i], "--loop")) loop_out = argv[i + 1];
    else if (!std::strcmp(argv[i], "--access")) access_out = argv[i + 1];
    else if (!std::strcmp(argv[i], "--watch")) watch = argv[i + 1];
    else if (!std::strcmp(argv[i], "--lifted")) {
      lifted = true;
      i--;
    } else if (!std::strcmp(argv[i], "--port")) {
      port = true;
      i--;
    } else if (!std::strcmp(argv[i], "--task-boot")) {
      taskBoot = port = true;
      i--;
    } else if (!std::strcmp(argv[i], "--nested-control-inputs")) {
      nestedControl = true;
      i--;
    } else if (!std::strcmp(argv[i], "--bindings")) {
      bindings = true;
      i--;
    } else {
      std::fprintf(stderr, "unknown option %s\n", argv[i]);
      return 2;
    }
  }
  if (nestedControl && (rva != 0x164fa10 || loop_out || bindings)) {
    std::fprintf(stderr, "--nested-control-inputs requires the native exit-decision boundary\n");
    return 2;
  }
  if (memory_in && (!missing_out || port || loop_out || touched_out)) {
    std::fprintf(stderr, "--memory goes with --missing only (it changes what the calls read)\n");
    return 2;
  }
  if (memory_in) g_memory.open(memory_in);
  auto rec = ts::Recording::load(argv[1]);
  load_images(argv[2]);
  g_live = rec.image_base;
  auto snap = load_snap(std::string(argv[1]) + "/snap.bin");
  patch_jump(kEnqueue, (const void*)&stub_enqueue);
  patch_jump(kExternalQuery, (const void*)&stub_zero);
  for (auto& h : kHostServices) patch_jump(h.rva, h.fn);
  VehicleFixture trafficFixture(arena_alloc,g_port_jobs);
  tse::traffic::TrafficServiceScope trafficScope(trafficFixture);
  std::optional<tse::veh::BootVehicleBindings> vehicleBindings;
  if (taskBoot) {
    if (loop_out || trace_out || touched_out || !tse::veh::hasVehicleTask(G(rva))) {
      std::fprintf(stderr, "--task-boot requires one supported native vehicle/task/control boundary\n");
      return 2;
    }
    vehicleBindings.emplace(trafficFixture);
  }
  auto [iat, iat_bound] = bound_iat(argv[2]);

  g_writable = writable_sections(argv[2]);
  auto& writable = g_writable;
  std::set<uint64_t> snap_data;  // .data pages the snapshot holds (mapped addresses)
  for (auto& w : writable)
    for (uint64_t p = w.lo & ~0xfffull; p < w.hi; p += 0x1000) fill_from_memory(p, p - g_exe.base + g_live);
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
  sa.sa_sigaction = on_fault;
  sa.sa_flags = SA_SIGINFO | SA_ONSTACK | SA_NODEFER;
  sigaction(SIGSEGV, &sa, nullptr);
  sigaction(SIGBUS, &sa, nullptr);
  sigaction(SIGFPE, &sa, nullptr);
  sigaction(SIGILL, &sa, nullptr);
  pe::on_unresolved = on_unresolved;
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
  if (bindings) return checkBindings();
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
  if (loop_out)
    return runLoop(rec, snap, iat, iat_bound, loop_out, lifted, watch, trace_out, hook,
                   access_out ? std::fopen(access_out, "w") : nullptr);
  std::map<uint64_t, uint64_t> port_unreached, port_faults;
  std::map<std::pair<uint64_t, uint64_t>, uint64_t> port_bad_targets;
  size_t calls_faulted = 0;
  uint64_t port_calls = 0;
  std::map<std::string, std::map<uint32_t, uint64_t>> bad_words, concurrent;
  std::map<uint64_t, uint64_t> missing_pages;
  std::set<uint64_t> missing_data;
  uint64_t calls_missing = 0, jobs = 0, calls_pending = 0, words_pending = 0, missingReturnPosts = 0;
  std::map<std::pair<uint64_t, uint64_t>, uint64_t> faults;  // (rip rva, address) -> calls
  std::map<std::string, uint64_t> unresolved;                 // unbound import -> calls
  auto calls = rec.calls(hook);
  uint64_t nestedCalls = 0, nestedBlocks = 0;
  size_t n = 0, seen = 0;
  for (auto& c : calls) {
    if (seen++ < skip) continue;
    if (n == max_calls) break;
    n++;
    for (auto& w : writable) std::memcpy((void*)w.lo, w.pristine.data(), w.hi - w.lo);
    auto heap = place_pre(c);
    const ts::Dump* controllerTls = nullptr;
    const auto controllerInputs = nestedControl ? nestedControlInputs(rec, c, controllerTls) : std::vector<const ts::Dump*>{};
    if (nestedControl) { ++nestedCalls; nestedBlocks += controllerInputs.size(); }
    placeNestedControl(controllerInputs, heap);
    std::memcpy((void*)iat, iat_bound.data(), iat_bound.size());
    Memory m;
    g_missing_call.clear();
    m.map(snap, heap);
    g_runs = &m.runs;
    g_touched_call.clear();
    g_jobs.clear();
    reset_arena();
    for (auto* d : memory_dumps(*c.pre))
      if (label_of(c, d->id) == "crt") std::memcpy(&wine_rand_seed(), d->data.data() + 0x1c, 4);
    uint32_t seed_before = wine_rand_seed();
    point_tls(c);
    if (controllerTls) {
      for (auto& slot : g_tls_slots) slot = controllerTls->addr;
      useTls(controllerTls->addr);
    }
    std::vector<uint8_t> tls_before(g_tls_block, g_tls_block + sizeof g_tls_block);
    g_data_call.clear();
    std::set<uint64_t> covered = g_touch ? std::set<uint64_t>{} : snap_data;
    for (auto* d : memory_dumps(*c.pre))
      if (in_live(d->addr) && g_memory.fd < 0)
        for (uint64_t p = d->addr & ~0xfffull; p < d->addr + d->data.size(); p += 0x1000)
          covered.insert(p - g_live + g_exe.base);
    for (auto* d : controllerInputs)
      if (in_live(d->addr) && g_memory.fd < 0)
        for (uint64_t p = d->addr & ~0xfffull; p < d->addr + d->data.size(); p += 0x1000)
          covered.insert(p - g_live + g_exe.base);
    for (auto& w : writable)
      for (uint64_t p = w.lo & ~0xfffull; p < w.hi; p += 0x1000)
        if (!covered.count(p)) mprotect((void*)p, 0x1000, PROT_NONE);
    auto r = c.pre_regs();
    // Native CControl channel/options can be in the image, unlike heap task/vehicle arguments.
    // Their pointer ABI slots must address the same mapped pre dumps; numeric phase/time stay unchanged.
    if (rva == 0x6d58b0 || rva == 0x6d6340) {
      if (in_live(r.rcx)) r.rcx = g_exe.base + (r.rcx - g_live);
      if (rva == 0x6d6340 && in_live(r.r9)) r.r9 = g_exe.base + (r.r9 - g_live);
    }
    g_in_call = true;
    bool faulted = sigsetjmp(g_call_jmp, 1) != 0;
    g_steps.clear();
    g_icalls_call.clear();
    g_prev = 0;
    uint64_t original_return=0;
    Args a = {r.rcx, r.rdx, r.r8, r.r9, {}, g_exe.va(rva), trace_out != nullptr, 0, call_stack(c)};
    for (int i = 0; i < 4; i++) std::memcpy(a.xmm[i], r.xmm[i], 16);
    a.arg5 = call_arg5(c, a.rsp);
    if (!faulted) {
      setitimer(ITIMER_REAL, &watchdog, nullptr);
      invoke(&a);
      original_return=g_call_result;
      prepare_jobs(c);
      for (uint64_t j : g_jobs) {
        Args job = {j, 0, 0, 0, {}, g_exe.va(0xf27cf0), 0, 0, a.rsp - kJobStack};
        invoke(&job);
      }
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
      if (g_unresolved) unresolved[g_unresolved]++;
      else faults[{g_fault_rip >> 63 ? g_fault_rip : g_fault_rip - g_exe.base, g_fault_addr}]++;
      g_unresolved = nullptr;
      for (auto [lo, hi] : g_extra) munmap((void*)lo, hi - lo);
      g_extra.clear();
      m.unmap();
      thread_setup();
      continue;
    }
    jobs += g_jobs.size();
    calls_pending += g_job_pending;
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
    if(kReturnMasks.count(rva)) {
      const bool hasReturn=std::any_of(c.post->dumps.begin(),c.post->dumps.end(),[](const ts::Dump& d) {
          return d.kind==1 && d.ok && d.data.size()>=sizeof(ts::Regs);
      });
      // Older integrator captures have memory posts only. Its RAX is still compared port/original below.
      if(rva==0xf27cf0 && !hasReturn)++missingReturnPosts;
      else {
        vs_rec.eq_u32(original_return & kReturnMasks.at(rva), c.post_regs().rax & kReturnMasks.at(rva), "return", c.frame);
        if(rva==0xf27cf0)vs_rec.eq_u32(original_return>>32,c.post_regs().rax>>32,"return high",c.frame);
      }
    }
    size_t post_i = 0;
    for (auto* post : memory_dumps(*c.post)) {
      size_t pi = post_i++;
      std::string label = label_of(c, post->id);
      std::vector<uint8_t> got(mapped_dump(post->addr), mapped_dump(post->addr) + post->data.size());
      if (label == "crt") std::memcpy(&got[0x1c], &wine_rand_seed(), 4);
      std::vector<uint8_t> want(post->data.begin(), post->data.end());
      rebase(want.data(), want.size(), post->addr);
      const ts::Dump* pre = nullptr;
      for (auto* d : memory_dumps(*c.pre))
        if (d->addr == post->addr && d->data.size() == want.size()) pre = d;
      std::vector<uint8_t> in = pre ? std::vector<uint8_t>(pre->data.begin(), pre->data.end()) : std::vector<uint8_t>(want.size());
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
      for (size_t o = 0; g_job_pending && o + 4 <= want.size(); o += 4)
        if (std::memcmp(&want[o], &got[o], 4) && !std::memcmp(&want[o], &g_before_jobs[pi][o], 4)) {
          words_pending++;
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
      auto restoredHeap = place_pre(c);
      placeNestedControl(controllerInputs, restoredHeap);
      std::memcpy((void*)iat, iat_bound.data(), iat_bound.size());
      m.map(snap, heap);
      for (auto [lo, hi] : faulted_in) {  // zeroed again, as the original found them
        mmap((void*)lo, hi - lo, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
        g_extra.push_back({lo, hi});
      }
      g_port_jobs.clear();
      g_port_result.reset();
      reset_arena();
      crtRandSeed = seed_before;
      std::memcpy(g_tls_block, tls_before.data(), tls_before.size());
      g_port_running = true;
      g_in_call = true;
      volatile bool unreached = sigsetjmp(g_port_jmp, 1) != 0;
      volatile bool port_faulted = !unreached && sigsetjmp(g_call_jmp, 1) != 0;
      if (!unreached && !port_faulted) {
        uint64_t rsp = call_stack(c);
        if (taskBoot) {
          tse::boot::CallbackRegisters registers;
          // Match the existing native oracle trampoline: argument registers/XMM0..3,
          // every nonargument register zero. Boot's bridge itself preserves the full supplied CPU.
          for (unsigned i=0;i<4;++i) std::memcpy(registers.xmm[i].data(), r.xmm[i], 16);
          registers.gpr[1]=r.rcx; registers.gpr[2]=r.rdx;
          registers.gpr[8]=r.r8; registers.gpr[9]=r.r9;
          // A portable unobserved branch must unwind boot's retained callback owner.
          // The legacy siglongjmp guard would leak that owner and abort provider teardown.
          g_port_boot_call = true;
          try { tse::boot::runCallback(rsp, G(rva), registers); }
          catch (const PortableBranchStop&) { unreached = true; }
          g_port_boot_call = false;
          if (!unreached && kReturnMasks.count(rva)) g_port_result = registers.gpr[0] & kReturnMasks.at(rva);
        } else kPorts.at(rva)(rsp, r, a.arg5);
        for (uint64_t j : g_port_jobs) tse::veh::integrateJob(rsp - kJobStack, j);
      }
      g_in_call = false;
      g_port_running = false;
      g_port_boot_call = false;
      if (taskBoot && port_faulted) {
        // A native signal cannot unwind the active C++ callback. Fail the isolated replay
        // process immediately rather than attempting to remove a still-retained provider.
        std::fprintf(stderr, "frame %lu: boot task replay faulted at %#lx; callback cannot unwind\n",
                     (unsigned long)c.frame, (unsigned long)g_fault_addr);
        std::fflush(nullptr);
        _exit(2);
      }
      port_calls++;
      if (unreached && g_port_bad_target) {
        if (port_bad_targets[{g_port_unreached, *g_port_bad_target}]++ == 0)
          std::printf("    first untranslated target %#lx at %#lx: frame %lu\n",
                      (unsigned long)*g_port_bad_target, (unsigned long)g_port_unreached, (unsigned long)c.frame);
      } else if (unreached) {
        if (port_unreached[g_port_unreached]++ == 0)
          std::printf("    first untranslated instruction %#lx: frame %lu\n",
                      (unsigned long)g_port_unreached, (unsigned long)c.frame);
      }
      if (port_faulted) port_faults[g_fault_addr]++;
      g_unresolved = nullptr;
      bool same = !unreached && !port_faulted;
      uint64_t entry_rsp = a.rsp;
      for (auto& [lo, bytes] : after) {
        if (!same || !std::memcmp((const void*)lo, bytes.data(), bytes.size())) continue;
        for (size_t o = 0; o < bytes.size(); o++) {
          // the return address and the stack below it, down to the exe's SizeOfStackReserve (0x100000)
          bool dead = lo + o < entry_rsp + 8 && lo + o >= entry_rsp - 0x100000;
          if (dead || ((const uint8_t*)lo)[o] == bytes[o]) continue;
          std::printf("    frame %lu translation differs at %#lx (%#zx into %#lx, entry rsp %#lx)\n", (unsigned long)c.frame,
                      (unsigned long)(lo + o), o, (unsigned long)lo, (unsigned long)entry_rsp);
          std::printf("      byte port %02x original %02x\n", ((const uint8_t*)lo)[o], bytes[o]);
          same = false;
          break;
        }
      }
      if(kReturnMasks.count(rva))
        vs_port.eq_u32(g_port_result.has_value() && *g_port_result == (original_return & kReturnMasks.at(rva)), 1, "return", c.frame);
      vs_port.eq_u32(same, 1, "memory", c.frame);
      if (!unreached && !port_faulted) {
        vs_port.eq_u32(g_port_jobs == g_jobs, 1, "jobs", c.frame);
        vs_port.eq_u32(crtRandSeed, wine_rand_seed(), "rand seed", c.frame);
      }
    }
    for (auto [lo, hi] : g_extra) munmap((void*)lo, hi - lo);
    g_extra.clear();
    m.unmap();
  }
  if (port) {
    std::printf("translation ran on %lu calls\n", (unsigned long)port_calls);
    for (auto [rva_, k] : port_unreached)
      std::printf("  translation reached untranslated %#lx in %lu calls\n", (unsigned long)rva_, (unsigned long)k);
    for (auto [st, k] : port_bad_targets)
      std::printf("  translation called untranslated %#lx at %#lx in %lu calls\n", (unsigned long)st.second,
                  (unsigned long)st.first, (unsigned long)k);
    for (auto [addr, k] : port_faults)
      std::printf("  translation faulted at address %#lx in %lu calls\n", (unsigned long)addr, (unsigned long)k);
  }
  if (nestedControl)
    std::printf("nested controller inputs: %lu parent calls, %lu read-only pre blocks\n",
                (unsigned long)nestedCalls, (unsigned long)nestedBlocks);
  std::printf("%zu calls, %lu integrator jobs submitted (still pending in the recording in %lu calls, %lu words at their "
              "value before the job), %lu calls touched %zu unrecorded heap pages, %zu .data pages not covered, %zu "
              "snapshot pages\n",
              n, (unsigned long)jobs, (unsigned long)calls_pending, (unsigned long)words_pending, (unsigned long)calls_missing, missing_pages.size(),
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
  if (trace_out) writeTrace(trace_out, executed, icalls);
  for (auto& [key, k] : faults)
    if (key.first >> 63)
      std::printf("  call to %#lx (live address) from about rva %#lx in %lu calls\n", (unsigned long)key.second,
                  (unsigned long)((key.first & ~(1ull << 63)) - g_exe.base), (unsigned long)k);
    else
      std::printf("  fault at rva %#lx address %#lx in %lu calls\n", (unsigned long)key.first,
                  (unsigned long)key.second, (unsigned long)k);
  for (auto& [import, k] : unresolved)
    std::printf("  call to unresolved import %s in %lu calls\n", import.c_str(), (unsigned long)k);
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
  if(missingReturnPosts)std::printf("integrator RAX recording coverage: %llu successful native calls lack post registers; port/original RAX checks retained\n",(unsigned long long)missingReturnPosts);
  int bad = vs_rec.report();
  if (port) bad |= vs_port.report();
  return bad;
}
