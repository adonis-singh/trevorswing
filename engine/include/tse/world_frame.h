// Dispatch the live gameSkeleton into translated world/population passes; owns no world state.
#pragma once
#include "tse/world_process.h"

namespace tse::traffic {

// The remaining service must run or explicitly reject every unresolved system, including physics and
// unknown entity vtables. Its inputs refer to the same boot-created globals, TLS and native stack.
// Existing population/AI translations still require their allocator/reference/job host bindings.
class NativeWorldServices final : public ControlServices {
public:
    explicit NativeWorldServices(ControlServices& remaining) : remaining_(remaining) {}
    uint64_t call(uint64_t rsp, uint64_t target, uint64_t rcx=0, uint64_t rdx=0,
                  uint64_t r8=0, uint64_t r9=0, uint32_t xmm0=0) final;
    // Mode2 is gameplay. Caller supplies initialized skeleton, TLS and enough stack for all callees.
    void update(uint64_t rsp, uint64_t skeleton, uint32_t mode);
private:
    ControlServices& remaining_;
};

} // namespace tse::traffic
