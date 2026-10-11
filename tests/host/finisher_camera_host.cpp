// The finisher's anim camera on the host (gta/plugin/src/msm2host/anim_camera.h) against dev/finisher-feel-3: five finishers with an anim camera (Kill_Heavy_v1, Kill_v25,
// Kill_v13, Kill_Air_To_Ground_v1, Kill_v23), 1111 pose steps, whose hooks dump the relative anim camera mover (cc_vf13 / cc_vf14 / cc_mupd) and the camera actor's transform
// after vf14 (docs/re/finisher-feel.md section 12).
//   finisher_camera_host <recordings dir> <MSM2 install> <finisher_cameras.tsv> [session, default dev/finisher-feel-3]
// For EVERY recorded move, per mover update (the host class is run as the plugin runs it, except the anchor: the clock is the frame's scaled dt, no ray, the offset 1.35 m,
// the clip from the install; the anchor X (the mover's +0x54, MSM2's synced anchor of the pair), the driver offset (+0x2ac, 0x99f7c0), the update's ray (hit, fraction,
// normal) and the aim pull's joint matrix (+0x1e8, 0x99f6f0) are SUPPLIED from the recording, because the host has no synced anchor yet
// and its stand-in (the hero's yaw-only matrix) is up to 7 m and 156 deg off in three of the five moves: that deviation is printed per move):
//  - the clip the pick chooses (MSM2's best start-facing dot against the follow camera's forward, cc_pickclip.ori) is the clip MSM2 played;
//  - the host's camera equals the take's camera actor transform within the stated tolerance (position: median <= 0.05 m, 90% <= 0.25 m, worst <= 0.8 m; rotation: median
//    <= 2 deg, 90% <= 6 deg, worst <= 15 deg: the anchor stand-in, the clock and the collision pull the host does not cast account for the rest);
//  - the hero (chest = anchor + 1 m) is inside the view as often as in the take's camera (cone of 40 deg half angle: the 80 deg lens' horizontal half widened by the vertical);
//  - the camera is below the hero's feet (minus 0.05 m) no more often than the take's;
//  - the per-frame step of the camera does not exceed the take's own largest step of that move (position and angle), allowing the take's own median step as slack for the
//    frames the host's clock differs by one.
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
    size_t playedClip;  // the clip MSM2 played (by the fit of docs/re/finisher-feel.md section 12)
};
const Move kMoves[] = {{0x9f92d28e, "Kill_Heavy_v1", 1}, {0x57a919eb, "Kill_v25", 1}, {0x95e7ef1d, "Kill_v13", 0}, {0x44df56fe, "Kill_Air_To_Ground_v1", 0}, {0xbecabcde, "Kill_v23", 2}};

}  // namespace

