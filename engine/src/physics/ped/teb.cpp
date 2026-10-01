#include <cstdint>
#include <cstring>

#include "../../core/lifted/runtime.h"
#include "pedphys.h"

namespace tse::pedphys {

uint8_t g_teb[0x60];

namespace {

struct TlsBlock {
    uint8_t b[0x640];
};
TlsBlock g_tlsBlock;
uint64_t g_tlsSlots[1024];

void setUpTeb() {
    int32_t epoch = INT32_MAX;
    std::memcpy(g_tlsBlock.b + 0x634, &epoch, 4);
    for (uint64_t& s : g_tlsSlots) s = reinterpret_cast<uint64_t>(&g_tlsBlock);
    uint64_t slots = reinterpret_cast<uint64_t>(g_tlsSlots);
    std::memcpy(g_teb + 0x58, &slots, 8);
    liftHostRange(g_teb, sizeof g_teb);
    liftHostRange(g_tlsSlots, sizeof g_tlsSlots);
    liftHostRange(&g_tlsBlock, sizeof g_tlsBlock);
}

}  // namespace

void tebOnce() {
    static const bool ready = (setUpTeb(), true);
    (void)ready;
}

}  // namespace tse::pedphys
