// Replay of Camera2::CombatCameraContextBlender (port/camera/combat_context_blender.cpp) on the takes with the blender's own hook (dev/camera-2, 4, 6:
// re/specs/enemyreact/combat_camera_blend.spec; ccm_blend has the blender's whole 0x8ed8 bytes before and after every update 0x9d2360).
// Replayed: the channel blend of five parts (0x9cee80 BasePivot, 0x9d07a0 PitchLimits, 0x9d0150 FOV, 0x9ce830 BaseCameraDistance, 0x9cfb00 DynamicPitch): the channel's
// bytes after the update from the bytes before, the second context's part it writes, and the blended context's part on the updates whose ceiling
// weight (+0x90) is 0 (0x9d18c0 mixes the ceiling context into the blended parts after the blend). Not the distance's two parts:
// 0x9d1180 writes them again after the blend from the mover's held distance (counted only).
// And the ceiling mix 0x9d18c0 on the updates of the active camera (+0x7e after): the ceiling weight's step, and the blended BasePivot and PitchLimits
// after the mix from the parts the channels left. The hero's ceiling distance is in no dump: searched (none; 3 m, which is the weight's target 1; the
// distances within 24 ulps of the one the step's inverse gives). The config's ceiling context and blending come from the install.
// And the update 0x9d2360 whole (BlenderUpdate) on every update: the blender's 0x8ed8 bytes after from the bytes before. The strings (the joint's
// name in CollisionSource's parts, ZoomToFit's name: 0x10 bytes each) take their bytes from the image after.
// Read from the take: the blender before; the update's dt (xmm1); whether its camera is the active one (+0x7e after); with the hooks of round
// eleven (dev/camera-4, 6) the clocks (the time scale, the game clock, the frame time; dev/camera-6 the frame number too), the hero's four state
// flags (ccm_flag inside the update); the mover (its framing targets, +0xcc0, the clock +0xcb0, the held distance +0x55c): the image before the
// vf13 that follows the update in the frame, else after the last solve before it; the blender's requestor (the one the base layer's
// BaseCameraDistance holds). The config's contexts come from the install (LoadCombatCameraContextBlenderConfig; checked against the take's dump).
// Searched: the y the hero's state object answers (below 0 or not; read only with flag 8 and without flag 2); the hero's joint height
// CollisionSource's lerp reads (the one that gives the HeightOfJoint a layer shows after; the blended one after; none); the scene BoomMix's side
// choice reads, among four outcomes, when it asks; the hero's ceiling distance; without a clock dump (dev/camera-2) the frame time (the recording's
// frame dt, else dt), the game clock (rebuilt from the base context's stamps +0x80 and the frames' dt; the rebuilt clock is compared with the
// dumped one on the takes that have it) and the hero's state among four (perch, beam, flag 2, none); without the frame number its offset to
// the recording's frame index (found once, from the first stamp a BoomMod layer gets).
// And the put 0x9cc9f0 on its own on every ccm_put call (the blender after from the blender before, the context and the arguments; the hero's
// handle searched between the requestor and another), and the lookup 0x9c93b0 on every ccm_find call.
//   combat_context_blender_replay <recordings dir> <MSM2 install> [session ...]
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>
#include <span>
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
// The fields of a CombatCameraContext (all the put's copies and fades read): the offset of the first that differs between two, 0 for none. Not
// compared: the objects' vtables and field masks, the strings' text pointers, the padding (the game's config objects are not zeroed there).
size_t ContextDiffers(const uint8_t* a, const uint8_t* b) {
    struct Field {
        size_t at, n;
    };
    static const std::vector<Field> fields = [] {
        std::vector<Field> f = {{0x28, 0x24}, {0x310, 4}};  // the header's enums, times and gains; SourceNameHash
        for (size_t modify : {0x4c, 0xc0, 0x128, 0x188, 0x1d0, 0x218, 0x270, 0x2b8}) f.push_back({modify, 1});
        const auto part = [&](size_t at, std::initializer_list<Field> list) {
            for (const Field& q : list) f.push_back({at + q.at, q.n});
        };
        part(cc::kCtxPivot, {{0x48, 12}, {0x58, 4}, {0x5c, 1}, {0x60, 12}});
        part(cc::kCtxCollisionSource, {{0x28, 4}, {0x38, 8}, {0x40, 1}, {0x44, 16}});
        part(cc::kCtxBoom, {{0x28, 12}, {0x34, 1}, {0x38, 8}, {0x40, 1}, {0x44, 4}, {0x48, 1}, {0x4c, 12}});
        for (size_t number : {cc::kCtxFov, cc::kCtxDistance, cc::kCtxDynamicPitch}) part(number, {{0x28, 4}, {0x2c, 1}, {0x30, 12}});
        part(cc::kCtxPitchLimits, {{0x28, 20}, {0x3c, 2}, {0x40, 12}});
        part(cc::kCtxZoom, {{0x30, 8}, {0x38, 1}, {0x3c, 12}});
        return f;
    }();
    for (const Field& f : fields)
        if (std::memcmp(a + f.at, b + f.at, f.n) != 0) return f.at;
    return 0;
}
// A dump of a call that may have been unreadable in the game (a null pointer): empty then.
std::span<const uint8_t> Maybe(const ts::Call& c, bool after, const char* label) {
    for (const ts::DumpDef& d : c.hook->dumps)
        if (d.label == label && d.phase == (after ? 1 : 0))
            for (const ts::Dump& got : (after ? c.post : c.pre)->dumps)
                if (got.id == d.id && got.ok) return got.data;
    return {};
}
}  // namespace

