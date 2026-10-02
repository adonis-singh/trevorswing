// Oracle of MSM2's Havok Cloth (hcl, SDK 2020.2): a suit's cloth tagfile (model section 0xEFD92E68) loaded by
// msm2::havok::Tagfile, built into an hclWorld (one instance per cloth data, bound to a transform set that follows
// the bind pose under a moving root) and stepped at 60 Hz by the exe's own code. Needs the game files.
//
//   cloth_oracle [--frames N] [--trace FILE [--trace-from RVAS] | --lifted] [suit model path]
//
// --trace FILE: single-steps every exe call and writes the executed instruction RVAs (hex, one per line), for
// re/lift_msm2.py --executed, and to FILE.edges every non-sequential step "from to" (indirect call targets).
// --trace-from RVAS: single-steps only from the first execution of one of these instructions (hex RVAs, an int3 on
// each) to the end of that exe call, so long runs record the paths a lift has not seen at full speed elsewhere.
// --lifted: builds a second world from a second load of the tagfile with msm2::hcl (the lifted port, on its own
// image from msm2::loadImage), steps both and compares every instance buffer's positions and normals bitwise each frame; exits 1 on the first difference.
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
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <span>
#include <string>
#include <vector>

#include "msm2/assets.h"
#include "msm2/cloth_hcl.h"
#include "msm2/havok_tagfile.h"
#include "msm2/image.h"
#include "oracle.h"

#define MSABI __attribute__((ms_abi))

