// MSM2's Conduits on the host: the authored rules that turn an actor's events into its sounds (and visual effects,
// which the host does not run). A Conduit maps an event class to filters; a filter's selectors all hold for the event
// (the event's reflected fields, the sender's and the game's globals, constants), so its responses run: kSound posts
// a Wwise event on the actor's sound source, kWWise sets a switch, parameter or state or posts a trigger. A filter
// with ContinueType "Unresponded" ends the event's walk once it responded, in every later Conduit too; "Continue"
// goes on. (dev/claude_audio_peter_swing_launch: PlayerSwingStartEvent posts hero_aud_shared_spiderhero's responses,
// not hero_i30_shared_traversal's later Continue filter's Play_Hero_Traversal_Wind_Swinging_LP.)
// Semantics from the authored data and MSM2's Conduit Sound response 0x29cc9a0 / WWise response 0x29cc5b0
// (docs/re/hero-audio.md); the filter walk 0x29cd590 is not ported: the host's walk is checked against MSM2's
// posts for the same moves (docs/log/claude-audio.md).
#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <random>
#include <span>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "msm2/assets.h"

namespace msm2host {

// A value a selector compares or a response copies. Enum values carry their name; strings known only by their
// Insomniac CRC (msm2::assets::NameHash: clip event fields) carry the CRC.
struct ConduitValue {
    enum class Kind : uint8_t { Number, Text, Crc } kind = Kind::Number;
    double number = 0;
    std::string text;
    uint32_t crc = 0;
    static ConduitValue Num(double v) { return {Kind::Number, v, {}, 0}; }
    static ConduitValue Str(std::string s) { return {Kind::Text, 0, std::move(s), 0}; }
};

// An event as the Conduits see it: its class hash (crc32 of the class name) and its fields by reflected name.
struct ConduitEvent {
    uint32_t cls = 0;
    std::unordered_map<std::string, ConduitValue> fields;
};
// The event object a ported state filled (actor_events.h), by its class's reflected layout.
ConduitEvent DecodeActorEvent(uint32_t cls, const uint8_t* payload);
// A hero graph clip event's fields ({name CRC, value}: f32 bits, integer, string CRC; anim/graph_data.py).
ConduitEvent DecodeClipEvent(uint32_t cls, std::span<const std::pair<uint32_t, uint32_t>> fields);
// The victim's event of a melee impact as ApplySounds 0xaf6ac0 builds it from the clip's SyncedAnimImpactDataHero payload ({name CRC, value}: enums as the
// CRC of their name): by ImpactTool an ImpactPunchEvent (UsesLeftHand for igLoc_handCenter_L, UsesRightHand for _R), an ImpactKickEvent (UsesLeftFoot for
// igLoc_toe_l / LF_foot_rear_helper, UsesRightFoot for igLoc_toe_r / RT_foot_rear_helper) or an ImpactMeleeEquipableItemEvent (ItemName: none for Peter's
// moves), with AttackerActorFilterTypes the local hero's, IsDead, EnemyImpactLocation and HeroAttackTypeName: the crc32 of the payload's AudioAttackType
// value (the event's +0x144 = the payload's +0xb4, the nested Dynamic_Enum_Value_Type.EnumValue's stored crc; 0 when the clip names none), which the Conduits
// compare with their constants (UppercutLauncher, SwingKick, DiveCrash, FastKick: the special impact sounds). *level: the ImpactLevel's name (the victim's
// Enemy_Impact_Intensity switch). false: a tool outside the enum (no event). Throws on an enum name outside the payload's enums.
bool ImpactConduitEvent(std::span<const std::pair<uint32_t, uint32_t>> payload, bool dead, ConduitEvent* out, const char** level);
// The victim's DeathEvent (0x2ac85d3a) of a kill by the local hero that is not an active finisher's: DeathType kStandard (the enum 0x4856dead's 0, the
// event's +0x4d0) and DamagerActorFilterTypes the local hero's. enm_aud_shared answers it with ENM_NV_DEATH_MASTER (dev/hitfx-1: frame 11283, a kill by
// Combo_Wall_1's punch, before the impact's own sounds; none at Kill_Heavy_v1's killing impact). The event's sender (the enemy's death) is not read.
ConduitEvent DeathConduitEvent();
// The name of an enum value of a reflected field of an event class the Conduits read.
std::string ConduitEnumName(uint32_t cls, const char* field, int32_t value);

struct ConduitResponse {
    enum class Type : uint8_t { Sound, Switch, Parameter, State, Trigger } type;
    uint32_t id = 0;      // Sound: Wwise event; Switch / State: value; Parameter: game parameter; Trigger: trigger
    uint32_t group = 0;   // Switch / State: group
    float value = 0;      // Parameter
    std::string material; // Sound: the Material switch's value name (empty: none)
    uint32_t locator = 0; // Sound: the sound source locator (NameHash of its name; 0: the source's default)
};

// kFieldSender / kFieldActor / kFieldGlobal values the host answers (the local hero is the sender and the actor).
using ConduitGlobals = std::function<ConduitValue(const std::string& source, const std::string& name)>;

class Conduits {
public:
    Conduits(const msm2::assets::Archives& archives, const std::vector<std::string>& paths, ConduitGlobals globals);
    // The responses MSM2's Conduits give the hero's event, in Conduit, filter and response order. now: seconds, for
    // the filters' cooldowns.
    void respond(const ConduitEvent& e, double now, std::vector<ConduitResponse>& out);
    std::vector<uint32_t> soundEvents() const;
    bool handles(uint32_t cls) const;  // a Conduit has filters for the event class  // every Wwise event a kSound response posts (bank preloading)

private:
    struct Operand {
        enum class Source : uint8_t { Event, Const, Other } source;
        std::string name;  // Event: field; Other: "kFieldSender:<name>" style source and name
        std::string sourceType;
    };
    struct Selector {
        Operand a, b;
        enum class Op : uint8_t { Eq, Neq, Gt, Gte, Lt, Lte, Mabf } op;
    };
    struct Response {
        bool audible;  // kSound / kWWise; the others only count as responding
        ConduitResponse::Type type;
        std::vector<std::pair<std::string, Operand>> fields;  // destination field, source
    };
    struct Filter {
        std::vector<Selector> selectors;
        std::vector<Response> responses;
        bool stopWhenResponded;
        float cooldown;
        double lastFired = -1e30;
    };
    struct Conduit {
        std::unordered_map<uint32_t, std::vector<Filter>> events;
    };
    ConduitValue resolve(const Operand& o, const ConduitEvent& e) const;
    bool holds(const Selector& s, const ConduitEvent& e) const;
    ConduitResponse build(const Response& r, const ConduitEvent& e) const;

