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

    const ts::Recording rec = ts::Recording::load(recordings + "/dev/finisher-feel-2", {"cc_mupd", "ts_update", "nav_cam2"});
    const auto calls = rec.calls("cc_mupd");
    Check(calls.size() == 273 && calls.front().frame == 4463 && calls.back().frame == 4734, "273 mover updates over 4463 .. 4734 (" + std::to_string(calls.size()) + ")");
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

    // The model on the take. Camera4 played; the blend out starts at the hero clip's CameraStartBlendOutEvent (4614: the follow hook's return 4674 less 60 frames).
    HostAnimCamera cam;
    cam.begin(tracks[3], s11);
    std::vector<float> posErr, rotErr, posLate, rotLate;
    float worstPos = 0, worstRot = 0;
    uint64_t worstPosFrame = 0, worstRotFrame = 0;
    msm2::Mat4 prevShown{};
    float stepStart = 0, stepEnd = 0, maxStepMid = 0;
    uint64_t blendInFull = 0, doneFrame = 0, lastFrame = 0;
    bool havePrev = false;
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
    std::printf(fails ? "FAIL (%d)\n" : "PASS\n", fails);
    return fails ? 1 : 0;
}
