// The finisher's anim camera on the host: MSM2's Camera2::MeleeRelAnimCamera plays one of the move's camera clips (aggro_kill_*_camera1..4: no joints, a root
// track only) relative to the hero, blends to it from the follow camera at the move's start and back to the follow camera at the clip event
// CameraStartBlendOutEvent (docs/re/finisher-feel.md section 9, dev/finisher-feel-2: Kill_v11, 273 frames of the mover's update 0x99b7a0).
//
// WHAT IS MSM2'S AND CHECKED (tests/host/finisher_camera_host.cpp against the take, tolerances there):
//  - the camera clips come from the install at run time (finisher_cameras.tsv, built from the install by gta/plugin/tools/finisher_camera_tuning.py); their root
//    track (section 0xE08AA35F) is decoded here as docs/re/anim.md and assets/msm2lib/animclip.py root_motion() do;
//  - the clip clock is the scaled game time (the camera creeps in the slow-motion windows), the clip plays once and the last pose is held;
//  - the camera system's blend between the follow camera and this camera is the ported node blend (port/camera/blend.cpp CameraBlend_Update, 0x2987f60)
//    with the settings entry's BlendInTime / BlendToGameplayTime (camera_combat_animatedsettings.config DefaultAnimated 0.35 s / 1.0 s, read through
//    assets::ConfigNode by the host) and the lens HorizontalFOV the mover carries (75 deg in the take: +0x294).
// STAND-INS (none is MSM2's code; each is a reading of the one take):
//  - THE POSE MODEL: pose = (Ry C(tau) Ry) * Start * anchor, row vectors; C the clip's root pose at the clip time, Ry = diag(-1, 1, -1) (the clip's translation
//    enters mirrored in x and z, its rotation angle unchanged), anchor the hero's yaw-only matrix of the frame (the mover's +0x54). Against the take's 273
//    camera matrices the model is within the tolerances of the test (it is not MSM2's 0x99be40 / 0x99d0a0: the camera's collision, the wall avoidance, the
//    final rotation clamp and the distance weight +0xac are not modelled).
//  - THE START POSE `Start` in the anchor's frame: (0.7075, 1.5439, 3.1709), yaw 189.55 deg (looking back at the hero), pitch 14.9 deg: constant over the take
//    (0.01 m after the blend in) but MSM2 composes it in 0x99e1e0 from the synced anim manager's anchor of the pair; the host uses the take's numbers for
//    every move.
//  - THE CLIP: MSM2's pick (0x99db60, the take's camera def keeps one clip) is the candidate whose end facing is closest to a reference direction; the host
//    uses pickBest() with the hero's facing as that direction (a guess the take supports: it picks camera4 of four, as MSM2 did). Moves whose camera shows
//    several shots (feedback-1's Kill_v26 had hard cuts) are played as this one shot.
//  - THE FOLLOW CAMERA keeps updating during the move (MSM2 stops its hook 21 frames in); the blend back goes to it.
//  - THE BLEND OUT starts at the hero clip's CameraStartBlendOutEvent when the host has it (the caller passes it), else at the clip's end.
//  - NO LENS KICK: CombatCameraHitEffects' FOV changes and the camera shake of the impact are not applied (the take's lens rose to 85.8 deg at 4491).
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <map>
#include <optional>
#include <sstream>
#include <span>
#include <string>
#include <vector>

#include "msm2/animclip.h"
#include "msm2/assets.h"
#include "msm2/camera_blend.h"
#include "msm2/math.h"
#include "msm2/wam_graph.h"

namespace msm2host {

// A camera clip's root track: rotation and translation per clip frame.
class CameraClipTrack {
public:
    float fps = 30.0f;
    std::vector<msm2::Quat> rot;
    std::vector<msm2::Vec3> trans;

