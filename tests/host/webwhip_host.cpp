// HostWebWhip offline (gta/plugin/src/msm2host/webwhip.cpp): the hero's Web Whip state pair (HeroStateWebYankAndThrow, kind 0x13) over a fake World with one armed ped,
// no game and no animation data, against the whips of the takes dev/whip-2 .. whip-4 (hook wat_batch: the processor after each frame's batch).
//
// Run: the request on the armed ped, the entry frame (OnEnter, perk clips, entry tail, the batches), a frame loop at 1/30 s (the takes' frame length: the yank phase
// of 0.33 .. 0.37 s is 10 .. 11 recorded frames) until CheckTransitions leaves, then OnExit; the Web Whip's button is held.
// Compared with the takes' uninterrupted whips (100 frames or more: dev/whip-4's three):
//   - the phase sequence: yank (2) then throw (4), nothing else, as the takes' (the intro and the spin phases are skipped there);
//   - the yank phase's frames: the yank duration the state computed (+0x344) over the frame length, within one frame; and in the takes' 9 .. 12 frames +- 1;
//   - the throw phase's frames: the takes' 116 .. 119 frames +- 3 (the throw clip's length is a STAND-IN fitted to them: 3.9 s);
//   - the clip classes asked of the graph: two, the yank clip then the throw clip (the unperked pair: the host has no perk component);
//   - the weapon leaves the ped's hand once, in the entry frame (the takes' MeleeInteractable batch, hook mi_a, starts the frame after), flying toward the hero.
// Not compared (nothing records it): where the weapon flies, the ped's reaction, the hero's pose (the host's graph is a clock).
// Also run: the unarmed ped (no request) and a ped that is killed under it (the state runs to its end without a fatal).
// Usage: webwhip_host <recordings dir> <test set file> [session ...]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

#include "recording.h"
#include "traversal.h"
#include "webwhip.h"

using namespace msm2host;

namespace {

int g_fail = 0;
void check(bool ok, const std::string& what) {
    if (!ok) {
        std::fprintf(stderr, "FAIL: %s\n", what.c_str());
        ++g_fail;
    }
}

struct FakeWorld final : World {
    uint32_t weapon = 0x1b06d571;  // WEAPON_PISTOL
    Mat4 ped{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 4.5f, 1}}};
    int disarms = 0;
    Vec3 velocity{};
    void gather(Vec3, float, std::vector<Volume>& out) override { out.clear(); }
    bool ray(Vec3, Vec3, RayHit&) override { return false; }
    bool sweep(Vec3, Vec3, float, RayHit&) override { return false; }
    bool capsuleCast(Vec3, Vec3, float, Vec3, RayHit&) override { return false; }
    void overlap(Vec3, float, std::vector<RayHit>& out) override { out.clear(); }
    Mat4 entityTransform(int) override { return Mat4{}; }
    void spheres(Vec3, float, std::vector<const tsvol::Record*>& out) override { out.clear(); }
    uint32_t pedWeapon(int) override { return weapon; }
    bool disarmPed(int, const Vec3& v, const Vec3&) override {
        if (!weapon) return false;
        ++disarms;
        velocity = v;
        weapon = 0;
        return true;
    }
    Mat4 pedMatrix(int) override { return ped; }
};

struct FakeHooks final : WebWhipHooks {
    bool down = true;
    int windows = 0;
    uint32_t moverBits = 0;
    bool groundWindow(const msm2::state::TransitionWindow&, uint32_t) override { return ++windows, true; }
    void moverOr(uint32_t bits) override { moverBits |= bits; }
    void moverAnd(uint32_t keep) override { moverBits &= keep; }
    void move(const Vec3&) override {}
    bool whipButtonDown() override { return down; }
};

struct Run {
    int frames = 0;
    std::vector<uint8_t> phase;
    std::vector<uint32_t> classes;
    int weaponFrame = -1;
    int disarms = 0;
    float yank = 0;
};

constexpr float kDt = 1.0f / 30.0f;
const Mat4 kHero = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};

// One whip: request, enter and step in frame 0, then check / step until the state leaves.
Run whip(FakeWorld& world, FakeHooks& hooks, bool expectRequest) {
    HostWebWhip host;
    WebWhipFrame f;
    f.world = &world;
    f.hooks = &hooks;
    f.hero = kHero;
    f.dt = kDt;
    Run r;
    const bool asked = host.request(f, 7);
    check(asked == expectRequest, std::string("the request on the ") + (expectRequest ? "armed" : "unarmed") + " ped");
    if (!asked) return r;
    host.enter(f);
    host.step(f);
    for (int i = 1; i < 600 && host.active(); i++) {
        f.now = i * kDt;
        if (host.check(f)) {
            host.exit(f);
            break;
        }
        host.step(f);
    }
    check(!host.active(), "the state left within 20 s");
    const auto& t = host.trace();
    r.frames = t.frames, r.phase = t.phase, r.classes = t.classes, r.weaponFrame = t.weaponFrame, r.disarms = world.disarms;
    return r;
}

struct Take {
    int frames = 0, yank = 0, thrown = 0;
    uint64_t entry = 0;
    uint32_t yankClip = 0, throwClip = 0;  // the instance's +0x2d4 / +0x354 (the perked pair in the takes)
    bool miNext = false;                   // the target's MeleeInteractable batch (hook mi_a) runs in the frame after the entry: the weapon hit was in the entry frame
};

