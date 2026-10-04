// Oracle of MSM2's suit cloth: a suit's msm2::cloth::Rig (Havok Cloth 2020.2 and Insomniac's cloth system around
// it) on the bind pose under a moving root, built and stepped at 60 Hz by the exe's own code. Needs the game files.
//
//   cloth_oracle [--frames N] [--warmup] [--gravity-cycles] [--trace FILE [--trace-from RVAS] | --lifted] [suit model | --take DIR]
//
// --trace FILE: single-steps every exe call and writes the executed instruction RVAs (hex, one per line), for
// re/lift_msm2.py --executed, and to FILE.edges every non-sequential step "from to" (indirect call targets).
// --trace-from RVAS: single-steps only from the first execution of one of these instructions (hex RVAs, an int3 on
// each) to the end of that exe call, so long runs record the paths a lift has not seen at full speed elsewhere.
// --take DIR: the rigs follow the hero cloth record of a cloth take (take.h) instead, all of its frames by default.
// --lifted: builds a second rig with msm2::hcl (the lifted port, with owned constants and vtables), steps both
// and compares the joint matrices and every instance buffer's positions and normals bitwise each frame; exits 1 on
// the first difference.
#include <asm/prctl.h>
#include <signal.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <set>
#include <span>
#include <string>
#include <vector>

#include "msm2/assets.h"
#include "msm2/cloth.h"
#include "msm2/suit_pose.h"
#include "msm2/cloth_hcl.h"
#include "msm2/havok_tagfile.h"
#include "oracle.h"
#include "take.h"

#define MSABI __attribute__((ms_abi))

