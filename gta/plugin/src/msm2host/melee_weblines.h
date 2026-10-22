// The web lines of a hosted melee move (docs/re/melee-weblines.md): MSM2's WebLineEventManager component that the melee manager adds on the hero at a
// move's start (0x10b87a0 -> 0x28a42c0, init 0x1031e60 {targets, count, synced 1}) with the hero clip's StartWebLineEvent / StopWebLineEvent
// (handlers 0x1032d90 / 0x1032e70, msm2/web_line_events.h). The lines are the ported WebShooterLines on the host's WebRopes, so the drawer draws them
// like every other rope (webdraw): near end the hero's hand slot, far end the event's location on a GTA ped (an entity's bounds centre, or a joint of it).
// The events are read from the install's hero clips at run time (assets::ClipEvents) and fire when the clip's clock passes them, as FinisherFeel's do.
//
// The cine webs of Kill_v23 and the other finishers that spawn `prop_web_1.actor` are not web lines: cineweb.h hosts them.
// STAND-INS, each named with what would settle it:
//  - THE JOINTS. A ped's joint is GTA's bone the World names for the MSM2 locator (World::pedBone); an unnamed locator gives the ped's bounds centre.
//  - Not hosted (the event is skipped and counted): a RopeConfig other than the kind's, the TargetData attach points, the HeroWebFireEvent's sound and effects (the kick's line sends none either).
//  - The guests: MSM2 asks the SyncedAnimManagerGame for ParticipantType 1 / 2; the host takes the melee manager's first and second target (the same peds in
//    every finisher read).
// MSM2 space; call inside GameMxcsr.
#pragma once
#include <cstdint>
#include <map>
#include <memory>
#include <span>
#include <vector>

#include "kickweb.h"
#include "msm2/assets.h"
#include "msm2/web_line_events.h"
#include "traversal.h"

