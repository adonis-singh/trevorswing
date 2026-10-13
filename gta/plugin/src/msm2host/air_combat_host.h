// The air combo's height motion on the host (docs/log/claude-combatfix.md "Round nine"): the hero's air combat helper ([cache+0x228],
// msm2/air_combat_helper.h) and the AirCombatMotion components it adds to the hero and copies to the target (msm2/air_combat_motion.h), with
// the engine's answers they need. Config: the install's configs\hero\hero_air_combat.config, read once. Calls, all MSM2's own states':
//  - HeroStateMeleeAir's processor OnEnter: enterMove (0x10536a0), enterNoTarget (0x1053560); the hit handler 0x1246980: hit (0x10533b0); its
//    OnExit: exit (0x10537b0); vf56: step (0x1053150) and mode ([+0x7c]); the fall driver's OnEnter: heroImage; its vf60: image / endStep (0xfaa7b0, the end phase:
//    the fall eases in over it); its OnExit: release.
//  - frame, once a hero frame after the WAM components and before the states: the system batch 0xfaa310 for the hero's component. The target's
//    copy is updated by its bot's own frame (updateBot), before the bot's states, with the bot's hit pause as "paused"; a component made in
//    a frame is first updated in the next one (the take: the hit at 7927, both components' first update at 7928, the hero's paused).
//  - the bot's BotStateKnockUp: componentOf (the handle at its entry), image (0x29bd7b0), step (0xfaa950).
// [ours] (everything the host answers that MSM2 computes elsewhere):
//  - the step reaches the pair through the manager (round ten): in dev/aircombat-1 and dev/jumptoair-1 the manager's motion for the hero is the clip's travel plus
//    the hero's step, and the guest's lift after a hit is the clip's minus the sum of the steps (0.78 m in the take, 0.98 m without). The host adds the hero's step
//    to the manager's motion (MeleeAirManagerAnswers::AirStep) and moves the driven guest's actor by it before the manager solves (MeleeGuests::syncShift); the
//    exe reads the hero's component for the manager from a place not found (faa950's four direct callers are the bot states and 0x1053150).
//  - the owner of a component (a state's handle, 0x29bd7b0 on params +4 / +0x4c) is "the hero's air driver is live"; the update removes a component
//    whose owner is gone unless its +0xe4 is set (the target's copy has it from the copy on [take acm_update 7928: the hero's 0, the target's 1]).
//  - the target's copy is removed at the hero's exit: in dev/aircombat-1 the hero's component is updated once more at 7939 (ended, end phase) and the
//    target's is gone from that frame on with nothing in the helper's exit calling it. What MSM2 removes it with is not read.
//  - the counters on the ground: the helper's hit and move counts are zeroed by the exit when the mover's ground clock is not below 0 (0x10537b0).
//    The exits of the ground states (melee_synced, the swing kick: VerticalReset) are not hosted; a hero on the ground at a frame's start
//    has them zeroed here instead.
//  - the config's WAM selectors (0xfbd800): read from the same file here; the tag names are the enum 0x2647efd (data/re/enums.tsv).
//  - the engine's handles are counted here; the target's component belongs to a ped that has a bot (the character component), none otherwise.
#pragma once
#include <array>
#include <cstdint>
#include <cstring>
#include <functional>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

#include "msm2/air_combat_config.h"
#include "msm2/air_combat_helper.h"
#include "msm2/air_combat_motion.h"
#include "msm2/assets.h"
#include "msm2/wam_graph.h"
#include "wam.h"

namespace msm2host {

class AirCombatHost final : private msm2::AirCombatHelperEnv {
public:
    static constexpr const char* kConfigPath = "configs/hero/hero_air_combat.config";

    AirCombatHost(const msm2::assets::Archives& archives, HostWam& wam) : wam_(wam) {
        const msm2::assets::Config file = msm2::assets::LoadConfig(archives, kConfigPath);
        if (file.type != "HeroAirCombatConfig") throw std::runtime_error("AirCombatHost: unexpected config type");
        config_ = msm2::AirCombatConfigFromNode(file.content);
        selectors_ = Selectors(file.content);
        if (selectors_.size() != config_.moves.size()) throw std::logic_error("AirCombatHost: selectors and entries differ");
        reset();
    }

    // A new traversal: no component, the helper as the constructor leaves it.
    void reset() {
        comps_.clear(), byPed_.clear();
        helper_ = {};
        Put32(helper_.data() + 0x1c, kHelperHandle);
        Put32(helper_.data() + 0x70, 0x80000000u), Put32(helper_.data() + 0x74, 0xffffffffu);  // dev/aircombat-1's first call
        Put32(helper_.data() + 0x78, 1);                                                         // the builder runs only above 0 (1 whenever it ran)
        hero_ = 0;
        ownerAlive_ = false;
    }

