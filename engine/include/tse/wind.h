// GTA V's wind field (the object at [0x3d73c30]: six disturbance groups, gusts and the wind grid the weather's wind
// drives), the game's code translated from GTA5_Enhanced 1.0.1158.13 by engine/tools/lift.py
// (engine/tools/ambient/lift_wind.sh). Its state lives in the mapped GTA image and the weather's +0x1b60 slots;
// engine/tests/wind_oracle.cpp compares it with the original code on the same memory.
#pragma once
#include <cstdint>

namespace tse::ambient {
struct Weather;
}

namespace tse::wind {

// What the wind code asks the rest of the game.
struct WindHost {
    // the allocator 0x16b0 (size, alignment)
    virtual uint64_t alloc(uint64_t size, uint64_t align) = 0;
    // water height at the position into *height 0xb0c0c0: 0 no water, 1 ocean, 2 river
    virtual uint32_t waterHeight(uint64_t position, uint64_t height) = 0;
    // river flow (x, y) at the position into *flow 0x3340d0
    virtual void riverFlow(uint64_t position, uint64_t flow) = 0;
    // the player ped's velocity (entity vf 0x388), a pointer to the vector
    virtual uint64_t entityVelocity(uint64_t entity) = 0;
};
extern WindHost* gWindHost;

// The weather init's wind part (0x12cf3f0 mode 1): constructs the field and points the weather's +0x1b60 slots at
// its groups.
void windInit(ambient::Weather& w);
// 0x12d1690, the tail of the weather update: the weather's wind speed into the field, and the field's update.
void windUpdate(ambient::Weather& w);

}  // namespace tse::wind
