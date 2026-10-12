// The GTA clip adapter (GraphSwingAnim::current) on tag-keyed and variant clip groups: the baked variant it plays must
// hold the clip the ported graph resolved (0x28f70b0) for the instance's group node.
//   tags:     Dodge_Jump, Dodge_Jump_Land, Dodge_Air, Dodge_ToWall (kDirection, set as the dodge processors set it:
//             0x28ce990, the graph's SetTag) and Trick_Fail_Fall, Trick_Fail_Ground (kAirTrickDirection, through TrickAnim::setClipVar,
//             HostAirTrick's 0x12c3a20): for every entry's tag value and for the tag unset, a request of the class plays
//             the baked variant whose pick is the graph's resolved clip, a variant of the entry with that value (unset,
//             or 0x12c3a20's 0x09c66779 for a trick past 7: the group's default entry).
//   variants: Web_Swing_Jump requested 12 times: each plays the baked variant of the clip the graph picked, and the
//             picks are not all the same.
//   checkBaked: every baked class's resolvable clip pick sets (GraphSwingAnim::checkBaked, run at plugin init) have
//             a baked variant.
//   stale:    Air_Sling (a 1-D blend on Direction_Yaw over five directions, each a group keyed by kFallMode) with the
//             yaw on one side under one fall mode, then on the other side under another: the direction the blend
//             left keeps the first fall mode's clip, and the variant played is the one of the clips the blend reaches
//             (live play, 2026-10-05: "air_sling has no baked variant for its resolved clips").
//   own animset: Fastfall_Land_Roll under kSpeed Idle plays the clip its group's own animset gives the variant key.
// Usage: cliptags_host <data/anim/graph>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>
#include <stdexcept>
#include <string>

#include "msm2/animgraph.h"
#include "swing_anim_graph.h"

using namespace msm2host;
namespace ag = msm2::animgraph;

