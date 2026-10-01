// GTA V's wanted level (CWanted), ported from GTA5_Enhanced 1.0.1158.13. Addresses and field map in
// docs/re-gta/wanted.md; engine/tests/wanted_oracle.cpp compares every function with the original code.
#pragma once
#include <cstdint>

namespace tse::ambient {

// One wanted level's difficulty weights: 0x266f110[level] points at 0x4716078 + level * 0x28.
struct WantedDifficulty {
    float base, baseWeight, radiusWeight, randomWeight;
    float decayMaxSec, decayWeight;  // the decay over CWanted +0x9c, capped at decayMaxSec
    uint8_t decayGated;              // apply the decay only while 0x472daa0 is set
};

// dispatch.meta CDispatchData and the difficulty tables.
struct WantedTuning {
    float spRadius[6];        // 0x4716fa8 SingleplayerWantedLevelRadius
    float mpRadius[6];        // 0x4716fb8 MultiplayerWantedLevelRadius
    float heliRadiusScale;    // 0x4717060 InHeliRadiusMultiplier
    WantedDifficulty difficulty[6];
};

// What 0x12cdd30 reads.
struct WantedDifficultyIn {
    int32_t level;            // CWanted +0xb8
    float centreX, centreY;   // CWanted +0x60: the search centre
    float decaySec;           // CWanted +0x9c
    bool hasPed;              // CWanted +0x4e0 set
    float pedX, pedY;         // ped +0x90
    bool inHeli;              // ped +0x144b bit 0x40 and its vehicle's type (+0xc28) is 8 or 9
    bool useRadius;           // 0x471603e
    bool network;             // 0x29cb211
    bool decayGate;           // 0x472daa0
};

// 0x12cdd30: CWanted +0x3c, in 0..1, refreshed by the update every 0x471663c seconds. Draws one rand() unless
// there is no ped or the level is outside 0..5.
float wantedDifficulty(const WantedDifficultyIn& in, const WantedTuning& t, uint32_t& crtSeed);

}  // namespace tse::ambient
