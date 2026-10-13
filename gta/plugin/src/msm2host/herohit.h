// GTA's hits on the hosted ped (MSM2 mode), as the DamagePacket fields of MSM2's hit reactions (traversal.h HeroHit).
// GTA keeps the damage: its health and armour, its death (a lethal hit hands the ped to GTA: host.cpp "dead").
//
// The signals, read each hosted frame (docs/log/claude-hitreact.md, the probes of gta5 2026-10-06): the ped's health
// plus armour going down; HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY over the peds and vehicles around him for the attacker;
// HAS_PED_BEEN_DAMAGED_BY_WEAPON for the kind (melee: generic type 1; WEAPON_EXPLOSION; WEAPON_FIRE; WEAPON_RAMMED_BY_CAR
// / WEAPON_RUN_OVER_BY_CAR; any other weapon: a bullet, a sniper rifle's by the attacker's selected weapon group);
// IS_EXPLOSION_IN_AREA bisection for an explosion's centre. The records are cleared after each read
// (CLEAR_ENTITY_LAST_DAMAGE_ENTITY, CLEAR_PED_LAST_WEAPON_DAMAGE). Story mode raises no damage script events (no
// group 1 EVENT_NETWORK_DAMAGE_ENTITY; group 0's 141 carries no data).
// A vehicle that drives into the frozen hosted ped stops against him without hurting him: the host detects the contact
// (the ped within kCarContact of the vehicle's model box, the vehicle closing on him at its last frame's velocity) and
// deals GTA's damage itself (APPLY_DAMAGE_TO_PED, WEAPON_RAMMED_BY_CAR) by carDamage().
#pragma once
#include <optional>
#include <string>
#include <unordered_map>

#include "coords.h"
#include "traversal.h"

namespace msm2host {

class GtaWorld;

// What a hit was in GTA.
struct GtaHit {
    enum class Kind { Melee, Bullet, Sniper, Explosion, Fire, Vehicle, Other } kind = Kind::Other;
    int amount = 0;          // health + armour lost
    int attacker = 0;        // entity (ped or vehicle), 0 none found
    GVec attackerPos{};
    float closing = 0;       // a vehicle's speed toward the ped (m/s)
    bool center = false;     // explosionPos holds the explosion's centre
    GVec explosionPos{};
};

// The mapping table (docs/log/claude-hitreact.md "Mapping").
HeroHit heroHit(const GtaHit& g, GVec pedPos);
// GTA's damage for a vehicle closing at `closing` m/s (GTA's own hits on the unhosted Trevor, herohit.cpp).
int carDamage(float closing);
const char* kindName(GtaHit::Kind k);

class HeroHits {
public:
    // Mode entry: the ped's health and armour now, GTA's damage records cleared.
    void reset(int ped);
    // One hosted frame, before the traversal's step: GTA's damage to the ped since the last frame, the vehicle
    // contacts dealt as damage first.
    // `carried`: the vehicle on the hero's web (0 without), which comes at him by his own pull and is no hit.
    std::optional<GtaHit> frame(int ped, const GtaWorld& world, int carried);
    std::string last;  // the last hit, for the status line and the log

private:
    int health_ = 0;
    std::unordered_map<int, GVec> carVel_;  // nearby vehicles' velocity last frame
    std::unordered_map<int, bool> carTouch_;  // vehicles in contact last frame (one hit per contact)
    // The last explosion within kExplosionReach and the frames since GTA last listed it: a blast is listed for one or
    // two frames (IS_EXPLOSION_IN_AREA, gta5 10-06), its damage can land after that.
    GVec boomAt_{};
    int boomAge_ = -1;  // -1: none within kBoomFrames
};

}  // namespace msm2host
