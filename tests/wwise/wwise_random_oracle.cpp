// msm2::wwise random/sequence picks against Spider-Man2.exe's own: random containers (1-10 children, default or
// random weights, avoid-repeat 0-10, normal or shuffle) built as the exe's CAkRanSeqCntr fields with its random
// playlist (vtable 0x8c22550) and CAkRandomInfo (0x4de29f0), then a run of picks through SelectRandomly 0x4de46b0
// (with and without a continuous loop state) and the step pick 0x4de3300 (also sequence containers, restart
// backward or not). After each pick: the index, the loop result, the generator seed and every CAkRandomInfo field.
#include <asm/prctl.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <vector>

#include "msm2/wwise_random.h"
#include "oracle.h"

#define MSABI __attribute__((ms_abi))

using namespace msm2::wwise;

namespace {

constexpr uint64_t kSeed = 0xc2e9d00;       // AKRANDOM seed
constexpr uint64_t kNodeIndex = 0xc2e9cc8;  // the node index 0x4de3300 looks children up in

MSABI void* Memset(void* d, int c, size_t n) { return std::memset(d, c, n); }
MSABI void* Memmove(void* d, const void* s, size_t n) { return std::memmove(d, s, n); }
MSABI void* Malloc(int, size_t n) { return std::calloc(1, n); }
MSABI void* MallocAligned(int, size_t n, uint32_t) { return std::calloc(1, n); }
MSABI void* Realloc(int, void* p, size_t n) { return std::realloc(p, n); }
MSABI void Free(int, void* p) { std::free(p); }
MSABI bool Playable(void*) { return true; }

void Redirect(const ts::Oracle& o, uint64_t rva, const void* to) {
  uint8_t* at = reinterpret_cast<uint8_t*>(o.exe.base + rva);
  at[0] = 0x48, at[1] = 0xb8, at[10] = 0xff, at[11] = 0xe0;  // movabs rax, to; jmp rax
  std::memcpy(at + 2, &to, 8);
}

template <class T> T& At(void* p, size_t off) { return *reinterpret_cast<T*>(static_cast<uint8_t*>(p) + off); }

// A fake child node for 0x4de3300's lookup: hash entry at +0x10 (next +0x18, id +0x20, refs +0x24), vf+0x78.
struct ExeNode {
  const void* vtable;
  uint8_t pad[8];
  uint8_t entry[8];
  void* next;
  uint32_t id, refs;
};

struct Exe {
  const ts::Oracle& o;
  uint8_t* cntr;
  std::vector<uint32_t> items;  // the playlist: {id, weight} pairs, ids for a sequence
  void* info = nullptr;
  std::vector<ExeNode> nodes;

  Exe(const ts::Oracle& o, const Node& n) : o(o), cntr(static_cast<uint8_t*>(std::calloc(1, 0x140))) {
    static const void* vtable[16] = {nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
                                     nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, (const void*)&Playable};
    for (const auto& [child, weight] : n.ranSeq.playlist) {
      items.push_back(child);
      if (n.ranSeq.mode != 1) items.push_back(uint32_t(weight));  // the sequence playlist (0x8c225b8) holds ids only
    }
    void* playlist = std::calloc(1, 0x18);
    o.fn<MSABI void* (*)(void*)>(n.ranSeq.mode == 1 ? 0x4e3f600 : 0x4e3f5e0)(playlist);
    At<uint32_t*>(playlist, 8) = items.data();
    At<uint32_t>(playlist, 0x10) = At<uint32_t>(playlist, 0x14) = uint32_t(n.ranSeq.playlist.size());
    At<void*>(cntr, 0x108) = playlist;
    At<uint16_t>(cntr, 0x13a) = n.ranSeq.avoidRepeat;
    At<uint8_t>(cntr, 0x13c) = uint8_t(n.ranSeq.randomMode << 4);
    bool weighted = false;
    for (const auto& p : n.ranSeq.playlist) weighted |= p.second != 50000;
    const uint8_t b = n.ranSeq.bits;
    At<uint8_t>(cntr, 0x13d) = uint8_t(n.ranSeq.mode | weighted << 3 | (b >> 1 & 1) << 4 | (b >> 2 & 1) << 5 |
                                       (b >> 3 & 1) << 6 | (b >> 4 & 1) << 7);
    if (n.ranSeq.mode != 1) {
      info = o.fn<MSABI void* (*)(void*, uint16_t)>(0x4de29f0)(cntr, uint16_t(n.ranSeq.playlist.size()));
      At<void*>(cntr, 0x120) = info;  // a global container's info
    }
    nodes.resize(n.ranSeq.playlist.size());
    for (size_t i = 0; i < nodes.size(); ++i) nodes[i] = {vtable, {}, {}, nullptr, n.ranSeq.playlist[i].first, 0};
    for (size_t i = 0; i + 1 < nodes.size(); ++i) nodes[i].next = &nodes[i + 1].entry;
  }

