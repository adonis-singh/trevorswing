// HostWebWhip offline (gta/plugin/src/msm2host/webwhip.cpp): the hero's Web Whip state pair (HeroStateWebYankAndThrow, kind 0x13) over a fake World with one armed ped, the
// hero's real anim graph (GraphSwingAnim over the install: the clips' lengths, events, root motion) and the skill's config, against the whips of the takes dev/whip-2 .. whip-4
// (hooks wat_batch: the processor after each frame's batch; watl_check: the Local after each CheckTransitions).
//
// Run: each whip of the takes (uninterrupted: 100 frames or more; dev/whip-4 has three) is replayed at the take's own frame times (the recorded simulation dt of every frame, the
// game's 60 Hz with the hit pause inside the throw) with the ped at the distance that gives the take's yank duration (+0x344: the state's formula over the descriptor's
// 5 .. 30 m and 0.3 .. 0.6 s, which the data constructor holds; the distance is the one input taken from the take). The graph is advanced once per frame between CheckTransitions
// and the step, as Ported's animAdvance does; the Web Whip's button is held.
// Compared with the take, per whip (nothing is fitted: every number below is read from the install's graph, clip events and config):
//   - the phase sequence: yank (2) then throw (4), and the frames in each (the yank phase ends when the state clock passes +0x344 - +0x370, the throw phase when the clip
//     ends and the ground window takes the idle transition): the take's counts +- 1 (a state clock that adds the take's dt in the host's order and the engine's own order can differ
//     by one frame at a boundary) -- the host's are exactly the take's when the tolerance is not needed, and the numbers are printed;
//   - the clip classes asked of the graph: the take's +0x2d4 / +0x354, from the skill's config;
//   - the words the clips' configs give the state: +0x370 (0x96121a0b of the throw clip), +0x348 (0xa166aa82), +0x374 (0x654cd1bc), +0x378, +0x37c of the throw clip, and the
//     Local's transition window (start of each kind, end, lock, unlock, combo, mask) at the end of each phase against the take's Local after its CheckTransitions;
//   - the weapon leaves the ped's hand once, in the entry frame (the take's target batch, hook mi_a, starts the frame after), flying toward the hero.
// Reported, not checked: the take's time-scale window (the hit pause) relative to the entry. +0x2a4 / +0x2a8 at the throw's start are checked, but 0x11609d0 is INFERRED (the clip's
// StopWebLineEvent time), which the three takes' throw clip fit.
// Also run: the unarmed ped (no request) and a hand-back in the middle of the state.
// Usage: webwhip_host <recordings dir> <test set file> <anim graph dir> <MSM2 install> [session ...]
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

#include "mxcsr.h"
#include "recording.h"
#include "swing_anim_graph.h"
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
bool near(float a, float b, float tol) { return std::fabs(a - b) <= tol; }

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

// The ground transitions over the Local's window with no input held (the takes' case): AnimTransition's requests (a jump, a roll, a strike, the stick) are not pressed, so it takes
// the idle tail only once the layer has ended; the window's own times matter for those requests, compared with the take's separately.
struct FakeHooks final : WebWhipHooks {
    bool down = true;
    int windows = 0;
    uint32_t moverBits = 0;
    msm2::animgraph::Graph* graph = nullptr;
    bool groundWindow(const msm2::state::TransitionWindow& w, uint32_t mask) override {
        ++windows;
        if (!graph) return true;
        (void)w, (void)mask;
        return graph->LayerDuration(0) - graph->LayerTime(0) <= 0.0f;
    }
    void moverOr(uint32_t bits) override { moverBits |= bits; }
    void moverAnd(uint32_t keep) override { moverBits &= keep; }
    int moves = 0, faces = 0;
    Vec3 lastMove{}, lastFace{}, total{};
    void move(const Vec3& d) override { ++moves, lastMove = d, total = {total.x + d.x, total.y + d.y, total.z + d.z}; }
    void face(const Vec3& f) override { ++faces, lastFace = f; }
    bool whipButtonDown() override { return down; }
};

