#include "voice.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "natives.h"
#include "shv.h"
#include "world.h"

namespace msm2host {

namespace {

constexpr float kFallVz = -1.0f;
constexpr int kScreamFrames = 11;
constexpr float kScreamHeight = 8.0f;  // Trevor's player threshold (CPlayerInfo, measured 8.0 in every run)
constexpr int kPainFalling = 1;
constexpr float kGruntDrop = 2.7f;
constexpr int kGruntFrames = 2;
constexpr int kPainLanding = 31;
// GTA's speech entity processes a pain request one frame after it is queued; the block waits that long.
constexpr int kRequestFrames = 2;
constexpr float kNearMissRange = 8.0f;
constexpr float kNearMissGap = 1.0f;
constexpr float kNearMissSpeed = 20.0f;
constexpr float kNearMissChance = 0.15f;

}  // namespace

bool painPlaying(int ped) {
    BYTE* e = *reinterpret_cast<BYTE**>(shv::getScriptHandleBaseAddress(ped) + 0x10e0);
    for (int off : {0x240, 0x248, 0x250, 0x258, 0x270})
        if (*reinterpret_cast<void**>(e + off)) return true;
    return false;
}

void Voice::blockPain(int ped, bool block) {
    AUDIO::DISABLE_PED_PAIN_AUDIO(ped, block);
    painBlocked_ = block;
}

void Voice::frame(int ped, const VoiceFrame& f) {
    ++requestAge_;
    if (f.landed && f.traversal && startZ_ - f.z >= kGruntDrop) gruntIn_ = kGruntFrames;
    bool fall = f.airborne && !f.line;
    if (!fall) {
        fallFrames_ = -1;
        fired_ = false;
        startZ_ = f.z;
    } else if (fallFrames_ >= 0) {
        ++fallFrames_;
    } else if (f.vz < kFallVz) {
        fallFrames_ = 0;
    } else {
        startZ_ = f.z;  // rising or at the top: the drop counts from here
    }
    if (fall && !fired_ && fallFrames_ >= kScreamFrames && f.heightAbove > kScreamHeight) {
        if (f.traversal) {
            blockPain(ped, false);
            AUDIO::PLAY_PAIN(ped, kPainFalling, 0, 0);
            requestAge_ = 0;
            ++screams;
            last_ = "scream";
            fired_ = true;
        } else {
            fired_ = !f.skydive;
        }
    }
    if (f.line && !onLine_ && f.traversal) {
        if (painPlaying(ped)) {
            AUDIO::STOP_CURRENT_PLAYING_SPEECH(ped);
            ++stops;
            last_ = "stop_attach";
        }
        blockPain(ped, true);
    }
    onLine_ = f.line;
    if (f.traversal && !painBlocked_ && requestAge_ > kRequestFrames && !painPlaying(ped)) blockPain(ped, true);
    idle(ped);
}

void Voice::idle(int ped) {
    if (gruntIn_ < 0 || gruntIn_-- > 0) return;
    if (painPlaying(ped)) AUDIO::STOP_CURRENT_PLAYING_SPEECH(ped);
    AUDIO::PLAY_PAIN(ped, kPainLanding, 0, 0);
    ++grunts;
    last_ = "grunt";
}

void Voice::entered(int ped) {
    requestAge_ = kRequestFrames + 1;
    if (!painPlaying(ped)) blockPain(ped, true);
}

void Voice::exited(int ped) {
    blockPain(ped, false);
    onLine_ = false;
}

void Voice::nearMiss(int ped, const float* p, const float* v, const std::vector<int>& vehicles) {
    std::map<int, Pass> now;
    for (int veh : vehicles) {
        float gap = vehicleBoxGap(veh, p);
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
            std::rand() / float(RAND_MAX) < kNearMissChance) {
            AUDIO::PLAY_PED_AMBIENT_SPEECH_NATIVE(ped, "NEAR_MISS_VEHICLE", "SPEECH_PARAMS_FORCE", 0);
            ++nearMisses;
            last_ = "near_miss";
        }
        if (passed) pass = Pass{gap, rel, false};
        now[veh] = pass;
    }
    passes_.swap(now);
}

std::string Voice::status() const {
    char buf[160];
    snprintf(buf, sizeof buf, "voice=%s screams=%d stops=%d grunts=%d near_misses=%d pain_blocked=%d", last_.c_str(),
             screams, stops, grunts, nearMisses, painBlocked_);
    return buf;
}

}  // namespace msm2host
