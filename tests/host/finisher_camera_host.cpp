// The finisher's anim camera on the host (gta/plugin/src/msm2host/anim_camera.h) against dev/finisher-feel-2, the take whose hook cc_mupd dumps the
// relative anim camera mover (0x99b7a0) before and after every update and the camera actor's transform [[mover+0x10]] after it (docs/re/finisher-feel.md
// section 9).
//   finisher_camera_host <recordings dir> <MSM2 install> <finisher_cameras.tsv>
// Checked:
//  - the root track decoder against the Python decoder's numbers for the take's clip (camera4's last frame) and the clip table's entry for Kill_v11;
//  - the 273 mover updates (frames 4463 .. 4734; two calls in 4463): the model's camera pose against the recorded camera actor transform, per frame, with the
//    clip time from the take's global time scale (ts_update) and the anchor and clock the model is given by the take (the mover's +0x54);
//  - the blend in (the follow camera's hook stops at 4484 = 21 frames, BlendInTime 0.35 s) and the blend out (the hook is back at 4674 = 4614 + 60 frames),
//    without a jump at either end.
// What is MSM2's and what is a stand-in is in anim_camera.h's header: the pose is a MODEL of the take, not the mover's code, so the pose check is a
// tolerance (printed), not an exact one.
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
// The hero's chest (origin + 1 m) inside the camera's view cone: angle between the camera's forward and the direction to the chest at most 40 deg (half the 75 deg
// horizontal lens, widened for the lens' vertical part).
bool HeroInView(const msm2::Mat4& cam, const msm2::Mat4& anchor) {
    const msm2::Vec3 c{cam.r[3].x, cam.r[3].y, cam.r[3].z}, h{anchor.r[3].x, anchor.r[3].y + 1.0f, anchor.r[3].z};
    msm2::Vec3 d{h.x - c.x, h.y - c.y, h.z - c.z};
    const float l = std::sqrt(Dot3(d, d));
    const msm2::Vec3 f{cam.r[2].x, cam.r[2].y, cam.r[2].z};
    return Dot3(d, f) / std::max(l, 1e-6f) >= std::cos(40.0f * 0.017453292f);
}
// A bystander's bounds (a cylinder of 0.35 m radius and 1.8 m height on its origin) on the segment from the camera to the hero's chest.
bool Occluded(const msm2::Mat4& cam, const msm2::Mat4& anchor, const std::vector<msm2::Vec3>& others) {
    const msm2::Vec3 c{cam.r[3].x, cam.r[3].y, cam.r[3].z}, h{anchor.r[3].x, anchor.r[3].y + 1.0f, anchor.r[3].z};
    for (const msm2::Vec3& o : others)
        for (int k = 1; k < 20; ++k) {
            const float t = float(k) / 20.0f;
            const msm2::Vec3 p{c.x + (h.x - c.x) * t, c.y + (h.y - c.y) * t, c.z + (h.z - c.z) * t};
            if (p.y >= o.y && p.y <= o.y + 1.8f && (p.x - o.x) * (p.x - o.x) + (p.z - o.z) * (p.z - o.z) < 0.35f * 0.35f) return true;
        }
    return false;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 4) {
        std::fprintf(stderr, "usage: finisher_camera_host <recordings> <MSM2 install> <finisher_cameras.tsv>\n");
        return 2;
    }
    const std::string recordings = argv[1], install = argv[2];
    const FinisherCameraTable table(argv[3]);
    const std::vector<std::string>& clips = table.clips(0x7be98e31);
    Check(clips.size() == 4, "the table has Kill_v11's four camera clips (" + std::to_string(clips.size()) + ")");
    if (clips.size() != 4) return 1;

    const msm2::assets::Archives archives(install);
    std::vector<CameraClipTrack> tracks;
    for (const std::string& p : clips) {
        const msm2::assets::AnimClip clip(archives.Extract(p), msm2::assets::AnimClip::Frames::kBulk);
        tracks.push_back(CameraClipTrack::Decode(clip.Motion(), clip.fps));
    }
    // The settings entry: Kill_v11 has none (DefaultAnimated: 0.35 s in, 1.0 s out, the take's numbers), Kill_Heavy_v1's entry 0.25 / 1.5 (round five's cc_pick dump).
    const HostAnimCameraSettings s11 = LoadAnimCameraSettings(archives, 0x7be98e31), sHeavy = LoadAnimCameraSettings(archives, 0x9f92d28e);
    Check(s11.blendIn == 0.35f && s11.blendOut == 1.0f, "Kill_v11: blend in 0.35 s, blend out 1.0 s from the install's config");
    Check(sHeavy.blendIn == 0.25f && sHeavy.blendOut == 1.5f, "Kill_Heavy_v1: blend in 0.25 s, blend out 1.5 s");
    const CameraClipTrack& cam4 = tracks[3];
    Check(cam4.rot.size() == 75 && std::fabs(cam4.duration() - 74.0f / 30.0f) < 1e-4f, "camera4: 75 frames at 30 fps (" + std::to_string(cam4.rot.size()) + ")");
    // The Python decoder's last frame of aggro_kill_popup_spinkick_camera4 (assets/msm2lib/animclip.py root_motion()).
    const msm2::Quat q = cam4.rot.back();
    const msm2::Vec3 t = cam4.trans.back();
    Check(std::fabs(q.x - 0.0015f) < 2e-3f && std::fabs(q.y - 0.9837f) < 2e-3f && std::fabs(q.z - 0.1788f) < 2e-3f && std::fabs(q.w - 0.0189f) < 2e-3f &&
              std::fabs(t.x - 1.204f) < 2e-3f && std::fabs(t.y - 1.404f) < 2e-3f && std::fabs(t.z + 5.584f) < 2e-3f,
          "camera4's last frame decodes to the Python decoder's rotation and translation");

    const ts::Recording rec = ts::Recording::load(recordings + "/dev/finisher-feel-2", {"cc_mupd", "ts_update", "nav_cam2", "wt_upd"});
    const auto calls = rec.calls("cc_mupd");
    Check(calls.size() == 273 && calls.front().frame == 4463 && calls.back().frame == 4734, "273 mover updates over 4463 .. 4734 (" + std::to_string(calls.size()) + ")");
    {
        std::vector<float> dots;
        const size_t pick = HostAnimCamera::pickBest(tracks, MatAt(calls.front().post_dump("self"), 0x54), &dots);
        std::printf("clip pick by end facing against the hero's: dots %.3f %.3f %.3f %.3f -> camera%zu\n", dots[0], dots[1], dots[2], dots[3], pick + 1);
        Check(pick == 3, "the pick (best end facing against the hero's) is camera4, the clip MSM2 played");
    }
    std::vector<std::pair<uint64_t, float>> scale;
    for (const auto& u : rec.calls("ts_update")) scale.push_back({u.frame, ts::at<float>(u.post_dump("sys"), 0x10)});
    const auto scaleAt = [&](uint64_t f) {
        for (const auto& s : scale)
            if (s.first == f) return s.second;
        return 1.0f;
    };
    std::vector<std::pair<uint64_t, msm2::Mat4>> follow;
    for (const auto& c : rec.calls("nav_cam2")) follow.push_back({c.frame, MatAt(c.post_dump("cam"), 0)});
    const auto followAt = [&](uint64_t f) {
        msm2::Mat4 last = follow.front().second;
        for (const auto& c : follow) {
            if (c.first > f) break;
            last = c.first >= 4400 ? c.second : last;
        }
        return last;
    };

    // Bystanders per frame (every actor wt_upd updates within 0.3 .. 2.5 m of the hero's anchor).
    std::map<uint64_t, std::vector<msm2::Vec3>> bystanders;
    for (const auto& w : rec.calls("wt_upd")) {
        if (w.frame < 4463 || w.frame > 4674) continue;
        const msm2::Mat4 x = MatAt(w.pre_dump("xf"), 0);
        bystanders[w.frame].push_back({x.r[3].x, x.r[3].y, x.r[3].z});
    }
    // The model on the take. Camera4 played; the blend out starts at the hero clip's CameraStartBlendOutEvent (4614: the follow hook's return 4674 less 60 frames).
    HostAnimCamera cam;
    cam.begin(tracks[3], s11);
    std::vector<float> posErr, rotErr, posLate, rotLate;
    float worstPos = 0, worstRot = 0;
    uint64_t worstPosFrame = 0, worstRotFrame = 0;
    msm2::Mat4 prevShown{};
    float stepStart = 0, stepEnd = 0, maxStepMid = 0;
    uint64_t blendInFull = 0, doneFrame = 0, lastFrame = 0;
    bool havePrev = false, havePrevXf = false;
    msm2::Mat4 prevXf{};
    int viewFrames = 0, takeInView = 0, modelInView = 0, takeOccl = 0, modelOccl = 0;
    float takeStep = 0, takeRot = 0, shownRot = 0;
    std::vector<std::pair<uint64_t, float>> shownLog;
    for (const auto& c : calls) {
        const msm2::Mat4 anchor = MatAt(c.post_dump("self"), 0x54);
        const msm2::Mat4 xf = MatAt(c.post_dump("xf"), 0);
        if (c.frame >= 4614 && lastFrame < 4614) cam.startBlendOut();
        const bool second = c.frame == lastFrame;
        lastFrame = c.frame;
        // Frame 4463's second call is a step of the mover too (the pose moves by a frame's worth between the two calls and the next frame).
        const msm2::Mat4 fv = followAt(c.frame);
        cam.frame(1.0f / 60.0f, scaleAt(c.frame) / 60.0f, anchor, fv, 80.0f * 0.017453292f);
        (void)second;
        // The pose is compared while the camera is the shown one (up to the end of the blend out, 4674; the mover itself runs on to 4734).
        if (cam.active() || c.frame <= 4674) {
            const msm2::Mat4 model = cam.pose();
            const float pe = Dist(model.r[3], xf.r[3]), re = Angle(model, xf);
            if (std::getenv("DBGCAM") && c.frame % 12 == 0) std::printf("f %llu t %.3f model %.2f %.2f %.2f xf %.2f %.2f %.2f rot %.1f\n", (unsigned long long)c.frame, cam.clipTime(), model.r[3].x, model.r[3].y, model.r[3].z, xf.r[3].x, xf.r[3].y, xf.r[3].z, re);
            posErr.push_back(pe);
            rotErr.push_back(re);
            if (c.frame >= 4560 && c.frame < 4640) posLate.push_back(pe), rotLate.push_back(re);
            if (pe > worstPos) worstPos = pe, worstPosFrame = c.frame;
            if (re > worstRot) worstRot = re, worstRotFrame = c.frame;
        }
        if (cam.active() && c.frame <= 4674) {
            std::vector<msm2::Vec3> near;
            for (const msm2::Vec3& o : bystanders[c.frame]) {
                const float d = std::hypot(o.x - anchor.r[3].x, o.z - anchor.r[3].z);
                if (d > 0.3f && d < 2.5f) near.push_back(o);
            }
            ++viewFrames;
            takeInView += HeroInView(xf, anchor);
            modelInView += HeroInView(cam.pose(), anchor);
            takeOccl += HeroInView(xf, anchor) && Occluded(xf, anchor, near);
            modelOccl += HeroInView(cam.pose(), anchor) && Occluded(cam.pose(), anchor, near);
            if (havePrevXf) takeStep = std::max(takeStep, Dist(xf.r[3], prevXf.r[3])), takeRot = std::max(takeRot, Angle(xf, prevXf));
            prevXf = xf;
            havePrevXf = true;
            if (havePrev) shownRot = std::max(shownRot, Angle(cam.view(), prevShown));
        }
        if (cam.active()) {
            if (havePrev) {
                const float step = Dist(cam.view().r[3], prevShown.r[3]);
                if (c.frame <= 4465) stepStart = std::max(stepStart, step);
                else maxStepMid = std::max(maxStepMid, step);
                if (c.frame >= 4670) stepEnd = std::max(stepEnd, step);
            }
            prevShown = cam.view();
            havePrev = true;
            if (!blendInFull && cam.blendWeight() >= 1.0f && c.frame < 4600) blendInFull = c.frame;
        } else if (!doneFrame) {
            doneFrame = c.frame;
        }
    }
    std::sort(posErr.begin(), posErr.end());
    std::sort(rotErr.begin(), rotErr.end());
    std::printf("pose vs the take over %zu updates: position error median %.3f m, 90%% %.3f, worst %.3f at %llu; rotation median %.2f deg, 90%% %.2f, worst %.2f at %llu\n",
                posErr.size(), posErr[posErr.size() / 2], posErr[posErr.size() * 9 / 10], worstPos, (unsigned long long)worstPosFrame, rotErr[rotErr.size() / 2],
                rotErr[rotErr.size() * 9 / 10], worstRot, (unsigned long long)worstRotFrame);
    std::sort(posLate.begin(), posLate.end());
    std::sort(rotLate.begin(), rotLate.end());
    std::printf("frames 4560 .. 4639 (the clip's middle, no collision pull in the take): position median %.3f m, 90%% %.3f, worst %.3f; rotation median %.2f deg, 90%% %.2f, worst %.2f\n",
                posLate[posLate.size() / 2], posLate[posLate.size() * 9 / 10], posLate.back(), rotLate[rotLate.size() / 2], rotLate[rotLate.size() * 9 / 10], rotLate.back());
    Check(posErr[posErr.size() / 2] < 0.5f && posErr[posErr.size() * 9 / 10] < 1.5f && worstPos < 1.6f, "camera position within the model's tolerance over the move (median 0.5 m, 90% 1.5 m, worst 1.6 m: the take's camera is pulled in by the crates in 4476 .. 4548)");
    Check(rotErr[rotErr.size() / 2] < 5.0f && rotErr[rotErr.size() * 9 / 10] < 10.0f && worstRot < 15.0f, "camera rotation within the model's tolerance over the move (median 5, 90% 10, worst 15 deg)");
    Check(posLate[posLate.size() * 9 / 10] < 0.3f && rotLate[rotLate.size() * 9 / 10] < 6.0f, "in the clip's middle the model is within 0.3 m and 6 deg (90%)");
    std::printf("blend in full at frame %llu (the take's follow hook stops at 4484); blend out done at frame %llu (the hook is back at 4674)\n", (unsigned long long)blendInFull,
                (unsigned long long)doneFrame);
    Check(blendInFull >= 4482 && blendInFull <= 4486, "the blend in ends 21 frames after the state enter");
    Check(doneFrame >= 4672 && doneFrame <= 4676, "the blend out ends 60 frames after the hero clip's blend-out event, where the follow camera is back");
    std::printf("largest shown-camera step: first frames %.3f m, middle %.3f m, last frames %.3f m\n", stepStart, maxStepMid, stepEnd);
    Check(stepStart < 0.1f && stepEnd < 0.1f && maxStepMid < 0.3f, "no jump at either end of the anim camera (steps of the shown camera)");
    std::printf("hero in view (chest inside a 40 deg cone) in %d frames of the take's camera, %d of the model's, of %d; occluded by a bystander's bounds in %d (take) / %d (model) of those\n",
                takeInView, modelInView, viewFrames, takeOccl, modelOccl);
    Check(modelInView >= takeInView - viewFrames / 10, "the hero is in the model's view as often as in the take's (within 10% of the frames)");
    Check(modelOccl <= takeOccl + viewFrames / 10, "the model's camera is occluded by a bystander's bounds no more often than the take's (within 10% of the frames)");
    std::printf("the take's own largest camera step: %.3f m, %.2f deg; the shown camera's largest rotation step %.2f deg\n", takeStep, takeRot, shownRot);
    Check(stepStart < takeStep * 1.05f && maxStepMid < takeStep * 1.05f && stepEnd < takeStep * 1.05f, "no shown-camera step above the take's largest (position)");
    // The same blend with the follow camera where the GTA session had it: 4.6 m behind the hero, 1.6 m up (fin-cam-20261011-133427 frame 9854), the take's
    // scaled clock and real 60 fps blends. The shown camera's steps stay inside the take's.
    {
        const msm2::Mat4 anchor0 = MatAt(calls.front().post_dump("self"), 0x54);
        msm2::Mat4 behind = anchor0;
        behind.r[3] = {anchor0.r[3].x - anchor0.r[2].x * 4.6f, anchor0.r[3].y + 1.6f, anchor0.r[3].z - anchor0.r[2].z * 4.6f, 1.0f};
        HostAnimCamera far;
        far.begin(tracks[3], s11);
        msm2::Mat4 prev{};
        float worstStep = 0, worstRot = 0;
        bool first = true;
        for (const auto& c : calls) {
            if (c.frame >= 4614 && !far.active()) break;
            if (c.frame >= 4614) far.startBlendOut();
            far.frame(1.0f / 60.0f, scaleAt(c.frame) / 60.0f, MatAt(c.post_dump("self"), 0x54), behind, 80.0f * 0.017453292f);
            if (!far.active()) break;
            if (!first) worstStep = std::max(worstStep, Dist(far.view().r[3], prev.r[3])), worstRot = std::max(worstRot, Angle(far.view(), prev));
            prev = far.view();
            first = false;
        }
        std::printf("follow camera 4.6 m behind the hero: largest shown-camera step %.3f m, %.2f deg\n", worstStep, worstRot);
        Check(worstStep < takeStep * 1.05f, "a follow camera behind the hero blends in within the take's largest step (position)");
        Check(worstRot < 16.0f, "and within 16 deg a frame (a half turn over 21 frames; the take's follow camera was 33 deg from the anim start)");
    }
    std::printf(fails ? "FAIL (%d)\n" : "PASS\n", fails);
    return fails ? 1 : 0;
}
