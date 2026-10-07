// AnimDriver (the GTA clip player, gta/plugin/src/msm2host/anim.cpp) against the hero graph's own layer blend, on a
// recording ClipSink: the clips' weights on GTA's three priorities must be each layer-0 instance's share of the graph's
// layer pose (0x28d5050 entry weights) split by its grid weights, each priority at its instance's phase.
//   crossfade: Fall_Cycle, then Fall_Land requested (word 14 0.25 s): one task, cut in, from the request's first
//              advance; the outgoing Fall_Cycle's priority follows its still clocked phase; Fall_Land's share is
//              k dt / 0.25 on the k-th frame, and the task is never restarted until Fall_Cycle is gone.
//   cut:       Land, then Stand_Jump (word 14 0, no Land transition entry): the next frame holds Stand_Jump alone at 1.
//   entry:     MSM2 mode's first frame starts no task; the second blends in over GTA's pose for Idle's class blend-in;
//              Stand_Jump requested on the next frame starts its task over at least what is left of that.
// Usage: animdriver_host <data/anim/graph>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <string>

#include "anim.h"
#include "swing_anim_graph.h"

using namespace msm2host;

namespace {

constexpr float kDt = 1.0f / 30.0f;

void check(bool ok, const std::string& what) {
    if (!ok) throw std::runtime_error(what);
}

struct Sink final : ClipSink {
    std::string clips[3];
    float weights[3] = {}, phases[3] = {};
    int starts = 0;
    float lastBlend = -1.0f;
    void play(const char*, const char*, float, float, int, float) override { throw std::logic_error("one-shot"); }
    void playBlend(const std::string (&)[3], const std::string (&c)[3], const float (&w)[3], const float (&p)[3],
                   float blendIn, float, int) override {
        for (int i = 0; i < 3; i++) clips[i] = c[i], weights[i] = w[i], phases[i] = p[i];
        lastBlend = blendIn;
        ++starts;
    }
    void setWeights(const float (&w)[3]) override { std::copy(w, w + 3, weights); }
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
    const float idle = anim.hero().Current(0)->cls->word(14);
    char m[128];
    std::snprintf(m, sizeof m, "the first task blends in over Idle's %.4f s: %.4f", idle, sink.lastBlend);
    check(sink.starts == 1 && idle > 0.0f && std::fabs(sink.lastBlend - idle) < 1e-6f, m);
    anim.frameStart(kDt);  // GTA shows the task from its second frame on: no new task before
    driver.update(ground, anim, kDt);
    anim.heroGraph().Request(kStandJump, -1.0f);
    anim.frameStart(kDt);
    driver.update(ground, anim, kDt);
    std::snprintf(m, sizeof m, "Stand_Jump in the entry blends over at least what is left of it (%.4f): %.4f",
                  idle - 2 * kDt, sink.lastBlend);
    check(sink.starts == 2 && sink.lastBlend >= idle - 2 * kDt - 1e-5f, m);
    std::printf("entry: first frame GTA's pose, then Idle's %.2f s, a new task inside it %.4f s\n", idle, sink.lastBlend);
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
    } catch (const std::exception& e) {
        std::fprintf(stderr, "animdriver_host: %s\n", e.what());
        return 1;
    }
    return 0;
}
