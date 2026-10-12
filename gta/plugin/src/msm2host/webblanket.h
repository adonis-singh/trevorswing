// MSM2's web blanket on a downed enemy (docs/re/melee-weblines.md "The web blanket"): the net that webs the victim of a ground stealth takedown to the
// floor. In MSM2 the guest's react clip carries a WebBlanketActivateEvent (0xa1b36bc4; Stealth_Kill_v1 .. v4: 2.068, 2.733, 2.514, 2.849 s); the bot's
// BotStateRagdollGame reads it at its start (0x868d50) and delivers it when its own time reaches the event (0x868ef0 -> 0x3ee560), which spawns
// `enm_webblanket_attachedtowall_rigged.actor` (0x16cd0a0 / 0x16cd110, by the event's Coverage) at a point 1 m from the bot towards the attacker. The
// actor's WebBlanket component (ClassInfo 0xb87ada0, 0x3108 bytes) then lays the model's 6 x 6 grid of joints over the victim and the collision round him
// (0x16cdc90, 0x16ce770, 0x16ced50: about 2,700 lines of Hex-Rays, sphere and line queries per joint, neighbours taken along from joint to joint). The
// model is a 1 m sheet scaled to the Prius' IdealLength whose material draws the net from a shape texture.
//
// Hosted: the event and its time from the install's guest clip (the guest class of the running synced move in the enemy's animsets), the actor's model,
// Prius values and shape texture from the install.
// OURS, each named with what would settle it:
//  - THE DRAPE. The joints are placed by the host's own rule, not by a port of 0x16ced50: a square of IdealLength centred on the victim's centre joint
//    (the Prius' CenterJointName, default "chest") on the ground under him, turned with his actor, the joints drawn towards the centre by JointSkew, each
//    set on the ground (a ray down from above it) plus OuterJointNudge and lifted over the victim's hint joints (the Prius' JointHints: CenterJointNudge
//    above a hint within 0.35 m of it, down to the floor by 0.7 m). Porting the component's three functions with an exe oracle replaces it.
//  - WHEN. The event fires when the move's clock (the hero clip's, which the guest shares) passes it; MSM2 counts it on the bot's ragdoll state.
//  - HOW LONG. The blanket stays kBlanketSeconds and then dissolves over the Prius' DissolveTime; MSM2's ends with WebBlanketDeactivateEvent /
//    WebBlanketDissolveEvent, whose senders are not read. The drape follows the body for kSettleSeconds, then stays.
//  - THE DRAWING (webmesh.h): the skinned sheet cut into small triangles, each drawn by the shape texture's cover of it, unlit white. MSM2's material adds
//    noise, normals and the hero's web colour; the muzzle flashes at the hero's hands (the hero clip's webBlanket_MuzzleFlash_L / R) are not drawn.
//  - Coverage 0 (the full blanket) only; an event with a SpawnJoint, a CenteredJoint or another Coverage is skipped and counted.
// MSM2 space; call inside GameMxcsr.
#pragma once
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include "msm2/assets.h"
#include "msm2/math.h"

namespace msm2host {

using msm2::Mat4;
using msm2::Vec3;

// A WebBlanketActivateEvent of a guest clip.
struct WebBlanketEvent {
    float time = 0.0f;   // seconds on the clip's clock
    bool hosted = true;  // false: a payload the host does not run (header)
};
std::vector<WebBlanketEvent> WebBlanketEventsOf(std::span<const uint8_t> clipAsset);

// What a blanket asks of the scene (MSM2 world).
struct WebBlanketWorld {
    virtual ~WebBlanketWorld() = default;
    virtual bool actor(int ped, Mat4* m) = 0;                               // the victim's actor matrix; false when the ped is gone
    virtual bool bone(int ped, uint32_t locator, Vec3* pos) = 0;            // a joint of his by MSM2's locator name hash
    virtual bool ray(const Vec3& from, const Vec3& to, Vec3* hit) = 0;      // the world's collision (not the peds)
};

// The shape texture's net (its green channel), size x size, row 0 at v = 0.
struct WebBlanketMask {
    uint32_t size = 0;
    std::vector<uint8_t> cover;
    // The mean cover (0 .. 1) of the texels within `reach` (in uv) of a point.
    float at(float u, float v, float reach) const;
};

// A blanket as it is drawn: the model skinned on its joints' matrices (world space, the frame is the identity).
struct WebBlanketSheet {
    const msm2::assets::Model* model = nullptr;
    const WebBlanketMask* mask = nullptr;
    std::vector<Mat4> joints;
    float dissolve = 0.0f;  // 0 .. 1
    int ped = 0;
};

constexpr float kBlanketSeconds = 12.0f, kSettleSeconds = 1.0f;

class HostWebBlankets {
public:
    explicit HostWebBlankets(const msm2::assets::Archives& archives);
    ~HostWebBlankets();
    // A new traversal, or a hand-back: no blanket.
    void reset();
    // The guest of the running synced move: its class (React_...) and ped; 0, 0 when the move has none. The class's clip gives the events.
    void setGuest(uint32_t guestClass, int ped);
    // The frame: the move's clock while its clip plays (a clock that went back rearms the events), and every blanket's age.
    void frame(bool playing, float clipTime, float dt, WebBlanketWorld& world);
    const std::vector<WebBlanketSheet>& sheets() const;
    uint32_t skipped() const;

private:
    struct Impl;
    std::unique_ptr<Impl> m_;
};

}  // namespace msm2host
