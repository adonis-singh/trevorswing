// GTA host adapter for the MSM2 traversal (AGENTS.md "Phase 1: MSM2 always on, on foot with fists").
//
// MSM2 mode: Trevor on foot with fists is always MSM2's hero. The host enters MSM2's Idle on the ground (or its Fall in
// the air) whenever GTA lets the player move him: Trevor, on foot, unarmed, player control on, no phone, no wheel, no
// ragdoll, no switch or cutscene, out of the water, inside the map collision the host has streamed. The traversal is
// seeded with the ped's position, velocity, facing and the rendered camera; each frame it gets GTA's frame time and the
// pad, and returns a position and velocity (set on the frozen ped: the traversal meets GTA's world through the host's
// answers), facing and camera (a scripted camera).
// While hosted, GTA's player control is off (so story scripts leave the frozen ped alone) and ragdoll is off. GTA takes
// the ped back at once on death (its ragdoll, Wasted and respawn), arrest, a vehicle, a switch or cutscene; and once
// MSM2's Idle / Run has settled (Output::settled) for a weapon in hand, the phone, or the pad intents GTA's control
// would have taken: LB (weapon wheel), D-pad down (character wheel), D-pad up (phone, passed on to GTA) and Y near a
// vehicle (enter, passed on to GTA). The hand-back carries the traversal's velocity, its last pose blended out over
// GTA's locomotion, and GTA's camera eased from the traversal camera's.
// Controls in MSM2 mode: the pad is MSM2's (A jump, B dodge / roll, X melee, Y, RB, LT aim, RT swing, sticks), read by
// the ported HeroButtonCache (HostTmInput).
#pragma once
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "anim.h"
#include "anim_gta.h"
#include "crossgame.h"
#include "enemy.h"
#include "frameclock.h"
#include "hero_audio.h"
#include "herohit.h"
#include "ported.h"
#include "settings.h"
#include "swing_anim_graph.h"
#include "threats.h"
#include "traversal.h"
#include "voice.h"
#include "webdraw.h"
#include "webshot.h"
#include "wingsmodel.h"
#include "world.h"

namespace msm2host {

struct Frame {  // last frame, for status and CSV logging
    std::string audioPosts;  // the Wwise events MSM2's audio posted this frame (hex ids, ';')
    float rumbleLeft = 0, rumbleRight = 0;  // the pad's motor levels MSM2's rumble gave this frame (0..1)
    Pad pad;
    Output out;
    float dt = 0;
    GVec drift{};  // where GTA's physics step left the ped minus the position commanded for it (after the draw)
    bool cameraWritten = false;  // SET_CAM_* ran this tick, including the last hosted step before hand-back
};

// swing_enter_jump's start: a HeroStateJump request (Seed::jump) and the hero's forward at it (MSM2 space).
struct JumpSeed {
    uint8_t req[0xb0];
    Vec3 forward;
};

// swing_enter_swing's start (MSM2 space at the LS spot): a recorded HeroStateSwing transition data (Seed::swing), the
// hero's position (feet), velocity and forward and the camera (rows X, Y, Z, translation) on that frame.
struct SwingSeed {
    uint8_t data[0x84];
    Vec3 pos, vel, forward;
    Mat4 camera;
};

struct WallRunSeed {
    WallRunStart entry;
    Vec3 pos, vel, forward;
    Mat4 camera;
};

class Host {
public:
    void init(const std::string& volumesPath, const std::string& ledgePathsPath, const std::string& tuningPath,
              const std::string& animGraphDir, const std::string& engineCacheDir,
              const std::string& msm2Dir, const std::string& exeTlsDll, const std::string& audioLog);
    void tick();
    void shutdown();
    // Enter MSM2 mode now (scripted start, as MSM2's 0x113f010; an active traversal ends first), optionally seeding
    // this velocity (GTA space), in HeroStateJump with `jump` (Seed::jump, facing its forward) when given, perched
    // (Seed::perch) with `perch` (Seed::perchCameraIdle), in HeroStateSwing with `swing` (the ped moved to its
    // position), in Idle with `ground`, else in Fall.
    void forceEnter(const float* velGta, const JumpSeed* jump = nullptr, const float* perch = nullptr,
                    const SwingSeed* swing = nullptr, const WallRunSeed* wallRun = nullptr, bool ground = false);
    // End MSM2 mode now and hand the ped back to GTA with the traversal's last velocity.
    void forceExit();
    // A teleport moves the ped (main.cpp tp): MSM2 mode ends at its begin (the traversal's own position would put him
    // back) and is not entered until its end, when the next entry starts the traversal over at the new place.
    void teleport(bool begin);
    // A scripted entry is armed (swing_enter_*): MSM2 mode ends now and the host's own entries stay off (ownEntry)
    // until the padscript's entry row.
    void holdOff();
    // Back to the host init() left, keeping what was armed for the next padscript (initAnimRng,
    // ownEntry, seedGraph): MSM2 mode ends and the traversal is rebuilt, since its tracker, perch, launch and camera
    // state live across entries (sbs-20261003-003232: the tracker kept charge_jump's position into rt140, which took
    // another swing point).
    void restart();

