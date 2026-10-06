// The standalone engine's game: Los Santos from the cache, the player ped, the ported MSM2 traversal with its anim
// graph, GTA's clock, weather, wind and ambient audio, stepped one 60 Hz frame at a time on a pad. tse_game drives it
// from a pad script (main.cpp tells the frame's order).
#pragma once
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "ped.h"
#include "traversal.h"
#include "msm2/suits.h"
#include "msm2/cloth_gravity.h"
#include "tse/ambient_audio.h"
#include "tse/lighting.h"
#include "tse/renderer.h"
#include "tse/world.h"

namespace msm2::pose { struct Pose; class SuitPose; }
namespace msm2::animgraph { class Graph; }

namespace tse {

struct NativeXInputServices;

// GTA's follow camera stand-in: 4 m behind and 1 m above the ped origin, 50 degrees, looking along its heading or
// along a fixed GTA camera rotation (pitch, yaw degrees).
struct CameraAim {
    bool fixed = false;
    float pitch = 0, yaw = 0;
};

struct GameSetup {
    NativeXInputServices* nativeInput = nullptr;  // borrowed actual device; outlives Game and guest callbacks
    std::string cache, iplActive, volumes;
    std::string gtaDir;     // the player's GTA V Enhanced: its exe's data sections are mapped at boot (tse::mapGtaImage)
    std::string tuning;     // gta/plugin/tools/tuning.py's .tst
    std::string animGraph;  // data/anim/graph
    std::string msm2Dir;    // the player's Marvel's Spider-Man 2: the hero's rig and clips (GraphSwingAnim)
    std::string hero = "peter";  // native Peter/Miles graph, rig and traversal animation selection
    std::optional<msm2::SuitLook> suit;  // resolved menu choice; absent uses this hero's first installed suit
    std::string audioDir;   // an audiotool export (data/engine/audio/rel): GTA's ambient audio entity runs; empty: none
    std::string initAnimRng;  // the plugin's initanim_rng, or empty
    Vec3 pos{};  // the ped origin, GTA space
    float heading = 0;
    Conditions cond;
    CameraAim aim;
    float cameraIdle = 0;  // seconds since the player last turned the camera before the first frame
    bool actorLoad = false;
    std::string platformSettings;  // MSM2 platform answers (tse::Msm2Platform); empty: its default path  // run MSM2's own asset startup toward the loaded hero Actor (FileSystem 2a418d0 onward)
    bool nativeGround = false;  // standalone Idle/Run; scripted oracle runs opt in explicitly
    bool render = false;   // load the renderer and the native hero's suit
    std::vector<const char*> instanceExtensions;  // the renderer's, for a window's presentation (tse::Renderer)
};

class Game {
public:
    explicit Game(const GameSetup& s);
    ~Game();

    // A scripted start of the traversal on this frame: a HeroStateJump request (0xb0 bytes, MSM2 space) with the hero
    // facing `forward`, or HeroStateBeamIdle on the LS point perch closest to the ped.
    struct Enter {
        const uint8_t* jump = nullptr;
        msm2host::Vec3 forward{};
        bool perch = false;
        float perchCameraIdle;  // Seed::perchCameraIdle of the perched entry
        const uint8_t* swing = nullptr;  // SwingEnterData 0x84, static world attach, MSM2 space
        msm2host::Vec3 pos{}, vel{};  // the recorded hero's feet and velocity at the scripted entry
        msm2host::Mat4 camera{};
        const msm2host::WallRunStart* wallRun = nullptr;
        const msm2host::GraphStart* graph = nullptr;
        const msm2host::SwingTrackerStart* swingTracker = nullptr;
        const msm2host::SwingCameraStart* swingCamera = nullptr;
    };
    // Frame `frame` (from 0) on `pad`; the traversal steps `dt` with input dt `inputDt`, everything else 1/60 s. On the
    // ground the traversal's jump check hands the ped over, in the air a fresh RT press, unless `enter` starts it now or
    // `armed` says a scripted start is still to come (then the ped makes no ground jump of its own). Grounded or
    // cancelled hands it back. Returns whether the traversal started on this frame.
    bool step(uint32_t frame, const msm2host::Pad& pad, float dt, double inputDt, const Enter* enter, bool armed);
    // Draw the native hero pose and selected suit from the active camera at 1280x720 (setup.render).
    void render(const std::string& png);
    // The same frame into the renderer's output image for a presenter (Renderer::present); returns its VkImage handle.
    uint64_t present();
    RenderDevice renderDevice() const;
    const std::string& hero() const;
    void selectHero(const std::string& hero);  // retains placement/velocity; native Idle on ground, Fall in air
    void wear(const msm2::SuitLook& look);  // already resolved from the installed suit catalogue

    // After step:
    const StandInPed& ped() const;
    bool active() const;  // the traversal holds the ped
    bool line() const;        // the hero hangs on a web line
    Vec3 lineAnchor() const;  // its world end (the traversal's last step)
    const char* host() const;  // the traversal's name, or "gta"
    const char* state() const;  // the traversal state, or "gta"
    Vec3 cameraEye() const;
    Vec3 cameraForward() const;
    Vec3 cameraUp() const;  // actual camera row 1, including the ported roll/pitch effects
    float fov() const;
    const Conditions& conditions() const;  // the clock and weather as the ported ambient left them
    uint32_t graphClass() const;  // the hero graph's layer 0 instance class hash, 0 for none
    const msm2::animgraph::Graph& graph() const;
    struct Playback {
        const char* dict;
        const char* clip;
        bool playing;  // native layer0 has positive weight and an evaluated entity pose
        bool hostFall;
        std::optional<float> moverContactTime;  // absent when traversal did not step
        bool wings;  // the traversal shows the web wings mesh (Output::wings)
        const char* poseSource;  // the character source actually drawn by render()/present()
        uint32_t nativeCharacterDraws;  // actual native suit meshes drawn this frame
        uint32_t nativePlaybackClass;  // positive-weight native layer0 with a ready pose, else0
        uint32_t nativePlaybackHandle;
        float nativePlaybackWeight;
        uint32_t nativeWebDraws;  // actual procedural web draws recorded this frame
        uint32_t nativeWebRopes, nativeWebPoints;  // simulation-owned live polylines supplied to Renderer
        uint32_t nativeSuitParts, nativeClothParts, nativeClothTasks;  // actual simulation-owned suit state
        std::optional<msm2::cloth::Gravity> clothGravity;  // native command this frame; absent preserves state
    };
    Playback playback() const;
    struct CharacterFrame {
        const msm2::pose::Pose* current;
        const msm2::pose::Pose* previous;
        msm2host::Mat4 actor, previousActor;  // MSM2 axes, feet origin, row vectors
        bool placed;  // traversal stepped: these are its actual placements
        const msm2::pose::SuitPose* suit;  // actual per-step part matrices, including native cloth
    };
    CharacterFrame characterFrame() const;  // poses belong to Game, valid until next step
    std::span<const audio::EngineAudio::Event> audioEvents() const;  // the sounds this frame started and dropped

private:
    Camera view() const;
    NativeCharacter nativeCharacter() const;
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace tse
