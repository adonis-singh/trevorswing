// The web lines of a hosted melee move (gta/plugin/src/msm2host/melee_weblines.h) without a game: the hero clip's events read from the install, fired by the
// clip's clock into the ported WebLineEventManager over fake ropes and a fake fight (a hero and one ped, joints answered by a fake World bone).
//   melee_weblines_host <MSM2 install>
//  - decode: Kill_v25's StartWebLineEvents (left hand at frame 4, right at 5 of the clip's 30 fps, igLoc_head of ParticipantType kGuest1) and Stop events (11, 12);
//    Kill_v23's and Kill_Air_To_Ground_v1's cine web spawns (AnimSpawnActorEvent of prop_web_1 / prop_web_2.actor) and no web line event; a move without the events has none.
//  - run: the frame a line exists from (the first frame whose clock has passed the event), its hand slot and rope kind, its far end (the guest's head joint through
//    FarJoint), its release at the stop event; the component's end stops the lines; before the component exists the events draw nothing; a move without the events
//    draws nothing; Kill_v23 acquires no rope.
//  - the cine webs (cineweb.h) with the hero's and the guest's own clips posed from the install (Peter's rig, the hunter's rig with react_kill_v23_thug): the frames each
//    of Kill_v23's four strands is drawn, its near end against the hero's web joint and its far end against the guest's shoulder or the floor, nothing left after the
//    move; the align on a guest moved away from where the clip has it; Kill_Air_To_Ground_v1's two strands.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "cineweb.h"
#include "melee_weblines.h"
#include "msm2/animgraph.h"
#include "msm2/assets.h"
#include "msm2/pose.h"
#include "msm2/synced_anim.h"
#include "webblanket.h"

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
        if (h == kHero) {  // the hero's own web end joints (WebLineLocationWebEndJoints)
            if (joint == msm2::assets::NameHash("LF_webEnd")) return *p = {0.30f, 1.50f, 0.50f}, true;
            if (joint == msm2::assets::NameHash("RT_webEnd")) return *p = {-0.30f, 1.40f, 0.60f}, true;
            return false;
        }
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
    int heroJointFrames = 0;  // frames HostMeleeWebLines::onHeroJoints answered true
    std::vector<std::pair<int, int>> starts;  // (frame, slot) of each acquire, in order
    uint32_t skipped = 0;
};

