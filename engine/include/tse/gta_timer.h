// GTA's game timers (fwTimer) in the mapped GTA image (tse::mapGtaImage), advanced by GTA's own code translated
// instruction by instruction: the nine 0x20-byte timer records 0x2e97228..0x2e97328 (the game timer's ms at
// 0x2e97268, its time step in seconds at 0x2e97274), the frame rate statistics 0x2e1da40..0x2e1daa0 and the pause
// flags 0x2e97414..0x2e97425 that GTA's other code reads.
#pragma once

#include <cstdint>

namespace tse::timer {

struct TimerHost {
    virtual ~TimerHost() = default;
    // QueryPerformanceCounter (0x12c8a0); the update reads it twice
    virtual uint64_t counter() = 0;
};

// the timers' static initialiser 0x158bf0 and the seconds per counter tick, 1 / frequency as 0x12d280 sets it
void timerInit(uint64_t frequency);
// one frame: 0x158d20
void timerUpdate(TimerHost& host);

}  // namespace tse::timer
