// Replay of Camera2::CombatCameraHitEffects (port/melee/hit_effects.cpp) on the take dev/hitfx-1 (re/specs/enemyreact/hit_effects.spec): every recorded call of
// the move start 0x9d36c0, the sample 0x9d43b0, the update 0x9d4930 and the camera's turn 0x9d3e00 is run from the component image before the call and
// compared with the image (and the turned matrix) after it, byte for byte. The config is the install's (LoadHitEffectsConfig), checked against the component's
// own config the take dumps. What the take does not dump is named where it is supplied: docs/re/hit-effects.md section 10.
//   hit_effects_replay <recordings dir> <MSM2 install> [session]
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "hit_effects.h"
#include "msm2/anim_impact.h"
#include "recording.h"

using namespace msm2host;
namespace hf = msm2::hitfx;

namespace {

int fails = 0;
void Check(bool ok, const std::string& what) {
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
    fails += !ok;
}
template <class T> T rd(const uint8_t* p, size_t o) {
    T v;
    std::memcpy(&v, p + o, sizeof v);
    return v;
}
using Image = std::array<uint8_t, hf::kSize>;
Image ImageOf(std::span<const uint8_t> d) {
    Image c;
    std::memcpy(c.data(), d.data(), hf::kSize);
    return c;
}
// The StateValue clock is not in the take: the times a call writes (+4 of the two StateValues) are copied from the image after it, and so is nothing else.
struct TakeClock final : hf::Env {
    float now = 0;
    float Clock(uint8_t) override { return now; }
};
bool Same(const Image& a, const Image& b, size_t* at = nullptr) {
    for (size_t i = 0x68; i < hf::kSize; i++)  // the component's own words (the base Component's fields before +0x68 are not the port's)
        if (a[i] != b[i]) {
            if (at) *at = i;
            return false;
        }
    return true;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 3) {
        std::fprintf(stderr, "usage: hit_effects_replay <recordings dir> <MSM2 install> [session]\n");
        return 2;
    }
    const std::string session = argc > 3 ? argv[3] : "dev/hitfx-1";
    const msm2::assets::Archives archives(argv[2]);
    const hf::Config combat = LoadHitEffectsConfig(archives);
    const hf::Config follow = LoadHitEffectsConfig(archives, "configs/camera/camera_follow_camera_hit_effects.config");
    const ts::Recording rec = ts::Recording::load(std::string(argv[1]) + "/" + session, {"hfx_move", "hfx_arm", "hfx_update", "hfx_track", "hfx_turn", "nav_hero", "sam_solve"});

    // ---- the config each component holds (hfx_move's dump of [component +0x48]) against the install's with the class defaults
    std::map<uint64_t, const hf::Config*> configOf;   // component address -> its config
    std::map<uint64_t, uint64_t> fovBase, jointBase;  // component -> the entry arrays' addresses
    int configs = 0, configBad = 0;
    for (const auto& c : rec.calls("hfx_move")) {
        const auto cfg = c.pre_dump("cfg");
        const uint64_t comp = c.pre_regs().rcx;
        const uint32_t nFov = ts::at<uint32_t>(cfg, 0x38), nJoint = ts::at<uint32_t>(cfg, 0x48);
        const hf::Config& want = nFov ? combat : follow;
        configOf[comp] = &want;
        fovBase[comp] = ts::at<uint64_t>(cfg, 0x30), jointBase[comp] = ts::at<uint64_t>(cfg, 0x40);
        const float got[] = {ts::at<float>(cfg, 0x58), ts::at<float>(cfg, 0x5c), ts::at<float>(cfg, 0x60), ts::at<float>(cfg, 0x64), ts::at<float>(cfg, 0x68), ts::at<float>(cfg, 0x6c),
                             ts::at<float>(cfg, 0x70), ts::at<float>(cfg, 0x74), ts::at<float>(cfg, 0x78), ts::at<float>(cfg, 0x88), ts::at<float>(cfg, 0x8c), ts::at<float>(cfg, 0x90)};
        const float exp[] = {want.relStart, want.blendIn, want.relEnd, want.blendOut, want.maxDegreesPerFrame, want.yawSpeedToRoll,
                             want.resetGain, want.resetRollGain, want.minDistance, want.phaseStart, want.phaseFull, want.phasePercent};
        ++configs;
        const bool ok = std::memcmp(got, exp, sizeof got) == 0 && nFov == want.fov.size() && nJoint == want.joint.size();
        if (!ok && configBad++ < 3) {
            std::printf("   config of %llx: fov %u joint %u:", (unsigned long long)comp, nFov, nJoint);
            for (float v : got) std::printf(" %g", v);
            std::printf("\n");
        }
    }
    std::printf("   %d config dumps, %zu components\n", configs, configOf.size());
    Check(configs > 0 && configBad == 0, "the components' configs are the install's assets with the class defaults (12 numbers and the entry counts, bit for bit)");