    // The section 0xE08AA35F of an .animclip (assets::AnimClip::Motion()): u8 packing (0: 16-byte records, else 32), u8 flags, u16 records, i32 at +0x3c the
    // records' offset from +0x7c. 16-byte: i16 quaternion xyzw / 32768, i16 translation * 2^-(byte 14). 32-byte: a smallest-three quaternion in a u64 (signed
    // 20-bit fields at bits 0, 20 and 40 times 1.3487e-6, the omitted component's index in bits 60..63) and f32 translation at +8.
    static CameraClipTrack Decode(std::span<const uint8_t> motion, float fps) {
        CameraClipTrack t;
        t.fps = fps;
        if (motion.size() < 0x80) return t;
        const uint8_t packing = motion[0];
        const uint16_t n = Get<uint16_t>(motion.data(), 2);
        const size_t start = 0x7c + size_t(Get<int32_t>(motion.data(), 0x3c));
        const size_t rec = packing ? 32 : 16;
        if (start + n * rec > motion.size()) return t;
        for (uint16_t i = 0; i < n; ++i) {
            const uint8_t* r = motion.data() + start + i * rec;
            if (!packing) {
                int16_t v[7];
                std::memcpy(v, r, sizeof v);
                const float s = std::exp2(-float(int8_t(r[14])));
                t.rot.push_back({v[0] / 32768.0f, v[1] / 32768.0f, v[2] / 32768.0f, v[3] / 32768.0f});
                t.trans.push_back({v[4] * s, v[5] * s, v[6] * s});
            } else {
                const int64_t q = Get<int64_t>(r, 0);
                float abc[3];
                const int shifts[3] = {44, 24, 4};
                double sum = 0;
                for (int k = 0; k < 3; ++k) {
                    abc[k] = float((int64_t(uint64_t(q) << shifts[k])) >> 44) * 1.3487e-06f;
                    sum += double(abc[k]) * double(abc[k]);
                }
                const int omit = int(uint64_t(q) >> 60) & 3;
                const float big = float(std::sqrt(std::max(1.0 - sum, 0.0)));
                float c[4];
                for (int k = 0, j = 0; k < 4; ++k) c[k] = k == omit ? big : abc[j++];
                t.rot.push_back({c[0], c[1], c[2], c[3]});
                t.trans.push_back({Get<float>(r, 8), Get<float>(r, 12), Get<float>(r, 16)});
            }
            msm2::Quat& q = t.rot.back();
            const float len = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
            if (len > 0) q = {q.x / len, q.y / len, q.z / len, q.w / len};
        }
        return t;
    }

    float duration() const { return rot.size() > 1 ? float(rot.size() - 1) / fps : 0.0f; }
    bool empty() const { return rot.empty(); }

