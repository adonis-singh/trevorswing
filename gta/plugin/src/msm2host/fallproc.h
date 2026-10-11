// HeroStateFall processor (port/state/fall_proc.cpp, fall_proc_enter.cpp) on the host: activation vf10 and OnEnter
// 0x12d1540 at each Fall entry, batches A 0x12df410 and B 0x12df970 every Fall frame, OnExit 0x12d1740 when Fall is
// left. The engine calls are answered over the hero graph, the tracker, the MoverStandard image and the driver's
// clocks; docs/log/anim-blend.md "HeroStateFall processor env" lists MSM2's answers on the test set. MSM2 space; call
// inside GameMxcsr.
#pragma once
#include <cstdint>
#include <functional>
#include <unordered_map>

#include "msm2/animgraph.h"
#include "msm2/state_fall_enter.h"
#include "msm2/state_fall_proc.h"
#include "predict.h"

namespace msm2host {

struct AirFrame;

// ClassInfo images (data/re/classinfo.tsv) of the host's hero states, as FallOnExit and TmUpdate test them.
enum : uint32_t {
    kStateFall = 0xb244ea0,
    kStateJump = 0xb245e90,
    kStateSwingJump = 0xb2544a0,
    kStateJumpOverLedge = 0xb2475b0,
    kStateJumpDismount = 0xb2462b0,
    kStateAirTrick2 = 0xb242f10,
    kStateMeleeAir = 0xb23ada0,
    kStateAirFire = 0xb2392e0,
    kStateAirDive = 0xb2427f0,
    kStateTraversalDodge = 0xb2547a0,
    kStateAirDodge = 0xb2429f0,
    kStateJumpDodge = 0xb2464b0,
    kStateDodgeToWall = 0xb244c70,
    kStateJumpDodgeLand = 0xb2465b0,
    kStateAirHitReact = 0xb242c00,
    kStateReactRecover = 0xb231c00,
    kStateWallFlop = 0xb24bc50,
    kStateOther = 1,  // the host's states outside the air driver (swing, zip, glide, ground), none Jump-derived
};

class HostFallProc {
public:
    // animVars: [[0x9e9ba70]+0x20]+0x88, 64 entries.
    HostFallProc(msm2::animgraph::Graph& graph, HostPredict& predict, const uint32_t* animVars)
        : graph_(graph), predict_(predict), animVars_(animVars) {}

    // The state machine's vf10 then OnEnter, on the processor image that persists across Fall entries.
    void enter(msm2::state::FallProc& p, const msm2::state::FallData& d, const AirFrame& f,
               const msm2::state::TransitionManager& tm);
    // HeroStateJump_OnEnter for the Jump states, on the processor image of the state's snapshot. vf37: the class's
    // DodgeStart (HeroStateJump 0x12de090 unless given).
    void jumpEnter(msm2::state::FallProc& p, const msm2::state::FallData& d, const AirFrame& f,
                   const msm2::state::TransitionManager& tm, const msm2::state::JumpClass& c,
                   std::function<void()> vf37 = {});
    // HeroStateJump_OnExit 0x12dc930 for the Jump states. vf38: the class's DodgeEnd (HeroStateJump 0x12de0f0 unless
    // given; the port's JumpOnExit applies 0x12de0f0's test for HeroStateDodgeToWall itself).
    void jumpExit(msm2::state::FallProc& p, uint32_t next, const msm2::state::FallData* nextData, const AirFrame& f,
                  const msm2::state::TransitionManager& tm, std::function<void()> vf38 = {});
    // One Fall frame after the driver's Motion: batch A (dt = frame dt x +0x18), then batch B.
    void update(msm2::state::FallProc& p, const AirFrame& f, const msm2::state::TransitionManager& tm);
    // A Jump state's air lean: batch A 0x12df410's vf31 0x12dd330 (every Jump-derived processor's but
    // HeroStateMeleeAir's; their vf44 is 0x12de770, false), dt = frame dt x +0x18.
    void jumpLean(msm2::state::FallProc& p, const AirFrame& f, const msm2::state::TransitionManager& tm);
    // next: a ClassInfo above; nextData: the next Fall's transition data (read only when next is Fall).
    void exit(msm2::state::FallProc& p, uint32_t next, const msm2::state::FallData* nextData, const AirFrame& f,
              const msm2::state::TransitionManager& tm);

private:
    class Env;
    msm2::animgraph::Graph& graph_;
    HostPredict& predict_;
    const uint32_t* animVars_;
    // 0xb245df8 lean velocity, 0xb245dfc / 0xb245dfd 0 in the recordings, 0x993a5ec 0.01; no sound ids (the host has
    // no sound component).
    msm2::state::FallGlobals g_{0.0f, 0, 0, 0.01f, {}};
    // 0x28ce180 probes by handle until 0x28cc150 releases them; Graph::Find does not see probes.
    std::unordered_map<uint32_t, const msm2::animgraph::Instance*> probes_;
};

}  // namespace msm2host