    // Who is asked about peds: true for a ped with a bot (the character component 0xad6ec60 is the bot's).
    void setBotExists(std::function<bool(int)> f) { botExists_ = std::move(f); }

    // The hero frame's start (after the WAM components, before the states): the hero's component is updated (the system batch). dt: the hero's
    // frame time; ownerAlive: his air driver is live; paused: his hit pause runs. A hero whose mover's ground clock (+0x6dc) is above 0 has the
    // helper's counts zeroed [ours: the ground states' exit].
    void frame(float dt, bool ownerAlive, bool paused, float terminal, const uint8_t* mover) {
        ++frame_;
        ownerAlive_ = ownerAlive;
        view(terminal, mover);
        if (MoverField6dc() > 0.0f) std::memset(helper_.data() + 0x68, 0, 8), std::memset(helper_.data() + 0x7c, 0, 8);
        for (auto it = byPed_.begin(); it != byPed_.end();)  // a ped whose bot is gone
            it = botExists_ && !botExists_(it->first) ? (comps_.erase(it->second), byPed_.erase(it)) : std::next(it);
        if (hero_) update(hero_, dt, paused, true);
    }
    // The hero's view at a call (the fall speed 0xf2fd50 reads, the mover's ground clock and height).
    void view(float terminal, const uint8_t* mover) { terminal_ = terminal, mover_ = mover; }

    // ---- the hero's states ----
    void hit(uint32_t move, uint32_t target, uint32_t owner) { msm2::AirCombatHit(helper_.data(), move, target, owner, 0, *this); }  // 0x10533b0
    void enterMove(uint32_t move) { msm2::AirCombatEnterB(helper_.data(), move, *this); }                                              // 0x10536a0
    void enterNoTarget(uint32_t self, bool notTargetless) { msm2::AirCombatEnterA(helper_.data(), self, notTargetless, *this); }       // 0x1053560
    void exit() {                                                                                                                      // 0x10537b0
        msm2::AirCombatExit(helper_.data(), *this);
        for (const auto& [ped, handle] : byPed_) comps_.erase(handle);  // [ours]
        byPed_.clear();
    }
    float step() { return msm2::AirCombatStep(helper_.data(), *this); }                          // 0x1053150
    int32_t mode() const { int32_t v; std::memcpy(&v, helper_.data() + 0x7c, 4); return v; }  // [+0x7c]
    // The hero's component (null without), for the fall driver's enter; and 0x29bd730 on a handle the fall driver held.
    uint8_t* heroImage() { return image(hero_); }
    void release(uint32_t handle) { erase(handle); }
    uint32_t heroHandle() const { return hero_; }

    // ---- the bots ----
    uint32_t componentOf(int ped) const {
        const auto it = byPed_.find(ped);
        return it == byPed_.end() ? 0 : it->second;
    }
    uint8_t* image(uint32_t handle) {
        const auto it = handle ? comps_.find(handle) : comps_.end();
        return it == comps_.end() ? nullptr : it->second.b.data();
    }
    bool step(uint32_t handle, float* dy) {  // 0x29bd7b0 and the getter 0xfaa950
        const uint8_t* c = image(handle);
        if (!c) return false;
        *dy = msm2::AirCombatMotionStep(c);
        return true;
    }
    // 0xfaa7b0 on the component the fall driver kept: the end phase's step (false: none, the fall's own).
    bool endStep(uint32_t handle, float gravity, float speed, float dt, float* out) {
        const uint8_t* c = image(handle);
        if (!c) return false;
        CompEnv env(*this, false, true);
        return msm2::AirCombatMotionEndStep(c, out, gravity, speed, dt, env);
    }
    // The bot's frame start: its component's update (the system batch), before its states read the step.
    void updateBot(int ped, float dt, bool paused) {
        const uint32_t handle = componentOf(ped);
        if (handle) update(handle, dt, paused, false);
    }
    size_t componentCount() const { return comps_.size(); }
    const uint8_t* helperImage() const { return helper_.data(); }  // a test reads the picks (+0x70 / +0x74) and the counts (+0x68 / +0x6c)

private:
    static constexpr uint32_t kHelperHandle = 0x5001;
    struct Comp {
        std::array<uint8_t, 0xf0> b{};
        int ped = -1;       // the bot's ped, -1 the hero's
        uint32_t born = 0;  // the frame it was made in
    };
    struct Selector {  // 0xfbd800's WAMAttack: +0x2c the action name hash (0 any), +0x30 the mode, +0x38 the tags, +0x60 their count
        uint32_t action = 0;
        int32_t mode = 0;
        uint64_t mask = 0;
        uint32_t tags = 0;
    };

