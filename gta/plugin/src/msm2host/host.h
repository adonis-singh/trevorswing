// GTA host adapter for the MSM2 traversal (GOAL.md "Mode switch").
//
// GTA mode: the ped is GTA's. On foot, not aiming, not ragdolled, a fresh RT (INPUT_ATTACK) press enters traversal
// mode. The traversal starts in MSM2's HeroStateJump (ped on the ground) or HeroStateFall (airborne); the ported
// airborne CheckTransitions then starts the swing through TransitionSwing (air.h), as in MSM2.
// Traversal mode: the Traversal is seeded with the ped's position, velocity, facing and the gameplay camera;
// each frame it gets GTA's frame time and the pad, and returns a position and velocity (set on the ped, which has no
// GTA collision while hosted: the traversal meets GTA's world through the host's answers), facing and camera
// (scripted camera).
// GTA's player controls are disabled and ragdoll is off. When the traversal reports grounded or cancelled,
// control returns to GTA with the traversal's velocity and the gameplay camera turned to the traversal
// camera's heading.
// Controls in traversal mode (user, 2026-10-05): the pad is MSM2's (A jump, B dodge / roll, X melee, Y, LB, RB, LT
// aim, RT swing, sticks), read by the ported HeroButtonCache (HostTmInput); Back / View cancels the traversal (hands back
// to GTA). B in the air reaches TransitionJump's dodge, which throws while the dodge states are not hosted
// (docs/log/claude-dodgeaim.md).
#pragma once
#include <memory>
#include <optional>
#include <string>

#include "anim.h"
#include "anim_gta.h"
#include "crossgame.h"
#include "frameclock.h"
#include "ported.h"
#include "swing_anim_graph.h"
#include "traversal.h"
#include "voice.h"
#include "webdraw.h"
#include "wingsdraw.h"
#include "world.h"

namespace msm2host {

struct Frame {  // last frame, for status and CSV logging
    Pad pad;
    Output out;
    float dt = 0;
    GVec drift{};  // where GTA's physics step left the ped minus the position commanded for it (after the draw)
    bool cameraWritten = false;  // SET_CAM_* ran this tick, including the last hosted step before hand-back
    uint32_t wingsTris = 0;      // web wings triangles drawn this tick
    GVec wingsCentre{};          // mean of their skinned vertices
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
              const std::string& animGraphDir, const std::string& engineCacheDir, const std::string& iplActive,
              const std::string& msm2Dir);
    void tick();
    void shutdown();
    // Enter traversal mode now (scripted start, as MSM2's 0x113f010), optionally seeding this velocity (GTA space),
    // in HeroStateJump with `jump` (Seed::jump, facing its forward) when given, perched (Seed::perch) with `perch`
    // (Seed::perchCameraIdle),
    // in HeroStateSwing with `swing` (the ped moved to its position), else in Fall.
    void forceEnter(const float* velGta, const JumpSeed* jump = nullptr, const float* perch = nullptr,
                    const SwingSeed* swing = nullptr, const WallRunSeed* wallRun = nullptr);
    // End traversal mode now and hand the ped back to GTA with the traversal's last velocity.
    void forceExit();
    // The ped was moved by a teleport: the next ground() frame starts over (Traversal reset), so the jump is not
    // mover motion (else the mover speed is distance/dt, ~1e5 m/s, and the tracker's held fall momentum maxes out).
    void teleported() { groundPrev_ = false; }
    // Back to the host init() left, keeping what was armed for the next padscript (initAnimRng,
    // ownEntry, seedGraph): the traversal is rebuilt, since its tracker, perch, launch and camera state live across entries
    // (sbs-20261003-003232: the tracker kept charge_jump's position into rt140, which took another swing point).
    void restart();

    // Live play (main.cpp g_play): after an exception left tick(), hands the ped back to GTA if the traversal was
    // active, rebuilds the traversal as restart() does and keeps the host's own entries off for kFatalPause seconds
    // (a throw that repeats every frame then costs one rebuild per pause, and GTA stays playable).
    void recover();
    // A line for the player, set by a hand-back he did not ask for; main.cpp shows it and clears it.
    std::string notice;

