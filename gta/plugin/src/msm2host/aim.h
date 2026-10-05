// The hero's AimAngleGeneratorLocal ([cache+0x118], all port code in port/anim/aim.cpp) on the host: the frame step
// and the update 0xf68eb0(aim, 0) its component batches run each frame, and the update the states call again, over
// the hero matrix, the host camera and the left stick.
// The states send yaw() / pitch() to the hero graph as head-look variables (crawl Idle 0x3cb31d7d / 0x3ecc7218).
// Source 0x40 is the aim manager's (aimmanager.h): in aim mode (+0x68 1 or 2) the camera view collision's aim point;
// 0x10481a0 finds no aim target (its targeting [cache+0x138] 0x10ddba0 and the lock slots have no MSM2 target in Los
// Santos), so 0x1048750's record 0. The stick source's gates read the aim type and HeroMacroState +0x4c & 0x100000.
// Not MSM2 here (STAND-IN in aim.cpp): the look-at, [cache+0x2b8], combat, 0x80, 2 and 4 sources decline; in
// traversal states MSM2 took only the stick and the camera (dev/aim-crawl2, 1329 updates).
// MSM2 space; call inside GameMxcsr. No GTA natives: the standalone engine links this file too.
#pragma once
#include <cstdint>
#include <functional>

#include "msm2/anim_aim.h"

namespace msm2host {

class HostAimManager;
class HostTmInput;
class SwingAnim;
class TmInputHost;

// What one update reads.
struct AimIn {
    float dt;                 // State_Dt and the frame time .data 0xc10e6e8 (the same step on the host)
    msm2::Mat4 hero;          // hero world matrix
    msm2::Mat4 camera;        // [cache+0x108] vf+0x80
    HostTmInput* input;       // StickWorldDirection's stick
    TmInputHost* inputHost;
};

class HostAim {
public:
    // manager: the hero's HeroAimManagerLocal [cache+0x128]; macro: HeroMacroState +0x4c.
    HostAim(const SwingAnim& anim, const HostAimManager& manager, std::function<uint32_t()> macro);
    // The batch 0xf67600: `crawl` = macro bit 0x4000, `up` the mover's reference up.
    void frame(bool crawl, const msm2::Vec3& up) { msm2::anim::AimFrame(g_, crawl, up); }
    void update(const AimIn& in);
    // +0x1b4 bit 5: the camera source looks along the hero's forward.
    void flag(bool on) { g_.flags = on ? g_.flags | 0x20 : g_.flags & ~0x20; }
    float yaw() const { return g_.yaw; }      // vf11 +0x17c
    float pitch() const { return g_.pitch; }  // vf10 +0x180

private:
    const SwingAnim& anim_;
    const HostAimManager& manager_;
    std::function<uint32_t()> macro_;
    msm2::anim::AimGenerator g_;
};

}  // namespace msm2host
