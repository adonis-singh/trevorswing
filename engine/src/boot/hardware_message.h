// Installed GE-Proton11-3 wineserver alloc_hardware_message444f0.
#pragma once
#include <cstdint>
#include <functional>
#include <span>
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
// Installed update_key_state451c0; caller owns/serializes the actual256B table.
// Down toggles bit0 only from released state; asynchronous mode also sets40.
// Mouse X-button selection compares the entire64-bit wParam>>16 to1/2.
void updateHardwareKeyState(std::span<uint8_t,256> state,uint32_t message,uint64_t wparam,uint32_t asynchronous);
// Native thread-input hardware list sentinel+58/tail+60. Message links+0/+8,
// kind+10/window+14/message+18/result-lock+50. Borrowed actual live records.
uint64_t findHardwareMouseMessage(uint64_t threadInput,uint64_t incoming);
uint32_t mergeHardwareMessage(uint64_t threadInput,uint32_t message,uint64_t incoming);
}
