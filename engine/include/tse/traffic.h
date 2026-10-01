// GTA's ambient driving AI, ported from GTA5_Enhanced. Task chain and field offsets: docs/re-gta/traffic.md.
#pragma once
#include <cstddef>
#include <cstdint>

#include "tse/route_search.h"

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

// Translated GTA functions (engine/src/traffic/lifted.cpp) on GTA-layout objects, addresses as uint64_t.
// GTA .data they read, named by RVA: CPathFind (regions +0x1640, recent junctions +0x4be8, empty link +0x4f64),
// junctions (0x80 x 0x890), road records ([0x43dfe90], count u16 0x43dfe98), 0x43e10b0 (u8, lane width 4.0 for
// every link), 0x2a7dd30, 0x481dc00 (constants), game timer 0x2e97268 / frame 0x2e9726c, TLS index 0x2e97518,
// allocator key 0x47b4138, static vec 0.2 0x47b4180 (guard 0x47b4190), vehicle timeslice table 0x44c14e0,
// network flag 0x29cb211, prefetch stride 0x2e1db70, replay state 0x3e31acc / 0x4a18178 / 0x4a18220, script road
// speed zones 0x44357c0 (count 0x4437340), task defaults 0x44c1fc0 / 0x47a0694, ped personality table pointer
// 0x471d3d8 (0xb8 per personality, set by the program), task pool pointer 0x47ac748, entity position table
// [0x435f760] and vehicle pool holder [0x435f240] (set by the program), multithreading flag 0x44c159c, constant
// 0x29250c4, follow-route look-ahead tunable 0x42f3954, 0x42e40a0, count 0x43de12c, statics of 0xf881d0 (world
// bounds, 0x4449d10..0x4449d7f) and 0x1627630 (0x47b4194), weather 0x47125b4 / 0x4712880.
constexpr size_t kPathFindImageSize = 0xa9e0;  // CPathFind, the path search buckets 0x442c9c0, static 0x44317e0
extern uint8_t gd4426e10[kPathFindImageSize], gd43e18e0[0x80 * 0x890], gd43dfe90[0x10], gd43e10b0[0x10],
    gd2a7dd30[0x10], gd481dc00[0x400], gd2e97260[0x300], gd47b4130[0x80], gd44c14e0[0xc0], gd29cb210[0x10], gd2e1db70[0x10],
    gd3e31ac0[0x10], gd4a18170[0xc0], gd44357c0[0x1ba0], gd44c1fc0[0x10], gd47a0690[0x10], gd471d3d0[0x10],
    gd47ac740[0x10], gd435f760[0x10], gd512292c[0x10], gd29250c0[0x10], gd42f3950[0x10],
    gd42e40a0[0x10], gd43de120[0x10], gd435f240[0x10], gd4449d10[0x70], gd47125b0[0x2e0], gd4437470[0x10],
    gd47169e0[0x20], gd472daa0[0x10], gd28d2d60[0x10], gd434a950[0x10], gd43ddb00[0x10], gd43ddf10[0x10];
// The image ranges above by RVA (gd<rva> holds GTA's bytes at <rva>), e.g. to load them from a game's memory.
struct ImageGlobal {
    uint32_t rva;
    uint8_t* data;
    size_t size;
};
extern const ImageGlobal kImageGlobals[];
extern const size_t kImageGlobalCount;
// The path graph and the route search's world (RouteWorld.timeMs is taken from the game timer before every run).
extern const paths::PathFind* gPathFind;
extern paths::RouteWorld gRouteWorld;

// Navmesh path server line test of the three-point-turn check 0xf8a7c0, on the probe at CTaskVehicleCruiseNew
// +0x58c {u8 active, u32 handle}, with GTA's arguments: start 0x16195e0(probe, from, to, radius, p5..p10) -> started,
// poll 0x1619530(probe, int* status, u8* out, u8* out, p5, p6) -> done, cancel 0x1618860(probe). Set by the program.
using ProbeStartFn = uint64_t (*)(uint64_t, uint64_t, uint64_t, float, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t,
                                  uint64_t);
