// Installed GE-Proton11-3 winex11.so send_mouse_input2a980; native INPUT40.
#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>

namespace tse::boot {
struct MouseInput {
    uint32_t type,pad;
    uint32_t x,y,data,flags,time,mousePad;
    uint64_t extraInfo;
    bool operator==(const MouseInput&)const=default;
};
static_assert(sizeof(MouseInput)==40&&offsetof(MouseInput,x)==8&&offsetof(MouseInput,extraInfo)==32);
struct MouseInputServices {
    std::function<uint64_t(uint64_t window)> windowData;
    std::function<void(uint64_t data)> releaseWindowData;
    // Actual winex11 per-thread driver data from TEB+800. Required fields are
    // last mouse window+10, capture XID+50 and capture-active DWORD+58.
    std::function<void*()> threadData;
    // Native server requestA6: low32 HWND and [x,y,x+1,y+1]. Status is ignored.
    std::function<uint32_t(uint32_t window,uint32_t x,uint32_t y,uint32_t right,uint32_t bottom)> cursorRectangle;
    // NtUserCallHwndParam(window, {type2, INPUT*, extra0}, code1a). Its backend
    // owns real hardware input delivery; this CPU adapter does not create MSGs.
    std::function<void(uint64_t window,MouseInput&)> hardwareInput;
};
// Leaves padding and all other fields unchanged except writes by required
// services. Even a rejected window/capture first gets the native type=0 store.
void sendMouseInput(uint64_t window,uint64_t xWindow,uint32_t state,MouseInput&,MouseInputServices&);
}
