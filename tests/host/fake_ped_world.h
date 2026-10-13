// A World of GTA peds on a flat floor for the offline melee tests (takedown_press_host, melee_range_host): the bot host (HostEnemies) takes, places
// and releases the peds here, and the clips it sends them are kept by name.
#pragma once
#include <algorithm>
#include <cmath>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "traversal.h"

namespace msm2host::rig {

struct FakeWorld final : World {
    struct Ped {
        Mat4 m{};
        bool taken = false, released = false, ragdoll = false;
        Vec3 velocity{};
        int hits = 0;
        std::vector<std::string> clips;  // the clips the bot host sent, in order
        std::vector<float> phases;       // the phases it sent the clip (a new play's, then one per frame)
        float maxHeight = 0.0f;          // the highest the ped was placed above its start
        int dropAfter = -1;              // a test's fault: after this many phases were sent another task replaces the clip (Sink::lost) until the clip is played again
        bool dropRepeats = false;        // ... and again after every replay
        bool lost = false;
        int plays = 0;                   // the times the bot host started a clip (a replay of a lost one counts)
    };
    std::map<int, Ped> ped;
    struct Sink final : ClipSink {
        Ped& p;
        explicit Sink(Ped& pd) : p(pd) {}
        void play(const char*, const char* clip, float, float, int, float ph) override { p.clips.push_back(clip), p.phases.push_back(ph); }
        void playBlend(const std::string (&)[3], const std::string (&clips)[3], const float (&)[3], const float (&ph)[3], float, float, int) override {
            if (p.clips.empty() || p.clips.back() != clips[0]) p.clips.push_back(clips[0]);
            p.phases.push_back(ph[0]);
            p.lost = false;
            ++p.plays;
        }
        void setWeights(const float (&)[3]) override {}
        void setTimes(const float (&ph)[3]) override {
            p.phases.push_back(ph[0]);
            if (p.dropAfter >= 0 && (int(p.phases.size()) == p.dropAfter || (p.dropRepeats && int(p.phases.size()) > p.dropAfter))) p.lost = true;
        }
        bool lost() const override { return p.lost; }
        void setRate(float) override {}
        void stop(float) override {}
        bool load(const char*) override { return true; }
    };
    void hitPed(const PedHit& h) override { ++ped[h.entity].hits; }
    void takePed(int p) override { ped[p].taken = true; }
    Mat4 pedMatrix(int p) override { return ped[p].m; }
    void placePed(int p, const Mat4& m) override {
        ped[p].m = m;
        ped[p].maxHeight = std::max(ped[p].maxHeight, m.r[3].y);
    }
    std::unique_ptr<ClipSink> pedClips(int p) override { return std::make_unique<Sink>(ped[p]); }
    bool pedDead(int) override { return false; }
    void releasePed(int p, bool ragdoll, const Vec3& v) override {
        ped[p].released = true;
        ped[p].ragdoll = ragdoll;
        ped[p].velocity = v;
    }
    void pedBotState(int, bool, uint32_t) override {}
    void pedFight(int) override {}
    void gather(Vec3, float, std::vector<Volume>& out) override { out.clear(); }
    bool ray(Vec3 a, Vec3 b, RayHit& hit) override {
        if (!(a.y > 0.0f && b.y <= 0.0f)) return false;
        const float k = a.y / (a.y - b.y);
        hit = {};
        hit.pos = {a.x + (b.x - a.x) * k, 0.0f, a.z + (b.z - a.z) * k};
        hit.normal = {0.0f, 1.0f, 0.0f};
        return true;
    }
    bool sweep(Vec3 a, Vec3 b, float, RayHit& hit) override { return ray(a, b, hit); }
    bool capsuleCast(Vec3, Vec3, float, Vec3, RayHit&) override { return false; }
    void overlap(Vec3, float, std::vector<RayHit>& out) override { out.clear(); }
    Mat4 entityTransform(int) override { return Mat4{}; }
    void spheres(Vec3, float, std::vector<const tsvol::Record*>& out) override { out.clear(); }
};

inline float Dist(const Mat4& a, const Mat4& b) {
    return std::sqrt((a.r[3].x - b.r[3].x) * (a.r[3].x - b.r[3].x) + (a.r[3].z - b.r[3].z) * (a.r[3].z - b.r[3].z));
}

}  // namespace msm2host::rig
