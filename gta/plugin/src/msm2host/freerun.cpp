#include "coll_answer.h"
#include "freerun.h"

#include <cstdio>
#include <cstring>
#include <fstream>
#include <stdexcept>

#include "ledgeworld.h"

namespace msm2host {

namespace fr = msm2::freerun;
namespace lg = msm2::ledge;
using msm2::launch::LedgePathComponent;

std::unique_ptr<FreeRunTuning> loadFreeRunTuning(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    char magic[8];
    auto t = std::make_unique<FreeRunTuning>();
    in.read(magic, 8);
    in.read(reinterpret_cast<char*>(&t->out), sizeof t->out);
    in.read(reinterpret_cast<char*>(&t->in), sizeof t->in);
    if (!in || std::memcmp(magic, "TSFR0001", 8) != 0 || in.peek() != EOF)
        throw std::runtime_error("bad free-run tuning file " + path);
    return t;
}

TslpFreeRunPaths::TslpFreeRunPaths(tslp::LedgeWorld& paths, const LedgePathComponent* comps)
    : paths_(paths), comps_(comps) {}

const lg::CurveXform* TslpFreeRunPaths::path(uint64_t handle, const LedgePathComponent** comp) {
    if (handle == 0 || handle > paths_.view().header->path_count) return nullptr;
    *comp = &comps_[handle - 1];
    return &paths_.xform(uint32_t(handle - 1));
}

const lg::CurveXform* TslpFreeRunPaths::resolve(uint64_t handle, Vec3* jointOffset) {
    return paths_.resolve(handle, jointOffset);
}

namespace {

[[noreturn]] void unhosted(const char* what) { throw std::logic_error(std::string("HostFreeRun: ") + what); }

// Collision queries, evaluated at issue time. Handles follow MSM2's layout (generation << 16 | slot, slot < 0x1000);
// 0xffff and handles of reused slots read as no result, like Coll_GetResult 0x2beea10.
class Queries {
public:
    uint32_t issue(bool hit, const Vec3& pos) {
        const uint32_t slot = next_;
        next_ = (next_ + 1) % kSlots;
        gen_[slot] = static_cast<uint16_t>(gen_[slot] == 0xffff ? 1 : gen_[slot] + 1);
        hit_[slot] = hit;
        pos_[slot] = pos;
        return uint32_t{gen_[slot]} << 16 | slot;
    }
    // A result id (slot + 1) for a handle whose query hit, else 0.
    uint64_t result(uint32_t handle) const {
        const uint32_t slot = handle & 0xffff;
        return slot < kSlots && gen_[slot] == handle >> 16 && hit_[slot] ? slot + 1 : 0;
    }
    Vec3 position(uint64_t result) const { return pos_[result - 1]; }

private:
    static constexpr uint32_t kSlots = 0x1000;
    uint32_t next_ = 0;
    uint16_t gen_[kSlots] = {};
    bool hit_[kSlots] = {};
    Vec3 pos_[kSlots] = {};
};

}  // namespace

struct HostFreeRun::Impl final : fr::InputWorld, fr::SearchWorld, fr::ChainWorld, fr::ResultWorld {
    std::unique_ptr<FreeRunTuning> tun;
    fr::FreeRunTargeting h;
    Queries q;
    FreeRunFrame f{};  // the last frame's, which the getters read
    FreeRunPaths* ledges = nullptr;
    World* world = nullptr;

    // InputWorld.
    const Mat4* frame() override { return &f.hero; }
    Vec3 stick(const msm2::stick::Args&, float* mag) override {
        *mag = f.stickMag;
        return f.stick;
    }
    msm2::Mat3 camera() override { return f.camera; }
    Vec3 velocity() override { return f.vel; }
    bool flags7c4(uint32_t* out) override {
        *out = f.tm7c4;
        return true;
    }
    std::span<const lg::Entry> paths() override { return f.paths; }

    // SegLookup / RefLookup.
    bool bind(uint64_t handle, lg::SegPath* out) override {
        const LedgePathComponent* c;
        const lg::CurveXform* x = ledges->path(handle, &c);
        if (!x) return false;
        lg::SegPath p;
        p.comp = true;
        p.compHandle = uint32_t(handle);
        p.flags78 = c->Flags;
        p.owner = x;
        p.x = x;
        *out = p;
        return true;
    }
    const lg::CurveXform* resolve(uint64_t handle, Vec3* jointOffset) override {
        return ledges->resolve(handle, jointOffset);
    }

    // DirectedWorld.
    bool targetPosition(uint32_t, Vec3*) override { unhosted("no directed target"); }

    // ScoreWorld.
    bool markup(uint64_t, uint32_t*, bool*) override { return false; }
    void pathComponent(uint32_t handle, uint64_t* flags78, uint8_t* kind) override {
        const LedgePathComponent* c;
        if (!ledges->path(handle, &c)) unhosted("LedgePath component of a handle that names no path");
        *flags78 = c->Flags;
        *kind = c->Kind;
    }
    const lg::CurveXform* transform(uint64_t handle) override {
        const LedgePathComponent* c;
        return ledges->path(handle, &c);
    }

    // FitWorld.
    uint32_t entityId(uint64_t handle) override { return uint32_t(handle); }
    uint64_t scoreMarkup(uint32_t, uint8_t[4]) override { return 0; }