// One frame of a take: the state's words after the frame's batch, and the Local's window after the next CheckTransitions.
struct TakeFrame {
    uint64_t frame = 0;
    double dt = 0;
    uint8_t phase = 0;
    float yank = 0, release = 0, ramp = 0, rate = 0, speed = 0, f370 = 0, t2a4 = 0, t2a8 = 0;
    uint32_t yankClip = 0, throwClip = 0;
    float window[12]{};
    bool hasWindow = false;
};
struct Take {
    std::string session;
    uint64_t entry = 0;
    std::vector<TakeFrame> frames;
    bool miNext = false;  // the target's MeleeInteractable batch (hook mi_a) runs in the frame after the entry: the weapon hit was in the entry frame
    int count(uint8_t phase) const {
        int n = 0;
        for (const auto& f : frames) n += f.phase == phase;
        return n;
    }
    double timeOf(size_t i) const {  // game time from the entry to the start of frame i
        double t = 0;
        for (size_t k = 0; k < i; ++k) t += frames[k].dt;
        return t;
    }
};

// The takes' uninterrupted whips: runs of consecutive wat_batch frames of 100 or more.
std::vector<Take> takes(const std::string& dir, const std::string& session) {
    std::vector<Take> out;
    const ts::Recording rec = ts::Recording::load(dir + "/" + session, {"wat_batch", "watl_check", "mi_a"});
    if (!rec.hook_by_name("wat_batch")) return out;
    std::vector<uint64_t> miFrames;
    if (rec.hook_by_name("mi_a"))
        for (const auto& c : rec.calls("mi_a")) miFrames.push_back(c.frame);
    // The Local's window after the check of frame f (= the state of the end of frame f - 1's step).
    std::vector<std::pair<uint64_t, std::vector<float>>> windows;
    if (rec.hook_by_name("watl_check"))
        for (const auto& c : rec.calls("watl_check")) {
            const auto self = c.post_dump("self");
            if (self.size() < 0x438) continue;
            std::vector<float> w(12);
            std::memcpy(w.data(), self.data() + 0x344, 0x30);
            windows.emplace_back(c.frame, std::move(w));
        }
    uint64_t last = 0;
    Take cur;
    cur.session = session;
    auto flush = [&]() {
        if (cur.frames.size() >= 100) {
            for (const uint64_t m : miFrames) cur.miNext |= m == cur.entry + 1;
            out.push_back(cur);
        }
        cur = {};
        cur.session = session;
    };
    for (const auto& c : rec.calls("wat_batch")) {
        const auto post = c.post_dump("first");
        if (post.size() < 0x3a0) continue;
        if (!cur.frames.empty() && c.frame != last + 1) flush();
        last = c.frame;
        if (cur.frames.empty()) cur.entry = c.frame;
        TakeFrame f;
        f.frame = c.frame;
        f.dt = rec.frame(c.frame).dt_f64();
        f.phase = post[0x2fc];
        f.yank = ts::at<float>(post, 0x344), f.release = ts::at<float>(post, 0x348), f.ramp = ts::at<float>(post, 0x374), f.rate = ts::at<float>(post, 0x37c);
        f.speed = ts::at<float>(post, 0x378), f.f370 = ts::at<float>(post, 0x370), f.t2a4 = ts::at<float>(post, 0x2a4), f.t2a8 = ts::at<float>(post, 0x2a8);
        f.yankClip = ts::at<uint32_t>(post, 0x2d4), f.throwClip = ts::at<uint32_t>(post, 0x354);
        for (const auto& [wf, w] : windows)  // the check of the next frame sees this frame's step
            if (wf == c.frame + 1) std::copy(w.begin(), w.end(), f.window), f.hasWindow = true;
        cur.frames.push_back(f);
    }
    flush();
    return out;
}

