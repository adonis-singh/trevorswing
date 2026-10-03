// Route CPhysics1049720 and its native simulator/completion boundaries on persistent world state.
#pragma once
#include <array>
#include "tse/physics_update.h"

namespace tse::physics {

struct PhysicsServices {
    virtual ~PhysicsServices() = default;
    // Native callee entry RSP, image VA, four Windows integer arguments and raw scalar XMM0..2.
    // Implementations must execute or explicitly reject every remaining native service. They own
    // allocator/job/lock/TLS bindings, including1080ae0; replay-only overrides are not runtime services.
    virtual uint64_t call(uint64_t rsp, uint64_t target, uint64_t rcx=0, uint64_t rdx=0,
                          uint64_t r8=0, uint64_t r9=0, std::array<uint32_t,3> xmm={}) = 0;
};

// The world supplies its actual thread state and initialized heap/globals/stack. No state is loaded,
// seeded or owned here. Its actual TEB remains scoped through every downstream service; guests are
// serialized by the world host. The remaining service can bind existing simulatorStep/flushLevel and boot's
// translated dispatcher; the entity passes retain mandatory fullCPU service calls. Missing entity bodies, fragment and
// explosion reactions remain failures.
class NativePhysicsServices final : public PhysicsServices, private FrameServices,
                                    private SliceServices, private UpdateServices,
                                    private CompletionServices {
public:
    NativePhysicsServices(uint64_t teb, PhysicsServices& remaining) : teb_(teb), remaining_(remaining) {}
    uint64_t call(uint64_t rsp, uint64_t target, uint64_t rcx=0, uint64_t rdx=0,
                  uint64_t r8=0, uint64_t r9=0, std::array<uint32_t,3> xmm={}) final;
private:
    uint64_t call(uint64_t rsp, uint64_t target, uint64_t rcx, uint64_t rdx, uint64_t r8,
                  uint32_t xmm0, uint32_t xmm1, uint32_t xmm2) final;
    void update(uint64_t rsp, uint64_t target, uint64_t simulator, float dt, uint8_t final) final;
    void afterUpdate(uint64_t rsp) final;
    void fragments(uint64_t rsp, uint64_t manager, float dt) final;
    void finishSimulator(uint64_t rsp, uint64_t simulator, float dt) final;
    void optionalPass(uint64_t rsp) final;
    void step(uint64_t rsp, uint64_t simulator, float dt, uint32_t lastSlice) final;
    void flushLevel(uint64_t rsp, uint64_t level) final;
    void postStepPass(uint64_t rsp, uint64_t simulator) final;
    void completed(uint64_t rsp, uint64_t context, uint64_t target) final;
    void processGroup(uint64_t rsp, uint64_t object, uint64_t records, uint32_t count, uint64_t batch) final;
    void submit(uint64_t rsp, uint64_t manager, uint64_t batch) final;
    void release(uint64_t rsp, uint64_t batch) final;
    uint64_t teb_;
    PhysicsServices& remaining_;
};

} // namespace tse::physics
