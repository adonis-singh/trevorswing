// The hero's dodge on the host: HeroDodgeManager ([cache+0x168], msm2/dodge_manager.h) with the hero's HeroDodgeConfig,
// and the TM transitions into the dodge states: TM +0xe0 TransitionJump 0x1105420 (the dodge button in the air, its
// traversal dodge vf33 0x1106930 first) and TM +0x158 0x1108580 (the jump press on a wall). The requests start
// HeroStateTraversalDodge, HeroStateAirDodge or HeroStateJumpDodge in the AirDriver (air.h). MSM2 space; call inside
// GameMxcsr. No GTA natives: the standalone engine links this file too.
//
// The manager's attack records are GTA's attacks (HostThreats, threat_host.h): Start's decision 0x1088a70 runs each
// record's dodge reaction 0x1088650, its counter immunity 0x108a410 and time scale 0x108a940 are HostThreats'. Not on
// the host, named: counter targets (the counter-dodge volume target finds none, so every dodge starts without a target;
// its direction notification 0x103a810 finds no enemy and returns), its
// HeroWAMUser flags 0xfbb030 / 0xfb8ca0 (combat AI), the event bus 0x2a3eea0 (no listener), the hit FX stop
// [cache+0x340] 0x3294980, the combat selector's takedown cooldown (selector mode 0x1069280 answers 0, as recorded),
// the targeting's counter-dodge volume target 0xfae210 (no enemies) and the tracker's lock target (0xf310a0, never
// set on the host), so TransitionJump never hands over to the spline dodge; TM vf244 0x11319b0 (combat choreography)
// declines. The update 0x108dde0: its air dodge cooldown block here (DodgeManagerCooldown), its attack blocks in
// HostThreats::frame.
#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>

#include "msm2/dodge_config.h"
#include "msm2/dodge_manager.h"
#include "msm2/state.h"
#include "msm2/state_dodge.h"
#include "msm2/state_roll.h"
#include "msm2/state_transition_jump.h"
#include "msm2/tracker.h"
#include "msm2/zip_manager.h"

namespace msm2host {

using msm2::Vec3;
class HostTmInput;
class HostThreats;
struct AirTuning;

// A dodge state request of the TM transitions: HeroStateTraversalDodge (DodgeRequest, 0xc4 bytes), HeroStateAirDodge
// or HeroStateJumpDodge (JumpDodgeRequest, 0xa5 bytes); the bytes past the request's size are zero.
class HostTmInput;
// 0x1151b60's press for the dodge button's wall probes (block +0x14b60): HeroButtonCache_Pressed 0x1056720(0x5f911068,
// 1.0, 0, 1) or the queued input 0x11382a0.
bool dodgeButtonWallPress(HostTmInput& in);

struct DodgeStateRequest {
    enum class Kind : uint8_t { Traversal, Air, Jump } kind;
    alignas(16) uint8_t bytes[0xc4];
    uint8_t type() const { return bytes[0x91]; }
};

class HostDodge {
public:
    HostDodge(const msm2::state::DodgeConfig& config, const AirTuning& air);
    ~HostDodge();
    // HeroDodgeManager initialize 0x10839d0's fields (the traversal's mode entry).
    void reset();
    const msm2::state::DodgeConfig& config() const { return config_; }
    msm2::state::DodgeManager& manager() { return m_; }
    uint32_t active() const;  // +0x1d30
    // 0x1087740(mgr, target) +0x88 bit 3: the target's counter record.
    bool counterRecord(uint32_t target) const;
    // The attack records' owner (HostThreats) and the hero's 0x3256ed0(actor, 0xa1d4a502, 0) (the current clip's
    // recovery event time, -1 without one): Start's counter recovery.
    // `graphTime`: the hero graph's layer 0 time 0x28cc750 (the update's recovery block).
    void attachThreats(HostThreats& threats, std::function<float()> recoveryTime, std::function<float()> graphTime);
    // 0x108dde0's persist window block: the decision 0x1088a70(mgr, 0, 0).
    void decide();
    // 0x108dde0's counter recovery block: the recovery time scale once the dodge clip reaches +0x1cfc.
    void recovery();
    // HeroDodgeManager_Start 0x1088d40(mgr, type, 0, &dir, 1).
    void start(double now, uint32_t type, const Vec3& dir);
    // HeroStateJump vf37 0x12de090 with its dodge type.
    void jumpStart(double now, uint32_t type, const Vec3& dir);
    void chain();               // 0x108ac10
    void cont(double now);      // HeroDodgeManager_Continue 0x1089220
    // The manager update's cooldown block (batch 0x1083f40 before the hero states; MSM2's order of the component
    // batches against the states is not recorded).
    void update(float dt, const msm2::state::DodgeCooldownState& s);
    Vec3 hint() const;                 // 0x1087220
    void setHint(const Vec3& n);       // 0x108a800: +0x1d3c (HeroStateDodgeToWall's wall normal)
    void clearHint();                  // 0x1085cb0
    void clearCooldown();              // 0x108a5a0: +0x1cf4 = 0
    void hitReset();                   // 0x108a5f0 (HeroStateHitReact's OnEnter)
    Vec3 direction(const Vec3& d);     // 0x1085810

