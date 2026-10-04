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

// Installed GE-Proton11-3 winex11.so EVENT_x11_time_to_win32_time (1d380):
// Retain adjustment76b68. NtGetTickCount5c410 supplies cached shared-page+320
// for this event; fresh WinMM timeGetTime is a different source.
// Event timestamp0 is not a request for the current/frame time.
struct WindowMessageClock {
    uint32_t adjustment=0;
    uint32_t convert(uint64_t serverTime,uint32_t uptime) {
        if(!adjustment){
            if(!serverTime)return 0;
            adjustment=uint32_t(serverTime)-uptime;return uptime;
        }
        const uint32_t mapped=uint32_t(serverTime)-adjustment;
        if(uptime>=mapped||!serverTime)return mapped;
        const uint32_t ahead=mapped-uptime;
        if(ahead>9999)return mapped;
        adjustment+=ahead;return uptime;
    }
};

} // namespace tse::boot
