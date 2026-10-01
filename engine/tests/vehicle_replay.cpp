// Replays recorded calls of GTA's vehicle integrator job 0xf27cf0 (gta-re/hook/specs/vehicle.spec) twice: on the
// original code in the mapped GTA5_Enhanced dump, then on the engine's translation (tse::veh::integrateJob). Every
// pre dump is mapped back at its recorded address (bytes no dump covers are 0xcd) and pointers into the live image
// are rebased to the dump's preferred base; image globals go into the mapped image for the original and into the
// engine's tse::veh::gd* arrays for the port. Each pass's writes are compared with the post dumps. Before that, the
// engine's sub-handling type table is checked against the vtables' own getters and the vendored CRT functions
// against Wine's ucrtbase.
//   tse_vehicle_replay <recording dir> <GTA5_Enhanced.dump.exe>
#include <bit>
#include <csignal>
#include <ucontext.h>

#include "gta_dump.h"
#include "msm2/math.h"
#include "tse/vehicle.h"

// Probe mode (TSE_PROBE_CALL=<call index>, with f27cf0.inc lifted with --probe FUNC_RVA): the port records its
// register file before every instruction of the probed function, then the original runs single-stepped and records
// the same instructions; the first state where an xmm register differs follows the instruction that diverged.
struct ProbeState {
  uint64_t rip, g[16];
  uint8_t x[16][16];
};
std::vector<ProbeState> g_probe_orig, g_probe_port;
std::vector<bool> g_probe_rips(1 << 26);
extern "C" void liftProbe(uint64_t rip, const uint64_t* g, const uint8_t* x) {
  ProbeState s{rip};
  std::memcpy(s.g, g, sizeof s.g);
  std::memcpy(s.x, x, sizeof s.x);
  g_probe_port.push_back(s);
  g_probe_rips[rip] = true;
}
namespace {
// The original runs on this stack (its contents do not reach the outputs: checked with 0x00 and 0xff fills).
alignas(64) uint8_t g_stack[0x40000];
const int kGregOf[16] = {REG_RAX, REG_RCX, REG_RDX, REG_RBX, REG_RSP, REG_RBP, REG_RSI, REG_RDI,
                         REG_R8,  REG_R9,  REG_R10, REG_R11, REG_R12, REG_R13, REG_R14, REG_R15};

using namespace gd;

// Unrecorded heap pages are mapped zeroed (and counted) so both passes see the same bytes; other faults stop.
std::vector<std::pair<uint64_t, uint64_t>> g_extra;
uint64_t g_missing = 0;
void on_segv(int, siginfo_t* si, void* ctx) {
  uint64_t rip = ((ucontext_t*)ctx)->uc_mcontext.gregs[REG_RIP];
  uint64_t a = (uint64_t)si->si_addr, page = a & ~0xfffull;
  if (si->si_code == SEGV_MAPERR && a >= 0x10000 && a < 0x800000000000ull && g_extra.size() < 4096 &&
      mmap((void*)page, 0x1000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0) ==
          (void*)page) {
    g_extra.push_back({page, page + 0x1000});
    g_missing++;
    return;
  }
  char buf[160];
  int n = std::snprintf(buf, sizeof buf, "SIGSEGV at %p, rip %#lx (rva %#lx)\n", si->si_addr, (unsigned long)rip,
                        (unsigned long)(rip - g_exe.base));
  (void)!write(2, buf, n);
  _exit(2);
}
void on_trap(int, siginfo_t*, void* ctx) {
  auto* uc = (ucontext_t*)ctx;
  uint64_t r = uc->uc_mcontext.gregs[REG_RIP] - g_exe.base;
  if (r >= g_probe_rips.size() || !g_probe_rips[r]) return;
  ProbeState s{r};
  for (int i = 0; i < 16; i++) s.g[i] = uc->uc_mcontext.gregs[kGregOf[i]];
  std::memcpy(s.x, uc->uc_mcontext.fpregs->_xmm, sizeof s.x);
  g_probe_orig.push_back(s);
}
__attribute__((noinline)) void call_traced(uint64_t fn, uint64_t rcx) {
  asm volatile(
      "mov %%rsp, %%r12\n"
      "mov %[top], %%rsp\n"
      "sub $0x40, %%rsp\n"
      "pushfq\n"
      "orq $0x100, (%%rsp)\n"
      "popfq\n"
      "call *%[fn]\n"
      "pushfq\n"
      "andq $-0x101, (%%rsp)\n"
      "popfq\n"
      "mov %%r12, %%rsp\n"
      : "+c"(rcx)
      : [fn] "r"(fn), [top] "r"(g_stack + sizeof g_stack)
      : "rax", "rdx", "rsi", "rdi", "r8", "r9", "r10", "r11", "r12", "xmm0", "xmm1", "xmm2", "xmm3", "xmm4", "xmm5",
        "memory", "cc");
}
void probe_compare() {
  std::printf("probe: original %zu states, port %zu states\n", g_probe_orig.size(), g_probe_port.size());
  size_t n = std::min(g_probe_orig.size(), g_probe_port.size());
  // After a CRT call (call [rip+slot]) the original's xmm1..5 and xmm0 lanes 1..3 hold the CRT's scratch values;
  // they are left out of the comparison until the port writes them.
  uint32_t undefined = 0;
  for (size_t i = 0; i < n; i++) {
    auto &o = g_probe_orig[i], &p = g_probe_port[i];
    const uint8_t* prev = i ? (const uint8_t*)g_exe.va(g_probe_orig[i - 1].rip) : nullptr;
    if (prev && prev[0] == 0xff && prev[1] == 0x15) undefined = 0x3f;
    else if (i)
      for (int r = 0; r < 6; r++)
        if (std::memcmp(p.x[r], g_probe_port[i - 1].x[r], 16)) undefined &= ~(1u << r);
    bool bad = o.rip != p.rip;
    for (int r = 0; r < 16 && !bad; r++)
      bad = std::memcmp(o.x[r], p.x[r], undefined >> r & 1 ? (r ? 0 : 4) : 16) != 0;
    if (!bad) continue;
    std::printf("probe: first difference at state %zu, original rip %#lx port rip %#lx (previous %#lx)\n", i,
                (unsigned long)o.rip, (unsigned long)p.rip, i ? (unsigned long)g_probe_orig[i - 1].rip : 0ul);
    for (int r = 0; r < 16; r++)
      if (std::memcmp(o.x[r], p.x[r], 16)) {
        uint32_t a[4], b[4];
        std::memcpy(a, o.x[r], 16);
        std::memcpy(b, p.x[r], 16);
        std::printf("  xmm%d original %08x %08x %08x %08x port %08x %08x %08x %08x\n", r, a[0], a[1], a[2], a[3], b[0],
                    b[1], b[2], b[3]);
      }
    for (int r = 0; r < 16; r++)
      if (o.g[r] != p.g[r])
        std::printf("  g%d original %#lx port %#lx\n", r, (unsigned long)o.g[r], (unsigned long)p.g[r]);
    return;
  }
  std::printf("probe: no difference in %zu states\n", n);
}
void unmap_extra() {
  for (auto [lo, hi] : g_extra) munmap((void*)lo, hi - lo);
  g_extra.clear();
}

// Calls the ms_abi job(rcx) with rsp at the top of g_stack, so the stack contents the original sees are controlled.
__attribute__((noinline)) uint64_t call_on_stack(uint64_t fn, uint64_t rcx) {
  uint64_t ret;
  asm volatile(
      "mov %%rsp, %%r12\n"
      "mov %[top], %%rsp\n"
      "sub $0x40, %%rsp\n"
      "call *%[fn]\n"
      "mov %%r12, %%rsp\n"
      : "=a"(ret), "+c"(rcx)
      : [fn] "r"(fn), [top] "r"(g_stack + sizeof g_stack)
      : "rdx", "rsi", "rdi", "r8", "r9", "r10", "r11", "r12", "xmm0", "xmm1", "xmm2", "xmm3", "xmm4", "xmm5", "memory",
        "cc");
  return ret;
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
  f1("cosf", msm2::crt_cosf);
  f1("sinf", msm2::crt_sinf);
  auto f2 = [&](const char* name, float (*mine)(float, float)) {
    auto ref = (MSABI float (*)(float, float))g_ucrt.exports.at(name);
    uint64_t bad = 0;
    for (uint64_t u = 0; u < (1ull << 32); u += 2097143)
      for (uint64_t v = 0; v < (1ull << 32); v += 2097169) {
        uint32_t ba = (uint32_t)u, bb = (uint32_t)v;
        float a, b;
        std::memcpy(&a, &ba, 4);
        std::memcpy(&b, &bb, 4);
        float w = ref(a, b), g = mine(a, b);
        if (std::memcmp(&w, &g, 4) != 0 && bad++ < 4)
          std::printf("  %s(%08x, %08x): ucrtbase %08x, port %08x\n", name, ba, bb, std::bit_cast<uint32_t>(w),
                      std::bit_cast<uint32_t>(g));
      }
    std::printf("  %s: %lu mismatches\n", name, (unsigned long)bad);
    chk.eq_bytes({(const uint8_t*)&bad, 8}, std::vector<uint8_t>(8, 0), name, 0);
  };
  f2("atan2f", msm2::crt_atan2f);
  f2("powf", msm2::crt_powf);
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

  ts::Checker vs_self{"veh_integrate original vs original"}, vs_orig{"veh_integrate port vs original"}, vs_rec{"veh_integrate original vs recording"};
  std::map<std::string, uint64_t> bad_rec;
  std::map<std::string, std::map<uint32_t, uint64_t>> bad_words, port_words, concurrent;  // label -> offset -> calls
  auto calls = rec.calls("veh_integrate");
  // The call's 'crt' dump (recorder term crt: the game thread's ucrtbase thread data) seeds rand: Wine ucrtbase's
  // seed (+0x1c of the thread data the original's TlsGetValue gets, g_thread_data) and the port's gRandSeed. Its post
  // dump is compared with the seed the run left.
  uint32_t* wine_seed = (uint32_t*)(g_thread_data + 0x1c);
  auto seed = [&](const ts::Call& c) {
    for (auto* d : memory_dumps(*c.pre))
      if (label_of(c, d->id) == "crt") {
        std::memcpy(wine_seed, d->data.data() + 0x1c, 4);
        tse::veh::gRandSeed = *wine_seed;
      }
  };
  auto outputs = [&](const ts::Call& c, uint32_t seed_after) {
    std::vector<std::vector<uint8_t>> v;
    for (auto* d : memory_dumps(*c.post)) {
      v.emplace_back((const uint8_t*)d->addr, (const uint8_t*)d->addr + d->data.size());
      if (label_of(c, d->id) == "crt") std::memcpy(&v.back()[0x1c], &seed_after, 4);
    }
    return v;
  };
  long probe_call = getenv("TSE_PROBE_CALL") ? atol(getenv("TSE_PROBE_CALL")) : -1;
  struct sigaction ta = {};
  ta.sa_sigaction = on_trap;
  ta.sa_flags = SA_SIGINFO;
  sigaction(SIGTRAP, &ta, nullptr);
  long first_bad = -1;
  uint64_t calls_missing = 0, h_orig = 0xcbf29ce484222325ull, h_port = h_orig;
  for (size_t ci = 0; ci < calls.size(); ci++) {
    auto& c = calls[ci];
    if (probe_call >= 0 && ci != (size_t)probe_call) continue;
    if (probe_call >= 0) {
      Heap h;
      h.map(place_pre(c));
      load_port_globals();
      tse::veh::integrateJob(c.pre_regs().rcx);
      unmap_extra();
      h.unmap();
      h.map(place_pre(c));
      call_traced(g_exe.va(0xf27cf0), c.pre_regs().rcx);
      unmap_extra();
      h.unmap();
      probe_compare();
      g_probe_port.clear();
      g_probe_orig.clear();
    }
    auto heap = place_pre(c);
    load_port_globals();
    Heap h;
    h.map(heap);
    uint64_t m0 = g_missing;
    std::memset(g_stack, 0, sizeof g_stack);
    seed(c);
    call_on_stack(g_exe.va(0xf27cf0), c.pre_regs().rcx);
    calls_missing += g_missing != m0;
    auto want = outputs(c, *wine_seed);
    unmap_extra();
    h.unmap();
    h.map(heap);
    place_pre(c);
    std::memset(g_stack, 0xff, sizeof g_stack);
    seed(c);
    if (probe_call >= 0)
      call_traced(g_exe.va(0xf27cf0), c.pre_regs().rcx);
    else
      call_on_stack(g_exe.va(0xf27cf0), c.pre_regs().rcx);
    auto again = outputs(c, *wine_seed);
    unmap_extra();
    h.unmap();
    for (size_t i = 0; i < want.size(); i++)
      vs_self.eq_bytes({again[i].data(), again[i].size()}, want[i], label_of(c, memory_dumps(*c.post)[i]->id).c_str(), c.frame);
    h.map(heap);
    seed(c);
    tse::veh::integrateJob(c.pre_regs().rcx);
    auto got = outputs(c, tse::veh::gRandSeed);
    unmap_extra();
    h.unmap();
    auto posts = memory_dumps(*c.post);
    for (size_t i = 0; i < want.size(); i++)
      for (size_t o = 0; o < want[i].size(); o++) {
        h_orig = (h_orig ^ want[i][o]) * 0x100000001b3ull;
        h_port = (h_port ^ got[i][o]) * 0x100000001b3ull;
      }
    for (size_t i = 0; i < posts.size(); i++) {
      std::string label = label_of(c, posts[i]->id);
      if (!vs_orig.eq_bytes({got[i].data(), got[i].size()}, want[i], label.c_str(), c.frame) && first_bad < 0)
        first_bad = (long)ci;
      if (got[i] != want[i])
        for (size_t o = 0; o + 4 <= want[i].size(); o += 4)
          if (std::memcmp(&got[i][o], &want[i][o], 4)) {
            if (port_words[label][(uint32_t)o]++ < 3) {
              float g, w;
              std::memcpy(&g, &got[i][o], 4);
              std::memcpy(&w, &want[i][o], 4);
              std::printf("    frame %u %s +%#zx original %.9g (%08x) port %.9g (%08x)\n", c.frame, label.c_str(), o, w,
                          *(uint32_t*)&want[i][o], g, *(uint32_t*)&got[i][o]);
            }
          }
      // Other threads run during the call (suspension probes, the simulator): a word the call left at its input
      // value while the recording changed it, or that the recording left at its input while the call wrote it, was
      // written by another thread between the pre and post dumps. Those words are counted, not compared.
      std::vector<uint8_t> r(posts[i]->data.begin(), posts[i]->data.end());
      rebase(r.data(), r.size(), posts[i]->addr);
      const ts::Dump* pre = nullptr;
      for (auto* d : memory_dumps(*c.pre))
        if (d->addr == posts[i]->addr && d->data.size() == r.size()) pre = d;
      std::vector<uint8_t> in = pre ? std::vector<uint8_t>(pre->data.begin(), pre->data.end()) : std::vector<uint8_t>(r.size());
      rebase(in.data(), in.size(), posts[i]->addr);
      for (size_t o = 0; pre && o + 4 <= r.size(); o += 4) {
        bool call_wrote = std::memcmp(&want[i][o], &in[o], 4) != 0, rec_changed = std::memcmp(&r[o], &in[o], 4) != 0;
        if (std::memcmp(&r[o], &want[i][o], 4) == 0 || call_wrote == rec_changed) continue;
        concurrent[label][(uint32_t)o]++;
        std::memcpy(&r[o], &want[i][o], 4);
      }
      if (!vs_rec.eq_bytes({want[i].data(), want[i].size()}, r, label.c_str(), c.frame)) {
        bad_rec[label]++;
        for (size_t o = 0; o + 4 <= r.size(); o += 4)
          if (std::memcmp(&r[o], &want[i][o], 4) && bad_words[label][(uint32_t)o]++ < 2)
            std::printf("    frame %u %s +%#zx: recorded input %08x, recorded output %08x, replay %08x\n", c.frame,
                        label.c_str(), o, *(uint32_t*)&in[o], *(uint32_t*)&r[o], *(uint32_t*)&want[i][o]);
      }
    }
  }
  std::printf("%zu calls, %lu touched unrecorded pages, output hash original %016lx port %016lx\n", calls.size(),
              (unsigned long)calls_missing, (unsigned long)h_orig, (unsigned long)h_port);
  std::printf("first call where port and original differ: %ld\n", first_bad);
  for (auto& [l, n] : bad_rec) {
    std::printf("  original vs recording %s: %lu calls differ; words:", l.c_str(), (unsigned long)n);
    for (auto& [o, k] : bad_words[l]) std::printf(" +%#x:%lu", o, (unsigned long)k);
    std::printf("\n");
  }
  for (auto& [l, ws] : concurrent) {
    std::printf("  written by another thread during the call, %s words:", l.c_str());
    for (auto& [o, k] : ws) std::printf(" +%#x:%lu", o, (unsigned long)k);
    std::printf("\n");
  }
  for (auto& [l, ws] : port_words) {
    std::printf("  port vs original %s words:", l.c_str());
    for (auto& [o, k] : ws) std::printf(" +%#x:%lu", o, (unsigned long)k);
    std::printf("\n");
  }
  return fail | vs_self.report() | vs_orig.report() | vs_rec.report();
}