// The clip's whole length through the component: start() before the first frame unless live is false.
Run Play(const msm2::assets::Archives& archives, const std::string& clip, FakeFight& fight, FakeRopes& ropes, bool live, bool endAt = false, int endFrame = 0, float deaf = 0.0f) {
    const std::vector<uint8_t> asset = archives.Extract(kDir + clip + ".animclip");
    const msm2::assets::Dat1 dat(asset);
    const float duration = msm2::assets::ClipDuration(dat);
    HostMeleeWebLines w;
    w.deafBefore(deaf);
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
        r.heroJointFrames += w.onHeroJoints();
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
float Apart(const Vec3& a, const Vec3& b);

void Decode(const msm2::assets::Archives& archives) {
    {
        const auto ev = MeleeWebEventsOf(archives.Extract(kDir + "combat/aggro_kill_v25_spiderman.animclip"));
        // 30 fps clip: the events sit on frames 4, 5 (starts) and 11, 12 (stops).
        const float want[4] = {4 / 30.0f, 5 / 30.0f, 11 / 30.0f, 12 / 30.0f};
        bool ok = ev.size() == 4;
        for (size_t i = 0; ok && i < 4; ++i) ok = Near(ev[i].time, want[i]) && ev[i].start == (i < 2) && ev[i].hosted;
        Check(ok, "Kill_v25: two starts (0.133, 0.167 s) and two stops (0.367, 0.400 s), all hosted");
        if (ok) {
            Check(ev[0].line.hand == 2 && ev[1].line.hand == 1, "Kill_v25: the left hand starts first, then the right (HandType kLeftHand 2, kRightHand 1)");
            Check(ev[0].line.location_type == msm2::webline::kLocationLocator && ev[0].line.index == 1 &&
                      ev[0].line.joint == msm2::assets::NameHash("igLoc_head") && ev[0].line.attached == 0,
                  "Kill_v25: WebLineLocationLocator igLoc_head of ParticipantType kGuest1");
            Check(ev[2].line.hand == 2 && ev[3].line.hand == 1, "Kill_v25: the stops name the same hands");
        }
    }
    Check(MeleeWebEventsOf(archives.Extract(kDir + "combat/kill_v23_spiderman.animclip")).empty(), "Kill_v23's hero clip has no web line event (its webs are cine webs)");
    Check(MeleeWebEventsOf(archives.Extract(kDir + "combat/aggro_kill_popup_spinkick_spiderman.animclip")).empty(), "Kill_v11's hero clip (spin kick) has no web line events");
    Check(MeleeWebEventsOf(archives.Extract(kDir + "aggro_melee_killhit_webkick_spiderman.animclip")).empty(), "Kill_Air_To_Ground_v1's hero clip has no web line event");
    {
        const auto sp = CineWebSpawnsOf(archives.Extract(kDir + "combat/kill_v23_spiderman.animclip"));
        const float spawn[4] = {0.523f, 0.553f, 1.556f, 1.562f};
        const char* drivers[4] = {"Kill_v23_01", "Kill_v23_02", "Kill_v23_03", "Kill_v23_04"};
        bool ok = sp.size() == 4;
        for (size_t i = 0; ok && i < 4; ++i)
            ok = Near(sp[i].time, spawn[i]) && sp[i].driver == msm2::assets::NameHash(drivers[i]) && sp[i].hosted && sp[i].actor == "equipment/projectile/proj_web_cine/prop_web_1.actor";
        Check(ok, "Kill_v23: four AnimSpawnActorEvents of prop_web_1.actor (0.523, 0.553, 1.556, 1.562 s), drivers Kill_v23_01 .. 04");
    }
    {
        const auto sp = CineWebSpawnsOf(archives.Extract(kDir + "aggro_melee_killhit_webkick_spiderman.animclip"));
        Check(sp.size() == 2 && Near(sp[0].time, 0.103f) && Near(sp[1].time, 0.105f) && sp[0].driver == 0 && sp[1].driver == 0 && sp[0].hosted && sp[1].hosted &&
                  sp[0].actor.ends_with("prop_web_1.actor") && sp[1].actor.ends_with("prop_web_2.actor"),
              "Kill_Air_To_Ground_v1: prop_web_1 at 0.103 s and prop_web_2 at 0.105 s, no driver named (the hero's)");
    }
    Check(CineWebSpawnsOf(archives.Extract(kDir + "combat/aggro_kill_v25_spiderman.animclip")).empty(), "Kill_v25's hero clip spawns no cine web");
    {
        // Kill_v13 (launch_slam): lines to the hero's own web end joints, hosted (they were skipped); Kill_v6 / Kill_v14 (kick_flip_webpull): AnimPropActionEvents.
        const auto ev = MeleeWebEventsOf(archives.Extract(kDir + "combat/aggro_kill_launch_slam_spiderman.animclip"));
        const float want[6] = {0.100f, 0.400f, 1.762f, 1.800f, 2.315f, 2.333f};
        bool ok = ev.size() == 6;
        for (size_t i = 0; ok && i < 6; ++i) ok = Near(ev[i].time, want[i], 3e-3f) && ev[i].hosted;
        ok = ok && ev[0].start && !ev[1].start && ev[2].start && ev[3].start && ev[0].line.hand == 2 && ev[2].line.hand == 1 && ev[3].line.hand == 2 &&
             ev[0].line.location_type == msm2::webline::kLocationWebEndJoints;
        Check(ok, "Kill_v13: launch_slam's six events (left hand 0.100 s, stop 0.400 s, right 1.762 s, left 1.800 s, stops 2.315 / 2.333 s) are WebLineLocationWebEndJoints, all hosted");
        const auto v6 = PropWebEventsOf(archives.Extract(kDir + "aggro_kill_hit_webwhip_spiderman.animclip"));
        Check(v6.size() == 2 && Near(v6[0].time, 0.153f) && Near(v6[1].time, 0.800f) && v6[0].name == "Prop_WebLine1" && v6[1].name == "Prop_WebLine2",
              "Kill_v6: AnimPropActionEvents Prop_WebLine1 at 0.153 s and Prop_WebLine2 at 0.800 s");
        const auto v14 = PropWebEventsOf(archives.Extract(kDir + "combat/aggro_kill_kick_flip_webpull_spiderman.animclip"));
        Check(v14.size() == 2 && Near(v14[0].time, 1.433f) && Near(v14[1].time, 1.433f), "Kill_v14 (kick_flip_webpull): two AnimPropActionEvents at 1.433 s");
        Check(PropWebEventsOf(archives.Extract(kDir + "combat/kill_v23_spiderman.animclip")).empty(), "Kill_v23's hero clip has no prop web event");
    }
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
        // Kill_v13: the lines run from the hands to the hero's own LF_ / RT_webEnd joints, which the clip poses (the fake gives fixed points).
        FakeFight fight;
        FakeRopes ropes;
        const Run r = Play(archives, "combat/aggro_kill_launch_slam_spiderman", fight, ropes, true);
        Check(r.firstHeld == FrameOf(0.100f) && r.maxHeld == 2 && ropes.ropes.size() == 3 && r.skipped == 0,
              "Kill_v13: the first line from the frame the clock passed 0.100 s (" + std::to_string(r.firstHeld) + "), three ropes, two at most at once, no event skipped");
        bool ends = ropes.ropes.size() == 3;
        int k = 0;
        for (const auto& [h, held] : ropes.ropes) {
            ends = ends && held.kind == 5 && !held.farEntity && held.jointEntity == kHero && held.joint == msm2::assets::NameHash(k == 1 ? "RT_webEnd" : "LF_webEnd");
            ++k;
        }
        Check(ends && ropes.ropes.begin()->second.slot == 0 && std::next(ropes.ropes.begin())->second.slot == 1,
              "Kill_v13: rope 1 left (slot 0) and 3 left end on the hero's LF_webEnd joint (FarJoint on the hero), rope 2 right (slot 1) on RT_webEnd (kind 5)");
    }
    {
        // [ours, measured] The finishers' manager is deaf to the clip's first 0.11 s (HostMeleeWebLines::deafBefore): MSM2 spawned no rope for Kill_v13's 0.100 s event in two takes (dev/airwebs-8 and
        // -16: the other two lines on time, at 1.762 and 1.800 s) and did for the 0.118 s and later events of other moves.
        FakeFight fight;
        FakeRopes ropes;
        const Run r = Play(archives, "combat/aggro_kill_launch_slam_spiderman", fight, ropes, true, false, 0, HostMeleeWebLines::kDeaf);
        Check(r.firstHeld == FrameOf(1.762f) && r.maxHeld == 2 && ropes.ropes.size() == 2 && r.skipped == 0,
              "Kill_v13 (deaf to the first 0.11 s): no line at 0.100 s; the first from frame " + std::to_string(r.firstHeld) + " (1.762 s), two ropes, no event skipped");
        bool slots = ropes.ropes.size() == 2 && ropes.ropes.begin()->second.slot == 1 && std::next(ropes.ropes.begin())->second.slot == 0;
        Check(slots, "Kill_v13 (deaf): the right hand's rope (slot 1) first, the left's (slot 0) 2 frames after, as MSM2's acquires at +106 and +108 frames");
        FakeFight f25;
        FakeRopes r25;
        const Run v25 = Play(archives, "combat/aggro_kill_v25_spiderman", f25, r25, true, false, 0, HostMeleeWebLines::kDeaf);
        Check(v25.firstHeld == FrameOf(4 / 30.0f) && r25.ropes.size() == 2, "Kill_v25 (deaf): its events at 0.133 s and 0.167 s are heard");
        // The near end of a line whose two ends the clip authors is MSM2's pose web start (traversal.h Output::webNearOnPose): Kill_v13's lines end on the hero's own joints from 1.762 s until the
        // last line component dies (the stop at 2.333 s and 2 s later: frames 106 .. 260); Kill_v25's lines end on the guest.
        Check(r.heroJointFrames >= 145 && r.heroJointFrames <= 165, "Kill_v13: lines on the hero's own joints for " + std::to_string(r.heroJointFrames) + " frames (1.762 s to the last line's death 2 s after its stop)");
        Check(v25.heroJointFrames == 0, "Kill_v25: no line on the hero's own joints (its lines end on the guest's head)");
    }
    {
        FakeFight fight;
        FakeRopes ropes;
        const Run r = Play(archives, "combat/kill_v23_spiderman", fight, ropes, true);
        Check(r.maxHeld == 0 && ropes.ropes.empty(), "Kill_v23 acquires no rope of the hero's rope manager (the straight-rope stand-in is gone)");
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

// ---- the cine webs (cineweb.h) ----

namespace ag = msm2::animgraph;
namespace pose = msm2::pose;

// An actor of the install as the clips pose it: its model's skeleton and its animsets' clips.
struct Posed {
    msm2::assets::Model model;
    pose::Rig rig;
    std::vector<std::string> animsets;
    ag::Clips clips;
    const msm2::assets::Archives& archives;
    Posed(const msm2::assets::Archives& a, const std::string& who)
        : model(msm2::assets::LoadModel(a, ag::HeroModel(who))),
          rig(a.Extract(ag::HeroModel(who)), msm2::assets::AssetId(ag::HeroModel(who))),
          animsets(ag::Animsets(a, who)),
          clips(a, animsets, rig),
          archives(a) {}
    // The record of a clip asset in the animsets (section 0xB79CF1D7: 24-byte {u32 key, u32 kind, i32, u64 asset id, u32}); its id is the key.
    mutable std::unordered_map<uint32_t, msm2::animgraph::ClipDef> defs;
    uint32_t keyOf(const std::string& clipPath) const {
        const uint64_t id = msm2::assets::AssetId(clipPath);
        for (size_t i = 0; i < animsets.size(); ++i) {
            const std::vector<uint8_t> asset = archives.Extract(animsets[i]);
            const auto lookup = msm2::assets::Dat1(asset).Section(0xB79CF1D7);
            for (size_t o = 0; o + 24 <= lookup.size(); o += 24) {
                uint32_t key;
                uint64_t have;
                std::memcpy(&key, lookup.data() + o, 4);
                std::memcpy(&have, lookup.data() + o + 12, 8);
                if (have != id) continue;
                msm2::animgraph::ClipDef def{};
                def.kind = msm2::animgraph::ClipDef::Clip;
                def.id = def.key = key;
                def.animset = uint32_t(i);
                def.asset = id;
                defs.emplace(key, def);
                return key;
            }
        }
        return 0;
    }
    pose::Pose at(uint32_t key, float t) const {
        const msm2::animgraph::ClipDef& def = defs.at(key);
        pose::Commands cmds(0x2000, 0x32, 0x20);
        cmds.ClipModified(clips.Get(def, true), clips.Modifier(def), t, t, t, 0, 0);
        cmds.Finish();
        pose::Matrix identity{};
        for (int i = 0; i < 4; ++i) identity.m[i][i] = 1.0f;
        return pose::Run(cmds, rig, identity);
    }
    float duration(uint32_t key) const { return clips.Get(defs.at(key), true).clip.duration; }
};

Vec3 PosOf(const Mat4& m) { return {m.r[3].x, m.r[3].y, m.r[3].z}; }
float Apart(const Vec3& a, const Vec3& b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z)); }
// An end on a joint, on the clips' own frames (30 a second: every second frame here): measured at most 3 mm. Between them MSM2's sampler interpolates the
// strand's joints (side by side under one parent, so straight lines) and the hero's arm (rotations down its chain) each on its own, which parts them by
// up to 0.12 m in Kill_v23's flip; that is MSM2's own and is reported, not bounded.
constexpr float kTol = 0.005f;
const Mat4 kUnit{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
const std::string kHeroAnims = "characters/hero/hero_spiderman/animations/";

// One hero clip's cine webs at 60 fps with the guest where the hero clip has it (its "sync" joint, the guest participant's sync locator): per spawn the
// frames its strand is drawn, the worst distance of its near end from a hero joint over a window, and what is left when the clip is over.
struct CineRun {
    struct Strand {
        int first = -1, last = -1, drawn = 0;
        float nearWorst = 0.0f, nearBetween = 0.0f;
    };
    std::vector<Strand> strands;
    size_t mostLive = 0, liveAfter = 0, drawnAfter = 0;
    uint32_t skipped = 0;
    float radius = 0.0f;
};

void CineChecks(const msm2::assets::Archives& archives) {
    const Posed hero(archives, "peter"), thug(archives, "hunter");
    const uint32_t sync = msm2::syncanim::kSyncJoint[1];
    const auto joint = [](const pose::Pose& p, const char* name) { return p.Joint(msm2::assets::NameHash(name)); };
    // ---- Kill_v23: four strands, drivers Kill_v23_01 .. 04
    {
        const std::string clipPath = kDir + "combat/kill_v23_spiderman.animclip";
        const uint32_t heroKey = hero.keyOf(clipPath), guestKey = thug.keyOf(kHeroAnims + "combat/react_kill_v23_thug.animclip");
        Check(heroKey != 0 && guestKey != 0 && Near(hero.duration(heroKey), thug.duration(guestKey)), "Kill_v23: the hero's and the guest's clip (react_kill_v23_thug) are in the animsets, of one length");
        const float duration = hero.duration(heroKey);
        const uint32_t cls = msm2::assets::NameHash("Kill_v23");
        const uint32_t drivers[4] = {msm2::assets::NameHash("Kill_v23_01"), msm2::assets::NameHash("Kill_v23_02"), msm2::assets::NameHash("Kill_v23_03"), msm2::assets::NameHash("Kill_v23_04")};
        const char* hands[4] = {"RT_webAttach", "LF_webAttach", "LF_webAttach", "RT_webAttach"};
        const float spawn[4] = {0.523f, 0.553f, 1.556f, 1.562f};
        const float held[4][2] = {{0.633f, 1.30f}, {0.633f, 1.30f}, {1.65f, 2.0f}, {1.65f, 2.0f}};  // from the shot's arrival to the hand's release
        HostCineWebs webs(archives);
        webs.setSpawns(CineWebSpawnsOf(archives.Extract(clipPath)));
        CineRun r;
        r.strands.resize(4);
        float farLo[2] = {1e9f, 1e9f}, farHi[2] = {0.0f, 0.0f}, floorWorst = 0.0f, side[2] = {0.0f, 0.0f};
        const int frames = int(duration / kDt);
        for (int fr = 0; fr < frames + 4; ++fr) {
            const float t = float(fr) * kDt;
            const bool playing = fr < frames;
            webs.frame(playing, cls, t, t / duration, kDt);
            if (!playing) {
                r.liveAfter += webs.live();
                r.drawnAfter += webs.place(kUnit, [](int, CineWebGuest*) { return false; }).size();
                continue;
            }
            const pose::Pose hp = hero.at(heroKey, t), gp = thug.at(guestKey, t);
            const Mat4 guest = hp.Joint(sync);
            const auto& drawn = webs.place(kUnit, [&](int, CineWebGuest* g) { return g->target = guest, g->guest = guest, g->fromGuest = false, true; });
            r.mostLive = std::max(r.mostLive, webs.live());
            for (const CineWebStrand& s : drawn) {
                const int k = int(std::find(drivers, drivers + 4, s.driver) - drivers);
                if (k == 4) continue;
                CineRun::Strand& st = r.strands[size_t(k)];
                if (st.first < 0) st.first = fr;
                st.last = fr;
                ++st.drawn;
                r.radius = s.radius;
                if (t >= held[k][0] && t <= held[k][1]) {
                    float& worst = fr % 2 == 0 ? st.nearWorst : st.nearBetween;
                    worst = std::max(worst, Apart(s.points.front(), PosOf(joint(hp, hands[k]))));
                }
                if (k < 2 && t >= 0.633f) {  // the first pair ends in front of the guest's shoulders
                    const float d = Apart(s.points.back(), PosOf(msm2::Mul(joint(gp, k == 0 ? "LF_clavicle" : "RT_clavicle"), guest)));
                    farLo[k] = std::min(farLo[k], d), farHi[k] = std::max(farHi[k], d);
                }
                if (k >= 2 && fr % 2 == 0 && t >= 2.05f && t <= 2.10f) {  // the second pair ends on the floor beside the guest, who lies on it by then
                    const Vec3 local = PosOf(msm2::Mul(Mat4{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {s.points.back().x, s.points.back().y, s.points.back().z, 1}}}, msm2::InverseAffine(guest)));
                    floorWorst = std::max(floorWorst, std::fabs(local.y));
                    side[k - 2] = local.x;
                }
            }
        }
        r.skipped = webs.skipped();
        bool firsts = true;
        for (int k = 0; k < 4; ++k) firsts = firsts && r.strands[size_t(k)].first == FrameOf(spawn[k]);
        Check(firsts && r.skipped == 0, "Kill_v23: each strand is drawn from the first frame whose clock passed its spawn (frames " + std::to_string(r.strands[0].first) + ", " + std::to_string(r.strands[1].first) + ", " +
                                            std::to_string(r.strands[2].first) + ", " + std::to_string(r.strands[3].first) + "); no spawn skipped");
        const auto lastIn = [&](int k, float lo, float hi) { return float(r.strands[size_t(k)].last) * kDt >= lo && float(r.strands[size_t(k)].last) * kDt <= hi; };
        Check(lastIn(0, 1.75f, 1.87f) && lastIn(1, 1.60f, 1.70f) && lastIn(2, 2.10f, 2.25f) && lastIn(3, 2.10f, 2.25f),
              "Kill_v23: the strands' last drawn frames " + std::to_string(r.strands[0].last) + ", " + std::to_string(r.strands[1].last) + ", " + std::to_string(r.strands[2].last) + ", " + std::to_string(r.strands[3].last) +
                  " (the first pair is gone by 1.8 s and 1.65 s, the second by 2.15 s)");
        bool solid = true;
        for (const CineRun::Strand& st : r.strands) solid = solid && st.drawn == st.last - st.first + 1;
        Check(solid && r.mostLive == 4, "Kill_v23: each strand is drawn on every frame between its first and last; four props at most");
        Check(r.liveAfter == 0 && r.drawnAfter == 0, "Kill_v23: no prop and no strand once the move is over");
        Check(r.strands[0].nearWorst <= kTol && r.strands[1].nearWorst <= kTol && r.strands[2].nearWorst <= kTol && r.strands[3].nearWorst <= kTol,
              "Kill_v23: the near ends on the hero's RT / LF / LF / RT_webAttach joints while he holds them (worst " + std::to_string(r.strands[0].nearWorst) + ", " + std::to_string(r.strands[1].nearWorst) + ", " +
                  std::to_string(r.strands[2].nearWorst) + ", " + std::to_string(r.strands[3].nearWorst) + " m on the clip's frames; between them " + std::to_string(r.strands[0].nearBetween) + ", " +
                  std::to_string(r.strands[1].nearBetween) + ", " + std::to_string(r.strands[2].nearBetween) + ", " + std::to_string(r.strands[3].nearBetween) + " m)");
        // The clavicle joints are inside the torso; the strands end on its surface in front of them, 0.16 .. 0.18 m away on the hunter's rig.
        Check(farLo[0] >= 0.14f && farHi[0] <= 0.20f && farLo[1] >= 0.14f && farHi[1] <= 0.20f,
              "Kill_v23: the first pair's far ends stay 0.14 .. 0.20 m from the guest's LF / RT_clavicle (" + std::to_string(farLo[0]) + " .. " + std::to_string(farHi[0]) + ", " + std::to_string(farLo[1]) + " .. " +
                  std::to_string(farHi[1]) + " m)");
        Check(floorWorst <= 0.06f && side[0] * side[1] < 0.0f && std::fabs(side[0]) >= 0.4f && std::fabs(side[0]) <= 0.7f && std::fabs(side[1]) >= 0.4f && std::fabs(side[1]) <= 0.7f,
              "Kill_v23: the second pair's far ends are on the floor on either side of the lying guest (height " + std::to_string(floorWorst) + " m, sides " + std::to_string(side[0]) + " and " + std::to_string(side[1]) + " m)");
        Check(r.radius > 0.008f && r.radius < 0.02f, "the strand meshes' farthest vertex from the axis on prop_web_tip_cine.model: " + std::to_string(r.radius) + " m");
    }
    // ---- the align on a guest that is not where the hero clip has it (Kill_v23 at 1.0 s, both first strands out)
    {
        const std::string clipPath = kDir + "combat/kill_v23_spiderman.animclip";
        const uint32_t heroKey = hero.keyOf(clipPath);
        const float duration = hero.duration(heroKey), t = 1.0f;
        const Mat4 where = hero.at(heroKey, t).Joint(sync);
        const float c = std::cos(0.5f), sn = std::sin(0.5f);
        const Mat4 moved = msm2::Mul(where, Mat4{{{c, 0, -sn, 0}, {0, 1, 0, 0}, {sn, 0, c, 0}, {0.5f, 0.1f, -0.4f, 1}}});
        const auto strandsAt = [&](const CineWebGuestFn& guest) {
            HostCineWebs webs(archives);
            webs.setSpawns(CineWebSpawnsOf(archives.Extract(clipPath)));
            webs.frame(true, msm2::assets::NameHash("Kill_v23"), t, t / duration, kDt);
            return webs.place(kUnit, guest);
        };
        const auto ideal = strandsAt([&](int, CineWebGuest* g) { return g->target = where, g->guest = where, g->fromGuest = false, true; });
        const auto raw = strandsAt([](int, CineWebGuest*) { return false; });
        const auto pulled = strandsAt([&](int, CineWebGuest* g) { return g->target = where, g->guest = moved, g->fromGuest = false, true; });
        bool same = ideal.size() == 2 && raw.size() == 2 && pulled.size() == 2;
        float worstIdeal = 0.0f, nearMove = 0.0f, farError = 0.0f, midMove = 0.0f, farMove = 0.0f;
        for (size_t k = 0; same && k < 2; ++k) {
            for (size_t i = 0; i < ideal[k].points.size(); ++i) worstIdeal = std::max(worstIdeal, Apart(ideal[k].points[i], raw[k].points[i]));
            nearMove = std::max(nearMove, Apart(pulled[k].points.front(), raw[k].points.front()));
            const Vec3 f = raw[k].points.back();
            const Vec3 want = PosOf(msm2::Mul(msm2::Mul(Mat4{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {f.x, f.y, f.z, 1}}}, msm2::InverseAffine(where)), moved));
            farError = std::max(farError, Apart(pulled[k].points.back(), want));
            farMove = std::max(farMove, Apart(pulled[k].points.back(), f));
            midMove = std::max(midMove, Apart(pulled[k].points[pulled[k].points.size() / 2], raw[k].points[raw[k].points.size() / 2]));
        }
        Check(same && worstIdeal <= 1e-4f, "a guest where the clip has it leaves the strand as the clip has it (worst " + std::to_string(worstIdeal) + " m); no guest: the clip's own");
        // The weight is the joint's place along web_1 -> web_46: 0 at the hand (not moved), 1 from web_46 on (moved with the guest), partly in between.
        Check(same && nearMove <= 1e-4f && farError <= 1e-3f && midMove > 0.01f && midMove < farMove,
              "a moved guest: the near end stays (" + std::to_string(nearMove) + " m), the far end moves with the guest (error " + std::to_string(farError) + " m of " + std::to_string(farMove) +
                  " m), the middle part of the way (" + std::to_string(midMove) + " m)");
    }
    // ---- Kill_Air_To_Ground_v1: prop_web_1 and prop_web_2 on the hero's own driver, shot into the floor
    {
        const std::string clipPath = kDir + "aggro_melee_killhit_webkick_spiderman.animclip";
        const uint32_t heroKey = hero.keyOf(clipPath);
        const float duration = hero.duration(heroKey);
        HostCineWebs webs(archives);
        webs.setSpawns(CineWebSpawnsOf(archives.Extract(clipPath)));
        const int frames = int(duration / kDt);
        int first = -1;
        size_t most = 0, after = 0;
        float nearWorst[2] = {0.0f, 0.0f}, floorWorst = 0.0f, longest[2] = {0.0f, 0.0f};
        for (int fr = 0; fr < frames + 4; ++fr) {
            const float t = float(fr) * kDt;
            webs.frame(fr < frames, msm2::assets::NameHash("Kill_Air_To_Ground_v1"), t, t / duration, kDt);
            const auto& drawn = webs.place(kUnit, [](int, CineWebGuest*) { return false; });
            if (fr >= frames) {
                after += webs.live() + drawn.size();
                continue;
            }
            if (!drawn.empty() && first < 0) first = fr;
            most = std::max(most, drawn.size());
            if (drawn.size() != 2) continue;
            const pose::Pose hp = hero.at(heroKey, t);
            for (size_t k = 0; k < 2; ++k) {
                float length = 0.0f;
                for (size_t i = 1; i < drawn[k].points.size(); ++i) length += Apart(drawn[k].points[i], drawn[k].points[i - 1]);
                longest[k] = std::max(longest[k], length);
                if (fr % 2 != 0) continue;  // the clip's own frames (kTol)
                // Held: the right hand's 0.35 .. 0.80 s, the left's 0.32 .. 0.60 s.
                if (t >= (k ? 0.32f : 0.35f) && t <= (k ? 0.60f : 0.80f)) nearWorst[k] = std::max(nearWorst[k], Apart(drawn[k].points.front(), PosOf(joint(hp, k ? "LF_webAttach" : "RT_webAttach"))));
                if (t >= 0.35f && t <= 0.50f) floorWorst = std::max(floorWorst, std::fabs(drawn[k].points.back().y));
            }
        }
        Check(first == FrameOf(0.103f) && most == 2 && webs.skipped() == 0 && after == 0,
              "Kill_Air_To_Ground_v1: two strands (the hero's driver on prop_web_1 and prop_web_2) from frame " + std::to_string(first) + ", none after the move");
        Check(nearWorst[0] <= kTol && nearWorst[1] <= kTol && floorWorst <= 0.05f && longest[0] > 3.0f && longest[1] > 3.0f,
              "Kill_Air_To_Ground_v1: near ends on RT / LF_webAttach (worst " + std::to_string(nearWorst[0]) + ", " + std::to_string(nearWorst[1]) + " m), far ends on the hero clip's floor (" + std::to_string(floorWorst) +
                  " m), " + std::to_string(longest[0]) + " and " + std::to_string(longest[1]) + " m long at most");
    }
}

