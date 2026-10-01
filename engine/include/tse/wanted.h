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
    int32_t thresholds[6];    // 0x4716f98 WantedLevelThresholds; the port requires its count (0x4716fa0) to be 6
    int32_t pointsCap;        // 0x28e27fc
    uint32_t knownMsUnseen;   // 0x4716650: knownMs for a report not seen by a cop
    int32_t hiddenDecayMs;    // 0x4716648
    uint32_t speedingDelayMs;  // 0x4716640: at level 1, a cop seeing a fast vehicle this long after first reports it
    float speedingSpeed;      // 0x47d930c
    float evasionBaseSec;     // 0x4716654
};

// CPlayerInfo +0x830. Fields the ported functions touch, at their GTA offsets.
struct alignas(16) Wanted {
    uint8_t unk0[0x20];
    int32_t pointsToApply;    // 0x20
    int32_t unk24;
    uint32_t unk28;           // 0x28: timer when the level last changed (unless 0x4738fbc)
    uint32_t pendingNowMs;    // 0x2c: SET_PLAYER_WANTED_LEVEL_NOW applies at this timer (0 none)
    int32_t msOutsideRadius;  // 0x30
    uint32_t lastCrimeMs;     // 0x34
    uint8_t unk38[4];
    float difficulty;         // 0x3c (0x12cdd30)
    float difficultyAgeSec;   // 0x40
    uint8_t unk44;            // 0x44, 0x404, 0xa0: per-level values set with the level (1/1/0 at level 1 ... 3/10/30 at 5)
    uint8_t unk45[0xb];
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
    int32_t unkac;            // 0xac: a cop (type 0x18000) reports only this long after its +0x11c4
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
    uint8_t unkdc[0x3e8 - 0xdc];
    uint64_t unk3e8;
    uint32_t unk3f0;
    uint8_t unk3f4[4];
    uint64_t obj3f8;          // 0x3f8: created by 0x1a16da0(ped) while wanted, released by 0x1a16cd0
    float unk400;             // 0x400: seconds, += timestep; 1e8 when the level drops to 0
    uint8_t unk404;
    uint8_t unk405[0x4c0 - 0x405];
    uint8_t levelFlagsSeen;   // 0x4c0: (flagsA2 & 7) != 0 at the last re-evaluation
    uint8_t unk4c1;           // 0x4c1: set by every level change
    uint8_t unk4c2, unk4c3;
    uint8_t unk4c4[4];
    uint32_t unk4c8;          // 0x4c8: game timer when the level dropped to 0
    float unk4cc;             // 0x4cc: on a gain from 0, 0x4716654 (+ 0x12cb770 if +0x4c1); -1 when a cop sees
    uint8_t unk4d0[4];
    int32_t unk4d4;           // 0x4d4: 3 or 5 run the ped/audio resets when the level drops to 0
    uint8_t unk4d8[8];
    uint64_t ped;             // 0x4e0
    uint8_t unk4e8[8];
};
static_assert(offsetof(Wanted, pendingNowMs) == 0x2c && offsetof(Wanted, difficulty) == 0x3c);
static_assert(offsetof(Wanted, lastSeen) == 0x50 && offsetof(Wanted, knownUntilMs) == 0x94);
static_assert(offsetof(Wanted, flags) == 0xa3 && offsetof(Wanted, level) == 0xb8 && offsetof(Wanted, searchArea) == 0xc8);
static_assert(offsetof(Wanted, witnessCount) == 0xd8 && offsetof(Wanted, obj3f8) == 0x3f8);
static_assert(offsetof(Wanted, levelFlagsSeen) == 0x4c0 && offsetof(Wanted, unk4cc) == 0x4cc && offsetof(Wanted, ped) == 0x4e0);
static_assert(offsetof(Wanted, unkac) == 0xac && offsetof(Wanted, unk3e8) == 0x3e8 && offsetof(Wanted, unk404) == 0x404);
static_assert(offsetof(Wanted, unk4c8) == 0x4c8 && offsetof(Wanted, unk4d4) == 0x4d4 && sizeof(Wanted) == 0x4f0);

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
    bool g4738fbc;            // 0x4738fbc != 0: a level change does not stamp +0x28
};

// The ped reporting the player to 0x12cb8e0.
struct WantedCop {
    bool cop;                 // (+0x1098 & 0x1fc000) == 0x18000
    uint32_t lastMs;          // +0x11c4
    float range;              // +0x10a0 -> +0xcfc
    bool inVehicle;           // +0x144b bit 6 and +0x1530 set
    float pos[4];             // +0x90
};

// The callees of the ported CWanted functions that are not ported, called in the same order with the same
// arguments.
class WantedHost {
public:
    virtual ~WantedHost() = default;
    // Callees whose effects are outside CWanted (audio, speech, ped tasks, the network), with their integer
    // arguments: 0xb4a1c0, 0xc84030, 0x1b03790, 0x1832930, 0x1888040 (ped resets on a drop to 0), 0x15a420 (network),
    // 0x7889f0 (a, b, c), 0x9999f0 (scanner: old level, a, far), 0x12cb630, 0x1b7b910 (SUSPECT_SPOTTED), 0x9bae80.
    virtual void sideEffect(uint32_t fn, uint32_t a, uint32_t b, uint32_t c) = 0;
    // 0x12c89f0 on a rise to 4 stars: the first cop among the ped's nearby peds says REQUEST_NOOSE (0x9c9d70).
    virtual void requestNoose() = 0;
    virtual float dispatchDelay() = 0;              // 0x12cb770(0x4717e90): resets the dispatch services' timers
    virtual void vehicleVelocity(float out[3]) = 0;  // the ped's vehicle's virtual +0x388
    virtual void reportCrime(Wanted& w) = 0;        // 0x12be1b0(w, w + 0x60, 2, 0, 0x10, 1, 0xff)
    virtual void markVehicle() = 0;                 // the ped's vehicle +0x97c |= 8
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

// 0x12c89f0: the level from +0x20 (capped) against the thresholds. b reports the position as if seen (0x12cb8e0
// without a cop); a is passed on.
void wantedSetLevelFromPoints(Wanted& w, const WantedFrame& f, const WantedTuning& t, WantedHost& h, const float pos[4],
                              bool a, bool b);

// 0x12cb8e0: the player reported at pos, by cop (may be null) if it is in range. seenByCop: a cop saw the player
// (stamps +0x84 and +0x88, the level-1 speeding report); a marks the player's vehicle.
void wantedSpotted(Wanted& w, const WantedFrame& f, const WantedTuning& t, WantedHost& h, const WantedCop* cop,
                   const float pos[4], int32_t oldLevel, bool a, bool seenByCop);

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
