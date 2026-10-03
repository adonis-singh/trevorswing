// Original106c260 and wind message callbacks: component flags, output commands,
// root/world choice and no-write frames vs the portable character APIs.
#include <array>
#include <bit>
#include <cstdio>
#include <cstring>
#include <vector>

#include "msm2/cloth_gravity.h"
#include "msm2/cloth_wind.h"
#include "oracle.h"

#define MSABI __attribute__((ms_abi))
namespace {
using namespace msm2;
using namespace msm2::cloth;
template<class T> void put(void* p, size_t off, T v) { std::memcpy(static_cast<uint8_t*>(p) + off, &v, sizeof v); }
alignas(16) std::array<uint8_t,0x58> component{};
std::array<uint8_t,0x100> actor{}, cache{};
std::array<uint8_t,0x80> instance{};
std::array<uint8_t,0x60> skin{};
std::array<std::array<uint8_t,0x70>,8> parts{};
std::array<uint8_t,0x10> controller{};
std::array<uint64_t,13> controllerVtable{};
const HeroGravityInput* input;
uint32_t partCount, wakes;
std::vector<Gravity> writes;
MSABI uint8_t Tm(void*) { return input->tmFlags801 >> 1 & 1; }
MSABI uint8_t Controller(void*, uint32_t flag) { return bool(input->controllerFlags & flag); }
MSABI void* Find(void*, void*) { return skin.data(); }
MSABI void* Part(void*, uint32_t i, uint32_t which) {
  return i < partCount && (i + which) % 3 ? parts[2 * i + which].data() : nullptr;
}
MSABI void World(void*, uint32_t, const Vec3* source) { writes.push_back({*source, 0, false}); }
MSABI void Joint(void*, uint32_t, const Vec3* source, uint32_t joint) { writes.push_back({*source, joint, true}); }
MSABI void Wake(void*, uint32_t flag) { if (flag != 0x10) std::abort(); ++wakes; }
MSABI void Boundary() {}
uint64_t rng = 0x834acd32;
uint32_t draw() { rng = rng * 6364136223846793005ull + 1442695040888963407ull; return uint32_t(rng >> 32); }
float f32() {
  const uint32_t special[] = {0, 0x80000000, 0x00000001, 0x007fffff, 0x00800000, 0x3f800000,
                              0x7f7fffff, 0x7f800000, 0xff800000, 0x7fc01234, 0xffc54321, 0x7f801234};
  const uint32_t n = draw();
  return std::bit_cast<float>(n % 3 ? draw() : special[draw() % std::size(special)]);
}
void eq(ts::Checker& k, const Gravity& a, const Gravity& b, uint64_t frame) {
  k.eq_bytes({reinterpret_cast<const uint8_t*>(&a.source), sizeof a.source},
             {reinterpret_cast<const uint8_t*>(&b.source), sizeof b.source}, "gravity source", frame);
  k.eq_u32(a.joint, b.joint, "gravity joint", frame);
  k.eq_u32(a.jointSpace, b.jointSpace, "gravity space", frame);
}
}

