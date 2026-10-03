#include "tse/world_boot.h"
#include "tse/euphoria.h"
#include <bit>
#include "boot.h"
#include "../physics/simulator/simulator.h"
#include "../core/lifted/runtime.h"

namespace tse::traffic {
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
    : jobs_(traffic_),remaining_(timer,teb),world_(remaining_) {
    for(uint32_t rva:{0x21b5660,0x21b8bd0,0x21b9770}) {
        const auto target=G(rva);
        boot::setExternalCallback(target,[target](boot::CallbackRegisters& registers) {
            LiftCpu cpu;
            static_assert(sizeof cpu.x==sizeof registers.xmm && sizeof cpu.g==sizeof registers.gpr);
            std::memcpy(cpu.x,registers.xmm.data(),sizeof cpu.x);
            std::memcpy(cpu.g,registers.gpr.data(),sizeof cpu.g);
            euphoria::runWorker(cpu,target);
            std::memcpy(registers.xmm.data(),cpu.x,sizeof cpu.x);
            std::memcpy(registers.gpr.data(),cpu.g,sizeof cpu.g);
        });
    }
}
BootWorldFrame::~BootWorldFrame() {
    for(uint32_t rva:{0x21b5660,0x21b8bd0,0x21b9770})boot::setExternalCallback(G(rva),{});
}
void BootWorldFrame::update(uint64_t skeleton,uint32_t mode) {
    world_.update(boot::frameStack(),skeleton,mode);
}
} // namespace tse::traffic
