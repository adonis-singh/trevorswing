#include "voice.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "coords.h"
#include "natives.h"

namespace msm2host {

namespace {

// PLAY_PAIN ids (audio damage reasons): 6 falling -> Trevor's HIGH_FALL, 7 super falling -> SUPER_HIGH_FALL
// (WAVELOAD_PAIN_TREVOR), 5 post-fall grunt. Thresholds: GTA's fall task values (gta/NOTES.md "Trevor's voice").
constexpr int kPainFalling = 6, kPainSuperFalling = 7, kPainLand = 5;
constexpr float kScreamAirTime = 0.5f;  // s
constexpr float kScreamDrop = 5.0f;     // m
constexpr float kSuperDrop = 30.0f;     // m
constexpr float kGruntDrop = 3.0f;      // m
constexpr float kNearMissRange = 8.0f;  // m, vehicles tracked for a pass
constexpr float kNearMissGap = 1.0f;    // m, closest distance from Trevor's origin to the vehicle's box
constexpr float kNearMissSpeed = 8.0f;  // m/s relative
constexpr float kNearMissCooldown = 5.0f;  // s

GVec g(const Vector3& v) { return {v.x, v.y, v.z}; }

float boxGap(int veh, GVec p) {
    Vector3 mn{}, mx{};
    MISC::GET_MODEL_DIMENSIONS(ENTITY::GET_ENTITY_MODEL(veh), &mn, &mx);
    GVec l = g(ENTITY::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS(veh, p.x, p.y, p.z));
    float dx = std::fmax(0.0f, std::fmax(mn.x - l.x, l.x - mx.x));
    float dy = std::fmax(0.0f, std::fmax(mn.y - l.y, l.y - mx.y));
    float dz = std::fmax(0.0f, std::fmax(mn.z - l.z, l.z - mx.z));
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

}  // namespace

void Voice::enter(int ped, Vec3 pos) {
    screaming_ = AUDIO::IS_ANY_SPEECH_PLAYING(ped);
    topY_ = pos.y;
    fallTime_ = 0;
    passes_.clear();
    if (screaming_) last_ = "adopted";
}

void Voice::stop(int ped) {
    AUDIO::STOP_CURRENT_PLAYING_SPEECH(ped);
    AUDIO::STOP_CURRENT_PLAYING_AMBIENT_SPEECH(ped);
    screaming_ = false;
    ++stops;
}

void Voice::frame(int ped, const Output& o, Vec3 pos, float dt, const std::vector<int>& vehicles) {
    bool supported = o.line || o.vel.y >= 0;
    float drop = topY_ - pos.y;
    if (!supported) fallTime_ += dt;
    if (screaming_ && (o.line || o.grounded)) {
        stop(ped);
        last_ = o.line ? "stop_attach" : "stop_land";
    }
    if (!screaming_ && !supported && !o.grounded && fallTime_ >= kScreamAirTime && drop >= kScreamDrop) {
        float below = ENTITY::GET_ENTITY_HEIGHT_ABOVE_GROUND(ped);
        bool super = drop + below >= kSuperDrop;
        AUDIO::PLAY_PAIN(ped, super ? kPainSuperFalling : kPainFalling, 0, 0);
        screaming_ = true;
        ++screams;
        last_ = super ? "super_high_fall" : "high_fall";
    }
    if (o.grounded && drop >= kGruntDrop) {
        AUDIO::PLAY_PAIN(ped, kPainLand, 0, 0);
        ++grunts;
        last_ = "land";
    }
    if (supported) {
        topY_ = pos.y;
        fallTime_ = 0;
    }
    nearMiss(ped, pos, o.vel, dt, vehicles);
}

void Voice::nearMiss(int ped, Vec3 pos, Vec3 vel, float dt, const std::vector<int>& vehicles) {
    sinceNearMiss_ += dt;
    GVec p = toGta(pos), v = toGta(vel);
    std::map<int, Pass> now;
    for (int veh : vehicles) {
        float gap = boxGap(veh, p);
        if (gap > kNearMissRange) continue;
        GVec vv = g(ENTITY::GET_ENTITY_VELOCITY(veh));
        float rel = std::hypot(v.x - vv.x, v.y - vv.y, v.z - vv.z);
        Pass pass = passes_.count(veh) ? passes_[veh] : Pass{};
        pass.touched = pass.touched || ENTITY::IS_ENTITY_TOUCHING_ENTITY(ped, veh);
        if (gap < pass.minGap) {
            pass.minGap = gap;
            pass.relSpeed = rel;
        }
        // Closest approach passed: the gap grew again.
        bool passed = gap > pass.minGap + 0.5f;
        if (passed && !pass.touched && pass.minGap < kNearMissGap && pass.relSpeed >= kNearMissSpeed &&
            sinceNearMiss_ >= kNearMissCooldown && !AUDIO::IS_ANY_SPEECH_PLAYING(ped)) {
            AUDIO::PLAY_PED_AMBIENT_SPEECH_NATIVE(ped, "NEAR_MISS_VEHICLE", "SPEECH_PARAMS_FORCE_SHOUTED", 0);
            ++nearMisses;
            sinceNearMiss_ = 0;
            last_ = "near_miss";
        }
        if (passed) pass = Pass{gap, rel, false};
        now[veh] = pass;
    }
    passes_.swap(now);
}

void Voice::exit() {
    screaming_ = false;
    passes_.clear();
}

std::string Voice::status() const {
    char buf[160];
    snprintf(buf, sizeof buf, "voice=%s screams=%d stops=%d grunts=%d near_misses=%d", last_.c_str(), screams, stops,
             grunts, nearMisses);
    return buf;
}

}  // namespace msm2host
