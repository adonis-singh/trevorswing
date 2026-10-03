// TEB of the thread the lift.py translations run on (their gs operands, lift.py --gs gTeb): +0x58 the TLS slot array,
// every slot pointing at one TLS block in the exe's .tls layout. Storage belongs to the current host thread;
// boot guests remain serialized. A caller-supplied TEB is selected by tse::NativeTebScope after regeneration.
#pragma once
#include <cstdint>
#include <cstring>
#include "tse/native_teb.h"

alignas(16) inline thread_local uint8_t gTeb[0x60];
alignas(16) inline thread_local uint64_t gTlsSlots[1024];
// The translations' own TLS block, for those that run without a captured one (src/ambient/lift_host.inc); GTA's
// .tls template (0x5083000) is 0x15ce8 bytes.
alignas(16) inline thread_local uint8_t gTlsBlock[0x16000];

inline void useTls(uint64_t block) {
    uint64_t slots = reinterpret_cast<uint64_t>(gTlsSlots);
    std::memcpy(gTeb + 0x58, &slots, 8);
    for (uint64_t& s : gTlsSlots) s = block;
}
