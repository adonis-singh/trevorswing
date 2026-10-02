// GTA's collision bounds (phBound) in GTA's layout, from the raw .ybn resources: their pages as the game file holds
// them, placed by GTA's own resource placement (docs/re-gta/bounds.md), translated by
// engine/tools/bounds/lift.sh into lifted/9513d0.inc.
#pragma once

#include <cstdint>
#include <vector>

namespace tse::bounds {

// One page of a resource: its address in the file's address space (0x50000000 + offset for system pages,
// 0x60000000 + offset for graphics pages), its size, and where it is in memory.
struct ResourcePage {
    uint64_t file, size, memory;
};

// The pages of a resource from its RSC7 page flags (CodeWalker RpfResourcePageFlags), in file order: the counts of
// 9 size classes from 0x200 << (flags & 0xf) << 8 down to << 0, largest first. memory is left 0.
std::vector<ResourcePage> resourcePages(uint32_t systemFlags, uint32_t graphicsFlags);

// GTA's datResourceMap of the pages, as fwStaticBoundsStore's loader hands it to PlaceResource (layout read by
// 0x127bf80): u8 system page count, u8 graphics page count, +8 the root object (the first system page), +0x10
// per page {u64 file address, u64 memory address, u64 size} (at most kResourceMapPages; PlaceResource clears +0xc10
// after them).
constexpr size_t kResourceMapSize = 0xc18, kResourceMapPages = 128;
void buildResourceMap(uint8_t* map, const std::vector<ResourcePage>& pages);

// fwStaticBoundsStore vf 12 PlaceResource 0x9513d0 on map: the datResource 0x127bf80, the phBound placement
// 0x1ccae20 -> 0x1cbb130 (vtables, pointers, the page map at root +8) and the release of the graphics pages.
// Runs at entry rsp `rsp` (the return address slot) on a stack the caller owns, with 0x1000 bytes above it; gs is
// core/lifted/teb.h: useTls first, on a TLS block whose +0x638 (initialised) is set.
void placeResource(uint64_t rsp, uint64_t map);

// fwStaticBoundsStore vf 44 0x93a450(store, index, root) after the placement: the slot's root and box (store +0xd8),
// then for a composite root one instance per child through the store's factory [store+0x1c0] (vf1 0x1055050:
// archetype, phInst, the simulator's insert 0x107f1b0, the game entity). Stack and gs as placeResource.
void setResource(uint64_t rsp, uint64_t store, uint32_t index, uint64_t root);

}  // namespace tse::bounds
