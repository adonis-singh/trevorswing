#include "voice.h"

#include <algorithm>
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
// GTA's pain code turns pain type 1 into Say(context, "SPEECH_PARAMS_FORCE", Trevor's pain voice) with the context
// picked from the drop below the root. The host makes that call itself: GTA's skydive state (parachute state 0,
// from drops of about 18 m and more, kept through the traversal) cuts a PLAY_PAIN(ped, 1) scream after one frame
// and neither CLEAR_PED_TASKS nor CLEAR_PED_TASKS_IMMEDIATELY leaves it (pain1, gta/NOTES.md).
constexpr const char* kPainVoice = "WAVELOAD_PAIN_TREVOR";
constexpr float kSuperDrop = 15.0f;
constexpr float kGruntDrop = 2.7f;
constexpr int kGruntFrames = 2;
constexpr int kPainLanding = 31;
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
    if (f.line && !onLine_ && f.traversal) blockPain(ped, true);
    onLine_ = f.line;
    if (f.landed && f.traversal && startZ_ - f.z >= kGruntDrop) gruntIn_ = kGruntFrames;
    bool fall = f.falling && !f.line;
    if (!fall) {
        // GTA's speech watcher stops a scream on the first frame the ped no longer free-falls (web attach, landing,
        // wall, wings); GTA's own screams (GTA mode) are left to it.
        if (fired_ && f.traversal) {
            AUDIO::STOP_CURRENT_PLAYING_SPEECH(ped);
            ++stops;
            last_ = "stop_fall_end";
        }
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
        if (!f.traversal) {
            fired_ = !f.skydive;
        } else {
            const char* line = f.heightAbove >= kSuperDrop ? "SUPER_HIGH_FALL" : "HIGH_FALL";
            AUDIO::PLAY_PED_AMBIENT_SPEECH_WITH_VOICE_NATIVE(ped, line, kPainVoice, "SPEECH_PARAMS_FORCE", false);
            ++screams;
            last_ = line;
            fired_ = true;
        }
    }
    if (f.traversal && !painBlocked_ && !painPlaying(ped)) blockPain(ped, true);
    idle(ped);
}

void Voice::idle(int ped) {
    if (gruntIn_ < 0 || gruntIn_-- > 0) return;
    AUDIO::STOP_CURRENT_PLAYING_SPEECH(ped);
    AUDIO::PLAY_PAIN(ped, kPainLanding, 0, 0);
    ++grunts;
    last_ = "grunt";
}

void Voice::entered(int ped) {
    if (!painPlaying(ped)) blockPain(ped, true);
}

void Voice::exited(int ped) {
    blockPain(ped, false);
    onLine_ = false;
}

void Voice::nearMiss(int ped, const float* p, const float* v, const std::vector<int>& vehicles,
                     const std::vector<int>& touching) {
    std::map<int, Pass> now;
    for (int veh : vehicles) {
        float gap = vehicleBoxGap(veh, p);
        if (gap > kNearMissRange) continue;
        Vector3 vv = ENTITY::GET_ENTITY_VELOCITY(veh);
        float rel = std::sqrt((v[0] - vv.x) * (v[0] - vv.x) + (v[1] - vv.y) * (v[1] - vv.y) + (v[2] - vv.z) * (v[2] - vv.z));
        Pass pass = passes_.count(veh) ? passes_[veh] : Pass{};
        pass.touched = pass.touched || std::find(touching.begin(), touching.end(), veh) != touching.end();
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