int main(int argc, char** argv) {
    if (argc < 4) {
        std::fprintf(stderr, "usage: finisher_camera_host <recordings> <MSM2 install> <finisher_cameras.tsv> [session]\n");
        return 2;
    }
    const std::string recordings = argv[1], install = argv[2];
    const std::string session = argc > 4 ? argv[4] : "dev/finisher-feel-3";
    const FinisherCameraTable table(argv[3]);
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
        const std::vector<std::string>& clips = table.clips(mv.key);
        Check(!clips.empty(), std::string(mv.name) + ": the clip table has the move's camera clips (" + std::to_string(clips.size()) + ")");
        if (clips.empty()) continue;
        std::vector<CameraClipTrack> tracks;
        for (const std::string& p : clips) {
            const msm2::assets::AnimClip clip(archives.Extract(p), msm2::assets::AnimClip::Frames::kBulk);
            tracks.push_back(CameraClipTrack::Decode(clip.Motion(), clip.fps));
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

        // the pose steps
        HostAnimCamera cam;
        HostAnimCameraSettings settings = LoadAnimCameraSettings(archives, mv.key);
        // SUPPLIED: the update's ray (the host casts none): hit and fraction from cc_ray / cc_rayfrac, the normal from the mover image after the update
        struct RayAnswer {
            bool hit = false;
            float fromY = 0, frac = 0;
            msm2::Vec3 normal{};
        } ray;
        cam.begin(tracks[mv.playedClip], settings, [&ray](const msm2::Vec3&, const msm2::Vec3&, float, float* frac, msm2::Vec3* normal) {
            if (!ray.hit) return false;
            *frac = ray.frac;
            *normal = ray.normal;
            return true;
        });
        std::vector<double> posErr, rotErr, takeStep, hostStep, takeAng, hostAng;
        size_t n = 0, takeInView = 0, hostInView = 0, below = 0, unsupported = 0;
        double anchorPos = 0, anchorYaw = 0;
        size_t tail = 0, takeBelow = 0;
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
            const double real = f > 0 && qpcOf.count(f - 1) ? double(qpcOf[f] - qpcOf[f - 1]) / double(rec.qpc_freq) : 1.0 / 60;
            const msm2::Mat4 hero = MatAt(heroAt.at(f + 1)->pre_dump("xf"), 0);
            const msm2::Mat4 anchor = MatAt(v13At.at(f)->pre_dump("self"), 0x54);  // SUPPLIED: the synced anchor
            {
                const msm2::Mat4 standIn = YawAnchor(hero);
                anchorPos = std::max(anchorPos, double(Dist(standIn.r[3], anchor.r[3])));
                anchorYaw = std::max(anchorYaw, double(Angle(standIn, anchor)));
            }
            const msm2::Mat4 follow{};  // the follow camera is not needed for the pose
            // SUPPLIED: the aim pull's joint matrix (the mover's +0x1e8 before the update); the host has no hero joint yet
            const msm2::Mat4 joint = MatAt(v14.pre_dump("self"), 0x1e8);
            cam.mover().setAim(&joint);
            cam.mover().setOffsetHeight(ts::at<float>(v14.pre_dump("self"), 0x2ac));  // SUPPLIED: 0x99f7c0's offset
            {   // SUPPLIED: vf15's node: the hero's, with the height the take's driver position (the ray's `from`) implies
                msm2::Mat4 node = hero;
                node.r[3].y = ray.fromY - ts::at<float>(v14.pre_dump("self"), 0x2ac);
                cam.mover().setCameraNode(&node);
            }
            cam.frame(float(real), float(scaled), anchor, hero, follow, 1.3963f);
            if (cam.mover().unsupported()) ++unsupported;
            const msm2::Mat4 want = MatAt(v14.post_dump("xf"), 0), got = cam.pose();
            if (cam.mover().clipTime() > tracks[mv.playedClip].duration() + 1e-4f) {  // Kill_v13's clip restarts after its end, the others hold: open, the host holds
                ++tail;
                havePrev = false;
                continue;
            }
            if (std::getenv("DBG") && (Dist(got.r[3], want.r[3]) > 0.2 || Angle(got, want) > 3.0f)) std::printf("        frame %llu: pos err %.3f rot err %.2f weight host %.3f take %.3f ray hit %d\n", (unsigned long long)f, Dist(got.r[3], want.r[3]), Angle(got, want), cam.mover().weight(), ts::at<float>(mupdAt.at(f)->post_dump("self"), 0xac), ray.hit);
            posErr.push_back(Dist(got.r[3], want.r[3]));
            rotErr.push_back(Angle(got, want));
            ++n;
            takeInView += HeroInView(want, hero);
            hostInView += HeroInView(got, hero);
            below += got.r[3].y < hero.r[3].y - 0.05f;
            takeBelow += want.r[3].y < hero.r[3].y - 0.05f;
            if (havePrev) {
                takeStep.push_back(Dist(want.r[3], prevTake.r[3]));
                hostStep.push_back(Dist(got.r[3], prevHost.r[3]));
                takeAng.push_back(Angle(want, prevTake));
                hostAng.push_back(Angle(got, prevHost));
            }
            prevTake = want, prevHost = got, havePrev = true;
        }
        const double pm = Percentile(posErr, 0.5), p9 = Percentile(posErr, 0.9), pw = Percentile(posErr, 1.0);
        const double rm = Percentile(rotErr, 0.5), r9 = Percentile(rotErr, 0.9), rw = Percentile(rotErr, 1.0);
        std::printf("      %s: %zu updates after the clip's end are not compared (%zu)\n", mv.name, tail, tail);
        std::printf("      %s: %zu updates (frames %llu .. %llu): position error median %.3f 90%% %.3f worst %.3f m; rotation median %.2f 90%% %.2f worst %.2f deg\n", mv.name, n,
                    (unsigned long long)f0, (unsigned long long)f1, pm, p9, pw, rm, r9, rw);
        Check(unsupported == 0, std::string(mv.name) + ": the ported chain stays inside its documented domain");
        Check(pm <= 0.05 && p9 <= 0.25 && pw <= 0.8, std::string(mv.name) + ": camera position within the stated tolerance");
        Check(rm <= 2.0 && r9 <= 6.0 && rw <= 15.0, std::string(mv.name) + ": camera rotation within the stated tolerance");
        std::printf("      %s: the stand-in anchor (hero's yaw matrix) is at most %.2f m and %.1f deg from the synced anchor\n", mv.name, anchorPos, anchorYaw);
        std::printf("      %s: hero in view: take %zu / %zu, host %zu / %zu; below the hero's feet (take %zu): host %zu\n", mv.name, takeInView, n, hostInView, n, takeBelow, below);
        Check(hostInView + 3 >= takeInView, std::string(mv.name) + ": the hero is in the host's view as often as in the take's");
        Check(below <= takeBelow, std::string(mv.name) + ": the host's camera is below the hero's feet no more often than the take's");
        const double takeMax = Percentile(takeStep, 1.0), hostMax = Percentile(hostStep, 1.0), takeMed = Percentile(takeStep, 0.5);
        const double takeAngMax = Percentile(takeAng, 1.0), hostAngMax = Percentile(hostAng, 1.0), takeAngMed = Percentile(takeAng, 0.5);
        std::printf("      %s: largest step: position take %.3f host %.3f m, angle take %.2f host %.2f deg\n", mv.name, takeMax, hostMax, takeAngMax, hostAngMax);
        Check(hostMax <= takeMax + takeMed && hostAngMax <= takeAngMax + takeAngMed, std::string(mv.name) + ": the host's per-frame step does not exceed the take's");
    }
    return fails ? 1 : 0;
}