namespace {

// RVAs: the Havok heap (alloc(size), free(ptr, size)); .data __tls_index (the exe's TLS slot, read by every Havok
// timer scope).
constexpr uint64_t kAlloc = 0x4783ce0, kFree = 0x4783d80, kTlsIndex = 0xc349cf0;
// hclWorld ctor 0x454bf50 (0x130 bytes; cinfo {1, 1}: the defaults 0x454bf40, byte 0 set as PhysicsSystem
// 0x2bfd820 does).
constexpr uint64_t kWorldCtor = 0x454bf50;
// hclWorld::step 0x454e660(world, taskQueue, threads, dt, memory) over the world's instances (+0x18): it assigns the
// step memory (the frame takes it from the thread's hkLifoAllocator) and adds hkTasks to the queue through
// 0x4798570(queue, &handle, task, priority). The tasks are hclFullClothTask, or per state-graph branch tasks between
// a Pre and a Post task (ctors 0x461f770 / 0x461f720; the Post task's hkTask vtable 0x8aaf508). hkTask::process is
// slot 2 of the vtable at task +0x20. hkReferencedObject add/removeReference 0x47816a0 / 0x4781730.
constexpr uint64_t kWorldStep = 0x454e660, kAddTask = 0x4798570, kPostTaskVt = 0x8aaf508,
                   kAddReference = 0x47816a0, kRemoveReference = 0x4781730;
// Insomniac's cloth system frame and post-step (msm2/cloth_hcl.h frame / postStep; frame time .data 0x9f574a8, time
// scale 0x9f574b0), with the host's active record list (0x308fcf0 count, 0x308fab0 handles and record indices),
// scratch scope (0x2af35f0 / 0x2af3660) and allocator (0x2af4490), model instance lookup (0x2cf61a0) and job queue
// (0x2bdbae0 its threads, 1; 0x2bdbb00(context, world, dt, memory, instances, threads) the step on it), as
// re/cloth/lift.sh has them.
constexpr uint64_t kFrame = 0x2bdec70, kPostStep = 0x2be0880, kFrameTime = 0x9f574a8, kTimeScale = 0x9f574b0,
                   kActiveCount = 0x308fcf0, kActiveList = 0x308fab0, kScopeBegin = 0x2af35f0, kScopeEnd = 0x2af3660,
                   kScratch = 0x2af4490, kModelInstance = 0x2cf61a0, kThreads = 0x2bdbae0, kStep = 0x2bdbb00,
                   kStepWait = 0x2bdbd70;
// Insomniac's setup 0x2bdc220(system, handle) with the host's record pool handle map (one record: 0x308f4a0(map,
// handle, index) keeps the index in the map's first words, 0x308f780(map, handle, &index) finds it), allocations (0x2af3e10(bytes, name, 0); 0x2bdbfc0(allocator, count, data, size,
// &capacity) an hkArray<hkMatrix4>) and root container lookup (0x478c970 the type of a .data type record, here the
// record; 0x4c525e0(container, type, 0): the hclClothContainer, no hkxScene), as re/cloth/lift.sh has them.
constexpr uint64_t kSetup = 0x2bdc220, kPoolFind = 0x308f780, kPoolInsert = 0x308f4a0, kNamedAlloc = 0x2af3e10, kMatrixArray = 0x2bdbfc0, kTypeOf = 0x478c970, kFindObject = 0x4c525e0,
                   kClothContainerType = 0xaa6d530;

alignas(16) uint8_t g_teb[0x2000];
alignas(16) uint8_t g_tls[0x1000];
alignas(16) uint8_t g_hkThread[0x400];
// hkMonitorStream (+8 write cursor, +0x18 end): cursor == end, so the timer scopes record nothing.
alignas(16) uint64_t g_monitor[8];
// hkLifoAllocator (hkThread +8; +0x10 largest slab allocation, +0x18 cursor, +0x20 end, +0x40/+0x50/+0x58 its
// fallback allocators, read by 0x479b9c0 and 0x4783480): one 64 MB slab, so every operator scratch allocation is a
// bump and every free a pop; the fallbacks are the host heap.
alignas(16) uint64_t g_lifo[16];
void* g_hostHeap;
uint64_t g_tlsArray[1];
uint64_t g_exeBase;

// .text spans RVA 0x1000..0x5298b1c.
constexpr uint64_t kTextLo = 0x1000, kTextHi = 0x5298b1c;
bool g_trace = false;
std::set<uint64_t> g_executed;
std::set<std::pair<uint64_t, uint64_t>> g_edges;
uint64_t g_prev = 0;
// --trace-from: instruction RVA -> its first byte, replaced by int3 until it executes.
bool g_traceFrom = false;
std::map<uint64_t, uint8_t> g_watch;
void onTrap(int, siginfo_t* si, void* uc) {
  greg_t* gr = reinterpret_cast<ucontext_t*>(uc)->uc_mcontext.gregs;
  uint64_t rva = uint64_t(gr[REG_RIP]) - g_exeBase;
  if (si->si_code != TRAP_TRACE) {
    const auto w = g_watch.find(--rva);
    if (w == g_watch.end()) std::abort();
    reinterpret_cast<uint8_t*>(g_exeBase)[rva] = w->second;
    g_watch.erase(w);
    gr[REG_RIP]--;
    gr[REG_EFL] |= 0x100;
    g_prev = rva;
  }
  if (rva < kTextLo || rva >= kTextHi) return;
  g_executed.insert(rva);
  if (rva - g_prev > 15) g_edges.insert({g_prev, rva});
  g_prev = rva;
}
int g_tracedDepth = 0;
// --trace: every exe call single-stepped; --trace-from: from a watched instruction to the end of the exe call.
struct Traced {
  Traced() {
    if (g_tracedDepth++ == 0 && g_trace && !g_traceFrom)
      asm volatile("pushfq\n orq $0x100, (%%rsp)\n popfq" ::: "memory", "cc");
  }
  ~Traced() {
    if (--g_tracedDepth == 0 && g_trace) asm volatile("pushfq\n andq $-0x101, (%%rsp)\n popfq" ::: "memory", "cc");
  }
};
// Calls the exe function at rva, single-stepped under --trace.
template <typename F, typename... A>
auto exe(uint64_t rva, A... a) {
  auto f = ts::Oracle::get().fn<F>(rva);
  Traced t;
  return f(a...);
}

std::vector<uint8_t*> g_tasks;
MSABI void* s_addTask(void*, uint16_t* handle, uint8_t* task, int) {
  exe<void(MSABI*)(void*)>(kAddReference, task);
  *handle = uint16_t(g_tasks.size());
  g_tasks.push_back(task);
  return handle;
}

size_t g_tasksRun = 0;
MSABI uint32_t s_threads() { return 1; }
// The frame's step on one thread: hclWorld::step, then its tasks, Post tasks last, each released after it ran.
MSABI void s_step(void*, void* world, float dt, void* memory, void*, uint32_t) {
  alignas(16) uint8_t queue[0x4c8]{};
  exe<void*(MSABI*)(void*)>(0x4798040, queue);
  g_tasks.clear();
  exe<void(MSABI*)(void*, void*, uint32_t, float, void*)>(kWorldStep, world, queue, 1, dt, memory);
  const uint64_t postVt = ts::Oracle::get().exe.base + kPostTaskVt;
  std::stable_partition(g_tasks.begin(), g_tasks.end(),
                        [&](uint8_t* t) { return *reinterpret_cast<uint64_t*>(t + 0x20) != postVt; });
  for (uint8_t* t : g_tasks) {
    uint8_t* task = t + 0x20;
    Traced traced;
    (*reinterpret_cast<void(MSABI***)(void*)>(task))[2](task);
    exe<void(MSABI*)(void*)>(kRemoveReference, t);
  }
  g_tasksRun += g_tasks.size();
  exe<void(MSABI*)(void*)>(0x4798b60, queue);
  exe<void(MSABI*)(void*)>(0x47980b0, queue);
}

size_t g_nativeAllocations = 0;
void* trackedAlloc(size_t size) {
  void* p = std::aligned_alloc(16, (size + 15) & ~size_t(15));
  if (p) ++g_nativeAllocations;
  return p;
}
void trackedFree(void* p) { if (p) --g_nativeAllocations; std::free(p); }
MSABI void* s_alloc(int size) { return trackedAlloc(uint32_t(size)); }
MSABI void s_free(void* p, int) { trackedFree(p); }
MSABI void s_namedFree(void* p) { trackedFree(p); }
MSABI void s_poolRemove(uint32_t* map, uint32_t) { map[0] = 0; }
MSABI uint8_t s_clothSystemAvailable(void*) { return 1; }  // Controlled owned-system availability.
// Single-threaded: the world's critical sections are no-ops.
MSABI int s_initCs(void*, uint32_t) { return 1; }
MSABI void s_cs(void*) {}
MSABI void* s_memset(void* d, int c, size_t n) { return std::memset(d, c, n); }
MSABI int s_qpc(int64_t* t) {
  *t = 0;
  return 1;
}
MSABI int s_qpf(int64_t* f) {
  *f = 10000000;
  return 1;
}
// hkSystemClock ticks 0x47c5140 (rdtsc) and ticks per second 0x47c5150 (calibrated against QPC): 0 and 10 MHz.
constexpr uint64_t kTicks = 0x47c5140, kTicksPerSecond = 0x47c5150;
MSABI uint64_t s_ticks() { return 0; }
MSABI uint64_t s_ticksPerSecond() { return 10000000; }

void* g_modelInstance;
alignas(16) uint8_t g_scratch[0x1000];
size_t g_scratchUsed;
MSABI uint32_t s_activeCount(void*) { return 1; }
MSABI uint32_t s_activeList(void*, uint32_t* handles, uint32_t* records, uint32_t, uint32_t) {
  handles[0] = records[0] = 0;
  return 1;
}
MSABI void* s_scopeBegin(void* scope) { return scope; }
MSABI void s_scopeEnd(void*) {}
// The host runs every cloth task synchronously inside s_step; the warm-up's worker-queue wait has no work left.
MSABI void s_stepWait(void*) {}
MSABI void* s_scratch(size_t bytes, uint64_t, uint64_t) {
  void* p = g_scratch + g_scratchUsed;
  g_scratchUsed += (bytes + 15) & ~size_t(15);
  if (g_scratchUsed > sizeof g_scratch) std::abort();
  return p;
}
MSABI void* s_modelInstance(const void*) { return g_modelInstance; }
void* g_container;
MSABI bool s_poolFind(uint32_t* map, uint32_t, uint32_t* index) {
  if (map[0]) *index = map[1];
  return map[0];
}
MSABI void s_poolInsert(uint32_t* map, uint32_t, uint32_t index, uint32_t) {
  map[0] = 1;
  map[1] = index;
}
MSABI void* s_namedAlloc(size_t bytes, const char*, uint64_t) {
  return trackedAlloc(bytes);
}
MSABI void* s_matrixArray(void*, uint32_t count, void*, uint32_t, uint32_t* capacity) {
  *capacity = count;
  return trackedAlloc(size_t(count) * 64);
}
MSABI const void* s_typeOf(const void* record) { return record; }
MSABI void* s_findObject(void*, const void* type, void*) {
  return type == reinterpret_cast<const void*>(ts::Oracle::get().exe.base + kClothContainerType) ? g_container
                                                                                                  : nullptr;
}

// The container allocator .data 0xc2d2b60 (a MemHeapAllocator, vtable 0x8ac53a0, built by the static initializer
// 0x353a20): hkArray storage goes through its vf1 alloc(this, bytes, size_t* bytesOut) and vf2 free(this, p, bytes).
constexpr uint64_t kContainerAllocator = 0xc2d2b60;
MSABI void* s_heapAlloc(void*, size_t n, size_t* out) {
  if (out) *out = n;
  return trackedAlloc(n);
}
MSABI void s_heapFree(void*, void* p, size_t) { trackedFree(p); }
template <int I>
MSABI void s_heapSlot() {
  std::fprintf(stderr, "cloth_oracle: container allocator vf%d called\n", I);
  std::abort();
}
void* g_heapVt[13] = {(void*)&s_heapSlot<0>, (void*)&s_heapAlloc, (void*)&s_heapFree, (void*)&s_heapSlot<3>,
                      (void*)&s_heapSlot<4>, (void*)&s_heapSlot<5>, (void*)&s_heapSlot<6>, (void*)&s_heapSlot<7>,
                      (void*)&s_heapSlot<8>, (void*)&s_heapSlot<9>, (void*)&s_heapSlot<10>, (void*)&s_heapSlot<11>,
                      (void*)&s_heapSlot<12>};

// 4x4 matrices in hkMatrix4 storage (column-major column-vector, i.e. row-major row-vector: v' = v * M).
using Mat = std::array<double, 16>;
Mat inverse(Mat a) {
  Mat r{};
  for (int i = 0; i < 4; i++) r[i * 5] = 1;
  for (int c = 0; c < 4; c++) {
    int p = c;
    for (int k = c + 1; k < 4; k++)
      if (std::fabs(a[k * 4 + c]) > std::fabs(a[p * 4 + c])) p = k;
    for (int j = 0; j < 4; j++) std::swap(a[c * 4 + j], a[p * 4 + j]), std::swap(r[c * 4 + j], r[p * 4 + j]);
    const double d = a[c * 5];
    for (int j = 0; j < 4; j++) a[c * 4 + j] /= d, r[c * 4 + j] /= d;
    for (int k = 0; k < 4; k++)
      if (k != c) {
        const double f = a[k * 4 + c];
        for (int j = 0; j < 4; j++) a[k * 4 + j] -= f * a[c * 4 + j], r[k * 4 + j] -= f * r[c * 4 + j];
      }
  }
  return r;
}
// The test motion of the model root at frame f: a turn about Y and a forward walk, so the cloth swings.
Mat rootAt(int f) {
  const double a = 0.05 * f, c = std::cos(a), s = std::sin(a);
  return {c, 0, -s, 0, 0, 1, 0, 0, s, 0, c, 0, 0.04 * f * s, 0.02 * std::sin(0.3 * f), 0.04 * f * c, 1};
}

// The exe's calls behind msm2::cloth::Rig.
void* g_nativeSystem = nullptr;
msm2::cloth::Calls exeCalls() {
  msm2::cloth::Calls c;
  c.worldCtor = [](void* w, const void* ci) { exe<void(MSABI*)(void*, const void*)>(kWorldCtor, w, ci); };
  c.setup = [](void* s, uint32_t h, void* m, void* container) {
    g_nativeSystem = s;
    g_scratchUsed = 0;
    g_modelInstance = m;
    g_container = container;
    exe<void(MSABI*)(void*, uint32_t)>(kSetup, s, h);
  };
  c.frame = [](void* s, void* m, float dt) {
    g_scratchUsed = 0;
    g_modelInstance = m;
    g_tasksRun = 0;
    ts::Oracle::get().exe.ref<float>(kFrameTime) = dt;
    ts::Oracle::get().exe.ref<float>(kTimeScale) = 1;
    exe<void(MSABI*)(void*)>(kFrame, s);
    return g_tasksRun;
  };
  c.postStep = [](void* s, void* m) {
    g_scratchUsed = 0;
    g_modelInstance = m;
    exe<void(MSABI*)(void*)>(kPostStep, s);
  };
  c.address = [](uint64_t rva) { return ts::Oracle::get().exe.base + rva; };
  c.finishLoaded = [](std::string_view type, void* object) {
    if (const uint64_t rva = msm2::havok::ClothFinishRva(type)) exe<void(MSABI*)(void*)>(rva, object);
  };
  c.worldGravity = [](void* record, const void* source) { exe<void(MSABI*)(void*, const void*)>(0x2bdf700, record, source); };
  c.removeRecord = [](void* system, uint32_t handle) { exe<void(MSABI*)(void*, uint32_t)>(0x2bdf800, system, handle); };
  c.worldDtor = [](void* world) { exe<void(MSABI*)(void*)>(0x454c1c0, world); };
  return c;
}

// A suit's cloth rig, moved by the bind pose under rootAt at 60 Hz, or by a cloth take's joints, root, record roots
// and dt (from its record's values). Synthetic motion uses RootWind; takes use their recorded sources.
struct Suit {
  std::vector<float> bind, joints, input;  // input: the joints before the frame's step
  const ClothTake* take;
  bool gravityCycles;
  void* nativeSystem = nullptr;
  std::unique_ptr<msm2::cloth::Rig> rig;
  std::unique_ptr<RootWind> wind;
  Suit(const msm2::cloth::Calls& calls, const msm2::assets::Dat1& d, const std::vector<float>& bindJoints,
       const ClothTake* t, bool warmup, bool cycles, const msm2::cloth::Config* overrideConfig = nullptr)
      : bind(bindJoints), joints(bindJoints), take(t), gravityCycles(cycles) {
    const std::array<float, 16> r0 = root(rootAt(0));
    if (take) {
      const auto j = take->calls[0].pre_dump("joints");
      if (j.size() != joints.size() * 4) std::abort();
      std::memcpy(joints.data(), j.data(), j.size());
    }
    auto config = take ? take->config() : msm2::cloth::Config{};
    if (!take && warmup) config.flags = 0x88;  // creation config of dev/cloth-arachknight2
    if (overrideConfig) config = *overrideConfig;
    rig = std::make_unique<msm2::cloth::Rig>(calls, d, joints.data(), joints.size() / 16,
                                          take ? takeRoot(0) : r0.data(), config);
    if (cycles && calls.setup == exeCalls().setup) nativeSystem = g_nativeSystem;
    wind = std::make_unique<RootWind>(take ? takeRoot(0) : r0.data());
  }
  static std::array<float, 16> root(const Mat& m) {
    std::array<float, 16> f;
    for (int e = 0; e < 16; e++) f[e] = float(m[e]);
    return f;
  }
  const float* takeRoot(int f) const { return reinterpret_cast<const float*>(take->calls[f].pre_dump("minst").data()); }
  void gravity(const msm2::Vec3& source, uint32_t joint, bool jointSpace) {
    if (!nativeSystem) {
      rig->setGravity(source, joint, jointSpace);
      return;
    }
    // Actual reference setters, including original bitmap and simulation calls.
    // System availability and the existing single-record map remain controlled.
    ts::Oracle::get().exe.ref<void*>(0x9f57530) = nativeSystem;
    if (jointSpace)
      exe<void(MSABI*)(void*, uint32_t, const void*, uint32_t)>(0x2bdf650, nativeSystem, 0, &source, joint);
    else
      exe<void(MSABI*)(void*, uint32_t, const void*)>(0x2bdf5a0, nativeSystem, 0, &source);
  }
  size_t step(int f) {
    if (!take) {
      std::copy(bind.begin(), bind.end(), joints.begin());
      input = joints;
      const std::array<float, 16> r = root(rootAt(f));
      if (gravityCycles) {
        switch ((f % 80) / 20) {
          case 0: gravity({-0.f, -9.8f, -0.f}, 0xb11bab9, true); break;
          case 1: gravity({-0.f, -9.8f, -0.f}, 0, false); break;
          case 2: gravity({3, 0, -7}, 0, false); break;
          case 3: gravity({0, 0, 9.8f}, 0xb11bab9, true); break;
        }
      }
      if (wind) wind->apply(*rig, r.data(), 1.f / 60);
      return rig->beginFrame(r.data(), 1.f / 60);
    }
    const ts::Call& c = take->calls[f];
    const std::span<const uint8_t> j = c.pre_dump("joints");
    if (j.size() != joints.size() * 4) std::abort();
    std::memcpy(joints.data(), j.data(), j.size());
    input = joints;
    std::memcpy(rig->record(), c.pre_dump("record").data(), 0x80);
    take->sources(*rig, f);
    return rig->beginFrame(takeRoot(f), take->dt.at(c.frame));
  }
};

// The first difference between two suits' instance buffers (instance +0x20 hkArray<hclBuffer*>; a buffer's +0x18
// positions and +0x40 normals, hkArray<hkVector4>), transform sets and joint matrices, in the order the step
// writes them, or ""; counts the compared floats.
size_t g_compared = 0;
std::string compare(const Suit& a, const Suit& b, bool finished) {
  const std::vector<uint8_t*>&ia = a.rig->instances(), &ib = b.rig->instances();
  // Some hclBuffer arrays alias system+27880 frame memory;2be0880 frees it.
  if (!finished) for (size_t i = 0; i < ia.size(); i++) {
    uint8_t** ba = *reinterpret_cast<uint8_t***>(ia[i] + 0x20);
    uint8_t** bb = *reinterpret_cast<uint8_t***>(ib[i] + 0x20);
    const uint32_t nb = *reinterpret_cast<uint32_t*>(ia[i] + 0x28);
    if (nb != *reinterpret_cast<uint32_t*>(ib[i] + 0x28)) return "instance " + std::to_string(i) + " buffer count";
    for (uint32_t k = 0; k < nb; k++)
      for (int off : {0x18, 0x40}) {
        const std::string where =
            "instance " + std::to_string(i) + " buffer " + std::to_string(k) + " +" + std::to_string(off);
        if (!ba[k] != !bb[k]) return where + " presence";
        if (!ba[k]) continue;
        const float* pa = *reinterpret_cast<float**>(ba[k] + off);
        const float* pb = *reinterpret_cast<float**>(bb[k] + off);
        const uint32_t n = *reinterpret_cast<uint32_t*>(ba[k] + off + 8);
        if (!pa != !pb || n != *reinterpret_cast<uint32_t*>(bb[k] + off + 8)) return where + " array";
        if (!pa) continue;
        g_compared += n * 4;
        for (uint32_t v = 0; v < n * 4; v++)
          if (std::memcmp(pa + v, pb + v, 4))
            return where + " element " + std::to_string(v / 4) + "." + std::to_string(v % 4) + ": " +
                   std::to_string(pa[v]) + " vs " + std::to_string(pb[v]);
      }
  }
  if (!finished) return "";
  const std::vector<uint8_t*>&sa = a.rig->transformSets(), &sb = b.rig->transformSets();
  for (size_t i = 0; i < sa.size(); i++)
    for (int off : {0x18, 0x28}) {
      const float* pa = *reinterpret_cast<float* const*>(sa[i] + off);
      const float* pb = *reinterpret_cast<float* const*>(sb[i] + off);
      const uint32_t n = *reinterpret_cast<uint32_t*>(sa[i] + off + 8) * 16;
      g_compared += n;
      for (uint32_t v = 0; v < n; v++)
        if (std::memcmp(pa + v, pb + v, 4))
          return "transform set " + std::to_string(i) + " +" + std::to_string(off) + " transform " +
                 std::to_string(v / 16) + " element " + std::to_string(v % 16) + ": " + std::to_string(pa[v]) +
                 " vs " + std::to_string(pb[v]);
    }
  g_compared += a.joints.size();
  for (size_t v = 0; v < a.joints.size(); v++)
    if (std::memcmp(&a.joints[v], &b.joints[v], 4))
      return "joint " + std::to_string(v / 16) + " element " + std::to_string(v % 16) + ": " +
             std::to_string(a.joints[v]) + " vs " + std::to_string(b.joints[v]);
  return "";
}

void onFault(int sig, siginfo_t* si, void* uc) {
  const uint64_t rip = reinterpret_cast<ucontext_t*>(uc)->uc_mcontext.gregs[REG_RIP];
  const auto& g = reinterpret_cast<ucontext_t*>(uc)->uc_mcontext.gregs;
  std::fprintf(stderr, "cloth_oracle: signal %d at rva %#llx (rip %#llx) address %p rcx %#llx\n  stack:", sig,
               (unsigned long long)(rip - g_exeBase), (unsigned long long)rip, si->si_addr,
               (unsigned long long)g[REG_RCX]);
  const uint64_t* sp = reinterpret_cast<const uint64_t*>(g[REG_RSP]);
  for (int i = 0; i < 256; i++)
    if (sp[i] - g_exeBase - 0x1000 < 0x5297b1c) std::fprintf(stderr, " %#llx", (unsigned long long)(sp[i] - g_exeBase));
  std::fprintf(stderr, "\n");
  std::_Exit(3);
}

}  // namespace

