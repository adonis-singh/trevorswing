// Running GTA5_Enhanced's original code offline on recorded state: the dump exe and Wine's ucrtbase mapped with
// pe::map, a worker-thread TEB, and the recording's pre dumps put back at their addresses (heap pages mapped
// there, image globals written into the mapped image) with pointers into the live image rebased to the mapped one.
#pragma once
#include <asm/prctl.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <xmmintrin.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "../../tests/common/recording.h"
#include "../../tests/math/pe.h"
#include "tse/gta_image.h"

#define MSABI __attribute__((ms_abi))

namespace gd {

constexpr uint64_t kPreferred = 0x140000000;
inline pe::Image g_exe, g_ucrt;
inline uint64_t g_live = 0;

inline MSABI uint64_t stub_zero() { return 0; }
inline MSABI void stub_void() {}
inline MSABI uint64_t stub_one() { return 1; }
inline uint8_t g_thread_data[4096];
inline MSABI void* stub_tlsget(uint32_t) { return g_thread_data; }
inline MSABI void* vc_memcpy(void* d, const void* s, size_t n) { return std::memcpy(d, s, n); }
inline MSABI void* vc_memmove(void* d, const void* s, size_t n) { return std::memmove(d, s, n); }
inline MSABI void* vc_memset(void* d, int c, size_t n) { return std::memset(d, c, n); }
// INIT_ONCE on one thread: the low 2 bits are the state (0 not started, 1 the caller runs the initialiser, 2 done
// with the context above them); flag 1 (INIT_ONCE_CHECK_ONLY) only asks whether it is done.
inline MSABI int init_once_begin(uint64_t* once, uint32_t flags, int* pending, uint64_t* context) {
  if ((*once & 3) == 2) {
    *pending = 0;
    if (context) *context = *once & ~3ull;
    return 1;
  }
  if (flags & 1) return 0;
  *once = 1;
  *pending = 1;
  return 1;
}
inline MSABI int init_once_complete(uint64_t* once, uint32_t, uint64_t context) {
  *once = context | 2;
  return 1;
}

// The exe at `base` (0: its preferred base).
inline void load_images(const std::string& exe, uint64_t base = 0) {
  std::string home = getenv("HOME");
  // ucrtbase away from its preferred 0x180000000, which the game's Wine heap can occupy
  g_ucrt = pe::map(home + "/Games/prefixes/gta5/pfx/drive_c/windows/system32/ucrtbase.dll", 0x5e0000000000);
  pe::bind_imports(g_ucrt, [](const std::string&, const std::string& n) -> uint64_t {
    if (n == "GetLastError" || n == "__wine_dbg_get_channel_flags" || n == "IsBadStringPtrA") return (uint64_t)&stub_zero;
    if (n == "SetLastError") return (uint64_t)&stub_void;
    if (n == "TlsGetValue") return (uint64_t)&stub_tlsget;
    return 0;
  });
  for (uint8_t* q = (uint8_t*)g_ucrt.base; q + 8 < (uint8_t*)(g_ucrt.base + g_ucrt.size); ++q)
    if (q[0] == 0xff && std::memcmp(q + 1, "msvcrt", 7) == 0) q[0] = 0;
  g_exe = pe::map(exe, base);
  pe::bind_imports(g_exe, [](const std::string& dll, const std::string& n) -> uint64_t {
    if (dll == "vcruntime140.dll") {
      if (n == "memcpy") return (uint64_t)&vc_memcpy;
      if (n == "memmove") return (uint64_t)&vc_memmove;
      if (n == "memset") return (uint64_t)&vc_memset;
      return 0;
    }
    // Locks: the replay runs one thread.
    if (n == "EnterCriticalSection" || n == "LeaveCriticalSection" || n == "AcquireSRWLockExclusive" ||
        n == "ReleaseSRWLockExclusive" || n == "AcquireSRWLockShared" || n == "ReleaseSRWLockShared")
      return (uint64_t)&stub_void;
    if (n == "TryEnterCriticalSection") return (uint64_t)&stub_one;
    if (n == "InitOnceBeginInitialize") return (uint64_t)&init_once_begin;
    if (n == "InitOnceComplete") return (uint64_t)&init_once_complete;
    if (dll.rfind("api-ms-win-crt-", 0) == 0 || dll == "ucrtbase.dll") {
      auto it = g_ucrt.exports.find(n);
      return it == g_ucrt.exports.end() ? 0 : it->second;
    }
    return 0;
  });
}

// Game worker threads: GTA's MXCSR; a fake TEB whose TLS slots make every thread-safe static look initialised
// (MSVC's _Init_thread_header is entered only when the thread's epoch is below the guard).
alignas(16) inline uint8_t g_teb[0x2000];
alignas(16) inline uint64_t g_tls_slots[64];
alignas(16) inline uint8_t g_tls_block[0x4000];
inline void thread_setup() {
  _mm_setcsr(tse::kGtaMxcsr);
  uint64_t self = (uint64_t)g_teb;
  std::memcpy(g_teb + 0x30, &self, 8);
  std::memset(g_tls_block, 0x7f, sizeof g_tls_block);
  for (auto& s : g_tls_slots) s = (uint64_t)g_tls_block;
  uint64_t slots = (uint64_t)g_tls_slots;
  std::memcpy(g_teb + 0x58, &slots, 8);
  if (syscall(SYS_arch_prctl, ARCH_SET_GS, self) != 0) {
    std::perror("arch_prctl");
    std::abort();
  }
}

// Host services for the original code (patched in at their RVAs) and the translations: pool allocation
// 0x1392b0(pool, size) from an arena that reset_arena starts again before each call, so a translation run from the
// same memory gets the same addresses; pool free 0x139650(pool, p) a no-op; regd references 0x33e90 / 0x8ba40 /
// 0x33580 plain pointers. The pools' free lists and the regd node chains change every frame, so the snapshot's
// copies (later than the call) are not the call's.
constexpr uint64_t kArenaSize = 16 << 20;
inline uint64_t g_arena = 0, g_arena_top = 0;
inline uint64_t arena_alloc(uint64_t size) {
  uint64_t p = g_arena_top;
  g_arena_top += (size + 15) & ~15ull;
  if (g_arena_top > g_arena + kArenaSize) {
    std::fprintf(stderr, "arena full\n");
    std::abort();
  }
  return p;
}
// Every block starts as 0xcd bytes, the first allocation of a run as the later ones (GTA reads parts of a pool block
// it has not written).
inline void reset_arena() {
  if (!g_arena) {
    g_arena = g_arena_top = (uint64_t)mmap(nullptr, kArenaSize, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    std::memset((void*)g_arena, 0xcd, kArenaSize);
  }
  std::memset((void*)g_arena, 0xcd, g_arena_top - g_arena);
  g_arena_top = g_arena;
}
inline MSABI uint64_t exe_pool_alloc(uint64_t, uint64_t size) { return arena_alloc(size); }
inline MSABI void exe_pool_free(uint64_t, uint64_t) {}
inline MSABI void exe_ref_set(uint64_t slot, uint64_t e) { std::memcpy((void*)slot, &e, 8); }
inline MSABI uint64_t exe_ref_copy(uint64_t d, uint64_t s) {
  std::memcpy((void*)d, (const void*)s, 2), std::memcpy((void*)(d + 8), (const void*)(s + 8), 8);
  return d;
}
inline MSABI void exe_ref_unregister(uint64_t, uint64_t) {}
struct HostService {
  uint64_t rva;
  const void* fn;
};
inline const HostService kHostServices[] = {{0x1392b0, (const void*)&exe_pool_alloc},
                                            {0x139650, (const void*)&exe_pool_free},
                                            {0x33e90, (const void*)&exe_ref_set},
                                            {0x8ba40, (const void*)&exe_ref_copy},
                                            {0x33580, (const void*)&exe_ref_unregister}};

inline bool in_live(uint64_t v) { return v >= g_live && v < g_live + g_exe.size; }

// Pointers into the live image (8-byte aligned words) to the mapped image.
inline void rebase(uint8_t* p, size_t n, uint64_t addr) {
  for (size_t off = (8 - addr % 8) % 8; off + 8 <= n; off += 8) {
    uint64_t v;
    std::memcpy(&v, p + off, 8);
    if (in_live(v)) {
      v = v - g_live + g_exe.base;
      std::memcpy(p + off, &v, 8);
    }
  }
}

inline std::vector<const ts::Dump*> memory_dumps(const ts::CallRecord& r) {
  std::vector<const ts::Dump*> v;
  for (auto& d : r.dumps)
    if (d.ok && d.kind == 0) v.push_back(&d);
  return v;
}

inline std::string label_of(const ts::Call& c, uint16_t id) {
  for (auto& dd : c.hook->dumps)
    if (dd.id == id) return dd.label;
  return "?";
}

// Pages mapped at recorded heap addresses for one call (bytes no dump covers are 0xcd).
struct Heap {
  std::vector<std::pair<uint64_t, uint64_t>> runs;
  void map(const std::vector<const ts::Dump*>& dumps) {
    std::map<uint64_t, bool> pages;
    for (auto* d : dumps)
      for (uint64_t p = d->addr & ~0xfffull; p < d->addr + d->data.size(); p += 0x1000) pages[p] = true;
    for (auto it = pages.begin(); it != pages.end();) {
      uint64_t lo = it->first, hi = lo + 0x1000;
      for (++it; it != pages.end() && it->first == hi; ++it) hi += 0x1000;
      void* m = mmap((void*)lo, hi - lo, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
      if (m != (void*)lo) {
        std::fprintf(stderr, "cannot map recorded heap %#lx-%#lx\n", (unsigned long)lo, (unsigned long)hi);
        std::abort();
      }
      std::memset(m, 0xcd, hi - lo);
      runs.push_back({lo, hi});
    }
    for (auto* d : dumps) {
      std::memcpy((void*)d->addr, d->data.data(), d->data.size());
      rebase((uint8_t*)d->addr, d->data.size(), d->addr);
    }
  }
  void unmap() {
    for (auto [lo, hi] : runs) munmap((void*)lo, hi - lo);
    runs.clear();
  }
};

// A call's pre dumps: those inside the live image into the mapped image, the rest returned for Heap::map.
inline std::vector<const ts::Dump*> place_pre(const ts::Call& c) {
  std::vector<const ts::Dump*> heap;
  for (auto* d : memory_dumps(*c.pre)) {
    if (in_live(d->addr)) {
      uint8_t* dst = (uint8_t*)(g_exe.base + (d->addr - g_live));
      std::memcpy(dst, d->data.data(), d->data.size());
      rebase(dst, d->data.size(), d->addr);
    } else {
      heap.push_back(d);
    }
  }
  return heap;
}

}  // namespace gd