    std::vector<Conduit> conduits_;
    mutable std::minstd_rand rng_;  // kMapOpRandRange
    ConduitGlobals globals_;
};

// The hero's Conduits as the host builds them (Hero_SpiderMan.actor's ConduitComponent Mappings in order, then the default suit's audio Conduit: a suit's
// vanity config ConduitOverrideList; MSM2's default suit sets SpiderHero_Vanity DEFAULT) with the globals they read: Peter in free roam (the actor
// "Spider-Man"), no mission or objective, default suit, no symbiote or Anti-Venom abilities, the ground material the callback gives.
std::unique_ptr<Conduits> HeroConduits(const msm2::assets::Archives& archives, std::function<std::string()> groundMaterial);
// The GTA peds' MSM2 enemy (anim/graph_data.py "hunter", enm_kraven_melee.actor): its ConduitComponent Mappings in order, with the actor's and the
// game's globals (its asset, the hero's name and modes). kEnemyConduitsActor is its actor asset.
std::unique_ptr<Conduits> EnemyConduits(const msm2::assets::Archives& archives);
constexpr const char* kEnemyConduitsActor = "characters/enemy/enm_kraven_unarmed/actors/enm_kraven_melee.actor";
// The web shooter's shot (the RB tap's projectile): the Conduits of the shot actor's ConduitComponent, the actor being the weapon config's default ShotAsset
// (configs/equipment/wpn_web_shooter_weapon.config ShotList[0], wpn_web_shooter_projectile.actor: ProjectileFlyingStartEvent -> WPN_gdgt_webShooter_bullet_shoot,
// WebProjectileHitEvent -> WPN_gdgt_webShooter_bullet_impact with the hit's Material, WebShooterSplashZoneEvent -> Wpn_Gdgt_Web_Shooter_Splash and _Burst; dev/rbaudio-1).
// The shot's sound object is its own: sounds sent to it play there (ActorEvent::shot).
std::unique_ptr<Conduits> ShotConduits(const msm2::assets::Archives& archives);

}  // namespace msm2host