    bool enabled = true;
    // The host's own entries: MSM2's ground jump check on foot (Traversal::ground) and an RT press in the air; off
    // while a scripted entry waits for its frame (Peter's RT press before his recorded attach).
    bool ownEntry = true;
    std::optional<SwingTrackerStart> seedSwingTracker;  // next scripted Swing, retained across padscript restart
    std::optional<GraphStart> seedGraph;  // next scripted entry's predecessor; retained across padscript restart
    void initAnimRng(const std::string& states) { swingAnim_->initAnimRng(states); }  // GraphSwingAnim::initAnimRng
    bool active() const { return active_; }
    const Frame& last() const { return last_; }
    std::string status() const;
    PerchLock perchLock() const { return trav_->perchLock(); }
    // The perched start's position for the ped where it stands (Traversal::perchPoint), GTA space.
    GVec perchPoint() const;
    GtaWorld& world() { return world_; }
    const AnimDriver& anim() const { return anim_; }
    const msm2::animgraph::Graph& heroGraph() const { return swingAnim_->heroGraph(); }
    CrossGame& cross() { return cross_; }
    const Voice& voice() const { return voice_; }
    const WebDrawer& webs() const { return *web_; }
    bool websDrawn() const { return websDrawn_; }  // the drawer ran this tick (webs().lines() are this frame's)

private:
    Seed seed(const float* velGta) const;
    void enter(const float* velGta, const JumpSeed* jump = nullptr, const float* perch = nullptr,
               const SwingSeed* swing = nullptr, const WallRunSeed* wallRun = nullptr);
    void exit(const char* why);
    // TransitionSwim's request (WaterEntry): GTA takes the ped (its swimming), a fresh traversal replaces the one whose
    // state machine stopped inside the request, and GTA keeps the ped until he is out of the water.
    void waterEntry(const char* state);
    bool covered(int ped) const;  // GtaWorld::covers at the ped
    void streamMap(int ped);      // GtaWorld::stream at the ped
    void endEase();  // destroys the camera the hand-back eases out of
    // The rope manager update with the ped's hands' locators, then the drawer in the view (camera, vertical FOV).
    // The web lines, and the web wings while the traversal shows them, drawn for this camera.
    void webFrame(int ped, WebRopes& webs, const Mat4& camera, float fov, float dt, bool wings);
    // GTA's frame after the hand-back: the lines and ropes the traversal left dying (Traversal::handedBack) keep
    // updating and drawing in GTA's rendered view until they are gone.
    void handedBackWebs(int ped, float dt);

    GtaWorld world_;
    CrossGame cross_;
    GtaClipSink clips_;
    AnimDriver anim_{clips_};
    Voice voice_;
    FrameClock clock_;
    GVec cmdPrev_{};  // velocity set on the ped last traversal frame (the hero's going into this step)
    // The traversal's own position and velocity, never read back from the ped: GTA's physics step after the host's
    // coords + velocity set falls about 0.5 m/s short horizontally while the ped is on foot (IS_ENTITY_IN_AIR 0),
    // and taking that back compounds it (velprobe3-20261002-000942, sbs-20261002-001526).
    Observed state_{};
    std::string tuningPath_, ledgePathsPath_;
    std::unique_ptr<GraphSwingAnim> swingAnim_;
    std::unique_ptr<Traversal> trav_;
    std::unique_ptr<WebDrawer> web_;
    std::unique_ptr<WingsDrawer> wings_;
    bool active_ = false;
    bool websDrawn_ = false;
    bool handBackRelease_ = false;  // the hand-back's held pose blends out once it plays
    int handBackWait_ = 0;  // ticks it has waited to play
    float rtPrev_ = 1;  // RT last frame: entry needs a fresh press
    float fatalPause_ = 0;  // seconds left of recover()'s pause
    float airTime_ = 0;  // seconds GTA's ped has been falling (GTA mode)
    float cameraIdle_ = 0;  // Seed::cameraIdle
    bool fallHold_ = false;  // GTA mode: ragdoll held off during GTA's fall (host.cpp gtaImpactHeight)
    bool airPrev_ = false;  // airborne last frame (GTA's fall or the traversal)
    bool groundPrev_ = false;  // GTA mode: last frame was a Traversal::ground frame
    // MSM2's hero is in its water states (HeroStateSwim, HeroStateWaterSkidLocal), which the host does not run: GTA has
    // the ped until IS_ENTITY_IN_WATER is false.
    bool water_ = false;
    int pack_[3] = {};  // component 8 drawable, texture, palette while the parachute state was -1 (host.cpp kPackComponent)
    int cam_ = 0;
    int easeCam_ = 0;       // the last traversal camera, while GTA's camera eases out of it after the hand-back
    float easeLeft_ = 0;    // seconds of that ease left
    int enters_ = 0, exits_ = 0;
    std::string lastExit_ = "none";
    Frame last_;
};

}  // namespace msm2host
