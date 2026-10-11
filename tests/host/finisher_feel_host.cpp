// The knock-out's time scale on the host without a game: FinisherFeel (gta/plugin/src/msm2host/finisher_feel.h), the world's slow motion around a
// finisher's impact (docs/re/finisher-feel.md).
//   finisher_feel_host [<recordings dir> <peter.tsag> [<MSM2 install>]]
// Always: the model's own checks (idle without a finisher; the window of one impact on a 60 fps clock with the real values, 1 -> 0.5 -> 0.2 ... 0.2
// -> 0.7 -> 1; two impacts; a missed window; the system's default rate 30 / s at other frame rates).
// With the arguments: a replay of dev/feedback-1's finisher (frame 4751 of the take, clip aggro_finisher_26 / class Kill_v26). The model gets the take's
// QPC frame times and the clip's time (taken as the real time since the move's state enter: the hero runs at real speed in the take, which is
// the one reading under which the impact lies inside the window) and the impact event of the install's clip; the take's game dt over the mean of its
// last six real frame intervals (MSM2's frame clock 0x315af50 averages six intervals) is the recorded scale. Checked: the first slowed frame, the
// plateau's length and every frame's scale within the take's one-frame quantization.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "finisher_feel.h"
#include "msm2/animgraph.h"
#include "msm2/finisher_config.h"
#include "recording.h"

using namespace msm2host;