int main(int argc, char** argv) {
  std::string model = "characters/hero/hero_peterparker/hero_peterparker.model", tracePath, watchPath, takeDir;
  int frames = -1;
  int cycles = 1;
  bool lifted = false, warmup = false, gravityCycles = false, partPose = false;
  bool nativePartPose = false;
  for (int k = 1; k < argc; k++) {
    const std::string a = argv[k];
    if (a == "--frames") frames = std::atoi(argv[++k]);
    else if (a == "--cycles") cycles = std::atoi(argv[++k]);
    else if (a == "--trace") tracePath = argv[++k];
    else if (a == "--trace-from") watchPath = argv[++k];
    else if (a == "--lifted") lifted = true;
    else if (a == "--warmup") warmup = true;
    else if (a == "--gravity-cycles") gravityCycles = true;
    else if (a == "--part-pose") partPose = true;
    else if (a == "--native-part-pose") partPose = nativePartPose = true;
    else if (a == "--take") takeDir = argv[++k];
    else model = a;
  }
  if (cycles < 1 || (!takeDir.empty() && cycles != 1)) return 2;
  if (gravityCycles && !takeDir.empty()) return 2;  // recorded sources retain their own mode/history
  if (partPose && (!takeDir.empty() || lifted)) return 2;
  std::setvbuf(stdout, nullptr, _IONBF, 0);
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  g_exeBase = o.exe.base;
  struct sigaction sa {};
  sa.sa_sigaction = onFault;
  sa.sa_flags = SA_SIGINFO;
  sigaction(SIGSEGV, &sa, nullptr);
  sigaction(SIGILL, &sa, nullptr);
  sigaction(SIGBUS, &sa, nullptr);
  struct sigaction st {};
  st.sa_sigaction = onTrap;
  st.sa_flags = SA_SIGINFO;
  sigaction(SIGTRAP, &st, nullptr);

  const uint64_t teb = uint64_t(g_teb);
  std::memcpy(g_teb + 0x30, &teb, 8);
  g_tlsArray[0] = uint64_t(g_tls);
  const uint64_t arr = uint64_t(g_tlsArray);
  std::memcpy(g_teb + 0x58, &arr, 8);
  g_tls[0x164] = 1;
  const uint64_t hk = uint64_t(g_hkThread);
  std::memcpy(g_tls + 0xe8, &hk, 8);
  const uint64_t mon = uint64_t(g_monitor);
  std::memcpy(g_hkThread + 0x10, &mon, 8);
  g_monitor[1] = g_monitor[3] = mon;
  const uint64_t lifo = uint64_t(g_lifo);
  std::memcpy(g_hkThread + 8, &lifo, 8);
  g_lifo[2] = 64ull << 20;
  g_lifo[3] = uint64_t(std::aligned_alloc(128, 64ull << 20));
  g_lifo[4] = g_lifo[3] + (64ull << 20);
  g_hostHeap = g_heapVt;
  g_lifo[8] = g_lifo[10] = g_lifo[11] = uint64_t(&g_hostHeap);
  if (o.exe.ref<uint32_t>(kTlsIndex) != 0) std::abort();
  if (syscall(SYS_arch_prctl, ARCH_SET_GS, teb) != 0) std::abort();
  o.exe.patch_jump(0x2af3ee0, (const void*)&s_namedFree);
  o.exe.patch_jump(0x308f130, (const void*)&s_poolRemove);
  o.exe.patch_jump(kAlloc, (const void*)&s_alloc);
  o.exe.patch_jump(kFree, (const void*)&s_free);
  o.exe.ref<void**>(kContainerAllocator) = g_heapVt;
  o.exe.patch_jump(kAddTask, (const void*)&s_addTask);
  o.exe.patch_jump(kTicks, (const void*)&s_ticks);
  o.exe.patch_jump(kTicksPerSecond, (const void*)&s_ticksPerSecond);
  o.exe.patch_jump(kActiveCount, (const void*)&s_activeCount);
  o.exe.patch_jump(kActiveList, (const void*)&s_activeList);
  o.exe.patch_jump(kScopeBegin, (const void*)&s_scopeBegin);
  o.exe.patch_jump(kScopeEnd, (const void*)&s_scopeEnd);
  o.exe.patch_jump(kScratch, (const void*)&s_scratch);
  o.exe.patch_jump(kModelInstance, (const void*)&s_modelInstance);
  o.exe.patch_jump(kPoolFind, (const void*)&s_poolFind);
  o.exe.patch_jump(0x2bfb8f0, (const void*)&s_clothSystemAvailable);
  o.exe.patch_jump(kPoolInsert, (const void*)&s_poolInsert);
  o.exe.patch_jump(kThreads, (const void*)&s_threads);
  o.exe.patch_jump(kStep, (const void*)&s_step);
  o.exe.patch_jump(kStepWait, (const void*)&s_stepWait);
  o.exe.patch_jump(kNamedAlloc, (const void*)&s_namedAlloc);
  o.exe.patch_jump(kMatrixArray, (const void*)&s_matrixArray);
  o.exe.patch_jump(kTypeOf, (const void*)&s_typeOf);
  o.exe.patch_jump(kFindObject, (const void*)&s_findObject);
  o.exe.set_import("kernel32.dll!InitializeCriticalSectionAndSpinCount", (const void*)&s_initCs);
  o.exe.set_import("kernel32.dll!EnterCriticalSection", (const void*)&s_cs);
  o.exe.set_import("kernel32.dll!LeaveCriticalSection", (const void*)&s_cs);
  o.exe.set_import("kernel32.dll!DeleteCriticalSection", (const void*)&s_cs);
  o.exe.set_import("vcruntime140.dll!memset", (const void*)&s_memset);
  o.exe.set_import("kernel32.dll!QueryPerformanceCounter", (const void*)&s_qpc);
  o.exe.set_import("kernel32.dll!QueryPerformanceFrequency", (const void*)&s_qpf);

  msm2::assets::Archives a(std::string(std::getenv("HOME")) + "/Games/MSM2");
  std::vector<ClothTake> takes;
  if (!takeDir.empty()) {
    takes = loadClothTakes(takeDir, a);
    if (takes.empty()) {
      std::fprintf(stderr, "cloth_oracle: no hero cloth record in %s\n", takeDir.c_str());
      return 1;
    }
    model = takes[0].model;
    const int n = int(takes[0].calls.size());
    frames = frames < 0 ? n : std::min(frames, n);
  }
  if (frames < 0) frames = 30;
  const ClothTake* take = takes.empty() ? nullptr : &takes[0];
  const std::vector<uint8_t> asset = take ? take->asset : a.Extract(model);
  msm2::assets::Dat1 d(asset);
  std::printf("%s\n", model.c_str());
  // Model section 0x2C2CA205: the joints' inverse bind matrices (N x 4x4 f32, hkMatrix4 storage).
  const std::span<const uint8_t> ib = d.Section(0x2C2CA205);
  std::vector<float> bind(ib.size() / 4);
  for (size_t j = 0; j < bind.size() / 16; j++) {
    Mat m;
    for (int e = 0; e < 16; e++) m[e] = reinterpret_cast<const float*>(ib.data())[j * 16 + e];
    const Mat b = inverse(m);
    for (int e = 0; e < 16; e++) bind[j * 16 + e] = float(b[e]);
  }
  g_trace = !tracePath.empty();
  if (!watchPath.empty()) {
    if (!g_trace) std::abort();
    g_traceFrom = true;
    FILE* f = std::fopen(watchPath.c_str(), "r");
    if (!f) std::abort();
    for (unsigned long long r; std::fscanf(f, "%llx", &r) == 1;) {
      uint8_t& b = reinterpret_cast<uint8_t*>(g_exeBase)[r];
      g_watch.emplace(r, b);
      b = 0xcc;
    }
    std::fclose(f);
  }
  for (int cycle = 0; cycle < cycles; ++cycle) {
    const size_t nativeBefore = g_nativeAllocations, liftedBefore = msm2::hcl::liveAllocations();
    const msm2::cloth::PhysicsConfig physics{};
    const auto partConfig = msm2::cloth::PartConfig(physics, false);
    Suit ex(exeCalls(), d, bind, take, warmup, gravityCycles, partPose ? &partConfig : nullptr);
    std::unique_ptr<Suit> lw;
    std::unique_ptr<msm2::pose::Rig> source;
    std::unique_ptr<msm2::pose::PartPose> part;
    const auto matrices = [](const std::vector<float>& f) {
      return std::span<const msm2::pose::Matrix>(reinterpret_cast<const msm2::pose::Matrix*>(f.data()), f.size()/16);
    };
    if (partPose) {
      source = std::make_unique<msm2::pose::Rig>(asset, msm2::assets::AssetId(model));
      const auto r = Suit::root(rootAt(0));
      msm2::pose::Matrix actor; std::memcpy(&actor, r.data(), sizeof actor);
      const auto initial = msm2::cloth::HeroGravityModelsPlaced();
      part = std::make_unique<msm2::pose::PartPose>(*source, asset, source->AssetId(), 0,
                                                  matrices(bind), actor, physics, initial,
                                                  nativePartPose ? exeCalls() : msm2::cloth::lifted());
      ex.rig->setGravity(initial.source, initial.joint, initial.jointSpace);
      ex.wind.reset();
    }
    if (lifted) {
      lw = std::make_unique<Suit>(msm2::cloth::lifted(), d, bind, take, warmup, gravityCycles);
    }
    for (int frame = 0; frame < frames; frame++) {
      // Controlled native source commands, independent of movement. Exercise two
      // wind slots and omitted writes; the game must supply its actual manager outputs.
      std::vector<msm2::pose::WindUpdate> wind;
      if (part && frame % 7 == 0) {
        msm2::cloth::WindSource command{};
        command.dir = {1,0,0}; command.speed = float(frame%13); command.strength = 10; command.enabled = 1;
        wind.push_back({uint32_t(frame % 2 ? 7 : 0), command});
        for (const auto& update : wind) ex.rig->setWind(update.slot, update.source);
      }
      const size_t tasks = ex.step(frame);
      std::printf("frame %d: %zu tasks\n", frame, tasks);
      uint8_t* buf = (*reinterpret_cast<uint8_t***>(ex.rig->instances()[0] + 0x20))[1];
      const float* v = *reinterpret_cast<float**>(buf + 0x18);
      const int nv = *reinterpret_cast<int*>(buf + 0x20);
      double sum[3] = {};
      for (int k = 0; k < nv; k++)
        for (int c = 0; c < 3; c++) sum[c] += v[k * 4 + c];
      std::printf("  v0 %.4f %.4f %.4f mean %.4f %.4f %.4f\n", v[0], v[1], v[2], sum[0] / nv, sum[1] / nv, sum[2] / nv);
      if (lw) {
        const size_t ltasks = lw->step(frame);
        const std::string diff = ltasks == tasks ? compare(ex, *lw, false) : "task count " + std::to_string(ltasks);
        if (!diff.empty()) {
          std::printf("LIFTED MISMATCH frame %d: %s\n", frame, diff.c_str());
          return 1;
        }
      }
      ex.rig->finishFrame();
      if (part) {
        const std::vector<msm2::pose::Matrix> prior(part->Current().begin(), part->Current().end());
        const auto r = Suit::root(rootAt(frame));
        msm2::pose::Matrix actor; std::memcpy(&actor, r.data(), sizeof actor);
        std::optional<msm2::cloth::Gravity> command;
        if (gravityCycles) {
          switch ((frame % 80) / 20) {
            case 0: command = {{-0.f,-9.8f,-0.f},0xb11bab9,true}; break;
            case 1: command = {{-0.f,-9.8f,-0.f},0,false}; break;
            case 2: command = {{3,0,-7},0,false}; break;
            case 3: command = {{0,0,9.8f},0xb11bab9,true}; break;
          }
        }
        const size_t partTasks = part->Advance(matrices(ex.input), actor, 1.f/60, command, wind);
        if (partTasks != tasks || part->Previous().size_bytes() != prior.size()*sizeof(prior[0]) ||
            std::memcmp(part->Previous().data(), prior.data(), part->Previous().size_bytes()) ||
            part->Current().size_bytes() != ex.joints.size()*4 ||
            std::memcmp(part->Current().data(), ex.joints.data(), part->Current().size_bytes())) {
          std::printf("PART POSE MISMATCH frame %d: current/prior/tasks\n", frame);
          return 1;
        }
        g_compared += part->Current().size_bytes()/4 + part->Previous().size_bytes()/4;
      }
      if (lw) {
        lw->rig->finishFrame();
        const auto diff=compare(ex,*lw,true);
        if (!diff.empty()) {
          std::printf("LIFTED MISMATCH frame %d: %s\n",frame,diff.c_str());
          return 1;
        }
      }
      size_t moved = 0;
      for (size_t j = 0; j < ex.joints.size(); j += 16) moved += std::memcmp(&ex.joints[j], &ex.input[j], 64) != 0;
      std::printf("  %zu joints written by the cloth\n", moved);
    }
    if (lw) std::printf("lifted: identical over %d frames, %zu floats compared\n", frames, g_compared);
    if (part) std::printf("part pose: identical over %d frames, %zu matrix words compared\n", frames, g_compared);
    ex.rig.reset();
    if (lw) lw->rig.reset();
    part.reset();
    if (g_nativeAllocations != nativeBefore || msm2::hcl::liveAllocations() != liftedBefore) {
      std::printf("cloth teardown FAIL: native %zu->%zu, lifted %zu->%zu live allocations\n",
                  nativeBefore, g_nativeAllocations, liftedBefore, msm2::hcl::liveAllocations());
      return 1;
    }
    std::printf("cloth teardown PASS: native/lifted owned heap returned to baseline\n");
  }
  if (!tracePath.empty()) {
    FILE* f = std::fopen(tracePath.c_str(), "w");
    for (uint64_t r : g_executed) std::fprintf(f, "%llx\n", (unsigned long long)r);
    std::fclose(f);
    f = std::fopen((tracePath + ".edges").c_str(), "w");
    for (auto [a, b] : g_edges) std::fprintf(f, "%llx %llx\n", (unsigned long long)a, (unsigned long long)b);
    std::fclose(f);
    std::printf("%zu executed instructions -> %s\n", g_executed.size(), tracePath.c_str());
  }
  return 0;
}
