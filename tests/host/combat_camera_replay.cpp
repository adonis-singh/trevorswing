// Replay of Camera2::CombatCameraMover (port/camera/combat_camera.cpp) on the takes with the ccm_* hooks. Two kinds of take:
// - dev/hitfx-3 .. 7: ccm_solve has the mover's first 0x800 bytes before and after every solve, ccm_ctx the context blender's +0x228 .. +0x548. Only the
//   distance step 0x996a50 inside the solve can run (the solve reads the mover above +0x800): the 0x800 bytes after, from the bytes before.
// - dev/camera-1 .. 9 (re/specs/enemyreact/combat_camera.spec): the mover's whole 0x1130 bytes, and the solve's callees. The solve vf23 0x990870 runs
//   whole: the 0x1130 bytes after, the collision's arguments (ccm_collide), the position the camera actor's node takes (nav_cam2 after FrameB); and
//   beside it the framing frustum 0x994f50 (ccm_planes' arguments), its planes 0x9945e0 (ccm_planes' result) and the framing push 0x993100
//   (ccm_frame's pivot in and out).
// A solve runs its body when it snaps (r9b) or collides (the fifth argument: `stk` in the new takes; in the old ones FrameB's call, the one whose dt
// is not FrameA's 0.001); the other solves must leave the image as it was.
// Read from the take: the image before, dt (xmm2), snap, collide; the blender's blended FOV (+0x228), BaseCameraDistance (+0x270) and its second
// context's BoomMod.IsModified (+0x4e8 +0x48) from ccm_ctx inside the solve; the hit effects component (the lens offset) from the hfx_turn before the
// solve; the camera actor's position from nav_cam2 after the solve before (the node's +0x30); the collision's answer from ccm_collide; which of the
// entry's default speed or a rule's the mover points at (+0x540 / +0x548). From the install: the zoom speeds and FrustumSize.
// Searched: which rule's speed a rule pointer is (kept per pointer); the second context's BaseCameraDistance (+0x590, beyond the dump: not modified,
// or modified with the goal the image shows); the pitch offset of the component at the handle +0xff0 (0, else the pitch less ccm_dir's xmm2; either
// has to give ccm_dir's xmm2); the camera actor's position at a solve with no solve the frame before (an enter: the frame matrix's position, else the
// last one known); the scale limit of the camera actor's component 0xc200c50 (+0x2bc: taken from the byte +0x1079 after; one limit has to fit the
// take's solves but those with the byte set under a scale below 1: seven of dev/camera-9, where the component's limit is another); the viewport's +0x41c (the aspect: the float within 8 ulps of 16 / 9 that gives the top and bottom ccm_planes got; it moves by an ulp
// from frame to frame). Assumed: the target has an actor without the flag that skips the solve.
// Not checked: the offset the framing push leaves in the camera actor's component 0xc1fe940 (+0x48, in no dump).
// The game clock 0xc10e6e0 is not dumped: it is taken from the first change the take shows (+0x570 after) and then advanced by the recording's frame
// dt; every later change's +0x570 checks it. The zoom entry pick 0x996910 (it runs in vf13, before the solve) is checked through the words it left in
// the image before the solve; no take's context names an entry, so only the unnamed case is seen.
// vf13's steps. dev/camera-4 .. 6 (ccm_track, ccm_zoom, ccm_pitch with the mover whole): 0x9975b0 runs whole with searched inputs (at its loop);
// 0x997ea0 and 0x996b40 are checked for their write sets only. dev/camera-7 (round thirteen's hooks: what the three read outside the mover): all
// three run whole with their inputs read; what is still searched or not replayed is said at each loop (after the solves). dev/camera-8 (round
// fourteen's hooks; no ccm_tpos): the node's own matrix and the ground component are read too, 0x993460 runs with the ground's probe, and the
// zoom-to-fit rules' frame 0x998350 runs whole with its rules' answers read (ccm_fit, ccm_rule_on, ccm_rule).
// dev/camera-9 (round fifteen's hooks ccm_cond and ccm_close): 0x998350 runs by the port alone (the rules' conditions with the port's shape test and
// CloseMode condition, the actions), the take's answers being the check; 0x9962a0 also on its own. dev/camera-8 / 9: the source list's filler 0x9972e0.
// dev/camera-8 / 9 (ccm_batch1): the frame as one: the batch 0x9914d0 by FrameBatch from its image before to its image after, the seams between
// the hooked steps, and which bytes FollowCameraMover's own FrameA / FrameB (not ported on this image) change (at its loop).
//   combat_camera_replay <recordings dir> <MSM2 install> [session ...]
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "combat_camera.h"
#include "msm2/hit_effects.h"
#include "recording.h"

namespace {
namespace cc = msm2::combatcam;
using msm2::Vec3;
int fails = 0;
void Check(bool ok, const std::string& what) {
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
    fails += !ok;
}
bool Same(const void* a, const void* b, size_t n) { return std::memcmp(a, b, n) == 0; }
template <class T> T Get(const uint8_t* p, size_t at) {
    T v;
    std::memcpy(&v, p + at, sizeof v);
    return v;
}

// One hook's calls in the order they began, to find the ones inside (or round) another call on its thread.
struct Timeline {
    std::vector<ts::Call> calls;
    Timeline(const ts::Recording& rec, const char* hook) {
        if (rec.hook_by_name(hook)) calls = rec.calls(hook);
        std::erase_if(calls, [](const ts::Call& c) { return !c.pre; });
        std::stable_sort(calls.begin(), calls.end(), [](const ts::Call& a, const ts::Call& b) { return a.pre->qpc < b.pre->qpc; });
    }
    size_t FirstFrom(uint64_t qpc) const {
        return size_t(std::lower_bound(calls.begin(), calls.end(), qpc, [](const ts::Call& c, uint64_t q) { return c.pre->qpc < q; }) - calls.begin());
    }
    std::vector<const ts::Call*> Inside(const ts::Call& outer) const {
        std::vector<const ts::Call*> out;
        for (size_t i = FirstFrom(outer.pre->qpc); i < calls.size() && calls[i].pre->qpc <= outer.post->qpc; i++)
            if (calls[i].pre->tid == outer.pre->tid) out.push_back(&calls[i]);
        return out;
    }
    const ts::Call* Round(const ts::Call& inner) const {  // the call that began last before `inner` on its thread and ended after it
        for (size_t i = FirstFrom(inner.pre->qpc + 1); i-- > 0;) {
            if (calls[i].pre->tid != inner.pre->tid) continue;
            return calls[i].post && calls[i].post->qpc >= inner.post->qpc ? &calls[i] : nullptr;
        }
        return nullptr;
    }
    const ts::Call* LastBefore(const ts::Call& later) const {  // the call that ended last before `later` began, on its thread
        for (size_t i = FirstFrom(later.pre->qpc); i-- > 0;)
            if (calls[i].pre->tid == later.pre->tid && calls[i].post && calls[i].post->qpc <= later.pre->qpc) return &calls[i];
        return nullptr;
    }
};

// A dump's bytes, or nothing where the game could not read it (a null pointer in the expression).
std::span<const uint8_t> Opt(const ts::Call& c, bool post, const char* label) {
    const ts::CallRecord* r = post ? c.post : c.pre;
    if (!r) return {};
    for (const auto& def : c.hook->dumps)
        if ((def.phase != 0) == post && def.label == label)
            for (const auto& d : r->dumps)
                if (d.id == def.id) return d.ok ? d.data : std::span<const uint8_t>{};
    return {};
}
bool SameF(float a, float b) { return Same(&a, &b, 4); }

// The solve's collision from the take: ccm_collide's arguments are the check, its results the answer.
struct TakeWorld final : cc::SolveWorld {
    const ts::Call* call = nullptr;
    int calls = 0;
    bool argsSame = false;
    void Collide(const Vec3& from, const Vec3& offset, float dt, Vec3& out, float& scale) override {
        ++calls;
        if (!call) return;
        const float dtTake = call->pre_regs().xmm_f(2);
        argsSame = Same(&from, call->pre_dump("from").data(), 12) && Same(&offset, call->pre_dump("off").data(), 12) && Same(&out, call->pre_dump("out0").data(), 12) &&
                   Same(&scale, call->pre_dump("scale0").data(), 4) && Same(&dt, &dtTake, 4);
        out = ts::at<Vec3>(call->post_dump("out"), 0);
        scale = ts::at<float>(call->post_dump("scale"), 0);
    }
};
}  // namespace