using ProbePollFn = uint64_t (*)(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);
using ProbeCancelFn = void (*)(uint64_t);
extern ProbeStartFn gProbeStart;
extern ProbePollFn gProbePoll;
extern ProbeCancelFn gProbeCancel;
// 0x11320b0(pos, b): the navmesh around pos is loaded. Set by the program.
using NavmeshLoadedFn = uint64_t (*)(uint64_t pos, uint64_t b);
extern NavmeshLoadedFn gNavmeshLoaded;

// Task pool 0x1392b0 (size, 16-byte aligned), the aligned heap allocation 0x15a7c0 (route search object) and the
// deleting destructor (vf 0x30) of a subtask replaced by SetSubTask 0xcd45e0. Set by the program.
using AllocFn = uint64_t (*)(uint64_t size);
using DeleteTaskFn = void (*)(uint64_t task);
extern AllocFn gAlloc, gAllocAligned;
extern DeleteTaskFn gDeleteTask;

// Thread-local block of the fake TEB (gs:[0x58][tls index]); +0x634 is the thread's static-init epoch, which must
// not be below the guards of the statics the program provides.
extern uint8_t gTlsBlock[0x1000];

// Camera frame 0xd6ba20(frame, 0) and the viewport sphere test 0x160e10(pos, radius) of the route search wander.
// Set by the program.
using CameraFrameFn = void (*)(uint64_t frame, uint64_t mode);
using SphereVisibleFn = uint64_t (*)(uint64_t pos, float radius);
extern CameraFrameFn gCameraFrame;
extern SphereVisibleFn gSphereVisible;

// Sets the globals above for a world without junctions or road records.
void InitGlobals(const paths::PathFind& pf);

// 0x1621d30: builds the follow-route helper (CTaskVehicleCruiseNew +0x120, 0x460 bytes) from a node list (route
// search +0xe8) for the vehicle, copies it into the vehicle intelligence (+0x2c0..) and updates its junctions.
// laneChange: CTaskVehicleCruiseNew +0x598 (flagged when the helper had bit 0 of +0x2c set) or 0.
void FollowRouteBuild(uint64_t helper, uint64_t vehicle, uint64_t nodeList, bool p4, uint64_t laneChange, bool p6);

// CTaskVehicleCruiseNew (vtable 0x2648950) UpdateFSM 0xf87540 (vf 0xa0; event 0 OnEnter, 1 OnUpdate). State 0
// (find route): OnEnter 0xf87830 starts the route search into the node list at +0x108 (allocated on first use),
// OnUpdate 0xf87c30 runs it and builds the follow route. State 2 (follow route): OnEnter 0xf87fb0 sets the target
// speed 0xf8b570 into +0x5b8 and creates the goto-with-avoidance subtask (0x1cc, vtable 0x264ae10) through gAlloc;
// OnUpdate 0xf881d0 does follow-route progress, lane change, target speed and obstruction checks. The convertible
// roof (0xeb7e40 / 0xeb7f10), a driver running task 0x35 and states 3-10 are not translated (fatal).
uint32_t CruiseUpdateFSM(uint64_t task, uint32_t state, uint32_t event);

// Fake TEB the AI tree translations use for gs operands (+0x58 TLS array).
extern uint8_t gTeb[0x60];

// 0xdd2140: per-frame vehicle AI update (vehicle, rdx of the ProcessControl call: low byte 1 for a full update,
// dt), translated along the traced paths (engine/tools/traffic/lift_ai.sh). Full updates run the intelligence
// (vf 0x38 0xf68200, cars; 0xf75b50 types 8/9): scanners and the task tree, whose deferred work goes to the four
// AI queues.
void VehicleAIStep(uint64_t vehicle, uint64_t rdx, float dt);
// 0xf7a350: drains the AI queues serially, once per frame after every vehicle's step (world control pass).
void DeferredDrain();

}  // namespace tse::traffic
