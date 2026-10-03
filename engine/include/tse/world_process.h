// GTA Enhanced world-process boundary 0xc4fde0, invoked by gameSkeleton update mode 2.
#pragma once
#include <cstdint>

namespace tse::traffic {

struct WorldServices {
    virtual ~WorldServices() = default;
    // Run the translated system at target (a live code pointer). Arguments are the defined integer inputs;
    // unused volatile registers are not inputs. Every call is mandatory, including unknown virtual targets.
    // rsp points to the native return slot; the final 135ec40 call is a tail call on the original rsp.
    virtual void call(uint64_t rsp, uint64_t target, uint64_t rcx = 0, uint64_t rdx = 0, uint64_t r8 = 0) = 0;
};

// Uses caller-owned globals, rereading gates after callbacks. The c50bf0 control pass includes entity control,
// AI drains and physics slices; supplying only a simulator step is insufficient. No captured state is loaded.
void WorldProcess(uint64_t rsp, WorldServices& services);

}  // namespace tse::traffic
