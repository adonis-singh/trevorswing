// GTA's ambient driving AI, ported from GTA5_Enhanced. Task chain and field offsets: docs/re-gta/traffic.md.
#pragma once
#include <cstdint>

namespace tse::traffic {

struct V4 {
    float x, y, z, w;
};

// The ped in the driver seat (CVehicle +0xca8[+0xca1]), as far as the driving tasks read it.
struct Driver {
    uint32_t flags14c8;   // CPed +0x14c8. Bits 18 and 27 turn on the drift steering correction; bit 18 caps brake
    float abilityOverride;  // CPedIntelligence +0xb58; < 0: the personality range below decides
    uint8_t abilityMin, abilityMax;  // personality (+0x14a of the ped model info) bytes +0x7a / +0x7b
    uint16_t seed;        // CPed +0xdc
};

struct Wheel {
    bool touching;  // CWheel +0x200 bit 0
    float f1b8;     // CWheel +0x1b8, compared against 0.95 .. 2.5 for the traction factor
};

// CVehicle fields the driving tasks read and write.
struct Vehicle {
    V4 right, forward;          // entity matrix rows a, b (+0x60, +0x70)
    V4 aiForward, aiPosition;   // matrix at [+0x180]: +0x10, +0x30
    V4 velocity;                // +0xb60; w = sqrt(x*x + y*y)
    int32_t type;               // +0xc28: 1 bike, 0xd boat
    uint32_t flagsC18;          // +0xc18; (flags & 6) == 4 skips the traction factor
    uint8_t flags979;           // +0x979; bit 0 = the AI pulled the handbrake for a sharp turn
    uint16_t seed;              // +0xdc
    float f13a0;                // +0x13a0
    bool handlingType8Bit7;     // sub-handling of type 8 (CHandlingData +0x158/+0x160) exists with +0x3e bit 7
    int32_t wheelCount;         // +0xc38
    Wheel wheels[10];           // +0xc30
    const Driver* driver;       // nullptr when the driver seat is empty or out of range
    // CVehicleIntelligence (+0xc10)
    float intel8c0Speed;        // +0xb6c of the entity at intelligence +0x8c0
    bool humanise;              // +0x7b7 bit 1: rate-limit brake and throttle
    float abilityOverride;      // +0x970; < 0: derived from seed
    uint8_t intel9ac;           // +0x9ac
    float leanGain[3];          // bikes: +0x9fc, +0xa00, +0xa04
    float leanState[4];         // bikes: +0xa08 integral, +0xa0c last, +0xa10 derivative, +0xa14 output
    // controls
    float steer;                // +0x9dc
    float throttle, brake;      // +0x9e4, +0x9e8
    uint8_t handbrake;          // +0x9ec
    uint32_t handbrakeTime;     // +0x9f0, game time when the handbrake went on
    float bikeThrottle;         // +0x1f84 (bikes)
    uint32_t bike1f8c;          // +0x1f8c (bikes; zeroed)
    float bikeLean;             // +0x1f78 (bikes)
};

// The controls block the tasks pass around (task +0xd0): steer, unknown, throttle, brake, handbrake, 3 bytes.
struct Controls {
    float steer, f4, throttle, brake;
    uint8_t handbrake, b11, b12, b13;
};

// CTaskVehicleGoToPointAutomobile (type 0x1cb, vtable 0x264b0c0) fields.
struct GoToPoint {
    float targetX, targetY;     // +0xa0, +0xa4
    uint32_t flags;             // +0xb4 driving flags: 0x400 drive in reverse, 0x80 cautious braking
    float cruiseSpeed;          // +0xbc
    Controls controls;          // +0xd0
    float traction;             // +0x100, smoothed wheel traction factor
    bool sharpTurnHandbrake;    // +0x104
};

// Game globals the step reads.
struct Frame {
    float batchDt;      // 0x42f3950, the dt queued with the task
    float timeStep;     // 0x2e97274
    uint32_t gameTimer; // 0x2e97268 (ms)
};

// One batch step of CTaskVehicleGoToPointAutomobile (0xf79a50, run from the batch 0xf798b0): heading error to
// the target, controls (0xfabbd0), humanised controls written to the vehicle (0xfac350), bike lean. The game
// calls SwitchEngineOn(vehicle, false, true, false) (0xe0b060) inside every step; the caller does that.
void GoToPointStep(GoToPoint& task, Vehicle& v, const Frame& f);

// 0xfabbd0: controls for a heading error (radians) and a signed cruise speed.
void CalculateControls(GoToPoint& task, Vehicle& v, Controls& c, float headingError, float cruiseSpeed);
// 0xfac350: limits the change from the vehicle's current controls and writes them to the vehicle.
void HumaniseControls(Vehicle& v, Controls& c, bool humanise, bool slow, float dt, float cruiseSpeed,
                      uint32_t gameTimer);

}  // namespace tse::traffic