    // The root pose at the clip time: nlerp of the two frames' quaternions and the translations' lerp, as a row-vector matrix.
    msm2::Mat4 at(float clipTime) const {
        const float f = std::clamp(clipTime * fps, 0.0f, float(rot.size() - 1));
        const size_t i = std::min(size_t(f), rot.size() - 2);
        const float a = std::clamp(f - float(i), 0.0f, 1.0f);
        const msm2::Quat &p = rot[i], &q0 = rot[i + 1];
        const float sign = p.x * q0.x + p.y * q0.y + p.z * q0.z + p.w * q0.w < 0 ? -1.0f : 1.0f;
        msm2::Quat q{p.x + (sign * q0.x - p.x) * a, p.y + (sign * q0.y - p.y) * a, p.z + (sign * q0.z - p.z) * a, p.w + (sign * q0.w - p.w) * a};
        const float len = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
        q = {q.x / len, q.y / len, q.z / len, q.w / len};
        msm2::Mat4 m = msm2::QuatToMat4(q);
        m.r[3] = {trans[i].x + (trans[i + 1].x - trans[i].x) * a, trans[i].y + (trans[i + 1].y - trans[i].y) * a,
                  trans[i].z + (trans[i + 1].z - trans[i].z) * a, 1.0f};
        return m;
    }

private:
    template <class T>
    static T Get(const uint8_t* p, size_t o) {
        T v;
        std::memcpy(&v, p + o, sizeof v);
        return v;
    }
};

// The camera clips of each kill move by driver key (finisher_cameras.tsv).
class FinisherCameraTable {
public:
    FinisherCameraTable() = default;
    explicit FinisherCameraTable(const std::string& path) {
        std::ifstream f(path);
        std::string line;
        while (std::getline(f, line)) {
            std::stringstream ss(line);
            std::string key, name, clip;
            std::getline(ss, key, '\t');
            std::getline(ss, name, '\t');
            std::vector<std::string>& v = clips_[uint32_t(std::stoul(key, nullptr, 16))];
            while (std::getline(ss, clip, '\t'))
                if (!clip.empty()) v.push_back(clip);
        }
    }
    // The camera clip paths of the move whose camera driver is key (the move def +0x394: the CRC32 of the graph class name), none if the move has none.
    const std::vector<std::string>& clips(uint32_t driverKey) const {
        static const std::vector<std::string> none;
        const auto it = clips_.find(driverKey);
        return it == clips_.end() ? none : it->second;
    }
    size_t size() const { return clips_.size(); }

private:
    std::map<uint32_t, std::vector<std::string>> clips_;
};

struct HostAnimCameraSettings {
    float blendIn = 0.35f;                 // CombatCameraAnimatedSettingsConfig.DefaultAnimated.BlendInTime
    float blendOut = 1.0f;                 // .BlendToGameplayTime
    float fov = 75.0f * 0.017453292f;      // the mover's +0x294 (radians): the take's camera lens (its source, 0x9c9d70 on the CombatCameraHitEffects' neighbour, is not read)
};

// The settings entry of a camera driver: configs/camera/camera_combat_animatedsettings.config (CombatCameraAnimatedSettingsConfig), AnimatedCameras by the
// CRC32 of CameraDriver, else DefaultAnimated. The class defaults of a field an entry leaves out are BlendInTime 0.25 (Kill_Heavy_v1's entry in the take's
// cc_pick dump: 0.25 / 1.5) and BlendToGameplayTime 1.0 (a GUESS: no entry of the take leaves it out).
inline HostAnimCameraSettings LoadAnimCameraSettings(const msm2::assets::Archives& archives, uint32_t driverKey) {
    const auto config = msm2::assets::LoadConfig(archives, "configs/camera/camera_combat_animatedsettings.config");
    HostAnimCameraSettings s;
    const auto number = [](const msm2::assets::ConfigNode& n, const char* name, float fallback) {
        const msm2::assets::ConfigNode* f = n.find(name);
        return f ? f->f32() : fallback;
    };
    if (const msm2::assets::ConfigNode* list = config.content.find("AnimatedCameras"))
        for (const msm2::assets::ConfigNode& e : list->items) {
            const msm2::assets::ConfigNode* d = e.find("CameraDriver");
            if (d && msm2::wam::Crc32Name(d->text) == driverKey) {
                s.blendIn = number(e, "BlendInTime", 0.25f);
                s.blendOut = number(e, "BlendToGameplayTime", 1.0f);
                return s;
            }
        }
    if (const msm2::assets::ConfigNode* d = config.content.find("DefaultAnimated")) {
        s.blendIn = number(*d, "BlendInTime", s.blendIn);
        s.blendOut = number(*d, "BlendToGameplayTime", s.blendOut);
    }
    return s;
}

// One anim camera: its clip, the blend with the follow camera and the pose, a frame at a time.
class HostAnimCamera {
public:
    using Settings = HostAnimCameraSettings;
    // The start pose in the anchor's frame (the take's, see the header).
    static msm2::Mat4 startPose() {
        const float yaw = -170.45239f * 0.017453292f, pitch = 14.89798f * 0.017453292f;
        const float cy = std::cos(yaw), sy = std::sin(yaw), cp = std::cos(pitch), sp = std::sin(pitch);
        // row 2 = forward (sy cp, -sp, cy cp), row 0 = right = (cy, 0, -sy), row 1 = row2 x row0.
        const msm2::Vec3 f{sy * cp, -sp, cy * cp}, r{cy, 0.0f, -sy};
        const msm2::Vec3 u{f.y * r.z - f.z * r.y, f.z * r.x - f.x * r.z, f.x * r.y - f.y * r.x};
        return {{{r.x, r.y, r.z, 0}, {u.x, u.y, u.z, 0}, {f.x, f.y, f.z, 0}, {0.7075f, 1.5439f, 3.1709f, 1}}};
    }
    // The clip pose of the model: the clip's root pose with the translation mirrored in x and z (Ry C Ry).
    static msm2::Mat4 mirrored(const msm2::Mat4& c) {
        msm2::Mat4 m = c;
        m.r[0].y = -m.r[0].y;
        m.r[1].x = -m.r[1].x;
        m.r[1].z = -m.r[1].z;
        m.r[2].y = -m.r[2].y;
        m.r[3].x = -m.r[3].x;
        m.r[3].z = -m.r[3].z;
        return m;
    }

    // MSM2's clip choice (0x99db60 with the camera def's +0x2c set, as in the take's cc_pick dump: one clip, the best): each candidate's end pose
    // (mirrored(C(end)) * Start * anchor) gives a facing in the horizontal plane, the candidate whose facing has the largest dot with the reference
    // direction wins (the def's +0x20 = 180 deg limit lets every candidate pass). Kill_v11: camera4 ends facing 139 deg against the hero's 122, the other three
    // face 18 .. 190 deg off. The reference direction (the camera orientation struct's +0x20 / +0x28 in MSM2) is read as the hero's facing: a GUESS the take
    // supports (its targets stand in front of the hero). dots, when given, gets each candidate's dot.
    static size_t pickBest(const std::vector<CameraClipTrack>& tracks, const msm2::Mat4& anchor, std::vector<float>* dots = nullptr) {
        size_t best = 0;
        float bestDot = -2.0f;
        const float rl = std::sqrt(anchor.r[2].x * anchor.r[2].x + anchor.r[2].z * anchor.r[2].z);
        for (size_t i = 0; i < tracks.size(); ++i) {
            if (tracks[i].empty()) continue;
            const msm2::Mat4 e = msm2::Mul(mirrored(tracks[i].at(tracks[i].duration())), msm2::Mul(startPose(), anchor));
            const float fl = std::sqrt(e.r[2].x * e.r[2].x + e.r[2].z * e.r[2].z);
            const float d = (e.r[2].x * anchor.r[2].x + e.r[2].z * anchor.r[2].z) / std::max(fl * rl, 1e-6f);
            if (dots) dots->push_back(d);
            if (d > bestDot) bestDot = d, best = i;
        }
        return best;
    }