    // ---- 0x9d36c0
    {
        int n = 0, bad = 0, phased = 0, withEntry = 0, byClip = 0;
        std::map<float, int> impactTimes;
        for (const auto& c : rec.calls("hfx_arm")) {
            const auto& g = c.pre_regs();
            const auto stk = c.pre_dump("stk");
            const Image before = ImageOf(c.pre_dump("comp")), after = ImageOf(c.post_dump("comp"));
            if ((c.post_regs().rax & 0xff) == 0) continue;  // no camera, actor or clip record: nothing written
            const hf::Config& cfg = *configOf.at(g.rcx);
            hf::StartIn in;
            in.fovLevel = int32_t(g.r8), in.jointLevel = int32_t(g.r9), in.rollLevel = ts::at<int32_t>(stk, 0);
            const uint64_t fe = ts::at<uint64_t>(stk, 8), je = ts::at<uint64_t>(stk, 0x10);
            if (fe) in.fovEntry = &cfg.fov.at(size_t((fe - fovBase.at(g.rcx)) / 0x40));
            if (je) in.jointEntry = &cfg.joint.at(size_t((je - jointBase.at(g.rcx)) / 0x40));
            in.fromMove = ts::at<uint8_t>(stk, 0x18) != 0;
            // Not in the take, taken from the image after the call: the two handles, the clip record's id, the event's time; and the clip's impact level,
            // tried over the enum (it only matters when the move names no level).
            in.cameraNode = rd<uint32_t>(after.data(), hf::kNode), in.animController = rd<uint32_t>(after.data(), hf::kAnimController);
            in.clipId = rd<uint32_t>(after.data(), hf::kClip);
            in.eventTime = rd<float>(after.data(), hf::kImpactTime);
            in.impactEvent = true, in.impactPayload = true;
            static constexpr const char* kLevels[] = {"kImpact_None", "kImpact_Light", "kImpact_Medium", "kImpact_Heavy", "kImpact_Extreme"};
            for (int i = 0; i < 5; i++) in.levelName[i] = msm2::wam::Crc32Name(kLevels[i]);
            in.mover = rd<float>(after.data(), hf::kPhase) != 1.0f;
            TakeClock clock;
            bool ok = false;
            int usedLevel = -9;
            for (int level = -1; level <= 4 && !ok; ++level) {
                in.impactPayload = level >= 0, in.impactLevel = std::max(level, 0);
                Image img = before;
                // the StateValues' times are the call's clock
                clock.now = rd<float>(after.data(), hf::kFovState + 4);
                hf::Start(img.data(), cfg, in, clock);

                std::memcpy(img.data() + hf::kJointState + 4, after.data() + hf::kJointState + 4, 4);
                ok = Same(img, after);
                usedLevel = level;
            }
            ++n;
            phased += in.mover;
            withEntry += rd<uint32_t>(after.data(), hf::kFovTo) != 0;
            byClip += ok && usedLevel >= 0 && in.fovLevel == -1 && !in.fovEntry;
            impactTimes[in.eventTime]++;
            if (!ok && bad++ < 5) {
                Image img = before;
                in.impactPayload = false;
                hf::Start(img.data(), cfg, in, clock);
                size_t at = 0;
                Same(img, after, &at);
                std::printf("   start at frame %llu differs at +0x%zx (fovLevel %d joint %d roll %d entry %d/%d fromMove %d time %g phase %g)\n", (unsigned long long)c.frame, at, in.fovLevel,
                            in.jointLevel, in.rollLevel, fe != 0, je != 0, in.fromMove, in.eventTime, rd<float>(after.data(), hf::kPhase));
            }
        }
        std::printf("   0x9d36c0: %d starts that wrote, %d with a lens change, %d phased out (+0xfc not 1)\n", n, withEntry, phased);
        std::printf("   %d starts took the lens entry from the clip's impact level; impact times chosen:", byClip);
        for (const auto& [t, k] : impactTimes) std::printf(" %.4f x%d", t, k);
        std::printf("\n");
        Check(n > 0 && bad == 0, "0x9d36c0: every start's component image (" + std::to_string(n) + ", " + std::to_string(bad) + " differ)");
        Check(phased == 0, "no start is phased out: the hero camera has no CombatCameraMover");
    }
    // ---- the impact time 0x9d36c0 takes (+0xdc): the instance time of the first MeleeCameraTrackJointEvent, else of the first SyncedAnimImpactEvent, that
    // 0x3256dd0 finds in the hero's clip (0x28d7820 over the whole instance, one output), else 0. Here against the install's clip events: the class is the
    // hero's in the synced manager's first record (sam_solve +0x4c +0x3c, the frame after the start), its clips the clip keys in the class's nodes (a group's
    // variants all count: the take has no pick), the event times the baked graph data's (a fraction of the duration in 16 bits: compared to 0.1 ms). Two
    // classes play scaled (the take's time is the instance's, not the clip's) and one finds no event in the take: counted apart, docs/re/hit-effects.md 10.
    {
        namespace ag = msm2::animgraph;
        const auto graph = ag::Data::Load(std::string(argv[1]) + "/../anim/graph/peter.tsag");
        std::map<uint64_t, uint32_t> classAt;
        for (const auto& c : rec.calls("sam_solve")) classAt[c.frame] = ts::at<uint32_t>(c.post_dump("mgr"), 0x4c + 0x3c);
        const auto clipsOf = [&](uint32_t cls) {
            std::vector<const ag::ClipDef*> out;
            const auto def = graph->classes.find(cls);
            if (def == graph->classes.end()) return out;
            const auto add = [&](const ag::ClipDef& d) {
                if (d.kind == ag::ClipDef::Clip && std::find(out.begin(), out.end(), &d) == out.end()) out.push_back(&d);
            };
            for (size_t o = 0; o + 4 <= def->second.blob.size(); o += 4) {
                const auto clip = graph->clips.find(rd<uint32_t>(def->second.blob.data(), o));
                if (clip == graph->clips.end()) continue;
                add(clip->second);
                for (const ag::GroupEntry& g : clip->second.group)
                    for (uint32_t v : g.variants)
                        if (graph->clips.count(v)) add(graph->clips.at(v));
            }
            return out;
        };
        constexpr uint32_t kParkourAttack = 0x51f36990, kAirToGroundAttack = 0xd37b0c4e, kEnderRailing1 = 0x073a0a25;
        int n = 0, same = 0, scaled = 0, noEvent = 0, bad = 0, unknown = 0, withTrack = 0, twoImpacts = 0;
        std::map<uint32_t, int> seen;
        for (const auto& c : rec.calls("hfx_arm")) {
            const Image after = ImageOf(c.post_dump("comp"));
            if (after[hf::kFovState] == 0 && after[hf::kJointState] == 0) continue;
            const auto at = classAt.find(c.frame + 1);
            const std::vector<const ag::ClipDef*> clips = at == classAt.end() ? std::vector<const ag::ClipDef*>{} : clipsOf(at->second);
            if (clips.empty()) {
                ++unknown;
                continue;
            }
            const float take = rd<float>(after.data(), hf::kImpactTime);
            bool ok = false, track = false, two = false;
            float shown = 0;
            for (const ag::ClipDef* d : clips) {
                std::vector<float> hit;
                for (const auto& e : d->events) {
                    track = track || e.type == 0x9ea2ec8c;  // MeleeCameraTrackJointEvent
                    if (e.type == msm2::animimpact::kImpactEvent) hit.push_back(float(e.time) / 65535.0f * d->duration);
                }
                two = two || (hit.size() > 1 && hit.back() - hit.front() > 1.0e-4f);
                shown = hit.empty() ? 0.0f : hit.front();
                ok = ok || std::fabs(shown - take) <= 1.0e-4f;
            }
            ++n, ++seen[at->second], withTrack += track, twoImpacts += two;
            if (at->second == kParkourAttack || at->second == kAirToGroundAttack) ++scaled;
            else if (at->second == kEnderRailing1 && take == 0.0f) ++noEvent;
            else if (ok) ++same;
            else if (bad++ < 8)
                std::printf("   start at frame %llu, class %08x: the take's impact time %.4f, the clip's first impact event %.4f (the last of %zu clips)\n", (unsigned long long)c.frame, at->second, take, shown,
                            clips.size());
        }
        std::printf("   the impact time: %d starts of %zu classes: %d the clip's first impact event, %d of a scaled clip (Parkour_Attack, Air_To_Ground_Attack), %d of Combo_Ender_Railing_v1 with 0 "
                    "(no event found); %d of a class with a track event, %d with two impacts at different times; %d starts without a class\n", n, seen.size(), same, scaled, noEvent, withTrack,
                    twoImpacts, unknown);
        Check(n > 50 && bad == 0, "0x9d36c0's impact time is the clip's first impact event where the take can show it (" + std::to_string(same) + " of " + std::to_string(n) + " starts, " +
                                      std::to_string(bad) + " differ)");
    }

