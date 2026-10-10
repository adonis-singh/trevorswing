// Oracle test of port/rangedtarget/requests.cpp: the originals 0x10d2330 (open a collider slot) and 0x10e38c0 (the per-candidate collider
// requests) from Spider-Man2.exe next to the port, on a persistent pair of 0x2bbf0-byte collider images (kept identical unless a
// mismatch is found) and random candidate lists. The handle map 0x3093b20 / 0x3093350, the slot allocator 0x312af80, the handle lookup
// 0x28a8970, the component lookups 0x29bea20 / 0x29bd860 and the attached-actor query 0x2dbbde0 are logging stubs over fake actors;
// the original and the port each get their own copy of the handle-map table. Compared: both collider images, the processor image,
// the returned slot and the call logs. Usage: rangedtarget_requests_oracle [cases] [seed]
#include "rt_oracle.h"

using namespace rtest;
using namespace msm2;

namespace {

constexpr int kN = 4;
constexpr uint32_t kClassRva[3] = {0xc24ffc0, 0xae62560, 0xae62170};
enum Call : uint32_t { kFind = 1, kInsert, kAlloc, kActor, kComp, kAttached };

struct Side {
  alignas(16) uint8_t collider[0x2bbf0];
  alignas(16) uint8_t proc[rt::kProcessorSize];
  uint8_t mapValue[0x40];
  bool mapHas[0x40];
  Log log;
} g_s[2];
alignas(16) uint8_t g_cache[0x300];
struct World {
  alignas(16) uint8_t actor[kN][0x100];
  alignas(16) uint8_t comp[kN][3][0x40];
  bool has[kN][3];
  int actorOf[0x40];  // handle -> actor index + 1
  int attached[kN];   // -1 none
  bool canInsert[0x40];
  int allocs[8];
  int nextAlloc;
} g;

int ClassIndex(const void* cls) {
  const uint32_t rva = uint32_t(uint64_t(cls) - ts::Oracle::get().exe.base);
  for (int i = 0; i < 3; ++i)
    if (kClassRva[i] == rva) return i;
  std::abort();
}
int ActorIndex(const uint8_t* a) {
  for (int i = 0; i < kN; ++i)
    if (a == g.actor[i]) return i;
  std::abort();
}

// ---- the original's callees (side 0)
MSABI const uint8_t* s_find(const uint8_t* map, uint32_t key) {
  if (map != g_s[0].collider + 0x2b590) std::abort();
  g_s[0].log.put(uint32_t(kFind)), g_s[0].log.put(key);
  return g_s[0].mapHas[key & 0x3f] ? &g_s[0].mapValue[key & 0x3f] : nullptr;
}
MSABI uint8_t* s_insert(uint8_t* map, uint32_t key) {
  if (map != g_s[0].collider + 0x2b590) std::abort();
  g_s[0].log.put(uint32_t(kInsert)), g_s[0].log.put(key);
  return g.canInsert[key & 0x3f] ? &g_s[0].mapValue[key & 0x3f] : nullptr;
}
MSABI int32_t s_alloc(uint8_t* allocator) {
  if (allocator != g_s[0].collider + 0x2bac0) std::abort();
  const int v = g.allocs[g.nextAlloc++ & 7];
  g_s[0].log.put(uint32_t(kAlloc)), g_s[0].log.put(uint32_t(v));
  return v;
}
MSABI uint8_t* s_actor(const uint32_t* h) {
  g_s[0].log.put(uint32_t(kActor)), g_s[0].log.put(*h);
  const int i = g.actorOf[*h & 0x3f];
  return i ? g.actor[i - 1] : nullptr;
}
void* Find(const uint8_t* actor, const void* cls) {
  const int a = ActorIndex(actor), c = ClassIndex(cls);
  g_s[0].log.put(uint32_t(kComp)), g_s[0].log.put(uint32_t(a)), g_s[0].log.put(uint32_t(c));
  return g.has[a][c] ? g.comp[a][c] : nullptr;
}
MSABI void* s_findSlow(uint8_t* p, const void* cls) { return Find(p - 0x58, cls); }
MSABI void* s_findFast(uint8_t* p, const void* cls) { return Find(p - 0x80, cls); }
MSABI uint8_t* s_attached(const uint8_t* actor) {
  const int a = ActorIndex(actor);
  g_s[0].log.put(uint32_t(kAttached)), g_s[0].log.put(uint32_t(a));
  return g.attached[a] < 0 ? nullptr : g.actor[g.attached[a]];
}

struct PortEngine : rt::Engine {
  Side& s = g_s[1];
  const uint8_t* HandleMapFind(const uint8_t* map, uint32_t key) override {
    if (map != s.collider + 0x2b590) std::abort();
    s.log.put(uint32_t(kFind)), s.log.put(key);
    return s.mapHas[key & 0x3f] ? &s.mapValue[key & 0x3f] : nullptr;
  }
  uint8_t* HandleMapInsert(uint8_t* map, uint32_t key) override {
    if (map != s.collider + 0x2b590) std::abort();
    s.log.put(uint32_t(kInsert)), s.log.put(key);
    return g.canInsert[key & 0x3f] ? &s.mapValue[key & 0x3f] : nullptr;
  }
  int32_t SlotAllocate(uint8_t* allocator) override {
    if (allocator != s.collider + 0x2bac0) std::abort();
    const int v = g.allocs[g.nextAlloc++ & 7];
    s.log.put(uint32_t(kAlloc)), s.log.put(uint32_t(v));
    return v;
  }
  uint64_t ActorFromHandle(uint32_t h) override {
    s.log.put(uint32_t(kActor)), s.log.put(h);
    const int i = g.actorOf[h & 0x3f];
    return i ? uint64_t(g.actor[i - 1]) : 0;
  }
  uint64_t FindComponent(uint64_t actor, uint32_t cls) override {
    int c = -1;
    for (int i = 0; i < 3; ++i)
      if (kClassRva[i] == cls) c = i;
    const int a = ActorIndex(reinterpret_cast<const uint8_t*>(actor));
    s.log.put(uint32_t(kComp)), s.log.put(uint32_t(a)), s.log.put(uint32_t(c));
    return g.has[a][c] ? uint64_t(g.comp[a][c]) : 0;
  }
  uint64_t ActorAttached(uint64_t actor) override {
    const int a = ActorIndex(reinterpret_cast<const uint8_t*>(actor));
    s.log.put(uint32_t(kAttached)), s.log.put(uint32_t(a));
    return g.attached[a] < 0 ? 0 : uint64_t(g.actor[g.attached[a]]);
  }
  uint32_t ActorHandle(uint64_t actor) override {
    const uint8_t* a = reinterpret_cast<const uint8_t*>(actor);
    return (get<uint16_t>(a + 8) & 0x7ffu) << 20 | (get<uint32_t>(a + 0xc) & 0xfffffu);
  }
  uint32_t ComponentWord1c(uint64_t component) override { return get<uint32_t>(reinterpret_cast<const uint8_t*>(component) + 0x1c); }
};

template <class T> void Both(size_t off, T v) {
  put<T>(g_s[0].collider + off, v);
  put<T>(g_s[1].collider + off, v);
}
template <class T> void BothProc(size_t off, T v) {
  put<T>(g_s[0].proc + off, v);
  put<T>(g_s[1].proc + off, v);
}

void RandomWorld(Rng& r) {
  for (int a = 0; a < kN; ++a) {
    for (int b = 0; b < 0x100; ++b) g.actor[a][b] = uint8_t(r.next());
    put<uint16_t>(g.actor[a] + 0x88, r.chance(50) ? 0 : uint16_t(1 + r.u(3)));
    for (int c = 0; c < 3; ++c) {
      g.has[a][c] = r.chance(60);
      for (int b = 0; b < 0x40; ++b) g.comp[a][c][b] = uint8_t(r.next());
    }
    g.attached[a] = r.chance(50) ? -1 : int(r.u(kN));
  }
  for (int h = 0; h < 0x40; ++h) {
    g.actorOf[h] = r.chance(75) ? 1 + int(r.u(kN)) : 0;
    g.canInsert[h] = r.chance(80);
    const bool has = r.chance(30);
    const uint8_t v = uint8_t(r.u(0x80));
    for (auto& s : g_s) s.mapHas[h] = has, s.mapValue[h] = v;
  }
  for (int& a : g.allocs) a = r.chance(15) ? -1 - int(r.u(2)) : int(r.u(0x80));  // an index a real allocator returns is < 0x80
  g.nextAlloc = 0;
}

}  // namespace