  // The node index 0x4de3300 reads, one bucket: lock count +0, waiters +0x30, buckets +0x40, bucket count +0x48.
  void Index() {
    static uint8_t index[0x50];
    static void* bucket;
    std::memset(index, 0, sizeof index);
    bucket = &nodes[0].entry;
    At<void**>(index, 0x40) = &bucket;
    At<uint32_t>(index, 0x48) = 1;
    At<void*>(reinterpret_cast<void*>(o.exe.base), kNodeIndex) = index;
  }

  uint16_t Random(LoopState* loop, bool& ok) {
    uint8_t done = 0;
    const uint16_t i = o.fn<MSABI uint16_t (*)(void*, void*, uint8_t*, void*)>(0x4de46b0)(cntr, info, &done, loop);
    ok = done;
    return i;
  }

  uint16_t Step() {
    uint16_t index = 0xffff;
    uint32_t id = 0;
    o.fn<MSABI void* (*)(void*, void*, uint16_t*, uint32_t*)>(0x4de3300)(cntr, nullptr, &index, &id);
    return index;
  }
};

uint64_t& ExeSeed(const ts::Oracle& o) { return At<uint64_t>(reinterpret_cast<void*>(o.exe.base), kSeed); }

bool Bit(const uint8_t* bits, size_t i) { return bits[i >> 3] >> (i & 7) & 1; }

// Every CAkRandomInfo field against ours; prints the first difference.
bool SameInfo(void* e, const RandomInfo& r, size_t n) {
  bool same = At<uint32_t>(e, 8) == r.totalWeight && At<uint32_t>(e, 0xc) == r.remainingWeight &&
              At<uint16_t>(e, 0x10) == r.remainingItems && At<uint16_t>(e, 0x12) == r.counter &&
              At<uint32_t>(e, 0x20) == r.avoid.size();
  for (size_t k = 0; same && k < r.avoid.size(); ++k) same = At<uint16_t*>(e, 0x18)[k] == r.avoid[k];
  for (size_t k = 0; same && k < n; ++k)
    same = Bit(At<uint8_t*>(e, 0x28), k) == r.played[k] && Bit(At<uint8_t*>(e, 0x30), k) == r.blocked[k];
  if (!same)
    std::printf("  info: exe total %u remaining %u items %u counter %u avoid %u, ours %u %u %u %u %zu\n",
                At<uint32_t>(e, 8), At<uint32_t>(e, 0xc), At<uint16_t>(e, 0x10), At<uint16_t>(e, 0x12),
                At<uint32_t>(e, 0x20), r.totalWeight, r.remainingWeight, r.remainingItems, r.counter, r.avoid.size());
  return same;
}

}  // namespace

