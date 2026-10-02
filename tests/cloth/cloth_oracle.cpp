// Oracle of MSM2's Havok Cloth (hcl, SDK 2020.2): a suit's cloth tagfile (model section 0xEFD92E68) loaded by
// msm2::havok::Tagfile, then the exe's own code builds the cloth instance (hclClothData::createInstance 0x4552570).
// Needs the game files.
//
//   cloth_oracle [suit model path]
#include <asm/prctl.h>
#include <signal.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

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

alignas(16) uint8_t g_teb[0x2000];
alignas(16) uint8_t g_tls[0x1000];
alignas(16) uint8_t g_hkThread[0x400];
uint64_t g_tlsArray[1];
uint64_t g_exeBase;

MSABI void* s_alloc(int size) { return std::aligned_alloc(16, (size_t(size) + 15) & ~size_t(15)); }
MSABI void s_free(void* p, int) { std::free(p); }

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
  if (o.exe.ref<uint32_t>(kTlsIndex) != 0) std::abort();
  if (syscall(SYS_arch_prctl, ARCH_SET_GS, teb) != 0) std::abort();
  o.exe.patch_jump(kAlloc, (const void*)&s_alloc);
  o.exe.patch_jump(kFree, (const void*)&s_free);
  o.exe.ref<void**>(kContainerAllocator) = g_heapVt;

  msm2::assets::Archives a(std::string(std::getenv("HOME")) + "/Games/MSM2");
  const std::vector<uint8_t> asset = a.Extract(model);
  msm2::assets::Dat1 d(asset);
  msm2::havok::Tagfile tag(d.Section(kClothSection));
  tag.setVtables([&](const std::string& t) { return o.exe.base + msm2::havok::VtableRva(t); });
  uint8_t* container = tag.object("hclClothContainer");
  // hclClothContainer: +0x18 collidables, +0x28 clothDatas (hkArray: data, size, capacity).
  uint8_t** datas = *reinterpret_cast<uint8_t***>(container + 0x28);
  const int ndata = *reinterpret_cast<int*>(container + 0x30);
  std::printf("%s: %d cloth datas\n", model.c_str(), ndata);
  for (int i = 0; i < ndata; i++) {
    alignas(16) uint8_t setup[0x100] = {};
    o.fn<void(MSABI*)(void*)>(kSetupDefaults)(setup);
    uint8_t* inst = o.fn<uint8_t*(MSABI*)(void*, void*)>(kCreateInstance)(datas[i], setup);
    std::printf("  data %d %s: instance %p\n", i, reinterpret_cast<const char*>(*reinterpret_cast<uint64_t*>(datas[i] + 0x18) & ~1ull), (void*)inst);
  }
  return 0;
}
