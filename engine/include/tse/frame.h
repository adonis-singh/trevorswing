// GTA gameSkeleton update-mode dispatch (0x156fe0), groups (0x15c260), and elements (0x15c200).
#pragma once
#include <cstdint>

namespace tse::traffic {

// Dispatch a translated callback, never execute target as machine code. target is the live function pointer;
// node is native RCX (also retained by an element's tail jump). rsp is its entry return-address slot.
// The host must reject callbacks it cannot run; silently skipping them does not produce a GTA frame.
using FrameCall = void (*)(void* context, uint64_t target, uint64_t rsp, uint64_t node);

// Walk the caller's boot-created skeleton (+0x140 update modes), selecting the first exact mode match.
// Mode 2 is gameplay. No snapshots, owned copies, sorting, or filtering: callbacks may change the live lists.
// The caller supplies native stack space, as for VehiclePopulation/PedPopulation. This is the scheduler only;
// world creation and every dispatched system must be available before a complete frame can run.
void UpdateFrame(uint64_t rsp, uint64_t skeleton, uint32_t mode, FrameCall call, void* context);

}  // namespace tse::traffic