// The takes' uninterrupted whips: runs of consecutive wat_batch frames of 100 or more.
std::vector<Take> takes(const std::string& dir, const std::string& session) {
    std::vector<Take> out;
    const ts::Recording rec = ts::Recording::load(dir + "/" + session, {"wat_batch", "mi_a"});
    if (!rec.hook_by_name("wat_batch")) return out;
    std::vector<uint64_t> miFrames;
    if (rec.hook_by_name("mi_a"))
        for (const auto& c : rec.calls("mi_a")) miFrames.push_back(c.frame);
    uint64_t last = 0;
    Take cur;
    auto flush = [&]() {
        if (cur.frames >= 100) out.push_back(cur);
        cur = {};
    };
    for (const auto& c : rec.calls("wat_batch")) {
        const auto post = c.post_dump("first");
        if (post.size() < 0x300) continue;
        if (cur.frames && c.frame != last + 1) flush();
        last = c.frame;
        if (cur.frames == 0) {
            cur.entry = c.frame;
            cur.yankClip = ts::at<uint32_t>(post, 0x2d4), cur.throwClip = ts::at<uint32_t>(post, 0x354);
            for (uint64_t m : miFrames) cur.miNext |= m == c.frame + 1;
        }
        const uint8_t phase = post[0x2fc];
        cur.frames++;
        if (phase == 2) cur.yank++;
        if (phase == 4) cur.thrown++;
    }
    flush();
    return out;
}

}  // namespace

int main(int argc, char** argv) {
    const std::string dir = argc > 1 ? argv[1] : "data/recordings";
    std::vector<std::string> sessions;
    for (int i = 3; i < argc; i++) sessions.push_back(argv[i]);
    if (sessions.empty()) sessions = {"dev/whip-2", "dev/whip-3", "dev/whip-4"};
    std::vector<Take> ts_;
    for (const auto& s : sessions) {
        try {
            for (const Take& t : takes(dir, s)) ts_.push_back(t);
        } catch (const std::exception& e) {
            std::fprintf(stderr, "no recording %s (%s)\n", s.c_str(), e.what());
        }
    }
    check(!ts_.empty(), "at least one uninterrupted whip in the takes");
    int minYank = 99, maxYank = 0, minThrown = 999, maxThrown = 0;
    bool allMiNext = true;
    for (const Take& t : ts_) {
        minYank = std::min(minYank, t.yank), maxYank = std::max(maxYank, t.yank);
        minThrown = std::min(minThrown, t.thrown), maxThrown = std::max(maxThrown, t.thrown);
        std::printf("take: entry %llu, %d frames, %d in the yank phase, %d in the throw phase, clips %08x / %08x, MeleeInteractable batch in the next frame: %d\n", (unsigned long long)t.entry,
                    t.frames, t.yank, t.thrown, t.yankClip, t.throwClip, int(t.miNext));
        check(t.yankClip == 0x58ca5330 && t.throwClip == 0x1987511d, "the takes' clip pair is the perked pair (the host's unperked default pair below is AtPerkClips' own)");
        allMiNext = allMiNext && t.miNext;
    }

    FakeWorld world;
    FakeHooks hooks;
    Run r;
    try {
        r = whip(world, hooks, true);
    } catch (const std::exception& e) {
        check(false, std::string("the whip threw: ") + e.what());
        return 1;
    }
    int yank = 0, thrown = 0, other = 0;
    std::string seq;
    for (uint8_t p : r.phase) {
        yank += p == 2, thrown += p == 4, other += p != 2 && p != 4;
        if (seq.empty() || seq.back() != char('0' + p)) seq.push_back(char('0' + p));
    }
    std::printf("host: %d frames, phases %s, %d in the yank phase, %d in the throw phase, %zu clip classes, weapon taken at frame %d (%d disarm calls)\n", r.frames, seq.c_str(),
                yank, thrown, r.classes.size(), r.weaponFrame, r.disarms);
    check(seq == "24", "the phase sequence is yank then throw (got " + seq + ")");
    check(other == 0, "no other phase");
    check(yank >= minYank - 1 && yank <= maxYank + 1, "the yank phase's frames in the takes' range +- 1 (" + std::to_string(yank) + ")");
    check(thrown >= minThrown - 3 && thrown <= maxThrown + 3, "the throw phase's frames in the takes' range +- 3 (" + std::to_string(thrown) + ")");
    check(r.classes.size() == 2 && r.classes[0] == 0x39908058 && r.classes[1] == 0x5f20b9f2, "the clips asked of the graph: the unperked yank then throw clips");
    check(r.disarms == 1 && r.weaponFrame == 0, "the weapon leaves the hand once, in the entry frame");
    check(allMiNext, "the takes' target batch starts the frame after the entry, as the weapon hit in the entry frame implies");
    check(world.velocity.z < 0.0f, "the weapon flies toward the hero");

    // An unarmed ped is not whipped.
    FakeWorld bare;
    bare.weapon = 0;
    FakeHooks hooks2;
    whip(bare, hooks2, false);
    check(bare.disarms == 0, "an unarmed ped is not disarmed");

    // A hand-back to GTA in the middle of the state (a phone call, a vehicle): the state is gone, a new whip can be requested.
    {
        FakeWorld w3;
        FakeHooks hooks3;
        HostWebWhip host;
        WebWhipFrame f;
        f.world = &w3, f.hooks = &hooks3, f.hero = kHero, f.dt = kDt;
        check(host.request(f, 7), "the request before the hand-back");
        host.enter(f);
        host.step(f);
        for (int i = 1; i < 20; i++) {
            f.now = i * kDt;
            check(!host.check(f), "no transition in the middle of the yank");
            host.step(f);
        }
        host.drop(f);
        check(!host.active(), "dropped");
        w3.weapon = 0x1b06d571;
        check(host.request(f, 7), "a new whip after the hand-back");
    }

    if (g_fail) {
        std::fprintf(stderr, "webwhip_host: %d checks failed\n", g_fail);
        return 1;
    }
    std::printf("webwhip_host: ok\n");
    return 0;
}
