// CPhysics1047ef0/1049b30: per-slice entity traversal and persistent post-simulation writes.
#include "tse/physics_update.h"
#include "tse/traffic.h"
#include "../../core/lifted/runtime.h"
namespace tse::physics {
namespace {
thread_local const uint8_t* entityTeb=nullptr;
#include "entities.inc"
#include "writeback.inc"
struct ThreadScope {
    const uint8_t* prior=entityTeb;
    explicit ThreadScope(uint64_t teb) {entityTeb=reinterpret_cast<const uint8_t*>(teb);}
    ~ThreadScope(){entityTeb=prior;}
};
}
void entityPhysics(LiftCpu& cpu,uint64_t teb) {ThreadScope scope(teb);f1047ef0::lift_1047ef0(cpu);}
void entityWriteback(LiftCpu& cpu,uint64_t teb) {ThreadScope scope(teb);f1049b30::lift_1049b30(cpu);}
} // namespace tse::physics