// ---- the prop webs (cineweb.h "PROP WEBS": Kill_v6's and Kill_v14's AnimPropActionEvents) ----

struct PropRun {
    std::vector<int> first, last, drawn;
    std::vector<float> worstNear;  // per strand: the worst distance of the near end from the nearer of the hero's two web joints over its window
    size_t liveAfter = 0, drawnAfter = 0;
    uint32_t skipped = 0;
};

PropRun PlayProps(const Posed& hero, const std::string& clipPath, const char* cls, const std::vector<CineWebSpawn>& spawns, HostCineWebs& webs,
                  const std::vector<std::pair<float, float>>& windows) {
    const uint32_t heroKey = hero.keyOf(clipPath);
    const float duration = hero.duration(heroKey);
    webs.setSpawns(spawns);
    PropRun r;
    const size_t n = spawns.size();
    r.first.assign(n, -1), r.last.assign(n, -1), r.drawn.assign(n, 0), r.worstNear.assign(n, 0.0f);
    const int frames = int(duration / kDt);
    for (int fr = 0; fr < frames + 4; ++fr) {
        const float t = float(fr) * kDt;
        webs.frame(fr < frames, msm2::assets::NameHash(cls), t, t / duration, kDt);
        const auto& drawn = webs.place(kUnit, [](int, CineWebGuest*) { return false; });
        if (fr >= frames) {
            r.liveAfter += webs.live();
            r.drawnAfter += drawn.size();
            continue;
        }
        const pose::Pose hp = hero.at(heroKey, t);
        // The strands are listed in the order the spawns fired; a strand folded away is not listed, so they are told apart by the spawns that have fired.
        size_t fired = 0;
        for (size_t i = 0; i < n; ++i) fired += spawns[i].time <= t;
        if (drawn.size() == fired) {
            for (size_t k = 0; k < drawn.size(); ++k) {
                if (r.first[k] < 0) r.first[k] = fr;
                r.last[k] = fr;
                ++r.drawn[k];
                float near = 1e9f;
                if (fr % 2 == 0 && t >= windows[k].first && t <= windows[k].second) {
                    for (const char* hand : {"LF_webAttach", "RT_webAttach", "LF_webStart", "RT_webStart"})
                        near = std::min(near, Apart(drawn[k].points.front(), PosOf(hp.Joint(msm2::assets::NameHash(hand)))));
                    r.worstNear[k] = std::max(r.worstNear[k], near);
                }
            }
        }
    }
    r.skipped = webs.skipped();
    return r;
}

