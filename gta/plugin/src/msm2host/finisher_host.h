// MSM2's active finisher (Y+B) on the host: the WAMFinisherStateTracker every GTA ped carries (port/finisher, notes in
// docs/re/finisher.md) and the hero's focus bars (Hero::HeroSpiderAssaultManager: AddFocus / SpendFocus 0x10f1ed0), over
// HostWam's peds. The decisions are MSM2's ported code: configure 0xfc3a10 and activate 0xfc3a80 when a ped is first listed,
// the batch update 0xfc3c10 every frame, CanFinish 0xfc4580 (the target pick's TP_Valid 0xfb51d0 and the graph node
// 0xfd7700), CanKill 0xfc4320 (node 0xfd7770), the level 0xfc4500, the damage scale 0xfc4440, and AddFocus for the finisher's
// spend (from MoveStarted 0xfba4f0, -100 x level, flags 10).
//
// Not MSM2 here, named STAND-IN in finisher_host.cpp:
// - The peds' components: a GTA ped has no WAMTarget / Health / Bot component of MSM2's; the host gives the tracker images of
//   them (handles it makes up, the WAMTarget image of HostWam::Actor, a health image from GTA's health), every ped a
//   hostile enemy, no WAMTargetExclude and no blocking behavior (FinishersDuringComboDisabler and
//   ActivityCluePreventFinishersHelper are not identified), the unauthored WAMTargetPrius values of dev/finisher-4's trackers,
//   the standard enemy hit react config's one bar.
// - The reward for a melee hit and a kill (MSM2's 0x1093480 / 0x1093820: the reward kind, the factors) is Energies.MeleeDefault /
//   DefaultKill of the install, flags 0 as dev/finisher-4's hit (frame 4124); a finisher move rewards nothing (Energies.Finisher
//   and MeleeFinisher are 0 in the install). The focus decay (0x10f41f0), the bars' other sources (rage, abilities, perks) and the
//   hero's focus factor (0xbeac40: 1) are not hosted.
// - AddFocus's messages and the damage multiplier / rage / cooldown components have no listener on the host: the events are
//   kept (events()), the values stored.
#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "msm2/finisher.h"
#include "msm2/finisher_config.h"
#include "msm2/wam_user.h"