    // ---- 0x9d43b0: the sample. Not in the take, taken from the image after the call: the joint as read (+0x94) and the hold flag (+0xbc). The AnimController's two
    // transforms are not dumped: most samples are the joint times 0.999878, which two identity rotations stored as 16-bit quaternions give (kControllerIdentity);
    // the others are counted by how far they are from that. Whether the clip record exists is tried both ways.
    {
        int n = 0, bad = 0, sampled = 0, noClip = 0, turned = 0, near = 0, rotated = 0;
        float worst = 0;
        for (const auto& c : rec.calls("hfx_track")) {
            const Image before = ImageOf(c.pre_dump("comp")), after = ImageOf(c.post_dump("comp"));
            hf::TrackIn in;
            in.qa = in.qb = hf::kControllerIdentity;
            in.joint = {rd<float>(after.data(), hf::kJoint), rd<float>(after.data(), hf::kJoint + 4), rd<float>(after.data(), hf::kJoint + 8)};
            in.animFlags = after[hf::kTrackHold] ? 0x1000u : 0u;
            bool ok = false;
            for (int clip = 1; clip >= 0 && !ok; --clip) {
                in.clip = clip != 0;
                if (!in.clip) in.animFlags = before[hf::kTrackHold] ? 0x1000u : 0u;
                Image img = before;
                hf::Track(img.data(), in);
                ok = Same(img, after);
                if (ok && before[hf::kJointState] != 0) (clip ? sampled : noClip)++;
            }
            ++n;
            if (std::memcmp(after.data() + hf::kSample, after.data() + hf::kJoint, 12) != 0 && before[hf::kJointState] != 0) ++turned;
            if (ok) continue;
            in.clip = true, in.animFlags = after[hf::kTrackHold] ? 0x1000u : 0u;
            // The rest: the same bytes outside the sample, the last sample and the step, and those floats within a quantum's turn of the port's.
            Image img = before;
            hf::Track(img.data(), in);
            const Image port = img;
            float d = 0;
            for (size_t o = hf::kSampleLast; o < hf::kStepSet; o += 4) {
                d = std::max(d, std::fabs(rd<float>(img.data(), o) - rd<float>(after.data(), o)));
                std::memcpy(img.data() + o, after.data() + o, 4);
            }
            if (d >= 1.0e-4f) img[hf::kStepSet] = after[hf::kStepSet];  // a rotated step passes 0.01 in another frame
            size_t at = 0;
            if (Same(img, after, &at)) {
                if (d < 1.0e-4f) ++near, worst = std::max(worst, d);
                else ++rotated;  // three moves of the take sample through a quarter turn about Y (the joint's x arrives as z)
                continue;
            }
            if (bad++ < 5) {
                std::printf("   sample at frame %llu differs at +0x%zx: joint %.9g %.9g %.9g, sample %.9g %.9g %.9g (port %.9g %.9g %.9g)\n", (unsigned long long)c.frame, at, in.joint.x, in.joint.y, in.joint.z,
                            rd<float>(after.data(), hf::kSample), rd<float>(after.data(), hf::kSample + 4), rd<float>(after.data(), hf::kSample + 8), rd<float>(port.data(), hf::kSample),
                            rd<float>(port.data(), hf::kSample + 4), rd<float>(port.data(), hf::kSample + 8));
            }
        }
        std::printf("   0x9d43b0: %d calls, %d sampled the joint, %d while tracking without a clip record, %d samples differ from the joint as read\n", n, sampled, noClip, turned);
        std::printf("   0x9d43b0: %d calls bit for bit with the two transforms as quantized identities, %d with the sample or the step off by at most %.3g, %d through a real rotation "
                    "(the take has no dump of the transforms)\n", n - near - rotated - bad, near, worst, rotated);
        Check(n > 0 && bad == 0 && (near + rotated) * 10 < n, "0x9d43b0: every sample's component image outside the sample and the step (" + std::to_string(n) + "), and those with identity transforms (" +
                                                                 std::to_string(n - near - rotated) + " bit for bit, " + std::to_string(near) + " within 0.1 mm, " + std::to_string(rotated) + " rotated)");
    }

