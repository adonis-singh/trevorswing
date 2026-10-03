#include "tse/world_boot.h"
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
void BootWorldFrame::update(uint64_t skeleton,uint32_t mode) {
    world_.update(boot::frameStack(),skeleton,mode);
}
} // namespace tse::traffic