int main(int argc, char** argv) {
  const long n = argc > 1 ? std::atol(argv[1]) : 1000000;
  Rng r(argc > 2 ? std::strtoull(argv[2], nullptr, 0) : 1);
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  o.exe.set_import("vcruntime140.dll!memset", reinterpret_cast<void*>(o.ucrt.export_va("memset")));
  o.exe.patch_jump(0x3093b20, (const void*)&s_find);
  o.exe.patch_jump(0x3093350, (const void*)&s_insert);
  o.exe.patch_jump(0x312af80, (const void*)&s_alloc);
  o.exe.patch_jump(0x28a8970, (const void*)&s_actor);
  o.exe.patch_jump(0x29bea20, (const void*)&s_findSlow);
  o.exe.patch_jump(0x29bd860, (const void*)&s_findFast);
  o.exe.patch_jump(0x2dbbde0, (const void*)&s_attached);
  const auto openSlot = o.fn<MSABI uint64_t (*)(uint8_t*, uint32_t, uint32_t, int32_t)>(0x10d2330);
  const auto requests = o.fn<MSABI void (*)(uint8_t*)>(0x10e38c0);
  PortEngine engine;
  Tally t[2] = {{"open slot 0x10d2330"}, {"requests 0x10e38c0"}};
  for (auto& s : g_s) {
    for (size_t b = 0; b < sizeof s.collider; b += 8) put<uint64_t>(s.collider + b, 0);
    for (size_t b = 0; b < sizeof s.proc; b += 8) put<uint64_t>(s.proc + b, 0);
  }
  for (size_t b = 0; b < sizeof g_s[0].collider; b += 8) {
    const uint64_t v = r.next();
    put<uint64_t>(g_s[0].collider + b, v);
    put<uint64_t>(g_s[1].collider + b, v);
  }
  for (size_t b = 0; b < sizeof g_s[0].proc; b += 8) {
    const uint64_t v = r.next();
    put<uint64_t>(g_s[0].proc + b, v);
    put<uint64_t>(g_s[1].proc + b, v);
  }
  put64(g_cache + 0x130, g_s[0].collider);
  put64(g_s[0].proc + 0x48, g_cache);
  put64(g_s[1].proc + 0x48, g_cache);
  long opened = 0, allocated = 0;
  for (long i = 0; i < n; ++i) {
    RandomWorld(r);
    for (int k = 0; k <= 0x80; ++k) {  // slot 0x80 is still inside the image: a parameter of 0x80 must be refused, not looked up
      Both<uint32_t>(0x64 + size_t(k) * 0x568, r.u(16));
      Both<uint32_t>(0x5c + size_t(k) * 0x568, uint32_t(r.next()));
    }
    Both<uint32_t>(0x2b54c, uint32_t(r.next()));
    const bool whole = r.chance(40);
    g_s[0].log.clear(), g_s[1].log.clear();
    int which;
    uint64_t want = 0, got = 0;
    if (!whole) {
      which = 0;
      const uint32_t handle = r.u(16), flags = uint32_t(r.next());
      const int32_t slot = r.chance(50) ? -1 : r.chance(80) ? int32_t(r.u(0x80)) : int32_t(r.u(0x100));
      g.nextAlloc = 0;
      want = openSlot(g_s[0].collider, handle, flags, slot);
      g.nextAlloc = 0;
      got = rt::OpenColliderSlot(g_s[1].collider, handle, flags, slot, engine);
      opened += want != 0xffffffffull;
    } else {
      which = 1;
      const uint8_t count = r.chance(10) ? 0 : uint8_t(1 + r.u(6));
      BothProc<uint8_t>(0x7c, count);
      BothProc<uint8_t>(0x1000c, uint8_t(r.next()));
      BothProc<uint8_t>(0xa194, uint8_t(r.next()));
      BothProc<uint8_t>(0x9fda, uint8_t(r.next()));
      for (int c = 0; c < 8; ++c) {
        const size_t cand = rt::off::kCandidates + size_t(c) * rt::kCandidateStride;
        BothProc<uint32_t>(cand + 0x24, r.u(16));
        BothProc<uint32_t>(cand + 0xc, r.chance(50) ? 0 : r.u(5));
        BothProc<uint32_t>(cand + 0x10, r.chance(50) ? 0 : r.u(5));
        BothProc<uint32_t>(cand + 0x30, r.chance(30) ? 0x20000000u | uint32_t(r.next()) : uint32_t(r.next()) & ~0x20000000u);
        BothProc<int16_t>(cand + 0x28, r.chance(60) ? int16_t(-1) : r.chance(80) ? int16_t(r.u(0x80)) : int16_t(0x80 + r.u(0x7f)));
        const uint16_t t16 = r.chance(10) ? 1 : uint16_t(r.next() & (r.chance(50) ? 0x1ffu : 0x1fffu));
        BothProc<uint16_t>(0x21b0 + size_t(c) * 2, t16);
      }
      g.nextAlloc = 0;
      for (int c = 0; c < 6 && getenv("RT_DEBUG"); ++c) {
        const size_t cand = rt::off::kCandidates + size_t(c) * rt::kCandidateStride;
        std::fprintf(stderr, "  case %ld cand %d: handle %u slot %d types %04x\n", i, c, get<uint32_t>(g_s[0].proc + cand + 0x24),
                     get<int16_t>(g_s[0].proc + cand + 0x28), get<uint16_t>(g_s[0].proc + 0x21b0 + c * 2));
      }
      requests(g_s[0].proc);
      g.nextAlloc = 0;
      rt::RequestColliderSlots(g_s[1].proc, g_s[1].collider, engine);
    }
    ++t[which].cases, t[which].checks += 3;
    bool bad = std::memcmp(g_s[0].collider, g_s[1].collider, sizeof g_s[0].collider) != 0 ||
               std::memcmp(g_s[0].proc, g_s[1].proc, sizeof g_s[0].proc) != 0 || want != got ||
               g_s[0].log.v != g_s[1].log.v || std::memcmp(g_s[0].mapValue, g_s[1].mapValue, 0x40) != 0;
    allocated += g_s[0].log.v.size() > 0;
    if (bad) {
      ++t[which].bad;
      if (t[which].shown++ < 4) {
        std::fprintf(stderr, "%s case %ld: ret orig %llx port %llx\n", t[which].name, i, (unsigned long long)want, (unsigned long long)got);
        int budget = 5;
        DiffReport("collider", g_s[0].collider, g_s[1].collider, sizeof g_s[0].collider, &budget);
        DiffReport("proc", g_s[0].proc, g_s[1].proc, sizeof g_s[0].proc, &budget);
        if (g_s[0].log.v != g_s[1].log.v) {
          std::fprintf(stderr, "  logs differ (%zu vs %zu bytes)\n", g_s[0].log.v.size(), g_s[1].log.v.size());
          for (int side = 0; side < 2; ++side) {
            std::fprintf(stderr, "   %s:", side ? "port" : "orig");
            for (size_t k = 0; k + 4 <= g_s[side].log.v.size(); k += 4) std::fprintf(stderr, " %u", get<uint32_t>(g_s[side].log.v.data() + k));
            std::fprintf(stderr, "\n");
          }
        }
      }
      std::memcpy(g_s[1].collider, g_s[0].collider, sizeof g_s[0].collider);
      std::memcpy(g_s[1].proc, g_s[0].proc, sizeof g_s[0].proc);
      std::memcpy(g_s[1].mapValue, g_s[0].mapValue, 0x40);
    }
  }
  t[0].report();
  t[1].report();
  std::printf("  %ld slots opened, %ld cases with engine calls\n", opened, allocated);
  return t[0].bad + t[1].bad ? 1 : 0;
}
