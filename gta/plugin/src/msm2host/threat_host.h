// GTA's attacks on the hosted hero as MSM2's attack warnings (docs/log/claude-spidersense.md): the GTA side (threats.h)
// posts each attack to the hero's HeroDodgeManager queue as MSM2's bots do (RegisterAttack 0x108fe30 with the
// attack's description, the ends 0x108fb90 and impacts 0x108fbf0); each step runs the manager's attack functions
// (msm2/threat.h) and the HeroSpiderSenseManager (msm2/spider_sense.h) in MSM2's order and hands back what GTA shows
// and applies: the halo (warning on, imminent = red), the ranged warnings (the shooters' tracer), the attacks the hero
// dodged and the attackers whose damage the hero ignores (the damage filter). MSM2 space; no GTA natives.
//
// The engine answers of the ported functions (HostThreats::Env): a record's attacker is the GTA ped handle; GTA peds
// carry none of MSM2's bot components (DodgeableAttackModifier, AnimController, HitReactGame, StaticStateMachine,
// DodgeableShot, SpiderSenseAudioFocusTracker), so every component lookup answers none; the hero has no
// HeroThreatSensor and no 0xb8786c0 component; MSM2's difficulty lookup 0xbeac40 is the attacker class's
// DifficultyModConfig entry (base value and the difficulty's multiplier, no name filters: ThreatTuning).
#pragma once
#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "msm2/spider_sense.h"
#include "msm2/threat.h"