int main() {
  auto& o = ts::Oracle::get();
  // Native identity static initializer294fa0 fills a019990..b0; the file image has only its first1.
  o.fn<MSABI void (*)()>(0x294fa0)();
  o.exe.patch_jump(0x29b9e00, (const void*)&Boundary);
  o.exe.patch_jump(0x29b9ef0, (const void*)&Boundary);
  o.exe.patch_jump(0x11387c0, (const void*)&Tm);
  o.exe.patch_jump(0x29bd860, (const void*)&Find);
  o.exe.patch_jump(0x29bea20, (const void*)&Find);
  o.exe.patch_jump(0x365e4d0, (const void*)&Part);
  o.exe.patch_jump(0x2bdf590, (const void*)&World);
  o.exe.patch_jump(0x2bdf640, (const void*)&Joint);
  o.exe.patch_jump(0x29ba9f0, (const void*)&Wake);
  controllerVtable[12] = uint64_t(&Controller);
  put(controller.data(), 0, uint64_t(controllerVtable.data()));
  put(component.data(), 0x10, uint64_t(actor.data()));
  put(component.data(), 0x48, uint64_t(cache.data()));
  const auto update = o.fn<MSABI void (*)(void*, float)>(0x106c260);
  const auto initialize = o.fn<MSABI void (*)(void*, void*)>(0x106bdf0);
  const auto placed = o.fn<MSABI void (*)(void*)>(0x106c160);
  const uint64_t axesRva[] = {0x106c140, 0x106c150};
  const uint64_t windRva[] = {0x1162690, 0x11626a0, 0x11626b0, 0x11626c0};
  ts::Checker k{"cloth_hero_gravity_oracle"};
  uint64_t frames = 0, commands = 0, held = 0;
  for (const uint32_t mode : {uint32_t(0x1f80), uint32_t(0x9fc0)}) {
    simd::setcsr(mode);
    for (uint64_t i = 0; i < 100000; ++i) {
      HeroGravity state{uint8_t(draw())};
      component[0x50] = state.flags;
      initialize(component.data(), nullptr);
      HeroGravityInit(state);
      k.eq_u32(state.flags, component[0x50], "gravity init flags", i);
      put(component.data(), 0x48, uint64_t(cache.data()));
      std::array<uint8_t,0x78> windComponent{};
      HeroWind wind{};
      wind.flags = uint8_t(draw());
      windComponent[0x74] = wind.flags;
      HeroGravityInput in;
      input = &in;
      partCount = 1 + draw() % 4;  // at least one actual part writer even when body/transform is absent
      put(skin.data(), 0x4c, partCount);
      for (uint32_t f = 0; f < 6; ++f, ++frames) {
        const bool axes = draw() & 1;
        o.fn<MSABI void (*)(void*)>(axesRva[axes])(component.data());
        HeroGravityAxes(state, axes);
        const uint32_t event = draw() % 4;
        wakes = 0;
        o.fn<MSABI void (*)(void*)>(windRva[event])(windComponent.data());
        k.eq_u32(HeroWindMessage(wind, WindEvent(event)), wakes, "wind wake", frames);
        k.eq_u32(wind.flags, windComponent[0x74], "wind message flags", frames);
        in.actorPresent = draw() & 1;
        in.tmPresent = draw() & 1;
        in.tmFlags801 = uint8_t(draw());
        in.controllerPresent = draw() & 1;
        in.controllerFlags = draw();
        for (auto& row : in.actor.r) row = {f32(), f32(), f32(), f32()};
        in.scaleY = f32();
        in.scaleZ = f32();
        put(actor.data(), 0, in.actorPresent ? uint64_t(instance.data()) : uint64_t(0));
        put(actor.data(), 0x88, uint16_t(draw() & 1));
        std::memcpy(instance.data(), &in.actor, sizeof in.actor);
        instance[0x5f] = 0;
        put(instance.data(), 0x64, uint32_t(10));
        put(instance.data(), 0x74, in.scaleY);
        put(instance.data(), 0x78, in.scaleZ);
        put(cache.data(), 0xb8, in.tmPresent ? uint64_t(cache.data()) : uint64_t(0));
        put(cache.data(), 0xa8, in.controllerPresent ? uint64_t(controller.data()) : uint64_t(0));
        writes.clear();
        update(component.data(), 0.016f);
        const auto result = HeroGravityUpdate(state, in);
        k.eq_u32(state.flags, component[0x50], "gravity frame flags", frames);
        k.eq_u32(result.has_value(), !writes.empty(), "gravity command/no-write", frames);
        if (result) for (const auto& original : writes) {
          if (std::memcmp(&result->source, &original.source, 12) && k.failed < 4) {
            std::printf("frame%llu actor%d axes%d tm%d/%02x ctrl%d/%08x scales%08x/%08x Y%08x,%08x,%08x Z%08x,%08x,%08x\n",
                (unsigned long long)frames, in.actorPresent, axes, in.tmPresent, in.tmFlags801,
                in.controllerPresent, in.controllerFlags, std::bit_cast<uint32_t>(in.scaleY), std::bit_cast<uint32_t>(in.scaleZ),
                std::bit_cast<uint32_t>(in.actor.r[1].x), std::bit_cast<uint32_t>(in.actor.r[1].y), std::bit_cast<uint32_t>(in.actor.r[1].z),
                std::bit_cast<uint32_t>(in.actor.r[2].x), std::bit_cast<uint32_t>(in.actor.r[2].y), std::bit_cast<uint32_t>(in.actor.r[2].z));
            std::printf("  got%08x,%08x,%08x original%08x,%08x,%08x\n",
                std::bit_cast<uint32_t>(result->source.x), std::bit_cast<uint32_t>(result->source.y), std::bit_cast<uint32_t>(result->source.z),
                std::bit_cast<uint32_t>(original.source.x), std::bit_cast<uint32_t>(original.source.y), std::bit_cast<uint32_t>(original.source.z));
          }
          eq(k, *result, original, frames); ++commands;
        }
        else ++held;
        if (f == 3) {
          writes.clear();
          placed(component.data());
          for (const auto& original : writes) eq(k, HeroGravityModelsPlaced(), original, frames);
        }
      }
    }
  }
  ts::set_game_mxcsr();
  std::printf("hero gravity: %llu frames, %llu target commands, %llu unchanged world-mode frames\n",
              (unsigned long long)frames, (unsigned long long)commands, (unsigned long long)held);
  return k.report();
}
