// Replay of Camera2::CombatCameraMover (port/camera/combat_camera.cpp) on the takes with the ccm_* hooks (dev/hitfx-3 .. 7: ccm_solve has the mover's first
// 0x800 bytes before and after every solve, ccm_ctx the context blender's +0x228 .. +0x548 once a frame). Ported so far and replayed here: the distance
// step 0x996a50 inside the solve. A solve runs its body when it snaps (r9b) or collides (the fifth argument, on the stack and not dumped: FrameB's call,
// the one whose dt is not FrameA's 0.001); the other solves must leave the image as it was.
// Read from the take: the image before, dt (xmm2), the blender's blended BaseCameraDistance (+0x270) and its second context's BoomMod.IsModified (+0x4e8
// +0x48), which of the entry's default speed or a rule's the mover points at (+0x540 / +0x548). From the install: the speeds. Searched: which rule's
// speed a rule pointer is (kept per pointer), and the second context's BaseCameraDistance (+0x590, beyond the dump: not modified, or modified with the
// goal the image shows). The game clock 0xc10e6e0 is not dumped: it is taken from the first change the take shows (+0x570 after) and then advanced by
// the recording's frame dt; every later change's +0x570 checks it. The zoom entry pick 0x996910 (it runs in vf13, before the solve) is checked through
// the words it left in the image before the solve; no take's context names an entry, so only the unnamed case is seen.
//   combat_camera_replay <recordings dir> <MSM2 install> [session ...]
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "combat_camera.h"
#include "recording.h"

namespace {
namespace cc = msm2::combatcam;
int fails = 0;
void Check(bool ok, const std::string& what) {
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
    fails += !ok;
}
constexpr size_t kDump = 0x800;
}  // namespace

