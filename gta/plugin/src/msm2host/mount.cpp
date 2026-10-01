#include "mount.h"

#include <cstring>
#include <stdexcept>

#include "msm2/state.h"
#include "tminput.h"

namespace msm2host {

namespace st = msm2::state;
namespace fr = msm2::freerun;

namespace {

constexpr uint32_t kJump = 0xd69724b0, kSprint = 0x83646ce7;
constexpr float kSprintHeld[3] = {0.0f, 0.4f, 0.0f};

static_assert(sizeof(fr::FitTarget) == sizeof(st::MountTarget));

}  // namespace

struct HostMount::World final : st::MountWorld {
    HostMount& m;
    st::MountTarget slots[3];

    explicit World(HostMount& m) : m(m) {}

    const st::MountTarget* copy(const fr::FitTarget* t, int slot) {
        if (!t) return nullptr;
        std::memcpy(&slots[slot], t, sizeof(st::MountTarget));
        return &slots[slot];
    }

    // [cache+0x78] && 0x1069280 in {0, 1}: on the 19:57 test set 0x1069280 (called only with [cache+0x78]) gave
    // 1 on 1012 calls and 0 on 336, never another value.
    bool LowMode() override { return true; }
    bool Pressed() override { return m.f_.input->pressed(kJump, 0.3f); }
    bool KeepButton() override { return false; }
    void Consume() override { m.f_.input->consume(kJump, 0.0f, 0, false); }
    const st::MountMarkup* Markup(uint32_t) override { return nullptr; }
    msm2::Vec3 MarkupShape(float) override { throw std::logic_error("HostMount: markup shape without a markup"); }
    bool SprintTag() override { return m.sprint_.heldAbove(kSprintHeld); }
    bool Option59() override { return m.f_.input->setting(0x59) == 1; }
    bool AnimAvailable(uint32_t) override { throw std::logic_error("HostMount: markup anim without a markup"); }
    const st::MountTarget* HunterResult() override { return copy(m.freeRun_.stepUpTarget(), 0); }
    const st::MountTarget* HunterTarget() override { return copy(m.freeRun_.firstTarget(false, true), 1); }
    const st::MountTarget* HunterNext() override { return copy(m.freeRun_.firstStepTarget(false), 2); }
    int Variants(uint32_t hash, uint8_t out[0x14]) override { return m.host_.vaultVariants(hash, out); }
    uint32_t Random() override { return st::Xorshift128(m.f_.rng); }
    bool RequestVault(const st::VaultRequest& r) override { return m.host_.requestVault(r); }
    bool RequestSprintMount(const st::SprintMountRequest& r) override { return m.host_.requestSprintMount(r); }
};

HostMount::HostMount(HostFreeRun& freeRun, MountHost& host) : freeRun_(freeRun), host_(host) {}

void HostMount::frame(const MountFrame& f, double inputDt) {
    f_ = f;
    const FreeRunTuning& t = freeRun_.tuning();
    std::memcpy(&f_.in.cfg28, (freeRun_.state().indoor ? t.in : t.out)._28, sizeof(float));
    sprint_.frame(f.input->value(kSprint), inputDt);
}

bool HostMount::transitionFreeRun(bool a, const msm2::Vec3* dir, float maxAngle, bool b, bool apex) {
    World w(*this);
    return st::TransitionFreeRun(a, dir, maxAngle, b, apex, f_.in, state_, w);
}

bool HostMount::mount(const st::MountTarget& d, bool a, bool b, bool alt) {
    World w(*this);
    return st::Mount(d, a, b, alt, f_.in, state_, w);
}

// TransitionLedgeGrab writes only these fields of a stack MountTarget. STAND-IN: the rest are stack bytes in
// MSM2; here id 0xffffffff (matches no hunter target) and no vault (+0x48 1, +0x4b 0).
bool HostMount::mount(const st::LedgeMountData& d) {
    st::MountTarget t{};
    t.entity = d.id;
    t.normal = d.side;
    t.point = d.point;
    t.t = d.t;
    t.flag = d.flag;
    t.id = 0xffffffff;
    t.ready = 1;
    t.needPress = 0;
    t.pressOrAlt = 0;
    t.noVault = 1;
    return mount(t, false, false, false);
}

}  // namespace msm2host
