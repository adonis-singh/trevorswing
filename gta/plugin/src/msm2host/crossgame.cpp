#include "crossgame.h"
#include "vehiclepick.h"

#include <algorithm>
#include <cmath>

#include "natives.h"
#include "shv.h"

namespace msm2host {

namespace {
constexpr int kApplyTypeImpulse = 1;  // APPLY_FORCE_TYPE: FORCE 0, IMPULSE 1, EXTERNAL_FORCE 2, EXTERNAL_IMPULSE 3
constexpr float kMinDv = 1.0f;         // m/s into the vehicle before a push counts as an impact
constexpr int kEpisodeGap = 10;        // frames without a push that end a contact episode
// GTA applies about a third of APPLY_FORCE_TO_ENTITY impulses at exactly half (free-fall Mule: 7/20 with time-warp
// scaling, 8/20 without, session halve1; gta/NOTES.md). A whole impulse on the Mule gave 0.32-0.50 or 0.82-1.22
// m/s for the same J and point (cal6-cal9). Split over the impact frame and the next, a halved frame costs a
// quarter of the jolt instead of half.
constexpr int kImpulseFrames = 2;
}  // namespace

// The impact is the first push of a vehicle with the hero going kMinDv or more into it. J is his momentum along the
// contact normal before the step: the mover's slide takes that component away, as GTA's collision took the velocity
// the calibration measured (the loss on the first frame of GTA's stop, sessions cal5-cal11).
namespace {
// The fuse of a weakened struck vehicle: metres above the ground that count as flying and as back down, the time
// before a contact counts, and the time after which it goes off anyway.
constexpr float kFuseAir = 1.5f, kFuseGround = 0.6f;
constexpr int kFuseArmMs = 300, kFuseMs = 8000;
}  // namespace

// A fused vehicle (strike) explodes at its landing: once it has been kFuseAir above the ground, the first contact, or
// its return to the ground, after kFuseArmMs; kFuseMs after the strike whatever happened (a throw that never left
// the ground, a landing in water). A vehicle that left the world is dropped.
void CrossGame::fuseTick() {
    const int now = MISC::GET_GAME_TIMER();
    for (size_t i = 0; i < fuses_.size();) {
        Fuse& f = fuses_[i];
        bool done = !ENTITY::DOES_ENTITY_EXIST(f.vehicle);
        if (!done) {
            const float up = ENTITY::GET_ENTITY_HEIGHT_ABOVE_GROUND(f.vehicle);
            f.flew = f.flew || up > kFuseAir;
            const int age = now - f.struckMs;
            const bool landed = f.flew && age > kFuseArmMs &&
                                (ENTITY::HAS_ENTITY_COLLIDED_WITH_ANYTHING(f.vehicle) || up < kFuseGround);
            if (landed || age > kFuseMs) {
                VEHICLE::EXPLODE_VEHICLE(f.vehicle, true, false);
                ++explosions;
                done = true;
            }
        }
        if (done) fuses_.erase(fuses_.begin() + long(i));
        else ++i;
    }
}

void CrossGame::tick(GVec cmdPrev, GVec pos, const std::vector<GtaWorld::Push>& pushes) {
    fuseTick();
    touching_.clear();
    for (const GtaWorld::Push& p : pushes)
        if (std::find(touching_.begin(), touching_.end(), p.vehicle) == touching_.end()) touching_.push_back(p.vehicle);
    if (episode_) {
        if (std::find(touching_.begin(), touching_.end(), episode_) != touching_.end())
            episodeGap_ = 0;
        else if (++episodeGap_ > kEpisodeGap)
            episode_ = 0;
    }
    for (const GtaWorld::Push& p : pushes) {
        if (p.vehicle == episode_) continue;  // one impulse per impact: resting or sliding against it adds none
        const GVec n{-p.normal.x, -p.normal.y, -p.normal.z};
        const float approach = cmdPrev.x * n.x + cmdPrev.y * n.y + cmdPrev.z * n.z;
        if (approach < kMinDv) continue;
        const int v = p.vehicle;
        GVec j{n.x * approach * kHeroMass, n.y * approach * kHeroMass, n.z * approach * kHeroMass};
        Vector3 off = ENTITY::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS(v, pos.x, pos.y, pos.z);
        lastOffset = {off.x, off.y, off.z};
        GVec part{j.x * gain / kImpulseFrames, j.y * gain / kImpulseFrames, j.z * gain / kImpulseFrames};
        GVec at{off.x * lever, off.y * lever, off.z * lever};
        apply({v, part, at, 0});
        for (int k = 1; k < kImpulseFrames; ++k) kicks_.push_back({v, part, at, k - 1});
        if (back > 0) kicks_.push_back({v, {-j.x * gain * back, -j.y * gain * back, -j.z * gain * back}, at, delay - 1});
        ++impulses;
        episode_ = v;
        episodeGap_ = 0;
        lastVehicle = v;
        lastImpulse = j;
        return;
    }
}

void CrossGame::apply(const Kick& k) {
    // component 0, world-space impulse, entity-local offset, not scaled by mass, no audio, time-warp scaled
    ENTITY::APPLY_FORCE_TO_ENTITY(k.vehicle, kApplyTypeImpulse, k.impulse.x, k.impulse.y, k.impulse.z, k.offset.x,
                                  k.offset.y, k.offset.z, 0, false, true, false, false, true);
}

void CrossGame::frame() {
    for (Kick& k : kicks_)
        if (k.in-- <= 0) apply(k);
    kicks_.erase(std::remove_if(kicks_.begin(), kicks_.end(), [](const Kick& k) { return k.in < 0; }), kicks_.end());
}

namespace {
constexpr float kMaxVelocity = 100.0f;  // m/s: carryMove moves by velocity up to this, by placing the entity beyond it
// A weakened vehicle (GTA's full engine and tank health are 1000; an engine below 400 smokes): struck or thrown, it
// explodes at its landing (fuseTick).
constexpr float kWeakEngine = 400.0f, kWeakTank = 700.0f;
}  // namespace

int CrossGame::aimedVehicle(int hero, GVec eye, GVec dir, bool airborne) {
    int arr[1024];
    const int n = shv::worldGetAllVehicles(arr, 1024);
    const int own = PED::IS_PED_IN_ANY_VEHICLE(hero, false) ? PED::GET_VEHICLE_PED_IS_IN(hero, false) : 0;
    const Vector3 h = ENTITY::GET_ENTITY_COORDS(hero, true);
    std::vector<vehiclepick::Candidate> candidates;
    for (int i = 0; i < n; ++i) {
        if (arr[i] == own) continue;
        const Vector3 p = ENTITY::GET_ENTITY_COORDS(arr[i], true);
        const Hash model = ENTITY::GET_ENTITY_MODEL(arr[i]);
        float half = 0.0f, halfHeight = 0.0f;
        vehicleBox(arr[i], &half, &halfHeight);
        candidates.push_back({arr[i], {p.x, p.y, p.z}, VEHICLE::IS_THIS_MODEL_A_HELI(model) || VEHICLE::IS_THIS_MODEL_A_PLANE(model), half});
    }
    return vehiclepick::pick({h.x, h.y, h.z}, eye, dir, candidates, airborne);
}

bool CrossGame::vehicleBox(int entity, float* half, float* halfHeight) {
    if (!ENTITY::DOES_ENTITY_EXIST(entity) || !ENTITY::IS_ENTITY_A_VEHICLE(entity)) return false;
    Vector3 mn, mx;
    MISC::GET_MODEL_DIMENSIONS(ENTITY::GET_ENTITY_MODEL(entity), &mn, &mx);
    *half = 0.5f * std::fmax(mx.x - mn.x, mx.y - mn.y);
    *halfHeight = 0.5f * (mx.z - mn.z);
    return true;
}

// Weakened before this hit (its health is zeroed after): a failing engine or tank, or on fire.
void CrossGame::fuseIfWeak(int v) {
    const bool weak = VEHICLE::GET_VEHICLE_ENGINE_HEALTH(v) < kWeakEngine || VEHICLE::GET_VEHICLE_PETROL_TANK_HEALTH(v) < kWeakTank ||
                      FIRE::IS_ENTITY_ON_FIRE(v);
    if (weak && std::none_of(fuses_.begin(), fuses_.end(), [&](const Fuse& f) { return f.vehicle == v; }))
        fuses_.push_back({v, MISC::GET_GAME_TIMER()});
}

void CrossGame::carryTake(int entity) {
    if (!ENTITY::DOES_ENTITY_EXIST(entity)) return;
    ENTITY::SET_ENTITY_AS_MISSION_ENTITY(entity, true, true);  // a parked dummy gets its physics
    ENTITY::SET_ENTITY_DYNAMIC(entity, true);
    ENTITY::FREEZE_ENTITY_POSITION(entity, false);
    carried_ = entity;
    carryTurn_ = 0.0f;
}

void CrossGame::carryMove(int entity, GVec to, float dt, float turn) {
    if (!ENTITY::DOES_ENTITY_EXIST(entity) || !(dt > 0.0f)) return;
    const Vector3 p = ENTITY::GET_ENTITY_COORDS(entity, true);
    float vx = (to.x - p.x) / dt, vy = (to.y - p.y) / dt, vz = (to.z - p.z) / dt;
    // [ours] GTA's physics will not move an entity faster than about 150 m/s whatever velocity it is given (live: a helicopter pulled in at the same 150 m/s for 26 frames, the
    // yank's 200 .. 260 m/s lost: docs/log/claude-airgrab.md). Past kMaxVelocity the entity is placed, with the capped velocity along the way, short of its place by that velocity's
    // step: GTA's physics step after the script carries it the rest. Placed on `to` itself it ran a step past it and the next frame's pull fell under the cap: the helicopter moved
    // 1.6 and 4.0 m on alternate frames (agheli-20261022, docs/log/claude-airgrab.md "Lead review").
    const float speed = std::sqrt(vx * vx + vy * vy + vz * vz);
    if (speed > kMaxVelocity) {
        const float k = kMaxVelocity / speed;
        vx *= k, vy *= k, vz *= k;
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(entity, to.x - vx * dt, to.y - vy * dt, to.z - vz * dt, false, false, false);
    }
    ENTITY::SET_ENTITY_VELOCITY(entity, vx, vy, vz);
    ENTITY::SET_ENTITY_ANGULAR_VELOCITY(entity, 0.0f, 0.0f, turn);
    carryTurn_ = turn;
}

void CrossGame::carryLean(int entity, GVec toward, float rate) {
    if (!ENTITY::DOES_ENTITY_EXIST(entity) || rate == 0.0f) return;
    // Rotating about up x toward by a positive angle tips up toward `toward`; GTA's axes are right-handed, so the axis is (-toward.y, toward.x, 0). Added to the angular velocity
    // carryMove set this frame (the turn about up).
    ENTITY::SET_ENTITY_ANGULAR_VELOCITY(entity, -toward.y * rate, toward.x * rate, carryTurn_);
}

void CrossGame::carryThrow(int entity, GVec velocity) {
    carried_ = 0;
    if (!ENTITY::DOES_ENTITY_EXIST(entity)) return;
    if (ENTITY::IS_ENTITY_A_VEHICLE(entity)) {
        fuseIfWeak(entity);
        VEHICLE::SET_VEHICLE_ENGINE_HEALTH(entity, 0.0f);
        VEHICLE::SET_VEHICLE_BODY_HEALTH(entity, 0.0f);
    }
    ENTITY::SET_ENTITY_VELOCITY(entity, velocity.x, velocity.y, velocity.z);
    ++throws;
}

void CrossGame::carryDrop(int entity) {
    if (entity == carried_) carried_ = 0;
}

namespace {
// The strike's reach in front of the hero: a vehicle's body within kStrikeVehicle of the point kStrikeAhead in front of
// him (its model box's nearest point), an object's origin within kStrikeObject. The throw: kThrowSpeed along his facing
// plus kThrowUp, and a tumble. Ours (no MSM2 original).
constexpr float kStrikeAhead = 1.0f, kStrikeVehicle = 1.5f, kStrikeObject = 2.0f;
constexpr float kThrowSpeed = 22.0f, kThrowUp = 9.0f, kThrowSpin = 4.0f;
// A struck vehicle's dents: SET_VEHICLE_DAMAGE's damage and radius, and the spacing of the three along the struck face.
constexpr float kDentDamage = 3500.0f, kDentRadius = 1.4f, kDentStep = 0.6f;
}  // namespace

int CrossGame::strike(int hero, GVec pos, GVec forward) {
    int vehicles = 0;
    const GVec at{pos.x + forward.x * kStrikeAhead, pos.y + forward.y * kStrikeAhead, pos.z};
    auto throwIt = [&](int e) {
        ENTITY::SET_ENTITY_DYNAMIC(e, true);
        ENTITY::FREEZE_ENTITY_POSITION(e, false);
        ENTITY::SET_ENTITY_VELOCITY(e, forward.x * kThrowSpeed, forward.y * kThrowSpeed, kThrowUp);
        ENTITY::SET_ENTITY_ANGULAR_VELOCITY(e, forward.y * kThrowSpin, -forward.x * kThrowSpin, 0.0f);
        ++strikes;
    };
    int arr[1024];
    int n = shv::worldGetAllVehicles(arr, 1024);
    for (int i = 0; i < n; ++i) {
        const int v = arr[i];
        // The strike point in the vehicle's frame against its model box.
        const Vector3 l = ENTITY::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS(v, at.x, at.y, at.z);
        Vector3 mn, mx;
        MISC::GET_MODEL_DIMENSIONS(ENTITY::GET_ENTITY_MODEL(v), &mn, &mx);
        const float dx = std::fmax(std::fmax(mn.x - l.x, 0.0f), l.x - mx.x);
        const float dy = std::fmax(std::fmax(mn.y - l.y, 0.0f), l.y - mx.y);
        const float dz = std::fmax(std::fmax(mn.z - l.z, 0.0f), l.z - mx.z);
        if (std::sqrt(dx * dx + dy * dy + dz * dz) > kStrikeVehicle) continue;
        ENTITY::SET_ENTITY_AS_MISSION_ENTITY(v, true, true);  // a parked dummy gets its physics
        fuseIfWeak(v);
        // The contact: the strike point brought onto the body's box, and the face it is on (the larger way out of
        // the box: a side, the front or the rear).
        const float cx = std::fmin(std::fmax(l.x, mn.x), mx.x), cy = std::fmin(std::fmax(l.y, mn.y), mx.y),
                    cz = std::fmin(std::fmax(l.z, mn.z), mx.z);
        const float outX = std::fmax(mn.x - l.x, l.x - mx.x), outY = std::fmax(mn.y - l.y, l.y - mx.y);
        const bool side = outX >= outY, left = l.x < 0.0f, front = l.y > 0.0f;
        // The body caves in along that face (three dents kDentStep apart), its glass breaks and the nearest door,
        // the hood or the boot comes off. Windows: 0 / 1 front left / right, 2 / 3 rear, 6 windscreen, 7 rear screen;
        // doors: 0 / 1 front, 2 / 3 rear, 4 hood, 5 boot.
        for (int k = -1; k <= 1; ++k)
            VEHICLE::SET_VEHICLE_DAMAGE(v, cx + (side ? 0.0f : k * kDentStep), cy + (side ? k * kDentStep : 0.0f), cz,
                                        kDentDamage, kDentRadius, true);
        if (side) {
            VEHICLE::SMASH_VEHICLE_WINDOW(v, left ? 0 : 1);
            VEHICLE::SMASH_VEHICLE_WINDOW(v, left ? 2 : 3);
            VEHICLE::SET_VEHICLE_DOOR_BROKEN(v, (front ? 0 : 2) + (left ? 0 : 1), false);
        } else {
            VEHICLE::SMASH_VEHICLE_WINDOW(v, front ? 6 : 7);
            VEHICLE::SET_VEHICLE_DOOR_BROKEN(v, front ? 4 : 5, false);
        }
        VEHICLE::SET_VEHICLE_ENGINE_HEALTH(v, 0.0f);
        VEHICLE::SET_VEHICLE_BODY_HEALTH(v, 0.0f);
        throwIt(v);
        ++vehicles;
    }
    n = shv::worldGetAllObjects(arr, 1024);
    for (int i = 0; i < n; ++i) {
        const int o = arr[i];
        if (ENTITY::IS_ENTITY_ATTACHED(o)) continue;  // a held or worn prop
        const Vector3 p = ENTITY::GET_ENTITY_COORDS(o, true);
        const float dx = p.x - at.x, dy = p.y - at.y, dz = p.z - at.z;
        if (std::sqrt(dx * dx + dy * dy + dz * dz) > kStrikeObject) continue;
        throwIt(o);
    }
    (void)hero;
    return vehicles;
}

}  // namespace msm2host
