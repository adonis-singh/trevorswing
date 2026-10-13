// AnimDriver (the GTA clip player, gta/plugin/src/msm2host/anim.cpp) against the hero graph's own layer blend, on a
// recording ClipSink: the clips' weights on GTA's three priorities must be each layer-0 instance's share of the graph's
// layer pose (0x28d5050 entry weights) split by its grid weights, each priority at its instance's phase.
//   crossfade: Fall_Cycle, then Fall_Land requested (word 14 0.25 s): one task, cut in, from the request's first
//              advance; the outgoing Fall_Cycle's priority follows its still clocked phase; Fall_Land's share is
//              k dt / 0.25 on the k-th frame, and the task is never restarted until Fall_Cycle is gone.
//   cut:       Land, then Stand_Jump (word 14 0, no Land transition entry): the next frame holds Stand_Jump alone at 1.
//   entry:     MSM2 mode's first frame starts no task; the second blends in over GTA's pose for Idle's blend time;
//              Stand_Jump requested on the next frame starts its task over at least what is left of that.
//   fire:      the aim hold Dual_Aim_Full with the web shooter's fire animations requested on its graph (layers 4 and 3, additive): the
//              baked overlay clip (fire_overlay.h) is on a top priority through the bone mask of its hand, at the instance's phase and
//              weight on every frame, the base keeps the priorities left (two overlays: one base clip), an overlay that ends leaves
//              the base alone again.
// Usage: animdriver_host <data/anim/graph>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <string>
#include <vector>

#include "anim.h"
#include "swing_anim_graph.h"

using namespace msm2host;
namespace ag = msm2::animgraph;