    // Crash safety (main.cpp core_tick): after an exception or a fault in the host. Trevor goes back to GTA (control, camera, no held clip, velocity kept), every ped MSM2 drove
    // goes back to GTA's AI, the gunmen's guns and the time scale 1 too, the traversal is rebuilt; the host's entries stay off for pauseSeconds. Health is untouched.
    void recover(float pauseSeconds = 3.0f);
    // A line for the player, set by a hand-back he did not ask for; main.cpp shows it and clears it.
    std::string notice;

    bool enabled = true;
    // The settings' control mode (MSM2 on foot with fists, MSM2 only for traversal, off): ends MSM2 mode and rebuilds
    // the traversal when it changes.
    void setControl(ControlMode mode);
    ControlMode control() const { return control_; }
    bool wingsMesh = true;  // Settings::wingsMesh
    bool rumble = true;     // Settings::rumble: MSM2's rumble on the pad while hosted (else the pad stays still)
    void audioVolume(float v) { audio_->volume(v); }  // Settings::audioVolume
    bool menuOpen = false;  // the settings menu has the pad (MSM2 sees a released pad)
    // The host's own entries into MSM2 mode; off while a scripted entry waits for its frame (holdOff).
    bool ownEntry = true;
    std::optional<SwingTrackerStart> seedSwingTracker;  // next scripted Swing, retained across padscript restart
    std::optional<GraphStart> seedGraph;  // next scripted entry's predecessor; retained across padscript restart
    void initAnimRng(const std::string& states) { swingAnim_->initAnimRng(states); }  // GraphSwingAnim::initAnimRng
    bool active() const { return active_; }
    const std::string& lastExit() const { return lastExit_; }
    const Frame& last() const { return last_; }
    std::string status() const;
    std::string enemyRow() const;  // HostEnemies::row
    std::string enemyYawRow() const;  // HostEnemies::yawRow
    PerchLock perchLock() const { return trav_->perchLock(); }
    std::string hitNote() { return trav_ ? trav_->hitNote() : std::string(); }  // Traversal::hitNote
    std::string stairsRow() const { return trav_ ? trav_->stairsRow() : std::string("-"); }  // Traversal::stairsRow
    std::string finisherCameraRow() const { return trav_ ? trav_->finisherCameraRow() : std::string("-"); }  // Traversal::finisherCameraRow
    // The perched start's position for the ped where it stands (Traversal::perchPoint), GTA space.
    GVec perchPoint() const;
    GtaWorld& world() { return world_; }
    const AnimDriver& anim() const { return anim_; }
    const msm2::animgraph::Graph& heroGraph() const { return swingAnim_->heroGraph(); }
    CrossGame& cross() { return cross_; }
    // GTA's hits on the hosted ped since the last call (HeroHits: what GTA dealt, the packet the traversal got).
    struct HitLog {
        GtaHit gta;
        HeroHit msm2;
        const char* stateBefore;  // the hero state the hit found
    };
    std::vector<HitLog> takeHeroHits() { return std::exchange(heroHitLog_, {}); }
    std::vector<std::string> takeThreatEvents() { return threats_.takeEvents(); }
    const Voice& voice() const { return voice_; }
    const WebDrawer& webs() const { return *web_; }
    const WebShotFx& shotFx() const { return *shotFx_; }
    bool websDrawn() const { return websDrawn_; }  // the drawer ran this tick (webs().lines() are this frame's)

private:
    // GTA's side of the mode switch this frame.
    struct GtaPlayer {
        bool trevor = false;     // GET_ENTITY_MODEL == player_two
        bool dead = false;       // IS_PED_DEAD_OR_DYING, or not IS_PLAYER_PLAYING without an arrest
        bool arrested = false;   // IS_PLAYER_BEING_ARRESTED
        bool freefall = false;   // IS_PED_IN_PARACHUTE_FREE_FALL
        bool onFoot = false;     // IS_PED_ON_FOOT or freefall
        bool vehicle = false;    // IS_PED_IN_ANY_VEHICLE (getting in counts) or IS_PED_GETTING_INTO_A_VEHICLE
        bool armed = false;      // GET_SELECTED_PED_WEAPON is not WEAPON_UNARMED
        bool phone = false;      // IS_PED_RUNNING_MOBILE_PHONE_TASK
        bool wheel = false;      // the weapon wheel shown (IS_HUD_COMPONENT_ACTIVE HUD_WEAPON_WHEEL)
        bool switching = false;  // IS_PLAYER_SWITCH_IN_PROGRESS
        bool cutscene = false;   // IS_CUTSCENE_ACTIVE
        bool control = false;    // IS_PLAYER_CONTROL_ON (GTA's scripts give the player control)
        bool scripted = false;   // a GTA script task drives the ped (SCRIPT_TASK_ANY waiting or performing): the
                                 // hospital / police station walk-out after a respawn, mission moves
        bool ragdoll = false;    // IS_PED_RAGDOLL or IS_PED_GETTING_UP
        bool water = false;      // IS_ENTITY_IN_WATER (shallow water too)
        bool swimming = false;   // IS_PED_SWIMMING
        bool cameraNear = false;  // GET_FINAL_RENDERED_CAM_COORD within kCameraReach of the ped
    };
    // A pad press GTA's control would have taken while MSM2 mode keeps it off.
    enum class Intent { None, CharacterWheel, Phone, Enter };
    GtaPlayer gtaPlayer(int ped) const;
    bool vehicleNear(int ped) const;  // a vehicle model box within kEnterReach (host.cpp)
    // Why GTA takes the ped now, or null.
    const char* immediateTakeBack(const GtaPlayer& gta, bool inside) const;
    // Why GTA takes the ped on MSM2's ground (any ground state), or null.
    const char* groundTakeBack(const GtaPlayer& gta) const;
    // Traversal-only mode while GTA has the ped: its control disables, fall ragdoll hold, ground jump check, RT entry.
    void gtaFrameTraversal(int ped, const GtaPlayer& gta, bool inside, bool airborne, const Pad& pad, float dt,
                           double inputDt);
    Seed seed(const float* velGta) const;
    void enter(const float* velGta, const JumpSeed* jump = nullptr, const float* perch = nullptr,
               const SwingSeed* swing = nullptr, const WallRunSeed* wallRun = nullptr, bool ground = false);
    // holdPose: from MSM2's ground (exit holds the graph's pose over GTA's locomotion, GTA's walk / run / sprint by
    // the speed), else the clip stops.
    void exit(const char* why, bool holdPose);
    // TransitionSwim's request (WaterEntry): GTA takes the ped (its swimming), a fresh traversal replaces the one whose
    // state machine stopped inside the request, and GTA keeps the ped until he is out of the water.
    void waterEntry(const char* state);
    void belowAll();
    bool covered(int ped) const;  // GtaWorld::covers at the ped
    void streamMap(int ped);      // GtaWorld::stream at the ped
    void endEase();  // destroys the camera the hand-back eases out of
    // The rope manager update with the ped's hands' locators, then the drawer in the view (camera, vertical FOV).
    // The web lines drawn for this camera.
    void webFrame(int ped, WebRopes& webs, const std::vector<CineWebStrand>* cineWebs, const std::vector<WebBlanketSheet>* blankets, const Mat4& camera, float fov, float dt, bool nearOnPose);
    // GTA's frame after the hand-back: the lines and ropes the traversal left dying (Traversal::handedBack) keep
    // updating and drawing in GTA's rendered view until they are gone.
    void handedBackWebs(int ped, float dt);