namespace {

int fails = 0;
void Check(bool ok, const std::string& what) {
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
    fails += !ok;
}
bool Near(float a, float b, float eps = 1e-5f) { return std::fabs(a - b) <= eps; }

// The real values of dev/feedback-1's move: the install's CombatCameraConfig numbers and the clip's first impact.
constexpr FinisherFeel::Window kWindow{0.2f, 0.3f, 0.2f};

void ModelChecks() {
    const float dt = 1.0f / 60.0f, impact = 2.324f;
    {
        FinisherFeel f(kWindow);
        float worst = 1.0f;
        for (float t = 0; t < 4.0f; t += dt) worst = std::min(worst, f.frame(false, t, std::vector<float>{impact}, dt));
        Check(worst == 1.0f, "no finisher move: the scale stays 1");
    }
    {
        FinisherFeel f(kWindow);
        std::vector<float> s;
        for (float t = 0; t < 4.0f; t += dt) s.push_back(f.frame(true, t, std::vector<float>{impact}, dt));
        size_t first = 0, lastPlateau = 0;
        for (size_t i = 0; i < s.size(); ++i) {
            if (!first && s[i] < 1.0f) first = i;
            if (Near(s[i], 0.2f)) lastPlateau = i;
        }
        Check(first == size_t(std::ceil((impact - 0.3f) / dt)), "the first slowed frame is the first clip time at or after impact - 0.3 s");
        Check(Near(s[first], 0.5f) && Near(s[first + 1], 0.2f), "ramp in: 1 -> 0.5 -> 0.2 (rate 30 / s at 60 fps is 0.5 per frame)");
        size_t plateau = 0;
        for (const float v : s) plateau += Near(v, 0.2f);
        Check(plateau >= 28 && plateau <= 31, "plateau of about 0.5 s (" + std::to_string(plateau) + " frames at 0.2)");
        Check(Near(s[lastPlateau + 1], 0.7f) && Near(s[lastPlateau + 2], 1.0f), "ramp out: 0.2 -> 0.7 -> 1");
        Check(s.back() == 1.0f, "the scale is back to 1 after the window");
    }
    {
        FinisherFeel f(kWindow);
        std::vector<float> two{1.0f, 3.0f};
        size_t slow = 0;
        for (float t = 0; t < 4.0f; t += dt) slow += f.frame(true, t, two, dt) < 1.0f;
        Check(slow >= 60 && slow <= 70, "two impacts: two windows (" + std::to_string(slow) + " slowed frames)");
    }
    {
        FinisherFeel f(kWindow);
        float worst = 1.0f;
        for (float t = 0; t < 4.0f; t += dt) worst = std::min(worst, f.frame(true, t, std::vector<float>{}, dt));
        Check(worst == 1.0f, "a finisher with no impact event: no slow motion");
    }
    {
        FinisherFeel f(kWindow);
        const float d30 = 1.0f / 30.0f;  // 30 / s at 30 fps is 1.0 per frame: the first slowed frame is already the plateau
        float t = 0;
        while (t < impact - 0.3f) f.frame(true, t, std::vector<float>{impact}, d30), t += d30;
        Check(Near(f.frame(true, t, std::vector<float>{impact}, d30), 0.2f), "rate 30 / s at 30 fps: one frame to the plateau");
    }
}

void Replay(const std::string& recordings, const std::string& tsag, const std::string& install) {
    const auto data = msm2::animgraph::Data::Load(tsag);
    constexpr uint32_t kKill26 = 0xf06ad17c, kImpactEvent = 0x5c8c0ec0;
    const auto clip = data->clips.find(kKill26);
    if (clip == data->clips.end()) {
        Check(false, "Peter's graph has the clip of Kill_v26");
        return;
    }
    float impact = -1;
    for (const auto& e : clip->second.events)
        if (e.type == kImpactEvent) {
            impact = float(e.time) / 65535.0f * clip->second.duration;
            break;
        }
    Check(Near(impact, 2.324f, 2e-3f), "the clip's first impact event is at clip 2.324 s (" + std::to_string(impact) + ")");

    const msm2::assets::Archives archives(install);
    const msm2::finisher::KillCameraTimeScale ks = msm2::finisher::LoadKillCameraTimeScale(archives);
    FinisherFeel feel(FinisherFeel::Window{ks.scale, ks.inStart, ks.inEnd});

    const ts::Recording rec = ts::Recording::load(recordings + "/dev/feedback-1", {"hero_update"});
    const uint64_t start = 4751;
    const double freq = double(rec.qpc_freq);
    std::vector<float> recorded, model;
    std::vector<uint64_t> frames;
    for (uint64_t f = start - 8; f < start + 260; ++f) {
        // The take's recorded scale: the game dt over the mean of the last six real intervals.
        double sum = 0;
        for (int k = 0; k < 6; ++k) sum += double(rec.frame(f - k).qpc - rec.frame(f - k - 1).qpc) / freq;
        recorded.push_back(float(rec.frame(f).dt_f64() / (sum / 6.0)));
        frames.push_back(f);
        const double real = double(rec.frame(f).qpc - rec.frame(f - 1).qpc) / freq;
        const double clipTime = double(rec.frame(f).qpc - rec.frame(start).qpc) / freq;
        model.push_back(f < start ? 1.0f : feel.frame(true, float(clipTime), std::vector<float>{impact}, float(real)));
    }
    const auto firstBelow = [](const std::vector<float>& v, const std::vector<uint64_t>& fr, float x) {
        for (size_t i = 0; i < v.size(); ++i)
            if (v[i] < x) return fr[i];
        return uint64_t(0);
    };
    const auto count = [](const std::vector<float>& v, float lo, float hi) {
        size_t n = 0;
        for (const float x : v) n += x >= lo && x <= hi;
        return n;
    };
    const uint64_t takeFirst = firstBelow(recorded, frames, 0.8f), modelFirst = firstBelow(model, frames, 0.8f);
    std::printf("first frame below 0.8: take %llu, model %llu; frames in [0.15, 0.25]: take %zu, model %zu\n", (unsigned long long)takeFirst,
                (unsigned long long)modelFirst, count(recorded, 0.15f, 0.25f), count(model, 0.15f, 0.25f));
    Check(takeFirst == 4872, "the take's slow motion starts at frame 4872 (read from its dt)");
    Check(std::llabs(int64_t(takeFirst) - int64_t(modelFirst)) <= 1, "the model starts within one frame of the take");
    Check(std::llabs(int64_t(count(recorded, 0.15f, 0.25f)) - int64_t(count(model, 0.15f, 0.25f))) <= 2, "the plateau's length within two frames");
    float worst = 0;
    for (size_t i = 0; i < model.size(); ++i) {
        float best = 9;
        for (int d = -1; d <= 1; ++d)
            if (i + d < recorded.size()) best = std::min(best, std::fabs(model[i] - recorded[i + d]));
        worst = std::max(worst, best);
    }
    std::printf("largest scale difference over %zu frames, each against the take's frame and its neighbours: %.3f\n", model.size(), worst);
    Check(worst < 0.12f, "every frame's scale within 0.12 of the take (quantization of the transitions, the clock's noise)");
}

}  // namespace

int main(int argc, char** argv) {
    ModelChecks();
    if (argc >= 3) {
        const char* game = std::getenv("MSM2_DIR");
        Replay(argv[1], argv[2], argc > 3 ? argv[3] : game ? game : std::string(std::getenv("HOME")) + "/Games/MSM2");
    }
    std::printf(fails ? "FAIL (%d)\n" : "PASS\n", fails);
    return fails ? 1 : 0;
}
