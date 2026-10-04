// CPhysics1047ef0/1049b30: per-slice entity traversal and persistent post-simulation writes.
#include "tse/physics_update.h"
#include "tse/traffic.h"
#include "tse/native_teb.h"
#include "../../core/lifted/runtime.h"
#include "../../boot/boot.h"
namespace tse::physics {
namespace {
thread_local const uint8_t* entityTeb=nullptr;
#include "entities.inc"
#include "writeback.inc"
#include "classifier.inc"
#include "callbacks.inc"
#include "clear_impacts.inc"
#include "after_slice.inc"
#include "finish_callbacks.inc"
#include "fragments.inc"
#include "optional_slice.inc"
#include "contact_owners.inc"
#include "fragment_state.inc"
#include "contact_reaction.inc"
#include "contact_positions.inc"
#include "contact_velocity.inc"
#include "contact_packet.inc"
#include "contact_eligibility.inc"
#include "contact_threshold.inc"
#include "contact_history.inc"
#include "contact_response.inc"
#include "contact_lookup.inc"
#include "contact_allocate.inc"
#include "contact_configure.inc"
#include "contact_destroy.inc"
#include "contact_destroy_global.inc"
#include "contact_model_history.inc"
#include "contact_model_slot.inc"
#include "contact_record_flags.inc"
#include "contact_record_eligibility.inc"
#include "contact_release.inc"
#include "contact_owner_hash.inc"
#include "contact_owner_class.inc"
#include "contact_child_model.inc"
#include "contact_record_update.inc"
#include "contact_severity.inc"
#include "contact_owner_component.inc"
#include "contact_reaction_source.inc"
#include "contact_reaction_predicate.inc"
#include "contact_source_binding.inc"
#include "contact_source_lifetime.inc"
#include "contact_reactions.inc"
#include "contact_maintenance.inc"
#include "contact_source_timestamp.inc"
#include "contact_source_cooldown.inc"
#include "contact_material_limit_60.inc"
#include "contact_material_limit_6c.inc"
#include "contact_material_response.inc"
#include "contact_receiver_history.inc"
#include "contact_motion_event.inc"
#include "contact_source_create.inc"
#include "contact_source_queue.inc"
#include "contact_source_deferred.inc"
#include "explosion_wave.inc"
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
void runSlicePhysics(LiftCpu& cpu,uint64_t target,uint64_t teb) {
    NativeTebScope thread(reinterpret_cast<const uint8_t*>(teb));
    ThreadScope scope(teb);
    switch(liftCode(target)) {
    case 0x1827650:f1827650::lift_1827650(cpu);return;
    case 0x1827580:f1827650::lift_1827580(cpu);return;
    case 0x1827ad0:f1827650::lift_1827ad0(cpu);return;
    case 0x1827c80:f1827650::lift_1827c80(cpu);return;
    case 0x104acd0:f104acd0::lift_104acd0(cpu);return;
    case 0x1079b90:f1079b90::lift_1079b90(cpu);return;
    case 0x1003f60:f1003f60::lift_1003f60(cpu);return;
    case 0x13bf4f0:f13bf4f0::lift_13bf4f0(cpu);return;
    case 0x1074260:f1074260::lift_1074260(cpu);return;
    case 0x1ef7b50:f1ef7b50::lift_1ef7b50(cpu);return;
    case 0x104af80:f104af80::lift_104af80(cpu);return;
    case 0x1071d60:f1071d60::lift_1071d60(cpu);return;
    case 0x1071e10:f1071e10::lift_1071e10(cpu);return;
    case 0x104bc10:f104bc10::lift_104bc10(cpu);return;
    case 0x104c0b0:f104c0b0::lift_104c0b0(cpu);return;
    case 0x104bf30:f104bf30::lift_104bf30(cpu);return;
    case 0x1dbeee0:f1dbeee0::lift_1dbeee0(cpu);return;
    case 0x1dc1f50:f1dc1f50::lift_1dc1f50(cpu);return;
    case 0x1dbecb0:f1dbecb0::lift_1dbecb0(cpu);return;
    case 0x1dbefc0:f1dbefc0::lift_1dbefc0(cpu);return;
    case 0x1db9290:f1db9290::lift_1db9290(cpu);return;
    case 0x1db94b0:f1db94b0::lift_1db94b0(cpu);return;
    case 0x1dbed40:f1dbed40::lift_1dbed40(cpu);return;
    case 0x1dbedb0:f1dbedb0::lift_1dbedb0(cpu);return;
    case 0x1dc1eb0:f1dc1eb0::lift_1dc1eb0(cpu);return;
    case 0x1dc1de0:f1dc1de0::lift_1dc1de0(cpu);return;
    case 0x1dc3c60:f1dc3c60::lift_1dc3c60(cpu);return;
    case 0x98c610:f98c610::lift_98c610(cpu);return;
    case 0x1dbddb0:f1dbddb0::lift_1dbddb0(cpu);return;
    case 0x1dbce10:f1dbce10::lift_1dbce10(cpu);return;
    case 0x1dc33a0:f1dc33a0::lift_1dc33a0(cpu);return;
    case 0x1dbe8f0:f1dbe8f0::lift_1dbe8f0(cpu);return;
    case 0x97f9f0:f97f9f0::lift_97f9f0(cpu);return;
    case 0x1dbe4f0:f1dbe4f0::lift_1dbe4f0(cpu);return;
    case 0x966a80:f966a80::lift_966a80(cpu);return;
    case 0x1dc1d10:f1dc1d10::lift_1dc1d10(cpu);return;
    case 0x1dbc870:f1dbc870::lift_1dbc870(cpu);return;
    case 0x1dbfa30:f1dbfa30::lift_1dbfa30(cpu);return;
    case 0x1dbbff0:f1dbbff0::lift_1dbbff0(cpu);return;
    case 0xa31cf0:fa31cf0::lift_a31cf0(cpu);return;
    case 0x97e250:f97e250::lift_97e250(cpu);return;
    case 0x1dc3bc0:f1dc3bc0::lift_1dc3bc0(cpu);return;
    case 0x1dc3c10:f1dc3c10::lift_1dc3c10(cpu);return;
    case 0x1dbdec0:f1dbdec0::lift_1dbdec0(cpu);return;
    case 0x1dc2d40:f1dc2d40::lift_1dc2d40(cpu);return;
    case 0x1dc2ff0:f1dc2ff0::lift_1dc2ff0(cpu);return;
    case 0x20e8370:f20e8370::lift_20e8370(cpu);return;
    case 0x20e84f0:f20e84f0::lift_20e84f0(cpu);return;
    case 0x20e84a0:f20e84a0::lift_20e84a0(cpu);return;
    default:liftBadTarget(0,liftCode(target));
    }
}
void initializeContactManager(LiftCpu& cpu,uint64_t teb) {
    NativeTebScope thread(reinterpret_cast<const uint8_t*>(teb));
    boot::CallbackRegisters registers;
    std::memcpy(registers.xmm.data(),cpu.x,sizeof cpu.x);
    std::memcpy(registers.gpr.data(),cpu.g,sizeof cpu.g);
    boot::runCallback(cpu.g[4],G(0x1db8850),registers);
    std::memcpy(cpu.x,registers.xmm.data(),sizeof cpu.x);
    std::memcpy(cpu.g,registers.gpr.data(),sizeof cpu.g);
}
void destroyContactManager(LiftCpu& cpu,uint64_t teb) {
    NativeTebScope thread(reinterpret_cast<const uint8_t*>(teb));
    ThreadScope scope(teb);
    f1db9290::lift_1db9290(cpu);
}
void destroyGlobalContactManager(LiftCpu& cpu,uint64_t teb) {
    NativeTebScope thread(reinterpret_cast<const uint8_t*>(teb));
    ThreadScope scope(teb);
    f1db94b0::lift_1db94b0(cpu);
}
void configureContactManager(LiftCpu& cpu,uint64_t teb) {
    NativeTebScope thread(reinterpret_cast<const uint8_t*>(teb));
    ThreadScope scope(teb);
    f1db9580::lift_1db9580(cpu);
}
} // namespace tse::physics