    static void Put32(uint8_t* p, uint32_t v) { std::memcpy(p, &v, 4); }
    static uint32_t Get32(const uint8_t* p) {
        uint32_t v;
        std::memcpy(&v, p, 4);
        return v;
    }

    // The enum 0x2647efd (WAMSelectorTag) and 0x3469ab9f (the filter's mode).
    static uint32_t TagIndex(const std::string& name) {
        static const char* const kTags[] = {"kActiveFinisher", "kAirToGround", "kAirCombo", "kComboEnder", "kGroundCombo", "kIntoCollision", "kOffWall", "kPerch",
                                            "kPointLaunch", "kPopUp", "kStealth", "kSwingKick", "kTraversalStrike", "kWebStrike", "kSymbioteBased", "kSlottedAbility",
                                            "kVenomBased", "kPerk_BunkerBuster", "kTeamUpAttack", "kIronArmsBased", "kTraversalStrikePerch", "kChainedParryAttack",
                                            "kGenericTakedown", "kRageBased", "kYankTowardFollowUp", "kSprint", "kMegaVenomBlast", "kWallThrash", "kUsesHeldBot",
                                            "kDropsHeldBot", "kStunCombo", "kParryComboEligible", "kRageKillingBlow", "kCustomBossCombo", "kAllowMeleeSpam"};
        for (uint32_t i = 0; i < sizeof kTags / sizeof *kTags; ++i)
            if (name == kTags[i]) return i;
        throw std::runtime_error("AirCombatHost: unknown selector tag " + name);
    }
    static int32_t FilterMode(const std::string& name) {
        static const char* const kModes[] = {"kAnyMatch", "kAllMatch", "kExcludeAnyMatch", "kExcludeAllMatch"};
        for (int32_t i = 0; i < 4; ++i)
            if (name == kModes[i]) return i;
        throw std::runtime_error("AirCombatHost: unknown tag filter " + name);
    }
    // MoveMotionData[i].Move.Obj.WAM, per entry (no WAM: the default selector, which takes every move).
    static std::vector<Selector> Selectors(const msm2::assets::ConfigNode& content) {
        std::vector<Selector> out;
        const msm2::assets::ConfigNode* rows = content.find("MoveMotionData");
        if (!rows) return out;
        for (const msm2::assets::ConfigNode& row : rows->items) {
            Selector s;
            const auto* move = row.find("Move");
            const auto* obj = move ? move->find("Obj") : nullptr;
            const auto* wam = obj ? obj->find("WAM") : nullptr;
            if (wam) {
                if (const auto* a = wam->find("ActionName"); a && !a->text.empty()) s.action = msm2::wam::Crc32Name(a->text);
                if (const auto* m = wam->find("TagFilterType")) s.mode = FilterMode(m->text);
                const auto* tags = wam->find("Tags");
                const auto* list = tags ? tags->find("Tags") : nullptr;
                if (list)
                    for (const msm2::assets::ConfigNode& t : list->items) s.mask |= uint64_t(1) << TagIndex(t.text), ++s.tags;
            }
            out.push_back(s);
        }
        return out;
    }

    bool Matches(const msm2::wam::WamMove& m, const Selector& s) const {  // 0xfbd800
        if (s.action != 0 && s.action != Get32(m.def + 0x34)) return false;
        const uint64_t have = m.selector & s.mask;
        if (s.tags == 0) return true;
        switch (s.mode) {
            case 0: return have != 0;
            case 1: return have == s.mask;
            case 2: return have == 0;
            case 3: return have != s.mask;
            default: return false;
        }
    }

    struct CompEnv final : msm2::AirCombatMotionEnv {
        AirCombatHost& o;
        bool paused, hero, removed = false;
        CompEnv(AirCombatHost& host, bool p, bool h) : o(host), paused(p), hero(h) {}
        bool OwnerAlive() override { return o.ownerAlive_; }
        bool ActorPaused() override { return paused; }
        bool NoDown() override { return false; }  // 0x3eeea0 was asked 204 times in dev/aircombat-1 and never said yes
        bool HasMover() override { return hero; }
        float MoverHeight() override {
            float h = 0.0f;
            if (hero && o.mover_) std::memcpy(&h, o.mover_ + 0x6e0, 4);
            return h;
        }
        void Remove() override { removed = true; }
    };
    void update(uint32_t handle, float dt, bool paused, bool hero) {
        const auto it = comps_.find(handle);
        if (it == comps_.end() || it->second.born == frame_) return;
        CompEnv env(*this, paused, hero);
        msm2::AirCombatMotionUpdate(it->second.b.data(), dt, env);
        if (env.removed) erase(handle);
    }
    void erase(uint32_t handle) {
        const auto it = comps_.find(handle);
        if (it == comps_.end()) return;
        if (it->second.ped >= 0) byPed_.erase(it->second.ped);
        if (handle == hero_) hero_ = 0;
        comps_.erase(it);
    }
    uint32_t make(const uint8_t* params, int ped) {
        const uint32_t handle = ++serial_ * 0x40 + 0x1d;
        Comp& c = comps_[handle];
        c.ped = ped, c.born = frame_;
        msm2::AirCombatMotionInit(c.b.data(), params, ped < 0 ? wam_.heroHandle() : 1u, ped < 0 ? 1u : 0u);
        Put32(c.b.data() + 0x1c, handle);
        return handle;
    }