    bool active() const { return active_; }
    // The shown camera and lens (radians) after this frame's frame(); only meaningful while active().
    const msm2::Mat4& view() const { return shown_.m; }
    float fov() const { return shown_.fov; }
    // The anim camera's own pose and clip time (the take's camera actor transform, for the test).
    const msm2::Mat4& pose() const { return pose_; }
    float clipTime() const { return time_; }
    float blendWeight() const { return phase_ == Phase::In ? weightIn_ : phase_ == Phase::Out ? weightOut_ : 1.0f; }

    void begin(CameraClipTrack track, const Settings& s) {
        track_ = std::move(track);
        set_ = s;
        time_ = 0;
        phase_ = Phase::In;
        active_ = !track_.empty();
        blendStarted_ = false;
        outStarted_ = false;
        outRequested_ = false;
    }
    // Starts the blend back to the follow camera (the hero clip's CameraStartBlendOutEvent).
    void startBlendOut() { outRequested_ = true; }
    void end() { active_ = false; }

    // One frame: realDt the frame's real time (the camera system's blends run on it: the take's blend in is 21 frames also while the world slows),
    // scaledDt the game's (scaled) frame time (the clip's clock), anchor the hero's yaw-only matrix, follow the follow camera's shown view and lens
    // (radians). The clip clock advances first (the take's first frame is at clip time dt).
    void frame(float realDt, float scaledDt, const msm2::Mat4& anchor, const msm2::Mat4& followView, float followFov) {
        if (!active_) return;
        time_ += scaledDt;
        pose_ = msm2::Mul(mirrored(track_.at(time_)), msm2::Mul(startPose(), anchor));
        to_ = {};
        to_.m = to_.pose = pose_;
        to_.fov = set_.fov;
        to_.nearZ = followNear_;
        to_.farZ = followFar_;
        from_ = {};
        from_.m = from_.pose = followView;
        from_.fov = followFov;
        if (!blendStarted_) {
            blendStarted_ = true;
            blend_ = {};
            blend_.m = blend_.pose = followView;
            blend_.fov = followFov;
            blend_.duration = set_.blendIn;
            blend_.flags = 0x81;
            blend_.easeIn = blend_.easeOut = 1.0f;
        }
        if (phase_ == Phase::In) {
            blend_.from = &from_;
            blend_.to = &to_;
            blend_.dt = realDt;
            const bool full = msm2::camera::CameraBlend_Update(blend_);
            weightIn_ = blend_.duration > 0 ? std::min(blend_.elapsed / blend_.duration, 1.0f) : 1.0f;
            shown_ = blend_;
            if (full) phase_ = Phase::Hold;
        } else if (phase_ == Phase::Hold) {
            shown_ = to_;
            if (outRequested_ || time_ >= track_.duration()) beginOut(followView, followFov);
        }
        if (phase_ == Phase::Out) {
            // The anim camera is the blend's from node (moving with the clip, then held); the follow camera is its to node.
            outFrom_ = to_;
            outTo_ = from_;
            blend_.from = &outFrom_;
            blend_.to = &outTo_;
            blend_.dt = outStarted_ ? realDt : 0.0f;
            outStarted_ = true;
            const bool full = msm2::camera::CameraBlend_Update(blend_);
            weightOut_ = blend_.duration > 0 ? std::min(blend_.elapsed / blend_.duration, 1.0f) : 1.0f;
            shown_ = blend_;
            if (full) {
                phase_ = Phase::Done;
                active_ = false;
            }
        }
    }

private:
    enum class Phase { In, Hold, Out, Done };
    void beginOut(const msm2::Mat4& followView, float followFov) {
        phase_ = Phase::Out;
        blend_ = {};
        blend_.m = blend_.pose = shown_.m;
        blend_.fov = shown_.fov;
        blend_.duration = set_.blendOut;
        blend_.flags = 0x81;
        blend_.easeIn = blend_.easeOut = 1.0f;
        (void)followView;
        (void)followFov;
    }

    CameraClipTrack track_;
    Settings set_;
    msm2::Mat4 pose_{};
    float time_ = 0;
    Phase phase_ = Phase::Done;
    bool active_ = false, blendStarted_ = false, outRequested_ = false, outStarted_ = false;
    float weightIn_ = 0, weightOut_ = 0;
    float followNear_ = 0.1f, followFar_ = 5000.0f;
    msm2::camera::CameraNode from_{}, to_{}, outFrom_{}, outTo_{}, blend_{}, shown_{};
};

}  // namespace msm2host
