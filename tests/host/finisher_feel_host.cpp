// The world's slow motion around a melee move on the host without a game: FinisherFeel (gta/plugin/src/msm2host/finisher_feel.h), started by the clips' own
// TimeScale events read from the install (docs/re/finisher-feel.md section 16).
//   finisher_feel_host [<recordings dir> <MSM2 install>]
// Always: the class's own checks on synthetic events (idle without events; a window through the ported component and system; a clip that is not playing fires
// nothing and rearms; a restarted clip fires again; a cancel event ends its channel's components; the class defaults of the fields a clip leaves out).
// With the arguments also:
//  - the install's events: the numbers of the moves of section 16 as assets::ClipEvents and the loader read them (hero clips, camera clips, the event a clip
//    disables);
//  - dev/finisher-feel-1: the three recorded TimeScaleRamped components through FinisherFeel::start, one frame at a time against the take's global scale;
//  - for Kill_v11 (feel-2), Kill_Heavy_v1 and Kill_v6 (feel-1), Kill_v25 and Kill_Air_To_Ground_v1 (feel-3): the whole move through the hosted chain. The hero
//    clip's and the camera clip's events come from the install (the camera clip the take played), the clips' clocks are MSM2's (the scaled game time, from the
//    move's start frame; the model's own scale drives them), the frame times are the take's QPC steps. The hosted global scale per frame is compared with the
//    take's (ts_update): the slow-motion windows (runs of frames below 0.995) must agree in count, in the start frame relative to the move's start (2 frames:
//    the take's clock noise is +-0.5 ms a frame and a start lands one frame early or late), in length (3 frames) and in the lowest scale (0.03), and the
//    shape of each window (its frames from 3 before to 4 after, against the take's frames at the window's own start offset and their neighbours) within 0.13.
//    Kill_v13 and Kill_v23 must give 1 throughout, as their takes do.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "anim_camera.h"
#include "finisher_feel.h"
#include "msm2/wam_graph.h"
#include "recording.h"

using namespace msm2host;

