// The vehicle physics step on an engine-built vehicle: the player's GTA5_Enhanced.exe mapped by tse::mapGtaImage, the
// vehicle's object graph loaded from a ped_image.py capture (tse::GtaCapture, from tse_vehphys_replay --loop
// --access), and the vehicle translations (tse::veh) run in recorded order on that memory with the rules of
// tse_vehphys_replay --loop (capture_loop.h): ProcessPhysics, the integrator job, probe prepare and consume, the
// collider job on a one-collider copy of the recorded job, the wheel contacts, the simulator's last matrix and the
// post-simulation vf +0x370 / +0x378. Calls nested in another event run as part of it. Each call runs on a stack
// of its own holding the call's recorded stack ('stk'); argument pointers into the recorded stack point into it,
// other pointers through the capture. The TLS slots point at the call's recorded TLS block, else the capture's.
//
//   tse_vehicle_host_replay <capture> <GTA dir> <out> <recording dir>
// <out> gets the differing words as --loop writes them.
#include <sys/mman.h>
#include <ucontext.h>

#include <algorithm>
#include <csetjmp>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "capture_loop.h"
#include "tse/simd.h"
#include "../src/core/lifted/runtime.h"
#include "../src/core/lifted/teb.h"
#include "tse/vehicle.h"
#include "vehicle_fixture.h"

namespace {

sigjmp_buf g_jmp;
uint64_t g_fault_rip = 0, g_fault_addr = 0, g_lift_site = 0, g_lift_target = 0;
extern "C" char __executable_start;

void on_segv(int, siginfo_t* si, void* ctx) {
  uint64_t a = (uint64_t)si->si_addr;
  if (si->si_code == SEGV_ACCERR && cl::capture_image_write(a)) return;
  g_fault_rip = ((ucontext_t*)ctx)->uc_mcontext.gregs[REG_RIP] - (uint64_t)&__executable_start;
  g_fault_addr = a;
  siglongjmp(g_jmp, 1);
}

}  // namespace

uint64_t G(uint64_t rva) { return tse::gtaAddr(rva); }
uint64_t liftCode(uint64_t p) { return p - tse::kGtaImageBase; }
uint32_t liftTimeGetTime() { return 0; }
[[noreturn]] void liftBadTarget(uint64_t site, uint64_t target) {
  g_lift_site = site, g_lift_target = target;
  siglongjmp(g_jmp, 3);
}
[[noreturn]] void liftUnreached(uint64_t rva) {
  g_lift_site = rva;
  siglongjmp(g_jmp, 2);
}

