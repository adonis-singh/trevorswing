// The wall run's root-motion phase on the host against MSM2's test-set recordings. The wall run's facing 0x1424d10 moves
// the hero by the graph's frame motion (0x425ee0: the record at graph +0x538, translation +0x54c) while the clip's time
// is below its FinalizeMotionEvent (clip range 1, driver +0x204). The host answers both from the hero graph
// (wallrun.cpp RequestClip -> FirstEvent(0x3889fb34); RootMotion -> SwingAnim::frameRoot of layer 0).
// For every recorded facing call that read the frame motion (hook wr_facing with wrx_hc_538 inside; the graph time is
// the call's first wrx_anim_ltime): the driver's clip (+0x1e4) requested on the host's hero graph and advanced to the
// recorded graph times;
//   - the clip's FinalizeMotionEvent time on the host equals the driver's +0x204,
//   - the host's frame motion translation equals the recorded one to 1e-5 m (the count of bit-equal values is printed).
// Usage: wallrun_root_host <data/recordings> <testset.txt> <data/anim/graph>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

#include "graph_facing.h"
#include "msm2/animgraph.h"
#include "recording.h"
#include "swing_anim_graph.h"

using namespace msm2host;
namespace ag = msm2::animgraph;

namespace {

struct Row {
    uint64_t frame;
    uint32_t clip;
    float range1, time;
    Vec3 motion;
};

// The facing calls of a session that read the frame motion, in call order.
std::vector<Row> rows(const std::string& dir) {
    const ts::Recording rec = ts::Recording::load(dir, {"wr_facing", "wrx_hc_538", "wrx_anim_ltime"});
    std::vector<Row> out;
    if (!rec.hook_by_name("wr_facing") || !rec.hook_by_name("wrx_hc_538")) return out;
    const std::vector<ts::Call> roots = rec.calls("wrx_hc_538"), times = rec.calls("wrx_anim_ltime");
    // Records are in file order: a call made inside the facing call lies between its pre and post records.
    const auto inside = [](const ts::Call& inner, const ts::Call& outer) {
        return inner.pre > outer.pre && inner.pre < outer.post && inner.pre->tid == outer.pre->tid;
    };
    size_t r = 0, t = 0;
    for (const ts::Call& f : rec.calls("wr_facing")) {
        while (r < roots.size() && roots[r].pre < f.pre) ++r;
        while (t < times.size() && times[t].pre < f.pre) ++t;
        if (r == roots.size() || !inside(roots[r], f)) continue;
        if (t == times.size() || !inside(times[t], f)) {
            std::fprintf(stderr, "%s frame %llu: a facing call without its graph time\n", dir.c_str(), (unsigned long long)f.frame);
            std::exit(1);
        }
        const auto self = f.pre_dump("this");
        out.push_back({f.frame, ts::at<uint32_t>(self, 0x1e4), ts::at<float>(self, 0x204), times[t].post_regs().xmm_f(0),
                       ts::at<Vec3>(roots[r].post_dump("rm"), 0)});
    }
    return out;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 4) {
        std::fprintf(stderr, "usage: wallrun_root_host <data/recordings> <testset.txt> <data/anim/graph>\n");
        return 2;
    }
    GraphSwingAnim anim(argv[3], std::string(std::getenv("HOME")) + "/Games/MSM2", "peter");
    std::ifstream list(argv[2]);
    std::string session;
    int checks = 0, fails = 0, exact = 0, runs = 0, sessions = 0;
    float worst = 0.0f;
    const auto check = [&](bool ok, const std::string& what) {
        ++checks;
        if (ok) return;
        ++fails;
        std::printf("FAIL  %s\n", what.c_str());
    };
    while (std::getline(list, session)) {
        if (session.empty() || session[0] == '#') continue;
        const std::vector<Row> rs = rows(std::string(argv[1]) + "/" + session);
        if (rs.empty()) continue;
        ++sessions;
        float last = 1e30f;
        for (const Row& r : rs) {
            const std::string at = session + " frame " + std::to_string(r.frame);
            if (r.time < last) {  // a new run of the clip: requested, at its start
                ++runs;
                anim.reset();
                check(anim.request(r.clip) != 0, at + ": the clip's class is requested");
                last = 0.0f;
                const ag::Instance* in = anim.hero().Current(0);
                const auto e = in ? anim.hero().FirstEvent(*in, 0x3889fb34) : std::nullopt;
                check(e && e->time == r.range1, at + ": FinalizeMotionEvent at the driver's +0x204 (" + std::to_string(r.range1) + " s, the host " +
                                                    (e ? std::to_string(e->time) : std::string("none")) + ")");
            }
            anim.frameStart(r.time - last);
            last = r.time;
            const float now = anim.heroGraph().LayerTime(0);
            check(std::fabs(now - r.time) < 2e-6f, at + ": the host graph at the recorded time (" + std::to_string(now) + " for " + std::to_string(r.time) + ")");
            const Vec3 m = Layer0FrameRoot(anim, anim.hero()).t;
            const float err = std::fmax(std::fmax(std::fabs(m.x - r.motion.x), std::fabs(m.y - r.motion.y)), std::fabs(m.z - r.motion.z));
            worst = std::fmax(worst, err);
            exact += std::memcmp(&m, &r.motion, sizeof m) == 0;
            check(err < 1e-5f, at + ": frame motion (" + std::to_string(m.x) + " " + std::to_string(m.y) + " " + std::to_string(m.z) + "), MSM2 (" +
                                   std::to_string(r.motion.x) + " " + std::to_string(r.motion.y) + " " + std::to_string(r.motion.z) + ")");
        }
        std::printf("%s: %zu frame motion reads of the wall run's facing\n", session.c_str(), rs.size());
    }
    check(runs > 0, "the test set has a wall run root-motion phase");
    std::printf("wallrun_root_host: %d sessions, %d runs, %d checks, %d bit-equal frame motions, largest error %.3g m, %d fails -> %s\n", sessions, runs, checks,
                exact, worst, fails, fails ? "FAIL" : "PASS");
    return fails ? 1 : 0;
}