    // ---- msm2::AirCombatHelperEnv ----
    const msm2::AirCombatConfig* Config() override { return &config_; }
    const std::vector<msm2::AirCombatMoveEntry>* Overrides(uint32_t) override { return nullptr; }  // no object lists entries (helper +0x58 is 0)
    const msm2::AirCombatRecord* Record(uint32_t handle) override {                                  // 0xfbe2c0
        const msm2::wam::WamMove* m = wam_.move(handle);
        if (!m) return nullptr;
        move_ = m;
        rec_ = {m->targets[0], m->targetCount, uint32_t(m->selector), m->def[0x1f2], m->def[0x451]};
        return &rec_;
    }
    bool WamMatches(const msm2::AirCombatRecord&, const msm2::AirCombatMoveEntry& e) override {
        return move_ && Matches(*move_, selectors_[size_t(&e - config_.moves.data())]);
    }
    float HeroFallSpeed() override { return terminal_; }
    void RemoveComponent(uint32_t handle) override { erase(handle); }
    uint32_t AddComponent(const uint8_t* params) override { return hero_ = make(params, -1); }
    bool TargetHasCharacter(uint32_t target) override {
        const int ped = wam_.pedOf(target);
        return ped > 0 && botExists_ && botExists_(ped);
    }
    void CopyToTarget(uint32_t target) override {
        const int ped = wam_.pedOf(target);
        const uint8_t* hero = image(hero_);
        if (!hero || ped <= 0) return;
        uint8_t params[0x90];
        msm2::AirCombatMotionParamsForTarget(params, hero, 1);
        if (const uint32_t old = componentOf(ped)) erase(old);
        const uint32_t handle = make(params, ped);
        comps_[handle].b[0xe4] = 1;  // [take acm_update 7928] the copy's owner is not checked
        byPed_[ped] = handle;
    }
    bool TargetFlags(uint32_t target, uint32_t* f108, uint32_t* f10c) override {
        const uint64_t actor = wam_.actorOf(target);
        const uint8_t* wt = actor ? wam_.wamTargetOf(actor) : nullptr;
        if (!wt) return false;
        std::memcpy(f108, wt + 0x108, 4), std::memcpy(f10c, wt + 0x10c, 4);
        return true;
    }
    bool ComponentStep(uint32_t handle, float* step) override { return this->step(handle, step); }
    void EndComponent(uint32_t handle) override {
        const auto it = comps_.find(handle);
        if (it == comps_.end()) return;
        CompEnv env(*this, false, true);
        msm2::AirCombatMotionEnd(it->second.b.data(), env);
        if (env.removed) erase(handle);
    }
    void ReleaseCurveB(uint32_t handle) override {
        if (uint8_t* c = image(handle)) msm2::AirCombatMotionReleaseB(c);
    }
    void ReleaseTargetCurveB(uint32_t target) override {
        if (uint8_t* c = image(componentOf(wam_.pedOf(target)))) msm2::AirCombatMotionReleaseB(c);
    }
    float MoverField6dc() override {  // [[owner+0xf8]+0x6dc]: the hero's ground clock, below 0 in the air
        float v = 0.0f;
        if (mover_) std::memcpy(&v, mover_ + 0x6dc, 4);
        return v;
    }

    HostWam& wam_;
    msm2::AirCombatConfig config_;
    std::vector<Selector> selectors_;
    std::array<uint8_t, 0x90> helper_{};
    std::map<uint32_t, Comp> comps_;
    std::map<int, uint32_t> byPed_;
    std::function<bool(int)> botExists_;
    uint32_t hero_ = 0, serial_ = 0, frame_ = 0;
    bool ownerAlive_ = false;
    float terminal_ = 50.0f;  // 0xf2fd50 without a tracker: 50
    const uint8_t* mover_ = nullptr;
    const msm2::wam::WamMove* move_ = nullptr;  // the record Record() last found: WamMatches' move
    msm2::AirCombatRecord rec_{};
};

}  // namespace msm2host