int main(int argc, char** argv) {
    if (argc < 3) {
        std::fprintf(stderr, "usage: combat_context_blender_replay <recordings dir> <MSM2 install> [session ...]\n");
        return 2;
    }
    ts::set_game_mxcsr();
    const msm2::assets::Archives archives(argv[2]);
    const msm2host::CombatCameraContextBlenderConfig loaded = msm2host::LoadCombatCameraContextBlenderConfig(archives);
    const std::vector<uint8_t>& config = loaded.image;
    const uint8_t* const ceiling = config.data() + cc::kCfgCeilingContext;
    Check(ceiling[cc::kCtxPivot - 4] && ceiling[cc::kCtxPitchLimits - 8] && !ceiling[cc::kCtxFov - 8] && !ceiling[cc::kCtxDistance - 8] && !ceiling[cc::kCtxDynamicPitch - 8] &&
              !ceiling[cc::kCtxCollisionSource - 8] && ts::at<float>(config, cc::kCfgCeilingBegin) == 5.0f && ts::at<float>(config, cc::kCfgCeilingGainIn) == -3.0f,
          "the install's CombatCameraContextBlenderConfig: the ceiling context modifies BasePivot and PitchLimits alone, from 5 m, the gain in the class default");
    // The strings (the joint's name in CollisionSource's parts, the name in ZoomToFit's) take their 0x10 bytes from the take's image after.
    struct TakeWorld final : cc::BlenderWorld {
        uint8_t* image = nullptr;
        const uint8_t* post = nullptr;
        void Take(size_t at, size_t n) { std::memcpy(image + at, post + at, n); }
        void JointName(uint8_t* part, const uint8_t*) override {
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
        // The config's named contexts are the install's. No take asks for one inside the update (the external state is not used in these fights).
        const msm2host::CombatCameraContextBlenderConfig* config = nullptr;
        int namedAsked = 0;
        const uint8_t* NamedContext(uint32_t name) override { return ++namedAsked, config->Named(name); }
    } world;
    world.config = &loaded;
    std::vector<std::string> sessions;
    for (int i = 3; i < argc; i++) sessions.push_back(argv[i]);
    if (sessions.empty()) sessions = {"dev/camera-2", "dev/camera-4", "dev/camera-6"};
    for (const std::string& session : sessions) {
        const ts::Recording rec = ts::Recording::load(std::string(argv[1]) + "/" + session, {"ccm_blend", "ccm_solve", "ccm_vf13", "ccm_put", "ccm_find", "ccm_flag"});
        // The mover's held distance (+0x55c) at an update: the mover after the last solve before it (the mover's step is the only writer).
        std::vector<std::pair<uint64_t, float>> held;
        for (const auto& c : rec.calls("ccm_solve")) held.push_back({c.post->qpc, ts::at<float>(c.post_dump("self"), 0x55c)});
        int wholes = 0, wholeSame = 0, heldSearched = 0, wholeShown = 0, scenes[4] = {}, boomSet = 0, framingOn = 0, jointKinds[3] = {};
        int frameTimesSame = 0, clocksSame = 0, framesSame = 0, scaled = 0, flagsAsked[3] = {}, heroSearched = 0, moverSecond = 0, wholeDt = 0, wholeActive = 0, baseChanges = 0, putsStarted = 0;
        const ts::HookDef* const blendHook = rec.hook_by_name("ccm_blend");
        const auto hasDump = [&](const char* label, uint32_t size) {
            for (const ts::DumpDef& d : blendHook->dumps)
                if (d.label == label && d.size >= size) return true;
            return false;
        };
        const bool haveClock = hasDump("clock", 0x50), haveFrame = hasDump("clock", 0x58), haveConfig = hasDump("cfg", uint32_t(cc::kBlenderConfigSize)), haveFlags = rec.hook_by_name("ccm_flag") != nullptr;
        // The mover's images round an update, and the hero's flags the update asked for.
        struct MoverAt {
            uint64_t qpc, frame;
            std::span<const uint8_t> image;
        };
        std::vector<MoverAt> moversBefore, moversAfter;
        for (const auto& c : rec.calls("ccm_solve")) moversBefore.push_back({c.post->qpc, c.frame, c.post_dump("self")});
        for (const auto& c : rec.calls("ccm_vf13")) moversAfter.push_back({c.pre->qpc, c.frame, c.pre_dump("self")});
        struct FlagCall {
            uint64_t qpc;
            uint32_t flag;
            bool answer;
        };
        std::vector<FlagCall> flagCalls;
        if (haveFlags)
            for (const auto& c : rec.calls("ccm_flag")) flagCalls.push_back({c.pre->qpc, uint32_t(c.pre_regs().rdx), (c.post_regs().rax & 0xff) != 0});
        uint8_t noMover[0x1130];
        const uint8_t* const cfg = config.data();
        world.namedAsked = 0;
        // The install's config against the take's image of it: the seven contexts by field, the ceiling's blending, the named contexts' count.
        if (haveConfig) {
            const auto dump = rec.calls("ccm_blend").front().pre_dump("cfg");
            int same = 0;
            for (size_t at = 0x30; at < cc::kCfgCeilingContext + cc::kContextSize; at += cc::kContextSize) {
                const size_t differs = ContextDiffers(cfg + at, dump.data() + at);
                same += differs == 0;
                if (differs) std::printf("   the config's context at +0x%zx differs from the take's at its +0x%zx\n", at, differs);
            }
            Check(same == 7 && Same(cfg + cc::kCfgCeilingBegin, dump.data() + cc::kCfgCeilingBegin, 16) && ts::at<uint32_t>(config, 0x1630) == ts::at<uint32_t>(dump, 0x1630),
                  session + " the install's CombatCameraContextBlenderConfig is the take's: the six base contexts and the ceiling context by field (" + std::to_string(same) + " of 7), CeilingContextBlending, " +
                      std::to_string(ts::at<uint32_t>(dump, 0x1630)) + " named contexts");
        }
        // The game clock of a frame for a take without the clock dump: the base context's stamp (+0x80 after a change) of the nearest change before,
        // plus the frames' dt since (before the first change: the first stamp less the frames' dt).
        std::map<uint64_t, double> rebuiltClock;
        {
            const auto blends = rec.calls("ccm_blend");
            std::vector<std::pair<uint64_t, double>> stamps;
            for (const auto& c : blends) {
                const double before = ts::at<double>(c.pre_dump("self"), cc::kBlenderBaseClock), after = ts::at<double>(c.post_dump("self"), cc::kBlenderBaseClock);
                if (before != after && (stamps.empty() || stamps.back().first != c.frame)) stamps.push_back({c.frame, after});
            }
            if (!stamps.empty() && !blends.empty()) {
                double clock = stamps[0].second;
                rebuiltClock[stamps[0].first] = clock;
                for (uint64_t f = stamps[0].first; f > blends.front().frame; f--) rebuiltClock[f - 1] = clock = clock - rec.frame(f).dt_f64();
                size_t next = 1;
                clock = stamps[0].second;
                for (uint64_t f = stamps[0].first + 1; f <= blends.back().frame; f++) {
                    clock = clock + rec.frame(f).dt_f64();
                    if (next < stamps.size() && stamps[next].first == f) clock = stamps[next++].second;
                    rebuiltClock[f] = clock;
                }
            }
        }
        const auto clockOf = [&](uint64_t frame, const std::span<const uint8_t>* changed) {
            if (changed) return ts::at<double>(*changed, cc::kBlenderBaseClock);
            const auto it = rebuiltClock.find(frame);
            return it == rebuiltClock.end() ? 0.0 : it->second;
        };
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
            // The update whole.
            {
                ++wholes;
                cc::UpdateInput in;
                in.active = post[cc::kBlenderActive] != 0, in.dt = dt;
                in.frame = uint32_t(int64_t(c.frame) + frameOffset);
                // The blender's requestor: the one the base layer of a part holds after (the update's own puts are the base layer's).
                for (const auto& [at, part] : {std::pair{cc::kChPivot, &cc::kPivotPart}, std::pair{cc::kChFov, &cc::kNumberPart}, std::pair{cc::kChPitchLimits, &cc::kPitchLimitsPart},
                                               std::pair{cc::kChDynamicPitch, &cc::kNumberPart}, std::pair{cc::kChCollisionSource, &cc::kCollisionSourcePart}, std::pair{cc::kChDistance, &cc::kNumberPart}}) {
                    const size_t asked = at + cc::ChannelAsked(part->size, 0);
                    if (in.requestor == 0 && post[asked + part->modified]) in.requestor = ts::at<uint32_t>(post, asked + part->requestor);
                }
                std::vector<double> frameTimes = {rec.frame(c.frame).dt_f64(), double(dt)};
                const double rebuilt = clockOf(c.frame, ts::at<double>(post, cc::kBlenderBaseClock) != ts::at<double>(pre, cc::kBlenderBaseClock) ? &post : nullptr);
                in.clock = rebuilt;
                if (haveClock) {
                    const auto clock = c.pre_dump("clock");
                    in.timeScale = ts::at<double>(clock, 0), in.clock = ts::at<double>(clock, 0x40);
                    frameTimesSame += ts::at<double>(clock, 0x48) == frameTimes[0], clocksSame += in.clock == rebuilt, scaled += in.timeScale != 1.0;
                    frameTimes = {ts::at<double>(clock, 0x48)};
                    if (haveFrame) {
                        framesSame += ts::at<uint32_t>(clock, 0x54) == in.frame;
                        in.frame = ts::at<uint32_t>(clock, 0x54);
                    }
                }
                // The hero's state: the four flags the update asked for; without the hook one of four states.
                struct Hero {
                    bool flag2, flag8, flag400, flag200;
                    float y;
                };
                std::vector<Hero> heroes;
                if (!in.active) {
                    heroes = {{}};
                } else if (haveFlags) {
                    Hero h{};
                    int asked = 0;
                    for (auto it = std::lower_bound(flagCalls.begin(), flagCalls.end(), FlagCall{c.pre->qpc, 0, false}, [](const FlagCall& a, const FlagCall& b) { return a.qpc < b.qpc; });
                         it != flagCalls.end() && it->qpc < c.post->qpc; ++it) {
                        ++asked;
                        (it->flag == 2 ? h.flag2 : it->flag == 8 ? h.flag8 : it->flag == 0x400 ? h.flag400 : h.flag200) = it->answer;
                    }
                    flagsAsked[asked == 4 ? 1 : asked == 0 ? 0 : 2]++;
                    heroes = {h};
                    if (h.flag8 && !h.flag2 && !h.flag400 && !h.flag200) heroes.push_back(h), heroes.back().y = -1.0f;
                } else {
                    heroes = {{false, false, false, false, 0.0f}, {true, false, false, false, 0.0f}, {false, false, true, false, 0.0f}, {false, false, false, true, 0.0f}};
                }
                // The mover: before the vf13 that follows the update in its frame; after the last solve before the update; before the first of
                // either an empty one with the held distance the second context shows after.
                std::vector<const uint8_t*> moversNow;
                {
                    const auto after = std::upper_bound(moversAfter.begin(), moversAfter.end(), MoverAt{c.post->qpc, 0, {}}, [](const MoverAt& a, const MoverAt& b) { return a.qpc < b.qpc; });
                    if (after != moversAfter.end() && after->frame == c.frame) moversNow.push_back(after->image.data());
                    const auto before = std::upper_bound(moversBefore.begin(), moversBefore.end(), MoverAt{c.pre->qpc, 0, {}}, [](const MoverAt& a, const MoverAt& b) { return a.qpc < b.qpc; });
                    if (before != moversBefore.begin()) moversNow.push_back(std::prev(before)->image.data());
                    if (moversNow.empty()) {
                        std::memset(noMover, 0, sizeof noMover);
                        const float held = ts::at<float>(post, cc::kBlenderSet + cc::kCtxDistance + 0x28);
                        std::memcpy(noMover + 0x55c, &held, 4);
                        moversNow.push_back(noMover);
                        ++heldSearched;
                    }
                }
                const float after = ts::at<float>(post, cc::kBlenderCeiling), before = ts::at<float>(pre, cc::kBlenderCeiling);
                std::vector<std::pair<bool, float>> probes = {{false, 0.0f}, {true, 3.0f}};
                {
                    const float unscaledNow = float(frameTimes[0]);
                    const float gain = ts::at<float>(config, after > before ? cc::kCfgCeilingGainIn : cc::kCfgCeilingGainOut), f = msm2::crt_expf(gain * unscaledNow);
                    const float d = 5.0f - 2.0f * ((after - f * before) / (1.0f - f));
                    for (int ulps = -24; ulps <= 24; ulps++) probes.push_back({true, __builtin_bit_cast(float, __builtin_bit_cast(uint32_t, d) + uint32_t(ulps))});
                }
                // The joint's height: one that gives the HeightOfJoint a layer fading in or held shows after (its lerp is `from` + (max(height, 1) -
                // `from`) weight: the inverse, 64 ulps either side); else the blended one after; else no joint.
                std::vector<float> heights;
                for (int layer = 4; layer >= 0 && heights.empty(); layer--) {
                    const size_t v = cc::kCollisionSourcePart.size, ch = cc::kChCollisionSource;
                    const size_t fade = ch + cc::ChannelFade(v, layer), from = ch + cc::ChannelFrom(v, layer);
                    if (!post[ch + cc::ChannelAsked(v, layer) + 0x40] || !(ts::at<float>(post, fade + cc::kFadeTarget) >= 1.0f)) continue;
                    const float weight = ts::at<float>(post, fade + cc::kFadeWeight), now = ts::at<float>(post, ch + cc::ChannelNow(v, layer) + 0x48);
                    const float start = 0.0f <= ts::at<float>(post, from + 0x48) ? ts::at<float>(post, from + 0x48) : ts::at<float>(post, from + 0x28);
                    const float guess = (now - start) / weight + start;
                    for (int ulps = 0; ulps <= 64 && heights.empty(); ulps++)
                        for (int sign : {1, -1}) {
                            const float y = __builtin_bit_cast(float, __builtin_bit_cast(uint32_t, guess) + uint32_t(sign * ulps));
                            const float got = float((msm2::fmax_sse(msm2::sf(y), msm2::sf(1.0f)) - start) * weight + start);
                            if (heights.empty() && Same(&got, &now, 4)) heights.push_back(y);
                        }
                }
                heights.push_back(ts::at<float>(post, cc::kBlenderResult + cc::kCtxCollisionSource + 0x48));
                bool same = false;
                size_t first = 0;
                int tries = 0;
                // One run of the update with one answer for each searched input.
                const auto run = [&](const Hero& hero, const uint8_t* mover, double frameTime, size_t jc, int scene, size_t probe, int* asked, int* joints) {
                    std::vector<uint8_t> image(pre.begin(), pre.end());
                    world.image = image.data(), world.post = post.data(), world.scenesAsked = 0, world.jointsAsked = 0, world.scene = scene;
                    world.haveJoint = jc < heights.size(), world.jointHeight = world.haveJoint ? heights[jc] : 0.0f;
                    cc::UpdateInput now = in;
                    now.mover = mover, now.frameTime = frameTime;
                    now.flag2 = hero.flag2, now.flag8 = hero.flag8, now.flag400 = hero.flag400, now.flag200 = hero.flag200, now.stateY = hero.y;
                    now.ceiling = probes[probe].first, now.ceilingDistance = probes[probe].second;
                    cc::BlenderUpdate(image.data(), cfg, now, world);
                    *asked = world.scenesAsked, *joints = world.jointsAsked;
                    const bool ok = Same(image.data(), post.data(), cc::kBlenderSize);
                    if (!ok && tries == 0)
                        for (first = 0; image[first] == post[first];) first++;
                    ++tries;
                    return ok;
                };
                size_t heroUsed = 0, moverUsed = 0, timeUsed = 0;
                // The whole product only while few updates have failed: a take that does not replay must not take minutes to say so.
                const bool wide = wholes - wholeSame < 24;
                for (size_t h = 0; h < heroes.size() && !same; h++)
                    for (size_t m = 0; m < moversNow.size() && !same; m++)
                        for (size_t t = 0; t < frameTimes.size() && !same; t++) {
                            for (size_t jc = 0; jc <= heights.size() && !same; jc++) {
                                int asked = 0, joints = 0;
                                for (int scene = 0; scene < 4 && !same; scene++) {
                                    for (size_t k = 0; k < (in.active ? probes.size() : 1) && !same; k++) same = run(heroes[h], moversNow[m], frameTimes[t], jc, scene, k, &asked, &joints);
                                    if (same && asked) scenes[scene]++;
                                    if (!asked) break;
                                }
                                if (same && joints) jointKinds[jc >= heights.size() ? 2 : jc + 1 < heights.size() ? 0 : 1]++;
                                if (!joints) break;
                            }
                            if (same) heroUsed = h, moverUsed = m, timeUsed = t;
                            if (!wide) h = heroes.size(), m = moversNow.size(), t = frameTimes.size();
                        }
                wholeSame += same;
                if (same) {
                    heroSearched += heroUsed != 0, moverSecond += moverUsed != 0, wholeDt += timeUsed != 0;
                    wholeActive += in.active;
                    baseChanges += ts::at<uint32_t>(post, cc::kBlenderBase) != ts::at<uint32_t>(pre, cc::kBlenderBase);
                    bool started = false;
                    for (const auto& [at, v] : {std::pair{cc::kChPivot, size_t(0x70)}, std::pair{cc::kChCollisionSource, size_t(0x60)}, std::pair{cc::kChFov, size_t(0x40)}, std::pair{cc::kChDistance, size_t(0x40)},
                                                std::pair{cc::kChPitchLimits, size_t(0x50)}, std::pair{cc::kChDynamicPitch, size_t(0x40)}, std::pair{cc::kChBoomWhole, cc::kBoomSize}, std::pair{cc::kChZoomWhole, cc::kZoomSize}})
                        started = started || !Same(pre.data() + at + cc::ChannelStamp(v, 0), post.data() + at + cc::ChannelStamp(v, 0), 20) || pre[at + cc::ChannelWaiting(v)] != 0;
                    putsStarted += started;
                }
                boomSet += post[cc::kBlenderSet + cc::kCtxBoom - 8] != 0, framingOn += post[cc::kBlenderSide] != 0;
                if (!same && wholeShown++ < 6)
                    std::printf("   frame %llu: the update differs first at blender +0x%zx (active %d, dt %.6f, base %08x -> %08x)\n", (unsigned long long)c.frame, first, int(in.active), dt, ts::at<uint32_t>(pre, cc::kBlenderBase),
                                ts::at<uint32_t>(post, cc::kBlenderBase));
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
        Check(wholes > 1000 && wholeSame == wholes,
              session + " 0x9d2360, the update whole: the blender's 0x8ed8 bytes after every update (" + std::to_string(wholeSame) + " of " + std::to_string(wholes) + "; active on " + std::to_string(wholeActive) +
                  ", the base context changed on " + std::to_string(baseChanges) + ", a put waited or a layer was put on on " + std::to_string(putsStarted) + "; the second context's BoomMod modified on " + std::to_string(boomSet) +
                  ", a framing side held on " + std::to_string(framingOn) + ")");
        std::printf("      read: the clocks %s (the frame time is the recording's frame dt on %d, the rebuilt game clock the dumped one on %d, the time scale not 1 on %d), the frame number %s (the offset %s gives it on %d), the "
                    "hero's flags %s (asked for four times / not at all / otherwise on %d/%d/%d active updates), the config %s\n",
                    haveClock ? "yes" : "no", frameTimesSame, clocksSame, scaled, haveFrame ? "yes" : "no", haveOffset ? std::to_string(frameOffset).c_str() : "not found", framesSame, haveFlags ? "yes" : "no", flagsAsked[1],
                    flagsAsked[0], flagsAsked[2], "the install's");
        std::printf("      searched: the hero's state (not the first answer on %d), the mover (after the last solve rather than before the next vf13 on %d; not yet seen on %d), the frame time (dt on %d), BoomMix's scene "
                    "(side kept / 1 / 2 / retry %d/%d/%d/%d), the hero's joint height (by a layer's HeightOfJoint after / the blended one after / no joint %d/%d/%d); a named context asked for %d times\n",
                    heroSearched, moverSecond, heldSearched, wholeDt, scenes[0], scenes[1], scenes[2], scenes[3], jointKinds[0], jointKinds[1], jointKinds[2], world.namedAsked);
        // The put on its own: the blender after each ccm_put call from the blender before, the context and the arguments. The hero's handle (it
        // gives a put without a priority 4 or 2) is in no dump: the requestor, or another.
        if (rec.hook_by_name("ccm_put")) {
            int puts = 0, putSame = 0, heroRead = 0, byLayer[5] = {}, takeOffs = 0, every = 0, left = 0, shown = 0, ofConfig = 0, ofConfigSame = 0;
            for (const auto& c : rec.calls("ccm_put")) {
                const auto pre = c.pre_dump("self"), post = c.post_dump("self"), ctx = c.pre_dump("ctx"), stk = c.pre_dump("stk");
                const ts::Regs& regs = c.pre_regs();
                const cc::ContextRequest request{ctx.data(), uint32_t(regs.r8), int32_t(regs.r9), ts::at<int32_t>(stk, 0), ts::at<uint32_t>(stk, 8), stk[0x10] != 0, stk[0x18] != 0, stk[0x20] != 0, stk[0x28] != 0};
                bool same[2];
                size_t first = 0;
                for (int own = 0; own < 2; own++) {
                    std::vector<uint8_t> image(pre.begin(), pre.end());
                    world.image = image.data(), world.post = post.data();
                    cc::ContextPut(image.data(), request, own ? request.requestor : request.requestor + 1, world);
                    same[own] = Same(image.data(), post.data(), cc::kBlenderSize);
                    if (!same[own] && own == 0)
                        for (first = 0; image[first] == post[first];) first++;
                }
                // A put of one of the config's contexts (by its name): the install's context is the one put, by field.
                if (const uint8_t* mine = request.name ? cc::FindContext(pre.data(), cfg, request.name, false, world) : nullptr) ++ofConfig, ofConfigSame += ContextDiffers(mine, ctx.data()) == 0;
                ++puts, putSame += same[0] || same[1], heroRead += same[0] != same[1], takeOffs += request.takeOff, every += request.every || ts::at<uint32_t>(ctx, cc::kCtxModifyType) == 3;
                if (request.layer >= 0 && request.layer < 5) byLayer[request.layer]++;
                left += !Same(pre.data(), post.data(), cc::kBlenderSize);
                if (!(same[0] || same[1]) && shown++ < 6) std::printf("   frame %llu: the put differs first at blender +0x%zx (layer %d, name %08x)\n", (unsigned long long)c.frame, first, request.layer, request.name);
            }
            Check(puts > 0 && putSame == puts, session + " 0x9cc9f0, the put on its own: the blender after every put (" + std::to_string(putSame) + " of " + std::to_string(puts) + "; on layer 0 .. 4: " + std::to_string(byLayer[0]) + "/" +
                                                   std::to_string(byLayer[1]) + "/" + std::to_string(byLayer[2]) + "/" + std::to_string(byLayer[3]) + "/" + std::to_string(byLayer[4]) + "; with the take-off argument " +
                                                   std::to_string(takeOffs) + ", taking every part off " + std::to_string(every) + "; the blender changed on " + std::to_string(left) + "; the hero's handle read on " +
                                                   std::to_string(heroRead) + "; the context is one of the config's by its name on " + std::to_string(ofConfig) + ", the install's by field on " + std::to_string(ofConfigSame) + ")");
        }
        // The lookup on its own: the context each ccm_find call returned, by its place (in the blender, in the config) and its 0x320 bytes. The
        // blender's image is the last one a hook dumped before the call (the contexts put on by name are all the lookup reads of it).
        if (rec.hook_by_name("ccm_find") && haveConfig) {
            std::vector<std::pair<uint64_t, std::span<const uint8_t>>> images;
            std::span<const uint8_t> configDump;
            for (const auto& c : rec.calls("ccm_blend")) {
                images.push_back({c.pre->qpc, c.pre_dump("self")}), images.push_back({c.post->qpc, c.post_dump("self")});
                if (configDump.empty()) configDump = c.pre_dump("cfg");
            }
            for (const auto& c : rec.calls("ccm_put")) images.push_back({c.pre->qpc, c.pre_dump("self")}), images.push_back({c.post->qpc, c.post_dump("self")});
            std::sort(images.begin(), images.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
            int finds = 0, findSame = 0, none = 0, inBlender = 0, inConfig = 0, named = 0, namedSame = 0, bytesSame = 0, found = 0;
            for (const auto& c : rec.calls("ccm_find")) {
                const auto at = std::upper_bound(images.begin(), images.end(), c.pre->qpc, [](uint64_t q, const auto& a) { return q < a.first; });
                if (at == images.begin()) continue;
                const std::span<const uint8_t> image = std::prev(at)->second;
                const uint64_t blenderAt = c.pre_regs().rcx, configAt = ts::at<uint64_t>(image, 0x50), theirs = c.post_regs().rax;
                const uint8_t* mine = cc::FindContext(image.data(), configDump.data(), uint32_t(c.pre_regs().rdx), (c.pre_regs().r8 & 0xff) != 0, world);
                const auto bytes = Maybe(c, true, "ctx");
                ++finds;
                // A named context of the config lies outside the blender and the config's image: the world's answer (the install's), by field.
                if (mine >= loaded.named.data() && mine < loaded.named.data() + loaded.named.size()) {
                    ++named, namedSame += theirs != 0 && !bytes.empty() && ContextDiffers(mine, bytes.data()) == 0;
                    continue;
                }
                uint64_t mineAt = 0;
                if (mine >= image.data() && mine < image.data() + image.size()) mineAt = blenderAt + uint64_t(mine - image.data()), ++inBlender;
                else if (mine) mineAt = configAt + uint64_t(mine - configDump.data()), ++inConfig;
                else ++none;
                findSame += mineAt == theirs;
                if (mine && !bytes.empty()) ++found, bytesSame += Same(mine, bytes.data(), cc::kContextSize);
            }
            Check(finds > 0 && findSame + named == finds && bytesSame == found && namedSame == named,
                  session + " 0x9c93b0, the lookup on its own: the context's place after every call (" + std::to_string(findSame) + " of " + std::to_string(finds - named) + "; none / put on by name / a base context " +
                      std::to_string(none) + "/" + std::to_string(inBlender) + "/" + std::to_string(inConfig) + ") and its bytes (" + std::to_string(bytesSame) + " of " + std::to_string(found) +
                      "); the config's named contexts: the install's one of the name, by field (" + std::to_string(namedSame) + " of " + std::to_string(named) + ")");
        }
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
