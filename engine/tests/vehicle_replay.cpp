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

namespace {

using namespace gd;

void on_segv(int, siginfo_t* si, void* ctx) {
  uint64_t rip = ((ucontext_t*)ctx)->uc_mcontext.gregs[REG_RIP];
  char buf[160];
  int n = std::snprintf(buf, sizeof buf, "SIGSEGV at %p, rip %#lx (rva %#lx)\n", si->si_addr, (unsigned long)rip,
                        (unsigned long)(rip - g_exe.base));
  (void)!write(2, buf, n);
  _exit(2);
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
    auto heap = place_pre(c);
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
