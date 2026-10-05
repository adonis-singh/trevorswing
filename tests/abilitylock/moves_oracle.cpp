// Oracle test of the hero's move-ability locks (port/abilitylock/moves.cpp, port/assets/hero_moves.cpp): runs the
// original 0x1068b10 (HeroMoveAbilities -> lock mask) and 0x106b710 (apply the mask to the hero's HeroAbilityLock;
// GetHeroPointerCache 0xf230a0 answers a cache whose +0x60 is a lock object with the HeroAbilityLock vtable 0x5418c38,
// so the real vf10 0x33cf040 / vf11 0x33cf200 / vf19 run; its EMP-event and mover tail from 0x106b83c is jumped over to
// the epilogue 0x106b982) from Spider-Man2.exe (mapped at 0x140000000) against MovesMask and ApplyMoves: random
// abilities (bools and arbitrary bytes) compared on the 16 mask bytes, random masks on random lock states compared on
// all 0x380 lock bytes. Then Peter's and Miles' MoveAbilities loaded from the install's hero_characterlistconfig
// through both: Peter's must be the HeroCharacterData +0x170 bytes 0x1068b10 read in dev/claude_locks_load, and the
// set-0 locks on a new lock must be the ones held in every session of testset.1004-0159 (Peter 41 59 64 71 73 78 80
// 81, Miles 41 59 70 73 78 80 81). Needs the game files.
#include <asm/prctl.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "msm2/hero_moves.h"
#include "pe.h"

using namespace msm2::abilitylock;

#define MSABI __attribute__((ms_abi))

namespace {

constexpr uint64_t kLockVtable = 0x5418c38;  // Hero::HeroAbilityLock
alignas(16) uint8_t g_lockObj[0x3c8];        // the component: vtable, ..., Lock at +0x48
alignas(16) uint8_t g_cache[0x100];          // HeroPointerCache, +0x60 the lock
MSABI void* stub_cache(void*) { return g_cache; }

alignas(16) uint8_t g_teb[0x2000];
alignas(16) uint8_t g_tls[0x200];
void* g_tlsvec[4];
void thread_setup() {
  uint64_t self = (uint64_t)g_teb;
  std::memcpy(g_teb + 0x30, &self, 8);
  *(int32_t*)(g_tls + 0x160) = 0x7fffffff;  // the thread's init epoch: 0x106b710's static guard counts as done
  for (auto& v : g_tlsvec) v = g_tls;
  void* tv = g_tlsvec;
  std::memcpy(g_teb + 0x58, &tv, 8);
  if (syscall(SYS_arch_prctl, ARCH_SET_GS, self) != 0) {
    std::perror("arch_prctl");
    std::abort();
  }
}

uint64_t g_rng = 0x6c6f636b73ull;
uint64_t Random() {
  g_rng ^= g_rng << 13;
  g_rng ^= g_rng >> 7;
  g_rng ^= g_rng << 17;
  return g_rng;
}

// Peter's HeroCharacterData +0x190..+0x1cf ("Spider-Man", 0x1068b10's abilities +0x20..) in dev/claude_locks_load.
constexpr uint8_t kPeterRuntime[0x40] = {
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1,
    1, 1, 1, 1, 1, 1, 1, 0, 1, 1, 0, 1, 1, 1, 0, 0, 1, 1, 0, 0, 1, 1, 0, 0, 1, 1, 0, 0, 0, 0, 0, 0};

}  // namespace