    // What the TM transitions read of the hero this frame.
    struct Frame {
        msm2::state::TransitionManager* tm;
        HostTmInput* input;
        const uint8_t* mover;            // MoverStandard image ([cache+0xf8])
        msm2::tracker::Tracker* tracker;
        const msm2::zip::WebZipManager* zip;
        float heroGravity;               // 0xf2fcf0
        float swingCfgEc8;               // HeroSwingConfig +0xec8
        float stickMin;                  // .data 0x99c181c
        uint32_t frame;                  // 0xc10e708
        bool jumpBase;                   // the current state IsA HeroStateJumpBase 0xb245fb0
        bool dodgeToWall;                // the current state IsA HeroStateDodgeToWall 0xb244c70
    };
    // TM +0xe0 TransitionJump(window, dir, kind, flags, data, null, minTime, type).
    std::optional<DodgeStateRequest> transitionJump(const Frame& f, float window, const Vec3* dir, uint8_t kind,
                                                    uint32_t flags, const msm2::state::SwingJumpData* data,
                                                    float minTime, int32_t type);
    // TM +0xc8 0x11048d0 TransitionRoll(window, dir, flags): in the air its TransitionJump (dodge); on the ground TM
    // vf27 0x1105280, the dodge button's wall (wall: the HeroStateDodgeToWall request went to RollHost), else the
    // HeroStateRoll request (roll). The combat slots (parry vf24, vf244, vf34) decline as MSM2's do without combat.
    struct RollHost {
        virtual bool dodgeWallButton(uint8_t flags) = 0;  // TM vf27 +0xd8 0x1105280(flags)
    };
    struct RollResult {
        std::optional<DodgeStateRequest> dodge;
        bool wall = false;
        std::optional<msm2::state::RollRequest> roll;
    };
    RollResult roll(const Frame& f, float window, const Vec3* dir, uint32_t flags, RollHost& host);
    // TM +0x158 0x1108580(&normal, type, window, force): HeroStateJumpDodge away from a wall (DodgeToWall 0x21, the
    // wall grasp 0x23).
    std::optional<DodgeStateRequest> jumpOffWall(const Frame& f, const Vec3& normal, uint32_t type, float window,
                                                 bool force);

    msm2::state::DodgeStartEnv& env();
    // The transition data type id (global) of a dodge state's request: the recorded request's +0x00 (AirTuning).
    uint32_t typeId(DodgeStateRequest::Kind k) const;

private:
    struct Env;
    const msm2::state::DodgeConfig& config_;
    const AirTuning& air_;
    msm2::state::DodgeManager m_{};
    std::unique_ptr<Env> env_;
    HostThreats* threats_ = nullptr;
    std::function<float()> recoveryTime_, graphTime_;
};

}  // namespace msm2host
