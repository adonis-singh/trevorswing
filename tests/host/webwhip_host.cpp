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
//   - the weapon leaves the ped's hand once, in the entry frame (the take's target batch, hook mi_a, starts the frame after); the weapon's path (whipweapon.h): stages hand / hold / carry /
//     flight / done, the carry's place against the take's WebAttachedMotion position in the hero's axes (mean distance to the pose's igLoc_RT_webEnd over the throw phase, per frame with
//     WEBWHIP_VERBOSE=1), the release frame against the end of the take's WebAttachedMotion (equal in all three whips), the strike frame against the MeleeInteractable's impact flag (whip 1 only),
//     the ped held from the take to the strike and struck once, the prop dropped, and the fly back modifier (0x129a0f0) over the install's PerSpinData entry 0.
// Reported, not checked: the take's time-scale window (the hit pause) relative to the entry. +0x2a4 / +0x2a8 at the throw's start are checked, but 0x11609d0 is INFERRED (the clip's
// StopWebLineEvent time), which the three takes' throw clip fit.
// Also run: the unarmed ped (no request) and a hand-back in the middle of the state.
// The web throw (HostWebWhip::requestObject; no take has it): a car, a tank and a helicopter sized vehicle and an unarmed ped through the state's own flow at 60 Hz, the hero
// turned by the facing the Local hands the mover: the phases (a vehicle: the line 0, the prepare clip with the install's hold 1, the yank 2, the spin 3, the throw 4; a ped:
// 2, 3, 4), the spin loops for the button held and let go, the hit test's frame, the target's place every frame against the pose's web end (bearing, clearance from the hero,
// height), the turns round the hero, the release frame against +0x348, the throw's velocity against the kinetic multiplier of the install's PerSpinData, one throw call,
// the classes the ped is told, the hero's facing at the release against the aim, a hold cut short and a hand-back.
// Usage: webwhip_host <recordings dir> <test set file> <anim graph dir> <MSM2 install> [session ...]
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

#include "mxcsr.h"
#include "msm2/assets.h"
#include "msm2/math.h"
#include "msm2/pose.h"
#include "recording.h"
#include "swing_anim_graph.h"
#include "traversal.h"
#include "webwhip.h"
#include "throwaim.h"
#include "whipcarry.h"
#include "whipweapon.h"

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
    int takes = 0, drops = 0;
    Vec3 hand{0.3f, 1.0f, 4.4f};  // the ped's weapon in its hand
    std::vector<Mat4> placed;     // the weapon's matrix each time the host placed it
    Vec3 droppedAt{};
    void gather(Vec3, float, std::vector<Volume>& out) override { out.clear(); }
    bool ray(Vec3, Vec3, RayHit&) override { return false; }
    bool sweep(Vec3, Vec3, float, RayHit&) override { return false; }
    bool capsuleCast(Vec3, Vec3, float, Vec3, RayHit&) override { return false; }
    void overlap(Vec3, float, std::vector<RayHit>& out) override { out.clear(); }
    Mat4 entityTransform(int) override { return Mat4{}; }
    void spheres(Vec3, float, std::vector<const tsvol::Record*>& out) override { out.clear(); }
    uint32_t pedWeapon(int) override { return weapon; }
    WeaponTaken takeWeapon(int) override {
        if (!weapon) return {};
        ++takes;
        weapon = 0;
        WeaponTaken w;
        w.taken = true, w.handle = 77, w.hand = hand;
        return w;
    }
    void placeWeapon(uint32_t handle, const Mat4& m) override {
        if (handle == 77) placed.push_back(m);
    }
    void dropWeapon(uint32_t handle, const Vec3&) override {
        if (handle != 77) return;
        ++drops;
        droppedAt = {placed.back().r[3].x, placed.back().r[3].y, placed.back().r[3].z};
    }
    Mat4 pedMatrix(int) override { return ped; }
    // The web throw's target: entity 7 the ped (carryable when it holds nothing), entity 9 a vehicle of the box below, moved exactly where the host sends it.
    Carryable vehicle{Carryable::Kind::Vehicle, 2.3f, 0.7f, {0.0f, 0.7f, 8.0f}};
    int carryTakes = 0, carryThrows = 0, carryDrops = 0;
    std::vector<Vec3> carryMoves;
    std::vector<float> carryTurns;
    Vec3 thrown{};
    Carryable carryable(int e) override {
        if (e == 9) return vehicle;
        if (e == 7 && !weapon) return {Carryable::Kind::Ped, 0.4f, 0.9f, {ped.r[3].x, ped.r[3].y, ped.r[3].z}};
        return {};
    }
    void carryTake(int e) override { carryTakes += e == 9; }
    void carryMove(int e, const Vec3& to, float, float turn) override {
        if (e != 9) return;
        vehicle.pos = to;
        carryMoves.push_back(to), carryTurns.push_back(turn);
    }
    void carryThrow(int e, const Vec3& v) override {
        if (e == 9) ++carryThrows, thrown = v;
    }
    void carryDrop(int e) override { carryDrops += e == 9; }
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
    void face(const Vec3& f, bool exact) override { ++faces, lastFace = f, exacts += exact; }
    int exacts = 0;
    bool whipButtonDown() override { return down; }
    Vec3 aim{};
    float drift = 0.0f, turned = 0.0f;  // the camera turns by `drift` radians (about up) every time the state asks for the aim after the first `driftFrom` asks
    int asks = 0, driftFrom = 0;
    Vec3 lastAim{};
    // The camera, looking along `aim` turned by `turned` about up, standing 4 m behind the origin. The state asks once a frame from its yank on.
    Mat4 camera() override {
        turned += asks++ >= driftFrom ? drift : 0.0f;
        lastAim = {aim.x * std::cos(turned) + aim.z * std::sin(turned), 0.0f, -aim.x * std::sin(turned) + aim.z * std::cos(turned)};
        Mat4 m{};
        m.r[0] = {lastAim.z, 0.0f, -lastAim.x, 0.0f}, m.r[1] = {0.0f, 1.0f, 0.0f, 0.0f}, m.r[2] = {lastAim.x, 0.0f, lastAim.z, 0.0f};
        m.r[3] = {-4.0f * lastAim.x, 1.7f, -4.0f * lastAim.z, 1.0f};
        return m;
    }
};

