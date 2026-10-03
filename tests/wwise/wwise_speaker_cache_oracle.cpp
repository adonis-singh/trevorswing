// Complete native device cache lookups/growth/templates versus typed ports; only pool0 and lock OS services controlled.
#include "msm2/wwise_panner.h"
#include "oracle.h"
#include "tse/simd.h"
#include <array>
#include <bit>
#include <cstdio>
#include <cstring>
#include <map>
#include <random>
#include <vector>

#define MSABI __attribute__((ms_abi))
using namespace msm2::wwise;
namespace {
alignas(16) std::array<uint8_t, 0x20000> arena;
struct Call {
  uint32_t kind;
  uint64_t prior, bytes;
  uint32_t alignment;
  bool operator==(const Call&) const = default;
};
uint64_t Offset(const void* ptr) { return ptr ? uint64_t(static_cast<const uint8_t*>(ptr) - arena.data()) + 1 : 0; }
struct Memory {
  uint32_t used = 0, failAt = 0, attempts = 0;
  std::map<void*, uint64_t> live;
  std::vector<Call> calls;
  size_t bad = 0;
};
struct Env : SpeakerCacheEnv {
  Memory memory;
  void* device;
  void* Alloc(uint32_t kind, void* prior, uint64_t bytes, uint32_t alignment) {
    memory.calls.push_back({kind, Offset(prior), bytes, alignment});
    ++memory.attempts;
    if (memory.failAt == memory.attempts) return nullptr;
    const uint32_t at = (memory.used + 15) & ~15u;
    if (bytes > arena.size() - at) { ++memory.bad; return nullptr; }
    auto* out = arena.data() + at;
    if (prior) {
      const auto found = memory.live.find(prior);
      if (found == memory.live.end()) ++memory.bad;
      else {
        std::memcpy(out, prior, std::min(bytes, found->second));
        memory.live.erase(found);
      }
    }
    memory.used = at + uint32_t(bytes);
    memory.live[out] = bytes;
    return out;
  }
  void* Allocate(uint64_t bytes) override { return Alloc(0, nullptr, bytes, 0); }
  void* ReallocateUnaligned(void* ptr, uint64_t bytes) override { return Alloc(1, ptr, bytes, 0); }
  PanVector* Reallocate(PanVector* ptr, uint64_t bytes, uint32_t alignment) override {
    return static_cast<PanVector*>(Alloc(2, ptr, bytes, alignment));
  }
  void Free(void* ptr) override {
    memory.calls.push_back({3, Offset(ptr), 0, 0});
    memory.bad += memory.live.erase(ptr) != 1;
  }
  void Lock(SpeakerCacheKind kind) override { memory.calls.push_back({4, uint64_t(kind), 0, 0}); }
  void Unlock(SpeakerCacheKind kind) override { memory.calls.push_back({5, uint64_t(kind), 0, 0}); }
} env;
MSABI void* Allocate(uint32_t pool, uint64_t bytes) { env.memory.bad += pool != 0; return env.Allocate(bytes); }
MSABI void* Reallocate(uint32_t pool, void* prior, uint64_t bytes) { env.memory.bad += pool != 0; return env.ReallocateUnaligned(prior, bytes); }
MSABI void* Aligned(uint32_t pool, void* prior, uint64_t bytes, uint32_t alignment) { env.memory.bad += pool != 0; return env.Reallocate(static_cast<PanVector*>(prior), bytes, alignment); }
MSABI void Free(uint32_t pool, void* ptr) { env.memory.bad += pool != 0; env.Free(ptr); }
SpeakerCacheKind Kind(const void* ptr) {
  const auto offset = static_cast<const uint8_t*>(ptr) - static_cast<const uint8_t*>(env.device);
  env.memory.bad += offset != 0x38 && offset != 0x60;
  return offset == 0x38 ? SpeakerCacheKind::Pairs : SpeakerCacheKind::Spread;
}
MSABI void Enter(const void* ptr) { env.Lock(Kind(ptr)); }
MSABI void Leave(const void* ptr) { env.Unlock(Kind(ptr)); }
}
int main() {
  auto& o = ts::Oracle::get();
  o.exe.patch_jump(0x4cec980, (const void*)&Allocate);
  o.exe.patch_jump(0x4cec990, (const void*)&Reallocate);
  o.exe.patch_jump(0x4cec9a0, (const void*)&Aligned);
  o.exe.patch_jump(0x4cec920, (const void*)&Free);
  o.exe.set_import("kernel32.dll!EnterCriticalSection", (const void*)&Enter);
  o.exe.set_import("kernel32.dll!LeaveCriticalSection", (const void*)&Leave);
  o.exe.set_import("vcruntime140.dll!memmove", o.crt<const void*>("memmove"));
  const auto pairs = o.fn<MSABI const PanVector* (*)(void*, uint32_t)>(0x4dc4ac0);
  const auto spread = o.fn<MSABI const SpreadSampleBuffer* (*)(void*, uint32_t, uint8_t)>(0x4dc7bf0);
  std::mt19937 rng(0x4dc4ac0);
  constexpr uint32_t masks[] = {3,7,0x603,0x607,0x633,0x637};
  const auto real = [&](float low, float high) { return std::uniform_real_distribution<float>(low, high)(rng); };
  size_t checks = 0, bad = 0, calls = 0, misses = 0;
  const auto check = [&](bool equal, unsigned scene, unsigned step, const char* label) {
    ++checks;
    if (!equal && bad++ < 12) std::printf("scene%u step%u %s differs\n", scene, step, label);
  };
  const auto oldCsr = simd::getcsr();
  for (unsigned mode = 0; mode < 2; ++mode) {
    simd::setcsr(mode ? 0x9fc0 : 0x1f80);
    for (unsigned scene = 0; scene < 1000; ++scene) {
      for (auto& value : arena) value = uint8_t(rng());
      SpeakerCacheState state{};
      std::array<uint8_t, 0xa0> device{};
      env.memory = {};
      env.device = device.data();
      for (unsigned step = 0; step < 32; ++step) {
        state.density = real(0, 16);
        for (auto& angle : state.angles) angle = real(0.2f, 3);
        const float* angles = state.angles.data();
        std::memcpy(device.data() + 0x88, &state.density, 4);
        std::memcpy(device.data() + 0x90, &angles, 8);
        env.memory.failAt = rng() % 4 ? 0 : 1 + rng() % 2;
        env.memory.attempts = 0;
        env.memory.calls.clear();
        const auto beforeMemory = env.memory;
        const auto beforeHeap = arena;
        const uint32_t count = 1 + rng() % 7;
        const bool pairRequest = step % 3 == 0;
        const bool threeD = rng() % 2;
        const uint32_t pairCount = 2 + rng() % 6;
        const uint32_t config = 0x100 | pairCount | (masks[pairCount - 2] << 12);
        const PanVector* expectedData;
        uint32_t expectedCount;
        if (pairRequest) {
          expectedData = pairs(device.data(), config);
          expectedCount = expectedData ? (pairCount < 4 ? pairCount + 2 : pairCount) : 0;
        } else {
          const auto* result = spread(device.data(), count, uint8_t(threeD));
          expectedData = result ? result->data : nullptr;
          expectedCount = result ? result->count : 0;
        }
        const auto expectedHeap = arena;
        const auto expectedMemory = env.memory;
        arena = beforeHeap;
        env.memory = beforeMemory;
        const auto actual = pairRequest ? GetHorizontalPairs(state, config, env) : GetSpreadSamples(state, count, threeD, env);
        calls += expectedMemory.calls.size();
        misses += expectedData == nullptr;
        check(actual.data() == expectedData && actual.size() == expectedCount, scene, step, "returned cache storage");
        check(std::memcmp(device.data(), &state.pairs, 16) == 0 && std::memcmp(device.data() + 0x10, &state.spreads, 16) == 0, scene, step, "cache headers");
        check(arena == expectedHeap, scene, step, "all allocated/retained/released bytes");
        check(env.memory.calls == expectedMemory.calls && env.memory.live == expectedMemory.live && env.memory.used == expectedMemory.used, scene, step, "lock/allocator calls and ownership");
        check(env.memory.bad == 0 && expectedMemory.bad == 0, scene, step, "boundary identities");
      }
    }
  }
  simd::setcsr(oldCsr);
  std::printf("wwise-speaker-cache:64000 retained lookups/%zu service calls/%zu misses/%zu checks/%zu mismatches\n", calls, misses, checks, bad);
  return bad ? 1 : 0;
}
