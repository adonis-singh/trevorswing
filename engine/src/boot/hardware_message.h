// Installed GE-Proton11-3 wineserver alloc_hardware_message444f0.
#pragma once
#include <cstdint>
#include <functional>
namespace tse::boot {
struct HardwareMessageHeap {
    // Native mem_alloc owns real heap/error state. Allocation0 is a real
    // failure; storage remains owned until its native message lifetime ends.
    std::function<uint64_t(uint64_t bytes)> allocate;
    std::function<void(uint64_t memory)> release;
};
// Message88: kind7+10,time+38,payload+40,payloadSize+48; payload48+extra:
// extraInfo+0,size+8,raw-input flags+18. Other authored bytes start zero.
// First allocation failure returns0; second failure releases only the first.
// Allocation length is64-bit48+extra; stored payload length wraps asDWORD.
uint64_t allocateHardwareMessage(uint64_t extraInfo,uint64_t rawInputFlags,uint32_t time,
                                 uint32_t extraSize,HardwareMessageHeap&);
}