void PropWebChecks(const msm2::assets::Archives& archives) {
    const Posed hero(archives, "peter");
    const auto pathOf = [](const std::string& clip) { return [clip](uint64_t id) { return id == msm2::assets::AssetId(clip) ? clip : std::string(); }; };
    {
        const std::string clip = kDir + "aggro_kill_hit_webwhip_spiderman.animclip";
        HostCineWebs webs(archives);
        webs.setPathOf(pathOf(clip));
        const auto sp = webs.spawnsOf({msm2::assets::AssetId(clip)});
        const bool mapped = sp.size() == 2 && Near(sp[0].time, 0.153f) && Near(sp[1].time, 0.800f) && sp[0].hosted && sp[1].hosted &&
                            sp[0].clipAsset == msm2::assets::AssetId(kDir + "aggro_kill_hit_webwhip_webr.animclip") && sp[1].clipAsset == msm2::assets::AssetId(kDir + "aggro_kill_hit_webwhip_webl.animclip");
        Check(mapped, "Kill_v6: Prop_WebLine1 (0.153 s) takes the clip `_webr` (its strand shown from 0.30 s), Prop_WebLine2 (0.800 s) takes `_webl` (from 0.83 s)");
        if (mapped) {
            const PropRun r = PlayProps(hero, clip, "Kill_v6", sp, webs, {{0.4f, 1.9f}, {0.9f, 1.9f}});
            Check(r.first[0] >= FrameOf(0.153f) && r.first[0] <= FrameOf(0.40f) && r.first[1] >= FrameOf(0.800f) && r.first[1] <= FrameOf(0.95f) && r.skipped == 0,
                  "Kill_v6: the first strand is drawn from frame " + std::to_string(r.first[0]) + " (t " + std::to_string(float(r.first[0]) * kDt) + " s), the second from " + std::to_string(r.first[1]) + " (t " +
                      std::to_string(float(r.first[1]) * kDt) + " s); nothing skipped");
            Check(r.drawn[0] == r.last[0] - r.first[0] + 1 && r.drawn[1] == r.last[1] - r.first[1] + 1 && r.last[0] >= FrameOf(3.5f) && r.last[1] >= FrameOf(3.5f),
                  "Kill_v6: each strand is drawn on every frame from its first to the move's end (frames " + std::to_string(r.last[0]) + ", " + std::to_string(r.last[1]) + ")");
            Check(r.worstNear[0] <= kTol && r.worstNear[1] <= kTol,
                  "Kill_v6: the near ends on the hero's web joints (webAttach or webStart) while he holds them (worst " + std::to_string(r.worstNear[0]) + " m 0.4 .. 1.9 s, " + std::to_string(r.worstNear[1]) + " m 0.9 .. 1.9 s): the clip's time, not its phase");
            Check(r.liveAfter == 0 && r.drawnAfter == 0, "Kill_v6: no prop and no strand once the move is over");
        }
    }
    {
        const std::string clip = kDir + "combat/aggro_kill_kick_flip_webpull_spiderman.animclip";
        HostCineWebs webs(archives);
        webs.setPathOf(pathOf(clip));
        const auto sp = webs.spawnsOf({msm2::assets::AssetId(clip)});
        const bool mapped = sp.size() == 2 && sp[0].hosted && sp[1].hosted && sp[0].clipAsset != sp[1].clipAsset && sp[0].clipAsset != 0 && sp[1].clipAsset != 0;
        Check(mapped, "Kill_v14 (kick_flip_webpull): the two events take the two clips `_web1` and `_web2`");
        if (mapped) {
            const PropRun r = PlayProps(hero, clip, "Kill_v14", sp, webs, {{2.05f, 2.15f}, {2.05f, 2.15f}});
            Check(r.first[0] >= FrameOf(1.433f) && r.first[0] <= FrameOf(1.7f) && r.first[1] >= FrameOf(1.433f) && r.first[1] <= FrameOf(1.7f) && r.skipped == 0,
                  "Kill_v14: both strands drawn from frames " + std::to_string(r.first[0]) + " and " + std::to_string(r.first[1]) + " (the spawn is 1.433 s, frame " + std::to_string(FrameOf(1.433f)) + ")");
            Check(r.worstNear[0] <= 0.02f && r.worstNear[1] <= 0.02f, "Kill_v14: both near ends reach the hero's hand at 2.05 .. 2.15 s (worst " + std::to_string(r.worstNear[0]) + ", " + std::to_string(r.worstNear[1]) + " m)");
            Check(r.liveAfter == 0 && r.drawnAfter == 0, "Kill_v14: no prop and no strand once the move is over");
        }
    }
    {
        // a hero clip with no prop web event, and a move whose path is unknown, host nothing
        HostCineWebs webs(archives);
        webs.setPathOf([](uint64_t) { return std::string(); });
        Check(webs.spawnsOf({msm2::assets::AssetId(kDir + "aggro_kill_hit_webwhip_spiderman.animclip")}).empty(), "a hero clip whose install path is unknown hosts no prop web");
    }
}

