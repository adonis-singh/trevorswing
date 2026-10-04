// Complete original28d2b60 vs portable lifecycle; actual clone/clock/blend
// helpers, controlled registry/pool/insert.
#include <algorithm>
#include <array>
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sys/mman.h>
#include <vector>

#include "msm2/animgraph.h"
#include "oracle.h"
#define MSABI __attribute__((ms_abi))
namespace {
using namespace msm2::animgraph;
template <class T> T get(const void *p, size_t off) {
  T v;
  std::memcpy(&v, static_cast<const uint8_t *>(p) + off, sizeof v);
  return v;
}
template <class T> void put(void *p, size_t off, T v) {
  std::memcpy(static_cast<uint8_t *>(p) + off, &v, sizeof v);
}
uint32_t seed = 0x31d2b60;
uint32_t random() {
  seed ^= seed << 13;
  seed ^= seed >> 17;
  seed ^= seed << 5;
  return seed;
}
void fill(void *p, size_t size) {
  for (size_t j = 0; j != size; ++j)
    static_cast<uint8_t *>(p)[j] = uint8_t(random());
}
struct alignas(16) State {
  std::array<uint8_t, 0x470> runtime;
  std::array<std::array<uint8_t, 0x40>, 3> slots;
  std::array<std::array<uint8_t, 0x670>, 12> instances;
  std::array<std::array<uint8_t, 0x670>, 18> allocated;
  std::array<std::array<uint32_t, 24>, 2> current;
};
State state;
struct Event {
  uint64_t kind, a = 0, b = 0, c = 0, d = 0;
};
struct Env : BindingEnv {
  ts::Oracle &oracle;
  uint32_t mode = 0, allocations = 0;
  bool originalSide = true;
  uint8_t *cloneTarget = nullptr;
  uint32_t retainCount = 0;
  std::vector<Event> events;
  explicit Env(ts::Oracle &o) : oracle(o) {}
  uint64_t id(const void *p) { return uint64_t(p) - uint64_t(&state); }
  void reset(uint32_t m, bool native = true) {
    mode = m;
    originalSide = native;
    allocations = 0;
    retainCount = 0;
    cloneTarget = nullptr;
    events.clear();
  }
  void *Lookup(uint32_t handle) override {
    events.push_back({0, handle});
    return handle && handle <= state.instances.size()
               ? state.instances[handle - 1].data()
               : nullptr;
  }
  uint32_t Ready(void *in, bool resolve) override {
    events.push_back({1, id(in), resolve});
    const uint32_t old = get<uint32_t>(in, 0x3c8),
                   ret = (mode + get<uint32_t>(in, 0x42c)) % 3 ? old ^ 0x718376
                                                               : old;
    // Required service may mutate the instance. Caller must compare against its
    // saved identity.
    if (mode & 1)
      put(in, 0x3c8, ret);
    return ret;
  }
  void *Allocate(size_t size) override {
    events.push_back({2, size, allocations});
    const auto j = allocations++;
    if (j >= state.allocated.size())
      std::abort();
    return (mode + j) % 7 == 0 ? nullptr : state.allocated[j].data();
  }
  void Clone(void *out, void *blob, void *source) override {
    events.push_back({3, id(out), id(blob), id(source)});
    if (originalSide)
      oracle.fn<MSABI void (*)(void *, void *, void *)>(0x28d9290)(out, blob,
                                                               source);
    else
      BindingEnv::Clone(out, blob, source);
  }
  void RetainClip(void *clip) override {
    events.push_back({11, uint64_t(clip), retainCount++});
    if (cloneTarget && retainCount == 1) {
      //28d953a re-reads the instance count after the required registry call.
      if (mode % 11 == 0)
        put(cloneTarget, 0x14, uint16_t(0));
      if (mode % 13 == 0)
        put(cloneTarget, 0x438, uint32_t(0x12345678));
      if (mode % 17 == 0)
        put(cloneTarget, 0x20, state.instances[2].data() + 0x470);
    }
  }
  void CopyClock(void *out, void *source) override {
    events.push_back({4, id(out), id(source)});
    if (originalSide)
      oracle.fn<MSABI void (*)(void *, void *)>(0x28dae90)(out, source);
    else
      BindingEnv::CopyClock(out, source);
    if (mode & 2)
      put(source, 0x428, uint32_t(0x3e800000 + ((mode & 255) << 10)));
  }
  void Insert(void *graph, uint32_t *result, void *in, float blend,
              std::span<const uint8_t, 0x28> options) override {
    events.push_back({5, id(graph), id(in), std::bit_cast<uint32_t>(blend),
                      get<uint32_t>(result, 0)});
    Event words{6};
    std::memcpy(&words.a, options.data(), 32);
    events.push_back(words);
    events.push_back(
        {7, get<uint64_t>(options.data(), 32), get<uint32_t>(in, 4)});
    *result = 0x182734;
    put(in, 0x42c, 0x71340000u + allocations);
    if (mode & 4) {
      auto *slot = state.slots[0].data();
      const auto n = slot[1];
      if (n < 6) {
        put(slot, 4 + 4 * n, uint32_t(0));
        slot[1] = uint8_t(n + 1);
      }
    }
    if (mode & 8)
      put(state.slots[0].data(), 0x38, state.slots[2].data());
    // The old blend duration is held across this callback.
    for (auto &old : state.instances)
      put(old.data(), 0x428, uint32_t(0x7fc00111));
  }
  void BlendOut(void *in, float seconds, bool restart) override {
    events.push_back({8, id(in), std::bit_cast<uint32_t>(seconds), restart,
                      get<uint32_t>(in, 4)});
    oracle.fn<MSABI void (*)(void *, float, bool)>(0x28daba0)(in, seconds,
                                                              restart);
  }
  void BlendIn(void *in, float seconds) override {
    events.push_back({9, id(in), std::bit_cast<uint32_t>(seconds)});
    oracle.fn<MSABI void (*)(void *, float)>(0x28dab40)(in, seconds);
  }
  void FreezePins(void *in) override {
    events.push_back({10, id(in)});
    oracle.fn<MSABI void (*)(void *)>(0x28dae00)(in);
    if (mode & 16) {
      put(in, 0x1e, uint8_t((get<uint8_t>(in, 0x1e) + 1) % 24));
      put(state.runtime.data(), 0xe0, state.current[1].data());
    }
  }
};
Env *env;
MSABI void *lookup(void *, uint32_t handle) { return env->Lookup(handle); }
MSABI uint32_t ready(void *in, bool resolve) { return env->Ready(in, resolve); }
MSABI void *allocate(void *, size_t size) { return env->Allocate(size); }
MSABI void clone(void *out, void *blob, void *source) {
  env->Clone(out, blob, source);
}
MSABI void copyClock(void *out, void *source) { env->CopyClock(out, source); }
MSABI void insert(void *graph, uint32_t *result, void *in, float blend,
                  const uint8_t *options) {
  env->Insert(graph, result, in, blend,
              std::span<const uint8_t, 0x28>(options, 0x28));
}
MSABI void blendOut(void *in, float seconds, bool restart) {
  env->BlendOut(in, seconds, restart);
}
MSABI void blendIn(void *in, float seconds) { env->BlendIn(in, seconds); }
MSABI void freezePins(void *in) { env->FreezePins(in); }
MSABI void retainClip(void *owner, void *clip) {
  if (owner != env->oracle.exe.at(0x9efc1f0))
    std::abort();
  env->RetainClip(clip);
}
void patchCall(ts::Oracle &o, uint64_t rva, const void *target) {
  // Test-only near trampoline; patch exactly one CALL, leaving original helper
  // bodies executable.
  static uint8_t *page = nullptr;
  static size_t used = 0;
  if (!page) {
    page = static_cast<uint8_t *>(
        mmap(reinterpret_cast<void *>(o.exe.base - 0x10000), 0x1000,
             PROT_READ | PROT_WRITE | PROT_EXEC,
             MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0));
    if (page != reinterpret_cast<uint8_t *>(o.exe.base - 0x10000))
      std::abort();
  }
  auto *shim = page + used;
  used += 16;
  if (used > 0x1000)
    std::abort();
  shim[0] = 0x48;
  shim[1] = 0xb8;
  std::memcpy(shim + 2, &target, 8);
  shim[10] = 0xff;
  shim[11] = 0xe0;
  auto *call = o.exe.at(rva);
  if (call[0] != 0xe8)
    std::abort();
  const int32_t distance = int32_t(uint64_t(shim) - uint64_t(call + 5));
  std::memcpy(call + 1, &distance, 4);
}
void fingerprints(ts::Oracle &o, ts::Checker &k) {
  const auto native = o.fn<MSABI void (*)(void *)>(0x28f3a60);
  for (uint64_t n = 0; n != 100000; ++n) {
    std::array<uint8_t, 0x340> a, b;
    fill(a.data(), a.size());
    put(a.data(), 0, uint16_t(random()));
    put(a.data(), 2, uint16_t(n % 99));
    b = a;
    native(a.data());
    FingerprintTags(b.data());
    k.eq_bytes(a, b, "native inline tag fingerprint", n);
  }
}
void lifecycle(ts::Oracle &o, ts::Checker &k) {
  patchCall(o, 0x28d2c19, reinterpret_cast<const void *>(&lookup));
  patchCall(o, 0x28d2c57, reinterpret_cast<const void *>(&ready));
  patchCall(o, 0x28d2c76, reinterpret_cast<const void *>(&allocate));
  patchCall(o, 0x28d2c94, reinterpret_cast<const void *>(&clone));
  patchCall(o, 0x28d2c9f, reinterpret_cast<const void *>(&copyClock));
  patchCall(o, 0x28d2cf9, reinterpret_cast<const void *>(&insert));
  patchCall(o, 0x28d2d08, reinterpret_cast<const void *>(&blendOut));
  patchCall(o, 0x28d2d1b, reinterpret_cast<const void *>(&blendIn));
  patchCall(o, 0x28d2d23, reinterpret_cast<const void *>(&freezePins));
  const auto native = o.fn<MSABI void (*)(void *)>(0x28d2b60);
  const auto nativeHash = o.fn<MSABI void (*)(void *)>(0x28f3a60);
  Env services(o);
  env = &services;
  uint64_t lookupCount = 0, readyCount = 0, cloneCount = 0, nullAlloc = 0;
  for (uint64_t n = 0; n != 50000; ++n) {
    fill(&state, sizeof state);
    auto *runtime = state.runtime.data();
    put(runtime, 0xe0, state.current[0].data());
    put(runtime, 0xe8, uint16_t(n % 4));
    put(runtime, 0xea, uint16_t(n % 31));
    const auto held = state.runtime;
    nativeHash(runtime + 0xe8);
    const auto hash = get<uint32_t>(runtime, 0xec);
    state.runtime = held;
    put(runtime, 0x3fc, n % 5 == 0 ? 0u : n % 5 == 1 ? hash : hash ^ 0x718273);
    put(runtime, 0x50, n % 11 == 0 ? nullptr : state.slots[0].data());
    for (uint32_t s = 0; s != 3; ++s) {
      auto *slot = state.slots[s].data();
      slot[0] = uint8_t(s);
      slot[1] = uint8_t((n + s) % 5);
      put(slot, 0x38, s == 2 ? nullptr : state.slots[s + 1].data());
      for (uint32_t j = 0; j != 6; ++j)
        put(slot, 4 + 4 * j, uint32_t((n + 2 * s + j) % 14));
    }
    for (uint32_t j = 0; j != state.instances.size(); ++j) {
      auto *in = state.instances[j].data();
      auto *blob = in + 0x470;
      constexpr uint32_t flags[] = {0, kActive, kActive | kBlendOut,
                                    kActive | kBlendIn};
      put(in, 4, flags[(n + j) % 4] | 0x4000000);
      put(in, 0xe, uint16_t(0x80 + (n + j) % 0x180));
      put(in, 0x14, uint16_t(0));
      put(in, 0x20, blob);
      put(in, 0x28, blob + 0x10);
      put(in, 0x30, blob + 0x20);
      put(in, 0x40, blob + 0x30);
      put(in, 0x36c, uint8_t(0));
      put(in, 0x3e4, uint32_t((n + j) % 3));
      put(in, 0x42c, j + 1);
      put(in, 0x1e, uint8_t(j % 24));
      put(in, 0x428,
          std::bit_cast<float>(
              uint32_t(n % 9 == 0   ? 0x7fc00123
                       : n % 7 == 0 ? 0x80000000
                                    : 0x3e000000 + ((n + j) & 0xffff))));
    }
    const State before = state;
    services.reset(uint32_t(n));
    native(runtime);
    const State expected = state;
    const auto events = services.events;
    const auto allocations = services.allocations;
    for (const auto &e : events) {
      lookupCount += e.kind == 0;
      readyCount += e.kind == 1;
      cloneCount += e.kind == 3;
    }
    nullAlloc +=
        allocations - std::count_if(events.begin(), events.end(),
                                    [](const auto &e) { return e.kind == 3; });
    state = before;
    services.reset(uint32_t(n), false);
    RefreshNativeBindings(runtime, services);
    k.eq_bytes({reinterpret_cast<const uint8_t *>(&state), sizeof state},
               {reinterpret_cast<const uint8_t *>(&expected), sizeof expected},
               "native binding whole state", n);
    k.eq_u32(services.allocations, allocations,
             "native binding allocation count", n);
    k.eq_bytes({reinterpret_cast<const uint8_t *>(services.events.data()),
                services.events.size() * sizeof(Event)},
               {reinterpret_cast<const uint8_t *>(events.data()),
                events.size() * sizeof(Event)},
               "native binding call order/args", n);
  }
  std::printf("native binding 50000 retained cases/%llu lookups/%llu "
              "ready/%llu clones/%llu allocation failures\n",
              (unsigned long long)lookupCount, (unsigned long long)readyCount,
              (unsigned long long)cloneCount, (unsigned long long)nullAlloc);
}
void clockCopies(ts::Oracle &o, ts::Checker &k) {
  const auto native = o.fn<MSABI void (*)(void *, const void *)>(0x28dae90);
  constexpr int64_t shifts[] = {-0x400, -32, -8, -4, -2, 0, 2, 4, 8, 32, 0x400};
  for (uint64_t n = 0; n != 50000; ++n) {
    std::array<uint8_t, 0x2000> a, b;
    fill(a.data(), a.size());
    b = a;
    const auto shift = shifts[n % std::size(shifts)];
    native(a.data() + 0x800 + shift, a.data() + 0x800);
    CopyNativeClock(b.data() + 0x800 + shift, b.data() + 0x800);
    k.eq_bytes(a, b, "native ordered clock copy/aliases", n);
  }
}
void clones(ts::Oracle &o, ts::Checker &k) {
  patchCall(o, 0x28d952b, reinterpret_cast<const void *>(&retainClip));
  const auto native = o.fn<MSABI bool (*)(void *, void *, const void *)>(0x28d9290);
  for (uint8_t type = 0; type != NodeSizes.size(); ++type)
    k.eq_u32(NodeSizes[type], o.exe.at(0x9efc4c0)[type], "native node stride", type);
  Env services(o);
  env = &services;
  uint64_t references = 0, skippedCopy = 0, skippedRefs = 0, partial = 0;
  for (uint64_t n = 0; n != 50000; ++n) {
    fill(&state, sizeof state);
    auto *source = state.instances[0].data();
    auto *out = state.allocated[0].data();
    auto *blob = source + 0x470;
    auto *placed = out + 0x470;
    const uint16_t bytes = uint16_t(0x180 + n % 0x80);
    const uint32_t flags = (n % 5 == 0 ? 0x10u : 0u) |
                           (n % 7 == 0 ? 0x4000000u : 0u) |
                           (random() & ~(0x10u | 0x4000000u));
    put(source, 4, flags);
    put(source, 0xe, bytes);
    put(source, 0x14, uint16_t(n % 5));
    put(source, 0x20, blob);
    //Relocation truncates to signed32 bits, even for otherwise unused pointers.
    const auto base = uint64_t(blob);
    put(source, 0x28, base + uint64_t(int64_t(int32_t(random()))));
    put(source, 0x30, base + (uint64_t(random()) << 32) + uint32_t(random()));
    put(source, 0x40, base - uint64_t(uint32_t(random())));
    put(source, 0x36c, uint8_t(n % 9));
    uint32_t offset = 0;
    for (uint32_t j = 0; j != n % 5; ++j) {
      //All authored kinds, including native zero-stride kinds, plus repeated clips.
      uint8_t type = j == 0 ? 1 : uint8_t((n + j) % NodeSizes.size());
      if (!NodeSizes[type] && j + 1 != n % 5)
        type = 2;
      put(blob, offset + 4, type);
      if (type == 1)
        put(blob, offset + 0x40, uint64_t(0x71000000u + 8 * (n + j)));
      offset += NodeSizes[type];
    }
    const State before = state;
    services.reset(uint32_t(n));
    services.cloneTarget = out;
    const bool expectedResult = native(out, placed, source);
    const State expected = state;
    const auto events = services.events;
    references += services.retainCount;
    skippedCopy += (flags & 0x10) != 0;
    skippedRefs += (flags & 0x4000000) != 0;
    partial += (bytes & 15) != 0;
    state = before;
    services.reset(uint32_t(n), false);
    services.cloneTarget = out;
    const bool result = CloneNativeInstance(out, placed, source, services);
    k.eq_u32(result, expectedResult, "native clone return", n);
    k.eq_bytes({reinterpret_cast<const uint8_t *>(&state), sizeof state},
               {reinterpret_cast<const uint8_t *>(&expected), sizeof expected},
               "native clone header/blob whole state", n);
    k.eq_bytes({reinterpret_cast<const uint8_t *>(services.events.data()),
                services.events.size() * sizeof(Event)},
               {reinterpret_cast<const uint8_t *>(events.data()),
                events.size() * sizeof(Event)},
               "native clone registry order/args", n);
  }
  std::printf("native clone 50000 cases/%llu retain calls/%llu copy skips/%llu "
              "reference skips/%llu partial16-byte blobs\n",
              (unsigned long long)references, (unsigned long long)skippedCopy,
              (unsigned long long)skippedRefs, (unsigned long long)partial);
}
} // namespace
int main() {
  auto &o = ts::Oracle::get();
  for (const char *name : {"memset", "memcpy", "memmove"})
    if (o.exe.iat.contains(std::string("vcruntime140.dll!") + name))
      o.exe.set_import(std::string("vcruntime140.dll!") + name,
                       reinterpret_cast<const void *>(o.ucrt.export_va(name)));
  ts::set_game_mxcsr();
  ts::Checker k{"graph_binding_oracle"};
  fingerprints(o, k);
  clockCopies(o, k);
  clones(o, k);
  lifecycle(o, k);
  return k.report();
}
