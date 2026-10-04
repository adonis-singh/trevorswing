// Installed GE-Proton11-3 winex11.so send_mouse_input2a980; native INPUT40.
#pragma once
#include "messages.h"
#include <array>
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

struct MouseGeometry {
    // Actual winex11 root_window7ae10 and clip_rect76e70 origin, supplied by
    // the window/capture lifecycle. These are not inferred from frame size.
    uint64_t rootWindow;
    std::array<uint32_t,2> clipOrigin;
};
struct MouseEventServices {
    MouseInputServices input;
    // NtGetTickCount, reading the retained shared page before conversion.
    std::function<uint32_t()> cachedTick;
    std::function<std::array<uint32_t,2>(uint32_t x,uint32_t y)> rootToVirtual;
    std::function<void(uint64_t data,uint64_t xTime,uint32_t force)> windowUserTime;
};
// Installed map_event_coords2d0e0. windowData must return its actual driver
// record: whole XID+60, whole origin+78 and client origin+88.
void mapMouseCoordinates(uint64_t window,uint64_t xWindow,MouseInput&,const MouseGeometry&,MouseEventServices&);
enum class MouseEventKind { Motion,Enter,ButtonPress,ButtonRelease };
// Installed XEvent fields: serial+8/window+20/time+38/xy+40/state+50/button+54;
// Enter uses state+60. rawEvent remains caller-owned/readable through+63.
// input is caller-owned native stack storage; unwritten bytes are preserved.
// Native diagnostic logging is disabled, matching the isolated SDK policy.
uint32_t handleMouseEvent(MouseEventKind,uint64_t window,const void* rawEvent,MouseInput&,
                         WindowMessageClock&,const MouseGeometry&,MouseEventServices&);
}

namespace tse::boot {
using MouseHardwarePacket=std::array<uint8_t,68>;
using MouseRectangle=std::array<uint32_t,4>;
struct MouseHardwareServices {
    std::function<void(uint64_t window,uint32_t reset)> clipFullscreen;
    std::function<uint32_t()> threadDpi;
    std::function<MouseRectangle(MouseRectangle,uint32_t dpi)> rawToVirtual,virtualToRaw;
    // Installed server request7A. Complete initialized bytes are supplied;
    // provider owns actual queue/state and writes its reply in the same packet:
    // wait+8, oldXY+c/+10, newXY+14/+18. No captured/default reply is provided.
    std::function<uint32_t(MouseHardwarePacket&)> server;
    std::function<void(uint32_t x,uint32_t y)> cursorPosition;
    std::function<void(uint32_t flags)> waitMessageReply;
    // retrieve_reply({type7,window,packedBuffer0,replyBuffer0}, size0,packet).
    // Other native frame slots are uninitialized and not provider inputs.
    // The result is ignored; actual reply/LastError side effects are required.
    std::function<void(uint64_t window,MouseHardwarePacket&)> retrieveReply;
};
// Installed win32u.so send_hardware_message dbbf0, INPUT_MOUSE branch only.
// Keyboard/HID branches stop explicitly. No installed code executes in runtime.
uint32_t sendHardwareMouse(uint64_t window,uint32_t deliveryFlags,MouseInput&,MouseHardwareServices&);
// Native NtUserCallHwndParam15ccc0 case1a descriptor flags/input/extra. For a
// mouse input extra is unused; the wrapper sign-extends returned NTSTATUS.
uint64_t callMouseHardware(uint64_t window,uint32_t deliveryFlags,MouseInput&,MouseHardwareServices&);
}
