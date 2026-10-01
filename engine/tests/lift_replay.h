// Recorded GTA memory for lift.py translations built with TSE_LIFT_REPLAY (engine/src/core/lifted/runtime.h):
// regions copied from hook dumps at their GTA addresses. Accesses outside every region and outside the
// translation's own stack and constants are misses: they read a zeroed scratch block and are counted by address,
// so one run lists all the memory a replay still needs.
#pragma once
#include <cstdint>
#include <map>
#include <span>
#include <vector>

#include "../../tests/common/recording.h"

namespace tse::replay {

void clearMemory();                                        // drops regions (not host ranges) and misses
void addRegion(uint64_t gtaAddr, std::span<const uint8_t> bytes);
void addDumps(const ts::CallRecord& rec);                  // every readable memory dump of the record
uint8_t* region(uint64_t gtaAddr, size_t n);               // copy of [gtaAddr, gtaAddr+n), nullptr if absent
const std::map<uint64_t, uint64_t>& misses();              // address -> count since the last clearMemory

}  // namespace tse::replay