int main(int argc, char** argv) {
    if (argc < 3) {
        std::fprintf(stderr, "usage: combat_camera_replay <recordings dir> <MSM2 install> [session ...]\n");
        return 2;
    }
    const msm2::assets::Archives archives(argv[2]);
    const cc::Config config = msm2host::LoadCombatCameraConfig(archives);
    Check(config.zoom.size() == 1 && config.zoom[0].ruleSpeeds.size() == 3 && config.zoom[0].defaultSpeed.cooldown == 0.5f && config.zoom[0].ruleSpeeds[2].cooldown == 0.6f,
          "the install's CombatCameraConfig: one ZoomToFitEnemies entry, three rules with a speed of their own, the third's cooldown the class default");
    if (fails) return 1;
    const cc::ZoomEntry& entry = config.zoom[0];
    std::vector<std::string> sessions;
    for (int i = 3; i < argc; i++) sessions.push_back(argv[i]);
    if (sessions.empty()) sessions = {"dev/hitfx-3", "dev/hitfx-4", "dev/hitfx-5", "dev/hitfx-6", "dev/hitfx-7"};
    for (const std::string& session : sessions) {
        const ts::Recording rec = ts::Recording::load(std::string(argv[1]) + "/" + session, {"ccm_solve", "ccm_ctx"});
        std::map<uint64_t, std::span<const uint8_t>> ctxOf;
        for (const auto& c : rec.calls("ccm_ctx")) ctxOf[c.frame] = c.post_dump("ctx");
        int solves = 0, idle = 0, idleChanged = 0, ran = 0, exact = 0, bad = 0, noCtx = 0, changes = 0, clockChecks = 0, clockExact = 0, setModified = 0, ruleCalls = 0, defaultCalls = 0,
            boomModified = 0, blendedModified = 0, moved = 0, picks = 0, pickNamed = 0;
        std::map<uint64_t, uint32_t> ruleOf;  // a rule pointer -> the rule speeds that reproduce every call so far (a bit each)
        bool haveClock = false;
        double now = 0;
        uint64_t clockFrame = 0;
        for (const auto& c : rec.calls("ccm_solve")) {
            ++solves;
            const auto pre = c.pre_dump("self"), post = c.post_dump("self");
            const ts::Regs& r = c.pre_regs();
            const float dt = r.xmm_f(2);
            if (!(r.r9 & 0xff) && r.xmm_u(2) == 0x3a83126fu) {  // FrameA's: no snap, no collision
                ++idle;
                idleChanged += std::memcmp(pre.data(), post.data(), kDump) != 0;
                continue;
            }
            ++ran;
            const auto ctx = ctxOf.find(c.frame);
            if (ctx == ctxOf.end()) {
                ++noCtx;
                continue;
            }
            {  // 0x996910 ran in vf13 before this solve: the words it left against the blended context's ZoomToFitEnemiesByName (blender +0x98 +0x2b8 / +0x2f4)
                uint8_t image[kDump];
                std::memcpy(image, pre.data(), kDump);
                const bool named = ctx->second[0x98 + 0x2b8 - 0x228] != 0;
                const int index = cc::PickZoomEntry(image, named, ts::at<uint32_t>(ctx->second, 0x98 + 0x2f4 - 0x228), config);
                picks += ts::at<uint32_t>(image, cc::kZoomName) == ts::at<uint32_t>(pre, cc::kZoomName) && (index >= 0) == (ts::at<uint64_t>(pre, cc::kZoomEntry) != 0);
                pickNamed += named;
            }
            if (haveClock)
                for (; clockFrame < c.frame; ++clockFrame) now += rec.frame(clockFrame + 1).dt_f64();
            const uint64_t entryPtr = ts::at<uint64_t>(pre, cc::kZoomEntry), speedPtr = ts::at<uint64_t>(pre, cc::kZoomSpeed);
            const bool isDefault = speedPtr == 0 || speedPtr == entryPtr + 0x58;
            (isDefault ? defaultCalls : ruleCalls)++;
            cc::DistanceIn in;
            in.boomModified = ctx->second[0x2c0 + 0x48] != 0;
            in.distanceModified = ctx->second[0x48 + 0x2c] != 0, in.distance = ts::at<float>(ctx->second, 0x48 + 0x28);
            boomModified += in.boomModified, blendedModified += in.distanceModified;
            const double timeAfter = ts::at<double>(post, cc::kDistanceTime);
            const bool changed = std::memcmp(pre.data() + cc::kDistanceTime, post.data() + cc::kDistanceTime, 8) != 0;
            in.now = haveClock ? now : timeAfter;
            uint32_t rules = isDefault ? 1u : ruleOf.count(speedPtr) ? ruleOf[speedPtr] : (1u << entry.ruleSpeeds.size()) - 1;
            uint32_t okRules = 0;
            bool okSet = false;
            for (size_t q = 0; q < (isDefault ? 1 : entry.ruleSpeeds.size()); q++) {
                if (!(rules >> q & 1)) continue;
                in.speed = isDefault ? (entryPtr ? &entry.defaultSpeed : nullptr) : &entry.ruleSpeeds[q];
                for (int set = 0; set < 2; set++) {
                    in.setDistanceModified = set != 0, in.setDistance = ts::at<float>(post, cc::kDistanceGoal);
                    uint8_t image[kDump];
                    std::memcpy(image, pre.data(), kDump);
                    cc::DistanceStep(image, dt, in);
                    if (std::memcmp(image, post.data(), kDump) != 0) continue;
                    okRules |= 1u << q;
                    if (set) okSet = true;
                    break;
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
            moved += std::memcmp(pre.data(), post.data(), kDump) != 0;
            if (changed) {
                ++changes;
                if (haveClock) ++clockChecks, clockExact += std::memcmp(&now, &timeAfter, 8) == 0;
                haveClock = true, now = timeAfter, clockFrame = c.frame;
            }
        }
        std::string pinned;
        for (const auto& [ptr, mask] : ruleOf) pinned += " " + std::to_string(__builtin_popcount(mask)) + " of " + std::to_string(entry.ruleSpeeds.size());
        std::printf("   %s: %d solves: %d FrameA's (%d changed the image), %d ran the body (%d without a context dump): the distance step %d exact, %d differ; the image moved on %d; "
                    "the speed the entry's default on %d, a rule's on %d (rule pointers %zu, candidates left:%s); %d changes took the clock, the frame-dt clock checked on %d, exact on %d; "
                    "the second context's distance had to be modified on %d; the blended distance modified on %d, the boom on %d\n",
                    session.c_str(), solves, idle, idleChanged, ran, noCtx, exact, bad, moved, defaultCalls, ruleCalls, ruleOf.size(), pinned.c_str(), changes, clockChecks, clockExact, setModified,
                    blendedModified, boomModified);
        Check(ran > 1000 && bad == 0 && idleChanged == 0 && noCtx == 0, session + " 0x996a50 in every solve that ran: the mover's 0x800 bytes after, from the bytes before (" + std::to_string(exact) + " of " + std::to_string(ran) + ")");
        Check(picks == ran, session + " 0x996910's words before every solve that ran: the name and whether an entry is held (" + std::to_string(picks) + " of " + std::to_string(ran) + "; the context named an entry on " +
                                std::to_string(pickNamed) + ")");
        Check(clockChecks > 50 && clockExact == clockChecks, session + " the game clock advanced by the recording's frame dt meets every change's time (" + std::to_string(clockExact) + " of " + std::to_string(clockChecks) + ")");
    }
    std::printf("combat_camera_replay: %s\n", fails ? "FAIL" : "PASS");
    return fails ? 1 : 0;
}
