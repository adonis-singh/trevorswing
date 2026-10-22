// The finisher's anim camera on the host: MSM2's Camera2::MeleeRelAnimCamera plays one of the move's camera clips (a root track and a start pose, no joints)
// relative to the hero, blends to it from the follow camera at the move's start and hands back to the follow camera at the clip event CameraStartBlendOutEvent or the clip's end
// (docs/re/finisher-feel.md sections 9 to 12; dev/finisher-feel-3: five moves, 1228 updates of the mover 0x99b7a0).
//
// WHAT IS MSM2'S CODE (ported with exe oracles, port/camera/anim_mover.cpp; checked on the take by tests/camera/anim_mover_replay.cpp and tests/host/finisher_camera_host.cpp):
//  - the mover's update 0x99b7a0 (Update) runs per frame in MSM2's order: anchor, offset, the pose step vf13 0x99be40 (BaseVf13 0x3347ed0 inside: pose =
//    Ry * ((C(tau) * Start) * X)), vf14 0x99d0a0 (the distance weight +0xac with the ray, the node pull, the aim pull, the lens) and the look direction;
//  - the camera system's blend between the follow camera and this camera is the ported node blend (port/camera/blend.cpp CameraBlend_Update, 0x2987f60) with
//    the settings entry's BlendInTime / BlendToGameplayTime read from the install through assets::ConfigNode (camera_combat_animatedsettings.config);
//  - the lens: the camera clip's variable 0x3ea1c1a6 (a Catmull-Rom curve over the clip's frames, section 0x14014cb6 over 0x116eb684; ported with an exe oracle: msm2::assets::SampleClipVariable
//    = 0x28bbc80 / 0x28bc1a0) read by base vf13 as the mover's +0x294 and handed to the camera through vf14; the sample is taken at the mover's clip time;
//  - the camera clips and each clip's start pose come from the install at run time: the root track and the start pose (quat at +4, translation at +0x24 of the
//    motion section 0xE08AA35F) are decoded here as docs/re/anim.md and assets/msm2lib/animclip.py do; which clips a move has comes from the install's own path
//    list (the dag) at run time, from the hero clip's name (FinisherCameraClips);
//  - the clip choice follows MSM2's 0x99db60 as read from the exe and checked on five moves (the best dot of each candidate's mirrored start facing and the
//    follow camera's forward; not an oracle: its plumbing through the camera graph is not ported).
// STAND-INS (none is MSM2's code):
//  - 0x99ffa0 / 0x99e1e0 (the anchor X): the caller passes the move's synced anim manager's sync anchor of the hero (HostMeleeSynced::managerAnchor = 0x36a0340,
//    ported: msm2::syncanim::SyncAnchor; NOT the solved anchor +0xc08 as rounds seven and eight assumed); only without a live manager it is the hero's yaw-only
//    matrix with his position (0x99e1e0's fallback is not read);
//  - 0x99f7c0 (the driver offset +0x2a8 and its own ray, flag +0x2b8 bit 3): the offset is the hero's head height 1.35 m (the take: 1.35 .. 2.3 m);
//  - the ray of vf16 0x99bc00 (0x2c00950: a sphere sweep of radius +0xbc from the driver point to the camera node) is the caller's RayFn; the plugin answers it with the GTA world's
//    sphere sweep on the camera preset (coll::sweep, mask 0x20: the follow camera's own collision preset; the request MSM2's call passes, .rdata 0x53807d0, was not read, so that
//    mask is a GUESS), NOT checked on the take (the test supplies the take's rays) and NOT run live;
//  - the vf14 aim pull toward the hero's joint 0x37519912 (flag +0x2b8 bit 2, set by 0x99f6f0) is off: the host has no such joint matrix; it acts only while
//    the weight is below 1;
//  - the clip clock is the sum of the scaled frame times; Kill_v13's clip restarts after its end where the others hold their last pose (open: the host holds);
//  - the look direction 0x9a02f0 is not run (its output is consumed only by 0x99f7c0);
//  - THE FOLLOW CAMERA keeps updating during the move (MSM2's hook 0x999a50 stops when the blend in is over and runs again when the blend back starts; nothing of the follow
//    camera is shown in between, so the difference is invisible);
//  - THE BLEND BACK is the follow camera's own activation from the anim camera's last view (HostCamera::activateFrom = 0x105f0e0 / 0x2986790, the machinery the host already uses
//    for a hand-back from another camera: FollowCameraMover_Activate keeps the previous view's direction and seats the camera behind the hero, then the camera system's node blend
//    runs over BlendToGameplayTime): dev/finisher-feel-3 shows it, at the frame the follow hook resumes the follow camera's yaw and pitch equal the anim camera's (all five moves, within
//    1 deg) and its position is 6 to 7.5 m behind the hero looking at him within 8 deg. STAND-IN: the from node is the anim camera's pose at the start of the blend, not moving on with
//    the clip as MSM2's does (the anim camera keeps updating through the blend: Kill_v13's clip restarts there, A2G's yaw moves 13 deg);
//  - WHEN the blend back starts is OPEN: MSM2's follow hook resumes (= the blend starts) 0.50 .. 0.60 s of game time before the camera clip's end in four of the five moves of the take and
//    0.95 s before it in Kill_Air_To_Ground_v1, and 0.18 .. 0.31 s before the hero clip's CameraStartBlendOutEvent where the clip has one (Kill_v13, A2G; Heavy_v1, v25, v23 have none);
//    the host starts it at that event if the clip has one, else at the camera clip's end (later than MSM2's).
// The lens the blends start from and return to is the hosted follow camera's with CombatCameraHitEffects' offset (hit_effects.h), as MSM2's combat camera node carries it.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cctype>
#include <cstring>
#include <functional>
#include <map>
#include <optional>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include "msm2/anim_mover.h"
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
    std::shared_ptr<const msm2::assets::AnimClip> clip;  // the clip itself: its variable curves (the lens 0x3ea1c1a6, the depth of field) are sampled from it
    msm2::Quat startRot{0, 0, 0, 1};   // the clip's start pose: header of the motion section, quat xyzw at +4 and translation at +0x24 (the second transform of 0x28cba80)
    msm2::Vec3 startTrans{0, 0, 0};

    // The section 0xE08AA35F of an .animclip (assets::AnimClip::Motion()): u8 packing (0: 16-byte records, else 32), u8 flags, u16 records, i32 at +0x3c the
    // records' offset from +0x7c. 16-byte: i16 quaternion xyzw / 32768, i16 translation * 2^-(byte 14). 32-byte: a smallest-three quaternion in a u64 (signed
    // 20-bit fields at bits 0, 20 and 40 times 1.3487e-6, the omitted component's index in bits 60..63) and f32 translation at +8.
    static CameraClipTrack Decode(std::span<const uint8_t> motion, float fps) {
        CameraClipTrack t;
        t.fps = fps;
        if (motion.size() < 0x80) return t;
        std::memcpy(&t.startRot, motion.data() + 4, 16);
        std::memcpy(&t.startTrans, motion.data() + 0x24, 12);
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

    // The camera clip from the install: the root track, the start pose and the clip kept for its variable curves.
    static CameraClipTrack Load(const msm2::assets::Archives& archives, const std::string& path) {
        auto clip = std::make_shared<const msm2::assets::AnimClip>(archives.Extract(path), msm2::assets::AnimClip::Frames::kBulk);
        CameraClipTrack t = Decode(clip->Motion(), clip->fps);
        t.clip = std::move(clip);
        return t;
    }
    // The clip's variable named hash at clip time t (0x28cbff0 over the graph's output table 0x293c220 builds from the clip's curves, sampled by 0x28bbc80); false without one.
    bool variable(uint32_t hash, float t, float out[4]) const { return clip && clip->Variable(hash, t, out); }

    float duration() const { return rot.size() > 1 ? float(rot.size() - 1) / fps : 0.0f; }
    bool empty() const { return rot.empty(); }

    // The start pose as a row-vector matrix.
    msm2::Mat4 startMatrix() const {
        msm2::Mat4 m = msm2::QuatToMat4(startRot);
        m.r[3] = {startTrans.x, startTrans.y, startTrans.z, 1.0f};
        return m;
    }
    // The root pose at the clip time: nlerp of the two frames' quaternions and the translations' lerp.
    void sample(float clipTime, msm2::Quat* qOut, msm2::Vec3* tOut) const {
        const float f = std::clamp(clipTime * fps, 0.0f, float(rot.size() - 1));
        const size_t i = std::min(size_t(f), rot.size() - 2);
        const float a = std::clamp(f - float(i), 0.0f, 1.0f);
        const msm2::Quat &p = rot[i], &q0 = rot[i + 1];
        const float sign = p.x * q0.x + p.y * q0.y + p.z * q0.z + p.w * q0.w < 0 ? -1.0f : 1.0f;
        msm2::Quat q{p.x + (sign * q0.x - p.x) * a, p.y + (sign * q0.y - p.y) * a, p.z + (sign * q0.z - p.z) * a, p.w + (sign * q0.w - p.w) * a};
        const float len = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
        *qOut = {q.x / len, q.y / len, q.z / len, q.w / len};
        *tOut = {trans[i].x + (trans[i + 1].x - trans[i].x) * a, trans[i].y + (trans[i + 1].y - trans[i].y) * a, trans[i].z + (trans[i + 1].z - trans[i].z) * a};
    }
    // The root pose at the clip time as a row-vector matrix.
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

// The camera clips of a kill move, found in the install's own path list (its dag) from the move's hero clip: the camera clips sit beside the hero clip and are named
// after it, `<stem>_cam*.animclip` and `<stem>_camera*.animclip`, the stem with and without a trailing `_spiderman` (`aggro_kill_v25_camera2`, `kill_v23_spiderman_cam3`,
// `aggro_kill_launch_slam_cam01`; the naming rule of docs/re/finisher-feel.md sections 9 and 12, checked on all 43 moves of the install that have such clips). The
// result is sorted by path; the clip the camera plays is MSM2's pick among them (HostAnimCamera::pick).
inline std::vector<std::string> FinisherCameraClipsOf(const msm2::assets::Dag& dag, std::string_view heroClipPath) {
    std::string path(heroClipPath);
    std::replace(path.begin(), path.end(), '\\', '/');
    const size_t slash = path.rfind('/');
    const std::string dir = slash == std::string::npos ? "" : path.substr(0, slash + 1);
    std::string stem = path.substr(slash == std::string::npos ? 0 : slash + 1);
    if (stem.size() > 9 && stem.compare(stem.size() - 9, 9, ".animclip") == 0) stem.resize(stem.size() - 9);
    std::vector<std::string> stems{stem};
    constexpr std::string_view kSuit = "_spiderman";
    if (stem.size() > kSuit.size() && stem.compare(stem.size() - kSuit.size(), kSuit.size(), kSuit) == 0) stems.push_back(stem.substr(0, stem.size() - kSuit.size()));
    std::vector<std::pair<std::string, std::string>> found;  // normalized, stored
    for (const std::string& st : stems)
        for (const std::string& p : dag.WithPrefix(dir + st + "_cam")) {  // also `_camera*`, `_cam01`: one prefix
            std::string n = p;
            std::replace(n.begin(), n.end(), '\\', '/');
            std::transform(n.begin(), n.end(), n.begin(), [](unsigned char c) { return char(std::tolower(c)); });
            if (n.size() > 9 && n.compare(n.size() - 9, 9, ".animclip") == 0) found.emplace_back(n, p);
        }
    std::sort(found.begin(), found.end());
    found.erase(std::unique(found.begin(), found.end()), found.end());
    std::vector<std::string> out;
    for (auto& f : found) {
        std::replace(f.second.begin(), f.second.end(), '\\', '/');
        out.push_back(f.second);
    }
    return out;
}

// The camera clips of the hero clips a move starts, by their asset ids, with the install's dag built on first use (the plugin has no generated table).
class FinisherCameraClips {
public:
    explicit FinisherCameraClips(std::string gameDir = {}) : dir_(std::move(gameDir)) {}
    // The install path of the hero clip with this asset id (empty if none).
    std::string heroPathOf(uint64_t id) {
        if (!dag_) dag_ = std::make_unique<msm2::assets::Dag>(dir_);
        return dag_->PathOfId(id, "characters/hero/");
    }
    // The camera clip paths of the hero clips with these asset ids (sorted, without repeats); none if the move has none.
    std::vector<std::string> forHeroClips(const std::vector<uint64_t>& heroAssets) {
        if (!dag_) dag_ = std::make_unique<msm2::assets::Dag>(dir_);
        std::vector<std::string> out;
        for (const uint64_t id : heroAssets) {
            auto it = cache_.find(id);
            if (it == cache_.end()) {
                const std::string hero = dag_->PathOfId(id, "characters/hero/");
                it = cache_.emplace(id, hero.empty() ? std::vector<std::string>{} : FinisherCameraClipsOf(*dag_, hero)).first;
            }
            for (const std::string& c : it->second)
                if (std::find(out.begin(), out.end(), c) == out.end()) out.push_back(c);
        }
        return out;
    }

private:
    std::string dir_;
    std::unique_ptr<msm2::assets::Dag> dag_;
    std::map<uint64_t, std::vector<std::string>> cache_;
};

struct HostAnimCameraSettings {
    float blendIn = 0.35f;                 // CombatCameraAnimatedSettingsConfig.DefaultAnimated.BlendInTime
    float blendOut = 1.0f;                 // .BlendToGameplayTime
    float fov = 80.0f * 0.017453292f;      // the mover's +0x294 at the start (radians): the follow camera's lens, 1.3963 in every update 0 of the takes (the clip's lens curve is not decoded)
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

// The engine the ported mover functions run in on the host (anim_mover.h's Vf13Env and UpdateEnv): one virtual per callee of MSM2's code, answered from the clip, the
// hero's anchor and this class's node; every answer that is not MSM2's is a stand-in named in the header comment above.
class AnimCameraMoverHost final : public msm2::animcam::Vf13Env, public msm2::animcam::UpdateEnv {
public:
    using RayFn = std::function<bool(const msm2::Vec3& from, const msm2::Vec3& to, float radius, float* frac, msm2::Vec3* normal)>;
    // The camera def the mover is given (the take's lens at the start: the follow camera's 80 deg) and the clip.
    void reset(const CameraClipTrack* track, float fov, RayFn ray) {
        track_ = track;
        ray_ = std::move(ray);
        std::memset(&m_, 0, sizeof m_);
        std::memset(node_, 0, sizeof node_);
        node_[0] = node_[5] = node_[10] = node_[15] = 1.0f;
        node_[0x1c] = node_[0x1d] = node_[0x1e] = 1.0f;
        m_.at<uint8_t>(0xc0) = 1;      // vf14 runs after vf13 (0x3347b60)
        m_.at<uint8_t>(0xa8) = 1;
        m_.at<float>(0xac) = 1.0f;     // the distance weight starts at 1 (the take's first update)
        m_.at<float>(0x294) = m_.at<float>(0x298) = fov;
        m_.at<float>(0xbc) = 0.15f;    // the ray's sphere radius: 0.15 in the mover image of all five moves of dev/finisher-feel-3 (its source, the camera def, is not read)
        m_.at<uint8_t>(0x2b8) = 0x98;  // the take's steady 0x9c without bit 2 (the aim pull toward the hero's joint is not hosted)
        lens_ = fov;
        unsupported_ = nullptr;
        time_ = 0;
    }
    // One update (0x99b7a0): the clip clock advances by the scaled frame time first; the take's first update is at clip time dt.
    void update(float scaledDt, float realDt, const msm2::Mat4& anchor, const msm2::Mat4& hero) {
        time_ += scaledDt;
        anchor_ = anchor;
        heroMat_ = hero;
        simDt_ = scaledDt;
        scale_ = realDt > 0.0f ? scaledDt / realDt : 1.0f;
        msm2::animcam::Update(m_, scaledDt, *this);
    }
    msm2::Mat4 pose() const {
        msm2::Mat4 r;
        std::memcpy(&r, node_, sizeof r);
        return r;
    }
    // The aim pull of vf14 (while the distance weight is below 1 the camera turns toward the hero's joint 0x37519912): the joint's matrix in the hero's frame
    // (0x99f6f0 stores it at +0x1e8 and sets flag +0x2b8 bit 2) and the hero's matrix. Without them (the host has no such joint) the pull is off.
    void setAim(const msm2::Mat4* joint) {
        hasAim_ = joint != nullptr;
        if (joint) joint_ = *joint;
    }
    // vf15's node (the camera component's node 0x2983930 -> vf[0x58]): the hero's transform unless set. In the take it is the hero's on level ground but not in an
    // air-to-ground move (Kill_Air_To_Ground_v1: its height stays at the landing's while the hero falls); which actor it is is open.
    void setCameraNode(const msm2::Mat4* node) {
        hasNode_ = node != nullptr;
        if (node) nodeMat_ = *node;
    }
    // The driver offset (+0x2a8 .. +0x2b0) 0x99f7c0 computes: (0, height, 0) in the hero's frame, the hero's head height 1.35 m by default (the take: 1.35 .. 2.1 m).
    void setOffsetHeight(float h) { offsetHeight_ = h; }
    float lens() const { return lens_; }
    float weight() const { return m_.at<float>(0xac); }
    float clipTime() const { return time_; }
    const char* unsupported() const { return unsupported_; }
    const msm2::animcam::Mover& mover() const { return m_; }

    // ---- PoseEnv ----
    const float* Node() override { return node_; }
    void SetNodeMatrix(const msm2::Mat4& m) override { std::memcpy(node_, &m, sizeof m); }
    void SetNodePosition(const msm2::Vec3& p) override { node_[12] = p.x, node_[13] = p.y, node_[14] = p.z; }
    void SetLens(float rad) override { lens_ = rad; }
    const float* CameraNodeMatrix() override { return reinterpret_cast<const float*>(hasNode_ ? &nodeMat_ : &heroMat_); }  // vf15: the offset in the hero's node frame (the take: P = offset * hero)
    msm2::Vec3 BaseDriverPosition() override { return {heroMat_.r[3].x, heroMat_.r[3].y + 1.35f, heroMat_.r[3].z}; }
    bool HeroExists() override { return true; }
    const float* HeroMatrix() override { return reinterpret_cast<const float*>(&heroMat_); }
    bool Ray(const msm2::Vec3& from, const msm2::Vec3& to, float radius, float* frac, msm2::Vec3* normal) override { return ray_ && ray_(from, to, radius, frac, normal); }
    bool Cfg(int which) override { return which == 1 || hasAim_; }  // .data 0x9937339 = lens raise while the weight < 1 (undetermined in the take); 0x9937338 = aim pull (1 in the take; on only with setAim)
    float GlobalScale() override { return scale_; }
    double SimDt() override { return simDt_; }
    // ---- Vf13Env ----
    bool HandleValid(uint32_t h) override { return h == 1; }
    uint32_t AnimCompHandle() override { return 1; }
    uint32_t CamCompHandle() override { return 1; }
    bool HeroAttached() override { return false; }
    // 0x28cba80: the root pose at the clip time (quat at +4, vec3 at +0x14) and the clip's start pose (quat at +0x24, vec3 at +0x34).
    void AnimState(float s[16]) override {
        std::memset(s, 0, 64);
        msm2::Quat q;
        msm2::Vec3 t;
        track_->sample(time_, &q, &t);
        s[1] = q.x, s[2] = q.y, s[3] = q.z, s[4] = q.w;
        s[5] = t.x, s[6] = t.y, s[7] = t.z;
        s[9] = track_->startRot.x, s[10] = track_->startRot.y, s[11] = track_->startRot.z, s[12] = track_->startRot.w;
        s[13] = track_->startTrans.x, s[14] = track_->startTrans.y, s[15] = track_->startTrans.z;
    }
    bool AnimVar(uint32_t id, float out[4]) override { return track_ && track_->variable(id, time_, out); }  // the clip's curves: the lens 0x3ea1c1a6 (ported: SampleClipVariable) and the DOF values
    void SetCamLens(float) override {}
    bool CamActive() override { return true; }
    bool SetDof(float, float, float, float) override { return false; }
    bool ClipFound(uint32_t) override { return false; }
    void SetNodeWorld(const msm2::Mat4& m) override { std::memcpy(node_, &m, sizeof m); }
    bool TargetExists() override { return true; }
    bool ClipListConfig() override { return false; }
    void ReadClipList(uint8_t*) override {}
    bool HeroDrift(msm2::Vec3*) override { return false; }
    bool GraphVar(int, float*) override { return false; }
    bool OtherAnimComp() override { return false; }
    bool Cfg2() override { return false; }
    bool DebugCfg() override { return false; }
    void Unsupported(const char* what) override { unsupported_ = what; }
    // ---- UpdateEnv ----
    int NoCameraFlag() override { return 1; }
    bool AnimFlagA() override { return true; }
    bool AnimFlagB() override { return false; }
    bool SyncMgr() override { return false; }
    int SyncCount() override { return 0; }
    bool SyncMember(int, uint32_t, uint32_t*) override { return false; }
    void Anchor(msm2::animcam::Mover& m) override {  // STAND-IN for 0x99ffa0 (the synced anchor)
        std::memcpy(m.b + 0x54, &anchor_, 64);
        if (hasAim_) {  // 0x99f6f0
            std::memcpy(m.b + 0x1e8, &joint_, 64);
            m.at<uint8_t>(0x2b8) |= 4;
        }
    }
    void Offset(msm2::animcam::Mover& m, float) override {                                      // STAND-IN for 0x99f7c0: the hero's head height
        m.at<float>(0x2a8) = 0.0f, m.at<float>(0x2ac) = offsetHeight_, m.at<float>(0x2b0) = 0.0f;
    }
    void Step(msm2::animcam::Mover& m, float dt) override {  // 0x3347b60
        msm2::animcam::Vf13(m, dt, *this);
        if (m.at<uint8_t>(0xc0)) msm2::animcam::Vf14(m, *this);
    }
    void Look(msm2::animcam::Mover&, float) override {}  // 0x9a02f0: not run (its output feeds 0x99f7c0 only)
    void StopCombatCamera() override {}
    void ReleaseHandle(uint32_t*) override {}
    bool CamNodeComp() override { return true; }
    uint32_t OwnHandle() override { return 1; }
    void ReleaseCamera(uint32_t) override {}
    void ReleaseCameraNoComp(uint32_t) override {}
    void DestroyActor() override {}

private:
    msm2::animcam::Mover m_{};
    float node_[32] = {};
    const CameraClipTrack* track_ = nullptr;
    RayFn ray_;
    msm2::Mat4 anchor_{}, joint_{}, heroMat_{}, nodeMat_{};
    bool hasAim_ = false, hasNode_ = false;
    float offsetHeight_ = 1.35f;
    float lens_ = 0, scale_ = 1.0f, time_ = 0;
    double simDt_ = 1.0 / 60;
    const char* unsupported_ = nullptr;
};

// One anim camera: its clip, the blend in from the follow camera and the pose, a frame at a time. The blend back is the follow camera's: frame() reports it once (takeHandBack) and ends.
class HostAnimCamera {
public:
    using Settings = HostAnimCameraSettings;
    using RayFn = AnimCameraMoverHost::RayFn;

    // MSM2's clip choice (0x99db60 with the camera def's +0x2c set, the five moves of dev/finisher-feel-3): each candidate's start pose in the anchor frame, mirrored
    // (rows 0 and 2 negated), gives a facing in the horizontal plane; the candidate whose facing has the largest dot with the follow camera's forward wins (a dot of
    // -1 cannot win; the def's +0x20 = 180 deg lets every candidate pass). dots, when given, gets each candidate's dot.
    static size_t pick(const std::vector<CameraClipTrack>& tracks, const msm2::Mat4& anchor, const msm2::Vec3& followForward, std::vector<float>* dots = nullptr) {
        size_t best = 0;
        float bestDot = -1.0f;
        const float rl = std::sqrt(followForward.x * followForward.x + followForward.z * followForward.z);
        for (size_t i = 0; i < tracks.size(); ++i) {
            float d = -1.0f;
            if (!tracks[i].empty()) {
                const msm2::Mat4 e = msm2::Mul(tracks[i].startMatrix(), anchor);
                const float fx = -e.r[2].x, fz = -e.r[2].z, fl = std::sqrt(fx * fx + fz * fz);
                d = std::clamp((fx * followForward.x + fz * followForward.z) / std::max(fl * rl, 1e-6f), -1.0f, 1.0f);
            }
            if (dots) dots->push_back(d);
            if (d > bestDot) bestDot = d, best = i;
        }
        return best;
    }

    bool active() const { return active_; }
    // The shown camera and lens (radians) after this frame's frame(); meaningful for the frame that ended the camera too.
    const msm2::Mat4& view() const { return shown_.m; }
    float fov() const { return shown_.fov; }
    // The anim camera's own pose and clip time (the take's camera actor transform, for the test).
    const msm2::Mat4& pose() const { return pose_; }
    float clipTime() const { return mover_.clipTime(); }
    float blendWeight() const { return phase_ == Phase::In ? weightIn_ : 1.0f; }
    const Settings& settings() const { return set_; }
    const AnimCameraMoverHost& mover() const { return mover_; }
    AnimCameraMoverHost& mover() { return mover_; }

    void begin(CameraClipTrack track, const Settings& s, RayFn ray = nullptr) {
        track_ = std::move(track);
        set_ = s;
        mover_.reset(&track_, s.fov, std::move(ray));
        phase_ = Phase::In;
        active_ = !track_.empty();
        blendStarted_ = false;
        outRequested_ = false;
        handBack_ = false;
    }
    // Starts the blend back to the follow camera (the hero clip's CameraStartBlendOutEvent, or the move ending).
    void startBlendOut() { outRequested_ = true; }
    void end() { active_ = false; }
    // True once, on the frame the anim camera ends in a blend back: node is the view it ends on (the follow camera is to be activated from it, over blendTime seconds:
    // HostCamera::activateFrom(node, 0, blendTime, world), the camera system's hand-back); that frame still shows the anim camera.
    bool takeHandBack(msm2::camera::CameraNode* node, float* blendTime) {
        if (!handBack_) return false;
        handBack_ = false;
        *node = shown_;
        *blendTime = set_.blendOut;
        return true;
    }

    // One frame: realDt the frame's real time (the camera system's blends run on it: the take's blend in is 21 frames also while the world slows),
    // scaledDt the game's (scaled) frame time (the clip's clock), anchor the mover's anchor X (MSM2's synced anchor of the hero, or the hero's yaw-only matrix), hero the hero's transform,
    // follow the follow camera's shown view and lens (radians). The clip clock advances first (the take's first update is at clip time dt).
    void frame(float realDt, float scaledDt, const msm2::Mat4& anchor, const msm2::Mat4& hero, const msm2::Mat4& followView, float followFov) {
        if (!active_) return;
        mover_.update(scaledDt, realDt, anchor, hero);
        if (mover_.unsupported()) {  // a branch of MSM2's code outside the ported domain: the follow camera stays
            active_ = false;
            return;
        }
        pose_ = mover_.pose();
        to_ = {};
        to_.m = to_.pose = pose_;
        to_.fov = mover_.lens();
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
        } else {
            shown_ = to_;
        }
        if (phase_ == Phase::Hold && (outRequested_ || mover_.clipTime() >= track_.duration())) {
            handBack_ = true;
            phase_ = Phase::Done;
            active_ = false;
        }
    }

private:
    enum class Phase { In, Hold, Done };

    CameraClipTrack track_;
    AnimCameraMoverHost mover_;
    Settings set_;
    msm2::Mat4 pose_{};
    Phase phase_ = Phase::Done;
    bool active_ = false, blendStarted_ = false, outRequested_ = false, handBack_ = false;
    float weightIn_ = 0;
    float followNear_ = 0.1f, followFar_ = 5000.0f;
    msm2::camera::CameraNode from_{}, to_{}, blend_{}, shown_{};
};

}  // namespace msm2host
