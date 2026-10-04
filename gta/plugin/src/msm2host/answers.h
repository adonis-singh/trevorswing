// The answers the host gives the ported code, logged per script frame for tests/host/answer_diff.cpp, which compares
// each with the inputs of the same call in an MSM2 recording of the same pad. tse_game --answers and the plugin's
// `log NAME` (NAME_answers.bin, frames are GTA frame counts) open the log; without it put() does nothing.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "msm2/camera.h"
#include "msm2/launch_tm.h"
#include "msm2/state.h"
#include "msm2/tracker_update.h"

namespace msm2host::answers {

enum class Kind : uint32_t {
    TrackerUpdate = 1, InitAnim = 2, LaunchStart = 3, HunterInput = 4, ZipEnter = 5, ZipExit = 6, JumpEnter = 7,
    PerchGather = 8, CameraCollision = 9, JumpRate = 10, JumpExit = 11
};

// Actual host PRE inputs to Jump vf30 0x12dd030 and vf27 0x12e9f30.
// Completion is the last graph evaluation; Hero50 records the current exit adapter's answers, not native proof.
struct JumpProbe {
    double now, enteredTime;
    float dt, moverLandProbe;
    uint32_t clipPresent, classId, handle, clipFlags;
    float phase, duration, rate, weight;
    uint64_t endedLayers, settledLayers;
    uint32_t hero50Present, hero50A0, hero50A8, reserved;
    uint8_t driver[0x3c0], processor[0x498];
};
static_assert(offsetof(JumpProbe, driver) == 0x58 && offsetof(JumpProbe, processor) == 0x418 &&
              sizeof(JumpProbe) == 0x8b0);

// CameraCollision_Query 0x334a440: actual host query arguments and returned distances/samples.
struct CameraCollision {
    msm2::Vec3 from, direction;
    float margin, minDistance, targetRadius, limitRadius, targetDistance, limitDistance;
    uint32_t enabled, platform;
    msm2::Vec3 platformOffset;
    msm2::camera::CollisionLine line;
};
static_assert(sizeof(CameraCollision) == 0x254 && offsetof(CameraCollision, line) == 0x44);

constexpr uint32_t kSwingConfigSize = 0x10a0;  // HeroSwingConfig, tracker_update.spec swcfg0/1
constexpr uint32_t kSetupSize = 0x3c0;         // SwingSetupConfig as dumped (psec8)
constexpr uint32_t kMoverSize = 0x720;         // MoverStandard as dumped (tracker_update.spec mover)

// 0xf2f120's inputs (msm2::tracker::UpdateIn by value), the tracker it runs on and the mover they come from.
struct TrackerUpdate {
    float dt;
    uint8_t config[kSwingConfigSize];
    uint8_t low[kSetupSize], high[kSetupSize], fixed[kSetupSize];
    uint8_t dataOverride, hasTrackerSetup, mover716, tmFixedSetup, tmNoSpeedMomentum, tm802b5, tmAe0;
    msm2::Vec3 moverVel, moverVelNoPlatform, tm7a8, tm760, tm740;
    float moverHeight, tm7d4;
    uint8_t trk[msm2::tracker::kTrackerSize];
    uint8_t mover[kMoverSize];
};
TrackerUpdate trackerUpdate(const msm2::tracker::UpdateIn& in, const uint8_t* trk, const uint8_t* mover);

// SwingProc_InitAnim 0x132b040's hero answers (InitAnimHero).
struct InitAnim {
    uint32_t trackerState;
    uint8_t tracker700, chase, indoors;
    float inputAxis;
};

// The swing point hunter after its frame (SelectBest, UpdateInputState 0xf41830, ...): bytes +0xf960..+0x10278 as
// attach.spec's sph_input post dump (input state, flags and the selected attach point).
constexpr uint32_t kHunterInputOffset = 0xf960;
constexpr uint32_t kHunterInputSize = 0x918;

// TM_TransitionPointLaunch 0x111cb10's inputs (launch.spec tm_pointlaunch: rdx, r8, tm, trk, frame, inp).
struct LaunchStart {
    uint32_t flags, arg3;
    msm2::launch::TmFields tm;  // TM +0x6e0..+0xa30
    float trackerSpeed;         // tracker +0x328
    uint32_t frame;             // 0xc10e708
    uint8_t input[0x320];       // input +0xba80
};

// HeroPerchTargeting gather 0x10bfbd0's view and targeting tail, and the target it leaves (launch.spec gt_gather:
// pre cfg [rcx+0xf28] 0x200, pre ttail rcx+0xf28 0x98, post tgt rcx+0x68 0x130).
struct PerchGather {
    uint8_t view[0x200];
    uint8_t tail[0x98];
    msm2::launch::PerchRecord target;
};

// HeroStateWebZip processor OnEnter 0x1390520's inputs (zip.spec zip_p_enter: td, xform; the mover velocity it
// stores as proc +0x15c vin).
struct ZipEnter {
    uint8_t td[0xac];
    msm2::Mat4 hero;
    msm2::Vec3 moverVel;
};

// The web zip's swing jump request, TM_TransitionSwingJump 0x111a4b0(tm, vel, data, 0x12, flags) from the zip and
// sling CheckTransitions (zip.spec TM_TransitionSwingJump: vel, data, stk +0x28).
struct ZipExit {
    msm2::Vec3 vel;
    msm2::state::SwingJumpData data;
    uint32_t flags;
};

// HeroStateJumpLocal OnEnter 0x12e82d0's request (FallData) and the hero transform (state-machine.spec
// HeroStateJumpLocal_OnEnter: data, xform).
struct JumpEnter {
    uint8_t data[0xb0];
    msm2::Mat4 hero;
};

void open(const std::string& path);
void close();
bool enabled();
void frame(uint32_t scriptFrame);
void put(Kind kind, const void* data, uint32_t size);

struct Record {
    Kind kind;
    uint32_t frame;
    std::vector<uint8_t> data;
};
std::vector<Record> read(const std::string& path);

}  // namespace msm2host::answers
