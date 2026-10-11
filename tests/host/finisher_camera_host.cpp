// The finisher's anim camera on the host (gta/plugin/src/msm2host/anim_camera.h) against dev/finisher-feel-3: five finishers with an anim camera (Kill_Heavy_v1, Kill_v25,
// Kill_v13, Kill_Air_To_Ground_v1, Kill_v23), 1111 pose steps, whose hooks dump the relative anim camera mover (cc_vf13 / cc_vf14 / cc_mupd) and the camera actor's transform
// after vf14 (docs/re/finisher-feel.md section 12).
//   finisher_camera_host <recordings dir> <MSM2 install> [session, default dev/finisher-feel-3]
// For EVERY recorded move, per mover update, the host class is run as the plugin runs it (the clock is the frame's scaled dt; the clip and its camera siblings come from the
// install by FinisherCameraClips, the rule the plugin uses, from the move's hero clip), in several configurations of what is SUPPLIED from the recording because the host
// does not compute it yet: the anchor X (the mover's +0x54, MSM2's synced anchor of the pair), the driver offset (+0x2ac, 0x99f7c0), the update's ray (hit, fraction, normal)
// and the aim pull's joint matrix (+0x1e8, 0x99f6f0) and node (vf15):
//  - "all supplied" is the gate (the ported chain on the take's inputs). Per move: the pick is the clip MSM2 played (MSM2's best start-facing dot against the follow camera's
//    forward, cc_pickclip.ori); the camera equals the take's camera actor transform (position: median <= 0.05 m, 90% <= 0.25 m, worst <= 0.8 m; rotation: median <= 2 deg,
//    90% <= 6 deg, worst <= 15 deg); the hero (chest = hero + 1 m) is inside the view as often as in the take's camera (cone of 40 deg half angle); the camera is below the
//    hero's feet no more often than the take's; the per-frame step does not exceed the take's own largest step (plus its median);
//  - "without the take's X" leaves one piece to the host's stand-in and prints the error it adds (the contribution of that stand-in, per move);
//  - "the plugin's stand-ins" leaves all of them (the hero's yaw-only anchor, offset 1.35 m, no ray, no aim joint, the hero as vf15's node): it is the camera the plugin shows
//    when the synced manager's anchor is the hero's. The empty-view check: the hero must stay in view in nearly every frame the take's camera shows him; with the yaw anchor
//    7 m or more from MSM2's (Kill_v13, Kill_v23) the check must FIRE (negative control), and where the anchors agree it must pass.
// What is MSM2's and what is a stand-in is in anim_camera.h's header; the pose chain's own functions are checked bit for bit by tests/camera/anim_mover_*_oracle.cpp and
// on the same take by tests/camera/anim_mover_replay.cpp.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "anim_camera.h"
#include "msm2/assets.h"
#include "recording.h"

using namespace msm2host;

