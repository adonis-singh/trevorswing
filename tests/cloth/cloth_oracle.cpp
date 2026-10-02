// Oracle of MSM2's Havok Cloth (hcl, SDK 2020.2): a suit's cloth tagfile (model section 0xEFD92E68) loaded by
// msm2::havok::Tagfile, then the exe's own code builds the cloth instance (hclClothData::createInstance 0x4552570).
// Needs the game files.
//
//   cloth_oracle [suit model path]
#include <asm/prctl.h>
#include <signal.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "msm2/assets.h"
#include "msm2/havok_tagfile.h"
#include "oracle.h"

#define MSABI __attribute__((ms_abi))

namespace {

constexpr uint32_t kClothSection = 0xEFD92E68;
// RVAs: hclClothData::createInstance(data, setup) and its setup defaults; the Havok heap (alloc(size),
// free(ptr, size)); .data __tls_index (the exe's TLS slot, read by every Havok timer scope).
constexpr uint64_t kCreateInstance = 0x4552570, kSetupDefaults = 0x45520f0, kAlloc = 0x4783ce0, kFree = 0x4783d80,
                   kTlsIndex = 0xc349cf0;
// hclWorld: cinfo defaults 0x454bf40, ctor 0x454bf50 (0x130 bytes, as PhysicsSystem 0x2bfd820 builds it with cinfo
// byte 0 = 1), addClothInstance 0x454d750. Instance: bind transform set 0x4555000(inst, index, set), set active (+0x164) 0x4554670(inst, on); the current state is +0x160. hclFullClothTask: ctor 0x461eee0(task 0x60, ctx),
// process = hkTask vtable (+0x20) slot 2 0x461f0a0.
constexpr uint64_t kWorldCinfo = 0x454bf40, kWorldCtor = 0x454bf50, kAddInstance = 0x454d750, kBindTransforms = 0x4555000,
                   kSetActive = 0x4554670;
// hclWorld::step 0x454e660(world, taskQueue, threads, dt, memory) over the world's instances (+0x18): it assigns the
// step memory (size from 0x454ca20(world, threads, &shared, &size, instances)) and adds hkTasks to the queue through
// 0x4798570(queue, &handle, task, priority). The tasks are hclFullClothTask, or per state-graph branch tasks between
// a Pre and a Post task (ctors 0x461f770 / 0x461f720; the Post task's hkTask vtable 0x8aaf508). hkTask::process is
// slot 2 of the vtable at task +0x20. hkReferencedObject add/removeReference 0x47816a0 / 0x4781730.
constexpr uint64_t kWorldStep = 0x454e660, kStepMemory = 0x454ca20, kAddTask = 0x4798570, kPostTaskVt = 0x8aaf508,
                   kAddReference = 0x47816a0, kRemoveReference = 0x4781730;
// Insomniac's transform set (vtable 0x5d4f400, 0x38 bytes: +0x18 hkArray<hkMatrix4> transforms, +0x28 their inverse
// transposes), filled with identity (.data 0xaa7f200) by the cloth setup 0x2bdc220.
constexpr uint64_t kTransformSetVt = 0x5d4f400;
// Insomniac's ModelClothInstantiationUtil (vtable 0x5d4f188, 0x28 bytes: +0x18 the setup args {instance, ...}, +0x20
// the result word); hclInstantiationUtil::instantiate 0x454b1d0 creates the instance's buffers by definition type.
constexpr uint64_t kInstantiationUtilVt = 0x5d4f188, kInstantiate = 0x454b1d0;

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

std::vector<uint8_t*> g_tasks;
MSABI void* s_addTask(void*, uint16_t* handle, uint8_t* task, int) {
  ts::Oracle::get().fn<void(MSABI*)(void*)>(kAddReference)(task);
  *handle = uint16_t(g_tasks.size());
  g_tasks.push_back(task);
  return handle;
}

MSABI void* s_alloc(int size) { return std::aligned_alloc(16, (size_t(size) + 15) & ~size_t(15)); }
MSABI void s_free(void* p, int) { std::free(p); }
// Single-threaded: the world's critical sections are no-ops.
MSABI int s_initCs(void*, uint32_t) { return 1; }
MSABI void s_cs(void*) {}
MSABI int s_qpc(int64_t* t) {
  *t = 0;
  return 1;
}
MSABI int s_qpf(int64_t* f) {
  *f = 10000000;
  return 1;
}

// The container allocator .data 0xc2d2b60 (a MemHeapAllocator, vtable 0x8ac53a0, built by the static initializer
// 0x353a20): hkArray storage goes through its vf1 alloc(this, bytes, size_t* bytesOut) and vf2 free(this, p, bytes).
constexpr uint64_t kContainerAllocator = 0xc2d2b60;
MSABI void* s_heapAlloc(void*, size_t n, size_t* out) {
  if (out) *out = n;
  return std::aligned_alloc(16, (n + 15) & ~size_t(15));
}
MSABI void s_heapFree(void*, void* p, size_t) { std::free(p); }
template <int I>
MSABI void s_heapSlot() {
  std::fprintf(stderr, "cloth_oracle: container allocator vf%d called\n", I);
  std::abort();
}
void* g_heapVt[13] = {(void*)&s_heapSlot<0>, (void*)&s_heapAlloc, (void*)&s_heapFree, (void*)&s_heapSlot<3>,
                      (void*)&s_heapSlot<4>, (void*)&s_heapSlot<5>, (void*)&s_heapSlot<6>, (void*)&s_heapSlot<7>,
                      (void*)&s_heapSlot<8>, (void*)&s_heapSlot<9>, (void*)&s_heapSlot<10>, (void*)&s_heapSlot<11>,
                      (void*)&s_heapSlot<12>};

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
  const std::string model = argc > 1 ? argv[1] : "characters/hero/hero_peterparker/hero_peterparker.model";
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
  o.exe.patch_jump(kAlloc, (const void*)&s_alloc);
  o.exe.patch_jump(kFree, (const void*)&s_free);
  o.exe.ref<void**>(kContainerAllocator) = g_heapVt;
  o.exe.patch_jump(kAddTask, (const void*)&s_addTask);
  o.exe.set_import("kernel32.dll!InitializeCriticalSectionAndSpinCount", (const void*)&s_initCs);
  o.exe.set_import("kernel32.dll!EnterCriticalSection", (const void*)&s_cs);
  o.exe.set_import("kernel32.dll!LeaveCriticalSection", (const void*)&s_cs);
  o.exe.set_import("kernel32.dll!DeleteCriticalSection", (const void*)&s_cs);
  o.exe.set_import("kernel32.dll!QueryPerformanceCounter", (const void*)&s_qpc);
  o.exe.set_import("kernel32.dll!QueryPerformanceFrequency", (const void*)&s_qpf);

