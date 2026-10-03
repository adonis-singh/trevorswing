// GTA Enhanced static collision resources and instances, 9513d0/93a450; docs/re-gta/bounds.md.
#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

struct LiftCpu;

namespace tse::bounds {

// RSC7 page address (system 50000000 or graphics 60000000), size and caller-owned memory.
struct ResourcePage {
    uint64_t file, size, memory;
};
std::vector<ResourcePage> resourcePages(uint32_t systemFlags, uint32_t graphicsFlags);

// Native datResourceMap: system/graphics u8 counts, root+8, {file,memory,size} pages+10.
constexpr size_t kResourceMapSize = 0xc18, kResourceMapPages = 128;
void buildResourceMap(uint8_t* map, const std::vector<ResourcePage>& pages);

// Runs existing 9513d0 placement or93a450 store registration on the actual caller register
// file/stack and borrowed TEB. target is the guest VA; GPR4 points at the return slot.
// 9513d0 takes R8=datResourceMap;93a450 takes RCX=store,EDX=slot,R8=placed root.
// Resource pages, pool/simulator/store state and TLS remain owned by the caller. Provide
// TrafficServiceScope for native locks, TLS initialization, placement callbacks and imports;
// no default service or replay state is installed. NativeTebScope restores nested callers.
void runBounds(LiftCpu& cpu, uint64_t target, uint64_t actualTeb);

} // namespace tse::bounds