struct Run {
    int frames = 0;
    std::vector<HostWebWhip::Words> words;
    std::vector<uint32_t> classes;
    int weaponFrame = -1, disarms = 0;
    Vec3 velocity{};
};

const Mat4 kHero = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};

// The ped distance that gives the take's yank duration: +0x344 = max((1 - 0.5) * t + f370, t) with t = 0.3 + 0.3 * clamp((dist - 5) / 25) (the data constructor's 5 .. 30 m and
// 0.3 .. 0.6 s; rate +0x378 = 1).
float pedDistance(const Take& t) {
    const float yank = t.frames[0].yank, f370 = t.frames[0].f370;
    // The first branch when (1 - 0.5) * t + f370 is the larger of the two, else t itself is the duration.
    float tt = 2.0f * (yank - f370);
    if (tt > yank) tt = yank;
    const float r = std::min(std::max((tt - 0.3f) / 0.3f, 0.0f), 1.0f);
    return 5.0f + 25.0f * r;
}

// One whip: request, enter, advance and step in frame 0, then check / advance / step until the state leaves; frame i has the take's frame i dt.
// takeDt: the dt of frame i (the last one repeats); null: 1/60 s.
Run whip(GraphSwingAnim& swing, const WebWhipPerk& perk, FakeWorld& world, FakeHooks& hooks, bool expectRequest, const std::vector<double>* takeDt, const char* name) {
    swing.reset();
    hooks.graph = &swing.heroGraph();
    HostWebWhip host;
    WebWhipFrame f;
    f.world = &world;
    f.hooks = &hooks;
    f.hero = kHero;
    f.anim = &swing;
    f.perk = &perk;
    const auto dtOf = [&](size_t i) { return takeDt ? (*takeDt)[std::min(i, takeDt->size() - 1)] : 1.0 / 60.0; };
    double now = dtOf(0);
    f.now = now, f.dt = float(dtOf(0));
    Run r;
    const bool asked = host.request(f, 7);
    check(asked == expectRequest, std::string(name) + ": the request on the " + (expectRequest ? "armed" : "unarmed") + " ped");
    if (!asked) return r;
    host.enter(f);
    swing.frameStart(f.dt);
    host.step(f);
    for (size_t i = 1; i < 2000 && host.active(); i++) {
        f.dt = float(dtOf(i));
        now += dtOf(i);
        f.now = now;
        if (host.check(f)) {
            host.exit(f);
            break;
        }
        swing.frameStart(f.dt);
        host.step(f);
    }
    check(!host.active(), std::string(name) + ": the state left within 30 s");
    const auto& t = host.trace();
    r.frames = t.frames, r.words = t.words, r.classes = t.classes, r.weaponFrame = t.weaponFrame, r.disarms = world.disarms, r.velocity = world.velocity;
    return r;
}

int count(const Run& r, uint8_t phase) {
    int n = 0;
    for (const auto& w : r.words) n += w.phase == phase;
    return n;
}
int lastOf(const std::vector<HostWebWhip::Words>& ws, uint8_t phase) {
    int at = -1;
    for (size_t i = 0; i < ws.size(); ++i)
        if (ws[i].phase == phase) at = int(i);
    return at;
}
int firstOf(const std::vector<HostWebWhip::Words>& ws, uint8_t phase) {
    for (size_t i = 0; i < ws.size(); ++i)
        if (ws[i].phase == phase) return int(i);
    return -1;
}
int lastOf(const Take& t, uint8_t phase) {
    int at = -1;
    for (size_t i = 0; i < t.frames.size(); ++i)
        if (t.frames[i].phase == phase) at = int(i);
    return at;
}
int firstOf(const Take& t, uint8_t phase) {
    for (size_t i = 0; i < t.frames.size(); ++i)
        if (t.frames[i].phase == phase) return int(i);
    return -1;
}

