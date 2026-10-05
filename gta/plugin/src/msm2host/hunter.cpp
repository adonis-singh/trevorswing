#include "coll_answer.h"
#include "hunter.h"

#include <cstring>

#include "attach_world.h"
#include "msm2/zip_target.h"

namespace msm2host {

namespace attach = msm2::attach;

uint32_t HunterLines::issue(const float from[3], const float to[3]) {
    const uint32_t slot = next_;
    next_ = (next_ + 1) % kSlots;
    gen_[slot] = static_cast<uint16_t>(gen_[slot] == 0xffff ? 1 : gen_[slot] + 1);
    coll::Hit h;
    hit_[slot] = coll::ray(*world, {from[0], from[1], from[2]}, {to[0], to[1], to[2]}, coll::presetMask(10), h);
    return uint32_t{gen_[slot]} << 16 | slot;
}

bool HunterLines::hit(uint32_t handle) const {
    const uint32_t slot = handle & 0xffff;
    return slot < kSlots && gen_[slot] == handle >> 16 && hit_[slot];
}

namespace {

// UpdateInputState's engine queries answered from HunterFrame. Differences from MSM2 (attach-points.md
// section 2): no idle stick and stick override (no-ops on every test-set frame), flag_c6 false
// (0 on every test-set frame), ground height by a 200 m ray. Floor probes 0xf0bb50 come from HostDropoff.
class FrameInput final : public attach::InputHost {
public:
    FrameInput(const HunterFrame& f, World& w) : f_(f), world_(w) {}

    const attach::SwingPointParameters* params() override { return f_.params; }
    bool flag_c6() override { return false; }
    void tweaks(float* len, float* ang) override {
        *len = f_.lenTweak;
        *ang = f_.angTweak;
    }
    float setting_5b() override { return f_.setting5b; }
    bool camera(float out[4][4]) override {
        if (f_.hasCamera) std::memcpy(out, &f_.camera, sizeof f_.camera);
        return f_.hasCamera;
    }
    float camera_turn_active() override { return f_.camTurnActive; }
    float camera_turn_rate() override { return f_.camTurnRate; }
    msm2::Vec3 stick(float* magnitude) override {
        *magnitude = f_.stickMag;
        return f_.stick;
    }
    bool stick_assist_enabled() override { return f_.stickAssist; }
    msm2::Vec3 stick_assist(const msm2::Vec3& s, const float cam[4][4]) override {
        msm2::Mat4 m;
        std::memcpy(&m, cam, sizeof m);
        return msm2::zip::StickCone(s, m, 0.7853982f);
    }
    void stick_idle(msm2::Vec3&) override {}
    void stick_override(msm2::Vec3&) override {}
    void hero(float out[4][4]) override { std::memcpy(out, &f_.hero, sizeof f_.hero); }
    bool mover(msm2::Vec3* vel, bool* floorA, float* floorAY, bool* floorB, float* floorBY) override {
        *vel = f_.moverVel;
        *floorA = f_.floorA;
        *floorAY = f_.floorAY;
        *floorB = f_.floorB;
        *floorBY = f_.floorBY;
        return true;
    }
    msm2::Vec3 floor_probe(float maxDist) override {
        return f_.dropoff->highest({f_.hero.r[3].x, f_.hero.r[3].y, f_.hero.r[3].z}, maxDist, 0.0f);
    }
    float ground_height(const msm2::Vec3& p) override {
        RayHit h;
        return world_.ray(p, {p.x, p.y - 200.0f, p.z}, h) ? h.pos.y : -1e30f;
    }
    bool dive(bool* on) override {
        *on = f_.dive;
        return true;
    }
    bool transition(bool* disabled) override {
        *disabled = f_.transitionDisabled;
        return true;
    }

private:
    const HunterFrame& f_;
    World& world_;
};

}  // namespace

HostHunter::HostHunter() : h_(std::make_unique<attach::Hunter>()) { reset(); }

void HostHunter::reset() { attach::init_hunter(*h_); }

void HostHunter::frame(float dt, const HunterFrame& in, World& world) {
    FrameInput input(in, world);
    GtaVolumeDatabase db(world);
    lines_.world = &world;
    attach::hunter_frame(*h_, dt, input, db, lines_);
}

bool HostHunter::attachPoint(const Vec3& H, attach::AttachPoint* out) {
    return attach::get_attach_point(*h_, H, lines_, out);
}

void HostHunter::commit() { attach::commit_history(*h_); }

}  // namespace msm2host
