#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>

#include "../../core/lifted/runtime.h"
#include "pedphys.h"
#include "tse/traffic.h"
#include "tse/ped_runtime.h"
#include "tse/native_teb.h"

namespace tse::pedphys {
namespace {

#include "1b42d00.inc"
#include "1b50640.inc"
#include "1b53480.inc"
#include "1b67620.inc"
#include "106f530.inc"

}  // namespace

uint8_t processPhysics(uint64_t rsp, uint64_t ped, float dt, uint64_t r8, uint64_t r9) {
    tebOnce();
    return f1b67620::liftedProcessPhysics(rsp, reinterpret_cast<const void*>(ped), dt, r8, r9);
}

void postPhysics(uint64_t rsp, uint64_t ped, uint64_t rdx, uint64_t r8) {
    tebOnce();
    f1b42d00::liftedPostPhysics(rsp, reinterpret_cast<const void*>(ped), rdx, r8);
}

void groundUpdate(uint64_t rsp, uint64_t ped, uint64_t arg) {
    tebOnce();
    f1b50640::liftedGround(rsp, reinterpret_cast<const void*>(ped), arg);
}

void impacts(uint64_t rsp, uint64_t ped, uint64_t iterator) {
    tebOnce();
    f1b53480::liftedImpacts(rsp, reinterpret_cast<const void*>(ped), iterator);
}

void narrowPair(uint64_t rsp, uint64_t pair) {
    tebOnce();
    f106f530::liftedPair(rsp, 0, reinterpret_cast<const void*>(pair));
}

void runPedPhysics(LiftCpu& cpu,uint64_t target,uint64_t teb) {
    NativeTebScope thread(reinterpret_cast<const uint8_t*>(teb));
    if(!teb) {std::fprintf(stderr,"ped physics: actual guest TEB required\n");std::abort();}
    struct Scope {const uint8_t* prior;~Scope(){setPedTeb(prior);}} scope{setPedTeb(reinterpret_cast<const uint8_t*>(teb))};
    switch(liftCode(target)) {
    case 0x1b67620:f1b67620::lift_1b67620(cpu);return;
    case 0x1b42d00:f1b42d00::lift_1b42d00(cpu);return;
    case 0x1b50640:f1b50640::lift_1b50640(cpu);return;
    case 0x1b53480:f1b53480::lift_1b53480(cpu);return;
    case 0x106f530:f106f530::lift_106f530(cpu);return;
    case 0x1b49250:moverCall(cpu);return;
    case 0x1077ec0:
    case 0x1cadf30:
    case 0x1cae5b0:
    case 0x1caebb0:colliderCall(cpu,target);return;
    default:liftBadTarget(0,liftCode(target));
    }
}
}  // namespace tse::pedphys
