// CPhysics1047ef0/1049b30: per-slice entity traversal and persistent post-simulation writes.
#include "tse/physics_update.h"
#include "tse/traffic.h"
#include "tse/native_teb.h"
#include "../../core/lifted/runtime.h"
namespace tse::physics {
namespace {
thread_local const uint8_t* entityTeb=nullptr;
#include "entities.inc"
#include "writeback.inc"
#include "classifier.inc"
#include "callbacks.inc"
#include "clear_impacts.inc"
struct ThreadScope {
    const uint8_t* prior=entityTeb;
    explicit ThreadScope(uint64_t teb) {entityTeb=reinterpret_cast<const uint8_t*>(teb);}
    ~ThreadScope(){entityTeb=prior;}
};
}
void runEntityPhysics(LiftCpu& cpu,uint64_t target,uint64_t teb) {
    NativeTebScope thread(reinterpret_cast<const uint8_t*>(teb));
    ThreadScope scope(teb);
    switch(liftCode(target)) {
    case 0x1047ef0:f1047ef0::lift_1047ef0(cpu);return;
    case 0x1049b30:f1049b30::lift_1049b30(cpu);return;
    case 0x10485c0:f10485c0::lift_10485c0(cpu);return;
    case 0x1079b40:f1079b40::lift_1079b40(cpu);return;
    case 0x1034b90:f1034b90::lift_1034b90(cpu);return;
    default:liftBadTarget(0,liftCode(target));
    }
}
void entityPhysics(LiftCpu& cpu,uint64_t teb) {runEntityPhysics(cpu,G(0x1047ef0),teb);}
void entityWriteback(LiftCpu& cpu,uint64_t teb) {runEntityPhysics(cpu,G(0x1049b30),teb);}
} // namespace tse::physics
