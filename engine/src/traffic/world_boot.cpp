#include "tse/world_boot.h"
#include "tse/euphoria.h"
#include "tse/native_teb.h"
#include "tse/ped_runtime.h"
#include <bit>
#include "boot.h"
#include "../physics/simulator/simulator.h"
#include "../core/lifted/runtime.h"

namespace tse::traffic {
namespace {
constexpr std::array<uint32_t,11> worldCallbacks{0xc4fde0,0xc50bf0,0xfed690,0xf03890,
    0xd6a9d0,0xf7a350,0xf03510,0xf03640,0xf4ff60,0xd8cc60,0xc7fa50};
enum class PhysicsEntry { Worker, Euphoria, Ped, Entity };
struct PhysicsCallback { uint32_t rva; PhysicsEntry entry; };
// Native worker/frame/entity vtable roots; their complete bodies stay in the domain libraries.
constexpr std::array<PhysicsCallback,21> physicsCallbacks{{
    {0x21b5660,PhysicsEntry::Worker},{0x21b8bd0,PhysicsEntry::Worker},{0x21b9770,PhysicsEntry::Worker},
    {0x2116e00,PhysicsEntry::Euphoria},{0x2116fd0,PhysicsEntry::Euphoria},
    {0x2112c50,PhysicsEntry::Euphoria},{0x2114060,PhysicsEntry::Euphoria},
    {0x2116df0,PhysicsEntry::Euphoria},{0x2116fc0,PhysicsEntry::Euphoria},
    {0x1b67620,PhysicsEntry::Ped},{0x1b42d00,PhysicsEntry::Ped},{0x1b50640,PhysicsEntry::Ped},
    {0x1b53480,PhysicsEntry::Ped},{0x1b49250,PhysicsEntry::Ped},
    {0x106f530,PhysicsEntry::Ped},{0x1077ec0,PhysicsEntry::Ped},
    {0x1047ef0,PhysicsEntry::Entity},{0x1049b30,PhysicsEntry::Entity},
    {0x10485c0,PhysicsEntry::Entity},{0x1079b40,PhysicsEntry::Entity},{0x1034b90,PhysicsEntry::Entity}
}};
}
uint64_t BootPhysicsServices::call(uint64_t rsp,uint64_t target,uint64_t a,uint64_t b,
                                 uint64_t c,uint64_t d,std::array<uint32_t,3> x) {
    switch(liftCode(target)) {
    case 0x1080ae0: physics::simulatorStep(rsp,a,std::bit_cast<float>(x[1]),uint32_t(c),timer_);return 0;
    case 0x1ec8f30: physics::flushLevel(rsp,a);return 0;
    default: return boot::runCallback(rsp,target,a,b,c,d,x);
    }
}
uint64_t BootWorldServices::call(uint64_t rsp,uint64_t target,uint64_t a,uint64_t b,
                               uint64_t c,uint64_t d,uint32_t x) {
    return physics_.call(rsp,target,a,b,c,d,{x,0,0});
}
BootWorldFrame::BootWorldFrame(timer::TimerHost& timer,uint64_t teb)
    : teb_(teb),jobs_(traffic_),vehicles_(traffic_),remaining_(timer,teb),world_(remaining_) {
    // These native entries return void. Forward defined inputs/stack; no volatile output residue is defined.
    for(uint32_t rva:worldCallbacks) {
        const auto target=G(rva);
        boot::setExternalCallback(target,[this,target](boot::CallbackRegisters& registers) {
            const auto& g=registers.gpr;
            world_.call(g[4],target,g[1],g[2],g[8],g[9],registers.xmm[0][0]);
        });
    }
    for(const auto& callback:physicsCallbacks) {
        const auto target=G(callback.rva);
        boot::setExternalCallback(target,[target,entry=callback.entry](boot::CallbackRegisters& registers) {
            LiftCpu cpu;
            static_assert(sizeof cpu.x==sizeof registers.xmm && sizeof cpu.g==sizeof registers.gpr);
            std::memcpy(cpu.x,registers.xmm.data(),sizeof cpu.x);
            std::memcpy(cpu.g,registers.gpr.data(),sizeof cpu.g);
            switch(entry) {
            case PhysicsEntry::Worker: euphoria::runWorker(cpu,target);break;
            case PhysicsEntry::Euphoria: euphoria::runPhysics(cpu,target);break;
            case PhysicsEntry::Ped:
                pedphys::runPedPhysics(cpu,target,reinterpret_cast<uint64_t>(nativeTeb()));break;
            case PhysicsEntry::Entity:
                physics::runEntityPhysics(cpu,target,reinterpret_cast<uint64_t>(nativeTeb()));break;
            }
            std::memcpy(registers.xmm.data(),cpu.x,sizeof cpu.x);
            std::memcpy(registers.gpr.data(),cpu.g,sizeof cpu.g);
        });
    }
}
BootWorldFrame::~BootWorldFrame() {
    for(uint32_t rva:worldCallbacks)boot::setExternalCallback(G(rva),{});
    for(const auto& callback:physicsCallbacks)boot::setExternalCallback(G(callback.rva),{});
}
void BootWorldFrame::update(uint64_t skeleton,uint32_t mode) {
    NativeTebScope actual(reinterpret_cast<const uint8_t*>(teb_));
    world_.update(boot::frameStack(),skeleton,mode);
}
} // namespace tse::traffic