    // ---- 0x9d4930: the update. dt is xmm1. Not in the take: the clip record (whether it exists, its time), the context blender's custom context and the
    // StateValues' clock. The clock is copied from the image after the call where the call sets a state; in a blend out (the only reader of it) it is that
    // time plus the calls' dt since, to within 2 ulp. The clip's time is tried by regime: no record, before the blend in, held, past the hold, and the hero's
    // clip times of the synced manager (sam_solve) of this frame and the one before.
    {
        std::map<uint64_t, float> clipTime;
        for (const auto& c : rec.calls("sam_solve")) clipTime[c.frame] = ts::at<float>(c.post_dump("mgr"), 0x4c + 0x330);
        int n = 0, exact = 0, ramp = 0, blendOut = 0, bad = 0, byState[5] = {}, cancelled = 0, integrated = 0;
        double est = 0;  // the clock integrated from the last state's time with the calls' dt
        int nearUlp = 0;
        for (const auto& c : rec.calls("hfx_update")) {
            const Image before = ImageOf(c.pre_dump("comp")), after = ImageOf(c.post_dump("comp"));
            const float dt = c.pre_regs().xmm_f(1);
            const hf::Config& cfg = configOf.count(c.pre_regs().rcx) ? *configOf.at(c.pre_regs().rcx) : follow;
            (void)cfg;
            ++n;
            byState[std::min<int>(before[hf::kFovState], 4)]++;
            const float impact = rd<float>(before.data(), hf::kImpactTime), start = std::max(impact + rd<float>(before.data(), hf::kRelStart), 0.0f),
                        end = start + rd<float>(before.data(), hf::kBlendIn), holdEnd = impact + rd<float>(before.data(), hf::kRelEnd);
            std::vector<hf::UpdateIn> tries;
            hf::UpdateIn in;
            in.clip = false;
            tries.push_back(in);
            in.clip = true;
            for (float t : {start - 1.0f, 0.5f * (end + holdEnd), holdEnd + 1.0f}) in.clipTime = t, tries.push_back(in);
            for (uint64_t f : {c.frame, c.frame - 1})
                if (clipTime.count(f)) in.clipTime = clipTime[f], tries.push_back(in);
            in.context = true, in.contextCustom = 1, tries.push_back(in);
            TakeClock clock;
            bool ok = false;
            for (size_t k = 0; k < tries.size() && !ok; ++k)
                for (size_t timeAt : {hf::kFovState + 4, hf::kJointState + 4}) {
                    clock.now = rd<float>(after.data(), timeAt);
                    Image img = before;
                    hf::Update(img.data(), dt, tries[k], clock);
                    // a state the call sets twice (the joint's and the lens's) takes the same clock; the other StateValue's time is the take's
                    std::memcpy(img.data() + hf::kJointState + 4, after.data() + hf::kJointState + 4, 4);
                    if (Same(img, after)) {
                        ok = true;
                        cancelled += tries[k].contextCustom != 0;
                        break;
                    }
                }
            est += dt;
            if (!ok && before[hf::kFovState] == 3)
                for (int ulp : {0, 1, -1, 2, -2}) {  // the game's clock is not this sum to the last bit: within 2 ulp of it
                    clock.now = __builtin_bit_cast(float, __builtin_bit_cast(uint32_t, float(est)) + uint32_t(ulp));
                    Image img = before;
                    hf::UpdateIn in3;
                    in3.clip = true;
                    hf::Update(img.data(), dt, in3, clock);
                    if (Same(img, after)) {
                        ok = true, ++integrated, nearUlp += ulp != 0;
                        break;
                    }
                }
            for (size_t timeAt : {hf::kFovState + 4, hf::kJointState + 4})
                if (std::memcmp(before.data() + timeAt, after.data() + timeAt, 4) != 0) est = rd<float>(after.data(), timeAt);
            if (ok) {
                ++exact;
                continue;
            }
            // What is left: the state machine in a regime the take cannot feed.
            const uint8_t s0 = before[hf::kFovState], s1 = after[hf::kFovState];
            if (s0 == 3 || s1 == 3) ++blendOut;
            else if ((s0 == 1 || s0 == 2) && s1 == 1) ++ramp;
            else if (bad++ < 5)
                std::printf("   update at frame %llu differs: state %u -> %u, lens %g -> %g, to %g, dt %g\n", (unsigned long long)c.frame, s0, s1, rd<float>(before.data(), hf::kFov),
                            rd<float>(after.data(), hf::kFov), rd<float>(before.data(), hf::kFovTo), dt);
        }
        std::printf("   0x9d4930: %d calls (lens state 0 / 1 / 2 / 3: %d / %d / %d / %d): %d exact (%d with a custom context cancelling the kick, %d of a blend out with the clock integrated from the state's time, %d of those 1 or 2 ulp from the sum), %d inside a blend in (the clip's time is not "
                    "in the take), %d in a blend out (the clock is not), %d other\n", n, byState[0], byState[1], byState[2], byState[3], exact, cancelled, integrated, nearUlp, ramp, blendOut, bad);
        Check(n > 0 && bad == 0 && ramp == 0 && blendOut == 0, "0x9d4930: every update's component image (" + std::to_string(exact) + " of " + std::to_string(n) + ")");
    }

