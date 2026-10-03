// Win64 MSG48/new queue bits, measured by installed user32 --window-messages.
#pragma once
#include <cstddef>
#include <cstdint>

namespace tse::boot {
struct WindowMessage {
    uint64_t window;
    uint32_t message,pad;
    uint64_t wparam,lparam;
    uint32_t time;
    int32_t x,y;
    uint32_t tail;
};
static_assert(sizeof(WindowMessage)==48);
static_assert(offsetof(WindowMessage,wparam)==0x10&&offsetof(WindowMessage,time)==0x20);

} // namespace tse::boot