// ---- the web blanket of a stealth takedown (webblanket.h) ----

// A victim on a flat floor at height 2: lying (his chest 0.25 m above the floor, the body along his actor's side axis, which is turned 0.6 rad), or
// standing 0.165 m in front of a wall (the plane z = 6, facing -z) for the web-to-wall. The wall is the map's, or with `wallEntity` a moving thing's
// (a vehicle's side) at the offset `wallAt`.
struct Victim final : WebBlanketWorld {
    bool there = true, standing = false, bones = true;
    int wallEntity = 0;
    Vec3 wallAt{};
    bool held = true;        // the web status holds the shell (webbed())
    bool twin = false;       // a second victim, ped 8, at `twinAt`
    Vec3 twinAt{};
    bool webbed(int) override { return held; }
    template <class F> bool asTwin(F&& f) {
        std::swap(at, twinAt);
        const bool ok = f();
        std::swap(at, twinAt);
        return ok;
    }
    Vec3 at{5.0f, 2.0f, 3.0f};
    const float yaw = 0.6f;
    Vec3 along(float side, float up) const {
        if (standing) return {at.x, at.y + 1.3f + side, at.z};  // the body's axis is upright
        return {at.x + std::cos(yaw) * side, at.y + up, at.z + std::sin(yaw) * side};
    }
    bool actor(int ped, Mat4* m) override {
        if (twin && ped == 8) return asTwin([&] { return actor(7, m); });
        if (!there || ped != 7) return false;
        if (m) *m = Mat4{{{std::cos(yaw), 0, std::sin(yaw), 0}, {0, 1, 0, 0}, {-std::sin(yaw), 0, std::cos(yaw), 0}, {at.x, at.y, at.z, 1}}};
        return true;
    }
    bool bone(int ped, uint32_t locator, Vec3* pos) override {
        if (twin && ped == 8) return asTwin([&] { return bone(7, locator, pos); });
        if (!there || !bones || ped != 7) return false;
        const struct {
            const char* name;
            float side;
        } spine[] = {{"igLoc_head", 0.5f}, {"igLoc_neck", 0.3f}, {"igLoc_chest", 0.0f}, {"igLoc_spine", -0.2f}, {"igLoc_spine_B", -0.45f}};
        for (const auto& b : spine)
            if (locator == msm2::assets::NameHash(b.name)) return *pos = along(b.side, 0.25f), true;
        // The shoulders, 0.2 m to each side of the neck across the body (level).
        for (int side = 0; side < 2; ++side)
            if (locator == msm2::assets::NameHash(side ? "igLoc_RT_uparm" : "igLoc_LF_uparm")) {
                const Vec3 neck = along(0.25f, 0.25f);
                const float k = side ? 0.2f : -0.2f;
                return *pos = standing ? Vec3{neck.x + k, neck.y, neck.z} : Vec3{neck.x - std::sin(yaw) * k, neck.y, neck.z + std::cos(yaw) * k}, true;
            }
        return false;
    }
    bool ray(const Vec3& from, const Vec3& to, Vec3* hit, Vec3* normal, int* entity) override {
        float best = 2.0f;
        const auto plane = [&](float a, float b, float level, const Vec3& n, int of) {  // a, b: the ray's ends along the plane's axis
            if (!((a - level) * (b - level) < 0.0f)) return;
            const float k = (a - level) / (a - b);
            if (k >= best) return;
            best = k;
            *hit = {from.x + (to.x - from.x) * k, from.y + (to.y - from.y) * k, from.z + (to.z - from.z) * k};
            *normal = n, *entity = of;
        };
        plane(from.y, to.y, 2.0f, {0, 1, 0}, 0);
        if (standing) plane(from.z, to.z, 6.0f + wallAt.z, {0, 0, -1}, wallEntity);
        return best < 2.0f;
    }
    bool entity(int id, Mat4* m) override {
        if (id == 0 || id != wallEntity) return false;
        *m = Mat4{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {wallAt.x, wallAt.y, wallAt.z, 1}}};
        return true;
    }
};

