#include <cmath>
#include <cstdint>
#include <cstdlib>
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

#include "18eff30.inc"
#include "18f2590.inc"
#include "1910bc0.inc"

}  // namespace

void tebOnce() {
    static const bool ready = (setUpTeb(), true);
    (void)ready;
}

void desiredVelocity(uint64_t task, uint64_t out, uint64_t matrix, float dt) {
    tebOnce();
    f18eff30::liftedDesVel(reinterpret_cast<const void*>(task), reinterpret_cast<const void*>(out),
                           reinterpret_cast<const void*>(matrix), dt);
}

void desiredAngularVelocity(uint64_t task, uint64_t out, uint64_t matrix, float dt) {
    tebOnce();
    f18f2590::liftedAngVel(reinterpret_cast<const void*>(task), reinterpret_cast<const void*>(out),
                           reinterpret_cast<const void*>(matrix), dt);
}

void rootDesiredVelocity(uint64_t task, uint64_t out, uint64_t matrix, float dt) {
    tebOnce();
    f1910bc0::liftedRootDesVel(reinterpret_cast<const void*>(task), reinterpret_cast<const void*>(out),
                               reinterpret_cast<const void*>(matrix), dt);
}

}  // namespace tse::pedphys
