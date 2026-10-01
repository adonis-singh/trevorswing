// Windows TEB (gs operands of the vehicle translations) as GTA's worker threads see it: every TLS slot points at a
// block whose thread-static epoch (+0x634) is above any guard, so thread-safe statics read as initialised.
#pragma once
#include <climits>
#include <cstdint>
#include <cstring>

namespace tse::veh {

struct Teb {
    alignas(16) uint8_t teb[0x100];
    uint64_t slots[64];
    alignas(16) uint8_t block[0x1000];
    Teb() {
        std::memset(teb, 0, sizeof teb);
        std::memset(block, 0, sizeof block);
        int32_t epoch = INT_MAX;
        std::memcpy(block + 0x634, &epoch, 4);
        for (auto& s : slots) s = reinterpret_cast<uint64_t>(block);
        uint64_t p = reinterpret_cast<uint64_t>(slots);
        std::memcpy(teb + 0x58, &p, 8);
    }
};
inline Teb gTebStore;
inline uint8_t* const gTeb = gTebStore.teb;

}  // namespace tse::veh
