// Installed GE-Proton11-3 winex11.so X11DRV_Expose1dcb0, original driver/client boundary.
#pragma once
#include <array>
#include <cstdint>
#include <functional>

namespace tse::boot {
struct WindowRedraw {
    uint32_t flags,region;
    std::array<uint32_t,4> rectangle;
    uint32_t dpi;
    bool operator==(const WindowRedraw&)const=default;
};
static_assert(sizeof(WindowRedraw)==28);
struct WindowExposeServices {
    // Actual driver record: whole XID+60, whole origin+78, client origin+88.
    std::function<uint64_t(uint64_t window)> windowData;
    std::function<void(uint64_t data)> clearFullscreenPadding,releaseWindowData;
    std::function<std::array<uint32_t,2>(uint32_t x,uint32_t y)> rootToVirtual;
    // Native server requestA6, low32 HWND and the computed screen rectangle.
    std::function<uint32_t(uint32_t window,const std::array<uint32_t,4>&)> cursorRectangle;
    // NtUserCallHwndParam1c(window,0x10001), then1b(window,descriptor).
    // Providers own actual DPI/invalidation/paint state, not generated MSGs.
    std::function<uint32_t(uint64_t window,uint32_t request)> windowDpi;
    std::function<void(uint64_t window,const WindowRedraw&)> redraw;
};
// rawEvent contains the original XExposeEvent through+37. Root and driver
// storage are live borrowed records. This handler does not supply a timestamp.
uint32_t handleWindowExpose(uint64_t window,const void* rawEvent,const uint64_t& rootWindow,
                            WindowExposeServices&);
}
