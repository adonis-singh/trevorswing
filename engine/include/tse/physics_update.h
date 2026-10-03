// GTA Enhanced 1.0.1158.13 phSimulator::Update, 0x1080dd0; state layout in docs/re-gta/ragdoll.md.
#pragma once
#include <cstdint>

namespace tse::physics {

// Services called by the native update boundary, in native order. All addresses refer to the
// caller's persistent GTA-layout objects. Implementations must run the corresponding translated
// operation; no service is optional. rsp is the callee's return-address slot on the caller's stack.
struct UpdateServices {
    virtual ~UpdateServices() = default;
    virtual void step(uint64_t rsp, uint64_t simulator, float dt, uint32_t lastSlice) = 0; // 1080ae0
    virtual void flushLevel(uint64_t rsp, uint64_t level) = 0; // 1ec8f30
    virtual void drainDeferred(uint64_t rsp, uint64_t simulator) = 0; // 107d630
    virtual void completed(uint64_t rsp, uint64_t context, uint64_t target) = 0; // [simulator+8b0]
};

// Runs one native update around the solver slice. Retains all writes in the caller's simulator,
// level and globals; does not seed, reset or own them. The world frame supplies dt/lastSlice and
// initialized globals, TLS and stack. This does not replace CPhysics init or the outer world frame.
void simulatorUpdate(uint64_t rsp, uint64_t simulator, float dt, uint32_t lastSlice, UpdateServices& services);

} // namespace tse::physics
