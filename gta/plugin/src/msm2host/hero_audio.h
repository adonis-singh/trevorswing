// MSM2's sounds for the hosted hero, played by MSM2's own Wwise (wwise_engine.h) the way MSM2 drives it:
// - the hero's sound source (SoundSourceComponent of Hero_SpiderMan.actor): one Wwise game object per locator the
//   sounds name (the default one at the actor's root), each placed by MSM2's listener boom (below); switches and
//   parameters set on the source go to all of its objects;
// - the hero's Conduits (conduit.h: the actor's ConduitComponent list and the default suit's) answer the actor events
//   the hosted states send (actor_events.h), the graph's clip events (ConduitAnimEvent, HandplantEvent, ...) and the
//   footsteps (FootstepEvent, the ground's material from the host's world);
// - the graph's clip SoundEvents post their Wwise events on their locator's object (SoundSource 0x2d37b10);
// - parameters: the states' own (actor_events.h SoundParameter: the fall's VerticalSpeed, FallTime,
//   FallDistanceToLanding, HeroFallTimeToLand; the wings' two), CameraHeight (HeroCameraManager_BatchC 0x105a760),
//   HorizontalSpeed / Speed3D (the hero mover manager 0x10bb960);
// - the listener: MSM2's listener record c0dbe30 (0x2d40cae): the Wwise listener at the camera; an emitter is placed
//   along its direction from the camera at its distance from the boom point (0x2d4e1d0), the boom point lying on the
//   line from the hero's igLoc_chest to the camera (SoundListenerConfig BoomProperties);
// - controller rumble: MSM2's Wwise Motion output with MSM2's motion sink (WwiseEngine::rumble).
#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "actor_events.h"
#include "sense_focus.h"
#include "conduit.h"
#include "msm2/animgraph.h"
#include "msm2/pose.h"
#include "traversal.h"
#include "wwise_engine.h"

namespace msm2host {

struct HeroAudioFrame {
    float dt;
    const Output& out;    // this hosted frame (MSM2 space)
    const Output& prev;   // the previous one
    const std::vector<msm2::animgraph::Graph::Event>& clipEvents;
    const msm2::pose::Pose* pose;  // the hero graph's pose this frame
    const msm2::pose::Rig& rig;
    std::function<bool(Vec3, Vec3, RayHit&)> ray;  // the host's world (MSM2 space)
    std::function<bool(Vec3, float&)> water;       // the water surface's height at a place, false without water
};

class HeroAudio {
public:
    HeroAudio(const std::string& msm2Dir, const std::string& tlsDllPath, const std::string& logPath);
    ~HeroAudio();
    void frame(const HeroAudioFrame& f);  // a hosted frame
    void idle();                          // a frame GTA has Trevor: Wwise renders, nothing of the hero plays
    void handBack();                      // GTA takes Trevor: the hero's sounds stop
    void volume(float v);                 // 0..1: the main output's volume
    bool rumble(float& left, float& right) { return engine_.rumble(left, right); }
    // The Wwise events posted since the last call (posts.csv / CSV log), hex ids joined by ';'.
    std::string takePosts();

private:
    struct Locator {
        uint32_t hash;  // NameHash of its name; 0: the default (the actor's root)
        uint64_t obj;
    };
    uint64_t object(uint32_t locator);
    void sourceSwitch(uint32_t group, uint32_t value);
    void sourceParameter(uint32_t id, float value);
    void post(uint32_t event, uint32_t locator);
    void respond(const ConduitEvent& e);
    void clipEvent(const msm2::animgraph::ClipEvent& ev, const HeroAudioFrame& f);
    Vec3 locatorPos(uint32_t hash, const HeroAudioFrame& f) const;
    void place(const HeroAudioFrame& f);
    Vec3 remapEmitter(Vec3 e) const;
    void placeNow(uint64_t obj, Vec3 e);
    void movementParameters(const HeroAudioFrame& f);
    std::string material(const RayHit& hit) const;

    WwiseEngine engine_;
    msm2::assets::Archives archives_;
    std::unique_ptr<Conduits> conduits_;
    float boomLength_, rangeMin_, rangeMax_, targetUpOffset_;
    uint32_t boomTarget_;
    std::vector<Locator> locators_;
    std::unordered_map<uint32_t, uint32_t> switches_;  // the source's cached switches (group -> value)
    std::unordered_map<uint32_t, float> parameters_;   // and parameters
    // HeroSwingConfig MomentumConfig.AudioData (HeroTraversalTracker::UpdateAudio's names, config +0xfa8..0xfe0).
    uint32_t flowParameter_, momentumParameter_, flowGroup_, flowDefault_;
    std::vector<std::pair<float, uint32_t>> flowValues_;  // (MomentumValue, switch value), in order
    void traversalAudio();
    std::string groundMaterial_;
    double now_ = 0;
    float speedWindow_ = 0;  // HeroMoverManager +0xe84
    std::vector<std::pair<float, Vec3>> moverTrail_;  // (time, mover position) over the last half second
    float speed3d_ = -1;
    // HeroRaycastSoundSourceConfig RaycastSoundSource (the down ray; 1.131 casts no side rays).
    uint32_t groundLocator_, groundParameter_;
    float groundRay_, groundSmoothing_, groundHit_, groundDistance_ = 0;  // last ray's distance, smoothed value
    void groundDistance(const HeroAudioFrame& f);
    // HeroSpiderSenseManager 0x10f5d80 / ApplyAudioFocusRTPC 0x10f4aa0: two parameters ramp towards the audio focus (1 while a warning is up), the first on every
    // attacker's object too (SpiderSenseAudioFocusTracker, InstigatorFocus).
    void senseFocus(float dt, bool on);
    bool focusWas_ = false;
    SenseFocus focus_, sentFocus_;  // the ramps and the values last set
    // The GTA peds as MSM2's enemy (the unarmed Kraven hunter, enm_kraven_melee.actor): its Conduits and sound
    // source, one object per struck ped (activated with its ActivatedEvent; a pool of kEnemies, the oldest reused).
    std::unique_ptr<Conduits> enemyConduits_;
    std::unique_ptr<Conduits> shotConduits_;  // the RB web shot's own actor (conduit.h ShotConduits)
    std::unordered_map<uint32_t, uint32_t> enemySwitches_;  // its SoundSourceComponent SwitchGroupList
    struct Enemy {
        int ped = 0;
        Vec3 pos{};
        double used = -1;
    };
    void impactSound(const ImpactSound& s);
    void enemyClipSound(const EnemyClipSound& s);
    void enemyActorEvent(const EnemyActorEvent& e, const HeroAudioFrame& f);
    void enemyRespond(const ConduitEvent& e, uint64_t obj);
    void shotEvent(const ActorEvent& a, const ConduitEvent& e);
    uint64_t enemyObject(int ped, const Vec3& pos);
public:
    static constexpr uint32_t kProxies = 16, kEnemies = 8;  // Conduit Sound Proxy objects (sounds sent to a place)

private:
    bool proxyActive_[kProxies] = {};
    uint32_t proxyShot_[kProxies] = {};  // the web shot (ActorEvent::shot) a proxy is the sound object of, 0: a place's
    Vec3 proxyPos_[kProxies] = {};
    uint32_t nextProxy_ = 0;
    Enemy enemies_[kEnemies];
    Vec3 listenerP_{}, boomA_{};  // the last placement's listener and boom point (remapEmitter)
    bool placed_ = false;
    std::string posts_;
    bool active_ = false;
};

}  // namespace msm2host