namespace {

constexpr uint32_t kDirection = 0x04548da6, kAirTrickDirection = 0xfb7ab66d;
constexpr float kDt = 1.0f / 30.0f;

void check(bool ok, const std::string& what) {
    if (!ok) throw std::runtime_error(what);
}

std::string hex(uint32_t v) {
    char b[12];
    std::snprintf(b, sizeof b, "%08x", v);
    return b;
}

struct Played {
    uint32_t group, clip;  // the class's group key and the clip the graph resolved for it
    std::string name;      // the baked clip current() plays
};

// The class's one group node's resolved clip, checked against the baked variant current() plays.
Played played(GraphSwingAnim& anim, uint32_t cls, const std::string& what) {
    const ClipPlay c = anim.current();
    const ag::Instance* in = anim.hero().Current(0);
    check(in && in->cls->hash() == cls, what + ": class " + hex(cls) + " is not current");
    Played p{0, 0, c.clips[0]};
    for (size_t w = 0; w < in->clipOf.size(); ++w) {
        const ag::ClipDef* clip = in->clipOf[w];
        uint32_t key;
        std::memcpy(&key, in->blob.data() + w * 4 + 0x2c, 4);
        if (!clip || key == clip->id) continue;  // no clip, or a plain clip node
        check(!p.group, what + ": more than one group node resolved");
        p.group = key, p.clip = clip->id;
    }
    check(p.group != 0, what + ": no group node resolved");
    const auto& picks = anim.bakedPicks(cls, c.variant);
    const auto pick = std::find_if(picks.begin(), picks.end(), [&](const auto& g) { return g.first == p.group; });
    check(pick != picks.end() && pick->second == p.clip,
          what + ": " + p.name + " was baked with another clip than the graph's " + hex(p.clip));
    return p;
}

void tags(GraphSwingAnim& anim, const char* name, uint32_t cls, uint32_t key) {
    auto play = [&](uint32_t value) {  // value 0: the tag unset (0x28f3b50 removes it)
        anim.reset();
        if (key == kAirTrickDirection) anim.setClipVar(value);
        else anim.tag(key, value);
        check(anim.request(cls) != 0, std::string(name) + ": request");
        anim.frameStart(kDt);
        return played(anim, cls, std::string(name) + " " + hex(key) + "=" + hex(value));
    };
    const ag::ClipDef& group = anim.hero().data().clips.at(play(0).group);
    std::set<uint32_t> values;
    for (const auto& e : group.group)
        for (const auto& [k, v] : e.tags)
            if (k == key && v != ag::kTagAny) values.insert(v);
    check(!values.empty(), std::string(name) + ": its group has no entry keyed by " + hex(key));
    values.insert(0);
    if (key == kAirTrickDirection) values.insert(0x09c66779);  // 0x12c3a20's value for a trick past 7: no entry
    for (uint32_t value : values) {
        const Played p = play(value);
        size_t entry = std::min<size_t>(group.defaultEntry, group.group.size() - 1);
        for (size_t e = 0; value && e < group.group.size(); e++)
            for (const auto& [k, v] : group.group[e].tags)
                if (k == key && v == value) entry = e;
        const auto& vs = group.group[entry].variants;
        check(std::find(vs.begin(), vs.end(), p.clip) != vs.end(),
              std::string(name) + ": clip " + hex(p.clip) + " is not a variant of entry " + std::to_string(entry));
        std::printf("  %s %s=%s: entry %zu clip %08x %s\n", name, hex(key).c_str(), hex(value).c_str(), entry, p.clip,
                    p.name.c_str());
    }
    std::printf("%s: %zu tag values, each plays the graph's clip\n", name, values.size());
}

void variants(GraphSwingAnim& anim) {
    constexpr uint32_t kWebSwingJump = 0x6b092d6d;
    anim.reset();
    std::set<uint32_t> picks;
    for (int i = 0; i < 12; i++) {
        anim.request(kWebSwingJump);
        anim.frameStart(kDt);
        picks.insert(played(anim, kWebSwingJump, "Web_Swing_Jump request " + std::to_string(i)).clip);
    }
    check(picks.size() > 1, "Web_Swing_Jump: 12 requests played one variant");
    std::printf("Web_Swing_Jump: 12 requests, %zu variants, each the graph's pick\n", picks.size());
}

void stale(GraphSwingAnim& anim) {
    constexpr uint32_t kAirSling = 0x078a6128, kDirectionYaw = 0x14c28d6c, kFallMode = 0xcf48f8a7;
    anim.reset();
    anim.tag(kFallMode, 0x46a67755);
    anim.graph().SetVar(kDirectionYaw, 0.9f);
    check(anim.request(kAirSling) != 0, "Air_Sling: request");
    anim.frameStart(kDt);
    const uint32_t first = anim.current().variant;
    anim.tag(kFallMode, 0xc2b934e1);  // kAirPose
    anim.graph().SetVar(kDirectionYaw, 0.3f);
    anim.frameStart(kDt);
    const ClipPlay c = anim.current();
    check(c.variant != first, "Air_Sling: the fall mode did not change the variant");
    const ag::Instance* in = anim.hero().Current(0);
    const auto& picks = anim.bakedPicks(kAirSling, c.variant);
    size_t reached = 0, kept = 0;
    for (size_t w = 0; w < in->clipOf.size(); ++w) {
        const ag::ClipDef* clip = in->clipOf[w];
        if (!clip) continue;
        uint32_t key;
        std::memcpy(&key, in->blob.data() + w * 4 + 0x2c, 4);
        const auto pick = std::find_if(picks.begin(), picks.end(), [&](const auto& g) { return g.first == key; });
        check(pick != picks.end(), "Air_Sling: group " + hex(key) + " is not in the baked variant");
        if (in->Reached(w)) {
            ++reached;
            check(pick->second == clip->id, "Air_Sling: a reached node's clip " + hex(clip->id) + " is not the variant's");
        } else {
            kept += pick->second != clip->id;
        }
    }
    check(reached == 4 && kept == 4, "Air_Sling: want 4 reached nodes and 4 keeping the first fall mode's clip, got " +
                                         std::to_string(reached) + " and " + std::to_string(kept));
    std::printf("Air_Sling: %zu reached nodes play %s, %zu nodes keep the other fall mode's clip\n", reached,
                c.clips[0].c_str(), kept);
}

// A group's variants are keys of the group's own animset (0x28f70b0 searches the table it found the group in). Fastfall_Land_Roll's group is
// spiderman_base's; its kSpeedIdle entry's key 0x2fb0f6a5 is there fastfall_roll_tocrouch_spiderman of animations\traversal (34 frames), while
// spiderman_traversal, earlier in the actor's list, gives the same key the clip of that name in animations (40 frames). MSM2 plays the 34-frame one:
// the instance dumps of testset/peter_slingshot, peter_charge_jump and web_wings hold its asset id at node +0x50.
void ownAnimset(GraphSwingAnim& anim) {
    constexpr uint32_t kSpeed = 0xe2e03384, kSpeedIdle = 0x093ecf2a, kFastfallLandRoll = 0x41553f1f;
    anim.reset();
    anim.tag(kSpeed, kSpeedIdle);
    check(anim.request(kFastfallLandRoll) != 0, "Fastfall_Land_Roll: request");
    anim.frameStart(kDt);
    const Played p = played(anim, kFastfallLandRoll, "Fastfall_Land_Roll kSpeedIdle");
    const ag::ClipDef& clip = anim.hero().data().clips.at(p.clip);
    check(clip.asset == 0x9fd9e225e65d5993ull && clip.frames == 34,
          "Fastfall_Land_Roll kSpeedIdle: not the group's own animset's clip (" + std::to_string(clip.frames) + " frames)");
    std::printf("Fastfall_Land_Roll kSpeedIdle: %s, %u frames, %.4f s (the group's own animset's clip)\n", p.name.c_str(), clip.frames,
                double(clip.duration));
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 2) {
        std::fprintf(stderr, "usage: cliptags_host <data/anim/graph>\n");
        return 2;
    }
    try {
        GraphSwingAnim anim(argv[1], std::string(std::getenv("HOME")) + "/Games/MSM2", "peter");
        const auto [classes, sets] = anim.checkBaked();
        std::printf("checkBaked: %zu classes, %zu resolvable clip pick sets, each baked\n", classes, sets);
        tags(anim, "Dodge_Jump", 0xbd65b0dd, kDirection);
        tags(anim, "Dodge_Jump_Land", 0xe055d1ac, kDirection);
        tags(anim, "Dodge_Air", 0xbf687ec9, kDirection);
        tags(anim, "Dodge_ToWall", 0xe3458129, kDirection);
        tags(anim, "Trick_Fail_Fall", 0xaeed5231, kAirTrickDirection);
        tags(anim, "Trick_Fail_Ground", 0x1fc77309, kAirTrickDirection);
        variants(anim);
        stale(anim);
        ownAnimset(anim);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "cliptags_host: %s\n", e.what());
        return 1;
    }
    return 0;
}
