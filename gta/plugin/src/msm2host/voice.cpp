#include "voice.h"

#include <cmath>
#include <cstdio>

#include "natives.h"

namespace msm2host {

namespace {

// GTA's native falls, sessions voice1/voice2 (gta/NOTES.md "Trevor's voice"): ragdoll + line 12 frames into
// 8-15 m drops, none for 6 m, before impact for 20 m and more; the short-drop line ends 25-35 frames after impact;
// a 23-24 frame line 2-4 frames after a 3-6 m landing, none for 2 m. Bounds are midpoints between tested heights.
constexpr float kShortDelay = 0.2f;
constexpr float kShortMin = 7.0f, kShortMax = 17.5f;
constexpr float kLandCut = 0.5f;
constexpr float kGruntMin = 2.5f;
constexpr float kPainUnblock = 1.0f;  // s after landing
// PLAY_PAIN 6 and 7 are silent on Trevor; the WAVELOAD_PAIN_TREVOR contexts play (speech_probe renders).
constexpr const char* kPainVoice = "WAVELOAD_PAIN_TREVOR";
// Fingerprints (voice2): the 10 m and 12 m lines match HIGH_FALL renders best, the 100 m line DEATH_HIGH_MEDIUM
// (whose 0.5-1.2 s renders also fit the 0.8-1.2 s long-drop lines). The landing line matched no render; PLAY_PAIN 3
// (0.28 s) is the closest length to its 0.4 s.
constexpr const char* kShortLine = "HIGH_FALL";
constexpr const char* kLongLine = "DEATH_HIGH_MEDIUM";
constexpr int kGruntPain = 3;
constexpr float kNearMissRange = 8.0f;
constexpr float kNearMissGap = 1.0f;
constexpr float kNearMissSpeed = 8.0f;
constexpr float kNearMissCooldown = 5.0f;

float boxGap(int veh, const float* p) {
    Vector3 mn{}, mx{};
    MISC::GET_MODEL_DIMENSIONS(ENTITY::GET_ENTITY_MODEL(veh), &mn, &mx);
    Vector3 l = ENTITY::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS(veh, p[0], p[1], p[2]);
    float dx = std::fmax(0.0f, std::fmax(mn.x - l.x, l.x - mx.x));
    float dy = std::fmax(0.0f, std::fmax(mn.y - l.y, l.y - mx.y));
    float dz = std::fmax(0.0f, std::fmax(mn.z - l.z, l.z - mx.z));
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

}  // namespace

void Voice::say(int ped, const char* context, const char* why) {
    AUDIO::PLAY_PED_AMBIENT_SPEECH_WITH_VOICE_NATIVE(ped, context, kPainVoice, "SPEECH_PARAMS_FORCE", false);
    speaking_ = fired_ = true;
    cuttable_ = context == kShortLine;
    ++lines;
    last_ = why;
}

void Voice::stop(int ped, const char* why) {
    AUDIO::STOP_CURRENT_PLAYING_SPEECH(ped);
    AUDIO::STOP_CURRENT_PLAYING_AMBIENT_SPEECH(ped);
    speaking_ = false;
    cutIn_ = -1;
    ++stops;
    last_ = why;
}

void Voice::frame(int ped, const VoiceFrame& f, float dt) {
    speaking_ = speaking_ && AUDIO::IS_ANY_SPEECH_PLAYING(ped);
    bool fall = f.airborne && !f.line && f.vz < 0;
    if (!falling_ && fall) {
        falling_ = true;
        fallTime_ = 0;
        fired_ = false;
    }
    if (!fall && !f.landed) {
        falling_ = false;
        startZ_ = f.z;  // support or rise: the next fall starts from here at the earliest
    }
    if (speaking_ && f.line) stop(ped, "stop_attach");
    if (falling_) {
        fallTime_ += dt;
        float drop = startZ_ - (f.z - f.heightAbove);
        if (!fired_ && drop >= kShortMin && drop <= kShortMax && fallTime_ >= kShortDelay) say(ped, kShortLine, "short_drop");
        if (!fired_ && f.traversal && drop > kShortMax && f.heightAbove <= gtaImpactHeight(-f.vz))
            say(ped, kLongLine, "long_drop");
    }
    if (f.landed) {
        float drop = startZ_ - f.z;
        if (speaking_ && cuttable_) cutIn_ = kLandCut;
        else if (f.traversal && !fired_ && drop >= kGruntMin && drop < kShortMin) {
            AUDIO::DISABLE_PED_PAIN_AUDIO(ped, false);
            painBlocked_ = false;
            AUDIO::PLAY_PAIN(ped, kGruntPain, 0, 0);
            ++grunts;
            last_ = "grunt";
        }
        if (painBlocked_) unblockIn_ = kPainUnblock;
        falling_ = false;
        startZ_ = f.z;
    }
    idle(ped, dt);
}

void Voice::idle(int ped, float dt) {
    if (cutIn_ >= 0 && (cutIn_ -= dt) < 0) stop(ped, "stop_land");
    if (unblockIn_ >= 0 && (unblockIn_ -= dt) < 0) {
        AUDIO::DISABLE_PED_PAIN_AUDIO(ped, false);
        painBlocked_ = false;
    }
    sinceNearMiss_ += dt;
}

void Voice::holdReleased(int ped) {
    if (!fired_) return;
    AUDIO::DISABLE_PED_PAIN_AUDIO(ped, true);
    painBlocked_ = true;
}

void Voice::entered(int ped) {
    AUDIO::DISABLE_PED_PAIN_AUDIO(ped, true);
    painBlocked_ = true;
    unblockIn_ = -1;
}

void Voice::exited(int ped) {
    if (fired_ || unblockIn_ >= 0) return;
    AUDIO::DISABLE_PED_PAIN_AUDIO(ped, false);
    painBlocked_ = false;
}

void Voice::nearMiss(int ped, const float* p, const float* v, float, const std::vector<int>& vehicles) {
    std::map<int, Pass> now;
    for (int veh : vehicles) {
        float gap = boxGap(veh, p);
        if (gap > kNearMissRange) continue;
        Vector3 vv = ENTITY::GET_ENTITY_VELOCITY(veh);
        float rel = std::sqrt((v[0] - vv.x) * (v[0] - vv.x) + (v[1] - vv.y) * (v[1] - vv.y) + (v[2] - vv.z) * (v[2] - vv.z));
        Pass pass = passes_.count(veh) ? passes_[veh] : Pass{};
        pass.touched = pass.touched || ENTITY::IS_ENTITY_TOUCHING_ENTITY(ped, veh);
        if (gap < pass.minGap) {
            pass.minGap = gap;
            pass.relSpeed = rel;
        }
        bool passed = gap > pass.minGap + 0.5f;  // closest approach is behind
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

std::string Voice::status() const {
    char buf[160];
    snprintf(buf, sizeof buf, "voice=%s lines=%d stops=%d grunts=%d near_misses=%d", last_.c_str(), lines, stops,
             grunts, nearMisses);
    return buf;
}

}  // namespace msm2host
