// Oracle test of the air trick slot and pose rate (port/abilities/air_tricks.cpp): runs the original
// HeroStateJumpLocal vf32 0x12ea7a0 (processor lookup 0x119f3f0, processor vf28 and State_TimeInState answer from the
// case; the TM's vf +0x808 is a recorder; SwingJumpData_Ctor 0xf3b840 real) and the AirTrick2 batch 0x12c2840 (batch
// A 0x12df410, trick direction 0x12c3750, clips 0x12c3350 and the layer rate 0x28ce590 are recorders) from
// Spider-Man2.exe (mapped at 0x140000000) against JumpTrickSlot and TrickPoseRate on random cases. Compared: the slot's
// result and its TM call (descriptor bytes except the uninitialised +0x3f, f9c, force, fa0), and the batch's calls in
// order with their processor, dt, graph and rate arguments. Also the trick clips' anim event handlers 0x12c3060
// (AirTrickTransitionOnEvent), 0x12c3020 (Off) and 0x12c2ff0 (SetToFallDriver) against TrickTransitionOn/Off and
// TrickSetToFall with TrickPhaseAge: the event entity test 0x32582c0 answers from the case, the StateValue age
// 0x3676890 runs on the clock globals 0xc10e6e0 / 0xc10e6f8; the whole processor is compared. And
// AirTrickTransitionOverride 0x12c2d80 against TrickOverrideClip: handle, entity, event times and the event search
// answer from the case, the stack event object and its payload read are stubs writing the case's clip hashes;
// compared are the result, the Range and search keys in order, and the handle looked up.
// Needs the game files.
#include <asm/prctl.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "tse/simd.h"
#include "../math/pe.h"
#include "msm2/abilities_air_tricks.h"

using namespace msm2;
using namespace msm2::abilities;

#define MSABI __attribute__((ms_abi))