namespace {

constexpr float kDt = 1.0f / 30.0f;

void check(bool ok, const std::string& what) {
    if (!ok) throw std::runtime_error(what);
}

struct Sink final : ClipSink {
    std::string clips[3];
    float weights[3] = {}, phases[3] = {}, layers[3] = {};
    uint32_t filters[3] = {}, pending[3] = {};
    int starts = 0;
    float lastBlend = -1.0f;
    void play(const char*, const char*, float, float, int, float) override { throw std::logic_error("one-shot"); }
    void playBlend(const std::string (&)[3], const std::string (&c)[3], const float (&w)[3], const float (&p)[3],
                   float blendIn, float, int) override {
        for (int i = 0; i < 3; i++) clips[i] = c[i], weights[i] = w[i], phases[i] = p[i], filters[i] = pending[i], pending[i] = 0;
        lastBlend = blendIn;
        ++starts;
    }
    void setFilters(const uint32_t (&f)[3]) override { std::copy(f, f + 3, pending); }
    void setWeights(const float (&w)[3]) override { std::copy(w, w + 3, weights); }
    void setLayers(const float (&l)[3]) override { std::copy(l, l + 3, layers); }
    void setTimes(const float (&p)[3]) override { std::copy(p, p + 3, phases); }
    void setRate(float) override {}
    void stop(float) override {}
    bool load(const char*) override { return true; }
    // The weight and phase of the priorities holding clips named prefix*.
    float weight(const std::string& prefix) const {
        float w = 0;
        for (int i = 0; i < 3; i++) w += clips[i].rfind(prefix, 0) == 0 ? weights[i] : 0.0f;
        return w;
    }
    float phase(const std::string& prefix) const {
        for (int i = 0; i < 3; i++)
            if (clips[i].rfind(prefix, 0) == 0 && weights[i] > 0) return phases[i];
        return -1.0f;
    }
};

void crossfade(const char* graph) {
    constexpr uint32_t kFallCycle = 0x2eb2f752, kFallLand = 0xf7d9c7f9;
    GraphSwingAnim anim(graph, std::string(std::getenv("HOME")) + "/Games/MSM2", "peter");
    Sink sink;
    AnimDriver driver(sink);
    const AnimState fall{Move::Fall, 0.0f, false, false};
    anim.heroGraph().Request(kFallCycle, -1.0f);
    for (int f = 0; f < 10; f++) {
        anim.frameStart(kDt);
        driver.update(fall, anim, kDt);
    }
    check(sink.weight("fall_cycle") == 1.0f, "Fall_Cycle alone");
    const int starts = sink.starts;
    anim.heroGraph().Request(kFallLand, -1.0f);
    const float blend = anim.hero().Current(0)->blendSecs;
    check(std::fabs(blend - 0.25f) < 1e-6f, "Fall_Land blends in over its word 14");
    int frames = 0;
    for (int k = 1; anim.hero().Layer(0).size() > 1; k++) {
        anim.frameStart(kDt);
        driver.update(fall, anim, kDt);
        const auto& list = anim.hero().Layer(0);
        const float want = anim.layer().back().weight, got = sink.weight("fall_land");
        char m[160];
        std::snprintf(m, sizeof m, "frame %d: Fall_Land share %.5f, graph %.5f (k dt / T %.5f)", k, got, want, k * kDt / blend);
        check(std::fabs(got - want) < 1e-5f && std::fabs(got + sink.weight("fall_cycle") - 1.0f) < 1e-5f, m);
        if (list.size() > 1)
            check(std::fabs(sink.phase("fall_cycle") - list.front()->phase) < 1e-6f, "Fall_Cycle at its clocked phase");
        check(std::fabs(sink.phase("fall_land") - list.back()->phase) < 1e-6f, "Fall_Land at its phase");
        std::printf("  crossfade %d: fall_land %.4f fall_cycle %.4f (phase %.4f)\n", k, got, sink.weight("fall_cycle"),
                    sink.phase("fall_cycle"));
        ++frames;
        check(k < 30, "crossfade did not end");
    }
    anim.frameStart(kDt);
    driver.update(fall, anim, kDt);
    check(sink.starts == starts + 1 && sink.lastBlend == 0.0f, "one task, cut in, for the whole crossfade");
    check(sink.weight("fall_land") == 1.0f, "Fall_Land alone after the crossfade");
    std::printf("crossfade: Fall_Cycle -> Fall_Land over %d frames, each at the graph's share\n", frames);
}

void cut(const char* graph) {
    constexpr uint32_t kLand = 0x98901568, kStandJump = 0x40a66ef2;
    GraphSwingAnim anim(graph, std::string(std::getenv("HOME")) + "/Games/MSM2", "peter");
    Sink sink;
    AnimDriver driver(sink);
    const AnimState jump{Move::Jump, 0.0f, false, false};
    anim.heroGraph().Request(kLand, -1.0f);
    for (int f = 0; f < 10; f++) {  // past the entry blend
        anim.frameStart(kDt);
        driver.update(jump, anim, kDt);
    }
    check(sink.weight("land") == 1.0f, "Land alone");
    anim.heroGraph().Request(kStandJump, -1.0f);
    anim.frameStart(kDt);
    driver.update(jump, anim, kDt);
    check(sink.weight("stand_jump") == 1.0f && sink.lastBlend == 0.0f, "Stand_Jump cuts in at 1");
    std::printf("cut: Land -> Stand_Jump at 1 on the request's first frame\n");
}

void entry(const char* graph) {
    constexpr uint32_t kIdle = 0xecb475a5, kStandJump = 0x40a66ef2;
    GraphSwingAnim anim(graph, std::string(std::getenv("HOME")) + "/Games/MSM2", "peter");
    Sink sink;
    AnimDriver driver(sink);
    const AnimState ground{Move::Ground, 0.0f, false, false};
    anim.heroGraph().Request(kIdle, -1.0f);
    anim.frameStart(kDt);
    driver.update(ground, anim, kDt);
    check(sink.starts == 0, "MSM2 mode's first frame keeps GTA's pose");
    anim.frameStart(kDt);
    driver.update(ground, anim, kDt);
    const float idle = anim.hero().Current(0)->blendSecs;
    char m[128];
    std::snprintf(m, sizeof m, "the first task blends in over Idle's %.4f s: %.4f", idle, sink.lastBlend);
    check(sink.starts == 1 && idle > 0.0f && std::fabs(sink.lastBlend - idle) < 1e-6f, m);
    anim.heroGraph().Request(kStandJump, -1.0f);
    anim.frameStart(kDt);
    driver.update(ground, anim, kDt);
    std::snprintf(m, sizeof m, "Stand_Jump in the entry blends over at least what is left of it (%.4f): %.4f",
                  idle - kDt, sink.lastBlend);
    check(sink.starts == 2 && sink.lastBlend >= idle - kDt - 1e-5f, m);
    std::printf("entry: first frame GTA's pose, then Idle's %.2f s, a new task inside it %.4f s\n", idle, sink.lastBlend);
}

void fire(const char* graph) {
    constexpr uint32_t kDualAimFull = 0x21fdeac3, kAimHorizontal = 0xb9381d66, kAimVertical = 0x9de5bef1;
    GraphSwingAnim anim(graph, std::string(std::getenv("HOME")) + "/Games/MSM2", "peter");
    Sink sink;
    AnimDriver driver(sink);
    const AnimState ground{Move::Ground, 0.0f, false, false};
    const std::vector<std::string> dicts = anim.bakedDicts();
    check(std::find(dicts.begin(), dicts.end(), "trevorswing@fire") != dicts.end(), "the fire overlays' dictionary is loaded with the baked ones");
    anim.heroGraph().SetVar(kAimHorizontal, 0.5f);
    anim.heroGraph().SetVar(kAimVertical, 0.5f);
    anim.heroGraph().Request(kDualAimFull, -1.0f);
    for (int f = 0; f < 20; f++) {
        anim.frameStart(kDt);
        driver.update(ground, anim, kDt);
    }
    // The priority holding a clip with the bone mask, -1 without.
    auto overlay = [&](uint32_t mask) {
        for (int i = 0; i < 3; i++)
            if (sink.filters[i] == mask) return i;
        return -1;
    };
    check(overlay(kArmOnlyRight) < 0 && overlay(kArmOnlyLeft) < 0, "no overlay without a fire animation");
    check(sink.clips[0].rfind("dual_aim_full", 0) == 0, "the aim hold plays alone");
    const int starts = sink.starts;
    anim.heroGraph().Request(kFireRight, -1.0f);
    int frames = 0;
    for (int k = 1; k <= 30; k++) {
        anim.frameStart(kDt);
        driver.update(ground, anim, kDt);
        const auto& list = anim.hero().Layer(4);
        char m[200];
        check(list.size() == 1 && list.front()->cls->hash() == kFireRight, "Dual_Fire_Right is on layer 4");
        const int c = overlay(kArmOnlyRight);
        std::snprintf(m, sizeof m, "frame %d: no overlay on the right arm's mask (%s)", k, anim.fireWhy().c_str());
        check(c >= 0, m);
        std::snprintf(m, sizeof m, "frame %d: overlay clip %s", k, sink.clips[c].c_str());
        check(sink.clips[c].rfind("fr_d_", 0) == 0, m);
        const ag::Instance& in = *list.front();
        const float w = in.flags & (ag::kBlendIn | ag::kBlendOut | ag::kWeightHeld) ? in.weight : 1.0f;
        std::snprintf(m, sizeof m, "frame %d: overlay weight %.4f, graph %.4f", k, sink.layers[c], w);
        check(std::fabs(sink.layers[c] - w) < 1e-6f, m);
        std::snprintf(m, sizeof m, "frame %d: overlay phase %.4f, graph %.4f", k, sink.phases[c], in.phase);
        check(std::fabs(sink.phases[c] - std::min(in.phase, 1.0f)) < 1e-6f, m);
        check(sink.layers[0] == 1.0f && sink.clips[0].rfind("dual_aim_full", 0) == 0, "the base stays on the lowest priority");
        if (k <= 8 || k % 8 == 0)
            std::printf("  fire right %d: %s weight %.3f phase %.3f\n", k, sink.clips[c].c_str(), sink.layers[c], sink.phases[c]);
        ++frames;
    }
    check(sink.starts == starts + 1, "one task for the whole fire animation (the overlay's weight and phase are set per frame)");
    anim.heroGraph().Request(kFireLeft, -1.0f);
    for (int k = 0; k < 10; k++) {
        anim.frameStart(kDt);
        driver.update(ground, anim, kDt);
    }
    check(overlay(kArmOnlyRight) >= 0 && overlay(kArmOnlyLeft) >= 0, "both hands' overlays play");
    int base = 0;
    for (int i = 0; i < 3; i++) base += sink.filters[i] == 0 && sink.layers[i] > 0;
    check(base == 1, "two overlays leave the base one priority");
    // The right hand again while its old animation blends out: one overlay per hand, at the newest instance's weight.
    anim.heroGraph().Request(kFireRight, -1.0f);
    for (int k = 1; k <= 4; k++) {
        anim.frameStart(kDt);
        driver.update(ground, anim, kDt);
        const auto& list = anim.hero().Layer(4);
        const ag::Instance& in = *list.back();
        const int c = overlay(kArmOnlyRight);
        char m[160];
        std::snprintf(m, sizeof m, "frame %d of the second right tap: %zu instances, overlay weight %.4f, newest %.4f", k, list.size(),
                      c >= 0 ? sink.layers[c] : -1.0f, in.weight);
        check(c >= 0 && std::fabs(sink.layers[c] - in.weight) < 1e-6f && (int(sink.filters[0] != 0) + int(sink.filters[1] != 0) + int(sink.filters[2] != 0)) == 2, m);
        if (k == 1) check(list.size() == 2, "the old right animation is still on the layer");
    }
    for (const ag::Instance* in : std::vector<ag::Instance*>(anim.hero().Layer(4))) anim.heroGraph().Release(in->handle);
    for (const ag::Instance* in : std::vector<ag::Instance*>(anim.hero().Layer(3))) anim.heroGraph().Release(in->handle);
    for (int k = 0; k < 40; k++) {
        anim.frameStart(kDt);
        driver.update(ground, anim, kDt);
    }
    check(overlay(kArmOnlyRight) < 0 && overlay(kArmOnlyLeft) < 0 && sink.clips[0].rfind("dual_aim_full", 0) == 0,
          "the overlays are gone with their instances");
    check(driver.status().find("fire_overlays=0") != std::string::npos, "the status says no overlay plays");
    std::printf("fire: Dual_Fire_Right over Dual_Aim_Full for %d frames at the graph's phase and weight, then both hands, then none\n", frames);
}

// A fire animation during the stance entry's crossfade into the aim hold (Stand_ToAimMode 0x1622dd14 -> Dual_Aim_Full): both are the stance the overlays are baked
// over, so the overlay is at the instance's weight (the share of the bases is 1); while the entry still blends in from idle, it comes in only as much as the stance does.
void fireDuringStance(const char* graph) {
    constexpr uint32_t kDualAimFull = 0x21fdeac3, kStandToAim = 0x1622dd14, kAimHorizontal = 0xb9381d66, kAimVertical = 0x9de5bef1;
    GraphSwingAnim anim(graph, std::string(std::getenv("HOME")) + "/Games/MSM2", "peter");
    Sink sink;
    AnimDriver driver(sink);
    const AnimState ground{Move::Ground, 0.0f, false, false};
    anim.heroGraph().SetVar(kAimHorizontal, 0.5f);
    anim.heroGraph().SetVar(kAimVertical, 0.5f);
    anim.heroGraph().Request(0xecb475a5, -1.0f);  // the ground idle
    for (int f = 0; f < 20; f++) {
        anim.frameStart(kDt);
        driver.update(ground, anim, kDt);
    }
    anim.heroGraph().Request(kStandToAim, -1.0f);
    auto overlayAt = [&]() {
        for (int i = 0; i < 3; i++)
            if (sink.filters[i] == kArmOnlyRight) return i;
        return -1;
    };
    int fromIdle = 0, inStance = 0;
    for (int k = 0; k < 90; k++) {
        if (k == 2) anim.heroGraph().Request(kFireRight, -1.0f);
        if (k == 20) anim.heroGraph().Request(kDualAimFull, -1.0f);
        anim.frameStart(kDt);
        driver.update(ground, anim, kDt);
        const auto& fl = anim.hero().Layer(4);
        const int c = overlayAt();
        if (std::getenv("ANIMDRIVER_TRACE")) {
            std::printf("   k%d overlay %d L0:", k, c);
            for (const ag::Instance* l0 : anim.hero().Layer(0)) std::printf(" %08x/%.2f/%x", l0->cls->hash(), l0->weight, l0->flags);
            std::printf(" why=%s\n", anim.fireWhy().c_str());
        }
        if (fl.empty() || c < 0) continue;
        const ag::Instance& in = *fl.back();
        const float w = in.flags & (ag::kBlendIn | ag::kBlendOut | ag::kWeightHeld) ? in.weight : 1.0f;
        bool stanceOnly = true;
        for (const ag::Instance* l0 : anim.hero().Layer(0))
            stanceOnly &= (l0->cls->hash() == kStandToAim || l0->cls->hash() == kDualAimFull) && l0->weight > 0;
        char m[200];
        if (stanceOnly && anim.hero().Layer(0).size() >= 2) {
            ++inStance;
            std::snprintf(m, sizeof m, "frame %d: both stance bases in layer 0, overlay weight %.4f, graph %.4f", k, sink.layers[c], w);
            check(std::fabs(sink.layers[c] - w) < 1e-6f, m);
        } else if (anim.hero().Layer(0).size() >= 2) {
            ++fromIdle;
            std::snprintf(m, sizeof m, "frame %d: the stance still blends in from idle, overlay weight %.4f, graph %.4f", k, sink.layers[c], w);
            check(sink.layers[c] < w - 0.05f, m);
        }
    }
    check(inStance >= 3 && fromIdle >= 3, "the scenario has frames of both kinds (" + std::to_string(fromIdle) + " from idle, " + std::to_string(inStance) + " in the stance)");
    std::printf("fire during the stance entry: %d frames from idle (overlay below the instance), %d frames in the stance crossfade (overlay = instance)\n", fromIdle, inStance);
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 2) {
        std::fprintf(stderr, "usage: animdriver_host <data/anim/graph>\n");
        return 2;
    }
    try {
        crossfade(argv[1]);
        cut(argv[1]);
        entry(argv[1]);
        fire(argv[1]);
        fireDuringStance(argv[1]);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "animdriver_host: %s\n", e.what());
        return 1;
    }
    return 0;
}
