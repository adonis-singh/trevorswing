// GTA V's wanted level (CWanted), ported from GTA5_Enhanced 1.0.1158.13. Addresses and field map in
// docs/re-gta/wanted.md; engine/tests/wanted_oracle.cpp compares every function with the original code.
#pragma once
#include <cstddef>
#include <cstdint>

namespace tse::ambient {

// One wanted level's difficulty weights: 0x266f110[level] points at 0x4716078 + level * 0x28.
struct WantedDifficulty {
    float base, baseWeight, radiusWeight, randomWeight;
    float decayMaxSec, decayWeight;  // the decay over CWanted +0x9c, capped at decayMaxSec
    uint8_t decayGated;              // apply the decay only while 0x472daa0 is set
};

// dispatch.meta CDispatchData, the wanted tunables and the difficulty tables.
struct WantedTuning {
    float spRadius[6];        // 0x4716fa8 SingleplayerWantedLevelRadius
    float mpRadius[6];        // 0x4716fb8 MultiplayerWantedLevelRadius
    float heliRadiusScale;    // 0x4717060 InHeliRadiusMultiplier
    WantedDifficulty difficulty[6];
    uint32_t knownMs;         // 0x471664c: how long the police know the position after seeing the player
    float hiddenRadiusSq;     // 0x4716688 (400, set by a guarded static initialiser)
    int32_t escapeMs;         // 0x4716ff8: time outside the search radius that clears the level, and crime memory
    float difficultyPeriodSec;  // 0x471663c
};

// CPlayerInfo +0x830. Fields the ported functions touch, at their GTA offsets.
struct alignas(16) Wanted {
    uint8_t unk0[0x20];
    int32_t pointsToApply;    // 0x20
    int32_t unk24;
    int32_t unk28;
    uint32_t pendingNowMs;    // 0x2c: SET_PLAYER_WANTED_LEVEL_NOW applies at this timer (0 none)
    int32_t msOutsideRadius;  // 0x30
    uint32_t lastCrimeMs;     // 0x34
    uint8_t unk38[4];
    float difficulty;         // 0x3c (0x12cdd30)
    float difficultyAgeSec;   // 0x40
    uint8_t unk44[0xc];
    float lastSeen[4];        // 0x50: player position when last seen, w = 0
    float searchCentre[4];    // 0x60
    float seenPedPos[4];      // 0x70: the ped's (or its attachment's) position when last seen
    uint32_t seenMs, seenMs2;  // 0x80, 0x84
    uint32_t unk88;
    uint32_t hiddenMs;        // 0x8c
    uint32_t unk90;
    uint32_t knownUntilMs;    // 0x94
    uint8_t unk98[4];
    float decaySec;           // 0x9c
    uint16_t unka0;
    uint8_t flagsA2;          // 0xa2: bits 0-2 re-evaluate the level when they change
    uint8_t flags;            // 0xa3: bit 0 crime pending, bit 1 seen this frame, bit 4 hidden
    float wantedMs;           // 0xa4: stats, ms with a wanted level
    float fiveStarMs;         // 0xa8: stats, ms at 5 stars
    uint8_t unkac[4];
    uint8_t wantedTimed;      // 0xb0
    uint8_t fiveStarTimed;    // 0xb1
    uint8_t outsideFlag;      // 0xb2
    uint8_t unkb3[5];
    int32_t level;            // 0xb8
    int32_t points;           // 0xbc
    int32_t pendingPoints;    // 0xc0
    int32_t character;        // 0xc4: stats character (5 = the current one)
    uint64_t searchArea;      // 0xc8: reference set through 0x33e90
    uint8_t* witnesses;       // 0xd0: records of 0x90 bytes; +0x68 int, +0x88 byte
    int32_t witnessCount;     // 0xd8
    uint8_t unkdc[0x3f8 - 0xdc];
    uint64_t obj3f8;          // 0x3f8: created by 0x1a16da0(ped) while wanted, released by 0x1a16cd0
    float unk400;             // 0x400: seconds, += timestep
    uint8_t unk404[0x4c0 - 0x404];
    uint8_t levelFlagsSeen;   // 0x4c0: (flagsA2 & 7) != 0 at the last re-evaluation
    uint8_t unk4c1;
    uint8_t unk4c2, unk4c3;
    uint8_t unk4c4[8];
    float unk4cc;
    uint8_t unk4d0[0x10];
    uint64_t ped;             // 0x4e0
    uint8_t unk4e8[8];
};
static_assert(offsetof(Wanted, pendingNowMs) == 0x2c && offsetof(Wanted, difficulty) == 0x3c);
static_assert(offsetof(Wanted, lastSeen) == 0x50 && offsetof(Wanted, knownUntilMs) == 0x94);
static_assert(offsetof(Wanted, flags) == 0xa3 && offsetof(Wanted, level) == 0xb8 && offsetof(Wanted, searchArea) == 0xc8);
static_assert(offsetof(Wanted, witnessCount) == 0xd8 && offsetof(Wanted, obj3f8) == 0x3f8);
static_assert(offsetof(Wanted, levelFlagsSeen) == 0x4c0 && offsetof(Wanted, unk4cc) == 0x4cc && offsetof(Wanted, ped) == 0x4e0);

// What CWanted::Update reads besides the object: its arguments, the player ped and the globals.
struct WantedFrame {
    float pos[4];             // arg 2: the player position
    bool vehicleSeen;         // arg 3 (a vehicle) set and its +0x977 bit 1
    bool local, singlePlayer;  // args 4 and 5
    float pedPos[4];          // ped +0x90
    bool pedAttached;         // ped +0x14a2 bit 1: the seen position comes from 0x163d700 when it succeeds
    bool pedType2;            // (ped +0x1090 & 3) == 2
    bool inVehicle;           // ped +0x144b bit 6
    bool hasVehicle;          // ped +0x1530 set
    uint32_t vehicleType;     // vehicle +0xc28
    bool hasPlayerInfo;       // ped +0x10a8 set
    int32_t playerInfo274;    // player info +0x274
    uint32_t timerMs;         // 0x2a7dd30
    uint32_t gameTimerMs;     // 0x2e97268
    uint32_t frameMs;         // 0x2e97278
    uint32_t statFrameMs;     // 0x2e97238
    float timestep;           // 0x2e97274
    uint32_t cooldownMs[3];   // 0x47107d0, 0x47107dc, 0x47107c8: 0 or a timer, 600 s
    bool useRadius;           // 0x471603e
    bool network;             // 0x29cb211
    bool decayGate;           // 0x472daa0
};

// The callees of CWanted::Update that are not ported, called in the same order with the same arguments.
class WantedHost {
public:
    virtual ~WantedHost() = default;
    virtual void setLevelFromPoints(Wanted& w, const float pos[4], bool a, bool b) = 0;  // 0x12c89f0
    virtual bool attachedPosition(float out[4]) = 0;                                       // 0x163d700(ped, out)
    virtual bool d3ff30(float range) = 0;                                                  // 0xd3ff30(ped, 5.0)
    // 0x12ec670 + 0x12c98a0: the search-area object; true with its pool index on success.
    virtual bool createSearchArea(Wanted& w, uint32_t& index) = 0;
    virtual uint64_t searchAreaPool(uint32_t index) = 0;                                   // 0x471b0b8[index]
    virtual void assignRef(uint64_t& field, uint64_t value) = 0;                           // 0x33e90(&field, value)
    virtual bool statsReady() = 0;                                                         // 0x20e9610
    virtual int32_t currentCharacter() = 0;                                                // 0x1c3a430
    virtual int32_t statIndex(uint32_t table, int32_t character) = 0;                      // 0x1ea5610(table, character)
    virtual void statOp(uint32_t fn, int32_t index, float value, int32_t mode) = 0;        // 0x1c3b070 / 0x1c3b090 / 0x1c3aaa0
    virtual void perFrame(uint32_t fn, Wanted& w) = 0;  // 0x12c9c50, 0x12c9d40, 0x12ca870(+0x410), 0x12ca8e0, 0x12cab80, 0x12caed0
    virtual uint64_t create3f8() = 0;                                                      // 0x1a16da0(ped)
    virtual void release3f8(uint64_t obj) = 0;                                             // 0x1a16cd0(obj)
    virtual int32_t a0fac0() = 0;                                                          // 0x1a0fac0([0x47d95e0] + 0x28, ped, 3, 0, 0)
    virtual void cb100(Wanted& w) = 0;                                                     // 0x12cb100
};

// 0x12c8eb0: CWanted::Update. crtSeed is the rand() state (the difficulty refresh draws one).
void wantedUpdate(Wanted& w, const WantedFrame& f, const WantedTuning& t, WantedHost& h, uint32_t& crtSeed);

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
