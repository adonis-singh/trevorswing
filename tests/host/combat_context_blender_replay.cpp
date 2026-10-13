// Replay of Camera2::CombatCameraContextBlender (port/camera/combat_context_blender.cpp) on the takes with the blender's own hook (dev/camera-2, 4, 6:
// re/specs/enemyreact/combat_camera_blend.spec; ccm_blend has the blender's whole 0x8ed8 bytes before and after every update 0x9d2360).
// Replayed: the channel blend of five parts (0x9cee80 BasePivot, 0x9d07a0 PitchLimits, 0x9d0150 FOV, 0x9ce830 BaseCameraDistance, 0x9cfb00 DynamicPitch): the channel's
// bytes after the update from the bytes before, the second context's part it writes, and the blended context's part on the updates whose ceiling
// weight (+0x90) is 0 (0x9d18c0 mixes the ceiling context into the blended parts after the blend). Not the distance's two parts:
// 0x9d1180 writes them again after the blend from the mover's held distance (counted only).
// And the ceiling mix 0x9d18c0 on the updates of the active camera (+0x7e after): the ceiling weight's step, and the blended BasePivot and PitchLimits
// after the mix from the parts the channels left. The hero's ceiling distance is in no dump: searched (none; 3 m, which is the weight's target 1; the
// distances within 24 ulps of the one the step's inverse gives). The config's ceiling context and blending come from the install.
// And the update whole from its blend on (0x9d1180 ContextsBlend with the six channels and BoomMix, then the ceiling mix): the blender's bytes after
// from +0x90 on. The strings (the joint's name in CollisionSource's parts, ZoomToFit's name: 0x10 bytes each) take their bytes from the image after.
// Searched: the hero's joint height CollisionSource's lerp reads (the one that gives the HeightOfJoint a layer shows after; the blended one after; none);
// the scene BoomMix's side choice reads, among four outcomes, when it asks. The mover's held distance (+0x55c) is the mover's after the last solve
// before the update (before the first solve: the second context's distance after). The frame number 0xc10e6f4 is the recording's frame index plus
// an offset found once.
// Read from the take: the blender before; the update's dt (xmm1). Searched: the unscaled frame time (the update divides the frame time 0xc10e6e8 by
// the time scale 0xc10e6a0, neither in a dump): the recording's frame dt, else dt.
// An update that puts a context on a channel or takes one off before the blend (0x9d1e80, 0x9d1b30, 0x9c6c40: not ported) changes the channel's
// input: those updates are counted and left out (the layers' asked values or fades differ in a way no blend leaves).
//   combat_context_blender_replay <recordings dir> <MSM2 install> [session ...]
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "combat_camera.h"
#include "msm2/math.h"
#include "recording.h"

namespace {
namespace cc = msm2::combatcam;
int fails = 0;
void Check(bool ok, const std::string& what) {
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
    fails += !ok;
}
bool Same(const void* a, const void* b, size_t n) { return std::memcmp(a, b, n) == 0; }
struct Channel {
    const char* name;
    size_t at, result, set;  // in the blender: the channel, the blended context's part (+0x98 ...), the second context's part (+0x3b8 ...)
    const cc::ContextPart* part;
    bool heldDistance;  // 0x9d1180 writes the two parts again after the blend, from the mover's held distance (not ported): counted, not checked
};
const Channel kChannels[] = {{"BasePivot 0x9cee80", 0x3968, 0xe8, 0x408, &cc::kPivotPart, false},
                             {"PitchLimits 0x9d07a0", 0x5fe8, 0x2b8, 0x5d8, &cc::kPitchLimitsPart, false},
                             {"FOV 0x9d0150", 0x4fc8, 0x228, 0x548, &cc::kNumberPart, false},
                             {"BaseCameraDistance 0x9ce830", 0x57d8, 0x270, 0x590, &cc::kNumberPart, true},  // the mover's held distance (+0x55c) while no layer sets one
                             {"DynamicPitch 0x9cfb00", 0x6938, 0x310, 0x630, &cc::kNumberPart, false}};
}  // namespace

