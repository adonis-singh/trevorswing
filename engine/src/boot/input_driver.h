// Installed GE-Proton11-3 winex11 driver records: 37c60/3bb40/3bbb0/40540/3b3f0.
#pragma once
#include <array>
#include <cstdint>
#include <functional>

namespace tse::boot {
using DriverWindowVisual=std::array<uint8_t,64>;
using DriverWindowRectangle=std::array<uint32_t,4>;
using DriverWindowRectangles=std::array<DriverWindowRectangle,3>;
struct DriverWindowState {
    uint64_t gdiDisplay;
    uint32_t dataContext;
    const DriverWindowVisual& defaultVisual;
};
struct DriverWindowServices {
    // Actual calloc(1,438), free and the driver's recursive win_data_mutex.
    // Allocation and successful lookup return with this mutex held.
    std::function<uint64_t(uint64_t count,uint64_t bytes)> calloc;
    std::function<void(uint64_t)> free;
    std::function<void()> lock,unlock;
    std::function<uint32_t(uint64_t display,uint64_t key,uint32_t context,uint64_t data)> saveContext;
    std::function<uint32_t(uint64_t display,uint64_t key,uint32_t context,uint64_t& data)> findContext;
    std::function<uint32_t(uint64_t display,uint64_t key,uint32_t context)> deleteContext;
    std::function<uint64_t(uint64_t window,uint32_t kind)> ancestor;
    std::function<uint32_t()> desktopWindow;
    std::function<uint64_t(uint64_t window)> windowThread;
    std::function<uint32_t()> currentThreadId;
    // initializeThreadData is the actual native4a810 producer; threadData reads
    // the existing TEB+800 driver record. Its first field is the thread display.
    std::function<uint64_t()> initializeThreadData,threadData;
    std::function<void()> initializeClipWindow;
    // These are complete producer/lifetime boundaries, not permission to fill
    // XIDs from a snapshot. Whole XID+58 and attached client XID+60 are distinct.
    std::function<void(uint64_t data)> createWholeWindow;
    std::function<void(uint64_t data,uint32_t alreadyDestroyed)> destroyWholeWindow;
    std::function<void(uint64_t display,uint64_t pixmap)> freePixmap;
    std::function<void(uint64_t hostWindow)> releaseHostWindow;
};
uint64_t allocateDriverWindow(uint64_t threadDisplay,uint64_t window,
                              const DriverWindowState&,DriverWindowServices&);
uint64_t getDriverWindow(uint64_t window,const DriverWindowState&,DriverWindowServices&);
void releaseDriverWindow(uint64_t data,DriverWindowServices&);
// Native diagnostic logging is disabled, matching the isolated SDK policy.
// rectangles are window/visible-whole/client RECTs from the real position caller.
uint32_t changingDriverWindowPosition(uint64_t window,uint32_t flags,uint32_t hasShape,
                                      const DriverWindowRectangles&,
                                      const DriverWindowState&,DriverWindowServices&);
void destroyDriverWindow(uint64_t window,const DriverWindowState&,DriverWindowServices&);
}
