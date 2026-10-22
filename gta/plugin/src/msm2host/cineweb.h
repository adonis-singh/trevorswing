// MSM2's cine webs (docs/re/melee-weblines.md "The cine web"): the strands of the finishers whose hero clip spawns `prop_web_1.actor` / `prop_web_2.actor`
// with an AnimSpawnActorEvent (Kill_v23: four, drivers Kill_v23_01 .. 04; Kill_Air_To_Ground_v1: two, the hero's own driver). In MSM2 the hero's
// AnimSpawnActorManager (ClassInfo 0xad69160, handler 0x3bbff0) spawns the prop at the hero's transform and attaches it to him (0x3bb8c0, 0x3bc820),
// plays the event's driver of the prop's animset on it at the hero clip's own phase (MatchParentTiming, the event's default; 0x3bd960) and destroys it when
// that driver ends or the hero's state changes (both behaviours default to AnimSpawnActorDespawnTypeDestroy, 0x20b530 / 0x20b570). The prop's
// SyncedAnimPropAlign (msm2/prop_align.h) moves its joints from where the hero clip has the guest (the guest participant's sync locator) to where the guest
// is, by a weight that runs from 0 at AutoWeightJointStart (the hero's hand) to 1 at AutoWeightJointEnd.
//
// Hosted: the spawns, the prop's model, animset and align data and the clips are read from the install at run time; the clip is sampled through the pose VM
// at the hero clip's phase; the align is the ported one; the strand's meshes are skinned on the joints by the host's web drawer.
// OURS, each named with what would settle it:
//  - THE DRAWING. The host skins the prop model's own strand meshes on the joints, as MSM2 does (prop_web_tip_cine.model: a core tube 2.8 mm in radius and
//    six ribbons wound round it out to 12.4 mm, both of the web line's material), and draws them as it draws the web lines: unlit white at alpha 0.66,
//    one-sided. MSM2 shades them with the material's noise textures and the hero's web colour (ApplyHeroWebColor), which thin the ribbons to wisps. The
//    model's end cones (its other material: a textured cone at the guest's end and one at the hand) are not drawn.
//  - THE DRIVER. A driver is a class of the prop's animset; the host plays the class's one clip (found by its lookup key in the class's node data) and does
//    not run the class's graph. A class with no or several clips is not hosted (counted in skipped()).
//  - THE PROP'S PLACE. The prop is at the hero's actor matrix every frame (the event names no LocatorOrJoint; MSM2 attaches it through the hero's
//    attachment component, 0x36e6bb0, whose math is not read). An event with a LocatorOrJoint, without MatchParentTiming or with UseJointLocatorRotation
//    off the root is hosted the same way: Kill_Air_To_Ground_v1's two set UseJointLocatorRotation with no locator, which is the root again.
//  - THE END. The strand goes when the hero's move ends (MSM2: the state change, at once) or two frames after its hero clip stopped being the playing
//    one (0x3bd960's count at entry +0x70); MSM2 also ends it when the prop's own driver ends, which with the hero's phase is the same moment.
//  - PROP WEBS (Kill_v6, Kill_v14's kick_flip_webpull). Their hero clip has AnimPropActionEvents (kAttachLocator, PropName Prop_WebLine1 / 2) instead of
//    AnimSpawnActorEvents: MSM2 attaches a prop of the hero's PropConfig and plays a clip `<move>_web1 / _web2 / _webl / _webr` on it (which prop and how was not read:
//    docs/re/melee-weblines.md 10.3). The clips pose the same strand model as the cine webs'; the host spawns a cine web at the event with that clip, so each event takes the sibling
//    clip that starts to show its strand nearest the event's time (the clip's strand is folded into the hand before; Kill_v6: Prop_WebLine1 0.153 s takes `_webr` shown from 0.30 s,
//    Prop_WebLine2 0.800 s takes `_webl` from 0.83 s). The clip is played at the hero clip's TIME, not its phase: `_webl` is 4.633 s for a 3.967 s hero clip, and only the
//    time puts its near end on the hero's hand to 1 mm (data/scratch/claude-pedreact/handfit.py, docs/log/claude-pedreact.md). The align is the cine web's (prop_web_1.actor's).
//    The strand goes with the move, as the cine web does.
//  - No blend out for the guests MSM2 has in the set 0x9f57530 (SyncedAnimPropAlign vf11 0x36a5560): GTA's peds are none of them.
// MSM2 space; call inside GameMxcsr.
#pragma once
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include "msm2/assets.h"
#include "msm2/math.h"

