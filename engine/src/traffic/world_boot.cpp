#include "tse/world_boot.h"
#include "tse/ambient_audio.h"
#include "tse/euphoria.h"
#include "tse/native_teb.h"
#include "tse/ped_runtime.h"
#include <bit>
#include <utility>
#include "boot.h"
#include "protection.h"
#include "tse/physics_simulator.h"
#include "tse/physics_bounds.h"
#include "../core/lifted/runtime.h"

namespace tse::traffic {
namespace {
constexpr std::array<uint32_t,11> worldCallbacks{0xc4fde0,0xc50bf0,0xfed690,0xf03890,
    0xd6a9d0,0xf7a350,0xf03510,0xf03640,0xf4ff60,0xd8cc60,0xc7fa50};
enum class RuntimeEntry { Worker, Euphoria, Ped, Entity, EntityClear, EntityRegister, PopulationCount, Slice, WorldEntity, VehicleAI, Bounds, Simulator, PopulationTuning, PopulationFlags, WorldInit, PopulationResource, PopulationModelFlags, PopulationParser, PopulationParserContext, PopulationModelResource, PopulationModelCache, PopulationResourceList, PopulationSchedule, PopulationCycleEntry, PopulationZoneEntry, PopulationCyclePhase, PopulationZonePhase, PopulationZoneBounds, WorldEntityHelper, WorldList, AmbientList, PoolSlot, FragmentEnabled };
struct RuntimeCallback { uint32_t rva; RuntimeEntry entry; };
// Native worker/frame/entity vtable roots; their complete bodies stay in the domain libraries.
constexpr std::array<RuntimeCallback,168> runtimeCallbacks{{
    {0x21b5660,RuntimeEntry::Worker},{0x21b8bd0,RuntimeEntry::Worker},{0x21b9770,RuntimeEntry::Worker},
    {0x2116e00,RuntimeEntry::Euphoria},{0x2116fd0,RuntimeEntry::Euphoria},
    {0x2112c50,RuntimeEntry::Euphoria},{0x2114060,RuntimeEntry::Euphoria},
    {0x2116df0,RuntimeEntry::Euphoria},{0x2116fc0,RuntimeEntry::Euphoria},
    {0x1b67620,RuntimeEntry::Ped},{0x1b42d00,RuntimeEntry::Ped},{0x1b50640,RuntimeEntry::Ped},
    {0x1b53480,RuntimeEntry::Ped},{0x1b49250,RuntimeEntry::Ped},
    {0x106f530,RuntimeEntry::Ped},
    {0x1cadf30,RuntimeEntry::Ped},{0x1cae5b0,RuntimeEntry::Ped},{0x1caebb0,RuntimeEntry::Ped},
    {0x1080ae0,RuntimeEntry::Simulator},{0x1ec8f30,RuntimeEntry::Simulator},{0x1b44430,RuntimeEntry::Simulator},
    {0x1077ec0,RuntimeEntry::Simulator},{0x10768f0,RuntimeEntry::Simulator},{0x10767e0,RuntimeEntry::Simulator},
    {0x1047ef0,RuntimeEntry::Entity},{0x1049b30,RuntimeEntry::Entity},
    {0x10485c0,RuntimeEntry::Entity},{0x1079b40,RuntimeEntry::Entity},{0x1034b90,RuntimeEntry::Entity},
    {0xfed200,RuntimeEntry::EntityClear},{0xfed280,RuntimeEntry::EntityRegister},
    {0xc4f210,RuntimeEntry::WorldInit},
    {0xd8cb20,RuntimeEntry::PopulationResource},{0xd90100,RuntimeEntry::PopulationModelFlags},{0x9398e0,RuntimeEntry::PopulationParser},{0x939940,RuntimeEntry::PopulationParserContext},
    {0xd8c030,RuntimeEntry::PopulationModelResource},{0xdadfa0,RuntimeEntry::PopulationResourceList},{0xdae240,RuntimeEntry::PopulationResourceList},{0xd8a890,RuntimeEntry::PopulationResourceList},
    {0xd902b0,RuntimeEntry::PopulationModelCache},
    {0xd90520,RuntimeEntry::PopulationSchedule},{0xd905e0,RuntimeEntry::PopulationSchedule},
    {0xd8c8c0,RuntimeEntry::PopulationCycleEntry},
    {0xd90a30,RuntimeEntry::PopulationZoneEntry},
    {0x5906b63,RuntimeEntry::PopulationCyclePhase},
    {0x1a6db12,RuntimeEntry::PopulationZonePhase},
    {0xd90c50,RuntimeEntry::PopulationZoneBounds},
    {0xd8b2e0,RuntimeEntry::PopulationSchedule},{0xd8aaa0,RuntimeEntry::PopulationSchedule},{0xd8aea0,RuntimeEntry::PopulationSchedule},{0xd8bc30,RuntimeEntry::PopulationSchedule},{0xdad750,RuntimeEntry::PopulationSchedule},{0xdad890,RuntimeEntry::PopulationSchedule},{0xdadc20,RuntimeEntry::PopulationSchedule},
    {0x9412e0,RuntimeEntry::WorldList},{0x940940,RuntimeEntry::WorldList},
    {0x1597e0,RuntimeEntry::WorldList},{0x93e670,RuntimeEntry::WorldList},{0x159880,RuntimeEntry::WorldList},
    {0x15a180,RuntimeEntry::WorldList},{0x159a90,RuntimeEntry::WorldList},{0x15d270,RuntimeEntry::WorldList},{0xdae3e0,RuntimeEntry::WorldList},{0xdae510,RuntimeEntry::WorldList},
    {0xccca30,RuntimeEntry::AmbientList},
    {0x787030,RuntimeEntry::WorldEntityHelper},{0xc1f7a0,RuntimeEntry::WorldEntityHelper},
    {0x15c6d30,RuntimeEntry::WorldEntityHelper},{0xe153e0,RuntimeEntry::WorldEntityHelper},
    {0xc6fd40,RuntimeEntry::WorldEntityHelper},{0xc67000,RuntimeEntry::WorldEntityHelper},
    {0x93b6e0,RuntimeEntry::WorldEntityHelper},{0xc10830,RuntimeEntry::WorldEntityHelper},
    {0x1109390,RuntimeEntry::WorldEntityHelper},
    {0x4831d0,RuntimeEntry::WorldEntityHelper},{0xf33740,RuntimeEntry::WorldEntityHelper},{0x1b849c0,RuntimeEntry::WorldEntityHelper},
    {0x791610,RuntimeEntry::WorldEntityHelper},{0xc1ea30,RuntimeEntry::WorldEntityHelper},
    {0x975500,RuntimeEntry::WorldEntityHelper},
    {0x20e7a30,RuntimeEntry::WorldEntityHelper},
    {0xa84250,RuntimeEntry::WorldEntityHelper},{0xa9c120,RuntimeEntry::WorldEntityHelper},
    {0xa87520,RuntimeEntry::WorldEntityHelper},
    {0xa839b0,RuntimeEntry::WorldEntityHelper},{0xa83ae0,RuntimeEntry::WorldEntityHelper},
    {0xa83720,RuntimeEntry::WorldEntityHelper},{0xa83d40,RuntimeEntry::WorldEntityHelper},
    {0x1fabd50,RuntimeEntry::WorldEntityHelper},{0x1fac130,RuntimeEntry::WorldEntityHelper},
    {0x1f9ce90,RuntimeEntry::WorldEntityHelper},{0x1fabc80,RuntimeEntry::WorldEntityHelper},
    {0xa9c140,RuntimeEntry::WorldEntityHelper},{0xa9be90,RuntimeEntry::WorldEntityHelper},
    {0x1fab540,RuntimeEntry::WorldEntityHelper},{0xa9a910,RuntimeEntry::WorldEntityHelper},
    {0xa76ed0,RuntimeEntry::WorldEntityHelper},{0x20e7970,RuntimeEntry::WorldEntityHelper},
    {0xd8d160,RuntimeEntry::PopulationCount},{0xd8cd20,RuntimeEntry::PopulationTuning},
    {0x1332470,RuntimeEntry::PopulationFlags},
    {0x1e700f0,RuntimeEntry::PoolSlot},{0xff1b00,RuntimeEntry::FragmentEnabled},
    {0x104acd0,RuntimeEntry::Slice},{0x1079b90,RuntimeEntry::Slice},{0x1003f60,RuntimeEntry::Slice},
    {0x1827650,RuntimeEntry::Slice},{0x1827580,RuntimeEntry::Slice},
    {0x1827ad0,RuntimeEntry::Slice},{0x1827c80,RuntimeEntry::Slice},
    {0x13bf4f0,RuntimeEntry::Slice},{0x1074260,RuntimeEntry::Slice},{0x1ef7b50,RuntimeEntry::Slice},
    {0x104af80,RuntimeEntry::Slice},{0x1071d60,RuntimeEntry::Slice},{0x1071e10,RuntimeEntry::Slice},
    {0x104bc10,RuntimeEntry::Slice},{0x104c0b0,RuntimeEntry::Slice},{0x104bf30,RuntimeEntry::Slice},
    {0x1dbeee0,RuntimeEntry::Slice},
    {0x1dc1f50,RuntimeEntry::Slice},
    {0x1dbecb0,RuntimeEntry::Slice},{0x1dbefc0,RuntimeEntry::Slice},
    {0x1dbed40,RuntimeEntry::Slice},{0x1dbedb0,RuntimeEntry::Slice},
    {0x1dc1eb0,RuntimeEntry::Slice},{0x1dc1de0,RuntimeEntry::Slice},
    {0x1dc3c60,RuntimeEntry::Slice},{0x98c610,RuntimeEntry::Slice},
    {0x1dbddb0,RuntimeEntry::Slice},{0x1dbce10,RuntimeEntry::Slice},
    {0x1dc33a0,RuntimeEntry::Slice},{0x1dbe8f0,RuntimeEntry::Slice},{0x97f9f0,RuntimeEntry::Slice},
    {0x1dbe4f0,RuntimeEntry::Slice},{0x966a80,RuntimeEntry::Slice},
    {0x1dbc870,RuntimeEntry::Slice},{0x1dc1d10,RuntimeEntry::Slice},
    {0x1dbfa30,RuntimeEntry::Slice},{0x1dbbff0,RuntimeEntry::Slice},
    {0xa31cf0,RuntimeEntry::Slice},{0x97e250,RuntimeEntry::Slice},
    {0x1dc3bc0,RuntimeEntry::Slice},{0x1dc3c10,RuntimeEntry::Slice},
    {0x1dbdec0,RuntimeEntry::Slice},{0x1dc2d40,RuntimeEntry::Slice},{0x1dc2ff0,RuntimeEntry::Slice},
    {0x20e8370,RuntimeEntry::Slice},{0x20e84a0,RuntimeEntry::Slice},{0x20e84f0,RuntimeEntry::Slice},
    {0x1db9290,RuntimeEntry::Slice},{0x1db94b0,RuntimeEntry::Slice},
    {0x9513d0,RuntimeEntry::Bounds},{0x93a450,RuntimeEntry::Bounds},
    {0xc7f350,RuntimeEntry::WorldEntity},{0xc7f560,RuntimeEntry::WorldEntity},{0xc7f580,RuntimeEntry::WorldEntity},{0xc7f5a0,RuntimeEntry::WorldEntity},
    {0xc7f6b0,RuntimeEntry::WorldEntity},{0xc7f780,RuntimeEntry::WorldEntity},{0xc7f7a0,RuntimeEntry::WorldEntity},
    {0xc7f940,RuntimeEntry::WorldEntity},{0xc7f950,RuntimeEntry::WorldEntity},
    {0xc7f5d0,RuntimeEntry::WorldEntity},{0xc7f7e0,RuntimeEntry::WorldEntity},
    {0xc7f370,RuntimeEntry::WorldEntity},
    {0xdd2140,RuntimeEntry::VehicleAI}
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
BootWorldFrame::BootWorldFrame(timer::TimerHost& timer,uint64_t teb,PopulationProtectionClocks clocks)
    : teb_(teb),protection_(std::move(clocks)),jobs_(traffic_),vehicles_(traffic_),remaining_(timer,teb),world_(remaining_) {
    // These native entries return void. Forward defined inputs/stack; no volatile output residue is defined.
    for(uint32_t rva:worldCallbacks) {
        const auto target=G(rva);
        boot::setExternalCallback(target,[this,target](boot::CallbackRegisters& registers) {
            const auto& g=registers.gpr;
            world_.call(g[4],target,g[1],g[2],g[8],g[9],registers.xmm[0][0]);
        });
    }
    for(const auto& callback:runtimeCallbacks) {
        const auto target=G(callback.rva);
        boot::setExternalCallback(target,[this,target,entry=callback.entry,timerHost=&timer](boot::CallbackRegisters& registers) {
            LiftCpu cpu;
            static_assert(sizeof cpu.x==sizeof registers.xmm && sizeof cpu.g==sizeof registers.gpr);
            std::memcpy(cpu.x,registers.xmm.data(),sizeof cpu.x);
            std::memcpy(cpu.g,registers.gpr.data(),sizeof cpu.g);
            switch(entry) {
            case RuntimeEntry::Worker: euphoria::runWorker(cpu,target);break;
            case RuntimeEntry::Euphoria: euphoria::runPhysics(cpu,target);break;
            case RuntimeEntry::Ped:
                pedphys::runPedPhysics(cpu,target,reinterpret_cast<uint64_t>(nativeTeb()));break;
            case RuntimeEntry::Entity:
                physics::runEntityPhysics(cpu,target,reinterpret_cast<uint64_t>(nativeTeb()));break;
            case RuntimeEntry::EntityClear: InitializeEntityCallbacks(cpu);break;
            case RuntimeEntry::EntityRegister: RegisterEntityCallback(cpu);break;
            case RuntimeEntry::WorldInit: InitializeWorld(cpu);break;
            case RuntimeEntry::PopulationResource: InitializePopulationResource(cpu);break;
            case RuntimeEntry::PopulationModelFlags: ResetPopulationModelFlags(cpu);break;
            case RuntimeEntry::PopulationParser: ParsePopulationResource(cpu);break;
            case RuntimeEntry::PopulationParserContext: CreatePopulationParserContext(cpu);break;
            case RuntimeEntry::PopulationModelResource: ApplyPopulationModelResource(cpu);break;
            case RuntimeEntry::PopulationModelCache: CachePopulationModelResource(cpu);break;
            case RuntimeEntry::PopulationSchedule: PopulationSchedule(cpu,target);break;
            case RuntimeEntry::PopulationCycleEntry:
            case RuntimeEntry::PopulationZoneEntry: {
                boot::ProtectionServices provider{protection_.systemTimeLow,protection_.timestampCounter,
                    [](uint32_t rva,boot::CallbackRegisters& state) {
                        if(rva==0x1a6db12)boot::runContinuation(G(rva),state);
                        else boot::runCallback(state.gpr[4],G(rva),state);
                    },protection_.processEnvironmentBlock,protection_.processorFlags};
                if(entry==RuntimeEntry::PopulationZoneEntry)boot::populationZoneEntry(registers,provider);
                else boot::populationCycleEntry(registers,provider);
                return;
            }
            case RuntimeEntry::PopulationCyclePhase: PopulationCyclePhase(cpu);break;
            case RuntimeEntry::PopulationZonePhase: PopulationZonePhase(cpu);break;
            case RuntimeEntry::PopulationZoneBounds: PopulationZoneBounds(cpu);break;
            case RuntimeEntry::PopulationResourceList: PopulationResourceList(cpu,target);break;
            case RuntimeEntry::WorldList: WorldList(cpu,target);break;
            case RuntimeEntry::AmbientList: {
                struct Free final:audio::AmbientListServices {
                    void free(audio::AmbientRegisters registers) final {
                        LiftCpu call;
                        std::memcpy(call.x,registers.x,sizeof call.x);
                        std::memcpy(call.g,registers.g,sizeof call.g);
                        CallTrafficService(call,G(0x18d0),call.g[4]);
                        std::memcpy(registers.x,call.x,sizeof call.x);
                        std::memcpy(registers.g,call.g,sizeof call.g);
                    }
                } free;
                audio::clearLinkedList({cpu.x,cpu.g},free);break;
            }
            case RuntimeEntry::WorldEntityHelper: WorldEntityHelper(cpu,target);break;
            case RuntimeEntry::PopulationCount: PopulationPedCount(cpu);break;
            case RuntimeEntry::PopulationTuning: PopulationTuning(cpu);break;
            case RuntimeEntry::PopulationFlags: PopulationEntryFlags(cpu);break;
            case RuntimeEntry::PoolSlot: PopulationSlotAllocate(cpu);break;
            case RuntimeEntry::FragmentEnabled: FragmentChildEnabled(cpu);break;
            case RuntimeEntry::WorldEntity: WorldEntityCallback(cpu,target);break;
            case RuntimeEntry::VehicleAI: VehicleAIStep(cpu);break;
            case RuntimeEntry::Slice:
                physics::runSlicePhysics(cpu,target,reinterpret_cast<uint64_t>(nativeTeb()));break;
            case RuntimeEntry::Bounds:
                bounds::runBounds(cpu,target,reinterpret_cast<uint64_t>(nativeTeb()));break;
            case RuntimeEntry::Simulator:
                physics::runSimulatorPhysics(cpu,target,reinterpret_cast<uint64_t>(nativeTeb()),timerHost);break;
            }
            std::memcpy(registers.xmm.data(),cpu.x,sizeof cpu.x);
            std::memcpy(registers.gpr.data(),cpu.g,sizeof cpu.g);
        });
    }
}
BootWorldFrame::~BootWorldFrame() {
    for(uint32_t rva:worldCallbacks)boot::setExternalCallback(G(rva),{});
    for(const auto& callback:runtimeCallbacks)boot::setExternalCallback(G(callback.rva),{});
}
void BootWorldFrame::update(uint64_t skeleton,uint32_t mode) {
    NativeTebScope actual(reinterpret_cast<const uint8_t*>(teb_));
    world_.update(boot::frameStack(),skeleton,mode);
}
} // namespace tse::traffic
