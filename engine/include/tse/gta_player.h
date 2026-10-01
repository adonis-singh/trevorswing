// The player as GTA's translated ambient code reads it, [[0x434a958] +8], a CPed (the player ped's vtable 0x2703400,
// as in trevor.tscap): position +0x90, velocity +0x210
// (GetVelocity 0x1b826c0 -> 0xc420c0 returns it with no physics instance at +0x50 and +0x278 bit 0 set), the model
// info +0x20 with player_two's bounding box (+0x30 min, +0x40 max, from data/engine/ped/trevor.tscap), the player
// info +0x10a8 with no vehicle. A stand-in until the engine's player is a GTA-layout CPed (tse::GtaCapture).
#pragma once
#include <cstdint>

namespace tse {

class GtaPlayer {
public:
    // sets [0x434a958] (mapGtaImage first)
    GtaPlayer();
    ~GtaPlayer();
    GtaPlayer(const GtaPlayer&) = delete;
    GtaPlayer& operator=(const GtaPlayer&) = delete;
    void set(const float position[3], const float velocity[3]);

private:
    uint8_t* mem_;
};

}  // namespace tse
