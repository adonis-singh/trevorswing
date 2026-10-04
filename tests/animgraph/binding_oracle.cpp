// Complete original28d2b60 and native-layout helpers vs portable lifecycle;
// required registry/Ready/pool/insertion/clip-retain services are controlled.
#include <algorithm>
#include <array>
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sys/mman.h>
#include <vector>

#include "msm2/animgraph.h"
#include "msm2/actor.h"
#include "oracle.h"
#include "tse/simd.h"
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
  std::array<std::array<uint8_t, 0x40>, 6> slots;
  std::array<std::array<uint8_t, 0x670>, 12> instances;
  std::array<std::array<uint8_t, 0x670>, 18> allocated;
  std::array<std::array<uint32_t, 64>, 2> current;
  std::array<uint8_t, 0x28> options;
  std::array<uint8_t, 0x400> variables;
  std::array<uint8_t, 0x200> ramps;
  msm2::actor::Pool actorPool;
  std::array<msm2::actor::Actor, 8> actors;
};
State state;
struct Event {
  uint64_t kind, a = 0, b = 0, c = 0, d = 0;
};
InsertionEnv *fullInsertion = nullptr;
struct Env : BindingEnv {
  ts::Oracle &oracle;
  uint32_t mode = 0, allocations = 0;
  bool originalSide = true;
  uint8_t *cloneTarget = nullptr;
  uint32_t retainCount = 0;
  bool insertionRoot = false;
  bool queryMutations = false;
  std::array<uint8_t, 0x2a8> registry{};
  std::vector<std::array<uint8_t, 16>> registrySlots;
  std::vector<Event> events;
  explicit Env(ts::Oracle &o) : oracle(o), registrySlots(0x4000) {
    put(registry.data(), 0x2a0, registrySlots.data());
    for (size_t j = 0; j != state.instances.size(); ++j)
      put(registrySlots[j + 1].data(), 0, state.instances[j].data());
  }
  uint64_t id(const void *p) { return uint64_t(p) - uint64_t(&state); }
  void reset(uint32_t m, bool native = true) {
    mode = m;
    originalSide = native;
    allocations = 0;
    retainCount = 0;
    cloneTarget = nullptr;
    insertionRoot = false;
    queryMutations = false;
    events.clear();
  }
  void *Lookup(uint32_t handle) override {
    events.push_back({0, handle});
    if (queryMutations && events.size() == 1) {
      //The native query holds count but observes the next link after registry callbacks.
      state.slots[0][1] = 0;
      if (mode % 2)
        put(state.slots[0].data(), 0x38, state.slots[2].data());
      put(state.runtime.data(), 4, get<uint32_t>(state.runtime.data(), 4) ^ 0x80);
    }
    //Required registry ownership is controlled; the borrowed lookup itself is original/ported.
    for (size_t j = 0; j != state.allocated.size(); ++j)
      put(registrySlots[30 + j].data(), 0,
          fullInsertion || (insertionRoot && !j) ? state.allocated[j].data() : nullptr);
    return originalSide
        ? oracle.fn<MSABI void *(*)(const void *, uint32_t)>(0x28b6720)(registry.data(), handle)
        : LookupNativeInstance(registry.data(), handle);
  }
  uint32_t Ready(void *in, bool resolve) override {
    events.push_back({1, id(in), resolve});
    const uint32_t old = get<uint32_t>(in, 0x3c8),
                   ret = insertionRoot ? (mode % 13 ? old | 1 : 0)
                         : (mode + get<uint32_t>(in, 0x42c)) % 3 ? old ^ 0x718376 : old;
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
    if (fullInsertion) {
      if (originalSide)
        oracle.fn<MSABI uint8_t (*)(void *, uint32_t *, void *, float, const void *)>(0x28cff60)(graph, result, in, blend, options.data());
      else
        InsertNativeInstance(graph, result, in, blend, options.data(), *this, *fullInsertion);
      return;
    }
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
    if (originalSide)
      oracle.fn<MSABI void (*)(void *, float, uint32_t)>(0x28daba0)(in, seconds,
                                                                 uint32_t(restart));
    else
      BindingEnv::BlendOut(in, seconds, restart);
  }
  void BlendIn(void *in, float seconds) override {
    events.push_back({9, id(in), std::bit_cast<uint32_t>(seconds)});
    if (originalSide)
      oracle.fn<MSABI void (*)(void *, float)>(0x28dab40)(in, seconds);
    else
      BindingEnv::BlendIn(in, seconds);
  }
  void FreezePins(void *in) override {
    events.push_back({10, id(in)});
    if (originalSide)
      oracle.fn<MSABI void (*)(void *)>(0x28dae00)(in);
    else
      BindingEnv::FreezePins(in);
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
    for (uint32_t j = 0; j != n % 31; ++j)
      put(runtime, 0xf4 + j * 8, uint32_t(4 * j + 1));
    put(runtime, 0xf4 + size_t(n % 31) * 8, uint64_t(-1));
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
      put(in, 0x50, runtime + 0xe8);
      const uint8_t pins = uint8_t((n + j) % 9);
      put(in, 0x36c, pins);
      for (uint32_t p = 0; p != pins; ++p)
        put(in, 0x370 + p * 8, uint64_t(uint32_t(8 * p + 1)) |
                                  (uint64_t(random()) << 32));
      put(in, 0x370 + size_t(pins) * 8, uint64_t(-1));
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
void blends(ts::Oracle &o, ts::Checker &k) {
  constexpr uint32_t special[] = {0, 0x80000000, 1, 0x80000001, 0x007fffff,
                                  0x00800000, 0x3f800000, 0x7f800000,
                                  0xff800000, 0x7fc12345, 0xffc12345,
                                  0x7f812345, 0x38d1b716, 0x38d1b717,
                                  0x38d1b718};
  const auto nativeIn = o.fn<MSABI void (*)(void *, float)>(0x28dab40);
  const auto nativeOut = o.fn<MSABI void (*)(void *, float, uint32_t)>(0x28daba0);
  Env services(o);
  uint64_t frame = 0;
  for (const uint32_t mode : {0x1f80u, 0x1fc0u, 0x9f80u, 0x9fc0u}) {
    simd::setcsr(mode);
    for (uint64_t n = 0; n != 100000; ++n) {
      std::array<uint8_t, 0x470> a, b;
      fill(a.data(), a.size());
      const float seconds = std::bit_cast<float>(
          n % 2 ? random() : special[n % std::size(special)]);
      put(a.data(), 0x40c, n % 3 == 0 ? special[(n / 3) % std::size(special)] : random());
      put(a.data(), 0x410, n % 5 == 0 ? special[(n / 5) % std::size(special)] : random());
      b = a;
      if (n % 3 == 0) {
        nativeIn(a.data(), seconds);
        services.BindingEnv::BlendIn(b.data(), seconds);
      } else {
        nativeOut(a.data(), seconds, n % 2);
        services.BindingEnv::BlendOut(b.data(), seconds, n % 2);
      }
      k.eq_bytes(a, b, "native blend helpers/special raw floats", frame++);
    }
    std::printf("native blend 100000 raw cases/MXCSR=%04x\n", mode);
  }
  ts::set_game_mxcsr();
}
void blendClocks(ts::Oracle &o, ts::Checker &k) {
  const auto native = o.fn<MSABI void (*)(void *, float)>(0x28db420);
  constexpr uint32_t special[] = {0, 0x80000000, 1, 0x80000001, 0x007fffff,
      0x00800000, 0x3f800000, 0x7f800000, 0xff800000, 0x7fc12345,
      0xffc12345, 0x7f812345, 0x38d1b716, 0x38d1b717, 0x38d1b718};
  uint64_t frame = 0, unorderedCompletions = 0;
  const auto nanWord = [](uint32_t word) {
    return (word & 0x7f800000) == 0x7f800000 && (word & 0x007fffff);
  };
  for (const uint32_t mode : {0x1f80u, 0x1fc0u, 0x9f80u, 0x9fc0u}) {
    simd::setcsr(mode);
    for (uint64_t n = 0; n != 100000; ++n) {
      std::array<uint8_t, 0x470> expected, actual;
      fill(expected.data(), expected.size());
      const uint32_t delta = n % 2 ? random() : special[n % std::size(special)];
      put(expected.data(), 0x40c, n % 3 ? random() : special[(n / 3) % std::size(special)]);
      put(expected.data(), 0x414, n % 5 ? random() : special[(n / 5) % std::size(special)]);
      put(expected.data(), 0x418, n % 7 ? random() : special[(n / 7) % std::size(special)]);
      actual = expected;
      BlendState state{get<uint32_t>(actual.data(), 4), get<float>(actual.data(), 0x40c),
                       get<float>(actual.data(), 0x410), get<float>(actual.data(), 0x414),
                       get<float>(actual.data(), 0x418)};
      native(expected.data(), std::bit_cast<float>(delta));
      if ((state.flags & kBlendIn) && !(get<uint32_t>(expected.data(), 4) & kBlendIn) &&
          (nanWord(std::bit_cast<uint32_t>(state.elapsed)) || nanWord(delta) ||
           nanWord(std::bit_cast<uint32_t>(state.seconds))))
        ++unorderedCompletions;
      AdvanceBlend(state, std::bit_cast<float>(delta));
      put(actual.data(), 4, state.flags);
      put(actual.data(), 0x40c, state.elapsed);
      put(actual.data(), 0x410, state.weight);
      k.eq_bytes(actual, expected, "native blend clock raw floats/flags/operand order", frame++);
    }
  }
  std::printf("native blend clock 400000 cases/4FTZ-DAZ modes/%llu unordered completions cleared\n",
              (unsigned long long)unorderedCompletions);
  ts::set_game_mxcsr();
}
void pinnedTags(ts::Oracle &o, ts::Checker &k) {
  const auto native = o.fn<MSABI void (*)(void *, const void *, const void *)>(0x28f3970);
  const auto freeze = o.fn<MSABI void (*)(void *)>(0x28dae00);
  const auto fingerprint = o.fn<MSABI void (*)(void *)>(0x28f3a60);
  Env services(o);
  for (uint64_t n = 0; n != 20000; ++n) {
    fill(&state, sizeof state);
    auto *in = state.instances[0].data();
    auto *out = in + 0x58;
    auto *source = n % 17 == 0 ? out : state.runtime.data();
    auto *pins = in + 0x370;
    const uint16_t count = uint16_t(source == out ? n % 97 : n % 100);
    put(source, 0, uint16_t(n % 2 ? 0 : 2));
    put(source, 2, count);
    for (uint32_t j = 0; j != count; ++j)
      put(source, 0xc + j * 8, uint64_t(4 * j + 1) | (uint64_t(random()) << 32));
    put(source, 0xc + size_t(count) * 8, uint64_t(-1));
    fingerprint(source);
    put(in, 0x50, source);
    const uint8_t pinCount = uint8_t(n % 9);
    put(in, 0x36c, pinCount);
    for (uint32_t j = 0; j != pinCount; ++j)
      put(pins, j * 8, uint64_t(8 * j + 1) | (uint64_t(random()) << 32));
    put(pins, size_t(pinCount) * 8, uint64_t(-1));
    put(out, 8, n % 5 == 0 ? get<uint32_t>(source, 4)
                            : get<uint32_t>(source, 4) ^ 0x713489);
    const State before = state;
    native(out, source, pins);
    const State expected = state;
    state = before;
    MergeNativePinnedTags(out, source, pins);
    k.eq_bytes({reinterpret_cast<const uint8_t *>(&state), sizeof state},
               {reinterpret_cast<const uint8_t *>(&expected), sizeof expected},
               "native sorted pinned tags/cache/96-entry bound", n);
    state = before;
    freeze(in);
    const State expectedFreeze = state;
    state = before;
    services.BindingEnv::FreezePins(in);
    k.eq_bytes({reinterpret_cast<const uint8_t *>(&state), sizeof state},
               {reinterpret_cast<const uint8_t *>(&expectedFreeze), sizeof expectedFreeze},
               "native pin-freeze whole state/no-write edge", n);
  }
}
struct InsertServices : InsertionEnv {
  Env &binding;
  bool nativeAdmission = false;
  bool nativePreparation = false;
  explicit InsertServices(Env &b) : binding(b) {}
  void event(uint64_t kind, uint64_t a = 0, uint64_t b = 0, uint64_t c = 0) {
    binding.events.push_back({kind, a, b, c});
  }
  void *Actor(void *runtime) override {
    auto *actor = binding.originalSide
        ? binding.oracle.fn<MSABI msm2::actor::Actor *(*)(const void *)>(0x28a8970)(runtime)
        : msm2::actor::Lookup(state.actorPool, get<uint32_t>(runtime, 0));
    event(20, binding.id(runtime), actor ? binding.id(actor) : 0);
    return actor;
  }
  double Time(void *actor) override {
    const double value = binding.originalSide
        ? binding.oracle.fn<MSABI double (*)(void *)>(0x28a5340)(actor)
        : InsertionEnv::Time(actor);
    event(21, binding.id(actor), std::bit_cast<uint64_t>(value));
    return value;
  }
  double FallbackTime() override {
    return get<double>(binding.oracle.exe.at(0xc10e6e0), 0);
  }
  void UpdateBlends(void *runtime, float seconds) override {
    event(22, binding.id(runtime), std::bit_cast<uint32_t>(seconds));
    put(runtime, 0x420, uint64_t(0x3fd0000000000000));
    if (binding.mode % 41 == 0)
      put(runtime, 4, get<uint32_t>(runtime, 4) ^ 0x100);
  }
  bool Admit(void *runtime, void *instance) override {
    event(23, binding.id(runtime), binding.id(instance));
    if (nativeAdmission)
      return binding.originalSide
          ? binding.oracle.fn<MSABI bool (*)(void *, void *, uint32_t)>(0x28d1060)(runtime, instance, 0)
          : InsertionEnv::Admit(runtime, instance);
    auto *slot = get<uint8_t *>(runtime, 0x50);
    while (slot && slot[0] != get<uint8_t>(instance, 0x1e))
      slot = get<uint8_t *>(slot, 0x38);
    if (!slot)
      std::abort();
    return binding.mode % 11 != 0 && slot[1] < 6;
  }
  void ReturnSlot(void *runtime, void *slot) override {
    event(24, binding.id(runtime), binding.id(slot));
    if (binding.originalSide)
      binding.oracle.fn<MSABI void (*)(void *, void *)>(0x28d20a0)(runtime, slot);
    else
      InsertionEnv::ReturnSlot(runtime, slot);
  }
  const void *Transition(void *predecessor, uint32_t cls) override {
    event(25, binding.id(predecessor), cls);
    return binding.originalSide
        ? binding.oracle.fn<MSABI const void *(*)(void *, uint32_t)>(0x28d7da0)(predecessor, cls)
        : InsertionEnv::Transition(predecessor, cls);
  }
  uint32_t Register(void *instance) override {
    uint32_t fresh = 30;
    if (fullInsertion) {
      const auto bytes = uint64_t(instance) - uint64_t(state.allocated.data());
      if (bytes % state.allocated[0].size() || bytes / state.allocated[0].size() >= state.allocated.size())
        std::abort();
      fresh += uint32_t(bytes / state.allocated[0].size());
    }
    const uint32_t handle = binding.mode % 17 == 0 ? 0
                           : binding.mode % 19 == 0 ? 0x80001234u : fresh;
    event(26, binding.id(instance), handle);
    if (binding.mode % 23 == 0)
      put(state.runtime.data(), 0xe0, state.current[1].data());
    return handle;
  }
  void Prepare(void *runtime, void *instance) override {
    event(27, binding.id(runtime), binding.id(instance));
    if (nativePreparation) {
      if (binding.originalSide)
        binding.oracle.fn<MSABI void (*)(void *, void *, uint32_t)>(0x28d4ac0)(runtime, instance, 0);
      else
        InsertionEnv::Prepare(runtime, instance);
      return;
    }
    if (binding.mode % 5 == 0)
      put(instance, 4, get<uint32_t>(instance, 4) ^ kNoSync);
    put(instance, 0x3e4, get<uint32_t>(instance, 0x3e4) + 1);
  }
  void Clock(void *instance, const SyncRecord *source, uint8_t noSync) override {
    event(28, binding.id(instance), binding.id(source), noSync);
    std::memcpy(static_cast<uint8_t *>(instance) + 0x3d0, source, sizeof *source);
    put(instance, 4, get<uint32_t>(instance, 4) | kPushed);
  }
  bool AllActiveLooping(void *runtime, BindingEnv &registry) override {
    event(29, binding.id(runtime));
    return binding.originalSide
        ? binding.oracle.fn<MSABI bool (*)(void *)>(0x28d1d20)(runtime)
        : InsertionEnv::AllActiveLooping(runtime, registry);
  }

};
InsertServices *insertion;
MSABI void *insertActor(void *runtime) { return insertion->Actor(runtime); }
MSABI double insertTime(void *actor) { return insertion->Time(actor); }
MSABI uint32_t insertBlends(void *runtime, void *output, uint32_t selector, float seconds) {
  if (output || selector)
    std::abort();
  insertion->UpdateBlends(runtime, seconds);
  return 0;
}
MSABI bool insertAdmit(void *runtime, void *instance, uint32_t mode) {
  if (mode)
    std::abort();
  return insertion->Admit(runtime, instance);
}
MSABI void insertReturnSlot(void *runtime, void *slot) {
  insertion->ReturnSlot(runtime, slot);
}
MSABI const void *insertTransition(void *instance, uint32_t cls) {
  return insertion->Transition(instance, cls);
}
MSABI uint32_t *insertRegister(void *registry, uint32_t *result, void *instance, uint32_t flags) {
  if (flags || registry != env->oracle.exe.at(0xba9da60))
    std::abort();
  *result = insertion->Register(instance);
  return result;
}
MSABI void insertPrepare(void *runtime, void *instance, uint32_t mode) {
  if (mode)
    std::abort();
  insertion->Prepare(runtime, instance);
}
MSABI void *insertClock(void *instance, void *output, void *modifier, float dt,
                        const SyncRecord *source, uint8_t noSync) {
  if (output || modifier || std::bit_cast<uint32_t>(dt))
    std::abort();
  insertion->Clock(instance, source, noSync);
  return static_cast<uint8_t *>(instance) + 0x3d0;
}
MSABI bool insertAllActiveLooping(void *runtime) { return insertion->AllActiveLooping(runtime, *env); }
void setupActorLookup(ts::Oracle &o, uint64_t n, void *runtime) {
  const uint32_t count = uint32_t(n % 9), index = uint32_t(n % 8);
  const uint16_t generation = n % 3 == 0 ? 0 : uint16_t(1 + n % 0x7ff);
  const uint32_t id = (uint32_t(generation) << 20) | index | (n % 5 == 0 ? 0x80000000u : 0u);
  put(runtime, 0, id);
  put(state.actorPool.b, 0x1910, state.actors.data());
  put(state.actorPool.b, 0x192c, count);
  put(state.actors[index].b, 8, uint16_t(n % 11 == 0 ? generation ^ 1 : generation));
  put(o.exe.at(0xc0bec50), 0, state.actors.data());
  put(o.exe.at(0xc0bec6c), 0, count);
}
void setupTransitions(void *instance, uint32_t mode) {
  const uint16_t count = uint16_t(mode % 6);
  auto *table = static_cast<uint8_t *>(instance) + 0x4a0;
  put(instance, 0x1c, count);
  put(instance, 0x40, table);
  for (uint32_t j = 0; j != count; ++j) {
    put(table, j * 8, uint32_t(100 + j));
    put(table, j * 8 + 4, uint32_t(0x3e000000 + (mode & 0xffff)));
  }
}
void setupAdmission(void *runtime, void *instance, uint32_t mode) {
  const uint16_t previous = uint16_t(mode % 13), count = uint16_t((mode / 7) % 9);
  put(runtime, 0x20, state.variables.data());
  put(runtime, 0x28, previous);
  put(runtime, 0x2a, uint16_t(previous + (mode / 3) % 12));
  const uint32_t prefix = mode % 2 ? 0x80000000u : 0;
  for (uint32_t j = 0; j != previous; ++j) {
    put(state.variables.data(), j * 16, prefix + j * 4);
    state.variables[j * 16 + 6] = uint8_t(mode + j);
  }
  auto *blob = static_cast<uint8_t *>(instance) + 0x470;
  put(instance, 0x20, blob);
  put(instance, 0x28, blob);
  put(instance, 0x38, state.ramps.data());
  put(instance, 0x16, count);
  for (uint32_t j = 0; j != count; ++j) {
    auto *variable = blob + j * 12;
    //Keep duplicates adjacent and hashes unsigned-sorted.
    put(variable, 0, prefix + (mode / 9) % 3 + (j / 2) * 3);
    variable[8] = uint8_t((mode + j) % 2);
    variable[9] = uint8_t((mode + j) % 5);
    const uint16_t target = uint16_t((0x100 + j * 8) / 4) | uint16_t(mode % 3 == 0 ? 0x8000 : 0);
    if (variable[8] & 1) {
      const uint16_t list = uint16_t((0xe0 + j * 4) / 4);
      put(variable, 6, list);
      put(blob, size_t(list) * 4, target);
      put(blob, size_t(list) * 4 + 2, uint16_t(0));
    } else {
      put(variable, 6, target);
    }
  }
}
void insertions(ts::Oracle &o, ts::Checker &k) {
  patchCall(o, 0x28d000f, reinterpret_cast<const void *>(&ready));
  patchCall(o, 0x28d0038, reinterpret_cast<const void *>(&insertActor));
  patchCall(o, 0x28d0045, reinterpret_cast<const void *>(&insertTime));
  patchCall(o, 0x28d0068, reinterpret_cast<const void *>(&insertBlends));
  for (uint64_t site : {0x28d019au, 0x28d0299u, 0x28d0309u, 0x28d038cu, 0x28d0480u})
    patchCall(o, site, reinterpret_cast<const void *>(&lookup));
  patchCall(o, 0x28d0228, reinterpret_cast<const void *>(&insertAdmit));
  patchCall(o, 0x28d0251, reinterpret_cast<const void *>(&insertReturnSlot));
  patchCall(o, 0x28d02c0, reinterpret_cast<const void *>(&insertTransition));
  patchCall(o, 0x28d02e4, reinterpret_cast<const void *>(&blendIn));
  patchCall(o, 0x28d0326, reinterpret_cast<const void *>(&blendOut));
  patchCall(o, 0x28d034d, reinterpret_cast<const void *>(&insertRegister));
  patchCall(o, 0x28d04cb, reinterpret_cast<const void *>(&insertPrepare));
  patchCall(o, 0x28d0536, reinterpret_cast<const void *>(&insertClock));
  patchCall(o, 0x28d0548, reinterpret_cast<const void *>(&insertAllActiveLooping));
  patchCall(o, 0x28d1d69, reinterpret_cast<const void *>(&lookup));
  const auto native = o.fn<MSABI uint8_t (*)(void *, uint32_t *, void *, float, const void *)>(0x28cff60);
  Env services(o);
  InsertServices extra(services);
  env = &services;
  insertion = &extra;
  uint64_t returnedSlots = 0, initialClocks = 0, fullSlots = 0, successes = 0;
  constexpr uint32_t special[] = {0, 0x80000000, 1, 0x3f000000, 0x3f800000,
                                  0x7fc12345, 0x7f812345, 0x7f800000, 0xff800000};
  for (uint64_t n = 0; n != 40000; ++n) {
    fill(&state, sizeof state);
    auto *runtime = state.runtime.data();
    auto *in = state.allocated[0].data();
    const uint8_t baseLayer = uint8_t((n % 4) * 7);
    const bool suppliedOptions = n % 7 != 0;
    const uint16_t optionFlags = uint16_t((n >> 1) & 0x19);
    const uint8_t layer = uint8_t(baseLayer + (suppliedOptions && (optionFlags & 0x10) ? 23 : 0));
    put(runtime, 0x420, double(n) * .15);
    put(runtime, 0x48, state.slots.data());
    put(runtime, 0xe0, state.current[0].data());
    for (auto &table : state.current)
      table.fill(0);
    std::vector<uint8_t> layers{1, 20, 47};
    const bool existing = n % 2 == 0;
    if (existing)
      layers.push_back(layer);
    std::sort(layers.begin(), layers.end());
    layers.erase(std::unique(layers.begin(), layers.end()), layers.end());
    uint64_t presence = 0;
    uint32_t handle = 1;
    for (size_t j = 0; j != layers.size(); ++j) {
      auto *slot = state.slots[j].data();
      slot[0] = layers[j];
      slot[1] = slot[0] == layer ? uint8_t(n % 7) : 1;
      fullSlots += slot[0] == layer && slot[1] == 6;
      presence |= uint64_t(1) << slot[0];
      put(slot, 0x38, j + 1 == layers.size() ? nullptr : state.slots[j + 1].data());
      for (uint32_t q = 0; q != slot[1]; ++q) {
        put(slot, 4 + q * 4, handle);
        auto *old = state.instances[handle - 1].data();
        put(old, 0, uint32_t(100 + (n + q) % 7));
        put(old, 4, kActive | (q % 2 ? kBlendOut : kBlendIn));
        put(old, 0x1e, slot[0]);
        put(old, 0x404, special[(n + q) % std::size(special)]);
        put(old, 0x410, special[(n + 2 * q) % std::size(special)]);
        put(old, 0x42c, handle);
        setupTransitions(old, uint32_t(n + q));
        if (!q)
          for (auto &table : state.current)
            table[slot[0]] = handle;
        ++handle;
      }
      runtime[0x60 + slot[0]] = uint8_t(j);
    }
    put(runtime, 0x30, presence);
    put(runtime, 0x50, state.slots[0].data());
    for (size_t j = layers.size(); j != state.slots.size(); ++j)
      put(state.slots[j].data(), 0x38,
          j + 1 == state.slots.size() ? nullptr : state.slots[j + 1].data());
    put(runtime, 0x58, n % 29 == 0 ? nullptr : state.slots[layers.size()].data());
    put(in, 0, uint32_t(100 + n % 7));
    put(in, 4, random() & ~(kBlendIn | kBlendOut));
    put(in, 0x1e, baseLayer);
    put(in, 0x41c, special[(n + 1) % std::size(special)]);
    put(in, 0x420, special[(n + 2) % std::size(special)]);
    put(in, 0x428, special[(n + 3) % std::size(special)]);
    put(state.options.data(), 0, optionFlags);
    put(state.options.data(), 0x18, n % 3 ? uint64_t(0x71717171) : 0);
    put(state.options.data(), 0x20, n % 5 ? nullptr : state.instances[11].data() + 0x3d0);
    put(o.exe.at(0xc10e6e0), 0, double(n) * .1);
    setupActorLookup(o, n, runtime);
    const float blend = std::bit_cast<float>(special[n % std::size(special)]);
    const void *options = suppliedOptions ? state.options.data() : nullptr;
    extra.nativeAdmission = n >= 20000;
    extra.nativePreparation = extra.nativeAdmission;
    if (extra.nativeAdmission)
      setupAdmission(runtime, in, uint32_t(n));
    const State before = state;
    services.reset(uint32_t(n));
    services.insertionRoot = true;
    uint32_t result = 0x18718718;
    const uint8_t allocated = native(runtime, &result, in, blend, options);
    const State expected = state;
    const auto events = services.events;
    for (const auto &event : events) {
      returnedSlots += event.kind == 24;
      initialClocks += event.kind == 28;
    }
    successes += result == 30;
    state = before;
    services.reset(uint32_t(n), false);
    services.insertionRoot = true;
    uint32_t portResult = 0x18718718;
    const bool portAllocated = InsertNativeInstance(runtime, &portResult, in, blend, options, services, extra);
    k.eq_u32(portAllocated, allocated, "native insert new-slot result", n);
    k.eq_u32(portResult, result, "native insert registry/error handle", n);
    k.eq_bytes({reinterpret_cast<const uint8_t *>(&state), sizeof state},
               {reinterpret_cast<const uint8_t *>(&expected), sizeof expected},
               "native insert runtime/slots/instances/current/options", n);
    k.eq_bytes({reinterpret_cast<const uint8_t *>(services.events.data()),
                services.events.size() * sizeof(Event)},
               {reinterpret_cast<const uint8_t *>(events.data()), events.size() * sizeof(Event)},
               "native insert service order/args", n);
  }
  std::printf("native insertion 40000 cases (20000 original variable admissions)/%llu successes/%llu full slots/%llu "
              "returned new slots/%llu initial clocks\n",
              (unsigned long long)successes, (unsigned long long)fullSlots,
              (unsigned long long)returnedSlots, (unsigned long long)initialClocks);
}
void composedBindings(ts::Oracle &o, ts::Checker &k) {
  const auto native = o.fn<MSABI void (*)(void *)>(0x28d2b60);
  const auto fingerprint = o.fn<MSABI void (*)(void *)>(0x28f3a60);
  Env services(o);
  InsertServices extra(services);
  env = &services;
  insertion = &extra;
  fullInsertion = &extra;
  uint64_t children = 0, clocks = 0;
  for (uint64_t n = 0; n != 5000; ++n) {
    fill(&state, sizeof state);
    auto *runtime = state.runtime.data();
    put(runtime, 0x48, state.slots.data());
    put(runtime, 0x50, state.slots[0].data());
    put(runtime, 0x58, state.slots[3].data());
    put(runtime, 0xe0, state.current[0].data());
    put(runtime, 0x30, uint64_t(1) | 2 | (uint64_t(1) << 23));
    put(runtime, 0x420, double(n) * .15);
    put(runtime, 0xe8, uint16_t(0));
    put(runtime, 0xea, uint16_t(1));
    put(runtime, 0xf4, uint64_t(1) | (uint64_t(n) << 32));
    fingerprint(runtime + 0xe8);
    put(runtime, 0x3fc, get<uint32_t>(runtime, 0xec) ^ 0x714237);
    for (auto &table : state.current)
      table.fill(0);
    uint32_t handle = 1;
    for (uint8_t j = 0; j != 3; ++j) {
      const uint8_t layer = j == 2 ? 23 : j;
      auto *slot = state.slots[j].data();
      slot[0] = layer;
      slot[1] = j ? 2 : uint8_t(2 + 2 * (n % 3));
      runtime[0x60 + layer] = j;
      put(slot, 0x38, j == 2 ? nullptr : state.slots[j + 1].data());
      for (uint32_t q = 0; q != slot[1]; ++q) {
        put(slot, 4 + 4 * q, handle);
        auto *in = state.instances[handle - 1].data();
        put(in, 0, uint32_t(100 + q));
        put(in, 4, kActive | 0x4000000u | (q ? kBlendOut : 0u));
        put(in, 0xe, uint16_t(0x100));
        put(in, 0x14, uint16_t(0));
        put(in, 0x1e, layer);
        put(in, 0x20, in + 0x470);
        put(in, 0x28, in + 0x480);
        put(in, 0x30, in + 0x490);
        put(in, 0x40, in + 0x4a0);
        put(in, 0x50, runtime + 0xe8);
        put(in, 0x36c, uint8_t(1));
        put(in, 0x370, uint64_t(1) | (uint64_t(7 + q) << 32));
        put(in, 0x378, uint64_t(-1));
        put(in, 0x3c8, uint32_t(n + handle + 1));
        put(in, 0x3e4, uint32_t(1));
        put(in, 0x404, 1.0f);
        put(in, 0x408, 1.0f);
        put(in, 0x40c, .25f);
        put(in, 0x410, .5f);
        put(in, 0x414, 1.0f);
        put(in, 0x418, 1.0f);
        put(in, 0x41c, .25f);
        put(in, 0x420, .25f);
        put(in, 0x424, .25f);
        put(in, 0x428, .25f);
        put(in, 0x42c, handle);
        setupTransitions(in, uint32_t(n + q));
        if (!q)
          for (auto &table : state.current)
            table[layer] = handle;
        ++handle;
      }
    }
    for (uint32_t j = 3; j != state.slots.size(); ++j)
      put(state.slots[j].data(), 0x38, j == 5 ? nullptr : state.slots[j + 1].data());
    put(o.exe.at(0xc10e6e0), 0, double(n) * .1);
    setupActorLookup(o, n, runtime);
    const State before = state;
    services.reset(uint32_t(n));
    native(runtime);
    const State expected = state;
    const auto events = services.events;
    const auto allocations = services.allocations;
    for (const auto &event : events) {
      children += event.kind == 26;
      clocks += event.kind == 28;
    }
    state = before;
    services.reset(uint32_t(n), false);
    RefreshNativeBindings(runtime, services);
    k.eq_bytes({reinterpret_cast<const uint8_t *>(&state), sizeof state},
               {reinterpret_cast<const uint8_t *>(&expected), sizeof expected},
               "binding composed with complete native insertion/whole state", n);
    k.eq_u32(services.allocations, allocations, "composed binding allocation count", n);
    k.eq_bytes({reinterpret_cast<const uint8_t *>(services.events.data()),
                services.events.size() * sizeof(Event)},
               {reinterpret_cast<const uint8_t *>(events.data()), events.size() * sizeof(Event)},
               "binding/insertion service order/args", n);
  }
  std::printf("native composed binding 5000 cases/%llu registration calls/%llu initial clocks\n",
              (unsigned long long)children, (unsigned long long)clocks);
  fullInsertion = nullptr;
}
void actorTimes(ts::Oracle &o, ts::Checker &k) {
  const auto native = o.fn<MSABI double (*)(const void *)>(0x28a5340);
  constexpr uint64_t doubles[] = {0, 0x8000000000000000, 1, 0x000fffffffffffff,
      0x0010000000000000, 0x3ff0000000000000, 0x7ff0000000000000,
      0xfff0000000000000, 0x7ff812345678abcd, 0x7ff012345678abcd};
  constexpr uint32_t floats[] = {0, 0x80000000, 1, 0x007fffff, 0x00800000,
      0x3f800000, 0x7f800000, 0xff800000, 0x7fc12345, 0x7f812345};
  uint64_t frame = 0;
  for (const uint32_t mode : {0x1f80u, 0x1fc0u, 0x9f80u, 0x9fc0u}) {
    simd::setcsr(mode);
    for (uint64_t n = 0; n != 25000; ++n) {
      msm2::actor::Actor actor;
      fill(actor.b, sizeof actor.b);
      const auto word = [&] { return (uint64_t(random()) << 32) | random(); };
      const uint64_t clock = n % 2 ? word() : doubles[n % std::size(doubles)];
      put(actor.b, 0x90, n % 3 ? random() : floats[(n / 3) % std::size(floats)]);
      put(actor.b, 0x98, n % 5 ? word() : doubles[(n / 5) % std::size(doubles)]);
      put(actor.b, 0xa0, n % 7 ? word() : doubles[(n / 7) % std::size(doubles)]);
      put(o.exe.at(0xc10e6e0), 0, clock);
      const auto before = actor;
      const double expected = native(actor.b);
      const double actual = msm2::actor::Time(actor, std::bit_cast<double>(clock));
      k.eq_bytes({reinterpret_cast<const uint8_t *>(&actual), sizeof actual},
                 {reinterpret_cast<const uint8_t *>(&expected), sizeof expected},
                 "native actor scaled-clock raw-double result", frame);
      k.eq_bytes({actor.b, sizeof actor.b}, {before.b, sizeof before.b},
                 "actor clock leaves borrowed actor bytes unchanged", frame++);
    }
  }
  ts::set_game_mxcsr();
}
void admissions(ts::Oracle &o, ts::Checker &k) {
  const auto native = o.fn<MSABI bool (*)(void *, void *, uint32_t)>(0x28d1060);
  Env services(o);
  InsertServices extra(services);
  uint64_t failures = 0, noBindings = 0;
  for (uint64_t n = 0; n != 40000; ++n) {
    fill(&state, sizeof state);
    auto *runtime = state.runtime.data();
    auto *instance = state.instances[0].data();
    setupAdmission(runtime, instance, uint32_t(n));
    const State before = state;
    const bool expected = native(runtime, instance, 0);
    const State expectedState = state;
    state = before;
    const bool actual = extra.InsertionEnv::Admit(runtime, instance);
    failures += !expected;
    noBindings += !get<uint16_t>(instance, 0x16);
    k.eq_u32(actual, expected, "native admission fixed-capacity result", n);
    k.eq_bytes({reinterpret_cast<const uint8_t *>(&state), sizeof state},
               {reinterpret_cast<const uint8_t *>(&expectedState), sizeof expectedState},
               "native variable admission/cache sort/refcount/partial failure", n);
  }
  std::printf("native variable admission 40000 cases/%llu capacity failures/%llu no-bindings gates\n",
              (unsigned long long)failures, (unsigned long long)noBindings);
}
void variableWrites(ts::Oracle &o, ts::Checker &k) {
  const auto native = o.fn<MSABI bool (*)(void *, const void *, const void *, uint8_t)>(0x28d9be0);
  const auto nativePrepare = o.fn<MSABI void (*)(void *, void *, uint32_t)>(0x28d4ac0);
  const auto nativeAdmit = o.fn<MSABI bool (*)(void *, void *, uint32_t)>(0x28d1060);
  Env services(o);
  InsertServices extra(services);
  uint64_t changes = 0, rampTargets = 0, sourceAliases = 0;
  for (uint64_t n = 0; n != 100000; ++n) {
    fill(&state, sizeof state);
    auto *instance = state.instances[0].data();
    auto *blob = instance + 0x470;
    auto *entry = blob + 0x10;
    put(instance, 0x20, blob);
    put(instance, 0x38, state.ramps.data());
    put(instance, 4, (random() & ~kFrozen) | (n % 11 == 0 ? kFrozen : 0u));
    entry[8] = uint8_t((n % 2) | (n % 13 == 0 ? 0x80 : 0));
    auto *list = blob + 0xe0;
    const uint16_t count = uint16_t(n % 7);
    for (uint16_t j = 0; j != count; ++j) {
      const bool ramp = (n + j) % 3 == 0;
      rampTargets += ramp;
      const uint16_t target = uint16_t((0x100 + (j % 3) * 8) / 4) | uint16_t(ramp ? 0x8000 : 0);
      put(list, j * 2, target);
    }
    put(list, count * 2, uint16_t(0));
    put(entry, 6, entry[8] & 1 ? uint16_t(0xe0 / 4) : get<uint16_t>(list, 0));
    const uint8_t kind = uint8_t(n % 7);
    const void *value = n % 5 == 0 ? static_cast<void *>(blob + 0x100)
                      : n % 7 == 0 ? static_cast<void *>(blob + 0xfc)
                      : n % 3 == 0 ? static_cast<void *>(state.ramps.data() + 0x100)
                                  : static_cast<void *>(state.variables.data() + 8);
    sourceAliases += n % 5 == 0 || n % 7 == 0 || n % 3 == 0;
    const State before = state;
    const bool expected = native(instance, entry, value, kind);
    const State expectedState = state;
    state = before;
    const bool actual = WriteNativeVariable(instance, entry, value, kind);
    changes += expected;
    k.eq_u32(actual, expected, "native variable writer changed/disabled/frozen result", n);
    k.eq_bytes({reinterpret_cast<const uint8_t *>(&state), sizeof state},
               {reinterpret_cast<const uint8_t *>(&expectedState), sizeof expectedState},
               "native variable writer scalar/vector/ramp/list/alias/dirty bytes", n);
  }
  for (uint64_t n = 0; n != 40000; ++n) {
    fill(&state, sizeof state);
    auto *runtime = state.runtime.data();
    auto *instance = state.instances[0].data();
    setupAdmission(runtime, instance, uint32_t(n));
    nativeAdmit(runtime, instance, 0);
    put(instance, 4, (random() & ~kFrozen) | (n % 11 == 0 ? kFrozen : 0u));
    put(instance, 0x3e4, uint32_t(n % 4));
    const uint16_t count = get<uint16_t>(runtime, 0x28);
    for (uint32_t j = 0; j != count; ++j)
      state.variables[j * 16 + 5] = uint8_t((n + j) % 16);
    auto *variables = get<uint8_t *>(instance, 0x28);
    for (uint32_t j = 0; j != get<uint16_t>(instance, 0x16); ++j)
      if ((n + j) % 13 == 0)
        variables[j * 12 + 8] |= 0x80;
    const State before = state;
    nativePrepare(runtime, instance, 0);
    const State expected = state;
    state = before;
    extra.InsertionEnv::Prepare(runtime, instance);
    k.eq_bytes({reinterpret_cast<const uint8_t *>(&state), sizeof state},
               {reinterpret_cast<const uint8_t *>(&expected), sizeof expected},
               "native Prepare sorted-match/update gates/actual variable writer", n);
  }
  std::printf("native variable writer 100000 cases/%llu changes/%llu ramp targets/%llu aliased sources; Prepare 40000 cases\n",
              (unsigned long long)changes, (unsigned long long)rampTargets, (unsigned long long)sourceAliases);
}
void instanceLookups(ts::Oracle &o, ts::Checker &k) {
  const auto native = o.fn<MSABI void *(*)(const void *, uint32_t)>(0x28b6720);
  std::array<uint8_t, 0x2a8> registry;
  std::vector<std::array<uint8_t, 16>> slots(0x4000);
  fill(registry.data(), registry.size());
  fill(slots.data(), slots.size() * sizeof slots[0]);
  put(registry.data(), 0x2a0, slots.data());
  for (size_t j = 0; j != slots.size(); ++j) {
    put(slots[j].data(), 0, j % 11 ? uint64_t(random()) << 32 | random() : 0);
    put(slots[j].data(), 0xa, uint16_t(random()));
  }
  const auto savedRegistry = registry;
  const auto savedSlots = slots;
  uint64_t resolved = 0, bit30Aliases = 0;
  for (uint64_t n = 0; n != 500000; ++n) {
    const uint32_t index = random() & 0x3fff;
    uint32_t handle = (uint32_t(get<uint16_t>(slots[index].data(), 0xa)) << 14) | index;
    switch (n % 7) {
      case 0: handle = 0; break;
      case 1: handle |= 0x80000000; break;
      case 2: handle ^= 1u << 14; break;
      case 3: handle |= 0x40000000; ++bit30Aliases; break;
      case 4: handle = random(); break;
    }
    const void *owner = n % 7 < 2 ? nullptr : registry.data();
    const void *expected = native(owner, handle);
    const void *actual = LookupNativeInstance(owner, handle);
    resolved += expected != nullptr;
    k.eq_bytes({reinterpret_cast<const uint8_t *>(&actual), sizeof actual},
               {reinterpret_cast<const uint8_t *>(&expected), sizeof expected},
               "native instance lookup/index14/generation16/sign/bit30/null", n);
    if (n % 1024 == 1023 || n + 1 == 500000) {
      k.eq_bytes(registry, savedRegistry, "instance lookup leaves borrowed registry untouched", n);
      k.eq_bytes({reinterpret_cast<const uint8_t *>(slots.data()), slots.size() * sizeof slots[0]},
                 {reinterpret_cast<const uint8_t *>(savedSlots.data()), savedSlots.size() * sizeof savedSlots[0]},
                 "instance lookup leaves full borrowed table untouched", n);
    }
  }
  std::printf("native instance registry 500000 lookups/%llu resolved/%llu bit30-alias handles\n",
              (unsigned long long)resolved, (unsigned long long)bit30Aliases);
}
void insertionLeaves(ts::Oracle &o, ts::Checker &k) {
  const auto nativeReturn = o.fn<MSABI void (*)(void *, void *)>(0x28d20a0);
  const auto nativeTransition = o.fn<MSABI const void *(*)(void *, uint32_t)>(0x28d7da0);
  const auto nativeMode = o.fn<MSABI bool (*)(void *)>(0x28d1d20);
  patchCall(o, 0x28d1d69, reinterpret_cast<const void *>(&lookup));
  Env services(o);
  InsertServices extra(services);
  env = &services;
  for (uint64_t n = 0; n != 20000; ++n) {
    fill(&state, sizeof state);
    auto *runtime = state.runtime.data();
    const uint32_t count = 1 + uint32_t(n % state.slots.size());
    uint64_t presence = 0;
    for (uint32_t j = 0; j != count; ++j) {
      auto *slot = state.slots[j].data();
      slot[0] = uint8_t((10 * j + n % 10) & 63);
      presence |= uint64_t(1) << slot[0];
      put(slot, 0x38, j + 1 == count ? nullptr : state.slots[j + 1].data());
    }
    put(runtime, 0x50, state.slots[0].data());
    put(runtime, 0x58, count == state.slots.size() ? nullptr : state.slots[count].data());
    put(runtime, 0x30, presence);
    put(runtime, 0xe0, state.current[0].data());
    auto *slot = state.slots[(n / 6) % count].data();
    const State before = state;
    nativeReturn(runtime, slot);
    const State expected = state;
    state = before;
    extra.InsertionEnv::ReturnSlot(runtime, slot);
    k.eq_bytes({reinterpret_cast<const uint8_t *>(&state), sizeof state},
               {reinterpret_cast<const uint8_t *>(&expected), sizeof expected},
               "native slot return/current/index/presence/unwritten bytes", n);
  }
  for (uint64_t n = 0; n != 30000; ++n) {
    std::array<uint8_t, 0x470> instance;
    std::array<std::array<uint32_t, 2>, 128> table;
    fill(instance.data(), instance.size());
    fill(table.data(), sizeof table);
    const uint16_t count = uint16_t(n % (table.size() + 1));
    put(instance.data(), 0x1c, count);
    put(instance.data(), 0x40, table.data());
    for (uint32_t j = 0; j != count; ++j)
      table[j][0] = uint32_t(n % 2 ? 0x80000000u + j / 2 : j / 2);
    const uint32_t key = n % 5 == 0 ? 0xffffffffu
                       : n % 3 == 0 ? random()
                       : (n % 2 ? 0x80000000u : 0u) + uint32_t(n / 5) % 65;
    const auto savedInstance = instance;
    const auto savedTable = table;
    const void *expected = nativeTransition(instance.data(), key);
    const void *actual = extra.InsertionEnv::Transition(instance.data(), key);
    k.eq_bytes({reinterpret_cast<const uint8_t *>(&actual), sizeof actual},
               {reinterpret_cast<const uint8_t *>(&expected), sizeof expected},
               "native unsigned transition lookup/midpoint duplicates", n);
    k.eq_bytes(instance, savedInstance, "transition lookup leaves instance untouched", n);
    k.eq_bytes({reinterpret_cast<const uint8_t *>(table.data()), sizeof table},
               {reinterpret_cast<const uint8_t *>(savedTable.data()), sizeof savedTable},
               "transition lookup leaves table untouched", n);
  }
  uint64_t marked = 0, empty = 0;
  for (uint64_t n = 0; n != 20000; ++n) {
    fill(&state, sizeof state);
    auto *runtime = state.runtime.data();
    put(runtime, 0x50, n % 7 == 0 ? nullptr : state.slots[0].data());
    for (uint32_t j = 0; j != state.slots.size(); ++j) {
      auto *slot = state.slots[j].data();
      slot[1] = uint8_t((n + j) % 7);
      put(slot, 0x38, j + 1 == state.slots.size() ? nullptr : state.slots[j + 1].data());
      for (uint32_t q = 0; q != slot[1]; ++q)
        put(slot, 4 + 4 * q, uint32_t((n + 2 * j + q) % 15));
    }
    for (uint32_t j = 0; j != state.instances.size(); ++j) {
      uint32_t flags = random() & ~(kActive | 4u);
      if (n % 11 && (n % 3 || j % 2))
        flags |= kActive;
      if (n % 2 || j % 3)
        flags |= 4;
      put(state.instances[j].data(), 4, flags);
    }
    const State before = state;
    services.reset(uint32_t(n));
    services.queryMutations = n % 5 == 0;
    const bool expected = nativeMode(runtime);
    const State expectedState = state;
    const auto events = services.events;
    state = before;
    services.reset(uint32_t(n), false);
    services.queryMutations = n % 5 == 0;
    const bool actual = extra.InsertionEnv::AllActiveLooping(runtime, services);
    marked += expected;
    empty += events.empty();
    k.eq_u32(actual, expected, "native active mode ignores null/inactive and requires all marked", n);
    k.eq_bytes({reinterpret_cast<const uint8_t *>(&state), sizeof state},
               {reinterpret_cast<const uint8_t *>(&expectedState), sizeof expectedState},
               "native active mode holds count/reads live next link", n);
    k.eq_bytes({reinterpret_cast<const uint8_t *>(services.events.data()), services.events.size() * sizeof(Event)},
               {reinterpret_cast<const uint8_t *>(events.data()), events.size() * sizeof(Event)},
               "native active mode registry lookup order", n);
  }
  std::printf("native insertion helpers 20000 slot returns/30000 transitions/20000 active queries/%llu all marked/%llu no lookups\n",
              (unsigned long long)marked, (unsigned long long)empty);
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
  blends(o, k);
  blendClocks(o, k);
  pinnedTags(o, k);
  lifecycle(o, k);
  actorTimes(o, k);
  insertionLeaves(o, k);
  admissions(o, k);
  variableWrites(o, k);
  instanceLookups(o, k);
  insertions(o, k);
  composedBindings(o, k);
  return k.report();
}
