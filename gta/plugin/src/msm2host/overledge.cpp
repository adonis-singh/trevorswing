#include "overledge.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <stdexcept>

#include "msm2/swing_layout.h"
#include "camera.h"

namespace msm2host {

namespace st = msm2::state;
using msm2::Vec3;

std::unique_ptr<OverLedgeTuning> loadOverLedgeTuning(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    char magic[8];
    auto t = std::make_unique<OverLedgeTuning>();
    in.read(magic, 8);
    in.read(reinterpret_cast<char*>(&t->cfg), sizeof t->cfg);
    in.read(reinterpret_cast<char*>(t->rows), sizeof t->rows);
    in.read(reinterpret_cast<char*>(&t->typeId), sizeof t->typeId);
    if (!in || std::memcmp(magic, "TSOL0001", 8) != 0 || in.peek() != EOF || t->cfg.rows != 3) {
        std::fprintf(stderr, "overledge: bad tuning file %s\n", path.c_str());
        std::abort();
    }
    return t;
}

namespace {

uint64_t Handle(const uint8_t (&h)[8]) {
    uint64_t v;
    std::memcpy(&v, h, 8);
    return v;
}

// The request transitions' engine calls: the tuning and ledge world here, the hero's button cache and tracker from
// the caller. Request stores the transition data (the host's state machine takes every request).
struct RequestCalls final : st::TopCrestCalls, st::JumpOverLedgeCalls {
    const OverLedgeTuning& t;
    msm2::ledge::RefLookup* ledges;  // JumpOverLedge's
    OverLedgeHero& hero;
    st::OverLedgeData& req;
    const msm2::ledge::CurveXform* x = nullptr;
    RequestCalls(const OverLedgeTuning& t, msm2::ledge::RefLookup* ledges, OverLedgeHero& hero, st::OverLedgeData& req)
        : t(t), ledges(ledges), hero(hero), req(req) {}

    bool Request(const st::OverLedgeData& d) override {
        req = d;
        return true;
    }
    void ReleaseBlend(float a, float b) override { hero.releaseBlend(a, b); }
    void SetF3d0(float v) override { hero.setF3d0(v); }
    void SetF3d8(float v) override { hero.setF3d8(v); }
    void JumpBlend(float a, float b) override { hero.jumpBlend(a, b); }

    // TopCrestCalls
    bool Pressed() override { return hero.jumpPressed(); }
    const st::TopCrestConfig& Config() override { return t.cfg; }
    const st::TopCrestRow& Row(uint32_t i) override {
        if (i >= 3) throw std::runtime_error("top crest row past the table");
        return t.rows[i];
    }
    float TrackerMomentum() override { return hero.trackerMomentum(); }
    void SetF3d4(float v) override { hero.setF3d4(v); }
    bool HeroE38() override { return hero.heroE38(); }
    void ConsumeJump() override { hero.consumeJump(); }

    // JumpOverLedgeCalls. The LedgePath transform has the OverLedgeObject layout (rows at +0, kind at +0x5f).
    const st::OverLedgeObject* Ledge(uint32_t handle) override {
        Vec3 joint;
        x = ledges->resolve(handle, &joint);
        return reinterpret_cast<const st::OverLedgeObject*>(x);
    }
    Vec3 LedgePoint(float u) override { return msm2::ledge::PointWorld(*x, u); }
    Vec3 LedgeDir(float u) override { return msm2::ledge::Tangent(x->curve, u); }
    float HeroF158() override { return hero.heroGravity(); }
    std::array<uint8_t, 8> EntityHandle(uint32_t handle) override {
        std::array<uint8_t, 8> h{};
        std::memcpy(h.data(), &handle, 4);
        return h;
    }
};
static_assert(offsetof(msm2::ledge::CurveXform, f5c) == 0x5c);

}  // namespace

bool HostOverLedge::topCrest(float heroY, const st::LedgeRef& ref, float speed, bool force, OverLedgeHero& hero) {
    RequestCalls c(t_, nullptr, hero, req_);
    if (!st::TransitionWallRunTopCrest(heroY, ref, speed, force, t_.typeId, c)) return false;
    kind_ = Kind::TopCrest;
    return true;
}

bool HostOverLedge::jumpOverLedge(float heroY, float speed, uint32_t handle, float t, bool flag, uint32_t anim,
                                  msm2::ledge::RefLookup& ledges, OverLedgeHero& hero) {
    RequestCalls c(t_, &ledges, hero, req_);
    if (!st::TransitionJumpOverLedge(heroY, speed, handle, t, flag, anim, t_.typeId, c)) return false;
    kind_ = Kind::JumpOverLedge;
    return true;
}

st::LedgeRef BuildLedgeRef(msm2::ledge::RefLookup& ledges, uint64_t handle, float t, bool flag) {
    Vec3 joint;
    if (!ledges.resolve(handle, &joint)) throw std::runtime_error("over ledge on a handle that is no LS LedgePath");
    msm2::ledge::Entry e{};
    msm2::ledge::SetRef(e, handle, t, flag, nullptr, ledges);
    static_assert(sizeof e == sizeof(st::LedgeRef));
    st::LedgeRef r;
    std::memcpy(&r, &e, sizeof r);
    return r;
}

st::LedgeRef OverLedgeEnter::BuildLedgeRef(const uint8_t (&handle)[8], float t, bool flag) {
    return msm2host::BuildLedgeRef(ledges_, Handle(handle), t, flag);
}

uint32_t OverLedgeEnter::ResolveHandle(const uint8_t (&handle)[8]) { return static_cast<uint32_t>(Handle(handle)); }

const st::EntityTransform* LedgeEntityTransform(msm2::ledge::RefLookup& ledges, uint32_t entity,
                                                st::EntityTransform& out) {
    Vec3 joint;
    const msm2::ledge::CurveXform* x = ledges.resolve(entity, &joint);
    if (!x) return nullptr;
    out.m = x->m;
    out.scale = {1.0f, 1.0f, 1.0f};
    return &out;
}

const st::EntityTransform* OverLedgeEnter::PlatformTransform(uint32_t platform) {
    return LedgeEntityTransform(ledges_, platform, plat_);
}

void OverLedgeEnter::CameraHold() { target_.at(target_.last(), 0x18); }

void OverLedgeEnter::CameraTopCrest() { camera_.settleSlot(0, st::OverLedgeCameraSettle(camera_.matrix()), now_); }

void OverLedgeEnter::CameraHintSet(const Vec3& v) {
    auto& h = *reinterpret_cast<msm2::SwingCameraHint*>(camMgr_ + 0x14c);
    h.dir = v;
    h.set = 1;
}

void OverLedgeCameraHintClear(uint8_t* camMgr) {
    auto& h = *reinterpret_cast<msm2::SwingCameraHint*>(camMgr + 0x14c);
    h.dir = {0.0f, 0.0f, 0.0f};
    h.set = 0;
}

}  // namespace msm2host