int main(int argc, char** argv) {
    if (argc < 3) {
        std::fprintf(stderr, "usage: combat_camera_replay <recordings dir> <MSM2 install> [session ...]\n");
        return 2;
    }
    ts::set_game_mxcsr();
    const msm2::assets::Archives archives(argv[2]);
    const cc::Config config = msm2host::LoadCombatCameraConfig(archives);
    Check(config.zoom.size() == 1 && config.zoom[0].ruleSpeeds.size() == 3 && config.zoom[0].defaultSpeed.cooldown == 0.5f && config.zoom[0].ruleSpeeds[2].cooldown == 0.6f,
          "the install's CombatCameraConfig: one ZoomToFitEnemies entry, three rules with a speed of their own, the third's cooldown the class default");
    Check(config.frustum[0] == 0.8f && config.frustum[1] == 0.8f && config.frustum[2] == 0.8f && config.frustum[3] == 0.92f && config.groundLimit == 0.5f && config.ceilingLimit == 0.5f,
          "the install's FrustumSize: 0.8, 0.8, 0.8, 0.92; PivotHeightLimiting the class defaults 0.5, 0.5");
    {
        const auto fit = msm2host::LoadCombatCameraFitEntries(archives);
        int speeds = 0;
        if (!fit.empty())
            for (const auto& list : fit[0].rules)
                for (const auto& rule : list) speeds += rule.overrideSpeed;
        Check(fit.size() == 1 && fit[0].rules[0].size() == 1 && fit[0].rules[1].size() == 2 && fit[0].rules[2].size() == 11 && fit[0].defaultDistance == 5.0f && fit[0].offScreenMaxIgnore == 20.0f &&
                  fit[0].defaultBonus == 3.0f && speeds == 3,
              "the install's zoom entry for ZoomFit: 1 + 2 + 11 rules, three with a speed of their own, DefaultDistance 5, EnemyOffScreenMaxIgnoreDist 20, the bonus the class default 3");
    }
    if (fails) return 1;
    const cc::ZoomEntry& entry = config.zoom[0];
    const float kAspect = 16.0f / 9.0f;
    std::vector<std::string> sessions;
    for (int i = 3; i < argc; i++) sessions.push_back(argv[i]);
    if (sessions.empty()) sessions = {"dev/hitfx-3", "dev/hitfx-4", "dev/hitfx-5", "dev/hitfx-6", "dev/hitfx-7", "dev/camera-1", "dev/camera-2", "dev/camera-3", "dev/camera-4", "dev/camera-5", "dev/camera-6", "dev/camera-7", "dev/camera-8", "dev/camera-9"};
    for (const std::string& session : sessions) {
        const ts::Recording rec = ts::Recording::load(std::string(argv[1]) + "/" + session, {"ccm_solve", "ccm_ctx", "ccm_frame", "ccm_planes", "ccm_collide", "ccm_dir", "nav_cam2", "hfx_turn", "ccm_pitch", "ccm_track", "nav_hero", "ccm_zoom", "ccm_tlock", "ccm_tframer", "ccm_tattack", "ccm_tmain", "ccm_tpos", "ccm_pbase", "ccm_poff", "ccm_pblend", "ccm_pstep", "ccm_pease", "ccm_limit", "ccm_blend", "ccm_fit", "ccm_rule_on", "ccm_rule", "ccm_cond", "ccm_close", "ccm_fill", "ccm_add", "ccm_batch1", "ccm_vf13"});
        // vf13's last step 0x996b40 (CollisionSourceStep): what it reads of the hero (matrix, components, position) is in no dump, so only its write
        // set is checked: the mover after the call is the mover before but for the collision source +0xfd4 .. +0xfdf.
        if (rec.hook_by_name("ccm_pitch") && !rec.hook_by_name("ccm_limit")) {
            int calls = 0, onlySource = 0, moved = 0;
            for (const auto& c : rec.calls("ccm_pitch")) {
                const auto pre = c.pre_dump("self"), post = c.post_dump("self");
                ++calls;
                onlySource += std::memcmp(pre.data(), post.data(), cc::kCollisionSource) == 0 &&
                              std::memcmp(pre.data() + cc::kCollisionSource + 12, post.data() + cc::kCollisionSource + 12, cc::kMoverSize - cc::kCollisionSource - 12) == 0;
                moved += std::memcmp(pre.data() + cc::kCollisionSource, post.data() + cc::kCollisionSource, 12) != 0;
            }
            Check(calls > 0 && onlySource == calls, session + " 0x996b40 writes the collision source +0xfd4 alone (" + std::to_string(onlySource) + " of " + std::to_string(calls) + " calls; it moved on " + std::to_string(moved) +
                                                        "; the values are not replayed: the hero's matrix, components and position are in no dump)");
        }
        // vf13's 0x9975b0 (TrackTargets): the mover whole after every call. Read: the mover before; the hero's position (nav_hero's node matrix of
        // the frame: the framed place is the hero's node position on every call that builds a target); the install's three distances. Taken from
        // the image after: the frame number (the list counts as this frame's when the words +0xcbc / +0xcc0 / +0xcc4 were copied), each built
        // target's position and component word (+0xc, +0), and the main target with its clock (+0xcc8, +0xca8): the three components that name a
        // main target and the game clock are in no dump, so the pick is searched among "kept or none" (the mover's own words), "named at the
        // clock +0xca8 has after" and "named by the attack component" (the stamp +0xcb0 is then the later of that clock and the kept target's);
        // the hero's position among nav_hero's of the frame, the frame before and the frame after (nav_hero is taken before the hero's update,
        // the camera runs after it). A source that is not among the targets after is given a place beyond the distances: whether the exe dropped it by
        // distance or by its component's skip byte is not seen. So this checks the order, the cap, the copies, the pitch and the kept target's rules.
        if (rec.hook_by_name("ccm_track") && rec.hook_by_name("nav_hero") && !rec.hook_by_name("ccm_tmain")) {
            std::map<uint64_t, Vec3> heroAt;
            for (const auto& c : rec.calls("nav_hero"))
                if (const auto xf = c.pre_dump("xf"); xf.size() >= 0x40) heroAt[c.frame] = Get<Vec3>(xf.data(), 0x30);
            struct TakeWorld final : cc::TrackWorld {
                const uint8_t* before = nullptr;
                const uint8_t* after = nullptr;
                cc::FramingTarget targets[40];
                int Built(uint32_t source) const {
                    const uint32_t id = Get<uint32_t>(before, cc::kSources + 0x14 * size_t(source) + 8), n = std::min(Get<uint32_t>(after, cc::kTargetCount), 32u);
                    for (uint32_t t = 0; t < n; t++)
                        if (Get<uint32_t>(after, cc::kTargets + 0x24 * size_t(t) + 8) == id) return int(t);
                    return -1;
                }
                Vec3 Position(uint8_t*, uint32_t source, bool, const Vec3& hero) override {
                    const int t = Built(source);
                    return t < 0 ? Vec3{hero.x + 1.0e6f, hero.y, hero.z} : Get<Vec3>(after, cc::kTargets + 0x24 * size_t(t) + 0xc);
                }
                cc::FramingTarget& Target(uint32_t source) override {
                    const int t = Built(source);
                    targets[source] = {};
                    if (t >= 0) targets[source].kind = Get<uint32_t>(after, cc::kTargets + 0x24 * size_t(t));
                    return targets[source];
                }
                uint32_t ActorId(uint32_t source) override { return Get<uint32_t>(before, cc::kSources + 0x14 * size_t(source) + 8); }
            } world;
            int calls = 0, same = 0, kept = 0, named = 0, attacked = 0, heroFrame[3] = {}, butPitch = 0, built = 0, mains = 0, dropped = 0, pitched = 0;
            std::string first;
            for (const auto& c : rec.calls("ccm_track")) {
                const auto pre = c.pre_dump("self"), post = c.post_dump("self");
                if (pre.size() != cc::kMoverSize || post.size() != cc::kMoverSize) continue;
                ++calls;
                world.before = pre.data(), world.after = post.data();
                cc::TrackIn in;
                const bool fresh = Get<uint32_t>(post.data(), cc::kTargetCount) != 0 || (Same(post.data() + cc::kTargetWord, pre.data() + cc::kSourceWord, 4) && Same(post.data() + cc::kTargetAir, pre.data() + cc::kSourceAir, 4) && post[cc::kStickPlain] == pre[cc::kSourcePlain] && Get<uint32_t>(pre.data(), cc::kSourceWord) != 0);
                in.frame = Get<uint32_t>(pre.data(), cc::kSourceFrame) + (fresh ? 0 : 1);
                in.maxDistance = config.targetMaxDistance, in.entryMaxDistance = entry.maxDistance, in.entryMaxVertical = entry.maxVertical;
                bool ok = false;
                for (int attempt = 0; attempt < 9 && !ok; attempt++) {
                    const int back = attempt / 3;  // the hero's position of this frame, the one before, the one after
                    const auto h = heroAt.find(back == 2 ? c.frame + 1 : c.frame - uint64_t(back));
                    if (h == heroAt.end()) continue;
                    in.hero = h->second;
                    std::vector<uint8_t> m(pre.begin(), pre.end());
                    in.lockTarget = 0, in.lockValid = false, in.attack = false;
                    const uint32_t name = Get<uint32_t>(post.data(), cc::kTargetActor) ? Get<uint32_t>(post.data(), cc::kTargetActor) : 0xffffffffu;
                    if (attempt % 3 == 1) in.lockTarget = name, in.lockTime = Get<double>(post.data(), cc::kTargetTime), in.lockValid = true;  // named at the clock the image has after
                    if (attempt % 3 == 2) in.attack = true, in.attackTarget = name, in.attackTime = Get<double>(post.data(), cc::kTargetTime);  // by the attack component: the kept target's later clock stamps it
                    cc::TrackTargets(m.data(), in, world);
                    ok = Same(m.data(), post.data(), cc::kMoverSize);
                    if (ok) (attempt % 3 == 0 ? kept : attempt % 3 == 1 ? named : attacked)++, heroFrame[back]++;
                    if (!ok && attempt == 8) {  // the hero's position at the camera's time is none of the three: all but the pitches
                        for (uint32_t t = 0; t < std::min(Get<uint32_t>(post.data(), cc::kTargetCount), 32u); t++) std::memcpy(m.data() + cc::kTargets + 0x24 * size_t(t) + 0x18, post.data() + cc::kTargets + 0x24 * size_t(t) + 0x18, 4);
                        butPitch += Same(m.data(), post.data(), cc::kMoverSize);
                    }
                    if (!ok && attempt == 8 && first.empty())
                        for (size_t at = 0; at < cc::kMoverSize; at++)
                            if (m[at] != post[at]) {
                                first = " (first: frame " + std::to_string(c.frame) + " +0x" + ([](size_t v) { char b[16]; std::snprintf(b, sizeof b, "%zx", v); return std::string(b); })(at) + ")";
                                break;
                            }
                }
                same += ok;
                const uint32_t n = std::min(Get<uint32_t>(post.data(), cc::kTargetCount), 32u);
                built += int(n), dropped += fresh ? int(std::min(Get<uint32_t>(pre.data(), cc::kSourceCount), 32u)) - int(n) : 0;
                for (uint32_t t = 0; t < n; t++) mains += post[cc::kTargets + 0x24 * size_t(t) + 0x21], pitched += Get<float>(post.data(), cc::kTargets + 0x24 * size_t(t) + 0x18) != 0.0f;
            }
            Check(calls > 0 && same + butPitch == calls, session + " 0x9975b0 leaves the mover's 0x1130 bytes on " + std::to_string(same) + " of " + std::to_string(calls) + " calls and all but the targets' pitches on " +
                                                              std::to_string(butPitch) + " more (the hero's position then is none of the three)" + first + ": the main target kept or none on " + std::to_string(kept) +
                                                  ", named by a component on " + std::to_string(named) + ", by the attack component with the kept target's clock on " + std::to_string(attacked) + "; " + std::to_string(built) + " targets built (" + std::to_string(mains) + " main, " + std::to_string(pitched) +
                                                  " with a pitch), " + std::to_string(dropped) + " sources not among them; the hero's position is nav_hero's of the frame / the frame before / the frame after on " + std::to_string(heroFrame[0]) + " / " +
                                                  std::to_string(heroFrame[1]) + " / " + std::to_string(heroFrame[2]));
        }
        // vf13's 0x997ea0 (PivotTrack): the hero's matrix, the camera actor's place, the ground and pivot components are in no dump (the spec has
        // hooks for them since round thirteen: no take yet), so only its write set is checked: the target +0xfb0, the pivot +0xfbc, the ground's
        // three words +0xfc8 .. +0xfd3, and nothing else.
        if (rec.hook_by_name("ccm_zoom") && !rec.hook_by_name("ccm_pbase")) {
            int calls = 0, only = 0, copied = 0;
            for (const auto& c : rec.calls("ccm_zoom")) {
                const auto pre = c.pre_dump("self"), post = c.post_dump("self");
                if (pre.size() != cc::kMoverSize || post.size() != cc::kMoverSize) continue;
                ++calls;
                only += Same(pre.data(), post.data(), cc::kTarget) && Same(pre.data() + cc::kCollisionSource, post.data() + cc::kCollisionSource, cc::kMoverSize - cc::kCollisionSource);
                copied += Same(post.data() + cc::kTarget, post.data() + cc::kPivot, 12);
            }
            Check(calls > 0 && only == calls && copied == calls, session + " 0x997ea0 writes +0xfb0 .. +0xfd3 alone and leaves the target the pivot's copy (" + std::to_string(only) + " and " + std::to_string(copied) + " of " + std::to_string(calls) +
                                                                     " calls; the values are not replayed: its inputs are in no dump)");
        }
        const Timeline ctxs(rec, "ccm_ctx"), frames(rec, "ccm_frame"), planes(rec, "ccm_planes"), collides(rec, "ccm_collide"), dirs(rec, "ccm_dir"), nodes(rec, "nav_cam2"), turns(rec, "hfx_turn");
        std::map<uint64_t, std::span<const uint8_t>> ctxOf;
        for (const auto& c : ctxs.calls) ctxOf[c.frame] = c.post_dump("ctx");
        const auto solves = rec.calls("ccm_solve");
        const size_t size = solves.empty() ? 0 : solves[0].pre_dump("self").size();
        const bool whole = size == cc::kMoverSize;  // the take has what the solve reads
        int calls = 0, idle = 0, idleChanged = 0, ran = 0, exact = 0, bad = 0, noCtx = 0, changes = 0, clockChecks = 0, clockExact = 0, setModified = 0, ruleCalls = 0, defaultCalls = 0,
            boomModified = 0, blendedModified = 0, moved = 0, picks = 0, pickNamed = 0;
        int skipped = 0, snaps = 0, argsSame = 0, collided = 0, positions = 0, positionsSame = 0, frusta = 0, frustaSame = 0, planesSame = 0, pushes = 0, pushesSame = 0, pushesMoved = 0,
            pitchOffsets = 0, pitchUnknown = 0, aspectUnknown = 0, aspectLow = 0, aspectHigh = 0, actorFromFrame = 0, actorKept = 0, shortened = 0, pastLimit = 0, pastBelow = 0, framingOff = 0;
        float limitLow = -std::numeric_limits<float>::infinity(), limitHigh = std::numeric_limits<float>::infinity();  // the scale limit is in [low, high)
        std::map<uint64_t, uint32_t> ruleOf;  // a rule pointer -> the rule speeds that reproduce every call so far (a bit each)
        struct LensAt { uint64_t qpc; float lens, aspect; };
        std::vector<LensAt> lenses;  // the camera's lens and the viewport's aspect after every solve that ran
        bool haveClock = false, havePosition = false;
        double now = 0;
        uint64_t clockFrame = 0;
        Vec3 position{};  // the camera actor's node position after the last solve
        for (const auto& c : solves) {
            ++calls;
            const auto pre = c.pre_dump("self"), post = c.post_dump("self");
            const ts::Regs& r = c.pre_regs();
            const float dt = r.xmm_f(2);
            const bool snap = (r.r9 & 0xff) != 0, collide = whole ? c.pre_dump("stk")[0] != 0 : r.xmm_u(2) != 0x3a83126fu;
            if (!snap && !collide) {  // FrameA's
                ++idle;
                idleChanged += !Same(pre.data(), post.data(), size);
                continue;
            }
            const auto inDirs = dirs.Inside(c);
            if (whole && inDirs.empty() && Same(pre.data(), post.data(), size)) {  // no target, or one that skips the solve
                ++skipped;
                continue;
            }
            ++ran;
            snaps += snap;
            const auto inCtx = ctxs.Inside(c);
            std::span<const uint8_t> ctx;
            if (!inCtx.empty()) ctx = inCtx[0]->post_dump("ctx");
            else if (const auto it = ctxOf.find(c.frame); it != ctxOf.end()) ctx = it->second;
            else {
                ++noCtx;
                continue;
            }
            {  // 0x996910 ran in vf13 before this solve: the words it left against the blended context's ZoomToFitEnemiesByName (blender +0x98 +0x2b8 / +0x2f4)
                uint8_t image[cc::kMoverSize];
                std::memcpy(image, pre.data(), size);
                const bool named = ctx[0x98 + 0x2b8 - 0x228] != 0;
                const int index = cc::PickZoomEntry(image, named, ts::at<uint32_t>(ctx, 0x98 + 0x2f4 - 0x228), config);
                picks += ts::at<uint32_t>(image, cc::kZoomName) == ts::at<uint32_t>(pre, cc::kZoomName) && (index >= 0) == (ts::at<uint64_t>(pre, cc::kZoomEntry) != 0);
                pickNamed += named;
            }
            if (haveClock)
                for (; clockFrame < c.frame; ++clockFrame) now += rec.frame(clockFrame + 1).dt_f64();
            const uint64_t entryPtr = ts::at<uint64_t>(pre, cc::kZoomEntry), speedPtr = ts::at<uint64_t>(pre, cc::kZoomSpeed);
            const bool isDefault = speedPtr == 0 || speedPtr == entryPtr + 0x58;
            (isDefault ? defaultCalls : ruleCalls)++;
            cc::SolveIn in;
            cc::DistanceIn& dist = in.distance;
            dist.boomModified = ctx[0x2c0 + 0x48] != 0;
            dist.distanceModified = ctx[0x48 + 0x2c] != 0, dist.distance = ts::at<float>(ctx, 0x48 + 0x28);
            boomModified += dist.boomModified, blendedModified += dist.distanceModified;
            const double timeAfter = ts::at<double>(post, cc::kDistanceTime);
            const bool changed = !Same(pre.data() + cc::kDistanceTime, post.data() + cc::kDistanceTime, 8);
            dist.now = haveClock ? now : timeAfter;

            // What the whole solve reads beside the distance step's.
            uint8_t hitEffects[0x120] = {};
            const ts::Call* collideCall = nullptr;
            const ts::Call* node = nullptr;
            std::vector<Vec3> actors;
            float lens = std::numeric_limits<float>::quiet_NaN();
            if (whole) {
                in.target = r.rdx != 0, in.targetActor = true, in.snap = snap, in.collide = collide, in.node = true, in.actorNode = true;
                in.fovDegrees = ts::at<float>(ctx, 0x28);
                if (const ts::Call* turn = turns.LastBefore(c)) std::memcpy(hitEffects, turn->post_dump("comp").data(), sizeof hitEffects);
                in.hitEffects = hitEffects, in.cameraLens = &lens, in.viewport41c = kAspect, in.frustumMult = config.frustum;
                if (const auto inPlanes = planes.Inside(c); !inPlanes.empty()) {  // the viewport's aspect: the float near 16 / 9 that gives the frustum's top and bottom
                    const float lensSet = msm2::hitfx::Lens(hitEffects, float(msm2::sf(in.fovDegrees) * msm2::FloatFromBits(0x3c8efa35u)));
                    const float top = ts::at<float>(inPlanes[0]->pre_dump("stk"), 8), bottom = -ts::at<float>(inPlanes[0]->pre_dump("stk"), 0x10);
                    bool found = false;
                    for (int ulps = 0; ulps <= 8 && !found; ulps++)
                        for (int sign : {1, -1}) {
                            const float aspect = __builtin_bit_cast(float, __builtin_bit_cast(uint32_t, kAspect) + uint32_t(sign * ulps));
                            const cc::Frustum fr = cc::FramingFrustum(lensSet, aspect, config.frustum);
                            if (found || fr.top != top || fr.bottom != bottom) continue;
                            in.viewport41c = aspect, found = true;
                            aspectLow = std::min(aspectLow, sign * ulps), aspectHigh = std::max(aspectHigh, sign * ulps);
                        }
                    aspectUnknown += !found;
                }
                // The pitch the view direction got (ccm_dir's first call: xmm2) is the pitch less the offset.
                const float pitch = ts::at<float>(pre, cc::kPitch), seen = inDirs.empty() ? std::numeric_limits<float>::quiet_NaN() : inDirs[0]->pre_regs().xmm_f(2);
                const auto gives = [&](float offset) {
                    const float got = float(msm2::sf(pitch) - offset);
                    return Same(&got, &seen, 4);
                };
                if (gives(0.0f)) in.pitchOffset = 0.0f;
                else if (gives(pitch - seen)) in.pitchOffset = pitch - seen, ++pitchOffsets;
                else ++pitchUnknown;
                in.scaleLimit = post[cc::kPastLimit] ? -std::numeric_limits<float>::infinity() : std::numeric_limits<float>::infinity();
                if (const auto inCollide = collides.Inside(c); !inCollide.empty()) collideCall = inCollide[0];
                node = nodes.Round(c);  // FrameB's vf14: the node after it has the position the solve set
                const Vec3 frame = ts::at<Vec3>(pre, cc::kFrameMatrix + 0x30);
                if (havePosition && !snap) actors = {position};
                else if (havePosition) actors = {frame, position};
                else actors = {frame};
            } else {
                actors = {Vec3{}};
            }

            const uint32_t rules = isDefault ? 1u : ruleOf.count(speedPtr) ? ruleOf[speedPtr] : (1u << entry.ruleSpeeds.size()) - 1;
            uint32_t okRules = 0;
            bool okSet = false, okArgs = false, okFrame = false;
            cc::SolveOut out;
            for (size_t q = 0; q < (isDefault ? 1 : entry.ruleSpeeds.size()); q++) {
                if (!(rules >> q & 1)) continue;
                dist.speed = isDefault ? (entryPtr ? &entry.defaultSpeed : nullptr) : &entry.ruleSpeeds[q];
                bool hit = false;
                for (int set = 0; set < 2 && !hit; set++)
                    for (size_t a = 0; a < actors.size() && !hit; a++) {
                        dist.setDistanceModified = set != 0, dist.setDistance = ts::at<float>(post, cc::kDistanceGoal);
                        uint8_t image[cc::kMoverSize];
                        std::memcpy(image, pre.data(), size);
                        TakeWorld world;
                        world.call = collideCall;
                        cc::SolveOut got;
                        if (whole) {
                            in.actorPosition = actors[a];
                            lens = std::numeric_limits<float>::quiet_NaN();
                            got = cc::Solve(image, dt, in, world);
                        } else {
                            cc::DistanceStep(image, dt, dist);
                        }
                        if (!Same(image, post.data(), size)) continue;
                        hit = true;
                        okRules |= 1u << q;
                        okSet = set != 0, okArgs = world.argsSame, okFrame = a == 0 && snap, out = got;
                    }
            }
            if (okRules) {
                ++exact;
                setModified += okSet;
                if (!isDefault) ruleOf[speedPtr] = okRules;
            } else if (bad++ < 6) {
                std::printf("   frame %llu differs: fit %.4f held %.4f -> %.4f, distance %.5f -> %.5f, goal %.4f -> %.4f, gain %.2f -> %.2f, dir %d -> %d, dt %.6f\n", (unsigned long long)c.frame,
                            ts::at<float>(pre, cc::kFitDistance), ts::at<float>(pre, cc::kHeldDistance), ts::at<float>(post, cc::kHeldDistance), ts::at<float>(pre, cc::kDistance),
                            ts::at<float>(post, cc::kDistance), ts::at<float>(pre, cc::kDistanceGoal), ts::at<float>(post, cc::kDistanceGoal), ts::at<float>(pre, cc::kDistanceGain),
                            ts::at<float>(post, cc::kDistanceGain), ts::at<int32_t>(pre, cc::kDistanceDir), ts::at<int32_t>(post, cc::kDistanceDir), dt);
            }
            moved += !Same(pre.data(), post.data(), size);
            if (changed) {
                ++changes;
                if (haveClock) ++clockChecks, clockExact += Same(&now, &timeAfter, 8);
                haveClock = true, now = timeAfter, clockFrame = c.frame;
            }
            if (!whole) continue;
            if (okRules && !std::isnan(lens)) lenses.push_back({c.post->qpc, lens, in.viewport41c});

            // The solve's other results, and its callees on their own.
            if (collideCall) ++collided, argsSame += okRules && okArgs;
            if (okRules) {
                actorFromFrame += okFrame, actorKept += snap && !okFrame;
                const float scale = ts::at<float>(post, cc::kCollisionScale);
                if (post[cc::kPastLimit] && scale < 1.0f) ++pastBelow;  // the component's limit is another on these solves (dev/camera-9: frames 4603 .. 4609, the camera pressed to 0.03 of its length)
                else if (post[cc::kPastLimit]) ++pastLimit, limitHigh = std::min(limitHigh, scale);
                else limitLow = std::max(limitLow, scale);
                shortened += post[cc::kShortened] != 0;
            }
            if (node) {
                ++positions;
                positionsSame += okRules && out.positionSet && Same(&out.position, node->post_dump("cam").data() + 0x30, 12);
                position = ts::at<Vec3>(node->post_dump("cam"), 0x30), havePosition = true;
            } else if (okRules && out.positionSet) {
                position = out.position, havePosition = true;  // the enter's solve: no vf14 round it; FrameB's solve of this frame starts from it
            }
            framingOff += pre[cc::kFraming] == 0;
            for (const ts::Call* pl : planes.Inside(c)) {  // 0x994f50's frustum (the lens the solve set) and 0x9945e0's planes
                ++frusta;
                const cc::Frustum fr = cc::FramingFrustum(lens, in.viewport41c, config.frustum);
                const ts::Regs& pr = pl->pre_regs();
                const auto stk = pl->pre_dump("stk");
                const float a = fr.left, b = float(-msm2::sf(fr.right)), top = fr.top, d = float(-msm2::sf(fr.bottom));
                const float near = pr.xmm_f(1), far = pr.xmm_f(2), left = pr.xmm_f(3);
                const bool same = Same(&fr.nearDist, &near, 4) && Same(&fr.farDist, &far, 4) && Same(&a, &left, 4) && Same(&b, stk.data(), 4) && Same(&top, stk.data() + 8, 4) && Same(&d, stk.data() + 0x10, 4);
                frustaSame += same;
                msm2::Vec4 got[6];
                cc::FrustumPlanes(ts::at<msm2::Mat4>(pl->pre_dump("m"), 0), near, far, left, ts::at<float>(stk, 0), ts::at<float>(stk, 8), ts::at<float>(stk, 0x10), got);
                planesSame += Same(got, pl->post_dump("planes").data(), sizeof got);
            }
            for (const ts::Call* fc : frames.Inside(c)) {  // 0x993100: the pivot in and out, with the frustum of the lens the solve set
                ++pushes;
                const Vec3 pivot = ts::at<Vec3>(fc->pre_dump("in"), 0);
                const Vec3 got = cc::FramePivot(pre.data(), pivot, fc->pre_regs().xmm_f(3), cc::FramingFrustum(lens, in.viewport41c, config.frustum));
                pushesSame += Same(&got, fc->post_dump("out").data(), 12);
                pushesMoved += !Same(&pivot, fc->post_dump("out").data(), 12);
            }
        }
        // ---- vf13's steps with their inputs read (dev/camera-7: round thirteen's hooks) ------------------------------------------------------
        // The blender's image at a time: the last ccm_blend that ended before it (the update runs once a frame, before the camera's FrameA).
        std::vector<std::pair<uint64_t, const ts::Call*>> blendAt;
        std::vector<ts::Call> blendCalls;
        if (rec.hook_by_name("ccm_blend")) blendCalls = rec.calls("ccm_blend");
        for (const auto& c : blendCalls) blendAt.push_back({c.post->qpc, &c});
        std::sort(blendAt.begin(), blendAt.end());
        const auto blendBefore = [&](uint64_t qpc) -> const ts::Call* {
            const auto it = std::lower_bound(blendAt.begin(), blendAt.end(), qpc, [](const auto& a, uint64_t q) { return a.first < q; });
            return it == blendAt.begin() ? nullptr : std::prev(it)->second;
        };
        const Timeline limits(rec, "ccm_limit"), zooms(rec, "ccm_zoom");
        // 0x993460's answer is read (ccm_limit: the height in xmm1, the answer in xmm0): the ground component's ceiling and floor are in no dump,
        // so LimitHeight itself is not replayed, only its place in its two callers. A changed height is given as a ceiling at that height.
        const auto limitOf = [&](const ts::Call& outer, cc::SourceIn& in, int& changed) {
            const auto inside = limits.Inside(outer);
            if (inside.size() != 1) return false;
            const float y = inside[0]->pre_regs().xmm_f(1), out = inside[0]->post_regs().xmm_f(0);
            in.ceiling = !SameF(y, out), in.ceilingY = out, in.floor = false, in.groundLimit = 0, in.ceilingLimit = 0;
            changed += in.ceiling;
            return true;
        };
        // 0x997ea0 (PivotTrack) whole. Read: the mover before, dt (xmm1), snap (r9b), the hero's matrix (`heroxf`: the node's actor's; the node's
        // own copy +0x78, which its vf11 returns, is in the dump for its first 8 bytes only: compared), the camera actor's place (ccm_pbase), the
        // blended BasePivot's offset and MaxGroundInfluenceScreenPct (the blender's image: +0x130, +0x140), the ground's height as ProfileStep got it
        // (ccm_pstep's xmm1), the offset component's y (ccm_poff +0x58), the pivot component and its config (ccm_pblend), the camera's lens (what the
        // last solve set), 0x993460's answer. Searched: whether the ground was found when its height is the base's (the clamp alone differs), the
        // viewport's aspect (within 8 ulps of 16 / 9, as the solve's), the ground's height on a snap (the eased height the image has after).
        if (rec.hook_by_name("ccm_pbase") && whole) {
            const Timeline bases(rec, "ccm_pbase"), offs(rec, "ccm_poff"), pblends(rec, "ccm_pblend"), steps(rec, "ccm_pstep"), eases(rec, "ccm_pease");
            int calls = 0, same = 0, snaps = 0, noInput = 0, nodeSame = 0, foundRead = 0, foundEither = 0, blendOn = 0, blendSame = 0, blendMoved = 0, limited = 0, lowered = 0, noGround = 0, aspectOff = 0, nodeRead = 0, nodeMoved = 0, foundDumped = 0;
            std::string first;
            for (const auto& c : zooms.calls) {
                const auto pre = c.pre_dump("self"), post = c.post_dump("self");
                const auto xf = Opt(c, false, "heroxf"), node = Opt(c, false, "node");
                const auto inBase = bases.Inside(c), inOff = offs.Inside(c), inBlend = pblends.Inside(c), inStep = steps.Inside(c), inEase = eases.Inside(c);
                const ts::Call* blend = blendBefore(c.pre->qpc);
                ++calls;
                cc::PivotIn in;
                cc::SourceIn limit;
                in.snap = (c.pre_regs().r9 & 0xff) != 0;
                snaps += in.snap;
                const auto lensIt = std::lower_bound(lenses.begin(), lenses.end(), c.pre->qpc, [](const LensAt& a, uint64_t q) { return a.qpc < q; });
                if (xf.size() < 0x40 || inBase.size() != 1 || inBlend.size() != 1 || !blend || !limitOf(c, limit, limited) || (lensIt == lenses.begin() && !inEase.empty() && !in.snap)) {
                    ++noInput;
                    continue;
                }
                const float dt = c.pre_regs().xmm_f(1);
                in.hero = ts::at<msm2::Mat4>(xf, 0);
                nodeSame += node.size() >= 0x80 && Same(node.data() + 0x78, xf.data(), 8);
                if (node.size() >= 0xb8) in.hero = ts::at<msm2::Mat4>(node, 0x78), ++nodeRead, nodeMoved += !Same(node.data() + 0x78, xf.data(), 0x30);  // vf11's copy, whole since dev/camera-8
                in.base = ts::at<Vec3>(inBase[0]->post_dump("out"), 0);
                const auto image = blend->post_dump("self");
                in.pivotOffset = ts::at<Vec3>(image, 0x130), in.groundInfluence = ts::at<float>(image, 0x140);
                in.ground = !inEase.empty();  // ExpDecay runs in the ground component's branch alone
                noGround += !in.ground;
                in.lens = lensIt == lenses.begin() ? 1.0f : std::prev(lensIt)->lens;
                const float aspect0 = lensIt == lenses.begin() ? kAspect : std::prev(lensIt)->aspect;
                in.offsetComponent = !inOff.empty();
                if (in.offsetComponent) in.offsetY = ts::at<float>(inOff[0]->pre_dump("comp"), 0x58);
                {
                    const auto comp = inBlend[0]->pre_dump("comp");
                    const auto cfg = Opt(*inBlend[0], false, "cfg");
                    in.blend.on = comp[0xb0] != 0, in.blend.weight = ts::at<float>(comp, 0xbc), in.blend.from = ts::at<Vec3>(comp, 0x7c), in.blend.to = ts::at<Vec3>(comp, 0x90);
                    if (cfg.size() >= 0x60) in.blend.fraction = ts::at<float>(cfg, 0x58), in.blend.limit = ts::at<float>(cfg, 0x5c);
                    else in.blend.on = false;
                    const Vec3 pivot = ts::at<Vec3>(inBlend[0]->pre_dump("pivot"), 0), got = cc::PivotBlend(in.blend, pivot);
                    blendOn += in.blend.on, blendSame += Same(&got, inBlend[0]->post_dump("out").data(), 12), blendMoved += !Same(&pivot, inBlend[0]->post_dump("out").data(), 12);
                }
                float heights[2];
                int found[2], tries = 0;
                if (!in.ground) heights[0] = 0, found[0] = 0, tries = 1;
                else if (inStep.empty()) heights[0] = heights[1] = ts::at<float>(post, cc::kGroundY), found[0] = 1, found[1] = 0, tries = 2;  // a snap: the height is the image's after
                else if (const auto g = Opt(*inStep[0], false, "ground"); g.size() >= 0x250) heights[0] = ts::at<float>(g, 0x1b8), found[0] = g[0x24c] != 0, tries = 1, ++foundDumped;  // the ground component itself (since dev/camera-8)
                else if (const float y = inStep[0]->pre_regs().xmm_f(1); !SameF(y, in.base.y)) heights[0] = y, found[0] = 1, tries = 1, ++foundRead;
                else heights[0] = heights[1] = y, found[0] = 0, found[1] = 1, tries = 2, ++foundEither;
                bool ok = false;
                int okUlps = 0;
                for (int t = 0; t < tries && !ok; t++)
                    for (int ulps = 0; ulps <= 16 && !ok; ulps++)
                        for (int sign : {1, -1}) {
                            if (ok || (ulps == 0 && sign < 0)) continue;
                            in.viewport41c = __builtin_bit_cast(float, __builtin_bit_cast(uint32_t, aspect0) + uint32_t(sign * ulps));
                            in.groundFound = found[t] != 0, in.groundY = heights[t];
                            std::vector<uint8_t> m(pre.begin(), pre.end());
                            cc::PivotTrack(m.data(), dt, in, limit);
                            ok = Same(m.data(), post.data(), cc::kMoverSize);
                            okUlps = ulps;
                            if (!ok && first.empty() && t == tries - 1 && ulps == 16 && sign < 0)
                                for (size_t at = 0; at < cc::kMoverSize; at++)
                                    if (m[at] != post[at]) {
                                        char b[64];
                                        std::snprintf(b, sizeof b, " (first: frame %llu +0x%zx)", (unsigned long long)c.frame, at);
                                        first = b;
                                        break;
                                    }
                        }
                same += ok, aspectOff += ok && okUlps != 0;
                lowered += ts::at<float>(post, cc::kGroundOffset) != 0.0f;
            }
            Check(calls > 0 && same + noInput == calls && noInput <= 4, session + " 0x997ea0 whole with its inputs read: the mover's 0x1130 bytes after on " + std::to_string(same) + " of " + std::to_string(calls) + " calls (" + std::to_string(noInput) +
                                                           " without an input's dump)" + first + "; " + std::to_string(snaps) + " snaps, the node's copy of the hero's matrix begins as the actor's on " + std::to_string(nodeSame) + " (the node's own matrix read on " + std::to_string(nodeRead) + ", its axes not the actor's on " + std::to_string(nodeMoved) + ")" +
                                                           ", no ground component on " + std::to_string(noGround) + ", the ground component's found byte and height read on " + std::to_string(foundDumped) + ", the ground's height read on " + std::to_string(foundRead) + " and the base's own (found or not: searched) on " +
                                                           std::to_string(foundEither) + ", the pivot lowered toward the ground after on " + std::to_string(lowered) + ", the aspect another than the last solve's on " + std::to_string(aspectOff) +
                                                           ", the height limited on " + std::to_string(limited));
            Check(blendSame == calls - noInput, session + " 0x9d5ea0's pivot out from the pivot in, the component and its config (" + std::to_string(blendSame) + " of " + std::to_string(calls - noInput) + "; the blend on on " +
                                                    std::to_string(blendOn) + ", it moved the pivot on " + std::to_string(blendMoved) + ")");
        }
        // 0x996b40 (CollisionSourceStep) whole. Read: the mover before, the hero's matrix and position (ccm_zoom's `heroxf` of the same FrameA: the
        // same node; 0x378800 of the node's actor is that matrix's position), the blended CollisionSource's two heights (the blender's image +0x188,
        // +0x1a8), 0x993460's answer. Searched: whether the actor's component 0xb1f1e20 holds the source at the hero (two outcomes); the offset
        // component 0xc22b320 (in no dump): absent or zero, else the x and z the image after has less the hero's, so on those calls only the
        // height is checked. Whether those calls have an offset component at all is not seen: the node's matrix (its vf11 copies its +0x78 .. +0xb8;
        // the dump ends at +0x80) may have another position than its actor's, which gives the same x and z and, under an up that is not exactly 1, a
        // height an ulp or two lower: those calls are counted as not replayed. dev/camera-8 dumps the node to +0xc0: there the hero's matrix is the
        // node's own (read), which is not the actor's on 320 calls of a finisher, and the offset is searched only where the source still leaves that
        // matrix's x and z (80 calls of a launch: the offset component, in no dump).
        if (rec.hook_by_name("ccm_limit") && rec.hook_by_name("ccm_pitch") && whole) {
            int calls = 0, same = 0, noInput = 0, free = 0, held = 0, either = 0, limited = 0, toJoint = 0, offsets = 0, open = 0, nodeRead = 0, nodeMoved = 0, nodeOffsets = 0;
            std::string first;
            for (const auto& c : rec.calls("ccm_pitch")) {
                const auto pre = c.pre_dump("self"), post = c.post_dump("self");
                ++calls;
                const ts::Call* zoom = zooms.LastBefore(c);
                const ts::Call* blend = blendBefore(c.pre->qpc);
                cc::SourceIn in;
                const auto xf = zoom && zoom->pre_regs().r8 == c.pre_regs().rdx && zoom->frame == c.frame ? Opt(*zoom, false, "heroxf") : std::span<const uint8_t>{};
                if (xf.size() < 0x40 || !blend || !limitOf(c, in, limited)) {
                    ++noInput;
                    continue;
                }
                in.hero = ts::at<msm2::Mat4>(xf, 0), in.actorPosition = ts::at<Vec3>(xf, 0x30);
                const auto node = Opt(c, false, "target");
                if (node.size() >= 0xb8) in.hero = ts::at<msm2::Mat4>(node, 0x78), ++nodeRead, nodeMoved += !Same(node.data() + 0x78, xf.data(), 0x40);
                const auto image = blend->post_dump("self");
                in.height = ts::at<float>(image, 0x188), in.heightOfJoint = ts::at<float>(image, 0x1a8);
                // The offset component's offset (0xc22b320 +0x4c, in no dump) is SEARCHED: none; else an offset in x and z, the one the image after
                // shows, given in the world's axes (its y is not used); else, with the node's own matrix (dev/camera-8 on), the node's place less the
                // actor's in the world's axes (a knock-down of dev/camera-9, the hero's up tilted: the source is as far beyond the node as the node is
                // from the actor).
                const Vec3 nodeOffset{float(msm2::sf(in.hero.r[3].x) - in.actorPosition.x), float(msm2::sf(in.hero.r[3].y) - in.actorPosition.y), float(msm2::sf(in.hero.r[3].z) - in.actorPosition.z)};
                bool ok[4] = {};
                for (int h = 0; h < (node.size() >= 0xb8 ? 4 : 3); h++) {
                    in.held = h == 1;
                    if (h >= 2) {
                        if (ok[0] || ok[1] || ok[2]) break;
                        in.offsetComponent = in.offsetInWorld = true;
                        in.offset = h == 3 ? nodeOffset : Vec3{ts::at<float>(post, cc::kCollisionSource) - in.hero.r[3].x, 1.0f, ts::at<float>(post, cc::kCollisionSource + 8) - in.hero.r[3].z};
                    }
                    std::vector<uint8_t> m(pre.begin(), pre.end());
                    cc::CollisionSourceStep(m.data(), in);
                    ok[h] = Same(m.data(), post.data(), cc::kMoverSize);
                    offsets += h == 2 && ok[2], nodeOffsets += h == 3 && ok[3];
                    if (h == 2 && !ok[2] && node.size() < 0xb8) {  // the height alone differs, by an ulp or two, with a hero whose up is not exactly 1: the node's matrix is not the actor's then
                        const float gotY = Get<float>(m.data(), cc::kCollisionSource + 4), wantY = ts::at<float>(post, cc::kCollisionSource + 4);
                        std::memcpy(m.data() + cc::kCollisionSource + 4, &wantY, 4);
                        const int32_t ulps = int32_t(__builtin_bit_cast(uint32_t, gotY) - __builtin_bit_cast(uint32_t, wantY));
                        open += Same(m.data(), post.data(), cc::kMoverSize) && ulps >= -2 && ulps <= 2 && in.hero.r[1].y != 1.0f;
                    }
                    if (h >= 2 && !ok[h] && (h == 3 || node.size() < 0xb8) && first.empty())
                        for (size_t at = 0; at < cc::kMoverSize; at++)
                            if (m[at] != post[at]) {
                                char b[64];
                                std::snprintf(b, sizeof b, " (first: frame %llu +0x%zx)", (unsigned long long)c.frame, at);
                                first = b;
                                break;
                            }
                }
                same += ok[0] || ok[1] || ok[2] || ok[3], either += ok[0] && ok[1], free += ok[0] && !ok[1], held += ok[1] && !ok[0];
                toJoint += in.heightOfJoint > 0.0f && ts::at<float>(pre, cc::kCollisionScale) * ts::at<float>(pre, cc::kDistance) < 2.5f;
            }
            Check(calls > 0 && same + open + noInput == calls && noInput <= 4 && open * 100 < calls, session + " 0x996b40 whole with its inputs read: the mover's 0x1130 bytes after on " + std::to_string(same) + " of " + std::to_string(calls) + " calls (" + std::to_string(noInput) +
                                                           " without an input's dump; NOT replayed: " + std::to_string(open) + ", where the height is an ulp or two off under a hero whose up is not 1: the node's own matrix, vf11's +0x78, is in the dump for 8 bytes)" + first +
                                                           "; the source free on " + std::to_string(free) + ", held at the hero on " + std::to_string(held) + ", either on " + std::to_string(either) + ", with a place in x and z that is not the actor's (searched: the image's own) on " + std::to_string(offsets) + ", with the node's place less the actor's for the offset (searched) on " + std::to_string(nodeOffsets) + ", the node's own matrix read on " + std::to_string(nodeRead) + " (not the actor's on " + std::to_string(nodeMoved) + ")" +
                                                           "; the boom within 2.5 m with a joint height on " + std::to_string(toJoint) + ", the height limited on " + std::to_string(limited));
        }
        // 0x993460 (LimitHeight) with the ground component's probe read (dev/camera-8: `probe`, its +0x2bc: the ceiling +0x1a5 / +0xf4 and the floor
        // +0x1a3 / +0xc4). The limits are CombatCameraConfig's PivotHeightLimiting, which the install does not give: the class defaults (vf10 0x1ec9ab0:
        // GroundLimit 0.5, CeilingLimit 0.5).
        if (const ts::HookDef* h = rec.hook_by_name("ccm_limit"); h && std::any_of(h->dumps.begin(), h->dumps.end(), [](const ts::DumpDef& d) { return d.label == "probe"; })) {
            int calls = 0, same = 0, noProbe = 0, ceilings = 0, floors = 0, lowered = 0;
            for (const auto& c : limits.calls) {
                if (!c.post) continue;
                ++calls;
                const auto probe = Opt(c, true, "probe");
                const float y = c.pre_regs().xmm_f(1), out = c.post_regs().xmm_f(0);
                cc::SourceIn in;
                if (probe.size() < 0x1b0) {  // no ground component: the height stays
                    noProbe += SameF(cc::LimitHeight(y, in), out);
                    continue;
                }
                in.ceiling = probe[0x1a5] != 0, in.ceilingY = ts::at<float>(probe, 0xf4), in.floor = probe[0x1a3] != 0, in.floorY = ts::at<float>(probe, 0xc4);
                in.groundLimit = config.groundLimit, in.ceilingLimit = config.ceilingLimit;
                ceilings += in.ceiling, floors += in.floor, lowered += !SameF(y, out);
                same += SameF(cc::LimitHeight(y, in), out);
            }
            Check(calls > 0 && same + noProbe == calls, session + " 0x993460's answer with the ground component's probe read and PivotHeightLimiting from the loader (the class's 0.5, 0.5: the install gives neither): " + std::to_string(same) + " of " + std::to_string(calls) + " calls (without a probe, the height kept: " +
                                                           std::to_string(noProbe) + "; under a ceiling on " + std::to_string(ceilings) + ", a floor found on " + std::to_string(floors) + ", the height lowered on " + std::to_string(lowered) + ")");
        }
        // 0x998350 (ZoomFit) whole, on a worker thread (the batch 0x9912d0), with the rules' answers read (dev/camera-8: round fourteen's hooks). Read:
        // the mover before; the entry's 0x88 bytes (its numbers and rule counts are checked against the install's entry, its three arrays' addresses
        // name the rules); every 0x996760 call's rule and answer (ccm_rule_on) and every 0x993500 call's rule, answer and fit distance before and
        // after (ccm_rule), in their order; the framing frustum as 0x9945e0 got it inside the call (ccm_planes: 0x994f50's answer, so the lens and
        // the aspect are not searched). Not read: the game clock (the close mode never changes in the take, so no clock is written: checked by the
        // image). The speed's address +0x548 is the caller's to store: the entry's +0x58 or the rule's +0x40. Taken from the image after: the words
        // the CloseMode condition leaves in the mover (+0x10a8 .. +0x112f: the close targets, their count, the distance).
        if (rec.hook_by_name("ccm_fit") && !rec.hook_by_name("ccm_cond")) {
            const Timeline ruleOns(rec, "ccm_rule_on"), ruleActs(rec, "ccm_rule"), fitPlanes(rec, "ccm_planes");
            const auto fitEntries = msm2host::LoadCombatCameraFitEntries(archives);
            // The rules themselves. The port's RuleAct gives every action's distance and answer (checked against ccm_rule's). The port's RuleApplies
            // answers the rules whose conditions it can be given the facts of: a rule without conditions, and the two close rules, whose first
            // condition is BaseContext (the blender's base context name +0x70: read from the last ccm_blend before the call) and whose second is the
            // CloseMode condition 0x9962a0 (not ported: its answer is DERIVED, the rule's own answer in the take, when BaseContext held). The eleven
            // always-enforced rules ask for the targets' components and shapes, which are in no dump: their answers are read.
            struct TakeFacts final : cc::RuleFacts {
                uint32_t base = 0;
                bool closeAnswer = false;
                int closeAsked = 0, unread = 0;
                bool InShape(const cc::FitShape&, uint32_t) override { return ++unread, false; }
                bool Component(uint32_t, uint8_t&, bool&, uint32_t&) override { return ++unread, false; }
                bool RangedBias(uint32_t, uint32_t) override { return ++unread, false; }
                bool SymbioteShade(uint32_t) override { return ++unread, false; }
                bool AerialMove(uint32_t) override { return ++unread, false; }
                bool RageMode() override { return ++unread, false; }
                bool Grabbed() override { return ++unread, false; }
                uint32_t BaseContext() override { return base; }
                bool CloseMode(uint8_t*, const cc::FitCondition&, uint32_t*, int32_t&) override { return ++closeAsked, closeAnswer; }
            };
            struct TakeRules final : cc::FitWorld {
                std::vector<const ts::Call*> ons, acts;
                size_t on = 0, act = 0;
                uint64_t lists[3] = {};
                int wrong = 0, applied[3] = {}, acted[3] = {}, byPort = 0, derived = 0, readAnswers = 0, actsWrong = 0;
                uint8_t* mover = nullptr;
                const cc::FitEntry* entry = nullptr;
                TakeFacts facts;
                bool Applies(int list, int index) override {
                    if (on >= ons.size()) return ++wrong, false;
                    const ts::Call& c = *ons[on++];
                    wrong += c.pre_regs().rdx != lists[list] + 0x78 * uint64_t(index);
                    const bool yes = (c.post_regs().rax & 0xff) != 0;
                    const cc::FitRule& rule = entry->rules[list][size_t(index)];
                    const bool known = std::all_of(rule.conditions.begin(), rule.conditions.end(), [](const cc::FitCondition& k) { return k.kind == cc::kCondBaseContext || k.kind == cc::kCondCloseMode; });
                    if (known) {
                        facts.closeAnswer = yes, facts.closeAsked = 0;
                        wrong += cc::RuleApplies(mover, rule, facts) != yes;
                        (facts.closeAsked ? derived : byPort)++;
                    } else {
                        ++readAnswers;
                    }
                    applied[list] += yes;
                    return yes;
                }
                bool Act(int list, int index, float& fit) override {
                    if (act >= acts.size()) return ++wrong, false;
                    const ts::Call& c = *acts[act++];
                    wrong += c.pre_regs().r8 != lists[list] + 0x78 * uint64_t(index) || !Same(&fit, c.pre_dump("fit").data(), 4);
                    const bool yes = cc::RuleAct(mover, entry->rules[list][size_t(index)], fit, facts);
                    actsWrong += !Same(&fit, c.post_dump("fit").data(), 4) || yes != ((c.post_regs().rax & 0xff) != 0);
                    acted[list] += yes;
                    return yes;
                }
            };
            int calls = 0, same = 0, idle = 0, idleSame = 0, noInput = 0, entrySame = 0, ruleCalls = 0, wrong = 0, planesSame = 0, closeOn = 0, raised = 0, lowered = 0, ruleSpeed = 0, rulesWrote = 0, applied[3] = {}, acted[3] = {}, byPort = 0, derived = 0, readAnswers = 0, actsWrong = 0, unread = 0, noBlend = 0, ruleKinds = 0;
            std::string first;
            for (const auto& c : rec.calls("ccm_fit")) {
                if (!c.pre || !c.post) continue;
                const auto pre = c.pre_dump("self"), post = c.post_dump("self");
                ++calls;
                const uint64_t entryAt = ts::at<uint64_t>(pre, cc::kZoomEntry);
                std::vector<uint8_t> m(pre.begin(), pre.end());
                cc::FitIn in;
                TakeRules world;
                world.ons = ruleOns.Inside(c), world.acts = ruleActs.Inside(c);
                if (!entryAt) {  // no entry: nothing runs
                    ++idle;
                    idleSame += !cc::ZoomFit(m.data(), in, world).ran && Same(m.data(), post.data(), cc::kMoverSize) && world.ons.empty() && world.acts.empty();
                    continue;
                }
                const auto entry = Opt(c, false, "entry");
                const auto inPlanes = fitPlanes.Inside(c);
                if (entry.size() < 0x88 || fitEntries.empty() || inPlanes.size() != 1) {
                    ++noInput;
                    continue;
                }
                const cc::FitEntry& e = fitEntries[0];
                const ts::Call* blend = blendBefore(c.pre->qpc);
                noBlend += !blend;
                world.mover = m.data(), world.entry = &e, world.facts.base = blend ? ts::at<uint32_t>(blend->post_dump("self"), 0x70) : 0;
                for (int l = 0; l < 3; l++) world.lists[l] = ts::at<uint64_t>(entry, 0x28 + 0x10 * size_t(l));
                ruleKinds = e.unported == 0 && e.rules[0][0].action.kind == cc::kActScaleByEnemyCount && e.rules[0][0].conditions.empty() && e.rules[1][0].conditions.size() == 2 && e.rules[1][0].conditions[0].kind == cc::kCondBaseContext &&
                            e.rules[1][0].conditions[0].allowNames && !e.rules[1][1].conditions[0].allowNames && e.rules[1][1].action.kind == cc::kActCloseMode && e.rules[2][5].conditions[0].botTypes == 8 && e.rules[2][7].action.value == 6.0f;
                entrySame += ts::at<float>(entry, 0x18) == e.defaultDistance && ts::at<float>(entry, 0x24) == e.offScreenMaxIgnore && ts::at<float>(entry, 0x78) == e.defaultBonus &&
                             ts::at<uint32_t>(entry, 0x30) == e.rules[0].size() && ts::at<uint32_t>(entry, 0x40) == e.rules[1].size() && ts::at<uint32_t>(entry, 0x50) == e.rules[2].size();
                in.entry = &e;
                const ts::Call& pl = *inPlanes[0];
                const auto stk = pl.pre_dump("stk");
                in.frustum.nearDist = pl.pre_regs().xmm_f(1), in.frustum.farDist = pl.pre_regs().xmm_f(2), in.frustum.left = pl.pre_regs().xmm_f(3);
                in.frustum.right = float(-msm2::sf(ts::at<float>(stk, 0))), in.frustum.top = ts::at<float>(stk, 8), in.frustum.bottom = float(-msm2::sf(ts::at<float>(stk, 0x10)));
                {  // the planes 0x9945e0 gave for the frame matrix at the pivot
                    msm2::Mat4 frame = ts::at<msm2::Mat4>(pre, cc::kFrameMatrix);
                    const Vec3 pivot = ts::at<Vec3>(pre, cc::kPivot);
                    frame.r[3] = {pivot.x, pivot.y, pivot.z, 1.0f};
                    msm2::Vec4 got[6];
                    cc::FrustumPlanes(frame, in.frustum.nearDist, in.frustum.farDist, in.frustum.left, ts::at<float>(stk, 0), in.frustum.top, ts::at<float>(stk, 0x10), got);
                    planesSame += Same(&frame, pl.pre_dump("m").data(), 0x30) && Same(got, pl.post_dump("planes").data(), sizeof got);
                }
                const cc::FitOut out = cc::ZoomFit(m.data(), in, world);
                const uint64_t speedAt = out.speedList < 0 ? entryAt + 0x58 : world.lists[out.speedList] + 0x78 * uint64_t(out.speedIndex) + 0x40;
                std::memcpy(m.data() + cc::kZoomSpeed, &speedAt, 8);
                bool wrote = false;  // what the CloseMode condition leaves in the mover (not ported: taken from the image after)
                wrote = !Same(m.data() + cc::kCloseList, post.data() + cc::kCloseList, cc::kMoverSize - cc::kCloseList), std::memcpy(m.data() + cc::kCloseList, post.data() + cc::kCloseList, cc::kMoverSize - cc::kCloseList);
                rulesWrote += wrote;
                const bool ok = Same(m.data(), post.data(), cc::kMoverSize) && world.wrong == 0 && world.actsWrong == 0 && world.facts.unread == 0 && world.on == world.ons.size() && world.act == world.acts.size();
                byPort += world.byPort, derived += world.derived, readAnswers += world.readAnswers, actsWrong += world.actsWrong, unread += world.facts.unread;
                same += ok, wrong += world.wrong, ruleCalls += int(world.on + world.act), closeOn += post[cc::kCloseMode] != 0, ruleSpeed += out.speedList >= 0;
                const float rules = world.act ? ts::at<float>(world.acts[world.act - 1]->post_dump("fit"), 0) : -1.0f, fit = ts::at<float>(post, cc::kFitDistance);
                raised += fit > rules && rules >= 0.0f, lowered += fit < rules;
                for (int l = 0; l < 3; l++) applied[l] += world.applied[l], acted[l] += world.acted[l];
                if (!ok && first.empty())
                    for (size_t at = 0; at < cc::kMoverSize; at++)
                        if (m[at] != post[at]) {
                            char b[64];
                            std::snprintf(b, sizeof b, " (first: frame %llu +0x%zx)", (unsigned long long)c.frame, at);
                            first = b;
                            break;
                        }
            }
            const int ran = calls - idle - noInput;
            Check(calls > 0 && same == ran && idleSame == idle && noInput <= 4 && entrySame == ran && planesSame == ran,
                  session + " 0x998350 whole with the rules' answers read: the mover's 0x1130 bytes after on " + std::to_string(same) + " of " + std::to_string(ran) + " calls with an entry (" + std::to_string(noInput) + " without an input's dump)" + first + "; " +
                      std::to_string(idleSame) + " of " + std::to_string(idle) + " without an entry leave the image; the entry's numbers and rule counts are the install's on " + std::to_string(entrySame) + ", 0x9945e0's planes of the frame matrix at the pivot on " +
                      std::to_string(planesSame) + "; " + std::to_string(ruleCalls) + " calls of 0x996760 and 0x993500 in the port's order (" + std::to_string(wrong) + " out of it); a default / close / always rule applied on " + std::to_string(applied[0]) + " / " +
                      std::to_string(applied[1]) + " / " + std::to_string(applied[2]) + " and its action said yes on " + std::to_string(acted[0]) + " / " + std::to_string(acted[1]) + " / " + std::to_string(acted[2]) + "; the close mode on after on " +
                      std::to_string(closeOn) + ", a rule's speed on " + std::to_string(ruleSpeed) + "; the fit distance above the rules' (the bonus for targets off the screen) on " + std::to_string(raised) + ", below on " + std::to_string(lowered) + "; the CloseMode condition changed its words in the mover (+0x10a8 .. +0x112f: taken from the image after) on " + std::to_string(rulesWrote));
            Check(ran > 0 && actsWrong == 0 && unread == 0 && noBlend == 0 && ruleKinds == 1,
                  session + " the rules by the port: every action's distance and answer from RuleAct (" + std::to_string(acted[0] + acted[1] + acted[2]) + " actions, " + std::to_string(actsWrong) + " differ); RuleApplies answers " + std::to_string(byPort) +
                      " rule calls with its facts read (no conditions, or BaseContext failing: the blender's base context of the last update before, missing on " + std::to_string(noBlend) + "), " + std::to_string(derived) +
                      " with the CloseMode condition's answer DERIVED from the rule's (0x9962a0 is not ported); " + std::to_string(readAnswers) + " answers of the always-enforced rules are read (their facts are in no dump)");
        }
        // 0x998350 (ZoomFit) by the port ALONE: its rules' conditions (RuleApplies with the shape test and the CloseMode condition: ShapeFacts) and
        // actions (RuleAct) run on the mover; the take's answers are the check (dev/camera-9: round fifteen's hooks ccm_cond and ccm_close). Read: the
        // mover before; the entry's bytes; the framing frustum (ccm_planes inside the call); the blender's base context name (the last ccm_blend
        // before); the game clock (ccm_blend's clock dump). Searched: the node's place, which is its own matrix's (vf10 0x985f50 returns +0xa8): the
        // node as the last vf13 before the call had it (ccm_zoom's dump), else as the next one has it; and the clock among the call's frame, the one
        // before and the one after. The pair is the first with which the CloseMode condition's own call (ccm_close: the mover before and after, the
        // list, the answer) replays. DERIVED: the framing target components' stamps (+0x48, in no dump), from what 0x9975b0 writes them: the clock of
        // the last ccm_track call that built the target as the main one or from a source with its byte +0x12. DERIVED, the enemy-class facts (the
        // components' bot type and distance type, the ranged bias, the shade, the aerial move; in no dump): an actor is of a rule's class unless a
        // call of that rule's condition answered no with the actor in its shape (by the port's shape test), over the whole take; so a yes of the
        // take needs an actor in the shape that no call ruled out. Rage mode and grabbed are the condition's own answer (read).
        if (rec.hook_by_name("ccm_fit") && rec.hook_by_name("ccm_cond") && rec.hook_by_name("ccm_close")) {
            const Timeline ruleOns(rec, "ccm_rule_on"), ruleActs(rec, "ccm_rule"), fitPlanes(rec, "ccm_planes"), conds(rec, "ccm_cond"), closes(rec, "ccm_close"), tracks(rec, "ccm_track");
            const auto fitEntries = msm2host::LoadCombatCameraFitEntries(archives);
            std::map<uint64_t, double> gameClock;
            for (const auto& c : blendCalls) gameClock[c.frame] = ts::at<double>(c.pre_dump("clock"), 0x40);
            std::map<uint32_t, std::vector<std::pair<uint64_t, double>>> stamps;  // by the component's handle: when 0x9975b0 stamped it, and the clock then
            for (const ts::Call& c : tracks.calls) {
                const auto clock = gameClock.find(c.frame);
                if (!c.post || clock == gameClock.end()) continue;
                const auto pre = c.pre_dump("self"), post = c.post_dump("self");
                const uint32_t n = std::min(Get<uint32_t>(post.data(), cc::kTargetCount), 32u), sources = std::min(Get<uint32_t>(pre.data(), cc::kSourceCount), 32u);
                for (uint32_t t = 0; t < n; t++) {
                    const size_t at = cc::kTargets + 0x24 * size_t(t);
                    bool fresh = post[at + 0x21] != 0;
                    for (uint32_t q = 0; q < sources; q++) fresh |= Get<uint32_t>(pre.data(), cc::kSources + 0x14 * size_t(q) + 8) == Get<uint32_t>(post.data(), at + 8) && pre[cc::kSources + 0x14 * size_t(q) + 0x12] != 0;
                    if (fresh) stamps[Get<uint32_t>(post.data(), at)].push_back({c.post->qpc, clock->second});
                }
            }
            struct PortFacts final : cc::ShapeFacts {
                const std::map<uint32_t, std::vector<std::pair<uint64_t, double>>>* stamps = nullptr;
                uint64_t when = 0;
                uint32_t base = 0;
                int pass = 0, rule = -1;                   // the always-enforced rule being asked (its one condition is `cond`)
                const cc::FitCondition* cond = nullptr;
                bool answer = false;                       // that rule's answer in the take (rage mode and grabbed)
                std::map<int, std::set<uint32_t>>* ruledOut = nullptr;
                int stale = 0, never = 0;
                bool Stamp(uint32_t t, double& stamp) override {
                    const auto it = stamps->find(Get<uint32_t>(mover, cc::kTargets + 0x24 * size_t(t)));
                    stamp = -1.0e9;
                    if (it != stamps->end()) {
                        const auto last = std::upper_bound(it->second.begin(), it->second.end(), when, [](uint64_t q, const auto& e) { return q < e.first; });
                        if (last != it->second.begin()) stamp = std::prev(last)->second;
                    }
                    never += stamp < 0.0, stale += stamp >= 0.0 && now - stamp > double(0.1f);
                    return true;
                }
                bool Class(uint32_t t) const { return pass == 0 || !(*ruledOut)[rule].count(Get<uint32_t>(mover, cc::kTargets + 0x24 * size_t(t) + 8)); }
                bool Component(uint32_t t, uint8_t& botType, bool& shooter, uint32_t& distanceType) override {
                    const bool is = Class(t);
                    const uint32_t mask = cond ? cond->botTypes : 0;
                    botType = 0;
                    while (botType < 31 && ((mask >> botType) & 1) != (is ? 1u : 0u)) ++botType;
                    shooter = is, distanceType = cond ? (is ? cond->distanceType : cond->distanceType ^ 1u) : 0u;
                    return true;
                }
                bool RangedBias(uint32_t t, uint32_t) override { return Class(t); }
                bool SymbioteShade(uint32_t t) override { return Class(t); }
                bool AerialMove(uint32_t t) override { return Class(t); }
                bool RageMode() override { return answer; }
                bool Grabbed() override { return answer; }
                uint32_t BaseContext() override { return base; }
            };
            struct PortRules final : cc::FitWorld {
                const Timeline* conds = nullptr;
                const Timeline* closes = nullptr;
                std::vector<const ts::Call*> ons, acts;
                size_t on = 0, act = 0;
                uint64_t lists[3] = {};
                uint8_t* mover = nullptr;
                const cc::FitEntry* entry = nullptr;
                PortFacts facts;
                int order = 0, answers = 0, answersWrong = 0, condsAsked = 0, condsWrong = 0, closeAsked = 0, closeWrong = 0, actsWrong = 0, applied[3] = {}, yesOf[3][16] = {}, derivedYes = 0, readFacts = 0;
                bool Applies(int list, int index) override {
                    if (on >= ons.size()) return ++order, false;
                    const ts::Call& c = *ons[on++];
                    order += c.pre_regs().rdx != lists[list] + 0x78 * uint64_t(index);
                    const bool yes = (c.post_regs().rax & 0xff) != 0;
                    const cc::FitRule& rule = entry->rules[list][size_t(index)];
                    const auto inside = conds->Inside(c);
                    facts.rule = list == 2 ? index : -1, facts.cond = rule.conditions.size() == 1 ? &rule.conditions[0] : nullptr, facts.answer = yes;
                    const bool classRule = facts.cond && (facts.cond->kind == cc::kCondDistanceType || facts.cond->kind == cc::kCondRangedBias || facts.cond->kind == cc::kCondSymbioteShade || facts.cond->kind == cc::kCondAerialMove ||
                                                          (facts.cond->kind == cc::kCondSomeWithinShape && (facts.cond->onlyShooters || facts.cond->botTypes != 0)));
                    if (facts.pass == 0) {  // the first pass: who a no rules out
                        if (classRule && !yes && inside.size() == 1) {
                            const uint32_t n = std::min(Get<uint32_t>(mover, cc::kTargetCount), 32u);
                            for (uint32_t t = 0; t < n; t++)
                                if (facts.InShape(facts.cond->shape, t)) (*facts.ruledOut)[index].insert(Get<uint32_t>(mover, cc::kTargets + 0x24 * size_t(t) + 8));
                        }
                        if (std::any_of(rule.conditions.begin(), rule.conditions.end(), [](const cc::FitCondition& k) { return k.kind == cc::kCondCloseMode; }) && yes) {  // the close words the action reads
                            std::vector<uint32_t> states;
                            cc::RuleApplies(mover, rule, facts, &states);
                        }
                        return yes;
                    }
                    std::vector<uint32_t> states;
                    const bool got = cc::RuleApplies(mover, rule, facts, &states);
                    ++answers, answersWrong += got != yes;
                    derivedYes += classRule && yes, readFacts += facts.cond && (facts.cond->kind == cc::kCondRageMode || facts.cond->kind == cc::kCondGrabbed);
                    const size_t asked = size_t(std::count_if(states.begin(), states.end(), [](uint32_t v) { return v != 0; }));
                    condsWrong += asked != inside.size();
                    for (size_t i = 0; i < asked && i < inside.size(); i++) {
                        ++condsAsked, condsWrong += (states[i] == 1) != ((inside[i]->post_regs().rax & 0xff) != 0);
                        if (rule.conditions[i].kind == cc::kCondCloseMode) {  // the CloseMode condition's words in the mover, against its own call's image after
                            const auto in = closes->Inside(*inside[i]);
                            ++closeAsked, closeWrong += in.size() != 1 || !Same(mover + cc::kCloseList, in[0]->post_dump("self").data() + cc::kCloseList, cc::kMoverSize - cc::kCloseList);
                        }
                    }
                    applied[list] += got, yesOf[list][index & 15] += got;
                    return got;
                }
                bool Act(int list, int index, float& fit) override {
                    const bool yes = cc::RuleAct(mover, entry->rules[list][size_t(index)], fit, facts);
                    if (act >= acts.size()) return ++order, yes;
                    const ts::Call& c = *acts[act++];
                    order += c.pre_regs().r8 != lists[list] + 0x78 * uint64_t(index);
                    actsWrong += facts.pass == 1 && (!Same(&fit, c.post_dump("fit").data(), 4) || yes != ((c.post_regs().rax & 0xff) != 0));
                    return yes;
                }
            };
            const auto nodePlace = [&](size_t i, Vec3& out) {
                if (i >= zooms.calls.size()) return false;
                const auto node = Opt(zooms.calls[i], false, "node");
                if (node.size() < 0xb4) return false;
                out = ts::at<Vec3>(node, 0xa8);
                return true;
            };
            std::map<int, std::set<uint32_t>> ruledOut;
            int calls = 0, same = 0, idle = 0, noInput = 0, closeCalls = 0, closeSame = 0, closeYes = 0, closeListed = 0, pairOf[6] = {}, noPair = 0, condSame = 0, order = 0, answers = 0, answersWrong = 0, condsAsked = 0, condsWrong = 0, closeAsked = 0, closeWrong = 0, actsWrong = 0,
                applied[3] = {}, yesOf[3][16] = {}, derivedYes = 0, readFacts = 0, closeOn = 0, ruleSpeed = 0, raised = 0, stale = 0, never = 0, clocksWritten = 0;
            std::string first;
            for (int pass = 0; pass < 2; pass++)
                for (const auto& c : rec.calls("ccm_fit")) {
                    if (!c.pre || !c.post) continue;
                    const auto pre = c.pre_dump("self"), post = c.post_dump("self");
                    const uint64_t entryAt = ts::at<uint64_t>(pre, cc::kZoomEntry);
                    if (!entryAt) {
                        idle += pass;
                        continue;
                    }
                    calls += pass;
                    const auto entry = Opt(c, false, "entry");
                    const auto inPlanes = fitPlanes.Inside(c);
                    const auto inClose = closes.Inside(c);
                    if (entry.size() < 0x88 || fitEntries.empty() || inPlanes.size() != 1 || inClose.size() != 1 || !inClose[0]->post) {
                        noInput += pass;
                        continue;
                    }
                    const cc::FitEntry& e = fitEntries[0];
                    PortRules world;
                    PortFacts& facts = world.facts;
                    facts.stamps = &stamps, facts.when = c.pre->qpc, facts.pass = pass, facts.ruledOut = &ruledOut;
                    const ts::Call* blend = blendBefore(c.pre->qpc);
                    facts.base = blend ? ts::at<uint32_t>(blend->post_dump("self"), 0x70) : 0;
                    // The node's place and the clock: the first pair with which the CloseMode condition's own call replays.
                    const ts::Call& cl = *inClose[0];
                    const auto clPre = cl.pre_dump("self"), clPost = cl.post_dump("self"), clCond = cl.pre_dump("cond"), clList = cl.pre_dump("list");
                    cc::FitCondition closeCond;
                    closeCond.kind = cc::kCondCloseMode, closeCond.requireAttack = clCond[0x10] != 0, closeCond.maxCloseEnemies = ts::at<int32_t>(clCond, 0x14);
                    for (int q = 0; q < 7; q++) closeCond.close[q] = ts::at<float>(clCond, 0x18 + 4 * size_t(q));
                    const size_t next = zooms.FirstFrom(c.pre->qpc);
                    int pair = -1;
                    for (int attempt = 0; attempt < 6 && pair < 0; attempt++) {
                        const auto clock = gameClock.find(c.frame + uint64_t(attempt / 2 == 0 ? 0 : attempt / 2 == 1 ? -1 : 1));
                        Vec3 place;
                        if (clock == gameClock.end() || !nodePlace(attempt % 2 == 0 ? next - 1 : next, place)) continue;
                        std::vector<uint8_t> m(clPre.begin(), clPre.end());
                        PortFacts f = facts;
                        f.mover = m.data(), f.place = place, f.now = clock->second;
                        const bool yes = cc::CloseModeHolds(m.data(), closeCond, reinterpret_cast<const uint32_t*>(clList.data()), ts::at<int32_t>(clList, 0x80), place, clock->second, f);
                        if (yes == ((cl.post_regs().rax & 0xff) != 0) && Same(m.data(), clPost.data(), cc::kMoverSize)) pair = attempt, facts.place = place, facts.now = clock->second;
                    }
                    if (pass) {
                        ++closeCalls, closeSame += pair >= 0, closeYes += (cl.post_regs().rax & 0xff) != 0, closeListed += ts::at<uint32_t>(clPost, cc::kCloseCount) != 0;
                        if (pair >= 0) pairOf[pair]++;
                        else ++noPair;
                        condSame += std::any_of(e.rules[1].begin(), e.rules[1].end(), [&](const cc::FitRule& r) {
                            return r.conditions.size() == 2 && r.conditions[1].kind == cc::kCondCloseMode && r.conditions[1].requireAttack == closeCond.requireAttack && r.conditions[1].maxCloseEnemies == closeCond.maxCloseEnemies &&
                                   Same(r.conditions[1].close, closeCond.close, sizeof closeCond.close);
                        });
                    }
                    if (pair < 0) {  // not replayed: the pair of the last vf13 before and the frame's clock
                        const auto clock = gameClock.find(c.frame);
                        if (clock == gameClock.end() || !nodePlace(next - 1, facts.place)) continue;
                        facts.now = clock->second;
                    }
                    std::vector<uint8_t> m(pre.begin(), pre.end());
                    facts.mover = m.data();
                    world.conds = &conds, world.closes = &closes, world.ons = ruleOns.Inside(c), world.acts = ruleActs.Inside(c), world.mover = m.data(), world.entry = &e;
                    for (int l = 0; l < 3; l++) world.lists[l] = ts::at<uint64_t>(entry, 0x28 + 0x10 * size_t(l));
                    cc::FitIn in;
                    in.entry = &e, in.now = facts.now;
                    const ts::Call& pl = *inPlanes[0];
                    const auto stk = pl.pre_dump("stk");
                    in.frustum.nearDist = pl.pre_regs().xmm_f(1), in.frustum.farDist = pl.pre_regs().xmm_f(2), in.frustum.left = pl.pre_regs().xmm_f(3);
                    in.frustum.right = float(-msm2::sf(ts::at<float>(stk, 0))), in.frustum.top = ts::at<float>(stk, 8), in.frustum.bottom = float(-msm2::sf(ts::at<float>(stk, 0x10)));
                    const cc::FitOut out = cc::ZoomFit(m.data(), in, world);
                    if (!pass) continue;
                    const uint64_t speedAt = out.speedList < 0 ? entryAt + 0x58 : world.lists[out.speedList] + 0x78 * uint64_t(out.speedIndex) + 0x40;
                    std::memcpy(m.data() + cc::kZoomSpeed, &speedAt, 8);
                    const bool ok = Same(m.data(), post.data(), cc::kMoverSize) && world.on == world.ons.size() && world.act == world.acts.size();
                    same += ok, order += world.order, answers += world.answers, answersWrong += world.answersWrong, condsAsked += world.condsAsked, condsWrong += world.condsWrong, closeAsked += world.closeAsked, closeWrong += world.closeWrong;
                    actsWrong += world.actsWrong, derivedYes += world.derivedYes, readFacts += world.readFacts, closeOn += post[cc::kCloseMode] != 0, ruleSpeed += out.speedList >= 0, stale += facts.stale, never += facts.never;
                    clocksWritten += !Same(pre.data() + cc::kCloseModeStart, post.data() + cc::kCloseModeStart, 16);
                    const float rules = world.act ? ts::at<float>(world.acts[world.act - 1]->post_dump("fit"), 0) : -1.0f, fit = ts::at<float>(post, cc::kFitDistance);
                    raised += fit > rules && rules >= 0.0f;
                    for (int l = 0; l < 3; l++) {
                        applied[l] += world.applied[l];
                        for (int q = 0; q < 16; q++) yesOf[l][q] += world.yesOf[l][q];
                    }
                    if (!ok && first.empty())
                        for (size_t at = 0; at < cc::kMoverSize; at++)
                            if (m[at] != post[at]) {
                                char b[64];
                                std::snprintf(b, sizeof b, " (first: frame %llu +0x%zx)", (unsigned long long)c.frame, at);
                                first = b;
                                break;
                            }
                }
            const int ran = calls - noInput;
            Check(closeCalls > 0 && closeSame == closeCalls && condSame == closeCalls,
                  session + " 0x9962a0 (the CloseMode condition) on its own, from the mover before: the answer and the mover's 0x1130 bytes after on " + std::to_string(closeSame) + " of " + std::to_string(closeCalls) + " calls (yes on " + std::to_string(closeYes) +
                      ", a close target listed on " + std::to_string(closeListed) + "); the condition's numbers are those of a close rule of the install on " + std::to_string(condSame) + "; the searched pair (the node's place at the last vf13 before / at the next; the clock of the frame, the one before, the one after) fits first as " +
                      std::to_string(pairOf[0]) + " / " + std::to_string(pairOf[1]) + ", " + std::to_string(pairOf[2]) + " / " + std::to_string(pairOf[3]) + ", " + std::to_string(pairOf[4]) + " / " + std::to_string(pairOf[5]) + ", none " + std::to_string(noPair));
            std::string yes;
            for (int q = 0; q < 11; q++) yes += (q ? " " : "") + std::to_string(yesOf[2][q]);
            Check(calls > 0 && same == ran && noInput <= 4 && order == 0 && answersWrong == 0 && condsWrong == 0 && closeWrong == 0 && actsWrong == 0,
                  session + " 0x998350 by the port alone (RuleApplies with the port's shape test and CloseMode condition, RuleAct; nothing taken from the image after): the mover's 0x1130 bytes after on " + std::to_string(same) + " of " + std::to_string(ran) +
                      " calls with an entry (" + std::to_string(noInput) + " without an input's dump, " + std::to_string(idle) + " without an entry)" + first + "; the take's 0x996760 answers " + std::to_string(answers - answersWrong) + " of " + std::to_string(answers) +
                      ", its 0x995bf0 answers " + std::to_string(condsAsked - condsWrong) + " of " + std::to_string(condsAsked) + " (and no condition asked that the take did not ask), the close words after the CloseMode condition " + std::to_string(closeAsked - closeWrong) + " of " +
                      std::to_string(closeAsked) + ", every action's distance and answer (" + std::to_string(actsWrong) + " differ), the calls in the port's order (" + std::to_string(order) + " out of it); a default / close rule applied on " + std::to_string(applied[0]) + " / " +
                      std::to_string(applied[1]) + ", the always-enforced rules on " + yes + "; the close mode on after on " + std::to_string(closeOn) + " (its clocks written on " + std::to_string(clocksWritten) + "), a rule's speed on " + std::to_string(ruleSpeed) +
                      ", the bonus for targets off the screen on " + std::to_string(raised) + "; DERIVED: the stamps (a listed target's more than 0.1 s old on " + std::to_string(stale) + " lookups, never stamped on " + std::to_string(never) +
                      "), the enemy-class facts (a yes with an actor in the shape that no call ruled out: " + std::to_string(derivedYes) + "); read: rage mode and grabbed (" + std::to_string(readFacts) + " answers)");
        }
        // 0x9972e0 (FillSources) with its 0x992490 calls, on worker threads (dev/camera-8 on: ccm_fill with the mover whole, ccm_add with the handle and
        // the answer). Read: the mover before; the handles in their order and whether each was listed; the frame number (ccm_blend's clock dump of
        // the frame). Taken from the image after, so NOT checked: what 0x992490 reads of a listed actor (its two components' handles, its word, the
        // air, on-screen and seen bytes) and the next query's handle +0xcd0. Not seen: which add is the lock's target's (the last one or none: the list
        // is the same either way), a valid actor that is not listed (a rider, a 33rd: none in the takes). So the take checks the order, the counts
        // +0xc84 .. +0xc90, the frame number and that nothing else is written; the facts' reading is the oracle's.
        if (rec.hook_by_name("ccm_fill") && rec.hook_by_name("ccm_add")) {
            const Timeline adds(rec, "ccm_add");
            std::map<uint64_t, uint32_t> frameNumber;
            for (const auto& c : blendCalls) frameNumber[c.frame] = ts::at<uint32_t>(c.pre_dump("clock"), 0x54);
            int calls = 0, same = 0, off = 0, offSame = 0, unseen = 0, added = 0, listed = 0, refused = 0, air = 0, plain = 0, seen = 0, frameRead = 0, most = 0, queries = 0, elsewhere = 0;
            std::string first;
            for (const auto& c : rec.calls("ccm_fill")) {
                if (!c.pre || !c.post) continue;
                const auto pre = c.pre_dump("self"), post = c.post_dump("self");
                ++calls;
                std::vector<uint8_t> m(pre.begin(), pre.end());
                const auto inside = adds.Inside(c);
                cc::FillIn in;
                if (!pre[cc::kSourcesOn]) {
                    ++off, cc::FillSources(m.data(), in);
                    offSame += inside.empty() && Same(m.data(), post.data(), cc::kMoverSize);
                    continue;
                }
                const uint32_t count = Get<uint32_t>(post.data(), cc::kSourceCount);
                if (Get<uint32_t>(post.data(), cc::kSourceWord) != count || count > 32) {  // a valid actor that was not listed: its facts are in no dump
                    ++unseen;
                    continue;
                }
                std::vector<cc::SourceActor> list;
                uint32_t at = 0;
                for (const ts::Call* a : inside) {
                    cc::SourceActor actor;
                    actor.actor = uint32_t(a->pre_regs().rdx);
                    if (a->post && (a->post_regs().rax & 0xff) != 0 && at < count) {
                        const size_t e = cc::kSources + 0x14 * size_t(at++);
                        actor.valid = true, actor.framing = Get<uint32_t>(post.data(), e), actor.other = Get<uint32_t>(post.data(), e + 4), actor.word = Get<uint32_t>(post.data(), e + 0xc);
                        actor.air = post[e + 0x10] != 0, actor.onScreen = post[e + 0x11] != 0, actor.seen = post[e + 0x12] != 0;
                        air += actor.air, plain += actor.onScreen, seen += actor.seen;
                    } else {
                        ++refused;
                    }
                    list.push_back(actor);
                }
                const auto number = frameNumber.find(c.frame);
                in.frame = number != frameNumber.end() ? number->second : Get<uint32_t>(post.data(), cc::kSourceFrame), frameRead += number != frameNumber.end();
                in.list = list;
                cc::FillSources(m.data(), in);
                queries += !Same(m.data() + cc::kSourceQuery, post.data() + cc::kSourceQuery, 4);
                std::memcpy(m.data() + cc::kSourceQuery, post.data() + cc::kSourceQuery, 4);
                // The filler's own words: +0xa00 .. +0xc93 and the query's handle. Elsewhere the image may differ from the one before by another thread's
                // writes during the call (the fill runs on a worker; +0xc94 .. is the main target's, written by the message handler 0x991a30 and vf13).
                const bool ok = Same(m.data() + cc::kSourceFrame, post.data() + cc::kSourceFrame, cc::kLastTarget - cc::kSourceFrame);
                elsewhere += ok && !Same(m.data(), post.data(), cc::kMoverSize);
                same += ok, added += int(inside.size()), listed += int(count), most = std::max(most, int(count));
                if (!ok && first.empty())
                    for (size_t b = 0; b < cc::kMoverSize; b++)
                        if (m[b] != post[b]) {
                            char t[64];
                            std::snprintf(t, sizeof t, " (first: frame %llu +0x%zx)", (unsigned long long)c.frame, b);
                            first = t;
                            break;
                        }
            }
            const int ran = calls - off - unseen;
            Check(calls > 0 && ran > 0 && same == ran && elsewhere * 100 < ran && offSame == off && unseen == 0,
                  session + " 0x9972e0 with the handles and answers of its 0x992490 calls read and the listed actors' facts taken from the image after: the filler's words after (+0xa00 .. +0xc93) on " + std::to_string(same) + " of " + std::to_string(ran) + " fills" + first + ", the rest of the mover as before on all but " + std::to_string(elsewhere) + " (another thread's writes from +0xc94 during the call) (" +
                      std::to_string(offSame) + " of " + std::to_string(off) + " with the filler off leave the image; " + std::to_string(unseen) + " with a valid actor not listed); " + std::to_string(added) + " actors handed in, " + std::to_string(listed) + " listed (at most " +
                      std::to_string(most) + " a fill), " + std::to_string(refused) + " not valid; in the air " + std::to_string(air) + ", on screen " + std::to_string(plain) + ", seen " + std::to_string(seen) + "; the frame number read on " + std::to_string(frameRead) +
                      "; the next query's handle changed on " + std::to_string(queries));
        }
        // 0x9975b0 (TrackTargets) whole with its inputs read. Read: the mover before; the lock component's mode, target and clock (ccm_tlock +0x54,
        // +0x74, +0x60); the framer's target (ccm_tframer's out); the attack component's answer and clock (ccm_tattack's al, +0x88); the hero's
        // position and every other source's (ccm_tpos in order); the main target's place and what 0x9952d0 wrote in the mover (ccm_tmain); the game
        // clock, the frame time and the frame number (ccm_blend's clock dump of the frame). Searched: 0x9d9300's answer (two outcomes, asked only with
        // a lock target not older than +0xca8) and 0xf27050's target (the main target the image has after, or none). Not in a dump: the framing
        // target components (the kind is the image's after; a source within the distances that is not built counts as skipped by its byte +0x5c).
        // dev/camera-8 has no ccm_tpos (dropped for the frame rate): there the places are searched as on dev/camera-4 .. 6 (the hero's among nav_hero's
        // of the frame, the one before and the one after; a built source's is the target's place in the image after, another's beyond the
        // distances), and the pick's inputs are read as above.
        if (rec.hook_by_name("ccm_tmain") && rec.hook_by_name("ccm_blend")) {
            const bool places = rec.hook_by_name("ccm_tpos") != nullptr;
            const Timeline locks(rec, "ccm_tlock"), framers(rec, "ccm_tframer"), attacks(rec, "ccm_tattack"), mains(rec, "ccm_tmain"), poss(rec, "ccm_tpos");
            std::map<uint64_t, Vec3> heroAt;
            if (!places && rec.hook_by_name("nav_hero"))
                for (const auto& c : rec.calls("nav_hero"))
                    if (const auto xf = c.pre_dump("xf"); xf.size() >= 0x40) heroAt[c.frame] = Get<Vec3>(xf.data(), 0x30);
            std::map<uint64_t, std::span<const uint8_t>> clockOf;
            for (const auto& c : blendCalls) clockOf[c.frame] = c.pre_dump("clock");
            struct ReadWorld final : cc::TrackWorld {
                const uint8_t* before = nullptr;
                const uint8_t* after = nullptr;
                std::vector<const ts::Call*> pos, main;
                size_t nextPos = 0, nextMain = 0;
                int skipped = 0, missing = 0;
                bool places = true;
                cc::FramingTarget targets[40];
                int Built(uint32_t source) const {
                    const uint32_t id = Get<uint32_t>(before, cc::kSources + 0x14 * size_t(source) + 8), n = std::min(Get<uint32_t>(after, cc::kTargetCount), 32u);
                    for (uint32_t t = 0; t < n; t++)
                        if (Get<uint32_t>(after, cc::kTargets + 0x24 * size_t(t) + 8) == id) return int(t);
                    return -1;
                }
                Vec3 Position(uint8_t* m, uint32_t source, bool isMain, const Vec3& hero) override {
                    if (isMain && nextMain < main.size()) {  // 0x9952d0: its answer, and the words it wrote in the mover
                        const ts::Call& c = *main[nextMain++];
                        const auto pre = c.pre_dump("self"), post = c.post_dump("self");
                        for (size_t at = 0; at < cc::kMoverSize; at++)
                            if (pre[at] != post[at]) m[at] = post[at];
                        return ts::at<Vec3>(c.post_dump("out"), 0);
                    }
                    if (!isMain && nextPos < pos.size()) return ts::at<Vec3>(pos[nextPos++]->post_dump("p"), 0);
                    if (!places) {  // searched: the place the image after has for the source's target
                        const int t = Built(source);
                        return t < 0 ? Vec3{hero.x + 1.0e6f, hero.y, hero.z} : Get<Vec3>(after, cc::kTargets + 0x24 * size_t(t) + 0xc);
                    }
                    ++missing;
                    return Vec3{hero.x + 1.0e6f, hero.y, hero.z};
                }
                cc::FramingTarget& Target(uint32_t source) override {
                    const int t = Built(source);
                    targets[source] = {};
                    if (t >= 0) targets[source].kind = Get<uint32_t>(after, cc::kTargets + 0x24 * size_t(t));
                    else if (places) targets[source].skip = 1, ++skipped;
                    return targets[source];
                }
                uint32_t ActorId(uint32_t source) override { return Get<uint32_t>(before, cc::kSources + 0x14 * size_t(source) + 8); }
            } world;
            int calls = 0, same = 0, noInput = 0, framer = 0, lockNamed = 0, validAsked = 0, attackYes = 0, mainsPlaced = 0, built = 0, skipped = 0, missing = 0, withMain = 0, stale = 0, fromLock = 0, fromAttack = 0, fromFramer = 0, keptOrNone = 0, tries[4] = {};
            std::string first;
            for (const auto& c : rec.calls("ccm_track")) {
                const auto pre = c.pre_dump("self"), post = c.post_dump("self");
                ++calls;
                if (Get<uint64_t>(pre.data(), cc::kZoomEntry) == 0) {  // nothing runs without a zoom entry
                    same += Same(pre.data(), post.data(), cc::kMoverSize);
                    continue;
                }
                const auto inLock = locks.Inside(c), inFramer = framers.Inside(c), inAttack = attacks.Inside(c), inMain = mains.Inside(c);
                auto inPos = poss.Inside(c);
                const auto clock = clockOf.find(c.frame);
                if (inLock.size() != 1 || (places && inPos.empty()) || clock == clockOf.end()) {
                    ++noInput;
                    continue;
                }
                cc::TrackIn in;
                const auto lock = inLock[0]->pre_dump("comp");
                in.lockMode = lock[0x54], in.lockTarget = ts::at<uint32_t>(lock, 0x74), in.lockTime = ts::at<double>(lock, 0x60);
                if (!inFramer.empty()) in.framerTarget = ts::at<uint32_t>(inFramer[0]->post_dump("out"), 0);
                if (!inAttack.empty()) in.attack = (inAttack[0]->post_regs().rax & 0xff) != 0, in.attackTime = ts::at<double>(inAttack[0]->pre_dump("comp"), 0x88);
                if (places) in.hero = ts::at<Vec3>(inPos[0]->post_dump("p"), 0), inPos.erase(inPos.begin());
                in.now = ts::at<double>(clock->second, 0x40), in.frameTime = float(ts::at<double>(clock->second, 0x48)), in.frame = ts::at<uint32_t>(clock->second, 0x54);
                in.maxDistance = config.targetMaxDistance, in.entryMaxDistance = entry.maxDistance, in.entryMaxVertical = entry.maxVertical;
                framer += in.framerTarget != 0, lockNamed += in.lockTarget != 0, attackYes += in.attack;
                stale += Get<uint32_t>(pre.data(), cc::kSourceFrame) != in.frame;
                const uint32_t after = Get<uint32_t>(post.data(), cc::kTargetActor);
                bool ok = false;
                int okTry = 0;
                for (int attempt = 0; attempt < (places ? 4 : 12) && !ok; attempt++) {
                    in.lockValid = (attempt & 1) == 0;
                    in.attackTarget = (attempt & 2) == 0 ? after : 0u;
                    if (!places) {  // the hero's place: nav_hero's of the frame after, the frame, the frame before
                        const auto h = heroAt.find(attempt / 4 == 0 ? c.frame + 1 : c.frame - uint64_t(attempt / 4 - 1));
                        if (h == heroAt.end()) continue;
                        in.hero = h->second;
                    }
                    world.places = places;
                    world.before = pre.data(), world.after = post.data(), world.pos = inPos, world.main = inMain, world.nextPos = world.nextMain = 0, world.skipped = world.missing = 0;
                    std::vector<uint8_t> m(pre.begin(), pre.end());
                    cc::TrackTargets(m.data(), in, world);
                    ok = Same(m.data(), post.data(), cc::kMoverSize) && world.nextPos == inPos.size() && world.nextMain == inMain.size();
                    okTry = attempt % 4;
                    if (!ok && attempt == (places ? 3 : 11) && first.empty())
                        for (size_t at = 0; at < cc::kMoverSize; at++)
                            if (m[at] != post[at] || at + 1 == cc::kMoverSize) {
                                char b[96];
                                std::snprintf(b, sizeof b, " (first: frame %llu +0x%zx; positions used %zu of %zu, mains %zu of %zu)", (unsigned long long)c.frame, at, world.nextPos, inPos.size(), world.nextMain, inMain.size());
                                first = b;
                                break;
                            }
                }
                same += ok, tries[okTry] += ok;
                if (ok) {
                    mainsPlaced += int(inMain.size()), skipped += world.skipped, missing += world.missing;
                    const uint32_t n = std::min(Get<uint32_t>(post.data(), cc::kTargetCount), 32u);
                    built += int(n), withMain += after != 0;
                    validAsked += in.framerTarget == 0 && in.lockTarget != 0 && !(Get<double>(pre.data(), cc::kTargetTime) > in.lockTime);
                    // which rule named the main target: the clock +0xca8 the call left
                    const double t = Get<double>(post.data(), cc::kTargetTime), t0 = Get<double>(pre.data(), cc::kTargetTime);
                    if (in.framerTarget != 0 && t == in.now && in.now >= t0) ++fromFramer;
                    else if (in.lockTarget != 0 && t == in.lockTime && !Same(&t, &t0, 8)) ++fromLock;
                    else if (in.attack && t == in.attackTime && !Same(&t, &t0, 8)) ++fromAttack;
                    else ++keptOrNone;
                }
            }
            Check(calls > 0 && same + noInput == calls && noInput <= 4 && missing == 0 && skipped == 0,
                  session + " 0x9975b0 whole with its inputs read" + (places ? "" : " but the places (searched: no ccm_tpos)") + ": the mover's 0x1130 bytes after on " + std::to_string(same) + " of " + std::to_string(calls) + " calls (" + std::to_string(noInput) + " without an input's dump)" + first + "; " +
                      std::to_string(built) + " targets built, a main target after on " + std::to_string(withMain) + " (0x9952d0 placed " + std::to_string(mainsPlaced) + "); the framer named one on " + std::to_string(framer) + ", the lock on " +
                      std::to_string(lockNamed) + ", the attack component said yes on " + std::to_string(attackYes) + "; the clock +0xca8 moved to the framer's on " + std::to_string(fromFramer) + ", the lock's on " + std::to_string(fromLock) +
                      ", the attack's on " + std::to_string(fromAttack) + ", not on " + std::to_string(keptOrNone) + "; 0x9d9300 may have been asked on " + std::to_string(validAsked) + "; the searched pair (valid, the attack's target the main after) fits as (yes, yes) / (no, yes) / (yes, none) / (no, none) first on " +
                      std::to_string(tries[0]) + " / " + std::to_string(tries[1]) + " / " + std::to_string(tries[2]) + " / " + std::to_string(tries[3]) + "; the list not this frame's on " + std::to_string(stale) + "; sources within the distances and not built (skipped by the component's byte: not seen) " +
                      std::to_string(skipped) + ", positions missing " + std::to_string(missing));
        }
        std::string pinned;
        for (const auto& [ptr, mask] : ruleOf) pinned += " " + std::to_string(__builtin_popcount(mask)) + " of " + std::to_string(entry.ruleSpeeds.size());
        std::printf("   %s (the mover's 0x%zx bytes): %d solves: %d FrameA's (%d changed the image), %d ran the body (%d without a context dump): %d exact, %d differ; the image moved on %d; "
                    "the speed the entry's default on %d, a rule's on %d (rule pointers %zu, candidates left:%s); %d changes took the clock, the frame-dt clock checked on %d, exact on %d; "
                    "the second context's distance had to be modified on %d; the blended distance modified on %d, the boom on %d\n",
                    session.c_str(), size, calls, idle, idleChanged, ran, noCtx, exact, bad, moved, defaultCalls, ruleCalls, ruleOf.size(), pinned.c_str(), changes, clockChecks, clockExact,
                    setModified, blendedModified, boomModified);
        const std::string of = " of " + std::to_string(ran) + ")";
        if (whole) {
            std::printf("   %s the solve whole: %d snapped (the actor at the frame matrix's position on %d, where it was on %d), %d skipped without a target; the pitch offset not 0 on %d, "
                        "unknown on %d; the viewport's aspect %d .. %d ulps from 16 / 9, unknown on %d; the framing off on %d, the push moved the pivot on %d of %d; the scale below 1 after on %d, past the limit on %d (the limit in [%g, %g)) and, under a scale below 1 (another limit there: in no dump), on %d\n",
                        session.c_str(), snaps, actorFromFrame, actorKept, skipped, pitchOffsets, pitchUnknown, aspectLow, aspectHigh, aspectUnknown, framingOff, pushesMoved, pushes, shortened, pastLimit, limitLow, limitHigh, pastBelow);
            Check(ran > 1000 && bad == 0 && idleChanged == 0 && noCtx == 0, session + " vf23 0x990870 in every solve that ran: the mover's 0x1130 bytes after, from the bytes before (" + std::to_string(exact) + of);
            Check(collided == ran && argsSame == collided, session + " the collision's arguments: the source, the offset, the offset scaled, the scale, dt (" + std::to_string(argsSame) + " of " + std::to_string(collided) + ")");
            Check(positions > 1000 && positionsSame == positions, session + " the position the camera actor's node has after FrameB (" + std::to_string(positionsSame) + " of " + std::to_string(positions) + ")");
            Check(frusta >= ran - framingOff && frustaSame == frusta, session + " 0x994f50's frustum from the lens the solve set: ccm_planes' six arguments (" + std::to_string(frustaSame) + " of " + std::to_string(frusta) + ")");
            Check(planesSame == frusta, session + " 0x9945e0's six planes (" + std::to_string(planesSame) + " of " + std::to_string(frusta) + ")");
            Check(pushes >= ran - framingOff && pushesSame == pushes, session + " 0x993100's pivot out from the pivot in (" + std::to_string(pushesSame) + " of " + std::to_string(pushes) + ")");
            Check(pitchUnknown == 0 && aspectUnknown == 0 && limitLow < limitHigh,
                  session + " the searched inputs are consistent: the pitch offset gives ccm_dir's pitch, an aspect within 8 ulps of 16 / 9 the frustum's top and bottom, one scale limit fits every solve whose byte +0x1079 is not set under a scale below 1");
        } else {
            Check(ran > 1000 && bad == 0 && idleChanged == 0 && noCtx == 0, session + " 0x996a50 in every solve that ran: the mover's 0x800 bytes after, from the bytes before (" + std::to_string(exact) + of);
        }
        // The frame as one (takes with ccm_batch1). In time order a frame is: the frame points' batch 0x991370, the source list's filler (other
        // threads), the batch 0x9914d0 [vf13 [FrameA's solve, 0x9975b0 [0x9952d0], 0x997ea0, 0x996b40], FrameB's solve], the zoom rules' batch
        // 0x9912d0 [0x998350 [0x9962a0]]. FrameBatch runs from the batch's image before: its writes before vf13 must give vf13's image before,
        // FrameA / FrameB get the dt vf13 and the second solve were called with, the image then is the take's after the last solve (the steps
        // inside are the replays above; the base mover's own stretches are not ported), and its clears must give the batch's image after.
        // Read: the blender's BoomMod words (the blender's image after its update of the frame), the frame number, frame time and time scale
        // (ccm_blend's clock dump). Taken from the image after: the active-camera byte +0x1080. Searched: the node's turn (none: +0x106c is the
        // same after on every call), vf28 (1). Assumed: a camera component.
        // The seams (the image a hooked step leaves against the image the next one finds): inside ported code nothing may change; FrameA's and
        // FrameB's own stretches (FollowCameraMover's 0x9999c0 / 0x999a50 before their solve) may change the base mover (+0 .. +0x3d7) and the
        // frame matrix +0x1018 .. +0x1057 only.
        if (rec.hook_by_name("ccm_batch1") && rec.hook_by_name("ccm_blend") && rec.hook_by_name("ccm_fit")) {
            const Timeline vf13s(rec, "ccm_vf13"), solves(rec, "ccm_solve"), tracks(rec, "ccm_track"), zooms(rec, "ccm_zoom"), pitches(rec, "ccm_pitch"), fits(rec, "ccm_fit");
            std::map<uint64_t, const ts::Call*> blendOf;
            for (const auto& c : blendCalls) blendOf[c.frame] = &c;
            const auto image = [](const ts::Call* c, bool post) { return post ? c->post_dump("self") : c->pre_dump("self"); };
            const auto within = [](std::span<const uint8_t> a, std::span<const uint8_t> b, bool base) {  // every byte that differs is the base mover's or the frame matrix's
                for (size_t at = base ? 0x3d8 : 0; at < cc::kMoverSize; at++)
                    if (a[at] != b[at] && !(base && at >= 0x1018 && at < 0x1058)) return false;
                return true;
            };
            int calls = 0, skipped = 0, idle = 0, whole = 0, first = 0, last = 0, dtA = 0, dtB = 0, noBlend = 0, ran = 0, seams = 0, seamSame = 0, stretchA = 0, stretchB = 0, toFit = 0, toFitSame = 0, baseA = 0, baseB = 0;
            std::string firstBad;
            for (const auto& b : rec.calls("ccm_batch1")) {
                if (!b.pre || !b.post) continue;
                const auto pre = b.pre_dump("self"), post = b.post_dump("self");
                ++calls;
                const auto blend = blendOf.find(b.frame);
                if (blend == blendOf.end()) {
                    ++noBlend;
                    continue;
                }
                const auto clock = blend->second->pre_dump("clock"), blender = blend->second->post_dump("self");
                const auto inVf13 = vf13s.Inside(b), inSolve = solves.Inside(b), inTrack = tracks.Inside(b), inZoom = zooms.Inside(b), inPitch = pitches.Inside(b);
                std::vector<uint8_t> m(pre.begin(), pre.end());
                cc::FrameIn in;
                in.active = post[cc::kSourcesOn] != 0, in.node = true, in.turn = {0.0f, 0.0f, 0.0f, 1.0f}, in.camera = true, in.scale = 1.0f;
                in.boomOffset = Get<float>(blender.data(), 0x1c8 + 0x28), in.sideOffset = Get<float>(blender.data(), 0x1c8 + 0x44);
                in.boomExtra = Get<float>(blender.data(), 0x4e8 + 0x28), in.sideHold = Get<float>(blender.data(), 0x4e8 + 0x44);
                in.timeScale = Get<double>(clock.data(), 0), in.frameTime = Get<double>(clock.data(), 0x48), in.frame = Get<uint32_t>(clock.data(), 0x54);
                struct World final : cc::FrameWorld {
                    std::vector<uint8_t>* m = nullptr;
                    const ts::Call* vf13 = nullptr;
                    const ts::Call* solve = nullptr;
                    bool firstSame = false, a = false, b = false, dtA = false, dtB = false;
                    void FrameA(float dt) override {
                        a = true;
                        if (!vf13) return;
                        const auto before = vf13->pre_dump("self"), after = vf13->post_dump("self");
                        firstSame = Same(m->data(), before.data(), cc::kMoverSize);
                        dtA = Same(&dt, vf13->pre_regs().xmm[1], 4);
                        m->assign(after.begin(), after.end());
                    }
                    void FrameB(float dt) override {
                        b = true;
                        if (!solve) return;
                        dtB = Same(&dt, solve->pre_regs().xmm[2], 4);
                        const auto after = solve->post_dump("self");
                        m->assign(after.begin(), after.end());
                    }
                } world;
                world.m = &m, world.vf13 = inVf13.size() == 1 ? inVf13[0] : nullptr, world.solve = inSolve.size() == 2 ? inSolve[1] : nullptr;
                const bool runs = (pre[0x25] & 2) == 0 && (pre[0x25] & 1) != 0;
                cc::FrameBatch(m.data(), in, world);
                skipped += !runs;
                const bool same = Same(m.data(), post.data(), cc::kMoverSize);
                if (!world.a) {  // the mover is not the active camera's (or its frame is done): no FrameA
                    idle += same && inVf13.empty();
                    if (!(same && inVf13.empty()) && firstBad.empty()) firstBad = " (first: an idle call, frame " + std::to_string(b.frame) + ")";
                    continue;
                }
                ++ran;
                first += world.firstSame, dtA += world.dtA, dtB += world.dtB, last += same, whole += same && world.firstSame && world.dtA && world.dtB && world.b;
                if (!(same && world.firstSame && world.dtA && world.dtB) && firstBad.empty()) firstBad = " (first: frame " + std::to_string(b.frame) + ")";
                // The seams inside the batch.
                if (inVf13.size() == 1 && inSolve.size() == 2 && inTrack.size() == 1 && inZoom.size() == 1 && inPitch.size() == 1) {
                    const ts::Call* chain[] = {inSolve[0], inTrack[0], inZoom[0], inPitch[0]};
                    for (int s = 0; s < 3; s++) ++seams, seamSame += Same(image(chain[s], true).data(), image(chain[s + 1], false).data(), cc::kMoverSize);
                    ++seams, seamSame += Same(image(inPitch[0], true).data(), image(inVf13[0], true).data(), cc::kMoverSize);
                    ++stretchA, baseA += within(image(inVf13[0], false), image(inSolve[0], false), true);
                    ++stretchB, baseB += within(image(inVf13[0], true), image(inSolve[1], false), true);
                }
                // The zoom rules' batch after: the next 0x998350 of the frame finds the image the batch left.
                const size_t f = fits.FirstFrom(b.post->qpc);
                if (f < fits.calls.size() && fits.calls[f].frame == b.frame) ++toFit, toFitSame += Same(post.data(), fits.calls[f].pre_dump("self").data(), cc::kMoverSize);
            }
            Check(calls > 0 && ran > 0 && whole == ran && idle + ran + noBlend + skipped == calls && seams > 0 && seamSame == seams && baseA == stretchA && baseB == stretchB && toFitSame == toFit,
                  session + " the frame as one, 0x9914d0 by FrameBatch from the image before: its words before vf13 give vf13's image on " + std::to_string(first) + " of " + std::to_string(ran) + ", FrameA's dt is vf13's on " +
                      std::to_string(dtA) + " and FrameB's the second solve's on " + std::to_string(dtB) + ", its clears after the last solve give the image after on " + std::to_string(last) + " (all four on " +
                      std::to_string(whole) + "); " + std::to_string(idle) + " calls off the active camera leave the image as the port does, " + std::to_string(noBlend) + " without a blender update that frame; the seams inside ported code (the first solve -> 0x9975b0 -> 0x997ea0 -> 0x996b40 -> vf13's end) the same on " +
                      std::to_string(seamSame) + " of " + std::to_string(seams) + "; FrameA's own stretch changes only the base mover and the frame matrix on " + std::to_string(baseA) + " of " + std::to_string(stretchA) +
                      ", FrameB's on " + std::to_string(baseB) + " of " + std::to_string(stretchB) + "; the zoom rules' batch finds the image the batch left on " + std::to_string(toFitSame) + " of " + std::to_string(toFit) + firstBad);
        }
        Check(picks == ran, session + " 0x996910's words before every solve that ran: the name and whether an entry is held (" + std::to_string(picks) + of.substr(0, of.size() - 1) + "; the context named an entry on " +
                                std::to_string(pickNamed) + ")");
        Check(clockChecks > 10 && clockExact == clockChecks, session + " the game clock advanced by the recording's frame dt meets every change's time (" + std::to_string(clockExact) + " of " + std::to_string(clockChecks) + ")");
    }
    std::printf("combat_camera_replay: %s\n", fails ? "FAIL" : "PASS");
    return fails ? 1 : 0;
}