namespace msm2host {

using msm2::Vec3;
class HostDodge;

// data/gta/tuning/threat.tsth (gta/plugin/tools/threat_tuning.py).
struct ThreatTuning {
    std::vector<uint8_t> config;  // the hero's live HeroDodgeConfig (0x1410 bytes, MSM2's 0x107db10 result)
    float settings358 = 0;        // 0x107ddc0(cache +0x80) +0x358 (AddAttack's record +0x60)
    uint32_t difficulty = 0;      // 0x1086c20 (the save's difficulty index)
    bool rangedWarnings = false;  // global 0x99e772a
    bool senseNeedsUnparryable = false;  // global 0x99e7728
    bool senseDisabled = false;   // global 0xb220421
    struct Mod {
        float base = -1;
        bool has = false;
        std::array<float, 5> mult{};
    };
    // Per attacker class (ThreatClass), the DifficultyModConfig entries of kAccurateDodge .. kUndodgable_PerfectDodge
    // (categories 0x11..0x16).
    std::array<std::array<Mod, 6>, 5> classes{};
    // The TimeScaleBasePrius the config's time scale references (by config offset) point to: their bytes as MSM2 has
    // them (TimeScale +0x40, Duration +0x44, DurationUnits +0x48; a TimeScaleRampedPrius's BlendIn / BlendOut duration
    // and exponent +0x58..+0x64) and the reference's name hash.
    struct TimeScaleRef {
        uint32_t offset = 0, name = 0;
        bool ramped = false;
        std::array<uint8_t, 0x68> prius{};
    };
    std::vector<TimeScaleRef> timeScales;
};
void loadThreatTuning(const std::string& path, ThreatTuning& out);

// The MSM2 enemy whose DifficultyModConfig a GTA attacker takes.
enum class ThreatClass : uint8_t { Melee, Pistol, Rifle, Sniper, Shotgun };

// One attack the GTA side posts (MSM2's bot calls).
struct ThreatOp {
    enum class Kind : uint8_t { Register, End, Hit } kind;
    int attacker = 0;              // the GTA ped (its handle is the record's attacker handle)
    ThreatClass cls = ThreatClass::Melee;
    bool ranged = false;
    float timeToImpact = -1.0f;    // Register: desc +0x5c (-1: the dodge time, as MSM2's gunmen register)
};
// A GTA ped the attack functions may ask about this frame.
struct ThreatActor {
    int handle = 0;
    Vec3 pos{};          // MSM2 space (its chest)
    bool onScreen = false;  // in the camera's view (0x3f9890 / 0x2c6e280)
    ThreatClass cls = ThreatClass::Melee;
};
struct ThreatInput {
    std::vector<ThreatOp> ops;
    std::vector<ThreatActor> actors;
};

struct ThreatOutput {
    bool halo = false;      // HeroSpiderSenseManager +0x3a0: SpiderSenseWarningStartEvent .. the stop message
    bool imminent = false;  // +0x390 > 0: the halo's FX parameter 0x9402b89e = 1 (red)
    uint32_t haloStarts = 0, haloStops = 0, imminentStarts = 0, imminentStops = 0;  // this frame
    struct Ranged {
        int attacker;
        float lead, perfect;  // the warning's time to impact and perfect window at its creation
        uint32_t handle;
    };
    std::vector<Ranged> rangedNew;         // SpiderSenseRangedWarning components created this frame
    std::vector<uint32_t> rangedReleased;  // and released (their handles)
    struct Dodged {
        int attacker;
        uint32_t result;  // 0x1088650: 1 dodged, 2 accurate, 3 perfect
    };
    std::vector<Dodged> dodged;  // this frame (the 0x49d7b75d messages)
    std::vector<int> immune;     // the damage filter: attackers whose damage the hero's Health ignores
    std::vector<int> attacks;    // the live attack records' attackers
    struct Impact {
        int attacker;
        double lead;  // record +0x50 (the impact time) - now; records without one are left out
        bool dodged;  // record +0x8c bit 0
    };
    std::vector<Impact> impacts;
    uint32_t messages = 0;       // posted this frame
    // MSM2's game time scale (the dodge's key 10, 0x108a940 / 0x2db0240): 1 without; GTA's SET_TIME_SCALE.
    float timeScale = 1.0f;
};

class HostThreats {
public:
    // `locked(i)`: the hero's ability lock (IsLocked vf14 0x33cf2b0) index i.
    HostThreats(HostDodge& dodge, const ThreatTuning& tuning, std::function<bool(uint32_t)> locked);
    ~HostThreats();
    // Traversal::threat: the GTA side's posts and peds for the next frame.
    void input(const ThreatInput& in);
    // The hero frame's component batches: the manager's batch A 0x1083e60 (the drain), its update 0x108dde0's attack
    // blocks (the 0x1d00 countdown, 0x108cb90, 0x108b1f0, 0x108c620, the persist window's decision, 0x108ceb0) and
    // HeroSpiderSenseManager's update 0x10f5a60. `zipFrame`: TM +0xb64 (the frame of the last dodge press),
    // `frame`: global 0xc10e708.
    void frame(double now, float dt, uint32_t frame, const Vec3& heroPos, const Vec3& cameraPos, uint32_t zipFrame);
    const ThreatOutput& output() const { return out_; }
    // The dodge decision's reaction (0x1088650) and the HeroDodgeConfig it reads.
    msm2::state::ThreatDodgeEnv& dodgeEnv();
    msm2::state::ThreatTimeScaleEnv& timeScaleEnv();
    const uint8_t* config() const { return tuning_.config.data(); }
    // A record's reaction to the dodge (HostDodge's decision): 1 dodged, 2 accurate, 3 perfect.
    void noteDodge(int attacker, uint32_t result);
    // Time scale key 10 off (0x2db0240(0x9f97420, 10, 0), the dodge manager's Continue).
    void timeScaleOff();
    // Another channel's request of the time scale system (the knock-out's, finisher_feel.h): the smaller scale of the two applies.
    // STAND-IN for the 28-channel resolve 0x2dafaf0.
    // Set after the frame's resolve, at the end of the hero's step (MSM2 resolves last in a frame): the output's scale, the next frame's, has it at once.
    void setExternalTimeScale(float s) {
        external_ = s;
        out_.timeScale = external_ < own_ ? external_ : own_;
    }
    // Leaving MSM2 mode: no records, no halo (HeroDodgeManager / HeroSpiderSenseManager deactivate).
    void reset();

private:
    struct Env;
    struct SenseEnv;
    float external_ = 1.0f;
    float own_ = 1.0f;  // the dodge's own slow motion, before the external scale
    struct TimeScaleEnv;
    HostDodge& dodge_;
    const ThreatTuning& tuning_;
    std::unique_ptr<Env> env_;
    std::unique_ptr<SenseEnv> senseEnv_;
    std::unique_ptr<TimeScaleEnv> timeScaleEnv_;
    // The dodge's time scale (STAND-IN for MSM2's time scale manager 0x2daf1b0 on key 10: the TimeScaleRampedPrius
    // blended in from 1 over BlendInDuration with BlendInExponent, held for Duration, blended out over BlendOutDuration,
    // in real time; cut to 1 when the key goes off, as the recorded game dt shows: dev/spidersense-1 9188-9198).
    struct Slow {
        bool on = false;
        float scale = 1, blendIn = 0, exponent = 1, duration = 0, blendOut = 0, outExponent = 1, t = 0;
    } slow_;
    msm2::state::SpiderSense sense_{};
    ThreatInput in_;
    ThreatOutput out_;
};

}  // namespace msm2host
