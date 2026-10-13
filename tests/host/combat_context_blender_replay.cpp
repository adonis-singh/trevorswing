// Replay of Camera2::CombatCameraContextBlender (port/camera/combat_context_blender.cpp) on the take with the blender's own hook (dev/camera-2,
// re/specs/enemyreact/combat_camera_blend.spec: ccm_blend has the blender's whole 0x8ed8 bytes before and after every update 0x9d2360).
// Replayed: the channel blend of five parts (0x9cee80 BasePivot, 0x9d07a0 PitchLimits, 0x9d0150 FOV, 0x9ce830 BaseCameraDistance, 0x9cfb00 DynamicPitch): the channel's
// bytes after the update from the bytes before, the second context's part it writes, and the blended context's part on the updates whose ceiling
// weight (+0x90) is 0 (0x9d18c0 mixes the ceiling context into the blended parts after the blend). Not the distance's two parts:
// 0x9d1180 writes them again after the blend from the mover's held distance (counted only).
// And the ceiling mix 0x9d18c0 on the updates of the active camera (+0x7e after): the ceiling weight's step, and the blended BasePivot and PitchLimits
// after the mix from the parts the channels left. The hero's ceiling distance is in no dump: searched (none; 3 m, which is the weight's target 1; the
// distances within 24 ulps of the one the step's inverse gives). The config's ceiling context and blending come from the install.
// Read from the take: the blender before; the update's dt (xmm1). Searched: the unscaled frame time (the update divides the frame time 0xc10e6e8 by
// the time scale 0xc10e6a0, neither in a dump): the recording's frame dt, else dt.
// An update that puts a context on a channel or takes one off before the blend (0x9d1e80, 0x9d1b30, 0x9c6c40: not ported) changes the channel's
// input: those updates are counted and left out (the layers' asked values or fades differ in a way no blend leaves).
//   combat_context_blender_replay <recordings dir> <MSM2 install> [session ...]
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
    struct NoCollisionSource final : cc::BlenderWorld {
        int calls = 0;
        void MixCollisionSource(uint8_t*, const uint8_t*, float) override { ++calls; }
    } world;
    std::vector<std::string> sessions;
    for (int i = 3; i < argc; i++) sessions.push_back(argv[i]);
    if (sessions.empty()) sessions = {"dev/camera-2"};
    for (const std::string& session : sessions) {
        const ts::Recording rec = ts::Recording::load(std::string(argv[1]) + "/" + session, {"ccm_blend"});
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
                    any = cc::ChannelBlend(channel.data(), result, set, unscaled[u], dt, *ch.part);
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
        Check(world.calls == 0, session + " the ceiling context does not mix CollisionSource");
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
