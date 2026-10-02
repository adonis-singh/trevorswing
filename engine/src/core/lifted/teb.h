// TEB of the thread the lift.py translations run on (their gs operands, lift.py --gs gTeb): +0x58 the TLS slot array,
// every slot pointing at one TLS block in the exe's .tls layout (useTls: the captured or recorded block of GTA's
// thread). Global: a file that includes runtime.h inside a namespace includes this header at file scope first.
#pragma once
#include <cstdint>
#include <cstring>

alignas(16) inline uint8_t gTeb[0x60];
alignas(16) inline uint64_t gTlsSlots[1024];
// The translations' own TLS block, for those that run without a captured one (src/ambient/lift_host.inc); GTA's
// .tls template (0x5083000) is 0x15ce8 bytes.
alignas(16) inline uint8_t gTlsBlock[0x16000];

inline void useTls(uint64_t block) {
    uint64_t slots = reinterpret_cast<uint64_t>(gTlsSlots);
    std::memcpy(gTeb + 0x58, &slots, 8);
    for (uint64_t& s : gTlsSlots) s = block;
}