namespace {

int fails = 0;
void Check(bool ok, const std::string& what) {
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
    fails += !ok;
}
bool Near(float a, float b, float eps = 1e-5f) { return std::fabs(a - b) <= eps; }

ClipTimeScaleEvent Start(float time, FinisherFeel::Params p) {
    ClipTimeScaleEvent e;
    e.time = time;
    e.params = p;
    return e;
}

void ModelChecks() {
    const float dt = 1.0f / 60.0f;
    const FinisherFeel::Params window{0.15f, 0.15f, 0.1f, 0.1f, 0.65f, 0.5f, 21, 1};  // Kill_v6's numbers (dev/finisher-feel-1 window A)
    {
        FinisherFeel f;
        float worst = 1.0f;
        for (float t = 0; t < 4.0f; t += dt) worst = std::min(worst, f.frame(true, t, true, t, dt));
        Check(worst == 1.0f, "no events: the scale stays 1");
    }
    {
        FinisherFeel f;
        f.setHeroEvents({Start(0.9f, window)});
        std::vector<float> s;
        for (float t = 0; t < 3.0f; t += dt) s.push_back(f.frame(true, t, false, 0.0f, dt));
        size_t first = 0, last = 0;
        float lowest = 1.0f;
        for (size_t i = 0; i < s.size(); ++i) {
            if (!first && s[i] < 1.0f) first = i;
            if (s[i] < 1.0f) last = i;
            lowest = std::min(lowest, s[i]);
        }
        // The event fires at the first clip time at or after 0.9 s; the component's first frame requests 1.0 (its blend has not begun), the next one slows.
        Check(first == size_t(std::ceil(0.9f / dt)) + 1, "the first slowed frame follows the first clip time at or after the event (" + std::to_string(first) + ")");
        Check(Near(lowest, 0.15f), "the window reaches the event's scale");
        Check(last - first >= 14 && last - first <= 24, "the window's length is blend in + Duration + blend out (" + std::to_string(last - first + 1) + " frames)");
        Check(s.back() == 1.0f, "the scale is back to 1 after the window");
        size_t slowed = 0;
        for (const float v : s) slowed += v < 1.0f;
        Check(slowed == last - first + 1, "one window: the event fires once");
    }
    {
        FinisherFeel f;
        f.setHeroEvents({Start(0.5f, window)});
        size_t slowed = 0;
        for (float t = 0; t < 2.0f; t += dt) slowed += f.frame(false, t, false, t, dt) < 1.0f;
        Check(slowed == 0, "a hero clip that is not playing fires nothing");
    }
    {
        FinisherFeel f;
        f.setHeroEvents({Start(0.5f, window)});
        size_t windows = 0;
        bool in = false;
        for (int run = 0; run < 2; ++run)
            for (float t = 0; t < 2.0f; t += dt) {
                const bool slow = f.frame(true, t, false, 0.0f, dt) < 1.0f;
                windows += slow && !in;
                in = slow;
            }
        Check(windows == 2, "a clip that restarts (its time goes back) fires its events again");
    }
    {
        FinisherFeel f;
        f.setCameraEvents({Start(0.3f, FinisherFeel::Params{0.5f, 0.066f, 0.01f, 0.066f, 0.65f, 0.65f, 0, 0})});
        float lowest = 1.0f;
        for (float t = 0; t < 1.0f; t += dt) lowest = std::min(lowest, f.frame(false, 0.0f, true, t, dt));
        Check(Near(lowest, 0.5f), "a camera clip's event fires on the camera clip's time (kGameTime, channel 0)");
    }
    {
        FinisherFeel f;
        ClipTimeScaleEvent cancel;
        cancel.cancel = true;
        cancel.time = 1.0f;
        cancel.channel = 21;
        FinisherFeel::Params longWindow{0.2f, 5.0f, 0.1f, 0.1f, 0.65f, 0.5f, 21, 1};
        f.setHeroEvents({Start(0.5f, longWindow), cancel});
        float atHalf = 1.0f, end = 0.0f;
        for (float t = 0; t < 2.0f; t += dt) {
            end = f.frame(true, t, false, 0.0f, dt);
            if (t > 0.9f && t < 0.95f) atHalf = end;
        }
        Check(atHalf < 0.3f && end == 1.0f, "a cancel event on the component's channel ends it (0.2 at 0.9 s, 1 after the event at 1.0 s)");
    }
    {  // 0x10b7ac0: a TimeScaleStartEvent whose prius names no channel runs on kHeroMeleeKill (21) while the hero's move kills its target, else on 0
        for (const bool kills : {true, false}) {
            FinisherFeel f;
            f.setKillMove(kills);
            ClipTimeScaleEvent start = Start(0.5f, FinisherFeel::Params{0.2f, 5.0f, 0.1f, 0.1f, 0.65f, 0.5f, 0, 1});
            start.killFilter = true;
            ClipTimeScaleEvent cancel;
            cancel.cancel = true;
            cancel.time = 1.0f;
            cancel.channel = 21;
            f.setHeroEvents({start, cancel});
            float end = 0.0f;
            for (float t = 0; t < 2.0f; t += dt) end = f.frame(true, t, false, 0.0f, dt);
            Check(kills ? end == 1.0f : end < 0.3f,
                  kills ? "an unnamed TimeScaleStartEvent in a killing move is on channel 21 (the cancel of 21 ends it)"
                        : "outside a killing move it stays on channel 0 (the cancel of 21 leaves it)");
        }
    }
    {  // the class defaults: tests/wam type_defaults on TimeScaleRampedPrius 0x9fc4bf0 and TimeScaleBasePrius 0x9fc4aa0
        msm2::assets::TimeScaleEventFields none;
        none.priusType = "TimeScaleRampedPrius";
        FinisherFeel::Params p;
        Check(TimeScaleParamsOf(none, &p) && p.scale == 0.0f && p.duration == 0.0f && p.blendIn == 0.15f && p.blendOut == 0.15f &&
                  p.exponentIn == 0.65f && p.exponentOut == 0.65f && p.units == 0 && p.channel == 0,
              "a Ramped prius with no fields: the class defaults, channel 0");
        none.priusType = "TimeScaleBasePrius";
        Check(TimeScaleParamsOf(none, &p) && p.scale == 1.0f && p.duration == 1.0f && p.blendIn == 0.0f && p.blendOut == 0.0f,
              "Base prius with no fields: TimeScale 1, Duration 1, no blends");
        none.channel = std::string("kBoss");
        none.durationUnits = std::string("kRealWorldTime");
        Check(TimeScaleParamsOf(none, &p) && p.channel == 2 && p.units == 1, "a named channel and units are used as named");
        none.priusType = "SomethingElse";
        Check(!TimeScaleParamsOf(none, &p), "an unknown prius type is not started");
    }
}

const std::string kDir = "characters/hero/hero_spiderman/animations/";

std::vector<ClipTimeScaleEvent> EventsOfPath(const msm2::assets::Archives& archives, const std::string& path) {
    return ClipTimeScaleEventsOf(archives.Extract(path));
}

void InstallEvents(const msm2::assets::Archives& archives) {
    const auto expect = [&](const std::string& path, std::vector<std::pair<float, FinisherFeel::Params>> want, const std::string& what) {
        const auto got = EventsOfPath(archives, path);
        bool ok = got.size() == want.size();
        for (size_t i = 0; ok && i < got.size(); ++i) {
            const FinisherFeel::Params &a = got[i].params, &b = want[i].second;
            ok = !got[i].cancel && std::fabs(got[i].time - want[i].first) < 2e-3f && a.scale == b.scale && a.duration == b.duration && a.blendIn == b.blendIn &&
                 a.blendOut == b.blendOut && a.exponentIn == b.exponentIn && a.exponentOut == b.exponentOut && a.channel == b.channel && a.units == b.units;
        }
        Check(ok, what + " (" + std::to_string(got.size()) + " events)");
    };
    using P = FinisherFeel::Params;
    expect(kDir + "combat/aggro_kill_popup_spinkick_spiderman.animclip",
           {{0.197f, P{0.05f, 0.3f, 0.5f, 0.5f, 0.5f, 0.15f, 0, 1}}, {1.440f, P{0.05f, 0.3f, 0.5f, 0.5f, 0.5f, 0.15f, 0, 1}}}, "Kill_v11's hero clip: two windows of 0.05");
    expect(kDir + "combat/aggro_kill_hit_webface_headslam_spiderman.animclip",
           {{1.789f, P{0.2f, 0.4f, 0.4f, 0.1f, 0.65f, 0.5f, 0, 1}}, {3.000f, P{0.2f, 0.5f, 0.4f, 0.1f, 0.65f, 0.5f, 0, 1}}}, "Kill_Heavy_v1's hero clip: 0.2 for 0.4 and 0.5 s");
    expect(kDir + "aggro_kill_hit_webwhip_spiderman.animclip", {{0.899f, P{0.15f, 0.15f, 0.1f, 0.1f, 0.65f, 0.5f, 0, 1}}}, "Kill_v6's hero clip: 0.15 for 0.15 s");
    for (const char* cam : {"1", "2", "3", "4"})
        expect(kDir + "combat/aggro_kill_v25_camera" + cam + ".animclip",
               {{0.833f, P{0.5f, 0.066f, 0.01f, 0.066f, 0.65f, 0.65f, 0, 0}}, {1.900f, P{0.25f, 0.1f, 0.01f, 0.066f, 0.65f, 0.65f, 0, 0}}},
               std::string("Kill_v25's camera") + cam + ": the absent exponents are the class default 0.65, channel 0, kGameTime");
    expect(kDir + "aggro_melee_killhit_webkick_cam1.animclip", {{0.192f, P{0.25f, 0.05f, 0.1f, 0.1f, 0.65f, 0.5f, 0, 0}}},
           "Kill_Air_To_Ground_v1's camera1: a TimeScaleStartEvent on a camera clip");
    expect(kDir + "combat/kill_v23_spiderman_cam1.animclip", {{1.560f, P{0.09f, 0.04f, 0.0f, 0.0f, 0.65f, 0.65f, 0, 0}}},
           "Kill_v23's camera1: a TimeScaleBasePrius (TimeScale 0.09, Duration 0.04)");
    expect(kDir + "combat/aggro_kill_launch_slam_spiderman.animclip", {}, "Kill_v13's hero clip has none");
    expect(kDir + "combat/kill_v23_spiderman.animclip", {}, "Kill_v23's hero clip has none");
    expect(kDir + "combat/aggro_melee_combo_e_finisher_dropkick_spiderman.animclip", {{0.357f, P{0.2f, 0.4f, 0.4f, 0.1f, 0.65f, 0.5f, 0, 1}}},
           "the combo ender's hero clip (an ordinary melee clip): 0.2 for 0.4 s");
}

// dev/finisher-feel-1: the recorded components through FinisherFeel (the ported component and system), one frame at a time.
void TakeComponents(const std::string& recordings) {
    const ts::Recording rec = ts::Recording::load(recordings + "/dev/finisher-feel-1", {"ts_ramped", "ts_update"});
    const double freq = double(rec.qpc_freq);
    struct Start {
        uint64_t frame;
        FinisherFeel::Params p;
    };
    std::vector<Start> starts;
    uint32_t lastHandle = 0;
    for (const auto& c : rec.calls("ts_ramped")) {
        const auto self = c.pre_dump("self");
        const uint32_t handle = ts::at<uint32_t>(self, 0x1c);
        if (handle == lastHandle) continue;
        lastHandle = handle;
        starts.push_back({c.frame, {ts::at<float>(self, 0x50), ts::at<float>(self, 0x4c), ts::at<float>(self, 0x78), ts::at<float>(self, 0x7c),
                                    ts::at<float>(self, 0x80), ts::at<float>(self, 0x84), ts::at<uint32_t>(self, 0x54), ts::at<int32_t>(self, 0x58)}});
    }
    Check(starts.size() == 3, "the take has three slow-motion components (" + std::to_string(starts.size()) + ")");
    std::vector<std::pair<uint64_t, float>> recorded;
    for (const auto& u : rec.calls("ts_update")) recorded.push_back({u.frame, ts::at<float>(u.post_dump("sys"), 0x10)});
    // The component's clock advances by the take's sim dt over the global scale, which is the frame clock's six-interval mean, not this frame's QPC
    // step: a transition lands one frame early or late now and then (the take's own clock noise is +-0.5 ms a frame). Each frame is therefore checked
    // against the take's frame and its two neighbours.
    FinisherFeel feel;
    feel.setKillMove(true);  // the takes' moves kill their targets (KillsTarget)
    size_t frames = 0, exact = 0, slowed = 0, late = 0;
    float worst = 0;
    uint64_t worstFrame = 0;
    const auto take = [&](uint64_t f) {
        for (const auto& r : recorded)
            if (r.first == f) return r.second;
        return 1.0f;
    };
    for (const auto& st : starts) {
        for (uint64_t f = st.frame - 4; f < st.frame + 90; ++f) {
            if (f == st.frame) feel.start(st.p);
            const double real = double(rec.frame(f).qpc - rec.frame(f - 1).qpc) / freq;
            const float got = feel.frame(false, 0.0f, false, 0.0f, float(real));
            float err = 9;
            for (int d = -1; d <= 1; ++d) err = std::min(err, std::fabs(got - take(uint64_t(int64_t(f) + d))));
            if (err > worst) worst = err, worstFrame = f;
            exact += got == take(f);
            late += err > 0.03f;
            slowed += take(f) < 1.0f;
            ++frames;
        }
        for (uint64_t f = st.frame + 90; f < st.frame + 94; ++f) feel.frame(false, 0.0f, false, 0.0f, 1.0f / 60);
    }
    std::printf("take components: %zu frames, %zu with the take's scale below 1, %zu equal to the bit, %zu off by more than 0.03 even against the neighbours (the transition frames), worst %.5f at frame %llu\n", frames,
                slowed, exact, late, worst, (unsigned long long)worstFrame);
    Check(slowed >= 100, "the components cover the take's slow frames (" + std::to_string(slowed) + ")");
    Check(late <= 8 && worst < 0.13f, "all but the transition frames within 0.03 of the take's frame or a neighbour, none off by 0.13 (a window's end is a sub-frame of clock noise early or late)");
}

struct Window {
    int start = 0, length = 0;  // frames from the move's start, frames below 0.995
    float lowest = 1.0f;
    int index = 0;  // the series index of the first frame
};
std::vector<Window> Windows(const std::vector<float>& s, int firstFrame) {
    std::vector<Window> out;
    bool in = false;
    for (size_t i = 0; i < s.size(); ++i) {
        const bool slow = s[i] < 0.995f;
        if (slow && !in) out.push_back({int(i) - firstFrame, 0, 1.0f, int(i)});
        if (slow) {
            ++out.back().length;
            out.back().lowest = std::min(out.back().lowest, s[i]);
        }
        in = slow;
    }
    return out;
}

struct Move {
    const char* session;
    const char* name;
    const char* heroClip;  // under kDir
    int cameraClip;        // index among the camera clips found beside the hero clip (the clip the take played: finisher_camera_host.cpp), -1 for none
    int windows;           // the slow-motion windows the take shows; 0: the scale stays 1
};
const Move kMoves[] = {
    {"dev/finisher-feel-2", "Kill_v11", "combat/aggro_kill_popup_spinkick_spiderman", 0, 2},
    {"dev/finisher-feel-1", "Kill_Heavy_v1", "combat/aggro_kill_hit_webface_headslam_spiderman", 1, 2},
    {"dev/finisher-feel-1", "Kill_v6", "aggro_kill_hit_webwhip_spiderman", 0, 1},
    {"dev/finisher-feel-3", "Kill_v25", "combat/aggro_kill_v25_spiderman", 1, 2},
    {"dev/finisher-feel-3", "Kill_Air_To_Ground_v1", "aggro_melee_killhit_webkick_spiderman", 0, 1},
    {"dev/finisher-feel-3", "Kill_v13", "combat/aggro_kill_launch_slam_spiderman", 0, 0},
    {"dev/finisher-feel-3", "Kill_v23", "combat/kill_v23_spiderman", 2, 0},
};

void TakeMove(const std::string& recordings, const msm2::assets::Archives& archives, const msm2::assets::Dag& dag, const Move& mv) {
    const std::string tag = std::string(mv.name) + " (" + mv.session + ")";
    const ts::Recording rec = ts::Recording::load(recordings + "/" + mv.session, {"cc_pick", "ts_update"});
    const double freq = double(rec.qpc_freq);
    const uint32_t key = msm2::wam::Crc32Name(mv.name);
    uint64_t start = 0;  // the frame the combat camera manager picks the move's camera: the move's state enter (dev/finisher-feel-1: Kill_v6 3930)
    for (const auto& c : rec.calls("cc_pick"))
        if (uint32_t(c.pre_regs().rdx) == key) {
            start = c.frame;
            break;
        }
    if (!start) {
        Check(false, tag + ": the take has the move");
        return;
    }
    std::vector<std::pair<uint64_t, float>> recordedScale;
    for (const auto& u : rec.calls("ts_update")) recordedScale.push_back({u.frame, ts::at<float>(u.post_dump("sys"), 0x10)});
    const auto take = [&](uint64_t f) {
        for (const auto& r : recordedScale)
            if (r.first == f) return r.second;
        return 1.0f;
    };

    const std::string heroPath = kDir + mv.heroClip + ".animclip";
    const std::vector<uint8_t> heroAsset = archives.Extract(heroPath);
    const float heroDuration = msm2::assets::ClipDuration(msm2::assets::Dat1(heroAsset));
    FinisherFeel feel;
    feel.setKillMove(true);  // the takes' moves kill their targets (KillsTarget)
    feel.setHeroEvents(ClipTimeScaleEventsOf(heroAsset));
    float cameraDuration = 0.0f;
    std::string cameraPath = "none";
    if (mv.cameraClip >= 0) {
        const std::vector<std::string> cams = FinisherCameraClipsOf(dag, heroPath);
        if (size_t(mv.cameraClip) >= cams.size()) {
            Check(false, tag + ": the camera clip " + std::to_string(mv.cameraClip) + " is among the install's " + std::to_string(cams.size()));
            return;
        }
        cameraPath = cams[size_t(mv.cameraClip)];
        const std::vector<uint8_t> cameraAsset = archives.Extract(cameraPath);
        cameraDuration = msm2::assets::ClipDuration(msm2::assets::Dat1(cameraAsset));
        feel.setCameraEvents(ClipTimeScaleEventsOf(cameraAsset));
    }

    constexpr int kBefore = 3, kFrames = 330;
    std::vector<float> model, recorded;
    float heroTime = 0.0f, cameraTime = 0.0f;
    for (int k = -kBefore; k < kFrames; ++k) {
        const uint64_t f = uint64_t(int64_t(start) + k);
        const float real = float(double(rec.frame(f).qpc - rec.frame(f - 1).qpc) / freq);
        float got;
        if (k < 0) {
            got = feel.frame(false, 0.0f, false, 0.0f, real);
        } else {
            // MSM2's clocks: the clips run on the scaled game time, the frame's step is the real time times the scale the last resolve left; the move's
            // first frame (its state enter) is at clip time 0.
            const float scaled = k == 0 ? 0.0f : float(msm2::sf(real) * msm2::sf(feel.scale()));
            heroTime += scaled;
            cameraTime += scaled;
            got = feel.frame(heroTime <= heroDuration, heroTime, mv.cameraClip >= 0 && cameraTime <= cameraDuration, cameraTime, real);
        }
        model.push_back(got);
        recorded.push_back(take(f));
    }
    const std::vector<Window> a = Windows(recorded, kBefore), b = Windows(model, kBefore);
    // The shape: each host window's frames (3 before to 4 after) against the take's at the same window offset, each within 0.13 of that frame or its neighbours.
    float worst = 0.0f;
    for (size_t i = 0; i < std::min(a.size(), b.size()); ++i) {
        const int shift = a[i].index - b[i].index;
        for (int j = b[i].index - 3; j < b[i].index + b[i].length + 4; ++j) {
            float err = 9;
            for (int d = -1; d <= 1; ++d) {
                const int t = j + shift + d;
                if (t >= 0 && t < int(recorded.size())) err = std::min(err, std::fabs(model[size_t(j)] - recorded[size_t(t)]));
            }
            worst = std::max(worst, err);
        }
    }
    std::printf("%s: hero %s, camera %s\n", tag.c_str(), mv.heroClip, cameraPath.c_str());
    for (size_t i = 0; i < std::max(a.size(), b.size()); ++i) {
        const auto show = [&](const std::vector<Window>& w) {
            char buf[96];
            if (i >= w.size()) return std::string("-");
            std::snprintf(buf, sizeof buf, "start %+d length %d lowest %.3f", w[i].start, w[i].length, w[i].lowest);
            return std::string(buf);
        };
        std::printf("    window %zu  take: %s   host: %s\n", i + 1, show(a).c_str(), show(b).c_str());
    }
    std::printf("    worst window-shape error against the take's frame or a neighbour: %.3f\n", worst);
    Check(int(a.size()) == mv.windows, tag + ": the take shows " + std::to_string(mv.windows) + " windows (" + std::to_string(a.size()) + ")");
    Check(a.size() == b.size(), tag + ": the host gives as many windows as the take (" + std::to_string(b.size()) + ")");
    if (a.size() != b.size()) return;
    bool starts = true, lengths = true, lowest = true;
    for (size_t i = 0; i < a.size(); ++i) {
        starts &= std::abs(a[i].start - b[i].start) <= 2;
        lengths &= std::abs(a[i].length - b[i].length) <= 3;
        lowest &= std::fabs(a[i].lowest - b[i].lowest) <= 0.03f;
    }
    if (!a.empty()) {
        Check(starts, tag + ": every window starts within 2 frames of the take's, counted from the move's start");
        Check(lengths, tag + ": every window's length within 3 frames of the take's");
        Check(lowest, tag + ": every window's lowest scale within 0.03 of the take's");
        Check(worst < 0.13f, tag + ": every window's shape within 0.13 of the take's");
    } else {
        Check(std::all_of(model.begin(), model.end(), [](float v) { return v == 1.0f; }), tag + ": the scale is 1 throughout, as in the take");
    }
}

}  // namespace

int main(int argc, char** argv) {
    ModelChecks();
    if (argc >= 3) {
        const msm2::assets::Archives archives(argv[2]);
        const msm2::assets::Dag dag(argv[2]);
        InstallEvents(archives);
        TakeComponents(argv[1]);
        for (const Move& mv : kMoves) TakeMove(argv[1], archives, dag, mv);
    }
    std::printf(fails ? "FAIL (%d)\n" : "PASS\n", fails);
    return fails ? 1 : 0;
}