void BlanketChecks(const msm2::assets::Archives& archives) {
    const std::string combat = kHeroAnims + "combat/";
    const struct {
        const char* cls;
        const char* clip;
        float time;
    } kills[4] = {{"React_Stealth_Kill_v1", "aggro_stealthkill_back_legkick_thug", 2.068f},
                  {"React_Stealth_Kill_v2", "react_stealthkill_back_webface_thug", 2.733f},
                  {"React_Stealth_Kill_v3", "aggro_stealthkill_back_takedownthrow_thug", 2.514f},
                  {"React_Stealth_Kill_v4", "react_stealthkill_spinkick_thug", 2.849f}};
    const Vec3 heroAt{3.0f, 2.0f, 3.0f};
    bool decoded = true;
    for (const auto& k : kills) {
        const auto ev = WebBlanketEventsOf(archives.Extract(combat + k.clip + ".animclip"));
        decoded = decoded && ev.size() == 1 && Near(ev[0].time, k.time) && ev[0].hosted;
    }
    Check(decoded, "the four stealth kills' guest clips each carry one WebBlanketActivateEvent (2.068, 2.733, 2.514, 2.849 s), no payload");
    Check(WebBlanketEventsOf(archives.Extract(combat + "react_kill_v23_thug.animclip")).empty(), "Kill_v23's guest clip has none");
    // Every variant through the guest class of the enemy's animsets: the first frame with a blanket.
    bool frames = true;
    std::string seen;
    for (const auto& k : kills) {
        HostWebBlankets b(archives);
        Victim ped;
        b.setGuest(msm2::assets::NameHash(k.cls), 7);
        int first = -1;
        for (int fr = 0; fr < 200 && first < 0; ++fr) {
            b.frame(true, float(fr) * kDt, kDt, heroAt, ped);
            if (!b.sheets().empty()) first = fr;
        }
        frames = frames && first == FrameOf(k.time) && b.skipped() == 0;
        seen += std::to_string(first) + " ";
    }
    Check(frames, "Stealth_Kill_v1 .. v4: the blanket is there from the first frame whose clock passed the event (frames " + seen + ")");
    const auto jointOf = [](const WebBlanketSheet& s, const char* name) {
        for (size_t i = 0; i < s.model->joints.size(); ++i)
            if (s.model->joints[i].name == name) return PosOf(s.joints[i]);
        return Vec3{};
    };
    const auto grid = [&](const WebBlanketSheet& s) {
        std::vector<Vec3> at;
        for (int r = 1; r <= 6; ++r)
            for (int c = 1; c <= 6; ++c) at.push_back(jointOf(s, ("r" + std::to_string(r) + "_c" + std::to_string(c)).c_str()));
        return at;
    };
    // Stealth_Kill_v3 (MSM2's take): the flight, where the net lies, the body followed, the life.
    HostWebBlankets b(archives);
    Victim ped;
    b.setGuest(msm2::assets::NameHash("React_Stealth_Kill_v3"), 7);
    for (int fr = 0; fr <= FrameOf(2.514f); ++fr) b.frame(true, float(fr) * kDt, kDt, heroAt, ped);
    Check(b.sheets().size() == 1 && b.sheets()[0].joints.size() == 37 && b.sheets()[0].model && b.sheets()[0].mask && b.sheets()[0].mask->size == 512 && b.sheets()[0].dissolve == 0.0f,
          "one blanket: the model's 37 joints and the shape texture's 512 x 512 net");
    const Vec3 chest = ped.along(0.0f, 0.25f);
    if (b.sheets().size() == 1) {
        // 0x3ee560: the spawn point is 1 m from the chest towards the hero; every joint starts there (0x16cdc90) and flies to its place (0x16ced50).
        const Vec3 to{heroAt.x - chest.x, heroAt.y - chest.y, heroAt.z - chest.z};
        const float away = std::sqrt(to.x * to.x + to.y * to.y + to.z * to.z);
        const Vec3 spawn{chest.x + to.x / away, chest.y + to.y / away, chest.z + to.z / away};
        float startWorst = 0.0f;
        for (const Vec3& at : grid(b.sheets()[0])) startWorst = std::max(startWorst, std::hypot(at.x - spawn.x, at.y - spawn.y, at.z - spawn.z));
        for (int fr = 0; fr < 90; ++fr) b.frame(false, 0.0f, kDt, heroAt, ped);
        // The victim's forward is level, so the first rays run along the floor and meet little; the second and third rays (0.175 s on) bring the joints
        // in onto the body (spheres of 0.17 m about the spine 0.25 m over the floor) and the floor beside it: a net about the body, not a square.
        const std::vector<Vec3> at = grid(b.sheets()[0]);
        int onFloor = 0, onTop = 0, apart = 0;
        float low = 1e9f, high = -1e9f, reach = 0.0f;
        for (size_t i = 0; i < at.size(); ++i) {
            low = std::min(low, at[i].y - 2.0f), high = std::max(high, at[i].y - 2.0f);
            reach = std::max(reach, std::hypot(at[i].x - chest.x, at[i].z - chest.z));
            onFloor += at[i].y - 2.0f < 0.05f, onTop += at[i].y - 2.0f > 0.3f;
            bool alone = true;
            for (size_t j = 0; j < i; ++j) alone = alone && std::hypot(at[i].x - at[j].x, at[i].y - at[j].y, at[i].z - at[j].z) > 0.02f;
            apart += alone;
        }
        // (Each joint is the host's lift, 0.02 m along its own up, off its place.)
        Check(startWorst < 0.02f + 1e-4f && low > -0.08f && high < 0.42f + 0.08f + 0.02f && reach < 1.0f && onFloor >= 2 && onTop >= 8 && apart >= 30,
              "the net flies from the spawn point (worst " + std::to_string(startWorst) + " m) and lies about the body: " + std::to_string(apart) + " places, " + std::to_string(onTop) +
                  " on the body's top, " + std::to_string(onFloor) + " at the floor, " + std::to_string(low) + " .. " + std::to_string(high) + " m over it, within " + std::to_string(reach) +
                  " m of the chest");
        // A joint lies on what its ray met: the body's move takes the joints on it along, the floor's stay.
        ped.at.x += 0.2f;
        for (int fr = 0; fr < 60; ++fr) b.frame(false, 0.0f, kDt, heroAt, ped);
        const std::vector<Vec3> after = grid(b.sheets()[0]);
        int moved = 0, stayed = 0, other = 0;
        for (size_t i = 0; i < at.size(); ++i) {
            const float d = std::hypot(after[i].x - at[i].x - 0.2f, after[i].y - at[i].y, after[i].z - at[i].z), d0 = std::hypot(after[i].x - at[i].x, after[i].y - at[i].y, after[i].z - at[i].z);
            (d < 0.03f ? moved : d0 < 0.03f ? stayed : other)++;  // within the lift, whose direction turns with the neighbours
        }
        Check(moved >= 20 && moved + stayed == 36 && other == 0,
              "the body moves 0.2 m: the " + std::to_string(moved) + " joints on it go along, the " + std::to_string(stayed) + " on the floor stay");
    }
    // No timer ends it: whole a minute on.
    for (int fr = 0; fr < int(62.0f / kDt); ++fr) b.frame(false, 0.0f, kDt, heroAt, ped);
    Check(b.sheets().size() == 1 && b.sheets()[0].dissolve == 0.0f, "the blanket lies whole 62 s on (while its victim is there and joints of it lie on him)");
    {
        // 0x16ced50's end: with every ray answered (0.25 s) and no joint on the victim, the blanket dissolves over DissolveTime (0.5 s).
        HostWebBlankets missed(archives);
        Victim bare;
        bare.bones = false;
        missed.wall(7, {0.0f, 1.0f, 0.0f}, heroAt, bare);
        int lastWhole = -1, lastSeen = -1;
        for (int fr = 0; fr < 120; ++fr) {
            missed.frame(false, 0.0f, kDt, heroAt, bare);
            if (missed.sheets().empty()) continue;
            lastSeen = fr;
            if (missed.sheets()[0].dissolve == 0.0f) lastWhole = fr;
        }
        const float whole = float(lastWhole + 1) * kDt, seen = float(lastSeen + 1) * kDt;
        Check(std::fabs(whole - 0.25f) < 0.04f && std::fabs(seen - 0.75f) < 0.04f,
              "a blanket none of whose joints lies on its victim is whole for " + std::to_string(whole) + " s and gone after " + std::to_string(seen) + " s");
    }
    {
        HostWebBlankets none(archives);
        Victim gone;
        gone.there = false;
        none.setGuest(msm2::assets::NameHash("React_Stealth_Kill_v3"), 7);
        for (int fr = 0; fr < 200; ++fr) none.frame(true, float(fr) * kDt, kDt, heroAt, gone);
        HostWebBlankets other(archives);
        other.setGuest(msm2::assets::NameHash("React_Kill_v23"), 7);
        for (int fr = 0; fr < 200; ++fr) other.frame(true, float(fr) * kDt, kDt, heroAt, ped);
        HostWebBlankets leaves(archives);
        Victim leaving;
        leaves.setGuest(msm2::assets::NameHash("React_Stealth_Kill_v3"), 7);
        for (int fr = 0; fr < 300; ++fr) leaves.frame(true, float(fr) * kDt, kDt, heroAt, leaving);
        const bool had = leaves.sheets().size() == 1;
        leaving.there = false;
        leaves.frame(false, 0.0f, kDt, heroAt, leaving);
        Check(none.sheets().empty() && other.sheets().empty() && had && leaves.sheets().empty(),
              "no blanket on a victim that is gone, none in a move whose guest clip has no event, and a blanket ends with its victim");
    }
    // A ped webbed in the open (HostWebShooter::takeWebbedOpen -> floor()): no blanket while he stands, the blanket from above once he lies; one who
    // never lies gets it after kProneWait (2 s).
    {
        HostWebBlankets open(archives);
        Victim falling;
        falling.standing = true;
        open.floor(7);
        for (int fr = 0; fr < 30; ++fr) open.frame(false, 0.0f, kDt, heroAt, falling);
        const bool none = open.sheets().empty();
        falling.standing = false;
        for (int fr = 0; fr < 90; ++fr) open.frame(false, 0.0f, kDt, heroAt, falling);
        int onTop = 0, onFloor = 0;
        float reach = 0.0f;
        const Vec3 chest = falling.along(0.0f, 0.25f);
        if (open.sheets().size() == 1)
            for (const Vec3& at : grid(open.sheets()[0])) {
                onTop += at.y - 2.0f > 0.3f, onFloor += at.y - 2.0f < 0.12f;
                reach = std::max(reach, std::hypot(at.x - chest.x, at.z - chest.z));
            }
        HostWebBlankets stands(archives);
        Victim upright;
        upright.standing = true;
        stands.floor(7);
        int first = -1;
        for (int fr = 0; fr < 150 && first < 0; ++fr) {
            stands.frame(false, 0.0f, kDt, heroAt, upright);
            if (!stands.sheets().empty()) first = fr;
        }
        Check(none && open.sheets().size() == 1 && onTop >= 2 && onFloor >= 20 && reach > 1.2f && reach < 2.1f && std::fabs(float(first + 1) * kDt - 2.0f) < 0.05f,
              "a ped webbed in the open: no blanket while he stands, thrown over him from above once he lies (" + std::to_string(onTop) + " joints on the body, " + std::to_string(onFloor) +
                  " on the floor, out to " + std::to_string(reach) + " m); after " + std::to_string(float(first + 1) * kDt) + " s on one who stays up");
    }
    // The web shell (shell()): on the ped from the hit on, the install's FullShell model about his chest, going with him; one per ped.
    {
        HostWebBlankets hit(archives);
        Victim ped2;
        hit.shell(7, {0, 1.3f, 0});
        hit.shell(7, {0, 1.3f, 0});
        hit.frame(false, 0.0f, kDt, heroAt, ped2);
        const bool one = hit.sheets().size() == 1 && hit.sheets()[0].joints.size() == 107 && hit.sheets()[0].cut == 1 && hit.sheets()[0].mask && hit.sheets()[0].mask->size == 512;
        Vec3 chest0{}, chest1{};
        if (one) chest0 = jointOf(hit.sheets()[0], "chest");
        const Vec3 real0 = ped2.along(0.0f, 0.25f);
        ped2.at.x += 0.4f;
        hit.frame(false, 0.0f, kDt, heroAt, ped2);
        if (hit.sheets().size() == 1) chest1 = jointOf(hit.sheets()[0], "chest");
        Victim gone2;
        gone2.there = false;
        hit.frame(false, 0.0f, kDt, heroAt, gone2);
        Check(one && std::hypot(chest0.x - real0.x, chest0.y - real0.y, chest0.z - real0.z) < 1e-3f && Near(chest1.x - chest0.x, 0.4f, 1e-3f) && hit.sheets().empty(),
              "the web shell: one shell of the install's FullShell model (107 joints) with its chest joint on the ped's chest, moving with him, gone with him");
    }
    // The web-to-wall: a ped pinned 0.165 m in front of a wall, the blanket's direction the wall's normal.
    {
        HostWebBlankets w(archives);
        Victim pinned;
        pinned.standing = true;
        pinned.at = {5.0f, 2.0f, 6.0f - 0.165f};
        w.wall(7, {0.0f, 0.0f, -1.0f}, {5.0f, 2.0f, 2.0f}, pinned);
        for (int fr = 0; fr < 90; ++fr) w.frame(false, 0.0f, kDt, {5.0f, 2.0f, 2.0f}, pinned);
        bool ok = w.sheets().size() == 1;
        float wallWorst = 0.0f, bodyOut = 0.0f;
        if (ok) {
            // The rim's joints lie on the wall (z = 6) less OuterJointNudge (0.01) along their rays, or on the floor below the ped (the rays are nearly
            // level, so the nudge lifts little), each the host's lift (0.02) off it; the middle ones stand off the wall on the body.
            for (const char* corner : {"r1_c1", "r1_c6", "r6_c1", "r6_c6"}) {
                const Vec3 at = jointOf(w.sheets()[0], corner);
                wallWorst = std::max(wallWorst, std::min(std::fabs(at.z - (6.0f - 0.01f - 0.02f)), std::fabs(at.y - 2.02f)));
            }
            for (const char* middle : {"r3_c3", "r3_c4", "r4_c3", "r4_c4"}) bodyOut = std::max(bodyOut, 6.0f - jointOf(w.sheets()[0], middle).z);
        }
        Check(ok && wallWorst <= 3e-3f && bodyOut > 0.25f && bodyOut < 0.6f,
              "the web-to-wall: the blanket's corners on the wall or the floor at its foot (worst " + std::to_string(wallWorst) + " m), its middle on the pinned body " + std::to_string(bodyOut) +
                  " m off the wall");
    }
    // A ped webbed against a surface that then moves (a vehicle's side: the wall is entity 40's): the frame is kept in the entity's space (0x16cbd70's
    // surface path) and the joints that lie on it go with it (0x16ced50); with the map's wall they stay where they are.
    for (const int entity : {40, 0}) {
        HostWebBlankets w(archives);
        Victim pinned;
        pinned.standing = true, pinned.wallEntity = entity;
        pinned.at = {5.0f, 2.0f, 6.0f - 0.165f};
        const Vec3 hero{5.0f, 2.0f, 2.0f};
        w.wall(7, {0.0f, 0.0f, -1.0f}, hero, pinned);
        for (int fr = 0; fr < 90; ++fr) w.frame(false, 0.0f, kDt, hero, pinned);
        if (w.sheets().size() != 1) {
            Check(false, "the moving surface: a blanket");
            continue;
        }
        const std::vector<Vec3> before = grid(w.sheets()[0]);
        const Vec3 root0 = jointOf(w.sheets()[0], w.sheets()[0].model->joints[0].name.c_str());
        // The surface and the ped pinned to it move 1.5 m along the wall and 0.6 m back in one second, then rest half a second.
        for (int fr = 0; fr < 90; ++fr) {
            if (fr < 60) {
                pinned.wallAt.x += 1.5f / 60.0f, pinned.wallAt.z += 0.6f / 60.0f;
                pinned.at.x += 1.5f / 60.0f, pinned.at.z += 0.6f / 60.0f;
            }
            w.frame(false, 0.0f, kDt, hero, pinned);
        }
        if (w.sheets().size() != 1) {
            Check(false, "the moving surface: the blanket is still there");
            continue;
        }
        const std::vector<Vec3> after = grid(w.sheets()[0]);
        const Vec3 root1 = jointOf(w.sheets()[0], w.sheets()[0].model->joints[0].name.c_str());
        int onWall = 0, wentAlong = 0, stayed = 0;
        for (size_t i = 0; i < before.size(); ++i) {
            if (std::fabs(before[i].z - (6.0f - 0.03f)) > 0.02f) continue;  // on the wall: the nudge and the lift off it
            ++onWall;
            wentAlong += std::hypot(after[i].x - before[i].x - 1.5f, after[i].y - before[i].y, after[i].z - before[i].z - 0.6f) < 0.03f;
            stayed += std::hypot(after[i].x - before[i].x, after[i].y - before[i].y, after[i].z - before[i].z) < 0.03f;
        }
        const float rootMoved = std::hypot(root1.x - root0.x - 1.5f, root1.y - root0.y, root1.z - root0.z - 0.6f);
        if (entity)
            Check(onWall >= 4 && wentAlong == onWall && rootMoved < 1e-3f,
                  "a ped webbed against a surface that moves 1.5 m along and 0.6 m back: the blanket's frame goes with it (" + std::to_string(rootMoved) + " m off) and so do the " +
                      std::to_string(wentAlong) + " of " + std::to_string(onWall) + " joints that lie on it");
        else
            Check(onWall >= 4 && wentAlong == 0 && rootMoved > 1.0f,
                  "against the map's wall the frame stays and none of the " + std::to_string(onWall) + " joints on the wall goes along (" + std::to_string(stayed) + " stay where they lay)");
    }
    // The blankets' own limit (0x16cc990): two blankets within 0.5 m become one. Two victims lying 0.3 m apart, the second webbed half a second after
    // the first, both from above (a steep direction: the newer blanket stays, the older dissolves over DissolveTime 0.5 s); 2 m apart both stay.
    for (const float gap : {0.3f, 2.0f}) {
        HostWebBlankets w(archives);
        Victim two;
        two.twin = true, two.twinAt = {two.at.x + gap * std::cos(two.yaw + 1.5708f), two.at.y, two.at.z + gap * std::sin(two.yaw + 1.5708f)};
        w.wall(7, {0.0f, 1.0f, 0.0f}, heroAt, two);
        for (int fr = 0; fr < 30; ++fr) w.frame(false, 0.0f, kDt, heroAt, two);
        w.wall(8, {0.0f, 1.0f, 0.0f}, heroAt, two);
        w.frame(false, 0.0f, kDt, heroAt, two);
        const bool both = w.sheets().size() == 2;
        int olderGone = -1;
        for (int fr = 1; fr < 90; ++fr) {
            w.frame(false, 0.0f, kDt, heroAt, two);
            bool older = false;
            for (const WebBlanketSheet& sheet : w.sheets()) older = older || sheet.ped == 7;
            if (!older && olderGone < 0) olderGone = fr;
        }
        const bool newerWhole = !w.sheets().empty() && w.sheets().back().ped == 8 && w.sheets().back().dissolve == 0.0f;
        if (gap < 0.5f)
            Check(both && newerWhole && w.sheets().size() == 1 && std::fabs(float(olderGone + 1) * kDt - 0.5f) < 0.06f,
                  "two blankets 0.3 m apart become one: the older is gone " + std::to_string(float(olderGone + 1) * kDt) + " s after the newer came, the newer lies whole");
        else
            Check(both && newerWhole && w.sheets().size() == 2 && olderGone < 0, "two blankets 2 m apart both lie");
    }
    // The web shell's end (0x16e7c60): it goes when the ped's web status has no build-up and no effect left.
    {
        HostWebBlankets w(archives);
        Victim ped3;
        w.shell(7, {0, 1.3f, 0});
        for (int fr = 0; fr < 60; ++fr) w.frame(false, 0.0f, kDt, heroAt, ped3);
        const bool worn = w.sheets().size() == 1 && w.sheets()[0].dissolve == 0.0f;
        ped3.held = false;
        int gone = -1;
        for (int fr = 0; fr < 60 && gone < 0; ++fr) {
            w.frame(false, 0.0f, kDt, heroAt, ped3);
            if (w.sheets().empty()) gone = fr;
        }
        Check(worn && std::fabs(float(gone + 1) * kDt - 0.5f) < 0.04f,
              "the web shell stays while the web status holds it and is gone " + std::to_string(float(gone + 1) * kDt) + " s after the status ran out");
        // The host's tracker has the hit's build-up an update after the hit: a shell the status has not taken yet stays; one it never takes goes.
        HostWebBlankets late(archives);
        Victim ped4;
        ped4.held = false;
        late.shell(7, {0, 1.3f, 0});
        for (int fr = 0; fr < 2; ++fr) late.frame(false, 0.0f, kDt, heroAt, ped4);
        ped4.held = true;
        for (int fr = 0; fr < 180; ++fr) late.frame(false, 0.0f, kDt, heroAt, ped4);
        const bool stays = late.sheets().size() == 1 && late.sheets()[0].dissolve == 0.0f;
        HostWebBlankets never(archives);
        never.shell(7, {0, 1.3f, 0});
        ped4.held = false;
        int last = -1;
        for (int fr = 0; fr < 90; ++fr) {
            never.frame(false, 0.0f, kDt, heroAt, ped4);
            if (!never.sheets().empty()) last = fr;
        }
        Check(stays && std::fabs(float(last + 1) * kDt - 0.6f) < 0.05f,
              "a shell whose status takes the hit two updates late is whole 3 s on; one the status never takes is gone after " + std::to_string(float(last + 1) * kDt) + " s");
    }
    // The Prius' JointHints (0x16cbd70): each hint the victim has goes to the grid joint nearest to it while the frame follows him (0.25 s); the
    // fake victim has three of the eight (igLoc_head, igLoc_RT_uparm, igLoc_LF_uparm). A hinted joint's ray is thrown at the hint's place.
    {
        HostWebBlankets w(archives);
        Victim lying;
        w.wall(7, {0.0f, 1.0f, 0.0f}, heroAt, lying);
        for (int fr = 0; fr < 90; ++fr) w.frame(false, 0.0f, kDt, heroAt, lying);
        int nearHints = 0;
        float worst = 0.0f;
        if (w.sheets().size() == 1) {
            const std::vector<Vec3> at = grid(w.sheets()[0]);
            for (const char* name : {"igLoc_head", "igLoc_RT_uparm", "igLoc_LF_uparm"}) {
                Vec3 hint;
                lying.bone(7, msm2::assets::NameHash(name), &hint);
                float best = 1e9f;
                for (const Vec3& p : at) best = std::min(best, std::hypot(p.x - hint.x, p.z - hint.z));
                nearHints += best < 0.2f, worst = std::max(worst, best);
            }
        }
        // (A hinted joint lies where its sweep's sphere of CollisionRadius 0.2 m touched the body's spheres about the hint, so up to their radius beside it.)
        Check(w.hinted() == 3 && nearHints == 3, std::to_string(w.hinted()) + " grid joints have a hint on a victim with three of the Prius' eight; a joint lies by each (the farthest " +
                                                     std::to_string(worst) + " m beside its hint)");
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
    CineChecks(archives);
    PropWebChecks(archives);
    BlanketChecks(archives);
    std::printf(fails ? "%d FAILED\n" : "all ok\n", fails);
    return fails ? 1 : 0;
}
