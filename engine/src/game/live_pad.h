// The player's gamepad through SDL3, read as the pad scripts' msm2host::Pad (padfile.cpp: XInput values, triggers
// 0..1, sticks -1..1 with up positive; SDL's stick Y grows downward). No dead zone: MSM2's input update applies its own.
#pragma once
#include <SDL3/SDL_gamepad.h>

#include "traversal.h"

namespace tse {

class LivePad {
public:
    LivePad();  // SDL_INIT_GAMEPAD
    ~LivePad();
    // The state of the first connected gamepad after pumping SDL's events; a neutral pad when none is connected.
    msm2host::Pad read();

private:
    SDL_Gamepad* pad_ = nullptr;
};

}  // namespace tse