namespace {

int fails = 0;
void Check(bool ok, const std::string& what) {
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
    fails += !ok;
}

msm2::Mat4 MatAt(std::span<const uint8_t> d, size_t off) {
    msm2::Mat4 m;
    std::memcpy(&m, d.data() + off, sizeof m);
    return m;
}
float Dist(const msm2::Vec4& a, const msm2::Vec4& b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z)); }
// The angle of the rotation between two camera matrices, degrees.
float Angle(const msm2::Mat4& a, const msm2::Mat4& b) {
    float tr = 0;
    for (int i = 0; i < 3; ++i) {
        const msm2::Vec4 &p = a.r[i], &q = b.r[i];
        tr += p.x * q.x + p.y * q.y + p.z * q.z;
    }
    return std::acos(std::clamp((tr - 1.0f) * 0.5f, -1.0f, 1.0f)) * 57.29578f;
}
float Dot3(const msm2::Vec3& a, const msm2::Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
// The hero's chest (hero + 1 m) inside the camera's view cone of 40 deg half angle.
bool HeroInView(const msm2::Mat4& cam, const msm2::Mat4& anchor) {
    const msm2::Vec3 c{cam.r[3].x, cam.r[3].y, cam.r[3].z}, h{anchor.r[3].x, anchor.r[3].y + 1.0f, anchor.r[3].z};
    msm2::Vec3 d{h.x - c.x, h.y - c.y, h.z - c.z};
    const float l = std::sqrt(Dot3(d, d));
    const msm2::Vec3 f{cam.r[2].x, cam.r[2].y, cam.r[2].z};
    return Dot3(d, f) / std::max(l, 1e-6f) >= std::cos(40.0f * 0.017453292f);
}
double Percentile(std::vector<double> v, double p) {
    if (v.empty()) return 0;
    std::sort(v.begin(), v.end());
    return v[std::min(v.size() - 1, size_t(p * double(v.size())))];
}
msm2::Mat4 YawAnchor(const msm2::Mat4& hero) {
    const float yaw = std::atan2(hero.r[2].x, hero.r[2].z), c = std::cos(yaw), s = std::sin(yaw);
    return {{{c, 0, -s, 0}, {0, 1, 0, 0}, {s, 0, c, 0}, {hero.r[3].x, hero.r[3].y, hero.r[3].z, 1}}};
}

struct Move {
    uint32_t key;
    const char* name;
    const char* heroClip;  // the move's hero clip (the camera clips are named after it)
    size_t playedClip;     // the clip MSM2 played among FinisherCameraClips' list (by the fit of docs/re/finisher-feel.md section 12)
    bool yawAnchorLosesHero;  // the hero's yaw-only anchor (the plugin without a usable manager anchor) leaves the hero out of view in this move
};
const char* const kDir = "characters/hero/hero_spiderman/animations/";
const Move kMoves[] = {
    {0x9f92d28e, "Kill_Heavy_v1", "combat/aggro_kill_hit_webface_headslam_spiderman", 1, false},
    {0x57a919eb, "Kill_v25", "combat/aggro_kill_v25_spiderman", 1, false},
    {0x95e7ef1d, "Kill_v13", "combat/aggro_kill_launch_slam_spiderman", 0, true},
    {0x44df56fe, "Kill_Air_To_Ground_v1", "aggro_melee_killhit_webkick_spiderman", 0, true},
    {0xbecabcde, "Kill_v23", "combat/kill_v23_spiderman", 2, true},
};

// What the host takes from the recording instead of computing (false: the plugin's stand-in).
struct Supply {
    bool offset = true, ray = true, aim = true, node = true, anchor = true;
};

struct Stats {
    size_t n = 0, tail = 0, takeInView = 0, hostInView = 0, below = 0, takeBelow = 0, unsupported = 0;
    double pm = 0, p9 = 0, pw = 0, rm = 0, r9 = 0, rw = 0;
    double hostMax = 0, takeMax = 0, takeMed = 0, hostAngMax = 0, takeAngMax = 0, takeAngMed = 0;
    double anchorPos = 0, anchorYaw = 0;
    size_t lensExact = 0;
    double lensMed = 0, lensWorst = 0;  // the mover's +0x294 (the clip's lens, radians) against the take's, per update
    std::string view, takeView;  // per update: '#' the hero is in the camera's view, '.' not (host's, take's)
};

void Report(const Move& mv, const Stats& st, const std::string& what) {
    std::printf("      %s [%s]: %zu updates: position error median %.3f 90%% %.3f worst %.3f m; rotation median %.2f 90%% %.2f worst %.2f deg; hero in view take %zu host %zu; largest step host %.3f m %.2f deg (take %.3f m %.2f deg)%s\n",
                mv.name, what.c_str(), st.n, st.pm, st.p9, st.pw, st.rm, st.r9, st.rw, st.takeInView, st.hostInView, st.hostMax, st.hostAngMax, st.takeMax, st.takeAngMax,
                st.tail ? (", " + std::to_string(st.tail) + " updates after the clip's end not compared").c_str() : "");
}

// One character per 6 updates: '#' all in view, '+' most, '-' some, '.' none.
std::string Compress(const std::string& v) {
    std::string out;
    for (size_t i = 0; i < v.size(); i += 6) {
        const size_t n = std::min<size_t>(6, v.size() - i), k = size_t(std::count(v.begin() + long(i), v.begin() + long(i + n), '#'));
        out += k == n ? '#' : k * 2 >= n ? '+' : k ? '-' : '.';
    }
    return out;
}

using CallMap = std::map<uint64_t, const ts::Call*>;

Stats Run(const Move& mv, const CameraClipTrack& track, const HostAnimCameraSettings& settings, const Supply& sup, uint64_t f0, uint64_t f1, const std::vector<ts::Call>& rays,
          const std::vector<ts::Call>& fracs, const CallMap& mupdAt, const CallMap& v13At, const CallMap& v14At, const CallMap& heroAt, std::map<uint64_t, double>& dtOf,
          std::map<uint64_t, uint64_t>& qpcOf, uint64_t qpcFreq) {
    (void)mv;
    HostAnimCamera cam;
    // SUPPLIED: the update's ray (the host casts none): hit and fraction from cc_ray / cc_rayfrac, the normal from the mover image after the update
    struct RayAnswer {
        bool hit = false;
        float fromY = 0, frac = 0;
        msm2::Vec3 normal{};
    } ray;
    HostAnimCamera::RayFn rayFn;
    if (sup.ray) rayFn = [&ray](const msm2::Vec3&, const msm2::Vec3&, float, float* frac, msm2::Vec3* normal) {
        if (!ray.hit) return false;
        *frac = ray.frac;
        *normal = ray.normal;
        return true;
    };
    cam.begin(track, settings, rayFn);
    Stats st;
    std::vector<double> posErr, rotErr, takeStep, hostStep, takeAng, hostAng, lensErr;
    msm2::Mat4 prevTake{}, prevHost{};
    bool havePrev = false;
    for (uint64_t f = f0; f <= f1; ++f) {
        const ts::Call& v14 = *v14At.at(f);
        ray = {};
        for (const auto& rc : rays) {
            if (rc.pre->tid != v14.pre->tid || rc.pre->qpc < v14.pre->qpc || rc.post->qpc > v14.post->qpc) continue;
            ray.hit = (rc.post_regs().rax != 0);
            ray.fromY = ts::at<float>(rc.pre_dump("from"), 4);
            if (ray.hit)
                for (const auto& fc : fracs)
                    if (fc.pre->tid == v14.pre->tid && fc.pre->qpc >= rc.post->qpc && fc.post->qpc <= v14.post->qpc) {
                        ray.frac = fc.post_regs().xmm_f(0);
                        break;
                    }
            const auto img = mupdAt.at(f)->post_dump("self");
            ray.normal = {ts::at<float>(img, 0x274), ts::at<float>(img, 0x278), ts::at<float>(img, 0x27c)};
            break;
        }
        const double scaled = dtOf[f];
        const double real = f > 0 && qpcOf.count(f - 1) ? double(qpcOf[f] - qpcOf[f - 1]) / double(qpcFreq) : 1.0 / 60;
        const msm2::Mat4 hero = MatAt(heroAt.at(f + 1)->pre_dump("xf"), 0);
        const msm2::Mat4 takeAnchor = MatAt(v13At.at(f)->pre_dump("self"), 0x54);
        const msm2::Mat4 standIn = YawAnchor(hero);
        st.anchorPos = std::max(st.anchorPos, double(Dist(standIn.r[3], takeAnchor.r[3])));
        st.anchorYaw = std::max(st.anchorYaw, double(Angle(standIn, takeAnchor)));
        const msm2::Mat4 follow{};  // the follow camera is not needed for the pose
        const msm2::Mat4 joint = MatAt(v14.pre_dump("self"), 0x1e8);  // SUPPLIED: the aim pull's joint matrix (the mover's +0x1e8 before the update)
        cam.mover().setAim(sup.aim ? &joint : nullptr);
        cam.mover().setOffsetHeight(sup.offset ? ts::at<float>(v14.pre_dump("self"), 0x2ac) : 1.35f);  // SUPPLIED: 0x99f7c0's offset
        msm2::Mat4 node = hero;  // SUPPLIED: vf15's node: the hero's, with the height the take's driver position (the ray's `from`) implies
        node.r[3].y = ray.fromY - ts::at<float>(v14.pre_dump("self"), 0x2ac);
        cam.mover().setCameraNode(sup.node ? &node : nullptr);
        cam.frame(float(real), float(scaled), sup.anchor ? takeAnchor : standIn, hero, follow, 1.3963f);
        if (cam.mover().unsupported()) ++st.unsupported;
        const msm2::Mat4 want = MatAt(v14.post_dump("xf"), 0), got = cam.pose();
        if (cam.mover().clipTime() > track.duration() + 1e-4f) {  // Kill_v13's clip restarts after its end, the others hold: open, the host holds
            ++st.tail;
            havePrev = false;
            continue;
        }
        lensErr.push_back(std::fabs(double(cam.mover().mover().at<float>(0x294)) - double(ts::at<float>(mupdAt.at(f)->post_dump("self"), 0x294))));
        posErr.push_back(Dist(got.r[3], want.r[3]));
        rotErr.push_back(Angle(got, want));
        ++st.n;
        st.takeInView += HeroInView(want, hero);
        st.hostInView += HeroInView(got, hero);
        st.view += HeroInView(got, hero) ? '#' : '.';
        st.takeView += HeroInView(want, hero) ? '#' : '.';
        st.below += got.r[3].y < hero.r[3].y - 0.05f;
        st.takeBelow += want.r[3].y < hero.r[3].y - 0.05f;
        if (havePrev) {
            takeStep.push_back(Dist(want.r[3], prevTake.r[3]));
            hostStep.push_back(Dist(got.r[3], prevHost.r[3]));
            takeAng.push_back(Angle(want, prevTake));
            hostAng.push_back(Angle(got, prevHost));
        }
        prevTake = want, prevHost = got, havePrev = true;
    }
    st.pm = Percentile(posErr, 0.5), st.p9 = Percentile(posErr, 0.9), st.pw = Percentile(posErr, 1.0);
    st.rm = Percentile(rotErr, 0.5), st.r9 = Percentile(rotErr, 0.9), st.rw = Percentile(rotErr, 1.0);
    st.lensExact = size_t(std::count(lensErr.begin(), lensErr.end(), 0.0));
    st.lensMed = Percentile(lensErr, 0.5), st.lensWorst = Percentile(lensErr, 1.0);
    st.takeMax = Percentile(takeStep, 1.0), st.hostMax = Percentile(hostStep, 1.0), st.takeMed = Percentile(takeStep, 0.5);
    st.takeAngMax = Percentile(takeAng, 1.0), st.hostAngMax = Percentile(hostAng, 1.0), st.takeAngMed = Percentile(takeAng, 0.5);
    return st;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 3) {
        std::fprintf(stderr, "usage: finisher_camera_host <recordings> <MSM2 install> [session]\n");
        return 2;
    }
    const std::string recordings = argv[1], install = argv[2];
    const std::string session = argc > 3 ? argv[3] : "dev/finisher-feel-3";
    FinisherCameraClips camClips(install);
    const msm2::assets::Dag dag(install);
    const msm2::assets::Archives archives(install);
    const ts::Recording rec = ts::Recording::load(recordings + "/" + session, {"cc_vf13", "cc_vf14", "cc_mover", "cc_pickclip", "nav_hero", "cc_ray", "cc_rayfrac", "cc_mupd"});
    std::map<uint64_t, double> dtOf;
    std::map<uint64_t, uint64_t> qpcOf;
    for (const ts::Frame& f : rec.frames) dtOf[f.index] = f.dt_f64(), qpcOf[f.index] = f.qpc;
    const auto rays = rec.calls("cc_ray"), fracs = rec.calls("cc_rayfrac"), mupds = rec.calls("cc_mupd");
    const auto vf13 = rec.calls("cc_vf13"), vf14 = rec.calls("cc_vf14"), movers = rec.calls("cc_mover"), picks = rec.calls("cc_pickclip"), heroes = rec.calls("nav_hero");
    std::map<uint64_t, const ts::Call*> heroAt;
    for (const auto& h : heroes) heroAt[h.frame] = &h;
    std::map<uint64_t, const ts::Call*> v13At, v14At, mupdAt;
    for (const auto& c : mupds) mupdAt[c.frame] = &c;
    for (const auto& c : vf13) v13At[c.frame] = &c;
    for (const auto& c : vf14) v14At[c.frame] = &c;

    for (const Move& mv : kMoves) {
        // the move's start: the cc_mover call with this key that returned 1
        const ts::Call* start = nullptr;
        for (const auto& c : movers)
            if (uint32_t(c.pre_regs().rdx) == mv.key && (c.post_regs().rax & 0xff)) start = &c;
        if (!start) {
            Check(false, std::string(mv.name) + ": no camera start in the take");
            continue;
        }
        const uint64_t f0 = start->frame;
        uint64_t f1 = f0;
        while (v14At.count(f1 + 1)) ++f1;
        const std::vector<std::string> clips = FinisherCameraClipsOf(dag, std::string(kDir) + mv.heroClip + ".animclip");
        Check(!clips.empty(), std::string(mv.name) + ": the install has the move's camera clips beside its hero clip (" + std::to_string(clips.size()) + ")");
        if (clips.empty()) continue;
        std::vector<CameraClipTrack> tracks;
        for (const std::string& p : clips) {
            tracks.push_back(CameraClipTrack::Load(archives, p));
        }
        // the pick: the anchor of the first update (nav_hero's yaw-only matrix, as the plugin builds it), the follow camera's forward from the pick's orientation struct
        const ts::Call* pc = nullptr;
        for (const auto& c : picks) if (c.frame == f0) pc = &c;
        const auto ori = pc->pre_dump("ori");
        const msm2::Vec3 fwd{ts::at<float>(ori, 0x20), ts::at<float>(ori, 0x24), ts::at<float>(ori, 0x28)};
        const msm2::Mat4 anchor0 = MatAt(v13At.at(f0)->pre_dump("self"), 0x54);
        std::vector<float> dots;
        const size_t picked = HostAnimCamera::pick(tracks, anchor0, fwd, &dots);
        std::string dl;
        for (float d : dots) dl += " " + std::to_string(d).substr(0, 6);
        Check(picked == mv.playedClip, std::string(mv.name) + ": the pick is clip " + std::to_string(picked) + " (MSM2 played " + std::to_string(mv.playedClip) + "), dots" + dl);

        // the pose steps, once with everything the host cannot compute yet SUPPLIED from the take (the checks), then with each piece left to the host's stand-in in turn
        // (the contribution of that stand-in), then with all of them (what the plugin runs, except that the anchor still comes from the take: see Supply::anchor)
        const Stats full = Run(mv, tracks[mv.playedClip], LoadAnimCameraSettings(archives, mv.key), Supply{}, f0, f1, rays, fracs, mupdAt, v13At, v14At, heroAt, dtOf, qpcOf, rec.qpc_freq);
        Report(mv, full, "all supplied");
        std::printf("      %s lens (+0x294) against the take: %zu of %zu updates bit-exact, error median %.2e worst %.2e rad\n", mv.name, full.lensExact, full.n, full.lensMed, full.lensWorst);
        // The lens is the clip's variable curve at the clip clock; the pose steps run on the same clock. The worst error (Kill_v25, 0.019 rad = 1.1 deg for 40 updates after a hit-pause window) is a
        // clock offset of about 5 ms between the mover's scaled clock and the graph's, NOT diagnosed; everywhere else the lens is bit-exact.
        Check(full.lensMed <= 1e-5 && full.lensWorst <= 0.03, std::string(mv.name) + ": the clip's lens curve gives the take's +0x294 (median <= 1e-5 rad, worst <= 0.03 rad)");
        Check(full.unsupported == 0, std::string(mv.name) + ": the ported chain stays inside its documented domain");
        Check(full.pm <= 0.05 && full.p9 <= 0.25 && full.pw <= 0.8, std::string(mv.name) + ": camera position within the stated tolerance");
        Check(full.rm <= 2.0 && full.r9 <= 6.0 && full.rw <= 15.0, std::string(mv.name) + ": camera rotation within the stated tolerance");
        Check(full.hostInView + 3 >= full.takeInView, std::string(mv.name) + ": the hero is in the host's view as often as in the take's");
        Check(full.below <= full.takeBelow, std::string(mv.name) + ": the host's camera is below the hero's feet no more often than the take's");
        Check(full.hostMax <= full.takeMax + full.takeMed && full.hostAngMax <= full.takeAngMax + full.takeAngMed, std::string(mv.name) + ": the host's per-frame step does not exceed the take's");
        for (const char* what : {"offset", "ray", "aim", "node", "anchor"}) {
            Supply s;
            (std::string(what) == "offset" ? s.offset : std::string(what) == "ray" ? s.ray : std::string(what) == "aim" ? s.aim : std::string(what) == "node" ? s.node : s.anchor) = false;
            Report(mv, Run(mv, tracks[mv.playedClip], LoadAnimCameraSettings(archives, mv.key), s, f0, f1, rays, fracs, mupdAt, v13At, v14At, heroAt, dtOf, qpcOf, rec.qpc_freq), std::string("without the take's ") + what);
        }
        Supply none{false, false, false, false, false};
        const Stats host = Run(mv, tracks[mv.playedClip], LoadAnimCameraSettings(archives, mv.key), none, f0, f1, rays, fracs, mupdAt, v13At, v14At, heroAt, dtOf, qpcOf, rec.qpc_freq);
        std::printf("      %s hero in view per update, one character per 6 updates (0.1 s): host %s\n", mv.name, Compress(host.view).c_str());
        std::printf("      %s                                                                        take %s\n", mv.name, Compress(host.takeView).c_str());
        Report(mv, host, "every stand-in: the hero's yaw anchor, offset 1.35 m, no ray, no aim joint");
        // The check that catches an empty view (kill_v13 live: the camera showed the empty plaza): with the hero's yaw-only anchor the hero must stay in view in nearly every frame
        // the take's camera shows him. MSM2's anchor is far from the hero's matrix and faces back at him in Kill_v13 and Kill_v23 (7.1 m / 180 deg, 4.9 m / 180 deg), and 2.8 m /
        // 30 deg off in Kill_Air_To_Ground_v1: there the stand-in camera is rotated and the check must FIRE (a negative control: pinned per move until the plugin's anchor is
        // MSM2's); in the other two the hero stays in view.
        const double takeShare = double(host.takeInView) / double(std::max<size_t>(host.n, 1)), hostShare = double(host.hostInView) / double(std::max<size_t>(host.n, 1));
        const bool lost = hostShare + 0.1 < takeShare;
        char share[96];
        std::snprintf(share, sizeof share, " (hero in view %d%% against the take's %d%%)", int(100 * hostShare), int(100 * takeShare));
        Check(lost == mv.yawAnchorLosesHero, std::string(mv.name) + (mv.yawAnchorLosesHero ? ": the empty-view check fires with the hero's yaw anchor" : ": the hero stays in view with the hero's yaw anchor") + share);
    }
    {   // the plugin's rule from the asset ids (FinisherCameraClips): the hero clip's id gives the same list
        const std::string hero = std::string(kDir) + "combat/aggro_kill_launch_slam_spiderman.animclip";
        const auto viaId = camClips.forHeroClips({msm2::assets::AssetId(hero)});
        Check(viaId == FinisherCameraClipsOf(dag, hero) && viaId.size() == 3, "Kill_v13: the camera clips found from the hero clip's asset id (" + std::to_string(viaId.size()) + ")");
        Check(camClips.forHeroClips({msm2::assets::AssetId(std::string(kDir) + "aggro_melee_killhit_jumppunch_spiderman.animclip")}).empty(), "a hero clip without camera clips has none");
    }
    return fails ? 1 : 0;
}
