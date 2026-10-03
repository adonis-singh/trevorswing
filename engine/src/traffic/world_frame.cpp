#include "tse/world_frame.h"
#include "tse/frame.h"
#include "tse/traffic.h"
#include "tse/paths.h"
#include "../core/lifted/runtime.h"

namespace tse::paths {
void UpdateJunctions(uint64_t pathFind) {
    // f4ff60..f4ffda: every16th phase, strict unsigned now > (timestamp +60000), including uint32 wrap.
    if ((rd<uint32_t>(G(0x2e9722c)) & 15) != 8) return;
    auto now=rd<uint32_t>(G(0x2e97268));
    for(unsigned i=0;i<32;++i) {
        if (now>uint32_t(rd<uint32_t>(pathFind+0x4c68+4*i)+60000)) {
            wr<uint32_t>(pathFind+0x4be8+4*i,0xffffffff);
            now=rd<uint32_t>(G(0x2e97268));
        }
    }
}

} // namespace tse::paths

namespace tse::traffic {
namespace {
struct OuterServices final : WorldServices {
    explicit OuterServices(NativeWorldServices& world) : world(world) {}
    void call(uint64_t rsp,uint64_t target,uint64_t a=0,uint64_t b=0,uint64_t c=0) final {
        world.call(rsp,target,a,b,c);
    }
    NativeWorldServices& world;
};
}

uint64_t NativeWorldServices::call(uint64_t rsp,uint64_t target,uint64_t a,uint64_t b,
                                  uint64_t c,uint64_t d,uint32_t x) {
    switch(liftCode(target)) {
    case 0xc4fde0: { OuterServices outer(*this); WorldProcess(rsp,outer); break; }
    case 0xc50bf0: WorldControl(rsp,*this); break;
    case 0xfed200:
    case 0xfed280: {
        LiftCpu cpu{};cpu.g[4]=rsp;cpu.g[1]=a;cpu.g[2]=b;
        if(liftCode(target)==0xfed200)InitializeEntityCallbacks(cpu);
        else RegisterEntityCallback(cpu);
        return cpu.g[0];
    }
    case 0xd8d160: {LiftCpu cpu{};cpu.g[4]=rsp;PopulationPedCount(cpu);return cpu.g[0];}
    case 0xfed690: UpdateEntities(rsp,uint32_t(a),b,*this); break;
    case 0xf03890: VehiclePopulation(rsp); break;
    case 0xd6a9d0: PedPopulation(rsp); break;
    case 0xf7a350: DeferredDrain(rsp); break;
    case 0xf03510: PopulationPost(rsp,*this); break;
    case 0xf03640: PopulationResults(rsp,*this); break;
    case 0xf4ff60: paths::UpdateJunctions(a); break;
    case 0xd8cc60: PopulationCycleUpdate(rsp,*this); break;
    case 0xc7fa50: PausedWorldControl(rsp,*this); break;
    default: return remaining_.call(rsp,target,a,b,c,d,x);
    }
    return 0; // These native entries are void; their callers must not consume a volatile RAX residue.
}

void NativeWorldServices::update(uint64_t rsp,uint64_t skeleton,uint32_t mode) {
    UpdateFrame(rsp,skeleton,mode,[](void* context,uint64_t target,uint64_t entry,uint64_t node) {
        static_cast<NativeWorldServices*>(context)->call(entry,target,node);
    },this);
}

} // namespace tse::traffic
