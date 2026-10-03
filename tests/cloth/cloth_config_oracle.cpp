// Native model allocator2b13070, PhysicsComponent2be2b59/2be3ce7 and suit365e00e
// config blocks. Only allocation and unrelated custom-physics defaults are boundaries.
#include <algorithm>
#include <array>
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

#include "msm2/animgraph.h"
#include "msm2/cloth.h"
#include "oracle.h"
#include "take.h"

#define MSABI __attribute__((ms_abi))
extern "C" void PhysicsClothFieldsOriginal(void* component, const void* config, const void* entry);
extern "C" void BodyClothFieldsOriginal(void* component, void* config, const void* entry);
extern "C" void PartClothFieldsOriginal(void* component, void* config, uint32_t helperPlaced, const void* entry);
// These isolated blocks contain no calls/stack temporaries; return at the first
// following instruction, with exactly the original component/config registers.
asm(R"(
.text
.global PhysicsClothFieldsOriginal
.type PhysicsClothFieldsOriginal,@function
PhysicsClothFieldsOriginal:
  push %rbx
  mov %rdi,%rbx
  mov %rsi,%rdi
  call *%rdx
  pop %rbx
  ret
.size PhysicsClothFieldsOriginal,.-PhysicsClothFieldsOriginal
.global BodyClothFieldsOriginal
.type BodyClothFieldsOriginal,@function
BodyClothFieldsOriginal:
  mov %rsi,%rcx
  mov %rdi,%rsi
  sub $8,%rsp
  call *%rdx
  add $8,%rsp
  ret
.size BodyClothFieldsOriginal,.-BodyClothFieldsOriginal
.global PartClothFieldsOriginal
.type PartClothFieldsOriginal,@function
PartClothFieldsOriginal:
  push %rbp
  push %r15
  sub $0x308,%rsp
  mov %rcx,%r8
  mov %rdi,%r15
  mov %rsi,%rcx
  mov %rsp,%rbp
  mov %dl,0x278(%rbp)
  call *%r8
  add $0x308,%rsp
  pop %r15
  pop %rbp
  ret
.size PartClothFieldsOriginal,.-PartClothFieldsOriginal
)");

namespace {
using namespace msm2::cloth;
template<class T> T get(const void* p, size_t off) { T v; std::memcpy(&v, static_cast<const uint8_t*>(p) + off, sizeof v); return v; }
template<class T> void put(void* p, size_t off, T v) { std::memcpy(static_cast<uint8_t*>(p) + off, &v, sizeof v); }
std::vector<uint8_t> allocation;
MSABI void* Allocate(size_t bytes, const char*, uint32_t) { allocation.assign(bytes, 0xcc); return allocation.data(); }
MSABI void* Memset(void* pointer, int value, size_t bytes) { return std::memset(pointer, value, bytes); }
MSABI void Boundary() {}
uint64_t rng = 0x231d4be72;
uint32_t draw() { rng = rng * 6364136223846793005ull + 1442695040888963407ull; return uint32_t(rng >> 32); }
auto bytes(const Config& c) { return std::span<const uint8_t>(reinterpret_cast<const uint8_t*>(&c), sizeof c); }
}