int main() {
  const ts::Oracle& o = ts::Oracle::get();
  alignas(16) static uint8_t teb[0x100];  // gs:0x10 stack limit 0 for __chkstk
  if (syscall(SYS_arch_prctl, ARCH_SET_GS, uint64_t(teb))) {
    std::perror("arch_prctl");
    return 1;
  }
  o.exe.set_import("vcruntime140.dll!memset", (const void*)&Memset);
  o.exe.set_import("vcruntime140.dll!memmove", (const void*)&Memmove);
  Redirect(o, 0x4cec970, (const void*)&MallocAligned);
  Redirect(o, 0x4cec980, (const void*)&Malloc);
  Redirect(o, 0x4cec990, (const void*)&Realloc);
  Redirect(o, 0x4cec920, (const void*)&Free);

  std::mt19937_64 gen(1);
  const auto uniform = [&](uint32_t lo, uint32_t hi) { return uint32_t(std::uniform_int_distribution<uint32_t>(lo, hi)(gen)); };
  size_t containers = 0, picks = 0, bad = 0;
  for (int c = 0; c < 20000; ++c) {
    Node n{};
    n.id = uint32_t(c);
    const uint32_t count = uniform(1, 10);
    const bool weighted = uniform(0, 1);
    for (uint32_t k = 0; k < count; ++k) n.ranSeq.playlist.emplace_back(1000 + k, weighted ? uniform(1, 100000) : 50000);
    n.ranSeq.avoidRepeat = uint16_t(uniform(0, 10));
    n.ranSeq.randomMode = uint8_t(uniform(0, 1));
    n.ranSeq.mode = uint8_t(c % 4 == 3);
    n.ranSeq.bits = uint8_t(uniform(0, 1) << 2 | 1 << 4);  // restart backward or not; global
    const int kind = c % 4;  // 0, 1 SelectRandomly without / with a loop state, 2 step random, 3 step sequence
    const RanSeqCntr ours(n);
    RandomInfo info(ours);
    SequenceInfo seq;
    Exe exe(o, n);
    if (kind >= 2) exe.Index();
    AkRandom rng{gen()};
    ExeSeed(o) = rng.seed;
    LoopState loopOurs{uint16_t(uniform(1, 4)), uint8_t(uniform(0, 3))}, loopExe = loopOurs;
    ++containers;
    for (int p = 0; p < 60; ++p, ++picks) {
      bool okOurs = true, okExe = true;
      uint16_t mine, theirs;
      if (kind < 2) {
        if (kind == 1) {
          mine = SelectRandomly(ours, info, rng, &loopOurs, okOurs);
          theirs = exe.Random(&loopExe, okExe);
        } else {
          mine = SelectRandomly(ours, info, rng, nullptr, okOurs);
          theirs = exe.Random(nullptr, okExe);
        }
      } else {
        mine = SelectStep(ours, &info, &seq, rng);
        theirs = exe.Step();
      }
      bool same = mine == theirs && okOurs == okExe && ExeSeed(o) == rng.seed &&
                  (kind != 1 || (loopOurs.count == loopExe.count && loopOurs.flags == loopExe.flags));
      if (same && exe.info) same = SameInfo(exe.info, info, count);
      if (!same) {
        if (++bad <= 20)
          std::printf("container %d (kind %d, %u children, weights %d, avoid %u, shuffle %u, mode %u) pick %d: exe %u ok %d, "
                      "ours %u ok %d\n", c, kind, count, weighted, n.ranSeq.avoidRepeat, n.ranSeq.randomMode,
                      n.ranSeq.mode, p, theirs, okExe, mine, okOurs);
        break;
      }
    }
  }
  std::printf("wwise_random_oracle: %zu containers, %zu picks, %zu mismatched\n", containers, picks, bad);

  size_t ranges = 0, badRanges = 0;
  const auto exeRandomI = o.fn<MSABI int32_t (*)(const int32_t*)>(0x4d87fe0);
  for (int k = 0; k < 200000; ++k, ++ranges) {
    const int32_t span = int32_t(uniform(0, 4)) == 0 ? 0 : int32_t(uniform(0, 200000)) - 100000;
    int32_t range[2];
    range[0] = int32_t(uniform(0, 20000)) - 10000;
    range[1] = range[0] + span;
    AkRandom rng{gen()};
    ExeSeed(o) = rng.seed;
    const int32_t theirs = exeRandomI(range), mine = RandomI(rng, range[0], range[1]);
    if (theirs != mine || ExeSeed(o) != rng.seed) {
      if (++badRanges <= 20) std::printf("range %d..%d: exe %d, ours %d\n", range[0], range[1], theirs, mine);
    }
  }
  std::printf("wwise_random_oracle: %zu integer ranges, %zu mismatched\n", ranges, badRanges);
  return bad || badRanges ? 1 : 0;
}
