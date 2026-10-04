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
}
