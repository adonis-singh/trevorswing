// Recorded GTA memory for lift.py translations built with TSE_LIFT_REPLAY (engine/src/core/lifted/runtime.h):
// regions copied from hook dumps at their GTA addresses. Accesses outside every region and outside the
// translation's own stack and constants are misses: they read a zeroed scratch block and are counted by address,
// so one run lists all the memory a replay still needs.
#pragma once
#include <cstdint>
#include <map>
#include <span>
#include <string>
#include <vector>

#include "../../tests/common/recording.h"

void liftHostRange(const void* p, size_t n);  // host memory the translations may address directly

namespace tse::replay {

// The read-only sections of data/gta-re/GTA5_Enhanced.dump.exe (code, vtables, constants) at the recording's
// image base; reads there are served after the recorded regions and are not misses.
void setImage(uint64_t imageBase);
void clearMemory();                                        // drops regions (not host ranges) and misses
void addRegion(uint64_t gtaAddr, std::span<const uint8_t> bytes);
void addDumps(const ts::CallRecord& rec);                  // every readable memory dump of the record
uint8_t* region(uint64_t gtaAddr, size_t n);               // copy of [gtaAddr, gtaAddr+n), nullptr if absent
using Bytes = std::pair<uint64_t, std::span<const uint8_t>>;
// Adds the byte ranges as regions, ranges that touch or overlap joined into one (graph pages, snapshot pages and
// region dumps are read across their edges); later ranges overwrite earlier ones.
void addJoined(const std::vector<Bytes>& parts);
// A session's snap.bin, {u64 page, u64 unreadable, 4096 bytes} per page of game memory fetched after the recording;
// pages holds the readable ones (spans into file).
struct Snapshot {
    std::vector<uint8_t> file;
    std::vector<Bytes> pages;
};
Snapshot loadSnapshot(const std::string& path);
const std::map<uint64_t, uint64_t>& misses();              // address -> count since the last clearMemory

}  // namespace tse::replay
