#include "herohit.h"

#include <cmath>
#include <cstdio>

#include "natives.h"
#include "shv.h"
#include "world.h"

namespace msm2host {
namespace {

constexpr Hash kWeaponExplosion = 0x2024F4E8, kWeaponFire = 0xDF8E89EB, kWeaponRammedByCar = 0x07FC7D7A,
               kWeaponRunOverByCar = 0xA36D413E, kGroupSniper = 0xB7BBD827;
constexpr float kAttackerReach = 150.0f;  // m: peds farther than this are not asked about
constexpr float kCarReach = 20.0f;        // m: vehicles tracked for contacts
constexpr float kCarContact = 0.45f;      // m between the ped's position and the vehicle's model box
constexpr float kCarClosingMin = 2.0f;    // m/s: slower contacts are pushes, not hits (GTA's 3.6 m/s hit did nothing)
constexpr int kBoomFrames = 20;  // frames after an explosion its damage still counts as the explosion's
// m: an explosion this close can have hurt the ped (a thrown grenade 2.5 m away took 157; GTA's blasts kill inside
// about 5.5 m); a farther one does not make a sniper's bullet an explosion's (gta5b 10-06, snipewallrun 10206).
constexpr float kBoomReach = 12.0f;
constexpr float kExplosionReach = 30.0f;  // m: the box the explosion's centre is searched in

GVec sub(GVec a, GVec b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
float dot(GVec a, GVec b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
float len(GVec a) { return std::sqrt(dot(a, a)); }
GVec g(Vector3 v) { return {v.x, v.y, v.z}; }

// IS_EXPLOSION_IN_AREA bisection, one axis at a time, inside the box around `at`.
bool explosionCenter(GVec at, GVec* out) {
    float lo[3] = {at.x - kExplosionReach, at.y - kExplosionReach, at.z - kExplosionReach};
    float hi[3] = {at.x + kExplosionReach, at.y + kExplosionReach, at.z + kExplosionReach};
    if (!FIRE::IS_EXPLOSION_IN_AREA(-1, lo[0], lo[1], lo[2], hi[0], hi[1], hi[2])) return false;
    for (int axis = 0; axis < 3; ++axis) {
        for (int i = 0; i < 12; ++i) {
            float l[3] = {lo[0], lo[1], lo[2]}, h[3] = {hi[0], hi[1], hi[2]};
            const float mid = 0.5f * (lo[axis] + hi[axis]);
            h[axis] = mid;
            if (FIRE::IS_EXPLOSION_IN_AREA(-1, l[0], l[1], l[2], h[0], h[1], h[2])) hi[axis] = mid;
            else lo[axis] = mid;
        }
    }
    *out = {0.5f * (lo[0] + hi[0]), 0.5f * (lo[1] + hi[1]), 0.5f * (lo[2] + hi[2])};
    return true;
}

// Distance from `p` (world) to the vehicle's model box.
float boxDistance(int v, GVec p) {
    Vector3 mn, mx;
    MISC::GET_MODEL_DIMENSIONS(ENTITY::GET_ENTITY_MODEL(v), &mn, &mx);
    const Vector3 l = ENTITY::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS(v, p.x, p.y, p.z);
    const float dx = std::fmax(0.0f, std::fmax(mn.x - l.x, l.x - mx.x));
    const float dy = std::fmax(0.0f, std::fmax(mn.y - l.y, l.y - mx.y));
    const float dz = std::fmax(0.0f, std::fmax(mn.z - l.z, l.z - mx.z));
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

}  // namespace

const char* kindName(GtaHit::Kind k) {
    switch (k) {
        case GtaHit::Kind::Melee: return "melee";
        case GtaHit::Kind::Bullet: return "bullet";
        case GtaHit::Kind::Sniper: return "sniper";
        case GtaHit::Kind::Explosion: return "explosion";
        case GtaHit::Kind::Fire: return "fire";
        case GtaHit::Kind::Vehicle: return "vehicle";
        case GtaHit::Kind::Other: return "other";
    }
    return "?";
}

// Packet Type / Category from MSM2's DamageType enum (0xc1e511be). Levels and KnockbackAmounts from MSM2's own enemy
// packets (dev/hitref-3..6): a hunter's punch kMelee / kKnockback 3 / -1; a rifle round kBullet / kTwitch 1 / 15;
// a sniper round kBullet / kKnockdown 5 / 15. Explosions, fire and vehicles are the host's choice (MSM2 recordings of
// them are missing): see docs/log/claude-hitreact.md.
HeroHit heroHit(const GtaHit& g, GVec pedPos) {
    HeroHit h;
    h.amount = float(g.amount);
    h.attacker = g.attacker != 0;
    h.attackerPos = toMsm2(g.attackerPos);
    switch (g.kind) {
        case GtaHit::Kind::Melee: h.type = h.category = 1, h.knockback = 3, h.knockbackAmount = -1.0f; break;
        case GtaHit::Kind::Bullet: h.type = h.category = 2, h.knockback = 1, h.knockbackAmount = 15.0f; break;
        case GtaHit::Kind::Sniper: h.type = h.category = 2, h.knockback = 5, h.knockbackAmount = 15.0f; break;
        case GtaHit::Kind::Explosion: {
            h.type = h.category = 4;  // kExplosion: not in 0x1115bc0's attacker mask, the direction is HitDirection
            h.knockback = 5;  // MSM2's enemy rockets (rocket_fisk_enemy_weapon's explosion): kKnockdown, amount 35
            h.knockbackAmount = 35.0f;
            h.attacker = false;
            if (g.center) {
                const GVec d = sub(pedPos, g.explosionPos);
                const float l = std::hypot(d.x, d.y);
                if (l > 0.0f) h.hitDirection = toMsm2({d.x / l, d.y / l, 0.0f});
            }
            break;
        }
        case GtaHit::Kind::Fire: h.type = h.category = 3, h.knockback = 1, h.knockbackAmount = 15.0f; break;
        case GtaHit::Kind::Vehicle:
            h.type = h.category = 7;  // kKinetic: the direction from the vehicle's position
            h.knockback = g.closing < 6.0f ? 3 : 5;
            break;
        case GtaHit::Kind::Other: h.type = h.category = 6, h.knockback = 0; break;  // kScript: no reaction
    }
    return h;
}

// GTA's own loss (health + armour) of the unhosted Trevor standing on Legion Square's road when a blista driven along it
// hits him at its speed before the contact (gta5 2026-10-06, data/scratch/claude-hitreact/calib.py): 3.6 m/s 0,
// 5.2 m/s 1, 6.6 m/s 27, 7.7 m/s 41, 9.6 m/s 44, 11.6 m/s 35, 13.6 m/s 41, 17.6 m/s 87. Linear between the points,
// the last segment's slope above them, 0 below.
int carDamage(float closing) {
    static constexpr float kV[] = {3.6f, 5.2f, 6.6f, 7.7f, 9.6f, 11.6f, 13.6f, 17.6f};
    static constexpr float kD[] = {0.0f, 1.0f, 27.0f, 41.0f, 44.0f, 35.0f, 41.0f, 87.0f};
    constexpr int n = 8;
    if (closing <= kV[0]) return 0;
    int i = 1;
    while (i < n - 1 && closing > kV[i]) ++i;
    const float t = (closing - kV[i - 1]) / (kV[i] - kV[i - 1]);
    return int(std::lround(kD[i - 1] + t * (kD[i] - kD[i - 1])));
}

void HeroHits::reset(int ped) {
    health_ = ENTITY::GET_ENTITY_HEALTH(ped) + PED::GET_PED_ARMOUR(ped);
    ENTITY::CLEAR_ENTITY_LAST_DAMAGE_ENTITY(ped);
    WEAPON::CLEAR_PED_LAST_WEAPON_DAMAGE(ped);
    carVel_.clear();
    carTouch_.clear();
    boomAge_ = -1;
}

std::optional<GtaHit> HeroHits::frame(int ped, const GtaWorld& world, int carried) {
    const GVec at = g(ENTITY::GET_ENTITY_COORDS(ped, true));
    const GVec pedVel = g(ENTITY::GET_ENTITY_VELOCITY(ped));
    // Vehicle contacts: GTA stops a vehicle against the frozen ped without damage.
    std::optional<GtaHit> car;
    std::unordered_map<int, GVec> vel;
    std::unordered_map<int, bool> touch;
    for (int v : world.vehicles()) {
        const GVec p = g(ENTITY::GET_ENTITY_COORDS(v, true));
        if (len(sub(p, at)) > kCarReach) continue;
        vel[v] = g(ENTITY::GET_ENTITY_VELOCITY(v));
        const bool contact = boxDistance(v, at) <= kCarContact;
        touch[v] = contact;
        if (!contact || carTouch_[v] || !carVel_.count(v) || v == carried) continue;
        GVec toPed = sub(at, p);
        toPed.z = 0;
        const float l = len(toPed);
        if (l <= 0.0f) continue;
        const GVec rel = sub(carVel_[v], pedVel);
        const float closing = dot(rel, {toPed.x / l, toPed.y / l, 0.0f});
        if (closing < kCarClosingMin || (car && car->closing >= closing)) continue;
        car = GtaHit{GtaHit::Kind::Vehicle, 0, v, p, closing, false, {}};
    }
    carVel_ = std::move(vel);
    carTouch_ = std::move(touch);
    if (car) {
        car->amount = carDamage(car->closing);
        if (car->amount > 0) PED::APPLY_DAMAGE_TO_PED(ped, car->amount, false, 0, kWeaponRammedByCar);
    }

    {
        GVec p;
        if (explosionCenter(at, &p) && len(sub(p, at)) <= kBoomReach) boomAt_ = p, boomAge_ = 0;
        else if (boomAge_ >= 0 && ++boomAge_ > kBoomFrames) boomAge_ = -1;
    }
    const int health = ENTITY::GET_ENTITY_HEALTH(ped) + PED::GET_PED_ARMOUR(ped);
    const int lost = health_ - health;
    health_ = health;
    if (car) {
        ENTITY::CLEAR_ENTITY_LAST_DAMAGE_ENTITY(ped);
        WEAPON::CLEAR_PED_LAST_WEAPON_DAMAGE(ped);
        char buf[160];
        snprintf(buf, sizeof buf, "vehicle=%d closing=%.1f damage=%d", car->attacker, car->closing, car->amount);
        last = buf;
        return car;
    }
    if (lost <= 0) return std::nullopt;

    GtaHit hit;
    hit.amount = lost;
    // An explosion within kBoomReach in the last kBoomFrames frames makes the loss an explosion's: ADD_EXPLOSION's
    // blasts damage the ped without a weapon GTA reports (HAS_PED_BEEN_DAMAGED_BY_WEAPON(WEAPON_EXPLOSION) false).
    const bool boom = boomAge_ >= 0;
    const GVec boomAt = boomAt_;
    if (WEAPON::HAS_PED_BEEN_DAMAGED_BY_WEAPON(ped, 0, 1)) hit.kind = GtaHit::Kind::Melee;
    else if (boom || WEAPON::HAS_PED_BEEN_DAMAGED_BY_WEAPON(ped, kWeaponExplosion, 0)) hit.kind = GtaHit::Kind::Explosion;
    else if (WEAPON::HAS_PED_BEEN_DAMAGED_BY_WEAPON(ped, kWeaponFire, 0)) hit.kind = GtaHit::Kind::Fire;
    else if (WEAPON::HAS_PED_BEEN_DAMAGED_BY_WEAPON(ped, kWeaponRammedByCar, 0) ||
             WEAPON::HAS_PED_BEEN_DAMAGED_BY_WEAPON(ped, kWeaponRunOverByCar, 0))
        hit.kind = GtaHit::Kind::Vehicle;
    else if (WEAPON::HAS_PED_BEEN_DAMAGED_BY_WEAPON(ped, 0, 2)) hit.kind = GtaHit::Kind::Bullet;
    // The attacker: the nearest ped or vehicle GTA has as a damager of the ped.
    float best = 1e30f;
    int arr[1024];
    const int peds = shv::worldGetAllPeds(arr, 1024);
    for (int i = 0; i < peds; ++i) {
        if (arr[i] == ped) continue;
        const GVec p = g(ENTITY::GET_ENTITY_COORDS(arr[i], true));
        const float d = len(sub(p, at));
        if (d > kAttackerReach || d >= best || !ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY(ped, arr[i], true)) continue;
        best = d, hit.attacker = arr[i], hit.attackerPos = p;
    }
    for (int v : world.vehicles()) {
        const GVec p = g(ENTITY::GET_ENTITY_COORDS(v, true));
        const float d = len(sub(p, at));
        if (d >= best || !ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY(ped, v, true)) continue;
        best = d, hit.attacker = v, hit.attackerPos = p;
    }
    if (hit.kind == GtaHit::Kind::Bullet && hit.attacker && ENTITY::IS_ENTITY_A_PED(hit.attacker) &&
        WEAPON::GET_WEAPONTYPE_GROUP(WEAPON::GET_SELECTED_PED_WEAPON(hit.attacker)) == kGroupSniper)
        hit.kind = GtaHit::Kind::Sniper;
    if (hit.kind == GtaHit::Kind::Explosion) {
        hit.center = boom;
        hit.explosionPos = boomAt;
    }
    ENTITY::CLEAR_ENTITY_LAST_DAMAGE_ENTITY(ped);
    WEAPON::CLEAR_PED_LAST_WEAPON_DAMAGE(ped);
    char buf[200];
    snprintf(buf, sizeof buf, "%s damage=%d attacker=%d dist=%.1f center=%d", kindName(hit.kind), hit.amount, hit.attacker,
             hit.attacker ? best : 0.0f, hit.center);
    last = buf;
    return hit;
}

}  // namespace msm2host
