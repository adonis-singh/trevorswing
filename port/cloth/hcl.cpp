#include "msm2/cloth_hcl.h"
#include "msm2/bitmap.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#include <string>

#include "../../engine/src/core/lifted/crt.h"
#include "msm2/math.h"
#include "tse/simd.h"

namespace msm2::hcl {
namespace lifted {

// The Havok thread state the code reaches through gs: TEB +0x58 the TLS array, slot __tls_index (.data 0xc349cf0,
// 0); the TLS block +0x164 its initialized flag, +0xe8 the hkThread: +8 its hkLifoAllocator (+0x10 largest slab
// allocation, +0x18 cursor, +0x20 end, +0x40/+0x50/+0x58 its fallback allocators), +0x10 its hkMonitorStream (+8
// cursor == +0x18 end: timers record nothing).
alignas(16) uint8_t g_teb[0x100];
alignas(16) uint8_t g_tls[0x200];
alignas(16) uint8_t g_hkThread[0x40];
alignas(16) uint64_t g_monitor[4];
alignas(16) uint64_t g_lifo[12];
uint64_t g_tlsArray[1];
constexpr uint64_t kLifoBytes = 64ull << 20;
// Every hkMemoryAllocator the code calls is the host heap (the calls are clothHeapAlloc / clothHeapFree); the code
// still loads the allocator's vtable before the call. Its fallbacks and container allocator indirection
// (0xaa7ef90 -> 0xc2d2b60) point at this one.
const uint64_t g_noSlots[16] = {};
const uint64_t g_heapObject[1] = {uint64_t(g_noSlots)};
uint8_t* const liftTeb = g_teb;

void put(uint8_t* at, uint64_t v) { std::memcpy(at, &v, 8); }

void threadOnce() {
  static bool done = false;
  if (done) return;
  done = true;
  g_tlsArray[0] = uint64_t(g_tls);
  put(g_teb + 0x58, uint64_t(g_tlsArray));
  g_tls[0x164] = 1;
  put(g_tls + 0xe8, uint64_t(g_hkThread));
  put(g_hkThread + 8, uint64_t(g_lifo));
  put(g_hkThread + 0x10, uint64_t(g_monitor));
  g_monitor[1] = g_monitor[3] = uint64_t(g_monitor);
  g_lifo[2] = kLifoBytes;
  g_lifo[3] = uint64_t(::operator new(kLifoBytes, std::align_val_t(128)));
  g_lifo[4] = g_lifo[3] + kLifoBytes;
  g_lifo[8] = g_lifo[10] = g_lifo[11] = uint64_t(g_heapObject);
}

// The Havok heap (0x4783ce0 alloc(size), 0x4783d80 free(p, size)) and every hkMemoryAllocator the code calls
// through (vf1 alloc(this, bytes, size_t* bytesOut), vf2 free(this, p, bytes)): the host heap.
std::atomic<size_t> g_liveAllocations = 0;
uint64_t clothHostAlloc(size_t size) {
  const auto p = uint64_t(::operator new(size, std::align_val_t(16)));
  g_liveAllocations.fetch_add(1, std::memory_order_relaxed);
  return p;
}
uint64_t clothAlloc(uint64_t size) { return clothHostAlloc(uint32_t(size)); }
void clothFree(uint64_t p) {
  if (p) g_liveAllocations.fetch_sub(1, std::memory_order_relaxed);
  ::operator delete(reinterpret_cast<void*>(p), std::align_val_t(16));
}
uint64_t clothHeapAlloc(uint64_t bytes, uint64_t bytesOut) {
  if (bytesOut) std::memcpy(reinterpret_cast<void*>(bytesOut), &bytes, 8);
  return clothHostAlloc(bytes);
}
void clothHeapFree(uint64_t p) { clothFree(p); }

// The hkTaskQueue hclWorld::step adds to (0x4798570(queue, &handle, task, priority)): the tasks in order, each
// referenced as 0x47816a0 does (+0x10 count, when +8 is set), the handle their index.
std::vector<uint64_t> g_tasks;
uint64_t clothAddTask(uint64_t handle, uint64_t task) {
  if (*reinterpret_cast<uint64_t*>(task + 8)) ++*reinterpret_cast<uint64_t*>(task + 0x10);
  const uint16_t h = uint16_t(g_tasks.size());
  std::memcpy(reinterpret_cast<void*>(handle), &h, 2);
  g_tasks.push_back(task);
  return handle;
}

// The glue's per-call scratch (0x2af4490(bytes, 0, 0) inside a 0x2af35f0 scope): a bump buffer reset per call, and
// the model instance its handle lookup 0x2cf61a0 returns.
alignas(16) uint8_t g_scratch[0x1000];
size_t g_scratchUsed = 0;
uint64_t clothScratch(uint64_t bytes) {
  const size_t at = g_scratchUsed;
  g_scratchUsed += (bytes + 15) & ~uint64_t(15);
  if (g_scratchUsed > sizeof g_scratch) std::abort();
  return uint64_t(g_scratch + at);
}
uint64_t clothModelInstance = 0;
// the hclClothContainer the setup's root container lookup 0x4c525e0 returns
uint64_t clothContainer = 0;
// The frame time the frame 0x2bdec70 steps by: .data 0x9f574a8 times the time scale 0x9f574b0.
constexpr uint64_t kFrameTime = 0x9f574a8, kTimeScale = 0x9f574b0;
constexpr float kOne = 1;
// The frame's step 0x2bdbb00(context, world, dt, memory, ...) on the job queue: hclWorld::step on one thread, then
// its tasks (after the definitions of hcl.inc).
size_t g_tasksRun = 0;
void clothStep(uint64_t world, float dt, uint64_t memory);

inline float crtPowf(float x, float y) { return msm2::crt_powf(x, y); }

#include "../../engine/src/core/lifted/runtime.h"

#include "program.inc"

// Code addresses are dispatch identities. Data addresses resolve to the owned constants/type tables above.
uint64_t G(uint64_t rva) {
  if (rva < 0x529a000) return rva;
  const auto* end = std::end(kProgram);
  const auto* found = std::upper_bound(std::begin(kProgram), end, rva,
      [](uint64_t value, const ProgramEntry& entry) { return value < entry.rva; });
  if (found != std::begin(kProgram)) {
    --found;
    if (rva - found->rva < found->bytes) return uint64_t(found->data) + rva - found->rva;
  }
  std::fprintf(stderr, "msm2::hcl: unowned program data %#llx\n", (unsigned long long)rva);
  std::abort();
}
uint64_t liftCode(uint64_t p) { return p; }
[[noreturn]] void liftBadTarget(uint64_t site, uint64_t target) {
  std::fprintf(stderr, "msm2::hcl: call at %#llx to %#llx, which no trace reached\n", (unsigned long long)site,
               (unsigned long long)target);
  std::abort();
}
[[noreturn]] void liftUnreached(uint64_t rva) {
  std::fprintf(stderr, "msm2::hcl: instruction %#llx, which no trace executed\n", (unsigned long long)rva);
  std::abort();
}

#include "hcl.inc"

// hkTask vtable slot 2 (process) of the four cloth tasks: hclFullClothTask, its Pre and Post task of a state graph
// with branches, and the branch task.
constexpr uint64_t kFullProcess = 0x461f0a0, kPreProcess = 0x46202b0, kPostProcess = 0x46200a0,
                   kBranchProcess = 0x461fbe0;

const void* ptr(uint64_t a) { return reinterpret_cast<const void*>(a); }
uint64_t processOf(uint64_t task) {
  return liftCode(*reinterpret_cast<uint64_t*>(*reinterpret_cast<uint64_t*>(task + 0x20) + 0x10));
}

// Post tasks run last; each task is released after it ran.
void clothStep(uint64_t world, float dt, uint64_t memory) {
  // hkTaskGraph 0x4798040 owns inline arrays; vf3 0x4798b60 resets dependency edges after completion.
  alignas(16) uint8_t queue[0x4c8]{};
  f461f0a0::clothTaskGraphCtor(queue);
  g_tasks.clear();
  f461f0a0::clothWorldStep(ptr(world), queue, 1, dt, ptr(memory));
  std::stable_partition(g_tasks.begin(), g_tasks.end(), [](uint64_t t) { return processOf(t) != kPostProcess; });
  for (uint64_t t : g_tasks) {
    const void* task = ptr(t + 0x20);
    switch (processOf(t)) {
      case kFullProcess: f461f0a0::clothTaskProcess(task); break;
      case kPreProcess: f461f0a0::clothPreTaskProcess(task); break;
      case kPostProcess: f461f0a0::clothPostTaskProcess(task); break;
      case kBranchProcess: f461f0a0::clothBranchTaskProcess(task); break;
      default: liftBadTarget(0, processOf(t));
    }
    f461f0a0::clothRemoveReference(ptr(t));
  }
  g_tasksRun += g_tasks.size();
  f461f0a0::clothTaskGraphReset(queue);
  f461f0a0::clothTaskGraphDtor(queue);
}

}  // namespace lifted

using namespace lifted;

uint64_t address(uint64_t rva) { return G(rva); }

size_t liveAllocations() { return g_liveAllocations.load(std::memory_order_relaxed); }
void removeRecord(void* system, uint32_t handle) { f461f0a0::clothRemoveRecord(system, handle); }
void worldDtor(void* world) { f461f0a0::clothWorldDtor(world); }

void worldCtor(void* world, const void* cinfo) {
  threadOnce();
  f461f0a0::clothWorldCtor(world, cinfo);
}
void setup(void* system, uint32_t handle, void* modelInstance, void* container) {
  g_scratchUsed = 0;
  clothModelInstance = uint64_t(modelInstance);
  clothContainer = uint64_t(container);
  f461f0a0::clothSetup(system, handle);
}
size_t frame(void* system, void* modelInstance, float dt) {
  g_scratchUsed = 0;
  g_tasksRun = 0;
  clothModelInstance = uint64_t(modelInstance);
  std::memcpy(reinterpret_cast<void*>(G(kFrameTime)), &dt, 4);
  std::memcpy(reinterpret_cast<void*>(G(kTimeScale)), &kOne, 4);
  f461f0a0::clothFrame(system);
  return g_tasksRun;
}
void postStep(void* system, void* modelInstance) {
  g_scratchUsed = 0;
  clothModelInstance = uint64_t(modelInstance);
  f461f0a0::clothFinishFrame(system);
}
void worldGravity(void* record, const void* source) {
  f461f0a0::clothWorldGravity(record, source);
}

}  // namespace msm2::hcl
