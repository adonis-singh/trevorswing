// Whole original 312af80 (including unpatched 312b8b0) vs the common pool
// bitmap implementation. Borrowed three-level storage is retained between calls.
#include <algorithm>
#include <array>
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/bitmap.h"
#include "oracle.h"
#define MSABI __attribute__((ms_abi))
namespace {
template<class T> T get(const void* p, size_t off) {
  T v;
  std::memcpy(&v, static_cast<const uint8_t*>(p) + off, sizeof v);
  return v;
}
template<class T> void put(void* p, size_t off, T v) {
  std::memcpy(static_cast<uint8_t*>(p) + off, &v, sizeof v);
}
uint32_t seed = 0x312af80;
uint32_t random32() {
  seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5;
  return seed;
}
uint64_t random64() { return (uint64_t(random32()) << 32) | random32(); }
struct Fixture {
  alignas(16) std::array<uint8_t, 64> header;
  std::vector<uint64_t> words;
  size_t top, middle, leaf, leafCount;
  void init(uint32_t cap, uint32_t mode) {
    const size_t nLeaf = (size_t(cap) + 63) / 64,
                 nMiddle = (nLeaf + 63) / 64, nTop = (nMiddle + 63) / 64;
    top = 4; middle = top + nTop + 4; leaf = middle + nMiddle + 4;
    leafCount = nLeaf;
    words.resize(leaf + nLeaf + 128); // Guarded padding also covers stale full-summary inputs.
    for (auto& w : words) w = random64();
    for (auto& b : header) b = uint8_t(random32());
    std::fill_n(words.begin() + top, nTop, UINT64_MAX);
    std::fill_n(words.begin() + middle, nMiddle, UINT64_MAX);
    uint32_t count = 0;
    for (size_t j = 0; j < nLeaf; ++j) {
      uint64_t w = mode % 5 == 0 ? 0 : mode % 5 == 1 ? UINT64_MAX
                  : mode % 5 == 2 ? UINT64_MAX ^ (uint64_t(1) << (random32() & 63))
                  : mode % 5 == 3 ? random64() : UINT64_MAX;
      if (mode % 5 == 4 && j == (mode * 977ull) % nLeaf)
        w ^= uint64_t(1) << (random32() & 63);
      const uint32_t used = uint32_t(std::min<size_t>(64, cap - j * 64));
      const uint64_t valid = used == 64 ? UINT64_MAX : UINT64_MAX << (64 - used);
      count += uint32_t(std::popcount(w & valid));
      w |= ~valid;
      words[leaf + j] = w;
      if (w != UINT64_MAX) words[middle + j / 64] &= ~(uint64_t(1) << (63 - j % 64));
    }
    for (size_t j = 0; j < nMiddle; ++j)
      if (words[middle + j] != UINT64_MAX) words[top + j / 64] &= ~(uint64_t(1) << (63 - j % 64));
    put(header.data(), 0, words.data() + top);
    put(header.data(), 8, words.data() + middle);
    put(header.data(), 0x10, words.data() + leaf);
    put(header.data(), 0x18, cap);
    put(header.data(), 0x1c, count);
    put(header.data(), 0x20, random32());
    put(header.data(), 0x24, random32());
  }
} fixture;
uint64_t checks = 0, allocations = 0, exhausted = 0, summaries = 0,
         aliasCases = 0, guarded = 0, chains = 0, topChanges = 0, middleChanges = 0;
template<class Native, class Port> uint32_t compare(Native native, Port port, const char* kind) {
  const auto beforeHeader = fixture.header;
  const auto beforeWords = fixture.words;
  const uint32_t expected = native();
  const auto nativeHeader = fixture.header;
  const auto nativeWords = fixture.words;
  fixture.header = beforeHeader;
  std::copy(beforeWords.begin(), beforeWords.end(), fixture.words.begin());
  const uint32_t actual = port();
  checks += 3;
  if (expected != actual || nativeHeader != fixture.header || nativeWords != fixture.words) {
    std::fprintf(stderr, "bitmap %s FAIL check=%llu expected=%08x actual=%08x cap=%u count=%u\n",
                 kind, (unsigned long long)checks, expected, actual,
                 get<uint32_t>(beforeHeader.data(), 0x18), get<uint32_t>(beforeHeader.data(), 0x1c));
    for (size_t j = 0; j != fixture.words.size(); ++j)
      if (fixture.words[j] != nativeWords[j]) {
        std::fprintf(stderr, "first word %zu native=%016llx port=%016llx\n", j,
                     (unsigned long long)nativeWords[j], (unsigned long long)fixture.words[j]); break;
      }
    std::exit(1);
  }
  topChanges += beforeWords[fixture.top] != nativeWords[fixture.top];
  middleChanges += beforeWords[fixture.middle] != nativeWords[fixture.middle];
  return actual;
}
}  // namespace
int main() {
  auto& oracle = ts::Oracle::get();
  auto nativeAllocate = oracle.fn<MSABI uint32_t (*)(void*)>(0x312af80);
  auto nativeSummary = oracle.fn<MSABI void (*)(void*, int32_t)>(0x312b8b0);
  auto allocate = [&] {
    const auto r = compare([&] { return nativeAllocate(fixture.header.data()); },
                           [&] { return msm2::bitmap::Allocate(fixture.header.data()); }, "allocate");
    r == UINT32_MAX ? ++exhausted : ++allocations;
    return r;
  };
  auto summary = [&](int32_t word) {
    compare([&] { nativeSummary(fixture.header.data(), word); return 0; },
            [&] { msm2::bitmap::UpdateSummary(fixture.header.data(), word); return 0; }, "summary");
    ++summaries;
  };
  constexpr uint32_t capacities[] = {0, 1, 31, 32, 33, 63, 64, 65, 127, 128, 129,
                                     4095, 4096, 4097, 112640, 262143, 262144, 262145, 524288, 524289};
  for (uint32_t trial = 0; trial != 40000; ++trial) {
    const uint32_t cap = capacities[trial % std::size(capacities)];
    fixture.init(cap, trial / std::size(capacities));
    ++chains;
    for (int j = 0; j != 8; ++j) allocate();
    summary(-1);
    summary(int32_t((cap + 63) / 64));
    guarded += 2;
    if (cap) {
      const int32_t word = int32_t(random32() % fixture.leafCount);
      // Direct propagation: both partial and newly-full words, including second
      // top-word groups. The untouched leaf and guard padding are compared too.
      summary(word);
      fixture.words[fixture.leaf + size_t(word)] = UINT64_MAX;
      summary(word);
    }
  }
  // Complete exhaustion chains cross the 64/4096-bit summary boundaries.
  for (uint32_t cap : {65u, 4097u, 112640u, 262145u}) {
    fixture.init(cap, 1);
    const uint32_t first = cap > 64 ? cap - 64 : 0;
    for (uint32_t j = first; j < cap; ++j)
      fixture.words[fixture.leaf + j / 64] &= ~(uint64_t(1) << (63 - j % 64));
    for (uint32_t j = first / 64; j <= (cap - 1) / 64; ++j) {
      fixture.words[fixture.middle + j / 64] &= ~(uint64_t(1) << (63 - j % 64));
      fixture.words[fixture.top + j / 4096] &= ~(uint64_t(1) << (63 - (j / 64) % 64));
    }
    put(fixture.header.data(), 0x1c, first);
    for (uint32_t j = first; j < cap; ++j) {
      if (allocate() != j) std::abort();
      ++checks;
    }
    if (allocate() != UINT32_MAX) std::abort();
    ++checks; ++chains;
  }
  // Native signed add/shift guards before dereferencing any storage.
  for (uint32_t cap : {0xffffffffu, 0x80000000u, 0x7fffffffu, 0x7ffc0001u}) {
    fixture.init(0, 0);
    put(fixture.header.data(), 0x18, cap);
    put(fixture.header.data(), 0x1c, uint32_t(0));
    for (size_t off : {0u, 8u, 16u}) put(fixture.header.data(), off, uint64_t(0));
    allocate(); ++guarded;
  }
  for (uint32_t trial = 0; trial != 20000; ++trial) {
    fixture.init(128, trial);
    // All borrowed levels may alias. 64-bit reads/writes retain native order.
    fixture.words[fixture.leaf] = (trial % 2 ? UINT64_MAX : random64()) & ~(uint64_t(1) << 63);
    fixture.words[fixture.leaf + 1] = random64();
    for (size_t off : {0u, 8u}) put(fixture.header.data(), off, fixture.words.data() + fixture.leaf);
    put(fixture.header.data(), 0x1c, uint32_t(0));
    allocate();
    fixture.words[fixture.leaf] = UINT64_MAX;
    summary(0);
    ++aliasCases;
  }
  if (!allocations || !exhausted || !topChanges || !middleChanges) std::abort();
  std::printf("bitmap: %llu chains, %llu allocations, %llu exhausted, %llu summaries, "
              "%llu aliases, %llu guards, %llu top/%llu middle changes, %llu checks, 0 mismatches\n",
              (unsigned long long)chains, (unsigned long long)allocations,
              (unsigned long long)exhausted, (unsigned long long)summaries,
              (unsigned long long)aliasCases, (unsigned long long)guarded,
              (unsigned long long)topChanges, (unsigned long long)middleChanges,
              (unsigned long long)checks);

  // Retain the original input batches/counters above. Add the actual set,
  // release and reset parents; no controlled summary or memory-fill answers.
  oracle.exe.set_import("vcruntime140.dll!memset", reinterpret_cast<const void*>(oracle.ucrt.exports.at("memset")));
  auto nativeSet = oracle.fn<MSABI uint8_t (*)(void*, int32_t)>(0x312b110);
  auto nativeClear = oracle.fn<MSABI void (*)(void*, int32_t)>(0x312b540);
  auto nativeReset = oracle.fn<MSABI void (*)(void*)>(0x312b810);
  const uint64_t priorChecks = checks;
  uint64_t sets = 0, clears = 0, resets = 0, backwardScans = 0, clearWrites = 0, resetAliases = 0;
  auto set = [&](int32_t index) {
    ++sets;
    return compare([&] { return nativeSet(fixture.header.data(), index); },
                   [&] { return msm2::bitmap::Set(fixture.header.data(), index); }, "set");
  };
  auto clear = [&](int32_t index) {
    const uint32_t beforeCount = get<uint32_t>(fixture.header.data(), 0x1c);
    const int32_t beforeHighest = get<int32_t>(fixture.header.data(), 0x20);
    ++clears;
    compare([&] { nativeClear(fixture.header.data(), index); return 0; },
            [&] { msm2::bitmap::Clear(fixture.header.data(), index); return 0; }, "clear");
    const bool changed = beforeCount != get<uint32_t>(fixture.header.data(), 0x1c);
    clearWrites += changed;
    backwardScans += changed && index == beforeHighest;
  };
  auto reset = [&] {
    ++resets;
    compare([&] { nativeReset(fixture.header.data()); return 0; },
            [&] { msm2::bitmap::Reset(fixture.header.data()); return 0; }, "reset");
  };
  for (uint32_t trial = 0; trial != 30000; ++trial) {
    const uint32_t cap = capacities[trial % std::size(capacities)];
    fixture.init(cap, trial / std::size(capacities));
    reset();
    set(-1); set(int32_t(cap)); clear(-1); clear(int32_t(cap));
    if (cap) {
      set(0); set(int32_t(cap - 1)); set(int32_t(cap - 1));
      clear(int32_t(cap - 1)); clear(int32_t(cap - 1)); clear(0);
      // New set crosses the raw signed count/peak edge; a repeated set keeps it.
      put(fixture.header.data(), 0x1c, random32());
      put(fixture.header.data(), 0x24, random32());
      set(int32_t(random32() % cap));
      reset();
    }
  }
  constexpr uint32_t cycleCaps[] = {65, 4097, 112640, 262145};
  for (uint32_t trial = 0; trial != 2000; ++trial) {
    const uint32_t cap = cycleCaps[trial % std::size(cycleCaps)];
    fixture.init(cap, 1);
    put(fixture.header.data(), 0x20, cap - 1);
    // Full-to-free-to-reused: actual clearing opens middle/top summary bits.
    const int32_t j = int32_t((trial * 677ull) % cap);
    clear(j); clear(j);
    if (allocate() != uint32_t(j)) std::abort();
    ++checks;
    reset();
    for (uint32_t step = 0; step != 96; ++step) {
      const int32_t index = int32_t((uint64_t(random32()) * (step + 1)) % cap);
      if (step % 3 == 0) set(index);
      else if (step % 3 == 1) clear(get<int32_t>(fixture.header.data(), 0x20));
      else allocate();
    }
    reset();
  }
  for (uint32_t trial = 0; trial != 10000; ++trial) {
    fixture.init(128, trial);
    // Overlapping borrowed arrays keep the original three memset call order.
    for (size_t off : {0u, 8u}) put(fixture.header.data(), off, fixture.words.data() + fixture.leaf);
    reset(); ++resetAliases;
    set(0); clear(0);
    fixture.words[fixture.leaf] = UINT64_MAX;
    put(fixture.header.data(), 0x20, uint32_t(63));
    put(fixture.header.data(), 0x1c, uint32_t(64));
    clear(63);
  }
  if (!sets || !clearWrites || !backwardScans || !resetAliases) std::abort();
  std::printf("bitmap lifecycle: %llu set/%llu clear/%llu reset calls, %llu releases, "
              "%llu backward scans, %llu reset aliases, %llu added/%llu total checks, 0 mismatches\n",
              (unsigned long long)sets, (unsigned long long)clears, (unsigned long long)resets,
              (unsigned long long)clearWrites, (unsigned long long)backwardScans,
              (unsigned long long)resetAliases, (unsigned long long)(checks - priorChecks),
              (unsigned long long)checks);

  auto nativeList = oracle.fn<MSABI uint32_t (*)(uint16_t*, const void*)>(0x312b1a0);
  const uint64_t beforeListChecks = checks;
  uint64_t lists = 0, listed = 0, wrappedIndices = 0, outputAliases = 0;
  for (uint32_t trial = 0; trial != 6000; ++trial) {
    const uint32_t cap = capacities[trial % std::size(capacities)];
    fixture.init(cap, trial / std::size(capacities));
    put(fixture.header.data(), 0x20, cap ? cap - 1 : UINT32_MAX);
    // Native enumeration uses highest, not count/capacity. Preserve raw words.
    put(fixture.header.data(), 0x1c, random32());
    if (trial % 2) put(fixture.header.data(), 0x18, uint32_t(0));
    std::vector<uint16_t> out(size_t(cap) + 64);
    for (auto& v : out) v = uint16_t(random32());
    const auto initialOutput = out;
    std::vector<uint16_t> expectedOutput;
    const auto n = compare([&] {
      const uint32_t r = nativeList(out.data(), fixture.header.data());
      expectedOutput = out; return r;
    }, [&] {
      std::copy(initialOutput.begin(), initialOutput.end(), out.begin());
      return msm2::bitmap::List(out.data(), fixture.header.data());
    }, "list");
    ++checks;
    if (expectedOutput != out) std::abort();
    if (n > out.size()) std::abort();
    for (size_t word = 1024; word < fixture.leafCount; ++word)
      wrappedIndices += uint64_t(std::popcount(fixture.words[fixture.leaf + word]));
    listed += n; ++lists;
  }
  for (uint32_t trial = 0; trial != 10000; ++trial) {
    fixture.init(128, trial);
    put(fixture.header.data(), 0x20, uint32_t(127));
    auto* out = reinterpret_cast<uint16_t*>(fixture.words.data() + fixture.leaf);
    // Writes can change a later source word, but the current source word is held.
    listed += compare([&] { return nativeList(out, fixture.header.data()); },
                      [&] { return msm2::bitmap::List(out, fixture.header.data()); }, "list-alias");
    ++lists; ++outputAliases;
  }
  if (!wrappedIndices || !listed) std::abort();
  std::printf("bitmap list: %llu roots/%llu emitted/%llu wrapped indices/%llu aliases, "
              "%llu added/%llu total checks, 0 mismatches\n",
              (unsigned long long)lists, (unsigned long long)listed,
              (unsigned long long)wrappedIndices, (unsigned long long)outputAliases,
              (unsigned long long)(checks - beforeListChecks), (unsigned long long)checks);

  auto nativeInit = oracle.fn<MSABI void (*)(void*, int32_t, void*)>(0x312b720);
  const uint64_t beforeInitChecks = checks;
  uint64_t initializations = 0, invalidInit = 0, composedInit = 0, initAliases = 0;
  auto init = [&](int32_t cap, void* backing) {
    compare([&] { nativeInit(fixture.header.data(), cap, backing); return 0; },
            [&] { msm2::bitmap::Init(fixture.header.data(), cap, backing); return 0; }, "init");
    ++initializations;
    invalidInit += cap <= 0 || !backing;
  };
  for (uint32_t trial = 0; trial != 20000; ++trial) {
    const uint32_t cap = capacities[trial % std::size(capacities)];
    fixture.init(cap, trial);
    void* backing = trial % 11 ? fixture.words.data() + fixture.top : nullptr;
    init(int32_t(cap), backing);
    if (cap && backing) {
      ++composedInit;
      if (allocate() != 0) std::abort();
      ++checks;
      set(int32_t(cap - 1)); clear(int32_t(cap - 1));
      reset();
      if (allocate() != 0) std::abort();
      ++checks;
      init(int32_t(cap), backing);
    }
  }
  for (int32_t cap : {-1, INT32_MIN, -262144}) {
    fixture.init(0, 0);
    init(cap, fixture.words.data() + fixture.top);
  }
  for (uint32_t trial = 0; trial != 10000; ++trial) {
    fixture.init(64, trial);
    // Native initialization can write a borrowed backing overlapping its own
    // pointer fields. Compare the single call; that header cannot be used again.
    init(64, fixture.header.data() + (trial % 2 ? 0 : 40));
    ++initAliases;
  }
  std::printf("bitmap init: %llu roots/%llu invalid/%llu actual init-lifecycle chains/%llu aliases, "
              "%llu added/%llu total checks, 0 mismatches\n",
              (unsigned long long)initializations, (unsigned long long)invalidInit,
              (unsigned long long)composedInit, (unsigned long long)initAliases,
              (unsigned long long)(checks - beforeInitChecks), (unsigned long long)checks);
}