namespace msm2host {

using msm2::Mat4;
using msm2::Vec3;

// One AnimSpawnActorEvent of a hero clip whose actor is a cine web.
struct CineWebSpawn {
    float time = 0.0f;    // seconds on the hero clip's clock: time / 65535 * the clip's duration
    std::string actor;    // the prop actor's asset path
    uint32_t driver = 0;  // the DriverName's hash (a class of the prop's animset); 0: the hero's own driver
    bool hosted = true;   // false: the event names a LocatorOrJoint or clears MatchParentTiming (no hero finisher's does)
    // OURS (prop webs, below): the strand's clip asset when the spawn is an AnimPropActionEvent's, played at the hero clip's own time (not its phase).
    uint64_t clipAsset = 0;
};

// One AnimPropActionEvent of a hero clip that attaches a web line prop (ActionType kAttachLocator, PropName Prop_WebLine1 / 2: Kill_v6, Kill_v14's kick_flip_webpull).
struct PropWebEvent {
    float time = 0.0f;  // seconds on the hero clip's clock
    std::string name;
};
std::vector<PropWebEvent> PropWebEventsOf(std::span<const uint8_t> clipAsset);

// The cine web spawns of one hero clip asset (as Archives::Extract returns it), by time.
std::vector<CineWebSpawn> CineWebSpawnsOf(std::span<const uint8_t> clipAsset);

// The clip a driver class of an animset plays, as its lookup key (AnimsetClassClip) and the key's clip asset (AnimsetClipAsset; 0 when the animset has
// neither): the class's node data (section 0x73CEE17F at the offset the class lookup 0xA40B51D2 gives, its size in the built record 0x66CA6C6F: 80 bytes,
// u32 +0 the name's hash, +0xc the size) holds a clip node's lookup key (a key of 0xB79CF1D7: 24-byte {u32 key, u32 kind, i32, u64 asset id, u32}, kind 1 a
// class). 0 unless the class has exactly one clip key.
uint32_t AnimsetClassClip(std::span<const uint8_t> animset, uint32_t cls);
uint64_t AnimsetClipAsset(std::span<const uint8_t> animset, uint32_t key);

// What a prop's SyncedAnimPropAlign reads of the synced move for the guest it is filtered to (1 or 2): the participant's sync locator
// (0x36a0c00(sync, guest, 0)), the guest's object matrix, and 0x36a0db0(sync, the prop's owner, 4).
struct CineWebGuest {
    Mat4 target, guest;
    bool fromGuest = false;
};
// False when the move has no such participant (MSM2: the component reads no guest and leaves the pose as the clip has it).
using CineWebGuestFn = std::function<bool(int participant, CineWebGuest*)>;

// A strand as it is drawn: the prop's model with the strand's meshes (the model's cone meshes are left out), the model matrices of its joints after the
// align and the prop's frame (the hero's actor matrix): the drawer skins the meshes on them (WebMesh::buildStrand). points: the strand's joints from the
// hand to the guest (MSM2 world), for the log and the tests; radius: the farthest vertex of the strand's meshes from its axis.
struct CineWebStrand {
    const msm2::assets::Model* model = nullptr;
    const std::vector<size_t>* meshes = nullptr;
    Mat4 frame{};
    std::vector<Mat4> joints;
    std::vector<Vec3> points;
    float radius = 0.0f;
    uint32_t driver = 0;  // for the log
};

class HostCineWebs {
public:
    explicit HostCineWebs(const msm2::assets::Archives& archives);
    ~HostCineWebs();
    // A new traversal, or a hand-back: no strand.
    void reset();
    // The cine web spawns of the hero clips, by asset id (read on first use), and the prop webs of their AnimPropActionEvents (propWebsOf).
    std::vector<CineWebSpawn> spawnsOf(const std::vector<uint64_t>& heroClipAssets);
    // The install path of a hero clip asset (the move's sibling clips `<stem>_web1`, `_web2`, `_webl`, `_webr` are found beside it); without one no prop web is hosted.
    void setPathOf(std::function<std::string(uint64_t)> pathOf);
    // The spawns of the clips the hero plays (replaces the last list; the clock restarts).
    void setSpawns(std::vector<CineWebSpawn> spawns);
    // The frame of the hero's melee move: its clip's class (the driver of a spawn that names none), clock and phase. The spawns whose time the clock has
    // passed fire (once; a clock that went back rearms them). Not playing: the move is over and every strand goes.
    void frame(bool playing, uint32_t heroClass, float clipTime, float phase, float dt);
    // The strands at the hero's actor matrix, after the frame's motion: each prop's clip sampled at the hero's phase, aligned to its guest and placed.
    const std::vector<CineWebStrand>& place(const Mat4& hero, const CineWebGuestFn& guest);
    const std::vector<CineWebStrand>& strands() const;
    size_t live() const;       // the props that exist (a prop whose strand is folded away is not drawn)
    uint32_t skipped() const;  // spawns that fired and are not hosted

private:
    struct Impl;
    std::unique_ptr<Impl> m_;
};

}  // namespace msm2host