namespace msm2host {

// One event of a hero clip's web lines, as the install authors it.
struct MeleeWebEvent {
    bool start = false;      // else a StopWebLineEvent
    float time = 0.0f;       // seconds on the hero clip's clock: time / 65535 * the clip's duration
    bool hosted = true;      // false: the payload names something not hosted (skipped, counted)
    msm2::webline::WebLineEvent line{};
};

// A StartWebLineEvent / StopWebLineEvent payload's fields as name hashes (assets::NameHash; 0: the payload does not set the field), whatever they were read from: the
// install's clip events here, the hero graph's flattened event fields in HostWebStrike (webstrike.cpp).
struct WebLinePayload {
    uint32_t hand = 0;         // HandType's enumerator
    uint32_t ropeType = 0;     // OverrideRopeType's enumerator
    uint32_t location = 0;     // OverrideLocation.Type
    uint32_t participant = 0;  // OverrideLocation.Obj.ParticipantType's enumerator
    uint32_t locator = 0;      // OverrideLocation.Obj.LocatorName
    uint32_t targetType = 0;   // OverrideLocation.Obj.TargetType's enumerator
    Vec3 offset{};             // OverrideLocation.Obj.Offset
};
// The event the manager's handlers read (msm2/web_line_events.h) with the classes' defaults (ParticipantType kGuest1); false for a payload the hosts do not run: an iron
// arm's hand, a location on the hero himself as a participant (ParticipantType kHost). Throws on an enumerator the enums do not have.
bool WebLineEventOf(const WebLinePayload& p, bool start, msm2::webline::WebLineEvent* out);
// A ped's joint for LineEngine::LocatorMatrix and the ropes' joint lookup: the bone's world position as a translation in the ped's frame (LocationPoint multiplies it
// by the ped's matrix; only its position is read).
Mat4 PedLocatorMatrix(const Mat4& ped, const Vec3& bone);

// The web line events of one hero clip asset (as Archives::Extract returns it), sorted by time.
std::vector<MeleeWebEvent> MeleeWebEventsOf(std::span<const uint8_t> clipAsset);

// The web line events of the hero's clips by asset id, read from the install on first use.
class ClipMeleeWebEvents {
public:
    explicit ClipMeleeWebEvents(const msm2::assets::Archives& archives) : archives_(&archives) {}
    // The merged events of these hero clips (a move's clips are on one clock: the instance's).
    std::vector<MeleeWebEvent> ofHeroClips(const std::vector<uint64_t>& assets);

private:
    const msm2::assets::Archives* archives_;
    std::map<uint64_t, std::vector<MeleeWebEvent>> cache_;
};

// What the lines ask of the fight. Handles are HostWam's.
struct MeleeWebFight {
    virtual ~MeleeWebFight() = default;
    virtual uint32_t heroHandle() = 0;
    // An actor of the fight (the hero or a ped): its matrix (feet origin; rows right, up, forward, position) and its bounds centre's height above the feet.
    virtual bool actor(uint32_t handle, Mat4* m, float* centerHeight) = 0;
    // A ped's joint (the MSM2 locator's name hash) in world space (MSM2); false when the ped has none.
    virtual bool bone(uint32_t handle, uint32_t joint, Vec3* pos) = 0;
};

struct MeleeWebFrame {
    uint32_t frame = 0;  // the u32 frame clock 0xc10e6f4
    Mat4 hero{};         // the actor matrix
    MeleeWebFight* fight = nullptr;
    KickWebWorld* ropes = nullptr;
};

class HostMeleeWebLines {
public:
    HostMeleeWebLines();
    ~HostMeleeWebLines();
    // A new traversal: no component, no events; lines of the last one are stopped and die 2 s after.
    void reset(const MeleeWebFrame& f);
    // The manager's `single` flag (+0x54: a start does nothing while its hand already has a line; the lines run to a stop event or the component's end): one line a
    // hand, whatever the clips start. OURS for the yank states' manager (the web throw of a vehicle): MSM2's own lines there are the state's, not the clips' events, and
    // the clips' start events (WebSling, the prepare clip, the heavy yank: five of them) stopped the older line of the hand to let it die for two seconds beside the
    // new one. Set before start().
    void onePerHand(bool single);
    // OURS, measured (the user, 2026-10-22, "webs are placed at the wrong time ... in 13"): the manager does not hear the clip's events of its first `seconds`. MSM2's WebLineEventManager,
    // made at the move's start, spawned no rope for Kill_v13's StartWebLineEvent at 0.100 s (kLeftHand, WebLineLocationWebEndJoints) in two takes (dev/airwebs-8, -16: the move's other two
    // lines came at 1.762 and 1.800 s, on time, and ropes of other moves' events at 0.118 .. 0.13 s came at the 8th frame), and the handler 0x1032d90 was not even called (the hook of its
    // first test 0x3258280 saw only the later events). Why is not read (a delay of the component's subscription, or the clip instance's blend-in; docs/log/claude-airwebs.md); the
    // window is between 0.100 and 0.118 s. Set before the events are given; 0 hears everything (the yank states' managers).
    void deafBefore(float seconds);
    static constexpr float kDeaf = 0.11f;  // the finishers' manager's window (ported.cpp)
    // The melee manager's WebLineEvents(targets, count) (0x1031e60): the component exists until end().
    void start(const MeleeWebFrame& f, const uint32_t (&targets)[2], int32_t count);
    // Its removal (vf3 0x1031fd0): every line of the rings is stopped.
    void end(const MeleeWebFrame& f);
    bool live() const;
    // A line of the component (held, or dying after its stop) ends on a joint of the hero himself (WebLineLocationWebEndJoints): the clip authors both of its ends.
    bool onHeroJoints() const;
    // The events of the clips the hero plays (replaces the last list; the clock restarts).
    void setEvents(std::vector<MeleeWebEvent> events);
    // The frame's clip clock: the events whose time it has passed fire (once; a clock that went back, or a clip that is not playing, rearms them).
    void frame(const MeleeWebFrame& f, bool playing, float clipTime);
    // WebShooterLine 0x1033490 on the lines (also while they die after the move).
    void lineBatch(const MeleeWebFrame& f, float dt);
    bool dying() const;
    // The lines that exist (state 1 held, 2 released and dying), for the tests and the plugin's log.
    std::vector<const msm2::webline::WebShooterLine*> lineList() const;
    uint32_t skipped() const;  // events not hosted that fired

private:
    struct Impl;
    std::unique_ptr<Impl> m_;
};

}  // namespace msm2host
