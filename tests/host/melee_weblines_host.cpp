// The web lines of a hosted melee move (gta/plugin/src/msm2host/melee_weblines.h) without a game: the hero clip's events read from the install, fired by the
// clip's clock into the ported WebLineEventManager over fake ropes and a fake fight (a hero and one ped, joints answered by a fake World bone).
//   melee_weblines_host <MSM2 install>
//  - decode: Kill_v25's StartWebLineEvents (left hand at frame 4, right at 5 of the clip's 30 fps, igLoc_head of ParticipantType kGuest1) and Stop events (11, 12);
//    Kill_v23's four cine web spawns (AnimSpawnActorEvent of prop_web_1.actor) and the stand-in's stops; a move without the events has none.
//  - run: the frame a line exists from (the first frame whose clock has passed the event), its hand slot and rope kind, its far end (the guest's head joint through
//    FarJoint), its release at the stop event; Kill_v23's stand-in lines (rope from a hand to the guest's chest, the spawns alternating hands); the component's
//    end stops the lines; before the component exists the events draw nothing; a move without the events draws nothing.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "melee_weblines.h"
#include "msm2/assets.h"

using namespace msm2host;
namespace wl = msm2::webline;

namespace {

int fails = 0;
void Check(bool ok, const std::string& what) {
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
    fails += !ok;
}

constexpr float kDt = 1.0f / 60.0f;
constexpr uint32_t kHero = 1, kPed = 2;
const std::string kDir = "characters/hero/hero_spiderman/animations/";

struct FakeFight final : MeleeWebFight {
    Mat4 ped{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0.0f, 0.0f, 2.0f, 1}}};
    uint32_t heroHandle() override { return kHero; }
    bool actor(uint32_t h, Mat4* m, float* c) override {
        if (h == kPed) *m = ped;
        else if (h == kHero) *m = Mat4{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
        else return false;
        *c = 0.9f;
        return true;
    }
    bool bone(uint32_t h, uint32_t joint, Vec3* p) override {
        if (h != kPed) return false;
        if (joint == msm2::assets::NameHash("igLoc_head")) return *p = {ped.r[3].x, 1.6f, ped.r[3].z}, true;
        if (joint == msm2::assets::NameHash("igLoc_chest")) return *p = {ped.r[3].x, 1.3f, ped.r[3].z}, true;
        return false;
    }
};

// The hero's rope manager as far as the lines read it: ropes by handle with the fields the lines look at.
struct FakeRopes final : KickWebWorld {
    struct Held {
        std::unique_ptr<wl::Rope> rope;
        int slot = 0, kind = 0;
        bool released = false;
        uint32_t jointEntity = 0, joint = 0;
        bool farEntity = false;
    };
    std::map<uint32_t, Held> ropes;
    uint32_t next = 1;
    bool Ray(const Vec3&, const Vec3&, Vec3*) override { return false; }
    bool Acquire(uint32_t* h, int32_t kind, int32_t slot, uint64_t, uint32_t user, uint32_t f984) override {
        Held& r = ropes[next];
        r.rope = std::make_unique<wl::Rope>();
        std::memset(r.rope.get(), 0, sizeof(wl::Rope));
        r.rope->user = user;
        r.rope->f984 = f984;
        r.rope->flags = 1;
        r.slot = slot;
        r.kind = kind;
        *h = next++;
        return true;
    }
    wl::Rope* Lookup(uint32_t h) override {
        const auto it = ropes.find(h);
        return it == ropes.end() ? nullptr : it->second.rope.get();
    }
    void FarPoint(uint32_t, const Vec3&) override {}
    void FarEntity(uint32_t h, uint32_t e, const Vec3&, bool) override {
        Held& r = ropes.at(h);
        r.rope->far_entity = e;
        r.farEntity = true;
    }
    void FarJoint(uint32_t h, uint32_t e, uint32_t j) override {
        Held& r = ropes.at(h);
        r.rope->far_entity = e;
        r.jointEntity = e;
        r.joint = j;
    }
    void Release(uint32_t* h, bool, bool keep) override {
        if (*h == 0) return;
        ropes.at(*h).released = true;
        if (!keep) *h = 0;
    }
    void TakeDelayed(uint32_t*, uint32_t*) override {}
    bool EntityPos(uint32_t, Vec3*) override { return false; }
};

struct Frame {
    int held;      // lines holding a rope (state 1)
    int dying;     // released lines (state 2)
};

struct Run {
    std::vector<Frame> frames;
    int firstHeld = -1;
    int maxHeld = 0;
    std::vector<std::pair<int, int>> starts;  // (frame, slot) of each acquire, in order
    uint32_t skipped = 0;
};