// The ped's side: the whip's calls only (the synced ones are not used by the state).
struct FakeGuests final : MeleeGuests {
    int holds = 0, strikes = 0, releases = 0;
    Vec3 strikeDir{};
    void weaponHold(int) override { ++holds; }
    void weaponStrike(int, const Vec3& d, float kinetic) override { ++strikes, strikeDir = d, strikeKinetic = kinetic; }
    float strikeKinetic = 0;
    void weaponRelease(int) override { ++releases; }
    // The web throw's ped: the classes it was told in order, its matrices, its throw.
    std::vector<uint32_t> carryClasses;
    std::vector<Mat4> carryPlaces;
    std::vector<float> carryPhases;
    int carryThrows = 0, carryAborts = 0;
    Vec3 carryDir{};
    void carryBegin(int, uint32_t cls) override { carryClasses.push_back(cls); }
    void carryClass(int, uint32_t cls) override { carryClasses.push_back(cls); }
    void carryPlace(int, const Mat4& m, float phase) override { carryPlaces.push_back(m), carryPhases.push_back(phase); }
    float carryDist = 0, carryRise = 0;
    Vec3 carryThrow(int, const Vec3& d, float dist, float rise) override {
        ++carryThrows, carryDir = d, carryDist = dist, carryRise = rise;
        return {};
    }
    void carryAbort(int) override { ++carryAborts; }
    void moveStart(int, const msm2::melee::DamagePacket&, const uint8_t*) override {}
    void webWall(int, const uint8_t*) override {}
    SyncedActor* syncBegin(int, uint32_t, uint32_t) override { return nullptr; }
    void syncPlace(int, const Mat4&) override {}
    void syncEnd(int, bool) override {}
    bool syncActive(int) const override { return false; }
    SyncedActor* syncPreview(int, uint32_t, SyncJoin) override { return nullptr; }
    void syncRefresh(int) override {}
    bool syncDriven(int) const override { return false; }
    void syncPreviewEnd(int) override {}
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
    // The weapon's WebAttachedMotion (hook wam_a, pre): its position (+0xd0) in the hero's own axes (the hero's matrix of hook nav_hero), valid in the frames the component runs.
    bool hasWam = false;
    Vec3 wamLocal{};
};
struct Take {
    std::string session;
    uint64_t entry = 0;
    std::vector<TakeFrame> frames;
    int wamEnd = -1, strike = -1;  // frames after the entry: the weapon's WebAttachedMotion runs through wamEnd (the release), its MeleeInteractable's +0x2a0 turns 1 at strike (the impact)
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
    const ts::Recording rec = ts::Recording::load(dir + "/" + session, {"wat_batch", "watl_check", "mi_a", "mi_b", "wam_a", "nav_hero"});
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
    std::map<uint64_t, Vec3> wamLocal;
    if (rec.hook_by_name("wam_a") && rec.hook_by_name("nav_hero")) {
        std::map<uint64_t, std::array<float, 16>> hero;
        for (const auto& c : rec.calls("nav_hero")) {
            const auto xf = c.pre_dump("xf");
            if (xf.size() >= 0x40) std::memcpy(hero[c.frame].data(), xf.data(), 0x40);
        }
        for (const auto& c : rec.calls("wam_a")) {
            const auto w = c.pre_dump("first");
            const auto h = hero.find(c.frame);
            if (w.size() < 0x208 || h == hero.end()) continue;
            const float* m = h->second.data();
            const Vec3 d{ts::at<float>(w, 0xd0) - m[12], ts::at<float>(w, 0xd4) - m[13], ts::at<float>(w, 0xd8) - m[14]};
            wamLocal[c.frame] = {d.x * m[0] + d.y * m[1] + d.z * m[2], d.x * m[4] + d.y * m[5] + d.z * m[6], d.x * m[8] + d.y * m[9] + d.z * m[10]};
        }
    }
    // The weapon's MeleeInteractable by its owner actor (+0x10): hook mi_a runs once, in the frame after the entry, on the new component; hook mi_b's first item is the weapon's only
    // while no older component precedes it in the list (the first whip of a take), so a take whose first item has another owner has no impact frame.
    std::map<uint64_t, uint64_t> miOwner;
    for (const auto& c : rec.hook_by_name("mi_a") ? rec.calls("mi_a") : std::vector<ts::Call>{}) {
        const auto mi = c.pre_dump("first");
        if (mi.size() >= 0x18) miOwner[c.frame] = ts::at<uint64_t>(mi, 0x10);
    }
    std::map<uint64_t, uint32_t> miImpact;  // frame -> the first MeleeInteractable's +0x2a0 (hook mi_b), keyed with its owner
    std::map<uint64_t, uint64_t> miFirstOwner;
    if (rec.hook_by_name("mi_b"))
        for (const auto& c : rec.calls("mi_b")) {
            const auto mi = c.pre_dump("first");
            if (mi.size() < 0x2a4) continue;
            miImpact[c.frame] = ts::at<uint32_t>(mi, 0x2a0);
            miFirstOwner[c.frame] = ts::at<uint64_t>(mi, 0x10);
        }
    uint64_t last = 0;
    Take cur;
    cur.session = session;
    auto flush = [&]() {
        if (cur.frames.size() >= 100) {
            for (const uint64_t m : miFrames) cur.miNext |= m == cur.entry + 1;
            for (size_t i = 0; i < cur.frames.size(); ++i) {
                if (cur.frames[i].hasWam) cur.wamEnd = int(i);
                const auto own = miOwner.find(cur.entry + 1);
                if (cur.strike < 0 && cur.wamEnd >= 0 && int(i) >= cur.wamEnd + 5 && own != miOwner.end()) {  // a 0 to 1 turn at least five frames after the release (whip 2's flag is 1 from the release's next frame on: not recorded)
                    const auto it = miImpact.find(cur.entry + i);
                    const auto before = miImpact.find(cur.entry + i - 1);
                    if (it != miImpact.end() && it->second == 1 && before != miImpact.end() && before->second == 0 && miFirstOwner[cur.entry + i] == own->second) cur.strike = int(i);
                }
            }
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
        if (const auto w = wamLocal.find(c.frame); w != wamLocal.end()) f.hasWam = true, f.wamLocal = w->second;
        cur.frames.push_back(f);
    }
    flush();
    return out;
}

struct Run {
    int frames = 0;
    std::vector<HostWebWhip::Words> words;
    std::vector<uint32_t> classes;
    int weaponFrame = -1, releaseFrame = -1, strikeFrame = -1;
    int takes = 0, drops = 0, holds = 0, strikes = 0, releases = 0;
    Vec3 strikeDir{}, droppedAt{};
    float strikeKinetic = 0, flybackKinetic = 0, flybackThrowDamage = 0;
    std::vector<Vec3> weaponPos;
    std::vector<uint8_t> weaponStage;
    std::vector<std::array<Vec3, 2>> webEnd;  // igLoc_LF_webEnd / igLoc_RT_webEnd of the hero's pose after each frame's advance (the hero at the origin, unrotated: the hero's own axes)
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
Run whip(GraphSwingAnim& swing, const WebWhipPerk& perk, FakeWorld& world, FakeHooks& hooks, FakeGuests& guests, bool expectRequest, const std::vector<double>* takeDt, const char* name) {
    swing.reset();
    hooks.graph = &swing.heroGraph();
    HostWebWhip host;
    WebWhipFrame f;
    f.world = &world;
    f.guests = &guests;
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
    const auto webEnds = [&]() {
        std::array<Vec3, 2> e{};
        if (const msm2::pose::Pose* pose = swing.nativePose())
            for (int i = 0; i < 2; ++i) {
                const Mat4 m = msm2::Mul(pose->Locator(swing.nativeRig(), msm2::assets::NameHash(i ? "igLoc_RT_webEnd" : "igLoc_LF_webEnd")), f.hero);
                e[i] = {m.r[3].x, m.r[3].y, m.r[3].z};
            }
        r.webEnd.push_back(e);
    };
    webEnds();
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
        webEnds();
    }
    check(!host.active(), std::string(name) + ": the state left within 30 s");
    const auto& t = host.trace();
    r.frames = t.frames, r.words = t.words, r.classes = t.classes, r.weaponFrame = t.weaponFrame, r.releaseFrame = t.releaseFrame, r.strikeFrame = t.strikeFrame, r.takes = world.takes, r.drops = world.drops,
    r.holds = guests.holds, r.strikes = guests.strikes, r.releases = guests.releases, r.strikeDir = guests.strikeDir, r.strikeKinetic = guests.strikeKinetic, r.flybackKinetic = t.flybackKinetic, r.flybackThrowDamage = t.flybackThrowDamage, r.droppedAt = world.droppedAt, r.weaponPos = t.weaponPos,
    r.weaponStage = t.weaponStage;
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

// ---- the web throw (HostWebWhip::requestObject): no take has it; the state's own numbers from the install are printed and the host's side checked.
struct ThrowRun {
    bool asked = false, left = false;
    HostWebWhip::Trace t;
    std::vector<Vec3> webEnd;   // igLoc_RT_webEnd after each frame (world; the hero at the origin)
    std::vector<Vec3> faces;    // the facing the Local handed the mover after each frame
    float turned = 0.0f;        // the carried target's bearing about the hero, summed from the hit test to the release (radians)
    int count(uint8_t phase) const {
        int n = 0;
        for (const auto& w : t.words) n += w.phase == phase;
        return n;
    }
    int first(uint8_t phase) const {
        for (size_t i = 0; i < t.words.size(); ++i)
            if (t.words[i].phase == phase) return int(i);
        return -1;
    }
};

// entity: 9 the vehicle, 7 the ped; the button is down for `held` seconds from the request (< 0: to the end); 60 Hz. The hero turns to the facing the Local hands the
// mover each frame (Ported: moverFacing), so the spin clip's root rotation carries the web end round him.
ThrowRun webThrow(GraphSwingAnim& swing, const WebWhipPerk& perk, FakeWorld& world, FakeHooks& hooks, FakeGuests& guests, int entity, float held, const char* name) {
    swing.reset();
    hooks.graph = &swing.heroGraph();
    HostWebWhip host;
    WebWhipFrame f;
    f.world = &world, f.guests = &guests, f.hooks = &hooks, f.hero = kHero, f.anim = &swing, f.perk = &perk;
    f.dt = 1.0f / 60.0f;
    double now = f.dt;
    f.now = now;
    ThrowRun r;
    hooks.down = true;
    r.asked = host.requestObject(f, entity);
    if (!r.asked) return r;
    host.enter(f);
    swing.frameStart(f.dt);
    host.step(f);
    const auto after = [&]() {
        Vec3 e{};
        if (const msm2::pose::Pose* pose = swing.nativePose()) {
            const Mat4 m = msm2::Mul(pose->Locator(swing.nativeRig(), msm2::assets::NameHash("igLoc_RT_webEnd")), f.hero);
            e = {m.r[3].x, m.r[3].y, m.r[3].z};
        }
        r.webEnd.push_back(e), r.faces.push_back(hooks.lastFace);
        const Vec3 d = hooks.lastFace;
        const float l = std::sqrt(d.x * d.x + d.z * d.z);
        if (hooks.faces && l > 1e-4f) {
            f.hero.r[2] = {d.x / l, 0.0f, d.z / l, 0.0f};
            f.hero.r[0] = {d.z / l, 0.0f, -d.x / l, 0.0f};
        }
    };
    after();
    for (size_t i = 1; i < 3000 && host.active(); i++) {
        now += f.dt;
        f.now = now;
        hooks.down = held < 0.0f || now < double(held);
        if (host.check(f)) {
            host.exit(f);
            break;
        }
        swing.frameStart(f.dt);
        host.step(f);
        after();
    }
    r.left = !host.active();
    check(r.left, std::string(name) + ": the state left within 50 s");
    r.t = host.trace();
    for (int i = std::max(r.t.weaponFrame, 0) + 1; r.t.weaponFrame >= 0 && i < (r.t.releaseFrame < 0 ? r.t.frames : r.t.releaseFrame); ++i) {
        const Vec3 a = r.t.carryPos[size_t(i - 1)], b = r.t.carryPos[size_t(i)];
        r.turned += std::remainder(std::atan2(b.x, b.z) - std::atan2(a.x, a.z), 6.2831853f);
    }
    std::printf("%s: %d frames, phases 0..4: %d / %d / %d / %d / %d, the hit test at frame %d, the release at %d, spins %u, classes", name, r.t.frames, r.count(0), r.count(1), r.count(2), r.count(3),
                r.count(4), r.t.weaponFrame, r.t.releaseFrame, r.t.words.empty() ? 0u : r.t.words.back().spins);
    for (const uint32_t c : r.t.classes) std::printf(" %08x", c);
    std::printf("\n");
    return r;
}

float hlen(const Vec3& v) { return std::sqrt(v.x * v.x + v.z * v.z); }

// The horizontal heading (unit) from `from` (the hero at the origin) to the aim point throwaim.h gives in these tests: 30 m ahead along `aim`.
Vec3 aimHeading(const Vec3& from, const Vec3& aim) {
    const Vec3 d{aim.x * throwaim::kDefaultDistance - from.x, 0.0f, aim.z * throwaim::kDefaultDistance - from.z};
    return d * (1.0f / hlen(d));
}

// The user's notes on the web throw (2026-10-13, clip 06): "a clean round motion around him and then throw (theres jitter)". The carried target's path from the hit test
// to the release (r.t.carryPos, the hero fixed at the origin): once the pull is over (stage Carry) a circle of constant radius and height; its bearing advances in one
// sense only and by small steps (no reversal, no jump); it starts where the pull ended; and its last place is where the circle's tangent is the heading to the aim point
// (OURS, throwaim.h: the camera's centre ray finds nothing in this world, so the point 30 m ahead along `aim` at chest height), so the target leaves along it. Prints the numbers.
void circleChecks(const ThrowRun& r, const std::string& n, const Vec3& aim) {
    float rMin = 1e9f, rMax = 0.0f, yMin = 1e9f, yMax = -1e9f, stepMax = 0.0f, worstBack = 0.0f, gap = 0.0f, lastAz = 0.0f;
    Vec3 lastC{};
    int carry = 0, back = 0;
    bool havePrev = false;
    float prevAz = 0.0f;
    Vec3 prev{};
    for (int i = r.t.weaponFrame; i < r.t.releaseFrame; ++i) {
        const Vec3 c = r.t.carryPos[size_t(i)];
        if (r.t.carryStage[size_t(i)] != uint8_t(WhipCarry::Stage::Carry)) {
            prev = c;
            continue;
        }
        const float az = std::atan2(c.x, c.z);
        if (!havePrev) gap = std::sqrt((c.x - prev.x) * (c.x - prev.x) + (c.y - prev.y) * (c.y - prev.y) + (c.z - prev.z) * (c.z - prev.z));
        else {
            const float step = std::remainder(az - prevAz, 6.2831853f) * WhipCarry::kSense;  // positive: on in the circle's sense
            stepMax = std::max(stepMax, std::fabs(step));
            if (step < -1e-4f) ++back, worstBack = std::min(worstBack, step);
        }
        havePrev = true, prevAz = az, lastAz = az, lastC = c;
        rMin = std::min(rMin, hlen(c)), rMax = std::max(rMax, hlen(c)), yMin = std::min(yMin, c.y), yMax = std::max(yMax, c.y);
        ++carry;
    }
    // The circle's tangent at the last place, in its sense (computed here, not by WhipCarry): the direction the target is going in as it is let go.
    const Vec3 tangent{WhipCarry::kSense * std::cos(lastAz), 0.0f, -WhipCarry::kSense * std::sin(lastAz)};
    const Vec3 toAim = aimHeading(lastC, aim);
    const float off = std::acos(std::fmin(std::fmax(tangent.x * toAim.x + tangent.z * toAim.z, -1.0f), 1.0f));
    std::printf("  the circle: %d frames, radius %.4f .. %.4f m, height %.4f .. %.4f m, the bearing's largest step %.3f rad, %d step(s) against the sense (worst %.4f), the first place %.2f m from the "
                "pull's last, the circle's tangent at the last place %.3f rad off the aim; lift to release %d frames\n",
                carry, rMin, rMax, yMin, yMax, stepMax, back, worstBack, gap, off, r.t.releaseFrame - r.t.weaponFrame);
    check(carry > 20, n + ": there is a carry on the circle");
    check(rMax - rMin < 0.02f, n + ": the radius is constant");
    check(yMax - yMin < 0.02f, n + ": the height is constant");
    check(back == 0, n + ": the bearing never goes back");
    check(stepMax < 0.45f, n + ": the bearing makes no jump (the largest step in a frame)");
    check(gap < 0.35f, n + ": the circle starts where the pull ended");
    check(off < 0.1f, n + ": the circle's tangent at its last place is the aim (within 0.1 rad): the target leaves along it");
}

// A vehicle of the given box carried and thrown. spinsWanted: the loops the button's hold must give; the kinetic multiplier is the PerSpinData entry's of that count.
void vehicleThrow(GraphSwingAnim& swing, const WebWhipPerk& perk, const char* name, float half, float halfHeight, float distance, float held, uint32_t spinsWanted, float drift = 0.0f) {
    FakeWorld w;
    w.weapon = 0;
    w.vehicle = {World::Carryable::Kind::Vehicle, half, halfHeight, {0.0f, halfHeight, distance}};
    FakeHooks hooks;
    hooks.aim = {1.0f, 0.0f, 0.0f};  // the camera looks along +x, the vehicle is at +z
    hooks.drift = drift;
    hooks.driftFrom = 85;  // the asks of the yank and the spin (18 + 62) and a few of the throw's
    FakeGuests guests;
    const ThrowRun r = webThrow(swing, perk, w, hooks, guests, 9, held, name);
    check(r.asked, std::string(name) + ": the request on a vehicle");
    if (!r.asked || !r.left) return;
    const std::string n = name;
    // The state's own flow for a large throwable: the line (phase 0), the prepare clip with the hold (1), the yank (2), the spin (3), the throw (4).
    check(r.count(1) > 0 && r.count(2) > 0 && r.count(3) > 0 && r.count(4) > 0, n + ": the phases prepare, yank, spin and throw all ran");
    const float hold = float(r.first(2)) / 60.0f;
    std::printf("  the yank began %.3f s after the request (YankHoldDuration_LargeThrowables %g s); spin clip rate at its end %g\n", hold, perk.holdLarge,
                r.t.words[size_t(std::max(r.first(4) - 1, 0))].spinRate);
    check(hold >= perk.holdLarge - 0.02f, n + ": the yank waits for the install's hold");
    const uint32_t spins = r.t.words[size_t(r.first(4))].spins;
    check(spins == spinsWanted, n + ": spin loops " + std::to_string(spins) + ", wanted " + std::to_string(spinsWanted));
    check(w.carryTakes == 1, n + ": the vehicle is taken once, at the hit test");
    check(w.carryThrows == 1 && w.carryDrops == 0, n + ": one throw call, no drop");
    check(r.t.releaseFrame > r.first(4), n + ": the release is inside the throw phase");
    // The release: the throw clip's time past the state's +0x348.
    const auto& rel = r.t.words[size_t(r.t.releaseFrame)];
    check(rel.clipTime >= rel.release && r.t.words[size_t(r.t.releaseFrame - 1)].clipTime < rel.release, n + ": the release frame is the first with the clip past +0x348");
    // The throw: along the aim, at 42 m/s times the kinetic multiplier of the spins done.
    const float kinetic = r.t.flybackKinetic;
    const float want = perk.spins[std::min<size_t>(spins, perk.spins.size() - 1)][2];
    const float speed = std::sqrt(w.thrown.x * w.thrown.x + w.thrown.y * w.thrown.y + w.thrown.z * w.thrown.z);
    std::printf("  thrown at frame %d with (%.2f %.2f %.2f) m/s = %.2f m/s, kinetic x%g (PerSpinData entry %u: x%g), +0x348 %g\n", r.t.releaseFrame, w.thrown.x, w.thrown.y, w.thrown.z, speed,
                kinetic, spins, want, rel.release);
    check(near(speed, WhipCarry::kThrowSpeed * kinetic, 1e-2f), n + ": the throw speed is the base speed times the kinetic multiplier");
    check(kinetic >= perk.spins[std::min<size_t>(spins ? spins - 1 : 0, perk.spins.size() - 1)][2] - 1e-4f && kinetic <= want + 1e-4f, n + ": the kinetic multiplier lies between the entries of the spins before and done");
    {
        const Vec3 want = aimHeading(r.t.carryPos[size_t(r.t.releaseFrame - 1)], hooks.lastAim);
        const float off = std::acos(std::fmin(std::fmax((w.thrown.x * want.x + w.thrown.z * want.z) / hlen(w.thrown), -1.0f), 1.0f)) * 57.29578f;
        std::printf("  thrown %.2f degrees off the heading from its release place to the aim point\n", off);
        check(off < 1.5f, n + ": thrown from its release place toward the aim point (within 1.5 degrees)");
    }
    // The carry: from the hit test to the release the vehicle keeps its near side kClear from the hero and its underside over his feet, at the web end's bearing.
    float nearest = 1e9f, lowest = 1e9f, turnMax = 0.0f;
    int carryFrames = 0;
    for (int i = r.t.weaponFrame; i < r.t.releaseFrame; ++i) {
        const Vec3 c = r.t.carryPos[size_t(i)];
        nearest = std::min(nearest, hlen(c) - half), lowest = std::min(lowest, c.y - halfHeight);
        if (r.t.carryStage[size_t(i)] != uint8_t(WhipCarry::Stage::Carry)) continue;
        ++carryFrames;
    }
    for (const float t : w.carryTurns) turnMax = std::max(turnMax, std::fabs(t));
    std::printf("  carried %d frames (%zu moves): nearest side %.2f m from the hero (kClear %g), underside %.2f m over his feet, turn up to %.1f rad/s\n",
                carryFrames, w.carryMoves.size(), nearest, WhipCarry::kClear, lowest, turnMax);
    check(carryFrames > 30, n + ": carried through the spin");
    check(nearest >= std::min(WhipCarry::kClear, distance - half) - 1e-3f, n + ": the vehicle's near side clears the hero");
    check(lowest >= 0.0f, n + ": its underside stays over the ground");
    circleChecks(r, n, hooks.lastAim);
    std::printf("  it went %.2f turns round the hero from the hit test to the release\n", r.turned / 6.2831853f);
    check(std::fabs(r.turned) > 6.2831853f * float(spins - 1), n + ": it goes round the hero at least once per full spin loop");
    check(turnMax <= WhipCarry::kTurnMax + 1e-3f, n + ": the spin handed to the vehicle is capped");
    check(int(w.carryMoves.size()) == r.t.releaseFrame - r.t.weaponFrame, n + ": one move a frame from the hit test to the release");
    // The hero turns to the throw (the Local's update, 0x129a670's angle).
    const Vec3 face = r.faces.back();
    std::printf("  the hero's facing handed to the mover at the end (%.2f %.2f %.2f), the aim (1 0 0)\n", face.x, face.y, face.z);
    check(face.x > 0.9f, n + ": the hero ends the throw facing the aim");
    // ... turning to it through the throw clip, not snapping: the facing two frames before the release is most of the way there.
    const Vec3 before = r.faces[size_t(r.t.releaseFrame - 2)];
    std::printf("  two frames before the release (%.2f %.2f %.2f)\n", before.x, before.y, before.z);
    check(before.x > 0.8f, n + ": the turn to the aim is done by the release");
    if (std::getenv("WEBWHIP_VERBOSE"))
        for (size_t i = 0; i < r.t.words.size(); i += 6)
            std::printf("    %4zu phase %d clip %.3f spins %u rate %.2f web end (%.2f %.2f %.2f) carried (%.2f %.2f %.2f) stage %d\n", i, r.t.words[i].phase, r.t.words[i].clipTime, r.t.words[i].spins,
                        r.t.words[i].spinRate, r.webEnd[i].x, r.webEnd[i].y, r.webEnd[i].z, r.t.carryPos[i].x, r.t.carryPos[i].y, r.t.carryPos[i].z, r.t.carryStage[i]);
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

// The weapon and the ped's side against the take (docs/re/web-yank.md "Round ten", whipweapon.h): the stages (WhipWeapon::Stage 1 hand, 2 hold, 3 carry, 4 flight, 5 done) after each
// frame, the frames of the take's WebAttachedMotion (it ends at the release) and of the MeleeInteractable's impact (+0x2a0), the hold point, the ped's hold and final blow.
void weaponChecks(const std::string& name, const Take& t, const Run& r, float perkSpinKinetic, float perkSpinThrow) {
    std::string seq;
    int firstHold = -1, firstCarry = -1;
    for (size_t i = 0; i < r.weaponStage.size(); ++i) {
        const char c = char('0' + r.weaponStage[i]);
        if (seq.empty() || seq.back() != c) seq.push_back(c);
        if (r.weaponStage[i] == 2 && firstHold < 0) firstHold = int(i);
        if (r.weaponStage[i] == 3 && firstCarry < 0) firstCarry = int(i);
    }
    std::printf("  weapon: stages %s, hold from frame %d, carry from %d, released frame %d (take: its WebAttachedMotion ends after frame %d), struck frame %d (take: the impact flag at frame %d), flight %d frames "
                "(take %d); ped held %d, struck %d, released %d; the prop dropped %d time(s)\n",
                seq.c_str(), firstHold, firstCarry, r.releaseFrame, t.wamEnd, r.strikeFrame, t.strike, r.strikeFrame - r.releaseFrame, t.strike - t.wamEnd, r.holds, r.strikes, r.releases, r.drops);
    check(seq == "12345", name + ": the weapon goes hand, hold, carry, flight, done (got " + seq + ")");
    check(firstHold >= 1 && firstHold <= 2, name + ": the weapon holds its point from frame 2 of the take's WebAttachedMotion (host frame " + std::to_string(firstHold) + ")");
    check(firstCarry == firstOf(r.words, 4), name + ": the carry on the web end starts with the throw phase");
    check(r.releaseFrame >= 0 && t.wamEnd >= 0 && std::abs(r.releaseFrame - t.wamEnd) <= 2,
          name + ": the release frame, take " + std::to_string(t.wamEnd) + ", host " + std::to_string(r.releaseFrame));
    check(r.strikeFrame >= 0 && (t.strike < 0 || std::abs(r.strikeFrame - t.strike) <= 3), name + ": the strike frame, take " + std::to_string(t.strike) + " (-1: not recorded), host " + std::to_string(r.strikeFrame));
    check(r.strikeFrame - r.releaseFrame >= 3 && r.strikeFrame - r.releaseFrame <= 14, name + ": the flight lasts 3 to 14 frames (" + std::to_string(r.strikeFrame - r.releaseFrame) + "; the take's first whip: 10)");
    check(r.holds == 1 && r.strikes == 1 && r.releases == 0, name + ": the ped is held once and struck once, not given back");
    check(r.strikes == 1 && r.strikeDir.z > 0.95f, name + ": the strike comes along the hero-to-ped line");
    check(r.drops == 1, name + ": the prop is dropped once, at the strike");
    // The fly back's scale: 0x129a0f0 at the release, over the install's PerSpinData entry of no spin (the heromeleeconfig's entry 0 leaves both multipliers out: 1).
    std::printf("  fly back modifier (0x129a0f0 at the release): kinetic %g, throw damage %g; the strike carried kinetic %g\n", r.flybackKinetic, r.flybackThrowDamage, r.strikeKinetic);
    check(r.flybackKinetic == perkSpinKinetic && r.flybackThrowDamage == perkSpinThrow && r.strikeKinetic == perkSpinKinetic,
          name + ": the weapon's fly back modifier is the install's PerSpinData entry 0 (kinetic " + std::to_string(r.flybackKinetic) + ", throw damage " + std::to_string(r.flybackThrowDamage) + ")");
    if (firstHold >= 0) {
        const Vec3 p = r.weaponPos[firstHold];
        check(near(p.x, WhipWeapon::kHoldX, 1e-4f) && near(p.y, WhipWeapon::kHoldY, 1e-4f) && near(p.z, WhipWeapon::kHoldZ, 1e-4f), name + ": the hold point in the hero's axes");
    }
    if (r.strikeFrame >= 0 && r.strikeFrame < int(r.weaponPos.size())) {
        const Vec3 p = r.weaponPos[r.strikeFrame];
        check(near(p.y, 1.1f, 1e-3f) && near(p.x, 0.0f, 1e-3f), name + ": the weapon ends at the ped's chest");
    }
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
    check(!perk.spins.empty(), "the hero's melee config has the YankThrowSpinData PerSpinData entries");
    for (size_t i = 0; i < perk.spins.size(); ++i)
        std::printf("spin data (the install's heromeleeconfig): spins %zu: spin damage x%g, throw damage x%g, kinetic x%g\n", i, perk.spins[i][0], perk.spins[i][1], perk.spins[i][2]);
    std::printf("perk (the install's skill config): yank %08x, early throw %08x, late throw %08x, rate %g, attach scale %g\n", perk.yank, perk.earlyThrow, perk.lateThrow, perk.rateScale,
                perk.attachScale);

    std::vector<double> rtDistance;  // per take: the mean distance of the weapon to the pose's igLoc_RT_webEnd over the throw phase
    for (const Take& t : ts_) {
        const std::string name = t.session + " entry " + std::to_string(t.entry);
        std::vector<double> dts;
        for (const auto& f : t.frames) dts.push_back(f.dt);
        FakeWorld world;
        world.ped.r[3] = {0.0f, 0.0f, pedDistance(t), 1.0f};
        FakeHooks hooks;
        FakeGuests guests;
        Run r;
        try {
            r = whip(swing, perk, world, hooks, guests, true, &dts, name.c_str());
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
        // The weapon's anchor (docs/re/web-yank.md "Round ten"): the take's WebAttachedMotion position in the hero's axes against the hero pose's web-end locators of the same frame,
        // over the throw phase (the clip's own frames; the host's hero does not turn to the ped as the take's does, so the take's pose is rotated against ours by the turn so far).
        {
            double sum[3] = {0, 0, 0};
            int n = 0;
            for (size_t i = 1; i < t.frames.size() && i < r.webEnd.size(); ++i) {
                if (!t.frames[i].hasWam || t.frames[i].phase != 4) continue;
                const Vec3 w = t.frames[i].wamLocal;
                const auto& e = r.webEnd[i];
                const Vec3 mid{(e[0].x + e[1].x) * 0.5f, (e[0].y + e[1].y) * 0.5f, (e[0].z + e[1].z) * 0.5f};
                const Vec3 c[3] = {e[0], e[1], mid};
                for (int k = 0; k < 3; ++k) sum[k] += std::sqrt((w.x - c[k].x) * (w.x - c[k].x) + (w.y - c[k].y) * (w.y - c[k].y) + (w.z - c[k].z) * (w.z - c[k].z));
                ++n;
                if (std::getenv("WEBWHIP_VERBOSE"))
                    std::printf("    frame %zu: dist RT %.3f take weapon (%.2f %.2f %.2f) LF (%.2f %.2f %.2f) RT (%.2f %.2f %.2f)\n", i, std::sqrt((w.x - e[1].x) * (w.x - e[1].x) + (w.y - e[1].y) * (w.y - e[1].y) + (w.z - e[1].z) * (w.z - e[1].z)), w.x, w.y, w.z, e[0].x, e[0].y, e[0].z, e[1].x, e[1].y, e[1].z);
            }
            if (n) std::printf("  weapon vs web ends over the %d throw-phase frames of the take's WebAttachedMotion: mean distance to LF %.3f m, RT %.3f m, midpoint %.3f m\n", n, sum[0] / n, sum[1] / n, sum[2] / n);
            check(n > 0, name + ": the take has the weapon's WebAttachedMotion in the throw phase");
            if (n) rtDistance.push_back(sum[1] / n);
        }
        if (std::getenv("WEBWHIP_VERBOSE"))
            for (size_t i = 0; i < r.words.size() && i < 14; ++i)
                std::printf("    host frame %zu: phase %d 344 %g 370 %g 348 %g 374 %g 2a4 %g clip %.4f yank %08x throw %08x\n", i, r.words[i].phase, r.words[i].yankDuration, r.words[i].f370, r.words[i].release,
                            r.words[i].releaseRamp, r.words[i].t2a4, r.words[i].clipTime, r.words[i].yankClip, r.words[i].throwClip);
        check(seq == "24", name + ": the phase sequence is yank then throw (got " + seq + ")");
        check(std::abs(hostYank - takeYank) <= 1, name + ": the yank phase's frames, take " + std::to_string(takeYank) + ", host " + std::to_string(hostYank));
        check(std::abs(hostThrow - takeThrow) <= 1, name + ": the throw phase's frames, take " + std::to_string(takeThrow) + ", host " + std::to_string(hostThrow));
        check(std::abs(r.frames - int(t.frames.size())) <= 1, name + ": the state's frames");
        check(r.classes.size() == 2 && r.classes[0] == t.frames[0].yankClip && r.classes[1] == t.frames[0].throwClip, name + ": the clips asked of the graph are the take's pair");
        check(r.takes == 1 && r.weaponFrame == 0, name + ": the weapon leaves the hand once, in the entry frame");
        check(t.miNext, name + ": the take's target batch starts the frame after the entry, as the weapon hit in the entry frame implies");
        check(hooks.moves == r.frames && hooks.faces == r.frames, name + ": the Local moves and faces the hero every frame (" + std::to_string(hooks.moves) + " / " + std::to_string(hooks.faces) + ")");
        check(std::isfinite(hooks.lastFace.x) && std::fabs(hooks.lastFace.x * hooks.lastFace.x + hooks.lastFace.y * hooks.lastFace.y + hooks.lastFace.z * hooks.lastFace.z - 1.0f) < 1e-3f,
              name + ": the heading it hands the driver is a unit vector");
        weaponChecks(name, t, r, perk.spins.empty() ? 0.0f : perk.spins[0][2], perk.spins.empty() ? 0.0f : perk.spins[0][1]);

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

    // The weapon rides the hero's right web end through the throw clip: the takes whose hero already faces the ped within 0.15 m, the others within 1 m (the host's hero does not turn).
    {
        int close = 0;
        for (const double d : rtDistance) {
            check(d < 1.0, "the weapon follows igLoc_RT_webEnd in the throw phase (mean " + std::to_string(d) + " m)");
            close += d < 0.15;
        }
        check(close >= 1 || rtDistance.size() < 3, "one of the three whips: the weapon is within 0.15 m of igLoc_RT_webEnd (" + std::to_string(close) + ")");
    }

    // ---- the web throw
    std::printf("spin config (the install's heromeleeconfig, the type's defaults for what it leaves out): rate %g, heavy rate %g, per spin +%g, max rate %g, max spins %u, max time between presses %g, "
                "hold (large) %g; YankThrowData intro %g scale %g, bot intro %g scale %g\n",
                perk.spin.rate, perk.spin.heavyRate, perk.spin.perSpinIncrease, perk.spin.maxRate, perk.spin.maxSpins, perk.spin.maxTimeBetweenPresses, perk.holdLarge, perk.throwData.intro,
                perk.throwData.scale, perk.throwBot.intro, perk.throwBot.scale);
    try {
        vehicleThrow(swing, perk, "car, the button held", 2.3f, 0.7f, 8.0f, -1.0f, perk.spin.maxSpins);
        vehicleThrow(swing, perk, "car, the button let go in the yank", 2.3f, 0.7f, 8.0f, perk.holdLarge + 0.3f, 1);
        vehicleThrow(swing, perk, "tank", 4.0f, 1.6f, 12.0f, -1.0f, perk.spin.maxSpins);
        // The player turns the camera while the vehicle is swung (0.004 rad every frame the state asks for the aim after the spin: 0.14 rad by the release): the circle ends where its tangent
        // is the aim of the release, not the aim it started with.
        vehicleThrow(swing, perk, "car, the camera turning in the swing", 2.3f, 0.7f, 8.0f, -1.0f, perk.spin.maxSpins, 0.004f);
        vehicleThrow(swing, perk, "helicopter", 9.0f, 2.2f, 20.0f, -1.0f, perk.spin.maxSpins);
        // The button let go inside the hold: the state ends itself, nothing is taken or thrown.
        {
            FakeWorld w;
            w.weapon = 0;
            FakeHooks hooks;
            FakeGuests guests;
            const ThrowRun r = webThrow(swing, perk, w, hooks, guests, 9, 0.4f, "car, the button let go in the hold");
            check(r.asked && r.left && r.count(2) == 0 && r.count(3) == 0, "a hold cut short never reaches the yank");
            check(w.carryThrows == 0 && w.carryMoves.empty(), "a hold cut short moves and throws nothing");
        }
        // An unarmed ped: carried as a Bot (kind 0x1d), told the hero's clip classes in order, thrown once along the aim.
        {
            FakeWorld w;
            w.weapon = 0;
            FakeHooks hooks;
            hooks.aim = {1.0f, 0.0f, 0.0f};
            FakeGuests guests;
            const ThrowRun r = webThrow(swing, perk, w, hooks, guests, 7, -1.0f, "unarmed ped, the button held");
            check(r.asked, "the web throw's request on an unarmed ped");
            check(r.count(0) == 0 && r.count(1) == 0 && r.count(2) > 0 && r.count(3) > 0 && r.count(4) > 0, "a ped: the line is the line fire's, so the yank, the spin and the throw");
            std::printf("  the ped was told");
            for (const uint32_t c : guests.carryClasses) std::printf(" %08x", c);
            std::printf("; placed %zu times, thrown %d time(s) along (%.2f %.2f %.2f), the hit test at frame %d, the release at %d\n", guests.carryPlaces.size(), guests.carryThrows, guests.carryDir.x,
                        guests.carryDir.y, guests.carryDir.z, r.t.weaponFrame, r.t.releaseFrame);
            check(guests.carryClasses == std::vector<uint32_t>({0x39908058, 0x74e2cb33, 0x5f20b9f2}), "the ped is told the hero's yank, spin and throw classes in order");
            check(guests.carryThrows == 1 && guests.carryAborts == 0 && guests.strikes == 0 && guests.holds == 0, "one throw, the final blow; none of the whip's calls");
            {
                const Vec3 want = aimHeading(r.t.carryPos[size_t(r.t.releaseFrame - 1)], hooks.lastAim);
                check(guests.carryDist > 20.0f && near(guests.carryDir.x, want.x, 2e-3f) && near(guests.carryDir.z, want.z, 2e-3f), "thrown from its release place toward the aim point (within 0.002 of its heading)");
            }
            check(int(guests.carryPlaces.size()) == r.t.releaseFrame - r.t.weaponFrame, "placed every frame from the hit test to the release");
            check(r.t.words[size_t(r.first(4))].spins == perk.spin.maxSpins, "the button held: MaxSpins loops");
            // Where the web holds it: the web end itself (the bot host puts the ped's pelvis there), the forward toward the hero; with it the hero's clip phase, which
            // goes 0 .. 1 over each clip and starts again with every spin loop. In the pull the hold is never farther out than the ped was (4.5 m).
            float facing = 1.0f, farthest = 0.0f, low = 1e9f, high = 0.0f;
            int wraps = 0;
            for (int i = r.t.weaponFrame; i < r.t.releaseFrame; ++i) {
                const size_t k = size_t(i - r.t.weaponFrame);
                const Mat4& m = guests.carryPlaces[k];
                farthest = std::max(farthest, hlen({m.r[3].x, 0.0f, m.r[3].z}));
                wraps += k > 0 && r.t.words[size_t(i)].phase == 3 && r.t.words[size_t(i - 1)].phase == 3 && guests.carryPhases[k] < guests.carryPhases[k - 1] - 0.5f;
                if (r.t.carryStage[size_t(i)] != uint8_t(WhipCarry::Stage::Carry)) continue;
                const float l = hlen({m.r[3].x, 0.0f, m.r[3].z});
                facing = std::min(facing, -(m.r[2].x * m.r[3].x + m.r[2].z * m.r[3].z) / l);
                low = std::min(low, m.r[3].y), high = std::max(high, m.r[3].y);
            }
            std::printf("  the hold: %.2f .. %.2f m over the hero's feet in the carry, at most %.2f m out, its forward . the direction to the hero >= %.3f; "
                        "the phase starts again %d time(s) inside the spin\n", low, high, farthest, facing, wraps);
            circleChecks(r, "unarmed ped", hooks.lastAim);
            check(facing > 0.999f, "the hold faces the hero");
            check(farthest <= 4.5f + 0.95f, "the pull never takes the ped farther out than it stood");
            check(low > 0.5f, "the hold is at the web end's height through the carry, not on the ground");
            check(wraps == int(perk.spin.maxSpins) - 2, "the phase handed to the ped follows the hero's spin clip through its loops");
            bool unit = true;
            for (const float p : guests.carryPhases) unit = unit && p >= 0.0f && p <= 1.0f;
            check(unit, "the phase is the hero's clip phase, 0 .. 1");
            check(w.takes == 0 && w.carryTakes == 0, "no weapon and no vehicle is taken");
        }
        // A hand-back with the vehicle on the web drops it.
        {
            swing.reset();
            FakeWorld w;
            w.weapon = 0;
            FakeHooks hooks;
            hooks.graph = &swing.heroGraph();
            FakeGuests guests;
            HostWebWhip host;
            WebWhipFrame f;
            f.world = &w, f.guests = &guests, f.hooks = &hooks, f.hero = kHero, f.dt = 1.0f / 60.0f, f.anim = &swing, f.perk = &perk;
            check(host.requestObject(f, 9), "the vehicle's request before the hand-back");
            host.enter(f);
            swing.frameStart(f.dt);
            host.step(f);
            for (int i = 1; i < 600 && host.active() && host.trace().words.back().phase < 3; i++) {
                f.now = i * double(f.dt);
                if (host.check(f)) break;
                swing.frameStart(f.dt);
                host.step(f);
            }
            check(host.active() && w.carryTakes == 1 && !w.carryMoves.empty(), "the vehicle is on the web in the spin");
            host.drop(f);
            check(w.carryDrops == 1 && w.carryThrows == 0 && !host.active(), "a hand-back drops the carried vehicle");
        }
    } catch (const std::exception& e) {
        check(false, std::string("the web throw threw: ") + e.what());
    }

    // An unarmed ped is not whipped.
    {
        FakeWorld bare;
        bare.weapon = 0;
        FakeHooks hooks2;
        FakeGuests guests2;
        whip(swing, perk, bare, hooks2, guests2, false, nullptr, "unarmed");
        check(bare.takes == 0 && guests2.holds == 0, "an unarmed ped is not disarmed or held");
    }

    // A hand-back to GTA in the middle of the state (a phone call, a vehicle): the state is gone, a new whip can be requested.
    {
        swing.reset();
        FakeWorld w3;
        FakeHooks hooks3;
        FakeGuests guests3;
        hooks3.graph = &swing.heroGraph();
        HostWebWhip host;
        WebWhipFrame f;
        f.world = &w3, f.guests = &guests3, f.hooks = &hooks3, f.hero = kHero, f.dt = 1.0f / 60.0f, f.anim = &swing, f.perk = &perk;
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
        check(guests3.holds == 1 && guests3.releases == 1 && guests3.strikes == 0, "a hand-back before the strike gives the held ped back to GTA");
        check(w3.drops == 1, "a hand-back drops the weapon where it hangs");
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