int main() {
  const std::string home = std::getenv("HOME");
  auto exe = ts::PeImage::load(home + "/Games/MSM2/Spider-Man2.exe");
  thread_setup();
  exe.patch_jump(0xf230a0, reinterpret_cast<const void*>(&stub_cache));
  const int32_t tail = int32_t(0x106b982 - (0x106b83c + 5));
  *exe.at(0x106b83c) = 0xe9;
  std::memcpy(exe.at(0x106b83d), &tail, 4);
  const uint64_t vtable = exe.base + kLockVtable;
  std::memcpy(g_lockObj, &vtable, 8);
  void* lockPtr = g_lockObj;
  std::memcpy(g_cache + 0x60, &lockPtr, 8);
  const auto movesMask = reinterpret_cast<void(MSABI*)(const void*, uint32_t*)>(exe.at(0x1068b10));
  const auto applyMoves = reinterpret_cast<void(MSABI*)(void*, const uint32_t*)>(exe.at(0x106b710));

  uint64_t maskCases = 0, applyCases = 0, released = 0, added = 0;
  alignas(16) uint8_t abilities[0x60];
  for (int trial = 0; trial < 1000000; trial++) {
    for (auto& b : abilities) b = uint8_t(Random());
    if (trial % 2)
      for (int i = 0x20; i < 0x60; i++) abilities[i] = abilities[i] & 1;
    uint32_t native[4], port[4];
    movesMask(abilities, native);
    MoveAbilities m;
    std::memcpy(m.flag, abilities + 0x20, 0x40);
    MovesMask(m, port);
    if (std::memcmp(native, port, 16)) {
      std::printf("FAIL MovesMask trial %d\n", trial);
      return 1;
    }
    maskCases++;
  }
  for (int trial = 0; trial < 200000; trial++) {
    Lock l;
    auto* bytes = reinterpret_cast<uint8_t*>(&l);
    for (size_t i = 0; i < sizeof l; i++) bytes[i] = uint8_t(Random());
    for (auto& set : l.count)
      for (auto& c : set) {
        const uint64_t r = Random() % 8;
        c = r < 4 ? 0 : r < 6 ? 1 : r < 7 ? 0xff : uint8_t(Random());
      }
    uint32_t mask[4];
    for (auto& w : mask) w = uint32_t(Random());
    if (trial % 3 == 0) {  // masks of real abilities
      for (int i = 0x20; i < 0x60; i++) abilities[i] = Random() % 4 != 0;
      movesMask(abilities, mask);
    }
    std::memcpy(g_lockObj + 0x48, &l, sizeof l);
    applyMoves(nullptr, mask);
    Lock before = l;
    ApplyMoves(l, mask);
    if (std::memcmp(g_lockObj + 0x48, &l, sizeof l)) {
      std::printf("FAIL ApplyMoves trial %d\n", trial);
      return 1;
    }
    released += std::memcmp(before.count[0], l.count[0], 0x80) != 0;
    applyCases++;
  }

  const msm2::assets::Archives archives(home + "/Games/MSM2");
  struct Hero {
    const char* name;
    std::vector<uint32_t> locks;
  };
  for (const Hero& h : {Hero{"peter", {41, 59, 64, 71, 73, 78, 80, 81}}, Hero{"miles", {41, 59, 70, 73, 78, 80, 81}}}) {
    const MoveAbilities m = LoadCharacterMoves(archives, h.name);
    if (std::string(h.name) == "peter" && std::memcmp(m.flag, kPeterRuntime, 0x40)) {
      std::printf("FAIL peter: config MoveAbilities differ from the runtime HeroCharacterData\n");
      return 1;
    }
    std::memset(abilities, 0, sizeof abilities);
    std::memcpy(abilities + 0x20, m.flag, 0x40);
    uint32_t native[4], port[4];
    movesMask(abilities, native);
    MovesMask(m, port);
    std::memset(g_lockObj + 0x48, 0, sizeof(Lock));
    applyMoves(nullptr, native);
    Lock l{};
    ApplyMoves(l, port);
    if (std::memcmp(native, port, 16) || std::memcmp(g_lockObj + 0x48, &l, sizeof l)) {
      std::printf("FAIL %s: native and port differ on the hero's moves\n", h.name);
      return 1;
    }
    std::vector<uint32_t> held;
    for (uint32_t s = 0; s < 4; s++)
      for (uint32_t i = 0; i < 0x80; i++)
        if (l.count[s][i]) {
          if (s != 0 || l.count[s][i] != 1) {
            std::printf("FAIL %s: lock %u set %u count %u\n", h.name, i, s, l.count[s][i]);
            return 1;
          }
          held.push_back(i);
        }
    if (held != h.locks) {
      std::printf("FAIL %s: set-0 locks differ from the recorded ones\n", h.name);
      return 1;
    }
    added += held.size();
    std::printf("%s: %zu set-0 locks:", h.name, held.size());
    for (uint32_t i : held) std::printf(" %u", i);
    std::printf("\n");
  }
  std::printf("hero_moves_oracle: MovesMask %llu cases, ApplyMoves %llu cases (%llu changed set 0), 2 heroes (%llu "
              "locks), 0 mismatches\n",
              (unsigned long long)maskCases, (unsigned long long)applyCases, (unsigned long long)released,
              (unsigned long long)added);
  return 0;
}