int main(int argc, char** argv) {
    if (argc < 3) {
        std::fprintf(stderr, "usage: combat_context_blender_replay <recordings dir> <MSM2 install> [session ...]\n");
        return 2;
    }
    ts::set_game_mxcsr();
    const msm2::assets::Archives archives(argv[2]);
    const std::vector<uint8_t> config = msm2host::LoadCombatCameraContextBlenderConfig(archives);
    const uint8_t* const ceiling = config.data() + cc::kCfgCeilingContext;
    Check(ceiling[cc::kCtxPivot - 4] && ceiling[cc::kCtxPitchLimits - 8] && !ceiling[cc::kCtxFov - 8] && !ceiling[cc::kCtxDistance - 8] && !ceiling[cc::kCtxDynamicPitch - 8] &&
              !ceiling[cc::kCtxCollisionSource - 8] && ts::at<float>(config, cc::kCfgCeilingBegin) == 5.0f && ts::at<float>(config, cc::kCfgCeilingGainIn) == -3.0f,
          "the install's CombatCameraContextBlenderConfig: the ceiling context modifies BasePivot and PitchLimits alone, from 5 m, the gain in the class default");
    // The strings (the joint's name in CollisionSource's parts, the name in ZoomToFit's) take their 0x10 bytes from the take's image after.
    struct TakeWorld final : cc::BlenderWorld {
        uint8_t* image = nullptr;
        const uint8_t* post = nullptr;
        void Take(size_t at, size_t n) { std::memcpy(image + at, post + at, n); }
        void JointName(uint8_t* part, const uint8_t*, bool) override {
            if (image) Take(size_t(part - image) + 0x30, 0x10);
        }
        // The hero's joint height is in no dump: searched round the blended CollisionSourceHeightOfJoint the image after shows.
        bool haveJoint = true;
        float jointHeight = 0;
        int jointsAsked = 0;
        bool JointHeight(uint32_t, float* y) override {
            ++jointsAsked;
            *y = jointHeight;
            return haveJoint;
        }
        // BoomMix's scene is in no dump: one that leaves the side as it is, or gives side 1, side 2, or the retry (the hero behind the camera).
        int scene = 0, scenesAsked = 0;
        cc::FramingScene Framing() override {
            ++scenesAsked;
            cc::FramingScene f;
            f.hero = scene != 0, f.heroForward = {0.0f, 0.0f, 1.0f};
            f.heroPosition = scene == 1 ? msm2::Vec3{-1.0f, 0.0f, 1.0f} : scene == 2 ? msm2::Vec3{1.0f, 0.0f, 1.0f} : msm2::Vec3{0.0f, 0.0f, -1.0f};
            return f;
        }
        void PitchFraming(bool) override {}
        void CopyName(uint8_t* part, const uint8_t*) override { Take(size_t(part - image) + 0x28, 0x10); }
    } world;
    std::vector<std::string> sessions;
    for (int i = 3; i < argc; i++) sessions.push_back(argv[i]);
    if (sessions.empty()) sessions = {"dev/camera-2", "dev/camera-4", "dev/camera-6"};
    for (const std::string& session : sessions) {
        const ts::Recording rec = ts::Recording::load(std::string(argv[1]) + "/" + session, {"ccm_blend", "ccm_solve"});
        // The mover's held distance (+0x55c) at an update: the mover after the last solve before it (the mover's step is the only writer).
        std::vector<std::pair<uint64_t, float>> held;
        for (const auto& c : rec.calls("ccm_solve")) held.push_back({c.post->qpc, ts::at<float>(c.post_dump("self"), 0x55c)});
        int wholes = 0, wholeSame = 0, wholePut = 0, heldSearched = 0, wholeShown = 0, scenes[4] = {}, boomSet = 0, framingOn = 0, jointKinds[3] = {};
        // The frame number 0xc10e6f4 is in no dump: the recording's frame index plus one offset for the take, the one that makes the first stamp a
        // BoomMod layer gets inside an update the update's frame.
        int64_t frameOffset = 0;
        bool haveOffset = false;
        for (const auto& c : rec.calls("ccm_blend")) {
            const auto pre = c.pre_dump("self"), post = c.post_dump("self");
            for (int layer = 0; layer < 5 && !haveOffset; layer++) {
                const uint32_t before = ts::at<uint32_t>(pre, cc::kBoomStamp + 4 * size_t(layer)), after = ts::at<uint32_t>(post, cc::kBoomStamp + 4 * size_t(layer));
                if (after != before) frameOffset = int64_t(after) - int64_t(c.frame), haveOffset = true;
            }
            if (haveOffset) break;
        }
        int updates = 0, ceilings = 0, ceilingWeights = 0, ceilingNone = 0, ceilingFull = 0, ceilingPart = 0, ceilingMixes = 0, ceilingOn = 0, ceilingIdle = 0;
        struct Count {
            int exact = 0, differ = 0, inUse = 0, moved = 0, scaledClock = 0, shown = 0, put = 0, results = 0, sets = 0, ceiling = 0, ceilingResults = 0;
        } counts[std::size(kChannels)];
        for (const auto& c : rec.calls("ccm_blend")) {
            ++updates;
            const auto pre = c.pre_dump("self"), post = c.post_dump("self");
            const float dt = c.pre_regs().xmm_f(1);
            const float unscaled[2] = {float(rec.frame(c.frame).dt_f64()), dt};
            std::vector<uint8_t> blended(pre.begin(), pre.begin() + 0x400);  // the blender's head with the blended parts as the channels leave them
            bool blendedWhole = true;
            for (size_t q = 0; q < std::size(kChannels); q++) {
                const Channel& ch = kChannels[q];
                const size_t size = cc::ChannelSize(ch.part->size), v = ch.part->size;
                // The blend leaves the first array of parts and the first array of fades alone: an update that moved them put a context on.
                if (!Same(pre.data() + ch.at, post.data() + ch.at, 5 * v) || !Same(pre.data() + ch.at + 20 * v, post.data() + ch.at + 20 * v, 0x168)) {
                    counts[q].put++;
                    blendedWhole = false;
                    continue;
                }
                bool ok = false, any = false;
                for (int u = 0; u < 2 && !ok; u++) {
                    std::vector<uint8_t> channel(pre.begin() + long(ch.at), pre.begin() + long(ch.at + size));
                    uint8_t result[0x80], set[0x80];
                    std::memcpy(result, pre.data() + ch.result, v), std::memcpy(set, pre.data() + ch.set, v);
                    world.image = nullptr;  // none of these five parts asks the world for anything
                    any = cc::ChannelBlend(channel.data(), result, set, unscaled[u], dt, *ch.part, world);
                    ok = Same(channel.data(), post.data() + ch.at, size);
                    if (!ok) continue;
                    std::memcpy(blended.data() + ch.result, result, v);
                    // 0x9d18c0 mixes the ceiling context into the blended parts after the blend while its weight (+0x90) is above 0.
                    const bool ceiling = ts::at<float>(post, 0x90) > 0.0f, same = Same(result, post.data() + ch.result, v);
                    counts[q].scaledClock += u, counts[q].ceiling += ceiling, counts[q].sets += Same(set, post.data() + ch.set, v);
                    (ceiling ? counts[q].ceilingResults : counts[q].results) += same;
                    if (!ok && u == 1 && counts[q].shown++ < 4) {
                        size_t first = 0;
                        while (first < size && channel[first] == post[ch.at + first]) first++;
                        std::printf("   frame %llu %s differs first at channel +0x%zx (dt %.6f, frame dt %.6f)\n", (unsigned long long)c.frame, ch.name, first, dt, unscaled[0]);
                    }
                }
                blendedWhole = blendedWhole && ok;
                counts[q].exact += ok, counts[q].differ += !ok, counts[q].inUse += any;
                counts[q].moved += !Same(pre.data() + ch.at, post.data() + ch.at, size);
            }
            // The update whole from 0x9d1180 on (ContextsBlend, then CeilingMix): the blender's bytes after from +0x90 on. Left out: the updates that put a
            // context on or take one off before the blend (0x9d1e80, 0x9d1b30, 0x9c6c40: the channels' first arrays or the named contexts move).
            {
                bool put = !Same(pre.data() + 0x6e0, post.data() + 0x6e0, cc::kChPivot - 0x6e0);
                for (const Channel& ch : kChannels) put = put || !Same(pre.data() + ch.at, post.data() + ch.at, 5 * ch.part->size) || !Same(pre.data() + ch.at + 20 * ch.part->size, post.data() + ch.at + 20 * ch.part->size, 0x168);
                for (const auto& [at, v] : {std::pair{cc::kChBoom, cc::kBoomSize}, std::pair{cc::kChZoom, cc::kZoomSize}}) put = put || !Same(pre.data() + at + 5 * v, post.data() + at + 5 * v, 0x168);
                wholePut += put;
                if (!put) {
                    ++wholes;
                    float heldNow = ts::at<float>(post, cc::kBlenderSet + cc::kCtxDistance + 0x28);  // before the first solve: what the second context shows after
                    const auto it = std::upper_bound(held.begin(), held.end(), std::pair<uint64_t, float>{c.pre->qpc, 0.0f}, [](const auto& a, const auto& b) { return a.first < b.first; });
                    if (it != held.begin()) heldNow = std::prev(it)->second;
                    else ++heldSearched;
                    const float after = ts::at<float>(post, cc::kBlenderCeiling), before = ts::at<float>(pre, cc::kBlenderCeiling);
                    std::vector<std::pair<bool, float>> probes = {{false, 0.0f}, {true, 3.0f}};
                    const float gain = ts::at<float>(config, after > before ? cc::kCfgCeilingGainIn : cc::kCfgCeilingGainOut), f = msm2::crt_expf(gain * unscaled[0]);
                    const float d = 5.0f - 2.0f * ((after - f * before) / (1.0f - f));
                    for (int ulps = -24; ulps <= 24; ulps++) probes.push_back({true, __builtin_bit_cast(float, __builtin_bit_cast(uint32_t, d) + uint32_t(ulps))});
                    bool same = false;
                    size_t first = 0;
                    const uint32_t frame = uint32_t(int64_t(c.frame) + frameOffset);
                    int asked = 0, joints = 0;
                    // The joint's height: one that gives the HeightOfJoint a layer fading in or held shows after (its lerp is `from` + (max(height, 1) -
                    // `from`) weight: the inverse, 64 ulps either side); else the blended one after; else no joint.
                    std::vector<float> heights;
                    for (int layer = 4; layer >= 0 && heights.empty(); layer--) {
                        const size_t v = cc::kCollisionSourcePart.size, ch = cc::kChCollisionSource;
                        const size_t fade = ch + cc::ChannelFade(v, layer), from = ch + cc::ChannelFrom(v, layer);
                        if (!pre[ch + cc::ChannelAsked(v, layer) + 0x40] || !(ts::at<float>(pre, fade + cc::kFadeTarget) >= 1.0f)) continue;
                        const float weight = ts::at<float>(post, fade + cc::kFadeWeight), now = ts::at<float>(post, ch + cc::ChannelNow(v, layer) + 0x48);
                        const float start = 0.0f <= ts::at<float>(pre, from + 0x48) ? ts::at<float>(pre, from + 0x48) : ts::at<float>(pre, from + 0x28);
                        const float guess = (now - start) / weight + start;
                        for (int ulps = 0; ulps <= 64 && heights.empty(); ulps++)
                            for (int sign : {1, -1}) {
                                const float y = __builtin_bit_cast(float, __builtin_bit_cast(uint32_t, guess) + uint32_t(sign * ulps));
                                const float got = float((msm2::fmax_sse(msm2::sf(y), msm2::sf(1.0f)) - start) * weight + start);
                                if (heights.empty() && Same(&got, &now, 4)) heights.push_back(y);
                            }
                    }
                    heights.push_back(ts::at<float>(post, cc::kBlenderResult + cc::kCtxCollisionSource + 0x48));
                    for (size_t jc = 0; jc <= heights.size() && !same; jc++) {
                        world.haveJoint = jc < heights.size();
                        world.jointHeight = world.haveJoint ? heights[jc] : 0.0f;
                        for (world.scene = 0; world.scene < 4 && !same; world.scene++) {
                            for (size_t k = 0; k < (post[0x7e] ? probes.size() : 1) && !same; k++) {
                                std::vector<uint8_t> image(pre.begin(), pre.end());
                                world.image = image.data(), world.post = post.data(), world.scenesAsked = 0, world.jointsAsked = 0;
                                cc::ContextsBlend(image.data(), heldNow, unscaled[0], dt, frame, world);
                                asked = world.scenesAsked, joints = world.jointsAsked;
                                if (post[0x7e]) cc::CeilingMix(image.data(), config.data(), probes[k].first, probes[k].second, unscaled[0], world);
                                same = Same(image.data() + 0x90, post.data() + 0x90, cc::kBlenderSize - 0x90);
                                if (!same && k == 0 && world.scene == 0 && jc == 0)
                                    for (first = 0x90; image[first] == post[first];) first++;
                            }
                            if (same && asked) scenes[world.scene]++;
                            if (!asked) break;
                        }
                        if (same && joints) jointKinds[!world.haveJoint ? 2 : jc + 1 < heights.size() ? 0 : 1]++;
                        if (!joints) break;
                    }
                    wholeSame += same;
                    boomSet += post[cc::kBlenderSet + cc::kCtxBoom - 8] != 0, framingOn += post[cc::kBlenderSide] != 0;
                    if (!same && wholeShown++ < 6) std::printf("   frame %llu: the update differs first at blender +0x%zx\n", (unsigned long long)c.frame, first);
                }
            }
            // 0x9d18c0 while the blender's camera is the active one (+0x7e after): the ceiling weight's step, then the mix into BasePivot and PitchLimits.
            if (!post[0x7e]) {
                ceilingIdle += Same(pre.data() + cc::kBlenderCeiling, post.data() + cc::kBlenderCeiling, 4);
                continue;
            }
            ++ceilings;
            const float before = ts::at<float>(pre, cc::kBlenderCeiling), after = ts::at<float>(post, cc::kBlenderCeiling);
            // The hero's ceiling distance is in no dump: none, 3 m (the weight's target 1), else the distances round the one the step's inverse gives.
            std::vector<std::pair<bool, float>> probes = {{false, 0.0f}, {true, 3.0f}};
            {
                const float gain = ts::at<float>(config, after > before ? cc::kCfgCeilingGainIn : cc::kCfgCeilingGainOut), f = msm2::crt_expf(gain * unscaled[0]);
                const float want = (after - f * before) / (1.0f - f), d = 5.0f - 2.0f * want;
                for (int ulps = -24; ulps <= 24; ulps++) probes.push_back({true, __builtin_bit_cast(float, __builtin_bit_cast(uint32_t, d) + uint32_t(ulps))});
            }
            for (size_t k = 0; k < probes.size(); k++) {
                std::vector<uint8_t> image = blended;
                cc::CeilingMix(image.data(), config.data(), probes[k].first, probes[k].second, unscaled[0], world);
                if (!Same(image.data() + cc::kBlenderCeiling, &after, 4)) continue;
                ++ceilingWeights, ceilingNone += k == 0, ceilingFull += k == 1, ceilingPart += k > 1;
                if (!blendedWhole) break;
                ++ceilingOn;
                ceilingMixes += Same(image.data() + 0xe8, post.data() + 0xe8, cc::kPivotPart.size) && Same(image.data() + 0x2b8, post.data() + 0x2b8, cc::kPitchLimitsPart.size);
                break;
            }
        }
        Check(ceilings > 1000 && ceilingWeights == ceilings, session + " 0x9d18c0: the ceiling weight after every update of the active camera (" + std::to_string(ceilingWeights) + " of " + std::to_string(ceilings) +
                                                                 "; the hero's ceiling searched: none on " + std::to_string(ceilingNone) + ", at 3 m or nearer on " + std::to_string(ceilingFull) + ", between on " +
                                                                 std::to_string(ceilingPart) + "; the weight kept by " + std::to_string(ceilingIdle) + " of " + std::to_string(updates - ceilings) + " other updates)");
        Check(ceilingOn > 1000 && ceilingMixes == ceilingOn, session + " 0x9d18c0: the blended BasePivot and PitchLimits after the ceiling mix, from the channels' (" + std::to_string(ceilingMixes) + " of " +
                                                                 std::to_string(ceilingOn) + ")");
        Check(wholes > 1000 && wholeSame == wholes, session + " 0x9d1180 and 0x9d18c0 together: the blender's bytes from +0x90 on after every update that puts no context on (" + std::to_string(wholeSame) +
                                                        " of " + std::to_string(wholes) + "; " + std::to_string(wholePut) + " left out; the mover's held distance not yet seen on " + std::to_string(heldSearched) + "; the second context's BoomMod modified on " + std::to_string(boomSet) +
                                                        ", a framing side held on " + std::to_string(framingOn) + "; BoomMix asked for the scene and it was searched: side kept / 1 / 2 / retry " +
                                                        std::to_string(scenes[0]) + "/" + std::to_string(scenes[1]) + "/" + std::to_string(scenes[2]) + "/" + std::to_string(scenes[3]) + "; the hero's joint height searched: by a layer's HeightOfJoint after / the blended one after / no joint " + std::to_string(jointKinds[0]) + "/" + std::to_string(jointKinds[1]) + "/" +
                                                        std::to_string(jointKinds[2]) + "; the frame number's offset " +
                                                        (haveOffset ? std::to_string(frameOffset) : std::string("not found")) + ", read only with dynamic framing)");
        for (size_t q = 0; q < std::size(kChannels); q++) {
            const Count& n = counts[q];
            const int ran = updates - n.put;
            Check(ran > 1000 && n.differ == 0, session + " " + kChannels[q].name + ": the channel after every update that put no context on (" + std::to_string(n.exact) + " of " + std::to_string(ran) + "; " +
                                                   std::to_string(n.put) + " left out; a layer in use on " + std::to_string(n.inUse) + ", the channel moved on " + std::to_string(n.moved) +
                                                   ", the unscaled time was dt on " + std::to_string(n.scaledClock) + ")");
            Check(kChannels[q].heldDistance || (n.results == ran - n.ceiling && n.sets == ran),
                  session + " " + kChannels[q].name + ": the blended context's part on the updates without the ceiling context (" + std::to_string(n.results) + " of " + std::to_string(ran - n.ceiling) +
                      "; with it " + std::to_string(n.ceilingResults) + " of " + std::to_string(n.ceiling) + " are the blend's) and the second context's part (" + std::to_string(n.sets) + " of " + std::to_string(ran) + ")");
        }
    }
    std::printf("combat_context_blender_replay: %s\n", fails ? "FAIL" : "PASS");
    return fails ? 1 : 0;
}