int main() {
  ts::Oracle& o = ts::Oracle::get();
  o.exe.patch_jump(0x2ed4c00, (const void*)&Boundary);
  o.exe.patch_jump(0x2ed4d00, (const void*)&Boundary);
  o.exe.patch_jump(0x2af3e10, (const void*)&Allocate);
  o.exe.patch_jump(0x506fc05, (const void*)&Memset);
  for (const uint64_t rva : {0x2be2b96, 0x2be3d1b, 0x365e039})
    *reinterpret_cast<uint8_t*>(o.exe.base + rva) = 0xc3;
  std::array<uint8_t,0x160> defaults{};
  using Init = MSABI void (*)(void*);
  o.fn<Init>(0x2f27800)(defaults.data());
  const PhysicsConfig physicsDefaults;
  ts::Checker k{"cloth_config_oracle"};
  k.eq_f32(physicsDefaults.teleportDistance, get<float>(defaults.data(), 0x14), "physics teleport default", 0);
  k.eq_u32(physicsDefaults.warmupSteps, defaults[0x18], "physics settle iterations default", 0);
  k.eq_u32(physicsDefaults.warmupFrames, defaults[0x19], "physics settling frame count default", 0);
  k.eq_u32(physicsDefaults.settleOnSpawn, defaults[0x1a], "physics settle flag default", 0);
  std::array<uint8_t,0x180> model{};
  std::array<uint8_t,0xe0> instance{};
  put(instance.data(), 0x80, uint64_t(model.data()));
  put(model.data(), 0x168, uint64_t(1));
  put(model.data(), 0x4c, uint16_t(1));
  using AllocConfig = MSABI const Config* (*)(void*);
  const Config* modelDefault = o.fn<AllocConfig>(0x2b13070)(instance.data());
  k.eq_bytes(bytes(Config{}), bytes(*modelDefault), "model allocator default", 0);

  const msm2::assets::Archives archives(std::string(std::getenv("HOME")) + "/Games/MSM2");
  for (const char* hero : {"peter", "miles"}) {
    const auto physics = LoadPhysicsConfig(archives, msm2::animgraph::HeroActor(hero));
    // Independent Python actor reader: both serialized only ClothTeleportDistance=2;
    // the other three consumed settings are native PhysicsComponentPrius defaults.
    k.eq_f32(physics.teleportDistance, 2, hero, 0);
    k.eq_u32(physics.warmupSteps, 8, hero, 0);
    k.eq_u32(physics.warmupFrames, 1, hero, 0);
    k.eq_u32(physics.settleOnSpawn, 0, hero, 0);
  }
  const std::string take = "data/recordings/dev/cloth-arachknight2";
  if (std::filesystem::exists(take + "/rec.bin")) {
    const auto takes = loadClothTakes(take, archives);
    const auto hero = std::find_if(takes.begin(), takes.end(), [](const ClothTake& t) {
      return t.model == "characters/hero/hero_spiderman_arachknight/hero_spiderman_arachknight.model";
    });
    if (hero == takes.end() || hero->calls.empty() || hero->calls.front().pre_dump("config").size() < sizeof(Config)) return 2;
    const auto physics = LoadPhysicsConfig(archives, msm2::animgraph::HeroActor("peter"));
    k.eq_bytes(bytes(PartConfig(physics, true)), bytes(hero->config()), "arachknight creation recording", 0);
    std::printf("creation take: %zu owned hero fill calls; first config checked\n", hero->calls.size());
  }
  const uint32_t special[] = {0, 0x80000000, 0x00000001, 0x007fffff, 0x00800000, 0x3f800000,
                              0x40000000, 0x41800000, 0x7f7fffff, 0x7f800000, 0xff800000,
                              0x7fc01234, 0xffc54321, 0x7f801234};
  for (const uint32_t mode : {uint32_t(0x1f80), uint32_t(0x9fc0)}) {
    simd::setcsr(mode);
    for (uint64_t i = 0; i < 200000; ++i) {
      PhysicsConfig physics;
      physics.teleportDistance = std::bit_cast<float>(i % 3 ? draw() : special[draw() % std::size(special)]);
      physics.warmupSteps = uint8_t(draw());
      physics.warmupFrames = uint8_t(draw());
      physics.settleOnSpawn = draw() & 1;
      auto config = defaults;
      put(config.data(), 0x14, physics.teleportDistance);
      config[0x18] = physics.warmupSteps;
      config[0x19] = physics.warmupFrames;
      config[0x1a] = physics.settleOnSpawn;
      std::array<uint8_t,0x400> component{};
      component[0x3f9] = uint8_t(draw());
      PhysicsClothFieldsOriginal(component.data(), config.data(), reinterpret_cast<const void*>(o.exe.base + 0x2be2b59));
      Config prior;
      prior.flags = uint8_t(draw());
      prior.warmupSteps = uint8_t(draw());
      prior.warmupFrames = uint8_t(draw());
      prior.pad = uint8_t(draw());
      prior.teleportSquared = std::bit_cast<float>(i % 3 ? draw() : special[draw() % std::size(special)]);
      Config original = prior;
      BodyClothFieldsOriginal(component.data(), &original, reinterpret_cast<const void*>(o.exe.base + 0x2be3ce7));
      k.eq_bytes(bytes(BodyConfig(physics, prior)), bytes(original), "body existing config", i);
      for (const bool helper : {false, true}) {
        original = prior;
        PartClothFieldsOriginal(component.data(), &original, helper, reinterpret_cast<const void*>(o.exe.base + 0x365e00e));
        k.eq_bytes(bytes(PartConfig(physics, helper, prior)), bytes(original), "suit creation config", i);
      }
    }
  }
  ts::set_game_mxcsr();
  return k.report();
}