  msm2::assets::Archives a(std::string(std::getenv("HOME")) + "/Games/MSM2");
  const std::vector<uint8_t> asset = a.Extract(model);
  msm2::assets::Dat1 d(asset);
  msm2::havok::Tagfile tag(d.Section(kClothSection));
  tag.setVtables([&](const std::string& t) { return o.exe.base + msm2::havok::VtableRva(t); });
  uint8_t* world = static_cast<uint8_t*>(s_alloc(0x130));
  uint8_t cinfo[8] = {};
  o.fn<void(MSABI*)(void*)>(kWorldCinfo)(cinfo);
  cinfo[0] = 1;
  o.fn<void(MSABI*)(void*, void*)>(kWorldCtor)(world, cinfo);
  uint8_t* container = tag.object("hclClothContainer");
  // hclClothContainer: +0x18 collidables, +0x28 clothDatas (hkArray: data, size, capacity).
  uint8_t** datas = *reinterpret_cast<uint8_t***>(container + 0x28);
  const int ndata = *reinterpret_cast<int*>(container + 0x30);
  std::printf("%s: %d cloth datas\n", model.c_str(), ndata);
  std::vector<uint8_t*> insts;
  for (int i = 0; i < ndata; i++) {
    alignas(16) uint8_t setup[0x100] = {};
    o.fn<void(MSABI*)(void*)>(kSetupDefaults)(setup);
    uint8_t* inst = o.fn<uint8_t*(MSABI*)(void*, void*)>(kCreateInstance)(datas[i], setup);
    // hclClothData +0x40 transformSetDefinitions; hclTransformSetDefinition +0x24 numTransforms.
    const int nt = *reinterpret_cast<const int*>(**reinterpret_cast<uint8_t***>(datas[i] + 0x40) + 0x24);
    auto* set = static_cast<uint8_t*>(std::aligned_alloc(16, 0x40));
    std::memset(set, 0, 0x40);
    *reinterpret_cast<uint64_t*>(set) = o.exe.base + kTransformSetVt;
    *reinterpret_cast<uint64_t*>(set + 8) = 0xffffffff;
    *reinterpret_cast<uint64_t*>(set + 0x10) = 1;
    for (int k = 0; k < 2; k++) {
      auto* m = static_cast<float*>(std::aligned_alloc(16, size_t(nt) * 64));
      for (int t = 0; t < nt; t++)
        for (int e = 0; e < 16; e++) m[t * 16 + e] = e % 5 == 0 ? 1.f : 0.f;
      *reinterpret_cast<float**>(set + 0x18 + 0x10 * k) = m;
      *reinterpret_cast<uint32_t*>(set + 0x20 + 0x10 * k) = nt;
      *reinterpret_cast<uint32_t*>(set + 0x24 + 0x10 * k) = nt | 0x80000000u;
    }
    o.fn<void(MSABI*)(void*, int, void*)>(kBindTransforms)(inst, 0, set);
    alignas(16) uint64_t args[16] = {uint64_t(inst), 0, 1};
    uint64_t result = 0;
    uint64_t util[5] = {o.exe.base + kInstantiationUtilVt, 0xffffffff, 1, uint64_t(args), uint64_t(&result)};
    o.fn<void(MSABI*)(void*)>(kInstantiate)(util);
    if (result != 0) {
      std::fprintf(stderr, "cloth_oracle: instantiate failed %#llx\n", (unsigned long long)result);
      return 1;
    }
    o.fn<void(MSABI*)(void*, void*)>(kAddInstance)(world, inst);
    o.fn<void(MSABI*)(void*, int)>(kSetActive)(inst, 1);
    std::printf("  %s: %d transforms\n",
                reinterpret_cast<const char*>(*reinterpret_cast<uint64_t*>(datas[i] + 0x18) & ~1ull), nt);
    insts.push_back(inst);
  }
  uint8_t shared = 0;
  uint32_t memSize = 0;
  o.fn<void(MSABI*)(void*, int, uint8_t*, uint32_t*, void*)>(kStepMemory)(world, 1, &shared, &memSize, world + 0x18);
  void* mem = std::aligned_alloc(128, (memSize + 127) & ~127u);
  std::printf("step memory %u bytes\n", memSize);
  alignas(16) static uint8_t queue[0x1000];
  for (int frame = 0; frame < 30; frame++) {
    g_tasks.clear();
    o.fn<void(MSABI*)(void*, void*, int, float, void*)>(kWorldStep)(world, queue, 1, 1.f / 60, mem);
    std::stable_partition(g_tasks.begin(), g_tasks.end(),
                          [&](uint8_t* t) { return *reinterpret_cast<uint64_t*>(t + 0x20) != o.exe.base + kPostTaskVt; });
    for (uint8_t* t : g_tasks) {
      uint8_t* task = t + 0x20;
      (*reinterpret_cast<void(MSABI***)(void*)>(task))[2](task);
      o.fn<void(MSABI*)(void*)>(kRemoveReference)(t);
    }
    std::printf("frame %d: %zu tasks\n", frame, g_tasks.size());
    uint8_t* buf = (*reinterpret_cast<uint8_t***>(insts[0] + 0x20))[1];
    const float* v = *reinterpret_cast<float**>(buf + 0x18);
    const int nv = *reinterpret_cast<int*>(buf + 0x20);
    double sum[3] = {};
    for (int k = 0; k < nv; k++)
      for (int c = 0; c < 3; c++) sum[c] += v[k * 4 + c];
    std::printf("  v0 %.4f %.4f %.4f mean %.4f %.4f %.4f\n", v[0], v[1], v[2], sum[0] / nv, sum[1] / nv, sum[2] / nv);
  }
  return 0;
}