    // ---- 0x9d3e00: the turn. dt is xmm2, the camera's matrix the dump at r9. Not in the take: the tracked actor's matrix at the call (a pending step needs it):
    // the hero's matrix of nav_hero of the frame and of the frame before are tried.
    {
        std::map<uint64_t, msm2::Mat4> hero;
        for (const auto& c : rec.calls("nav_hero")) {
            msm2::Mat4 m;
            std::memcpy(&m, c.pre_dump("xf").data(), sizeof m);
            hero.emplace(c.frame, m);
        }
        int n = 0, bad = 0, solved = 0, solvedBad = 0, used[3] = {};
        for (const auto& c : rec.calls("hfx_turn")) {
            const Image before = ImageOf(c.pre_dump("comp")), after = ImageOf(c.post_dump("comp"));
            const float dt = c.pre_regs().xmm_f(2);
            hf::SolveIn in;
            in.node = true;
            std::memcpy(&in.camera, c.pre_dump("cam").data(), sizeof in.camera);
            const hf::Config& cfg = configOf.count(c.pre_regs().rcx) ? *configOf.at(c.pre_regs().rcx) : follow;
            const bool pending = before[hf::kStepSet] != 0 && dt > 0.0f;
            bool ok = false;
            for (int k = 0; k < 3 && !ok; ++k) {
                const auto it = hero.find(c.frame - uint64_t(k == 1) + uint64_t(k == 2));
                if (it == hero.end()) continue;
                in.hero = it->second;
                Image img = before;
                const msm2::Mat4 out = hf::Turn(img.data(), cfg, dt, in);
                ok = Same(img, after) && std::memcmp(&out, c.post_dump("out").data(), 0x40) == 0;
                if (ok && pending) used[k]++;
                if (!pending) break;
            }
            ++n;
            solved += pending;
            if (!ok) {
                solvedBad += pending;
                if (bad++ < 5) {
                    Image img = before;
                    const msm2::Mat4 out = hf::Turn(img.data(), cfg, dt, in);
                    size_t at = 0;
                    const bool comp = Same(img, after, &at);
                    std::printf("   turn at frame %llu (pending %d, dt %g): component %s at +0x%zx; yaw %g / %g pitch %g / %g roll %g / %g; matrix %s\n", (unsigned long long)c.frame, pending, dt,
                                comp ? "same" : "differs", at, rd<float>(after.data(), hf::kTrackYaw), rd<float>(img.data(), hf::kTrackYaw), rd<float>(after.data(), hf::kTrackPitch),
                                rd<float>(img.data(), hf::kTrackPitch), rd<float>(after.data(), hf::kRoll), rd<float>(img.data(), hf::kRoll),
                                std::memcmp(&out, c.post_dump("out").data(), 0x40) == 0 ? "same" : "differs");
                }
            }
        }
        std::printf("   0x9d3e00: %d calls, %d solved a step (hero matrix of the frame %d, the frame before %d, the frame after %d), %d differ (%d of them with a step)\n", n, solved, used[0], used[1],
                    used[2], bad, solvedBad);
        Check(n > 0 && bad == 0, "0x9d3e00: every turn's component image and matrix (" + std::to_string(n) + ", " + std::to_string(bad) + " differ)");
    }
    std::printf("hit_effects_replay: %s\n", fails ? "FAIL" : "PASS");
    return fails ? 1 : 0;
}
