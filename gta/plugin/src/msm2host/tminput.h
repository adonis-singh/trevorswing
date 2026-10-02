// The hero's input on the host, all port code: the pad as MSM2's input table holds it (msm2::input: move and
// camera sticks, triggers, the Input_Axis history), the HeroButtonCache (msm2::input::ButtonCache: slot update
// 0x10573b0, Pressed, Down, Consume, Block) and the HTM input update 0x113d250 (msm2::state::TmUpdateInput) with
// StickWorldDirection 0x144e060 (msm2::stick). Bindings, slots and settings come from a snapshot of an MSM2 recording
// (tools/buttons_tuning.py, data/gta/tuning/buttons.tbc).
//
// The input state 0x29df650 of a slot, measured on dev/port-abilities-buttons2 (docs/re/abilities/buttons.md): the
// slot's button ids (MSB-first bits of +0x08) are 1 Up, 2 Down, 3 Left, 4 Right (3 and 4 not pressed in the
// recording), 5 A, 6 B, 7 X, 8 Y, 9 LB, 10 RB, 11 LT, 12 RT (raw above 30), 13 LS, 14 RS; a slot with two ids is a
// chord, held while both are. Byte 1 = held, byte 0 = held and not held the frame before. Slots without a binding
// (+0x30 null) read 0.
//
// Not MSM2 here: the stick tracker 0xf31190 is identity (it left dir/mag/f7e0 unchanged in all 8,910 recorded
// calls); 0xf27cc0 on [cache+0x1a8] is not run; no scripted stick (component 0xb1f41a0) and no input lock
// (timer 0, limit 0.8 as recorded).
// MSM2 space; call inside GameMxcsr. No GTA natives: the standalone engine links this file too.
#pragma once
#include <cstdint>
#include <map>
#include <string>

#include "msm2/buttons.h"
#include "msm2/input.h"
#include "msm2/state.h"
#include "msm2/stick.h"

namespace msm2host {

// XINPUT_GAMEPAD.
struct RawPad {
    uint16_t buttons;
    uint8_t lt, rt;
    int16_t lx, ly, rx, ry;
};

// Hero state 0x113d250 reads that the input does not own.
class TmInputHost {
public:
    virtual ~TmInputHost() = default;
    virtual msm2::Mat3 camera() = 0;              // 0x144d370: camera rows 0..2
    virtual msm2::Vec3 up() = 0;                  // [cache+0xf8] +0x2f8
    virtual uint32_t macroFlags() = 0;            // HeroMacroState [cache+0xa8] +0x4c
    virtual bool macroF82() = 0;                  // HeroMacroState +0x82 != 0
    virtual void lockMask(uint32_t out[4]) = 0;   // 0x33cf900([cache+0x60], out, 4)
    virtual void addLock(uint32_t index, uint32_t set, float time) = 0;  // HeroAbilityLock vf10 0x33cf040
    virtual bool localF134Clear() = 0;            // HeroLocal [cache+0xa0] present and +0x134 == 0
    virtual bool cacheF1c0() = 0;                 // [cache+0x1c0] != 0
    virtual bool gate() = 0;                      // 0x1139300(tm, 0)
    virtual bool wingsuitInputTest() = 0;         // 0x1138ee0(tm, 0)
    virtual bool abilityBusy(uint32_t kind) = 0;  // 0x1048c50([cache+0x128], kind, 0x1e, 0x25)
    virtual int32_t moverMode() = 0;              // 0x10bac40([cache+0xf0])
    virtual bool inAirTrick() = 0;                // [tm+0x50] state is HeroStateAirTrick
};

class HostTmInput {
public:
    explicit HostTmInput(const std::string& snapshotPath);

    // Once per frame before the states: the pad into the axis history, then the slot update 0x10573b0.
    // now = the input clock f64 0xc10e6f8 (its own clock in MSM2, apart from the game time 0xc10e6e0), inputDt =
    // f64 0xc10e700. The snapshot's slots were last pressed at time 0, so the clock starts at startTime(), MSM2's
    // input clock when the snapshot was taken (past every press window).
    void frame(const RawPad& pad, double now, double inputDt);
    double startTime() const { return startTime_; }
    // 0x113d250 on the hero's TM after frame().
    void update(msm2::state::TransitionManager& tm, const msm2::state::FrameClock& clk, TmInputHost& host);

    // Input_Axis 0x348aad0 for the move and camera stick actions.
    float axis(uint32_t action, float window) const;
    // HeroButtonCache_Pressed 0x1056720, Input_ActionDown 0x1056910, Consume 0x1056b90, Block 0x1057040.
    bool pressed(uint32_t action, float window, bool evenConsumed = false, bool sinceDown = false) const;
    bool down(uint32_t action, bool downOnly) const;
    // 0x10569d0(cache, action, window, maxHold, 0, 0).
    bool tapped(uint32_t action, float window, float maxHold) const;
    void consume(uint32_t action, float window, uint32_t skipAction, bool shared);
    void block(uint32_t action, bool on);
    // 0x29df0e0 on the jump binding 0xd69724b0 (its button source; state words 0).
    bool jumpReleased(const float p[3]) const { return jump_.releasedIn(p); }
    // 0x29decf0 on the wall run tag 0x74465ea1 (vf201 0x112b700, query {0, 0.4, 0}).
    bool wallRunHeld(const float p[3]) const { return wallRun_.heldAbove(p); }
    // 0x29de7d0 on the action's binding: the sum of its sources' current values (stick axes: Input_Axis with window
    // 0; triggers: msm2::input::Trigger). Bindings with a button source throw.
    float value(uint32_t action) const;
    // Input_AnalogAbove 0x29df9b0: |0x29de7d0| > |threshold| (a null threshold reads .data 0x9f0c740 = 0). A button
    // source's value is positive while the button is down (AnalogAbove(binding, 0) equals the bound button's or
    // trigger's state on all 4,115 calls of dev wallrun-dev4/5/6 and wallcrawl-1, bindings RT and B); its size is not measured, so
    // bindings with a button source take threshold 0 only.
    bool analogAbove(uint32_t action, float threshold) const;
    // 0x348a6b0(device, kMoveX, kMoveY, &mag, angle): returns mag = min(|(x, y)|, 1), *angle = Atan2(x, y).
    float stickPolar(float* angle) const;
    // HeroCameraManager vf 0xb0 0x1059910(cm, 0): 0x348a6b0's magnitude of the camera stick.
    float cameraStick() const;
    // StickWorldDirection 0x144e060 for the hero.
    msm2::Vec3 stickWorld(const msm2::stick::Args& a, float* mag, float* ang, TmInputHost& host);

    const msm2::input::ButtonCache& cache() const { return cache_; }
    msm2::input::ButtonCache& cache() { return cache_; }
    double now() const { return now_; }
    // 0x3603cd0(.data 0xb6c9270, &id): the game setting from the snapshot; throws for one the snapshot lacks.
    uint8_t setting(uint32_t id) const;

private:
    double startTime_ = 0.0;
    msm2::input::ButtonCache cache_;
    bool g50cf8_ = false, radial_ = false;
    std::map<uint32_t, uint8_t> settings_;
    RawPad pad_{}, prevPad_{};
    bool started_ = false;
    double now_ = 0.0;
    msm2::input::Track moveX_, moveY_, camX_, camY_, jump_, wallRun_;
    friend struct TmEnv;
    friend struct CacheEnv;
    friend struct StickSource;
};

}  // namespace msm2host