namespace {

const char* EXE = "/Games/MSM2/Spider-Man2.exe";
const char* UCRT = "/Games/prefixes/msm2/pfx/drive_c/windows/system32/ucrtbase.dll";

pe::Image g_exe, g_ucrt;
uint64_t RVA(uint64_t rva) { return g_exe.base + rva; }

MSABI uint64_t stub_zero() { return 0; }
MSABI void stub_void() {}
thread_local uint8_t t_thread_data[4096];
MSABI void* stub_tlsget(uint32_t) { return t_thread_data; }
MSABI void* w_memset(void* d, int c, size_t n) { return std::memset(d, c, n); }
MSABI void* w_memmove(void* d, const void* s, size_t n) { return std::memmove(d, s, n); }

void patch_call(uint64_t site, void* target) {
  static uint8_t* page = nullptr;
  static int used = 0;
  if (!page) {
    page = (uint8_t*)mmap((void*)(g_exe.base - 0x10000), 0x1000, PROT_READ | PROT_WRITE | PROT_EXEC,
                          MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    if (page != (uint8_t*)(g_exe.base - 0x10000)) {
      std::perror("trampoline mmap");
      std::abort();
    }
  }
  uint8_t* t = page + used;
  used += 16;
  t[0] = 0x48, t[1] = 0xb8;
  std::memcpy(t + 2, &target, 8);
  t[10] = 0xff, t[11] = 0xe0;
  uint8_t* s = (uint8_t*)RVA(site);
  if (s[0] != 0xe8) {
    std::fprintf(stderr, "no call at %llx\n", (unsigned long long)site);
    std::abort();
  }
  int32_t rel = int32_t((uint64_t)t - (uint64_t)(s + 5));
  std::memcpy(s + 1, &rel, 4);
}

void load_images() {
  std::string home = getenv("HOME");
  g_ucrt = pe::map(home + UCRT);
  pe::bind_imports(g_ucrt, [](const std::string&, const std::string& n) -> uint64_t {
    if (n == "GetLastError" || n == "__wine_dbg_get_channel_flags" || n == "IsBadStringPtrA")
      return (uint64_t)&stub_zero;
    if (n == "SetLastError") return (uint64_t)&stub_void;
    if (n == "TlsGetValue") return (uint64_t)&stub_tlsget;
    return 0;
  });
  for (uint8_t* q = (uint8_t*)g_ucrt.base; q + 8 < (uint8_t*)(g_ucrt.base + g_ucrt.size); ++q)
    if (q[0] == 0xff && std::memcmp(q + 1, "msvcrt", 7) == 0) q[0] = 0;
  g_exe = pe::map(home + EXE);
  pe::bind_imports(g_exe, [](const std::string& dll, const std::string& n) -> uint64_t {
    if (dll == "vcruntime140.dll") {
      if (n == "memset") return (uint64_t)&w_memset;
      if (n == "memcpy" || n == "memmove") return (uint64_t)&w_memmove;
      return 0;
    }
    if (dll.rfind("api-ms-win-crt-", 0) == 0 || dll == "ucrtbase.dll") {
      auto it = g_ucrt.exports.find(n);
      return it == g_ucrt.exports.end() ? 0 : it->second;
    }
    return 0;
  });
}

alignas(16) uint8_t g_teb[0x2000];
alignas(16) uint8_t g_tls[0x200];
void* g_tlsvec[4];
void thread_setup() {
  simd::setcsr(simd::getcsr() | 0x8040);
  uint64_t self = (uint64_t)g_teb;
  std::memcpy(g_teb + 0x30, &self, 8);
  *(int32_t*)(g_tls + 0x160) = 0x7fffffff;
  for (auto& v : g_tlsvec) v = g_tls;
  void* tv = g_tlsvec;
  std::memcpy(g_teb + 0x58, &tv, 8);
  if (syscall(SYS_arch_prctl, ARCH_SET_GS, self) != 0) {
    std::perror("arch_prctl");
    std::abort();
  }
}

struct Rng {
  uint64_t s;
  explicit Rng(uint64_t seed) : s(seed) { s = next(); }
  uint64_t next() {
    uint64_t z = (s += 0x9e3779b97f4a7c15ull);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
  }
  float uni(float a, float b) { return a + (b - a) * (float)((next() >> 40) * 0x1p-24); }
  bool chance(int pct) { return int(next() % 100) < pct; }
  // Around a threshold, with exact hits, signed zeros, NaN and infinities.
  float near(float t, float spread) {
    switch (next() % 12) {
      case 0: return t;
      case 1: return __builtin_bit_cast(float, __builtin_bit_cast(uint32_t, t) - 1);
      case 2: return __builtin_nanf("");
      case 3: return -__builtin_nanf("");
      case 4: return next() & 1 ? __builtin_inff() : -__builtin_inff();
      case 5: return next() & 1 ? 0.0f : -0.0f;
      default: return uni(t - spread, t + spread);
    }
  }
};

// ---- slot

struct SlotCase {
  float vf28, time, height, gravity;
  uint32_t type;
  uint8_t fa0;
  bool result;
};
struct SlotCall {
  uint8_t desc[0x58];
  float f9c;
  uint8_t force, fa0;
};
const SlotCase* g_slot = nullptr;
std::vector<SlotCall> g_slotCalls;

void* g_procVt[64];
alignas(16) uint8_t g_proc[0x500];
void* g_tmVt[300];
alignas(16) uint8_t g_tm[0x800];
alignas(16) uint8_t g_cache[0x400];
alignas(16) uint8_t g_mover[0x800];
alignas(16) uint8_t g_drv[0x400];

MSABI void* o_proc() { return g_proc; }
MSABI float o_vf28(void*) { return g_slot->vf28; }
MSABI float o_time(void*) { return g_slot->time; }
MSABI uint8_t o_airtrick(void*, const void* desc, float f9c, uint8_t force, uint8_t fa0) {
  SlotCall c;
  std::memcpy(c.desc, desc, sizeof c.desc);
  c.f9c = f9c;
  c.force = force;
  c.fa0 = fa0;
  g_slotCalls.push_back(c);
  return g_slot->result;
}

struct PortSlot final : TrickSlotEnv {
  bool result = false;
  std::vector<SlotCall> calls;
  bool AirTrick(const state::SwingJumpData& desc, float f9c, bool force, uint8_t fa0) override {
    SlotCall c;
    std::memcpy(c.desc, &desc, sizeof c.desc);
    c.f9c = f9c;
    c.force = force;
    c.fa0 = fa0;
    calls.push_back(c);
    return result;
  }
};

bool same(const SlotCall& a, const SlotCall& b) {
  for (int i = 0; i < 0x58; i++)
    if (i != 0x3f && a.desc[i] != b.desc[i]) return false;
  return __builtin_bit_cast(uint32_t, a.f9c) == __builtin_bit_cast(uint32_t, b.f9c) && a.force == b.force &&
         a.fa0 == b.fa0;
}

// ---- batch

struct BatchCall {
  int kind;  // 0 batch A, 1 direction, 2 clips, 3 rate
  uint64_t p;
  uint32_t f;
  uint32_t r8;
  bool operator==(const BatchCall&) const = default;
};
std::vector<BatchCall> g_batch;
MSABI void o_updA(void* p, float dt) { g_batch.push_back({0, (uint64_t)p, __builtin_bit_cast(uint32_t, dt), 0}); }
MSABI void o_dir(void* p, float dt) { g_batch.push_back({1, (uint64_t)p, __builtin_bit_cast(uint32_t, dt), 0}); }
MSABI void o_clips(void* p) { g_batch.push_back({2, (uint64_t)p, 0, 0}); }
MSABI void o_rate(void* g, float r, uint32_t r8) { g_batch.push_back({3, (uint64_t)g, __builtin_bit_cast(uint32_t, r), r8}); }

// ---- anim events

bool g_suppressed;
MSABI uint8_t o_supp(void*) { return g_suppressed; }

// AirTrickTransitionOverride 0x12c2d80: graph lookups, event times and the event search answer from the case; the
// stack event object gets a stub vtable, and its payload read writes the case's four clip hashes.
struct OverrideCase {
  uint32_t handle;
  uint8_t* entity;  // null: the registry has no entity for the handle
  float one, two;   // EntityConfig_Range answers
  uint64_t tagged;  // the event search's slot: low bit set = a payload follows
  bool found;
  TrickOverride ev;
};
OverrideCase* g_ov;
std::vector<uint32_t> g_ovKeys;  // Range keys, then the searched key
uint32_t g_ovHandle;
void* g_evVt[16];
MSABI void* o_hget(void*, uint32_t* out, uint32_t) {
  *out = g_ov->handle;
  return out;
}
MSABI void* o_lookup(void*, uint32_t h) {
  g_ovHandle = h;
  return g_ov->entity;
}
MSABI float o_range(void*, void*, uint32_t key) {
  g_ovKeys.push_back(key);
  return key == kOverrideOneKey ? g_ov->one : g_ov->two;
}
MSABI void* o_find(void*, void*, uint32_t key) {
  g_ovKeys.push_back(key);
  return g_ov->found ? &g_ov->tagged : nullptr;
}
MSABI void* o_evctor(uint8_t* e) {
  std::memset(e, 0, 0x180);
  void* vt = g_evVt;
  std::memcpy(e, &vt, 8);
  return e;
}
MSABI void o_deser(uint8_t* e, void*, void*, void*) {
  std::memcpy(e + 0x144, &g_ov->ev.up, 4);
  std::memcpy(e + 0x154, &g_ov->ev.down, 4);
  std::memcpy(e + 0x164, &g_ov->ev.left, 4);
  std::memcpy(e + 0x174, &g_ov->ev.right, 4);
}

struct PortOverride : TrickOverrideEnv {
  uint8_t* comp;
  std::vector<uint32_t> keys;
  uint64_t Entity() override { return comp ? (uint64_t)g_ov->entity : 0; }
  float Phase(uint64_t e) override { return *(const float*)((const uint8_t*)e + 0x400); }
  float Duration(uint64_t e) override { return *(const float*)((const uint8_t*)e + 0x3f4); }
  float Range(uint64_t, uint32_t key) override {
    keys.push_back(key);
    return key == kOverrideOneKey ? g_ov->one : g_ov->two;
  }
  TrickOverride Event(uint64_t, uint32_t key) override {
    keys.push_back(key);
    return g_ov->found && (g_ov->tagged & 1) ? g_ov->ev : TrickOverride{};
  }
};

void install() {
  patch_call(0x12ea7b3, (void*)&o_proc);
  patch_call(0x12ea7d6, (void*)&o_time);
  patch_call(0x12c28da, (void*)&o_updA);
  patch_call(0x12c28e6, (void*)&o_dir);
  patch_call(0x12c28f2, (void*)&o_clips);
  patch_call(0x12c293a, (void*)&o_rate);
  patch_call(0x12c3073, (void*)&o_supp);
  patch_call(0x12c302c, (void*)&o_supp);
  patch_call(0x12c2dc5, (void*)&o_hget);
  patch_call(0x12c2dd8, (void*)&o_lookup);
  patch_call(0x12c2e0a, (void*)&o_range);
  patch_call(0x12c2e23, (void*)&o_range);
  patch_call(0x12c2e8a, (void*)&o_find);
  patch_call(0x12c2ea0, (void*)&o_evctor);
  patch_call(0x12c2eeb, (void*)&stub_void);
  patch_call(0x12c2f1d, (void*)&o_deser);
  patch_call(0x12c2f5c, (void*)&stub_void);
  patch_call(0x12c2f67, (void*)&stub_void);
  for (auto& f : g_evVt) f = (void*)&stub_zero;
  g_procVt[0xe0 / 8] = (void*)&o_vf28;
  void* vt = g_procVt;
  std::memcpy(g_proc, &vt, 8);
  g_tmVt[0x808 / 8] = (void*)&o_airtrick;
  vt = g_tmVt;
  std::memcpy(g_tm, &vt, 8);
  void* p = g_tm;
  std::memcpy(g_drv + 0x110, &p, 8);
  p = g_cache;
  std::memcpy(g_drv + 0x128, &p, 8);
  p = g_mover;
  std::memcpy(g_cache + 0xf8, &p, 8);
}

}  // namespace

int main(int argc, char** argv) {
  long n = argc > 1 ? std::atol(argv[1]) : 1000000;
  uint64_t seed = argc > 2 ? std::strtoull(argv[2], nullptr, 0) : 1;
  load_images();
  thread_setup();
  install();
  using SlotFn = MSABI uint8_t (*)(void* drv, uint8_t fa0);
  using BatchFn = MSABI void (*)(void** list, int32_t n, float dt);
  const auto slotFn = (SlotFn)RVA(0x12ea7a0);
  const auto batchFn = (BatchFn)RVA(0x12c2840);
  using EventFn = MSABI void (*)(void* proc, void* ev);
  const EventFn eventFns[3] = {(EventFn)RVA(0x12c3060), (EventFn)RVA(0x12c3020), (EventFn)RVA(0x12c2ff0)};

  Rng rng(seed);
  uint64_t slotFail = 0, slotTaken = 0, slotCalled = 0, batchFail = 0, rates = 0, checks = 0, eventFail = 0,
           eventChanged = 0, overrideFail = 0, overrideNonZero = 0, overrideTwo = 0;
  static uint8_t procs[3][0x500] __attribute__((aligned(16)));
  static uint8_t caches[3][0x100] __attribute__((aligned(16)));
  static uint8_t graph[16];
  for (long i = 0; i < n; i++) {
    SlotCase c{rng.near(0.65f, 0.3f), rng.near(0.05f, 0.05f), rng.near(4.0f, 3.0f), rng.uni(-40.0f, 40.0f),
               uint32_t(rng.next() % 0x40), uint8_t(rng.next()), rng.chance(50)};
    g_slot = &c;
    std::memcpy(g_drv + 0x354, &c.type, 4);
    std::memcpy(g_drv + 0x24c, &c.gravity, 4);
    std::memcpy(g_mover + 0x6e0, &c.height, 4);
    g_slotCalls.clear();
    const bool got = slotFn(g_drv, c.fa0) != 0;
    PortSlot env;
    env.result = c.result;
    const bool want = JumpTrickSlot(c.type, c.gravity, c.vf28, c.time, c.height, c.fa0, env);
    bool ok = got == want && g_slotCalls.size() == env.calls.size();
    for (size_t k = 0; ok && k < env.calls.size(); k++) ok = same(g_slotCalls[k], env.calls[k]);
    checks += 2 + env.calls.size();
    slotCalled += !env.calls.empty();
    slotTaken += want;
    if (!ok && slotFail++ < 8)
      std::printf("slot case %ld: vf28 %g time %g h %g: orig %d (%zu calls) port %d (%zu calls)\n", i, c.vf28, c.time,
                  c.height, got, g_slotCalls.size(), want, env.calls.size());

    const int np = int(rng.next() % 4);
    void* list[4] = {};
    const float dt = rng.chance(10) ? rng.near(0.0f, 1.0f) : rng.uni(0.0f, 0.05f);
    std::vector<BatchCall> port;
    for (int k = 0; k < np; k++) {
      uint8_t* p = procs[k];
      std::memset(p, 0, 0x500);
      p[0x25] = uint8_t(rng.next() % 4);
      const float rate = rng.chance(80) ? 1.0f : rng.near(1.0f, 1.0f);
      std::memcpy(p + 0x18, &rate, 4);
      p[0x49c] = rng.chance(90) ? uint8_t(rng.next() % 6) : uint8_t(rng.next());
      const float dirTime = rng.near(1.0f, 3.0f);
      std::memcpy(p + 0x4dc, &dirTime, 4);
      void* g = rng.chance(85) ? (void*)graph : nullptr;
      std::memcpy(caches[k] + 0x50, &g, 8);
      void* cp = caches[k];
      std::memcpy(p + 0xf0, &cp, 8);
      list[k] = p;
      if ((p[0x25] & 2) || !(p[0x25] & 1)) continue;
      const float d = float(sf(dt) * sf(rate));
      port.push_back({0, (uint64_t)p, __builtin_bit_cast(uint32_t, d), 0});
      port.push_back({1, (uint64_t)p, __builtin_bit_cast(uint32_t, d), 0});
      port.push_back({2, (uint64_t)p, 0, 0});
      float r;
      if (g && TrickPoseRate(*reinterpret_cast<const AirTrickProcessor*>(p), &r)) {
        port.push_back({3, (uint64_t)g, __builtin_bit_cast(uint32_t, r), 0});
        rates++;
      }
    }
    g_batch.clear();
    batchFn(list, np, dt);
    checks += port.size() + 1;
    if (g_batch != port && batchFail++ < 8) {
      std::printf("batch case %ld: %d processors, orig %zu calls, port %zu calls\n", i, np, g_batch.size(),
                  port.size());
      for (size_t k = 0; k < g_batch.size() && k < port.size(); k++)
        if (!(g_batch[k] == port[k]))
          std::printf("  call %zu kind %d: orig %08x port %08x (dt %08x)\n", k, port[k].kind, g_batch[k].f, port[k].f,
                      __builtin_bit_cast(uint32_t, dt));
    }

    const int kind = int(rng.next() % 3);
    alignas(16) uint8_t orig[0x4e8], ev[0x150];
    for (auto& b : orig) b = uint8_t(rng.next());
    for (auto& b : ev) b = uint8_t(rng.next());
    static const uint8_t kFlags[] = {0, 1, 4, 5, 0x11, 0x84, 0xf5};
    orig[0x49e] = kFlags[rng.next() % sizeof kFlags];
    double now = rng.chance(10) ? (double)rng.near(100.0f, 50.0f) : 100.0 + rng.uni(-5.0f, 5.0f);
    double now6f8 = rng.chance(10) ? (double)rng.near(100.0f, 50.0f) : 100.0 + rng.uni(-5.0f, 5.0f);
    float setAt;
    if (rng.chance(25)) {  // age exactly at the 0.1 gate: set at 0, clock = the age
      const uint32_t g = 0x3dcccccd + uint32_t(rng.next() % 3) - 1;
      now = now6f8 = (double)__builtin_bit_cast(float, g);
      setAt = 0.0f;
    } else {
      const float c = (float)(orig[0x49e] & 4 ? now6f8 : now);
      setAt = rng.chance(70) ? c - rng.near(0.1f, 0.2f) : rng.near(c, 1.0f);
    }
    const float clock = (float)(orig[0x49e] & 4 ? now6f8 : now);
    std::memcpy(orig + 0x4a0, &setAt, 4);
    std::memcpy((void*)RVA(0xc10e6e0), &now, 8);
    std::memcpy((void*)RVA(0xc10e6f8), &now6f8, 8);
    g_suppressed = rng.chance(20);
    AirTrickProcessor pe;
    std::memcpy(&pe, orig, sizeof pe);
    const TrickEvent e{g_suppressed, *(const uint32_t*)(ev + 0x144), ev[0x148]};
    const float age = TrickPhaseAge(pe, clock);
    if (kind == 0) TrickTransitionOn(pe, e, age);
    if (kind == 1) TrickTransitionOff(pe, e, age);
    if (kind == 2) TrickSetToFall(pe, e);
    const bool changed = std::memcmp(&pe, orig, sizeof orig) != 0;
    eventFns[kind](orig, ev);
    checks++;
    eventChanged += changed;
    if (std::memcmp(&pe, orig, sizeof orig) && eventFail++ < 8)
      std::printf("event case %ld: handler %d, flags %02x, age %g, suppressed %d: processors differ\n", i, kind,
                  orig[0x49e], age, g_suppressed);

    auto evTime = [&](float t) {
      switch (rng.next() % 8) {
        case 0: return -1.0f;
        case 1: return 0.0f;
        case 2: return __builtin_bit_cast(float, 0x38d1b717u + uint32_t(rng.next() % 3) - 1);  // 0.0001 +- 1 ulp
        case 3: return __builtin_bit_cast(float, 0x7fc00000u | uint32_t(rng.next() & 0x3fffff));
        case 4: return t;
        default: return rng.uni(0.0f, 2.0f);
      }
    };
    static uint8_t ovProc[0x100], ovCache[0x60], ovComp[0x80], ovEnt[0x408];
    const float phase = rng.chance(3) ? __builtin_bit_cast(float, 0x7fc00000u | uint32_t(rng.next() & 0x3fffff))
                                      : rng.uni(0.0f, 1.0f);
    const float dur = rng.chance(3) ? __builtin_bit_cast(float, 0xffc00000u | uint32_t(rng.next() & 0x3fffff))
                                    : rng.uni(0.1f, 2.0f);
    std::memcpy(ovEnt + 0x400, &phase, 4);
    std::memcpy(ovEnt + 0x3f4, &dur, 4);
    const float t = phase * dur;
    OverrideCase oc{uint32_t(rng.next()), rng.chance(10) ? nullptr : ovEnt, evTime(t), 0.0f,
                    (rng.next() & ~1ull) | (rng.chance(80) ? 1u : 0u), !rng.chance(10),
                    {uint32_t(rng.next()), uint32_t(rng.next()), uint32_t(rng.next()), uint32_t(rng.next())}};
    oc.two = rng.chance(10) ? oc.one : evTime(t);
    g_ov = &oc;
    void* comp = rng.chance(10) ? nullptr : (void*)ovComp;
    std::memcpy(ovCache + 0x50, &comp, 8);
    void* cp = ovCache;
    std::memcpy(ovProc + 0xf0, &cp, 8);
    const int32_t trick = int32_t(rng.next() % 10);
    g_ovKeys.clear();
    g_ovHandle = ~oc.handle;
    using OverrideFn = MSABI uint32_t (*)(void* p, int32_t trick);
    const uint32_t ovGot = ((OverrideFn)RVA(0x12c2d80))(ovProc, trick);
    PortOverride po;
    po.comp = (uint8_t*)comp;
    const uint32_t ovWant = TrickOverrideClip(trick, po);
    const bool handleOk = !comp || g_ovHandle == oc.handle;
    checks += 3;
    overrideNonZero += ovWant != 0;
    overrideTwo += !po.keys.empty() && po.keys.back() == kOverrideTwoKey;
    if ((ovGot != ovWant || g_ovKeys != po.keys || !handleOk) && overrideFail++ < 8)
      std::printf("override case %ld: trick %d, t %g, one %g, two %g: orig %08x (%zu keys) port %08x (%zu keys)\n", i,
                  trick, t, oc.one, oc.two, ovGot, g_ovKeys.size(), ovWant, po.keys.size());
  }
  const bool fail = slotFail || batchFail || eventFail || overrideFail;
  std::printf("air_tricks_oracle: %ld cases (slot: %llu TM calls, %llu taken; batch: %llu rate calls; events: %llu "
              "changed the processor; override: %llu clips, %llu from the Two event), %llu checks, %llu slot / %llu "
              "batch / %llu event / %llu override mismatches -> %s\n",
              n, (unsigned long long)slotCalled, (unsigned long long)slotTaken, (unsigned long long)rates,
              (unsigned long long)eventChanged, (unsigned long long)overrideNonZero, (unsigned long long)overrideTwo,
              (unsigned long long)checks, (unsigned long long)slotFail, (unsigned long long)batchFail,
              (unsigned long long)eventFail, (unsigned long long)overrideFail, fail ? "FAIL" : "PASS");
  return fail ? 1 : 0;
}