// The take's time-scale window (the hit pause inside the throw: dt well under the 60 Hz frame) relative to the entry, as frame indexes and seconds of game time.
void slowWindow(const Take& t) {
    int first = -1, floorFirst = -1, floorLast = -1, lastSlow = -1;
    for (size_t i = 0; i < t.frames.size(); ++i) {
        const double dt = t.frames[i].dt;
        if (dt < 0.0145) {
            if (first < 0) first = int(i);
            lastSlow = int(i);
        }
        if (dt < 0.0045) {
            if (floorFirst < 0) floorFirst = int(i);
            floorLast = int(i);
        }
    }
    if (first < 0) {
        std::printf("  time scale: none (every frame >= 14.5 ms)\n");
        return;
    }
    std::printf("  time scale (hit pause): ramps down from frame %d (%.4f s after the entry, %.4f s into the throw), floor (dt < 4.5 ms) frames %d .. %d (%.4f .. %.4f s, dt %.4f), "
                "back to normal after frame %d (%.4f s): %.4f s of game time in %d frames\n",
                first, t.timeOf(first), t.timeOf(first) - t.timeOf(firstOf(t, 4)), floorFirst, floorLast, t.timeOf(floorFirst), t.timeOf(floorLast + 1), t.frames[floorFirst].dt, lastSlow,
                t.timeOf(lastSlow + 1), t.timeOf(lastSlow + 1) - t.timeOf(first), lastSlow - first + 1);
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 5) {
        std::fprintf(stderr, "usage: webwhip_host <recordings dir> <test set file> <anim graph dir> <MSM2 install> [session ...]\n");
        return 2;
    }
    const std::string dir = argv[1];
    std::vector<std::string> sessions;
    for (int i = 5; i < argc; i++) sessions.push_back(argv[i]);
    if (sessions.empty()) sessions = {"dev/whip-2", "dev/whip-3", "dev/whip-4"};
    GameMxcsr game;
    std::vector<Take> ts_;
    for (const auto& s : sessions) {
        try {
            for (const Take& t : takes(dir, s)) ts_.push_back(t);
        } catch (const std::exception& e) {
            std::fprintf(stderr, "no recording %s (%s)\n", s.c_str(), e.what());
        }
    }
    check(!ts_.empty(), "at least one uninterrupted whip in the takes");

    GraphSwingAnim swing(argv[3], argv[4], "peter");
    const WebWhipPerk perk = LoadWebWhipPerk(swing.installArchives());
    std::printf("perk (the install's skill config): yank %08x, early throw %08x, late throw %08x, rate %g, attach scale %g\n", perk.yank, perk.earlyThrow, perk.lateThrow, perk.rateScale,
                perk.attachScale);

    for (const Take& t : ts_) {
        const std::string name = t.session + " entry " + std::to_string(t.entry);
        std::vector<double> dts;
        for (const auto& f : t.frames) dts.push_back(f.dt);
        FakeWorld world;
        world.ped.r[3] = {0.0f, 0.0f, pedDistance(t), 1.0f};
        FakeHooks hooks;
        Run r;
        try {
            r = whip(swing, perk, world, hooks, true, &dts, name.c_str());
        } catch (const std::exception& e) {
            check(false, name + ": the whip threw: " + e.what());
            return 1;
        }
        const int takeYank = t.count(2), takeThrow = t.count(4), hostYank = count(r, 2), hostThrow = count(r, 4);
        std::string seq;
        for (const auto& w : r.words)
            if (seq.empty() || seq.back() != char('0' + w.phase)) seq.push_back(char('0' + w.phase));
        std::printf("%s (ped %.2f m): take %zu frames (%d yank, %d throw, %.4f s); host %d frames (%d yank, %d throw), phases %s, weapon taken at frame %d\n", name.c_str(),
                    pedDistance(t), t.frames.size(), takeYank, takeThrow, t.timeOf(t.frames.size()), r.frames, hostYank, hostThrow, seq.c_str(), r.weaponFrame);
        slowWindow(t);
        std::printf("  root motion handed to the mover: total (%.3f, %.3f, %.3f) m over %d frames, last heading (%.3f, %.3f, %.3f)\n", hooks.total.x, hooks.total.y, hooks.total.z, hooks.moves,
                    hooks.lastFace.x, hooks.lastFace.y, hooks.lastFace.z);
        if (std::getenv("WEBWHIP_VERBOSE"))
            for (size_t i = 0; i < r.words.size() && i < 14; ++i)
                std::printf("    host frame %zu: phase %d 344 %g 370 %g 348 %g 374 %g 2a4 %g clip %.4f yank %08x throw %08x\n", i, r.words[i].phase, r.words[i].yankDuration, r.words[i].f370, r.words[i].release,
                            r.words[i].releaseRamp, r.words[i].t2a4, r.words[i].clipTime, r.words[i].yankClip, r.words[i].throwClip);
        check(seq == "24", name + ": the phase sequence is yank then throw (got " + seq + ")");
        check(std::abs(hostYank - takeYank) <= 1, name + ": the yank phase's frames, take " + std::to_string(takeYank) + ", host " + std::to_string(hostYank));
        check(std::abs(hostThrow - takeThrow) <= 1, name + ": the throw phase's frames, take " + std::to_string(takeThrow) + ", host " + std::to_string(hostThrow));
        check(std::abs(r.frames - int(t.frames.size())) <= 1, name + ": the state's frames");
        check(r.classes.size() == 2 && r.classes[0] == t.frames[0].yankClip && r.classes[1] == t.frames[0].throwClip, name + ": the clips asked of the graph are the take's pair");
        check(r.disarms == 1 && r.weaponFrame == 0, name + ": the weapon leaves the hand once, in the entry frame");
        check(t.miNext, name + ": the take's target batch starts the frame after the entry, as the weapon hit in the entry frame implies");
        check(hooks.moves == r.frames && hooks.faces == r.frames, name + ": the Local moves and faces the hero every frame (" + std::to_string(hooks.moves) + " / " + std::to_string(hooks.faces) + ")");
        check(std::isfinite(hooks.lastFace.x) && std::fabs(hooks.lastFace.x * hooks.lastFace.x + hooks.lastFace.y * hooks.lastFace.y + hooks.lastFace.z * hooks.lastFace.z - 1.0f) < 1e-3f,
              name + ": the heading it hands the driver is a unit vector");
        check(r.velocity.z < 0.0f, name + ": the weapon flies toward the hero");

        // The words the clips' configs give the state, at the last frame of each phase (the host's clip data against the take's recorded words).
        const int hy = lastOf(r.words, 2), ty = lastOf(t, 2), ht = lastOf(r.words, 4), tt = lastOf(t, 4);
        if (hy >= 0 && ty >= 0 && ht >= 0 && tt >= 0) {
            const auto& hw = r.words[ht];
            const auto& tw = t.frames[tt];
            std::printf("  throw words: host 344 %g 370 %g 348 %g 374 %g 378 %g 37c %g 2a4 %g 2a8 %g | take 344 %g 370 %g 348 %g 374 %g 378 %g 37c %g 2a4 %g 2a8 %g\n", hw.yankDuration,
                        hw.f370, hw.release, hw.releaseRamp, hw.speed, hw.rate, hw.t2a4, hw.t2a8, tw.yank, tw.f370, tw.release, tw.ramp, tw.speed, tw.rate, tw.t2a4, tw.t2a8);
            check(near(hw.f370, tw.f370, 1e-5f), name + ": +0x370 (event 0x96121a0b of the throw clip) host " + std::to_string(hw.f370) + ", take " + std::to_string(tw.f370));
            check(near(hw.yankDuration, tw.yank, 1e-4f), name + ": +0x344 the yank duration");
            check(near(hw.release, tw.release, 1e-5f), name + ": +0x348 (event 0xa166aa82 of the throw clip) host " + std::to_string(hw.release) + ", take " + std::to_string(tw.release));
            check(near(hw.releaseRamp, tw.ramp, 1e-5f), name + ": +0x374 (event 0x654cd1bc) host " + std::to_string(hw.releaseRamp) + ", take " + std::to_string(tw.ramp));
            // +0x2a4 / +0x2a8 at the throw's first frame (0x11609d0 on the throw clip; INFERRED as its StopWebLineEvent time).
            const int h4 = firstOf(r.words, 4), t4 = firstOf(t, 4);
            check(h4 >= 0 && t4 >= 0 && near(r.words[h4].t2a4, t.frames[t4].t2a4, 1e-5f) && near(r.words[h4].t2a8, t.frames[t4].t2a8, 1e-5f),
                  name + ": +0x2a4 / +0x2a8 at the throw's start, host " + std::to_string(r.words[h4].t2a4) + ", take " + std::to_string(t.frames[t4].t2a4));
            check(near(hw.speed, tw.speed, 1e-5f) && near(hw.rate, tw.rate, 1e-5f), name + ": +0x378 / +0x37c the perk's scales");
            // The Local's window at the end of each phase, as the take's Local holds it after the next check.
            for (const auto& [h, k, what] : {std::tuple<int, int, const char*>{hy, ty, "yank"}, {ht, tt, "throw"}}) {
                const auto& tf = t.frames[k];
                if (!tf.hasWindow) continue;
                float worst = 0;
                bool ok = true;
                for (int i = 0; i < 12; ++i) {
                    const float a = r.words[h].window[i], b = tf.window[i];
                    if (i == 11) {
                        uint32_t ma, mb;
                        std::memcpy(&ma, &a, 4), std::memcpy(&mb, &b, 4);
                        ok = ok && ma == mb;
                    } else if (!(std::fabs(a - b) <= 1e-4f * std::max(1.0f, std::fabs(b)))) {
                        ok = false;
                        worst = std::max(worst, std::fabs(a - b));
                    }
                }
                std::printf("  %s window: host start %g %g %g %g %g %g %g end %g lock %g unlock %g combo %g | take start %g %g %g %g %g %g %g end %g lock %g unlock %g combo %g\n", what,
                            r.words[h].window[0], r.words[h].window[1], r.words[h].window[2], r.words[h].window[3], r.words[h].window[4], r.words[h].window[5], r.words[h].window[6],
                            r.words[h].window[7], r.words[h].window[8], r.words[h].window[9], r.words[h].window[10], tf.window[0], tf.window[1], tf.window[2], tf.window[3], tf.window[4],
                            tf.window[5], tf.window[6], tf.window[7], tf.window[8], tf.window[9], tf.window[10]);
                check(ok, name + ": the Local's transition window at the end of the " + what + " phase (worst difference " + std::to_string(worst) + ")");
            }
        }
    }

    // An unarmed ped is not whipped.
    {
        FakeWorld bare;
        bare.weapon = 0;
        FakeHooks hooks2;
        whip(swing, perk, bare, hooks2, false, nullptr, "unarmed");
        check(bare.disarms == 0, "an unarmed ped is not disarmed");
    }

    // A hand-back to GTA in the middle of the state (a phone call, a vehicle): the state is gone, a new whip can be requested.
    {
        swing.reset();
        FakeWorld w3;
        FakeHooks hooks3;
        hooks3.graph = &swing.heroGraph();
        HostWebWhip host;
        WebWhipFrame f;
        f.world = &w3, f.hooks = &hooks3, f.hero = kHero, f.dt = 1.0f / 60.0f, f.anim = &swing, f.perk = &perk;
        check(host.request(f, 7), "the request before the hand-back");
        host.enter(f);
        swing.frameStart(f.dt);
        host.step(f);
        for (int i = 1; i < 20; i++) {
            f.now = i * double(f.dt);
            check(!host.check(f), "no transition in the middle of the yank");
            swing.frameStart(f.dt);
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