namespace {

constexpr uint32_t kClothSection = 0xEFD92E68;
// RVAs: hclClothData::createInstance(data, setup) and its setup defaults; the Havok heap (alloc(size),
// free(ptr, size)); .data __tls_index (the exe's TLS slot, read by every Havok timer scope).
constexpr uint64_t kCreateInstance = 0x4552570, kSetupDefaults = 0x45520f0, kAlloc = 0x4783ce0, kFree = 0x4783d80,
                   kTlsIndex = 0xc349cf0;
// hclWorld: ctor 0x454bf50 (0x130 bytes; cinfo {1, 1}: the defaults 0x454bf40, byte 0 set as PhysicsSystem
// 0x2bfd820 does), addClothInstance 0x454d750. Instance: bind transform set 0x4555000(inst, index, set), set active
// (+0x164) 0x4554670(inst, on); the current state is +0x160. hclFullClothTask: ctor 0x461eee0(task 0x60, ctx),
// process = hkTask vtable (+0x20) slot 2 0x461f0a0.
constexpr uint64_t kWorldCtor = 0x454bf50, kAddInstance = 0x454d750, kBindTransforms = 0x4555000,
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
// Insomniac's per-frame transform fill 0x2be2560(record, model instance, root matrix): each transform k of the
// record's sets = joint remap[k]'s matrix (model instance +0xd8) times the root, rows normalized, translation
// relative to the instance origin (+0x150); then 0x4555340 the inverse transposes.
constexpr uint64_t kFillTransforms = 0x2be2560;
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
// hkSystemClock ticks 0x47c5140 (rdtsc) and ticks per second 0x47c5150 (calibrated against QPC): 0 and 10 MHz.
constexpr uint64_t kTicks = 0x47c5140, kTicksPerSecond = 0x47c5150;
MSABI uint64_t s_ticks() { return 0; }
MSABI uint64_t s_ticksPerSecond() { return 10000000; }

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

// The calls that build and step a cloth world: the exe's functions, or msm2::hcl's lifts of them.
struct Api {
  std::function<void(void*, const void*)> worldCtor;
  std::function<void(void*)> setupDefaults;
  std::function<uint8_t*(void*, const void*)> createInstance;
  std::function<void(void*, uint32_t, void*)> bindTransformSet;
  std::function<void(void*)> instantiate;
  std::function<void(void*, void*)> addInstance;
  std::function<void(void*, bool)> setActive;
  std::function<void(void*, uint32_t, uint8_t*, uint32_t*, void*)> stepMemory;
  std::function<void(void*, void*, const float*)> fillTransforms;
  std::function<void(void*, float, void*)> worldStep;
  std::function<size_t()> runTasks;
  uint64_t image;
};

const Api& exeApi() {
  static const Api api = [] {
    Api a;
    a.worldCtor = [](void* w, const void* c) { exe<void(MSABI*)(void*, const void*)>(kWorldCtor, w, c); };
    a.setupDefaults = [](void* s) { exe<void(MSABI*)(void*)>(kSetupDefaults, s); };
    a.createInstance = [](void* d, const void* s) {
      return exe<uint8_t*(MSABI*)(void*, const void*)>(kCreateInstance, d, s);
    };
    a.bindTransformSet = [](void* i, uint32_t k, void* s) {
      exe<void(MSABI*)(void*, uint32_t, void*)>(kBindTransforms, i, k, s);
    };
    a.instantiate = [](void* u) { exe<void(MSABI*)(void*)>(kInstantiate, u); };
    a.addInstance = [](void* w, void* i) { exe<void(MSABI*)(void*, void*)>(kAddInstance, w, i); };
    a.setActive = [](void* i, bool on) { exe<void(MSABI*)(void*, uint32_t)>(kSetActive, i, on); };
    a.stepMemory = [](void* w, uint32_t t, uint8_t* sh, uint32_t* sz, void* in) {
      exe<void(MSABI*)(void*, uint32_t, uint8_t*, uint32_t*, void*)>(kStepMemory, w, t, sh, sz, in);
    };
    a.fillTransforms = [](void* r, void* m, const float* root) {
      exe<void(MSABI*)(void*, void*, const float*)>(kFillTransforms, r, m, root);
    };
    a.worldStep = [](void* w, float dt, void* mem) {
      alignas(16) static uint8_t queue[0x1000];
      g_tasks.clear();
      exe<void(MSABI*)(void*, void*, uint32_t, float, void*)>(kWorldStep, w, queue, 1, dt, mem);
    };
    a.runTasks = [] {
      const uint64_t postVt = ts::Oracle::get().exe.base + kPostTaskVt;
      std::stable_partition(g_tasks.begin(), g_tasks.end(),
                            [&](uint8_t* t) { return *reinterpret_cast<uint64_t*>(t + 0x20) != postVt; });
      for (uint8_t* t : g_tasks) {
        uint8_t* task = t + 0x20;
        Traced traced;
        (*reinterpret_cast<void(MSABI***)(void*)>(task))[2](task);
        exe<void(MSABI*)(void*)>(kRemoveReference, t);
      }
      return g_tasks.size();
    };
    a.image = ts::Oracle::get().exe.base;
    return a;
  }();
  return api;
}

const Api& liftedApi() {
  static const Api api = [] {
    Api a;
    a.worldCtor = msm2::hcl::worldCtor;
    a.setupDefaults = msm2::hcl::setupDefaults;
    a.createInstance = [](void* d, const void* s) { return static_cast<uint8_t*>(msm2::hcl::createInstance(d, s)); };
    a.bindTransformSet = msm2::hcl::bindTransformSet;
    a.instantiate = msm2::hcl::instantiate;
    a.addInstance = msm2::hcl::addInstance;
    a.setActive = msm2::hcl::setActive;
    a.stepMemory = msm2::hcl::stepMemory;
    a.fillTransforms = msm2::hcl::fillTransforms;
    a.worldStep = [](void* w, float dt, void* mem) { msm2::hcl::worldStep(w, 1, dt, mem); };
    a.runTasks = msm2::hcl::runTasks;
    a.image = msm2::hcl::imageAddr(0);
    return a;
  }();
  return api;
}

// A cloth world and the Insomniac objects 0x2be2560 reads: the record (+0xb4 instance count, +0xd0 instances 0x18
// apart, the hclClothInstance first), the model instance (+0x80 model, +0x94 0xffff: no LOD override, +0xd8 joint
// matrices) and the model (+0x138 skeleton, u16 +2 joint count; +0xc0 block, u16 transform list at +0x18 with its
// count at +0x3e; +0x168 the cloth joint remap, model section 0x5A39FAB7).
struct World {
  uint8_t* world;
  std::vector<uint8_t*> insts, sets;
  void* mem;
  std::vector<uint64_t> recordInsts;
  std::vector<uint16_t> list;
  std::vector<uint8_t> remap;
  std::vector<float> joints;
  alignas(16) uint8_t record[0xe0] = {}, minst[0x100] = {}, model[0x180] = {}, c0[0x48] = {}, skeleton[8] = {};
};

constexpr uint32_t kClothRemapSection = 0x5A39FAB7;

void build(World& w, const Api& api, msm2::havok::Tagfile& tag, const msm2::assets::Dat1& d,
           const std::vector<Mat>& bind) {
  w.world = static_cast<uint8_t*>(s_alloc(0x130));
  const uint8_t cinfo[8] = {1, 1};
  api.worldCtor(w.world, cinfo);
  uint8_t* container = tag.object("hclClothContainer");
  // hclClothContainer: +0x18 collidables, +0x28 clothDatas (hkArray: data, size, capacity).
  uint8_t** datas = *reinterpret_cast<uint8_t***>(container + 0x28);
  const int ndata = *reinterpret_cast<int*>(container + 0x30);
  std::printf("%d cloth datas\n", ndata);
  const uint8_t* prevDef = nullptr;
  for (int i = 0; i < ndata; i++) {
    alignas(16) uint8_t setup[0x100] = {};
    api.setupDefaults(setup);
    uint8_t* inst = api.createInstance(datas[i], setup);
    // hclClothData +0x40 transformSetDefinitions; hclTransformSetDefinition +0x18 name, +0x24 numTransforms.
    const uint8_t* def = **reinterpret_cast<uint8_t* const* const*>(datas[i] + 0x40);
    const int nt = *reinterpret_cast<const int*>(def + 0x24);
    // the setup 0x2bdc220 shares one transform set between consecutive cloth datas whose set has the same name
    const auto name = [](const uint8_t* p) {
      return std::string(reinterpret_cast<const char*>(*reinterpret_cast<const uint64_t*>(p + 0x18) & ~1ull));
    };
    if (!prevDef || name(prevDef) != name(def)) {
      auto* set = static_cast<uint8_t*>(std::aligned_alloc(16, 0x40));
      std::memset(set, 0, 0x40);
      *reinterpret_cast<uint64_t*>(set) = api.image + kTransformSetVt;
      *reinterpret_cast<uint64_t*>(set + 8) = 0xffffffff;
      *reinterpret_cast<uint64_t*>(set + 0x10) = 1;
      for (int k = 0; k < 2; k++) {
        *reinterpret_cast<float**>(set + 0x18 + 0x10 * k) =
            static_cast<float*>(std::aligned_alloc(16, size_t(nt) * 64));
        *reinterpret_cast<uint32_t*>(set + 0x20 + 0x10 * k) = nt;
        *reinterpret_cast<uint32_t*>(set + 0x24 + 0x10 * k) = nt | 0x80000000u;
      }
      w.sets.push_back(set);
      for (int k = 0; k < nt; k++) w.list.push_back(uint16_t(k));
    }
    prevDef = def;
    api.bindTransformSet(inst, 0, w.sets.back());
    alignas(16) uint64_t args[16] = {uint64_t(inst), 0, 1};
    uint64_t result = 0;
    uint64_t util[5] = {api.image + kInstantiationUtilVt, 0xffffffff, 1, uint64_t(args), uint64_t(&result)};
    api.instantiate(util);
    if (result != 0) {
      std::fprintf(stderr, "cloth_oracle: instantiate failed %#llx\n", (unsigned long long)result);
      std::exit(1);
    }
    api.addInstance(w.world, inst);
    api.setActive(inst, true);
    std::printf("  %s: %d transforms (%s)\n",
                reinterpret_cast<const char*>(*reinterpret_cast<uint64_t*>(datas[i] + 0x18) & ~1ull), nt,
                name(def).c_str());
    w.insts.push_back(inst);
    w.recordInsts.insert(w.recordInsts.end(), {uint64_t(inst), 0, 0});
  }
  const std::span<const uint8_t> remap = d.Section(kClothRemapSection);
  w.remap.assign(remap.begin(), remap.end());
  // remap header: u16 offset of the joint indices in 16-byte units, u16 their count (all sets back to back)
  const uint16_t* rh = reinterpret_cast<const uint16_t*>(w.remap.data());
  if (rh[1] != w.list.size()) {
    std::fprintf(stderr, "cloth_oracle: remap has %u joints, the sets %zu transforms\n", rh[1], w.list.size());
    std::exit(1);
  }
  w.joints.resize(bind.size() * 16);
  for (size_t j = 0; j < bind.size(); j++)
    for (int e = 0; e < 16; e++) w.joints[j * 16 + e] = float(bind[j][e]);
  const auto put = [](uint8_t* at, const void* p) { std::memcpy(at, &p, 8); };
  *reinterpret_cast<uint16_t*>(w.record + 0xb4) = uint16_t(w.insts.size());
  put(w.record + 0xd0, w.recordInsts.data());
  put(w.minst + 0x80, w.model);
  *reinterpret_cast<uint16_t*>(w.minst + 0x94) = 0xffff;
  put(w.minst + 0xd8, w.joints.data());
  put(w.model + 0x138, w.skeleton);
  *reinterpret_cast<uint16_t*>(w.skeleton + 2) = uint16_t(bind.size());
  put(w.model + 0xc0, w.c0);
  put(w.c0 + 0x18, w.list.data());
  *reinterpret_cast<uint16_t*>(w.c0 + 0x3e) = uint16_t(w.list.size());
  put(w.model + 0x168, w.remap.data());
  uint8_t shared = 0;
  uint32_t memSize = 0;
  api.stepMemory(w.world, 1, &shared, &memSize, w.world + 0x18);
  w.mem = std::aligned_alloc(128, (memSize + 127) & ~127u);
  std::printf("step memory %u bytes\n", memSize);
}

// Frame f: the joints in bind pose under rootAt(f) through Insomniac's fill, then a 1/60 s step.
size_t step(const Api& api, World& w, int f) {
  const Mat root = rootAt(f);
  alignas(16) float r[16];
  for (int e = 0; e < 16; e++) r[e] = float(root[e]);
  api.fillTransforms(w.record, w.minst, r);
  api.worldStep(w.world, 1.f / 60, w.mem);
  return api.runTasks();
}

// The first difference between two worlds' instance buffers (instance +0x20 hkArray<hclBuffer*>; a buffer's
// +0x18 positions and +0x40 normals, hkArray<hkVector4>), or ""; counts the compared floats.
size_t g_compared = 0;
std::string compare(const World& a, const World& b) {
  for (size_t i = 0; i < a.insts.size(); i++) {
    uint8_t** ba = *reinterpret_cast<uint8_t***>(a.insts[i] + 0x20);
    uint8_t** bb = *reinterpret_cast<uint8_t***>(b.insts[i] + 0x20);
    const uint32_t nb = *reinterpret_cast<uint32_t*>(a.insts[i] + 0x28);
    if (nb != *reinterpret_cast<uint32_t*>(b.insts[i] + 0x28)) return "instance " + std::to_string(i) + " buffer count";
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
  std::string model = "characters/hero/hero_peterparker/hero_peterparker.model", tracePath, watchPath;
  int frames = 30;
  bool lifted = false;
  for (int k = 1; k < argc; k++) {
    const std::string a = argv[k];
    if (a == "--frames") frames = std::atoi(argv[++k]);
    else if (a == "--trace") tracePath = argv[++k];
    else if (a == "--trace-from") watchPath = argv[++k];
    else if (a == "--lifted") lifted = true;
    else model = a;
  }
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
  o.exe.patch_jump(kAlloc, (const void*)&s_alloc);
  o.exe.patch_jump(kFree, (const void*)&s_free);
  o.exe.ref<void**>(kContainerAllocator) = g_heapVt;
  o.exe.patch_jump(kAddTask, (const void*)&s_addTask);
  o.exe.patch_jump(kTicks, (const void*)&s_ticks);
  o.exe.patch_jump(kTicksPerSecond, (const void*)&s_ticksPerSecond);
  o.exe.set_import("kernel32.dll!InitializeCriticalSectionAndSpinCount", (const void*)&s_initCs);
  o.exe.set_import("kernel32.dll!EnterCriticalSection", (const void*)&s_cs);
  o.exe.set_import("kernel32.dll!LeaveCriticalSection", (const void*)&s_cs);
  o.exe.set_import("kernel32.dll!DeleteCriticalSection", (const void*)&s_cs);
  o.exe.set_import("kernel32.dll!QueryPerformanceCounter", (const void*)&s_qpc);
  o.exe.set_import("kernel32.dll!QueryPerformanceFrequency", (const void*)&s_qpf);

  msm2::assets::Archives a(std::string(std::getenv("HOME")) + "/Games/MSM2");
  const std::vector<uint8_t> asset = a.Extract(model);
  msm2::assets::Dat1 d(asset);
  std::printf("%s\n", model.c_str());
  msm2::havok::Tagfile tag(d.Section(kClothSection));
  tag.setVtables([&](const std::string& t) { return o.exe.base + msm2::havok::VtableRva(t); });
  // Model section 0x2C2CA205: the joints' inverse bind matrices (N x 4x4 f32, hkMatrix4 storage).
  const std::span<const uint8_t> ib = d.Section(0x2C2CA205);
  std::vector<Mat> bind(ib.size() / 64);
  for (size_t j = 0; j < bind.size(); j++) {
    Mat m;
    for (int e = 0; e < 16; e++) m[e] = reinterpret_cast<const float*>(ib.data())[j * 16 + e];
    bind[j] = inverse(m);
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
  World ew;
  build(ew, exeApi(), tag, d, bind);
  std::unique_ptr<msm2::havok::Tagfile> tag2;
  std::unique_ptr<World> lw;
  if (lifted) {
    msm2::hcl::setImage(msm2::loadImage(std::string(std::getenv("HOME")) + "/Games/MSM2"));
    tag2 = std::make_unique<msm2::havok::Tagfile>(d.Section(kClothSection));
    tag2->setVtables([](const std::string& t) { return msm2::hcl::imageAddr(msm2::havok::VtableRva(t)); });
    lw = std::make_unique<World>();
    build(*lw, liftedApi(), *tag2, d, bind);
  }
  for (int frame = 0; frame < frames; frame++) {
    const size_t tasks = step(exeApi(), ew, frame);
    std::printf("frame %d: %zu tasks\n", frame, tasks);
    uint8_t* buf = (*reinterpret_cast<uint8_t***>(ew.insts[0] + 0x20))[1];
    const float* v = *reinterpret_cast<float**>(buf + 0x18);
    const int nv = *reinterpret_cast<int*>(buf + 0x20);
    double sum[3] = {};
    for (int k = 0; k < nv; k++)
      for (int c = 0; c < 3; c++) sum[c] += v[k * 4 + c];
    std::printf("  v0 %.4f %.4f %.4f mean %.4f %.4f %.4f\n", v[0], v[1], v[2], sum[0] / nv, sum[1] / nv, sum[2] / nv);
    if (lw) {
      const size_t ltasks = step(liftedApi(), *lw, frame);
      const std::string diff = ltasks == tasks ? compare(ew, *lw) : "task count " + std::to_string(ltasks);
      if (!diff.empty()) {
        std::printf("LIFTED MISMATCH frame %d: %s\n", frame, diff.c_str());
        return 1;
      }
    }
  }
  if (lw) std::printf("lifted: identical over %d frames, %zu floats compared\n", frames, g_compared);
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
