#include <cstdint>
#include <cstring>

#include "../../core/lifted/runtime.h"
#include "pedphys.h"

namespace tse::pedphys {

uint8_t g_teb[0x60];
namespace { thread_local const uint8_t* runtimeTeb=nullptr; }
const uint8_t* pedTeb() {return runtimeTeb?runtimeTeb:g_teb;}
const uint8_t* setPedTeb(const uint8_t* teb) {auto prior=runtimeTeb;runtimeTeb=teb;return prior;}

namespace {

uint64_t g_tlsSlots[1024];

void setUpTeb() {
    uint64_t slots = reinterpret_cast<uint64_t>(g_tlsSlots);
    std::memcpy(g_teb + 0x58, &slots, 8);
    liftHostRange(g_teb, sizeof g_teb);
    liftHostRange(g_tlsSlots, sizeof g_tlsSlots);
}

}  // namespace

void tebOnce() {
    static const bool ready = (setUpTeb(), true);
    (void)ready;
}

void useTls(uint64_t block) {
    tebOnce();
    for (uint64_t& s : g_tlsSlots) s = block;
}

}  // namespace tse::pedphys