namespace msm2host {

// The install's finisher values (msm2/finisher_config.h), read once.
struct FinisherInstall {
    msm2::finisher::FinisherDamagePercents percents;  // HeroMeleeConfig.DefaultFinisherDamagePercents
    uint32_t barsRequired;                             // the standard enemy hit react config's ActiveFinisherBarsRequired
    msm2::finisher::LoadedFocusConfig focus;           // HeroSpiderAssaultConfig.Segments
    msm2::finisher::Energies energies;                 // HeroSpiderAssaultConfig.Energies
    msm2::finisher::KillCameraTimeScale killScale;     // the kill camera's slow motion (finisher_feel.h)
};
// The standard enemy's hit react config: ActiveFinisherBarsRequired is not authored there (the class default, 1 bar); a GTA ped is
// an enemy without authored overrides.
inline FinisherInstall loadFinisherInstall(const msm2::assets::Archives& archives) {
    return {msm2::finisher::LoadFinisherDamagePercents(archives),
            msm2::finisher::ActiveFinisherBarsRequired(archives, "configs/baseodhitreactconfig/standardenemyhitreactconfig.config"),
            msm2::finisher::LoadFocusConfig(archives), msm2::finisher::LoadEnergies(archives),
            msm2::finisher::LoadKillCameraTimeScale(archives)};
}

// The anim host (which keeps the install's archives) hands the finisher values out, as TrickAnim does the tricks'.
class FinisherAnim {
public:
    virtual ~FinisherAnim() = default;
    virtual const FinisherInstall& finisherInstall() const = 0;
    // The install's archives (the finisher camera's clips are read from them at run time).
    virtual const msm2::assets::Archives& installArchives() const = 0;
    // The asset ids of the clips the hero graph's current instance resolved (the finisher camera's clips are named after them).
    virtual std::vector<uint64_t> currentHeroClipAssets() const = 0;
};

class HostFinisher final : public msm2::finisher::TrackerEnv,
                           public msm2::finisher::ActivateEnv,
                           public msm2::finisher::FocusEnv {
public:
    explicit HostFinisher(const FinisherInstall& install);

    // A ped as HostWam lists it this frame: `actor` its opaque actor, `wamTarget` its WAMTarget image (0x150 bytes: flags
    // +0x108 are set; the host sets +0x1c and +0x6c), `health` GTA's health (dead at kPedDeadHealth and below).
    struct Ped {
        int id;
        uint64_t actor;
        uint8_t* wamTarget;
        float health;
        bool dead;
    };
    // A new traversal: the peds' trackers forgotten (the hero's focus bars stay, as the manager's component does).
    void reset();
    // Only the focus bars (a fight's start): three bars of the config's size, the first `firstFill` full.
    void resetFocus(float firstFill);
    // The frame: trackers for new peds (configure + activate), the others dropped, then the batch update 0xfc3c10.
    // `engaged` is CombatTracker +0x48 == 3.
    void frame(const std::vector<Ped>& peds, double now, float dt, const msm2::wamuser::HeroWAMUser& user, bool engaged);

    // The ped's tracker (null for the hero or a ped not listed this frame).
    const msm2::finisher::Tracker* trackerOf(uint64_t actor) const;
    msm2::finisher::Focus& focus() { return focus_; }
    const msm2::finisher::Focus& focus() const { return focus_; }
    // HeroWAMUser's SpendFocus(amount) of a move start: AddFocus(amount, 10).
    void spend(float amount);
    // The reward of a connected melee hit (and of the kill it made).
    void reward(bool kill);
    // The decisions the melee manager asks (DamagePacket 0xfb8d00): 0xfc4440 with a tracker, 0xfc4570 (flat damage).
    bool damageScale(uint64_t actor, float* amount);
    bool flatDamage(uint64_t actor);
    bool level(uint64_t actor, uint32_t* level);
    bool locked(uint64_t actor);
    bool canFinish(uint64_t actor, uint32_t bars);

    // AddFocus's messages since the last take (hash, flags +8, payload word +0x138), for the plugin log and the tests.
    struct Event {
        uint32_t hash;
        uint64_t flags;
        uint32_t word;
    };
    std::vector<Event> takeEvents();
    // The values AddFocus handed the components the host does not have.
    float damageMultiplier() const { return damageMultiplier_; }
    float rageMeterMultiplier() const { return rageMeterMultiplier_; }
    float cooldownRate() const { return cooldownRate_; }

    // TrackerEnv (docs in msm2/finisher.h).
    const msm2::finisher::Switches& Globals() override { return switches_; }
    msm2::finisher::Obj Resolve(uint32_t handle) override;
    bool IsHealth(msm2::finisher::Obj) override { return true; }
    uint8_t HealthLocked(msm2::finisher::Obj c) override;
    float HealthMax(msm2::finisher::Obj c) override;
    float HealthNow(msm2::finisher::Obj c) override;
    float HealthFraction(msm2::finisher::Obj c) override;
    float HealthPhase(msm2::finisher::Obj c) override;
    msm2::finisher::Obj ResolveSelf(msm2::finisher::Obj c) override { return c; }
    bool HealthDead(msm2::finisher::Obj c) override;
    uint8_t HealthByte100(msm2::finisher::Obj c) override;
    uint32_t TargetFlagsLow(msm2::finisher::Obj wt) override;
    uint32_t TargetFlagsHigh(msm2::finisher::Obj wt) override;
    uint32_t TargetPartHandle(msm2::finisher::Obj) override { return 0; }
    bool PartHas(msm2::finisher::Obj, int) override { return false; }
    bool BlockingBehavior(msm2::finisher::Actor, bool) override { return false; }
    bool AllowActiveFinishers(msm2::finisher::Actor, uint8_t*) override { return false; }
    bool Hostile(msm2::finisher::Actor, msm2::finisher::Actor) override { return true; }
    bool NearGroundActor(msm2::finisher::Actor) override { return false; }
    msm2::finisher::Obj Comp5ea5b0(msm2::finisher::Actor) override { return nullptr; }
    bool Test4b1010(msm2::finisher::Obj) override { return false; }
    float UserThreshold(const msm2::wamuser::HeroWAMUser&) override { return 0.0f; }
    msm2::finisher::Obj BotWeaponActor(msm2::finisher::Obj) override { return nullptr; }
    msm2::finisher::Obj FindWeaponComponent(msm2::finisher::Obj) override { return nullptr; }
    msm2::finisher::Obj Weapon760810(msm2::finisher::Obj) override { return nullptr; }
    float WeaponPercent(msm2::finisher::Obj) override { return -1.0f; }
    int BotKind(msm2::finisher::Obj) override { return 0; }
    bool BotIsType(msm2::finisher::Obj, int) override { return false; }

    // ActivateEnv.
    uint32_t HandleOf(msm2::finisher::Actor a, uint32_t classRva) override;
    bool HitReactLevel(msm2::finisher::Actor a, uint32_t* level) override;

    // FocusEnv.
    double Clock() override { return now_; }
    double Clock2() override { return now_; }
    const msm2::finisher::FocusConfig& Config() override { return focusView_; }
    bool RageActive() override { return false; }
    bool PerkBonus(float*) override { return false; }
    bool PerkScale(float*) override { return false; }
    float FocusScale() override { return 1.0f; }
    msm2::finisher::Obj ResolveDamageMod(uint32_t handle) override;
    msm2::finisher::Obj CreateDamageMod(uint32_t* handle) override;
    void SetDamageMod(msm2::finisher::Obj, float v) override { damageMultiplier_ = v; }
    void SetRageMeterMultiplier(float v) override { rageMeterMultiplier_ = v; }
    void SetCooldownRate(float v) override { cooldownRate_ = v; }
    bool Engaged() override { return engaged_; }
    msm2::finisher::FocusEvent& Post(uint32_t hash) override;
    void ActorEvent(uint32_t) override {}

private:
    // One ped's components: the tracker, a health image (+0xa0 max, +0xd0 now, +0x100, +0x1a1), a bot image, the WAMTarget
    // image of this frame.
    struct Box {
        alignas(16) msm2::finisher::Tracker tracker;
        alignas(16) uint8_t health[0x200];
        alignas(16) uint8_t bot[0x40];
        uint8_t* wamTarget = nullptr;
        uint32_t index = 0;
        uint64_t actor = 0;
        bool dead = false, listed = false;
    };
    enum : uint32_t { kWamTarget = 1, kHealth = 2, kBot = 3, kTracker = 4, kDamageMod = 5 };
    static uint32_t handle(const Box& b, uint32_t kind) { return 0x30000000u | b.index << 4 | kind; }
    Box* box(uint32_t handle) const;
    const Box* boxOf(uint64_t actor) const;

    FinisherInstall install_;
    msm2::finisher::FocusConfig focusView_{};
    msm2::finisher::Switches switches_{};
    msm2::finisher::Focus focus_{};
    std::unordered_map<int, std::unique_ptr<Box>> boxes_;
    std::unordered_map<uint32_t, Box*> byIndex_;
    uint32_t nextIndex_ = 1;
    Box* activating_ = nullptr;
    double now_ = 0;
    bool engaged_ = false;
    alignas(16) uint8_t damageModImage_[0x80] = {};
    msm2::finisher::FocusEvent scratch_{};
    uint32_t scratchHash_ = 0;
    std::vector<Event> events_;
    float damageMultiplier_ = 1.0f, rageMeterMultiplier_ = 1.0f, cooldownRate_ = 1.0f;
};

}  // namespace msm2host
