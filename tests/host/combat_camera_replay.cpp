// Replay of Camera2::CombatCameraMover (port/camera/combat_camera.cpp) on the takes with the ccm_* hooks. Two kinds of take:
// - dev/hitfx-3 .. 7: ccm_solve has the mover's first 0x800 bytes before and after every solve, ccm_ctx the context blender's +0x228 .. +0x548. Only the
//   distance step 0x996a50 inside the solve can run (the solve reads the mover above +0x800): the 0x800 bytes after, from the bytes before.
// - dev/camera-1 .. 6 (re/specs/enemyreact/combat_camera.spec): the mover's whole 0x1130 bytes, and the solve's callees. The solve vf23 0x990870 runs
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
// take); the viewport's +0x41c (the aspect: the float within 8 ulps of 16 / 9 that gives the top and bottom ccm_planes got; it moves by an ulp
// from frame to frame). Assumed: the target has an actor without the flag that skips the solve.
// Not checked: the offset the framing push leaves in the camera actor's component 0xc1fe940 (+0x48, in no dump).
// The game clock 0xc10e6e0 is not dumped: it is taken from the first change the take shows (+0x570 after) and then advanced by the recording's frame
// dt; every later change's +0x570 checks it. The zoom entry pick 0x996910 (it runs in vf13, before the solve) is checked through the words it left in
// the image before the solve; no take's context names an entry, so only the unnamed case is seen.
// vf13's steps (dev/camera-4 .. 6: ccm_track, ccm_zoom, ccm_pitch with the mover whole): 0x9975b0 runs whole with searched inputs (below, at its
// loop); 0x997ea0 and 0x996b40 are checked for their write sets only (their inputs are in no dump).
//   combat_camera_replay <recordings dir> <MSM2 install> [session ...]
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <map>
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
    Check(config.frustum[0] == 0.8f && config.frustum[1] == 0.8f && config.frustum[2] == 0.8f && config.frustum[3] == 0.92f, "the install's FrustumSize: 0.8, 0.8, 0.8, 0.92");
    if (fails) return 1;
    const cc::ZoomEntry& entry = config.zoom[0];
    const float kAspect = 16.0f / 9.0f;
    std::vector<std::string> sessions;
    for (int i = 3; i < argc; i++) sessions.push_back(argv[i]);
    if (sessions.empty()) sessions = {"dev/hitfx-3", "dev/hitfx-4", "dev/hitfx-5", "dev/hitfx-6", "dev/hitfx-7", "dev/camera-1", "dev/camera-2", "dev/camera-3", "dev/camera-4", "dev/camera-5", "dev/camera-6"};
    for (const std::string& session : sessions) {
        const ts::Recording rec = ts::Recording::load(std::string(argv[1]) + "/" + session, {"ccm_solve", "ccm_ctx", "ccm_frame", "ccm_planes", "ccm_collide", "ccm_dir", "nav_cam2", "hfx_turn", "ccm_pitch", "ccm_track", "nav_hero", "ccm_zoom"});
        // vf13's last step 0x996b40 (CollisionSourceStep): what it reads of the hero (matrix, components, position) is in no dump, so only its write
        // set is checked: the mover after the call is the mover before but for the collision source +0xfd4 .. +0xfdf.
        if (rec.hook_by_name("ccm_pitch")) {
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
        if (rec.hook_by_name("ccm_track") && rec.hook_by_name("nav_hero")) {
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
        if (rec.hook_by_name("ccm_zoom")) {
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
            pitchOffsets = 0, pitchUnknown = 0, aspectUnknown = 0, aspectLow = 0, aspectHigh = 0, actorFromFrame = 0, actorKept = 0, shortened = 0, pastLimit = 0, framingOff = 0;
        float limitLow = -std::numeric_limits<float>::infinity(), limitHigh = std::numeric_limits<float>::infinity();  // the scale limit is in [low, high)
        std::map<uint64_t, uint32_t> ruleOf;  // a rule pointer -> the rule speeds that reproduce every call so far (a bit each)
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

            // The solve's other results, and its callees on their own.
            if (collideCall) ++collided, argsSame += okRules && okArgs;
            if (okRules) {
                actorFromFrame += okFrame, actorKept += snap && !okFrame;
                const float scale = ts::at<float>(post, cc::kCollisionScale);
                if (post[cc::kPastLimit]) ++pastLimit, limitHigh = std::min(limitHigh, scale);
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
                        "unknown on %d; the viewport's aspect %d .. %d ulps from 16 / 9, unknown on %d; the framing off on %d, the push moved the pivot on %d of %d; the scale below 1 after on %d, past the limit on %d (the limit in [%g, %g))\n",
                        session.c_str(), snaps, actorFromFrame, actorKept, skipped, pitchOffsets, pitchUnknown, aspectLow, aspectHigh, aspectUnknown, framingOff, pushesMoved, pushes, shortened, pastLimit, limitLow, limitHigh);
            Check(ran > 1000 && bad == 0 && idleChanged == 0 && noCtx == 0, session + " vf23 0x990870 in every solve that ran: the mover's 0x1130 bytes after, from the bytes before (" + std::to_string(exact) + of);
            Check(collided == ran && argsSame == collided, session + " the collision's arguments: the source, the offset, the offset scaled, the scale, dt (" + std::to_string(argsSame) + " of " + std::to_string(collided) + ")");
            Check(positions > 1000 && positionsSame == positions, session + " the position the camera actor's node has after FrameB (" + std::to_string(positionsSame) + " of " + std::to_string(positions) + ")");
            Check(frusta >= ran - framingOff && frustaSame == frusta, session + " 0x994f50's frustum from the lens the solve set: ccm_planes' six arguments (" + std::to_string(frustaSame) + " of " + std::to_string(frusta) + ")");
            Check(planesSame == frusta, session + " 0x9945e0's six planes (" + std::to_string(planesSame) + " of " + std::to_string(frusta) + ")");
            Check(pushes >= ran - framingOff && pushesSame == pushes, session + " 0x993100's pivot out from the pivot in (" + std::to_string(pushesSame) + " of " + std::to_string(pushes) + ")");
            Check(pitchUnknown == 0 && aspectUnknown == 0 && limitLow < limitHigh,
                  session + " the searched inputs are consistent: the pitch offset gives ccm_dir's pitch, an aspect within 8 ulps of 16 / 9 the frustum's top and bottom, one scale limit fits every solve");
        } else {
            Check(ran > 1000 && bad == 0 && idleChanged == 0 && noCtx == 0, session + " 0x996a50 in every solve that ran: the mover's 0x800 bytes after, from the bytes before (" + std::to_string(exact) + of);
        }
        Check(picks == ran, session + " 0x996910's words before every solve that ran: the name and whether an entry is held (" + std::to_string(picks) + of.substr(0, of.size() - 1) + "; the context named an entry on " +
                                std::to_string(pickNamed) + ")");
        Check(clockChecks > 10 && clockExact == clockChecks, session + " the game clock advanced by the recording's frame dt meets every change's time (" + std::to_string(clockExact) + " of " + std::to_string(clockChecks) + ")");
    }
    std::printf("combat_camera_replay: %s\n", fails ? "FAIL" : "PASS");
    return fails ? 1 : 0;
}