    // EntityWorld: an entity is its path handle.
    uint64_t entityOf(uint32_t id) override {
        const LedgePathComponent* c;
        return ledges->path(id, &c) ? id : 0;
    }
    Vec3 position(uint64_t entity) override {
        const LedgePathComponent* c;
        const lg::CurveXform* x = ledges->path(entity, &c);
        return {x->m.r[3].x, x->m.r[3].y, x->m.r[3].z};
    }

    // ValidationWorld.
    uint32_t issueSweep(fr::Validation, const Vec3& from, const Vec3& to, float radius) override {
        coll::Hit hit{};
        const bool any = coll::sweep(*world, from, to, radius, coll::presetMask(3), hit);
        return q.issue(any, hit.pos);
    }
    uint32_t issueRay(fr::Validation, const Vec3& from, const Vec3& to) override {
        coll::Hit hit{};
        const bool any = coll::ray(*world, from, to, coll::presetMask(3), hit);
        return q.issue(any, hit.pos);
    }

    // MeleeVaultWorld.
    uint32_t frameCounter() override { return f.frame; }

    // MarkupWorld.
    uint64_t trackerTarget() override { return 0; }
    uint64_t markup(uint64_t, uint8_t[4]) override { return 0; }
    uint32_t linkCount(uint64_t) override { unhosted("no markup components"); }
    uint64_t link(uint64_t, uint32_t) override { unhosted("no markup components"); }
    bool ledgeMid(uint64_t, Mat4*, Vec3*) override { unhosted("no markup components"); }
    uint32_t linkId(uint64_t) override { unhosted("no markup components"); }
    Vec3 ledgeDir(uint64_t, float) override { unhosted("no markup components"); }

    // ChainWorld.
    bool linked(uint64_t, uint32_t) override { unhosted("no markup components"); }

    // ResultWorld.
    uint64_t result(uint32_t handle) override { return q.result(handle); }
    Vec3 hitPosition(uint64_t result) override { return q.position(result); }
    const fr::FreeRunConfig& config(bool indoor) override { return indoor ? tun->in : tun->out; }
    bool nearDropoff() override { return f.nearDropoff; }
    bool indoor() override { return f.indoor; }
    bool perchPath(uint8_t*, uint32_t*) override { return false; }

    // The handle blocks the recorded components hold 0xffff in: 23 from each validation's first sweep (step-up and
    // melee vault: 4 sweeps, 2 more, the ray, 16 drop sweeps), the chains (4 sweeps, 3 rays each), the dismount
    // tests (sweep, 6 rays).
    static constexpr size_t kValidationHandles = 23;
    void reset() {
        std::memset(&h, 0, sizeof h);
        h.compFlags = 1;
        auto none = [&](size_t off, size_t n) {
            uint32_t* p = reinterpret_cast<uint32_t*>(reinterpret_cast<uint8_t*>(&h) + off);
            for (size_t i = 0; i < n; ++i) p[i] = 0xffff;
        };
        none(offsetof(fr::FreeRunTargeting, stepUpSweeps), kValidationHandles);
        none(offsetof(fr::FreeRunTargeting, launchSweeps), kValidationHandles);
        none(offsetof(fr::FreeRunTargeting, volumeSweeps), kValidationHandles);
        none(offsetof(fr::FreeRunTargeting, meleeVaultSweeps), kValidationHandles);
        for (size_t i = 0; i < 4; ++i) {
            none(offsetof(fr::FreeRunTargeting, targetChains) + i * sizeof(fr::ChainValidation), 7);
            none(offsetof(fr::FreeRunTargeting, stepTargetChains) + i * sizeof(fr::ChainValidation), 7);
        }
        none(offsetof(fr::FreeRunTargeting, dismountSweep), 7);
    }
};

HostFreeRun::HostFreeRun(const std::string& tuningPath) : m_(std::make_unique<Impl>()) {
    m_->tun = loadFreeRunTuning(tuningPath);
    reset();
}

HostFreeRun::~HostFreeRun() = default;

void HostFreeRun::reset() { m_->reset(); }

void HostFreeRun::frame(const FreeRunFrame& f, FreeRunPaths& paths, World& w) {
    Impl& m = *m_;
    m.f = f;
    m.ledges = &paths;
    m.world = &w;
    fr::InputsPhase(m.h, m);
    if ((m.h.compFlags & 1) && !(m.h.compFlags & 2)) fr::Search(m.h, m.config(m.h.indoor), m);
    fr::SweepsPhase(m.h, m);
    fr::ResultsPhase(m.h, m);
    m.f.paths = {};
    m.world = nullptr;
}

fr::FitTarget* HostFreeRun::firstTarget(bool withFlag42, bool checkDismount) {
    return fr::FirstTarget(m_->h, withFlag42, checkDismount, *m_);
}
fr::FitTarget* HostFreeRun::firstStepTarget(bool withFlag42) { return fr::FirstStepTarget(m_->h, withFlag42, *m_); }
fr::FitTarget* HostFreeRun::stepUpTarget() { return fr::StepUpTarget(m_->h, *m_); }
fr::FitTarget* HostFreeRun::runLaunchTarget() { return fr::RunLaunchTarget(m_->h, *m_); }
fr::FreeRunTargeting& HostFreeRun::state() { return m_->h; }
const FreeRunTuning& HostFreeRun::tuning() const { return *m_->tun; }

}  // namespace msm2host