    GtaWorld world_;
    CrossGame cross_;
    HeroHits heroHits_;
    GtaThreats threats_;  // GTA's attackers as MSM2's bots for the attack warnings (threats.h)
    std::vector<HitLog> heroHitLog_;
    GtaClipSink clips_;
    AnimDriver anim_{clips_};
    Voice voice_;
    std::unique_ptr<HeroAudio> audio_;
    void heroAudio(const Output& prev, const Output& o, float dt);
    FrameClock clock_;
    GVec cmdPrev_{};  // velocity set on the ped last traversal frame (the hero's going into this step)
    // The traversal's own position and velocity, never read back from the ped: GTA's physics step after the host's
    // coords + velocity set falls about 0.5 m/s short horizontally while the ped is on foot (IS_ENTITY_IN_AIR 0),
    // and taking that back compounds it (velprobe3-20261002-000942, sbs-20261002-001526).
    Observed state_{};
    std::string tuningPath_, ledgePathsPath_;
    std::string engineCacheDir_;  // mapped on the first tick with GTA's world up (GtaWorld::loadCollision)
    std::unique_ptr<GraphSwingAnim> swingAnim_;
    std::unique_ptr<Traversal> trav_;
    std::unique_ptr<HostEnemies> enemies_;  // the GTA peds' MSM2 reactions (every frame, MSM2 mode or not)
    std::unique_ptr<WebDrawer> web_;
    std::unique_ptr<WebShotFx> shotFx_;  // the RB shots' balls, trails and bursts (webshot.h)
    WingsModel wings_;
    bool active_ = false;
    bool websDrawn_ = false;
    bool handBackRelease_ = false;  // the hand-back's held pose blends out once it plays
    int handBackWait_ = 0;  // ticks it has waited to play
    float fatalPause_ = 0;  // seconds left of recover()'s pause
    float airTime_ = 0;  // seconds GTA's ped has been falling (GTA mode)
    float cameraIdle_ = 0;  // Seed::cameraIdle
    bool airPrev_ = false;  // airborne last frame (GTA's fall or the traversal)
    bool teleporting_ = false;  // between teleport(true) and teleport(false)
    ControlMode control_ = ControlMode::Fists;
    float rtPrev_ = 1;  // traversal-only mode: RT last frame (entry needs a fresh press)
    bool fallHold_ = false;  // traversal-only mode: ragdoll held off during GTA's fall (host.cpp gtaImpactHeight)
    bool groundPrev_ = false;  // traversal-only mode: last frame was a Traversal::ground frame
    Intent intent_ = Intent::None;
    bool wheelOpen_ = false;  // GTA's weapon wheel held open over MSM2 mode (Host::tick)
    bool pauseSettle_ = false;  // GTA's pause menu was open: the pad stays released for the host until every button is up (Host::tick)
    uint32_t intentPrev_ = 0;  // the pad's buttons last frame (presses)
    float gtaHold_ = 0;  // seconds left of kIntentHold
    Intent replay_ = Intent::None;  // the press passed on to GTA after the hand-back
    int replayFrames_ = 0;          // frames of it left
    // MSM2's hero is in its water states (HeroStateSwim, HeroStateWaterSkidLocal), which the host does not run: GTA has
    // the ped until IS_ENTITY_IN_WATER is false.
    bool water_ = false;
    // A hosted fall left the host's collision downward (BelowAll): GTA has the ped until it is no longer airborne (it
    // landed, or GTA put it back on the ground).
    bool belowAll_ = false;
    int pack_[3] = {};  // component 8 drawable, texture, palette while the parachute state was -1 (host.cpp kPackComponent)
    int cam_ = 0;
    int easeCam_ = 0;       // the last traversal camera, while GTA's camera eases out of it after the hand-back
    float easeLeft_ = 0;    // seconds of that ease left
    int enters_ = 0, exits_ = 0;
    std::string lastExit_ = "none";
    Frame last_;
};

}  // namespace msm2host