// The clip's whole length through the component: start() before the first frame unless live is false.
Run Play(const msm2::assets::Archives& archives, const std::string& clip, FakeFight& fight, FakeRopes& ropes, bool live, bool endAt = false, int endFrame = 0) {
    const std::vector<uint8_t> asset = archives.Extract(kDir + clip + ".animclip");
    const msm2::assets::Dat1 dat(asset);
    const float duration = msm2::assets::ClipDuration(dat);
    HostMeleeWebLines w;
    MeleeWebFrame f{0, Mat4{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}}, &fight, &ropes};
    if (live) w.start(f, {kPed, 0}, 1);
    w.setEvents(MeleeWebEventsOf(asset));
    Run r;
    size_t seen = 0;
    const int frames = int(std::ceil((duration + 2.5f) / kDt));
    for (int fr = 0; fr < frames; ++fr) {
        f.frame = uint32_t(fr);
        if (endAt && fr == endFrame) w.end(f);
        w.frame(f, true, float(fr) * kDt);
        w.lineBatch(f, kDt);
        Frame x{0, 0};
        for (const wl::WebShooterLine* l : w.lineList()) (l->state == 1 ? x.held : x.dying)++;
        r.frames.push_back(x);
        r.maxHeld = std::max(r.maxHeld, x.held);
        if (x.held && r.firstHeld < 0) r.firstHeld = fr;
        while (seen < ropes.ropes.size()) {
            auto it = ropes.ropes.begin();
            std::advance(it, long(seen++));
            r.starts.emplace_back(fr, it->second.slot);
        }
    }
    r.skipped = w.skipped();
    return r;
}

int FrameOf(float time) { return int(std::ceil(time / kDt - 1e-3f)); }
bool Near(float a, float b, float eps = 2e-3f) { return std::fabs(a - b) <= eps; }

void Decode(const msm2::assets::Archives& archives) {
    {
        const auto ev = MeleeWebEventsOf(archives.Extract(kDir + "combat/aggro_kill_v25_spiderman.animclip"));
        // 30 fps clip: the events sit on frames 4, 5 (starts) and 11, 12 (stops).
        const float want[4] = {4 / 30.0f, 5 / 30.0f, 11 / 30.0f, 12 / 30.0f};
        bool ok = ev.size() == 4;
        for (size_t i = 0; ok && i < 4; ++i) ok = Near(ev[i].time, want[i]) && ev[i].start == (i < 2) && ev[i].hosted && !ev[i].cine;
        Check(ok, "Kill_v25: two starts (0.133, 0.167 s) and two stops (0.367, 0.400 s), all hosted");
        if (ok) {
            Check(ev[0].line.hand == 2 && ev[1].line.hand == 1, "Kill_v25: the left hand starts first, then the right (HandType kLeftHand 2, kRightHand 1)");
            Check(ev[0].line.location_type == msm2::webline::kLocationLocator && ev[0].line.index == 1 &&
                      ev[0].line.joint == msm2::assets::NameHash("igLoc_head") && ev[0].line.attached == 0,
                  "Kill_v25: WebLineLocationLocator igLoc_head of ParticipantType kGuest1");
            Check(ev[2].line.hand == 2 && ev[3].line.hand == 1, "Kill_v25: the stops name the same hands");
        }
    }
    {
        const auto ev = MeleeWebEventsOf(archives.Extract(kDir + "combat/kill_v23_spiderman.animclip"));
        const float spawn[4] = {0.523f, 0.553f, 1.556f, 1.562f};  // AnimSpawnActorEvent, DriverName Kill_v23_01 .. 04
        std::vector<float> starts, stops;
        bool cine = true, hosted = true;
        for (const MeleeWebEvent& e : ev) {
            (e.start ? starts : stops).push_back(e.time);
            cine = cine && e.cine;
            hosted = hosted && e.hosted;
        }
        bool ok = starts.size() == 4 && stops.size() == 4;
        for (size_t i = 0; ok && i < 4; ++i) ok = Near(starts[i], spawn[i]) && std::fabs(*std::min_element(stops.begin(), stops.end()) - (spawn[0] + kCineWebSeconds)) < 3e-3f;
        Check(ok && cine && hosted, "Kill_v23: four cine web spawns (0.523, 0.553, 1.556, 1.562 s) with the stand-in's four stops (no StartWebLineEvent in the clip)");
        Check(ev.size() == 8 && ev[0].line.hand == 1 && ev[1].line.hand == 2, "Kill_v23: the spawns alternate right and left hand");
    }
    Check(MeleeWebEventsOf(archives.Extract(kDir + "combat/aggro_kill_popup_spinkick_spiderman.animclip")).empty(), "Kill_v11's hero clip (spin kick) has no web line events");
    Check(MeleeWebEventsOf(archives.Extract(kDir + "aggro_melee_killhit_webkick_spiderman.animclip")).size() == 4,
          "Kill_Air_To_Ground_v1's hero clip: two cine web spawns (prop_web_1, prop_web_2) and two stops");
}

