#include "anim.h"

#include <cstdio>
#include <stdexcept>

namespace msm2host {

namespace {

constexpr const char* kClassDict = "trevorswing@class";
constexpr const char* kDicts[] = {kClassDict, "trevorswing@land"};
constexpr float kBlend = 0.25f;   // one-shots
constexpr float kRegrid = 0.1f;   // crossfade when the graph's variables move into another grid triangle

// The moves whose ported states request their classes on the hero graph's layer 0: the swing, the Jump and Fall
// states of the air driver (HostFallProc), the point launch (HostLaunch), the wall run (HostWallRun) and
// the wall crawl (HostWallCrawl), the sprint mount (HostSprintMount), the pivot before a ledge drop
// (HostPivotDismount), the perch (HostBeam), the ledge grab (HostScaledLedge, HostLedgeVault), the web zip (HostZip),
// the ledge crest (HostLedgeCrest), the slingshot (HostSlingshot) and the vault dismount (HostVaultDismount).
bool onGraph(Move m) {
    return m == Move::Swing || m == Move::Jump || m == Move::Fall || m == Move::SwingRelease ||
           m == Move::SwingJump || m == Move::Zip || m == Move::LedgeCrest || m == Move::LaunchAir ||
           m == Move::LaunchPull || m == Move::WallRun || m == Move::WallCrawl || m == Move::SprintMount ||
           m == Move::PivotDismount || m == Move::Perch || m == Move::ScaledLedge || m == Move::LedgeVault ||
           m == Move::Slingshot || m == Move::VaultDismount || m == Move::Ground;
}

}  // namespace

bool AnimDriver::load() {
    bool all = true;
    for (const char* d : kDicts) all &= sink_.load(d);
    return all;
}

// AF_SECONDARY: on the secondary task slot (full body), so GTA's own in-air fall task, which replaces primary
// tasks once the ped falls, does not end the clip.
void AnimDriver::play(const char* dict, const char* clip, float blend, int flags) {
    sink_.play(dict, clip, blend, kBlend, flags | kAnimSecondary);
    dict_ = dict;
    clip_ = clip;
    ++plays_;
}

void AnimDriver::playBlend(const ClipPlay& c, float blend) {
    for (int i = 0; i < 3; i++) blendClips_[i] = c.clips[i];
    sink_.playBlend(kClassDict, blendClips_, c.weights, c.phase, blend, kBlend, kAnimHoldLast | kAnimSecondary);
    dict_ = kClassDict;
    clip_ = blendClips_[0].c_str();
    ++plays_;
}

void AnimDriver::update(const AnimState& a, const GraphSwingAnim& swing) {
    if (onGraph(a.move)) {
        const ClipPlay top = swing.current();
        bool sameClips = clip_ == blendClips_[0].c_str() && top.clips[0] == blendClips_[0] &&
                         top.clips[1] == blendClips_[1] && top.clips[2] == blendClips_[2];
        if (top.handle != handle_ || top.fallMode != fallMode_) playBlend(top, top.blendIn);
        else if (!sameClips) playBlend(top, kRegrid);
        handle_ = top.handle;
        fallMode_ = top.fallMode;
        sink_.setWeights(top.weights);
        for (int i = 0; i < 3; i++) blendWeights_[i] = top.weights[i];
        sink_.setRate(0.0f);
        sink_.setTime(top.phase);
        return;
    }
    handle_ = 0;
}

void AnimDriver::land() {
    play("trevorswing@land", "land_tocrouch", 0.0f, 0);
    handle_ = 0;
}

void AnimDriver::stop() {
    if (clip_) sink_.stop(kBlend);
    dict_ = clip_ = nullptr;
    handle_ = 0;
}

std::string AnimDriver::status() const {
    char buf[128];
    snprintf(buf, sizeof buf, "anim=%s:%s anim_plays=%d", dict_ ? dict_ : "-", clip_ ? clip_ : "-", plays_);
    return buf;
}

}  // namespace msm2host