int main(int argc, char** argv) {
  if (argc != 5) {
    std::fprintf(stderr, "usage: %s <capture> <GTA dir> <out> <recording dir>\n", argv[0]);
    return 2;
  }
  setvbuf(stdout, nullptr, _IOLBF, 0);
  simd::setcsr(tse::kGtaMxcsr);
  std::vector<uint64_t> submitted;
  VehicleFixture fixture([](uint64_t)->uint64_t {liftBadTarget(0,G(0x1392b0));},submitted);
  tse::traffic::TrafficServiceScope services(fixture);
  cl::g_image = tse::mapGtaImage(argv[2]);
  tse::GtaCapture cap(argv[1]);
  mprotect((void*)cl::g_image.lo, cl::g_image.hi - cl::g_image.lo, PROT_READ);
  struct sigaction sa{};
  sa.sa_sigaction = on_segv;
  sa.sa_flags = SA_SIGINFO | SA_NODEFER;
  sigaction(SIGSEGV, &sa, nullptr);
  sigaction(SIGBUS, &sa, nullptr);

  auto rec = ts::Recording::load(argv[4]);
  auto idx = [&](const ts::CallRecord* r) { return (size_t)(r - rec.records.data()); };
  static const std::set<std::string> kHooks = {"veh_physics", "veh_integrate", "veh_probe_prep", "veh_probe",
                                               "veh_contact", "veh_vel",       "veh_post",       "veh_post2",
                                               "veh_lastmat", "veh_setmat"};
  std::vector<ts::Call> events, jobs = rec.calls("veh_coljob");
  for (auto& h : kHooks)
    for (auto& c : rec.calls(h))
      if (c.pre && c.post) events.push_back(c);
  std::sort(events.begin(), events.end(), [&](auto& a, auto& b) { return idx(a.pre) < idx(b.pre); });
  std::map<size_t, std::string> nested_in;
  for (auto& c : events)
    for (auto& p : events)
      if (&p != &c && p.pre->tid == c.pre->tid && idx(p.pre) < idx(c.pre) && idx(c.post) < idx(p.post))
        nested_in[idx(c.pre)] = p.hook->name;
  std::map<size_t, const ts::Call*> job_of;
  for (auto& c : events)
    if (c.hook->name == "veh_vel")
      for (auto& j : jobs)
        if (j.pre && j.post && j.pre->tid == c.pre->tid && idx(j.pre) < idx(c.pre) && idx(c.post) < idx(j.post))
          job_of[idx(c.pre)] = &j;
  // dumps the loop applies: the vehicle's graph is the capture (start state only), other graphs are world inputs
  auto is_vehicle_graph = [](const ts::Call& c, const ts::Dump* d) {
    for (auto& dd : c.hook->dumps)
      if (dd.id == d->id) return dd.kind == 2 && c.hook->name == "veh_physics";
    return false;
  };
  auto is_graph = [](const ts::Call& c, const ts::Dump* d) {
    for (auto& dd : c.hook->dumps)
      if (dd.id == d->id) return dd.kind == 2;
    return false;
  };
  std::vector<const ts::Call*> applied;
  for (auto& c : events) applied.push_back(&c);
  for (auto& [k, j] : job_of) applied.push_back(j);
  cl::CaptureLoop loop(cap, applied);

  alignas(16) static uint8_t stack[0x20000];
  alignas(16) static uint8_t job_copy[0x110];
  static uint32_t counter;
  static uint16_t index;
  static uint64_t array;
  static uint8_t out_flag;
  std::map<std::string, uint64_t> ran, stops;
  for (auto& c : events) {
    const std::string& h = c.hook->name;
    if (auto it = nested_in.find(idx(c.pre)); it != nested_in.end()) {
      stops[h + " inside " + it->second]++;
      continue;
    }
    const ts::Call* job = nullptr;
    if (h == "veh_vel") {
      auto it = job_of.find(idx(c.pre));
      if (it == job_of.end()) {
        stops["veh_vel outside a recorded job"]++;
        continue;
      }
      job = it->second;
    }
    loop.reset();
    const ts::Regs& r = c.pre_regs();
    const ts::Dump* stk = nullptr;
    const ts::Dump* tls = nullptr;
    for (auto* d : cl::memory_dumps(*(job ? job->pre : c.pre))) {
      std::string l = cl::label_of(job ? *job : c, d->id);
      if (l == "stk") stk = d;
      if (l == "tls") tls = d;
    }
    if (job)
      for (auto* d : cl::memory_dumps(*job->pre)) loop.apply(d);
    else
      for (auto* d : cl::memory_dumps(*c.pre)) {
        std::string l = cl::label_of(c, d->id);
        if (d == stk) continue;
        if (!is_graph(c, d)) loop.compare(c, d);
        if (!is_vehicle_graph(c, d)) loop.apply(d);
        if (l == "crt") std::memcpy(&crtRandSeed, d->data.data() + 0x1c, 4);
      }
    // the call's stack: the recorded bytes below and just above the recorded rsp, the entry rsp 0x8000 below the top
    std::memset(stack, 0, sizeof stack);
    uint64_t rsp = (uint64_t)stack + sizeof stack - 0x8000 + 8;
    auto arg = [&](uint64_t v) {
      if (stk && v >= stk->addr && v < stk->addr + stk->data.size()) return rsp + (v - r.rsp);
      uint64_t m = cap.map(v);
      return m ? m : v;
    };
    if (stk) std::memcpy((void*)(rsp - (r.rsp - stk->addr)), stk->data.data(), stk->data.size());
    uint64_t tls_block = tls && cap.map(tls->addr) ? cap.map(tls->addr) : cap.root("tls");
    useTls(tls_block);
    float x1;
    std::memcpy(&x1, r.xmm[1], 4);
    int code = sigsetjmp(g_jmp, 1);
    if (code == 0) {
      submitted.clear();
      if (h == "veh_physics") tse::veh::processPhysics(rsp, arg(r.rcx), x1, r.r8, r.r9);
      else if (h == "veh_integrate") tse::veh::integrateJob(rsp, arg(r.rcx));
      else if (h == "veh_probe_prep") tse::veh::probePrep(rsp, arg(r.rcx), r.rdx);
      else if (h == "veh_probe") {
        float dt5;
        uint64_t a5 = *(const uint64_t*)(rsp + 0x28);
        for (auto* d : cl::memory_dumps(*c.pre))
          if (cl::label_of(c, d->id) == "arg5") a5 = *(const uint64_t*)d->data.data();
        std::memcpy(&dt5, &a5, 4);
        tse::veh::probeConsume(rsp, arg(r.rcx), arg(r.rdx), arg(r.r8), arg(r.r9), dt5);
      } else if (h == "veh_contact") tse::veh::wheelContact(rsp, arg(r.rcx), arg(r.rdx), arg(r.r8), arg(r.r9));
      else if (h == "veh_post") tse::veh::writeBackMatrix(rsp, arg(r.rcx), arg(r.rdx), r.r8, r.r9);
      else if (h == "veh_post2") tse::veh::automobileVf378(rsp, arg(r.rcx), arg(r.rdx), r.r8, r.r9);
      else if (h == "veh_lastmat") tse::veh::colliderLastMatrix(rsp, arg(r.rcx), r.rdx);
      else if (h == "veh_vel") {
        counter = 0, index = 0, array = arg(r.rcx), out_flag = 0;
        auto jb = job->pre_dump("job");
        std::memcpy(job_copy, jb.data(), sizeof job_copy);
        for (size_t o = 0; o < sizeof job_copy; o += 8) {
          uint64_t v;
          std::memcpy(&v, job_copy + o, 8);
          if (uint64_t m = cap.map(v)) std::memcpy(job_copy + o, &m, 8);
        }
        auto put = [](size_t o, uint64_t v, size_t n) { std::memcpy(job_copy + o, &v, n); };
        put(0x90, (uint64_t)&counter, 8), put(0x98, 1, 4), put(0xa0, (uint64_t)&index, 8);
        put(0xa8, (uint64_t)&array, 8), put(0xe0, (uint64_t)&out_flag, 8);
        tse::veh::colliderJob(rsp, (uint64_t)job_copy);
      } else {
        stops[h + ": no translation"]++;
        continue;
      }
      ran[h]++;
    } else {
      char k[160];
      if (code == 1)
        std::snprintf(k, sizeof k, "%s: fault at binary +%#lx address %#lx", h.c_str(), (unsigned long)g_fault_rip,
                      (unsigned long)g_fault_addr);
      else if (code == 2) std::snprintf(k, sizeof k, "%s: unreached %#lx", h.c_str(), (unsigned long)g_lift_site);
      else
        std::snprintf(k, sizeof k, "%s: bad target %#lx at %#lx", h.c_str(), (unsigned long)g_lift_target,
                      (unsigned long)g_lift_site);
      stops[k]++;
    }
    if (job)
      for (auto* d : cl::memory_dumps(*job->post)) loop.compare(*job, d);
  }
  uint64_t differ = loop.write(argv[3]);
  uint64_t compared = 0;
  for (auto& [k, w] : loop.words) compared += w.compared;
  for (auto& [h, n] : ran) std::printf("ran %s: %lu calls\n", h.c_str(), (unsigned long)n);
  for (auto& [h, n] : stops) std::printf("stopped %s: %lu calls\n", h.c_str(), (unsigned long)n);
  std::printf("host loop: %zu events, %lu word compares, %lu words differ at least once, %lu dumped words outside "
              "the capture -> %s\n",
              events.size(), (unsigned long)compared, (unsigned long)differ, (unsigned long)loop.unmapped, argv[3]);
  return 0;
}