void RunChecks(const msm2::assets::Archives& archives) {
    {
        FakeFight fight;
        FakeRopes ropes;
        const Run r = Play(archives, "combat/aggro_kill_v25_spiderman", fight, ropes, true);
        Check(r.firstHeld == FrameOf(4 / 30.0f), "Kill_v25: the first line exists from the first frame whose clock passed 0.133 s (frame " + std::to_string(r.firstHeld) + ")");
        Check(r.starts.size() == 2 && r.starts[0] == std::make_pair(FrameOf(4 / 30.0f), 0) && r.starts[1] == std::make_pair(FrameOf(5 / 30.0f), 1),
              "Kill_v25: the left hand's rope (slot 0) at frame 8, the right's (slot 1) at frame 10");
        const int stopL = FrameOf(11 / 30.0f), stopR = FrameOf(12 / 30.0f);
        bool shape = true;
        for (int fr = 0; fr < int(r.frames.size()); ++fr) {
            const int want = fr < FrameOf(4 / 30.0f) ? 0 : fr < FrameOf(5 / 30.0f) ? 1 : fr < stopL ? 2 : fr < stopR ? 1 : 0;
            shape = shape && r.frames[size_t(fr)].held == want;
        }
        Check(shape, "Kill_v25: held lines per frame 0, 1 (frames 8-9), 2 (10-21), 1 (22-23), then none");
        bool released = true, far = true;
        for (const auto& [h, held] : ropes.ropes) {
            released = released && held.released;
            far = far && held.kind == 5 && held.jointEntity == kPed && held.joint == msm2::assets::NameHash("igLoc_head");
        }
        Check(released && ropes.ropes.size() == 2, "Kill_v25: both ropes released at their stop events");
        Check(far, "Kill_v25: rope kind 5, the far end the guest's igLoc_head joint (FarJoint)");
        Check(r.frames.back().held == 0 && r.frames.back().dying == 0 && r.skipped == 0, "Kill_v25: the lines die after the release; no event skipped");
        // A released line lives 2 s (WebShooterLine::Stop's timer) before it dies.
        int dyingFrames = 0;
        for (const Frame& x : r.frames) dyingFrames += x.dying > 0;
        Check(dyingFrames >= 118 && dyingFrames <= 130, "Kill_v25: released lines die 2 s after their stop (" + std::to_string(dyingFrames) + " frames with a dying line)");
    }
    {
        FakeFight fight;
        FakeRopes ropes;
        const Run r = Play(archives, "combat/kill_v23_spiderman", fight, ropes, true);
        Check(r.firstHeld == FrameOf(0.523f), "Kill_v23: the first cine web line from frame " + std::to_string(r.firstHeld) + " (the spawn at 0.523 s)");
        Check(r.maxHeld == 2 && r.starts.size() == 4 && r.starts[0].second == 1 && r.starts[1].second == 0 && r.starts[2].second == 1 && r.starts[3].second == 0,
              "Kill_v23: four ropes, two at a time, right hand then left, twice");
        bool far = true;
        for (const auto& [h, held] : ropes.ropes) far = far && held.joint == msm2::assets::NameHash("igLoc_chest") && held.jointEntity == kPed;
        Check(far, "Kill_v23: the stand-in's far end is the guest's chest joint");
        Check(r.frames[size_t(FrameOf(0.553f))].held == 2 && r.frames[size_t(FrameOf(1.5f))].held == 2 && r.frames[size_t(FrameOf(1.6f))].held == 2,
              "Kill_v23: both strands up at 0.553 s, 1.5 s (first pair) and 1.6 s (second pair)");
        Check(r.frames[size_t(FrameOf(2.8f))].held == 0, "Kill_v23: the stand-in's lines are released before the move ends (2.8 s)");
    }
    {
        FakeFight fight;
        FakeRopes ropes;
        const Run r = Play(archives, "combat/aggro_kill_v25_spiderman", fight, ropes, true, true, 15);
        Check(r.frames[14].held == 2 && r.frames[15].held == 0 && r.frames[15].dying == 2 && r.maxHeld == 2,
              "the component's end (frame 15) stops both lines at once");
        bool released = !ropes.ropes.empty();
        for (const auto& [h, held] : ropes.ropes) released = released && held.released;
        Check(released, "the component's end releases the ropes");
    }
    {
        FakeFight fight;
        FakeRopes ropes;
        const Run r = Play(archives, "combat/aggro_kill_v25_spiderman", fight, ropes, false);
        Check(r.maxHeld == 0 && ropes.ropes.empty(), "no component (no melee move started): the events draw nothing");
    }
    {
        FakeFight fight;
        FakeRopes ropes;
        const Run r = Play(archives, "combat/aggro_kill_popup_spinkick_spiderman", fight, ropes, true);
        Check(r.maxHeld == 0 && ropes.ropes.empty(), "a move without the events (Kill_v11's spin kick) draws no line");
    }
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: melee_weblines_host <MSM2 install>\n");
        return 2;
    }
    const msm2::assets::Archives archives(argv[1]);
    Decode(archives);
    RunChecks(archives);
    std::printf(fails ? "%d FAILED\n" : "all ok\n", fails);
    return fails ? 1 : 0;
}
